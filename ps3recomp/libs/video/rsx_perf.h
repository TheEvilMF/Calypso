// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#ifndef RSX_PERF_H
#define RSX_PERF_H
/* The performance display: one draw of small quads (letters out of a picture of glyphs, plain areas, the graph) over everything but the start
 * picture. A helper thread of the program (tm_perf.cpp) makes all that takes time: pipeline, letters, readings, the list of quads. The thread
 * that presents takes the time of every frame, copies about 3 KB and records the draw; it never compiles, never asks Windows for a load and
 * never waits for the helper. Off: one number is read, three times a frame.
 * Included once, by rsx_layers.h. */

#define PERF_RING    65536u                                           /* frames kept: a minute at up to 1,092 a second */
#define PERF_SECONDS 4                                                /* the graph's length */
#define PERF_BLOCK   ((u32)(sizeof(rsx_perf_quad) * RSX_PERF_QUADS + sizeof(u16) * RSX_PERF_COLS))      /* what a frame's draw reads: 3,072 bytes, the card wants steps of 256 */
#define PERF_BLOCKS  4u                                               /* used in turn; two frames are under way at most */

typedef struct { ID3D12Resource *tex, *up; u32 w, h, pitch, number; } perf_letters_t;
static volatile LONG g_perf_on;
static struct {
    /* the thread that presents */
    u32 ring[PERF_RING]; volatile LONG head;                          /* for every frame the microseconds since the one before (24 bits) and the pictures shown since then (8 bits); how many so far */
    LONGLONG entered, last; UINT presents, refreshes; int known;      /* the counter at this and at the last frame's entry; the screen's own counters */
    LONGLONG run, span; u32 cols; u32 sum[RSX_PERF_COLS], n[RSX_PERF_COLS]; u16 mean[RSX_PERF_COLS], most[RSX_PERF_COLS];      /* the graph: a column is a slice of time, `span` long; 0.05 ms */
    rsx_perf_page now; ID3D12Resource* tex; u32 letters, turn;
    /* the helper thread */
    rsx_perf_page page[3]; volatile LONG serial, anew;                /* the newest is page[serial % 3], 0 = none yet; anew: the clock starts again */
    perf_letters_t* volatile next;                                    /* letters that are not on the card yet */
    volatile LONG lost;                                               /* those on the card may be empty: the helper is to hand them over again */
    ID3D12RootSignature* rs; ID3D12Resource* blocks; u8* mem; ID3D12PipelineState* volatile pso[3];      /* one for each kind of window: SDR, HDR10, scRGB */
} g_perf;

/* ---- the clock -------------------------------------------------------------------------------------------------- */
/* Entry of a present: the moment tools/spike_census.py measures frames at, so the display says the same as our tests. */
static void ld_perf_enter(void) { if (g_perf_on) { LARGE_INTEGER q; QueryPerformanceCounter(&q); g_perf.entered = q.QuadPart; } }
/* A film presents, or nobody sees the window: that time does not count, the next frame starts anew. */
static void ld_perf_pause(void) { g_perf.last = 0; g_perf.known = 0; }
static void perf_clear_graph(void)
{
    g_perf.run = 0; memset(g_perf.sum, 0, sizeof g_perf.sum); memset(g_perf.n, 0, sizeof g_perf.n);
    memset(g_perf.mean, 0, sizeof g_perf.mean); memset(g_perf.most, 0, sizeof g_perf.most);
}
static u16 perf_unit(u32 us) { return us > 3276000u ? 65535u : (u16)((us + 25u) / 50u); }
static void perf_graph(LONGLONG ticks, u32 us)      /* every slice of time this frame covers gets its length */
{
    if (!g_perf.cols) return;
    const LONGLONG cols = g_perf.cols, before = g_perf.run / g_perf.span, to = (g_perf.run + ticks) / g_perf.span; LONGLONG from = before;
    g_perf.run += ticks; if (to - from >= cols) from = to - cols + 1;
    for (LONGLONG i = from; i <= to; i++) {
        const u32 c = (u32)(i % cols);
        if (i > before) g_perf.sum[c] = g_perf.n[c] = g_perf.most[c] = 0;
        g_perf.sum[c] += us; g_perf.n[c]++;
        g_perf.mean[c] = perf_unit(g_perf.sum[c] / g_perf.n[c]); if (g_perf.most[c] < perf_unit(us)) g_perf.most[c] = perf_unit(us);
    }
}
/* The screen's own counters. The question goes to the driver on the thread that presents: when it took over 1 ms three times it is not asked again
 * in this run. Then every picture made counts as shown, and the helper shows no more of them than the screen has steps (tm_perf.cpp). */
static int perf_screen(DXGI_FRAME_STATISTICS* s)
{
    static int slow; static LONGLONG ms;
    if (slow >= 3) return 0;
    if (!ms) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); ms = f.QuadPart / 1000; }
    LARGE_INTEGER a, b; QueryPerformanceCounter(&a);
    const int ok = SUCCEEDED(g.swap->lpVtbl->GetFrameStatistics(g.swap, s));
    QueryPerformanceCounter(&b);
    if (b.QuadPart - a.QuadPart > ms && ++slow == 3)
        fprintf(stderr, "[perf] the question for the screen's counters took over 1 ms three times, %.1f ms now: not asked again in this run\n", (double)(b.QuadPart - a.QuadPart) / (double)ms);
    return ok;
}
static void ld_perf_after(void)      /* the frame has been presented */
{
    if (!g_perf_on || !g_perf.entered) return;
    static double us; if (!us) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); us = 1e6 / (double)f.QuadPart; }
    const LONGLONG t = g_perf.entered; g_perf.entered = 0;
    if (g_perf.anew) { g_perf.anew = 0; ld_perf_pause(); perf_clear_graph(); }
    if (IsIconic((HWND)g_ld_hwnd)) { ld_perf_pause(); return; }
    /* Where whole pictures are shown, one that is finished before the screen's next step is thrown away for a newer one: counted is what
     * reached the screen. With a variable refresh rate that is every one of them. */
    u32 shown = 1; DXGI_FRAME_STATISTICS s;
    if (!ld_present_flags() && perf_screen(&s)) {
        if (g_perf.known) { const UINT a = s.PresentCount - g_perf.presents, b = s.PresentRefreshCount - g_perf.refreshes; shown = a < b ? a : b; if (shown > 255u) shown = 1; }
        g_perf.presents = s.PresentCount; g_perf.refreshes = s.PresentRefreshCount; g_perf.known = 1;
    } else g_perf.known = 0;
    if (g_perf.last) {
        const double d = (double)(t - g_perf.last) * us; const u32 v = d > 16e6 ? 16000000u : (u32)(d + 0.5); const LONG h = g_perf.head;
        g_perf.ring[(u32)h % PERF_RING] = v | shown << 24; InterlockedExchange(&g_perf.head, h + 1);
        perf_graph(t - g_perf.last, v);
    }
    g_perf.last = t;
}

/* ---- drawing: the thread that presents ------------------------------------------------------------------------- */
static void ld_perf_again(void) { if (g_perf.tex) { g_perf.letters = 0; InterlockedExchange(&g_perf.lost, 1); } }      /* not drawn until there are new ones */
static int perf_ready(void)
{
    if (g_perf.next) {
        perf_letters_t* const p = (perf_letters_t*)InterlockedExchangePointer((PVOID volatile*)&g_perf.next, NULL);
        if (p) {
            if (g_perf.tex) retire_texture(g_perf.tex);
            g_perf.tex = p->tex; g_perf.letters = p->number; srv_write(SRV_PERF_SLOT, p->tex);
            lay_copy(p->tex, p->up, p->w, p->h, p->pitch, DXGI_FORMAT_R8G8_UNORM); free(p);
        }
    }
    /* the newest page; the helper begins to write over it only with the second one after it */
    for (LONG s = g_perf.serial, b; s; s = b) { g_perf.now = g_perf.page[(u32)s % 3u]; _ReadWriteBarrier(); b = g_perf.serial; if (b - s < 2) break; }
    const rsx_perf_page* const p = &g_perf.now;
    if (p->cols && p->cols != g_perf.cols) {
        LARGE_INTEGER f; QueryPerformanceFrequency(&f); g_perf.cols = p->cols; g_perf.span = f.QuadPart * PERF_SECONDS / p->cols; perf_clear_graph();
    }
    return g_perf.pso[g_ld_hdr] && g_perf.tex && p->n && p->letters == g_perf.letters && p->w == g.bb_w && p->h == g.bb_h;      /* the window has another size now: the helper is at work on new letters */
}
static void perf_draw(void)      /* the back buffer is the target, the heaps are set (ld_layers_draw) */
{
    const rsx_perf_page* const p = &g_perf.now; const D3D12_GPU_DESCRIPTOR_HANDLE table = lay_table(SRV_PERF_SLOT);
    if (!table.ptr) return;
    const u32 at = g_perf.turn++ % PERF_BLOCKS * PERF_BLOCK; u16 col[RSX_PERF_COLS]; const u16 late = perf_unit((u32)(p->late_ms * 1000.0f));
    memcpy(g_perf.mem + at, p->q, sizeof p->q[0] * p->n);
    if (p->cols) {      /* oldest first; a column shows the mean of its frames, or the longest one when that was late: a hitch is never averaged away */
        u32 k = (u32)((g_perf.run / g_perf.span + 1) % p->cols);
        for (u32 i = 0; i < p->cols; i++) { col[i] = g_perf.most[k] > late ? g_perf.most[k] : g_perf.mean[k]; if (++k == p->cols) k = 0; }
        memcpy(g_perf.mem + at + sizeof p->q, col, sizeof col[0] * p->cols);
    }
    const float c[12] = { 2.0f / (float)g.bb_w, 2.0f / (float)g.bb_h, g_hdr_v.white, p->k,
                          (float)p->cols, (float)p->colw, (float)p->graph_h, (float)p->graph_rim, p->target_ms * 20.0f, p->top_ms * 20.0f, (float)late, 0.0f };
    const D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)g.bb_w, (float)g.bb_h, 0.0f, 1.0f };
    g.list->lpVtbl->SetPipelineState(g.list, g_perf.pso[g_ld_hdr]); g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_perf.rs);
    const int told = ld_numbers_set(0, c, 12);
    g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 1, g_perf.blocks->lpVtbl->GetGPUVirtualAddress(g_perf.blocks) + at);
    g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 2, table);
    g.list->lpVtbl->RSSetViewports(g.list, 1, &vp);
    g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    if (told) g.list->lpVtbl->DrawInstanced(g.list, 4, p->n, 0, 0);
}

/* ---- what the helper thread calls ------------------------------------------------------------------------------ */
void rsx_live_draw_perf_on(int on) { if (on && !g_perf_on) g_perf.anew = 1; InterlockedExchange(&g_perf_on, on != 0); }
void rsx_live_draw_perf_page(const rsx_perf_page* p) { const LONG s = g_perf.serial + 1; g_perf.page[(u32)s % 3u] = *p; InterlockedExchange(&g_perf.serial, s); }
u32  rsx_live_draw_perf_ring(const u32** ring) { *ring = g_perf.ring; return (u32)g_perf.head; }
int  rsx_live_draw_perf_letters(const u8* rg, u32 w, u32 h, u32 number)
{
    perf_letters_t* p = g.ready ? (perf_letters_t*)calloc(1, sizeof *p) : NULL;
    if (!p) return 0;
    p->w = w; p->h = h; p->number = number;
    p->up = lay_staging(rg, w, h, 2u, &p->pitch); p->tex = p->up ? lay_texture(w, h, DXGI_FORMAT_R8G8_UNORM) : NULL;
    const int ok = p->tex != NULL;
    if (ok) InterlockedExchange(&g_perf.lost, 0);
    if (ok) p = (perf_letters_t*)InterlockedExchangePointer((PVOID volatile*)&g_perf.next, p);
    if (p) { if (p->tex) p->tex->lpVtbl->Release(p->tex); if (p->up) p->up->lpVtbl->Release(p->up); free(p); }      /* these failed, or were never taken */
    return ok;
}
int rsx_live_draw_perf_open(void)
{
    const int hdr = g_ld_hdr;
    /* No sampler: a quad lies on whole pixels, so the letters are read one to one. */
    static const char src[] =
        "#define PAPER paper\n"
        "cbuffer C : register(b0) { float2 px; float paper, k; float cols, colw, gh, rim; float target, top, late, spare; };\n"      /* px: 2 / window; k: pixels in a unit; times in 0.05 ms */
        "cbuffer Q : register(b1) { uint4 q[128]; uint4 g[64]; };\n"
        "Texture2D<float2> t0 : register(t0);\n"      /* how much of the pixel is letter; letter or its black edge */
        "struct V { float4 p : SV_Position; nointerpolation uint4 q : Q; };\n"
        "V vs(uint v : SV_VertexID, uint i : SV_InstanceID) {\n"
        "    const uint4 a = q[i]; const float2 at = float2(a.x & 0xFFFF, a.x >> 16) + float2(v & 1, v >> 1) * float2(a.y & 0xFFFF, a.y >> 16);\n"
        "    V o; o.p = float4(at.x * px.x - 1, 1 - at.y * px.y, 0, 1); o.q = a; return o; }\n"
        LAY_HLSL
        "float t(int i) { i = clamp(i, 0, int(cols) - 1); return float((g[i >> 3][(i >> 1) & 3] >> ((i & 1) * 16)) & 0xFFFF); }\n"
        "float up(int i) { return min(t(i) / top, 1) * gh; }\n"
        "void over(inout float4 o, float3 c, float a) { o = float4(c * a, a) + o * (1 - a); }\n"
        "float4 graph(float2 p, float3 ink) {\n"      /* the numbers: draw.js, perfFull */
        "    const float3 bone = float3(0.788, 0.733, 0.627), red = float3(0.910, 0.271, 0.173);\n"
        "    const float2 at = float2(p.x + 0.5, rim + gh - p.y - 0.5);\n"      /* from the left end of the base line, upwards */
        "    const float f = at.x / colw - 0.5, high = at.y > 0; const int i = int(floor(f)); float4 o = 0;\n"
        "    over(o, bone, 0.13 * high * saturate(lerp(up(i), up(i + 1), frac(f)) - at.y + 0.5));\n"
        "    const float dash = max(1, round(0.8 * k)), low = round(target / top * gh - dash / 2);\n"
        "    if (at.y > low && at.y < low + dash && fmod(at.x, 8.4 * k) < 5 * k) over(o, bone, 0.62);\n"
        "    float d = 1e6, a = 0;\n"
        "    for (int j = i - 2; j <= i + 2; j++) {\n"
        "        const float2 m = float2((j + 0.5) * colw, up(j)), s = float2(colw, up(j + 1) - m.y);\n"
        "        if (j >= 0 && j + 1 < int(cols)) d = min(d, length(at - m - s * saturate(dot(at - m, s) / dot(s, s))));\n"
        "        if (j >= 0 && j < int(cols) && t(j) > late) a = max(a, saturate(max(1, 1.1 * k) / 2 + 0.5 - abs(at.x - m.x)) * saturate(m.y - at.y + 0.5)); }\n"
        "    over(o, ink, saturate(max(1, k) / 2 + 0.5 - d));\n"
        "    over(o, red, a * high);\n"
        "    if (at.y < 0 && at.y > -max(1, round(0.6 * k))) over(o, bone, 0.35);\n"
        "    return o; }\n"
        "float4 ps(V i) : SV_Target {\n"
        "    const float2 p = floor(i.p.xy) - float2(i.q.x & 0xFFFF, i.q.x >> 16); const float4 c = float4(i.q.w & 255, (i.q.w >> 8) & 255, (i.q.w >> 16) & 255, i.q.w >> 24) / 255.0;\n"
        "    if (i.q.z == 0xFFFFFFFFu) return put(c.rgb * c.a, c.a);\n"
        "    if (i.q.z == 0xFFFFFFFEu) { const float4 o = graph(p, c.rgb); return put(o.rgb, o.a); }\n"
        "    const float2 l = t0.Load(int3(uint2(i.q.z & 0xFFFF, i.q.z >> 16) + uint2(p), 0));\n"
        "    return put(c.rgb * l.x * c.a, l.y * c.a); }\n";
    if (g_perf.pso[hdr]) return 1;
    if (!g.ready) return 0;
    if (!g_perf.rs) {
        D3D12_DESCRIPTOR_RANGE range = {0}; range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; range.NumDescriptors = 1;
        D3D12_ROOT_PARAMETER rp[3] = {0};
        ld_numbers_param(&rp[0], 0, 12, D3D12_SHADER_VISIBILITY_ALL);
        rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; rp[1].Descriptor.ShaderRegister = 1;
        rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[2].DescriptorTable.NumDescriptorRanges = 1; rp[2].DescriptorTable.pDescriptorRanges = &range;
        rp[2].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
        D3D12_ROOT_SIGNATURE_DESC rd = {0}; rd.NumParameters = 3; rd.pParameters = rp; ID3DBlob *sig = NULL, *err = NULL;
        if (SUCCEEDED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err)))
            g.dev->lpVtbl->CreateRootSignature(g.dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&g_perf.rs);
        if (sig) sig->lpVtbl->Release(sig); if (err) err->lpVtbl->Release(err);
    }
    if (!g_perf.blocks) g_perf.blocks = ld_guest_buffer(D3D12_HEAP_TYPE_UPLOAD, PERF_BLOCK * PERF_BLOCKS);
    if (!g_perf.blocks || (!g_perf.mem && FAILED(g_perf.blocks->lpVtbl->Map(g_perf.blocks, 0, NULL, (void**)&g_perf.mem)))) return 0;
    g_perf.pso[hdr] = lay_pipeline(g_perf.rs, src, sizeof src - 1u, "perf", hdr);      /* last: from here on it is drawn */
    return g_perf.pso[hdr] != NULL;
}

/* How often the screen the window is on shows a new picture. */
static double ld_screen_hz(void)
{
    static double hz; static volatile LONG seen = -1; static HMONITOR of;
    const LONG no = g_ld_screen_no; const HMONITOR mon = g_ld_hwnd ? MonitorFromWindow((HWND)g_ld_hwnd, MONITOR_DEFAULTTOPRIMARY) : NULL;
    if (seen == no && of == mon) return hz;
    MONITORINFOEXA mi; memset(&mi, 0, sizeof mi); mi.cbSize = sizeof mi; DEVMODEA dm; memset(&dm, 0, sizeof dm); dm.dmSize = sizeof dm;
    const int ok = mon && GetMonitorInfoA(mon, (MONITORINFO*)&mi) && EnumDisplaySettingsA(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1;
    hz = ok ? (double)dm.dmDisplayFrequency : 60.0; of = mon; seen = no;
    return hz;
}
/* The frame rate the settings allow: the frame cap, or what the way to present makes of the screen's rate. */
double rsx_live_draw_target_fps(void)
{
    const int mode = ld_present_mode(); const double cap = ld_fps_limit(), hz = ld_screen_hz();
    if (mode == 3) return cap > 0.0 ? cap : hz - 4.0;
    const double most = mode == 2 ? hz / 2.0 : hz;
    return cap > 0.0 && cap < most ? cap : most;
}
int rsx_live_draw_perf_facts(rsx_perf_facts* f)
{
    if (!g.ready || !g.dev) return 0;
    const u32 sq = ld_scale_for(g.width, g.height); LUID luid; g.dev->lpVtbl->GetAdapterLuid(g.dev, &luid);
    f->target = rsx_live_draw_target_fps(); f->refresh = ld_present_flags() ? 0.0 : ld_screen_hz();
    f->w = g.bb_w; f->h = g.bb_h; f->scene_w = 2u * LD_SA(sq) * LD_SV(sq); f->scene_h = 180u * LD_SV(sq);      /* the number of the page's row RESOLUTION, a multiple of 1280 x 720 */
    memcpy(&f->adapter, &luid, sizeof f->adapter); f->lost = (int)g_perf.lost;
    return 1;
}
#endif
