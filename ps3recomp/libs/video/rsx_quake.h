// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_quake.h: the road that Mr. Slam breaks: the blow of his arms (a star of cracks, a crown of slabs, a ring of dust) and the crack his road breaker tears. Included once, by rsx_live_draw.c,
 * behind rsx_skull.h; the camera, the light and the small helpers are those of rsx_storm.h.
 *
 * The title's hooks say for each of its frames where blows and cracks are and how old they are (rsx_live_draw_quakes). The finishing chain draws them into the light of the scene, behind motion
 * blur and the title's particles, before glow and tone curve, for every player's view: the scene and its depth are kept as they were; a picture of the slabs from the sun; the ground, with holes
 * that go down into the title's own depth; slabs and stones, solid bodies in that depth, with the road's own picture on them; dust, into a small picture that is smoothed; sparks. How a road breaks
 * is worked out once, in the background (rsx_quake_params.h: no file). The shaders: rsx_quake.hlsl. The bench: tools/quake.
 *
 *   LD_QUAKE=0             none of this is made; rsx_live_draw_quakes says so, and the title's hooks use particles
 *   LD_QUAKE_HLSL=<file>   for tests: the shaders out of this file, again whenever it has changed
 *   LD_QUAKE_TEST=<file>   for tests: a blow and a crack before the camera, from words (rsx_quake_test.h)
 */
#ifndef RSX_QUAKE_H
#define RSX_QUAKE_H
#include "rsx_quake_params.h"
#include "rsx_quake_hlsl.h"

enum { QKD_KEEP, QKD_FRESH, QKD_SUN_SLAB, QKD_SUN_STONE, QKD_GROUND, QKD_SLAB, QKD_STONE, QKD_EMPTY, QKD_DUST, QKD_SOFT, QKD_OVER, QKD_SPARK, QKD_COVER, QKD_COVER_SLAB, QKD_COVER_STONE, QKD_PSOS };
enum { QUAKE_SETS = 8, QUAKE_FRAMES = 8, QUAKE_ROW = 1536, QUAKE_THINGS = RSX_BLOWS + RSX_CRACKS, QUAKE_SRVS = 11, QUAKE_TILES = 12 /* of so many the shadows are drawn, the youngest */, QUAKE_COPIES = 5 + QK_KITS * QK_LEVELS, QUAKE_PAST = 2 * RSX_CRACKS, QUAKE_SUN_W = 2048, QUAKE_SUN_H = 3072, QUAKE_DYES = 4 * QUAKE_THINGS };
#define QUAKE_MARK 0xE0000070u           /* its passes in LD_GPU_PASSES: from here on */
#define QUAKE_TEXT (D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE)
typedef char quake_same[offsetof(quake_params, what) == offsetof(storm_params, foot) && sizeof(quake_params) <= QUAKE_ROW && QUAKE_ROW % 256 == 0 && QUAKE_THINGS <= 32 && QKD_PSOS <= 16 ? 1 : -1];      /* storm_view fills what stands before it; twelve tiles in the picture from the sun */

typedef struct { u32 frame, used; int n, m; rsx_blow b[RSX_BLOWS]; rsx_crack c[RSX_CRACKS]; crack_past cp[RSX_CRACKS]; } quake_set;
static SRWLOCK g_quake_lock = SRWLOCK_INIT;
static quake_set g_quake_set[QUAKE_SETS]; static u32 g_quake_put;
static struct { crack_past c[QUAKE_PAST]; u32 l[QUAKE_PAST], now; } g_quake_past;      /* what is remembered between the title's frames; l: the last call each was asked for */
static struct {
    volatile LONG state;                 /* 0 nobody has asked, 1 being made, 2 there, 3 there will be none */
    ID3D12RootSignature* rs; ID3D12PipelineState* pso[QKD_PSOS];
    ID3D12Resource *noise, *map[2], *slabs, *from, *cb, *sun, *dye; u8* cb_map; u32 first[QK_KITS], count[QK_KITS], at, filled; UINT64 slabs_at, slabs_bytes;      /* filled: all of it has been copied to the card, counted with the lost frames */
    struct { ID3D12Resource* to; u32 sub; D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp; } copy[QUAKE_COPIES]; u32 n_copy;
    ID3D12Resource *t[3], *z; u32 w, h, zw, zh;      /* the small picture: light and cover; how far away what is behind and before it is; the first smoothed. z: the scene's depth as it was */
    ID3D12DescriptorHeap *rtv, *dsv; UINT step;      /* t[0..2], z, dye; the picture from the sun */
    struct { u32 seed, n, last; float age; } dyed[QUAKE_DYES];
    volatile u32 seen;                   /* the last frame in which one could be drawn */
} g_quake;

static const char* const g_quake_entry[] = { "vs", "vs_slab", "vs_slab_sun", "vs_stone", "vs_stone_sun", "vs_spark", "ps_keep", "ps_fresh", "ps_ground", "ps_body", "ps_empty", "ps_dust", "ps_soft", "ps_over", "ps_spark", "ps_cover", "ps_cover_body" };
static HRESULT ld_quake_shader(int i, ID3DBlob** out, ID3DBlob** err)      /* for ld_own_shader; S_FALSE = no more */
{
    typedef char quake_count[sizeof g_quake_entry / sizeof *g_quake_entry == LD_QUAKE_SHADERS ? 1 : -1]; const char* const e = getenv("LD_QUAKE");
    return i >= LD_QUAKE_SHADERS || (e && *e == '0') ? S_FALSE : ld_compile(g_quake_hlsl, sizeof g_quake_hlsl - 1u, "quake", NULL, NULL, g_quake_entry[i], g_quake_entry[i][0] == 'v' ? "vs_5_0" : "ps_5_0", 0, 0, out, err);
}
static int quake_pipelines(ID3D12PipelineState* out[QKD_PSOS], const char* text, size_t n)      /* text NULL: ours */
{
    static const struct { const char *vs, *ps; } way[QKD_PSOS] = { { "vs", "ps_keep" }, { "vs", "ps_fresh" }, { "vs_slab_sun", NULL }, { "vs_stone_sun", NULL }, { "vs", "ps_ground" }, { "vs_slab", "ps_body" }, { "vs_stone", "ps_body" }, { "vs", "ps_empty" }, { "vs", "ps_dust" }, { "vs", "ps_soft" }, { "vs", "ps_over" }, { "vs_spark", "ps_spark" },
        { "vs", "ps_cover" }, { "vs_slab", "ps_cover_body" }, { "vs_stone", "ps_cover_body" } };
    for (int i = 0; i < QKD_PSOS; i++) {
        ID3DBlob *vs = NULL, *ps = NULL, *err = NULL; HRESULT hr = ld_compile(text ? text : g_quake_hlsl, text ? n : sizeof g_quake_hlsl - 1u, "quake", NULL, NULL, way[i].vs, "vs_5_0", 0, 0, &vs, &err);
        if (SUCCEEDED(hr) && way[i].ps) hr = ld_compile(text ? text : g_quake_hlsl, text ? n : sizeof g_quake_hlsl - 1u, "quake", NULL, NULL, way[i].ps, "ps_5_0", 0, 0, &ps, &err);
        if (SUCCEEDED(hr)) {
            const int two = i == QKD_EMPTY || i == QKD_DUST, cover = i >= QKD_COVER, sun = i == QKD_SUN_SLAB || i == QKD_SUN_STONE, body = i == QKD_SLAB || i == QKD_STONE; D3D12_GRAPHICS_PIPELINE_STATE_DESC p = {0}; D3D12_RENDER_TARGET_BLEND_DESC* const b = &p.BlendState.RenderTarget[0];
            p.pRootSignature = g_quake.rs; p.VS.pShaderBytecode = vs->lpVtbl->GetBufferPointer(vs); p.VS.BytecodeLength = vs->lpVtbl->GetBufferSize(vs); if (ps) { p.PS.pShaderBytecode = ps->lpVtbl->GetBufferPointer(ps); p.PS.BytecodeLength = ps->lpVtbl->GetBufferSize(ps); }
            b->RenderTargetWriteMask = i == QKD_GROUND || body || i == QKD_OVER || i == QKD_SPARK ? 7 : D3D12_COLOR_WRITE_ENABLE_ALL; if (two) { p.BlendState.IndependentBlendEnable = TRUE; p.BlendState.RenderTarget[1].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; }
            if (i == QKD_FRESH || i == QKD_GROUND || i == QKD_DUST || i == QKD_OVER || i == QKD_SPARK || cover) {      /* the scene is multiplied by a factor and something added; dust lies over what is behind it; sparks are added; the cover keeps the largest */
                const int lay = i == QKD_FRESH || i == QKD_DUST || i == QKD_OVER; b->BlendEnable = TRUE; b->SrcBlend = b->SrcBlendAlpha = D3D12_BLEND_ONE; b->DestBlend = lay ? D3D12_BLEND_INV_SRC_ALPHA : i == QKD_GROUND ? D3D12_BLEND_SRC1_COLOR : D3D12_BLEND_ONE; b->DestBlendAlpha = lay ? D3D12_BLEND_INV_SRC_ALPHA : D3D12_BLEND_ONE; b->BlendOp = b->BlendOpAlpha = cover ? D3D12_BLEND_OP_MAX : D3D12_BLEND_OP_ADD; }
            p.SampleMask = ~0u; p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; p.RasterizerState.DepthClipEnable = !sun; if (sun) { p.RasterizerState.DepthBias = 40; p.RasterizerState.SlopeScaledDepthBias = 1.5f; }
            if (sun || body || i == QKD_GROUND) { p.DepthStencilState.DepthEnable = TRUE; p.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL; p.DepthStencilState.DepthFunc = i == QKD_GROUND ? D3D12_COMPARISON_FUNC_GREATER_EQUAL /* a hole goes down */ : D3D12_COMPARISON_FUNC_LESS_EQUAL; p.DSVFormat = sun ? DXGI_FORMAT_D32_FLOAT : DXGI_FORMAT_D32_FLOAT_S8X24_UINT; }
            p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; p.NumRenderTargets = sun ? 0 : two ? 2 : 1; if (!sun) p.RTVFormats[0] = cover ? DXGI_FORMAT_R8_UNORM : i == QKD_KEEP ? DXGI_FORMAT_R32_FLOAT : DXGI_FORMAT_R16G16B16A16_FLOAT; if (two) p.RTVFormats[1] = DXGI_FORMAT_R16G16_FLOAT; p.SampleDesc.Count = 1;
            hr = g.dev->lpVtbl->CreateGraphicsPipelineState(g.dev, &p, &IID_ID3D12PipelineState, (void**)&out[i]);
        }
        if (FAILED(hr)) fprintf(stderr, "[quake] %s, %s: hr=0x%08lX %s\n", way[i].vs, way[i].ps ? way[i].ps : "-", (unsigned long)hr, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "");
        if (vs) vs->lpVtbl->Release(vs); if (ps) ps->lpVtbl->Release(ps); if (err) err->lpVtbl->Release(err);
        if (FAILED(hr)) { for (int k = 0; k < i; k++) TMFX_DROP(out[k]); return 0; }
    }
    return 1;
}
static ID3D12Resource* quake_picture(u32 w, u32 h, DXGI_FORMAT f, D3D12_RESOURCE_STATES s)      /* one that is drawn into */
{
    ID3D12Resource* o = NULL; D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = f; d.SampleDesc.Count = 1; const int deep = f == DXGI_FORMAT_R32_TYPELESS; d.Flags = deep ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    D3D12_CLEAR_VALUE c = {0}; c.Format = DXGI_FORMAT_D32_FLOAT; c.DepthStencil.Depth = 1; return SUCCEEDED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, s, deep ? &c : NULL, &IID_ID3D12Resource, (void**)&o)) ? o : NULL;
}
static D3D12_CPU_DESCRIPTOR_HANDLE quake_rtv(u32 i) { D3D12_CPU_DESCRIPTOR_HANDLE h; g_quake.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_quake.rtv, &h); h.ptr += (SIZE_T)i * g_quake.step; return h; }
static int quake_targets(u32 w, u32 h)      /* for a scene of at least this size */
{
    if (g_quake.z && g_quake.zw >= w && g_quake.zh >= h) return 1; if (w < g_quake.zw) w = g_quake.zw; if (h < g_quake.zh) h = g_quake.zh;
    const D3D12_RESOURCE_STATES see = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE; const u32 hw = (w + 1u) / 2u, hh = (h + 1u) / 2u; ID3D12Resource* t[4]; for (int i = 0; i < 4; i++) t[i] = quake_picture(i < 3 ? hw : w, i < 3 ? hh : h, i == 3 ? DXGI_FORMAT_R32_FLOAT : i == 1 ? DXGI_FORMAT_R16G16_FLOAT : DXGI_FORMAT_R16G16B16A16_FLOAT, i == 3 ? QUAKE_TEXT : see);
    if (!t[0] || !t[1] || !t[2] || !t[3]) { for (int i = 0; i < 4; i++) TMFX_DROP(t[i]); return 0; }
    if (g_quake.z) { ld_replay_drain(); for (int i = 0; i < 3; i++) retire_texture(g_quake.t[i]); retire_texture(g_quake.z); }
    g_quake.w = hw; g_quake.h = hh; g_quake.zw = w; g_quake.zh = h; for (u32 i = 0; i < 4u; i++) { if (i < 3u) g_quake.t[i] = t[i]; else g_quake.z = t[3]; g.dev->lpVtbl->CreateRenderTargetView(g.dev, t[i], NULL, quake_rtv(i)); }
    return 1;
}
/* One picture of the card, and the places of its levels in the buffer it is filled from (`at`: that buffer's end so far). */
static ID3D12Resource* quake_map(D3D12_RESOURCE_DIMENSION dim, DXGI_FORMAT fmt, u32 w, u32 h, u32 d, u32 mips, UINT64* at)
{
    ID3D12Resource* o = NULL; const u32 subs = dim == D3D12_RESOURCE_DIMENSION_TEXTURE3D ? mips : mips * d; D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC r = {0}; r.Dimension = dim; r.Width = w; r.Height = h; r.DepthOrArraySize = (UINT16)d; r.MipLevels = (UINT16)mips; r.Format = fmt; r.SampleDesc.Count = 1;
    if (subs > 32u || g_quake.n_copy + subs > QUAKE_COPIES || FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void**)&o))) return NULL;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[32]; UINT64 bytes = 0; g.dev->lpVtbl->GetCopyableFootprints(g.dev, &r, 0, subs, *at, fp, NULL, NULL, &bytes); *at = (*at + bytes + 511u) & ~(UINT64)511u;
    for (u32 i = 0; i < subs; i++) { g_quake.copy[g_quake.n_copy].to = o; g_quake.copy[g_quake.n_copy].sub = i; g_quake.copy[g_quake.n_copy++].fp = fp[i]; } return o;
}
static DWORD WINAPI quake_make(void* none_)
{
    (void)none_; int ok = 0; const ULONGLONG t0 = GetTickCount64(); ID3DBlob *sig = NULL, *err = NULL; u8* a = NULL; quake_kit* const k = (quake_kit*)calloc(1, sizeof *k); if (!k || !quake_kit_make(k)) goto end; const ULONGLONG t1 = GetTickCount64();
    {
        D3D12_DESCRIPTOR_RANGE r = {0}; r.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r.NumDescriptors = QUAKE_SRVS; D3D12_ROOT_PARAMETER rp[2] = {0}; rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[1].DescriptorTable.NumDescriptorRanges = 1; rp[1].DescriptorTable.pDescriptorRanges = &r;
        D3D12_STATIC_SAMPLER_DESC sm[3] = {0}; for (int i = 0; i < 3; i++) { sm[i].Filter = i == 2 ? D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT : D3D12_FILTER_MIN_MAG_MIP_LINEAR; sm[i].ComparisonFunc = i == 2 ? D3D12_COMPARISON_FUNC_LESS_EQUAL : D3D12_COMPARISON_FUNC_NEVER; sm[i].AddressU = sm[i].AddressV = sm[i].AddressW = i ? D3D12_TEXTURE_ADDRESS_MODE_CLAMP : D3D12_TEXTURE_ADDRESS_MODE_WRAP; sm[i].MaxLOD = D3D12_FLOAT32_MAX; sm[i].ShaderRegister = (UINT)i; sm[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL; }
        D3D12_ROOT_SIGNATURE_DESC rd = {0}; rd.NumParameters = 2; rd.pParameters = rp; rd.NumStaticSamplers = 3; rd.pStaticSamplers = sm;
        if (FAILED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err)) || FAILED(g.dev->lpVtbl->CreateRootSignature(g.dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&g_quake.rs))) goto end;
        D3D12_DESCRIPTOR_HEAP_DESC hd = {0}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 5; if (FAILED(g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_quake.rtv))) goto end; g_quake.step = g.dev->lpVtbl->GetDescriptorHandleIncrementSize(g.dev, D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV; hd.NumDescriptors = 1; if (FAILED(g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_quake.dsv))) goto end;
    }
    if (!quake_pipelines(g_quake.pso, NULL, 0) || !quake_targets(LD_PXA(1280u, ld_scale_out()), LD_PX(704u, ld_scale_out()))) goto end;
    if (!(g_quake.sun = quake_picture(QUAKE_SUN_W, QUAKE_SUN_H, DXGI_FORMAT_R32_TYPELESS, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)) || !(g_quake.dye = quake_picture(QUAKE_DYES, 1 + QUAKE_WAY, DXGI_FORMAT_R16G16B16A16_FLOAT, QUAKE_TEXT))) goto end;
    { D3D12_DEPTH_STENCIL_VIEW_DESC dd = {0}; dd.Format = DXGI_FORMAT_D32_FLOAT; dd.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D; D3D12_CPU_DESCRIPTOR_HANDLE dh; g_quake.dsv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_quake.dsv, &dh); g.dev->lpVtbl->CreateDepthStencilView(g.dev, g_quake.sun, &dd, dh); g.dev->lpVtbl->CreateRenderTargetView(g.dev, g_quake.dye, NULL, quake_rtv(4)); }
    {
        UINT64 at = 0; D3D12_RANGE none = {0}; u8* m = NULL; memcpy(g_quake.first, k->first, sizeof k->first); memcpy(g_quake.count, k->count, sizeof k->count);
        g_quake.noise = quake_map(D3D12_RESOURCE_DIMENSION_TEXTURE3D, DXGI_FORMAT_R8G8B8A8_UNORM, STORM_NOISE, STORM_NOISE, STORM_NOISE, 5, &at); for (int i = 0; i < 2; i++) { const int f = i ? QK_STARS : 0; g_quake.map[i] = quake_map(D3D12_RESOURCE_DIMENSION_TEXTURE2D, DXGI_FORMAT_R10G10B10A2_UNORM, (u32)k->w[f], (u32)k->h[f], i ? QK_STRIPS : QK_STARS, QK_LEVELS, &at); } if (!g_quake.noise || !g_quake.map[0] || !g_quake.map[1]) goto end;
        g_quake.slabs_at = at; g_quake.slabs_bytes = sizeof k->slab + k->corners * sizeof(qk_corner); at += g_quake.slabs_bytes; g_quake.slabs = storm_buffer(g_quake.slabs_bytes, D3D12_HEAP_TYPE_DEFAULT); g_quake.from = storm_buffer(at, D3D12_HEAP_TYPE_UPLOAD); g_quake.cb = storm_buffer((UINT64)QUAKE_FRAMES * 4u * QUAKE_THINGS * QUAKE_ROW, D3D12_HEAP_TYPE_UPLOAD);
        a = (u8*)malloc(STORM_NOISE * STORM_NOISE * STORM_NOISE * 4u); if (!a || !g_quake.slabs || !g_quake.from || !g_quake.cb || !storm_noise(a, STORM_NOISE) || FAILED(g_quake.cb->lpVtbl->Map(g_quake.cb, 0, &none, (void**)&g_quake.cb_map)) || FAILED(g_quake.from->lpVtbl->Map(g_quake.from, 0, &none, (void**)&m))) goto end;
        for (u32 l = 0, s = STORM_NOISE; l < 5u; l++, s /= 2u) {      /* as storm_make: the noise and its smaller levels */
            const D3D12_PLACED_SUBRESOURCE_FOOTPRINT* const fp = &g_quake.copy[l].fp; for (u32 z = 0; z < s; z++) for (u32 y = 0; y < s; y++) memcpy(m + fp->Offset + (size_t)fp->Footprint.RowPitch * (y + s * z), a + (y + s * z) * s * 4u, s * 4u);
            for (u32 z = 0; z < s / 2u; z++) for (u32 y = 0; y < s / 2u; y++) for (u32 x = 0; x < s / 2u; x++) for (u32 c = 0; c < 4u; c++) { u32 q = 4; for (u32 j = 0; j < 8u; j++) q += a[((2u * x + (j & 1u)) + s * ((2u * y + (j >> 1 & 1u)) + s * (2u * z + (j >> 2)))) * 4u + c]; a[(x + s / 2u * (y + s / 2u * z)) * 4u + c] = (u8)(q / 8u); }
        }
        u32 c = 5; for (int i = 0; i < QK_KITS; i++) { const uint32_t* src = k->px[i]; for (int l = 0; l < QK_LEVELS; l++, c++) { const D3D12_PLACED_SUBRESOURCE_FOOTPRINT* const fp = &g_quake.copy[c].fp; const u32 w = (u32)k->w[i] >> l, h = (u32)k->h[i] >> l; for (u32 y = 0; y < h; y++, src += w) memcpy(m + fp->Offset + (size_t)fp->Footprint.RowPitch * y, src, w * 4u); } }
        memcpy(m + g_quake.slabs_at, k->slab, sizeof k->slab); memcpy(m + g_quake.slabs_at + sizeof k->slab, k->c, k->corners * sizeof(qk_corner)); g_quake.from->lpVtbl->Unmap(g_quake.from, 0, NULL); ok = 1;
    }
end:
    free(a); if (k) { quake_kit_free(k); free(k); } if (sig) sig->lpVtbl->Release(sig); if (err) err->lpVtbl->Release(err);
    if (ok) fprintf(stderr, "[quake] made in %llu ms (how a road breaks: %llu)\n", (unsigned long long)(GetTickCount64() - t0), (unsigned long long)(t1 - t0)); else fprintf(stderr, "[quake] it cannot be drawn as it is meant, so particles (%llu ms)\n", (unsigned long long)(GetTickCount64() - t0));
    InterlockedExchange(&g_quake.state, ok ? 2 : 3); return 0;
}
void rsx_live_draw_quakes_prepare(void)
{
    const char* const e = getenv("LD_QUAKE"); if (!g.ready || !rsx_live_draw_tm_gpufx() || InterlockedCompareExchange(&g_quake.state, e && *e == '0' ? 3 : 1, 0) != 0 || (e && *e == '0')) return;
    const HANDLE t = CreateThread(NULL, 0, quake_make, NULL, 0, NULL); if (t) { SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(t); } else InterlockedExchange(&g_quake.state, 3);
}
static int quake_fine(const float* v, int n) { for (int i = 0; i < n; i++) if (!(v[i] > -1e6f && v[i] < 1e6f)) return 0; return 1; }
static void quake_put(quake_set* o, u32 frame, const rsx_blow* b, int n, const rsx_crack* c, int m)      /* under the lock */
{
    o->frame = frame; o->used = 1; o->n = o->m = 0; g_quake_past.now++;
    for (int i = 0; i < n; i++) { if (!quake_fine(b[i].at, 11)) continue; if (o->n < RSX_BLOWS) { o->b[o->n++] = b[i]; continue; } int q = 0; for (int j = 1; j < o->n; j++) if (o->b[j].age > o->b[q].age) q = j; if (b[i].age < o->b[q].age) o->b[q] = b[i]; }      /* at, up, way, strength, age; what is no number is no blow */
    for (int i = 0; i < m && o->m < RSX_CRACKS; i++) {
        if (!quake_fine(c[i].path[0], 17 * 6 + 4)) continue; int q, old = 0; for (q = 0; q < QUAKE_PAST; q++) { if (g_quake_past.c[q].used && g_quake_past.c[q].seed == c[i].seed) break; if (g_quake_past.l[q] < g_quake_past.l[old]) old = q; } if (q == QUAKE_PAST) { q = old; g_quake_past.c[q].used = 0; } g_quake_past.l[q] = g_quake_past.now;
        crack_follow(&g_quake_past.c[q], &c[i]); o->c[o->m] = c[i]; o->cp[o->m++] = g_quake_past.c[q];
    }
}
typedef char quake_rows[offsetof(rsx_blow, age) == 10 * 4 && offsetof(rsx_crack, gone) == (17 * 6 + 3) * 4 ? 1 : -1];      /* what quake_fine goes over */
int rsx_live_draw_quakes(uint32_t frame, const rsx_blow* b, int n, const rsx_crack* c, int m)
{
    AcquireSRWLockExclusive(&g_quake_lock); u32 k = 0; while (k < QUAKE_SETS && !(g_quake_set[k].used && g_quake_set[k].frame == frame)) k++; if (k == QUAKE_SETS) k = g_quake_put++ % QUAKE_SETS;
    quake_put(&g_quake_set[k], frame, b, n, c, m); ReleaseSRWLockExclusive(&g_quake_lock); return g_quake.state == 2 && g_ld_frames - g_quake.seen < 30u && rsx_live_draw_tm_gpufx();
}

/* ---- a frame ---- */
static void quake_srv(u32 at, ID3D12Resource* depth, ID3D12Resource* small_, ID3D12Resource* pic)      /* the table at `at` of the ring: t0 .. t10 of rsx_quake.hlsl */
{
    D3D12_CPU_DESCRIPTOR_HANDLE ch; tmfx.srv->lpVtbl->GetCPUDescriptorHandleForHeapStart(tmfx.srv, &ch); ch.ptr += (SIZE_T)at * tmfx.srv_step; ID3D12Resource* const in[QUAKE_SRVS] = { g_quake.noise, depth, small_, g_quake.t[1], pic, g_quake.z, g_quake.map[0], g_quake.map[1], g_quake.slabs, g_quake.sun, g_quake.dye };
    D3D12_SHADER_RESOURCE_VIEW_DESC zd = {0}, vb = {0}, sd; zd.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; zd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; zd.Shader4ComponentMapping = vb.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; zd.Texture2D.MipLevels = 1; sd = zd; sd.Format = DXGI_FORMAT_R32_FLOAT;
    vb.Format = DXGI_FORMAT_R32_TYPELESS; vb.ViewDimension = D3D12_SRV_DIMENSION_BUFFER; vb.Buffer.NumElements = (UINT)(g_quake.slabs_bytes / 4u); vb.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
    for (int i = 0; i < QUAKE_SRVS; i++, ch.ptr += tmfx.srv_step) g.dev->lpVtbl->CreateShaderResourceView(g.dev, in[i], i == 1 ? &zd : i == 8 ? &vb : i == 9 ? &sd : NULL, ch);
}
static void quake_fill(void)      /* all of it to the card, once, and again after a lost frame */
{
    const int again = g_quake.filled != 0; g_quake.filled = (u32)g_lost.n + 1u; memset(g_quake.dyed, 0, sizeof g_quake.dyed); ID3D12Resource* const t[3] = { g_quake.noise, g_quake.map[0], g_quake.map[1] }; const D3D12_RESOURCE_STATES see = QUAKE_TEXT;
    if (again) for (int i = 0; i < 3; i++) tmfx_state(t[i], see, D3D12_RESOURCE_STATE_COPY_DEST);
    for (u32 i = 0; i < g_quake.n_copy; i++) { D3D12_TEXTURE_COPY_LOCATION to = {0}, from = {0}; to.pResource = g_quake.copy[i].to; to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; to.SubresourceIndex = g_quake.copy[i].sub; from.pResource = g_quake.from; from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; from.PlacedFootprint = g_quake.copy[i].fp; g.list->lpVtbl->CopyTextureRegion(g.list, &to, 0, 0, 0, &from, NULL); }
    for (int i = 0; i < 3; i++) tmfx_state(t[i], D3D12_RESOURCE_STATE_COPY_DEST, see);
    if (again) tmfx_state(g_quake.slabs, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST); g.list->lpVtbl->CopyBufferRegion(g.list, g_quake.slabs, 0, g_quake.from, g_quake.slabs_at, g_quake.slabs_bytes); tmfx_state(g_quake.slabs, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
}
#include "rsx_quake_test.h"
static int quake_there(void) { static int t = -1; if (t < 0) { const char* const e = getenv("LD_QUAKE_TEST"); t = e && *e; if (t) rsx_live_draw_quakes_prepare(); } return g_quake.state == 2; }      /* in a test nobody else asks for them */
/* Which column of g_quake.dye is this one's in this view: as storm_dyes. fresh y 0: it needs no look now. */
static void quake_dyes(quake_params* p, u32 seed, u32 v)
{
    const u32 a = v * QUAKE_THINGS, z = a + QUAKE_THINGS; u32 q = a, i = a; for (; i < z; i++) { if (g_quake.dyed[i].n && g_quake.dyed[i].seed == seed) break; if (g_ld_frames - g_quake.dyed[i].last > g_ld_frames - g_quake.dyed[q].last) q = i; }
    if (i < z) q = i; else { g_quake.dyed[q].n = 0; g_quake.dyed[q].seed = seed; } g_quake.dyed[q].last = g_ld_frames; p->fresh[0] = (float)q; p->fresh[1] = 0;
    const u32 n = g_quake.dyed[q].n; const float past = p->what[3] - g_quake.dyed[q].age, k = past > 0 ? past / .5f : .01f, first = 1.f / (float)(n + 1u); if (n > 3u && past >= 0 && past < .04f) return;      /* the card runs empty before the slabs may read what was just drawn */
    g_quake.dyed[q].n++; g_quake.dyed[q].age = p->what[3]; p->fresh[1] = first > k ? first : k < .3f ? k : .3f;
}
/* All blows and cracks of this frame into the scene (tmfx.t[scene], readable), whose depth is g.zdepths[zslot] (readable). cover: as in ld_skull_draw. */
static void ld_quake_draw(int scene, u32 zslot, const ld_tm_view* view, u32 nv, u32 q, int cover)
{
    g_quake.seen = g_ld_frames; const u32 want = rsx_upscale_frame(); static quake_set a; u32 old = 240, list = 0; a.n = a.m = 0; if (g_quake.filled != (u32)g_lost.n + 1u) quake_fill();
    AcquireSRWLockShared(&g_quake_lock); for (u32 k = 0; k < QUAKE_SETS; k++) if (g_quake_set[k].used && want - g_quake_set[k].frame < old) { old = want - g_quake_set[k].frame; a = g_quake_set[k]; } ReleaseSRWLockShared(&g_quake_lock);
    for (u32 k = 0; k < 4u; k++) if (ld_tm_be_u32(TM_VIEWS + k * TM_VIEWS_STEP) == want) list = TM_VIEWS + k * TM_VIEWS_STEP; if (list) quake_test(&a, list);
    const int n = a.n + a.m; if (n <= 0) return; const u32 w = tmfx.tw[scene], h = tmfx.th[scene]; ID3D12Resource *const pic = tmfx.t[scene], *const depth = g.zdepths[zslot].tex; const int other = TF_FULL0 + TF_FULL1 - scene; ID3D12Resource* const copy = tmfx.t[other];
    { static int said; if (!list && !said++) fprintf(stderr, "[quake] frame %u: no camera for the title's frame %u\n", g_ld_frames, want); } if (!list || !quake_targets(w, h)) return;
    { static u64 when; size_t len = 0; char* t = g_ld_frames % 30u == 0 ? skull_text("LD_QUAKE_HLSL", &len, &when) : NULL; if (t) { ID3D12PipelineState* o[QKD_PSOS] = {0}; if (quake_pipelines(o, t, len)) { memcpy(g_quake.pso, o, sizeof o); fprintf(stderr, "[quake] frame %u: shaders from LD_QUAKE_HLSL\n", g_ld_frames); } free(t); } }
    D3D12_CPU_DESCRIPTOR_HANDLE to, small_[2] = { quake_rtv(0), quake_rtv(1) }, soft_ = quake_rtv(2), kept = quake_rtv(3), dye = quake_rtv(4), sun, over = {0}; tmfx.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(tmfx.rtv, &to); to.ptr += (SIZE_T)scene * tmfx.rtv_step; g_quake.dsv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_quake.dsv, &sun);
    const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsv_handle(1u + zslot); const u32 room = tmfx_srv_rooms(2 * QUAKE_SRVS); quake_srv(room, depth, g_quake.t[0], copy); quake_srv(room + QUAKE_SRVS, depth, g_quake.t[2], copy); D3D12_GPU_DESCRIPTOR_HANDLE first, soft; tmfx.srv->lpVtbl->GetGPUDescriptorHandleForHeapStart(tmfx.srv, &first); first.ptr += (UINT64)room * tmfx.srv_step; soft.ptr = first.ptr + (UINT64)QUAKE_SRVS * tmfx.srv_step;
    const D3D12_GPU_VIRTUAL_ADDRESS cb = g_quake.cb->lpVtbl->GetGPUVirtualAddress(g_quake.cb); g_quake.at = (g_quake.at + 1u) % QUAKE_FRAMES;
    ld_own_drew(OWN_QUAKE); g_ld_bind_epoch++; g.list->lpVtbl->SetDescriptorHeaps(g.list, 1, &tmfx.srv); g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_quake.rs); g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    D3D12_GPU_VIRTUAL_ADDRESS thing = cb; D3D12_GPU_DESCRIPTOR_HANDLE look = first;      /* whose numbers and which pictures: both again behind each pipeline (rsx_numbers.h) */
#define QUAKE_DRAW(i, verts, times) do { if (g_gp.on > 0) ld_gp_mark(QUAKE_MARK + (i)); g.list->lpVtbl->SetPipelineState(g.list, g_quake.pso[i]); if (ld_root_again()) { g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 0, thing); g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 1, look); } g.list->lpVtbl->DrawInstanced(g.list, verts, times, 0, 0); } while (0)
#define QUAKE_THING(i) do { thing = row + (UINT64)(i) * QUAKE_ROW; g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 0, thing); } while (0)
#define QUAKE_TO(k, what, z) g.list->lpVtbl->OMSetRenderTargets(g.list, k, what, FALSE, z)
#define QUAKE_KIT(x) (g_quake.count[(x)->what[0] > .5f ? QK_STARS + (int)(x)->what[1] : (int)(x)->what[1]])
    int looked = 0; u32 lit = 0; LARGE_INTEGER c0; QueryPerformanceCounter(&c0); const D3D12_RESOURCE_STATES see = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, draw = D3D12_RESOURCE_STATE_RENDER_TARGET, deep = D3D12_RESOURCE_STATE_DEPTH_WRITE;
    float tint[3]; for (u32 i = 0; i < 3u; i++) tint[i] = ld_tm_be_float(g_tmpa.blk + 44u + 4u * i);
    for (u32 v = 0; v < nv; v++) {
        storm_params base; memset(&base, 0, sizeof base); storm_view(&base, list, v, &view[v], w, h, q); if (!looked) { looked = 1; storm_dumps(scene, depth, &base); }
        static quake_params p[QUAKE_THINGS]; quake_parts r[QUAKE_THINGS]; int tile[QUAKE_THINGS], nx = 0, dusts = 0; float disp[4], on[4] = {0}, land[4] = {0}; quake_disp(disp, ld_tm_be_float(g_tmpa.blk + 0x1D0u + v * 0x20u), tint);
        for (int i = 0; i < n; i++) {
            quake_params* const x = &p[nx]; memset(x, 0, sizeof *x); memcpy(x, &base, offsetof(quake_params, what)); x->sunc[3] = x->up[3] = x->dn[3] = x->ry[3] = 0; memcpy(x->disp, disp, sizeof disp); const u32 seed = i < a.n ? a.b[i].seed : a.c[i - a.n].seed ^ 0x5A5A5A5Au;
            if (i < a.n) { if (a.b[i].age < 0) continue; quake_blow(x, &a.b[i], quake_over(&a.b[i], a.b, a.n)); } else quake_crack(x, &a.c[i - a.n], &a.cp[i - a.n]);
            x->eye[3] = x->what[3] + 50 * quake_number(seed); x->fresh[2] = (float)g_quake.first[x->what[0] > .5f ? QK_STARS + (int)x->what[1] : (int)x->what[1]]; quake_sun(x); quake_dust(x); quake_where(x, &r[nx]); if ((x->life[1] <= 0 && r[nx].dust[2] <= r[nx].dust[0]) || (r[nx].any[2] <= r[nx].any[0] && r[nx].ground[2] <= r[nx].ground[0] && r[nx].dust[2] <= r[nx].dust[0])) continue;      /* over, or nothing of it in this view */
            const int k = n - 1 - i; tile[nx] = k < QUAKE_TILES ? k : -1; if (k < QUAKE_TILES) { x->tile[0] = (float)(k % 2) * .5f; x->tile[1] = (float)(k / 2) / 6; x->tile[2] = .5f; x->tile[3] = 1.f / 6; } quake_dyes(x, seed, v); quake_join(on, r[nx].dust); quake_join(land, r[nx].ground); dusts += r[nx].dust[2] > r[nx].dust[0]; nx++;
        }
        if (!nx) continue; const float grain = quake_grain(r, nx), shrunk = 1 / grain; const u32 at = (g_quake.at * 4u + v) * QUAKE_THINGS * QUAKE_ROW; const D3D12_GPU_VIRTUAL_ADDRESS row = cb + at;
        for (int i = 0; i < nx; i++) { p[i].pic[2] = grain; for (int k = 0; k < 4; k++) p[i].part[k] = k < 2 ? floorf(on[k] * shrunk) : ceilf(on[k] * shrunk); memcpy(g_quake.cb_map + at + (u32)i * QUAKE_ROW, &p[i], sizeof p[i]); }
        const float all[4] = { 0, 0, (float)w, (float)h }, *const see_ = p[0].view; look = first; g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 1, look); QUAKE_THING(0);
        /* the scene and its depth are kept as they were, as much of them as the broken ground takes */
        if (land[2] > land[0]) {
            tmfx_state(pic, see, D3D12_RESOURCE_STATE_COPY_SOURCE); tmfx_state(copy, see, D3D12_RESOURCE_STATE_COPY_DEST); tmfx_state(g_quake.z, QUAKE_TEXT, draw);
            { D3D12_TEXTURE_COPY_LOCATION d = {0}, s = {0}; d.pResource = copy; s.pResource = pic; d.Type = s.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; const D3D12_BOX b = { (UINT)land[0], (UINT)land[1], 0, (UINT)land[2] < w ? (UINT)land[2] : w, (UINT)land[3] < h ? (UINT)land[3] : h, 1 }; if (b.right > b.left && b.bottom > b.top) g.list->lpVtbl->CopyTextureRegion(g.list, &d, b.left, b.top, 0, &s, &b); }
            tmfx_state(copy, D3D12_RESOURCE_STATE_COPY_DEST, QUAKE_TEXT); tmfx_state(pic, D3D12_RESOURCE_STATE_COPY_SOURCE, draw); QUAKE_TO(1, &kept, NULL); storm_port(all, 1); storm_rect(land, 1); QUAKE_DRAW(QKD_KEEP, 3, 1); tmfx_state(g_quake.z, draw, QUAKE_TEXT);
            /* what colour the ground has there */
            int asked = 0; for (int i = 0; i < nx; i++) if (p[i].fresh[1] > 0) { if (!asked++) { tmfx_state(g_quake.dye, QUAKE_TEXT, draw); QUAKE_TO(1, &dye, NULL); } const float one[4] = { p[i].fresh[0], 0, p[i].fresh[0] + 1, 1 + QUAKE_WAY }; storm_port(one, 1); storm_rect(one, 1); QUAKE_THING(i); QUAKE_DRAW(QKD_FRESH, 3, 1); } if (asked) tmfx_state(g_quake.dye, draw, QUAKE_TEXT);
        } else { tmfx_state(copy, see, QUAKE_TEXT); tmfx_state(pic, see, draw); }
        /* from the sun: once for all views */
        { int asked = 0; for (int i = 0; i < nx; i++) if (tile[i] >= 0 && !(lit >> tile[i] & 1u)) {
            lit |= 1u << tile[i]; const float t[4] = { p[i].tile[0] * QUAKE_SUN_W, p[i].tile[1] * QUAKE_SUN_H, (p[i].tile[0] + p[i].tile[2]) * QUAKE_SUN_W, (p[i].tile[1] + p[i].tile[3]) * QUAKE_SUN_H }; const D3D12_RECT c = { (LONG)t[0], (LONG)(t[1] + .5f), (LONG)t[2], (LONG)(t[3] + .5f) };
            if (!asked++) { tmfx_state(g_quake.sun, see, deep); QUAKE_TO(0, NULL, &sun); } g.list->lpVtbl->ClearDepthStencilView(g.list, sun, D3D12_CLEAR_FLAG_DEPTH, 1, 0, 1, &c); storm_port(t, 1); storm_rect(t, 1); QUAKE_THING(i); QUAKE_DRAW(QKD_SUN_SLAB, QUAKE_KIT(&p[i]), 1); QUAKE_DRAW(QKD_SUN_STONE, 60, QUAKE_STONES); } if (asked) tmfx_state(g_quake.sun, deep, see); }
        /* the ground, then what stands on it, into the title's depth */
        tmfx_state(depth, see, deep); QUAKE_TO(1, &to, &dsv); storm_port(all, 1); for (int i = 0; i < nx; i++) if (r[i].ground[2] > r[i].ground[0]) { QUAKE_THING(i); storm_rect(r[i].ground, 1); QUAKE_DRAW(QKD_GROUND, 3, 1); }
        storm_port(see_, 1); storm_rect(see_, 1); for (int i = 0; i < nx; i++) if (p[i].life[1] > 0) { QUAKE_THING(i); QUAKE_DRAW(QKD_SLAB, QUAKE_KIT(&p[i]), 1); QUAKE_DRAW(QKD_STONE, 60, QUAKE_STONES); }
        tmfx_state(depth, deep, see); tmfx_state(copy, QUAKE_TEXT, see);
        /* dust into the small picture, that over the scene; sparks */
        if (dusts) {
            tmfx_state(g_quake.t[0], see, draw); tmfx_state(g_quake.t[1], see, draw); QUAKE_TO(2, small_, NULL); storm_port(all, shrunk); storm_rect(on, shrunk); QUAKE_THING(0); QUAKE_DRAW(QKD_EMPTY, 3, 1); for (int i = 0; i < nx; i++) if (r[i].dust[2] > r[i].dust[0]) { QUAKE_THING(i); storm_rect(r[i].dust, shrunk); QUAKE_DRAW(QKD_DUST, 3, 1); }
            tmfx_state(g_quake.t[0], draw, see); tmfx_state(g_quake.t[1], draw, see); tmfx_state(g_quake.t[2], see, draw); QUAKE_TO(1, &soft_, NULL); storm_rect(on, shrunk); QUAKE_THING(0); QUAKE_DRAW(QKD_SOFT, 3, 1); tmfx_state(g_quake.t[2], draw, see);
            look = soft; g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 1, look); QUAKE_TO(1, &to, NULL); storm_port(all, 1); storm_rect(on, 1); QUAKE_DRAW(QKD_OVER, 3, 1);
        } else QUAKE_TO(1, &to, NULL);
        storm_port(see_, 1); storm_rect(see_, 1); for (int i = 0; i < nx; i++) if (r[i].sparks) { QUAKE_THING(i); QUAKE_DRAW(QKD_SPARK, 6, QUAKE_SPARKS); }
        tmfx_state(pic, draw, see);
        /* an upscaler has to know where something is that it knows no motion of */
        if (cover && ups_cover(g.list, &over)) {
            QUAKE_TO(1, &over, NULL); storm_port(all, 1); if (dusts) { QUAKE_THING(0); storm_rect(on, 1); QUAKE_DRAW(QKD_COVER, 3, 1); } storm_port(see_, 1); storm_rect(see_, 1);
            for (int i = 0; i < nx; i++) if (p[i].life[1] > 0 && (p[i].what[3] < 3 || (p[i].life[0] > 0 && p[i].life[0] < 1))) { QUAKE_THING(i); QUAKE_DRAW(QKD_COVER_SLAB, QUAKE_KIT(&p[i]), 1); QUAKE_DRAW(QKD_COVER_STONE, 60, QUAKE_STONES); } ups_cover_done(g.list);
        }
    }
    if (g_gp.on > 0) {      /* what it costs, with LD_GPU_PASSES (as ld_storm_draw) */
        static double sum, most; static u32 k; LARGE_INTEGER c1, hz; QueryPerformanceCounter(&c1); QueryPerformanceFrequency(&hz); const double ms = 1e3 * (double)(c1.QuadPart - c0.QuadPart) / (double)hz.QuadPart; sum += ms; if (ms > most) most = ms;
        if (++k == 120u) {
            float u[240]; const u32 m = g_gp.n_quake < 240u ? g_gp.n_quake : 240u; for (u32 i = 0; i < m; i++) { u32 b = i; for (; b > 0 && u[b - 1u] > g_gp.quake[i]; b--) u[b] = u[b - 1u]; u[b] = g_gp.quake[i]; }
            fprintf(stderr, "[quake] frame %u: %.3f ms a frame to put it on the card's list, longest %.3f; the card needs at most %.2f ms in a quarter of the frames, %.2f in half of them, %.2f in nine of ten (%u frames, %d blows and %d cracks now)\n", g_ld_frames, sum / k, most, m ? u[m / 4u] : 0.f, m ? u[m / 2u] : 0.f, m ? u[m * 9u / 10u] : 0.f, m, a.n, a.m); sum = most = 0; k = 0; g_gp.n_quake = 0;
        }
    }
#undef QUAKE_DRAW
#undef QUAKE_THING
#undef QUAKE_TO
#undef QUAKE_KIT
}
#endif
