// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The Mark of the Beast, Minion's second special (rsx_mark.h): the star that burns itself into the ground, the pillar of hellfire with the ram's skull in it, stones, dust and embers, its light, the crack that cools. World in feet, z up; light as the scene of the title has it, before exposure and tone curve. rsx_mark_hlsl.h is made from this file by tools/hlsl_text.py. */
cbuffer S : register(b0) {
    float4 eye;       /* w: a clock, seconds */
    float4 r0, rx, ry;/* the far point behind pixel p of the scene, seen from the eye: r0 + rx * p.x + ry * p.y; 1 / (z * r0.w + rx.w) = the share of the far distance that depth z stands for; ry.w: how far along the ground the car stands that this view follows */
    float4 pic, part; /* the scene: w h; z: how many of its pixels, across and down, one of the small picture stands for; w: the number of the picture; the part of that picture that is drawn: x0 y0 x1 y1 */
    float4 view;      /* the player's part of the scene: x0 y0 x1 y1 */
    float4 vp0, vp1, vp2, vp3;      /* world to clip, row vectors */
    float4 sun;       /* towards it; w: its share of the light on level ground */
    float4 sunc, up, dn;            /* sunlight, light from above, from below; dn.w: how far away the last of what is in the small picture is */
    float4 at, X, Y, Z, more, from, disp, col, sk, skx, sky, skz;      /* rsx_mark_params.h */
};
Texture3D<float4> N : register(t0);      /* r billows, g cells, b fine and a broad waves (storm_noise) */
Texture2D<float> D0 : register(t1);      /* the title's depth */
Texture2D<float4> C : register(t2);      /* the small picture: light and cover */
Texture2D<float2> D : register(t3);      /* how far away the surface behind it is, and how far what is drawn there */
Texture3D<float> K : register(t4);       /* the skull: 0.5 its surface, 1 a quarter outside it */
SamplerState wr : register(s0);
SamplerState cl : register(s1);
static const float TAU = 6.2831853;
static const float3 LUM = float3(0.3, 0.6, 0.1);
float ss(float a, float b, float x) { x = saturate((x - a) / (b - a)); return x * x * (3 - 2 * x); }
float share(float z) { return 1.0 / (z * r0.w + rx.w); }
float3 far_at(float2 p) { return r0.xyz + rx.xyz * p.x + ry.xyz * p.y; }
float hash(float n) { return frac(sin(n * 12.9898 + 4.1414) * 43758.5453); }
float3 hash3(float n) { return float3(hash(n), hash(n + 57.31), hash(n + 113.7)); }
float3 unit(float3 v) { return v / max(length(v), 1e-6); }
float4 on_screen(float3 p) { float4 c = p.x * vp0 + p.y * vp1 + p.z * vp2 + vp3; c.z = 0.5 * (c.z + c.w); return c; }      /* the title's depth: 0 near .. 1 far */
float pixel_at(float away) { return away * length(ry.xyz) / max(length(r0.xyz + rx.xyz * pic.x * 0.5 + ry.xyz * pic.y * 0.5), 1e-3); }      /* feet a pixel is wide so far away */
float3 own(float3 v) { return float3(dot(v, X.xyz), dot(v, Y.xyz), dot(v, Z.xyz)); }
float3 abroad(float3 v) { return X.xyz * v.x + Y.xyz * v.y + Z.xyz * v.z; }
#define R at.w
#define DRAWN X.w
#define SUCK (Y.w * ss(6.2, 3.6, Z.w + 1.9))      /* the heat it has drawn in: it lets go of it as the star cools */
#define BURST Z.w
#define COOL more.x
#define ROOF more.y
#define SEED more.z
#define SHELL more.w
#define FLICK from.w
/* hellfire, from what just glows (0) to its heart (1) */
float3 ramp(float h) { const float3 a = float3(0.30, 0.014, 0.002), b = float3(1.55, 0.200, 0.014), c = float3(3.30, 1.050, 0.110), d = float3(5.60, 3.700, 1.350); h = saturate(h); return (h < 0.35 ? lerp(a * 0.2, a, h / 0.35) * saturate(h * 8) : h < 0.6 ? lerp(a, b, (h - 0.35) / 0.25) : h < 0.82 ? lerp(b, c, (h - 0.6) / 0.22) : lerp(c, d, (h - 0.82) / 0.18)) * disp.rgb; }
static const float2 QUAD[6] = { float2(0, -1), float2(0, 1), float2(1, -1), float2(1, -1), float2(0, 1), float2(1, 1) };
struct Flat { float4 p : SV_Position; };
Flat vs(uint i : SV_VertexID) { Flat o; o.p = float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); return o; }


/* ================================================================== the star on the ground: five lines run from point to point one after the other, then the ring closes. All in units of the ring's radius */
float2 tip(int k) { const float a = 2.5132741 * k; return float2(sin(a), cos(a)) * 0.975; }
float2 where_drawn(float s) { const float w = clamp(s, 0, 4.9999); const int i = (int)w; return lerp(tip(i), tip(i + 1), w - i); }      /* s 0..5: the place of the fuse on its way */
#define FUSE (saturate(DRAWN / 0.72) * 5)
#define CLOSES saturate((DRAWN - 0.66) / 0.34)
/* x: how far q is from the nearest line that is drawn already; y: how long ago (in shares of the drawing) it was drawn there */
float2 star(float2 q)
{
    float best = 9, old = 0; const float s = FUSE; [loop] for (int i = 0; i < 5; i++) { const float g = saturate(s - i); if (g <= 0) break; const float2 a = tip(i), b = tip(i + 1) - a; const float t = clamp(dot(q - a, b) / dot(b, b), 0, g), d = length(q - a - b * t); if (d < best) { best = d; old = DRAWN - (i + t) / 5 * 0.72; } }
    const float c = CLOSES; if (c > 0) { const float r = length(q), a = abs(atan2(q.x, q.y)) / 3.14159265; const float d = a <= c ? abs(r - 1) : length(q - float2(sin(c * 3.14159265) * (q.x < 0 ? -1 : 1), cos(c * 3.14159265))); if (d < best) { best = d; old = DRAWN - 0.66 - 0.34 * a; } } return float2(best, max(old, 0));
}
/* yellow until some 4.5 s after the shot, dark red until 6.5, black from 7.5 on; then all that is left of it goes back into the road until 9 */
#define SINCE (BURST + 1.9)
/* where the fuse burns right now: one point on the lines, two on the ring */
float2 fuse_at(int k) { const float c = CLOSES; if (c <= 0 || (k == 0 && FUSE < 5)) return where_drawn(FUSE); return float2(sin(c * 3.14159265) * (k ? 1 : -1), cos(c * 3.14159265)); }
float heat_of_lines() { return BURST < 0 ? lerp(0.80 + 0.06 * FLICK, 1.0, SUCK) : 1 - 0.18 * ss(2.4, 4.2, SINCE) - 0.44 * ss(4.4, 6.3, SINCE) - 0.38 * ss(6.3, 7.4, SINCE); }
float still_there() { return BURST < 0 ? 1 : ss(8.92, 7.2, SINCE); }
struct Lay { float4 c : SV_Target0; float4 k : SV_Target1; };
bool surface(float2 p, out float3 P, out float3 n, out float3 v)
{
    P = n = v = 0; const int2 q = (int2)p; const float z = D0.Load(int3(q, 0)); if (z > 0.99999) return false; const float3 f = far_at(p), c = f * share(z), l = far_at(p - float2(1, 0)) * share(D0.Load(int3(q - int2(1, 0), 0))), r = far_at(p + float2(1, 0)) * share(D0.Load(int3(q + int2(1, 0), 0))), u = far_at(p - float2(0, 1)) * share(D0.Load(int3(q - int2(0, 1), 0))), w = far_at(p + float2(0, 1)) * share(D0.Load(int3(q + int2(0, 1), 0)));
    const float3 dx = dot(l - c, l - c) < dot(r - c, r - c) ? c - l : r - c, dy = dot(u - c, u - c) < dot(w - c, w - c) ? c - u : w - c; n = unit(cross(dy, dx)); v = unit(f); if (dot(n, v) > 0) n = -n; P = eye.xyz + c; return true;
}
/* does the ground go on here, some two feet to each side in the same plane? A tyre, a bonnet, a step do not: 0..1 */
float road_here(float2 p, float3 P, float3 n, float away)
{
    const float d = clamp(2.2 / max(pixel_at(away), 1e-3), 3, 90); float s = 0; [unroll] for (int i = 0; i < 4; i++) { const float2 q = clamp(p + (i == 0 ? float2(d, 0) : i == 1 ? float2(-d, 0) : i == 2 ? float2(0, d * 0.5) : float2(0, -d * 0.5)), view.xy + 1, view.zw - 2); const float3 e = eye.xyz + far_at(q) * share(D0.Load(int3(q, 0))) - P; s += ss(0.30, 0.12, abs(dot(e, n))) * step(dot(e, e), 400); } return s * 0.25;
}
Lay raw_ground(Flat a)
{
    Lay o; o.c = 0; o.k = 1; float3 P, n, v; const bool there = surface(a.p.xy, P, n, v); const float3 far_ = far_at(a.p.xy); v = unit(far_); const float len = length(far_), away = there ? length(P - eye.xyz) : len;
    /* before it opens: a dark red glow in the clouds over the place, a hundred feet wide, that beats three times; the sky round it takes the colour */
    const float beat = SHELL > 0.3 && BURST < 0 ? ss(0.28, 0.50, SHELL) * ss(1.90, 1.72, SHELL) * (0.30 + 0.70 * pow(0.5 - 0.5 * cos((SHELL - 0.3) * TAU * 2), 1.5)) : 0, flash = BURST >= 0 ? exp(-BURST * 13) : 0;
    const float power = col.z * saturate(col.x / 60) * (1 - ss(1.2, 2.05, BURST)) * (1 - 0.72 * ss(37, 28, length(own(eye.xyz - at.xyz).xy))), glow_of_lines = (BURST < 0 ? 1 : 1 - ss(0, 0.5, COOL)) * heat_of_lines(); 
    if (beat > 0 || power > 0) {
        const float3 S = at.xyz + float3(0, 0, 92) - eye.xyz; const float l = max(length(S), 1), lobe = exp(-(1 - dot(v, S / l)) * 6.5); if (!there) { o.k.rgb = max(1 + lobe * (float3(1.5, 0.0, -0.25) * beat + float3(1.1, 0.42, 0.06) * power), 0.05); o.c.rgb += float3(0.55, 0.022, 0.004) * disp.rgb * lobe * beat * 0.7; }
        if (beat > 0) { const float s = clamp(dot(S, v), 0, away); const float3 c = (v * s - S) * float3(1, 1, 1.9); const float n = N.SampleLevel(wr, (eye.xyz + v * s) * 0.0085 + float3(eye.w * 0.05, 0, SEED), 0).r * 0.6 + N.SampleLevel(wr, (eye.xyz + v * s) * 0.024 - float3(0, eye.w * 0.07, SEED), 0).r * 0.4; const float body = exp(-dot(c, c) / (50.0 * 50.0) * 1.7); o.c.rgb += float3(1.25, 0.060, 0.012) * disp.rgb * beat * body * (0.25 + 1.9 * ss(0.34, 0.72, n)); }
    }
    /* air that shines round the pillar */
    if (power > 0) { const float3 q = own(eye.xyz - at.xyz), w = own(v); const float s = clamp(-dot(q.xy, w.xy) / max(dot(w.xy, w.xy), 1e-4), 0, away); const float3 c = q + w * s; const float r = length(c.xy) / R, h = saturate(1.25 - c.z / max(col.x, 1)) * saturate(1 + c.z / 20); o.c.rgb += ramp(0.52) * 0.050 * power * h / (0.6 + r * r) * (0.85 + 0.3 * FLICK); }
    o.c.rgb += ramp(0.85) * 0.018 * flash; if (!there) return o; const float3 e = P - at.xyz, q = own(e); const float r = length(q.xy);
    /* light: from the lines, from below; from the pillar, all along it */
    const float E = max(dot(up.rgb * 0.8 + sunc.rgb * sun.z * 0.35, LUM), 0.10 * disp.w); float3 l = 0; const float reach = 5 * R;
    if (r < reach && glow_of_lines > 0 && DRAWN > 0) { const float3 c = at.xyz + abroad(float3(q.xy * min(1, R * 0.70 / max(r, 0.1)), -1.5)), d = c - P; const float dd = dot(d, d), w = 1 - r / reach; const float side = saturate(dot(n, d) * rsqrt(max(dd, 0.1)) * 0.8 + 0.25); l += float3(1, 0.20, 0.028) * disp.rgb * (110 + 170 * SUCK) * saturate(DRAWN * 1.3) * glow_of_lines * side * w * w / (dd + 60) * (0.8 + 0.4 * FLICK); }
    if (beat > 0) { const float3 d = at.xyz + float3(0, 0, 70) - P; const float dd = dot(d, d), w = saturate(1 - r / 330); l += float3(1, 0.070, 0.018) * disp.rgb * 3400 * beat * saturate(dot(n, d) * rsqrt(max(dd, 0.1)) * 0.8 + 0.2) * w * w / (dd + 500); } if (flash > 0.002) l += float3(1, 0.72, 0.40) * disp.rgb * 1.5 * flash * (0.35 + 0.65 * saturate(n.z)) / (1 + r / 260);
    if (power > 0) { const float h = clamp(q.z + 6, 4, max(col.x * 0.7, 5)); const float3 c = at.xyz + abroad(float3(q.xy * min(1, R * 0.8 / max(r, 0.1)), h)), d = c - P; const float dd = dot(d, d), w = saturate(1 - r / 900); l += float3(1, 0.36, 0.075) * disp.rgb * 5200 * power * (saturate(dot(n, d) * rsqrt(max(dd, 0.1)) * 0.75 + 0.25)) * w * w / (dd + 900) * (0.75 + 0.5 * FLICK); }
    o.k = float4(1 + l / E, 1); o.c.rgb += l * 0.020;
    /* the cuts: only ground, no car, no wall */
    const float lies = ss(0.70, 0.82, dot(n, Z.xyz)), off = abs(q.z); if (r > R * 1.9 || off > 1.6 + 0.10 * r || lies <= 0 || DRAWN <= 0) return o; float on_it = lies * ss(0.85, 0.45, off - 0.10 * max(r - 0.55 * R, 0)); if (on_it < 0.98) on_it = max(on_it, lies * ss(0.5, 0.95, road_here(a.p.xy, P, n, away))); if (on_it <= 0.01) return o; const float2 g = q.xy; const float close_ = pixel_at(away), fine = log2(max(close_ * 64 / max(sqrt(saturate(-dot(v, Z.xyz))), 0.2), 1e-3)); const float4 n0 = N.SampleLevel(wr, float3(g * 0.037, SEED), max(fine - 4.7, 0)), n1 = N.SampleLevel(wr, float3(g * 0.115, SEED * 3), max(fine - 3.1, 0)), n2 = N.SampleLevel(wr, float3(g * 0.33, SEED * 5), max(fine - 1.6, 0));
    const float2 bent = g + (n1.gb - 0.5) * 1.3 + (n2.gb - 0.5) * 0.6; const float2 s0 = star(bent / R); const float dist = s0.x * R, hot = heat_of_lines() * (BURST > 0.1 ? 1 - 0.15 * ss(37, 28, length(own(eye.xyz - at.xyz).xy)) : 1), age = s0.y, open_ = ss(0, 0.05, age) * (1 + 0.45 * ss(0.03, 0.25, age)), flat_ = ss(0.42, 0.14, -dot(v, Z.xyz)), wide = (0.45 + 0.55 * n1.r) * open_ * (1 + 0.55 * flat_);
    const float after = BURST > 0 ? 1 : 0; const float fresh = exp(-age * 14) * (1 - after); float3 k = 1, c = 0;
    /* the ground round it: burnt, cracked, the cracks still hot */
    { const float w1 = 0.030 + 0.30 * close_, crack = max(ss(w1, 0.0, abs(n1.b - 0.5)) * saturate(0.03 / w1 + 0.2), 0.6 * ss(w1 * 2.2, 0.0, abs(n2.b - 0.5)) * saturate(0.02 / w1) * ss(0.5, 0.62, n1.g)), field = max(ss(4.2, 0.4, dist) * ss(0.02, 0.35, age), after * ss(1.75, 0.85, r / R + (n0.r - 0.5) * 0.8)); k *= max(1 - field * (0.45 + 0.42 * after) * (0.6 + 0.8 * n1.r), 0.03); c += ramp(hot * (0.50 + 0.30 * n0.g) + 0.12 * SUCK) * crack * field * ss(0.35, 0.62, n0.g + 0.25 * after * ss(1.5, 0.6, r / R) + 0.20 * SUCK) * 1.1; k *= 1 - 0.7 * crack * field; }
    c += ramp(0.62 * hot + 0.25 * SUCK) * exp(-dist * 0.85) * 0.16 * open_ + ramp(1) * fresh * ss(1.6, 0, dist) * 0.8; if (DRAWN < 1) { const float2 h = g - fuse_at(0) * R, h1 = g - fuse_at(1) * R; const float d2 = min(dot(h, h), dot(h1, h1)); c += ramp(1) * (1.5 * exp(-d2 * 3.2) + 0.12 * exp(-d2 * 0.22)); } c += ramp(1) * flash * 1.5 * exp(-abs(r - R) * 0.45);
    if (dist < wide * 1.9 + 1.2) {      /* down into the cut */
        const float3 w = float3(dot(v, X.xyz), dot(v, Y.xyz), min(dot(v, Z.xyz), -0.16)); const float2 step_ = w.xy / -w.z; const float deep = 1.5; float hit = 9, wall = 0; [loop] for (int i = 0; i <= 7; i++) { const float z = deep * i / 7; const float x = star((bent + step_ * z) / R).x * R - wide * (1 - 0.42 * i / 7); if (x > 0) { hit = z; wall = x; break; } }
        if (hit > 0) { const float2 b = bent + step_ * min(hit, deep); const float4 m0 = N.SampleLevel(wr, float3(b * 0.13, eye.w * 0.10 + SEED), 0), m1 = N.SampleLevel(wr, float3(b * 0.45 + (m0.gb - 0.5) * 0.5, eye.w * 0.22), 0); const float in_ = saturate(1 - star(b / R).x * R / max(wide * 0.7, 0.05)); float3 x;
            if (hit > deep) { const float skin = ss(0.42, 0.66, m0.r * 0.55 + m1.r * 0.45 + 0.9 * COOL - 0.22 * SUCK - 0.15 * in_); x = (1 + 0.5 * flat_) * ramp(hot * (0.74 + 0.30 * in_ + 0.16 * (m1.g - 0.5)) + 0.18 * SUCK) * lerp(1.15, 0.16, skin); } else x = ramp(hot * (0.34 + 0.34 * hit / deep) + 0.22 * SUCK) * (0.35 + 0.9 * m1.r) * 0.9 + 0.02 * (up.rgb + sunc.rgb * sun.z * 0.3);
            const float full = saturate((wide - dist) / max(close_ * 1.2, 0.10) + 0.5); k = lerp(k, 0.0, full); c = lerp(c, x, full); }
    }
    { const float left = still_there() * on_it; k = lerp(1, k, left); c *= left; } o.k.rgb *= k; o.c.rgb = o.c.rgb * lerp(1, k, 0.8) + c; return o;
}

/* ================================================================== the pillar and the skull in it, in a small picture first */
struct Out { float4 c : SV_Target0; float2 z : SV_Target1; };
static const float BAYER[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
float jitter(float2 p) { const int2 i = (int2)p & 3; return frac((BAYER[i.y * 4 + i.x] + 0.5) / 16 + pic.w * 0.618034); }      /* another place in each picture */
Out raw_empty(Flat a) { Out o; o.c = 0; const float2 p = a.p.xy * pic.z; o.z = length(far_at(p)) * share(D0.Load(int3(min(p, pic.xy - 1), 0))); return o; }
/* the stretch of a ray that lies in a box of his own feet; x > y: none */
float2 inside(float3 e, float3 v, float3 lo, float3 hi) { const float3 b = float3(abs(v.x) < 1e-5 ? 1e-5 : v.x, abs(v.y) < 1e-5 ? 1e-5 : v.y, abs(v.z) < 1e-5 ? 1e-5 : v.z), a0 = (lo - e) / b, a1 = (hi - e) / b, m = min(a0, a1), M = max(a0, a1); return float2(max(m.x, max(m.y, m.z)), min(M.x, min(M.y, M.z))); }
float3 lit_smoke(float3 n, float3 base) { return base * (sunc.rgb * (0.10 + 0.55 * saturate(dot(n, sun.xyz) * 0.6 + 0.4)) + lerp(dn.rgb, up.rgb, 0.5 + 0.5 * n.z)); }

float3 to_skull(float3 p) { p -= sk.xyz; return float3(dot(p, skx.xyz), dot(p, sky.xyz), dot(p, skz.xyz)) / sk.w; }
#define BOX_ float3(1.55, 1.25, 1.40)      /* rsx_mark_params.h: MK_BOX_X .. MK_HEAD */
#define HEAD 1.25
float skull(float3 q) { return K.SampleLevel(cl, q / (2 * BOX_) + 0.5, 0) - 0.5; }      /* q in halves of its height */
float width_at(float z) { const float h = saturate(z / max(col.x, 1)); return R * (0.99 - 0.20 * ss(0, 0.22, h) + (ROOF > 0 ? 0.20 * ss(0.45, 1, h) : 0.95 * ss(0.50, 0.97, h) * ss(0.06, 0.45, BURST))) * lerp(1, 0.86 + 0.14 * ss(0, 0.10, BURST), ss(2, 30, z)) + (col.w > 0 ? R * 1.7 * col.w * ss(13, 1, ROOF - z) : 0); }
/* who stands in it or at its edge (nearer than some 30 feet to its middle) is not to be blinded: before his eye there is none of it as far as his car reaches, and what he sees is single tongues, orange and dark red, dark between them; white only as it bursts out */
#define CAR ry.w
static float NEAR, ROOM, DIST;      /* ROOM: the big cars' cameras stand 32 to 50 ft from the middle. For both the fire begins in the car's middle, however far his camera stands behind it (CAR), so that he who stands in it still sees his car, dark against the flames */
float near_it() { DIST = length(own(eye.xyz - at.xyz).xy); const float low = saturate(1.5 - (eye.z - at.z) / 60); ROOM = ss(28, 34, DIST) * ss(62, 50, DIST) * low; return ss(37, 28, DIST) * low; }
/* x: how much burns there, y: how hot, z: how much is smoke */
float3 column(float3 q)
{
    const float rad = length(q.xy), h = saturate(q.z / max(col.x, 1)), w = width_at(q.z), b = BURST; const float e0 = 1 - rad / w; if (e0 < -0.55) return float3(0, 0, e0);
    const float turn = q.z * 0.030 - b * 2.6, sn = sin(turn), cs = cos(turn); const float3 p = float3(cs * q.x - sn * q.y, sn * q.x + cs * q.y, q.z * 0.52 - b * 62); const float4 n0 = N.SampleLevel(wr, p * 0.0235 + SEED * 3, 0), n1 = N.SampleLevel(wr, p * 0.066 + (n0.gbr - 0.5) * 0.30 - float3(0, 0, b * 1.1), 0), n2 = N.SampleLevel(wr, p * 0.185 + (n1.brg - 0.5) * 0.32 - float3(0, 0, b * 2.4), 0), n3 = N.SampleLevel(wr, p * 0.47 + (n2.brg - 0.5) * 0.3 - float3(0, 0, b * 5), 0);
    const float n = n0.r * 0.36 + n1.r * 0.32 + n2.r * 0.20 + n3.g * 0.12, edge = e0 + (n - 0.52) * (1.15 + 0.5 * h) + 0.75 * exp(-b * 12) * ss(0.95, 0.15, h + (n1.r - 0.5) * 1.2) - 1.7 * ss(0.80, 1.06, h + (n0.g - 0.5) * 0.35) * (ROOF > 0 ? 0 : 1) - 2.2 * ss(col.y + 20, col.y, q.z + (n0.b - 0.5) * 26) - 1.2 * ss(1.35, 2.05, b);
    const float d = ss(0.0, 0.10, edge), hot = 0.33 + 0.90 * saturate(edge) + 1.55 * (0.50 - (n1.r * 0.40 + n2.r * 0.35 + n3.g * 0.25)) + 0.16 * (1 - h) + 0.35 * exp(-b * 9) - 0.22 * ss(0.6, 1.8, b), smoke = saturate(ss(0.38, 0.95, h + (n0.b - 0.5) * 0.7 + 0.25 * ss(0.4, 1.5, b)) * ss(0.42, 0.16, edge) + ss(0.50, 0.66, n1.r * 0.6 + n0.g * 0.4) * ss(0.30, 0.05, edge) * 0.55); if (NEAR > 0) { const float m = n1.r * 0.44 + n2.r * 0.34 + n0.g * 0.22, tongue = 0.23 + 3.8 * (m - 0.50) + 0.08 * (1 - h) + 0.9 * exp(-b * 26) - 0.18 * ss(0.5, 1.5, b); return float3(d, lerp(saturate(hot), clamp(tongue, 0.03, 0.74 + 0.31 * exp(-b * 26)), NEAR), lerp(smoke, 0.45 * smoke, NEAR)); }
    return float3(d, saturate(hot), smoke);
}
Out raw_pillar(Flat a)
{
    Out o; o.c = 0; const float2 p = a.p.xy * pic.z; const float3 far_ = far_at(p); const float len = length(far_); const float3 v = far_ / len; const float end = len * share(D0.Load(int3(min(p, pic.xy - 1), 0))); o.z = end; if (col.z <= 0) return o;
    const float3 eo = own(eye.xyz - at.xyz), vo = own(v); const float W = R * (1.35 + 0.75 * ss(0.06, 0.45, BURST) + 1.7 * col.w), top = ROOF > 0 ? ROOF + 1 : col.x * 1.12 + 3; const float2 r = inside(eo, vo, float3(-W, -W, -4), float3(W, W, top)); NEAR = near_it(); const float t0 = max(r.x, lerp(0.6, max(11.0, CAR - 8), saturate(NEAR + ROOM))), t1 = min(r.y, end); if (t1 <= t0) return o;
    /* the skull first: is it met, how near does the ray come to it */
    float ts = 1e9, near_skull = 1;  float3 ks = 0; if (skx.w > 0) { const float3 se = to_skull(eye.xyz), sv = float3(dot(v, skx.xyz), dot(v, sky.xyz), dot(v, skz.xyz)) / sk.w; const float2 x = inside(se, sv, -BOX_ * 0.995, BOX_ * 0.995); float t = max(x.x, 0); [loop] for (int i = 0; i < 44 && t < min(x.y, t1); i++) { const float d = skull(se + sv * t); near_skull = min(near_skull, d); if (d < 0.006) { ts = t; ks = se + sv * t; break; } t += max(d, 0.010) * sk.w * 0.92; } }
    const float j = jitter(a.p.xy), dt0 = max((t1 - t0) / 120, 0.55); float T = 1, near_ = end, t = t0 + dt0 * j; float3 L = 0; const float clear_ = skx.w * ss(0.10, 0.0, near_skull), ragged = N.SampleLevel(wr, float3(a.p.x * 3.4, a.p.y * 1.3, 0) * pic.z / pic.y + float3(0, BURST * 0.9, BURST * 1.3), 0).r - 0.5, halo = skx.w * ss(0.24, 0.02, near_skull + ragged * 0.62);
    [loop] for (int i = 0; i < 84; i++) {
        if (t > t1 || t > ts || T < 0.02) break; const float3 q = eo + vo * t; const float3 c = column(q); if (c.x <= 0.003) { t += c.z < -0.3 ? max(dt0, -c.z * R * 0.45) : dt0; continue; }
        const float soft = saturate((end - t) / 3.0), dens = c.x * 0.52 * soft * (1 + 0.25 * NEAR) * lerp(1, ss(CAR - 4.0, CAR + 0.5, t * length(vo.xy) + 4 * (c.y - 0.45)), saturate(NEAR + ROOM)) * lerp(1, ts < 1e8 ? lerp(0.014, 0.16, ss(-0.55, -1.15, ks.z)) : 0.70, clear_); const float dt = dt0; float hot = max(c.y - 0.17 * ROOM * ss(0.05, 0.22, BURST), min(c.y, 0.10)) * lerp(1, 0.40, halo * (ts < 1e8 ? 0.6 : 1)); const float3 out_ = unit(float3(q.xy, 0.0)); const float3 smoke = lit_smoke(abroad(out_), 0.055) * (0.4 + 1.2 * c.y) + ramp(0.42) * 0.35 * saturate(hot * 1.6 - 0.4); const float3 col_ = lerp(ramp(hot) * 0.92 * lerp(1, 0.62, halo), smoke, c.z);
        const float k = 1 - exp(-dens * dt); L += T * k * col_; if (c.x > 0.4) near_ = min(near_, t); T *= 1 - k; t += dt * (1 + 0.5 * (1 - T));
    }
    if (ts < 1e8 && T > 0.02) {      /* bone of fire: bright where the light from below and ahead falls on it, black in its holes, his eyes burn */
        const float e = 0.014; const float3 g = unit(float3(skull(ks + float3(e, 0, 0)) - skull(ks - float3(e, 0, 0)), skull(ks + float3(0, e, 0)) - skull(ks - float3(0, e, 0)), skull(ks + float3(0, 0, e)) - skull(ks - float3(0, 0, e)))); const float ao = saturate(skull(ks + g * 0.16) / 0.14) * 0.7 + 0.3 * saturate(skull(ks + g * 0.05) / 0.045); const float4 m = N.SampleLevel(wr, ks * 1.1 + float3(0, 0, -BURST * 1.6), 0), m1 = N.SampleLevel(wr, ks * 3.1 + float3(0, 0, -BURST * 3.4), 0);
        const float veins = ss(0.10, 0.0, abs(m1.b - 0.5)) * 0.25; const float3 kh = ks / HEAD; const float3 rv = float3(dot(v, skx.xyz), dot(v, sky.xyz), dot(v, skz.xyz)), kf = kh + rv * (kh.y < 0.20 && rv.y < -0.05 ? (0.20 - kh.y) / rv.y : 0); const float ax = abs(kf.x) - 0.222, az = kf.z - 0.262, cl_ = saturate((-0.29 - kh.z) / 0.31); const bool face_ = kh.y > -0.25 && abs(kh.x) < 0.42; const float2 er = float2(ax * 0.847 + az * 0.531, az * 0.847 - ax * 0.531);
        const float eyes = face_ && kh.y < 0.27 ? ss(1.10, 0.92, length(er / float2(0.176, 0.126))) : 0, hollow = max(eyes, face_ ? ss(0.02, -0.012, length(float2(kh.x, kh.z + 0.29 + 0.31 * cl_)) - 0.080 * cl_) * step(kh.z, -0.22) : 0);      /* the holes of the eyes and the nose are black */
        const float is_horn = ss(0.40, 0.52, abs(kh.x)) + ss(0.46, 0.56, kh.z) * ss(0.12, 0.22, abs(kh.x)); const float key = 0.035 + 0.80 * pow(saturate(dot(g, unit(float3(0.55, 0.62, 0.55)))), 1.7), low = saturate(dot(g, unit(float3(-0.3, 0.35, -0.9)))), deep_ = ao * ao;
        const float3 pale = lerp(float3(2.10, 1.66, 0.98), float3(1.25, 0.52, 0.17), saturate(is_horn)) * disp.rgb; const float grime = ss(0.30, 0.62, m.r * 0.6 + m1.r * 0.4); float3 bone = pale * key * (0.02 + 0.98 * deep_) * (0.45 + 0.65 * grime) + ramp(0.70) * low * deep_ * 0.55 + ramp(0.42) * (1 - ao) * 0.35 + ramp(0.75) * veins * ao * 0.8; bone *= 1 - 0.99 * hollow; bone += ramp(1) * 1.3 * eyes * exp(-dot(er, er) * 4200) * (0.8 + 0.4 * FLICK);
        const float gone = ss(0.0, 0.25, skx.w * 1.25 - m.r * 0.9 + 0.1) ; L += T * bone * gone; near_ = min(near_, ts); T *= 1 - gone;
    }
    { const float full = min(1, (1 - T) / 0.98); L *= full / max(1 - T, 1e-4); T = 1 - full; }      /* what is closed is closed: no lamp behind it shines through */
    o.c = float4(L, 1 - T); o.z = float2(end, near_); return o;
}
/* light that stands over the lines while they burn, drawn out upwards and flickering */
Out raw_rise(Flat a)
{
    Out o; o.c = 0; const float2 p = a.p.xy * pic.z; const float3 far_ = far_at(p); const float len = length(far_); const float3 v = far_ / len; const float end = len * share(D0.Load(int3(min(p, pic.xy - 1), 0))); o.z = end; const float high = 7.5 * ss(0.0, 0.8, SUCK), tall = max(3.6, high * 1.25), force = heat_of_lines(); if (DRAWN <= 0 || BURST >= 0) return o;
    const float3 eo = own(eye.xyz - at.xyz), vo = own(v); const float2 r = inside(eo, vo, float3(-R * 1.1, -R * 1.1, -0.5), float3(R * 1.1, R * 1.1, tall)); const float t0 = max(r.x, 0.5), t1 = min(r.y, end); if (t1 <= t0) return o; const float dt = (t1 - t0) / 28, j = jitter(a.p.xy); float s = 0, beam = 0; const float2 level = vo.xy / max(length(vo.xy), 1e-3);
    [loop] for (int i = 0; i < 28; i++)
    {      /* low flames on the five lines, so that one sees the star; high ones on the ring alone, when all is drawn in */
        const float3 q = eo + vo * (t0 + (i + j) * dt); const float2 x = star(q.xy / R); const float up_ = max(q.z, 0), rq = length(q.xy), ring = ss(0.10, 0.03, abs(rq / R + 0.0036 * up_ * up_ - 1)) * CLOSES, w = 0.55 + 0.09 * up_; const float n2 = N.SampleLevel(wr, float3(q.xy * 0.105, eye.w * 0.55), 0).r, lick = ss(0.28, 0.74, lerp(n2, N.SampleLevel(wr, float3(q.xy * 0.046, eye.w * 0.7), 0).g, 0.5)), here = lerp(1.35 * (0.22 + 1.30 * lick), max(1.35, high) * (0.24 + 0.86 * lick * lick + 0.10 * sin(rq + eye.w * 9)), ring), h = saturate(q.z / here), across = lerp(1, 0.22 + 0.78 * abs(dot(q.xy, level)) / max(rq, 0.1), ring);
        const float n = N.SampleLevel(wr, float3(q.xy * 0.13, q.z * 0.11 - eye.w * 1.1), 0).r, n1 = N.SampleLevel(wr, float3(q.xy * 0.30 + (n - 0.5) * 0.35, q.z * 0.20 - eye.w * 2.3), 0).g, line_ = ss(1, 0, lerp(x.x * R, min(x.x * R, abs(rq + 0.065 * up_ * up_ - R)), ring) / (w * 1.6)) * across; s += line_ * ss(0.32 + 0.30 * h, 0.62 + 0.30 * h, n * 0.55 + n1 * 0.45 + 0.12 * exp(-x.y * 10)) * exp(-h * 2.0) * (1 - h) * dt * 1.5; beam += ss(1, 0, x.x * R / 1.3) * exp(-up_ * 0.75) * dt * across;
    }
    const float x = 1 - exp(-s * 0.62 * force); o.c = float4(ramp(0.50 + 0.38 * x + 0.10 * SUCK) * x * 0.75 + ramp(0.50 + 0.25 * SUCK) * (1 - exp(-beam * 0.10)) * 0.42 * force, x * 0.18); return o;
}
/* the shell climbs: slowly out of the barrel, then faster and faster; its smoke hangs behind it in a turning rope that widens and tears */
float climbed(float t) { return 60 * t + 560 * t * t; }
float when_at(float z) { return (sqrt(3600 + 2240 * z) - 60) / 1120; }
float3 rope(float z, float age, float n) { const float a = z * 0.17 + age * 2.4 + SEED * 9, q = (0.22 + 1.7 * age) * (0.6 + 0.8 * n); return from.xyz + float3(cos(a) * q, sin(a) * q, z) + float3(3.2, 1.4, 0.8) * age * age; }
/* ---- puffs of dust and smoke */
struct Puff { float4 p : SV_Position; float2 u : U; float2 w : W; nointerpolation float4 k : K; nointerpolation float3 c : C; nointerpolation float2 d : D; };
float r2_(float k) { return hash(k * 5.71 + SEED * 23); }
Puff vs_puff(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Puff o; o.p = float4(0, 0, -2, 1); o.u = 0; o.w = 0; o.k = 0; o.c = 0; o.d = 0; float3 P, face = 0; float r_, thick, glow = 0, red = 0; const float3 r = hash3(k * 3.13 + SEED * 57 + 1); const float3 dust = float3(0.21, 0.175, 0.14); o.c = dust;
    if (k < 100) {      /* the wall of dust that runs outward */
        const float t = BURST - 0.05 * r.y, u = t / (2.0 + 1.0 * r.x); if (u <= 0 || u >= 1) return o; const float a = (k * 0.618034 + r.x * 0.02) * TAU, lobe = 0.5 + 0.5 * sin(9 * a + SEED * 40 + 1.4 * sin(4 * a + SEED * 17)), grown = 1 - exp(-2.1 * t); const bool tongue = k % 3 == 0; const float2 d = float2(cos(a), sin(a));      /* some nine bulges of 3 to 12 feet, no two alike; every third puff runs ahead of them along the ground */
        const float q = R * (0.85 + (1.5 + 1.1 * lobe + 0.45 * r.z + (tongue ? 0.5 + 0.6 * lobe : 0)) * grown), high = lerp(3, 12, lobe * lobe * (0.65 + 0.35 * r.x)); r_ = tongue ? (1.4 + 2.2 * (1 - exp(-1.5 * t))) * (0.7 + 0.6 * r.z) : (2.6 + 5.6 * (1 - exp(-1.5 * t))) * (0.62 + 0.62 * lobe) * (0.75 + 0.5 * r.z); P = at.xyz + abroad(float3(d * q, tongue ? 0.5 * r_ : lerp(0.15 * r_, max(high - 0.75 * r_, 0.25 * r_), r.y) * (0.35 + 0.65 * grown)));
        const float3 eo = own(eye.xyz - at.xyz); const float front = dot(d, eo.xy / max(length(eo.xy), 1)), len = length(d * q - eo.xy), s = clamp(-dot(eo.xy, d * q - eo.xy) / max(len * len, 1), 0, 1), stands = col.z * ss(1.6, 1.0, t);      /* behind the pillar: hidden by it; before it: thinner, so that its foot is seen */
        thick = 0.80 * pow(1 - u, 1.8) * ss(0, 0.03, u) * (1 - 0.62 * ss(0.35, 0.8, front) * stands) * (1 - 0.96 * stands * ss(R * 1.05, R * 0.80, length(lerp(eo.xy, d * q, s))) * ss(0, R * 0.4, (1 - s) * len)); glow = 2.1 * exp(-t * 1.7); face = at.xyz + Z.xyz * 9; }
    else if (k < 130) {      /* smoke that rises from the lines, and is drawn in at the end */
        if (DRAWN <= 0 || BURST > 0) return o; const float life = 1.1, x = eye.w / life + r.x, t = frac(x) * life, u = t / life; const float s = hash(floor(x) + k * 7.7) * FUSE * 0.98; const float2 q = where_drawn(s) * R; P = at.xyz + abroad(float3(q * (1 - 0.85 * SUCK * SUCK), 0.6 + (5 + 3 * r.z) * u * (1 - SUCK))); r_ = (1.0 + 2.6 * u) * (1 - 0.6 * SUCK); thick = 0.22 * saturate(DRAWN * 5) * pow(1 - u, 1.2) * ss(0, 0.15, u); glow = 1.1 * (1 - u); o.c = 0.05; }
    else if (k < 220) {      /* afterwards: five ropes of dark smoke out of the cracks */
        if (BURST < 1.0 || BURST > 6.6 || ROOF > 0) return o; const uint w = (k - 130) / 18, n = (k - 130) % 18; const float life = 3.6, x = BURST / life + n / 18.0 + r.x * 0.03, t = frac(x) * life, u = t / life; if (BURST - 1.0 < t) return o; const float3 g = hash3(w * 3.7 + SEED * 19); const float2 b = tip(w) * R * (0.45 + 0.5 * g.x); const float z = 27 * pow(u, 0.80), a = z * 0.19 + w * 1.7 - BURST * 0.9, q = 0.3 + 1.9 * u;
        P = at.xyz + abroad(float3(b + float2(cos(a), sin(a)) * q, 0.4 + z * (0.8 + 0.4 * g.y))) + float3(5.5, 2.4, 0) * u * u; r_ = 1.1 + 3.4 * pow(u, 0.7); thick = 0.85 * pow(1 - u, 0.9) * ss(0, 0.06, u) * ss(6.6, 5.2, BURST - t); glow = 1.3 * exp(-z * 0.45) * ss(5.0, 2.6, BURST); o.c = 0.030; }
    else if (k < 310) {      /* the shell's trail: dense, dark red, torn with age */
        if (dot(from.xyz, from.xyz) == 0 || SHELL > 2.1) return o; const float z = 150 * pow((k - 220 + 0.5) / 90, 1.25), age = SHELL - when_at(z); if (age <= 0) return o; const float life = 0.95 + 0.80 * r.x, u = age / life; if (u >= 1) return o;
        P = rope(z, age, r.y); r_ = (1.0 + 1.9 * sqrt(u)) * (0.75 + 0.5 * r.z) * (1 + z * 0.006); thick = 0.95 * ss(1.0, 0.35, u + (r2_(k) - 0.5) * 0.35); glow = 2.6 * exp(-age * 3.4) + 0.22; red = 1; o.c = float3(0.085, 0.014, 0.010); }
    else {      /* the head of the pillar: black smoke that rolls outward and up, and a stem of it under the head; both stay when the fire is gone and tear */
        if (ROOF > 0) return o; const bool stem = k % 3 == 0; const float t = BURST - (stem ? 0.55 + 0.75 * r.x : 0.12 + 0.95 * r.x), life = 2.9 + 2.0 * r.y, u = t / life; if (u <= 0 || u >= 1) return o; const float a = (k * 0.618034 + r.x * 0.05) * TAU, g = 1 - exp(-1.5 * t), roll = t * 1.3 + r.y * TAU, q = stem ? R * (0.15 + 0.50 * r.z) * (1 + 0.8 * u) : R * (0.30 + 1.45 * r.z) * (0.50 + 0.80 * g) + 4 * cos(roll);
        const float z = stem ? 26 + 62 * r2_(k + 3.0) + 13 * t : 66 + 34 * r2_(k + 3.0) + (18 + 34 * (1 - r.z)) * (1 - exp(-0.95 * t)) + 6 * sin(roll); P = at.xyz + float3(cos(a) * q, sin(a) * q, z) + float3(16, 7, 0) * u * u; r_ = (stem ? 5 + 6 * g : 6 + 12 * g) * (0.55 + 0.85 * r.y * r.y + 0.25 * r.x);
        thick = (stem ? 0.62 : 0.90) * pow(saturate(1 - u), 1.15) * ss(0, 0.07, u); glow = (2.4 * exp(-t * 1.5) + 0.5 * ss(2.1, 1.0, BURST)) * (stem ? 1.0 : 1.25 - 0.9 * r.z); o.c = 0.011; }
    const float3 e = P - eye.xyz; const float away = length(e); if (away < r_ * 0.5 + 1) return o; const float2 q = QUAD[i % 6]; const float3 s = unit(cross(e, float3(0, 0, 1))), v = cross(s, e / away); const float w = r.x * TAU + eye.w * (r.y - 0.5) * 0.9; const float2 g = float2(q.x * 2 - 1, q.y); const float sw = sin(w), cw = cos(w);
    P += (s * g.x + v * g.y) * r_; o.p = on_screen(P); o.u = float2(cw * g.x - sw * g.y, sw * g.x + cw * g.y); o.w = float2(away, r_); o.k = float4(thick * (red > 0 ? ss(r_ * 0.5 + 2, r_ + 10, away) : ss(r_ * 0.5 + 2, r_ * 1.5 + 34, away)), r.z + k * 0.31, glow, red); float2 d = float2(dot(sun.xyz, s), dot(sun.xyz, v)) * sun.w + float2(0, 0.6); if (k < 100) { const float3 f = unit(face - P); d = lerp(d, float2(dot(f, s), dot(f, v)) * 1.5, ss(2.0, 0.8, BURST)); } o.d = float2(cw * d.x - sw * d.y, sw * d.x + cw * d.y); o.d /= max(length(o.d), 1e-3); return o;
}
Out raw_puff(Puff i)
{
    Out o; const float2 px = i.p.xy * pic.z; const float3 far_ = far_at(px); const float end = length(far_) * share(D0.Load(int3(min(px, pic.xy - 1), 0))); o.z = end; const float r2 = dot(i.u, i.u); if (r2 >= 1) { o.c = 0; return o; } const float bulge = sqrt(1 - r2);
    const float3 w0 = float3(i.u * 0.26 + i.k.y, i.k.y * 0.7 + eye.w * 0.05); const float4 n = N.SampleLevel(wr, w0, 0); const float3 w1 = float3(i.u * 0.62 + i.k.y * 1.7 + (n.gb - 0.5) * 0.25, i.k.y + eye.w * 0.09), w2 = float3(i.u * 1.45 - i.k.y * 1.1 + (n.rg - 0.5) * 0.45, i.k.y + eye.w * 0.16); const float4 n1 = N.SampleLevel(wr, w1, 0), n2 = N.SampleLevel(wr, w2, 0); const float lump = n.r * 0.42 + n1.r * 0.36 + n2.g * 0.22, body = bulge + (lump - 0.60) * 2.0; const float a = saturate(body * 1.2) * ss(0, 0.45, 1 - r2) * i.k.x * saturate((end - i.w.x) / (i.w.y * 0.5) + 0.35) * (i.k.w > 0 ? 1 : ss(-0.4, 2.6, dot(eye.xyz + far_ * (i.w.x / max(length(far_), 1e-3)) - at.xyz, Z.xyz) + (lump - 0.5) * 5));      /* its foot goes softly into the road, however flat one looks at it */
    const float2 l = i.d * 0.16; const float lit_ = saturate(0.5 + (lump - (N.SampleLevel(wr, w0 + float3(l * 0.26, 0), 0).r * 0.42 + N.SampleLevel(wr, w1 + float3(l * 0.62, 0), 0).r * 0.36 + n2.g * 0.22)) * 4.0 + 0.30 * dot(i.u, i.d)); const float3 lit = i.c * (sunc.rgb * (0.10 + 0.62 * lit_) + lerp(dn.rgb, up.rgb, 0.35 + 0.6 * lit_) * 0.95) + (i.c + 0.03) * lerp(float3(1.75, 0.92, 0.42), float3(3.2, 0.30, 0.060), i.k.w) * disp.rgb * i.k.z * 1.5 * (i.k.w > 0 ? 0.4 + n1.r : 0.10 + 1.7 * lit_ * lit_); o.c = float4(lit * a, a); return o;
}
/* the sixteen places a ray can begin at, together: each of the small picture's points takes those round it that lie on the same surface: 1 2 2 2 1 across and down, in which the pattern of four goes out without a rest, also where it gets brighter or darker */
float4 raw_soft(Flat a)
{
    const int2 p = (int2)a.p.xy; const float end = min(D.Load(int3(p, 0)).x, dn.w); float4 s = 0; float W = 0;
    [unroll] for (int y = -2; y <= 2; y++) [unroll] for (int x = -2; x <= 2; x++) { const int2 q = clamp(p + int2(x, y), (int2)part.xy, (int2)part.zw - 1); const float w = (abs(x) == 2 ? 1 : 2) * (abs(y) == 2 ? 1 : 2) / (0.03 * end + 1e-3 + abs(min(D.Load(int3(q, 0)).x, dn.w) - end)); s += C.Load(int3(q, 0)) * w; W += w; } return s / max(W, 1e-6);
}
/* the small picture at a pixel of the scene, from nine of its points, each like a soft hill (no edge of a point is ever seen); those count whose surface lies as far away as this pixel's. What stands behind all of the fire (dn.w) is one surface: its edges are no edges of the fire */
float4 small_at(float2 p, float end)
{
    const float2 q = p / pic.z, c = floor(q), f = q - c - 0.5; const float2 h[3] = { 0.5 * (0.5 - f) * (0.5 - f), 0.75 - f * f, 0.5 * (0.5 + f) * (0.5 + f) }; float4 s = 0; float W = 0; end = min(end, dn.w);
    [unroll] for (int y = 0; y < 3; y++) [unroll] for (int x = 0; x < 3; x++) { const int2 g = clamp((int2)c + int2(x - 1, y - 1), (int2)part.xy, (int2)part.zw - 1); const float w = h[x].x * h[y].y / (0.02 * end + 1e-3 + abs(min(D.Load(int3(g, 0)).x, dn.w) - end)); s += C.Load(int3(g, 0)) * w; W += w; } return s / max(W, 1e-6);
}
float4 raw_over(Flat a) { return small_at(a.p.xy, length(far_at(a.p.xy)) * share(D0.Load(int3(a.p.xy, 0)))); }


/* ================================================================== slabs and stones: thrown up, turning, molten below; they fall, lie there and sink */
struct Body { float4 p : SV_Position; float3 w : W; nointerpolation float4 k : K; float3 q : Q; nointerpolation float2 h : H; };      /* k: how hot, slab, a number, its half width; q: the place on it; h: half its thickness, where its paint runs */
static const float3 ICO[12] = { float3(-0.526, 0.851, 0), float3(0.526, 0.851, 0), float3(-0.526, -0.851, 0), float3(0.526, -0.851, 0), float3(0, -0.526, 0.851), float3(0, 0.526, 0.851), float3(0, -0.526, -0.851), float3(0, 0.526, -0.851), float3(0.851, 0, -0.526), float3(0.851, 0, 0.526), float3(-0.851, 0, -0.526), float3(-0.851, 0, 0.526) };
static const uint FACE[60] = { 0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8, 3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1 };
/* a slab of the broken road: five to seven corners, ragged between them, its sides broken in two steps. Places in halves of its width; j 0..11 round it, level 0 top, 1, 2 below */
float2 corner_of(uint c, uint m, float n) { const float3 h = hash3(c * 1.37 + n * 77); const float a = (c + 0.55 * (h.x - 0.5)) / m * TAU; return float2(cos(a), sin(a)) * (0.70 + 0.42 * h.y); }
float3 rim_of(uint j, uint level, float n, float wide_, float thick)
{
    const uint m = 5 + (uint)(hash(n * 31 + 2) * 2.99); j %= 12; const float t = j * m / 12.0; const uint c = (uint)t; const float2 g = lerp(corner_of(c, m, n), corner_of((c + 1) % m, m, n), t - c); const float3 h = hash3(j * 2.9 + level * 17.3 + n * 53); const float s = level == 0 ? 1 + 0.07 * (h.x - 0.5) : level == 1 ? 1.03 + 0.13 * (h.x - 0.5) : 0.78 + 0.26 * h.x; return float3(g * s * float2(1, wide_), level == 0 ? thick : level == 1 ? thick * (0.35 - 0.75 * h.y) : -thick * (0.75 + 0.55 * h.y));
}
Body vs_stone(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Body o; o.p = float4(0, 0, -2, 1); o.w = 0; o.k = 0; o.q = 0; o.h = 0; const float t = BURST; if (t < 0 || t > 6.9) return o; const float3 r = hash3(k * 2.71 + SEED * 91), r2 = hash3(k * 5.13 + SEED * 37); const bool slab = k < 24; if (slab && i >= 216) return o; const float a = (k * 0.618034 + 0.1 * r.x) * TAU; const float2 d = float2(cos(a), sin(a));
    /* out of the ring's edge and away from it: nothing flies before the skull. Those towards him who looks stay low */
    const float from_ = R * (slab ? 0.86 + 0.22 * r.y : 0.80 + 0.30 * r.y), size = slab ? 0.80 + 2.2 * r.z * r.z : (0.18 + 0.75 * r.z * r.z * r.z) * ss(6.8, 5.2, t + 0.6 * r.x), front = ss(0.35, 0.85, dot(d, unit(float3(own(eye.xyz - at.xyz).xy, 0.01)).xy)), thick = size * (0.16 + 0.17 * r2.z), wide_ = 0.66 + 0.34 * r.x;
    const float g = 58, vz = (slab ? 26 + 30 * r2.x : 34 + 56 * r2.x) * (1 - 0.52 * front), vo = slab ? 20 + 28 * r2.y : 18 + 46 * r2.y, land = 2 * vz / g, f = min(t, land), after = max(t - land, 0); const float bounce = after > 0 ? max(0, (vz * 0.20) * after - 0.5 * g * after * after) : 0; const float slide = after > 0 ? vo * 0.10 * (1 - exp(-3 * after)) : 0;
    float3 P = float3(d * (from_ + vo * f + slide), max(vz * f - 0.5 * g * f * f, 0) + bounce + (slab ? thick * 0.5 : -size * 0.25) - (slab ? (thick * 2.3 + 0.3) * ss(4.6, 6.7, t + 0.5 * r.y) : 0)); const float spin = (f + (1 - exp(-4 * after)) * 0.12) * (slab ? 2.2 + 4.5 * r2.z : 5 + 9 * r2.z) * (r.x > 0.5 ? 1 : -1) * (after > 0 && slab ? 1 : 1); const float3 ax = unit(r2 - 0.5 + float3(d.y, -d.x, 0) * 1.3);
    float3 q; if (slab) {
        const uint tri = i / 3, corner = i % 3; const float n = r.z + k * 0.137; if (tri < 24) { const uint j = tri % 12, level = tri < 12 ? 0 : 2; q = corner == 0 ? float3(0, 0, level ? -thick / size * 1.05 : thick / size) : rim_of(j + (corner == 2 ? 1 : 0), level, n, wide_, thick / size); }
        else { const uint s = tri - 24, j = s / 4, row = s / 2 % 2; const uint2 x = s & 1 ? (corner == 0 ? uint2(0, 1) : corner == 1 ? uint2(1, 0) : uint2(1, 1)) : (corner == 0 ? uint2(0, 0) : corner == 1 ? uint2(1, 0) : uint2(0, 1)); q = rim_of(j + x.x, row + x.y, n, wide_, thick / size); }
    } else {
        const uint face = i / 12, sub = (i % 12) / 3, corner = i % 3; const float3 a0 = ICO[FACE[face * 3]], a1 = ICO[FACE[face * 3 + 1]], a2 = ICO[FACE[face * 3 + 2]]; q = sub == 3 ? (corner == 0 ? a0 + a1 : corner == 1 ? a1 + a2 : a2 + a0) : sub == 0 ? (corner == 0 ? a0 + a0 : corner == 1 ? a0 + a1 : a0 + a2) : sub == 1 ? (corner == 0 ? a1 + a1 : corner == 1 ? a1 + a2 : a1 + a0) : (corner == 0 ? a2 + a2 : corner == 1 ? a2 + a0 : a2 + a1); q = unit(q);
        const float3 u = frac(sin(float3(dot(q, float3(12.99, 78.23, 37.72)), dot(q, float3(39.35, 11.14, 83.16)), dot(q, float3(73.16, 52.24, 9.15))) + k * 1.7) * 43758.5); q *= (0.62 + 0.60 * u.x) * (0.55 + 0.6 * r2);
    }
    q *= size; o.q = q; const float s = sin(spin), c = cos(spin); q = q * c + cross(ax, q) * s + ax * dot(ax, q) * (1 - c); if (after > 0 && slab) q = lerp(q, o.q * float3(1, 1, dot(ax, float3(0, 0, 1)) < 0 ? -1 : 1) + float3(0, 0, 0.12 * q.x), 1 - exp(-9 * after)); P += q; o.w = at.xyz + abroad(P); o.k = float4(ss(slab ? 0.95 : 1.3, 0.10, t), slab, r.x + k * 0.31, size); o.h = float2(thick, r2.x > 0.62 ? (r.y - 0.5) * size : 99); o.p = size > 0.02 ? on_screen(o.w) : float4(0, 0, -2, 1); return o;
}
float4 raw_stone(Body i)
{
    const float3 e = eye.xyz - i.w; float3 n = unit(cross(ddx(i.w), ddy(i.w))); if (dot(n, e) < 0) n = -n; const float3 u = unit(cross(ddx(i.q), ddy(i.q))); const bool slab = i.k.y > 0.5; const float zn = i.q.z / max(i.h.x, 0.01), rnd = i.k.z; const float px = pixel_at(length(e)), near_ = saturate(0.22 / max(px, 0.01));
    const float4 g = N.Sample(wr, i.q * 0.31 + rnd), g1 = N.Sample(wr, i.q * 0.97 + rnd * 3), g2 = N.Sample(wr, i.q * 2.9 + rnd * 5); const float top = slab && abs(u.z) > 0.80 && i.q.z > 0 ? 1 : 0, below = slab && abs(u.z) > 0.80 && i.q.z < 0 ? 1 : 0;
    /* the road's skin above: dark, with grain, hairline cracks and what is left of its paint; broken below it: stones in tar, then stones in earth */
    const float hair = ss(0.030, 0.0, abs(g1.b - 0.5)) * ss(0.45, 0.62, g.r); float3 alb = float3(0.062, 0.060, 0.058) * (0.62 + 0.75 * g1.g) + 0.050 * ss(0.56, 0.74, g2.g) * near_; alb *= 1 - 0.65 * hair; const float line_ = ss(0.46, 0.34, abs(i.q.y - i.h.y)) * ss(0.30, 0.50, g2.r * 0.5 + g1.r * 0.5 + 0.10); alb = lerp(alb, float3(0.42, 0.29, 0.055) * (0.6 + 0.6 * g1.r), line_);
    const float stone = ss(0.50, 0.60, g1.g * 0.65 + g2.g * 0.35), deep = saturate(0.5 - 0.5 * zn); const float3 broken = lerp(lerp(float3(0.034, 0.032, 0.031), float3(0.060, 0.047, 0.036), ss(0.35, 0.75, deep + (g.r - 0.5) * 0.5)) * (0.6 + 0.8 * g2.r), float3(0.150, 0.142, 0.130) * (0.55 + 0.75 * g2.b), stone * 0.85); alb = slab ? lerp(broken, alb, top) : broken;
    { const float3 b = abroad((g1.rgb - 0.5) * 1.1 + (g2.gbr - 0.5) * 1.3 * near_); n = unit(n + (b - dot(b, n) * n) * lerp(0.95, 0.28, top)); }
    const float3 c = at.xyz + Z.xyz * 22 - i.w; const float pil = col.z * (1 - ss(1.2, 2.0, BURST)), dd = dot(c, c), ao = lerp(0.55 + 0.45 * saturate(1 - deep), 1, top) * (below > 0 ? 0.55 : 1);
    float3 o = alb * ao * (sunc.rgb * saturate(dot(n, sun.xyz)) * 0.8 + lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5)) + alb * ao * float3(1, 0.40, 0.11) * disp.rgb * 30 * pil * pow(saturate(dot(n, unit(c))), 1.3) * 900 / (dd + 900);
    /* fire only in thin cracks and along the lower broken edge; black within a second */
    const float vein = ss(0.040, 0.004, abs(g1.b - 0.5)) * ss(0.50, 0.62, g.g), rim = slab ? ss(-0.35, -0.95, zn) * (1 - top) * ss(0.50, 0.66, g1.r * 0.6 + g2.r * 0.4) : 0, hot = i.k.x; o += ramp(hot * (0.62 + 0.38 * rim)) * hot * (vein * (top > 0 ? 0.45 : 0.9) + rim * 0.9 + 0.35 * below * vein); return float4(o, 1);
}
/* ================================================================== embers, sparks, ash */
struct Spark { float4 p : SV_Position; float2 u : U; float3 c : C; float w : W; float2 l : L; };      /* u: along and across, in halves of its width; l: how long it is, in the same */
Spark vs_spark(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Spark o; o.p = float4(0, 0, -2, 1); o.u = 0; o.c = 0; o.w = 0; o.l = 0; const float2 q = QUAD[i % 6]; float3 P, V; float bright = 1, wide = 0.035, u = 0, stretch = 1 / 30.0, long_ = 0.06, most = 0.0012, ash = -1; const float3 r = hash3(k * 1.37 + SEED * 300), r2 = hash3(k * 2.91 + SEED * 71);
    if (k < 120) {      /* over the lines; and all of it is drawn to the middle */
        if (DRAWN <= 0 || BURST > 0) return o; const float life = 0.5 + 1.0 * r.x, x = eye.w / life + r.y, t = frac(x) * life; u = t / life; const float s = hash(floor(x) * 3.3 + k * 1.7), ring = hash(floor(x) * 7.1 + k); const float2 g = (ring < CLOSES * 0.5 ? float2(sin(s * TAU), cos(s * TAU)) : where_drawn(s * FUSE)) * R; V = float3((r2.xy - 0.5) * 5, 7 + 14 * r2.z); P = float3(g, 0.1) + V * t; P.xy += sin(eye.w * 5 + k) * 0.35; const float in_ = SUCK * SUCK * (0.6 + 0.4 * r2.x); V = lerp(V, float3(-P.xy * 9, 0), SUCK); P *= 1 - in_; bright = 1.2 * (1 + SUCK); }
    else if (k < 200) {      /* from the fuse's end */
        if (DRAWN <= 0 || DRAWN >= 1 || BURST > 0) return o; const float life = 0.16 + 0.34 * r.x, x = eye.w / life + r.y, t = frac(x) * life; u = t / life; const float then = DRAWN - t * 0.9; if (then <= 0) return o; const bool ring = then > 0.72; const float c = saturate((then - 0.66) / 0.34) * 3.14159; const float2 g = (ring ? float2(sin(c) * (k & 1 ? 1 : -1), cos(c)) : where_drawn(then / 0.72 * 5)) * R; const float3 d = hash3(floor(x) * 5.1 + k) * 2 - 1; V = float3(d.xy * 16, 10 + 26 * abs(d.z)); P = float3(g, 0.2) + V * t - float3(0, 0, 30 * t * t); V.z -= 60 * t; bright = 1.6; }
    else if (k < 360) {      /* out of the ground when it opens */
        const float t = BURST - 0.03 * r.x, life = 0.8 + 1.7 * r.y; if (t <= 0 || t >= life) return o; u = t / life; const float a = r.z * TAU; const float drag_ = 0.9, f = (1 - exp(-drag_ * t)) / drag_; V = float3(float2(cos(a), sin(a)) * (14 + 74 * r2.x * r2.x), 45 + 120 * r2.y); P = float3(float2(cos(a), sin(a)) * R * 0.9 * sqrt(r2.z), 0) + V * f - float3(0, 0, 22 * t * t); V = V * exp(-drag_ * t) - float3(0, 0, 44 * t); if (P.z < 0.1) { P.z = 0.1; V *= 0.2; } wide = 0.07; bright = 1.6; long_ = 0.10; }
    else if (BURST < 0) {      /* where the shell comes down and the first line begins */
        const float t = SHELL - 0.7, life = 0.25 + 0.6 * r.x; if (t <= 0 || t >= life) return o; u = t / life; const float3 d = hash3(k * 4.7) * 2 - 1; V = float3(d.xy * 34, 16 + 52 * r2.y); P = float3(0, R * 0.975, 0.3) + V * t - float3(0, 0, 40 * t * t); V.z -= 80 * t; if (P.z < 0.05) P.z = 0.05; bright = 2; wide = 0.06; }
    else if (k < 480) {      /* embers: some rise out of the cracks, more rain down */
        if (BURST < 0.7 || COOL >= 1) return o; const bool rises = k % 3 == 0; const float life = rises ? 2.2 + 1.6 * r.x : 3.2 + 2.4 * r.x, x = BURST / life + r.y, t = frac(x) * life; if (BURST - 0.7 < t) return o; u = t / life; const float3 g = hash3(floor(x) * 9.1 + k); const float a = g.x * TAU, sway = sin(eye.w * (1.3 + r.z) + k * 2.0); 
        if (rises) { const float2 b = where_drawn(g.y * 4.99) * R; V = float3(2.5 + 2 * sway, 2 * cos(eye.w * 1.7 + k), 7 + 6 * r2.x); P = float3(b, 0.2) + V * t; } else { V = float3(3 + 2.5 * sway, 2.5 * cos(eye.w * 1.1 + k * 2.0), -(7 + 6 * r2.x)); P = float3(float2(cos(a), sin(a)) * R * 1.9 * sqrt(g.y), 22 + 36 * g.z) + V * t; if (P.z < 0.05) return o; }
        bright = 2.6 * ss(8.9, 5.0, SINCE) * (0.60 + 0.40 * sin(eye.w * (6 + 6 * r.z) + k)); wide = 0.11; stretch = 0; most = 0.0016; }
    else {      /* ash: grey flakes that tumble down slowly in the light of the day */
        if (BURST < 0.9 || COOL >= 1) return o; const float life = 5 + 2 * r.x, x = BURST / life + r.y, t = frac(x) * life; if (BURST - 0.9 < t) return o; u = t / life; const float3 g = hash3(floor(x) * 6.7 + k); const float a = g.x * TAU; V = float3(2.5 + 4 * sin(eye.w * 1.9 + k), 4 * cos(eye.w * 1.6 + k * 2.0), -(4 + 3 * r2.x)); P = float3(float2(cos(a), sin(a)) * R * 1.8 * sqrt(g.y), 20 + 18 * g.z) + V * t; if (P.z < 0.05) return o; wide = 0.11; stretch = 0.004; most = 0.0016; ash = (0.35 + 0.65 * abs(sin(eye.w * (3 + 4 * r.z) + k))) * ss(8.9, 7.0, SINCE); }
    P = at.xyz + abroad(P); V = abroad(V); const float3 e = P - eye.xyz; const float away = length(e), px = pixel_at(away), own_ = 0.35 + 1.3 * hash(k * 1.9 + 0.3), w = clamp(wide * own_ * 0.6, px * 0.75, max(px * 0.8, px * pic.y * most)); const float3 way_ = V * stretch * (0.6 + 0.8 * own_); const float al = min(length(way_), px * pic.y * long_), pad = w * 2.7; const float3 dir = length(way_) > 1e-4 ? unit(way_) : float3(0, 0, 1), side = unit(cross(dir, e));
    const float x = lerp(-pad, al + pad, q.x); P += dir * (x - al) + side * q.y * pad; o.p = on_screen(P); o.u = float2(x, q.y * pad) / w; o.l = float2(al / w, 0); o.w = away; o.c = ramp(1 - 0.60 * u) * 1.5 * bright * ss(1, 0.7, u) * min(1, wide * own_ / w + 0.12) * ss(12, 26, away) * (0.6 + 0.8 * hash(floor(eye.w * 30) + k)); if (ash >= 0) o.c = (sunc.rgb * 0.22 + up.rgb * 0.25) * ash * min(1, wide * own_ / w + 0.12) * ss(8, 20, away); return o;
}
/* a rounded head, light that falls off softly to both sides and to the tail, a core hotter than its rim; what is slow is a round point */
float3 streak(float2 u, float len, float3 c) { const float x = u.x - clamp(u.x, 0, len), d = x * x + u.y * u.y, tail = lerp(1, pow(saturate(u.x / max(len, 1e-3)), 1.7), ss(1.5, 6, len)), core = exp(-d * 1.5), rim = max(exp(-d * 0.42) - 0.047, 0); return (lerp(c, dot(c, LUM) * float3(1.5, 1.35, 1.05), 0.55) * core * 1.25 + c * rim * 0.45) * tail; }
float4 raw_spark(Spark i) { const float behind = length(far_at(i.p.xy)) * share(D0.Load(int3(i.p.xy, 0))); return float4(streak(i.u, i.l.x, i.c) * step(i.w - 0.3, behind), 0); }
/* the shell: a white-hot drop with a torn tail of flame that climbs out of the barrel, and comes down again where the star begins, a trail behind it that gets thinner upwards; the fuses' ends, small and crackling. l.x: what it is: 0 a trail, 1 the trail from above, 2 a round light, 3 a drop, 4 a fuse */
Spark vs_trail(uint i : SV_VertexID)
{
    Spark o; o.p = float4(0, 0, -2, 1); o.u = 0; o.c = 0; o.w = 0; o.l = 0; const uint n = i / 6; const float2 q = QUAD[i % 6]; if (SHELL <= 0 || SHELL > 1.75) return o; const bool shot = dot(from.xyz, from.xyz) > 0; const float3 first = at.xyz + abroad(float3(0, R * 0.975, 0)), dir = unit(float3(-30, -18, -300)); const float fall = saturate((SHELL - 0.50) / 0.20); const bool falls = SHELL >= 0.50 && SHELL < 0.70;
    if (n == 32 || n == 33) {      /* the drop, on its way up, on its way down */
        const bool up_ = n == 32; if (up_ ? (!shot || SHELL > 0.75) : !falls) return o; const float3 P0 = up_ ? from.xyz + float3(0, 0, climbed(SHELL)) : first - dir * 300 * (1 - fall), T_ = up_ ? float3(0, 0, 1) : dir; const float3 e = P0 - eye.xyz; const float away = length(e), px = pixel_at(away), w = max(up_ ? 1.5 : 2.0, px * 3), len = w * 8; const float3 P = P0 + T_ * (w - q.x * (len + w)) + unit(cross(T_, e)) * q.y * w; o.p = on_screen(P); o.u = q; o.w = away - 1; o.l = float2(3, 0); o.c = 1.35 * (up_ ? ss(0.75, 0.45, SHELL) : 1) * ss(2, 12, away); return o; }
    if (n >= 34) {
        float3 P = 0; float w = 1, b = 0, h = 1, sort = 2; if (n == 34) { const float t = SHELL - 0.70; if (t < 0 || t > 0.45) return o; P = first + Z.xyz * 2; w = 8 + 22 * t; b = 2.2 * exp(-t * 9); h = 1 - t; } else if (n < 37) { if (DRAWN <= 0 || DRAWN >= 1 || BURST > 0 || (n == 36 && (CLOSES <= 0 || FUSE < 5))) return o; P = at.xyz + abroad(float3(fuse_at(n - 35) * R, 0.45)); w = 3.4; b = ss(1, 0.94, DRAWN) * (0.8 + 0.4 * FLICK); sort = 4; } else { if (!falls && (!shot || SHELL > 0.5)) return o; P = falls ? first - dir * 300 * (1 - fall) : from.xyz + float3(0, 0, climbed(SHELL)); w = 5; b = 0.45; }
        const float3 e = P - eye.xyz; const float away = length(e), px = pixel_at(away); w = max(w, px * 7); const float3 s = unit(cross(e, float3(0, 0, 1))), v = cross(s, e / max(away, 1e-3)); const float2 g = float2(q.x * 2 - 1, q.y); P += (s * g.x + v * g.y) * w; o.p = on_screen(P); o.u = g; o.w = away - 2; o.l = float2(sort, w); o.c = sort > 3 ? b * ss(2, 9, away) : ramp(h) * b * ss(2, 12, away); return o;
    }
    const bool down = n >= 24; const float s = ((down ? n - 24 : n) + q.x) / (down ? 8.0 : 24.0); float3 P, T_; float age, w; if (!down) { if (!shot) return o; const float z = min(150 * s, climbed(SHELL)); age = max(SHELL - when_at(z), 0); P = rope(z, age * 0.6, 0.5); T_ = unit(rope(z + 1, age * 0.6, 0.5) - P); w = 0.38 + 0.5 * saturate(age * 2); } else { if (SHELL < 0.5) return o; const float s1 = s * fall; P = first - dir * 300 * (1 - s1); T_ = dir; age = max(SHELL - 0.50 - 0.20 * s1, 0); w = 0.35 + 1.25 * s1 * s1; }
    const float3 e = P - eye.xyz; const float away = length(e), px = pixel_at(away); w = max(w, px * 1.6); const float3 side = unit(cross(T_, e)); P += side * q.y * w; o.p = on_screen(P); o.u = float2(s, q.y); o.w = away - 0.8; o.l = float2(down ? 1 : 0, 0); o.c = lerp(ramp(1) * 1.5, ramp(0.60), saturate(age * (down ? 6 : 4))) * exp(-age * (down ? 7 : 6.5)) * ss(2, 9, away) * (down ? 0.25 + 0.75 * s : 1); return o;
}
float3 drop(float2 u)      /* u.x: 0 its head .. 1 the end of its tail */
{
    const float x = u.x * 9 / 8, n = N.SampleLevel(wr, float3(x * 0.9 - eye.w * 7, u.y * 0.35, eye.w * 1.7), 0).r, n1 = N.SampleLevel(wr, float3(x * 2.3 - eye.w * 13, u.y * 0.9, eye.w * 3.1), 0).g, wide = 0.80 * sqrt(saturate(x / 0.10)) * pow(saturate(1 - x), 0.75), tear = (n * 0.6 + n1 * 0.4 - 0.5) * 2.4 * ss(0.12, 0.8, x), e = 1 - (abs(u.y + 0.35 * (n - 0.5) * ss(0.2, 1, x)) - 0.10 * tear) / max(wide, 0.03) + tear * 0.5; const float d = ss(0.0, 0.45, e); return ramp(saturate(1.12 - 0.85 * x - 0.35 * (1 - d) + 0.3 * tear)) * d * (1.5 - x);
}
float3 crackle(float2 u, float w, float px)      /* a fuse's end: a white core of half a foot, ten sparks that are others all the time */
{
    const float2 p = u * w; const float r2 = dot(p, p), beat = floor(eye.w * 26); float s = 0; [loop] for (int i = 0; i < 10; i++) { const float3 h = hash3(i * 7.3 + beat * 1.37); const float a = (i + h.x) * 0.62831853, l = 0.6 + 2.5 * h.y * h.y; const float2 d = float2(cos(a), sin(a)); const float t = clamp(dot(p, d), 0, l), k = length(p - d * t) / (0.035 + 0.8 * px); s += exp(-k * k) * (1 - t / l) * (0.4 + 0.9 * h.z); }
    return ramp(1) * (2.2 * exp(-r2 * 11) + 0.16 * exp(-r2 * 0.9)) + ramp(0.92) * s * 1.1;
}
float4 raw_trail(Spark i)
{
    const float behind = length(far_at(i.p.xy)) * share(D0.Load(int3(i.p.xy, 0))), sort = i.l.x; float3 o = 0;
    if (sort > 3.5) o = crackle(i.u, i.l.y, pixel_at(i.w)) * ss(1, 0.8, length(i.u)) * saturate((behind - i.w) * 0.8);
    else if (sort > 2.5) o = drop(i.u) * saturate((behind - i.w) * 0.6);
    else if (sort > 1.5) { const float r2 = dot(i.u, i.u), g = saturate(1 - r2); o = (exp(-r2 * 26) * (i.l.y > 5.5 ? 2.6 : 0.8) + 0.30 * g * g * g) * saturate((behind - i.w) * 0.35); }
    else { const float n = N.SampleLevel(wr, float3(i.u.x * 9, i.u.y * 0.12, eye.w * 0.9), 0).r, v = i.u.y * (sort > 0.5 ? 1 + 2.2 * (n - 0.35) * (1.2 - i.u.x) : 1), y = max(1 - v * v, 0); o = y * y * (sort > 0.5 ? 0.55 + 1.3 * n : 0.10 + 2.6 * ss(0.36, 0.70, n)) * step(i.w - 0.3, behind); }
    return float4(o * i.c, 0);
}
/* for upscalers: where something is drawn that no motion is known of, 0..1 */
float4 ps_cover(Flat a) : SV_Target { return saturate(raw_over(a).a * 1.3); }
float4 ps_cover_stone(Body i) : SV_Target { return i.p.z <= D0.Load(int3(i.p.xy, 0)) + 2e-6 ? 0.85 : 0; }
/* ================================================================== what leaves for the scene: nothing that is not a number, nothing without end (rsx_skull.hlsl says why) */
float4 fit(float4 c) { const uint4 b = asuint(c) & 0x7FFFFFFFu; return clamp(float4(b.x < 0x7F800000u ? c.x : 0, b.y < 0x7F800000u ? c.y : 0, b.z < 0x7F800000u ? c.z : 0, b.w < 0x7F800000u ? c.w : 0), 0, 8000); }      /* never below nothing either: the glow makes black squares as large as the screen out of one such point */
float2 fit(float2 z) { const uint2 b = asuint(z) & 0x7FFFFFFFu; return clamp(float2(b.x < 0x7F800000u ? z.x : 0, b.y < 0x7F800000u ? z.y : 0), -65000, 65000); }
Out fit(Out o) { o.c = fit(o.c); o.c.a = saturate(o.c.a); o.z = fit(o.z); return o; }
Lay fit(Lay o) { o.c = fit(o.c); o.k = min(fit(o.k), 100); return o; }
Lay ps_ground(Flat a) { return fit(raw_ground(a)); }
float4 ps_stone(Body i) : SV_Target { return fit(raw_stone(i)); }
Out ps_empty(Flat a) { return fit(raw_empty(a)); }
Out ps_rise(Flat a) { return fit(raw_rise(a)); }
Out ps_pillar(Flat a) { return fit(raw_pillar(a)); }
Out ps_puff(Puff i) { return fit(raw_puff(i)); }
float4 ps_soft(Flat a) : SV_Target { return fit(raw_soft(a)); }
float4 ps_over(Flat a) : SV_Target { return fit(raw_over(a)); }
float4 ps_spark(Spark i) : SV_Target { return fit(raw_spark(i)); }
float4 ps_trail(Spark i) : SV_Target { return fit(raw_trail(i)); }
