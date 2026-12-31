// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_evil_parts.h: the parts of Evil HD, in the order they run at a stage. A new one: its own header rsx_evil_<part>.h, included here, and a line in ev_parts(). */
#ifndef RSX_EVIL_PARTS_H
#define RSX_EVIL_PARTS_H

/* The bench's part: LD_EVIL_SHADER=<file.hlsl>, whose pixel shaders ps_opaque, ps_scene and compute shaders cs_opaque, cs_scene (RWTexture2D<float4> : register(u0)) make the light anew
 * (and ps_gbuf, ps_sun the target D, normal and sun shadow, before the lamps and before the sun)
 * from ev_t_*. The file is read again as it changes. ev_u[0..3] = the live numbers u0..u15. */
static const char* g_ev_file;
static void ev_test(int stage)
{
    static ev_pass p[6]; static int there[6], init;
    if (!init) { init = 1; static const char* const entry[6] = { "ps_opaque", "ps_scene", "cs_opaque", "cs_scene", "ps_gbuf", "ps_sun" }; char* t = NULL; long n = 0; FILE* f = fopen(g_ev_file, "rb"); if (f) { fseek(f, 0, SEEK_END); n = ftell(f); rewind(f); t = calloc(1, (size_t)n + 1); if (t) (void)fread(t, 1, (size_t)n, f); fclose(f); } else fprintf(stderr, "[evil2] no %s\n", g_ev_file);
        for (int i = 0; i < 6; i++) { p[i].name = g_ev_file; p[i].entry = entry[i]; p[i].cs = i == 2 || i == 3; p[i].fmt = i < 4 ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM; p[i].text = t; p[i].len = (size_t)n; there[i] = t && strstr(t, entry[i]); } }
    float u[16]; for (int i = 0; i < 16; i++) { char n[8]; snprintf(n, sizeof n, "u%d", i); u[i] = ev_live(n, 0.0f); }
    if (stage < EV_OPAQUE) {
        const int i = stage == EV_GBUF ? 4 : stage == EV_SUN ? 5 : -1; ev_tex* t = i >= 0 && there[i] ? ev_get("test D", (u32)g_ev.f[0].size[0], (u32)g_ev.f[0].size[1], DXGI_FORMAT_R8G8B8A8_UNORM) : NULL;
        if (t && ev_run(&p[i], &t, 1, NULL, 0, u, 16)) ev_put(t, EV_T_NORMAL);
        return;
    }
    for (int i = stage - EV_OPAQUE; i < 4; i += 2) if (there[i]) { ev_tex* t = ev_next_light(); if (t && ev_run(&p[i], &t, 1, NULL, 0, u, 16)) ev_take_light(t); }
}

static void rl_stage(int stage);      /* relief (rsx_evil_relief.h; further down in rsx_live_draw.c, behind rsx_texts.h) */
static HRESULT rl_shader(int i, ID3DBlob** out, ID3DBlob** err);
enum { RL_SHADERS = 12 };
/* the shadows (rsx_evil_shadows.h; it stands further down in rsx_live_draw.c, where the draws of the title are made) */
static void evs_run(int stage);
static int g_evs_ask;      /* get_pso_impl: only say what the pipeline is made of */
static void evs_recipe(u64 key, const ld_vs_recipe* vr, const ld_ps_recipe* pr, const render_state_t* rs, const u8* vp, u32 n_vp, const u8* fp, u32 n_fp, const rsx_vertex_layout_plan* layout, int packed);
static ev_pass g_evs_beams, g_evs_look, g_evs_calm, g_evs_keep;
#include "rsx_evil_light.h"     /* light of fire, air, light from surface to surface, glow */
#include "rsx_evil_ref.h"       /* contact and reflections */
#include "rsx_evil_live.h"      /* litter and sparks: the world reacts */
/* A number of the weather while it is being tuned: as ev_live, but out of a file no player's program reads (LD_WX_LIVE_TEST: twistedmetal/src/tm_test_env.h takes every LD_.._TEST away). */
static float wx_live(const char* name, float d);
/* Tests: weather.old=1 every number is a thing, as it was before 12-30 15:00; weather.say=1 how many of ours were the world's, frame by frame */
static int ev_test_old(void) { return wx_live("weather.old", 0) > 0; }
static void ev_test_say(int n) { if (n && wx_live("weather.say", 0) > 0) fprintf(stderr, "[weather] f%u: %d of our numbers are the world's\n", g_ld_frames, n); }
static float wx_live(const char* name, float d)
{
    static const char* file = (const char*)-1; static char text[8192]; static u32 frame = ~0u; if (file == (const char*)-1) file = getenv("LD_WX_LIVE_TEST");
    if (!file) return d;
    if (frame == ~0u || g_ld_frames - frame >= 15u) { frame = g_ld_frames; FILE* f = fopen(file, "rb"); const size_t n = f ? fread(text + 1, 1, sizeof text - 2, f) : 0; if (f) fclose(f); text[0] = '\n'; text[n + 1] = 0; }
    const size_t l = strlen(name);
    for (const char* p = strstr(text, name); p; p = strstr(p + 1, name)) if ((p[-1] == '\n' || p[-1] == ' ') && p[l] == '=') return (float)atof(p + l + 1);
    return d;
}
#include "rsx_rain.h"           /* rain and storm */
#include "rsx_snowfall.h"       /* snow that lies and falls */
#include "rsx_fogbank.h"        /* banks of fog */
#include "rsx_hoursky.h"        /* the sky of another hour */
/* Does the match's weather draw anything? As long as it is AS MADE (and with CLEAR alone: that one is the title's own numbers): one test of a number that stands still. */
static int ev_weather(void) { return (g_wx.kind || g_wx.hour) && g_wx.play && !g_ld_front_end && !g_ev.bad && (g_wx.kind == WX_SNOW ? snowfall_there() : wx_wet() ? rain_there() : g_wx.kind == WX_FOG ? fogbank_there() : hoursky_there()); }

/* While the level loads: the pipelines of fog, of the clouds and of the sky of another hour, one a frame, as rn_warm and snf_warm do for theirs: until 12-30 they were made in the first picture of the match. Called by ab_ask. */
static void wx_warm(void)
{
    if (g_wx.play || g_wx.level < 0 || !(g_wx.kind || g_wx.hour)) return; const int fog = g_wx.kind == WX_FOG, sky = hoursky_there(), smoke = smoke_less() < 1.0f; if (!(fog || sky || smoke) || !ev_make()) return;
    if ((fog || sky) && !g_rn[RN_SKY].pso && !g_rn[RN_SKY].bad) { (void)rn_ready(&g_rn[RN_SKY]); return; }
    ev_pass* const p[] = { fog ? &g_fog[0] : NULL, fog ? &g_fog[1] : NULL, sky ? &g_hsky[0] : NULL, sky == 2 ? &g_hsky[1] : NULL, smoke ? &g_hsky[2] : NULL, smoke ? &g_hsky[3] : NULL };
    for (u32 i = 0; i < sizeof p / sizeof *p; i++) if (p[i] && !p[i]->pso && !p[i]->bad) { (void)ev_ready(p[i]); return; }
}

/* The parts' own shaders by number, so that the preparation (ld_own_shader, rsx_prepare.h) has them ready before the first match; S_FALSE = no more. */
static HRESULT ev_pass_shader(const ev_pass* s, ID3DBlob** out, ID3DBlob** err)      /* the same text, name and switches as in ev_ready: then it is found there */
{
    const size_t hl = sizeof g_ev_head - 1; if (!s) return ld_compile(g_ev_head, hl, "evil2", NULL, NULL, "ev_vs", "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, err);
    char* all = malloc(hl + s->len); if (!all) return E_OUTOFMEMORY;
    memcpy(all, g_ev_head, hl); memcpy(all + hl, s->text, s->len); const HRESULT hr = ld_compile(all, hl + s->len, s->name, NULL, NULL, s->entry, s->cs ? "cs_5_0" : "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, err); free(all); return hr;
}
static HRESULT ev_own_shader(int i, ID3DBlob** out, ID3DBlob** err)
{
    if (!i--) return ev_pass_shader(NULL, out, err);
    static const struct { const ev_pass* p; int n; } own[] = { { &g_evs_look, 1 }, { &g_evs_calm, 1 }, { &g_evs_beams, 1 }, { &g_evs_keep, 1 }, { g_evl_pass, EVL_PASSES }, { g_evr, EVR_N } };
    for (u32 k = 0; k < sizeof own / sizeof *own; k++) { if (i < own[k].n) return ev_pass_shader(own[k].p + i, out, err); i -= own[k].n; }
    if (i < RL_SHADERS) return rl_shader(i, out, err);
    i -= RL_SHADERS;
    if (i < RAIN_SHADERS) return rain_shader(i, out, err);
    i -= RAIN_SHADERS; if (i < SNOWFALL_SHADERS) return snowfall_shader(i, out, err);
    i -= SNOWFALL_SHADERS; if (i < FOGBANK_SHADERS) return fogbank_shader(i, out, err);
    i -= FOGBANK_SHADERS; if (i < HOURSKY_SHADERS) return hoursky_shader(i, out, err);
    i -= HOURSKY_SHADERS;
    return evw_shader(i, out, err);
}

/* At every stage they run in this order: what adds light, then what reflects it, then what lies on the ground and is lit by its own rules. */
static void ev_parts(void)
{
    ev_add("relief", "LD_EVIL2_RELIEF", rl_stage);      /* most of it is in the title's own programs */
    ev_add("shadows", "LD_EVIL2_SHADOWS", evs_run);
    ev_add("light", "LD_EVIL2_LIGHT", evl_run);
    ev_add("ref", "LD_EVIL2_REF", evr_run);      /* behind whatever adds light: it is reflected too */
    evw_add();
    g_ev_file = getenv("LD_EVIL_SHADER"); if (g_ev_file && *g_ev_file) ev_add("test", "LD_EVIL2_TEST", ev_test);
}
/* How much shorter the title's motion blur is with Evil HD: at full speed it wiped away all of the new ground. A player who has switched the blur off keeps it off. Not in the menus: there the street is meant to be a blur, and the tread of Axel's tyres broke up into spots. LD_EVIL2_BLUR=0: the title's own */
static float ev_blur_less(void) { static int on = -1; if (on < 0) on = ev_env("LD_EVIL2_BLUR", 1); const float v = on && ev_on() && !g_ld_front_end ? 1.0f - ev_live("blur", 0.6f) : 0.0f; return v < 0.0f ? 0.0f : v > 0.95f ? 0.95f : v; }
/* Asked at every draw and at the finishing passes: is there anything to do? */
static int ev_watch(void) { static int init; if (!init) { init = 1; ev_parts(); } return ev_on() || ed_on() || ev_weather(); }
#endif
