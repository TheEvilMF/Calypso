// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Dark Tooth's Popsicle (rsx_ice_draw.h): two ropes of black ice cream with pink swirls, the giant popsicle a car sits in, its stick, the pieces it bursts into, cold mist, frost on the road. World in feet, z up; light as the scene of the title has it, before exposure and tone curve. rsx_ice_hlsl.h is made from this file by tools/hlsl_text.py. */
cbuffer S : register(b0) {
    float4 eye;       /* w: a clock, seconds */
    float4 r0, rx, ry;/* the far point behind pixel p of the scene, seen from the eye: r0 + rx * p.x + ry * p.y; 1 / (z * r0.w + rx.w) = the share of the far distance that depth z stands for */
    float4 pic, part; /* the scene: w h; w: the number of the picture */
    float4 view;      /* the player's part of the scene: x0 y0 x1 y1 */
    float4 vp0, vp1, vp2, vp3;      /* world to clip, row vectors */
    float4 sun;       /* towards it; w: its share of the light on level ground */
    float4 sunc, up, dn;            /* sunlight, light from above, from below */
    float4 at, X, Y, Z, A, B, C, D, vel, disp; float4 G[8];      /* rsx_ice_params.h */
};
cbuffer All : register(b1) { float4 count; float4 light[48]; float4 spot[96];      /* IC_LIGHTS * 2, IC_SPOTS * 3 */ };
Texture3D<float4> N : register(t0);      /* r billows, g cells, b fine and a broad waves (storm_noise) */
Texture2D<float> D0 : register(t1);      /* the title's depth */
Texture2D<float4> Pic : register(t2);    /* the scene as it is behind the ice */
SamplerState wr : register(s0);
static const float TAU = 6.2831853;
static const float3 LUM = float3(0.3, 0.6, 0.1);
#define AGE X.w
#define SEED Y.w
#define KIND Z.w
static const float3 BLACK = float3(0.020, 0.011, 0.026), PINK = float3(0.95, 0.095, 0.40), FROST = float3(0.80, 0.84, 0.96);
float ss(float a, float b, float x) { x = saturate((x - a) / (b - a)); return x * x * (3 - 2 * x); }
float share(float z) { return 1.0 / (z * r0.w + rx.w); }
float3 far_at(float2 p) { return r0.xyz + rx.xyz * p.x + ry.xyz * p.y; }
float away_at(int2 p) { const float z = D0.Load(int3(p, 0)); return z > 0.99999 ? 1e6 : length(far_at(p)) * share(z); }      /* how far what is drawn there is from the eye */
float hash(float n) { return frac(sin(n * 12.9898 + 4.1414) * 43758.5453); }
float3 hash3(float n) { return float3(hash(n), hash(n + 57.31), hash(n + 113.7)); }
float3 unit(float3 v) { return v / max(length(v), 1e-6); }
float4 on_screen(float3 p) { float4 c = p.x * vp0 + p.y * vp1 + p.z * vp2 + vp3; c.z = 0.5 * (c.z + c.w); return c; }
float2 pixel_of(float3 p) { const float4 c = on_screen(p); return lerp(view.xy, view.zw, float2(0.5, 0.5) + float2(0.5, -0.5) * c.xy / max(c.w, 0.05)); }
float pixel_at(float away) { return away * length(ry.xyz) / max(length(r0.xyz + rx.xyz * pic.x * 0.5 + ry.xyz * pic.y * 0.5), 1e-3); }      /* feet a pixel is wide so far away */
float3 abroad(float3 v) { return X.xyz * v.x + Y.xyz * v.y + Z.xyz * v.z; }
float3 own(float3 v) { return float3(dot(v, X.xyz), dot(v, Y.xyz), dot(v, Z.xyz)); }
static const float2 QUAD[6] = { float2(0, -1), float2(0, 1), float2(1, -1), float2(1, -1), float2(0, 1), float2(1, 1) };
struct Flat { float4 p : SV_Position; };
Flat vs(uint i : SV_VertexID) { Flat o; o.p = float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); return o; }
float3 mirror(float3 r, float rough) { const float h = r.z * 0.5 + 0.5; return lerp(dn.rgb * 0.7, up.rgb * 1.25 + sunc.rgb * 0.10, ss(0.5 - 0.5 * rough - 0.06, 0.5 + 0.5 * rough + 0.06, h)); }      /* sky and ground as a polished surface shows them */
float3 glow(float3 c) { return c * disp.rgb; }
/* how pink the ice cream is at a place of it (feet): ribbons that wind through the black */
float pinks(float3 p)
{
    const float4 n = N.SampleLevel(wr, p * 0.030 + SEED * 7, 0), m = N.SampleLevel(wr, p * 0.085 + SEED * 3, 0); const float u = p.z * 0.20 + (p.x + p.y) * 0.105 + (n.a - 0.5) * 2.1 + (m.b - 0.5) * 0.34, t = abs(frac(u) - 0.5), t2 = abs(frac(u * 1.9 + 0.37) - 0.5); return saturate(ss(0.155, 0.075, t) + 0.60 * ss(0.050, 0.018, t2));
}
/* in the ice: broad stripes of pink that wind up through the dark, as they are poured into a mould, each with a thin one beside it */
float stripes(float3 p) { const float n = N.SampleLevel(wr, p * 0.021 + SEED * 7, 0).a, u = p.z * 0.118 + (p.x + p.y) * 0.052 + (n - 0.5) * 1.7; return saturate(ss(0.120, 0.070, abs(frac(u) - 0.5)) + 0.75 * ss(0.034, 0.016, abs(frac(u + 0.25) - 0.5))); }
float fresh_(float3 p) { return N.SampleLevel(wr, p * float3(0.11, 0.11, 0.05) + SEED, 0).g; }
/* wet ice cream: n normal, v to the eye, k how pink */
float3 cream(float3 n, float3 v, float k, float hollow)
{
    const float3 alb = lerp(BLACK, PINK, k), h = unit(sun.xyz + v), sky = lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5); const float fr = 0.04 + 0.5 * pow(saturate(1 - dot(n, v)), 4), wrap = saturate(dot(n, sun.xyz) * 0.75 + 0.25);
    return alb * (sunc.rgb * wrap * 0.9 + sky * 0.75 + glow(0.05)) * hollow + mirror(reflect(-v, n), 0.55) * fr * 0.75 * hollow + sunc.rgb * (pow(saturate(dot(n, h)), 70) * 0.85 + 0.10 * pow(saturate(dot(n, h)), 12)) * hollow + glow(float3(0.10, 0.006, 0.045)) * k;
}

/* ================================================================== light on what is round them; frost, slush and ice cream on the road */
struct Lay { float4 c : SV_Target0; float4 k : SV_Target1; };
bool surface(float2 p, out float3 P, out float3 n, out float3 v)
{
    P = n = v = 0; const int2 q = (int2)p; const float z = D0.Load(int3(q, 0)); if (z > 0.99999) return false; const float3 f = far_at(p), c = f * share(z), l = far_at(p - float2(1, 0)) * share(D0.Load(int3(q - int2(1, 0), 0))), r = far_at(p + float2(1, 0)) * share(D0.Load(int3(q + int2(1, 0), 0))), u = far_at(p - float2(0, 1)) * share(D0.Load(int3(q - int2(0, 1), 0))), w = far_at(p + float2(0, 1)) * share(D0.Load(int3(q + int2(0, 1), 0)));
    const float3 dx = dot(l - c, l - c) < dot(r - c, r - c) ? c - l : r - c, dy = dot(u - c, u - c) < dot(w - c, w - c) ? c - u : w - c; n = unit(cross(dy, dx)); v = unit(f); if (dot(n, v) > 0) n = -n; P = eye.xyz + c; return true;
}
Lay raw_ground(Flat a)
{
    Lay o; o.c = 0; o.k = 1; float3 P, n, v; if (!surface(a.p.xy, P, n, v)) return o; const float E = max(dot(up.rgb * 0.8 + sunc.rgb * sun.z * 0.35, LUM), 0.10 * disp.w); float3 l = 0; const int m = (int)count.x, spots = (int)count.y;
    [loop] for (int i = 0; i < m; i++) { const float3 d = light[i * 2].xyz - P; const float dd = dot(d, d), w = saturate(1 - dd / (light[i * 2].w * light[i * 2].w)); if (w <= 0) continue; l += light[i * 2 + 1].rgb * disp.rgb * saturate(dot(n, d) * rsqrt(max(dd, 0.05)) * 0.8 + 0.2) * w * w / (dd + 9 + light[i * 2 + 1].w * light[i * 2 + 1].w * 1.4); }
    o.k = float4(1 + l * 0.42 / E, 1); o.c.rgb = l * 0.018; const float3 lit = sunc.rgb * saturate(dot(n, sun.xyz)) * 0.55 + up.rgb * 0.75 + l * 0.5;
    [loop] for (int j = 0; j < spots; j++) {
        const float4 s0 = spot[j * 3], s1 = spot[j * 3 + 1], s2 = spot[j * 3 + 2]; const float3 e = P - s0.xyz, side = unit(cross(s1.xyz, float3(0, 0, 1))); const float2 q = float2(dot(e, side) / s1.w, dot(e, s1.xyz) / s0.w); const float r = length(q); if (r > 1.15 || abs(e.z) > 1.5 + 0.35 * length(e.xy) || n.z < 0.45) continue;
        const float2 w = P.xy; const float px = pixel_at(length(P - eye.xyz)); const float4 n0 = N.SampleLevel(wr, float3(w * 0.045, s2.w * 5), 0), n1 = lerp(0.5, N.SampleLevel(wr, float3(w * 0.13, s2.w * 3), 0), saturate(1.6 - px * 12)), n2 = lerp(0.5, N.SampleLevel(wr, float3(w * 0.29, s2.w), 0), saturate(1.6 - px * 26));      /* (fine grain only where a pixel can hold it) */
        if (s2.x < 0.5) {      /* frost that creeps over the road: feathers of it, white next to the ice */
            const float edge = s2.z - r - (n0.r - 0.5) * 0.55 - (n1.g - 0.5) * 0.30, k = ss(0, 0.34, edge) * (0.55 + 0.45 * n2.g) * 0.80 + ss(0, 0.05, edge) * 0.14, feather = ss(0.10, 0.0, abs(n1.b - 0.5)) * ss(-0.02, 0.10, edge) * 0.25, f = saturate(k + feather); o.k.rgb *= 1 - f; o.c.rgb = o.c.rgb * (1 - f) + FROST * lit * f * (0.60 + 0.4 * n2.r); }
        else if (s2.x < 1.5) {      /* the burst: a ring of frost runs outwards, slush stays */
            const float t = s2.y, ring = 1 - exp(-3.6 * t), at_ = abs(r - ring) / 0.10, run = exp(-at_ * at_) * exp(-t * 2.6) * 0.85, stay = ss(0.10, 0.45, (1 - r) * 1.15 + (n0.r - 0.5) * 1.1 + (n1.r - 0.5) * 0.7 - 0.35) * step(r, ring + 0.05) * (0.45 + 0.55 * n2.r), f = saturate((run * (0.5 + n1.g) + stay * 0.72) * s2.z); const float p = ss(0.58, 0.66, n0.a) * 0.8; o.k.rgb *= 1 - f; o.c.rgb = o.c.rgb * (1 - f) + lerp(FROST, PINK * 0.8 + 0.1, p * 0.55) * lit * f * 0.75; }
        else {      /* a puddle of ice cream */
            const float edge = s2.z * 0.82 - r - (n0.r - 0.5) * 0.45 - (n1.r - 0.5) * 0.14, f = ss(0, 0.035, edge), k = pinks(float3(w * 1.3 + n1.ab * 1.2, s2.w * 30)); const float3 nn = unit(n + float3(n2.ba - 0.5, 0) * 0.25 + float3(unit(float3(e.xy, 0.01)).xy, 0) * ss(0.10, 0, edge) * 0.9); o.k.rgb *= 1 - f; o.c.rgb = o.c.rgb * (1 - f) + (cream(nn, -v, k, 1) + lerp(BLACK, PINK, k) * l * 0.4) * f; }
    }
    return o;
}

/* ================================================================== solid bodies: the ropes, a heap on the road, the stick, the pieces */
struct Solid { float4 p : SV_Position; float3 w : W; float3 q : Q; nointerpolation float4 k : K; float3 n : NN; };      /* q: the place on it; k: numbers of it; n: its normal (0: take the triangle's) */
Solid none() { Solid o; o.p = float4(0, 0, -2, 1); o.w = o.q = o.n = 0; o.k = 0; return o; }
float3 bez(uint k, float u) { const float w = 1 - u; k *= 4; return G[k].xyz * w * w * w + G[k + 1].xyz * 3 * w * w * u + G[k + 2].xyz * 3 * w * u * u + G[k + 3].xyz * u * u * u; }
float3 rope_mid(uint k, float u)      /* where they have met they wind round each other */
{
    const float3 d = unit(bez(k, u + 0.01) - bez(k, u - 0.01)), s = unit(cross(d, float3(0, 0, 1))), o = cross(s, d); const float w = ss(0.34, 0.66, u) * ss(1.06, 0.86, u), f = u * TAU * 2.0 - AGE * 8 + k * 3.14159, wob = 0.35 * sin(u * 23 - AGE * 31 + k * 2); return bez(k, u) + (s * cos(f) + o * sin(f)) * A.z * 1.02 * w + (s * sin(u * 31 + AGE * 9) + o * cos(u * 27 - AGE * 11)) * wob * 0.35 * u;
}
float rope_thick(float u, float a)      /* as it comes out of a machine for soft ice: a star with six points that turns */
{
    const float l = max(A.w, 8), h = (A.y - u) * l / A.z, t = (u - A.x) * l / A.z; const float star = 1 + 0.17 * cos(a * 6 + u * l * 0.55) + 0.06 * sin(a * 2 - u * l * 0.9 + AGE * 7), head = sqrt(saturate(h * 0.42 * (2 - h * 0.42 * step(h, 2.4)))), full = h > 2.38 ? 1 : head; return A.z * star * full * pow(saturate(t / 5), 0.6) * (0.72 + 0.50 * u) * (1 + 0.20 * sin(u * l * 0.38 - AGE * 13));
}
Solid vs_rope(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    if (KIND > 0.5 || A.y <= A.x + 0.002) return none(); Solid o; const float2 q = QUAD[i % 6]; const uint n = i / 6; const float s = (n / 20 + q.x) / 72, a = (n % 20 + (q.y > 0 ? 1 : 0)) / 20.0 * TAU, u = lerp(A.x, A.y, s * s * (3 - 2 * s) * 0.45 + s * 0.55);
    const float e = 0.004; const float3 m = rope_mid(k, u), d = unit(rope_mid(k, u + e) - rope_mid(k, u - e)), x = unit(cross(d, float3(0.05, 0.02, 1))), y = cross(x, d); const float r = rope_thick(u, a), ra = (rope_thick(u, a + 0.08) - rope_thick(u, a - 0.08)) / 0.16, ru = (rope_thick(u + e, a) - rope_thick(u - e, a)) / max(2 * e * A.w, 0.05);
    const float3 rad = x * cos(a) + y * sin(a), tan_ = y * cos(a) - x * sin(a); o.w = m + rad * r; o.p = on_screen(o.w); o.n = unit(rad - tan_ * ra / max(r, 0.05) - d * clamp(ru, -3, 3)); o.q = float3(u, a, r); o.k = float4(0, k, 0, 0); return o;
}
float4 raw_rope(Solid i)
{
    const float3 v = unit(eye.xyz - i.w); float3 n = unit(i.n); if (dot(n, v) < 0) n = unit(n - 1.7 * dot(n, v) * v); const float turn = i.q.y * 6 + i.q.x * A.w * 0.55; const float4 m = N.SampleLevel(wr, float3(i.q.x * A.w * 0.10, i.q.y * 0.32, i.k.y * 0.37 + SEED), 0); const float k = saturate(ss(0.05, 0.45, cos(i.q.y * 3 + i.q.x * A.w * 0.275 + i.k.y * 2 + (m.a - 0.5) * 2.2)) + 0.3 * ss(0.56, 0.68, m.r)), hollow = 0.50 + 0.50 * ss(-0.95, 0.3, cos(turn)); n = unit(n + (m.rgb - 0.5) * 0.22); return float4(cream(n, v, k, hollow), 1);
}
/* a heap of soft ice on the road, wound upwards to a tip; it sinks and runs away */
float3 heap_at(float u, float a)
{
    const float R = at.w * ss(-0.02, 0.16, AGE) * (1 + 0.55 * (1 - A.x)), hi = at.w * 1.55 * ss(0, 0.20, AGE) * (1 + 0.16 * sin(AGE * 21) * exp(-AGE * 5)) * lerp(0.10, 1, A.x), w = a + u * 15, lap = 0.5 + 0.5 * cos(u * TAU * 3.4 - a), r = R * (pow(saturate(1 - u), 0.82) * (0.80 + 0.26 * sqrt(lap)) + 0.02) * (1 + 0.05 * cos(w * 7)); const float2 tip = float2(0.30, 0.10) * u * u * u * R; return float3(float2(cos(a), sin(a)) * r + tip, hi * (u + 0.035 * lap * (1 - u)) - 0.15);
}
Solid vs_heap(uint i : SV_VertexID)
{
    if (KIND < 2.5 || KIND > 3.5 || A.x <= 0.01) return none(); Solid o; const float2 q = QUAD[i % 6]; const uint n = i / 6; const float u = (n / 28 + q.x) / 44, a = (n % 28 + (q.y > 0 ? 1 : 0)) / 28.0 * TAU; const float3 p = heap_at(u, a), da = heap_at(u, a + 0.05) - heap_at(u, a - 0.05), du = heap_at(min(u + 0.01, 1), a) - heap_at(u - 0.01, a); o.w = at.xyz + abroad(p); o.p = on_screen(o.w); o.n = abroad(unit(cross(da, du))); o.q = float3(u, a, 0); o.k = 0; return o;
}
float4 raw_heap(Solid i) { const float3 v = unit(eye.xyz - i.w); float3 n = unit(i.n); if (dot(n, v) < 0) n = unit(n - 1.7 * dot(n, v) * v); const float4 m = N.SampleLevel(wr, (i.w - at.xyz) * 0.12 + SEED, 0); const float lap = 0.5 + 0.5 * cos(i.q.x * TAU * 3.4 - i.q.y), k = ss(0.15, 0.55, cos(i.q.x * TAU * 3.4 - i.q.y + 1.9 + (m.a - 0.5) * 1.8)); return float4(cream(unit(n + (m.rgb - 0.5) * 0.2), v, k, 0.45 + 0.55 * sqrt(lap)), 1); }

/* Where a piece is that left p with the speed v so long ago: it falls, bounces three times on the road (the plane C, D), slides and lies. big: how high its middle lies then */
float3 fly(float3 p, float3 v, float t, float big, out float turns)
{
    const float3 n = D.xyz; const float g = 58; float z = dot(p - C.xyz, n) - big, vz = dot(v, n); float3 flat_ = p - n * z, w = v - n * vz; turns = 0; if (z < 0) { flat_ += n * z; z = 0; flat_ = p; }
    [loop] for (int i = 0; i < 4; i++) { const float T = (vz + sqrt(max(vz * vz + 2 * g * z, 0))) / g; if (t < T) { turns += t; return flat_ + w * t + n * (z + vz * t - 0.5 * g * t * t); } t -= T; turns += T; flat_ += w * T; z = 0; vz = min(0.36 * abs(vz - g * T), 22); w *= 0.60; if (vz < 2.5) break; }
    const float s = (1 - exp(-4.5 * t)) / 4.5; turns += s * 0.6; return flat_ + w * s;
}
void axes(float3 e, float s, out float3 x, out float3 y, out float3 z) { z = unit(e - 0.5); x = unit(cross(z, float3(0.31, 0.53, 0.79))); y = cross(z, x); const float3 x1 = x * cos(s) + y * sin(s), y1 = y * cos(s) - x * sin(s); const float s2 = s * 0.37 + 1, c2 = cos(s2), d2 = sin(s2); x = x1; y = y1 * c2 + z * d2; z = z * c2 - y1 * d2; }
/* the wooden stick: in the slab, or thrown up when it bursts */
static const float2 FLAT10[10] = { float2(1, -0.25), float2(1, 0.25), float2(0.86, 0.85), float2(0.3, 1), float2(-0.3, 1), float2(-0.86, 0.85), float2(-1, 0.25), float2(-1, -0.25), float2(-0.8, -0.95), float2(0.8, -0.95) };
Solid vs_stick(uint i : SV_VertexID)
{
    const bool bar_ = KIND > 0.5 && KIND < 1.5, burst = KIND > 1.5 && KIND < 2.5 && A.w > 0.5; if (!bar_ && !burst) return none(); Solid o; const float2 q = QUAD[i % 6]; const uint n = i / 6, e0 = n % 10, e1 = (e0 + 1) % 10; const float2 f = FLAT10[q.y > 0 ? e1 : e0]; const float s = (n / 10 + q.x) / 16, u = 1 - cos(s * 3.14159), L = 9.0, hw = min(A.x * 0.215, 1.7);
    const float l = (u - 1) * L, end_ = min(1, sqrt(saturate((L - abs(l)) * (L - abs(l) < hw ? 2 * hw - (L - abs(l)) : hw) / (hw * hw)))); float3 p = float3(f.x * hw * end_, f.y * 0.36 * min(1, end_ * 3), l), nn = unit(float3(f.x * 0.36, f.y * (abs(f.y) > 0.8 ? 1.6 : 0.2), 0.0)); float3 x, y, z, m; float shrink = 1;
    if (bar_) { const float f_ = B.x; if (f_ <= 0.02) return none(); const float pop = ss(0.02, 0.45, f_), over = 1 + 0.22 * sin(pop * 3.14159) * (1 - pop) * 2; m = at.xyz + abroad(float3(0, 0, A.z + 3.2 - 10 * (1 - pop * over))); const float lean = 0.06 + 0.10 * (SEED - 0.5); x = X.xyz; z = unit(Z.xyz + X.xyz * lean); x = unit(x - z * dot(x, z)); y = cross(z, x); }
    else { float turns; const float k = A.w > 1.5 ? 1 : 0.55; m = fly(at.xyz + Z.xyz * (A.z + 3.2), float3(0, 0, 50 * k) + B.xyz * 0.28 + (hash3(SEED * 91) - 0.5) * 22 * k + vel.xyz * 0.5, AGE, 1.0, turns); const float a = turns * 9.0 * (SEED > 0.5 ? 1 : -1); const float3 ax = unit(unit(B.xyz + Y.xyz * 0.1) * float3(1, 1, 0) + 1e-4), s_ = unit(cross(D.xyz, ax)); z = unit(Z.xyz * cos(a) + ax * sin(a)); const float lies = ss(1.5, 2.3, AGE); z = unit(lerp(z, unit(z - D.xyz * dot(z, D.xyz) + ax * 0.02), lies)); x = unit(s_ - z * dot(s_, z)); y = cross(z, x); shrink = ss(3.6, 3.1, AGE); }
    o.w = m + (x * p.x + y * p.y + z * p.z) * shrink; o.p = on_screen(o.w); o.n = x * nn.x + y * nn.y + z * nn.z; o.q = float3(p.xy / hw, p.z); o.k = float4(hw, 0, 0, 0); return o;
}
float4 raw_stick(Solid i)
{
    const float3 v = unit(eye.xyz - i.w); float3 n = unit(i.n); if (dot(n, v) < 0) n = -n; const float4 g = N.SampleLevel(wr, float3(i.q.x * 0.9, i.q.y * 0.9, i.q.z * 0.035 + SEED), 0), g2 = N.SampleLevel(wr, float3(i.q.x * 2.6, 0.3, i.q.z * 0.10), 0); const float ring = 0.5 + 0.5 * sin(i.q.x * 9 + g.a * 9); float3 alb = lerp(float3(0.64, 0.44, 0.25), float3(0.42, 0.25, 0.12), saturate(ring * 0.55 + (g2.b - 0.5) * 0.9));
    const float wet = ss(-0.6, -3.4, i.q.z + (g.r - 0.5) * 2.2); alb = lerp(alb, lerp(BLACK * 3, PINK * 0.55, g.g), wet * 0.80); const float3 h = unit(sun.xyz + v), sky = lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5); return float4(alb * (sunc.rgb * saturate(dot(n, sun.xyz) * 0.85 + 0.15) * 0.95 + sky * 0.9 + glow(0.03)) + sunc.rgb * pow(saturate(dot(n, h)), 30) * lerp(0.05, 0.5, wet), 1);
}
/* the pieces: the slab itself, broken. They fill it in the first picture, then they fly */
static const uint CUBE[36] = { 0, 1, 2, 2, 1, 3, 4, 6, 5, 5, 6, 7, 0, 4, 1, 1, 4, 5, 2, 3, 6, 6, 3, 7, 0, 2, 4, 4, 2, 6, 1, 5, 3, 3, 5, 7 };
Solid vs_piece(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    const float big_ = A.w > 1.5 ? 1 : 0; if (KIND < 1.5 || KIND > 2.5 || A.w < 0.5 || i >= 36 || k >= (big_ > 0 ? 150u : 84u)) return none(); const float3 r = hash3(k * 3.31 + SEED * 97), r2 = hash3(k * 7.13 + SEED * 41), r3 = hash3(k * 1.77 + SEED * 13); Solid o; const float large = k < 46 ? 1 : 0, life = 1.7 + 1.5 * r3.x + 0.4 * large; if (AGE >= life) return none();
    const float big = clamp(A.x / 7.3, 0.8, 1.4); float size = (large > 0 ? lerp(2.5, 5.2, r3.y * r3.y) : lerp(0.45, 1.8, r3.y * r3.y)) * big * (A.w > 1.5 ? 1 : 0.8); float3 p = (r - 0.5) * 2; const float ax = r2.x * 3; if (ax < 1.2) p.x = sign(p.x) * 0.9; else if (ax < 2.2) p.y = sign(p.y) * 0.92; else p.z = 0.9; p *= A.xyz - float3(0.5, 0.5, 0.5) * size; const float3 P0 = at.xyz + abroad(p), out_ = unit(abroad(float3(p.xy / A.xy, 0.35 + 0.5 * p.z / A.z)) + (r2 - 0.5) * 0.9);
    const float3 V = big_ > 0 ? out_ * (17 + 36 * r2.y * (1.25 - 0.55 * large)) + B.xyz * (0.25 + 0.55 * r2.z) + float3(0, 0, 14 + 30 * r3.z) + vel.xyz * 0.5 : out_ * (6 + 12 * r2.y) + float3(0, 0, 3 + 13 * r3.z) + vel.xyz * 0.8;
    float turns; const float melt = ss(life, life - 1.2, AGE), rest = size * 0.40 * melt; const float3 m = fly(P0, V, AGE, rest, turns); float3 x, y, z; axes(r2, turns * (4 + 9 * r.y) * (1.6 - large) + r.z * 6, x, y, z); const float lay = ss(1.0, 1.7, AGE); const uint c = CUBE[i]; const float3 j = hash3(c * 11.3 + k * 2.7); float3 l = (float3(c & 1 ? 1 : -1, c & 2 ? 1 : -1, c & 4 ? 1 : -1)) * (0.50 + 0.50 * j) * float3(1, 0.55 + 0.45 * r.x, 0.30 + 0.45 * r.y); size *= lerp(0.25, 1, melt);
    o.w = m + (x * l.x + y * l.y + z * l.z) * size; o.p = on_screen(o.w); o.q = p + l * size; o.k = float4(k, size, melt, large); o.n = l; return o;
}
float4 raw_piece(Solid i)
{
    const float3 v = unit(eye.xyz - i.w), seen = i.w - eye.xyz; float3 n = unit(cross(ddx(seen), ddy(seen))); if (dot(n, v) < 0) n = -n; const float4 m = N.SampleLevel(wr, i.q * 0.16 + SEED, 0), m2 = N.SampleLevel(wr, i.q * 0.55 + i.k.x * 0.1, 0); n = unit(n + (m.rgb - 0.5) * 0.35); const float away = length(seen), px = 1 / pixel_at(away);
    const float3 r = own(n); const float2 off = float2(dot(n, unit(rx.xyz)), dot(n, unit(ry.xyz))) * i.k.y * px * 0.9; const float2 q = clamp(i.p.xy - off, view.xy, view.zw - 1); const float T = exp(-i.k.y * 0.55); const float3 in_ = Pic.Load(int3(q, 0)).rgb * lerp(1, float3(0.34, 0.20, 0.40), 1 - T) * (0.30 + 0.70 * T), sky = lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5), L = sunc.rgb * (saturate(dot(n, sun.xyz)) * 0.7 + 0.20) + sky * 0.75;
    const float pink = i.k.w > 0.5 ? stripes(i.q) : pinks(i.q), white = saturate(ss(0.56, 0.78, m.r * 0.6 + m2.g * 0.55) * 0.75), fr = 0.05 + 0.85 * pow(saturate(1 - dot(n, v)), 4); float3 c = in_ + float3(0.030, 0.008, 0.042) * L * (1 - T) + glow(float3(0.030, 0.007, 0.036)); c = lerp(c, PINK * L * 0.95 + glow(float3(0.10, 0.008, 0.05)), pink * 0.72); c = lerp(c, FROST * L * 0.95, white * 0.62);
    const float3 h = unit(sun.xyz + v); c += mirror(reflect(-v, n), 0.2) * fr * 0.9 + sunc.rgb * pow(saturate(dot(n, h)), 60) * 6 + FROST * sky * pow(saturate(1 - dot(n, v)), 2) * 0.35; return float4(c, 1);
}

/* ================================================================== the popsicle: a ray through a slab of ice */
#define HALF A.xyz
#define GROWN A.w
#define ICE B.x
#define CRACK B.y
float bite(float3 p)      /* teeth were here: below 0 the part that is missing */
{
    const float k = ss(0.55, 0.80, ICE); if (k <= 0) return 9; const float R = min(HALF.x * 0.88, 6.2); const float3 q = float3(p.x * B.z - HALF.x + 0.5, p.y * B.w - HALF.y + 0.5, p.z - HALF.z + 0.5); const float a = atan2(-q.z, -q.x); return length(q * float3(1, 0.60, 1)) - R * k + 0.95 * abs(sin(a * 5.2 + 0.5)) + 0.16 * sin(q.y * 2.6 + a * 3);
}
float slab(float3 p, out float edge)
{
    const float3 h = HALF; const float g = GROWN, hi = h.z * (2 * g - 1), low = -h.z; float3 q = float3(abs(p.xy) - lerp(h.xy * 0.84, h.xy, g), abs(p.z - 0.5 * (hi + low)) - 0.5 * (hi - low)); const float r = min(lerp(1.3, lerp(2.2, min(h.x * 0.58, 4.6), ss(-0.2 * h.z, 0.9 * h.z, p.z)), g), 0.5 * (hi - low));      /* rounder at the top */ edge = max(min(q.x, q.y), max(min(q.y, q.z), min(q.x, q.z)));
    const float side = ss(h.z - 0.5, h.z - 3.6, p.z), gx = exp(-pow((abs(p.x) - 0.34 * h.x) * 1.25, 2)) * step(q.x, q.y), ya = abs(abs(p.y) - 0.36 * h.y), gy = exp(-pow(ya * 1.15, 2)) * step(q.y, q.x); q += r; return length(max(q, 0)) + min(max(q.x, max(q.y, q.z)), 0) - r + 0.60 * side * (gx + gy);
}
float whole(float3 p) { float e; float d = slab(p, e); if (ICE < 1) d += (1 - ICE) * (N.SampleLevel(wr, p * 0.075 + float3(0, 0, -AGE * 0.35) + SEED, 0).r - 0.55) * -2.6; return max(d, -bite(p)); }
/* a break in the ice: a plane, a little torn; how white it is where the ray goes through it, and the line where it comes out */
float broken(float3 p, float3 r, float way, float n, float grain, out float side_)
{
    const float3 e = hash3(n + SEED * 23) - 0.5, w = unit(e + float3(0, 0, 0.001)); const float off = dot(w, (hash3(n * 3.7 + SEED * 11) - 0.5) * HALF * 1.1), s = dot(p, w) - off + (grain - 0.5) * 0.14, line_ = ss(0.06 + 0.09 * CRACK, 0.0, abs(s)) * ss(0.30, 0.62, CRACK * 1.5 + 0.25 - 0.35 * length((p - (hash3(n * 3.7 + SEED * 11) - 0.5) * HALF * 1.1) / HALF)), into = -s / (abs(dot(r, w)) < 0.05 ? 0.05 : dot(r, w));
    side_ = s > 0 ? 1 : 0; float sheet = 0; if (into > 0 && into < way) { const float3 q = p + r * into; const float4 g = N.SampleLevel(wr, q * 0.16 + n, 0); sheet = (0.015 + 0.07 * ss(0.45, 0.8, g.r)) * ss(2.0, 7.0, 13.0 * CRACK - length(q / HALF) * 3.0 + 2.0 * g.g); } return max(line_ * 0.95, sheet);
}
struct Look { float4 c : SV_Target; };
float4 raw_bar(float2 pix)
{
    const float3 f = far_at(pix), v = unit(f), o = own(eye.xyz - at.xyz), d = own(v), h = HALF + 1.3 * (1 - ICE) + 0.05; const float3 inv = 1 / (abs(d) < 1e-5 ? 1e-5 : d), t0 = (-h - o) * inv, t1 = (h - o) * inv, lo = min(t0, t1), hi = max(t0, t1); float t = max(max(lo.x, max(lo.y, lo.z)), 0.05); const float end = min(hi.x, min(hi.y, hi.z)); if (end <= t) return 0;
    const float seen = away_at((int2)pix); if (seen < t) return 0; const float px = pixel_at(1); float best = 9, tb = t; bool hit = false;
    [loop] for (int i = 0; i < 34; i++) { const float s = whole(o + d * t), w = s / (px * t); if (s < max(0.012, 0.35 * px * t)) { hit = true; break; } if (w < best) { best = w; tb = t; } t += s * 0.88; if (t > end) break; }
    float a = 1; if (!hit) { if (best >= 1) return 0; t = tb; a = 1 - best; } if (seen < t) return 0; const bool within = t < 0.4;      /* the eye itself is in the ice */
    const float3 p = o + d * t; const float e_ = max(0.03, px * t); const float2 s_ = float2(1, -1); float3 n = s_.xyy * whole(p + s_.xyy * e_) + s_.yyx * whole(p + s_.yyx * e_) + s_.yxy * whole(p + s_.yxy * e_) + s_.xxx * whole(p + s_.xxx * e_); n = unit(n); if (within) n = -d; else if (dot(n, d) > -0.02) n = unit(n - d * (dot(n, d) + 0.02));
    float edge; slab(p, edge); const float bitten = ss(0.30, 0.02, bite(p)); const float4 n0 = N.SampleLevel(wr, p * 0.055 + SEED, 0), n1 = N.SampleLevel(wr, p * 0.17 + SEED * 3, 0), n2 = N.SampleLevel(wr, p * 0.55, 0); const float3 bump = ((n1.rgb - 0.5) * 0.16 + (n2.rgb - 0.5) * 0.07) * (1 + 2.2 * bitten); const float3 ns = unit(n + bump), N_ = abroad(ns), V = -v; const float tall = p.z / HALF.z * 0.5 + 0.5;
    const float turned = ss(-0.10, 0.10, ICE * 1.35 - tall - (n0.a - 0.5) * 0.45);      /* it freezes from the road upwards */
    const float3 sky = lerp(dn.rgb, up.rgb, N_.z * 0.5 + 0.5), L = sunc.rgb * (saturate(dot(N_, sun.xyz)) * 0.80 + 0.14) + sky * 0.85 + glow(0.02); float3 c = 0;
    if (turned < 1) c = cream(unit(N_ + abroad(n1.rgb - 0.5) * 0.35), V, pinks(p + float3(0, 0, -AGE * 2)), 0.55 + 0.45 * n0.r);
    if (turned > 0) {
        /* what stands in it: the scene behind, bent, and swallowed the more the longer the way through the ice */
        const float3 r = within ? d : unit(d * 0.80 - ns * 0.20), ri = 1 / (abs(r) < 1e-5 ? 1e-5 : r); const float3 far3 = max((-HALF - p) * ri, (HALF - p) * ri); const float whole_ = max(min(far3.x, min(far3.y, far3.z)), 0.1); const float3 P = eye.xyz + v * t; float2 q = pixel_of(P + abroad(r) * min(whole_, 6)); if (any(q < view.xy + 1) || any(q > view.zw - 2)) q = pix; float there = away_at((int2)q); if (there < t) { q = pix; there = seen; }
        const float way = clamp(there - t, 0, whole_), blur = 0.5 + min(0.6 / px / t * 0.035, 2.5); const float3 T = exp(-float3(0.095, 0.150, 0.085) * way); float3 in_ = 0; [unroll] for (int j = 0; j < 4; j++) { const float2 g = clamp(q + (float2(j & 1, j >> 1) - 0.5) * 2 * blur + (n2.rg - 0.5) * blur, view.xy, view.zw - 1); in_ += Pic.Load(int3(g, 0)).rgb; }
        in_ *= (there < t + whole_ + 0.5 ? 1.05 : 0.30) * T;      /* the car in it stands out */ const float through = pow(saturate(dot(v, sun.xyz) * 0.5 + 0.5), 3); in_ += float3(0.0085, 0.0018, 0.0130) * (sunc.rgb * (0.25 + 1.6 * through) + up.rgb * 0.7 + dn.rgb * 0.2) * (1 - exp(-way * 0.10)) + glow(float3(0.010, 0.002, 0.014)) * (1 - exp(-way * 0.16));
        /* stripes of pink: on the far side, and under the skin */
        const float3 lit = sunc.rgb * (0.42 + 0.5 * through) + up.rgb * 0.62 + glow(float3(0.10, 0.03, 0.07)); if (way > whole_ - 0.5) in_ = lerp(in_, PINK * lit * (T * 1.2 + 0.05), stripes(p + r * max(whole_ - 0.6, 0)) * 0.34); const float deep = min(1.3, way * 0.9), str = within ? 0 : stripes(p + r * deep); in_ = lerp(in_, PINK * lit * (0.62 + 0.50 * n1.r), str * (0.34 + 0.50 * ss(0.25, 0.75, n0.r)) * (0.75 + 0.25 * fresh_(p)) * lerp(0.55, 1, ss(-0.55, 0.05, p.z / HALF.z)));      /* (fainter before the car) */
        /* air in it: fine bubbles that rise, at two depths */
        float white = 0; [unroll] for (int m = 0; m < 2; m++) { const float s = m == 0 ? 0.5 : 2.0; if (s > way) break; const float4 b = N.SampleLevel(wr, (p + r * s) * float3(0.50, 0.50, 0.33) + m * 0.31, 0); white += ss(0.90, 0.985, b.g) * ss(0.40, 0.75, n0.r) * (0.50 - 0.2 * m); }
        /* it is about to break: planes of white run through it */
        if (CRACK > 0) { float cell = 0; [loop] for (int k = 0; k < 11; k++) { const float on_ = ss(0, 0.16, CRACK - k * 0.075); if (on_ > 0) { float side_; white = max(white, broken(p, r, way, k + 1.0, n1.r, side_) * on_); cell += side_ * (k * 1.7 + 1); } } in_ *= 1 + (hash(cell + SEED) - 0.45) * 0.9 * CRACK; }      /* each piece between the breaks bends the light in its own way */
        in_ = lerp(in_, FROST * lit * 1.15, saturate(white) * (within ? 0.3 : 0.85));
        /* frost: on its edges, on top, over the bite; fresh it covers all */
        const float fresh = ss(2.0, 0.4, (ICE - 0.5) * 2 + max(AGE - 0.9, 0)) * 0.26, e0 = ss(-1.9, -0.25, edge), cold = e0 * 0.66 + ss(0.80, 1.0, tall) * 0.24 + ss(0.13, 0.02, tall) * 0.40 + fresh + (n0.r - 0.5) * 0.50 + (n1.g - 0.5) * 0.45 + (n2.g - 0.5) * 0.30, fr_ = within ? saturate(ss(0.25, 0.75, length((pix - view.xy) / (view.zw - view.xy) - 0.5) + (n1.r - 0.5) * 0.3)) * 0.7 : ss(0.36, 0.86, cold) * lerp(0.86, 0.60, ss(0.3, 0.9, N_.z)); const float3 frost = FROST * (L * 0.92 + glow(0.015)) * (0.34 + 0.50 * n2.r + 0.45 * n1.g) * lerp(1, 0.72, ss(0.3, 0.9, N_.z));
        const float ridge = ss(0.55, 0.0, abs(sin(atan2(HALF.z - 0.5 - p.z, HALF.x - 0.5 - p.x * B.z) * 5.2 + 0.5))); const float3 inside = lerp(lerp(float3(0.20, 0.085, 0.22), FROST * 0.9, saturate(ridge * 0.55 + ss(0.50, 0.80, n2.r) * 0.55 + (n1.g - 0.5) * 0.5)), PINK * 1.05, stripes(p) * 0.85) * (L * 0.95 + glow(0.03)) * (0.70 + 0.5 * n1.r); in_ = lerp(in_, inside, bitten * 0.86); in_ = lerp(in_, frost, fr_ * (1 - 0.6 * bitten));
        /* its polished skin */
        const float3 hh = unit(sun.xyz + V); const float fres = within ? 0 : (0.07 + 0.80 * pow(saturate(1 - dot(N_, V)), 3.5)) * (1 - 0.75 * fr_) * (1 - 0.8 * bitten), shine = pow(saturate(dot(N_, hh)), 240) * 9 + pow(saturate(dot(N_, hh)), 18) * 0.42, tiny = ss(0.86, 0.95, N.SampleLevel(wr, p * 1.9, 0).g) * pow(saturate(dot(unit(N_ + (n2.brg - 0.5) * 1.5), hh)), 14) * 3; in_ = in_ * (1 - fres) + mirror(reflect(v, N_), 0.25) * fres * 1.35 + FROST * sky * pow(saturate(1 - dot(N_, V)), 2) * 0.09 * (within ? 0 : 1) + sunc.rgb * (shine * (1 - 0.8 * fr_) + tiny) * (within ? 0 : 1);
        c = lerp(c, in_, turned); c = lerp(c, FROST * L * 1.1, 0.85 * turned * (1 - turned) * 4 * (0.4 + n1.r));      /* the line where it turns is white */
    }
    return float4(c * a, a);
}
/* the bar's own part of the picture: the eight corners of its box decide it (rsx_ice_draw.h) */

/* ================================================================== mist, powder, drops */
struct Puff { float4 p : SV_Position; float2 u : U; float2 w : W; nointerpolation float4 k : K; nointerpolation float3 c : C; nointerpolation float2 d : D; };      /* w: how far, how big; k: how thick, a number, how pink, sort: 0 mist, 2 a wet drop that pulls a string */
bool covered(float3 P)      /* does the slab stand before this point? */
{
    const float3 o = own(eye.xyz - at.xyz), d = own(P - eye.xyz), inv = 1 / (abs(d) < 1e-5 ? 1e-5 : d), h = HALF * 0.93, t0 = (-h - o) * inv, t1 = (h - o) * inv, lo = min(t0, t1), hi = max(t0, t1); const float t = max(lo.x, max(lo.y, lo.z)); return t < min(hi.x, min(hi.y, hi.z)) && t > 0 && t < 0.97;
}
Puff vs_puff(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Puff o; o.p = float4(0, 0, -2, 1); o.u = 0; o.w = 0; o.k = 0; o.c = 0; o.d = 0; const float2 q = QUAD[i % 6]; const float3 r = hash3(k * 3.13 + SEED * 57 + 1), r2 = hash3(k * 7.7 + SEED * 31); float3 P, flow = float3(0, 0, 1); float wide = 0, long_ = 1, thick = 0, pink = 0, sort = 0, path = 1e9; o.c = 0.62;
    if (KIND < 0.5) {      /* cold mist along the ropes, drops that fall from them */
        if (k < 26) { const float life = 0.35 + 0.35 * r.x, x = eye.w / life + r.y, t = frac(x) * life, u = t / life, s = lerp(A.x, A.y, hash(floor(x) * 3.7 + k)); if (t > AGE) return o; P = rope_mid(k & 1, s) + (r2 - 0.5) * A.z * 2.2 + float3(0, 0, -5 * t); wide = A.z * (0.8 + 1.5 * sqrt(u)); thick = 0.20 * (1 - u) * ss(0, 0.2, u) * ss(0, 0.02, A.y - A.x); pink = 0.25; }
        else { const float life = 0.40 + 0.35 * r.x, x = eye.w / life + r.y, t = frac(x) * life, s = lerp(A.x, A.y, hash(floor(x) * 5.1 + k)); if (t > AGE) return o; const float3 d = unit(bez(k & 1, s + 0.01) - bez(k & 1, s)), V = d * 40 + (r2 - 0.5) * 30; P = rope_mid(k & 1, s) + V * t - float3(0, 0, 30 * t * t); flow = unit(V - float3(0, 0, 60 * t)); wide = 0.14 + 0.30 * r.z * r.z; long_ = 1.8 + 2 * r2.x; thick = ss(life, life * 0.7, t); sort = 2; pink = r2.y > 0.55 ? 1 : 0; } }
    else if (KIND < 1.5) {      /* cold air runs down its sides and creeps over the road */
        if (k >= 44 || ICE <= 0.1) return o; const float life = 1.3 + 1.1 * r.x, x = eye.w / life + r.y, t = frac(x) * life, u = t / life; if (t > AGE - 0.2) return o; const float3 g = hash3(floor(x) * 5.3 + k); const bool on_x = g.x * (HALF.x + HALF.y) > HALF.x; const float s = g.y * 2 - 1, sg = g.z > 0.5 ? 1 : -1, fall = ss(0, 0.55, u), out_ = 0.6 + 6.5 * ss(0.35, 1, u); const float3 l = on_x ? float3(sg * (HALF.x + out_), s * HALF.y, lerp(HALF.z * (r.z * 0.5 - 0.9), -HALF.z + 0.8, fall)) : float3(s * HALF.x, sg * (HALF.y + out_), lerp(HALF.z * (r.z * 0.5 - 0.9), -HALF.z + 0.8, fall));
        P = at.xyz + abroad(l) - vel.xyz * t * 0.30; wide = (1.1 + 2.9 * u) * (0.8 + 0.5 * r2.x); thick = 0.30 * ss(0, 0.25, u) * pow(1 - u, 0.9) * ICE; if (covered(P)) return o; }
    else if (KIND < 2.5) {
        const float t = AGE; if (A.w < 0.5) {      /* cream splashes over him */
            if (k < 10) { const float u = t / (0.30 + 0.25 * r.x); if (u >= 1) return o; P = at.xyz + unit(r2 - 0.5) * (2 + 7 * u); wide = 1.5 + 3 * u; thick = 0.35 * (1 - u); pink = 0.5; }
            else { const float life = 0.5 + 0.6 * r.x; if (t >= life) return o; const float a = r.y * TAU; const float3 d = float3(cos(a), sin(a), 0), V = d * (14 + 30 * r.z) + float3(0, 0, 12 + 26 * r2.x) + B.xyz * 0.35 + vel.xyz; P = at.xyz + d * 3 + V * t - float3(0, 0, 30 * t * t); flow = unit(V - float3(0, 0, 60 * t)); path = length(V) * t; wide = (0.22 + 0.75 * r2.y * r2.y) * ss(life, life - 0.2, t); long_ = 1.7 + 2.6 * r2.z; thick = 1; sort = 2; pink = r2.x > 0.55 ? 1 : 0; } }
        else {      /* it bursts: powder of ice in all directions, low and wide, then a veil that sinks */
            const float big = A.w > 1.5 ? 1 : 0.5; if (k >= (big > 0.9 ? 64u : 30u)) return o; const float life = (0.45 + 0.85 * r.x) * (0.6 + 0.4 * big), u = t / life; if (u >= 1) return o; const float3 b = (hash3(k * 9.1 + SEED * 7) - 0.5) * 1.5; const float a = r.y * TAU; const float3 d = unit(float3(cos(a), sin(a), 0.15 + 1.1 * r.z * r.z)); P = at.xyz + abroad(b * HALF) + (d * (26 + 34 * r2.x) + B.xyz * 0.45) * big * (1 - exp(-3.4 * t)) / 3.4 * 1.6 - float3(0, 0, 3.5 * t * t) + vel.xyz * t * 0.4; P.z = max(P.z, dot(C.xyz, float3(0, 0, 1)) + 0.5); wide = (1.9 + 5.2 * sqrt(u)) * big * (0.7 + 0.6 * r2.y); thick = 0.50 * pow(1 - u, 1.6) * ss(0, 0.03, t + 0.012); pink = r2.z > 0.60 ? 0.60 : 0.08; o.c = float3(0.70, 0.76, 0.90); } }
    else { if (k >= 20 || AGE > 0.9) return o; const float life = 0.35 + 0.5 * r.x; const float t = AGE; if (t >= life) return o; const float a = r.y * TAU; const float3 V = (X.xyz * cos(a) + Y.xyz * sin(a)) * (7 + 20 * r.z) + Z.xyz * (8 + 18 * r2.x); P = at.xyz + V * t - float3(0, 0, 30 * t * t); flow = unit(V - float3(0, 0, 60 * t)); path = length(V) * t; wide = (0.18 + 0.5 * r2.y * r2.y) * ss(life, life - 0.15, t); long_ = 1.6 + 2 * r2.z; thick = 1; sort = 2; pink = r2.x > 0.5 ? 1 : 0; }
    const float3 e = P - eye.xyz; const float away = length(e); if (away < wide * 0.6 + 0.7) return o; const float2 g = float2(q.x * 2 - 1, q.y); float3 s, v; if (sort > 0.5) { v = flow; s = unit(cross(flow, e / away)); const float seen = sqrt(saturate(1 - pow(dot(flow, e / away), 2))); long_ = lerp(1, long_, seen); v = cross(s, e / away); v = dot(v, flow) < 0 ? -v : v; long_ = min(long_, 1 + 0.5 * path / max(wide, 1e-3)); wide = max(wide, pixel_at(away) * 0.8); thick *= ss(4, 10, away); } else { s = unit(cross(e, float3(0, 0, 1))); v = cross(s, e / away); const float w = r.x * TAU + eye.w * (r.y - 0.5) * 1.1, sw = sin(w), cw = cos(w); const float3 s1 = s * cw + v * sw; v = v * cw - s * sw; s = s1; }
    P += s * g.x * wide + v * g.y * wide * long_; o.p = on_screen(P); o.u = g; o.w = float2(away, wide); o.k = float4(thick * ss(wide * 0.5 + 1, wide + 6, away), r.z + k * 0.31, pink, sort); const float2 l = float2(dot(sun.xyz, s), dot(sun.xyz, v)); o.d = sort > 1.5 ? l : (l * sun.w + float2(dot(s, float3(0, 0, 0.6)), dot(v, float3(0, 0, 0.6)))); return o;
}
float4 raw_puff(Puff i)
{
    const float end = away_at((int2)i.p.xy), r2 = dot(i.u, i.u); if (r2 >= 1 || i.k.x <= 0) return 0;
    if (i.k.w > 1.5) {      /* a drop with a round head and the string it pulls behind it */
        if (i.w.x > end + 0.2) return 0; const float y = i.u.y * 0.5 + 0.5, hw = lerp(0.14, 1, pow(y, 1.9)) * sqrt(saturate((1 - y) * 4.5)) * (0.9 + 0.18 * sin(y * 11 + i.k.y * 30)), x = i.u.x - 0.18 * (1 - y) * sin(y * 6 + i.k.y * 23), q = x / max(hw, 0.02), a = ss(1.0, 0.72, abs(q)); if (a <= 0) return 0; const float b = sqrt(saturate(1 - q * q)); const float2 m = float2(q, (y - 0.7) * 0.8); const float lit = saturate(dot(m, i.d) * 0.8 + 0.45 * b + 0.10), spec = pow(saturate(dot(unit(float3(m - 0.6 * i.d, b)), float3(0, 0, 1))), 24); const float3 alb = lerp(BLACK * 1.6, PINK, i.k.z);
        return float4((alb * (sunc.rgb * lit * 0.9 + lerp(dn.rgb, up.rgb, 0.65)) + spec * (sunc.rgb * 0.45 + up.rgb * 0.20)) * a, a) * i.k.x; }
    const float bulge = sqrt(1 - r2); const float3 w0 = float3(i.u * 0.22 + i.k.y, i.k.y * 0.7 + eye.w * 0.06); const float4 n = N.SampleLevel(wr, w0, 0); const float3 w1 = float3(i.u * 0.58 + i.k.y * 1.7 + (n.gb - 0.5) * 0.25, i.k.y + eye.w * 0.10); const float4 n1 = N.SampleLevel(wr, w1, 0), n2 = N.SampleLevel(wr, float3(i.u * 1.4 - i.k.y, i.k.y), 0); const float lump = n.r * 0.42 + n1.r * 0.36 + n2.g * 0.22, a = saturate((bulge + (lump - 0.58) * 1.7) * 1.1) * ss(0, 0.6, 1 - r2) * i.k.x * saturate((end - i.w.x) / (i.w.y * 0.6) + 0.35);
    const float2 l = i.d * 0.16; const float lit = saturate(0.5 + (lump - (N.SampleLevel(wr, w0 + float3(l * 0.24, 0), 0).r * 0.42 + N.SampleLevel(wr, w1 + float3(l * 0.62, 0), 0).r * 0.36 + n2.g * 0.22)) * 4 + 0.30 * dot(i.u, i.d)); return float4(lerp(i.c, PINK * 0.8, i.k.z) * (sunc.rgb * (0.16 + 0.58 * lit) + lerp(dn.rgb, up.rgb, 0.45 + 0.55 * lit) * 0.95 + glow(0.02)) * a, a);
}

/* ================================================================== glitter: crystals in the air that flash as they turn */
struct Spark { float4 p : SV_Position; float2 u : U; float3 c : C; float w : W; };
Spark vs_spark(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Spark o; o.p = float4(0, 0, -2, 1); o.u = 0; o.c = 0; o.w = 0; const float2 q = QUAD[i % 6]; const float3 r = hash3(k * 1.37 + SEED * 300), r2 = hash3(k * 2.91 + SEED * 71); float3 P; float bright = 1, wide = 0.05, big = 1;
    if (KIND < 0.5) return o;
    if (KIND < 1.5) { if (k >= 70 || ICE < 0.6) return o; const float life = 1.0 + 1.2 * r.x, x = eye.w / life + r.y, t = frac(x) * life, u = t / life; const float3 g = hash3(floor(x) * 3.3 + k) * 2 - 1; const float3 l = g * (HALF + 2.5); if (all(abs(l) < HALF)) P = at.xyz + abroad(l * (HALF.x + 0.1) / max(abs(l.x), 0.2)); else P = at.xyz + abroad(l); P += float3(sin(eye.w + k) * 0.5, 0, -1.5 * t); if (covered(P)) return o; bright = sin(u * 3.14159) * pow(abs(sin(eye.w * (5 + 9 * r2.x) + k)), 12) * 1.1; }
    else if (KIND < 2.5) {
        if (A.w < 0.5 || k >= (A.w > 1.5 ? 320u : 120u)) return o; if (k == 0) { if (AGE > 0.13) return o; P = at.xyz; big = A.w > 1.5 ? 12 : 6; bright = 0.55 * ss(0.13, 0.02, AGE); wide = 0; } else { const float life = 0.6 + 1.3 * r.x, k_ = A.w > 1.5 ? 1 : 0.45; if (AGE >= life) return o; const float a = r.y * TAU, t = AGE; const float3 V = (float3(cos(a), sin(a), 0) * (14 + 60 * r2.x) + float3(0, 0, 8 + 62 * r.z) + B.xyz * 0.5) * k_, b = (r2 - 0.5) * 1.8 * HALF; const float dr = (1 - exp(-1.6 * t)) / 1.6; P = at.xyz + abroad(b) + V * dr - float3(0, 0, 14 * t * t); bright = ss(life, life * 0.5, t) * (0.12 + 1.9 * pow(abs(sin(t * (9 + 23 * r2.y) + k)), 8)); wide = 0.05 + 0.05 * r2.z; } }
    else return o;
    const float3 e = P - eye.xyz; const float away = length(e), w = wide > 0 ? max(wide * 2.4, pixel_at(away) * 2.6) : big; const float3 s = unit(cross(e, float3(0, 0, 1))), v = cross(s, e / away); const float2 g = float2(q.x * 2 - 1, q.y); P += (s * g.x + v * g.y) * w; o.p = on_screen(P); o.u = g; o.w = away - (wide > 0 ? 0 : 6); o.c = (sunc.rgb * 1.2 + up.rgb * 0.8 + glow(0.35)) * lerp(float3(1, 1, 1), float3(1, 0.45, 0.75), r2.z > 0.6) * bright * ss(3, 9, away); return o;
}
float4 raw_spark(Spark i) { const float r2 = dot(i.u, i.u), g = saturate(1 - r2); const float ray = exp(-abs(i.u.x) * 22) * exp(-abs(i.u.y) * 3.5) + exp(-abs(i.u.y) * 22) * exp(-abs(i.u.x) * 3.5); return float4(i.c * (exp(-r2 * 26) * 1.6 + ray * 0.45 + 0.05 * g) * g * step(i.w - 0.3, away_at((int2)i.p.xy)), 0); }

/* no pixel of these is ever "not a number" */
float4 fit(float4 c) { const uint4 b = asuint(c) & 0x7FFFFFFFu; return clamp(float4(b.x < 0x7F800000u ? c.x : 0, b.y < 0x7F800000u ? c.y : 0, b.z < 0x7F800000u ? c.z : 0, b.w < 0x7F800000u ? c.w : 0), 0, 8000); }
Lay ps_ground(Flat a) { Lay o = raw_ground(a); o.c = fit(o.c); o.k = min(fit(o.k), 100); return o; }
float4 ps_rope(Solid i) : SV_Target { return fit(raw_rope(i)); }
float4 ps_heap(Solid i) : SV_Target { return fit(raw_heap(i)); }
float4 ps_stick(Solid i) : SV_Target { return fit(raw_stick(i)); }
float4 ps_piece(Solid i) : SV_Target { return fit(raw_piece(i)); }
float4 ps_bar(Flat a) : SV_Target { float4 c = fit(raw_bar(a.p.xy)); c.a = saturate(c.a); return c; }
float4 ps_puff(Puff i) : SV_Target { float4 c = fit(raw_puff(i)); c.a = saturate(c.a); return c; }
float4 ps_spark(Spark i) : SV_Target { return fit(raw_spark(i)); }
/* for upscalers: where something is drawn that no motion is known of, 0..1 */
float4 ps_cover(Solid i) : SV_Target { return i.p.z <= D0.Load(int3(i.p.xy, 0)) + 2e-6 ? 0.85 : 0; }
float4 ps_cover_puff(Puff i) : SV_Target { return saturate(raw_puff(i).a * 1.2); }
float4 ps_cover_bar(Flat a) : SV_Target
{
    const float3 v = unit(far_at(a.p.xy)), o = own(eye.xyz - at.xyz), d = own(v), inv = 1 / (abs(d) < 1e-5 ? 1e-5 : d), t0 = (-HALF - o) * inv, t1 = (HALF - o) * inv, lo = min(t0, t1), hi = max(t0, t1); const float t = max(lo.x, max(lo.y, lo.z)); return t < min(hi.x, min(hi.y, hi.z)) && hi.x > 0 && hi.y > 0 && hi.z > 0 && t < away_at((int2)a.p.xy) ? 0.6 : 0;
}
