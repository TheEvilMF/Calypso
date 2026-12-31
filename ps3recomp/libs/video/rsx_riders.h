// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_riders.h: Minion's first special, the four horsemen he shoots: horses of bones with their riders, their fire, the muzzle, their end, the burning prints of their hoofs; and what both of
 * his specials share on the card (the second one: rsx_mark.h). Included once, by rsx_live_draw.c, behind rsx_skull.h; the camera, the light and the small helpers are those of rsx_storm.h.
 *
 * The title's hooks say for each of its frames where they are and how old (rsx_live_draw_riders). The finishing chain draws them into the light of the scene, behind motion blur and the title's
 * particles, before glow and tone curve, for every player's view: their light on what is round them and the prints on the ground; horse and rider, real bodies in the title's own depth (rsx_riders_mesh.h,
 * made by tools/riders/horse.py; their bones: rsx_riders_params.h); fire, dust and smoke into a small picture that is smoothed; sparks. The shaders: rsx_riders.hlsl. The bench: tools/riders.
 *
 *   LD_RIDERS=0             none of this is made; rsx_live_draw_riders says so, and the title's hooks use particles
 *   LD_RIDERS_HLSL=<file>   for tests: the shaders out of this file, again whenever it has changed
 *   LD_RIDERS_TEST=<file>   for tests: the whole attack before the camera, from words (rsx_hell_test.h)
 */
#ifndef RSX_RIDERS_H
#define RSX_RIDERS_H
#include "rsx_riders_params.h"
#include "rsx_riders_hlsl.h"
#include "rsx_mark_params.h"
#include "rsx_mark_hlsl.h"

enum { RDD_LIGHT, RDD_PRINT, RDD_HORSE, RDD_EMPTY, RDD_PUFF, RDD_FLAMES, RDD_MUZZLE, RDD_HIT, RDD_SOFT, RDD_OVER, RDD_SPARK, RDD_COVER, RDD_COVER_HORSE, RDD_PIECE, RDD_COVER_PIECE, RDD_PSOS };
enum { MKD_GROUND, MKD_STONE, MKD_EMPTY, MKD_RISE, MKD_PILLAR, MKD_PUFF, MKD_SOFT, MKD_OVER, MKD_SPARK, MKD_TRAIL, MKD_COVER, MKD_COVER_STONE, MKD_PSOS };
enum { HELL_SETS = 8, HELL_FRAMES = 8, HELL_ROW = (sizeof(riders_params) + 255) & ~255, HELL_ALL = (sizeof(riders_all) + 255) & ~255, HELL_MARK = (sizeof(mark_params) + 255) & ~255, HELL_FRAME = 4 * (RD_THINGS * HELL_ROW + HELL_ALL + RSX_MARKS * HELL_MARK), HELL_SRVS = 5, HELL_OLD = 12 };
#define RIDERS_MARK 0xE0000080u          /* their passes in LD_GPU_PASSES: from here on, 16 for each of the two */
#define MARKS_MARK 0xE0000090u
#define HELL_TEXT (D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE)
typedef char hell_same[offsetof(riders_params, at) == offsetof(storm_params, foot) && offsetof(mark_params, at) == offsetof(storm_params, foot) && RD_BONES * 3 == 120 ? 1 : -1];      /* storm_view fills what stands before it */

typedef struct { u32 frame, used; int n, m, k, np; rsx_rider r[RSX_RIDERS]; float v[RSX_RIDERS][3]; rsx_muzzle z[RSX_MUZZLES]; rsx_hit h[RSX_HITS]; rd_print p[RD_PRINTS]; float now; } riders_set;
typedef struct { u32 frame, used; int n; rsx_mark m[RSX_MARKS]; } marks_set;
typedef struct { u32 frame, used; int n; rsx_followed f[4]; } followed_set;
static SRWLOCK g_hell_lock = SRWLOCK_INIT;
static riders_set g_riders_set[HELL_SETS]; static marks_set g_marks_set[HELL_SETS]; static followed_set g_followed_set[HELL_SETS]; static u32 g_riders_put, g_marks_put, g_followed_put;
static struct { rider_past r[2 * RSX_RIDERS]; u32 last[2 * RSX_RIDERS], call; rd_print p[RD_PRINTS]; u32 np; float now; LONGLONG at; } g_riders_past;      /* what is remembered between the title's frames */
static struct {
    volatile LONG state;                 /* 0 nobody has asked, 1 being made, 2 there, 3 there will be none */
    ID3D12RootSignature* rs; ID3D12PipelineState *riders[RDD_PSOS], *marks[MKD_PSOS];
    ID3D12Resource *noise, *skull, *points, *corners, *from, *cb; u8* cb_map; u32 at, filled; UINT64 points_at, corners_at; D3D12_PLACED_SUBRESOURCE_FOOTPRINT noise_fp[5], skull_fp;
    ID3D12Resource* t[3]; u32 w, h;      /* the small picture: light and cover; how far away what is behind and before it is; the first smoothed */
    ID3D12DescriptorHeap* rtv; UINT step; volatile u32 seen; u32 turned;
} g_hell;
enum { HK_LAY, HK_BOX, HK_BODY, HK_NEW, HK_SMALL, HK_SOFT, HK_OVER, HK_ADD, HK_COVER };      /* how a pass is laid on what is there */
typedef struct { const char *vs, *ps; int kind; } hell_way;
static const hell_way g_riders_way[RDD_PSOS] = { { "vs", "ps_light", HK_LAY }, { "vs_print", "ps_print", HK_BOX }, { "vs_horse", "ps_horse", HK_BODY }, { "vs", "ps_empty", HK_NEW }, { "vs_puff", "ps_puff", HK_SMALL }, { "vs", "ps_flames", HK_SMALL }, { "vs", "ps_muzzle", HK_SMALL }, { "vs", "ps_hit", HK_SMALL },
    { "vs", "ps_soft", HK_SOFT }, { "vs", "ps_over", HK_OVER }, { "vs_spark", "ps_spark", HK_ADD }, { "vs", "ps_cover", HK_COVER }, { "vs_horse", "ps_cover_horse", HK_COVER }, { "vs_piece", "ps_piece", HK_BODY }, { "vs_piece", "ps_cover_piece", HK_COVER } };
static const hell_way g_marks_way[MKD_PSOS] = { { "vs", "ps_ground", HK_LAY }, { "vs_stone", "ps_stone", HK_BODY }, { "vs", "ps_empty", HK_NEW }, { "vs", "ps_rise", HK_SMALL }, { "vs", "ps_pillar", HK_SMALL }, { "vs_puff", "ps_puff", HK_SMALL }, { "vs", "ps_soft", HK_SOFT }, { "vs", "ps_over", HK_OVER },
    { "vs_spark", "ps_spark", HK_ADD }, { "vs_trail", "ps_trail", HK_ADD }, { "vs", "ps_cover", HK_COVER }, { "vs_stone", "ps_cover_stone", HK_COVER } };
static const char* const g_riders_entry[] = { "vs", "vs_print", "vs_horse", "vs_puff", "vs_spark", "ps_light", "ps_print", "ps_horse", "ps_empty", "ps_puff", "ps_flames", "ps_muzzle", "ps_hit", "ps_soft", "ps_over", "ps_spark", "ps_cover", "ps_cover_horse", "vs_piece", "ps_piece", "ps_cover_piece" };
static const char* const g_marks_entry[] = { "vs", "vs_stone", "vs_puff", "vs_spark", "vs_trail", "ps_ground", "ps_stone", "ps_empty", "ps_rise", "ps_pillar", "ps_puff", "ps_soft", "ps_over", "ps_spark", "ps_trail", "ps_cover", "ps_cover_stone" };
static int hell_off(const char* env) { const char* const e = getenv(env); return e && *e == '0'; }
static HRESULT ld_hell_shader(int i, ID3DBlob** out, ID3DBlob** err)      /* for ld_own_shader; S_FALSE = no more */
{
    typedef char riders_count[sizeof g_riders_entry / sizeof *g_riders_entry + sizeof g_marks_entry / sizeof *g_marks_entry == LD_HELL_SHADERS ? 1 : -1]; const int a = (int)(sizeof g_riders_entry / sizeof *g_riders_entry); if (i >= LD_HELL_SHADERS) return S_FALSE;
    const char* const e = i < a ? g_riders_entry[i] : g_marks_entry[i - a]; const char* const t = e[0] == 'v' ? "vs_5_0" : "ps_5_0"; return i < a ? ld_compile(g_riders_hlsl, sizeof g_riders_hlsl - 1u, "riders", NULL, NULL, e, t, 0, 0, out, err) : ld_compile(g_mark_hlsl, sizeof g_mark_hlsl - 1u, "mark", NULL, NULL, e, t, 0, 0, out, err);
}
static int hell_pipelines(ID3D12PipelineState** out, const hell_way* way, int count, const char* name, const char* text, size_t n)
{
    for (int i = 0; i < count; i++) {
        ID3DBlob *vs = NULL, *ps = NULL, *err = NULL; HRESULT hr = ld_compile(text, n, name, NULL, NULL, way[i].vs, "vs_5_0", 0, 0, &vs, &err); if (SUCCEEDED(hr)) hr = ld_compile(text, n, name, NULL, NULL, way[i].ps, "ps_5_0", 0, 0, &ps, &err);
        if (SUCCEEDED(hr)) {
            const int k = way[i].kind, small_ = k == HK_NEW || k == HK_SMALL; D3D12_GRAPHICS_PIPELINE_STATE_DESC p = {0}; D3D12_RENDER_TARGET_BLEND_DESC* const b = &p.BlendState.RenderTarget[0];
            p.pRootSignature = g_hell.rs; p.VS.pShaderBytecode = vs->lpVtbl->GetBufferPointer(vs); p.VS.BytecodeLength = vs->lpVtbl->GetBufferSize(vs); p.PS.pShaderBytecode = ps->lpVtbl->GetBufferPointer(ps); p.PS.BytecodeLength = ps->lpVtbl->GetBufferSize(ps);
            b->RenderTargetWriteMask = small_ || k == HK_COVER || k == HK_SOFT ? D3D12_COLOR_WRITE_ENABLE_ALL : 7; if (small_) { p.BlendState.IndependentBlendEnable = TRUE; p.BlendState.RenderTarget[1].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; }
            if (k != HK_BODY && k != HK_NEW && k != HK_SOFT) {      /* light is a factor for the scene and something added; fire and dust lie over what is behind them; what is thin is added; the cover keeps the largest */
                const int lay = k == HK_SMALL || k == HK_OVER; b->BlendEnable = TRUE; b->SrcBlend = b->SrcBlendAlpha = D3D12_BLEND_ONE; b->DestBlend = lay ? D3D12_BLEND_INV_SRC_ALPHA : k == HK_LAY || k == HK_BOX ? D3D12_BLEND_SRC1_COLOR : D3D12_BLEND_ONE; b->DestBlendAlpha = lay ? D3D12_BLEND_INV_SRC_ALPHA : D3D12_BLEND_ONE; b->BlendOp = b->BlendOpAlpha = k == HK_COVER ? D3D12_BLEND_OP_MAX : D3D12_BLEND_OP_ADD; }
            p.SampleMask = ~0u; p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; p.RasterizerState.CullMode = k == HK_BOX ? D3D12_CULL_MODE_FRONT : D3D12_CULL_MODE_NONE; p.RasterizerState.DepthClipEnable = k != HK_BOX;
            if (k == HK_BODY) { p.DepthStencilState.DepthEnable = TRUE; p.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL; p.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL; p.DSVFormat = DXGI_FORMAT_D32_FLOAT_S8X24_UINT; }
            p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; p.NumRenderTargets = small_ ? 2 : 1; p.RTVFormats[0] = k == HK_COVER ? DXGI_FORMAT_R8_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT; if (small_) p.RTVFormats[1] = DXGI_FORMAT_R16G16_FLOAT; p.SampleDesc.Count = 1;
            hr = g.dev->lpVtbl->CreateGraphicsPipelineState(g.dev, &p, &IID_ID3D12PipelineState, (void**)&out[i]);
        }
        if (FAILED(hr)) fprintf(stderr, "[%s] %s, %s: hr=0x%08lX %s\n", name, way[i].vs, way[i].ps, (unsigned long)hr, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "");
        if (vs) vs->lpVtbl->Release(vs); if (ps) ps->lpVtbl->Release(ps); if (err) err->lpVtbl->Release(err);
        if (FAILED(hr)) { for (int k = 0; k < i; k++) TMFX_DROP(out[k]); return 0; }
    }
    return 1;
}
static int hell_targets(u32 w, u32 h)      /* at least this size */
{
    if (g_hell.t[0] && g_hell.w >= w && g_hell.h >= h) return 1; if (w < g_hell.w) w = g_hell.w; if (h < g_hell.h) h = g_hell.h; ID3D12Resource* t[3] = {0}; D3D12_CPU_DESCRIPTOR_HANDLE rh; g_hell.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_hell.rtv, &rh);
    for (int i = 0; i < 3; i++) {
        D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = i == 1 ? DXGI_FORMAT_R16G16_FLOAT : DXGI_FORMAT_R16G16B16A16_FLOAT; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        if (FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, NULL, &IID_ID3D12Resource, (void**)&t[i]))) { for (int k = 0; k < i; k++) TMFX_DROP(t[k]); return 0; }
    }
    if (g_hell.t[0]) { ld_replay_drain(); for (int i = 0; i < 3; i++) retire_texture(g_hell.t[i]); }
    g_hell.w = w; g_hell.h = h; for (int i = 0; i < 3; i++, rh.ptr += g_hell.step) { g_hell.t[i] = t[i]; g.dev->lpVtbl->CreateRenderTargetView(g.dev, t[i], NULL, rh); } return 1;
}
static ID3D12Resource* hell_map(DXGI_FORMAT fmt, u32 w, u32 h, u32 d, u32 mips, UINT64* at, D3D12_PLACED_SUBRESOURCE_FOOTPRINT* fp)
{
    ID3D12Resource* o = NULL; D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC r = {0}; r.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE3D; r.Width = w; r.Height = h; r.DepthOrArraySize = (UINT16)d; r.MipLevels = (UINT16)mips; r.Format = fmt; r.SampleDesc.Count = 1;
    if (FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void**)&o))) return NULL; UINT64 bytes = 0; g.dev->lpVtbl->GetCopyableFootprints(g.dev, &r, 0, mips, *at, fp, NULL, NULL, &bytes); *at = (*at + bytes + 511u) & ~(UINT64)511u; return o;
}
static DWORD WINAPI hell_make(void* none_)
{
    (void)none_; int ok = 0; const ULONGLONG t0 = GetTickCount64(); u8 *a = NULL, *s8 = NULL, *m = NULL; ID3DBlob *sig = NULL, *err = NULL;
    {
        D3D12_DESCRIPTOR_RANGE r = {0}; r.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r.NumDescriptors = HELL_SRVS; D3D12_ROOT_PARAMETER rp[3] = {0}; rp[0].ParameterType = rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; rp[1].Descriptor.ShaderRegister = 1; rp[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[2].DescriptorTable.NumDescriptorRanges = 1; rp[2].DescriptorTable.pDescriptorRanges = &r;
        D3D12_STATIC_SAMPLER_DESC sm[2] = {0}; for (int i = 0; i < 2; i++) { sm[i].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; sm[i].AddressU = sm[i].AddressV = sm[i].AddressW = i ? D3D12_TEXTURE_ADDRESS_MODE_CLAMP : D3D12_TEXTURE_ADDRESS_MODE_WRAP; sm[i].MaxLOD = D3D12_FLOAT32_MAX; sm[i].ShaderRegister = (UINT)i; sm[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL; }
        D3D12_ROOT_SIGNATURE_DESC rd = {0}; rd.NumParameters = 3; rd.pParameters = rp; rd.NumStaticSamplers = 2; rd.pStaticSamplers = sm;
        if (FAILED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err)) || FAILED(g.dev->lpVtbl->CreateRootSignature(g.dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&g_hell.rs))) goto end;
        D3D12_DESCRIPTOR_HEAP_DESC hd = {0}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 3; if (FAILED(g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_hell.rtv))) goto end; g_hell.step = g.dev->lpVtbl->GetDescriptorHandleIncrementSize(g.dev, D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    }
    if (!hell_pipelines(g_hell.riders, g_riders_way, RDD_PSOS, "riders", g_riders_hlsl, sizeof g_riders_hlsl - 1u) || !hell_pipelines(g_hell.marks, g_marks_way, MKD_PSOS, "mark", g_mark_hlsl, sizeof g_mark_hlsl - 1u) || !hell_targets((LD_PXA(1280u, ld_scale_out()) + 1u) / 2u, (LD_PX(704u, ld_scale_out()) + 1u) / 2u)) goto end;
    {
        UINT64 at = 0; D3D12_RANGE none = {0}; g_hell.noise = hell_map(DXGI_FORMAT_R8G8B8A8_UNORM, STORM_NOISE, STORM_NOISE, STORM_NOISE, 5, &at, g_hell.noise_fp); g_hell.skull = hell_map(DXGI_FORMAT_R8_UNORM, MK_SKULL_X, MK_SKULL_Y, MK_SKULL_Z, 1, &at, &g_hell.skull_fp);
        g_hell.points_at = at; at = (at + sizeof g_riders_points + 511u) & ~(UINT64)511u; g_hell.corners_at = at; at += (sizeof g_riders_corners + 3u) & ~(size_t)3u; g_hell.points = storm_buffer(sizeof g_riders_points, D3D12_HEAP_TYPE_DEFAULT); g_hell.corners = storm_buffer((sizeof g_riders_corners + 3u) & ~(size_t)3u, D3D12_HEAP_TYPE_DEFAULT); g_hell.from = storm_buffer(at, D3D12_HEAP_TYPE_UPLOAD); g_hell.cb = storm_buffer((UINT64)HELL_FRAMES * HELL_FRAME, D3D12_HEAP_TYPE_UPLOAD);
        a = (u8*)malloc(STORM_NOISE * STORM_NOISE * STORM_NOISE * 4u); s8 = (u8*)malloc(MK_SKULL_X * MK_SKULL_Y * MK_SKULL_Z); if (!a || !s8 || !g_hell.noise || !g_hell.skull || !g_hell.points || !g_hell.corners || !g_hell.from || !g_hell.cb || !storm_noise(a, STORM_NOISE) || FAILED(g_hell.cb->lpVtbl->Map(g_hell.cb, 0, &none, (void**)&g_hell.cb_map)) || FAILED(g_hell.from->lpVtbl->Map(g_hell.from, 0, &none, (void**)&m))) goto end;
        for (u32 l = 0, s = STORM_NOISE; l < 5u; l++, s /= 2u) {      /* as storm_make: the noise and its smaller levels */
            const D3D12_PLACED_SUBRESOURCE_FOOTPRINT* const fp = &g_hell.noise_fp[l]; for (u32 z = 0; z < s; z++) for (u32 y = 0; y < s; y++) memcpy(m + fp->Offset + (size_t)fp->Footprint.RowPitch * (y + s * z), a + (y + s * z) * s * 4u, s * 4u);
            for (u32 z = 0; z < s / 2u; z++) for (u32 y = 0; y < s / 2u; y++) for (u32 x = 0; x < s / 2u; x++) for (u32 c = 0; c < 4u; c++) { u32 q = 4; for (u32 j = 0; j < 8u; j++) q += a[((2u * x + (j & 1u)) + s * ((2u * y + (j >> 1 & 1u)) + s * (2u * z + (j >> 2)))) * 4u + c]; a[(x + s / 2u * (y + s / 2u * z)) * 4u + c] = (u8)(q / 8u); }
        }
        mark_skull(s8); for (u32 z = 0; z < MK_SKULL_Z; z++) for (u32 y = 0; y < MK_SKULL_Y; y++) memcpy(m + g_hell.skull_fp.Offset + (size_t)g_hell.skull_fp.Footprint.RowPitch * (y + MK_SKULL_Y * z), s8 + (y + MK_SKULL_Y * z) * MK_SKULL_X, MK_SKULL_X);
        memcpy(m + g_hell.points_at, g_riders_points, sizeof g_riders_points); memcpy(m + g_hell.corners_at, g_riders_corners, sizeof g_riders_corners); g_hell.from->lpVtbl->Unmap(g_hell.from, 0, NULL); ok = 1;
    }
end:
    free(a); free(s8); if (sig) sig->lpVtbl->Release(sig); if (err) err->lpVtbl->Release(err); fprintf(stderr, ok ? "[riders] the horsemen and the mark made in %llu ms\n" : "[riders] the card's driver refuses something: particles instead (%llu ms)\n", (unsigned long long)(GetTickCount64() - t0)); InterlockedExchange(&g_hell.state, ok ? 2 : 3); return 0;
}
static void hell_prepare(void)
{
    const int off = hell_off("LD_RIDERS") && hell_off("LD_MARK"); if (!g.ready || !rsx_live_draw_tm_gpufx() || InterlockedCompareExchange(&g_hell.state, off ? 3 : 1, 0) != 0 || off) return;
    const HANDLE t = CreateThread(NULL, 0, hell_make, NULL, 0, NULL); if (t) { SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(t); } else InterlockedExchange(&g_hell.state, 3);
}
static int hell_answer(const char* off) { return g_hell.state == 2 && !hell_off(off) && g_ld_frames - g_hell.seen < 30u && rsx_live_draw_tm_gpufx(); }
void rsx_live_draw_riders_prepare(void) { hell_prepare(); }
void rsx_live_draw_marks_prepare(void) { hell_prepare(); }

static float hell_test_car(float said);      /* rsx_hell_test.h */
/* ---- the title's word, frame by frame ---- */
static int hell_good(const float* v, int n) { for (int i = 0; i < n; i++) if (!(v[i] > -1e6f && v[i] < 1e6f)) return 0; return 1; }
static void riders_print(const float at[3], const float up[3], const float way[3], float age, float size, int which, u32 seed) { rd_print* const p = &g_riders_past.p[g_riders_past.np++ % RD_PRINTS]; memcpy(p->at, at, 12); memcpy(p->up, up, 12); memcpy(p->way, way, 12); p->born = g_riders_past.now - age; p->size = size; p->which = which & 3; p->seed = seed; }
void rsx_live_draw_followed(uint32_t frame, const rsx_followed* f, int n)
{
    AcquireSRWLockExclusive(&g_hell_lock); u32 q = 0; while (q < HELL_SETS && !(g_followed_set[q].used && g_followed_set[q].frame == frame)) q++; if (q == HELL_SETS) q = g_followed_put++ % HELL_SETS; followed_set* const o = &g_followed_set[q]; o->frame = frame; o->used = 1; o->n = 0;
    for (int i = 0; i < n && o->n < 4; i++) if (hell_good(f[i].eye, 6)) o->f[o->n++] = f[i]; ReleaseSRWLockExclusive(&g_hell_lock);
}
/* How far along the ground the car stands that the view with this eye follows; 0: nobody has said so. */
static float hell_car(u32 want, const float eye[3])
{
    u32 old = HELL_OLD; float o = 0, best = 40 * 40; AcquireSRWLockShared(&g_hell_lock); const followed_set* s = NULL; for (u32 k = 0; k < HELL_SETS; k++) if (g_followed_set[k].used && want - g_followed_set[k].frame < old) { old = want - g_followed_set[k].frame; s = &g_followed_set[k]; }
    for (int i = 0; s && i < s->n; i++) { const rsx_followed* const f = &s->f[i]; float e = 0; for (int k = 0; k < 3; k++) e += (f->eye[k] - eye[k]) * (f->eye[k] - eye[k]); if (e < best) { best = e; o = sqrtf((f->car[0] - f->eye[0]) * (f->car[0] - f->eye[0]) + (f->car[1] - f->eye[1]) * (f->car[1] - f->eye[1])); } } ReleaseSRWLockShared(&g_hell_lock); o = hell_test_car(o); return o > 5 && o < 90 ? o : 0;
}
/* How fast each one is, and where his hoofs have come down since the last word. Under the lock. */
static void riders_follow(riders_set* o, const rsx_hoof* f, int nf)
{
    LARGE_INTEGER c, hz; QueryPerformanceCounter(&c); QueryPerformanceFrequency(&hz); float dt = g_riders_past.at ? (float)((double)(c.QuadPart - g_riders_past.at) / (double)hz.QuadPart) : 0; g_riders_past.at = c.QuadPart; int still = o->n > 0; float most = 0; g_riders_past.call++;
    int slot[RSX_RIDERS]; for (int i = 0; i < o->n; i++) { int q = 0, old = 0; for (; q < 2 * RSX_RIDERS; q++) { if (g_riders_past.r[q].used && g_riders_past.r[q].seed == o->r[i].seed) break; if (g_riders_past.last[q] < g_riders_past.last[old]) old = q; } if (q == 2 * RSX_RIDERS) { q = old; g_riders_past.r[q].used = 0; } g_riders_past.last[q] = g_riders_past.call; slot[i] = q; const rider_past* const w = &g_riders_past.r[q]; const float d = w->used ? o->r[i].age - w->age : 1; if (d > 1e-5f || d < -1e-5f) still = 0; if (w->used && d > most) most = d; }
    g_riders_past.now += still ? 0 : most > 0 && most < .25f ? most : dt > .1f ? .1f : dt;      /* while the title stands still the prints do too */
    for (int i = 0; i < o->n; i++) {
        const rsx_rider* const r = &o->r[i]; rider_past* const w = &g_riders_past.r[slot[i]]; const float seed = rd_num(r->seed), S = r->size > 0 ? r->size : RD_SIZE(r->which & 3); float way[3], up[3]; memcpy(way, r->way, 12); rd_unit(way); memcpy(up, r->up, 12); rd_unit(up);
        if (!w->used || r->age < w->age || r->age - w->age > .5f) { memset(w, 0, sizeof *w); w->used = 1; w->seed = r->seed; for (int k = 0; k < 3; k++) w->v[k] = way[k] * 230; w->ran = rd_ran(r, seed); }
        else if (r->age - w->age > 1e-4f) {
            const float d = r->age - w->age, ran = rd_ran(r, seed), a = rd_lim(d * 20, .2f, 1); float right[3]; rd_cross(way, up, right); for (int k = 0; k < 3; k++) w->v[k] += (rd_lim((r->at[k] - w->at[k]) / d, -400, 400) - w->v[k]) * a;
            if (nf <= 0 && r->gone <= .3f && ran - w->ran < 4) for (int k = 0; k < 4; k++) for (float b = ceilf(w->ran - k_rd_beat[k]); b <= ran - k_rd_beat[k]; b += 1) {
                const float u = rd_lim((b + k_rd_beat[k] - w->ran) / rd_lim(ran - w->ran, 1e-4f, 9), 0, 1), side = ((k & 1) ? -.45f : .45f) * S * ((r->seed & 1) ? -1 : 1), ah = (k < 2 ? 2.6f : -.2f) * S; float at[3]; for (int j = 0; j < 3; j++) at[j] = w->at[j] + (r->at[j] - w->at[j]) * u + way[j] * ah + right[j] * side; riders_print(at, up, way, d * (1 - u), 1.30f * S, r->which, r->seed); }
            w->ran = ran;
        }
        memcpy(w->at, r->at, 12); w->age = r->age; memcpy(o->v[i], w->v, 12);
    }
    if (nf > 0) { o->np = 0; for (int i = 0; i < nf && o->np < RD_PRINTS; i++) if (f[i].age >= 0 && f[i].age < 3 && hell_good(f[i].at, 3)) { rd_print* const p = &o->p[o->np++]; memcpy(p->at, f[i].at, 12); memcpy(p->up, f[i].up, 12); memcpy(p->way, f[i].way, 12); p->born = g_riders_past.now - f[i].age; p->size = (f[i].which & 3) == 3 ? 2.9f : 1.95f; p->which = f[i].which & 3; p->seed = (u32)i; } }
    else { o->np = 0; for (u32 i = 0; i < RD_PRINTS && i < g_riders_past.np; i++) if (g_riders_past.now - g_riders_past.p[i].born < 3) o->p[o->np++] = g_riders_past.p[i]; }
    o->now = g_riders_past.now;
}
int rsx_live_draw_riders(uint32_t frame, const rsx_rider* r, int n, const rsx_muzzle* z, int m, const rsx_hit* h, int k, const rsx_hoof* f, int nf)
{
    AcquireSRWLockExclusive(&g_hell_lock); u32 q = 0; while (q < HELL_SETS && !(g_riders_set[q].used && g_riders_set[q].frame == frame)) q++; if (q == HELL_SETS) q = g_riders_put++ % HELL_SETS; riders_set* const o = &g_riders_set[q]; o->frame = frame; o->used = 1; o->n = o->m = o->k = 0;
    for (int i = 0; i < n && o->n < RSX_RIDERS; i++) if (r[i].age >= 0 && r[i].gone < 1 && hell_good(r[i].at, 13)) o->r[o->n++] = r[i];
    for (int i = 0; i < m && o->m < RSX_MUZZLES; i++) if (z[i].age >= 0 && z[i].age < 1.1f && hell_good(z[i].at, 8)) o->z[o->m++] = z[i];
    for (int i = 0; i < k && o->k < RSX_HITS; i++) if (h[i].age >= 0 && h[i].age < 4.5f && hell_good(h[i].at, 8)) o->h[o->k++] = h[i];
    riders_follow(o, f, nf); ReleaseSRWLockExclusive(&g_hell_lock); return hell_answer("LD_RIDERS");
}

/* ---- a frame ---- */
/* The part of a view (pixels of the scene) that a box of the world covers, added to o: its middle m, its axes, from lo to hi along them. A box that reaches behind the camera: all of the view. */
static void hell_box(const storm_params* p, const float m[3], const float ax[3], const float ay[3], const float az[3], const float lo_[3], const float hi_[3], float o[4])
{
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }, r[4]; int behind = 0;
    for (int i = 0; i < 8; i++) {
        const float a = i & 1 ? hi_[0] : lo_[0], b = i & 2 ? hi_[1] : lo_[1], c_ = i & 4 ? hi_[2] : lo_[2]; float v[3], c[4]; for (int k = 0; k < 3; k++) v[k] = m[k] + ax[k] * a + ay[k] * b + az[k] * c_; for (int k = 0; k < 4; k++) c[k] = v[0] * p->vp[k] + v[1] * p->vp[4 + k] + v[2] * p->vp[8 + k] + p->vp[12 + k];
        if (c[3] < 1.0f) { behind++; continue; } const float s[2] = { p->view[0] + (c[0] / c[3] * .5f + .5f) * (p->view[2] - p->view[0]), p->view[1] + (.5f - c[1] / c[3] * .5f) * (p->view[3] - p->view[1]) }; for (int k = 0; k < 2; k++) { if (s[k] < lo[k]) lo[k] = s[k]; if (s[k] > hi[k]) hi[k] = s[k]; }
    }
    if (behind == 8) return; if (behind) memcpy(r, p->view, 16); else { for (int k = 0; k < 2; k++) { r[k] = lo[k] - 4 > p->view[k] ? floorf(lo[k] - 4) : p->view[k]; r[2 + k] = hi[k] + 4 < p->view[2 + k] ? ceilf(hi[k] + 4) : p->view[2 + k]; } if (r[2] <= r[0] || r[3] <= r[1]) return; }
    if (o[2] <= o[0]) memcpy(o, r, 16); else for (int k = 0; k < 2; k++) { if (r[k] < o[k]) o[k] = r[k]; if (r[2 + k] > o[2 + k]) o[2 + k] = r[2 + k]; }
}
static void hell_ball(const storm_params* p, const float c[3], float r, float o[4]) { static const float x[3] = { 1, 0, 0 }, y[3] = { 0, 1, 0 }, z[3] = { 0, 0, 1 }; const float a[3] = { -r, -r, -r }, b[3] = { r, r, r }; hell_box(p, c, x, y, z, a, b, o); }
static void hell_join(float o[4], const float r[4]) { if (r[2] <= r[0]) return; if (o[2] <= o[0]) memcpy(o, r, 16); else for (int k = 0; k < 2; k++) { if (r[k] < o[k]) o[k] = r[k]; if (r[2 + k] > o[2 + k]) o[2 + k] = r[2 + k]; } }
static void hell_srv(u32 at, ID3D12Resource* depth, ID3D12Resource* small_, int mark)      /* the table at `at` of the ring: t0 .. t4 */
{
    D3D12_CPU_DESCRIPTOR_HANDLE ch; tmfx.srv->lpVtbl->GetCPUDescriptorHandleForHeapStart(tmfx.srv, &ch); ch.ptr += (SIZE_T)at * tmfx.srv_step; ID3D12Resource* const in[HELL_SRVS] = { g_hell.noise, depth, small_, g_hell.t[1], mark ? g_hell.skull : g_hell.points }; D3D12_SHADER_RESOURCE_VIEW_DESC zd = {0}, vb = {0};
    zd.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; zd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; zd.Shader4ComponentMapping = vb.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; zd.Texture2D.MipLevels = 1; vb.Format = DXGI_FORMAT_R32_TYPELESS; vb.ViewDimension = D3D12_SRV_DIMENSION_BUFFER; vb.Buffer.NumElements = sizeof g_riders_points / 4u; vb.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
    for (int i = 0; i < HELL_SRVS; i++, ch.ptr += tmfx.srv_step) g.dev->lpVtbl->CreateShaderResourceView(g.dev, in[i], i == 1 ? &zd : i == 4 && !mark ? &vb : NULL, ch);
}
static void hell_fill(void)      /* all of it to the card, once, and again after a lost frame */
{
    const int again = g_hell.filled != 0; g_hell.filled = (u32)g_lost.n + 1u; if (again) { tmfx_state(g_hell.noise, HELL_TEXT, D3D12_RESOURCE_STATE_COPY_DEST); tmfx_state(g_hell.skull, HELL_TEXT, D3D12_RESOURCE_STATE_COPY_DEST); tmfx_state(g_hell.points, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST); tmfx_state(g_hell.corners, D3D12_RESOURCE_STATE_INDEX_BUFFER, D3D12_RESOURCE_STATE_COPY_DEST); }
    for (u32 i = 0; i < 6u; i++) { D3D12_TEXTURE_COPY_LOCATION to = {0}, from = {0}; to.pResource = i < 5u ? g_hell.noise : g_hell.skull; to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; to.SubresourceIndex = i < 5u ? i : 0; from.pResource = g_hell.from; from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; from.PlacedFootprint = i < 5u ? g_hell.noise_fp[i] : g_hell.skull_fp; g.list->lpVtbl->CopyTextureRegion(g.list, &to, 0, 0, 0, &from, NULL); }
    g.list->lpVtbl->CopyBufferRegion(g.list, g_hell.points, 0, g_hell.from, g_hell.points_at, sizeof g_riders_points); g.list->lpVtbl->CopyBufferRegion(g.list, g_hell.corners, 0, g_hell.from, g_hell.corners_at, (sizeof g_riders_corners + 3u) & ~(size_t)3u);
    tmfx_state(g_hell.noise, D3D12_RESOURCE_STATE_COPY_DEST, HELL_TEXT); tmfx_state(g_hell.skull, D3D12_RESOURCE_STATE_COPY_DEST, HELL_TEXT); tmfx_state(g_hell.points, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); tmfx_state(g_hell.corners, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_INDEX_BUFFER);
}
/* The card's list for one of the two: what both begin with. at: this frame's place for the numbers. */
typedef struct { u32 list, w, h; ID3D12Resource *pic, *depth; D3D12_CPU_DESCRIPTOR_HANDLE to, rt[3], dsv; D3D12_GPU_DESCRIPTOR_HANDLE first, soft, look; D3D12_GPU_VIRTUAL_ADDRESS cb, thing, all; u32 at; float tint[3]; LARGE_INTEGER c0; ID3D12PipelineState** pso; u32 tag; } hell_run;
static int hell_begin(hell_run* o, int scene, u32 zslot, u32 want, int mark)
{
    memset(o, 0, sizeof *o); QueryPerformanceCounter(&o->c0); g_hell.seen = g_ld_frames; for (u32 k = 0; k < 4u; k++) if (ld_tm_be_u32(TM_VIEWS + k * TM_VIEWS_STEP) == want) o->list = TM_VIEWS + k * TM_VIEWS_STEP; o->w = tmfx.tw[scene]; o->h = tmfx.th[scene]; if (!o->list || !hell_targets((o->w + 1u) / 2u, (o->h + 1u) / 2u)) return 0; if (g_hell.filled != (u32)g_lost.n + 1u) hell_fill();
    o->pic = tmfx.t[scene]; o->depth = g.zdepths[zslot].tex; tmfx.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(tmfx.rtv, &o->to); o->to.ptr += (SIZE_T)scene * tmfx.rtv_step; g_hell.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_hell.rtv, &o->rt[0]); o->rt[1].ptr = o->rt[0].ptr + g_hell.step; o->rt[2].ptr = o->rt[1].ptr + g_hell.step; o->dsv = dsv_handle(1u + zslot);
    const u32 room = tmfx_srv_rooms(2 * HELL_SRVS); hell_srv(room, o->depth, g_hell.t[0], mark); hell_srv(room + HELL_SRVS, o->depth, g_hell.t[2], mark); tmfx.srv->lpVtbl->GetGPUDescriptorHandleForHeapStart(tmfx.srv, &o->first); o->first.ptr += (UINT64)room * tmfx.srv_step; o->soft.ptr = o->first.ptr + (UINT64)HELL_SRVS * tmfx.srv_step; o->look = o->first;
    if (g_hell.turned != g_ld_frames) { g_hell.turned = g_ld_frames; g_hell.at = (g_hell.at + 1u) % HELL_FRAMES; } o->at = g_hell.at * HELL_FRAME + (mark ? 4u * (RD_THINGS * HELL_ROW + HELL_ALL) : 0u); o->cb = g_hell.cb->lpVtbl->GetGPUVirtualAddress(g_hell.cb); o->thing = o->all = o->cb + o->at; o->pso = mark ? g_hell.marks : g_hell.riders; o->tag = mark ? MARKS_MARK : RIDERS_MARK;
    const D3D12_INDEX_BUFFER_VIEW ib = { g_hell.corners->lpVtbl->GetGPUVirtualAddress(g_hell.corners), sizeof g_riders_corners, DXGI_FORMAT_R16_UINT }; g_ld_bind_epoch++; g.list->lpVtbl->SetDescriptorHeaps(g.list, 1, &tmfx.srv); g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_hell.rs); g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); g.list->lpVtbl->IASetIndexBuffer(g.list, &ib);
    for (u32 i = 0; i < 3u; i++) o->tint[i] = ld_tm_be_float(g_tmpa.blk + 44u + 4u * i); return 1;
}
static void hell_bind(const hell_run* o) { g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 0, o->thing); g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 1, o->all); g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 2, o->look); }
static void hell_pso(const hell_run* o, int i) { if (g_gp.on > 0) ld_gp_mark(o->tag + (u32)i); g.list->lpVtbl->SetPipelineState(g.list, o->pso[i]); hell_bind(o); }      /* whose numbers and which pictures: both again behind each pipeline (rsx_numbers.h) */
static void hell_draw(const hell_run* o, int i, u32 verts, u32 times) { hell_pso(o, i); g.list->lpVtbl->DrawInstanced(g.list, verts, times, 0, 0); }
static void hell_to(u32 k, const D3D12_CPU_DESCRIPTOR_HANDLE* what, const D3D12_CPU_DESCRIPTOR_HANDLE* z) { g.list->lpVtbl->OMSetRenderTargets(g.list, k, what, FALSE, z); }
static void hell_reload(const char* env, u64* when, ID3D12PipelineState** pso, const hell_way* way, int count, const char* name) { size_t n = 0; char* const t = g_ld_frames % 30u == 0 ? skull_text(env, &n, when) : NULL; ID3D12PipelineState* o[16] = {0}; if (t && hell_pipelines(o, way, count, name, t, n)) { memcpy(pso, o, sizeof *o * (size_t)count); fprintf(stderr, "[%s] frame %u: shaders from %s\n", name, g_ld_frames, env); } free(t); }
static void hell_cost(const char* name, const hell_run* o, float* of, u32* n_of, double sum[3], const char* what)      /* with LD_GPU_PASSES (as ld_storm_draw) */
{
    if (g_gp.on <= 0) return; LARGE_INTEGER c1, hz; QueryPerformanceCounter(&c1); QueryPerformanceFrequency(&hz); const double ms = 1e3 * (double)(c1.QuadPart - o->c0.QuadPart) / (double)hz.QuadPart; sum[0] += ms; if (ms > sum[1]) sum[1] = ms; if ((sum[2] += 1) < 120) return;
    float u[240]; const u32 m = *n_of < 240u ? *n_of : 240u; for (u32 i = 0; i < m; i++) { u32 b = i; for (; b > 0 && u[b - 1u] > of[i]; b--) u[b] = u[b - 1u]; u[b] = of[i]; }
    fprintf(stderr, "[%s] frame %u: %.3f ms a frame to put it on the card's list, longest %.3f; the card needs at most %.2f ms in a quarter of the frames, %.2f in half of them, %.2f in nine of ten, %.2f in the worst (%u frames%s)\n", name, g_ld_frames, sum[0] / sum[2], sum[1], m ? u[m / 4u] : 0.f, m ? u[m / 2u] : 0.f, m ? u[m * 9u / 10u] : 0.f, m ? u[m - 1u] : 0.f, m, what); sum[0] = sum[1] = sum[2] = 0; *n_of = 0;
}
#include "rsx_hell_test.h"
static int marks_there(void);
static int riders_there(void) { static int off = -1; if (off < 0) { off = hell_off("LD_RIDERS"); if (hell_test_on("LD_RIDERS_TEST") || hell_test_on("LD_MARK_TEST")) hell_prepare(); } return g_hell.state == 2 && !off; }
/* All horsemen of this frame, their shots, hits and prints into the scene (tmfx.t[scene], readable), whose depth is g.zdepths[zslot] (readable). cover: the particles have been laid over it, the upscaler has their cover. */
static void ld_riders_draw(int scene, u32 zslot, const ld_tm_view* view, u32 nv, u32 q, int cover)
{
    g_hell.seen = g_ld_frames; const u32 want = rsx_upscale_frame(); static riders_set a; u32 old = HELL_OLD; a.n = a.m = a.k = a.np = 0; AcquireSRWLockShared(&g_hell_lock); for (u32 k = 0; k < HELL_SETS; k++) if (g_riders_set[k].used && want - g_riders_set[k].frame < old) { old = want - g_riders_set[k].frame; a = g_riders_set[k]; } ReleaseSRWLockShared(&g_hell_lock); riders_test(&a, want);
    { static marks_set k; marks_now(&k, want); for (int i = 0; i < k.n && marks_there(); i++) if (a.m < RSX_MUZZLES && mark_muzzle(&k.m[i], &a.z[a.m])) a.m++; }      /* the shot of the other special: the same fire out of the same barrel */
    if (a.n + a.m + a.k + a.np <= 0) return; { static u64 when; hell_reload("LD_RIDERS_HLSL", &when, g_hell.riders, g_riders_way, RDD_PSOS, "riders"); } hell_run o; if (!hell_begin(&o, scene, zslot, want, 0)) return; ld_own_drew(OWN_RIDERS); D3D12_CPU_DESCRIPTOR_HANDLE over = {0};
    const D3D12_RESOURCE_STATES see = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, draw = D3D12_RESOURCE_STATE_RENDER_TARGET; D3D12_RESOURCE_STATES zs = see; static riders_params p[RD_THINGS]; static riders_all H;
    for (u32 v = 0; v < nv && v < 4u; v++) {
        storm_params base; memset(&base, 0, sizeof base); storm_view(&base, o.list, v, &view[v], o.w, o.h, q); base.pic[3] = (float)(g_ld_frames & 255u); const float car = a.k ? hell_car(want, base.eye) : 0; float reach = 1; float disp[4], on[4] = {0}, light[4] = {0}, fire[RD_THINGS][4], dust[RD_THINGS][4], far_[RD_THINGS]; int order[RD_THINGS], nx = 0, horses = 0, pieces = 0, fires = 0; riders_disp(disp, ld_tm_be_float(g_tmpa.blk + 0x1D0u + v * 0x20u), o.tint); memset(H.n, 0, sizeof H.n);
        const int all_ = a.n + a.m + a.k; for (int i = 0; i < all_; i++) {
            riders_params* const x = &p[nx]; memset(x, 0, sizeof *x); memcpy(x, &base, offsetof(riders_params, at)); memcpy(x->disp, disp, 16); x->sunc[3] = x->up[3] = x->dn[3] = 0; x->ry[3] = car; float f[4][3]; memset(fire[nx], 0, 16); memset(dust[nx], 0, 16);
            if (i < a.n) { const rsx_rider* const r = &a.r[i]; const float clock = r->age + 3 + 50 * rd_num(r->seed); x->eye[3] = clock; riders_rider(x, r, a.v[i], clock, f); const float S = x->at[3], sw = x->tank[0], lo[3] = { (-2.9f + (sw < 0 ? sw * 7 : 0)) * S, -14.5f * S, -.1f * S }, hi[3] = { (2.9f + (sw > 0 ? sw * 7 : 0)) * S, 8.2f * S, 13.8f * S }, back = sqrtf(rd_dot(a.v[i], a.v[i])) * rd_lim(r->age, 0, 1.1f), lo2[3] = { -7 * S, -back - 8 * S, -4 }, hi2[3] = { 7 * S, 4 * S, 12 * S }; hell_box(&base, x->at, x->x, x->y, x->z, lo, hi, fire[nx]); hell_box(&base, x->at, x->x, x->y, x->z, lo2, hi2, dust[nx]); }
            else if (i < a.n + a.m) { const rsx_muzzle* const m = &a.z[i - a.n]; const float clock = m->age + 3 + 50 * rd_num(m->seed); x->eye[3] = clock; riders_muzzle(x, m, clock); const float S = x->at[3], go = 5 + 19 * (1 - expf(-3.2f * m->age)) + 8, lo[3] = { -9.5f * S, -3 * S, -7.5f * S }, hi[3] = { 9.5f * S, (go > 13 ? go : 13) * S, 7.5f * S }; hell_box(&base, x->at, x->x, x->y, x->z, lo, hi, fire[nx]); if (x->tank[3] > .5f && m->age < 1.6f) { const float c[3] = { m->tank[0], m->tank[1], m->tank[2] + 2 }; hell_ball(&base, c, 23, dust[nx]); } }
            else { const rsx_hit* const h = &a.h[i - a.n - a.m]; pieces += h->age < 2.7f; const float clock = h->age + 3 + 50 * rd_num(h->seed); x->eye[3] = clock; riders_hit(x, h, clock); x->z[3] = riders_covered(a.h, a.k, i - a.n - a.m); const float S = x->at[3], t = h->age, R = 7.6f * (1 - expf(-9 * t)) + .5f * t, g_ = (h->which & 3) == 3 ? 16.5f * (1 - expf(-3.4f * t)) : 12 * (1 - expf(-3.8f * t)), W = (R * 1.3f > g_ + 3.5f ? R * 1.3f : g_ + 3.5f) * S, tl = (h->which & 3) == 3 ? 36.f : 0, up_ = 4.5f + 11.5f * t * (t < .625f ? 1.6f * t : 1) + R * 1.15f, lo[3] = { -W, -W, -S }, hi[3] = { W, W, (up_ > tl ? up_ : tl) * S }; if (t < 2.3f) { if (x->z[3] < 1) hell_box(&base, x->at, x->x, x->y, x->z, lo, hi, fire[nx]); const float D = 27 * S, lo2[3] = { -D, -D, -5 }, hi2[3] = { D, D, 11 * S }; hell_box(&base, x->at, x->x, x->y, x->z, lo2, hi2, dust[nx]); } }
            if (i >= a.n + a.m && H.n[1] < RD_PRINTS) { const rsx_hit* const h = &a.h[i - a.n - a.m]; const int j = (int)H.n[1]; H.n[1] += 1; memcpy(H.print[j * 3], h->at, 12); H.print[j * 3][3] = h->age; memcpy(H.print[j * 3 + 1], x->z, 12); H.print[j * 3 + 1][3] = (float)(h->which & 3); memcpy(H.print[j * 3 + 2], x->x, 12); H.print[j * 3 + 2][3] = 9.5f * x->at[3]; }
            riders_lights(&H, x); far_[nx] = 0; for (int k = 0; k < 3; k++) far_[nx] += (x->at[k] - x->eye[k]) * (x->at[k] - x->eye[k]); if (sqrtf(far_[nx]) + 45 > reach) reach = sqrtf(far_[nx]) + 45; hell_join(on, fire[nx]); hell_join(on, dust[nx]); fires += fire[nx][2] > fire[nx][0] || dust[nx][2] > dust[nx][0]; horses += i < a.n && fire[nx][2] > fire[nx][0]; int k = nx++; for (; k > 0 && far_[order[k - 1]] < far_[nx - 1]; k--) order[k] = order[k - 1]; order[k] = nx - 1;      /* the farthest first */
        }
        for (int i = 0; i < (int)H.n[0]; i++) hell_ball(&base, H.light[i * 2], H.light[i * 2][3], light); for (int i = 0; i < a.np && H.n[1] < RD_PRINTS; i++) { const rd_print* const r = &a.p[i]; const float age = a.now - r->born; if (age < 0 || age >= 3) continue; const int j = (int)H.n[1]; H.n[1] += 1; memcpy(H.print[j * 3], r->at, 12); H.print[j * 3][3] = age; memcpy(H.print[j * 3 + 1], r->up, 12); H.print[j * 3 + 1][3] = (float)r->which; memcpy(H.print[j * 3 + 2], r->way, 12); H.print[j * 3 + 2][3] = r->size; }
        if (!nx) { memset(&p[0], 0, sizeof p[0]); memcpy(&p[0], &base, offsetof(riders_params, at)); memcpy(p[0].disp, disp, 16); p[0].more[0] = 9; nx = 1; order[0] = 0; memset(fire[0], 0, 16); memset(dust[0], 0, 16); }
        float area = 0; for (int i = 0; i < nx; i++) { const float* const r[2] = { fire[i], dust[i] }; for (int k = 0; k < 2; k++) if (r[k][2] > r[k][0]) area += (r[k][2] - r[k][0]) * (r[k][3] - r[k][1]) * (k ? .10f : 1); } float grain = 2; while (grain < 4 && area > 620000 * grain * grain) grain += .5f; { float r[RSX_HITS + RSX_MUZZLES][4]; int m = 0; for (int i = 0; i < nx; i++) if (p[i].more[0] == 2 || (p[i].more[0] == 1 && p[i].y[3] < .6f)) memcpy(r[m++], fire[i], 16); grain = riders_grain(grain, (const float (*)[4])r, m); } const float shrunk = 1 / grain;
        const u32 at = o.at + v * (RD_THINGS * HELL_ROW + HELL_ALL); const D3D12_GPU_VIRTUAL_ADDRESS row = o.cb + at; o.all = row + RD_THINGS * HELL_ROW; for (int i = 0; i < nx; i++) { p[i].pic[2] = grain; p[i].dn[3] = reach; for (int k = 0; k < 4; k++) p[i].part[k] = k < 2 ? floorf(on[k] * shrunk) : ceilf(on[k] * shrunk); memcpy(g_hell.cb_map + at + (u32)i * HELL_ROW, &p[i], sizeof p[i]); } memcpy(g_hell.cb_map + at + RD_THINGS * HELL_ROW, &H, sizeof H);
#define HELL_OF(i) (o.thing = row + (UINT64)(i) * HELL_ROW)
        const float all[4] = { 0, 0, (float)o.w, (float)o.h }, *const see_ = base.view; o.look = o.first; HELL_OF(0); if (zs != HELL_TEXT) { tmfx_state(o.depth, zs, HELL_TEXT); zs = HELL_TEXT; }
        tmfx_state(o.pic, see, draw); hell_to(1, &o.to, NULL); if (light[2] > light[0]) { storm_port(all, 1); storm_rect(light, 1); hell_draw(&o, RDD_LIGHT, 3, 1); } storm_port(see_, 1); storm_rect(see_, 1); if (H.n[1] > 0) hell_draw(&o, RDD_PRINT, 36, (u32)H.n[1]);
        if (horses || pieces) { tmfx_state(o.depth, zs, D3D12_RESOURCE_STATE_DEPTH_WRITE); hell_to(1, &o.to, &o.dsv); for (int i = 0; i < nx; i++) if (p[i].more[0] == 0 && fire[i][2] > fire[i][0]) { const int w = (int)p[i].x[3]; HELL_OF(i); hell_pso(&o, RDD_HORSE); g.list->lpVtbl->DrawIndexedInstanced(g.list, g_riders_first[0], 1, 0, 0, 0); g.list->lpVtbl->DrawIndexedInstanced(g.list, g_riders_first[w + 1] - g_riders_first[w], 1, g_riders_first[w], 0, 0); } else if (p[i].more[0] == 2 && p[i].y[3] < 2.7f) { HELL_OF(i); hell_draw(&o, RDD_PIECE, RD_PIECE_CORNERS, RD_PIECES); } tmfx_state(o.depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, HELL_TEXT); zs = HELL_TEXT; }
        if (fires) {
            tmfx_state(g_hell.t[0], see, draw); tmfx_state(g_hell.t[1], see, draw); hell_to(2, o.rt, NULL); storm_port(all, shrunk); storm_rect(on, shrunk); HELL_OF(0); hell_draw(&o, RDD_EMPTY, 3, 1);
            for (int j = 0; j < nx; j++) { const int i = order[j], k = (int)p[i].more[0]; HELL_OF(i); if (dust[i][2] > dust[i][0]) { storm_port(see_, shrunk); storm_rect(dust[i], shrunk); hell_draw(&o, RDD_PUFF, 6, RD_PUFFS); storm_port(all, shrunk); } if (fire[i][2] > fire[i][0]) { storm_rect(fire[i], shrunk); hell_draw(&o, k == 0 ? RDD_FLAMES : k == 1 ? RDD_MUZZLE : RDD_HIT, 3, 1); } }
            tmfx_state(g_hell.t[0], draw, see); tmfx_state(g_hell.t[1], draw, see); tmfx_state(g_hell.t[2], see, draw); hell_to(1, &o.rt[2], NULL); storm_rect(on, shrunk); HELL_OF(0); hell_draw(&o, RDD_SOFT, 3, 1); tmfx_state(g_hell.t[2], draw, see); hell_to(1, &o.to, NULL); o.look = o.soft; storm_port(all, 1); storm_rect(on, 1); hell_draw(&o, RDD_OVER, 3, 1);
        }
        o.look = o.soft; hell_to(1, &o.to, NULL); storm_port(see_, 1); storm_rect(see_, 1); for (int i = 0; i < nx; i++) if (p[i].more[0] < 5) { HELL_OF(i); hell_draw(&o, RDD_SPARK, 6, RD_SPARKS); } tmfx_state(o.pic, draw, see);
        if (cover && (fires || horses || pieces) && ups_cover(g.list, &over)) { hell_to(1, &over, NULL); storm_port(all, 1); storm_rect(on, 1); HELL_OF(0); if (fires) hell_draw(&o, RDD_COVER, 3, 1); storm_port(see_, 1); storm_rect(see_, 1); for (int i = 0; i < nx; i++) if (p[i].more[0] == 0 && fire[i][2] > fire[i][0]) { const int w = (int)p[i].x[3]; HELL_OF(i); hell_pso(&o, RDD_COVER_HORSE); g.list->lpVtbl->DrawIndexedInstanced(g.list, g_riders_first[0], 1, 0, 0, 0); g.list->lpVtbl->DrawIndexedInstanced(g.list, g_riders_first[w + 1] - g_riders_first[w], 1, g_riders_first[w], 0, 0); } else if (p[i].more[0] == 2 && p[i].y[3] < 2.7f) { HELL_OF(i); hell_draw(&o, RDD_COVER_PIECE, RD_PIECE_CORNERS, RD_PIECES); } ups_cover_done(g.list); }
#undef HELL_OF
    }
    if (zs != see) tmfx_state(o.depth, zs, see); { static double sum[3]; char s[96]; snprintf(s, sizeof s, "; %d horsemen, %d shots, %d hits, %d prints now", a.n, a.m, a.k, a.np); hell_cost("riders", &o, g_gp.riders, &g_gp.n_riders, sum, s); }
}
#endif
