// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#ifndef RSX_LAYERS_H
#define RSX_LAYERS_H
/* What lies over the finished frame, drawn into the back buffer in its own size just before Present. From below:
 *   RSX_LAYER_PAGE       the program's own page (PC SETTINGS): g_ovl in rsx_live_draw.c, in an HDR window part of the last pass (rsx_hdr.h)
 *   RSX_LAYER_MAP        the map of somebody who watches a match
 *   the names over the cars and the marks on that map (rsx_tags.h), RSX_LAYER_BOARD .. RSX_LAYER_WATCH_HINT: what somebody sees who watches a match
 *   RSX_LAYER_VOICE      who speaks
 *   RSX_LAYER_PLATE      a trophy just won
 *   RSX_LAYER_SONG       the name of a new song (the player's own music)
 *   RSX_LAYER_DIALOG     dialogs and text fields
 *   RSX_LAYER_QUESTION   a question that has to be answered
 *   the performance display (rsx_perf.h)
 *   RSX_LAYER_START      the picture of the start
 * All but the page are here. A layer is premultiplied BGRA. The thread that hands it over copies it, the thread that presents puts it on the
 * card. When there is no memory for it, what was shown before stays and it is tried again. Nothing to show costs one test a frame.
 * Included once, by rsx_live_draw.c, after rsx_hdr.h. */

#define LAY_RETRY 30u      /* frames until a picture that got no memory is tried again */

typedef struct {
    SRWLOCK lock; u8* px; u32 w, h; int x, y; volatile LONG serial;      /* handed over last, by any thread */
    ID3D12Resource* tex; u32 tw, th; int tx, ty; LONG have; u32 again;      /* on the card: only the thread that presents */
} lay_t;
static lay_t g_lay[RSX_LAYERS];
static volatile LONG g_lay_on;      /* a bit for each layer with something to do */
static struct { ID3D12PipelineState* pso[3]; volatile int failed; } g_lay_pipe;      /* one for each kind of window: SDR, HDR10, scRGB */

int rsx_live_draw_layer(int i, const void* bgra, u32 w, u32 h, int x, int y)
{
    if (i == RSX_LAYER_PAGE) { rsx_live_draw_overlay_at(bgra, w, h, x < 0 ? 0u : (u32)x, y < 0 ? 0u : (u32)y); return 1; }
    if (i < 0 || i >= RSX_LAYERS) return 0;
    lay_t* const l = &g_lay[i]; const size_t n = (size_t)w * h * 4u; int ok = 1;
    AcquireSRWLockExclusive(&l->lock);
    if (!bgra || !n) { free(l->px); l->px = NULL; l->w = l->h = 0; }
    else {
        u8* const p = (u8*)realloc(l->px, n); ok = p != NULL;
        if (ok) { memcpy(p, bgra, n); l->px = p; l->w = w; l->h = h; l->x = x; l->y = y; }
    }
    if (ok) { InterlockedIncrement(&l->serial); InterlockedOr(&g_lay_on, 1 << i); }
    ReleaseSRWLockExclusive(&l->lock);
    return ok;
}

/* Colours made for an SDR window, in the window's encoding at paper white (PAPER, nits). The card mixes a half-covered pixel in the window's own
 * numbers: scRGB in light, where a half-dark ground comes out light grey, HDR10 in PQ, where it comes out too dark. put() makes up for both.
 * c: colour times its share, a: its share. */
#define LAY_HLSL \
    "float3 lin(float3 c) { return (c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4)) * PAPER; }\n" \
    "float3 enc(float3 l) {\n" \
    "    if (HDR == 2) return l / 80.0;\n" \
    "    float3 k = mul(float3x3(0.6274, 0.3293, 0.0433, 0.0691, 0.9195, 0.0114, 0.0164, 0.0880, 0.8956), l);\n" \
    "    float3 y = pow(saturate(k / 10000.0), 0.1593017578125);\n" \
    "    return pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), 78.84375); }\n" \
    "float4 put(float3 c, float a) {\n" \
    "    if (HDR == 0) return float4(c, a);\n" \
    "    if (a <= 0.0) return 0;\n" \
    "    if (HDR == 2) return float4(enc(lin(saturate(c))), 1.0 - pow(saturate(1.0 - a), 2.2));\n" \
    "    const float3 k = saturate(c / a);\n" \
    "    return float4(enc(lin(k)) * a, lerp(1.0 - pow(saturate(1.0 - a), 0.65), a, max(k.r, max(k.g, k.b)))); }\n"

/* A pipeline that puts premultiplied colours over the back buffer of a window of that kind: vs() and ps() of src. */
static ID3D12PipelineState* lay_pipeline(ID3D12RootSignature* rs, const char* src, size_t n, const char* name, int hdr)
{
    const D3D_SHADER_MACRO defs[] = { {"HDR", hdr == 2 ? "2" : hdr ? "1" : "0"}, {NULL, NULL} };
    ID3DBlob *vs = NULL, *ps = NULL, *err = NULL; ID3D12PipelineState* pso = NULL;
    if (rs && SUCCEEDED(D3DCompile(src, n, name, defs, NULL, "vs", "vs_5_0", 0, 0, &vs, &err)) &&
        SUCCEEDED(D3DCompile(src, n, name, defs, NULL, "ps", "ps_5_0", 0, 0, &ps, &err))) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pd = {0};
        pd.pRootSignature = rs;
        pd.VS.pShaderBytecode = vs->lpVtbl->GetBufferPointer(vs); pd.VS.BytecodeLength = vs->lpVtbl->GetBufferSize(vs);
        pd.PS.pShaderBytecode = ps->lpVtbl->GetBufferPointer(ps); pd.PS.BytecodeLength = ps->lpVtbl->GetBufferSize(ps);
        D3D12_RENDER_TARGET_BLEND_DESC* b = &pd.BlendState.RenderTarget[0];
        b->BlendEnable = TRUE; b->SrcBlend = D3D12_BLEND_ONE; b->DestBlend = D3D12_BLEND_INV_SRC_ALPHA; b->BlendOp = D3D12_BLEND_OP_ADD;
        b->SrcBlendAlpha = D3D12_BLEND_ONE; b->DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA; b->BlendOpAlpha = D3D12_BLEND_OP_ADD;
        b->RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        pd.SampleMask = 0xFFFFFFFFu; pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        pd.RasterizerState.DepthClipEnable = TRUE; pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pd.NumRenderTargets = 1; pd.SampleDesc.Count = 1;
        pd.RTVFormats[0] = hdr == 1 ? DXGI_FORMAT_R10G10B10A2_UNORM : hdr == 2 ? DXGI_FORMAT_R16G16B16A16_FLOAT : DXGI_FORMAT_R8G8B8A8_UNORM;
        if (FAILED(g.dev->lpVtbl->CreateGraphicsPipelineState(g.dev, &pd, &IID_ID3D12PipelineState, (void**)&pso))) pso = NULL;
    }
    if (!pso) fprintf(stderr, "[%s] no pipeline: %s\n", name, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "?");
    if (vs) vs->lpVtbl->Release(vs); if (ps) ps->lpVtbl->Release(ps); if (err) err->lpVtbl->Release(err);
    return pso;
}
static int lay_open(void)      /* the pipeline of the layers, with the first one that is shown */
{
    static const char src[] =
        "#define PAPER paper\n"
        "Texture2D t0 : register(t0); SamplerState s0 : register(s0);\n"
        "struct V { float4 p : SV_Position; float2 uv : TEXCOORD0; };\n"
        "cbuffer C : register(b0) { float paper; };\n"
        "V vs(uint id : SV_VertexID) { V o; o.uv = float2((id << 1) & 2, id & 2); o.p = float4(o.uv * float2(2, -2) + float2(-1, 1), 0, 1); return o; }\n"
        LAY_HLSL
        "float4 ps(V i) : SV_Target { const float4 c = t0.SampleLevel(s0, i.uv, 0); return put(c.rgb, c.a); }\n";
    ID3D12PipelineState** const pso = &g_lay_pipe.pso[g_ld_hdr];
    if (!*pso && !g_lay_pipe.failed) {
        *pso = ld_filter_root_sig() ? lay_pipeline(g_sblit_rs, src, sizeof src - 1u, "overlay", g_ld_hdr) : NULL;
        g_lay_pipe.failed = !*pso;
    }
    return *pso != NULL;
}

static ID3D12Resource* lay_texture(u32 w, u32 h, DXGI_FORMAT fmt)
{
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd = {0}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; rd.Width = w; rd.Height = h; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
    rd.Format = fmt; rd.SampleDesc.Count = 1;
    ID3D12Resource* t = NULL;
    return SUCCEEDED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, NULL,
                                                            &IID_ID3D12Resource, (void**)&t)) ? t : NULL;
}
/* A picture in memory the card can read, w * h texels of `size` bytes in rows of `pitch`. */
static ID3D12Resource* lay_staging(const u8* px, u32 w, u32 h, u32 size, u32* pitch)
{
    *pitch = (w * size + 255u) & ~255u;
    ID3D12Resource* const up = ld_guest_buffer(D3D12_HEAP_TYPE_UPLOAD, (UINT64)*pitch * h); void* m = NULL;
    if (!up || FAILED(up->lpVtbl->Map(up, 0, NULL, &m))) { if (up) up->lpVtbl->Release(up); return NULL; }
    for (u32 y = 0; y < h; y++) memcpy((u8*)m + (size_t)y * *pitch, px + (size_t)y * w * size, (size_t)w * size);
    up->lpVtbl->Unmap(up, 0, NULL);
    return up;
}
static void lay_state(ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to)
{
    D3D12_RESOURCE_BARRIER b = {0}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.pResource = r; b.Transition.StateBefore = from; b.Transition.StateAfter = to;
    g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
}
/* Records the copy; the texture is in COPY_DEST before and can be sampled after it. `up` goes when the card is done with it. */
static void lay_copy(ID3D12Resource* tex, ID3D12Resource* up, u32 w, u32 h, u32 pitch, DXGI_FORMAT fmt)
{
    D3D12_TEXTURE_COPY_LOCATION d = {0}, s = {0};
    d.pResource = tex; d.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    s.pResource = up; s.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    s.PlacedFootprint.Footprint.Format = fmt; s.PlacedFootprint.Footprint.Width = w; s.PlacedFootprint.Footprint.Height = h;
    s.PlacedFootprint.Footprint.Depth = 1; s.PlacedFootprint.Footprint.RowPitch = pitch;
    g.list->lpVtbl->CopyTextureRegion(g.list, &d, 0, 0, 0, &s, NULL);
    lay_state(tex, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    retire_texture(up);
}

/* The layer's newest picture goes to the card. 1: there is one to draw. */
static int lay_ready(int i)
{
    lay_t* const l = &g_lay[i];
    if (l->serial == l->have || (l->w && g_ld_frames < l->again)) return l->tex != NULL;
    AcquireSRWLockExclusive(&l->lock);
    l->again = 0;
    if (!l->w) {      /* taken away: it leaves the card too */
        l->have = l->serial; if (l->tex) { retire_texture(l->tex); l->tex = NULL; } InterlockedAnd(&g_lay_on, ~(1 << i));
    } else {
        const DXGI_FORMAT fmt = DXGI_FORMAT_B8G8R8A8_UNORM; const int fresh = !l->tex || l->tw != l->w || l->th != l->h; u32 pitch;
        ID3D12Resource* const up = lay_staging(l->px, l->w, l->h, 4u, &pitch); ID3D12Resource* const tex = !up ? NULL : fresh ? lay_texture(l->w, l->h, fmt) : l->tex;
        if (!tex) {
            static u32 said; if (said++ < 8u) fprintf(stderr, "[overlay] no memory for a picture of %ux%u, tried again\n", l->w, l->h);
            l->again = g_ld_frames + LAY_RETRY; if (up) up->lpVtbl->Release(up);
        } else {
            if (!fresh) lay_state(tex, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
            else { if (l->tex) retire_texture(l->tex); srv_write(SRV_LAYER_BASE + (u32)i, tex); }
            l->tex = tex; l->tw = l->w; l->th = l->h; l->tx = l->x; l->ty = l->y; l->have = l->serial;
            lay_copy(tex, up, l->tw, l->th, pitch, fmt);
        }
    }
    ReleaseSRWLockExclusive(&l->lock);
    return l->tex != NULL;
}
/* The table for one picture. 0: this frame has no room for one. */
static D3D12_GPU_DESCRIPTOR_HANDLE lay_table(u32 slot)
{
    u32 slots[SRV_TABLE_SIZE]; for (u32 i = 0; i < SRV_TABLE_SIZE; i++) slots[i] = SRV_WHITE;
    slots[0] = slot; return srv_table(slots);
}
static void lay_draw(int i)
{
    lay_t* const l = &g_lay[i]; const D3D12_GPU_DESCRIPTOR_HANDLE table = lay_table(SRV_LAYER_BASE + (u32)i);
    if (!table.ptr) return;
    const D3D12_VIEWPORT vp = { (float)l->tx, (float)l->ty, (float)l->tw, (float)l->th, 0.0f, 1.0f };
    const float k[LD_FILTER_CONSTS] = { g_hdr_v.white };      /* paper */
    g.list->lpVtbl->SetPipelineState(g.list, g_lay_pipe.pso[g_ld_hdr]); g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_sblit_rs);
    const int told = ld_numbers_set(0, k, LD_FILTER_CONSTS);
    g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 1, table);
    g.list->lpVtbl->RSSetViewports(g.list, 1, &vp);
    g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if (told) g.list->lpVtbl->DrawInstanced(g.list, 3, 1, 0, 0);
}

#include "rsx_perf.h"
#include "rsx_tags.h"

/* A list that was handed over did not run (ld_lost_again): what it brought to the card is brought there again. */
static void ld_layers_again(void)
{
    for (int i = 0; i < RSX_LAYERS; i++) if (g_lay[i].tex) { retire_texture(g_lay[i].tex); g_lay[i].tex = NULL; g_lay[i].have = g_lay[i].serial - 1; g_lay[i].again = 0; }
    ld_perf_again(); ld_tags_again();
}

/* Everything over the page, right before the flush of the present. */
static void ld_layers_draw(u32 bbi)
{
    const LONG on = g_lay_on; LONG ready = 0;
    if (!on && !g_perf_on && !g_tags_on) return;
    /* all copies first: one of them may flush the list, and what is bound below would be gone */
    if (on && lay_open()) for (int i = 0; i < RSX_LAYERS; i++) if (on >> i & 1) ready |= (LONG)lay_ready(i) << i;
    const int perf = g_perf_on && perf_ready();
    const int tags = g_tags_on && tags_ready();
    if (!ready && !perf && !tags) return;
    lay_state(g.backbuf[bbi], D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
    const D3D12_CPU_DESCRIPTOR_HANDLE rtv = rtv_handle(bbi); g_ld_bind_epoch++;
    g.list->lpVtbl->OMSetRenderTargets(g.list, 1, &rtv, FALSE, NULL);
    ID3D12DescriptorHeap* heaps[] = { g.srv_heap, g.smp_heap }; g.list->lpVtbl->SetDescriptorHeaps(g.list, 2, heaps);
    const D3D12_RECT sc = { 0, 0, (LONG)g.bb_w, (LONG)g.bb_h }; g.list->lpVtbl->RSSetScissorRects(g.list, 1, &sc);
    if (ready >> RSX_LAYER_MAP & 1) lay_draw(RSX_LAYER_MAP);
    if (tags) tags_draw();
    for (int i = RSX_LAYER_START + 1; i < RSX_LAYER_MAP; i++) if (ready >> i & 1) lay_draw(i);
    for (int i = 0; i <= RSX_LAYER_START; i++) {
        if (i == RSX_LAYER_START && perf) perf_draw();
        if (ready >> i & 1) lay_draw(i);
    }
    lay_state(g.backbuf[bbi], D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
}
#endif
