// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The forms of the specials of cars 929 to 933 (rsx_five_draw.h): rings that run through the road, cuts, strands, a ghost, a brood of spiders. World in feet, z up; light as the scene of the title has it, before exposure and tone curve. rsx_five_hlsl.h is made from this file by tools/hlsl_text.py. */
cbuffer S : register(b0) {
    float4 eye;       /* w: a clock, seconds */
    float4 r0, rx, ry;/* the far point behind pixel p of the scene, seen from the eye: r0 + rx * p.x + ry * p.y; 1 / (z * r0.w + rx.w) = the share of the far distance that depth z stands for */
    float4 pic, part; /* the scene: w h; z: how many of its pixels, across and down, one of the small picture stands for; w: the number of the picture; the part of that picture that is drawn: x0 y0 x1 y1 */
    float4 view;      /* the player's part of the scene: x0 y0 x1 y1 */
    float4 vp0, vp1, vp2, vp3;      /* world to clip, row vectors */
    float4 sun;       /* towards it; w: its share of the light on level ground */
    float4 sunc, up, dn;            /* sunlight, light from above, from below */
    float4 disp;      /* what a colour is multiplied with so that it looks the same under every sky */
    float4 cnt, cnt2; /* rings, cuts, strands, ghosts; swarms, lamps, a clock, - */
};
#define RINGS 24
#define LAMPS 80
#define LAST 32      /* who + 32: a brood's burst at the end, and its egg's mark (FV_LAST) */
cbuffer A : register(b1) { float4 ring[RINGS * 5]; float4 cut[64]; float4 path[768]; float4 strand[768]; float4 ghost[48]; float4 swarm[32]; float4 spider[576]; float4 lamp[LAMPS * 2]; float4 column_[48]; float4 coat[80]; };      /* rsx_five_params.h: five_all */
cbuffer W : register(b2) { float4 who; };      /* x: which one this pass is for */
Texture3D<float4> N : register(t0);      /* r billows, g cells, b fine and a broad waves (storm_noise) */
Texture2D<float> D0 : register(t1);      /* the title's depth */
Texture2D<float4> C : register(t2);      /* the small picture: light and cover */
Texture2D<float2> D : register(t3);      /* how far away the surface behind it is, and how far what is drawn there */
Texture2D<float4> K : register(t4);      /* the scene as it was before the road heaved */
Texture2D<float4> G : register(t5);      /* round each ring, 128 ways: how high the ground lies at its inner and at its outer side; its colour */
Texture2D<float4> P : register(t6);      /* the road's plates (five_plates) */
Buffer<uint> M : register(t7);           /* Spectre's body, corner by corner (rsx_five_mesh.h) */
Texture2D<float> GZ : register(t8);      /* the ghosts' own depth */
Texture3D<float> V : register(t9);       /* his body as fog (five_fog) */
SamplerState wr : register(s0);
SamplerState cl : register(s1);
SamplerState pt : register(s2);
static const float TAU = 6.2831853;
static const float3 LUM = float3(0.3, 0.6, 0.1);
#define TILE 21.0
#define SPAN 6.0
#define EDGE 1.6
#define WAYS 128
float ss(float a, float b, float x) { x = saturate((x - a) / (b - a)); return x * x * (3 - 2 * x); }
float sq(float x) { return x * x; }
float share(float z) { return 1.0 / (z * r0.w + rx.w); }
float3 far_at(float2 p) { return r0.xyz + rx.xyz * p.x + ry.xyz * p.y; }
float hash(float n) { return frac(sin(n * 12.9898 + 4.1414) * 43758.5453); }
float3 hash3(float n) { return float3(hash(n), hash(n + 57.31), hash(n + 113.7)); }
float3 unit(float3 v) { return v / max(length(v), 1e-6); }
float4 on_screen(float3 p) { float4 c = p.x * vp0 + p.y * vp1 + p.z * vp2 + vp3; c.z = 0.5 * (c.z + c.w); return c; }      /* the title's depth: 0 near .. 1 far */
float2 pixel_of(float4 c) { return view.xy + (c.xy / max(c.w, 1e-3) * float2(0.5, -0.5) + 0.5) * (view.zw - view.xy); }
float pixel_at(float away) { return away * length(ry.xyz) / max(length(r0.xyz + rx.xyz * pic.x * 0.5 + ry.xyz * pic.y * 0.5), 1e-3); }      /* feet a pixel is wide so far away */
float a_line() { return (view.w - view.y) / 1440.0 * (1 + dn.w); }      /* dn.w: 0 in the program (the bench draws the middle of a larger picture). So many pixels of this view are one line of a picture 1440 lines high: widths on the screen are said in those */
float3 behind(float2 p) { return far_at(p) * share(D0.Load(int3(clamp(p, 0, pic.xy - 1), 0))); }      /* from the eye to what the scene shows at pixel p */
static const float2 QUAD[6] = { float2(0, -1), float2(0, 1), float2(1, -1), float2(1, -1), float2(0, 1), float2(1, 1) };
struct Flat { float4 p : SV_Position; };
struct Lay { float4 c : SV_Target0; float4 k : SV_Target1; };      /* the scene is multiplied by k and c is added */
struct Out { float4 c : SV_Target0; float2 z : SV_Target1; };
Flat vs(uint i : SV_VertexID) { Flat o; o.p = float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); return o; }
bool surface(float2 p, out float3 Q, out float3 n, out float3 v)      /* the scene at pixel p: where in the world, which way it looks */
{
    Q = n = v = 0; const int2 q = (int2)p; const float z = D0.Load(int3(q, 0)); if (z > 0.99999) return false; const float3 f = far_at(p), c = f * share(z), l = far_at(p - float2(1, 0)) * share(D0.Load(int3(q - int2(1, 0), 0))), r = far_at(p + float2(1, 0)) * share(D0.Load(int3(q + int2(1, 0), 0))), u = far_at(p - float2(0, 1)) * share(D0.Load(int3(q - int2(0, 1), 0))), w = far_at(p + float2(0, 1)) * share(D0.Load(int3(q + int2(0, 1), 0)));
    const float3 dx = dot(l - c, l - c) < dot(r - c, r - c) ? c - l : r - c, dy = dot(u - c, u - c) < dot(w - c, w - c) ? c - u : w - c; n = unit(cross(dy, dx)); v = unit(f); if (dot(n, v) > 0) n = -n; Q = eye.xyz + c; return true;
}
float3 light_on(float3 n) { return sunc.rgb * saturate(dot(n, sun.xyz)) + lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5); }
/* Ice stays cold under a warm sun, too: the redder the light, the more of it is only its brightness, in blue. By night it is as it was */
float3 cold(float3 l, float3 white, float3 blue) { return lerp(l * white, dot(l, LUM) * blue, ss(1.0, 1.35, l.r / max(l.b, 1e-4))); }
static const float BAYER[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
float jitter(float2 p) { const int2 i = (int2)p & 3; return frac((BAYER[i.y * 4 + i.x] + 0.5) / 16 + pic.w * 0.618034); }      /* another place in each picture */
float2 in_pipe(float3 e, float3 v, float r) { const float a = max(dot(v.xy, v.xy), 1e-7), b = dot(e.xy, v.xy), c = dot(e.xy, e.xy) - r * r, d = b * b - a * c; const float s = sqrt(max(d, 0)); return d > 0 && r > 0 ? float2(-b - s, s - b) / a : float2(1e9, -1e9); }      /* the stretch of a ray inside an upright pipe */

/* ================================================================== a ring */
static float3 At, Zz, Xx, Yy, Rgb, Eye; static float Rad, Wid, High, Str, Age, Seed, Kind, Speed;
void take(int i)
{
    const float4 a = ring[i * 5], b = ring[i * 5 + 1], c = ring[i * 5 + 2], d = ring[i * 5 + 3], e = ring[i * 5 + 4]; At = a.xyz; Rad = a.w; Zz = b.xyz; Wid = b.w; Xx = c.xyz; High = c.w; Yy = cross(Zz, Xx); { const float m = max(max(d.r, d.g), max(d.b, 1e-3)); Rgb = pow(max(d.rgb / m, 0.004), 1.9) * min(m * 1.4, 4); } Str = d.w; Age = e.x; Seed = e.y; Kind = e.z; Speed = e.w; Eye = float3(dot(eye.xyz - At, Xx), dot(eye.xyz - At, Yy), dot(eye.xyz - At, Zz));
}
float clear_of(float2 q) { return ss(12.5, 20, length(float3(q, 0.6 * High * Str) - Eye)); }      /* 0 within 12 ft of the camera: there the road stays where it is, so that no slab stands before a player's eyes */
float3 own(float3 v) { return float3(dot(v, Xx), dot(v, Yy), dot(v, Zz)); }
float3 abroad(float3 v) { return Xx * v.x + Yy * v.y + Zz * v.z; }
#define IN_R(R) max(Rad - 0.9 * Wid, 0.25 * Rad)      /* where the ground's height is taken: behind the crest and before it */
#define OUT_R(R) (Rad + 0.25 * Wid)
/* ---- how high the ground lies round it. The title's own ground is seen in its depth: 128 ways round, an inner and an outer place, each asked for at nine points; what stands on the ground (a car) lies higher than the rest and does not count. Row i: height and how sure, twice; row 12 + i: the ground's colour */
bool spot(float2 q, float h, out float up_, out float2 p)      /* q: in the ring's plane, h: how high the ground is thought there; up_: how high what one sees there lies */
{
    up_ = 0; const float4 c = on_screen(At + Xx * q.x + Yy * q.y + Zz * h); p = pixel_of(c); if (c.w < 1 || any(p < view.xy + 1) || any(p > view.zw - 2)) return false; const float3 Q = eye.xyz + behind(p) - At; up_ = dot(Q, Zz); const float2 e = float2(dot(Q, Xx), dot(Q, Yy)) - q; return dot(e, e) < 9 + 0.02 * dot(q, q);
}
float4 raw_ground(Flat a)
{
    const int row = (int)who.x; take(row); const float turn = (floor(a.p.x) + 0.5) / WAYS * TAU, most = 2.0 + 0.16 * Rad;
    if (a.p.y >= RINGS) {
        float3 s = 0; float w = 0; [loop] for (int k = 0; k < 14; k++) { const float t = turn + (hash(k * 1.7 + 0.3) - 0.5) * TAU / WAYS * 5, r = max(Rad + (hash(k * 2.9 + 5) * 3.2 - 2.2) * Wid, 1); float h; float2 p; const float2 q = float2(cos(t), sin(t)) * r; if (!spot(q, 0, h, p) || abs(h) > most) continue; if (!spot(q, h, h, p) || abs(h) > most) continue; const float3 c = min(K.SampleLevel(cl, p / pic.xy, 0).rgb, 40); const float g = 1 / (0.02 + dot(c, LUM)); s += c * g; w += g; }
        return w > 0 ? float4(s / w, 1) : 0;
    }
    /* 27 points over seven ways; the ground is the lower half of what is seen there: what stands on it (a car, a wall) and what is hidden does not count, so no way stands out from its neighbours */
    float4 o = 0; [loop] for (int j = 0; j < 2; j++) {
        const float R = j == 0 ? IN_R(Rad) : OUT_R(Rad); float h[27]; int n = 0; [loop] for (int k = 0; k < 27; k++) { const float t = turn + (k % 9 - 4) * TAU / WAYS * 0.85, r = R + (k / 9 - 1) * min(0.18 * Wid, 1.2); const float2 q = float2(cos(t), sin(t)) * r; float u; float2 p; h[k] = 1e3; if (!spot(q, 0, u, p)) continue; if (abs(u) < most) { float u2; if (spot(q, u, u2, p) && abs(u2) < most) { h[k] = u2; n++; } } }
        if (n > 1) { float mid_ = 0; [loop] for (int k = 0; k < 27; k++) { int below = 0; [loop] for (int m = 0; m < 27; m++) if (h[m] < h[k] || (h[m] == h[k] && m < k)) below++; if (below == n / 3) { mid_ = h[k]; break; } } float s = 0, w = 0; [loop] for (int m1 = 0; m1 < 27; m1++) { const float c = saturate(1.2 - abs(h[m1] - mid_) * 1.3); s += (h[m1] < 900 ? h[m1] : 0) * c; w += c; } const float2 r = float2(s / max(w, 1e-3), saturate(n / 8.0)); if (j == 0) o.xy = float2(r.x * r.y, r.y); else o.zw = float2(r.x * r.y, r.y); }
    } return o;
}
float2 ground(float2 q)      /* the ground's height at q as the ring's plane has it; y: how sure */
{
    const float x = (atan2(q.y, q.x) / TAU + 1) * WAYS - 0.5, f = frac(x); const int i = (int)floor(x), y = (int)who.x; float4 s = 0; [unroll] for (int k = -1; k <= 2; k++) { const float w = k == -1 ? 0.35 * (1 - f) : k == 0 ? 0.35 + 0.65 * (1 - f) - 0.0 : k == 1 ? 0.35 + 0.65 * f : 0.35 * f; s += G.Load(int3((uint)(i + k + WAYS * 2) & (WAYS - 1), y, 0)) * w; } s /= 1.7;
    const float ha = s.x / max(s.y, 1e-3), hb = s.z / max(s.w, 1e-3), ca = ss(0.02, 0.4, s.y), cb = ss(0.02, 0.4, s.w), a = lerp(hb * cb, ha, ca), b = lerp(ha * ca, hb, cb); return float2(lerp(a, b, saturate((length(q) - IN_R(Rad)) / max(OUT_R(Rad) - IN_R(Rad), 0.5))), saturate(max(s.y, s.w) * 1.5));
}
float3 dye(float2 q)      /* the colour of the ground round there */
{
    const float x = (atan2(q.y, q.x) / TAU + 1) * WAYS - 0.5, f = x - floor(x); const int i = (int)floor(x), y = (int)who.x + RINGS; float4 s = 0; [unroll] for (int k = -4; k <= 5; k++) { const float w = saturate(1 - abs(k - f) / 4.5); s += G.Load(int3((uint)(i + k + WAYS * 2) & (WAYS - 1), y, 0)) * w; } return lerp(light_on(Zz) * 0.12, s.rgb / max(s.a, 1e-3), ss(0.1, 0.8, s.a));
}
/* ---- the wave. s: 0 at the front, growing backwards, in widths */
float crest(float s) { const float a = (s - 0.34) / 0.25, b = (s - 1.15) / 0.28; return exp(-a * a) + 0.24 * exp(-b * b); }
float climb(float s) { const float a = (s - 0.34) / 0.25, b = (s - 1.15) / 0.28; return -2 * a / 0.25 * exp(-a * a) - 0.48 * b / 0.28 * exp(-b * b); }
float heat(float s) { return ss(-0.30, 0.02, s) * exp(-max(s - 0.25, 0) * 1.25); }
/* The road breaks into plates; each rides over the wave as one piece, tilts with it, is thrown up a little and falls back into its place */
#define BACK 2.1      /* so many widths behind the front the plates lie still again; from there on only their cracks glow (raw_floor, kind 3) */
struct Plate { float2 mid, lean; float edge, rnd, s, lift, open_, deep; };      /* open_: half as wide its cracks are; deep: how far they have opened downwards, 0..1 */
Plate plate(float2 q)
{
    Plate o; const float4 t = P.SampleLevel(pt, q / TILE + Seed, 0); o.mid = q + (t.rg - 0.5) * SPAN; o.edge = P.SampleLevel(wr, q / TILE + Seed, 0).b * EDGE; o.rnd = t.a; const float r = max(length(o.mid), 0.05), s = (Rad - r) / Wid + (t.a - 0.5) * 0.24; o.s = s; const float H = crest(s) * ss(0.0, 0.5, Rad / Wid + 0.1); const float free_ = clear_of(o.mid); o.lift = High * Str * H * (0.30 + 1.25 * t.a * t.a) * free_;      /* one stands high, the next hardly: from afar a row of teeth and no wall */
    const float2 way = o.mid / r, rock = float2(hash(t.a * 91 + 0.7), hash(t.a * 57 + 3.1)) - 0.5; o.lean = -way * High * Str / Wid * climb(s) * 0.85 + rock * min(High * Str, 2.5) * 0.62 * H; o.lean *= free_; const float l = length(o.lean); o.lean *= min(1, 0.75 / max(l, 1e-3)); o.deep = ss(-0.25, 0.0, s) * ss(BACK, 1.1, s) * saturate(High * Str * 6 - 0.1); o.open_ = 0.075 + 0.15 * H * min(1, 0.35 + 0.65 * High * Str); return o;
}
static const float DEEP = 0.7;      /* so far under the road the cracks go */
float above(Plate p, float2 q) { return lerp(p.lift + dot(q - p.mid, p.lean), -DEEP, (1 - ss(0.35, 1.0, p.edge / p.open_)) * p.deep); }
float above(float2 q) { return above(plate(q), q); }
/* what the picture shows of this place of the ground; w: 1 when it is that place and nothing before it */
float4 road(float2 q, float h) { float u; float2 p; if (!spot(q, h, u, p)) return 0; return float4(min(K.SampleLevel(cl, p / pic.xy, 0).rgb, 60), 1 - ss(0.35, 0.9, abs(u - h))); }
#ifndef NH
#define NH 28
#endif
float4 raw_heave(Flat a)
{
    take((int)who.x); const float3 f = far_at(a.p.xy), e = own(eye.xyz - At); const float3 seen_ = f * share(D0.Load(int3(a.p.xy, 0))); const float end = length(seen_); const float3 d = f / length(f), v = own(d), B = e + v * end;
    const float2 o_ = in_pipe(e, v, Rad + 0.35 * Wid), i_ = in_pipe(e, v, max(Rad - BACK * Wid, 0)); float2 seg[2]; seg[0] = float2(o_.x, i_.x < i_.y ? i_.x : o_.y); seg[1] = i_.x < i_.y ? float2(i_.y, o_.y) : float2(1, 0);
    /* when the pixel shows ground near here, its own height is the best one */
    const float2 gB = ground(B.xy); const float own_h = length(B.xy) < Rad + 2 * Wid ? B.z - gB.x : 9, fix_ = abs(own_h) < 1.3 ? own_h * (1 - ss(0.8, 1.3, abs(own_h))) : 0; const float most = High * Str * 1.75 + 0.1; float hit = -1, base = 0, was = 1; float3 q = 0; Plate p = (Plate)0; const float J = 0.45 + 0.55 * jitter(a.p.xy);
    [loop] for (int k = 0; k < 2 && hit < 0; k++) {
        float t0 = max(seg[k].x, 0.5), t1 = min(seg[k].y, end + 0.6); if (t1 <= t0) continue; const float2 g0 = ground(e.xy + v.xy * t0), g1 = ground(e.xy + v.xy * t1); if (max(g0.y, g1.y) < 0.05) continue; const float z0 = e.z + v.z * t0 - g0.x - fix_, z1 = e.z + v.z * t1 - g1.x - fix_;      /* over the ground at both ends; as straight as the ray */
        const float slope = (z1 - z0) / (t1 - t0); if (abs(slope) > 1e-5) { const float a0 = t0 + (most - z0) / slope, a1 = t0 + (-DEEP - z0) / slope; t0 = max(t0, min(a0, a1)); t1 = min(t1, max(a0, a1)); } else if (z0 > most) continue; if (t1 <= t0) continue; const float zz = z0 + slope * (t0 - max(seg[k].x, 0.5));
        const float dt = max((t1 - t0) / 10, 0.2 + 0.01 * t0), high_ = 0.36 * High * Str; float t = t0 + min(dt, 1.2) * J * 0.5, last = t0; [loop] for (int j = 0; j < NH && t < t1 + dt; j++) { const float2 x = e.xy + v.xy * t; const float z = zz + slope * (t - t0), s_ = (Rad - length(x)) / Wid; const bool teeth = z > high_, none = teeth && (s_ > 1.0 || s_ < -0.45 || t < 12); if (none) { last = t; t += max(dt, 0.4 * Wid); continue; } /* so high only the crest stands: there in short steps, or a plate that stands on its edge is seen through */ if (z <= above(x)) { float lo = last, hi_ = t; [loop] for (int m = 0; m < 5; m++) { const float mid_ = 0.5 * (lo + hi_); if (zz + slope * (mid_ - t0) <= above(e.xy + v.xy * mid_)) hi_ = mid_; else lo = mid_; } hit = hi_; q = float3(e.xy + v.xy * hit, zz + slope * (hit - t0)); base = e.z + v.z * hit - q.z; break; } last = t; t += teeth ? min(dt, 0.9 + 0.006 * t0) : dt; }
    }
    float4 o = 0; const float crossed = Rad > 2 ? 1 : 0;
    if (hit > 0 && hit < end + 0.55) {
        p = plate(q.xy); const float h = above(p, q.xy), H = crest(p.s), px = pixel_at(hit); const float there = max(ss(0.0, 0.05, abs(p.lift)), ss(0.0, 0.05, p.deep)) * ss(BACK, BACK - 0.6, p.s) * ss(Rad + 0.35 * Wid, Rad + 0.2 * Wid, length(q.xy)); if (there > 0.002) {
            const float edge = p.edge, gap = (1 - ss(0.35, 1.0, edge / p.open_)) * p.deep, deep = saturate((h - q.z) / 0.25), side = q.z < p.lift + dot(q.xy - p.mid, p.lean) - 0.06 ? 1 : 0; const float hot = heat(p.s) * Str;
            const float3 ground_ = dye(q.xy); float4 c = road(q.xy, base); c.rgb = lerp(ground_, c.rgb, c.w); const float l = max(dot(c.rgb, LUM), 1e-5);
            const float4 n0 = N.SampleLevel(wr, float3(q.xy, q.z * 2) * 0.33 + Seed, 0), n1 = N.SampleLevel(wr, float3(q.xy, q.z * 2) * 1.15 + Seed * 3, 0);
            float3 n = unit(float3(-p.lean, 1)); n = unit(n + (float3(n0.r, n1.g, 0.5) - 0.5) * 0.25 * H); float3 col; const float3 nw = abroad(n), E0 = light_on(Zz);
            /* the sun on the tilted plate, and whether the plates before it stand in its light */
            float lit = 1; [branch] if (sun.w > 0.08 && H > 0.03) { const float3 s = own(sun.xyz); const float2 g = s.xy / max(s.z, 0.18); float sh = 0; [loop] for (int j = 1; j <= 3; j++) { const float x = 0.26 * j * (0.6 + High * Str * 0.55); sh = max(sh, (above(q.xy + g * x) - q.z - x) / (0.12 + 0.35 * x)); } lit = 1 - saturate(sh) * ss(0.0, 0.05, H); }
            const float3 E = sunc.rgb * saturate(dot(nw, sun.xyz)) * lit + lerp(dn.rgb, up.rgb, nw.z * 0.5 + 0.5); col = c.rgb * clamp(E / max(E0, 1e-4), 0.18, 2.2) * lerp(1, 0.80 + 0.45 * n1.b, ss(0.02, 0.3, H));
            /* its broken side: stones in tar, dark; lit from the crack below and by the day above */
            const float under = max(p.lift, 0) + DEEP, down = saturate((p.lift + dot(q.xy - p.mid, p.lean) - q.z) / under), wall = saturate(max(side, gap * 2));      /* down: 0 at the plate's upper edge, 1 where the crack ends */
            [branch] if (wall > 0) { const float2 out_ = unit(float3(q.xy - p.mid, 0)).xy; const float4 m = N.SampleLevel(wr, q * 2.4 + Seed, 0), m1 = N.SampleLevel(wr, q * 0.9 + Seed, 0); const float3 ns = abroad(unit(float3(out_, 0.1) + (m.rgb - 0.5) * 1.5)); const float stone = ss(0.34, 0.74, m.r * 0.65 + m1.g * 0.35);
                const float3 rock = lerp(ground_, dot(ground_, LUM), 0.4) * lerp(0.30, 0.85, stone) * clamp(light_on(ns) / max(E0, 1e-4), 0.2, 1.7) * lerp(1, 0.15, ss(0.05, 0.8, down)); const float core = 1 - ss(0.15, 0.75, edge / p.open_);
                float glow = pow(down, 2.0) * (0.25 + 0.75 * stone) * 0.55 + 0.5 * gap * ss(0.0, 0.5, down) + 5.0 * max(core, ss(0.86, 1.0, down)) * (0.5 + n0.r) * gap; glow *= 0.05 + 0.95 * exp(-max(q.z, 0) * 0.8); /* it comes from below: a plate that stands high is dark at its head */ const float3 white = lerp(Rgb, dot(Rgb, LUM) * float3(1.35, 1.2, 1.1), 0.5 * core * gap); col = lerp(col, rock + white * disp.rgb * hot * glow * 0.5, wall); }
            col += Rgb * disp.rgb * hot * (exp(-edge / 0.06) * 0.22 + exp(-edge / 0.32) * 0.05) * (1 - wall);
            { const float afar = ss(22, 75, hit); col = lerp(col, col * 0.55, afar * hot * 0.6) + Rgb * disp.rgb * Str * afar * (0.80 * exp(-sq((p.s - 0.20) / 0.20)) * (0.35 + 1.0 * p.rnd) * (0.35 + 1.1 * n1.r + 0.9 * exp(-edge / 0.20)) + 0.16 * heat(p.s)) * (0.05 + 1.10 * exp(-max(q.z, 0) * 0.85)); }      /* far out the cracks are finer than a pixel: there whole plates shine at the front, so its colour runs to the end */ o = float4(col, 1) * there;
        }
    }
    /* what one hears one also sees: the air over the wave bends the light */
    if (o.a < 0.98) {
        const float2 cyl = in_pipe(e, v, Rad - 0.30 * Wid); float2 off = 0; float much = 0; const float rim = ss(0.05, 0.75, (cyl.y - cyl.x) * length(v.xy) / max(2 * Rad, 0.1));      /* rim: 0 where the ray only touches the wall, so that it has no edge */ [unroll] for (int k = 0; k < 2; k++) { const float t = k == 0 ? cyl.x : cyl.y; if (cyl.y <= cyl.x || t < 1.5 || t > end) continue; const float3 x = e + v * t; const float h = x.z - ground(x.xy).x, tall = 3.5 + 2.2 * High; const float w = ss(tall, 0.25 * tall, h) * ss(-0.3, 0.4, h) * Str * ss(2, 9, t) * rim; if (w <= 0) continue; const float2 n = x.xy / max(length(x.xy), 0.1); const float3 r = abroad(float3(n, 0)); const float side_ = dot(r, unit(rx.xyz)), dn_ = dot(r, unit(ry.xyz)), wave = sin(h * 2.3 - eye.w * 26 + 3 * N.SampleLevel(wr, float3(n * 1.7, h * 0.12), 0).a); off += float2(side_ * 1.0 + 0.25 * wave, dn_ + 0.35 * wave) * w * (0.004 + 0.045 / (t + 6)); much += w; }
        if (much > 0.01) { const float2 p1 = clamp(a.p.xy + off * pic.y, view.xy + 1, view.zw - 2); const float3 b = K.SampleLevel(cl, p1 / pic.xy, 0).rgb; const float w = saturate(much * 3) * (1 - o.a); o.rgb += b * (1 + 0.05 * much) * w; o.a += w; }
    }
    return o;
}
/* ---- dust, fire or cold breath over it: a wall that runs with the front and stays behind, soft, in the small picture */
static float Gap = 1, FarOut = 0;      /* far out the front of a beat is no band: it stands in tongues, and between them one sees the plates. Gap: 0 between, 1 in a tongue; the places stay the same ways round for its whole life */
float gap_at(float2 q) { const float2 w = q / max(length(q), 0.1); const float r = length(q); return ss(0.37, 0.66, N.SampleLevel(wr, float3(w * 1.15, Seed * 3.1 + r * 0.010), 0).r * 0.55 + N.SampleLevel(wr, float3(w * 2.9, Seed * 1.7 + r * 0.022), 0).r * 0.45); }
float body(float3 q, float s, out float h, bool fine)      /* q: in the ring's feet, z over the ground; s: behind the front in widths */
{
    const float r = max(length(q.xy), 0.1); const float2 w = q.xy / r; const float t = eye.w; float o = 0;
    if (Kind > 0.5 && Kind < 1.5) {      /* flames: tongues that stream up, thin at the top */
        const float tall = max(High * Str * (0.55 + 0.9 * ss(-0.1, 0.35, s)) * ss(2.6, 0.7, s), 0.1); h = q.z / tall;
        [branch] if (tall > 0.11 && s > -0.25) { const float4 n = N.SampleLevel(wr, float3(q.xy * 0.11, q.z * 0.055 - t * 0.62) + Seed, 0); const float4 m = N.SampleLevel(wr, float3(q.xy * 0.27 + (n.gb - 0.5) * 0.35, q.z * 0.12 - t * 1.25), 0); const float f = n.r * 0.62 + m.r * 0.38; o = saturate((f - 0.30 - 0.52 * h + 0.10 * (1 - h)) * 3.6) * ss(-0.25, 0.05, s) * ss(-0.2, 0.15, h); }
    }
    else {
        const float tall = (1.3 + 1.9 * High * Str) * (0.35 + 0.65 * ss(-0.25, 0.7, s) + 0.22 * max(s, 0)) * (Kind < 0.5 ? lerp(1, 0.35 + 0.95 * Gap, FarOut) : 1); h = q.z / max(tall, 0.1);
        [branch] if (h < 1.3 && s > -0.3) { const float3 x = float3(w * (r - Rad * 0.72) + q.xy * 0.22, q.z); const float4 n = N.SampleLevel(wr, x * 0.060 + Seed + float3(0, 0, -t * 0.05), 0); float f = n.r; if (fine) { const float4 m = N.SampleLevel(wr, x * 0.17 + (n.gba - 0.5) * 0.35 + float3(0, 0, -t * 0.12), 0); f = n.r * 0.60 + m.r * 0.40; }
            const float shape = ss(-0.30, 0.10, s) * exp(-max(s - 0.35, 0) * 0.62) * (1 - ss(0.25, 1.15, h)); o = saturate((f - 0.46 + 0.34 * shape - 0.10 * h) * 3.4) * shape; }
    } return o;
}
float3 fire_(float h) { const float3 a = float3(0.55, 0.030, 0.004), b = float3(2.30, 0.330, 0.028), c = float3(4.60, 1.500, 0.200), d = float3(7.50, 4.600, 1.700); return (h < 0.4 ? lerp(a, b, saturate(h / 0.4)) * saturate(h * 5) : h < 0.72 ? lerp(b, c, (h - 0.4) / 0.32) : lerp(c, d, saturate((h - 0.72) / 0.28))); }
float3 flame(float h) { return fire_(h) * disp.rgb; }
float3 dyed(float h, float3 to) { return fire_(h).r * lerp(to, 0.25 * to + 0.75, 0.85 * ss(0.62, 1.0, h)) * disp.rgb; }      /* fire of another colour (its largest part is 1): as bright as a real one, deep at the edge of a tongue, nearly white in its heart */
float3 burn(float h) { [branch] if (Kind > 1.1) return dyed(h, Rgb / max(max(Rgb.r, Rgb.g), max(Rgb.b, 1e-3))); return flame(h); }      /* a ring's */
Out raw_dust(Flat a)
{
    Out o; const float2 px = a.p.xy * pic.z; take((int)who.x); const float3 f = far_at(px), e = own(eye.xyz - At); const float end = length(f) * share(D0.Load(int3(min(px, pic.xy - 1), 0))); o.c = 0; o.z = float2(end, 0); const float3 d = f / length(f), v = own(d); const bool fire = Kind > 0.5 && Kind < 1.5;
    const float back = fire ? 2.6 : 3.6, tall = fire ? High * Str * 1.7 + 0.5 : (1.3 + 1.9 * High * Str) * 2.1; const float2 o_ = in_pipe(e, v, Rad + 0.35 * Wid), i_ = in_pipe(e, v, max(Rad - back * Wid, 0)); float2 seg[2]; seg[0] = float2(o_.x, i_.x < i_.y ? i_.x : o_.y); seg[1] = i_.x < i_.y ? float2(i_.y, o_.y) : float2(1, 0);
    float T = 1; float3 L = 0; const float J = jitter(a.p.xy); const float3 S = own(sun.xyz); const float3 sky = lerp(dn.rgb, up.rgb, 0.72); const float phase = 0.62 + 0.55 * pow(saturate(dot(d, sun.xyz)), 4), far_ = 2.2 * ss(18, 75, Rad); FarOut = Kind < 0.5 ? ss(14, 50, Rad) : 0;
    const float3 L0 = max(light_on(Zz), 1e-4); const float w0 = max(o_.x, 1.0), w1 = max(o_.y, w0 + 0.1); if (o_.y <= 1.0 || o_.y <= o_.x) return o; const float3 al0 = lerp(dye(e.xy + v.xy * w0) / L0, 0.30, 0.45), al1 = lerp(dye(e.xy + v.xy * w1) / L0, 0.30, 0.45);      /* the ground's colour where the ray enters and leaves the ring, never between: that would jump near its middle */
    [loop] for (int k = 0; k < 2; k++) {
        float t0 = max(seg[k].x, 1.0), t1 = min(seg[k].y, end); if (t1 <= t0 || T < 0.06) continue; const float2 g0 = ground(e.xy + v.xy * t0), g1 = ground(e.xy + v.xy * t1); const float z0 = e.z + v.z * t0 - g0.x, z1 = e.z + v.z * t1 - g1.x, slope = (z1 - z0) / (t1 - t0), t00 = t0; if (abs(slope) > 1e-5) { const float a0 = t0 + (tall - z0) / slope, a1 = t0 + (-0.5 - z0) / slope; t0 = max(t0, min(a0, a1)); t1 = min(t1, max(a0, a1)); } else if (z0 > tall) continue; if (t1 <= t0) continue;
        const int n = (int)clamp((t1 - t0) * 1.0, 3, 7); const float dt = (t1 - t0) / n; float t = t0 + dt * J;
        [loop] for (int j = 0; j < n; j++, t += dt) {
            const float3 q = float3(e.xy + v.xy * t, z0 + slope * (t - t00)), al = lerp(al0, al1, saturate((t - w0) / (w1 - w0))); const float r = length(q.xy), s = (Rad - r) / Wid; float h; if (FarOut > 0) Gap = gap_at(q.xy); const float m = body(q, s, h, true); if (m <= 0.004) continue; const float soft = saturate((end - t) / 1.6 + 0.15) * (Kind < 0.5 ? 0.12 * ss(1.5, 9, t) + 0.88 * ss(16, 50, t) : ss(1.5, 9, t));      /* a beat runs through under the eyes of who drives: near them its dust is thin, so that he goes on seeing the road */
            if (fire) { const float x = m * soft * dt * 0.55, al_ = 1 - exp(-x); L += T * al_ * burn(saturate(m * m * 0.62 + m * 0.18 - 0.02 - 0.36 * h) * lerp(0.75, 1, Str)) * 0.44; T *= 1 - al_ * 0.9; }
            else {
                float hh; const float tow = body(q + S * (0.9 + 0.5 * High), (Rad - length(q.xy + S.xy * (0.9 + 0.5 * High))) / Wid, hh, false), lit_ = exp(-tow * 1.9) * (0.55 + 0.45 * saturate(h)); const float x = m * soft * dt * (Kind > 1.5 ? 0.15 : 0.34 * lerp(1, 0.30 + 0.70 * Gap, FarOut)) * min(1, 0.4 + Str) * ss(3, 22, t), al_ = 1 - exp(-x); const float3 glow = Rgb * disp.rgb * heat(s) * Str * (exp(-max(q.z, 0) * 1.1) * 0.6 + (Kind > 1.5 ? 0 : 2.6 * exp(-max(q.z, 0) * 1.5) * ss(0.50, 0.05, P.SampleLevel(wr, q.xy / TILE + Seed, 3).b * EDGE + 0.05 * max(q.z, 0))) + (Kind < 0.5 ? far_ * exp(-max(q.z, 0) * 0.16) * (0.35 + 0.65 * ss(0.42, 0.72, m)) * lerp(1, 0.10 + 1.25 * Gap, FarOut) : 0));      /* the dust right over the cracks is lit from below; higher up it is only dust. Far out, where one sees no crack any more, the light of a beat stands in its front */
                const float3 on_ = sunc.rgb * lit_ * phase * 0.85 + sky * (0.55 + 0.45 * saturate(h)); L += T * al_ * ((Kind > 1.5 ? cold(on_, float3(0.75, 0.82, 0.90), float3(0.20, 0.54, 1.75)) : al * on_) + glow * (Kind > 1.5 ? 0.22 : 0.10 + 0.32 * ss(22, 75, t))); T *= 1 - al_;
            } if (T < 0.06) break;
        }
    }
    o.c = float4(L, 1 - T); o.z.y = end; return o;
}
/* ---- what the front throws up: stones and splinters of road that jump, turn over and roll */
struct Bit { float4 p : SV_Position; float3 w : W; nointerpolation float4 c : C; };
static const float3 ICO[12] = { float3(-0.526, 0.851, 0), float3(0.526, 0.851, 0), float3(-0.526, -0.851, 0), float3(0.526, -0.851, 0), float3(0, -0.526, 0.851), float3(0, 0.526, 0.851), float3(0, -0.526, -0.851), float3(0, 0.526, -0.851), float3(0.851, 0, -0.526), float3(0.851, 0, 0.526), float3(-0.851, 0, -0.526), float3(-0.851, 0, 0.526) };
static const uint FACE[60] = { 0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8, 3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1 };
#define ROUND 64.0      /* so many feet behind the front a stone is taken up again and thrown a second time */
/* where stone k was thrown up, and how long ago; false: not yet */
bool thrown(uint k, float round_, out float r, out float t, out float2 way, out float3 rnd) { const float u = hash(k * 1.37 + Seed * 71); const float x = (Rad - u * round_) / round_, turn = floor(x); r = Rad - frac(x) * round_; t = (Rad - r) / Speed; rnd = hash3(k * 3.31 + turn * 17.7 + Seed * 37); const float a = hash(k * 2.17 + turn * 5.3 + Seed * 11) * TAU; way = float2(cos(a), sin(a)); return r > 0.6 && turn >= 0; }
Bit vs_bit(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Bit o; o.p = float4(0, 0, -2, 1); o.w = 0; o.c = 0; take((int)who.x); float r, t; float2 w; float3 rnd; if (!thrown(k, ROUND, r, t, w, rnd)) return o; const float g = 62, H = High * Str, vz = (7 + 9 * rnd.x) * sqrt(max(H, 0.05)) * 1.15, T = 2 * vz / g, vo = 9 * rnd.y * sqrt(max(H, 0.05)) + 2, late = max(t - T, 0), f = min(t, T); const float2 gr = ground(w * (r + 1)); if (gr.y < 0.05) return o;
    const float size = (0.05 + 0.30 * rnd.z * rnd.z * rnd.z) * min(1.3, 0.5 + 0.5 * H) * ss(T + 0.55, T + 0.15, t) * (H > 0.03 ? 1 : 0); if (size < 0.01) return o; const float hop = vz * 0.3; float3 q = float3(w * (r + vo * f + vo * 0.25 * (1 - exp(-4 * late)) + (rnd.x - 0.5) * 2), gr.x + size * 0.4 + max(vz * f - 0.5 * g * f * f, 0) + max(hop * late - 0.5 * g * late * late, 0));
    const float spin = (f + 0.2 * (1 - exp(-4 * late))) * (6 + 14 * rnd.y), sn = sin(spin), cn = cos(spin); const float3 ax = unit(hash3(k * 7.7 + 1) - 0.5 + 0.01); const uint face = i / 3, corner = i % 3; float3 c = ICO[FACE[face * 3 + corner]]; const float3 u = frac(sin(float3(dot(c, float3(12.99, 78.23, 37.72)), dot(c, float3(39.35, 11.14, 83.16)), dot(c, float3(73.16, 52.24, 9.15))) + k * 1.7) * 43758.5); c *= (0.60 + 0.65 * u.x) * (0.5 + 0.7 * hash3(k * 9.1 + 2)) * size; c = c * cn + cross(ax, c) * sn + ax * dot(ax, c) * (1 - cn);
    o.w = At + abroad(q + c); const float away = length(o.w - eye.xyz); if (away < 12.5 || size * ss(12.5, 19, away) < 0.35 * pixel_at(away)) return o; o.p = on_screen(o.w); o.c = float4(dye(q.xy) * (0.55 + 0.7 * rnd.x), heat((Rad - r) / Wid) * exp(-q.z * 0.5)); return o;
}
float4 raw_bit(Bit i) { take((int)who.x); const float3 e = eye.xyz - i.w; float3 n = unit(cross(ddx(i.w), ddy(i.w))); if (dot(n, e) < 0) n = -n; return float4(i.c.rgb * clamp(light_on(n) / max(light_on(Zz), 1e-4), 0.2, 2.2) + Rgb * disp.rgb * Str * i.c.a * 0.10 * saturate(0.4 - n.z), 1); }
/* ---- the ground under a ring of fire: black and glowing; under a star of frost: white needles of ice that grow outwards */
Lay raw_floor(Flat a)
{
    Lay o; o.c = 0; o.k = 1; take((int)who.x); float3 Q, n, v; if (!surface(a.p.xy, Q, n, v)) return o; const float3 q = own(Q - At); const float r = length(q.xy); if (r > Rad + (Kind > 4.5 ? 7 : Kind > 2.5 ? 0 : 0.4 * Wid)) return o; const float h = q.z - ground(q.xy).x, flat_ = Kind > 4.5 ? ss(0.35, 0.6, dot(n, Zz)) * ss(2.4 + 0.05 * r, 1.4, abs(h)) : ss(0.45, 0.75, dot(n, Zz)) * ss(1.6 + 0.03 * r, 0.7, abs(h)); if (flat_ <= 0) return o; const float px = pixel_at(length(Q - eye.xyz)), s = (Rad - r) / Wid;
    const float4 g = N.SampleLevel(wr, float3(q.xy * 0.13, Seed), 0), g1 = N.SampleLevel(wr, float3(q.xy * 0.55, 0.3 + Seed), log2(max(px * 0.55 * 64, 0.5)));
    if (Kind > 4.5) {      /* where Dark Tooth's five heads will come down: a line of his pink fire round the ground they cover, its tongues lick outwards over the road; inside only a breath of it, so that one sees who stands there. High: how surely somebody is in it, 0 to 1: it turns to orange and teeth grow inwards. All of it lies still in the ring's own feet; only the fire in it moves. It dyes the ground as well as it shines: light alone is not to be seen on snow at noon */
        const float2 w = q.xy / max(r, 0.05); const float t = eye.w, foot = px * pic.y / 1080 / max(abs(own(v).z), 0.06), half_ = max(0.62 + 0.15 * High, foot * 1.5), soft = max(0.25, foot), d = r - Rad;      /* never thinner than three pixels of a picture of 1080 lines, from however far it is seen */
        const float4 f0 = N.SampleLevel(wr, float3(w * 1.9, Seed + t * 0.05), 0), f1 = N.SampleLevel(wr, float3(w * 5.5, d * 0.055 - t * 0.42), 0); const float tall = (1.4 + 6.0 * f0.r * f1.r * 1.7) * (1 - 0.35 * High) + foot, x = saturate((d - half_ * 0.5) / tall);
        const float line_ = ss(half_ + soft, half_ * 0.45, abs(d)), core = ss(half_ * 0.75, 0, abs(d)), lick = d > 0 ? saturate((0.34 + 0.95 * f1.g) * (1 - x) - 0.20) * ss(1, 0.7, x) : 0;
        const float a8 = abs(frac(atan2(q.y, q.x) / TAU * 8) - 0.5) * TAU / 8 * r, in_ = saturate(1 - (Rad - r) / (0.1 + 8.5 * High)), tooth = d < 0 && High > 0.02 ? ss(soft, -soft, a8 - 2.6 * in_ * min(1, 2 * High)) * ss(0, 0.12, in_) * saturate(High * 3) : 0;
        const float3 to = lerp(Rgb / max(max(Rgb.r, Rgb.g), max(Rgb.b, 1e-3)), float3(1, 0.24, 0.01), High * 0.92); const float k = flat_ * saturate(Str), cover = saturate(max(max(line_, tooth * 0.92), lick * 1.25)), burnt = saturate(0.50 * exp(-abs(d) / 2.2) + (d < 0 ? 0.10 : 0));
        o.k.rgb = lerp(1, lerp(1 - burnt, to * 0.42, cover), k); o.c.rgb = k * disp.rgb * (to * (1.15 * line_ + 0.95 * tooth * (1 - line_) + 1.25 * lick * (1 - line_)) + lerp(to, 1, 0.45) * core * (1.0 + 1.1 * f1.r) + to * (d < 0 ? exp(d / 3.0) * 0.16 + 0.02 + 0.03 * High : exp(-d / 1.6) * 0.14)); return o; }
    if (Kind > 2.5) {      /* the cracks that a beat leaves in the road: white hot, then in its colour, then dark, and closed after a second and a half. Rad: where its front is, Wid: so far out they go */
        const float ago = (Rad - r) / Speed, there = flat_ * ss(0.015, 0.07, ago) * ss(1.5, 1.05, ago) * ss(Wid, Wid * 0.93 - 1, r + (g.r - 0.5) * 9); if (there <= 0) return o; const float2 u = q.xy / TILE + Seed, w_ = float2(g1.r, g1.b) - 0.5; const float3 l = own(v); const float edge = P.SampleLevel(wr, u + w_ * 0.008, 0).b * EDGE;
        const float foot = px / max(abs(l.z), 0.03), far_ = ss(0.05, 0.5, foot), w0 = (0.07 + 0.15 * ss(1.5, 0.2, ago)) * (0.45 + 1.1 * g1.g), w = max(w0, foot * 0.5), open_ = (1 - ss(0.55, 1, edge / w)) * w0 / w;
        const float below = P.SampleLevel(wr, u + w_ * 0.008 + l.xy / max(-l.z, 0.12) * 0.16 / TILE, 0).b * EDGE, deep = lerp(1 - ss(0.35, 1.1, below / w), 1, far_);      /* one looks into it: its near wall is dark, the glow lies at its ground */
        const float hot = exp(-ago * 2.4) * Str * lerp(0.10, 1.5, ss(0.36, 0.62, g.r * 0.6 + g1.r * 0.4)), halo = exp(-edge / (0.13 + foot * 0.4)); const float3 white = lerp(Rgb, dot(Rgb, LUM) * float3(1.5, 1.2, 1.15), 0.55 * ss(0.30, 0.0, ago));
        o.k.rgb = 1 - there * (0.80 * open_ + 0.12 * ss(0.5, 0.1, edge)); o.c.rgb = there * disp.rgb * hot * (white * open_ * deep * 1.5 + Rgb * (halo * 0.20 + 0.012)) * lerp(1, 0.65, ss(0.4, 1, r / Wid)); return o; }
    if (Kind < 1.5) { const float burnt = ss(Rad + 0.2 * Wid, Rad - 0.6 * Wid, r + (g.r - 0.5) * 5) * flat_ * min(1, Str * 1.5) * (Kind > 1.1 ? ss(36, 62, length(At - eye.xyz)) : 1); o.k.rgb = 1 - 0.80 * burnt * (0.7 + 0.3 * g1.g); const float ember = ss(0.055, 0.0, abs(g.b - 0.5) - 0.02 * g1.g) * ss(0.40, 0.62, g1.r); o.c.rgb = (burn(0.62) * ember * 0.9 + burn(0.42) * 0.35 * ss(0.5, 0.7, g1.r)) * burnt * exp(-max(s, 0) * 0.9) * Str; return o; }
    const float2 w = q.xy / max(r, 0.05); const float turn = atan2(q.y, q.x) / TAU; const float4 f0 = N.SampleLevel(wr, float3(w * 1.55, r * 0.012 + Seed), 0), f1 = N.SampleLevel(wr, float3(w * 4.3, r * 0.03 + Seed * 2), 0), f2 = N.SampleLevel(wr, float3(w * r * 0.35, Seed) + float3((f1.gb - 0.5) * 0.2, 0), 0); const float reach = Rad * (0.40 + 0.95 * f0.r * f1.r * 1.6 + 0.12 * (f2.g - 0.5)), in_ = ss(reach, reach * 0.55, r); const float vein = ss(0.10, 0.0, abs(f1.b - 0.5)) + 0.8 * ss(0.07, 0.0, abs(f2.b - 0.5)); const float white = saturate(in_ * (0.45 + 0.75 * f2.r + 0.35 * vein)) * flat_ * saturate(Str * 1.4);
    const float3 ice = cold(light_on(n), float3(0.62, 0.74, 0.86), lerp(float3(0.06, 0.38, 1.80), float3(0.20, 0.52, 1.60), white * white) /* thin ice is blue */) * (0.75 + 0.5 * g1.g); const float glint = pow(saturate(g1.b * 1.35 - 0.35), 14) * 5 * white; o.k.rgb = 1 - 0.86 * white; o.c.rgb = ice * white * 0.82 + Rgb * disp.rgb * (0.35 * vein * in_ * flat_ * exp(-max(s, 0) * 1.1) + 0.5 * glint * (0.3 + dot(light_on(n), LUM))) * Str; return o;
}
/* ---- the light of all of them on what stands round them */
Lay raw_light(Flat a)
{
    Lay o; o.c = 0; o.k = 1; float3 Q, n, v; if (!surface(a.p.xy, Q, n, v)) return o; float3 l = 0; const int m = (int)min(cnt.x, RINGS), k = (int)min(cnt2.y, LAMPS);
    [loop] for (int i = 0; i < m; i++) {
        take(i); if (Kind > 2.5) continue; const float3 q = own(Q - At); const float r = max(length(q.xy), 0.1), c = max(Rad - 0.4 * Wid, 0.05); const float2 w = q.xy / r; const float3 e = float3(w * (c - r), 0.7 + (Kind > 0.5 && Kind < 1.5 ? High * 0.4 : 0) - q.z); const float d = dot(e, e), y = 1 - d / 484; if (y <= 0) continue; const float3 N_ = own(n); const float under = r < c ? 0.30 + 0.70 * ss(0, 8, c - r) : 1; const float arc = saturate(c / 5);
        l += (Kind > 0.5 && Kind < 1.1 ? float3(1.55, 0.52, 0.10) : Rgb) * disp.rgb * Str * (saturate(dot(N_, e) * rsqrt(max(d, 1e-3))) * 0.8 + 0.2) * y * y / (1 + d * 0.085) * arc * 0.55 * exp(-Age * 0.15);
    }
    [loop] for (int j = 0; j < k; j++) { const float4 A = lamp[j * 2]; const float3 e = A.xyz - Q; const float d = dot(e, e), y = 1 - d / (A.w * A.w); if (y <= 0) continue; const float4 B = lamp[j * 2 + 1]; l += B.rgb * disp.rgb * saturate(dot(n, e) * rsqrt(max(d, 1e-4)) * 0.8 + 0.2) * y * y / (1 + d / (B.w * B.w)); }
    const float E = max(dot(up.rgb * 0.8 + sunc.rgb * sun.z * 0.35, LUM), 0.10 * disp.w); o.k = float4(1 + l / E, 1); o.c = float4(l * 0.016, 1); return o;
}
/* ---- sparks that leap out of the cracks */
struct Spark { float4 p : SV_Position; float2 u : U; float3 c : C; float w : W; float l : L; };      /* u: along and across, in halves of its width; l: how long it is, in the same */
Spark vs_spark(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Spark o; o.p = float4(0, 0, -2, 1); o.u = 0; o.c = 0; o.w = 0; o.l = 0; take((int)who.x); float r, t; float2 w; float3 rnd; if (!thrown(k + 900, 46, r, t, w, rnd)) return o; const float3 r2 = hash3(k * 5.1 + 7); const float life = 0.16 + 0.42 * r2.x * r2.y, u = t / life; if (u >= 1) return o; const bool fire = Kind > 0.5 && Kind < 1.5, ice = Kind > 1.5; const float g = fire ? -6 : 40; const float2 gr = ground(w * r); if (gr.y < 0.05) return o;
    const float3 v0 = float3(w * (fire ? 6 : 16) * (0.3 + rnd.x) + (r2.xy - 0.5) * 14, (fire ? 12 : 16) + 22 * rnd.y * (0.5 + 0.5 * min(High, 2))); const float3 q = float3(w * r, gr.x + 0.1) + v0 * t - float3(0, 0, 0.5 * g * t * t), V = abroad(v0 - float3(0, 0, g * t)); if (q.z < gr.x) return o; const float3 X = At + abroad(q), e = X - eye.xyz; const float away = length(e), px = pixel_at(away), W = clamp(0.028, px * 0.75, max(px * 0.8, px * pic.y * 0.0012)); if (away < 6) return o;
    const float3 way_ = V * (ice ? 0.010 : 0.022); const float al = min(max(length(way_) - 0.05, 0), px * pic.y * 0.06), pad = W * 2.7; const float3 dir = unit(way_), side = unit(cross(dir, e)); const float2 c = QUAD[i % 6]; const float x = lerp(-pad, al + pad, c.x); o.p = on_screen(X + dir * (x - al) + side * c.y * pad); o.u = float2(x, c.y * pad) / W; o.l = al / W; o.w = away; o.c = (fire ? burn(0.95 - 0.6 * u) : lerp(Rgb, dot(Rgb, LUM), 0.35) * disp.rgb * 2.6) * Str * ss(1, 0.6, u) * min(1, 0.028 / W + 0.15) * ss(6, 16, away); return o;
}
float3 streak(float2 u, float len, float3 c) { const float x = u.x - clamp(u.x, 0, len), d = x * x + u.y * u.y, tail = lerp(1, pow(saturate(u.x / max(len, 1e-3)), 1.7), ss(1.5, 6, len)), core = exp(-d * 1.5), rim = max(exp(-d * 0.42) - 0.047, 0); return (lerp(c, dot(c, LUM) * float3(1.5, 1.35, 1.05), 0.45) * core * 1.25 + c * rim * 0.45) * tail; }
float4 raw_spark(Spark i) { return float4(streak(i.u, i.l, i.c) * step(i.w - 0.3, length(behind(i.p.xy))), 0); }

/* ================================================================== a line on the ground: the cut of a hot saw, a track of frost. A box for each piece of its way; a pixel belongs to the piece it is nearest to */
static const float3 BOX[36] = { float3(0,0,0), float3(0,1,0), float3(1,1,0), float3(0,0,0), float3(1,1,0), float3(1,0,0), float3(0,0,1), float3(1,1,1), float3(0,1,1), float3(0,0,1), float3(1,0,1), float3(1,1,1), float3(0,0,0), float3(1,0,0), float3(1,0,1), float3(0,0,0), float3(1,0,1), float3(0,0,1),
    float3(0,1,0), float3(0,1,1), float3(1,1,1), float3(0,1,0), float3(1,1,1), float3(1,1,0), float3(0,0,0), float3(0,0,1), float3(0,1,1), float3(0,0,0), float3(0,1,1), float3(0,1,0), float3(1,0,0), float3(1,1,0), float3(1,1,1), float3(1,0,0), float3(1,1,1), float3(1,0,1) };      /* seen from inside: its far sides */
bool far_side(uint f, float3 e) { return f == 0 ? e.z > 0 : f == 1 ? e.z < 1 : f == 2 ? e.y > 0 : f == 3 ? e.y < 1 : f == 4 ? e.x > 0 : e.x < 1; }      /* e: the eye in the box's own measure; only the sides behind it are drawn, so each pixel once, and one may stand in it */
struct Piece { float4 p : SV_Position; nointerpolation float j : J; };
Piece vs_cut(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Piece o; const int c = (int)who.x; const float e = cut[c * 2].y * 0.5 + 2.5; const float3 a = path[c * 24 + k].xyz, b = path[c * 24 + k + 1].xyz, d = b - a; const float l = max(length(d), 1e-3); const float3 X = d / l, Y = unit(cross(float3(0, 0, 1), X)), Z = cross(X, Y), q = BOX[i];
    const float3 r = eye.xyz - a, s = float3((dot(r, X) + e) / (l + 2 * e), (dot(r, Y) + e) / (2 * e), (dot(r, Z) + 2.3) / 4.6); o.p = far_side(i / 6, s) ? on_screen(a + X * lerp(-e, l + e, q.x) + Y * lerp(-e, e, q.y) + Z * lerp(-2.3, 2.3, q.z)) : float4(0, 0, -2, 1); o.j = k; return o;
}
float2 to_piece(int at, float3 Q, out float side)      /* how far it is from Q to a piece of the way (squared), how far along; side: + to its left */
{
    const float3 a = path[at].xyz, d = path[at + 1].xyz - a, r = Q - a; const float t = saturate(dot(r, d) / max(dot(d, d), 1e-5)); const float3 s = r - d * t; side = (d.x * r.y - d.y * r.x) >= 0 ? 1 : -1; return float2(dot(s.xy, s.xy) + 0.15 * s.z * s.z, lerp(path[at].w, path[at + 1].w, t));
}
bool nearest(float2 p, float j, out float3 Q, out float3 n, out float3 v, out float u, out float s, out float3 L)      /* u: how far to the side in half widths, s: feet behind its newest point, L: the way to its left */
{
    u = s = 0; L = 0; if (!surface(p, Q, n, v)) return false; const int c = (int)who.x, k = (int)j, at = c * 24 + k, m = (int)cut[c * 2].x; float a, b; const float2 d = to_piece(at, Q, a); [branch] if (k > 0) { if (to_piece(at - 1, Q, b).x < d.x) return false; } [branch] if (k < m - 2) { if (to_piece(at + 1, Q, b).x <= d.x) return false; }
    const float3 w = unit(path[at + 1].xyz - path[at].xyz); L = unit(cross(float3(0, 0, 1), w)); u = a * sqrt(d.x) / max(cut[c * 2].y * 0.5, 0.02); s = d.y; return true;
}
Lay raw_cut(Piece i)
{
    Lay o; o.c = 0; o.k = 1; float3 Q, n, v, L; float u, s; if (!nearest(i.p.xy, i.j, Q, n, v, u, s, L)) return o; const float4 c0 = cut[(int)who.x * 2], c1 = cut[(int)who.x * 2 + 1]; const float hw = c0.y * 0.5, t = c0.z + s / c1.z, hot = exp(-1.5 * t), last = ss(5.5, 3.5, t) * ss(c1.y, c1.y - min(3, c1.y * 0.3), s), fresh = exp(-7 * t);
    const float away = length(Q - eye.xyz), fine_ = saturate(1.6 - pixel_at(away) * 14); const float4 g = N.SampleLevel(wr, Q * 0.42 + c1.x, 0), g1 = N.SampleLevel(wr, Q * 1.7 + c1.x, 1 - fine_); u += (g.r - 0.45) * 0.55 + (g1.g - 0.45) * 0.45 * fine_; const float a = abs(u), dmax = 0.30 + 0.9 * hw, dz = max(-dot(v, n), 0.10), du = dot(v, L) / hw; const float soft = saturate(pixel_at(away) / max(hw, 0.02) * 1.5);
    const float3 l = flame(saturate(0.30 + 0.62 * hot)) * last; const float E = max(dot(up.rgb * 0.8 + sunc.rgb * sun.z * 0.35, LUM), 0.10 * disp.w);
    if (a < 1) {      /* into the groove: where the look meets its wall */
        float h = dmax, uh = u; [loop] for (int j = 1; j <= 9; j++) { const float d = dmax * j / 9.0, x = u + du * d / dz; if (abs(x) >= 1 || d > dmax * sqrt(max(1 - x * x, 0))) { h = d; uh = clamp(x, -1, 1); break; } }
        const float low = h / dmax, flow = N.SampleLevel(wr, float3(Q.xy * 0.55, c1.x + eye.w * 0.06), 0).r, crust = ss(0.36, 0.60, g1.r * 0.55 + flow * 0.45) * saturate(1.30 - 1.5 * hot); const float heat_ = saturate((0.16 + 0.80 * hot) * (0.30 + 0.85 * low) - 0.60 * crust * (1 - 0.55 * hot) + 0.35 * fresh); const float3 rock = light_on(float3(-L.xy * uh * 0.8, 0.45)) * (0.02 + 0.04 * g1.g) * (1 - 0.6 * low);
        const float in_ = ss(1.0, 0.80 - 0.6 * soft, a) * last; o.c.rgb = (rock + flame(heat_) * (0.40 + 0.95 * low) * (0.9 + 0.7 * fresh)) * in_; o.k.rgb = 1 - in_; return o;
    }
    const float out_ = (a - 1) * hw, lip = ss(0.24, 0.02, out_ / max(hw, 0.1)) * last; const float scorch = last * exp(-out_ * 3.2) * (0.60 + 0.35 * g1.g); const float pool = last * (exp(-out_ * 2.4) * 0.42 + exp(-out_ * 0.8) * 0.10) * (0.10 + 0.90 * hot);
    o.k.rgb = (1 - 0.80 * scorch) * (1 + l * pool / E); o.c.rgb = l * pool * 0.05 + flame(saturate(hot * 1.0 - 0.30 * g1.r)) * lip * 0.55; return o;
}
Lay raw_frost(Piece i)      /* a skin of ice with crystals growing out of it to both sides, more here, less there */
{
    Lay o; o.c = 0; o.k = 1; float3 Q, n, v, L; float u, s; if (!nearest(i.p.xy, i.j, Q, n, v, u, s, L)) return o; const float4 c0 = cut[(int)who.x * 2], c1 = cut[(int)who.x * 2 + 1]; const float t = c0.z + s / c1.z, grow = ss(0.0, 0.35, t), thaw = exp(-max(t - 1.1, 0) * 0.9) * ss(c1.y, c1.y - min(5, c1.y * 0.4), s); const float4 b = N.SampleLevel(wr, Q * 0.11 + c1.x, 0), b1 = N.SampleLevel(wr, Q * 0.35 + c1.x, 0);
    const float a = abs(u) * c0.y * 0.5, side = u > 0 ? 0.5 : 0.0, lean = 0.45 + 1.1 * b.g; const float4 f = N.SampleLevel(wr, float3(s * 0.80 + a * lean * 0.8, a * 0.07 + side, c1.x + b.r * 0.3), 0), f1 = N.SampleLevel(wr, float3(s * 2.3 - a * lean * 1.7, a * 0.20 + side, c1.x + 0.4), 0), g = N.SampleLevel(wr, Q * 1.9, 0), g1 = N.SampleLevel(wr, Q * 4.3, 0);
    const float reach = c0.y * (0.35 + grow * (0.25 + 2.3 * b1.r * b1.r + 1.5 * max(f.r - 0.38, 0) + 0.9 * max(f1.r - 0.40, 0))), in_ = saturate((reach - a) / (0.55 * reach)), core = ss(c0.y * 0.62, c0.y * 0.10, a + (g.r - 0.45) * 0.5); const float needle = ss(0.34, 0.62, max(f.r, f1.r * 0.95)), grain = 0.70 + 0.55 * (g1.g - 0.35);
    const float white = saturate((in_ * (0.18 + 0.62 * needle) + core * (0.22 + 0.45 * g.g)) * grain) * thaw * ss(0.45, 0.75, abs(n.z) + 0.2), ice = saturate(in_ * 0.8 + core) * thaw; if (ice <= 0.003) return o;
    const float tw = frac(g1.b * 7 + dot(v, float3(3.1, 2.3, 1.7)) * 2.5); const float glint = pow(saturate(g1.a * 1.5 - 0.45), 6) * pow(tw, 14) * 9 * white; const float3 E = lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5), day_ = light_on(float3(0, 0, 1)); const float warm = ss(1.0, 1.35, day_.r / max(day_.b, 1e-4)); /* as in cold() */ o.k.rgb = lerp(lerp(1, float3(0.55, 0.68, 0.82), ice), lerp(float3(1.45, 1.75, 2.05), float3(0.34, 0.92, 3.90), warm), white);      /* it brightens what is there: so it is dark in the shadow and light in the sun */ const float shine = pow(saturate(dot(unit(n + (g.gba - 0.45) * 0.22), unit(sun.xyz - v))), 60) * 0.5 * ice;
    o.c.rgb = float3(0.42, 0.53, 0.64) * E * white * (0.55 + 0.7 * f1.g) + float3(0.14, 0.36, 0.72) * disp.rgb * white * (0.05 + 0.14 * warm + 0.75 * exp(-3.2 * t)) + cold(sunc.rgb * 0.8 + up.rgb, 1, float3(0.55, 0.95, 1.80)) * glint + cold(sunc.rgb, 1, float3(0.45, 0.90, 1.80)) * shine; return o;
}

/* ================================================================== strands: silk (three plies twisted into a rope, loose hairs about it), molten cheese (one body, thick at its ends) */
#define SEGS 32
struct Rope { float4 p : SV_Position; float3 w : W; float3 n : N; float3 t : T; float4 u : U; nointerpolation float4 k : K; nointerpolation float4 g : G; };      /* g: glow, age, how much of a rope it is (not a thread), how far it is; t: the way along it, as long as light reaches there between the plies; u: feet along it, round it 0..1, how much of a pixel it fills, how thin it has been drawn; k: kind, seed, which ply, torn */
float3 hang(float4 a, float4 b, float4 c, float t, float len)      /* the middle of the rope at t */
{
    float3 p = lerp(a.xyz, b.xyz, t); p.z -= a.w * 4 * t * (1 - t); const float3 d = unit(b.xyz - a.xyz), s = unit(cross(d, float3(0.13, 0.21, 0.97))), w = cross(d, s); const float amp = min(0.012 * len, 0.30) * (0.10 + 0.9 * c.x * c.x) * (c.w > 0.5 ? 0.3 : 1);
    return p + (s * sin(eye.w * 61 + a.x) * sin(t * 9.42478) + w * sin(eye.w * 47 + b.y) * sin(t * 6.283185)) * amp * sin(3.14159 * t);
}
Rope vs_rope(uint i : SV_VertexID, uint inst : SV_InstanceID)
{
    Rope o; o.p = float4(0, 0, -2, 1); o.w = o.n = o.t = 0; o.u = o.k = o.g = 0; const float4 a = strand[inst * 4], b = strand[inst * 4 + 1], c = strand[inst * 4 + 2], e = strand[inst * 4 + 3]; const uint q = i / 6, ply = q / (SEGS * 4), side = q % 4, seg = (q / 4) % SEGS; const float2 cr = float2(i % 6 == 2 || i % 6 == 3 || i % 6 == 5, i % 6 == 1 || i % 6 == 4 || i % 6 == 5); const uint ring_ = seg + (uint)cr.x;
    const float len = max(e.y, 0.05), torn = c.y, off = saturate((torn - 0.30) / 0.70), brk = e.z; const bool cheese = c.w > 0.5; float t = ring_ / (float)SEGS, free_ = 0;      /* it tears: both halves spring back to their ends and hang */
    if (off > 0) { const bool first = seg < SEGS / 2; if (seg == SEGS / 2) return o; const float x = first ? ring_ / (SEGS * 0.5) : (SEGS - ring_) / (SEGS * 0.5 - 1); const float h = (first ? brk : 1 - brk) * (1 - 0.72 * off * (2 - off)); t = first ? x * h : 1 - x * h; free_ = x; }
    const float dt = 0.004; const float3 p0 = hang(a, b, c, t, len), p1 = hang(a, b, c, t + dt, len), T = unit(p1 - p0), S = unit(cross(T, float3(0.13, 0.21, 0.97))), W = cross(T, S); const float s = t * len, far_ = length(p0 - eye.xyz), line_ = a_line() * pixel_at(far_), stout = ss(0.20, 0.75, b.w), th = cheese ? b.w : max(b.w, (2.4 + (4.6 + 6.0 * min(floor(e.w) / 100, 1)) * stout) * line_), whip = frac(e.w); float r, ang, lit = 1; float3 mid = p0;      /* never thinner on the screen than some lines of 1440 */ o.g = float4(floor(e.w) / 100, c.z, stout, far_); const float4 rnd = float4(hash3(ply * 3.7 + e.x * 61), hash(ply * 7.7 + e.x * 13)); const float end_ = pow(abs(2 * t - 1), 3), swing = 3.0 + 5.0 * rnd.x;
    if (cheese) {      /* four of the six: its body; the other two: threads beside it, which come out of it and go back in */
        const float bead = pow(saturate(0.5 + 0.5 * sin(s * 1.15 + eye.w * 1.4 + e.x * 70)), 9), lump = sin(s * 0.8 + e.x * 40) * 0.6 + sin(s * 2.1 + e.x * 90) * 0.4; r = 0.5 * th * (lerp(0.30, 2.3, end_) + 0.12 * lump + 0.55 * bead * (1 - end_)) * (1 - 0.55 * off * free_) * (1 - 0.35 * c.x); if (off > 0) r *= (1 + 0.9 * ss(0.8, 1, free_) * (1 - off)) * sqrt(saturate((1 - free_) * 8));
        if (ply > 3) { const float f = 4 * t * (1 - t); mid += (S * (rnd.x - 0.5) + W * (rnd.y - 0.5)) * th * (2.0 + 3.5 * rnd.z) * f; mid.z -= th * (1 + 2 * rnd.w) * f * (0.3 + 0.7 * abs(T.x) + 0.7 * abs(T.y)); r *= 0.10 + 0.14 * rnd.w + 0.25 * end_; ang = (side + cr.y) / 4.0 * TAU; } else ang = (ply * 4 + side + cr.y) / 16.0 * TAU;
        mid.z -= off * free_ * free_ * len * 0.16; }
    else {
        const bool hair = ply > 2; const float tw = s * min(0.85 / max(th, 0.12), 0.7 * SEGS / len); const float phi = hair ? rnd.x * TAU + t * swing * 2 : ply * TAU / 3 + tw; const float fray = saturate(torn * 2.2) * (0.35 + 0.65 * (off > 0 ? free_ : saturate(1 - abs(t - brk) * 5)));
        const float3 away_ = S * cos(phi) + W * sin(phi); const float ro = th * (hair ? 0.42 + 0.55 * sin(3.14159 * t) * (0.4 + rnd.z) * (0.75 + 0.25 * sin(eye.w * (1.5 + rnd.w) + rnd.y * 9)) : 0.25) * (1 + 1.6 * fray); const float solid = th / max(b.w, 0.01); mid += away_ * ro + (S * (rnd.x - 0.5) + W * (rnd.y - 0.5)) * fray * th * 2.4; mid.z -= off * free_ * free_ * len * (0.10 + 0.14 * rnd.z); r = th * (hair ? 0.022 + 0.02 * rnd.w : min(0.29 * (0.9 + 0.1 * solid), 0.36)) * (1 - 0.5 * fray) * (1 - 0.7 * off * free_); ang = (side + cr.y) / 4.0 * TAU + (hair ? 0 : tw);
        if (!hair) lit = lerp(0.16, 1, saturate(dot(S * cos(ang) + W * sin(ang), away_) * 0.75 + 0.45 + fray)); }
    if (off > 0 && whip > 0) {      /* it lashes back: a wave runs out to the loose end, which cracks like a whip */ const float x2 = free_ * free_, ph = 8.5 * free_ - c.z * 23 + e.x * 6.28, amp = whip * len * 0.17 * x2 * (1 - 0.55 * off); mid += (S * sin(ph) + W * cos(ph * 0.83 + 1)) * amp; mid.z += whip * off * x2 * len * 0.13; }
    r *= saturate(1.5 - 1.5 * off * off) * sqrt(saturate(min(t, 1 - t) * SEGS * (cheese ? 0.6 : 2))); const float away = length(mid - eye.xyz), px = pixel_at(away), R = max(r, cheese && ply < 4 ? 1.5 * a_line() * px : 0.62 * px); const float3 n = S * cos(ang) + W * sin(ang); o.w = mid + n * R; o.n = n; o.t = T * lit; o.u = float4(s, cheese ? ang / TAU : (side + cr.y) / 4.0 + ply * 0.37, saturate(r / R), r / max(th, 0.01)); o.k = float4(c.w, e.x, ply, torn); o.p = on_screen(o.w); if (away < 1.2) o.p = float4(0, 0, -2, 1); return o;
}
float4 raw_rope(Rope i)
{
    const float3 v = unit(eye.xyz - i.w); float3 n = unit(i.n), T = unit(i.t); const float lit = saturate(length(i.t)); if (dot(n, v) < 0) n = -n; const float nv = saturate(dot(n, v)); const float3 H = unit(v + sun.xyz), sky = lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5); const float back = pow(saturate(dot(-v, sun.xyz)), 5);
    if (i.k.x > 0.5) {      /* cheese: light goes some way into it, its skin shines with fat */
        const float4 g = N.SampleLevel(wr, float3(i.w.xy * 0.55, i.w.z * 0.16 + eye.w * 0.05), 0), g1 = N.SampleLevel(wr, float3(i.w.xy * 1.9, i.w.z * 0.5), 0); const float thin = saturate(1.15 - i.u.w * 1.6); n = unit(n + (g.gba - 0.5) * 0.45 + (g1.gba - 0.5) * 0.18); const float3 alb = lerp(float3(0.40, 0.21, 0.026), float3(0.56, 0.42, 0.14), saturate(0.75 * g.r + 0.40 * thin)) * (0.30 + 0.70 * nv); const float3 q = unit(v - T * dot(v, T)), wet = unit(q + 0.75 * unit(cross(T, q)) * (T.z < 0 ? -1 : 1)); const float gloss = pow(saturate(dot(n, wet)), 26) * (0.35 + 0.9 * g1.r), gloss1 = pow(saturate(dot(n, unit(q - 1.3 * cross(T, q)))), 40) * 0.35; const float d = saturate(dot(n, sun.xyz) * 0.75 + 0.25); const float3 R = reflect(-v, n); const float f = 0.05 + 0.95 * pow(1 - nv, 5);
        float3 col = alb * (sunc.rgb * d + sky * (0.40 + 0.60 * nv)) * 0.80 + float3(0.75, 0.24, 0.02) * sunc.rgb * (0.05 + 0.45 * back) * (0.3 + 0.7 * thin); col += sunc.rgb * (pow(saturate(dot(n, H)), 120) * 2.2 + pow(saturate(dot(n, H)), 18) * 0.12) + lerp(dn.rgb, up.rgb, ss(-0.1, 0.6, R.z)) * f * 0.5 + (up.rgb * 0.75 + sunc.rgb * 0.22) * (gloss + gloss1); const float hot = 0.16 + 0.60 * exp(-0.55 * i.g.y) + 1.3 * i.g.x; col += disp.rgb * lerp(float3(1.9, 0.52, 0.030), float3(2.6, 1.35, 0.22), saturate(hot * 0.6 * g.r + 0.35 * i.g.x)) * hot * (0.35 + 0.65 * nv) * (0.55 + 0.75 * g.r) * (0.75 + 0.45 * ss(30, 90, i.g.w)); return float4(col, saturate(i.u.z * 1.5) * ss(0.02, 0.22, nv)); }      /* molten: it glows from within */
    const float hair = i.k.z > 2.5 ? 1 : 0; const float4 f = N.SampleLevel(wr, float3(i.u.y * 2.3, i.u.x * 0.10, i.k.y), 0), f1 = N.SampleLevel(wr, float3(i.u.y * 7.1, i.u.x * 0.35, i.k.y * 3), 0); const float st = 0.35 + 0.75 * f.r + 0.55 * (f1.r - 0.35); n = unit(n + (float3(f1.g, f1.b, f1.r) - 0.45) * 0.4);
    const float th = dot(T, H), tv = dot(T, v), sp = pow(saturate(sqrt(max(1 - th * th, 0))), 90), diff = saturate(dot(n, sun.xyz) * 0.72 + 0.28); const float3 alb = float3(0.60, 0.61, 0.63) * st * lerp(1, 0.70, ss(35, 100, i.g.w)); float3 col = alb * lit * (sunc.rgb * diff + sky * (0.45 + 0.55 * nv)) + lit * (sunc.rgb * (sp * 0.38 * f1.g * f1.g * 2 + back * 0.35) + up.rgb * pow(saturate(1 - abs(tv)), 4) * 0.06);
    const float dew = pow(saturate(f1.b * 1.5 - 0.5), 14) * 3.0; float dewy = 0; {      /* silk has a light of its own, the more the farther it is, and a gleam runs along it: it is to be seen across the arena */
        const float run = frac(i.u.x / 24 - eye.w * 1.7 + i.k.y), run1 = frac(i.u.x / 60 - eye.w * 1.1 + i.k.y * 3), pulse = exp(-sq((run - 0.5) * 9)) + 1.4 * exp(-sq((run1 - 0.5) * 16)), far1 = ss(35, 100, i.g.w), k = lerp(0.35, 1, i.g.z) * (hair > 0 ? 0.4 : 1);
        dewy = dew; col += disp.rgb * float3(0.80, 0.93, 1.16) * lit * k * (0.05 + 0.10 * far1 + 0.40 * i.g.x + pulse * (0.55 + 1.6 * far1 + 2.2 * i.g.x) * (0.6 + 0.6 * f1.r)); }
    col += (sunc.rgb * 0.6 + up.rgb) * dewy; return float4(col, i.u.z * (hair > 0 ? 0.70 : ss(0.0, 0.30, nv)) * ss(1.0, 0.75, i.k.w));
}

/* ================================================================== a brood: 24 spiders of steel and silk. Where each sits is said in spider[]; what the scene shows there sets it down (ps_seat) */
float4 raw_seat(Flat a)      /* x: so far down, yzw: the way up from the ground there; w > 1: nothing to be seen of it */
{
    const int sw = (int)who.x, k = (int)swarm[sw * 4 + 2].z + (int)a.p.x; const float4 s0 = spider[k * 3], s1 = spider[k * 3 + 1]; const float3 u = s1.xyz; const float reach = floor(s1.w) / 8.0, top = 1.6; float was = 0, hit = -1; bool open_ = false, own_ = false; const int n = 16;
    [loop] for (int j = 0; j <= n; j++) { const float h = top - (top + reach) * j / n; const float3 X = s0.xyz + u * h; const float4 c = on_screen(X); const float2 p = pixel_of(c); if (c.w < 1 || any(p < view.xy + 2) || any(p > view.zw - 3)) continue; const float d = length(X - eye.xyz) - length(behind(p)); if (d < 0) { open_ = true; was = h; } else { if (open_ && d < 1.4) hit = h; else if (open_ && d < 12 && reach > 2.6) { hit = h; own_ = true; } /* the near side of his own car hides the place (a low bonnet, seen from beside it): it sits where it would vanish, not in the air at the height of the roof */ break; } }
    if (hit < -50 || !open_ || (hit == -1 && was != 0 && was < -reach + 0.01)) return float4(0, u * 0.5); if (hit == -1) return float4(0, u * 0.5);
    float lo = hit, hi_ = was; [loop] for (int m = 0; m < 5; m++) { const float h = 0.5 * (lo + hi_); const float3 X = s0.xyz + u * h; const float2 p = pixel_of(on_screen(X)); if (length(X - eye.xyz) > length(behind(p))) lo = h; else hi_ = h; }
    const float3 X = s0.xyz + u * lo; float3 Q, nn, v; float3 w = u; if (own_) return float4(hi_, u); if (surface(pixel_of(on_screen(X)), Q, nn, v) && dot(nn, u) > 0.35) w = unit(lerp(u, nn, 0.75)); return float4(lo, w);
}
struct Bug { float4 p : SV_Position; float3 w : W; float3 n : N; float3 l : L; nointerpolation float4 k : K; };      /* l: in its own feet; k: 0 its silk body, 1 its head, 2 a leg; its number, how far along the leg, how its mark glows */
void seat(uint inst, out float3 at, out float3 X, out float3 Y, out float3 Z, out float size)
{
    const int k = (int)swarm[(int)who.x * 4 + 2].z + (int)inst; const float4 s0 = spider[k * 3], s1 = spider[k * 3 + 1], s2 = spider[k * 3 + 2], g = G.Load(int3(inst, 2 * RINGS + (int)who.x, 0)); size = s0.w; const bool seen_ = dot(g.yzw, g.yzw) > 0.5; Z = seen_ ? unit(g.yzw) : s1.xyz; at = s0.xyz + s1.xyz * (seen_ ? g.x : abs(floor(s1.w) - 20) < 0.5 ? 0 : -0.45); Y = unit(s2.xyz - Z * dot(s2.xyz, Z)); X = cross(Y, Z);
}
float3 egg_like(float2 uv, float3 r) { const float a = uv.x * TAU, b = uv.y * 3.14159265; return float3(sin(b) * cos(a), cos(b), sin(b) * sin(a)) * r; }
Bug vs_spider(uint i : SV_VertexID, uint inst : SV_InstanceID)
{
    Bug o; float3 at, X, Y, Z; float size; seat(inst, at, X, Y, Z, size); const int id = (int)swarm[(int)who.x * 4 + 2].z + (int)inst; const float num = frac(spider[id * 3 + 1].w), run = fmod(spider[id * 3 + 2].w, 512); const float2 cr = float2(i % 6 == 2 || i % 6 == 3 || i % 6 == 5, i % 6 == 1 || i % 6 == 4 || i % 6 == 5); float3 l, n; o.k = float4(0, num, 0, 1); const float beat = sin(run * 2), away = length(at - eye.xyz); size *= clamp(13 * a_line() * pixel_at(away) / max(size, 0.4), 1, 1.95); const float px = pixel_at(away) / max(size, 0.05);      /* from afar they are larger: a body is never narrower than about 11 lines of 1440 */
    if (i < 432) { const bool head = i >= 288; const uint q = (head ? i - 288 : i) / 6; const uint2 g = head ? uint2(6, 4) : uint2(8, 6); const float2 uv = (float2(q % g.x, q / g.x) + cr) / g; const float3 r = head ? float3(0.25, 0.32, 0.19) : float3(0.42, 0.56, 0.40); const float3 e = egg_like(uv, r); n = unit(e / (r * r)); l = e + (head ? float3(0, 0.16, 0.36) : float3(0, -0.62, 0.50 + 0.03 * beat)); o.k.x = head ? 1 : 0; }
    else {
        const uint j = i - 432, leg = j / 72, sg = (j % 72) / 24, sd = (j % 24) / 6; const float sgn = leg & 1 ? 1 : -1; const uint pair = leg / 2; const float ang = pair == 0 ? 0.50 : pair == 1 ? 1.12 : pair == 2 ? 1.92 : 2.62, far_ = pair == 0 ? 1.38 : pair == 3 ? 1.42 : 1.12; const float ph = run + ((pair + (leg & 1)) & 1) * 3.14159 + pair * 0.45; const float2 d = float2(sin(ang) * sgn, cos(ang));
        const float3 hip = float3(d * 0.20 + float2(0, 0.12), 0.34), foot = float3(d * far_ + float2(0, 0.10 + 0.26 * cos(ph)), 0.26 * max(sin(ph), 0)), knee = float3(lerp(hip.xy, foot.xy, 0.36), 0.92 + 0.10 * sin(ph)), ankle = float3(lerp(hip.xy, foot.xy, 0.80), 0.46 + foot.z * 0.7); const float3 A_ = sg == 0 ? hip : sg == 1 ? knee : ankle, B_ = sg == 0 ? knee : sg == 1 ? ankle : foot;
        const float3 T = unit(B_ - A_), S = unit(cross(T, float3(0.1, 0.2, 1))), W = cross(T, S); const float ra = sg == 0 ? 0.070 : sg == 1 ? 0.060 : 0.042, rb = sg == 0 ? 0.060 : sg == 1 ? 0.042 : 0.012, r = lerp(ra, rb, cr.x), R = max(r, 0.75 * px), a = (sd + cr.y) / 4.0 * TAU; n = S * cos(a) + W * sin(a); l = lerp(A_, B_, cr.x) + n * R; o.k = float4(2, num, (sg + cr.x) / 3, 1); }
    o.k.w = floor(spider[id * 3 + 2].w / 512) / 15; o.l = l; o.w = at + (X * l.x + Y * l.y + Z * l.z) * size; o.n = X * n.x + Y * n.y + Z * n.z; o.p = on_screen(o.w); if (away < 1.5 || size < 0.02) o.p = float4(0, 0, -2, 1); return o;
}
float4 raw_spider(Bug i)
{
    const float3 v = unit(eye.xyz - i.w); float3 n = unit(i.n); if (dot(n, v) < 0) n = -n; const float3 H = unit(v + sun.xyz), R = reflect(-v, n); const float nv = saturate(dot(n, v)), ao = 0.35 + 0.65 * ss(0.05, 0.75, i.l.z); const float4 g = N.SampleLevel(wr, i.l * 0.9 + i.k.y, 0); const float3 E = light_on(n) * ao, sky = lerp(dn.rgb, up.rgb, ss(-0.3, 0.6, R.z)); float3 col;
    if (i.k.x < 0.5) {      /* its body: wound silk over a dark core, a red mark */
        const float wind = N.SampleLevel(wr, float3(i.l.x * 0.5, i.l.y * 3.1 + i.l.z * 1.4, i.k.y), 0).r; const float far_ = ss(30, 90, length(eye.xyz - i.w)); const float2 m = float2(abs(i.l.x), i.l.y + 0.60) / (1 + 0.75 * far_); const float mark = i.l.z > 0.62 ? ss(0.02, -0.02, m.x - 0.035 - 0.42 * abs(m.y)) * ss(0.26, 0.22, abs(m.y)) : 0; const float3 alb = lerp(float3(0.80, 0.80, 0.77) * (0.55 + 0.6 * wind), float3(0.55, 0.02, 0.015), mark); col = alb * E * lerp(1, 0.72, far_) + sunc.rgb * (pow(saturate(dot(n, H)), 24) * 0.35) + sky * pow(1 - nv, 4) * 0.35 + float3(2.2, 0.030, 0.012) * disp.rgb * mark * (0.30 + 0.9 * i.k.w + 0.5 * far_) + float3(1.5, 0.05, 0.03) * disp.rgb * i.k.w * i.k.w * 0.30 * (0.3 + 0.7 * nv); }
    else {      /* steel, worn */
        const float rust = ss(0.52, 0.66, g.r); const float3 alb = i.k.x < 1.5 ? float3(0.46, 0.46, 0.47) : lerp(float3(0.62, 0.62, 0.63), float3(0.30, 0.30, 0.32), ss(0.2, 0.9, abs(frac(i.k.z * 3) - 0.5) * 2)); col = lerp(alb, float3(0.28, 0.13, 0.06), rust * 0.6) * E * 0.75 + (sunc.rgb * pow(saturate(dot(n, H)), 40) * 1.7 + sky * (0.18 + 0.6 * pow(1 - nv, 4))) * (1 - 0.6 * rust) * ao;
        if (i.k.x < 1.5) { const float3 e = i.l - float3(0, 0.16, 0.36); const float2 q = float2(abs(e.x), e.z); const float eyes_ = e.y > 0.12 ? max(max(ss(0.055, 0.035, length(q - float2(0.055, 0.045))), ss(0.045, 0.028, length(q - float2(0.150, 0.060)))), max(ss(0.040, 0.024, length(q - float2(0.060, 0.120))), ss(0.036, 0.020, length(q - float2(0.135, 0.125))))) : 0; col = lerp(col, float3(4.2, 0.16, 0.05) * disp.rgb, eyes_); } }
    return float4(col, 1);
}
struct Spot { float4 p : SV_Position; nointerpolation float4 c : C; nointerpolation float3 z : Z; };
Spot vs_shade(uint i : SV_VertexID, uint inst : SV_InstanceID) { Spot o; float3 at, X, Y, Z; float size; if (inst < (uint)swarm[(int)who.x * 4 + 2].y) seat(inst, at, X, Y, Z, size); else { at = swarm[(int)who.x * 4 + 1].xyz - float3(0, 0, 1.75); X = float3(1, 0, 0); Y = float3(0, 1, 0); Z = float3(0, 0, 1); size = 2.3; } const float3 q = BOX[i] * 2 - 1; const float r = 1.7 * size; const float3 d = eye.xyz - at, s = float3(dot(d, X), dot(d, Y), dot(d, Z) / 0.6) / r * 0.5 + 0.5; o.p = far_side(i / 6, s) ? on_screen(at + X * q.x * r + Y * q.y * r + Z * q.z * r * 0.6) : float4(0, 0, -2, 1); o.c = float4(at, size); o.z = Z; return o; }
Lay raw_shade(Spot i) { Lay o; o.c = 0; o.k = 1; const float3 d = eye.xyz + behind(i.p.xy) - i.c.xyz; const float h = dot(d, i.z); const float2 q = float2(length(d - i.z * h), h) / i.c.w; const float s = exp(-q.x * q.x * 2.4) * ss(0.7, 0.1, abs(q.y)) * 0.62 + exp(-q.x * q.x * 0.9) * 0.14 * ss(0.9, 0.2, abs(q.y)); o.k.rgb = 1 - s * ss(1.7, 1.2, q.x); return o; }
/* ---- the egg they come out of: 4 ft of wound silk in which something moves; it bursts into shreds */
struct Egg { float4 p : SV_Position; float3 w : W; float3 n : N; float3 l : L; float2 u : U; nointerpolation float4 k : K; };      /* u: across and along its ribbon, k: since it burst, seed, its jerks, which ribbon */
Egg vs_egg(uint i : SV_VertexID)
{
    Egg o; o.p = float4(0, 0, -2, 1); o.w = o.n = o.l = 0; o.u = 0; o.k = 0; const bool last = who.x > LAST - 0.5; const int s = (int)who.x & (LAST - 1); const float4 a = swarm[s * 4]; float4 b = swarm[s * 4 + 1]; if (last) b = swarm[s * 4 + 3]; const float sz = swarm[s * 4 + 2].x, big = last ? 1.7 : max(floor(sz) / 64, 0.2), seed = frac(sz) + (last ? 0.37 : 0), t = last ? max(b.w, 0.001) : a.w > 0.5 ? b.w : 0; const uint q = i / 6, col = q % 48, row = q / 48, half_ = row / 7; const float2 cr = float2(i % 6 == 2 || i % 6 == 3 || i % 6 == 5, i % 6 == 1 || i % 6 == 4 || i % 6 == 5), uv = (float2(col, row) + cr) / float2(48, 14), um = float2((col + 0.5) / 48, (half_ + 0.5) / 2); const float3 r = float3(1.62, 2.0, 1.62);
    const float jerk = pow(saturate(sin(eye.w * 7.3 + seed * 20)), 8) + 0.6 * pow(saturate(sin(eye.w * 11.7 + seed * 33)), 10); float3 e = egg_like(uv, r); const float3 d = unit(e); const float w0 = N.SampleLevel(wr, float3(d.xy, d.z + eye.w * 0.35) * 0.21 + seed, 0).r, w1 = N.SampleLevel(wr, d * 0.26 + seed, 0).r; e *= 0.92 + 0.14 * w1 + 0.30 * (w0 - 0.4) * (0.3 + 1.4 * jerk); const float roll = seed * 6.28 + 0.12 * jerk; const float cs = cos(roll), sn = sin(roll); e = float3(e.x * cs - e.y * sn, e.x * sn + e.y * cs, e.z);
    if (t > 0) {      /* each half of a meridian is one ribbon of torn silk: it flies off, straightens, curls and flutters, comes down, is gone */
        const float id = col + half_ * 48; const float3 h = hash3(id * 1.73 + seed * 91); float3 m = unit(egg_like(um, r)); m = float3(m.x * cs - m.y * sn, m.x * sn + m.y * cs, m.z); const float life = 0.45 + 0.70 * h.x, x = t / life; if (x >= 1) return o; const float3 c = (m + float3(0, 0, 0.55)) * (6 + 15 * h.y) * (last ? 1.6 : 1) * (1 - exp(-3.2 * t)) / 3.2 - float3(0, 0, 7 * t * t) + m * r;
        const float y = (row - half_ * 7 + cr.y) / 7.0 - 0.5, z = cr.x - 0.5, L = (1.5 + 2.2 * h.z) * (1 - 0.6 * x * x), wide = (0.16 + 0.34 * h.x * h.x) * (1 - x * x), bend = 2.5 + 5 * h.y; const float an = t * (3 + 9 * h.z) + h.x * 6; const float3 ax = unit(h - 0.5), T0 = unit(cross(m, ax)), B0 = cross(T0, m), T1 = T0 * cos(an) + m * sin(an), M1 = m * cos(an) - T0 * sin(an); const float ph = y * bend + sin(y * 5 + eye.w * (9 + 6 * h.y) + h.z * 6) * 0.35;
        e = c + (T1 * sin(ph) + M1 * (1 - cos(ph))) / bend * L * 1.6 + B0 * z * wide * (1 + 0.5 * sin(y * 9 + h.x * 9)) + M1 * z * wide * sin(y * 7 + eye.w * 5); o.k.w = id; }
    o.l = d * r; o.u = float2(cr.x, (row - half_ * 7 + cr.y) / 7.0); o.w = b.xyz + e * big; if (a.w < 0.5) o.w.z = max(o.w.z, b.z - 1.9); o.n = float3(d.x * cs - d.y * sn, d.x * sn + d.y * cs, d.z); o.k.xyz = float3(t, seed, jerk); o.p = on_screen(o.w); if (length(o.w - eye.xyz) < 2) o.p = float4(0, 0, -2, 1); return o;
}
float wound(float3 d, float3 A, float seed, float k)      /* threads that run round it across the way A */
{
    const float3 B = unit(cross(A, float3(0.31, 0.77, 0.55))), C = cross(A, B); const float c = dot(d, A), an = atan2(dot(d, B), dot(d, C)) / TAU; const float a = N.SampleLevel(wr, float3(c * 1.05 + seed, an * 1.0, seed), 0).r, b = N.SampleLevel(wr, float3(c * 3.1 + 0.3 * a, an * 2.0, seed + 0.37), 0).r; return pow(saturate(a * 0.45 + b * 0.75 - 0.10), 1.3) * k;
}
float4 raw_egg(Egg i)
{
    const float3 v = unit(eye.xyz - i.w); float3 g = unit(cross(ddx(i.w), ddy(i.w))); if (dot(g, v) < 0) g = -g; const float3 H = unit(v + sun.xyz); const float back = pow(saturate(dot(-v, sun.xyz) * 0.5 + 0.5), 3);
    if (i.k.x > 0) {      /* a ribbon: frayed at its sides and ends, thin enough for the sun */
        const float4 f = N.SampleLevel(wr, float3(i.u.x * 1.3, i.u.y * 0.35, i.k.w * 0.137), 0), f1 = N.SampleLevel(wr, float3(i.u.x * 4.1, i.u.y * 0.55, i.k.w * 0.291), 0); const float ends = 4 * i.u.y * (1 - i.u.y), side = 4 * i.u.x * (1 - i.u.x); clip(side * 0.9 + ends * 0.8 + (f1.r - 0.5) * 2.2 + (f.r - 0.5) * 1.2 - 0.72); const float st = 0.45 + 0.75 * f1.r; return float4(float3(0.50, 0.50, 0.48) * st * (light_on(g) * 0.70 + light_on(-g) * 0.30) + sunc.rgb * back * 0.10 + float3(3.2, 0.16, 0.06) * disp.rgb * exp(-13 * i.k.x) * (0.4 + f.r), 1); }
    /* a skin one can see into: threads of silk over it, veins in it, a red light behind it that beats like a heart, and the legs of those who want to get out moving before that light */
    const float3 d = unit(i.l), n0 = unit(i.n); const float a = wound(d, unit(float3(0.2, 1, 0.3)), i.k.y, 1), b = wound(d, unit(float3(0.8, 0.5, -0.5)), i.k.y + 0.21, 0.95), c = wound(d, unit(float3(-0.6, 0.35, 0.8)), i.k.y + 0.63, 0.90), top = max(a, max(b, c)); const float4 fine_ = N.SampleLevel(wr, i.l * 1.3, 0);
    const float px = pixel_at(length(i.w - eye.xyz)), tm = eye.w, glow = swarm[((int)who.x & (LAST - 1)) * 4 + 2].w, beat = pow(0.5 + 0.5 * sin(tm * 7.5 + i.k.y * 20), 3), nv = saturate(dot(n0, v));
    float legs = 0; [unroll] for (int j = 0; j < 9; j++) {
        const float3 h = hash3(j * 3.7 + i.k.y * 50), m = unit(h * 2 - 1 + 0.45 * sin(tm * (1.1 + h.yzx * 2.3) + h.zxy * 6.28)), U = unit(cross(m, float3(0.31, 0.52, 0.79) - h * 0.7)), W = cross(m, U); const float on_ = dot(d, m); if (on_ < 0.25) continue; float2 p = float2(abs(dot(d, U)), dot(d, W)); float l = max(length(p * float2(1.3, 0.8)) - 0.10, 0);
        [unroll] for (int k = 0; k < 3; k++) { const float an = 0.95 * (k - 1) + 0.45 * sin(tm * (5 + 3 * h[k]) + k * 2.1 + h.x * 9), a2 = an - 0.9 - 0.4 * sin(tm * (4 + 4 * h.y) + k * 1.7); const float2 p1 = float2(cos(an), sin(an)) * 0.33, p2 = p1 + float2(cos(a2), sin(a2)) * 0.40; const float2 q1 = p - p1 * saturate(dot(p, p1) / dot(p1, p1)), e2 = p2 - p1, q2 = p - p1 - e2 * saturate(dot(p - p1, e2) / dot(e2, e2)); l = min(l, min(length(q1) - 0.012, length(q2))); }
        legs = max(legs, ss(0.060 + px, 0.022, l) * ss(0.25, 0.45, on_)); }
    const float4 v0 = N.SampleLevel(wr, d * 0.33 + i.k.y, 0), v1 = N.SampleLevel(wr, d * 0.80 + i.k.y * 2 + (v0.gba - 0.5) * 0.12, 0); const float wide = 0.028 + px * 0.05, vein = max(ss(wide, wide * 0.25, abs(v0.b - 0.5)), 0.75 * ss(wide * 1.3, wide * 0.3, abs(v1.b - 0.5)));
    const float3 n = unit(lerp(g, n0, 0.8) + (float3(a, b, c) - top * 0.8) * 0.9 + (fine_.gba - 0.45) * 0.15); const float thread = ss(0.42, 0.72, top), low = 0.55 + 0.45 * ss(-1.7, 0.2, i.l.z), power = 0.55 + 0.75 * beat + 0.9 * i.k.z + 2.2 * glow;
    const float3 silk = float3(0.42, 0.40, 0.38) * (0.15 + 0.90 * top) * low * light_on(n) + sunc.rgb * 0.22 * pow(saturate(dot(n, H)), 24) * top; const float3 skin = float3(0.085, 0.018, 0.016) * light_on(n0) * low + (float3(1.7, 0.050, 0.018) * (0.20 + 0.80 * nv * nv) + float3(1.2, 0.30, 0.06) * pow(nv, 5) * 0.6) * power * disp.rgb * 0.40;
    float3 col = lerp(skin, silk, thread * 0.55); col *= 1 - 0.95 * legs * (1 - 0.35 * thread); col = lerp(col, float3(0.10, 0.006, 0.006) * light_on(n) + float3(3.0, 0.10, 0.05) * disp.rgb * power * 0.42, vein * (1 - 0.6 * legs) * (0.85 - 0.35 * thread)); col += sunc.rgb * 0.5 * pow(saturate(dot(n0, H)), 90) + float3(1.6, 0.08, 0.04) * disp.rgb * pow(1 - nv, 3) * 0.35 * power; return float4(col, 1);
}

/* ================================================================== Spectre's ghost: his car, of pale light and cold fog */
struct Ghost { float4 p : SV_Position; float3 w : W; float3 n : N; float3 l : L; nointerpolation float k : K; };
#define LAMP_X 2.02
Ghost vs_ghost(uint i : SV_VertexID)
{
    Ghost o; const uint a = M.Load(i * 2), b = M.Load(i * 2 + 1); const int g = (int)who.x * 6; const float4 g0 = ghost[g], g1 = ghost[g + 1], g2 = ghost[g + 2], g3 = ghost[g + 3]; float3 l = float3((int)(a << 16) >> 16, (int)a >> 16, 0) / 2048.0; l.z = ((int)(b << 19) >> 19) / 800.0; float2 e = float2(b >> 16 & 255, b >> 24) / 127.5 - 1; float3 n = float3(e, 1 - abs(e.x) - abs(e.y)); if (n.z < 0) n.xy = (1 - abs(n.yx)) * (n.xy >= 0 ? 1 : -1); n = unit(n); o.k = b >> 13 & 7; o.l = l;
    /* it is not quite firm: what is behind flutters, what is torn streams away */
    const float rear = ss(4, -9, l.y); const float4 f = N.SampleLevel(wr, float3(l.x * 0.05, l.y * 0.045 + eye.w * 0.62, l.z * 0.07 + ghost[g + 4].x), 0), f1 = N.SampleLevel(wr, l * 0.09 + float3(0, eye.w * 0.35, ghost[g + 4].x), 0); const float T = g1.w; l += (float3(f.g, f.b, f.a) - 0.5) * (0.10 + 0.75 * rear) * float3(1, 0.8, 1) + T * T * (n * 3.4 * f1.r + float3(0, -7 * f1.g, 2.4 * (f1.b - 0.25)));
    o.w = g0.xyz + g1.xyz * l.x + g2.xyz * l.y + g3.xyz * l.z; o.n = g1.xyz * n.x + g2.xyz * n.y + g3.xyz * n.z; o.p = on_screen(o.w); return o;
}
float whole(Ghost i, out float rim)      /* 1: it is there; holes eat through it and burn at their edges */
{
    const int g = (int)who.x * 6; const float T = ghost[g + 1].w, there = ghost[g].w; const float4 a = N.SampleLevel(wr, float3(i.l.x * 0.10, i.l.y * 0.085 + eye.w * 0.27, i.l.z * 0.13 + ghost[g + 4].x), 0), b = N.SampleLevel(wr, float3(i.l.x * 0.31, i.l.y * 0.24 + eye.w * 0.75, i.l.z * 0.34), 0); const float f = a.r * 0.68 + b.r * 0.32, rear = ss(1, -9, i.l.y), low = ss(-1.4, -3.5, i.l.z); const float eat = 0.09 + 0.25 * rear + 0.13 * low + 0.80 * T + 0.70 * (1 - there) * saturate(0.35 + (i.l.y + 9) / 18 * there); const float lamp_ = i.k > 1.5 && i.k < 3.5 ? 0.25 * ss(0.95, 0.60, T) /* the lamps last longest, but not longer than he */ : 0; rim = ss(0.15, 0.02, f + lamp_ - eat); return f + lamp_ - eat;
}
float4 raw_ghost(Ghost i)
{
    const int g = (int)who.x * 6; float rim; const float f = whole(i, rim); clip(f); const float4 g0 = ghost[g], g3 = ghost[g + 3]; const float3 e = eye.xyz - i.w, v = unit(e); float3 n = unit(i.n); const bool in_ = dot(n, v) < 0; if (in_) n = -n; const float nv = saturate(dot(n, v)), away = length(e), d = length(behind(i.p.xy)) - away;
    const float shown = g3.w > 0.5 ? lerp(0.50 * exp(min(d, 0) * 0.22), 0.66, ss(-0.3, 0.6, d)) : ss(-0.05, 1.1, d); const float3 lz = float3(dot(n, ghost[g + 1].xyz), dot(n, ghost[g + 2].xyz), dot(n, g3.xyz)); const float4 m = N.SampleLevel(wr, float3(i.l.x * 0.2, i.l.y * 0.10 + eye.w * 0.42, i.l.z * 0.2), 0);
    const float paint = i.k < 0.5 ? 1.0 : 0.0, wheel = i.k > 4.5 ? 1.0 : 0.0, stripe = paint * step(0.35, lz.z) * step(abs(i.l.x), 0.72) * step(0.05, abs(abs(i.l.x) - 0.60)); const float form = 0.07 + 0.93 * pow(saturate(lz.z * 0.62 + 0.38), 2.3) + 0.25 * saturate(lz.y) + 0.10 * saturate(-lz.y), edge = pow(1 - nv, 2.6), up_to = ss(-3.4, -0.6, i.l.z);
    const float3 E = cold(light_on(n), 1, float3(0.22, 0.62, 1.80)), shine = cold(sunc.rgb, 1, float3(0.30, 0.70, 1.80)), ice = float3(0.30, 0.66, 1.12) * disp.rgb, H = unit(v + sun.xyz); const float3 alb = lerp(lerp(float3(0.10, 0.14, 0.19), float3(0.03, 0.04, 0.06), wheel), lerp(float3(0.30, 0.40, 0.52), float3(0.02, 0.05, 0.22), stripe), paint);
    float3 col = alb * E * 0.50 + ice * lerp(lerp(0.10, 0.035, wheel), 0.26 * lerp(1, 0.40, stripe), paint) * form * (0.45 + 0.55 * up_to) * (0.7 + 0.6 * m.r) + shine * pow(saturate(dot(n, H)), 60) * 0.5 * paint; float al = paint > 0 ? 0.90 : 0.92;
    const float2 a = abs(i.l.xz); const float front_ = ss(0.36, 0.46, lz.y) * step(-0.32, i.l.z) * step(a.x, 2.42) * step(0.15, i.l.y) * step(i.l.y, 2.7), rear_ = ss(0.27, 0.35, -lz.y) * step(-0.30, i.l.z) * step(i.l.y, -2.95) * step(-5.7, i.l.y) * step(0.36, a.x) * step(a.x, 2.25 - 0.16 * max(-i.l.y - 3, 0));
    if ((i.k > 0.5 && i.k < 1.5) || paint * max(front_, rear_) > 0.5) { const float deep = ss(0.45, 0.85, m.r); col = ice * (0.004 + 0.07 * deep) + shine * pow(saturate(dot(n, H)), 200) * 1.2; al = 0.96; }      /* the windows: black, something moves behind them */
    col += ice * edge * (in_ ? 0.15 : lerp(0.55, 0.95, paint)); if (in_) { col *= 0.30; al = 0.88; }
    if (i.k > 1.5 && i.k < 2.5) { const float q = length(float2(a.x - (a.x > 2.25 ? 2.58 : 1.92), i.l.z + 1.54)) / 0.28; col = float3(3.0, 4.6, 6.4) * disp.rgb * (0.8 + 0.4 * m.r) * (0.25 + 1.3 * exp(-q * q * 2.0)); al = 1; }
    if (i.k > 2.5 && i.k < 3.5) { const float q = length(float2(a.x - (a.x > 1.9 ? 2.36 : 1.41), i.l.z + 1.245)) / 0.36, on = i.l.y > -8 ? 0.6 : 0.10 + 1.5 * exp(-q * q * 5.0) + 0.75 * exp(-sq((q - 0.72) / 0.10)); col = float3(3.4, 0.055, 0.030) * disp.rgb * (0.7 + 0.5 * m.r) * on; al = 1; }
    col += ice * 1.5 * rim * rim * (0.25 + m.r); al *= lerp(1, 0.70, ss(0.40, 0.75, m.g)) * ss(0, 0.085, f) * lerp(1, 0.45, ss(-2.5, -3.5, i.l.z)); al = saturate(al + 0.2 * edge) * shown * ss(0, 0.35, g0.w) * ss(1.5, 5, away); return float4(col * al, al);
}
Out raw_fog(Flat a)      /* the fog that he is made of and that he leaves behind him, the light of his lamps in it */
{
    Out o; const float2 px = a.p.xy * pic.z; const int g = (int)who.x * 6; const float4 g0 = ghost[g], g1 = ghost[g + 1], g2 = ghost[g + 2], g3 = ghost[g + 3]; const float3 f = far_at(px); const int2 q0 = (int2)min(px, pic.xy - 1); const float end = length(f) * share(D0.Load(int3(q0, 0))); o.c = 0; o.z = float2(end, 0); const float3 d = f / length(f), r = eye.xyz - g0.xyz, e = float3(dot(r, g1.xyz), dot(r, g2.xyz), dot(r, g3.xyz)); float3 v = float3(dot(d, g1.xyz), dot(d, g2.xyz), dot(d, g3.xyz)); v = abs(v) < 1e-4 ? 1e-4 : v;
    const float3 ta = (float3(-5.4, -30, -3.9) - e) / v, tb = (float3(5.4, 26, 4.2) - e) / v, tl = min(ta, tb), th = max(ta, tb); const float zz = GZ.Load(int3(q0, 0)); float t0 = max(max(max(tl.x, tl.y), tl.z), 0.8), t1 = min(min(th.x, th.y), min(th.z, end)); if (zz > 0 && zz < 0.99999) t1 = min(t1, length(f) * share(zz) + 0.8); if (t1 <= t0) return o;
    const int n = 22; const float dt = (t1 - t0) / n; float t = t0 + dt * jitter(a.p.xy), T = 1; float3 L = 0; const float3 ice = float3(0.13, 0.30, 0.50) * disp.rgb, day = (sunc.rgb * 0.22 + lerp(dn.rgb, up.rgb, 0.7) * 0.55) * float3(0.32, 0.41, 0.56); const float torn = g1.w;
    [loop] for (int j = 0; j < n; j++, t += dt) {
        const float3 q = e + v * t; const float k = max(-7.6 - q.y, 0), ahead = q.y - 8.4; float m = 0; if (ahead < 1.5) { const float4 w = N.SampleLevel(wr, float3(q.x * 0.075, q.y * 0.045 + eye.w * 0.55, q.z * 0.09 + ghost[g + 4].x), 0), w1 = N.SampleLevel(wr, float3(q.x * 0.21, q.y * 0.11 + eye.w * 1.1, q.z * 0.23), 0); float3 p = q + (w.gba - 0.5) * (0.9 + 0.55 * k + 5 * torn); p.xz *= 1 - 0.012 * k; if (p.y < -7.6) p.y = -7.6 + 0.9 * sin(k * 0.35) * 0.5; const float3 u = (p - float3(-5, -10.5, -3.9)) / float3(10, 20.5, 6.5); if (all(u > 0) && all(u < 1)) m = V.SampleLevel(cl, u, 0) * exp(-k * 0.105) * saturate((w.r * 0.62 + w1.r * 0.38 - 0.34 + 0.05 * torn) * 4.2) * lerp(0.22, 1.05, ss(-6.5, -10.5, q.y)) * (g3.w > 0.5 ? 0.45 * exp(-k * 0.16) : 1) * (1 + 0.7 * torn) * (1 - 0.75 * ss(0.55, 1.0, torn)); }
        const float soft = saturate((end - t) / 1.2 + 0.1) * ss(1, 6, t); const float al = 1 - exp(-m * soft * dt * 0.62); L += T * al * (ice * (0.35 + 0.90 * exp(-k * 0.22)) + day * 0.36); T *= 1 - al;
        [branch] if (ahead > 0) { const float x = abs(q.x) - LAMP_X, z = q.z + 1.05 + ahead * 0.055, R = 0.32 + 0.20 * ahead; const float w = N.SampleLevel(wr, float3(q.x * 0.10, q.y * 0.07 - eye.w * 0.2, q.z * 0.12), 0).r; L += T * soft * dt * float3(0.55, 0.85, 1.25) * disp.rgb * exp(-(x * x + z * z) / (R * R)) / (0.20 + 0.10 * ahead + 0.012 * ahead * ahead) * exp(-ahead * 0.10) * (0.25 + 1.1 * w) * 0.21 * ss(17.5, 12, ahead) * saturate(1.1 - 1.6 * torn); } if (T < 0.03) break;
    }
    const float w = ss(0, 0.5, g0.w); o.c = float4(L, 1 - T) * w; o.z.y = end; return o;
}

/* ================================================================== a column over the arena: cold light with ice that streams up in it, steam, or fire (kind 2; 3: in its own colour). The small picture */
Out raw_column(Flat a)
{
    Out o; const float2 px = a.p.xy * pic.z; const int c = (int)who.x * 3; const float4 c0 = column_[c], c1 = column_[c + 1], c2 = column_[c + 2]; const float3 f = far_at(px); const float end = length(f) * share(D0.Load(int3(min(px, pic.xy - 1), 0))); o.c = 0; o.z = float2(end, 0); const float3 v = f / length(f), e = eye.xyz - c0.xyz; const bool steam = c2.z > 0.5 && c2.z < 1.5, blaze = c2.z > 1.5; const float3 to = pow(max(c1.rgb / max(max(c1.r, c1.g), max(c1.b, 1e-3)), 0.004), 1.9); const float R = c0.w, H = c2.w, most = R * (steam ? 2.5 : 2.1);
    const float2 seg = in_pipe(e, v, most); float t0 = max(seg.x, 1.0), t1 = seg.y; if (abs(v.z) > 1e-5) { const float a0 = (-1.0 - e.z) / v.z, a1 = (H * 1.03 - e.z) / v.z; t0 = max(t0, min(a0, a1)); t1 = min(t1, max(a0, a1)); } const float thin = blaze ? (0.20 + 0.80 * ss(12, 44, length(e.xy))) * (1 - 0.80 * ss(0, 0.5 * R, t1 - end) * ss(1.5, 4.0, e.z + v.z * end)) : 1;      /* what stands in a fire (the head that struck, its victim) is seen through it; and whoever has it before his own eyes goes on seeing the road */ t1 = min(t1, end); if (t1 <= t0) return o;
    const float tm = eye.w, S = c2.y * 7.3; const int n = 10; const float dt = (t1 - t0) / n; float t = t0 + dt * jitter(a.p.xy), T = 1; float3 L = 0; const float3 day = sunc.rgb * (0.30 + 0.35 * pow(saturate(dot(v, sun.xyz)), 4)) + lerp(dn.rgb, up.rgb, 0.75) * 0.85;
    const float3 noon = light_on(float3(0, 0, 1)), heart = 1.25 * lerp(1, float3(0.36, 0.80, 1.90), step(c1.r * 2, c1.b) * ss(1.0, 1.35, noon.r / max(noon.b, 1e-4)));      /* a cold one stays cold in its heart under a warm sun, as in cold() */
    [loop] for (int j = 0; j < n; j++, t += dt) {
        const float3 q = e + v * t; const float r = length(q.xy), h = saturate(q.z / H), soft = saturate((end - t) / 1.5 + 0.1) * ss(1.5, 9, t);
        if (steam) { const float wide = R * (0.55 + 1.35 * h), x = r / wide; if (x > 1.35) continue; const float4 m = N.SampleLevel(wr, float3(q.xy * 0.10, q.z * 0.055 - tm * 0.42) + S, 0), m1 = N.SampleLevel(wr, float3(q.xy * 0.24 + (m.gb - 0.5) * 0.4, q.z * 0.13 - tm * 0.8), 0); const float w = m.r * 0.62 + m1.r * 0.38, d = saturate((w - 0.40 - 0.42 * x * x - 0.22 * h * h + 0.16) * 3.2) * ss(1.0, 0.55, h) * ss(-0.6, 0.8, q.z); const float al = 1 - exp(-d * soft * dt * 0.42 * min(c1.w * 1.5, 1.3)); L += T * al * day * c1.rgb * (0.55 + 0.45 * saturate(h * 1.6 + 0.3 * m1.r)) * 0.62; T *= 1 - al; if (T < 0.03) break; continue; }
        if (blaze) {      /* flames that tear upwards, wide at the foot, red at the edge; round them black smoke, so that one sees them before a bright sky, too. It does not fade: it is torn to pieces */
            const float wide = R * (0.66 + 0.50 * exp(-max(q.z, 0) / R) + 0.26 * h), x = r / wide, k = 0.5 / R, less = saturate(1 - c1.w); if (x > 1.8) continue; const float4 m = N.SampleLevel(wr, float3(q.xy * k, q.z * k * 0.45 - tm * 1.15) + S, 0), m1 = N.SampleLevel(wr, float3(q.xy * k * 2.7 + (m.gb - 0.5) * 0.45, q.z * k * 1.25 - tm * 2.3) + S, 0); const float w = m.r * 0.58 + m1.r * 0.42, foot = ss(-1, 0.4, q.z);
            const float d = saturate((w - 0.15 - 0.36 * x * x - 0.24 * h * h - 0.55 * less) * 3.4) * ss(1.0, 0.86, h) * foot, far_ = x + (m.g - 0.45) * 0.9, s = saturate((w - 0.50 + 0.16 * h - 0.20 * less + 0.14 * exp(-sq((far_ - 1.0) / 0.3))) * 5.5) * exp(-sq((far_ - 1.05) / 0.40)) * ss(1.0, 0.7, h) * foot * ss(0, 0.12, h + 0.02); const float td = d * 2.1, ts = s * 2.6, al = 1 - exp(-(td + ts) * soft * thin * dt / R), heat_ = saturate(0.17 + 0.74 * d * (1 - 0.40 * x) - 0.26 * h);
            L += T * al * (td * (c2.z > 2.5 ? dyed(heat_, to) : flame(heat_)) * 0.52 + ts * (day * 0.014 + (c2.z > 2.5 ? dyed(0.40, to) * 0.045 : flame(0.40) * 0.018) * ss(1.5, 0.7, x))) / max(td + ts, 1e-4); T *= 1 - al; if (T < 0.03) break; continue; }
        const float an = atan2(q.y, q.x) + q.z * 0.05 - tm * 0.9; const float2 w2 = float2(cos(an), sin(an)); const float4 m = N.SampleLevel(wr, float3(w2 * 0.55 + r / R * 0.15, q.z * 0.016 - tm * 0.85) + S, 0), m1 = N.SampleLevel(wr, float3(w2 * 1.7, q.z * 0.034 - tm * 1.9) + S, 0); const float x = r / (R * (1 + 0.22 * (m.a - 0.5))), core = exp(-x * x * 9), hull_ = exp(-x * x * 1.7), streaks = 0.30 + 1.5 * saturate((m.r * 0.6 + m1.r * 0.4 - 0.36) * 3), up_ = ss(1.0, 0.30, h) * (0.55 + 0.9 * exp(-q.z / 9)) * ss(-1, 0.5, q.z);
        const float d = (hull_ * streaks * 0.85 + core * 1.9) * up_ * c1.w * soft; L += T * d * dt / R * lerp(c1.rgb, dot(c1.rgb, LUM) * heart, saturate(core * 0.8)) * disp.rgb * 0.62; T *= exp(-d * dt / R * 0.75);
    }
    o.c = float4(L, 1 - T); o.z.y = end; return o;
}
Spark vs_rise(uint i : SV_VertexID, uint k : SV_InstanceID)      /* splinters of ice that stream up in it and turn round it */
{
    Spark o; o.p = float4(0, 0, -2, 1); o.u = 0; o.c = 0; o.w = 0; o.l = 0; const int c = (int)who.x * 3; const float4 c0 = column_[c], c1 = column_[c + 1], c2 = column_[c + 2]; const float3 h = hash3(k * 3.17 + c2.y * 91), h1 = hash3(k * 5.71 + c2.y * 37); const float H = c2.w, sp = 26 + 60 * h.x, x = frac(h.y + c2.x * sp / max(H, 20)), z = x * H * (0.6 + 0.4 * h1.x), r = c0.w * (0.35 + 1.15 * h.z * (0.6 + 0.6 * x)), wn = (1.2 + 2.6 * h1.y) * (h1.z > 0.5 ? 1 : -1), an = h1.z * 40 + c2.x * wn;
    const float3 q = float3(cos(an) * r, sin(an) * r, z), V = float3(-sin(an) * r * wn, cos(an) * r * wn, sp); const float3 X = c0.xyz + q, e = X - eye.xyz; const float away = length(e), px = pixel_at(away), W = max(0.035, px * 0.85 * max(a_line(), 0.5)); if (away < 6) return o;
    const float al = 0.030 * length(V), pad = W * 2.7; const float3 dir = unit(V), side = unit(cross(dir, e)); const float2 cr = QUAD[i % 6]; const float l = lerp(-pad, al + pad, cr.x); o.p = on_screen(X + dir * (l - al) + side * cr.y * pad); o.u = float2(l, cr.y * pad) / W; o.l = al / W; o.w = away; const float tw = 0.35 + 0.65 * pow(0.5 + 0.5 * sin(eye.w * (9 + 14 * h.x) + k), 2); o.c = lerp(c1.rgb, dot(c1.rgb, LUM) * 1.2, c2.z > 1.5 ? 0.15 : 0.5) * disp.rgb * 2.6 * c1.w * tw * ss(1, 0.6, x) * ss(0, 0.04, x) * ss(6, 14, away) * (c2.z > 1.5 ? 0.8 * step(0.5, frac(k * 0.5) + 0.25) : 1); return o;
}
/* ================================================================== on a car's own skin: frost that grows, or threads of silk. In his own feet, so it moves with him; what the scene shows inside his box is he */
struct Coat { float4 p : SV_Position; };
Coat vs_coat(uint i : SV_VertexID)
{
    Coat o; const int c = (int)who.x * 5; const float3 at = coat[c].xyz, X = coat[c + 1].xyz, Y = coat[c + 2].xyz, Z = coat[c + 3].xyz, hf = coat[c + 4].xyz + 0.7, q = BOX[i] * 2 - 1, d = eye.xyz - at, s = float3(dot(d, X), dot(d, Y), dot(d, Z)) / hf * 0.5 + 0.5; o.p = far_side(i / 6, s) ? on_screen(at + X * q.x * hf.x + Y * q.y * hf.y + Z * q.z * hf.z) : float4(0, 0, -2, 1); return o;
}
Lay raw_coat(Coat i)
{
    Lay o; o.c = 0; o.k = 1; float3 Q, n, v; if (!surface(i.p.xy, Q, n, v)) return o; const int c = (int)who.x * 5; const float4 c0 = coat[c], c1 = coat[c + 1], c2 = coat[c + 2], c3 = coat[c + 3]; const float3 hf = coat[c + 4].xyz, d = Q - c0.xyz, q = float3(dot(d, c1.xyz), dot(d, c2.xyz), dot(d, c3.xyz)), m = float3(dot(n, c1.xyz), dot(n, c2.xyz), dot(n, c3.xyz)); if (any(abs(q) > hf + 0.7)) return o;
    const float in_ = ss(0.7, 0.3, max(abs(q.x) - hf.x, abs(q.y) - hf.y)) * lerp(1, ss(-0.62 * hf.z, -0.35 * hf.z, q.z), ss(0.6, 0.85, m.z)); if (in_ <= 0) return o;      /* what looks up down there is the road, not he */ const float away = length(Q - eye.xyz), px = pixel_at(away), much = c0.w, S = c2.w * 5.7, far_ = ss(35, 100, away); const float3 E = lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5);
    if (c3.w < 0.5) {
        const float4 a = N.SampleLevel(wr, q * 0.10 + S, 0), b = N.SampleLevel(wr, q * 0.36 + S, 0), g = N.SampleLevel(wr, q * 1.6 + S, log2(max(px * 1.6 * 64, 1))); const float lead = 0.30 * saturate(m.z) + 0.16 * saturate(q.z / hf.z * 0.5 + 0.5) + 0.55 * (a.r - 0.4) + 0.30 * (b.g - 0.4), grown = ss(0, 0.20, much * 1.55 - 0.62 + lead * 0.9), front_ = grown * (1 - ss(0.0, 0.5, much * 1.55 - 0.85 + lead * 0.9));      /* it grows from the roof down, in patches */
        const float needle = max(ss(0.075, 0.0, abs(b.b - 0.5)), 0.8 * ss(0.10, 0.0, abs(g.b - 0.5)) * ss(0.30, 0.05, px)), white = saturate(grown * (0.50 + 0.40 * g.r + 0.35 * needle)) * in_ * lerp(1, 0.45, ss(0.52, 0.40, a.r * 0.6 + b.r * 0.4)); const float nv = saturate(-dot(n, v)), glint = pow(saturate(N.SampleLevel(wr, q * 3.1 + S + (g.gba - 0.5) * 0.9 + (b.bga - 0.5) * 1.7, log2(max(px * 4 * 64, 1))).a * 1.45 - 0.42), 8) * 5 * white;
        o.k.rgb = lerp(1, float3(0.80, 0.98, 1.20), white); o.c.rgb = cold(light_on(n), float3(0.42, 0.54, 0.68), float3(0.20, 0.50, 1.25)) * white * (0.35 + 0.75 * g.r * b.r * 2 + 0.5 * needle) * 0.62 +      /* his own light and dark stay under it */ cold(sunc.rgb * 0.7 + up.rgb, 1, float3(0.55, 0.95, 1.80)) * glint + float3(0.16, 0.46, 1.00) * disp.rgb * in_ * (grown * (0.06 + 0.10 * far_) + front_ * 0.75 + grown * pow(1 - nv, 3) * 0.8 + needle * grown * 0.30) * (0.75 + 0.5 * exp(-1.6 * c1.w)); return o;
    }
    float line_ = 0, glow = 0; [unroll] for (int j = 0; j < 7; j++) {      /* seven bundles of threads, each wound round him its own way */
        const float3 h = hash3(j * 2.7 + S), w = unit(float3(h.x - 0.5, (h.y - 0.5) * 0.9, 0.35 * (h.z - 0.5)) + (j & 1 ? float3(0.55, 0.45, 0.1) : float3(-0.5, 0.5, 0.12))); const float step_ = 1.5 + 1.6 * h.z, x = dot(q, w) / step_ + h.x * 9 + 0.25 * sin(dot(q, h.yzx - 0.5) * 1.7), id = floor(x), r = hash(id * 1.7 + j * 11.3 + S); const float there = ss(0, 0.12, much * 1.12 - r), f = abs(frac(x) - 0.5) * step_ / max(length(w - m * dot(w, m)), 0.12) /* on the skin, not along w */, wide = max(0.030 + 0.05 * r, 1.3 * a_line() * px); const float y = there * ss(wide, wide * 0.35, f) * (j > 4 ? 0.7 : 1); line_ = max(line_, y);
        glow += y * exp(-sq((frac(dot(q, unit(cross(w, m))) / 9 - eye.w * 1.3 + r) - 0.5) * 8)); }
    line_ *= 0.72 + 0.45 * N.SampleLevel(wr, q * float3(3.1, 2.3, 2.7), 0).r; const float haze = much * 0.20 * ss(0.3, 0.7, N.SampleLevel(wr, q * 0.5 + S, 0).r), white = saturate(line_ * 0.92 + haze) * in_; o.k.rgb = 1 - white; o.c.rgb = float3(0.60, 0.61, 0.63) * light_on(n) * white + disp.rgb * float3(0.80, 0.93, 1.16) * in_ * (line_ * (0.06 + 0.22 * far_) + min(glow, 1.5) * (0.45 + 0.6 * far_)); const float hot = coat[c + 4].w; if (hot > 0) { const float vein = ss(0.13, 0.0, abs(N.SampleLevel(wr, q * 0.21 + S, 0).b - 0.5)); o.c.rgb += disp.rgb * float3(1.9, 0.045, 0.018) * hot * in_ * ss(0.0, 0.5, much) * (1 - 0.72 * line_) * (0.30 + 0.85 * vein + 0.25 * far_); } return o;
}
/* ---- the red mark of a spider and the light in the egg, as the eye has them from afar: a glow that never gets smaller than some lines of the picture */
struct Glow { float4 p : SV_Position; float2 u : U; nointerpolation float4 c : C; };
Glow vs_mark(uint i : SV_VertexID, uint inst : SV_InstanceID)
{
    Glow o; o.p = float4(0, 0, -2, 1); o.u = 0; o.c = 0; float3 X; float r, k; const float3 red = float3(1.9, 0.030, 0.012); [branch] if (who.x > LAST - 0.5) { const int s = ((int)who.x & (LAST - 1)) * 4; const float sz = swarm[s + 2].x, big = max(floor(sz) / 64, 0.2); const float4 bang = swarm[s + 3]; if (bang.w > 0) { X = bang.xyz; r = 7 + 30 * bang.w; k = 2.6 * exp(-7 * bang.w); } else if (bang.w < 0) { X = bang.xyz; const float g = swarm[s + 2].w; r = -bang.w * (0.85 + 0.35 * g); k = 1.5 * g * g * ss(28, 65, length(X - eye.xyz)); /* for the others: round his own driver there is no haze */ } else { X = swarm[s + 1].xyz; r = 4.2 * big; k = 0.22 + 0.30 * pow(0.5 + 0.5 * sin(eye.w * 7.5 + frac(sz) * 20), 3) + 0.8 * swarm[s + 2].w; } }
    else { float3 at, Xx_, Y, Z; float size; seat(inst, at, Xx_, Y, Z, size); const float hot = floor(spider[((int)swarm[(int)who.x * 4 + 2].z + (int)inst) * 3 + 2].w / 512) / 15; if (size < 0.02) return o; size *= clamp(13 * a_line() * pixel_at(length(at - eye.xyz)) / max(size, 0.4), 1, 1.95); X = at + (Z * 0.95 - Y * 0.6) * size; r = 0.50 * size * (1 + hot); k = 0.12 + 0.95 * hot; }
    const bool egg = who.x > LAST - 0.5; const float3 e = X - eye.xyz; const float away = length(e), px = pixel_at(away), R = max(r, 6.0 * a_line() * px); if (away < 5) return o; const float3 S = unit(cross(e, float3(0, 0, 1))), U = unit(cross(S, e)); const float2 q = QUAD[i % 6]; const float2 u = float2(q.x * 2 - 1, q.y); o.p = on_screen(X - e / away * 0.5 + (S * u.x + U * u.y) * R); o.u = u; o.c = float4(red * disp.rgb * k * ss(5, 30, away) * (0.45 + 0.55 * ss(30, 80, away)), egg ? away + (swarm[((int)who.x & (LAST - 1)) * 4 + 3].w < 0 ? 1.5 : -1.0) : away - r - 1.2); return o;      /* the egg's light is round it, not before it */
}
float4 raw_mark(Glow i) { const float d = dot(i.u, i.u); if (d >= 1) return 0; return float4(i.c.rgb * (exp(-d * 9) * 1.0 + 0.22 * sq(1 - d)) * saturate((length(behind(i.p.xy)) - i.c.w) * 0.8), 0); }

/* ================================================================== the small picture: begun, smoothed, laid over the scene (as in rsx_riders.hlsl) */
Out raw_empty(Flat a) { Out o; o.c = 0; o.z = float2(length(behind(min(a.p.xy * pic.z, pic.xy - 1))), 0); return o; }
float4 raw_soft(Flat a)
{
    const int2 p = (int2)a.p.xy; const float end = min(D.Load(int3(p, 0)).x, 400); float4 s = 0; float W = 0;
    [unroll] for (int y = -2; y <= 2; y++) [unroll] for (int x = -2; x <= 2; x++) { const int2 q = clamp(p + int2(x, y), (int2)part.xy, (int2)part.zw - 1); const float w = (abs(x) == 2 ? 1 : 2) * (abs(y) == 2 ? 1 : 2) / (0.03 * end + 1e-3 + abs(min(D.Load(int3(q, 0)).x, 400) - end)); s += C.Load(int3(q, 0)) * w; W += w; } return s / max(W, 1e-6);
}
float4 small_at(float2 p, float end)
{
    const float2 q = p / pic.z, c = floor(q), f = q - c - 0.5; const float2 h[3] = { 0.5 * (0.5 - f) * (0.5 - f), 0.75 - f * f, 0.5 * (0.5 + f) * (0.5 + f) }; float4 s = 0; float W = 0; end = min(end, 400);
    [unroll] for (int y = 0; y < 3; y++) [unroll] for (int x = 0; x < 3; x++) { const int2 g = clamp((int2)c + int2(x - 1, y - 1), (int2)part.xy, (int2)part.zw - 1); const float w = h[x].x * h[y].y / (0.02 * end + 1e-3 + abs(min(D.Load(int3(g, 0)).x, 400) - end)); s += C.Load(int3(g, 0)) * w; W += w; } return s / max(W, 1e-6);
}
float4 raw_over(Flat a) { return small_at(a.p.xy, length(behind(a.p.xy))); }

/* ================================================================== what leaves for the scene: nothing that is not a number, nothing without end (rsx_skull.hlsl says why) */
float4 fit(float4 c) { const uint4 b = asuint(c) & 0x7FFFFFFFu; return clamp(float4(b.x < 0x7F800000u ? c.x : 0, b.y < 0x7F800000u ? c.y : 0, b.z < 0x7F800000u ? c.z : 0, b.w < 0x7F800000u ? c.w : 0), 0, 8000); }
float2 fit(float2 z) { const uint2 b = asuint(z) & 0x7FFFFFFFu; return clamp(float2(b.x < 0x7F800000u ? z.x : 0, b.y < 0x7F800000u ? z.y : 0), -65000, 65000); }
float4 fit1(float4 c) { c = fit(c); c.a = saturate(c.a); return c; }
Out fit(Out o) { o.c = fit1(o.c); o.z = fit(o.z); return o; }
Lay fit(Lay o) { o.c = fit(o.c); o.k = min(fit(o.k), 100); return o; }
float4 ps_ground(Flat a) : SV_Target { const float4 c = raw_ground(a); const uint4 b = asuint(c) & 0x7FFFFFFFu; return clamp(float4(b.x < 0x7F800000u ? c.x : 0, b.y < 0x7F800000u ? c.y : 0, b.z < 0x7F800000u ? c.z : 0, b.w < 0x7F800000u ? c.w : 0), -8000, 8000); }
Lay ps_light(Flat a) { return fit(raw_light(a)); }
Lay ps_floor(Flat a) { return fit(raw_floor(a)); }
float4 ps_heave(Flat a) : SV_Target { return fit1(raw_heave(a)); }
float4 ps_bit(Bit i) : SV_Target { return fit(raw_bit(i)); }
Out ps_empty(Flat a) { return fit(raw_empty(a)); }
Out ps_dust(Flat a) { return fit(raw_dust(a)); }
float4 ps_soft(Flat a) : SV_Target { return fit1(raw_soft(a)); }
float4 ps_over(Flat a) : SV_Target { return fit1(raw_over(a)); }
float4 ps_spark(Spark i) : SV_Target { return fit(raw_spark(i)); }
Lay ps_cut(Piece i) { return fit(raw_cut(i)); }
Lay ps_frost(Piece i) { return fit(raw_frost(i)); }
Lay ps_shade(Spot i) { return fit(raw_shade(i)); }
float4 ps_seat(Flat a) : SV_Target { const float4 c = raw_seat(a); const uint4 b = asuint(c) & 0x7FFFFFFFu; return clamp(float4(b.x < 0x7F800000u ? c.x : 0, b.y < 0x7F800000u ? c.y : 0, b.z < 0x7F800000u ? c.z : 0, b.w < 0x7F800000u ? c.w : 0), -100, 100); }
float4 ps_rope(Rope i) : SV_Target { float4 c = fit1(raw_rope(i)); if (c.a < 0.01) discard; c.rgb *= c.a; return c; }
float4 ps_spider(Bug i) : SV_Target { return fit(raw_spider(i)); }
float4 ps_egg(Egg i) : SV_Target { return fit(raw_egg(i)); }
void ps_ghost_z(Ghost i) { float r; clip(whole(i, r)); }
float4 ps_ghost(Ghost i) : SV_Target { const float4 c = raw_ghost(i); return fit1(c); }
Out ps_fog(Flat a) { return fit(raw_fog(a)); }
Out ps_column(Flat a) { return fit(raw_column(a)); }
Lay ps_coat(Coat i) { return fit(raw_coat(i)); }
float4 ps_mark(Glow i) : SV_Target { return fit(raw_mark(i)); }
/* For upscalers: where something is drawn that no motion is known of, 0..1. */
float4 ps_cover(Flat a) : SV_Target { return saturate(fit1(raw_over(a)).a * 1.3); }
float4 ps_cover_heave(Flat a) : SV_Target { take((int)who.x); const float3 q = own(eye.xyz + behind(a.p.xy) - At); const float s = (Rad - length(q.xy)) / Wid; return 0.8 * ss(-0.35, 0.0, s) * ss(1.9, 1.2, s) * ss(High * 2 + 1.5, High * 1.5 + 0.8, abs(q.z - ground(q.xy).x)); }
float seen_there(float4 p, float3 w) { return length(behind(p.xy)) + 0.4 > length(w - eye.xyz) ? 1 : 0; }
float4 ps_cover_rope(Rope i) : SV_Target { return 0.9 * seen_there(i.p, i.w) * i.u.z; }
float4 ps_cover_spider(Bug i) : SV_Target { return 0.9 * seen_there(i.p, i.w); }
float4 ps_cover_ghost(Ghost i) : SV_Target { return 0.85 * seen_there(i.p, i.w); }
