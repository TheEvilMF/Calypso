/*
 * Imports Twisted Metal actually reaches that ps3recomp does not implement.
 *
 * An unregistered NID returns CELL_OK with untouched out-params, which is
 * fine until the missing call is the one that *runs other code*. That is
 * exactly what stalls this title: the engine's FIOS file scheduler builds
 * its mutexes and condition variables inside a sys_ppu_thread_once
 * initialiser. With thread_once faked, the initialiser never runs, the
 * scheduler's lwmutex/lwcond structs stay zeroed, and the game's own
 * diagnostics start printing:
 *
 *     attempt to lock invalid mutex '(null)'
 *     wait for invalid cond 'fios worker cond'      (forever)
 *
 * So thread_once has to be real. The other two here are cheap and were
 * being faked next to it.
 */
#include "../../ps3recomp/runtime/platform/ps3_host_yield.h"
#include "ppu_recomp.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <array>
#include <atomic>
#include <map>
#include <mutex>
#include <algorithm>
#include <thread>
#include <chrono>
#include <string>
#include <set>
#include <vector>
#include <unordered_map>
#include "tm_test_env.h"
#include "tm_addr.h"
#include "tm_balance.h"
#include "tm_eighteen.h"
#include "tm_sky.h"
#include "tm_lock.h"
#include "tm_edge_give.h"

/* 1: the lift comes from BCUS98106 and this file's by-address hooks apply.
 * CMakeLists.txt sets it from TM_TITLE; without it, the original behaviour is
 * kept. */

extern "C" {
void     ps3_hle_register_ctx(uint32_t nid, const char* name, void (*fn)(ppu_context*));
void     ps3_hle_register_fast(uint32_t nid, int (*fn)(ppu_context*));
void     vm_write32(uint64_t a, uint32_t v);
uint64_t ppu_guest_call(uint32_t opd, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3,
                        uint64_t a4, uint64_t a5, uint64_t a6, uint64_t a7);
int32_t  cellGcmMapEaIoAddress(uint32_t ea, uint32_t io, uint32_t size);
}

/* sysPrxForUser 0xA3E3BE68 — sys_ppu_thread_once(once_ctrl, init_opd).
 *
 * `once_ctrl` points at one guest word: 0 = not run yet, 1 = done. Run the
 * initialiser exactly once, on the calling thread, then flip the word.
 *
 * ponytail: one global lock rather than a per-control-word CAS. Correct for
 * any number of threads and initialisers, and it serialises them — if some
 * title's two initialisers ever need to run concurrently, make it a
 * per-address lock. */
static void sys_ppu_thread_once(ppu_context* ctx)
{
    const uint32_t ctrl = (uint32_t)ctx->gpr[3];
    const uint32_t opd  = (uint32_t)ctx->gpr[4];
    static std::mutex once_lock;

    bool run = false;
    {
        std::lock_guard<std::mutex> g(once_lock);
        if (ctrl && vm_read32(ctrl) == 0) {
            vm_write32(ctrl, 1);
            run = true;
        }
    }
    if (run && opd) {
        fprintf(stderr, "[sysprx] sys_ppu_thread_once: running init opd=0x%08X\n", opd);
        ppu_guest_call(opd, 0, 0, 0, 0, 0, 0, 0, 0);
    }
    ctx->gpr[3] = 0;   /* CELL_OK */
}

/* sysPrxForUser 0x42B23552 — sys_prx_register_library(lib).
 * Registers a static library's export table with the loader. Nothing here
 * resolves exports through the guest loader, so acknowledging is enough. */
static void sys_prx_register_library(ppu_context* ctx)
{
    ctx->gpr[3] = 0;
}

/* cellMusicUtility, the "2" family — the XMB custom-soundtrack player. Every call answers through
 * the callback given at initialisation, run from the title's cellSysutilCheckCallback poll: the
 * title's StreamManager waits for each answer (leaving Audio Options froze the game on the
 * FINALIZE_RESULT that never came). No music is ever selected or played here. */
extern "C" int32_t cellSysutilQueueGuestCallbackArgs(uint32_t opd, const uint64_t args[8]);
static std::atomic<uint32_t> s_music_cb{0}, s_music_ud{0};
static void tm_music_answer(uint32_t event, uint32_t result)
{
    const uint64_t a[8] = { event, result, s_music_ud.load(), 0, 0, 0, 0, 0 };
    cellSysutilQueueGuestCallbackArgs(s_music_cb.load(), a);
}
static void cellMusicInitialize2SystemWorkload(ppu_context* ctx)   /* (mode, func, userData, spurs, priority, attr) */
{
    s_music_cb = (uint32_t)ctx->gpr[4]; s_music_ud = (uint32_t)ctx->gpr[5];
    tm_music_answer(1u /* INITIALIZE_RESULT */, 0u);
    ctx->gpr[3] = 0;
}
static void cellMusicInitialize2(ppu_context* ctx)                 /* (mode, spuPriority, func, userData) */
{
    s_music_cb = (uint32_t)ctx->gpr[5]; s_music_ud = (uint32_t)ctx->gpr[6];
    tm_music_answer(1u, 0u);
    ctx->gpr[3] = 0;
}
static void cellMusicFinalize2(ppu_context* ctx)
{
    tm_music_answer(2u /* FINALIZE_RESULT */, 0u);
    ctx->gpr[3] = 0;
}
static void cellMusicSetPlaybackCommand2(ppu_context* ctx)
{
    tm_music_answer(4u /* SET_PLAYBACK_COMMAND_RESULT */, 0u);
    ctx->gpr[3] = 0;
}
static void cellMusicSetVolume2(ppu_context* ctx)
{
    tm_music_answer(5u /* SET_VOLUME_RESULT */, 0u);
    ctx->gpr[3] = 0;
}
static void cellMusicSetSelectionContext2(ppu_context* ctx)
{
    tm_music_answer(6u /* SET_SELECTION_CONTEXT_RESULT */, 0u);
    ctx->gpr[3] = 0;
}
#include "ps3emu/ps3_notice.h"
#include "ps3emu/ps3_write_safely.h"
extern "C" int32_t cellSysutilCheckCallback(void);
extern "C" int ppu_fs_unwritten(char* path, size_t cap);   /* ppu_fs.cpp: the last file the title could not write, and why */
/* A start that failed: the folder for the game's data cannot be written, or content is missing (byte 0x14A4 of the
 * title's content manager; 0x0010C530 and others set it). On the console a box of the system has said so by then, and main waits
 * at 0x0014BF50 for the player to close the game from the console's menu, its wheel still turning. Here: one sentence, and the end. */
static void tm_check_callback(ppu_context* ctx)
{
    if ((uint32_t)ctx->lr == TM_LR_GAVE_UP_1 || (uint32_t)ctx->lr == TM_LR_GAVE_UP_2) {
        char file[1100], why[400]; std::string line = "Some of the game's files are missing or damaged.\n\nCheck your game files in Calypso, then start the game again.";
        if (const int e = ppu_fs_unwritten(file, sizeof file)) {
            write_error_words(e, file, why, sizeof why); std::string dir = file; dir = dir.substr(0, dir.find_last_of("/\\"));
            for (char& c : dir) if (c == '/') c = '\\';
            line = "It must be able to write in this folder:\n" + dir + "\n\n" + why;
        }
        ps3_stop("THE GAME CANNOT START", line.c_str());
    }
    ctx->gpr[3] = (uint64_t)(int64_t)cellSysutilCheckCallback();
}

/* The console's own page to choose music. We have none: the player "went back" (1 = cancelled). Without an answer the title
 * kept ten of its locks, nothing was saved any more and the results page never let go. */
static void cellMusicSelectContents2(ppu_context* ctx)
{
    tm_music_answer(3u /* SELECT_CONTENTS_RESULT */, 1u);
    ctx->gpr[3] = 0;
}
static void cellMusicGetPlaybackStatus2(ppu_context* ctx)          /* (status*) */
{
    if (const uint32_t p = (uint32_t)ctx->gpr[3]) vm_write32(p, 0u /* CELL_MUSIC2_PB_STATUS_STOP */);
    ctx->gpr[3] = 0;
}

/* cellGcmSys 0x626E8518 — cellGcmMapEaIoAddressWithFlags(ea, io, size, flags).
 * Same mapping as cellGcmMapEaIoAddress; the flags select RSX page attributes
 * the software command processor does not model. */
static void cellGcmMapEaIoAddressWithFlags(ppu_context* ctx)
{
    const uint32_t ea = (uint32_t)ctx->gpr[3], io = (uint32_t)ctx->gpr[4];
    const uint32_t size = (uint32_t)ctx->gpr[5], flags = (uint32_t)ctx->gpr[6];
    fprintf(stderr, "[cellGcmSys] MapEaIoAddressWithFlags(ea=0x%08X, io=0x%08X, "
                    "size=0x%X, flags=0x%X)\n", ea, io, size, flags);
    ctx->gpr[3] = (uint64_t)(int64_t)cellGcmMapEaIoAddress(ea, io, size);
}

static void sys_lwcond_create(ppu_context* ctx);
static void cellSpursTasksetAttribute2Initialize(ppu_context* ctx);
static uint64_t g_edge_bytes;    /* total inflated, for progress */
static uint32_t g_edge_dst;      /* where the inflated contents.dat landed */
static uint32_t g_tasksets[8];    /* every taskset the title creates */
static int      g_ntasksets;
static void cellSpursCreateTaskset2(ppu_context* ctx);
static void tm_spurs_destroy_taskset2(ppu_context* ctx);
static void cellSpursAttributeEnableSystemWorkload(ppu_context* ctx);
static void sys_spu_printf_initialize(ppu_context* ctx);
static void cellVideoOutGetDeviceInfo(ppu_context* ctx);
static void cellNetCtlGetState(ppu_context* ctx);
static void cellSpursTaskAttribute2Initialize(ppu_context* ctx);
static std::atomic<uint32_t> g_tm_havok_taskset{0};
static void cellSpursCreateTask2(ppu_context* ctx);
/* TM_HAVOK_NOSPU (default: TM_HAVOK_PPU, so 1 since 2026-12-20; the game writes 0): the game's Havok init (func_00115FF8, the store at
 * 0x0011616C) fills in hkJobQueueCinfo::m_jobQueueHwSetup.m_noSpu = false. With
 * it true Havok's job queue gives every job to the CPU threads, i.e. the main
 * thread, and none to its SPU tasks. The SPU side of the collide jobs is where
 * this port freezes (a compound body's child pairs reach the SPU with an agent
 * type that has no SPU handler, the worker dies, and the step waits on it for
 * good), and one host core runs the whole physics step with time to spare. */
/* TM_HAVOK_PPU=1 (DEFAULT since 2026-12-20, see below; 0 = the game's SPU tasks): the SPU thread pool starts no task
 * (func_00A22168) and TM_HAVOK_NOSPU defaults to 1.
 *
 * It was tried as a cure for the in-match freeze -- Havok's SPU workers dying
 * on agent entries of a type with no SPU handler -- and did not cure it: the
 * PPU side then spun forever over a corrupt agent stream instead. The cause
 * was upstream of both: four executable sections at 0x00C79C80..0x00C7AEBC lie
 * past .sceStub.text, the lift's --code-end stopped at 0x00C79C6C, and every
 * call into them was emitted as a comment. One of them is the constructor of
 * hkpCollisionDispatcher::Agent3Funcs (0x00C79C80), so an agent was registered
 * from uninitialised stack; another is hkMonitorStream::init (0x00C7AE40).
 * Lift with --code-end 0xC7AEBC. */
/* Not switchable within a run (tried 2026-12-20): with m_cellRules 0 and the pool's m_numSpus set to
 * 0 every other stretch, the PPU took jobs built for the SPU side and looped in one for good
 * (func_00B5C924+0x1C8C, runs\hab1_1). The mode is chosen at load time only. */
/* DEFAULT 1 since 2026-12-20 (task list Q). Measured with tools\ab_drive.ps1, 6 runs a mode of 200-240 s
 * on Park, Diablo Pass, Times Square and level 7 (runs\hav_pair.txt, hav_pair2.txt): in-match median and
 * 99th percentile frame times about equal (within run-to-run spread; Diablo Pass median +6%, p99 -14%),
 * but the SPU mode had a 40 s stretch at ~1 fps on Park (runs\hp_spu_1: a step of 100+ rounds a frame,
 * each round starting and joining SPU tasks) and the PPU mode had no slow stretch at all.
 * TM_HAVOK_PPU=0 puts the step back on the SPU tasks. */
static int tm_havok_on_ppu(void)
{
    static int v = -1;
    if (v < 0) { const char* e = getenv("TM_HAVOK_PPU"); v = e ? atoi(e) != 0 : 1;
                 fprintf(stderr, "[havok] physics step on the PPU side: %d (TM_HAVOK_PPU)\n", v); }
    return v;
}
static inline uint64_t tm_now_ns(void);
void TM_FN_HK_PROCESSALLJOBS_LIFTED(ppu_context* ctx);
/* hkSpuJobThreadPool::processAllJobs(this, jobQueue, firstJobType): m_numSpus
 * is this+0xC; with none it starts no SPURS task and leaves the queue to the
 * calling threads. */
void TM_FN_HK_PROCESSALLJOBS(ppu_context* ctx)   /* 1.00 0x00A22168, 1.06 0x00A358D8 (src/tm_addr_*.h) */
{
    if (tm_havok_on_ppu()) {
        static int said = 0;
        const uint32_t pool = (uint32_t)ctx->gpr[3];
        if (!said++) fprintf(stderr, "[havok] SPU thread pool 0x%08X: m_numSpus %u -> 0\n", pool, vm_read32(pool + 0xC));
        vm_write32(pool + 0xC, 0);
    }
    /* Tried 2026-12-20 (TM_HAVOK_SPUS, removed): 2 SPU tasks a round instead of the game's 5 gave
     * the same Park median (9.47 against 9.62 ms): the tasks' number is not what the wait costs. */
    /* The physics step's cost on the calling thread, whichever side runs it: the SPU tasks'
     * waits in one mode, the PPU's own work in the other. A line every 2048 steps. */
    const uint64_t t0 = tm_now_ns();
    TM_FN_HK_PROCESSALLJOBS_LIFTED(ctx);
    static uint64_t s_ns, s_n, s_max;
    const uint64_t dt = tm_now_ns() - t0;
    s_ns += dt; if (dt > s_max) s_max = dt;
    if ((++s_n & 2047) == 0) {
        fprintf(stderr, "[havok] processAllJobs: %.3f ms a call on average, longest %.2f ms (last 2048 calls; %s)\n",
                s_ns / 1e6 / 2048.0, s_max / 1e6, tm_havok_on_ppu() ? "physics on the PPU side" : "SPU tasks");
        s_ns = 0; s_max = 0;
    }
}

/* Map 2 death NaN (2026-12-21): in every broken run Havok's broadphase handed the dispatcher a pair
 * holding a NULL hkpTypedBroadPhaseHandle (read8 NULL+4 = m_type, NULL+5 = m_ownerOffset), the wrong
 * agent ran and the death camera's target went NaN. The pair lists of
 * hkpSimulation::collideEntitiesBroadPhaseDiscrete are checked here (ppu_059 wraps the three calls):
 *   which 0: dispatcher remove pairs (func_00C49288, r4 pairs, r5 count)
 *   which 1: dispatcher add pairs    (func_00C49348, r4 pairs, r5 count)
 *   which 2/3: before/after remove duplicates (func_00C49518, r3 new / r4 removed pair hkArrays)
 * A pair is two u32 handle pointers. TM_BP_LOG=0 silences the report; TM_BP_NULLSKIP=1 drops such
 * pairs before the dispatcher sees them. */
extern "C" void ppu_dump_guest_stack(ppu_context* ctx, const char* tag);
static int tm_bp_env(const char* n, int d) { const char* e = getenv(n); return e && *e ? atoi(e) : d; }
static int tm_bp_bad(uint32_t h) { return h < 0x10000u; }
static double s_step_dt[32]; static uint64_t s_step_ns[32]; static std::atomic<uint32_t> s_step_n{0};
static inline uint64_t tm_now_ns(void);
/* PS3_FTRACE from C++ without windows.h (vm_watch.c): the time if the trace is on, else 0; a span; this thread's share of a processor */
extern "C" uint64_t ps3_ft_now_if_on(void);
extern "C" void ps3_ft_span_ext(int kind, uint32_t who, uint32_t a, uint32_t b, uint64_t t0, uint64_t t1);
extern "C" void ps3_ft_cpu_share(uint32_t who, uint32_t* share, uint32_t* faults);
/* TM_WATCH_BODY=<hex guest address> (off by default; 417D2380 = the player's car body on map 2 in tools\heavy.ps1's
 * drives): its linear velocity (motion at +0xE0, velocity at motion+0xD0) checked before and after every
 * physics step, the last 48 kept; the first time it is not finite or over 500 m/s the history is printed. */
struct tm_wb_rec { uint32_t step; uint8_t post; float v[3], w[3], p[3]; };
static tm_wb_rec s_wb[48]; static uint32_t s_wb_n; static int s_wb_done;
extern "C" void tm_fpe_arm_now(int m);
void tm_fpe_arm_now_c(void) { const int m = tm_bp_env("TM_WATCH_ARM", 3); tm_fpe_arm_now(m >= 1 && m <= 3 ? m : 3); }
static void tm_watch_body(int post)
{
    static uint32_t body = 0xFFFFFFFFu;
    if (body == 0xFFFFFFFFu) { const char* e = getenv("TM_WATCH_BODY"); body = e && *e ? (uint32_t)strtoul(e, nullptr, 16) : 0u; }   /* off unless asked: TM_WATCH_BODY=417D2380 was the map-2 car */
    if (!body || s_wb_done) return;
    const uint32_t mo = body + 0xE0u;
    if (vm_read32(body) == 0 || vm_read32(mo) == 0) return;
    tm_wb_rec r; r.step = s_step_n.load(); r.post = (uint8_t)post;
    auto f = [](uint32_t a) { const uint32_t u = vm_read32(a); float x; memcpy(&x, &u, 4); return x; };
    for (int c = 0; c < 3; c++) { r.v[c] = f(mo + 0xD0u + 4u * c); r.w[c] = f(mo + 0xE0u + 4u * c); r.p[c] = f(mo + 0x40u + 4u * c); }
    /* the risky band: horizontal speed squared below 1/FLT_MAX (2.9387e-39) but not 0. In Java mode (VSCR NJ=0)
     * the air drag's rsqrte overflows there (func_0008D190); counted so clean runs can be told from lucky ones */
    { static int mk, nband; const double h2 = (double)r.v[0] * r.v[0] + (double)r.v[1] * r.v[1];
      if (h2 > 0 && h2 < 2.9387e-39) { if (!mk) { mk = 1; nband++;
          fprintf(stderr, "[body] 0x%08X horizontal v^2 %g < 1/FLT_MAX at physics step %u (band entry %d; Java mode breaks here)\n", body, h2, r.step, nband); } }
      else if (h2 > 1e-30) mk = 0; }
    if (s_wb_n) { const tm_wb_rec& q = s_wb[(s_wb_n - 1) % 48u]; static int jumps;
        const float d0 = r.p[0] - q.p[0], d1 = r.p[1] - q.p[1], d2 = r.p[2] - q.p[2];
        if (d0 * d0 + d1 * d1 + d2 * d2 > 50.f * 50.f && jumps < 12) { jumps++;
            fprintf(stderr, "[body] 0x%08X jumps at physics step %u (%s): pos (%g %g %g) -> (%g %g %g), v (%g %g %g)\n", body, r.step,
                    post ? "during the step" : "between steps", q.p[0], q.p[1], q.p[2], r.p[0], r.p[1], r.p[2], r.v[0], r.v[1], r.v[2]); } }
    s_wb[s_wb_n++ % 48u] = r;
    /* TM_WATCH_ARM=1: once the body is 450 m under the map and falling, arm the floating-point traps
     * (invalid operation and divide by zero) on this thread: the sites that follow name the NaN's maker */
    { static int armed; static int on = -1; if (on < 0) on = tm_bp_env("TM_WATCH_ARM", 0);
      if (on && !armed && r.p[2] < -450.f && r.v[2] < -100.f) { armed = 1; extern void tm_fpe_arm_now_c(void);
          fprintf(stderr, "[body] 0x%08X is %g m down, falling at %g m/s (physics step %u): floating-point traps armed\n", body, r.p[2], r.v[2], r.step);
          tm_fpe_arm_now_c(); } }
    const float sp2 = r.v[0] * r.v[0] + r.v[1] * r.v[1] + r.v[2] * r.v[2];
    if (sp2 == sp2 && sp2 < 500.f * 500.f) return;
    s_wb_done = 1;
    fprintf(stderr, "[body] 0x%08X: velocity %s at physics step %u (%s the step). History, oldest first:\n", body,
            sp2 == sp2 ? "over 500 m/s" : "not finite", r.step, post ? "after" : "before");
    const uint32_t k0 = s_wb_n > 48 ? s_wb_n - 48 : 0;
    for (uint32_t k = k0; k < s_wb_n; k++) { const tm_wb_rec& q = s_wb[k % 48u];
        fprintf(stderr, "[body]   step %u %s: v (%g %g %g) w (%g %g %g) pos (%g %g %g)\n", q.step, q.post ? "after " : "before",
                q.v[0], q.v[1], q.v[2], q.w[0], q.w[1], q.w[2], q.p[0], q.p[1], q.p[2]); }
    fflush(stderr);
}
/* Physics step cost (2026-12-21, the collapse: whole matches at ~700 ms a frame inside the Havok step). Every step is
 * timed; a step over 50 ms (TM_PHYS_SLOW_MS) prints a [phys] line (at most 40, then one a second) with its dt; with
 * TM_PHYS_CENSUS=1, over twice that, the first 3 also print a census of the world's bodies (tm_phys_census: it reads
 * 256 MB of memory, 25 to 30 ms on top). TM_PHYS_STATS=1 adds a summary every 2 s: steps, dt and cost (average and maximum). */
static thread_local uint64_t s_step_t0, s_step_ft0; static thread_local double s_step_cur_dt;
static thread_local uint32_t s_step_world;
/* On a slow step: every rigid body of this world in the game heap (hkpEntity: +8 world, motion at +0xE0 with its
 * position at +0x40 and linear velocity at +0xD0 -- the map-2 layout), the fastest and farthest listed. Tests the
 * idea that one runaway body (huge velocity: a swept box over the whole level) makes every step walk the level mesh. */
static void tm_phys_census(uint32_t world)
{
    if (!world || !vm_base) return;
    struct B { uint32_t ent; float p[3], v[3]; double sp, dist; };
    std::vector<B> bs; uint32_t vt_of_first = 0;
    for (uint32_t a = 0x40000000u; a < 0x50000000u; a += 16u) {
        if (vm_read32(a + 8u) != world) continue;
        const uint32_t vt = vm_read32(a);
        if (vt < 0x00010000u || vt >= 0x02000000u) continue;            /* a vtable in the executable's data */
        const uint32_t mo = a + 0xE0u;
        const uint32_t mvt = vm_read32(mo);
        if (mvt < 0x00010000u || mvt >= 0x02000000u) continue;
        B b; b.ent = a;
        auto f = [](uint32_t x) { const uint32_t u = vm_read32(x); float r; memcpy(&r, &u, 4); return r; };
        for (int c = 0; c < 3; c++) { b.p[c] = f(mo + 0x40u + 4u * c); b.v[c] = f(mo + 0xD0u + 4u * c); }
        b.sp = sqrt((double)b.v[0] * b.v[0] + (double)b.v[1] * b.v[1] + (double)b.v[2] * b.v[2]);
        b.dist = sqrt((double)b.p[0] * b.p[0] + (double)b.p[1] * b.p[1] + (double)b.p[2] * b.p[2]);
        if (!vt_of_first) vt_of_first = vt;
        bs.push_back(b);
    }
    int nonfinite = 0, fast = 0, far_ = 0;
    for (const B& b : bs) { if (!(b.sp == b.sp) || !(b.dist == b.dist) || b.sp > 1e30 || b.dist > 1e30) nonfinite++; else { if (b.sp > 200.0) fast++; if (b.dist > 5000.0) far_++; } }
    fprintf(stderr, "[phys] census of world 0x%08X: %zu bodies, %d not finite, %d over 200 m/s, %d over 5 km from the origin\n", world, bs.size(), nonfinite, fast, far_);
    auto show = [&](const char* what, bool (*cmp)(const B&, const B&)) {
        std::vector<B> s2 = bs; std::sort(s2.begin(), s2.end(), cmp);
        for (size_t i = 0; i < s2.size() && i < 4; i++) { const B& b = s2[i];
            fprintf(stderr, "[phys]   %s: body 0x%08X (vtbl 0x%08X) pos (%g %g %g) v (%g %g %g) |v| %g\n", what, b.ent, vm_read32(b.ent),
                    b.p[0], b.p[1], b.p[2], b.v[0], b.v[1], b.v[2], b.sp); } };
    show("fastest", [](const B& x, const B& y) { const double a = x.sp == x.sp ? x.sp : 1e300, b = y.sp == y.sp ? y.sp : 1e300; return a > b; });
    show("farthest", [](const B& x, const B& y) { const double a = x.dist == x.dist ? x.dist : 1e300, b = y.dist == y.dist ? y.dist : 1e300; return a > b; });
}
extern "C" volatile long g_tm_frame_upd;
extern "C" float tm_parts_fastest(int* moving);   /* tm_floor.cpp */
extern "C" unsigned tm_phys_whole(void);
extern "C" unsigned tm_debris_asleep(void);
static void tm_step_cost(uint64_t ns, double dt)
{
    static std::mutex m; static uint64_t win_t0, cost_sum, cost_max; static double dt_sum, dt_max; static uint32_t n, slow, said;
    static int stats = -1; if (stats < 0) stats = getenv("TM_PHYS_STATS") ? 1 : 0;
    const double ms = (double)ns / 1e6;
    std::lock_guard<std::mutex> lk(m);
    const uint64_t now = tm_now_ns();
    static double slow_ms = -1; if (slow_ms < 0) { const char* e = getenv("TM_PHYS_SLOW_MS"); slow_ms = e ? atof(e) : 50.0; }   /* test: lower */
    if (ms > 2.0 * slow_ms) { static int ncensus = getenv("TM_PHYS_CENSUS") ? 0 : 3; if (ncensus < 3) { ncensus++; tm_phys_census(s_step_world); } }
    if (ms > slow_ms) { slow++; static uint64_t last_said;
        if (said < 40 || now - last_said > 1000000000ull) { said++; last_said = now;
            fprintf(stderr, "[phys] slow physics step: %.1f ms for dt %.2f ms (step %u, %u slow so far, match frame %llu)\n", ms, dt * 1e3,
                    s_step_n.load(), slow, (unsigned long long)g_tm_frame_upd); } }
    if (!stats) return;
    if (!win_t0) win_t0 = now;
    n++; cost_sum += ns; if (ns > cost_max) cost_max = ns; dt_sum += dt; if (dt > dt_max) dt_max = dt;
    static float part_max; static int part_n; { int k; const float v = tm_parts_fastest(&k); if (v > part_max) part_max = v; if (k > part_n) part_n = k; }
    if (now - win_t0 >= 2000000000ull) {
        fprintf(stderr, "[phys] %u steps in %.1f s: dt %.2f ms average, %.2f max; cost %.2f ms average, %.2f max; %d moving parts of the level, fastest %.0f ft/s; %u steps took their frame's whole time\n", n, (double)(now - win_t0) / 1e9,
                dt_sum / n * 1e3, dt_max * 1e3, (double)cost_sum / n / 1e6, (double)cost_max / 1e6, part_n, part_max, tm_phys_whole());
        win_t0 = now; n = 0; cost_sum = cost_max = 0; dt_sum = dt_max = 0; part_max = 0; part_n = 0; }
}
void tm_bodies_look(uint32_t world, int after);      /* tm_boxes.cpp */
extern "C" void tm_step_note(ppu_context* ctx)
{
    tm_bodies_look((uint32_t)ctx->gpr[3], 0);
    tm_watch_body(0);
    const uint32_t i = s_step_n.fetch_add(1) & 31u;
    s_step_dt[i] = ctx->fpr[1]; s_step_ns[i] = tm_now_ns();
    s_step_cur_dt = ctx->fpr[1]; s_step_t0 = s_step_ns[i]; s_step_world = (uint32_t)ctx->gpr[3]; s_step_ft0 = ps3_ft_now_if_on();
}
extern "C" void tm_step_post(ppu_context* ctx)
{
    tm_bodies_look(s_step_world, 1);
    tm_watch_body(1);
    if (s_step_t0) tm_step_cost(tm_now_ns() - s_step_t0, s_step_cur_dt);
#ifdef TM_ADDR_DEBRIS_ALIVE
    if (s_step_ft0) ps3_ft_span_ext(32 /* PS3_FT_PHYSICS */, (uint32_t)ctx->thread_id, vm_read32(TM_ADDR_DEBRIS_ALIVE) | tm_debris_asleep() << 16, (uint32_t)(s_step_cur_dt * 1e6 + 0.5), s_step_ft0, ps3_ft_now_if_on());
#endif
}
extern "C" uint32_t tm_step_count(void) { return s_step_n.load(); }
static void tm_step_dump(void)
{
    const uint32_t n = s_step_n.load();
    const uint32_t k0 = n > 32 ? n - 32 : 0;
    fprintf(stderr, "[bp]   last physics steps (dt in ms, then ms since the previous step):");
    for (uint32_t k = k0; k < n; k++) { const uint32_t i = k & 31u;
        fprintf(stderr, " %.3f/%.2f", s_step_dt[i] * 1e3, k > k0 ? (s_step_ns[i] - s_step_ns[(k - 1) & 31u]) / 1e6 : 0.0); }
    fprintf(stderr, "\n");
}
static int tm_bp_check(uint32_t pairs, int n, const char* what, int fix, ppu_context* ctx)
{
    static int s_log = -1; if (s_log < 0) s_log = tm_bp_env("TM_BP_LOG", 1);
    static std::atomic<long> s_hits{0};
    if (n <= 0 || n > 100000 || tm_bp_bad(pairs)) return n;
    int bad = 0;
    for (int i = 0; i < n; i++) bad += tm_bp_bad(vm_read32(pairs + 8u * i)) | tm_bp_bad(vm_read32(pairs + 8u * i + 4));
    if (!bad) return n;
    const long hit = ++s_hits;
    if (s_log && hit <= 24) {
        fprintf(stderr, "[bp] %s: %d of %d pairs hold a NULL handle (event %ld, physics step %u)\n", what, bad, n, hit, s_step_n.load());
        for (int i = 0, shown = 0; i < n && shown < 6; i++) {
            const uint32_t a = vm_read32(pairs + 8u * i), b = vm_read32(pairs + 8u * i + 4);
            if (!tm_bp_bad(a) && !tm_bp_bad(b)) continue;
            const uint32_t h = tm_bp_bad(a) ? b : a; shown++;
            if (tm_bp_bad(h)) { fprintf(stderr, "[bp]   pair %d: 0x%08X 0x%08X (both NULL)\n", i, a, b); continue; }
            const int8_t off = (int8_t)vm_read8(h + 5);
            const uint32_t coll = h + (int32_t)off;
            fprintf(stderr, "[bp]   pair %d: 0x%08X 0x%08X; other handle id %u type %u ownerOffset %d -> collidable 0x%08X shape 0x%08X owner 0x%08X\n",
                    i, a, b, vm_read32(h), vm_read8(h + 4), off, coll, vm_read32(coll), vm_read32(coll + 0x4));
        }
        if (hit <= 4 && ctx) ppu_dump_guest_stack(ctx, "bp");
        if (hit <= 2) tm_step_dump();
        /* the moved body's motion (entity = collidable - 0x10, the motion embedded at entity+0xE0, its
         * hkMotionState from +0x10): 64 floats, to see whether the position, the swept transform or the
         * velocities went wild */
        if (hit <= 3) for (int i = 0; i < n; i++) {
            const uint32_t a = vm_read32(pairs + 8u * i), b = vm_read32(pairs + 8u * i + 4);
            if (!(tm_bp_bad(a) ^ tm_bp_bad(b))) continue;
            const uint32_t h = tm_bp_bad(a) ? b : a;
            const uint32_t ent = h + (int32_t)(int8_t)vm_read8(h + 5) - 0x10u, mo = ent + 0xE0u;
            fprintf(stderr, "[bp]   body 0x%08X world 0x%08X motion 0x%08X (vtbl 0x%08X type %u):\n", ent, vm_read32(ent + 8), mo, vm_read32(mo), vm_read8(mo + 8));
            for (int r = 0; r < 16; r++) {
                float f[4]; for (int c = 0; c < 4; c++) { const uint32_t u = vm_read32(mo + 16u * r + 4u * c); memcpy(&f[c], &u, 4); }
                fprintf(stderr, "[bp]     +0x%03X: %12g %12g %12g %12g\n", 16 * r, f[0], f[1], f[2], f[3]);
            }
            break;
        }
        fflush(stderr);
    }
    if (!fix) return n;
    int k = 0;
    for (int i = 0; i < n; i++) {
        const uint32_t a = vm_read32(pairs + 8u * i), b = vm_read32(pairs + 8u * i + 4);
        if (tm_bp_bad(a) || tm_bp_bad(b)) continue;
        if (k != i) { vm_write32(pairs + 8u * k, a); vm_write32(pairs + 8u * k + 4, b); }
        k++;
    }
    return k;
}
extern "C" void tm_bp_pairs(ppu_context* ctx, int which)
{
    static int s_fix = -1; if (s_fix < 0) { s_fix = tm_bp_env("TM_BP_NULLSKIP", 0);
        fprintf(stderr, "[bp] broadphase pair check on; NULL pairs %s (TM_BP_NULLSKIP)\n", s_fix ? "dropped" : "kept"); }
    const int n = (int)(int32_t)ctx->gpr[5];
    const int k = tm_bp_check((uint32_t)ctx->gpr[4], n, which ? "add pairs" : "remove pairs", s_fix, ctx);
    if (k != n) ctx->gpr[5] = (uint64_t)(int64_t)k;
}
extern "C" void tm_bp_arrays(uint32_t a, uint32_t b, int which)
{
    if (tm_bp_bad(a) || tm_bp_bad(b)) return;
    tm_bp_check(vm_read32(a), (int)vm_read32(a + 4), which == 2 ? "new pairs before remove duplicates" : "new pairs after remove duplicates", 0, nullptr);
    tm_bp_check(vm_read32(b), (int)vm_read32(b + 4), which == 2 ? "removed pairs before remove duplicates" : "removed pairs after remove duplicates", 0, nullptr);
}

/* func_00B1C1E0: a rigid body gets a new transform (r3 body, r4 hkTransform: 3 rotation columns and the
 * translation, 16 floats). A NaN there sends the broadphase past its sentinel nodes (the NULL-handle pairs
 * above). Logged with the guest call chain; TM_XFORM_FIX=1 skips such a call (the body keeps its last
 * good transform). */
extern "C" int tm_xform_check(ppu_context* ctx)
{
    static int s_fix = -1; if (s_fix < 0) s_fix = tm_bp_env("TM_XFORM_FIX", 0);
    const uint32_t t = (uint32_t)ctx->gpr[4];
    if (tm_bp_bad(t)) return 1;
    float f[16]; int bad = 0;
    for (int i = 0; i < 16; i++) { const uint32_t u = vm_read32(t + 4u * i); memcpy(&f[i], &u, 4);
        if (!(f[i] == f[i]) || f[i] > 1e6f || f[i] < -1e6f) bad = 1; }
    if (!bad) return 1;
    static std::atomic<long> s_n{0};
    const long n = ++s_n;
    if (n <= 12) {
        fprintf(stderr, "[xform] body 0x%08X gets a bad transform (event %ld, lr 0x%08X): rot (%g %g %g)(%g %g %g)(%g %g %g) pos (%g %g %g)%s\n",
                (uint32_t)ctx->gpr[3], n, (uint32_t)ctx->lr, f[0], f[1], f[2], f[4], f[5], f[6], f[8], f[9], f[10], f[12], f[13], f[14],
                s_fix ? "; skipped (TM_XFORM_FIX)" : "");
        if (n <= 3) ppu_dump_guest_stack(ctx, "xform");
        fflush(stderr);
    }
    return s_fix ? 0 : 1;
}

extern "C" int tm_havok_nospu(void)
{
    static int v = -1;
    if (v < 0) { const char* e = getenv("TM_HAVOK_NOSPU"); v = e ? atoi(e) != 0 : tm_havok_on_ppu();
                 fprintf(stderr, "[havok] m_noSpu = %d (TM_HAVOK_NOSPU, default: TM_HAVOK_PPU)\n", v); }
    return v;
}
/* The two words the same init stores after m_noSpu: m_cellRules (+8) and
 * m_spuSchedulePolicy (+0xC) of hkJobQueueHwSetup. The game writes 1 to both:
 * PPU_CANNOT_TAKE_SPU_TASKS, so the main thread never runs a job an SPU could
 * and sits on a semaphore until the SPU tasks report back. TM_HAVOK_CELLRULES=0
 * (PPU_CAN_TAKE_SPU_TASKS) lets it take them; TM_HAVOK_SPUPOLICY overrides the
 * other. Unset: the game's own value. */
extern "C" uint32_t tm_havok_hwsetup(int which, uint32_t game_value)
{
    static int v[2] = { -2, -2 };
    if (v[which] == -2) {
        const char* e = getenv(which ? "TM_HAVOK_SPUPOLICY" : "TM_HAVOK_CELLRULES");
        v[which] = e ? atoi(e) : -1;
        fprintf(stderr, "[havok] %s = %d (game: %u)\n", which ? "m_spuSchedulePolicy" : "m_cellRules",
                v[which] < 0 ? (int)game_value : v[which], game_value);
    }
    return v[which] < 0 ? game_value : (uint32_t)v[which];
}
/* Called from Havok's world init (func_00115FF8, put there by
 * tools/post_lift.py) right before it passes its hkJobQueueHwSetup -- on the
 * stack at r1+0x180 -- to the job queue: m_noSpu (+4, byte), m_cellRules (+8),
 * m_spuSchedulePolicy (+0xC). These used to be hand edits in the generated
 * code and were lost at a re-lift, which left all three switches dead. */
void tm_havok_hw_patch(ppu_context* ctx)
{
    const uint32_t hw = (uint32_t)ctx->gpr[1] + 0x180;
    if (tm_havok_nospu()) vm_write8(hw + 4, 1);
    vm_write32(hw + 8, tm_havok_hwsetup(0, vm_read32(hw + 8)));
    vm_write32(hw + 0xC, tm_havok_hwsetup(1, vm_read32(hw + 0xC)));
}
/* cellSpursJoinTask2(taskset, taskId, s32* exitCode): block until the task has
 * exited. It was unregistered and faked CELL_OK at once, so Havok's PPU side
 * went on while the SPU task it thought it had joined was still running over
 * the same job queue and agent tracks -- corrupt agent entries on the SPU (a
 * pair type with no handler), and the physics step waiting for good. */
extern "C" int spu_taskset2_join(uint32_t taskset_ea, uint32_t task, uint32_t timeout_ms, uint32_t* code);
#ifdef _WIN32
extern "C" __declspec(dllimport) unsigned long __stdcall GetCurrentProcessId(void);
#else
#include <unistd.h>
static unsigned long GetCurrentProcessId(void) { return (unsigned long)getpid(); }
#endif
static void cellSpursJoinTask2(ppu_context* ctx)
{
    const uint32_t ts = (uint32_t)ctx->gpr[3], id = (uint32_t)ctx->gpr[4], out = (uint32_t)ctx->gpr[5];
    uint32_t code = 0;
    const int r = spu_taskset2_join(ts, id, 2000, &code);
    static std::atomic<unsigned> n_all{0}, n_late{0};
    const unsigned n = ++n_all;
    if (r == 0 && n_late++ < 8)
        fprintf(stderr, "[cellSpurs] JoinTask2(taskset=0x%08X, id=%u): task has not exited after 2 s\n", ts, id);
    if (r == 0) {
        /* TM_HANG_CMD=<command>: run it once, with this process id appended,
         * the first time a join times out -- a stack sampler, to see where the
         * task that will not exit is sitting. */
        static std::atomic<int> ran{0};
        const char* cmd = tm_test_env("TM_HANG_CMD");
        if (cmd && !ran.exchange(1)) {
            char line[1024];
            snprintf(line, sizeof line, "%s %lu", cmd, (unsigned long)GetCurrentProcessId());
            fprintf(stderr, "[cellSpurs] join timed out: running TM_HANG_CMD\n"); fflush(stderr);
            system(line);
        }
    }
    if (n == 1 || (n & 8191) == 0)
        fprintf(stderr, "[cellSpurs] JoinTask2: %u joins, %u timed out (last r=%d)\n", n, n_late.load(), r);
    if (out && r == 1) vm_write32(out, code);
    static std::atomic<unsigned> n_srch{0};
    if (r == -2 && n_srch++ < 4)
        fprintf(stderr, "[cellSpurs] JoinTask2(taskset=0x%08X, id=%u): already joined or no such task -> ESRCH\n", ts, id);
    ctx->gpr[3] = (r == -2) ? 0x80410905u : 0;     /* CELL_SPURS_TASK_ERROR_SRCH */
}
static void probe_cellSpursSendSignal(ppu_context* ctx);
static void probe_cellGcmGetFlipStatus(ppu_context* ctx);
static void probe_EventFlagWait(ppu_context* ctx);
static void tm_jq_push_job(ppu_context* ctx);
extern "C" ppu_context* g_tm_postfx_ctx;   /* TEMP: SpuPostFX thread (generated code) */
#pragma comment(linker, "/alternatename:g_tm_postfx_ctx=?g_tm_postfx_ctx@@3PEAUppu_context@@EA")
static void tm_jq_push_job_list(ppu_context* ctx);
static void tm_jq_port_push(ppu_context* ctx);
static void tm_jq_port_sync(ppu_context* ctx);
static void tm_jq_port_try_sync(ppu_context* ctx);
static void tm_jq_sync(ppu_context* ctx);

extern "C" void tm_vdec_register(void);   /* src/vdec_hle.cpp */
extern "C" void ps3_hle_register(unsigned int nid, const char* name, void* handler);
extern "C" int32_t cellSpursBarrierInitialize(uint64_t taskset, uint64_t barrier, uint32_t total);
extern "C" int32_t cellSpursGetTasksetInfo(uint64_t taskset, uint64_t info);

/* ---------------------------------------------------------------------------
 * TM_NO_MLAA=1: skip the game's SPU MLAA (Edge post, edgepost-mlaa-task).
 *
 * Each frame the render thread (func_006588D4) calls func_0065EAC0, which
 * kicks the MLAA SPURS tasks on the context at 0x01928FE0 (set up by
 * func_0065E950 through Edge's init, func_00C3E9D8) and waits for their
 * completion word before the frame is published (label 0x42). Its first
 * instruction reads one byte, 0x00F5B1D8: 0 makes it return at once. The byte
 * is 1 in the ELF's data and nothing in the game writes it, so it is a build
 * option, with MLAA's two parameters (0x40, 0x10) right behind it.
 *
 * Off by default: frames come out without antialiasing. It is for test runs,
 * where the lifted SPU MLAA is the slowest part of a frame, and for telling
 * MLAA apart from the renderer when an image is wrong.
 * ------------------------------------------------------------------------- */
/* TM_SPU_REGDUMP=1 (development): region functions instrumented by
 * tools/spu_regdump.py call this at entry. When a file "regdump_go" appears in
 * the working directory, the next three entries of every instrumented region
 * are printed: lane 0 of registers 2..127 as hex and float, and all four lanes
 * where they differ. That is how a kernel's constants are read off without
 * tracing the whole program. */
extern "C" void tm_spu_regdump(const char* tag, const uint32_t* gpr, const uint8_t* ls)
{
    static int on = -1; if (on < 0) on = getenv("TM_SPU_REGDUMP") ? 1 : 0;
    if (!on) return;
    static std::mutex mx; static std::map<const char*, int> left; static unsigned calls; static int epoch;
    std::lock_guard<std::mutex> lk(mx);
    if ((++calls & 0x3FFu) == 0) { if (FILE* g = fopen("regdump_go", "rb")) { fclose(g); remove("regdump_go"); epoch++; left.clear(); } }
    if (!epoch) return;
    auto it = left.find(tag);
    if (it == left.end()) it = left.emplace(tag, 3).first;
    if (it->second <= 0) return;
    it->second--;
    static char b[32768]; int k = snprintf(b, sizeof b, "[regdump] %s #%d:", tag, 3 - it->second);
    for (int r = 2; r < 128 && k < (int)sizeof b - 96; r++) {
        const uint32_t* w = gpr + r * 4; float f; memcpy(&f, &w[0], 4);
        if (!(w[0] | w[1] | w[2] | w[3])) continue;
        if (w[0] == w[1] && w[1] == w[2] && w[2] == w[3]) k += snprintf(b + k, sizeof b - k, " r%d=%08X(%.6g)", r, w[0], (double)f);
        else k += snprintf(b + k, sizeof b - k, " r%d=%08X,%08X,%08X,%08X(%.6g)", r, w[0], w[1], w[2], w[3], (double)f);
    }
    (void)ls;
    b[k++] = 10; fwrite(b, 1, (size_t)k, stderr);
}

/* The menus and the HUD are a Scaleform (Flash) movie. The title advances it
 * with a fixed 1/30 s step once per rendered frame -- right on the console,
 * which is locked to 30 frames a second, and too fast at any higher rate: the
 * selection highlight pulses once per 19 movie frames, 0.63 s at 30 fps and
 * 0.15 s at 130. GFxMovieView::Advance(deltaT) is func_007D80E0 in BCUS98106
 * (found as the one virtual method the title's ScaleformApp calls every frame
 * with 1/30 in f1, from 0x005B2324); it is only ever reached through its
 * vtable, so redirecting the indirect dispatch covers every call. The wrapper
 * hands it the real time since the movie's previous advance, and the movie
 * keeps its own remainder. TM_UI_REALTIME=0 leaves the title's step alone. */
void TM_FN_GFX_ADVANCE(ppu_context* ctx);   /* GFxMovieView::Advance, src/tm_addr_*.h */
/* MEASUREMENT TM_GFXLOG=1 (2026-12-20, the "Sorry, You Lose" blink): every method of each movie
 * object's virtual table (but Advance) is wrapped once the movie first advances; while gfxlog.go
 * exists in the run folder (deleted when seen) the next 120 frames' calls are logged with their
 * arguments -- a string at r4/r5 printed -- and a count per method and string. The blink is the
 * game toggling something on the scoreboard movie every ~8 frames; this names the call and caller. */
typedef void (*tm_ppu_fn)(ppu_context*);
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a);
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
static struct { uint32_t addr; int slot; tm_ppu_fn orig; } s_gl[256]; static int s_gl_n;
static volatile int s_gl_frames;   /* > 0: logging */
static void tm_gl_arm_check(void)   /* gfxlog.go: log for 2 s (checked from the wrapper too: in a match the movie's Advance is not this hook) */
{
    static std::atomic<unsigned> n{0}; static uint64_t until;
    if ((++n % 200u) == 0) { if (FILE* g = fopen("gfxlog.go", "rb")) { fclose(g); remove("gfxlog.go"); until = tm_now_ns() + 2000000000ull; s_gl_frames = 1;
        fprintf(stderr, "[gfxlog] logging 2 s of calls\n"); } }
    if (s_gl_frames > 0 && tm_now_ns() > until) s_gl_frames = 0;
}
static std::string tm_gl_str(uint32_t ea)
{
    if (ea < 0x10000u || ea >= 0xF0000000u) return "";
    std::string s; for (int i = 0; i < 64; i++) { const uint8_t c = vm_read8(ea + i); if (!c) break; if (c < 32 || c > 126) return ""; s += (char)c; }
    return s.size() >= 2 ? s : "";
}
static void tm_gfxlog_wrap(ppu_context* ctx)
{
    tm_gl_arm_check();
    const uint32_t f = (uint32_t)ctx->ctr; int k = -1;
    for (int i = 0; i < s_gl_n; i++) if (s_gl[i].addr == f) { k = i; break; }
    if (k < 0) { fprintf(stderr, "[gfxlog] called for 0x%08X, not a wrapped method\n", f); return; }
    /* TM_GFXLOG=all: every call with a method name in r4 from the start, its arguments decoded (r6: an
     * array of r7 GFxValues, 16 bytes each: type word at +4, value at +8 -- a double, a bool byte or a
     * string pointer), each distinct line once (at most 4000). For menu logic: which item the game
     * greys out and with what. */
    { static int all = -1; if (all < 0) { const char* e = getenv("TM_GFXLOG"); all = e && !strcmp(e, "all"); }
      if (all) {
        const std::string nm = tm_gl_str((uint32_t)ctx->gpr[4]);
        if (nm.empty()) {   /* GetVariable(result, path) and kin: the path in r5 */
            const std::string p5 = tm_gl_str((uint32_t)ctx->gpr[5]);
            if (!p5.empty()) {
                static std::mutex m5; static std::set<std::string> seen5;
                std::lock_guard<std::mutex> lk(m5);
                if (seen5.size() < 2000 && seen5.insert(p5 + std::to_string(s_gl[k].slot)).second)
                    fprintf(stderr, "[gfxlog] slot %d lr 0x%08X r5 path \"%s\"\n", s_gl[k].slot, (uint32_t)ctx->lr, p5.c_str());
            }
        }
        if (!nm.empty()) {
            std::string line = nm + "(";
            const uint32_t av = (uint32_t)ctx->gpr[6], na = (uint32_t)ctx->gpr[7];
            for (uint32_t i = 0; av >= 0x10000u && na < 12 && i < na; i++) {
                const uint32_t v = av + 16u * i, ty = vm_read32(v + 4) & 0xFFu;
                char b[96];
                if (ty == 2) snprintf(b, sizeof b, "%s", vm_read8(v + 8) ? "true" : "false");
                else if (ty == 3) { uint64_t u = ((uint64_t)vm_read32(v + 8) << 32) | vm_read32(v + 12); double d; memcpy(&d, &u, 8); snprintf(b, sizeof b, "%g", d); }
                else if (ty == 4) snprintf(b, sizeof b, "\"%s\"", tm_gl_str(vm_read32(v + 8)).c_str());
                else snprintf(b, sizeof b, "t%u:%08X", ty, vm_read32(v + 8));
                line += (i ? ", " : ""); line += b;
            }
            line += ")";
            static std::mutex m; static std::set<std::string> seen;
            std::lock_guard<std::mutex> lk(m);
            if (seen.size() < 4000 && seen.insert(line).second)
                fprintf(stderr, "[gfxlog] slot %d lr 0x%08X %s\n", s_gl[k].slot, (uint32_t)ctx->lr, line.c_str());
        }
      } }
    if (s_gl_frames > 0) {
        static std::mutex m; std::lock_guard<std::mutex> lk(m);
        static unsigned lines;
        const std::string a = tm_gl_str((uint32_t)ctx->gpr[4]), b = tm_gl_str((uint32_t)ctx->gpr[5]);
        if (lines++ < 1500)
            fprintf(stderr, "[gfxlog] f%d slot %d 0x%08X this 0x%08X r4 0x%08X%s%s%s r5 0x%08X%s%s%s r6 0x%08X f1 %g\n",
                    s_gl_frames, s_gl[k].slot, f, (uint32_t)ctx->gpr[3], (uint32_t)ctx->gpr[4], a.empty() ? "" : " \"", a.c_str(), a.empty() ? "" : "\"",
                    (uint32_t)ctx->gpr[5], b.empty() ? "" : " \"", b.c_str(), b.empty() ? "" : "\"", (uint32_t)ctx->gpr[6], ctx->fpr[1]);
    }
    s_gl[k].orig(ctx);
}
static void tm_gfxlog_movie(uint32_t movie)
{
    static int on = -1; if (on < 0) on = getenv("TM_GFXLOG") ? 1 : 0;
    if (!on) return;
    static std::mutex m; std::lock_guard<std::mutex> lk(m);
    static uint32_t seen_vt[16]; static int nvt;
    const uint32_t vt = vm_read32(movie);
    { static unsigned hb; if ((++hb % 3000u) == 0) fprintf(stderr, "[gfxlog] %u advances so far (movie 0x%08X, vtable 0x%08X)\n", hb, movie, vt); }
    tm_gl_arm_check();
    for (int i = 0; i < nvt; i++) if (seen_vt[i] == vt) return;
    if (nvt < 16) seen_vt[nvt++] = vt;
    int wrapped = 0;
    for (int slot = 0; slot < 120 && s_gl_n < 256; slot++) {
        const uint32_t d = vm_read32(vt + 4u * slot);
        if (d < 0x10000u || d >= 0x01000000u) break;                 /* past the table */
        const uint32_t f = vm_read32(d);                              /* function descriptor: code address first */
        if (f < 0x10000u || f >= TM_CODE_END_BOUND || f == TM_ADDR_GFX_ADVANCE) continue;
        bool dup = false; for (int i = 0; i < s_gl_n; i++) if (s_gl[i].addr == f) dup = true;
        if (dup) continue;
        const tm_ppu_fn orig = ppu_lookup_function(f);
        if (!orig) continue;
        s_gl[s_gl_n].addr = f; s_gl[s_gl_n].slot = slot; s_gl[s_gl_n].orig = orig; s_gl_n++;
        ppu_register_function(f, tm_gfxlog_wrap); wrapped++;
    }
    fprintf(stderr, "[gfxlog] movie 0x%08X vtable 0x%08X: %d methods wrapped\n", movie, vt, wrapped);
}
#include "tm_pc_options.h"
#include "tm_start_screen.h"
/* The menus are one film, ui.gfx, loaded anew after every match. All of its pages lie in its first picture and run through their fade-in once,
 * unseen, from the moment it is loaded (25 pictures at most, 0.8 s). Some pages move a clip by script when they are opened
 * (func_004ACAA0: the head of ONE PLAYER; also the drivers' and vehicles' data with several players, CONTROLS, CREDITS), and a clip that a
 * script has moved is out of the fade for good: it stays as opaque as it is in that moment. Who went back right after a match opened the page
 * before its first fade was over, and the head stayed away or half faded until the next match. So the fades are over before the film is handed
 * to the game. It has nothing to do with the frame rate: seen at 60 as at 165 (runs j7m_g, j7m_c). TM_FILM_START=0: as the console. */
static inline void tm_drain_tramp(ppu_context* ctx);
static void tm_film_start(ppu_context* ctx, uint32_t movie)      /* after the film's first step */
{
    static const bool on = [] { const char* e = getenv("TM_FILM_START"); return !e || *e != '0'; }();
    if (!on) return;
    tm_drain_tramp(ctx); const auto t0 = std::chrono::steady_clock::now(); const ppu_context back = *ctx; int n = 0;
    for (; n < 30; n++) { *ctx = back; ctx->gpr[3] = movie; ctx->fpr[1] = (double)[](uint32_t u) { float f; memcpy(&f, &u, 4); return f; }(vm_read32(movie + 0x134u)); TM_FN_GFX_ADVANCE(ctx); tm_drain_tramp(ctx); }      /* +134: how long one of its pictures lasts */
    *ctx = back;
    static int said; if (said++ < 40) fprintf(stderr, "[menu] the film 0x%08X is new: its pages have faded in, %d pictures, %.1f ms\n", movie, n, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
}
static void tm_gfx_advance_realtime(ppu_context* ctx)
{
    static std::mutex mx;
    static struct { uint32_t movie; uint64_t last_ns; } seen[8];
    const uint32_t movie = (uint32_t)ctx->gpr[3];
    const float step = (float)ctx->fpr[1];
    tm_gfxlog_movie(movie);
    /* MEASUREMENT (2026-12-20): steps this wrapper leaves alone (not the 1/30 s per-frame step),
     * counted by value and caller, printed every 2000 of them. */
    if (!(step > 0.030f && step < 0.037f)) {
        static std::mutex hm; static struct { float v; uint32_t lr; uint32_t n; } h[32]; static unsigned nh, total;
        std::lock_guard<std::mutex> lk(hm);
        const uint32_t lr = (uint32_t)ctx->lr; unsigned i = 0;
        for (; i < nh; i++) if (h[i].v == step && h[i].lr == lr) break;
        if (i == nh && nh < 32) { h[nh].v = step; h[nh].lr = lr; h[nh].n = 0; nh++; }
        if (i < nh) h[i].n++;
        if (++total == 1 || total % 2000u == 0) {
            char b[2048]; int k = snprintf(b, sizeof b, "[ui-adv] %u advances not converted:", total);
            for (unsigned q = 0; q < nh && k < (int)sizeof b - 48; q++) k += snprintf(b + k, sizeof b - k, " %.5f<-%08X x%u", (double)h[q].v, h[q].lr, h[q].n);
            b[k++] = 10; fwrite(b, 1, (size_t)k, stderr);
        }
    }
    if (step > 0.030f && step < 0.037f) {              /* the per-frame step, not a seek or a zero advance */
        const uint64_t now = (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(
                                 std::chrono::steady_clock::now().time_since_epoch()).count();
        uint64_t last = 0;
        { std::lock_guard<std::mutex> lk(mx);
          int slot = -1, oldest = 0;
          for (int i = 0; i < 8; i++) {
              if (seen[i].movie == movie) { slot = i; break; }
              if (seen[i].last_ns < seen[oldest].last_ns) oldest = i;
          }
          if (slot < 0) { slot = oldest; seen[slot].movie = movie; seen[slot].last_ns = 0; }
          last = seen[slot].last_ns; seen[slot].last_ns = now; }
        if (last && now > last) {
            double dt = (double)(now - last) * 1e-9;
            if (dt > 0.1) dt = 0.1;                    /* a pause or a load: do not fast-forward the movie */
            ctx->fpr[1] = (double)(float)dt;
        }
    }
    const bool fresh = vm_read64(movie + 0x128u) == 0 && !vm_read32(movie + 0x130u);      /* its time in ms, and the part of a picture */
    tm_prompts_movie(ctx, movie);
    TM_FN_GFX_ADVANCE(ctx);
    if (fresh) tm_film_start(ctx, movie);
}
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
static void tm_ui_realtime_install(void)
{
    const char* e = getenv("TM_UI_REALTIME");
    if (e && *e == '0') return;
    ppu_register_function(TM_ADDR_GFX_ADVANCE, tm_gfx_advance_realtime);
    static int said; if (!said) { said = 1; fprintf(stderr, "[tm] UI movie advances in real time (TM_UI_REALTIME=0 for the title's fixed 1/30 s step)\n"); }
}
/* A hook that runs once every game frame in every state (the scoreboard too, where func_0010C898
 * does not run): the frame clock func_004DE2E8 calls 0x004DE120 through a pointer, return address
 * 0x004DE364. Measurements that need a frame tick on the game thread go in tm_clock_frame. */
extern "C" void tm_blinkscan_frame(void);   /* boot_main.cpp, blinkscan.go (measurement) */
static tm_ppu_fn s_clock_orig;
static void tm_clock_frame(ppu_context* ctx)
{
    if ((uint32_t)ctx->lr == TM_LR_FRAME_CLOCK) tm_blinkscan_frame();
    s_clock_orig(ctx);
}
/* The very start of the title's frame, before it reads the controllers: where low latency waits (rsx_reflex.h). */
extern "C" void rsx_reflex_frame_begin(void);
static tm_ppu_fn s_frame_begin_orig;
void tm_wide_frame(ppu_context* ctx);   /* tm_wide.cpp */
void tm_online_frame(ppu_context* ctx); /* tm_online.cpp */
void tm_hud_frame(ppu_context* ctx); void tm_hud_start(void);   /* tm_hud.cpp */
void tm_perf_start(void);               /* tm_perf.cpp */
void tm_music_start(void);              /* tm_music.cpp */
void tm_online_register();
void tm_mods_install(void);
void tm_polish_install(void); void tm_polish_frame(void); void tm_scene_sound_install(void); void tm_mash_install(void); void tm_boxes_install(void); void tm_solver_install(void);
void tm_talon_install(void);   /* tm_polish.cpp */
/* After an update Calypso keeps the old version until this one has been at its title once (launcher\Services\UpdateStep.cs): 20 seconds of pictures after the title's
 * first screen to read. A picture that takes longer than half a second counts for nothing, so a game that stands still is never taken for one that works. */
std::string tm_root(void);              /* tm_pc_options_ui.cpp */
static bool s_first_screen;             /* the health warning is up */
static void tm_update_proven_frame(void)
{
    static bool done; static double sum; static std::chrono::steady_clock::time_point last; if (done || !s_first_screen) return;
    const auto now = std::chrono::steady_clock::now(); const double step = std::chrono::duration<double>(now - last).count(); last = now; if (step < 0.5) sum += step;
    if (sum < 20.0) return;
    done = true; const std::string dir = tm_root() + "calypso-update\\"; FILE* f = fopen((dir + "journal.json").c_str(), "rb"); if (!f) return;      /* nothing waits for it */
    fclose(f); f = fopen((dir + "title.txt").c_str(), "wb"); if (f) fclose(f);
    fprintf(stderr, "[update] this version was at its title: %s\n", f ? "the old one may go" : "title.txt was NOT written"); fflush(stderr);
}
static void tm_frame_begin(ppu_context* ctx)
{
    tm_update_proven_frame();
    const uint64_t t0 = ps3_ft_now_if_on();
    rsx_reflex_frame_begin();
    if (t0) { const uint64_t t1 = ps3_ft_now_if_on(); if (t1 > t0 + 20000u) ps3_ft_span_ext(28 /* PS3_FT_PACE */, (uint32_t)ctx->thread_id, 1, 0, t0, t1); }
    tm_wide_frame(ctx); tm_hud_frame(ctx); tm_online_frame(ctx); tm_sky_frame(ctx) /* behind it: it knows who the host is */; tm_lock_frame(ctx); tm_polish_frame(); s_frame_begin_orig(ctx);
}
static void tm_frame_begin_install(void)
{
#ifdef TM_ADDR_FRAME_BEGIN
    s_frame_begin_orig = ppu_lookup_function(TM_ADDR_FRAME_BEGIN);
    if (s_frame_begin_orig) ppu_register_function(TM_ADDR_FRAME_BEGIN, tm_frame_begin);
    else fprintf(stderr, "[tm] frame begin: 0x%08X not registered, no low latency\n", TM_ADDR_FRAME_BEGIN);
#endif
}
static void tm_clock_hook_install(void)
{
    if (!getenv("TM_BLINKSCAN") && !getenv("TM_WTRACE") && !getenv("TM_FPE_TRAP")) return;   /* TM_WTRACE: boot_main.cpp arms it from the frame hook */
    s_clock_orig = ppu_lookup_function(TM_ADDR_FRAME_CLOCK_INNER);
    if (!s_clock_orig) { fprintf(stderr, "[tm] frame clock hook: 0x%08X not registered, not hooked\n", TM_ADDR_FRAME_CLOCK_INNER); return; }
    ppu_register_function(TM_ADDR_FRAME_CLOCK_INNER, tm_clock_frame);
}

static void tm_apply_no_mlaa(void)
{
    const char* e = getenv("TM_NO_MLAA");
    if (!e || !*e || *e == '0') return;
    /* BCUS98106: the same function is func_0065DD70, its byte 0x00F5B158
     * (1, then the parameters 0x40 and 0x10, as in the European build). */
    static const char path[] = TM_MLAA_PATH;   /* src/tm_addr_*.h (the build path changed in 1.06) */
    const uint32_t flag = TM_ADDR_MLAA_FLAG, path_ea = TM_ADDR_MLAA_PATH;
    for (uint32_t i = 0; i < sizeof path - 1; i++)
        if (vm_read8(path_ea + i) != (uint8_t)path[i]) {
            fprintf(stderr, "[tm] TM_NO_MLAA: not the expected executable, left alone\n");
            return;
        }
    if (vm_read8(flag) != 1u) {
        fprintf(stderr, "[tm] TM_NO_MLAA: MLAA flag at 0x%08X is %u, not 1; left alone\n",
                flag, vm_read8(flag));
        return;
    }
    vm_write8(flag, 0);
    fprintf(stderr, "[tm] TM_NO_MLAA: SPU MLAA off (0x%08X = 0)\n", flag);
}

static void tm_sound_install(void);   /* further down */
extern "C" int tm_ab_phase(void);

/* Crazy 8, Yellow Jacket and Twister (tm_newcars.cpp). Their part of each frame runs right before the title's own beginning of it: behind tm_frame_begin, which is hooked in front of it further down. */
void tm_newcars_install(void); void tm_newcars_pictures(unsigned (*add)(const char* dir)); extern "C" unsigned rsx_live_draw_add_textures(const char* dir); void tm_newcars_frame(void); void tm_watch_frame(ppu_context* ctx); void tm_cage_frame(ppu_context* ctx), tm_cage_updated(void) /* tm_cage.cpp */; void tm_report_frame(ppu_context* ctx); void tm_report_world(const char* next) /* tm_report.cpp */; void tm_name_key(void); extern float (*tm_newcar_balance)(const char* name, float own, bool whole); float tm_balance_own(const char* name, float own, bool whole);      /* tm_balance.cpp */
void tm_carsize_install(void);       /* tm_carsize.cpp: Darkside a tenth smaller */
void tm_fullcars_install(void);      /* tm_fullcars.cpp: the others' cars as their owners see them */
static tm_ppu_fn s_newcars_frame_orig;
static void tm_newcars_start(void)
{
    tm_newcar_balance = tm_balance_own; tm_carsize_install(); tm_fullcars_install(); tm_newcars_install();
#ifdef TM_ADDR_FRAME_BEGIN
    s_newcars_frame_orig = ppu_lookup_function(TM_ADDR_FRAME_BEGIN);
    if (s_newcars_frame_orig) ppu_register_function(TM_ADDR_FRAME_BEGIN, [](ppu_context* ctx) { tm_cage_frame(ctx); tm_newcars_frame(); tm_watch_frame(ctx); tm_report_frame(ctx); s_newcars_frame_orig(ctx); });
#endif
}

extern "C" int (*g_spu_ab_phase)(void);   /* ps3recomp spu_channels.c: TM_AB's phase for runtime experiments */
extern "C" void rsx_live_draw_set_tm_post_addrs(uint32_t blk, uint32_t blk2, uint32_t flare, uint32_t ao_table, uint32_t lum_out);
extern "C" void rsx_live_draw_set_tm_seconds_addr(uint32_t seconds);
static int tm_a2o_fast(ppu_context* ctx);   /* further down, by the command stream code */
/* The game asks which pads are there: once a picture, right before it works out how they vibrate (tm_rate.cpp). */
extern "C" int32_t cellPadGetInfo2(void* info); extern "C" void tm_rate_pads(void);
static void tm_pads_there(ppu_context* ctx) { tm_rate_pads(); ctx->gpr[3] = (uint64_t)(int64_t)cellPadGetInfo2((void*)(uintptr_t)(uint32_t)ctx->gpr[3]); }

extern "C" void tm_hle_register_extra(void)
{
    g_spu_ab_phase = tm_ab_phase;
#ifdef TM_TMPOST_BLK
    /* the GPU post-FX pass's view of the title's post-FX data (ps3recomp rsx_live_draw.c; docs/migration106 A23) */
    rsx_live_draw_set_tm_post_addrs(TM_TMPOST_BLK, TM_TMPOST_BLK2, TM_TMPOST_FLARE, TM_TMPOST_AO_TABLE, TM_TMPOST_LUM_OUT);
#endif
#ifdef TM_TMPOST_SECONDS
    rsx_live_draw_set_tm_seconds_addr(TM_TMPOST_SECONDS);
#endif
    tm_apply_no_mlaa();   /* the ELF is loaded; no guest thread runs yet */
    tm_ui_realtime_install();
    tm_dialog_install();
    tm_prompts_install();
    tm_newcars_start();       /* before the mods: a mod's file wins over ours */
    tm_mods_install();        /* after it: a mod's menu file gets the prompts too */
    tm_newcars_pictures(rsx_live_draw_add_textures);      /* and its textures win over ours */
    tm_polish_install();
    tm_hud_start(); tm_perf_start(); tm_music_start();
    tm_frame_begin_install();
    tm_sky_install();         /* time of day and weather */
    tm_sound_install(); tm_scene_sound_install(); tm_mash_install(); tm_talon_install(); tm_boxes_install(); tm_solver_install();
    tm_clock_hook_install();
    /* TM_POKE32=<addr hex>:<value hex>[,...]: overwrite 32-bit words of the loaded
     * image before any guest code runs (experiments on its constants). */
    if (const char* e = tm_test_env("TM_POKE32")) {
        while (*e) {
            char* end; const uint32_t a = (uint32_t)strtoul(e, &end, 16);
            if (*end != ':') break;
            const uint32_t v = (uint32_t)strtoul(end + 1, &end, 16);
            fprintf(stderr, "[tm] TM_POKE32 0x%08X: 0x%08X -> 0x%08X\n", a, vm_read32(a), v);
            vm_write32(a, v);
            e = *end == ',' ? end + 1 : end;
            if (*end != ',') break;
        }
    }
    tm_vdec_register();
    tm_name_key(); tm_online_register();
    ps3_hle_register_fast(0x21AC3697u, tm_a2o_fast);   /* cellGcmAddressToOffset */
    ps3_hle_register_ctx(0xA703A51Du, "cellPadGetInfo2",          tm_pads_there);
    ps3_hle_register_ctx(0xA3E3BE68u, "sys_ppu_thread_once",      sys_ppu_thread_once);
    ps3_hle_register_ctx(0x42B23552u, "sys_prx_register_library", sys_prx_register_library);
    ps3_hle_register_ctx(0x626E8518u, "cellGcmMapEaIoAddressWithFlags",
                         cellGcmMapEaIoAddressWithFlags);
    ps3_hle_register_ctx(0xDA0EB71Au, "sys_lwcond_create", sys_lwcond_create);
    ps3_hle_register_ctx(0x61865281u, "cellMusicInitialize2SystemWorkload", cellMusicInitialize2SystemWorkload);
    ps3_hle_register_ctx(0xBE50B11Eu, "cellMusicInitialize2",          cellMusicInitialize2);
    ps3_hle_register_ctx(0x7BE4DC31u, "cellMusicFinalize2",            cellMusicFinalize2);
    ps3_hle_register_ctx(0x98947A6Eu, "cellMusicSetPlaybackCommand2",  cellMusicSetPlaybackCommand2);
    ps3_hle_register_ctx(0x4014C246u, "cellMusicSetVolume2",           cellMusicSetVolume2);
    ps3_hle_register_ctx(0x2BDC5D6Bu, "cellMusicSetSelectionContext2", cellMusicSetSelectionContext2);
    ps3_hle_register_ctx(0xAD04CDDDu, "cellMusicSelectContents2",      cellMusicSelectContents2);
    ps3_hle_register_ctx(0x189A74DAu, "cellSysutilCheckCallback",      tm_check_callback);
    ps3_hle_register_ctx(0x648B7611u, "cellMusicGetPlaybackStatus2",   cellMusicGetPlaybackStatus2);

    ps3_hle_register_ctx(0xC2ACDF43u, "_cellSpursTasksetAttribute2Initialize",
                         cellSpursTasksetAttribute2Initialize);
    ps3_hle_register_ctx(0x4A6465E3u, "cellSpursCreateTaskset2", cellSpursCreateTaskset2);
    ps3_hle_register_ctx(0x1EBCF459u, "cellSpursDestroyTaskset2", tm_spurs_destroy_taskset2);
    ps3_hle_register_ctx(0x9DCBCB5Du, "cellSpursAttributeEnableSystemWorkload",
                         cellSpursAttributeEnableSystemWorkload);
    ps3_hle_register_ctx(0x45FE2FCEu, "_sys_spu_printf_initialize", sys_spu_printf_initialize);

    ps3_hle_register_ctx(0x1E930EEFu, "cellVideoOutGetDeviceInfo", cellVideoOutGetDeviceInfo);
    ps3_hle_register_ctx(0x8B3EBA69u, "cellNetCtlGetState", cellNetCtlGetState);

    ps3_hle_register_ctx(0x8ADADF65u, "_cellSpursTaskAttribute2Initialize",
                         cellSpursTaskAttribute2Initialize);
    ps3_hle_register_ctx(0xE14CA62Du, "cellSpursCreateTask2", cellSpursCreateTask2);
    ps3_hle_register_ctx(0xA7A94892u, "cellSpursJoinTask2", cellSpursJoinTask2);
    ps3_hle_register_ctx(0xE0A6DBE4u, "_cellSpursSendSignal", probe_cellSpursSendSignal);
    ps3_hle_register_ctx(0x72A577CEu, "cellGcmGetFlipStatus", probe_cellGcmGetFlipStatus);
    ps3_hle_register_ctx(0x373523D4u, "cellSpursEventFlagWait", probe_EventFlagWait);
    ps3_hle_register_ctx(0x90E392CFu, "cellSpursJq push job", tm_jq_push_job);
    ps3_hle_register_ctx(0x9396BE1Du, "cellSpursJq sync", tm_jq_sync);
    ps3_hle_register_ctx(0x4E1A17A6u, "cellSpursJq port push", tm_jq_port_push);
    ps3_hle_register_ctx(0x1B6EEA7Eu, "cellSpursJq push job list", tm_jq_push_job_list);
    ps3_hle_register_ctx(0x634B1502u, "cellSpursJobQueuePortSync", tm_jq_port_sync);
    ps3_hle_register_ctx(0x80A0264Cu, "cellSpursJobQueuePortTrySync", tm_jq_port_try_sync);
    /* The post-FX library init creates its taskset, a barrier for its six
     * tasks and the tasks themselves, then reads the taskset's workload id
     * back. Neither call is in the generated table. */
    ps3_hle_register(0x7FDF4FEFu, "cellSpursBarrierInitialize",
                     (void*)cellSpursBarrierInitialize);
    ps3_hle_register(0x9FCB567Bu, "cellSpursGetTasksetInfo", (void*)cellSpursGetTasksetInfo);
}

/* ---------------------------------------------------------------------------
 * sys_lwcond_create (sysPrxForUser 0xDA0EB71A) — fix the struct layout.
 *
 * The PS3 ABI is
 *     struct sys_lwcond_t { sys_lwmutex_t *lwmutex; u32 lwcond_queue; }
 * with a 32-bit guest pointer, so the mutex EA is the FIRST 4 bytes.
 * ps3recomp models it as a big-endian 64-bit EA at +0x00 with the queue id at
 * +0x08. Nothing notices while only the runtime touches the struct — but this
 * game does touch it. Its FIOS wrapper is 24 bytes:
 *
 *     +0x00 vtable   +0x08 name   +0x10 sys_lwcond_t
 *
 * and Cond::wait (guest 0x0077A2E0) validates with
 * `if (*(u32*)(this + 0x10) == 0) print("wait for invalid cond '%s'")`.
 * Against the be64 layout that word is the high half of the EA: always zero.
 * So every FIOS wait short-circuits, the two media threads spin instead of
 * blocking, one of them keeps the scheduler lwmutex, and the main thread
 * deadlocks behind it. That is the whole hang.
 *
 * Write the mutex EA into BOTH words. The first satisfies the guest ABI and
 * the game's check; the second doubles as the queue id and makes the runtime's
 * `(u32)vm_read64(lwcond + 0)` in sys_lwcond_wait still truncate to the mutex,
 * so its wait keeps working unmodified.
 *
 * ponytail: the real fix is the layout in ps3recomp's ppu_sysprx.cpp, which
 * would also need its sys_lwcond_wait to read +0x00 as 32-bit. Doing it here
 * keeps the change inside this repo; upstream it when the runtime is touched.
 * ------------------------------------------------------------------------- */
static void sys_lwcond_create(ppu_context* ctx)
{
    const uint32_t lwcond  = (uint32_t)ctx->gpr[3];
    const uint32_t lwmutex = (uint32_t)ctx->gpr[4];
    vm_write32(lwcond + 0x00, lwmutex);   /* guest ABI: 32-bit lwmutex pointer */
    vm_write32(lwcond + 0x04, lwmutex);   /* lwcond_queue; keeps the be64 read valid */
    ctx->gpr[3] = 0;
}

/* ---------------------------------------------------------------------------
 * cellSpurs "2" taskset API.
 *
 * The runtime implements the v1 taskset path (cellSpursCreateTaskset), which
 * builds the real big-endian CellSpursTaskset the lifted SPU side reads and
 * sets the init flag cellSpursCreateTask gates on. This game uses the v2 API
 * instead, so that flag was never set and every task creation came back
 *
 *     [cellSpurs] CreateTask REJECT no-init (taskset=... elf=...)
 *
 * The v2 entry points differ from v1 only in carrying their options in an
 * attribute struct rather than as arguments, and the runtime's v1 ignores
 * those options anyway — so forward to it.
 * ------------------------------------------------------------------------- */
extern "C" int32_t cellSpursCreateTaskset(void* spurs, void* taskset, uint64_t args,
                                          const void* priority, uint32_t maxContention);

/* CellSpursTasksetAttribute2, 512 bytes:
 *   +0x00 revision  +0x04 name  +0x08 args  +0x10 priority[8]
 *   +0x18 max_contention  +0x1C enable_clear_ls  +0x20 task_name_buffer */
#define TSA2_SIZE      512
#define TSA2_ARGS      0x08
#define TSA2_PRIORITY  0x10
#define TSA2_MAXCONT   0x18

/* _cellSpursTasksetAttribute2Initialize(attr, revision) */
static void cellSpursTasksetAttribute2Initialize(ppu_context* ctx)
{
    const uint32_t attr = (uint32_t)ctx->gpr[3];
    const uint32_t revision = (uint32_t)ctx->gpr[4];
    if (!attr) { ctx->gpr[3] = (uint64_t)(int64_t)(int32_t)0x80410901; return; }
    for (uint32_t o = 0; o < TSA2_SIZE; o += 4) vm_write32(attr + o, 0);
    vm_write32(attr + 0x00, revision);
    vm_write32(attr + TSA2_PRIORITY + 0, 0x01010101);   /* priority[0..7] = 1 */
    vm_write32(attr + TSA2_PRIORITY + 4, 0x01010101);
    vm_write32(attr + TSA2_MAXCONT, 8);
    fprintf(stderr, "[cellSpurs] TasksetAttribute2Initialize(attr=0x%08X, rev=%u)\n",
            attr, revision);
    ctx->gpr[3] = 0;
}

/* cellSpursCreateTaskset2(spurs, taskset, attr) */
extern "C" void spu_taskset2_register(uint32_t ea);   /* runtime spu_workload.c */
extern "C" void spurs_taskset2_made(uint32_t taskset_ea);   /* cellSpurs.c: gives back what the last level left open */
extern "C" int32_t cellSpursDestroyTaskset2(void* taskset);
extern "C" int64_t sys_event_flag_create(ppu_context* ctx);   /* runtime sys_event.c */
extern "C" void spu_taskset_start_pending(uint32_t taskset_ea);   /* runtime spu_workload.c */
static void cellSpursCreateTaskset2(ppu_context* ctx)
{
    const uint32_t spurs = (uint32_t)ctx->gpr[3], taskset = (uint32_t)ctx->gpr[4];
    const uint32_t attr = (uint32_t)ctx->gpr[5];
    const uint64_t args = attr ? vm_read64(attr + TSA2_ARGS) : 0;
    const uint32_t maxcont = attr ? vm_read32(attr + TSA2_MAXCONT) : 8;
    if (g_ntasksets < (int)(sizeof g_tasksets / sizeof *g_tasksets))
        g_tasksets[g_ntasksets++] = taskset;
    fprintf(stderr, "[cellSpurs] CreateTaskset2(spurs=0x%08X, taskset=0x%08X, attr=0x%08X) "
                    "args=0x%llX maxContention=%u -> v1 CreateTaskset\n",
            spurs, taskset, attr, (unsigned long long)args, maxcont);
    /* CellSpursTaskset2 is 0x2900 bytes and the SDK zeroes all of it; the v1
     * call below only initializes the first 0x1900. The rest is per-task state
     * the SPU-side taskset2 code scans (128 x 16 bytes at +0x1980), and left as
     * whatever the heap held before -- texture data, here -- a Havok SPU task
     * looped over it forever and the physics step waited on that task. */
    if (taskset)
        for (uint32_t o = 0; o < 0x2900; o += 4) vm_write32(taskset + o, 0);
    if (taskset) { spu_taskset2_register(taskset); spurs_taskset2_made(taskset); }
    const int32_t rc = cellSpursCreateTaskset(
        (void*)(uintptr_t)spurs, (void*)(uintptr_t)taskset, args,
        attr ? (const void*)(uintptr_t)(attr + TSA2_PRIORITY) : nullptr, maxcont);
    /* The taskset header after task_info[128] (0x80 + 128 * 0x30): size at +0x1890. The SPU-side
     * taskset2 calls refuse a taskset whose size is below sizeof(Taskset2) --
     * Havok's join-all loop retried forever on that error. It used to pass by
     * luck, on whatever heap bytes sat there. */
    if (taskset && rc == 0) vm_write32(taskset + 0x1890, 0x2900);
    /* ...and its two lv2 event flags at +0x1898/+0x189C. The SPU-side
     * cellSpursCreateTask2 -- Havok's master task recreates its workers from
     * the SPU every step -- returns INVAL when both ids are 0, and the master
     * retried that forever. The scratch id slot is the taskset's unused tail. */
    if (taskset && rc == 0) {
        for (uint32_t k = 0; k < 2; k++) {
            ppu_context t = *ctx;
            t.gpr[3] = taskset + 0x28F0; t.gpr[4] = 0; t.gpr[5] = 0;
            if (sys_event_flag_create(&t) == 0)
                vm_write32(taskset + 0x1898 + 4 * k, vm_read32(taskset + 0x28F0));
        }
        vm_write32(taskset + 0x28F0, 0);
        fprintf(stderr, "[cellSpurs] Taskset2 0x%08X event flags %u/%u\n", taskset,
                vm_read32(taskset + 0x1898), vm_read32(taskset + 0x189C));
    }
    ctx->gpr[3] = (uint64_t)(int64_t)rc;
}
/* cellSpursDestroyTaskset2(taskset): the end of every level (0xA2F868, after it has joined all tasks). */
static void tm_spurs_destroy_taskset2(ppu_context* ctx)
{
    const uint32_t taskset = (uint32_t)ctx->gpr[3];
    for (int i = 0; i < g_ntasksets; i++) if (g_tasksets[i] == taskset) {
        for (g_ntasksets--; i < g_ntasksets; i++) g_tasksets[i] = g_tasksets[i + 1];   /* the newest stays the last */
    }
    ctx->gpr[3] = (uint64_t)(int64_t)cellSpursDestroyTaskset2((void*)(uintptr_t)taskset);
}
/* cellSpursAttributeEnableSystemWorkload(attr, priority[8], maxSpu, isPreemptible[8]).
 * Reserves an SPU for the system workload. The runtime schedules workloads on
 * the host, so there is nothing to reserve — acknowledging is the whole job. */
static void cellSpursAttributeEnableSystemWorkload(ppu_context* ctx)
{
    ctx->gpr[3] = 0;
}

/* _sys_spu_printf_initialize(agent, ...): registers the SPU printf relay. SPU
 * printf output has nowhere to arrive from here; succeed so the CRT continues. */
static void sys_spu_printf_initialize(ppu_context* ctx)
{
    ctx->gpr[3] = 0;
}

/* ---------------------------------------------------------------------------
 * The game's own logger, on the host.
 *
 * Twisted Metal routes its boot trace through one function, guest 0x0034ACAC,
 * as log(level, fmt, ...). Its output never reaches the console here, so the
 * whole boot is invisible past the handful of lines that go through printf
 * directly — and this binary kept 731 Class::method strings and 359 source
 * paths, so that trace is the best instrument available for finding where boot
 * gives up.
 *
 * ppu_register_function overrides a guest address with a host implementation,
 * so replace it: read the format string out of guest memory and render it with
 * the PPC64 argument registers. Enabled with TM_GAMELOG=1.
 * ------------------------------------------------------------------------- */

static const char* tm_gstr(uint32_t ea, char* buf, size_t cap)
{
    if (!ea) return "(null)";
    size_t i = 0;
    /* The title's localised text is UTF-16BE, so an ASCII read stops on the
     * leading zero byte and reports every string as empty. Detect that and
     * transcode the Latin-1 range, which covers every name we look at. */
    if ((vm_read32(ea & ~3u) >> ((3 - (ea & 3)) * 8) & 0xFF) == 0) {
        for (; i + 1 < cap; i++) {
            const uint32_t a = ea + i * 2;
            const uint32_t hi = (vm_read32(a & ~3u) >> ((3 - (a & 3)) * 8)) & 0xFF;
            const uint32_t lo = (vm_read32((a + 1) & ~3u) >> ((3 - ((a + 1) & 3)) * 8)) & 0xFF;
            if (!hi && !lo) break;
            buf[i] = hi ? '?' : (char)lo;
        }
        buf[i] = 0;
        return buf;
    }
    for (; i + 1 < cap; i++) {
        uint32_t w = vm_read32((ea + i) & ~3u);
        char c = (char)((w >> ((3 - ((ea + i) & 3)) * 8)) & 0xFF);
        if (!c) break;
        buf[i] = c;
    }
    buf[i] = 0;
    return buf;
}

/* Render the guest's printf-style call. Only the conversions this title's log
 * strings actually use are handled; anything else prints its own spec back so
 * the line stays readable rather than silently losing an argument. */
static void tm_game_log(ppu_context* ctx)
{
    char fmt[512], sbuf[256];
    std::string out; out.reserve(256);
    char nb[64];
    tm_gstr((uint32_t)ctx->gpr[4], fmt, sizeof fmt);

    int argi = 5;                       /* r5..r10 hold the varargs */
    int fargi = 1;                      /* f1..f13 hold varargs floats */
    /* TM_GAMELOG=2 prefixes each line with the guest address that logged it,
     * which is the only practical way to locate a message in a stripped
     * binary whose string references the static cross-reference misses. */
    if (getenv("TM_GAMELOG") && atoi(getenv("TM_GAMELOG")) > 1)
        { snprintf(nb, sizeof nb, "[game @%08X] ", (uint32_t)ctx->lr - 4); out += nb; }
    else
        out += "[game] ";
    for (const char* p = fmt; *p; p++) {
        if (*p != '%') { out += *p; continue; }
        /* The Ui state machine's format strings start "!@#$%^&* %s::onEnter",
         * so a scan that skips forward to the next conversion character walks
         * straight over "^&* " and consumes the class name as the argument to
         * a spec that was never there. Only accept a run of real printf flags,
         * width, precision and length modifiers; anything else is literal. */
        const char* spec = p;
        const char* q = p + 1;
        while (*q && strchr("-+ #0123456789.hlLqjzt'", *q)) q++;
        if (*q == '%') { out += '%'; p = q; continue; }
        if (!*q || !strchr("diouxXeEfgGcspn", *q)) { out += '%'; continue; }
        p = q;
        uint64_t a = (argi <= 10) ? ctx->gpr[argi++] : 0;
        switch (*p) {
        case 's': out += tm_gstr((uint32_t)a, sbuf, sizeof sbuf); break;
        case 'p': snprintf(nb, sizeof nb, "0x%08X", (uint32_t)a); out += nb; break;
        case 'c': out += (char)a; break;
        case 'e': case 'E': case 'f': case 'g': case 'G':
            /* A varargs float consumes its GPR slot *and* is passed in f1..f13,
             * so the argi bump above is right and the value comes from the FPR.
             * The Ui state machine timestamps every transition with %f, which is
             * how long each legal screen has been up. */
            snprintf(nb, sizeof nb, "%g", fargi <= 13 ? ctx->fpr[fargi++] : 0.0); out += nb; break;
        case 'd': case 'i': snprintf(nb, sizeof nb, "%d", (int32_t)a); out += nb; break;
        case 'u': snprintf(nb, sizeof nb, "%u", (uint32_t)a); out += nb; break;
        case 'o': snprintf(nb, sizeof nb, "%o", (uint32_t)a); out += nb; break;
        case 'x': snprintf(nb, sizeof nb, "%x", (uint32_t)a); out += nb; break;
        case 'X': snprintf(nb, sizeof nb, "%X", (uint32_t)a); out += nb; break;
        default:  out.append(spec, (size_t)(p - spec + 1)); break;
        }
    }
    fwrite(out.data(), 1, out.size(), stderr);   /* one write: other threads' lines no longer land mid-line */
    fflush(stderr);
    ctx->gpr[3] = 0;
}

#ifdef TM_LINE_NO_SOUND_PLACE
/* The title can have 128 sounds of its own at a time; one that finds no place is not played (a loop asks again in the next picture). Seen in 5 runs of
 * hundreds, for 0.1 to 2.6 s, and the fullest battles need 60 to 80: so the log says who has the places, at most every ten seconds. */
static void tm_sound_places(void)
{
    static std::chrono::steady_clock::time_point next; static int said;
    const auto t = std::chrono::steady_clock::now();
    if (t < next || said >= 20) return;
    next = t + std::chrono::seconds(10); said++;
    char name[96]; std::map<std::string, int> n; int all = 0;
    for (uint32_t i = 0; i < 128; i++) {
        const uint32_t effect = vm_read32(TM_ADDR_SOUND_PLACES + 0x110u * i + 4u), sound = effect ? vm_read32(effect + 4u) : 0;
        if (effect) { n[sound ? tm_gstr(vm_read32(sound + 4u), name, sizeof name) : "?"]++; all++; }
    }
    std::string line;
    for (int most = 0; !n.empty() && most < 12; most++) {
        auto best = n.begin();
        for (auto k = n.begin(); k != n.end(); ++k) if (k->second > best->second) best = k;
        line += ' ' + best->first + ' ' + std::to_string(best->second) + (most < 11 && n.size() > 1 ? "," : "");
        n.erase(best);
    }
    fprintf(stderr, "[sound] no place for one more sound, %d of 128 are taken:%s\n", all, line.c_str()); fflush(stderr);
}
#endif
/* What every line of the title goes through. It says when it begins to load a world, and that is where one match ends and the
 * next one begins for whoever reports once a match. */
extern "C" void cellAudio_report(const char* next);
#ifdef _WIN32
extern "C" void tm_mixer_report(void);   /* tm_mixer.c */
#else
static void tm_mixer_report(void) {}
#endif
#include "tm_last_match.h"
void tm_pad_feel_frame(ppu_context* ctx);      /* tm_pad_feel.cpp */
static void tm_next_world(const char* next) { cellAudio_report(next); tm_mixer_report(); tm_last_match_world(next); tm_report_world(next); }
static void tm_title_line(ppu_context* ctx)
{
    static int on = -1;
    if (on < 0) on = getenv("TM_GAMELOG") ? 1 : 0;
    const uint32_t format = (uint32_t)ctx->gpr[4];
    if (format == TM_LINE_LOAD_GAME) tm_next_world("match");
    else if (format == TM_LINE_LOAD_UI) tm_next_world("menus");
    else if (format == TM_LINE_LOAD_CINEMA) tm_next_world("film");
#ifdef TM_LINE_NO_SOUND_PLACE
    else if (format == TM_LINE_NO_SOUND_PLACE) tm_sound_places();
#endif
    if (on) tm_game_log(ctx);
}

/* The same three loggers in EBOOT 1.06 (docs/migration106 B1: bodies byte-identical, mapped by 27/31/8
 * agreeing call sites); tools/post_lift.py --title BCUS98106_0106 renames their bodies. */
void func_00356B50(ppu_context* ctx)   /* 1.00 0x0034ACAC */
{
    tm_title_line(ctx);
    ctx->gpr[3] = 0;
}

void func_009953B8_lifted(ppu_context* ctx);

void func_009953B8(ppu_context* ctx)   /* 1.00 0x00980B20 */
{
    tm_title_line(ctx);
    func_009953B8_lifted(ctx);
}

void func_004830FC_lifted(ppu_context* ctx);

void func_004830FC(ppu_context* ctx)   /* 1.00 0x004740EC */
{
    tm_title_line(ctx);
    if ((uint32_t)ctx->gpr[4] == TM_STR_HEALTH_WARNING) { s_first_screen = true; tm_start_end(); }      /* until here the player saw the start picture */
    func_004830FC_lifted(ctx);
}

/* The numbers the servers once sent (TUS), and a mod's balance.csv: tm_balance.cpp. */
/* The TUS print routine, compiled out of the shipped game (log(7, "TUS <type>: %s = %d (%d)", ...)). */
void func_001134E8(ppu_context* ctx)
{
    static int on = -1;
    if (on < 0) on = getenv("TM_TUSLOG") ? 1 : 0;   /* not TM_GAMELOG: 1,292 lines in every run otherwise */
    if (on) tm_game_log(ctx);
    ctx->gpr[3] = 0;
}

/* The game's Havok step, hkpWorld::stepMultithreaded(world, jobQueue, threadPool, dt in f1) (1.00 0x00B2D138, whose
 * wrapper is in the 1.00 Rust crate): dt and cost per step (tm_step_note/tm_step_post above). */
void func_00B408A8_lifted(ppu_context* ctx);
extern "C" void tm_solver_step(int begins);      /* tm_solver.cpp: a step that never ends is ended */
void func_00B408A8(ppu_context* ctx) { tm_step_note(ctx); tm_solver_step(1); func_00B408A8_lifted(ctx); tm_solver_step(0); tm_step_post(ctx); }

/* FIOS memory (2026-12-21, the 1.06 crash: abort() in free() from FIOS's Deallocate, twice in 30 min on Times Square,
 * each right after the same voice-over stream was opened twice). FIOS allocates through 0x00768B44 (size, align,
 * flags -> pointer) and frees through 0x00768A78 (pointer, ...): every pointer it gets is recorded with its guest call
 * chain; a free of a pointer FIOS does not hold prints this free's chain, the previous free's and the allocation's,
 * before the game's free can abort. TM_FIOS_MEMTRACK=1 (off by default: the freed operation records come from the game
 * heap, not this allocator, so the check below on free() itself is the one that holds). */
#include <deque>
struct TmFiosRec { uint32_t size; uint32_t chain[8]; };
static std::mutex s_fm_mx;
static std::unordered_map<uint32_t, TmFiosRec> s_fm_live, s_fm_freed;
static std::deque<uint32_t> s_fm_freed_order;
static void tm_fm_chain(ppu_context* ctx, uint32_t* out)
{
    out[0] = (uint32_t)ctx->lr;
    uint32_t sp = (uint32_t)ctx->gpr[1];
    for (int i = 1; i < 8; i++) {
        sp = sp ? vm_read32(sp + 4) : 0;                 /* back chain (low word of the 64-bit slot) */
        out[i] = (sp && sp > 0x10000u) ? vm_read32(sp + 0x14) : 0;   /* saved LR at +0x10 */
        if (!out[i]) { for (int j = i + 1; j < 8; j++) out[j] = 0; break; }
    }
}
static void tm_fm_print(const char* what, const TmFiosRec& r)
{
    fprintf(stderr, "[fios-mem]   %s (size %u):", what, r.size);
    for (int i = 0; i < 8 && r.chain[i]; i++) fprintf(stderr, " %08X", r.chain[i]);
    fprintf(stderr, "\n");
}
static int tm_fm_on(void) { static int on = -1; if (on < 0) { const char* e = getenv("TM_FIOS_MEMTRACK"); on = e ? atoi(e) : 0; } return on; }
void func_00768B44_lifted(ppu_context* ctx);
void func_00768B44(ppu_context* ctx)   /* FIOS Allocate(size, align, flags) */
{
    if (!tm_fm_on()) { func_00768B44_lifted(ctx); return; }
    TmFiosRec r; r.size = (uint32_t)ctx->gpr[3]; tm_fm_chain(ctx, r.chain);
    func_00768B44_lifted(ctx);
    const uint32_t p = (uint32_t)ctx->gpr[3];
    if (!p) return;
    std::lock_guard<std::mutex> lk(s_fm_mx);
    s_fm_live[p] = r; s_fm_freed.erase(p);
}
/* The game heap's free(), 0x004ECAB0 (1.00 0x004DBD50) -> dlmalloc mspace_free 0x00989704, which aborts on a block it
 * does not own. TM_HEAP_FREECHECK=1 (tools\run_game.ps1 sets it): every free is serialised, the block's header is
 * checked first (dlmalloc: the word at pointer-4, bit 1 = in use) and each free's guest call chain is kept; a free of
 * a block that is not in use prints this chain and the one that freed it before -- the double free, both sides. */
struct TmFreeRec { uint32_t chain[8]; uint32_t tid; uint64_t seq; uint32_t r[4]; };
static std::mutex s_hf_mx;
static std::unordered_map<uint32_t, TmFreeRec> s_hf_last;
static std::deque<std::pair<uint32_t, uint64_t>> s_hf_order; static uint64_t s_hf_seq;
void func_004ECAB0_lifted(ppu_context* ctx);
void func_004ECAB0(ppu_context* ctx)
{
    static int on = -1; if (on < 0) { const char* e = getenv("TM_HEAP_FREECHECK"); on = e ? atoi(e) : 0; }
    const uint32_t p = (uint32_t)ctx->gpr[3];
    if (!on || !p) { func_004ECAB0_lifted(ctx); return; }
    TmFreeRec now; tm_fm_chain(ctx, now.chain); now.tid = (uint32_t)ctx->thread_id; now.seq = 0;
    for (int i = 0; i < 4; i++) now.r[i] = (uint32_t)ctx->gpr[28 + i];   /* the caller's saved registers: FIOS keeps its operation in r31 */
    std::lock_guard<std::mutex> lk(s_hf_mx);
    const uint32_t head = vm_read32(p - 4);
    if (!(head & 2u)) {
        static int said; if (said++ < 8) {
            fprintf(stderr, "[heap-free] free(0x%08X): the block is not in use (header 0x%08X) -- double free? thread %u\n", p, head, now.tid);
            fprintf(stderr, "[heap-free]   this free:"); for (int i = 0; i < 8 && now.chain[i]; i++) fprintf(stderr, " %08X", now.chain[i]);
            fprintf(stderr, "  r28-r31 %08X %08X %08X %08X\n", now.r[0], now.r[1], now.r[2], now.r[3]);
            auto it = s_hf_last.find(p);
            if (it != s_hf_last.end()) { fprintf(stderr, "[heap-free]   freed before by thread %u:", it->second.tid);
                for (int i = 0; i < 8 && it->second.chain[i]; i++) fprintf(stderr, " %08X", it->second.chain[i]);
                fprintf(stderr, "  r28-r31 %08X %08X %08X %08X\n", it->second.r[0], it->second.r[1], it->second.r[2], it->second.r[3]); }
            else fprintf(stderr, "[heap-free]   no earlier free of it recorded (the last 200000 frees are kept)\n");
            fflush(stderr); }
    }
    now.seq = ++s_hf_seq; s_hf_last[p] = now; s_hf_order.push_back({p, now.seq});
    if (s_hf_order.size() > 200000) {   /* forget the oldest record, unless that block was freed again since */
        const auto q = s_hf_order.front(); s_hf_order.pop_front();
        auto it = s_hf_last.find(q.first); if (it != s_hf_last.end() && it->second.seq == q.second) s_hf_last.erase(it); }
    func_004ECAB0_lifted(ctx);
}
void func_00768A78_lifted(ppu_context* ctx);
void func_00768A78(ppu_context* ctx)   /* FIOS Deallocate(pointer, ...) */
{
    const uint32_t p = (uint32_t)ctx->gpr[3];
    if (p && tm_fm_on()) {
        TmFiosRec now; now.size = 0; tm_fm_chain(ctx, now.chain);
        std::lock_guard<std::mutex> lk(s_fm_mx);
        auto it = s_fm_live.find(p);
        if (it != s_fm_live.end()) {
            now.size = it->second.size;
            s_fm_freed[p] = now; s_fm_freed_order.push_back(p);
            if (s_fm_freed_order.size() > 50000) { s_fm_freed.erase(s_fm_freed_order.front()); s_fm_freed_order.pop_front(); }
            s_fm_live.erase(it);
        } else {
            static int said; if (said++ < 8) {
                fprintf(stderr, "[fios-mem] FIOS frees 0x%08X, which it does not hold (live %zu); game thread %llu\n", p, s_fm_live.size(),
                        (unsigned long long)ctx->thread_id);
                tm_fm_print("this free", now);
                auto f = s_fm_freed.find(p);
                if (f != s_fm_freed.end()) tm_fm_print("freed before by", f->second);
                else fprintf(stderr, "[fios-mem]   never allocated through FIOS (or freed more than 50000 frees ago)\n");
                fflush(stderr); }
        }
    }
    func_00768A78_lifted(ctx);
}

/* ---------------------------------------------------------------------------
 * Title metadata from PARAM.SFO.
 *
 * ps3recomp's cellGame defaults to the placeholder id "BLES00000" and exposes
 * cellGame_init_from_paramsfo() for the harness to call -- but nothing calls
 * it, so the title reported itself as "Unknown Title" / BLES00000 and built its
 * game-data and patch-overlay paths under /dev_hdd0/game/BLES00000. Point it at
 * the disc's own PARAM.SFO so the id, title and versions are the real ones.
 * ------------------------------------------------------------------------- */
extern "C" void cellGame_init_from_paramsfo(const char* sfo_path);
extern "C" int cellGame_apply_patch_sfo(const char* sfo_path);
extern "C" const char* cellGame_get_title_id(void);
extern "C" const char* ppu_vfs_root;

extern "C" void tm_init_title_metadata(void)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/PS3_GAME/PARAM.SFO",
             ppu_vfs_root && *ppu_vfs_root ? ppu_vfs_root : ".");
    cellGame_init_from_paramsfo(path);
    /* the installed update, if any (game/disc106: game/BCUS98106/PARAM.SFO, APP_VER 01.06; docs/migration106 4.2) */
    snprintf(path, sizeof path, "%s/game/%s/PARAM.SFO", ppu_vfs_root && *ppu_vfs_root ? ppu_vfs_root : ".", cellGame_get_title_id());
    cellGame_apply_patch_sfo(path);
}

/* ---------------------------------------------------------------------------
 * cellVideoOutGetDeviceInfo (0x1E930EEF) — advertise refresh rates.
 *
 * The runtime fills the four available modes (480p/576p/720p/1080p) but writes
 * the struct with a memset plus three byte fields per mode, which leaves
 * CellVideoOutDisplayMode.refreshRates zero on every one. A title scanning the
 * mode table for one that supports the rate it wants finds none, and this game
 * then settles for `Configure: resId=4` — 480p — before failing its renderer
 * init at 1280x720.
 *
 * Layout (all big-endian in guest memory):
 *   CellVideoOutDeviceInfo  +0x00 portType  +0x01 colorSpace  +0x02 latency u16
 *                           +0x04 availableModeCount  +0x05 state
 *                           +0x06 rgbOutputRange  +0x07 reserved[5]
 *                           +0x0C availableModes[32]
 *   CellVideoOutDisplayMode +0x00 resolutionId +0x01 scanMode +0x02 conversion
 *                           +0x03 aspect  +0x04 reserved[2]  +0x06 refreshRates u16
 * ------------------------------------------------------------------------- */
extern "C" void vm_write8(uint64_t a, uint8_t v);
extern "C" void vm_write16(uint64_t a, uint16_t v);

#define VO_RES_1080   1
#define VO_RES_720    2
#define VO_RES_480    4
#define VO_RES_576    5
#define VO_SCAN_PROGRESSIVE 1
#define VO_ASPECT_16_9      2
/* 59.94Hz | 60Hz — what an NTSC HDMI display reports. The device advertises a
 * capability set; cellVideoOutGetState separately reports the mode in use. */
#define VO_RATES  (0x0001 | 0x0004)

static void cellVideoOutGetDeviceInfo(ppu_context* ctx)
{
    const uint32_t videoOut = (uint32_t)ctx->gpr[3];
    const uint32_t info = (uint32_t)ctx->gpr[5];
    if (!info)     { ctx->gpr[3] = (uint64_t)(int64_t)(int32_t)0x8002B221; return; }
    if (videoOut)  { ctx->gpr[3] = (uint64_t)(int64_t)(int32_t)0x8002B220; return; }

    /* CellVideoOutDeviceInfo: 12 bytes of header, CellVideoOutColorInfo (20
     * bytes), then availableModes[32] at +0x20. The modes used to be written
     * at +0x0C; the title (func at 0x00675C00) reads them at +0x20, found
     * none, and fell back to 480p with overscan borders. */
    const uint32_t VO_MODES_OFF = 0x20;
    for (uint32_t o = 0; o < VO_MODES_OFF + 32 * 8; o += 4) vm_write32(info + o, 0);

    /* TM_VIDEO_MODES overrides the advertised set (comma-separated resolution
     * ids) so the title's mode negotiation can be probed without a rebuild.
     * A real display reports what it supports; this is that knob. */
    uint8_t modes[32] = { VO_RES_480, VO_RES_576, VO_RES_720, VO_RES_1080 };
    uint32_t n = 4;
    if (const char* env = getenv("TM_VIDEO_MODES")) {
        n = 0;
        for (const char* p = env; *p && n < 32; ) {
            modes[n++] = (uint8_t)strtoul(p, (char**)&p, 0);
            while (*p == ',' || *p == ' ') p++;
        }
        if (!n) { modes[0] = VO_RES_720; n = 1; }
    }
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t m = info + VO_MODES_OFF + i * 8;
        vm_write8(m + 0, modes[i]);
        vm_write8(m + 1, VO_SCAN_PROGRESSIVE);
        vm_write8(m + 2, 0);                 /* conversion: none */
        vm_write8(m + 3, VO_ASPECT_16_9);
        vm_write16(m + 6, VO_RATES);
    }

    vm_write8(info + 0x00, 1);   /* portType = HDMI */
    vm_write8(info + 0x01, 0);   /* colorSpace = RGB */
    vm_write16(info + 0x02, 0);  /* latency */
    vm_write8(info + 0x04, (uint8_t)n);
    vm_write8(info + 0x05, 2);   /* state = connected */
    vm_write8(info + 0x06, 1);   /* rgbOutputRange = full */

    fprintf(stderr, "[cellVideoOut] GetDeviceInfo -> %u modes, refreshRates=0x%04X each\n",
            n, VO_RATES);
    ctx->gpr[3] = 0;
}

/* Everything up to the #endif targets BCUS98106 functions by address
 * (tools/post_lift.py renames them to _lifted). */
/* Other titles: what the rest of this file expects from the block above. */
ppu_context* g_tm_main_ctx = nullptr;   /* TEMP: main thread, for TM_MAINSTACK */
extern "C" void tm_brb_counters_tick(void) {}
/* EBOOT 1.06 (docs/migration106 A3, B2): the two load-bearing wrappers of the 1.00 trace block above.
 * updateLoadBar::frame names the main thread (the [upd] line the test drivers wait for); the FIOS worker
 * setup is wrapped only so tools/post_lift.py can add its fall-through edge to 0x007800A0. */
void func_0065E838_lifted(ppu_context* ctx);
void func_0065E838(ppu_context* ctx) { g_tm_main_ctx = ctx; func_0065E838_lifted(ctx); }   /* 1.00 0x0064BA08 */
void func_0077FFEC_lifted(ppu_context* ctx);
void func_0077FFEC(ppu_context* ctx) { func_0077FFEC_lifted(ctx); }                         /* 1.00 0x0076CB00 */
/* SpuPostFX thread context for TM_MAINSTACK; only hand-edited lifted code sets it. */
extern "C" ppu_context* g_tm_postfx_ctx = nullptr;

/* ---------------------------------------------------------------------------
 * cellNetCtlGetState (0x8B3EBA69) — report a state instead of an error.
 *
 * ps3recomp deliberately FAILS this call when offline, because LittleBigPlanet
 * polls it forever waiting for IPObtained and only leaves the loop on ret < 0.
 * Twisted Metal does the opposite: it treats the error as "not ready yet" and
 * retries, so it spun here 704,666 times in a two-minute run and its frame loop
 * never completed a flip.
 *
 * Real hardware returns CELL_OK with state = Disconnected when there is simply
 * no connection; NOT_INITIALIZED is for a missing cellNetCtlInit, which this
 * title does call. Report the truth and let the game go offline.
 * ------------------------------------------------------------------------- */
#define CELL_NET_CTL_STATE_Disconnected 0
#define CELL_NET_CTL_STATE_IPObtained   3

/* Reporting Disconnected truthfully is not enough: the title's network-init
 * loop at 0x00282730 leaves only when the state reads IPObtained. Neither a
 * Disconnected state nor an error return breaks it -- both land in the same
 * retry, which is where the boot sat logging "Initializing network hardware,
 * N unsuccessful attempts" forever, making the legal screens the last thing
 * it ever showed. Report IPObtained so the loop completes and the boot goes
 * on; TM_NET_STATE overrides it for testing the other paths. */
static void cellNetCtlGetState(ppu_context* ctx)
{
    const uint32_t state = (uint32_t)ctx->gpr[3];
    if (!state) { ctx->gpr[3] = (uint64_t)(int64_t)(int32_t)0x80130102; return; }
    static int want = -1;
    if (want < 0) { const char* e = getenv("TM_NET_STATE");
                    want = e ? atoi(e) : CELL_NET_CTL_STATE_IPObtained; }
    vm_write32(state, (uint32_t)want);
    static long long n = 0;
    if (n++ < 3) fprintf(stderr, "[cellNetCtl] GetState() -> OK, state=%d\n", want);
    ctx->gpr[3] = 0;
}

/* ---------------------------------------------------------------------------
 * cellSpurs "2" task API — the same gap as the taskset, one level down.
 *
 * The runtime implements the 7-argument v1 cellSpursCreateTask; this title
 * creates its tasks through cellSpursCreateTask2, which was unregistered and so
 * faked CELL_OK without creating anything. RPCS3 does not implement it either
 * (only a commented prototype), so the argument order comes from the game's own
 * call site at guest 0x00A1C2A0: r3=taskset, r4=&taskId, r5=elf, r6=argument,
 * r7=attribute — the SDK's
 *
 *   cellSpursCreateTask2(taskset, taskId, elf, argument, attribute)
 *
 * CellSpursTaskAttribute2 is 256 bytes: revision +0x00, sizeContext +0x04,
 * eaContext +0x08 (u64), lsPattern +0x10 (4 words), name +0x20. Unpack it onto
 * the v1 call, which takes context/size/lsPattern/argument as separate guest
 * EAs. A null attribute means the SDK defaults, i.e. no context and no pattern.
 * ------------------------------------------------------------------------- */
extern "C" int32_t cellSpursCreateTask(void* taskset, void* taskId, void* elf,
                                       void* context, uint32_t sizeContext,
                                       uint32_t lsPattern_ea, uint32_t argument_ea);

#define TA2_SIZE       256
#define TA2_SIZECTX    0x04
#define TA2_EACTX      0x08
#define TA2_LSPATTERN  0x10

static void cellSpursTaskAttribute2Initialize(ppu_context* ctx)
{
    const uint32_t attr = (uint32_t)ctx->gpr[3];
    const uint32_t revision = (uint32_t)ctx->gpr[4];
    if (!attr) { ctx->gpr[3] = (uint64_t)(int64_t)(int32_t)0x80410901; return; }
    for (uint32_t o = 0; o < TA2_SIZE; o += 4) vm_write32(attr + o, 0);
    vm_write32(attr + 0x00, revision);
    ctx->gpr[3] = 0;
}

static void cellSpursCreateTask2(ppu_context* ctx)
{
    const uint32_t taskset = (uint32_t)ctx->gpr[3], taskId = (uint32_t)ctx->gpr[4];
    const uint32_t elf = (uint32_t)ctx->gpr[5], argument = (uint32_t)ctx->gpr[6];
    const uint32_t attr = (uint32_t)ctx->gpr[7];

    const uint32_t sizeContext = attr ? vm_read32(attr + TA2_SIZECTX) : 0;
    const uint32_t eaContext   = attr ? (uint32_t)vm_read64(attr + TA2_EACTX) : 0;
    const uint32_t lsPattern   = attr ? attr + TA2_LSPATTERN : 0;

    if ((elf & ~0xFu) == TM_SPU_HAVOK_LAUNCHER) g_tm_havok_taskset.store(taskset, std::memory_order_relaxed);   /* Havok's launcher image (docs/migration106 A14) */
    { static int n = 0; if (n++ < 12)
    fprintf(stderr, "[cellSpurs] CreateTask2(taskset=0x%08X, elf=0x%08X, arg=0x%08X, "
                    "attr=0x%08X ctx=0x%08X/%u) -> v1 CreateTask\n",
            taskset, elf, argument, attr, eaContext, sizeContext); }

    const int32_t rc = cellSpursCreateTask((void*)(uintptr_t)taskset,
                                           (void*)(uintptr_t)taskId,
                                           (void*)(uintptr_t)elf,
                                           (void*)(uintptr_t)eaContext,
                                           sizeContext, lsPattern, argument);
    ctx->gpr[3] = (uint64_t)(int64_t)rc;
}

/* Probe: _cellSpursSendSignal (0xE0A6DBE4). The SPU task parks in WAIT_SIGNAL
 * (taskset syscall 2) waiting for this, while a PPU thread blocks in
 * cellSpursEventFlagWait for that task to set the flag. Logging it answers
 * whether the PPU side ever sends the signal at all. Forwards to the runtime. */
extern "C" int32_t _cellSpursSendSignal(void* taskset, uint32_t taskId);


/* Probe: cellGcmGetFlipStatus (0x72A577CE).
 *
 * The renderer's frame wait (func_006755D0) polls this up to 25,000 times with
 * a 40 us sleep between -- a second per frame if the flip never completes --
 * and then gives up and draws anyway: it runs ahead of the renderer and loses
 * its step with it, five seconds of standstill on a slow PC (the console stops
 * there). So once a picture is out for more than 0.1 s every question sleeps a
 * millisecond, and the 25,000 last half a minute, as in Simon SAR's port
 * (gcm.cpp 17-24). TM_FLIP_NAP=0: as before. Counting the polls per completion says
 * whether flips are arriving at 60 Hz or not at all, which is the difference
 * between a slow port and a renderer that never gets a frame out. */
extern "C" uint32_t cellGcmGetFlipStatus(void);

extern "C" void tm_wait_walker_up(void);      /* boot_main.cpp */
extern "C" unsigned long long ps3_ms_now(void);
static unsigned long long s_flip_out;         /* since when the title waits for its picture, ms; 0: it does not */
static void probe_cellGcmGetFlipStatus(ppu_context* ctx)
{
    static bool up; if (!up) { tm_wait_walker_up(); up = true; }      /* before the title's first flip; no other thread of its own exists yet */
    const uint32_t st = cellGcmGetFlipStatus();
    ctx->gpr[3] = (uint64_t)st;
    static const bool nap = [] { const char* e = getenv("TM_FLIP_NAP"); return !e || atoi(e) != 0; }();
    if (nap && st == 0) s_flip_out = 0;
    else if (nap) {
        static unsigned long long last; static bool said; static int n_said;
        const unsigned long long now = ps3_ms_now();
        if (!s_flip_out || now - last > 1000) { s_flip_out = now; said = false; }      /* a new picture, or the title gave the old one up */
        last = now;
        const unsigned long long out = now - s_flip_out;
        if (out > 1000 && !said) { said = true; if (n_said++ < 16) fprintf(stderr, "[flip] a picture takes longer than a second: the game waits for it\n"); }
        if (out > 100 && out < 30000) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    static long long polls = 0, waits = 0, done = 0, worst = 0, run = 0;
    polls++;
    if (st == 0) { done++; if (run > worst) worst = run; run = 0; }
    else         { waits++; run++; }
    if ((polls % 20000) == 0)
        fprintf(stderr, "[flip] %lld polls: %lld DONE, %lld WAITING, "
                        "longest wait run %lld\n", polls, done, waits, worst);
}

static void probe_cellSpursSendSignal(ppu_context* ctx)
{
    const uint32_t ts = (uint32_t)ctx->gpr[3], tid = (uint32_t)ctx->gpr[4];
    fprintf(stderr, "[cellSpurs] SendSignal(taskset=0x%08X, task=%u)\n", ts, tid);
    ctx->gpr[3] = (uint64_t)(int64_t)_cellSpursSendSignal((void*)(uintptr_t)ts, tid);
}

/* ---------------------------------------------------------------------------
 * TM_FBDUMP=<seconds> — write the guest display buffer to a BMP.
 *
 * This title does not present by drawing into the backbuffer. It renders its
 * scene into a 1280x704 surface and then composites with the RSX 2D engine:
 *
 *   [NV3089] 676x448 src=0xC1190000 -> dst=0xC0010000 at 22,16
 *
 * dst 0xC0010000 is local-memory offset 0x10000 — display buffer 0, the one
 * cellGcmSetDisplayBuffer registered — so the finished, letterboxed frame is
 * assembled in GUEST MEMORY. The D3D12 backend presents its own backbuffer and
 * never reads that, which is why the window stays dark however well the draws
 * translate. Dumping it is the direct way to see what the title actually
 * produced.
 * ------------------------------------------------------------------------- */
extern "C" uint8_t* vm_base;

static void tm_write_bmp(const char* path, const uint8_t* argb, uint32_t w, uint32_t h,
                         uint32_t pitch)
{
    const uint32_t rowsz = ((w * 3 + 3) / 4) * 4;
    const uint32_t dataz = rowsz * h;
    uint8_t hdr[54] = {0};
    hdr[0] = 'B'; hdr[1] = 'M';
    *(uint32_t*)(hdr + 2) = 54 + dataz;
    *(uint32_t*)(hdr + 10) = 54;
    *(uint32_t*)(hdr + 14) = 40;
    *(int32_t*)(hdr + 18) = (int32_t)w;
    *(int32_t*)(hdr + 22) = (int32_t)h;         /* positive: bottom-up */
    *(uint16_t*)(hdr + 26) = 1;
    *(uint16_t*)(hdr + 28) = 24;
    *(uint32_t*)(hdr + 34) = dataz;

    FILE* f = fopen(path, "wb");
    if (!f) return;
    fwrite(hdr, 1, sizeof hdr, f);
    uint8_t* row = (uint8_t*)calloc(1, rowsz);
    for (int y = (int)h - 1; y >= 0; y--) {
        const uint8_t* src = argb + (size_t)y * pitch;
        for (uint32_t x = 0; x < w; x++) {
            /* Guest stores big-endian A8R8G8B8: bytes are A,R,G,B. */
            row[x * 3 + 0] = src[x * 4 + 3];   /* B */
            row[x * 3 + 1] = src[x * 4 + 2];   /* G */
            row[x * 3 + 2] = src[x * 4 + 1];   /* R */
        }
        fwrite(row, 1, rowsz, f);
    }
    free(row);
    fclose(f);
}

extern "C" void tm_fbdump_tick(void)
{
    static int secs = -1;
    if (secs < 0) { const char* e = getenv("TM_FBDUMP"); secs = e ? atoi(e) : 0; }
    if (!secs || !vm_base) return;

    static unsigned long long t0 = 0, next = 0;
    const unsigned long long now = (unsigned long long)time(NULL);
    if (!t0) { t0 = now; next = now + (unsigned)secs; return; }
    if (now < next) return;
    next = now + (unsigned)secs;

    /* Local memory base 0xC0000000; display buffer 0 at offset 0x10000,
     * 720x480 with the 5120-byte pitch cellGcmSetDisplayBuffer reported. */
    /* TM_TEXDUMP=<offset>[,w,h] aims the dump at any local-memory surface
     * -- the bound texture, say -- instead of the display buffer. */
    uint32_t off = 0x00010000u, w = 720, h = 480, pitch = 5120;
    if (const char* t = getenv("TM_TEXDUMP")) {
        off = (uint32_t)strtoul(t, 0, 0);
        if (const char* c = strchr(t, ',')) {
            w = (uint32_t)strtoul(c + 1, 0, 0);
            const char* c2 = strchr(c + 1, ',');
            h = c2 ? (uint32_t)strtoul(c2 + 1, 0, 0) : w;
            pitch = w * 4;
        }
    }

    static int n = 0;
    char path[64];
    snprintf(path, sizeof path, "fb_%03d.bmp", n++);
    tm_write_bmp(path, vm_base + 0xC0000000u + off, w, h, pitch);
    fprintf(stderr, "[fbdump] wrote %s from local memory 0x%08X %ux%u\n",
            path, off, w, h);
}

/* TM_EF_KICK=<secs> — diagnostic: set SPURS event flag bit 0 after N seconds.
 *
 * A PPU thread blocks in cellSpursEventFlagWait on flag 0x400EDA00 pattern
 * 0x0001 while the Edge Zlib task idles in WAIT_SIGNAL. If that wait is the
 * decompressor announcing readiness, satisfying it should let the loader go on
 * and submit its first job — which is the question this answers. It is a probe,
 * not a fix: nothing here decompresses anything. */
extern "C" int32_t cellSpursEventFlagSet(void* eventFlag, uint16_t bits);

/* TM_LOADDONE=<secs> -- probe: set the load-complete byte at 0x0190FC89.
 *
 * The boot sequence sits in updateLoadBar (func_0064C23C) until that byte goes
 * non-zero, and while it does, the only thing rendering is the load bar -- so
 * the front end can run its legal-screen state machine (it does, all the way to
 * UiLegal_4) without a single vertex reaching the backend. Its two writers,
 * func_0064C410 and func_0010E57C, are never reached. Setting it by hand says
 * whether that byte is really the gate or just a symptom. A probe, not a fix.
 */
/* TM_FIFOWATCH=1 -- print the RSX control register once a second.
 *
 * put/get/ref is the whole question when nothing draws: if `put` is not moving,
 * the title is not submitting commands and the backend is blameless; if `put`
 * runs ahead of `get`, the drain is behind. The register lives at a fixed guest
 * EA (ps3recomp's VM_HLE_INJECT_BASE + 0x2000) so the recompiled code can reach
 * it through vm_base, which means we can read it the same way. */
#define GCM_CONTROL_EA 0x20002000u

/* TM_MEMDUMP=<hex guest address>[,<count>] prints that many bytes once a
 * second. The menu draws sample textures at main-memory addresses such as
 * 0x0AB55580; if those bytes are zero the geometry is fine and the artwork
 * simply never arrived, which is a different bug from the renderer dropping
 * the draws. */
/* TM_BRB_ACK=1: brb_StartSession (func_009D16B8) creates the primary output
 * object obj = [[[TOC-0x60F8]-0x7FFC]], then polls up to 10 s for the driver
 * thread to acknowledge it: [[obj+0x14]+0x24] catching up to [[obj+0x10]+0x10].
 * The driver (brbDriver, woken by its sys_timer on queue 2) never does, so
 * StartSession reports FATAL, s_pPrimaryOutput stays NULL, and every later BRB
 * call -- including registering a loaded sound bank -- loops in its error path.
 * That is what froze the match load after "Loaded global".
 * ponytail: stands in for the driver's ack; find why the driver never gives it. */
static void tm_brb_ack_tick(void)
{
    static int on = -1;
    if (on < 0) on = getenv("TM_BRB_ACK") ? 1 : 0;
    if (!on || !vm_base) return;
    const uint32_t r30 = vm_read32(0x00F21930u - 0x60F8u);
    if (!r30) return;
    const uint32_t r27 = vm_read32(r30 - 0x7FFCu);
    const uint32_t obj = r27 ? vm_read32(r27) : 0;
    if (!obj) return;
    const uint32_t req = vm_read32(obj + 0x10), ack = vm_read32(obj + 0x14);
    if (!req || !ack) return;
    const uint32_t want = vm_read32(req + 0x10);
    if (vm_read32(ack + 0x24) == want) return;
    vm_write32(ack + 0x24, want);
    static int n = 0;
    if (n++ < 4) { fprintf(stderr, "[brb-ack] obj=0x%08X ack+0x24 <- 0x%08X\n", obj, want); fflush(stderr); }
}

/* TEMP TM_HEAPWALK=1: every 10 s, walk the title's 15 MB dlmalloc heap at
 * 0x40000000 and print the biggest in-use (size, first payload word) groups.
 * The first payload word is a vtable for most objects, which names the owner. */
#include <map>
static void tm_heapwalk_tick(void)
{
    static int on = -1; if (on < 0) on = getenv("TM_HEAPWALK") ? 1 : 0;
    static int tk = 0;
    if (!on || !vm_base || (tk++ % 600) != 599) return;
    const uint32_t base = 0x40000000u, end = base + 0xF00000u;
    for (uint32_t start = base; start < base + 0x400; start += 8) {
        std::map<uint32_t, std::pair<uint32_t, uint32_t>> g;   /* size -> (count, bytes) */
        std::map<uint32_t, uint32_t> last;                      /* size -> last chunk */
        uint32_t a = start, n = 0, used = 0;
        while (a + 8 <= end) {
            const uint32_t sz = vm_read32(a + 4) & ~7u;
            if (sz < 16 || a + sz > end) break;
            const uint32_t nx = a + sz;
            const int inuse = nx + 8 <= end ? (vm_read32(nx + 4) & 1) : 0;
            if (inuse) { g[sz].first++; g[sz].second += sz; used += sz; last[sz] = a; }
            a = nx; n++;
        }
        if (n < 20) continue;
        fprintf(stderr, "[heapwalk] start=0x%08X chunks=%u used=%u stop=0x%08X\n", start, n, used, a);
        std::multimap<uint32_t, uint32_t> top;
        for (auto& e : g) top.emplace(e.second.second, e.first);
        int i = 0;
        for (auto it = top.rbegin(); it != top.rend() && i < 8; ++it, ++i) {
            const uint32_t c = last[it->second];
            fprintf(stderr, "[heapwalk]   size=%7u count=%4u bytes=%8u last@%08X:",
                    it->second, g[it->second].first, it->first, c + 8);
            for (uint32_t o = 8; o < 8 + 0x40; o += 4) fprintf(stderr, " %08X", vm_read32(c + o));
            fprintf(stderr, "\n");
        }
        fflush(stderr);
        return;
    }
    fprintf(stderr, "[heapwalk] no consistent chunk chain found; head:");
    for (uint32_t i = 0; i < 0x200; i += 4) {
        if (!(i & 31)) fprintf(stderr, "\n[heapwalk] %08X:", base + i);
        fprintf(stderr, " %08X", vm_read32(base + i));
    }
    fprintf(stderr, "\n");
}
extern "C" void tm_pool_tick(void);
extern "C" void tm_memdump_tick(void)
{
    tm_heapwalk_tick();
    tm_pool_tick();
    tm_brb_ack_tick();
    tm_brb_counters_tick();
    /* TEMP: BRB driver state, once a second */
    { static int on = -1; if (on < 0) on = getenv("TM_BRBDRV") ? 1 : 0;
      static int tk = 0;
      if (on && vm_base && TM_ADDR_BRBDRV && (tk++ % 60) == 0) {
          const uint32_t d = TM_ADDR_BRBDRV;
          const uint32_t p70 = vm_read32(d + 0x70);
          fprintf(stderr, "[brbdrv] +58=%08X +68=%08X +6C=%08X +70=%08X *70=%08X%08X +78=%08X +80=%08X +04=%08X +0C=%08X\n",
                  vm_read32(d + 0x58), vm_read32(d + 0x68), vm_read32(d + 0x6C), p70,
                  p70 ? vm_read32(p70) : 0, p70 ? vm_read32(p70 + 4) : 0,
                  vm_read32(d + 0x78), vm_read32(d + 0x80), vm_read32(d + 0x04), vm_read32(d + 0x0C));
          fflush(stderr); } }
    static int on = -1;
    static uint32_t addr = 0, count = 32;
    if (on < 0) {
        const char* e = getenv("TM_MEMDUMP");
        on = e ? 1 : 0;
        if (e) { addr = (uint32_t)strtoul(e, nullptr, 16);
                 const char* c = strchr(e, 44);
                 if (c) count = (uint32_t)strtoul(c + 1, nullptr, 0); }
    }
    if (!on || !addr) return;
    static int tick = 0;
    if ((tick++ % 60) != 0) return;
    uint32_t nz = 0;
    fprintf(stderr, "[memdump] 0x%08X:", addr);
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t w = vm_read32((addr + i) & ~3u);
        const uint32_t b = (w >> ((3 - ((addr + i) & 3)) * 8)) & 0xFF;
        if (b) nz++;
        if (i < 32) fprintf(stderr, " %02X", (unsigned)b);
    }
    fprintf(stderr, "   (%u/%u non-zero)\n", nz, count);
    fflush(stderr);
}

extern "C" void tm_fifowatch_tick(void)
{
    static int on = -1;
    if (on < 0) on = getenv("TM_FIFOWATCH") ? 1 : 0;
    if (!on || !vm_base) return;
    static unsigned long long next = 0;
    const unsigned long long now = (unsigned long long)time(NULL);
    if (now < next) return;
    next = now + 1;
    const uint32_t put = vm_read32(GCM_CONTROL_EA + 0);
    const uint32_t get = vm_read32(GCM_CONTROL_EA + 4);
    const uint32_t ref = vm_read32(GCM_CONTROL_EA + 8);
    fprintf(stderr, "[fifo] put=0x%08X get=0x%08X ref=0x%08X", put, get, ref);

    /* When get stops moving while put runs ahead, the drain has stalled on a
     * command it will not step over. Print it: this title maps every IO offset
     * at a constant +0x11000000 (cellGcmInit ioAddr, and both MapEaIoAddress
     * calls agree), so the word at `get` is directly readable. */
    static uint32_t last_get = 0xFFFFFFFFu;
    if (get == last_get && get != put) {
        const uint32_t ea = get + 0x11000000u;
        fprintf(stderr, "  STALLED, words at get:");
        for (int i = 0; i < 6; i++) fprintf(stderr, " %08X", vm_read32(ea + i * 4));
    }
    last_get = get;
    /* TEMP: how much of the last 16 KB the title wrote before put is zero. */
    { uint32_t zeros = 0; const uint32_t pe = put + 0x11000000u;
      for (uint32_t i = 1; i <= 4096; i++) if (!vm_read32(pe - 4 * i)) zeros++;
      fprintf(stderr, "  zeros-before-put=%u/4096 tail:", zeros);
      for (int i = 8; i >= 1; i--) fprintf(stderr, " %08X", vm_read32(pe - 4 * i)); }
    /* The title syncs on RSX labels (cellGcmGetLabelAddress). ps3recomp puts
     * them at a fixed guest base, 16 bytes apart, so the ones the FIFO's
     * SEMAPHORE_RELEASE writes are readable here. If these never move, the
     * title's wait can never succeed however the FIFO behaves. */
    fprintf(stderr, "  labels:");
    for (int i = 0; i < 4; i++) fprintf(stderr, " %u", vm_read32(0x20000000u + i * 0x10u));
    fprintf(stderr, " [64]=%u", vm_read32(0x20000000u + 64 * 0x10u));
    fprintf(stderr, "\n");
    fflush(stderr);
}

extern "C" void tm_loaddone_tick(void)
{
    static int secs = -1;
    if (secs < 0) { const char* e = getenv("TM_LOADDONE"); secs = e ? atoi(e) : 0; }
    if (!secs || !vm_base) return;
    static unsigned long long t0 = 0;
    const unsigned long long now = (unsigned long long)time(NULL);
    if (!t0) { t0 = now; return; }
    if (now - t0 < (unsigned)secs) return;
    static int done = 0;
    /* Keep writing it. The cinema load path re-clears this byte, so a
     * one-shot poke released the spin once and it stalled again. */
    const int first = !done;
    done = 1;
    vm_write8(TM_ADDR_LOADDONE_BYTE, 1);
    if (first) fprintf(stderr, "[probe] set load-complete byte 0x%08X = 1 after %d s\n", TM_ADDR_LOADDONE_BYTE, secs);
    fflush(stderr);
}

extern "C" void tm_ef_kick_tick(void)
{
    static int secs = -1;
    if (secs < 0) { const char* e = getenv("TM_EF_KICK"); secs = e ? atoi(e) : 0; }
    if (!secs) return;
    static unsigned long long t0 = 0;
    const unsigned long long now = (unsigned long long)time(NULL);
    if (!t0) { t0 = now; return; }
    if (now - t0 < (unsigned)secs) return;
    static int done = 0;
    if (done) return;
    done = 1;
    const uint32_t flag = TM_ADDR_EF_KICK;   /* 0: not known for this EBOOT */
    if (!flag) return;
    /* A PPU-side Set on an SPU2PPU flag is recorded as "owed bits" for the SPU
     * to collect rather than applied, so events stays 0 and the waiter keeps
     * blocking. The waiter polls the guest events word directly, so write it. */
    vm_write16(flag + 0x00 /* EF_EVENTS */, 0x0001);
    fprintf(stderr, "[TM_EF_KICK] wrote events=0x0001 to flag 0x%08X\n", flag);
}

/* Probe: cellSpursEventFlagWait (0x373523D4). Logs the guest return address so
 * the waiting function can be identified, then forwards to the runtime. */
extern "C" int32_t cellSpursEventFlagWait(void* eventFlag, void* bits, uint32_t mode);

static void probe_EventFlagWait(ppu_context* ctx)
{
    const uint32_t ea = (uint32_t)ctx->gpr[3], b = (uint32_t)ctx->gpr[4];
    const uint32_t mode = (uint32_t)ctx->gpr[5];
    static int n = 0;
    if (n++ < 6)
        fprintf(stderr, "[probe] EventFlagWait(flag=0x%08X, bits=0x%08X, mode=%u) from guest 0x%08X\n",
                ea, b, mode, (uint32_t)ctx->lr - 4);
    ctx->gpr[3] = (uint64_t)(int64_t)cellSpursEventFlagWait(
        (void*)(uintptr_t)ea, (void*)(uintptr_t)b, mode);
}

/* ---------------------------------------------------------------------------
 * One JobQueue of BCUS98106 is not served by the tm_jq_* hooks: SPURS' own job
 * policy module (pm_B3523C4B17650EF8, image 41) runs it on the spurs_pm_worker
 * threads. Its jobs are whole SPU ELFs: the module GETs the load segment (for
 * the one at file 0x00E5DB80, EA 0x00E6DC00 and 0x22800 bytes) to LS 0x4000
 * and branches into it. Those ELFs are lifted, at their link address 0x4000,
 * but nothing said the bytes the module had just loaded were one of those
 * images, so every branch into them missed the lifted lookup and the job ran
 * in the interpreter: 16 million steps a second, 40% of all the CPU the
 * port used in the menus and in a match (SPU_INTERP_STATS).
 * TM_BIGJOB_LIFT=0 leaves it interpreted.
 * ------------------------------------------------------------------------- */
extern "C" void spu_overlay_register_region(uint32_t content_ea, uint32_t span, int image_id);
extern "C" void spu_overlay_set_code_span(int image_id, uint32_t code_span);
static const int s_tm_bigjob_lift = [] {
    const char* e = getenv("TM_BIGJOB_LIFT");
    if (e && atoi(e) == 0) return 0;
    /* The five SPU ELFs linked at 0x4000 (entry 0x4080), images 7-11 of
     * src/gen/spu_workloads.c: load-segment EA, its memory size, image. */
    /* `file` is the segment's file size: past it the span is the ELF's bss,
     * which the job fills with its own GETs (spu_overlay_set_code_span). */
    static const struct { uint32_t ea, span, file; int image; } jobs[] = {
        { 0x00E58F00u + TM_SPU_SHIFT, 0x15780u, 0x143B0u, 7 },    /* spu_0006_at_00E48E80 */
        { 0x00E6DC00u + TM_SPU_SHIFT, 0x22800u, 0x21050u, 8 },    /* spu_0007_at_00E5DB80 */
        { 0x00E8F580u + TM_SPU_SHIFT, 0x1E300u, 0x1CC40u, 9 },    /* spu_0008_at_00E7F500 */
        { 0x00EACB00u + TM_SPU_SHIFT, 0x1AB00u, 0x19AD0u, 10 },   /* spu_0009_at_00E9CA80 */
        { 0x00EC7180u + TM_SPU_SHIFT, 0x07C00u, 0x06EB0u, 11 },   /* spu_0010_at_00EB7100 */
    };
    for (const auto& j : jobs) {
        spu_overlay_register_region(j.ea, j.span, j.image);
        spu_overlay_set_code_span(j.image, j.file);
    }
    return 1;
}();

#define TM_GCM_FLUSH        func_0079066C   /* 1.06, docs/migration106 A5 (V) */
#define TM_GCM_FLUSH_LIFTED func_0079066C_lifted
#define TM_GCM_FRAME_END_LR 0x0068852Cu     /* in 0x00688350 (V) */
/* ---------------------------------------------------------------------------
 * The title's command-buffer flush, guest 0x0077DEC0 (BCES01010) / 0x0077D180
 * (BCUS98106, the same function 0xD40 lower): a sync, then
 * put = offset of ctx->current. Nothing else in its frame loop waits for the
 * RSX to take that put, because an idle RSX parked at the old put follows it
 * within microseconds.
 *
 * The title runs two ring segments. Each ends, at put, with a JUMP to the other
 * one; the flush that moves put into the other segment is what releases it, and
 * right after it the title starts writing the next frame over the segment it
 * just left. Our walker drains every millisecond or so, and a small boot frame
 * is written in less: about one run in three it covered the JUMP before the
 * walker took it, the walker read vertex-program words as commands and ended up
 * in unmapped IO at 0x0FD00000 (captures/tl-1, 2026-10-16).
 *
 * So, when the flush moves put while the walker is parked at the old one, wait
 * for the walker to leave it, as the RSX would have. The walker's thread also
 * builds Vulkan pipelines, so it can take tens of milliseconds to get there
 * when a frame brings new shaders: 5 ms left the boot desync at 5 runs in 12,
 * 100 ms took it to 0 in 12 with no change in frame rate. Bounded by
 * TM_FLUSH_SYNC_MS (default 10000, was 1000; 0 turns it off), because with
 * GCM_SEMA_ACQUIRE=1 the walker can be waiting on a label this very thread
 * writes later. A walker that is busy elsewhere is not waited for.
 *
 * BCUS98106 on Windows loses the same race: the drain there woke from a
 * Sleep(1). The frame it skips to put is the first one that carries the
 * NV4097_NOTIFY the SpuPostFX thread starts its pass on, and that thread
 * counts its passes itself (a ring of four parameter blocks): one lost notify
 * and every later frame is composed from another frame's block, and label
 * 0x420 never again holds the value the RSX acquires.
 * ------------------------------------------------------------------------- */
extern "C" void* cellGcm_fifo_kick_event(void);
extern "C" int SetEvent(void* h);
extern "C" int tm_flush_kick_on(void);
/* The second way to lose the segment: a walker that is BUSY in it. A frame ends
 * with its flush leaving put on a JUMP to the start of the other segment, and
 * the next thing the title writes is the frame after next, over that other
 * segment. On the console the RSX has long left it. Here a frame can take the
 * walker hundreds of milliseconds (a new shader, the 0x420 acquire), the title
 * gets two frames ahead, and the walker goes on reading a segment that now
 * holds a later frame: no bad word, no resync, just the rest of frame N+2 in
 * the place of frame N's -- its NOTIFY and acquire with it, which leaves the
 * SpuPostFX thread two passes off for good (seen as the NOTIFY of frame 0x18
 * followed by the acquire of frame 0x1A).
 *
 * So the end-of-frame flush waits until the walker is out of the segment the
 * title writes next. TM_FLUSH_FRAME_MS bounds it (default 120000; 0 = off). It was 10000: a
 * picture that took longer (12-30, pictures being written to the disk) let the title write over commands nobody had read, the walker
 * lost its place, the geometry jobs' output rings were never given back and the match stood still for good. */
extern "C" uint32_t cellGcm_fifo_walker_offset(void);   /* get, or the return offset inside a CALL */
extern "C" void cellGcm_walk_note(uint32_t kind, uint32_t a, uint32_t b);
static bool tm_flush_in_seg(uint32_t io, uint32_t seg) { return io >= seg && io - seg < 0x00600000u; }
/* A wait for the walker as a PS3_FTRACE span (tools\spike_census.py files it as the game thread waiting for the RSX walker,
 * not as its own work): a = 0 it leaves the old put, 2 it leaves the segment written next (a frame's end). */
struct TmRsxWait {
    const uint64_t t0; const uint32_t tid, a;
    TmRsxWait(ppu_context* ctx, uint32_t a_) : t0(ps3_ft_now_if_on()), tid((uint32_t)ctx->thread_id), a(a_) {}
    ~TmRsxWait() { if (t0) ps3_ft_span_ext(18 /* PS3_FT_WAIT_RSX */, tid, a, 0, t0, ps3_ft_now_if_on()); }
};
static void tm_flush_frame_wait(ppu_context* ctx, uint32_t lr)
{
    static int ms = -1;
    if (ms < 0) { const char* e = getenv("TM_FLUSH_FRAME_MS"); ms = e ? atoi(e) : 120000; }
    if (ms <= 0) return;
    const uint32_t put = vm_read32(GCM_CONTROL_EA + 0);
    if (put < 0x0F100000u || put >= 0x0FD00000u) return;
#ifdef TM_GCM_FRAME_END_LR
    /* BCUS98106: a frame is flushed three times (0x0066114C, 0x006611E0, then
     * 0x006757AC from the end of the frame; 1.06: 0x0068852C), and only its small boot frames
     * leave the JUMP at put. The call site says which flush this is. */
    if (lr != TM_GCM_FRAME_END_LR) return;
    const uint32_t next = put >= 0x0F700000u ? 0x0F100000u : 0x0F700000u;   /* segment written next */
#else
    (void)lr;
    const uint32_t w = vm_read32(put + 0x40000000u);            /* io 0x0F100000 is ea 0x4F100000 */
    if ((w & 0xE0000003u) != 0x20000000u) return;               /* not the end of a frame */
    const uint32_t tgt = w & 0x1FFFFFFCu;
    const uint32_t next = tgt >= 0x0F700000u ? 0x0F700000u : 0x0F100000u;   /* segment written next */
    if (tgt < 0x0F100000u || tgt >= 0x0FD00000u || tm_flush_in_seg(put, next)) return;
#endif
    if (!tm_flush_in_seg(cellGcm_fifo_walker_offset(), next)) return;
    const TmRsxWait ft_span(ctx, 2);
    static unsigned long long n_wait, n_late, total_us;
    const auto t0 = std::chrono::steady_clock::now(); auto last = t0; std::chrono::steady_clock::duration ran{};
    bool late = false;
    while (tm_flush_in_seg(cellGcm_fifo_walker_offset(), next)) {
        const auto now = std::chrono::steady_clock::now(); const auto el = now - t0;
        /* The bound counts what this thread was awake for: a PC that slept in the middle of a match has not kept anybody waiting. */
        ran += std::min<std::chrono::steady_clock::duration>(now - last, std::chrono::milliseconds(100)); last = now;
        if (ran >= std::chrono::milliseconds(ms)) { late = true; break; }
        /* The walker is usually a fraction of a millisecond from leaving. sleep_for(100 us) is
         * a 1-2 ms sleep on Windows (measured here: 1.9 ms a wait, every frame the walker was
         * behind), so the first 3 ms are spent yielding instead. */
        if (el < std::chrono::milliseconds(3)) ps3_host_yield();
        else std::this_thread::sleep_for(std::chrono::microseconds(100));
    }
    n_wait++;
    total_us += (unsigned long long)std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - t0).count();
    if (late && n_late++ < 8)
        fprintf(stderr, "[tm-flush] frame end at put 0x%08X: walker still in segment 0x%08X (get 0x%08X) after %d ms\n",
                put, next, cellGcm_fifo_walker_offset(), ms);
    if (n_wait == 1 || (n_wait & 255) == 0)
        fprintf(stderr, "[tm-flush] %llu frame ends waited for the walker to leave the next segment, %.1f ms each, %llu gave up\n",
                n_wait, (double)total_us / 1000.0 / (double)n_wait, n_late);
}

void TM_GCM_FLUSH_LIFTED(ppu_context* ctx);
static void tm_gcm_flush_sync(ppu_context* ctx);
extern "C" void tm_standoff(int site, double ms, int over);   /* boot_main.cpp */
void TM_GCM_FLUSH(ppu_context* ctx)
{
    /* Read before the lifted flush runs: converted code need not put lr back. Read after it, the frame end was not
     * recognised and the wait never ran: the title overwrote the segment the walker was in, and lost flips stopped it for a
     * second each (30 times in a walk through the menus, 2026-12-22). */
    const uint32_t lr = (uint32_t)ctx->lr;
    cellGcm_walk_note('u', lr, cellGcm_fifo_walker_offset());   /* the FIFO's flight recorder: a flush, put before it */
    tm_gcm_flush_sync(ctx);
    cellGcm_walk_note('U', lr, cellGcm_fifo_walker_offset());   /* put after it */
    tm_flush_frame_wait(ctx, lr);
    if (lr == TM_GCM_FRAME_END_LR) cellGcm_walk_note('W', lr, cellGcm_fifo_walker_offset());   /* the frame-end wait is over */
}
static void tm_gcm_flush_sync(ppu_context* ctx)
{
    const uint32_t old_put = vm_read32(GCM_CONTROL_EA + 0);
    TM_GCM_FLUSH_LIFTED(ctx);
    /* Wake the walker the moment put moves (boot_main.cpp, TM_FLUSH_KICK). */
    if (tm_flush_kick_on() && vm_read32(GCM_CONTROL_EA + 0) != old_put)
        SetEvent(cellGcm_fifo_kick_event());
    static int ms = -1;
    /* 1000 ms: a walker held up for more than 100 ms (a busy PC, a long hitch) used to lose this
     * race for good -- the title wrote over the segment, the walker read the wrong frame's
     * commands ("FIFO resync (circling)") and the post-FX thread stayed out of step. The label
     * the walker may be waiting on (0x420) is written by the post-FX thread, not by this one,
     * so this wait cannot deadlock with it. 10 s since 2026-12-23, as at a frame's end: a slow PC has pictures of
     * more than a second. */
    if (ms < 0) { const char* e = getenv("TM_FLUSH_SYNC_MS"); ms = e ? atoi(e) : 10000; }
    if (ms <= 0) return;
    if (vm_read32(GCM_CONTROL_EA + 0) == old_put) return;      /* put did not move */
    if (vm_read32(GCM_CONTROL_EA + 4) != old_put) return;      /* walker not parked there */
    const auto t0 = std::chrono::steady_clock::now();
    const TmRsxWait ft_span(ctx, 0);
    static unsigned long long n_wait, n_late;
    n_wait++;
    /* TM_FLUSH_LIVE (2026-12-20; unset/1 on, 0 off, ab = TM_AB halves): "left the old put" read from
     * the walker's live fetch offset (cellGcm_fifo_walker_offset) instead of the published get. The
     * walker publishes get only at a JUMP and at the end of a pass, so waiting on get held the game
     * thread until the render thread had drained the WHOLE flushed chunk -- ~3 flushes a frame, the
     * two threads in lockstep (runs\hv_blink_2: "game thread waits for the RSX walker" 96 ms of the
     * slowest 1% of frames, 14% of the 8-12 ms frames). The fetch offset moves on the first command
     * after old put, which is all the race above needs. */
    static int live = -1;
    if (live < 0) { const char* e = getenv("TM_FLUSH_LIVE"); live = !e || !*e ? 1 : e[0] == 'a' ? 2 : atoi(e) ? 1 : 0; }
    const bool use_live = live == 2 ? tm_ab_phase() != 0 : live == 1;
    struct Standoff { double ms = 0; void tick(double m) { ms = m; if (m > 3.0) tm_standoff(1, m, 0); } ~Standoff() { if (ms > 3.0) tm_standoff(1, ms, 1); } } so;
    for (;;) {
        so.tick(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
        if (vm_read32(GCM_CONTROL_EA + 4) != old_put) break;
        if (use_live && cellGcm_fifo_walker_offset() != old_put) break;
        if (std::chrono::steady_clock::now() - t0 >= std::chrono::milliseconds(ms)) {
            if (n_late++ < 4) fprintf(stderr, "[tm-flush] walker still at old put 0x%08X after %d ms\n", old_put, ms);
            break;
        }
        if (so.ms > 100.0) std::this_thread::sleep_for(std::chrono::milliseconds(1)); else ps3_host_yield();
    }
    if (n_wait == 1 || (n_wait & 4095) == 0)
        fprintf(stderr, "[tm-flush] %llu flushes waited for the walker to leave the old put, %llu gave up (%d ms)\n",
                n_wait, n_late, ms);
}

/* The Edge decompressor's completion wait, per title: BCUS98106 0x0099790C;
 * BCES01010 0x0099864C, the only caller of cellSpursEventFlagWait in that
 * binary, at the same +0xD40 shift as the logger next to it. */
#define TM_EDGE_WAIT        func_009AAC5C   /* 1.06, docs/migration106 A4 (V); request layout unchanged */
#define TM_EDGE_WAIT_LIFTED func_009AAC5C_lifted
#define TM_EDGE_ISDONE        func_009AAC48
#define TM_EDGE_ISDONE_LIFTED func_009AAC48_lifted
#ifdef TM_EDGE_WAIT
/* ---------------------------------------------------------------------------
 * The Edge decompressor's completion wait, guest 0x0099790C (BCUS98106).
 *
 * Decoded from the lifted code: wait(this, request, ...) computes its event-flag
 * bit as `1 << ((request - (this + 0x2C04)) / sizeof(request))`, then loops
 * cellSpursEventFlagWait while `*(u32*)(request + 0x28)` is non-zero. So
 * `request` is a submitted decompression request and `+0x28` is its busy flag,
 * which the SPU task clears on completion.
 *
 * That means work IS queued and the wait is legitimate — the SPU side simply
 * never runs it. Dumping the request is the way to learn its layout, which is
 * what an HLE inflate would need. TM_REQDUMP=1.
 * ------------------------------------------------------------------------- */
#define REQ_DST     0x00
#define REQ_SRC     0x0C
#define REQ_SRCLEN  0x10
#define REQ_DSTLEN  0x18
#define REQ_BUF     0x14
#define REQ_DSTLEN2 0x24
#define REQ_PART_DST 0x1C   /* no in-place buffer: copy a slice of the block here */
#define REQ_PART_OFF 0x20   /* ...starting this far into the inflated block */
#define REQ_PART_LEN 0x24   /* ...this many bytes */
#define REQ_BUSY    0x28

extern "C" int tm_inflate(uint8_t* out, uint32_t out_cap, const uint8_t* src, uint32_t src_len);
/* Inflating is done here on the thread that asked for it, one of the title's "fios mediathread"s. Those have a high
 * priority (110: they only start reads, on the console the SPUs inflate) and so a raised host priority -- and while a
 * match loads they inflate for half a second without a pause. Threads of normal priority that Windows had queued on
 * the same processor did not run at all in that time: the sound driver's timer and the post-processing thread stood
 * still for 440 to 820 ms (a gap in the sound; the label the RSX waits for was given up on, and minutes later a frame
 * was lost). So the work itself runs below normal priority. TM_INFLATE_PRIO=0: at the thread's own, as before. */
extern "C" volatile unsigned g_tm_inflate_cpu, g_tm_inflate_n;   /* where the last block was inflated (sys_timer.c reports it) */
extern "C" __declspec(dllimport) void* __stdcall GetCurrentThread(void);
extern "C" int tm_own_priority(void);      /* boot_main.cpp */
extern "C" int tm_unpack(int (*fn)(unsigned), unsigned arg); extern "C" int tm_is_unpacker(void); extern "C" void tm_unpack_look(void);      /* boot_main.cpp: on a thread of its own, which has that priority already and is helped when it gets no processor */
extern "C" __declspec(dllimport) int __stdcall SetThreadPriority(void*, int);
extern "C" __declspec(dllimport) unsigned long __stdcall GetCurrentProcessorNumber(void);
struct tm_inflate_background {
    int was;
    tm_inflate_background()
    {
        static int on = -1; if (on < 0) { const char* e = getenv("TM_INFLATE_PRIO"); on = e ? atoi(e) != 0 : 1; }
        was = on && !tm_is_unpacker() ? tm_own_priority() : 0x7FFFFFFF;      /* its own, not one that another thread lends it this moment (ps3_lend.h) */
        if (was != 0x7FFFFFFF) SetThreadPriority(GetCurrentThread(), -1 /* below normal */);
        g_tm_inflate_cpu = GetCurrentProcessorNumber(); g_tm_inflate_n = g_tm_inflate_n + 1;
    }
    ~tm_inflate_background() { if (was != 0x7FFFFFFF) SetThreadPriority(GetCurrentThread(), was); }
};

/* The lifted Edge SPU task parks in WAIT_SIGNAL the instant it starts and
 * nothing in the runtime ever wakes it -- the title never calls
 * _cellSpursSendSignal, so whatever it does kick the task with, we do not model
 * it. This is the one point where the title is provably blocked on a queued
 * request, so kick the task here and give it a moment to answer. If it does
 * not, fall back to inflating on the host. */
extern "C" void spu_taskset_signal_task(uint32_t taskset_ea, uint32_t taskId);
extern "C" int tm_inflate_selftest(void);

void TM_EDGE_WAIT_LIFTED(ppu_context* ctx);

/* Inflate a queued request on the host and clear its busy flag. Returns 1 if
 * it did. Both the completion wait and isDone() land here, from the main
 * thread and from FIOS's, so serialize: the inflate is in place and a second
 * pass over the same request would read its own output as the source. */
extern "C" uint32_t cellGcm_flip_request_count(void);
/* ppu_fs.cpp: re-read guest memory from the file read that filled it; list recent reads */
extern "C" int ppu_fs_reread(uint32_t addr, uint32_t len, char* what, int what_n);
extern "C" void ppu_fs_dump_reads(FILE* out, int last);
extern "C" int ppu_fs_find_block(const uint8_t* head, uint32_t head_len, uint32_t len, int skip, uint8_t* out, char* what, int what_n);
extern "C" unsigned long long ps3_ms_now(void);
static std::string s_edge_file;   /* the file the last block that did not inflate stands in */
static void tm_edge_file(const char* what)   /* "<path> @ 0x<offset> ..." (ppu_fs.cpp) */
{
    std::string p = what; p = p.substr(0, p.find(" @ "));
    s_edge_file = p.substr(p.find_last_of("/\\") + 1);
}
/* The last requests serviced, printed when a block fails (who used which buffer when). */
struct tm_edge_rec { uint32_t req, src, len, inplace; unsigned long long ms; uint32_t tid; };
static tm_edge_rec s_edge_ring[32]; static uint32_t s_edge_n;
/* A block that does not inflate although its bytes are intact on disc and in the FIOS cache (~2% of
 * level loads hung this way, 2026-12-21: runs nj_2, njoff_4, nrs_2): keep what was in memory, read
 * the block again from the file it came from, say where the two differ, and inflate again. */
static int tm_edge_recover(uint32_t req, uint32_t src, uint32_t srclen, uint32_t inplace, uint8_t* tmp, uint32_t dstlen)
{
    static int nfail = 0; const int k = nfail++;
    std::vector<uint8_t> bad(vm_base + src, vm_base + src + srclen);
    char what[512] = "";
    const int rr = ppu_fs_reread(src, srclen, what, (int)sizeof what);
    fprintf(stderr, "[edge] recovery #%d for request 0x%08X: re-read %s%s\n", k, req,
            rr == 1 ? "from " : rr == 0 ? "impossible: no logged read covers the block" : "failed: ", what);
    int n = -1;
    s_edge_file.clear(); if (rr) tm_edge_file(what);
    if (rr == 1) {
        uint32_t first = srclen, ndiff = 0, zeros = 0;
        for (uint32_t i = 0; i < srclen; i++) if (bad[i] != vm_base[src + i]) { if (first == srclen) first = i; ndiff++; if (!bad[i]) zeros++; }
        fprintf(stderr, "[edge]   memory differed from the file in %u of %u bytes, first at +0x%X (%u of the differing bytes were 0)\n",
                ndiff, srclen, first, zeros);
        if (first < srclen) {
            fprintf(stderr, "[edge]   memory:"); for (uint32_t i = first; i < first + 16 && i < srclen; i++) fprintf(stderr, " %02X", bad[i]);
            fprintf(stderr, "\n[edge]   file:  "); for (uint32_t i = first; i < first + 16 && i < srclen; i++) fprintf(stderr, " %02X", vm_base[src + i]);
            fprintf(stderr, "\n");
        }
        n = tm_inflate(tmp, dstlen, vm_base + src, srclen);
        fprintf(stderr, "[edge]   inflate after the re-read: %s (%d)\n", n >= 0 ? "OK" : "still failing", n);
    }
    /* The bytes may have come through a copy the read log does not see: find the block by its first
     * 64 bytes in the open archives, take the first match that inflates, and put it back in memory. */
    if (n < 0 && srclen >= 16) {
        const uint32_t hl = srclen < 64 ? srclen : 64;
        std::vector<uint8_t> cand(srclen);
        for (int skip = 0; skip < 3 && n < 0; skip++) {
            char w2[512] = "";
            if (!ppu_fs_find_block(bad.data(), hl, srclen, skip, cand.data(), w2, (int)sizeof w2)) break;
            n = tm_inflate(tmp, dstlen, cand.data(), srclen);
            fprintf(stderr, "[edge]   found the block in %s: %s\n", w2, n >= 0 ? "inflates, used" : "does not inflate");
            tm_edge_file(w2);
            if (n >= 0) {
                uint32_t first = srclen, ndiff = 0;
                for (uint32_t i = 0; i < srclen; i++) if (bad[i] != cand[i]) { if (first == srclen) first = i; ndiff++; }
                fprintf(stderr, "[edge]   memory differed from the file in %u of %u bytes, first at +0x%X\n", ndiff, srclen, first);
                memcpy(vm_base + src, cand.data(), srclen);
            }
        }
    }
    fprintf(stderr, "[edge]   recent requests (oldest first):\n");
    for (uint32_t i = s_edge_n > 32 ? s_edge_n - 32 : 0; i < s_edge_n; i++) { const tm_edge_rec& e = s_edge_ring[i & 31];
        fprintf(stderr, "    %llu ms tid %08X req 0x%08X src 0x%08X..0x%08X in place 0x%08X..0x%08X\n", e.ms, e.tid, e.req, e.src, e.src + e.len,
                e.inplace, e.inplace ? e.inplace + 0x10000 : 0); }
    fprintf(stderr, "[edge]   recent reads into guest memory (oldest first):\n");
    ppu_fs_dump_reads(stderr, 48);
    /* the bad bytes and the window, for offline comparison */
    if (const char* t = getenv("TM_TOOLS"); t && *t == '1') {
      char path[128]; snprintf(path, sizeof path, "edge_fail_%d_mem.bin", k);
      if (FILE* f = fopen(path, "wb")) { fwrite(bad.data(), 1, bad.size(), f); fclose(f); }
      if (inplace) { snprintf(path, sizeof path, "edge_fail_%d_window.bin", k);
          if (FILE* f = fopen(path, "wb")) { fwrite(vm_base + inplace, 1, 0x10000, f); fclose(f); } } }
    fflush(stderr);
    return n;
}
static int tm_edge_service_now(uint32_t req)
{
    static std::mutex m;      /* TM_UNPACKER=0: every thread for itself */
    std::lock_guard<std::mutex> lock(m);
    if (!req || !vm_read32(req + REQ_BUSY)) return 0;
    {
        const uint32_t dst    = vm_read32(req + REQ_DST);
        const uint32_t src    = vm_read32(req + REQ_SRC);
        const uint32_t srclen = vm_read32(req + REQ_SRCLEN);
        uint32_t dstlen       = vm_read32(req + REQ_DSTLEN);
        if (!dstlen) dstlen   = vm_read32(req + REQ_DSTLEN2);

        /* Edge decompresses IN PLACE: the request's +0x14 buffer holds the
         * compressed file (the +0x0C source points 0x45 bytes into it) and the
         * title parses the inflated result back out of that same buffer, not
         * out of +0x00. Writing to +0x00 left it parsing the still-compressed
         * bytes, which is why every member name came out empty or garbage.
         * Inflate to the host first so the source survives being overwritten. */
        const uint32_t inplace = vm_read32(req + REQ_BUF);
        if (src && srclen && dstlen && vm_base && (inplace || dst)) {
            /* Attribute the load time: how much of the wall clock between two
             * requests is actually spent inflating, and how much is the title
             * getting back here. A full archive is ~2900 blocks, so a hundred
             * milliseconds of round trip per block is ten minutes of loading. */
            using clk = std::chrono::steady_clock;
            static clk::time_point last;
            static double gap_ms = 0, work_ms = 0;
            const clk::time_point t0 = clk::now();
            /* The mean hides it: a match streams in bursts with long pauses between. How the gaps
             * between consecutive blocks are spread says what one block really costs. */
            static unsigned gap_hist[9];
            if (last.time_since_epoch().count()) {
                const double g = std::chrono::duration<double, std::milli>(t0 - last).count();
                gap_ms += g;
                gap_hist[g < 1 ? 0 : g < 2 ? 1 : g < 4 ? 2 : g < 8 ? 3 : g < 17 ? 4 : g < 34 ? 5 : g < 100 ? 6 : g < 1000 ? 7 : 8]++;
            }
            { static long long hm = 0;
              if (++hm % 256 == 0) {
                  fprintf(stderr, "[edge] gaps between blocks, last 256: <1ms %u, 1-2 %u, 2-4 %u, 4-8 %u, 8-17 %u, 17-34 %u, 34-100 %u, 0.1-1s %u, >1s %u (frame %u)\n",
                          gap_hist[0], gap_hist[1], gap_hist[2], gap_hist[3], gap_hist[4], gap_hist[5], gap_hist[6], gap_hist[7], gap_hist[8],
                          (unsigned)cellGcm_flip_request_count());
                  memset(gap_hist, 0, sizeof gap_hist);
              } }

            { tm_edge_rec& e = s_edge_ring[s_edge_n++ & 31];
              e.req = req; e.src = src; e.len = srclen; e.inplace = inplace; e.ms = ps3_ms_now();
              e.tid = (uint32_t)std::hash<std::thread::id>{}(std::this_thread::get_id()); }
            if (!(s_edge_n & 15) && tm_start_on()) tm_start_share(0.32 + 0.49 * std::min(1.0, s_edge_n / 2931.0));      /* the menus' archive, ui.psarc: most of the time between the first picture and the health warning */
            /* TEST TM_EDGE_FAULT=<n>: scramble every nth block's compressed bytes in memory before inflating it
             * (after its 2-byte zlib header), to exercise tm_edge_recover. Never set in play. */
            { static int fault = -1; static unsigned fc;
              if (fault < 0) { const char* e = getenv("TM_EDGE_FAULT"); fault = e ? atoi(e) : 0; }
              if (fault > 0 && srclen > 64 && (++fc % (unsigned)fault) == 0) {
                  for (uint32_t i = srclen / 2; i < srclen / 2 + 32; i++) vm_base[src + i] ^= 0x5A;
                  fprintf(stderr, "[edge] TEST: scrambled 32 bytes of block #%u (request 0x%08X)\n", fc, req); } }
            tm_inflate_background low;                       /* to the end of this block */
            uint8_t* tmp = (uint8_t*)malloc(dstlen);
            int n = tmp ? tm_inflate(tmp, dstlen, vm_base + src, srclen) : -1;
            /* TM_EDGE_RECOVER=0: the old behaviour (retry for 2 s, then hang) */
            { static int rec = -1; if (rec < 0) { const char* e = getenv("TM_EDGE_RECOVER"); rec = e ? atoi(e) : 1; }
              if (n < 0 && tmp && rec) n = tm_edge_recover(req, src, srclen, inplace, tmp, dstlen); }
            /* A failed block used to fall through to the lifted wait, which waits on an SPU task
             * that never comes: the load hung for good (runs\pf3_1, park.psarc, once in ~860 runs;
             * the same archive inflates in every other run, so the bytes were not yet -- or no
             * longer -- the block's). Look again for up to 2 s before giving up, and say what was
             * there each time. */
            if (n < 0 && tmp) {
                uint8_t head[16]; memcpy(head, vm_base + src, 16);
                fprintf(stderr, "[edge] inflate failed for request 0x%08X (src 0x%08X len %u, cap %u, in place 0x%08X), "
                                "source starts %02X %02X %02X %02X %02X %02X %02X %02X; retrying\n",
                        req, src, srclen, dstlen, inplace, head[0], head[1], head[2], head[3], head[4], head[5], head[6], head[7]);
                for (int k = 1; k <= 400 && n < 0; k++) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(5));
                    if (!vm_read32(req + REQ_BUSY)) { free(tmp); return 0; }   /* someone else finished it */
                    const uint32_t s2 = vm_read32(req + REQ_SRC), l2 = vm_read32(req + REQ_SRCLEN);
                    n = tm_inflate(tmp, dstlen, vm_base + s2, l2);
                    if (n >= 0 || k % 100 == 0) {
                        memcpy(head, vm_base + s2, 16);
                        fprintf(stderr, "[edge] retry %d (%d ms): %s; src 0x%08X len %u, starts %02X %02X %02X %02X %02X %02X %02X %02X\n",
                                k, k * 5, n >= 0 ? "inflated" : "still failing", s2, l2,
                                head[0], head[1], head[2], head[3], head[4], head[5], head[6], head[7]);
                    }
                }
                if (n < 0) {   /* the title would wait for this block for ever: a loading screen without an end */
                    const std::string line = (s_edge_file.empty() ? std::string("One of the game's files") : s_edge_file) +
                                             " cannot be read.\n\nCheck your game files in Calypso, then start the game again.";
                    ps3_stop("A GAME FILE IS DAMAGED", line.c_str());
                }
            }
            work_ms += std::chrono::duration<double, std::milli>(clk::now() - t0).count();
            last = clk::now();
            { static long long m = 0;
              if (++m % 512 == 0)
                  fprintf(stderr, "[edge] %lld blocks: %.1f ms/block round trip, "
                                  "%.2f ms/block inflating (%.0f%%)\n",
                          m, gap_ms / m, work_ms / m, 100.0 * work_ms / (gap_ms ? gap_ms : 1)); }
            /* TEMP TM_GUARD=lo:hi -- report an inflate whose output overlaps a guarded range. */
            { static uint32_t glo = 1, ghi = 0;
              if (glo == 1) { const char* e = getenv("TM_GUARD"); glo = 0;
                  if (e) { glo = (uint32_t)strtoul(e, nullptr, 16); const char* c = strchr(e, ':'); ghi = c ? (uint32_t)strtoul(c + 1, nullptr, 16) : 0; } }
              const uint32_t d0 = inplace ? inplace : dst;
              if (ghi && n > 0 && d0 < ghi && d0 + (uint32_t)n > glo)
                  fprintf(stderr, "[guard] edge inflate req=0x%08X writes 0x%08X..0x%08X (%d bytes, inplace=%d dstlen=%u)\n",
                          req, d0, d0 + (uint32_t)n, n, inplace ? 1 : 0, dstlen); }
            /* A request with no in-place buffer wants a slice of the block:
             * FIOS streaming an archive member (suburbs.pgm) asks for one 64K
             * block per request and keeps only [+0x20, +0x20 + +0x24), copied
             * to +0x1C. +0x00 is then a fixed scratch address in the title's
             * data, not the destination -- writing the whole block there
             * clobbered it and left the streamed geometry unloaded. */
            const uint32_t pdst = inplace ? 0 : vm_read32(req + REQ_PART_DST);
            const uint32_t poff = vm_read32(req + REQ_PART_OFF);
            const uint32_t plen = vm_read32(req + REQ_PART_LEN);
            if (n >= 0) {
                if (inplace)     memcpy(vm_base + inplace, tmp, (size_t)n);
                else if (pdst) { if (poff < (uint32_t)n) memcpy(vm_base + pdst, tmp + poff, std::min<size_t>(plen, (size_t)n - poff)); }
                else             memcpy(vm_base + dst,     tmp, (size_t)n);
            }
            /* MEASUREMENT (2026-12-20, the car paint): TM_GUARD_DUMP=<dir> with TM_GUARD=lo:hi -> after each inflate that
             * writes into the guarded range, the whole range as it now stands -> <dir>\\guard_<k>.bin (+ what wrote it). */
            { static const char* gd = (const char*)-1; static int k;
              if (gd == (const char*)-1) gd = getenv("TM_GUARD_DUMP");
              const char* ge = getenv("TM_GUARD");
              if (gd && ge && n > 0) {
                  const uint32_t glo = (uint32_t)strtoul(ge, nullptr, 16); const char* c = strchr(ge, ':');
                  const uint32_t ghi = c ? (uint32_t)strtoul(c + 1, nullptr, 16) : 0;
                  const uint32_t w0 = inplace ? inplace : pdst ? pdst : dst;
                  const uint32_t wn = inplace || !pdst ? (uint32_t)n : (poff < (uint32_t)n ? (uint32_t)std::min<size_t>(plen, (size_t)n - poff) : 0u);
                  if (ghi > glo && wn && w0 < ghi && w0 + wn > glo) {
                      char path[512]; snprintf(path, sizeof path, "%s\\guard_%03d.bin", gd, k);
                      if (FILE* f = fopen(path, "wb")) { fwrite(vm_base + glo, 1, ghi - glo, f); fclose(f); }
                      fprintf(stderr, "[guard] #%d req 0x%08X wrote 0x%08X..0x%08X (part %d, src 0x%08X len %u, block off %u) frame %u\n",
                              k, req, w0, w0 + wn, pdst ? 1 : 0, src, srclen, poff, (unsigned)cellGcm_flip_request_count());
                      k++;
                  } } }
            free(tmp);
            static long long done = 0;
            if (n >= 0) {
                g_edge_dst = inplace ? inplace : dst;
                vm_write32(req + REQ_BUSY, 0);   /* the wait loop polls this */
                g_edge_bytes += (uint64_t)n;
                /* Track where the archive lands in RSX local memory. The UI
                 * samples a texture at local offset 0x2ACD800; knowing the
                 * inflated range says whether the loader ever writes there. */
                { const uint32_t d = inplace ? inplace : dst;
                  static uint32_t lo = 0xFFFFFFFFu, hi = 0;
                  static long long nloc = 0;
                  /* Same for main memory: the menu samples textures at
                   * 0x0AB55580 and friends, and those bytes read back as all
                   * zero, so record whether the archive writes anywhere near
                   * them. */
                  if (d < 0xC0000000u) {
                      static uint32_t mlo = 0xFFFFFFFFu, mhi = 0;
                      static long long nmain = 0;
                      if (d < mlo) mlo = d;
                      if (d + (uint32_t)n > mhi) mhi = d + (uint32_t)n;
                      if ((++nmain % 256) == 0)
                          fprintf(stderr, "[edge] main-memory writes: %lld blocks, "
                                          "0x%08X..0x%08X\n", nmain, mlo, mhi);
                  }
                  if (d >= 0xC0000000u) {
                      /* The UI texture sits 0x40000 below the lowest address
                       * the archive has been seen to write, so print the first
                       * destinations: if the stream is meant to start there and
                       * the opening blocks go missing, this shows it. */
                      if (nloc < 8)
                          fprintf(stderr, "[edge] local write #%lld -> 0x%08X + %d\n",
                                  nloc, d, n);
                      if (d < lo) lo = d;
                      if (d + (uint32_t)n > hi) hi = d + (uint32_t)n;
                      if ((++nloc % 256) == 0)
                          fprintf(stderr, "[edge] local-memory writes: %lld blocks, "
                                          "0x%08X..0x%08X\n", nloc, lo, hi);
                  } }
                /* A full archive load is thousands of 64K blocks; report
                 * progress periodically rather than capping and going quiet. */
                if (done++ < 4 || (done % 512) == 0)
                    fprintf(stderr, "[edge] inflated request 0x%08X: %u -> %d bytes "
                                    "(src 0x%08X -> dst 0x%08X) [#%lld, %llu MB total]\n",
                            req, srclen, n, src, inplace ? inplace : dst,
                            done, (unsigned long long)(g_edge_bytes >> 20));
                /* Fall through to the lifted body rather than returning: with the
                 * busy flag already clear it skips the event-flag wait but still
                 * runs the post-processing after it, which the caller depends on. */
                return 1;
            }
            static int warned = 0;                           /* only without the memory to inflate it */
            if (warned++ < 4)
                fprintf(stderr, "[edge] inflate FAILED for request 0x%08X "
                                "(src 0x%08X len %u -> dst 0x%08X cap %u); waiting instead\n",
                        req, src, srclen, dst, dstlen);
        }
    }
    return 0;
}
static int tm_edge_service(uint32_t req) { return req && vm_read32(req + REQ_BUSY) ? tm_unpack([](unsigned r) { return tm_edge_service_now(r); }, req) : 0; }

void TM_EDGE_WAIT(ppu_context* ctx)
{
    const uint32_t self = (uint32_t)ctx->gpr[3];
    const uint32_t req  = (uint32_t)ctx->gpr[4];

    static int on = -1;
    if (on < 0) { const char* e = getenv("TM_EDGE_HLE"); on = e ? atoi(e) : 1; }

    { static long long dumped = 0;
      if (getenv("TM_REQDUMP") && req && dumped++ < 4) {
          fprintf(stderr, "[edge] request 0x%08X raw:' + B + 'n", req);
          for (uint32_t o = 0; o < 0x40; o += 0x10)
              fprintf(stderr, "    +%02X: %08X %08X %08X %08X' + B + 'n", o,
                      vm_read32(req + o), vm_read32(req + o + 4),
                      vm_read32(req + o + 8), vm_read32(req + o + 12));
      } }

    { static long long calls = 0;
      if (getenv("TM_REQDUMP") && calls++ < 40)
          fprintf(stderr, "[edge] enter #%lld req=0x%08X busy=%u dst=0x%08X src=0x%08X "
                          "srclen=%u dstlen=%u/%u\n", calls, req,
                  req ? vm_read32(req + REQ_BUSY) : 0,
                  req ? vm_read32(req + REQ_DST) : 0,
                  req ? vm_read32(req + REQ_SRC) : 0,
                  req ? vm_read32(req + REQ_SRCLEN) : 0,
                  req ? vm_read32(req + REQ_DSTLEN) : 0,
                  req ? vm_read32(req + REQ_DSTLEN2) : 0); }

    if (req && getenv("TM_SPU_KICK")) {
        const char* ms = getenv("TM_SPU_KICK_MS");
        const int spins = (ms ? atoi(ms) : 200) / 5;
        /* Signalling a taskset with nothing parked is a no-op, so poke them all
         * rather than guess which one owns the Edge task. */
        for (int i = 0; i < g_ntasksets; i++)
            for (uint32_t t = 0; t < 4; t++)
                spu_taskset_signal_task(g_tasksets[i], t);
        for (int i = 0; i < spins && vm_read32(req + REQ_BUSY); i++)
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        if (!vm_read32(req + REQ_BUSY)) {
            static int said = 0;
            if (said++ < 4) fprintf(stderr, "[edge] SPU task serviced request 0x%08X\n", req);
            ctx->gpr[3] = 0;
            return;
        }
    }

    if (on && req && tm_edge_service(req)) {
        TM_EDGE_WAIT_LIFTED(ctx);
        return;
    }
    (void)self;
    TM_EDGE_WAIT_LIFTED(ctx);
}

/* isDone(this, request), BCES01010 0x00998638: returns busy == 0. FIOS's
 * archive reader polls it instead of calling the wait, so a request it
 * queued was never inflated: its streamed geometry (suburbs.pgm) stayed
 * whatever the buffer held before. Service the request here too. */
#ifdef TM_EDGE_ISDONE
void TM_EDGE_ISDONE_LIFTED(ppu_context* ctx);
void TM_EDGE_ISDONE(ppu_context* ctx)
{
    static int on = -1;
    if (on < 0) { const char* e = getenv("TM_EDGE_HLE"); on = e ? atoi(e) : 1; }
    if (on) tm_edge_service((uint32_t)ctx->gpr[4]);
    TM_EDGE_ISDONE_LIFTED(ctx);
}
#endif
#endif /* TM_EDGE_WAIT */

/* BCUS98106 by-address hooks: heap, pool. Meaningless on another binary,
 * where these addresses are other functions. */
/* EBOOT 1.06 versions of two hooks above (docs/migration106 A20, A22). */
extern "C" PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
static inline void tm_drain_tramp(ppu_context* ctx) { while (g_trampoline_fn) { void (*tf)(void*) = g_trampoline_fn; g_trampoline_fn = 0; tf((void*)ctx); } }
/* AUDIO_TRACE: the title's audio driver, block by block (ps3recomp audio_trace.h). */
#include "audio_trace.h"
static tm_ppu_fn s_sound_block_orig;
static thread_local bool s_sound_driver;
extern "C" int tm_is_sound_driver(void) { return s_sound_driver; }
static void tm_sound_block(ppu_context* ctx)
{
    const uint32_t at = (uint32_t)ctx->gpr[3], part = (uint32_t)ctx->gpr[8];
    s_sound_driver = true;
    AUDIO_TRACE(AT_DRIVER, at, part);
    s_sound_block_orig(ctx); tm_drain_tramp(ctx);
    AUDIO_TRACE(AT_DRIVER_END, at, part);
}
/* The threads that make the sound. "brbDriver" asks for the mix every 5.33 ms, "brbClient" moves the sounds on by as much; a film
 * has the three of Sony's mixer library: _cellsurMixerMain, _sys_MixerChStripMain, _sys_mixerSurBusReq. All of them wait for an
 * event, work a moment and wait again, and next to nothing goes before them on the console (priorities 100 and 120 to 124).
 * And the ones that bring the songs, the announcer and the sound of a place: two that cut the files into blocks (101 on the console)
 * and those that read them (110), which there go before the game as well. Until 2026-12-23 they were ordinary threads here, and on a
 * busy PC the song stopped for 0.6 to 1.7 s about once a run, sometimes for good: it has 0.6 s in hand, and they had no processor
 * for up to 2.6. TM_SONG_PRIO=0: as before. */
extern "C" int (*g_ppu_sound_thread)(const char* name);   /* ps3recomp sys_ppu_thread.c */
static int tm_sound_thread(const char* name)
{
    static const bool songs = [] { const char* e = getenv("TM_SONG_PRIO"); return !(e && e[0] == '0'); }();
    if (songs && (!strncmp(name, "snd_stream_parsing", 18) || !strncmp(name, "fios scheduler", 14) || !strncmp(name, "fios mediathread", 16))) return 1;
    return !strncmp(name, "brb", 3) || !strncmp(name, "_cellsurMixer", 13) || !strncmp(name, "_sys_Mixer", 10) || !strncmp(name, "_sys_mixer", 10);
}
/* What is heard while it is read: songs, speech, the sound of a place. In memory from the moment it is opened (ps3recomp ppu/fs_ahead.h). */
extern "C" int (*ppu_fs_ahead_hook)(const char* guest); extern "C" const char* const* ppu_fs_ahead_dirs;
#define TM_STREAMS "/dev_bdvd/PS3_GAME/USRDIR/audio/streams/"
static const char* const tm_heard_dirs[] = { TM_STREAMS "vo", TM_STREAMS "music", TM_STREAMS "sfx", "/dev_hdd0/game/BCUS98106/USRDIR/audio/streams/sfx", nullptr };      /* English; the voices of the two other languages are in vo/es and vo/fr */
static int tm_is_heard(const char* path) { const size_t n = strlen(path); return strstr(path, "/audio/streams/") && n > 5 && !strcmp(path + n - 5, ".xvag"); }
extern "C" void (*g_lv2_timer_tick)(void);   /* ps3recomp sys_timer.c */
/* A song's two voices, front and rear, begin with the same block (tm_mixer.c: "voices that belong together"). */
extern "C" void tm_song_starts(int voices); extern "C" void tm_voices_turn(int begins);
static tm_ppu_fn s_stream_step_orig, s_sound_tick_orig;
static void tm_stream_step(ppu_context* ctx)
{
    const uint32_t stream = (uint32_t)ctx->gpr[3]; const uint8_t was = vm_read8(stream + 0x584);
    const bool may = was == 1 || was == 3;      /* it waits until all its parts have enough in hand, before it starts and after it ran dry; 2: it plays */
    if (may) tm_song_starts(-1);
    s_stream_step_orig(ctx); tm_drain_tramp(ctx);
    if (may) tm_song_starts(vm_read8(stream + 0x584) == 2 ? vm_read8(vm_read32(stream + 0x57C) + 0x1E79) : 0);
}
/* "Is this file open?" Not yet, as long as its beginning is on its way from the disk (ps3recomp fs_ahead.h). One thread of the title reads all its files: told
 * so at once, it orders the first piece and that thread waits for the disk, up to half a second on a bad one, and for each of five voices that begin
 * together one after the other; the song that plays gets nothing meanwhile. The voice is no later for it. TM_VOICES_WAIT=0: as before. */
extern "C" int ppu_fs_ahead_there(const char* guest);
static tm_ppu_fn s_file_state_orig;
static void tm_file_state(ppu_context* ctx)
{
    const uint32_t file = (uint32_t)ctx->gpr[3];
    s_file_state_orig(ctx); tm_drain_tramp(ctx);
    if (file && (int32_t)ctx->gpr[3] == 1 && !ppu_fs_ahead_there((const char*)vm_base + file + 4)) ctx->gpr[3] = 0;
}
static void tm_sound_tick(ppu_context* ctx) { tm_voices_turn(1); s_sound_tick_orig(ctx); tm_drain_tramp(ctx); tm_voices_turn(0); }
static void tm_sound_install(void)
{
    g_ppu_sound_thread = tm_sound_thread; ppu_fs_ahead_hook = tm_is_heard; ppu_fs_ahead_dirs = tm_heard_dirs; g_lv2_timer_tick = tm_unpack_look;
    if (const char* e = getenv("TM_SONG_TOGETHER"); !(e && e[0] == '0') && (s_stream_step_orig = ppu_lookup_function(TM_ADDR_STREAM_STEP)) && (s_sound_tick_orig = ppu_lookup_function(TM_ADDR_SOUND_TICK))) {
        ppu_register_function(TM_ADDR_STREAM_STEP, tm_stream_step); ppu_register_function(TM_ADDR_SOUND_TICK, tm_sound_tick);
    }
    if (const char* e = getenv("TM_VOICES_WAIT"); !(e && e[0] == '0') && (s_file_state_orig = ppu_lookup_function(TM_ADDR_FILE_STATE))) ppu_register_function(TM_ADDR_FILE_STATE, tm_file_state);
    if (getenv("AUDIO_TRACE") && (s_sound_block_orig = ppu_lookup_function(TM_ADDR_SOUND_BLOCK)))
        ppu_register_function(TM_ADDR_SOUND_BLOCK, tm_sound_block);
}
/* BRB list append: skip a node already in the list (1.00 func_009BBFB8, see there). */
void func_009CF728_lifted(ppu_context* ctx);
void func_009C76D8(ppu_context* ctx);   /* the walker, 1.00 0x009B3F68 */
void func_009CF728(ppu_context* ctx)
{
    const uint32_t node = (uint32_t)ctx->gpr[3], headp = (uint32_t)ctx->gpr[4];
    const uint64_t lr = ctx->lr;
    uint32_t n = headp ? vm_read32(headp) : 0;
    for (int steps = 0; n && steps < 100000; steps++) {
        if (n == node) {
            static int k = 0;
            if (k++ < 8) { fprintf(stderr, "[brb-list] 0x%08X already listed -- not re-appended\n", node); fflush(stderr); }
            ctx->lr = lr;
            return;
        }
        if (!vm_read32(n + 0x30)) break;
        ctx->gpr[3] = n;
        func_009C76D8(ctx); tm_drain_tramp(ctx);
        n = (uint32_t)ctx->gpr[3];
    }
    ctx->gpr[3] = node; ctx->gpr[4] = headp; ctx->lr = lr;
    func_009CF728_lifted(ctx);
}
/* A sound bank is put away (0x009C5CE4) in two steps: its sounds are stopped, then the title sleeps 5.33 ms at a time until the library's tick has
 * let the bank go, three blocks of the mixer later (0x009CFC64). A sound that had died for good (12-23: the title had closed the sound after a film,
 * or a job of the mixer never ended) has no tick any more, and the game stood still for ever at the next loading. After a second without one tick
 * nobody reads the samples: the bank goes here, with the library's own function and under its lock, and the game goes on without sound.
 * From the sleep in that wait, tm_usleep_hook in boot_main.cpp. */
void func_009DB8AC(ppu_context* ctx);   /* the library's lock */
void func_009DB7B8(ppu_context* ctx);   /* and unlock */
void func_009CF384(ppu_context* ctx);   /* a bank off the list of those that wait, its memory back to the title */
extern "C" void tm_bank_wait(ppu_context* ctx)
{
    constexpr uint32_t TICK = 0x01AE045Cu, WAITING = 0x01ADF88Cu;
    static uint32_t last; static int still;
    const uint32_t now = vm_read32(TICK);
    if (now != last) { last = now; still = 0; return; }
    if (++still < 200) return;
    const uint64_t lr = ctx->lr;
    func_009DB8AC(ctx); tm_drain_tramp(ctx);
    for (uint32_t bank, i = 0; i < 64 && vm_read32(TICK) == now && (bank = vm_read32(WAITING)) != 0; i++) {
        static int k = 0;
        if (k++ < 8) { fprintf(stderr, "[sound] DEAD: the library's clock stands at %u for a second: bank 0x%08X is put away without it, the game goes on without sound\n", now, bank); fflush(stderr); }
        ctx->gpr[3] = bank;
        func_009CF384(ctx); tm_drain_tramp(ctx);
    }
    func_009DB7B8(ctx); tm_drain_tramp(ctx);
    ctx->lr = lr;
}
/* TM_HEAP_MB (1.00 func_004DBB70, see there). The three globals no longer share a lis base in 1.06. */
void func_004EC8D0_lifted(ppu_context* ctx);
void func_0098C8C0(ppu_context* ctx);   /* create_mspace_with_base, 1.00 0x00979450 */
void func_004ED1F0(ppu_context* ctx);   /* 1.00 0x004DC490 */
void func_004EC8D0(ppu_context* ctx)
{
    const char* e = getenv("TM_HEAP_MB");
    const uint32_t mb = e ? (uint32_t)atoi(e) : 15;
    if (mb <= 15) { func_004EC8D0_lifted(ctx); return; }
    const uint32_t size = mb << 20, g_base = 0x017DFC40u, g_msp = 0x017DFC44u, g_usz = 0x017DFC48u;
    const uint64_t lr = ctx->lr;
    ctx->gpr[3] = g_usz; ctx->gpr[11] = 0x160; lv2_syscall(ctx);   /* get_user_memory_size */
    ctx->gpr[3] = size; ctx->gpr[4] = 0x400; ctx->gpr[5] = g_base;
    ctx->gpr[11] = 0x15C; lv2_syscall(ctx);                       /* sys_memory_allocate */
    fprintf(stderr, "[heap] TM_HEAP_MB=%u: allocate -> rc=0x%X base=0x%08X\n", mb, (uint32_t)ctx->gpr[3], vm_read32(g_base));
    if ((uint32_t)ctx->gpr[3]) { ctx->lr = lr; func_004EC8D0_lifted(ctx); return; }
    ctx->gpr[3] = vm_read32(g_base); ctx->gpr[4] = size;
    ctx->lr = 0x004EC92C; func_0098C8C0(ctx); tm_drain_tramp(ctx);
    vm_write32(g_msp, (uint32_t)ctx->gpr[3]);
    ctx->lr = 0x004EC938; func_004ED1F0(ctx); tm_drain_tramp(ctx);
    ctx->lr = lr;
}
static void tm_pool_dump(const char* why)
{
    fprintf(stderr, "[pool] %s:", why);
    for (uint32_t o = 0; TM_ADDR_POOL && o < 0x40; o += 4) fprintf(stderr, " %08X", vm_read32(TM_ADDR_POOL + o));
    fprintf(stderr, "\n"); fflush(stderr);
}

/* ---------------------------------------------------------------------------
 * Havok hkJobQueue mode change, guest 0x00A23140 (BCUS98106 1.00; 1.06 0x00A368B0, src/tm_addr_*.h): (jq, mode) ->
 * old mode. The physics step calls it with 0 at 0x00B55F68 and puts the old
 * mode back at 0x00B57454. Going to mode <= 0 it takes jq's lock (lwmutex at
 * jq+0x10, then the CellSyncMutex at jq+0 the SPU tasks use), wakes every
 * waiter, and zeroes, in the DynamicData block at [jq+0x30],
 * numRunningSpuTasks (+0x34) and lane 0 of record[t].running / .idle
 * (+0x40 / +0x50 + 48t, t < 0x13).
 * An SPU task still in its idle wait at that point owns one count in each:
 * when it gives up it decrements them (image 5 at LS 0x4950/0x3170, image 3 at
 * 0x3ED8) and leaves -1. The master (image 5, 0x43C4/0x37D0) and the PPU
 * (0x00A28208) only start a worker for a queue whose idle count is 0, so a
 * later job in queue 1 is never taken and the main thread waits at 0x00A285D4
 * for good (freeze A). The runtime's decrementer makes that idle wait far
 * longer than on hardware, which is why the reset meets live tasks here.
 * TM_HAVOK_RESET_WAIT=<ms> (default 5; 0 = lifted body only):
 *  1. outside the lock, wait up to <ms> for the tasks to go quiet
 *     (+0x34 <= 0 and no idle count > 0);
 *  2. take jq's lock the way the guest does, snapshot the counts and run the
 *     lifted body (it finds its own thread as owner and only bumps the depth,
 *     so the reset happens inside this same lock);
 *  3. if the snapshot was not quiet, put back what live tasks still own:
 *     negatives stay 0, positives are kept, so their exit decrements land on
 *     0 and not -1. A stale positive kept this way is cleared by the next
 *     quiet reset; a positive running count does not block a launch (0x37D0
 *     and 0x00A28208 test idle), a negative idle count does. */
void TM_FN_HK_JQ_RESET_LIFTED(ppu_context* ctx);
/* Havok's job queue, for the stall dump in tm_pool_tick. */
static std::atomic<uint32_t> g_tm_havok_jq{0};
/* A recorder of the SPU task counters of that queue: every change of
 * numRunningSpuTasks (dyn+0x34), rec[0]/rec[1].running (+0x40/+0x70) and .idle
 * (+0x50/+0x80), with the taskset's enabled bits, sampled every ~30 us, plus
 * the mode changes the PPU makes. The stall dump prints the tail. */
struct TmHkEv { uint64_t us; int32_t n34, run0, idl0, run1, idl1; uint32_t en; const char* tag; };
static TmHkEv s_hk_ring[512]; static std::atomic<uint32_t> s_hk_n{0};
static inline uint64_t tm_now_ns(void);
static void tm_hk_note(const char* tag)
{
    const uint32_t jq = g_tm_havok_jq.load(); if (!jq) return;
    const uint32_t blk = vm_read32(jq + 0x30);
    const uint32_t ts = g_tm_havok_taskset.load();
    TmHkEv e; e.us = tm_now_ns() / 1000; e.tag = tag;
    e.n34 = (int32_t)vm_read32(blk + 0x34); e.run0 = (int32_t)vm_read32(blk + 0x40); e.idl0 = (int32_t)vm_read32(blk + 0x50);
    e.run1 = (int32_t)vm_read32(blk + 0x70); e.idl1 = (int32_t)vm_read32(blk + 0x80);
    e.en = ts ? vm_read32(ts + 0x30) : 0;
    s_hk_ring[s_hk_n.fetch_add(1) & 511] = e;
}
static void tm_hk_recorder(void)
{
    int32_t last[5] = { 0x7FFFFFFF, 0, 0, 0, 0 }; uint32_t last_en = 0;
    for (;;) {
        const uint32_t jq = g_tm_havok_jq.load();
        if (jq) {
            const uint32_t blk = vm_read32(jq + 0x30); const uint32_t ts = g_tm_havok_taskset.load();
            const int32_t cur[5] = { (int32_t)vm_read32(blk + 0x34), (int32_t)vm_read32(blk + 0x40), (int32_t)vm_read32(blk + 0x50),
                                     (int32_t)vm_read32(blk + 0x70), (int32_t)vm_read32(blk + 0x80) };
            const uint32_t en = ts ? vm_read32(ts + 0x30) : 0;
            if (memcmp(cur, last, sizeof cur) || en != last_en) { memcpy(last, cur, sizeof cur); last_en = en; tm_hk_note(nullptr); }
        }
        std::this_thread::sleep_for(std::chrono::microseconds(30));
    }
}
static void tm_hk_dump(void)
{
    const uint32_t n = s_hk_n.load(); const uint32_t cnt = n < 90 ? n : 90;
    if (!cnt) return;
    const uint64_t t_end = s_hk_ring[(n - 1) & 511].us;
    fprintf(stderr, "[havok-trace] last %u counter events (ms before the last one | n34 run0 idle0 run1 idle1 | enabled bits | event):\n", cnt);
    for (uint32_t i = n - cnt; i < n; i++) {
        const TmHkEv& e = s_hk_ring[i & 511];
        fprintf(stderr, "[havok-trace] %9.3f | %3d %3d %3d %3d %3d | %08X | %s\n", (double)(t_end - e.us) / -1000.0,
                e.n34, e.run0, e.idl0, e.run1, e.idl1, e.en, e.tag ? e.tag : "");
    }
    fflush(stderr);
}
extern "C" void tm_havok_dump(const char* why)
{
    const uint32_t jq = g_tm_havok_jq.load();
    if (!jq) { fprintf(stderr, "[havok-dump] %s: no job queue seen yet\n", why); return; }
    const uint32_t blk = vm_read32(jq + 0x30);
    fprintf(stderr, "[havok-dump] %s: jq=0x%08X dyn=0x%08X\n[havok-dump] jq:", why, jq, blk);
    for (uint32_t o = 0; o < 0x90; o += 4) fprintf(stderr, " %08X", vm_read32(jq + o));
    fprintf(stderr, "\n[havok-dump] dyn+0x00:");
    for (uint32_t o = 0; o < 0x40; o += 4) fprintf(stderr, " %08X", vm_read32(blk + o));
    for (uint32_t t = 0; t < 6; t++) {
        fprintf(stderr, "\n[havok-dump] rec[%u] (+0x%03X):", t, 0x40 + 0x30 * t);
        for (uint32_t o = 0; o < 0x30; o += 4) fprintf(stderr, " %08X", vm_read32(blk + 0x40 + 0x30 * t + o));
    }
    fprintf(stderr, "\n[havok-dump] waiting u16 @+0x3D0:");
    for (uint32_t o = 0; o < 0x30; o += 2) fprintf(stderr, " %04X", vm_read16(blk + 0x3D0 + o));
    fprintf(stderr, "\n"); fflush(stderr);
    if (why[0] == 'm') tm_hk_dump();
}

static inline void tm_guest_call(ppu_context* ctx, void (*fn)(ppu_context*), uint64_t lr)
{
    ctx->lr = lr; fn(ctx);
    while (g_trampoline_fn) { void (*tf)(void*) = g_trampoline_fn; g_trampoline_fn = 0; tf((void*)ctx); }
}

/* jq's lock as 0x00A231E4 takes it: owner tid (u64) at jq+8, depth at jq+4. */
static void tm_jq_lock(ppu_context* ctx, uint32_t jq)
{
    tm_guest_call(ctx, TM_FN_HK_JQ_HELPER, TM_LR_HK_JQ_HELPER);
    const uint64_t tid = ctx->gpr[3];
    if (vm_read64(jq + 0x8) == tid) { vm_write32(jq + 0x4, vm_read32(jq + 0x4) + 1); return; }
    ctx->gpr[3] = jq + 0x10; ctx->gpr[4] = 0;
    tm_guest_call(ctx, TM_FN_LWMUTEX_LOCK, TM_LR_HK_LWMUTEX_LOCK);            /* sys_lwmutex_lock */
    for (;;) {
        ctx->gpr[3] = jq;
        tm_guest_call(ctx, TM_FN_SYNCMUTEX_TRYLOCK, TM_LR_HK_SYNC_TRYLOCK);        /* cellSyncMutexTryLock */
        if ((int32_t)ctx->gpr[3] == 0) break;
        ps3_host_yield();
    }
    vm_write64(jq + 0x8, tid);
    vm_write32(jq + 0x4, 1);
}

static void tm_jq_unlock(ppu_context* ctx, uint32_t jq)
{
    const int32_t d = (int32_t)vm_read32(jq + 0x4) - 1;
    vm_write32(jq + 0x4, (uint32_t)d);
    if (d > 0) return;
    vm_write64(jq + 0x8, ~0ull);
    ctx->gpr[3] = jq;
    tm_guest_call(ctx, TM_FN_SYNCMUTEX_UNLOCK, TM_LR_HK_SYNC_UNLOCK);            /* cellSyncMutexUnlock */
    ctx->gpr[3] = jq + 0x10;
    tm_guest_call(ctx, TM_FN_LWMUTEX_UNLOCK, TM_LR_HK_LWMUTEX_UNLOCK);            /* sys_lwmutex_unlock */
}

static inline uint64_t tm_now_ns(void);
void TM_FN_HK_JQ_RESET(ppu_context* ctx)
{
    static int wait_ms = -1;
    if (wait_ms < 0) {
        const char* e = getenv("TM_HAVOK_RESET_WAIT");
        wait_ms = e ? atoi(e) : 5;
        if (wait_ms < 0) wait_ms = 0;
        fprintf(stderr, "[havok-reset] %s (TM_HAVOK_RESET_WAIT=%d ms)\n", wait_ms ? "on" : "off", wait_ms);
    }
    const uint32_t jq = (uint32_t)ctx->gpr[3];
    const int32_t mode = (int32_t)ctx->gpr[4];
    if (!g_tm_havok_jq.exchange(jq) && getenv("TM_HK_RECORD")) std::thread(tm_hk_recorder).detach();   /* reads the counters every 30 us for as long as the game runs: only when asked */
    struct HkNote { int32_t m; HkNote(int32_t mm) : m(mm) { tm_hk_note(m <= 0 ? "PPU mode<=0 call (reset) begins" : "PPU mode>0 call begins"); }
                    ~HkNote() { tm_hk_note(m <= 0 ? "PPU mode<=0 call ends" : "PPU mode>0 call ends"); } } hk_note(mode);
    /* Only the mode <= 0 change resets; everything else is a plain store. */
    /* The reset this call does (mode <= 0) zeroes the SPU task counters, and is
     * only sound once the SPU tasks of the previous round are gone: one that
     * exits afterwards takes its counts off again and leaves them negative,
     * and a negative idle count stops any worker being started for that queue
     * for the rest of the step -- the main thread then waits on queue 6 for
     * good (dumped as rec[0].running = -5). On the console the tasks are long
     * gone by now; here they can still be finishing. So wait until Havok's
     * taskset has no task left (its enabled bitset, +0x30, is empty), bounded
     * by TM_HAVOK_QUIET_MS (default 100; 0 = off). */
    if (mode <= 0 && (int32_t)vm_read32(jq + 0x78) != mode) {
        static int quiet_ms = -1;
        if (quiet_ms < 0) { const char* e = getenv("TM_HAVOK_QUIET_MS"); quiet_ms = e ? atoi(e) : 100; if (quiet_ms < 0) quiet_ms = 0; }
        const uint32_t ts = g_tm_havok_taskset.load(std::memory_order_relaxed);
        if (quiet_ms && ts) {
            auto live = [ts]() { return (vm_read64(ts + 0x30) | vm_read64(ts + 0x38)) != 0; };
            static std::atomic<uint64_t> n_calls{0}, n_waited{0}, n_timeout{0}, us_total{0};
            const uint64_t t0 = tm_now_ns();
            bool waited = false, timed_out = false;
            while (live()) {
                waited = true;
                if (tm_now_ns() - t0 > (uint64_t)quiet_ms * 1000000ull) { timed_out = true; break; }
                std::this_thread::sleep_for(std::chrono::microseconds(20));
            }
            const uint64_t n = ++n_calls;
            if (waited) { ++n_waited; us_total += (tm_now_ns() - t0) / 1000; }
            if (timed_out && n_timeout++ < 6)
                fprintf(stderr, "[havok-quiet] tasks still live after %d ms (enabled=%016llX %016llX)\n", quiet_ms,
                        (unsigned long long)vm_read64(ts + 0x30), (unsigned long long)vm_read64(ts + 0x38));
            if (n == 50 || (n % 2000) == 0)
                fprintf(stderr, "[havok-quiet] %llu resets, %llu had to wait (%.0f us on average), %llu timed out\n",
                        (unsigned long long)n, (unsigned long long)n_waited.load(),
                        n_waited.load() ? (double)us_total.load() / (double)n_waited.load() : 0.0,
                        (unsigned long long)n_timeout.load());
        }
    }
    if (!wait_ms || mode > 0 || (int32_t)vm_read32(jq + 0x78) == mode) { TM_FN_HK_JQ_RESET_LIFTED(ctx); return; }

    enum { NT = 0x13 };
    const uint32_t blk = vm_read32(jq + 0x30);
    auto quiet = [blk]() {
        if ((int32_t)vm_read32(blk + 0x34) > 0) return false;
        for (uint32_t t = 0; t < NT; t++)
            if ((int32_t)vm_read32(blk + 0x50 + 0x30 * t) > 0) return false;
        return true;
    };
    const auto t0 = std::chrono::steady_clock::now();
    const auto deadline = t0 + std::chrono::milliseconds(wait_ms);
    while (!quiet() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::microseconds(50));
    const long waited_us = (long)std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - t0).count();

    const uint64_t lr = ctx->lr, r2 = ctx->gpr[2], r4 = ctx->gpr[4];
    const uint32_t cr = ctx->cr;
    tm_jq_lock(ctx, jq);
    int32_t n34 = (int32_t)vm_read32(blk + 0x34), run[NT], idl[NT];
    bool live = n34 > 0;
    for (uint32_t t = 0; t < NT; t++) {
        run[t] = (int32_t)vm_read32(blk + 0x40 + 0x30 * t);
        idl[t] = (int32_t)vm_read32(blk + 0x50 + 0x30 * t);
        if (idl[t] > 0) live = true;
    }
    ctx->gpr[3] = jq; ctx->gpr[4] = r4;
    tm_guest_call(ctx, TM_FN_HK_JQ_RESET_LIFTED, lr);
    const uint64_t ret = ctx->gpr[3];
    if (live) {
        int32_t keep34 = n34 > 0 ? n34 : 0, sum = 0;
        for (uint32_t t = 0; t < NT; t++) {
            const int32_t i = idl[t] > 0 ? idl[t] : 0;
            const int32_t r = run[t] > i ? run[t] : i;
            vm_write32(blk + 0x50 + 0x30 * t, (uint32_t)i);
            vm_write32(blk + 0x40 + 0x30 * t, (uint32_t)r);
            sum += i;
        }
        if (keep34 < sum) keep34 = sum;
        vm_write32(blk + 0x34, (uint32_t)keep34);
    }
    tm_jq_unlock(ctx, jq);
    ctx->gpr[3] = ret; ctx->gpr[2] = r2; ctx->cr = cr; ctx->lr = lr;

    static unsigned n_all = 0, n_live = 0;
    n_all++;
    if (live && ++n_live <= 8)
        fprintf(stderr, "[havok-reset] reset %u: tasks alive after %ld us, counts kept: +34=%d "
                        "run[0]=%d idle[0]=%d run[1]=%d idle[1]=%d\n",
                n_all, waited_us, n34, run[0], idl[0], run[1], idl[1]);
    if (n_all == 1 || (n_all & 1023) == 0)
        fprintf(stderr, "[havok-reset] %u reset(s), %u with live tasks (last wait %ld us)\n",
                n_all, n_live, waited_us);
}
extern "C" void ppu_dump_guest_stack(ppu_context* ctx, const char* tag);
extern ppu_context* g_tm_main_ctx;
#include <atomic>
#include <chrono>
/* [jq-stat]: where a frame's time goes in the job system (printed every 5 s). */
static std::atomic<uint64_t> s_st_jobs{0}, s_st_job_ns{0}, s_st_wait_ns{0}, s_st_syncs{0}, s_st_sync_ns{0}, s_st_pushes{0};
/* The same, per job binary (its guest address and size name it): which
 * programs the post-FX and geometry time goes to. */
struct TmJqBinStat { std::atomic<uint32_t> bin{0}; std::atomic<uint32_t> size{0}; std::atomic<uint64_t> n{0}, ns{0}; };
static TmJqBinStat s_st_bin[64];
static void tm_jq_bin_note(uint32_t bin, uint32_t size, uint64_t ns)
{
    for (auto& e : s_st_bin) {
        uint32_t cur = e.bin.load(std::memory_order_relaxed);
        if (!cur) { uint32_t zero = 0; if (e.bin.compare_exchange_strong(zero, bin)) { e.size = size; cur = bin; } else cur = e.bin.load(); }
        if (cur == bin) { e.n.fetch_add(1, std::memory_order_relaxed); e.ns.fetch_add(ns, std::memory_order_relaxed); return; }
    }
}
static inline uint64_t tm_now_ns(void)
{
    return (uint64_t)std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}
extern "C" uint32_t cellGcm_flip_request_count(void);
extern "C" void tm_jq_stuck_dump(void);
extern "C" void tm_pool_tick(void)
{
    { extern volatile long g_tm_frame_upd;
      static long last = -1; static uint64_t since = 0; static int dumped = 0, healthy = 0;
      const uint64_t now = tm_now_ns(); const long f = g_tm_frame_upd;
      if (f != last) { last = f; since = now; dumped = 0;
          if (!healthy && f >= 60) { healthy = 1; tm_havok_dump("healthy sample at match frame 60"); } }
      else if (f > 0 && !dumped && now - since > 4000000000ull) { dumped = 1; tm_havok_dump("match frame stuck for 4 s"); tm_jq_stuck_dump(); } }
    { static uint64_t next = 0, pj = 0, pjn = 0, pw = 0, ps = 0, psn = 0, pp = 0; static uint32_t pf = 0;
      const uint64_t now = tm_now_ns();
      if (!next) next = now + 5000000000ull;
      if (now >= next) {
          next = now + 5000000000ull;
          const uint64_t j = s_st_jobs.load(), jn = s_st_job_ns.load(), w = s_st_wait_ns.load(),
                         sy = s_st_syncs.load(), sn = s_st_sync_ns.load(), pu = s_st_pushes.load();
          const uint32_t f = cellGcm_flip_request_count();
          const double fr = (double)(f - pf ? f - pf : 1);
          if (j != pj)
              fprintf(stderr, "[jq-stat] per frame: %.0f jobs, %.1f ms job run time (%.0f us/job), "
                              "%.0f syncs blocking %.1f ms, %.0f pushes; workers idle %.1f ms; %.1f fps\n",
                      (j - pj) / fr, (jn - pjn) / fr / 1e6, (j - pj) ? (jn - pjn) / 1e3 / (double)(j - pj) : 0.0,
                      (sy - ps) / fr, (sn - psn) / fr / 1e6, (pu - pp) / fr, (w - pw) / fr / 1e6, fr / 5.0);
          if (j != pj) {      /* the binaries the time went to, since the last line */
              static uint64_t pn[64], pns[64];
              struct Row { uint32_t bin, size; uint64_t n, ns; } rows[64]; int nr = 0;
              for (int i = 0; i < 64; i++) {
                  const uint32_t b = s_st_bin[i].bin.load(); if (!b) break;
                  const uint64_t n = s_st_bin[i].n.load(), ns = s_st_bin[i].ns.load();
                  if (n != pn[i]) rows[nr++] = { b, s_st_bin[i].size.load(), n - pn[i], ns - pns[i] };
                  pn[i] = n; pns[i] = ns;
              }
              std::sort(rows, rows + nr, [](const Row& a, const Row& b) { return a.ns > b.ns; });
              fprintf(stderr, "[jq-stat] by binary (ms per frame, jobs per frame, us per job):");
              for (int i = 0; i < nr && i < 10; i++)
                  fprintf(stderr, " 0x%08X/%u: %.1f ms, %.0f, %.0f us;", rows[i].bin, rows[i].size,
                          rows[i].ns / fr / 1e6, rows[i].n / fr, rows[i].ns / 1e3 / (double)rows[i].n);
              fprintf(stderr, "\n");
          }
          pj = j; pjn = jn; pw = w; ps = sy; psn = sn; pp = pu; pf = f;
      } }
    /* SPURS would schedule a task an SPU created as soon as it is ready; our
     * scheduler only looks on task exit. Poll the Taskset2s every ~20 ms. */
    { static auto nx = std::chrono::steady_clock::now();
      if (std::chrono::steady_clock::now() >= nx) { nx += std::chrono::milliseconds(20);
          for (int i = 0; i < g_ntasksets; i++) spu_taskset_start_pending(g_tasksets[i]); } }
    /* TEMP TM_MAINSTACK=1: main thread's guest stack every ~30 s. */
    { static int on = -1; if (on < 0) on = getenv("TM_MAINSTACK") ? 1 : 0;
      static auto next = std::chrono::steady_clock::now();
      if (on && g_tm_main_ctx && std::chrono::steady_clock::now() >= next) {
          next += std::chrono::seconds(atoi(getenv("TM_MAINSTACK")) > 1 ? atoi(getenv("TM_MAINSTACK")) : 10); { extern volatile long g_tm_players_upd, g_tm_frame_upd; fprintf(stderr, "[upd] players=%ld frame=%ld\n", g_tm_players_upd, g_tm_frame_upd); } fprintf(stderr, "[query-count] %u\n", vm_read32(TM_ADDR_QUERY_COUNT)); { uint32_t sp = (uint32_t)g_tm_main_ctx->gpr[1]; fprintf(stderr, "[mainchain] lr=0x%08X", (uint32_t)g_tm_main_ctx->lr); for (int i = 0; i < 40 && sp > 0x01000000u && sp < 0x40000000u; i++) { const uint32_t nsp = vm_read32(sp + 4); if (nsp <= sp) break; fprintf(stderr, " %08X", vm_read32(nsp + 0x14)); sp = nsp; } fprintf(stderr, "\n"); } ppu_dump_guest_stack(g_tm_main_ctx, "main"); { if (g_tm_postfx_ctx) { uint32_t sp = (uint32_t)g_tm_postfx_ctx->gpr[1]; fprintf(stderr, "[postfxchain] lr=0x%08X", (uint32_t)g_tm_postfx_ctx->lr); for (int i = 0; i < 40 && sp > 0x01000000u && sp < 0x40000000u; i++) { const uint32_t nsp = vm_read32(sp + 4); if (nsp <= sp) break; fprintf(stderr, " %08X", vm_read32(nsp + 0x14)); sp = nsp; } fprintf(stderr, "\n"); } } const ppu_context* m = g_tm_main_ctx; fprintf(stderr, "[main-fpr] f14=%g f18=%g f25=%g f13=%g f30=%g f31=%g\n", m->fpr[14], m->fpr[18], m->fpr[25], m->fpr[13], m->fpr[30], m->fpr[31]); } }
    static uint32_t last = 0; static int n = 0;
    if (!vm_base) return;
    /* TEMP TM_TS2DUMP=<taskset ea>: every ~20 s, the 128 task_exit_code states
     * (byte14:byte15) and the taskset enabled/running bitsets. */
    { static uint32_t ts = 1; if (ts == 1) { const char* e = getenv("TM_TS2DUMP"); ts = e ? (uint32_t)strtoul(e, nullptr, 16) : 0; }
      static auto nx = std::chrono::steady_clock::now();
      if (ts && g_ntasksets) ts = g_tasksets[g_ntasksets - 1];   /* the newest Taskset2 */
      if (ts && std::chrono::steady_clock::now() >= nx) { nx += std::chrono::seconds(20);
          char b[128 * 3 + 1]; int p = 0;
          for (uint32_t t = 0; t < 64; t++) { const uint32_t e = ts + 0x1980 + 16 * t;
              p += snprintf(b + p, sizeof b - p, "%X%X ", vm_read8(e + 14) & 15, vm_read8(e + 15)); }
          fprintf(stderr, "[ts2] run=%08X rdy=%08X pnd=%08X ena=%08X sig=%08X wait=%08X | ti1: %08X %08X %08X %08X %08X %08X exit:%.48s\n",
                  vm_read32(ts + 0x00), vm_read32(ts + 0x10), vm_read32(ts + 0x20), vm_read32(ts + 0x30), vm_read32(ts + 0x40), vm_read32(ts + 0x50),
                  vm_read32(ts + 0x80 + 0x30), vm_read32(ts + 0x84 + 0x30), vm_read32(ts + 0x90 + 0x30), vm_read32(ts + 0x94 + 0x30), vm_read32(ts + 0x98 + 0x30), vm_read32(ts + 0x9C + 0x30), b); } }
    /* TEMP TM_GUARD: log when the first words of the guarded range change. */
    { static uint32_t g = 1; if (g == 1) { const char* e = getenv("TM_GUARD"); g = e ? (uint32_t)strtoul(e, nullptr, 16) : 0; }
      static uint32_t prev[8]; static int k = 0;
      if (g && k < 60) { uint32_t cur[8]; for (int i = 0; i < 8; i++) cur[i] = vm_read32(g + 0x1A80 + 4 * i);
          if (memcmp(cur, prev, sizeof cur)) { k++; memcpy(prev, cur, sizeof cur);
              fprintf(stderr, "[guard-mem] 0x%08X: %08X %08X %08X %08X %08X %08X %08X %08X\n", g + 0x1A80,
                      cur[0], cur[1], cur[2], cur[3], cur[4], cur[5], cur[6], cur[7]); } } }
    /* TEMP TM_PEEK=<ea>: log the 32 bytes at ea whenever they change. */
    { static uint32_t g = 1; if (g == 1) { const char* e = getenv("TM_PEEK"); g = e ? (uint32_t)strtoul(e, nullptr, 16) : 0; }
      static uint32_t prev[8]; static int k = 0;
      if (g && k < 300) { uint32_t cur[8]; for (int i = 0; i < 8; i++) cur[i] = vm_read32(g + 4 * i);
          if (memcmp(cur, prev, sizeof cur)) { k++; memcpy(prev, cur, sizeof cur);
              fprintf(stderr, "[peek] 0x%08X: %08X %08X %08X %08X %08X %08X %08X %08X\n", g,
                      cur[0], cur[1], cur[2], cur[3], cur[4], cur[5], cur[6], cur[7]); } } }
    if (!TM_ADDR_POOL_COUNTER) return;   /* 1.06: the old pool probe is not ported (docs/migration106 B5) */
    const uint32_t v = vm_read32(TM_ADDR_POOL_COUNTER);
    if (v != last && n++ < 40) { char b[48]; snprintf(b, sizeof b, "change %08X->%08X", last, v); tm_pool_dump(b); }
    last = v;
}

/* The scoreboard's "Sorry, You Lose" blink (func_00468340; tools/post_lift.py BLINK_HOOK, and the same
 * call by hand in tmrs/recomp/ppu_022 rf_00468340): the text is shown while ((int)ticks & 31) >= 15,
 * ticks being the frame clock's game time at 0x017B0D64 -- at least 2 a frame (the 30 fps written in),
 * so it blinked every 0.06-0.10 s here against the console's 0.53 s. Found 2026-12-20 with the
 * blinkscan + write-trace probes (boot_main.cpp): the text widget's flag word flips bit 2 every 16
 * ticks, written by func_005BCC98 / func_005BCCC0 called from here. f1 (just read from 0x017B0D64)
 * becomes ticks of real time, 60 a second; nothing else in the function reads it. The global clock
 * keeps its 2-tick minimum (physics). TM_UI_BLINK=0: the title's ticks. */
static bool tm_ui_blink_ticks(double* out)
{
    static int on = -1; if (on < 0) { const char* e = getenv("TM_UI_BLINK"); on = !(e && *e == '0'); }
    if (!on) return false;
    static const uint64_t t0 = tm_now_ns();
    const double ticks = (double)(tm_now_ns() - t0) * 60e-9;
    *out = (double)(float)fmod(ticks, 1048576.0);   /* 2^20: a whole number of blink periods, inside float precision */
    return true;
}
/* MEASUREMENT (2026-12-21, map 2: the car's position turned NaN in 4 of 6 long drives, none with TM_UI_BLINK=0
 * so far): which of the 30 sites is not a picture-only blink. Sites are told apart by the host return address
 * (offset in the exe; tools: twistedmetal.map). TM_UI_BLINK_SITES=1 logs each site once, with its call count
 * every ~20 s; TM_UI_BLINK_SKIP=<hex offset>[,...] gives those sites the title's own ticks; TM_UI_BLINK_ONLY=...
 * gives real time to those sites only. */
#include <intrin.h>
extern "C" char __ImageBase;   /* the exe's load address (linker-provided) */
static bool tm_ui_blink_site_ok(uintptr_t ra)
{
    static int init; static uint64_t skip[32], only[32]; static int nskip, nonly, log_on;
    static uintptr_t base;
    if (!init) {
        init = 1; base = (uintptr_t)&__ImageBase; log_on = getenv("TM_UI_BLINK_SITES") != NULL;
        auto parse = [](const char* e, uint64_t* a, int& n) { while (e && *e && n < 32) { char* end; uint64_t v = strtoull(e, &end, 16); if (end == e) break; a[n++] = v; e = *end == ',' ? end + 1 : end; } };
        parse(getenv("TM_UI_BLINK_SKIP"), skip, nskip); parse(getenv("TM_UI_BLINK_ONLY"), only, nonly);
    }
    const uint64_t off = (uint64_t)(ra - base);
    if (log_on) {
        static uint64_t seen[64]; static long cnt[64]; static int ns; static uint64_t last;
        int k = 0; for (; k < ns; k++) if (seen[k] == off) break;
        if (k == ns && ns < 64) { static std::mutex m; std::lock_guard<std::mutex> lk(m); if (k == ns) { seen[ns] = off; ns++;
            fprintf(stderr, "[blink-site] new site exe+0x%llX\n", (unsigned long long)off); } }
        if (k < 64) cnt[k]++;
        const uint64_t now = tm_now_ns();
        if (now - last > 20000000000ull) { last = now; fprintf(stderr, "[blink-site] calls:");
            for (int i = 0; i < ns; i++) fprintf(stderr, " %llX=%ld", (unsigned long long)seen[i], cnt[i]); fputc(10, stderr); }
    }
    for (int i = 0; i < nskip; i++) if (skip[i] == off) return false;
    if (nonly) { for (int i = 0; i < nonly; i++) if (only[i] == off) return true; return false; }
    return true;
}
void tm_ui_blink_clock(ppu_context* ctx) { double t; if (tm_ui_blink_site_ok((uintptr_t)_ReturnAddress()) && tm_ui_blink_ticks(&t)) ctx->fpr[1] = t; }
/* The same for the other blinks of that form ((int)ticks & 2m-1 against m-1: HUD flashers; post_lift.py
 * blink_sites, tools/blink_rust.py for generated crates): 29 more sites, the ticks in f1 or f2. */
void tm_ui_blink_clock_f2(ppu_context* ctx) { double t; if (tm_ui_blink_site_ok((uintptr_t)_ReturnAddress()) && tm_ui_blink_ticks(&t)) ctx->fpr[2] = t; }

/* Called from the guarded time-of-impact loop heads (tools/post_lift.py,
 * TOI_GUARD) when t + dt vs tEnd compares unordered: name the NaN operand. */
void tm_toi_nan(ppu_context* ctx)
{
    static int n = 0;
    if (n++ < 8) {
        fprintf(stderr, "[toi-nan] t=%g dt=%g tEnd=%g lr=0x%08X\n",
                ctx->fpr[25], ctx->fpr[18], ctx->fpr[14], (uint32_t)ctx->lr);
        fflush(stderr);
    }
}

/* TEMP diag: game frame progress, printed with TM_MAINSTACK. */
volatile long g_tm_players_upd, g_tm_frame_upd;
/* TM_AB's phase (tm_ab_frame below): outside TM_US_ADDRESS_HOOKS because boot_main.cpp reads it for
 * every title; titles without the frame hook stay in phase 0. */
static std::atomic<int> s_ab_phase{0};
extern "C" int tm_ab_phase(void) { return s_ab_phase.load(std::memory_order_relaxed); }
/* Three fast forms of spu_0008 made before 2026-12-23 hand back a register wrong that their callers still use, and
 * stay with the lifted code: 180C0 loses r85 (the stereo MP3 player counts its channels in it: of a song in four
 * channels only the rear pair was heard), 04ED0 loses r85 (a filter's settings then went to an address made of one of
 * its coefficients: the mixer's class table overwritten, no sound till the end), 16940 loses r80. Files made since
 * then (tools\audio_regions.py) answer this question with 1: a question and no word, because the players' program reaches the
 * game's file through functions only (tm_gamefile.h; a word of the file reads 0 there). TM_AUDIO_REGIONS_LOST=1: as before. */
extern "C" { int tm_audio_regions_made(void); int tm_audio_regions_made_not(void) { return 0; } }
#pragma comment(linker, "/alternatename:tm_audio_regions_made=tm_audio_regions_made_not")
/* TM_AUDIO_REGIONS (2026-12-20, experiment; default 0): the audio mixer's SPU images compiled as regions
 * (tools\audio_regions.py) run when 1; =ab: in TM_AB's setting 1 only. Read by every hook of those
 * images. Once before (regions_jobs.py TM_REGIONS_AUDIO=1) the mixer stopped with its regions on. */
extern "C" int tm_audio_regions_on(const char* img, unsigned addr)
{
    static int m = -1; static const char* only; static unsigned lo, hi = 0xFFFFFFFFu;
    /* DEFAULT 1 since 2026-12-20: level 3, in-run A/B, late audio blocks 670 (18 past the 40 ms
     * grace) with the lifted mixer against 40 (0) with regions; 6 min with regions on: 0 dropouts,
     * 1 click in the recording; mean frame time -1.3%. TM_AUDIO_REGIONS=0 goes back. */
    if (m < 0) { const char* e = getenv("TM_AUDIO_REGIONS"); m = !e ? 1 : e[0] == 'a' ? 2 : atoi(e) != 0;
                 only = getenv("TM_AUDIO_REGIONS_IMG");   /* e.g. spu_0008,spu_0009: only these images */
                 if (const char* l = getenv("TM_AUDIO_REGIONS_LO")) lo = (unsigned)strtoul(l, nullptr, 16);   /* bisecting: */
                 if (const char* h = getenv("TM_AUDIO_REGIONS_HI")) hi = (unsigned)strtoul(h, nullptr, 16);   /* [lo, hi) only */
                 fprintf(stderr, "[audio] mixer SPU code as regions: %s (TM_AUDIO_REGIONS)%s%s, addresses %05X..%05X\n", m == 2 ? "A/B" : m ? "on" : "off",
                         only ? ", images " : "", only ? only : "", lo, hi); }
    if (!m) return 0;
    if (only && !strstr(only, img)) return 0;
    if (addr < lo || addr >= hi) return 0;
    static const bool lost = !tm_audio_regions_made() && !(getenv("TM_AUDIO_REGIONS_LOST") && atoi(getenv("TM_AUDIO_REGIONS_LOST")));
    if (lost && (addr == 0x180C0 || addr == 0x04ED0 || addr == 0x16940) && !strcmp(img, "spu_0008")) return 0;
    /* Regions around a call into a function that toggles SPU interrupts are not hooked at all
     * (tools\audio_regions.py): each of those silenced the mixer (bisected: spu_0008 0x0BC38,
     * spu_0006 0x0FBA8). TM_AUDIO_REGIONS_SKIP=<hex,...> leaves more to the lifted code. */
    { static unsigned skip[16]; static int ns = -1;
      if (ns < 0) { ns = 0;
          if (const char* sk = getenv("TM_AUDIO_REGIONS_SKIP")) for (const char* p = sk; *p && ns < 16; ) {
              char* end; const unsigned v = (unsigned)strtoul(p, &end, 16); if (end == p) break; skip[ns++] = v; p = *end == ',' ? end + 1 : end; } }
      for (int i = 0; i < ns; i++) if (skip[i] == addr) return 0; }
    return m == 2 ? tm_ab_phase() : 1;
}
/* per-frame hooks (docs/migration106 A19): players update and frame update, by version (src/tm_addr_*.h) */
void TM_FN_PLAYERS_UPD_LIFTED(ppu_context* ctx);
extern "C" void rsx_live_draw_playing(void);
void TM_FN_PLAYERS_UPD(ppu_context* ctx) 
{
    g_tm_players_upd++; rsx_live_draw_playing();
    tm_mouse_players(); tm_pad_feel_frame(ctx); tm_last_match_frame(ctx);
    TM_FN_PLAYERS_UPD_LIFTED(ctx);
}
void TM_FN_FRAME_UPD_LIFTED(ppu_context* ctx);
/* TM_AB=<frames>: two settings of an experiment in turn, <frames> match frames each (default 240),
 * and the frame time under each. Runs of a match never show the same scene twice (where the car
 * starts, where the others drive), so two runs cannot be compared to a few percent; two settings
 * alternating every couple of seconds in ONE run can. tm_ab_phase() is 0 or 1 (always 0 when off);
 * whatever is under test reads it. The first 40 frames after each switch are left out. A line every
 * 8 switches: the median and mean frame time of each setting since the start. */
static void tm_ab_frame(void)
{
    static int period = -1;
    if (period < 0) { const char* e = getenv("TM_AB"); period = e ? (atoi(e) > 60 ? atoi(e) : 240) : 0; }
    if (!period) return;
    /* ab_beat.txt in the run folder, rewritten every 128 match frames: tools\ab_drive.ps1 screenshots the
     * window (to spot the scoreboard) only once it goes stale. A PrintWindow capture every step made a
     * 25-40 ms hitch every ~2.5 s in every A/B run (2026-12-20). */
    { static unsigned nb; if ((++nb & 127u) == 0) if (FILE* f = fopen("ab_beat.txt", "w")) { fprintf(f, "%u\n", nb); fclose(f); } }
    static uint64_t last = 0; static int in_phase = 0, flips = 0;
    static uint32_t hist[2][800]; static uint64_t sum[2], cnt[2];
    const uint64_t now = tm_now_ns();
    const int ph = s_ab_phase.load(std::memory_order_relaxed);
    /* Only frames of a running match count: loading screens (no player update since the last frame)
     * are long and land in whichever setting is on, which said more about the loading than the
     * setting (2026-12-20). */
    static long last_pu = 0; const long pu = g_tm_players_upd; const bool live = pu != last_pu; last_pu = pu;
    static uint64_t nlong[2];
    if (last && in_phase >= 40 && live) {
        const uint64_t dt = now - last;
        /* a frame over 2 s is a blocking load (a new match after the scoreboard: the game's
         * frame hook does not run while it loads), not a frame of the setting: counted apart */
        if (dt > 2000000000ull) nlong[ph]++;
        else {
        uint64_t bin = dt / 50000u; if (bin > 799) bin = 799;       /* 50 us bins up to 40 ms */
        hist[ph][bin]++; sum[ph] += dt; cnt[ph]++;
        }
    }
    last = now;
    if (++in_phase >= period) {
        in_phase = 0; s_ab_phase.store(ph ^ 1, std::memory_order_relaxed);
        if (const uint64_t t = ps3_ft_now_if_on()) ps3_ft_span_ext(25 /* PS3_FT_AB_PHASE */, 0, 0x100u, (uint32_t)(ph ^ 1), t, t);
        if ((++flips & 7) == 0) {   /* every 8 switches: a scorecard run makes about 16 */
            double med[2] = { 0, 0 };
            for (int p = 0; p < 2; p++) { uint64_t acc = 0; for (int b = 0; b < 800; b++) { acc += hist[p][b]; if (acc * 2 >= cnt[p]) { med[p] = (b + 0.5) * 0.05; break; } } }
            fprintf(stderr, "[ab] setting 0: median %.2f ms, mean %.3f ms (%llu frames) | setting 1: median %.2f ms, mean %.3f ms (%llu frames) | 1 against 0: %+.1f%% mean frame time\n",
                    med[0], cnt[0] ? sum[0] / 1e6 / (double)cnt[0] : 0.0, (unsigned long long)cnt[0],
                    med[1], cnt[1] ? sum[1] / 1e6 / (double)cnt[1] : 0.0, (unsigned long long)cnt[1],
                    (cnt[0] && cnt[1]) ? 100.0 * ((double)sum[1] / (double)cnt[1] / ((double)sum[0] / (double)cnt[0]) - 1.0) : 0.0);
            /* the slow end too (2026-12-20): 99th percentile, frames over 16.7 ms, loads left out */
            double p99[2] = { 0, 0 }; uint64_t o16[2] = { 0, 0 };
            for (int p = 0; p < 2; p++) { uint64_t acc = 0; bool got = false;
                for (int b = 0; b < 800; b++) { acc += hist[p][b]; if (b >= 334) o16[p] += hist[p][b];
                    if (!got && acc * 100 >= cnt[p] * 99) { p99[p] = (b + 0.5) * 0.05; got = true; } } }
            fprintf(stderr, "[ab-tail] setting 0: p99 %.2f ms, %llu frames over 16.7 ms | setting 1: p99 %.2f ms, %llu over 16.7 ms | loads left out: %llu / %llu\n",
                    p99[0], (unsigned long long)o16[0], p99[1], (unsigned long long)o16[1],
                    (unsigned long long)nlong[0], (unsigned long long)nlong[1]);
        }
    }
}
extern "C" void tm_spike_frame(void);   /* boot_main.cpp, TM_SPIKESTACK */
extern "C" void tm_cpu_this_thread(void);
/* measurement: objects the scene interpreter took this game frame, how many were in view, and the
 * draw-mesh opcodes run (tm_native) -- a PS3_FT_GAME_FRAME instant once a game frame */
static unsigned g_scene_calls, g_scene_visible;
extern "C" unsigned tm_native_take_drawmesh_count(void);
extern "C" unsigned tm_native_take_drawmesh_count_absent(void) { return 0; }
#pragma comment(linker, "/alternatename:tm_native_take_drawmesh_count=tm_native_take_drawmesh_count_absent")
/* TEST (2026-12-21, the physics collapse): TM_STALL_AT=<match frame>:<ms>[,...] sleeps the game thread once at
 * that match frame -- a stand-in for a load or shader hitch, to see whether one long frame starts the collapse. */
static void tm_stall_at(unsigned frame)
{
    static int n = -1; static unsigned at[8], ms[8];
    if (n < 0) { n = 0; if (const char* e = getenv("TM_STALL_AT")) while (*e && n < 8) {
        char* q; at[n] = (unsigned)strtoul(e, &q, 10); if (*q != ':') break; ms[n] = (unsigned)strtoul(q + 1, &q, 10); n++;
        e = (*q == ',') ? q + 1 : q; } }
    for (int i = 0; i < n; i++) if (at[i] == frame) {
        fprintf(stderr, "[stall] TM_STALL_AT: game thread sleeps %u ms at match frame %u\n", ms[i], frame);
        std::this_thread::sleep_for(std::chrono::milliseconds(ms[i])); }
}
void TM_FN_FRAME_UPD(ppu_context* ctx)
{
    g_tm_frame_upd++; tm_ab_frame(); tm_cpu_this_thread(); tm_spike_frame(); tm_balance_match(); tm_stall_at(g_tm_frame_upd);
    {   const unsigned mesh = tm_native_take_drawmesh_count();
        if (const uint64_t t = ps3_ft_now_if_on())
            { ps3_ft_span_ext(22 /* PS3_FT_GAME_FRAME */, (uint32_t)ctx->thread_id, g_scene_calls,
                              (g_scene_visible & 0xFFFFu) | ((mesh > 0xFFFFu ? 0xFFFFu : mesh) << 16), t, t);
              ps3_ft_cpu_share((uint32_t)ctx->thread_id, nullptr, nullptr); }
        g_scene_calls = g_scene_visible = 0; }
    TM_FN_FRAME_UPD_LIFTED(ctx); tm_cage_updated();
}

/* The scene-draw interpreter (every drawn object's byte-code program: matrix stack, culling,
 * repeat blocks, draw handlers) in native Rust: tmrs/crates/tm_native (1.06: tmrs106/crates/tm_native, the same code at the 1.06 addresses). TM_NATIVE_SCENE=0 runs
 * the lifted function, =2 checks the native set-up and culling against it, =3 runs native and
 * checks every native opcode against its lifted handler, =ab alternates with the lifted one
 * (TM_AB). A build without the Rust crate (the C++ reference build) gets the stub. */
extern "C" int tm_native_scene_draw(ppu_context* ctx, int mode);
extern "C" int tm_native_scene_draw_absent(ppu_context*, int) { return 0; }
#pragma comment(linker, "/alternatename:tm_native_scene_draw=tm_native_scene_draw_absent")
void TM_FN_SCENE_INTERP_LIFTED(ppu_context* ctx);
/* Is the thing to draw (r3) one? Each begins with 0401, and its program (from +0xC on, as far as +0xC says) with one of the 29 commands. A thing whose memory has been given to somebody else has neither: the
 * interpreter would call rubbish for ever, and every player who has it in view would be out of the match. It is left out, and the log says what stands there. */
static bool scene_thing_whole(uint32_t thing)
{
    const uint32_t program = thing + 0xCu + vm_read32(thing + 0xCu), first = vm_read8(program); const bool good = first <= 0x1Cu; if (good && vm_read16(thing) == 0x0401u) return true;
    static uint32_t bad, odd; uint32_t& n = good ? odd : bad;
    if (++n <= 12 || (n & (n - 1)) == 0) { fprintf(stderr, "[scene] %s at 0x%08X (%u times): %08X %08X %08X %08X, its program at 0x%08X begins with %02X\n", good ? "an unusual thing to draw" : "a broken thing is left out", thing, n,
        vm_read32(thing), vm_read32(thing + 4), vm_read32(thing + 8), vm_read32(thing + 12), program, first); fflush(stderr); }
    return good;
}
void TM_FN_SCENE_INTERP(ppu_context* ctx)
{
    static int mode = -2;
    if (mode == -2) {
        const char* e = getenv("TM_NATIVE_SCENE");
        mode = !e ? 1 : !strcmp(e, "ab") ? -1 : atoi(e);
        fprintf(stderr, "[native-scene] TM_NATIVE_SCENE=%s\n", e ? e : "1 (default)");
    }
    const int md = mode == -1 ? (tm_ab_phase() ? 1 : 0) : mode;
    g_scene_calls++;
    if (!scene_thing_whole((uint32_t)ctx->gpr[3])) { ctx->gpr[3] = 0; return; }
    if (!(md > 0 && tm_native_scene_draw(ctx, md))) TM_FN_SCENE_INTERP_LIFTED(ctx);
    if ((uint32_t)ctx->gpr[3] != 0) g_scene_visible++;
}

/* TEMP diag: segment raycast loop in func_00630150 -- t (v28) += step (v27)
 * until t >= tmax (v26). Report the lanes once the loop has clearly run away. */
void tm_seg_probe(ppu_context* ctx)
{
    static long n = 0;
    if (++n != 1000000 && n != 1000001) return;
    float t[4], st[4], mx[4];
    for (int i = 0; i < 4; i++) {
        uint32_t a, b, c;
        memcpy(&a, (uint8_t*)&ctx->vr[28] + 4 * i, 4); a = __builtin_bswap32(a); memcpy(&t[i], &a, 4);
        memcpy(&b, (uint8_t*)&ctx->vr[27] + 4 * i, 4); b = __builtin_bswap32(b); memcpy(&st[i], &b, 4);
        memcpy(&c, (uint8_t*)&ctx->vr[26] + 4 * i, 4); c = __builtin_bswap32(c); memcpy(&mx[i], &c, 4);
    }
    fprintf(stderr, "[seg] iter=%ld t=(%g %g %g %g) step=(%g %g %g %g) tmax=(%g %g %g %g) cr=0x%08X\n",
            n, t[0], t[1], t[2], t[3], st[0], st[1], st[2], st[3], mx[0], mx[1], mx[2], mx[3], (uint32_t)ctx->cr);
}

/* ---------------------------------------------------------------------------
 * SPURS JobQueue (cellSpursJq). Every import of the library was a fake, so the
 * jobs the title pushes -- its visibility culling among them -- never ran: the
 * cull job's completion counter (0x019307D0) never cleared and every object's
 * visibility byte stayed 0, so the match drew no world at all.
 *
 * From the call site at 0x006789A8: push(jq, job, 0x40, tag, 1, 0, 1) hands a
 * 64-byte CellSpursJob64; sync(jq, 1 << tag, 1) runs before a tag is reused.
 * Jobs run on a pool of host workers standing in for the SPUs (binary staged
 * at LS 0, cellSpursJobMain2 context); sync waits until every job pushed on
 * the masked tags of that queue has finished. Running them on the pushing PPU
 * thread instead serialised ~1.6 s image jobs into the game's own frame.
 * ponytail: one global FIFO for all queues, 4 workers; no priorities or
 * readiness counts, add them if a title depends on them.
 * ------------------------------------------------------------------------- */
#include <condition_variable>
#include <immintrin.h>   /* _mm_pause: tm_jq_port_try_sync */
#include <deque>
#include <set>
#ifdef _WIN32
#include <process.h>
#define TM_JQ_WORKER_FN static unsigned __stdcall
#define TM_JQ_STACK_RESERVE 0x00010000u   /* STACK_SIZE_PARAM_IS_A_RESERVATION (this file is without windows.h) */
#else
#include <pthread.h>
#define TM_JQ_WORKER_FN static void*
#endif
extern "C" void spurs_job_lean(uint32_t ea_binary, uint32_t data_start);
extern "C" int spu_workload_dispatch_job(const uint8_t* image, uint32_t image_size,
                                         uint32_t job_ea, uint32_t job_desc_size);
struct TmJqItem { uint32_t jq, job, size, tag, bin, bin_size; bool sync; uint64_t t_push; bool any_core; /* an Edge job a worker beyond the six can run (tm_edge_private) */ uint64_t number; /* the how manyth job pushed: tm_edge_give.h */ };
/* TM_JQ_SYNCLOG: the last jobs' life (pushed, started, ended, by which worker), for the sync log. */
struct TmJqRec { uint32_t jq, tag, bin, worker; uint64_t t_push, t_start, t_end; };
static TmJqRec s_jq_rec[128]; static std::atomic<uint32_t> s_jq_rec_n{0};
static std::mutex s_jq_mx;
static std::condition_variable s_jq_cv, s_jq_done;
/* Bumped by every job that ends (with s_jq_done): what PortTrySync spins on (tm_jq_port_try_sync). */
static std::atomic<uint64_t> s_jq_done_seq{0};
extern "C" __declspec(thread) int g_ppu_spin_waits;   /* ps3recomp sys_event.c: set on the game thread (boot_main.cpp) */
static std::deque<TmJqItem> s_jq_q;
static std::map<uint64_t, int> s_jq_pending;      /* (jq << 32 | tag) -> jobs queued or running */
/* MEASUREMENT (2026-12-20, the car paint): TM_JQ_LRLOG=1 -> the first 300 pushes of each job binary and the first
 * 300 syncs from each call site (lr), and the start/end of the jobs those pushes made, in ms (tm_now_ns): the
 * per-frame work uses its share up in the menus, what a match load does stands out. */
static std::set<uint32_t> s_lrlog_jobs;   /* job descriptors whose push was logged, under s_jq_mx */
static bool tm_jq_lrlog_key(uint32_t key)
{
    static int on = -1; if (on < 0) on = getenv("TM_JQ_LRLOG") ? 1 : 0;
    if (!on) return false;
    static std::mutex m; static std::map<uint32_t, int> n; std::lock_guard<std::mutex> lk(m);
    return n[key]++ < 300;
}
static bool tm_jq_lrlog(uint32_t lr) { return tm_jq_lrlog_key(lr | 0x80000000u); }
static double tm_lr_ms(void) { return (double)tm_now_ns() / 1e6; }
static std::map<uint32_t, int> s_jq_running;      /* jq -> jobs a worker is running */
static volatile uint32_t s_jq_cur[32];             /* binary each worker is running, for [jq-stall] */
/* Jobs queued or running, read by the FIFO walker without s_jq_mx. An Edge
 * geometry job fills a self-JUMP hole in the command buffer with a CALL to its
 * ring segment; the walker must not give up on a park while one of them can
 * still do that (ps3recomp's g_gcm_park_hold_hook). */
static std::atomic<int> s_jq_outstanding{0};
static int s_jq_keep_base_free = 0;   /* set once the workers exist (tm_jq_push) */

/* The ring each worker's Edge job writes into (tm_edge_give.h): the address of its state block, 0 between jobs, and the last segment in use when
 * the job began. By ring, 0-5 the SPUs' own and 6-13 the private ones: the state block once it was used, and the highest number of a job that wrote
 * into it (only the one worker that has the ring touches that); by worker: the same before the job it runs now. */
static std::atomic<uint32_t> s_jq_run_state[32], s_jq_run_seg[32], s_edge_ring_seen[14];
static uint64_t s_edge_ring_newest[14], s_jq_number /* under s_jq_mx */; static std::atomic<uint64_t> s_jq_run_newest[32];
static unsigned tm_edge_free_lost(uint32_t hole, uint64_t least, bool* filler);
extern "C" uint32_t cellGcm_walk_state(FILE* f);
extern "C" int (*g_gcm_park_hold_hook)(uint32_t park_io, uint32_t put);
/* The walker has stood at one hole for 50 ms and asks whether to go on waiting (cellGcmSys.c): never in a picture that is on time. */
static int tm_jq_park_hold(uint32_t, uint32_t)
{
    if (s_jq_outstanding.load(std::memory_order_relaxed) <= 0) return 0;
    if (const uint32_t at = cellGcm_walk_state(nullptr)) { bool filler = true; tm_edge_free_lost(at, 0, &filler); return filler; }
    return 1;
}

/* Which jobs write the image the RSX is about to copy back from main memory
 * (ps3recomp's g_gcm_blit_wait_hook, cellGcmSys.c nv3089_wait_jobs).
 *
 * The final picture is composed by post-FX jobs over main-memory copies of
 * the frame's layers, and returns to the RSX through an NV3089 copy that
 * nothing orders after those jobs. Waiting for every job fixed the picture
 * and cost the frame rate (the next frame's Edge jobs are always there). So
 * the binaries that write that range are learned: for its first runs each
 * job binary is bracketed by a sparse checksum of the range, and one whose
 * runs change it at least half the time is a producer. A binary that merely
 * ran beside a producer changes it now and then, not half the time. The wait
 * then covers queued or running jobs of producers -- and of binaries still
 * being learned, so the picture is right from the first frame. */
#define TM_JQ_PROD_MAX 64
#define TM_JQ_PROD_LEARN_RUNS 24u
struct TmJqProd { uint32_t bin, runs, changed; int state; };   /* 0 learning, 1 producer, 2 not */
static TmJqProd s_jq_prod[TM_JQ_PROD_MAX];                     /* under s_jq_mx */
static int s_jq_prod_n;
static uint32_t s_jq_run_bin[32];                               /* under s_jq_mx: binary each worker runs */
static TmJqItem s_jq_run_it[32]; static uint64_t s_jq_run_t[32]; /* under s_jq_mx: the whole job and since when, for the report below */
static std::atomic<uint32_t> s_jq_watch_ea{0}, s_jq_watch_end{0};
extern "C" int rsx_live_draw_tm_gpufx(void);
extern "C" float g_ld_tm_vig[2];
static std::atomic<int> s_jq_trace_final{0};   /* TM_JQ_TRACE=2: finished images still to write (tm_jq_blit_wait) */
extern "C" unsigned int cellGcm_flip_request_count(void);

/* Under s_jq_mx. NULL when the table is full: such a binary counts as "not". */
static TmJqProd* tm_jq_prod_find(uint32_t bin, bool add)
{
    for (int i = 0; i < s_jq_prod_n; i++) if (s_jq_prod[i].bin == bin) return &s_jq_prod[i];
    if (!add || s_jq_prod_n >= TM_JQ_PROD_MAX) return nullptr;
    TmJqProd* e = &s_jq_prod[s_jq_prod_n++];
    e->bin = bin; e->runs = 0; e->changed = 0; e->state = 0;
    return e;
}
static uint32_t tm_jq_watch_sum(void)
{
    const uint32_t ea = s_jq_watch_ea.load(std::memory_order_relaxed);
    const uint32_t end = s_jq_watch_end.load(std::memory_order_relaxed);
    uint32_t sum = 0;
    for (uint32_t a = ea & ~3u; a + 4 <= end; a += 1024) sum = sum * 31u + vm_read32(a);
    return sum;
}
static int tm_jq_blit_wait(uint32_t src_ea, uint32_t bytes)
{
    /* The range grows over the strips of one image; a copy from somewhere
     * else starts the learning over. */
    if (bytes && bytes <= (16u << 20)) {
        const uint32_t ea = s_jq_watch_ea.load(std::memory_order_relaxed);
        const uint32_t end = s_jq_watch_end.load(std::memory_order_relaxed);
        const uint32_t lo = ea && ea < src_ea ? ea : src_ea;
        const uint32_t hi = end > src_ea + bytes ? end : src_ea + bytes;
        if (!ea || hi - lo > (16u << 20)) {
            std::lock_guard<std::mutex> lk(s_jq_mx);
            s_jq_watch_ea.store(src_ea, std::memory_order_relaxed);
            s_jq_watch_end.store(src_ea + bytes, std::memory_order_relaxed);
            s_jq_prod_n = 0;
            fprintf(stderr, "[jq-prod] watching main memory 0x%08X..0x%08X for composite jobs\n",
                    src_ea, src_ea + bytes);
        } else if (lo != ea || hi != end) {
            s_jq_watch_ea.store(lo, std::memory_order_relaxed);
            s_jq_watch_end.store(hi, std::memory_order_relaxed);
        }
    }
    std::lock_guard<std::mutex> lk(s_jq_mx);
    for (const TmJqItem& q : s_jq_q) {
        const TmJqProd* e = tm_jq_prod_find(q.bin, false);
        if (!e ? s_jq_prod_n < TM_JQ_PROD_MAX : e->state != 2) return 1;
    }
    for (int w = 0; w < 32; w++) {      /* every worker, the extra ones included */
        if (!s_jq_run_bin[w]) continue;
        const TmJqProd* e = tm_jq_prod_find(s_jq_run_bin[w], false);
        if (!e ? s_jq_prod_n < TM_JQ_PROD_MAX : e->state != 2) return 1;
    }
    /* TM_JQ_TRACE=2: the finished image as the RSX is about to copy it back
     * (0x40472A80, 1280x704 A8R8G8B8), for the copies of the traced frames;
     * once per image (the copy comes in strips). */
    { int left = s_jq_trace_final.load(std::memory_order_relaxed);
      static uint32_t last_flip = ~0u; const uint32_t fl = cellGcm_flip_request_count();
      if (left > 0 && fl != last_flip) {
          last_flip = fl; s_jq_trace_final.store(left - 1, std::memory_order_relaxed);
          char fn[48]; snprintf(fn, sizeof fn, "jq_final_%d.bin", 3 - left);
          if (FILE* fp = fopen(fn, "wb")) { if (TM_ADDR_POSTFX_IMAGE) fwrite(vm_base + TM_ADDR_POSTFX_IMAGE, 1, 0x00370000u, fp); fclose(fp); }
          fprintf(stderr, "[jq-pass] %s at the copy-back (flip %u)\n", fn, fl);
      } }
    return 0;
}
extern "C" int (*g_gcm_blit_wait_hook)(uint32_t src_ea, uint32_t bytes);
extern "C" void spurs_job_set_spu_num(uint32_t n);
/* Waking the workers, under s_jq_mx. A match pushes ~120 jobs a frame from the main thread, and
 * waking every worker for each (they all take the mutex, all but one go back to sleep) was an
 * eighth of that thread's frame. Now one wake-up per job, by class, because the waiters are not
 * interchangeable: an extra worker (TM_JQ_EXTRA) refuses Edge jobs, and a single wake-up that
 * lands on one would be swallowed (seen once as a [jq-stall] with one queued Edge job and every
 * worker idle). The six SPU workers wait on s_jq_cv, the extra ones on s_jq_cv_x:
 *   a pushed Edge job wakes one idle SPU worker; any other job one idle extra worker, or an SPU
 *   worker when no extra one is idle; nobody when none is idle (a busy worker looks at the queue
 *   when its job ends);
 *   a finished job (a sync job may have been waiting on it) and a worker that takes a job while
 *   work is left wake one idle worker of each class.
 * TM_JQ_ONE_WAKE=0 wakes everyone every time, as before. */
static std::condition_variable s_jq_cv_x;
static std::condition_variable s_jq_cv_e;      /* the workers that only help with Edge jobs (TM_EDGE_EXTRA) */
static int s_jq_idle = 0, s_jq_idle_x = 0, s_jq_idle_e = 0;     /* SPU / extra / Edge-only workers waiting */
static std::atomic<int> s_ew_active{0};        /* how many of the Edge-only workers may take jobs */
static bool s_jq_one_wake = true;
static inline void tm_jq_wake_all_classes()
{
    if (!s_jq_one_wake) { s_jq_cv.notify_all(); s_jq_cv_x.notify_all(); s_jq_cv_e.notify_all(); return; }
    if (s_jq_idle > 0) s_jq_cv.notify_one();
    if (s_jq_idle_x > 0) s_jq_cv_x.notify_one();
    if (s_jq_idle_e > 0 && s_ew_active.load(std::memory_order_relaxed) > 0) s_jq_cv_e.notify_one();
}
static inline void tm_jq_wake_for(bool edge)
{
    if (!s_jq_one_wake) { s_jq_cv.notify_all(); s_jq_cv_x.notify_all(); return; }
    if (!edge && s_jq_idle_x > 0) s_jq_cv_x.notify_one();
    else if (s_jq_idle > 0) s_jq_cv.notify_one();
}
extern "C" void tm_cpu_spu_thread(int kind);
static void tm_edge_note(const TmJqItem& it, uint64_t ns);
static uint32_t tm_edge_private(uint32_t job, int ew, uint32_t spu);
static int tm_edge_ring_for(const TmJqItem& it, uint32_t spu);
static uint32_t tm_ring_free(uint32_t state);
static bool tm_ring_log_on(void);
static const bool s_edge_give = [] { const char* e = getenv("TM_EDGE_GIVE"); return !e || atoi(e) != 0; }();      /* TM_EDGE_GIVE=0: as before 2026-12-30 */
static uint32_t tm_ring_state(const TmJqItem& it, int ring, uint32_t wid);
static void tm_ring_log(const TmJqItem& it, int ring, uint32_t wid, uint32_t used, uint32_t before, uint32_t after, uint64_t ns);
static std::atomic<int> s_edge_open{0};        /* Edge jobs pushed and not finished */
/* The four jobs of the occlusion chain (Graphics/Occlusion.cpp), which the game thread waits for one after the other: occluders drawn, their
 * pictures joined, lights asked, boxes asked. They come through the Edge queue but write no ring and no label, so an extra worker may take
 * them too, when all six of the others are busy (an extra worker is the slower one, on an efficiency core). In heavy views the boxes alone
 * were 4 ms of work on six workers. TM_OCC_EXTRA=0: as before, =ab: by TM_AB's halves. */
static inline bool tm_occ_bin(uint32_t bin)
{
    constexpr uint32_t d = TM_SPU_BIN_EDGE == 0x00D6AD00u ? 0u : 0x17D00u;      /* version 1.00: the SPU programs lie that much lower */
    return bin == 0x00E5B580u - d || bin == 0x00E38700u - d || bin == 0x00E58700u - d || bin == 0x00E55600u - d;
}
static bool tm_occ_extra(void)
{
    static const int m = [] { const char* e = getenv("TM_OCC_EXTRA"); return !e || !*e ? 1 : e[0] == 'a' ? 2 : atoi(e) != 0; }();
    return m == 2 ? tm_ab_phase() != 0 : m != 0;
}
TM_JQ_WORKER_FN tm_jq_worker(void* arg)
{
    /* Workers 0-5 stand for the six SPUs. TM_JQ_EXTRA adds workers 6.. that
     * take any job except the Edge geometry ones, whose output rings and
     * labels are per SPU; they borrow an SPU number in 0-5. The post-FX
     * pass is ~0.7 CPU-seconds of jobs a frame and the walker waits for it:
     * two more workers took the menus from 6.2 to 7.3 fps on eight cores. */
    const uint32_t wid = (uint32_t)((uintptr_t)arg & 0xFFu);
    const int ew = ((uintptr_t)arg & 0x100u) ? (int)((uintptr_t)arg >> 16) : -1;   /* the n-th Edge-only worker, or -1 */
    const bool tm_extra = wid >= 6 && ew < 0;
    spurs_job_set_spu_num(wid % 6);
    for (;;) {
        TmJqItem it;
        { std::unique_lock<std::mutex> lk(s_jq_mx);
          /* A sync job starts once every job pushed before it on its queue
           * has finished: the queue is FIFO, so those are the ones running. */
          /* FIFO per queue, not across queues: a sync job waiting on its own
           * queue must not hold back the other queues' jobs behind it (a
           * DeferredLighting gate stalled 127 Edge and post-FX jobs while the
           * Edge job it waited on spun on ring space only they could free).
           * Returns the index of the first runnable job, or -1. */
          auto pick = [tm_extra, ew] {
              uint32_t blocked[16]; int nb = 0;
              if (ew >= 0) {   /* an Edge-only worker: the first Edge job it can run that no barrier of its queue holds back */
                  if (ew >= s_ew_active.load(std::memory_order_relaxed)) return -1L;
                  uint32_t passed[16]; int np = 0;       /* queues with an earlier job left standing: a barrier there still waits */
                  for (size_t i = 0; i < s_jq_q.size(); i++) {
                      const TmJqItem& q = s_jq_q[i]; bool skip = false, ps = false;
                      for (int b = 0; b < nb; b++) if (blocked[b] == q.jq) { skip = true; break; }
                      if (skip) continue;
                      for (int b = 0; b < np; b++) if (passed[b] == q.jq) { ps = true; break; }
                      if (q.sync && (ps || q.bin != TM_SPU_BIN_EDGE || s_jq_running[q.jq] > 0)) { if (nb == 16) return -1L; blocked[nb++] = q.jq; continue; }
                      if (q.bin == TM_SPU_BIN_EDGE && q.any_core) return (long)i;
                      if (!ps) { if (np == 16) return -1L; passed[np++] = q.jq; }
                  }
                  return -1L;
              }
              const bool occ = tm_extra && s_jq_idle == 0 && tm_occ_extra();
              bool edge_left = false;                    /* an earlier job of the Edge queue is left standing: a barrier behind it waits */
              for (size_t i = 0; i < s_jq_q.size(); i++) {
                  const TmJqItem& q = s_jq_q[i];
                  bool skip = false;
                  for (int b = 0; b < nb; b++) if (blocked[b] == q.jq) { skip = true; break; }
                  if (skip) continue;
                  if (q.sync && s_jq_running[q.jq] > 0) { if (nb < 16) blocked[nb++] = q.jq; continue; }
                  /* an extra worker leaves the Edge queue alone, in order, but for the occlusion jobs */
                  if (tm_extra && ((TM_JQ_EDGE && q.jq == TM_JQ_EDGE) || q.bin == TM_SPU_BIN_EDGE)) {
                      if (occ && tm_occ_bin(q.bin) && !(q.sync && edge_left)) return (long)i;
                      if (occ && !q.sync) { edge_left = true; continue; }
                      if (nb < 16) blocked[nb++] = q.jq; continue; }
                  /* ...and the six SPU workers leave the post-FX queue to the extra
                   * workers (TM_JQ_KEEP_BASE_FREE, default 1 when there are extras).
                   * On the console a pushed job starts within microseconds; the
                   * geometry jobs read the title's frame state when they start, and
                   * behind a 20 ms wall of post-FX jobs they started late enough to
                   * read state the main thread had already moved on from: SPU-made
                   * geometry then sat a little off the rest of the frame (a ground
                   * layer flickering through the road, car parts losing their depth
                   * test). */
                  if (!tm_extra && s_jq_keep_base_free && TM_JQ_POSTFX && q.jq == TM_JQ_POSTFX) continue;
                  return (long)i;
              }
              return -1L;
          };
          long idx = -1;
          const uint64_t w0 = tm_now_ns();
          int& idle = ew >= 0 ? s_jq_idle_e : tm_extra ? s_jq_idle_x : s_jq_idle;
          ++idle;
          (ew >= 0 ? s_jq_cv_e : tm_extra ? s_jq_cv_x : s_jq_cv).wait(lk, [&] { return (idx = pick()) >= 0; });
          --idle;
          s_st_wait_ns.fetch_add(tm_now_ns() - w0, std::memory_order_relaxed);
          it = s_jq_q[(size_t)idx]; s_jq_q.erase(s_jq_q.begin() + idx);
          /* one wake-up per job: hand on to the next idle workers while work is left */
          if (s_jq_one_wake && !s_jq_q.empty()) tm_jq_wake_all_classes();
          s_jq_run_bin[wid % 32] = it.bin;   /* tm_jq_blit_wait: never between queue and worker */
          s_jq_run_it[wid % 32] = it; s_jq_run_t[wid % 32] = tm_now_ns();
          ++s_jq_running[it.jq]; }
        /* Learning which binaries write the watched image (tm_jq_blit_wait). */
        bool prod_learn = false; uint32_t prod_before = 0;
        if (s_jq_watch_ea.load(std::memory_order_relaxed)) {
            { std::lock_guard<std::mutex> lk(s_jq_mx);
              const TmJqProd* e = tm_jq_prod_find(it.bin, true);
              prod_learn = e && e->state == 0; }
            if (prod_learn) prod_before = tm_jq_watch_sum();
        }
        s_jq_cur[wid % 32] = it.bin;
        if (wid < 6) tm_cpu_spu_thread(0);      /* TM_CPU=4: performance cores (boot_main.cpp) */
        const uint64_t j0 = tm_now_ns();
        int ran = 0;
        /* TM_JQ_SKIP=E19D80,E34C00,... : do not run these job binaries (experiment:
         * what a job type costs and what it contributes to the image). */
        { static uint32_t skip[32]; static int nskip = -1;
          if (nskip < 0) { int n = 0; const char* e = getenv("TM_JQ_SKIP");
              while (e && *e && n < 32) { char* end; skip[n] = (uint32_t)strtoul(e, &end, 16); if (end == e) break; n++; e = *end ? end + 1 : end; }
              nskip = n; }
          bool sk = false;
          for (int i = 0; i < nskip; i++) if (skip[i] == it.bin) sk = true;
          /* TM_JQ_DESC=n: the first n descriptors of every job binary, once the
           * frame counter passes TM_JQ_DESC_AT (default 0). */
          { static int want = -1, at = 0; if (want < 0) { const char* e = getenv("TM_JQ_DESC"); want = e ? atoi(e) : 0;
                const char* a = getenv("TM_JQ_DESC_AT"); at = a ? atoi(a) : 0; }
            if (want && (int)cellGcm_flip_request_count() >= at) {
                static std::mutex mx; static std::map<uint32_t, int> seen;
                std::lock_guard<std::mutex> lk(mx);
                if (seen[it.bin]++ < want) {
                    const uint32_t j = it.job;
                    fprintf(stderr, "[jq-desc] bin=0x%08X/%u jq=0x%08X desc=%u dma=%u inout=%u/%u out=%u stack=%u scratch=%u cache=%u type=%u |",
                            it.bin, it.bin_size, it.jq, it.size, vm_read16(j + 10), vm_read32(j + 16), vm_read32(j + 20),
                            vm_read32(j + 24), vm_read32(j + 28), vm_read32(j + 32), vm_read32(j + 40), vm_read8(j + 47));
                    for (uint32_t o = 48; o + 8 <= it.size; o += 8) fprintf(stderr, " %08X:%08X", vm_read32(j + o), vm_read32(j + o + 4));
                    fputc(10, stderr);
                } } }
          bool lrj = false; { std::lock_guard<std::mutex> lk(s_jq_mx); lrj = s_lrlog_jobs.count(it.job) != 0; }
          if (lrj) fprintf(stderr, "[jq-lr] %.3f start job=%08X bin=%08X tag=%u worker=%u\n", tm_lr_ms(), it.job, it.bin, it.tag, (unsigned)wid);
          const int ring = ew >= 0 ? ew : wid < 6 && it.any_core ? tm_edge_ring_for(it, wid) : -1;      /* a spare output ring when the SPU's own is nearly full */
          const uint32_t rlog = tm_ring_log_on() && it.bin == TM_SPU_BIN_EDGE && it.any_core ? tm_ring_state(it, ring, wid) : 0u;
          const uint32_t seg0 = rlog ? vm_read32(rlog + 4) : 0u, free0 = rlog ? tm_ring_free(rlog) : 0u;
          if (it.bin == TM_SPU_BIN_EDGE && s_edge_give) {      /* for tm_edge_free_lost */
              const int own = ring >= 0 ? 6 + ring : (int)(wid % 6); const uint64_t before = s_edge_ring_newest[own]; if (it.number > before) s_edge_ring_newest[own] = it.number;
              if (it.any_core) if (const uint32_t st = tm_ring_state(it, ring, wid)) {
                  s_jq_run_seg[wid % 32].store(vm_read32(st + 4), std::memory_order_relaxed); s_jq_run_newest[wid % 32].store(before, std::memory_order_relaxed);
                  s_edge_ring_seen[own].store(st, std::memory_order_relaxed); s_jq_run_state[wid % 32].store(st, std::memory_order_release); } }
          if (!sk) ran = spu_workload_dispatch_job(vm_base + it.bin, it.bin_size, ring >= 0 ? tm_edge_private(it.job, ring, wid % 6) : it.job, it.size);
          s_jq_run_state[wid % 32].store(0, std::memory_order_release);
          if (rlog) tm_ring_log(it, ring, wid, (vm_read32(rlog + 4) + 42u - seg0) % 42u, free0, tm_ring_free(rlog), tm_now_ns() - j0);
          if (lrj) fprintf(stderr, "[jq-lr] %.3f end   job=%08X bin=%08X tag=%u worker=%u\n", tm_lr_ms(), it.job, it.bin, it.tag, (unsigned)wid); }
        const uint64_t jd = tm_now_ns() - j0;
        s_st_job_ns.fetch_add(jd, std::memory_order_relaxed);
        s_st_jobs.fetch_add(1, std::memory_order_relaxed);
        tm_jq_bin_note(it.bin, it.bin_size, jd);
        if (it.bin == TM_SPU_BIN_EDGE) { tm_edge_note(it, jd); s_edge_open.fetch_sub(1, std::memory_order_relaxed); }
        /* TM_JQ_SLOWJOB=<ms>: the descriptor and DMA list of jobs that ran longer (the first 60 of them, each descriptor once) */
        { static int ms = -1; if (ms < 0) { const char* e = getenv("TM_JQ_SLOWJOB"); ms = e ? atoi(e) : 0; }
          if (ms > 0 && it.bin == TM_SPU_BIN_EDGE) {
              static std::mutex mx; static std::map<uint32_t, int> seen; static int left_slow = 60, left_fast = 12; std::lock_guard<std::mutex> lk(mx);
              const bool slow = jd > (uint64_t)ms * 1000000u; int& left = slow ? left_slow : left_fast;
              if (left > 0 && cellGcm_flip_request_count() > 12000u && seen[it.job]++ < 1) { left--;
                  const uint32_t j = it.job; char tl[6000]; int tn = snprintf(tl, sizeof tl, "[edge-job] %s %.3f ms desc=%08X size=%u dma=%u inout=%u/%u out=%u/%u stack=%u scratch=%u cache=%u |", slow ? "SLOW" : "fast", jd / 1e6, j, it.size,
                      vm_read16(j + 10), vm_read32(j + 16), vm_read32(j + 20), vm_read32(j + 24), vm_read16(j + 28), vm_read16(j + 30), vm_read32(j + 32), vm_read32(j + 40));
                  for (uint32_t o = 48; o + 8 <= it.size && tn < (int)sizeof tl - 24; o += 8) tn += snprintf(tl + tn, sizeof tl - tn, " %08X:%08X", vm_read32(j + o), vm_read32(j + o + 4));
                  tl[tn++] = 10; fwrite(tl, 1, (size_t)tn, stderr); } } }
        /* about 700 of these pairs a frame: they fill the trace in seconds, so only when asked for (PS3_FT_JOBS=1) */
        static const bool ft_jobs = getenv("PS3_FT_JOBS") != nullptr;
        if (ft_jobs && ps3_ft_now_if_on()) {
            ps3_ft_span_ext(26 /* PS3_FT_JOB */, wid, it.bin, it.job, j0, j0 + jd);
            ps3_ft_span_ext(27 /* PS3_FT_JOB_QUEUED */, wid, it.bin, it.sync ? 1u : 0u, it.t_push, j0); }
        s_jq_cur[wid % 32] = 0;
        const bool prod_changed = prod_learn && tm_jq_watch_sum() != prod_before;
        if (it.bin == TM_SPU_BIN_CULL) { static int k = 0; if (k++ < 6) {  /* TEMP: the cull job */
            fprintf(stderr, "[jq-cull] job=0x%08X ran=%d counter=0x%08X\n", it.job, ran, TM_ADDR_POOL_COUNTER ? vm_read32(TM_ADDR_POOL_COUNTER) : 0u); } }
        { std::lock_guard<std::mutex> lk(s_jq_mx);
          { TmJqRec& r = s_jq_rec[s_jq_rec_n.fetch_add(1, std::memory_order_relaxed) & 127u];   /* TM_JQ_SYNCLOG */
            r.jq = it.jq; r.tag = it.tag; r.bin = it.bin; r.worker = wid; r.t_push = it.t_push; r.t_start = j0; r.t_end = j0 + jd; }
          if (prod_learn) {
              TmJqProd* e = tm_jq_prod_find(it.bin, false);
              if (e && e->state == 0) {
                  e->runs++;
                  if (prod_changed) e->changed++;
                  if (e->runs >= TM_JQ_PROD_LEARN_RUNS) {
                      /* any run that changed the image makes it a producer (TM_JQ_PROD_MIN runs out of 24, default 12) */
                      { static int mn = -1; if (mn < 0) { const char* v = getenv("TM_JQ_PROD_MIN"); mn = v ? atoi(v) : 12; }
                        e->state = e->changed >= (unsigned)mn ? 1 : 2; }
                      fprintf(stderr, "[jq-prod] job binary 0x%08X (queue 0x%08X): %u of %u runs changed "
                                      "the watched image -> %s\n", it.bin, it.jq, e->changed, e->runs,
                              e->state == 1 ? "composite producer, the copy-back waits for it"
                                            : "not a producer");
                  }
              }
          }
          s_jq_run_bin[wid % 32] = 0;
          --s_jq_pending[((uint64_t)it.jq << 32) | it.tag];
          --s_jq_running[it.jq];
          if (!s_jq_one_wake || !s_jq_q.empty()) tm_jq_wake_all_classes(); }   /* a sync job may have been waiting on this one */
        s_jq_outstanding.fetch_sub(1, std::memory_order_relaxed);
        s_jq_done_seq.fetch_add(1, std::memory_order_release);
        s_jq_done.notify_all();
        /* An Edge geometry job has just filled its hole in the command buffer (a self-JUMP the
         * walker parks on). Wake the walker now: left alone it looks again only when its 1 ms
         * idle wait runs out, and a frame has 30 to 60 of these holes -- the more geometry a
         * level has, the more of the frame was spent in those waits. TM_JQ_EDGE_KICK=0 = off. */
        if ((TM_JQ_EDGE && it.jq == TM_JQ_EDGE) || it.bin == TM_SPU_BIN_EDGE) {
            static int kick = -1;
            if (kick < 0) { const char* e = getenv("TM_JQ_EDGE_KICK"); kick = e ? atoi(e) != 0 : 1; }
            if (kick) if (void* ev = cellGcm_fifo_kick_event()) SetEvent(ev);
        }
    }
}
/* Queues whose next pushed job must wait for every earlier job of that queue
 * (a _cellSpursJobQueuePortPushSync seen, see tm_jq_sync). Under s_jq_mx. */
static std::set<uint32_t> s_jq_sync_next;

/* ---- Edge geometry jobs in parts (TM_EDGE_SPLIT, default 1; 0 = as the title pushes them; ab = TM_AB halves) ----------------
 * An Edge job (TM_SPU_BIN_EDGE) is a list: 8 bytes per mesh piece, one after the other, their draw commands written to a ring
 * segment that the job at its end CALLs from a 16-byte hole in the frame's command stream. A list of a hundred pieces is 3-5 ms
 * on one worker while the other five are done, and the frame waits for it (54% of every frame on the canyon map, 2026-12-21);
 * the title's one barrier job a frame waits for it too. A job starts from nothing and puts the state it changed back, so its
 * list can be cut: each part is the same descriptor with a stretch of the list and a hole of its own, those holes stand in the
 * list's order behind each other in memory of the host's (mapped for the RSX), and the title's hole CALLs them. The parts run
 * side by side; the walker still draws them in order.
 * Descriptor (128 bytes): +0x0A size of the DMA list (one entry: the piece list), +0x14 its bytes, +0x24 size of the read-only
 * list, +0x30 the entries, then the job's own words: pieces | 0x80000000 when an 8-byte header stands before the first,
 * the address of the pieces' records, flags (first byte the kind: 0 and 1 are the plain ones), the hole's address. */
extern "C" { extern uint32_t g_gcm_host_list_lo, g_gcm_host_list_hi; int32_t cellGcmMapEaIoAddress(uint32_t ea, uint32_t io, uint32_t size); }
enum : uint32_t { ES_EA = 0x2F000000u, ES_IO = 0x0FE00000u, ES_SIZE = 0x100000u, ES_HOLES = 0x20000u };
static int s_es_mode = -1;                         /* 0 off, 1 on, 2 by TM_AB's phase */
static bool s_es_mapped = false;
static float s_es_target_us = 350.0f;
static bool tm_edge_any_core(uint32_t job);
static std::mutex s_es_mx;                         /* the costs below: the game thread reads, the workers write */
static std::unordered_map<uint32_t, float> s_es_cost;   /* address of the pieces' records -> microseconds a piece took lately */
static uint32_t s_es_hole = 0, s_es_data = 0;      /* rings; only the game thread pushes Edge jobs */
static std::atomic<unsigned long long> s_es_jobs{0}, s_es_parts{0}, s_es_seen{0};
static bool tm_edge_fields(uint32_t job, uint32_t& words, uint32_t& n, uint32_t& hdr)
{
    const uint32_t dl = vm_read16(job + 10), cl = vm_read32(job + 36);
    if (dl != 8u || (cl & 7u) || cl > 32u) return false;
    words = job + 48u + dl + cl;
    const uint32_t c = vm_read32(words); n = c & 0x7FFFFFFFu; hdr = c >> 31;
    return n > 0 && n <= 2048u && vm_read8(words + 8) <= 1u;
}
/* A finished Edge job (whole or part): what its pieces cost. */
static void tm_edge_note(const TmJqItem& it, uint64_t ns)
{
    uint32_t w, n, h; if (s_es_mode == 0 || !tm_edge_fields(it.job, w, n, h)) return;
    const uint32_t key = vm_read32(w + 4); const float us = (float)ns / 1000.0f / (float)n;
    std::lock_guard<std::mutex> lk(s_es_mx);
    float& e = s_es_cost[key]; e = e == 0.0f ? us : e * 0.8f + us * 0.2f;
}
static void tm_jq_enqueue_n(TmJqItem* it, uint32_t n);
/* Room in the output rings. EVERY Edge job starts in a fresh 32 KB segment (its function 0x1CB8), however little it writes, and an SPU's
 * ring has 42 of them; one is free again only when the RSX has drawn past it, which it cannot before the title moves put. The title
 * pushes a few dozen jobs a frame and never fills 252. The parts below do: the slower the processor, the more of them (a player's PC with
 * 12 threads had 166 a frame, two frames under way), then all six stood waiting for a segment, the title waited for a job behind them
 * and put never moved: a match that stands still for good (six of eight reports of 2026-12-23). So a job is cut only while half of all
 * segments stay free for the title's own jobs. (TM_EDGE_ROOM=<segments kept>, default 126; 0 = as before.) */
static bool s_ew_live = false;                     /* the number of extra Edge workers may change in a running game (tests: tm_edge_extra_setup) */
static uint32_t s_edge_rings = 0;                  /* the title's array of ring states, one per SPU (tm_edge_split) */
static uint32_t tm_ring_free(uint32_t state)       /* {base, segment, label index, label address}: a job waits while the label is segment + 1 */
{
    const uint32_t seg = vm_read32(state + 4) % 42u, label = vm_read32(state + 12); if (label < 0x20000000u || label >= 0x20001000u) return 41u;
    return (vm_read32(label) % 42u + 83u - seg) % 42u;
}
static std::atomic<unsigned long long> s_es_tight{0}, s_es_spare{0};
static int tm_edge_room(uint32_t job)               /* segments that may still go to parts; the title's own jobs are not counted in */
{
    static const int keep = [] { const char* e = getenv("TM_EDGE_ROOM"); return e && *e ? atoi(e) : 126; }();
    if (keep <= 0) return 1000;
    if (!tm_edge_any_core(job)) return 0;
    const uint32_t rings = vm_read32(vm_read32(job + 60) + 0x24C); if (rings < 0x10000u || (rings & 15u)) return 0;
    s_edge_rings = rings; int all = 0; for (uint32_t i = 0; i < 6; i++) all += (int)tm_ring_free(rings + 16u * i);
    return all - s_edge_open.load(std::memory_order_relaxed) - keep;
}
static bool tm_edge_split(const TmJqItem& it)
{
    if (s_es_mode < 0) { const char* e = getenv("TM_EDGE_SPLIT"); s_es_mode = !e ? 1 : e[0] == 'a' ? 2 : atoi(e) != 0; const char* t = getenv("TM_EDGE_SPLIT_US"); if (t && atof(t) >= 50.0) s_es_target_us = (float)atof(t); }
    /* the live-settings file (LD_EVIL_HD_SWITCH, a test tool): edge=0/1 switches it in a running game */
    { static const char* f = (const char*)-1; static int live = 1; static uint32_t last = 0; if (f == (const char*)-1) f = getenv("LD_EVIL_HD_SWITCH");
      if (f) { const uint32_t fl = cellGcm_flip_request_count();
          if (fl - last >= 30u) { last = fl; char b[256] = {0}; if (FILE* fp = fopen(f, "rb")) { fread(b, 1, sizeof b - 1, fp); fclose(fp); }
              { const char* x = s_ew_live ? strstr(b, "ew=") : nullptr; if (x) { const int nx = atoi(x + 3); if (nx != s_ew_active.load() && nx >= 0 && nx <= 8) { s_ew_active.store(nx); fprintf(stderr, "[edge-extra] %d at flip %u\n", nx, fl); } } }
              const char* q = strstr(b, "edge="); const int v = q ? q[5] != '0' : live; if (v != live) { live = v; fprintf(stderr, "[edge-split] switched %s at flip %u\n", v ? "ON" : "OFF", fl); } }
          if (!live) return false; } }
    if (s_es_mode == 0 || (s_es_mode == 2 && !tm_ab_phase())) return false;
    uint32_t words, n, hdr; s_es_seen.fetch_add(1, std::memory_order_relaxed);
    if (!tm_edge_fields(it.job, words, n, hdr) || n < 4u) return false;
    const uint32_t hole = vm_read32(words + 12), lsize = vm_read32(it.job + 48) & 0xFFFFu, lea = vm_read32(it.job + 52);
    if ((hole & 15u) || hole < 0x40000000u || hole >= 0x50000000u || lsize != ((8u * (n + hdr) + 15u) & ~15u) || vm_read32(it.job + 20) != lsize) return false;
    float cost; { std::lock_guard<std::mutex> lk(s_es_mx); const auto f = s_es_cost.find(vm_read32(words + 4)); cost = f == s_es_cost.end() ? 25.0f : f->second; }
    uint32_t parts = (uint32_t)(cost * (float)n / s_es_target_us + 0.8f);
    if (parts > 16u) parts = 16u; if (parts > n / 2u) parts = n / 2u;
    if (parts < 2u) return false;
    { const int room = tm_edge_room(it.job); if (room < (int)parts) { const unsigned long long k = s_es_tight.fetch_add(1, std::memory_order_relaxed) + 1;
        if (!(k & (k - 1))) fprintf(stderr, "[edge-split] %llu jobs cut less or not at all: the output rings are more than half full (%d jobs open)\n", k, s_edge_open.load());
        if (room < 2) return false; parts = (uint32_t)room; } }
    if (!s_es_mapped) {
        if (cellGcmMapEaIoAddress(ES_EA, ES_IO, ES_SIZE) != 0) { s_es_mode = 0; fprintf(stderr, "[edge-split] no IO mapping: off\n"); return false; }
        g_gcm_host_list_lo = ES_IO; g_gcm_host_list_hi = ES_IO + ES_HOLES; s_es_mapped = true;
        fprintf(stderr, "[edge-split] on: parts of about %.0f us\n", s_es_target_us);
    }
    if (s_es_hole + 16u * (parts + 1u) > ES_HOLES) s_es_hole = 0;
    const uint32_t h0 = s_es_hole; s_es_hole += 16u * (parts + 1u);
    for (uint32_t i = 0; i < parts; i++) {                          /* a self-JUMP: the walker waits there until the part fills it */
        const uint32_t h = h0 + 16u * i; vm_write32(ES_EA + h + 4, 0); vm_write32(ES_EA + h + 8, 0); vm_write32(ES_EA + h + 12, 0);
        vm_write32(ES_EA + h, 0x20000000u | (ES_IO + h)); }
    for (uint32_t o = 0; o < 16u; o += 4) vm_write32(ES_EA + h0 + 16u * parts + o, o ? 0u : 0x00020000u);   /* RETURN */
    TmJqItem sub[16];
    for (uint32_t i = 0; i < parts; i++) {
        const uint32_t a = n * i / parts, b = n * (i + 1u) / parts, m = b - a, bytes = (8u * (m + hdr) + 15u) & ~15u, need = 128u + bytes;
        if (s_es_data + need > ES_SIZE - ES_HOLES) s_es_data = 0;
        const uint32_t d = ES_EA + ES_HOLES + s_es_data, l = d + 128u; s_es_data += (need + 127u) & ~127u;
        memcpy(vm_base + d, vm_base + it.job, 128);
        if (hdr) memcpy(vm_base + l, vm_base + lea, 8);
        memcpy(vm_base + l + 8u * hdr, vm_base + lea + 8u * (hdr + a), 8u * m);
        const uint32_t w = d + (words - it.job);
        vm_write32(d + 20, bytes); vm_write32(d + 48, (vm_read32(d + 48) & 0xFFFF0000u) | bytes); vm_write32(d + 52, l);
        vm_write32(w, m | (hdr << 31)); vm_write32(w + 12, ES_EA + h0 + 16u * i);
        sub[i] = it; sub[i].job = d; sub[i].sync = it.sync && i == 0;   /* a barrier: the parts wait as a whole */
    }
    vm_write32(hole + 4, 0); vm_write32(hole + 8, 0); vm_write32(hole + 12, 0);
    std::atomic_thread_fence(std::memory_order_seq_cst);
    vm_write32(hole, (ES_IO + h0) | 2u);                            /* CALL the parts' holes */
    tm_jq_enqueue_n(sub, parts);
    s_es_jobs.fetch_add(1, std::memory_order_relaxed); s_es_parts.fetch_add(parts, std::memory_order_relaxed);
    return true;
}
/* More cores for the Edge jobs (TM_EDGE_EXTRA=<n>; default by the machine's threads). What ties such a job to one of the six
 * SPUs is its output ring: 42 segments of 32 KB, a 16-byte state (base, segment, label index, label address) it finds as
 * entry <SPU number> of an array whose address stands at +0x24C of the 0x4B0-byte view block it reads first. A worker beyond
 * the six runs the job from a copy of the descriptor that names a copy of that block, whose array is the worker's own: a ring
 * at 0x59000000 (mapped for the RSX at +0x19000000, so the job's "address - 0x40000000" is the offset) and a label the title
 * does not use (it has 0x40-0x45 and, for the rings, 0x80-0x85). */
enum : uint32_t { EW_EA = 0x59000000u, EW_IO = 0x19000000u, EW_STEP = 0x160000u, EW_PRIV = 0x150000u, EW_MAX = 8u, EW_LABEL = 0x86u };
static bool tm_edge_any_core(uint32_t job)
{
    if (vm_read16(job + 10) != 8u || vm_read32(job + 36) < 8u || vm_read32(job + 56) != 0x4B0u) return false;
    const uint32_t view = vm_read32(job + 60);
    return view >= 0x10000u && !(view & 15u);
}
static uint32_t tm_edge_private(uint32_t job, int ew, uint32_t spu)
{
    const uint32_t p = EW_EA + EW_STEP * (uint32_t)ew + EW_PRIV, view = p + 0x100u, rings = p + 0x800u;
    memcpy(vm_base + p, vm_base + job, 128);
    memcpy(vm_base + view, vm_base + vm_read32(job + 60), 0x4B0);
    vm_write32(view + 0x24C, rings - 0x10u * spu);
    vm_write32(p + 60, view);
    return p;
}
/* The match has stood still for seconds: where the walker is, which jobs run and wait, and which hole each geometry job still has
 * to fill. One look per standstill, so a player's log names the cause. */
extern "C" uint32_t cellGcm_walk_state(FILE* f);
extern "C" void tm_jq_stuck_dump(void)
{
    const uint32_t at = cellGcm_walk_state(stderr); const uint64_t now = tm_now_ns();
    auto say = [&](const char* what, int k, const TmJqItem& q, uint64_t t) {
        uint32_t w, n = 0, h, hole = 0; if (q.bin == TM_SPU_BIN_EDGE && tm_edge_fields(q.job, w, n, h)) hole = vm_read32(w + 12);
        fprintf(stderr, "[stuck] %s %d: jq=%08X tag=%u bin=%08X job=%08X%s%s, for %.1f ms", what, k, q.jq, q.tag, q.bin, q.job, q.sync ? " BARRIER" : "", q.any_core ? " any" : "", (double)(now - t) / 1e6);
        if (hole) fprintf(stderr, ", %u pieces, hole %08X = %08X%s", n, hole, vm_read32(hole), hole == at ? "  <== the walker waits for this one" : "");
        fputc(10, stderr); };
    std::lock_guard<std::mutex> lk(s_jq_mx);
    fprintf(stderr, "[stuck] %zu jobs queued; idle: %d of the six, %d extra, %d Edge-only\n", s_jq_q.size(), s_jq_idle, s_jq_idle_x, s_jq_idle_e);
    for (int w = 0; w < 32; w++) if (s_jq_run_bin[w]) say("worker", w, s_jq_run_it[w], s_jq_run_t[w]);
    int k = 0; for (const TmJqItem& q : s_jq_q) { if (k < 40) say("queued", k, q, q.t_push); k++; }
    for (auto& kv : s_jq_running) if (kv.second > 0) fprintf(stderr, "[stuck] running on jq=%08X: %d\n", kv.first, kv.second);
    fprintf(stderr, "[stuck] ring labels:"); for (uint32_t i = 0; i < 14; i++) fprintf(stderr, " %08X", vm_read32(0x20000800u + 16u * i));
    if (s_edge_rings) { fprintf(stderr, "; free segments:"); for (uint32_t i = 0; i < 6; i++) fprintf(stderr, " %u", tm_ring_free(s_edge_rings + 16u * i)); }
    if (s_edge_rings) { fprintf(stderr, "; private:"); for (uint32_t i = 0; i < EW_MAX; i++) fprintf(stderr, " %u", tm_ring_free(EW_EA + EW_STEP * i + EW_PRIV + 0x800u)); }
    fprintf(stderr, "; %d Edge jobs open\n", s_edge_open.load()); fflush(stderr);
}
/* The private rings that no extra worker has are the six SPU workers' spares: a worker whose own ring has fewer than three free segments
 * runs the job on its spare, as long as that has more room. One full ring alone could stop the title (it waits for that job). */
static int s_ew_spare = 0, s_ew_first_spare = 0;
static int tm_edge_ring_for(const TmJqItem& it, uint32_t spu)
{
    if (it.bin != TM_SPU_BIN_EDGE || (int)spu >= s_ew_spare) return -1;
    const uint32_t rings = vm_read32(vm_read32(it.job + 60) + 0x24C); if (rings < 0x10000u || (rings & 15u)) return -1;
    const uint32_t own = tm_ring_free(rings + 16u * spu); if (own >= 3u) return -1;
    const int slot = s_ew_first_spare + (int)spu; if (tm_ring_free(EW_EA + EW_STEP * (uint32_t)slot + EW_PRIV + 0x800u) <= own) return -1;
    const unsigned long long k = s_es_spare.fetch_add(1, std::memory_order_relaxed) + 1; if (!(k & (k - 1))) fprintf(stderr, "[edge-split] %llu jobs on a spare output ring (worker %u)\n", k, spu);
    return slot;
}
/* TM_EDGE_RING_LOG=1 (tests): how full the output rings get, a line every 600 pictures. */
static bool tm_ring_log_on(void) { static const bool on = [] { const char* e = getenv("TM_EDGE_RING_LOG"); return e && atoi(e) != 0; }(); return on; }
static uint32_t tm_ring_state(const TmJqItem& it, int ring, uint32_t wid)
{
    if (ring >= 0) return EW_EA + EW_STEP * (uint32_t)ring + EW_PRIV + 0x800u;
    const uint32_t rings = vm_read32(vm_read32(it.job + 60) + 0x24C); return rings < 0x10000u || (rings & 15u) ? 0u : rings + 16u * (wid % 6u);
}
/* Rings that hold only what nobody can read any more are given back (tm_edge_give.h), so that a lost picture stays one lost picture.
 *   hole != 0: the walker stands there. *filler = false when nothing will ever fill it: it lies inside a ring no job is running on.
 *   hole == 0: the walker has read everything and the title has waited for its jobs for `least`.
 * Under no lock; the walker's thread and the title's main thread, both only after a wait. */
static unsigned tm_edge_free_lost(uint32_t hole, uint64_t least, bool* filler)
{
    if (!s_edge_give) return 0;
    static const uint32_t hold = [] { const char* e = getenv("TM_EDGE_TEST_HOLD"); const int h = e ? atoi(e) : 0; return h > 0 && h <= 39 ? (uint32_t)h : 0u; }();      /* tests: the walker's labels stand that much lower (rsx_commands.c) */
    struct { static bool label(uint32_t a) { return hold && a >= tm_edge_give::LABELS && a < tm_edge_give::LABELS_END; }
             static uint32_t r32(uint32_t a) { return label(a) ? (vm_read32(a) + hold) % 42u : vm_read32(a); }
             static void w32(uint32_t a, uint32_t v) { vm_write32(a, label(a) ? (v + 42u - hold) % 42u : v); } } m;
    std::lock_guard<std::mutex> lk(s_jq_mx);
    tm_edge_give::Running run[32]; const tm_edge_give::Running* in = nullptr; uint64_t number = 0; unsigned open = 0, k = 0, inner = 0; const uint64_t now = tm_now_ns();
    auto hole_of = [](const TmJqItem& q) { uint32_t w, n, h; return q.bin == TM_SPU_BIN_EDGE && tm_edge_fields(q.job, w, n, h) ? vm_read32(w + 12) : 0u; };
    for (int w = 0; w < 32; w++) {
        run[w] = { s_jq_run_bin[w] == TM_SPU_BIN_EDGE ? s_jq_run_state[w].load(std::memory_order_acquire) : 0u, s_jq_run_seg[w].load(std::memory_order_relaxed), s_jq_run_it[w].number, s_jq_run_newest[w].load(std::memory_order_relaxed), s_jq_run_t[w] };
        if (run[w].state) { open++; if (hole && hole_of(s_jq_run_it[w]) == hole) number = run[w].number; }
    }
    if (hole && !number) for (const TmJqItem& q : s_jq_q) if (hole_of(q) == hole) { number = q.number; break; }
    if (hole && !number) {
        for (auto& s : s_edge_ring_seen) { const uint32_t st = s.load(std::memory_order_relaxed); if (!tm_edge_give::inside(m, st, hole)) continue;
            /* The end of a segment: only the job that writes into this ring puts the way on there. Another one by now: nobody will. */
            const tm_edge_give::Running* j = nullptr; for (const auto& r : run) if (r.state == st) j = &r;
            static uint32_t at = 0; static uint64_t by = 0;
            if (!j || (filler && at == hole && by != j->number)) { if (filler) { *filler = false; at = 0; } return 0; }
            if (filler) { at = hole; by = j->number; }
            inner = tm_edge_give::in_ring(m, *j, hole); number = j->number; in = j; break; }
        if (!number && !least) return 0;           /* a hole whose job is not pushed yet: the title does that next, unless it waits (least) */
    }
    k = number ? tm_edge_give::at_hole(m, run, 32, number, in) + inner : tm_edge_give::nothing_left(m, run, 32, now, least);
    if (k) { static unsigned long long n = 0; const unsigned long long was = n; n += k;
        if (was < 16 || (was ^ n) > was) fprintf(stderr, "[edge-ring] %u of the %u rings in use held only what the walker had passed: given back (%s %08X, put %08X; %llu so far)\n", k, open,
                in ? "it stands inside a ring" : number ? "it waits at the hole" : "it has read everything, last hole", hole, vm_read32(GCM_CONTROL_EA + 0), n); }
    return k;
}
static void tm_ring_log(const TmJqItem& it, int ring, uint32_t wid, uint32_t used, uint32_t before, uint32_t after, uint64_t ns)
{
    static std::mutex mx; static unsigned jobs = 0, most = 0, low_own = 42, low_priv = 42, spare = 0, slow = 0, open = 0; static uint32_t at = 0; std::lock_guard<std::mutex> lk(mx);
    jobs++; if (used > most) most = used; const unsigned low = before < after ? before : after; unsigned& l = ring >= 0 ? low_priv : low_own; if (low < l) l = low;
    if (ring >= 0 && wid < 6) spare++; if (ns > 50000000u) slow++; const int o = s_edge_open.load(std::memory_order_relaxed); if (o > (int)open) open = (unsigned)o; (void)it;
    const uint32_t f = cellGcm_flip_request_count(); if (f - at < 600u) return; at = f;
    fprintf(stderr, "[edge-ring] flip %u: %u jobs, most segments in one %u, lowest free: SPU rings %u, private rings %u; %u jobs on spares, %u longer than 50 ms, %u open at most\n", f, jobs, most, low_own, low_priv, spare, slow, open);
    jobs = most = spare = slow = open = 0; low_own = low_priv = 42;
}
/* Under no lock, before the workers start. */
static int tm_edge_extra_setup(void)
{
    const char* e = getenv("TM_EDGE_EXTRA"); const unsigned hc = std::thread::hardware_concurrency();
    int n = e ? atoi(e) : hc >= 20 ? 4 : hc >= 16 ? 2 : 0;
    if (n < 0) n = 0; if (n > (int)EW_MAX) n = (int)EW_MAX;
    s_ew_active.store(n, std::memory_order_relaxed);
    /* The test tool changes the number in a running game, if its file says ew= from the start. Any other test copy has the rings a player has. */
    const bool tool = [] { const char* f = getenv("LD_EVIL_HD_SWITCH"); char b[256] = {0}; if (!f) return false;
        if (FILE* fp = fopen(f, "rb")) { fread(b, 1, sizeof b - 1, fp); fclose(fp); } return strstr(b, "ew=") != nullptr; }();
    s_ew_live = tool;
    const char* sp = getenv("TM_EDGE_SPARE"); const int made = tool || !(sp && sp[0] == '0') ? (int)EW_MAX : n;      /* the rings beyond n: spares (tm_edge_ring_for) */
    if (!made) return 0;
    if (cellGcmMapEaIoAddress(EW_EA, EW_IO, (EW_STEP * (uint32_t)made + 0xFFFFFu) & ~0xFFFFFu) != 0) { s_ew_active.store(0); fprintf(stderr, "[edge-extra] no IO mapping: off\n"); return 0; }
    for (int i = 0; i < made; i++) {
        const uint32_t base = EW_EA + EW_STEP * (uint32_t)i, st = base + EW_PRIV + 0x800u, label = 0x20000000u + 16u * (EW_LABEL + (uint32_t)i);
        vm_write32(st, base); vm_write32(st + 4, 0); vm_write32(st + 8, EW_LABEL + (uint32_t)i); vm_write32(st + 12, label); vm_write32(label, 0);
    }
    if (!tool) { s_ew_first_spare = n; s_ew_spare = made - n > 6 ? 6 : made - n; }
    fprintf(stderr, "[edge-extra] %d more workers for the Edge jobs (%u threads), %d spare rings\n", n, hc, s_ew_spare);
    return tool ? made : n;
}
/* Under no lock: jobs into the queue, in this order. */
#define TM_JQ_PAINT_BESIDE 0x7u      /* tm_paint_beside */
static void tm_jq_enqueue_n(TmJqItem* it, uint32_t n)
{
    { std::lock_guard<std::mutex> lk(s_jq_mx);
      /* A PortPushSync before this push (tm_jq_sync): this job is the barrier. */
      if (s_jq_sync_next.erase(it[0].jq)) it[0].sync = true;
      s_jq_outstanding.fetch_add((int)n, std::memory_order_relaxed);
      s_jq_pending[((uint64_t)it[0].jq << 32) | it[0].tag] += (int)n;
      if (it[0].bin == TM_SPU_BIN_EDGE) s_edge_open.fetch_add((int)n, std::memory_order_relaxed);
      const uint64_t t = tm_now_ns(); const bool edge = it[0].bin == TM_SPU_BIN_EDGE, any = edge && tm_edge_any_core(it[0].job);
      for (uint32_t i = 0; i < n; i++) { it[i].t_push = t; it[i].any_core = any; it[i].number = ++s_jq_number; if (it[i].jq == TM_JQ_PAINT_BESIDE) s_jq_q.push_front(it[i]); else s_jq_q.push_back(it[i]); }      /* paint before what waits: one job of 1 ms, in a queue of its own; behind the others a car goes about in the wrong colours for so much longer */
      if (n == 1 || !s_jq_one_wake) tm_jq_wake_for((TM_JQ_EDGE && it[0].jq == TM_JQ_EDGE) || edge);
      else for (int k = 0; k < (int)n && k < s_jq_idle; k++) s_jq_cv.notify_one();
      if (any && s_jq_idle_e > 0 && s_ew_active.load(std::memory_order_relaxed) > 0 && (n > 1 || s_jq_idle == 0)) {
          if (n > 2 || !s_jq_one_wake) s_jq_cv_e.notify_all(); else s_jq_cv_e.notify_one(); } }
    s_st_pushes.fetch_add(n, std::memory_order_relaxed);
}
static void tm_jq_push(ppu_context* ctx, bool sync)
{
    static std::once_flag once;
    std::call_once(once, [] {    /* a job's spu_context + lifted call depth need a big stack */
        g_gcm_park_hold_hook = tm_jq_park_hold;
        g_gcm_blit_wait_hook = tm_jq_blit_wait;
        tm_ui_realtime_install();   /* again: the loader has registered its whole table by now */
        const char* e = getenv("TM_JQ_WORKERS"); int nw = e ? atoi(e) : 4;
        if (nw > 6) nw = 6;   /* six SPUs: labels 0x80-0x85, one per SPU */
        { const char* x = getenv("TM_JQ_EXTRA"); int ne = x ? atoi(x) : 0;
          if (ne < 0) ne = 0; if (ne > 26) ne = 26;      /* 32 worker slots in all */
          /* No more of them than the processor has room for: the launchers ask for 10, which is right for 24 logical processors. With 12 the
           * six workers, the two main threads and the recording thread have one each already, and ten more would only take turns with them.
           * TM_JQ_FIT=0: as asked. */
          { const char* f = getenv("TM_JQ_FIT"); const int cpus = (int)std::thread::hardware_concurrency(), room = cpus > 12 ? cpus - 12 : 0, asked = ne;
            if (cpus > 0 && !(f && f[0] == '0') && ne > room) ne = room;
            fprintf(stderr, "[jobs] %d workers and %d extra ones (%d asked for) on %d logical processors\n", nw, nw == 6 ? ne : 0, asked, cpus); }
          if (nw == 6) nw += ne;
          { const char* k = getenv("TM_JQ_KEEP_BASE_FREE"); s_jq_keep_base_free = (nw > 6) && (k ? atoi(k) != 0 : 0); }
          { const char* w = getenv("TM_JQ_ONE_WAKE"); s_jq_one_wake = w ? atoi(w) != 0 : true; } }
        /* The Edge job's code ends at 0xF400 of its 68,560 bytes; its local store is kept between runs (TM_EDGE_LEAN=0: not). */
        { const char* l = getenv("TM_EDGE_LEAN"); if (TM_SPU_BIN_EDGE == 0x00D6AD00u && !(l && l[0] == '0')) spurs_job_lean(TM_SPU_BIN_EDGE, 0xF400u); }
        const int nedge = nw >= 6 && nw <= 24 && TM_SPU_BIN_EDGE ? tm_edge_extra_setup() : 0;
#ifdef _WIN32
        /* 256 MB of address space each, as the program's header gives every thread; a page counts when the job reaches it.
         * With 16 MB and without the flag those 16 were memory from the start: 320 MB for twenty workers that use about 0.3 each. */
        for (int i = 0; i < nedge; i++) _beginthreadex(nullptr, 256u << 20, tm_jq_worker, (void*)(uintptr_t)(((uint32_t)i << 16) | 0x100u | (uint32_t)(nw + i)), TM_JQ_STACK_RESERVE, nullptr);
#else
        (void)nedge; s_ew_active.store(0);
#endif
        for (int i = 0; i < nw; i++) {
#ifdef _WIN32
            _beginthreadex(nullptr, 256u << 20, tm_jq_worker, (void*)(uintptr_t)i, TM_JQ_STACK_RESERVE, nullptr);
#else
            pthread_t t;
            pthread_attr_t attr;
            pthread_attr_init(&attr);
            pthread_attr_setstacksize(&attr, 16u << 20);
            if (pthread_create(&t, &attr, tm_jq_worker, (void*)(uintptr_t)i) == 0)
                pthread_detach(t);
            pthread_attr_destroy(&attr);
#endif
        }
    });
    TmJqItem it;
    it.jq = (uint32_t)ctx->gpr[3]; it.job = (uint32_t)ctx->gpr[4];
    it.size = (uint32_t)ctx->gpr[5] ? (uint32_t)ctx->gpr[5] : 0x40;
    it.tag = (uint32_t)ctx->gpr[6] & 15;
    it.bin = (uint32_t)(vm_read64(it.job + 0) & ~1ull);
    it.bin_size = (uint32_t)vm_read16(it.job + 8) << 4;
    it.sync = sync;
    if (tm_jq_lrlog_key(it.bin & 0x7FFFFFFFu)) {
        int pend; { std::lock_guard<std::mutex> lk(s_jq_mx); s_lrlog_jobs.insert(it.job); pend = s_jq_pending[((uint64_t)it.jq << 32) | it.tag]; }
        fprintf(stderr, "[jq-lr] %.3f push lr=%08X jq=%08X job=%08X bin=%08X tag=%u sync=%d pending(tag)=%d\n", tm_lr_ms(), (uint32_t)ctx->lr,
                it.jq, it.job, it.bin, it.tag, (int)sync, pend); }
    /* TM_JQ_TRACE=<flip count>: every job pushed during that frame, in push
     * order, with its descriptor; then main memory 0x40000000..0x41000000 is
     * written to jq_trace_mem.bin when the next frame's first job is pushed. */
    { static int on = -1, at = -1, on_passes = 0; if (on < 0) { const char* e = getenv("TM_JQ_TRACE"); on = e ? 1 : 0; on_passes = e && atoi(e) >= 2; }
      if (on) {
          static std::mutex mx; static int dumped = 0, lastf = -1; std::lock_guard<std::mutex> lk(mx);
          const int f = (int)cellGcm_flip_request_count();
          /* armed by a file jq_trace_go in the working directory: the frame after it appears */
          if (at < 0 && f != lastf) { lastf = f; if (FILE* g = fopen("jq_trace_go", "rb")) { fclose(g); at = f + 1; if (on_passes) s_jq_trace_final.store(3, std::memory_order_relaxed); } }
          /* TM_JQ_TRACE=2: also write the post-FX image buffers (main memory
           * 0x40026A80..0x40EC2A80) each time a new post-FX pass starts in the
           * traced frame and the one after it, as jq_pass_<n>_<binary>.bin:
           * the state the previous pass left. */
          if ((f == at || f == at + 1) && on_passes && TM_JQ_POSTFX && it.jq == TM_JQ_POSTFX && TM_ADDR_POSTFX_IO) {
              static uint32_t last_bin, last_lr; static int n_pass;
              if (it.bin != last_bin || (uint32_t)ctx->lr != last_lr) {
                  last_bin = it.bin; last_lr = (uint32_t)ctx->lr;
                  char fn[64]; snprintf(fn, sizeof fn, "jq_pass_%02d_%06X.bin", n_pass++, it.bin);
                  if (FILE* fp = fopen(fn, "wb")) { fwrite(vm_base + TM_ADDR_POSTFX_IO, 1, 0x00E9C000u, fp); fclose(fp); }
                  /* with it: the per-tile luminance sums the bright pass leaves for the exposure (0x00F4A3F0, 64 floats) and its parameters */
                  snprintf(fn, sizeof fn, "jq_lum_%02d.bin", n_pass - 1);
                  if (FILE* fp = fopen(fn, "wb")) { fwrite(vm_base + TM_ADDR_LUMA_SUMS, 1, 256u, fp); fwrite(vm_base + TM_ADDR_EXPOSURE, 1, 256u, fp); fclose(fp); }
                  snprintf(fn, sizeof fn, "jq_pass_%02d_%06X.bin", n_pass - 1, it.bin);
                  fprintf(stderr, "[jq-pass] %s before bin=%08X lr=%08X (frame %d)\n", fn, it.bin, (uint32_t)ctx->lr, f);
              }
          }
          if (f == at) {
              const uint32_t j = it.job;
              /* one buffered line per job: other threads write stderr too */
              char tl[4096]; int tn = snprintf(tl, sizeof tl, "[jq-trace] lr=%08X job=%08X bin=%08X/%u jq=%08X tag=%u sync=%d desc=%u dma=%u inout=%u/%u out=%u stack=%u scratch=%u cache=%u |",
                      (uint32_t)ctx->lr, j, it.bin, it.bin_size, it.jq, it.tag, (int)sync, it.size, vm_read16(j + 10),
                      vm_read32(j + 16), vm_read32(j + 20), vm_read32(j + 24), vm_read16(j + 28), vm_read16(j + 30), vm_read32(j + 32));
              for (uint32_t o = 48; o + 8 <= it.size && tn < (int)sizeof tl - 24; o += 8) tn += snprintf(tl + tn, sizeof tl - tn, " %08X:%08X", vm_read32(j + o), vm_read32(j + o + 4));
              tl[tn++] = 10; fwrite(tl, 1, (size_t)tn, stderr);
          } else if (f == at + 1 && !dumped) {
              dumped = 1;
              if (FILE* fp = fopen("jq_trace_mem.bin", "wb")) { fwrite(vm_base + 0x40000000u, 1, 0x01000000u, fp); fclose(fp); }
              if (FILE* fp = fopen("jq_trace_lo.bin", "wb")) { if (TM_ADDR_TRACE_LO) fwrite(vm_base + TM_ADDR_TRACE_LO, 1, 0x00040000u, fp); fclose(fp); }
              fprintf(stderr, "[jq-trace] memory written\n");
          }
      } }
    /* MEASUREMENT (2026-12-21, the 1.06 addresses): TM_JQ_BINLOG=1 -> each (queue, job binary) pair once, with the
     * pushing lr; for the final post-FX binary also its image word and vignette corner (TM_JQ_POSTFX,
     * TM_ADDR_POSTFX_IMAGE in tm_addr_v*.h). */
    { static int on = -1; if (on < 0) on = getenv("TM_JQ_BINLOG") ? 1 : 0;
      if (on) { static std::mutex m; static std::set<uint64_t> seen; std::lock_guard<std::mutex> lk(m);
          if (seen.insert(((uint64_t)it.jq << 32) | it.bin).second) {
              if (it.bin == TM_SPU_BIN_POSTFX_FINAL) {
                  const uint32_t u = it.job + 48u + vm_read16(it.job + 10);
                  uint32_t bx = vm_read32(u + 12), by = vm_read32(u + 16); float x0, y0; memcpy(&x0, &bx, 4); memcpy(&y0, &by, 4);
                  fprintf(stderr, "[jq-bins] jq=%08X bin=%08X lr=%08X POSTFX_FINAL image=%08X corner=%.4f,%.4f\n", it.jq, it.bin, (uint32_t)ctx->lr, vm_read32(u + 0), x0, y0);
              } else fprintf(stderr, "[jq-bins] jq=%08X bin=%08X lr=%08X\n", it.jq, it.bin, (uint32_t)ctx->lr);
          } } }
    /* LD_TM_GPUFX=1: the renderer computes the finished image itself
     * (ps3recomp rsx_live_draw.c, ld_tm_post), so the post-processing jobs are
     * not run. The final program's jobs carry the vignette coordinates of
     * their tile; the first tile's corner gives the extents. */
    if (TM_JQ_POSTFX && it.jq == TM_JQ_POSTFX && rsx_live_draw_tm_gpufx()) {
        if (it.bin == TM_SPU_BIN_POSTFX_FINAL) {
            const uint32_t u = it.job + 48u + vm_read16(it.job + 10);
            uint32_t bx = vm_read32(u + 12), by = vm_read32(u + 16);
            float x0, y0; memcpy(&x0, &bx, 4); memcpy(&y0, &by, 4);
            if (x0 < 0.0f && y0 < 0.0f && x0 > -8.0f && y0 > -8.0f && TM_ADDR_POSTFX_IMAGE && vm_read32(u + 0) == TM_ADDR_POSTFX_IMAGE) {
                g_ld_tm_vig[0] = -x0; g_ld_tm_vig[1] = -y0;
            }
        }
        ctx->gpr[3] = 0;
        return;
    }
    if (it.bin && it.bin_size && !(it.bin == TM_SPU_BIN_EDGE && tm_edge_split(it))) tm_jq_enqueue_n(&it, 1);
    ctx->gpr[3] = 0;
}
/* Pushes that return only once their job has run (TM_JQ_PUSH_WAIT=<bin>[,<bin>...], hex; default the car paint job
 * 0x00E02A80; "none" = off). The paint job composites a vehicle's colour texture 64 KB slice by slice from three
 * staging buffers (two halves each) that the loader's decoder threads refill behind it, and nothing in the title
 * waits for a slice's job before its half is refilled: on the console decoding a half takes far longer than the
 * job. Host decoders overtook a running job and it painted a slice from the next slice's data: strips of the wrong
 * part of the car in its paint, in 9 of 13 match loads (2026-12-20, SPU_DMA_TRACE + TM_WTRACE_ALL timelines). */
static bool tm_jq_push_waits(uint32_t bin)
{
    static uint32_t bins[8]; static int n = -1;
    if (n < 0) { n = 0; const char* e = getenv("TM_JQ_PUSH_WAIT");
        if (!e) bins[n++] = TM_SPU_BIN_PAINT;
        else if (strcmp(e, "none") != 0) { const char* q = e;
            while (*q && n < 8) { char* end; unsigned long v = strtoul(q, &end, 16); if (end == q) break; bins[n++] = (uint32_t)v; q = *end == ',' ? end + 1 : end; } } }
    for (int i = 0; i < n; i++) if (bins[i] == bin) return true;
    return false;
}
/* The slices of the cars of a match go the same way (tm_fullcars.cpp). The paint of a menu car nobody sees yet (tm_newcars_paint.cpp) goes beside all this: 27 ms of a worker, for which the game thread stood still in every
 * picture that brought a new car to the vehicle page. A queue of its own, so no barrier and no sync of the title's queue waits for it either; whoever pushed it
 * asks tm_paint_beside_busy() before he touches its buffers again. The descriptor lies in memory of this one frame: a copy goes with the job. */
static uint32_t s_paint_beside;      /* where the copy goes, while such a push is on its way (game thread) */
void tm_paint_beside(uint32_t descriptor) { s_paint_beside = descriptor; }
bool tm_paint_beside_busy(void) { std::lock_guard<std::mutex> lk(s_jq_mx); for (uint32_t t = 0; t < 16; t++) if (s_jq_pending[((uint64_t)TM_JQ_PAINT_BESIDE << 32) | t] > 0) return true; return false; }
static void tm_jq_push_job(ppu_context* ctx)
{
    /* MEASUREMENT (2026-12-20, the car paint): TM_JQ_ARGLOG=1 -> each caller's r7..r9 once (which pushes pass the flags) */
    { static int on = -1; if (on < 0) on = getenv("TM_JQ_ARGLOG") ? 1 : 0;
      if (on) { static std::mutex m; static std::set<uint64_t> seen; std::lock_guard<std::mutex> lk(m);
          const uint32_t bin = (uint32_t)(vm_read64((uint32_t)ctx->gpr[4]) & ~1ull);
          const uint64_t key = ((uint64_t)(uint32_t)ctx->lr << 32) ^ ((uint64_t)(ctx->gpr[7] & 0xFF) << 16) ^ ((ctx->gpr[8] & 0xFF) << 8) ^ (ctx->gpr[9] & 0xFF);
          if (seen.insert(key).second)
              fprintf(stderr, "[jq-args] push job lr=%08X jq=%08X bin=%08X size=%u tag=%u r7=%llu r8=%llu r9=%llu\n", (uint32_t)ctx->lr, (uint32_t)ctx->gpr[3], bin,
                      (uint32_t)ctx->gpr[5], (uint32_t)ctx->gpr[6], (unsigned long long)ctx->gpr[7], (unsigned long long)ctx->gpr[8], (unsigned long long)ctx->gpr[9]); } }
    const uint32_t wbin = (uint32_t)(vm_read64((uint32_t)ctx->gpr[4]) & ~1ull);
    if (s_paint_beside && wbin == TM_SPU_BIN_PAINT) {
        for (uint32_t i = 0; i < 0x80u; i += 4) vm_write32(s_paint_beside + i, vm_read32((uint32_t)ctx->gpr[4] + i));
        ctx->gpr[3] = TM_JQ_PAINT_BESIDE; ctx->gpr[4] = s_paint_beside; tm_jq_push(ctx, false); return; }
    tm_jq_push(ctx, false);
    if (tm_jq_push_waits(wbin)) {
        std::unique_lock<std::mutex> lk(s_jq_mx);
        s_jq_done.wait(lk, [&] {
            for (const TmJqItem& q : s_jq_q) if (q.bin == wbin) return false;
            for (int w = 0; w < 32; w++) if (s_jq_run_bin[w] == wbin) return false;
            return true; });
        ctx->gpr[3] = 0;
    }
}
/* _cellSpursJobQueuePortPushBody: the arguments read as PortPushJobBody2's
 * (port, job, sizeDesc, tag), then isSync in r7. Twisted Metal passes 1 in
 * both r6 and r7. */
static void tm_jq_port_push(ppu_context* ctx) { tm_jq_push(ctx, ctx->gpr[7] != 0); }
/* _cellSpursJobQueuePortPushJobListBody(port, CellSpursJobList* list, ?, tag,
 * isSync): a CellSpursJobList is { u32 numJobs; u32 sizeOfJob; u64 eaJobList },
 * numJobs descriptors of sizeOfJob bytes laid end to end. Each goes through the
 * single-job push, keyed on the same port and tag, so the port's sync waits for
 * all of them. Twisted Metal's post-FX (SpuPostFX.cpp) pushes its passes this
 * way, lists of 16 to 64 jobs over the image, the bloom and the depth copied
 * out to main memory; unhandled, the call faked CELL_OK and none of them ran. */
static void tm_jq_push_job_list(ppu_context* ctx)
{
    const uint32_t list = (uint32_t)ctx->gpr[4];
    const uint32_t n = vm_read32(list + 0), stride = vm_read32(list + 4);
    const uint32_t first = (uint32_t)vm_read64(list + 8);
    const uint64_t port = ctx->gpr[3], tag = ctx->gpr[6];
    const bool sync = ctx->gpr[7] != 0;
    for (uint32_t i = 0; i < n && stride; i++) {
        ctx->gpr[3] = port;
        ctx->gpr[4] = first + i * stride;
        ctx->gpr[5] = stride;
        ctx->gpr[6] = tag;
        tm_jq_push(ctx, sync && i == 0);   /* the list waits as a whole, its jobs run side by side */
    }
    ctx->gpr[3] = 0;
}
/* TM_JQ_SYNCLOG=1: the syncs by calling site, every 5 s: how many, how long each blocked, how many
 * jobs it found unfinished. */
static struct { uint32_t lr; uint64_t n, ns, pend, zero, mx; } s_sy[32];   /* under s_jq_mx */
static int s_sy_left = 24;                                                 /* detail lines still to print, under s_jq_mx */
static int tm_jq_synclog_on(void) { static int on = -1; if (on < 0) on = getenv("TM_JQ_SYNCLOG") ? 1 : 0; return on; }
/* Under s_jq_mx: counts one sync; every 5 s the summary is appended to *out (printed by the caller
 * once the lock is released: the workers need s_jq_mx to take and retire jobs). */
static void tm_jq_sync_note(uint32_t lr, uint64_t ns, int pend, std::string* out)
{
    static uint64_t next = 0;
    for (auto& e : s_sy) {
        if (!e.lr) e.lr = lr;
        if (e.lr == lr) { e.n++; e.ns += ns; e.pend += (uint64_t)pend; if (!pend) e.zero++; if (ns > e.mx) e.mx = ns; break; }
    }
    const uint64_t now = tm_now_ns();
    if (!next) next = now + 5000000000ull;
    if (now >= next) {
        next = now + 5000000000ull;
        char line[256];
        for (auto& e : s_sy) if (e.n) {
            snprintf(line, sizeof line, "[jq-sync] lr=0x%08X: %llu syncs, %.0f us each (longest %.0f), %.1f jobs unfinished on entry, %llu found nothing to wait for\n",
                     e.lr, (unsigned long long)e.n, e.ns / 1e3 / (double)e.n, e.mx / 1e3, e.pend / (double)e.n, (unsigned long long)e.zero);
            *out += line;
            e.n = e.ns = e.pend = e.zero = e.mx = 0; }
    }
}
static void tm_jq_sync(ppu_context* ctx)
{
    const uint64_t jq = (uint32_t)ctx->gpr[3];
    const uint32_t mask = (uint32_t)ctx->gpr[4];
    if (tm_jq_lrlog((uint32_t)ctx->lr)) { int pend = 0; { std::lock_guard<std::mutex> lk(s_jq_mx); for (uint32_t t = 0; t < 16; t++) if (mask >> t & 1) pend += (int)s_jq_pending[(jq << 32) | t]; }
        fprintf(stderr, "[jq-lr] %.3f sync lr=%08X jq=%08X mask=%X pending=%d\n", tm_lr_ms(), (uint32_t)ctx->lr, (uint32_t)jq, mask, pend); }
    /* NID 0x9396BE1D is _cellSpursJobQueuePortPushSync: on hardware a barrier
     * pushed INTO the queue, returning at once. Blocking the PPU here (as this
     * used to) keeps it from the cellGcmFlush right after (DeferredLighting,
     * lr 0x00647D6C), so the RSX never reaches the Edge holes, never frees ring
     * space, and the Edge jobs the sync waits for spin forever (mode B).
     * TM_JQ_PUSHSYNC=0 restores the blocking wait. */
    { static int on = -1; if (on < 0) { const char* e = getenv("TM_JQ_PUSHSYNC"); on = e ? atoi(e) : 1; }
      if (on && (uint32_t)ctx->lr == TM_LR_JQ_SYNC_DEFLIGHT) {   /* only the DeferredLighting gate: other callers reuse static descriptors */
          std::lock_guard<std::mutex> lk(s_jq_mx);
          s_jq_sync_next.insert((uint32_t)jq);
          ctx->gpr[3] = 0;
          return;
      } }
    /* Declared before the lock, so its destructor runs after the unlock: t0 includes the wait for
     * s_jq_mx, and the sync log (TM_JQ_SYNCLOG) prints with the lock released. */
    struct StSync { uint64_t t0 = tm_now_ns(); uint32_t lr = 0; int pend = 0; uint32_t jq = 0, mask = 0; ~StSync() {
        const uint64_t dt = tm_now_ns() - t0;
        s_st_sync_ns.fetch_add(dt, std::memory_order_relaxed);
        s_st_syncs.fetch_add(1, std::memory_order_relaxed);
        if (!tm_jq_synclog_on()) return;
        extern volatile long g_tm_frame_upd;
        std::string out; TmJqRec recs[128]; int nr = 0; bool detail = false;
        { std::lock_guard<std::mutex> g(s_jq_mx);
          tm_jq_sync_note(lr, dt, pend, &out);
          if (pend && dt > 150000 && g_tm_frame_upd > 900 && s_sy_left > 0) {    /* the jobs this one waited for */
              s_sy_left--; detail = true;
              for (const TmJqRec& r : s_jq_rec)
                  if (r.jq == jq && (mask >> r.tag & 1) && r.t_end >= t0 && r.t_end <= t0 + dt + 20000) recs[nr++] = r; } }
        if (!out.empty()) fputs(out.c_str(), stderr);
        if (detail) {
            fprintf(stderr, "[jq-sync] lr=0x%08X waited %.0f us for (us from the sync's start: pushed, started, ended; worker; binary):", lr, dt / 1e3);
            for (int i = 0; i < nr; i++)
                fprintf(stderr, " [%+.0f %+.0f %+.0f w%u %08X]", ((double)recs[i].t_push - (double)t0) / 1e3, ((double)recs[i].t_start - (double)t0) / 1e3,
                        ((double)recs[i].t_end - (double)t0) / 1e3, recs[i].worker, recs[i].bin);
            fputc(10, stderr); } } } st_sync;
    std::unique_lock<std::mutex> lk(s_jq_mx);
    st_sync.lr = (uint32_t)ctx->lr; st_sync.jq = (uint32_t)jq; st_sync.mask = mask;
    auto done = [&] {
        for (uint32_t t = 0; t < 16; t++)
            if ((mask >> t & 1) && s_jq_pending[(jq << 32) | t] > 0) return false;
        return true;
    };
    for (uint32_t t = 0; t < 16; t++) if (mask >> t & 1) st_sync.pend += s_jq_pending[(jq << 32) | t];
    /* On the game thread (a core of its own: g_ppu_spin_waits), spin first, looking again whenever a
     * job ends, as tm_jq_port_try_sync does: asleep on s_jq_done the sync also paid the kernel's
     * wake-up after its last job. TM_JQ_SYNC_SPIN_US=<us> (default 2000, 0 = off, =ab: TM_AB's
     * setting 1 only). */
    { static int spin_us = -2, ab = 0;
      if (spin_us == -2) { const char* e = getenv("TM_JQ_SYNC_SPIN_US"); ab = e && e[0] == 'a'; spin_us = !e || ab ? 2000 : atoi(e); }
      if (g_ppu_spin_waits && spin_us > 0 && (!ab || tm_ab_phase()) && !done()) {
          lk.unlock();
          const uint64_t deadline = tm_now_ns() + (uint64_t)spin_us * 1000u;
          uint64_t seen = s_jq_done_seq.load(std::memory_order_acquire);
          for (;;) {
              const uint64_t seq = s_jq_done_seq.load(std::memory_order_acquire);
              if (seq != seen) {
                  seen = seq;
                  lk.lock();
                  if (done()) { ctx->gpr[3] = 0; return; }
                  lk.unlock();
              }
              if (tm_now_ns() >= deadline) break;
              _mm_pause();
          }
          lk.lock();
      } }
    /* A sync that has waited 5 s says what it waits for, once per call. */
    if (!s_jq_done.wait_for(lk, std::chrono::seconds(5), done)) {
        static int n = 0;
        if (n++ < 8) {
            fprintf(stderr, "[jq-stall] sync jq=0x%08X mask=0x%X lr=0x%08X queued=%zu",
                    (uint32_t)jq, mask, (uint32_t)ctx->lr, s_jq_q.size());
            if (!s_jq_q.empty())
                fprintf(stderr, " front={jq=0x%08X tag=%u bin=0x%08X sync=%d}", s_jq_q.front().jq,
                        s_jq_q.front().tag, s_jq_q.front().bin, (int)s_jq_q.front().sync);
            for (auto& kv : s_jq_pending)
                if (kv.second > 0) fprintf(stderr, " pending[jq=0x%08X tag=%u]=%d",
                                           (uint32_t)(kv.first >> 32), (uint32_t)kv.first, kv.second);
            for (auto& kv : s_jq_running)
                if (kv.second > 0) fprintf(stderr, " running[jq=0x%08X]=%d", kv.first, kv.second);
            for (int w = 0; w < 6; w++)
                if (s_jq_cur[w]) fprintf(stderr, " worker%d=bin 0x%08X", w, s_jq_cur[w]);
            fputc(10, stderr);
        }
        s_jq_done.wait(lk, done);
    }
    ctx->gpr[3] = 0;
}
/* cellSpursJobQueuePortSync(port) waits for every job pushed through the
 * port, whatever its tag; PortTrySync(port) answers without waiting. Twisted
 * Metal polls TrySync (sleeping while the answer is non-zero), then calls
 * PortSync. Both were unregistered and faked CELL_OK, so the title never
 * waited for its jobs. */
static bool tm_jq_port_idle(uint64_t port)
{
    for (uint32_t t = 0; t < 16; t++)
        if (s_jq_pending[(port << 32) | t] > 0) return false;
    return true;
}
static void tm_jq_port_sync(ppu_context* ctx)
{
    const uint64_t port = (uint32_t)ctx->gpr[3];
    const bool lg = tm_jq_lrlog((uint32_t)ctx->lr);
    if (lg) fprintf(stderr, "[jq-lr] %.3f portsync lr=%08X port=%08X enter\n", tm_lr_ms(), (uint32_t)ctx->lr, (uint32_t)port);
    std::unique_lock<std::mutex> lk(s_jq_mx);
    s_jq_done.wait(lk, [&] { return tm_jq_port_idle(port); });
    ctx->gpr[3] = 0;
    if (lg) fprintf(stderr, "[jq-lr] %.3f portsync lr=%08X exit\n", tm_lr_ms(), (uint32_t)ctx->lr);
}
extern "C" int32_t cellGcmAddressToOffset(uint32_t address, uint32_t offset_ea);
/* cellGcmAddressToOffset without the dispatcher (the title calls it all the time), and with an eye on where the answer goes.
 * Seen once (2026-12-22, run wl2): single words of fragment programs in the RSX heap had become positions in the command
 * stream, and stayed so. Whoever stores such a position into the heap is named here. A2O_WHO=1: the callers that ask for
 * positions in the command stream at all, counted, with the last place each of them stored one. */
extern "C" void ppu_dump_guest_stack(ppu_context*, const char*);
static int tm_a2o_fast(ppu_context* ctx)
{
    const uint32_t ea = (uint32_t)ctx->gpr[3], to = (uint32_t)ctx->gpr[4], lr = (uint32_t)ctx->lr;
#if TM_E18_DOORS
    if (ea >= TM_E18_VIDEO && ea < TM_E18_VIDEO_END && to && tm_e18_video_offset(ea)) { vm_write32(to, ea - 0xC0000000u); ctx->gpr[3] = 0; return 1; }      /* behind the 249 MB the title knows of: the last two cars' pictures (tm_eighteen_cars.cpp) */
#endif
    ctx->gpr[3] = (uint64_t)(int64_t)cellGcmAddressToOffset(ea, to);
    const uint32_t io = to ? vm_read32(to) : 0;
    if (io - 0x0F100000u < 0x00D00000u && ea == io + 0x40000000u) {   /* not an offset in the video memory (0xC0000000 on) */
        if (to - 0x40000000u < 0x0E900000u && lr != 0x009BA244u && lr != 0x009BA2CCu) {   /* those two: a field of an object of theirs */
            static std::atomic<int> n;
            if (n.fetch_add(1) < 40) {
                fprintf(stderr, "[a2o] a command stream position (%08X, ea %08X) goes into the RSX heap at %08X, asked at %08X\n", io, ea, to, lr);
                ppu_dump_guest_stack(ctx, "a2o");
            }
        }
        static int who = -1; if (who < 0) who = getenv("A2O_WHO") ? 1 : 0;
        if (who) {
            static std::mutex mx; static std::map<uint32_t, std::array<uint32_t, 5>> by; static uint32_t calls;
            std::lock_guard<std::mutex> lk(mx);
            auto& e = by[lr]; e[0]++; e[1] = to; e[2] = io; if (!e[3] || to < e[3]) e[3] = to; if (to > e[4]) e[4] = to;
            if (++calls % 200000 == 0)
                for (auto& k : by) fprintf(stderr, "[a2o-who] lr %08X: %u times, last %08X into %08X (%08X..%08X)\n", k.first, k.second[0], k.second[2], k.second[1], k.second[3], k.second[4]);
        }
    }
    return 1;
}
static void tm_jq_port_try_sync(ppu_context* ctx)
{
    const uint64_t port = (uint32_t)ctx->gpr[3];
    if (tm_jq_lrlog((uint32_t)ctx->lr)) fprintf(stderr, "[jq-lr] %.3f trysync lr=%08X port=%08X\n", tm_lr_ms(), (uint32_t)ctx->lr, (uint32_t)port);
    std::unique_lock<std::mutex> lk(s_jq_mx);
    /* CELL_SPURS_JQ_ERROR_BUSY as ps3recomp's cellSpursJq.h names it; the
     * title only tests for non-zero. */
    ctx->gpr[3] = tm_jq_port_idle(port) ? 0 : 0x80410A05u;
    /* Both callers (func_004DD868 / func_004DD8D4) poll this with a 150 us sleep between tries
     * and then call PortSync: the frame's jobs that end during a sleep cost the rest of it, 75 us
     * on average, every wait. So a busy port is waited on here, on the jobs' own completion
     * signal, for up to TM_JQ_TRYWAIT_US (default 2000; 0 = answer at once, as before).
     * Nothing is published to the RSX first. The function that was to do so, here and in the flip poll until
     * 2026-12-22, never did: it passed &local to cellGcmAddressToOffset, which wrote a position in the command
     * stream to the guest address in the low half of that pointer -- in one start of some hundreds into shaders
     * and command lists. Nothing misses it: in 61 of 61 long flip waits the walker was busy, not idle at put. */
    if (ctx->gpr[3]) {
        /* =ab: only in TM_AB's setting 1 */
        static int wait_us = -1, ab = 0;
        if (wait_us < 0) { const char* e = getenv("TM_JQ_TRYWAIT_US"); ab = e && e[0] == 'a'; wait_us = !e || ab ? 2000 : atoi(e); }
        /* Spun, not slept: the game thread has a core of its own (TM_CPU=6) and the title's own wait
         * between tries is a 150 us busy wait anyway. Sleeping on s_jq_done (as first tried) paid a
         * kernel wake-up after the last job ended -- an A/B made Times Square's median frame 12% slower
         * with it. Here: look again whenever a job has ended. */
        if (wait_us > 0 && (!ab || tm_ab_phase())) {
            lk.unlock();
            const uint64_t deadline = tm_now_ns() + (uint64_t)wait_us * 1000u;
            uint64_t seen = s_jq_done_seq.load(std::memory_order_acquire);
            for (;;) {
                const uint64_t seq = s_jq_done_seq.load(std::memory_order_acquire);
                if (seq != seen) {
                    seen = seq;
                    std::lock_guard<std::mutex> g(s_jq_mx);
                    if (tm_jq_port_idle(port)) { ctx->gpr[3] = 0; return; }
                }
                if (tm_now_ns() >= deadline) break;
                _mm_pause();
            }
            /* Half a second without one job ending and with the walker where it was: at the end of what it was given, or at a hole. Then no segment
             * comes free any more, and the title waits here for good. */
            static thread_local uint64_t t0, seq0; static thread_local uint32_t at0;
            const uint64_t t = tm_now_ns(), q = s_jq_done_seq.load(std::memory_order_acquire); const uint32_t at = cellGcm_fifo_walker_offset();
            if (!t0 || q != seq0 || at != at0) { t0 = t; seq0 = q; at0 = at; }
            else if (t - t0 >= 500000000ull) { const uint32_t hole = cellGcm_walk_state(nullptr);
                if (hole || at == vm_read32(GCM_CONTROL_EA + 0)) tm_edge_free_lost(hole, 500000000ull, nullptr);
                t0 = t; }
        }
        return;
    }
}
