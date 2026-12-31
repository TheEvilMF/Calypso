// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// rsx_evil_relief_make.hlsl: compute shaders of rsx_evil_relief.h: a normal map's slopes -> heights, and the grain. Heights and slopes in texels of the picture at hand.
cbuffer c : register(b0) { uint2 size; uint2 none; float4 k; };
Texture2D<float4> t0 : register(t0);
RWTexture2D<float> uf0 : register(u0); RWTexture2D<float> uf1 : register(u1); RWTexture2D<uint> ub1 : register(u1); RWTexture2D<uint> ub0 : register(u0); RWTexture2D<uint> umax : register(u2);
RWTexture2D<float4> u4 : register(u0);
SamplerState wrap : register(s0);
#define G [numthreads(8, 8, 1)]
uint pack(float2 v) { return f32tof16(v.x) | f32tof16(v.y) << 16; } float2 unpack(uint v) { return float2(f16tof32(v & 65535), f16tof32(v >> 16)); }
// The normal map as the title reads it: x in alpha, y in green, z in blue, signed
G void slopes(uint3 i : SV_DispatchThreadID)
{
    if (any(i.xy >= size)) return; uint w, h, m; t0.GetDimensions(0, w, h, m);
    const float l = log2(max((float)w / size.x, 1)); const float4 v = t0.SampleLevel(wrap, (i.xy + 0.5) / size, l) * 2 - 1; const float z = max(v.b, 0.25);
    ub0[i.xy] = pack(clamp(float2(-v.a, -v.g) / z, -2.5, 2.5));
}
G void halved_slopes(uint3 i : SV_DispatchThreadID) { if (any(i.xy >= size)) return; const uint2 p = i.xy * 2; ub0[i.xy] = pack((unpack(ub1[p]) + unpack(ub1[p + uint2(1, 0)]) + unpack(ub1[p + uint2(0, 1)]) + unpack(ub1[p + 1])) * 0.25); }
G void halved(uint3 i : SV_DispatchThreadID) { if (any(i.xy >= size)) return; uint2 p = i.xy * 2, q = max(size * 2, 1) - 1; if (size.x == 1 && k.x > 0) q.x = 0; if (size.y == 1 && k.y > 0) q.y = 0; uf0[i.xy] = (uf1[min(p, q)] + uf1[min(p + uint2(1, 0), q)] + uf1[min(p + uint2(0, 1), q)] + uf1[min(p + 1, q)]) * 0.25; }
// A real relief's slopes have no curl: which sign of the green one fits? k = the size of the level at hand, as whole numbers. Kept as the smallest slope: 1 or -1, how well it fits
[numthreads(1, 1, 1)] void turn()
{
    const uint2 all = asuint(k.xy); float a = 0, b = 1e-6;
    for (uint y = 0; y < 96; y++) for (uint x = 0; x < 96; x++) { const uint2 p = (uint2(x, y) * all + all / 3) / 96; const float2 l = unpack(ub1[uint2((p.x + all.x - 1) % all.x, p.y)]), r = unpack(ub1[uint2((p.x + 1) % all.x, p.y)]), o = unpack(ub1[uint2(p.x, (p.y + all.y - 1) % all.y)]), u = unpack(ub1[uint2(p.x, (p.y + 1) % all.y)]);
        const float xy = u.x - o.x, yx = r.y - l.y; a += xy * yx; b += (xy * xy + yx * yx) * 0.5; }
    umax[uint2(0, 0)] = pack(float2(a < 0 ? -1 : 1, abs(a) / b));
}
G void zero(uint3 i : SV_DispatchThreadID) { uf0[i.xy] = 0; }
// The coarser grid's heights as the start of the finer; a little is lost each time, so that no hill over the whole picture is left
G void up(uint3 i : SV_DispatchThreadID)
{
    if (any(i.xy >= size)) return; const uint2 s = size / 2; const float2 p = (i.xy + 0.5) * 0.5 - 0.5; const int2 a = (int2)floor(p); const float2 f = p - a; const uint2 b = (uint2)(a + (int2)s) % s, d = (b + 1) % s;
    uf0[i.xy] = k.w * lerp(lerp(uf1[b], uf1[uint2(d.x, b.y)], f.x), lerp(uf1[uint2(b.x, d.y)], uf1[d], f.x), f.y);
}
// Every second place in turn: the height that fits the slopes to its four neighbours. k = which ones, texels a step, how far past it, 0
G void relax(uint3 i : SV_DispatchThreadID)
{
    if (any(i.xy >= size) || ((i.x + i.y + (uint)k.x) & 1)) return; const uint2 l = uint2((i.x + size.x - 1) % size.x, i.y), r = uint2((i.x + 1) % size.x, i.y), o = uint2(i.x, (i.y + size.y - 1) % size.y), u = uint2(i.x, (i.y + 1) % size.y);
    const float gl = unpack(ub1[l]).x, gr = unpack(ub1[r]).x, go = unpack(ub1[o]).y, gu = unpack(ub1[u]).y;
    const float h = (uf0[l] + uf0[r] + uf0[o] + uf0[u] + k.y * 0.5 * (gl - gr + (go - gu) * unpack(umax[uint2(0, 0)]).x)) * 0.25; uf0[i.xy] += (h - uf0[i.xy]) * k.z;
}
[numthreads(1, 1, 1)] void highest()      // k = the picture's size, as whole numbers
{
    const uint2 all = asuint(k.xy);
    float a = 0, b = 0, m = 0; for (uint y = 0; y < 64; y++) for (uint x = 0; x < 64; x++) { const float h = uf1[(uint2(x, y) * all + all / 2) / 64 % all]; a += h; b += h * h; m = max(m, abs(h)); }
    a /= 4096; const float s = sqrt(max(b / 4096 - a * a, 0)); umax[uint2(0, 0)] = pack(float2(clamp(max(2.0 * s, 0.7 * m), 0.05, 31), a));
}
G void result(uint3 i : SV_DispatchThreadID) { if (any(i.xy >= size)) return; const float2 a = unpack(umax[uint2(0, 0)]); uf0[i.xy] = saturate((uf1[i.xy] - a.y) / a.x * 0.5 + 0.5); }
[numthreads(1, 1, 1)] void last() { uf0[uint2(0, 0)] = sqrt(unpack(umax[uint2(0, 0)]).x / 32); }

// ---- the grain: small stones, pits and dust, the same at every edge (it repeats) ----
uint hash(uint2 p) { uint h = p.x * 374761393u + p.y * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }
float3 rnd(int2 c, int n, uint seed) { const uint2 q = (uint2)((c % n + n) % n); const uint h = hash(q + seed * 7919u); return float3(h & 1023, h >> 10 & 1023, h >> 20 & 1023) / 1023.0; }
float value(float2 u, int n, uint seed) { const float2 p = u * n; const int2 a = (int2)floor(p); float2 f = p - a; f = f * f * f * (f * (f * 6 - 15) + 10); return lerp(lerp(rnd(a, n, seed).x, rnd(a + int2(1, 0), n, seed).x, f.x), lerp(rnd(a + int2(0, 1), n, seed).x, rnd(a + 1, n, seed).x, f.x), f.y); }
// stones: domes of uneven size and height; x = height, y = how far from the edge
float2 stones(float2 u, int n, uint seed, float part)
{
    const float2 p = u * n; const int2 a = (int2)floor(p); float best = 0, d1 = 9, d2 = 9;
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { const float3 r = rnd(a + int2(x, y), n, seed), q = rnd(a + int2(x, y), n, seed + 57); const float2 o = a + float2(x, y) + 0.15 + 0.7 * r.xy - p; const float2 e = float2(o.x * cos(q.x * 6.28) + o.y * sin(q.x * 6.28), (-o.x * sin(q.x * 6.28) + o.y * cos(q.x * 6.28)) * (1 + q.y * 0.7));
        const float d = length(e); if (d < d1) { d2 = d1; d1 = d; } else if (d < d2) d2 = d; if (r.z < part) best = max(best, (0.45 + 0.55 * q.z) * sqrt(saturate(1 - d * d / (0.16 + 0.22 * q.y)))); }
    return float2(best, d2 - d1);
}
// waves without a grid in them, and several of them on top of each other
float wave(float2 u, int n, uint seed)
{
    const float2 p = u * n; const int2 a = (int2)floor(p); const float2 f = p - a, w = f * f * f * (f * (f * 6 - 15) + 10); float v[4];
    for (int c = 0; c < 4; c++) { const int2 o = int2(c & 1, c >> 1); const float t = rnd(a + o, n, seed).x * 6.2832; v[c] = dot(float2(cos(t), sin(t)), f - o); }
    return lerp(lerp(v[0], v[1], w.x), lerp(v[2], v[3], w.x), w.y) * 1.4;
}
float waves(float2 u, int n, uint seed, int k) { float v = 0, a = 1; for (int o = 0; o < k; o++) { v += a * wave(u, n << o, seed + o); a *= 0.55; } return v; }
// what water, oil and boots leave behind: patches with a hem, drawn out of shape
float stains(float2 u)
{
    u += 0.05 * float2(waves(u, 4, 61, 4), waves(u, 4, 71, 4)); const float a = waves(u, 3, 81, 6), b = waves(u + 0.37, 6, 91, 5);
    return 0.42 * a + 0.2 * b - 0.16 * smoothstep(0.10, 0.24, a) + 0.10 * smoothstep(0.16, 0.02, abs(a - 0.17)) * (0.5 + b) - 0.2 * smoothstep(0.22, 0.42, b) + 0.07;
}
G void sow(uint3 i : SV_DispatchThreadID)
{
    const float2 u = (i.xy + 0.5) / size; const float w = value(u, 5, 3) * 0.6 + value(u, 11, 4) * 0.4;
    float h = 2.6 * stones(u, 26, 11, 0.55).x + 1.5 * stones(u, 53, 12, 0.7).x + 0.7 * stones(u, 101, 13, 0.8).x;                       // in texels: 5 mm, 2.5 mm and sand, over .6 m
    h = max(h, 0.9 * value(u, 40, 21) + 0.5 * value(u, 90, 22)) * lerp(0.45, 1.15, smoothstep(0.3, 0.7, w)) + 0.5 * (value(u, 170, 23) - 0.5);
    h -= 2.2 * pow(saturate(stones(u, 17, 31, 0.35).x * 1.2 - 0.35), 1.3);                                                             // pits
    uf0[i.xy] = h + 1.6 * w;
}
// k.x = texels a step at this level
G void face(uint3 i : SV_DispatchThreadID)
{
    if (any(i.xy >= size)) return; const uint2 l = uint2((i.x + size.x - 1) % size.x, i.y), r = uint2((i.x + 1) % size.x, i.y), o = uint2(i.x, (i.y + size.y - 1) % size.y), u = uint2(i.x, (i.y + 1) % size.y);
    const float2 s = size.x > 1 ? float2(uf1[r] - uf1[l], uf1[u] - uf1[o]) * 0.5 / k.x : 0; const float2 v = (i.xy + 0.5) / size;
    u4[i.xy] = saturate(float4(s * 0.5 + 0.5, (uf1[i.xy] - 2.0) * 0.14 + 0.5, 0.5 + 0.5 * stains(v)));
}
