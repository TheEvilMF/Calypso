// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_upscale.c: see rsx_upscale.h. Everything here runs on the render thread, but rsx_upscale_set, rsx_upscale_state and the making of the
 * pipelines. */
#ifndef _WIN32
#include "rsx_upscale.h"
void rsx_upscale_frame_number(uint32_t argument) { (void)argument; }
uint32_t rsx_upscale_frame_argument(void) { return 0; }
uint32_t rsx_upscale_frame(void) { return 0; }
#else
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rsx_upscale.h"
#include "rsx_upscale_motion.h"
#include "rsx_upscale_lib.h"
#include "rsx_upscale_shaders.h"

/* The title (EBOOT 1.06): its depth buffer of the scene, its shadow map's, the two parts of its step in seconds. */
#define TM_SCENE_Z 0x1870000u
#define TM_SHADOW_Z 0x22D0000u
#define TM_STEP_A 0x17DFD88u
#define TM_STEP_B 0x17DFD94u

enum { PH_BEFORE, PH_SCENE, PH_AFTER };                      /* of a frame: before the first draw with a depth test, the scene, effects and HUD */
enum { ST_OFF, ST_MAKING, ST_MADE, ST_RUN, ST_FAILED };
enum { P_NUMBER, P_MOTION, P_DEPTH, P_ADD, P_PLACE, P_TEST, P_VIEW, P_CLEAN, P_N };
enum { T_NUM, T_MOT, T_COVER, T_OUT, T_PIC0, T_PIC1, T_Z0, T_Z1, T_SUM, T_ERR, T_LIB, T_EXPO, T_CLEAN, T_N };
enum { IN_N = 8, RING = 1152, FRAMES = 8, CB_ONE = 8704, TOP_FRAMES = 60, PLACES = 32, TALLY = UPM_NUMBERS * PLACES * 64 };
enum { V_NONE, V_MOTION, V_NUMBER, V_COVER, V_MOVED, V_DIFF, V_LAST };
enum { G_LEVEL, G_OBJECT, G_OWN_ON, G_OWN, G_N };
static const char* const g_kind[] = { "off", "dlss", "fsr", "xess", "test" };
static const char* const g_quality[] = { "native", "quality", "balanced", "performance" };
static const char* const g_view[] = { "none", "motion", "number", "cover", "moved", "diff", "last" };

int g_ups_on, g_ups_bias, g_ups_fade, g_ups_sun, g_ups_scene;
volatile int g_ups_edge_q, g_ups_edge_phases;

typedef struct { double n, hidden, e[4], over[4], len; } tally_t;
static struct {
    volatile LONG want, state; int kind, quality, looked, made; HANDLE thread;
    ups_host_t h;
    /* the frame in hand */
    int phase, asks; uint32_t argument; int have_argument, have_table;
    float gx, gy, jx, jy, lx, ly;                            /* the jitter: in the title's pixels; in pixels of the scene, and the last frame's */
    float f; int at;                                         /* the draw in hand: how much of the jitter it takes; whose view it is (-1: nobody's) */
    uint32_t index, w, hh, q; uint8_t numbered[UPM_VIEWS]; int covered, own_cover;
    /* motion */
    upm_state* m; upm_table table[2]; int t, gap; double last[UPM_VIEWS][4][4]; upm_motion mo; upm_count count;
    float step[3]; uint8_t tops[TOP_FRAMES]; uint32_t n_top;
    /* D3D */
    ID3D12RootSignature* rs; ID3D12PipelineState *pso[P_N], *cover; ID3D12DescriptorHeap *srv, *rtv; UINT srv_step, rtv_step; uint32_t srv_at;
    ID3D12Resource *tex[T_N], *cb; D3D12_RESOURCE_STATES st[T_N]; uint8_t* cb_map; uint32_t cb_at; ID3D12Resource* scene_z;
    /* tests */
    int jitter; float fix[2]; int view, flat, own, test, mean; float gain; int pic, have_pic; uint32_t n_mean;
    ID3D12Resource *sums, *zero, *back[4]; struct { uint32_t frame; uint8_t of[UPM_NUMBERS]; } meta[4]; uint32_t n_back; tally_t sum[G_N]; int n_sum;
    float bias[64]; int n_bias, bias_at;                     /* every mip bias used since the start: a sampler is kept by its place here (sampler_key), so a place never gets another value */
    /* the switch DLSS, and what a test wants instead of its table (g_dlss) */
    volatile LONG dlss; int dl_step, dl_model; float dl_sharpen, test_bias;      /* < 0 (bias: > 90): as the table says */
    /* the library */
    uint32_t ow, ohh, oq; int fresh, shown, smooth; float expo, expo_in; LARGE_INTEGER t_call; float gpu_ms; uint32_t called; int many, blind, full;       /* many: more than one player's view; full: so the scene has the picture's size, whatever step was chosen */
    /* the log */
    uint32_t scenes, ran, no_table, torn, cuts, resets, unknown, lost; int most_own, refused, clash; double us; LARGE_INTEGER hz;
} U = { .jitter = 1, .own = 1, .gain = 4.0f, .bias = { 0.0f, -1.0f }, .n_bias = 1, .bias_at = 1, .fresh = 1, .expo = 1.0f, .dl_step = -1, .dl_model = -1, .dl_sharpen = -1.0f, .test_bias = 99.0f };

float ups_bias(int index) { return U.bias[index & 63]; }

/* ---- DLSS for this game: the one place. The first line whose q is not under RESOLUTION x 4 counts.
 *   step     how large the scene is drawn: UPS_NATIVE = as large as the picture (DLAA), UPS_QUALITY two thirds, UPS_BALANCED, UPS_PERFORMANCE half
 *   model    11 K, 12 L, 13 M; 0 = by step and card (model_of in rsx_upscale_lib.c)
 *   bias     of the textures' mip levels, on top of log2(drawn / finished) - 1; more = softer, calmer
 *   sharpen  the finished picture is sharpened at least so much (0..1), whatever SHARPENING says
 * In a running copy (the file of LD_EVIL_HD_SWITCH): dlss=1 quality=.. model=.. bias=.. dlsharpen=.., each also =auto (ups_live) */
typedef struct { int q, step, model; float bias, sharpen; } dlss_set;
/* Chosen 2026-12-30 beside OFF and beside the truth (64 pictures of the same stopped moment), Evil HD, field of view 120, at 2X and 3X (our notes, 5):
 *   1X       has nothing to give away, so it is drawn whole
 *   2X, 3X   two thirds. Half the size is seen while driving (window bars, small letters); between the two hardly saves anything, because much of a frame does not depend on the size
 *   above    half: 4X is then drawn as large as 3X at two thirds. NOT looked at, by what 3X showed
 *   bias, sharpen: with M the picture in motion is as sharp as the truth, .7 of a level more or less is not nearer to it */
static const dlss_set g_dlss[] = {
    {   4, UPS_NATIVE,      0, 0.0f, 0.0f },
    {  12, UPS_QUALITY,     0, 0.0f, 0.0f },
    { 255, UPS_PERFORMANCE, 0, 0.0f, 0.0f } };
static const dlss_set* dlss_at(uint32_t q) { const dlss_set* s = g_dlss; while ((uint32_t)s->q < q && s->q < 255) s++; return s; }
static int dlss_step(uint32_t q) { return U.dl_step >= 0 ? U.dl_step : dlss_at(q)->step; }
static int model_for(int kind, uint32_t q) { return kind != UPS_DLSS ? 0 : U.dl_model >= 0 ? U.dl_model : dlss_at(q)->model; }
/* What is to run at a picture of q quarters: DLSS while its switch is on and it can, else what UPSCALING says. */
static int wanted(uint32_t q, int* quality)
{
    const LONG w = U.want; int kind = w & 0xFF; *quality = w >> 8;
    if (U.dlss && upl_state(UPS_DLSS, NULL)) kind = UPS_DLSS;
    if (kind == UPS_DLSS) *quality = dlss_step(q);
    return kind;
}
float ups_sharpen(void) { return !U.smooth || U.kind != UPS_DLSS ? 0.0f : U.dl_sharpen >= 0.0f ? U.dl_sharpen : dlss_at(U.oq)->sharpen; }
static int bias_place(float b)
{
    for (int i = 1; i <= U.n_bias; i++) if (fabsf(U.bias[i] - b) < 0.001f) return i;
    if (U.n_bias >= 63) { fprintf(stderr, "[upscale] mip bias %g: no place left, start anew for more values\n", (double)b); return U.bias_at; }
    U.bias[++U.n_bias] = b; return U.n_bias;
}

/* ---- settings ---- */
void rsx_upscale_set(int kind, int quality)
{
    if (U.looked && kind != (U.want & 0xFF)) upl_chosen(kind);
    InterlockedExchange(&U.want, (kind >= UPS_OFF && kind <= UPS_TEST ? kind : UPS_OFF) | (quality >= UPS_NATIVE && quality <= UPS_PERFORMANCE ? quality : UPS_NATIVE) << 8);
}
void rsx_upscale_dlss(int on)
{
    if (on && !U.dlss && U.looked) upl_chosen(UPS_DLSS);
    if (InterlockedExchange(&U.dlss, on != 0) != (on != 0)) fprintf(stderr, "[upscale] DLSS switched %s\n", on ? "on" : "off");
}
int rsx_upscale_state(int kind, int quality, const char** why)
{
    if (why) *why = "";
    if (kind == UPS_OFF) return 1;
    if (U.state == ST_FAILED) { if (why) *why = "The graphics card refused it."; return 0; }
    if (kind == UPS_TEST) return U.state == ST_MAKING ? 2 : 1;
    if (U.oq && !rsx_upscale_step(quality, (int)U.oq)) { if (why) *why = "Not at this RESOLUTION."; return 0; }
    const char* w = ""; const int s = upl_state(kind, &w); if (why) *why = w;
    if (s && U.many) { if (why) *why = kind == UPS_DLSS ? "DLSS rests in split screen." : "Not in split screen."; return 0; }
    int of; if (s == 1 && wanted(U.oq, &of) == kind && U.kind != kind && U.state != ST_OFF && U.oq) { if (why) *why = "Starting ..."; return 2; }
    return s;
}
/* The scene smaller than the picture (QUALITY and below): rsx_live_draw.c draws it so (ld_step_phase). 1 = the steps are offered; LD_UPSCALE_STEPS=0: only
 * the full size. */
#define UPS_STEPS 1
static int steps_on(void) { static int on = -1; if (on < 0) { const char* e = getenv("LD_UPSCALE_STEPS"); const char* f = getenv("LD_TM_AO_FINE"); on = UPS_STEPS && !(e && e[0] == '0') && !(f && atoi(f)); /* the fine contact shadows are made for one size */ } return on; }
int rsx_upscale_step(int quality, int q)
{
    if (quality != UPS_NATIVE && !steps_on()) return 0;
    const int a = (q * 2 + 2) / 3, c = (q + 1) / 2, b = (q * 20 + 17) / 34;                 /* q / 1.5 upwards, q / 2 upwards, q / 1.7 */
    if (quality == UPS_NATIVE) return q;
    if (quality == UPS_QUALITY) return a >= 2 && a < q ? a : 0;
    if (quality == UPS_BALANCED) return b > c && b < a ? b : 0;
    return c >= 2 && c < a ? c : 0;
}
void rsx_upscale_now(char* text, int n, float* ms)
{
    if (ms) *ms = 0.0f;
    static const char* const name[] = { "", "DLSS", "FSR", "XESS", "TEST" }, * const step[] = { "NATIVE", "QUALITY", "BALANCED", "PERFORMANCE" };
    if (ms && g_ups_on && !U.many) *ms = upl_ms();
    if (n > 0) { text[0] = 0; if (g_ups_on && !U.many) { if (U.kind == UPS_DLSS && U.q == U.oq) snprintf(text, (size_t)n, "DLSS %ux%u", U.ow, U.ohh); else if (U.kind == UPS_DLSS) snprintf(text, (size_t)n, "DLSS %ux%u > %ux%u", U.w, U.hh, U.ow, U.ohh);
        else if (U.q == U.oq) snprintf(text, (size_t)n, "%s NATIVE %ux%u", name[U.kind], U.ow, U.ohh); else snprintf(text, (size_t)n, "%s %s %ux%u > %ux%u", name[U.kind], step[U.quality], U.w, U.hh, U.ow, U.ohh); } }
}
void rsx_upscale_frame_number(uint32_t argument) { U.argument = argument; U.have_argument = 1; }
uint32_t rsx_upscale_frame_argument(void) { return U.argument; }
uint32_t rsx_upscale_frame(void) { return U.argument + 1u; }

static const char* key(const char* text, const char* name)          /* "name=value" at the start or behind a blank */
{
    const size_t n = strlen(name);
    for (const char* p = strstr(text, name); p; p = strstr(p + 1, name)) if (p[n] == '=' && (p == text || (unsigned char)p[-1] <= ' ' || p[-1] == ';')) return p + n + 1;
    return NULL;
}
static int word(const char* v, const char* const* list, int n, int before)
{
    for (int i = 0; i < n; i++) { const size_t k = strlen(list[i]); if (!strncmp(v, list[i], k) && !((v[k] | 32) >= 'a' && (v[k] | 32) <= 'z') && !(v[k] >= '0' && v[k] <= '9')) return i; }      /* "fsr1" is not "fsr" */
    return before;
}
/* Test keys (the live-settings file, or LD_UPSCALE_TEST at the start):
 *   dlss=<1|0> the switch     upscaler=<off|dlss|fsr|xess|test> quality=<native|quality|balanced|performance|auto> mean=<0|1> (1: the mean of all frames of a standing view instead of each one)
 *   for DLSS, each also =auto (as its table g_dlss says): quality=  model=<11|12|13> (K, L, M)  dlsharpen=<0..1>  (sharpen= of the same file is the player's SHARPENING; the larger one counts)
 *   jitter=<1|0|x,y> (1 as the libraries want it, 0 none, x,y always the same, in the title's pixels)  bias=<levels|auto> the whole mip bias (auto: log2(drawn / finished) - 1 and the table's)  own=<0|1> numbers of our own
 *   upview=<none|motion|number|cover|moved|diff|last> upgain=<n>  flat=<0|1> one grey instead of the scene behind the HUD
 *   uptest=<0|1|2|3> the motion as numbers: off, every 60 frames, every frame, every frame by number */
void ups_live(const char* text)
{
    static char before[512];
    if (!strncmp(before, text, sizeof before - 1u)) return;
    snprintf(before, sizeof before, "%s", text);
    const char* v; int kind = U.want & 0xFF, quality = U.want >> 8;
    if ((v = key(text, "upscaler"))) kind = word(v, g_kind, 5, kind);
    if ((v = key(text, "dlss"))) rsx_upscale_dlss(v[0] == '1');
    if ((v = key(text, "quality"))) { const int a = !strncmp(v, "auto", 4); if (kind == UPS_DLSS || U.dlss) U.dl_step = a ? -1 : word(v, g_quality, 4, U.dl_step); else quality = a ? UPS_NATIVE : word(v, g_quality, 4, quality); }
    if (kind != (U.want & 0xFF) || quality != U.want >> 8) rsx_upscale_set(kind, quality);
    if ((v = key(text, "jitter"))) { float x = 0, y = 0; U.jitter = sscanf(v, "%f,%f", &x, &y) == 2 ? 2 : v[0] != '0'; U.fix[0] = x; U.fix[1] = y; }
    if ((v = key(text, "bias"))) U.test_bias = !strncmp(v, "auto", 4) ? 99.0f : (float)atof(v);
    if ((v = key(text, "model"))) U.dl_model = !strncmp(v, "auto", 4) ? -1 : atoi(v);
    if ((v = key(text, "dlsharpen"))) U.dl_sharpen = !strncmp(v, "auto", 4) ? -1.0f : (float)atof(v);
    if ((v = key(text, "upview"))) U.view = word(v, g_view, 7, U.view);
    if ((v = key(text, "upgain"))) U.gain = (float)atof(v);
    if ((v = key(text, "flat"))) U.flat = v[0] == '1';
    if ((v = key(text, "own"))) U.own = v[0] != '0';
    if ((v = key(text, "mean"))) U.mean = v[0] == '1';
    if ((v = key(text, "uptest"))) { U.test = atoi(v); memset(U.sum, 0, sizeof U.sum); U.n_sum = 0; }
    fprintf(stderr, "[upscale] DLSS %s, else %s %s; DLSS by hand: step %d model %d sharpen %g, mip bias %g (-1 and 99: the table's); jitter %d (%g,%g), own numbers %d, view %s, test %d\n", U.dlss ? "on" : "off", g_kind[kind], g_quality[quality], U.dl_step, U.dl_model, (double)U.dl_sharpen, (double)U.test_bias,
            U.jitter, (double)U.fix[0], (double)U.fix[1], U.own, g_view[U.view], U.test);
}

/* ---- the pipelines, on a thread of their own ---- */
static ID3D12PipelineState* pipeline(const char* entry, DXGI_FORMAT f, int add)
{
    ID3DBlob *vs = NULL, *ps = NULL, *err = NULL; ID3D12PipelineState* o = NULL;
    if (FAILED(D3DCompile(g_ups_hlsl, sizeof g_ups_hlsl - 1u, "upscale", NULL, NULL, "vs", "vs_5_0", 0, 0, &vs, &err)) || FAILED(D3DCompile(g_ups_hlsl, sizeof g_ups_hlsl - 1u, "upscale", NULL, NULL, entry, "ps_5_0", 0, 0, &ps, &err)))
        fprintf(stderr, "[upscale] %s: %s\n", entry, err ? (const char*)ID3D10Blob_GetBufferPointer(err) : "?");
    else {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC d = { 0 };
        d.pRootSignature = U.rs; d.VS.pShaderBytecode = ID3D10Blob_GetBufferPointer(vs); d.VS.BytecodeLength = ID3D10Blob_GetBufferSize(vs);
        d.PS.pShaderBytecode = ID3D10Blob_GetBufferPointer(ps); d.PS.BytecodeLength = ID3D10Blob_GetBufferSize(ps);
        D3D12_RENDER_TARGET_BLEND_DESC* b = &d.BlendState.RenderTarget[0]; b->RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
        if (add) { b->BlendEnable = TRUE; b->SrcBlend = b->DestBlend = b->SrcBlendAlpha = b->DestBlendAlpha = D3D12_BLEND_ONE; b->BlendOp = b->BlendOpAlpha = D3D12_BLEND_OP_ADD; }
        d.SampleMask = 0xFFFFFFFFu; d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; d.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; d.RasterizerState.DepthClipEnable = TRUE;
        d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.NumRenderTargets = 1; d.RTVFormats[0] = f; d.SampleDesc.Count = 1;
        const HRESULT hr = ID3D12Device_CreateGraphicsPipelineState(U.h.dev, &d, &IID_ID3D12PipelineState, (void**)&o);
        if (FAILED(hr)) { fprintf(stderr, "[upscale] pipeline %s: 0x%08lX\n", entry, (unsigned long)hr); o = NULL; }
    }
    if (vs) ID3D10Blob_Release(vs);
    if (ps) ID3D10Blob_Release(ps);
    if (err) ID3D10Blob_Release(err);
    return o;
}
static int make_all(void)
{
    D3D12_DESCRIPTOR_RANGE r[2] = { { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, IN_N, 0, 0, 0 }, { D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 4, 0, IN_N } };
    D3D12_ROOT_PARAMETER p[3] = { { 0 } };
    U.h.numbers_at(&p[0], 0, 48, D3D12_SHADER_VISIBILITY_PIXEL);
    p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[1].DescriptorTable.NumDescriptorRanges = 2; p[1].DescriptorTable.pDescriptorRanges = r;
    p[2].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV; p[2].Descriptor.ShaderRegister = 1;
    for (int i = 0; i < 3; i++) p[i].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC s = { 0 }; s.Filter = D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT; s.AddressU = s.AddressV = s.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    s.MaxLOD = D3D12_FLOAT32_MAX; s.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    const D3D12_ROOT_SIGNATURE_DESC d = { 3, p, 1, &s, D3D12_ROOT_SIGNATURE_FLAG_NONE }; ID3DBlob *sig = NULL, *err = NULL;
    HRESULT hr = D3D12SerializeRootSignature(&d, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err);
    if (SUCCEEDED(hr)) hr = ID3D12Device_CreateRootSignature(U.h.dev, 0, ID3D10Blob_GetBufferPointer(sig), ID3D10Blob_GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&U.rs);
    if (sig) ID3D10Blob_Release(sig);
    if (err) ID3D10Blob_Release(err);
    if (FAILED(hr)) return 0;
    static const struct { const char* e; DXGI_FORMAT f; } list[P_N] = { { "ps_number", DXGI_FORMAT_R8_UINT }, { "ps_motion", DXGI_FORMAT_R16G16_FLOAT }, { "ps_depth", DXGI_FORMAT_R32_FLOAT },
        { "ps_add", DXGI_FORMAT_R32G32B32A32_FLOAT }, { "ps_place", DXGI_FORMAT_R16G16B16A16_FLOAT }, { "ps_test", DXGI_FORMAT_R16G16B16A16_FLOAT }, { "ps_view", DXGI_FORMAT_R8G8B8A8_UNORM }, { "ps_clean", DXGI_FORMAT_R16G16B16A16_FLOAT } };
    for (int i = 0; i < P_N; i++) if (!(U.pso[i] = pipeline(list[i].e, list[i].f, i == P_ADD))) return 0;
    if (!(U.cover = U.h.cover())) return 0;
    D3D12_DESCRIPTOR_HEAP_DESC h = { D3D12_DESCRIPTOR_HEAP_TYPE_RTV, T_N, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0 };
    if (FAILED(ID3D12Device_CreateDescriptorHeap(U.h.dev, &h, &IID_ID3D12DescriptorHeap, (void**)&U.rtv))) return 0;
    h.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV; h.NumDescriptors = RING; h.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    if (FAILED(ID3D12Device_CreateDescriptorHeap(U.h.dev, &h, &IID_ID3D12DescriptorHeap, (void**)&U.srv))) return 0;
    U.rtv_step = ID3D12Device_GetDescriptorHandleIncrementSize(U.h.dev, D3D12_DESCRIPTOR_HEAP_TYPE_RTV); U.srv_step = ID3D12Device_GetDescriptorHandleIncrementSize(U.h.dev, h.Type);
    return (U.m = upm_make()) != NULL;
}
static DWORD WINAPI make_thread(void* p)
{
    (void)p; LARGE_INTEGER a, b, f; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a);
    const int ok = make_all();
    QueryPerformanceCounter(&b); fprintf(stderr, "[upscale] pipelines %s in %.0f ms\n", ok ? "made" : "NOT made", (double)(b.QuadPart - a.QuadPart) * 1e3 / (double)f.QuadPart);
    InterlockedExchange(&U.state, ok ? ST_MADE : ST_FAILED);
    return 0;
}

/* ---- pictures ---- */
static ID3D12Resource* buffer(uint64_t bytes, D3D12_HEAP_TYPE heap, D3D12_RESOURCE_STATES st, D3D12_RESOURCE_FLAGS flags)
{
    D3D12_HEAP_PROPERTIES hp = { 0 }; hp.Type = heap; ID3D12Resource* o = NULL;
    D3D12_RESOURCE_DESC d = { 0 }; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = bytes; d.Height = 1; d.DepthOrArraySize = 1; d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; d.Flags = flags;
    return SUCCEEDED(ID3D12Device_CreateCommittedResource(U.h.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, st, NULL, &IID_ID3D12Resource, (void**)&o)) ? o : NULL;
}
static D3D12_CPU_DESCRIPTOR_HANDLE rtv_of(int t)
{
    D3D12_CPU_DESCRIPTOR_HANDLE h; ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(U.rtv, &h); h.ptr += (SIZE_T)t * U.rtv_step; return h;
}
/* One of our own pictures, as large as the scene (but for the results); made when first asked for. NULL: no room on the card. */
static ID3D12Resource* target(int t)
{
    static const DXGI_FORMAT f[T_N] = { DXGI_FORMAT_R8_UINT, DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT,
                                        DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R16G16B16A16_FLOAT };
    if (U.tex[t]) return U.tex[t];
    D3D12_HEAP_PROPERTIES hp = { 0 }; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_CLEAR_VALUE cv = { 0 }; cv.Format = f[t];
    D3D12_RESOURCE_DESC d = { 0 }; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = U.w; d.Height = U.hh; d.DepthOrArraySize = 1; d.MipLevels = 1; d.Format = f[t]; d.SampleDesc.Count = 1; d.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    if (t == T_OUT || t == T_LIB) { d.Width = U.ow; d.Height = U.ohh; }                                     /* the finished picture's size */
    if (t == T_LIB) d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    if (t == T_EXPO) d.Width = d.Height = 1;
    U.st[t] = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    if (FAILED(ID3D12Device_CreateCommittedResource(U.h.dev, &hp, D3D12_HEAP_FLAG_NONE, &d, U.st[t], &cv, &IID_ID3D12Resource, (void**)&U.tex[t]))) { U.tex[t] = NULL; return NULL; }
    U.h.drain(); ID3D12Device_CreateRenderTargetView(U.h.dev, U.tex[t], NULL, rtv_of(t));
    return U.tex[t];
}
static void barrier(ID3D12GraphicsCommandList* l, ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to)
{
    D3D12_RESOURCE_BARRIER b = { 0 }; b.Transition.pResource = r; b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; b.Transition.StateBefore = from; b.Transition.StateAfter = to;
    ID3D12GraphicsCommandList_ResourceBarrier(l, 1, &b);
}
static void turn(ID3D12GraphicsCommandList* l, int t, D3D12_RESOURCE_STATES to) { if (U.st[t] != to) { barrier(l, U.tex[t], U.st[t], to); U.st[t] = to; } }
static void drop_pictures(void)
{
    for (int i = 0; i < T_N; i++) if (U.tex[i]) { U.h.retire(U.tex[i]); U.tex[i] = NULL; }
    U.have_table = U.have_pic = 0; U.n_mean = 0; U.gap = 0; U.fresh = 1; U.expo_in = 0; if (U.m) upm_forget(U.m);
}

/* One pass over the part r of a picture. What in[] names is readable by a pixel shader; the scene's depth buffer gives its depth at 2, its stencil at 6. */
static uint32_t g_sums = TALLY;                     /* bytes of the buffer a pass counts in: a view larger than it costs us the card */
static void pass(ID3D12GraphicsCommandList* l, int p, D3D12_CPU_DESCRIPTOR_HANDLE rtv, const D3D12_RECT* r, uint32_t w, uint32_t h, ID3D12Resource* const in[IN_N], ID3D12Resource* sums, const float k[48], uint64_t cb)
{
    const D3D12_GPU_VIRTUAL_ADDRESS told = U.h.numbers(k, 48); if (!told) return;
    if (U.srv_at + IN_N + 1u > RING) U.srv_at = 0;
    D3D12_CPU_DESCRIPTOR_HANDLE c; D3D12_GPU_DESCRIPTOR_HANDLE g;
    ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(U.srv, &c); ID3D12DescriptorHeap_GetGPUDescriptorHandleForHeapStart(U.srv, &g);
    c.ptr += (SIZE_T)U.srv_at * U.srv_step; g.ptr += (UINT64)U.srv_at * U.srv_step; U.srv_at += IN_N + 1u;
    for (int i = 0; i < IN_N; i++, c.ptr += U.srv_step) {
        if (in[i] && in[i] != U.scene_z) { ID3D12Device_CreateShaderResourceView(U.h.dev, in[i], NULL, c); continue; }
        D3D12_SHADER_RESOURCE_VIEW_DESC d = { 0 }; d.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; d.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; d.Texture2D.MipLevels = 1;
        if (!in[i]) d.Format = i == 4 ? DXGI_FORMAT_R8_UINT : i == 6 ? DXGI_FORMAT_R8G8_UINT : DXGI_FORMAT_R8G8B8A8_UNORM;
        else { d.Format = i == 6 ? DXGI_FORMAT_X32_TYPELESS_G8X24_UINT : DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; d.Texture2D.PlaneSlice = i == 6; }
        ID3D12Device_CreateShaderResourceView(U.h.dev, in[i], &d, c);
    }
    D3D12_UNORDERED_ACCESS_VIEW_DESC u = { 0 }; u.Format = DXGI_FORMAT_R32_TYPELESS; u.ViewDimension = D3D12_UAV_DIMENSION_BUFFER; u.Buffer.NumElements = g_sums / 4; u.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
    ID3D12Device_CreateUnorderedAccessView(U.h.dev, sums, NULL, &u, c);
    const D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f };
    ID3D12GraphicsCommandList_OMSetRenderTargets(l, 1, &rtv, FALSE, NULL);
    ID3D12GraphicsCommandList_SetDescriptorHeaps(l, 1, &U.srv);
    ID3D12GraphicsCommandList_SetPipelineState(l, U.pso[p]);
    ID3D12GraphicsCommandList_SetGraphicsRootSignature(l, U.rs);
    if (told == 1u) ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(l, 0, 48, k, 0); else ID3D12GraphicsCommandList_SetGraphicsRootConstantBufferView(l, 0, told);
    ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(l, 1, g);
    ID3D12GraphicsCommandList_SetGraphicsRootConstantBufferView(l, 2, cb ? cb : ID3D12Resource_GetGPUVirtualAddress(U.cb));
    ID3D12GraphicsCommandList_RSSetViewports(l, 1, &vp); ID3D12GraphicsCommandList_RSSetScissorRects(l, 1, r);
    ID3D12GraphicsCommandList_IASetPrimitiveTopology(l, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D12GraphicsCommandList_DrawInstanced(l, 3, 1, 0, 0);
    U.h.unbind();
}
static void onto(ID3D12GraphicsCommandList* l, int p, int t, const D3D12_RECT* r, ID3D12Resource* const in[IN_N], ID3D12Resource* sums, const float k[48], uint64_t cb)      /* over one of our own */
{
    turn(l, t, D3D12_RESOURCE_STATE_RENDER_TARGET); pass(l, p, rtv_of(t), r, t == T_OUT ? U.ow : U.w, t == T_OUT ? U.ohh : U.hh, in, sums, k, cb); turn(l, t, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}
static uint32_t g_across = 160;                    /* eighths of what 1280 of the title's pixels stand for: 160 = 1280, 320 = a picture of 32:9, twice as many points across */
static float across(uint32_t q) { return g_across == 160u ? (float)q * 0.25f : (float)(q * g_across) / 640.0f; }      /* pixels for one of the title's, across; q * 0.25: down */
static D3D12_RECT part(const upm_view* v)          /* a player's part of the scene, in its pixels */
{
    const float s = (float)U.q * 0.25f, a = across(U.q); const D3D12_RECT r = { (LONG)(v->x * a), (LONG)(v->y * s), (LONG)((v->x + v->w) * a), (LONG)((v->y + v->h) * s) }; return r;
}
static D3D12_RECT part_out(const upm_view* v)      /* and of the finished picture */
{
    const float s = (float)U.oq * 0.25f, a = across(U.oq); const D3D12_RECT r = { (LONG)(v->x * a), (LONG)(v->y * s), (LONG)((v->x + v->w) * a), (LONG)((v->y + v->h) * s) }; return r;
}
static void constants(float k[48], const D3D12_RECT* r)
{
    memset(k, 0, 48 * sizeof *k);
    k[0] = (float)r->left; k[1] = (float)r->top; k[2] = (float)(r->right - r->left); k[3] = (float)(r->bottom - r->top);
    k[4] = U.jx; k[5] = U.jy; k[6] = U.lx; k[7] = U.ly; k[8] = (float)U.w; k[9] = (float)U.hh; k[10] = 1.0f / (float)U.w; k[11] = 1.0f / (float)U.hh;
    k[12] = 1.0f; k[13] = (float)U.q / (float)(U.oq ? U.oq : U.q); k[16] = (float)U.view; k[17] = U.gain;
}

/* ---- the frame ---- */
static float halton(uint32_t i, uint32_t b) { float f = 1.0f, r = 0.0f; for (; i; i /= b) { f /= (float)b; r += f * (float)(i % b); } return r; }

static int phases(void) { const int n = (8 * (int)(U.oq * U.oq) + (int)(U.q * U.q) - 1) / (int)(U.q * U.q); return n < 8 ? 8 : n > 32 ? 32 : n; }      /* of the jitter: each pixel of the finished picture is hit eight times */
static uint32_t w0(uint32_t q) { return 2u * g_across * q; }
static uint32_t h0(uint32_t q) { return 176u * q; }
uint32_t ups_scene_q(void) { return g_ups_on && U.q != U.oq ? U.q : 0u; }
void ups_present(const ups_host_t* h, uint32_t frame, uint32_t q, int ready)
{
    uint32_t w, height;
    if (!U.looked) {
        U.looked = 1; QueryPerformanceFrequency(&U.hz);
        const char* e = getenv("LD_UPSCALER"), *t = getenv("LD_UPSCALE_TEST"), *d = getenv("LD_DLSS");
        if (e) { const char* s = getenv("LD_UPSCALE_QUALITY"); const int k = word(e, g_kind, 5, UPS_OFF), p = s ? word(s, g_quality, 4, UPS_NATIVE) : UPS_NATIVE; rsx_upscale_set(k, p); if (k == UPS_DLSS && s) U.dl_step = p; }
        if (d) rsx_upscale_dlss(d[0] == '1');
        if (t) ups_live(t);
    }
    U.smooth = U.shown; U.shown = 0; g_ups_scene = 0; if (q) g_across = q >> 8 ? q >> 8 : 160u; q &= 255u;
    if (g_ups_on) {
        U.lost += U.phase == PH_SCENE;                                     /* a scene whose picture was never asked for */
        U.phase = PH_BEFORE; g_ups_bias = 0; g_ups_fade = 0; g_ups_sun = 0;
        if (U.scenes >= 1200u) {
            fprintf(stderr, "[upscale] frame %u: %u scenes, %u with motion, %u without a table (%u torn), %u without an end; %u cuts, %u resets; numbers of ours: %d at most, %d draws got none, %d clashes; %u draws at an unknown place; processor %.1f us a frame\n",
                    frame, U.scenes, U.ran, U.no_table, U.torn, U.lost, U.cuts, U.resets, U.most_own, U.refused, U.clash, U.unknown, U.us / U.scenes);
            U.scenes = U.ran = U.no_table = U.torn = U.lost = U.cuts = U.resets = U.unknown = 0; U.most_own = U.refused = U.clash = 0; U.us = 0;
        }
    }
    int quality, kind = wanted(q, &quality); const uint32_t oq = q;
    if (q && !ready) {                                                                         /* no scene yet (logos, films, the first loading): the library opens now, so that it is there when the first one comes */
        if (kind && kind != UPS_TEST) {
            if (!rsx_upscale_step(quality, (int)q)) quality = UPS_NATIVE;
            const upl_host lh = { h->dev, h->queue, h->drain, h->call }; const uint32_t s = (uint32_t)rsx_upscale_step(quality, (int)q);
            const upl_set w0s = { kind, quality, model_for(kind, q), w0(s), h0(s), w0(q), h0(q) }; U.called = 1; upl_frame(&lh, frame, &w0s);
        }
        q = 0;
    }
    U.oq = q;
    if (kind && (!q || U.state == ST_FAILED)) kind = UPS_OFF;                                  /* the row says why */
    if (kind != UPS_OFF && kind != UPS_TEST && !rsx_upscale_step(quality, (int)q)) quality = UPS_NATIVE;      /* no such step at this RESOLUTION */
    if ((kind && kind != UPS_TEST) || U.called) {                                                      /* what is wanted, and what is there already */
        const upl_host lh = { h->dev, h->queue, h->drain, h->call }; upl_set w = { kind == UPS_TEST ? UPS_OFF : kind, quality, model_for(kind, q), 0, 0, w0(q), h0(q) };
        const uint32_t s = (uint32_t)rsx_upscale_step(quality, (int)q); w.rw = w0(s); w.rh = h0(s); U.called = 1;
        const upl_set* r = upl_frame(&lh, frame, &w); const int make = kind;
        if (kind != UPS_TEST) { kind = r->kind; quality = r->quality; q = (uint32_t)rsx_upscale_step(quality, (int)q); } else if (s) q = s; else quality = UPS_NATIVE;
        if (!kind && make && !U.made && U.state == ST_OFF) { U.h = *h; U.state = ST_MAKING; U.thread = CreateThread(NULL, 0, make_thread, NULL, 0, NULL); if (!U.thread) U.state = ST_FAILED; }      /* ours beside it */
    } else if (kind == UPS_TEST) { const int s = rsx_upscale_step(quality, (int)q); if (s) q = (uint32_t)s; else quality = UPS_NATIVE; }
    U.full = kind && kind != UPS_TEST && U.many && q != oq; if (U.full) q = oq;                 /* split screen: no library, so no smaller scene */
    w = w0(q); height = h0(q);
    if (!kind) {
        if (U.kind) { U.kind = UPS_OFF; g_ups_on = 0; g_ups_edge_phases = 0; g_ups_edge_q = 0; drop_pictures(); fprintf(stderr, "[upscale] off at frame %u\n", frame); }
        return;
    }
    if (!U.made) {
        if (U.state == ST_OFF) { U.h = *h; U.state = ST_MAKING; U.thread = CreateThread(NULL, 0, make_thread, NULL, 0, NULL); if (!U.thread) U.state = ST_FAILED; }
        if (U.state != ST_MADE) return;
        WaitForSingleObject(U.thread, INFINITE); CloseHandle(U.thread); U.thread = NULL; U.made = 1;
        D3D12_RANGE none = { 0, 0 }; U.cb = buffer(FRAMES * UPM_VIEWS * CB_ONE, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE);
        if (!U.cb || FAILED(ID3D12Resource_Map(U.cb, 0, &none, (void**)&U.cb_map))) { U.state = ST_FAILED; return; }
        U.state = ST_RUN;
    }
    if (U.w != w || U.hh != height || U.q != q || U.ow != w0(oq)) { drop_pictures(); U.fresh = 1; U.w = w; U.hh = height; U.q = q; U.ow = w0(oq); U.ohh = h0(oq); }
    if (U.kind != kind || U.quality != quality) {
        U.fresh = 1; U.index = 0; U.kind = kind; U.quality = quality; g_ups_on = 1; U.phase = PH_BEFORE; U.have_table = 0;                     /* the first frame has no jitter: ups_picture finds the table */
        fprintf(stderr, "[upscale] %s %s at frame %u: scene %ux%u, picture %ux%u\n", g_kind[kind], g_quality[quality], frame, w, height, U.ow, U.ohh);
    }
    U.bias_at = bias_place(U.test_bias < 90.0f ? U.test_bias : log2f((float)q / (float)oq) - 1.0f + (kind == UPS_DLSS ? dlss_at(oq)->bias : 0.0f));
    g_ups_edge_q = (int)q; g_ups_edge_phases = U.jitter == 1 ? phases() : 0;
}

static void scene_begins(void)
{
    U.phase = PH_SCENE; g_ups_scene = 1; U.scenes++; memset(U.numbered, 0, sizeof U.numbered); U.covered = 0;
    /* Another size drops the table with the pictures: what is not known in this scene stays as it was. (It counted as one player: in split screen the scene went from the
     * small size to the full one and back in every picture, each time with new targets: 134 pictures a second alone, 35 with two players.) */
    if (U.have_table) { U.many = U.table[U.t].views > 1; U.blind = 0; } else if (++U.blind > 60) U.many = 0;
    U.asks = U.have_table && target(T_NUM) && target(T_MOT) && target(T_OUT) && target(T_COVER) && (U.kind == UPS_TEST || (!U.many && !U.full && target(T_LIB) && target(T_EXPO)));      /* jitter and numbers of ours only in a frame that will surely be put right again */
    U.gx = U.gy = 0.0f;
    if (!U.asks) return;
    const float s = (float)U.q * 0.25f, a = across(U.q);
    if (U.jitter == 1) { const uint32_t i = U.index % (uint32_t)phases() + 1u; U.gx = (halton(i, 2) - 0.5f) / a; U.gy = (halton(i, 3) - 0.5f) / s; }
    else if (U.jitter == 2) { U.gx = U.fix[0]; U.gy = U.fix[1]; }
    U.jx = U.gx * a; U.jy = U.gy * s;
    int top = 1; for (int i = 0; i < TOP_FRAMES; i++) if (U.tops[i] > top) top = U.tops[i];
    upm_begin(U.m, top);
}

/* A draw begins, before its pictures and samplers are looked up: which part of the frame is it, and how much of the jitter does it take? */
void ups_draw_begins(const rsx_dispatch* r)
{
    g_ups_bias = 0; g_ups_sun = 0; g_ups_fade = 0; U.f = 0.0f; U.at = -1;
    if (U.phase == PH_AFTER) return;
    const u32 z = rsx_dsp_reg(r, 0x0214), test = rsx_dsp_reg(r, 0x0A74) & 1u;
    if (U.phase == PH_BEFORE) { if (!test || z != TM_SCENE_Z) return; scene_begins(); }
    if (!U.asks || z == TM_SHADOW_Z) return;
    float tx, ty, sx, sy; memcpy(&tx, &r->regs[0x0A20 >> 2], 4); memcpy(&ty, &r->regs[0x0A24 >> 2], 4); memcpy(&sx, &r->regs[0x0A30 >> 2], 4); memcpy(&sy, &r->regs[0x0A34 >> 2], 4);
    sx = fabsf(sx); sy = fabsf(sy); const float w = sx * 2.0f, h = sy * 2.0f, x = tx - sx, y = ty - sy;
    const upm_table* t = &U.table[U.t];
    for (int v = 0; v < t->views && U.at < 0; v++) {
        const upm_view* c = &t->v[v];
        for (float f = 1.0f; f >= 0.5f; f *= 0.5f)              /* its whole view, or a picture of half the size of it (particles, half depth, sun rays) */
            if (fabsf(w - c->w * f) < 2.0f && fabsf(h - c->h * f) < 2.0f && fabsf(x - c->x * f) < 2.0f && fabsf(y - c->y * f) < 2.0f) { U.f = f; U.at = v; break; }
    }
    if (U.at < 0) {
        if (fabsf(w - 1280.0f) < 2.0f && fabsf(h - 704.0f) < 2.0f) U.f = 1.0f;                 /* all views at once */
        else {
            static float seen[16][5]; static int n; const float a[5] = { w, h, x, y, (float)(rsx_dsp_reg(r, 0x0210) >> 8) }; int k = 0; while (k < n && memcmp(seen[k], a, sizeof a)) k++;
            if (k == n && n < 16) { memcpy(seen[n++], a, sizeof a); fprintf(stderr, "[upscale] a draw of the scene that is not moved: %gx%g at %g,%g of picture %07X, %ux%u, depth %07X\n", (double)w, (double)h, (double)x, (double)y, rsx_dsp_reg(r, 0x0210), rsx_dsp_reg(r, 0x0200) >> 16, rsx_dsp_reg(r, 0x0204) >> 16, z); }
            U.unknown++; return;
        }
    }
    g_ups_bias = U.jitter ? U.bias_at : 0;
    /* What fades in or out leaves out one, two or three pixels of every 2x2, always the same ones (ld_fade_mask). A pattern that stands still is detail to model M: the steel frame on the
     * stadium's roof was dots for as long as its fade took (2026-12-30). So the pattern goes round, one step a picture; the depth and the colours of a thing, and the other level of detail
     * that fills its gaps, are of one picture and take the same step. n / phases: no place of the jitter always meets the same step. */
    if (U.jitter == 1) { static const int step[4] = { 0, 3, 1, 2 }; g_ups_fade = step[(U.index + U.index / (uint32_t)phases()) & 3u]; }
    /* The sun disc writes over the whole stencil byte to count its pixels (both draws: no colour, no depth written, stencil always, all bits). */
    g_ups_sun = U.at >= 0 && !U.numbered[U.at] && test && z == TM_SCENE_Z && !(rsx_dsp_reg(r, 0x0324) & 0x01010101u) && !(rsx_dsp_reg(r, 0x0A70) & 1u) &&
                (rsx_dsp_reg(r, 0x0328) & 1u) && (rsx_dsp_reg(r, 0x032C) & 0xFFu) == 0xFFu && rsx_dsp_reg(r, 0x0330) == 0x0207u;
}
void ups_shift(float* x, float* y) { *x = U.jx; *y = U.jy; }
void ups_jitter(float xf[8], float w, float h)
{
    xf[4] += 2.0f * U.gx * U.f / w; xf[5] -= 2.0f * U.gy * U.f / h;
}

void ups_offset(float* x, float* y) { *x = U.gx; *y = U.gy; }

/* The first of the four constants with the matrix object -> clip of a depth program, -1: there is not one alone (foliage, grass), or not known. */
static int matrix_of(uint64_t program, const uint64_t* reads)
{
    static struct { uint64_t p; int at; } known[256];
    const uint32_t i = (uint32_t)(program ^ (program >> 32)) & 255u;
    if (known[i].p == program) return known[i].at;
    int at = -1;
    if ((reads[4] & 0xFu) == 0xFu && !(reads[4] & 0xFF0u)) at = 256;                           /* and not c260..267 */
    else if (!reads[4] && (reads[0] & 0xFu) == 0xFu && !(reads[0] & ~0x1Full)) at = 0;         /* the ones in the executable; with c5 and up they are instances */
    known[i].p = program; known[i].at = at;
    return at;
}
uint32_t ups_number(const rsx_dispatch* r, uint32_t ref, uint64_t program, const uint64_t* reads)
{
    if (!U.asks || !U.own || U.at < 0) return ref;
    if ((rsx_dsp_reg(r, 0x0328) & 1u) && (rsx_dsp_reg(r, 0x032C) & 0xFEu) && rsx_dsp_reg(r, 0x0344) == 0x1E01u) upm_title(U.m, ref >> 1);
    if (U.f != 1.0f || !reads || !program) return ref;
    if (!(rsx_dsp_reg(r, 0x0328) & 1u) || (rsx_dsp_reg(r, 0x032C) & 0xFFu) != 0xFFu || rsx_dsp_reg(r, 0x0344) != 0x1E01u ||      /* replaces the whole byte */
        !(rsx_dsp_reg(r, 0x0A74) & 1u) || !(rsx_dsp_reg(r, 0x0A70) & 1u) || r->current_primitive < 5u) return ref;                 /* writes depth; no points, no lines */
    const u32 stream = rsx_dsp_reg(r, 0x1680);
    if ((stream >> 31) && (stream & 0x7FFFFFFFu) >= 0x0F000000u) return ref;                   /* skinned: new positions every frame, in two rings */
    const int at = matrix_of(program, reads);
    if (at < 0) return ref;
    return upm_note(U.m, program ^ (((uint64_t)stream + rsx_dsp_reg(r, 0x1738)) * 0xC2B2AE3D27D4EB4Full), U.at, ref >> 1, r->constants[at]) << 1 | (ref & 1u);
}

int ups_world(uint32_t world[4]) { world[0] = world[1] = world[2] = world[3] = 0; return g_ups_on && U.asks && U.own && U.m && U.phase == PH_SCENE ? upm_world(U.m, world) : 0; }

/* The numbers out of the stencil: of the view of the draw in hand, before the sun disc writes over them. */
static void keep_numbers(ID3D12GraphicsCommandList* l, ID3D12Resource* depth, int v)
{
    const D3D12_RECT r = part(&U.table[U.t].v[v]); ID3D12Resource* const in[IN_N] = { [6] = depth }; float k[48]; constants(k, &r);
    U.scene_z = depth; U.h.mark(0xE0000020u); onto(l, P_NUMBER, T_NUM, &r, in, NULL, k, 0); U.numbered[v] = 1;
}
void ups_numbers(ID3D12GraphicsCommandList* l, ID3D12Resource* depth)
{
    g_ups_sun = 0;
    if (!depth || U.at < 0 || U.numbered[U.at]) return;
    barrier(l, depth, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    keep_numbers(l, depth, U.at);
    barrier(l, depth, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_DEPTH_WRITE);
}

void ups_blur_matrices(uint8_t* table, const uint8_t* titles)
{
    uint8_t of[UPM_NUMBERS]; if (!U.asks) return;
    const int n = upm_taken(U.m, of);
    for (int i = UPM_NUMBERS - n; i < UPM_NUMBERS; i++) { const uint8_t* s = titles + of[i] * 64; uint8_t* d = table + i * 64; for (int j = 0; j < 64; j += 4) { d[j] = s[j + 3]; d[j + 1] = s[j + 2]; d[j + 2] = s[j + 1]; d[j + 3] = s[j]; } }
}

ID3D12PipelineState* ups_cover(ID3D12GraphicsCommandList* l, D3D12_CPU_DESCRIPTOR_HANDLE* second)
{
    if (!U.asks) return NULL;
    turn(l, T_COVER, D3D12_RESOURCE_STATE_RENDER_TARGET); *second = rtv_of(T_COVER); U.covered = 1; return U.cover;
}
void ups_cover_done(ID3D12GraphicsCommandList* l) { turn(l, T_COVER, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); }

static void (*g_more)(ID3D12GraphicsCommandList* l, D3D12_CPU_DESCRIPTOR_HANDLE motion, D3D12_CPU_DESCRIPTOR_HANDLE cover);
void ups_more(void (*f)(ID3D12GraphicsCommandList* l, D3D12_CPU_DESCRIPTOR_HANDLE motion, D3D12_CPU_DESCRIPTOR_HANDLE cover)) { g_more = f; }

static int looks_back(void) { return U.test || U.view >= V_MOVED; }
void ups_opaque(ID3D12GraphicsCommandList* l, ID3D12Resource* scene)
{
    if (!U.asks || !(looks_back() || U.view) || !target(T_PIC0) || !target(T_PIC1)) return;
    const int t = T_PIC0 + (U.pic ^ 1);
    barrier(l, scene, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE); turn(l, t, D3D12_RESOURCE_STATE_COPY_DEST);
    ID3D12GraphicsCommandList_CopyResource(l, U.tex[t], scene);
    barrier(l, scene, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); turn(l, t, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}

/* The matrices of a view for the shaders: pixel of the view and stored depth -> the last frame's. */
static uint64_t matrices(const upm_motion* m, int v, float w, float h)
{
    const uint32_t at = (U.cb_at * UPM_VIEWS + (uint32_t)v) * CB_ONE; float o[4][4]; uint8_t* d = U.cb_map + at;
    for (int n = 0; n < UPM_NUMBERS; n++, d += 64) {
        const double (*c)[4] = m->clip[v][n], x = 2.0 / w, y = -2.0 / h;
        for (int j = 0; j < 4; j++) {                                      /* pixel -> clip in front, clip -> pixel * w behind */
            const double a[4] = { x * c[0][j], y * c[1][j], 2.0 * c[2][j], c[1][j] - c[0][j] - c[2][j] + c[3][j] };
            for (int i = 0; i < 4; i++) o[i][j] = (float)a[i];
        }
        for (int i = 0; i < 4; i++) { const float q = o[i][3]; o[i][0] = (o[i][0] + q) * w * 0.5f; o[i][1] = (q - o[i][1]) * h * 0.5f; o[i][2] = (o[i][2] + q) * 0.5f; }
        memcpy(d, o, 64);
    }
    uint32_t of[UPM_NUMBERS]; for (int n = 0; n < UPM_NUMBERS; n++) of[n] = m->of[n];
    memcpy(d, of, sizeof of);
    return ID3D12Resource_GetGPUVirtualAddress(U.cb) + at;
}

/* How far the camera went and turned since the last frame. */
static int jumped(const upm_view* a, const upm_view* b, float step)
{
    double s = 0, t = 0; for (int i = 0; i < 3; i++) { const double d = a->eye[i] - b->eye[i]; s += d * d; for (int j = 0; j < 3; j++) t += a->axes[i][j] * b->axes[i][j]; }
    return (t - 1.0) * 0.5 < 0.5 || sqrt(s) > 40.0 + 600.0 * step;         /* 60 degrees */
}
static float title_float(uint32_t ea) { const uint8_t* p = U.h.mem + ea; const uint32_t v = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; float f; memcpy(&f, &v, 4); return f; }

/* The sums of the test: this frame's onto their way, and those of three frames ago (that frame is done by now) into the log. */
static void tally(ID3D12GraphicsCommandList* l, uint32_t frame)
{
    const uint32_t i = U.n_back & 3u, r = (U.n_back + 1u) & 3u;
    barrier(l, U.sums, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE);
    ID3D12GraphicsCommandList_CopyResource(l, U.back[i], U.sums);
    barrier(l, U.sums, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    U.meta[i].frame = frame; memcpy(U.meta[i].of, U.mo.of, sizeof U.mo.of); U.n_back++;
    if (U.n_back < 4u) return;
    const uint32_t* s = NULL; const D3D12_RANGE all = { 0, TALLY }, none = { 0, 0 };
    if (FAILED(ID3D12Resource_Map(U.back[r], 0, &all, (void**)&s)) || !s) return;
    tally_t g[G_N] = { { 0 } };
    for (int n = 0; n < UPM_NUMBERS; n++) {
        tally_t t = { 0 };
        for (int p = 0; p < PLACES; p++, s += 16) {
            t.n += s[0]; t.hidden += s[1]; t.len += ((double)s[15] * 4294967296.0 + s[14]) / 16.0;
            for (int e = 0; e < 4; e++) { t.e[e] += ((double)s[3 + e * 2] * 4294967296.0 + s[2 + e * 2]) / 16.0; t.over[e] += s[10 + e]; }
        }
        if (!t.n && !t.hidden) continue;
        const int of = U.meta[r].of[n], k = of == n ? (n < 2 ? G_LEVEL : G_OBJECT) : of > 1 ? G_OWN_ON : G_OWN;
        for (int d = 0; d < (int)(sizeof t / sizeof(double)); d++) ((double*)&g[k])[d] += ((const double*)&t)[d];
        if (U.test > 2) fprintf(stderr, "[upscale-number] %u: %3d of %3d: %8.0f px, hidden %5.1f %%, way %7.2f px, off by none %6.2f camera %6.2f object %6.2f given %6.2f\n", U.meta[r].frame, n, of, t.n + t.hidden,
                                 100.0 * t.hidden / (t.n + t.hidden), t.len / fmax(t.n, 1), t.e[0] / fmax(t.n, 1), t.e[1] / fmax(t.n, 1), t.e[2] / fmax(t.n, 1), t.e[3] / fmax(t.n, 1));
    }
    ID3D12Resource_Unmap(U.back[r], 0, &none);
    for (int k = 0; k < G_N; k++) for (int d = 0; d < (int)(sizeof g[k] / sizeof(double)); d++) ((double*)&U.sum[k])[d] += ((const double*)&g[k])[d];
    if (++U.n_sum < (U.test > 1 ? 1 : 60)) return;
    static const char* const name[G_N] = { "world", "objects", "ours on objects", "ours in the world" };
    for (int k = 0; k < G_N; k++) {
        const tally_t* t = &U.sum[k]; const double n = fmax(t->n, 1), a = t->n + t->hidden; if (!a) continue;
        fprintf(stderr, "[upscale-test] %u: %-17s %9.0f px a frame, hidden %5.2f %%, way %7.2f px | off by, 0..255: none %6.3f camera %6.3f object %6.3f given %6.3f | off by more than 8, %%: %6.2f %6.2f %6.2f %6.2f\n", U.meta[r].frame, name[k],
                a / U.n_sum, 100.0 * t->hidden / a, t->len / n, t->e[0] / n, t->e[1] / n, t->e[2] / n, t->e[3] / n, 100.0 * t->over[0] / n, 100.0 * t->over[1] / n, 100.0 * t->over[2] / n, 100.0 * t->over[3] / n);
    }
    memset(U.sum, 0, sizeof U.sum); U.n_sum = 0;
}
static int tally_ready(ID3D12GraphicsCommandList* l)
{
    if (!U.sums) {
        U.sums = buffer(TALLY, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS); U.zero = buffer(TALLY, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE);
        int ok = U.sums && U.zero; for (int i = 0; i < 4; i++) ok = (U.back[i] = buffer(TALLY, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE)) && ok;
        void* m = NULL; const D3D12_RANGE none = { 0, 0 }; if (ok && SUCCEEDED(ID3D12Resource_Map(U.zero, 0, &none, &m)) && m) { memset(m, 0, TALLY); ID3D12Resource_Unmap(U.zero, 0, NULL); } else { U.test = 0; return 0; }
    }
    ID3D12GraphicsCommandList_CopyResource(l, U.sums, U.zero);
    barrier(l, U.sums, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    return 1;
}

/* What a library gets has to be light: a value that is no number, one without end, one below 0 or one thousands of times brighter than white stays in its memory of the last pictures and grows to a patch there, and whatever works
 * on its picture afterwards (it may measure the whole picture's brightness) makes a flash of it. So the scene is copied with those put right (ps_clean); CLEAN_MOST: after the exposure; the title's tone curve is white from there on, so nobody sees it on the screen.
 * LD_UPS_METER_TEST=1: how many there were, and where, a line whenever there are some; and which places of 64 pixels were white for one or two pictures only. */
#define CLEAN_MOST 16.0f
enum { METER_X = 64, METER_Y = 36, METER = 64 + METER_X * METER_Y * 4 };
static struct { int on; ID3D12Resource *sum, *zero, *back[4]; uint32_t n, no[4]; uint32_t w[5][METER_X * METER_Y], f[5]; } g_meter = { .on = -1 };
static int meter_begin(ID3D12GraphicsCommandList* l)
{
    if (g_meter.on < 0) { const char* e = getenv("LD_UPS_METER_TEST"); g_meter.on = e && atoi(e); } if (!g_meter.on) return 0;
    if (!g_meter.sum) {
        g_meter.sum = buffer(METER, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS); g_meter.zero = buffer(METER, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ, D3D12_RESOURCE_FLAG_NONE);
        int ok = g_meter.sum && g_meter.zero; for (int i = 0; i < 4; i++) ok = (g_meter.back[i] = buffer(METER, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_FLAG_NONE)) && ok;
        void* m = NULL; const D3D12_RANGE none = { 0, 0 }; if (!ok || FAILED(ID3D12Resource_Map(g_meter.zero, 0, &none, &m)) || !m) { g_meter.on = 0; return 0; } memset(m, 0, METER); ID3D12Resource_Unmap(g_meter.zero, 0, NULL);
    }
    ID3D12GraphicsCommandList_CopyResource(l, g_meter.sum, g_meter.zero); barrier(l, g_meter.sum, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_UNORDERED_ACCESS); return 1;
}
static void meter_end(ID3D12GraphicsCommandList* l, uint32_t frame)
{
    const uint32_t i = g_meter.n & 3u, r = (g_meter.n + 1u) & 3u; barrier(l, g_meter.sum, D3D12_RESOURCE_STATE_UNORDERED_ACCESS, D3D12_RESOURCE_STATE_COPY_SOURCE); ID3D12GraphicsCommandList_CopyResource(l, g_meter.back[i], g_meter.sum);
    barrier(l, g_meter.sum, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COPY_DEST); g_meter.no[i] = frame; if (++g_meter.n < 4u) return;
    const uint32_t* s = NULL; const D3D12_RANGE all = { 0, METER }, none = { 0, 0 }; if (FAILED(ID3D12Resource_Map(g_meter.back[r], 0, &all, (void**)&s)) || !s) return; const uint32_t no = g_meter.no[r]; float top; memcpy(&top, &s[6], 4);
    static uint32_t said; static uint64_t sum[6]; static float most; static uint32_t frames; for (int k = 0; k < 6; k++) sum[k] += s[k]; if (top > most) most = top; frames++;
    if ((s[0] || s[1] > 200u || s[5]) && said < 4000u) { said++; fprintf(stderr, "[meter] %u: no number %u (%u,%u), below 0 %u (%u,%u), over 16 %u, 64 %u, 256 %u, 1000 %u (%u,%u), most %.1f, exposure %.2f\n", no, s[0], s[7] & 0xFFFFu, s[7] >> 16, s[1], s[8] & 0xFFFFu, s[8] >> 16, s[2], s[3], s[4], s[5], s[9] & 0xFFFFu, s[9] >> 16, top, U.expo); }
    if (frames == 300u) { fprintf(stderr, "[meter] 300 frames to %u: no number %llu, below 0 %llu, over 16 %llu, 64 %llu, 256 %llu, 1000 %llu, most %.1f, exposure %.2f\n", no, sum[0], sum[1], sum[2], sum[3], sum[4], sum[5], most, U.expo); memset(sum, 0, sizeof sum); most = 0; frames = 0; }
    memmove(g_meter.w[0], g_meter.w[1], sizeof g_meter.w - sizeof g_meter.w[0]); memmove(g_meter.f, g_meter.f + 1, sizeof g_meter.f - sizeof g_meter.f[0]); memcpy(g_meter.w[4], s + 16, sizeof g_meter.w[4]); g_meter.f[4] = no; ID3D12Resource_Unmap(g_meter.back[r], 0, &none);
    int n = 0, at = 0; uint32_t best = 0; for (int k = 0; k < METER_X * METER_Y; k++) { const uint32_t v = g_meter.w[2][k], a = g_meter.w[1][k], b = g_meter.w[3][k], c = g_meter.w[0][k], d = g_meter.w[4][k]; const uint32_t o = a > b ? a : b, p = c > d ? c : d, q = o < p ? o : p; if (v > q + 400u) { n++; if (v - q > best) { best = v - q; at = k; } } }
    if (n >= 3) fprintf(stderr, "[meter-flash] %u: %d places white for one or two pictures, most at %d,%d: %u %u %u %u %u\n", g_meter.f[2], n, at % METER_X * 64, at / METER_X * 64, g_meter.w[0][at], g_meter.w[1][at], g_meter.w[2][at], g_meter.w[3][at], g_meter.w[4][at]);
}

void ups_exposure(float e) { U.expo = e > 0.0f ? e : 1.0f; }
int ups_smooth(void) { return U.smooth; }

/* The library's turn: the scene in linear light with its particles, before exposure, glow and tone curve; no HUD in it. */
static ID3D12Resource* library(ID3D12GraphicsCommandList* l, ID3D12Resource* light, ID3D12Resource* depth, const upm_view* v, int reset)
{
    enum { PS = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, CS = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE };
    if (U.expo_in != U.expo) {
        const float e[4] = { U.expo, 0, 0, 0 }; turn(l, T_EXPO, D3D12_RESOURCE_STATE_RENDER_TARGET); ID3D12GraphicsCommandList_ClearRenderTargetView(l, rtv_of(T_EXPO), e, 0, NULL); U.expo_in = U.expo;
    }
    if (target(T_CLEAN)) {
        const D3D12_RECT whole = { 0, 0, (LONG)U.w, (LONG)U.hh }; ID3D12Resource* const in[IN_N] = { [0] = light }; float k[48]; constants(k, &whole); const int meter = meter_begin(l); k[16] = CLEAN_MOST / U.expo; k[17] = (float)meter; k[18] = U.expo;
        U.h.mark(0xE0000025u); g_sums = meter ? METER : TALLY; onto(l, P_CLEAN, T_CLEAN, &whole, in, meter ? g_meter.sum : NULL, k, 0); g_sums = TALLY; if (meter) meter_end(l, U.table[U.t].frame); light = U.tex[T_CLEAN];
    }
    LARGE_INTEGER now; QueryPerformanceCounter(&now); float ms = U.t_call.QuadPart ? (float)((double)(now.QuadPart - U.t_call.QuadPart) * 1e3 / (double)U.hz.QuadPart) : 16.7f; U.t_call = now;
    up_frame f; memset(&f, 0, sizeof f);
    f.color = light; f.depth = depth; f.motion = U.tex[T_MOT]; f.exposure = U.tex[T_EXPO]; f.out = U.tex[T_LIB]; if (U.own_cover) { f.reactive = U.tex[T_COVER]; turn(l, T_COVER, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE); }
    f.rw = U.w; f.rh = U.hh; f.ow = U.ow; f.oh = U.ohh; f.jx = U.jx; f.jy = U.jy; f.mvx = f.mvy = 1.0f; f.expo = U.expo;
    f.dt_ms = ms < 1.0f ? 1.0f : ms > 200.0f ? 200.0f : ms; f.znear = v->znear; f.zfar = v->zfar; f.fovy = v->fovy * 0.01745329252f; f.reset = reset || U.fresh; U.fresh = 0;
    barrier(l, light, PS, CS); barrier(l, depth, PS, CS); turn(l, T_MOT, CS); turn(l, T_EXPO, CS); turn(l, T_LIB, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    const upl_host lh = { U.h.dev, U.h.queue, U.h.drain, U.h.call }; upl_draw(&lh, &f); U.h.unbind();
    barrier(l, light, CS, PS); barrier(l, depth, CS, PS); turn(l, T_MOT, PS); turn(l, T_LIB, PS); if (U.own_cover) turn(l, T_COVER, PS);
    U.shown = 1; return U.tex[T_LIB];
}

ID3D12Resource* ups_picture(ID3D12GraphicsCommandList* l, ID3D12Resource* light, ID3D12Resource* depth)
{
    const int asked = U.asks; LARGE_INTEGER c0, c1; QueryPerformanceCounter(&c0);
    void (*const more)(ID3D12GraphicsCommandList*, D3D12_CPU_DESCRIPTOR_HANDLE, D3D12_CPU_DESCRIPTOR_HANDLE) = g_more; g_more = NULL;
    U.phase = PH_AFTER; g_ups_scene = 0; U.asks = 0; U.scene_z = depth;
    upm_table *now = &U.table[U.t ^ 1], *old = &U.table[U.t];
    const int found = U.have_argument && depth ? upm_table_read(now, U.h.mem, U.argument + 1u) : 0; U.have_argument = 0;
    if (found != 1) { U.no_table++; U.torn += found < 0; }
    int same = found == 1 && now->views == old->views; for (int v = 0; same && v < now->views; v++) same = !memcmp(&now->v[v].x, &old->v[v].x, 4 * sizeof(float));
    for (int i = 2; i > 0; i--) U.step[i] = U.step[i - 1];
    { const float d = title_float(TM_STEP_A) * title_float(TM_STEP_B); U.step[0] = d > 0.0f && d < 0.5f ? d : 0.0f; }
    const float step = fmaxf(U.step[0], fmaxf(U.step[1], U.step[2]));
    const D3D12_RECT whole = { 0, 0, (LONG)U.w, (LONG)U.hh }; float k[48];

    if (!asked || !same) {
        U.gap++; U.have_table = 0; U.have_pic = 0; U.n_mean = 0;
        if (found == 1) {                                                   /* the first one: from here on it is known where everything was */
            if (U.gap > 1) upm_forget(U.m);
            U.t ^= 1; U.have_table = 1; for (int v = 0; v < now->views; v++) memcpy(U.last[v], now->v[v].now, sizeof U.last[v]);
        }
        U.fresh |= U.gap > 1;
        if (!asked && U.q == U.oq) return NULL;
        const D3D12_RECT all = { 0, 0, (LONG)U.ow, (LONG)U.ohh }; if (!asked) { U.jx = U.jy = 0.0f; if (!target(T_OUT)) return NULL; }
        constants(k, &whole); ID3D12Resource* const in[IN_N] = { [0] = light };                                 /* no motion, but the jitter has to go */
        U.h.mark(0xE0000023u); onto(l, P_PLACE, T_OUT, &all, in, NULL, k, 0);
        return U.tex[T_OUT];
    }
    const int rest = upm_table_rest(now, old); int reset = U.gap > 1; float hw[UPM_VIEWS] = { 0 }, hh[UPM_VIEWS] = { 0 };
    for (int v = 0; v < now->views; v++) {
        U.cuts += now->v[v].cut != 0; reset |= now->v[v].cut || jumped(&now->v[v], &old->v[v], step);
        hw[v] = now->v[v].w * across(U.q) * 0.5f; hh[v] = now->v[v].h * (float)U.q * 0.125f;
    }
    U.resets += reset != 0; U.gap = 0; U.ran++;
    { const int seen = upm_seen(U.m); U.tops[U.n_top++ % TOP_FRAMES] = (uint8_t)(seen > now->top ? seen : now->top); }
    upm_solve(U.m, &U.mo, now, (const double (*)[4][4])U.last, rest, fminf(3.0f + 900.0f * step, 40.0f), hw, hh, &U.count);
    if (U.count.numbers > U.most_own) U.most_own = U.count.numbers;
    U.refused += U.count.refused; U.clash += U.count.clash;
    if (U.test > 1) fprintf(stderr, "[upscale-own] %u: %d draws noted, %d move on their own (%.1f px at most), %d numbers of ours, %d draws are new, %d got no number, %d clashes; %d views, step %.1f ms%s%s\n", now->frame, U.count.notes, U.count.moving, (double)U.count.worst_px,
                            U.count.numbers, U.count.fresh, U.count.refused, U.count.clash, now->views, (double)step * 1e3, rest ? ", at rest" : "", reset ? ", cut" : "");
    int still = rest || !now->moved; for (int v = 0; v < now->views; v++) still = still && !memcmp(now->v[v].now, U.last[v], sizeof U.last[v]);

    U.t ^= 1; U.cb_at = (U.cb_at + 1u) % FRAMES; now = &U.table[U.t]; uint64_t cb[UPM_VIEWS] = { 0 };
    for (int v = 0; v < now->views; v++) {
        const D3D12_RECT r = part(&now->v[v]); ID3D12Resource* const in[IN_N] = { [2] = depth, [4] = U.tex[T_NUM] };
        if (!U.numbered[v]) keep_numbers(l, depth, v);
        cb[v] = matrices(&U.mo, v, (float)(r.right - r.left), (float)(r.bottom - r.top));
        constants(k, &r); U.h.mark(0xE0000021u); onto(l, P_MOTION, T_MOT, &r, in, NULL, k, cb[v]);
        memcpy(U.last[v], now->v[v].now, sizeof U.last[v]);
    }
    if ((looks_back() || U.view) && target(T_Z0) && target(T_Z1) && U.tex[T_PIC1]) {
        const int p = U.pic ^ 1;                                            /* the picture of this frame is there already (ups_opaque) */
        U.h.mark(0xE0000024u);
        if (U.test && U.have_pic && target(T_ERR) && tally_ready(l)) {
            for (int v = 0; v < now->views; v++) {
                const D3D12_RECT r = part(&now->v[v]); ID3D12Resource* const in[IN_N] = { U.tex[T_PIC0 + p], U.tex[T_PIC0 + U.pic], depth, U.tex[T_Z0 + U.pic], U.tex[T_NUM], U.tex[T_MOT] };
                constants(k, &r); onto(l, P_TEST, T_ERR, &r, in, U.sums, k, cb[v]);
            }
            tally(l, now->frame);
        }
        ID3D12Resource* const in[IN_N] = { [2] = depth }; constants(k, &whole); onto(l, P_DEPTH, T_Z0 + p, &whole, in, NULL, k, 0);
    }

    if (!U.covered || (more && U.kind != UPS_TEST)) { static const float none[4] = { 0, 0, 0, 0 }; turn(l, T_COVER, D3D12_RESOURCE_STATE_RENDER_TARGET); ID3D12GraphicsCommandList_ClearRenderTargetView(l, rtv_of(T_COVER), none, 0, NULL); ups_cover_done(l); }
    if (more) { turn(l, T_MOT, D3D12_RESOURCE_STATE_RENDER_TARGET); turn(l, T_COVER, D3D12_RESOURCE_STATE_RENDER_TARGET); more(l, rtv_of(T_MOT), rtv_of(T_COVER)); turn(l, T_MOT, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); ups_cover_done(l); }
    U.own_cover = more != NULL;      /* then the cover holds nothing but what the renderer has drawn itself, and the libraries are given it */
    U.h.mark(0xE0000022u);
    if (U.kind != UPS_TEST) {
        ID3D12Resource* const o = library(l, light, depth, &now->v[0], reset);
        U.index++; QueryPerformanceCounter(&c1); U.us += (double)(c1.QuadPart - c0.QuadPart) * 1e6 / (double)U.hz.QuadPart; return o;
    }
    if (U.mean && still && !reset && target(T_SUM)) {                       /* the truth of a standing view: the mean of all its frames, in linear light */
        static const float none[4] = { 0, 0, 0, 0 }; ID3D12Resource* const in[IN_N] = { light }, *const sum[IN_N] = { U.tex[T_SUM] };
        if (!U.n_mean) { turn(l, T_SUM, D3D12_RESOURCE_STATE_RENDER_TARGET); ID3D12GraphicsCommandList_ClearRenderTargetView(l, rtv_of(T_SUM), none, 0, NULL); }
        constants(k, &whole); onto(l, P_ADD, T_SUM, &whole, in, NULL, k, 0); U.n_mean++;
        const D3D12_RECT all = { 0, 0, (LONG)U.ow, (LONG)U.ohh };
        k[4] = k[5] = 0.0f; k[12] = 1.0f / (float)U.n_mean; onto(l, P_PLACE, T_OUT, &all, sum, NULL, k, 0);
        if (U.n_mean == 64u) fprintf(stderr, "[upscale] mean of 64 frames at frame number %u\n", now->frame);
    } else {
        U.n_mean = 0;
        for (int v = 0; v < now->views; v++) { const D3D12_RECT r = part(&now->v[v]); ID3D12Resource* const in[IN_N] = { light }; const D3D12_RECT to = part_out(&now->v[v]); constants(k, &r); if (U.jitter == 2) k[4] = k[5] = 0.0f; onto(l, P_PLACE, T_OUT, &to, in, NULL, k, 0); }
    }
    U.index++;
    QueryPerformanceCounter(&c1); U.us += (double)(c1.QuadPart - c0.QuadPart) * 1e6 / (double)U.hz.QuadPart;
    return U.tex[T_OUT];
}

void ups_picture_done(ID3D12GraphicsCommandList* l, D3D12_CPU_DESCRIPTOR_HANDLE rtv, uint32_t w, uint32_t h)
{
    const int asked = U.phase == PH_AFTER && U.have_table && !U.gap && U.tex[T_Z1];      /* this frame has a motion */
    if (U.flat) { static const float grey[4] = { 0.25f, 0.25f, 0.25f, 0.0f }; ID3D12GraphicsCommandList_ClearRenderTargetView(l, rtv, grey, 0, NULL); }
    else if (U.view && asked && w == U.w && h == U.hh && (U.view < V_MOVED || U.have_pic)) {
        const upm_table* t = &U.table[U.t]; const int p = U.pic ^ 1; float k[48];
        for (int v = 0; v < t->views; v++) {
            const D3D12_RECT r = part(&t->v[v]); ID3D12Resource* const in[IN_N] = { U.tex[T_PIC0 + p], U.tex[T_PIC0 + U.pic], U.tex[T_Z0 + p], U.tex[T_Z0 + U.pic], U.tex[T_NUM], U.tex[T_MOT], NULL, U.tex[T_COVER] };
            constants(k, &r); U.h.mark(0xE0000024u); pass(l, P_VIEW, rtv, &r, w, h, in, NULL, k, ID3D12Resource_GetGPUVirtualAddress(U.cb) + (U.cb_at * UPM_VIEWS + (uint32_t)v) * CB_ONE);
        }
    }
    if (asked && U.tex[T_PIC1]) { U.pic ^= 1; U.have_pic = 1; }
    U.lx = U.jx; U.ly = U.jy; U.jx = U.jy = 0.0f;
}
void ups_scene_over(void) { U.phase = PH_AFTER; g_ups_scene = 0; U.asks = 0; }
#endif
