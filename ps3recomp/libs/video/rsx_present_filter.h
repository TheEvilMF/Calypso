// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#ifndef RSX_PRESENT_FILTER_H
#define RSX_PRESENT_FILTER_H
#include "rsx_fsr1.h"
/* The passes between the title's picture and the window: the plain draw, the sharpen, FXAA, FSR 1's two passes and
 * the shrinking one (a picture more than twice the window's size: every pixel of it counts, not only the four
 * nearest). */
enum { PF_PRESENT, PF_SHARP, PF_FXAA, PF_EASU, PF_RCAS, PF_DOWN, PF_N };
static const char g_present_hlsl[] =
        "cbuffer C : register(b0) { float4 r, e0, e1, e2, h; };\n"   /* h.w = sharpen */
        "Texture2D t0 : register(t0);\n"
        "SamplerState s0 : register(s0);\n"
        "struct V { float4 p : SV_Position; float2 uv : TEXCOORD0; };\n"
        "V vs(uint id : SV_VertexID) {\n"
        "    V o; float2 q = float2((id << 1) & 2, id & 2);\n"
        "    o.p = float4(q * float2(2, -2) + float2(-1, 1), 0, 1);\n"
        "    o.uv = r.xy + (r.zw - r.xy) * q; return o; }\n"
        "float4 ps(V i) : SV_Target { return t0.SampleLevel(s0, i.uv, 0); }\n"
        "float4 ps_present(V i) : SV_Target { return float4(t0.SampleLevel(s0, i.uv, 0).rgb, 1); }\n"
        /* contrast-adaptive sharpen over the 4 neighbours: amount = sqrt(min(lo, 1-hi)/hi), weight -amount/lerp(8,5,s) */
        "float3 sharp(float2 uv, float2 px, float3 c) {\n"
        "    if (h.w <= 0.0) return c;\n"
        "    float3 n = t0.SampleLevel(s0, uv + float2(0, -1) * px, 0).rgb;\n"
        "    float3 w = t0.SampleLevel(s0, uv + float2(-1, 0) * px, 0).rgb;\n"
        "    float3 e = t0.SampleLevel(s0, uv + float2( 1, 0) * px, 0).rgb;\n"
        "    float3 s = t0.SampleLevel(s0, uv + float2(0,  1) * px, 0).rgb;\n"
        "    float3 lo = min(c, min(min(n, w), min(e, s)));\n"
        "    float3 hi = max(c, max(max(n, w), max(e, s)));\n"
        "    float3 amp = sqrt(saturate(min(lo, 1.0 - hi) / max(hi, 1e-4)));\n"
        "    float3 wt = -amp / lerp(8.0, 5.0, h.w);\n"
        "    return saturate((c + (n + w + e + s) * wt) / (1.0 + 4.0 * wt));\n"
        "}\n"
        "float4 ps_sharp(V i) : SV_Target {\n"
        "    uint w, h1; t0.GetDimensions(w, h1);\n"
        "    return float4(sharp(i.uv, 1.0 / float2(w, h1), t0.SampleLevel(s0, i.uv, 0).rgb), 1); }\n"
        "float4 ps_fxaa(V i) : SV_Target {\n"
        "    uint w, h1; t0.GetDimensions(w, h1);\n"
        "    float2 px = 1.0 / float2(w, h1);\n"
        "    const float3 lw = float3(0.299, 0.587, 0.114);\n"
        "    float3 cM = t0.SampleLevel(s0, i.uv, 0).rgb;\n"
        "    float lM  = dot(cM, lw);\n"
        "    float lNW = dot(t0.SampleLevel(s0, i.uv + float2(-1, -1) * px, 0).rgb, lw);\n"
        "    float lNE = dot(t0.SampleLevel(s0, i.uv + float2( 1, -1) * px, 0).rgb, lw);\n"
        "    float lSW = dot(t0.SampleLevel(s0, i.uv + float2(-1,  1) * px, 0).rgb, lw);\n"
        "    float lSE = dot(t0.SampleLevel(s0, i.uv + float2( 1,  1) * px, 0).rgb, lw);\n"
        "    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));\n"
        "    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));\n"
        "    if (lMax - lMin < max(0.04, lMax * 0.125)) return float4(sharp(i.uv, px, cM), 1);\n"
        "    float2 dir = float2(-((lNW + lNE) - (lSW + lSE)), (lNW + lSW) - (lNE + lSE));\n"
        "    float red = max((lNW + lNE + lSW + lSE) * 0.03125, 0.0078125);\n"
        "    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + red), -8.0, 8.0) * px;\n"
        "    float3 cA = 0.5 * (t0.SampleLevel(s0, i.uv + dir * (1.0 / 3.0 - 0.5), 0).rgb +\n"
        "                       t0.SampleLevel(s0, i.uv + dir * (2.0 / 3.0 - 0.5), 0).rgb);\n"
        "    float3 cB = cA * 0.5 + 0.25 * (t0.SampleLevel(s0, i.uv - dir * 0.5, 0).rgb +\n"
        "                                   t0.SampleLevel(s0, i.uv + dir * 0.5, 0).rgb);\n"
        "    float lB = dot(cB, lw);\n"
        "    return float4((lB < lMin || lB > lMax) ? cA : cB, 1);\n"
        "}\n"
        "float4 ps_down(V i) : SV_Target {\n"
        "    const int2 n = (int2)clamp(ceil(e0.xy * 0.5), 1.0, 8.0); float3 c = 0;\n"
        "    [loop] for (int y = 0; y < n.y; y++) [loop] for (int x = 0; x < n.x; x++)\n"
        "        c += t0.SampleLevel(s0, i.uv + ((float2(x, y) + 0.5) / n - 0.5) * e0.xy * e1.xy, 0).rgb;\n"
        "    return float4(c / (n.x * n.y), 1); }\n"
        RSX_FSR1_HLSL;
/* The constants (b0, 32-bit values): r e0 e1 e2 h. */
#define LD_FILTER_CONSTS 20u
#endif
