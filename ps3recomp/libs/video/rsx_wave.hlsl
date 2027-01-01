// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Thumper's Sound Wave (rsx_wave_draw.h): two towers of speakers that come out of his trunk, and two waves of sound that run down the street: they bend the picture behind them, the road heaves under them like water, slabs and dust fly up. World in feet, z up; light as the scene of the title has it, before exposure and tone curve. rsx_wave_hlsl.h is made from this file by tools/hlsl_text.py. */
cbuffer S : register(b0) {
    float4 eye;       /* w: a clock, seconds */
    float4 r0, rx, ry;/* the far point behind pixel p of the scene, seen from the eye: r0 + rx * p.x + ry * p.y; 1 / (z * r0.w + rx.w) = the share of the far distance that depth z stands for */
    float4 pic, part; /* the scene: w h; w: the number of the picture */
    float4 view;      /* the player's part of the scene: x0 y0 x1 y1 */
    float4 vp0, vp1, vp2, vp3;      /* world to clip, row vectors */
    float4 sun;       /* towards it; w: its share of the light on level ground */
    float4 sunc, up, dn;            /* sunlight, light from above, from below */
    float4 at, X, Y, Z, disp, a, b, c, reach0, reach1;      /* rsx_wave_params.h */
    float4 G[56];     /* the ground on its way */
};
Texture3D<float4> N : register(t0);      /* r billows, g cells, b fine and a broad waves (storm_noise) */
Texture2D<float> D0 : register(t1);      /* the title's depth */
Texture2D<float4> K : register(t2);      /* the scene as it was before */
SamplerState wr : register(s0);
SamplerState cl : register(s1);
static const float TAU = 6.2831853;
static const float3 LUM = float3(0.3, 0.6, 0.1);
static const float3 PINK = float3(3.1, 0.34, 1.75), PURPLE = float3(1.05, 0.26, 3.3), HOT = float3(3.6, 2.2, 3.4), GOLD = float3(0.83, 0.53, 0.16);
static const float BOW = 1.0 / 100, LEAN = 0.20;      /* a crest is bent like the front of a real wave: its middle runs ahead, and its top hangs over */
#define KIND at.w
#define SEED X.w
#define AGE Y.w
float ss(float a_, float b_, float x) { x = saturate((x - a_) / (b_ - a_)); return x * x * (3 - 2 * x); }
float share(float z) { return 1.0 / (z * r0.w + rx.w); }
float3 far_at(float2 p) { return r0.xyz + rx.xyz * p.x + ry.xyz * p.y; }
float away_at(float2 p) { return length(far_at(p)) * share(D0.Load(int3(p, 0))); }      /* so far away is what one sees there */
float hash(float n) { return frac(sin(n * 12.9898 + 4.1414) * 43758.5453); }
float3 hash3(float n) { return float3(hash(n), hash(n + 57.31), hash(n + 113.7)); }
float3 unit(float3 v) { return v / max(length(v), 1e-6); }
float4 on_screen(float3 p) { float4 o = p.x * vp0 + p.y * vp1 + p.z * vp2 + vp3; o.z = 0.5 * (o.z + o.w); return o; }
float2 pixel_of(float3 p) { const float4 o = on_screen(p); const float2 n = o.xy / max(o.w, 0.05); return float2(lerp(view.x, view.z, n.x * 0.5 + 0.5), lerp(view.y, view.w, 0.5 - 0.5 * n.y)); }
float pixel_at(float away) { return away * length(ry.xyz) / max(length(r0.xyz + rx.xyz * pic.x * 0.5 + ry.xyz * pic.y * 0.5), 1e-3); }      /* feet a pixel is wide so far away */
float3 abroad(float3 v) { return X.xyz * v.x + Y.xyz * v.y + Z.xyz * v.z; }
float3 own(float3 v) { return float3(dot(v, X.xyz), dot(v, Y.xyz), dot(v, Z.xyz)); }
float4 fit(float4 v) { const uint4 q = asuint(v) & 0x7FFFFFFFu; return clamp(float4(q.x < 0x7F800000u ? v.x : 0, q.y < 0x7F800000u ? v.y : 0, q.z < 0x7F800000u ? v.z : 0, q.w < 0x7F800000u ? v.w : 0), 0, 8000); }
static const float2 QUAD[6] = { float2(0, -1), float2(0, 1), float2(1, -1), float2(1, -1), float2(0, 1), float2(1, 1) };
struct Flat { float4 p : SV_Position; };
Flat vs(uint i : SV_VertexID) { Flat o; o.p = float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); return o; }

/* ================================================================== the wave's own space: x to its right, y the way it has run, z over the place where it began */
float half_at(float y) { const float u = saturate(y / b.z); return lerp(b.x, b.y, u * (2 - u)); }
float ground_at(float2 p)
{
    const float v = clamp(p.y / 10, 0, 30.999), u = clamp((p.x / half_at(p.y) * 0.5 + 0.5) * 6, 0, 5.999); const uint2 q = uint2(u, v); const float2 f = float2(u, v) - q; const uint k = q.y * 7 + q.x; return lerp(lerp(G[k / 4][k % 4], G[(k + 1) / 4][(k + 1) % 4], f.x), lerp(G[(k + 7) / 4][(k + 7) % 4], G[(k + 8) / 4][(k + 8) % 4], f.x), f.y);
}
float reach_at(float2 p) { const float u = clamp((p.x / half_at(p.y) * 0.5 + 0.5) * 6, 0, 5.999); const uint q = (uint)u; const float l = q < 4 ? reach0[q] : reach1[q - 4], r = q + 1 < 4 ? reach0[q + 1] : reach1[q - 3]; return lerp(l, r, u - q); }
float runs_at(float2 p) { return ss(3, -7, p.y - reach_at(p)) * ss(half_at(p.y) + 1.5, half_at(p.y) - 5, abs(p.x)); }      /* 0..1: does the wave get there, beside houses and its own ends */
/* how high the road stands there now: swells behind each front */
static const float MOST = 3.4;
float swell_at(float2 p)
{
    float h = 0; [unroll] for (int w = 0; w < 2; w++) { const float x = a[w] - p.x * p.x * BOW - p.y; if (x < -1.5 || c[w] <= 0) continue; h += c[w] * (w ? 1.9 : 1.55) * ss(-1.5, 2.5, x) * exp(-x / (w ? 21.0 : 33.0)) * sin(TAU * x / (w ? 8.5 : 12.5)); } return h * runs_at(p) * ss(3, 15, p.y);
}
/* One crest: crossed by the view's ray at t. What it does to the picture (pixels) and its light. It is half a bubble on the road: rings run outwards over it as over water, and its rim beats like the line of a loudspeaker's tone. */
struct Seen { float2 shift; float3 light; float cover, near, glass; };
void crest(inout Seen o, float3 E, float3 D, float t, float end, int w, int k, float str)
{
    const float3 h = E + D * t; const float W = half_at(h.y); if (abs(h.x) >= W * 1.06) return; const float z = h.z - ground_at(h.xy), H = b.w * (1 - 0.07 * k); if (z < -1.5 || z > H * 1.12) return;
    const float2 m = float2(h.x / W, max(z, 0) / H); const float r = length(m), an = atan2(m.y, m.x), clock = AGE * (w ? 30 : 21), up_ = sin(an), R = 0.965; if (r >= 1.06) return; const float wd = max(0.0048, 1.1 * pixel_at(t) / H), beat_ = (w ? 0.040 : 0.028) * (0.25 + 0.75 * up_);
    float core = 0, glow = 0, edge = 0; [unroll] for (int f = 0; f < 3; f++) {      /* its rim: three lines of light that swing like the needle of a loud tone */
        const float s_ = sin(an * (8 + 5 * f) + AGE * (17 - 12 * f) + k * 1.3 + f) * 0.5 + sin(an * (27 + 16 * f) - AGE * (37 + 9 * f) + f * 2.1) * 0.32 + sin(an * (71 + 23 * f) + AGE * 61) * 0.18, d = abs(r - R - beat_ * (1 - 0.15 * f) * s_); if (f == 0) edge = R + beat_ * s_; core += exp(-d * d / (wd * wd)) * (1 - 0.28 * f); glow += exp(-d * (f ? 42 : 26)) * (1 - 0.3 * f); }
    const float touch = saturate((end - t) * abs(D.y) * 0.45), on_ = ss(3, -7, h.y - reach_at(h.xy)) * ss(1.5, 11, t) * str, body_ = ss(edge, edge - 0.05, r) * on_; if (on_ <= 0.002) return;
    const float rings = w ? 9 : 6, wide = TAU * rings / max(W, H), thin = ss(1.1, 0.3, wide * pixel_at(t)); float sn, cs; sincos(r * rings * TAU - clock, sn, cs); const float2 out_ = unit(float3(m.x / W, m.y / H, 0)).xy; const float lip = ss(R - 0.22, R - 0.04, r), strong = (0.55 + 1.9 * lip) * (w ? 0.85 : 1);
    const float2 bend = out_ * (sn * thin * strong + 0.8 * lip); const float3 P = eye.xyz + abroad(D) * t; const float2 P0 = pixel_of(P), P1 = pixel_of(P + X.xyz * bend.x * 1.35 + float3(0, 0, bend.y * 1.35)); o.shift += (P1 - P0) * body_; o.glass += sn * thin * strong * 0.20 * body_;
    const float line_ = pow(saturate(0.5 + 0.5 * cs), 10) * thin + 0.12 * (1 - thin), halo = pow(saturate((r - R + 0.42) / 0.42), 2.2); const float mix_ = saturate(0.5 + 0.5 * sin(an * 2 + r * 4 - AGE * 6 + 1.1 * k)); const float3 tint = lerp(PINK, PURPLE, mix_);
    o.light += (tint * (0.22 * line_ * (0.35 + 0.65 * r) + 0.17 * halo + 0.010) * body_ + (tint * glow * 0.34 + lerp(tint, HOT, 0.72) * core * (w ? 1.5 : 1.15)) * on_) * (w ? 1.35 : 1) * touch * ss(1.06, 1.0, r); o.cover = max(o.cover, saturate(body_)); o.near = min(o.near, t);
}
void wave_of(inout Seen o, float3 E, float3 D, float end, int w)
{
    if (c[w] <= 0 || a[w] <= 0) return; const float gF = ground_at(float2(0, a[w])); const int most = w ? 4 : 3; const float gap = w ? 4.6 : 9.5;
    [loop] for (int k = 0; k < most; k++) {      /* y = F - BOW x x + LEAN z along the ray: two places at most */
        const float F = a[w] - gap * k; if (F <= 0) break; const float A = BOW * D.x * D.x, B = D.y + 2 * BOW * E.x * D.x - LEAN * D.z, C = E.y - F + BOW * E.x * E.x - LEAN * (E.z - gF), q2 = B * B - 4 * A * C; if (q2 < 0) continue; const float q = -0.5 * (B + (B < 0 ? -1 : 1) * sqrt(q2)), str = c[w] * (k == 0 ? 1 : k == 1 ? 0.62 : k == 2 ? 0.40 : 0.26);
        const float2 T = float2(abs(q) > 1e-5 ? C / q : -1, A > 1e-6 ? q / A : -1); [loop] for (int m = 0; m < 2; m++) if (T[m] > 1.5 && T[m] < end) crest(o, E, D, T[m], end, w, k, str); }
}
Seen look_through(float2 p, out float3 D, out float end)
{
    Seen o; o.shift = 0; o.light = 0; o.cover = 0; o.glass = 0; o.near = 1e6; const float3 f = far_at(p); const float l = length(f); end = l * share(D0.Load(int3(p, 0))); D = own(f / l); const float3 E = own(eye.xyz - at.xyz); wave_of(o, E, D, end, 0); wave_of(o, E, D, end, 1); const float most = 0.10 * pic.y, s = length(o.shift); if (s > most) o.shift *= most / s; return o;
}
/* The road as it stands now: which place of it one sees at pixel p (q: where that is in the picture as it was), how much lighter or darker it is there, the light of the wave on it. */
bool heaves(float2 p, out float2 q, out float mul, out float3 add)
{
    q = p; mul = 1; add = 0; const float3 f = far_at(p); const float l = length(f), end = l * share(D0.Load(int3(p, 0))); const float3 D = own(f / l), E = own(eye.xyz - at.xyz), S_ = E + D * end; if (S_.y < 0 || S_.y > max(a.x, a.y) + 24 || abs(S_.x) > half_at(S_.y) + 12) return false;
    const float hS = S_.z - ground_at(S_.xy), hE = E.z - ground_at(S_.xy); if (hS > MOST || hS < -3 || hE - hS < 1) return false; const float ta = max(end * (hE - MOST) / (hE - hS), 0), tb = hS > 0.9 ? end : end * (1 + 0.7 * MOST / (hE - hS)); float t0 = ta, e0 = 1, t1 = -1; const int STEPS = 14;
    [loop] for (int i = 0; i <= STEPS; i++) { const float t = lerp(ta, tb, i / (float)STEPS); const float3 h = E + D * t; const float e = h.z - ground_at(h.xy) - swell_at(h.xy); if (e <= 0) { t1 = i ? lerp(t0, t, e0 / max(e0 - e, 1e-4)) : t; break; } t0 = t; e0 = e; } if (t1 < 0) return false;
    const float3 h = E + D * t1; const float2 e = float2(0.35, 0); const float s0 = swell_at(h.xy), dy = (swell_at(h.xy + e.yx) - s0) / e.x, dx = (swell_at(h.xy + e.xy) - s0) / e.x; if (abs(s0) + abs(dy) + abs(dx) < 0.003) return false;
    const float3 Q = at.xyz + X.xyz * h.x + Y.xyz * h.y + float3(0, 0, ground_at(h.xy)); const float2 q_ = pixel_of(Q); const float4 cs = on_screen(Q); if (cs.w > 1 && all(q_ > view.xy + 1) && all(q_ < view.zw - 1)) { const float there = away_at(q_), is = length(Q - eye.xyz); if (abs(there - is) < 1.5 + 0.05 * is) q = q_; }
    const float3 n = unit(X.xyz * -dx + Y.xyz * -dy + float3(0, 0, 1)); mul = lerp(1, clamp(saturate(dot(n, sun.xyz)) / max(sun.z, 0.25), 0.25, 2.0), sun.w * 0.85) * clamp(1 + 0.16 * s0, 0.6, 1.3) * lerp(1, n.z, 0.5);
    [unroll] for (int w = 0; w < 2; w++) { const float x = a[w] - h.x * h.x * BOW - h.y; if (c[w] > 0 && x > -2) add += lerp(PINK, PURPLE, 0.3 + 0.3 * w) * c[w] * exp(-max(x, 0) / 20) * (saturate(-dy * 1.5) * 0.50 + pow(saturate(-dy), 4) * 0.6) * runs_at(h.xy); } return true;
}
float4 raw_bend(Flat i)
{
    const float2 p = i.p.xy; float3 D; float end; Seen o = look_through(p, D, end); float2 p2 = clamp(p + o.shift, view.xy + 1, view.zw - 1); if (o.near < 1e5 && away_at(p2) < o.near - 0.5) { p2 = p; o.shift *= 0; }      /* what stands before the wave is not bent */
    float2 q; float mul; float3 add; const bool h = heaves(p2, q, mul, add); clip(!h && o.cover <= 0.002 ? -1 : 1); const float2 split = o.shift * 0.16; float3 s; s.g = K.SampleLevel(cl, q / pic.xy, 0).g; s.r = K.SampleLevel(cl, clamp(q + split, view.xy + 1, view.zw - 1) / pic.xy, 0).r; s.b = K.SampleLevel(cl, clamp(q - split, view.xy + 1, view.zw - 1) / pic.xy, 0).b;
    return float4(s * mul * clamp(1 + o.glass, 0.55, 1.6) * (1 - 0.08 * o.cover) + (add + o.light) * disp.rgb, 1);
}

/* ================================================================== light on what is round them */
struct Lay { float4 c : SV_Target0; float4 k : SV_Target1; };
bool surface(float2 p, out float3 P, out float3 n)
{
    P = n = 0; const int2 q = (int2)p; const float z = D0.Load(int3(q, 0)); if (z > 0.99999) return false; const float3 f = far_at(p), m = f * share(z), l = far_at(p - float2(1, 0)) * share(D0.Load(int3(q - int2(1, 0), 0))), r = far_at(p + float2(1, 0)) * share(D0.Load(int3(q + int2(1, 0), 0))), u = far_at(p - float2(0, 1)) * share(D0.Load(int3(q - int2(0, 1), 0))), w = far_at(p + float2(0, 1)) * share(D0.Load(int3(q + int2(0, 1), 0)));
    const float3 dx = dot(l - m, l - m) < dot(r - m, r - m) ? m - l : r - m, dy = dot(u - m, u - m) < dot(w - m, w - m) ? m - u : w - m; n = unit(cross(dy, dx)); if (dot(n, f) > 0) n = -n; P = eye.xyz + m; return true;
}
static const float3 BOX = float3(1.5, 1.1, 1.42);      /* half a cabinet */
void tower_at(float side, float j, out float3 P, out float size, out float roll)      /* cabinet j of the tower on that side, in the car's space */
{
    const float o = a.x, a1 = ss(0, 0.34, o), a2 = ss(0.24, 0.70, o), u = saturate((o - 0.44 - 0.11 * j) / 0.20), a3 = j < 0.5 ? 1 : u * (1 + 0.5 * (1 - u) * u); size = lerp(0.38, 1, a2); roll = side * (0.9 * sin(3.1416 * a2) + 0.075 * a2); const float3 P0 = float3(side * 1.57, -8.1, -1.75 + 2.7 * a1), P1 = float3(side * 5.85, -7.0, b.y + BOX.z + 0.45);
    P = lerp(P0, P1, a2) + float3(0, 0, 2.0 * sin(3.1416 * a2)); const float h = j * 2 * BOX.z * size * a3; P += float3(sin(roll), 0, cos(roll)) * h; P.y -= a.w * (0.35 + 0.25 * j); P += 0.022 * a.z * sin(eye.w * float3(151, 173, 139) + j * 2 + side); size *= 1 - (0.03 * j + (j > 0.5 ? 0.15 : 0)) * saturate(1 - a3);
}
Lay raw_light(Flat i)
{
    Lay o; o.c = 0; o.k = 1; float3 P, n; if (!surface(i.p.xy, P, n)) return o; const float E = max(dot(up.rgb * 0.8 + sunc.rgb * sun.z * 0.35, LUM), 0.10 * disp.w); float3 l = 0, line_ = 0; const float3 q = own(P - at.xyz), m = own(n);
    if (KIND < 0.5) { [unroll] for (int w = 0; w < 2; w++) {      /* the nearest place of the sheet */
            if (c[w] <= 0 || a[w] <= 0) continue; const float W = half_at(a[w]), sx = clamp(q.x, -W, W), g = ground_at(float2(sx, a[w])), sz = clamp(q.z, g + 1, g + 0.7 * b.w); const float3 s = float3(sx, a[w] - sx * sx * BOW + LEAN * (sz - g), sz) - q; const float dd = dot(s, s), far_ = w ? 62 : 52, v = saturate(1 - dd / (far_ * far_)); const float3 tint = lerp(PINK, PURPLE, 0.25 + 0.25 * sin(q.x * 0.1 + AGE * 4)) * (w ? 1.5 : 1);
            l += tint * 330 * c[w] * v * v * (0.28 + 0.72 * saturate(dot(m, s) * rsqrt(max(dd, 0.01)))) / (dd + 55); const float h = q.z - ground_at(q.xy), x = abs(q.y - (a[w] - q.x * q.x * BOW + LEAN * h)); if (h < 0.8 * b.w) { line_ += lerp(tint, HOT, 0.45) * c[w] * runs_at(q.xy) * (0.75 * exp(-x * x / 0.35) + 0.16 * exp(-x / 2.0)); }
            const float be = a[w] - q.x * q.x * BOW - q.y; if (be > 0 && be < 60 && h < 1.2 && m.z > 0.6) { const float4 n1 = N.SampleLevel(wr, float3(P.xy * 0.021, 0.37 + w * 0.3), 0), n2 = N.SampleLevel(wr, float3(P.xy * 0.067 + n1.gb * 0.2, 0.71), 0); const float v1 = abs(n1.r - 0.5), v2 = abs(n2.r - 0.5), some = ss(0.40, 0.62, n1.g + 0.25 * (n2.g - 0.5)), th = clamp(0.0016 * pixel_at(length(P - eye.xyz)) / 0.012, 0.0022, 0.012), hot_ = max(ss(th * 2.5, th * 0.5, v1), ss(th * 3, th * 0.7, v2) * some), ve = hot_ + 0.16 * (exp(-v1 * 45) + exp(-v2 * 38) * some); line_ += lerp(tint, HOT, 0.6 * hot_) * ve * ss(0, 1.5, be) * exp(-be / (w ? 17.0 : 12.0)) * 0.62 * c[w] * runs_at(q.xy); } } }
    else { [unroll] for (int t = 0; t < 2; t++) { float3 T; float size, roll; tower_at(t ? 1 : -1, 1.5, T, size, roll); const float3 s = T - q; const float dd = dot(s, s), v = saturate(1 - dd / (38.0 * 38.0)); l += lerp(PINK, PURPLE, 0.35) * 40 * size * (a.z + 1.2 * a.w) * v * v * (0.25 + 0.75 * saturate(dot(m, s) * rsqrt(max(dd, 0.01)))) / (dd + 12); } }
    const float3 x_ = l * disp.rgb * 0.42 / E; o.k = float4(1 + x_ / (1 + 0.34 * dot(x_, LUM)), 1); o.c.rgb = (l * 0.016 + line_) * disp.rgb; return o;
}

/* ================================================================== solid bodies: the towers, slabs of the road */
struct Solid { float4 p : SV_Position; float3 w : W; float3 q : Q; nointerpolation float4 k : K; float3 n : N; };      /* q: the place on it; k: which part and numbers; n: its normal */
Solid none() { Solid o; o.p = float4(0, 0, -2, 1); o.w = o.q = o.n = 0; o.k = 0; return o; }
void cube(uint i, out float3 q, out float3 n) { const uint f = i / 6; const float2 e = QUAD[i % 6]; const float s = f & 1 ? 1 : -1, u = e.x * 2 - 1, v = e.y; if (f < 2) { q = float3(s, u, v); n = float3(s, 0, 0); } else if (f < 4) { q = float3(u, s, v); n = float3(0, s, 0); } else { q = float3(u, v, s); n = float3(0, 0, s); } }
static const float CONE = 1.14;      /* feet: half a speaker */
static const float2 ROUND[9] = { float2(1.11, 0.0), float2(1.10, 0.10), float2(1.00, 0.12), float2(0.965, 0.02), float2(0.89, 0.12), float2(0.81, 0.01), float2(0.37, -0.36), float2(0.33, -0.22), float2(0.001, -0.10) };      /* rim, rubber, paper, cap: share of its half, feet before the box */
Solid vs_tower(uint i : SV_VertexID, uint k : SV_InstanceID)      /* k: 0..3 the left one from below, 4..7 the right one; 8, 9 the arms that hold them */
{
    if (KIND < 0.5 || a.x <= 0.01) return none(); Solid o; const float side = k == 9 || (k > 3 && k < 8) ? 1 : -1; float3 P, q, n; float size, roll; o.k = float4(0, k % 4, side, 0);
    if (k > 7) {      /* dark steel: two arms out of the trunk to the foot of the tower, a bolted joint in the middle of each, a plate where it holds the cabinet */
        if (i >= 216 || a.x < 0.42) return none(); tower_at(side, 0, P, size, roll); cube(i % 36, q, n); const uint arm = i / 36 % 2, kind = i / 72; const float3 A = float3(side * 1.6, arm ? -8.6 : -7.6, -1.0), B = P + float3(-side * 0.8 * size, arm ? -0.5 * size : 0.5 * size, 0); const float3 y = unit(B - A), x = unit(cross(y, float3(0, 1, 0))), z = cross(x, y); const float long_ = length(B - A), th = (kind == 0 ? 0.12 : kind == 1 ? 0.20 : 0.25) * ss(0.05, 0.3, a.x), mid = kind == 0 ? 0.5 * long_ : kind == 1 ? 0.48 * long_ : max(long_ - 0.72 * size, 0), hl = kind == 0 ? 0.5 * long_ : kind == 1 ? 0.24 : 0.07;
        o.w = at.xyz + abroad(A + y * (mid + q.y * hl) + (x * q.x + z * q.z) * th); o.n = abroad(x * n.x + y * n.y + z * n.z); o.q = q; o.k.x = 2; o.k.w = kind; o.p = on_screen(o.w); return o; }
    tower_at(side, k % 4, P, size, roll); float3 l;
    if (i < 36) { cube(i, q, n); l = q * BOX; o.q = q; }
    else {
        i -= 36; const uint face = i / 1152, c0 = i % 1152, ring = c0 / 144, seg = c0 % 144 / 6; const float2 e = QUAD[c0 % 6]; const float2 r0_ = ROUND[ring], r1_ = ROUND[ring + 1], r = e.x > 0.5 ? r1_ : r0_; const float an = (seg + (e.y > 0 ? 1 : 0)) / 24.0 * TAU, moves = (ring + e.x > 4.5 ? 1 : ring + e.x > 3.5 ? 0.5 : 0) * 0.20 * a.y, s = face ? -1 : 1; float2 d = unit(float3(r1_ - r0_, 0)).xy;
        l = float3(cos(an) * r.x * CONE, s * (BOX.y + r.y + moves), sin(an) * r.x * CONE); const float2 m = ring == 7 ? lerp(float2(0.75, 0.65), float2(0, 1), e.x) : float2(d.y, -d.x) * (ring < 2 ? 1 : 1); n = float3(cos(an) * m.x, s * abs(m.y), sin(an) * m.x); if (ring == 5) n = float3(-cos(an) * 0.62, s * 0.78, -sin(an) * 0.62); o.q = float3(r.x * cos(an), ring + e.x, r.x * sin(an)); o.k.x = 1; }
    if (k % 4 > 0) l.y *= lerp(0.5, 1, ss(0.72, 1, saturate((a.x - 0.44 - 0.11 * (k % 4)) / 0.20)));      /* as long as it is stowed it is thin and stays behind the speaker before it */
    const float cr = cos(roll), sr = sin(roll), tilt = 0.06 * a.w; l.y -= tilt * l.z; l = float3(l.x * cr + l.z * sr, l.y, l.z * cr - l.x * sr) * size; n = float3(n.x * cr + n.z * sr, n.y, n.z * cr - n.x * sr); o.w = at.xyz + abroad(P + l); o.n = abroad(n); o.p = on_screen(o.w); return o;
}
float3 mirror(float3 r, float rough) { return lerp(dn.rgb * 0.7, up.rgb * 1.25 + sunc.rgb * 0.10, ss(0.44 - 0.5 * rough, 0.56 + 0.5 * rough, r.z * 0.5 + 0.5)); }
float3 shine(float3 n, float3 v, float3 alb, float3 spec, float rough) { const float3 h = unit(sun.xyz + v); const float l = saturate(dot(n, sun.xyz)), f = pow(1 - saturate(dot(n, v)), 5), p = lerp(260, 12, rough); return alb * (sunc.rgb * 0.62 * l + lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5) * 0.85) + (spec + (1 - spec) * f * (1 - rough)) * (mirror(reflect(-v, n), rough) * (1 - 0.5 * rough) + sunc.rgb * l * pow(saturate(dot(n, h)), p) * lerp(5, 0.6, rough)); }
float4 raw_tower(Solid i)
{
    const float3 v = unit(eye.xyz - i.w); float3 n = unit(i.n); const float px = pixel_at(length(i.w - eye.xyz)); const float3 q = i.q; float3 glow = 0, col = 0; const float loud = a.z + 1.3 * a.w, j = i.k.y; const float4 g = N.SampleLevel(wr, q * 0.9 + j * 0.31, 0), g2 = N.SampleLevel(wr, q * 4.3, 0);
    if (i.k.x > 1.5) { if (dot(n, v) < 0) n = -n; const float3 m = abs(q); const float2 uv = m.y > 0.9995 ? q.xz : m.x > 0.9995 ? float2(q.z, q.y) : float2(q.x, q.y), e = 1 - abs(uv);
        const float r = length(uv), worn = ss(0.16, 0.04, min(e.x, i.k.w < 0.5 ? 1 : e.y)), bolt = i.k.w > 0.5 && i.k.w < 1.5 ? ss(0.50, 0.44, r) : 0, round_ = i.k.w > 0.5 && i.k.w < 1.5 ? ss(0.09, 0.0, abs(r - 0.54)) : 0, channel = i.k.w < 0.5 ? ss(0.48, 0.38, abs(uv.x)) : 0;
        float3 c_ = shine(n, v, 0.022 + 0.012 * g2.r, 0.09 + 0.20 * worn + 0.22 * bolt, 0.42 + 0.3 * g.r - 0.2 * bolt); c_ *= (1 - 0.55 * channel) * (1 - 0.7 * round_); return float4(c_, 1); }
    if (i.k.x < 0.5) {
        const float3 m = abs(q); const bool face = m.y > 0.9995, lid = m.z > 0.9995; const float2 s = face ? float2(q.x * BOX.x, q.z * BOX.z) : lid ? float2(q.x * BOX.x, q.y * BOX.y) : float2(q.y * BOX.y, q.z * BOX.z), hs = face ? BOX.xz : lid ? BOX.xy : BOX.yz; const float2 in_ = hs - abs(s); const float rim = min(in_.x, in_.y); clip(face && length(s) < CONE * 1.03 ? -1 : 1);
        const float trim = ss(0.105, 0.085, rim), groove = ss(0.03, 0.0, abs(rim - 0.125)), corner = ss(0.36, 0.33, in_.x + in_.y);      /* chrome corners, a gold edge */
        if (face) {
            const float3 cloth = 0.020 + 0.018 * g2.r; col = shine(n, v, cloth, 0.03, 0.75);
            const float lx = abs(s.x), lz = s.y; const float bar = ss(0.060, 0.045, abs(lx - 1.335)) * ss(0.0, 0.05, in_.y - 0.20), cell = frac(lz * 2.8 + 0.5), lamp_ = bar * ss(0.08, 0.16, cell) * ss(0.92, 0.84, cell), h = (j + lz / BOX.z * 0.5 + 0.5) / 4, on = ss(0.03, -0.03, h - loud * (0.82 + 0.18 * sin(eye.w * 31 + j))); col *= 1 - 0.7 * bar; glow += lamp_ * (0.03 + 0.55 * on) * lerp(PURPLE, lerp(PINK, HOT, ss(0.75, 1, h)), ss(0.1, 0.55, h));
            const float ring = length(s) / CONE; glow += PINK * ss(0.05, 0.0, abs(ring - 1.135)) * (0.10 + 1.0 * loud); glow += lerp(PINK, PURPLE, 0.3) * 0.045 * loud * ss(1.45, 1.05, ring); }
        else {
            const float flake = pow(g2.g, 6) * 0.5; const float3 lack = float3(0.27, 0.005, 0.085) * (0.75 + 0.5 * g.r); col = shine(n, v, lack + flake * 0.15, 0.06, 0.10); const float d = abs(abs(s.x) / hs.x + abs(s.y) / hs.y - 0.62) * 0.9, w = max(0.022, px * 0.8), stripe = max(ss(w, w * 0.4, d), ss(w, w * 0.4, abs(d - 0.085)) * 0.8); col = lerp(col, shine(n, v, GOLD * 0.3, GOLD, 0.3), stripe * 0.9); }
        col = lerp(col, shine(n, v, GOLD * 0.45, GOLD * 0.7, 0.30 + 0.25 * g.r), trim); col = lerp(col, shine(n, v, 0.05, 0.75, 0.14 + 0.25 * g.r), corner * (face ? 1 : 0.9)); col *= 1 - 0.55 * groove; }
    else {
        const float r = length(q.xz), ring = q.y; if (dot(n, v) < 0) n = -n;
        if (ring < 2.0) col = shine(n, v, 0.05, 0.78, 0.10); else if (ring < 5.0) col = shine(n, v, 0.016, 0.05, 0.35);
        else if (ring < 6.02) { const float ribs = 0.8 + 0.2 * sin(r * 90); col = shine(n, v, 0.030 * ribs, 0.04, 0.55) * ss(0.30, 0.85, r + 0.25); glow += lerp(PURPLE, PINK, ss(0.3, 0.8, r)) * loud * (0.05 + 0.34 * pow(saturate(a.y * 0.5 + 0.5), 2)) * ss(0.80, 0.33, r) * (0.55 + 0.45 * sin(r * 90)); }
        else { col = shine(n, v, GOLD * 0.25, GOLD, 0.20); glow += lerp(PINK, HOT, 0.3) * loud * 0.16 * ss(0.36, 0.1, r); }
        glow += PINK * ss(0.05, 0.0, abs(r - 0.985)) * 0.65 * loud; }
    return float4(col + glow * disp.rgb * 1.15, 1);
}
/* A piece of the road: its upper side carries the picture of the place it was torn out of */
float2 corner(uint c, float s_) { c %= 6; const float an = (c + 0.75 * (hash(s_ + c * 1.7) - 0.5)) / 6 * TAU; return float2(cos(an), sin(an)) * (0.58 + 0.62 * hash(s_ * 3.1 + c * 2.3 + 0.5)); }
Solid vs_slab(uint i : SV_VertexID, uint k : SV_InstanceID)      /* a broken plate with six corners: 18 upper side, 18 lower side, 36 round it */
{
    Solid o; float3 q, n; const float own_ = frac(k * 0.137 + SEED) * 31; const bool upper = i < 18;
    if (i < 36) { const uint v_ = i % 3; q = float3(v_ ? corner(i % 18 / 3 + v_ - 1, own_) : float2(0, 0), upper ? 1 : -1); n = float3(0, 0, q.z); } else { const uint j = i - 36; const float2 e = QUAD[j % 6]; const float2 a_ = corner(j / 6, own_), b_ = corner(j / 6 + 1, own_); q = float3(e.x > 0.5 ? b_ : a_, e.y); n = unit(float3(b_.y - a_.y, a_.x - b_.x, 0)); }
    if (q.z < 0) q.xy *= 0.70 + 0.35 * hash(own_ + dot(round(q.xy * 7), float2(1, 2.7)));
    const float3 r = hash3(k * 2.17 + SEED * 77), r2 = hash3(k * 5.3 + SEED * 19), r3 = hash3(k * 9.7 + SEED * 41); float3 P, half_, home; float t, spin = 0, shrink = 1; o.k = float4(0, r.z, 0, 0);
    if (KIND < 0.5) {
        const int w = k % 5 > 2; const float y = lerp(12, b.z * 1.0, (k + 0.8 * r.x) / 150.0), W = half_at(y), x = (r.y * 2 - 1) * W * 0.88; t = (a[w] - x * x * BOW - y) / max(a[2 + w], 1); if (t <= 0 || runs_at(float2(x, y)) < 0.6) return none(); const float big = r2.y * r2.y, vz = (20 + 30 * r.z) * (w ? 1.15 : 1) * (1 - 0.35 * big), vy = 16 + 42 * r2.x, G_ = 78, land = 2 * vz / G_, life = land + 0.5 + 0.5 * r3.x; if (t > life) return none();
        const float u = min(t, land), g0 = ground_at(float2(x, y)), yn = y + vy * u, xn = x + (r3.y - 0.5) * 16 * u; home = float3(x, y, g0); P = float3(xn, yn, lerp(g0, ground_at(float2(xn, yn)), saturate(t / land)) + vz * u - 0.5 * G_ * u * u); half_ = float3(0.35 + 1.25 * big + 0.3 * r3.z, 0.30 + 1.0 * big, 0.10 + 0.14 * r2.z); shrink = ss(life, life - 0.4, t); spin = u * (4 + 9 * r2.z) * (r3.x > 0.5 ? 1 : -1); if (t > land) P.z += 0.1; }
    else {      /* stones on the road round him dance to the beat */
        if (b.x <= 0.01 || k >= 56) return none(); const float an = r.x * TAU, d = 5.2 + 7.5 * r.y; t = AGE; P = float3(cos(an) * d * 0.9, sin(an) * d * 1.15 - 1, 0); const float f = 7 + 5 * r2.x, x = frac(t * f / TAU * 2 + r2.y), hop = 4 * x * (1 - x) * (0.3 + 1.5 * r.z) * b.x; home = float3(P.xy, b.y); P.z = b.y + 0.05 + hop; half_ = (0.05 + 0.16 * r2.z * r2.z) * float3(1, 0.8, 0.7); spin = t * (5 + 9 * r3.x) * b.x; shrink = ss(0, 0.2, b.x); }
    const float3 e1 = unit(r3 - 0.5), ax = unit(e1 + float3(0.01, 0.02, 0)); const float cs = cos(spin), sn = sin(spin), yaw = r.x * TAU; float3 l = q * half_ * shrink; const float2 yw = float2(cos(yaw), sin(yaw)); l = float3(l.x * yw.x - l.y * yw.y, l.x * yw.y + l.y * yw.x, l.z); n = float3(n.x * yw.x - n.y * yw.y, n.x * yw.y + n.y * yw.x, n.z); const float3 flat_ = l;
    l = l * cs + cross(ax, l) * sn + ax * dot(ax, l) * (1 - cs); n = n * cs + cross(ax, n) * sn + ax * dot(ax, n) * (1 - cs); o.w = at.xyz + abroad(P + l); o.n = abroad(n); o.p = on_screen(o.w); o.q = at.xyz + abroad(home + float3(flat_.xy, 0)); const float4 hs = on_screen(o.q); o.k.x = upper ? 1 : 0; o.k.z = hs.w > 2 && all(abs(hs.xy) < hs.w * 0.98) ? 1 : 0; const float near_ = a.x - P.y; o.k.w = KIND < 0.5 ? exp(-max(t, 0) * 2.6) : 0.25 * b.x; return o;
}
float4 raw_slab(Solid i)
{
    const float3 v = unit(eye.xyz - i.w); float3 n = unit(cross(ddx(i.w - eye.xyz), ddy(i.w - eye.xyz))); if (dot(n, v) < 0) n = -n; const float4 g = N.SampleLevel(wr, i.q * 0.35, 0), g2 = N.SampleLevel(wr, i.q * 1.7 + i.k.y, 0); const float3 level = sunc.rgb * 0.62 * saturate(sun.z) * 0.6 + up.rgb * 0.85, lit = sunc.rgb * 0.62 * saturate(dot(n, sun.xyz)) + lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5) * 0.85; float3 alb = (i.k.x > 0.5 ? 0.13 : 0.24) * float3(1, 0.95, 0.88) * (0.6 + 0.5 * g.r + 0.5 * g2.g);
    if (i.k.z > 0.5) { const float3 s = K.SampleLevel(cl, pixel_of(i.q) / pic.xy, 0).rgb; const float l = dot(s, LUM); const float3 road = min(lerp(l.xxx, s, 0.15) / max(level, 0.02), 0.6); alb = lerp(alb, road * (i.k.x > 0.5 ? 1 : 1.35), i.k.x > 0.5 ? 0.85 : 0.5); }
    return float4(alb * lit + alb * lerp(PINK, PURPLE, 0.3) * i.k.w * 0.8 * disp.rgb, 1);
}

/* ================================================================== dust */
struct Puff { float4 p : SV_Position; float2 u : U; float2 w : W; nointerpolation float4 k : K; nointerpolation float2 d : D; };      /* w: how far, how big; k: how thick, a number, the wave's light in it */
Puff vs_puff(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Puff o; o.p = float4(0, 0, -2, 1); o.u = 0; o.w = 0; o.k = 0; o.d = 0; const float2 q = QUAD[i % 6]; const float3 r = hash3(k * 3.13 + SEED * 57 + 1), r2 = hash3(k * 7.7 + SEED * 31); float3 P; float wide, thick, heat;
    if (KIND < 0.5) {
        const int w = k % 5 > 2; const float y = lerp(6, b.z * 1.02, (k + 0.9 * r.x) / 170.0), W = half_at(y), x = (r.y * 2 - 1) * W * 0.96, t = (a[w] - x * x * BOW - y) / max(a[2 + w], 1) - 0.01, life = 0.85 + 0.9 * r.z, u = t / life; if (t <= 0 || u >= 1 || runs_at(float2(x, y)) < 0.4) return o;
        const float go = 1 - exp(-3.2 * t), yn = y + 34 * go * (0.4 + 0.6 * r2.x), xn = x + (r2.y - 0.5) * 9 * go; P = float3(xn, yn, ground_at(float2(xn, yn)) + 0.7 + (3 + 9 * r2.z * r2.z) * go); wide = (1.7 + 6.3 * sqrt(u)) * (0.7 + 0.6 * r2.y); thick = 0.38 * pow(1 - u, 1.4) * ss(0, 0.07, u); heat = exp(-t * 4.2); }
    else { if (k >= 26 || b.x <= 0.01) return o; const float life = 0.55 + 0.4 * r.x, z = eye.w / life + r.y, t = frac(z) * life, u = t / life; const float3 g = hash3(floor(z) * 5.3 + k); const float an = g.x * TAU, d = 5 + 4 * g.y + 7 * u; P = float3(cos(an) * d * 0.9, sin(an) * d * 1.15 - 1, b.y + 0.4 + 1.3 * u); wide = 0.8 + 2.1 * sqrt(u); thick = 0.16 * b.x * pow(1 - u, 1.3) * ss(0, 0.15, u); heat = 0.22 * a.z; }
    P = at.xyz + abroad(P); const float3 e = P - eye.xyz; const float away = length(e); if (away < wide * 0.6 + 0.7) return o; const float2 g2 = float2(q.x * 2 - 1, q.y); float3 s = unit(cross(e, float3(0, 0, 1))), v = cross(s, e / away); const float an2 = r.x * TAU + eye.w * (r.y - 0.5) * 1.2, sw = sin(an2), cw = cos(an2); const float3 s1 = s * cw + v * sw; v = v * cw - s * sw; s = s1;
    P += (s * g2.x + v * g2.y) * wide; o.p = on_screen(P); o.u = g2; o.w = float2(away, wide); o.k = float4(thick * ss(wide * 0.6 + 3, wide + 14, away), r.z + k * 0.31, heat, 0); o.d = float2(dot(sun.xyz, s), dot(sun.xyz, v)) * sun.w + float2(dot(s, float3(0, 0, 0.6)), dot(v, float3(0, 0, 0.6))); return o;
}
float4 raw_puff(Puff i)
{
    const float end = away_at(i.p.xy), r2 = dot(i.u, i.u); if (r2 >= 1 || i.k.x <= 0) return 0; const float bulge = sqrt(1 - r2); const float3 w0 = float3(i.u * 0.24 + i.k.y, i.k.y * 0.7 + eye.w * 0.10); const float4 n = N.SampleLevel(wr, w0, 0); const float3 w1 = float3(i.u * 0.62 + i.k.y * 1.7 + (n.gb - 0.5) * 0.25, i.k.y + eye.w * 0.17); const float4 n1 = N.SampleLevel(wr, w1, 0); const float lump = n.r * 0.55 + n1.r * 0.45, al = saturate((bulge + (lump - 0.58) * 2.0) * 1.2) * ss(0, 0.45, 1 - r2) * i.k.x * saturate((end - i.w.x) / (i.w.y * 0.6) + 0.35);
    const float2 l = i.d * 0.16; const float lit = saturate(0.5 + (lump - (N.SampleLevel(wr, w0 + float3(l * 0.24, 0), 0).r * 0.55 + N.SampleLevel(wr, w1 + float3(l * 0.62, 0), 0).r * 0.45)) * 4 + 0.30 * dot(i.u, i.d)); const float3 dust = float3(0.25, 0.22, 0.19);
    return float4((dust * (sunc.rgb * (0.10 + 0.55 * lit) + lerp(dn.rgb, up.rgb, 0.35 + 0.6 * lit)) + lerp(PINK, PURPLE, 0.35) * i.k.z * (0.18 + 0.5 * lump) * 0.55 * disp.rgb) * al, al);
}

/* ================================================================== sparks that the front throws ahead */
struct Spark { float4 p : SV_Position; float2 u : U; float3 c : C; float w : W; nointerpolation float l : L; };
Spark vs_spark(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Spark o; o.p = float4(0, 0, -2, 1); o.u = 0; o.c = 0; o.w = 0; o.l = 1; if (KIND > 0.5) return o; const float2 q = QUAD[i % 6]; const float3 r = hash3(k * 1.37 + SEED * 300), r2 = hash3(k * 2.91 + SEED * 71); const int w = k & 1; const float y = lerp(2, b.z, frac(k * 0.618034 + r.x * 0.01)), W = half_at(y), x = (r.y * 2 - 1) * W * 0.95, t = (a[w] - x * x * BOW - y) / max(a[2 + w], 1), life = 0.25 + 0.55 * r.z, u = t / life; if (t <= 0 || u >= 1 || runs_at(float2(x, y)) < 0.5) return o;
    float3 V = float3((r2.x - 0.5) * 40, a[2 + w] * (0.25 + 0.55 * r2.y), 8 + 34 * r2.z), P = float3(x, y, ground_at(float2(x, y)) + 0.3 + 14 * r2.z * r2.x) + V * t; P.z -= 30 * t * t; V.z -= 60 * t; P = at.xyz + abroad(P); V = abroad(V); const float3 e = P - eye.xyz; const float away = length(e); if (away < 4) return o; const float wide = max(0.045, pixel_at(away) * 0.9), long_ = length(V) * 0.016; const float3 d = unit(V), s = unit(cross(d, e / away)); P += d * (q.x - 0.5) * long_ + s * q.y * wide;
    o.p = on_screen(P); o.u = float2(q.x * 2 - 1, q.y); o.w = away; o.c = lerp(lerp(PINK, PURPLE, r2.x), HOT, 0.4 * (1 - u)) * (1 - u) * 1.5 * ss(4, 14, away) * disp.rgb; return o;
}
float4 raw_spark(Spark i) { const float end = away_at(i.p.xy); return i.w > end + 0.2 ? 0 : float4(i.c * ss(1, 0.2, abs(i.u.y)) * ss(1, 0.5, abs(i.u.x)), 0); }

Lay ps_light(Flat i) { Lay o = raw_light(i); o.c = fit(o.c); o.k = min(fit(o.k), 100); return o; }
float4 ps_bend(Flat i) : SV_Target { return fit(raw_bend(i)); }
float4 ps_tower(Solid i) : SV_Target { return fit(raw_tower(i)); }
float4 ps_slab(Solid i) : SV_Target { return fit(raw_slab(i)); }
float4 ps_puff(Puff i) : SV_Target { float4 o = fit(raw_puff(i)); o.a = saturate(o.a); return o; }
float4 ps_spark(Spark i) : SV_Target { return fit(raw_spark(i)); }
float4 ps_cover(Flat i) : SV_Target { float3 D; float end; const Seen o = look_through(i.p.xy, D, end); const float3 h = own(eye.xyz - at.xyz) + D * end; return max(saturate(o.cover * 1.1), h.z - ground_at(h.xy) < 2.5 ? 0.8 * saturate(abs(swell_at(h.xy)) * 1.5) : 0); }
float4 ps_cover_solid(Solid i) : SV_Target { return i.p.z <= D0.Load(int3(i.p.xy, 0)) + 2e-6 ? 0.85 : 0; }
float4 ps_cover_puff(Puff i) : SV_Target { const float4 o = raw_puff(i); return saturate(o.a * 1.3); }
