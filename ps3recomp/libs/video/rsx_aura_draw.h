// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_aura_draw.h: the aura of a tournament's winner on the card (what comes in: rsx_aura.h; how it looks: rsx_aura.hlsl). Included once, by rsx_live_draw.c, behind rsx_ice_draw.h; it uses the noise, the small picture, the root signature and the small
 * helpers of rsx_riders.h, and has its own pipelines, its own buffer and an atlas of outlines.
 *
 * For every player's view, before all other effects of ours, so that no special is ever hidden by it: the outline of each car that wears one (its own pixels, found by the scene's depth in the car's box) goes into a tile of the atlas and is smeared twice; rim, glow,
 * mist on the body and light on the road are laid on the scene; smoke and heads go into the small picture, which is smoothed and laid over the scene; bright threads; the cover for the upscaler. Nobody has one: nothing is done.
 *
 *   LD_AURA_HLSL=<file>   for tests: the shaders out of this file, again whenever it has changed
 *   LD_STORM_DUMP=<dir>   for tests (rsx_storm.h): the scene before the aura, and beside it aura_<n>.bin, what came in; tools/aura draws it without the game
 */
#ifndef RSX_AURA_DRAW_H
#define RSX_AURA_DRAW_H
#include "rsx_aura_params.h"
#include "rsx_aura_hlsl.h"
enum { AUD_MASK, AUD_SMEAR_X, AUD_SMEAR_Y, AUD_BODY, AUD_EMPTY, AUD_SMOKE, AUD_GHOST, AUD_SOFT, AUD_OVER, AUD_WISP, AUD_COVER, AUD_PSOS };
enum { AU_ROW = (sizeof(aura_params) + 255) & ~255, AU_FRAMES = 8, AU_FRAME = 4 * AU_MOST * AU_ROW, AU_SETS = 8 };
#define AURA_MARK 0xE0040000u           /* its passes in LD_GPU_PASSES */
typedef char aura_same[offsetof(aura_params, at) == offsetof(storm_params, foot) && AUD_PSOS <= 15 && sizeof(aura_params) <= 4096 ? 1 : -1];      /* storm_view fills what stands before it */
typedef struct { u32 frame, used; int n; rsx_aura a[RSX_AURAS]; } aura_set;
static SRWLOCK g_aura_lock = SRWLOCK_INIT; static aura_set g_aura_set[AU_SETS]; static u32 g_aura_put;
static struct { volatile LONG state; /* as g_hell.state: 0 nothing, 1 being made, 2 there, 3 cannot be */ ID3D12PipelineState* pso[AUD_PSOS]; ID3D12Resource *cb, *atlas[2]; ID3D12DescriptorHeap* rtv; u8* cb_map; u32 at, turned; volatile u32 seen, asked; } g_aura;
static const hell_way g_aura_way[AUD_PSOS] = { { "vs", "ps_mask", HK_SOFT }, { "vs", "ps_smear_x", HK_SOFT }, { "vs", "ps_smear_y", HK_SOFT }, { "vs", "ps_body", HK_LAY }, { "vs", "ps_empty", HK_NEW }, { "vs", "ps_smoke", HK_SMALL }, { "vs_ghost", "ps_ghost", HK_SMALL }, { "vs", "ps_soft", HK_SOFT }, { "vs", "ps_over", HK_OVER }, { "vs_wisp", "ps_wisp", HK_ADD }, { "vs", "ps_cover", HK_COVER } };
static const char* const g_aura_entry[] = { "vs", "vs_ghost", "vs_wisp", "ps_mask", "ps_smear_x", "ps_smear_y", "ps_body", "ps_empty", "ps_smoke", "ps_ghost", "ps_soft", "ps_over", "ps_wisp", "ps_cover" };
static int ld_aura_shaders(void) { return (int)(sizeof g_aura_entry / sizeof *g_aura_entry); }      /* how many ld_aura_shader knows */
static HRESULT ld_aura_shader(int i, ID3DBlob** out, ID3DBlob** err)
{
    if (i < 0 || i >= ld_aura_shaders()) return S_FALSE;
    return ld_compile(g_aura_hlsl, sizeof g_aura_hlsl - 1u, "aura", NULL, NULL, g_aura_entry[i], g_aura_entry[i][0] == 'v' ? "vs_5_0" : "ps_5_0", 0, 0, out, err);
}
static int aura_there(void) { return g_aura.state == 2; }
static int aura_pso_of(const ID3D12PipelineState* p) { for (int i = 0; i < AUD_PSOS; i++) if (p && g_aura.pso[i] == p) return i; return -1; }      /* which of its pipelines this is, for the log */
static DWORD WINAPI aura_make(void* none_)      /* behind the maker of the horsemen, whose noise, root signature and small picture it uses */
{
    (void)none_; const ULONGLONG t0 = GetTickCount64(); while (g_hell.state < 2) Sleep(20); int ok = 0; D3D12_RANGE none = {0};
    if (g_hell.state == 2 && hell_pipelines(g_aura.pso, g_aura_way, AUD_PSOS, "aura", g_aura_hlsl, sizeof g_aura_hlsl - 1u)) {
        D3D12_DESCRIPTOR_HEAP_DESC hd = {0}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 2; ok = SUCCEEDED(g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_aura.rtv));
        for (int i = 0; ok && i < 2; i++) {
            D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = d.Height = AU_ATLAS; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
            ok = SUCCEEDED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, NULL, &IID_ID3D12Resource, (void**)&g_aura.atlas[i]));
            if (ok) { D3D12_CPU_DESCRIPTOR_HANDLE h; g_aura.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_aura.rtv, &h); h.ptr += (SIZE_T)i * g_hell.step; g.dev->lpVtbl->CreateRenderTargetView(g.dev, g_aura.atlas[i], NULL, h); }
        }
        if (ok) { g_aura.cb = storm_buffer((UINT64)AU_FRAMES * AU_FRAME, D3D12_HEAP_TYPE_UPLOAD); ok = g_aura.cb && SUCCEEDED(g_aura.cb->lpVtbl->Map(g_aura.cb, 0, &none, (void**)&g_aura.cb_map)); }
    }
    fprintf(stderr, ok ? "[aura] made in %llu ms\n" : "[aura] the card's driver refuses something: nobody's aura is seen (%llu ms)\n", (unsigned long long)(GetTickCount64() - t0)); InterlockedExchange(&g_aura.state, ok ? 2 : 3); return 0;
}
void rsx_live_draw_aura_prepare(void)
{
    if (!g.ready || !rsx_live_draw_tm_gpufx() || g_aura.state) return; hell_prepare(); if (!g_hell.state || InterlockedCompareExchange(&g_aura.state, 1, 0) != 0) return;
    const HANDLE t = CreateThread(NULL, 0, aura_make, NULL, 0, NULL); if (t) { SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(t); } else InterlockedExchange(&g_aura.state, 3);
}
static int aura_good(const rsx_aura* a)
{
    if (!hell_good(a->at, 21) || !hell_good(a->up, 3) || !hell_good(a->flow, 3) || !hell_good(&a->there, 3) || a->n < 0 || a->n > 16 || a->ghosts < 0 || a->ghosts > RSX_AURA_GHOSTS || a->there <= 0 || a->half[0] < .5f || a->half[1] < .5f || a->half[2] < .5f) return 0;
    for (int i = 0; i < a->n; i++) if (!hell_good(a->path[i], 3)) return 0; for (int i = 0; i < a->ghosts; i++) if (!hell_good(a->ghost[i].at, 10)) return 0; return 1;
}
int rsx_live_draw_aura(uint32_t frame, const rsx_aura* a, int n)
{
    AcquireSRWLockExclusive(&g_aura_lock); u32 q = 0; while (q < AU_SETS && !(g_aura_set[q].used && g_aura_set[q].frame == frame)) q++; if (q == AU_SETS) q = g_aura_put++ % AU_SETS; aura_set* const o = &g_aura_set[q]; o->frame = frame; o->used = 1; o->n = 0;
    for (int i = 0; i < n && o->n < RSX_AURAS; i++) if (aura_good(&a[i])) o->a[o->n++] = a[i];
    ReleaseSRWLockExclusive(&g_aura_lock); return g_aura.state == 2 && g_ld_frames - g_aura.seen < 30u && rsx_live_draw_tm_gpufx();
}
static void aura_look(const hell_run* o, hell_run* into, u32 room) { *into = *o; D3D12_GPU_DESCRIPTOR_HANDLE h; tmfx.srv->lpVtbl->GetGPUDescriptorHandleForHeapStart(tmfx.srv, &h); h.ptr += (UINT64)room * tmfx.srv_step; into->look = h; }
/* All of this frame into the scene (tmfx.t[scene], readable), whose depth is g.zdepths[zslot] (readable). cover: as ld_riders_draw */
static void ld_aura_draw(int scene, u32 zslot, const ld_tm_view* view, u32 nv, u32 q, int cover)
{
    g_aura.seen = g_ld_frames; const u32 want = rsx_upscale_frame(); static aura_set a_; u32 old = HELL_OLD; int is = 0; AcquireSRWLockShared(&g_aura_lock);
    for (u32 k = 0; k < AU_SETS; k++) if (g_aura_set[k].used && want - g_aura_set[k].frame < old) { old = want - g_aura_set[k].frame; is = 1 + (int)k; } if (is) { const aura_set* const s = &g_aura_set[is - 1]; a_.n = s->n; memcpy(a_.a, s->a, sizeof a_.a[0] * (size_t)s->n); } ReleaseSRWLockShared(&g_aura_lock);
    if (!is || a_.n <= 0) return; { static u64 when; hell_reload("LD_AURA_HLSL", &when, g_aura.pso, g_aura_way, AUD_PSOS, "aura"); }
    hell_run o, m0, m1; if (!hell_begin(&o, scene, zslot, want, 0)) { static u32 said; if (said < 3u) { said++; fprintf(stderr, "[aura] frame %u: the title has no list of views for its frame %u, nothing drawn\n", g_ld_frames, want); } return; } o.pso = g_aura.pso; o.tag = AURA_MARK; ld_own_drew(OWN_AURA);
    const u32 room = tmfx_srv_rooms(2 * HELL_SRVS); hell_srv(room, o.depth, g_aura.atlas[0], 0); hell_srv(room + HELL_SRVS, o.depth, g_aura.atlas[1], 0); aura_look(&o, &m0, room); aura_look(&o, &m1, room + HELL_SRVS);
    D3D12_CPU_DESCRIPTOR_HANDLE to[2], over = {0}; g_aura.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_aura.rtv, &to[0]); to[1].ptr = to[0].ptr + g_hell.step;
    if (g_aura.turned != g_ld_frames) { g_aura.turned = g_ld_frames; g_aura.at = (g_aura.at + 1u) % AU_FRAMES; } const D3D12_GPU_VIRTUAL_ADDRESS cb = g_aura.cb->lpVtbl->GetGPUVirtualAddress(g_aura.cb);
    const D3D12_RESOURCE_STATES see = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, draw = D3D12_RESOURCE_STATE_RENDER_TARGET; static LARGE_INTEGER c0; LARGE_INTEGER c1, hz; QueryPerformanceCounter(&c1); QueryPerformanceFrequency(&hz); if (!c0.QuadPart) c0 = c1; const float clock = (float)fmod((double)(c1.QuadPart - c0.QuadPart) / (double)hz.QuadPart, 600.0);
    int seen = 0;
    for (u32 v = 0; v < nv && v < 4u; v++) {
        storm_params base; memset(&base, 0, sizeof base); storm_view(&base, o.list, v, &view[v], o.w, o.h, q); base.pic[3] = (float)(g_ld_frames & 255u); float disp[4]; wv_disp(disp, ld_tm_be_float(g_tmpa.blk + 0x1D0u + v * 0x20u), o.tint);
        if (!v) { storm_dumps(scene, o.depth, &base); if (g_storm.back_at == (g_ld_frames ? g_ld_frames : 1u)) { const char* const dir = getenv("LD_STORM_DUMP"); char fn[MAX_PATH]; snprintf(fn, sizeof fn, "%s\\aura_%02u.bin", dir ? dir : ".", g_storm.n_dump); FILE* const f = fopen(fn, "wb"); if (f) { fwrite(&a_.n, 4, 1, f); fwrite(a_.a, sizeof a_.a[0], (size_t)a_.n, f); fclose(f); } } }
        int of[RSX_AURAS]; float d[RSX_AURAS]; for (int i = 0; i < a_.n; i++) { float e[3]; for (int k = 0; k < 3; k++) e[k] = a_.a[i].at[k] - base.eye[k]; const float l = au_len(e); int k = i; for (; k > 0 && d[k - 1] > l; k--) { d[k] = d[k - 1]; of[k] = of[k - 1]; } d[k] = l; of[k] = i; }      /* the near ones first */
        static aura_params p[AU_MOST]; aura_plan g_[AU_MOST]; int nx = 0; float far_ = 0, on[4] = {0}, area = 0; for (int i = 0; i < a_.n && nx < AU_MOST; i++) if (au_fill(&p[nx], &g_[nx], &base, disp, &a_.a[of[i]], (int)v, nx, nx, clock, 2)) { if (g_[nx].far_ > far_) far_ = g_[nx].far_; hell_join(on, g_[nx].smoke); nx++; }
        if (!nx) continue; seen += nx; area = on[2] > on[0] ? (on[2] - on[0]) * (on[3] - on[1]) : 0; float grain = 2; while (grain < 4 && area > 300000 * grain * grain) grain += .5f; const float shrunk = 1 / grain;
        const u32 at = g_aura.at * AU_FRAME + v * AU_MOST * AU_ROW; const D3D12_GPU_VIRTUAL_ADDRESS row = cb + at; o.all = m0.all = m1.all = row;
        for (int i = 0; i < nx; i++) { p[i].pic[2] = grain; p[i].dn[3] = far_; for (int k = 0; k < 4; k++) p[i].part[k] = k < 2 ? floorf(on[k] * shrunk) : ceilf(on[k] * shrunk); memcpy(g_aura.cb_map + at + (u32)i * AU_ROW, &p[i], sizeof p[i]); }
#define AU_OF(i) (o.thing = m0.thing = m1.thing = row + (UINT64)(u32)(i) * AU_ROW)
        const float all[4] = { 0, 0, (float)o.w, (float)o.h }, *const see_ = base.view;
        /* the outlines */
        for (int s = 0; s < 3; s++) {
            ID3D12Resource* const t = g_aura.atlas[s & 1]; tmfx_state(t, see, draw); hell_to(1, &to[s & 1], NULL);
            for (int i = 0; i < nx; i++) if (g_[i].tiled) { const float r[4] = { p[i].tile[0], p[i].tile[1], p[i].tile[0] + AU_TILE, p[i].tile[1] + AU_TILE }; storm_port(r, 1); storm_rect(r, 1); AU_OF(i); hell_draw(s == 1 ? &m0 : s == 2 ? &m1 : &o, AUD_MASK + s, 3, 1); }
            tmfx_state(t, draw, see);
        }
        /* on the scene */
        tmfx_state(o.pic, see, draw); hell_to(1, &o.to, NULL); storm_port(all, 1); for (int i = nx; i-- > 0;) if (g_[i].body[2] > g_[i].body[0]) { storm_rect(g_[i].body, 1); AU_OF(i); hell_draw(&m0, AUD_BODY, 3, 1); }
        if (on[2] > on[0]) {
            tmfx_state(g_hell.t[0], see, draw); tmfx_state(g_hell.t[1], see, draw); hell_to(2, o.rt, NULL); storm_port(all, shrunk); storm_rect(on, shrunk); AU_OF(0); hell_draw(&o, AUD_EMPTY, 3, 1);
            for (int i = nx; i-- > 0;) { AU_OF(i); if (p[i].lo[3] > 0 && g_[i].smoke[2] > g_[i].smoke[0]) { storm_port(all, shrunk); storm_rect(g_[i].smoke, shrunk); hell_draw(&o, AUD_SMOKE, 3, 1); } if (g_[i].ghosts > 0) { storm_port(see_, shrunk); storm_rect(on, shrunk); hell_draw(&o, AUD_GHOST, 6, (u32)g_[i].ghosts); } }
            tmfx_state(g_hell.t[0], draw, see); tmfx_state(g_hell.t[1], draw, see); tmfx_state(g_hell.t[2], see, draw); hell_to(1, &o.rt[2], NULL); storm_port(all, shrunk); storm_rect(on, shrunk); AU_OF(0); hell_draw(&o, AUD_SOFT, 3, 1); tmfx_state(g_hell.t[2], draw, see);
            hell_to(1, &o.to, NULL); o.look = o.soft; storm_port(all, 1); storm_rect(on, 1); hell_draw(&o, AUD_OVER, 3, 1);
        }
        storm_port(see_, 1); storm_rect(see_, 1); for (int i = nx; i-- > 0;) if (g_[i].wisps) { AU_OF(i); hell_draw(&o, AUD_WISP, 6, (u32)g_[i].wisps); }
        tmfx_state(o.pic, draw, see);
        if (cover && on[2] > on[0] && ups_cover(g.list, &over)) { hell_to(1, &over, NULL); storm_port(all, 1); storm_rect(on, 1); AU_OF(0); hell_draw(&o, AUD_COVER, 3, 1); ups_cover_done(g.list); }
        o.look = o.first;
#undef AU_OF
    }
    { static double sum[3]; static float card[240]; static u32 n_card; char s[64]; snprintf(s, sizeof s, "; %d auras, %d seen now", a_.n, seen);
      if (g_gp.on > 0) { static double last; double all = 0; for (u32 k = 0; k < g_gp.n_sum; k++) if (g_gp.sum[k].tag >= AURA_MARK && g_gp.sum[k].tag < AURA_MARK + AUD_PSOS) all += g_gp.sum[k].ms; const double one = all >= last ? all - last : all; last = all; if (one > 0 && one < 50) card[n_card++ % 240u] = (float)one; ld_gp_mark(AURA_MARK + 15u); }
      hell_cost("aura", &o, card, &n_card, sum, s); }
}
#endif
