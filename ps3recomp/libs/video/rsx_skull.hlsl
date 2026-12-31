// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The horned skull of the Dragula and the jet of its turbine (rsx_skull.h). World in feet, z up; light as the scene of the title has it, before exposure and tone curve. rsx_skull_hlsl.h is made from this file by tools/hlsl_text.py. */
cbuffer S : register(b0) {
    float4 eye;       /* w: a clock, seconds */
    float4 r0, rx, ry;/* the far point behind pixel p of the scene, seen from the eye: r0 + rx * p.x + ry * p.y; 1 / (z * r0.w + rx.w) = the share of the far distance that depth z stands for */
    float4 pic, part; /* the scene: w h; z: how many of its pixels, across and down, one of the small picture stands for; the part of that picture that is drawn: x0 y0 x1 y1 */
    float4 view;      /* the player's part of the scene: x0 y0 x1 y1 */
    float4 vp0, vp1, vp2, vp3;      /* world to clip, row vectors */
    float4 sun;       /* towards it; w: its share of the light on level ground */
    float4 sunc, up, dn;            /* sunlight (w: how much of it reaches the skull), light from above, from below */
    float4 at;        /* the skull's middle, its size */
    float4 ax, ay, az;/* its axes; w: jaw, seconds since the shot, seconds since the explosion */
    float4 whip, held, more, hill, speed, lash;      /* the far end of the lightning, its strength; the caught car's middle, its length; how far it is pulled in, a number of its own 0..1, the ground under the skull, under the car; the slope of the ground, how bright the fire is now, how close it is to bursting; feet a second, how much of it is there; w: how much the caught car glows */
    float4 drag[24];  /* where the caught car was dragged over the ground, the newest first; w: seconds ago, below 0: none */
    float4 jet, jway, jmore, jbend;      /* the turbine: its middle, its heat 0..1; the way of its fire, how long that is; seconds since it began, a number of its own, radians it has turned, how much of the jet is there; how it bends, feet aside for each foot along, squared */
    float4 sweep;     /* how fast the lightning goes round, radians a second; of a jet: the part of the scene that SC holds */
    float4 heldv;     /* how fast the caught car is dragged, feet a second; how hard it scrapes over the ground */
    float4 disp;      /* what a colour is multiplied with so that it looks the same under every sky: the other way round of the title's exposure and of its tint */
};
Texture3D<float4> N : register(t0);      /* r billows, g cells, b fine and a broad waves (storm_noise) */
Texture2D<float> Z : register(t1);
Texture2D<float4> C : register(t2);      /* the small picture: light and cover */
Texture2D<float2> D : register(t3);      /* how far away the surface behind it is, and how far what is drawn there */
Texture2D<float4> COL : register(t4);    /* the skull: colour, what glows (its root) */
Texture2D<float4> NRM : register(t5);    /* its normal in its own space, how open the place is */
Texture2D<float4> MAT : register(t6);    /* how thick the bone is, how rough, folds and edges */
Texture3D<float> F : register(t7);       /* how far from the skull a place is, FAR feet at most */
ByteAddressBuffer VB : register(t8);     /* the middles of its 64 pieces, 16 bytes each; its points: place 3 x 16 bits of 4 ft, piece; u v 2 x 16 bits; normal 4 x 8 bits */
Texture2D<float4> SC : register(t9);     /* the scene, for the hot air only */
SamplerState wr : register(s0);
SamplerState cl : register(s1);
static const float TAU = 6.2831853;
#define FAR 1.6
/* The light of the skull: light red, neither pink nor blood. LIGHT falls on things; the others are seen themselves (the title's curve lifts what is dark, so that green and blue stand low here): where the fire dies away, the fire, where it is thickest, its core. */
#define LIGHT (float3(1.00, 0.140, 0.120) * disp.rgb)
#define DEEP (float3(0.42, 0.012, 0.011) * disp.rgb)
#define RED (float3(1.90, 0.110, 0.102) * disp.rgb)
#define PALE (float3(3.20, 0.460, 0.430) * disp.rgb)
#define CORE (float3(4.80, 1.500, 1.400) * disp.rgb)
#define INNER (float3(1.00, 0.340, 0.460) * disp.rgb)      /* what bone, which is yellow itself, needs to look light red */
static const float3 LUM = float3(0.3, 0.6, 0.1);

float ss(float a, float b, float x) { x = saturate((x - a) / (b - a)); return x * x * (3 - 2 * x); }
float share(float z) { return 1.0 / (z * r0.w + rx.w); }
float3 far_at(float2 p) { return r0.xyz + rx.xyz * p.x + ry.xyz * p.y; }
float hash(float n) { return frac(sin(n * 12.9898 + 4.1414) * 43758.5453); }
float3 hash3(float n) { return float3(hash(n), hash(n + 57.31), hash(n + 113.7)); }
float4 on_screen(float3 p) { float4 c = p.x * vp0 + p.y * vp1 + p.z * vp2 + vp3; c.z = 0.5 * (c.z + c.w); return c; }      /* the title's depth: 0 near .. 1 far */
#define JAW ax.w
#define AGE ay.w
#define BOOM az.w
#define SEED more.y
#define SEEDJ jmore.y
#define FLOOR more.z
#define FIRE hill.z
#define CHARGE hill.w
float ground(float2 p) { return FLOOR + dot(p - at.xy, hill.xy); }
float3 to_own(float3 v) { return float3(dot(v, ax.xyz), dot(v, ay.xyz), dot(v, az.xyz)); }
float3 to_world(float3 v) { return ax.xyz * v.x + ay.xyz * v.y + az.xyz * v.z; }
/* how far a place in the skull's own feet is from its bone */
static const float3 F0 = float3(-3.2, -2.6, -2.9), F1 = float3(3.2, 2.2, 4.3);
float dist(float3 q) { float3 c = clamp(q, F0 + 0.05, F1 - 0.05); return F.SampleLevel(cl, (c - F0) / (F1 - F0), 0) * FAR + length(q - c); }

static const float3 EYE = float3(0.56, 1.00, 0.20), MOUTH = float3(0, 0.42, -1.42);      /* where fire sits in it: the hollows of the eyes, the mouth */
/* orange fire, from what just glows (0) to its hottest (1) */
float3 fire(float h) { const float3 a = float3(0.42, 0.022, 0.004), b = float3(1.90, 0.250, 0.022), c = float3(3.70, 1.050, 0.130), d = float3(6.50, 3.600, 1.100); return (h < 0.4 ? lerp(a, b, saturate(h / 0.4)) * saturate(h * 6) : h < 0.72 ? lerp(b, c, (h - 0.4) / 0.32) : lerp(c, d, saturate((h - 0.72) / 0.28))) * disp.rgb; }
float3 root() { return at.xyz + to_world(float3(0, 0.62, -2.25)) * at.w; }      /* under its chin, where the lightning leaves it */
static const float2 QUAD[6] = { float2(0, -1), float2(0, 1), float2(1, -1), float2(1, -1), float2(0, 1), float2(1, 1) };
struct Flat { float4 p : SV_Position; };
Flat vs(uint i : SV_VertexID) { Flat o; o.p = float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); return o; }

/* ================================================================== the skull itself */
struct Bone { float4 p : SV_Position; float2 u : U; float3 w : W; float3 q : Q; nointerpolation float3 m0 : M0; nointerpolation float3 m1 : M1; nointerpolation float3 m2 : M2; nointerpolation float2 k : K; };      /* m: its own axes in the world; k: how much of its fire it still has, 1 = a piece that flies */
static const float3 JOINT = float3(0, -0.42, -0.34);
float2 rot(float2 p, float a) { float c = cos(a), s = sin(a); return float2(c * p.x - s * p.y, s * p.x + c * p.y); }
float3x3 about(float3 a, float w) { const float s = sin(w), c = cos(w); const float3 t = a * (1 - c); return float3x3(t.x * a + float3(c, a.z * s, -a.y * s), t.y * a + float3(-a.z * s, c, a.x * s), t.z * a + float3(a.y * s, -a.x * s, c)); }
float s16(uint v) { return (float)((int)(v << 16) >> 16) / 32767.0; }
#define BIG 2.755      /* how large the skull is when it bursts: SK_SIZE * 1.45 of rsx_skull_params.h */
Bone skull_point(uint i, bool bits)
{
    Bone o = (Bone)0; const uint4 d = VB.Load4(1024 + i * 16); float3 p = float3(s16(d.x), s16(d.x >> 16), s16(d.y)) * 4; const uint piece = d.y >> 16; o.u = float2(d.z & 65535, d.z >> 16) / 65535.0; o.q = p; float3x3 M = float3x3(ax.xyz, ay.xyz, az.xyz); const float jaw_ = piece >= 48 ? -JAW * 0.62 : 0; const float cj = cos(jaw_), sj = sin(jaw_); const float3x3 J = float3x3(1, 0, 0, 0, cj, sj, 0, -sj, cj); o.k = float2(1, 0);
    if (!bits) { if (piece >= 48) p = mul(p - JOINT, J) + JOINT; M = mul(J, M); o.w = at.xyz + mul(piece >= 48 ? p : p, float3x3(ax.xyz, ay.xyz, az.xyz)) * at.w; }
    else {      /* thrown out from its middle, turning, falling, one bounce */
        float3 c = asfloat(VB.Load3(piece * 16)); const float t = BOOM; const float3 r = hash3(piece * 3.7 + SEED * 90), r2 = hash3(piece * 5.3 + SEED * 70 + 9); float3 e = p - c; if (piece >= 48) { c = mul(c - JOINT, J) + JOINT; e = mul(e, J); }
        const float3 C = at.xyz + mul(c, M) * BIG; float3 v = normalize(mul(c - float3(0, 0, -0.2), M) + (r * 2 - 1) * 0.6) * (16 + 44 * r2.x) + float3(0, 0, 10 + 16 * r2.y); const float g = 34; float3 P = C + v * t - float3(0, 0, 0.5 * g * t * t); float spin = t * (5 + 14 * r2.z);
        { const float h = C.z - ground(C.xy) - 0.4, tb = (v.z + sqrt(max(v.z * v.z + 2 * g * h, 0))) / g; if (t > tb) { const float u = t - tb, vz = abs(v.z - g * tb) * 0.34, s = min(u, 2 * vz / g); P = C + v * tb; P.xy += v.xy * 0.35 * (1 - exp(-2.2 * u)) / 2.2; P.z = ground(P.xy) + 0.35 + max(vz * s - 0.5 * g * s * s, 0); spin = tb * (5 + 14 * r2.z) + (1 - exp(-3 * u)) * 2.5; } }
        const float3x3 R = about(normalize(r - 0.5 + 1e-3), spin); M = mul(mul(piece >= 48 ? J : float3x3(1, 0, 0, 0, 1, 0, 0, 0, 1), R), M); o.w = P + mul(mul(e, R), float3x3(ax.xyz, ay.xyz, az.xyz)) * BIG * ss(3.4, 2.7, t) * ss(9, 26, length(P - eye.xyz)) /* none right before the eye */; o.k = float2(exp(-t * 1.1), 1);
    }
    o.m0 = M[0]; o.m1 = M[1]; o.m2 = M[2]; o.p = on_screen(o.w); return o;
}
Bone vs_skull(uint i : SV_VertexID) { return skull_point(i, false); }
Bone vs_bit(uint i : SV_VertexID) { return skull_point(i, true); }
float ggx(float3 n, float3 v, float3 l, float r) { float3 h = normalize(v + l); float a = r * r, nh = saturate(dot(n, h)), nv = saturate(dot(n, v)) + 1e-3, nl = saturate(dot(n, l)), d = nh * nh * (a * a - 1) + 1, k = a * 0.5; return a * a / (3.14159 * d * d) * nl / (4 * (nv * (1 - k) + k) * (nl * (1 - k) + k)) * (0.04 + 0.96 * pow(1 - saturate(dot(v, h)), 5)); }
float4 raw_skull(Bone i)
{
    const float4 c = COL.Sample(cl, i.u), t = NRM.Sample(cl, i.u), m = MAT.Sample(cl, i.u); const float3x3 M = float3x3(i.m0, i.m1, i.m2); const float3 nw = normalize(mul(t.xyz * 2 - 1, M)); float3 n = nw; const float ao = t.w, glow = c.w * c.w; const bool whole = i.k.y < 0.5;
    const float3 e = eye.xyz - i.w, v = normalize(e); const float away = length(e); const float3 q = whole ? to_own(i.w - at.xyz) / at.w : i.q;
    /* what is finer than its pictures: from the noise, for who is close */
    { const float3 g = mul(N.Sample(wr, i.q * 1.9).rgb + 0.6 * N.Sample(wr, i.q * 5.3 + 0.37).bgr - 0.8, M); n = normalize(n + (g - dot(g, n) * n) * 0.16 * (1 - ss(12, 60, away))); }
    /* charred: black in its hollows and beside its cracks, bone where it stands out; the farther away the harder, or it would be a cut-out */
    const float far1 = ss(35, 90, away), out_ = ss(0.10, 0.62, m.b), open_ = pow(saturate(ao), lerp(2.0, 3.2, far1)) * lerp(0.45, 1, out_); const float3 alb = c.rgb * (1 - 0.70 * ss(0.02, 0.30, COL.SampleBias(cl, i.u, 3.5).a)) * lerp(0.10, 1.15, open_); const float rough = clamp(m.g, 0.18, 0.95);
    /* the sun, and the shade the skull throws on itself */
    float sh = 1; if (whole) { const float3 l = to_own(sun.xyz), no = to_own(nw); float x = 0.10; [loop] for (int k = 0; k < 7; k++) { const float d = dist(q + no * 0.06 + l * x); sh = min(sh, 6 * d / x); x += clamp(d, 0.08, 0.7); if (sh < 0.01 || x > 3.4) break; } sh = saturate(sh); }
    const float3 S = sunc.rgb * sunc.w * sh; const float3 stained = alb * float3(0.86, 0.33, 0.33);      /* of the light from outside it gives back red, or it would be yellow in the sun */
    float3 o = stained * S * saturate(dot(n, sun.xyz)) * 1.10 + S * float3(1, 0.62, 0.62) * ggx(n, v, sun.xyz, rough) * 1.2 * open_ + stained * lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5) * ao;
    /* its own fire: the bone itself is lit through and through, light red on every side; more from below, out of the eyes and the mouth */
    const float flick = FIRE * i.k.x, nv = saturate(dot(n, v)); const float4 nz = N.SampleLevel(wr, i.q * 0.16 - float3(0, 0, eye.w * 0.55), 0); const float lick = 0.72 + 0.56 * ss(0.30, 0.72, N.SampleLevel(wr, i.q * 0.055 - float3(0, 0, eye.w * 0.42), 1.5).r); float3 own = INNER * (0.05 + 0.20 * lick) * open_;
    if (whole) {
        const float3 below = root() - i.w; const float bl = length(below) / at.w; own += INNER * 2.0 * saturate(dot(n, normalize(below)) * 0.9 + 0.1) / (1 + bl * bl * 0.20); o += LIGHT * ggx(n, v, normalize(normalize(below) + float3(0, 0, 0.2)), rough) * flick * 5;
        const float3 nq = to_own(n), y = float3(sign(q.x) * EYE.x, EYE.yz) - q, m_ = MOUTH - q; const float d = dot(y, y), f = dot(m_, m_); own += float3(1.00, 0.16, 0.15) * disp.rgb * 0.16 * saturate(dot(nq, y) / sqrt(d) * 0.9 + 0.1) / (d * d * 6 + d + 0.075) + INNER * saturate(dot(nq, m_) / sqrt(f) * 0.8 + 0.2) * (0.35 + 0.65 * JAW) / (f * f * 3 + f + 0.12);
    }
    o += alb * own * flick;
    o += RED * flick * lick * pow(1 - nv, 4) * 0.8 * open_;                                              /* the flames behind its outline */
    o += RED * flick * (0.006 + 0.13 * (1 - m.r) * (1 - m.r) * (0.4 + 0.6 * lick)) * open_;              /* bone lets the light through, thin bone more */
    /* cracks, eyes, nose: fire behind them */
    const float heat = glow * (1.05 + 0.80 * nz.g) * (1 + 1.5 * CHARGE) * lerp(0.22, 1, ss(0.04, 0.40, ao)); o += lerp(RED * 2.0, CORE * 1.6, ss(0.35, 0.95, glow * (0.6 + 0.8 * nz.r))) * heat * flick;
    if (!whole) { const float3 a = at.xyz - i.w; const float d = dot(a, a); o += alb * fire(0.62) * 26 * exp(-BOOM * 5) * saturate(dot(n, a) / sqrt(d) * 0.6 + 0.4) / (1 + d * 0.02); }
    return float4(o, 1);
}
/* ================================================================== fire, in a small picture first */
struct Out { float4 c : SV_Target0; float2 z : SV_Target1; };
#define ROUND 5.4
#define STEPS 40
static const float BAYER[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
float jitter(float2 p) { const int2 i = (int2)p & 3; return (BAYER[i.y * 4 + i.x] + 0.5) / 16; }
/* what burns: how much fuel is at place q of the skull; its bone all over, a little; the hollows of the eyes and of the mouth */
float bone_fuel(float3 q) { return dist(q); }
float2 hole_fuel(float3 q) { const float3 e = float3(abs(q.x), q.yz) - EYE; const float3 m = q - MOUTH; return float2((length((e + float3(0.02, 0.16, 0.02)) * float3(1, 0.70, 1.15)) - 0.095) * 1.45, length(m * float3(0.75, 0.6, 1)) - 0.22 - 0.25 * JAW); }      /* x: the eyes, a small hot point in a black hollow; y: the mouth */
Out raw_flames(Flat a)
{
    Out o; o.c = 0; const float2 p = a.p.xy * pic.z; const float3 far_ = far_at(p); const float len = length(far_); const float3 v = far_ / len; const float end = len * share(Z.Load(int3(min(p, pic.xy - 1), 0))); o.z = end;
    const float S = at.w; if (S < 0.02) return o; const float3 rise = normalize(float3(0, 0, 1) * 10 - speed.xyz * 0.15), c = at.xyz + (float3(0, 0, 0.3) + rise * 1.1) * S - eye.xyz; const float R = ROUND * S, b = dot(c, v), dd = b * b - dot(c, c) + R * R; if (dd < 0) return o;
    const float h = sqrt(dd), t1 = min(b + h, end); float t = max(b - h, 0.3); if (t1 <= t) return o;
    const float dt = max(0.14 * S, 2 * h / 90), j = jitter(a.p.xy); float T = 1, near_ = end; float3 L = 0; const float3 ro = to_own(rise), vo = to_own(v), eo = to_own(eye.xyz - at.xyz) / S; const float now = eye.w; t += j * dt;
    const float3 qe = eo + vo * (end / S); const float front = dot(qe, qe) < 25 && dist(qe) < 0.12 ? lerp(0.04, 0.40, ss(1.0, 2.4, qe.z)) : 1;      /* no flames before its face: they stand behind and above it */
    [loop] for (int i = 0; i < STEPS; i++) {
        if (t > t1 || T < 0.03) break; const float3 q = eo + vo * (t / S); const float along = dot(q, ro); const float3 flat = q - ro * along;
        const float d0 = dist(q), d1 = dist(q - ro * 0.55), d2 = dist(q - ro * 1.25), d3 = dist(q - ro * 2.2); const float2 e0 = hole_fuel(q), e1 = hole_fuel(q - ro * 0.45 - float3(0, 0.22, 0)), e2 = hole_fuel(q - ro * 1.0 - float3(0, 0.34, 0)), e_ = min(e0, min(e1, e2)); const float all_ = min(min(min(d0, d1), min(d2, d3)), min(e_.x, e_.y));
        if (all_ > 0.75) { t += max(dt, (all_ - 0.55) * S); continue; }
        /* tongues: the noise is drawn out along the way the fire goes, the fine of it bent by the coarse */
        const float4 n0 = N.SampleLevel(wr, flat * 0.21 + ro * (along * 0.085 - now * 0.34) + SEED * 7, 0); const float3 w = (n0.rgb - 0.5) * 0.30; const float4 n1 = N.SampleLevel(wr, flat * 0.46 + ro * (along * 0.20 - now * 0.62) + w, 0), n2 = N.SampleLevel(wr, flat * 1.15 + ro * (along * 0.50 - now * 1.15) + w * 1.6 + (n1.gbr - 0.5) * 0.25, 0);
        const float n = n0.r * 0.36 + n1.r * 0.38 + n2.g * 0.26, sheet = pow(saturate(1 - abs(2 * n2.b - 1)), 1.6), wide = 0.14 + 0.30 * n0.a;
        const float bone = max(0.92 * ss(wide, -0.05, d0), max(0.86 * ss(wide * 1.3, -0.12, d1), max(0.70 * ss(wide * 1.4, -0.20, d2), 0.52 * ss(wide * 1.5, -0.28, d3)))), stir = (n1.g - 0.5) * 0.30 + (n2.r - 0.5) * 0.22, eyes = max(ss(0.22, -0.08, e0.x + stir), max(0.80 * ss(0.20, -0.10, e1.x + stir * 1.4), 0.55 * ss(0.18, -0.12, e2.x + stir * 1.7))), maw = max(ss(0.22, -0.08, e0.y + stir), max(0.86 * ss(0.20, -0.10, e1.y + stir * 1.4), 0.66 * ss(0.18, -0.12, e2.y + stir * 1.7))), hole = max(eyes, maw);
        float f = ss(0.94 - 0.70 * bone, 1.06 - 0.70 * bone, n) * (0.16 + 1.75 * sheet * sheet), g = ss(0.94 - 0.60 * hole, 1.08 - 0.62 * hole, n) * (0.25 + 1.30 * sheet) * (1 - 0.75 * exp(-dot(q - float3(0, 1.1, -0.46), q - float3(0, 1.1, -0.46)) * 7)); f *= front * lerp(0.02, 1, ss(0.10, 1.5, (end - t) / S));      /* before its face it is thin: the bone shows */
        const float hot = saturate(max(f * bone * 0.66, g * max(eyes * 0.95, maw * 0.36)));
        const float dens = f * bone * 1.35 + g * max(eyes * 3.0, maw * 2.2) + 0.006 * exp(-max(d0, 0) * 2.2); float3 col = lerp(DEEP * 0.9, RED * 0.80, ss(0.04, 0.42, hot)); col = lerp(col, PALE * 0.95, ss(0.52, 0.98, hot)); col = lerp(col, CORE * 1.6, ss(-0.02, -0.13, e0.x + stir * 0.8));
        const float k = exp(-dens * dt / S * 1.9); L += T * (1 - k) * col; if (f + g > 0.25) near_ = min(near_, t); T *= k; t += dt;
    }
    o.c = float4(L * FIRE * saturate(S * 1.2), (1 - T) * 0.94); o.z = float2(end, near_); return o;
}
Out raw_empty(Flat a) { Out o; o.c = 0; const float2 p = a.p.xy * pic.z; o.z = length(far_at(p)) * share(Z.Load(int3(min(p, pic.xy - 1), 0))); return o; }
/* ---- the explosion: a ball of fire that bursts out, rolls, rises and goes out in dark smoke ---- */
#define BALL_LIFE 2.6
float ball_r() { return 17.5 * (1 - exp(-7 * BOOM)) + 1.8 * BOOM; }
float3 ball_at() { const float r = ball_r(), h = at.z - FLOOR; float3 c = at.xyz; c.z = FLOOR + max(h, 0.62 * r) + 7.5 * BOOM * saturate(BOOM * 0.9); return c; }
Out raw_ball(Flat a)
{
    Out o; o.c = 0; const float2 p = a.p.xy * pic.z; const float3 far_ = far_at(p); const float len = length(far_); const float3 v = far_ / len; const float end = len * share(Z.Load(int3(min(p, pic.xy - 1), 0))); o.z = end; if (BOOM < 0 || BOOM > BALL_LIFE) return o;
    const float T0 = BOOM, R = ball_r(), Rb = R * 1.25; const float3 c = ball_at() - eye.xyz; const float b = dot(c, v), dd = b * b - dot(c, c) + Rb * Rb; if (dd < 0) return o; const float h = sqrt(dd), t1 = min(b + h, end), t0 = max(b - h, 0.3); if (t1 <= t0) return o;
    const float dt = 2 * h / 26, j = jitter(a.p.xy), cool = exp(-T0 * 1.25), old = ss(1.0, BALL_LIFE, T0); float T = 1, near_ = end; float3 L = 0; const float3 S = sunc.rgb * sunc.w; const float3 above = up.rgb;
    [loop] for (int i = 0; i < 27; i++) {
        const float t = t0 + (i + j) * dt; if (t > t1 || T < 0.02) break; const float3 q = (v * t - c) / R; const float r = length(q); if (r > 1.25) continue;
        /* it rolls outwards: the noise wanders from the middle to the edge, large lumps with small ones on them */
        const float3 d = q / max(r, 0.05); const float3 w = q * (1.05 - 0.10 * T0) - d * (T0 * 0.10); const float4 n0 = N.SampleLevel(wr, w * 0.27 + SEED, 0), n1 = N.SampleLevel(wr, w * 0.74 + (n0.gbr - 0.5) * 0.26 - float3(0, 0, T0 * 0.05), 0), n2 = N.SampleLevel(wr, w * 1.90 + (n1.brg - 0.5) * 0.22 - float3(0, 0, T0 * 0.12), 0);
        const float lump = n0.r * 0.50 + n1.r * 0.32 + n2.g * 0.18, body = 1.02 - r + (lump - 0.52) * (1.25 + 1.30 * old) - 0.30 * old + 0.18 * T0 * d.z * saturate(T0); const float dens = ss(0, 0.20, body) * (1 - old * ss(0.72, 0.40, lump)) * (1 - 0.94 * old); if (dens < 0.004) continue;
        const float hot = saturate((body * 0.95 + (lump - 0.45) * 0.9 + 0.30) * (0.25 + 0.95 * cool) + 0.35 * exp(-T0 * 14) - 0.13 * T0); const float burn = ss(0.16, 0.42, hot);
        /* smoke: dark, brown, lit by the sky, the sun on its upper side and by the fire beneath */
        const float side_ = saturate(0.5 + 0.5 * dot(d, sun.xyz) + (0.5 - n1.g) * 0.9); const float3 lit = float3(0.170, 0.142, 0.125) * (above * (0.60 + 0.45 * d.z) + S * side_ * side_ * 0.75) + fire(0.35) * 0.05 * cool; const float close_ = saturate((t - 6) / 40), clear_ = close_ * close_ * close_;      /* thin before the eye: who is thrown out of it flies through it, and has to see his car and the road */
        const float k = exp(-dens * dt * (0.55 + 1.6 / R) * clear_); L += T * (1 - k) * lerp(lit, fire(hot) * (0.55 + 0.75 * n2.r) * 1.15, burn); if (dens * clear_ > 0.4) near_ = min(near_, t); T *= k;
    }
    L += (PALE * 4.0 + fire(0.9)) * exp(-T0 * 16) * ss(1.25, 0.2, length(cross(c, v)) / R) * T;      /* the flash */
    o.c = float4(L, 1 - T); o.z = float2(end, near_); return o;
}
/* ---- the jet of the turbine: hard, narrow and white hot where it leaves, with the bright diamonds of a gas that is faster than sound, then it widens and rolls ---- */
float jet_wide(float u) { return 1.12 + 3.3 * pow(ss(0.06, 1.05, u), 1.15); }
Out raw_jet(Flat a)
{
    Out o; o.c = 0; const float2 p = a.p.xy * pic.z; const float3 far_ = far_at(p); const float len = length(far_); const float3 v = far_ / len; const float end = len * share(Z.Load(int3(min(p, pic.xy - 1), 0))); o.z = end; const float LL = jway.w * jmore.w; if (LL < 0.3) return o;
    const float3 n = jway.xyz, m = eye.xyz - jet.xyz; const float vn = dot(v, n), mn = dot(m, n); const float3 d = v - n * vn, k_ = m - n * mn; const float R = 5.6 + length(jbend.xyz) * LL * LL, A = max(dot(d, d), 1e-5), B = dot(d, k_), CC = dot(k_, k_) - R * R, D_ = B * B - A * CC; if (D_ < 0) return o;
    float t0 = (-B - sqrt(D_)) / A, t1 = (-B + sqrt(D_)) / A; { const float x0 = (-0.2 - mn) / (abs(vn) < 1e-4 ? 1e-4 : vn), x1 = (LL * 1.22 - mn) / (abs(vn) < 1e-4 ? 1e-4 : vn); t0 = max(t0, min(x0, x1)); t1 = min(t1, max(x0, x1)); } t0 = max(t0, 1.5); t1 = min(t1, end); if (t1 <= t0) return o;
    const float dt = max((t1 - t0) / 30, 0.17), j = jitter(a.p.xy), now = jmore.x, h0 = jet.w, on = ss(0.35, 0.9, h0), aside = 1 - ss(0.45, 0.93, abs(vn)); float T = 1, near_ = end; float3 L = 0; const float3 s1 = normalize(abs(n.z) < 0.9 ? cross(n, float3(0, 0, 1)) : cross(n, float3(1, 0, 0))), s2 = cross(n, s1);
    [loop] for (int i = 0; i < 30; i++) {
        const float t = t0 + (i + j) * dt; if (t > t1 || T < 0.03) break; const float3 P = m + v * t; const float x = dot(P, n), u = x / LL; const float3 q = P - n * x - jbend.xyz * x * x; const float2 g = float2(dot(q, s1), dot(q, s2)); const float r = length(g), wide = jet_wide(u), e0 = r / wide; if (e0 > 1.75 || x < -0.2) continue;
        /* lumps that grow with the jet, the fine ones bent by the large ones and drawn out along it, all of them carried along */
        const float4 n0 = N.SampleLevel(wr, float3(g * 0.115, x * 0.040 - now * 4.1 + SEEDJ), 0); const float3 w = (n0.gbr - 0.5) * 0.30; const float4 n1 = N.SampleLevel(wr, float3(g * 0.32, x * 0.085 - now * 8.8) + w, 0), n2 = N.SampleLevel(wr, float3(g * 0.90, x * 0.20 - now * 19) + w * 2.4 + (n1.brg - 0.5) * 0.30, 0), n3 = N.SampleLevel(wr, float3(g * 2.3, x * 0.46 - now * 41) + (n2.gbr - 0.5) * 0.5, 0);
        const float loose = ss(0.04, 0.55, u), fine = (n2.r - 0.5) * 0.65 + (n3.r - 0.5) * 0.40, lump = (n0.r - 0.5) * 0.95 + (n1.r - 0.5) * 0.90 + fine * 0.75, edge = e0 + lump * (0.24 + 1.20 * loose) - 0.12 * loose, inner = 1 - edge;
        const float tail = ss(1.18, 0.50, u + (n0.a - 0.5) * 0.50 + (n1.b - 0.5) * 0.30), f = ss(-0.02, 0.12 + 0.08 * loose, inner) * tail; const float tri = 1 - abs(2 * frac(x / 2.9 + 0.28) - 1), knot = ss(0.02, 0.38, tri * 0.95 - e0 * 0.92) * exp(-x / 8.5) * ss(LL * 0.72, LL * 0.30, x) * (0.75 + 0.5 * n2.r) * lerp(0.05, 1, aside), core = exp(-e0 * e0 * 5) * exp(-x / (LL * 0.36)) * lerp(0.55, 1, aside);
        const float hot = saturate(0.12 + lerp(0.30, 0.50, aside) * saturate(1 - e0) * (1 - 0.35 * u) + 0.42 * inner * (1 - 0.5 * u) + lerp(1.25, 0.95, aside) * fine + lerp(0.75, 0.45, aside) * (n1.g - 0.5) + 0.16 * core - 0.30 * u * u) * lerp(0.62, 1, on); const float dens = f * (0.35 + 2.6 * ss(0.02, 0.40, inner + fine * 0.8)) + core * 0.35 + knot * 1.9, clear_ = ss(3.5, 13.0, t);      /* thin right before the eye: its driver looks along it */
        float3 col = lerp(DEEP * 2 + RED * 1.3 * hot, fire(hot) * (1.10 + 0.35 * core), on); col = lerp(col, lerp(PALE * 1.8, float3(8.5, 6.6, 4.2) * disp.rgb, on), saturate(knot)); const float k = 1 - exp(-dens * dt * 0.72 * clear_); L += T * k * col; if (f > 0.4) near_ = min(near_, t); T *= 1 - k;
    }
    o.c = float4(L * (0.8 + 0.2 * FIRE), (1 - T) * 0.82); o.z = float2(end, near_); return o;
}
/* ---- puffs of dust and smoke, soft pictures that look at the eye, lit as the scene is ---- */
#define PF_DRAG 48
#define PF_RING 136
#define PF_JET 176
struct Puff { float4 p : SV_Position; float2 u : U; float2 w : W; nointerpolation float4 k : K; nointerpolation float3 c : C; nointerpolation float2 d : D; };      /* w: how far away its middle is, its radius; k: how thick, a number of its own, red light, orange light on it */
float ring_r() { return 3 + 62 * (1 - exp(-2.9 * max(BOOM, 0))); }
Puff vs_puff(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Puff o; o.p = float4(0, 0, -2, 1); o.u = 0; o.w = 0; o.k = 0; o.c = 0; o.d = 0; float3 P; float R, thick, red = 0, orange = 0; const float3 r = hash3(k * 3.13 + SEED * 57 + 1);
    if (k < PF_DRAG) { const float4 g = drag[k / 2]; if (g.w < 0) return o; const float u = g.w / 1.7; if (u >= 1) return o; const float2 e = normalize(heldv.xy + 1e-3); P = float3(g.xy + float2(-e.y, e.x) * ((k & 1) ? 3.0 : -3.0) + (r.xy * 2 - 1) * 1.2, g.z + 0.5 + 2.2 * u + r.z); R = 1.0 + 3.6 * sqrt(u) + r.x; thick = 0.62 * (1 - u) * (1 - u) * ss(0, 0.06, u); red = 1.4 * exp(-dot(P - held.xyz, P - held.xyz) / 90) + 0.25 * lash.w; o.c = float3(0.36, 0.30, 0.235); }
    else if (k < PF_RING) { if (BOOM < 0) return o; const float t = BOOM - 0.05 * r.y, u = t / 1.8; if (u <= 0 || u >= 1) return o; const float n = PF_RING - PF_DRAG, a = (k - PF_DRAG + r.x) / n * TAU, rr0 = ring_r(); R = (1.4 + 5.6 * sqrt(u)) * (0.70 + 0.6 * r.y); const float rr = max(rr0 * (1 - 0.20 * r.z * saturate(t * 3)) - R * 0.85, 0); P = float3(at.xy + float2(cos(a), sin(a)) * rr, 0); P.z = ground(P.xy) + 0.6 + 3.2 * u * r.y; thick = 0.62 * pow(1 - u, 1.8) * ss(0, 0.05, u); red = 1.6 * exp(-t * 3.2); orange = 1.2 * exp(-t * 2.4) / (1 + rr * rr * 0.004); o.c = float3(0.36, 0.30, 0.235); }
    else { if (jmore.w <= 0.1) return o; const float life = 0.75 + 0.5 * r.x, x = eye.w / life + r.y, t = frac(x) * life, u = t / life; const float3 g = hash3(floor(x) * 3.1 + k); if (jmore.x < t) return o; const float l = jway.w * jmore.w * (0.72 + 0.30 * g.x); P = jet.xyz + jway.xyz * (l + 26 * (1 - exp(-1.6 * t)) / 1.6) + jbend.xyz * l * l - speed.xyz * t + (g - 0.5) * float3(2.4, 2.4, 1.6) + float3(0, 0, 3.4 * t); R = 1.8 + 5.6 * u; thick = 0.55 * jet.w * (1 - u) * (1 - u) * ss(0, 0.12, u); orange = 0.9 * exp(-t * 4); o.c = float3(0.13, 0.115, 0.105); }
    const float3 e = P - eye.xyz; const float away = length(e); if (away < R * 0.6 + 1) return o; const float2 q = QUAD[i % 6]; const float3 s = normalize(cross(e, float3(0, 0, 1))), v = cross(s, e / away); const float w = r.x * TAU + eye.w * (r.y - 0.5) * 0.9; const float2 g = float2(q.x * 2 - 1, q.y);
    P += (s * g.x + v * g.y) * R; o.p = on_screen(P); o.u = rot(g, w); o.w = float2(away, R); o.k = float4(thick * ss(R * 0.6 + 2, R * 1.4 + 12, away), r.z + k * 0.31, red, orange); o.d = rot(float2(dot(sun.xyz, s), dot(sun.xyz, v)) * sun.w * sunc.w + float2(0, 0.6), w); o.d /= max(length(o.d), 1e-3); return o;
}
Out raw_puff(Puff i)
{
    Out o; const float2 px = i.p.xy * pic.z; const float3 far_ = far_at(px); const float end = length(far_) * share(Z.Load(int3(min(px, pic.xy - 1), 0))); o.z = end; const float r2 = dot(i.u, i.u); if (r2 >= 1) { o.c = 0; return o; } const float bulge = sqrt(1 - r2);
    const float3 w0 = float3(i.u * 0.26 + i.k.y, i.k.y * 0.7 + eye.w * 0.05); const float4 n = N.SampleLevel(wr, w0, 0); const float3 w1 = float3(i.u * 0.62 + i.k.y * 1.7 + (n.gb - 0.5) * 0.25, i.k.y + eye.w * 0.09), w2 = float3(i.u * 1.45 - i.k.y * 1.1 + (n.rg - 0.5) * 0.45, i.k.y + eye.w * 0.16); const float4 n1 = N.SampleLevel(wr, w1, 0), n2 = N.SampleLevel(wr, w2, 0); const float lump = n.r * 0.42 + n1.r * 0.36 + n2.g * 0.22, body = bulge + (lump - 0.60) * 2.0; const float a = saturate(body * 1.2) * ss(0, 0.45, 1 - r2) * i.k.x * saturate((end - i.w.x) / (i.w.y * 0.5) + 0.35);
    /* the light comes from above: where it gets thinner upwards it is lit */
    const float2 l = float2(i.d.x, i.d.y) * 0.16; const float lit_ = saturate(0.5 + (lump - (N.SampleLevel(wr, w0 + float3(l * 0.26, 0), 0).r * 0.42 + N.SampleLevel(wr, w1 + float3(l * 0.62, 0), 0).r * 0.36 + n2.g * 0.22)) * 4.0 + 0.30 * dot(i.u, i.d)); const float3 lit = i.c * (sunc.rgb * sunc.w * (0.10 + 0.62 * lit_) + lerp(dn.rgb, up.rgb, 0.35 + 0.6 * lit_) * 0.95) + i.c * (LIGHT * i.k.z * 2.2 + fire(0.5) * i.k.w * 1.6) * (0.5 + n1.r); o.c = float4(lit * a, a); return o;
}
/* the sixteen places a ray can begin at, together: each of the small picture's points takes the mean of the 4 x 4 round it that lie on the same surface */
float4 raw_soft(Flat a)
{
    const int2 p = (int2)a.p.xy; const float end = D.Load(int3(p, 0)).x; float4 s = 0; float W = 0;
    [unroll] for (int y = -2; y < 2; y++) [unroll] for (int x = -2; x < 2; x++) { const int2 q = clamp(p + int2(x, y), (int2)part.xy, (int2)part.zw - 1); const float w = 1 / (0.03 * end + 1e-3 + abs(D.Load(int3(q, 0)).x - end)); s += C.Load(int3(q, 0)) * w; W += w; } return s / W;
}
/* the small picture at a pixel of the scene: of its four neighbours those count whose surface lies as far away as this pixel's */
float4 small_at(float2 p, float end)
{
    const float2 q = p / pic.z - 0.5, f = frac(q); const int2 b = (int2)floor(q); float4 s = 0; float W = 0; [unroll] for (int i = 0; i < 4; i++) { const int2 o = int2(i & 1, i >> 1), g = clamp(b + o, (int2)part.xy, (int2)part.zw - 1); const float w = (i & 1 ? f.x : 1 - f.x) * (i >> 1 ? f.y : 1 - f.y) / (0.02 * end + 1e-3 + abs(D.Load(int3(g, 0)).x - end)); s += C.Load(int3(g, 0)) * w; W += w; } return s / max(W, 1e-6);
}
float4 raw_over(Flat a) { const float4 s = small_at(a.p.xy, length(far_at(a.p.xy)) * share(Z.Load(int3(a.p.xy, 0)))); return s; }
/* the hot air round the jet and beyond its end: what stands behind it trembles. SC: a copy of this part of the scene */
float4 raw_air(Flat a)
{
    const float2 p = a.p.xy; const float LL = jway.w * jmore.w; const float3 far_ = far_at(p), v = normalize(far_), n = jway.xyz, m = eye.xyz - jet.xyz; const float end = length(far_) * share(Z.Load(int3(p, 0))), b = dot(v, n), e = dot(m, n), t0 = clamp((b * e - dot(m, v)) / max(1 - b * b, 1e-3), 0, end), x = clamp(e + b * t0, 0, LL * 1.35); const float3 c = jet.xyz + n * x + jbend.xyz * x * x; const float t = clamp(dot(c - eye.xyz, v), 0, end); const float3 P = eye.xyz + v * t; const float3 q0 = P - c; const float r = length(float3(q0.xy, q0.z > 0 ? q0.z * 0.62 : q0.z)), wide = 1.9 + 4.4 * x / max(LL, 1);      /* it rises */
    const float s = exp(-r * r / (wide * wide) * 1.3) * ss(0, 2.5, x) * ss(LL * 1.36, LL * 0.9, x) * ss(0.2, 0.9, jmore.w) * ss(3, 10, t) * ss(0, 3, end - t); clip(s - 0.02);
    const float px = t * length(ry.xyz) / length(r0.xyz + rx.xyz * pic.x * 0.5 + ry.xyz * pic.y * 0.5); const float4 n1 = N.SampleLevel(wr, P * 0.105 - n * jmore.x * 2.3, 2.4), n2 = N.SampleLevel(wr, P * 0.27 - n * jmore.x * 4.7 + 0.4, 2.4); const float2 o = clamp(((n1.rg - 0.5) * 1.5 + (n2.br - 0.5) * 0.6) * s * lerp(0.22, 1, 1 - b * b) / max(px, 1e-4), -24, 24); const float4 held_ = sweep.z > 0 ? sweep : view; const float2 q = clamp(p + o, held_.xy + 1, held_.zw - 1);
    clip(length(far_at(q)) * share(Z.Load(int3(q, 0))) - t + 1); return float4(SC.SampleLevel(cl, q / pic.xy, 0).rgb, 1);
}
/* ================================================================== its light on the world. The scene is multiplied by k and c is added: what is lit keeps its own colour */
struct Lay { float4 c : SV_Target0; float4 k : SV_Target1; };
float reach(float d, float R) { const float x = d / (R * R), y = saturate(1 - x * x); return y * y; }      /* nothing any more R feet away: skull_where of rsx_skull.h draws no further */
float falls(float3 n, float3 a, float d, float wrap) { return saturate(dot(n, a) / sqrt(d) * (1 - wrap) + wrap); }
Lay raw_light(Flat a_)
{
    Lay o; o.c = 0; o.k = 1; const float z = Z.Load(int3(a_.p.xy, 0)); if (z > 0.99999) return o; const float3 far_ = far_at(a_.p.xy); const float len = length(far_), sz = share(z); const float3 P = eye.xyz + far_ * sz, v = -far_ / len; float3 add = 0, mul = 1, l = 0; float3 n;
    {   /* which way the surface looks: from its neighbours, those on the same surface */
        const float2 q = a_.p.xy; const float3 m = far_ * sz, e = far_at(q - float2(1, 0)) * share(Z.Load(int3(q - float2(1, 0), 0))), r = far_at(q + float2(1, 0)) * share(Z.Load(int3(q + float2(1, 0), 0))), u = far_at(q - float2(0, 1)) * share(Z.Load(int3(q - float2(0, 1), 0))), w = far_at(q + float2(0, 1)) * share(Z.Load(int3(q + float2(0, 1), 0)));
        const float3 dx = abs(dot(e - m, e - m)) < abs(dot(r - m, r - m)) ? m - e : r - m, dy = abs(dot(u - m, u - m)) < abs(dot(w - m, w - m)) ? m - u : w - m; n = cross(dy, dx); n /= max(length(n), 1e-9); if (dot(n, v) < 0) n = -n; }
    const float S = at.w;
    [branch] if (S > 0.02) {
        const float3 a = at.xyz - P; float d = dot(a, a); l += LIGHT * FIRE * 30 * S * falls(n, a, d, 0.2) / (d + 9) * reach(d, 75);
        [branch] if (whip.w > 0) { const float3 A = root(), B = whip.xyz + float3(0, 0, 0.6), ab = B - A; const float t = saturate(dot(P - A, ab) / max(dot(ab, ab), 1e-3)); const float3 c = A + ab * t - P; d = dot(c, c); const float bright = whip.w * (0.7 + 0.6 * hash(floor(eye.w * 20))); const float own_ = held.w > 0 ? ss(held.w * 0.45, held.w * 0.75, length(P - held.xyz)) : 1; l += LIGHT * bright * 52 * falls(n, c, d, 0.3) / (d + 5) * lerp(0.16, 1, own_) * reach(d, 58); const float3 e = B - P; d = dot(e, e); l += LIGHT * bright * 22 / (d * d * 0.14 + d + 1) * lerp(0.25, 1, own_) * reach(d, 58); }
        { const float3 q = to_own(P - at.xyz) / S; if (dot(q, q) < 25 && dist(q) < 0.10) l *= 0.10; }      /* the bone has all its light already */
        /* where its far end ran over the ground, that glows a moment */
        [branch] if (whip.w > 0 && held.w <= 0 && abs(sweep.x) > 3) { const float2 g = P.xy - at.xy, w = whip.xy - at.xy; const float r = length(g), Rw = length(w), h = P.z - ground(P.xy); if (abs(r - Rw) < 2.5 && abs(h) < 1.5 && whip.z - ground(whip.xy) < 5) { float da = atan2(w.y, w.x) - atan2(g.y, g.x); da = (sweep.x < 0 ? -da : da); da -= TAU * floor(da / TAU); const float age = da / abs(sweep.x), n1 = N.SampleLevel(wr, float3(P.xy * 0.35, 0.3), 0).b; add += lerp(RED, PALE, exp(-age * 30)) * 1.5 * exp(-age * 15) * exp(-pow((r - Rw + (n1 - 0.5) * 1.1) * 3.4, 2)) * ss(45, 12, length(speed.xy)); } }
        /* the skull's shade on the ground */
        [branch] if (sunc.w * sun.w > 0.05) { const float3 q0 = to_own(P - at.xyz) / S, l0 = to_own(sun.xyz); const float b = -dot(q0, l0); if (b > 0) { const float3 q1 = q0 + l0 * b - float3(0, 0, 0.7); float x = max(b - 3.4, 0.1), sh = 1; if (dot(q1, q1) < 13) { [loop] for (int k = 0; k < 9; k++) { const float g = dist(q0 + l0 * x); sh = min(sh, 0.12 + 5 * max(g, 0) / (0.6 + 0.05 * x)); x += clamp(g, 0.25, 1.2); if (x > b + 3.6) break; } mul *= 1 - (1 - saturate(sh)) * sun.w * sunc.w * 0.8 * min(S, 1); } } }
    }
    /* the caught car glows all over, its edges most, and light creeps over it */
    [branch] if (held.w > 0 && lash.w > 0) {
        const float3 a = P - held.xyz; const float d = length(a * float3(1, 1, 1.25)), body = ss(held.w * 0.62, held.w * 0.46, d) * ss(0.15, 0.7, P.z - more.w) * (1 - ss(0.70, 0.88, n.z) * ss(0.5, -0.7, P.z - held.z)); [branch] if (body > 0) { const float nv = saturate(dot(n, v)), st = floor(eye.w * 20); const float3 j_ = hash3(st * 1.7) * 0.21; const float4 n1 = N.SampleLevel(wr, a * 0.050 + j_, 0), n2 = N.SampleLevel(wr, a * 0.105 - j_ + (n1.gbr - 0.5) * 0.10, 0); const float vein = (pow(saturate(1 - abs(2 * n1.r - 1)), 22) * ss(0.42, 0.60, n2.g) + 0.7 * pow(saturate(1 - abs(2 * n2.r - 1)), 26) * ss(0.45, 0.62, n1.g)), beat_ = 0.8 + 0.4 * hash(floor(eye.w * 20) + 3); l *= 1 - 0.55 * body; add += body * lash.w * beat_ * (RED * (0.006 + 0.55 * pow(1 - nv, 5)) + lerp(RED, PALE, 0.7) * vein * 1.6); l += LIGHT * 0.30 * body * lash.w * beat_; }      /* its own paint stays to be seen between them */
        l += LIGHT * lash.w * 34 * falls(n, -a, dot(a, a), 0.25) / (dot(a, a) + 14) * (1 - body) * reach(dot(a, a), 58);
        [branch] if (heldv.w + drag[0].w >= 0 && P.z - more.w < 2 && d < 90) {      /* where its wheels were dragged the road is torn and still hot */
            float hot = 0, dark = 0; const float n1 = N.SampleLevel(wr, float3(P.xy * 0.23, 0.6), 0).r; [loop] for (int k = 0; k < 23; k++) { const float4 A = drag[k], B = drag[k + 1]; if (B.w < 0) break; const float2 e = B.xy - A.xy, g = P.xy - A.xy; const float ll = max(dot(e, e), 1e-3), al = sqrt(ll), t = dot(g, e) / ll; if (t < -0.02 || t > 1.02 || abs(P.z - lerp(A.z, B.z, t)) > 0.8) continue; const float s_ = (g.y * e.x - g.x * e.y) / al, y = abs(s_) - 2.9; if (abs(y) > 0.8) continue;
                const float age = lerp(A.w, B.w, t), lng = dot(P.xy, e / al), n4 = ss(0.36, 0.62, N.SampleLevel(wr, float3(s_ * 0.10, lng * 0.075, 0.1), 0).r), n2 = N.SampleLevel(wr, float3(s_ * 0.85 + n1 * 0.35, lng * 0.034, 0.3), 0).g, n3 = N.SampleLevel(wr, float3(s_ * 2.1, lng * 0.080, 0.7), 0).r, w = ss(0.60, 0.30, abs(y) + (n1 - 0.5) * 0.35); dark = max(dark, w * ss(2.4, 1.6, age) * (0.55 + 0.6 * n2)); hot = max(hot, w * (0.12 * exp(-age * 5) + (1.7 * ss(0.54, 0.74, n2) + 1.5 * ss(0.57, 0.72, n3)) * (0.12 + 1.0 * n4) * exp(-age * 2.6))); }
            mul *= 1 - 0.70 * saturate(dark); add += lerp(RED, PALE, saturate(hot - 0.5)) * hot * 0.9; }
    }
    /* the explosion: a flash, then the fire; the wave runs over the ground */
    [branch] if (BOOM >= 0) {
        const float3 a = ball_at() - P; const float d = dot(a, a); l += (fire(0.60) * 430 * exp(-BOOM * 1.8) * (0.75 + 0.35 * FIRE) + (LIGHT * 1500 + fire(0.75) * 420) * exp(-BOOM * 8)) * falls(n, a, d, 0.25) / (d + 60) * reach(d, 215);
        const float2 g = P.xy - at.xy; const float r = length(g), h = P.z - ground(P.xy), Rr = ring_r(), n1 = N.SampleLevel(wr, float3(g * 0.10, BOOM), 0).b, x = Rr - r - (n1 - 0.5) * 0.6; if (h < 7 && x > -1.5) { const float w = exp(-max(x, 0) * 0.22) * ss(-0.5, 0.3, x) * exp(-BOOM * 1.9) * ss(7, 1.5, abs(h)), n2 = N.SampleLevel(wr, float3(g / max(r, 0.1) * 2.2, r * 0.02), 0).b; add += (RED * 1.5 * w * (0.45 + 1.1 * ss(0.35, 0.75, n2)) + PALE * 1.2 * exp(-max(x, 0) * 1.4) * w) * 0.85 * lerp(0.06, 1, ss(0.35, 0.80, n.z) * ss(1.8, 0.6, abs(h))); l += LIGHT * 5 * w * (0.35 + 0.65 * saturate(dot(n, float3(-g / max(r, 0.1), 0.35)))); }      /* it glows on the ground; what stands in its way is lit by it */
        { const float scorch = ss(13, 3, r + (N.SampleLevel(wr, float3(g * 0.05, 0.2), 0).r - 0.5) * 9) * ss(0, 0.08, BOOM) * ss(3.4, 2.4, BOOM) * ss(2.5, 0.8, abs(h)); mul *= 1 - 0.60 * scorch; }
    }
    /* the turbine: its blades glow, then the jet lights road and walls */
    [branch] if (jet.w > 0) {
        const float3 a = P - jet.xyz; const float x = dot(a, jway.xyz); const float3 q = a - jway.xyz * x; const float r = length(q); if (r < 1.9 && x > -2.4 && x < 0.7) {
            const float3 e1 = normalize(cross(jway.xyz, float3(0, 0, 1)) + 1e-5), e2 = cross(jway.xyz, e1); const float w = atan2(dot(q, e2), dot(q, e1)) / TAU, n1 = N.SampleLevel(wr, float3(w * 3 - jmore.z * 0.21, r * 0.22, 0.4), 0).r, n2 = N.SampleLevel(wr, float3(w * 9 - jmore.z * 0.33, r * 0.12, 0.8), 0).g; const float g = ss(1.75, 1.25, r) * ss(0.0, 0.40, jet.w) * (0.35 + 1.5 * ss(0.35, 0.7, n1 * 0.55 + n2 * 0.45)), deep = ss(0.3, -1.6, x);
            add += lerp(RED * 1.1, fire(0.30 + 0.45 * jet.w) * 1.4, ss(0.25, 0.8, jet.w)) * g * (0.55 + 0.45 * FIRE) * (0.75 + 0.8 * deep); }
        const float LL = jway.w * jmore.w; const float t = clamp(x, 0, LL * 0.85); const float3 c = jet.xyz + jway.xyz * (t + 0.6) + jbend.xyz * t * t - P; const float d = dot(c, c), g = jmore.w * FIRE * 1.15 * exp(-t * 0.014); l += lerp(LIGHT, fire(0.52) * 0.75, ss(0.35, 0.9, jet.w)) * (40 * g + 5.0 * ss(0, 0.35, jet.w) * exp(-t)) * falls(n, c, d, 0.3) / (d + 4.0) * reach(d, 43);
    }
    const float E = max(dot(up.rgb * 0.8 + sunc.rgb * sun.z * 0.35, LUM), 0.10 * disp.w); mul += l / E * mul; add += l * 0.020; o.k = float4(mul, 1); o.c = float4(add, 1); return o;
}
/* ================================================================== lightning */
/* An arc is a way from a to b that swings in long waves and breaks finer and finer: every sort of its breaks has its own length in feet, whatever the arc's, so that a long one is not a few straight pieces. */
struct Arc { float3 a, b, lag; float wide, strip, lit, seed, slow, rough, calm, dies; };
float kink(float x, float s) { const float i = floor(x); return lerp(hash(i * 1.371 + s), hash(i * 1.371 + 1.371 + s), x - i) * 2 - 1; }
float flow(float x, float s) { const float i = floor(x), f = x - i; return lerp(hash(i * 1.713 + s), hash(i * 1.713 + 1.713 + s), f * f * (3 - 2 * f)) * 2 - 1; }
float3 along(Arc w, float t, float finest)
{
    const float3 d = w.b - w.a; const float l = max(length(d), 1e-3); const float3 n = d / l, u = normalize(abs(n.z) < 0.9 ? cross(n, float3(0, 0, 1)) : cross(n, float3(1, 0, 0))), v = cross(n, u);
    const float x = t * l, env = w.rough * ss(0, w.calm, x) * (w.dies > 0 ? 1 : ss(0, min(2, 0.22 * l), l - x)); float2 o = 1.25 * float2(flow(x / 8.5 - eye.w * 3.1, w.slow), 0.7 * flow(x / 7.3 - eye.w * 2.6, w.slow + 37));
    float c = min(4.2, 0.55 * l), a = 0.176 * c; [loop] for (int i = 0; i < 6; i++) { if (c < finest) break; o += a * float2(kink(x / c + i * 3.3, w.seed + i * 13.7), 0.7 * kink(x / c + i * 5.1, w.seed + i * 29.3)); c *= 0.5; a *= 0.57; }
    float3 p = lerp(w.a, w.b, t) + w.lag * (4 * t * (1 - t)) + (u * o.x + v * o.y) * env; p.z = max(p.z, (held.w > 0 ? min(ground(p.xy), more.w) : ground(p.xy)) + 0.10); return p;
}
#define SEGS 96
#define BRANCHES 9
#define TWIGS 5
static const float3 HORN[7] = { float3(0.780, -0.120, 1.020), float3(1.316, -0.322, 1.152), float3(1.673, -0.504, 1.571), float3(1.701, -0.598, 2.148), float3(1.605, -0.560, 2.729), float3(1.391, -0.395, 3.252), float3(1.059, -0.150, 3.675) };
float beat(float n) { return floor(eye.w * 20 + hash(n)); }                      /* twenty new shapes a second, each arc at its own moment */
Arc whip_arc()
{
    Arc w; w.a = root(); w.b = whip.xyz; const float3 d = w.b - w.a; const float l = length(d.xy), turn = clamp(sweep.x / 12, -1, 1); w.lag = float3(-d.y, d.x, 0) * 0.13 * turn + float3(0, 0, held.w > 0 ? -0.05 * l * (1 - held.w * 0.05) : 0.11 * l); w.wide = held.w > 0 ? 0.120 : 0.175; w.strip = held.w > 0 ? 0.85 : 1.15; w.lit = whip.w * (0.82 + 0.36 * hash(beat(1))); w.seed = beat(1) * 7.7 + SEED * 100; w.slow = SEED * 50; w.rough = held.w > 0 ? 0.75 : 1; w.calm = 7; w.dies = 0; return w;
}
Arc branch(Arc m, float k)
{
    Arc w = m; const float s = beat(k) * 3.3 + k * 19.7 + SEED * 31, t = 0.16 + 0.80 * (k + hash(s)) / BRANCHES; w.a = along(m, t, 0.2); const float3 n = normalize(m.b - m.a); float3 d = n * 0.9 + (hash3(s + 5) * 2 - 1) * float3(0.95, 0.95, 0.75); d.z += held.w > 0 ? -0.10 : 0.55 * hash(s + 21); const float l = lerp(3, held.w > 0 ? 9.5 : 14, hash(s + 9)) * (1 - 0.35 * t); w.b = w.a + normalize(d) * l; w.lag = 0; w.wide = 0.045; w.strip = 0.26; w.lit = m.lit * (hash(s + 13) > 0.30 ? 0.80 : 0); w.seed = s; w.slow = s + 3; w.rough = 0.70; w.calm = 0.5; w.dies = 1; return w;
}
Arc arc_of(uint k)
{
    Arc m = whip_arc();
    if (BOOM >= 0 && k < 4 + BRANCHES + TWIGS + 2) {      /* it bursts: lightning to all sides, over the ground most */
        const float s = beat(k) * 3.1 + k * 17.3 + SEED * 41; float3 d = hash3(k * 9.1 + SEED * 60 + floor(BOOM * 9)) * 2 - 1; d.z = d.z * 0.55 - 0.10; d = normalize(d); const float l = lerp(14, 34, hash(k * 2.3 + SEED * 12)) * ss(-0.03, 0.10, BOOM); m.a = at.xyz + d * 1.2; m.b = m.a + d * l; m.b.z = max(m.b.z, ground(m.b.xy) + 0.3); m.lag = float3(0, 0, 0.10 * l); m.wide = 0.085; m.strip = 0.42; m.lit = 1.2 * exp(-BOOM * 5.5) * ss(0.55, 0.35, BOOM) * (hash(s + 3) > 0.25); m.seed = s; m.slow = s; m.rough = 1.15; m.calm = 1.5; m.dies = 1; return m;
    }
    if (k == 0) { m.wide = 0; m.strip = held.w > 0 ? 3.4 : 4.2; m.rough *= 0.28; return m; } if (k == 1) { m.strip = 0.34; return m; } if (k == 3) { m.wide = 0; m.strip = 1.05; return m; }
    if (k == 2) { m.seed += k * 41.3; m.slow += k * 7.1; m.wide = 0.040; m.strip = 0.20; m.lit *= 0.65 * (hash(beat(k) + k) > 0.2); m.rough *= 1.5; m.calm = 9; return m; }
    if (k < 4 + BRANCHES) return branch(m, k - 4);
    if (k < 4 + BRANCHES + TWIGS) { const float j = k - 4 - BRANCHES; Arc w = branch(m, j * 2); const float s = w.seed + 77 + j, t = 0.25 + 0.4 * hash(s); const float3 e = w.b - w.a; w.a = along(w, t, 0.2); w.b = w.a + normalize(normalize(e) + (hash3(s + 5) * 2 - 1) * 0.95) * length(e) * 0.45; w.wide = 0.030; w.strip = 0.20; w.lit *= 0.65; w.seed = s; w.slow = s + 1; w.rough = 0.5; return w; }
    if (k < 4 + BRANCHES + TWIGS + 2) {      /* from horn to horn, climbing */
        const float j = k - 4 - BRANCHES - TWIGS, u = eye.w * 1.15 + SEED + j * 0.5, h = frac(u), s = beat(k) * 5.1 + k, x = (0.12 + 0.86 * h) * 6; const int i = min((int)x, 5); float3 p = lerp(HORN[i], HORN[i + 1], x - i); p.x -= 0.12; m.a = at.xyz + to_world(p) * at.w; p.x = -p.x; m.b = at.xyz + to_world(p) * at.w; m.lag = az.xyz * (0.10 + 0.55 * h * h + 0.25 * (hash(s + 1) - 0.5)) * at.w; m.wide = 0.034; m.strip = 0.26; m.lit = min(speed.w, 1) * ss(0, 0.12, h) * ss(1, 0.85, h) * (0.75 + 0.5 * hash(s)) * (hash(floor(u) * 3.1 + j) > 0.25); m.seed = s; m.slow = s; m.rough = 1.15; m.calm = 0.5; return m; }
    /* over the caught car */
    const float s = beat(k) * 4.7 + k * 23.1; const float3 r = float3(0.36, 0.36, 0.15) * held.w; float3 p = hash3(s) * 2 - 1, q = p + (hash3(s + 7) * 2 - 1) * 1.3; p = normalize(p + 1e-3); q = normalize(q + 1e-3); m.a = held.xyz + p * r; m.b = held.xyz + q * r; m.lag = normalize(p + q + 1e-3) * r * 0.35; m.wide = 0.036; m.strip = 0.24; m.lit = lash.w * (hash(s + 3) > 0.25 ? 1 : 0); m.seed = s; m.slow = s; m.rough = 0.45; m.calm = 0.3; m.dies = 0; return m;
}
#define ARCS (4 + BRANCHES + TWIGS + 2 + 10)
struct Bolt { float4 p : SV_Position; float3 u : U; float2 w : W; nointerpolation float k : K; };      /* u: across -1..1, how bright, how wide the core is of all; w: how far away, along 0..1; k: 0 a glow only, 1 with its core, 2 a ball of light, 3 the glow of an eye */
/* where the caught car's body stands before this place, the arc creeps over it; w: does it */
float4 on_body(float3 p)
{
    const float4 c = on_screen(p); if (c.w < 1) return float4(p, 0); const float2 px = view.xy + (c.xy / c.w * float2(0.5, -0.5) + 0.5) * (view.zw - view.xy); if (any(px < view.xy) || any(px >= view.zw)) return float4(p, 0); const float3 f = far_at(px); const float3 q = eye.xyz + f * share(Z.SampleLevel(cl, px / pic.xy, 0)); return length((q - held.xyz) * float3(1, 1, 1.25)) < held.w * 0.60 && q.z > more.w + 0.35 ? float4(q - normalize(f) * 0.12, 1) : float4(p, 0);
}
Bolt vs_bolt(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Bolt o; o.p = float4(0, 0, -2, 1); o.u = 0; o.w = 0; o.k = 1; const float2 q = QUAD[i % 6];
    if (k >= ARCS + 2) {      /* a glow before its eyes, for who looks into them */
        if (i >= 6 || k >= ARCS + 4 || at.w < 0.1) return o; float3 P = at.xyz + to_world(float3(k == ARCS + 2 ? EYE.x : -EYE.x, EYE.y + 0.12, EYE.z)) * at.w; const float3 e = P - eye.xyz; const float away = length(e), R = 0.95 * at.w * (0.9 + 0.2 * FIRE), sees = ss(0.05, 0.6, dot(ay.xyz, -e / away)); const float3 s = normalize(cross(e, float3(0, 0, 1))), u = cross(s, e / away); P += s * (q.x * 2 - 1) * R + u * q.y * R; o.p = on_screen(P); o.u = float3(q.x * 2 - 1, FIRE * sees * ss(8, 40, away) * min(speed.w, 1), q.y); o.w = float2(away, 0); o.k = 3; return o;
    }
    if (k >= ARCS) {      /* the calm bright root under its chin, and the ball at the far end */
        if (i >= 6 || whip.w <= 0) return o; const bool end = k > ARCS; float3 P = end ? whip.xyz : root(); const float3 e = P - eye.xyz; const float away = length(e), R = (end ? 2.6 : 1.5 * at.w) * (0.92 + 0.16 * hash(beat(k))); const float3 s = normalize(cross(e, float3(0, 0, 1))), u = cross(s, e / away); P += s * (q.x * 2 - 1) * R + u * q.y * R; o.p = on_screen(P); o.u = float3(q.x * 2 - 1, whip.w * (end ? 1 : 0.85), q.y); o.w = float2(away, 0); o.k = 2; return o;
    }
    const bool body = k >= 4 + BRANCHES + TWIGS + 2; const uint segs = k < 4 ? SEGS : 26; const bool bursts = BOOM >= 0 && BOOM < 0.55; if (i >= segs * 6 || (body ? held.w <= 0 : !bursts && (at.w < 0.02 || (k < 4 + BRANCHES + TWIGS && whip.w <= 0)))) return o; const Arc w = arc_of(k); if (w.lit <= 0) return o;
    const bool glow_ = w.wide <= 0; const float t = (i / 6 + q.x) / segs, fine = k == 0 ? 99 : glow_ ? 2.5 : 0.09, e = (glow_ ? 5.0 : k < 4 ? 1.3 : 0.5) / segs;      /* a wide glow takes part only in the slow bends: in sharp ones it would lie over itself in stripes */ float3 P = along(w, t, fine), A = along(w, max(t - e, 0), fine), B = along(w, min(t + e, 1), fine); float on = 1; if (body) { const float4 P_ = on_body(P), A_ = on_body(A), B_ = on_body(B); P = P_.xyz; A = A_.xyz; B = B_.xyz; on = P_.w * A_.w * B_.w; if (length(B - A) > 1.5) on = 0; }
    const float3 T = B - A, v = P - eye.xyz; const float3 s = normalize(cross(T, v) + 1e-6); const float away = length(v), thin = w.dies > 0 ? 1 - 0.85 * t : 1, px = away * length(ry.xyz) / length(r0.xyz + rx.xyz * pic.x * 0.5 + ry.xyz * pic.y * 0.5);
    const float along_it = lerp(0.22, 1, ss(0.08, 0.75, length(cross(T, v)) / max(length(T) * away, 1e-6)));      /* who looks along it sees its strips on top of each other */
    const float3 whole_ = w.b - w.a; const float slim = glow_ ? 1 : lerp(0.30, 1, ss(0.10, 0.80, length(cross(whole_, v)) / max(length(whole_) * away, 1e-6)));      /* there its breaks are squeezed together: narrower, or they would be splinters */
    const float core = max(w.wide * thin * slim, px * (k == 1 ? 1.5 : 0.8)), wide = glow_ ? w.strip : max(w.strip * (0.4 + 0.6 * thin) * slim, core * 2.8); o.u = float3(q.y, w.lit * on * along_it * (w.dies > 0 ? 1 - t * t : 1) * (glow_ ? ss(1.5, 14, away) : clamp(w.wide * thin / core, 0.45, 1) * ss(1.5, 7, away)), core / wide); o.w = float2(away, t); o.k = glow_ ? 0 : 1; o.p = on_screen(P + s * q.y * wide); return o;
}
float4 raw_bolt(Bolt i)
{
    const float behind = length(far_at(i.p.xy)) * share(Z.Load(int3(i.p.xy, 0))); const float3 near__ = i.k == 1 ? 0.6 : 0.1; const float soft = saturate((behind - i.w.x) * (i.k == 1 ? 3 : 0.5) + near__.x); float3 c;
    if (i.k == 3) { const float r = length(i.u.xz); const float2 q = float2(i.u.x, i.u.z > 0 ? i.u.z * 0.55 : i.u.z); const float d = dot(q, q); c = (CORE * 1.25 * exp(-d * 210) + PALE * 0.55 * exp(-d * 60) + RED * 0.42 * exp(-r * 7)) * ss(1, 0.6, r); }
    else if (i.k == 2) { const float2 q = i.u.xz; const float r = length(q), a = atan2(q.y, q.x), ray = N.SampleLevel(wr, float3(float2(cos(a), sin(a)) * 0.40 + beat(0) * 0.37, r * 0.20), 2.2).b; c = CORE * 2.4 * exp(-r * r * 90) + PALE * 1.2 * exp(-r * 9) + RED * (0.50 * exp(-r * 4) + 1.7 * exp(-r * r * 34) * ss(0.42, 0.75, ray)); c *= ss(1, 0.6, r); }
    else { const float x = abs(i.u.x); if (i.k == 0) c = RED * (0.24 * exp(-x * x * 9) + 0.12 * (1 - x)) * (1 - x) * (1 + 0.5 * (1 - x)); else { const float y = x / i.u.z; c = (CORE * 2.0 * exp(-y * y * 2.6) + PALE * 1.7 * exp(-y * y * 0.9) + RED * 0.8 * exp(-x * 3.5)) * ss(1, 0.7, x); } }
    return float4(c * i.u.y * soft, 0);
}
/* The air it sweeps through glows a moment longer. */
struct Fan { float4 p : SV_Position; float2 u : U; float w : W; };
#define FANS 12
#define RADS 8
Fan vs_fan(uint i : SV_VertexID)
{
    Fan o; o.p = float4(0, 0, -2, 1); o.u = 0; o.w = 0; if (abs(sweep.x) < 2 || whip.w <= 0 || held.w > 0) return o; const float2 q = QUAD[i % 6]; const uint c = i / 6; const float u = (c % FANS + q.x) / FANS, a = -sweep.x * u * 0.11, r = (c / FANS + q.y * 0.5 + 0.5) / RADS; Arc w = whip_arc(); w.rough = 0; const float3 A = w.a, d = along(w, r, 99) - A; float3 P = A + float3(rot(d.xy, a), d.z); P.z = max(P.z, ground(P.xy) + 0.1); o.u = float2(u, r); o.w = length(P - eye.xyz); o.p = on_screen(P); return o;
}
float4 raw_fan(Fan i)
{
    const float behind = length(far_at(i.p.xy)) * share(Z.Load(int3(i.p.xy, 0))), soft = saturate((behind - i.w) * 0.7) * ss(3, 14, i.w); const float4 n = N.SampleLevel(wr, float3(i.u.y * 3.1, i.u.x * 0.10 + eye.w * 0.6, SEED), 0); return float4(RED * 0.42 * pow(saturate(1 - i.u.x), 2.5) * i.u.y * i.u.y * ss(1.0, 0.96, i.u.y) * (0.45 + 0.9 * n.b) * whip.w * soft, 0);
}
/* ================================================================== sparks: each has its own birth and its own way, worked out from the time alone */
struct Spark { float4 p : SV_Position; float2 u : U; float3 c : C; float w : W; };
#define SP_WHIP 140
#define SP_EMBER 230
#define SP_HELD 430
#define SP_BOOM 640
Spark vs_spark(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Spark o; o.p = float4(0, 0, -2, 1); o.u = 0; o.c = 0; o.w = 0; float life, bright = 1, wide = 0.021, drag_ = 1.2, g = 30, stretch = 1 / 26.0; float3 p, v; const float2 q = QUAD[i % 6];
    const bool jet_ = jet.w > 0; if (jet_) { if (k >= 170 || jmore.w <= 0.05) return o; life = 0.25 + 0.75 * hash(k + 0.7) * hash(k + 5.7); }
    else if (k < SP_WHIP) { if (whip.w <= 0 || held.w > 0) return o; life = 0.30 + 0.35 * hash(k + 0.7); }
    else if (k < SP_EMBER) { if (at.w < 0.1) return o; life = 0.8 + 0.9 * hash(k + 0.7); }
    else if (k < SP_HELD) { if (held.w <= 0 || lash.w <= 0) return o; life = 0.35 + 0.45 * hash(k + 0.7); }
    else { if (BOOM < 0) return o; life = 0.7 + 1.7 * hash(k + 0.7) * hash(k + 5.7); if (BOOM >= life) return o; }
    float x = eye.w / life + hash(k + 3.1), n = floor(x), t = (x - n) * life; if (k >= SP_HELD) { t = BOOM; n = 0; } const float s = k * 7.13 + n * 3.77 + (k >= SP_HELD ? SEED * 300 : 0); const float3 r = hash3(s), r2 = hash3(s + 411);
    if (jet_) { if (jmore.x < t + 0.3) return o; const float3 d = normalize(r * 2 - 1); p = jet.xyz - speed.xyz * t + d * 0.9; v = speed.xyz + jway.xyz * (70 + 170 * r2.x) + d * (4 + 13 * r2.y * r2.y) + float3(0, 0, 5 * r2.z); drag_ = 1.4; g = 20; wide = 0.017; bright = 0.9 * jmore.w * ss(9, 26, length(p + v * t - eye.xyz)); stretch = 1 / 60.0; }
    else if (k < SP_WHIP) { if (AGE < t + 0.2) return o; const float a = -sweep.x * t; const float2 d = rot(whip.xy - at.xy, a); p = float3(at.xy - speed.xy * t + d * (0.97 + 0.04 * r.x), 0); p.z = ground(p.xy) + 0.15; if (whip.z - ground(whip.xy) > 5) return o; const float2 e = normalize(float2(-d.y, d.x)) * sign(sweep.x); v = float3(e * (18 + 30 * r.x) + (r2.xy * 2 - 1) * 14, 6 + 20 * r.y * r.y); }
    else if (k < SP_EMBER) { if (AGE < t) return o; const float3 d = normalize(r * 2 - 1); p = at.xyz - speed.xyz * t + to_world(d * float3(1.2, 1.4, 1.6) + float3(0, 0, 0.6)) * at.w; v = speed.xyz * 0.3 + d * 2.5 + float3(0, 0, 4 + 5 * r2.x) + 2.5 * float3(sin(eye.w * 5 + k), cos(eye.w * 4.3 + k), 0); g = -2; drag_ = 0.8; wide = 0.020; bright = 0.8 * ss(7, 32, length(p + v * t - eye.xyz)); stretch = 1 / 36.0; }
    else if (k >= SP_HELD) { float3 d = r * 2 - 1; d.z = d.z * 0.8 + 0.25; d = normalize(d); p = at.xyz + d * 2; v = d * (35 + 95 * r2.x * r2.y) + float3(0, 0, 12 * r2.z); drag_ = 1.6; g = 26; wide = 0.045; bright = 1.3; stretch = 1 / 30.0; }
    else { const bool wheel = k % 2 == 0 && heldv.w > 0.05; const float3 d = normalize(r * 2 - 1); if (wheel) { const float2 e = normalize(heldv.xy + 1e-3); p = float3(held.xy - heldv.xy * t + float2(-e.y, e.x) * (r.x > 0.5 ? 3.2 : -3.2) + e * (r.y - 0.5) * held.w * 0.6, more.w + 0.15); v = float3(heldv.xy * 0.25 - e * 10 * r2.x + (r2.xy * 2 - 1) * 9, 5 + 16 * r2.z * r2.z); bright = heldv.w; } else { p = held.xyz - heldv.xyz * t + d * float3(0.34, 0.34, 0.14) * held.w; v = d * (8 + 18 * r2.x) + float3(0, 0, 6); bright = lash.w; } }
    /* its flight: gravity and the air */
    const float f = (1 - exp(-drag_ * t)) / drag_; float3 P = p + v * f - float3(0, 0, 0.5 * g * t * t), V = v * exp(-drag_ * t) - float3(0, 0, g * t); const float zg = ground(P.xy) + 0.05; if (P.z < zg) { P.z = zg + (zg - P.z) * 0.3; V.z = abs(V.z) * 0.3; }
    const float3 e = P - eye.xyz; const float away = length(e), px = away * length(ry.xyz) / length(r0.xyz + rx.xyz * pic.x * 0.5 + ry.xyz * pic.y * 0.5), u = t / life, own_ = 0.35 + 1.3 * hash(k * 1.9 + 0.3), w = clamp(wide * own_, px * 0.9, px * max(1.2, pic.y * 0.0017)); float3 along_ = V * stretch * (0.6 + 0.8 * own_); const float al = length(along_); along_ *= clamp(al, w * 2, px * pic.y * 0.055) / max(al, 1e-3); const float3 side = normalize(cross(along_, e) + 1e-6);
    P -= along_ * (1 - q.x); P += side * q.y * w * (0.25 + 0.75 * q.x); o.p = on_screen(P); o.u = float2(q.x, q.y); o.w = away; o.c = (jet_ || (k >= SP_HELD && k % 3 != 0) ? fire(1 - 0.75 * u) * 2.2 : lerp(lerp(CORE * 3.4, PALE * 2.8, ss(0, 0.35, u)), RED * 1.6, ss(0.3, 0.9, u))) * bright * ss(1, 0.7, u) * min(1, wide * own_ / w + 0.15) * ss(3, 14, away) * (0.6 + 0.8 * hash(floor(eye.w * 30) + k)); return o;
}
float4 raw_spark(Spark i) { const float behind = length(far_at(i.p.xy)) * share(Z.Load(int3(i.p.xy, 0))); const float x = i.u.x * i.u.x * ss(1.0, 0.90, i.u.x), y = 1 - i.u.y * i.u.y; return float4(i.c * x * y * step(i.w - 0.3, behind), 0); }
/* ================================================================== the wave: a flat ring of light red over the ground */
struct Ring { float4 p : SV_Position; float3 u : U; float w : W; };
#define RINGS 96
Ring vs_ring(uint i : SV_VertexID)
{
    Ring o; o.p = float4(0, 0, -2, 1); o.u = 0; o.w = 0; if (BOOM < 0 || BOOM > 1.6) return o; const float2 q = QUAD[i % 6]; const float a = (i / 6 + q.x) / RINGS * TAU, u = q.y * 0.5 + 0.5, R = ring_r(), r = max(R - lerp(min(R, 15), 0, u), 0); float3 P = float3(at.xy + float2(cos(a), sin(a)) * r, 0); P.z = ground(P.xy) + 0.35 + 0.25 * u; o.u = float3(u, a, R); o.w = length(P - eye.xyz); o.p = on_screen(P); return o;
}
float4 raw_ring(Ring i)
{
    const float behind = length(far_at(i.p.xy)) * share(Z.Load(int3(i.p.xy, 0))), soft = saturate((behind - i.w) * 0.6 + 0.15) * ss(2, 9, i.w); const float2 c = float2(cos(i.u.y), sin(i.u.y)); const float4 n = N.SampleLevel(wr, float3(c * i.u.z * 0.030, i.u.x * 0.35 - BOOM * 0.9), 0), n1 = N.SampleLevel(wr, float3(c * 2.6, i.u.x * 0.16 - BOOM * 1.3), 0);
    const float front = ss(1.0, 0.955, i.u.x) * exp(-(1 - i.u.x) * 9), tail = pow(saturate(i.u.x), 3) * (0.25 + 1.1 * ss(0.38, 0.75, n1.b * 0.6 + n.r * 0.4)), fade = exp(-BOOM * 2.3) * ss(1.6, 1.1, BOOM); return float4((CORE * 1.3 * front * front + RED * 1.5 * front + RED * 0.75 * tail * ss(1.0, 0.97, i.u.x)) * fade * soft, 0);
}
/* For upscalers: where something is drawn that no motion is known of, 0..1. */
float4 ps_cover(Flat a) : SV_Target { return saturate(raw_over(a).a * 1.3); }
float4 ps_cover_bone(Bone i) : SV_Target { return i.p.z <= Z.Load(int3(i.p.xy, 0)) + 2e-6 ? 0.85 : 0; }
float4 ps_cover_bolt(Bolt i) : SV_Target { return saturate(dot(raw_bolt(i).rgb / max(disp.rgb, 1e-3), 0.5)); }

/* ================================================================== what leaves for the scene
 * One value that is no number, or without end, and the title's glow spreads it over half the picture as black blocks. The skull did that under Linux with Mesa: pow(1 - x, 2.5) with an x that the
 * card had put a hair over 1 at the edge of a triangle (2026-12-25). Cards differ in that, so nothing leaves here that is not a number. By its bits: a compiler may take x != x for never. */
float4 fit(float4 c) { const uint4 b = asuint(c) & 0x7FFFFFFFu; return clamp(float4(b.x < 0x7F800000u ? c.x : 0, b.y < 0x7F800000u ? c.y : 0, b.z < 0x7F800000u ? c.z : 0, b.w < 0x7F800000u ? c.w : 0), -30000, 30000); }
float2 fit(float2 z) { const uint2 b = asuint(z) & 0x7FFFFFFFu; return clamp(float2(b.x < 0x7F800000u ? z.x : 0, b.y < 0x7F800000u ? z.y : 0), -65000, 65000); }      /* how far away something is */
float4 ps_skull(Bone i) : SV_Target { return fit(raw_skull(i)); }
Out ps_flames(Flat a) { Out o = raw_flames(a); o.c = fit(o.c); o.z = fit(o.z); return o; }
Out ps_empty(Flat a) { Out o = raw_empty(a); o.c = fit(o.c); o.z = fit(o.z); return o; }
Out ps_ball(Flat a) { Out o = raw_ball(a); o.c = fit(o.c); o.z = fit(o.z); return o; }
Out ps_jet(Flat a) { Out o = raw_jet(a); o.c = fit(o.c); o.z = fit(o.z); return o; }
Out ps_puff(Puff i) { Out o = raw_puff(i); o.c = fit(o.c); o.z = fit(o.z); return o; }
float4 ps_soft(Flat a) : SV_Target { return fit(raw_soft(a)); }
float4 ps_over(Flat a) : SV_Target { return fit(raw_over(a)); }
float4 ps_air(Flat a) : SV_Target { return fit(raw_air(a)); }
Lay ps_light(Flat a_) { Lay o = raw_light(a_); o.c = fit(o.c); o.k = fit(o.k); return o; }
float4 ps_bolt(Bolt i) : SV_Target { return fit(raw_bolt(i)); }
float4 ps_fan(Fan i) : SV_Target { return fit(raw_fan(i)); }
float4 ps_spark(Spark i) : SV_Target { return fit(raw_spark(i)); }
float4 ps_ring(Ring i) : SV_Target { return fit(raw_ring(i)); }
