// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_rain.h: rain (g_wx.kind WX_RAIN; rsx_weather.h). Included by rsx_evil_parts.h. The shaders: rsx_rain.hlsl. It runs with and without Evil HD, on Evil HD's ground (rsx_evil.h).
 * Only the picture: nothing of the match knows of it. The light, the grey haze and the darkness are not made here but by the title's own numbers (twistedmetal/src/tm_sky_light.cpp), so that nobody sees further than another.
 *
 *   EV_GBUF     what is wet gets darker and smoother, puddles lie flat, drops make rings in them (colour, gloss and normal of the title's own targets): lamps, fire and the moon then shine on it by themselves
 *   EV_RESOLVE  clouds that move, over the title's sky
 *   EV_SCENE    with fire and smoke in the picture: the mirror of the ground at half size, made soft, laid over
 *   rain_fall   behind the upscaler, before exposure, glow and tone curve: the drops and where they burst, as things in the world, into the picture of the finished size. DLSS, FSR and XeSS never see them: no smear
 * What stands under a roof stays dry and nothing falls there, for every player: rsx_above.h.
 * Numbers for tuning: wx_live("rain.*"); LD_RAIN_HLSL=<file>: the shaders out of that file, read again as it changes (both do nothing in a player's program, tm_test_env.h). */
#ifndef RSX_RAIN_H
#define RSX_RAIN_H
#include "rsx_above.h"
#include "rsx_rain_hlsl.h"

enum { RN_WET, RN_SKY, RN_SMALL, RN_MIRROR, RN_SOFT, RN_SOFT2, RN_OVER, RN_DROP, RN_SPLASH, RN_N, RN_U = 40 };
#define RN(entry, cs, fmt) { "rain", g_rain_text, sizeof g_rain_text - 1, entry, cs, fmt, 0 }
static ev_pass g_rn[RN_N] = { RN("cs_wet", 1, 0), RN("ps_sky", 0, DXGI_FORMAT_R16G16B16A16_FLOAT), RN("ps_small", 0, DXGI_FORMAT_R16G16B16A16_FLOAT), RN("ps_mirror", 0, DXGI_FORMAT_R16G16B16A16_FLOAT), RN("ps_soft", 0, DXGI_FORMAT_R16G16B16A16_FLOAT),
    RN("ps_soft2", 0, DXGI_FORMAT_R16G16B16A16_FLOAT), RN("ps_over", 0, DXGI_FORMAT_R16G16B16A16_FLOAT), RN("ps_drop", 0, DXGI_FORMAT_R16G16B16A16_FLOAT), RN("ps_splash", 0, DXGI_FORMAT_R16G16B16A16_FLOAT) };
#undef RN
static const char* const g_rn_vs[RN_N] = { [RN_DROP] = "vs_drop", [RN_SPLASH] = "vs_splash" };
static struct { float u[RN_U]; u32 frame, wet, scene; double last; float dt; ev_tex *small_, *wet_t; } g_rn_now = { .frame = ~0u, .wet = ~0u, .scene = ~0u };

static HRESULT rn_compile(const ev_pass* s, const char* text, size_t len, int vs, ID3DBlob** out, ID3DBlob** err)
{
    const size_t hl = sizeof g_ev_head - 1; char* all = malloc(hl + len); if (!all) return E_OUTOFMEMORY; memcpy(all, g_ev_head, hl); memcpy(all + hl, text, len);
    const HRESULT hr = ld_compile(all, hl + len, s->name, NULL, NULL, vs ? g_rn_vs[s - g_rn] ? g_rn_vs[s - g_rn] : "ev_vs" : s->entry, vs ? "vs_5_0" : s->cs ? "cs_5_0" : "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, err); free(all); return hr;
}
enum { RAIN_SHADERS = RN_N + 3 };                                                   /* how many rain_shader has: made before the first match (rsx_prepare.h) */
static HRESULT rain_shader(int i, ID3DBlob** out, ID3DBlob** err)
{
    if (i < RN_N) return rn_compile(&g_rn[i], g_rain_text, sizeof g_rain_text - 1, 0, out, err);
    static const int with[3] = { RN_SKY, RN_DROP, RN_SPLASH }; return i < RAIN_SHADERS ? rn_compile(&g_rn[with[i - RN_N]], g_rain_text, sizeof g_rain_text - 1, 1, out, err) : S_FALSE;
}
/* The shaders of a test's file, all of them again when it has changed */
static void rn_file(void)
{
    static const char* file = (const char*)-1; static FILETIME when; if (file == (const char*)-1) file = getenv("LD_RAIN_HLSL"); WIN32_FILE_ATTRIBUTE_DATA a; if (!file || !*file || g_ld_frames % 15u || !GetFileAttributesExA(file, GetFileExInfoStandard, &a) || !CompareFileTime(&a.ftLastWriteTime, &when)) return;
    when = a.ftLastWriteTime; FILE* f = fopen(file, "rb"); if (!f) return; fseek(f, 0, SEEK_END); const long n = ftell(f); rewind(f); char* t = malloc((size_t)n + 1); const size_t got = t ? fread(t, 1, (size_t)n, f) : 0; fclose(f); if (!got) return;
    ld_flush(LD_FLUSH_READBACK); for (int i = 0; i < RN_N; i++) { g_rn[i].text = t; g_rn[i].len = got; g_rn[i].bad = 0; if (g_rn[i].pso) { g_rn[i].pso->lpVtbl->Release(g_rn[i].pso); g_rn[i].pso = NULL; } } fprintf(stderr, "[rain] shaders out of %s\n", file);
}
/* A pipeline that lays over (rgb * a, a) instead of writing: the clouds, the drops, the splashes; the last two are quads of their own */
static int rn_ready(ev_pass* s)
{
    if (s->pso) return 1; if (s->bad) return 0; s->bad = 1; const double t0 = ev_long(0, 0, 0); ID3DBlob *vs = NULL, *ps = NULL, *err = NULL; HRESULT hr = rn_compile(s, s->text, s->len, 1, &vs, &err); if (SUCCEEDED(hr)) hr = rn_compile(s, s->text, s->len, 0, &ps, &err);
    if (SUCCEEDED(hr)) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {0}; d.pRootSignature = g_ev.rs; d.VS.pShaderBytecode = vs->lpVtbl->GetBufferPointer(vs); d.VS.BytecodeLength = vs->lpVtbl->GetBufferSize(vs); d.PS.pShaderBytecode = ps->lpVtbl->GetBufferPointer(ps); d.PS.BytecodeLength = ps->lpVtbl->GetBufferSize(ps);
        D3D12_RENDER_TARGET_BLEND_DESC* q = &d.BlendState.RenderTarget[0]; q->RenderTargetWriteMask = 7; q->BlendEnable = TRUE; q->SrcBlend = q->SrcBlendAlpha = D3D12_BLEND_ONE; q->DestBlend = q->DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA; q->BlendOp = q->BlendOpAlpha = D3D12_BLEND_OP_ADD;
        d.SampleMask = ~0u; d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.NumRenderTargets = 1; d.RTVFormats[0] = s->fmt; d.SampleDesc.Count = 1;
        hr = g.dev->lpVtbl->CreateGraphicsPipelineState(g.dev, &d, &IID_ID3D12PipelineState, (void**)&s->pso);
    }
    (void)ev_long(s->name, s->entry, t0); if (FAILED(hr)) fprintf(stderr, "[rain] %s: 0x%08lX %s\n", s->entry, (unsigned long)hr, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : ""); else s->bad = 0;
    if (vs) vs->lpVtbl->Release(vs); if (ps) ps->lpVtbl->Release(ps); if (err) err->lpVtbl->Release(err); return s->pso != NULL;
}
/* As ev_run, but over what is there: `count` quads (0: the whole picture) into `to`, w x h, which is a target already, for every view in hand */
static int rn_draw(ev_pass* s, ID3D12Resource* to, u32 w, u32 h, ev_tex* const* x, u32 n_x, const float* u, u32 count)
{
    if (!ev_make() || !rn_ready(s)) return 0;
    for (u32 i = 0; i < n_x; i++) if (x[i]) ev_turn(x[i], EV_READ);
    if (g_gp.on > 0) { const u32 tag = 0xE0000100u + (u32)(fnv1a(s->entry, (u32)strlen(s->entry), fnv1a(s->name, (u32)strlen(s->name), LD_HASH_SEED)) & 0xFFFFu); u32 k = 0; while (k < g_ev.n_name && g_ev.name[k].tag != tag) k++; if (k == g_ev.n_name && k < 64u) { g_ev.name[k].tag = tag; snprintf(g_ev.name[k].say, sizeof g_ev.name[k].say, "%s %s", s->name, s->entry); g_ev.n_name++; } ld_gp_mark(tag); }
    g_ld_bind_epoch++; g.list->lpVtbl->SetDescriptorHeaps(g.list, 1, &g_ev.heap); g.list->lpVtbl->SetPipelineState(g.list, s->pso); g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_ev.rs); g.list->lpVtbl->IASetPrimitiveTopology(g.list, count ? D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP : D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    D3D12_CPU_DESCRIPTOR_HANDLE r; g_ev.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_ev.rtv, &r); r.ptr += (SIZE_T)(g_ev.rtv_at++ % EV_SLOTS) * g_ev.rtv_step; g.dev->lpVtbl->CreateRenderTargetView(g.dev, to, NULL, r); g.list->lpVtbl->OMSetRenderTargets(g.list, 1, &r, FALSE, NULL);
    for (u32 v = g_ev.from; v < g_ev.to; v++) {
        const u32 at = g_ev.at++ % EV_SLOTS; ev_cb* c = (ev_cb*)(g_ev.cb_map + (size_t)at * EV_CB); memcpy(c, &g_ev.f[v], offsetof(ev_cb, u)); memset(c->u, 0, sizeof c->u); memcpy(c->u, u, RN_U * 4u); memcpy(c->nlamp, g_ev.f[v].nlamp, 16u + (size_t)g_ev.f[v].nlamp[0] * 48u); c->nfire[0] = c->nbox[0] = 0;
        c->u[9][0] = (float)w / c->size[0]; c->u[9][1] = (float)h / c->size[1];
        D3D12_CPU_DESCRIPTOR_HANDLE d; D3D12_GPU_DESCRIPTOR_HANDLE gh; g_ev.heap->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_ev.heap, &d); g_ev.heap->lpVtbl->GetGPUDescriptorHandleForHeapStart(g_ev.heap, &gh); d.ptr += (SIZE_T)at * EV_TABLE * g_ev.step; gh.ptr += (UINT64)at * EV_TABLE * g_ev.step;
        D3D12_CONSTANT_BUFFER_VIEW_DESC cd = { g_ev.cb->lpVtbl->GetGPUVirtualAddress(g_ev.cb) + (UINT64)at * EV_CB, EV_CB }; g.dev->lpVtbl->CreateConstantBufferView(g.dev, &cd, d);
        for (u32 i = 0; i < EV_T_N; i++) { d.ptr += g_ev.step; ID3D12Resource* q = i < EV_T_X0 || i == EV_T_CUBE ? g_ev.src[i] : i - EV_T_X0 < n_x && x[i - EV_T_X0] ? x[i - EV_T_X0]->r : NULL; if (q == to) q = NULL; ev_srv(d, q, i); }
        for (u32 i = 0; i < EV_UAVS; i++) { d.ptr += g_ev.step; D3D12_UNORDERED_ACCESS_VIEW_DESC ud = {0}; ud.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; ud.Format = DXGI_FORMAT_R8G8B8A8_UNORM; g.dev->lpVtbl->CreateUnorderedAccessView(g.dev, NULL, NULL, &ud, d); }
        const float kx = (float)w / c->size[0], ky = (float)h / c->size[1], *q = c->rect; const D3D12_RECT sc = { (LONG)(q[0] * kx + .5f), (LONG)(q[1] * ky + .5f), (LONG)((q[0] + q[2]) * kx + .5f), (LONG)((q[1] + q[3]) * ky + .5f) };
        const D3D12_VIEWPORT whole = { 0, 0, (float)w, (float)h, 0, 1 }, part = { q[0] * kx, q[1] * ky, q[2] * kx, q[3] * ky, 0, 1 };
        g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 0, gh); g.list->lpVtbl->RSSetViewports(g.list, 1, count ? &part : &whole); g.list->lpVtbl->RSSetScissorRects(g.list, 1, &sc); g.list->lpVtbl->DrawInstanced(g.list, count ? 4 : 3, count ? count : 1, 0, 0);
    }
    return 1;
}

/* 0 .. 1: nothing is wet and nothing falls until it is known what has a roof (some tenths of a second into the match, on a busy PC longer), then it comes within half a second; if that is never known, everywhere after a minute and a half (the loading counts) */
static float rn_begun(void)
{
    static u32 level = ~0u, world; static ULONGLONG from, at; const ULONGLONG now = GetTickCount64(); if (level != g_ab.level || world != g_ab.world) { level = g_ab.level; world = g_ab.world; from = now; at = 0; }
    if (!at && (g_ab.there || now - from > 90000u || (g_wx.play && g_ab.round == 9))) at = now; if (!at) return 0; const float t = (float)(now - at) / 500.0f; return t < 1 ? t : 1;
}
/* The numbers of the frame, once in it */
static float* rn_numbers(void)
{
    float* u = g_rn_now.u; if (g_rn_now.frame == g_ld_frames) return u; g_rn_now.frame = g_ld_frames; rn_file();
    const double now = g_wx.seconds; float d = (float)(now - g_rn_now.last); g_rn_now.last = now; if (!(d > 0.0f && d < 0.2f)) d = d == 0.0f ? 0.0f : g_rn_now.dt; if (g_ev_replay) d = wx_live("rain.dt", 0.0f) > 0 ? wx_live("rain.dt", 0.0f) : 1.0f / 120.0f; if (d > 0.0f) g_rn_now.dt = g_rn_now.dt > 0 ? g_rn_now.dt * 0.7f + d * 0.3f : d;
    float up[3], tint[3], sky[3], mean = 0; for (u32 k = 0; k < 3u; k++) { up[k] = ld_tm_be_float(0x0196BF60u + 4 * k); if (!(up[k] >= 0 && up[k] < 8)) up[k] = 0.3f; tint[k] = ld_tm_be_float(0x00F5A33Cu + 4 * k); if (!(tint[k] >= 0 && tint[k] < 16)) tint[k] = 1; }
    for (u32 k = 0; k < 3u; k++) mean += up[k] / 3; const float grey = 0.115f * powf(mean / 0.36f, 1.25f) * wx_live("rain.sky", g_wx.kind == WX_SNOW ? 1.6f : g_wx.night ? 0.35f : 1.0f); (void)tint;      /* the clouds are as bright as the level's own sky light says; in the rain of a night a third of it: that light is brighter than a night's, so that cars are seen (12-30: day and night looked the same) */
    for (u32 k = 0; k < 3u; k++) sky[k] = grey * (0.5f + 0.5f * up[k] / (mean > 0.01f ? mean : 1.0f));
    memset(u, 0, sizeof g_rn_now.u); ab_picture(u); const float wind = wx_live("rain.wind", 5.0f), turn = 0.7f;
    u[9] = wx_live("rain.wet", 1.0f) * rn_begun(); u[10] = (float)fmod(now, 64.0); u[11] = (float)fmod(now, 4096.0); u[12] = wind * cosf(turn); u[13] = wind * sinf(turn); u[14] = wx_live("rain.fall", 46.0f); u[15] = 0;
    memcpy(u + 24, sky, 12); u[27] = g_rn_now.dt; memcpy(u + 28, up, 12); return u;
}

/* While the level loads: the pipelines, one a frame, so that none is made in the first picture of the match. Called by ab_ask. */
static void rn_warm(void)
{
    if (g_wx.play || g_wx.level < 0 || !wx_wet() || !ev_make()) return; for (int i = 0; i < RN_N; i++) if (!g_rn[i].pso && !g_rn[i].bad) { if (i == RN_SKY || i == RN_DROP || i == RN_SPLASH) (void)rn_ready(&g_rn[i]); else (void)ev_ready(&g_rn[i]); return; }
}
/* Asked at every draw while the weather is rain: is there anything to draw? */
static int rain_there(void) { return 1; }
/* At every stage of rsx_evil.h. first 1: in front of all parts of Evil HD (EV_GBUF, EV_SUN, EV_RESOLVE), 0: behind them (EV_OPAQUE, EV_SCENE): it comes with both, at each stage. */
static void rain_stage(int stage, int first)
{
    if (first != (stage < EV_OPAQUE)) return; float* u = rn_numbers(); const u32 w = (u32)g_ev.f[0].size[0], h = (u32)g_ev.f[0].size[1]; const DXGI_FORMAT F = DXGI_FORMAT_R16G16B16A16_FLOAT, C = DXGI_FORMAT_R8G8B8A8_UNORM;
    if (stage == EV_GBUF) {
        ab_run(); ab_picture(u); u[32] = wx_live("rain.paint", ev_on() ? 0.42f : 0.62f); ev_tex *o[4] = { ev_get("rain normal", w, h, C), ev_get("rain spec", w, h, C), ev_get("rain colour", w, h, C), ev_get("rain wet", w, h, C) }, *x[1] = { g_ab.there ? g_ab.t : NULL }; if (!o[0] || !o[1] || !o[2] || !o[3]) return;
        { static u32 said = ~0u; if (g_ab.there && said != g_ab.level) { said = g_ab.level; const float* e = g_ev.f[g_ev.cur].eye; fprintf(stderr, "[rain] the first player's eye %.0f %.0f %.0f, the highest thing over it %.0f, light of the sky %.3f, clouds %.4f\n", (double)e[0], (double)e[1], (double)e[2], (double)ab_top(e[0], e[1]), (double)((u[28] + u[29] + u[30]) / 3), (double)u[25]); } }
        if (ev_run(&g_rn[RN_WET], o, 4, x, 1, u, RN_U)) { ev_put(o[0], EV_T_NORMAL); ev_put(o[1], EV_T_SPEC); ev_put(o[2], EV_T_ALBEDO); g_rn_now.wet = g_ld_frames; g_rn_now.wet_t = o[3]; } return; }
    if (stage == EV_RESOLVE) {      /* the title's own target P, which can be read now: a target again for this */
        if (g_ev.sp == LD_INVALID_SURFACE) return; const surface_t* s = &g.surfaces[g_ev.sp]; if (s->fmt != F) return; ev_tex t = { s->tex, EV_READ, LD_PXA(s->w, LD_SQ(s)), LD_PX(s->h, LD_SQ(s)), 0, s->fmt, "P" };
        ev_turn(&t, D3D12_RESOURCE_STATE_RENDER_TARGET); rn_draw(&g_rn[RN_SKY], t.r, t.w, t.h, NULL, 0, u, 0); ev_turn(&t, EV_READ); return; }
    if (stage != EV_SCENE || g_rn_now.wet != g_ld_frames) return;
    ev_tex *s = ev_get("rain small", w / 16, h / 16, F), *a = ev_get("rain mirror", w / 2, h / 2, F), *b = ev_get("rain soft", w / 2, h / 2, F), *n = ev_next_light(), *wet = g_rn_now.wet_t, *above = g_ab.there ? g_ab.t : NULL; if (!s || !a || !b || !n) return;
    if (ev_run(&g_rn[RN_SMALL], &s, 1, NULL, 0, u, RN_U)) { g_rn_now.small_ = s; g_rn_now.scene = g_ld_frames; }
    ev_tex *x1[3] = { above, wet, s }, *x2[2] = { above, a }, *x3[2] = { above, b }, *x4[3] = { above, wet, a };
    if (ev_run(&g_rn[RN_MIRROR], &a, 1, x1, 3, u, RN_U) && ev_run(&g_rn[RN_SOFT], &b, 1, x2, 2, u, RN_U) && ev_run(&g_rn[RN_SOFT2], &a, 1, x3, 2, u, RN_U) && ev_run(&g_rn[RN_OVER], &n, 1, x4, 3, u, RN_U)) ev_take_light(n);
}
/* The streaks come from the way of a drop over the screen between two pictures. The way the car drove counts in full, what the camera turned only by k: in a fast curve all the rain would lie on its side.
 * Where the last camera stood is what its matrix sends to x = y = w = 0. */
#define EV_VIEWS_RN 4u
static int rn_stood(const float* a, double at[3])
{
    const int c[3] = { 0, 1, 3 }; double q[3][4]; for (int i = 0; i < 3; i++) { for (int r = 0; r < 3; r++) q[i][r] = a[r * 4 + c[i]]; q[i][3] = -a[12 + c[i]]; }
    for (int i = 0; i < 3; i++) { int best = i; for (int r = i + 1; r < 3; r++) if (fabs(q[r][i]) > fabs(q[best][i])) best = r; if (fabs(q[best][i]) < 1e-9) return 0; for (int j = 0; j < 4; j++) { const double t = q[i][j]; q[i][j] = q[best][j]; q[best][j] = t; } for (int r = 0; r < 3; r++) if (r != i) { const double t = q[r][i] / q[i][i]; for (int j = i; j < 4; j++) q[r][j] -= t * q[i][j]; } }
    for (int i = 0; i < 3; i++) at[i] = q[i][3] / q[i][i]; return 1;
}
static void rn_lean(ev_cb* f, float k)
{
    const float* m = f->clip; double now[3], was[3]; if (!rn_stood(m, now) || !rn_stood(f->clip_last, was)) return; float way[3]; for (int i = 0; i < 3; i++) { way[i] = (float)(now[i] - was[i]); if (!(fabsf(way[i]) < 60)) return; }      /* further than that in one picture: another place, not a way */
    for (int r = 0; r < 4; r++) for (int j = 0; j < 4; j++) { const float t = m[r * 4 + j] + (r == 3 ? way[0] * m[j] + way[1] * m[4 + j] + way[2] * m[8 + j] : 0); f->clip_last[r * 4 + j] = t + (f->clip_last[r * 4 + j] - t) * k; }
}
/* The drops. light: the scene's picture behind the upscaler (of the finished size, readable by a pixel shader), depth: the scene's, readable by a pixel shader */
static void rain_fall(ID3D12Resource* light, ID3D12Resource* depth)
{
    if (!wx_wet() || !ev_weather() || g_rn_now.scene != g_ld_frames || !light || !depth || !g_ev.up) return; D3D12_RESOURCE_DESC d; light->lpVtbl->GetDesc(light, &d); if (d.Format != DXGI_FORMAT_R16G16B16A16_FLOAT || !(d.Flags & D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET)) return;
    float u[RN_U]; memcpy(u, g_rn_now.u, sizeof u); const u32 views = g_ev.views; const float begun = rn_begun(), few = views > 1 ? 0.6f : 1.0f, much = wx_live("rain.much", 1.0f);
    const D3D12_RESOURCE_STATES pix = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE; surface_t* n = g_ev.sd != LD_INVALID_SURFACE ? &g.surfaces[g_ev.sd] : NULL;
    D3D12_RESOURCE_BARRIER b[3] = { ld_turn(light, pix, D3D12_RESOURCE_STATE_RENDER_TARGET), ld_turn(depth, pix, EV_READ) }; u32 nb = 2; if (n && n->tex) { (void)rtv_handle(LD_SWAP_BUFFERS + g_ev.sd); b[nb++] = ld_turn(n->tex, D3D12_RESOURCE_STATE_RENDER_TARGET, EV_READ); } g.list->lpVtbl->ResourceBarrier(g.list, nb, b);
    ID3D12Resource* keep[EV_T_N]; memcpy(keep, g_ev.src, sizeof keep); memset(g_ev.src, 0, sizeof g_ev.src); g_ev.src[EV_T_DEPTH] = depth; g_ev.src[EV_T_NORMAL] = n ? n->tex : NULL; g_ev.from = 0; g_ev.to = views;
    if (g_ev_replay && wx_live("rain.speed", 0.0f) != 0) for (u32 v = 0; v < views; v++) { const float s = wx_live("rain.speed", 0.0f) * g_rn_now.dt, *m = g_ev.f[v].view; float* o = g_ev.f[v].clip_last; for (int c = 0; c < 4; c++) o[12 + c] = g_ev.f[v].clip[12 + c] + s * (m[1] * g_ev.f[v].clip[c] + m[5] * g_ev.f[v].clip[4 + c] + m[9] * g_ev.f[v].clip[8 + c]); }      /* the bench: as if one drove */
    if (g_ev_replay && wx_live("rain.turn", 0.0f) != 0) for (u32 v = 0; v < views; v++) { const float w = wx_live("rain.turn", 0.0f) * g_rn_now.dt * 0.0174533f, co = cosf(w), si = sinf(w), *e = g_ev.f[v].eye, tx = e[0] - e[0] * co + e[1] * si, ty = e[1] - e[0] * si - e[1] * co; float* o = g_ev.f[v].clip_last; for (int c = 0; c < 4; c++) { const float a = o[c], b_ = o[4 + c]; o[c] = co * a + si * b_; o[4 + c] = co * b_ - si * a; o[12 + c] += tx * a + ty * b_; } }      /* and through a curve, degrees a second */
    float was[EV_VIEWS_RN][16]; for (u32 v = 0; v < views && v < EV_VIEWS_RN; v++) { memcpy(was[v], g_ev.f[v].clip_last, 64); rn_lean(&g_ev.f[v], wx_live("rain.lean", 0.35f)); }
    ev_tex* const x[3] = { g_ab.there ? g_ab.t : NULL, g_rn_now.small_, g_rn_now.wet_t }; u[15] = g_rn_now.dt > 0 ? wx_live("rain.open", 0.024f) / g_rn_now.dt : 2; if (u[15] > 8) u[15] = 8;
    static const struct { float side, wide; u32 drops; float bright; } box[3] = { { 44, 0.0080f, 1400, 0.52f }, { 130, 0.0150f, 4250, 0.42f }, { 340, 0.0400f, 4000, 0.28f } };      /* 12-30, the owner after a drive: "a bit too thick": half of the 40,000 there were; after 1.1.8 "still way too heavy": half of that, fainter and shorter (rsx_rain.hlsl). At 150 feet a second they cover 1.4 (night) to 1.7 % (day) of the picture, it was 7 */ const float bright = wx_live("rain.bright", 1.0f);
    for (int k = 0; k < 3; k++) { u[32] = box[k].side; u[33] = box[k].wide; u[34] = (float)k; u[35] = box[k].bright * bright * begun; const u32 c = (u32)((float)box[k].drops * few * much); if (c) rn_draw(&g_rn[RN_DROP], light, (u32)d.Width, d.Height, x, 3, u, c); }
    { const float all = views > 1 ? 56.0f : 88.0f; const u32 row = (u32)(all * sqrtf(wx_live("rain.splashes", 0.3f)) + .5f); u[34] = 0; u[35] = wx_live("rain.splash", 0.5f) * 0.8f; u[38] = (float)row; u[39] = 1.1f * all / (float)row;      /* as many as drops, on the same piece of ground */
      if (g_ab.there) rn_draw(&g_rn[RN_SPLASH], light, (u32)d.Width, d.Height, x, 3, u, row * row); }
    for (u32 v = 0; v < views && v < EV_VIEWS_RN; v++) memcpy(g_ev.f[v].clip_last, was[v], 64);
    memcpy(g_ev.src, keep, sizeof keep); for (u32 i = 0; i < nb; i++) { const D3D12_RESOURCE_STATES t = b[i].Transition.StateBefore; b[i].Transition.StateBefore = b[i].Transition.StateAfter; b[i].Transition.StateAfter = t; } g.list->lpVtbl->ResourceBarrier(g.list, nb, b); if (g_gp.on > 0) ld_gp_mark(0xE00000F8u); g_ld_bind_epoch++;
}
#endif
