#ifndef RSX_FSR1_H
#define RSX_FSR1_H
/* FidelityFX Super Resolution 1 as pixel shaders: EASU (edge-adaptive upscale) and RCAS (contrast-adaptive
 * sharpen), after ffx_fsr1.h of the FidelityFX SDK 2.4.0. Used on the presented picture (ld_present_fsr in
 * rsx_live_draw.c), which is SDR and sRGB-encoded, as both passes want it.
 *
 * Copyright (C) 2026 Advanced Micro Devices, Inc.
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
 * documentation files(the "Software"), to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense, and /or sell copies of the Software,
 * and to permit persons to whom the Software is furnished to do so, subject to the following conditions :
 *
 * The above copyright notice and this permission notice shall be included in all copies or substantial portions
 * of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED
 * TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF
 * CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 *
 * Constants (b0): r = the source rectangle in 0..1 (vertex shader, shared with the present filter);
 * e0 = picture size / output size, and half of it - 0.5; e1 = 1 / the source texture's size in pixels, the
 * output's corner in the window (RCAS); e2.x = RCAS strength (1 = most). */
#define RSX_FSR1_HLSL \
    "float aR(float a) { return asfloat(0x7ef07ebbu - asuint(a)); }\n" \
    "float aM(float a) { float b = asfloat(0x7ef19fffu - asuint(a)); return b * (-b * a + 2.0); }\n" \
    "float aQ(float a) { return asfloat(0x5f347d74u - (asuint(a) >> 1u)); }\n" \
    "void tap(inout float3 aC, inout float aW, float2 o, float2 d, float2 l, float lob, float clp, float3 c) {\n" \
    "    float2 v = float2(o.x * d.x + o.y * d.y, o.x * -d.y + o.y * d.x) * l;\n" \
    "    float d2 = min(dot(v, v), clp);\n" \
    "    float b = 0.4 * d2 - 1.0, a = lob * d2 - 1.0; b *= b; a *= a; b = 1.5625 * b - 0.5625;\n" \
    "    float w = b * a; aC += c * w; aW += w; }\n" \
    "void edge(inout float2 dir, inout float len, float w, float lA, float lB, float lC, float lD, float lE) {\n" \
    "    float dx = lD - lB, x = saturate(abs(dx) * aR(max(abs(lD - lC), abs(lC - lB))));\n" \
    "    float dy = lE - lA, y = saturate(abs(dy) * aR(max(abs(lE - lC), abs(lC - lA))));\n" \
    "    dir += float2(dx, dy) * w; len += (x * x + y * y) * w; }\n" \
    "float4 ps_easu(float4 p : SV_Position) : SV_Target {\n" \
    "    float2 pp = floor(p.xy) * e0.xy + e0.zw, fp = floor(pp); pp -= fp;\n" \
    "    float2 p0 = fp * e1.xy + float2(1, -1) * e1.xy;\n" \
    "    float2 p1 = p0 + float2(-1, 2) * e1.xy, p2 = p0 + float2(1, 2) * e1.xy, p3 = p0 + float2(0, 4) * e1.xy;\n" \
    "    float4 bR = t0.GatherRed(s0, p0), bG = t0.GatherGreen(s0, p0), bB = t0.GatherBlue(s0, p0);\n" \
    "    float4 iR = t0.GatherRed(s0, p1), iG = t0.GatherGreen(s0, p1), iB = t0.GatherBlue(s0, p1);\n" \
    "    float4 kR = t0.GatherRed(s0, p2), kG = t0.GatherGreen(s0, p2), kB = t0.GatherBlue(s0, p2);\n" \
    "    float4 zR = t0.GatherRed(s0, p3), zG = t0.GatherGreen(s0, p3), zB = t0.GatherBlue(s0, p3);\n" \
    "    float4 bL = bB * 0.5 + (bR * 0.5 + bG), iL = iB * 0.5 + (iR * 0.5 + iG);\n" \
    "    float4 kL = kB * 0.5 + (kR * 0.5 + kG), zL = zB * 0.5 + (zR * 0.5 + zG);\n" \
    "    float lb = bL.x, lc = bL.y, li = iL.x, lj = iL.y, lf = iL.z, le = iL.w;\n" \
    "    float lk = kL.x, ll = kL.y, lh = kL.z, lg = kL.w, lo = zL.z, ln = zL.w;\n" \
    "    float2 dir = 0; float len = 0;\n" \
    "    edge(dir, len, (1.0 - pp.x) * (1.0 - pp.y), lb, le, lf, lg, lj);\n" \
    "    edge(dir, len, pp.x * (1.0 - pp.y),         lc, lf, lg, lh, lk);\n" \
    "    edge(dir, len, (1.0 - pp.x) * pp.y,         lf, li, lj, lk, ln);\n" \
    "    edge(dir, len, pp.x * pp.y,                 lg, lj, lk, ll, lo);\n" \
    "    float dr = dot(dir, dir); bool zro = dr < 1.0 / 32768.0;\n" \
    "    dr = zro ? 1.0 : aQ(dr); dir.x = zro ? 1.0 : dir.x; dir *= dr;\n" \
    "    len *= 0.5; len *= len;\n" \
    "    float st = dot(dir, dir) * aR(max(abs(dir.x), abs(dir.y)));\n" \
    "    float2 l2 = float2(1.0 + (st - 1.0) * len, 1.0 - 0.5 * len);\n" \
    "    float lob = 0.5 + (0.21 - 0.5) * len, clp = aR(lob);\n" \
    "    float3 f = float3(iR.z, iG.z, iB.z), g = float3(kR.w, kG.w, kB.w), j = float3(iR.y, iG.y, iB.y), k = float3(kR.x, kG.x, kB.x);\n" \
    "    float3 mn = min(min(f, g), min(j, k)), mx = max(max(f, g), max(j, k));\n" \
    "    float3 aC = 0; float aW = 0;\n" \
    "    tap(aC, aW, float2( 0, -1) - pp, dir, l2, lob, clp, float3(bR.x, bG.x, bB.x));\n" \
    "    tap(aC, aW, float2( 1, -1) - pp, dir, l2, lob, clp, float3(bR.y, bG.y, bB.y));\n" \
    "    tap(aC, aW, float2(-1,  1) - pp, dir, l2, lob, clp, float3(iR.x, iG.x, iB.x));\n" \
    "    tap(aC, aW, float2( 0,  1) - pp, dir, l2, lob, clp, j);\n" \
    "    tap(aC, aW, float2( 0,  0) - pp, dir, l2, lob, clp, f);\n" \
    "    tap(aC, aW, float2(-1,  0) - pp, dir, l2, lob, clp, float3(iR.w, iG.w, iB.w));\n" \
    "    tap(aC, aW, float2( 1,  1) - pp, dir, l2, lob, clp, k);\n" \
    "    tap(aC, aW, float2( 2,  1) - pp, dir, l2, lob, clp, float3(kR.y, kG.y, kB.y));\n" \
    "    tap(aC, aW, float2( 2,  0) - pp, dir, l2, lob, clp, float3(kR.z, kG.z, kB.z));\n" \
    "    tap(aC, aW, float2( 1,  0) - pp, dir, l2, lob, clp, g);\n" \
    "    tap(aC, aW, float2( 1,  2) - pp, dir, l2, lob, clp, float3(zR.z, zG.z, zB.z));\n" \
    "    tap(aC, aW, float2( 0,  2) - pp, dir, l2, lob, clp, float3(zR.w, zG.w, zB.w));\n" \
    "    return float4(min(mx, max(mn, aC / aW)), 1); }\n" \
    "float3 at(int2 p) { uint w, h; t0.GetDimensions(w, h); return t0.Load(int3(clamp(p, int2(0, 0), int2(w, h) - 1), 0)).rgb; }\n" \
    "float4 ps_rcas(float4 p : SV_Position) : SV_Target {\n" \
    "    int2 q = int2(floor(p.xy) - e1.zw);\n" \
    "    float3 b = at(q + int2(0, -1)), d = at(q + int2(-1, 0)), e = at(q), f = at(q + int2(1, 0)), h = at(q + int2(0, 1));\n" \
    "    const float3 lw = float3(0.5, 1.0, 0.5);\n" \
    "    float ml = min(min(dot(b, lw), dot(d, lw)), min(dot(f, lw), dot(h, lw)));\n" \
    "    float3 mn = min(min(b, d), min(f, h)), mx = max(max(b, d), max(f, h));\n" \
    "    float3 lo = mn * rcp(max(4.0 * mx, 1e-5)) * saturate(dot(e, lw) * rcp(max(ml, 1e-5)));\n" \
    "    float3 hi = (1.0 - mx) * rcp(min(4.0 * mn - 4.0, -1e-5));\n" \
    "    float3 v = max(-lo, hi);\n" \
    "    float lobe = max(-0.1875, min(max(v.r, max(v.g, v.b)), 0.0)) * e2.x;\n" \
    "    return float4(saturate((lobe * (b + d + f + h) + e) * aM(4.0 * lobe + 1.0)), 1); }\n"
#endif
