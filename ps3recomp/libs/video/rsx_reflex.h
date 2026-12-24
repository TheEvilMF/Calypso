#ifndef RSX_REFLEX_H
#define RSX_REFLEX_H
/* Low latency: the title's frame waits at its very start, before it reads the controller, for as long as the
 * finished picture would have waited later on. On a GeForce card that is NVIDIA Reflex (NVAPI's Sleep and latency
 * markers); on any other card the frame limiter runs at that place instead of in front of Present.
 *
 *   LD_REFLEX=0 off (default), 1 on, 2 on and the graphics card's clock kept up ("boost")
 *   LD_REFLEX_LOG=1: every 1200 frames how long a frame took from its start to its Present and to the end of its
 *                    drawing on the card
 *
 * The title's code calls rsx_reflex_frame_begin() at the start of a frame (its own thread) and the runtime
 * rsx_reflex_flip_request(buffer) where the title hands the frame over; the present thread finds the frame's
 * number again by its display buffer. Included once, by rsx_live_draw.c.
 *
 * The structures and function numbers are those of NVIDIA's nvapi.h / nvapi_interface.h (MIT,
 * Copyright (c) 2019-2026 NVIDIA CORPORATION & AFFILIATES); the library itself comes with the driver. */

typedef struct { u32 version; u8 low_latency, boost; u32 min_interval_us; u8 use_markers, min_queue; u8 rsvd[30]; } rx_sleep_mode_t;
typedef struct { u32 version; u64 frame; int type; u64 rsvd0; u8 rsvd[56]; } rx_marker_t;
typedef struct {
    u64 id, input, sim0, sim1, submit0, submit1, present0, present1, drv0, drv1, os0, os1, gpu0, gpu1;
    u32 gpu_active_us, gpu_frame_us; u64 camera; u32 copy_us, ai_us; u8 rsvd[104];
} rx_report_t;
typedef struct { u32 version; rx_report_t r[64]; u8 rsvd[32]; } rx_latency_t;
#define RX_VER(t) ((u32)sizeof(t) | (1u << 16))
enum { RX_SIM_START = 0, RX_SIM_END = 1, RX_SUBMIT_START = 2, RX_SUBMIT_END = 3, RX_PRESENT_START = 4, RX_PRESENT_END = 5 };

static struct {
    int init, nv, log;                    /* nv: the driver has it and took the mode */
    volatile LONG want, have;             /* the mode asked for and the one set; -1: not yet */
    double limit;                         /* the frame cap the driver was given */
    volatile LONG64 sim;                  /* the frame the title is working on */
    volatile LONG64 of_buffer[8];         /* the frame in each display buffer */
    u64 ended, shown;                     /* the last frame whose work ended / that was presented */
    int (__cdecl* sleep)(IUnknown*);
    int (__cdecl* set_mode)(IUnknown*, rx_sleep_mode_t*);
    int (__cdecl* marker)(IUnknown*, rx_marker_t*);
    int (__cdecl* latency)(IUnknown*, rx_latency_t*);
    LONGLONG begun[64]; double sum, worst; u32 n;
} g_rx = { .want = -1, .have = -1 };

static double ld_fps_limit(void);
static void ld_fps_limit_wait(void);

static void rx_init(void)
{
    g_rx.init = 1;
    if (g_rx.want < 0) { const char* e = getenv("LD_REFLEX"); const int v = e ? atoi(e) : 0; g_rx.want = v < 0 ? 0 : v > 2 ? 2 : v; }
    { const char* e = getenv("LD_REFLEX_LOG"); g_rx.log = e && atoi(e) != 0; }
    HMODULE dll = LoadLibraryExA("nvapi64.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!dll) return;
    void* (__cdecl* query)(u32) = (void* (__cdecl*)(u32))(void*)GetProcAddress(dll, "nvapi_QueryInterface");
    if (!query) return;
    int (__cdecl* start)(void) = (int (__cdecl*)(void))query(0x0150e828u);
    if (!start || start() != 0) return;
    g_rx.sleep    = (int (__cdecl*)(IUnknown*))query(0x852cd1d2u);
    g_rx.set_mode = (int (__cdecl*)(IUnknown*, rx_sleep_mode_t*))query(0xac1ca9e0u);
    g_rx.marker   = (int (__cdecl*)(IUnknown*, rx_marker_t*))query(0xd9984c05u);
    g_rx.latency  = (int (__cdecl*)(IUnknown*, rx_latency_t*))query(0x1a587f9cu);
    g_rx.nv = g_rx.sleep && g_rx.set_mode && g_rx.marker;
}
static void rx_mark(u64 frame, int type)
{
    if (!g_rx.nv || !frame || (g_rx.have <= 0 && !g_rx.log)) return;
    rx_marker_t m; memset(&m, 0, sizeof m); m.version = RX_VER(rx_marker_t); m.frame = frame; m.type = type;
    g_rx.marker((IUnknown*)g.dev, &m);
}
/* The rate the driver is told to hold (0: none). With V-Sync and no cap it was told nothing, and its sleep of 3.5 ms
 * a frame swung up to 7 now and then, five slow frames in 24 s (runs/rx_5). Now it hears what the screen shows, one more than that: never too slow by rounding
 * (optimization 20). */
static double rx_limit(void)
{
    const double cap = ld_fps_limit(); const int mode = ld_present_mode();
    if ((mode != 1 && mode != 2) || !ld_opt(20)) return cap;
    const double most = rsx_live_draw_target_fps();
    return cap > 0.0 && cap <= most ? cap : most + 1.0;
}
static void rx_apply(void)
{
    const LONG mode = g_rx.want;
    g_rx.limit = rx_limit();
    if (g_rx.nv) {
        rx_sleep_mode_t p; memset(&p, 0, sizeof p); p.version = RX_VER(rx_sleep_mode_t);
        p.low_latency = mode > 0; p.boost = mode == 2; p.use_markers = mode > 0;
        const double lim = mode > 0 ? g_rx.limit : 0.0;
        p.min_interval_us = lim > 0.0 ? (u32)(1e6 / lim + 0.5) : 0u;
        const int r = g_rx.set_mode((IUnknown*)g.dev, &p);
        if (r != 0) { g_rx.nv = 0; fprintf(stderr, "[reflex] the driver refused (%d): not used\n", r); }
        else fprintf(stderr, "[reflex] NVIDIA Reflex %s\n", mode == 2 ? "on, boost" : mode ? "on" : "off");
    } else if (mode > 0)
        fprintf(stderr, "[reflex] no NVIDIA Reflex here: %s\n", ld_fps_limit() > 0.0 ? "the frame cap waits at the start of a frame" : "nothing to do without a frame cap");
    g_rx.have = mode;
}
/* low latency wants the frame cap at the start of the title's frame, not in front of Present */
static int rx_owns_limit(void) { return g_rx.have > 0; }

void rsx_reflex_set(int mode) { InterlockedExchange(&g_rx.want, mode < 0 ? 0 : mode > 2 ? 2 : mode); }

/* the title's own thread, at the start of its frame */
void rsx_reflex_frame_begin(void)
{
    if (!g.ready || !g.dev) return;
    if (!g_rx.init) rx_init();
    if (g_rx.want != g_rx.have || (g_rx.have > 0 && rx_limit() != g_rx.limit)) rx_apply();
    if (g_rx.have > 0) { if (g_rx.nv) g_rx.sleep((IUnknown*)g.dev); else ld_fps_limit_wait(); }
    const u64 id = (u64)InterlockedIncrement64(&g_rx.sim);
    { LARGE_INTEGER q; QueryPerformanceCounter(&q); g_rx.begun[id & 63u] = q.QuadPart; }
    rx_mark(id, RX_SIM_START);
}
/* the title hands a frame over: it will be shown from this display buffer */
void rsx_reflex_flip_request(u32 buffer)
{
    const u64 id = (u64)g_rx.sim;
    if (!id || buffer >= 8u) return;
    g_rx.of_buffer[buffer] = (LONG64)id;
    if (g_rx.ended != id) { g_rx.ended = id; rx_mark(id, RX_SIM_END); }
}
static u64 rx_present_begin(u32 buffer)
{
    const u64 id = buffer < 8u ? (u64)g_rx.of_buffer[buffer] : 0u;
    if (!id || id <= g_rx.shown) return 0;
    g_rx.shown = id;
    rx_mark(id, RX_SUBMIT_END); rx_mark(id, RX_PRESENT_START);
    return id;
}
static void rx_present_end(u64 id)
{
    if (!id) return;
    rx_mark(id, RX_PRESENT_END); rx_mark(id + 1u, RX_SUBMIT_START);
    if (!g_rx.log) return;
    LARGE_INTEGER q, f; QueryPerformanceCounter(&q); QueryPerformanceFrequency(&f);
    const double ms = (double)(q.QuadPart - g_rx.begun[id & 63u]) * 1e3 / (double)f.QuadPart;
    g_rx.sum += ms; if (ms > g_rx.worst) g_rx.worst = ms;
    if (++g_rx.n < 1200u) return;
    double gpu = 0.0; u32 k = 0;
    static rx_latency_t l;
    if (g_rx.nv && g_rx.latency) {
        memset(&l, 0, sizeof l); l.version = RX_VER(rx_latency_t);
        if (g_rx.latency((IUnknown*)g.dev, &l) == 0)
            for (u32 i = 0; i < 64u; i++) if (l.r[i].sim0 && l.r[i].gpu1 > l.r[i].sim0) { gpu += (double)(l.r[i].gpu1 - l.r[i].sim0) * 1e-3; k++; }
    }
    fprintf(stderr, "[reflex] mode %ld: start of a frame to its Present %.2f ms on average, %.1f at most; to the end of its drawing %.2f ms (%u frames)\n",
            (long)g_rx.have, g_rx.sum / g_rx.n, g_rx.worst, k ? gpu / k : 0.0, k);
    g_rx.sum = g_rx.worst = 0.0; g_rx.n = 0;
}
#endif
