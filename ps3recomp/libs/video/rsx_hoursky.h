// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_hoursky.h: the sky of DAY and of a NIGHT the level was not made for, while the weather is AS MADE or CLEAR (rain, storm, snow and fog have their own). Included by rsx_evil_parts.h; with and without Evil HD, on Evil HD's ground.
 * The title's own pictures of the sky were painted for one hour each; made bright they are navy and green. This one is reckoned: blue that gets pale at the horizon, clouds that drift and are lit from the side where the sun is, the sun exactly
 * where the shadows come from; by night the moon there, its light in thin clouds, stars. Over every place of the finished opaque picture where nothing stands (EV_OPAQUE); moon and stars after the title's blur of what is far (EV_SCENE). The same for everybody in a room (g_wx.seconds). Shader: rsx_hoursky.hlsl.
 * Numbers while tuning: wx_live("sky.*"). */
#ifndef RSX_HOURSKY_H
#define RSX_HOURSKY_H
#include "rsx_hoursky_hlsl.h"
enum { HOURSKY_SHADERS = 4 };
static HRESULT ev_pass_shader(const ev_pass* s, ID3DBlob** out, ID3DBlob** err);
static ev_pass g_hsky[4] = { { "hoursky", g_hsky_text, sizeof g_hsky_text - 1, "ps_sky", 0, DXGI_FORMAT_R16G16B16A16_FLOAT, 0 }, { "hoursky", g_hsky_text, sizeof g_hsky_text - 1, "ps_stars", 0, DXGI_FORMAT_R16G16B16A16_FLOAT, 0 },
    { "hoursky", g_hsky_text, sizeof g_hsky_text - 1, "ps_smoke", 0, DXGI_FORMAT_R16G16B16A16_FLOAT, 0 }, { "hoursky", g_hsky_text, sizeof g_hsky_text - 1, "ps_back", 0, DXGI_FORMAT_R16G16B16A16_FLOAT, 0 } };
/* 0: the sky is not ours, 1: day, 2: night */
static int hoursky_there(void)
{
    if (g_wx.kind != WX_AS_MADE && g_wx.kind != WX_CLEAR) return 0; const int l = g_wx.level;
    return g_wx.hour == WX_DAY ? 1 : g_wx.hour == WX_NIGHT && !(l == 4 || l == 5 || l == 8 || l == 16 || l == 18 || l == 19) ? 2 : 0;
}
static void hoursky_stage(int stage)
{
    const int is = hoursky_there(); if (!is || (stage != EV_OPAQUE && (stage != EV_SCENE || is != 2))) return; ev_tex* n = ev_next_light(); if (!n) return; const int night = is == 2, clear_ = g_wx.kind == WX_CLEAR; float u[8] = {0};
    u[0] = (float)fmod(g_wx.seconds, 7200.0); u[1] = (float)night; u[2] = night ? wx_live("sky.night", 1.0f) : wx_live("sky.day", 1.5f); u[3] = wx_live("sky.clouds", clear_ ? 0.18f : night ? 0.62f : 0.5f);
    for (u32 i = 0; i < 3u; i++) u[4 + i] = ev_be(0x0196BFC0u + 4 * i);
    if (ev_run(&g_hsky[stage == EV_SCENE], &n, 1, NULL, 0, u, 8)) ev_take_light(n);
}
/* Smoke and dust under another light than the level was made for: the title's picture of them, worked on before anybody lays it over the scene (EV_OPAQUE). It lies in the corner of P, half as wide and high as the scene. With every weather. */
static float smoke_less(void)      /* what is left of its brightness; 1: nothing to do */
{
    const int l = g_wx.level, made_night = l == 4 || l == 5 || l == 8 || l == 16 || l == 18 || l == 19; return wx_live("smoke.light", g_wx.hour == WX_NIGHT && !made_night ? 0.38f : !made_night && wx_wet() ? 0.6f : 1.0f);
}
static void smoke_stage(int stage)
{
    if (stage != EV_OPAQUE || g_ev.sp == LD_INVALID_SURFACE) return; const float k = smoke_less(); if (k >= 1.0f) return;
    const surface_t* s = &g.surfaces[g_ev.sp]; const DXGI_FORMAT F = DXGI_FORMAT_R16G16B16A16_FLOAT; if (s->fmt != F || !s->tex) return; ev_tex p = { s->tex, EV_READ, LD_PXA(s->w, LD_SQ(s)) / 2, LD_PX(s->h, LD_SQ(s)) / 2, 0, s->fmt, "P" }, *to = &p, *t = ev_get("smoke by night", p.w, p.h, F); if (!t) return;
    const float u[8] = { k, wx_live("smoke.most", 2.0f) }; if (ev_run(&g_hsky[2], &t, 1, NULL, 0, u, 8) && ev_run(&g_hsky[3], &to, 1, &t, 1, u, 8)) ev_turn(&p, EV_READ);
}
static HRESULT hoursky_shader(int i, ID3DBlob** out, ID3DBlob** err) { return i < HOURSKY_SHADERS ? ev_pass_shader(&g_hsky[i], out, err) : S_FALSE; }
#endif
