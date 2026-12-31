// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#ifndef RSX_HDR_H
#define RSX_HDR_H
/* HDR: the last step to the window while that shows an HDR picture. Included once, by rsx_live_draw.c, whose own data it works
 * on. Nothing in here runs, and nothing it needs is made, while the window's picture is SDR.
 *
 * The title's tone curve presses the light of its scene (up to 30 times white) into a picture of 0..1. That picture stays as it
 * is, and so does everything drawn over it; the finishing pass (ps_final, compiled a second time with HDR) only writes down
 * beside it, in a picture of its own, how much light the curve and the clip at 1 took away. The last pass puts the two together
 * and turns them into nits:
 *
 *   nits = WHITE * ( what lies over the scene + the scene * MIDDLE TONES + the light taken away * HIGHLIGHTS )
 *
 * The title's HUD and menus are told from the scene by the picture's alpha: the finishing pass leaves 0 in it, and every draw
 * over it adds its cover. So a white letter is WHITE, whatever burns behind it. A picture without such light (films, the
 * front end, EFFECTS = ORIGINAL) is shown as it is, its white at WHITE.
 *
 * At the end a soft limit at the screen's own peak, on the brightest of r, g and b and for all three alike: a flame that
 * is too bright stays orange. (The usual way, each colour by itself, turns it white.)
 *
 *   LD_HDR=hdr10 | scrgb      asked for; the window's picture is HDR only while Windows shows its screen in HDR
 *   LD_HDR_PAPER=80..500      WHITE in nits (200)
 *   LD_HDR_PEAK=200..2000     in nits; not given: what the screen says of itself
 *   LD_HDR_DARK=-5..5         DARK PARTS (0)
 *   LD_HDR_MIDDLE=auto|-5..5  MIDDLE TONES in fifths of a stop (auto: a WHITE other than 200 moves the scene only half as far)
 *   LD_HDR_HIGHLIGHTS=0..150  percent (100)
 *   LD_HDR_COLOR=80..120      percent (100)
 *   LD_HDR_FORCE=1            for tests: an HDR picture on a screen that is not in HDR (it looks wrong there, its numbers are right)
 *   LD_HDR_READ=<x>,<y>;...   for tests: what stands in the window at these pixels, in nits, every 60 frames
 *               @<file>       when this file is there: the whole window in nits into <file>.pfm, then the file goes (a picture of an HDR window taken
 *                             through Windows is black on a screen that is not in HDR)
 */

#include <math.h>
static rsx_hdr_values g_hdr_v;                       /* asked for: by the environment, later by the options page */
static struct { int kind; float at[4]; } g_hdr_field;                           /* the options page's test field, see rsx_live_draw_hdr_field */
static struct {
    int force, failed;                               /* failed: something could not be made, SDR for the rest of the run */
    HMONITOR on, refused;                            /* the screen `screen` is about; one that did not take the picture */
    rsx_screen_hdr screen; IDXGIFactory1* fac;       /* the factory knows when screens have changed */
    ID3D12RootSignature* rs; ID3D12PipelineState *last[2][2], *alpha0;          /* last: the title's picture or our own (DEMO); HDR10, scRGB */
    ID3D12Resource* light; ID3D12DescriptorHeap* rtv; u32 w, h;                 /* what the curve took away */
    u32 at, sa, sb;                                  /* the frame it is of; that frame's picture is in surface sb or, with an effect of the title's over all of it, in sa */
    float low_y, low_x;                              /* two players: from this line on (a part of the height) the view was moved to the right by low_x */
    struct { u32 at; float m[4]; } of[MAX_SURFACES]; /* a display buffer whose picture came from there in frame `at`; m: its place -> the light's */
} g_hdr = { .at = ~0u };

static const char g_hdr_hlsl[] =
    /* r     the picture in its texture: x0 y0 x1 y1        win    the picture in the window: x y width height
     * m     a place in the title's texture -> the same place in the light: times xy, plus zw
     * k     two players: from this line of the light on, this much further left | there is light | t0: 0 = laid out like t1, 1 = as large as win,
     *       2 = the same with smoothed edges
     * n     WHITE and PEAK in nits, MIDDLE TONES, HIGHLIGHTS                      a      DARK PARTS, COLOR, 1 HDR10 or 2 scRGB; left of this column of the window as without HDR
     * page  1 / the window's width and height, there is a page, the kind of its test field      field  where that is, in parts of the window */
    "cbuffer C : register(b0) { float4 r, win, m, k, n, a, page, field; };\n"
    "Texture2D t0 : register(t0); Texture2D t1 : register(t1); Texture2D t2 : register(t2); Texture2D t3 : register(t3); SamplerState s0 : register(s0);\n"
    "float4 vs(uint id : SV_VertexID) : SV_Position { float2 q = float2((id << 1) & 2, id & 2); return float4(q * float2(2, -2) + float2(-1, 1), 0, 1); }\n"
    "float3 dec(float3 c) { return c <= 0.04045 ? c / 12.92 : pow(max(c + 0.055, 0.0) / 1.055, 2.4); }\n"
    "float3 cod(float3 l) { return l <= 0.0031308 ? l * 12.92 : 1.055 * pow(max(l, 1e-9), 1.0 / 2.4) - 0.055; }\n"
    "float most(float3 c) { return max(c.r, max(c.g, c.b)); }\n"
    /* the scene as the player wants it; 1 = white. DARK PARTS bends only the lowest few percent */
    "float3 scene(float3 l) {\n"
    "    float q = most(l); l *= pow((q + 0.02) / max(q, 1e-5), a.x);\n"
    "    float y = dot(l, float3(0.2126, 0.7152, 0.0722)); return max(y + (l - y) * a.y, 0.0); }\n"
    "float4 none(float4 p : SV_Position) : SV_Target { return 0.0; }\n"
    /* DEMO: a picture with what HDR is about, for the last of the HDR steps when no match runs behind it: a burning barrel between
     * two street lamps at night. Its light, 1 = white; m.x = seconds */
    "#ifdef DEMO\n"
    "float rnd(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }\n"
    "float noise(float2 p) { float2 i = floor(p), f = p - i; f *= f * (3.0 - 2.0 * f); return lerp(lerp(rnd(i), rnd(i + float2(1, 0)), f.x), lerp(rnd(i + float2(0, 1)), rnd(i + 1.0), f.x), f.y); }\n"
    "float cloud(float2 p) { float s = 0.0, h = 0.5; [unroll] for (int i = 0; i < 5; i++) { s += h * noise(p); p = p * 2.03 + 17.3; h *= 0.5; } return s; }\n"
    "float3 lamp(float2 p, float side, float3 c) {\n"      /* its head, the glow around it, its pool on the ground */
    "    float2 d = p - float2(side * 0.70, 0.50); float r = length(d * float2(1.0, 1.8)), g = dot(d + float2(0.0, 0.62), (d + float2(0.0, 0.62)) * float2(1.0, 14.0));\n"
    "    return p.y < 0.0 ? c * 0.09 / (1.0 + 16.0 * g) : c * (7.0 * smoothstep(0.034, 0.024, r) + 0.0007 / (r * r + 0.0018) + 0.0035 / (r + 0.12)); }\n"
    "float3 demo(float2 q) {\n"
    "    float2 p = float2((q.x - 0.5) * win.z / win.w, 0.76 - q.y), f = p - float2(0.0, 0.22); float t = m.x, flick = 0.85 + 0.3 * noise(float2(t * 7.0, 1.0)); float3 fire = float3(1.0, 0.36, 0.08) * flick, l;\n"
    "    if (p.y > 0.0) {\n"
    "        l = lerp(float3(0.034, 0.015, 0.013), float3(0.0016, 0.0024, 0.0065), saturate(p.y * 2.2)) * (0.6 + 0.8 * cloud(p * float2(1.6, 5.0) + 3.0));\n"
    "        float2 c = floor(float2(p.x * 13.0, 0.0)); float high = 0.05 + 0.15 * rnd(c + 5.0);\n"      /* a town, some windows lit */
    "        if (p.y < high) { float2 w = float2(p.x * 13.0 * 5.0, p.y * 62.0), i = floor(w), k = frac(w); l = 0.0022 + (rnd(i + 9.0) > 0.86 ? float3(1.0, 0.62, 0.28) * 0.55 * rnd(i) * step(0.25, k.x) * step(k.x, 0.75) * step(0.3, k.y) : 0.0); }\n"
    "    } else { float z = 0.10 / (0.012 - p.y); l = (0.45 + 1.1 * cloud(float2(p.x * z * 11.0, z * 9.0))) * (0.0035 + fire * 0.30 / (1.0 + 14.0 * dot(float2(p.x, p.y + 0.10), float2(p.x, p.y * 7.0 + 0.70)))); }\n"
    "    l += lamp(p, -1.0, float3(1.0, 0.46, 0.11)) + lamp(p, 1.0, float3(0.58, 0.78, 1.20)) + fire * 0.0075 / (0.035 + dot(f, f));\n"
    "    if (p.y > 0.0 && p.y < 0.485 && abs(abs(p.x) - 0.70) < 0.0055) l *= 0.12;\n"
    "    float h = (p.y - 0.055) / 0.56, n0 = cloud(float2(p.x * 4.5, p.y * 3.0 - t * 1.3)), n1 = cloud(float2(p.x * 10.0 + n0 * 2.5, p.y * 6.0 - t * 2.4));\n"
    "    if (h > 0.0 && h < 1.06) { float w = (0.085 + 0.075 * sin(min(h * 2.2, 1.6))) * pow(saturate(1.12 - h), 0.6) + 0.003;\n"
    "        float v = saturate(1.25 * (1.0 - abs(p.x + (n0 - 0.47) * 0.36 * h) / w) + 1.5 * (n1 - 0.46) - 0.45 * h) * saturate(5.0 * (1.05 - h)); l = l * (1.0 - 0.6 * saturate(v * 2.0)) + 5.0 * pow(v, 2.2) * float3(1.0, 0.40 * pow(v, 0.6), 0.10 * v * v); }\n"
    "    float2 b = float2(p.x / 0.105, (p.y + 0.045) / 0.105); if (abs(b.x) < 1.0 && abs(b.y) < 1.0) {\n"      /* the barrel: its lit rim, two ribs, holes with the fire in them */
    "        float rib = max(smoothstep(0.10, 0.03, abs(b.y - 0.33)), smoothstep(0.10, 0.03, abs(b.y + 0.33))), e = pow(abs(b.x), 5.0); float2 o = float2(frac(b.x * 1.5 + 0.5) - 0.5, (b.y + 0.02) * 1.5);\n"
    "        l = (0.35 + cloud(p * 34.0)) * (0.006 + fire * (0.16 * e + 0.05 * rib + 0.9 * smoothstep(0.90, 0.99, b.y))) + fire * 3.0 * smoothstep(0.17, 0.11, length(o)) * step(abs(b.x), 0.96); }\n"
    "    return l; }\n"
    "#endif\n"
    "float4 ps(float4 p : SV_Position) : SV_Target {\n"
    "    float3 l = 0.0; float2 q = (p.xy - win.xy) / win.zw; bool test = false;\n"
    "    if (all(q >= 0.0) && all(q < 1.0)) {\n"
    "#ifdef DEMO\n"
    "        float3 x = max(demo(q), 0.0); l = x < 0.5 ? x : 1.0 - 0.5 * exp(1.0 - 2.0 * x); if (p.x >= a.w) l = scene(l * n.z + (x - l) * n.w);\n"
    "#else\n"
    /* every pixel counts where the picture is shrunk (as in ps_down); smoothed edges get light that is smoothed alike */
    "        uint tw, th; t1.GetDimensions(tw, th); float2 uv = lerp(r.xy, r.zw, q), px = max((r.zw - r.xy) * float2(tw, th) / win.zw, k.w > 1.5 ? 2.0 : 0.0);\n"
    "        int2 c = (int2)clamp(ceil(px * 0.5), k.w > 1.5 ? 2.0 : 1.0, 8.0); float3 s = 0.0, x = 0.0; float cover = 0.0;\n"
    "        [loop] for (int j = 0; j < c.y; j++) [loop] for (int i = 0; i < c.x; i++) {\n"
    "            float2 u = uv + ((float2(i, j) + 0.5) / c - 0.5) * px / float2(tw, th), e = u * m.xy + m.zw; if (e.y >= k.x) e.x -= k.y;\n"
    "            s += t0.SampleLevel(s0, k.w > 0.0 ? q : u, 0).rgb; cover += t1.SampleLevel(s0, u, 0).a;\n"
    "            if (all(abs(e - 0.5) < 0.5)) x += t2.SampleLevel(s0, e, 0).rgb; }\n"
    "        s /= c.x * c.y; x /= c.x * c.y; l = dec(s); if (k.z > 0.0 && p.x >= a.w) l = lerp(scene(l * n.z + x * n.w), l, saturate(cover / (c.x * c.y)));\n"
    "#endif\n"
    "    }\n"
    /* the page lies over it as it does in SDR: in the picture's own encoding, not in nits */
    "    if (page.z > 0.0) {\n"
    "        float2 w = p.xy * page.xy, f = (w - field.xy) / max(field.zw - field.xy, 1e-6), o = page.w == 0.0 ? w * field.zw - field.xy : w; float4 c = all(o == saturate(o)) ? t3.SampleLevel(s0, o, 0) : 0.0;\n"
    "        if (page.w == 0.0 || any(f < 0.0) || any(f >= 1.0)) l = dec(c.rgb + cod(l) * (1.0 - c.a));\n"
    "        else if (page.w == 1.0) l = scene(dec(c.rgb) * n.z);\n"
    "        else { l = lerp(10000.0, n.y, c.a) / n.x; test = true; }\n"
    "    }\n"
    "    l *= n.x; float q0 = most(l), q1 = min(max(0.75 * n.y, n.x), 0.999 * n.y);\n"
    "    if (!test && q0 > q1) l *= (q1 + (n.y - q1) * (1.0 - exp((q1 - q0) / (n.y - q1)))) / q0;\n"
    "    if (a.z > 1.5) return float4(l / 80.0, 1.0);\n"
    "    float3 y = pow(saturate(mul(float3x3(0.6274, 0.3293, 0.0433, 0.0691, 0.9195, 0.0114, 0.0164, 0.0880, 0.8956), l) / 10000.0), 0.1593017578125);\n"
    "    return float4(pow((0.8359375 + 18.8515625 * y) / (1.0 + 18.6875 * y), 78.84375), 1.0);\n"
    "}\n";

static const D3D_SHADER_MACRO g_hdr_demo[] = { { "DEMO", "1" }, { NULL, NULL } };
/* This file's own shaders by number, for ld_own_shader: compiled ahead of time, so that the first HDR picture does not wait for them. */
static HRESULT ld_hdr_shader(int i, ID3DBlob** out, ID3DBlob** err)
{
    static const char* const entry[LD_HDR_SHADERS] = { "vs", "ps", "none", "vs", "ps" };
    return ld_compile(g_hdr_hlsl, sizeof g_hdr_hlsl - 1u, "hdr", i < 3 ? NULL : g_hdr_demo, NULL, entry[i], entry[i][0] == 'v' ? "vs_5_0" : "ps_5_0", 0, 0, out, err);
}
static ID3D12PipelineState* ld_hdr_pso(ID3D12RootSignature* rs, const char* hlsl, size_t n, const D3D_SHADER_MACRO* m, const char* entry, DXGI_FORMAT f0, DXGI_FORMAT f1, UINT8 mask)
{
    ID3DBlob *vs = NULL, *ps = NULL, *err = NULL; ID3D12PipelineState* pso = NULL;
    if (SUCCEEDED(ld_compile(hlsl, n, "hdr", m, NULL, "vs", "vs_5_0", 0, 0, &vs, &err)) && SUCCEEDED(ld_compile(hlsl, n, "hdr", m, NULL, entry, "ps_5_0", 0, 0, &ps, &err))) {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC pd = {0};
        pd.pRootSignature = rs; pd.SampleMask = 0xFFFFFFFFu; pd.SampleDesc.Count = 1; pd.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        pd.VS.pShaderBytecode = vs->lpVtbl->GetBufferPointer(vs); pd.VS.BytecodeLength = vs->lpVtbl->GetBufferSize(vs);
        pd.PS.pShaderBytecode = ps->lpVtbl->GetBufferPointer(ps); pd.PS.BytecodeLength = ps->lpVtbl->GetBufferSize(ps);
        pd.BlendState.RenderTarget[0].RenderTargetWriteMask = mask;       /* for both targets: the blend is not independent */
        pd.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; pd.RasterizerState.CullMode = D3D12_CULL_MODE_NONE; pd.RasterizerState.DepthClipEnable = TRUE;
        pd.NumRenderTargets = f1 != DXGI_FORMAT_UNKNOWN ? 2u : 1u; pd.RTVFormats[0] = f0; pd.RTVFormats[1] = f1;
        const HRESULT hr = g.dev->lpVtbl->CreateGraphicsPipelineState(g.dev, &pd, &IID_ID3D12PipelineState, (void**)&pso);
        if (FAILED(hr)) { pso = NULL; fprintf(stderr, "[hdr] no pipeline for %s: 0x%08lX\n", entry, (unsigned long)hr); }
    } else fprintf(stderr, "[hdr] %s: %s\n", entry, err ? (const char*)err->lpVtbl->GetBufferPointer(err) : "?");
    if (vs) vs->lpVtbl->Release(vs); if (ps) ps->lpVtbl->Release(ps); if (err) err->lpVtbl->Release(err);
    return pso;
}
static int ld_hdr_root_sig(void)
{
    if (g_hdr.rs) return 1;
    D3D12_DESCRIPTOR_RANGE range = {0}; range.RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV; range.NumDescriptors = 4;
    D3D12_ROOT_PARAMETER p[2] = {0};
    ld_numbers_param(&p[0], 0, 32, D3D12_SHADER_VISIBILITY_PIXEL);
    p[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE; p[1].DescriptorTable.NumDescriptorRanges = 1; p[1].DescriptorTable.pDescriptorRanges = &range;
    p[1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    D3D12_STATIC_SAMPLER_DESC smp = {0}; smp.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR; smp.AddressU = smp.AddressV = smp.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
    smp.MaxLOD = D3D12_FLOAT32_MAX; smp.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
    const D3D12_ROOT_SIGNATURE_DESC rsd = { 2, p, 1, &smp, 0 };
    ID3DBlob *sig = NULL, *err = NULL;
    if (SUCCEEDED(D3D12SerializeRootSignature(&rsd, D3D_ROOT_SIGNATURE_VERSION_1, &sig, &err)) &&
        FAILED(g.dev->lpVtbl->CreateRootSignature(g.dev, 0, sig->lpVtbl->GetBufferPointer(sig), sig->lpVtbl->GetBufferSize(sig), &IID_ID3D12RootSignature, (void**)&g_hdr.rs))) g_hdr.rs = NULL;
    if (sig) sig->lpVtbl->Release(sig); if (err) err->lpVtbl->Release(err);
    return g_hdr.rs != NULL;
}
static void ld_hdr_triangle(ID3D12PipelineState* pso, const float k[32], D3D12_GPU_DESCRIPTOR_HANDLE table, D3D12_CPU_DESCRIPTOR_HANDLE rtv, u32 w, u32 h, const D3D12_RECT* part)
{
    ID3D12DescriptorHeap* heaps[] = { g.srv_heap, g.smp_heap };
    const D3D12_VIEWPORT vp = { 0.0f, 0.0f, (float)w, (float)h, 0.0f, 1.0f }; const D3D12_RECT all = { 0, 0, (LONG)w, (LONG)h }, sc = part ? *part : all;
    g.list->lpVtbl->OMSetRenderTargets(g.list, 1, &rtv, FALSE, NULL);
    g.list->lpVtbl->SetDescriptorHeaps(g.list, 2, heaps); g.list->lpVtbl->SetPipelineState(g.list, pso); g.list->lpVtbl->SetGraphicsRootSignature(g.list, g_hdr.rs);
    const int told = ld_numbers_set(0, k, 32); g.list->lpVtbl->SetGraphicsRootDescriptorTable(g.list, 1, table);
    g.list->lpVtbl->RSSetViewports(g.list, 1, &vp); g.list->lpVtbl->RSSetScissorRects(g.list, 1, &sc);
    g.list->lpVtbl->IASetPrimitiveTopology(g.list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST); if (told) g.list->lpVtbl->DrawInstanced(g.list, 3, 1, 0, 0);
}

/* ---- the light the curve takes away ---- */

/* From where the curve reaches 0.6 it is to go on straight, with the slope it has there: c[20] = that light, c[21] = the slope.
 * The curve is c[6] * ((A x + CB) x + DE) / ((A x + B) x + DF) - c[5]), c[0..4] = A, B, CB, DE, DF. */
static void ld_hdr_curve(float c[48])
{
    const double A = c[0], B = c[1], CB = c[2], DE = c[3], DF = c[4], u = 0.6 / c[6] + c[5];
    const double p = A * (1.0 - u), q = CB - u * B, r = DE - u * DF, d = q * q - 4.0 * p * r;
    double x = 1e9, s = 0.0;                         /* a curve that never gets there is followed to its end */
    if (p > 0.0 && d >= 0.0) {
        x = (sqrt(d) - q) / (2.0 * p);
        const double n = (A * x + CB) * x + DE, m = (A * x + B) * x + DF;
        s = ((2.0 * A * x + CB) * m - n * (2.0 * A * x + B)) / (m * m) * c[6];
    }
    c[20] = (float)x; c[21] = (float)s;
}
/* Before the finishing pass draws into surface sb (sa: the title's other colour picture; c: a row for each of its nv views): 1 = it writes the light down too. */
static int ld_hdr_light_begin(u32 sa, u32 sb, float (*c)[48], u32 nv)
{
    const surface_t* b = &g.surfaces[sb]; const u32 w = LD_PXA(b->w, LD_SQ(b)), h = LD_PX(b->h, LD_SQ(b));
    g_hdr.at = ~0u;
    if (g_hdr.failed) return 0;
    if (!tmfx.pso[TMFX_FINAL_HDR]) {
        ld_tm_macros all; const D3D_SHADER_MACRO* const m = ld_tm_macros_fill(&all, 1);
        tmfx.pso[TMFX_FINAL_HDR] = ld_hdr_pso(tmfx.rs, g_tmfx_hlsl, sizeof g_tmfx_hlsl - 1u, m, "ps_final", b->fmt, DXGI_FORMAT_R11G11B10_FLOAT, D3D12_COLOR_WRITE_ENABLE_ALL);
        if (!tmfx.pso[TMFX_FINAL_HDR]) { g_hdr.failed = 1; return 0; }
    }
    if (!g_hdr.light || g_hdr.w != w || g_hdr.h != h) {
        D3D12_DESCRIPTOR_HEAP_DESC hd = {0}; hd.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV; hd.NumDescriptors = 1;
        if (!g_hdr.rtv && FAILED(g.dev->lpVtbl->CreateDescriptorHeap(g.dev, &hd, &IID_ID3D12DescriptorHeap, (void**)&g_hdr.rtv))) { g_hdr.rtv = NULL; g_hdr.failed = 1; return 0; }
        if (g_hdr.light) retire_texture(g_hdr.light);
        D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        D3D12_RESOURCE_DESC rd = {0}; rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; rd.Width = w; rd.Height = h; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
        rd.Format = DXGI_FORMAT_R11G11B10_FLOAT; rd.SampleDesc.Count = 1; rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        if (FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, NULL, &IID_ID3D12Resource, (void**)&g_hdr.light))) {
            g_hdr.light = NULL; g_hdr.failed = 1; return 0; }
        g_hdr.w = w; g_hdr.h = h; srv_write(SRV_HDR_LIGHT, g_hdr.light);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv; g_hdr.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_hdr.rtv, &rtv);
        ld_replay_drain();                           /* a recorded draw may still name the old view */
        g.dev->lpVtbl->CreateRenderTargetView(g.dev, g_hdr.light, NULL, rtv);
    }
    g_hdr.rtv->lpVtbl->GetCPUDescriptorHandleForHeapStart(g_hdr.rtv, &tmfx.rtv2);
    tmfx_state(g_hdr.light, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
    for (u32 v = 0; v < nv; v++) ld_hdr_curve(c[v]);
    if (nv > 1u) { static const float none[4] = { 0.0f, 0.0f, 0.0f, 0.0f }; g.list->lpVtbl->ClearRenderTargetView(g.list, tmfx.rtv2, none, 0, NULL); }   /* two views leave a strip beside them that nothing draws */
    g_hdr.at = g_ld_frames; g_hdr.sa = sa; g_hdr.sb = sb; g_hdr.low_y = 2.0f; g_hdr.low_x = 0.0f;
    return 1;
}
static void ld_hdr_light_end(void)
{
    tmfx.rtv2.ptr = 0; tmfx_state(g_hdr.light, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
}
/* The title's own effects over the whole picture (a shock wave, under water) go from surface sb into sa without their alpha,
 * and what is then drawn over sa adds its cover to what stands there: the alpha of the scene. It has to begin at 0 like sb's. */
static void ld_hdr_alpha0(void)
{
    if (g_hdr.at != g_ld_frames) return;
    const surface_t* s = &g.surfaces[g_hdr.sa];
    if (!g_hdr.alpha0 && (!ld_hdr_root_sig() || !(g_hdr.alpha0 = ld_hdr_pso(g_hdr.rs, g_hdr_hlsl, sizeof g_hdr_hlsl - 1u, NULL, "none", s->fmt, DXGI_FORMAT_UNKNOWN, D3D12_COLOR_WRITE_ENABLE_ALPHA)))) { g_hdr.failed = 1; return; }
    static const float none[32] = { 0.0f }; const D3D12_GPU_DESCRIPTOR_HANDLE table = srv_table_white(); if (!table.ptr || !ld_numbers_ready()) return;      /* its shader asks for neither */
    g_ld_bind_epoch++;
    if (g_gp.on > 0) ld_gp_mark(0xE00000FEu);
    ld_hdr_triangle(g_hdr.alpha0, none, table, rtv_handle(LD_SWAP_BUFFERS + g_hdr.sa), LD_PXA(s->w, LD_SQ(s)), LD_PX(s->h, LD_SQ(s)), NULL);
    ld_surface_note_write(g_hdr.sa, LD_SURFACE_WRITE_DRAW);
}
/* Two players: the lower view was moved inside the picture (ld_surface_move); the light stays where it was drawn. */
static void ld_hdr_moved(u32 sx, u32 sy, u32 dx, u32 dy)
{
    if (g_hdr.at != g_ld_frames) return;
    if (sy != dy) { g_hdr.at = ~0u; return; }
    const surface_t* b = &g.surfaces[g_hdr.sb]; g_hdr.low_y = (float)dy / (float)b->h; g_hdr.low_x = ((float)dx - (float)sx) / (float)b->w;
}
/* sx sy sw sh of surface si was drawn over dx dy dw dh of surface di: does the light go with it? */
static void ld_hdr_carried(u32 si, float sx, float sy, float sw, float sh, u32 di, u32 dx, u32 dy, u32 dw, u32 dh)
{
    g_hdr.of[di].at = ~0u;
    if (g_hdr.at != g_ld_frames || (si != g_hdr.sa && si != g_hdr.sb)) return;
    const surface_t *s = &g.surfaces[si], *d = &g.surfaces[di]; const float kx = sw / (float)dw, ky = sh / (float)dh; float* m = g_hdr.of[di].m;
    m[0] = kx * (float)d->w / (float)s->w; m[2] = (sx - (float)dx * kx) / (float)s->w;
    m[1] = ky * (float)d->h / (float)s->h; m[3] = (sy - (float)dy * ky) / (float)s->h;
    g_hdr.of[di].at = g_ld_frames;
}

/* ---- the last pass ---- */

static float ld_hdr_peak(void)
{
    const float p = g_hdr_v.peak; return p <= 0.0f ? rsx_screen_hdr_peak(&g_hdr.screen) : p < 200.0f ? 200.0f : p > 2000.0f ? 2000.0f : p;
}
static ID3D12PipelineState* ld_hdr_last(int demo)
{
    ID3D12PipelineState** p = &g_hdr.last[demo][g_ld_hdr - 1];
    if (!*p && (!ld_hdr_root_sig() || !(*p = ld_hdr_pso(g_hdr.rs, g_hdr_hlsl, sizeof g_hdr_hlsl - 1u, demo ? g_hdr_demo : NULL, "ps", g_ld_bb_fmt, DXGI_FORMAT_UNKNOWN, D3D12_COLOR_WRITE_ENABLE_ALL)))) g_hdr.failed = 1;
    return *p;
}
/* The part uv of the picture in slot from into at (x y w h) of the window. title: that picture's alpha; how: k.w in the shader; light:
 * m of the shader, NULL = there is none; page: with the page over it; part: only there, NULL = all of the window. */
static int ld_hdr_draw(ID3D12PipelineState* pso, u32 bbi, u32 from, u32 title, int how, const float uv[4], const float at[4], const float* light, int page, float sdr, const D3D12_RECT* part)
{
    const rsx_hdr_values v = g_hdr_v; static const float none[4] = { 0.0f };
    u32 slots[SRV_TABLE_SIZE]; for (u32 i = 0; i < SRV_TABLE_SIZE; i++) slots[i] = SRV_WHITE;
    slots[0] = from; slots[1] = title; if (light) slots[2] = SRV_HDR_LIGHT; if (page) slots[3] = SRV_LAYER_BASE + RSX_LAYER_PAGE;
    const D3D12_GPU_DESCRIPTOR_HANDLE table = srv_table(slots); if (!table.ptr || !ld_numbers_ready()) return 0;
    float in[4] = { 0.0f, 0.0f, 1.0f, 1.0f };        /* the test field; without one: where a page of its own size lies, the window's place times in[2..3] less in[0..1] = its own */
    if (g_hdr_field.kind) memcpy(in, g_hdr_field.at, sizeof in);
    else if (page && g_ovl_gpu.own_size) { in[0] = (float)g_ovl_gpu.x / (float)g_ovl_gpu.w; in[1] = (float)g_ovl_gpu.y / (float)g_ovl_gpu.h; in[2] = (float)g.bb_w / (float)g_ovl_gpu.w; in[3] = (float)g.bb_h / (float)g_ovl_gpu.h; }
    float k[32]; memcpy(k, uv, 16); memcpy(k + 4, at, 16); memcpy(k + 8, light ? light : none, 16);
    const float more[20] = { g_hdr.low_y, g_hdr.low_x, light ? 1.0f : 0.0f, (float)how,
        v.white, ld_hdr_peak(), v.middle_auto ? sqrtf(200.0f / v.white) : powf(2.0f, v.middle * 0.2f), v.highlights, 0.08f * v.dark, v.color, (float)g_ld_hdr, sdr,
        1.0f / (float)g.bb_w, 1.0f / (float)g.bb_h, (float)page, (float)g_hdr_field.kind, in[0], in[1], in[2], in[3] };
    memcpy(k + 12, more, sizeof more);
    g_ld_bind_epoch++;
    ld_hdr_triangle(pso, k, table, rtv_handle(bbi), g.bb_w, g.bb_h, part);
    return 1;
}
/* In place of the present filter's last pass (kind, reading slot from, into x y w h of the window, with its constants c). title:
 * the slot of the picture as the title finished it, for its alpha. That pass makes an SDR picture, so it draws into one in
 * between; the page, which in SDR lies over the window afterwards, comes in here (not over a film: there is none in SDR). */
static int ld_hdr_present(int kind, u32 from, u32 title, u32 bbi, u32 x, u32 y, u32 w, u32 h, const float c[LD_FILTER_CONSTS])
{
    const u32 si = title - SRV_SURFACE_BASE; int how = 0; ID3D12PipelineState* const last = g_hdr.failed ? NULL : ld_hdr_last(0);
    if (!last) return 0;
    if (kind != PF_PRESENT && kind != PF_DOWN) {     /* those two are part of the last pass */
        float f[LD_FILTER_CONSTS]; memcpy(f, c, sizeof f); f[10] = f[11] = 0.0f;       /* its corner is not in the window now */
        if (!ld_filter_target(2, w, h) || !ld_filter_pass(kind, from, 2, bbi, 0, 0, w, h, f)) return 0;
        from = SRV_FILTER_BASE + 2u; how = ld_fxaa_on() ? 2 : 1;
    }
    const int page = title != SRV_MOVIE_SLOT && ld_overlay_ready(); const float at[4] = { (float)x, (float)y, (float)w, (float)h };
    if (!ld_hdr_draw(last, bbi, from, title, how, c, at, si < MAX_SURFACES && g_hdr.of[si].at == g_ld_frames ? g_hdr.of[si].m : NULL, page, 0.0f, NULL)) return 0;
    ld_overlay_drawn(page);
    return 1;
}
/* The title's picture without its HUD (rsx_scene_window.h), or with demo our own, over what has been drawn there: x y w h of the
 * window, and what of part is beside that black; the page comes over it again. sdr: left of this column as without HDR. */
static void ld_hdr_scene(u32 bbi, u32 x, u32 y, u32 w, u32 h, const D3D12_RECT* part, float sdr, int demo)
{
    static const float all[4] = { 0.0f, 0.0f, 1.0f, 1.0f }, same[4] = { 1.0f, 1.0f, 0.0f, 0.0f }; const float at[4] = { (float)x, (float)y, (float)w, (float)h };
    const float t[4] = { (float)(GetTickCount64() % 1000000u) * 0.001f }; ID3D12PipelineState* const pso = g_hdr.failed ? NULL : ld_hdr_last(demo); const u32 slot = demo ? SRV_WHITE : SRV_SCENE_WINDOW;
    if (pso) ld_hdr_draw(pso, bbi, slot, slot, 0, all, at, demo ? t : g_hdr.at == g_ld_frames ? same : NULL, ld_overlay_ready(), sdr, part);
}
/* LD_HDR_READ */
static float ld_hdr_pq(u32 v) { const double p = pow(v / 1023.0, 1.0 / 78.84375), n = p - 0.8359375; return n <= 0.0 ? 0.0f : (float)(10000.0 * pow(n / (18.8515625 - 18.6875 * p), 1.0 / 0.1593017578125)); }
static float ld_hdr_half(u16 h) { const float m = (float)((h & 1023) | (h & 0x7C00 ? 1024 : 0)), v = ldexpf(m, (h & 0x7C00 ? (h >> 10 & 31) : 1) - 25); return h & 0x8000 ? -v : v; }
static void ld_hdr_nits(const u8* q, u32 kind, float c[3])
{
    if (kind == 1) { u32 v; memcpy(&v, q, 4); const float r = ld_hdr_pq(v & 1023), g1 = ld_hdr_pq(v >> 10 & 1023), b = ld_hdr_pq(v >> 20 & 1023);
        c[0] = 1.6605f * r - 0.5876f * g1 - 0.0728f * b; c[1] = -0.1246f * r + 1.1329f * g1 - 0.0083f * b; c[2] = -0.0182f * r - 0.1006f * g1 + 1.1187f * b;
    } else { u16 v[3]; memcpy(v, q, 6); for (int k = 0; k < 3; k++) c[k] = 80.0f * ld_hdr_half(v[k]); }
}
static void ld_hdr_read(u32 bbi)
{
    static const char* e; static int n = -1; static u32 x[16], y[16], calls, at, kind, w, h, pitch; static ID3D12Resource* rb; float c[3];
    if (n < 0) { const char* p = e = getenv("LD_HDR_READ"); n = 0; while (p && n < 16 && sscanf(p, "%u,%u", &x[n], &y[n]) == 2) { n++; p = strchr(p, ';'); if (p) p++; } }
    if (!e || !*e) return;
    calls++; const u32 size = kind == 1 ? 4u : 8u; const u8* p = NULL;
    if (rb && calls >= at + 4u) {                    /* the card is through with that frame by now */
        if (SUCCEEDED(rb->lpVtbl->Map(rb, 0, NULL, (void**)&p))) {
            for (int i = 0; i < n; i++) if (x[i] < w && y[i] < h) { ld_hdr_nits(p + y[i] * pitch + x[i] * size, kind, c); fprintf(stderr, "[hdr-read] frame %u (%u,%u) r %.1f g %.1f b %.1f nits\n", g_ld_frames, x[i], y[i], (double)c[0], (double)c[1], (double)c[2]); }
            if (*e == '@') { char to[MAX_PATH + 8]; snprintf(to, sizeof to, "%s.pfm", e + 1); FILE* f = fopen(to, "wb");
                if (f) { fprintf(f, "PF\n%u %u\n-1.0\n", w, h); for (u32 j = h; j--;) for (u32 i = 0; i < w; i++) { ld_hdr_nits(p + j * pitch + i * size, kind, c); fwrite(c, sizeof c, 1, f); } fclose(f); }
                DeleteFileA(e + 1); }
            rb->lpVtbl->Unmap(rb, 0, NULL); }
        rb->lpVtbl->Release(rb); rb = NULL;
    }
    if (rb || calls % 60u || (*e == '@' && GetFileAttributesA(e + 1) == INVALID_FILE_ATTRIBUTES)) return;
    w = g.bb_w; h = g.bb_h; kind = (u32)g_ld_hdr; at = calls; pitch = (w * (kind == 1 ? 4u : 8u) + 255u) & ~255u;
    if (!(rb = ld_guest_buffer(D3D12_HEAP_TYPE_READBACK, (UINT64)pitch * h))) return;
    D3D12_RESOURCE_BARRIER b = {0}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.pResource = g.backbuf[bbi]; b.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT; b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE; g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    D3D12_TEXTURE_COPY_LOCATION d = {0}, s = {0}; s.pResource = g.backbuf[bbi]; s.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; d.pResource = rb; d.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    d.PlacedFootprint.Footprint.Format = g_ld_bb_fmt; d.PlacedFootprint.Footprint.Width = w; d.PlacedFootprint.Footprint.Height = h; d.PlacedFootprint.Footprint.Depth = 1; d.PlacedFootprint.Footprint.RowPitch = pitch;
    g.list->lpVtbl->CopyTextureRegion(g.list, &d, 0, 0, 0, &s, NULL);
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE; b.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT; g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
}

/* ---- is the window's picture HDR? ---- */

static float ld_hdr_env(const char* name, float def, float lo, float hi) { const char* e = getenv(name); const float v = e ? (float)atof(e) : def; return v < lo || v > hi ? def : v; }
static void ld_hdr_ask(void)      /* what the launcher asks for */
{
    const char* e = getenv("LD_HDR"), *m = getenv("LD_HDR_MIDDLE"), *f = getenv("LD_HDR_FORCE");
    g_hdr_v.output = !e || !*e || !strcmp(e, "0") ? 0 : !_stricmp(e, "scrgb") || !strcmp(e, "2") ? 2 : 1;
    g_hdr_v.white = ld_hdr_env("LD_HDR_PAPER", 200.0f, 80.0f, 500.0f); g_hdr_v.peak = ld_hdr_env("LD_HDR_PEAK", 0.0f, 200.0f, 2000.0f);
    g_hdr_v.dark = ld_hdr_env("LD_HDR_DARK", 0.0f, -5.0f, 5.0f);
    g_hdr_v.middle_auto = !m || !_stricmp(m, "auto"); g_hdr_v.middle = ld_hdr_env("LD_HDR_MIDDLE", 0.0f, -5.0f, 5.0f);
    g_hdr_v.highlights = ld_hdr_env("LD_HDR_HIGHLIGHTS", 100.0f, 0.0f, 150.0f) * 0.01f; g_hdr_v.color = ld_hdr_env("LD_HDR_COLOR", 100.0f, 80.0f, 120.0f) * 0.01f;
    g_hdr.force = f && atoi(f);
}
void rsx_live_draw_hdr_set(const rsx_hdr_values* v) { if (v->output != g_hdr_v.output) g_hdr.refused = NULL; g_hdr_v = *v; }      /* the next picture has it; one that still sees half of it does no harm */
void rsx_live_draw_hdr_field(int kind, float x0, float y0, float x1, float y1) { g_hdr_field.kind = kind; g_hdr_field.at[0] = x0; g_hdr_field.at[1] = y0; g_hdr_field.at[2] = x1; g_hdr_field.at[3] = y1; }
int rsx_live_draw_screen_hdr(rsx_screen_hdr* s)
{
    const HMONITOR m = MonitorFromWindow((HWND)g_ld_hwnd, MONITOR_DEFAULTTONEAREST); MONITORINFOEXW mi; mi.cbSize = sizeof mi; memset(s, 0, sizeof *s);
    if (!GetMonitorInfoW(m, (MONITORINFO*)&mi) || !rsx_screen_hdr_read(mi.szDevice, s)) return 0;
    if (g_hdr.failed || g_hdr.refused == m) s->can = s->on = 0;      /* whatever Windows says: it was tried, and there is no HDR picture */
    return 1;
}
/* Called where nothing uses a back buffer yet. The user's own switch in Windows decides, also while the game runs, and the
 * screen the window is (mostly) on: the swap chain's pictures are made anew when either changes. */
static void ld_hdr_follow(void)
{
    if ((!g_hdr_v.output && !g_ld_hdr) || !g.ready || !g_ld_hwnd) return;
    const HMONITOR m = MonitorFromWindow((HWND)g_ld_hwnd, MONITOR_DEFAULTTONEAREST);
    if (m != g_hdr.on || !g_hdr.fac || !g_hdr.fac->lpVtbl->IsCurrent(g_hdr.fac)) {
        if (g_hdr.fac) g_hdr.fac->lpVtbl->Release(g_hdr.fac);
        if (FAILED(CreateDXGIFactory1(&IID_IDXGIFactory1, (void**)&g_hdr.fac))) g_hdr.fac = NULL;
        g_hdr.on = m; g_hdr.refused = NULL; rsx_live_draw_screen_hdr(&g_hdr.screen);
        fprintf(stderr, "[hdr] the window's screen: %s, peak %.0f nits\n", g_hdr.screen.on ? "HDR is on" : g_hdr.screen.can ? "could show HDR, but it is switched off in Windows" : "no HDR", (double)g_hdr.screen.peak);
    }
    const int want = !g_hdr.failed && g_hdr.refused != m && (g_hdr.screen.on || g_hdr.force) ? g_hdr_v.output : 0;
    if (want == g_ld_hdr) return;
    if (!ld_back_buffers(g.bb_w, g.bb_h, want) && want) {          /* once: a screen that refuses it is not asked again before something changes */
        fprintf(stderr, "[hdr] this screen does not take %s: SDR\n", want == 1 ? "HDR10" : "scRGB"); g_hdr.refused = m; ld_back_buffers(g.bb_w, g.bb_h, 0); }
    if (!g_ld_hdr && g_hdr.light) { retire_texture(g_hdr.light); g_hdr.light = NULL; g_hdr.at = ~0u; }
    fprintf(stderr, "[hdr] frame %u: %s, white %.0f, peak %.0f nits\n", g_ld_frames, g_ld_hdr == 1 ? "HDR10 (PQ, Rec.2020)" : g_ld_hdr == 2 ? "scRGB (linear, Rec.709)" : "SDR", (double)g_hdr_v.white, (double)ld_hdr_peak());
}
#endif
