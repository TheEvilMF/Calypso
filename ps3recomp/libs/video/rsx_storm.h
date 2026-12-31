// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_storm.h: a tornado as a body of dust (Twister's Tornado Spin, Tornado Cyclone and Dust Devil). Included once, by rsx_live_draw.c, whose own data it works on.
 *
 * The title's hooks say for each of its frames where storms stand and how far they have come (rsx_live_draw_storms). The finishing chain draws them into the light of the
 * scene, behind motion blur and the title's particles, before glow and tone curve, for every player's view: first what flies in the storm (planks, sheet metal, tyres,
 * lumps of road, branches, paper), into the title's own depth buffer; then rays through the dust at half the scene's size (a third for who is in it: storm_grain); then that over the scene, with the storm's
 * shadow and the dust it draws in along the ground; at last its lightning. The shaders: rsx_storm.hlsl. The light is the title's own: sun, sky and ground of the place.
 *
 *   LD_STORM=0             none of this is made; rsx_live_draw_storms says so, and the title's hooks draw the storm with particles
 *   LD_STORM_HLSL=<file>   for tests: the shaders out of this file, again whenever it has changed
 *   LD_STORM_DUMP=<folder> for tests: when <folder>\now is there, the scene without the storm goes to <folder>\storm_<n>.bin (storm_dump), then `now` goes
 */
#ifndef RSX_STORM_H
#define RSX_STORM_H
#include "rsx_storm_params.h"
#include "rsx_storm_hlsl.h"

enum { STORM_PIECE, STORM_MARCH, STORM_LAY, STORM_BOLT, STORM_COVER, STORM_DYE, STORM_PSOS };
enum { STORM_SETS = 8, STORM_FRAMES = 8, STORM_ROW = 1024 };
#define STORM_READ (D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE)
/* The title (EBOOT 1.06): its cameras, four frames of them (rsx_upscale_motion.h), and the light of the place. */
#define TM_VIEWS 0x0194DA90u
#define TM_VIEWS_STEP 0x2D70u
#define TM_SUN_WAY 0x0196BF80u           /* the way the sunlight goes */
#define TM_SUN_LIGHT 0x0196BFC0u
#define TM_SUN_ON 0x00F6BC9Cu
#define TM_SKY_LIGHT 0x0196BF60u
#define TM_GROUND_LIGHT 0x0196BF70u
#define TM_MAP 0x0121B620u               /* 1 .. 20, which place it is; 4 = Metro Square, the one with snow */
#define TM_MAP_NOW 0x016519D7u           /* a byte: the same, in a room */

static D3D12_CPU_DESCRIPTOR_HANDLE dsv_handle(u32 slot);      /* rsx_live_draw.c, further down */
static SRWLOCK g_storm_lock = SRWLOCK_INIT;
static struct { u32 frame; int n; rsx_storm s[RSX_STORMS]; } g_storm_set[STORM_SETS]; static u32 g_storm_put;
static struct {
    volatile LONG state;                 /* 0 nobody has asked, 1 being made, 2 there, 3 there will be none */
    ID3D12RootSignature* rs; ID3D12PipelineState* pso[STORM_PSOS];
    ID3D12Resource *noise, *from, *cb, *c, *d; u8* cb_map; u32 w, h, at, filled;      /* c, d: the storm at half the size, its light; how far away the surface behind it is, and its front; filled: the noise has been copied, counted with the lost frames */
    ID3D12Resource* dye; struct { float seed, age; u32 n, last; } dyed[RSX_STORMS * 4];      /* the colour of the ground each storm stands on and, under it, how bright the picture is behind it and all over: one column for each storm in each view; whose it is, how often it has been looked at */
    ID3D12DescriptorHeap* rtv; UINT step;
    volatile u32 seen;                   /* the last frame in which a storm could be drawn */
    ID3D12Resource *back[2]; u32 back_at; UINT pitch[2]; storm_dump head; u32 n_dump;
} g_storm;

static HRESULT ld_storm_shader(int i, ID3DBlob** out, ID3DBlob** err)      /* for ld_own_shader; S_FALSE = no more */
{
    static const char* const entry[] = { "vs", "vs_piece", "vs_bolt", "ps_piece", "ps_storm", "ps_lay", "ps_bolt", "ps_cover", "ps_dye" }; typedef char storm_count[sizeof entry / sizeof *entry == LD_STORM_SHADERS ? 1 : -1]; const char* const e = getenv("LD_STORM");
    return i >= (int)(sizeof entry / sizeof *entry) || (e && *e == '0') ? S_FALSE : ld_compile(g_storm_hlsl, sizeof g_storm_hlsl - 1u, "storm", NULL, NULL, entry[i], i < 3 ? "vs_5_0" : "ps_5_0", 0, 0, out, err);
}
static char* storm_file(size_t* n, u64* when)
{
    const char* const p = getenv("LD_STORM_HLSL"); WIN32_FILE_ATTRIBUTE_DATA a; if (!p || !*p || !GetFileAttributesExA(p, GetFileExInfoStandard, &a)) return NULL;
    const u64 t = (u64)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime; if (t == *when) return NULL;
    FILE* f = fopen(p, "rb"); if (!f) return NULL; char* s = (char*)malloc(a.nFileSizeLow + 1u); *n = s ? fread(s, 1, a.nFileSizeLow, f) : 0; fclose(f); *when = t; return s;
}
static int storm_pipelines(ID3D12PipelineState* out[STORM_PSOS], const char* text, size_t n)      /* text NULL: ours */
{
    static const struct { const char *vs, *ps; } way[STORM_PSOS] = { { "vs_piece", "ps_piece" }, { "vs", "ps_storm" }, { "vs", "ps_lay" }, { "vs_bolt", "ps_bolt" }, { "vs", "ps_cover" }, { "vs", "ps_dye" } };
    for (int i = 0; i < STORM_PSOS; i++) {
        ID3DBlob *vs = NULL, *ps = NULL, *err = NULL; HRESULT hr = ld_compile(text ? text : g_storm_hlsl, text ? n : sizeof g_storm_hlsl - 1u, "storm", NULL, NULL, way[i].vs, "vs_5_0", 0, 0, &vs, &err);
        if (SUCCEEDED(hr)) hr = ld_compile(text ? text : g_storm_hlsl, text ? n : sizeof g_storm_hlsl - 1u, "storm", NULL, NULL, way[i].ps, "ps_5_0", 0, 0, &ps, &err);
        if (SUCCEEDED(hr)) {
            D3D12_GRAPHICS_PIPELINE_STATE_DESC p = {0}; D3D12_RENDER_TARGET_BLEND_DESC* const b = &p.BlendState.RenderTarget[0];
            p.pRootSignature = g_storm.rs; p.VS.pShaderBytecode = vs->lpVtbl->GetBufferPointer(vs); p.VS.BytecodeLength = vs->lpVtbl->GetBufferSize(vs); p.PS.pShaderBytecode = ps->lpVtbl->GetBufferPointer(ps); p.PS.BytecodeLength = ps->lpVtbl->GetBufferSize(ps);
            b->RenderTargetWriteMask = i == STORM_MARCH || i == STORM_COVER || i == STORM_DYE ? D3D12_COLOR_WRITE_ENABLE_ALL : 7; p.BlendState.IndependentBlendEnable = TRUE; p.BlendState.RenderTarget[1].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
            if (i >= STORM_LAY) { b->BlendEnable = TRUE; b->SrcBlend = b->SrcBlendAlpha = D3D12_BLEND_ONE; b->DestBlend = b->DestBlendAlpha = i == STORM_LAY || i == STORM_DYE ? D3D12_BLEND_INV_SRC_ALPHA : D3D12_BLEND_ONE; b->BlendOp = b->BlendOpAlpha = i == STORM_COVER ? D3D12_BLEND_OP_MAX : D3D12_BLEND_OP_ADD; }
            p.SampleMask = ~0u; p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; p.RasterizerState.DepthClipEnable = TRUE;
            if (i == STORM_PIECE) { p.DepthStencilState.DepthEnable = TRUE; p.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL; p.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL; p.DSVFormat = DXGI_FORMAT_D32_FLOAT_S8X24_UINT; }
            p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; p.NumRenderTargets = i == STORM_MARCH ? 2 : 1; p.RTVFormats[0] = i == STORM_COVER ? DXGI_FORMAT_R8_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT; if (i == STORM_MARCH) p.RTVFormats[1] = DXGI_FORMAT_R16G16_FLOAT; p.SampleDesc.Count = 1;
            hr = g.dev->lpVtbl->CreateGraphicsPipelineState(g.dev, &p, &IID_ID3D12PipelineState, (void**)&out[i]);
        }
        if (FAILED(hr)) fprintf(stderr, "[storm] %s: hr=0x%08lX %s\n", way[i].ps, (unsigned long)hr, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "");
        if (vs) vs->lpVtbl->Release(vs); if (ps) ps->lpVtbl->Release(ps); if (err) err->lpVtbl->Release(err);
        if (FAILED(hr)) { for (int k = 0; k < i; k++) TMFX_DROP(out[k]); return 0; }
    }
    return 1;
}
static ID3D12Resource* storm_buffer(UINT64 bytes, D3D12_HEAP_TYPE heap)
{
    ID3D12Resource* o = NULL; D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = heap; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = bytes; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    return SUCCEEDED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, heap == D3D12_HEAP_TYPE_UPLOAD ? D3D12_RESOURCE_STATE_GENERIC_READ : D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void**)&o)) ? o : NULL;
}
static int storm_targets(u32 w, u32 h)      /* at least this size */
{
    if (g_storm.c && g_storm.w >= w && g_storm.h >= h) return 1; if (w < g_storm.w) w = g_storm.w; if (h < g_storm.h) h = g_storm.h;
    ID3D12Resource* t[2] = {0}; D3D12_CPU_DESCRIPTOR_HANDLE rh; g_storm.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_storm.rtv, &rh);
    for (int i = 0; i < 2; i++) {
        D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = i ? DXGI_FORMAT_R16G16_FLOAT : DXGI_FORMAT_R16G16B16A16_FLOAT; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        if (FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, NULL, &IID_ID3D12Resource, (void**)&t[i]))) { TMFX_DROP(t[0]); return 0; }
    }
    if (g_storm.c) { ld_replay_drain(); retire_texture(g_storm.c); retire_texture(g_storm.d); }
    g_storm.c = t[0]; g_storm.d = t[1]; g_storm.w = w; g_storm.h = h; for (int i = 0; i < 2; i++, rh.ptr += g_storm.step) g.dev->lpVtbl->CreateRenderTargetView(g.dev, t[i], NULL, rh);
    return 1;
}
static DWORD WINAPI storm_make(void* none_)
{
    (void)none_; int ok = 0; const ULONGLONG t0 = GetTickCount64(); D3D12_DESCRIPTOR_RANGE r = {0}; r.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r.NumDescriptors = 6;
    D3D12_ROOT_PARAMETER rp[2] = {0}; rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[1].DescriptorTable.NumDescriptorRanges = 1; rp[1].DescriptorTable.pDescriptorRanges = &r;
    D3D12_STATIC_SAMPLER_DESC sm[2] = {0}; for (int i = 0; i < 2; i++) { sm[i].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; sm[i].AddressU = sm[i].AddressV = sm[i].AddressW = i ? D3D12_TEXTURE_ADDRESS_MODE_CLAMP : D3D12_TEXTURE_ADDRESS_MODE_WRAP; sm[i].MaxLOD = D3D12_FLOAT32_MAX; sm[i].ShaderRegister = (UINT)i; sm[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL; }
    D3D12_ROOT_SIGNATURE_DESC rd = {0}; rd.NumParameters = 2; rd.pParameters = rp; rd.NumStaticSamplers = 2; rd.pStaticSamplers = sm; ID3DBlob *sig = NULL, *err = NULL;
    HRESULT hr = D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err); if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateRootSignature(g.dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&g_storm.rs); if (sig) sig->lpVtbl->Release(sig); if (err) err->lpVtbl->Release(err);
    D3D12_DESCRIPTOR_HEAP_DESC hd = {0}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 3; if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_storm.rtv);
    g_storm.step = g.dev->lpVtbl->GetDescriptorHandleIncrementSize(g.dev, D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    if (SUCCEEDED(hr)) {
        D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = RSX_STORMS * 4; d.Height = 2; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        hr = g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, STORM_READ, NULL, &IID_ID3D12Resource, (void**)&g_storm.dye);
        if (SUCCEEDED(hr)) { D3D12_CPU_DESCRIPTOR_HANDLE rh; g_storm.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_storm.rtv, &rh); rh.ptr += 2u * g_storm.step; g.dev->lpVtbl->CreateRenderTargetView(g.dev, g_storm.dye, NULL, rh); }
    }
    if (SUCCEEDED(hr) && storm_pipelines(g_storm.pso, NULL, 0) && storm_targets(LD_PXA(1280u, ld_scale_out()) / 2u, LD_PX(704u, ld_scale_out()) / 2u)) {
        /* the noise and its smaller levels, each row on 256 bytes */
        D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE3D; d.Width = d.Height = d.DepthOrArraySize = STORM_NOISE; d.MipLevels = 5; d.Format = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1;
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[5]; UINT64 bytes = 0; g.dev->lpVtbl->GetCopyableFootprints(g.dev, &d, 0, 5, 0, fp, NULL, NULL, &bytes); u8 *a = (u8*)malloc(STORM_NOISE * STORM_NOISE * STORM_NOISE * 4u), *m = NULL; D3D12_RANGE none = {0};
        hr = g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void**)&g_storm.noise); g_storm.from = storm_buffer(bytes, D3D12_HEAP_TYPE_UPLOAD); g_storm.cb = storm_buffer(STORM_FRAMES * 4u * RSX_STORMS * STORM_ROW, D3D12_HEAP_TYPE_UPLOAD);
        if (a && SUCCEEDED(hr) && g_storm.from && g_storm.cb && storm_noise(a, STORM_NOISE) && SUCCEEDED(g_storm.cb->lpVtbl->Map(g_storm.cb, 0, &none, (void**)&g_storm.cb_map)) && SUCCEEDED(g_storm.from->lpVtbl->Map(g_storm.from, 0, &none, (void**)&m))) {
            for (u32 l = 0, n = STORM_NOISE; l < 5u; l++, n /= 2u) {
                for (u32 z = 0; z < n; z++) for (u32 y = 0; y < n; y++) memcpy(m + fp[l].Offset + (size_t)fp[l].Footprint.RowPitch * (y + n * z), a + (y + n * z) * n * 4u, n * 4u);
                for (u32 z = 0; z < n / 2u; z++) for (u32 y = 0; y < n / 2u; y++) for (u32 x = 0; x < n / 2u; x++) for (u32 c = 0; c < 4u; c++) { u32 s = 4; for (u32 k = 0; k < 8u; k++) s += a[((2u * x + (k & 1u)) + n * ((2u * y + (k >> 1 & 1u)) + n * (2u * z + (k >> 2)))) * 4u + c]; a[(x + n / 2u * (y + n / 2u * z)) * 4u + c] = (u8)(s / 8u); }
            }
            g_storm.from->lpVtbl->Unmap(g_storm.from, 0, NULL); ok = 1;
        }
        free(a);
    }
    fprintf(stderr, ok ? "[storm] made in %llu ms\n" : "[storm] it cannot be drawn as a body of dust, so particles (%llu ms)\n", (unsigned long long)(GetTickCount64() - t0));
    InterlockedExchange(&g_storm.state, ok ? 2 : 3); return 0;
}
void rsx_live_draw_storms_prepare(void)
{
    const char* const e = getenv("LD_STORM"); if (!g.ready || !rsx_live_draw_tm_gpufx() || InterlockedCompareExchange(&g_storm.state, e && *e == '0' ? 3 : 1, 0) != 0 || (e && *e == '0')) return;
    const HANDLE t = CreateThread(NULL, 0, storm_make, NULL, 0, NULL); if (t) { SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(t); } else InterlockedExchange(&g_storm.state, 3);
}
int rsx_live_draw_storms(uint32_t frame, const rsx_storm* s, int n)
{
    if (n > RSX_STORMS) n = RSX_STORMS; AcquireSRWLockExclusive(&g_storm_lock);
    u32 k = 0; while (k < STORM_SETS && !(g_storm_set[k].frame == frame && g_storm_set[k].n >= 0)) k++; if (k == STORM_SETS) k = g_storm_put++ % STORM_SETS;
    g_storm_set[k].frame = frame; g_storm_set[k].n = n; if (n > 0) memcpy(g_storm_set[k].s, s, sizeof *s * (size_t)n);
    ReleaseSRWLockExclusive(&g_storm_lock); return g_storm.state == 2 && g_ld_frames - g_storm.seen < 30u && rsx_live_draw_tm_gpufx();
}

/* ---- a frame ---- */
static float storm_len2(const float a[3], const float b[3]) { const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return x * x + y * y + z * z; }
/* The part of a view (x0 y0 x1 y1, pixels of the scene) that an upright box of the world covers; 0 = none. A box that reaches behind the camera: all of the view. */
static int storm_box(const storm_params* p, float x, float y, float r, float z0, float z1, float o[4])
{
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }; int behind = 0;
    for (int i = 0; i < 8; i++) {
        const float v[4] = { x + (i & 1 ? r : -r), y + (i & 2 ? r : -r), i & 4 ? z1 : z0, 1 }; float c[4]; for (int k = 0; k < 4; k++) c[k] = v[0] * p->vp[k] + v[1] * p->vp[4 + k] + v[2] * p->vp[8 + k] + v[3] * p->vp[12 + k];
        if (c[3] < 1.0f) { behind++; continue; } const float s[2] = { p->view[0] + (c[0] / c[3] * .5f + .5f) * (p->view[2] - p->view[0]), p->view[1] + (.5f - c[1] / c[3] * .5f) * (p->view[3] - p->view[1]) };
        for (int k = 0; k < 2; k++) { if (s[k] < lo[k]) lo[k] = s[k]; if (s[k] > hi[k]) hi[k] = s[k]; }
    }
    if (behind == 8) return 0; if (behind) { memcpy(o, p->view, 16); return 1; }
    for (int k = 0; k < 2; k++) { o[k] = lo[k] - 3 > p->view[k] ? floorf(lo[k] - 3) : p->view[k]; o[2 + k] = hi[k] + 3 < p->view[2 + k] ? ceilf(hi[k] + 3) : p->view[2 + k]; } return o[2] > o[0] && o[3] > o[1];
}
/* The scene's camera and light, for view v of the title's list at `list` (guest address). */
static void storm_view(storm_params* p, u32 list, u32 v, const ld_tm_view* r, u32 w, u32 h, u32 q)
{
    const u32 a = list + 0x20u + v * 0x340u; float tl[3], tr[3], bl[3], jx = 0, jy = 0; if (g_ups_on) ups_shift(&jx, &jy);
    for (u32 i = 0; i < 16u; i++) p->vp[i] = ld_tm_be_float(a + 0x140u + 4u * i);
    p->view[0] = (float)LD_PXA(r->x, q); p->view[1] = (float)LD_PX(r->y, q); p->view[2] = (float)LD_PXA(r->x + r->w, q); p->view[3] = (float)LD_PX(r->y + r->h, q); const float vw = p->view[2] - p->view[0], vh = p->view[3] - p->view[1];
    for (u32 i = 0; i < 3u; i++) { p->eye[i] = ld_tm_be_float(a + 0x310u + 4u * i); bl[i] = ld_tm_be_float(a + 0x2A0u + 4u * i) - p->eye[i]; tr[i] = ld_tm_be_float(a + 0x2C0u + 4u * i) - p->eye[i]; tl[i] = ld_tm_be_float(a + 0x2D0u + 4u * i) - p->eye[i]; }
    for (u32 i = 0; i < 3u; i++) { p->rx[i] = (tr[i] - tl[i]) / vw; p->ry[i] = (bl[i] - tl[i]) / vh; p->r0[i] = tl[i] - p->rx[i] * (p->view[0] + jx) - p->ry[i] * (p->view[1] + jy); }
    const float n = ld_tm_be_float(a + 0x330u), f = ld_tm_be_float(a + 0x334u); p->r0[3] = 1 - f / n; p->rx[3] = f / n; p->pic[0] = (float)w; p->pic[1] = (float)h; p->pic[2] = 2;
    for (int i = 0; i < 4; i++) { p->vp[i * 4] += p->vp[i * 4 + 3] * 2.0f * jx / vw; p->vp[i * 4 + 1] -= p->vp[i * 4 + 3] * 2.0f * jy / vh; }      /* what flies in it is drawn as the scene is: a part of a pixel aside */
    float way[3]; for (u32 i = 0; i < 3u; i++) { way[i] = -ld_tm_be_float(TM_SUN_WAY + 4u * i); p->sunc[i] = vm_base[TM_SUN_ON] ? ld_tm_be_float(TM_SUN_LIGHT + 4u * i) : 0; p->up[i] = ld_tm_be_float(TM_SKY_LIGHT + 4u * i); p->dn[i] = ld_tm_be_float(TM_GROUND_LIGHT + 4u * i); }
    for (u32 i = 0; i < 3u; i++) { if (!(p->sunc[i] >= 0 && p->sunc[i] < 100)) p->sunc[i] = 0; if (!(p->up[i] >= 0 && p->up[i] < 100)) p->up[i] = .3f; if (!(p->dn[i] >= 0 && p->dn[i] < 100)) p->dn[i] = .2f; }
    float l = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]); if (!(l > .1f && l < 10)) { way[0] = way[1] = 0; way[2] = l = 1; } for (int i = 0; i < 3; i++) p->sun[i] = way[i] / l;
    const float s = (p->sunc[0] * .3f + p->sunc[1] * .6f + p->sunc[2] * .1f) * (p->sun[2] > 0 ? p->sun[2] : 0), k = p->up[0] * .3f + p->up[1] * .6f + p->up[2] * .1f; p->sun[3] = s / (s + k + 1e-4f);
}
static void storm_of(storm_params* p, const rsx_storm* s)
{
    memcpy(p->foot, s->foot, 12); p->foot[3] = s->seed; p->size[0] = s->high; p->size[1] = s->narrow; p->size[2] = s->wide; p->size[3] = s->skirt; p->lean[0] = s->lean[0]; p->lean[1] = s->lean[1]; p->lean[2] = s->wind; p->lean[3] = s->turn;
    p->life[0] = s->age; p->life[1] = s->up; p->life[2] = s->gone; p->life[3] = s->thick; p->way[0] = s->speed[0]; p->way[1] = s->speed[1]; p->way[2] = s->burst; p->way[3] = s->ended; memcpy(p->fl, s->flash, sizeof p->fl); storm_flashes(p); memcpy(p->path, s->path, sizeof p->path); p->ry[3] = s->bolt[0]; p->eye[3] = s->bolt[1]; p->up[3] = s->hill[0]; p->dn[3] = s->hill[1];
    { const float lo = s->lit[0] < 0 ? 0 : s->lit[0] > 1 ? 1 : s->lit[0], hi = s->lit[1] < 0 ? 0 : s->lit[1] > 1 ? 1 : s->lit[1]; p->sunc[3] = floorf(lo * 63 + .5f) + hi * .999f; }      /* two in one: sunlight() of the shaders */
}
/* The dust it leaves on its way is seen as well: the part of the view gets larger by the fresh part of the way (trail() of the shaders). */
static int storm_trail(const storm_params* p, const rsx_storm* a, int body, float in[4])
{
    for (int j = 1; j < 16 && a->path[j][3] > .28f; j++) {
        const float *const c = a->path[j], dx = c[0] - a->foot[0], dy = c[1] - a->foot[1], r = a->narrow * 2.4f; float o[4]; if (dx * dx + dy * dy < a->skirt * a->skirt * .2f || storm_len2(c, p->eye) < 28 * 28) continue;      /* under its skirt; before the driver's nose, where it is not drawn */
        if (!storm_box(p, c[0], c[1], r, c[2] - 3, c[2] + r * 1.2f, o)) continue; if (!body) { memcpy(in, o, 16); body = 1; continue; }
        for (int k = 0; k < 2; k++) { if (o[k] < in[k]) in[k] = o[k]; if (o[2 + k] > in[2 + k]) in[2 + k] = o[2 + k]; }
    }
    return body;
}
static void storm_srv(D3D12_GPU_DESCRIPTOR_HANDLE* gh, ID3D12Resource* depth, ID3D12Resource* pic)      /* noise, depth, the storm, its distance, the colour of the ground, the scene (for that colour only) */
{
    const u32 at = tmfx_srv_room(); D3D12_CPU_DESCRIPTOR_HANDLE ch; tmfx.srv->lpVtbl->GetCPUDescriptorHandleForHeapStart(tmfx.srv, &ch); tmfx.srv->lpVtbl->GetGPUDescriptorHandleForHeapStart(tmfx.srv, gh);
    ch.ptr += (SIZE_T)at * tmfx.srv_step; gh->ptr += (UINT64)at * tmfx.srv_step;
    ID3D12Resource* const in[6] = { g_storm.noise, depth, g_storm.c, g_storm.d, g_storm.dye, pic }; D3D12_SHADER_RESOURCE_VIEW_DESC sd = {0}; sd.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sd.Texture2D.MipLevels = 1;
    for (int i = 0; i < 6; i++, ch.ptr += tmfx.srv_step) g.dev->lpVtbl->CreateShaderResourceView(g.dev, in[i], i == 1 ? &sd : NULL, ch);
}
/* Which pixel of g_storm.dye is this storm's in this view; what the ground about its foot looks like is looked for at once when it is new, then slowly, over about .7 s: a car that drives through does not count for much, and its colour does not jump from patch to patch. */
static u32 storm_dyes(storm_params* p, const rsx_storm* a, u32 v)
{
    u32 q = v * RSX_STORMS, i = q; for (; i < (v + 1u) * RSX_STORMS; i++) { if (g_storm.dyed[i].n && g_storm.dyed[i].seed == a->seed) break; if (g_ld_frames - g_storm.dyed[i].last > g_ld_frames - g_storm.dyed[q].last) q = i; }
    if (i < (v + 1u) * RSX_STORMS) q = i; else { g_storm.dyed[q].n = 0; g_storm.dyed[q].seed = a->seed; }
    g_storm.dyed[q].last = g_ld_frames; u32 map = ld_tm_be_u32(TM_MAP); if (!map || map > 20u) map = vm_base[TM_MAP_NOW]; p->dye[0] = (float)q; p->dye[1] = 0; p->dye[2] = g_wx.kind == WX_SNOW || (map == 4u && !g_wx.no_snow) ? 1.f : 0.f;
    const u32 n = g_storm.dyed[q].n; const float past = p->life[0] - g_storm.dyed[q].age, k = past > 0 ? past / .7f : .01f, first = 1.f / (float)(n + 1u); if (n > 3u && past >= 0 && past < .04f) return n;      /* a look every 25th of a second is enough: the card runs empty before the pieces may read what was just drawn */
    g_storm.dyed[q].n++; g_storm.dyed[q].age = p->life[0]; p->dye[1] = first > k ? first : k < .3f ? k : .3f; return n;
}
static void storm_rect(const float r[4], float k) { D3D12_RECT c = { (LONG)floorf(r[0] * k), (LONG)floorf(r[1] * k), (LONG)ceilf(r[2] * k), (LONG)ceilf(r[3] * k) }; g.list->lpVtbl->RSSetScissorRects(g.list, 1, &c); }
static void storm_port(const float r[4], float k) { D3D12_VIEWPORT p = { r[0] * k, r[1] * k, (r[2] - r[0]) * k, (r[3] - r[1]) * k, 0, 1 }; g.list->lpVtbl->RSSetViewports(g.list, 1, &p); }
static void storm_dumps(int scene, ID3D12Resource* depth, const storm_params* p);
/* All storms of this frame into the scene (tmfx.t[scene], readable), whose depth is g.zdepths[zslot] (readable). cover: the particles have been laid over it, the upscaler has their cover. */
static void ld_storm_draw(int scene, u32 zslot, const ld_tm_view* view, u32 nv, u32 q, int cover)
{
    g_storm.seen = g_ld_frames; const u32 want = rsx_upscale_frame(); rsx_storm s[RSX_STORMS]; int n = 0; u32 old = 240;
    AcquireSRWLockShared(&g_storm_lock); for (u32 k = 0; k < STORM_SETS; k++) if (want - g_storm_set[k].frame < old) { old = want - g_storm_set[k].frame; n = g_storm_set[k].n; memcpy(s, g_storm_set[k].s, sizeof *s * (size_t)n); } ReleaseSRWLockShared(&g_storm_lock);
    if (n <= 0) return; u32 list = 0; for (u32 k = 0; k < 4u; k++) if (ld_tm_be_u32(TM_VIEWS + k * TM_VIEWS_STEP) == want) list = TM_VIEWS + k * TM_VIEWS_STEP;
    const u32 w = tmfx.tw[scene], h = tmfx.th[scene]; ID3D12Resource *const pic = tmfx.t[scene], *const depth = g.zdepths[zslot].tex; { static int said; if (!list && !said++) fprintf(stderr, "[storm] frame %u: no camera for the title's frame %u\n", g_ld_frames, want); }
    if (!list || !storm_targets((w + 1u) / 2u, (h + 1u) / 2u)) return;
    { static u64 when; size_t len = 0; char* t = g_ld_frames % 30u == 0 ? storm_file(&len, &when) : NULL; if (t) { ID3D12PipelineState* o[STORM_PSOS] = {0}; if (storm_pipelines(o, t, len)) { memcpy(g_storm.pso, o, sizeof o); fprintf(stderr, "[storm] frame %u: shaders from LD_STORM_HLSL\n", g_ld_frames); } free(t); } }
    if (g_storm.filled != (u32)g_lost.n + 1u) {
        memset(g_storm.dyed, 0, sizeof g_storm.dyed); if (g_storm.filled) tmfx_state(g_storm.noise, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST); g_storm.filled = (u32)g_lost.n + 1u; D3D12_RESOURCE_DESC d; g_storm.noise->lpVtbl->GetDesc(g_storm.noise, &d); D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[5]; g.dev->lpVtbl->GetCopyableFootprints(g.dev, &d, 0, 5, 0, fp, NULL, NULL, NULL);
        for (u32 l = 0; l < 5u; l++) { D3D12_TEXTURE_COPY_LOCATION to = {0}, from = {0}; to.pResource = g_storm.noise; to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; to.SubresourceIndex = l; from.pResource = g_storm.from; from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; from.PlacedFootprint = fp[l]; g.list->lpVtbl->CopyTextureRegion(g.list, &to, 0, 0, 0, &from, NULL); }
        tmfx_state(g_storm.noise, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }
    D3D12_CPU_DESCRIPTOR_HANDLE to, half[2], dye, over = {0}; tmfx.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(tmfx.rtv, &to); to.ptr += (SIZE_T)scene * tmfx.rtv_step; g_storm.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_storm.rtv, &half[0]); half[1].ptr = half[0].ptr + g_storm.step; dye.ptr = half[1].ptr + g_storm.step;
    const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsv_handle(1u + zslot); D3D12_GPU_DESCRIPTOR_HANDLE gh; storm_srv(&gh, depth, pic); const D3D12_GPU_VIRTUAL_ADDRESS cb = g_storm.cb->lpVtbl->GetGPUVirtualAddress(g_storm.cb); g_storm.at = (g_storm.at + 1u) % STORM_FRAMES;
    ld_own_drew(OWN_STORM); g_ld_bind_epoch++; g.list->lpVtbl->SetDescriptorHeaps(g.list, 1, &tmfx.srv); g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_storm.rs); g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 1, gh); g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
#define STORM_DRAW(i, verts, times) do { if (g_gp.on > 0) ld_gp_mark(0xE0000040u + (i)); g.list->lpVtbl->SetPipelineState(g.list, g_storm.pso[i]); if (ld_root_again()) { g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 0, cb + row); g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 1, gh); } g.list->lpVtbl->DrawInstanced(g.list, verts, times, 0, 0); } while (0)      /* both again behind each pipeline: rsx_numbers.h */
    int dumped = 0; LARGE_INTEGER c0; QueryPerformanceCounter(&c0);
    for (u32 v = 0; v < nv; v++) {
        storm_params p; memset(&p, 0, sizeof p); storm_view(&p, list, v, &view[v], w, h, q); int of[RSX_STORMS]; for (int i = 0; i < n; i++) { int k = i; for (; k > 0 && storm_len2(s[of[k - 1]].foot, p.eye) < storm_len2(s[i].foot, p.eye); k--) of[k] = of[k - 1]; of[k] = i; }      /* the farthest first */
        for (int i = 0; i < n; i++) {
            const rsx_storm* const a = &s[of[i]]; storm_of(&p, a); storm_own(&p, a->car); p.pic[2] = storm_grain(&p); const float shrunk = 1 / p.pic[2], lean = sqrtf(a->lean[0] * a->lean[0] + a->lean[1] * a->lean[1]), dust = a->skirt * (1.4f + (a->ended < 1 / 3.f ? a->ended * 3 : 1)), r = (a->wide * 1.8f > dust ? a->wide * 1.8f : dust) + lean * .5f + a->wind, x = a->foot[0] + a->lean[0] * .5f, y = a->foot[1] + a->lean[1] * .5f; float in[4], on[4];
            const float tall = a->high * 1.2f, far_ = p.sun[2] > .3f ? tall / p.sun[2] : tall * 3.3f, steep = sqrtf(a->hill[0] * a->hill[0] + a->hill[1] * a->hill[1]); int body = a->gone < 1 && storm_box(&p, x, y, r, a->foot[2] - 5 - steep * dust, a->foot[2] + tall, in); if (a->gone < 1) body = storm_trail(&p, a, body, in);
            float lo[2] = { a->foot[0] - a->skirt * 2.8f, a->foot[1] - a->skirt * 2.8f }, hi[2] = { a->foot[0] + a->skirt * 2.8f, a->foot[1] + a->skirt * 2.8f };      /* the ground it changes: dust that is drawn in, its shadow, the way it came */
            if (a->gone < 1) for (int k = 0; k < 2; k++) { const float e = a->foot[k] - p.sun[k] * far_; if (e - a->wide < lo[k]) lo[k] = e - a->wide; if (e + a->wide > hi[k]) hi[k] = e + a->wide; }
            for (int j = 0; j < 16; j++) if (a->path[j][3] > 0) for (int k = 0; k < 2; k++) { if (a->path[j][k] - 12 < lo[k]) lo[k] = a->path[j][k] - 12; if (a->path[j][k] + 12 > hi[k]) hi[k] = a->path[j][k] + 12; }
            const float side = (hi[0] - lo[0] > hi[1] - lo[1] ? hi[0] - lo[0] : hi[1] - lo[1]) * .5f; if (!storm_box(&p, (lo[0] + hi[0]) * .5f, (lo[1] + hi[1]) * .5f, side, a->foot[2] - 8 - steep * a->skirt * 2.8f, a->foot[2] + 8 + steep * a->skirt * 2.8f, on)) { if (!body) continue; memcpy(on, in, 16); }
            else if (body) for (int k = 0; k < 2; k++) { if (in[k] < on[k]) on[k] = in[k]; if (in[2 + k] > on[2 + k]) on[2 + k] = in[2 + k]; }
            if (body) for (int k = 0; k < 4; k++) p.part[k] = k < 2 ? floorf(in[k] * shrunk) : ceilf(in[k] * shrunk);
            else p.part[0] = p.part[1] = p.part[2] = p.part[3] = 0;
            const u32 looks = storm_dyes(&p, a, v); if (!dumped) { dumped = 1; storm_dumps(scene, depth, &p); }
            const u32 row = ((g_storm.at * 4u + v) * RSX_STORMS + (u32)i) * STORM_ROW; memcpy(g_storm.cb_map + row, &p, sizeof p); g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 0, cb + row);
            if (p.dye[1] > 0) {
                const float one[4] = { p.dye[0], 0, p.dye[0] + 1, 2 }, none[4] = {0}; const D3D12_RECT r1 = { (LONG)p.dye[0], 0, (LONG)p.dye[0] + 1, 2 }; tmfx_state(g_storm.dye, STORM_READ, D3D12_RESOURCE_STATE_RENDER_TARGET); if (!looks) g.list->lpVtbl->ClearRenderTargetView(g.list, dye, none, 1, &r1);
                g.list->lpVtbl->OMSetRenderTargets(g.list, 1, &dye, FALSE, NULL); storm_port(one, 1); storm_rect(one, 1); STORM_DRAW(STORM_DYE, 3, 1); tmfx_state(g_storm.dye, D3D12_RESOURCE_STATE_RENDER_TARGET, STORM_READ);
            }
            tmfx_state(pic, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
            tmfx_state(depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE); storm_port(p.view, 1); storm_rect(p.view, 1); g.list->lpVtbl->OMSetRenderTargets(g.list, 1, &to, FALSE, &dsv); STORM_DRAW(STORM_PIECE, STORM_PIECE_VERTS, STORM_PIECES); tmfx_state(depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            const float all[4] = { 0, 0, (float)w, (float)h };
            if (body) {
                tmfx_state(g_storm.c, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET); tmfx_state(g_storm.d, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
                g.list->lpVtbl->OMSetRenderTargets(g.list, 2, half, FALSE, NULL); storm_port(all, shrunk); storm_rect(p.part, 1); STORM_DRAW(STORM_MARCH, 3, 1);
                tmfx_state(g_storm.c, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); tmfx_state(g_storm.d, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            }
            g.list->lpVtbl->OMSetRenderTargets(g.list, 1, &to, FALSE, NULL); storm_port(all, 1); storm_rect(on, 1); STORM_DRAW(STORM_LAY, 3, 1);
            if (body) { storm_port(p.view, 1); storm_rect(p.view, 1); STORM_DRAW(STORM_BOLT, STORM_BOLT_VERTS, 3); }
            tmfx_state(pic, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
            if (cover && body && ups_cover(g.list, &over)) { g.list->lpVtbl->OMSetRenderTargets(g.list, 1, &over, FALSE, NULL); storm_port(all, 1); storm_rect(in, 1); STORM_DRAW(STORM_COVER, 3, 1); ups_cover_done(g.list); }
        }
    }
    if (g_gp.on > 0) {      /* what it costs, with LD_GPU_PASSES. While other programs use the card their turns are counted too: then the first quarter of the 240 frames says it, alone on the card the middle one */
        static double all, most; static u32 k; LARGE_INTEGER c1, hz; QueryPerformanceCounter(&c1); QueryPerformanceFrequency(&hz); const double ms = 1e3 * (double)(c1.QuadPart - c0.QuadPart) / (double)hz.QuadPart; all += ms; if (ms > most) most = ms;
        if (++k == 240u) {
            float v[240]; const u32 m = g_gp.n_storm < 240u ? g_gp.n_storm : 240u; for (u32 a = 0; a < m; a++) { u32 b = a; for (; b > 0 && v[b - 1u] > g_gp.storm[a]; b--) v[b] = v[b - 1u]; v[b] = g_gp.storm[a]; }
            fprintf(stderr, "[storm] frame %u: %.3f ms a frame to put it on the card's list, longest %.3f; the card needs at most %.2f ms in a quarter of the frames, %.2f in half of them, %.2f in nine of ten (240 frames, %d storms now)\n", g_ld_frames, all / k, most, m ? v[m / 4u] : 0.f, m ? v[m / 2u] : 0.f, m ? v[m * 9u / 10u] : 0.f, n); all = most = 0; k = 0;
        }
    }
#undef STORM_DRAW
}
/* ---- for the bench ---- */
static void storm_dumps(int scene, ID3D12Resource* depth, const storm_params* p)
{
    static const char* dir = (const char*)1; if (dir == (const char*)1) dir = getenv("LD_STORM_DUMP"); if (!dir || !*dir) return; char now[MAX_PATH]; snprintf(now, sizeof now, "%s\\now", dir);
    const u32 w = tmfx.tw[scene], h = tmfx.th[scene]; const UINT pitch[2] = { (w * 8u + 255u) & ~255u, (w * 4u + 255u) & ~255u };
    if (g_storm.back_at && g_ld_frames - g_storm.back_at > 8u) {
        char fn[MAX_PATH]; snprintf(fn, sizeof fn, "%s\\storm_%02u.bin", dir, g_storm.n_dump++); FILE* f = fopen(fn, "wb");
        if (f) { fwrite(&g_storm.head, 1, offsetof(storm_dump, data), f); for (u32 i = 0; i < 2u; i++) { u8* m = NULL; if (SUCCEEDED(g_storm.back[i]->lpVtbl->Map(g_storm.back[i], 0, NULL, (void**)&m))) { for (u32 y = 0; y < g_storm.head.h; y++) fwrite(m + (size_t)y * g_storm.pitch[i], 1, g_storm.head.w * (i ? 4u : 8u), f); g_storm.back[i]->lpVtbl->Unmap(g_storm.back[i], 0, NULL); } } fclose(f); fprintf(stderr, "[storm] scene written: %s\n", fn); }
        for (int i = 0; i < 2; i++) TMFX_DROP(g_storm.back[i]); g_storm.back_at = 0;
    }
    if (g_storm.back_at || g_ld_frames % 2u || GetFileAttributesA(now) == INVALID_FILE_ATTRIBUTES) return; DeleteFileA(now);
    for (int i = 0; i < 2; i++) if (!(g_storm.back[i] = storm_buffer((UINT64)pitch[i] * h, D3D12_HEAP_TYPE_READBACK))) return;
    ID3D12Resource* const src[2] = { tmfx.t[scene], depth };
    for (int i = 0; i < 2; i++) {
        D3D12_TEXTURE_COPY_LOCATION to = {0}, from = {0}; to.pResource = g_storm.back[i]; to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; to.PlacedFootprint.Footprint.Format = i ? DXGI_FORMAT_R32_TYPELESS : DXGI_FORMAT_R16G16B16A16_FLOAT; to.PlacedFootprint.Footprint.Width = w; to.PlacedFootprint.Footprint.Height = h; to.PlacedFootprint.Footprint.Depth = 1; to.PlacedFootprint.Footprint.RowPitch = g_storm.pitch[i] = pitch[i];
        from.pResource = src[i]; from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; tmfx_state(src[i], D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE); g.list->lpVtbl->CopyTextureRegion(g.list, &to, 0, 0, 0, &from, NULL); tmfx_state(src[i], D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }
    storm_dump* const o = &g_storm.head; memcpy(o->magic, "STORMDM2", 8); o->w = w; o->h = h; o->s = *p; o->expo = ld_tm_be_float(g_tmpa.blk + 0x1D0u); for (u32 i = 0; i < 6u; i++) o->tone[i] = ld_tm_be_float(g_tmpa.blk + 20u + 4u * i); o->tone[6] = ld_tm_be_float(g_tmpa.blk + 16u); for (u32 i = 0; i < 3u; i++) o->tone[8 + i] = ld_tm_be_float(g_tmpa.blk + 44u + 4u * i);
    g_storm.back_at = g_ld_frames ? g_ld_frames : 1u;
}
#endif
