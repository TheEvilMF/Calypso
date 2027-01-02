// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// The upscaler a second time, over Direct3D 11: the same network and the same numbers (models\realesrgan-x4plus.bin) as
// realesrgan-ncnn-vulkan.exe, for PCs on which that program dies in the Vulkan driver (an AMD Radeon 780M: 0xC0000005 in amdvlk64.dll),
// and for single pictures it gets wrong. Direct3D is what the game itself draws with. Without a card that can do it: Windows' own
// software Direct3D on the processor (WARP), which is very slow.
// The network (RRDBNet, 23 blocks of 3 x 5 convolutions of 3x3, 64 channels, 32 more each): 351 convolutions, every one linear or with a
// leaky ReLU of 0.2. Numbers on the card are 16 bit floats, four channels packed in a uint2. One tile of T x T texels at a time, with
// PAD more around it, as the other program does it.
#pragma once
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d3dcompiler.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
static const char* const DXUP_HLSL = R"(
cbuffer C : register(b0) { uint W, H, S, gin; uint from, to, wat, bat; uint srcB, dstB, leaky, n; float a; uint from2, other, p2; };
RWStructuredBuffer<uint2> A : register(u0);      // small: the channels of the block, what is kept of it
RWStructuredBuffer<uint2> B : register(u1);      // big: twice and four times as wide
Buffer<float4> K : register(t0);                 // the weights, a 4x4 matrix is four of these
StructuredBuffer<float4> Bias : register(t1);
float4 un(uint2 v) { return float4(f16tof32(v.x), f16tof32(v.x >> 16), f16tof32(v.y), f16tof32(v.y >> 16)); }
uint2 pk(float4 v) { v = clamp(v, -65000.0, 65000.0); return uint2(f32tof16(v.x) | f32tof16(v.y) << 16, f32tof16(v.z) | f32tof16(v.w) << 16); }
groupshared float4 g[100]; groupshared float4 gk[36];      // the texels around these 64 and the nine matrices: read once for all of them
[numthreads(8, 8, 1)] void conv(uint3 grp : SV_GroupID, uint3 l : SV_GroupThreadID, uint3 id : SV_DispatchThreadID, uint li : SV_GroupIndex)
{
    const uint w = W >> S, h = H >> S; float4 sum = Bias[bat + grp.z];
    [loop] for (uint i = 0; i < gin; i++) {
        GroupMemoryBarrierWithGroupSync();
        if (li < 36) gk[li] = K[wat + (grp.z * gin + i) * 36 + li];
        [loop] for (uint t = li; t < 100; t += 64) {
            const int2 p = int2(grp.xy * 8) + int2(t % 10, t / 10) - 1; float4 v = 0;
            if (all(p >= 0) && p.x < (int)W && p.y < (int)H) { const uint at = from + i * w * h + ((uint)p.y >> S) * w + ((uint)p.x >> S); if (srcB) v = un(B[at]); else v = un(A[at]); }
            g[t] = v; }
        GroupMemoryBarrierWithGroupSync();
        [unroll] for (uint k = 0; k < 9; k++) {
            const float4 v = g[(l.y + k / 3) * 10 + l.x + k % 3]; const uint m = k * 4;
            sum += mul(float4x4(gk[m], gk[m + 1], gk[m + 2], gk[m + 3]), v); } }
    if (leaky) sum = sum < 0 ? sum * 0.2 : sum;
    if (id.x < W && id.y < H) { const uint o = to + grp.z * W * H + id.y * W + id.x; if (dstB) B[o] = pk(sum); else A[o] = pk(sum); }
}
[numthreads(64, 1, 1)] void axpy(uint3 id : SV_DispatchThreadID)      // to = a * from + from2 (a 0: a copy of from2)
{
    const uint i = id.y * 32768 + id.x; if (i >= n) return;
    float4 v = un(A[from2 + i]); if (a != 0) v += a * un(A[from + i]); A[to + i] = pk(v);
}
)";
static uint16_t dx_half(float f) { uint32_t u; memcpy(&u, &f, 4); const uint32_t s = u >> 16 & 0x8000; const int e = (int)(u >> 23 & 255) - 112; const uint32_t m = u & 0x7FFFFF; if (e <= 0) return (uint16_t)s; if (e > 30) return (uint16_t)(s | 0x7BFF); return (uint16_t)(s | e << 10 | m >> 13); }
static float dx_float(uint16_t h) { const uint32_t s = (uint32_t)(h & 0x8000) << 16, e = h >> 10 & 31, m = h & 1023; if (!e) { const float f = m / 16777216.f; return s ? -f : f; } const uint32_t u = s | (e + 112) << 23 | m << 13; float f; memcpy(&f, &u, 4); return f; }

struct DxUp {
    enum { T = 128, PAD = 10, FULL = T + 2 * PAD, N = FULL * FULL, BLOCKS = 23 };
    struct Conv { uint32_t in, out, weights, bias; };      // places in groups of four channels
    struct Args { uint32_t W, H, S, gin, from, to, wat, bat, srcB, dstB, leaky, n; float a; uint32_t from2, other, p2; };
    ID3D11Device* dev = nullptr; ID3D11DeviceContext* ctx = nullptr; ID3D11ComputeShader *conv = nullptr, *axpy = nullptr;
    ID3D11Buffer *A = nullptr, *B = nullptr, *cb = nullptr, *back = nullptr; std::vector<Conv> net; std::string card, why; bool soft = false;

    bool no(const char* what, HRESULT hr) { char t[160]; snprintf(t, sizeof t, "%s (0x%08lX)", what, (unsigned long)hr); why = t; return false; }
    ID3D11Buffer* buffer(const void* d, size_t bytes, uint32_t stride, uint32_t bind)
    {
        D3D11_BUFFER_DESC b = {}; b.ByteWidth = (UINT)bytes; b.BindFlags = bind; b.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_STRUCTURED; b.StructureByteStride = stride;
        D3D11_SUBRESOURCE_DATA s = {d}; ID3D11Buffer* r = nullptr; const HRESULT hr = dev->CreateBuffer(&b, d ? &s : nullptr, &r); if (FAILED(hr)) { no("no memory on the card", hr); return nullptr; } return r;
    }
    bool weights(const std::string& bin)      // ncnn's file: for each convolution the mark of 16 bit floats, out x in x 3 x 3 of them, then the bias as floats
    {
        const auto f = read_file(bin); std::vector<uint16_t> k; std::vector<float> bias; size_t at = 0;
        auto one = [&](uint32_t in, uint32_t out) {
            const size_t count = (size_t)in * out * 9; uint32_t mark = 0; if (at + 4 + count * 2 + out * 4 + 4 > f.size() + 4) return false; memcpy(&mark, &f[at], 4); at += 4; if (mark != 0x01306B47) return false;
            const uint32_t gi = (in + 3) / 4, go = (out + 3) / 4; net.push_back({gi, go, (uint32_t)(k.size() / 4), (uint32_t)(bias.size() / 4)}); const size_t k0 = k.size(), b0 = bias.size();
            k.resize(k0 + (size_t)gi * go * 9 * 16, 0); bias.resize(b0 + go * 4, 0.f); const uint16_t* w = (const uint16_t*)&f[at];
            for (uint32_t o = 0; o < out; o++) for (uint32_t i = 0; i < in; i++) for (uint32_t t = 0; t < 9; t++) k[k0 + (((size_t)(o / 4) * gi + i / 4) * 9 + t) * 16 + (o % 4) * 4 + i % 4] = w[((size_t)o * in + i) * 9 + t];
            at += (count * 2 + 3) & ~(size_t)3; memcpy(&bias[b0], &f[at], out * 4); at += out * 4; return true; };
        bool ok = one(3, 64); for (int b = 0; ok && b < BLOCKS * 3; b++) for (uint32_t c = 0; ok && c < 5; c++) ok = one(64 + 32 * c, c < 4 ? 32 : 64);
        for (int c = 0; ok && c < 4; c++) ok = one(64, 64); ok = ok && one(64, 3);
        if (!ok || at != f.size()) { why = "the network's file is not the expected one"; return false; }
        D3D11_BUFFER_DESC kd = {(UINT)(k.size() * 2), D3D11_USAGE_IMMUTABLE, D3D11_BIND_SHADER_RESOURCE}; const D3D11_SUBRESOURCE_DATA ks = {k.data()}; ID3D11Buffer* kb = nullptr; HRESULT hr = dev->CreateBuffer(&kd, &ks, &kb); if (FAILED(hr)) return no("no memory for the weights", hr);
        D3D11_SHADER_RESOURCE_VIEW_DESC kv = {DXGI_FORMAT_R16G16B16A16_FLOAT, D3D11_SRV_DIMENSION_BUFFER}; kv.Buffer.FirstElement = 0; kv.Buffer.NumElements = (UINT)(k.size() / 4); ID3D11Buffer* bb = buffer(bias.data(), bias.size() * 4, 16, D3D11_BIND_SHADER_RESOURCE); if (!bb) return false;
        ID3D11ShaderResourceView* v[2] = {}; hr = dev->CreateShaderResourceView(kb, &kv, &v[0]); if (SUCCEEDED(hr)) hr = dev->CreateShaderResourceView(bb, nullptr, &v[1]); if (FAILED(hr)) return no("the weights", hr);
        ctx->CSSetShaderResources(0, 2, v); return true;
    }
    bool open(const std::string& bin, bool software)
    {
        soft = software; IDXGIFactory1* fac = nullptr; IDXGIAdapter1 *best = nullptr, *a; SIZE_T most = 0; card = "the processor";
        if (!software && SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&fac))) for (UINT i = 0; fac->EnumAdapters1(i, &a) == S_OK; i++) { DXGI_ADAPTER_DESC1 d; a->GetDesc1(&d); if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && (!best || d.DedicatedVideoMemory > most)) { best = a; most = d.DedicatedVideoMemory; card = narrow(d.Description); } }
        if (!software && !best) { why = "no graphics card with Direct3D"; return false; }
        const D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0; HRESULT hr = D3D11CreateDevice(best, best ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &dev, nullptr, &ctx); if (FAILED(hr)) return no("no Direct3D 11", hr);
        HMODULE m = LoadLibraryW(L"d3dcompiler_47.dll"); auto compile = m ? (pD3DCompile)GetProcAddress(m, "D3DCompile") : nullptr; if (!compile) { why = "d3dcompiler_47.dll is missing"; return false; }
        for (int i = 0; i < 2; i++) { ID3DBlob *c = nullptr, *e = nullptr; hr = compile(DXUP_HLSL, strlen(DXUP_HLSL), "dxup", nullptr, nullptr, i ? "axpy" : "conv", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &c, &e);
            if (FAILED(hr)) { if (e) fprintf(stderr, "%s\n", (const char*)e->GetBufferPointer()); return no("the shader", hr); } hr = dev->CreateComputeShader(c->GetBufferPointer(), c->GetBufferSize(), nullptr, i ? &axpy : &conv); if (FAILED(hr)) return no("the shader", hr); }
        // A: 0 the block's 48 groups, 48 what conv 5 gives, 64 the block as it began, 80 the first convolution's, 96 the picture. B: twice as wide 16 groups, four times as wide 16 + 16 + 1
        A = buffer(nullptr, (size_t)97 * N * 8, 8, D3D11_BIND_UNORDERED_ACCESS); B = buffer(nullptr, (size_t)(16 * 4 + 33 * 16) * N * 8, 8, D3D11_BIND_UNORDERED_ACCESS); if (!A || !B) return false;
        ID3D11UnorderedAccessView* u[2] = {}; if (FAILED(hr = dev->CreateUnorderedAccessView(A, nullptr, &u[0])) || FAILED(hr = dev->CreateUnorderedAccessView(B, nullptr, &u[1]))) return no("the card's memory", hr); ctx->CSSetUnorderedAccessViews(0, 2, u, nullptr);
        D3D11_BUFFER_DESC d = {sizeof(Args), D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER}; if (FAILED(hr = dev->CreateBuffer(&d, nullptr, &cb))) return no("the card's memory", hr); ctx->CSSetConstantBuffers(0, 1, &cb);
        D3D11_BUFFER_DESC s = {(UINT)(16 * N * 8), D3D11_USAGE_STAGING, 0, D3D11_CPU_ACCESS_READ}; if (FAILED(hr = dev->CreateBuffer(&s, nullptr, &back))) return no("the card's memory", hr);
        return weights(bin);
    }
    void go(const Conv& c, uint32_t W, uint32_t H, uint32_t S, uint32_t from, uint32_t srcB, uint32_t to, uint32_t dstB, bool leaky)
    {
        const Args x = {W, H, S, c.in, from, to, c.weights, c.bias, srcB, dstB, leaky, 0, 0.f, 0, 0, 0}; ctx->UpdateSubresource(cb, 0, nullptr, &x, 0, 0); ctx->CSSetShader(conv, nullptr, 0); ctx->Dispatch((W + 7) / 8, (H + 7) / 8, c.out);
    }
    void add(float a, uint32_t from, uint32_t from2, uint32_t to, uint32_t n)
    {
        const Args x = {0, 0, 0, 0, from, to, 0, 0, 0, 0, 0, n, a, from2, 0, 0}; ctx->UpdateSubresource(cb, 0, nullptr, &x, 0, 0); ctx->CSSetShader(axpy, nullptr, 0); ctx->Dispatch(n < 32768 ? (n + 63) / 64 : 512, (n + 32767) / 32768, 1);
    }
    bool tile(const Image& im, int x0, int y0, int w, int h, Image& out)      // w x h texels at x0, y0, and what stands around them
    {
        const uint32_t W = w + 2 * PAD, H = h + 2 * PAD, P = W * H; std::vector<uint16_t> px((size_t)P * 4, 0);
        for (uint32_t y = 0; y < H; y++) for (uint32_t x = 0; x < W; x++) { const int sx = std::max(0, std::min((int)im.w - 1, x0 + (int)x - PAD)), sy = std::max(0, std::min((int)im.h - 1, y0 + (int)y - PAD)); const uint8_t* q = &im.px[((size_t)sy * im.w + sx) * 4]; for (int c = 0; c < 3; c++) px[((size_t)y * W + x) * 4 + c] = dx_half(q[c] / 255.f); }
        const D3D11_BOX in = {96u * N * 8, 0, 0, 96u * N * 8 + P * 8, 1, 1}; ctx->UpdateSubresource(A, 0, &in, px.data(), 0, 0);
        size_t k = 0; const uint32_t g = P; const bool slow = soft;
        go(net[k++], W, H, 0, 96 * N, 0, 80 * N, 0, false); add(0, 0, 80 * N, 0, 16 * P);
        for (int b = 0; b < BLOCKS; b++) { add(0, 0, 0, 64 * N, 16 * P);
            for (int r = 0; r < 3; r++) { for (uint32_t c = 0; c < 5; c++) go(net[k++], W, H, 0, 0, 0, c < 4 ? (16 + 8 * c) * g : 48 * N, 0, c < 4); add(.2f, 48 * N, 0, 0, 16 * P); ctx->Flush(); if (slow) wait(); }
            add(.2f, 0, 64 * N, 0, 16 * P); }
        go(net[k++], W, H, 0, 0, 0, 48 * N, 0, false); add(1, 48 * N, 80 * N, 0, 16 * P); ctx->Flush();
        const uint32_t u2 = 64 * N, u3 = u2 + 256 * N, last = u3 + 256 * N;
        go(net[k++], W * 2, H * 2, 1, 0, 0, 0, 1, true); ctx->Flush(); go(net[k++], W * 4, H * 4, 1, 0, 1, u2, 1, true); ctx->Flush(); go(net[k++], W * 4, H * 4, 0, u2, 1, u3, 1, true); ctx->Flush(); go(net[k++], W * 4, H * 4, 0, u3, 1, last, 1, false);
        const D3D11_BOX o = {last * 8u, 0, 0, (last + 16 * P) * 8u, 1, 1}; ctx->CopySubresourceRegion(back, 0, 0, 0, 0, B, 0, &o); D3D11_MAPPED_SUBRESOURCE m; const HRESULT hr = ctx->Map(back, 0, D3D11_MAP_READ, 0, &m);
        if (FAILED(hr)) return no("the card stopped", dev->GetDeviceRemovedReason());
        const uint16_t* p = (const uint16_t*)m.pData; for (int y = 0; y < h * 4; y++) for (int x = 0; x < w * 4; x++) { const uint16_t* q = p + ((size_t)(y + PAD * 4) * W * 4 + x + PAD * 4) * 4; uint8_t* t = &out.px[((size_t)(y0 * 4 + y) * out.w + x0 * 4 + x) * 4]; for (int c = 0; c < 3; c++) { const float v = dx_float(q[c]) * 255.f + .5f; t[c] = (uint8_t)(v > 0 ? v < 255 ? v : 255 : 0); } }
        ctx->Unmap(back, 0); const HRESULT gone = dev->GetDeviceRemovedReason(); return gone == S_OK || no("the card stopped", gone);
    }
    void wait() { D3D11_QUERY_DESC q = {D3D11_QUERY_EVENT}; ID3D11Query* e = nullptr; if (FAILED(dev->CreateQuery(&q, &e))) return; ctx->End(e); BOOL done = FALSE; for (int i = 0; i < 60000 && ctx->GetData(e, &done, sizeof done, 0) == S_FALSE; i++) Sleep(1); e->Release(); }
    bool picture(const Image& im, Image& out, int quiet)
    {
        out.w = im.w * 4; out.h = im.h * 4; out.px.assign((size_t)out.w * out.h * 4, 255);
        for (int y = 0; y < (int)im.h; y += T) for (int x = 0; x < (int)im.w; x += T) { if (!tile(im, x, y, std::min<int>(T, im.w - x), std::min<int>(T, im.h - y), out)) return false; if (quiet) Sleep(2); }
        bool clear = false; for (size_t i = 3; i < im.px.size() && !clear; i += 4) clear = im.px[i] != 255;
        if (clear) { const Pl a = up(channel(im, 3), 4, Edge{false, false}); for (size_t i = 0; i < a.v.size(); i++) out.px[i * 4 + 3] = (uint8_t)std::lround(std::max(0.f, std::min(255.f, a.v[i]))); }
        return true;
    }
};
