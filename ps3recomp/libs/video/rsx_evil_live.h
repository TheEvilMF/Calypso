// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_evil_live.h: the world reacts. A part of Evil HD (rsx_evil_parts.h): it comes and goes with it while playing. Only the picture changes: nothing here is read by the title.
 *
 * Two things live on the graphics card, in pools that never grow (rsx_evil_live_params.h):
 *   sparks   of three sorts (sparks, embers, glowing splinters). They fall, bounce off the ground, walls and cars, roll, glow out, and light the ground a little.
 *   litter   leaves, stalks, newspaper, flyers, cups, cans, rags, powder snow, bits of foil: in a square of 320 feet around each player, by the place's own mix (g_evw_place). It lies there until a
 *            car's wake, a blast, a fire's hot air, a tornado or a gust gets under it, flies, burns, and comes to rest somewhere else.
 * What they bounce off: the scene's depth buffer; where that shows nothing, a map of the ground's height that the cameras have filled on their way.
 * What moves them comes from the title (EBOOT 1.06): its vehicles, all alike, and the particle effects it starts (explosions, sparks, fires). It is read, never written.
 * Split screen: everything moves once a picture; the pieces that two players see are the same ones.
 *
 *   LD_EVIL2_LIVE=0 or LD_EVIL2_LITTER=0   without this part
 *   numbers of the live file (rsx_evil.h): live.show=0 nothing is drawn, all goes on; live.much=1 how much lies there; live.map=4 another place's mix; live.white=.4 the ground counts as so much whiter (is it snow?);
 *                                          for the bench: live.drive=60 a car that is not there drives past at so many feet a second; live.boom=4 a blast every so many seconds; live.storm=1 a tornado; live.off=20 how far ahead they are
 *   LD_EVIL_LIVE_HLSL=<file>               for tests: the shaders out of this file, again whenever it has changed
 *   LD_EVIL_LIVE_LOG=1                     for tests: every effect the title starts, with its number and place
 */
#ifndef RSX_EVIL_LIVE_H
#define RSX_EVIL_LIVE_H
#include "rsx_evil_live_params.h"
#include "rsx_evil_live_hlsl.h"

enum { EVW_BEGIN, EVW_CLEAR, EVW_SEE, EVW_SPAWN, EVW_FLY, EVW_LIE, EVW_SPREAD, EVW_CS };
enum { EVW_SHADE, EVW_NEAR, EVW_FAR, EVW_LIGHT, EVW_SPARK, EVW_MOVE, EVW_MOVE_FAR, EVW_SPARK_COVER, EVW_GS };
enum { EVW_FRAMES = 8, EVW_ROW = (sizeof(evw_params) + 255) & ~255, EVW_SET = EVW_TS + EVW_US };
/* The title: its light, its time, its vehicles, its particle emitters, the map. */
#define EVW_TM_SUN_WAY 0x0196BF80u
#define EVW_TM_SUN_LIGHT 0x0196BFC0u
#define EVW_TM_SUN_ON 0x00F6BC9Cu
#define EVW_TM_SKY_LIGHT 0x0196BF60u
#define EVW_TM_GROUND_LIGHT 0x0196BF70u
#define EVW_TM_STEP 0x017DFE70u              /* how long the last picture took, seconds, a double (not a clock) */
#define EVW_TM_CLOCK 0x017DFD80u             /* the match's clock, milliseconds; stands still in the pause menu; whole ones, so in slow motion it stands still from picture to picture */
#define EVW_TM_TIME_SCALE 0x017DFD94u        /* 1; slow motion less */
#define EVW_TM_PAUSED 0x017DFD98u            /* 1 in the pause menu; the byte two further: 1 while the time scale is 0 */
#define EVW_CARS 18u                         /* places of drivers in a match; the grass bends for EVW_MOVERS of them */
#define EVW_TM_VEHICLES 0x012BB0F0u          /* one for each place; +8 its node, whose matrix is at +0x10: to the right, ahead, up, where */
#define EVW_TM_EMITTERS 0x0196C690u          /* 128 of 0x1670 bytes */
#define EVW_TM_EMITTER_FIRST 0x01A1FE90u

#define EVW_TM_MAP 0x0121B620u              /* 1 .. 20, the number of its name: text 100 + it */
#define EVW_TM_MAP_NOW 0x016519D7u          /* a byte: the same, in a room */

/* No cups since 1.1.3 (all 0): striped paper with eight corners, near by it looked like a popcorn bucket that somebody had left on the car (the owner, 12-24: out).
 * What lies where. fine: leaves (only where there is sky or a lawn), dry stalks, powder snow (only on white ground), bits of foil: how likely each; coarse: how the rest is shared out. */
typedef struct { float much, leaf, twig, snow, foil, news, flyer, ball, cup, can, bag, shred; } evw_place;
static const evw_place g_evw_place[21] = {
    /*                                 much  leaf  twig  snow  foil   news flyer ball  cup   can   bag  shred */
    [0]  = /* Training */            { .35f, .10f, .15f, 0,    0,     .10f, .05f, .10f, 0,    .20f, .10f, .37f },
    [1]  = /* Diesel City */         { .80f, .16f, .05f, 0,    0,     .20f, .08f, .13f, 0,    .12f, .11f, .30f },
    [2]  = /* Watkyn's Harbor */     { .60f, .30f, .38f, 0,    0,     .13f, .04f, .08f, 0,    .16f, .15f, .38f },
    [3]  = /* Diablo Pass */         { .45f, .06f, .66f, 0,    0,     .08f, .03f, .06f, 0,    .25f, .14f, .38f },
    [4]  = /* Metro Square, snow */  { .75f, 0,    .02f, 1.0f, 0,     .18f, .14f, .12f, 0,    .09f, .10f, .28f },
    [5]  = /* Black Rock Stadium */  { .50f, 0,    0,    0,    .34f,  .03f, .20f, .08f, 0,    .13f, .04f, .36f },
    [6]  = /* Sunsprings */          { .37f, .95f, .05f, 0,    0,     .15f, .22f, .10f, 0,    .06f, .05f, .36f },
    [7]  = /* Thrills and Spills */  { .80f, .60f, .06f, 0,    .03f,  .06f, .30f, .11f, 0,    .07f, .05f, .26f },
    [8]  = /* LA Skyline */          { .50f, .05f, .02f, 0,    0,     .18f, .08f, .12f, 0,    .10f, .12f, .32f },
    [9]  = /* The Killing Field */   { .50f, .10f, .25f, 0,    .06f,  .06f, .20f, .08f, 0,    .14f, .06f, .30f },
    [10] = /* Brothers Grimm */      { .60f, .80f, .12f, 0,    0,     .14f, .18f, .10f, 0,    .08f, .06f, .38f },
    [11] = /* Dead Man's Crossing */ { .45f, .06f, .66f, 0,    0,     .08f, .03f, .06f, 0,    .25f, .14f, .38f },
    [12] = /* Grindhouse */          { .70f, .80f, .06f, 0,    0,     .15f, .22f, .10f, 0,    .07f, .06f, .32f },
    [13] = /* Final Boss */          { .45f, .04f, .10f, 0,    0,     .10f, .10f, .10f, 0,    .12f, .10f, .43f },
    [14] = /* Trench Warfare */      { .60f, .30f, .38f, 0,    0,     .13f, .04f, .08f, 0,    .16f, .15f, .38f },
    [15] = /* Ghetto Blaster */      { .80f, .16f, .05f, 0,    0,     .20f, .08f, .13f, 0,    .12f, .11f, .30f },
    [16] = /* Vertigo */             { .45f, .05f, .02f, 0,    0,     .18f, .08f, .12f, 0,    .10f, .12f, .32f },
    [17] = /* Merlin's Madness */    { .75f, .60f, .06f, 0,    .03f,  .06f, .30f, .11f, 0,    .07f, .05f, .26f },
    [18] = /* Killosseum */          { .50f, 0,    0,    0,    .34f,  .03f, .20f, .08f, 0,    .13f, .04f, .36f },
    [19] = /* Museum Massacre */     { .50f, 0,    0,    0,    0,     .16f, .30f, .14f, 0,    .02f, .02f, .30f },
    [20] = /* Ghost Town Gulch */    { .45f, .06f, .66f, 0,    0,     .08f, .03f, .06f, 0,    .25f, .14f, .38f },
};

typedef struct { float at[3], since, far_, hard, hot, no; } evw_blast;
static struct {
    volatile LONG state;                  /* 0 nobody has asked, 1 being made, 2 there, 3 there will be none */
    ID3D12RootSignature* rs; ID3D12PipelineState *cs[EVW_CS], *gs[EVW_GS]; ID3D12CommandSignature* cmd; ID3D12DescriptorHeap* heap; UINT step;
    ID3D12Resource *buf[EVW_US], *cb; u8* cb_map; u32 at, seen, frame, views; int anew, drawn, readable, match;      /* readable: the pools are as the drawing left them */
    u32 time; float clock; u32 ring;
    struct { u32 v; float at[3], speed[3]; int there; } car[EVW_CARS];
    struct { u32 id; float left; u8 on, was; float owed; } em[128];
    evw_blast blast[EVW_BLASTS]; u32 n_blast; int log; float fake, boom;
    evw_params p;
} g_evw;
typedef struct { u32 what, born, views; D3D12_GPU_VIRTUAL_ADDRESS cb; D3D12_GPU_DESCRIPTOR_HANDLE in, out; D3D12_CPU_DESCRIPTOR_HANDLE rtv, rtv2, dsv; ID3D12Resource *pic, *depth; float view[EVW_VIEWS][4]; int back; } evw_job;

static const char* const g_evw_cs[EVW_CS] = { "cs_begin", "cs_clear", "cs_ground", "cs_spawn", "cs_sparks", "cs_litter", "cs_glow" };
static const struct { const char *vs, *ps; } g_evw_gs[EVW_GS] = { { "vs_shade", "ps_shade" }, { "vs_litter", "ps_litter" }, { "vs_litter_far", "ps_litter" }, { "vs", "ps_glow" }, { "vs_spark", "ps_spark" }, { "vs_move", "ps_move" }, { "vs_move_far", "ps_move" }, { "vs_spark", "ps_spark_cover" } };
/* Its shaders by number, for the preparation (ev_own_shader): S_FALSE = no more. */
static HRESULT evw_shader(int i, ID3DBlob** out, ID3DBlob** err)
{
    static const char* const vs[] = { "vs_shade", "vs_litter", "vs_litter_far", "vs", "vs_spark", "vs_move", "vs_move_far" }, *const ps[] = { "ps_shade", "ps_litter", "ps_glow", "ps_spark", "ps_move", "ps_spark_cover" }; const int n = (int)(sizeof vs / sizeof *vs), m = (int)(sizeof ps / sizeof *ps);
    return i >= EVW_CS + n + m ? S_FALSE : ld_compile(g_evw_hlsl, sizeof g_evw_hlsl - 1u, "evil_live", NULL, NULL, i < EVW_CS ? g_evw_cs[i] : i < EVW_CS + n ? vs[i - EVW_CS] : ps[i - EVW_CS - n], i < EVW_CS ? "cs_5_0" : i < EVW_CS + n ? "vs_5_0" : "ps_5_0", 0, 0, out, err);
}

static int evw_pipelines(ID3D12PipelineState* cs[EVW_CS], ID3D12PipelineState* gs[EVW_GS], const char* text, size_t n)      /* text NULL: ours */
{
    if (!text) { text = g_evw_hlsl; n = sizeof g_evw_hlsl - 1u; } HRESULT hr = S_OK;
    for (int i = 0; i < EVW_CS + EVW_GS && SUCCEEDED(hr); i++) {
        ID3DBlob *a = NULL, *b = NULL, *err = NULL; const int k = i - EVW_CS; const char* const name = k < 0 ? g_evw_cs[i] : g_evw_gs[k].ps;
        if (k < 0) {
            hr = ld_compile(text, n, "evil_live", NULL, NULL, name, "cs_5_0", 0, 0, &a, &err); D3D12_COMPUTE_PIPELINE_STATE_DESC p = {0}; p.pRootSignature = g_evw.rs;
            if (SUCCEEDED(hr)) { p.CS.pShaderBytecode = a->lpVtbl->GetBufferPointer(a); p.CS.BytecodeLength = a->lpVtbl->GetBufferSize(a); hr = g.dev->lpVtbl->CreateComputePipelineState(g.dev, &p, &IID_ID3D12PipelineState, (void**)&cs[i]); }
        } else {
            hr = ld_compile(text, n, "evil_live", NULL, NULL, g_evw_gs[k].vs, "vs_5_0", 0, 0, &a, &err); if (SUCCEEDED(hr)) hr = ld_compile(text, n, "evil_live", NULL, NULL, name, "ps_5_0", 0, 0, &b, &err);
            if (SUCCEEDED(hr)) {
                D3D12_GRAPHICS_PIPELINE_STATE_DESC p = {0}; D3D12_RENDER_TARGET_BLEND_DESC* const m = &p.BlendState.RenderTarget[0]; const int piece = k == EVW_NEAR || k == EVW_FAR, two = k >= EVW_MOVE;
                p.pRootSignature = g_evw.rs; p.VS.pShaderBytecode = a->lpVtbl->GetBufferPointer(a); p.VS.BytecodeLength = a->lpVtbl->GetBufferSize(a); p.PS.pShaderBytecode = b->lpVtbl->GetBufferPointer(b); p.PS.BytecodeLength = b->lpVtbl->GetBufferSize(b);
                m->RenderTargetWriteMask = 7; if (!piece && !two) { m->BlendEnable = TRUE; m->SrcBlend = k == EVW_SHADE ? D3D12_BLEND_ZERO : D3D12_BLEND_ONE; m->DestBlend = k == EVW_SHADE ? D3D12_BLEND_SRC_COLOR : D3D12_BLEND_ONE; m->SrcBlendAlpha = m->DestBlendAlpha = D3D12_BLEND_ONE; m->BlendOp = m->BlendOpAlpha = k == EVW_SPARK ? D3D12_BLEND_OP_MAX : D3D12_BLEND_OP_ADD; }
                p.SampleMask = ~0u; p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; p.RasterizerState.DepthClipEnable = TRUE;
                if (piece) { p.DepthStencilState.DepthEnable = TRUE; p.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL; p.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL; p.DSVFormat = DXGI_FORMAT_D32_FLOAT_S8X24_UINT; }
                p.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; p.NumRenderTargets = 1; p.RTVFormats[0] = DXGI_FORMAT_R16G16B16A16_FLOAT; p.SampleDesc.Count = 1;
                if (two) {      /* the upscaler's motion and its mask of what must not be kept */
                    p.BlendState.IndependentBlendEnable = TRUE; m->RenderTargetWriteMask = k == EVW_SPARK_COVER ? 0 : 3; D3D12_RENDER_TARGET_BLEND_DESC* const c = &p.BlendState.RenderTarget[1]; c->RenderTargetWriteMask = 1; c->BlendEnable = TRUE; c->SrcBlend = c->DestBlend = c->SrcBlendAlpha = c->DestBlendAlpha = D3D12_BLEND_ONE; c->BlendOp = c->BlendOpAlpha = D3D12_BLEND_OP_MAX;
                    p.NumRenderTargets = 2; p.RTVFormats[0] = DXGI_FORMAT_R16G16_FLOAT; p.RTVFormats[1] = DXGI_FORMAT_R8_UNORM; }
                hr = g.dev->lpVtbl->CreateGraphicsPipelineState(g.dev, &p, &IID_ID3D12PipelineState, (void**)&gs[k]);
            }
        }
        if (FAILED(hr)) fprintf(stderr, "[evil2] live %s: 0x%08lX %s\n", name, (unsigned long)hr, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "");
        if (a) a->lpVtbl->Release(a); if (b) b->lpVtbl->Release(b); if (err) err->lpVtbl->Release(err);
    }
    return SUCCEEDED(hr);
}
static ID3D12Resource* evw_buffer(UINT64 bytes, int up)
{
    ID3D12Resource* o = NULL; D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = up ? D3D12_HEAP_TYPE_UPLOAD : D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = bytes; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; if (!up) d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    return SUCCEEDED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, up ? D3D12_RESOURCE_STATE_GENERIC_READ : D3D12_RESOURCE_STATE_UNORDERED_ACCESS, NULL, &IID_ID3D12Resource, (void**)&o)) ? o : NULL;
}
static DWORD WINAPI evw_make(void* none_)
{
    (void)none_; const ULONGLONG t0 = GetTickCount64(); D3D12_DESCRIPTOR_RANGE r[2] = {{0}}; r[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r[0].NumDescriptors = EVW_TS; r[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; r[1].NumDescriptors = EVW_US;
    D3D12_ROOT_PARAMETER rp[4] = {{0}}; rp[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; for (int i = 0; i < 2; i++) { rp[1 + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; rp[1 + i].DescriptorTable.NumDescriptorRanges = 1; rp[1 + i].DescriptorTable.pDescriptorRanges = &r[i]; }
    rp[3].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS; rp[3].Constants.ShaderRegister = 1; rp[3].Constants.Num32BitValues = 1;      /* whose picture */
    D3D12_STATIC_SAMPLER_DESC sm[2] = {{0}}; for (int i = 0; i < 2; i++) { sm[i].Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; sm[i].AddressU = sm[i].AddressV = sm[i].AddressW = i ? D3D12_TEXTURE_ADDRESS_MODE_CLAMP : D3D12_TEXTURE_ADDRESS_MODE_WRAP; sm[i].MaxLOD = D3D12_FLOAT32_MAX; sm[i].ShaderRegister = (UINT)i; }
    D3D12_ROOT_SIGNATURE_DESC rd = {0}; rd.NumParameters = 4; rd.pParameters = rp; rd.NumStaticSamplers = 2; rd.pStaticSamplers = sm; ID3DBlob *sig = NULL, *err = NULL;
    HRESULT hr = D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err); if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateRootSignature(g.dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&g_evw.rs); if (sig) sig->lpVtbl->Release(sig); if (err) err->lpVtbl->Release(err);
    D3D12_INDIRECT_ARGUMENT_DESC ia = {0}; ia.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW; D3D12_COMMAND_SIGNATURE_DESC cd = {0}; cd.ByteStride = 16; cd.NumArgumentDescs = 1; cd.pArgumentDescs = &ia; if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateCommandSignature(g.dev, &cd, NULL, &IID_ID3D12CommandSignature, (void**)&g_evw.cmd);
    D3D12_DESCRIPTOR_HEAP_DESC hd = {0}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hd.NumDescriptors = EVW_SET * EVW_FRAMES; hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE; if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_evw.heap);
    g_evw.step = g.dev->lpVtbl->GetDescriptorHandleIncrementSize(g.dev, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); int ok = SUCCEEDED(hr) && evw_pipelines(g_evw.cs, g_evw.gs, NULL, 0);
    static const UINT64 size[EVW_US] = { (UINT64)EVW_SPARKS * EVW_SPARK_BYTES, (UINT64)EVW_LITTER * EVW_VIEWS * EVW_LITTER_BYTES, (UINT64)EVW_GROUND * EVW_GROUND * EVW_VIEWS * EVW_GROUND_BYTES, EVW_LIST * 4ull, EVW_ARGS * 4ull, EVW_GLOW * EVW_GLOW * EVW_VIEWS * 16ull, 0 };
    for (int i = 0; ok && i < EVW_U_GLOW; i++) ok = (g_evw.buf[i] = evw_buffer(size[i], 0)) != NULL;
    if (ok) { D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC d = {0}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = EVW_GLOW * EVW_VIEWS; d.Height = EVW_GLOW; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS; ok = SUCCEEDED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, NULL, &IID_ID3D12Resource, (void**)&g_evw.buf[EVW_U_GLOW])); }
    D3D12_RANGE none = {0}; ok = ok && (g_evw.cb = evw_buffer((UINT64)EVW_FRAMES * EVW_ROW, 1)) != NULL && SUCCEEDED(g_evw.cb->lpVtbl->Map(g_evw.cb, 0, &none, (void**)&g_evw.cb_map));
    UINT64 all = 0; for (int i = 0; i < EVW_U_GLOW; i++) all += size[i];
    fprintf(stderr, ok ? "[evil2] live: made in %llu ms, %.1f MB of the card\n" : "[evil2] live: it cannot be made (%llu ms, %.1f MB)\n", (unsigned long long)(GetTickCount64() - t0), (double)all / 1048576.0); InterlockedExchange(&g_evw.state, ok ? 2 : 3); return 0;
}

/* ---- what the title does ---- */
static double evw_double(u32 a) { u64 v = 0; for (int i = 0; i < 8; i++) v = v << 8 | vm_base[a + (u32)i]; double d; memcpy(&d, &v, 8); return d; }
static int evw_there(u32 a) { return a >= 0x10000u && a < 0x61200000u && !(a & 3u); }
static int evw_v3(u32 a, float o[3], float most) { for (u32 i = 0; i < 3u; i++) { o[i] = ld_tm_be_float(a + 4u * i); if (!(fabsf(o[i]) < most)) return 0; } return 1; }
/* What each effect of the title is here.  burst: sparks, embers, splinters at once; fire: embers a second; blast: how far and how hard it pushes. */
typedef struct { u8 id; u16 spark, ember, splinter; float fast; u16 fire; float far_, hard; } evw_kind;
static const evw_kind g_evw_kind[] = {
    { 0x14, 420, 220, 50, 90, 0, 26, 58 },   { 0x0E, 260, 90, 16, 80, 0, 0, 0 },     { 0x50, 260, 90, 16, 80, 0, 0, 0 },     { 0x02, 200, 90, 10, 70, 0, 0, 0 },     { 0x6E, 200, 90, 10, 70, 0, 0, 0 },     { 0x7B, 200, 90, 10, 70, 0, 0, 0 },     { 0x9F, 200, 90, 10, 70, 0, 0, 0 },     { 0x0F, 200, 90, 10, 70, 0, 0, 0 },
    { 0x19, 26, 0, 0, 48, 0, 0, 0 },        { 0x28, 26, 0, 0, 48, 0, 0, 0 },        { 0x5C, 26, 0, 0, 48, 0, 0, 0 },        { 0x7E, 60, 0, 2, 60, 0, 0, 0 },        { 0x15, 60, 0, 2, 60, 0, 0, 0 },        { 0x18, 60, 0, 2, 60, 0, 0, 0 },        { 0x9E, 60, 0, 2, 60, 0, 0, 0 },
    { 0x00, 0, 60, 0, 40, 0, 34, 78 },      { 0x16, 0, 60, 0, 40, 0, 34, 78 },      { 0x2B, 0, 60, 0, 40, 0, 34, 78 },      { 0x2C, 0, 60, 0, 40, 0, 34, 78 },      { 0x2D, 0, 60, 0, 40, 0, 34, 78 },      { 0x2E, 0, 60, 0, 40, 0, 34, 78 },      { 0x39, 0, 60, 0, 40, 0, 40, 88 },      { 0x3B, 0, 60, 0, 40, 0, 40, 88 },
    { 0x5E, 0, 60, 0, 40, 0, 40, 88 },      { 0x98, 0, 60, 0, 40, 0, 40, 88 },      { 0x33, 0, 0, 0, 40, 0, 58, 105 },      { 0x5D, 0, 0, 0, 40, 0, 58, 105 },      { 0x47, 0, 0, 0, 40, 0, 45, 90 },
    { 0x11, 0, 0, 0, 9, 60, 0, 0 },         { 0x21, 0, 0, 0, 9, 60, 0, 0 },         { 0x54, 0, 0, 0, 9, 50, 0, 0 },         { 0x59, 0, 0, 0, 9, 50, 0, 0 },         { 0x5A, 0, 0, 0, 9, 50, 0, 0 },         { 0x64, 0, 0, 0, 9, 50, 0, 0 },         { 0x65, 0, 0, 0, 9, 50, 0, 0 },         { 0x66, 0, 0, 0, 9, 50, 0, 0 },         { 0x67, 0, 0, 0, 9, 50, 0, 0 },
    { 0x76, 0, 0, 0, 9, 40, 0, 0 },         { 0x77, 0, 0, 0, 9, 40, 0, 0 },         { 0x87, 0, 0, 0, 9, 40, 0, 0 },
};
static u32 evw_source(evw_params* p, u32 born, const float at[3], float around, const float way[3], float wide, float v0, float v1, float l0, float l1, int kind, float heat, float size, int n)
{
    if (n <= 0 || p->born[3] >= EVW_SOURCES) return born; if (born + (u32)n > 6000u) return born; float (*q)[4] = p->source[p->born[3]++];
    for (int i = 0; i < 3; i++) { q[0][i] = at[i]; q[1][i] = way[i]; } q[0][3] = (float)born; q[1][3] = wide; q[2][0] = v0; q[2][1] = v1; q[2][2] = l0; q[2][3] = l1; q[3][0] = (float)kind; q[3][1] = heat; q[3][2] = size; q[3][3] = around; return born + (u32)n;
}
static void evw_boom(const float at[3], float far_, float hard, float hot)      /* several effects make up one explosion: they are one blast */
{
    for (u32 i = 0; i < EVW_BLASTS; i++) { evw_blast* const b = &g_evw.blast[i]; if (b->far_ > 0 && b->since < .3f) { const float x = b->at[0] - at[0], y = b->at[1] - at[1], z = b->at[2] - at[2]; if (x * x + y * y + z * z < 18 * 18) { if (far_ > b->far_) b->far_ = far_; if (hard > b->hard) b->hard = hard; if (hot > b->hot) b->hot = hot; return; } } }
    evw_blast* const b = &g_evw.blast[g_evw.n_blast++ % EVW_BLASTS]; memcpy(b->at, at, 12); b->since = 0; b->far_ = far_; b->hard = hard; b->hot = hot; b->no = (float)(g_evw.n_blast & 1023u);
}
static void evw_events(evw_params* p, float dt)
{
    u32 born = p->born[0]; for (u32 i = 0; i < EVW_BLASTS; i++) { evw_blast* const b = &g_evw.blast[i]; if (b->far_ > 0 && (b->since += dt) > 3) b->far_ = 0; }
    for (u32 i = 0; i < 128u; i++) { g_evw.em[i].was = g_evw.em[i].on; g_evw.em[i].on = 0; }
    int i = (int16_t)(vm_base[EVW_TM_EMITTER_FIRST] << 8 | vm_base[EVW_TM_EMITTER_FIRST + 1u]);
    for (int k = 0; k < 128 && i >= 0 && i < 128; k++) {
        const u32 e = EVW_TM_EMITTERS + (u32)i * 0x1670u, id = ld_tm_be_u32(e + 0x165Cu), flags = ld_tm_be_u32(e + 0x15DCu), to = ld_tm_be_u32(e + 0x15C0u); const float wait = ld_tm_be_float(e + 0x15E0u), left = ld_tm_be_float(e + 0x15E4u); const int j = i; i = (int16_t)(vm_base[e + 0x1668u] << 8 | vm_base[e + 0x1669u]);
        const int fresh = !g_evw.em[j].was || g_evw.em[j].id != id || left > g_evw.em[j].left + .05f; if (g_evw.em[j].on) break; g_evw.em[j].on = 1; g_evw.em[j].id = id; g_evw.em[j].left = left; if (fresh) g_evw.em[j].owed = -1; if (wait > 0) { g_evw.em[j].on = 0; continue; }
        const int begins = g_evw.em[j].owed < 0; if (begins) g_evw.em[j].owed = 0; float at[3], v[3] = { 0, 0, 0 }; if (!evw_v3(e + 0x14E0u, at, 40000)) continue;
        if (flags & 0x20000000u) { float m[4][3]; int good = evw_there(to); for (u32 q = 0; good && q < 4u; q++) good = evw_v3(to + 16u * q, m[q], 40000); if (!good) continue; float w[3]; for (int q = 0; q < 3; q++) w[q] = at[0] * m[0][q] + at[1] * m[1][q] + at[2] * m[2][q] + m[3][q]; memcpy(at, w, 12); }
        if (g_evw.log && begins) fprintf(stderr, "[evil2] live, frame %u: effect %02X at %.1f %.1f %.1f, %.2f s, scale %.2f, size %.1f %.1f, %u pieces, flags %08X\n", g_ld_frames, id, at[0], at[1], at[2], left, ld_tm_be_float(e + 0x1628u), ld_tm_be_float(e + 0x1608u), ld_tm_be_float(e + 0x160Cu), vm_base[e + 0x1665u], flags);
        float far2 = 1e12f; for (u32 q = 0; q < p->more[0]; q++) { const float dx = at[0] - p->v[q].eye[0], dy = at[1] - p->v[q].eye[1], d2 = dx * dx + dy * dy; if (d2 < far2) far2 = d2; } if (far2 > 420.f * 420.f) continue; const evw_kind* a = NULL; for (u32 q = 0; q < sizeof g_evw_kind / sizeof *g_evw_kind; q++) if (g_evw_kind[q].id == id) { a = &g_evw_kind[q]; break; } if (!a || id > 255u) continue;
        evw_v3(e + 0x15A0u, v, 400); float way[3] = { v[0], v[1], v[2] + .2f }; float l = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]); for (int q = 0; q < 3; q++) way[q] = l > .05f ? way[q] / l : q == 2;
        const float few = far2 > 160.f * 160.f ? .4f : 1; if (begins) {
            const float big = id == 0x14u ? ld_tm_be_float(e + 0x1628u) : 1, k = big > .15f && big < 4 ? sqrtf(big) : 1, many = few * k;      /* 14 is every burst from a piece of wreck (.25) to a car (2) */
            if (a->far_ > 0) evw_boom(at, a->far_ * k, a->hard * k, k);
            born = evw_source(p, born, at, .6f, way, .9f, k * a->fast * .2f, k * a->fast * 1.15f, .45f, 2.1f, 0, 1, .017f, (int)(a->spark * many)); born = evw_source(p, born, at, .6f, way, .85f, k * a->fast * .15f, k * a->fast * .7f, 1.5f, 4.0f, 2, 1, .036f, (int)(a->splinter * many)); born = evw_source(p, born, at, 3.5f, way, .85f, 4, 30, 1.8f, 5.2f, 1, .9f, .019f, (int)(a->ember * many));
        }
        if (a->fire && dt > 0) { g_evw.em[j].owed += a->fire * dt * few; const int n = (int)g_evw.em[j].owed; g_evw.em[j].owed -= (float)n; const float up[3] = { 0, 0, 1 }; at[2] += .8f; born = evw_source(p, born, at, 1.6f, up, .6f, 3, a->fast, .9f, 3.2f, 1, .95f, .016f, n); }
    }
    p->born[0] = born; p->born[1] = g_evw.ring; g_evw.ring = (g_evw.ring + born) % EVW_SPARKS;
    for (u32 q = 0; q < EVW_BLASTS; q++) { const evw_blast* const b = &g_evw.blast[q]; if (!(b->far_ > 0)) continue; float (*o)[4] = p->blast[p->n[1]++]; memcpy(o[0], b->at, 12); o[0][3] = b->since; o[1][0] = b->far_; o[1][1] = b->hard; o[1][2] = b->hot; o[1][3] = b->no; const float light = expf(-b->since * 4.0f) * 5 / p->v[0].jit[2]; if (light < .02f) continue; float (*w)[4] = p->light[p->n[2]++]; memcpy(w[0], b->at, 12); w[0][2] += 5; w[0][3] = b->far_ * 1.5f; w[1][0] = light; w[1][1] = light * .5f; w[1][2] = light * .18f; }
}
static void evw_cars(evw_params* p, float dt)
{
    for (u32 i = 0; i < EVW_CARS; i++) {
        const u32 v = ld_tm_be_u32(EVW_TM_VEHICLES + 4u * i), n = evw_there(v) ? ld_tm_be_u32(v + 8u) : 0; float m[4][3]; int good = evw_there(n); for (u32 q = 0; good && q < 4u; q++) good = evw_v3(n + 0x10u + 16u * q, m[q], 40000); for (int q = 0; good && q < 3; q++) { const float l = m[q][0] * m[q][0] + m[q][1] * m[q][1] + m[q][2] * m[q][2]; good = l > .25f && l < 4; }
        if (!good || (i && v == g_evw.car[0].v)) { g_evw.car[i].there = 0; continue; }
        if (!g_evw.car[i].there || g_evw.car[i].v != v) { memset(&g_evw.car[i], 0, sizeof g_evw.car[i]); memcpy(g_evw.car[i].at, m[3], 12); g_evw.car[i].v = v; g_evw.car[i].there = 1; }
        if (dt > 0) { float s[3], l = 0; for (int q = 0; q < 3; q++) { s[q] = (m[3][q] - g_evw.car[i].at[q]) / dt; l += s[q] * s[q]; } const float k = l > 330.f * 330.f ? 0 : 1 - expf(-dt * 30); for (int q = 0; q < 3; q++) { g_evw.car[i].speed[q] = k > 0 ? g_evw.car[i].speed[q] + (s[q] - g_evw.car[i].speed[q]) * k : 0; g_evw.car[i].at[q] = m[3][q]; } }
        if (p->n[0] >= EVW_MOVERS) continue;
        float (*o)[4] = p->mover[p->n[0]++]; const float l = sqrtf(m[1][0] * m[1][0] + m[1][1] * m[1][1] + m[1][2] * m[1][2]); for (int q = 0; q < 3; q++) { o[0][q] = m[3][q]; o[1][q] = g_evw.car[i].speed[q]; o[2][q] = m[1][q] / l; } o[0][3] = 8; o[1][3] = 3.3f; o[2][3] = 2.1f;
    }
}
/* Every player's camera, and the light of the place; 0: there are none to be had. */
static int evw_cameras(evw_params* p)
{
    const u32 t = ev_table(0); if (!t) return 0; float jx = 0, jy = 0; if (g_ups_on) ups_offset(&jx, &jy); jx *= LD_KA(LD_SQ(&g.surfaces[g_ev.sa])); jy *= g_ev.f[0].time[2]; p->more[0] = g_ev.views < EVW_VIEWS ? g_ev.views : EVW_VIEWS; memcpy(p->world, g_ev.f[0].still, sizeof p->world);
    p->pic[0] = g_ev.f[0].size[0]; p->pic[1] = g_ev.f[0].size[1]; p->pic[2] = g_ev.f[0].size[2]; p->pic[3] = g_ev.f[0].size[3];
    for (u32 k = 0; k < p->more[0]; k++) {
        evw_view* const v = &p->v[k]; const ev_cb* const f = &g_ev.f[k]; const u32 a = t + 0x20u + k * 0x340u; float tl[3], tr[3], bl[3]; memcpy(v->vp, f->clip, 64); memcpy(v->last, f->clip_last, 64);
        v->view[0] = f->rect[0]; v->view[1] = f->rect[1]; v->view[2] = f->rect[0] + f->rect[2]; v->view[3] = f->rect[1] + f->rect[3]; const float vw = f->rect[2], vh = f->rect[3]; if (!(vw > 1 && vh > 1)) return 0;
        for (u32 i = 0; i < 3u; i++) { v->eye[i] = ev_be(a + 0x310u + 4u * i); bl[i] = ev_be(a + 0x2A0u + 4u * i) - v->eye[i]; tr[i] = ev_be(a + 0x2C0u + 4u * i) - v->eye[i]; tl[i] = ev_be(a + 0x2D0u + 4u * i) - v->eye[i]; if (!(fabsf(v->eye[i]) < 60000)) return 0; }
        for (u32 i = 0; i < 3u; i++) { v->rx[i] = (tr[i] - tl[i]) / vw; v->ry[i] = (bl[i] - tl[i]) / vh; v->r0[i] = tl[i] - v->rx[i] * (v->view[0] + jx) - v->ry[i] * (v->view[1] + jy); }
        const float n = ev_be(a + 0x330u), far_ = ev_be(a + 0x334u); if (!(n > .01f && far_ > n)) return 0; v->r0[3] = 1 - far_ / n; v->rx[3] = far_ / n; v->eye[3] = far_; v->jit[0] = jx; v->jit[1] = jy; v->jit[2] = f->time[3] > .05f ? f->time[3] : .05f;
        for (int i = 0; i < 4; i++) { v->vp[i * 4] += v->vp[i * 4 + 3] * 2.0f * jx / vw; v->vp[i * 4 + 1] -= v->vp[i * 4 + 3] * 2.0f * jy / vh; }      /* drawn as the scene is: a part of a pixel aside */
    }
    float way[3]; for (u32 i = 0; i < 3u; i++) { way[i] = -ld_tm_be_float(EVW_TM_SUN_WAY + 4u * i); p->sunc[i] = vm_base[EVW_TM_SUN_ON] ? ld_tm_be_float(EVW_TM_SUN_LIGHT + 4u * i) : 0; p->up[i] = ld_tm_be_float(EVW_TM_SKY_LIGHT + 4u * i); p->dn[i] = ld_tm_be_float(EVW_TM_GROUND_LIGHT + 4u * i); }
    for (u32 i = 0; i < 3u; i++) { if (!(p->sunc[i] >= 0 && p->sunc[i] < 100)) p->sunc[i] = 0; if (!(p->up[i] >= 0 && p->up[i] < 100)) p->up[i] = .3f; if (!(p->dn[i] >= 0 && p->dn[i] < 100)) p->dn[i] = .2f; }
    float l = sqrtf(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]); if (!(l > .1f && l < 10)) { way[0] = way[1] = 0; way[2] = l = 1; } for (int i = 0; i < 3; i++) p->sun[i] = way[i] / l;
    const float s = (p->sunc[0] * .3f + p->sunc[1] * .6f + p->sunc[2] * .1f) * (p->sun[2] > 0 ? p->sun[2] : 0), k = p->up[0] * .3f + p->up[1] * .6f + p->up[2] * .1f; p->sun[3] = s / (s + k + 1e-4f); return 1;
}

/* What lies here (g_evw_place). */
static void evw_mix(evw_params* p)
{
    u32 map = (u32)ev_live("live.map", -1); if (map > 20u) { map = ld_tm_be_u32(EVW_TM_MAP); if (!map || map > 20u) map = vm_base[EVW_TM_MAP_NOW]; if (map > 20u) map = 1; } evw_place here = g_evw_place[map]; if (g_wx.no_snow) { here.snow = 0; here.twig = .10f; } else if (g_wx.kind == WX_SNOW) { here.snow = 1; here.leaf *= .3f; } const evw_place* const m = &here;      /* powder lies where snow lies: the match's weather (rsx_weather.h) */
    p->wind[2] = m->much * ev_live("live.much", 1); p->wind[3] = ev_live("live.white", 0); p->fine[0] = m->leaf; p->fine[1] = m->twig; p->fine[2] = m->snow; p->fine[3] = m->foil; p->coarse[0] = m->news; p->coarse[1] = m->flyer; p->coarse[2] = m->ball; p->coarse[3] = m->cup; p->coarse2[0] = m->can; p->coarse2[1] = m->bag; p->coarse2[2] = m->shred;
    if (!g_evw.match) p->wind[2] = p->fine[2] = 0;      /* the menus: their cars stand in no list and carry no mark, so to the map of the ground they are ground, and what lies on the ground lay on their hoods */
}
/* The tornadoes of rsx_storm.h (Twister's), when that is in the program. */
static void evw_storms(evw_params* p)
{
#ifdef RSX_STORM_H
    const u32 want = rsx_upscale_frame(); u32 old = 240; int n = 0; rsx_storm s[RSX_STORMS];
    AcquireSRWLockShared(&g_storm_lock); for (u32 k = 0; k < STORM_SETS; k++) if (want - g_storm_set[k].frame < old) { old = want - g_storm_set[k].frame; n = g_storm_set[k].n; if (n > 0) memcpy(s, g_storm_set[k].s, sizeof *s * (size_t)n); } ReleaseSRWLockShared(&g_storm_lock);
    for (int i = 0; i < n && p->n[3] < EVW_WHIRLS; i++) { if (!(s[i].gone < 1 && s[i].up > 0)) continue; float (*w)[4] = p->whirl[p->n[3]++]; memcpy(w[0], s[i].foot, 12); w[0][3] = s[i].narrow * 1.5f > 4 ? s[i].narrow * 1.5f : 4; w[1][0] = s[i].high > 10 ? s[i].high : 10; w[1][1] = s[i].turn; w[1][2] = s[i].up * (1 - s[i].gone); }
#else
    (void)p;
#endif
}
/* For the bench, where nothing moves: a car and a blast that the title does not know of. */
static void evw_pretend(evw_params* p, float dt)
{
    const float v = ev_live("live.drive", 0), every = ev_live("live.boom", 0), off = ev_live("live.off", 30); float f[2] = { p->v[0].r0[0] + p->v[0].rx[0] * (p->v[0].view[0] + p->v[0].view[2]) * .5f, p->v[0].r0[1] + p->v[0].rx[1] * (p->v[0].view[0] + p->v[0].view[2]) * .5f }; const float l = sqrtf(f[0] * f[0] + f[1] * f[1]); if (!(l > 0)) return; f[0] /= l; f[1] /= l; const float foot = ev_live("live.foot", 0);
    if (ev_live("live.storm", 0) > 0 && p->n[3] < EVW_WHIRLS) { float (*w)[4] = p->whirl[p->n[3]++]; w[0][0] = p->v[0].eye[0] + f[0] * off; w[0][1] = p->v[0].eye[1] + f[1] * off; w[0][2] = p->v[0].eye[2] - 6 + foot; w[0][3] = 7; w[1][0] = 90; w[1][1] = 1.4f; w[1][2] = 1; }
    if (v > 0 && p->n[0] < EVW_MOVERS) { g_evw.fake += v * dt; if (g_evw.fake > 260) g_evw.fake = 0; const float x = g_evw.fake - 130; float (*o)[4] = p->mover[p->n[0]++]; o[0][0] = p->v[0].eye[0] + f[0] * off + f[1] * x; o[0][1] = p->v[0].eye[1] + f[1] * off - f[0] * x; o[0][2] = p->v[0].eye[2] - 6 + foot; o[0][3] = 8; o[1][0] = f[1] * v; o[1][1] = -f[0] * v; o[1][3] = 3.3f; o[2][0] = f[1]; o[2][1] = -f[0]; o[2][3] = 2.1f; }
    if (every > 0) { g_evw.boom += dt; if (g_evw.boom > every) { g_evw.boom = 0; const float at[3] = { p->v[0].eye[0] + f[0] * off, p->v[0].eye[1] + f[1] * off, p->v[0].eye[2] - 6 + foot }, up[3] = { 0, 0, 1 }; evw_boom(at, 34, 78, 1); u32 born = 0; born = evw_source(p, born, at, .6f, up, .9f, 18, 103, .45f, 2.1f, 0, 1, .017f, 420); born = evw_source(p, born, at, .6f, up, .85f, 13, 63, 1.5f, 4.0f, 2, 1, .036f, 50); born = evw_source(p, born, at, 3.5f, up, .85f, 4, 30, 1.8f, 5.2f, 1, .9f, .019f, 220); p->born[0] = born; } }
}

/* ---- a frame ---- */
static void evw_to(D3D12_RESOURCE_BARRIER* b, UINT* n, ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) { if (!r) return; D3D12_RESOURCE_BARRIER* const o = &b[(*n)++]; memset(o, 0, sizeof *o); o->Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; o->Transition.pResource = r; o->Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; o->Transition.StateBefore = from; o->Transition.StateAfter = to; }
static void evw_buffers(D3D12_RESOURCE_BARRIER* b, UINT* n, int back)      /* written by the simulation, read by the drawing */
{
    static const struct { u8 i; D3D12_RESOURCE_STATES s; } k[5] = { { EVW_U_SPARKS, EV_READ }, { EVW_U_LITTER, EV_READ }, { EVW_U_LIST, EV_READ }, { EVW_U_ARGS, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT }, { EVW_U_GLOW, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE } };
    for (int i = 0; i < 5; i++) evw_to(b, n, g_evw.buf[k[i].i], back ? k[i].s : D3D12_RESOURCE_STATE_UNORDERED_ACCESS, back ? D3D12_RESOURCE_STATE_UNORDERED_ACCESS : k[i].s);
}
static void evw_told(ID3D12GraphicsCommandList* l, const evw_job* j, int compute, u32 v)      /* behind each pipeline: where its things are (rsx_numbers.h) */
{
    if (compute) { l->lpVtbl->SetComputeRootConstantBufferView(l, 0, j->cb); l->lpVtbl->SetComputeRootDescriptorTable(l, 1, j->in); l->lpVtbl->SetComputeRootDescriptorTable(l, 2, j->out); l->lpVtbl->SetComputeRoot32BitConstant(l, 3, v, 0); }
    else { l->lpVtbl->SetGraphicsRootConstantBufferView(l, 0, j->cb); l->lpVtbl->SetGraphicsRootDescriptorTable(l, 1, j->in); l->lpVtbl->SetGraphicsRootDescriptorTable(l, 2, j->out); l->lpVtbl->SetGraphicsRoot32BitConstant(l, 3, v, 0); }
}
static void evw_draw(ID3D12GraphicsCommandList* l, const void* data)      /* with the real list, in its turn. what: 0 the step; 1 the litter; 2 the sparks; 3 motion and mask for the upscaler */
{
    evw_job j; memcpy(&j, data, sizeof j); D3D12_RESOURCE_BARRIER b[12]; UINT n = 0; l->lpVtbl->SetDescriptorHeaps(l, 1, &g_evw.heap);
    if (j.what == 0) {
        if (j.back) { evw_buffers(b, &n, 1); l->lpVtbl->ResourceBarrier(l, n, b); }
        l->lpVtbl->SetComputeRootSignature(l, g_evw.rs); evw_told(l, &j, 1, 0);
        const u32 size[EVW_CS][2] = { { 1, 1 }, { EVW_GLOW * EVW_GLOW * 4u / 64u * j.views, 1 }, { 1, 1 }, { (j.born + 63u) / 64u, 1 }, { EVW_SPARKS / 64u, 1 }, { EVW_LITTER / 64u * j.views, 1 }, { EVW_GLOW / 8u * j.views, EVW_GLOW / 8u } };
        D3D12_RESOURCE_BARRIER u; memset(&u, 0, sizeof u); u.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
        for (int i = 0; i < EVW_CS; i++) {
            if (!size[i][0]) continue; if (i > EVW_SEE) l->lpVtbl->ResourceBarrier(l, 1, &u); l->lpVtbl->SetPipelineState(l, g_evw.cs[i]); if (ld_root_again()) evw_told(l, &j, 1, 0); if (i != EVW_SEE) { l->lpVtbl->Dispatch(l, size[i][0], size[i][1], 1); continue; }
            for (u32 v = 0; v < j.views; v++) { const float* q = j.view[v]; l->lpVtbl->SetComputeRoot32BitConstant(l, 3, v, 0); l->lpVtbl->Dispatch(l, ((u32)(q[2] - q[0]) / 4u + 7u) / 8u, ((u32)(q[3] - q[1]) / 4u + 7u) / 8u, 1); } l->lpVtbl->SetComputeRoot32BitConstant(l, 3, 0, 0);      /* every player looks at the ground */
        }
        n = 0; evw_buffers(b, &n, 0); l->lpVtbl->ResourceBarrier(l, n, b); return;
    }
    l->lpVtbl->SetGraphicsRootSignature(l, g_evw.rs); evw_told(l, &j, 0, 0); l->lpVtbl->IASetPrimitiveTopology(l, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
#define EVW_EACH(more) for (u32 v = 0; v < j.views; v++) { const float* q = j.view[v]; const D3D12_VIEWPORT vp = { q[0], q[1], q[2] - q[0], q[3] - q[1], 0, 1 }; const D3D12_RECT rc = { (LONG)q[0], (LONG)q[1], (LONG)q[2], (LONG)q[3] }; l->lpVtbl->RSSetViewports(l, 1, &vp); l->lpVtbl->RSSetScissorRects(l, 1, &rc); l->lpVtbl->SetGraphicsRoot32BitConstant(l, 3, v, 0); more }
#define EVW_PIPE(i) l->lpVtbl->SetPipelineState(l, g_evw.gs[i]); if (ld_root_again()) evw_told(l, &j, 0, v);
#define EVW_DRAW(i, list) EVW_PIPE(i) l->lpVtbl->ExecuteIndirect(l, g_evw.cmd, 1, g_evw.buf[EVW_U_ARGS], v * 64u + (list) * 16u, NULL, 0);
    if (j.what == 3) { const D3D12_CPU_DESCRIPTOR_HANDLE two[2] = { j.rtv, j.rtv2 }; l->lpVtbl->OMSetRenderTargets(l, 2, two, FALSE, NULL); EVW_EACH(EVW_DRAW(EVW_MOVE_FAR, 2u) EVW_DRAW(EVW_MOVE, 1u) EVW_DRAW(EVW_SPARK_COVER, 0u)) return; }
    evw_to(b, &n, j.pic, EV_READ, D3D12_RESOURCE_STATE_RENDER_TARGET); l->lpVtbl->ResourceBarrier(l, n, b); n = 0; l->lpVtbl->OMSetRenderTargets(l, 1, &j.rtv, FALSE, NULL);
    if (j.what == 1) {
        EVW_EACH(EVW_DRAW(EVW_SHADE, 3u)) evw_to(b, &n, j.depth, EV_READ, D3D12_RESOURCE_STATE_DEPTH_WRITE); l->lpVtbl->ResourceBarrier(l, n, b); n = 0; l->lpVtbl->OMSetRenderTargets(l, 1, &j.rtv, FALSE, &j.dsv);
        EVW_EACH(EVW_DRAW(EVW_NEAR, 1u) EVW_DRAW(EVW_FAR, 2u)) evw_to(b, &n, j.depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, EV_READ);
    } else EVW_EACH(EVW_PIPE(EVW_LIGHT) l->lpVtbl->DrawInstanced(l, 3, 1, 0, 0); EVW_DRAW(EVW_SPARK, 0u))
#undef EVW_DRAW
#undef EVW_PIPE
#undef EVW_EACH
    evw_to(b, &n, j.pic, D3D12_RESOURCE_STATE_RENDER_TARGET, EV_READ); l->lpVtbl->ResourceBarrier(l, n, b);
}
static void evw_tables(u32 k)      /* set k: what the shaders read and write */
{
    D3D12_CPU_DESCRIPTOR_HANDLE h; g_evw.heap->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_evw.heap, &h); h.ptr += (SIZE_T)k * EVW_SET * g_evw.step; static const UINT stride[EVW_US] = { EVW_SPARK_BYTES, EVW_LITTER_BYTES, EVW_GROUND_BYTES, 4, 0, 4, 0 }, count[EVW_US] = { EVW_SPARKS, EVW_LITTER * EVW_VIEWS, EVW_GROUND * EVW_GROUND * EVW_VIEWS, EVW_LIST, EVW_ARGS, EVW_GLOW * EVW_GLOW * EVW_VIEWS * 4, 0 };
    for (int i = 0; i < EVW_TS; i++, h.ptr += g_evw.step) {
        if (i == EVW_T_DEPTH || i == EVW_T_CLASS) { ev_srv(h, g_ev.src[EV_T_DEPTH], i == EVW_T_CLASS ? EV_T_NUMBER : EV_T_DEPTH); continue; }
        if (i == EVW_T_SHADE || i == EVW_T_SCENE || i == EVW_T_ALBEDO) { ev_srv(h, i == EVW_T_SCENE ? g_ev.light : g_ev.src[i == EVW_T_SHADE ? EV_T_NORMAL : EV_T_ALBEDO], EV_T_LIGHT); continue; }
        if (i == EVW_T_GLOW) { ev_srv(h, g_evw.buf[EVW_U_GLOW], EV_T_LIGHT); continue; }
        const int u = i == EVW_T_SPARKS ? EVW_U_SPARKS : i == EVW_T_LITTER ? EVW_U_LITTER : EVW_U_LIST; D3D12_SHADER_RESOURCE_VIEW_DESC d = {0}; d.ViewDimension = D3D12_SRV_DIMENSION_BUFFER; d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; d.Buffer.NumElements = count[u]; d.Buffer.StructureByteStride = stride[u]; g.dev->lpVtbl->CreateShaderResourceView(g.dev, g_evw.buf[u], &d, h);
    }
    for (int i = 0; i < EVW_US; i++, h.ptr += g_evw.step) {
        D3D12_UNORDERED_ACCESS_VIEW_DESC d = {0}; if (i == EVW_U_GLOW) { d.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; d.Format = DXGI_FORMAT_R16G16B16A16_FLOAT; } else { d.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; d.Buffer.NumElements = count[i]; d.Buffer.StructureByteStride = stride[i]; if (i == EVW_U_ARGS) { d.Format = DXGI_FORMAT_R32_TYPELESS; d.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW; } }
        g.dev->lpVtbl->CreateUnorderedAccessView(g.dev, g_evw.buf[i], NULL, &d, h);
    }
}
static evw_job g_evw_job;
static void evw_mark(u32 what)      /* its own lines in the table of times */
{
    static const char* const say[4] = { "live: its step", "live: the litter", "live: the sparks", "live: for the upscaler" }; if (g_gp.on <= 0) return; const u32 tag = 0xE0010F00u + what; u32 k = 0; while (k < g_ev.n_name && g_ev.name[k].tag != tag) k++;
    if (k == g_ev.n_name && k < 64u) { g_ev.name[k].tag = tag; snprintf(g_ev.name[k].say, sizeof g_ev.name[k].say, "%s", say[what & 3u]); g_ev.n_name++; } ld_gp_mark(tag);
}
static void evw_do(u32 what)
{
    evw_job j = g_evw_job; j.what = what; if (what) { j.pic = g_ev.light; g_ev.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_ev.rtv, &j.rtv); j.rtv.ptr += (SIZE_T)(g_ev.rtv_at++ % EV_SLOTS) * g_ev.rtv_step; g.dev->lpVtbl->CreateRenderTargetView(g.dev, j.pic, NULL, j.rtv); }
    evw_mark(what); g_ld_bind_epoch++; ld_ups_call(evw_draw, &j, sizeof j);
}
static void evw_motion(ID3D12GraphicsCommandList* l, D3D12_CPU_DESCRIPTOR_HANDLE motion, D3D12_CPU_DESCRIPTOR_HANDLE cover) { (void)l; evw_job j = g_evw_job; j.what = 3; j.rtv = motion; j.rtv2 = cover; evw_mark(3); g_ld_bind_epoch++; ld_ups_call(evw_draw, &j, sizeof j); }
/* The scene without smoke and fire is there: all takes its next step, and the litter is drawn into it. */
static void evw_step(void)
{
    g_evw.drawn = 0;
    if (g_evw.state != 2) { if (!InterlockedCompareExchange(&g_evw.state, 1, 0)) { g_evw.log = ev_env("LD_EVIL_LIVE_LOG", 0); g_evw.anew = 1; const HANDLE t = CreateThread(NULL, 0, evw_make, NULL, 0, NULL); if (t) { SetThreadPriority(t, THREAD_PRIORITY_BELOW_NORMAL); CloseHandle(t); } else InterlockedExchange(&g_evw.state, 3); } return; }
    if (!g_ev.light || !g_ev.src[EV_T_DEPTH] || !g_ev.src[EV_T_NORMAL] || !g_ev.src[EV_T_ALBEDO] || g_ev.zi < 0) return;
    if (g_ld_frames % 30u == 0) {
        static u64 when; const char* const f_ = getenv("LD_EVIL_LIVE_HLSL"); WIN32_FILE_ATTRIBUTE_DATA a; if (f_ && *f_ && GetFileAttributesExA(f_, GetFileExInfoStandard, &a)) { const u64 t = (u64)a.ftLastWriteTime.dwHighDateTime << 32 | a.ftLastWriteTime.dwLowDateTime;
            if (t != when) { when = t; FILE* f = fopen(f_, "rb"); char* s = f ? (char*)malloc(a.nFileSizeLow + 1u) : NULL; const size_t n = s ? fread(s, 1, a.nFileSizeLow, f) : 0; if (f) fclose(f); ID3D12PipelineState *c[EVW_CS] = {0}, *d[EVW_GS] = {0}; if (n && evw_pipelines(c, d, s, n)) { ld_replay_drain(); memcpy(g_evw.cs, c, sizeof c); memcpy(g_evw.gs, d, sizeof d); g_evw.anew = 1; fprintf(stderr, "[evil2] live: shaders from LD_EVIL_LIVE_HLSL\n"); } free(s); } }
    }
    evw_params* const p = &g_evw.p; memset(p, 0, sizeof *p); if (!evw_cameras(p)) { static int said; if (!said++) fprintf(stderr, "[evil2] live, frame %u: no camera for the title's frame\n", g_ld_frames); return; }
    { const int match = g_ev_replay || rsx_live_draw_in_match(); if (match != g_evw.match) { g_evw.match = match; g_evw.anew = 1; } }      /* a match begins or is over: what lay there and the map of the ground are gone */
    const u32 now = ld_tm_be_u32(EVW_TM_CLOCK); const float slow = ld_tm_be_float(EVW_TM_TIME_SCALE); double step = evw_double(EVW_TM_STEP) * (slow >= 0 && slow <= 4 ? slow : 1);
    if (now < g_evw.time || g_ld_frames - g_evw.seen > 40u || g_evw.views != p->more[0]) { g_evw.anew = 1; memset(g_evw.car, 0, sizeof g_evw.car); memset(g_evw.blast, 0, sizeof g_evw.blast); step = 0; }      /* another match */
    if (!(step >= 0 && step < 1)) step = 0;
    g_evw.views = p->more[0]; g_evw.time = now; g_evw.seen = g_ld_frames; if (vm_base[EVW_TM_PAUSED] | vm_base[EVW_TM_PAUSED + 2u]) step = 0; const float dt = step > .05 ? .05f : (float)step; g_evw.clock += dt; if (g_evw.clock > 3600) g_evw.clock -= 3600;
    p->time[0] = dt; p->time[1] = g_evw.clock; p->time[2] = (float)(g_evw.frame++ & 0xFFFFFu); p->time[3] = .014f; const float turn_ = g_evw.clock * .011f; p->wind[0] = 3.6f * cosf(turn_); p->wind[1] = 3.6f * sinf(turn_ * 1.3f + 1); evw_mix(p);
    evw_cars(p, dt); evw_storms(p); if (g_ev_replay) evw_pretend(p, dt); evw_events(p, dt);
    { static int said; if (!said++) fprintf(stderr, "[evil2] live, frame %u: first step, %u player(s), %.0f x %.0f, map %u\n", g_ld_frames, p->more[0], p->pic[0], p->pic[1], ld_tm_be_u32(EVW_TM_MAP)); }
    p->born[2] = EVW_HAS_CLASS | EVW_HAS_SHADE | (g_evw.anew ? EVW_ANEW : 0); g_evw.anew = 0;
    g_evw.at = (g_evw.at + 1u) % EVW_FRAMES; memcpy(g_evw.cb_map + g_evw.at * EVW_ROW, p, sizeof *p); evw_tables(g_evw.at);
    evw_job* const j = &g_evw_job; memset(j, 0, sizeof *j); j->born = p->born[0]; j->views = p->more[0]; j->back = g_evw.readable; j->cb = g_evw.cb->lpVtbl->GetGPUVirtualAddress(g_evw.cb) + g_evw.at * EVW_ROW; g_evw.heap->lpVtbl->GetGPUDescriptorHandleForHeapStart(g_evw.heap, &j->in); j->in.ptr += (UINT64)g_evw.at * EVW_SET * g_evw.step; j->out.ptr = j->in.ptr + (UINT64)EVW_TS * g_evw.step; j->dsv = dsv_handle(1u + (u32)g_ev.zi); j->depth = g_ev.src[EV_T_DEPTH]; for (u32 v = 0; v < j->views; v++) memcpy(j->view[v], p->v[v].view, 16);
    evw_do(0); g_evw.readable = 1; if (ev_live("live.show", 1) > 0) { g_evw.drawn = 1; evw_do(1); }
}
static void evw_run(int stage)
{
    if (stage == EV_OPAQUE) evw_step();
    else if (stage == EV_SCENE && g_evw.drawn) { g_evw.drawn = 0; evw_do(2); if (g_ups_on) ups_more(evw_motion); }      /* over smoke and fire: the light of the sparks, and the sparks */
}
/* Not under Wine: its sparks come out of the buffer with wrong numbers there (kind and whole life 0, too large) and one fire effect becomes a white ball over the driver, seen 2026-12-24. Everything
 * else of Evil HD is right there. LD_EVIL2_LITTER=1 brings this part back for whoever looks for the reason; what was measured is in our notes. */
static void evw_add(void) { const char* const e = getenv("LD_EVIL2_LIVE"); if (!(e && !strcmp(e, "0"))) ev_add("live", "LD_EVIL2_LITTER", evw_run); }      /* LD_EVIL2_LIVE is also the file of the live numbers */
#endif
