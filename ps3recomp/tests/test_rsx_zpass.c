// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The count of passed pixels and the draws that hang on it (libs/video/rsx_zpass.c), on the card and on WARP, no window.
 * As Twisted Metal does it: count a light's body, report, draw the light only if something of the body was seen; many times in
 * one command list, over two lists, and the same query places again and again. Says also what the condition costs the card.
 *
 *   clang-cl /O2 /I. /Iinclude tests/test_rsx_zpass.c libs/video/rsx_zpass.c d3d12.lib dxgi.lib d3dcompiler.lib dxguid.lib
 */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>
#include "../libs/video/rsx_zpass.h"

#define CK(x) do { HRESULT h_ = (x); if (FAILED(h_)) { printf("line %d: hr=0x%08lX\n", __LINE__, (unsigned long)h_); return 1; } } while (0)
static const char HLSL[] =
    "cbuffer C : register(b0) { float4 box; float4 zc; };\n"            /* x0 y0 x1 y1 in clip space; z, colour */
    "float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i & 1 ? box.z : box.x, i & 2 ? box.w : box.y, zc.x, 1); }\n"
    "float4 ps() : SV_Target { float s = zc.y; [loop] for (int k = 0; k < (int)zc.w; k++) s = sin(s) + zc.y; return float4(zc.w > 0 ? s * 1e-9 + zc.y : zc.y, 0, 0, 1); }\n";
static ID3D12Device* dev; static ID3D12CommandQueue* q; static ID3D12GraphicsCommandList* l; static ID3D12CommandAllocator* al[8];
static ID3D12Fence* f; static u64 fv; static HANDLE ev; static ID3D12RootSignature* rs; static ID3D12PipelineState *fill, *body, *light;
static ID3D12Resource *rt, *zt, *back, *stamps; static ID3D12DescriptorHeap *rh, *zh; static ID3D12QueryHeap* th; static u32 W, H, at_list, clears;

static u64 done(void) { return f->lpVtbl->GetCompletedValue(f); }
static void bound(void)
{
    D3D12_CPU_DESCRIPTOR_HANDLE r, z; rh->lpVtbl->GetCPUDescriptorHandleForHeapStart(rh, &r); zh->lpVtbl->GetCPUDescriptorHandleForHeapStart(zh, &z);
    const D3D12_VIEWPORT v = { 0, 0, (float)W, (float)H, 0, 1 }; const D3D12_RECT s = { 0, 0, (LONG)W, (LONG)H };
    l->lpVtbl->OMSetRenderTargets(l, 1, &r, FALSE, &z); l->lpVtbl->RSSetViewports(l, 1, &v); l->lpVtbl->RSSetScissorRects(l, 1, &s);
    l->lpVtbl->SetGraphicsRootSignature(l, rs); l->lpVtbl->IASetPrimitiveTopology(l, D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
}
static void submit(int wait)
{
    for (u32 a, n; rsx_zpass_unresolved(&a, &n);) rsx_zpass_record(l, RSX_ZPASS_RESOLVE, a, n);
    l->lpVtbl->Close(l); ID3D12CommandList* c = (ID3D12CommandList*)l; q->lpVtbl->ExecuteCommandLists(q, 1, &c); q->lpVtbl->Signal(q, f, ++fv);
    if (wait || at_list == 7) { f->lpVtbl->SetEventOnCompletion(f, fv, ev); WaitForSingleObject(ev, INFINITE); at_list = (u32)-1; }
    at_list++; al[at_list]->lpVtbl->Reset(al[at_list]); l->lpVtbl->Reset(l, al[at_list], NULL); bound();
}
static void rect(ID3D12PipelineState* p, u32 x, u32 y, u32 w, u32 h, float z, float colour, float work)
{
    const float c[8] = { 2.f * x / W - 1, 1 - 2.f * y / H, 2.f * (x + w) / W - 1, 1 - 2.f * (y + h) / H, z, colour, 0, work };
    l->lpVtbl->SetPipelineState(l, p); l->lpVtbl->SetGraphicsRoot32BitConstants(l, 0, 8, c, 0); l->lpVtbl->DrawInstanced(l, 4, 1, 0, 0);
}
static void count(u32 x, u32 y, u32 w, u32 h, float z)
{
    const u32 k = rsx_zpass_draw(dev, 4, fv + 1, done(), clears);
    if (k != RSX_ZPASS_NONE) rsx_zpass_record(l, RSX_ZPASS_BEGIN, k, 1);
    rect(body, x, y, w, h, z, 0, 0);
    if (k != RSX_ZPASS_NONE) rsx_zpass_record(l, RSX_ZPASS_END, k, 1);
}
static void under(int ask, u32 x, u32 y, u32 w, u32 h, float colour, float work)
{
    u32 feed; const u32 k = rsx_zpass_condition(dev, ask, fv + 1, &feed);
    if (feed) rsx_zpass_record(l, RSX_ZPASS_FEED, k, feed);
    if (k != RSX_ZPASS_NONE) rsx_zpass_record(l, RSX_ZPASS_IF, k, 1);
    rect(light, x, y, w, h, 0.f, colour, work);
    if (k != RSX_ZPASS_NONE) rsx_zpass_record(l, RSX_ZPASS_ALWAYS, 0, 1);
}
static void start(void)
{
    D3D12_CPU_DESCRIPTOR_HANDLE r, z; rh->lpVtbl->GetCPUDescriptorHandleForHeapStart(rh, &r); zh->lpVtbl->GetCPUDescriptorHandleForHeapStart(zh, &z);
    const float black[4] = { 0, 0, 0, 1 };
    l->lpVtbl->ClearRenderTargetView(l, r, black, 0, NULL); l->lpVtbl->ClearDepthStencilView(l, z, D3D12_CLEAR_FLAG_DEPTH, 1.f, 0, 0, NULL);
    rect(fill, W / 2, 0, W / 2, H, 0.5f, 0, 0);                         /* a wall over the right half */
}
static ID3D12Resource* make(D3D12_HEAP_TYPE t, u64 w, u32 h, DXGI_FORMAT fm, D3D12_RESOURCE_FLAGS fl, D3D12_RESOURCE_STATES st)
{
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = t; D3D12_RESOURCE_DESC d = {0}; ID3D12Resource* r = NULL;
    d.Dimension = fm ? D3D12_RESOURCE_DIMENSION_TEXTURE2D : D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = w; d.Height = h; d.DepthOrArraySize = d.MipLevels = 1;
    d.Format = fm; d.SampleDesc.Count = 1; d.Layout = fm ? D3D12_TEXTURE_LAYOUT_UNKNOWN : D3D12_TEXTURE_LAYOUT_ROW_MAJOR; d.Flags = fl;
    const HRESULT hr = dev->lpVtbl->CreateCommittedResource(dev, &hp, 0, &d, st, NULL, &IID_ID3D12Resource, (void**)&r); if (FAILED(hr)) printf("no resource: hr=0x%08lX\n", (unsigned long)hr); return r;
}
static int pso(ID3DBlob* vs, ID3DBlob* ps, int kind, ID3D12PipelineState** out)      /* 0 wall, 1 body (depth test, writes nothing), 2 light (adds) */
{
    D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {0}; D3D12_RENDER_TARGET_BLEND_DESC* b = &d.BlendState.RenderTarget[0];
    d.pRootSignature = rs; d.VS.pShaderBytecode = vs->lpVtbl->GetBufferPointer(vs); d.VS.BytecodeLength = vs->lpVtbl->GetBufferSize(vs);
    d.PS.pShaderBytecode = ps->lpVtbl->GetBufferPointer(ps); d.PS.BytecodeLength = ps->lpVtbl->GetBufferSize(ps);
    b->BlendEnable = kind == 2; b->SrcBlend = b->DestBlend = b->SrcBlendAlpha = b->DestBlendAlpha = D3D12_BLEND_ONE; b->BlendOp = b->BlendOpAlpha = D3D12_BLEND_OP_ADD;
    b->RenderTargetWriteMask = kind == 1 ? 0 : 15; d.SampleMask = ~0u; d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    d.DepthStencilState.DepthEnable = kind != 2; d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL; d.DepthStencilState.DepthWriteMask = kind == 0;
    d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.NumRenderTargets = 1; d.RTVFormats[0] = DXGI_FORMAT_R32_FLOAT; d.DSVFormat = DXGI_FORMAT_D32_FLOAT; d.SampleDesc.Count = 1;
    CK(dev->lpVtbl->CreateGraphicsPipelineState(dev, &d, &IID_ID3D12PipelineState, (void**)out)); return 0;
}
static float* picture(u32* pitch)
{
    D3D12_RESOURCE_BARRIER b = {0}; b.Transition.pResource = rt; b.Transition.Subresource = ~0u; b.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET; b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    D3D12_TEXTURE_COPY_LOCATION s = {0}, d = {0}; s.pResource = rt; d.pResource = back; d.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    d.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R32_FLOAT; d.PlacedFootprint.Footprint.Width = W; d.PlacedFootprint.Footprint.Height = H; d.PlacedFootprint.Footprint.Depth = 1;
    d.PlacedFootprint.Footprint.RowPitch = *pitch = (W * 4 + 255) & ~255u;
    l->lpVtbl->ResourceBarrier(l, 1, &b); l->lpVtbl->CopyTextureRegion(l, &d, 0, 0, 0, &s, NULL);
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE; b.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET; l->lpVtbl->ResourceBarrier(l, 1, &b);
    submit(1); void* m = NULL; back->lpVtbl->Map(back, 0, NULL, &m); return (float*)m;
}
/* median ms of the card for 24 lights, `hid` of them behind the wall; each light w x h with `work` turns in its shader */
static double cost(int ask, u32 hid, u32 w, u32 h, float work)
{
    double t[31]; UINT64 hz; q->lpVtbl->GetTimestampFrequency(q, &hz);
    for (int i = 0; i < 31; i++) {
        start(); l->lpVtbl->EndQuery(l, th, D3D12_QUERY_TYPE_TIMESTAMP, 0);
        for (u32 k = 0; k < 24; k++) { const u32 x = k < hid ? W / 2 + k * 8 : k * 8, y = k * 8; clears++; count(x, y, w, h, 0.7f); rsx_zpass_report(NULL, 0x1880, fv + 1, done(), clears); under(ask, x, y, w, h, 1, work); }
        l->lpVtbl->EndQuery(l, th, D3D12_QUERY_TYPE_TIMESTAMP, 1); l->lpVtbl->ResolveQueryData(l, th, D3D12_QUERY_TYPE_TIMESTAMP, 0, 2, stamps, 0);
        submit(1); UINT64* s = NULL; stamps->lpVtbl->Map(stamps, 0, NULL, (void**)&s); t[i] = (double)(s[1] - s[0]) * 1e3 / (double)hz; stamps->lpVtbl->Unmap(stamps, 0, NULL);
        for (int j = i; j > 0 && t[j] < t[j - 1]; j--) { const double x = t[j]; t[j] = t[j - 1]; t[j - 1] = x; }
    }
    return t[15];
}
static int run(int warp, int messages)
{
    IDXGIFactory4* fac; IDXGIAdapter* ad = NULL; ID3D12InfoQueue* iq = NULL; int bad = 0; W = 1024; H = 512; fv = 0; at_list = 0; clears = 1;
    CK(CreateDXGIFactory1(&IID_IDXGIFactory4, (void**)&fac));
    if (warp) CK(fac->lpVtbl->EnumWarpAdapter(fac, &IID_IDXGIAdapter, (void**)&ad)); else CK(fac->lpVtbl->EnumAdapters(fac, 0, &ad));
    CK(D3D12CreateDevice((IUnknown*)ad, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void**)&dev));
    if (messages) dev->lpVtbl->QueryInterface(dev, &IID_ID3D12InfoQueue, (void**)&iq);
    D3D12_COMMAND_QUEUE_DESC qd = {0}; CK(dev->lpVtbl->CreateCommandQueue(dev, &qd, &IID_ID3D12CommandQueue, (void**)&q));
    CK(dev->lpVtbl->CreateFence(dev, 0, 0, &IID_ID3D12Fence, (void**)&f)); ev = CreateEventA(NULL, FALSE, FALSE, NULL);
    for (int i = 0; i < 8; i++) CK(dev->lpVtbl->CreateCommandAllocator(dev, 0, &IID_ID3D12CommandAllocator, (void**)&al[i]));
    CK(dev->lpVtbl->CreateCommandList(dev, 0, 0, al[0], NULL, &IID_ID3D12GraphicsCommandList, (void**)&l));
    D3D12_ROOT_PARAMETER rp = {0}; rp.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; rp.Constants.Num32BitValues = 8;
    D3D12_ROOT_SIGNATURE_DESC rd = { 1, &rp, 0, NULL, 0 }; ID3DBlob *sig, *vs, *ps, *err = NULL;
    CK(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err)); CK(dev->lpVtbl->CreateRootSignature(dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&rs));
    CK(D3DCompile(HLSL, sizeof HLSL - 1, NULL, NULL, NULL, "vs", "vs_5_0", 0, 0, &vs, &err)); CK(D3DCompile(HLSL, sizeof HLSL - 1, NULL, NULL, NULL, "ps", "ps_5_0", 0, 0, &ps, &err));
    if (pso(vs, ps, 0, &fill) || pso(vs, ps, 1, &body) || pso(vs, ps, 2, &light)) return 1;
    D3D12_DESCRIPTOR_HEAP_DESC hd = {0}; hd.NumDescriptors = 1; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; CK(dev->lpVtbl->CreateDescriptorHeap(dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&rh));
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV; CK(dev->lpVtbl->CreateDescriptorHeap(dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&zh));
    D3D12_QUERY_HEAP_DESC td = { D3D12_QUERY_HEAP_TYPE_TIMESTAMP, 2, 0 }; CK(dev->lpVtbl->CreateQueryHeap(dev, &td, &IID_ID3D12QueryHeap, (void**)&th));
    for (int big = 0; big < (warp ? 1 : 2); big++) {
        if (big) { W = 2560; H = 1408; }
        rt = make(D3D12_HEAP_TYPE_DEFAULT, W, H, DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_RENDER_TARGET);
        zt = make(D3D12_HEAP_TYPE_DEFAULT, W, H, DXGI_FORMAT_D32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        back = make(D3D12_HEAP_TYPE_READBACK, (u64)((W * 4 + 255) & ~255u) * H, 1, 0, 0, D3D12_RESOURCE_STATE_COPY_DEST); if (!stamps) stamps = make(D3D12_HEAP_TYPE_READBACK, 16, 1, 0, 0, D3D12_RESOURCE_STATE_COPY_DEST);
        D3D12_CPU_DESCRIPTOR_HANDLE r, z; rh->lpVtbl->GetCPUDescriptorHandleForHeapStart(rh, &r); zh->lpVtbl->GetCPUDescriptorHandleForHeapStart(zh, &z);
        dev->lpVtbl->CreateRenderTargetView(dev, rt, NULL, r); dev->lpVtbl->CreateDepthStencilView(dev, zt, NULL, z); bound();
        if (!big) {
            /* 60 rounds of 64 lights (more than the 2,048 places): light k has a field of its own. Even: before the wall's left end, odd: behind the
             * wall. k % 8 == 7: a sliver of one pixel is seen. k % 5 == 0: a second light under the same report. k % 13 == 0: a new list in between. */
            int wrong = 0; unsigned long long known0, hidden0, known, hidden; volatile u32 slot[64]; rsx_zpass_hidden(&known0, &hidden0); u32 expect_hidden = 0, expect = 0;
            for (int round = 0; round < 60; round++) {
                start();
                for (u32 k = 0; k < 64; k++) {
                    const u32 fx = (k % 16) * 8, fy = (k / 16) * 8; const int sliver = k % 8 == 7, seen = !(k & 1) || sliver;
                    clears++; count(k & 1 ? (sliver ? W / 2 - 1 : W / 2 + 64) : 200, fy, 16, sliver ? 1 : 8, 0.7f);
                    slot[k] = 12345; rsx_zpass_report(&slot[k], 0, fv + 1, done(), clears);
                    if (k % 13 == 0) submit(0);
                    under(1, fx, 100 + fy, 8, 8, (float)(k + 1), 0); expect++; expect_hidden += !seen;
                    if (k % 5 == 0) { if (k % 13 == 0) submit(0); under(1, fx, 200 + fy, 8, 8, (float)(k + 1), 0); expect++; expect_hidden += !seen; }
                }
                rect(light, 0, 300, 8, 8, 0, 7, 0);                       /* no condition any more: always drawn */
                u32 pitch; const float* p = picture(&pitch); rsx_zpass_collect(done()); pitch /= 4;
                for (u32 k = 0; k < 64; k++) {
                    const int sliver = k % 8 == 7, seen = !(k & 1) || sliver; const u32 x = (k % 16) * 8 + 4, y = (k / 16) * 8 + 4; const float want = seen ? (float)(k + 1) : 0;
                    wrong += p[(100 + y) * pitch + x] != want; if (k % 5 == 0) wrong += p[(200 + y) * pitch + x] != want;
                    wrong += slot[k] != (seen ? sliver ? 1u : 128u : 0u);
                }
                wrong += p[304 * pitch + 4] != 7; back->lpVtbl->Unmap(back, 0, NULL);
            }
            rsx_zpass_hidden(&known, &hidden);
            printf("%s: 60 x 64 reports, %u lights: %d wrong; hidden %llu of %llu (want %u of %u)\n", warp ? "WARP" : "card", expect, wrong, hidden - hidden0, known - known0, expect_hidden, expect);
            bad += wrong != 0 || hidden - hidden0 != expect_hidden || known - known0 != expect;
            /* no counted draw, or two: drawn as ever */
            start(); clears++; rsx_zpass_report(NULL, 0x10, fv + 1, done(), clears); under(1, 0, 0, 8, 8, 3, 0);
            clears++; count(W / 2 + 64, 0, 8, 8, 0.7f); count(200, 0, 8, 8, 0.7f); rsx_zpass_report(NULL, 0x10, fv + 1, done(), clears); under(1, 16, 0, 8, 8, 4, 0);
            u32 pitch; const float* p = picture(&pitch); const int two = p[4] == 3 && p[20] == 4; back->lpVtbl->Unmap(back, 0, NULL);
            printf("%s: a report without a counted draw, one with two: %s\n", warp ? "WARP" : "card", two ? "drawn" : "NOT DRAWN"); bad += !two;
        } else for (int s = 0; s < 2; s++) {
            const u32 w = s ? 800 : 256, h = s ? 600 : 256; const float work = 40;
            printf("card, %ux%u, 24 lights of %ux%u, ms: always drawn %.3f; the card looks: none hidden %.3f, 6 hidden %.3f, 12 hidden %.3f, all hidden %.3f\n", W, H, w, h,
                   cost(0, 0, w, h, work), cost(1, 0, w, h, work), cost(1, 6, w, h, work), cost(1, 12, w, h, work), cost(1, 24, w, h, work));
        }
        /* the open list still has rt and zt bound: they stay until the program ends */
    }
    if (iq) { const u64 n = iq->lpVtbl->GetNumStoredMessages(iq); int err_n = 0;
        for (u64 i = 0; i < n; i++) { SIZE_T s = 0; iq->lpVtbl->GetMessage(iq, i, NULL, &s); D3D12_MESSAGE* m = (D3D12_MESSAGE*)HeapAlloc(GetProcessHeap(), 0, s); iq->lpVtbl->GetMessage(iq, i, m, &s);
            if (m->Severity <= D3D12_MESSAGE_SEVERITY_ERROR && err_n++ < 5) printf("  debug layer: %s\n", m->pDescription); HeapFree(GetProcessHeap(), 0, m); }
        printf("%s: %d errors of the debug layer\n", warp ? "WARP" : "card", err_n); bad += err_n; }
    rsx_zpass_shutdown(); stamps->lpVtbl->Release(stamps); stamps = NULL;
    return bad;
}
int main(int argc, char** argv)
{
    setvbuf(stdout, NULL, _IONBF, 0); ID3D12Debug* dbg = NULL; const int want = argc > 1 && !strcmp(argv[1], "debug");
    if (want && SUCCEEDED(D3D12GetDebugInterface(&IID_ID3D12Debug, (void**)&dbg))) dbg->lpVtbl->EnableDebugLayer(dbg);
    if (want && !dbg) puts("the debug layer is not on this PC");
    const int bad = run(0, dbg != NULL) + run(1, dbg != NULL);
    puts(bad ? "BAD" : "ok"); return bad != 0;
}
