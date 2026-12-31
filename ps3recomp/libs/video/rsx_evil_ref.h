// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_evil_ref.h: contact and reflections, a part of Evil HD (rsx_evil.h). The shaders: rsx_evil_ref.hlsl.
 * Contact: what stands on something darkens it and is lit by it, wide (a car over a road) and narrow (the tyre on it) together; it makes the title's own ambient shadow (640x352) deeper and never lighter: under a car it is never brighter than without Evil HD.
 * Reflections: what is smooth shows what is around it, by the title's own gloss: the picture itself (with fire and smoke), and where that has nothing the title's reflection picture of the level.
 * LD_EVIL2_REF=0: neither; LD_EVIL2_CONTACT=0, LD_EVIL2_MIRROR=0: one of them not. Live numbers ref.*; ref.show=1..6 shows what is made (list in the shader). LD_EVIL2_REF_TEXT=<file>: the shader's text from there, read again as it changes. */
#ifndef RSX_EVIL_REF_H
#define RSX_EVIL_REF_H
#include "rsx_evil_ref_hlsl.h"
static ev_tex* snowfall_cover(void);                     /* rsx_snowfall.h: how thick snow lies in the picture in hand */
enum { EVR_PREP, EVR_PLANE, EVR_COLOUR, EVR_SMALLER, EVR_CONTACT, EVR_MIRROR, EVR_SMOOTH, EVR_SMOOTH2, EVR_OVER, EVR_FOG, EVR_EVEN, EVR_N, EVR_U = 48 };
static ev_pass g_evr[EVR_N] = {
#define EVR(entry, cs, fmt) { "ref", g_evil_ref_text, sizeof g_evil_ref_text - 1, entry, cs, fmt, 0 }
    EVR("cs_prep", 1, 0), EVR("cs_plane", 1, 0), EVR("cs_colour", 1, 0), EVR("cs_smaller", 1, 0), EVR("cs_contact", 1, 0), EVR("ps_mirror", 0, DXGI_FORMAT_R16G16B16A16_FLOAT), EVR("cs_smooth", 1, 0), EVR("cs_smooth2", 1, 0), EVR("ps_over", 0, DXGI_FORMAT_R16G16B16A16_FLOAT), EVR("ps_fog", 0, DXGI_FORMAT_R8_UNORM), EVR("cs_even", 1, 0) };
static int g_evr_contact = -1, g_evr_mirror = -1;
static u64 g_evr_fogged;                                 /* views whose fog was kept this frame */

/* The level's reflection picture, which the title puts at the same place for every level (our notes 3.5): 256x256 a face */
static void evr_cube(void)
{
    static u32 at; g_ev.src[EV_T_CUBE] = NULL;
    for (u32 k = 0; k <= g.n_textures; k++) {
        const u32 i = k ? k - 1u : at; if (i >= g.n_textures) continue; const texcache_t* e = &g.textures[i]; if (e->offset != 0x0F0F6700u || e->location || !e->cubemap || !e->tex) continue;
        at = i; g_ev.src[EV_T_CUBE] = e->tex; return;
    }
}
/* since the last frame, in ms: what comes and goes does so at every frame rate alike */
static float evr_ms(void) { static u32 f = ~0u; static LARGE_INTEGER last, q; static float ms = 16.0f; if (f != g_ld_frames) { f = g_ld_frames; LARGE_INTEGER n; if (!q.QuadPart) QueryPerformanceFrequency(&q); QueryPerformanceCounter(&n); const double d = (double)(n.QuadPart - last.QuadPart) * 1000.0 / (double)q.QuadPart; last = n; ms = d < 0.5 ? 0.5f : d > 50.0 ? 50.0f : (float)d; } return ms; }
static void evr_run(int stage)
{
    if (g_evr_contact < 0) { g_evr_contact = ev_env("LD_EVIL2_CONTACT", 1); g_evr_mirror = ev_env("LD_EVIL2_MIRROR", 1); const char* f = getenv("LD_EVIL2_REF_TEXT"); if (f && *f) for (int i = 0; i < EVR_N; i++) g_evr[i].name = f; }
    if (stage != EV_RESOLVE && stage != EV_OPAQUE) return;
    /* a cell: one pixel of ours, so many of the scene that there are about 1280 of them in a row (at 16:9) */
    const float W = g_ev.f[0].size[0], H = g_ev.f[0].size[1], at169 = W * g_ev.f[0].nlamp[2]; const u32 n = at169 < 1500.0f ? 1u : at169 < 2700.0f ? 2u : at169 < 4000.0f ? 3u : 4u, w = ((u32)W + n - 1u) / n, h = ((u32)H + n - 1u) / n;
    float u[EVR_U] = { (float)n, 0, 0, 0,
        ev_live("ref.feet", 7.0f), ev_live("ref.dark", 1.3f), g_evr_contact ? ev_live("ref.bounce", ev_env("LD_EVIL2_LIGHT", 1) ? 0.0f : 1.0f) : 0.0f, ev_live("ref.sun", 0.35f),
        g_evr_mirror ? ev_live("ref.mirror", 1.0f) : 0.0f, ev_live("ref.level", 0.2f), ev_live("ref.coat", 1.0f), ev_live("ref.damp", 6.0f),
        ev_live("ref.show", 0.0f), ev_live("ref.long", 500.0f), ev_live("ref.keep", 1.8f), ev_live("ref.sharp", 7.0f),
        ev_live("ref.car", 0.5f), ev_live("ref.open", 0.16f), ev_live("ref.bump", 25.0f), ev_live("ref.lack", 0.15f), ev_live("ref.sky", 2.0f), 0, ev_live("ref.lamps", 7.0f), ev_live("ref.pale", 1.1f),
        ev_live("ref.wet", 0.6f), ev_live("ref.most", 0.06f), ev_live("ref.fade", 60.0f), ev_live("ref.glow", 0.4f),
        ev_live("ref.even", 0.45f), ev_live("ref.own", 1.0f), ev_live("ref.even.to", 0.035f), ev_live("ref.hold", 1.0f), 1.0f - expf(-evr_ms() / ev_live("ref.hold.ms", 1000.0f)), ev_live("ref.hold.least", 0.75f), ev_live("ref.dark.least", 0.4f), g_evr_ao ? 1.0f : 0.0f,
        ev_live("ref.dark.added", 0.85f), ev_live("ref.day.grey", 0.92f), ev_live("ref.shade", 0.05f), ev_live("ref.night", 1.6f), ev_live("ref.paint", 1.6f), 0 /* SNOW, below */, wx_wet() ? ev_live("ref.rain", 1.0f) : 0.0f, g_wx.kind || g_wx.hour ? ev_live("ref.flat", 1.0f) : 0.0f, ev_live("ref.wall", 1.0f) };
    if (!g_evr_contact) u[5] = u[7] = u[17] = 0.0f;
    ev_tex* fog = ev_get("ref fog", w, h, DXGI_FORMAT_R8_UNORM); if (!fog) return;
    if (stage == EV_RESOLVE) { if (g_ev.src[EV_T_P] && ev_run(&g_evr[EVR_FOG], &fog, 1, NULL, 0, u, EVR_U)) g_evr_fogged = g_ld_frames; return; }
    if (g_evr_fogged != g_ld_frames) return;
    const DXGI_FORMAT F = DXGI_FORMAT_R16G16B16A16_FLOAT; static const char* const names[4] = { "ref colour 0", "ref colour 1", "ref colour 2", "ref colour 3" };
    ev_tex *p[2] = { ev_get("ref far", w, h, DXGI_FORMAT_R32_FLOAT), ev_get("ref normal", w, h, F) }, *c[4], *ao = ev_get("ref contact", w, h, F), *mi = ev_get("ref mirror", w, h, F), *s[2] = { ev_get("ref contact 2", w, h, F), ev_get("ref mirror 2", w, h, F) }, *l = ev_next_light(), *pl = ev_get("ref plane", w, h, F);
    for (u32 i = 0; i < 4u; i++) if (!(c[i] = ev_get(names[i], (w + (1u << i) - 1u) >> i, (h + (1u << i) - 1u) >> i, F))) return;
    if (!p[0] || !p[1] || !ao || !mi || !s[0] || !s[1] || !l || !pl) return;
    evr_cube(); int ok = ev_run(&g_evr[EVR_PREP], p, 2, NULL, 0, u, EVR_U) && ev_run(&g_evr[EVR_PLANE], &pl, 1, p, 2, u, EVR_U) && ev_run(&g_evr[EVR_COLOUR], &c[0], 1, NULL, 0, u, EVR_U);
    for (u32 i = 1; ok && i < 4u; i++) u[21] = i == 3u, ok = ev_run(&g_evr[EVR_SMALLER], &c[i], 1, &c[i - 1u], 1, u, EVR_U);
    { ev_tex* x[3] = { p[0], p[1], c[2] }; ok = ok && ev_run(&g_evr[EVR_CONTACT], &ao, 1, x, 3, u, EVR_U); }
    { ev_tex* x[6] = { p[0], pl, c[0], c[1], c[2], c[3] }; ok = ok && ev_run(&g_evr[EVR_MIRROR], &mi, 1, x, 6, u, EVR_U); }
    { ev_tex* x[4] = { p[0], pl, ao, mi }; ok = ok && ev_run(&g_evr[EVR_SMOOTH], s, 2, x, 4, u, EVR_U); }
    { ev_tex* x[3] = { p[0], pl, s[1] }; ok = ok && ev_run(&g_evr[EVR_SMOOTH2], &mi, 1, x, 3, u, EVR_U); }
    static int flip; ev_tex *old = ev_get(flip ? "ref even 0" : "ref even 1", 8, 8, F), *now = ev_get(flip ? "ref even 1" : "ref even 0", 8, 8, F); if (!old || !now) return;
    ID3D12Resource *const particles = g_ev.src[EV_T_P], *const shadow = g_ev.src[EV_T_SHADOW]; g_ev.src[EV_T_P] = g_ev.own; g_ev.src[EV_T_SHADOW] = g_evr_ao;      /* in ps_over: the title's own picture, and its contact shadow (640x352) */
    ID3D12Resource* const motion = g_ev.src[EV_T_MOTION]; ev_tex* const lies = snowfall_cover(); if (lies) { ev_turn(lies, EV_READ); g_ev.src[EV_T_MOTION] = lies->r; u[41] = ev_live("ref.snow", 1.0f); }      /* ... and in the place of the motion how thick snow lies: it mirrors nothing */
    { ev_tex* x[6] = { p[0], pl, s[0], mi, fog, old }; if (ok && ev_run(&g_evr[EVR_OVER], &l, 1, x, 6, u, EVR_U)) { ev_take_light(l); if (ev_run(&g_evr[EVR_EVEN], &now, 1, &old, 1, u, EVR_U)) flip ^= 1; } }
    g_ev.src[EV_T_P] = particles; g_ev.src[EV_T_SHADOW] = shadow; g_ev.src[EV_T_MOTION] = motion;
    g_ev.src[EV_T_CUBE] = NULL;
}
#endif
