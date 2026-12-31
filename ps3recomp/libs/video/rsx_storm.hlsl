// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* A tornado as a body of dust (rsx_storm.h). World in feet, z up; light as the scene of the title has it, before exposure and tone curve. rsx_storm_hlsl.h is made from this file by tools/hlsl_text.py. */
#ifndef STEPS
#define STEPS 52
#endif
cbuffer S : register(b0) {
    float4 eye;       /* w: a number for the way of the second flash */
    float4 r0, rx, ry;/* the far point behind pixel p of the scene, seen from the eye: r0 + rx * p.x + ry * p.y; 1 / (z * r0.w + rx.w) = the share of the far distance that depth z stands for; ry.w: a number for the way of the first flash */
    float4 pic, part; /* the scene: w h; z: how many of its pixels, across and down, one of the storm's own picture stands for (storm_grain); the part of that picture that the storm covers: x0 y0 x1 y1 */
    float4 view;      /* the player's part of the scene: x0 y0 x1 y1 */
    float4 vp0, vp1, vp2, vp3;      /* world to clip, row vectors */
    float4 sun;       /* towards it; w: its share of the light on level ground */
    float4 sunc, up, dn;            /* sunlight, light from above, from below; up.w dn.w: how steeply the ground rises there, in x and in y */
    float4 foot;      /* where it stands; w: its own number, 0..1 */
    float4 size;      /* height, radius at the foot, at the top, of the dust on the ground */
    float4 lean;      /* xy: how far its top is off, z: how far it winds, w: turns a second */
    float4 life;      /* seconds since it began; how much of it stands; how much of it has gone; how thick it is */
    float4 way;       /* its speed over the ground, feet a second; z: a jolt, 1 -> 0; w: seconds since it ended */
    float4 fl[2];     /* flashes inside: where, how strong */
    float4 path[16];  /* the way it came, the newest first: where, w: how fresh 1 -> 0 */
    float4 own;       /* the car it belongs to; w: how much this is the view of the one who drives it (storm_own) */
    float4 dye;       /* which pixel of GR is its own; how much a new look at the ground counts; 1: there is snow in this place */
};
Texture3D<float4> N : register(t0);      /* r billows, g cells, b fine and a broad waves */
Texture2D<float> Z : register(t1);
Texture2D<float4> C : register(t2);
Texture2D<float2> D : register(t3);      /* how far away the surface behind it is, and the dust's front */
Texture2D<float4> GR : register(t4);     /* what the ground about its foot looks like in white light, for each storm in each view; w: how sure that is; rgb times w (ps_dye) */
Texture2D<float4> SC : register(t5);     /* the scene without it, for ps_dye only */
SamplerState wr : register(s0);
SamplerState cl : register(s1);
static const float TAU = 6.2831853;


float ss(float a, float b, float x) { x = saturate((x - a) / (b - a)); return x * x * (3 - 2 * x); }
float share(float z) { return 1.0 / (z * r0.w + rx.w); }
float3 far_at(float2 p) { return r0.xyz + rx.xyz * p.x + ry.xyz * p.y; }
float hash(float n) { return frac(sin(n * 12.9898 + 4.1414) * 43758.5453); }
float2 turned(float2 q, float a) { float c = cos(a), s = sin(a); return float2(q.x * c + q.y * s, q.y * c - q.x * s); }

/* After its end the funnel stands for a second and a half, its foot goes first; the dust on the ground spreads and lies for longer. */
float over() { return saturate(way.w / 1.65); }
float spread() { return saturate(way.w / 2.4); }
float end_wave() { return way.w > 0 && way.w < 2.0 ? 0.55 + 1.55 * (1 - exp(-2.3 * way.w)) : -9; }      /* how far the wave of its end is, in widths of the skirt */
#define SKIRT (size.w * max(1.25, end_wave() + 0.32))
#define HILL float2(up.w, dn.w)
float ground(float2 p) { return foot.z + dot(p - foot.xy, HILL); }
float2 struck(uint i) { const float n = (i == 0 ? ry.w : eye.w) * 3.7 + 1; return (float2(hash(n + 1.7), hash(n + 2.9)) - 0.5) * size.y * 2.2; }      /* where a flash of lightning comes down, seen from its foot */
bool strikes(uint i) { return fl[i].w > 0 && (i == 0 ? ry.w : eye.w) >= 0; }      /* < 0: only a flash in it */
/* The sunlight at a height over its foot: how much of it reaches the foot and the top between the houses is in sunc.w (storm_of). */
float3 sunlight(float h) { return sunc.rgb * (0.12 + 0.88 * lerp(floor(sunc.w) / 63, frac(sunc.w) / 0.999, ss(size.x * 0.12, size.x * 0.5, h))); }

/* ---- its shape ---- */
float2 middle(float s)            /* of the funnel at s = 0..1 of its height, from the foot */
{
    float a = lean.z * s * (1.3 - 0.55 * s), w = life.x * 1.9 + foot.w * TAU;
    return lean.xy * s * (0.35 + 0.65 * s) + a * float2(sin(s * 5.0 - w), cos(s * 4.1 - w * 0.87 + 1.0));
}
float crown() { return saturate((size.x - 30) / 16); }      /* the small one has none */
#ifndef WANT_B
#define WANT_B 2.6
#define WANT_LO 1.6
#define WANT_HI 4.0
#endif
#define SPINS saturate((size.x - 57) / 4)      /* 1: it stands over the car itself */
float wide(float s)               /* its radius there: narrow over the foot, open on top */
{
    float g = saturate(s), r = size.y * (1 - 0.30 * ss(0, 0.14, g)) + (size.z * lerp(0.80, 0.98, crown()) - size.y * 0.70) * (0.27 * g + 0.73 * pow(g, 2.1 + 0.5 * crown()));
    r += own.w * crown() * (1 - SPINS) * (size.z * 0.24 * ss(0.17, 0.42, g) * (1 - ss(0.5, 0.95, g)) - size.y * 0.18 * (1 - ss(0.08, 0.30, g)));      /* who drives behind it sees only its lower third: it opens sooner for him, or he sees a pillar */
    return r * (1 + 0.9 * over() * over() + 0.10 * way.z) * lerp(0.35, 1, life.y);
}
static float3 CLOUD = float3(0.178, 0.168, 0.164), PALE = float3(0.335, 0.270, 0.205), EARTH = float3(0.046, 0.035, 0.027), GROUND = float3(0.265, 0.212, 0.160), LAMPS = 0;      /* dust of the ground: in the light, in its folds, close to the ground; what lamps add near the ground */
static float POWDER = 0;           /* 1: it stands on snow */
static float3 UP = up.rgb, DN = dn.rgb;      /* the light from above and from below, for the dust */
static const float3 LUM = float3(0.3, 0.6, 0.1);
/* It carries the colour of what it stands on: snow is powder, asphalt and stone grey dust, earth and grass brown dust. In a dark place, where lamps we know nothing of light up what is around it, it gets as much light as it needs to stand out before what is behind it. */
void soil()
{
    const float4 g = GR.Load(int3(dye.x, 0, 0)), b = GR.Load(int3(dye.x, 1, 0)); const float sure = saturate(g.w * 5); [branch] if (sure > 0) { float3 c = g.rgb / g.w; const float y = max(dot(c, LUM), 1e-3); c /= y;
    POWDER = dye.z * sure * lerp(0.65, 1, ss(0.050, 0.14, y)); const float green = saturate((c.g - max(c.r, c.b)) * 4), most = lerp(0.45, 0.85, POWDER), y1 = min(y, most);
    float3 d = lerp(1, clamp(c, 0.5, 1.6), 0.8); d = lerp(d, float3(1.22, 0.97, 0.73), green * (1 - POWDER) * 0.85); d *= lerp(0.200, 0.34, ss(0.12, 0.42, y1)); d = lerp(d, lerp(1, c, 0.12) * float3(0.55, 0.60, 0.66), POWDER);
    const float own_ = sure * max(POWDER, lerp(0.55, 0.9, ss(0.12, 0.35, y1))); d = lerp(GROUND, d, own_); PALE = d * float3(1.264, 1.274, 1.281); EARTH = d * float3(0.174, 0.166, 0.169) * (1 + 1.5 * POWDER); GROUND = d; CLOUD = lerp(CLOUD, float3(0.27, 0.30, 0.335), POWDER); LAMPS = up.rgb * max(y / most - 1, 0) * sure * 0.6; DN = lerp(DN, up.rgb * 0.6, 0.75 * POWDER); }      /* what comes up from snow is the light of the sky again */
    [branch] if (b.w > 0.01) {
        const float pale = dot(PALE, LUM), now = pale * dot(sunc.rgb * (0.40 * floor(sunc.w) / 63 * sun.w) + lerp(dn.rgb, up.rgb, 0.7) * 0.8, LUM), behind = b.r / b.w, all_ = b.g / b.w, want = clamp(behind * WANT_B, all_ * WANT_LO, all_ * WANT_HI);
        const float3 more = lerp(1, up.rgb / max(dot(up.rgb, LUM), 1e-3), 0.5) * (max(want - now, 0) / pale * saturate(b.w * 5)); UP += more; DN += more * 0.5;
    }
}
#define CROWN 0.875
static float FINE = 1;             /* how much of the fine noise */
static float2 NOD;                /* which way it hangs, and how much; it goes round slowly */
void nods() { float a = foot.w * TAU - life.x * 0.8; NOD = float2(cos(a), sin(a)) * 0.16; }

/* A ring of cloud that rolls over itself: q from the middle, h over the ring's height, ring its radius, w h2 how thick it is. How far inside (1 middle, 0 edge) before the noise is laid on; n: which way is out */
float roll(float2 q, float h, float r, float ring, float w, float h2, float spin, float over, float times, float seed, float lod, out float4 nz, out float3 n)
{
    float u = (r - ring) / w, v = h / h2, rho = sqrt(u * u + v * v), psi = atan2(v, u) / TAU, a = atan2(q.y, q.x) / TAU - spin - rho * 0.10;
    nz = N.SampleLevel(wr, float3(a * times, psi * 2 - over + a, rho * 0.42 + seed), lod); n = float3(q * (u / max(rho * r, 1e-3)), v / max(rho, 1e-3));
    return 1 - rho;
}
/* A wave of dust that runs out over the ground: rs how far from its foot, in widths of the skirt; t s after the start; it goes from r0 to r0 + r1 (at the pace a) and thins out (at b). */
float wave(float t, float rs, float h, float k, float4 n, float r0, float r1, float a, float b)
{
    float x = rs - r0 - r1 * (1 - exp(-a * t)) + (n.r - 0.5) * 0.42, high = k * (2.2 + 9.0 * n.g * n.g) + 0.8; return exp(-b * t) * saturate(t * 12) * ss(-0.52, -0.05, x) * (1 - ss(-0.03, 0.10, x)) * exp(-pow(abs(max(h, 0) / high), 1.6)) * ss(0.16, 0.62, n.r * 0.6 + n.g * 0.4) * 1.5;
}
struct Body { float d, pale, in_, low, cloud, off; float3 n; };       /* how dense; its colour, 0 earth .. 1 pale dust; how deep in a fold, 0..1; share of the dust from the ground, of storm cloud; about how many feet it is to thick dust; which way is out */

Body body(float3 P, float lod, bool fine)
{
    Body o; o.d = 0; o.pale = 0.5; o.in_ = 0; o.low = 0; o.cloud = 0; o.off = 4; o.n = float3(0, 0, 1);
    float age = life.x, gone = over(), k = size.x / 64, h = P.z - foot.z + 11 * k * gone * gone, H = size.x, s = h / H;
    float2 q = P.xy - foot.xy - middle(saturate(s)); float r = length(q), R = wide(s), rr = r / R;
    float an = atan2(q.y, q.x) / TAU, turns = lean.w * age;
    float top = life.y * 1.1;                                        /* it grows out of the ground */
    float rz = r / size.z, hc = h - CROWN * H - 0.12 * H * (min(rz, 1.4) - 0.6) - dot(q, NOD); bool stem = rr < 1.95 && s > -0.03 && s < 1.0, head = crown() > 0 && hc < 0.24 * H && hc > -0.38 * H && rz < 1.72 && life.y > 0.55;
    /* it comes apart: in arms, from the foot up; what is gone is not worked out any more */
    float left = 1; [branch] if (gone > 0 && (stem || head)) { left = 0; [branch] if (gone < 1) { float4 n = N.SampleLevel(wr, float3(turned(P.xy - foot.xy, -turns * 1.2) * 0.022, h * 0.022 - age * 0.05), lod); left = ss(0, 0.40, n.r * 0.75 + n.a * 0.25 + 0.60 - gone * 1.62 + (saturate(s) - 0.35) * 0.62 * gone) * (1 - gone * gone); } }
    /* the funnel: ridges and bands that race up around it */
    [branch] if (stem && left > 0) {
        float a = an - turns, up_ = h / (50 * k);
        float4 lo = N.SampleLevel(wr, float3(2 * (a - up_), a + h * 0.011, r * 0.020 + foot.w), lod + 0.7);
        float band = sin(TAU * (2 * (a - h / (52 * k)) + foot.w) + (lo.a - 0.5) * 7);      /* two arms */
        float out_ = band * 0.12 + (lo.r - 0.5) * 0.52, hi = 0.5;
        [branch] if (fine) { float4 x = N.SampleLevel(wr, float3(5 * (a - up_ * 1.10) + lo.b * 0.22, 2 * a + h * 0.034 + lo.r * 0.12, r * 0.05 + 0.37), lod + 1.0); hi = lerp(0.5, x.r * 0.6 + x.g * 0.4, FINE); out_ += (hi - 0.5) * 0.38; }
        float e = rr - out_; o.off = (e - 1.02) * R;
        float edge = 1 - ss(0.78, 1.02, e);
        float front = 1 - ss(top - 0.16, top + 0.02, s + (lo.r - 0.5) * 0.30);
        float d = edge * front * (1 - ss(lerp(0.52, 0.86, crown()), lerp(1.08, 1.0, crown()), s + (lo.g - 0.5) * 0.5 * (1 - crown()))) * lerp(0.55, 1, ss(0.15, 0.75, rr));
        /* the veil: torn sheets around it, slower */
        [branch] if (fine && e > 0.84) {
            float b = an - turns * 0.55; float4 ve = N.SampleLevel(wr, float3(2 * (b - h / (60 * k)) + 0.5, b + h * 0.014, r * 0.030 + 0.1), lod + 0.5);
            d += (1 - ss(1.0, 1.90, rr)) * ss(0.50, 0.84, ve.r * 0.7 + ve.g * 0.3) * front * 0.16 * (1 - ss(0.8, 1, s)) * FINE;
        }
        o.d = d * lerp(1.35, 0.95, saturate(s * 1.3)) * lerp(1.7, 1, crown()); o.in_ = saturate((1.14 - rr) * 1.75);
        o.pale = saturate(0.34 + 0.16 * ss(0.1, 0.8, s) + band * 0.40 + (hi - 0.5) * 1.05 + (lo.r - 0.5) * 0.9); o.n = float3(q / max(r, 0.1), -0.30); { const float his = own.w * (1 - SPINS); o.cloud = 0.75 * ss(0.30 - 0.22 * his, 0.90 - 0.35 * his, s + (lo.g - 0.5) * 0.3) * crown(); }
    }
    /* its crown: a wide disc of cloud that rolls outwards and is torn off in arms */
    [branch] if (head && left > 0) {
        float4 n; float3 dir; float ring = 0.62 * size.z * (1 + 0.45 * gone) * lerp(0.25, 1, ss(0.70, 1, life.y) * saturate(age * 0.9 - 0.15)), x1 = saturate(1.18 - rz), hh = H * (hc < 0 ? 0.095 + 0.24 * x1 * x1 : 0.185) * (1 - 0.42 * ss(0.7, 1.6, rz)), arm = cos(TAU * 2 * (an - turns * 0.42 + 0.40 * rz) + foot.w * 40);
        float c = roll(q, hc, r, ring, size.z * (0.72 + 0.17 * arm) * (1 + 0.4 * gone), hh, turns * 0.42 - rz * 0.40, age * 0.36, 2, 0.13 + foot.w, lod + 0.6, n, dir);
        if (r < ring) c = max(c, 1 - abs(hc) / hh - 0.12);
        float in_ = c + (n.r - 0.5) * lerp(1.15, 0.80, ss(0.7, 1.2, rz)) + arm * 0.26 * ss(0.5, 1.1, rz);
        [branch] if (fine) { float4 x = N.SampleLevel(wr, float3(3 * (an - turns * 0.42 + 0.40 * rz) + n.b * 0.16, hc / (0.15 * H) - age * 0.22 + n.r * 0.2, rz * 2.4 - age * 0.22), lod + 1); in_ += (x.r * 0.55 + x.g * 0.45 - 0.5) * lerp(0.70, 1.0, ss(0.6, 1.2, rz)) * FINE; n.g = lerp(n.g, x.r, FINE); }
        o.off = min(o.off, (0.06 - in_) * hh);
        float d = ss(0.06, lerp(0.48, 0.85, ss(0.8, 1.4, rz)), in_ - max(hc, 0) / hh * (0.25 + 1.1 * n.b * n.b)) * crown() * ss(0.60, 1, life.y) * 0.62 * (1 - ss(0.80, 1.52, rz + (n.a - 0.5) * 0.8));
        { float t = 0.9 * ss(-0.10, 0.10, d - o.d); o.pale = lerp(o.pale, saturate(0.50 + (n.r - 0.5) * 1.1 + (n.g - 0.5) * 0.7 + 0.12 * arm), t); o.in_ = lerp(o.in_, saturate(c * 1.55 + 0.05), t); o.n = lerp(o.n, dir, t); o.cloud = lerp(o.cloud, 1, t); } o.d = max(o.d, d);
    }
    o.d *= left;
    /* the dust it tears out of the ground: a boiling ring round the foot with jets in it, low streaks racing outwards */
    float2 g2 = P.xy - foot.xy; float rg = length(g2); h = P.z - ground(P.xy);
    [branch] if (h > -4 && rg < SKIRT && h < (rg < size.w * 1.25 ? 20 * k + 3 : 10 * k + 1)) {      /* farther out there is only the low wave of its end */
        float lies = spread(), rs = rg / size.w, w0 = age < 1.15 ? rs - 0.30 - 0.95 * (1 - exp(-2.6 * age)) : 9, w1 = rs - end_wave(), ag = atan2(g2.y, g2.x) / TAU, d = 0, c = 0; float4 n = 0.5, m = 0.5; float3 dir = float3(g2 / max(rg, 1), 0.5);
        bool waves = abs(w0 + 0.21) < 0.53 || abs(w1 + 0.21) < 0.53; o.off = h < 6 * k && (rs < 1.25 || waves) ? 0 : o.off;
        [branch] if (rs < 1.25) {
            float grow = lerp(0.3, 1, life.y) * (1 + 0.95 * lies), ax = ag - turns * 0.46;
            float jet = 0.5 + 0.5 * sin(TAU * 3 * ax + 2.1 * sin(age * 3.1 + foot.w * 9)) * sin(TAU * 2 * ax - age * 4.3 + 1.7); jet *= jet;
            c = roll(g2, h - 1.5 * k, rg, size.w * 0.40 * grow, size.w * 0.42, k * lerp(0.3, 1, life.y) * (6.8 + 8 * jet) * (1 + 0.15 * lies), turns * 0.46, age * 0.95, 4, 0.61 + foot.w, lod + 0.5, n, dir);
            float in_ = c + (n.r - 0.5) * 1.25 + 0.25 * (1 - ss(0.15, 0.5, rs)) * (1 - saturate(h / (9 * k)));
            m = N.SampleLevel(wr, float3(4 * (ag - turns * 0.40) + 0.6 * rs + n.b * 0.15, rs * 1.5 - age * 1.15, h * 0.05 + 0.2), lod + 0.6); in_ += (m.g * 0.5 + m.r * 0.5 - 0.5) * 0.7;
            o.off = min(o.off, (0.02 - in_) * 8 * k);
            d = ss(0.02 + 0.33 * lies, 0.55 + 0.40 * lies, in_) * 0.62;
            d += ss(0.42, 0.75, m.r * 0.65 + m.g * 0.35) * (1 - ss(0.72, 1.22, rs / (1 + 0.8 * lies) + (m.a - 0.5) * 0.3)) * exp(-max(h, 0) / (2.4 * k + 0.6)) * 0.55;
            d *= (1 - lies) * (1 + 0.5 * way.z) * saturate(life.y * 3) * (1 - lies * ss(1.05, 1.25, rs));
        }
        /* the waves that run out, one when it breaks loose, one when it ends: steep in front, puffs that roll */
        [branch] if (h < 12 * k + 1 && (waves || ((age < 1.15 || (way.w > 0 && way.w < 2.0)) && rs > 0.95 && rs < 1.25))) {
            float4 pf = N.SampleLevel(wr, float3(5 * ag + 0.15 * rs, rs * 1.9 - (age - 0.55 * age * age * exp(-age)) * 1.6, h * 0.055 + foot.w), lod + 0.5);
            d += age < 1.15 ? wave(age, rs, h, k, pf, 0.30, 0.95, 2.6, 2.2) * (1 - ss(0.98, 1.24, rs)) * saturate((1.15 - age) * 4) : 0; d += way.w > 0 ? wave(way.w, rs, h, k, pf, 0.55, 1.55, 2.3, 2.0) * (1 - ss(1.75, 2.2, rs)) * saturate((2.0 - way.w) * 3) : 0; { const float w = ss(0.95, 1.25, rs); n = lerp(n, pf, w); m = lerp(m, pf, w); c *= 1 - w; dir = lerp(dir, float3(g2 / max(rg, 1), 0.5), w); }
        }
        d *= ss(-3.5, -0.4, h + (n.r - 0.5) * 3);
        o.low = saturate(d / (d + o.d + 1e-4)); o.pale = lerp(o.pale, saturate(0.40 + (n.r - 0.5) * 1.1 + (m.r - 0.5) * 0.5 + 0.25 * saturate(h / (12 * k)) - 0.40 * (1 - ss(0.10, 0.45, rs))), o.low); o.in_ = lerp(o.in_, saturate(c * 1.5 + 0.1), o.low); o.n = lerp(o.n, dir, o.low); o.d += d;
    }
    o.d *= life.w;
    return o;
}
/* Whoever is close to it looks into it. x: how much of the funnel he sees, y: how much of the dust on the ground. */
float2 cut(float3 P)
{
    float2 e = foot.xy - eye.xy, k = 1, q = P.xy - foot.xy; float l = length(e), h = P.z - foot.z, side = abs(q.x * e.y - q.y * e.x) / max(l, 1), low = (1 - ss(size.y * 1.6, size.z * 1.45, side)) * (1 - ss(10, 18, h)) * max(0.70, 0.85 * ss(0.15, 0.7, way.w)); const float near = 1 - ss(46 + size.z * 0.6, 78 + size.z, l);
    /* somebody else: the dust between him and its middle is thin, so that he sees whom it carries, and the road */
    [branch] if (own.w < 1 && near + SPINS > 0) {
        float ahead = dot(q, -e / max(l, 1)), open = ss(-size.y * 0.8, size.y * 0.9, ahead) * (1 - 0.75 * ss(size.y * 1.6, size.z * 1.05, side)) * (1 - ss(7, 14, h));
        k = (1 - near * low) * min(lerp(1, 0.13, near * open), 1 - 0.62 * SPINS * ss(-size.y * 0.5, size.y * 0.5, ahead) * (1 - ss(size.y * 0.55, size.y * 1.1, side)) * (1 - ss(9, 19, h)) * ss(1, 5, h));
    }
    /* its own driver: he is in it or right behind it and always sees his car. All that is nearer than that is thin, and straight before his car next to nothing; what lies behind it stands. On the road before him the dust is low and thin, the funnel is not */
    [branch] if (own.w > 0) {
        float3 a = P - eye.xyz, c = own.xyz - eye.xyz; float L = max(length(c), 1), on = dot(a, c) / L, off = length(a - c * (on / L)) * L / max(on, 2), before = 1 - ss(max(L, 12), max(L, 12) + 5, length(a));
        float2 m = lerp(1, lerp(lerp(0.60, lerp(0.30, 0.13, SPINS), crown()), lerp(0.10, 0.04, crown()), 1 - ss(lerp(4, 6, crown()), lerp(10, 13, crown()), off)), before); m.y *= 1 - 0.9 * (1 - ss(size.z * 0.9, size.z * 2.0, side)) * (1 - ss(12, 20, h)); m.x *= lerp(0.70, 1, max(SPINS, ss(10, 30, h))); k = lerp(k, m, own.w);
    }
    return k;
}
/* How much of the sun gets to a point: through the round body at that height, seen from above, and through the crown over it. */
float to_sun(float3 P)
{
    float s = saturate((P.z - foot.z) / size.x), R = wide(s) * 0.95, dark = 0; float2 q = P.xy - foot.xy - middle(s), l = sun.xy; float ll = max(length(l), 0.05); l /= ll;
    float b = dot(q, l), c = dot(q, q) - R * R, x = b * b - c;
    if (x > 0) { x = sqrt(x); float from = max(-b - x, 0), to = -b + x; dark = max(to - from, 0) / ll * 0.135; }
    float up_ = foot.z + CROWN * size.x - P.z; if (up_ > 0) { float2 e = q + sun.xy * (up_ / max(sun.z, 0.12)); dark += 1.5 * crown() * (1 - ss(0.65, 1.30, length(e) / size.z)) * ss(0, 0.10 * size.x, up_) * ss(0.6, 1, life.y); }
    return exp(-dark * life.w * life.y * (1 - over()));
}
float3 flash(float3 P, float3 albedo)
{
    float3 o = 0; [branch] if (fl[0].w + fl[1].w > 0) {
    float3 a = P - fl[0].xyz, b = P - fl[1].xyz; a.z *= 0.45; b.z *= 0.45; float f = fl[0].w * exp(-dot(a, a) / 42) + fl[1].w * exp(-dot(b, b) / 42), g = fl[0].w / (1 + dot(a, a) / 60) + fl[1].w / (1 + dot(b, b) / 60);
    o = float3(0.56, 0.74, 1.30) * (albedo + 0.03) * (f * 0.55 + 0.06 * g); }
    return o;
}
static float AHEAD;               /* how much brighter dust is before the sun, for this ray */
static float2 WAY;                /* which way this ray goes over the ground */
float phase(float3 v, float g, float most) { return min((1 - g * g) / pow(abs(1 + g * g - 2 * g * dot(v, sun.xyz)), 1.5), most); }
float3 lit(float3 P, Body m, float lod, float seen, inout float soft)      /* soft: the shade of what is before this place, from the last one where it was looked for */
{
    float3 albedo = lerp(EARTH, PALE, m.pale); albedo = lerp(albedo, CLOUD * (0.30 + 1.15 * m.pale), m.cloud * (1 - m.low)); albedo *= 1 + 0.15 * m.low;
    float h = saturate((P.z - foot.z) / size.x), sh = 1; float3 n = normalize(m.n + 1e-4);
    [branch] if (sun.w > 0.05) {
        sh = to_sun(P); [branch] if (seen > 0 && sh > 0.02) { Body t = body(P + sun.xyz * (3.0 * size.x / 64), lod + 0.6, false); soft = lerp(soft, exp(-max(t.d - m.d * 0.30, 0) * 2.6), seen); } sh *= soft;
        sh *= 0.70 + AHEAD * sqrt(sh); sh *= 0.36 + 0.90 * saturate(dot(n, sun.xyz) * 0.5 + 0.5);
    }
    /* light from the sky: less in the folds, and under the crown */
    float under = foot.z + CROWN * size.x - P.z; float r = length(P.xy - foot.xy - lean.xy * h) / size.z; under = under > 0 ? exp(-under / (0.20 * size.x)) * (1 - ss(0.7, 1.5, r)) : 0;
    float3 amb = lerp(DN, UP, 0.40 + 0.40 * h + 0.20 * n.z) * lerp(1.10, 0.28 + 0.16 * POWDER, m.in_) * (1 - 0.55 * under * crown());
    { const float edge = 1 - abs(dot(m.n.xy, WAY)) / max(length(m.n.xy), 0.05); amb = amb * (1 + (1.8 + 1.0 * own.w * (1 - SPINS)) * edge * edge * edge * (1 - m.in_) * (1 - m.low)) + LAMPS * exp(-h * size.x / 22); }      /* its rim is brighter: it stands out before a dark sky */
    return albedo * (sunlight(P.z - foot.z) * sh + amb) + flash(P, albedo);
}
/* ================================================================== what leaves for the scene
 * One value that is no number, or without end, and the title's glow spreads it over half the picture as black blocks. The skull did
 * that under Linux (rsx_skull.hlsl), so nothing leaves here either that is not a number. */
float4 fit(float4 c) { const uint4 b = asuint(c) & 0x7FFFFFFFu; return clamp(float4(b.x < 0x7F800000u ? c.x : 0, b.y < 0x7F800000u ? c.y : 0, b.z < 0x7F800000u ? c.z : 0, b.w < 0x7F800000u ? c.w : 0), -30000, 30000); }
float2 fit(float2 z) { const uint2 b = asuint(z) & 0x7FFFFFFFu; return clamp(float2(b.x < 0x7F800000u ? z.x : 0, b.y < 0x7F800000u ? z.y : 0), -65000, 65000); }      /* how far away something is */
struct Out { float4 c : SV_Target0; float2 z : SV_Target1; };
/* The dust it leaves on its way: a chain of soft puffs, worked out at once from how near the ray comes to each. How much they cover; at: about how far away. The driver's own view stays free of it. */
float trail(float3 v, float end, out float at)
{
    float T = 1, W = 1e-4; at = 0; const float3 e = float3(1, 1, 1.55); float3 q = v * e; float vv = dot(q, q);
    [loop] for (int j = 1; j < 16; j++) {
        float w = path[j].w; if (w <= 0.28) break; float old = saturate((1 - w) / 0.72), r = size.y * (0.85 + 1.30 * sqrt(old)); float3 m = path[j].xyz + float3(0, 0, r * 0.38 - 0.6), c = (m - eye.xyz) * e; float b = dot(q, c) / vv, dd = dot(c, c) - b * b * vv;
        [branch] if (b > 14 && dd < r * r * 1.7) {
            float3 P = eye.xyz + v * b; float4 n = N.SampleLevel(wr, float3(P.xy * 0.034, P.z * 0.050 - life.x * 0.16 + 0.13 * j), 0.6);
            float a = ss(0.10, 0.85, 1.12 - dd / (r * r) * 0.85 + (n.r * 0.6 + n.g * 0.4 - 0.58) * (1.7 + 1.1 * old)) * (0.80 - 0.42 * old) * ss(0, 0.40, 1 - old) * ss(0.45, 1.15, length(path[j].xy - foot.xy) / size.w) * ss(16, 44, b) * saturate((end - b) / r + 0.55);
            T *= 1 - a; W += a; at += a * b;
        }
    }
    at /= W; return 1 - T;
}
Out march(float4 p, float3 v, float end)
{
    Out o; o.c = 0; o.z = end;
    /* where the ray is near it: an upright drum */
    float B = max(size.z * 1.75, SKIRT * 1.04) + length(lean.xy) * 0.5 + lean.z; float2 c0 = foot.xy + lean.xy * 0.5 - eye.xy;
    float A = dot(v.xy, v.xy), b = dot(v.xy, c0), c = dot(c0, c0) - B * B, x = b * b - A * c; if (x <= 0) return o;
    x = sqrt(x); float t0 = (b - x) / max(A, 1e-6), t1 = (b + x) / max(A, 1e-6);
    float steep = length(HILL), even = rsqrt(1 + steep * steep), z0 = foot.z - 4 - steep * SKIRT - eye.z, z1 = foot.z + size.x * 1.18 - eye.z, iv = 1 / (abs(v.z) < 1e-5 ? 1e-5 : v.z), a0 = z0 * iv, a1 = z1 * iv;
    t0 = max(max(t0, min(a0, a1)), 3.3); t1 = min(min(t1, max(a0, a1)), end); if (t1 <= t0) return o;
    float2 o4 = fmod(floor(p.xy), 2); float dth = 0.125 + 0.5 * abs(o4.x - o4.y) + 0.25 * o4.x;      /* four starts, one for each pixel of 2 x 2, the greater part of it as on a chessboard: storm_at takes this pattern away again, across and down */
    float inside = 1 - ss(size.w * 0.9, size.w * 1.6 + 10, length(foot.xy - eye.xy)), t = t0, T = 1, base = max(0.95, size.x * 0.0195) * (1 + 0.85 * inside), stop = lerp(0.04, 0.10, inside), first = end, soft = 1, dn = 1, n = 0; const float g = 0.006 * base, whole = saturate((1 - inside) * 2);      /* he who is in it sees less of its fine parts */ float3 sum = 0; bool begun = false; AHEAD = 0.30 * phase(v, 0.45, 3.2); WAY = v.xy / max(length(v.xy), 1e-3);
    [loop] for (int i = 0; i < STEPS + 28; i++) {
        if (t >= t1 || T < stop) break;
        float3 P = eye.xyz + v * t; float h = P.z - foot.z, hg = P.z - ground(P.xy), s = saturate(h / size.x); float2 q = P.xy - foot.xy - middle(s); float r = length(q);
        float off = max(length(P.xy - foot.xy) - size.w * 1.25, (hg - size.x * 0.3125 - 3) * even); if (way.w > 0) off = min(off, max(length(P.xy - foot.xy) - SKIRT, (hg - size.x * 0.15625 - 1) * even)); if (way.w < 1.65) off = min(off, min(r - wide(s) * 1.75, max(r - size.z * 1.68, abs(h - size.x * (CROWN + 0.03) - dot(q, NOD)) - size.x * 0.25)));
        if (off > 0.5) { t += max(off * 0.9, base); begun = false; continue; }
        /* All rays are looked at on the same shells round the eye, or one sees lines where they begin; on every second shell only where no thick dust is near. */
        if (!begun) { n = 2 * ceil((log(1 + t * 0.006) / g - dth) * 0.5); t = (exp((n + dth) * g) - 1) / 0.006; P = eye.xyz + v * t; begun = true; dn = 1; if (t >= t1) break; }
        float one = base * (1 + t * 0.006), lod = saturate(log2(max(one * (dn > 1 ? 1.05 : 0.6), 0.4)) - 0.4);
        float2 open = cut(P); FINE = whole * ss(0.05, 0.20, T) * ss(0.25, 0.45, open.x); Body m = body(P, lod, FINE > 0); m.d *= lerp(open.x, open.y, m.low);
        dn = ((m.d < 0.06 && m.off * 0.6 > one) || max(open.x, open.y) < 0.33) && frac(n * 0.5) < 0.25 ? 2 : 1; const float dt = one * dn;
        if (m.d > 0.004) {
            float near = ss(3.0, 14.0, t);                                   /* not in the player's face */
            float w = min(dt, t1 - t), k = 1 - exp(-m.d * 0.36 * w * near);
            float part_ = T * k, looks = ss(0.010, 0.05, part_); sum += part_ * lit(P, m, lod, looks, soft); if (T > 0.8 && T * (1 - k) <= 0.8) first = t + w * (T - 0.8) / max(T * k, 1e-4); T *= 1 - k;
        }
        t += dt; n += dn;
    }
    T = saturate((T - stop) / (1 - stop));
    o.c = float4(sum, 1 - T); o.z = float2(end, min(end, min(first, t1) + 6));
    return o;
}
Out raw_storm(float4 p : SV_Position)
{
    nods(); soil();
    float2 px = floor(p.xy) * pic.z; px += float2(fmod(floor(p.x) + floor(p.y), 2), fmod(floor(p.x), 2)) * (pic.z - 1);      /* one of its corners, in turn */
    float z = Z.Load(int3(min(px, view.zw - 1), 0)); float3 far_ = far_at(px + 0.5); float len = length(far_); float3 v = far_ / len; float end = len * share(z);
    Out o = march(p, v, end); [branch] if (path[1].w > 0.28 && dot(way.xy, way.xy) + way.w > 0) {
        float at, a = trail(v, end, at); [branch] if (a > 0.003) {
            float3 c = GROUND * 1.05 * (sunlight(0) * 0.62 * saturate(sun.z * 1.6 + 0.35) * (0.70 + 0.30 * phase(v, 0.4, 3.0)) + lerp(DN, UP, 0.65)) * a;
            if (at < o.z.y) o.c = float4(c, a) + o.c * (1 - a); else o.c += float4(c, a) * (1 - o.c.a); } }
    return o;
}
/* ---- over the scene ---- */
struct Flat { float4 p : SV_Position; nointerpolation float4 shade[6] : SHADE; nointerpolation float4 trace : TRACE; };      /* the funnel in six slices, for its shadow: middle, 1 / radius, how dark; the box round the way it came */
Flat vs(uint i : SV_VertexID)
{
    Flat o; o.p = float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); o.trace = float4(1e9, 1e9, -1e9, -1e9);
    for (int m = 0; m < 6; m++) { float s = (m + 0.5) / 6.0; o.shade[m] = float4(middle(s), 1 / (wide(s) * (m == 5 ? 1.5 : 1.05)), (m == 5 ? 0.45 : 0.7) * step(s, life.y * 1.1)); }
    for (int j = 0; j < 16; j++) if (path[j].w > 0) o.trace = float4(min(o.trace.xy, path[j].xy), max(o.trace.zw, path[j].xy));
    o.trace += float4(-1, -1, 1, 1) * (size.y * 1.35 + 2.6); return o;
}
float4 storm_at(float2 p, float end, out float front)      /* of the storm's own picture, what stands at about this depth */
{
    front = 1e5; if (part.z <= part.x || any(p < (part.xy - 1) * pic.z) || any(p > (part.zw + 1) * pic.z)) return 0;      /* part empty: the funnel is gone, only its trace is still there */
    float2 u = p / pic.z - 1.0, f = frac(u); int2 i = (int2)floor(u); float4 sum = 0; float W = 0, F = 0;      /* a box of two pixels: every place gets as much of each of the four */
    float far_ = length(foot.xyz - eye.xyz) + max(size.z * 1.75, SKIRT) + size.x * 0.4, mine = min(end, far_); const float3 wx = float3(1 - f.x, 1, f.x), wy = float3(1 - f.y, 1, f.y);
    [unroll] for (int y = 0; y < 3; y++) [unroll] for (int x = 0; x < 3; x++) {
        int2 j = clamp(i + int2(x, y), (int2)part.xy, (int2)part.zw - 1); float2 dd = min(D.Load(int3(j, 0)), far_); float d = dd.x; float4 c = C.Load(int3(j, 0));
        float w = wx[x] * wy[y] / (0.02 + max(abs(d - mine) / min(d, mine) - 0.04, 0) * 6);      /* what stands before a surface at another depth is not what stands before this one; a road that runs away from row to row is one surface */
        sum += c * w; F += dd.y * w; W += w;
    }
    W = max(W, 1e-9); front = F / W; return sum / W;
}
/* A wave of dust that runs out over the ground from its foot, when it breaks loose and when it ends; ro: how far, in widths of its skirt. */
float ring(float t, float ro, float a, float b)
{
    float R = 0.45 + 2.0 * (1 - exp(-1.9 * t)), x = ro - R + (a - 0.5) * 0.95; return exp(-2.1 * t) * saturate(t * 14) * ss(-0.75 - 0.4 * t, -0.1, x) * (1 - ss(-0.15, 0.42, x)) * (0.35 + 0.65 * ss(0.30, 0.75, b * 0.5 + a * 0.5)) * 0.62 * ss(2.7, 2.0, ro);
}
/* Whoever is close to it sees more: thin torn sheets of dust that race around it, each a cone round its middle, worked out where the ray goes through them, as sharp as the screen.
 * fore: those before the dust of the body (at front, which hides hid of what is behind it), back: those behind it; colour and how much they cover. */
void sheets(float3 v, float end, float front, float hid, inout float4 fore, inout float4 back)
{
    float2 m = foot.xy + middle(0.10), e = eye.xy - m; float lives = (1 - ss(46, 90, length(e))) * life.w * life.y * (1 - over()) * saturate(life.x * 3) * (1 - 0.35 * own.w * (1 - SPINS)); if (lives <= 0) return;
    float h0 = eye.z - ground(eye.xy), k = size.y / 7.2, slope = 0.22, A = dot(v.xy, v.xy) - slope * slope * v.z * v.z; if (A < 1e-3) return;
    [loop] for (int j = 0; j < 6; j++) {
        int i = j < 3 ? 2 - j : j - 3; float R0 = size.y * (1.15 + 0.70 * i + 0.12 * i * i), Rh = R0 + slope * h0, b = dot(e, v.xy) - slope * v.z * Rh, x = b * b - A * (dot(e, e) - Rh * Rh); if (x <= 0) continue;
        float t = (-b + (j < 3 ? -1 : 1) * sqrt(x)) / A; if (t < 4 || t > end || (t > front && hid > 0.93)) continue;
        float3 P = eye.xyz + v * t; float h = P.z - ground(P.xy); if (h < 0.1 || h > 44 * k) continue;
        float2 q = P.xy - m; float l = max(length(q), 1), face = ss(0.10, 0.62, abs(dot(v.xy, q)) / l); if (face <= 0) continue;      /* no hard outline where the ray only grazes it */
        float a = atan2(q.y, q.x) / TAU, u = a - lean.w * life.x * (1.12 - 0.17 * i) + 0.37 * i;
        float4 n = N.SampleLevel(wr, float3(u * 2, h * 0.085 / k - u * 2, 0.27 * i + foot.w + life.x * 0.11), 0), n2 = N.SampleLevel(wr, float3(u * 6 + n.b * 0.25, h * 0.31 / k - u * 5 + n.a * 0.6, 0.19 * i + 0.5 + life.x * 0.2), 0);
        float d = ss(0.43, 0.86, n.r * 0.46 + n.g * 0.20 + n2.r * 0.34) * ss(44 * k, (18 - 4 * i) * k, h) * ss(0.1, 1.5, h) * face * (j < 3 ? 0.30 * ss(7, 18, t) : 0.85 * lerp(0.28, 1, ss(4, 15, h))) * lives;
        if (d < 0.003) continue;
        float3 albedo = lerp(EARTH * 2, GROUND * 1.1, saturate(0.10 + n2.g * 0.9 + (n.b - 0.5) * 0.8)); float sh = sun.w > 0.05 ? to_sun(P) * (0.35 + 0.75 * saturate(dot(q, sun.xy) / l * (j < 3 ? 0.5 : -0.5) + 0.5)) : 1;
        float3 c = albedo * (sunlight(h) * sh + lerp(DN, UP, 0.65)) + flash(P, albedo);
        if (t < front) { fore.rgb += (1 - fore.a) * d * c; fore.a += (1 - fore.a) * d; } else { back.rgb += (1 - back.a) * d * c; back.a += (1 - back.a) * d; }
    }
}
#ifndef GRAIN
#define GRAIN 0.6
#endif
float puffs(float3 p, float lod) { const float4 n = N.SampleLevel(wr, p, lod), m = N.SampleLevel(wr, p * 2.37 + float3(0.31, 0.17, 0.53) + (n.b - 0.5) * 0.06, lod + 1.2); return n.r * 0.45 + m.r * 0.35 + m.b * 0.20 - 0.5; }
/* The fine grain of the dust, as sharp as the screen, at P where the rays met it: they themselves are looked at in half the size. On the body streaks that race up around it, in the crown and in the ring on the ground cloud that turns with it. */
float grain(float3 P, float dist, float cover, float jump)      /* jump: how much farther away the dust is in the next pixel: where one layer ends before another there is no place to look at */
{
    const float h = P.z - foot.z, s = saturate(h / size.x), k = size.x / 64, turns = lean.w * life.x, head = crown() * ss(0.70, 0.84, s), feet = dist * length(rx.xyz) / max(length(r0.xyz), 1); cover = ss(0.30, 0.90, cover) * (1 - ss(7, 18, jump / max(feet, 1e-3))); if (cover <= 0) return 1; const float2 q = P.xy - foot.xy - middle(s); const float r = max(length(q), 1), ring = ss(1.15, 1.9, r / wide(s)) * (1 - ss(12 * k, 24 * k, h)), body_ = (1 - head) * (1 - ring) * ss(0.25, 0.65, r / wide(s)); float o = 0;
    [branch] if (body_ > 0) { const float a = atan2(q.y, q.x) / TAU - turns, u = h / (50 * k), lod = log2(max(feet * 9 * 64 / (TAU * r), 1)); const float4 n = N.SampleLevel(wr, float3(9 * (a - u * 1.1), h * 0.055 / k + 3 * a, 0.31 + r * 0.03 / k), lod), n2 = N.SampleLevel(wr, float3(22 * (a - u * 1.1) + n.b * 0.3, h * 0.12 / k + 7 * a, 0.67), lod + 1.2); o = (n.r * 0.55 + n2.r * 0.45 - 0.5) * body_; }
    [branch] if (head > 0) o += puffs(float3(turned(q, turns * 0.42 * TAU), h * 1.7 - life.x * 3) * (0.050 / k), log2(max(feet * 0.050 / k * 64, 1))) * head;
    [branch] if (ring > 0 && head < 1) o += puffs(float3(turned(P.xy - foot.xy, turns * 0.46 * TAU), h - life.x * 5) * (0.060 / k), log2(max(feet * 0.060 / k * 64, 1))) * ring * (1 - head);
    return max(1 + GRAIN * 2 * o * cover, 0.25);
}
float4 raw_lay(Flat a_)
{
    float4 p = a_.p; soil();
    float z = Z.Load(int3(p.xy, 0)); float3 far_ = far_at(p.xy); float k = share(z), len = length(far_), end = len * k; float3 P = eye.xyz + far_ * k; float front; float4 sum = storm_at(p.xy, end, front); { const float jump = fwidth(front); [branch] if (sum.a > 0.30 && front < end + 6) sum.rgb *= grain(eye.xyz + far_ / len * (front - 6), front, sum.a, jump); }
    /* the ground under it: its shadow, dust drawn in from all sides, the dark trace behind it */
    float3 g = P - foot.xyz; float gz = P.z - ground(P.xy), shade = 1; float3 add = 0; float cover = 0, r = length(g.xy), stands = life.w * (1 - over()) * life.y, lies = life.w * (1 - spread()) * life.y;
    [branch] if (z < 0.99999 && lies > 0) {
        float tau = 0; float3 L = sun.xyz;
        if (L.z > 0.05) [unroll] for (int m = 0; m < 6; m++) {
            float h = (m + 0.5) / 6.0 * size.x; if (h < g.z) continue;
            tau += (1 - ss(0.45, 1.20, length(g.xy + L.xy * ((h - g.z) / L.z) - a_.shade[m].xy) * a_.shade[m].z)) * a_.shade[m].w;
        }
        float sunny = 1 - sun.w + sun.w * exp(-tau * stands * 1.5 * (floor(sunc.w) / 63));
        shade = sunny * lerp(1, 0.62, exp(-r * r / (size.w * size.w * 0.35)) * stands * exp(-abs(gz) * 0.12));
        float ro = r / size.w; [branch] if (ro < 2.75 && abs(gz) < 6) {      /* thin streaks along the ground, inwards */
            float an = atan2(g.y, g.x) / TAU, lr = log2(max(ro, 0.05)), q = an + lr * 0.17 - lean.w * life.x * 0.14; float4 n3 = N.SampleLevel(wr, float3(q * 2, lr * 0.5 + life.x * 0.5, 0.21), 0); q += (n3.a - 0.5) * 0.05;
            float4 n = N.SampleLevel(wr, float3(q * 5, lr * 0.55 + life.x * 0.75, foot.w), 0.5), n2 = N.SampleLevel(wr, float3(q * 14 + n.b * 0.35, lr * 0.95 + life.x * 1.45, 0.5), 0.6);
            float4 n4 = N.SampleLevel(wr, float3(q * 31 + n.r * 0.6, lr * 2.1 + life.x * 2.6, 0.77), 1.0); float d = ss(0.42, 0.90, n.g * 0.46 + n2.b * 0.38 + n4.b * 0.16 + (n3.r - 0.5) * 0.85) * (0.6 + 0.8 * n2.r) * ss(2.45, 1.2, ro) * ss(0.55, 1.0, ro) * exp(-abs(gz) * 0.5);
            d *= 0.46 * stands * (1 - 0.6 * saturate(length(way.xy) / 90)); float un = n3.r * 0.55 + n.r * 0.45, br = n2.r * 0.6 + n.g * 0.4; d += (ring(life.x, ro, un, br) + (way.w > 0 ? ring(way.w, ro, un, br) : 0)) * ss(6, 2.5, abs(gz));
            d = saturate(d * saturate(0.25 / max(abs(far_.z / len), 0.10) * 0.5 + 0.30) * ss(8, 34, end));
            add = GROUND * 1.15 * (sunlight(0) * saturate(L.z + 0.25) * saturate((sunny - 1 + sun.w) / max(sun.w, 1e-3)) + UP * 0.8) * d; cover = d;
        }
    }
    [branch] if (z < 0.99999 && fl[0].w + fl[1].w > 0 && abs(gz) < 3) for (uint f = 0; f < 2; f++) if (strikes(f)) {      /* lightning lights the ground where it strikes */
        const float2 d = g.xy - struck(f); const float e = dot(d, d); add += GROUND * float3(0.62, 0.78, 1.30) * fl[f].w * (6.0 * exp(-e / 6) + 3.6 / ((1 + e / 70) * (1 + e / 70))) * exp(-abs(gz) * 0.9);
    }
    [branch] if (z < 0.99999 && all(P.xy > a_.trace.xy) && all(P.xy < a_.trace.zw)) {      /* where it went, the road is torn and dark */
        float best = 0, torn = (N.SampleLevel(wr, float3(P.xy * 0.045, 0.3), 1).r - 0.5) * 5; [loop] for (int j = 0; j < 15; j++) {
            float3 a = path[j].xyz, b = path[j + 1].xyz; if (path[j + 1].w <= 0) break; float2 d = b.xy - a.xy; float t = saturate(dot(P.xy - a.xy, d) / max(dot(d, d), 1e-3)), l = length(P.xy - a.xy - d * t), up_ = P.z - lerp(a.z, b.z, t);
            best = max(best, lerp(path[j].w, path[j + 1].w, t) * (1 - ss(1.2, size.y * 1.35, l + torn)) * (1 - ss(0.5, 2.2, abs(up_))));
        }
        float4 n = N.SampleLevel(wr, float3(P.xy * 0.11, 0.7), 0); shade *= 1 - best * (0.42 + 0.35 * n.g);
    }
    float4 fore = 0, back = 0; sheets(far_ / len, end, front, sum.a, fore, back); add = back.rgb + add * (1 - back.a);
    float T = (1 - fore.a) * (1 - sum.a) * (1 - back.a) * (1 - cover) * shade;
    return float4(fore.rgb + (1 - fore.a) * (sum.rgb + add * (1 - sum.a)), 1 - T);
}
/* What the ground about its foot looks like in white light: forty places around it, those where this view sees the ground and not a car or a wall; the light that falls there is the sun's and the sky's, and that of lamps, of which nobody tells us. */
float4 ps_dye(Flat a_) : SV_Target
{
    [branch] if (a_.p.y > 1) {      /* its second pixel: how bright the picture is behind the funnel, and all over (the middle of the logarithms: a lamp does not count for more than a wall) */
        float2 B = 0, A = 0; const float2 e = foot.xy - eye.xy, side = float2(-e.y, e.x) / max(length(e), 1);
        [loop] for (int i = 0; i < 64; i++) {
            const float2 u = frac(0.5 + (i + 1) * float2(0.7548777, 0.5698403)); float2 px = view.xy + u * (view.zw - view.xy);
            [branch] if (i < 32) { const float s = 0.08 + 0.72 * u.x; const float3 P = float3(foot.xy + middle(s) + side * ((u.y * 2 - 1) * 1.35 * wide(s)), foot.z + s * size.x); float4 c = P.x * vp0 + P.y * vp1 + P.z * vp2 + vp3; if (c.w < 2) continue; c.xy /= c.w; if (any(abs(c.xy) > 0.98)) continue; px = view.xy + (c.xy * float2(0.5, -0.5) + 0.5) * (view.zw - view.xy); }
            const float3 x = SC.Load(int3(px, 0)).rgb; if (!(all(x >= 0) && all(x < 90))) continue; const float2 l = float2(log(dot(x, LUM) + 1e-4), 1); if (i < 32) B += l; else A += l;
        }
        if (A.y < 1) return 0; const float all_ = exp(A.x / A.y); return fit(float4(B.y > 3 ? exp(B.x / B.y) : all_, all_, 0, 1) * dye.y);
    }
    float3 sum = 0; float W = 0, n = 0; const float3 E = up.rgb + sunc.rgb * (saturate(sun.z) * floor(sunc.w) / 63) + 1e-3; const float e0 = 0.05 * dot(E, float3(0.3, 0.6, 0.1));
    [loop] for (int i = 0; i < 40; i++) {
        float a = i * 2.3999632 + foot.w * TAU, r = size.w * (0.15 + sqrt((i + 0.5) / 40.0)); float2 g = foot.xy + r * float2(cos(a), sin(a)); float4 c = g.x * vp0 + g.y * vp1 + ground(g) * vp2 + vp3; if (c.w < 2) continue; c.xy /= c.w; if (any(abs(c.xy) > 0.98)) continue;
        float2 px = floor(view.xy + (c.xy * float2(0.5, -0.5) + 0.5) * (view.zw - view.xy)); float3 P = eye.xyz + far_at(px + 0.5) * share(Z.Load(int3(px, 0))); if (abs(P.z - ground(P.xy)) > 1.7 || length(P.xy - foot.xy) > size.w * 1.7) continue;
        float3 l = SC.Load(int3(px, 0)).rgb; if (!(all(l >= 0) && all(l < 90))) continue; float w = 1 / (e0 + dot(l, float3(0.3, 0.6, 0.1))); sum += l * w; W += w; n++;      /* what shines counts for less */
    }
    if (n < 1) return 0; const float k = dye.y * saturate(n / 6); return fit(float4(sum / W / E, 1) * k);
}
float4 ps_cover(float4 p : SV_Position) : SV_Target
{
    float f, z = Z.Load(int3(p.xy, 0)); float3 far_ = far_at(p.xy); float l = length(far_), a = storm_at(p.xy, l * share(z), f).a; float4 fore = 0, back = 0; sheets(far_ / l, l * share(z), f, a, fore, back); return max(a, max(fore.a, back.a));
}

/* ---- what flies in it ---- */
float3x3 about(float3 a, float w) { float s = sin(w), c = cos(w); float3 t = a * (1 - c); return float3x3(t.x * a + float3(c, a.z * s, -a.y * s), t.y * a + float3(-a.z * s, c, a.x * s), t.z * a + float3(a.y * s, -a.x * s, c)); }
struct Kind { int k; float4 h, h2; float scale; };
Kind kind_of(uint i)
{
    Kind o; float n = i + foot.w * 61; o.h = float4(hash(n), hash(n + 101.3), hash(n + 211.7), hash(n + 307.1)); o.h2 = float4(hash(n + 401.9), hash(n + 503.3), hash(n + 607.7), hash(n + 701.1));
    o.k = i < 12 ? 0 : i < 23 ? 1 : i < 29 ? 2 : i < 42 ? 3 : i < 50 ? 4 : 5; o.scale = lerp(0.55, 1, saturate((size.x - 20) / 40)); return o;
}
/* Where piece k is at time t of the storm: drawn in along the ground, up around it, thrown out on top. w: how much of it is there. */
float4 orbit(Kind k, float t)
{
    float T = lerp(1.7, 3.1, k.h.x) * (k.k == 3 ? 0.8 : 1), x = (t - k.h.y * 0.7) / T, u = frac(max(x, 0)); float seen = x < 0 ? 0 : ss(0, 0.05, u) * ss(1, 0.93, u);
    float most = k.k == 3 ? lerp(0.12, 0.45, k.h.z) : k.k == 5 ? lerp(0.25, 1.05, k.h.z) : lerp(0.25, 0.92, k.h.z), s = most * pow(saturate(u * 1.15), 1.35); if (u > 0.80) s *= 1 - 1.6 * (u - 0.80) * (u - 0.80) * 6;
    float r = lerp(size.w * 0.75, wide(s) * lerp(0.95, 1.60, k.h.w), ss(0, 0.20, u)) + size.z * 0.9 * ss(0.78, 1.0, u), a = TAU * (k.h2.x + t * lean.w * lerp(0.62, 1.05, k.h2.y));
    float2 e = r * float2(cos(a), sin(a)); return float4(foot.xy + middle(s) + e, foot.z + 0.8 + s * size.x + dot(e, HILL) * (1 - ss(0.05, 0.30, s)), seen);
}
/* A leaf or a scrap of paper that the storm draws in over the ground, from far outside its skirt: r three numbers of its own, m a fourth. */
float4 drawn_in(float3 r, float m, float t)
{
    float T = lerp(0.9, 1.7, r.x), x = t / T + r.y, n = floor(x), u = x - n; float R = size.w * lerp(2.9, 0.50, pow(u, 1.30)), a = TAU * (hash(m + n * 13.7) + (lean.w < 0 ? -1 : 1) * (0.10 * u + 0.42 * u * u * u)), far_ = saturate(u * 1.6);
    float2 e = R * float2(cos(a), sin(a)); return float4(foot.xy + e, ground(foot.xy + e) + 0.25 + abs(sin(u * (7 + 9 * r.z) + m)) * (0.5 + 2.4 * r.y) * (0.35 + far_ * far_), ss(0, 0.10, u) * ss(1, 0.92, u) * ss(0.1, 0.5, t));
}
struct PV { float4 p : SV_Position; float3 w : TEXCOORD0; float3 n : TEXCOORD1; float4 c : TEXCOORD2; float2 u : TEXCOORD3; nointerpolation float3 t : TEXCOORD4; };
static const float2 QUAD[6] = { float2(0, 0), float2(1, 0), float2(1, 1), float2(0, 0), float2(1, 1), float2(0, 1) };
void box_side(uint f, float2 c, float3 s, out float3 p, out float3 n)
{
    float2 e = c * 2 - 1; float d = f & 1 ? 1 : -1; if (f < 2) { n = float3(d, 0, 0); p = float3(d, e.x, e.y); } else if (f < 4) { n = float3(0, d, 0); p = float3(e.x, d, e.y); } else { n = float3(0, 0, d); p = float3(e.x, e.y, d); } p *= s;
}
PV vs_piece(uint i : SV_VertexID, uint id : SV_InstanceID)
{
    PV o; soil(); Kind k = kind_of(id); uint q = i / 6; float2 c = QUAD[i % 6]; float3 p = 0, n = float3(0, 0, 1); float4 col = 0; float over = way.w, t = life.x, sc = k.scale, spin = lerp(2.5, 8, k.h2.z);
    /* the way of the whole piece; when the storm has ended it falls, bounces once and lies there */
    float4 at = orbit(k, t - over), M = at;
    [branch] if (over > 0) {
        float3 v = (at.xyz - orbit(k, t - over - 0.02).xyz) / 0.02; v = clamp(v, -80, 80) * float3(0.72, 0.72, 0.6) + float3(0, 0, 6); float G = 48, z0 = max(at.z - ground(at.xy + v.xy * 0.4) - 0.4, 0.01), th = (v.z + sqrt(v.z * v.z + 2 * G * z0)) / G, t1 = min(over, th), t2 = max(over - th, 0), vb = (G * th - v.z) * 0.28, tb = 2 * vb / G;
        M.xy = at.xy + v.xy * t1 + v.xy * 0.35 * (1 - exp(-3.5 * t2)) / 3.5; M.z = t2 > 0 ? ground(M.xy) + 0.4 + max(vb * min(t2, tb) - 0.5 * G * min(t2, tb) * min(t2, tb), 0) : at.z + v.z * t1 - 0.5 * G * t1 * t1; t = life.x - over + t1 + min(t2, tb) * 0.5; if (k.k == 5) M.z = max(M.z, lerp(at.z, ground(M.xy), saturate(over / 2.6)));
        M.w *= 1 - ss(1.9, 2.5, over); }
    sc *= M.w * ss(9, 26, length(M.xyz - eye.xyz)) * saturate(cut(M.xyz).x * 2.8 - 0.95);      /* not into the camera, and not between the driver and his car */
    if (size.x < 35 && k.k != 5 && id % 3 != 0) sc = 0; if (sc <= 0) { o = (PV)0; o.p = float4(0, 0, -5, 1); return o; }
    if (k.k == 0) {                                       /* a plank, or two that hang together */
        uint b = q / 6; float3 s = float3(lerp(2.3, 4.6, k.h.x), 0.32, 0.075); box_side(q % 6, c, s, p, n); if (b == 1 && k.h2.w > 0.45) { float2 sl = float2(0.86, k.h.y > 0.5 ? 0.51 : -0.51); p.x *= 0.62; p = float3(p.x * sl.x - p.y * sl.y + s.x * 0.45, p.x * sl.y + p.y * sl.x + 0.2, p.z + 0.15); n = float3(n.x * sl.x - n.y * sl.y, n.x * sl.y + n.y * sl.x, n.z); } else if (b > 0) p = 0;
        col = float4(lerp(float3(0.30, 0.20, 0.115), float3(0.36, 0.33, 0.29), k.h2.y), 0.05);
    } else if (k.k == 1) {                                /* a sheet of ribbed metal, bent and torn off at a corner */
        float2 e = (float2(q % 6, q / 6) + c) / 6 * 2 - 1, s = float2(lerp(1.5, 3.2, k.h.x), lerp(1.0, 1.8, k.h.z)); float f = 0.25 + 0.75 * k.h2.y * k.h2.y, w = k.h2.w * TAU; if (e.x > 0.6 && e.y > 0.6) e -= 0.33;
        p = float3(e * s, f * (sin(e.x * 1.9 + w) * 0.6 + e.y * e.x * 0.35)); n = normalize(float3(-f * (cos(e.x * 1.9 + w) * 1.14 + e.y * 0.35) / s.x, -f * e.x * 0.35 / s.y, 1)); col = float4(k.h.w < 0.35 ? float3(0.090, 0.055, 0.038) : k.h.w < 0.5 ? float3(0.045, 0.062, 0.058) : float3(0.120, 0.122, 0.122), 0.75);
    } else if (k.k == 2) {                                /* a tyre */
        uint a = q % 9, b = q / 9; float x = (a + c.x) / 9 * TAU, y = (b + c.y) / 4 * TAU; float3 d = float3(cos(x), sin(x), 0); n = normalize(d * cos(y) + float3(0, 0, sin(y))); p = d * (1.02 + 0.36 * cos(y)) + float3(0, 0, 0.42 * sin(y)); col = float4(0.022, 0.021, 0.021, 0.25);
    } else if (k.k == 3) {                                /* a lump of the road */
        uint f = q / 6; float2 e = (float2((q % 6) % 3, (q % 6) / 3) + c) / float2(3, 2); box_side(f, e, 1, p, n); float3 u = normalize(p); float w = 0.72 + 0.4 * sin(dot(p, float3(3.1, 2.3, 1.7)) + k.h.w * 40) * sin(dot(p, float3(-1.9, 2.9, 2.1)) + k.h2.w * 30); p = lerp(p, u * 1.2, 0.45) * w * lerp(0.35, 1.15, k.h.x * k.h.x) * float3(1, 0.8, 0.45); n = normalize(n + u * 0.6);
        col = float4(f == 4 ? float3(0.055, 0.055, 0.058) : float3(0.15, 0.135, 0.115), 0.05);
    } else if (k.k == 4) {                                /* a branch */
        uint b = q / 12, a = q % 3, l = (q % 12) / 3; float x = (a + c.x) / 3 * TAU, y = (l + c.y) / 4, L = b == 0 ? lerp(3.0, 5.0, k.h.x) : 1.9, w = (b == 0 ? 0.17 : 0.09) * (1 - 0.75 * y); n = float3(0, cos(x), sin(x)); p = float3((b == 0 ? y * 2 - 1 : y) * L, 0, 0) + n * w; p.y += 0.35 * sin(y * 3 + k.h.z * 9); p.z += 0.3 * cos(y * 2.3 + k.h.w * 9);
        if (b > 0) { float2 t2 = float2(0.7, b == 1 ? 0.7 : -0.7); p = float3(p.x * t2.x + (b == 1 ? -0.3 : 0.9) * L, p.x * t2.y + p.y, p.z); } col = float4(0.115, 0.080, 0.050, 0.02);
    } else {                                              /* thirty-six leaves and scraps of paper */
        float m = q * 7.31 + id * 3.7; float3 r = float3(hash(m), hash(m + 9.1), hash(m + 17.7)); Kind k2 = k; k2.h.y = frac(k.h.y + 0.055 * r.x); k2.h2.x = k.h2.x + 0.20 * r.y; k2.h.z = saturate(k.h.z + 0.5 * (r.z - 0.5)); k2.h.w = r.x * 1.5;
        if (id >= 72) { M = drawn_in(r, m, t - over); if (over > 0) { M.z = lerp(M.z, ground(M.xy), saturate(over * 1.4)); M.w *= 1 - ss(1.3, 2.4, over); } }
        else if (over <= 0) M = orbit(k2, t); else M.xyz += (r - 0.5) * float3(14, 14, 6) * (1 + over); if (over > 0) M.z = max(M.z, ground(M.xy) + 0.1); sc = k.scale * (id >= 72 ? 1.35 : 1) * M.w * ss(6, 15, length(M.xyz - eye.xyz)) * saturate(cut(M.xyz).x * 2.8 - 0.95); float3x3 R = about(normalize(r - 0.5 + 1e-3), t * (3 + 7 * r.y) + m);
        bool paper = r.z > 0.74; float2 e = paper ? (c - 0.5) * float2(0.52, 0.40) + (float2(hash(m + c.x * 3 + c.y * 5), hash(m + c.x * 7 + c.y * 11 + 2)) - 0.5) * 0.24 : (float2(c.x - c.y, (c.x + c.y - 1) * 0.55) + (float2(hash(m + c.x * 3 + c.y * 5), hash(m + c.x * 7 + c.y * 11 + 2)) - 0.5) * 0.75) * lerp(0.13, 0.25, r.y); p = mul(float3(e, paper ? (c.x - 0.5) * (c.y - 0.5) * 0.5 : 0), R); n = mul(float3(0, 0, 1), R); col = float4(paper ? float3(0.27, 0.245, 0.205) : lerp(lerp(float3(0.095, 0.082, 0.022), float3(0.135, 0.070, 0.024), r.x), float3(0.60, 0.63, 0.68), POWDER * (r.y < 0.8)), 0.02);
    }
    if (k.k != 5) { float3x3 R = about(normalize(k.h2.xyz - 0.5 + 1e-3), t * spin + k.h.w * TAU); o.u = p.xy; if (k.k == 2) o.u = 0; p = mul(p, R); o.t = R[1]; n = mul(n, R); } else { o.u = c; o.t = 0; }
    float3 w = M.xyz + p * sc; o.w = w; o.n = n; o.c = col; o.p = w.x * vp0 + w.y * vp1 + w.z * vp2 + vp3; o.p.z = 0.5 * (o.p.z + o.p.w);      /* the title's depth: 0 near .. 1 far */
    return o;
}
float4 raw_piece(PV i)
{
    float3 v = normalize(i.w - eye.xyz), n = normalize(i.n); const bool metal = i.c.a > 0.6; float3 a = i.c.rgb; float4 z = N.SampleLevel(wr, float3(i.u * (metal ? float2(0.13, 0.13) : float2(0.09, 0.35)), i.c.r * 3), 0); a *= 0.55 + 0.9 * z.b;
    if (metal) { float far_ = fwidth(i.u.y) * 3; n = normalize(n + i.t * 0.34 * cos(i.u.y * 25) * saturate(1.4 - far_ * 5)); a = lerp(a, float3(0.070, 0.040, 0.025), ss(0.42, 0.70, z.r)); a *= 0.90 + 0.10 * sin(i.u.y * 25) * saturate(1.4 - far_ * 5); }
    if (dot(n, v) > 0) n = -n;
    float sh = to_sun(i.w); float3 sl = sunlight(i.w.z - foot.z), c = a * (sl * saturate(dot(n, sun.xyz)) * sh + lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5)); float3 h = normalize(sun.xyz - v); c += sl * sh * i.c.a * 0.35 * pow(saturate(dot(n, h)), 40);
    float3 f0 = fl[0].xyz - i.w, f1 = fl[1].xyz - i.w; c += float3(0.60, 0.76, 1.25) * (a + i.c.a * 0.1) * (fl[0].w * saturate(dot(n, normalize(f0)) * 0.7 + 0.3) / (1 + dot(f0, f0) / 90) + fl[1].w * saturate(dot(n, normalize(f1)) * 0.7 + 0.3) / (1 + dot(f1, f1) / 90)) * 2.2;
    return float4(c, 1);
}

/* ---- its lightning, and sparks where metal scrapes along the ground ---- */
struct BV { float4 p : SV_Position; float3 u : TEXCOORD0; float d : TEXCOORD1; nointerpolation float3 c : TEXCOORD2; };
float3 jag(float t, float seed)      /* -1..1, coarse to fine */
{
    float3 o = 0; float a = 1, f = 4; [unroll] for (int i = 0; i < 6; i++) { float x = t * f, b = floor(x), e = x - b, m = seed + i * 31.7; float3 p = float3(hash(b + m), hash(b + m + 57.1), hash(b + m + 113.9)), n = float3(hash(b + 1 + m), hash(b + 1 + m + 57.1), hash(b + 1 + m + 113.9)); o += (lerp(p, n, e) - 0.5) * 2 * a; a *= 0.6; f *= 2.3; } return o * 0.5;
}
float3 on_way(uint i, float seed, float t)      /* t = 0 up in it .. 1 on the ground: beside its middle all the way, however it leans */
{
    float sf = saturate((fl[i].z - foot.z) / size.x), s = min(sf + 0.34, 0.88) * (1 - min(t, 1)); float2 a = fl[i].xy - foot.xy - middle(sf) + (float2(hash(seed + 5.3), hash(seed + 7.1)) - 0.5) * size.z * 0.7, b = struck(i);
    return float3(foot.xy + middle(s) + lerp(a, b, t), foot.z + s * size.x + dot(b, HILL) * t) + jag(t, seed) * float3(1, 1, 0.4) * size.x * 0.085 * sin(min(t, 1) * 3.0 + 0.1);
}
float3 twig(float seed, float b, float t, float grown) { const float3 d = normalize(float3(hash(seed + b * 9.1) - 0.5, hash(seed + b * 13.3) - 0.5, -0.35 - 0.3 * hash(seed + b))); return d * t * grown * lerp(0.6, 1.15, hash(seed + b * 5.7)) + jag(t, seed + b * 71) * grown * 0.11 * min(t * 4, 1); }
float3 bolt_at(uint i, uint branch, float t)      /* 0 itself, 1..3 forks of it, 4 and 5 forks of the first two */
{
    const float seed = (i == 0 ? ry.w : eye.w) * 3.7 + 1, b = branch > 3 ? branch - 3 : branch, grown = 0.315 * size.x; if (branch == 0) return on_way(i, seed, t);
    const float3 p = on_way(i, seed, 0.18 + 0.22 * b); return branch < 4 ? p + twig(seed, b, t, grown) : p + twig(seed, b, 0.36, grown) + twig(seed + 3.1, branch, t, grown * 0.55);
}
BV vs_bolt(uint i : SV_VertexID, uint id : SV_InstanceID)
{
    BV o = (BV)0; o.p = float4(0, 0, -5, 1); uint q = i / 6; float2 c = QUAD[i % 6]; float3 a, b, col; float w;
    [branch] if (id == 2) { [branch] if (q > 89) {      /* the white-hot foot of each bolt */
            if (q > 91 || !strikes(q - 90)) return o; const float2 e = struck(q - 90); const float3 m = float3(foot.xy + e, foot.z + 0.5 + dot(e, HILL)), v = normalize(m - eye.xyz), r = normalize(cross(v, float3(0, 0, 1))), at = m + (r * (c.x * 2 - 1) + cross(r, v) * (c.y * 2 - 1)) * 0.075 * size.x;
            o.p = at.x * vp0 + at.y * vp1 + at.z * vp2 + vp3; o.p.z = 0.5 * (o.p.z + o.p.w); o.u = float3(c * 2 - 1, 2); o.d = length(at - eye.xyz); o.c = float3(0.70, 0.82, 1.20) * fl[q - 90].w; return o; }
        /* ninety sparks, each a short streak that flies off along the ground */
        float n = q + 0.5, T = lerp(0.35, 0.75, hash(n)), x = life.x / T + hash(n + 40), k = floor(x), u = (x - k) * T, m = n + k * 91.7; if (life.x - u < 0.15 || hash(m + 3) < 0.45 || way.w > u) return o;
        float g = floor((life.x - u) * 7), e = TAU * (hash(g * 3.3 + foot.w * 9) + 0.06 * hash(m)), r = size.y * lerp(0.7, 1.9, hash(g * 5.1)); float3 at = float3(foot.xy + r * float2(cos(e), sin(e)), foot.z + 0.2 + r * dot(float2(cos(e), sin(e)), HILL)), sp = float3(-sin(e), cos(e), 0) * lerp(18, 52, hash(m + 5)) + float3(cos(e), sin(e), 0) * lerp(-6, 26, hash(m + 7)) + float3(0, 0, lerp(4, 30, hash(m + 11)));
        a = at + sp * u - float3(0, 0, 32) * u * u; sp.z -= 64 * u; b = a - sp * 0.034; if (a.z < ground(a.xy)) return o; w = 0.030; col = lerp(float3(2.6, 1.5, 0.55), float3(1.6, 0.42, 0.08), u / T) * 3.0 * (1 - u / T) * life.y;
        float3 at2 = lerp(a, b, c.y), side = normalize(cross(sp, at2 - eye.xyz)); at2 += side * (c.x * 2 - 1) * w * (1 + length(at2 - eye.xyz) * 0.018); o.p = at2.x * vp0 + at2.y * vp1 + at2.z * vp2 + vp3; o.p.z = 0.5 * (o.p.z + o.p.w); o.u = float3(c.x * 2 - 1, c.y, 1); o.d = length(at2 - eye.xyz); o.c = col; return o;
    }
    if (!strikes(id)) return o;
    const uint branch = q < 120 ? 0 : 1 + (q - 120) / 36, k = branch == 0 ? q : (q - 120) % 36; const float n = branch == 0 ? 120 : 36, t = (k + c.y) / n; if (branch > 5) return o;
    float3 at = bolt_at(id, branch, t); const float far = length(at - eye.xyz); w = (branch == 0 ? 0.4 + 1.1 * ss(0, 0.14, t) : (branch < 4 ? 0.95 : 0.7) * (1 - 0.75 * t)) * min(0.16 + far * 0.0115, 1.6);
    const float span = clamp(2.2 * w / ((branch == 0 ? 0.8 : 0.3) * size.x / n), 1, 14) / n; a = bolt_at(id, branch, max(t - span, 0)); b = bolt_at(id, branch, min(t + span, 1));      /* one ribbon: two pieces share their joint and the way across it, which comes from a stretch longer than it is broad, or it would fold over at every bend */
    at += normalize(cross(b - a + 1e-4, at - eye.xyz)) * (c.x * 2 - 1) * w; col = float3(0.62, 0.78, 1.30) * fl[id].w * (branch == 0 ? ss(0, 0.10, t) : (branch < 4 ? 0.6 : 0.4) * (1 - 0.5 * t));
    o.p = at.x * vp0 + at.y * vp1 + at.z * vp2 + vp3; o.p.z = 0.5 * (o.p.z + o.p.w); o.u = float3(c.x * 2 - 1, c.y, 0); o.d = length(at - eye.xyz); o.c = col; return o;
}
float4 ps_bolt(BV i) : SV_Target
{
    float z = Z.Load(int3(i.p.xy, 0)), end = length(far_at(i.p.xy)) * share(z); const bool glow = i.u.z > 1.5; if (i.d > end + (glow ? 1.5 : 0)) discard; float front; float4 s = storm_at(i.p.xy, end, front); float x = glow ? length(i.u.xy) : abs(i.u.x), hot = glow ? (exp(-x * x * 40) * 5 + exp(-x * 5) * 0.8) * saturate(1 - x) * saturate((end - i.d + 1.5) / 3) : i.u.z > 0.5 ? (1 - x) * (1 - i.u.y) * 2 : exp(-x * x * 90) * 6.5 + exp(-x * 5.0) * 0.45 * (1 - x);
    return fit(float4(i.c * hot * lerp(1, pow(abs(1 - s.a), 0.45) + 0.06, saturate((i.d - front) * 0.2 + 0.5)), 0));
}

Out ps_storm(float4 p : SV_Position) { Out o = raw_storm(p); o.c = fit(o.c); o.z = fit(o.z); return o; }
float4 ps_lay(Flat a_) : SV_Target { return fit(raw_lay(a_)); }
float4 ps_piece(PV i) : SV_Target { return fit(raw_piece(i)); }
