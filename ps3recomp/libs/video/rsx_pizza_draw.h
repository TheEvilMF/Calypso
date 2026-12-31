// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_pizza_draw.h: Pizza Boy's two specials on the card (what comes in: rsx_pizza.h). Included once, by rsx_live_draw.c, behind rsx_five_draw.h; it uses the noise, the root signature and the small helpers of rsx_riders.h, and has its own pipelines and its own buffer of numbers.
 *
 * Drawn where the horsemen are, for every player's view: the light of the saws and of the fire on what is round them, and the cuts in a car's skin; saws, pizza, pepperoni and strings of cheese, solid bodies in the title's own depth; fire, smoke and lumps of
 * sauce over them; sparks. Nothing is a picture: all of it is worked out by the shaders (rsx_pizza.hlsl). The bench: a tool of ours.
 *
 *   LD_PIZZA=0             none of this is made; rsx_live_draw_pizza says so, and the title's hooks use particles
 *   LD_PIZZA_HLSL=<file>   for tests: the shaders out of this file, again whenever it has changed
 */
#ifndef RSX_PIZZA_DRAW_H
#define RSX_PIZZA_DRAW_H
#include "rsx_pizza_params.h"
#include "rsx_pizza_hlsl.h"
enum { PZD_LIGHT, PZD_SAW, PZD_PIE, PZD_MEAT, PZD_DRIP, PZD_PUFF, PZD_SPARK, PZD_COVER_SAW, PZD_COVER_PIE, PZD_COVER_MEAT, PZD_COVER_PUFF, PZD_PSOS };
enum { PZ_ROW = (sizeof(pizza_params) + 255) & ~255, PZ_ALL = (sizeof(pizza_all) + 255) & ~255, PZ_FRAME = 4 * (PZ_THINGS * PZ_ROW + PZ_ALL), PZ_SETS = 8, PZ_FRAMES = 8 };
#define PIZZA_MARK 0xE00000C0u          /* its passes in LD_GPU_PASSES */
typedef char pizza_same[offsetof(pizza_params, at) == offsetof(storm_params, foot) && PZD_PSOS <= 16 ? 1 : -1];      /* storm_view fills what stands before it */
typedef struct { u32 frame, used; rsx_pizza p; } pizza_set;
static SRWLOCK g_pizza_lock = SRWLOCK_INIT; static pizza_set g_pizza_set[PZ_SETS]; static u32 g_pizza_put;
static struct { volatile LONG state; /* as g_hell.state */ ID3D12PipelineState* pso[PZD_PSOS]; ID3D12Resource* cb; u8* cb_map; u32 at, turned; volatile u32 seen; } g_pizza;
static const hell_way g_pizza_way[PZD_PSOS] = { { "vs", "ps_light", HK_LAY }, { "vs_saw", "ps_saw", HK_BODY }, { "vs_pie", "ps_pie", HK_BODY }, { "vs_meat", "ps_meat", HK_BODY }, { "vs_drip", "ps_drip", HK_BODY }, { "vs_puff", "ps_puff", HK_OVER }, { "vs_spark", "ps_spark", HK_ADD },
    { "vs_saw", "ps_cover", HK_COVER }, { "vs_pie", "ps_cover", HK_COVER }, { "vs_meat", "ps_cover", HK_COVER }, { "vs_puff", "ps_cover_puff", HK_COVER } };
static HRESULT ld_pizza_shader(int i, ID3DBlob** out, ID3DBlob** err)      /* for ld_own_shader; S_FALSE = no more */
{
    static const char* const e[] = { "vs", "vs_saw", "vs_pie", "vs_meat", "vs_drip", "vs_puff", "vs_spark", "ps_light", "ps_saw", "ps_pie", "ps_meat", "ps_drip", "ps_puff", "ps_spark", "ps_cover", "ps_cover_puff" }; typedef char pizza_all_of_them[sizeof e / sizeof *e == LD_PIZZA_SHADERS ? 1 : -1];
    if (i >= LD_PIZZA_SHADERS) return S_FALSE; return ld_compile(g_pizza_hlsl, sizeof g_pizza_hlsl - 1u, "pizza", NULL, NULL, e[i], e[i][0] == 'v' ? "vs_5_0" : "ps_5_0", 0, 0, out, err);
}
static DWORD WINAPI pizza_make(void* none_)      /* behind the maker of the horsemen, whose noise and root signature it uses */
{
    (void)none_; const ULONGLONG t0 = GetTickCount64(); while (g_hell.state < 2) Sleep(20); int ok = 0; D3D12_RANGE none = {0};
    if (g_hell.state == 2 && hell_pipelines(g_pizza.pso, g_pizza_way, PZD_PSOS, "pizza", g_pizza_hlsl, sizeof g_pizza_hlsl - 1u)) { g_pizza.cb = storm_buffer((UINT64)PZ_FRAMES * PZ_FRAME, D3D12_HEAP_TYPE_UPLOAD); ok = g_pizza.cb && SUCCEEDED(g_pizza.cb->lpVtbl->Map(g_pizza.cb, 0, &none, (void**)&g_pizza.cb_map)); }
    fprintf(stderr, ok ? "[pizza] saws and pizza made in %llu ms\n" : "[pizza] the card's driver refuses something: particles instead (%llu ms)\n", (unsigned long long)(GetTickCount64() - t0)); InterlockedExchange(&g_pizza.state, ok ? 2 : 3); return 0;
}
void rsx_live_draw_pizza_prepare(void)
{
    const int off = hell_off("LD_PIZZA"); if (!g.ready || !rsx_live_draw_tm_gpufx() || g_pizza.state) return; hell_prepare(); if (!g_hell.state || InterlockedCompareExchange(&g_pizza.state, off ? 3 : 1, 0) != 0 || off) return;
    const HANDLE t = CreateThread(NULL, 0, pizza_make, NULL, 0, NULL); if (t) { SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(t); } else InterlockedExchange(&g_pizza.state, 3);
}
static int pizza_there(void) { return g_pizza.state == 2; }
int rsx_live_draw_pizza(uint32_t frame, const rsx_pizza* p)
{
    AcquireSRWLockExclusive(&g_pizza_lock); u32 q = 0; while (q < PZ_SETS && !(g_pizza_set[q].used && g_pizza_set[q].frame == frame)) q++; if (q == PZ_SETS) q = g_pizza_put++ % PZ_SETS; pizza_set* const o = &g_pizza_set[q]; o->frame = frame; o->used = 1; o->p.saws = o->p.slashes = o->p.pies = o->p.splats = 0;
    for (int i = 0; i < p->saws && o->p.saws < RSX_SAWS; i++) if (hell_good(p->saw[i].at, 12) && hell_good(p->saw[i].way[0], 4 * p->saw[i].ways)) o->p.saw[o->p.saws++] = p->saw[i];
    for (int i = 0; i < p->slashes && o->p.slashes < RSX_SLASHES; i++) if (hell_good(p->slash[i].at, 25)) o->p.slash[o->p.slashes++] = p->slash[i];
    for (int i = 0; i < p->pies && o->p.pies < RSX_PIES; i++) if (p->pie[i].slices && hell_good(p->pie[i].at, 21 + RSX_PIE_GRID * RSX_PIE_GRID + 7)) o->p.pie[o->p.pies++] = p->pie[i];
    for (int i = 0; i < p->splats && o->p.splats < RSX_SPLATS; i++) if (p->splat[i].age >= 0 && p->splat[i].age < 1.7f && hell_good(p->splat[i].at, 11)) o->p.splat[o->p.splats++] = p->splat[i];
    ReleaseSRWLockExclusive(&g_pizza_lock); return g_pizza.state == 2 && g_ld_frames - g_pizza.seen < 30u && rsx_live_draw_tm_gpufx();
}
/* All of this frame into the scene (tmfx.t[scene], readable), whose depth is g.zdepths[zslot] (readable). cover: as ld_riders_draw */
static void ld_pizza_draw(int scene, u32 zslot, const ld_tm_view* view, u32 nv, u32 q, int cover)
{
    g_pizza.seen = g_ld_frames; const u32 want = rsx_upscale_frame(); static rsx_pizza a; u32 old = HELL_OLD; int is = 0; AcquireSRWLockShared(&g_pizza_lock); for (u32 k = 0; k < PZ_SETS; k++) if (g_pizza_set[k].used && want - g_pizza_set[k].frame < old) { old = want - g_pizza_set[k].frame; a = g_pizza_set[k].p; is = 1; } ReleaseSRWLockShared(&g_pizza_lock);
    if (!is || a.saws + a.pies + a.splats + a.slashes <= 0) return; { static u64 when; hell_reload("LD_PIZZA_HLSL", &when, g_pizza.pso, g_pizza_way, PZD_PSOS, "pizza"); } hell_run o; if (!hell_begin(&o, scene, zslot, want, 0)) return; o.pso = g_pizza.pso; o.tag = PIZZA_MARK; ld_own_drew(OWN_PIZZA); D3D12_CPU_DESCRIPTOR_HANDLE over = {0};
    if (g_pizza.turned != g_ld_frames) { g_pizza.turned = g_ld_frames; g_pizza.at = (g_pizza.at + 1u) % PZ_FRAMES; } const u32 base_at = g_pizza.at * PZ_FRAME; const D3D12_GPU_VIRTUAL_ADDRESS cb = g_pizza.cb->lpVtbl->GetGPUVirtualAddress(g_pizza.cb); const D3D12_RESOURCE_STATES see = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, draw = D3D12_RESOURCE_STATE_RENDER_TARGET; D3D12_RESOURCE_STATES zs = see;
    for (u32 v = 0; v < nv && v < 4u; v++) {
        storm_params base; memset(&base, 0, sizeof base); storm_view(&base, o.list, v, &view[v], o.w, o.h, q); base.pic[3] = (float)(g_ld_frames & 255u); static pizza_params p[PZ_THINGS]; static pizza_all H; memset(&H, 0, sizeof H); int nx = 0, bodies = 0; float disp[4], light[4] = {0}; pz_disp(disp, ld_tm_be_float(g_tmpa.blk + 0x1D0u + v * 0x20u), o.tint);
#define PZ_NEW(age_, seed_) memset(&p[nx], 0, sizeof p[nx]); memcpy(&p[nx], &base, offsetof(pizza_params, at)); memcpy(p[nx].disp, disp, 16); p[nx].sunc[3] = p[nx].up[3] = p[nx].dn[3] = 0; p[nx].eye[3] = (age_) + 3 + 50 * pz_num(seed_)
        for (int i = 0; i < a.saws; i++, nx++, bodies++) { PZ_NEW(a.saw[i].age, a.saw[i].seed); pz_saw(&p[nx], &H, &a.saw[i]); }
        for (int i = 0; i < a.pies; i++, nx++, bodies++) { PZ_NEW(a.pie[i].age, a.pie[i].seed); pz_pie(&p[nx], &H, &a.pie[i]); }
        for (int i = 0; i < a.splats; i++, nx++) { PZ_NEW(a.splat[i].age, a.splat[i].seed); pz_splat(&p[nx], &H, &a.splat[i]); }
        if (!nx) { PZ_NEW(0, 1); p[0].more[0] = 9; nx = 1; }
#undef PZ_NEW
        for (int i = 0; i < a.slashes; i++) { pz_slash(&H, &a.slash[i]); const rsx_slash* const s = &a.slash[i]; hell_ball(&base, s->at, sqrtf(s->half[0] * s->half[0] + s->half[1] * s->half[1] + s->half[2] * s->half[2]) + 1, light); } for (int i = 0; i < (int)H.n[0]; i++) hell_ball(&base, H.light[i * 2], H.light[i * 2][3], light);
        const u32 at = base_at + v * (PZ_THINGS * PZ_ROW + PZ_ALL); const D3D12_GPU_VIRTUAL_ADDRESS row = cb + at; o.all = row + PZ_THINGS * PZ_ROW; for (int i = 0; i < nx; i++) memcpy(g_pizza.cb_map + at + (u32)i * PZ_ROW, &p[i], sizeof p[i]); memcpy(g_pizza.cb_map + at + PZ_THINGS * PZ_ROW, &H, sizeof H);
#define PZ_OF(i) (o.thing = row + (UINT64)(i) * PZ_ROW)
#define PZ_IS(i, k) ((int)p[i].more[0] == (k))
        const float all[4] = { 0, 0, (float)o.w, (float)o.h }, *const see_ = base.view; o.look = o.first; PZ_OF(0); if (zs != HELL_TEXT) { tmfx_state(o.depth, zs, HELL_TEXT); zs = HELL_TEXT; }
        tmfx_state(o.pic, see, draw); hell_to(1, &o.to, NULL); if (light[2] > light[0]) { storm_port(all, 1); storm_rect(light, 1); hell_draw(&o, PZD_LIGHT, 3, 1); } storm_port(see_, 1); storm_rect(see_, 1);
        if (bodies) {
            tmfx_state(o.depth, zs, D3D12_RESOURCE_STATE_DEPTH_WRITE); hell_to(1, &o.to, &o.dsv);
            for (int i = 0; i < bodies; i++) { PZ_OF(i); if (PZ_IS(i, 0)) hell_draw(&o, PZD_SAW, PZ_SAW_CORNERS, 1); else { hell_draw(&o, PZD_PIE, PZ_PIE_CORNERS, 1); hell_draw(&o, PZD_MEAT, PZ_MEAT_CORNERS, 6); hell_draw(&o, PZD_DRIP, PZ_DRIP_CORNERS, PZ_DRIPS); } }
            tmfx_state(o.depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, HELL_TEXT); zs = HELL_TEXT; }
        hell_to(1, &o.to, NULL); for (int i = 0; i < nx; i++) if (p[i].more[0] < 6) { PZ_OF(i); hell_draw(&o, PZD_PUFF, 6, PZ_PUFFS); } for (int i = 0; i < nx; i++) if (p[i].more[0] < 6) { PZ_OF(i); hell_draw(&o, PZD_SPARK, 6, PZ_SPARKS); } tmfx_state(o.pic, draw, see);
        if (cover && ups_cover(g.list, &over)) { hell_to(1, &over, NULL); storm_port(see_, 1); storm_rect(see_, 1); for (int i = 0; i < nx; i++) if (p[i].more[0] < 6) { PZ_OF(i); if (PZ_IS(i, 0)) hell_draw(&o, PZD_COVER_SAW, PZ_SAW_CORNERS, 1); else if (PZ_IS(i, 1)) { hell_draw(&o, PZD_COVER_PIE, PZ_PIE_CORNERS, 1); hell_draw(&o, PZD_COVER_MEAT, PZ_MEAT_CORNERS, 6); } hell_draw(&o, PZD_COVER_PUFF, 6, PZ_PUFFS); } ups_cover_done(g.list); }
#undef PZ_OF
#undef PZ_IS
    }
    if (zs != see) tmfx_state(o.depth, zs, see); { static double sum[3]; static float card[240]; static u32 n_card; char s[96]; snprintf(s, sizeof s, "; %d saws, %d pizzas, %d bursts, %d cuts now", a.saws, a.pies, a.splats, a.slashes); hell_cost("pizza", &o, card, &n_card, sum, s); }
}
#endif
