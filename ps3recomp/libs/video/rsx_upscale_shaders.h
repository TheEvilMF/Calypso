// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_upscale_shaders.h: the passes of rsx_upscale.c. Each input has its fixed place; what a pass does not get reads as 0. */
static const char g_ups_hlsl[] =
    "cbuffer K : register(b0) { float4 k[12]; };\n"
    /* k[0] the view: x y w h, k[1] jitter: this frame's x y, the last one's x y, k[2] the picture: w h 1/w 1/h; in pixels of the scene */
    "cbuffer M : register(b1) { row_major float4x4 m[128]; uint4 of4[32]; };\n"      /* pixel of the view, depth -> the last frame's; which of the title's numbers a number stands for */
    "Texture2D<float4> tA : register(t0), tB : register(t1);\n"
    "Texture2D<float> tZ : register(t2), tOldZ : register(t3);\n"
    "Texture2D<uint> tNum : register(t4);\n"
    "Texture2D<float4> tMot : register(t5);\n"
    "Texture2D<uint2> tSt : register(t6);\n"
    "Texture2D<float4> tX : register(t7);\n"
    "RWByteAddressBuffer sums : register(u4);\n"
    "SamplerState sl : register(s0);\n"
    "float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }\n"

    "uint ps_number(float4 p : SV_Position) : SV_Target { return tSt.Load(int3(p.xy, 0)).g >> 1; }\n"

    /* A pixel's centre shows the point that belongs to centre - jitter; the matrices know nothing of the jitter. */
    "float3 was(float2 at, float d, uint n) { const float4 o = mul(float4(at, d, 1), m[n]); return o.w > 0 ? float3(o.xy / o.w, o.z / o.w) : float3(at - 16384, 0); }\n"
    "float2 ps_motion(float4 p : SV_Position) : SV_Target {\n"
    "    const int3 q = int3(p.xy, 0); const float2 at = p.xy - k[0].xy - k[1].xy; return was(at, tZ.Load(q), tNum.Load(q)).xy - at; }\n"

    "float ps_depth(float4 p : SV_Position) : SV_Target { return tZ.Load(int3(p.xy, 0)); }\n"
    "float4 ps_add(float4 p : SV_Position) : SV_Target { return float4(tA.Load(int3(p.xy, 0)).rgb, 1); }\n"
    /* the picture back in its place: read where the jitter has put it; k[3]: a factor, and pixels of the scene in one of the finished picture */
    "float4 ps_place(float4 p : SV_Position) : SV_Target {\n"
    "    const float2 lo = k[0].xy + 0.5, hi = k[0].xy + k[0].zw - 0.5;\n"
    "    return float4(tA.SampleLevel(sl, clamp(p.xy * k[3].y + k[1].xy, lo, hi) * k[2].zw, 0).rgb * k[3].x, 1); }\n"

    /* The scene for a library: nothing in it that is not light. k[4]: the most there may be, 1 = count (the test), the exposure. A pixel that is no number gets the mean of those around it. */
    "bool number(float3 c) { return all((asuint(c) & 0x7FFFFFFFu) < 0x7F800000u); }\n"
    "float4 ps_clean(float4 p : SV_Position) : SV_Target {\n"
    "    const int3 q = int3(p.xy, 0); float3 c = tA.Load(q).rgb; const bool ok = number(c); const float m = ok ? max(c.r, max(c.g, c.b)) : 0;\n"
    "    [branch] if (k[4].y > 0) { uint o; const uint at = (uint)p.x | (uint)p.y << 16; if (!ok) { sums.InterlockedAdd(0, 1, o); sums.Store(28, at); } if (ok && min(c.r, min(c.g, c.b)) < -1e-4) { sums.InterlockedAdd(4, 1, o); sums.Store(32, at); }\n"
    "        if (m > 16) sums.InterlockedAdd(8, 1, o); if (m > 64) sums.InterlockedAdd(12, 1, o); if (m > 256) sums.InterlockedAdd(16, 1, o); if (m > 1000) { sums.InterlockedAdd(20, 1, o); sums.Store(36, at); } sums.InterlockedMax(24, asuint(max(m, 0)), o);\n"
    "        if (min(c.r, min(c.g, c.b)) * k[4].z > 2) sums.InterlockedAdd(64 + ((uint)p.y / 64 * 64 + min((uint)p.x / 64, 63)) * 4, 1, o); }\n"
    "    [branch] if (!ok) { float3 s = 0; float n = 0; [unroll] for (int y = -2; y <= 2; y++) [unroll] for (int x = -2; x <= 2; x++) { const float3 e = tA.Load(q + int3(x, y, 0)).rgb; if (number(e)) { s += e; n++; } } c = n > 0 ? s / n : 0; }\n"
    "    c = max(c, 0); const float t = max(c.r, max(c.g, c.b)); return float4(t > k[4].x ? c * (k[4].x / t) : c, 1); }\n"

    /* ---- tests ---- */
    "float lin(float d) { return 1 / max(1 - d, 1e-7); }\n"                          /* near 1, far 25000: the distance to 0.004 % */
    "float3 tone(float3 c) { return c / (1 + max(c.r, max(c.g, c.b))); }\n"
    "float3 now3(int2 q) { float3 s = 0; const int2 lo = (int2)k[0].xy, hi = lo + (int2)k[0].zw - 1;\n"
    "    [unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) s += tone(tA.Load(int3(clamp(q + int2(x, y), lo, hi), 0)).rgb) * (2 - abs(x)) * (2 - abs(y)); return s / 16; }\n"
    "float3 last3(float2 at) { float3 s = 0; const float2 lo = k[0].xy + 0.5, hi = k[0].xy + k[0].zw - 0.5;\n"
    "    [unroll] for (int y = -1; y <= 1; y++) [unroll] for (int x = -1; x <= 1; x++) s += tone(tB.SampleLevel(sl, clamp(at + float2(x, y), lo, hi) * k[2].zw, 0).rgb) * (2 - abs(x)) * (2 - abs(y)); return s / 16; }\n"
    /* Was the point of this pixel to be seen in the last frame, where the motion says (a pixel of the picture) and at the depth it says? */
    "bool seen(float2 at, float z) { const float2 f = floor(at - 0.5), lo = k[0].xy, hi = lo + k[0].zw; bool s = false; z = lin(z);\n"
    "    [unroll] for (int i = 0; i < 4; i++) { const float2 t = f + float2(i & 1, i >> 1); s = s || (all(t >= lo) && all(t < hi) && abs(lin(tOldZ.Load(int3(t, 0))) - z) < 0.02 * z + 0.05); }\n"
    "    return s && all(at > lo + 1) && all(at < hi - 1); }\n"
    "void add(uint a, uint v) { uint o; sums.InterlockedAdd(a, v, o); if (o + v < o) sums.InterlockedAdd(a + 4, 1); }\n"
    /* The last frame's picture moved by the motion, compared with this one, for four kinds of motion on the same pixels: none, the camera's, the
     * object's (title's numbers), what the libraries get. Mean difference of a colour, 0..255, after a tone curve, both through the same 3x3 filter.
     * Summed up by number in 32 places each (so that the card's additions do not wait for one another), 64 bytes a place:
     * pixels compared, pixels that were hidden, four sums in 16ths (64 bit), four counts of differences above 8, the length of the motion in 16ths. */
    "float4 ps_test(float4 p : SV_Position) : SV_Target {\n"
    "    const int3 q = int3(p.xy, 0); const float d = tZ.Load(q); const uint n = tNum.Load(q); const uint c = of4[n >> 2][n & 3];\n"
    "    const float2 at = p.xy - k[0].xy - k[1].xy, dj = k[1].zw - k[1].xy, v = tMot.Load(q).xy;\n"
    "    const uint a = (n * 32 + (((uint)p.x >> 3) * 5 + ((uint)p.y >> 3) * 11 & 31)) * 64;\n"
    "    if (!seen(p.xy + v + dj, was(at, d, n).z)) { uint o; sums.InterlockedAdd(a + 4, 1, o); return float4(-1, -1, -1, -1); }\n"
    "    const float3 s = now3(q.xy); const float2 w[4] = { float2(0, 0), was(at, d, 0).xy - at, was(at, d, c).xy - at, v }; float4 e;\n"
    "    [unroll] for (int j = 0; j < 4; j++) e[j] = dot(abs(last3(p.xy + w[j] + dj) - s), 255.0 / 3);\n"
    "    uint o; sums.InterlockedAdd(a, 1, o);\n"
    "    [unroll] for (int j = 0; j < 4; j++) { add(a + 8 + j * 8, (uint)(e[j] * 16 + 0.5)); if (e[j] > 8) sums.InterlockedAdd(a + 40 + j * 4, 1, o); }\n"
    "    add(a + 56, (uint)(min(length(v), 4000) * 16 + 0.5)); return e; }\n"

    /* A view over the finished picture; k[4]: which, how strong. 1 motion: the colour is its direction, grey stands still. 2 number: dark the world, plain the title's,
     * striped ours. 3 cover. 4 the last picture moved by the motion, blue where the point was hidden. 5 the difference of 4 and this one. 6 the last picture as it was. */
    "float3 show(float3 c) { c = max(c, 0); return pow(c / (1 + c), 1 / 2.2); }\n"
    "float3 hue(float a) { return saturate(0.5 + 0.5 * cos(a + float3(0, -2.0944, 2.0944))); }\n"
    "float4 ps_view(float4 p : SV_Position) : SV_Target {\n"
    "    const int3 q = int3(p.xy, 0); const uint mode = (uint)k[4].x; const float2 v = tMot.Load(q).xy, dj = k[1].zw - k[1].xy; const float g = dot(show(tA.Load(q).rgb), float3(0.3, 0.6, 0.1)) * 0.6;\n"
    "    const uint n = tNum.Load(q); const float2 at = p.xy - k[0].xy - k[1].xy; float3 o = g;\n"
    "    if (mode == 1) { const float l = length(v); if (l >= 0.02) o = lerp(g.xxx, hue(atan2(v.y, v.x)), 0.75) * saturate(0.25 + 0.2 * log2(1 + l * k[4].y)); }\n"
    "    else if (mode == 2) { if (n > 1) o = lerp(g.xxx, hue(of4[n >> 2][n & 3] * 2.4 + (of4[n >> 2][n & 3] != n) * n * 1.7), 0.7) * (of4[n >> 2][n & 3] != n && ((uint)(p.x + p.y) & 8) ? 0.35 : 1); }\n"
    "    else if (mode == 3) o = tX.Load(q).r;\n"
    "    else if (mode == 6) o = show(tB.Load(q).rgb);\n"
    "    else { const float2 from = p.xy + v + dj; const bool s = seen(from, was(at, tZ.Load(q), n).z); const float2 lo = k[0].xy + 0.5, hi = k[0].xy + k[0].zw - 0.5;\n"
    "        const float3 l = show(tB.SampleLevel(sl, clamp(from, lo, hi) * k[2].zw, 0).rgb); o = mode == 4 ? l : abs(l - show(tA.Load(q).rgb)) * k[4].y; if (!s) o = float3(o.rg * 0.3, 0.35 + 0.3 * g); }\n"
    "    return float4(o, 1); }\n";
