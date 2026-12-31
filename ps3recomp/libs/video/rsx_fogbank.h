// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_fogbank.h: WEATHER FOG (g_wx.kind WX_FOG): banks that drift through the level, with lamps and fire glowing in them. Included by rsx_evil_parts.h; with and without Evil HD, on Evil HD's ground. Shaders: rsx_fogbank.hlsl.
 * At EV_OPAQUE, over the finished opaque picture and under smoke and fire: a way of 24 steps through a field of thickness in the world for each place of a picture of 640 x 352, then laid over at full size, along edges of the depth.
 * The field hangs on the place in the world and the clock of the match only: the same bank stands at the same place for everybody. Its colour is the title's own haze colour (twistedmetal/src/tm_sky_light.cpp sets it), its thickness is the
 * same on every PC, with and without Evil HD. On purpose never thicker than a car at 300 feet can be seen through. Numbers while tuning: wx_live("fog.*"). */
#ifndef RSX_FOGBANK_H
#define RSX_FOGBANK_H
#include "rsx_fogbank_hlsl.h"
enum { FOGBANK_SHADERS = 2 };
static ev_pass g_fog[2] = { { "fogbank", g_fog_text, sizeof g_fog_text - 1, "cs_fog", 1, DXGI_FORMAT_R16G16B16A16_FLOAT, 0 }, { "fogbank", g_fog_text, sizeof g_fog_text - 1, "ps_fog", 0, DXGI_FORMAT_R16G16B16A16_FLOAT, 0 } };
static HRESULT ev_pass_shader(const ev_pass* s, ID3DBlob** out, ID3DBlob** err);
static int fogbank_there(void) { return 1; }
static void fogbank_stage(int stage)
{
    if (g_wx.kind != WX_FOG) return;
    if (stage == EV_GBUF) { ab_run(); return; }      /* the level from above */
    if (stage != EV_OPAQUE) return;
    float u[32] = {0}; ev_tex* above = ab_picture(u); const int night = g_wx.night; const u32 W = LD_SA(LD_SQ(&g.surfaces[g_ev.sa])) * 4u;
    ev_tex *a = ev_get("fogbank", W, 352, DXGI_FORMAT_R16G16B16A16_FLOAT), *n = ev_next_light(), *x[2] = { above, a }; if (!a || !n) return;
    static const u32 haze = 0x00F5A4E0u, sun = 0x0196BFC0u; const float k = wx_live("fog.light", 1.0f), s = wx_live("fog.sun", night ? 0.06f : 0.09f);
    for (u32 i = 0; i < 3u; i++) { u[8 + i] = ev_be(haze + 4 * i) * k; u[12 + i] = ev_be(sun + 4 * i) * s; if (!(u[8 + i] >= 0 && u[8 + i] < 8)) u[8 + i] = 0.2f; if (!(u[12 + i] >= 0 && u[12 + i] < 8)) u[12 + i] = 0; }
    u[11] = (float)fmod(g_wx.seconds, 3600.0); u[15] = wx_live("fog.narrow", 0.72f); u[16] = wx_live("fog.eats", 0.0016f); u[17] = wx_live("fog.banks", 1.0f); u[18] = wx_live("fog.high", 70.0f); u[19] = wx_live("fog.ground", 1.3f);
    u[20] = wx_live("fog.wind.x", 5.0f); u[21] = wx_live("fog.wind.y", 2.5f); u[22] = wx_live("fog.lamps", g_wx.level == 5 || g_wx.level == 18 ? 0.3f : 1.0f); u[23] = wx_live("fog.fire", 2.5f);
    if (ev_run(&g_fog[0], &a, 1, x, 1, u, 24) && ev_run(&g_fog[1], &n, 1, x, 2, u, 24)) ev_take_light(n);
}
static HRESULT fogbank_shader(int i, ID3DBlob** out, ID3DBlob** err) { return i < FOGBANK_SHADERS ? ev_pass_shader(&g_fog[i], out, err) : S_FALSE; }
#endif
