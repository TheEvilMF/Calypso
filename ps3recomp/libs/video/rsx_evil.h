// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_evil.h: the ground that Evil HD's own passes stand on (our notes).
 * Included by rsx_live_draw.c behind the finishing passes; the render thread only.
 *
 * The title draws a frame in this order, and at five places in it a part of Evil HD may do something (ev_part):
 *   EV_GBUF     colours, normals and gloss of everything solid are there, no light yet (A = ambient light and reflections)
 *   EV_SUN      the lamps are in A, the sun's shadow in D.a, the four near shadow maps still stand; the sun comes next
 *   EV_RESOLVE  sun, fog, sky and everything see-through that is lit are in P; next all of it becomes one picture
 *   EV_OPAQUE   the picture in linear light (ev_light), without smoke and fire, before the motion blur
 *   EV_SCENE    the same with smoke and fire, before upscaler, exposure, bloom and tone curve. The HUD comes much later.
 * Nothing here runs, and no call goes to the card, while Evil HD is off and no rain or snow falls (rsx_weather.h; ev_weather: those two run without Evil HD, too). LD_EVIL2=0: never; LD_EVIL2_<PART>=0: without that part.
 * LD_EVIL2_LIVE=<file>: numbers by name (name=value, one a line), read again every 15 frames, also in a paused world: ev_live("name", 1.0f). */
#ifndef RSX_EVIL_H
#define RSX_EVIL_H
#include "rsx_evil_hlsl.h"
#include "rsx_upscale_motion.h"

enum { EV_GBUF, EV_SUN, EV_RESOLVE, EV_OPAQUE, EV_SCENE, EV_STAGES };
typedef char ev_order[EV_OPAQUE == (int)EV_OPAQUE_ && EV_SCENE == (int)EV_SCENE_ ? 1 : -1];
enum { EV_T_LIGHT, EV_T_DEPTH, EV_T_NORMAL, EV_T_ALBEDO, EV_T_SPEC, EV_T_MOTION, EV_T_A, EV_T_P, EV_T_SHADOW, EV_T_NUMBER, EV_T_X0, EV_T_CUBE = 16, EV_T_N, EV_UAVS = 4, EV_TABLE = 1 + EV_T_N + EV_UAVS };
enum { EV_SLOTS = 1024, EV_CB = 5632, EV_LIGHTS = 384, EV_LAMPS = 64, EV_FIRES = 32, EV_BOXES = 8, EV_PARTS = 16, EV_POOL = 96 };

/* one draw of the title that brings light, with its program's constants (lamps: c[] as in RENDERER.md, "lists of lights") */
typedef struct { u64 prog; u32 n, into, view; float c[40][4]; } ev_lamp;      /* into: the target (0x0AB0000 a lamp, 0x1191400 the sun's shadow); view: whose picture */
typedef struct {                                        /* as cbuffer ev_frame */
    float clip[16], world_of[16], clip_last[16], view[16], eye[4], rect[4], size[4], nearfar[4], time[4], sun[4], suncol[4], fog[4], fogp[4][4], cas[4][4][4], casr[4][4]; u32 still[4]; float u[16][4], nlamp[4], lamps[EV_LAMPS * 3][4], nfire[4], fire[EV_FIRES][4], nbox[4], box[EV_BOXES * 4][4];
} ev_cb;
typedef char ev_cb_fits[sizeof(ev_cb) <= EV_CB ? 1 : -1];
typedef struct { ID3D12Resource* r; D3D12_RESOURCE_STATES state; u32 w, h, rtv; DXGI_FORMAT fmt; char name[24]; u32 again; } ev_tex;      /* a picture of our own */
/* A pass: entry of text (or of the file LD_EVIL_SHADERS\<name>.hlsl when there is one: read again as it changes). cs: a compute shader. blend: 0 written over, 1 added, 2 multiplied */
typedef struct { const char *name, *text; size_t len; const char* entry; int cs; DXGI_FORMAT fmt; int blend; ID3D12PipelineState* pso; int bad; FILETIME when; } ev_pass;
typedef struct { const char* name; void (*run)(int stage); int on; } ev_part;      /* run is called at every stage that comes */

static struct {
    int off, up, bad, phase, open;                       /* phase: how far the frame in hand is */
    u32 frame; ID3D12RootSignature* rs; ID3D12DescriptorHeap *heap, *rtv; UINT step, rtv_step; u32 at, rtv_at;
    ID3D12Resource* cb; u8* cb_map;
    ev_tex pool[EV_POOL]; u32 n_pool;
    ID3D12Resource* src[EV_T_N]; /* EV_T_CUBE: a cube picture, TextureCube at t16, only while the part that needs one runs, only in pixel shaders */ ID3D12Resource *light, *own; int light_new;      /* light: the picture at EV_OPAQUE and EV_SCENE; own: as the title had made it, before any part */
    u32 sa, sb, sc, sd, sp; int zi, zs;                  /* the title's targets: surfaces, depth, shadow map */
    ev_cb f[4]; u32 views, cur, from, to; int stage;     /* cur: the view in hand. In split screen the title makes one view after the other, from the depth to the resolve: EV_GBUF, EV_SUN and EV_RESOLVE come
                                                           once for each and ev_run then draws only that one (from .. to - 1); EV_OPAQUE and EV_SCENE come once, for all */ u32 argument; float last[4][16], next[4][16]; u32 last_frame, next_frame;
    ev_lamp lamp[EV_LIGHTS]; u32 n_lamp;                 /* of the frame in hand, from EV_SUN on complete */
    float nfire[4], fire[EV_FIRES][4];                   /* where fire is, for all views (rsx_evil_light.h, from EV_OPAQUE on; before that the last frame's) */
    float nbox[4], box[EV_BOXES * 4][4]; u32 box_frame;  /* the nearest cars as boxes in the world, for all views (rsx_evil_shadows.h, from EV_SUN on): what stands between a fire and the ground */
    ev_part part[EV_PARTS]; u32 n_part;
    char live[8192]; u32 live_frame;
    struct { u32 tag; char say[48]; } name[64]; u32 n_name;      /* of the passes, for the table of times */
} g_ev = { .frame = ~0u, .live_frame = ~0u };
static volatile float g_ld_rush[4];                     /* a player's view, 0..1: he drives with turbo (rsx_live_draw_rush) */
static int g_ld_front_end;                               /* the menus with their cars are there: no match (rsx_live_draw_front_end) */
int g_ev_replay;                                         /* the bench plays one frame over and over (tools/evil_bench) */
u32 rsx_upscale_frame_argument(void);

static int ev_env(const char* n, int d) { const char* e = getenv(n); return e && *e ? atoi(e) : d; }
/* Is Evil HD shown now? */
static int ev_on(void)
{
    static int allow = -1, nopack; if (allow < 0) { allow = ev_env("LD_EVIL2", 1); nopack = ev_env("LD_EVIL2_NOPACK", 0); }
    return allow && g_evil_hd_on && (g_ehd_nkeys || nopack) && g_ev.n_part && !g_ev.bad;
}
static float ev_live(const char* name, float d)
{
    static const char* file = (const char*)-1; if (file == (const char*)-1) file = getenv("LD_EVIL2_LIVE");
    if (!file) return d;
    if (g_ev.live_frame == ~0u || g_ld_frames - g_ev.live_frame >= 15u) { g_ev.live_frame = g_ld_frames; FILE* f = fopen(file, "rb"); size_t n = f ? fread(g_ev.live + 1, 1, sizeof g_ev.live - 2, f) : 0; if (f) fclose(f); g_ev.live[0] = '\n'; g_ev.live[n + 1] = 0; }
    const size_t l = strlen(name);
    for (const char* p = strstr(g_ev.live, name); p; p = strstr(p + 1, name)) if ((p[-1] == '\n' || p[-1] == ' ') && p[l] == '=') return (float)atof(p + l + 1);
    return d;
}
/* A part says that it is there: once, from ev_parts() in rsx_evil_parts.h. env: LD_EVIL2_<PART> */
static void ev_add(const char* name, const char* env, void (*run)(int stage)) { if (g_ev.n_part < EV_PARTS) { ev_part* p = &g_ev.part[g_ev.n_part++]; p->name = name; p->run = run; p->on = ev_env(env, 1); if (!p->on) g_ev.n_part--; } }

static int ev_make(void)
{
    if (g_ev.up) return 1;
    if (g_ev.bad) return 0;
    g_ev.bad = 1;
    D3D12_DESCRIPTOR_RANGE r[3] = {0};
    r[0].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_CBV; r[0].NumDescriptors = 1;
    r[1].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; r[1].NumDescriptors = EV_T_N; r[1].OffsetInDescriptorsFromTableStart = 1;
    r[2].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV; r[2].NumDescriptors = EV_UAVS; r[2].OffsetInDescriptorsFromTableStart = 1 + EV_T_N;
    D3D12_ROOT_PARAMETER p = {0}; p.ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p.DescriptorTable.NumDescriptorRanges = 3; p.DescriptorTable.pDescriptorRanges = r;
    D3D12_STATIC_SAMPLER_DESC s[4] = {0};
    for (u32 i = 0; i < 4u; i++) { s[i].Filter = i == 0 ? D3D12_FILTER_MIN_MAG_MIP_POINT : i == 3 ? D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT : D3D12_FILTER_MIN_MAG_MIP_LINEAR; s[i].AddressU = s[i].AddressV = s[i].AddressW = i == 2 ? D3D12_TEXTURE_ADDRESS_MODE_WRAP : D3D12_TEXTURE_ADDRESS_MODE_CLAMP; s[i].MaxLOD = D3D12_FLOAT32_MAX; s[i].ShaderRegister = i; s[i].ComparisonFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL; }
    D3D12_ROOT_SIGNATURE_DESC rd = {0}; rd.NumParameters = 1; rd.pParameters = &p; rd.NumStaticSamplers = 4; rd.pStaticSamplers = s;
    ID3DBlob *sig = NULL, *err = NULL;
    HRESULT hr = D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err);
    if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateRootSignature(g.dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&g_ev.rs);
    if (sig) sig->lpVtbl->Release(sig);
    if (err) err->lpVtbl->Release(err);
    D3D12_DESCRIPTOR_HEAP_DESC hd = {0}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; hd.NumDescriptors = EV_SLOTS * EV_TABLE; hd.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_ev.heap);
    hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = EV_SLOTS; hd.Flags = 0;
    if (SUCCEEDED(hr)) hr = g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_ev.rtv);
    if (SUCCEEDED(hr)) { g_ev.cb = ld_guest_buffer(D3D12_HEAP_TYPE_UPLOAD, (UINT64)EV_SLOTS * EV_CB); D3D12_RANGE none = {0, 0}; hr = g_ev.cb ? g_ev.cb->lpVtbl->Map(g_ev.cb, 0, &none, (void**)&g_ev.cb_map) : E_OUTOFMEMORY; }
    if (FAILED(hr)) { fprintf(stderr, "[evil2] no ground for its passes: 0x%08lX, Evil HD goes without them\n", (unsigned long)hr); return 0; }
    g_ev.step = g.dev->lpVtbl->GetDescriptorHandleIncrementSize(g.dev, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); g_ev.rtv_step = g.dev->lpVtbl->GetDescriptorHandleIncrementSize(g.dev, D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
    g_ev.bad = 0; g_ev.up = 1; return 1;
}

/* A picture of our own by name, made at its first use and again when its size changes (then it holds nothing). It can be drawn into, written by a compute shader and read. NULL: no room */
static ev_tex* ev_get(const char* name, u32 w, u32 h, DXGI_FORMAT fmt)
{
    ev_tex* t = NULL; for (u32 i = 0; i < g_ev.n_pool && !t; i++) if (!strcmp(g_ev.pool[i].name, name)) t = &g_ev.pool[i];
    if (!t) { if (g_ev.n_pool == EV_POOL) return NULL; t = &g_ev.pool[g_ev.n_pool++]; memset(t, 0, sizeof *t); snprintf(t->name, sizeof t->name, "%s", name); }
    if (t->r && t->w == w && t->h == h && t->fmt == fmt) return t;
    if (t->again && (s32)(GetTickCount() - t->again) < 0) return NULL;      /* there was no room a moment ago: asked again after a second, not at every call of every picture */
    if (t->r) { retire_texture(t->r); t->r = NULL; }
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC rd = {0};
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; rd.Width = w; rd.Height = h; rd.DepthOrArraySize = 1; rd.MipLevels = 1; rd.Format = fmt; rd.SampleDesc.Count = 1; rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET | D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    const HRESULT hr = g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COMMON, NULL, &IID_ID3D12Resource, (void**)&t->r);
    if (FAILED(hr)) { t->r = NULL; t->again = (GetTickCount() + 1000u) | 1u; static int said; if (!said++) fprintf(stderr, "[evil2] no room for %s (%ux%u): 0x%08lX\n", name, w, h, (unsigned long)hr); return NULL; }
    t->w = w; t->h = h; t->fmt = fmt; t->state = D3D12_RESOURCE_STATE_COMMON; t->again = 0; return t;
}
enum { EV_READ = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE };
static void ev_turn(ev_tex* t, D3D12_RESOURCE_STATES to) { if (t->state != to) { const D3D12_RESOURCE_BARRIER b = ld_turn(t->r, t->state, to); g.list->lpVtbl->ResourceBarrier(g.list, 1, &b); t->state = to; } }

/* How long the driver took for a pipeline, said when a player could have felt it: it stands in no other number of the log (12-30: one such call held a match for 57 s, and [hitch] said "pipelines 0"). at 0: the time now */
static double ev_long(const char* of, const char* entry, double at)
{
    LARGE_INTEGER f, t; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); const double now = 1000.0 * (double)t.QuadPart / (double)f.QuadPart;
    if (at > 0 && now - at > 20) fprintf(stderr, "[weather] pipeline %s %s took %.0f ms, %s\n", of, entry, now - at, g_wx.play ? "IN THE MATCH" : "while it loads"); return now;
}
/* The shader's code, ours or the one that lies in the folder of the live texts. 1: there is a pipeline */
static int ev_ready(ev_pass* s)
{
    static const char* dir = (const char*)-1; if (dir == (const char*)-1) dir = getenv("LD_EVIL_SHADERS");
    char fn[MAX_PATH]; char* own = NULL; WIN32_FILE_ATTRIBUTE_DATA a; int there = 0;
    if (dir && (!s->pso || g_ld_frames % 15u == 0u)) { if (strchr(s->name, '\\') || strchr(s->name, '/')) snprintf(fn, sizeof fn, "%s", s->name); else snprintf(fn, sizeof fn, "%s\\%s.hlsl", dir, s->name); there = GetFileAttributesExA(fn, GetFileExInfoStandard, &a); }
    const int newer = there && CompareFileTime(&a.ftLastWriteTime, &s->when);
    if (!newer) { if (s->pso) return 1; if (s->bad) return 0; }
    size_t n = s->len; const char* text = s->text;
    if (there) { FILE* f = fopen(fn, "rb"); if (f) { fseek(f, 0, SEEK_END); n = (size_t)ftell(f); rewind(f); own = malloc(n + 1); n = own ? fread(own, 1, n, f) : 0; fclose(f); if (own) { own[n] = 0; text = own; } } s->when = a.ftLastWriteTime; }
    s->bad = 1; if (!text) { free(own); return s->pso != NULL; } const double t0 = ev_long(0, 0, 0);
    const size_t hl = sizeof g_ev_head - 1; char* all = malloc(hl + n); ID3DBlob *b = NULL, *vs = NULL, *err = NULL; ID3D12PipelineState* o = NULL; HRESULT hr = E_OUTOFMEMORY;
    if (all) { memcpy(all, g_ev_head, hl); memcpy(all + hl, text, n); hr = ld_compile(all, hl + n, s->name, NULL, NULL, s->entry, s->cs ? "cs_5_0" : "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &b, &err); }
    if (SUCCEEDED(hr) && s->cs) {
        D3D12_COMPUTE_PIPELINE_STATE_DESC d = {0}; d.pRootSignature = g_ev.rs; d.CS.pShaderBytecode = b->lpVtbl->GetBufferPointer(b); d.CS.BytecodeLength = b->lpVtbl->GetBufferSize(b);
        hr = g.dev->lpVtbl->CreateComputePipelineState(g.dev, &d, &IID_ID3D12PipelineState, (void**)&o);
    } else if (SUCCEEDED(hr) && SUCCEEDED(hr = ld_compile(g_ev_head, hl, "evil2", NULL, NULL, "ev_vs", "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &vs, &err))) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {0}; d.pRootSignature = g_ev.rs;
        d.VS.pShaderBytecode = vs->lpVtbl->GetBufferPointer(vs); d.VS.BytecodeLength = vs->lpVtbl->GetBufferSize(vs); d.PS.pShaderBytecode = b->lpVtbl->GetBufferPointer(b); d.PS.BytecodeLength = b->lpVtbl->GetBufferSize(b);
        D3D12_RENDER_TARGET_BLEND_DESC* q = &d.BlendState.RenderTarget[0]; q->RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        if (s->blend) { q->BlendEnable = TRUE; q->SrcBlend = s->blend == 2 ? D3D12_BLEND_ZERO : D3D12_BLEND_ONE; q->DestBlend = s->blend == 2 ? D3D12_BLEND_SRC_COLOR : D3D12_BLEND_ONE; q->BlendOp = q->BlendOpAlpha = D3D12_BLEND_OP_ADD; q->SrcBlendAlpha = D3D12_BLEND_ZERO; q->DestBlendAlpha = D3D12_BLEND_ONE; }
        d.SampleMask = ~0u; d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.NumRenderTargets = 1; d.RTVFormats[0] = s->fmt; d.SampleDesc.Count = 1;
        hr = g.dev->lpVtbl->CreateGraphicsPipelineState(g.dev, &d, &IID_ID3D12PipelineState, (void**)&o);
    }
    (void)ev_long(s->name, s->entry, t0); if (FAILED(hr)) fprintf(stderr, "[evil2] %s %s: 0x%08lX %s\n", s->name, s->entry, (unsigned long)hr, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "");
    else { if (s->pso) { ld_flush(LD_FLUSH_READBACK); s->pso->lpVtbl->Release(s->pso); fprintf(stderr, "[evil2] %s %s: new text taken\n", s->name, s->entry); } s->pso = o; s->bad = 0; }
    if (b) b->lpVtbl->Release(b); if (vs) vs->lpVtbl->Release(vs); if (err) err->lpVtbl->Release(err); free(all); free(own);
    return s->pso != NULL;
}

static void ev_srv(D3D12_CPU_DESCRIPTOR_HANDLE d, ID3D12Resource* r, u32 i)
{
    if (i == EV_T_CUBE) { D3D12_SHADER_RESOURCE_VIEW_DESC cd = {0}; cd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; if (r) { D3D12_RESOURCE_DESC rd; r->lpVtbl->GetDesc(r, &rd); cd.Format = rd.Format; } cd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE; cd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; cd.TextureCube.MipLevels = (UINT)-1; g.dev->lpVtbl->CreateShaderResourceView(g.dev, r, &cd, d); return; }
    D3D12_SHADER_RESOURCE_VIEW_DESC sd = {0}; sd.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; sd.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; sd.Texture2D.MipLevels = 1;
    if (r) { D3D12_RESOURCE_DESC rd; r->lpVtbl->GetDesc(r, &rd); if (rd.Flags & D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL) { sd.Format = i == EV_T_NUMBER ? DXGI_FORMAT_X32_TYPELESS_G8X24_UINT : DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; sd.Texture2D.PlaneSlice = i == EV_T_NUMBER; } else { g.dev->lpVtbl->CreateShaderResourceView(g.dev, r, NULL, d); return; } }
    else sd.Format = i == EV_T_NUMBER ? DXGI_FORMAT_R8G8_UINT : DXGI_FORMAT_R8G8B8A8_UNORM;
    g.dev->lpVtbl->CreateShaderResourceView(g.dev, r, &sd, d);
}
/* One pass over all views. out: a pixel shader's target (its state is looked after when it is one of ours), or a compute shader's up to four; x: up to six pictures of ours for ev_x0..; u: up to 16 x 4 numbers for ev_u.
 * A compute shader is called with groups of 8x8 (gx, gy = 0: one for every 8x8 pixels of the view in out[0]; SV_DispatchThreadID then counts from the view's corner: + ev_rect.xy scaled to the target). 1: done */
static int ev_run(ev_pass* s, ev_tex* const* out, u32 n_out, ev_tex* const* x, u32 n_x, const float* u, u32 n_u)
{
    if (!out || !out[0] || !ev_make() || !ev_ready(s)) return 0;
    for (u32 i = 0; i < n_x; i++) if (x[i]) ev_turn(x[i], EV_READ);
    for (u32 i = 0; i < n_out; i++) ev_turn(out[i], s->cs ? D3D12_RESOURCE_STATE_UNORDERED_ACCESS : D3D12_RESOURCE_STATE_RENDER_TARGET);
    if (g_gp.on > 0) {
        const u32 tag = 0xE0000100u + (u32)(fnv1a(s->entry, (u32)strlen(s->entry), fnv1a(s->name, (u32)strlen(s->name), LD_HASH_SEED)) & 0xFFFFu); u32 k = 0; while (k < g_ev.n_name && g_ev.name[k].tag != tag) k++;
        if (k == g_ev.n_name && k < 64u) { const char *q = strrchr(s->name, '\\'), *q2 = strrchr(s->name, '/'); if (q2 > q) q = q2; g_ev.name[k].tag = tag; snprintf(g_ev.name[k].say, sizeof g_ev.name[k].say, "%s %s", q ? q + 1 : s->name, s->entry); g_ev.n_name++; }
        ld_gp_mark(tag);
    }
    g_ld_bind_epoch++;
    g.list->lpVtbl->SetDescriptorHeaps(g.list, 1, &g_ev.heap); g.list->lpVtbl->SetPipelineState(g.list, s->pso);
    if (s->cs) g.list->lpVtbl->SetComputeRootSignature(g.list, g_ev.rs);
    else {
        g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_ev.rs); g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        D3D12_CPU_DESCRIPTOR_HANDLE h; g_ev.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_ev.rtv, &h); h.ptr += (SIZE_T)(g_ev.rtv_at++ % EV_SLOTS) * g_ev.rtv_step; g.dev->lpVtbl->CreateRenderTargetView(g.dev, out[0]->r, NULL, h);
        g.list->lpVtbl->OMSetRenderTargets(g.list, 1, &h, FALSE, NULL);
    }
    for (u32 v = g_ev.from; v < g_ev.to; v++) {
        const u32 at = g_ev.at++ % EV_SLOTS; ev_cb* c = (ev_cb*)(g_ev.cb_map + (size_t)at * EV_CB); g_ev.f[v].suncol[3] = 0;
        memcpy(c, &g_ev.f[v], offsetof(ev_cb, u)); memset(c->u, 0, sizeof c->u); memcpy(c->nlamp, g_ev.f[v].nlamp, 16u + (size_t)g_ev.f[v].nlamp[0] * 48u); memcpy(c->nfire, g_ev.nfire, 16u + (size_t)g_ev.nfire[0] * 16u); if (g_ev.box_frame == g_ld_frames) memcpy(c->nbox, g_ev.nbox, 16u + (size_t)g_ev.nbox[0] * 64u); else c->nbox[0] = 0; if (u && n_u) memcpy(c->u, u, (n_u > 64u ? 64u : n_u) * 4u);
        D3D12_CPU_DESCRIPTOR_HANDLE h; D3D12_GPU_DESCRIPTOR_HANDLE gh; g_ev.heap->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_ev.heap, &h); g_ev.heap->lpVtbl->GetGPUDescriptorHandleForHeapStart(g_ev.heap, &gh);
        h.ptr += (SIZE_T)at * EV_TABLE * g_ev.step; gh.ptr += (UINT64)at * EV_TABLE * g_ev.step;
        D3D12_CONSTANT_BUFFER_VIEW_DESC cd = { g_ev.cb->lpVtbl->GetGPUVirtualAddress(g_ev.cb) + (UINT64)at * EV_CB, EV_CB }; g.dev->lpVtbl->CreateConstantBufferView(g.dev, &cd, h);
        for (u32 i = 0; i < EV_T_N; i++) { h.ptr += g_ev.step; ID3D12Resource* r = i < EV_T_X0 || i == EV_T_CUBE ? g_ev.src[i] : i - EV_T_X0 < n_x && x[i - EV_T_X0] ? x[i - EV_T_X0]->r : NULL; for (u32 k = 0; r && k < n_out; k++) if (out[k]->r == r) r = NULL; ev_srv(h, r, i); }
        for (u32 i = 0; i < EV_UAVS; i++) { h.ptr += g_ev.step; D3D12_UNORDERED_ACCESS_VIEW_DESC ud = {0}; ud.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2D; ud.Format = s->cs && i < n_out ? out[i]->fmt : DXGI_FORMAT_R8G8B8A8_UNORM; g.dev->lpVtbl->CreateUnorderedAccessView(g.dev, s->cs && i < n_out ? out[i]->r : NULL, NULL, &ud, h); }
        const float kx = (float)out[0]->w / c->size[0], ky = (float)out[0]->h / c->size[1]; const float *q = c->rect;
        const D3D12_RECT sc = { (LONG)(q[0] * kx + .5f), (LONG)(q[1] * ky + .5f), (LONG)((q[0] + q[2]) * kx + .5f), (LONG)((q[1] + q[3]) * ky + .5f) };
        if (s->cs) { g.list->lpVtbl->SetComputeRootDescriptorTable(g.list, 0, gh); g.list->lpVtbl->Dispatch(g.list, (UINT)(sc.right - sc.left + 7) / 8u, (UINT)(sc.bottom - sc.top + 7) / 8u, 1); }
        else {
            const D3D12_VIEWPORT vp = { 0, 0, (float)out[0]->w, (float)out[0]->h, 0, 1 };
            g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 0, gh); g.list->lpVtbl->RSSetViewports(g.list, 1, &vp); g.list->lpVtbl->RSSetScissorRects(g.list, 1, &sc); g.list->lpVtbl->DrawInstanced(g.list, 3, 1, 0, 0);
        }
    }
    return 1;
}
/* At EV_OPAQUE and EV_SCENE: a full-size picture made by the part is the scene's light from now on. */
static void ev_take_light(ev_tex* t) { ev_turn(t, EV_READ); g_ev.light = g_ev.src[EV_T_LIGHT] = t->r; g_ev.light_new = 1; }
/* A picture to make the next light in: of the scene's size, never the one that is being read. */
static ev_tex* ev_next_light(void)
{
    ev_tex* a = ev_get("light 0", (u32)g_ev.f[0].size[0], (u32)g_ev.f[0].size[1], DXGI_FORMAT_R16G16B16A16_FLOAT); if (a && a->r != g_ev.light) return a;
    return ev_get("light 1", (u32)g_ev.f[0].size[0], (u32)g_ev.f[0].size[1], DXGI_FORMAT_R16G16B16A16_FLOAT);
}

/* ---- what the frame is made of ---- */
static float ev_be(u32 ea) { return ld_tm_be_float(ea); }
static void ev_inverse(float* o, const float* m) { double a[4][4], b[4][4]; for (int i = 0; i < 16; i++) a[i >> 2][i & 3] = m[i]; if (upm_inverse(b, (const double(*)[4])a)) for (int i = 0; i < 16; i++) o[i] = (float)b[i >> 2][i & 3]; }
/* The title's view table of the frame in hand (four in turn). before: the copy-back has not come yet, so the number that came last is the last frame's. */
static u32 ev_table(int before)
{
    const u32 want = rsx_upscale_frame_argument() + (before && !g_ev_replay ? 2u : 1u); u32 best = 0, nb = 0;
    for (u32 k = 0; k < 4u; k++) { const u32 t = 0x0194DA90u + k * 0x2D70u, n = ld_tm_be_u32(t); if (n == want) return t; if (n && n < want && n > nb) { nb = n; best = t; } }
    return best;
}
static void ev_camera(int before)
{
    const u32 t = ev_table(before); u32 nv = t ? ld_tm_be_u32(t + 4u) : 0u; const surface_t* a = &g.surfaces[g_ev.sa]; const float k = LD_KV(LD_SQ(a)), ka = LD_KA(LD_SQ(a));      /* ka: across, more in a wide picture */
    if (nv < 1u || nv > 4u) nv = 0;
    for (u32 v = 0; v < (nv ? nv : 1u); v++) {
        ev_cb* f = &g_ev.f[v]; const u32 c = t + 0x20u + v * 0x340u, r = t + 0xD20u + v * 0x10u;
        if (nv) for (u32 q = 0; q < 4u; q++) f->rect[q] = (float)(ld_tm_be_u32(r + q * 4u) & 0x7FFFFFu) * (q & 1u ? k : ka); else { f->rect[0] = f->rect[1] = 0; f->rect[2] = 1280.0f * ka; f->rect[3] = 704.0f * k; }
        f->size[0] = (float)LD_PXA(1280u, LD_SQ(a)); f->size[1] = (float)LD_PX(704u, LD_SQ(a)); f->size[2] = 1.0f / f->size[0]; f->size[3] = 1.0f / f->size[1];
        f->nearfar[0] = nv ? ev_be(c + 0x330u) : 1.0f; f->nearfar[1] = nv ? ev_be(c + 0x334u) : 25000.0f; f->nearfar[2] = (float)v; f->nearfar[3] = nv ? 1.0f : 0.0f;
        f->time[0] = (float)(g_ld_frames & 4095u); f->time[1] = (float)((double)GetTickCount64() * 1e-3 - floor((double)GetTickCount64() * 1e-3 / 4096.0) * 4096.0); f->time[2] = k; f->nlamp[1] = (float)LD_SA(LD_SQ(a)) / 160.0f; f->nlamp[2] = 1.0f / f->nlamp[1]; f->time[3] = ev_be(g_tmpa.blk + 0x1D0u + v * 0x20u); f->eye[3] = (float)(nv ? nv : 1u);
        if (!nv) continue;
        for (u32 q = 0; q < 16u; q++) { f->view[q] = ev_be(c + 0x80u + q * 4u); f->clip_last[q] = ev_be(c + 0x100u + q * 4u); f->clip[q] = ev_be(c + 0x140u + q * 4u); }
        if (g_ev.last_frame + 1u == g_ld_frames) memcpy(f->clip_last, g_ev.last[v], 64);      /* the last picture's own camera; the table's belongs to the camera object, which may have changed */
        ev_inverse(f->world_of, f->clip); for (u32 q = 0; q < 3u; q++) f->eye[q] = ev_be(c + 0xC0u + 48u + q * 4u);
    }
    g_ev.views = nv ? nv : 1u;
}
static int ev_targets(void)
{
    u32 a = LD_INVALID_SURFACE, b = a, c = a, d = a, p = a; g_ev.zi = g_ev.zs = -1;
    for (u32 i = 0; i < g.n_surfaces; i++) {
        const surface_t* s = &g.surfaces[i]; if (!s->tex || s->location != 0u || s->w != 1280u) continue;
        if (s->offset == 0x0AB0000u) a = i; else if (s->offset == 0x1190000u) b = i; else if (s->offset == 0x0AB1400u) c = i; else if (s->offset == 0x1191400u) d = i;
        else if (s->offset == 0x1BE0000u && s->fmt == DXGI_FORMAT_R16G16B16A16_FLOAT) p = i;
    }
    for (u32 i = 0; i < g.n_zdepths; i++) { const zdepth_t* z = &g.zdepths[i]; if (!z->tex || z->location) continue; if (z->offset == 0x1870000u && z->w >= 1280u) g_ev.zi = (int)i; if (z->offset == 0x22D0000u) g_ev.zs = (int)i; }
    g_ev.sa = a; g_ev.sb = b; g_ev.sc = c; g_ev.sd = d; g_ev.sp = p;
    return a != LD_INVALID_SURFACE && b != a && c != LD_INVALID_SURFACE && d != LD_INVALID_SURFACE && g_ev.zi >= 0 && b != LD_INVALID_SURFACE;
}
/* a copy of one of the title's targets, for the parts that need it after the title has drawn over it */
static void ev_keep(const char* name, u32 si, int at)
{
    const surface_t* s = &g.surfaces[si]; ev_tex* t = ev_get(name, LD_PXA(s->w, LD_SQ(s)), LD_PX(s->h, LD_SQ(s)), s->fmt); if (!t) return;
    (void)rtv_handle(LD_SWAP_BUFFERS + si); ev_turn(t, D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_RESOURCE_BARRIER b = ld_turn(s->tex, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE); g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    const float* q = g_ev.f[g_ev.cur].rect; D3D12_BOX x = { (UINT)q[0], (UINT)q[1], 0, (UINT)(q[0] + q[2]), (UINT)(q[1] + q[3]), 1 }; if (x.right > t->w) x.right = t->w; if (x.bottom > t->h) x.bottom = t->h;
    D3D12_TEXTURE_COPY_LOCATION from = {0}, to = {0}; from.pResource = s->tex; to.pResource = t->r; from.Type = to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    g.list->lpVtbl->CopyTextureRegion(g.list, &to, x.left, x.top, 0, &from, &x);      /* this view only: the others' are drawn over already */
    b = ld_turn(s->tex, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET); g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    ev_turn(t, EV_READ); g_ev.src[at] = t->r;
}
/* From a part at EV_GBUF, EV_SUN or EV_RESOLVE: `t`, made by ev_run in the scene's size and the target's format, becomes the title's own target for the view in hand, and everything the title
 * draws from here on reads it. at: EV_T_NORMAL (D: normal, a = the sun's shadow), EV_T_ALBEDO (B), EV_T_SPEC (C), EV_T_A, EV_T_P. A target that comes out half done is worse than none: write all four channels. */
static int ev_put(ev_tex* t, int at)
{
    const u32 si = at == EV_T_NORMAL ? g_ev.sd : at == EV_T_ALBEDO ? g_ev.sb : at == EV_T_SPEC ? g_ev.sc : at == EV_T_A ? g_ev.sa : at == EV_T_P ? g_ev.sp : LD_INVALID_SURFACE; if (!t || si == LD_INVALID_SURFACE || g_ev.stage >= EV_OPAQUE) return 0;
    const surface_t* s = &g.surfaces[si]; const float* q = g_ev.f[g_ev.cur].rect; if (t->fmt != s->fmt || t->w != LD_PXA(s->w, LD_SQ(s)) || t->h != LD_PX(s->h, LD_SQ(s))) { static int said; if (!said++) fprintf(stderr, "[evil2] ev_put %s: not the target's size or format\n", t->name); return 0; }
    const D3D12_RESOURCE_STATES now = g_ev.stage != EV_GBUF && (at == EV_T_ALBEDO || at == EV_T_SPEC) ? D3D12_RESOURCE_STATE_RENDER_TARGET : EV_READ; if (now != EV_READ) (void)rtv_handle(LD_SWAP_BUFFERS + si);
    ev_turn(t, D3D12_RESOURCE_STATE_COPY_SOURCE); D3D12_RESOURCE_BARRIER b = ld_turn(s->tex, now, D3D12_RESOURCE_STATE_COPY_DEST); g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    D3D12_BOX x = { (UINT)q[0], (UINT)q[1], 0, (UINT)(q[0] + q[2]), (UINT)(q[1] + q[3]), 1 }; if (x.right > t->w) x.right = t->w; if (x.bottom > t->h) x.bottom = t->h;
    D3D12_TEXTURE_COPY_LOCATION from = {0}, to = {0}; from.pResource = t->r; to.pResource = s->tex; from.Type = to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; g.list->lpVtbl->CopyTextureRegion(g.list, &to, x.left, x.top, 0, &from, &x);
    b = ld_turn(s->tex, D3D12_RESOURCE_STATE_COPY_DEST, now); g.list->lpVtbl->ResourceBarrier(g.list, 1, &b); ev_turn(t, EV_READ); return 1;
}
static void ev_stage(int stage, ID3D12Resource* light);
static int ev_weather(void); static void snowlies_stage(int stage); static void rain_stage(int stage, int first); static void snowfall_stage(int stage); static void fogbank_stage(int stage); static void hoursky_stage(int stage); static void smoke_stage(int stage);      /* rsx_evil_parts.h: rain and snow, also without Evil HD */
/* The lamps' draws as a list for the shaders (ev_lamp): place in the world and range, colour, way and cone. Where a program keeps them: [place and 1/range, colour, way, cosines] */
static const struct { u64 prog; int at, colour, way, cone; } g_ev_lamps[] = {
    { 0x04EDE61B024E3095ull, 3, 9, -1, -1 },  { 0x7663A4F3EF7C6951ull, 2, 12, 6, 4 },   { 0xF90914C3C2695D6Dull, 4, 17, 9, 12 },     /* round; cone; cone with a picture */
    { 0x9EFE8F90566D2CF7ull, 4, 21, 13, 8 },  { 0xBBE837C10AA42C06ull, 6, 24, 15, 14 } };                                          /* cones with a shadow */
static void ev_lamps(u32 v)
{
    ev_cb* f = &g_ev.f[v]; float worth[EV_LAMPS]; u32 n = 0; f->nlamp[0] = 0;
    for (u32 i = 0; i < g_ev.n_lamp; i++) {
        const ev_lamp* l = &g_ev.lamp[i]; if (l->view != v || l->into != 0x0AB0000u) continue;
        u32 k = 0; while (k < sizeof g_ev_lamps / sizeof *g_ev_lamps && g_ev_lamps[k].prog != l->prog) k++; if (k == sizeof g_ev_lamps / sizeof *g_ev_lamps) continue;
        const float *p = l->c[g_ev_lamps[k].at], *c = l->c[g_ev_lamps[k].colour]; if (l->n <= (u32)g_ev_lamps[k].colour || p[3] <= 0.0f) continue;
        const float r = 1.0f / p[3], d = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]), m = c[0] > c[1] ? c[0] > c[2] ? c[0] : c[2] : c[1] > c[2] ? c[1] : c[2], w = m * r / (d + 1.0f);
        u32 at = n; if (n < EV_LAMPS) n++; else { at = 0; for (u32 q = 1; q < EV_LAMPS; q++) if (worth[q] < worth[at]) at = q; if (worth[at] >= w) continue; }      /* too many: the weakest goes */
        float (*o)[4] = &f->lamps[at * 3u]; worth[at] = w; for (u32 q = 0; q < 3u; q++) { o[0][q] = f->eye[q] + p[q]; o[1][q] = c[q]; o[2][q] = g_ev_lamps[k].way >= 0 ? l->c[g_ev_lamps[k].way][q] : 0.0f; }
        o[0][3] = r; o[1][3] = g_ev_lamps[k].cone >= 0 ? l->c[g_ev_lamps[k].cone][0] : -2.0f; o[2][3] = g_ev_lamps[k].cone >= 0 ? l->c[g_ev_lamps[k].cone][1] : -1.0f;
    }
    f->nlamp[0] = (float)n;
}
#include "rsx_evil_dump.h"

/* A draw of the title is about to be recorded into surface `target` (nothing of it is bound yet): how far is the frame? */
static void ev_draw(u32 target, u32 n_tri)
{
    if (ed_on()) ed_draw(target, n_tri);
    if (g_ev.frame != g_ld_frames) { g_ev.frame = g_ld_frames; g_ev.phase = 0; g_ev.cur = 0; memcpy(g_ev.last, g_ev.next, sizeof g_ev.last); g_ev.last_frame = g_ev.next_frame; g_ev.n_lamp = 0; for (int v = 0; v < 4; v++) { memset(g_ev.f[v].cas, 0, sizeof g_ev.f[v].cas); g_ev.f[v].sun[3] = 0; } }
    const surface_t* s = &g.surfaces[target]; rsx_dsp_surface sf; rsx_dsp_get_surface(&g.rsx, &sf); const u32 at = s->offset; const int four = ld_rt_count(sf.color_target) >= 4u;
    if (g_ev.phase >= 5 && four && at == 0x0AB0000u && !s->location && g_ev.cur + 1u < g_ev.views) { g_ev.cur++; g_ev.phase = 1; }      /* the next player's view begins */
    if (s->location || s->w != 1280u || g_ev.phase >= 5) return;
    if (g_ev.phase == 0) { if (four && at == 0x0AB0000u) g_ev.phase = 1; return; }
    const int shaded = !four && (at == 0x0AB0000u || at == 0x1191400u || at == 0x1BE0000u);
    if (!shaded && !(g_ev.phase >= 3)) return;
    if (g_ev.phase == 1 && (at == 0x0AB0000u || at == 0x1191400u)) { g_ev.phase = 2; ev_stage(EV_GBUF, NULL); }
    if (g_ev.phase <= 2 && at != 0x1BE0000u && g_ev.n_lamp < EV_LIGHTS) {      /* a lamp, or the sun's shadow: what its program is told */
        ev_lamp* l = &g_ev.lamp[g_ev.n_lamp++]; const u8* fu = guest_ptr(g_ld_current_pso.fp_location, g_ld_current_pso.fp_offset, g_ld_current_pso.fp_size);
        l->prog = fu ? rsx_fp_structural_hash(fu, g_ld_current_pso.fp_size, LD_HASH_SEED) : 0; l->into = at; l->view = g_ev.cur; l->n = g.fp_constants.count < 40u ? g.fp_constants.count : 40u; memcpy(l->c, g.fp_constants.values, l->n * 16u);
        if (at == 0x1191400u && l->n >= 19u) { rsx_dsp_viewport vp; rsx_dsp_get_viewport(&g.rsx, &vp);
            if (l->c[17][0] < 1500.0f) /* not the far one: its map is gone by now */ { const u32 v = g_ev.cur; u32 q = 0; while (q < 4u && g_ev.f[v].cas[q][3][3] != 0.0f) q++; if (q < 4u) {
                memcpy(g_ev.f[v].cas[q][0], l->c[6], 12); memcpy(g_ev.f[v].cas[q][1], l->c[5], 12); memcpy(g_ev.f[v].cas[q][2], l->c[8], 12); memcpy(g_ev.f[v].cas[q][3], l->c[10], 12); g_ev.f[v].cas[q][3][3] = 1.0f; memcpy(g_ev.f[v].casr[q], l->c[17], 16); } } }
    }
    if (g_ev.phase <= 2 && at == 0x1BE0000u) {
        g_ev.phase = 3; const u32 n = g.fp_constants.count; float (*c)[4] = (float(*)[4])g.fp_constants.values;
        for (u32 v = 0; v < 4u && n >= 21u; v++) { ev_cb* f = &g_ev.f[v]; memcpy(f->sun, c[5], 12); f->sun[3] = 1.0f; memcpy(f->suncol, c[20], 12); memcpy(f->fog, c[11], 12); memcpy(f->fogp[0], c[3], 16); memcpy(f->fogp[1], c[17], 16); memcpy(f->fogp[2], c[18], 16); memcpy(f->fogp[3], c[19], 16); }
        ev_stage(EV_SUN, NULL); return;
    }
    if (g_ev.phase == 3 && (at == 0x0AB0000u || at == 0x1190000u)) { g_ev.phase = 5; ev_stage(EV_RESOLVE, NULL); }
}
static int ev_test_old(void); static void ev_test_say(int n);      /* rsx_evil_parts.h: for tests */
/* The parts' turn. light: the scene's picture, at the last two stages (there A, P and the depth can be read already) */
static void ev_stage(int stage, ID3D12Resource* light)
{
    const int on = ev_on(), dump = ed_on(), wx = ev_weather(); if (!on && !dump && !wx) return;
    if (!ev_make() || !ev_targets()) return;
    if (g_ld_acc_draw == 0 && g_acc.slot != LD_INVALID_SURFACE && !g_acc.busy) ld_acc_resolve();
    ev_camera(stage < EV_OPAQUE); g_ev.stage = stage;
    if (stage == EV_GBUF) { u32 st[4]; const int n = ups_world(st); if (ev_test_old()) memset(st, 0, sizeof st); for (int v = 0; v < 4; v++) memcpy(g_ev.f[v].still, st, 16); ev_test_say(n); }      /* which of our numbers are the world's, for all that ask ev_thing */
    g_ev.from = stage < EV_OPAQUE ? g_ev.cur : 0; g_ev.to = stage < EV_OPAQUE ? g_ev.cur + 1u : g_ev.views; for (u32 v = g_ev.from; v < g_ev.to; v++) ev_lamps(v);
    if (g_gp.on > 0) ld_gp_mark(0xE00000F0u + (u32)stage);
    if (stage == EV_SUN) { ev_keep("albedo", g_ev.sb, EV_T_ALBEDO); ev_keep("spec", g_ev.sc, EV_T_SPEC); }      /* the resolve and the half-size depth draw over them */
    const int post = stage >= EV_OPAQUE; D3D12_RESOURCE_BARRIER b[8]; u32 nb = 0; const u32 list[5] = { g_ev.sa, g_ev.sd, g_ev.sp, g_ev.sb, g_ev.sc }; const int to[5] = { EV_T_A, EV_T_NORMAL, EV_T_P, EV_T_ALBEDO, EV_T_SPEC };
    const D3D12_RESOURCE_STATES pix = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    for (u32 i = 0; i < (stage == EV_GBUF ? 5u : 3u); i++) {
        if (list[i] == LD_INVALID_SURFACE) { g_ev.src[to[i]] = NULL; continue; }
        ID3D12Resource* r = g.surfaces[list[i]].tex; g_ev.src[to[i]] = r; if (!(post && i != 1u)) (void)rtv_handle(LD_SWAP_BUFFERS + list[i]);
        b[nb++] = ld_turn(r, post && i != 1u ? pix : D3D12_RESOURCE_STATE_RENDER_TARGET, EV_READ);
    }
    zdepth_t* z = &g.zdepths[g_ev.zi]; b[nb++] = ld_turn(z->tex, post ? pix : D3D12_RESOURCE_STATE_DEPTH_WRITE, EV_READ);
    g_ev.src[EV_T_DEPTH] = g_ev.src[EV_T_NUMBER] = z->tex; g_ev.src[EV_T_MOTION] = NULL; if (post) g_ev.src[EV_T_MOTION] = tmfx.t[TF_VEL];
    g_ev.src[EV_T_SHADOW] = NULL; if (g_ev.zs >= 0 && g.zdepths[g_ev.zs].snapshot_valid && g.zdepths[g_ev.zs].snapshot_state == pix) { b[nb] = ld_turn(g.zdepths[g_ev.zs].snapshot, pix, EV_READ); nb++; g_ev.src[EV_T_SHADOW] = g.zdepths[g_ev.zs].snapshot; }
    g.list->lpVtbl->ResourceBarrier(g.list, nb, b);
    if (light) { const D3D12_RESOURCE_BARRIER l = ld_turn(light, pix, EV_READ); g.list->lpVtbl->ResourceBarrier(g.list, 1, &l); }
    if (post) { const D3D12_RESOURCE_BARRIER l = ld_turn(tmfx.t[TF_VEL], pix, EV_READ); g.list->lpVtbl->ResourceBarrier(g.list, 1, &l); }
    g_ev.light = g_ev.own = g_ev.src[EV_T_LIGHT] = light; g_ev.light_new = 0;
    if (stage == EV_SCENE) { for (u32 v = 0; v < 4u; v++) memcpy(g_ev.next[v], g_ev.f[v].clip, 64); g_ev.next_frame = g_ld_frames; }
    if (wx) { snowlies_stage(stage); if (wx_wet() || stage == EV_RESOLVE) rain_stage(stage, 1); }      /* snow falls out of the same clouds */      /* what the ground is like comes before what lights and mirrors it */
    if (on) for (u32 i = 0; i < g_ev.n_part; i++) g_ev.part[i].run(stage);
    if (wx) { if (wx_wet()) rain_stage(stage, 0); snowfall_stage(stage); fogbank_stage(stage); hoursky_stage(stage); smoke_stage(stage); }
    if (dump && (stage >= EV_OPAQUE || g_ev.cur + 1u == g_ev.views)) ed_stage(stage);
    for (u32 i = 0; i < nb; i++) { const D3D12_RESOURCE_STATES t = b[i].Transition.StateBefore; b[i].Transition.StateBefore = b[i].Transition.StateAfter; b[i].Transition.StateAfter = t; }
    g.list->lpVtbl->ResourceBarrier(g.list, nb, b);
    if (light) { const D3D12_RESOURCE_BARRIER l = ld_turn(light, EV_READ, pix); g.list->lpVtbl->ResourceBarrier(g.list, 1, &l); }
    if (post) { const D3D12_RESOURCE_BARRIER l = ld_turn(tmfx.t[TF_VEL], EV_READ, pix); g.list->lpVtbl->ResourceBarrier(g.list, 1, &l); }
    if (g_gp.on > 0) ld_gp_mark(0xE00000F8u);
    g_ld_bind_epoch++;
}
/* The finishing passes' scene picture `t` (one of FULL0, FULL1) at EV_OPAQUE or EV_SCENE: what the parts made of it is copied back into it, so that the chain goes on as ever. */
static void ev_post(int stage, ID3D12Resource* t)
{
    if (!ev_on() && !ed_on() && !ev_weather()) return;
    ev_stage(stage, t); if (!g_ev.light_new) return;
    ev_tex* n = NULL; for (u32 i = 0; i < g_ev.n_pool; i++) if (g_ev.pool[i].r == g_ev.light) n = &g_ev.pool[i];
    D3D12_RESOURCE_DESC a, b; if (n) { t->lpVtbl->GetDesc(t, &a); n->r->lpVtbl->GetDesc(n->r, &b); }
    if (!n || a.Width != b.Width || a.Height != b.Height || a.Format != b.Format) { static int said; if (!said++) fprintf(stderr, "[evil2] a light of another size than the scene: not taken\n"); return; }
    ev_turn(n, D3D12_RESOURCE_STATE_COPY_SOURCE); tmfx_state(t, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    g.list->lpVtbl->CopyResource(g.list, t, n->r); tmfx_state(t, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); ev_turn(n, EV_READ);
}
#include "rsx_evil_parts.h"
#endif
