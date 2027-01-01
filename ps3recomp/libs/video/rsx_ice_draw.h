// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_ice_draw.h: Dark Tooth's Popsicle on the card (what comes in: rsx_ice.h). Included once, by rsx_live_draw.c, behind rsx_pizza_draw.h; it uses the noise, the root signature and the small helpers of rsx_riders.h, and has its own pipelines and its own buffer of numbers.
 *
 * Drawn where the horsemen are, for every player's view: frost, slush and light on what is round them; the ropes of ice cream, the heaps, the sticks, solid bodies in the title's own depth; a copy of the scene as it is then; the pieces, which bend what
 * is behind them; the popsicles, a ray for each pixel through a slab of ice with the car in it; mist, powder, drops; glitter. Nothing is a picture: all of it is worked out by the shaders (rsx_ice.hlsl).
 *
 *   LD_ICE=0             none of this is made; rsx_live_draw_ice says so, and the title's hooks use particles
 *   LD_ICE_HLSL=<file>   for tests: the shaders out of this file, again whenever it has changed
 */
#ifndef RSX_ICE_DRAW_H
#define RSX_ICE_DRAW_H
#include "rsx_ice_params.h"
#include "rsx_ice_hlsl.h"
enum { ICD_GROUND, ICD_ROPE, ICD_HEAP, ICD_STICK, ICD_PIECE, ICD_BAR, ICD_PUFF, ICD_SPARK, ICD_COVER_ROPE, ICD_COVER_HEAP, ICD_COVER_STICK, ICD_COVER_PIECE, ICD_COVER_BAR, ICD_COVER_PUFF, ICD_PSOS };
enum { IC_ROW = (sizeof(ice_params) + 255) & ~255, IC_ALL = (sizeof(ice_all) + 255) & ~255, IC_FRAME = 4 * (IC_THINGS * IC_ROW + IC_ALL), IC_SETS = 8, IC_FRAMES = 8 };
#define ICE_MARK 0xE00000E0u          /* its passes in LD_GPU_PASSES */
typedef char ice_same[offsetof(ice_params, at) == offsetof(storm_params, foot) && ICD_PSOS <= 16 ? 1 : -1];      /* storm_view fills what stands before it */
typedef struct { u32 frame, used; rsx_ice p; } ice_set;
static SRWLOCK g_ice_lock = SRWLOCK_INIT; static ice_set g_ice_set[IC_SETS]; static u32 g_ice_put;
static struct { volatile LONG state; /* as g_hell.state */ ID3D12PipelineState* pso[ICD_PSOS]; ID3D12Resource* cb; u8* cb_map; u32 at, turned; volatile u32 seen; } g_ice;
static const hell_way g_ice_way[ICD_PSOS] = { { "vs", "ps_ground", HK_LAY }, { "vs_rope", "ps_rope", HK_BODY }, { "vs_heap", "ps_heap", HK_BODY }, { "vs_stick", "ps_stick", HK_BODY }, { "vs_piece", "ps_piece", HK_BODY }, { "vs", "ps_bar", HK_OVER }, { "vs_puff", "ps_puff", HK_OVER }, { "vs_spark", "ps_spark", HK_ADD },
    { "vs_rope", "ps_cover", HK_COVER }, { "vs_heap", "ps_cover", HK_COVER }, { "vs_stick", "ps_cover", HK_COVER }, { "vs_piece", "ps_cover", HK_COVER }, { "vs", "ps_cover_bar", HK_COVER }, { "vs_puff", "ps_cover_puff", HK_COVER } };
static HRESULT ld_ice_shader(int i, ID3DBlob** out, ID3DBlob** err)      /* for ld_own_shader; S_FALSE = no more */
{
    static const char* const e[] = { "vs", "vs_rope", "vs_heap", "vs_stick", "vs_piece", "vs_puff", "vs_spark", "ps_ground", "ps_rope", "ps_heap", "ps_stick", "ps_piece", "ps_bar", "ps_puff", "ps_spark", "ps_cover", "ps_cover_bar", "ps_cover_puff" }; typedef char ice_all_of_them[sizeof e / sizeof *e == LD_ICE_SHADERS ? 1 : -1];
    if (i >= LD_ICE_SHADERS) return S_FALSE; return ld_compile(g_ice_hlsl, sizeof g_ice_hlsl - 1u, "ice", NULL, NULL, e[i], e[i][0] == 'v' ? "vs_5_0" : "ps_5_0", 0, 0, out, err);
}
static DWORD WINAPI ice_make(void* none_)      /* behind the maker of the horsemen, whose noise and root signature it uses */
{
    (void)none_; const ULONGLONG t0 = GetTickCount64(); while (g_hell.state < 2) Sleep(20); int ok = 0; D3D12_RANGE none = {0};
    if (g_hell.state == 2 && hell_pipelines(g_ice.pso, g_ice_way, ICD_PSOS, "ice", g_ice_hlsl, sizeof g_ice_hlsl - 1u)) { g_ice.cb = storm_buffer((UINT64)IC_FRAMES * IC_FRAME, D3D12_HEAP_TYPE_UPLOAD); ok = g_ice.cb && SUCCEEDED(g_ice.cb->lpVtbl->Map(g_ice.cb, 0, &none, (void**)&g_ice.cb_map)); }
    fprintf(stderr, ok ? "[ice] popsicle made in %llu ms\n" : "[ice] the card's driver refuses something: particles instead (%llu ms)\n", (unsigned long long)(GetTickCount64() - t0)); InterlockedExchange(&g_ice.state, ok ? 2 : 3); return 0;
}
void rsx_live_draw_ice_prepare(void)
{
    const int off = hell_off("LD_ICE"); if (!g.ready || !rsx_live_draw_tm_gpufx() || g_ice.state) return; hell_prepare(); if (!g_hell.state || InterlockedCompareExchange(&g_ice.state, off ? 3 : 1, 0) != 0 || off) return;
    const HANDLE t = CreateThread(NULL, 0, ice_make, NULL, 0, NULL); if (t) { SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(t); } else InterlockedExchange(&g_ice.state, 3);
}
static int ice_there(void) { return g_ice.state == 2; }
int rsx_live_draw_ice(uint32_t frame, const rsx_ice* p)
{
    AcquireSRWLockExclusive(&g_ice_lock); u32 q = 0; while (q < IC_SETS && !(g_ice_set[q].used && g_ice_set[q].frame == frame)) q++; if (q == IC_SETS) q = g_ice_put++ % IC_SETS; ice_set* const o = &g_ice_set[q]; o->frame = frame; o->used = 1; o->p.creams = o->p.bars = o->p.bursts = o->p.heaps = 0;
    for (int i = 0; i < p->creams && o->p.creams < RSX_CREAMS; i++) if (p->cream[i].head > p->cream[i].tail && hell_good(p->cream[i].p[0][0], 31)) o->p.cream[o->p.creams++] = p->cream[i];
    for (int i = 0; i < p->bars && o->p.bars < RSX_BARS; i++) if (p->bar[i].half[0] > .5f && hell_good(p->bar[i].at, 27)) o->p.bar[o->p.bars++] = p->bar[i];
    for (int i = 0; i < p->bursts && o->p.bursts < RSX_BURSTS; i++) if (p->burst[i].age >= 0 && p->burst[i].age < RSX_BURST_LASTS && hell_good(p->burst[i].at, 28)) o->p.burst[o->p.bursts++] = p->burst[i];
    for (int i = 0; i < p->heaps && o->p.heaps < RSX_HEAPS; i++) if (p->heap[i].left > 0 && hell_good(p->heap[i].at, 9)) o->p.heap[o->p.heaps++] = p->heap[i];
    ReleaseSRWLockExclusive(&g_ice_lock); return g_ice.state == 2 && g_ld_frames - g_ice.seen < 30u && rsx_live_draw_tm_gpufx();
}
static D3D12_GPU_DESCRIPTOR_HANDLE ice_srv(ID3D12Resource* depth, ID3D12Resource* copy)
{
    const u32 room = tmfx_srv_rooms(HELL_SRVS); D3D12_CPU_DESCRIPTOR_HANDLE ch; D3D12_GPU_DESCRIPTOR_HANDLE gh; tmfx.srv->lpVtbl->GetCPUDescriptorHandleForHeapStart(tmfx.srv, &ch); tmfx.srv->lpVtbl->GetGPUDescriptorHandleForHeapStart(tmfx.srv, &gh); ch.ptr += (SIZE_T)room * tmfx.srv_step; gh.ptr += (UINT64)room * tmfx.srv_step;
    ID3D12Resource* const in[HELL_SRVS] = { g_hell.noise, depth, copy, g_hell.noise, g_hell.noise }; D3D12_SHADER_RESOURCE_VIEW_DESC zd = {0}; zd.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; zd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; zd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; zd.Texture2D.MipLevels = 1;
    for (int i = 0; i < HELL_SRVS; i++, ch.ptr += tmfx.srv_step) g.dev->lpVtbl->CreateShaderResourceView(g.dev, in[i], i == 1 ? &zd : NULL, ch); return gh;
}
/* All of this frame into the scene (tmfx.t[scene], readable), whose depth is g.zdepths[zslot] (readable). cover: as ld_riders_draw */
static void ld_ice_draw(int scene, u32 zslot, const ld_tm_view* view, u32 nv, u32 q, int cover)
{
    g_ice.seen = g_ld_frames; const u32 want = rsx_upscale_frame(); static rsx_ice a; u32 old = HELL_OLD; int is = 0; AcquireSRWLockShared(&g_ice_lock); for (u32 k = 0; k < IC_SETS; k++) if (g_ice_set[k].used && want - g_ice_set[k].frame < old) { old = want - g_ice_set[k].frame; a = g_ice_set[k].p; is = 1; } ReleaseSRWLockShared(&g_ice_lock);
    if (!is || a.creams + a.bars + a.bursts + a.heaps <= 0) return; { static u64 when; hell_reload("LD_ICE_HLSL", &when, g_ice.pso, g_ice_way, ICD_PSOS, "ice"); } hell_run o; if (!hell_begin(&o, scene, zslot, want, 0)) return; o.pso = g_ice.pso; o.tag = ICE_MARK; ld_own_drew(OWN_ICE); D3D12_CPU_DESCRIPTOR_HANDLE over = {0};
    ID3D12Resource* const copy = tmfx.t[TF_FULL0 + TF_FULL1 - scene]; const D3D12_GPU_DESCRIPTOR_HANDLE look = ice_srv(o.depth, copy);      /* the scene as it is behind the ice goes into the other full picture, which is free here */
    if (g_ice.turned != g_ld_frames) { g_ice.turned = g_ld_frames; g_ice.at = (g_ice.at + 1u) % IC_FRAMES; } const u32 base_at = g_ice.at * IC_FRAME; const D3D12_GPU_VIRTUAL_ADDRESS cb = g_ice.cb->lpVtbl->GetGPUVirtualAddress(g_ice.cb); const D3D12_RESOURCE_STATES see = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, draw = D3D12_RESOURCE_STATE_RENDER_TARGET; D3D12_RESOURCE_STATES zs = see;
    for (u32 v = 0; v < nv && v < 4u; v++) {
        storm_params base; memset(&base, 0, sizeof base); storm_view(&base, o.list, v, &view[v], o.w, o.h, q); base.pic[3] = (float)(g_ld_frames & 255u); static ice_params p[IC_THINGS]; static ice_all H; memset(&H, 0, sizeof H); int nx = 0, pieces = 0, order[RSX_BARS]; float disp[4], light[4] = {0}, behind[4] = {0}, box[IC_THINGS][4]; memset(box, 0, sizeof box); ic_disp(disp, ld_tm_be_float(g_tmpa.blk + 0x1D0u + v * 0x20u), o.tint);
#define IC_NEW(age_, seed_, what_) memset(&p[nx], 0, sizeof p[nx]); memcpy(&p[nx], &base, offsetof(ice_params, at)); memcpy(p[nx].disp, disp, 16); p[nx].sunc[3] = p[nx].up[3] = p[nx].dn[3] = 0; p[nx].eye[3] = (age_) + 3 + 50 * ic_num(seed_); p[nx].x[3] = (age_); p[nx].y[3] = ic_num(seed_); p[nx].z[3] = (float)(what_)
        for (int i = 0; i < a.bars; i++, nx++) { const rsx_bar* const s = &a.bar[i]; IC_NEW(s->age, s->seed, IC_BAR); ic_bar(&p[nx], &H, s); const float m = 1.4f, lo[3] = { -s->half[0] - m, -s->half[1] - m, -s->half[2] - m }, hi[3] = { s->half[0] + m, s->half[1] + m, s->half[2] + m }; hell_box(&base, s->at, s->x, s->y, s->z, lo, hi, box[nx]); if (box[nx][2] > box[nx][0]) hell_ball(&base, s->at, s->half[1] + 9, behind);
            int k = i; float d = 0; for (int j = 0; j < 3; j++) d += (s->at[j] - base.eye[j]) * (s->at[j] - base.eye[j]); for (; k > 0; k--) { const rsx_bar* const u = &a.bar[order[k - 1]]; float e = 0; for (int j = 0; j < 3; j++) e += (u->at[j] - base.eye[j]) * (u->at[j] - base.eye[j]); if (e >= d) break; order[k] = order[k - 1]; } order[k] = i; }      /* the far ones first */
        for (int i = 0; i < a.bursts; i++, nx++) { IC_NEW(a.burst[i].age, a.burst[i].seed, IC_BURST); ic_burst(&p[nx], &H, &a.burst[i]); if (a.burst[i].kind) { pieces++; hell_ball(&base, a.burst[i].at, 14 + 50 * ic_lim(a.burst[i].age, 0, 1), behind); } }
        for (int i = 0; i < a.creams; i++, nx++) { IC_NEW(a.cream[i].age, a.cream[i].seed, IC_CREAM); ic_cream(&p[nx], &H, &a.cream[i]); }
        for (int i = 0; i < a.heaps; i++, nx++) { IC_NEW(a.heap[i].age, a.heap[i].seed, IC_HEAP); ic_heap(&p[nx], &H, &a.heap[i]); }
#undef IC_NEW
        for (int i = 0; i < (int)H.n[0]; i++) hell_ball(&base, H.light[i * 2], H.light[i * 2][3], light); for (int i = 0; i < (int)H.n[1]; i++) hell_ball(&base, H.spot[i * 3], 1.2f * (H.spot[i * 3][3] > H.spot[i * 3 + 1][3] ? H.spot[i * 3][3] : H.spot[i * 3 + 1][3]), light);
        const u32 at = base_at + v * (IC_THINGS * IC_ROW + IC_ALL); const D3D12_GPU_VIRTUAL_ADDRESS row = cb + at; o.all = row + IC_THINGS * IC_ROW; for (int i = 0; i < nx; i++) memcpy(g_ice.cb_map + at + (u32)i * IC_ROW, &p[i], sizeof p[i]); memcpy(g_ice.cb_map + at + IC_THINGS * IC_ROW, &H, sizeof H);
#define IC_OF(i) (o.thing = row + (UINT64)(i) * IC_ROW)
#define IC_IS(i, k) ((int)p[i].z[3] == (k))
#define IC_BODIES(rope_, heap_, stick_) for (int i = 0; i < nx; i++) { IC_OF(i); if (IC_IS(i, IC_CREAM)) hell_draw(&o, rope_, IC_ROPE_CORNERS, 2); else if (IC_IS(i, IC_HEAP)) hell_draw(&o, heap_, IC_HEAP_CORNERS, 1); else if (IC_IS(i, IC_BAR) || p[i].a[3] > .5f) hell_draw(&o, stick_, IC_STICK_CORNERS, 1); }
        const float all[4] = { 0, 0, (float)o.w, (float)o.h }, *const see_ = base.view; o.look = look; IC_OF(0); if (zs != HELL_TEXT) { tmfx_state(o.depth, zs, HELL_TEXT); zs = HELL_TEXT; }
        tmfx_state(o.pic, see, draw); hell_to(1, &o.to, NULL); if (light[2] > light[0]) { storm_port(all, 1); storm_rect(light, 1); hell_draw(&o, ICD_GROUND, 3, 1); } storm_port(see_, 1); storm_rect(see_, 1);
        tmfx_state(o.depth, zs, D3D12_RESOURCE_STATE_DEPTH_WRITE); hell_to(1, &o.to, &o.dsv); IC_BODIES(ICD_ROPE, ICD_HEAP, ICD_STICK)
        if (behind[2] > behind[0]) {
            D3D12_TEXTURE_COPY_LOCATION d = {0}, s = {0}; d.pResource = copy; s.pResource = o.pic; d.Type = s.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; const float *const c = behind; const D3D12_BOX b = { (UINT)ic_lim(c[0] - 8, see_[0], see_[2]), (UINT)ic_lim(c[1] - 8, see_[1], see_[3]), 0, (UINT)ic_lim(c[2] + 8, see_[0], see_[2]), (UINT)ic_lim(c[3] + 8, see_[1], see_[3]), 1 };
            tmfx_state(o.pic, draw, D3D12_RESOURCE_STATE_COPY_SOURCE); tmfx_state(copy, see, D3D12_RESOURCE_STATE_COPY_DEST); if (b.right > b.left && b.bottom > b.top) g.list->lpVtbl->CopyTextureRegion(g.list, &d, b.left, b.top, 0, &s, &b); tmfx_state(copy, D3D12_RESOURCE_STATE_COPY_DEST, see); tmfx_state(o.pic, D3D12_RESOURCE_STATE_COPY_SOURCE, draw);
            if (pieces) { hell_to(1, &o.to, &o.dsv); for (int i = 0; i < nx; i++) if (IC_IS(i, IC_BURST) && p[i].a[3] > .5f) { IC_OF(i); hell_draw(&o, ICD_PIECE, 36, p[i].a[3] > 1.5f ? IC_PIECES : 84); } } }
        tmfx_state(o.depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, HELL_TEXT); zs = HELL_TEXT; hell_to(1, &o.to, NULL);
        storm_port(all, 1); for (int j = 0; j < a.bars; j++) { const int i = order[j]; if (box[i][2] <= box[i][0]) continue; storm_rect(box[i], 1); IC_OF(i); hell_draw(&o, ICD_BAR, 3, 1); } storm_port(see_, 1); storm_rect(see_, 1);
        for (int i = 0; i < nx; i++) { IC_OF(i); hell_draw(&o, ICD_PUFF, 6, IC_PUFFS); } for (int i = 0; i < nx; i++) if (!IC_IS(i, IC_CREAM) && !IC_IS(i, IC_HEAP)) { IC_OF(i); hell_draw(&o, ICD_SPARK, 6, IC_IS(i, IC_BAR) ? 70 : IC_SPARKS); } tmfx_state(o.pic, draw, see);
        if (cover && ups_cover(g.list, &over)) { hell_to(1, &over, NULL); storm_port(see_, 1); storm_rect(see_, 1); IC_BODIES(ICD_COVER_ROPE, ICD_COVER_HEAP, ICD_COVER_STICK) for (int i = 0; i < nx; i++) { IC_OF(i); if (IC_IS(i, IC_BURST) && p[i].a[3] > .5f) hell_draw(&o, ICD_COVER_PIECE, 36, p[i].a[3] > 1.5f ? IC_PIECES : 84); hell_draw(&o, ICD_COVER_PUFF, 6, IC_PUFFS); }
            storm_port(all, 1); for (int i = 0; i < a.bars; i++) if (box[i][2] > box[i][0]) { storm_rect(box[i], 1); IC_OF(i); hell_draw(&o, ICD_COVER_BAR, 3, 1); } ups_cover_done(g.list); }
#undef IC_OF
#undef IC_IS
#undef IC_BODIES
    }
    if (zs != see) tmfx_state(o.depth, zs, see); { static double sum[3]; static float card[240]; static u32 n_card; char s[96]; snprintf(s, sizeof s, "; %d sprays, %d popsicles, %d bursts, %d heaps now", a.creams, a.bars, a.bursts, a.heaps); 
        if (g_gp.on > 0) { static double last; double all = 0; for (u32 k = 0; k < g_gp.n_sum; k++) if (g_gp.sum[k].tag >= ICE_MARK && g_gp.sum[k].tag < ICE_MARK + ICD_PSOS) all += g_gp.sum[k].ms; const double one = all >= last ? all - last : all; last = all; if (one > 0 && one < 50) card[n_card++ % 240u] = (float)one; ld_gp_mark(ICE_MARK + 15u); }      /* what the card needed for the newest picture that has been counted */
        hell_cost("ice", &o, card, &n_card, sum, s); }
}
#endif
