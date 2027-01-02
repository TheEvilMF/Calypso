/*
 * ps3recomp - integrated PPU boot harness (first-boot attempt).
 *
 * Links the whole PPU runtime half into one executable and starts executing
 * the recompiled game's entry point:
 *
 *   lifted code (ppu_recomp.c) + loader (ppu_loader.cpp) + HLE bridge
 *   (ppu_hle.cpp + generated NID table) + HLE libs (cellGcmSys, rsx_commands)
 *
 * It loads the real EBOOT image, registers the lifted functions and the HLE
 * NID handlers, then dispatches the entry. Execution runs real game boot
 * code until it reaches a function outside the lifted subset (logged by the
 * unlifted stub), an unimplemented firmware import (logged by ps3_hle_call),
 * or an lv2 syscall (logged by lv2_syscall) -- telling us exactly what to
 * implement next.
 *
 * This proves the integration builds + runs; a full-image build additionally
 * needs the lifter to split output into multiple TUs (88 MB single-file
 * otherwise).
 */
#include "../../ps3recomp/runtime/memory/vm_watch_hooks.h"   /* vm_watch_forget_host */
#include "../../ps3recomp/runtime/spu/spu_coh_bitmap.h"   /* VM_LINE_FLAGS_SZ */
#include "../../ps3recomp/runtime/platform/ps3_stdio.h"   /* ps3_stdio_flush_crash */
#include "ppu_recomp.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "tm_addr.h"
#include "tm_gamefile.h"
#include "tm_files.h"
#include "tm_test_env.h"
#include "tm_pc_options.h"
#include "tm_prepare.h"
#include "tm_start_screen.h"
#include "tm_wrapper.h"
#define TM_WINDOW_TITLE "Calypso - Twisted Metal"
#include "audio_trace.h"

extern "C" {
uint32_t ppu_load_elf(const char* path);
void     ppu_recomp_register(void);
void     ppu_hle_init(void);
void     ppu_sysprx_register(void);
void     ppu_fs_register(void);
void     tm_hle_register_extra(void);   /* src/hle_extra.cpp */
void     tm_init_title_metadata(void);  /* src/hle_extra.cpp */
void     tm_fbdump_tick(void);          /* src/hle_extra.cpp */
void     tm_ef_kick_tick(void);         /* src/hle_extra.cpp */
void     tm_loaddone_tick(void);        /* src/hle_extra.cpp */
void     tm_fifowatch_tick(void);       /* src/hle_extra.cpp */
void     tm_memdump_tick(void);         /* src/hle_extra.cpp */
void     tm_standstill_start(void);     /* src/tm_standstill.cpp */
int      ppu_run(uint32_t entry_opd, uint32_t stack_top);
extern const char* ppu_vfs_root;   /* host dir that PS3 mount points map into */
/* Optional hook: load real system PRX modules (libsre = cellSpurs/cellSync) into
 * guest RAM and register their exports. Weak default is a no-op; a title that
 * links a lifted PRX defines a strong version. Called after the lifted function
 * table is registered and vm_base is live, before the game runs. */
void     ps3_load_prx_modules(void) __attribute__((weak));
void     ps3_load_prx_modules(void) {}
}

#include <string.h>
#include <stdlib.h>
#include <signal.h>

#ifdef _WIN32
#include <windows.h>
#include "../../ps3recomp/runtime/platform/ps3_lend.h"
#include "../../ps3recomp/runtime/platform/ps3_backtrace.h"   /* the walk that crosses the game file's code, and the names of its functions */
/* Last-chance crash reporter: vm_base accesses are bounds-guarded, so a real
 * access violation means a HOST pointer deref (e.g. a bad function pointer or a
 * runtime-struct walk). Print the faulting address and the RIP as a module
 * offset (RVA) so it can be symbolized with llvm-symbolizer against the PDB;
 * functions of the game file are named right here. */
extern "C" uint32_t    g_last_hle_nid;    /* ppu_hle.cpp breadcrumb */
extern "C" const char* g_last_hle_name;

extern "C" __declspec(thread) ppu_context* g_active_ctx;
extern "C" void cellPad_at_end(void);
extern "C" int spu_landing_stack(void* context);      /* spu_channels.c */
static LONG WINAPI tm_crash_filter(EXCEPTION_POINTERS* ep)
{
    EXCEPTION_RECORD* er = ep->ExceptionRecord;
    fprintf(stderr, "\n[CRASH] code=0x%08lX rip=%p\n",
            (unsigned long)er->ExceptionCode, er->ExceptionAddress);
    fprintf(stderr, "[CRASH] last HLE NID 0x%08X (%s)\n",
            g_last_hle_nid, g_last_hle_name ? g_last_hle_name : "");
    if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2)
        fprintf(stderr, "[CRASH] %s fault address 0x%llX\n",
                er->ExceptionInformation[0] == 8 ? "call," : er->ExceptionInformation[0] ? "write" : "read",
                (unsigned long long)er->ExceptionInformation[1]);
    if (g_active_ctx) fprintf(stderr, "[CRASH] guest ctr=0x%08X lr=0x%08X r3=0x%08X\n",
          (uint32_t)g_active_ctx->ctr, (uint32_t)g_active_ctx->lr, (uint32_t)g_active_ctx->gpr[3]);
    HMODULE mod = NULL;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                       GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)er->ExceptionAddress, &mod);
    fprintf(stderr, "[CRASH] module=%p rva=0x%llX  (llvm-symbolizer --obj=twistedmetal.exe 0x%llX)\n",
            (void*)mod, (unsigned long long)((char*)er->ExceptionAddress - (char*)mod),
            (unsigned long long)((char*)er->ExceptionAddress - (char*)mod));
    /* The call stack from where it happened (#0). */
    void* frames[32]; char name[160];
    CONTEXT at = *ep->ContextRecord;
    if (at.Rip == 0 || (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && er->NumberParameters >= 2 && er->ExceptionInformation[0] == 8)) {      /* a call to nowhere: there is no code to walk from. Who called stands on top of the stack */
        SIZE_T got = 0; DWORD64 back = 0;
        if (ReadProcessMemory(GetCurrentProcess(), (const void*)at.Rsp, &back, 8, &got) && got == 8 && back) { at.Rip = back; at.Rsp += 8; fprintf(stderr, "[CRASH] a call to nowhere, from:\n"); } }
    { PWSTR what = NULL; char w[80] = ""; using name_fn = HRESULT(WINAPI*)(HANDLE, PWSTR*);      /* Windows 10 1607 */
      if (const auto f = (name_fn)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetThreadDescription"); f && SUCCEEDED(f(GetCurrentThread(), &what)) && what) { WideCharToMultiByte(CP_UTF8, 0, what, -1, w, sizeof w - 1, NULL, NULL); LocalFree(what); }
      fprintf(stderr, "[CRASH] thread %lu %s%s\n", GetCurrentThreadId(), w, g_active_ctx ? "" : " (none of the game's own)"); }
    USHORT n = ps3_backtrace_from(&at, 32, frames);
    for (USHORT i = 0; i < n; i++) fprintf(stderr, "[CRASH]   #%-2u %s\n", i, ps3_code_name(frames[i], name, sizeof name));
    cellPad_at_end();      /* a controller must not rattle on, Windows' key helpers are the player's again */
    fflush(stderr);
    return EXCEPTION_EXECUTE_HANDLER;
}
#endif

#ifdef _WIN32
/* abort()/exit(3) reporter: the recompiled CRT (or a failed invariant) can call
 * abort() — Windows turns that into exit code 3 with no message. Capture a host
 * backtrace (RVAs) + the last HLE NID so the aborting caller can be symbolized. */
static void tm_abort_handler(int)
{
    fprintf(stderr, "\n[ABORT] SIGABRT raised; last HLE NID 0x%08X (%s)\n",
            g_last_hle_nid, g_last_hle_name ? g_last_hle_name : "");
    void* frames[32];
    char name[160]; USHORT n = RtlCaptureStackBackTrace(0, 32, frames, NULL);
    for (USHORT i = 0; i < n; i++) fprintf(stderr, "[ABORT]   #%-2u %s\n", i, ps3_code_name(frames[i], name, sizeof name));
    cellPad_at_end();      /* neither exit() nor the crash filter comes by here: the triggers of the controller would stay stiff */
    ps3_stdio_flush_crash();
    _exit(3);
}
#endif

/* Derive the VFS root (the dir containing PS3_GAME) from the EBOOT path
 * <root>/PS3_GAME/USRDIR/EBOOT.elf  -> <root>. $PS3_VFS_ROOT overrides. */
static char s_vfs_root[1024];
static void derive_vfs_root(const char* eboot)
{
    const char* env = getenv("PS3_VFS_ROOT");
    if (env && *env) { ppu_vfs_root = env; return; }
    strncpy(s_vfs_root, eboot, sizeof s_vfs_root - 1);
    for (char* p = s_vfs_root; *p; p++) if (*p == '\\') *p = '/';
    /* strip three trailing components: EBOOT.elf / USRDIR / PS3_GAME */
    for (int i = 0; i < 3; i++) { char* s = strrchr(s_vfs_root, '/'); if (s) *s = 0; }
    if (!s_vfs_root[0]) strcpy(s_vfs_root, ".");
    ppu_vfs_root = s_vfs_root;
}

/* Host-provided symbols the runtime + HLE libs need. */
extern "C" uint8_t* vm_base = nullptr;
extern "C" uint32_t ppu_vm_size;   /* defined in ppu_loader.cpp (OOB guard) */
extern "C" void lv2_init_syscalls(void);   /* runtime/syscalls/lv2_register.c */

/* Guest-callback dispatch + RSX vblank/flip driver.
 *
 * g_ps3_guest_caller (defined NULL by libs/system/cellSysutil.c) is the hook the
 * HLE runtime uses to call back into recompiled code -- cellSysutil events and
 * the GCM vblank/flip handlers. ppu_guest_call (ppu_loader.cpp) does the OPD ->
 * dispatch. On real hardware the RSX fires a vblank interrupt ~60x/s that drives
 * the game's frame loop; with no RSX we synthesize it from a host timer thread
 * calling cellGcmTickVBlank()/TickFlip(), which invoke the registered handlers.
 * Without this the game inits, registers its handlers, and then waits forever
 * for a vblank that never comes. */
/* ps3_guest_caller_fn and g_ps3_guest_caller (libs/system/cellSysutil.c) come
 * from the runtime's header, where a guest callback takes 8 arguments. Declared
 * here by hand with 4, they left arguments 5 to 8 indeterminate. */
#include "ps3emu/guest_call.h"
extern "C" uint64_t ppu_guest_call(uint32_t, uint64_t, uint64_t, uint64_t, uint64_t,
                                   uint64_t, uint64_t, uint64_t, uint64_t);
extern "C" void cellGcmTickVBlank(void);
extern "C" void cellGcmTickFlip(void);
extern "C" int cellGcmTickFlipDone(void);
/* Mark a vblank+flip tick pending WITHOUT running guest code -- the handlers are
 * delivered on the main guest thread (ppu_gcm_pump at HLE boundaries), serialized
 * with guest execution so the ticker thread never races it. */
extern "C" void cellGcm_request_tick(void);
extern "C" void cellGcm_rsx_process_fifo(void);   /* cellGcmSys.c: drain get->put */
extern "C" int  cellGcm_take_flip_pending_synced(void);
/* GCM_PRESENT_EACH_FLIP (default 1): the walker stops at every flip in the
 * FIFO and the loops below present it, instead of presenting only when the
 * FIFO happens to be drained to put (3-5 scenes drawn per one shown).
 * 0 = the old gate. cellGcmSys.c, cellGcm_set_present_each_flip. */
extern "C" void cellGcm_set_present_each_flip(int on);
extern "C" int  cellGcm_take_flip_pending_each(void);
/* GCM_PRESENT_SNAPSHOT (default 0, kept as an option): the walker is left
 * alone; at each flip the renderer records a copy of the flipped buffer and
 * the loop below presents the newest copy. Off by default: half of the flips
 * it shows are buffers the title's composite has not reached yet (run87).
 * GCM_PRESENT_EACH_FLIP also defaults to 0: stopping the walker at each flip
 * showed every frame but broke the composite (run83/86). */
extern "C" void cellGcm_set_present_snapshot(int on);
extern "C" int  rsx_live_draw_present_snapshot(void);
static int s_tm_present_snapshot;
static void tm_present_each_flip_init(void)
{
    const char* e = getenv("GCM_PRESENT_EACH_FLIP");
    const int each = e ? atoi(e) != 0 : 0;
    const char* sn = getenv("GCM_PRESENT_SNAPSHOT");
    s_tm_present_snapshot = !each && (sn ? atoi(sn) != 0 : 0);
    cellGcm_set_present_each_flip(each);
    cellGcm_set_present_snapshot(s_tm_present_snapshot);
}
extern "C" uint32_t cellGcm_flip_request_count(void);
extern "C" uint32_t (*g_ps3_picture_count)(void);
extern "C" uint32_t cellGcmGetCurrentDisplayBufferId(void);

static void harness_guest_caller(uint32_t opd, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3,
                                 uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7)
{ ppu_guest_call(opd, a0, a1, a2, a3, a4, a5, a6, a7); }

/* Frames presented at a guest flip. ps3recomp's smoke title reads this counter
 * for its verdict; otherwise it says whether the game loop is advancing. */
#include <atomic>
static std::atomic<unsigned> g_frames_presented{0};
extern "C" unsigned ppu_boot_frames_presented(void) { return g_frames_presented.load(); }
static void tm_count_presented_frame(void) { g_frames_presented.fetch_add(1); }

/* The title may count on its first flip only when somebody reads its commands: before that it waits here (hle_extra.cpp, probe_cellGcmGetFlipStatus). A title that
 * ran ahead of the renderer lost up to 5 s in its first frames and could write over commands nobody had read. */
#include <condition_variable>
#include <mutex>
static std::mutex s_walker_mx;
static std::condition_variable s_walker_cv;
static bool s_walker_up;
static void tm_walker_is_up(void) { { std::lock_guard<std::mutex> l(s_walker_mx); s_walker_up = true; } s_walker_cv.notify_all(); }
extern "C" void tm_wait_walker_up(void) { std::unique_lock<std::mutex> l(s_walker_mx); s_walker_cv.wait(l, [] { return s_walker_up; }); }

#ifdef _WIN32
/* RSX present backend (libs/video/rsx_d3d12_backend.c). Driven on the vblank
 * thread so the D3D12 device + window message pump live on one thread. */
extern "C" int  rsx_d3d12_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_d3d12_backend_present(void);
extern "C" int  rsx_d3d12_backend_pump_messages(void);

/* The generic D3D12 backend presents on every tick, so a guest flip is
 * recognised by the flip request counter moving. */
static void tm_note_flips(void)
{
    static uint32_t last = 0;
    const uint32_t fc = cellGcm_flip_request_count();
    if (fc != last) { last = fc; tm_count_presented_frame(); }
}

/* Live NV4097->D3D12 engine (libs/video/rsx_live_draw.c, from caner /
 * canersaka's Yakuza: Dead Souls port). Selected with RSX_LIVE_DRAW=1. It
 * binds a swap chain to a window the null backend opens and then owns
 * presentation, so the generic rsx_d3d12_backend is left out of the picture
 * entirely rather than run alongside it. */
extern "C" int   rsx_live_draw_enabled(void);
extern "C" int   rsx_live_draw_init(void* hwnd, uint32_t w, uint32_t h,
                                    const uint8_t* (*guest_ptr)(void*, uint32_t,
                                                                uint32_t, uint32_t),
                                    void* user);
extern "C" int   rsx_null_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" int   rsx_null_backend_pump_messages(void);
extern "C" void* rsx_null_backend_get_hwnd(void);
extern "C" void  ps3_host_quit(const char* why);      /* cellSysutil.c: the console's "Quit Game", then exit(0) */
extern "C" void  ps3_session_end_watch(const char* name);      /* ps3_session_end.c: the same when Windows shuts down or logs off */
extern "C" void  rsx_null_backend_suppress_present(int on);
extern "C" uint32_t cellGcmResolveLocated(int local, uint32_t offset);
extern "C" uint32_t cellGcmResolveIO(uint32_t offset);
extern "C" uint32_t rsx_live_draw_get_frames(void);
extern "C" int      rsx_live_draw_played(void);
extern "C" uint32_t rsx_live_draw_get_last_draws(void);
extern "C" void     rsx_live_draw_flush(void);
extern "C" void     rsx_live_draw_present(uint32_t buffer_id);
extern "C" int      rsx_live_draw_debug_dump_surface(uint32_t location, uint32_t offset,
                                                    const char* path);
extern "C" void     rsx_live_draw_a010_probe_begin(void);

/* Resolve (location, offset) to host memory for the engine. location 0 is RSX
 * local VRAM, 1 is main/IO memory; the engine promises its callers the whole
 * min_bytes span is readable, so validate the interval, not just its start. */
static const uint8_t* tm_live_guest_ptr(void* user, uint32_t location,
                                        uint32_t offset, uint32_t min_bytes)
{
    (void)user;
    if (!vm_base) return nullptr;
    /* The engine's `location` comes straight from the RSX DMA context selector,
     * so it is authoritative -- use it rather than a heuristic.
     * cellGcmResolveOffset() prefers VRAM for any page the guest ever derived
     * from a local EA, which is right for a title that keeps its data there and
     * wrong here: it was mapping this title's MAIN-memory textures into local
     * memory, where they read as garbage, every decode failed, and the engine
     * fell back to its 1x1 white texture -- which is exactly the flat white the
     * geometry came out in. Ask the IO table for main memory. */
    uint32_t ea;
    if (location == 0) {
        ea = cellGcmResolveLocated(1, offset);          /* RSX local VRAM */
    } else {
        ea = cellGcmResolveIO(offset);                  /* main, via the IO table */
        if (!ea) ea = cellGcmResolveLocated(0, offset); /* unmapped: old behaviour */
    }
    const bool ok = ea && ea != 0xFFFFFFFFu &&
                    (uint64_t)ea + min_bytes <= 0x100000000ull;
    /* TM_LIVE_PTR_DBG=1: the engine falls back to a 1x1 white texture whenever a
     * resolve fails, so a failing callback and a missing texture look identical
     * from the picture. Count both sides. */
    { static int dbg = -1;
      if (dbg < 0) dbg = getenv("TM_LIVE_PTR_DBG") ? 1 : 0;
      if (dbg) {
          static long long okc[2] = {0,0}, failc[2] = {0,0}, n = 0;
          const int li = (location == 0) ? 0 : 1;
          if (ok) okc[li]++; else failc[li]++;
          if ((++n % 100000) == 0)
              fprintf(stderr, "[ptr] local ok=%lld fail=%lld | main ok=%lld fail=%lld"
                              " (last loc=%u off=0x%08X n=%u ea=0x%08X)\n",
                      okc[0], failc[0], okc[1], failc[1],
                      location, offset, min_bytes, ea), fflush(stderr);
      } }
    if (!ok) return nullptr;
    return (const uint8_t*)vm_base + ea;
}

/* The walker waits on cellGcm's kick event instead of a 1 ms Sleep: the title's
 * flush sets it when put moves (hle_extra.cpp, TM_GCM_FLUSH), so an idle walker
 * takes the new put at once. TM_FLUSH_KICK=0 brings the sleep back. */
extern "C" void cellGcm_fifo_kick_wait(unsigned ms);
static int s_flush_kick = -1;
extern "C" int tm_flush_kick_on(void)
{
    if (s_flush_kick < 0) { const char* e = getenv("TM_FLUSH_KICK"); s_flush_kick = e ? atoi(e) != 0 : 1; }
    return s_flush_kick;
}

/* TM_TOOLS=1: the developer's tools are on (tools\\run_game.ps1 sets it) */
static bool tm_tools() { static const bool on = [] { const char* e = getenv("TM_TOOLS"); return e && *e == '1'; }(); return on; }

/* Profile-guided optimisation of the Rust game code (tools\\pgo_rust.bat): the instrumented
 * build keeps its counters in memory and writes them at exit, but test runs are stopped from
 * outside. So: when a file "pgo_dump" appears in the working directory the counters are written
 * (default_*.profraw, or where LLVM_PROFILE_FILE says) and the file is removed. In an ordinary
 * build the symbol does not exist and the linker falls back to the stub. */
extern "C" int __llvm_profile_write_file(void);
extern "C" int tm_no_profile_write(void) { return -1; }
#pragma comment(linker, "/alternatename:__llvm_profile_write_file=tm_no_profile_write")
static void tm_pgo_tick()
{
    static unsigned n = 0;
    if ((++n & 511u) != 0) return;
    if (GetFileAttributesA("pgo_dump") == INVALID_FILE_ATTRIBUTES) return;
    const int r = __llvm_profile_write_file();
    DeleteFileA("pgo_dump");
    fprintf(stderr, "[pgo] profile counters %s\n", r == 0 ? "written" : "not written (not a profile-generating build)");
}

#include <set>
#include <vector>
#include <algorithm>
#include <mutex>
#include "ppu_recomp.h"
/* (2026-12-20: the memdiff.go / TM_WTRACE probes used for the "You Lose" blink were removed once it was found:
 * frame clock minimum, hle_extra.cpp. git history has them.) */

/* MEASUREMENT (2026-12-20): who writes a guest word. Armed by tm_blinkscan_frame on the one-bit
 * flags it found flipping (TM_BLINKSCAN=w). The host page is made read-only; a write into a
 * watched word logs the host instruction (offset from the exe base: tools\spikestack.py's map
 * names it), the value before and after, and the writing thread's guest stack chain, once per
 * host instruction. Other writes into the page pass (page opened, one instruction, closed). */
extern "C" PPU_THREAD_LOCAL ppu_context* g_active_ctx;
extern "C" void ppu_dump_guest_stack(ppu_context* ctx, const char* tag);
static uint32_t s_wt_ea[8]; static int s_wt_n; static uintptr_t s_wt_page[8];
static thread_local int t_wt_reprotect = -1; static thread_local int t_wt_hit = -1;
static uint32_t tm_wt_be32(uint32_t a) { const uint8_t* p = vm_base + a; return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
extern "C" unsigned long long ps3_ms_now(void);
/* The same trap on whole pages, put there by LD_FP_WATCH=1 (rsx_live_draw.c) when a fragment program that never changes was
 * found changed: who writes into it next. Every writing instruction once, with the host and the guest call chain. */
static uint32_t s_wr_ea[16], s_wr_len[16]; static std::atomic<int> s_wr_n; static thread_local int t_wr_page = -1, t_wr_hit = 0; static thread_local uint32_t t_wr_at;
static LONG CALLBACK tm_wrange_veh(PEXCEPTION_POINTERS ep)
{
    const EXCEPTION_RECORD* er = ep->ExceptionRecord; DWORD old;
    if (er->ExceptionCode == EXCEPTION_SINGLE_STEP && t_wr_page >= 0) {
        if (t_wr_hit) { t_wr_hit = 0; fprintf(stderr, "[wrange]   ... after: %08X %08X %08X %08X\n", tm_wt_be32(t_wr_at & ~15u), tm_wt_be32((t_wr_at & ~15u) + 4), tm_wt_be32((t_wr_at & ~15u) + 8), tm_wt_be32((t_wr_at & ~15u) + 12)); }
        VirtualProtect(vm_base + ((uint32_t)t_wr_page << 12), 4096, PAGE_READONLY, &old);
        t_wr_page = -1; return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (er->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || er->NumberParameters < 2 || er->ExceptionInformation[0] != 1) return EXCEPTION_CONTINUE_SEARCH;
    const uintptr_t at = (uintptr_t)er->ExceptionInformation[1];
    if (at < (uintptr_t)vm_base || at - (uintptr_t)vm_base >= 0x100000000ull) return EXCEPTION_CONTINUE_SEARCH;
    const uint32_t ea = (uint32_t)(at - (uintptr_t)vm_base);
    for (int i = 0; i < s_wr_n.load(); i++) {
        if ((ea >> 12) < (s_wr_ea[i] >> 12) || (ea >> 12) > ((s_wr_ea[i] + s_wr_len[i] - 1) >> 12)) continue;
        static std::mutex m; static std::set<uint64_t> seen;
        const uint64_t rip = (uint64_t)ep->ContextRecord->Rip, base = (uint64_t)(uintptr_t)GetModuleHandleW(NULL);
        std::lock_guard<std::mutex> lk(m);
        if (seen.size() < 64 && seen.insert(rip).second) {
            fprintf(stderr, "[wrange] %08X written at exe+0x%llX thread %lu guest lr %08X, before %08X %08X %08X %08X\n", ea, (unsigned long long)(rip - base), GetCurrentThreadId(),
                    g_active_ctx ? (uint32_t)g_active_ctx->lr : 0u, tm_wt_be32(ea & ~15u), tm_wt_be32((ea & ~15u) + 4), tm_wt_be32((ea & ~15u) + 8), tm_wt_be32((ea & ~15u) + 12));
            void* fr[24]; const USHORT nfr = RtlCaptureStackBackTrace(0, 24, fr, NULL); char s[1200]; int k = 0; s[0] = 0;
            for (USHORT f = 0; f < nfr && k < 1000; f++) { char nm[160]; k += snprintf(s + k, sizeof s - k, " %s", ps3_code_name(fr[f], nm, sizeof nm)); }
            fprintf(stderr, "[wrange]   host chain:%s\n", s);
            if (g_active_ctx) ppu_dump_guest_stack(g_active_ctx, "wrange");
            t_wr_hit = 1; t_wr_at = ea;
        }
        VirtualProtect(vm_base + (ea & ~4095u), 4096, PAGE_READWRITE, &old);
        t_wr_page = (int)(ea >> 12); ep->ContextRecord->EFlags |= 0x100;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
extern "C" void (*g_ld_fp_watch_hit)(uint32_t ea, uint32_t size);
static void tm_wrange_arm(uint32_t ea, uint32_t size)      /* the render thread only */
{
    const int n = s_wr_n.load(); if (n >= 16 || !size) return;
    for (int i = 0; i < n; i++) if (s_wr_ea[i] == ea) return;
    if (!n) AddVectoredExceptionHandler(1, tm_wrange_veh);
    s_wr_ea[n] = ea; s_wr_len[n] = size; s_wr_n.store(n + 1);
    for (uint32_t p = ea & ~4095u; p < ea + size; p += 4096) { DWORD old; VirtualProtect(vm_base + p, 4096, PAGE_READONLY, &old); }
    fprintf(stderr, "[wrange] write trap on %08X..%08X\n", ea, ea + size);
}
static const int s_wr_set = (g_ld_fp_watch_hit = tm_wrange_arm, 0);
static LONG CALLBACK tm_wtrace_veh(PEXCEPTION_POINTERS ep)
{
    const EXCEPTION_RECORD* er = ep->ExceptionRecord;
    if (er->ExceptionCode == EXCEPTION_SINGLE_STEP && t_wt_reprotect >= 0) {
        if (t_wt_hit >= 0) { fprintf(stderr, "[wtrace]   ... after: %08X\n", tm_wt_be32(s_wt_ea[t_wt_hit])); t_wt_hit = -1; }
        DWORD old; VirtualProtect((void*)s_wt_page[t_wt_reprotect], 4096, PAGE_READONLY, &old);
        t_wt_reprotect = -1; return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (er->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || er->NumberParameters < 2 || er->ExceptionInformation[0] != 1) return EXCEPTION_CONTINUE_SEARCH;
    const uintptr_t at = (uintptr_t)er->ExceptionInformation[1];
    for (int i = 0; i < s_wt_n; i++) {
        if ((at & ~(uintptr_t)4095) != s_wt_page[i]) continue;
        for (int j = 0; j < s_wt_n; j++) {
            const uintptr_t target = (uintptr_t)(vm_base + s_wt_ea[j]);
            if (!(at + 8 > target && at < target + 4)) continue;
            static std::mutex m; static std::set<uint64_t> seen;
            const uint64_t rip = (uint64_t)ep->ContextRecord->Rip, base = (uint64_t)(uintptr_t)GetModuleHandleW(NULL);
            std::lock_guard<std::mutex> lk(m);
            /* TM_WTRACE_ALL=1: a short line for every write, with the time (ps3_ms_now, the SPU DMA trace's clock) */
            static int all = -1; if (all < 0) all = getenv("TM_WTRACE_ALL") ? 1 : 0;
            if (all) {
                fprintf(stderr, "[wtrace-all] %llu guest 0x%08X write thread %lu lr 0x%08X before %08X\n", ps3_ms_now(), s_wt_ea[j],
                        GetCurrentThreadId(), g_active_ctx ? (uint32_t)g_active_ctx->lr : 0u, tm_wt_be32(s_wt_ea[j])); }
            if (seen.size() < 48 && seen.insert(rip).second) {
                HMODULE mod = NULL; char mname[MAX_PATH] = "?";
                if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)rip, &mod) && mod) {
                    GetModuleFileNameA(mod, mname, sizeof mname); }
                const char* mshort = strrchr(mname, '\\') ? strrchr(mname, '\\') + 1 : mname;
                fprintf(stderr, "[wtrace] guest 0x%08X written at %s+0x%llX (exe+0x%llX) thread %lu guest lr 0x%08X, before %08X\n",
                        s_wt_ea[j], mshort, (unsigned long long)(rip - (uint64_t)(uintptr_t)mod), (unsigned long long)(rip - base), GetCurrentThreadId(),
                        g_active_ctx ? (uint32_t)g_active_ctx->lr : 0u, tm_wt_be32(s_wt_ea[j]));
                { /* the host call chain: who called the copy */
                    void* fr[24]; const USHORT nfr = RtlCaptureStackBackTrace(0, 24, fr, NULL);
                    for (USHORT f = 0; f < nfr; f++) { char n2[MAX_PATH]; fprintf(stderr, "[wtrace]     #%u %s\n", (unsigned)f, ps3_code_name(fr[f], n2, sizeof n2)); } }
                if (g_active_ctx) ppu_dump_guest_stack(g_active_ctx, "wtrace");
                t_wt_hit = j;
            }
        }
        DWORD old; VirtualProtect((void*)s_wt_page[i], 4096, PAGE_READWRITE, &old);
        t_wt_reprotect = i; ep->ContextRecord->EFlags |= 0x100;   /* trap after this one instruction */
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
/* MEASUREMENT (2026-12-21, map 2's NaN car position): TM_FPE_TRAP=1 -> on the game thread (Havok runs there,
 * TM_HAVOK_PPU), every SSE invalid operation (0/0, inf-inf, sqrt(-x), 0*inf, compares of a NaN) raises an
 * exception; each site is logged once with the time and the guest call chain, then counted, and the operation
 * is let through (masked for one instruction, then the trap is re-armed). A NaN that ends up as a position starts
 * at one of these sites. */
#include <xmmintrin.h>
extern "C" uint32_t ppu_prof_resolve_host(void* ra); extern "C" uint32_t tm_step_count(void);
static thread_local int t_fpe_rearm = 0;
static int s_fpe_on;
static unsigned s_fpe_mask = 0x80u;   /* MXCSR mask bits trapped: TM_FPE_TRAP=1 invalid (0x80), =2 divide by zero (0x200), =3 both */
static LONG CALLBACK tm_fpe_veh(PEXCEPTION_POINTERS ep)
{
    const DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code == EXCEPTION_SINGLE_STEP && t_fpe_rearm) {
        ep->ContextRecord->MxCsr &= ~s_fpe_mask; ep->ContextRecord->MxCsr &= ~0x3Fu; t_fpe_rearm = 0;
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (code != STATUS_FLOAT_INVALID_OPERATION && code != STATUS_FLOAT_MULTIPLE_TRAPS && code != STATUS_FLOAT_DIVIDE_BY_ZERO) return EXCEPTION_CONTINUE_SEARCH;
    const uint64_t rip = (uint64_t)ep->ContextRecord->Rip, base = (uint64_t)(uintptr_t)GetModuleHandleW(NULL);
    static std::mutex m; static uint64_t sites[2048]; static long cnt[2048]; static int ns; static uint64_t last;
    { std::lock_guard<std::mutex> lk(m);
      int k = 0; for (; k < ns; k++) if (sites[k] == rip) break;
      if (k == ns && ns < 2048) { sites[ns] = rip; cnt[ns] = 0; ns++;
          fprintf(stderr, "[fpe] %llu ms, physics step %u: new %s site exe+0x%llX in guest func 0x%08X, guest lr 0x%08X\n", ps3_ms_now(),
                  tm_step_count(), code == STATUS_FLOAT_DIVIDE_BY_ZERO ? "divide-by-zero" : "invalid-op",
                  (unsigned long long)(rip - base), ppu_prof_resolve_host((void*)(uintptr_t)rip), g_active_ctx ? (uint32_t)g_active_ctx->lr : 0u);
          if (g_active_ctx && ns <= 400) ppu_dump_guest_stack(g_active_ctx, "fpe"); }
      if (k < 2048) cnt[k]++;
      const uint64_t now = ps3_ms_now();
      if (now - last > 10000u) { last = now; fprintf(stderr, "[fpe] %llu ms: counts", now);
          for (int i = 0; i < ns; i++) fprintf(stderr, " %llX=%ld", (unsigned long long)(sites[i] - base), cnt[i]); fputc(10, stderr); } }
    ep->ContextRecord->MxCsr |= s_fpe_mask; /* masked for this one instruction */
    ep->ContextRecord->MxCsr &= ~0x3Fu;     /* and the sticky flags cleared */
    ep->ContextRecord->EFlags |= 0x100;     /* trap after it: re-arm */
    t_fpe_rearm = 1;
    return EXCEPTION_CONTINUE_EXECUTION;
}
static void tm_fpe_arm_mode(int m);
static void tm_fpe_arm_this_thread(void)
{
    const char* e = getenv("TM_FPE_TRAP"); tm_fpe_arm_mode(e ? atoi(e) : 1);
}
/* also armed from hle_extra.cpp's body watch (TM_WATCH_ARM: once the watched body falls deep) */
extern "C" void tm_fpe_arm_now(int m) { tm_fpe_arm_mode(m); }
static void tm_fpe_arm_mode(int m)
{
    s_fpe_mask = (m & 1 ? 0x80u : 0u) | (m & 2 ? 0x200u : 0u); if (!s_fpe_mask) s_fpe_mask = 0x80u;
    if (!s_fpe_on) { s_fpe_on = 1; AddVectoredExceptionHandler(1, tm_fpe_veh); }
    _mm_setcsr(_mm_getcsr() & ~0x3Fu & ~s_fpe_mask);   /* flags cleared, the chosen exceptions unmasked */
    fprintf(stderr, "[fpe] invalid-operation traps on (game thread)\n");
}
static void tm_wtrace_arm(const uint32_t* ea, int n)
{
    if (s_wt_n || n <= 0) return;
    for (int i = 0; i < n && s_wt_n < 8; i++) { s_wt_ea[s_wt_n] = ea[i]; s_wt_page[s_wt_n] = (uintptr_t)(vm_base + ea[i]) & ~(uintptr_t)4095; s_wt_n++; }
    AddVectoredExceptionHandler(1, tm_wtrace_veh);
    for (int i = 0; i < s_wt_n; i++) { DWORD old; VirtualProtect((void*)s_wt_page[i], 4096, PAGE_READONLY, &old); }
    for (int i = 0; i < s_wt_n; i++) fprintf(stderr, "[wtrace] watching guest 0x%08X\n", s_wt_ea[i]);
}

/* MEASUREMENT (2026-12-20, the blink again): blinkscan.go in the run folder -> over the next 64
 * game frames every 32-bit word of main memory is compared with the frame before, and two kinds
 * of word are printed: TOGGLES (exactly two values, flipping at least 4 times, every run 3..16
 * frames long: an on/off state) and SAWTEETH (a float that went up by this frame's ticks, or
 * ticks/60, on most frames and fell back at least twice: a timer that wraps). Slow while it runs
 * (a 256 MB compare a frame). */
extern "C" void tm_blinkscan_frame(void)
{
    /* runs are measured in ticks, not frames: the scan itself slows the frames (more ticks each) */
    struct St { uint32_t v0, v1; uint16_t mint, maxt; uint32_t lastt; uint8_t nchg, nstep, njump, bad; };
    static int phase = -1; static unsigned n; static std::vector<uint8_t*> snapb; static uint32_t T;   /* ticks x 16 so far */
    static std::vector<St*> blk;   /* per 64 KB of guest memory, allocated on its first change */
    static float tk[80];
    const uint32_t lo = 0x00010000u, hi = 0xC0000000u, B = 0x10000u;   /* all of main memory (heap at 0x40000000+), not RSX local */
    /* MEASUREMENT (2026-12-20, Evil HD / the car paint): TM_WTRACE=<ea>[,<ea>...] (hex, up to 8) arms the write trace on
     * those guest words 300 frames in (the menus: before a match loads), e.g. RSX local memory at 0xC0000000 + offset. */
    { static int armed; static unsigned fr;
      { static int fpe_armed; extern volatile long g_tm_frame_upd;   /* armed once a match runs: menus filled the table */
        if (!fpe_armed && g_tm_frame_upd > 0 && getenv("TM_FPE_TRAP")) { fpe_armed = 1; tm_fpe_arm_this_thread(); } }
      if (!armed && ++fr >= 300u) { armed = 1; const char* e = getenv("TM_WTRACE");
          if (e && *e) { uint32_t ea[8]; int na = 0; const char* q = e;
              while (*q && na < 8) { char* end; unsigned long v = strtoul(q, &end, 16); if (end == q) break; ea[na++] = (uint32_t)v; q = *end == ',' ? end + 1 : end; }
              tm_wtrace_arm(ea, na); } } }
    if (!getenv("TM_BLINKSCAN")) return;
    if (phase < 0) { if ((++n & 15u) || GetFileAttributesA("blinkscan.go") == INVALID_FILE_ATTRIBUTES) return;
                     DeleteFileA("blinkscan.go"); phase = 0; }
    auto be32 = [](const uint8_t* p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; };
    auto asf = [](uint32_t v) { float f; memcpy(&f, &v, 4); return f; };
    float ticks; { const uint32_t t = be32(vm_base + TM_ADDR_BLINKSCAN_TICKS); memcpy(&ticks, &t, 4); }   /* the ticks of the frame whose writes are seen now */
    auto each_run = [&](auto&& fn) {
        for (uint32_t a = lo; a < hi;) {
            MEMORY_BASIC_INFORMATION mbi; if (!VirtualQuery(vm_base + a, &mbi, sizeof mbi)) break;
            uint32_t end = (uint32_t)((uint8_t*)mbi.BaseAddress - vm_base) + (uint32_t)mbi.RegionSize; if (end > hi) end = hi;
            if (mbi.State == MEM_COMMIT && mbi.Protect && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) fn(a, end);
            a = end;
        }
    };
    if (phase == 0) {
        for (St* s : blk) free(s);
        for (uint8_t* s : snapb) free(s);
        blk.assign(hi / B, nullptr); snapb.assign(hi / B, nullptr); T = 0;
        size_t total = 0;
        each_run([&](uint32_t a, uint32_t end) {
            for (uint32_t k = a / B; k * B < end; k++) {
                if (!snapb[k]) { snapb[k] = (uint8_t*)calloc(B, 1); total += B; }
                const uint32_t x0 = k * B > a ? k * B : a, x1 = (k + 1) * B < end ? (k + 1) * B : end;
                if (snapb[k]) memcpy(snapb[k] + (x0 - k * B), vm_base + x0, x1 - x0);
            } });
        fprintf(stderr, "[blinkscan] watching %.0f MB of guest memory\n", total / 1048576.0);
        phase = 1; return;
    }
    tk[phase] = ticks; T += (uint32_t)(ticks * 16.0f + 0.5f);
    each_run([&](uint32_t a, uint32_t end) {
        for (uint32_t q = a; q + 4 <= end; q += 4) {
            uint8_t* sb = snapb[q / B]; if (!sb) { q = (q / B + 1) * B - 4; continue; }
            uint8_t* sp = sb + (q % B);
            if (*(const uint32_t*)sp == *(const uint32_t*)(vm_base + q)) continue;
            const uint32_t o = be32(sp), v = be32(vm_base + q);
            memcpy(sp, vm_base + q, 4);
            St*& b = blk[q / B];
            if (!b) { b = (St*)calloc(B / 4, sizeof(St)); if (!b) continue; }
            St& s = b[(q % B) / 4];
            if (!s.nchg) { s.v0 = o; s.v1 = v; s.mint = 0xFFFF; }
            else {
                if (v != s.v0 && v != s.v1) s.bad = 1;
                const uint32_t run = T - s.lastt; const uint16_t r16 = run > 0xFFFFu ? 0xFFFFu : (uint16_t)run;
                if (r16 < s.mint) s.mint = r16;
                if (r16 > s.maxt) s.maxt = r16;
            }
            s.lastt = T; if (s.nchg < 255) s.nchg++;
            const float fo = asf(o), fv = asf(v), d = fabsf(fv - fo);
            if (fv == fv && fo == fo && fabsf(fo) < 1e7f) {
                if (fabsf(d - ticks) < 0.001f || fabsf(d - ticks / 60.0f) < 0.00005f || fabsf(d - ticks / 30.0f) < 0.0001f) { if (s.nstep < 255) s.nstep++; }
                else if (s.njump < 255) s.njump++;
            }
        }
    });
    if (++phase <= 64) return;
    phase = -1;
    { char b[600]; int p = snprintf(b, sizeof b, "[blinkscan] ticks a frame:"); for (int f = 1; f <= 64 && p < 560; f++) p += snprintf(b + p, sizeof b - p, " %.1f", (double)tk[f]);
      fprintf(stderr, "%s (%.1f in all)\n", b, T / 16.0); }
    unsigned nt = 0, ns = 0;
    for (size_t k = 0; k < blk.size(); k++) {
        if (!blk[k]) continue;
        for (uint32_t i = 0; i < B / 4; i++) {
            const St& s = blk[k][i]; if (!s.nchg) continue;
            const uint32_t q = (uint32_t)(k * B + i * 4);
            /* on/off: two values, at least 4 flips, every run 6..48 ticks (the console's blink: ~16) */
            const bool toggle = !s.bad && s.nchg >= 4 && s.mint >= 6 * 16 && s.maxt <= 48 * 16;
            /* a float timer: steps of the tick (or tick/60, tick/30) on most changes, and a few jumps (wraps) */
            const bool saw = s.nstep >= 24 && s.njump >= 2 && s.njump <= 12;
            if (toggle && nt < 300) { nt++;
                fprintf(stderr, "[blinkscan] toggle 0x%08X %08X/%08X (%g/%g) %u flips, runs %.1f..%.1f ticks\n", q, s.v0, s.v1,
                        (double)asf(s.v0), (double)asf(s.v1), s.nchg, s.mint / 16.0, s.maxt / 16.0); }
            if (saw && ns < 300) { ns++;
                fprintf(stderr, "[blinkscan] timer 0x%08X now %g: %u tick steps, %u jumps\n", q,
                        (double)asf(be32(vm_base + q)), s.nstep, s.njump); }
        }
    }
    fprintf(stderr, "[blinkscan] done: %u toggles, %u timers printed\n", nt, ns);
    /* TM_BLINKSCAN=w: one-bit flags in the heap (not the command buffers from 0x4E900000) flipping
     * every 12..20 ticks like the blink -> watch who writes them */
    if (const char* e = getenv("TM_BLINKSCAN")) if (e[0] == 'w') {
        uint32_t arm[8]; int na = 0;
        for (size_t k = 0; k < blk.size() && na < 8; k++) {
            if (!blk[k]) continue;
            for (uint32_t i = 0; i < B / 4 && na < 8; i++) {
                const St& s = blk[k][i]; const uint32_t q = (uint32_t)(k * B + i * 4), x = s.v0 ^ s.v1;
                if (s.nchg >= 4 && !s.bad && x && !(x & (x - 1)) && q >= 0x40000000u && q < 0x4E900000u &&
                    s.mint >= 12 * 16 && s.maxt <= 20 * 16) arm[na++] = q;
            }
        }
        tm_wtrace_arm(arm, na);
    }
}

/* Guest-memory search and patch, for finding a title setting:
 *   memscan.txt  "<u32|f32|u8> v0 v1 ... [@lo-hi]"   every address where those consecutive
 *                big-endian values stand is logged ("[memscan] 0x...", at most 256)
 *   mempoke.txt  "<addr> <u32|f32|u8> v0 v1 ..."      written there
 * Both files are looked for in the working directory about once a second and deleted. */
static void tm_memtool_tick()
{
    static unsigned n = 0;
    if ((++n & 511u) != 0 || !vm_base) return;
    if (GetFileAttributesA("memscan.txt") != INVALID_FILE_ATTRIBUTES) {
        char line[512] = {0}; FILE* f = fopen("memscan.txt", "rb");
        if (f) { fread(line, 1, sizeof line - 1, f); fclose(f); }
        DeleteFileA("memscan.txt");
        char type[8] = {0}; uint8_t pat[256]; size_t np = 0; int used = 0;
        unsigned long long lo = 0x10000ull, hi = 0x100000000ull;
        const char* p = line;
        if (sscanf(p, "%7s%n", type, &used) == 1) {
            p += used;
            for (;;) {
                while (*p == ' ') p++;
                if (*p == '@') { sscanf(p + 1, "%llx-%llx", &lo, &hi); break; }
                char tok[64]; if (sscanf(p, "%63s%n", tok, &used) != 1) break;
                p += used;
                if (!strcmp(type, "f32")) { const float v = (float)atof(tok); uint32_t u; memcpy(&u, &v, 4);
                    if (np + 4 <= sizeof pat) { pat[np++] = (uint8_t)(u >> 24); pat[np++] = (uint8_t)(u >> 16); pat[np++] = (uint8_t)(u >> 8); pat[np++] = (uint8_t)u; } }
                else if (!strcmp(type, "u32")) { const uint32_t u = (uint32_t)strtoul(tok, 0, 0);
                    if (np + 4 <= sizeof pat) { pat[np++] = (uint8_t)(u >> 24); pat[np++] = (uint8_t)(u >> 16); pat[np++] = (uint8_t)(u >> 8); pat[np++] = (uint8_t)u; } }
                else if (np < sizeof pat) pat[np++] = (uint8_t)strtoul(tok, 0, 0);
            }
        }
        unsigned hits = 0;
        const size_t step = !strcmp(type, "u8") ? 1 : 4;
        unsigned long long a = lo;
        while (np && a < hi && hits < 256u) {
            MEMORY_BASIC_INFORMATION mbi;
            if (!VirtualQuery(vm_base + a, &mbi, sizeof mbi)) break;
            const unsigned long long r0 = (unsigned long long)((uint8_t*)mbi.BaseAddress - vm_base);
            unsigned long long r1 = r0 + mbi.RegionSize; if (r1 > hi) r1 = hi;
            const bool readable = mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && mbi.Protect != 0;
            if (readable)
                for (unsigned long long q = (a + step - 1) & ~(unsigned long long)(step - 1); q + np <= r1 && hits < 256u; q += step)
                    if (vm_base[q] == pat[0] && !memcmp(vm_base + q, pat, np)) { fprintf(stderr, "[memscan] 0x%08llX\n", q); hits++; }
            a = r1;
        }
        fprintf(stderr, "[memscan] '%s': %u hits\n", line, hits);
    }
    if (GetFileAttributesA("mempoke.txt") != INVALID_FILE_ATTRIBUTES) {
        char line[512] = {0}; FILE* f = fopen("mempoke.txt", "rb");
        if (f) { fread(line, 1, sizeof line - 1, f); fclose(f); }
        DeleteFileA("mempoke.txt");
        unsigned long long addr = 0; char type[8] = {0}; int used = 0; const char* p = line;
        if (sscanf(p, "%llx %7s%n", &addr, type, &used) == 2 && addr >= 0x10000ull && addr < 0xFFFFFF00ull) {
            p += used; char tok[64];
            while (sscanf(p, "%63s%n", tok, &used) == 1) {
                p += used;
                if (!strcmp(type, "u8")) { vm_base[addr++] = (uint8_t)strtoul(tok, 0, 0); continue; }
                uint32_t u; if (!strcmp(type, "f32")) { const float v = (float)atof(tok); memcpy(&u, &v, 4); } else u = (uint32_t)strtoul(tok, 0, 0);
                vm_base[addr] = (uint8_t)(u >> 24); vm_base[addr + 1] = (uint8_t)(u >> 16); vm_base[addr + 2] = (uint8_t)(u >> 8); vm_base[addr + 3] = (uint8_t)u;
                addr += 4;
            }
            fprintf(stderr, "[mempoke] '%s' done\n", line);
        }
    }
}

/* Where the frame's threads run. TM_CPU=<mode> (not set: 6 on a processor with six performance cores
 * or more, else 0):
 *   0  nothing: the scheduler places every thread as it likes
 *   1  the whole process on the performance cores (SetProcessDefaultCpuSets)
 *   2  the game thread and the render thread on the performance cores, declared high QoS
 *   3  as 2, and those two at above-normal priority
 *   4  as 2, and the six SPU job workers too (the game thread waits for their jobs four times a
 *      frame; on an efficiency core a job takes up to twice as long)
 *   5  as 4, and the SPU task threads (physics)
 *   6  the game thread and the render thread each on a performance core of its own, both of that
 *      core's logical processors, and nothing else of the process on those two cores: the frame
 *      is as long as the slower of the two, and a busy thread on the sibling logical processor
 *      costs a thread up to a third of its speed. SPU threads as in 5, on the other performance cores.
 * An efficiency core runs the translated game code at little more than half the speed, and the
 * frame is as long as the game thread's work; nothing here tells Windows which of the process's
 * forty threads those are. One line at start says what was found and done. */
static ULONG s_tm_pcore_ids[128]; static ULONG s_tm_pcore_n; static int s_tm_cpu_mode = -1; static int s_tm_cpu_hybrid;
/* mode 6: the two best performance cores (all their logical processors), one for the game thread
 * and one for the render thread; the other performance cores; and everything but those two cores. */
static ULONG s_tm_own_ids[2][8]; static ULONG s_tm_own_n[2];
static ULONG s_tm_prest_ids[128]; static ULONG s_tm_prest_n;
static ULONG s_tm_rest_ids[256]; static ULONG s_tm_rest_n;
static void tm_cpu_init(void)
{
    if (s_tm_cpu_mode >= 0) return;
    const char* e = getenv("TM_CPU"); s_tm_cpu_mode = e ? atoi(e) : -2;      /* -2: decided below */
    if (s_tm_cpu_mode < 0) s_tm_cpu_mode = -2;      /* any negative value means "decide": init must end >= 0 */
    ULONG len = 0;
    GetSystemCpuSetInformation(NULL, 0, &len, GetCurrentProcess(), 0);
    unsigned char* buf = len ? (unsigned char*)malloc(len) : NULL;
    unsigned n_all = 0, max_class = 0, min_class = 255;
    /* a core is (processor group, core index): CoreIndex is relative to its group */
    struct Core { unsigned group, core, sched; } best[2] = { { 0xFFFFu, 0xFFFFu, 0 }, { 0xFFFFu, 0xFFFFu, 0 } };
    auto same = [](const Core& c, unsigned g, unsigned k) { return c.group == g && c.core == k; };
    if (buf && GetSystemCpuSetInformation((PSYSTEM_CPU_SET_INFORMATION)buf, len, &len, GetCurrentProcess(), 0)) {
        for (ULONG off = 0; off < len; ) {
            const SYSTEM_CPU_SET_INFORMATION* ci = (const SYSTEM_CPU_SET_INFORMATION*)(buf + off);
            if (ci->Type == CpuSetInformation) {
                n_all++;
                if (ci->CpuSet.EfficiencyClass > max_class) max_class = ci->CpuSet.EfficiencyClass;
                if (ci->CpuSet.EfficiencyClass < min_class) min_class = ci->CpuSet.EfficiencyClass;
            }
            if (!ci->Size) break;
            off += ci->Size;
        }
        for (ULONG off = 0; off < len; ) {
            const SYSTEM_CPU_SET_INFORMATION* ci = (const SYSTEM_CPU_SET_INFORMATION*)(buf + off);
            if (ci->Type == CpuSetInformation && ci->CpuSet.EfficiencyClass == max_class && s_tm_pcore_n < 128u) {
                s_tm_pcore_ids[s_tm_pcore_n++] = ci->CpuSet.Id;
                /* the two cores the system rates highest (SchedulingClass), the later core on a tie:
                 * core 0 is where everything else in the system likes to run */
                const unsigned grp = ci->CpuSet.Group, core = ci->CpuSet.CoreIndex, sched = ci->CpuSet.SchedulingClass;
                if (!same(best[0], grp, core) && !same(best[1], grp, core)) {
                    if (best[0].core == 0xFFFFu || sched >= best[0].sched) { best[1] = best[0]; best[0] = Core{ grp, core, sched }; }
                    else if (best[1].core == 0xFFFFu || sched >= best[1].sched) { best[1] = Core{ grp, core, sched }; }
                }
            }
            if (!ci->Size) break;
            off += ci->Size;
        }
        for (ULONG off = 0; off < len; ) {
            const SYSTEM_CPU_SET_INFORMATION* ci = (const SYSTEM_CPU_SET_INFORMATION*)(buf + off);
            if (ci->Type == CpuSetInformation) {
                const unsigned grp = ci->CpuSet.Group, core = ci->CpuSet.CoreIndex; const int perf = ci->CpuSet.EfficiencyClass == max_class;
                int own = -1;
                if (perf && same(best[0], grp, core)) own = 0; else if (perf && same(best[1], grp, core)) own = 1;
                if (own >= 0) { if (s_tm_own_n[own] < 8u) s_tm_own_ids[own][s_tm_own_n[own]++] = ci->CpuSet.Id; }
                else {
                    if (s_tm_rest_n < 256u) s_tm_rest_ids[s_tm_rest_n++] = ci->CpuSet.Id;
                    if (perf && s_tm_prest_n < 128u) s_tm_prest_ids[s_tm_prest_n++] = ci->CpuSet.Id;
                }
            }
            if (!ci->Size) break;
            off += ci->Size;
        }
    }
    free(buf);
    s_tm_cpu_hybrid = n_all && max_class != min_class && s_tm_pcore_n && s_tm_pcore_n < n_all;
    /* Not set: mode 6 on a hybrid processor (performance and efficiency cores) with six performance
     * cores or more, counted by their logical processors (the other threads keep at least four
     * performance cores and all the efficiency cores). Measured in one match, the two settings in
     * turn every 100 frames (TM_AB), rooftops, i7-13700K: 4.0 to 5.3% less mean frame time than the
     * scheduler's own placement; modes 2, 4 and 5 gave 0.3 to 3.5%. Not measured on a processor of
     * one kind, where taking two whole cores from the SPU job threads may cost more than it gives:
     * the default stays 0 there (TM_CPU=6 asks for it). */
    if (s_tm_cpu_mode == -2) {
        const unsigned per_core = s_tm_own_n[0] ? (unsigned)s_tm_own_n[0] : 1u;
        s_tm_cpu_mode = (s_tm_cpu_hybrid && s_tm_own_n[0] && s_tm_own_n[1] && s_tm_pcore_n / per_core >= 6u) ? 6 : 0;
    }
    /* TM_PRIORITY (default 1 with 16 logical processors or more): the process above normal priority,
     * so a busy desktop (a browser, a recording) takes less out of the slowest frames. */
    { const char* p = getenv("TM_PRIORITY"); const int on = p ? atoi(p) != 0 : n_all >= 16u;
      if (on) SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS); }
    if (s_tm_cpu_mode == 6 && (!s_tm_own_n[0] || !s_tm_own_n[1] || !s_tm_prest_n)) s_tm_cpu_mode = 5;
    if (!s_tm_cpu_hybrid && s_tm_cpu_mode != 6) {
        fprintf(stderr, "[cpu] %u logical processors of one kind; TM_CPU=%d: threads are placed by the scheduler, the game and render threads before the others\n", n_all, s_tm_cpu_mode);
        s_tm_cpu_mode = 0; return; }
    if (s_tm_cpu_mode == 1) SetProcessDefaultCpuSets(GetCurrentProcess(), s_tm_pcore_ids, s_tm_pcore_n);
    fprintf(stderr, "[cpu] %u logical processors, %lu on performance cores; TM_CPU=%d: %s\n", n_all, (unsigned long)s_tm_pcore_n, s_tm_cpu_mode,
            s_tm_cpu_mode == 0 ? "threads are placed by the scheduler" : s_tm_cpu_mode == 1 ? "the whole process stays on the performance cores"
            : s_tm_cpu_mode == 2 ? "the game and render threads stay on the performance cores"
            : s_tm_cpu_mode == 3 ? "the game and render threads stay on the performance cores, above normal priority"
            : s_tm_cpu_mode == 4 ? "the game thread, the render thread and the six SPU job workers stay on the performance cores"
            : s_tm_cpu_mode == 5 ? "the game thread, the render thread, the six SPU job workers and the SPU task threads stay on the performance cores"
            : "the game thread and the render thread have a performance core each to themselves; SPU threads on the other performance cores");
    if (s_tm_cpu_mode == 6) fprintf(stderr, "[cpu] game thread: core %u (%lu logical), render thread: core %u (%lu logical); %lu logical processors for everything else\n",
                                    best[0].core, (unsigned long)s_tm_own_n[0], best[1].core, (unsigned long)s_tm_own_n[1], (unsigned long)s_tm_rest_n);
}
/* The calling thread on a set of processors: 0 wherever the scheduler likes, 1 the performance
 * cores, 2 / 3 the game / render thread's own core, 4 the performance cores but those two. Done
 * once per thread and state. With TM_CPU_AB=1 and TM_AB (hle_extra.cpp) the placement is setting 1
 * and the scheduler's own choice setting 0, in turn. (Until 2026-12-19 09:00 plain TM_AB did this,
 * so every other in-run A/B also moved the threads with its setting: a bias of about 4.5% for
 * setting 1, the placement's own effect.) */
extern "C" int tm_ab_phase(void);
extern "C" int tm_own_priority(void) { return ps3_own_priority(); }      /* for hle_extra.cpp, which has no windows.h */
#include "tm_unpacker.h"      /* the game's archives, unpacked on a thread of their own */
#include "tm_warm.h"          /* the program's own pages in memory before they are needed */
extern "C" __declspec(thread) int g_host_own_core;    /* ps3recomp sys_timer.c */
extern "C" __declspec(thread) int g_ppu_spin_waits;   /* ps3recomp sys_event.c */
static int tm_cpu_ab_off(void)
{
    static int ab = -1; if (ab < 0) ab = (getenv("TM_AB") && getenv("TM_CPU_AB")) ? 1 : 0;
    return ab && !tm_ab_phase();
}
static void tm_cpu_place(int where, int priority)
{
    static thread_local int applied = -1;
    if (tm_cpu_ab_off()) where = 0;
    if (where == applied) return;
    applied = where;
    const ULONG* ids = where == 1 ? s_tm_pcore_ids : where == 2 ? s_tm_own_ids[0] : where == 3 ? s_tm_own_ids[1] : where == 4 ? s_tm_prest_ids : NULL;
    const ULONG n = where == 1 ? s_tm_pcore_n : where == 2 ? s_tm_own_n[0] : where == 3 ? s_tm_own_n[1] : where == 4 ? s_tm_prest_n : 0;
    SetThreadSelectedCpuSets(GetCurrentThread(), ids, n);
    THREAD_POWER_THROTTLING_STATE st; memset(&st, 0, sizeof st);
    st.Version = THREAD_POWER_THROTTLING_CURRENT_VERSION; st.ControlMask = where ? THREAD_POWER_THROTTLING_EXECUTION_SPEED : 0; st.StateMask = 0;
    SetThreadInformation(GetCurrentThread(), ThreadPowerThrottling, &st, sizeof st);
    if (priority) SetThreadPriority(GetCurrentThread(), where ? THREAD_PRIORITY_ABOVE_NORMAL : THREAD_PRIORITY_NORMAL);
}
/* Called by the game thread and the render thread (which says so once: tm_cpu_render_thread) on
 * themselves, every frame: cheap once applied. */
static thread_local int s_tm_cpu_is_render;
extern "C" int g_gcm_idle_spin_us;                             /* cellGcmSys.c: how long the walker looks for work before it sleeps */
static volatile DWORD s_tm_render_tid; static HANDLE s_tm_render_h;
static volatile int s_tm_render_prio = THREAD_PRIORITY_NORMAL;     /* what the render thread has set for itself */
/* TM_CORE_PRIO (default 1; 0: normal). See tm_cpu_this_thread. */
static int tm_core_prio(void) { static int cp = -1; if (cp < 0) { const char* e = getenv("TM_CORE_PRIO"); cp = e ? atoi(e) : 1; } return cp; }
extern "C" void tm_cpu_this_thread(void)
{
    tm_cpu_init();
    if (s_tm_cpu_mode < 2) {
        /* No core of their own (six or eight cores of one kind, a small laptop): then at least the higher priority. At the same one as six to
         * sixteen job workers, which Windows raises for a moment whenever it wakes them, the workers went first. */
        static thread_local bool done = false;
        if (!done) { done = true; if (tm_core_prio()) { if (s_tm_cpu_is_render) s_tm_render_prio = THREAD_PRIORITY_HIGHEST; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); } }
        return;
    }
    if (s_tm_cpu_mode == 6) {
        /* a core of its own: its event-queue waits may spin before they sleep (ps3recomp sys_event.c) */
        if (!s_tm_cpu_is_render) g_ppu_spin_waits = 1;
        g_host_own_core = 1;          /* and neither of the two ever yields it (ps3_host_yield.h) */
        if (!s_tm_cpu_is_render) {          /* the game thread also keeps everything else off the two cores */
            static int rest_on = -1; const int want = tm_cpu_ab_off() ? 0 : 1;
            if (want != rest_on) { rest_on = want; SetProcessDefaultCpuSets(GetCurrentProcess(), want ? s_tm_rest_ids : NULL, want ? s_tm_rest_n : 0); }
        }
        tm_cpu_place(s_tm_cpu_is_render ? 3 : 2, 0);
        if (s_tm_cpu_is_render && !s_tm_render_tid) {
            s_tm_render_h = OpenThread(THREAD_SET_INFORMATION, FALSE, GetCurrentThreadId()); s_tm_render_tid = GetCurrentThreadId();
            const char* e = getenv("GCM_IDLE_SPIN_US"); g_gcm_idle_spin_us = e ? atoi(e) : 3000; }
        /* TM_CORE_PRIO (default 1): both threads at the highest normal priority. Their cores are only
         * kept free of this process's other threads: another program's thread that lands on one shares
         * it by turns when its priority is no lower for the moment (Windows raises a thread that has
         * just been woken), and a turn is 10 to 30 ms. 2026-12-21, recorded matches: a 1 ms wait of the
         * render thread that took 23 ms, game frames of 45 ms with nothing in them. Neither thread has
         * anything to wait for on the other's core, so nobody is starved by it. */
        { static thread_local int prio_on = 0; const int want = tm_core_prio() && !tm_cpu_ab_off();
          if (want != prio_on) { prio_on = want; const int p = want ? THREAD_PRIORITY_HIGHEST : THREAD_PRIORITY_NORMAL;
              if (s_tm_cpu_is_render) s_tm_render_prio = p;
              SetThreadPriority(GetCurrentThread(), p); } }
        return;
    }
    tm_cpu_place(1, s_tm_cpu_mode == 3);
}
/* The game thread waits for the render thread to take its commands, and that is a matter of microseconds -- unless the
 * render thread, woken long ago, does not get its processor (once or twice in a match: 15 to 30 ms, another thread's
 * whole turn). Called from those waits with the time they have taken so far. After 3 ms the render thread gets the highest
 * priority there is until it has moved, which makes Windows place it again at once. TM_STANDOFF=0 off, 1 (default) this,
 * 2 instead of it who was using the processors ([stand-off] lines, the first 24), 3 both. A picture of all threads takes
 * the waiting game thread several ms itself, twice: only when asked for (the first 24 such waits of a run paid them until 2026-12-22). */
extern "C" __declspec(dllimport) LONG __stdcall NtQuerySystemInformation(int, void*, ULONG, ULONG*);
#pragma comment(lib, "ntdll.lib")
namespace {
struct SoThread { LONGLONG kernel, user, create; ULONG wait_time; void* start; HANDLE pid, tid; LONG prio, base; ULONG switches, state, reason; };
struct SoProc { ULONG next, n; LONGLONG res[3], create, user, kernel; USHORT name_len, name_max; WCHAR* name; LONG base; HANDLE pid, parent; ULONG handles, session; ULONG_PTR key;
                SIZE_T vm[2]; ULONG faults; SIZE_T mem[9]; LONGLONG io[6]; SoThread t[1]; };
static char* so_snap(ULONG* got) { ULONG n = 4u << 20; char* b = (char*)malloc(n); if (b && NtQuerySystemInformation(5 /* SystemProcessInformation */, b, n, got) < 0) { free(b); b = NULL; } return b; }
struct SoRow { LONGLONG d; DWORD pid, tid; LONG prio; char name[40]; };
}
extern "C" void tm_standoff(int site, double ms, int over)
{
    static int on = -1, said; static char* first; static double t_first; static int boosted;
    if (on < 0) { const char* e = getenv("TM_STANDOFF"); on = e ? atoi(e) : 1; }
    if (!on || !s_tm_render_h) return;
    if (!over) {
        if (ms >= 3.0 && !boosted && (on & 1)) { boosted = 1; SetThreadPriority(s_tm_render_h, THREAD_PRIORITY_TIME_CRITICAL); }
        if (ms >= 3.0 && !first && said < 24 && on >= 2) { ULONG g; first = so_snap(&g); t_first = ms; }
        return;
    }
    if (boosted) SetThreadPriority(s_tm_render_h, s_tm_render_prio);
    if (first) {
        ULONG g; char* now = so_snap(&g); said++;
        static SoRow r[4096]; int n = 0; LONG rs = -1, rp = 0; ULONG rr = 0;
        for (SoProc* p = (SoProc*)first; ; p = (SoProc*)((char*)p + p->next)) {
            for (ULONG i = 0; i < p->n; i++) if ((DWORD)(ULONG_PTR)p->t[i].tid == s_tm_render_tid) { rs = (LONG)p->t[i].state; rp = p->t[i].prio; rr = p->t[i].reason; }
            if (!p->next) break; }
        if (now) for (SoProc* p = (SoProc*)now; ; p = (SoProc*)((char*)p + p->next)) {
            SoProc* q = (SoProc*)first; while (q->pid != p->pid && q->next) q = (SoProc*)((char*)q + q->next);
            if (p->pid && q->pid == p->pid) for (ULONG i = 0; i < p->n; i++) for (ULONG k = 0; k < q->n; k++) if (q->t[k].tid == p->t[i].tid) {
                const LONGLONG d = p->t[i].kernel + p->t[i].user - q->t[k].kernel - q->t[k].user;
                if (d > 0 && n < 4096) { r[n].d = d; r[n].pid = (DWORD)(ULONG_PTR)p->pid; r[n].tid = (DWORD)(ULONG_PTR)p->t[i].tid; r[n].prio = q->t[k].prio;
                    int c = 0; for (; c < 39 && p->name && c < p->name_len / 2; c++) r[n].name[c] = (char)p->name[c]; r[n].name[c] = 0; n++; }
                break; }
            if (!p->next) break; }
        std::sort(r, r + n, [](const SoRow& a, const SoRow& b) { return a.d > b.d; });
        char line[1400]; int o = snprintf(line, sizeof line, "[stand-off] the game waited %.1f ms for the render thread (place %d%s); at %.1f ms that thread was in state %ld (1 ready, 2 running, 5 waiting: %lu), priority %ld. On the processors since:",
                                          ms, site, boosted ? ", raised at 3 ms" : "", t_first, (long)rs, (unsigned long)rr, (long)rp);
        for (int i = 0; i < n && i < 16 && o < 1300; i++) o += snprintf(line + o, sizeof line - o, " %s/%lu p%ld %.0f ms,", r[i].pid == GetCurrentProcessId() ? "own" : r[i].name, r[i].tid, (long)r[i].prio, r[i].d / 1e4);
        fprintf(stderr, "%s\n", line);
        free(first); first = NULL; free(now);
    }
    boosted = 0;
}
/* TM_SPIKESTACK=<ms> (measurement, 2026-12-20: what the game thread does in its 25-45 ms frames,
 * runs\long3_6): when a game frame has run <ms>, a watchdog suspends the game thread, takes its host
 * call stack (return addresses as offsets into the executable), resumes it, and prints
 * "[spike-stack] frame N +X ms: ..."; again 6 and 12 ms later in the same frame. tools\spikestack.py
 * names the addresses from the map file. Nothing is printed while the thread is suspended. */
static volatile LONG64 s_spk_t0;
static volatile LONG s_spk_frame;
static HANDLE s_spk_thread;
static double s_spk_qpf;
static DWORD WINAPI tm_spike_watch(LPVOID)
{
    const double thr = atof(getenv("TM_SPIKESTACK"));
    HANDLE tmr = CreateWaitableTimerExW(NULL, NULL, 0x00000002 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS);
    LONG last_frame = -1; int level = 0;
    for (;;) {
        if (tmr) { LARGE_INTEGER due; due.QuadPart = -5000; SetWaitableTimer(tmr, &due, 0, NULL, NULL, FALSE); WaitForSingleObject(tmr, INFINITE); }
        else Sleep(1);
        const LONG f = s_spk_frame;
        LARGE_INTEGER now; QueryPerformanceCounter(&now);
        const double ms = (double)(now.QuadPart - s_spk_t0) * 1000.0 / s_spk_qpf;
        if (f != last_frame) { last_frame = f; level = 0; }
        if (f <= 0 || level >= 3 || ms < thr + level * 6.0) continue;
        level++;
        DWORD64 ret[32]; int nr = 0;
        if (SuspendThread(s_spk_thread) == (DWORD)-1) continue;
        CONTEXT c; memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_FULL;
        if (GetThreadContext(s_spk_thread, &c)) {
            for (int d = 0; d < 32 && c.Rip; d++) {
                ret[nr++] = c.Rip;
                DWORD64 imgbase = 0;
                PRUNTIME_FUNCTION fe = RtlLookupFunctionEntry(c.Rip, &imgbase, NULL);
                if (!fe) { c.Rip = *(DWORD64*)c.Rsp; c.Rsp += 8; }
                else { void* hd = NULL; DWORD64 ef = 0; RtlVirtualUnwind(UNW_FLAG_NHANDLER, imgbase, c.Rip, fe, &c, &hd, &ef, NULL); }
            }
        }
        ResumeThread(s_spk_thread);
        const DWORD64 base = (DWORD64)GetModuleHandleA(NULL);
        char line[1024]; int k = snprintf(line, sizeof line, "[spike-stack] frame %ld +%.1f ms:", (long)f, ms);
        for (int i = 0; i < nr && k < (int)sizeof line - 24; i++)
            k += snprintf(line + k, sizeof line - k, " %llX", (unsigned long long)(ret[i] - base));
        fprintf(stderr, "%s\n", line);
    }
}
extern "C" void tm_spike_frame(void)
{
    static int on = -1;
    if (on < 0) {
        on = getenv("TM_SPIKESTACK") ? 1 : 0;
        if (on) {
            LARGE_INTEGER f; QueryPerformanceFrequency(&f); s_spk_qpf = (double)f.QuadPart;
            DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &s_spk_thread, 0, FALSE, DUPLICATE_SAME_ACCESS);
            CreateThread(NULL, 0, tm_spike_watch, NULL, 0, NULL);
            fprintf(stderr, "[spike-stack] watching game frames over %s ms\n", getenv("TM_SPIKESTACK"));
        }
    }
    if (!on) return;
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    s_spk_t0 = now.QuadPart;
    InterlockedIncrement(&s_spk_frame);
}
/* Called by an SPU job worker (kind 0, the six that stand for the SPUs; before every job) or an SPU
 * task thread (kind 1) on itself. */
extern "C" void tm_cpu_spu_thread(int kind)
{
    tm_cpu_init();
    if (s_tm_cpu_mode < (kind ? 5 : 4)) return;
    /* Not the SPU task threads in mode 6 (TM_CPU_TASKS=1 places them as mode 5 does): with Havok's
     * SPU tasks pinned to the performance cores, Havok's own check after a lock-line read of its job
     * queue state (spu_0004 0x0DB98, "[spu] HALT-ASSERT heqi") fired 100-317 times a match -- a race
     * in the emulated atomics that only shows when the tasks run fast and in parallel. Modes 0, 2 and
     * 4 (task threads left to the scheduler) never showed it. 2026-12-19. */
    if (kind && s_tm_cpu_mode == 6) {
        /* =ab: placed in TM_AB's setting 1 only (the task-exit fix of 2026-12-19 05:00 removed the
         * asserts above, so placing them is worth measuring again) */
        static int tasks = -1;
        if (tasks < 0) { const char* e = getenv("TM_CPU_TASKS"); tasks = !e ? 0 : e[0] == 'a' ? 2 : atoi(e) != 0; }
        if (!tasks) return;
        if (tasks == 2 && !tm_ab_phase()) { tm_cpu_place(0, 0); return; }
    }
    tm_cpu_place(s_tm_cpu_mode == 6 ? 4 : 1, 0);
}
/* Tried 2026-12-20 (TM_CPU_EDGE, removed): the six Edge-capable SPU job workers pinned one per
 * spare performance core (one logical processor each) -- in-run A/B on Park, mean frame time +3.7%
 * and frames over 16.7 ms 60 against 19: the scheduler's own placement on the twelve is better. */
extern "C" void (*g_spu_task_thread_hook)(void);
static void tm_cpu_spu_task_thread(void) { tm_cpu_spu_thread(1); }
/* TM_CPU_PM (2026-12-20; default 1, 0 = off, ab = TM_AB's setting 1 only): the SPURS policy-module
 * workers -- the title's audio mixer runs there, ~80% of a core -- on the spare performance cores
 * in mode 6, as the SPU job workers. Left to the scheduler they could land on an efficiency core:
 * Level 3 then had 1176 late audio blocks in a minute, 34 of them past the 40 ms grace, heard as
 * dropouts (runs\val2_3). No priority change: placement only. */
/* The renderer's second thread (rsx_live_draw.c, LD_REPLAY_THREAD): what it does not finish the render thread waits for at the
 * present, so it goes before the SPU job workers it shares the spare performance cores with. TM_CPU_RP=2: the render thread's own core
 * (its other logical processor); 0: wherever the scheduler likes. */
extern "C" void (*g_rp_place_hook)(void);
static void tm_cpu_replay_thread(void)
{
    static int m = -1; if (m < 0) { const char* e = getenv("TM_CPU_RP"); m = e ? atoi(e) : 1; }
    tm_cpu_init();
    if (!m || s_tm_cpu_mode < 2) return;
    tm_cpu_place(s_tm_cpu_mode == 6 ? (m == 2 ? 3 : 4) : 1, 1);
}
extern "C" void (*g_spurs_pm_thread_hook)(void);
/* The post-processing thread (SpuPostFX, func_0066A9D4) looks every 100 us whether the RSX has written its NOTIFY
 * (slot 0: the next pass, slot 1: another small job). A sleep that short is a spin that yields, all day long: it kept
 * a processor busy for nothing, and a thread that yields stays queued on the processor it is on -- behind whatever
 * long work got there, for 26 to 46 ms at a time and up to 800 while a match loads, with the RSX waiting for its
 * label. A thread that waits is woken on a free processor. So it waits here until the RSX has written (at most 2 ms,
 * for its way out at the end). TM_POSTFX_WAIT=0: the short sleeps, as before. */
#pragma comment(lib, "synchronization.lib")
extern "C" int (*g_ppu_usleep_hook)(ppu_context* ctx, uint64_t usec);
extern "C" void (*g_rsx_notify_hook)(uint32_t ea);
extern "C" uint32_t gcm_io_offset_to_ea(uint32_t io);
static volatile LONG s_tm_notify_gen;
static void tm_rsx_notify(uint32_t) { InterlockedIncrement(&s_tm_notify_gen); WakeByAddressAll((void*)&s_tm_notify_gen); }
extern "C" int tm_is_sound_driver(void);   /* hle_extra.cpp */
extern "C" void tm_bank_wait(ppu_context* ctx);   /* hle_extra.cpp: a bank is put away while the sound is dead */
/* The title's sound driver looks every 1000 us whether the mixer is through with the last two blocks, and only then hands it the next two (0x009ED740).
 * With many sounds at once that left the mixer without work for 1.5 ms after each of them, 6 % of its time, while it was short of time (12-22, story
 * event 1 with all weapons). So the driver looks again as soon as a run of the mixer has ended. TM_SOUND_WAKE=0: every 1000 us, as before. */
extern "C" void (*g_spurs_sound_ran)(void);
static volatile LONG s_tm_mixer_runs;
extern "C" int tm_mixer_start(void);
extern "C" int tm_mixer_run(void (*fn)(struct spu_context*), int image, const uint8_t* pm, uint32_t size, uint64_t data, uint32_t wid, uint32_t spurs_ea, uint32_t spu);
extern "C" int (*g_spurs_sound_run)(void (*fn)(struct spu_context*), int image, const uint8_t* pm, uint32_t size, uint64_t data, uint32_t wid, uint32_t spurs_ea, uint32_t spu);
static void tm_mixer_ran(void) { InterlockedIncrement(&s_tm_mixer_runs); WakeByAddressAll((void*)&s_tm_mixer_runs); }
static int tm_sound_driver_wait(uint64_t usec)
{
    if (!g_spurs_sound_ran || usec != 1000) return 0;
    static thread_local LONG seen;
    LONG now = s_tm_mixer_runs;
    if (now == seen) { WaitOnAddress((volatile void*)&s_tm_mixer_runs, &now, sizeof now, 1); now = s_tm_mixer_runs; }
    seen = now;                                         /* a run that ended since the driver's last look: it looks again without a wait */
    return 1;
}
/* A film is closed: the title (cellSurMixerFinalize, 0x00958EF0) lets go of the film's callback and gives the film's sound thread ten looks, 300 us apart,
 * to come out of it (bit 2 of [0x01A67920]); then it takes the film away, whether the thread is out or not. On the console the thread is out at once: it goes
 * before every other. Here it was once 20 ms late (12-23, j7s_c1_record_1; 1 of 37 films closed): it came back into a film that was gone and called what stood
 * in its place, and that was cellAudioQuit: no sound for the rest of the program, and the next match did not load. So the first look waits until the thread is
 * out, two seconds at most. TM_FILM_END_WAIT=0: ten looks, as before. */
extern "C" unsigned long long ps3_qpc_us(void);
static int tm_film_sound_out(ppu_context* ctx)
{
    static const bool on = !getenv("TM_FILM_END_WAIT") || atoi(getenv("TM_FILM_END_WAIT"));
    if (!on || (uint32_t)ctx->gpr[31]) return 0;        /* r31: which look this is */
    const unsigned long long t0 = ps3_qpc_us(); unsigned long long us = 0;
    while (vm_read8(0x01A67920u) & 4) { if ((us = ps3_qpc_us() - t0) > 2000000) break; Sleep(1); }
    if (us > 3000) fprintf(stderr, "[film] the end: its sound thread was %.1f ms on its way out%s\n", us / 1000., us > 2000000 ? " AND IS STILL IN IT: the film is taken away all the same" : "");
    return 0;
}
static int tm_usleep_hook(ppu_context* ctx, uint64_t usec)
{
    if (usec == 300 && (uint32_t)ctx->lr == 0x00958F74u) return tm_film_sound_out(ctx);
    if (tm_is_sound_driver()) {
        AUDIO_TRACE(AT_DRIVER_POLL, ctx->lr, usec);
        /* TM_SOUND_DIE=<seconds>: a test, the sound dies for good that long after its start (does the game go on without it?). */
        static const uint64_t die = getenv("TM_SOUND_DIE") ? GetTickCount64() + 1000ull * strtoull(getenv("TM_SOUND_DIE"), nullptr, 10) : ~0ull;
        if (GetTickCount64() > die) { fprintf(stderr, "[sound] TM_SOUND_DIE: the driver stops here\n"); fflush(stderr); Sleep(INFINITE); }
        if (tm_sound_driver_wait(usec)) return 1;
    }
    const uint32_t lr = (uint32_t)ctx->lr;
    if (lr == 0x009C5ED8u) { tm_bank_wait(ctx); return 0; }
    if (usec != 100 || lr < 0x0066A9D4u || lr > 0x0066AC64u) return 0;
    static uint32_t ea;
    if (!ea && !(ea = gcm_io_offset_to_ea(0x0F100000u))) return 0;
    LONG gen = s_tm_notify_gen;                         /* before the look at the slots: a NOTIFY after it ends the wait */
    MemoryBarrier();
    if (!vm_read64(ea + 8u) || !vm_read64(ea + 0x48u)) return 1;
    WaitOnAddress((volatile void*)&s_tm_notify_gen, &gen, sizeof gen, 2);
    return 1;
}
static void tm_cpu_pm_thread(void)
{
    tm_cpu_init();
    static int pm = -1;
    if (pm < 0) { const char* e = getenv("TM_CPU_PM"); pm = !e ? 1 : e[0] == 'a' ? 2 : atoi(e) != 0; }
    if (!pm) return;
    /* In every mode, on a processor with two kinds of cores: a mixer that is short of time is heard, and an efficiency core needs longer for the same
     * mix. 12-23, two blocks of story event 1: 8.4 to 9.4 ms there; on a performance core 4.7 ms while its other half is free, about 7.9 when it is
     * not. Without a place of its own the thread also goes to the efficiency cores for good as soon as Windows saves power on a window in the
     * background. Mode 6 keeps it off the two cores of the game and the render thread as well. */
    if (s_tm_cpu_mode != 6 && !(s_tm_cpu_hybrid && s_tm_pcore_n)) return;
    tm_cpu_place(pm == 2 && !tm_ab_phase() ? 0 : s_tm_cpu_mode == 6 ? 4 : 1, 0);
}

/* The renderer comes up on a thread of its own, in a second or two: the window answers from its first moment (dragged, switched to the whole screen, closed). */
static int tm_live_draw_up(uint32_t w, uint32_t h)
{
    struct Up { uint32_t w, h; int r; } up = { w, h, -1 };
    const auto run = [](LPVOID p) -> DWORD { Up& u = *(Up*)p; u.r = rsx_live_draw_init(rsx_null_backend_get_hwnd(), u.w, u.h, tm_live_guest_ptr, nullptr); return 0; };
    const HANDLE t = CreateThread(NULL, 4u * 1024 * 1024, run, &up, 0, NULL);
    if (!t) { run(&up); return up.r; }
    while (MsgWaitForMultipleObjects(1, &t, FALSE, INFINITE, QS_ALLINPUT) != WAIT_OBJECT_0) rsx_null_backend_pump_messages();
    CloseHandle(t); return up.r;
}
static HANDLE s_tm_loaded;      /* main() has loaded the game: the render thread may serve it */
static DWORD WINAPI vblank_ticker(LPVOID)
{
    s_tm_cpu_is_render = 1;
    tm_cpu_this_thread();
    /* Size the backend to the surface the GAME renders, not to the video mode.
     *
     * Twisted Metal draws into 1280x704 surfaces (its tiles and every RT the
     * backend reports are 1280x704) while configuring video-out as 720x480 and
     * compositing later. RT_DISPLAY_BY_SIZE, which is what rescues a title that
     * renders into a surface cellGcmSetDisplayBuffer never registered, only
     * treats a surface as the backbuffer when its clip EQUALS the backend size
     * -- so a backend opened at 1280x720 misses 1280x704 by sixteen rows, every
     * draw stays classified offscreen, render_frame() is never called and the
     * window shows nothing but the clear.
     *
     * TM_RSX_W / TM_RSX_H override it; the default matches this title. */
    uint32_t rsx_w = 1280, rsx_h = 704;
    if (const char* e = getenv("TM_RSX_W")) rsx_w = (uint32_t)strtoul(e, 0, 0);
    if (const char* e = getenv("TM_RSX_H")) rsx_h = (uint32_t)strtoul(e, 0, 0);
    /* RSX_LIVE_DRAW=1 selects the live NV4097->D3D12 engine: the null backend
     * opens the window, the engine binds its swap chain to that HWND and takes
     * over presentation. Otherwise the generic D3D12 backend runs as before. */
    const int live = rsx_live_draw_enabled();
    int rsx_ok = 0;
    if (live) {
        /* The window may be another size than the title's canvas (PS3_WINDOW=<w>x<h>,
         * PS3_FULLSCREEN=1, read by the backend): the finished picture is scaled into it. The
         * title's own inset border (its Options > Display > Borders) is dropped unless TM_BORDERS=1:
         * it shrinks the 1280x704 picture to 1200x672 inside a black frame, for TV overscan. */
        if (!getenv("LD_FULL_FRAME") && !(getenv("TM_BORDERS") && atoi(getenv("TM_BORDERS"))))
            _putenv_s("LD_FULL_FRAME", "1");
        /* The window is the size of the title's display buffers (1280x720), which it stretches
         * its 1280x704 scene into -- so the picture is shown pixel for pixel and at 16:9. */
        rsx_ok = (rsx_null_backend_init(1280, 720, TM_WINDOW_TITLE) == 0);
        int r = -1;
        if (rsx_ok) {
            if (!getenv("RSX_D3D12_WARP")) _putenv_s("RSX_D3D12_WARP", "0");      /* no card: said below, not played on the processor at 2 fps */
            r = tm_live_draw_up(rsx_w, rsx_h);
            if (r == 0) {
                rsx_null_backend_suppress_present(1);
                /* YZ_RSX_A010_PROBE=1 turns on the engine's own periodic surface
                 * readback. It samples from inside the frame, after the draws and
                 * before the next clear, which is the timing every hand-rolled
                 * dump from the ticker kept getting wrong. */
                if (getenv("YZ_RSX_A010_PROBE")) rsx_live_draw_a010_probe_begin();
                fprintf(stderr, "[rsx] live-draw engine up (D3D12); GDI present suppressed\n");
            } else {
                fprintf(stderr, "[rsx] live-draw init FAILED (%d)\n", r);
                rsx_ok = 0;
            }
        }
        if (!rsx_ok && r == -2) tm_start_fail("THIS GRAPHICS CARD IS TOO OLD", "The game needs a newer one: on this card its picture would stay black.");
        else if (HWND any = rsx_ok ? nullptr : CreateWindowExA(0, "STATIC", "", WS_POPUP, 0, 0, 8, 8, nullptr, nullptr, nullptr, nullptr); !rsx_ok && !any)      /* Linux without a screen for Wine: not the card's fault */
            tm_start_fail("NO WINDOW COULD BE OPENED", "This desktop gave the game no window. On Linux it needs X11 or XWayland: see that DISPLAY is set.");
        else if (!rsx_ok) tm_start_fail("THE GRAPHICS CARD CANNOT RUN THE GAME", "The game needs a graphics card with DirectX 12.\nInstall the newest driver for your card, then start again.");
    } else {
        rsx_ok = (rsx_d3d12_backend_init(rsx_w, rsx_h, TM_WINDOW_TITLE) == 0);
    }
    fprintf(stderr, "[rsx] backend init %s\n", rsx_ok ? "OK -- window open" : "FAILED");
    while (MsgWaitForMultipleObjects(1, &s_tm_loaded, FALSE, INFINITE, QS_ALLINPUT) != WAIT_OBJECT_0) {      /* the window answers meanwhile */
        if (live) rsx_null_backend_pump_messages(); else rsx_d3d12_backend_pump_messages();
    }
    /* The game's frame pacing (vblank/flip handlers -> display frame counter) must
     * advance at ~60Hz regardless of how long present() blocks. On a hidden/occluded
     * window DXGI Present throttles hard, which previously stalled these ticks and
     * paced the game's main loop to ~0.5fps. Drive the ticks off REAL elapsed time
     * and catch up in a bounded burst so present latency never slows the game. */
    tm_present_each_flip_init();
    /* TM_VBLANK_HZ: the rate of the vertical-blank beat the game paces itself
     * on (it flips on a beat and waits for the flip). Unset: the 16 ms beat
     * this loop always had. The game presents a frame every second beat, so
     * 60 is its console pace and 120 or 240 lift that cap -- its simulation
     * runs on the system clock, not on the beat count. */
    double tick_period_ms = 16.0;
    if (const char* e = tm_test_env("TM_VBLANK_HZ")) {
        const double hz = atof(e);
        if (hz >= 10.0 && hz <= 1000.0) tick_period_ms = 1000.0 / hz;
        fprintf(stderr, "[rsx] vertical-blank beat every %.3f ms (TM_VBLANK_HZ=%s)\n", tick_period_ms, e);
    }
    /* TM_FLIP_HZ (default 500): how often a flip the RSX has executed may be
     * reported done BETWEEN beats. The beat itself stays the console's: the
     * title times things on it (the menu highlight blinks on the vertical
     * blank count), so raising TM_VBLANK_HZ to get past 30 frames a second made
     * those run two and four times too fast. With this the beat stays at 60 Hz
     * and a finished frame no longer waits for the next one. 0 = flips complete
     * on the beat only, as on the console. */
    double flip_period_ms = 2.0;               /* 0.2 ms froze the match load (main stuck in its flush wait): not understood yet */
    if (const char* e = tm_test_env("TM_FLIP_HZ")) {
        const double hz = atof(e);
        flip_period_ms = hz >= 10.0 && hz <= 20000.0 ? 1000.0 / hz : 0.0;
        fprintf(stderr, "[rsx] flips complete between beats every %.3f ms (TM_FLIP_HZ=%s)\n", flip_period_ms, e);
    }
    LARGE_INTEGER qpf, qpc0;
    QueryPerformanceFrequency(&qpf);
    QueryPerformanceCounter(&qpc0);
    double next_tick = 0.0;                    /* ms since qpc0 */
    double next_flip_tick = 0.0, last_flip_report = 0.0;
    double flip_now_ms = 5.0;
    if (const char* e = getenv("TM_FLIP_NOW_MS")) flip_now_ms = atof(e);
    /* While a match runs, its flip is reported as soon as the walker is past it, whatever the clock says (TM_FLIP_MATCH=0: as
     * before; =2 with TM_AB: in turn). Waiting out flip_period_ms cost the game 0.5 to 0.9 ms a picture on map 3 without a
     * limit, 0.03 to 0.3 on map 6: a picture now takes less than the 2 ms were made for, and one late report made the next one
     * late too. Loading and menus keep the clock (see below). Simon SAR's port reports it there too (gcm.cpp); measured in
     * our notes, pace-1. */
    int flip_match = 1;
    if (const char* e = getenv("TM_FLIP_MATCH")) flip_match = atoi(e);
    uint64_t flips_at_once = 0;
    tm_walker_is_up();
    for (;;) {
        if (tm_flush_kick_on()) cellGcm_fifo_kick_wait(1); else Sleep(1);
        /* Drain the GCM FIFO as fast as we wake (~1ms), decoupled from the 60Hz
         * present/flip tick. The game's _jsGcmFifoFinish reference-wait spins on
         * control->ref expecting the RSX to advance it promptly; draining only at
         * 60Hz lets that wait time out (JSGcmFifo.cpp:142 ref-mismatch assert), so
         * keep control->get/ref tracking control->put with ~1ms latency. */
        if (rsx_ok) cellGcm_rsx_process_fifo();
        if (tm_tools()) {   /* files in the working folder that do something to the game: never for a player */
            tm_pgo_tick();      /* a profile-generating build writes its counters when a file pgo_dump appears */
            tm_memtool_tick();  /* memscan.txt / mempoke.txt: search and patch guest memory */
        }
        tm_fbdump_tick();   /* TM_FBDUMP=<secs>: snapshot the guest framebuffer */
        tm_ef_kick_tick();  /* TM_EF_KICK=<secs>: probe the stalled SPURS wait */
        tm_loaddone_tick(); /* TM_LOADDONE=<secs>: probe the load-complete byte */
        tm_fifowatch_tick();/* TM_FIFOWATCH=1: watch the RSX put/get/ref */
        tm_memdump_tick();  /* TM_MEMDUMP=<addr>[,n]: watch guest bytes */
        LARGE_INTEGER qpc;
        QueryPerformanceCounter(&qpc);
        const double now = (double)(qpc.QuadPart - qpc0.QuadPart) * 1000.0 / (double)qpf.QuadPart;
        int fired = 0;
        while (now >= next_tick && fired < 240) {
            cellGcm_request_tick();   /* no guest code here -- delivered on main thread */
            if (rsx_ok) cellGcm_rsx_process_fifo();
            next_tick += tick_period_ms;
            fired++;
        }
        if (fired >= 240) next_tick = now;   /* fell too far behind -> resync */
        /* A flip already executed is reported done now, not at the next beat: every
         * flip_period_ms -- and at once when the frame was a long one (flip_now_ms or more since
         * the last report, default 5: a match frame). The short period for everything froze the
         * match load: tiny loading-screen frames then run at 800 a second, the title gets ahead
         * of the walker (see TM_GCM_FLUSH in hle_extra.cpp) and the post-processing thread loses
         * a NOTIFY for good. Long frames cannot do that, and there the report is what the
         * title's end-of-frame flip wait sits on. TM_FLIP_NOW_MS=0 turns the immediate report off. */
        const bool in_turn = now >= next_flip_tick || (flip_now_ms > 0.0 && now - last_flip_report >= flip_now_ms);
        if (flip_period_ms > 0.0 && (in_turn || (flip_match && live && rsx_live_draw_played() && (flip_match != 2 || tm_ab_phase())))) {
            if (cellGcmTickFlipDone()) {
                last_flip_report = now;
                if (!in_turn && (++flips_at_once == 1 || (flips_at_once & 0x3FFFu) == 0))
                    fprintf(stderr, "[rsx] %llu flips of a match reported at once instead of on the clock\n", (unsigned long long)flips_at_once);
            }
            next_flip_tick = now + flip_period_ms;
        }
        if (rsx_ok) {
            /* The live engine presents through its own swap chain on the null
             * backend's window, so pump that window's messages instead. */
            if ((live ? rsx_null_backend_pump_messages()
                      : rsx_d3d12_backend_pump_messages()) != 0) { rsx_ok = 0; ps3_host_quit("window closed"); }      /* else the game runs on without a window */
            if (!live) tm_note_flips();
            if (getenv("TM_PACETRACE")) {
                static ULONGLONG s_win=0; static int s_pf=0, s_pres=0; static ULONGLONG s_presms=0;
                s_pf += fired; s_pres++;
                ULONGLONG t0=GetTickCount64(); if (!live) rsx_d3d12_backend_present(); ULONGLONG t1=GetTickCount64();
                s_presms += (t1-t0);
                if (s_win==0) s_win=now;
                if (now - s_win >= 1000) {
                    fprintf(stderr,"[PACE] process_fifo=%d/s  present=%d/s  present_total=%llums/s (avg %llums)\n",
                            s_pf, s_pres, s_presms, s_pres? s_presms/s_pres:0);
                    s_pf=0; s_pres=0; s_presms=0; s_win=now;
                }
            } else {
                /* The live engine self-presents on the guest's flip method, so
                 * there is nothing to drive from here when it owns the window. */
                if (!live) rsx_d3d12_backend_present();
                else {
                    /* Present on the GUEST's flip, not on our tick. Upstream
                     * self-presents on flip method 0xE944 (established from
                     * Yakuza); this title flips elsewhere, and presenting every
                     * 60Hz tick showed whatever the surface happened to hold --
                     * usually a freshly cleared one, which is why every dump came
                     * back as a flat clear colour while 73k groups were drawing.
                     * take_flip_pending_synced() is true only once the drain has
                     * consumed everything up to put, i.e. the FIFO holds exactly
                     * one completed frame. */
                    const int flipped = cellGcm_take_flip_pending_each();
                    /* Dump BEFORE presenting. At this point the FIFO has been
                     * drained to put, so the frame's draws are complete and the
                     * next frame has not cleared anything yet -- every earlier
                     * sample was taken after the present and read a surface the
                     * guest had already begun reusing. */
                    if (flipped) {
                      static int armed = -1; static uint32_t secs = 0;
                      static int done = 0; static ULONGLONG t0 = 0;
                      if (armed < 0) { const char* e = getenv("TM_LIVE_DUMP");
                          armed = e ? 1 : 0;
                          secs = e ? (uint32_t)strtoul(e, nullptr, 0) : 0; }
                      /* Count flips rather than seconds: the guest stalls at an
                       * unpredictable point and a wall-clock deadline kept
                       * landing after flips had already stopped. TM_LIVE_DUMP is
                       * now "dump on the Nth presented frame that carried
                       * geometry". */
                      /* TM_LIVE_DUMP=<n>: dump the first presented frame that
                       * carried at least n draws. Wall-clock deadlines kept
                       * landing after the guest had stopped flipping, and a flip
                       * count caught frames with a single draw in them. */
                      (void)t0;
                      /* Sample several qualifying frames, not one: which frame a
                       * single dump lands on is arbitrary, and a frame whose
                       * geometry happens to be offscreen looks the same as a
                       * broken renderer. */
                      static int shot = 0;
                      static uint32_t skip = 0;
                      if (armed && !done && rsx_live_draw_get_last_draws() >= (secs ? secs : 1u)
                          && (skip++ % 60) == 0) {
                          if (++shot >= 5) done = 1;
                          static const uint32_t offs[] = {
                              0x00AB0000u, 0x00AB1400u, 0x01BE0000u, 0x01F50000u,
                              0x01F51400u, 0x01870000u, 0x01190000u, 0x00010000u };
                          fprintf(stderr, "[live] dump #%d (last_draws=%u)\n", shot,
                                  rsx_live_draw_get_last_draws());
                          for (unsigned k = 0; k < sizeof offs / sizeof offs[0]; k++) {
                              char path[64];
                              snprintf(path, sizeof path, "surf_%d_%08X.ppm", shot, offs[k]);
                              rsx_live_draw_debug_dump_surface(0, offs[k], path);
                          }
                          fflush(stderr);
                      } }
                    if (s_tm_present_snapshot) {
                        /* The gate above still runs (its bookkeeping is the
                         * walker's old behaviour); what is shown is the newest
                         * flip snapshot, whenever there is a new one. */
                        if (rsx_live_draw_present_snapshot()) tm_count_presented_frame();
                    } else if (flipped) {
                        /* The buffer the title flipped to, not always buffer 0:
                         * it alternates between two display buffers, so showing
                         * buffer 0 at every flip repeated every other picture
                         * and never showed the frames drawn into buffer 1. */
                        tm_cpu_this_thread();
                        rsx_live_draw_present(cellGcmGetCurrentDisplayBufferId() & 7u);
                        tm_count_presented_frame(); }
                    /* TM_LIVE_DUMP=<secs>,<hex offset>: ask the engine to write
                     * one of its tracked surfaces out, so "is it drawing" is
                     * answerable from its own resources rather than a readback
                     * of the generic backend that is not even running. */

                    /* Is the engine actually receiving the stream? Frames only
                     * advance when it sees a flip; draws only when geometry
                     * reaches it. Both zero means the feed is not connected. */
                    static ULONGLONG last = 0;
                    const ULONGLONG now = GetTickCount64();
                    if (now - last >= 2000) {
                        last = now;
                        fprintf(stderr, "[live] frames=%u last_draws=%u\n",
                                rsx_live_draw_get_frames(),
                                rsx_live_draw_get_last_draws());
                        fflush(stderr);
                    }
                }
            }
        }
    }
    return 0;
}

extern "C" uint32_t    g_last_hle_nid;
extern "C" const char* g_last_hle_name;
#include <tlhelp32.h>
/* When the boot wedges, snapshot every other thread's instruction pointer as a
 * module RVA (symbolize with llvm-symbolizer) so a guest spin/wait is pinned to
 * an exact lifted function -- the HLE breadcrumb only covers HLE calls. */
/* Snapshot every other thread's RIP. For threads in the boot module (lifted
 * guest code) print the RVA (symbolizable) + a couple of stack-return RVAs;
 * for threads parked in a DLL (OS waits / FMOD) print the module name so they
 * are not mistaken for guest spins. Called twice so the caller can diff which
 * guest thread is genuinely parked (same RIP) vs. still progressing. */
static void dump_threads(const char* label, HMODULE self)
{
    fprintf(stderr, "[WATCHDOG] %s; last HLE call = 0x%08X (%s)\n",
            label, g_last_hle_nid, g_last_hle_name ? g_last_hle_name : "");
    /* Module range from the PE headers, so the per-address in-module test below
     * is a range compare instead of a loader-lock-taking API call. */
    const uint64_t self_lo = (uint64_t)self;
    uint64_t self_hi = self_lo + 0x10000000ull;
    {   const IMAGE_DOS_HEADER* dh = (const IMAGE_DOS_HEADER*)self;
        if (dh->e_magic == IMAGE_DOS_SIGNATURE) {
            const IMAGE_NT_HEADERS* nh =
                (const IMAGE_NT_HEADERS*)((const char*)self + dh->e_lfanew);
            if (nh->Signature == IMAGE_NT_SIGNATURE)
                self_hi = self_lo + nh->OptionalHeader.SizeOfImage;
        } }
    DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te; te.dwSize = sizeof te;
    if (snap != INVALID_HANDLE_VALUE && Thread32First(snap, &te)) {
        do {
            if (te.th32OwnerProcessID != pid || te.th32ThreadID == me) continue;
            HANDLE th = OpenThread(THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME,
                                   FALSE, te.th32ThreadID);
            if (!th) continue;
            /* NOTHING that can take a process-wide lock may run while the target
             * is SUSPENDED: fprintf takes the CRT stdio lock and
             * GetModuleHandleExA takes the loader lock, so if the suspended
             * thread happened to hold either, the watchdog deadlocks AND never
             * resumes it -- freezing the process it was meant to diagnose.
             * Capture raw values here, resume, then symbolize and print. */
            uint64_t rip = 0, rvas[20]; int nrva = 0; bool got = false;
            SuspendThread(th);
            CONTEXT ctx; ctx.ContextFlags = CONTEXT_CONTROL;
            if ((got = !!GetThreadContext(th, &ctx))) {
                rip = ctx.Rip;
                /* Scan the suspended thread's stack for boot-module return
                 * addresses to reconstruct the lifted call chain — done for ALL
                 * threads (even when RIP is parked in ntdll inside a CriticalSection
                 * call), since that's exactly where the busy-spin's lwmutex churn
                 * lands the main thread. Map RVAs -> func_ names via symrva.py.
                 * (some false positives expected — these are stack-scan hits.)
                 * The in-module test is a plain range compare against the PE's
                 * SizeOfImage: no API call, so no loader lock. */
                uint64_t* sp = (uint64_t*)ctx.Rsp;
                /* Bound the scan to the committed stack region so we never read
                 * past the guard page (VirtualQuery gives this region's end;
                 * it takes no lock the suspended thread could be holding). */
                MEMORY_BASIC_INFORMATION mbi;
                uint64_t region_end = (uint64_t)sp + 0x8000;
                if (VirtualQuery((LPCVOID)sp, &mbi, sizeof mbi))
                    region_end = (uint64_t)mbi.BaseAddress + mbi.RegionSize;
                int maxk = (int)((region_end - (uint64_t)sp) / 8);
                if (maxk > 0x20000 / 8) maxk = 0x20000 / 8;
                for (int k = 0; k < maxk && nrva < 20; k++) {
                    uint64_t v = sp[k];
                    if ((v >= self_lo && v < self_hi) || (v >= tm_game_code_lo && v < tm_game_code_hi)) rvas[nrva++] = v;
                }
            }
            ResumeThread(th);
            CloseHandle(th);
            if (got) {
                char name[160];
                if ((rip >= self_lo && rip < self_hi) || (rip >= tm_game_code_lo && rip < tm_game_code_hi)) {
                    fprintf(stderr, "[WATCHDOG]   tid %5lu BOOT rip %s\n",
                            (unsigned long)te.th32ThreadID,
                            ps3_code_name((const void*)(uintptr_t)rip, name, sizeof name));
                } else {
                    HMODULE m = NULL; char path[MAX_PATH] = "?";
                    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                       GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                       (LPCSTR)rip, &m);
                    if (m) GetModuleFileNameA(m, path, sizeof path);
                    const char* base = strrchr(path, '\\');
                    fprintf(stderr, "[WATCHDOG]   tid %5lu in %s\n",
                            (unsigned long)te.th32ThreadID, base ? base + 1 : path);
                }
                for (int k = 0; k < nrva; k++)
                    fprintf(stderr, "[WATCHDOG]       tid %5lu ret %s\n",
                            (unsigned long)te.th32ThreadID, ps3_code_name((const void*)(uintptr_t)rvas[k], name, sizeof name));
            }
        } while (Thread32Next(snap, &te));
    }
    if (snap != INVALID_HANDLE_VALUE) CloseHandle(snap);
    fflush(stderr);
}

static DWORD WINAPI hang_watchdog(LPVOID)
{
    HMODULE self = NULL;
    GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                       GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       (LPCSTR)&hang_watchdog, &self);
    /* Keep sampling: the two-shot version could only ever see the first 15s, so
     * a wedge later in the boot (the cviewer scene load) was never captured.
     * TM_WATCHDOG_SECS=0 disables; default is a sample every 20s. */
    const char* e = getenv("TM_WATCHDOG_SECS");
    int period = e ? atoi(e) : 20;
    if (period <= 0) return 0;
    /* Only when the title has stopped making frames (fewer than one a second over the period):
     * the sample suspends every thread in turn and walks its stack, which a running game feels
     * as a hitch every period. TM_WATCHDOG_ALWAYS=1 samples every period as before. */
    const bool always = getenv("TM_WATCHDOG_ALWAYS") != nullptr;
    uint32_t last_flips = cellGcm_flip_request_count();
    for (int n = 1; ; n++) {
        Sleep((DWORD)period * 1000);
        const uint32_t flips = cellGcm_flip_request_count();
        const bool stalled = flips - last_flips < (uint32_t)period;
        last_flips = flips;
        if (!always && !stalled) continue;
        char label[32];
        snprintf(label, sizeof label, "%ds sample", n * period);
        dump_threads(label, self);
    }
}
#else
/* Thread placement is Windows-only (CPU sets); hle_extra.cpp calls these on every platform. */
extern "C" void tm_cpu_this_thread(void) {}
extern "C" void tm_cpu_spu_thread(int kind) { (void)kind; }
extern "C" void tm_spike_frame(void) {}
extern "C" void tm_blinkscan_frame(void) {}
#endif

/* The flat VM treats every address as valid RAM, so it must span every region
 * the PS3 memory map uses. The game's heap maps at 0x20000000+ and reaches
 * ~0x50000000, but sys_ppu_thread_create allocates thread stacks in the PS3
 * stack region at 0xD0000000-0xDFFFFFFF (vm.h: VM_STACK_BASE). Without covering
 * that, every spawned thread's stack access is OOB (reads 0 / writes dropped)
 * and the thread crashes. Size to include the stack region: ~3.75 GB, lazily
 * committed by the OS (only touched pages are backed). */
#define VM_SIZE    0x100010000ull /* full 32-bit guest space + 64K guard (top-edge reads), demand-committed */
#define STACK_TOP  0x0FF00000u   /* main-thread stack, below the 0x10000000 segment */

#ifndef _WIN32
#include <pthread.h>
#include <sys/mman.h>
#include <time.h>

/* Host stack for the main guest thread. On Windows /STACK:268435456 gives it
 * to the main thread; here the main thread only has ulimit -s (8 MB by
 * default), far too little for lifted call chains. Same size as the threads
 * sys_ppu_thread_create starts (PPU_HOST_STACK_BYTES). */
#define TM_MAIN_STACK_BYTES (256u * 1024u * 1024u)

/* The RSX backend: Vulkan when the runtime is built with PS3RECOMP_RSX_VULKAN
 * (its window, guest programs and frame dumps are set by the backend's own
 * PS3RECOMP_VK_* variables), otherwise the null backend -- no window, headless
 * software rendering. TM_RSX=null picks the null backend in a Vulkan build. */
extern "C" int  rsx_null_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_null_backend_present(void);
extern "C" int  rsx_null_backend_pump_messages(void);
#if defined(PS3RECOMP_RSX_VULKAN)
extern "C" int  rsx_vulkan_backend_init(uint32_t w, uint32_t h, const char* title);
extern "C" void rsx_vulkan_backend_present(void);
extern "C" void rsx_vulkan_backend_present_begin(void);
extern "C" void rsx_vulkan_backend_present_finish(void);
extern "C" int  rsx_vulkan_backend_pump_messages(void);
#endif

struct TmBackend {
    const char* name;
    int  (*init)(uint32_t, uint32_t, const char*);
    void (*present)(void);
    int  (*pump)(void);
    /* The same present in two halves (rsx_vulkan_backend.h): the first
     * under the walker lock, the second beside the walker. NULL: present
     * does it all. */
    void (*present_begin)(void);
    void (*present_finish)(void);
};

static TmBackend tm_pick_backend(void)
{
#if defined(PS3RECOMP_RSX_VULKAN)
    const char* e = getenv("TM_RSX");
    if (!e || strcmp(e, "null") != 0)
        return { "Vulkan", rsx_vulkan_backend_init, rsx_vulkan_backend_present,
                 rsx_vulkan_backend_pump_messages, rsx_vulkan_backend_present_begin,
                 rsx_vulkan_backend_present_finish };
#endif
    return { "null", rsx_null_backend_init, rsx_null_backend_present,
             rsx_null_backend_pump_messages, nullptr, nullptr };
}

static uint64_t tm_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

/* POSIX vblank clock with vblank_ticker's cadence on Windows: drain the FIFO on
 * every wake (~1 ms), 60 Hz ticks caught up in bounded bursts and delivered on
 * the main guest thread (cellGcm_request_tick), present on the game's flip
 * once the FIFO has drained up to put. */
/* How the RSX side's work is spread over host threads.
 *
 * The title moves put into its other ring segment and at once starts writing
 * its next frame over the segment it left, JUMP out of it included. The RSX
 * takes that JUMP within microseconds; a walker that is busy elsewhere reads
 * the new frame's data as commands instead (the boot desync at 0x0FD00000).
 *
 * With a backend that presents in two halves (Vulkan), the walker gets a
 * thread of its own: it drains and delivers the 60 Hz beats, and waits on
 * cellGcm's kick event rather than a 1 ms sleep, which the title's flush sets
 * when put moves (func_0077DEC0, hle_extra.cpp). This thread keeps the
 * window: it pumps it, and presents with only the first half under the
 * walker lock (s_rsx_mu); the GPU wait, the readback and the window blit run
 * beside the walker. Boots without the flush wrapper (TM_FLUSH_SYNC_MS=0)
 * that run the next frame's data: 9 of 12 on one thread, 0 of 36 this way.
 *
 * TM_PRESENT_THREAD=0 keeps everything on this thread as before;
 * TM_FLUSH_KICK=0 brings the 1 ms sleep back. */
extern "C" void cellGcm_fifo_kick_wait(unsigned ms);
static pthread_mutex_t s_rsx_mu = PTHREAD_MUTEX_INITIALIZER;
static int tm_env_int(const char* name, int def) { const char* e = getenv(name); return e ? atoi(e) : def; }
static int s_flush_kick;   /* read by hle_extra.cpp's flush wrapper */
extern "C" int tm_flush_kick_on(void) { return s_flush_kick; }

struct TmRsxLock {
    bool on;
    explicit TmRsxLock(bool o) : on(o) { if (on) pthread_mutex_lock(&s_rsx_mu); }
    ~TmRsxLock() { if (on) pthread_mutex_unlock(&s_rsx_mu); }
};

static void tm_walker_wait(void)
{
    if (s_flush_kick) { cellGcm_fifo_kick_wait(1); return; }
    const struct timespec one_ms = {0, 1000000};
    nanosleep(&one_ms, NULL);
}

static void tm_drain(int rsx_ok, bool locked)
{
    if (!rsx_ok) return;
    TmRsxLock l(locked);
    cellGcm_rsx_process_fifo();
}

/* Drain, title probes, then the 60 Hz beats caught up in bounded bursts. */
static void tm_walker_step(int rsx_ok, bool locked, uint64_t* next_tick)
{
    tm_drain(rsx_ok, locked);
    tm_fbdump_tick();
    tm_ef_kick_tick();
    tm_loaddone_tick();
    tm_fifowatch_tick();
    tm_memdump_tick();
    const uint64_t now = tm_now_ms();
    int fired = 0;
    while ((int64_t)(now - *next_tick) >= 0 && fired < 240) {
        cellGcm_request_tick();
        tm_drain(rsx_ok, locked);
        *next_tick += 16;
        fired++;
    }
    if (fired >= 240) *next_tick = now;
}

/* With `split`, only the half that reads the flipped surface holds the
 * walker lock. */
static void tm_present_if_flipped(const TmBackend& be, bool split)
{
    {
        TmRsxLock l(split);
        if (!cellGcm_take_flip_pending_each()) return;
        if (split) be.present_begin();
        else       be.present();
    }
    if (split) be.present_finish();
    tm_count_presented_frame();
}

static volatile int s_walker_rsx_ok;
static void* tm_walker_thread(void*)
{
    uint64_t next_tick = tm_now_ms();
    for (;;) {
        tm_walker_wait();
        tm_walker_step(s_walker_rsx_ok, true, &next_tick);
    }
    return nullptr;
}

static void* tm_frame_clock(void*)
{
    uint32_t rsx_w = 1280, rsx_h = 704;
    if (const char* e = getenv("TM_RSX_W")) rsx_w = (uint32_t)strtoul(e, 0, 0);
    if (const char* e = getenv("TM_RSX_H")) rsx_h = (uint32_t)strtoul(e, 0, 0);
    const TmBackend be = tm_pick_backend();
    int rsx_ok = (be.init(rsx_w, rsx_h, TM_WINDOW_TITLE) == 0);
    fprintf(stderr, "[rsx] %s backend init %s\n", be.name, rsx_ok ? "OK" : "FAILED");
    const bool split = be.present_begin && be.present_finish && tm_env_int("TM_PRESENT_THREAD", 1);
    tm_present_each_flip_init();
    tm_walker_is_up();
    s_flush_kick = tm_env_int("TM_FLUSH_KICK", split ? 1 : 0);

    if (split) {
        s_walker_rsx_ok = rsx_ok;
        pthread_t t;
        if (pthread_create(&t, nullptr, tm_walker_thread, nullptr) == 0) {
            pthread_detach(t);
            fprintf(stderr, "[rsx] walker on its own thread, present beside it (flush kick %d)\n",
                    s_flush_kick);
            for (;;) {
                const struct timespec one_ms = {0, 1000000};
                nanosleep(&one_ms, NULL);
                if (!rsx_ok) continue;
                if (be.pump() != 0) { rsx_ok = 0; s_walker_rsx_ok = 0; continue; }
                tm_present_if_flipped(be, true);
            }
        }
        fprintf(stderr, "[rsx] walker thread not started; presenting on this thread\n");
    }

    uint64_t next_tick = tm_now_ms();
    for (;;) {
        tm_walker_wait();
        tm_walker_step(rsx_ok, false, &next_tick);
        if (rsx_ok) {
            if (be.pump() != 0) { rsx_ok = 0; continue; }
            tm_present_if_flipped(be, false);
        }
    }
    return nullptr;
}

extern "C" void tm_gstacks_start(void);   /* src/tm_gstacks.cpp: TM_GSTACKS=<secs> */

struct TmGuestRun { uint32_t entry; int rc; };

static void* tm_guest_main(void* p)
{
    TmGuestRun* run = (TmGuestRun*)p;
    run->rc = ppu_run(run->entry, STACK_TOP);
    return nullptr;
}
#endif

#ifdef _WIN32
/* TM_COMMITS=1 (for test copies): names the code that writes where the game was given no memory; 2: the code that reads there
 * as well. The handler below answers such an access with 64 KB of zeros, so nothing crashes and nobody sees it (two of our own on
 * 2026-12-22: a pointer to a local variable taken for a guest address, a job's data taken for one). A sound start has no such
 * write, but always a few reads: the game's own just below its first heap, and our dumps following pointers. One line for each
 * place in the code, with its callers, and again whenever its count has grown sixteenfold. The handler takes the note, a
 * thread prints it. */
static const uint32_t s_given[][2] = {
    { 0x00000000u, 0x01B00000u },   /* page 0, the program and its data */
    { 0x024E0000u, 0x02500000u },   /* cellSaveData.c SAVEDATA_SCRATCH_BASE */
    { 0x0E000000u, 0x0E010000u },   /* the first thread's TLS block */
    { 0x0F000000u, 0x0FF10000u },   /* main stack (STACK_TOP) */
    { 0x10000000u, 0x20200000u },   /* sys_memory, the RSX control words, the decoder */
    { 0x2F000000u, 0x2F100000u },   /* our ring for HLE answers */
    { 0x40000000u, 0x61200000u },   /* the title's heaps, ours, audio, the rings of extra Edge workers, the others' cars (tm_fullcars.cpp) */
    { 0xC0000000u, 0xE0000000u } }; /* video memory, thread stacks */
struct TmStray { std::atomic<uintptr_t> rip; std::atomic<uint32_t> n; std::atomic<bool> ready; uint32_t ea, tid, write, frames; void* fr[24]; };
static TmStray s_stray[64];
static int s_stray_on;
static void tm_stray_note(const EXCEPTION_RECORD* er, uint32_t ea)
{
    if (s_stray_on < 2 && er->ExceptionInformation[0] != 1) return;
    for (const auto& g : s_given) if (ea >= g[0] && ea < g[1]) return;
    const uintptr_t rip = (uintptr_t)er->ExceptionAddress;
    for (TmStray& s : s_stray) {
        uintptr_t was = 0;
        const bool first = s.rip.compare_exchange_strong(was, rip);
        if (!first && was != rip) continue;
        s.n.fetch_add(1);
        if (first) {
            s.ea = ea; s.tid = GetCurrentThreadId(); s.write = er->ExceptionInformation[0] == 1;
            s.frames = RtlCaptureStackBackTrace(0, 24, s.fr, NULL);
            s.ready.store(true);
        }
        return;
    }
}
static DWORD WINAPI tm_stray_thread(void*)
{
    const uintptr_t exe = (uintptr_t)GetModuleHandleW(NULL);
    static uint32_t said[64];
    for (;;) {
        Sleep(1000);
        for (int i = 0; i < 64; i++) {
            const TmStray& s = s_stray[i];
            const uint32_t n = s.n.load();
            if (!s.ready.load() || n < said[i] * 16u || n == said[i]) continue;
            said[i] = n;
            const uintptr_t rip = s.rip.load();
            char c[300]; int k = 0; c[0] = 0;
            uint32_t f = 0; while (f < s.frames && (uintptr_t)s.fr[f] != rip) f++;       /* before it: the way into the handler */
            for (f++; f < s.frames && k < 270; f++) k += snprintf(c + k, sizeof c - k, " %llX", (unsigned long long)((uintptr_t)s.fr[f] - exe));
            fprintf(stderr, "[vm] %s where the game has no memory: %u block%s of 64 KB, the first at %08X, thread %u, by exe+0x%llX, called from (exe+)%s\n",
                    s.write ? "a WRITE" : "a read", n, n == 1 ? "" : "s", s.ea, s.tid, (unsigned long long)(rip - exe), c);
        }
    }
}

/* Demand-paging for the flat VM: reserve the full 4 GB guest space up front (no
 * commit cost) and commit each 64 KB page on first access. This makes EVERY
 * 32-bit guest offset valid -- a garbage guest pointer reads as zero instead of
 * crashing the process (essential now that the recompiled engine runs deep and
 * worker threads touch incomplete state). Out-of-arena faults fall through to
 * the crash reporter. */
extern "C" unsigned char g_vm_page_bitmap[];   /* ps3recomp spu_vm_pagemap.c */
static LONG WINAPI vm_commit_veh(EXCEPTION_POINTERS* ep)
{
    if (ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION) {
        ULONG_PTR fault = ep->ExceptionRecord->ExceptionInformation[1];
        uintptr_t base  = (uintptr_t)vm_base;
        if (vm_base && fault >= base && fault < base + VM_SIZE) {
            void* page = (void*)(fault & ~(uintptr_t)0xFFFF);
            /* Committing the 64 KB block makes every page of it read-write,
             * the ones the guest write watch had protected included. Tell the
             * watch first (vm_watch_hooks.h): it then counts those pages as
             * written. Without this a renderer cache keyed on the watch went
             * on drawing geometry the title had since replaced. */
            vm_watch_forget_host(page, 0x10000, 1);
            if (VirtualAlloc(page, 0x10000, MEM_COMMIT, PAGE_READWRITE)) {
                /* The SPUs' transfers need not ask Windows about it then (spu_dma.h): the answer looks at every page that follows, up to some milliseconds for each 64 KB used the first time. */
                { const uint32_t p = (uint32_t)((fault - base) >> 16); InterlockedOr8((volatile char*)&g_vm_page_bitmap[p >> 3], (char)(1u << (p & 7))); }
                if (s_stray_on) tm_stray_note(ep->ExceptionRecord, (uint32_t)(fault - base));
                return EXCEPTION_CONTINUE_EXECUTION;
            }
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

extern "C" void vm_line_flags_init(unsigned char* flags);   /* ppu_loader.cpp */
extern "C" void psnr_set_version(const char* version);      /* libs/network/psnr/psnr.c */
extern "C" void cellAudio_open_early(void);                 /* libs/audio/cellAudio.c */
#include "tm_version.h"

/* The Rust game code came to a place that nothing should reach (ppu_rt's switch_fallback): said the first few times, then the function returns. */
extern "C" void ppu_dead_end(ppu_context* ctx)
{
    static std::atomic<unsigned> n; if (n++ >= 32) return;
    char who[1000]; int k = 0; who[0] = 0;
#ifdef _WIN32
    void* fr[8]; char name[160]; const USHORT f = RtlCaptureStackBackTrace(1, 8, fr, NULL); for (USHORT i = 0; i < f && k < 800; i++) k += snprintf(who + k, sizeof who - k, " %s", ps3_code_name(fr[i], name, sizeof name));
#endif
    fprintf(stderr, "[ipra] DEAD END reached: ctr=0x%08X lr=0x%08X r1=0x%08X from%s\n", (unsigned)ctx->ctr, (unsigned)ctx->lr, (unsigned)ctx->gpr[1], who);
}

/* The SPU programs' entries into the runtime's lists, once, before anything of the game runs. They come with the game's code (CMakeLists.txt, tm_spu_jobs.c). */
extern "C" void tm_game_register_spu(void);
extern "C" void tm_game_register_spu_none(void) {}
#ifdef _WIN32
#pragma comment(linker, "/alternatename:tm_game_register_spu=tm_game_register_spu_none")
#else
extern "C" void tm_game_register_spu(void) __attribute__((weak, alias("tm_game_register_spu_none")));
#endif

#ifdef _WIN32
/* The program alone, with a double click: a player's folder has it as engine\TwistedMetal.exe below Calypso.exe. */
static bool tm_open_calypso(void)
{
    if (getenv("PS3_VFS_ROOT")) return false;
    wchar_t p[2048]; const DWORD n = GetModuleFileNameW(NULL, p, 2048); if (!n || n >= 2048) return false;
    for (int i = 0; i < 2; i++) { wchar_t* s = wcsrchr(p, L'\\'); if (!s) return false; *s = 0; }
    wchar_t exe[2100]; swprintf(exe, 2100, L"\"%ls\\Calypso.exe\"", p); STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
    if (!CreateProcessW(NULL, exe, NULL, NULL, FALSE, 0, NULL, p, &si, &pi)) return false;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return true;
}
#endif

#ifdef _WIN32
/* What the launcher or somebody by hand has set, for whoever reads the log. The players send these logs in: of whatever may hold a name, an address or a folder only that it is set. */
static void say_switches()
{
    static const char* const start[] = { "LD_", "TM_", "RSX_", "PS3_" }; static const char* const quiet[] = { "PS3_NET", "PS3_NP", "MONITOR", "MODS", "TEXT", "NAME", "USER", "PLAYER", "DIR", "PATH", "ROOT", "FILE", "TOOL", "DUMP" };
    std::string t; int n = 0;
    for (char** e = _environ; e && *e; e++) {
        const char* const q = strchr(*e, '='); if (!q || q == *e) continue; const std::string k(*e, (size_t)(q - *e)), v(q + 1); bool ours = false, plain = v.size() <= 40; int dots = 0, letters = 0;
        for (const char* s : start) ours = ours || !k.compare(0, strlen(s), s); if (!ours) continue;
        if (k[0] == 'T' || k[0] == 'P') for (const char* s : quiet) if (k.find(s) != std::string::npos) plain = false;      /* the renderer's never hold a name, and a folder shows by its signs */
        for (const unsigned char c : v) { dots += c == '.'; letters += isalpha(c) != 0; if (!isalnum(c) && !strchr("., :+-%_", c)) plain = false; }
        if (dots > 2 || (dots && letters)) plain = false;      /* an address */
        t += " " + k + (plain ? "=" + v : " (set)"); n++;
    }
    fprintf(stderr, "[calypso] %d switches set:%s\n", n, t.c_str());
}
#endif
int main(int argc, char** argv)
{
    tm_test_env_shut();
    { const int r = tm_prepare_instead(argc > 1 ? argv[1] : nullptr); if (r >= 0) return r; }      /* TM_PREPARE, TM_PC_CHECK: no game */
    if (argc < 2) {
#ifdef _WIN32
        if (tm_open_calypso()) return 0;
#endif
        printf("usage: %s <EBOOT.elf>\n", argv[0]); return 2; }
#ifdef _WIN32
    if (rsx_live_draw_enabled()) { tm_prepare_hooks(argv[1]); tm_start_open(); }      /* what the player sees until the game's first screen to read */
    cellAudio_open_early();      /* on a thread of its own. Windows may need ten seconds for it, the game asks for it only after its own start */
#endif
    psnr_set_version(TM_VERSION);
    g_ps3_picture_count = cellGcm_flip_request_count;      /* a call to nowhere is left out: the match goes on (ppu_loader.cpp) */
    /* The title's main loop (0x0064C23C) ends every pass with usleep(1000). That is its yield to
     * the console's other threads; here it only costs a millisecond of every frame, so that one
     * call site does not sleep (sys_timer_usleep, PS3_USLEEP_SKIP_LR). TM_MAINLOOP_YIELD=1 keeps it. */
    if (!getenv("PS3_USLEEP_SKIP_LR") && !(getenv("TM_MAINLOOP_YIELD") && atoi(getenv("TM_MAINLOOP_YIELD"))))
        _putenv("PS3_USLEEP_SKIP_LR=" TM_USLEEP_SKIP_LR_HEX);   /* src/tm_addr_*.h (docs/migration106 A16) */
    /* The title starts about six short SPU tasks a frame (its physics) and waits for them: they
     * run on reused host threads instead of a new thread each (spu_workload.c).
     * PS3RECOMP_SPU_TASK_POOL=0 goes back to a thread per task. */
    if (!getenv("PS3RECOMP_SPU_TASK_POOL")) _putenv("PS3RECOMP_SPU_TASK_POOL=1");
    /* The title copies what it reads from the disc to a cache on the hard drive (up to 1.5 GB). Here the disc's files are on the drive already: no
     * cache (same loading times, 2026-12-22), and nothing a crash or a second copy of the game can leave half written. PS3_SYSCACHE=1 keeps it. */
    if (!getenv("PS3_SYSCACHE")) _putenv("PS3_SYSCACHE=0");
    /* Files of the game that are read through a decrypted copy (edat.c): the copy goes into the cache folder, beside the shaders. Nothing is
     * ever written into the game's own folder, which may lie where nobody can write. */
    if (const char* s = getenv("RSX_SHADER_CACHE_DIR"); s && *s && !getenv("PS3_EDAT_CACHE_DIR")) _putenv_s("PS3_EDAT_CACHE_DIR", (std::string(s) + "\\..\\files").c_str());

#ifdef _WIN32
#pragma comment(lib, "winmm.lib")
    timeBeginPeriod(1);   /* 1ms timer resolution: the default ~15.6ms granularity
                           * inflates every sub-15ms wait (the game's event polls,
                           * usleeps) and throttled the whole title. */
    {   /* Windows 11 forgets that for a program that shows no window and plays no sound: minimised on a PC without a sound device
         * a wait of 1 ms took 15.6, and the match of the others went on without it. TM_THROTTLE=1: as Windows likes it. */
        const char* e = getenv("TM_THROTTLE");
        PROCESS_POWER_THROTTLING_STATE t = { PROCESS_POWER_THROTTLING_CURRENT_VERSION, PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION | PROCESS_POWER_THROTTLING_EXECUTION_SPEED, 0 };
        if (!(e && atoi(e))) SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &t, sizeof t);
    }
    SetUnhandledExceptionFilter(tm_crash_filter);
    AddVectoredExceptionHandler(0 /*last*/, [](EXCEPTION_POINTERS* ep)->LONG{
        if (ep->ExceptionRecord->ExceptionCode == 0xC00000FDu /*STACK_OVERFLOW*/) {
            if (spu_landing_stack(ep->ContextRecord)) return EXCEPTION_CONTINUE_EXECUTION;      /* one sound job ends, not the game */
            fprintf(stderr,"\n[STACKOVERFLOW] infinite recursion detected; backtrace (RVAs):\n");
            void* fr[62]; char name[160]; USHORT n=ps3_backtrace_from(ep->ContextRecord,62,fr);
            for(USHORT i=0;i<n;i++) fprintf(stderr," %s",ps3_code_name(fr[i],name,sizeof name));
            fprintf(stderr,"\n"); cellPad_at_end(); ps3_stdio_flush_crash(); ExitProcess(7);
        }
        if (ep->ExceptionRecord->ExceptionCode == 0xC0000374u /*STATUS_HEAP_CORRUPTION: Windows ends the program without asking the filter*/) {
            tm_crash_filter(ep); ps3_stdio_flush_crash(); TerminateProcess(GetCurrentProcess(), 0xC0000374u);
        }
        return EXCEPTION_CONTINUE_SEARCH; });
    { ULONG g=256*1024; SetThreadStackGuarantee(&g); }  /* reserve stack so the SO handler can run */
    signal(SIGABRT, tm_abort_handler);
    /* The C library stops a program by itself, without a word, when it is handed nonsense: say where first. */
    _set_invalid_parameter_handler([](const wchar_t*, const wchar_t*, const wchar_t*, unsigned, uintptr_t) {
        static LONG once; void* fr[32]; char name[160]; if (InterlockedExchange(&once, 1)) return;
        fprintf(stderr, "\n[CRT] invalid parameter; the game goes on. Backtrace:\n");
        USHORT n = RtlCaptureStackBackTrace(0, 32, fr, NULL); for (USHORT i = 0; i < n; i++) fprintf(stderr, "[CRT]   #%-2u %s\n", i, ps3_code_name(fr[i], name, sizeof name)); });
    _set_purecall_handler([] { fprintf(stderr, "\n[CRT] pure virtual call\n"); abort(); });
    fprintf(stderr, "[calypso] version %s\n", TM_VERSION); say_switches();
    if (const auto wine = (const char*(__cdecl*)(void))(void*)GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version")) fprintf(stderr, "[calypso] on Linux, Wine %s\n", wine());
    ps3_session_end_watch("Twisted Metal");
    setvbuf(stdout, NULL, _IONBF, 0);   /* unbuffered: don't lose prints on kill */
    tm_wrapper_load();                  /* DLSS 5, when it is on: before anything of the renderer calls DXGI or Direct3D 12 */
    /* The render thread first: window, graphics device and shaders come up while the game is loaded below. */
    tm_mouse_install();                 /* the window's first message goes to it */
    tm_cpu_init();                      /* once, before two threads ask */
    tm_warm_start();
    g_rp_place_hook = tm_cpu_replay_thread;
    s_tm_loaded = CreateEventA(NULL, TRUE, FALSE, NULL);
    CreateThread(NULL, 4u * 1024 * 1024, vblank_ticker, NULL, 0, NULL);
#else
    setvbuf(stdout, NULL, _IONBF, 0);   /* same: redirected stdout is block-buffered */
#endif

    {   const char *head = "", *line = ""; if (!tm_gamefile_load(argv[1], &head, &line)) { tm_start_fail(head, line, 7); return 7; }
        tm_files_start(argv[1]); tm_game_register_spu(); }

    /* Flat VM: one host buffer, guest addr -> vm_base + addr. This maps the
     * FULL 32-bit guest space uniformly (page 0, the 0x60000000..0xD0000000
     * range, everything) -- which native-VA mapping can't on Windows, because
     * the OS reserves the low 64 KB and DLLs occupy parts of the mid range.
     * On real PS3 those addresses are RAM, and the game writes to them (its
     * null-object inits land on page 0); calloc backs them so the game runs.
     * HLE functions that take guest pointers must translate via vm_base /
     * vm_write* (which also byte-swap) -- a raw *guest_ptr would deref the host
     * buffer's offset incorrectly. */
#ifdef _WIN32
    /* Reserve the full 4 GB guest space; pages commit on first touch via the VEH. */
    s_stray_on = getenv("TM_COMMITS") ? atoi(getenv("TM_COMMITS")) : 0;
    if (s_stray_on) CloseHandle(CreateThread(NULL, 65536, tm_stray_thread, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL));
    AddVectoredExceptionHandler(1, vm_commit_veh);
    /* Directly below it, one byte per 128-byte line: which stores of the game code must go through the runtime
     * (ppu_loader.cpp: vm_line_flags_init; ppu_rt: flagged). Committed at once, it is never demand-paged. */
    {
        uint8_t* m = (uint8_t*)VirtualAlloc(NULL, VM_SIZE + VM_LINE_FLAGS_SZ, MEM_RESERVE, PAGE_READWRITE);
        if (m && VirtualAlloc(m, VM_LINE_FLAGS_SZ, MEM_COMMIT, PAGE_READWRITE)) {
            vm_line_flags_init(m);
            vm_base = m + VM_LINE_FLAGS_SZ;
        }
    }
    ppu_vm_size = 0;   /* full 32-bit space backed -> OOB guard unnecessary */
#else
    /* The same space as on Windows: 4 GB + 64 KB reserved in one block, each
     * page supplied by the kernel on first touch (MAP_NORESERVE: nothing is
     * committed up front). Every 32-bit guest address is valid and reads zero. */
    {
        void* m = mmap(nullptr, VM_SIZE + VM_LINE_FLAGS_SZ, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        vm_base = (m == MAP_FAILED) ? nullptr : (uint8_t*)m + VM_LINE_FLAGS_SZ;
        if (vm_base) vm_line_flags_init((uint8_t*)m);
    }
    ppu_vm_size = 0;   /* full 32-bit space backed -> OOB guard unnecessary */
#endif
    if (!vm_base) { printf("vm alloc failed\n"); tm_start_fail("NOT ENOUGH MEMORY", "Close some other programs, then start again."); return 1; }

    uint32_t entry = ppu_load_elf(argv[1]);
    if (!entry) { printf("load failed\n"); tm_start_fail("THE GAME'S PROGRAM IS MISSING OR DAMAGED", "Open Calypso: it puts this right. If it does not,\ndelete the folder \"game\\program\" and open Calypso again."); return 1; }
    /* The build is for one EBOOT version (src/tm_addr.h): every by-address hook would fire at the wrong
     * place on another, silently. Refuse a program whose entry descriptor is not the expected one. */
    { auto be32 = [](uint32_t a) { const uint8_t* p = vm_base + a; return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; };
      if (entry != TM_ENTRY_OPD || be32(entry) != TM_ENTRY_FN || be32(entry + 4) != TM_TOC) {
          fprintf(stderr, "[boot] this build is for Twisted Metal EBOOT %s, but %s is not that program "
                          "(entry 0x%08X -> 0x%08X, TOC 0x%08X; expected 0x%08X -> 0x%08X, TOC 0x%08X)\n", TM_EBOOT_NAME, argv[1],
                  entry, be32(entry), be32(entry + 4), TM_ENTRY_OPD, TM_ENTRY_FN, TM_TOC);
          printf("[boot] wrong game program for this build (EBOOT %s expected)\n", TM_EBOOT_NAME);
          tm_start_fail("THIS IS ANOTHER VERSION OF THE GAME", "Calypso needs version " TM_EBOOT_NAME ".\nDelete the folder \"game\\program\" and open Calypso: it makes the right one.");
          return 1;
      }
      fprintf(stderr, "[boot] EBOOT %s (entry 0x%08X, TOC 0x%08X)\n", TM_EBOOT_NAME, entry, TM_TOC); }

    derive_vfs_root(argv[1]);
    printf("[boot] VFS root: %s\n", ppu_vfs_root);

    fprintf(stderr,"[boot-dbg] before ppu_recomp_register\n"); fflush(stderr);
    ppu_recomp_register();   /* lifted function table -> address map */
    fprintf(stderr,"[boot-dbg] after ppu_recomp_register; before ps3_load_prx_modules\n"); fflush(stderr);
    ps3_load_prx_modules();  /* real system PRX (libsre) -> guest RAM + exports */
    fprintf(stderr,"[boot-dbg] after prx; before ppu_hle_init\n"); fflush(stderr);
    ppu_hle_init();          /* firmware import NID -> HLE handlers */
    tm_hle_register_extra(); /* first registration wins the ctx lookup */
    ppu_sysprx_register();   /* boot-critical CRT (sys_initialize_tls, ...) */
    ppu_fs_register();       /* cellFs VFS over the real game directory */
    tm_init_title_metadata();/* real TITLE_ID/TITLE from the disc PARAM.SFO */
    fprintf(stderr,"[boot-dbg] before lv2_init_syscalls\n"); fflush(stderr);
    lv2_init_syscalls();     /* real lv2 syscall table (semaphore/memory/fs/...) */
    fprintf(stderr,"[boot-dbg] after lv2_init_syscalls\n"); fflush(stderr);

    /* Install the guest-callback hook and let the synthetic RSX vblank driver go
     * so the game's frame loop advances (it no-ops until the game registers its
     * vblank/flip handlers during init). */
    g_ps3_guest_caller = harness_guest_caller;
#ifdef _WIN32
    tm_cpu_this_thread();    /* this is the game thread */
    g_spu_task_thread_hook = tm_cpu_spu_task_thread;
    g_spurs_pm_thread_hook = tm_cpu_pm_thread;
    { const char* e = getenv("TM_POSTFX_WAIT");
      if (!e || atoi(e)) { g_rsx_notify_hook = tm_rsx_notify; g_ppu_usleep_hook = tm_usleep_hook; }
      const char* w = getenv("TM_SOUND_WAKE"); if (!w || atoi(w)) g_spurs_sound_ran = tm_mixer_ran; }
    if (tm_mixer_start()) g_spurs_sound_run = tm_mixer_run;      /* tm_mixer.c: its voices on several threads */
    SetEvent(s_tm_loaded);
    CreateThread(NULL, 0, hang_watchdog, NULL, 0, NULL);
    tm_standstill_start();   /* src/tm_standstill.cpp: who holds a game that stands still */
#else
    {
        pthread_t clock_thread;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 4u * 1024 * 1024);
        if (pthread_create(&clock_thread, &attr, tm_frame_clock, nullptr) == 0)
            pthread_detach(clock_thread);
        else
            fprintf(stderr, "[boot] frame clock thread could not be created\n");
        pthread_attr_destroy(&attr);
    }
    tm_gstacks_start();
#endif

    printf("\n[boot] dispatching entry OPD 0x%08X (stack top 0x%08X)\n\n", entry, STACK_TOP);
#ifdef _WIN32
    fprintf(stderr, "[boot] MAIN guest thread tid=%lu\n", (unsigned long)GetCurrentThreadId());
    int rc = ppu_run(entry, STACK_TOP);
#else
    TmGuestRun run = { entry, 0 };
    {
        pthread_t guest_thread;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, TM_MAIN_STACK_BYTES);
        const int err = pthread_create(&guest_thread, &attr, tm_guest_main, &run);
        pthread_attr_destroy(&attr);
        if (err != 0) {
            fprintf(stderr, "[boot] main guest thread could not be created (%d)\n", err);
            return 1;
        }
        pthread_join(guest_thread, nullptr);
    }
    int rc = run.rc;
#endif
    printf("\n[boot] ppu_run returned %d (entry function unwound)\n", rc);
    return 0;
}
