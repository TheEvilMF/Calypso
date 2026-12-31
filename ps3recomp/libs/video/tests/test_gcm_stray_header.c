// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* A word that cannot be a packet header is not executed (cellGcmSys.c, `no_header`).
 *
 * In Twisted Metal (2026-12-22) a wrong pointer of ours put positions of the command stream, 0x0F100000..0x0FCFFFFC, into
 * command lists. As headers they are blocks of 964 to 1011 registers: the rest of the list went into registers, every
 * inline transfer behind it was lost, and some of them (0x0300 on subchannel 4 or 5) made the transfers of the next frames
 * land 16 bytes off, in shader programs.
 *
 * The walker runs here together with the live renderer's inner loop, which takes whole blocks before the walker sees them;
 * its text comes out of rsx_live_draw.c (tools/test_gcm_stray_header.py: -DFAST_LOOP="file", with rsx_dispatch.c).
 *
 * A frame: plain 3D packets and inline transfers in the ring, a CALL of a list, more transfers, a label. One header is
 * replaced, in the list (the rest of the list is lost) or in the ring (that packet is lost). Then every position of the ring
 * once as the head of a list. At last the two ways to put: a resync releases the label it skips, also behind a CALL. */
#include "../cellGcmSys.c"
#include "../rsx_tiling.c"
#include "../rsx_dispatch.h"
#include <immintrin.h>
#ifndef _WIN32
#include <sys/mman.h>
#endif

/* what cellGcmSys.c takes from the rest of the runtime */
uint8_t* vm_base;
uint32_t ppu_vm_size, g_ww_lo, g_ww_hi;
int g_resv_store_active;
u32 g_rsx_last_reference;
void (*g_spu_put_hook)(uint32_t ea, uint32_t size);
ps3_guest_caller_fn g_ps3_guest_caller;
PPU_THREAD_LOCAL ppu_context* g_active_ctx;
uint64_t ps3_system_time_us(void) { return 0; }
int  spu_taskset_round_busy(uint32_t* ts, uint32_t* tid) { (void)ts; (void)tid; return 0; }
void ppu_resv_break_store(uint64_t ea) { (void)ea; }
void ps3_ww_report_inline(uint32_t a, uint64_t v, int w) { (void)a; (void)v; (void)w; }
int  spu_coh_is_reserved(uint32_t a) { (void)a; return 0; }
void spu_coh_notify_write(uint32_t a) { (void)a; }
void spu_lockline_lock(void) {}
void spu_lockline_unlock(void) {}
void ppu_dump_bctrl_ring(uint32_t n, const char* why) { (void)n; (void)why; }
void ppu_dump_guest_stack(ppu_context* c, const char* why) { (void)c; (void)why; }
void rsx_raise_user_cmd(uint32_t arg) { (void)arg; }
void rsx_reflex_flip_request(u32 b) { (void)b; }
void rsx_state_init(rsx_state* s) { (void)s; }
int  rsx_process_method(rsx_state* s, u32 m, u32 v) { (void)s; (void)m; (void)v; return 0; }
int  rsx_process_vp_run(rsx_state* s, u32 m, const u8* p, u32 n) { (void)s; (void)m; (void)p; (void)n; return 0; }
rsx_backend* rsx_get_backend(void) { return NULL; }
int  rsx_draw_engine_enabled(void) { return 0; }
void rsx_draw_engine_method(u32 m, u32 v) { (void)m; (void)v; }
void rsx_draw_engine_note_flip(u32 b) { (void)b; }
void rsx_draw_engine_set_display_buffer(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f) { (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; }
void rsx_draw_engine_guest_read(u32 l, u32 o, u32 p, u32 w, u32 h) { (void)l; (void)o; (void)p; (void)w; (void)h; }
void rsx_draw_engine_guest_wrote(u32 l, u32 o, u32 p, u32 w, u32 h) { (void)l; (void)o; (void)p; (void)w; (void)h; }
void rsx_live_draw_cv_sync(void) {}
void rsx_live_draw_set_present_interval(int n) { (void)n; }
void rsx_live_draw_flip_snapshot(u32 b) { (void)b; }
void rsx_live_draw_set_display_buffer(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f) { (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; }
void rsx_live_draw_guest_read(u32 l, u32 o, u32 p, u32 w, u32 h, u32 b) { (void)l; (void)o; (void)p; (void)w; (void)h; (void)b; }
void rsx_live_draw_guest_wrote(u32 l, u32 o, u32 p, u32 w, u32 h, u32 b) { (void)l; (void)o; (void)p; (void)w; (void)h; (void)b; }
void rsx_live_draw_block_copy(u32 a, u32 b, u32 c) { (void)a; (void)b; (void)c; }
void rsx_live_draw_block_copied(void) {}
void rsx_live_draw_note_resolve(u32 a, u32 b, u32 c, u32 d) { (void)a; (void)b; (void)c; (void)d; }
int  rsx_live_draw_blit(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 w, u32 h) { (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)w; (void)h; return 0; }
int  rsx_live_draw_resolve_blit(u32 a, u32 b, u32 c, u32 d, u32 e, u32 f, u32 i, u32 h, u32 j, u32 k, u32 l, u32 m)
{ (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)i; (void)h; (void)j; (void)k; (void)l; (void)m; return 0; }

/* the live renderer as far as its inner loop goes: the dispatcher's registers and nothing drawn; every write is counted */
static u32 written;
static struct { int ready; rsx_dispatch rsx; } g = { 1 };
static int g_ld_movie_mode, g_ld_debug_layer_enabled;
static struct { int on; } g_dprof;
static u64 g_dprof_words[16];
volatile u32 g_ld_opt_mask = 64u;       /* the walker hands over to the loop */
static int ld_movie_composite_ui_enabled(void) { return 0; }
static int dprof_word_class(u32 m) { (void)m; return 0; }
static const u8* guest_ptr(u32 l, u32 a, u32 n) { (void)l; (void)a; (void)n; return NULL; }
#define rsx_dispatch_method_fast(r, m, v) (written++, rsx_dispatch_method_fast(r, m, v))
#include FAST_LOOP
int  rsx_live_draw_enabled(void) { return 1; }
void rsx_live_draw_method(u32 m, u32 v) { rsx_dispatch_method_fast(&g.rsx, m, v); }
void rsx_live_draw_method_run(u32 m, u32 step, const u8* p, u32 n)
{ for (u32 i = 0; i < n; i++) rsx_dispatch_method_fast(&g.rsx, m + i * step, (u32)p[i * 4] << 24 | (u32)p[i * 4 + 1] << 16 | (u32)p[i * 4 + 2] << 8 | p[i * 4 + 3]); }
static u32 registers_written(void) { const u32 n = written; written = 0; return n; }

/* the game's addresses: all 4 GB, memory where something is touched (what a stray header does can go anywhere) */
#ifdef _WIN32
static LONG WINAPI on_touch(EXCEPTION_POINTERS* ep)
{
    const ULONG_PTR at = ep->ExceptionRecord->ExceptionInformation[1], b = (ULONG_PTR)vm_base;
    return ep->ExceptionRecord->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && at >= b && at - b < 0x100000000ull &&
           VirtualAlloc((void*)(at & ~(ULONG_PTR)0xFFFF), 0x10000, MEM_COMMIT, PAGE_READWRITE) ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH;
}
static uint8_t* address_space(void)
{ AddVectoredExceptionHandler(1, on_touch); return (uint8_t*)VirtualAlloc(NULL, 0x100000000ull, MEM_RESERVE, PAGE_READWRITE); }
#else
static uint8_t* address_space(void)
{ void* m = mmap(NULL, 0x100000000ull, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); return m == MAP_FAILED ? NULL : (uint8_t*)m; }
#endif

#define MAIN 0x40000000u                /* io 0 */
#define RING 0x0F100200u
#define LIST 0x0EBFDE04u
#define LISTED (40u * 4u)              /* registers a list sets */
#define PROG 0x00FD7C80u                /* where the inline transfers go: a fragment program's constants */
static const u32 to[5] = { 0x20, 0x40, 0x60, 0x200, 0x440 };
static u32 io;
static void word(u32 v) { vm_write32(MAIN + io, v); io += 4; }
static void transfer(u32 at, u32 value)     /* four words, as cellGcmSetFragmentProgramParameter writes them */
{
    word(0x00086300u); word(0x0000000Bu); word(0x10001000u); word(0x0004630Cu); word(at & ~63u);
    word(0x000CA304u); word((at & 63u) >> 2); word(0x00010004u); word(0x00010004u);
    word(0x0010A400u); for (u32 i = 0; i < 4; i++) word(value + i);
}
static void list(u32 stray)
{
    io = LIST;
    for (u32 p = 0; p < 40; p++) { word(!p && stray ? stray : 0x00100A00u + (p & 7u) * 16u); for (u32 i = 0; i < 4; i++) word(0x3F000000u + p * 4 + i); }
    word(0x00020000u);
}
static u32 frame(u32 start, u32 value)      /* returns where the third plain packet stands */
{
    static const u32 data[4] = { 1u, 0x00C62832u, 0u, 0x00ECB100u };      /* without their header: a JUMP, a CALL, a NOP, a header */
    u32 third = 0; io = start;
    for (u32 i = 0; i < 5; i++) { if (i == 2) third = io; word(0x00100A20u); for (u32 q = 0; q < 4; q++) word(i == 2 ? data[q] : value); transfer(PROG + to[i], value + i * 16); }
    word(LIST | 2u);
    for (u32 i = 0; i < 5; i++) transfer(PROG + 0x800u + to[i], value + 0x100u + i * 16);
    word(0x00040064u); word(0x30u); word(0x0004006Cu); word(value);
    return third;
}
static int labels(u32 value)               /* label 0x30 has it, and no other word of the labels anything */
{ for (u32 o = 0; o < 0x1000u; o += 4) if (vm_read32(GCM_LABEL_GUEST_BASE + o) != (o == 0x30u ? value : 0u)) return 0; return 1; }
static int walk(u32 put)
{ vm_write32(GCM_CONTROL_GUEST_ADDR + 0, put); for (int i = 0; i < 12 && s_fifo_getoff != put; i++) cellGcm_rsx_process_fifo(); return s_fifo_getoff == put; }
static int right(u32 value, u32 add, u32 n)
{ for (u32 i = 0; i < n; i++) for (u32 q = 0; q < 4; q++) if (vm_read32(MAIN + PROG + add + to[i] + q * 4) != value + i * 16 + q) return 0; return 1; }
static int whole(u32 value) { return right(value, 0, 5) && right(value + 0x100u, 0x800, 5) && labels(value); }

int main(void)
{
    static const u32 words[] = { 0x0F10042Cu, 0x0F70032Cu, 0x0F700230u, 0x0F1007B0u, 0x0F1008F0u, 0x0F1001ACu, 0x0F101F00u, 0x0F13A074u, 0x0F138004u,
                                 0x0F13A5E4u, 0x0F136004u, 0x0F13C004u, 0x0F8F1028u, 0x0FCFFFFCu };      /* the first ones are the ones that were found */
    int bad = 0;
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!(vm_base = address_space())) { puts("FAIL: no address space"); return 1; }
    rsx_dispatch_init(&g.rsx, NULL);
    cellGcmInit(0x100000, 0x100000, MAIN);
    for (u32 i = 1; i < 0x100; i++) { s_io_address_table[(MAIN >> 20) + i] = (u16)i; s_ea_address_table[i] = (u16)((MAIN >> 20) + i); }
    s_gcm_syscall_mode = 1;
    s_gcm2d.dst_dma = 0xFEED0001u;      /* the transfers go to main memory */
    s_fifo_getoff = RING;

    list(0); frame(RING, 0xA0000000u); registers_written();
    int ok = walk(io) && whole(0xA0000000u);
    const u32 healthy = registers_written();
    ok &= healthy == LISTED + 5 * 4 + 10 * 10;     /* a transfer sets ten */
    if (!ok) { printf("FAIL: the healthy frame (%u registers)\n", healthy); bad++; }

    for (u32 k = 0; k < sizeof words / sizeof words[0]; k++) for (int ring = 0; ring < 2; ring++) {
        const u32 w = words[k], v = 0xB0000000u + k * 0x20000u + (u32)ring * 0x10000u;
        s_fifo_getoff = RING; vm_write32(GCM_CONTROL_GUEST_ADDR + 0, RING);
        list(ring ? 0 : w);
        const u32 third = frame(RING, v), end = io;
        if (ring) vm_write32(MAIN + third, w);
        const int there = walk(end), first = registers_written();
        const int now = first == healthy - (ring ? 4 : LISTED) && whole(v);
        const int flag = s_nv309e.active;
        list(0); frame(end, v + 0x1000u);
        const int next = walk(io) && registers_written() == healthy && whole(v + 0x1000u);
        if (!there || !now || !next || flag) { bad++;
            printf("FAIL: %08X in the %s: %s, %d registers, this frame %s, the next %s, NV309E %d\n", w, ring ? "ring" : "list", there ? "arrived at put" : "did not arrive",
                   first, now ? "right" : "wrong", next ? "right" : "wrong", flag); }
    }

    unsigned executed = 0;
    list(0); io = RING; word(LIST | 2u); word(0x00040A20u); word(1u); const u32 end = io;
    for (u32 w = 0x0F100000u; w < 0x0FD00000u; w += 4) {
        if ((w & 0xFFFCu) == 0xA400u || (w & 0xFFFCu) == 0x8400u) continue;      /* colour words of an NV308A: these may be so many */
        vm_write32(MAIN + LIST, w); s_fifo_getoff = RING;
        if (!walk(end) || registers_written() != 1u || s_nv309e.active) { if (!executed++) printf("FAIL: %08X was executed\n", w); if (executed > 100) break; }
    }
    bad += executed != 0;

    list(0); frame(RING, 0xC0000000u);
    s_fifo_getoff = RING; gcm_fifo_resync_why("test", &s_fifo_getoff, io);
    if (s_fifo_getoff != io || !labels(0xC0000000u)) { bad++; printf("FAIL: a resync over a frame: label %08X\n", vm_read32(GCM_LABEL_GUEST_BASE + 0x30u)); }
    s_fifo_getoff = 0x1A000000u; s_fifo_calloff = LIST; s_nv309e.active = 1;        /* nothing is mapped there */
    if (!walk(io) || s_fifo_calloff || s_nv309e.active) { bad++; printf("FAIL: from an unmapped offset: return %08X, NV309E %d\n", s_fifo_calloff, s_nv309e.active); }
    printf("[gcm_stray_header] %s\n", bad ? "FAIL" : "PASS");
    return bad != 0;
}
