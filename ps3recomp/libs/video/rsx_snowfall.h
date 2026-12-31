// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_snowfall.h: snow that lies and snow that falls, on every map (g_wx.kind == WX_SNOW; rsx_weather.h), by day and by night, with Evil HD and without. Only the picture: grip, bots and damage know nothing of it.
 * Included by rsx_evil_parts.h behind rsx_rain.h; the render thread only.
 *
 *   it lies    at EV_GBUF, before there is any light: for every pixel that looks up and has the sky over it (rsx_above.h) how deep the snow is there and which way its own surface looks (ps_lie), then that goes over the title's
 *              colour, gloss, normal and mirror light in one pass (ps_put). So sun, lamps, fire and shadows light it by themselves. Not on what has a number (cars, things that move).
 *   it falls   at EV_SCENE: flakes in two boxes around the eye, each with its own place in the world, lit by the sky and the lamps, drawn out by the speed of the camera.
 *
 * Numbers for tuning: LD_WX_LIVE_TEST=<file> (wx_live): snow.deep, snow.fall, snow.lie=0, snow.flakes=0. LD_SNOW_HLSL_TEST=<file.hlsl>: the shaders out of this file, again whenever it changes. */
#ifndef RSX_SNOWFALL_H
#define RSX_SNOWFALL_H
#include "rsx_above.h"          /* where the sky is open */
#include "rsx_snowfall_hlsl.h"
enum { SNF_LIE, SNF_PUT, SNF_FLAKE, SNF_FORM, SNF_TRACK, SNF_FILL, SNF_DUST, SNF_N };
enum { SNF_NOISE = 512, SNF_WIDE = 2048, SNF_ROWS = 64, SNF_TRACKS = 2048, SNF_CARS = 18, SNF_STRIPES = 72, SNF_U = 36 };
#define SNF_ROUND 820.0f                  /* feet once round the picture of the tracks: farther away than that nobody sees a track twice */
#define SNF_TM_WHEELS 0x00F3B410u         /* the title's list of wheels by car: x, y, z, radius of the front left, rear left, front right, rear right one; 0x90 bytes a car from type 900 on */
typedef struct { const char *vs, *ps; int n, blend; DXGI_FORMAT fmt; } snf_kind;      /* blend 1: laid over, its colour times its share already; 2: the greater one stays; 3: taken away */
static const snf_kind g_snf_kind[SNF_N] = {
    [SNF_LIE] = { "ev_vs", "ps_lie", 1, 0, DXGI_FORMAT_R8G8B8A8_UNORM }, [SNF_PUT] = { "ev_vs", "ps_put", 4, 1, DXGI_FORMAT_R8G8B8A8_UNORM }, [SNF_FLAKE] = { "vs_flake", "ps_flake", 1, 1, DXGI_FORMAT_R16G16B16A16_FLOAT },
    [SNF_FORM] = { "ev_vs", "ps_form", 1, 0, DXGI_FORMAT_R16G16_UNORM }, [SNF_TRACK] = { "vs_track", "ps_track", 1, 2, DXGI_FORMAT_R8_UNORM }, [SNF_FILL] = { "ev_vs", "ps_fill", 1, 3, DXGI_FORMAT_R8_UNORM },
    [SNF_DUST] = { "ev_vs", "ps_dust", 1, 0, DXGI_FORMAT_R16G16B16A16_FLOAT },
};
static struct {
    ID3D12PipelineState* pso[SNF_N]; int bad, made; ev_tex noise; double last, clock; float dt, bigger; u32 frame, scene;
    ev_tex* wide; u32 row, round, level; int wide_there;      /* the level's wide picture: how far it is made */
    float things[32][4]; int n_things;      /* what is no part of the level: a ball around each */
    float shown; ULONGLONG since, was;
    ev_tex* tracks; u32 stamped, lay; float fill; struct { u32 v; float at[4][2]; int there; } car[SNF_CARS]; float stripe[SNF_STRIPES][8]; int stripes;
} g_snf;

static HRESULT snf_compile(const char* text, size_t n, int kind, int pixel, ID3DBlob** out, ID3DBlob** err)      /* pixel 0: its vertex shader */
{
    const size_t hl = sizeof g_ev_head - 1; char* all = malloc(hl + n); if (!all) return E_OUTOFMEMORY; memcpy(all, g_ev_head, hl); memcpy(all + hl, text, n);
    const HRESULT hr = ld_compile(all, hl + n, "snowfall", NULL, NULL, pixel ? g_snf_kind[kind].ps : g_snf_kind[kind].vs, pixel ? "ps_5_0" : "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, err); free(all); return hr;
}
enum { SNOWFALL_SHADERS = SNF_N * 2 };                                               /* how many snowfall_shader has: made before the first match (rsx_prepare.h) */
static HRESULT snowfall_shader(int i, ID3DBlob** out, ID3DBlob** err) { return snf_compile(g_snf_hlsl, sizeof g_snf_hlsl - 1u, i >> 1, i & 1, out, err); }
static int snf_pipes(ID3D12PipelineState** o, const char* text, size_t n, int one)      /* one: only the first that is not there yet */
{
    for (int i = 0; i < SNF_N; i++) {
        if (o[i]) continue;
        const double t0 = ev_long(0, 0, 0); const snf_kind* k = &g_snf_kind[i]; ID3DBlob *vs = NULL, *ps = NULL, *err = NULL; HRESULT hr = snf_compile(text, n, i, 0, &vs, &err); if (SUCCEEDED(hr)) hr = snf_compile(text, n, i, 1, &ps, &err);
        if (SUCCEEDED(hr)) {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {0}; d.pRootSignature = g_ev.rs; d.VS.pShaderBytecode = vs->lpVtbl->GetBufferPointer(vs); d.VS.BytecodeLength = vs->lpVtbl->GetBufferSize(vs); d.PS.pShaderBytecode = ps->lpVtbl->GetBufferPointer(ps); d.PS.BytecodeLength = ps->lpVtbl->GetBufferSize(ps);
            d.BlendState.IndependentBlendEnable = k->n > 1;
            for (int r = 0; r < k->n; r++) { D3D12_RENDER_TARGET_BLEND_DESC* q = &d.BlendState.RenderTarget[r]; q->RenderTargetWriteMask = i == SNF_PUT && r != 1 ? 7 : k->blend ? 15 : 15; if (k->blend) { q->BlendEnable = TRUE; q->SrcBlend = D3D12_BLEND_ONE; q->DestBlend = q->DestBlendAlpha = k->blend > 1 ? D3D12_BLEND_ONE : D3D12_BLEND_INV_SRC_ALPHA; q->SrcBlendAlpha = k->blend > 1 ? D3D12_BLEND_ONE : D3D12_BLEND_ZERO; q->BlendOp = q->BlendOpAlpha = k->blend == 2 ? D3D12_BLEND_OP_MAX : k->blend == 3 ? D3D12_BLEND_OP_REV_SUBTRACT : D3D12_BLEND_OP_ADD; } d.RTVFormats[r] = k->fmt; }
            if (i == SNF_PUT) d.BlendState.RenderTarget[1].SrcBlendAlpha = D3D12_BLEND_BLEND_FACTOR;      /* how sharp the snow shines: one number for all of it (below) */
            if (i == SNF_FLAKE) d.BlendState.RenderTarget[0].RenderTargetWriteMask = 7;
            d.SampleMask = ~0u; d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.NumRenderTargets = (UINT)k->n; d.SampleDesc.Count = 1;
            hr = g.dev->lpVtbl->CreateGraphicsPipelineState(g.dev, &d, &IID_ID3D12PipelineState, (void**)&o[i]);
        }
        (void)ev_long("snow", k->ps, t0); if (FAILED(hr)) fprintf(stderr, "[weather] snow %s: 0x%08lX %s\n", k->ps, (unsigned long)hr, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "");
        if (vs) vs->lpVtbl->Release(vs); if (ps) ps->lpVtbl->Release(ps); if (err) err->lpVtbl->Release(err); if (FAILED(hr)) return 0; if (one) return 1;
    }
    return 1;
}

/* ---- the picture of noise: four kinds, each fits onto itself at its edges; with all smaller levels ---- */
static u32 snf_mix(u32 h) { h ^= h >> 16; h *= 0x7FEB352Du; h ^= h >> 15; h *= 0x846CA68Bu; return h ^ h >> 16; }
static float snf_dice(int x, int y, int px, int py, u32 seed) { x = (x % px + px) % px; y = (y % py + py) % py; return (float)(snf_mix((u32)x * 73856093u ^ (u32)y * 19349663u ^ seed * 83492791u) >> 8) / 16777216.0f; }
static float snf_soft(float x, float y, int px, int py, u32 seed)      /* px, py: how many lumps go once round */
{
    x *= (float)px; y *= (float)py; const int i = (int)floorf(x), j = (int)floorf(y); float u = x - (float)i, v = y - (float)j; u = u * u * u * (u * (u * 6 - 15) + 10); v = v * v * v * (v * (v * 6 - 15) + 10);
    const float a = snf_dice(i, j, px, py, seed), b = snf_dice(i + 1, j, px, py, seed), c = snf_dice(i, j + 1, px, py, seed), d = snf_dice(i + 1, j + 1, px, py, seed); return a + (b - a) * u + (c - a) * v + (a - b - c + d) * u * v;
}
static float snf_many(float x, float y, int px, int py, int n, float less, u32 seed) { float s = 0, a = 1, all = 0; for (int k = 0; k < n; k++, px *= 2, py *= 2, a *= less) { s += a * snf_soft(x, y, px, py, seed + (u32)k); all += a; } return s / all; }
static float* snf_think(void)      /* its numbers, about a tenth of a second: the first call works them out, the next one hands them over (snf_warm) */
{
    static float* kept; if (kept) { float* f = kept; kept = NULL; return f; } const u32 N = SNF_NOISE; float* f = malloc((size_t)N * N * 16); if (!f) return NULL; float lo[4] = { 9, 9, 9, 9 }, hi[4] = { -9, -9, -9, -9 };
    for (u32 j = 0; j < N; j++) for (u32 i = 0; i < N; i++) {
        const float x = ((float)i + .5f) / (float)N, y = ((float)j + .5f) / (float)N; float* o = f + ((size_t)j * N + i) * 4; o[0] = snf_many(x, y, 8, 8, 5, .5f, 11); o[1] = snf_many(x, y, 4, 4, 5, .45f, 57); o[2] = .6f * snf_soft(x, y, 128, 128, 91) + .4f * snf_soft(x, y, 256, 256, 92);
        const float bend = snf_soft(x, y, 4, 4, 33) * .35f; const float r = snf_soft(x, y + bend, 6, 36, 71), r2 = snf_soft(x, y + bend, 10, 72, 72); o[3] = .65f * (1 - fabsf(r * 2 - 1)) + .35f * r2; for (int c = 0; c < 4; c++) { if (o[c] < lo[c]) lo[c] = o[c]; if (o[c] > hi[c]) hi[c] = o[c]; } }
    for (size_t k = 0; k < (size_t)N * N; k++) for (int c = 0; c < 4; c++) f[k * 4 + c] = (f[k * 4 + c] - lo[c]) / (hi[c] - lo[c]);
    kept = f; return NULL;
}
static int snf_noise(void)
{
    static ld_again_t again; if (g_snf.noise.r) return 1; if (again.n && !ld_again_due(&again)) return 0;
    const u32 N = SNF_NOISE; float* f = snf_think(); if (!f) f = snf_think(); if (!f) return 0;
    u32 levels = 1; while (N >> levels) levels++; D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC rd = {0}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; rd.Width = N; rd.Height = N; rd.DepthOrArraySize = 1; rd.MipLevels = (UINT16)levels; rd.Format = DXGI_FORMAT_R16G16B16A16_UNORM; rd.SampleDesc.Count = 1;
    ID3D12Resource *r = NULL, *up = ld_guest_buffer(D3D12_HEAP_TYPE_UPLOAD, (u64)N * N * 8 * 2); u8* m = NULL; HRESULT hr = g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void**)&r);
    if (FAILED(hr) || !up || FAILED(up->lpVtbl->Map(up, 0, NULL, (void**)&m))) {      /* no room: tried again after 1, 4, then every 16 s, and nothing stays behind. (It was thought out anew in every picture, a tenth of a second each, and left 4 MB of the card's memory lying there each time) */
        if (r) r->lpVtbl->Release(r); if (up) up->lpVtbl->Release(up); free(f); if (ld_again_failed(&again, 1000u) == 1u) fprintf(stderr, "[weather] snow: no room for its noise (0x%08lX), tried again later\n", (unsigned long)hr); return 0; }
    again.n = 0;
    u64 at = 0; u32 n = N;
    for (u32 l = 0; l < levels; l++, n >>= 1) {
        const u32 pitch = (n * 8 + 255) & ~255u; for (u32 j = 0; j < n; j++) { u16* o = (u16*)(m + at + (u64)j * pitch); for (u32 i = 0; i < n * 4; i++) { const float v = f[(size_t)j * n * 4 + i]; o[i] = (u16)(v * 65535.0f + .5f); } }
        D3D12_TEXTURE_COPY_LOCATION s = {0}, d = {0}; d.pResource = r; d.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; d.SubresourceIndex = l; s.pResource = up; s.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; s.PlacedFootprint.Offset = at; s.PlacedFootprint.Footprint = (D3D12_SUBRESOURCE_FOOTPRINT){ DXGI_FORMAT_R16G16B16A16_UNORM, n, n, 1, pitch }; g.list->lpVtbl->CopyTextureRegion(g.list, &d, 0, 0, 0, &s, NULL);
        at = (at + (u64)n * pitch + 511) & ~511ull; const u32 h = n / 2; for (u32 j = 0; j < h; j++) for (u32 i = 0; i < h; i++) for (int c = 0; c < 4; c++) f[((size_t)j * h + i) * 4 + c] = .25f * (f[((size_t)(j * 2) * n + i * 2) * 4 + c] + f[((size_t)(j * 2) * n + i * 2 + 1) * 4 + c] + f[((size_t)(j * 2 + 1) * n + i * 2) * 4 + c] + f[((size_t)(j * 2 + 1) * n + i * 2 + 1) * 4 + c]);
    }
    up->lpVtbl->Unmap(up, 0, NULL); retire_texture(up); free(f); g_snf.noise = (ev_tex){ r, D3D12_RESOURCE_STATE_COPY_DEST, N, N, 0, DXGI_FORMAT_R16G16B16A16_UNORM, "snow noise" }; ev_turn(&g_snf.noise, EV_READ); return 1;
}

/* One pass over the views in hand: as ev_run, but with more than one target and any number of quads. part: only this piece of a picture that has nothing to do with the views; data: numbers in the place of the lamps */
static void snf_go(int kind, ID3D12Resource* const* out, u32 w, u32 h, ev_tex* const* x, u32 n_x, const float* u, u32 quads, const D3D12_RECT* part, const void* data, u32 bytes)
{
    if (g_gp.on > 0) { const u32 tag = 0xE0010E00u + (u32)kind; u32 k = 0; while (k < g_ev.n_name && g_ev.name[k].tag != tag) k++; if (k == g_ev.n_name && k < 64u) { g_ev.name[k].tag = tag; snprintf(g_ev.name[k].say, sizeof g_ev.name[k].say, "snow %s", g_snf_kind[kind].ps); g_ev.n_name++; } ld_gp_mark(tag); }
    g_ld_bind_epoch++; const u32 n = (u32)g_snf_kind[kind].n; D3D12_CPU_DESCRIPTOR_HANDLE rt[4], h0; for (u32 i = 0; i < n; i++) { g_ev.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_ev.rtv, &h0); h0.ptr += (SIZE_T)(g_ev.rtv_at++ % EV_SLOTS) * g_ev.rtv_step; g.dev->lpVtbl->CreateRenderTargetView(g.dev, out[i], NULL, h0); rt[i] = h0; }
    g.list->lpVtbl->SetDescriptorHeaps(g.list, 1, &g_ev.heap); g.list->lpVtbl->SetPipelineState(g.list, g_snf.pso[kind]); g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_ev.rs); g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); g.list->lpVtbl->OMSetRenderTargets(g.list, n, rt, FALSE, NULL); if (kind == SNF_PUT) { const float shine[4] = { .19f, .19f, .19f, .19f }; /* under .2 Evil HD mirrors nothing in it (face_of): a lamp of the level's one mirror picture stood on the snow */ g.list->lpVtbl->OMSetBlendFactor(g.list, shine); }
    for (u32 v = g_ev.from; v < (part ? g_ev.from + 1u : g_ev.to); v++) {
        const u32 at = g_ev.at++ % EV_SLOTS; ev_cb* c = (ev_cb*)(g_ev.cb_map + (size_t)at * EV_CB); g_ev.f[v].suncol[3] = 0; memcpy(c, &g_ev.f[v], offsetof(ev_cb, u)); memset(c->u, 0, sizeof c->u); memcpy(c->u, u, SNF_U * 4u); if (data) { memcpy(c->lamps, data, bytes); c->nlamp[0] = (float)(bytes / 16u); } else memcpy(c->nlamp, g_ev.f[v].nlamp, 16u + (size_t)g_ev.f[v].nlamp[0] * 48u); c->nfire[0] = c->nbox[0] = 0;
        D3D12_CPU_DESCRIPTOR_HANDLE d; D3D12_GPU_DESCRIPTOR_HANDLE gd; g_ev.heap->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_ev.heap, &d); g_ev.heap->lpVtbl->GetGPUDescriptorHandleForHeapStart(g_ev.heap, &gd); d.ptr += (SIZE_T)at * EV_TABLE * g_ev.step; gd.ptr += (UINT64)at * EV_TABLE * g_ev.step;
        D3D12_CONSTANT_BUFFER_VIEW_DESC cd = { g_ev.cb->lpVtbl->GetGPUVirtualAddress(g_ev.cb) + (UINT64)at * EV_CB, EV_CB }; g.dev->lpVtbl->CreateConstantBufferView(g.dev, &cd, d);
        for (u32 i = 0; i < EV_T_N; i++) { d.ptr += g_ev.step; ID3D12Resource* r = i < EV_T_X0 || i == EV_T_CUBE ? g_ev.src[i] : i - EV_T_X0 < n_x && x[i - EV_T_X0] ? x[i - EV_T_X0]->r : NULL; for (u32 k = 0; r && k < n; k++) if (out[k] == r) r = NULL; ev_srv(d, r, i); }
        for (u32 i = 0; i < EV_UAVS; i++) { d.ptr += g_ev.step; D3D12_UNORDERED_ACCESS_VIEW_DESC ud = {0}; ud.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; ud.Format = DXGI_FORMAT_R8G8B8A8_UNORM; g.dev->lpVtbl->CreateUnorderedAccessView(g.dev, NULL, NULL, &ud, d); }
        const float *q = c->rect, z = g_snf.bigger > 0 ? g_snf.bigger : 1; const D3D12_RECT sc = part ? *part : (D3D12_RECT){ (LONG)(q[0] * z + .5f), (LONG)(q[1] * z + .5f), (LONG)((q[0] + q[2]) * z + .5f), (LONG)((q[1] + q[3]) * z + .5f) }; const D3D12_VIEWPORT vp = { 0, 0, (float)w, (float)h, 0, 1 };
        g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 0, gd); g.list->lpVtbl->RSSetViewports(g.list, 1, &vp); g.list->lpVtbl->RSSetScissorRects(g.list, 1, &sc); g.list->lpVtbl->DrawInstanced(g.list, quads ? 6 : 3, quads ? quads : 1, 0, 0);
    }
}
static int snf_ready(void)
{
    if (g_snf.bad || !ev_make()) return 0;
    if (g_ld_frames % 15u == 0u) {      /* work at the shaders: on the bench and in a test copy (tm_test_env.h) */
        static const char* file = (const char*)-1; static FILETIME when; WIN32_FILE_ATTRIBUTE_DATA a; if (file == (const char*)-1) file = getenv("LD_SNOW_HLSL_TEST");
        if (file && GetFileAttributesExA(file, GetFileExInfoStandard, &a) && CompareFileTime(&a.ftLastWriteTime, &when)) { when = a.ftLastWriteTime; FILE* f = fopen(file, "rb"); char* s = f ? malloc(a.nFileSizeLow + 1u) : NULL; const size_t n = s ? fread(s, 1, a.nFileSizeLow, f) : 0; if (f) fclose(f); ID3D12PipelineState* o[SNF_N] = {0}; if (n && snf_pipes(o, s, n, 0)) { ld_flush(LD_FLUSH_READBACK); memcpy(g_snf.pso, o, sizeof o); g_snf.made = 1; fprintf(stderr, "[weather] snow: new shaders taken\n"); } free(s); }
    }
    if (!g_snf.made) { if (!snf_pipes(g_snf.pso, g_snf_hlsl, sizeof g_snf_hlsl - 1u, 0)) { g_snf.bad = 1; return 0; } g_snf.made = 1; }
    return snf_noise();
}
/* While the level loads: the pipelines, one a frame, then the noise, so that nothing is made in the first picture of the match. Called by ab_ask. */
static void snf_warm(void)
{
    static int noise; if (g_wx.play || g_wx.level < 0 || g_wx.kind != WX_SNOW || g_snf.bad || !ev_make()) return; if (!g_rn[RN_SKY].pso && !g_rn[RN_SKY].bad) { (void)rn_ready(&g_rn[RN_SKY]); return; }      /* the clouds */
    for (int i = 0; i < SNF_N; i++) if (!g_snf.pso[i]) { if (!snf_pipes(g_snf.pso, g_snf_hlsl, sizeof g_snf_hlsl - 1u, 1)) g_snf.bad = 1; return; }
    if (!noise && !g_snf.noise.r) { noise = 1; (void)snf_think(); }
}
/* Asked at every draw while the weather is snow: is there anything to draw? */
static int snowfall_there(void) { return !g_snf.bad; }
static void snf_numbers(float u[SNF_U], const float above[8])
{
    if (g_snf.frame != g_ld_frames) { g_snf.frame = g_ld_frames; const double now = g_wx.seconds; double d = now - g_snf.last; if (!(d > 0 && d < .25)) d = d == 0 ? 0 : .016; g_snf.last = now; g_snf.dt = (float)d; g_snf.clock = fmod(now, 1800.0); }
    memset(u, 0, SNF_U * 4u); memcpy(u, above, 16); u[4] = above[4]; u[5] = above[5]; u[8] = wx_live("snow.deep", 1.0f); u[9] = wx_live("snow.fall", 1.0f); u[10] = (float)g_wx.night; u[11] = (float)g_snf.clock;
    const float turn = (float)g_snf.clock * .021f, gust = 6.5f + 3.5f * sinf((float)g_snf.clock * .31f) * sinf((float)g_snf.clock * .117f + 1); u[12] = gust * cosf(.6f + .35f * sinf(turn)); u[13] = gust * sinf(.6f + .35f * sinf(turn)); u[15] = g_snf.dt > 1e-4f ? wx_live("snow.shutter", .011f) / g_snf.dt : 0;
    for (u32 k = 0; k < 3u; k++) { u[16 + k] = ld_tm_be_float(0x0196BF60u + 4 * k); u[32 + k] = ld_tm_be_float(0x0196BF70u + 4 * k); u[28 + k] = ld_tm_be_float(0x0196BFC0u + 4 * k); if (!(u[16 + k] >= 0 && u[16 + k] < 50)) u[16 + k] = .3f; if (!(u[32 + k] >= 0 && u[32 + k] < 50)) u[32 + k] = .2f; if (!(u[28 + k] >= 0 && u[28 + k] < 50)) u[28 + k] = 0; }
    u[20] = g_snf.tracks ? SNF_ROUND : 0; u[21] = g_wx.level == 4 || g_wx.level == 19;      /* Metro Square, Museum Massacre: snow of their own */
    u[22] = g_snf.shown; u[23] = g_snf.dt; u[25] = (float)g_snf.wide_there; u[26] = wx_live("snow.near", 12000) * u[9]; u[27] = wx_live("snow.mid", 22000) * u[9]; u[31] = .22f;
}
/* The wide picture of the level: a stripe a frame, once for each level (and again when it was looked at a second time). */
static void snf_wide(ev_tex* above, const float* at)
{
    if (!above) { g_snf.wide_there = 0; g_snf.level = 0; return; } const u32 round = (u32)g_ab.round + 1u; if (g_snf.level != g_ab.level || g_snf.round != round) { if (g_snf.level != g_ab.level) g_snf.wide_there = 0; g_snf.level = g_ab.level; g_snf.round = round; g_snf.row = 0; }
    if (g_snf.row >= SNF_WIDE || !(g_snf.wide = ev_get("snow wide", SNF_WIDE, SNF_WIDE, DXGI_FORMAT_R16G16_UNORM))) return;
    float u[SNF_U] = {0}; memcpy(u, at, 16); u[4] = at[4]; u[5] = at[5]; u[24] = (float)AB_N * at[6] / (float)SNF_WIDE; const D3D12_RECT rc = { 0, (LONG)g_snf.row, SNF_WIDE, (LONG)(g_snf.row + SNF_ROWS) };
    ev_turn(g_snf.wide, D3D12_RESOURCE_STATE_RENDER_TARGET); snf_go(SNF_FORM, &g_snf.wide->r, SNF_WIDE, SNF_WIDE, &above, 1, u, 0, &rc, NULL, 0); ev_turn(g_snf.wide, EV_READ); if ((g_snf.row += SNF_ROWS) >= SNF_WIDE) g_snf.wide_there = 1;
}
/* Where the wheels of all cars went since the last picture. Read from the title, never written. */
static void snf_wheels(void)
{
    g_snf.stripes = 0;
    for (u32 i = 0; i < SNF_CARS; i++) {
        const u32 v = ld_tm_be_u32(0x012BB0F0u + 4u * i), n = v >= 0x10000u && v < 0x61200000u && !(v & 3u) ? ld_tm_be_u32(v + 8u) : 0; float m[4][3]; int good = n >= 0x10000u && n < 0x61200000u && !(n & 3u) && vm_base[v + 0x94u] == 1;      /* on wheels: not in the air */
        for (u32 q = 0; good && q < 4u; q++) for (u32 k = 0; k < 3u; k++) { m[q][k] = ld_tm_be_float(n + 0x10u + 16u * q + 4u * k); if (!(fabsf(m[q][k]) < 40000)) good = 0; }
        for (u32 k = 0; good && k < i; k++) if (g_snf.car[k].there && g_snf.car[k].v == v) good = 0;
        float d2 = 1e12f; for (u32 q = 0; good && q < g_ev.views; q++) { const float x = m[3][0] - g_ev.f[q].eye[0], y = m[3][1] - g_ev.f[q].eye[1]; if (x * x + y * y < d2) d2 = x * x + y * y; } if (!good || d2 > 380.f * 380.f) { g_snf.car[i].there = 0; continue; }
        const u32 type = ld_tm_be_u32(v + 0x68u); float w[16] = { -3.1f, 5, -2.2f, 1.5f, -3.1f, -5, -2.2f, 1.5f, 3.1f, 5, -2.2f, 1.5f, 3.1f, -5, -2.2f, 1.5f };
        if (type >= 900u && type < 925u) { float t[16]; int ok = 1; for (u32 k = 0; k < 16u; k++) { t[k] = ld_tm_be_float(SNF_TM_WHEELS + (type - 900u) * 0x90u + 4u * k); if (!(fabsf(t[k]) < 60)) ok = 0; } if (ok && t[3] > .4f) memcpy(w, t, sizeof w); }
        const int was = g_snf.car[i].there && g_snf.car[i].v == v; g_snf.car[i].there = 1; g_snf.car[i].v = v;
        for (u32 k = 0; k < 4u; k++) {
            const float* q = w + 4 * k; float at[3]; for (u32 c = 0; c < 3u; c++) at[c] = m[3][c] + m[0][c] * q[0] + m[1][c] * q[1] + m[2][c] * (q[2] - q[3]);
            float* l = g_snf.car[i].at[k]; const float x = at[0] - l[0], y = at[1] - l[1], d = x * x + y * y; if (was && d < .04f) continue;      /* hardly moved: later, in one piece */
            if (was && d < 60.f * 60.f && g_snf.stripes < SNF_STRIPES && !(k > 1u && fabsf(q[0]) < .5f)) { float* o = g_snf.stripe[g_snf.stripes++]; o[0] = l[0]; o[1] = l[1]; o[2] = at[0]; o[3] = at[1]; o[4] = q[3] * .34f; if (o[4] < .4f) o[4] = .4f; if (o[4] > 1.6f) o[4] = 1.6f; o[5] = 1; o[6] = at[2]; o[7] = 0; }
            l[0] = at[0]; l[1] = at[1];
        }
    }
}
/* For the bench, where nothing moves: three cars have driven by in front of the camera. */
static void snf_pretend(int fresh)
{
    static float x; if (fresh) x = 0; const ev_cb* f = &g_ev.f[0]; if (x > 400 || g_snf.stripes) return; const float fx = f->view[1], fy = f->view[5], l = sqrtf(fx * fx + fy * fy) + 1e-4f, ax = fx / l, ay = fy / l, z = f->eye[2] - wx_live("snow.eye", 7);
    for (int c = 0; c < 3; c++) for (int s = -1; s < 2; s += 2) for (int k = 0; k < 4; k++) { const float t0 = x + (float)k * 2, t1 = t0 + 2; float* o = g_snf.stripe[g_snf.stripes++]; for (int e = 0; e < 2; e++) { const float t = e ? t1 : t0, side = (c == 0 ? 8 + 5 * sinf(t * .05f) : c == 1 ? -14 + t * .12f : -40 + t * .55f) + (float)s * 3; o[e * 2] = f->eye[0] + ax * t + ay * side; o[e * 2 + 1] = f->eye[1] + ay * t - ax * side; } o[4] = .5f; o[5] = 1; o[6] = z; o[7] = 0; } x += 8;
}
static void snf_tracks(ev_tex* above, const float* at)
{
    if (g_snf.stamped == g_ld_frames) return; g_snf.stamped = g_ld_frames; static u32 level; const int fresh = !g_snf.tracks || !g_snf.tracks->r || level != g_ab.level; if (!(g_snf.tracks = ev_get("snow tracks", SNF_TRACKS, SNF_TRACKS, DXGI_FORMAT_R8_UNORM))) return; level = g_ab.level;
    float u[SNF_U] = {0}; memcpy(u, at, 16); u[4] = at[4]; u[5] = at[5]; u[24] = SNF_ROUND; const D3D12_RECT all = { 0, 0, SNF_TRACKS, SNF_TRACKS }; ev_turn(g_snf.tracks, D3D12_RESOURCE_STATE_RENDER_TARGET);
    if (fresh) { g_snf.fill = 0; for (int k = 0; k < 256; k += 64) snf_go(SNF_FILL, &g_snf.tracks->r, SNF_TRACKS, SNF_TRACKS, NULL, 0, u, 0, &all, NULL, 0); }
    const float every = .30f; g_snf.fill += g_snf.dt; if (g_snf.fill > every) { g_snf.fill = fmodf(g_snf.fill, every); snf_go(SNF_FILL, &g_snf.tracks->r, SNF_TRACKS, SNF_TRACKS, NULL, 0, u, 0, &all, NULL, 0); }      /* a track is full of new snow after a minute and a quarter */
    snf_wheels(); if (g_ev_replay && wx_live("snow.pretend", 0) > 0) snf_pretend(fresh); if (g_snf.stripes) snf_go(SNF_TRACK, &g_snf.tracks->r, SNF_TRACKS, SNF_TRACKS, &above, 1, u, (u32)g_snf.stripes * 4u, &all, g_snf.stripe, (u32)g_snf.stripes * 32u);
    ev_turn(g_snf.tracks, EV_READ);
}
/* Pickups and what else moves without a number of its own in the picture: the title's list of things of this frame (0x017296BC), those near the players. A ball around each: its class' own. */
static int snf_near(const void* a, const void* b) { const float x = ((const float*)a)[4], y = ((const float*)b)[4]; return x < y ? -1 : x > y; }
static void snf_things(void)
{
    /* The title makes the list anew in every frame, on a thread of its own: it begins at nothing (003B668C). A list that is shorter than the last one is one in the making, or something was taken: the last
     * one is good for a tenth of a second more. Its things stay where they are in the memory, and each says itself whether it is still there. Without that there was a frame now and then with snow on all of them. */
    static u32 list[2048], had, short_; static float t[256][5]; int n = 0; u32 all = ld_tm_be_u32(0x0172B7ECu); if (all > 2048u) all = 2048u; if (all >= had || ++short_ > 12u) { short_ = 0; had = all; for (u32 i = 0; i < all; i++) list[i] = ld_tm_be_u32(0x017296BCu + 4u * i); }
    __try {
    for (u32 i = 0; i < had && n < 256; i++) {
        const u32 c = list[i]; if (c < 0x40000000u || c >= 0x60000000u || c & 3u || vm_base[c + 0x6Fu] || !(vm_base[c + 0xFu] >> 7)) continue; const u32 k = ld_tm_be_u32(c); if (k < 0x40000000u || k >= 0x60000000u || k & 3u) continue;
        const float r = ld_tm_be_float(k + 0x1Cu) * ld_tm_be_float(c + 0x5Cu); if (!(r > .2f && r < 14)) continue; float* o = t[n], near_ = 1e12f;
        for (u32 a = 0; a < 3u; a++) { o[a] = ld_tm_be_float(c + 0x40u + 4u * a); for (u32 b = 0; b < 3u; b++) o[a] += ld_tm_be_float(k + 0x10u + 4u * b) * ld_tm_be_float(c + 0x10u + 16u * b + 4u * a); } o[3] = (r + .3f) * (r + .3f);
        for (u32 v = 0; v < g_ev.views; v++) { float d = 0; float before_ = 0; for (int a = 0; a < 3; a++) { const float x = o[a] - g_ev.f[v].eye[a]; d += x * x; before_ += x * g_ev.f[v].view[a * 4 + 1]; } if (d < near_ && before_ > -r - 1) near_ = d; }      /* in front of the eye: 32 are never too few then */ o[4] = near_; if (near_ < 500.f * 500.f) n++;
    } } __except (EXCEPTION_EXECUTE_HANDLER) { n = 0; }      /* the title may be throwing one away at this moment */
    if (n > 32) { qsort(t, (size_t)n, sizeof t[0], snf_near); n = 32; } for (int i = 0; i < n; i++) memcpy(g_snf.things[i], t[i], 16); g_snf.n_things = n;
}
/* Nothing lies or falls until it is known what has a roof (some tenths of a second, on a busy PC longer); if that is never known, everywhere after three quarters of a minute. */
static void snf_come(const ev_tex* above)
{
    const ULONGLONG now = GetTickCount64(); const float d = g_snf.was && now - g_snf.was < 1000u ? (float)(now - g_snf.was) * .001f : 0; g_snf.was = now; static u32 level; if (level != (u32)g_wx.level) { level = (u32)g_wx.level; g_snf.since = 0; g_snf.shown = 0; } if (!g_snf.since) g_snf.since = now;
    if (above || now - g_snf.since > 45000u) g_snf.shown += d * .8f; else g_snf.shown = 0; if (g_snf.shown > 1) g_snf.shown = 1;
}
/* The snow that lies: at every stage, in front of all parts of Evil HD (EV_GBUF is its place). */
static void snowlies_stage(int stage)
{
    if (g_wx.kind != WX_SNOW || stage != EV_GBUF || !snf_ready()) return; ab_run(); float above[8], u[SNF_U]; ev_tex* const t = ab_picture(above); snf_numbers(u, above); snf_come(t); if (g_snf.shown <= 0) return; snf_things(); snf_wide(t, above); snf_tracks(t, above); snf_numbers(u, above); if (wx_live("snow.lie", 1) <= 0) return;
    const u32 w = (u32)g_ev.f[0].size[0], h = (u32)g_ev.f[0].size[1]; ev_tex* const what = ev_get("snow lies", w, h, DXGI_FORMAT_R8G8B8A8_UNORM); if (!what || g_ev.sb == LD_INVALID_SURFACE) return;
    ev_tex* x[5] = { t, &g_snf.noise, g_snf.wide, g_snf.tracks, NULL }; for (u32 i = 0; i < 4u; i++) if (x[i]) ev_turn(x[i], EV_READ); ev_turn(what, D3D12_RESOURCE_STATE_RENDER_TARGET); snf_go(SNF_LIE, &what->r, w, h, x, 5, u, 0, NULL, g_snf.things, (u32)g_snf.n_things * 16u); ev_turn(what, EV_READ); x[4] = what; g_snf.lay = g_ld_frames + 1u;
    const u32 si[4] = { g_ev.sb, g_ev.sc, g_ev.sd, g_ev.sa }; ID3D12Resource* o[4]; D3D12_RESOURCE_BARRIER b[4]; for (u32 i = 0; i < 4u; i++) { o[i] = g.surfaces[si[i]].tex; if (g.surfaces[si[i]].fmt != DXGI_FORMAT_R8G8B8A8_UNORM) { static int said; if (!said++) fprintf(stderr, "[weather] snow: target %u has format %d\n", i, (int)g.surfaces[si[i]].fmt); return; } b[i] = ld_turn(o[i], EV_READ, D3D12_RESOURCE_STATE_RENDER_TARGET); }
    g.list->lpVtbl->ResourceBarrier(g.list, 4, b); const surface_t* const sb = &g.surfaces[g_ev.sb]; snf_go(SNF_PUT, o, LD_PXA(sb->w, LD_SQ(sb)), LD_PX(sb->h, LD_SQ(sb)), x, 5, u, 0, NULL, NULL, 0); for (u32 i = 0; i < 4u; i++) b[i] = ld_turn(o[i], D3D12_RESOURCE_STATE_RENDER_TARGET, EV_READ); g.list->lpVtbl->ResourceBarrier(g.list, 4, b);
}
/* How thick snow lies in the picture in hand (a), for Evil HD's mirror (rsx_evil_ref.h). NULL: none */
static ev_tex* snowfall_cover(void) { return g_snf.lay == g_ld_frames + 1u && g_wx.kind == WX_SNOW ? ev_get("snow lies", (u32)g_ev.f[0].size[0], (u32)g_ev.f[0].size[1], DXGI_FORMAT_R8G8B8A8_UNORM) : NULL; }
/* The snow that falls: behind the upscaler, into the picture of the finished size (as rain_fall, rsx_rain.h): nothing smears and nothing needs a motion of its own. Called by the title's end of the picture (rsx_live_draw.c). */
/* At EV_OPAQUE, before smoke and fire are laid over the picture: the brown dust in them becomes powder (ps_dust). They stand in the first quarter of P. */
static void snf_dust(void)
{
    ID3D12Resource* const p = g_ev.src[EV_T_P]; if (!p || g_snf.shown <= 0 || wx_live("snow.dust", 1) <= 0) return;
    D3D12_RESOURCE_DESC d; p->lpVtbl->GetDesc(p, &d); if (d.Format != DXGI_FORMAT_R16G16B16A16_FLOAT || !(d.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)) return; const u32 w = (u32)d.Width / 2u, h = d.Height / 2u;
    ev_tex* const t = ev_get("snow dust", w, h, d.Format); if (!t) return; float above[8], u[SNF_U]; ab_picture(above); snf_numbers(u, above); ev_turn(t, D3D12_RESOURCE_STATE_COPY_DEST); D3D12_RESOURCE_BARRIER b = ld_turn(p, EV_READ, D3D12_RESOURCE_STATE_COPY_SOURCE); g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    D3D12_TEXTURE_COPY_LOCATION to = {0}, from = {0}; to.pResource = t->r; from.pResource = p; to.Type = from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; const D3D12_BOX q = { 0, 0, 0, w, h, 1 }; g.list->lpVtbl->CopyTextureRegion(g.list, &to, 0, 0, 0, &from, &q);
    ev_turn(t, EV_READ); b = ld_turn(p, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET); g.list->lpVtbl->ResourceBarrier(g.list, 1, &b); const D3D12_RECT all = { 0, 0, (LONG)w, (LONG)h };
    snf_go(SNF_DUST, &p, (u32)d.Width, d.Height, &t, 1, u, 0, &all, NULL, 0); b = ld_turn(p, D3D12_RESOURCE_STATE_RENDER_TARGET, EV_READ); g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
}
static void snowfall_stage(int stage) { if (g_wx.kind == WX_SNOW && stage == EV_OPAQUE && snf_ready()) snf_dust(); if (stage == EV_SCENE) g_snf.scene = g_ld_frames; }
static void snow_fall(ID3D12Resource* light, ID3D12Resource* depth)
{
    if (g_wx.kind != WX_SNOW || !ev_weather() || g_snf.scene != g_ld_frames || !light || !depth || !g_ev.up || !snf_ready() || wx_live("snow.flakes", 1) <= 0) return;
    D3D12_RESOURCE_DESC d; light->lpVtbl->GetDesc(light, &d); if (d.Format != DXGI_FORMAT_R16G16B16A16_FLOAT || !(d.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)) return;
    float above[8], u[SNF_U]; ev_tex* const t = ab_picture(above); snf_numbers(u, above); ev_tex* const x[2] = { t, &g_snf.noise }; g_snf.bigger = (float)d.Width / g_ev.f[0].size[0]; u[35] = 1 / g_snf.bigger;
    const D3D12_RESOURCE_STATES pix = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE; D3D12_RESOURCE_BARRIER b[2] = { ld_turn(light, pix, D3D12_RESOURCE_STATE_RENDER_TARGET), ld_turn(depth, pix, EV_READ) }; g.list->lpVtbl->ResourceBarrier(g.list, 2, b);
    ID3D12Resource* keep[EV_T_N]; memcpy(keep, g_ev.src, sizeof keep); memset(g_ev.src, 0, sizeof g_ev.src); g_ev.src[EV_T_DEPTH] = depth; g_ev.from = 0; g_ev.to = g_ev.views; const float much = g_snf.shown * (g_ev.views > 1 ? .6f : 1) * (u[21] > 0 ? .5f : 1); u[26] *= much; u[27] *= much; const u32 count = (u32)(u[26] + u[27] + wx_live("snow.far", 20000) * u[9] * much);
    if (g_ev_replay && wx_live("snow.speed", 0) != 0) for (u32 v = 0; v < g_ev.views; v++) { const float s = wx_live("snow.speed", 0) / 120, *m = g_ev.f[v].view; float* o = g_ev.f[v].clip_last; for (int c = 0; c < 4; c++) o[12 + c] = g_ev.f[v].clip[12 + c] + s * (m[1] * g_ev.f[v].clip[c] + m[5] * g_ev.f[v].clip[4 + c] + m[9] * g_ev.f[v].clip[8 + c]); }      /* the bench: as if one drove */
    snf_go(SNF_FLAKE, &light, (u32)d.Width, d.Height, x, 2, u, count, NULL, NULL, 0); g_snf.bigger = 1;
    memcpy(g_ev.src, keep, sizeof keep); for (u32 i = 0; i < 2u; i++) { const D3D12_RESOURCE_STATES q = b[i].Transition.StateBefore; b[i].Transition.StateBefore = b[i].Transition.StateAfter; b[i].Transition.StateAfter = q; } g.list->lpVtbl->ResourceBarrier(g.list, 2, b); if (g_gp.on > 0) ld_gp_mark(0xE00000F8u); g_ld_bind_epoch++;
}
#endif
