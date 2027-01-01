// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_wave_draw.h: Thumper's Sound Wave on the card (what comes in: rsx_wave.h). Included once, by rsx_live_draw.c, behind rsx_pizza_draw.h; it uses the noise, the root signature and the small helpers of rsx_riders.h, and has its own pipelines and its own buffer of numbers.
 *
 * Drawn where the pizza is, for every player's view: the light of the wave on road and houses; the towers and the slabs of the road, solid bodies in the title's own depth; then the picture as it is by now is copied and drawn anew through the wave, bent,
 * with the swells of the road; dust and sparks over it. Nothing is a picture: all of it is worked out by the shaders (rsx_wave.hlsl). The copy is the finishing chain's other full picture, as rsx_five_draw.h uses it.
 *
 *   LD_WAVE_HLSL=<file>   for tests: the shaders out of this file, again whenever it has changed
 */
#ifndef RSX_WAVE_DRAW_H
#define RSX_WAVE_DRAW_H
#include "rsx_wave_params.h"
#include "rsx_wave_hlsl.h"
enum { WVD_LIGHT, WVD_TOWER, WVD_SLAB, WVD_BEND, WVD_PUFF, WVD_SPARK, WVD_COVER, WVD_COVER_TOWER, WVD_COVER_PUFF, WVD_PSOS };
enum { WV_ROW = (sizeof(wave_params) + 255) & ~255, WV_FRAME = 4 * WV_THINGS * WV_ROW, WV_SETS = 8, WV_FRAMES = 8 };
#define WAVE_MARK 0xE00000E0u           /* its passes in LD_GPU_PASSES */
typedef char wave_same[offsetof(wave_params, at) == offsetof(storm_params, foot) && WVD_PSOS <= 16 ? 1 : -1];      /* storm_view fills what stands before it */
typedef struct { u32 frame, used; rsx_waves p; } wave_set;
static SRWLOCK g_wave_lock = SRWLOCK_INIT; static wave_set g_wave_set[WV_SETS]; static u32 g_wave_put;
static struct { volatile LONG state; /* as g_hell.state */ ID3D12PipelineState* pso[WVD_PSOS]; ID3D12Resource* cb; u8* cb_map; u32 at, turned; volatile u32 seen; } g_wave;
static const hell_way g_wave_way[WVD_PSOS] = { { "vs", "ps_light", HK_LAY }, { "vs_tower", "ps_tower", HK_BODY }, { "vs_slab", "ps_slab", HK_BODY }, { "vs", "ps_bend", HK_OVER }, { "vs_puff", "ps_puff", HK_OVER }, { "vs_spark", "ps_spark", HK_ADD },
    { "vs", "ps_cover", HK_COVER }, { "vs_tower", "ps_cover_solid", HK_COVER }, { "vs_puff", "ps_cover_puff", HK_COVER } };
static HRESULT ld_wave_shader(int i, ID3DBlob** out, ID3DBlob** err)      /* for ld_own_shader; S_FALSE = no more */
{
    static const char* const e[] = { "vs", "vs_tower", "vs_slab", "vs_puff", "vs_spark", "ps_light", "ps_bend", "ps_tower", "ps_slab", "ps_puff", "ps_spark", "ps_cover", "ps_cover_solid", "ps_cover_puff" }; typedef char wave_all_of_them[sizeof e / sizeof *e == LD_WAVE_SHADERS ? 1 : -1];
    if (i >= LD_WAVE_SHADERS) return S_FALSE; return ld_compile(g_wave_hlsl, sizeof g_wave_hlsl - 1u, "wave", NULL, NULL, e[i], e[i][0] == 'v' ? "vs_5_0" : "ps_5_0", 0, 0, out, err);
}
static DWORD WINAPI wave_make(void* none_)      /* behind the maker of the horsemen, whose noise and root signature it uses */
{
    (void)none_; const ULONGLONG t0 = GetTickCount64(); while (g_hell.state < 2) Sleep(20); int ok = 0; D3D12_RANGE none = {0};
    if (g_hell.state == 2 && hell_pipelines(g_wave.pso, g_wave_way, WVD_PSOS, "wave", g_wave_hlsl, sizeof g_wave_hlsl - 1u)) { g_wave.cb = storm_buffer((UINT64)WV_FRAMES * WV_FRAME, D3D12_HEAP_TYPE_UPLOAD); ok = g_wave.cb && SUCCEEDED(g_wave.cb->lpVtbl->Map(g_wave.cb, 0, &none, (void**)&g_wave.cb_map)); }
    fprintf(stderr, ok ? "[wave] towers and waves made in %llu ms\n" : "[wave] the card's driver refuses something: particles instead (%llu ms)\n", (unsigned long long)(GetTickCount64() - t0)); InterlockedExchange(&g_wave.state, ok ? 2 : 3); return 0;
}
void rsx_live_draw_wave_prepare(void)
{
    if (!g.ready || !rsx_live_draw_tm_gpufx() || g_wave.state) return; hell_prepare(); if (!g_hell.state || InterlockedCompareExchange(&g_wave.state, 1, 0) != 0) return;
    const HANDLE t = CreateThread(NULL, 0, wave_make, NULL, 0, NULL); if (t) { SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(t); } else InterlockedExchange(&g_wave.state, 3);
}
static int wave_there(void) { return g_wave.state == 2; }
int rsx_live_draw_wave(uint32_t frame, const rsx_waves* p)
{
    AcquireSRWLockExclusive(&g_wave_lock); u32 q = 0; while (q < WV_SETS && !(g_wave_set[q].used && g_wave_set[q].frame == frame)) q++; if (q == WV_SETS) q = g_wave_put++ % WV_SETS; wave_set* const o = &g_wave_set[q]; o->frame = frame; o->used = 1; o->p.waves = o->p.towers = 0;
    for (int i = 0; i < p->waves && o->p.waves < RSX_WAVES; i++) if (hell_good(p->wave[i].at, 17 + RSX_WAVE_ROWS * RSX_WAVE_COLS + RSX_WAVE_COLS) && p->wave[i].run > 1 && p->wave[i].half[0] > 1) o->p.wave[o->p.waves++] = p->wave[i];
    for (int i = 0; i < p->towers && o->p.towers < RSX_TOWERS; i++) if (hell_good(p->tower[i].at, 19) && p->tower[i].out + p->tower[i].dust > 0) o->p.tower[o->p.towers++] = p->tower[i];
    ReleaseSRWLockExclusive(&g_wave_lock); return g_wave.state == 2 && g_ld_frames - g_wave.seen < 30u && rsx_live_draw_tm_gpufx();
}
/* The picture as it is now into `copy`: as much of it as the part c takes. pic stands in `from` before and in `to` behind it */
static void wave_copy(ID3D12Resource* pic, ID3D12Resource* copy, const float c[4], u32 w, u32 h, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to)
{
    tmfx_state(pic, from, D3D12_RESOURCE_STATE_COPY_SOURCE); tmfx_state(copy, HELL_TEXT, D3D12_RESOURCE_STATE_COPY_DEST); D3D12_TEXTURE_COPY_LOCATION d = {0}, s = {0}; d.pResource = copy; s.pResource = pic; d.Type = s.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    const D3D12_BOX b = { (UINT)c[0], (UINT)c[1], 0, (UINT)c[2] < w ? (UINT)c[2] : w, (UINT)c[3] < h ? (UINT)c[3] : h, 1 }; if (b.right > b.left && b.bottom > b.top) g.list->lpVtbl->CopyTextureRegion(g.list, &d, b.left, b.top, 0, &s, &b); tmfx_state(copy, D3D12_RESOURCE_STATE_COPY_DEST, HELL_TEXT); tmfx_state(pic, D3D12_RESOURCE_STATE_COPY_SOURCE, to);
}
/* The part of the view that one of them can change. more: so many feet round it (its light) */
static void wave_part(const storm_params* base, const rsx_wave* s, float more, float o[4])
{
    const float way[3] = { s->way[0], s->way[1], 0 }, side[3] = { s->way[1], -s->way[0], 0 }, z[3] = { 0, 0, 1 }; float lo_z = 0, hi_z = 0; for (int i = 0; i < RSX_WAVE_ROWS * RSX_WAVE_COLS; i++) { if (s->ground[i] < lo_z) lo_z = s->ground[i]; if (s->ground[i] > hi_z) hi_z = s->ground[i]; }
    float far_ = 0, back = 1e6f; for (int w = 0; w < 2; w++) if (s->strength[w] > 0 && s->front[w] > 0) { if (s->front[w] > far_) far_ = s->front[w]; if (s->front[w] < back) back = s->front[w]; } if (far_ <= 0) return; const float W = s->half[1] * 1.25f + more + 4, lo[3] = { -W, more > 20 ? back - more : back - 110 > 0 ? back - 110 : 0, lo_z - 2 }, hi[3] = { W, far_ + 9 + more, hi_z + s->high + (more > 20 ? more * .5f : 3) }; hell_box(base, s->at, side, way, z, lo, hi, o);
}
/* All of this frame into the scene (tmfx.t[scene], readable), whose depth is g.zdepths[zslot] (readable). cover: as ld_riders_draw */
static void ld_wave_draw(int scene, u32 zslot, const ld_tm_view* view, u32 nv, u32 q, int cover)
{
    g_wave.seen = g_ld_frames; const u32 want = rsx_upscale_frame(); static rsx_waves a_; u32 old = HELL_OLD; int is = 0; AcquireSRWLockShared(&g_wave_lock); for (u32 k = 0; k < WV_SETS; k++) if (g_wave_set[k].used && want - g_wave_set[k].frame < old) { old = want - g_wave_set[k].frame; a_ = g_wave_set[k].p; is = 1; } ReleaseSRWLockShared(&g_wave_lock);
    if (!is || a_.waves + a_.towers <= 0) return; { static u64 when; hell_reload("LD_WAVE_HLSL", &when, g_wave.pso, g_wave_way, WVD_PSOS, "wave"); } hell_run o; if (!hell_begin(&o, scene, zslot, want, 0)) return; o.pso = g_wave.pso; o.tag = WAVE_MARK; ld_own_drew(OWN_WAVE); D3D12_CPU_DESCRIPTOR_HANDLE over = {0};
    ID3D12Resource* const copy = tmfx.t[TF_FULL0 + TF_FULL1 - scene]; const u32 room = tmfx_srv_rooms(HELL_SRVS); hell_srv(room, o.depth, copy, 0); D3D12_GPU_DESCRIPTOR_HANDLE look; tmfx.srv->lpVtbl->GetGPUDescriptorHandleForHeapStart(tmfx.srv, &look); look.ptr += (UINT64)room * tmfx.srv_step; o.look = look;      /* t2: the copy */
    if (g_wave.turned != g_ld_frames) { g_wave.turned = g_ld_frames; g_wave.at = (g_wave.at + 1u) % WV_FRAMES; } const u32 base_at = g_wave.at * WV_FRAME; const D3D12_GPU_VIRTUAL_ADDRESS cb = g_wave.cb->lpVtbl->GetGPUVirtualAddress(g_wave.cb); const D3D12_RESOURCE_STATES see = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, draw = D3D12_RESOURCE_STATE_RENDER_TARGET, deep = D3D12_RESOURCE_STATE_DEPTH_WRITE;
    tmfx_state(o.depth, see, HELL_TEXT); tmfx_state(copy, see, HELL_TEXT); tmfx_state(o.pic, see, draw);
    for (u32 v = 0; v < nv && v < 4u; v++) {
        storm_params base; memset(&base, 0, sizeof base); storm_view(&base, o.list, v, &view[v], o.w, o.h, q); base.pic[3] = (float)(g_ld_frames & 255u); static wave_params p[WV_THINGS]; int nx = 0; float disp[4], light[WV_THINGS][4] = {{0}}, part[RSX_WAVES][4] = {{0}}; wv_disp(disp, ld_tm_be_float(g_tmpa.blk + 0x1D0u + v * 0x20u), o.tint);
        int of[RSX_WAVES]; for (int i = 0; i < a_.waves; i++) { int k = i; const float* const e = base.eye; for (; k > 0 && hypotf(a_.wave[of[k - 1]].at[0] - e[0], a_.wave[of[k - 1]].at[1] - e[1]) < hypotf(a_.wave[i].at[0] - e[0], a_.wave[i].at[1] - e[1]); k--) of[k] = of[k - 1]; of[k] = i; }      /* the farthest first: the nearer one bends it, too */
#define WV_NEW(age_, seed_) memset(&p[nx], 0, sizeof p[nx]); memcpy(&p[nx], &base, offsetof(wave_params, at)); memcpy(p[nx].disp, disp, 16); p[nx].sunc[3] = p[nx].up[3] = p[nx].dn[3] = p[nx].ry[3] = 0; p[nx].eye[3] = (age_) + 3 + 20 * wv_num(seed_)
        for (int i = 0; i < a_.waves; i++, nx++) { const rsx_wave* const s = &a_.wave[of[i]]; WV_NEW(s->age, s->seed); wv_wave(&p[nx], s); wave_part(&base, s, 50, light[nx]); wave_part(&base, s, 0, part[i]); }
        for (int i = 0; i < a_.towers; i++, nx++) { const rsx_tower* const s = &a_.tower[i]; WV_NEW(s->age, s->seed); wv_tower(&p[nx], s); hell_ball(&base, s->at, 44, light[nx]); }
#undef WV_NEW
        const u32 at = base_at + v * WV_THINGS * WV_ROW; const D3D12_GPU_VIRTUAL_ADDRESS row = cb + at; o.all = row; for (int i = 0; i < nx; i++) memcpy(g_wave.cb_map + at + (u32)i * WV_ROW, &p[i], sizeof p[i]);
#define WV_OF(i) (o.thing = row + (UINT64)(u32)(i) * WV_ROW)
        const float all[4] = { 0, 0, (float)o.w, (float)o.h }, *const see_ = base.view; float whole[4] = {0}; for (int i = 0; i < a_.waves; i++) hell_join(whole, part[i]); if (whole[2] > whole[0]) { wave_copy(o.pic, copy, whole, o.w, o.h, draw, draw); }      /* the slabs carry the road they were torn from */
        hell_to(1, &o.to, NULL); storm_port(all, 1); for (int i = 0; i < nx; i++) if (light[i][2] > light[i][0]) { WV_OF(i); storm_rect(light[i], 1); hell_draw(&o, WVD_LIGHT, 3, 1); }
        tmfx_state(o.depth, HELL_TEXT, deep); hell_to(1, &o.to, &o.dsv); storm_port(see_, 1); storm_rect(see_, 1);
        for (int i = 0; i < nx; i++) { WV_OF(i); if (i >= a_.waves && a_.tower[i - a_.waves].out > 0) hell_draw(&o, WVD_TOWER, WV_BOX_CORNERS, 2 * WV_BOXES + 2); hell_draw(&o, WVD_SLAB, WV_SLAB_CORNERS, i < a_.waves ? WV_SLABS : WV_STONES); } tmfx_state(o.depth, deep, HELL_TEXT);
        for (int i = 0; i < a_.waves; i++) if (part[i][2] > part[i][0]) { wave_copy(o.pic, copy, part[i], o.w, o.h, draw, draw); hell_to(1, &o.to, NULL); storm_port(all, 1); storm_rect(part[i], 1); WV_OF(i); hell_draw(&o, WVD_BEND, 3, 1); }
        hell_to(1, &o.to, NULL); storm_port(see_, 1); storm_rect(see_, 1); for (int i = 0; i < nx; i++) { WV_OF(i); hell_draw(&o, WVD_PUFF, 6, i < a_.waves ? WV_PUFFS : WV_TOWER_PUFFS); } for (int i = 0; i < a_.waves; i++) { WV_OF(i); hell_draw(&o, WVD_SPARK, 6, WV_SPARKS); }
        if (cover && ups_cover(g.list, &over)) { hell_to(1, &over, NULL); for (int i = 0; i < nx; i++) { WV_OF(i); if (i < a_.waves) { if (part[i][2] > part[i][0]) { storm_port(all, 1); storm_rect(part[i], 1); hell_draw(&o, WVD_COVER, 3, 1); } } else if (a_.tower[i - a_.waves].out > 0) { storm_port(see_, 1); storm_rect(see_, 1); hell_draw(&o, WVD_COVER_TOWER, WV_BOX_CORNERS, 2 * WV_BOXES + 2); } storm_port(see_, 1); storm_rect(see_, 1); hell_draw(&o, WVD_COVER_PUFF, 6, i < a_.waves ? WV_PUFFS : WV_TOWER_PUFFS); } ups_cover_done(g.list); }
#undef WV_OF
    }
    tmfx_state(o.pic, draw, see); tmfx_state(copy, HELL_TEXT, see); tmfx_state(o.depth, HELL_TEXT, see); { static double sum[3]; char s[96]; snprintf(s, sizeof s, "; %d waves, %d pairs of towers now", a_.waves, a_.towers); hell_cost("wave", &o, g_gp_wave.of, &g_gp_wave.n, sum, s); }
}
#endif
