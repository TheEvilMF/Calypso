// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_late_depth.h: what the title draws AFTER the scene and still wants hidden by the world, while the scene is drawn smaller than the picture (an
 * upscaler's QUALITY and below; part of rsx_live_draw.c).
 *
 * Twisted Metal: the shock wave of an explosion (0x5BB8C0, a ball that bends the finished picture) while the camera is outside the ball. It is drawn into the
 * finished picture with the scene's depth buffer bound. That one is smaller than the picture then, and a target larger than its depth buffer is cut off at the
 * buffer's edge, so these draws had no depth buffer at all: the wave of an explosion behind a house went over the house.
 *
 * Here the scene's depth is laid once a frame, when the first such draw comes, into a depth buffer of the picture's size: each pixel takes the depth of the
 * scene's pixel that lies there, with the frame's jitter taken out. For every program, by what the draw asks for, not by its name. Depth such a draw writes
 * stays in it until the frame ends. LD_LATE_DEPTH=0: not tested, as it was. */
static struct { ID3D12Resource* tex; ID3D12PipelineState* pso; ID3D12RootSignature* rs; u32 w, h, frame; int bad; ld_again_t again; } g_late = { .frame = ~0u };
static const char g_late_hlsl[] =
    "cbuffer c : register(b0) { float2 to; float2 off; float2 last; float2 none; };\n"
    "Texture2D<float> z : register(t0);\n"
    "float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }\n"
    "float ps(float4 p : SV_Position) : SV_Depth { return z.Load(int3(clamp(p.xy * to + off, 0, last), 0)); }\n";
static int ld_late_make(void)
{
    if (g_late.pso) return 1;
    if (g_late.bad) return 0;
    g_late.bad = 1;
    D3D12_DESCRIPTOR_RANGE range = {0}; range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; range.NumDescriptors = 1;
    D3D12_ROOT_PARAMETER p[2] = {0};
    p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; p[0].Constants.Num32BitValues = 8;
    p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[1].DescriptorTable.NumDescriptorRanges = 1; p[1].DescriptorTable.pDescriptorRanges = &range;
    p[0].ShaderVisibility = p[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_ROOT_SIGNATURE_DESC rsd = {0}; rsd.NumParameters = 2; rsd.pParameters = p;
    ID3DBlob *sig = NULL, *err = NULL, *vs = NULL, *ps = NULL;
    if (FAILED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err))) { if (err) err->lpVtbl->Release(err); return 0; }
    HRESULT hr = g.dev->lpVtbl->CreateRootSignature(g.dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&g_late.rs);
    sig->lpVtbl->Release(sig); if (FAILED(hr)) { g_late.rs = NULL; return 0; }
    if (SUCCEEDED(ld_compile(g_late_hlsl, sizeof g_late_hlsl - 1u, "late_depth", NULL, NULL, "vs", "vs_5_0", 0, 0, &vs, &err)) &&
        SUCCEEDED(ld_compile(g_late_hlsl, sizeof g_late_hlsl - 1u, "late_depth", NULL, NULL, "ps", "ps_5_0", 0, 0, &ps, &err))) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pd = {0};
        pd.pRootSignature = g_late.rs;
        pd.VS.pShaderBytecode = vs->lpVtbl->GetBufferPointer(vs); pd.VS.BytecodeLength = vs->lpVtbl->GetBufferSize(vs);
        pd.PS.pShaderBytecode = ps->lpVtbl->GetBufferPointer(ps); pd.PS.BytecodeLength = ps->lpVtbl->GetBufferSize(ps);
        pd.SampleMask = ~0u; pd.SampleDesc.Count = 1;
        pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        pd.DepthStencilState.DepthEnable = TRUE; pd.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL; pd.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; pd.DSVFormat = DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
        hr = g.dev->lpVtbl->CreateGraphicsPipelineState(g.dev, &pd, &IID_ID3D12PipelineState, (void**)&g_late.pso);
        if (FAILED(hr)) { g_late.pso = NULL; fprintf(stderr, "[scale] no pipeline for the depth of the picture's size: 0x%08lX\n", (unsigned long)hr); }
    } else fprintf(stderr, "[scale] the depth of the picture's size: %s\n", err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "does not compile");
    if (err) err->lpVtbl->Release(err);
    if (vs) vs->lpVtbl->Release(vs);
    if (ps) ps->lpVtbl->Release(ps);
    return g_late.pso != NULL;
}
/* The scene's depth (zslot as zdepth_get gives it) at the size of the picture s, ready in dsv_handle(LD_LATE_DEPTH); 0: there is none. It binds things of its
 * own: before anything of the draw in hand is bound. */
static int ld_late_depth(u32 zslot, const surface_t* s)
{
    static int on = -1; if (on < 0) { const char* e = getenv("LD_LATE_DEPTH"); on = !(e && e[0] == '0'); }
    if (!on || (g_late.again.n && !ld_again_due(&g_late.again)) || !ld_late_make()) return 0;
    zdepth_t* z = &g.zdepths[zslot - 1u]; const u32 w = LD_PXA(s->w, LD_SQ(s)), h = LD_PX(s->h, LD_SQ(s));
    if (g_late.tex && (g_late.w != w || g_late.h != h)) { retire_texture(g_late.tex); g_late.tex = NULL; }
    if (!g_late.tex) {
        D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC rd = {0}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; rd.Width = w; rd.Height = h; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
        rd.Format = DXGI_FORMAT_D32_FLOAT_S8X24_UINT; rd.SampleDesc.Count = 1; rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
        D3D12_CLEAR_VALUE cv = {0}; cv.Format = rd.Format; cv.DepthStencil.Depth = 1.0f;
        if (FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_DEPTH_WRITE, &cv, &IID_ID3D12Resource, (void**)&g_late.tex))) {
            g_late.tex = NULL; ld_again_failed(&g_late.again, 1000u); return 0; }
        g_late.again.n = 0; g_late.w = w; g_late.h = h; g_late.frame = ~0u;
        ld_replay_drain();                                    /* the view may be in use */
        const D3D12_DEPTH_STENCIL_VIEW_DESC vd = { DXGI_FORMAT_D32_FLOAT_S8X24_UINT, D3D12_DSV_DIMENSION_TEXTURE2D };
        g.dev->lpVtbl->CreateDepthStencilView(g.dev, g_late.tex, &vd, dsv_handle(LD_LATE_DEPTH));
    }
    if (g_late.frame == g_ld_frames) return 1;
    D3D12_GPU_DESCRIPTOR_HANDLE from, to; if (!depth_snapshot_descriptors(zslot - 1u, &from, &to)) return 0;
    const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsv_handle(LD_LATE_DEPTH);
    float gx = 0.0f, gy = 0.0f; ups_offset(&gx, &gy);          /* the scene's pixels lie that much aside, in the title's pixels */
    const float kz = LD_KV(LD_SQ(z)), ka = LD_KA(LD_SQ(z)), k = (float)LD_SV(LD_SQ(z)) / (float)LD_SV(LD_SQ(s));
    const float c[8] = { k, k, gx * ka, gy * kz, (float)LD_PXA(z->w, LD_SQ(z)) - 1.0f, (float)LD_PX(z->h, LD_SQ(z)) - 1.0f, 0.0f, 0.0f };
    if (g_gp.on > 0) ld_gp_mark(0xE00000FDu);
    tmfx_state(z->tex, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    g_ld_bind_epoch++;
    g.list->lpVtbl->ClearDepthStencilView(g.list, dsv, D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL, 1.0f, 0, 0, NULL);
    g.list->lpVtbl->OMSetRenderTargets(g.list, 0, NULL, FALSE, &dsv);
    ID3D12DescriptorHeap* heaps[] = { g.srv_heap, g.smp_heap }; g.list->lpVtbl->SetDescriptorHeaps(g.list, 2, heaps);
    g.list->lpVtbl->SetPipelineState(g.list, g_late.pso);
    g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_late.rs);
    g.list->lpVtbl->SetGraphicsRoot32BitConstants(g.list, 0, 8, c, 0);
    g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 1, from);
    const D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f }; const D3D12_RECT sc = { 0, 0, (LONG)w, (LONG)h };
    g.list->lpVtbl->RSSetViewports(g.list, 1, &vp); g.list->lpVtbl->RSSetScissorRects(g.list, 1, &sc);
    g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    g.list->lpVtbl->DrawInstanced(g.list, 3, 1, 0, 0);
    tmfx_state(z->tex, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
    g_late.frame = g_ld_frames;
    return 1;
}
/* The draw in hand has a depth test: says once for each program what it is (LD_LATE_LOG=1: each time). */
static void ld_late_said(const surface_t* s, int tested, u32 corners)
{
    static u32 seen[32], n; static int all = -1; if (all < 0) all = getenv("LD_LATE_LOG") ? 1 : 0;
    const u32 fp = rsx_dsp_reg(&g.rsx, 0x08E4u); u32 i = 0; while (i < n && seen[i] != fp) i++;
    if (i < n && !all) return;
    if (i == n) { if (n == 32u) return; seen[n++] = fp; }
    fprintf(stderr, "[scale] frame %u: a draw behind the scene that the world hides (target 0x%X, program 0x%X, %u corners, test 0x%X, writes %u, stencil %u, blend %u): %s\n", g_ld_frames, s->offset, fp,
            corners, rsx_dsp_reg(&g.rsx, 0x0A6Cu), rsx_dsp_reg(&g.rsx, 0x0A70u) & 1u, rsx_dsp_reg(&g.rsx, 0x0328u) & 1u, rsx_dsp_reg(&g.rsx, 0x0310u) & 1u, tested ? "tested" : "NOT tested");
}
