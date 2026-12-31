// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_skull.h: the horned skull that hunts a car, whips it with lightning, drags it away and bursts, and the jet of fire of a turbine (the Dragula's two specials). Included once, by
 * rsx_live_draw.c, behind rsx_storm.h, whose camera, light and small helpers it uses.
 *
 * The title's hooks say for each of its frames where skulls and jets are and how far they have come (rsx_live_draw_skulls). The finishing chain draws them into the light of the scene, behind
 * motion blur and the title's particles, before glow and tone curve, for every player's view: first the skull itself, or its pieces, into the title's own depth buffer; then fire, dust and smoke
 * into a small picture (half the scene's size, a third where they fill the view: skull_grain) that is smoothed; then their light on road, walls and cars, the hot air behind the jet, the small
 * picture over that; at last what is thin and sharp: the wave, lightning, sparks. The shaders: rsx_skull.hlsl.
 *
 *   LD_SKULL=0             none of this is made; rsx_live_draw_skulls says so, and the title's hooks use particles
 *   LD_SKULL_FILE=<file>   for tests: the skull itself; else newcars\dragula\skull.bin beside the program or up to five folders above it, or in the folder TM_NEWCARS_DIR
 *   LD_SKULL_HLSL=<file>   for tests: the shaders out of this file, again whenever it has changed
 *   LD_SKULL_TEST=<file>   for tests: a skull and a jet before the camera, from words (rsx_skull_test.h)
 */
#ifndef RSX_SKULL_H
#define RSX_SKULL_H
#include "rsx_skull_params.h"
#include "rsx_skull_hlsl.h"

enum { SKD_BONE, SKD_BIT, SKD_EMPTY, SKD_PUFF, SKD_FLAMES, SKD_BALL, SKD_JET, SKD_SOFT, SKD_AIR, SKD_LIGHT, SKD_OVER, SKD_RING, SKD_FAN, SKD_BOLT, SKD_SPARK, SKD_COVER, SKD_COVER_BONE, SKD_COVER_BIT, SKD_COVER_BOLT, SKD_PSOS };
enum { SKULL_SETS = 8, SKULL_FRAMES = 8, SKULL_ROW = 1024, SKULL_THINGS = RSX_SKULLS + RSX_JETS, SKULL_SRVS = 10, SKULL_COPIES = 64, SKULL_PAST = 2 * RSX_SKULLS };
#define SKULL_MARK 0xE0000050u           /* its passes in LD_GPU_PASSES: from here on */
#define SKULL_TEXT (D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE)
typedef char skull_same[offsetof(skull_params, at) == offsetof(storm_params, foot) && sizeof(skull_params) <= SKULL_ROW && RSX_SKULLS >= RSX_JETS ? 1 : -1];      /* storm_view fills what stands before it */

typedef struct { u32 frame, used; int n, m; rsx_skull s[RSX_SKULLS]; skull_past sp[RSX_SKULLS]; rsx_jet j[RSX_JETS]; jet_past jp[RSX_JETS]; } skull_set;
static SRWLOCK g_skull_lock = SRWLOCK_INIT;
static skull_set g_skull_set[SKULL_SETS]; static u32 g_skull_put;
static struct { skull_past s[SKULL_PAST]; jet_past j[SKULL_PAST]; u32 sl[SKULL_PAST], jl[SKULL_PAST], now; } g_skull_past;      /* what is remembered between the title's frames; l: the last call each was asked for */
static struct {
    volatile LONG state;                 /* 0 nobody has asked, 1 being made, 2 there, 3 there will be none */
    ID3D12RootSignature* rs; ID3D12PipelineState* pso[SKD_PSOS];
    ID3D12Resource *noise, *map[4], *points, *corners, *from, *cb; u8* cb_map; u32 n_points, n_corners, at, filled;      /* filled: all of it has been copied to the card, counted with the lost frames */
    struct { ID3D12Resource* to; u32 sub; D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp; } copy[SKULL_COPIES]; u32 n_copy; UINT64 points_at, corners_at;
    ID3D12Resource* t[3]; u32 w, h;      /* the small picture: light and cover; how far away what is behind and before it is; the first smoothed */
    ID3D12DescriptorHeap* rtv; UINT step;
    volatile u32 seen;                   /* the last frame in which one could be drawn */
} g_skull;

static const char* const g_skull_entry[] = { "vs", "vs_skull", "vs_bit", "vs_puff", "vs_bolt", "vs_fan", "vs_spark", "vs_ring",
    "ps_skull", "ps_flames", "ps_empty", "ps_ball", "ps_jet", "ps_puff", "ps_soft", "ps_air", "ps_light", "ps_over", "ps_bolt", "ps_fan", "ps_spark", "ps_ring", "ps_cover", "ps_cover_bone", "ps_cover_bolt" };
static HRESULT ld_skull_shader(int i, ID3DBlob** out, ID3DBlob** err)      /* for ld_own_shader; S_FALSE = no more */
{
    typedef char skull_count[sizeof g_skull_entry / sizeof *g_skull_entry == LD_SKULL_SHADERS ? 1 : -1]; const char* const e = getenv("LD_SKULL");
    return i >= LD_SKULL_SHADERS || (e && *e == '0') ? S_FALSE : ld_compile(g_skull_hlsl, sizeof g_skull_hlsl - 1u, "skull", NULL, NULL, g_skull_entry[i], g_skull_entry[i][0] == 'v' ? "vs_5_0" : "ps_5_0", 0, 0, out, err);
}
static char* skull_text(const char* env, size_t* n, u64* when)      /* a text file for tests, when it has changed */
{
    const char* const p = getenv(env); WIN32_FILE_ATTRIBUTE_DATA a; if (!p || !*p || !GetFileAttributesExA(p, GetFileExInfoStandard, &a)) return NULL;
    const u64 t = (u64)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime; if (t == *when) return NULL;
    FILE* f = fopen(p, "rb"); if (!f) return NULL; char* s = (char*)malloc(a.nFileSizeLow + 1u); *n = s ? fread(s, 1, a.nFileSizeLow, f) : 0; if (s) s[*n] = 0; fclose(f); *when = t; return s;
}
static int skull_pipelines(ID3D12PipelineState* out[SKD_PSOS], const char* text, size_t n)      /* text NULL: ours */
{
    static const struct { const char *vs, *ps; } way[SKD_PSOS] = { { "vs_skull", "ps_skull" }, { "vs_bit", "ps_skull" }, { "vs", "ps_empty" }, { "vs_puff", "ps_puff" }, { "vs", "ps_flames" }, { "vs", "ps_ball" }, { "vs", "ps_jet" }, { "vs", "ps_soft" }, { "vs", "ps_air" }, { "vs", "ps_light" }, { "vs", "ps_over" },
        { "vs_ring", "ps_ring" }, { "vs_fan", "ps_fan" }, { "vs_bolt", "ps_bolt" }, { "vs_spark", "ps_spark" }, { "vs", "ps_cover" }, { "vs_skull", "ps_cover_bone" }, { "vs_bit", "ps_cover_bone" }, { "vs_bolt", "ps_cover_bolt" } };
    for (int i = 0; i < SKD_PSOS; i++) {
        ID3DBlob *vs = NULL, *ps = NULL, *err = NULL; HRESULT hr = ld_compile(text ? text : g_skull_hlsl, text ? n : sizeof g_skull_hlsl - 1u, "skull", NULL, NULL, way[i].vs, "vs_5_0", 0, 0, &vs, &err);
        if (SUCCEEDED(hr)) hr = ld_compile(text ? text : g_skull_hlsl, text ? n : sizeof g_skull_hlsl - 1u, "skull", NULL, NULL, way[i].ps, "ps_5_0", 0, 0, &ps, &err);
        if (SUCCEEDED(hr)) {
            const int small_ = i >= SKD_EMPTY && i <= SKD_JET, cover = i >= SKD_COVER; D3D12_GRAPHICS_PIPELINE_STATE_DESC p = {0}; D3D12_RENDER_TARGET_BLEND_DESC* const b = &p.BlendState.RenderTarget[0];
            p.pRootSignature = g_skull.rs; p.VS.pShaderBytecode = vs->lpVtbl->GetBufferPointer(vs); p.VS.BytecodeLength = vs->lpVtbl->GetBufferSize(vs); p.PS.pShaderBytecode = ps->lpVtbl->GetBufferPointer(ps); p.PS.BytecodeLength = ps->lpVtbl->GetBufferSize(ps);
            b->RenderTargetWriteMask = small_ || cover || i == SKD_SOFT ? D3D12_COLOR_WRITE_ENABLE_ALL : 7; if (small_) { p.BlendState.IndependentBlendEnable = TRUE; p.BlendState.RenderTarget[1].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL; }
            if (i > SKD_EMPTY && i != SKD_SOFT && i != SKD_AIR) {      /* fire, dust and the small picture lie over what is behind them; its light is a factor for the scene and something added; what is thin is added; the cover keeps the largest */
                const int lay = i <= SKD_JET || i == SKD_OVER; b->BlendEnable = TRUE; b->SrcBlend = b->SrcBlendAlpha = D3D12_BLEND_ONE; b->DestBlend = lay ? D3D12_BLEND_INV_SRC_ALPHA : i == SKD_LIGHT ? D3D12_BLEND_SRC1_COLOR : D3D12_BLEND_ONE; b->DestBlendAlpha = lay ? D3D12_BLEND_INV_SRC_ALPHA : D3D12_BLEND_ONE; b->BlendOp = b->BlendOpAlpha = cover ? D3D12_BLEND_OP_MAX : D3D12_BLEND_OP_ADD; }
            p.SampleMask = ~0u; p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; p.RasterizerState.DepthClipEnable = TRUE;
            if (i <= SKD_BIT) { p.DepthStencilState.DepthEnable = TRUE; p.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL; p.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL; p.DSVFormat = DXGI_FORMAT_D32_FLOAT_S8X24_UINT; }
            p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; p.NumRenderTargets = small_ ? 2 : 1; p.RTVFormats[0] = cover ? DXGI_FORMAT_R8_UNORM : DXGI_FORMAT_R16G16B16A16_FLOAT; if (small_) p.RTVFormats[1] = DXGI_FORMAT_R16G16_FLOAT; p.SampleDesc.Count = 1;
            hr = g.dev->lpVtbl->CreateGraphicsPipelineState(g.dev, &p, &IID_ID3D12PipelineState, (void**)&out[i]);
        }
        if (FAILED(hr)) fprintf(stderr, "[skull] %s, %s: hr=0x%08lX %s\n", way[i].vs, way[i].ps, (unsigned long)hr, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "");
        if (vs) vs->lpVtbl->Release(vs); if (ps) ps->lpVtbl->Release(ps); if (err) err->lpVtbl->Release(err);
        if (FAILED(hr)) { for (int k = 0; k < i; k++) TMFX_DROP(out[k]); return 0; }
    }
    return 1;
}
static int skull_targets(u32 w, u32 h)      /* at least this size */
{
    if (g_skull.t[0] && g_skull.w >= w && g_skull.h >= h) return 1; if (w < g_skull.w) w = g_skull.w; if (h < g_skull.h) h = g_skull.h;
    ID3D12Resource* t[3] = {0}; D3D12_CPU_DESCRIPTOR_HANDLE rh; g_skull.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_skull.rtv, &rh);
    for (int i = 0; i < 3; i++) {
        D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = i == 1 ? DXGI_FORMAT_R16G16_FLOAT : DXGI_FORMAT_R16G16B16A16_FLOAT; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        if (FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, NULL, &IID_ID3D12Resource, (void**)&t[i]))) { for (int k = 0; k < i; k++) TMFX_DROP(t[k]); return 0; }
    }
    if (g_skull.t[0]) { ld_replay_drain(); for (int i = 0; i < 3; i++) retire_texture(g_skull.t[i]); }
    g_skull.w = w; g_skull.h = h; for (int i = 0; i < 3; i++, rh.ptr += g_skull.step) { g_skull.t[i] = t[i]; g.dev->lpVtbl->CreateRenderTargetView(g.dev, t[i], NULL, rh); }
    return 1;
}

/* ---- the skull's file ---- */
static u8* skull_load(size_t* n)
{
    wchar_t at[MAX_PATH * 4], p[MAX_PATH * 4 + 64]; const wchar_t* e = _wgetenv(L"LD_SKULL_FILE"); FILE* f = NULL;
    if (e && *e) f = _wfopen(e, L"rb");
    else if ((e = _wgetenv(L"TM_NEWCARS_DIR")) != NULL && *e) { _snwprintf(p, MAX_PATH * 4 + 63, L"%ls\\dragula\\skull.bin", e); p[MAX_PATH * 4 + 63] = 0; f = _wfopen(p, L"rb"); }
    else {
        const DWORD k = GetModuleFileNameW(NULL, at, MAX_PATH * 4); if (!k || k >= MAX_PATH * 4) return NULL;
        for (int i = 0; i < 5 && !f; i++) { wchar_t* const s = wcsrchr(at, L'\\'); if (!s) break; *s = 0; _snwprintf(p, MAX_PATH * 4 + 63, L"%ls\\newcars\\dragula\\skull.bin", at); p[MAX_PATH * 4 + 63] = 0; f = _wfopen(p, L"rb"); }
    }
    if (!f) return NULL; u8* o = NULL; long size = -1; if (!fseek(f, 0, SEEK_END)) size = ftell(f); rewind(f);
    if (size > 0 && size < 200000000 && (o = (u8*)malloc((size_t)size)) != NULL && fread(o, 1, (size_t)size, f) != (size_t)size) { free(o); o = NULL; }
    fclose(f); *n = o ? (size_t)size : 0; return o;
}
/* One picture of the card, and the places of its levels in the buffer it is filled from (`at`: that buffer's end so far); src, level after level without gaps, is written there later. */
static ID3D12Resource* skull_map(D3D12_RESOURCE_DIMENSION dim, DXGI_FORMAT fmt, u32 w, u32 h, u32 d, u32 mips, UINT64* at, UINT rows[16], UINT64 row[16])
{
    ID3D12Resource* o = NULL; D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC r = {0}; r.Dimension = dim; r.Width = w; r.Height = h; r.DepthOrArraySize = (UINT16)d; r.MipLevels = (UINT16)mips; r.Format = fmt; r.SampleDesc.Count = 1;
    if (mips > 16u || g_skull.n_copy + mips > SKULL_COPIES || FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &r, D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void**)&o))) return NULL;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[16]; UINT64 bytes = 0; g.dev->lpVtbl->GetCopyableFootprints(g.dev, &r, 0, mips, *at, fp, rows, row, &bytes); *at = (*at + bytes + 511u) & ~(UINT64)511u;
    for (u32 i = 0; i < mips; i++) { g_skull.copy[g_skull.n_copy].to = o; g_skull.copy[g_skull.n_copy].sub = i; g_skull.copy[g_skull.n_copy++].fp = fp[i]; } return o;
}
static DWORD WINAPI skull_make(void* none_)
{
    (void)none_; int ok = 0; const char* why = "the card's driver refuses something"; const ULONGLONG t0 = GetTickCount64(); size_t n = 0; u8* const file = skull_load(&n); const skull_file* const k = (const skull_file*)file; u8* a = NULL; ID3DBlob *sig = NULL, *err = NULL;
    if (!file || !skull_file_good(file, n)) { why = file ? "its file is damaged" : "its file, newcars\\dragula\\skull.bin, is not there"; goto end; }
    {
        D3D12_DESCRIPTOR_RANGE r = {0}; r.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r.NumDescriptors = SKULL_SRVS; D3D12_ROOT_PARAMETER rp[2] = {0}; rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; rp[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[1].DescriptorTable.NumDescriptorRanges = 1; rp[1].DescriptorTable.pDescriptorRanges = &r;
        D3D12_STATIC_SAMPLER_DESC sm[2] = {0}; for (int i = 0; i < 2; i++) { sm[i].Filter = i ? D3D12_FILTER_ANISOTROPIC : D3D12_FILTER_MIN_MAG_MIP_LINEAR; sm[i].MaxAnisotropy = 4; sm[i].AddressU = sm[i].AddressV = sm[i].AddressW = i ? D3D12_TEXTURE_ADDRESS_MODE_CLAMP : D3D12_TEXTURE_ADDRESS_MODE_WRAP; sm[i].MaxLOD = D3D12_FLOAT32_MAX; sm[i].ShaderRegister = (UINT)i; sm[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL; }
        D3D12_ROOT_SIGNATURE_DESC rd = {0}; rd.NumParameters = 2; rd.pParameters = rp; rd.NumStaticSamplers = 2; rd.pStaticSamplers = sm;
        if (FAILED(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err)) || FAILED(g.dev->lpVtbl->CreateRootSignature(g.dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&g_skull.rs))) goto end;
        D3D12_DESCRIPTOR_HEAP_DESC hd = {0}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 3; if (FAILED(g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_skull.rtv))) goto end; g_skull.step = g.dev->lpVtbl->GetDescriptorHandleIncrementSize(g.dev, D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    }
    if (!skull_pipelines(g_skull.pso, NULL, 0) || !skull_targets((LD_PXA(1280u, ld_scale_out()) + 1u) / 2u, (LD_PX(704u, ld_scale_out()) + 1u) / 2u)) goto end;
    {
        UINT rows[5][16]; UINT64 row[5][16], at = 0; D3D12_RANGE none = {0}; u8* m = NULL;
        g_skull.noise = skull_map(D3D12_RESOURCE_DIMENSION_TEXTURE3D, DXGI_FORMAT_R8G8B8A8_UNORM, STORM_NOISE, STORM_NOISE, STORM_NOISE, 5, &at, rows[4], row[4]); if (!g_skull.noise) goto end;
        for (int i = 0; i < 4; i++) { const skull_picture* const p = &k->pic[i]; if (!(g_skull.map[i] = skull_map(p->d > 1u ? D3D12_RESOURCE_DIMENSION_TEXTURE3D : D3D12_RESOURCE_DIMENSION_TEXTURE2D, (DXGI_FORMAT)p->format, p->w, p->h, p->d, p->mips, &at, rows[i], row[i]))) goto end; }
        g_skull.n_points = k->points; g_skull.n_corners = k->corners; const UINT64 pb = SK_PIECES * 16ull + k->points * 16ull, cb = k->corners * 2ull; g_skull.points_at = at; at = (at + pb + 511u) & ~(UINT64)511u; g_skull.corners_at = at; at += cb;
        g_skull.points = storm_buffer(pb, D3D12_HEAP_TYPE_DEFAULT); g_skull.corners = storm_buffer((cb + 3u) & ~(UINT64)3u, D3D12_HEAP_TYPE_DEFAULT); g_skull.from = storm_buffer(at, D3D12_HEAP_TYPE_UPLOAD); g_skull.cb = storm_buffer(SKULL_FRAMES * 4u * SKULL_THINGS * SKULL_ROW, D3D12_HEAP_TYPE_UPLOAD);
        a = (u8*)malloc(STORM_NOISE * STORM_NOISE * STORM_NOISE * 4u); if (!a || !g_skull.points || !g_skull.corners || !g_skull.from || !g_skull.cb || !storm_noise(a, STORM_NOISE) || FAILED(g_skull.cb->lpVtbl->Map(g_skull.cb, 0, &none, (void**)&g_skull.cb_map)) || FAILED(g_skull.from->lpVtbl->Map(g_skull.from, 0, &none, (void**)&m))) goto end;
        for (u32 l = 0, s = STORM_NOISE; l < 5u; l++, s /= 2u) {      /* as storm_make: the noise and its smaller levels */
            const D3D12_PLACED_SUBRESOURCE_FOOTPRINT* const fp = &g_skull.copy[l].fp; for (u32 z = 0; z < s; z++) for (u32 y = 0; y < s; y++) memcpy(m + fp->Offset + (size_t)fp->Footprint.RowPitch * (y + s * z), a + (y + s * z) * s * 4u, s * 4u);
            for (u32 z = 0; z < s / 2u; z++) for (u32 y = 0; y < s / 2u; y++) for (u32 x = 0; x < s / 2u; x++) for (u32 c = 0; c < 4u; c++) { u32 q = 4; for (u32 j = 0; j < 8u; j++) q += a[((2u * x + (j & 1u)) + s * ((2u * y + (j >> 1 & 1u)) + s * (2u * z + (j >> 2)))) * 4u + c]; a[(x + s / 2u * (y + s / 2u * z)) * 4u + c] = (u8)(q / 8u); }
        }
        u32 c = 5; for (int i = 0; i < 4; i++) {
            const u8 *src = file + k->pic[i].at, *const stop = src + k->pic[i].bytes; for (u32 l = 0; l < k->pic[i].mips; l++, c++) { const D3D12_PLACED_SUBRESOURCE_FOOTPRINT* const fp = &g_skull.copy[c].fp; const size_t b = (size_t)row[i][l]; if ((size_t)(stop - src) < b * rows[i][l] * fp->Footprint.Depth) { why = "its file is too short"; goto end; } for (u32 y = 0; y < rows[i][l] * fp->Footprint.Depth; y++, src += b) memcpy(m + fp->Offset + (size_t)fp->Footprint.RowPitch * y, src, b); }
        }
        memcpy(m + g_skull.points_at, file + k->at_points, (size_t)pb); memcpy(m + g_skull.corners_at, file + k->at_corners, (size_t)cb); g_skull.from->lpVtbl->Unmap(g_skull.from, 0, NULL); ok = 1;
    }
end:
    free(a); free(file); if (sig) sig->lpVtbl->Release(sig); if (err) err->lpVtbl->Release(err);
    if (ok) fprintf(stderr, "[skull] made in %llu ms\n", (unsigned long long)(GetTickCount64() - t0)); else fprintf(stderr, "[skull] it cannot be drawn as it is meant, so particles: %s (%llu ms)\n", why, (unsigned long long)(GetTickCount64() - t0));
    InterlockedExchange(&g_skull.state, ok ? 2 : 3); return 0;
}
void rsx_live_draw_skulls_prepare(void)
{
    const char* const e = getenv("LD_SKULL"); if (!g.ready || !rsx_live_draw_tm_gpufx() || InterlockedCompareExchange(&g_skull.state, e && *e == '0' ? 3 : 1, 0) != 0 || (e && *e == '0')) return;
    const HANDLE t = CreateThread(NULL, 0, skull_make, NULL, 0, NULL); if (t) { SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(t); } else InterlockedExchange(&g_skull.state, 3);
}
/* What is remembered of the one with this number: its own place, or the one that has not been asked for the longest. */
#define SKULL_FIND(list, last, number, i) do { int o_ = 0; for ((i) = 0; (i) < SKULL_PAST; (i)++) { if ((list)[i].used && (list)[i].seed == (number)) break; if ((last)[i] < (last)[o_]) o_ = (i); } if ((i) == SKULL_PAST) { (i) = o_; (list)[i].used = 0; } (last)[i] = g_skull_past.now; } while (0)
static void skull_put(skull_set* o, u32 frame, const rsx_skull* s, int n, const rsx_jet* j, int m)      /* under the lock */
{
    int q; o->frame = frame; o->used = 1; o->n = n < 0 ? 0 : n > RSX_SKULLS ? RSX_SKULLS : n; o->m = m < 0 ? 0 : m > RSX_JETS ? RSX_JETS : m; g_skull_past.now++;
    for (int i = 0; i < o->n; i++) { SKULL_FIND(g_skull_past.s, g_skull_past.sl, s[i].seed, q); skull_follow(&g_skull_past.s[q], &s[i]); o->s[i] = s[i]; o->sp[i] = g_skull_past.s[q]; }
    for (int i = 0; i < o->m; i++) { SKULL_FIND(g_skull_past.j, g_skull_past.jl, j[i].seed, q); jet_follow(&g_skull_past.j[q], &j[i]); o->j[i] = j[i]; o->jp[i] = g_skull_past.j[q]; }
}
int rsx_live_draw_skulls(uint32_t frame, const rsx_skull* s, int n, const rsx_jet* j, int m)
{
    AcquireSRWLockExclusive(&g_skull_lock); u32 k = 0; while (k < SKULL_SETS && !(g_skull_set[k].used && g_skull_set[k].frame == frame)) k++; if (k == SKULL_SETS) k = g_skull_put++ % SKULL_SETS;
    skull_put(&g_skull_set[k], frame, s, n, j, m); ReleaseSRWLockExclusive(&g_skull_lock); return g_skull.state == 2 && g_ld_frames - g_skull.seen < 30u && rsx_live_draw_tm_gpufx();
}

/* ---- a frame ---- */
/* The part of a view (x0 y0 x1 y1, pixels of the scene) that a box of the world covers, added to o; 0 = none of it. A box that reaches behind the camera: all of the view. */
static int skull_box(const skull_params* p, const float a[3], const float b[3], float o[4])
{
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }, r[4]; int behind = 0;
    for (int i = 0; i < 8; i++) {
        const float v[3] = { i & 1 ? b[0] : a[0], i & 2 ? b[1] : a[1], i & 4 ? b[2] : a[2] }; float c[4]; for (int k = 0; k < 4; k++) c[k] = v[0] * p->vp[k] + v[1] * p->vp[4 + k] + v[2] * p->vp[8 + k] + p->vp[12 + k];
        if (c[3] < 1.0f) { behind++; continue; } const float s[2] = { p->view[0] + (c[0] / c[3] * .5f + .5f) * (p->view[2] - p->view[0]), p->view[1] + (.5f - c[1] / c[3] * .5f) * (p->view[3] - p->view[1]) };
        for (int k = 0; k < 2; k++) { if (s[k] < lo[k]) lo[k] = s[k]; if (s[k] > hi[k]) hi[k] = s[k]; }
    }
    if (behind == 8) return 0; if (behind) memcpy(r, p->view, 16);
    else { for (int k = 0; k < 2; k++) { r[k] = lo[k] - 4 > p->view[k] ? floorf(lo[k] - 4) : p->view[k]; r[2 + k] = hi[k] + 4 < p->view[2 + k] ? ceilf(hi[k] + 4) : p->view[2 + k]; } if (r[2] <= r[0] || r[3] <= r[1]) return 0; }
    if (o[2] <= o[0]) memcpy(o, r, 16); else for (int k = 0; k < 2; k++) { if (r[k] < o[k]) o[k] = r[k]; if (r[2 + k] > o[2 + k]) o[2 + k] = r[2 + k]; } return 1;
}
static int skull_ball_box(const skull_params* p, const float c[3], float r, float o[4]) { const float a[3] = { c[0] - r, c[1] - r, c[2] - r }, b[3] = { c[0] + r, c[1] + r, c[2] + r }; return skull_box(p, a, b, o); }
static float skull_area(const float r[4]) { return r[2] > r[0] ? (r[2] - r[0]) * (r[3] - r[1]) : 0; }
/* Where in the view its parts are: fire (its flames, or the fireball), the jet, dust and smoke, its light. As the shaders have it: ps_flames, ps_ball, ps_jet, vs_puff, REACH. */
typedef struct { float fire[4], jet[4], dust[4], light[4]; int bone, bits, is_jet; float far_; } skull_parts;
static void skull_where(const skull_params* p, skull_parts* o)
{
    memset(o, 0, sizeof *o); const float b = p->az[3];
    if (p->jet[3] > 0) {
        o->is_jet = 1; const float l = p->jway[3] * p->jmore[3]; float a[3], c[3]; skull_ball_box(p, p->jet, 46, o->light); for (int i = 0; i < 3; i++) c[i] = p->jet[i] + p->jway[i] * l; if (l > .3f) skull_ball_box(p, c, 46, o->light);
        if (l > .3f) { for (int i = 0; i < 3; i++) { const float x = p->jet[i], y = p->jet[i] + (p->jway[i] * l + p->jbend[i] * l * l) * 1.38f, air = i == 2 ? 6.f : 9.f; a[i] = (x < y ? x : y) - air; c[i] = (x > y ? x : y) + (i == 2 ? 11.f : air); } skull_box(p, a, c, o->jet); }
        if (p->jmore[3] > .1f) { for (int i = 0; i < 3; i++) { const float x = p->jet[i] + p->jway[i] * l * .7f, y = p->jet[i] + p->jway[i] * (l * 1.05f + 17) + p->jbend[i] * l * l - p->speed[i] * 1.25f; a[i] = (x < y ? x : y) - 8; c[i] = (x > y ? x : y) + (i == 2 ? 12.f : 8.f); } skull_box(p, a, c, o->dust); }
        for (int i = 0; i < 3; i++) o->far_ += (p->jet[i] - p->eye[i]) * (p->jet[i] - p->eye[i]); return;
    }
    for (int i = 0; i < 3; i++) o->far_ += (p->at[i] - p->eye[i]) * (p->at[i] - p->eye[i]); o->bits = b >= 0 && b < 3.4f; o->bone = !o->bits && p->at[3] > .02f; skull_ball_box(p, p->at, b >= 0 ? 235.f : 78.f, o->light); if (b < 0 && p->whip[3] > 0) skull_ball_box(p, p->whip, 62, o->light); if (p->held[3] > 0) skull_ball_box(p, p->held, 62, o->light);
    if (p->at[3] > .02f) { const float c[3] = { p->at[0], p->at[1], p->at[2] + 1.4f * p->at[3] }; skull_ball_box(p, c, 5.5f * p->at[3], o->fire); }
    if (b >= 0 && b < SK_BALL_LIFE) { const float r = 17.5f * (1 - expf(-7 * b)) + 1.8f * b, h = p->at[2] - p->more[2], up = b * .9f; const float c[3] = { p->at[0], p->at[1], p->more[2] + (h > .62f * r ? h : .62f * r) + 7.5f * b * (up < 1 ? up : 1.f) }; skull_ball_box(p, c, r * 1.25f + 1, o->fire); }
    if (b >= 0 && b < 1.9f) { const float r = 3 + 62 * (1 - expf(-2.9f * b)) + 8, k = r * sqrtf(p->hill[0] * p->hill[0] + p->hill[1] * p->hill[1]); const float a[3] = { p->at[0] - r, p->at[1] - r, p->more[2] - 7 - k }, c[3] = { p->at[0] + r, p->at[1] + r, p->more[2] + 11 + k }; skull_box(p, a, c, o->dust); }
    if (p->held[3] > 0) { float a[3], c[3]; int any = 0; for (int i = 0; i < SK_DRAG; i++) if (p->drag[i][3] >= 0 && p->drag[i][3] < 1.7f) for (int j = 0; j < 3; j++) { const float x = p->drag[i][j]; if (!any || x < a[j]) a[j] = x; if (!any || x > c[j]) c[j] = x; if (j == 2) any = 1; } if (any) { for (int j = 0; j < 3; j++) a[j] -= 9, c[j] += 9; skull_box(p, a, c, o->dust); } }
}
/* How many pixels of the scene, across and down, one of the small picture stands for: 2, more where fire fills the view, so that it never costs more than about this. */
static float skull_grain(const skull_parts* w, int n) { float a = 0, k = 2; for (int i = 0; i < n; i++) a += skull_area(w[i].fire) + skull_area(w[i].jet) * 1.4f + skull_area(w[i].dust) * .3f; while (k < 4 && a > 430000 * k * k) k += .5f; return k; }
static void skull_srv(u32 at, ID3D12Resource* depth, ID3D12Resource* small_, ID3D12Resource* pic)      /* the table at `at` of the ring: t0 .. t9 of rsx_skull.hlsl */
{
    D3D12_CPU_DESCRIPTOR_HANDLE ch; tmfx.srv->lpVtbl->GetCPUDescriptorHandleForHeapStart(tmfx.srv, &ch); ch.ptr += (SIZE_T)at * tmfx.srv_step; ID3D12Resource* const in[SKULL_SRVS] = { g_skull.noise, depth, small_, g_skull.t[1], g_skull.map[0], g_skull.map[1], g_skull.map[2], g_skull.map[3], g_skull.points, pic };
    D3D12_SHADER_RESOURCE_VIEW_DESC zd = {0}, vb = {0}; zd.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; zd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; zd.Shader4ComponentMapping = vb.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; zd.Texture2D.MipLevels = 1;
    vb.Format = DXGI_FORMAT_R32_TYPELESS; vb.ViewDimension = D3D12_SRV_DIMENSION_BUFFER; vb.Buffer.NumElements = (SK_PIECES + g_skull.n_points) * 4u; vb.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
    for (int i = 0; i < SKULL_SRVS; i++, ch.ptr += tmfx.srv_step) g.dev->lpVtbl->CreateShaderResourceView(g.dev, in[i], i == 1 ? &zd : i == 8 ? &vb : NULL, ch);
}
static void skull_fill(void)      /* all of it to the card, once, and again after a lost frame */
{
    const int again = g_skull.filled != 0; g_skull.filled = (u32)g_lost.n + 1u; ID3D12Resource* const t[5] = { g_skull.noise, g_skull.map[0], g_skull.map[1], g_skull.map[2], g_skull.map[3] };
    if (again) for (int i = 0; i < 5; i++) tmfx_state(t[i], SKULL_TEXT, D3D12_RESOURCE_STATE_COPY_DEST);
    for (u32 i = 0; i < g_skull.n_copy; i++) { D3D12_TEXTURE_COPY_LOCATION to = {0}, from = {0}; to.pResource = g_skull.copy[i].to; to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; to.SubresourceIndex = g_skull.copy[i].sub; from.pResource = g_skull.from; from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; from.PlacedFootprint = g_skull.copy[i].fp; g.list->lpVtbl->CopyTextureRegion(g.list, &to, 0, 0, 0, &from, NULL); }
    for (int i = 0; i < 5; i++) tmfx_state(t[i], D3D12_RESOURCE_STATE_COPY_DEST, SKULL_TEXT);
    g.list->lpVtbl->CopyBufferRegion(g.list, g_skull.points, 0, g_skull.from, g_skull.points_at, SK_PIECES * 16ull + g_skull.n_points * 16ull); g.list->lpVtbl->CopyBufferRegion(g.list, g_skull.corners, 0, g_skull.from, g_skull.corners_at, g_skull.n_corners * 2ull);
    tmfx_state(g_skull.points, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); tmfx_state(g_skull.corners, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_INDEX_BUFFER);
}
#include "rsx_skull_test.h"
static int skull_there(void) { static int t = -1; if (t < 0) { const char* const e = getenv("LD_SKULL_TEST"); t = e && *e; if (t) rsx_live_draw_skulls_prepare(); } return g_skull.state == 2; }      /* in a test nobody else asks for them */
/* All skulls and jets of this frame into the scene (tmfx.t[scene], readable), whose depth is g.zdepths[zslot] (readable). cover: the particles have been laid over it, the upscaler has their cover. */
static void ld_skull_draw(int scene, u32 zslot, const ld_tm_view* view, u32 nv, u32 q, int cover)
{
    g_skull.seen = g_ld_frames; const u32 want = rsx_upscale_frame(); static skull_set a; u32 old = 240, list = 0; a.n = a.m = 0; if (g_skull.filled != (u32)g_lost.n + 1u) skull_fill();
    AcquireSRWLockShared(&g_skull_lock); for (u32 k = 0; k < SKULL_SETS; k++) if (g_skull_set[k].used && want - g_skull_set[k].frame < old) { old = want - g_skull_set[k].frame; a = g_skull_set[k]; } ReleaseSRWLockShared(&g_skull_lock);
    for (u32 k = 0; k < 4u; k++) if (ld_tm_be_u32(TM_VIEWS + k * TM_VIEWS_STEP) == want) list = TM_VIEWS + k * TM_VIEWS_STEP; if (list) skull_test(&a, list);
    const int n = a.n + a.m; if (n <= 0) return; const u32 w = tmfx.tw[scene], h = tmfx.th[scene]; ID3D12Resource *const pic = tmfx.t[scene], *const depth = g.zdepths[zslot].tex; const int other = TF_FULL0 + TF_FULL1 - scene; ID3D12Resource* const copy = tmfx.t[other];
    { static int said; if (!list && !said++) fprintf(stderr, "[skull] frame %u: no camera for the title's frame %u\n", g_ld_frames, want); } if (!list || !skull_targets((w + 1u) / 2u, (h + 1u) / 2u)) return;
    { static u64 when; size_t len = 0; char* t = g_ld_frames % 30u == 0 ? skull_text("LD_SKULL_HLSL", &len, &when) : NULL; if (t) { ID3D12PipelineState* o[SKD_PSOS] = {0}; if (skull_pipelines(o, t, len)) { memcpy(g_skull.pso, o, sizeof o); fprintf(stderr, "[skull] frame %u: shaders from LD_SKULL_HLSL\n", g_ld_frames); } free(t); } }
    D3D12_CPU_DESCRIPTOR_HANDLE to, rt[3], over = {0}; tmfx.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(tmfx.rtv, &to); to.ptr += (SIZE_T)scene * tmfx.rtv_step; g_skull.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_skull.rtv, &rt[0]); rt[1].ptr = rt[0].ptr + g_skull.step; rt[2].ptr = rt[1].ptr + g_skull.step;
    const D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsv_handle(1u + zslot); const u32 room = tmfx_srv_rooms(2 * SKULL_SRVS); skull_srv(room, depth, g_skull.t[0], copy); skull_srv(room + SKULL_SRVS, depth, g_skull.t[2], copy); D3D12_GPU_DESCRIPTOR_HANDLE first, soft; tmfx.srv->lpVtbl->GetGPUDescriptorHandleForHeapStart(tmfx.srv, &first); first.ptr += (UINT64)room * tmfx.srv_step; soft.ptr = first.ptr + (UINT64)SKULL_SRVS * tmfx.srv_step;
    const D3D12_GPU_VIRTUAL_ADDRESS cb = g_skull.cb->lpVtbl->GetGPUVirtualAddress(g_skull.cb); g_skull.at = (g_skull.at + 1u) % SKULL_FRAMES; const D3D12_INDEX_BUFFER_VIEW ib = { g_skull.corners->lpVtbl->GetGPUVirtualAddress(g_skull.corners), g_skull.n_corners * 2u, DXGI_FORMAT_R16_UINT };
    ld_own_drew(OWN_SKULL); g_ld_bind_epoch++; g.list->lpVtbl->SetDescriptorHeaps(g.list, 1, &tmfx.srv); g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_skull.rs); g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); g.list->lpVtbl->IASetIndexBuffer(g.list, &ib);
    D3D12_GPU_VIRTUAL_ADDRESS thing = cb; D3D12_GPU_DESCRIPTOR_HANDLE look = first;      /* whose numbers and which pictures: both again behind each pipeline (rsx_numbers.h) */
#define SKULL_PSO(i) do { if (g_gp.on > 0) ld_gp_mark(SKULL_MARK + (i)); g.list->lpVtbl->SetPipelineState(g.list, g_skull.pso[i]); if (ld_root_again()) { g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 0, thing); g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 1, look); } } while (0)
#define SKULL_DRAW(i, verts, times) do { SKULL_PSO(i); g.list->lpVtbl->DrawInstanced(g.list, verts, times, 0, 0); } while (0)
#define SKULL_BONES(i) do { SKULL_PSO(i); g.list->lpVtbl->DrawIndexedInstanced(g.list, g_skull.n_corners, 1, 0, 0, 0); } while (0)
#define SKULL_THING(i) do { thing = row + (UINT64)(i) * SKULL_ROW; g.list->lpVtbl->SetGraphicsRootConstantBufferView(g.list, 0, thing); } while (0)
#define SKULL_TO(k, what, z) g.list->lpVtbl->OMSetRenderTargets(g.list, k, what, FALSE, z)
    int looked = 0; LARGE_INTEGER c0; QueryPerformanceCounter(&c0); const D3D12_RESOURCE_STATES see = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, draw = D3D12_RESOURCE_STATE_RENDER_TARGET; D3D12_RESOURCE_STATES zs = see;
    float tint[3]; for (u32 i = 0; i < 3u; i++) tint[i] = ld_tm_be_float(g_tmpa.blk + 44u + 4u * i);
    for (u32 v = 0; v < nv; v++) {
        storm_params base; memset(&base, 0, sizeof base); storm_view(&base, list, v, &view[v], w, h, q); if (!looked) { looked = 1; storm_dumps(scene, depth, &base); }
        skull_params p[SKULL_THINGS]; skull_parts r[SKULL_THINGS]; int nx = 0; float disp[4], on[4] = {0}; skull_disp(disp, ld_tm_be_float(g_tmpa.blk + 0x1D0u + v * 0x20u), tint);
        for (int i = 0; i < n; i++) {
            skull_params x; memset(&x, 0, sizeof x); memcpy(&x, &base, offsetof(skull_params, at)); memcpy(x.disp, disp, sizeof disp);
            if (i < a.n) skull_of(&x, &a.s[i], &a.sp[i], a.s[i].age + 3 + 50 * sk_num(a.s[i].seed)); else jet_of(&x, &a.j[i - a.n], &a.jp[i - a.n], a.j[i - a.n].age + 3 + 50 * sk_num(a.j[i - a.n].seed));
            skull_parts y; skull_where(&x, &y); if (i >= a.n && a.j[i - a.n].clean > .5f) memset(y.dust, 0, sizeof y.dust); if (y.light[2] <= y.light[0]) continue; int k = nx++; for (; k > 0 && r[k - 1].far_ < y.far_; k--) { r[k] = r[k - 1]; p[k] = p[k - 1]; } r[k] = y; p[k] = x;      /* the farthest first; what is not in this view at all is left out */
        }
        if (!nx) continue; const float grain = skull_grain(r, nx), shrunk = 1 / grain; int bones = 0, fires = 0, jets = 0; const u32 at = (g_skull.at * 4u + v) * SKULL_THINGS * SKULL_ROW; const D3D12_GPU_VIRTUAL_ADDRESS row = cb + at;
        for (int i = 0; i < nx; i++) { const float* const of[3] = { r[i].fire, r[i].jet, r[i].dust }; for (int j = 0; j < 3; j++) if (of[j][2] > of[j][0]) { fires++; if (on[2] <= on[0]) memcpy(on, of[j], 16); else for (int k = 0; k < 2; k++) { if (of[j][k] < on[k]) on[k] = of[j][k]; if (of[j][2 + k] > on[2 + k]) on[2 + k] = of[j][2 + k]; } } bones += r[i].bone || r[i].bits; jets += r[i].jet[2] > r[i].jet[0]; }
        for (int i = 0; i < nx; i++) { if (r[i].is_jet) memcpy(p[i].sweep, r[i].jet, 16); p[i].pic[2] = grain; for (int k = 0; k < 4; k++) p[i].part[k] = k < 2 ? floorf(on[k] * shrunk) : ceilf(on[k] * shrunk); memcpy(g_skull.cb_map + at + (u32)i * SKULL_ROW, &p[i], sizeof p[i]); }
        const float all[4] = { 0, 0, (float)w, (float)h }, *const see_ = p[0].view; look = first; g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 1, look);
        /* the skull itself, into the title's depth */
        tmfx_state(pic, see, draw);
        if (bones) {
            tmfx_state(depth, zs, D3D12_RESOURCE_STATE_DEPTH_WRITE); SKULL_TO(1, &to, &dsv); storm_port(see_, 1); storm_rect(see_, 1); for (int i = 0; i < nx; i++) if (r[i].bone || r[i].bits) { SKULL_THING(i); SKULL_BONES(r[i].bits ? SKD_BIT : SKD_BONE); }
            tmfx_state(depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, SKULL_TEXT); zs = SKULL_TEXT;
        }
        else if (zs != SKULL_TEXT) { tmfx_state(depth, zs, SKULL_TEXT); zs = SKULL_TEXT; }
        /* fire, dust and smoke into the small picture */
        if (fires) {
            tmfx_state(g_skull.t[0], see, draw); tmfx_state(g_skull.t[1], see, draw); SKULL_TO(2, rt, NULL); storm_port(all, shrunk); storm_rect(on, shrunk); SKULL_THING(0); SKULL_DRAW(SKD_EMPTY, 3, 1);
            for (int i = 0; i < nx; i++) {
                SKULL_THING(i); if (r[i].dust[2] > r[i].dust[0]) { storm_port(see_, shrunk); storm_rect(r[i].dust, shrunk); SKULL_DRAW(SKD_PUFF, 6, SK_PUFFS); storm_port(all, shrunk); }
                if (r[i].fire[2] > r[i].fire[0]) { storm_rect(r[i].fire, shrunk); if (r[i].bone) SKULL_DRAW(SKD_FLAMES, 3, 1); else SKULL_DRAW(SKD_BALL, 3, 1); } if (r[i].jet[2] > r[i].jet[0]) { storm_rect(r[i].jet, shrunk); SKULL_DRAW(SKD_JET, 3, 1); }
            }
            tmfx_state(g_skull.t[0], draw, see); tmfx_state(g_skull.t[1], draw, see); tmfx_state(g_skull.t[2], see, draw); SKULL_TO(1, &rt[2], NULL); storm_rect(on, shrunk); SKULL_THING(0); SKULL_DRAW(SKD_SOFT, 3, 1); tmfx_state(g_skull.t[2], draw, see);
        }
        /* hot air behind a jet: what stands there trembles. It is read from a copy of that part of the scene */
        if (jets) {
            tmfx_state(pic, draw, D3D12_RESOURCE_STATE_COPY_SOURCE); tmfx_state(copy, see, D3D12_RESOURCE_STATE_COPY_DEST);
            for (int i = 0; i < nx; i++) if (r[i].jet[2] > r[i].jet[0]) { D3D12_TEXTURE_COPY_LOCATION d = {0}, s = {0}; d.pResource = copy; s.pResource = pic; d.Type = s.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; const D3D12_BOX b = { (UINT)r[i].jet[0], (UINT)r[i].jet[1], 0, (UINT)r[i].jet[2], (UINT)r[i].jet[3], 1 }; g.list->lpVtbl->CopyTextureRegion(g.list, &d, b.left, b.top, 0, &s, &b); }
            tmfx_state(copy, D3D12_RESOURCE_STATE_COPY_DEST, see); tmfx_state(pic, D3D12_RESOURCE_STATE_COPY_SOURCE, draw);
        }
        SKULL_TO(1, &to, NULL); storm_port(all, 1); look = soft; g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 1, look);
        if (jets) for (int i = 0; i < nx; i++) if (r[i].jet[2] > r[i].jet[0]) { SKULL_THING(i); storm_rect(r[i].jet, 1); SKULL_DRAW(SKD_AIR, 3, 1); }
        for (int i = 0; i < nx; i++) { SKULL_THING(i); storm_rect(r[i].light, 1); SKULL_DRAW(SKD_LIGHT, 3, 1); } if (fires) { SKULL_THING(0); storm_rect(on, 1); SKULL_DRAW(SKD_OVER, 3, 1); }
        /* what is thin and sharp */
        storm_port(see_, 1); storm_rect(see_, 1);
        for (int i = 0; i < nx; i++) {
            const skull_params* const x = &p[i]; const float b = x->az[3]; SKULL_THING(i); if (r[i].is_jet) { if (x->jmore[3] > .05f) SKULL_DRAW(SKD_SPARK, 6, 170); continue; }
            if (b >= 0 && b < 1.6f) SKULL_DRAW(SKD_RING, SK_RING_POINTS, 1); if (x->whip[3] > 0 && x->held[3] <= 0) SKULL_DRAW(SKD_FAN, SK_FAN_POINTS, 1);
            if (x->at[3] > .02f || x->lash[3] > 0 || (b >= 0 && b < .55f)) SKULL_DRAW(SKD_BOLT, SK_ARC_POINTS, SK_ARCS); SKULL_DRAW(SKD_SPARK, 6, SK_SPARKS);
        }
        tmfx_state(pic, draw, see);
        /* an upscaler has to know where something is that it knows no motion of */
        if (cover && ups_cover(g.list, &over)) {
            SKULL_TO(1, &over, NULL); storm_port(all, 1); if (fires) { SKULL_THING(0); storm_rect(on, 1); SKULL_DRAW(SKD_COVER, 3, 1); } storm_port(see_, 1); storm_rect(see_, 1);
            for (int i = 0; i < nx; i++) if (!r[i].is_jet) { SKULL_THING(i); if (r[i].bone || r[i].bits) SKULL_BONES(r[i].bits ? SKD_COVER_BIT : SKD_COVER_BONE); if (p[i].at[3] > .02f || p[i].lash[3] > 0) SKULL_DRAW(SKD_COVER_BOLT, SK_ARC_POINTS, SK_ARCS); } ups_cover_done(g.list);
        }
    }
    if (zs != see) tmfx_state(depth, zs, see);
    if (g_gp.on > 0) {      /* what it costs, with LD_GPU_PASSES (as ld_storm_draw) */
        static double sum, most; static u32 k; LARGE_INTEGER c1, hz; QueryPerformanceCounter(&c1); QueryPerformanceFrequency(&hz); const double ms = 1e3 * (double)(c1.QuadPart - c0.QuadPart) / (double)hz.QuadPart; sum += ms; if (ms > most) most = ms;
        if (++k == 120u) {
            float u[240]; const u32 m = g_gp.n_skull < 240u ? g_gp.n_skull : 240u; for (u32 i = 0; i < m; i++) { u32 b = i; for (; b > 0 && u[b - 1u] > g_gp.skull[i]; b--) u[b] = u[b - 1u]; u[b] = g_gp.skull[i]; }
            fprintf(stderr, "[skull] frame %u: %.3f ms a frame to put it on the card's list, longest %.3f; the card needs at most %.2f ms in a quarter of the frames, %.2f in half of them, %.2f in nine of ten (%u frames, %d skulls and %d jets now)\n", g_ld_frames, sum / k, most, m ? u[m / 4u] : 0.f, m ? u[m / 2u] : 0.f, m ? u[m * 9u / 10u] : 0.f, m, a.n, a.m); sum = most = 0; k = 0; g_gp.n_skull = 0;
        }
    }
#undef SKULL_PSO
#undef SKULL_DRAW
#undef SKULL_BONES
#undef SKULL_THING
#undef SKULL_TO
}
#endif
