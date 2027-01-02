// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * rsx_names_draw.h: names that burn, on the card (what comes in: rsx_names.h; the formulas: rsx_names.hlsl). Included once, by rsx_live_draw.c, behind rsx_aura_draw.h; rsx_names_letters.h knows the draws.
 *
 * In place of the title's draw of a marked name, at its turn (so a box or a question lies over it as before): its letters into a strip of their own, always as large, whatever the screen; the glow round them, blurred
 * twice, into a smaller one; one quad round the name into the title's picture. Then the title's next draw binds all of its own anew (g_bs). Nothing at all happens in a frame without marks.
 *   LD_NAMES_TEST=log            what the letter draws look like, every 300 frames; off: the title's own draw in the mark's color
 *   LD_NAMES_HLSL=<file>         for tests: the shaders out of this file, again whenever it has changed
 */
#ifndef RSX_NAMES_DRAW_H
#define RSX_NAMES_DRAW_H
#include "rsx_names_params.h"
#include "rsx_names_hlsl.h"
enum { NM_LETTER, NM_GLOW, NM_NAME, NM_NAME16, NM_PSOS };      /* the last two: the quad, into a picture of 8 and of 16 bits */
enum { NM_FRAMES = 8, NM_MOST = 64, NM_ROW = 768 };            /* what the card may still read; names a frame; bytes of one */
typedef struct names_cb { float corner[2][4], a[4], b[4], c[3][4], letter[NAMES_LETTERS][4], pic[NAMES_LETTERS][4]; } names_cb;
typedef char names_cb_fits[sizeof(names_cb) <= NM_ROW ? 1 : -1];
static int g_ld_name;           /* the draw being set up is a marked name: how many letters it has (rsx_names_letters.h); else 0 */
static names_cb g_ld_name_cb;   /* .. with everything but its place on the screen */
static struct { SRWLOCK lock; rsx_name s[RSX_NAMES]; volatile int n;
    volatile LONG state;        /* 0 nothing, 1 being made, 2 there, 3 cannot be */
    ID3D12PipelineState* pso[NM_PSOS]; ID3D12RootSignature* rs; ID3D12Resource *strip, *halo, *cb; u8* cb_map; ID3D12DescriptorHeap* rtv; int srv; u32 frame, used, turn; } g_names = { SRWLOCK_INIT };
static const char* const g_names_entry[] = { "vs_letter", "ps_letter", "vs_all", "ps_glow", "vs_name", "ps_name" };

static int ld_names_shaders(void) { return (int)(sizeof g_names_entry / sizeof *g_names_entry); }
static HRESULT ld_names_shader(int i, ID3DBlob** out, ID3DBlob** err)      /* for ld_own_shader */
{
    if (i < 0 || i >= ld_names_shaders()) return S_FALSE; return ld_compile(g_names_hlsl, sizeof g_names_hlsl - 1u, "names", NULL, NULL, g_names_entry[i], g_names_entry[i][0] == 'v' ? "vs_5_0" : "ps_5_0", 0, 0, out, err);
}
static int names_pso_of(const ID3D12PipelineState* p) { for (int i = 0; i < NM_PSOS; i++) if (p && p == g_names.pso[i]) return i; return -1; }

static int names_pipelines(ID3D12PipelineState** out, const char* text, size_t n)
{
    for (int i = 0; i < NM_PSOS; i++) {
        ID3DBlob *vs = NULL, *ps = NULL, *err = NULL; const int e = i < NM_NAME ? i * 2 : 4; HRESULT hr = ld_compile(text, n, "names", NULL, NULL, g_names_entry[e], "vs_5_0", 0, 0, &vs, &err); if (SUCCEEDED(hr)) hr = ld_compile(text, n, "names", NULL, NULL, g_names_entry[e + 1], "ps_5_0", 0, 0, &ps, &err);
        if (SUCCEEDED(hr)) {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC p = {0}; D3D12_RENDER_TARGET_BLEND_DESC* const b = &p.BlendState.RenderTarget[0]; p.pRootSignature = g_names.rs;
            p.VS.pShaderBytecode = vs->lpVtbl->GetBufferPointer(vs); p.VS.BytecodeLength = vs->lpVtbl->GetBufferSize(vs); p.PS.pShaderBytecode = ps->lpVtbl->GetBufferPointer(ps); p.PS.BytecodeLength = ps->lpVtbl->GetBufferSize(ps);
            b->RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; if (i != NM_GLOW) { b->BlendEnable = TRUE; b->SrcBlend = b->SrcBlendAlpha = D3D12_BLEND_ONE; b->DestBlend = b->DestBlendAlpha = i == NM_LETTER ? D3D12_BLEND_ONE : D3D12_BLEND_INV_SRC_ALPHA; b->BlendOp = b->BlendOpAlpha = i == NM_LETTER ? D3D12_BLEND_OP_MAX : D3D12_BLEND_OP_ADD; }
            p.SampleMask = ~0u; p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; p.RasterizerState.DepthClipEnable = TRUE; p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; p.NumRenderTargets = 1; p.SampleDesc.Count = 1;
            p.RTVFormats[0] = i == NM_LETTER ? DXGI_FORMAT_R8_UNORM : i == NM_GLOW ? DXGI_FORMAT_R8G8_UNORM : i == NM_NAME ? DXGI_FORMAT_R8G8B8A8_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT; hr = g.dev->lpVtbl->CreateGraphicsPipelineState(g.dev, &p, &IID_ID3D12PipelineState, (void**)&out[i]);
        }
        if (FAILED(hr)) fprintf(stderr, "[names] %s: hr=0x%08lX %s\n", g_names_entry[e + 1], (unsigned long)hr, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "");
        if (vs) vs->lpVtbl->Release(vs); if (ps) ps->lpVtbl->Release(ps); if (err) err->lpVtbl->Release(err); if (FAILED(hr)) { for (int k = 0; k < i; k++) TMFX_DROP(out[k]); return 0; }
    }
    return 1;
}
static ID3D12Resource* names_picture(u32 w, u32 h, DXGI_FORMAT f)
{
    ID3D12Resource* o = NULL; D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = f; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    return SUCCEEDED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, NULL, &IID_ID3D12Resource, (void**)&o)) ? o : NULL;
}
static DWORD WINAPI names_make(void* none_)
{
    (void)none_; const ULONGLONG t0 = GetTickCount64(); int ok = 0; D3D12_RANGE none = {0};
    D3D12_DESCRIPTOR_RANGE r = { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 3, 0, 0, 0 }; D3D12_ROOT_PARAMETER rp[2] = {{0}}; rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[1].DescriptorTable.NumDescriptorRanges = 1; rp[1].DescriptorTable.pDescriptorRanges = &r;
    D3D12_STATIC_SAMPLER_DESC s = {0}; s.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; s.AddressU = s.AddressV = s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_BORDER; s.BorderColor = D3D12_STATIC_BORDER_COLOR_TRANSPARENT_BLACK; s.MaxLOD = D3D12_FLOAT32_MAX; s.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
    D3D12_ROOT_SIGNATURE_DESC d = { 2, rp, 1, &s, D3D12_ROOT_SIGNATURE_FLAG_NONE }; ID3DBlob *sig = NULL, *err = NULL; HRESULT hr = D3D12SerializeRootSignature(&d, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err); if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateRootSignature(g.dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&g_names.rs);
    if (sig) sig->lpVtbl->Release(sig); if (err) err->lpVtbl->Release(err);
    D3D12_DESCRIPTOR_HEAP_DESC hd = {0}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 2; if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_names.rtv);
    if (SUCCEEDED(hr)) { g_names.strip = names_picture(NAMES_STRIP_W, NAMES_STRIP_H, DXGI_FORMAT_R8_UNORM); g_names.halo = names_picture(NAMES_STRIP_W / 2, NAMES_STRIP_H / 2, DXGI_FORMAT_R8G8_UNORM); g_names.cb = storm_buffer((UINT64)NM_FRAMES * NM_MOST * NM_ROW, D3D12_HEAP_TYPE_UPLOAD); }
    if (g_names.strip && g_names.halo && g_names.cb && SUCCEEDED(g_names.cb->lpVtbl->Map(g_names.cb, 0, &none, (void**)&g_names.cb_map)) && names_pipelines(g_names.pso, g_names_hlsl, sizeof g_names_hlsl - 1u)) {
        D3D12_CPU_DESCRIPTOR_HANDLE h; g_names.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_names.rtv, &h); g.dev->lpVtbl->CreateRenderTargetView(g.dev, g_names.strip, NULL, h); h.ptr += g.dev->lpVtbl->GetDescriptorHandleIncrementSize(g.dev, D3D12_DESCRIPTOR_HEAP_TYPE_RTV); g.dev->lpVtbl->CreateRenderTargetView(g.dev, g_names.halo, NULL, h); ok = 1; }
    fprintf(stderr, ok ? "[names] names that burn: made in %llu ms\n" : "[names] the card's driver refuses something: names in one color (%llu ms)\n", (unsigned long long)(GetTickCount64() - t0)); InterlockedExchange(&g_names.state, ok ? 2 : 3); return 0;
}
static int names_ready(void)
{
    if (g_names.state == 2) return 1; static int off = -1; if (off < 0) { const char* const e = getenv("LD_NAMES_TEST"); off = e && !strcmp(e, "off"); } if (off || g_names.state || !g.ready) return 0; if (InterlockedCompareExchange(&g_names.state, 1, 0)) return 0;
    const HANDLE t = CreateThread(NULL, 0, names_make, NULL, 0, NULL); if (t) { SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(t); } else InterlockedExchange(&g_names.state, 3); return 0;
}
static void names_reload(void)      /* LD_NAMES_HLSL */
{
    static const char* file; static int once; static u64 when; if (!once) { once = 1; file = getenv("LD_NAMES_HLSL"); } if (!file || g_ld_frames % 30u) return; WIN32_FILE_ATTRIBUTE_DATA a; if (!GetFileAttributesExA(file, GetFileExInfoStandard, &a)) return;
    const u64 now = (u64)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime; if (now == when) return; when = now; FILE* f = fopen(file, "rb"); if (!f) return; static char text[1 << 17]; const size_t n = fread(text, 1, sizeof text - 1, f); fclose(f); text[n] = 0;
    ID3D12PipelineState* p[NM_PSOS] = {0}; if (names_pipelines(p, text, n)) { memcpy(g_names.pso, p, sizeof p); fprintf(stderr, "[names] shaders of %s\n", file); }      /* the old ones stay: a test */
}
/* The name of g_ld_name_cb in place of the title's draw. corner: its quad in the picture; rtv, port, cut: what the title has bound; letters: the letter picture's place among the descriptors. */
static int names_draw(const float corner[2][4], float fade, D3D12_CPU_DESCRIPTOR_HANDLE rtv, int sixteen, const D3D12_VIEWPORT* port, const D3D12_RECT* cut, u32 letters)
{
    if (g_names.frame != g_ld_frames) { g_names.frame = g_ld_frames; g_names.used = 0; g_names.turn = (g_names.turn + 1u) % NM_FRAMES; names_reload(); } if (g_names.used >= NM_MOST) return 0;
    if (!g_names.srv) { g_names.srv = 1; srv_write(SRV_NAMES_BASE, g_names.strip); srv_write(SRV_NAMES_BASE + 1u, g_names.halo); }
    u32 slots[SRV_TABLE_SIZE]; for (u32 i = 0; i < SRV_TABLE_SIZE; i++) slots[i] = SRV_WHITE; slots[0] = letters; slots[1] = SRV_NAMES_BASE; slots[2] = SRV_NAMES_BASE + 1u; const D3D12_GPU_DESCRIPTOR_HANDLE table = srv_table_make(slots);
    names_cb* const c = &g_ld_name_cb; memcpy(c->corner, corner, sizeof c->corner); c->a[2] = fade; const u32 at = (g_names.turn * NM_MOST + g_names.used++) * NM_ROW; memcpy(g_names.cb_map + at, c, sizeof *c);
    ID3D12DescriptorHeap* heaps[] = { g.srv_heap, g.smp_heap }; g.list->lpVtbl->SetDescriptorHeaps(g.list, 2, heaps); g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_names.rs); g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 0, g_names.cb->lpVtbl->GetGPUVirtualAddress(g_names.cb) + at);
    g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 1, table); g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    D3D12_CPU_DESCRIPTOR_HANDLE h; g_names.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_names.rtv, &h); const D3D12_RESOURCE_STATES see = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, draw = D3D12_RESOURCE_STATE_RENDER_TARGET; static const float nothing[4] = {0};
    const float wide = (c->a[0] + 2 * c->b[3]) * c->b[0] + 2; const LONG used = wide < NAMES_STRIP_W ? (LONG)wide + 1 : NAMES_STRIP_W;
    { const D3D12_VIEWPORT p = { 0, 0, NAMES_STRIP_W, NAMES_STRIP_H, 0, 1 }; const D3D12_RECT r = { 0, 0, NAMES_STRIP_W, NAMES_STRIP_H }; tmfx_state(g_names.strip, see, draw); g.list->lpVtbl->OMSetRenderTargets(g.list, 1, &h, FALSE, NULL); g.list->lpVtbl->RSSetViewports(g.list, 1, &p); g.list->lpVtbl->RSSetScissorRects(g.list, 1, &r);
      g.list->lpVtbl->ClearRenderTargetView(g.list, h, nothing, 0, NULL); g.list->lpVtbl->SetPipelineState(g.list, g_names.pso[NM_LETTER]); g.list->lpVtbl->DrawInstanced(g.list, 6u * (UINT)g_ld_name, 1, 0, 0); tmfx_state(g_names.strip, draw, see); }
    { const D3D12_VIEWPORT p = { 0, 0, NAMES_STRIP_W / 2, NAMES_STRIP_H / 2, 0, 1 }; const D3D12_RECT r = { 0, 0, (used + 1) / 2, NAMES_STRIP_H / 2 }; h.ptr += g.dev->lpVtbl->GetDescriptorHandleIncrementSize(g.dev, D3D12_DESCRIPTOR_HEAP_TYPE_RTV); tmfx_state(g_names.halo, see, draw); g.list->lpVtbl->OMSetRenderTargets(g.list, 1, &h, FALSE, NULL); g.list->lpVtbl->RSSetViewports(g.list, 1, &p); g.list->lpVtbl->RSSetScissorRects(g.list, 1, &r);
      g.list->lpVtbl->ClearRenderTargetView(g.list, h, nothing, 0, NULL); g.list->lpVtbl->SetPipelineState(g.list, g_names.pso[NM_GLOW]); g.list->lpVtbl->DrawInstanced(g.list, 3, 1, 0, 0); tmfx_state(g_names.halo, draw, see); }
    g.list->lpVtbl->OMSetRenderTargets(g.list, 1, &rtv, FALSE, NULL); g.list->lpVtbl->RSSetViewports(g.list, 1, port); g.list->lpVtbl->RSSetScissorRects(g.list, 1, cut); g.list->lpVtbl->SetPipelineState(g.list, g_names.pso[sixteen ? NM_NAME16 : NM_NAME]); g.list->lpVtbl->DrawInstanced(g.list, 6, 1, 0, 0);
    g_bs.epoch = g_ld_bind_epoch - 1u; ld_own_drew(OWN_NAMES); return 1;      /* the title's next draw binds everything anew */
}
void rsx_live_draw_names(const rsx_name* s, int n)
{
    n = n < 0 || !s ? 0 : n > RSX_NAMES ? RSX_NAMES : n; AcquireSRWLockExclusive(&g_names.lock); if (n) memcpy(g_names.s, s, (size_t)n * sizeof *s); g_names.n = n; ReleaseSRWLockExclusive(&g_names.lock);
}
#endif
