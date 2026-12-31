// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * rsx_five_draw.h: how the forms of rsx_five.h are drawn: rings that run through the road, cuts, strands, ghosts, broods. Part of rsx_live_draw.c, behind rsx_mark.h; the camera, the light and the small helpers are those of rsx_storm.h.
 *
 * The title's hooks say for each of its frames what there is (rsx_live_draw_five). rsx_five_params.h makes numbers of it and a list of what is drawn where, in which order; the same list draws them on the bench (tools/five). The finishing chain draws
 * them into the light of the scene, behind motion blur and the title's particles, before glow and tone curve, for every player's view. The shaders: rsx_five.hlsl.
 *
 *   LD_FIVE=0             none of this is made; rsx_live_draw_five says so, and the title's hooks use particles
 *   LD_FIVE_HLSL=<file>   for tests: the shaders out of this file, again whenever it has changed
 *   LD_FIVE_TEST=<file>   for tests: act=bass at=40,0 ...: before the camera, without the cars (rsx_five_test.h; the other words: rsx_hell_test.h)
 */
#ifndef RSX_FIVE_DRAW_H
#define RSX_FIVE_DRAW_H
#include "rsx_five_params.h"
#include "rsx_five_hlsl.h"
#include "rsx_five_test.h"

enum { FIVE_SETS = 8, FIVE_FRAMES = 8, FIVE_VIEW = (sizeof(five_view) + 255) & ~255, FIVE_ALL = (sizeof(five_all) + 255) & ~255, FIVE_ONE = FIVE_VIEW + FIVE_ALL, FIVE_WHO = 64, FIVE_SRVS = 10, FIVE_OLD = 12, FIVE_LEVELS = 6 };
#define FIVE_MARK 0xE00000A0u          /* its passes in LD_GPU_PASSES: from here on, 32 of them */
#define FIVE_TEXT (D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE)
typedef char five_same[offsetof(five_view, disp) == offsetof(storm_params, foot) && (int)FV_ENTRIES == (int)LD_FIVE_SHADERS && (int)FD_PSOS <= 32 && sizeof(five_all) <= 65536 ? 1 : -1];      /* storm_view fills what stands before disp */

typedef struct { u32 frame, used; rsx_five f; } five_set;
static SRWLOCK g_five_lock = SRWLOCK_INIT; static five_set g_five_set[FIVE_SETS]; static u32 g_five_put;
static struct {
    volatile LONG state;                 /* 0 nobody has asked, 1 being made, 2 there, 3 there will be none */
    ID3D12RootSignature* rs; ID3D12PipelineState* pso[FD_PSOS];
    ID3D12Resource *noise, *plates, *mesh, *fog, *from, *cb; u8* cb_map; u32 at, filled; D3D12_PLACED_SUBRESOURCE_FOOTPRINT noise_fp[5], plates_fp[FIVE_LEVELS], fog_fp[1]; UINT64 mesh_at;
    ID3D12Resource* t[4]; u32 w, h;      /* the small picture: light and cover; how far away what is behind it is and what is drawn there; the first smoothed; the ground round the rings */
    ID3D12Resource* deep; u32 deep_w, deep_h; ID3D12DescriptorHeap* dsv;      /* the ghosts' own depth, as large as the scene */
    ID3D12DescriptorHeap* rtv; UINT step; volatile u32 seen; u32 turned;
} g_five;
static HRESULT ld_five_shader(int i, ID3DBlob** out, ID3DBlob** err) { if (i >= (int)FV_ENTRIES) return S_FALSE; return ld_compile(g_five_hlsl, sizeof g_five_hlsl - 1u, "five", NULL, NULL, g_five_entry[i], g_five_entry[i][0] == 'v' ? "vs_5_0" : "ps_5_0", 0, 0, out, err); }      /* for ld_own_shader; S_FALSE = no more */
static int five_pipelines(ID3D12PipelineState** out, const char* text, size_t n)
{
    for (int i = 0; i < FD_PSOS; i++) {
        ID3DBlob *vs = NULL, *ps = NULL, *err = NULL; HRESULT hr = ld_compile(text, n, "five", NULL, NULL, g_five_way[i].vs, "vs_5_0", 0, 0, &vs, &err); if (SUCCEEDED(hr)) hr = ld_compile(text, n, "five", NULL, NULL, g_five_way[i].ps, "ps_5_0", 0, 0, &ps, &err);
        if (SUCCEEDED(hr)) {
            const int k = g_five_way[i].kind, small_ = k == FK_NEW || k == FK_SMALL; D3D12_GRAPHICS_PIPELINE_STATE_DESC p = {0}; D3D12_RENDER_TARGET_BLEND_DESC* const b = &p.BlendState.RenderTarget[0];
            p.pRootSignature = g_five.rs; p.VS.pShaderBytecode = vs->lpVtbl->GetBufferPointer(vs); p.VS.BytecodeLength = vs->lpVtbl->GetBufferSize(vs); p.PS.pShaderBytecode = ps->lpVtbl->GetBufferPointer(ps); p.PS.BytecodeLength = ps->lpVtbl->GetBufferSize(ps);
            b->RenderTargetWriteMask = small_ || k == FK_COVER || k == FK_SOFT || k == FK_PLAIN ? D3D12_COLOR_WRITE_ENABLE_ALL : 7; if (small_) { p.BlendState.IndependentBlendEnable = TRUE; p.BlendState.RenderTarget[1].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; }
            if (k == FK_LAY || k == FK_BOX || k == FK_SMALL || k == FK_OVER || k == FK_ROPE || k == FK_THIN || k == FK_ADD || k == FK_COVER) { const int lay = k == FK_SMALL || k == FK_OVER || k == FK_ROPE || k == FK_THIN; b->BlendEnable = TRUE; b->SrcBlend = b->SrcBlendAlpha = D3D12_BLEND_ONE; b->DestBlend = lay ? D3D12_BLEND_INV_SRC_ALPHA : k == FK_LAY || k == FK_BOX ? D3D12_BLEND_SRC1_COLOR : D3D12_BLEND_ONE; b->DestBlendAlpha = lay ? D3D12_BLEND_INV_SRC_ALPHA : D3D12_BLEND_ONE; b->BlendOp = b->BlendOpAlpha = k == FK_COVER ? D3D12_BLEND_OP_MAX : D3D12_BLEND_OP_ADD; }
            p.SampleMask = ~0u; p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; p.RasterizerState.DepthClipEnable = TRUE;
            if (k == FK_BODY || k == FK_ROPE || k == FK_DEEP || k == FK_THIN) { p.DepthStencilState.DepthEnable = TRUE; p.DepthStencilState.DepthWriteMask = k == FK_THIN ? D3D12_DEPTH_WRITE_MASK_ZERO : D3D12_DEPTH_WRITE_MASK_ALL; p.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL; p.DSVFormat = k == FK_DEEP || k == FK_THIN ? DXGI_FORMAT_D32_FLOAT : DXGI_FORMAT_D32_FLOAT_S8X24_UINT; }
            p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; p.NumRenderTargets = small_ ? 2 : k == FK_DEEP ? 0 : 1; p.RTVFormats[0] = k == FK_DEEP ? DXGI_FORMAT_UNKNOWN : k == FK_COVER ? DXGI_FORMAT_R8_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT; if (small_) p.RTVFormats[1] = DXGI_FORMAT_R16G16_FLOAT; p.SampleDesc.Count = 1;
            hr = g.dev->lpVtbl->CreateGraphicsPipelineState(g.dev, &p, &IID_ID3D12PipelineState, (void**)&out[i]);
        }
        if (FAILED(hr)) fprintf(stderr, "[five] %s, %s: hr=0x%08lX %s\n", g_five_way[i].vs, g_five_way[i].ps, (unsigned long)hr, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "");
        if (vs) vs->lpVtbl->Release(vs); if (ps) ps->lpVtbl->Release(ps); if (err) err->lpVtbl->Release(err); if (FAILED(hr)) { for (int k = 0; k < i; k++) TMFX_DROP(out[k]); return 0; }
    }
    return 1;
}
static ID3D12Resource* five_picture(DXGI_FORMAT fmt, u32 w, u32 h, u32 mips, D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state)
{
    ID3D12Resource* o = NULL; D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = (UINT16)mips; d.Format = fmt; d.SampleDesc.Count = 1; d.Flags = flags;
    return SUCCEEDED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, state, NULL, &IID_ID3D12Resource, (void**)&o)) ? o : NULL;
}
static D3D12_CPU_DESCRIPTOR_HANDLE five_rtv(int i) { D3D12_CPU_DESCRIPTOR_HANDLE h; g_five.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_five.rtv, &h); h.ptr += (SIZE_T)i * g_five.step; return h; }
static int five_targets(u32 w, u32 h)      /* at least this size */
{
    if (g_five.t[0] && g_five.w >= w && g_five.h >= h) return 1; if (w < g_five.w) w = g_five.w; if (h < g_five.h) h = g_five.h; ID3D12Resource* t[3] = {0};
    for (int i = 0; i < 3; i++) if (!(t[i] = five_picture(i == 1 ? DXGI_FORMAT_R16G16_FLOAT : DXGI_FORMAT_R16G16B16A16_FLOAT, w, h, 1, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE))) { for (int k = 0; k < i; k++) TMFX_DROP(t[k]); return 0; }
    if (g_five.t[0]) { ld_replay_drain(); for (int i = 0; i < 3; i++) retire_texture(g_five.t[i]); } g_five.w = w; g_five.h = h; for (int i = 0; i < 3; i++) { g_five.t[i] = t[i]; g.dev->lpVtbl->CreateRenderTargetView(g.dev, t[i], NULL, five_rtv(i)); } return 1;
}
static int five_deep(u32 w, u32 h)      /* exactly this size: the scene is drawn against it */
{
    if (g_five.deep && g_five.deep_w == w && g_five.deep_h == h) return 1; ID3D12Resource* o = NULL; D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = DXGI_FORMAT_R32_TYPELESS; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
    D3D12_CLEAR_VALUE one = {0}; one.Format = DXGI_FORMAT_D32_FLOAT; one.DepthStencil.Depth = 1; if (FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, FIVE_TEXT, &one, &IID_ID3D12Resource, (void**)&o))) return 0;
    if (g_five.deep) { ld_replay_drain(); retire_texture(g_five.deep); } g_five.deep = o; g_five.deep_w = w; g_five.deep_h = h; D3D12_DEPTH_STENCIL_VIEW_DESC v = {0}; v.Format = DXGI_FORMAT_D32_FLOAT; v.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D; D3D12_CPU_DESCRIPTOR_HANDLE c; g_five.dsv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_five.dsv, &c); g.dev->lpVtbl->CreateDepthStencilView(g.dev, o, &v, c); return 1;
}
static DWORD WINAPI five_make_all(void* none_)
{
    (void)none_; int ok = 0; const ULONGLONG t0 = GetTickCount64(); u8 *a = NULL, *b = NULL, *m = NULL; ID3DBlob *sig = NULL, *err = NULL;
    {
        D3D12_DESCRIPTOR_RANGE r = {0}; r.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r.NumDescriptors = FIVE_SRVS; D3D12_ROOT_PARAMETER rp[4] = {0}; for (UINT i = 0; i < 3u; i++) { rp[i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; rp[i].Descriptor.ShaderRegister = i; } rp[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[3].DescriptorTable.NumDescriptorRanges = 1; rp[3].DescriptorTable.pDescriptorRanges = &r;
        D3D12_STATIC_SAMPLER_DESC sm[3] = {0}; for (int i = 0; i < 3; i++) { sm[i].Filter = i == 2 ? D3D12_FILTER_MIN_MAG_MIP_POINT : D3D12_FILTER_MIN_MAG_MIP_LINEAR; sm[i].AddressU = sm[i].AddressV = sm[i].AddressW = i == 1 ? D3D12_TEXTURE_ADDRESS_MODE_CLAMP : D3D12_TEXTURE_ADDRESS_MODE_WRAP; sm[i].MaxLOD = D3D12_FLOAT32_MAX; sm[i].ShaderRegister = (UINT)i; sm[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL; }
        D3D12_ROOT_SIGNATURE_DESC rd = {0}; rd.NumParameters = 4; rd.pParameters = rp; rd.NumStaticSamplers = 3; rd.pStaticSamplers = sm;
        if (FAILED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err)) || FAILED(g.dev->lpVtbl->CreateRootSignature(g.dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&g_five.rs))) goto end;
        D3D12_DESCRIPTOR_HEAP_DESC hd = {0}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 4; if (FAILED(g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_five.rtv))) goto end; g_five.step = g.dev->lpVtbl->GetDescriptorHandleIncrementSize(g.dev, D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
        hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV; hd.NumDescriptors = 1; if (FAILED(g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_five.dsv))) goto end;
    }
    if (!five_pipelines(g_five.pso, g_five_hlsl, sizeof g_five_hlsl - 1u) || !five_targets((LD_PXA(1280u, ld_scale_out()) + 1u) / 2u, (LD_PX(704u, ld_scale_out()) + 1u) / 2u) || !five_deep(LD_PXA(1280u, ld_scale_out()), LD_PX(704u, ld_scale_out()))) goto end;
    if (!(g_five.t[3] = five_picture(DXGI_FORMAT_R16G16B16A16_FLOAT, FV_GROUND_W, FV_GROUND_H, 1, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, FIVE_TEXT))) goto end; g.dev->lpVtbl->CreateRenderTargetView(g.dev, g_five.t[3], NULL, five_rtv(3));
    {
        UINT64 at = 0; const D3D12_RANGE none = {0}; g_five.noise = hell_map(DXGI_FORMAT_R8G8B8A8_UNORM, STORM_NOISE, STORM_NOISE, STORM_NOISE, 5, &at, g_five.noise_fp); g_five.plates = five_picture(DXGI_FORMAT_R8G8B8A8_UNORM, FV_PLATES, FV_PLATES, FIVE_LEVELS, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST); if (!g_five.noise || !g_five.plates) goto end;
        { D3D12_RESOURCE_DESC d; UINT64 bytes = 0; g_five.plates->lpVtbl->GetDesc(g_five.plates, &d); g.dev->lpVtbl->GetCopyableFootprints(g.dev, &d, 0, FIVE_LEVELS, at, g_five.plates_fp, NULL, NULL, &bytes); at = (at + bytes + 511u) & ~(UINT64)511u; }      /* 512: where a picture in a buffer may begin. Windows 10 refuses the whole list otherwise (until 1.1.8: a standing picture for as long as one of these effects was there) */
        g_five.fog = hell_map(DXGI_FORMAT_R8_UNORM, FV_VX, FV_VY, FV_VZ, 1, &at, g_five.fog_fp); g_five.mesh_at = (at + 255u) & ~255ull; at = g_five.mesh_at + sizeof g_five_mesh; { D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = sizeof g_five_mesh; d.Height = d.DepthOrArraySize = d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; if (FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void**)&g_five.mesh))) goto end; } if (!g_five.fog) goto end;
        g_five.from = storm_buffer(at, D3D12_HEAP_TYPE_UPLOAD); g_five.cb = storm_buffer((UINT64)FIVE_WHO * 256u + (UINT64)FIVE_FRAMES * 4u * FIVE_ONE, D3D12_HEAP_TYPE_UPLOAD); a = (u8*)malloc(STORM_NOISE * STORM_NOISE * STORM_NOISE * 4u); b = (u8*)malloc((size_t)FV_PLATES * FV_PLATES * 4u);
        if (!a || !b || !g_five.from || !g_five.cb || !storm_noise(a, STORM_NOISE) || !five_plates(b, FV_PLATES) || FAILED(g_five.cb->lpVtbl->Map(g_five.cb, 0, &none, (void**)&g_five.cb_map)) || FAILED(g_five.from->lpVtbl->Map(g_five.from, 0, &none, (void**)&m))) goto end;
        for (u32 l = 0, s = STORM_NOISE; l < 5u; l++, s /= 2u) {      /* as storm_make: the noise and its smaller levels */
            const D3D12_PLACED_SUBRESOURCE_FOOTPRINT* const fp = &g_five.noise_fp[l]; for (u32 z = 0; z < s; z++) for (u32 y = 0; y < s; y++) memcpy(m + fp->Offset + (size_t)fp->Footprint.RowPitch * (y + s * z), a + (y + s * z) * s * 4u, s * 4u);
            for (u32 z = 0; z < s / 2u; z++) for (u32 y = 0; y < s / 2u; y++) for (u32 x = 0; x < s / 2u; x++) for (u32 c = 0; c < 4u; c++) { u32 q = 4; for (u32 j = 0; j < 8u; j++) q += a[((2u * x + (j & 1u)) + s * ((2u * y + (j >> 1 & 1u)) + s * (2u * z + (j >> 2)))) * 4u + c]; a[(x + s / 2u * (y + s / 2u * z)) * 4u + c] = (u8)(q / 8u); }
        }
        for (u32 l = 0, s = FV_PLATES; l < FIVE_LEVELS; l++, s /= 2u) { const D3D12_PLACED_SUBRESOURCE_FOOTPRINT* const fp = &g_five.plates_fp[l]; for (u32 y = 0; y < s; y++) memcpy(m + fp->Offset + (size_t)fp->Footprint.RowPitch * y, b + (size_t)y * s * 4u, s * 4u); for (u32 y = 0; y < s / 2u; y++) for (u32 x = 0; x < s / 2u; x++) for (u32 c = 0; c < 4u; c++) { const u8* const q = b + ((size_t)y * 2u * s + x * 2u) * 4u + c; const u32 v = (u32)q[0] + q[4] + q[s * 4u] + q[s * 4u + 4u]; b[((size_t)y * (s / 2u) + x) * 4u + c] = (u8)((v + 2u) / 4u); } }
        if (!five_fog(b)) goto end; for (u32 z = 0; z < FV_VZ; z++) for (u32 y = 0; y < FV_VY; y++) memcpy(m + g_five.fog_fp[0].Offset + (size_t)g_five.fog_fp[0].Footprint.RowPitch * (y + FV_VY * z), b + (size_t)FV_VX * (y + FV_VY * z), FV_VX); memcpy(m + g_five.mesh_at, g_five_mesh, sizeof g_five_mesh);
        for (u32 i = 0; i < FIVE_WHO; i++) { const float k[4] = { (float)i, 0, 0, 0 }; memcpy(g_five.cb_map + i * 256u, k, sizeof k); } g_five.from->lpVtbl->Unmap(g_five.from, 0, NULL); ok = 1;
    }
end:
    free(a); free(b); if (sig) sig->lpVtbl->Release(sig); if (err) err->lpVtbl->Release(err); fprintf(stderr, ok ? "[five] rings, cuts, strands, ghosts and broods made in %llu ms\n" : "[five] the card's driver refuses something: particles instead (%llu ms)\n", (unsigned long long)(GetTickCount64() - t0)); InterlockedExchange(&g_five.state, ok ? 2 : 3); return 0;
}
void rsx_live_draw_five_prepare(void)
{
    const int off = hell_off("LD_FIVE"); if (!g.ready || !rsx_live_draw_tm_gpufx() || InterlockedCompareExchange(&g_five.state, off ? 3 : 1, 0) != 0 || off) return;
    const HANDLE t = CreateThread(NULL, 0, five_make_all, NULL, 0, NULL); if (t) { SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(t); } else InterlockedExchange(&g_five.state, 3);
}
/* ---- the title's word, frame by frame ---- */
static int five_good(const rsx_five* f)      /* a number that is none would eat the picture */
{
#define FIVE_BAD(v, n) !hell_good(v, n)
    for (int i = 0; i < f->rings; i++) if (FIVE_BAD(f->ring[i].at, 14)) return 0; for (int i = 0; i < f->cuts; i++) if (f->cut[i].n > 24 || FIVE_BAD(f->cut[i].path[0], 3 * (f->cut[i].n > 0 ? f->cut[i].n : 0)) || FIVE_BAD(&f->cut[i].width, 2)) return 0;
    for (int i = 0; i < f->strands; i++) if (FIVE_BAD(f->strand[i].a, 11) || FIVE_BAD(&f->strand[i].glow, 2)) return 0; for (int i = 0; i < f->ghosts; i++) if (FIVE_BAD(f->ghost[i].at, 15)) return 0; for (int i = 0; i < f->swarms; i++) if (FIVE_BAD(f->swarm[i].at, 21) || FIVE_BAD(&f->swarm[i].big, 3)) return 0;
    for (int i = 0; i < f->columns; i++) if (FIVE_BAD(f->column[i].at, 10)) return 0; for (int i = 0; i < f->coats; i++) if (FIVE_BAD(f->coat[i].at, 14)) return 0; return 1;
#undef FIVE_BAD
}
int rsx_live_draw_five(uint32_t frame, const rsx_five* f)
{
    AcquireSRWLockExclusive(&g_five_lock); u32 q = 0; while (q < FIVE_SETS && !(g_five_set[q].used && g_five_set[q].frame == frame)) q++; if (q == FIVE_SETS) q = g_five_put++ % FIVE_SETS; five_set* const o = &g_five_set[q]; o->frame = frame; o->used = 1; o->f = *f;
    if (o->f.rings > RSX_FIVE_RINGS) o->f.rings = RSX_FIVE_RINGS; if (o->f.cuts > RSX_FIVE_CUTS) o->f.cuts = RSX_FIVE_CUTS; if (o->f.strands > RSX_FIVE_STRANDS) o->f.strands = RSX_FIVE_STRANDS; if (o->f.ghosts > RSX_FIVE_GHOSTS) o->f.ghosts = RSX_FIVE_GHOSTS; if (o->f.swarms > RSX_FIVE_SWARMS) o->f.swarms = RSX_FIVE_SWARMS; if (o->f.columns < 0 || o->f.columns > RSX_FIVE_COLUMNS) o->f.columns = o->f.columns < 0 ? 0 : RSX_FIVE_COLUMNS; if (o->f.coats < 0 || o->f.coats > RSX_FIVE_COATS) o->f.coats = o->f.coats < 0 ? 0 : RSX_FIVE_COATS;
    if (!five_good(&o->f)) { static u32 said; if (PS3_LOG_FIRST(said, 4)) fprintf(stderr, "[five] frame %u: a number that is none came from the hooks; nothing is drawn of this frame\n", frame); o->f.rings = o->f.cuts = o->f.strands = o->f.ghosts = o->f.swarms = o->f.columns = o->f.coats = 0; }
    ReleaseSRWLockExclusive(&g_five_lock); return g_five.state == 2 && !hell_off("LD_FIVE") && g_ld_frames - g_five.seen < 30u && rsx_live_draw_tm_gpufx();
}
static hell_words g_fvt = { NULL, 0, 0, { 0 }, { 0 }, -1 };
static void five_test(rsx_five* f, u32 want)
{
    if (!hell_words_now(&g_fvt, "LD_FIVE_TEST", want)) return; const hell_words* const w = &g_fvt; five_stage s; memset(&s, 0, sizeof s); memcpy(s.eye, w->eye, 12); memcpy(s.f, w->f, 8); s.ground = hw(w, "z", 0, w->eye[2] + hw(w, "ground", 0, -6.5f)); if (hw(w, "way", 0, 9) < 5) { s.eye[0] = hw(w, "org", 0, 0); s.eye[1] = hw(w, "org", 1, 0); s.f[0] = hw(w, "way", 0, 1); s.f[1] = hw(w, "way", 1, 0); }      /* org=x,y way=x,y: a place of the world and a way instead of the camera's */ s.at[0] = hw(w, "at", 0, 40); s.at[1] = hw(w, "at", 1, 0); s.hill[0] = hw(w, "hill", 0, 0); s.hill[1] = hw(w, "hill", 1, 0); for (int i = 0; i < 7; i++) s.car[i] = hw(w, "car", i, 0);      /* car=ahead,right,degrees,height of its middle,half its width,length,height */
    const char* p = strstr(w->text, "act="); while (p) { char a[16]; int n = 0; for (p += 4; *p > ' ' && n < 15; p++) a[n++] = *p; a[n] = 0; five_act(f, a, w->now, &s); p = strstr(p, "act="); }      /* several act= words: all of them at once */
}
static int five_there(void) { static int off = -1; if (off < 0) { off = hell_off("LD_FIVE"); if (hell_test_on("LD_FIVE_TEST")) rsx_live_draw_five_prepare(); } return g_five.state == 2 && !off; }

/* ---- a frame ---- */
static void five_fill(void)      /* the patterns to the card, once, and again after a lost frame */
{
    const int again = g_five.filled != 0; g_five.filled = (u32)g_lost.n + 1u; ID3D12Resource* const all[4] = { g_five.noise, g_five.plates, g_five.fog, g_five.mesh }; if (again) for (int i = 0; i < 4; i++) tmfx_state(all[i], FIVE_TEXT, D3D12_RESOURCE_STATE_COPY_DEST);
    for (u32 i = 0; i < 6u + FIVE_LEVELS; i++) { const int f = i == 5u + FIVE_LEVELS; D3D12_TEXTURE_COPY_LOCATION to = {0}, from = {0}; to.pResource = f ? g_five.fog : i < 5u ? g_five.noise : g_five.plates; to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; to.SubresourceIndex = f ? 0 : i < 5u ? i : i - 5u; from.pResource = g_five.from; from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; from.PlacedFootprint = f ? g_five.fog_fp[0] : i < 5u ? g_five.noise_fp[i] : g_five.plates_fp[i - 5u]; g.list->lpVtbl->CopyTextureRegion(g.list, &to, 0, 0, 0, &from, NULL); }
    g.list->lpVtbl->CopyBufferRegion(g.list, g_five.mesh, 0, g_five.from, g_five.mesh_at, sizeof g_five_mesh); for (int i = 0; i < 4; i++) tmfx_state(all[i], D3D12_RESOURCE_STATE_COPY_DEST, FIVE_TEXT);
}
static void five_srv(u32 at, ID3D12Resource* depth, ID3D12Resource* small_, ID3D12Resource* scene)      /* the table at `at` of the ring: t0 .. t9 */
{
    D3D12_CPU_DESCRIPTOR_HANDLE ch; tmfx.srv->lpVtbl->GetCPUDescriptorHandleForHeapStart(tmfx.srv, &ch); ch.ptr += (SIZE_T)at * tmfx.srv_step; ID3D12Resource* const in[FIVE_SRVS] = { g_five.noise, depth, small_, g_five.t[1], scene, g_five.t[3], g_five.plates, g_five.mesh, g_five.deep, g_five.fog };
    D3D12_SHADER_RESOURCE_VIEW_DESC zd = {0}; zd.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; zd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; zd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; zd.Texture2D.MipLevels = 1; D3D12_SHADER_RESOURCE_VIEW_DESC dd = zd, md = {0}; dd.Format = DXGI_FORMAT_R32_FLOAT; md.Format = DXGI_FORMAT_R32_UINT; md.ViewDimension = D3D12_SRV_DIMENSION_BUFFER; md.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; md.Buffer.NumElements = FV_GHOST * 2;
    for (int i = 0; i < FIVE_SRVS; i++, ch.ptr += tmfx.srv_step) g.dev->lpVtbl->CreateShaderResourceView(g.dev, in[i], i == 1 ? &zd : i == 7 ? &md : i == 8 ? &dd : NULL, ch);
}
typedef struct { D3D12_GPU_VIRTUAL_ADDRESS cb, view, all; D3D12_GPU_DESCRIPTOR_HANDLE look; } five_run;
static void five_draw(const five_run* o, int pso, int who, u32 verts, u32 times)      /* whose numbers and which pictures: all again behind each pipeline (rsx_numbers.h) */
{
    if (g_gp.on > 0) ld_gp_mark(FIVE_MARK + (u32)pso); g.list->lpVtbl->SetPipelineState(g.list, g_five.pso[pso]); g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 0, o->view); g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 1, o->all); g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 2, o->cb + (UINT64)(u32)who * 256u); g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 3, o->look); g.list->lpVtbl->DrawInstanced(g.list, verts, times, 0, 0);
}
/* All of this frame into the scene (tmfx.t[scene], readable), whose depth is g.zdepths[zslot] (readable). cover: the particles have been laid over it, the upscaler has their cover. */
static void ld_five_draw(int scene, u32 zslot, const ld_tm_view* view, u32 nv, u32 q, int cover)
{
    g_five.seen = g_ld_frames; const u32 want = rsx_upscale_frame(); static rsx_five f; u32 old = FIVE_OLD; f.rings = f.cuts = f.strands = f.ghosts = f.swarms = f.columns = f.coats = 0; AcquireSRWLockShared(&g_five_lock); for (u32 k = 0; k < FIVE_SETS; k++) if (g_five_set[k].used && want - g_five_set[k].frame < old) { old = want - g_five_set[k].frame; f = g_five_set[k].f; } ReleaseSRWLockShared(&g_five_lock); five_test(&f, want);
    if (f.rings + f.cuts + f.strands + f.ghosts + f.swarms + f.columns + f.coats <= 0) return; { static u64 when; size_t len = 0; char* const t = g_ld_frames % 30u == 0 ? skull_text("LD_FIVE_HLSL", &len, &when) : NULL; if (t) { ID3D12PipelineState* o[FD_PSOS] = {0}; if (five_pipelines(o, t, len)) { memcpy(g_five.pso, o, sizeof o); fprintf(stderr, "[five] frame %u: shaders from LD_FIVE_HLSL\n", g_ld_frames); } free(t); } }
    LARGE_INTEGER c0; QueryPerformanceCounter(&c0); u32 list = 0; for (u32 k = 0; k < 4u; k++) if (ld_tm_be_u32(TM_VIEWS + k * TM_VIEWS_STEP) == want) list = TM_VIEWS + k * TM_VIEWS_STEP; const u32 w = tmfx.tw[scene], h = tmfx.th[scene]; if (!list || !five_targets((w + 1u) / 2u, (h + 1u) / 2u) || (f.ghosts > 0 && !five_deep(w, h))) return; if (g_five.filled != (u32)g_lost.n + 1u) five_fill();
    ID3D12Resource *const pic = tmfx.t[scene], *const depth = g.zdepths[zslot].tex, *const copy = tmfx.t[TF_FULL0 + TF_FULL1 - scene]; D3D12_CPU_DESCRIPTOR_HANDLE to, over = {0}, rt[4], dsv = dsv_handle(1u + zslot); tmfx.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(tmfx.rtv, &to); to.ptr += (SIZE_T)scene * tmfx.rtv_step; for (int i = 0; i < 4; i++) rt[i] = five_rtv(i);
    const u32 room = tmfx_srv_rooms(2 * FIVE_SRVS); five_srv(room, depth, g_five.t[0], pic); five_srv(room + FIVE_SRVS, depth, g_five.t[2], copy); D3D12_GPU_DESCRIPTOR_HANDLE first, second; tmfx.srv->lpVtbl->GetGPUDescriptorHandleForHeapStart(tmfx.srv, &first); first.ptr += (UINT64)room * tmfx.srv_step; second.ptr = first.ptr + (UINT64)FIVE_SRVS * tmfx.srv_step;      /* the first: the scene itself and the raw small picture; the second: the copy and the smoothed one */
    if (g_five.turned != g_ld_frames) { g_five.turned = g_ld_frames; g_five.at = (g_five.at + 1u) % FIVE_FRAMES; } five_run o; o.cb = g_five.cb->lpVtbl->GetGPUVirtualAddress(g_five.cb); float tint[3]; for (u32 i = 0; i < 3u; i++) tint[i] = ld_tm_be_float(g_tmpa.blk + 44u + 4u * i); LARGE_INTEGER hz; QueryPerformanceFrequency(&hz); const float clock = (float)(fmod((double)c0.QuadPart / (double)hz.QuadPart, 3600.0));
    ld_own_drew(OWN_FIVE); g_ld_bind_epoch++; g.list->lpVtbl->SetDescriptorHeaps(g.list, 1, &tmfx.srv); g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_five.rs); g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
#define FIVE_TO(k, what, z) g.list->lpVtbl->OMSetRenderTargets(g.list, k, what, FALSE, z)
    const D3D12_RESOURCE_STATES see = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, draw = D3D12_RESOURCE_STATE_RENDER_TARGET, deep = D3D12_RESOURCE_STATE_DEPTH_WRITE; tmfx_state(depth, see, FIVE_TEXT);
    for (u32 v = 0; v < nv && v < 4u; v++) {
        storm_params base; memset(&base, 0, sizeof base); storm_view(&base, list, v, &view[v], w, h, q); static five_view S; static five_all A; static five_plan P; memset(&S, 0, sizeof S); memcpy(&S, &base, offsetof(five_view, disp)); S.sunc[3] = S.up[3] = S.dn[3] = S.ry[3] = 0; S.eye[3] = clock; S.pic[3] = (float)(g_ld_frames & 255u); fv_disp(S.disp, ld_tm_be_float(g_tmpa.blk + 0x1D0u + v * 0x20u), tint);
        float had[RSX_FIVE_RINGS]; for (int i = 0; i < f.rings; i++) { had[i] = f.ring[i].strength; if (nv > 1 && f.ring[i].one && f.ring[i].one != (int)v + 1) f.ring[i].strength = 0; }      /* an aim: only its driver's half shows it */
        five_make(&P, &A, &S, &f, clock); for (int i = 0; i < f.rings; i++) f.ring[i].strength = had[i]; if (!P.n) continue; const u32 at = FIVE_WHO * 256u + (g_five.at * 4u + v) * FIVE_ONE; memcpy(g_five.cb_map + at, &S, sizeof S); memcpy(g_five.cb_map + at + FIVE_VIEW, &A, sizeof A); o.view = o.cb + at; o.all = o.view + FIVE_VIEW; const float all[4] = { 0, 0, (float)w, (float)h }, shrunk = 1 / P.grain; int any[FS_STAGES] = {0}; for (int i = 0; i < P.n; i++) any[P.s[i].stage]++;
        D3D12_RESOURCE_STATES ps = see; int copied = 0; if (any[FS_GROUND]) tmfx_state(g_five.t[3], FIVE_TEXT, draw);
        for (int st = 0; st < FS_STAGES; st++) {
            if (!any[st]) continue; o.look = st == FS_GROUND ? first : second; const int over_ = st == FS_COVER; if (over_ && !(cover && ups_cover(g.list, &over))) continue;
            if (st == FS_GROUND) { FIVE_TO(1, &rt[3], NULL); const float room_[4] = { 0, 0, FV_GROUND_W, FV_GROUND_H }; storm_port(room_, 1); }
            else if (st == FS_HEAVE) {      /* the scene as it was before the road heaves, as much of it as that takes */
                tmfx_state(pic, ps, D3D12_RESOURCE_STATE_COPY_SOURCE); tmfx_state(copy, see, D3D12_RESOURCE_STATE_COPY_DEST); D3D12_TEXTURE_COPY_LOCATION d = {0}, s = {0}; d.pResource = copy; s.pResource = pic; d.Type = s.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; const D3D12_BOX b = { (UINT)P.keep[0], (UINT)P.keep[1], 0, (UINT)P.keep[2] < w ? (UINT)P.keep[2] : w, (UINT)P.keep[3] < h ? (UINT)P.keep[3] : h, 1 };
                if (b.right > b.left && b.bottom > b.top) g.list->lpVtbl->CopyTextureRegion(g.list, &d, b.left, b.top, 0, &s, &b); tmfx_state(copy, D3D12_RESOURCE_STATE_COPY_DEST, see); tmfx_state(pic, D3D12_RESOURCE_STATE_COPY_SOURCE, draw); ps = draw; copied = 1; FIVE_TO(1, &to, NULL);
            }
            else if (st == FS_DEEP) { tmfx_state(g_five.deep, FIVE_TEXT, deep); D3D12_CPU_DESCRIPTOR_HANDLE own; g_five.dsv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_five.dsv, &own); for (int i = 0; i < P.n; i++) if (P.s[i].stage == st || P.s[i].pso == FD_FOG) { const float* const c = P.s[i].rect;      /* cleared as far as the fog looks into it, not only where the car is */ const D3D12_RECT part = { (LONG)c[0], (LONG)c[1], (LONG)c[2] < (LONG)w ? (LONG)c[2] : (LONG)w, (LONG)c[3] < (LONG)h ? (LONG)c[3] : (LONG)h }; if (part.right > part.left && part.bottom > part.top) g.list->lpVtbl->ClearDepthStencilView(g.list, own, D3D12_CLEAR_FLAG_DEPTH, 1, 0, 1, &part); } FIVE_TO(0, NULL, &own); }
            else if (st == FS_THIN) { if (ps != draw) { tmfx_state(pic, ps, draw); ps = draw; } D3D12_CPU_DESCRIPTOR_HANDLE own; g_five.dsv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_five.dsv, &own); FIVE_TO(1, &to, &own); }
            else if (st == FS_BODY) { if (ps != draw) { tmfx_state(pic, ps, draw); ps = draw; } tmfx_state(depth, FIVE_TEXT, deep); FIVE_TO(1, &to, &dsv); }
            else if (st == FS_SMALL) { tmfx_state(g_five.t[0], see, draw); tmfx_state(g_five.t[1], see, draw); FIVE_TO(2, rt, NULL); storm_port(all, shrunk); storm_rect(P.small_, shrunk); five_draw(&o, FD_EMPTY, 0, 3, 1); }
            else if (over_) FIVE_TO(1, &over, NULL);
            else { if (ps != draw) { tmfx_state(pic, ps, draw); ps = draw; } FIVE_TO(1, &to, NULL); }
            for (int i = 0; i < P.n; i++) if (P.s[i].stage == st) { const five_step* const s = &P.s[i]; const float k = st == FS_SMALL ? shrunk : 1; if (st != FS_GROUND) storm_port(s->view ? S.view : all, k); storm_rect(s->rect, k); five_draw(&o, s->pso, s->who, s->corners, s->times); }
            if (st == FS_GROUND) tmfx_state(g_five.t[3], draw, FIVE_TEXT); else if (st == FS_BODY) tmfx_state(depth, deep, FIVE_TEXT); else if (st == FS_THIN) tmfx_state(g_five.deep, deep, FIVE_TEXT); else if (over_) ups_cover_done(g.list);
            else if (st == FS_SMALL) {
                tmfx_state(g_five.t[0], draw, see); tmfx_state(g_five.t[1], draw, see); tmfx_state(g_five.t[2], see, draw); FIVE_TO(1, &rt[2], NULL); o.look = first; storm_port(all, shrunk); storm_rect(P.small_, shrunk); five_draw(&o, FD_SOFT, 0, 3, 1); tmfx_state(g_five.t[2], draw, see);
                if (ps != draw) { tmfx_state(pic, ps, draw); ps = draw; } FIVE_TO(1, &to, NULL); o.look = second; storm_port(all, 1); storm_rect(P.small_, 1); five_draw(&o, FD_OVER, 0, 3, 1);
            }
        }
        if (ps != see) tmfx_state(pic, ps, see); (void)copied;
    }
#undef FIVE_TO
    tmfx_state(depth, FIVE_TEXT, see);
    { static double sum[3]; char s[128]; hell_run r; memset(&r, 0, sizeof r); r.c0 = c0; snprintf(s, sizeof s, "; %d rings, %d cuts, %d strands, %d ghosts, %d broods, %d columns, %d coats now", f.rings, f.cuts, f.strands, f.ghosts, f.swarms, f.columns, f.coats); hell_cost("five", &r, g_gp.five, &g_gp.n_five, sum, s); }
}
#endif
