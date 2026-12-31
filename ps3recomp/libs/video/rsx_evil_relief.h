// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_evil_relief.h: Evil HD's relief. Surfaces near the camera get depth (the line of sight meets the relief of the normal map: rsx_evil_relief.hlsl), its own small shadow towards the sun, dark
 * hollows, a fine grain, and a highlight that is not the same everywhere.
 *
 * It lives inside the title's own programs for solid things: rsx_evil_relief_form.h rewrites their text, get_pso_impl keeps the new program beside the title's (a tag in the key), and while it is
 * being compiled the title's own is drawn. So everything the title does with colour, highlight and normal (lamps, sun, reflections of the other parts) works on it by itself.
 * The relief's shadow goes into D.a, the picture of the sun's shadow, before the title takes its own shadows away from it: who makes D.a ANEW at EV_SUN must multiply with what stood there at EV_GBUF.
 *
 * The heights of a normal map are worked out once on the card when it is first bound (three a picture at most, .1 ms each): slopes -> heights by relaxing from a coarse grid to a fine one. Not
 * bound yet: flat. R8, 512 at most, 350 KB each. The grain is made by our own shader at the first use.
 * Off, or without Evil HD: one comparison a draw. LD_EVIL2_RELIEF=0: without this part. Live numbers: relief.* in rl_numbers(). */
#ifndef RSX_EVIL_RELIEF_H
#define RSX_EVIL_RELIEF_H
#include "rsx_evil_relief_form.h"
enum { RL_SIDE = 512, RL_MIPS = 10, RL_CONST = 11, RL_HEAP = 8192, RL_A_FRAME = 3, RL_FLAT = MAX_TEXTURES, RL_GRAINS = MAX_TEXTURES + 1, RL_PLANS = 512 };
enum { RL_SLOPES, RL_HALF_S, RL_TURN, RL_HALF, RL_ZERO, RL_UP, RL_RELAX, RL_HIGH, RL_OUT, RL_LAST, RL_SOW, RL_FACE, RL_PASSES };
typedef struct { ID3D12Resource *of, *tex; u64 hash; u32 seen; u8 there, asked; } rl_heights;      /* of: the picture it was made from */
static struct {
    int init, on, bad, up; ID3D12RootSignature* rs; ID3D12PipelineState* pso[RL_PASSES]; ID3D12DescriptorHeap* heap; UINT step; u32 at; ID3D12Resource* cb; u8* cb_map;
    ID3D12Resource *slope, *high; ID3D12Resource* grain; int grain_there;
    rl_heights t[MAX_TEXTURES]; u16 ask[256]; u32 n_ask, made, sweep;
    struct { u64 prog; rl_plan p; } plan[RL_PLANS]; u32 n_plan;
    u32 frame, views; int camera; float c[4][3][4], n[4][4], sun[4];      /* of the frame in hand: per view how a pixel becomes a place; the live numbers */
} g_rl = { .frame = ~0u };

static int rl_wanted(void)
{
    if (!g_rl.init) { g_rl.init = 1; g_rl.on = ev_env("LD_EVIL2_RELIEF", 1); }
    if (!g_rl.on || g_rl.bad || !ev_on() || (rsx_dsp_reg(&g.rsx, 0x0220u) & 0x1Fu) != 0x1Fu) return 0;       /* the four pictures at once, and nothing else has them */
    static u32 frame = ~0u; static int live; if (frame != g_ld_frames) { frame = g_ld_frames; live = ev_live("relief.on", 1.0f) != 0.0f; } if (!live) return 0;
    if (rsx_dsp_reg(&g.rsx, 0x1D60u) & 0x80u) return 0;                                                  /* ... also those that are cut out by their program: with our highlight the trees by day were grey */
    return (rsx_dsp_reg(&g.rsx, 0x0304u) & 1u) == 0;                                                     /* cut-out leaves and grates stay as they are */
}
/* Is there a shadow of the relief in D.a? (rsx_evil_shadows.h) */
static int rl_shades(void) { return g_rl.on && !g_rl.bad && g_rl.up && ev_live("relief.on", 1.0f) != 0.0f && ev_live("relief.shadow", 0.7f) > 0.0f; }
static u32 rl_plan_index(const rl_plan* p) { return (u32)(((const u8*)p - (const u8*)&g_rl.plan[0].p) / sizeof g_rl.plan[0]); }
/* What the program of this draw gets, by its structure. NULL: nothing */
static const rl_plan* rl_plan_of(const u8* fp, u32 size, const ld_ps_recipe* r)
{
    for (u32 i = 0; i < g_rl.n_plan; i++) if (g_rl.plan[i].prog == r->prog) return g_rl.plan[i].p.ok ? &g_rl.plan[i].p : NULL;
    if (g_rl.n_plan == RL_PLANS) return NULL;
    rl_plan p; memset(&p, 0, sizeof p); static char t[LD_TEXT_CAP]; u32 nc = 0; int expand = 0; for (u32 u = 0; u < 16u; u++) expand |= r->expand[u];
    AcquireSRWLockExclusive(&g_ld_text_lock);
    const int n = rsx_fp_decompile_buffered_shadow_color_expand_vol_ex(fp, size, r->ctrl, r->cube, r->vol, NULL, r->gamma, expand ? r->expand : NULL, t, sizeof t, &nc);
    if (n > 0) (void)rl_form(t, sizeof t, &p);
    ReleaseSRWLockExclusive(&g_ld_text_lock);
    const u32 i = g_rl.n_plan++; g_rl.plan[i].prog = r->prog; g_rl.plan[i].p = p;
    if (ev_env("LD_EVIL2_RELIEF_LOG", 0)) fprintf(stderr, "[relief] program %016llX: %s, %u layers (normal %u heights %u), grain %d\n", (unsigned long long)r->prog, p.ok ? "yes" : "no", p.n, p.unit[0], p.high[0], p.grain == 255 ? -1 : p.grain);
    return p.ok ? &g_rl.plan[i].p : NULL;
}

/* ---- the card's side: heights and grain ---- */
static const char* const g_rl_entry[RL_PASSES] = { "slopes", "halved_slopes", "turn", "halved", "zero", "up", "relax", "highest", "result", "last", "sow", "face" };
typedef char rl_shader_count[RL_PASSES == RL_SHADERS ? 1 : -1];
/* Its shaders by number, for the preparation (ev_own_shader): S_FALSE = no more. */
static HRESULT rl_shader(int i, ID3DBlob** out, ID3DBlob** err) { return i >= RL_PASSES ? S_FALSE : ld_compile(g_rl_make, sizeof g_rl_make - 1u, "relief", NULL, NULL, g_rl_entry[i], "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, out, err); }
static int rl_make(void)
{
    if (g_rl.up) return 1; if (g_rl.bad) return 0; g_rl.bad = 1;
    /* numbers by a table, too: the second thread that records (rp_*) does not know a compute shader's root constants */
    D3D12_DESCRIPTOR_RANGE r[3] = {0}; r[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r[0].NumDescriptors = 1; r[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; r[1].NumDescriptors = 3; r[1].OffsetInDescriptorsFromTableStart = 1; r[2].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_CBV; r[2].NumDescriptors = 1; r[2].OffsetInDescriptorsFromTableStart = 4;
    D3D12_ROOT_PARAMETER p[1] = {0}; p[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[0].DescriptorTable.NumDescriptorRanges = 3; p[0].DescriptorTable.pDescriptorRanges = r;
    D3D12_STATIC_SAMPLER_DESC s = {0}; s.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; s.AddressU = s.AddressV = s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_WRAP; s.MaxLOD = D3D12_FLOAT32_MAX;
    D3D12_ROOT_SIGNATURE_DESC rd = {0}; rd.NumParameters = 1; rd.pParameters = p; rd.NumStaticSamplers = 1; rd.pStaticSamplers = &s;
    ID3DBlob *sig = NULL, *err = NULL; HRESULT hr = D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err);
    if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateRootSignature(g.dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&g_rl.rs);
    if (sig) sig->lpVtbl->Release(sig); if (err) { err->lpVtbl->Release(err); err = NULL; }
    for (int i = 0; i < RL_PASSES && SUCCEEDED(hr); i++) {
        ID3DBlob* b = NULL; hr = rl_shader(i, &b, &err);
        if (FAILED(hr)) { fprintf(stderr, "[relief] %s: %s\n", g_rl_entry[i], err ? (const char*)err->lpVtbl->GetBufferPointer(err) : ""); break; }
        D3D12_COMPUTE_PIPELINE_STATE_DESC d = {0}; d.pRootSignature = g_rl.rs; d.CS.pShaderBytecode = b->lpVtbl->GetBufferPointer(b); d.CS.BytecodeLength = b->lpVtbl->GetBufferSize(b);
        hr = g.dev->lpVtbl->CreateComputePipelineState(g.dev, &d, &IID_ID3D12PipelineState, (void**)&g_rl.pso[i]); b->lpVtbl->Release(b);
    }
    D3D12_DESCRIPTOR_HEAP_DESC hd = {0}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hd.NumDescriptors = RL_HEAP; hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_rl.heap);
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC t = {0}; t.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; t.Width = t.Height = RL_SIDE; t.DepthOrArraySize = 1; t.MipLevels = RL_MIPS; t.SampleDesc.Count = 1; t.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    t.Format = DXGI_FORMAT_R32_UINT; if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &t, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, NULL, &IID_ID3D12Resource, (void**)&g_rl.slope);
    t.Format = DXGI_FORMAT_R32_FLOAT; if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &t, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, NULL, &IID_ID3D12Resource, (void**)&g_rl.high);
    t.Format = DXGI_FORMAT_R8G8B8A8_UNORM; if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &t, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, NULL, &IID_ID3D12Resource, (void**)&g_rl.grain);
    D3D12_HEAP_PROPERTIES up = {0}; up.Type = D3D12_HEAP_TYPE_UPLOAD; D3D12_RESOURCE_DESC bd = {0}; bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = (RL_HEAP / 5u) * 256u; bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1; bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateCommittedResource(g.dev, &up, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, NULL, &IID_ID3D12Resource, (void**)&g_rl.cb); if (SUCCEEDED(hr)) hr = g_rl.cb->lpVtbl->Map(g_rl.cb, 0, NULL, (void**)&g_rl.cb_map);
    if (FAILED(hr)) { fprintf(stderr, "[relief] cannot be made: 0x%08lX, Evil HD goes without it\n", (unsigned long)hr); return 0; }
    g_rl.step = g.dev->lpVtbl->GetDescriptorHandleIncrementSize(g.dev, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    g_rl.bad = 0; g_rl.up = 1; return 1;
}
/* One dispatch. src: a descriptor of the renderer's own heap for t0, 0 = none; u0 = level m0 of a, u1 = level m1 of b, u2 = the smallest slope: how high it is */
static void rl_run(int pass, u32 src, ID3D12Resource* a, u32 m0, ID3D12Resource* b, u32 m1, u32 w, u32 h, const float* k)
{
    D3D12_CPU_DESCRIPTOR_HANDLE c; D3D12_GPU_DESCRIPTOR_HANDLE gp; g_rl.heap->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_rl.heap, &c); g_rl.heap->lpVtbl->GetGPUDescriptorHandleForHeapStart(g_rl.heap, &gp);
    const u32 nr = g_rl.at++ % (RL_HEAP / 5u), at = nr * 5u; c.ptr += (SIZE_T)at * g_rl.step; gp.ptr += (UINT64)at * g_rl.step;
    D3D12_SHADER_RESOURCE_VIEW_DESC sd = {0}; sd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sd.Texture2D.MipLevels = 1;
    if (src) g.dev->lpVtbl->CopyDescriptorsSimple(g.dev, 1, c, srv_cpu(src), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); else g.dev->lpVtbl->CreateShaderResourceView(g.dev, NULL, &sd, c);
    for (int i = 0; i < 3; i++) {
        c.ptr += g_rl.step; ID3D12Resource* r = i == 2 ? g_rl.slope : i ? b : a; D3D12_UNORDERED_ACCESS_VIEW_DESC ud = {0}; ud.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; ud.Texture2D.MipSlice = i == 2 ? RL_MIPS - 1u : i ? m1 : m0; ud.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        if (r) { D3D12_RESOURCE_DESC d; r->lpVtbl->GetDesc(r, &d); ud.Format = d.Format; } g.dev->lpVtbl->CreateUnorderedAccessView(g.dev, r, NULL, &ud, c); }
    u32 v[8] = { w, h, 0 }; if (k) memcpy(v + 4, k, 16); memcpy(g_rl.cb_map + nr * 256u, v, sizeof v);
    D3D12_CONSTANT_BUFFER_VIEW_DESC cd = { g_rl.cb->lpVtbl->GetGPUVirtualAddress(g_rl.cb) + (UINT64)nr * 256u, 256u }; c.ptr += g_rl.step; g.dev->lpVtbl->CreateConstantBufferView(g.dev, &cd, c);
    g.list->lpVtbl->SetPipelineState(g.list, g_rl.pso[pass]); g.list->lpVtbl->SetComputeRootDescriptorTable(g.list, 0, gp);
    g.list->lpVtbl->Dispatch(g.list, (w + 7u) / 8u, (h + 7u) / 8u, 1);
}
static void rl_wait(void) { D3D12_RESOURCE_BARRIER b = {0}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV; g.list->lpVtbl->ResourceBarrier(g.list, 1, &b); }
static void rl_begin(void) { g_ld_bind_epoch++; g.list->lpVtbl->SetDescriptorHeaps(g.list, 1, &g_rl.heap); g.list->lpVtbl->SetComputeRootSignature(g.list, g_rl.rs); }
static ID3D12Resource* rl_picture(u32 w, u32 h, u32 mips, DXGI_FORMAT f)
{
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC t = {0}; t.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; t.Width = w; t.Height = h; t.DepthOrArraySize = 1; t.MipLevels = (UINT16)mips; t.SampleDesc.Count = 1; t.Format = f; t.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    ID3D12Resource* r = NULL; return SUCCEEDED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &t, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, NULL, &IID_ID3D12Resource, (void**)&r)) ? r : NULL;
}
/* The heights of the normal map in place i of the texture cache */
static int rl_heights_of(u32 i)
{
    rl_heights* h = &g_rl.t[i]; const texcache_t* e = &g.textures[i]; h->asked = 0; if (!e->tex) return 0;
    u32 w = e->width, q = e->height; while (w > RL_SIDE || q > RL_SIDE) { w >>= 1; q >>= 1; } if (w < 16u || q < 16u) { h->of = e->tex; h->hash = e->content_hash; h->there = 0; return 0; }
    u32 mips = 1; while ((w | q) >> mips) mips++; ID3D12Resource* r = rl_picture(w, q, mips, DXGI_FORMAT_R8_UNORM); if (!r) return 0;
    const D3D12_RESOURCE_STATES pix = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE; D3D12_RESOURCE_BARRIER b = ld_turn(e->tex, pix, EV_READ); g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    rl_run(RL_SLOPES, SRV_TEXTURE_BASE + i, g_rl.slope, 0, NULL, 0, w, q, NULL); rl_wait();
    b = ld_turn(e->tex, EV_READ, pix); g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    u32 n = 0; while (((w < q ? w : q) >> (n + 1u)) >= 8u) { rl_run(RL_HALF_S, 0, g_rl.slope, n + 1u, g_rl.slope, n, w >> (n + 1u), q >> (n + 1u), NULL); rl_wait(); n++; }
    { u32 v[4] = { w >> 1, q >> 1, 0, 0 }; float k[4]; memcpy(k, v, 16); rl_run(RL_TURN, 0, NULL, 0, g_rl.slope, 1, 1, 1, k); rl_wait(); }      /* which way its green points: into the smallest slope */
    rl_run(RL_ZERO, 0, g_rl.high, n, NULL, 0, w >> n, q >> n, NULL); rl_wait();
    for (int l = (int)n; l >= 0; l--) {
        const u32 lw = w >> l, lh = q >> l; if (l < (int)n) { const float v[4] = { 0, 0, 0, lw <= 16u ? 0.3f : 0.72f }; rl_run(RL_UP, 0, g_rl.high, (u32)l, g_rl.high, (u32)l + 1u, lw, lh, v); rl_wait(); }
        for (int k = 0; k < 6; k++) { const float v[4] = { (float)(k & 1), (float)(1u << l), 1.5f, 0 }; rl_run(RL_RELAX, 0, g_rl.high, (u32)l, g_rl.slope, (u32)l, lw, lh, v); rl_wait(); }
    }
    for (u32 l = 1; l < RL_MIPS && ((w >> l) | (q >> l)); l++) { const u32 lw = w >> l ? w >> l : 1u, lh = q >> l ? q >> l : 1u; { const float v[4] = { (w >> l) == 0u, (q >> l) == 0u, 0, 0 }; rl_run(RL_HALF, 0, g_rl.high, l, g_rl.high, l - 1u, lw, lh, v); rl_wait(); } }
    { u32 v[4] = { w, q, 0, 0 }; float k[4]; memcpy(k, v, 16); rl_run(RL_HIGH, 0, NULL, 0, g_rl.high, 0, 1, 1, k); rl_wait(); }      /* how high it is, into the smallest slope */
    for (u32 l = 0; l + 1u < mips; l++) { const u32 lw = w >> l ? w >> l : 1u, lh = q >> l ? q >> l : 1u; rl_run(RL_OUT, 0, r, l, g_rl.high, l, lw, lh, NULL); }
    rl_run(RL_LAST, 0, r, mips - 1u, NULL, 0, 1, 1, NULL); rl_wait();
    b = ld_turn(r, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, pix); g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    if (h->tex) retire_texture(h->tex); h->tex = r; h->of = e->tex; h->hash = e->content_hash; h->there = 1; srv_write(SRV_RELIEF_BASE + i, r); g_rl.made++; if (ev_env("LD_EVIL2_RELIEF_LOG", 0)) fprintf(stderr, "[relief] heights %u of texture %u, %ux%u, %u levels\n", g_rl.made, i, w, q, mips); return 1;
}
/* before anything is made: nothing, which reads as 0 */
static void rl_flat(void)
{
    static int flat; if (!flat) { flat = 1; D3D12_SHADER_RESOURCE_VIEW_DESC sd = {0}; sd.Format = DXGI_FORMAT_R8_UNORM; sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sd.Texture2D.MipLevels = 1; for (u32 i = RL_FLAT; i <= RL_GRAINS; i++) g.dev->lpVtbl->CreateShaderResourceView(g.dev, NULL, &sd, srv_cpu_w(SRV_RELIEF_BASE + i)); }
}
/* Our own small stones, pits and dust, all levels */
static void rl_grain(void)
{
    rl_run(RL_SOW, 0, g_rl.high, 0, NULL, 0, RL_SIDE, RL_SIDE, NULL); rl_wait();
    for (u32 l = 1; l < RL_MIPS; l++) { rl_run(RL_HALF, 0, g_rl.high, l, g_rl.high, l - 1u, RL_SIDE >> l, RL_SIDE >> l, NULL); rl_wait(); }
    for (u32 l = 0; l < RL_MIPS; l++) { const float v[4] = { (float)(1u << l), 0, 0, 0 }; rl_run(RL_FACE, 0, g_rl.grain, l, g_rl.high, l, RL_SIDE >> l, RL_SIDE >> l, v); }
    const D3D12_RESOURCE_BARRIER b = ld_turn(g_rl.grain, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    srv_write(SRV_RELIEF_BASE + RL_GRAINS, g_rl.grain); g_rl.grain_there = 1;
}
/* The part's turn at a stage: what the draws before asked for is made here, a few a picture */
static void rl_stage(int stage)
{
    if (stage == EV_SUN) { memcpy(g_rl.sun, g_ev.f[g_ev.cur].sun, 16); g_rl.sun[3] = 1.0f; }
    if (stage == EV_SCENE) for (int k = 0; k < 16; k++) {        /* what nobody looked at for half a minute gives its memory back (after a change of the map: all of the last one) */
        rl_heights* h = &g_rl.t[g_rl.sweep++ % MAX_TEXTURES]; if (h->tex && g_ld_frames - h->seen > 3000u) { retire_texture(h->tex); h->tex = NULL; h->of = NULL; h->hash = 0; h->there = 0; } }
    if (stage != EV_SCENE || (!g_rl.n_ask && g_rl.grain_there) || !rl_make()) return;
    if (g_gp.on > 0) ld_gp_mark(0xE0000F01u);
    rl_flat(); rl_begin(); if (!g_rl.grain_there) rl_grain();
    for (u32 n = 0; g_rl.n_ask && n < RL_A_FRAME; n++) rl_heights_of(g_rl.ask[--g_rl.n_ask]);
    g_ld_bind_epoch++;
}

/* ---- the draws' side ---- */
/* Where the heights of the normal map in descriptor `slot` are; flat while they are not made yet */
static u32 rl_high_slot(u32 slot)
{
    if (slot < SRV_TEXTURE_BASE || slot >= SRV_TEXTURE_BASE + MAX_TEXTURES) return SRV_RELIEF_BASE + RL_FLAT;
    const u32 i = slot - SRV_TEXTURE_BASE; rl_heights* h = &g_rl.t[i]; const texcache_t* e = &g.textures[i]; h->seen = g_ld_frames;
    const int same = h->hash == e->content_hash && h->there; if (h->of == e->tex && h->hash == e->content_hash) return h->there ? SRV_RELIEF_BASE + i : SRV_RELIEF_BASE + RL_FLAT;
    if (!h->asked && g_rl.n_ask < 256u) { h->asked = 1; g_rl.ask[g_rl.n_ask++] = (u16)i; }
    return SRV_RELIEF_BASE + (same ? i : (u32)RL_FLAT);      /* the same picture, finer now: its old heights until the new ones are there */
}
static void rl_bind(u32* slots, u32* smp_slots)
{
    const rl_plan* p = &g_rl.plan[g_ld_current_pso.relief - 1u].p; rsx_dsp_texture t; rl_flat();
    for (u32 k = 0; k < p->n; k++) {
        ld_draw_texture(p->unit[k], &t); t.filter = 6u << 16 | 2u << 24; t.control0 = 0x80000000u | 0xFFFu << 7;      /* all levels, trilinear, repeating as the normal map does */
        slots[p->high[k]] = rl_high_slot(slots[p->unit[k]]); smp_slots[p->high[k]] = sampler_slot(&t, sampler_key(&t));
    }
    if (p->grain < 16u) { ld_draw_texture(p->n ? p->unit[0] : 0, &t); t.wrap = 1u | 1u << 8 | 1u << 16; t.filter = 6u << 16 | 2u << 24; t.control0 = 0x80000000u | 0xFFFu << 7 | 4u << 4; slots[p->grain] = SRV_RELIEF_BASE + RL_GRAINS; smp_slots[p->grain] = sampler_slot(&t, sampler_key(&t)); }
}
/* Does the vertex program in hand look its numbers up (bones)? Then it is a body: skin and cloth get no stones */
static int rl_bones(void)
{
    static struct { u64 h; int is; } seen[256]; static u32 last; const u64 h = g_ld_current_pso.vp_hash; if (seen[last].h == h) return seen[last].is;
    u32 k = (u32)(h >> 24) & 255u; for (u32 i = 0; i < 255u && seen[k].h && seen[k].h != h; i++) k = (k + 1u) & 255u;
    if (seen[k].h != h) { u64 m[8]; seen[k].h = h; seen[k].is = !rsx_vp_constant_mask((const u8*)(g.rsx.vp + g_ld_current_pso.vp_start * 4), g_ld_current_pso.vp_instrs * 16u, m); }
    last = k; return seen[k].is;
}
/* The thing's own axes in the world and where its middle lies from the eye: the title's vertex programs have clip = place * c[256..259], world = place * c[260..263]; some (trees) world in c[256..259].
 * The grain is laid out in the thing's own feet, so that it sticks to what moves and turns. */
static void rl_axes(float (*to)[4], const float* eye)
{
    float m[8][4]; memcpy(m, g.rsx.constants[256], sizeof m); const float (*a)[4] = NULL;
    for (int k = 4; k >= 0 && !a; k -= 4) if (m[k][3] == 0.0f && m[k + 1][3] == 0.0f && m[k + 2][3] == 0.0f && m[k + 3][3] == 1.0f && (k == 0 || m[0][3] != 0.0f || m[1][3] != 0.0f || m[2][3] != 0.0f)) a = (const float (*)[4])m + k;
    for (int i = 0; i < 3; i++) {
        float d[3] = { i == 0, i == 1, i == 2 }; const float l = a ? a[i][0] * a[i][0] + a[i][1] * a[i][1] + a[i][2] * a[i][2] : 0.0f; if (l > 1e-8f) { const float q = 1.0f / sqrtf(l); for (int c = 0; c < 3; c++) d[c] = a[i][c] * q; }
        double w = 0; for (int c = 0; c < 3; c++) w += (double)d[c] * ((double)eye[c] - (l > 1e-8f ? a[3][c] : 0.0f)); memcpy(to[i], d, 12); to[i][3] = (float)w; }
}
/* A car is no rock. The grain (small stones, pits, dust), the stains and the sheen of what is damp are for streets and walls: on a car every matt part looked hewn,
 * and its dents stood out like lumps. Which draw is a car's: in a match the title numbers its cars and loose things in the stencil, in the pass before that draws only the depth, with the
 * same points; rl_mark keeps whose they are, for this picture and the next. In the menus nothing has a number: while the paint of their cars is drawn (a program of its own), everything counts as car (the street behind it is a blur). */
static struct { u32 mesh, frame; } g_rl_thing[8192]; static u32 g_rl_showroom;
static u32 rl_mesh(void) { return rsx_dsp_reg(&g.rsx, 0x1680u) ^ rsx_dsp_reg(&g.rsx, 0x1738u) * 0x9E3779B1u; }      /* where its points begin */
static void rl_mark(void)
{
    const u32 m = rl_mesh(); u32 h = (m * 0x9E3779B1u) >> 19;
    for (u32 i = 0; i < 32u; i++, h = (h + 1u) & 8191u) if (g_rl_thing[h].mesh == m || g_ld_frames - g_rl_thing[h].frame > 8u) { g_rl_thing[h].mesh = m; g_rl_thing[h].frame = g_ld_frames; return; }
}
static int rl_thing(void)
{
    if (g_ld_draw_fp_fingerprint == g_ld_livery_fp[LIVERY_MENU]) g_rl_showroom = g_ld_frames;
    if ((g_rl_showroom && g_ld_frames - g_rl_showroom <= 8u) || g_ld_front_end) return 1;      /* Axel has no paint: his tyres got the stones */
    const u32 m = rl_mesh(); u32 h = (m * 0x9E3779B1u) >> 19;
    for (u32 i = 0; i < 32u; i++, h = (h + 1u) & 8191u) if (g_rl_thing[h].mesh == m) return g_rl_thing[h].frame && g_ld_frames - g_rl_thing[h].frame <= 2u;
    return 0;
}
/* rl[11] of rsx_evil_relief.hlsl */
static void rl_numbers(float (*to)[4])
{
    if (g_rl.frame != g_ld_frames) {
        g_rl.frame = g_ld_frames; g_rl.camera = 0;
        const float n[4][4] = { { ev_live("relief.depth", 1.0f), ev_live("relief.reach", 90.0f), ev_live("relief.shadow", 0.7f), ev_live("relief.hollow", 1.6f) },
                                { ev_live("relief.slope", 2.2f), ev_live("relief.slope_far", 1.5f), ev_live("relief.grain", 0.7f), ev_live("relief.colour", 0.65f) },
                                { ev_live("relief.grain_reach", 80.0f), ev_live("relief.sheen", 1.0f), ev_live("relief.gloss", 0.8f), ev_live("relief.show", 0.0f) },
                                { ev_live("relief.lean", 0.2f), ev_live("relief.stains", 3.2f), ev_live("relief.against", 1.0f), 0 } }; memcpy(g_rl.n, n, sizeof n);
        if (ev_make() && ev_targets()) { ev_camera(1); g_rl.camera = 1; g_rl.views = g_ev.views;
            for (u32 v = 0; v < g_ev.views && v < 4u; v++) {
                const ev_cb* f = &g_ev.f[v]; double q[3][3]; static const double at[3][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 } };
                for (int k = 0; k < 3; k++) { const double nx = at[k][0] * 2.0 - 1.0, ny = 1.0 - at[k][1] * 2.0, z = 0.998; double p[4]; for (int c = 0; c < 4; c++) p[c] = nx * f->world_of[c] + ny * f->world_of[4 + c] + (z * 2.0 - 1.0) * f->world_of[8 + c] + f->world_of[12 + c];
                    const double w = (double)f->nearfar[0] * f->nearfar[1] / (f->nearfar[1] - ((double)f->nearfar[1] - f->nearfar[0]) * z); for (int c = 0; c < 3; c++) q[k][c] = (p[c] / p[3] - f->eye[c]) / w; }
                for (int c = 0; c < 3; c++) { const double ax = (q[1][c] - q[0][c]) / f->rect[2], ay = (q[2][c] - q[0][c]) / f->rect[3]; g_rl.c[v][0][c] = (float)ax; g_rl.c[v][1][c] = (float)ay; g_rl.c[v][2][c] = (float)(q[0][c] - ax * f->rect[0] - ay * f->rect[1]); }
            } }
    }
    u32 v = g_ev.frame != g_ld_frames ? 0u : g_ev.cur; if (g_ev.frame == g_ld_frames && g_ev.phase >= 5 && v + 1u < g_rl.views) v++;      /* ev_draw has not seen this draw yet */
    memcpy(to[0], g_rl.c[v], 48); to[0][3] = g_rl.n[3][0]; to[1][3] = g_rl.n[3][1]; to[2][3] = g_rl.n[3][2]; memcpy(to[3], g_rl.sun, 16); for (int k = 0; k < 3; k++) { to[3][k] = -to[3][k]; to[4][k] = g_ev.f[v].eye[k]; } to[4][3] = (float)rl_bones(); rl_axes(to + 8, g_ev.f[v].eye);
    memcpy(to[5], g_rl.n, 48); if (rl_thing()) { to[6][0] = ev_live("relief.car_slope", 1.3f); to[6][1] = 1.0f; to[6][2] = to[6][3] = to[7][1] = to[7][2] = to[1][3] = ev_live("relief.car_grain", 0.0f); } if (!g_rl.camera || g_ev.f[v].nearfar[3] == 0.0f) { to[5][0] = to[5][1] = 0; to[7][0] = 0; }      /* no camera: the title's picture, but for the slopes */
}
#endif
