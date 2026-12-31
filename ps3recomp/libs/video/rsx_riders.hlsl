// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The four horsemen of Minion's first special (rsx_riders.h): horses of bones and their riders, their fire, the tank's muzzle fire, their end, the prints of their hoofs, their light. World in feet, z up; light as the scene of the title has it, before exposure and tone curve. rsx_riders_hlsl.h is made from this file by tools/hlsl_text.py. */
cbuffer S : register(b0) {
    float4 eye;       /* w: a clock, seconds */
    float4 r0, rx, ry;/* the far point behind pixel p of the scene, seen from the eye: r0 + rx * p.x + ry * p.y; 1 / (z * r0.w + rx.w) = the share of the far distance that depth z stands for; ry.w: how far along the ground the car stands that this view follows, 0: not said */
    float4 pic, part; /* the scene: w h; z: how many of its pixels, across and down, one of the small picture stands for; w: the number of the picture; the part of that picture that is drawn: x0 y0 x1 y1 */
    float4 view;      /* the player's part of the scene: x0 y0 x1 y1 */
    float4 vp0, vp1, vp2, vp3;      /* world to clip, row vectors */
    float4 sun;       /* towards it; w: its share of the light on level ground */
    float4 sunc, up, dn;            /* sunlight, light from above, from below; dn.w: how far away the last of what is in the small picture is */
    float4 at, X, Y, Z, move, more, tank, disp;      /* rsx_riders_params.h; of a rider tank.x: to which side what is loose on him streams */
    float4 cap[40], bone[120];
};
#define LIGHTS 48
#define PRINTS 240
cbuffer H : register(b1) { float4 count; float4 light[LIGHTS * 2]; float4 prints[PRINTS * 3]; };
Texture3D<float4> N : register(t0);      /* r billows, g cells, b fine and a broad waves (storm_noise) */
Texture2D<float> D0 : register(t1);      /* the title's depth */
Texture2D<float4> C : register(t2);      /* the small picture: light and cover */
Texture2D<float2> D : register(t3);      /* how far away the surface behind it is, and how far what is drawn there */
ByteAddressBuffer VB : register(t4);     /* the points of the horsemen: rsx_riders_mesh.h */
SamplerState wr : register(s0);
SamplerState cl : register(s1);
static const float TAU = 6.2831853;
static const float3 LUM = float3(0.3, 0.6, 0.1);
#define WHO X.w
#define AGE Y.w
#define GONE Z.w
#define SEED move.w
#define KIND more.x
#define FIRE more.y
#define STRONG more.z
#define SIZE at.w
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
/* The fire of each of the four, from what just glows (0) to its hottest (1): white and gold, blood, coal with orange edges, pale green. */
float3 ramp(float h, float who)
{
    float3 a, b, c, d; if (who < 0.5) { a = float3(0.62, 0.250, 0.045); b = float3(2.20, 1.330, 0.420); c = float3(3.40, 2.650, 1.350); d = float3(5.00, 4.500, 3.300); }
    else if (who < 1.5) { a = float3(0.26, 0.003, 0.002); b = float3(1.35, 0.022, 0.012); c = float3(3.10, 0.100, 0.045); d = float3(5.60, 0.900, 0.340); }
    else if (who < 2.5) { a = float3(0.24, 0.018, 0.002); b = float3(1.40, 0.210, 0.014); c = float3(2.90, 0.800, 0.085); d = float3(5.00, 2.500, 0.600); }
    else { a = float3(0.012, 0.085, 0.040); b = float3(0.140, 0.720, 0.360); c = float3(0.900, 2.500, 1.550); d = float3(3.300, 4.900, 4.000); }
    return (h < 0.4 ? lerp(a, b, saturate(h / 0.4)) * saturate(h * 6) : h < 0.72 ? lerp(b, c, (h - 0.4) / 0.32) : lerp(c, d, saturate((h - 0.72) / 0.28))) * disp.rgb;
}
/* white fire is lost before a sunlit road: by day his flames are a deeper gold, his bones stay the brightest */
float3 gold(float who) { return who < 0.5 ? lerp(float3(1, 1, 1), float3(0.92, 0.70, 0.38), ss(0.5, 1.7, dot(sunc.rgb, LUM))) : float3(1, 1, 1); }
static const float2 QUAD[6] = { float2(0, -1), float2(0, 1), float2(1, -1), float2(1, -1), float2(0, 1), float2(1, 1) };
struct Flat { float4 p : SV_Position; };
Flat vs(uint i : SV_VertexID) { Flat o; o.p = float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); return o; }

/* ================================================================== the horsemen themselves */
struct Bone { float4 p : SV_Position; float3 w : W; float3 n : N; float3 q : Q; float3 l : L; float2 k : K; nointerpolation float2 m : M; };      /* where, its normal, the place on his body and on its bone; k: how open it is, how loose; m: what it is made of, which bone */
float s16(uint v) { return (float)((int)(v << 16) >> 16) / 32767.0; }
float s8(uint v) { return (float)((int)(v << 24) >> 24) / 127.0; }
float3 waves(float3 q, float loose)      /* the cloak in the wind: long waves that run backwards, a lash at its hem */
{
    const float t = eye.w * 15 + SEED * 40, a = loose * loose; return float3(0.30 * sin(q.y * 1.15 + t + q.x * 0.9) + 0.13 * sin(q.y * 2.9 + t * 2.1 - q.x * 1.7), 0, 0.42 * sin(q.y * 1.35 + t * 1.13 + 1.3 + q.x * 0.6) + 0.17 * sin(q.y * 3.3 + t * 2.3 + q.x * 2.1)) * a * float3(0.9, 1, 1) + float3(0, 0, 0.12 * loose);
}
Bone vs_horse(uint i : SV_VertexID)
{
    Bone o; const uint4 d = VB.Load4(i * 16); const float3 p = float3(s16(d.x), s16(d.x >> 16), s16(d.y)) * 8, n = float3(s8(d.z), s8(d.z >> 8), s8(d.z >> 16)); const uint b = (d.y >> 16 & 255) * 3; const float loose = (d.w & 255) / 255.0;
    float3 q = float3(dot(bone[b].xyz, p) + bone[b].w, dot(bone[b + 1].xyz, p) + bone[b + 1].w, dot(bone[b + 2].xyz, p) + bone[b + 2].w); const float3 m = float3(dot(bone[b].xyz, n), dot(bone[b + 1].xyz, n), dot(bone[b + 2].xyz, n)); if (loose > 0) {
        /* however he sits and turns: it streams back and down, never up nor to the side like a wing, so that croup, tail and hind legs are free */
        if ((uint)(d.y >> 24) == 1) { const float3 pv = float3(bone[b].w, bone[b + 1].w, bone[b + 2].w); q = lerp(q, pv + float3(p.x * 0.88 + tank.x * 1.6 * loose, p.y * 0.68, p.z * 0.92 - 1.5 * loose * loose), ss(0.0, 0.45, loose)); q += waves(q, loose) * 0.8; }
        else q += waves(q, loose) + float3(tank.x * 5.5, 0.6 * abs(tank.x), 0) * loose; }
    o.q = q; o.l = p; o.w = at.xyz + abroad(q) * SIZE; o.n = abroad(m); o.k = float2((d.z >> 24) / 255.0, loose); o.m = float2(d.y >> 24, b / 3); o.p = on_screen(o.w); return o;
}
#define M_BONE 0
#define M_CLOTH 1
#define M_STEEL 2
#define M_DARK 3
#define M_HOOF 4
#define M_EMBER 5
#define M_FACE 6
float ggx(float3 n, float3 v, float3 l, float r) { const float3 h = unit(v + l); const float a = r * r, nh = saturate(dot(n, h)), nv = saturate(dot(n, v)) + 1e-3, nl = saturate(dot(n, l)), d = nh * nh * (a * a - 1) + 1, k = a * 0.5; return a * a / (3.14159 * d * d) * nl / (4 * (nv * (1 - k) + k) * (nl * (1 - k) + k)) * (0.04 + 0.96 * pow(1 - saturate(dot(v, h)), 5)); }
float4 raw_horse(Bone i)
{
    const float3 e = eye.xyz - i.w; const float away = length(e); const float3 v = e / max(away, 1e-3); const float mat = i.m.x, who = WHO; const bool cloth = mat == M_CLOTH; float3 n = unit(i.n); if (i.k.y > 0) { n = unit(cross(ddx(i.w), ddy(i.w))); } if (dot(n, v) < 0 && cloth) n = -n;
    const float4 g = N.Sample(wr, i.l * 0.42 + i.m.y * 0.137), g1 = N.Sample(wr, i.l * 1.15 + i.m.y * 0.31), run = N.SampleLevel(wr, i.q * float3(0.16, 0.07, 0.16) + float3(0, eye.w * 0.9, -eye.w * 0.35) + SEED, 0);
    { const float3 b = abroad(g1.rgb - 0.5); n = unit(n + (b - dot(b, n) * n) * 0.45 * (1 - ss(30, 110, away))); }
    /* what has burst is eaten away */
    if (GONE > 0) clip(g.r * 0.6 + g1.g * 0.4 + 0.32 - GONE * 1.25); if (i.k.y > 0) { const float rag = ss(0.80, 1.02, i.k.y + (g.g - 0.45) * 0.55 + 0.10 * sin(i.l.x * 9)); clip(0.5 - rag); }
    const float ao = i.k.x, nv = saturate(dot(n, v)), lick = 0.70 + 0.60 * ss(0.30, 0.72, run.r), flick = 0.80 + 0.20 * FIRE, vein = pow(saturate(1 - abs(2 * g.b - 1)), 9) * ss(0.35, 0.6, g1.g);
    /* form first: his own fire stands behind and above him and in his chest; what looks away from both is dark */
    const float3 q = i.q; const float3 heart = abroad(float3(0, 0.4, 4.9) - q); const float form = 0.03 + 0.60 * pow(saturate(dot(n, unit(Z.xyz * 0.9 - Y.xyz * 0.45)) * 0.60 + 0.40), 1.6) + 0.42 * pow(saturate(dot(n, unit(v + Z.xyz * 0.5))), 2), inner = saturate(dot(n, unit(heart)) * 0.7 + 0.3) / (1 + dot(heart, heart) * 0.10);
    float3 o = 0, alb = 0; float heat = 0, gloss = 0.5;
    if (mat == M_EMBER) { heat = 1; o = ramp(1, who) * 1.7; }
    else if (mat == M_BONE || mat == M_FACE || mat == M_HOOF) {
        const float open_ = ss(0.12, 0.92, ao); if (mat == M_HOOF) { const float hot = ss(-0.45, -0.95, i.l.z); alb = 0.03; heat = 0.30 + 0.62 * hot * lick; }
        else if (who < 0.5) { alb = float3(0.62, 0.50, 0.30) * open_; heat = (0.16 + 0.56 * open_) * (0.72 + 0.40 * g.r) + 0.20 * vein; }
        else if (who < 1.5) { alb = float3(0.20, 0.035, 0.028) * open_; heat = 0.12 + 0.50 * open_ * (0.75 + 0.5 * g.r) + 0.40 * vein + 0.30 * inner; }
        else if (who < 2.5) { alb = float3(0.026, 0.024, 0.024) * open_; const float rib = i.m.y < 1.5 || i.m.y == 27 ? 1 : 0; heat = (0.12 + 0.60 * rib) * vein + 0.62 * pow(1 - nv, 3.2) + rib * (0.40 * inner + 0.26 * lick * (1 - open_)); }
        else { alb = float3(0.55, 0.62, 0.55) * open_; heat = (0.12 + 0.60 * open_) * (0.72 + 0.40 * g.r) + 0.22 * vein; }
        if (mat == M_FACE) heat = heat * 0.92 + 0.05; gloss = 0.45; const float crack = ss(0.10, 0.02, abs(g1.g - 0.47)) * ss(0.45, 0.60, g.r); heat = lerp(heat, heat * 0.45, crack * (who < 0.5 || who > 2.5 ? 1 : 0)); const bool war = who > 0.5 && who < 1.5; o = (war ? lerp(ramp(saturate(heat), who), float3(3.10, 0.85, 0.34) * disp.rgb * heat * 1.25, 0.80 * open_) : ramp(saturate(heat), who)) * form * (who > 1.5 && who < 2.5 ? 1.30 : who > 2.5 ? 0.92 : war ? 1.05 : 0.82) * lerp(1, lick, 0.5) * flick * (0.35 + 0.65 * open_);
    }
    else if (cloth) {
        const float hem = i.k.y > 0 ? ss(0.55, 0.98, i.k.y + (g.g - 0.45) * 0.55 + 0.10 * sin(i.l.x * 9)) : 0; alb = (who < 0.5 ? float3(0.16, 0.095, 0.035) : who < 1.5 ? float3(0.040, 0.004, 0.005) : who < 2.5 ? float3(0.012, 0.011, 0.011) : float3(0.020, 0.032, 0.026)) * (0.4 + 0.6 * ao); gloss = 0.65;
        const float fold = pow(saturate(1 - nv), 2.2); heat = who > 1.5 && who < 2.5 ? 0.95 * hem * hem * hem * lick + 0.30 * vein * hem * hem : 0.85 * hem * hem * lick + 0.50 * vein * (0.15 + hem) + 0.16 * fold + 0.03 + 0.16 * inner; o = ramp(saturate(heat), who) * (0.35 + 0.65 * form) * flick * (who > 0.5 && who < 1.5 ? 0.34 : 1);
    }
    else {      /* iron: glowing where it is thin, black where it is thick */
        const float edge = ss(0.55, 0.98, ao); alb = 0.05; gloss = 0.28; heat = 0.10 + 0.52 * edge * lick + 0.40 * vein + 0.25 * pow(1 - nv, 2); if (i.m.y >= 37) heat += 0.22; if (who < 0.5) heat += 0.16; o = ramp(saturate(heat), who) * (0.45 + 0.55 * form) * flick;
    }
    const float3 S = sunc.rgb * saturate(dot(n, sun.xyz)); o += alb * (S * 0.55 + lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5) * ao) + sunc.rgb * ggx(n, v, sun.xyz, gloss) * 0.35 * ao + ramp(0.62, who) * (ggx(n, v, unit(Z.xyz - Y.xyz * 0.8), gloss) * 0.55 + 0.30 * pow(1 - nv, 4)) * flick * ao;
    return float4(o, 1);
}

/* ================================================================== fire, in a small picture first */
struct Out { float4 c : SV_Target0; float2 z : SV_Target1; };
static const float BAYER[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
float jitter(float2 p) { const int2 i = (int2)p & 3; return frac((BAYER[i.y * 4 + i.x] + 0.5) / 16 + pic.w * 0.618034); }      /* another place in each picture */
Out raw_empty(Flat a) { Out o; o.c = 0; const float2 p = a.p.xy * pic.z; o.z = length(far_at(p)) * share(D0.Load(int3(min(p, pic.xy - 1), 0))); return o; }
/* the stretch of a ray that lies in a box of his own feet; x > y: none */
float2 inside(float3 e, float3 v, float3 lo, float3 hi) { const float3 b = float3(abs(v.x) < 1e-5 ? 1e-5 : v.x, abs(v.y) < 1e-5 ? 1e-5 : v.y, abs(v.z) < 1e-5 ? 1e-5 : v.z), a0 = (lo - e) / b, a1 = (hi - e) / b, m = min(a0, a1), M = max(a0, a1); return float2(max(m.x, max(m.y, m.z)), min(M.x, min(M.y, M.z))); }
/* the stretch of a ray in a ball round its middle (w: how large), and in a pipe round the axis y; x > y: none */
float2 in_ball(float3 e, float3 v, float r) { const float a = max(dot(v, v), 1e-6), b = dot(e, v), c = dot(e, e) - r * r, d = b * b - a * c; const float s = sqrt(max(d, 0)); return d > 0 && r > 0 ? float2(-b - s, s - b) / a : float2(1e9, -1e9); }
float2 in_pipe(float3 e, float3 v, float r, float lo, float hi) { const float a = max(dot(v.xz, v.xz), 1e-6), b = dot(e.xz, v.xz), c = dot(e.xz, e.xz) - r * r, d = b * b - a * c; const float s = sqrt(max(d, 0)), g = abs(v.y) < 1e-5 ? 1e-5 : v.y, y0 = (lo - e.y) / g, y1 = (hi - e.y) / g; return d > 0 && r > 0 ? float2(max((-b - s) / a, min(y0, y1)), min((s - b) / a, max(y0, y1))) : float2(1e9, -1e9); }
float2 both(float2 a, float2 b) { return a.x >= a.y ? b : b.x >= b.y ? a : float2(min(a.x, b.x), max(a.y, b.y)); }
/* Every rod that burns sheds its flames backwards and a little up. How much burns at q, and how far along its flame (0 at the bone .. 1 at its tip) */
#define CAPS 20
static float3 AHEAD;      /* against the way the flames go: set by raw_flames */
/* which rods a ray comes near at all: for each the stretch from its middle to the tip of its flames, as thick as the rod is long */
uint rods(float3 e, float3 v)
{
    uint o = 0; [loop] for (int i = 0; i < CAPS; i++) { const float4 A = cap[i * 2], B = cap[i * 2 + 1]; if (A.z < -50) continue; const float3 m = (A.xyz + B.xyz) * 0.5, w = e - m; const float r = length(B.xyz - A.xyz) * 0.5 + A.w * 2.1 + 0.55, l = B.w * 1.2; const float b = -dot(v, AHEAD), d = dot(v, w), f = -dot(AHEAD, w), den = max(1 - b * b, 1e-4); const float s = clamp((f - b * d) / den, -r * 0.3, l); const float t = max(s * b - d, 0); const float3 x = w + v * t + AHEAD * s; if (dot(x, x) < r * r) o |= 1u << i; } return o;
}
float2 fuel(float3 q, uint mask)
{
    float best = -9, tip = 1; [loop] while (mask) { const uint i = firstbitlow(mask); mask &= mask - 1;
        const float4 A = cap[i * 2], B = cap[i * 2 + 1]; const float3 u = B.xyz - A.xyz, w0 = q - A.xyz; const float c = max(dot(u, u), 1e-4), b = dot(AHEAD, u), d = dot(AHEAD, w0), e = dot(u, w0), den = max(c - b * b, 1e-4); float t = saturate((e - b * d) / den); float s = dot(A.xyz + u * t - q, AHEAD); if (s < 0) { s = 0; t = saturate(e / c); }
        const float k = s / B.w; if (k > 1.2) continue; const float r = A.w * (1 + 1.3 * sqrt(saturate(k)) - 1.2 * k * k) + 0.06, x = 1 - length(q + AHEAD * s - A.xyz - u * t) / r - 0.75 * k; if (x > best) { best = x; tip = k; }
    } return float2(best, tip);
}
Out raw_flames(Flat a)
{
    Out o; o.c = 0; const float2 p = a.p.xy * pic.z; const float3 far_ = far_at(p); const float len = length(far_); const float3 v = far_ / len; const float end = len * share(D0.Load(int3(min(p, pic.xy - 1), 0))); o.z = end; const float S = SIZE; AHEAD = unit(float3(-tank.x * 0.5, 0.985, -0.172)); if (S < 0.05) return o;
    const float3 eo = own(eye.xyz - at.xyz) / S, vo = own(v); const float2 r = inside(eo, vo, float3(-2.9 + min(tank.x, 0) * 7, -14.5, -0.1), float3(2.9 + max(tank.x, 0) * 7, 8.2, 13.8)); const float t0 = max(r.x, 0.5 / S), t1 = min(r.y, end / S); if (t1 <= t0) return o; const float dt = max((t1 - t0) / 34, 0.23), j = jitter(a.p.xy), now = eye.w, who = WHO; float T = 1, near_ = end; float3 L = 0; const float left = 1 - GONE;
    const float3 qe = eo + vo * end / S; const bool body = all(qe > float3(-1.9, -6.5, 0.25)) && all(qe < float3(1.9, 6.6, 12.5)) && fuel(qe, 0xFFFFFu).x > -3.0; const uint near_rods = rods(eo, vo); if (!near_rods && !(length(cross(float3(0, 0.55, 4.75) - eo, vo)) < 1.9)) return o; const float along_eye = ss(0.55, 0.97, dot(vo, AHEAD)); float t = t0 + dt * j; const bool coal = who > 1.5 && who < 2.5;
    [loop] for (int i = 0; i < 34; i++) {
        if (t > t1 || T < 0.06) break; const float3 q = eo + vo * t; const float2 f = fuel(q, near_rods); 
        /* the heart: the shell he rides burns in his chest, one sees it through his ribs */
        const float3 h = (q - float3(0, 0.55, 4.75)) / float3(0.60, 1.45, 0.95); const float heart = 1 - length(h);
        if (f.x < -1.6 && heart < -0.6) { t += dt * 1.7; continue; }
        /* streaks: the noise is drawn out along the way the flames go and is carried off with them, the fine of it bent by the coarse; the further from the bone the more they lash */
        const float al = dot(q, AHEAD), k = saturate(f.y); const float3 across = q - AHEAD * al; const float4 n0 = N.SampleLevel(wr, across * 0.15 + AHEAD * (al * 0.055 + now * 1.3) + SEED * 7, 0); const float3 w = (n0.gbr - 0.5) * (0.16 + 0.50 * k); const float4 n1 = N.SampleLevel(wr, across * 0.36 + AHEAD * (al * 0.105 + now * 2.9) + w, 0), n2 = N.SampleLevel(wr, across * 0.95 + AHEAD * (al * 0.30 + now * 7.0) + w * 2.0 + (n1.gbr - 0.5) * 0.25, 0);
        const float n = saturate(((n0.r * 0.30 + n1.r * 0.42 + n2.g * 0.28) - 0.30) * 2.4), sheet = pow(saturate(1 - abs(2 * n1.b - 1) * 1.25), 1.6), bodyf = f.x * (1 - 0.35 * k) + (n - 0.62) * (0.9 + 1.9 * k) + 0.20 * sheet; float d = ss(0.02, 0.26, bodyf) * (0.35 + 1.0 * n) * ss(1.12, 0.70, f.y), hot = saturate(0.46 - 0.42 * k + 0.95 * (n - 0.55) + 0.18 * saturate(bodyf) + 0.38 * sheet * (1 - 0.7 * k));
        d *= 1 - along_eye * (0.60 + 0.35 * ss(0.15, 0.6, k)); hot = lerp(hot, hot * (coal ? 0.95 : who > 0.5 && who < 1.5 ? 0.80 : 0.62), along_eye); if (body) d *= lerp(0.02, 1, ss(0.2, 3.0 + 9 * along_eye, t1 - t));      /* before his bones it is thin: they are what one has to see */
        const float hd = ss(0.0, 0.45, heart + (n1.r - 0.5) * 0.7), g = hd * 1.3; hot = lerp(hot * (who < 0.5 || who > 2.5 ? 0.80 : 0.92), saturate(0.66 + 0.4 * heart + 0.3 * (n2.r - 0.5)), saturate(g / max(g + d, 1e-3))); const float all_ = (d + g) * left; if (all_ < 0.004) { t += dt; continue; }
        float3 col = ramp(hot, who) * gold(who) * (0.30 + 0.75 * n) * (0.80 - 0.22 * along_eye); float dens = all_ * 1.10;
        if (coal) { const float rim = saturate(ss(0.02, 0.20, d) * ss(0.95, 0.35, d) + g), lit = saturate(0.5 + 0.5 * dot(unit(across), sun.xyz)); col = lerp(float3(0.020, 0.018, 0.018) * (up.rgb + sunc.rgb * 0.5 * lit + disp.w * 0.15), ramp(saturate(hot + 0.05), who) * 1.2, saturate(g + ss(0.60, 0.80, n1.b) * rim * ss(0.75, 0.10, k) * 0.9)); dens *= 2.8; }
        const float a_ = 1 - exp(-dens * dt); L += T * a_ * col; if (d + g > 0.30) near_ = min(near_, t * S); T *= 1 - a_; t += dt;
    }
    o.c = float4(L * (0.75 + 0.25 * FIRE), (1 - T) * (coal ? 0.96 : 0.90)); o.z = float2(end, near_); return o;
}
/* ---- the muzzle: a ball, a tongue ahead, flames out of the sides of the brake, a ring of smoke that rolls forward */
float3 lit_smoke(float3 n, float3 base) { return base * (sunc.rgb * (0.10 + 0.55 * saturate(dot(n, sun.xyz) * 0.6 + 0.4)) + lerp(dn.rgb, up.rgb, 0.5 + 0.5 * n.z)); }
Out raw_muzzle(Flat a)
{
    Out o; o.c = 0; const float2 p = a.p.xy * pic.z; const float3 far_ = far_at(p); const float len = length(far_); const float3 v = far_ / len; const float end = len * share(D0.Load(int3(min(p, pic.xy - 1), 0))); o.z = end; const float S = SIZE, t = AGE, who = WHO; if (t > 0.78) return o;
    const float3 eo = own(eye.xyz - at.xyz) / S, vo = own(v); const float go = 5 + 19 * (1 - exp(-3.2 * t)), tilt = 6.28 * SEED, tx = 0.50 * cos(tilt), tz = 0.50 * sin(tilt); const float2 r = inside(eo, vo, float3(-9.5, -3, -7.5), float3(9.5, max(go + 8, 13), 7.5)); const float t0 = max(r.x, 0.6 / S), t1 = min(r.y, end / S); if (t1 <= t0) return o;
    const float dt = max((t1 - t0) / 25, 0.24), j = jitter(a.p.xy), now = eye.w; float T = 1, near_ = end; float3 L = 0; const float along = ss(0.70, 0.96, abs(vo.y)); const float cool = exp(-t * 8.5), Rb = 4.4 * (1 - exp(-20 * t)) + 1.6 * t, by = 2.6 + 4.5 * (1 - exp(-7 * t)); const float Rr0 = 1.6 + 4.6 * (1 - exp(-2.4 * t)), rr = 0.65 + 1.25 * (1 - exp(-2.2 * t)), age = ss(0.82, 0.30, t), torn = ss(0.24, 0.62, t), flat_ = 0.35 + 0.65 * abs(vo.y);
    float2 on = float2(t0, t1); if (t > 0.21) { const float2 c = in_ball((eo - float3(0, by, 0)) / float3(1, 1.3, 1), vo / float3(1, 1.3, 1), Rb * 1.75 + 0.6); const float w0 = Rr0 * 1.21 + rr * 1.8, y0 = 0.5 * w0 + 0.7 + rr * 1.8; on = both(c, in_pipe(eo, vo, w0, go - y0, go + y0)); on = float2(max(on.x, t0), min(on.y, t1)); if (on.x >= on.y) return o; }      /* the ball and the ring: outside of them no step is taken */
    [loop] for (int i = (int)max((on.x - t0) / dt - j, 0); i < 25; i++) {
        const float s = t0 + (i + j) * dt; if (s > on.y || T < 0.06) break; const float3 q = eo + vo * s; const float phi = atan2(q.z, q.x), Rr = Rr0 * (1 + 0.13 * sin(2 * phi + SEED * 20) + 0.08 * sin(3 * phi + SEED * 47 + t * 3)), go1 = go + tx * q.x + tz * q.z + 0.7 * sin(phi * 2 + SEED * 31) * saturate(t * 3); { const float r1 = length(q.xz), x1 = abs(q.x); if (length((q - float3(0, by, 0)) / float3(1, 1.3, 1)) > Rb * 1.75 + 0.6 && length(float2(r1 - Rr, q.y - go1)) > rr * 1.8 && (t > 0.21 || (r1 > 3 + 0.2 * q.y && length(float2(q.y + 0.6 + 0.3 * x1, q.z)) > 1.6 + 0.4 * x1))) continue; } const float4 n0 = N.SampleLevel(wr, q * 0.085 + float3(0, -t * 0.55, 0) + SEED * 9, 0), n1 = N.SampleLevel(wr, q * 0.24 + (n0.gbr - 0.5) * 0.25 - float3(0, t * 1.4, 0), 0), n2 = N.SampleLevel(wr, q * 0.62 + (n1.brg - 0.5) * 0.25 - float3(0, t * 2.2, 0), 0); const float n = n0.r * 0.42 + n1.r * 0.36 + n2.g * 0.22;
        const float3 b = (q - float3(0, by, 0)) / float3(1, 1.30, 1); const float ball = 1 - length(b) / max(Rb, 0.1); const float rad = length(q.xz), tongue = 1 - rad / (0.7 + 0.16 * q.y) - saturate(q.y / (15 * (1 - exp(-24 * t)) + 0.1)) * 0.9 - 6 * saturate(-q.y) - ss(0.05, 0.22, t) * 1.5;
        const float ax = abs(q.x), side = 1 - length(float2(q.y + 0.6 + 0.30 * ax, q.z)) / (0.45 + 0.17 * ax) - ax / (9.0 * (1 - exp(-26 * t)) + 0.1) * 0.85 - ss(0.06, 0.24, t) * 1.6 - (tank.w > 1.5 ? 9 : 0);
        const float fire_ = max(ball - ss(0.05, 0.34, t) * 1.5, max(tongue, side)) + (n - 0.5) * (1.1 + 2.0 * t), d = ss(0.0, 0.26, fire_); float hot = saturate((who < 0.5 || who > 2.5 ? 0.24 : 0.36) + 0.58 * fire_ + 1.1 * (n - 0.5) + 0.42 * cool - 0.8 * t);
        float3 tint = gold(who); if (who < 0.5) { const float heart = ss(0.060, 0.035, t) * ss(-0.15, 0.45, fire_); hot = max(heart, saturate((0.46 + 0.50 * max(ball, -0.2) - 3.4 * (n - 0.50) - 0.16 * b.z / max(Rb, 0.1)) * lerp(0.95, 0.50, ss(0.04, 0.32, t)))); tint = lerp(tint * float3(1, 0.80, 0.52), 1, heart); }      /* white for three pictures, then gold with dark amber folds, as his end */
        /* the smoke: the ring, turning inside out as it goes, and what the ball leaves */
        const float2 c = float2(rad - Rr, q.y - go1); const float w = atan2(c.y, c.x) + t * 9; const float3 ring_q = float3(rad * 0.02 + cos(w) * 0.20, atan2(q.x, q.z) * 0.55, sin(w) * 0.20); const float nr = N.SampleLevel(wr, ring_q + SEED, 0).r * 0.6 + n1.r * 0.4; const float wisp = 0.5 + 0.5 * sin(5 * phi + SEED * 60 + 1.7 * sin(2 * phi + SEED * 11)); const float ring = 1 - length(c) / rr + (nr - 0.52) * (1.5 + 1.4 * torn) - torn * (1.9 * (1 - wisp) + 0.25), rest = (1 - length((q - float3(0, by + 1.5, 0.8 * t)) / float3(1, 1.3, 1)) / (Rb * 1.18 + 0.1)) * 0.8 + (n - 0.55) * 1.7 - 0.25;
        const float sm = max(ss(0.0, 0.40, ring) * 0.95 * flat_, ss(0.0, 0.5, rest) * 0.55 * ss(0.05, 0.25, t)) * age * ss(0.0, 0.05, t) * (1 - 0.72 * along); const float all_ = d * 1.9 * (1 - 0.65 * along * ss(0.04, 0.16, t)) + sm * 0.95; if (all_ < 0.01) continue;
        const float3 smoke = lit_smoke(unit(float3(c.x * q.x / max(rad, 0.1), 0, c.x * q.z / max(rad, 0.1)) + float3(0, 0, 0.7)), who > 1.5 && who < 2.5 ? 0.05 : 0.17) * (0.6 + 0.8 * nr) + ramp(0.45, who) * 0.55 * exp(-t * 6) * ss(0.4, 0.75, nr); const float3 col = lerp(smoke, ramp(hot, who) * tint * (0.8 + 0.4 * n2.r), saturate(d * 1.9 * (1 - 0.65 * along * ss(0.04, 0.16, t)) / all_)); const float k = 1 - exp(-all_ * dt * 1.15 * S); L += T * k * col; if (all_ > 0.4) near_ = min(near_, s * S); T *= 1 - k;
    }
    { const float full = min(1, (1 - T) / 0.94); L *= full / max(1 - T, 1e-4); T = 1 - full; }      /* what is closed is closed: nothing behind it shines through */
    o.c = float4(L, 1 - T); o.z = float2(end, near_); return o;
}
/* the colours of War's end: white and yellow in the heart, orange, blood, nearly black in the folds; the others burn as they rode */
float3 blast(float h, float who)
{
    if (who < 0.5 || who > 1.5) return ramp(h, who); const float3 a = float3(0.055, 0.003, 0.004), b = float3(0.80, 0.020, 0.014), c = float3(3.00, 0.480, 0.060), d = float3(5.40, 3.300, 1.150); return (h < 0.4 ? lerp(a, b, saturate(h / 0.4)) : h < 0.74 ? lerp(b, c, (h - 0.4) / 0.34) : lerp(c, d, saturate((h - 0.74) / 0.26))) * disp.rgb;
}
/* ---- a hit: horse and rider go up: a ball of their colour, a ring along the ground, and the last one's pillar of pale fire */
Out raw_hit(Flat a)
{
    Out o; o.c = 0; const float2 p = a.p.xy * pic.z; const float3 far_ = far_at(p); const float len = length(far_); const float3 v = far_ / len; const float end = len * share(D0.Load(int3(min(p, pic.xy - 1), 0))); o.z = end; const float S = SIZE, t = AGE, who = WHO; const bool last = who > 2.5, coal = who > 1.5 && who < 2.5, war = who > 0.5 && who < 1.5;
    /* whoever is hit (tank.x) has room round his eye and up to his car (tank.y feet); behind that the ball is as thick as for all, stands for a third of a second and tears open */
    const float mine = tank.x, clear_ = tank.y, tear = mine * (coal ? ss(0.30, 0.66, t) : ss(0.26, 0.62, t));
    const float grow = 1 - exp(-9 * t), R = 7.6 * grow + 0.5 * t, rise = t * saturate(t * 1.6), Rg = last ? 16.5 * (1 - exp(-3.4 * t)) : 12.0 * (1 - exp(-3.8 * t)), tall = last ? 32 * (1 - exp(-7 * t)) : 0;
    /* five billows, together at first; then they part and climb one above the other: a column, never one ball */
    float4 B[5]; [unroll] for (int b = 0; b < 5; b++) { const float3 h = hash3(b * 3.7 + SEED * 31); const float w = b * 2.4 + SEED * 6.28; B[b] = float4(float2(cos(w), sin(w)) * (b ? 2.7 * grow + (1.0 + 1.5 * h.x) * rise : 0), 3.8 + 0.6 * b * grow + rise * (0.6 + 2.45 * b), R * (b ? 0.60 + 0.24 * h.y : 0.88)); }
    const float2 wide = float2(max(R * 1.3, Rg + 3.5), max(4.5 + 11.5 * rise + R * 1.15, tall * 1.1)); const float3 eo = own(eye.xyz - at.xyz) / S, vo = own(v); const float2 r = inside(eo, vo, float3(-wide.x, -wide.x, -1), float3(wide.x, wide.x, wide.y)); const float t0 = max(r.x, max(0.8, tank.x > 0 ? tank.y - 4.4 : 0) / S), t1 = min(r.y, end / S); if (t1 <= t0) return o;
    const float dt = max((t1 - t0) / (mine > 0.5 ? 24 : 32), 0.26), j = jitter(a.p.xy), cool = exp(-t * (last ? 1.35 : 1.9)), old = ss(0.5, 2.1, t), core = last ? ss(0.62, 0.20, t) : ss(0.22, 0.02, t); float T = 1, near_ = end; float3 L = 0; const float3 to_light = unit(sun.xyz * sun.w + float3(0, 0, 0.7));
    const float none = 0.7 * old + 1.9 * old * old - 0.34 * (1.6 + 2.6 * old), ring_ = (1.0 + 2.6 * t) * (1.62 - 0.9 * t); if (none > 1 && ring_ < 0 && !(last && t < 1.62)) return o;      /* nothing can be there: outside of what the noise can reach */
    float2 on = float2(t0, t1); if (!(last && t < 1.62)) { on = float2(1e9, -1e9); if (ring_ > 0) { const float w0 = Rg + ring_; on = inside(eo, vo, float3(-w0, -w0, 0.7 - ring_ / 1.15), float3(w0, w0, 0.7 + ring_ / 1.15)); } on = both(on, in_ball(eo - B[0].xyz, vo, B[0].w * (1 - none))); on = both(on, in_ball(eo - B[1].xyz, vo, B[1].w * (1 - none))); on = both(on, in_ball(eo - B[2].xyz, vo, B[2].w * (1 - none))); on = both(on, in_ball(eo - B[3].xyz, vo, B[3].w * (1 - none))); on = both(on, in_ball(eo - B[4].xyz, vo, B[4].w * (1 - none))); on = float2(max(on.x, t0), min(on.y, t1)); if (on.x >= on.y) return o; }      /* only from the first billow to the last */
    /* in long steps to where something is, then back to where it began and on in short ones, counted from there: neighbours see the same depth of it, and thin sheets of fire are met by every ray, not by some of the sixteen */
    const float fine = max(dt * 0.36, 0.26); float s = t0 + (max(ceil((on.x - t0) / dt - j), 0) + j) * dt, go = dt, met = 0, last_ = -0.6; bool in_ = dt < 0.36;
    [loop] for (int i = 0; i < 46; i++) {
        if (s > on.y || T < 0.03) break; const float3 q = eo + vo * s; const float s_ = s; s += go; float ball0 = -9; float3 out_ = float3(0, 0, 1), off_ = 0; [unroll] for (int k1 = 0; k1 < 5; k1++) { const float3 d1 = q - B[k1].xyz; const float x1 = 1 - length(d1) / max(B[k1].w, 0.1); if (x1 > ball0) { ball0 = x1; out_ = d1; off_ = d1 / max(B[k1].w, 0.1); } } const float room = mine > 0 ? (s_ * S - clear_) / 4.0 : 9; if (room < -1.1) continue; if (room < ball0) { ball0 = room; out_ = -vo; }
        const float rad = length(q.xy); if (ball0 < none && length(float2(rad - Rg, (q.z - 0.7) * 1.15)) > ring_ && (!last || rad > 18 || t > 1.62)) { last_ = -0.6; if (in_ && dt >= 0.36 && s_ > met) { in_ = false; go = dt; } continue; } out_ = unit(out_); const float3 m = q * 0.95 - off_ * t * 1.6 - float3(0, 0, rise * 5); const float4 n0 = N.SampleLevel(wr, m * 0.052 + SEED * 5, 0), n1 = N.SampleLevel(wr, m * 0.15 + (n0.gbr - 0.5) * 0.28 - float3(0, 0, t * 0.18), 0), n2 = N.SampleLevel(wr, m * 0.40 + (n1.brg - 0.5) * 0.26 - float3(0, 0, t * 0.40), 0); const float n = n0.r * 0.42 + n1.r * 0.36 + n2.g * 0.22;
        const float ball = ball0 + (n - 0.50) * (1.6 + 2.6 * old + 2.2 * tear) - 0.7 * old - 1.9 * old * old - 1.15 * tear, gr = 1 - length(float2(rad - Rg, (q.z - 0.7) * 1.15)) / (1.0 + 2.6 * t) + (n - 0.52) * 1.9 - 0.9 * t;
        float col_ = -9; if (last) { const float w = q.z / max(tall, 1), rw = 2.9 + 4.6 * ss(0.45, 1.0, w) * ss(0.10, 0.60, t) + 0.8 * sin(q.z * 0.45 - t * 14); col_ = 1.15 - length(q.xy - (0.8 + 2.4 * w) * float2(sin(q.z * 0.21 - t * 7), cos(q.z * 0.17 - t * 6))) / rw + (n0.g * 0.35 + n1.r * 0.40 + n2.g * 0.25 - 0.5) * 2.9 - 2.2 * ss(0.78, 1.04, w) - 2.6 * ss(0.65, 1.55, t + 0.35 * w); }
        const float body = min(max(ball, max(gr * 0.9, col_ - 1.2 * tear)), room + (n - 0.5) * 1.2), d = ss(0, 0.20, body); if (d < 0.004) { last_ = min(body, 0); if (in_ && dt >= 0.36 && s_ > met) { in_ = false; go = dt; } continue; } if (!in_) { in_ = true; go = fine; met = s_ + dt * 0.5; s = max(s_ - dt * saturate(body / (body - last_ + 1e-3)), t0) + fine * (coal ? 0.35 : 0.2 + 0.4 * j); continue; } const float pale = last && col_ > ball ? 1 : 0; float hot = saturate((body * 0.85 + (n - 0.46) * 1.5 + 0.34) * (0.06 + 1.02 * cool) + 0.45 * core * ss(0.05, 0.75, ball0 + 0.3 * (n - 0.5)) - (who < 0.5 || last ? 0.12 : 0) - (gr > ball && gr > col_ ? 0.10 : 0) + 0.24 * pale * ss(1.5, 0.7, t));
        if (war) hot = saturate((0.40 + 1.15 * max(ball0, -0.15) - 1.9 * (n - 0.50) - 0.22 * out_.z) * (0.10 + 0.95 * ss(0.85, 0.10, t)) + 0.55 * ss(0.30, 0.03, t) * ss(0.05, 0.6, ball0));      /* the light comes from inside and below: the folds between the billows burn, their backs are dark */
        if (coal) { const float4 c0 = N.SampleLevel(wr, m * 0.026 + SEED * 11, 0), c1 = N.SampleLevel(wr, m * 0.085 + (c0.gbr - 0.5) * 0.30, 0); const float w1 = 0.020 + 0.050 * c1.r * c1.r; hot = max(1.05 * ss(0.24, 0.04, t) * ss(-0.05, 0.55, ball0) - 0.05, (0.42 + 0.50 * cool) * ss(w1, w1 * 0.25, abs(c0.r + (c1.r - 0.5) * 0.36 - 0.5)) * ss(0.46, 0.60, c0.g * 0.7 + c1.g * 0.3) * ss(1.7, 0.7, t)); }      /* coal: black billows, a few long uneven cracks, a heart for a moment */
        const float burn = ss(0.16, 0.38, hot);
        /* the smoke in folds: lit where it opens to the light, dark in between, and by the last glow from below */
        const float fold = saturate(0.42 + (n1.r - N.SampleLevel(wr, m * 0.15 + (n0.gbr - 0.5) * 0.28 - float3(0, 0, t * 0.18) + to_light * 0.075, 0).r) * 4.2 + 0.30 * dot(out_, to_light)); const float3 smoke = (coal ? 0.042 : war ? 0.050 : 0.075) * (sunc.rgb * fold * 0.75 + lerp(dn.rgb, up.rgb, fold) * (0.35 + 0.65 * fold)) + blast(0.42, who) * (coal ? 0.12 : 1) * (0.34 * saturate(0.35 - out_.z) + 0.10) * (0.35 + 0.65 * (1 - fold)) * exp(-t * 0.95);
        const float close_ = saturate((s_ * S - 4) / lerp(26, 9, mine)), k = 1 - exp(-d * go * S * (coal ? 1.15 + 1.6 * ss(0.44, 0.31, t) : 0.95) * (1 - 0.45 * old) * close_ * close_ * (1 + 0.4 * mine) * (1 - GONE)); L += T * k * lerp(smoke, blast(hot, who) * (0.65 + 0.7 * n2.r), burn); if (d * close_ > 0.4) near_ = min(near_, s_ * S); T *= 1 - k;
    }
    { const float full = min(1, (1 - T) / 0.97); L *= full / max(1 - T, 1e-4); T = 1 - full; }      /* what is closed is closed: nothing behind it shines through */
    o.c = float4(L, 1 - T); o.z = float2(end, near_); return o;
}
/* ---- puffs of dust and smoke, soft pictures that look at the eye, lit as the scene is */
struct Puff { float4 p : SV_Position; float2 u : U; float2 w : W; nointerpolation float4 k : K; nointerpolation float3 c : C; nointerpolation float2 d : D; };      /* w: how far away its middle is, its radius; k: how thick, a number of its own, how much of his light falls on it */
Puff vs_puff(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Puff o; o.p = float4(0, 0, -2, 1); o.u = 0; o.w = 0; o.k = 0; o.c = 0; o.d = 0; float3 P; float R, thick, glow = 0; const float3 r = hash3(k * 3.13 + SEED * 57 + 1); const float who = WHO; const bool coal = who > 1.5 && who < 2.5; const float3 dust = float3(0.23, 0.19, 0.15);
    if (KIND < 0.5) {      /* what he leaves behind: smoke, dust from the hoofs */
        if (k >= 84) return o; const bool low = k >= 40; const float life = low ? 0.62 : coal ? 1.25 : 0.8, x = eye.w / life + (k + r.x) * (low ? 1 / 44.0 : 1 / 40.0), t = frac(x) * life, u = t / life; if (AGE < t + 0.03 || GONE > 0.6) return o; const float3 g = hash3(floor(x) * 3.1 + k); P = at.xyz - move.xyz * t + abroad(float3((g.x - 0.5) * (low ? 2.6 : 1.8), low ? (g.y - 0.5) * 6 : -6.0, low ? 0.5 + 2.2 * u : 4.0 + 4.0 * g.y + 2.5 * u)) * SIZE; R = (low ? 1.5 + 3.4 * sqrt(u) : coal ? 2.2 + 4.2 * sqrt(u) : 1.8 + 3.8 * sqrt(u)) * SIZE; thick = (low ? 0.34 : coal ? 0.95 : 0.16) * pow(1 - u, 1.7) * ss(0, 0.10, u); thick *= 1 - 0.80 * ss(0.75, 0.98, dot(unit(at.xyz - eye.xyz), Y.xyz)); glow = exp(-t * (coal ? 14 : 7)) * (low ? 0.35 : coal ? 0.6 : 0.9); o.c = low ? dust * 0.8 : coal ? 0.016 : 0.07;
    }
    else if (KIND < 1.5) { if (tank.w < 0.5 || k >= 60) return o; const float t = AGE - 0.03 * r.y, u = t / (0.68 + 0.30 * r.x); if (u <= 0 || u >= 1) return o;      /* gone by age 1: the muzzle leaves the list at 1.1 */ const float a = (k + r.x) / 60 * TAU, q = 5.5 + 3 * r.y + (3 + 11 * r.z) * (1 - exp(-3.6 * t)); P = tank.xyz + float3(cos(a) * q, sin(a) * q, 0.5 + 2.6 * u * r.y); R = (1.5 + 4.2 * sqrt(u)) * (0.7 + 0.6 * r.y); thick = 0.50 * STRONG * pow(1 - u, 1.6) * ss(0, 0.06, u); glow = 0.7 * exp(-t * 9); o.c = dust; }
    else { if (k >= 84) return o; const float S = SIZE, t = AGE - 0.04 * r.y, u = t / (1.5 + 0.6 * r.x); if (u <= 0 || u >= 1) return o; const float a = (k + r.x) / 84 * TAU, q = (3 + (who > 2.5 ? 17 : 13) * (1 - exp(-3.0 * t)) * (0.55 + 0.55 * r.z)) * S; P = at.xyz + abroad(float3(cos(a) * q, sin(a) * q, 0.6 + 2.8 * u * r.y)); R = (1.1 + 4.2 * sqrt(u)) * (0.7 + 0.6 * r.y) * S; thick = 0.62 * pow(1 - u, 1.7) * ss(0, 0.05, u) * lerp(1, 0.22, tank.x); glow = 1.5 * exp(-t * 3.4); o.c = coal ? dust * 0.4 : dust; }
    const float3 e = P - eye.xyz; const float away = length(e); if (away < R * 0.6 + 1) return o; const float2 q = QUAD[i % 6]; const float3 s = unit(cross(e, float3(0, 0, 1))), v = cross(s, e / away); const float w = r.x * TAU + eye.w * (r.y - 0.5) * 1.4; const float2 g = float2(q.x * 2 - 1, q.y); const float sw = sin(w), cw = cos(w);
    P += (s * g.x + v * g.y) * R; o.p = on_screen(P); o.u = float2(cw * g.x - sw * g.y, sw * g.x + cw * g.y); o.w = float2(away, R); o.k = float4(thick * ss(R * 0.6 + 2, R * 1.4 + 12, away), r.z + k * 0.31, glow, 0); const float2 d = float2(dot(sun.xyz, s), dot(sun.xyz, v)) * sun.w + float2(0, 0.6); o.d = float2(cw * d.x - sw * d.y, sw * d.x + cw * d.y); o.d /= max(length(o.d), 1e-3); return o;
}
Out raw_puff(Puff i)
{
    Out o; const float2 px = i.p.xy * pic.z; const float3 far_ = far_at(px); const float end = length(far_) * share(D0.Load(int3(min(px, pic.xy - 1), 0))); o.z = end; const float r2 = dot(i.u, i.u); if (r2 >= 1) { o.c = 0; return o; } const float bulge = sqrt(1 - r2);
    const float3 w0 = float3(i.u * 0.26 + i.k.y, i.k.y * 0.7 + eye.w * 0.05); const float4 n = N.SampleLevel(wr, w0, 0); const float3 w1 = float3(i.u * 0.62 + i.k.y * 1.7 + (n.gb - 0.5) * 0.25, i.k.y + eye.w * 0.09), w2 = float3(i.u * 1.45 - i.k.y * 1.1 + (n.rg - 0.5) * 0.45, i.k.y + eye.w * 0.16); const float4 n1 = N.SampleLevel(wr, w1, 0), n2 = N.SampleLevel(wr, w2, 0); const float lump = n.r * 0.42 + n1.r * 0.36 + n2.g * 0.22, body = bulge + (lump - 0.60) * 2.0; const float a = saturate(body * 1.2) * ss(0, 0.45, 1 - r2) * i.k.x * saturate((end - i.w.x) / (i.w.y * 0.5) + 0.35);
    const float2 l = i.d * 0.16; const float lit_ = saturate(0.5 + (lump - (N.SampleLevel(wr, w0 + float3(l * 0.26, 0), 0).r * 0.42 + N.SampleLevel(wr, w1 + float3(l * 0.62, 0), 0).r * 0.36 + n2.g * 0.22)) * 4.0 + 0.30 * dot(i.u, i.d)); const float3 lit = i.c * (sunc.rgb * (0.10 + 0.62 * lit_) + lerp(dn.rgb, up.rgb, 0.35 + 0.6 * lit_) * 0.95) + (i.c + 0.05) * ramp(0.50, WHO) * i.k.z * 1.5 * (0.4 + n1.r); o.c = float4(lit * a, a); return o;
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

/* ================================================================== light on what is round them, prints on the ground. The scene is multiplied by k and c is added */
struct Lay { float4 c : SV_Target0; float4 k : SV_Target1; };
bool surface(float2 p, out float3 P, out float3 n, out float3 v)
{
    P = n = v = 0; const int2 q = (int2)p; const float z = D0.Load(int3(q, 0)); if (z > 0.99999) return false; const float3 f = far_at(p), c = f * share(z), l = far_at(p - float2(1, 0)) * share(D0.Load(int3(q - int2(1, 0), 0))), r = far_at(p + float2(1, 0)) * share(D0.Load(int3(q + int2(1, 0), 0))), u = far_at(p - float2(0, 1)) * share(D0.Load(int3(q - int2(0, 1), 0))), w = far_at(p + float2(0, 1)) * share(D0.Load(int3(q + int2(0, 1), 0)));
    const float3 dx = dot(l - c, l - c) < dot(r - c, r - c) ? c - l : r - c, dy = dot(u - c, u - c) < dot(w - c, w - c) ? c - u : w - c; n = unit(cross(dy, dx)); v = unit(f); if (dot(n, v) > 0) n = -n; P = eye.xyz + c; return true;
}
Lay raw_light(Flat a)
{
    Lay o; o.c = 0; o.k = 1; float3 P, n, v; if (!surface(a.p.xy, P, n, v)) return o; float3 l = 0; const int m = min((int)count.x, LIGHTS);
    [loop] for (int i = 0; i < m; i++) { const float4 A = light[i * 2]; const float3 e = A.xyz - P; const float d = dot(e, e), y = 1 - d / (A.w * A.w); if (y <= 0) continue; const float4 B = light[i * 2 + 1]; l += B.rgb * saturate(dot(n, e) * rsqrt(max(d, 1e-4)) * 0.85 + 0.15) * y * y / (d + B.w * B.w); }
    const float E = max(dot(up.rgb * 0.8 + sunc.rgb * sun.z * 0.35, LUM), 0.10 * disp.w); o.k = float4(1 + l / E, 1); o.c = float4(l * 0.020, 1); return o;
}
struct Print { float4 p : SV_Position; nointerpolation uint k : K; };
static const float3 BOX[8] = { float3(-1, -1, -1), float3(1, -1, -1), float3(-1, 1, -1), float3(1, 1, -1), float3(-1, -1, 1), float3(1, -1, 1), float3(-1, 1, 1), float3(1, 1, 1) };
static const uint SIDE[36] = { 0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5 };
Print vs_print(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Print o; o.k = k; const float4 A = prints[k * 3], B = prints[k * 3 + 1], W = prints[k * 3 + 2]; const float3 z = unit(B.xyz), y = unit(W.xyz - z * dot(W.xyz, z)), x = cross(y, z), b = BOX[SIDE[i]]; const float h = W.w > 3.8 ? 2.5 : 1.9; o.p = on_screen(A.xyz + (x * b.x + y * b.y) * W.w + z * b.z * h); return o;
}
/* the low flame that stands on a print for its first second */
float3 burning(float3 e, float3 x, float3 y, float3 z, float3 P, float wide_, float t, float who, uint k, float j)
{
    const float3 v = unit(P - eye.xyz); const float vz = min(dot(v, z), -0.05), away = min(2.0 / -vz, 7); float s = 0; [loop] for (int i = 0; i < 7; i++) { const float3 q = e - v * away * (i + j) / 7; const float2 g = float2(dot(q, x), dot(q, y)) / wide_; const float h = dot(q, z), n = N.SampleLevel(wr, float3(g * 0.55 + k * 0.37, h * 0.28 - eye.w * 1.5), 0).r, top = 1.5 * (0.45 + 1.1 * n); s += ss(0.75, 0.15, length(g)) * saturate(1 - h / top) * step(-0.4, h) * ss(0.36, 0.60, n) * away / 7; }
    return ramp(0.62, who) * (1 - exp(-s * 1.3)) * ss(1.15, 0.55, t) * ss(0, 0.04, t);
}
/* does the ground go on here, some two feet to each side in the same plane? A tyre, a bonnet, a step do not: 0..1 */
float road_here(float2 p, float3 P, float3 n, float away)
{
    const float d = clamp(2.2 / max(pixel_at(away), 1e-3), 3, 90); float s = 0; [unroll] for (int i = 0; i < 4; i++) { const float2 q = clamp(p + (i == 0 ? float2(d, 0) : i == 1 ? float2(-d, 0) : i == 2 ? float2(0, d * 0.5) : float2(0, -d * 0.5)), view.xy + 1, view.zw - 2); const float3 e = eye.xyz + far_at(q) * share(D0.Load(int3(q, 0))) - P; s += ss(0.30, 0.12, abs(dot(e, n))) * step(dot(e, e), 400); } return s * 0.25;
}
Lay raw_print(Print i)
{
    Lay o; o.c = 0; o.k = 1; const float4 A = prints[i.k * 3], B = prints[i.k * 3 + 1], W = prints[i.k * 3 + 2]; float3 P, n, v; if (!surface(i.p.xy, P, n, v)) return o; const float3 z = unit(B.xyz), y = unit(W.xyz - z * dot(W.xyz, z)), x = cross(y, z), e = P - A.xyz; const float3 q = float3(dot(e, x), dot(e, y), dot(e, z)) / W.w; const float who = B.w, t = A.w; const bool big = W.w > 3.8; const float tol = big ? 2.4 : 1.6 + 0.004 * length(P - eye.xyz); if (!big && t < 1.15) o.c.rgb = burning(e, x, y, z, P, W.w, t, who, i.k, frac(52.9829189 * frac(dot(i.p.xy, float2(0.06711056, 0.00583715))))); const float off = abs(q.z * W.w); if (off > tol || dot(n, z) < 0.6) return o; float on_it = 1; if (big) { on_it = ss(0.62, 0.80, dot(n, z)); float level = ss(0.85, 0.45, off); if (level < 0.98) level = max(level, ss(0.5, 0.95, road_here(i.p.xy, P, n, length(P - eye.xyz)))); on_it *= level; }
    const float4 g = N.SampleLevel(wr, float3(P.xy * (big ? 0.09 : 0.75), SEED), 0), g1 = N.SampleLevel(wr, float3(P.xy * (big ? 0.35 : 2.1), 0.3), 0);
    if (big) { const float r = length(q.xy), k = ss(1.0, 0.30, r + (g.r - 0.5) * 0.75) * ss(0, 0.06, t) * ss(4.5, 3.0, t) * on_it; o.k.rgb = 1 - 0.86 * k; const float2 tw = float2(P.x * 0.83 - P.y * 0.56, P.x * 0.56 + P.y * 0.83); const float4 g2 = N.SampleLevel(wr, float3(tw * 0.052, 0.7 + SEED), 0), g3 = N.SampleLevel(wr, float3(P.xy * 0.21 + (g2.rg - 0.5) * 1.1, SEED * 3), 0); const float w1 = 0.012 + 0.055 * g2.r, crack = ss(w1, w1 * 0.2, abs(g3.b - 0.5)) * ss(0.50, 0.62, g2.g * 0.5 + g3.r * 0.5) + 0.7 * ss(0.02, 0.004, abs(g2.b - 0.5)) * ss(0.42, 0.6, g3.g); o.c.rgb = ramp(0.68, who) * k * crack * exp(-t * 1.1) * 1.1 * ss(0.95, 0.25, r); return o; }
    const float r = length(q.xy * float2(1.12, 1)), shoe = ss(0.12, 0.05, abs(r - 0.52)) * (1 - ss(0.0, 0.25, -q.y - 0.18) * ss(0.42, 0.25, abs(q.x))), mark = ss(1.0, 0.45, r + (g1.r - 0.5) * 0.7), glow = shoe * 1.0 + 0.55 * mark * ss(0.40, 0.65, g.g) + 0.25 * mark * mark, cool = saturate(1 - t / 3.0); o.k.rgb = 1 - 0.75 * mark * ss(3.0, 2.2, t); o.c.rgb += ramp(saturate(0.34 + 0.62 * cool * cool), who) * 1.25 * glow * cool * (0.65 + 0.5 * hash(floor(eye.w * 24) + i.k)); return o;
}

/* ================================================================== embers, sparks, burning pieces: each has its own birth and its own way, worked out from the time alone */
struct Spark { float4 p : SV_Position; float2 u : U; float3 c : C; float w : W; float l : L; };      /* u: along and across, in halves of its width; l: how long it is, in the same */
Spark vs_spark(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Spark o; o.p = float4(0, 0, -2, 1); o.u = 0; o.c = 0; o.w = 0; o.l = 0; float life, bright = 1, wide = 0.030, drag_ = 1.4, g = 20, stretch = 1 / 34.0, t, n = 0; float3 p, v; const float2 q = QUAD[i % 6]; const float who = WHO; const float3 zero = at.xyz;
    if (KIND < 0.5) { if (k >= 130 || GONE > 0.7) return o; life = 0.35 + 0.75 * hash(k + 0.7); const float x = eye.w / life + hash(k + 3.1); n = floor(x); t = (x - n) * life; if (AGE < t) return o; } else { life = KIND < 1.5 ? 0.18 + 0.55 * hash(k + 0.7) * hash(k + 5.7) : 0.5 + 1.5 * hash(k + 0.7) * hash(k + 5.7); t = AGE; if (t >= life || (KIND < 1.5 && k >= 110)) return o; }
    const float s = k * 7.13 + n * 3.77 + SEED * 300; const float3 r = hash3(s), r2 = hash3(s + 411), d = unit(r * 2 - 1); if (KIND > 1.5 && k % 6 == 0) return o;
    if (KIND < 0.5) { const bool hoof = k % 3 == 0; p = zero - move.xyz * t + abroad(hoof ? float3((r.x - 0.5) * 1.6, (r.y - 0.5) * 6.5, 0.2) : float3((r.x - 0.5) * 2.0, -4 + 7 * r.y, 2.5 + 8 * r.z)) * SIZE; v = hoof ? d * 16 + Z.xyz * (8 + 18 * r2.y) - Y.xyz * 14 + move.xyz * 0.15 : move.xyz * 0.45 + d * 7 + Z.xyz * 5; g = hoof ? 34 : 3; wide = 0.034 * SIZE; bright = 0.95; }
    else if (KIND < 1.5) { p = at.xyz + Y.xyz * 1.0; v = Y.xyz * (40 + 130 * r2.x) + d * (8 + 30 * r2.y * r2.y) + X.xyz * (r.x > 0.5 ? 1 : -1) * 55 * step(0.6, r2.z); drag_ = 2.6; bright = 1.2; }
    else { float3 b = d; b.z = abs(b.z) * 0.9 + 0.12; b = unit(b); p = zero + Z.xyz * 3.5 * SIZE + b * 1.5; v = b * (34 + 80 * r2.x * r2.y) * SIZE + float3(0, 0, 10 * r2.z) + Y.xyz * 6; g = 26; drag_ = 1.5; wide = 0.045; bright = 1.3; }
    const float f = (1 - exp(-drag_ * t)) / drag_; float3 P = p + v * f - float3(0, 0, 0.5 * g * t * t), V = v * exp(-drag_ * t) - float3(0, 0, g * t) - (KIND < 0.5 ? move.xyz * 0.12 : 0); const float zg = dot(P - zero, Z.xyz); if (KIND != 1 && zg < 0.05) { P += Z.xyz * (0.05 - zg) * 1.25; V *= 0.4; }
    const float3 e = P - eye.xyz; const float away = length(e), px = pixel_at(away), u = saturate(t / life), own_ = 0.35 + 1.3 * hash(k * 1.9 + 0.3), w = clamp(wide * own_ * 0.6, px * 0.75, max(px * 0.8, px * pic.y * 0.0012)); const float3 way_ = V * stretch * (0.6 + 0.8 * own_); const float al = min(max(length(way_) - 0.12, 0), px * pic.y * 0.07), pad = w * 2.7; const float3 dir = length(way_) > 1e-4 ? unit(way_) : float3(0, 0, 1), side = unit(cross(dir, e));
    const float x = lerp(-pad, al + pad, q.x); P += dir * (x - al) + side * q.y * pad; o.p = on_screen(P); o.u = float2(x, q.y * pad) / w; o.l = al / w; o.w = away; o.c = ramp(1 - 0.72 * u, who) * 1.7 * bright * ss(1, 0.7, u) * min(1, wide * own_ / w + 0.15) * ss(12, 26, away) * (0.6 + 0.8 * hash(floor(eye.w * 30) + k)); return o;
}
/* a rounded head, light that falls off softly to both sides and to the tail, a core hotter than its rim; what is slow is a round point */
float3 streak(float2 u, float len, float3 c) { const float x = u.x - clamp(u.x, 0, len), d = x * x + u.y * u.y, tail = lerp(1, pow(saturate(u.x / max(len, 1e-3)), 1.7), ss(1.5, 6, len)), core = exp(-d * 1.5), rim = max(exp(-d * 0.42) - 0.047, 0); return (lerp(c, dot(c, LUM) * float3(1.5, 1.35, 1.05), 0.55) * core * 1.25 + c * rim * 0.45) * tail; }
float4 raw_spark(Spark i) { const float behind = length(far_at(i.p.xy)) * share(D0.Load(int3(i.p.xy, 0))); return float4(streak(i.u, i.l, i.c) * step(i.w - 0.3, behind), 0); }
/* ---- the pieces of horse and rider that fly out of a hit: solid stones as those of the mark, black, burning along their edges */
struct Piece { float4 p : SV_Position; float3 w : W; float3 q : Q; nointerpolation float2 k : K; };
static const float3 ICO[12] = { float3(-0.526, 0.851, 0), float3(0.526, 0.851, 0), float3(-0.526, -0.851, 0), float3(0.526, -0.851, 0), float3(0, -0.526, 0.851), float3(0, 0.526, 0.851), float3(0, -0.526, -0.851), float3(0, 0.526, -0.851), float3(0.851, 0, -0.526), float3(0.851, 0, 0.526), float3(-0.851, 0, -0.526), float3(-0.851, 0, 0.526) };
static const uint FACE[60] = { 0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8, 3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1 };
Piece vs_piece(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Piece o; o.p = float4(0, 0, -2, 1); o.w = 0; o.q = 0; o.k = 0; const float t = AGE, S = SIZE; const float3 r = hash3(k * 2.71 + SEED * 91), r2 = hash3(k * 5.13 + SEED * 37); const float life = 1.5 + 1.2 * r.x; if (t <= 0 || t > life) return o; const float a = (k * 0.618034 + 0.1 * r.x) * TAU, size = (0.22 + 0.62 * r.z * r.z) * S * ss(life, life - 0.5, t), g = 46, vz = 16 + 34 * r2.x, vo = 12 + 26 * r2.y, land = 2 * vz / g + 0.12, f = min(t, land), after = max(t - land, 0);
    float3 P = float3(float2(cos(a), sin(a)) * (1.5 * S + vo * f + vo * 0.10 * (1 - exp(-3 * after))), max(3.0 * S * (1 - f / land) + vz * f - 0.5 * g * f * f, 0) + size * 0.3 + max(0, vz * 0.2 * after - 0.5 * g * after * after)); const float spin = (f + (1 - exp(-4 * after)) * 0.12) * (5 + 9 * r2.z), s = sin(spin), c = cos(spin); const float3 ax = unit(r2 - 0.5 + float3(0.1, 0.2, 0.3));
    const uint face = i / 12, sub = (i % 12) / 3, corner = i % 3; const float3 a0 = ICO[FACE[face * 3]], a1 = ICO[FACE[face * 3 + 1]], a2 = ICO[FACE[face * 3 + 2]]; float3 q = sub == 3 ? (corner == 0 ? a0 + a1 : corner == 1 ? a1 + a2 : a2 + a0) : sub == 0 ? (corner == 0 ? a0 + a0 : corner == 1 ? a0 + a1 : a0 + a2) : sub == 1 ? (corner == 0 ? a1 + a1 : corner == 1 ? a1 + a2 : a1 + a0) : (corner == 0 ? a2 + a2 : corner == 1 ? a2 + a0 : a2 + a1); q = unit(q);
    const float3 u = frac(sin(float3(dot(q, float3(12.99, 78.23, 37.72)), dot(q, float3(39.35, 11.14, 83.16)), dot(q, float3(73.16, 52.24, 9.15))) + k * 1.7) * 43758.5); q *= (0.62 + 0.60 * u.x) * (0.45 + 0.75 * r2) * size; o.q = q; q = q * c + cross(ax, q) * s + ax * dot(ax, q) * (1 - c); o.w = at.xyz + abroad(P + q); o.k = float2(ss(life, 0.3, t), r.y + k * 0.37); o.p = size > 0.02 ? on_screen(o.w) : float4(0, 0, -2, 1); return o;
}
float4 raw_piece(Piece i)
{
    const float3 e = eye.xyz - i.w; const float away = length(e); float3 n = unit(cross(ddx(i.w), ddy(i.w))); if (dot(n, e) < 0) n = -n; const float4 g = N.Sample(wr, i.q * 0.45 + i.k.y), g1 = N.Sample(wr, i.q * 1.4 + i.k.y * 3); { const float3 b = abroad(g1.rgb - 0.5); n = unit(n + (b - dot(b, n) * n) * 0.9); }
    const float edge = ss(0.30, 0.62, dot(n, unit(float3(sin(i.k.y * 9), cos(i.k.y * 9), -0.7)))) * ss(0.42, 0.62, g1.r * 0.6 + g.r * 0.4), vein = ss(0.045, 0.004, abs(g.b - 0.5)) * ss(0.48, 0.60, g.g); clip(away - 9); return float4(0.05 * (0.5 + g1.r) * (sunc.rgb * saturate(dot(n, sun.xyz)) * 0.8 + lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5)) + ramp(0.15 + 0.52 * i.k.x, WHO) * i.k.x * (1.1 * edge * (0.3 + g1.g) + 0.7 * vein), 1);
}
/* For upscalers: where something is drawn that no motion is known of, 0..1. */
float4 ps_cover(Flat a) : SV_Target { return saturate(raw_over(a).a * 1.3); }
float4 ps_cover_horse(Bone i) : SV_Target { return i.p.z <= D0.Load(int3(i.p.xy, 0)) + 2e-6 ? 0.85 : 0; }
float4 ps_cover_piece(Piece i) : SV_Target { return i.p.z <= D0.Load(int3(i.p.xy, 0)) + 2e-6 ? 0.85 : 0; }
/* ================================================================== what leaves for the scene: nothing that is not a number, nothing without end (rsx_skull.hlsl says why) */
float4 fit(float4 c) { const uint4 b = asuint(c) & 0x7FFFFFFFu; return clamp(float4(b.x < 0x7F800000u ? c.x : 0, b.y < 0x7F800000u ? c.y : 0, b.z < 0x7F800000u ? c.z : 0, b.w < 0x7F800000u ? c.w : 0), 0, 8000); }      /* never below nothing either: the glow makes black squares as large as the screen out of one such point */
float2 fit(float2 z) { const uint2 b = asuint(z) & 0x7FFFFFFFu; return clamp(float2(b.x < 0x7F800000u ? z.x : 0, b.y < 0x7F800000u ? z.y : 0), -65000, 65000); }
Out fit(Out o) { o.c = fit(o.c); o.c.a = saturate(o.c.a); o.z = fit(o.z); return o; }
Lay fit(Lay o) { o.c = fit(o.c); o.k = min(fit(o.k), 100); return o; }
float4 ps_horse(Bone i) : SV_Target { return fit(raw_horse(i)); }
Out ps_empty(Flat a) { return fit(raw_empty(a)); }
Out ps_flames(Flat a) { return fit(raw_flames(a)); }
Out ps_muzzle(Flat a) { return fit(raw_muzzle(a)); }
Out ps_hit(Flat a) { return fit(raw_hit(a)); }
Out ps_puff(Puff i) { return fit(raw_puff(i)); }
float4 ps_soft(Flat a) : SV_Target { return fit(raw_soft(a)); }
float4 ps_over(Flat a) : SV_Target { return fit(raw_over(a)); }
Lay ps_light(Flat a) { return fit(raw_light(a)); }
Lay ps_print(Print i) { return fit(raw_print(i)); }
float4 ps_spark(Spark i) : SV_Target { return fit(raw_spark(i)); }
float4 ps_piece(Piece i) : SV_Target { return fit(raw_piece(i)); }
