// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The road that Mr. Slam breaks (rsx_quake.h): cracks with depth, slabs, stones, dust, sparks. World in feet, z up; light as the scene of the title has it, before exposure and tone curve. rsx_quake_hlsl.h is made from this file by tools/hlsl_text.py. */
cbuffer S : register(b0) {
    float4 eye;       /* w: a clock, seconds */
    float4 r0, rx, ry;/* the far point behind pixel p of the scene, seen from the eye: r0 + rx * p.x + ry * p.y; 1 / (z * r0.w + rx.w) = the share of the far distance that depth z stands for */
    float4 pic, part; /* the scene: w h; z: how many of its pixels, across and down, one of the small picture stands for; w: 1 = there is no sun here, the picture "from the sun" is one from above; the part of that picture that is drawn: x0 y0 x1 y1 */
    float4 view;      /* the player's part of the scene: x0 y0 x1 y1 */
    float4 vp0, vp1, vp2, vp3;      /* world to clip, row vectors */
    float4 sun;       /* towards it; w: its share of the light on level ground */
    float4 sunc, up, dn;            /* sunlight, light from above, from below */
    float4 what, more, life;        /* rsx_quake_params.h */
    float4 at, ax, ay, az;
    float4 way[17], side[17], top[17];
    float4 sh0, sh1, sh2, tile;
    float4 disp, fresh;
    float4 bo, bx, by, bz;          /* a box round its dust: the middle, three axes; w: half its length that way */
};
Texture3D<float4> N : register(t0);      /* r billows, g cells, b fine and a broad waves (storm_noise) */
Texture2D<float> Z : register(t1);       /* the title's depth */
Texture2D<float4> C : register(t2);      /* the small picture: light and cover */
Texture2D<float2> D : register(t3);      /* how far away the surface behind it is, and how far what is drawn there */
Texture2D<float4> KC : register(t4);     /* the scene as it was before the road broke */
Texture2D<float> KZ : register(t5);      /* and its depth */
Texture2DArray<float4> STAR : register(t6);
Texture2DArray<float4> STRIP : register(t7);
ByteAddressBuffer VB : register(t8);     /* the slabs, 64 bytes each; the corners, 16 bytes each */
Texture2D<float> SM : register(t9);      /* the pictures from the sun */
Texture2D<float4> DY : register(t10);    /* the colour of the ground, one column for each blow and crack in each view */
SamplerState wr : register(s0);
SamplerState cl : register(s1);
SamplerComparisonState cm : register(s2);
static const float TAU = 6.2831853;
static const float3 LUM = float3(0.3, 0.6, 0.1);
#define CRACK (what.x > 0.5)
#define SEED what.z
#define AGE what.w
#define KX more.x
#define KY more.y
#define GROUND more.w
#define SUNK life.x
#define THERE life.y
#define SLABS 320
float ss(float a, float b, float x) { x = saturate((x - a) / (b - a)); return x * x * (3 - 2 * x); }
float share(float z) { return 1.0 / (z * r0.w + rx.w); }
float unshare(float s) { return (1.0 / s - rx.w) / r0.w; }
float3 far_at(float2 p) { return r0.xyz + rx.xyz * p.x + ry.xyz * p.y; }
float hash(float n) { return frac(sin(n * 12.9898 + 4.1414) * 43758.5453); }
float3 hash3(float n) { return float3(hash(n), hash(n + 57.31), hash(n + 113.7)); }
float4 noise(float3 q, float scale, float px) { return N.SampleLevel(wr, q * scale, log2(max(px * scale * 64, 0.5)) + 0.5); }      /* px: how many feet a pixel is wide there: nothing finer than that, or it flickers */
float4 on_screen(float3 p) { float4 c = p.x * vp0 + p.y * vp1 + p.z * vp2 + vp3; c.z = 0.5 * (c.z + c.w); return c; }      /* the title's depth: 0 near .. 1 far */
float3 unit(float3 v) { return v / max(length(v), 1e-6); }
float3 fire(float h) { const float3 a = float3(0.42, 0.022, 0.004), b = float3(1.90, 0.250, 0.022), c = float3(3.70, 1.050, 0.130), d = float3(6.50, 3.600, 1.100); return (h < 0.4 ? lerp(a, b, saturate(h / 0.4)) * saturate(h * 6) : h < 0.72 ? lerp(b, c, (h - 0.4) / 0.32) : lerp(c, d, saturate((h - 0.72) / 0.28))) * disp.rgb; }
float pixel_at(float away) { return away * length(ry.xyz) / max(length(r0.xyz + rx.xyz * pic.x * 0.5 + ry.xyz * pic.y * 0.5), 1e-3); }      /* feet a pixel is wide so far away */

/* ================================================================== from the pattern to the world and back */
struct Frame { float3 c, x, y, z; float shade, since; };
Frame frame_(float s)      /* where the pattern lies: for the crack at s ft along its way */
{
    Frame f = (Frame)0; if (!CRACK) { f.c = at.xyz; f.x = ax.xyz; f.y = ay.xyz; f.z = az.xyz; f.shade = life.z; f.since = AGE; return f; }
    const float u = s / 7.5; const int i = (int)clamp(floor(u), 0, 15); const float t = u - i, k = saturate(t); const float4 a = way[i], b = way[i + 1], c = side[i], d = side[i + 1]; f.c = lerp(a.xyz, b.xyz, t); f.y = unit(lerp(c.xyz, d.xyz, k)); f.z = lerp(top[i].xyz, top[i + 1].xyz, k); f.x = unit(cross(f.y, f.z)); f.z = cross(f.x, f.y); f.shade = lerp(c.w, d.w, k); f.since = lerp(a.w, b.w, t); return f;
}
/* the light from below: as strong as the title says, but most of its colour from above. By night in the snow it is pink, and brown earth in it looks like meat */
float3 below() { return lerp(dn.rgb, up.rgb * (dot(dn.rgb, LUM) / max(dot(up.rgb, LUM), 1e-4)), 0.7); }
float3 light_on_(float3 n, float sun_, float ao) { return sunc.rgb * saturate(dot(n, sun.xyz)) * sun_ + lerp(below(), up.rgb, n.z * 0.5 + 0.5) * ao; }
float3 light_up_(float3 z, float shade) { return max(light_on_(z, 1 - shade, 1), 1e-3 + 0.02 * disp.w); }
float3 dye() { return DY.Load(int3((int)fresh.x, 0, 0)).rgb; }
/* A tunnel, a hall, the lee of a house, and nobody said so: then the ground is darker than any ground is in that light. x: at least so much shade; y: so much of the light there is. (Not for raw_fresh, which makes what this reads.) */
static float2 HERE = -1; static float BRIGHT = 0;
float2 here_(Frame f, float g) { const float s = 1 - ss(0.012, 0.042, g / max(dot(light_up_(f.z, f.shade), LUM), 1e-4)); return float2(s, clamp(g / max(dot(light_up_(f.z, max(f.shade, s)), LUM) * 0.035, 1e-5), 0.03, 1)); }
float2 here() { [branch] if (HERE.x < 0) HERE = here_(frame_(CRACK ? 60 : 0), dot(dye(), LUM)); return HERE; }      /* a crack: of the place that frame() was asked for last */
/* how bright its ground is at s ft along a crack: one end may lie in a tunnel and the other in the sun. A little brighter or darker is only a patch in the road */
float bright(float s)
{
    const float all_ = max(dot(dye(), LUM), 1e-6); if (!CRACK) return all_; const float u = clamp(s / 7.5, 0, 16); const int i = min((int)u, 15); const float a = DY.Load(int3((int)fresh.x, 1 + i, 0)).g, b = DY.Load(int3((int)fresh.x, 2 + i, 0)).g, t = u - i, wa = a > 1e-6 ? 1 - t : 0, wb = b > 1e-6 ? t : 0;
    if (wa + wb < 0.01) return all_; const float g = max((a * wa + b * wb) / max(wa + wb, 0.01), 1e-6); return lerp(all_, g, ss(0.35, 0.95, abs(log2(g / all_))));
}
/* how much higher the ground lies in the picture than the caller thinks (raw_lift): the title's own ground to drive on is coarser than the one it shows */
float lift(float s) { if (!CRACK) return DY.Load(int3((int)fresh.x, 1, 0)).r; const float u = clamp(s / 7.5, 0, 16); const int i = min((int)u, 15); return lerp(DY.Load(int3((int)fresh.x, 1 + i, 0)).r, DY.Load(int3((int)fresh.x, 2 + i, 0)).r, u - i); }
Frame frame(float s) { Frame f = frame_(s); BRIGHT = bright(s); if (CRACK) HERE = here_(f, BRIGHT); f.c += f.z * lift(s); f.shade = max(f.shade, here().x); return f; }
float2 lay(float2 m) { return m * float2(KX, KY); }      /* feet of the pattern to feet of the world */
float3 world(Frame f, float2 m, float2 mid, float z) { const float2 e = CRACK ? float2((m.x - mid.x) * KX, m.y * KY) : lay(m); return f.c + f.x * e.x + f.y * e.y + f.z * z; }      /* mid: where the frame was taken */
float since_at(Frame f, float2 m) { return CRACK ? f.since - abs(m.y) / 70 : AGE - length(m) * KX / 140; }
/* xy: in the pattern; z: feet over the ground there; f: its frame */
float3 place(float3 P, out Frame f)
{
    if (!CRACK) { f = frame(0); const float3 e = P - f.c; return float3(dot(e, f.x) / KX, dot(e, f.y) / KX, dot(e, f.z)); }
    const float3 w = way[16].xyz - way[0].xyz; int i = (int)clamp(floor(dot(P - way[0].xyz, w) / max(dot(w, w), 1) * 16), 0, 15); float a = 0, b = 1;
    [loop] for (int k = 0; k < 3; k++) { a = dot(P - way[i].xyz, cross(side[i].xyz, top[i].xyz)); b = -dot(P - way[i + 1].xyz, cross(side[i + 1].xyz, top[i + 1].xyz)); if (a < 0 && i > 0) i--; else if (b < 0 && i < 15) i++; else break; }
    const float s = (i + clamp(a / max(a + b, 1e-3), -0.8, 1.8)) * 7.5; f = frame(s); const float3 e = P - f.c; return float3(s, dot(e, f.y) / KY, dot(e, f.z));
}

/* ================================================================== light */
float3 light_on(float3 n, float sun_, float ao) { return light_on_(n, sun_, ao) * here().y; }
float3 light_up(float3 z, float shade) { return light_up_(z, shade) * here().y; }
float in_sun(float3 P, float soft)      /* 1 in the light, 0 in the shadow of slabs and stones */
{
    if (tile.z <= 0) return 1; const float3 q = float3(dot(float4(P, 1), sh0), dot(float4(P, 1), sh1), dot(float4(P, 1), sh2)); if (any(q.xy < 0.004) || any(q.xy > 0.996) || q.z > 0.999) return 1;
    const float2 u = tile.xy + q.xy * tile.zw, e = float2(1 / 2048.0, 1 / 3072.0) * soft; float s = 0; [unroll] for (int i = 0; i < 5; i++) { const float2 o = i == 0 ? float2(0, 0) : float2(i & 1 ? 1 : -1, i & 2 ? 1 : -1) * float2(1.0, 0.8); s += SM.SampleCmpLevelZero(cm, u + o * e, q.z); }
    [branch] if (pic.w > 0.5) { [unroll] for (int j = 0; j < 8; j++) { const float a = j * 0.785 + 0.3; s += SM.SampleCmpLevelZero(cm, u + float2(cos(a), sin(a) * 0.8) * e * (j & 1 ? 3 : 6), q.z); } return s / 13; } return s / 5;
}
float under(float sh) { return pic.w > 0.5 ? lerp(0.50, 1, sh) : 1; }      /* how much of the light from above comes to a place under a slab */
/* ================================================================== the ground's own colour */
/* the pixel of a place, and how much higher than it (along z_) that lies what the picture shows there; false: not in the picture */
bool spot(float3 P, float3 z_, out float2 p, out float up_, out float px)
{
    p = 0; up_ = px = 0; const float4 c = on_screen(P); if (c.w < 1) return false; p = view.xy + (c.xy / c.w * float2(0.5, -0.5) + 0.5) * (view.zw - view.xy); if (any(p < view.xy + 1) || any(p > view.zw - 2)) return false;
    const float3 e = eye.xyz - P; const float d = length(e), z = length(far_at(p)) * share(KZ.Load(int3(p, 0))); up_ = (d - z) * max(dot(e, z_) / d, 0.02); px = 1.5 * pixel_at(d); return true;
}
float4 seen(float3 P, float3 z_)      /* what the picture shows of this place of the ground, z_ up there; w: 1 when it is that place and no car before it. A kerb, a gutter, a hump: it may lie a foot higher or lower than thought */
{
    float2 p; float a, b, px; if (!spot(P, z_, p, a, px)) return 0; b = a; float far_off = abs(a) - px;
    [branch] if (far_off > 0.12 && far_off < 1.2) { if (!spot(P + z_ * a, z_, p, b, px)) return 0; } return float4(KC.SampleLevel(cl, p / pic.xy, 0).rgb, (1 - ss(0.25, 0.5, max(abs(b) - px, 0))) * (1 - ss(0.8, 1.2, far_off)));
}
float around(float3 P, float3 z_)      /* the brightest close beside it: the soft rim of a snowflake is known by the flake */
{
    float2 p; float a, px, l = 0; if (!spot(P, z_, p, a, px)) return 0; const float R = 0.0065 * (view.w - view.y);
    [unroll] for (int k = 0; k < 8; k++) { const float t = k * TAU / 8; const float2 o = p + float2(cos(t), sin(t)) * R * (k & 1 ? 1 : 0.45); l = max(l, dot(KC.SampleLevel(cl, clamp(o, view.xy + 1, view.zw - 1) / pic.xy, 0).rgb, LUM)); } return l;
}
float4 raw_fresh()      /* the mean of 40 places of it, the bright ones (snow in the air) for less */
{
    float3 s = 0; float w = 0, n = 0; [loop] for (int i = 0; i < 40; i++) { const float3 r = hash3(i * 1.7 + 3); const float2 m = CRACK ? float2(r.x * r.x * 118 + 1, (r.y * 2 - 1) * 8) : float2(cos(r.x * TAU), sin(r.x * TAU)) * (2 + 13 * sqrt(r.y)); const Frame f = frame_(m.x); const float3 P = world(f, m, m, 0); float4 c = seen(P, f.z); [branch] if (c.w < 0.05) { float2 p; float up_, px; if (spot(P, f.z, p, up_, px) && abs(up_) < 5) c = float4(KC.SampleLevel(cl, p / pic.xy, 0).rgb, 0.08); } n += c.w; c.w /= sqrt(max(dot(c.rgb, LUM), 1e-5)); s += min(c.rgb, 30) * c.w; w += c.w; }
    const float k = fresh.y; if (n < 0.7) return k >= 1 ? float4(light_up_(frame_(0).z, frame_(0).shade) * 0.13, 1) : 0; return float4(s / w * k, k);
}
/* row 0 the colour; the rows after it how much higher the ground is there than thought: under a blow, at the seventeen points of a crack */
float4 raw_lift(int i)
{
    if (!CRACK && i > 0) return 0; float s = 0, w = 0, l = 0, lw = 0; [loop] for (int k = 0; k < 24; k++) { const float3 r = hash3(k * 2.31 + i * 0.77 + 9); const float2 m = CRACK ? float2(clamp(i * 7.5 + (r.x * 2 - 1) * 4, 0, 120), (r.y * 2 - 1) * 5) : float2(cos(r.x * TAU), sin(r.x * TAU)) * 13 * sqrt(r.y); const Frame f = frame_(m.x); float2 p; float up_, px; if (!spot(world(f, m, m, 0), f.z, p, up_, px)) continue; const float g = (1 - ss(0.8, 1.3, abs(up_))) / (1 + 4 * px * px); s += up_ * g; w += g; const float c = min(dot(KC.SampleLevel(cl, p / pic.xy, 0).rgb, LUM), 30), h = g / sqrt(max(c, 1e-5)); l += c * h; lw += h; }
    const float now = fresh.y; return w > 1.5 ? float4(s / w * now, l / max(lw, 1e-5) * now, 0, now) : now >= 1 ? float4(0, 0, 0, 1) : 0;
}
/* ================================================================== what the ground is made of */
/* stones upon stones in earth, size ft of the ground on one picture. r how high (1: an eighth of that), g 0 earth, else how pale the stone is, b grain */
float3 rubble(float2 u, float size, float px) { return STAR.SampleLevel(wr, float3(u / size, 3), log2(max(px * 768 / size, 1)) + 0.25).rgb; }
float3 rubble(float2 u, float size, float px, out float2 slope) { const float3 a = rubble(u, size, px); const float e = max(px, size / 500), k = size / 8 / e; slope = float2(rubble(u + float2(e, 0), size, px).r - a.r, rubble(u + float2(0, e), size, px).r - a.r) * k; return a; }
/* a: its colour in neutral light. deep: feet below the road; q: the place in the pattern (z as it lies there), look: which way the broken face looks there. rgb: colour, w: how far it stands out; big, fine: how the stones on it slope */
float4 stuff(float deep, float3 q, float3 look, float3 a, float px, out float3 big, out float3 fine)
{
    const float3 lk = abs(look), U = lk.z > max(lk.x, lk.y) || lk.y >= lk.x ? float3(1, 0, 0) : float3(0, 1, 0), V = lk.z > max(lk.x, lk.y) ? float3(0, 1, 0) : float3(0, 0, 1); const float2 u = float2(dot(q, U), dot(q, V)); float2 s0, s1; const float3 r0_ = rubble(u + SEED * 5, 8, px, s0), r1_ = rubble(u + 1.7, 2.1, px, s1);
    const float4 n0 = noise(q, 0.16, px), n1 = noise(q + 0.6, 0.52, px); const float l = max(dot(a, LUM), 1e-3), k = pow(clamp(l / 0.14, 0.2, 2.6), 0.75); const float3 tint = lerp(1, a / l, 0.65); const float wave = (n0.b - 0.5) * 0.7 + (n1.b - 0.5) * 0.25;
    const float stone = ss(0.08, 0.20, r0_.g), small_ = ss(0.08, 0.20, r1_.g); const float3 own_ = lerp(1, a / l, GROUND < 0.5 || GROUND > 3.5 ? 0.85 : 0.35), dark_ = float3(0.110, 0.099, 0.088) * own_, light_ = float3(0.292, 0.270, 0.242) * own_; float3 c; float h = 0.30 + 0.75 * r0_.r + 0.35 * (r1_.r - 0.3), hard_ = 0;
    const float3 soil = lerp(float3(0.142, 0.104, 0.072), float3(0.085, 0.063, 0.046), n0.r) * lerp(1, a / l, 0.65) * (0.55 + 0.9 * r1_.b); const float3 rough = lerp(lerp(soil, lerp(dark_, light_, r1_.g), small_ * 0.55), lerp(dark_, light_, r0_.g) * (0.72 + 0.56 * r1_.b), stone * 0.90);
    if (GROUND < 0.5 || GROUND > 3.5) {      /* a road, a stone floor: a hard layer, paler where it is freshly broken, with stones in it; gravel; earth */
        const float3 hard = clamp(l, 0.08, 0.26) / k * tint * (GROUND > 3.5 ? 1.35 : 1.25) * (0.75 + 0.50 * n1.r) + 0.030; const float3 broken = lerp(hard * (0.45 + 0.7 * r1_.b), hard * (0.70 + 1.10 * r1_.g) + 0.025 * r1_.g, small_ * 0.85); const float e1 = ss(0.42, 0.58, deep + wave * 0.35), e2 = ss(0.75, 1.15, deep + wave * 0.5); c = lerp(broken, lerp(rough * 1.15 + 0.02, rough, e2), e1); hard_ = 1 - e1; h = lerp(h, 0.55 + 0.6 * r1_.r, hard_);
    }
    else if (GROUND < 1.5) c = lerp(tint * clamp(l, 0.05, 0.22) / k, rough, ss(0.05, 0.9, deep + wave * 0.4)) * (0.8 + 0.4 * n1.b);
    else if (GROUND < 2.5) { c = tint * clamp(l, 0.10, 0.38) / k * lerp(1.0, 0.72, ss(0.1, 1.2, deep + wave * 0.3)) * (0.86 + 0.28 * n1.b); h = 0.6 + 0.4 * r1_.b; hard_ = 1; s1 *= 0.25; }
    else c = lerp(lerp(soil, tint * clamp(l, 0.03, 0.14) / k, 0.5), rough, ss(0.02, 0.35, deep + wave * 0.3)) * (0.8 + 0.4 * n1.b);
    big = (U * s0.x + V * s0.y) * (1 - hard_ * 0.92); fine = (U * s1.x + V * s1.y) * lerp(0.8, 1, hard_); return float4(c * k, h);
}

/* ================================================================== slabs and stones */
struct Body { float4 p : SV_Position; float3 w : W; float3 r : R; float3 q : Q; float3 e : E; nointerpolation float4 d : D; nointerpolation float4 u : U; nointerpolation float4 g : G; };      /* where it is, where that lay before, its place in the pattern; e: x how near its edge; d: the ground's colour there; w kind: 0 top, 1 broken side, 2 below, 3 a stone; u: the way up from the slab, w: seconds since it broke out; g: the way up from the ground, how much sun is kept away */
float3 turned(float3 v, float3 a, float w) { const float s = sin(w), c = cos(w); return v * c + cross(a, v) * s + a * (dot(a, v) * (1 - c)); }
/* how a heavy thing swings into its place, and its jump */
float swing(float t) { return 1 - exp(-6.0 * t) * (cos(10.5 * t) + 0.25 * sin(10.5 * t)); }
float jump(float t, float T) { const float x = t / T, y = (t - T) / (T * 0.45); return x < 1 ? 4 * x * (1 - x) : y < 1 ? 0.13 * 4 * y * (1 - y) : 0; }
struct Slab { float2 at, out_; float half_, thick, rnd, kind, tilt, high, twist, late, area, across; };
Slab slab_of(uint i) { const float4 a = asfloat(VB.Load4(i * 64)), b = asfloat(VB.Load4(i * 64 + 16)), c = asfloat(VB.Load4(i * 64 + 32)), d = asfloat(VB.Load4(i * 64 + 48)); Slab s; s.at = a.xy; s.out_ = a.zw; s.half_ = b.x; s.thick = b.y; s.rnd = b.z; s.kind = b.w; s.tilt = c.x; s.high = c.y; s.twist = c.z; s.late = c.w; s.area = d.x; s.across = d.y; return s; }
/* No slab stands up before the eye itself, between a car and the one who drives it: there they stay low. From higher up they hide nothing. */
float room(float3 P, float3 z_) { const float3 e = eye.xyz - P; const float h = dot(e, z_); return max(ss(7, 23, length(e - z_ * h)), ss(13, 21, h)); }
/* One of the five places that give a slab's edge its colour. Called five times by hand, not in an [unroll] loop: with an [unroll] loop behind "if (sun_) return" Wine's compiler does not finish vs_slab_sun, and the setup on Linux stood still there. The code Windows makes of it is the same to the byte. */
void tint(float3 P, float3 z_, float l0, inout float3 c, inout float n) { const float4 g = seen(P, z_); const float l = min(dot(g.rgb, LUM), 30) / l0, w = g.w / (1 + 0.25 * l * l) /* a snowflake before it counts little */; c += min(g.rgb, 30) * w; n += w; }
Body slab_point(uint i, bool sun_)
{
    Body o = (Body)0; o.p = float4(0, 0, -2, 1); const uint4 v = VB.Load4(SLABS * 64 + (i + (uint)fresh.z) * 16); const float3 p = asfloat(v.xyz); const uint kind = v.w & 3; const Slab s = slab_of(v.w >> 2); const Frame f = frame(s.at.x); const float t = since_at(f, s.at) - s.late; if (t <= 0 || THERE <= 0) return o;
    const float far_ = CRACK ? saturate(s.at.x / 90) : 0, kz = CRACK ? lerp(0.85, 1.2, s.rnd) : KX, back = ss(s.rnd * 0.35, 0.65 + s.rnd * 0.35, SUNK), stay = 1 - back; const float3 mid = world(f, s.at, s.at, 0); const float soft = (GROUND > 0.5 && GROUND < 2.5 ? (GROUND > 1.5 ? 0.45 : 0.75) : 1) * room(mid, f.z);      /* sand and earth do not stand as steeply */
    /* its low edge lies in the hole, the other one is thrown up; it jumps, turns over too far, falls back and stays */
    const float low_ = CRACK ? 1 : lerp(0.22, 1, ss(-0.85, -0.30, dot(s.at / max(length(s.at), 0.1), float2(cos(fresh.w), -sin(fresh.w))))); const float J = jump(t, 0.42 + 0.16 * s.rnd) * low_, lean = min(s.tilt * (1 + 0.40 * far_), 1.25), tilt = (lean * swing(t) * low_ + 0.30 * lean * J) * stay * soft, twist = s.twist * swing(t) * stay; float3 e = float3(lay(p.xy - s.at), p.z * kz); const float3 O = float3(normalize(lay(s.out_)), 0), A = float3(-O.y, O.x, 0); const float3 H = O * s.half_ * 0.86 * lerp(KX, KY, abs(O.y)) + float3(0, 0, -s.thick * kz * 0.55);
    e = turned(e - H, A, tilt) + H; e = turned(e, float3(0, 0, 1), twist); e.z += (s.high * (1 + 0.5 * far_) * kz * J + (s.kind < 0.5 ? 0.25 + 0.45 * far_ : 0.05) * swing(t) * stay) * soft + 0.012; e += O * 0.5 * swing(t) * stay * s.tilt;
    const float3 U = turned(turned(float3(0, 0, 1), A, tilt), float3(0, 0, 1), twist); o.w = mid + f.x * e.x + f.y * e.y + f.z * e.z; if (sun_) { o.p = float4(0, 0, 0, 1); return o; }
    const float2 e0 = lay(p.xy - s.at); o.r = mid + f.x * e0.x + f.y * e0.y; o.q = float3(p.xy, p.z + s.rnd * 7); o.e = float3(0, p.z, here().y); o.u = float4(f.x * U.x + f.y * U.y + f.z * U.z, t); o.g = float4(f.z, f.shade); o.d.w = kind; o.p = on_screen(o.w);
    const float3 c0 = dye(); const float l0 = max(dot(c0, LUM), 1e-5); float3 c = c0 * 1.5; float n = 1.5; tint(mid + f.x * -0.55 * s.half_ + f.y * -0.55 * s.across, f.z, l0, c, n); tint(mid + f.x * 0.55 * s.half_ + f.y * -0.55 * s.across, f.z, l0, c, n); tint(mid + f.x * -0.55 * s.half_ + f.y * 0.55 * s.across, f.z, l0, c, n); tint(mid + f.x * 0.55 * s.half_ + f.y * 0.55 * s.across, f.z, l0, c, n); tint(mid + f.x * 0 * s.half_ + f.y * 0 * s.across, f.z, l0, c, n); o.d.rgb = c / n; return o;
}
Body vs_slab(uint i : SV_VertexID) { return slab_point(i, false); }
float4 vs_slab_sun(uint i : SV_VertexID) : SV_Position { const Body b = slab_point(i, true); if (b.p.z < -1) return b.p; const float4 w = float4(b.w, 1); return float4(dot(w, sh0) * 2 - 1, 1 - dot(w, sh1) * 2, dot(w, sh2), 1); }
/* a stone: twenty faces round a lump */
static const float3 ICO[12] = { float3(-0.526, 0.851, 0), float3(0.526, 0.851, 0), float3(-0.526, -0.851, 0), float3(0.526, -0.851, 0), float3(0, -0.526, 0.851), float3(0, 0.526, 0.851), float3(0, -0.526, -0.851), float3(0, 0.526, -0.851), float3(0.851, 0, -0.526), float3(0.851, 0, 0.526), float3(-0.851, 0, -0.526), float3(-0.851, 0, 0.526) };
static const uint FACE[60] = { 0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8, 3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1 };
Body stone_point(uint i, uint k, bool sun_)
{
    Body o = (Body)0; o.p = float4(0, 0, -2, 1); const float s0 = k * 3.17 + SEED * 91; const float3 r = hash3(s0), r2 = hash3(s0 + 311), r3 = hash3(s0 + 733); const float g = 62; float2 m; float3 v; float size, late;
    if (CRACK) { m = float2(r.x * 121, (r.y * 2 - 1) * 2.4); v = float3(8 + 20 * r2.x, (r.y * 2 - 1) * 22 + (r2.y - 0.5) * 12, 16 + 32 * r2.z); size = 0.08 + 0.46 * r3.x * r3.x * r3.x * r3.x; late = 0.10 * r3.y; }
    else { const float a = r.x * TAU, q = 1.5 + 7 * r.y; m = float2(cos(a), sin(a)) * q; const float out_ = (7 + 34 * r2.x * r2.x) * (0.45 + 0.55 * more.z); v = float3(cos(a) * out_, sin(a) * out_, (12 + 32 * r2.z) * (0.4 + 0.6 * more.z)); size = (0.08 + 0.42 * r3.x * r3.x * r3.x * r3.x) * KX; late = 0.05 * r3.y; }
    const Frame f = frame(m.x); const float t = since_at(f, m) - late; if (t <= 0 || THERE <= 0) return o; size *= ss(1.02, 0.55 + 0.35 * r3.z, SUNK) * (GROUND > 1.5 && GROUND < 2.5 ? 0.6 : 1); if (size < 0.01) return o;
    const float3 e = CRACK ? float3(0, m.y * KY, 0) : float3(m * KX, 0); const float t1 = 2 * v.z / g; float3 P; float roll = 4 + 14 * r3.z, w; if (t < t1) { P = e + v * t - float3(0, 0, 0.5 * g * t * t); w = roll * t; }
    else { const float u = t - t1, vz = v.z * 0.28, t2 = 2 * vz / g; P = e + float3(v.xy * t1, 0); P.xy += v.xy * 0.30 * (1 - exp(-3.2 * u)) / 3.2; P.z = u < t2 ? vz * u - 0.5 * g * u * u : 0; w = roll * t1 + (1 - exp(-4 * u)) * 1.6; }
    P.z += size * 0.30; const uint face = i / 12, part_ = i % 12, corner = part_ % 3; const float3 a0 = ICO[FACE[face * 3]], a1 = ICO[FACE[face * 3 + 1]], a2 = ICO[FACE[face * 3 + 2]]; const uint sub = part_ / 3; float3 d = sub == 3 ? (corner == 0 ? a0 + a1 : corner == 1 ? a1 + a2 : a2 + a0) : sub == 0 ? (corner == 0 ? a0 + a0 : corner == 1 ? a0 + a1 : a0 + a2) : sub == 1 ? (corner == 0 ? a1 + a1 : corner == 1 ? a1 + a2 : a1 + a0) : (corner == 0 ? a2 + a2 : corner == 1 ? a2 + a0 : a2 + a1); d = normalize(d);
    { const float4 h = N.SampleLevel(wr, d * 0.10 + r3 + k * 0.37, 0), h1 = N.SampleLevel(wr, d * 0.23 + r2 + k * 0.11, 0); d *= 0.55 + 0.55 * h.r + 0.45 * h1.b; const float3 cut_ = normalize(r - 0.5 + 1e-3); d -= cut_ * max(dot(d, cut_) - 0.42, 0); d *= float3(1.1, 0.68 + 0.5 * r3.x, 0.55 + 0.45 * r3.y); } const float3 A = unit(r2 * 2 - 1 + 0.01); const float3 q = turned(d, A, w) * size * ss(1.5, 7, length(f.c + f.x * P.x + f.y * P.y + f.z * P.z - eye.xyz)); const float3 L = P + q; o.w = f.c + f.x * L.x + f.y * L.y + f.z * L.z; if (sun_) { o.p = float4(0, 0, 0, 1); return o; }
    const float away = length(o.w - eye.xyz); if (size < 0.45 * pixel_at(away) || away < 2.5) return o; o.r = o.w; o.q = d * size * 1.3 + r * 9; o.e = float3(1, r.z < 0.45 ? 0.2 : r.z < 0.75 ? 0.65 : 1.3, here().y); o.u = float4(f.z, t); o.g = float4(f.z, f.shade); o.d = float4(dye(), 3); o.p = on_screen(o.w); return o;
}
Body vs_stone(uint i : SV_VertexID, uint k : SV_InstanceID) { return stone_point(i, k, false); }
float4 vs_stone_sun(uint i : SV_VertexID, uint k : SV_InstanceID) : SV_Position { const Body b = stone_point(i, k, true); if (b.p.z < -1) return b.p; const float4 w = float4(b.w, 1); return float4(dot(w, sh0) * 2 - 1, 1 - dot(w, sh1) * 2, dot(w, sh2), 1); }
float4 raw_body(Body i)
{
    HERE = float2(i.g.w, i.e.z); const float3 e = eye.xyz - i.w; const float away = length(e); const float3 v = e / away; const float kind = i.d.w, px = pixel_at(away), near_ = ss(0.10, 0.02, px); float3 n = unit(cross(ddx(i.w), ddy(i.w))); if (dot(n, v) < 0) n = -n;
    const float3 E0 = light_up(i.g.xyz, i.g.w), a = i.d.rgb / E0; const float high = dot(i.w - (i.r - i.g.xyz * 0), i.g.xyz); float3 c; const float free_ = 1 - i.g.w;
    if (kind < 0.5) {      /* the road's own picture, on the slab */
        n = i.u.xyz; const float4 g = noise(i.q, 1.35, px), g1 = noise(i.q + 0.1, 4.2, px); n = unit(n + ((g.rgr - 0.5) * 0.10 + (g1.grg - 0.5) * 0.16 * near_)); float4 s = seen(i.r, i.g.xyz); { const float ld = max(dot(i.d.rgb, LUM), 1e-4), l = max(dot(s.rgb, LUM), 1e-4) / ld; float most = l; [branch] if (l > 1.4) most = max(l, around(i.r, i.g.xyz) / ld); s.rgb = lerp(s.rgb * min(max(pow(l, -0.4), 0.60 / l), 2.6 / l), i.d.rgb, ss(7, 12, most)); } /* the shadow of a car that lay there stays on the ground, and the sun's glitter, and the snow that falls before it */ const float3 b = lerp(i.d.rgb * (0.85 + 0.3 * g.b), s.rgb, s.w); const float sh = in_sun(i.w + n * 0.12, 1.2);
        const float3 E = light_on(n, sh * free_, lerp(0.55, 1, saturate(dot(n, i.g.xyz))) * under(sh)); const float still = THERE * (1 - SUNK * 0.7); c = b * lerp(1, clamp(E / E0, 0.10, 2.4), saturate(still + 0.3)) * lerp(1, 0.84 + 0.32 * (g1.g * 0.5 + g.b * 0.5), 0.8 * still);
        /* grain of stones, and old cracks as thin as a hair: a bare slab looks like painted board */ const float w0 = max(px * 1.2, 0.035), h = abs(STAR.SampleLevel(wr, float3(i.q.xy / 25 + SEED * 0.37, fmod(what.y + 1, 3)), log2(max(px * 768 / 25, 1))).r * 2 - 1) * 1.1 + (g.g - 0.5) * 0.05, line_ = (1 - ss(0.25 * w0, 1.5 * w0, h)) * saturate(0.12 / w0) * ss(0.30, 0.55, g1.r);
        c *= lerp(1, (0.80 + 0.42 * rubble(i.q.xy, 3.1, px).b) * (1 - 0.62 * line_), saturate(still * 1.5) * saturate(0.25 / px));
    }
    else {
        const float deep = kind > 2.5 ? i.e.y : -i.e.y; const float3 q1 = ddx(i.q), q2 = ddy(i.q), w1 = ddx(i.w), w2 = ddy(i.w), x1 = cross(w2, n), x2 = cross(n, w1); const float det = dot(w1, x1); float3 b0, b1; const float4 m = stuff(deep, i.q, cross(q1, q2), a, px, b0, b1);
        if (kind > 1.5 && kind < 2.5) n = unit(n * 0.30 - i.u.xyz * 0.70); const float3 slope = b0 + b1; n = unit(n - (x1 * dot(q1, slope) + x2 * dot(q2, slope)) * (abs(det) > 1e-9 ? 1 / det : 0) * 0.9); const float sh = in_sun(i.w + n * 0.15, 1.2);
        const float ao = (kind > 1.5 && kind < 2.5 ? 0.55 : 0.85) * (0.62 + 0.6 * m.w) * under(sh); c = m.rgb * light_on(n, sh * free_, ao);
    }
    return float4(c, 1);
}

/* ================================================================== the ground itself: cracks and holes, the edges that catch the light, the shadows that lie on it. The scene is multiplied by k and c is added */
struct Lay { float4 c : SV_Target0; float4 k : SV_Target1; float z : SV_Depth; };
float4 pattern(float2 m, float lod) { const float2 u = CRACK ? float2((m.x + 4) / 128, m.y / 22 + 0.5) : m / 44 + 0.5; if (any(abs(u - 0.5) > 0.5)) return float4(1, 0, 1, 1); return CRACK ? STRIP.SampleLevel(cl, float3(u, what.y), lod) : STAR.SampleLevel(cl, float3(u, what.y), lod); }
/* x: how far from the edge of an opening, below 0 inside; y: how deep it is here */
float2 hollow(float2 m, float4 k, float lod, float open_)
{
    const float px = exp2(lod) / 17; const float r = rubble(m + SEED * 5, 8, px).r - 0.36, d = (k.r * 2 - 1) * 2 - r * 0.20 + (1 - open_) * 0.8; const float floor_ = k.g * 3 * lerp(0.35, 1, THERE), lump = r * (GROUND > 1.5 && GROUND < 2.5 ? 0.35 : 1.15);
    return float2(d, clamp(min(-d * 3.4, floor_ - lump * saturate(floor_ * 0.7)), 0, 3));
}
float2 hollow(float2 m, float lod, float open_) { return hollow(m, pattern(m, lod), lod, open_); }
struct Flat { float4 p : SV_Position; };
Flat vs(uint i : SV_VertexID) { Flat o; o.p = float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); return o; }
Lay raw_ground(Flat a_)
{
    Lay o; o.c = 0; o.k = 1; const int2 q = (int2)a_.p.xy; const float z = KZ.Load(int3(q, 0)); o.z = z; if (z > 0.99999) discard; const float3 far_ = far_at(a_.p.xy); const float len = length(far_), away = len * share(z); const float3 v = far_ / len, P = eye.xyz + v * away;
    if (life.w >= 0.5) { const float2 s = float2(dot(float4(P, 1), sh0), dot(float4(P, 1), sh1)); if (any(abs(s - 0.5) > 0.5)) discard; }      /* outside the box that the sun's picture is of lies nothing of it, neither cracks nor shadow */
    Frame f; const float3 m = place(P, f); const float t = since_at(f, m.xy); float3 mul = 1, add = 0; float3 n;
    {   /* which way the surface looks: from its neighbours, those on the same surface */
        const float2 p = a_.p.xy; const float3 c = v * away, l = far_at(p - float2(1, 0)) * share(KZ.Load(int3(q - int2(1, 0), 0))), r = far_at(p + float2(1, 0)) * share(KZ.Load(int3(q + int2(1, 0), 0))), u = far_at(p - float2(0, 1)) * share(KZ.Load(int3(q - int2(0, 1), 0))), w = far_at(p + float2(0, 1)) * share(KZ.Load(int3(q + int2(0, 1), 0)));
        const float3 dx = dot(l - c, l - c) < dot(r - c, r - c) ? c - l : r - c, dy = dot(u - c, u - c) < dot(w - c, w - c) ? c - u : w - c; n = unit(cross(dy, dx)); if (dot(n, v) > 0) n = -n; }
    const float3 E0 = light_up(f.z, f.shade); const float lit = 1 - f.shade; float hole = 0;
    /* the shadow of what stands and flies here */
    const float sh = in_sun(P + n * 0.10, 1.4); mul *= lerp(1, sh, (pic.w > 0.5 ? 0.55 : sun.w * lit * 0.88) * THERE);
    [branch] if (abs(m.z) < 1.5 && dot(n, f.z) > 0.72 && t > 0 && THERE > 0) {
        const float px = pixel_at(away), steep = max(-dot(v, f.z), 0.03), lod = clamp(log2(max(px / sqrt(steep) * 17, 1)), 0, 4), open_ = ss(0, 0.07, t), old = THERE;
        const float e = 0.09; const float4 k = pattern(m.xy, lod); [branch] if (k.r < 0.985 || k.b < 0.985) { const float2 h = hollow(m.xy, k, lod, open_); const float2 G = float2(pattern(m.xy + float2(e, 0), lod).r - pattern(m.xy - float2(e, 0), lod).r, pattern(m.xy + float2(0, e), lod).r - pattern(m.xy - float2(0, e), lod).r) * 2 / e; const float2 g_ = G / max(length(G), 0.3);
        /* how wide a pixel is across the edge there */
        const float3 vl = float3(dot(v, f.x) / KX, dot(v, f.y) / KY, dot(v, f.z) / KX); const float2 along = vl.xy / max(length(vl.xy), 1e-4); const float wide = px * lerp(1, 1 / steep, abs(dot(along, g_))) / KY, cov = saturate(0.5 - h.x / max(wide, 0.012)) * old;
        /* hair cracks: thin and dark, a light edge on the side away from the sun */
        const float hd = (k.b - 0.1) / 0.9 + (1 - open_) * 0.4 + (noise(float3(m.xy, 0.3), 1.9, wide).b - 0.5) * 0.05, hair = saturate(0.55 - (hd - 0.012) / max(wide, 0.03)) * min(1, 0.09 / max(wide, 0.03) + 0.25) * old; mul *= 1 - 0.88 * hair;
        /* the edge of an opening: chipped, pale, lit when it looks towards the light */
        const float pl = px / sqrt(steep); const float4 n1 = noise(float3(m.xy, 0.2), 0.8, pl), n2 = noise(float3(m.xy, 0.7), 2.6, pl); const float chip = ss(0.34, 0.02, h.x + (n1.g - 0.35) * 0.34) * old * (GROUND > 1.5 && GROUND < 2.5 ? 0.4 : 1) * lerp(0.12, 1, ss(0.3, 1.0, k.g * 3)) * (1 - 0.6 * saturate(SUNK)); const float3 nb = unit(f.z - (f.x * g_.x + f.y * g_.y) * 0.95 + (n2.rgb - 0.5) * 0.5); mul *= lerp(1, clamp(light_on(nb, lit * sh, 0.9) / E0, 0.2, 2.2) * (1.12 + 0.5 * (n2.g - 0.4)), chip * 0.85);
        /* dust lies round it */
        const float3 a = dye() / E0; const float powder = saturate(exp(-max(h.x, 0) * 0.85) * 1.22 - 0.22) * ss(0.30, 0.75, n1.r * 0.6 + n2.a * 0.2 + 0.18) * 0.42 * old * ss(0, 0.5, t) * lerp(0.08, 1, ss(0.3, 1.0, k.g * 3)) * (1 - 0.7 * saturate(SUNK)); const float3 pale = clamp(dot(a, LUM), 0.05, 0.4) * lerp(a / max(dot(a, LUM), 1e-3), float3(1.12, 1.0, 0.86), 0.6) * 1.35 + 0.015; add += pale * light_on(n, sh * lit, 1) * powder; mul *= 1 - powder;
        [branch] if (cov > 0.003) {      /* into the opening: the ray goes down until it meets a wall or the rubble */
            const float down = max(-vl.z, 0.02), fl = length(vl.xy); float x = 0, dep = 0; float2 c = m.xy; [loop] for (int i = 0; i < 22; i++) { const float g = hollow(c, lod, open_).y - dep; if (g < 0.010) break; x += 0.80 * g / (down + 3.6 * fl); c = m.xy + vl.xy * x; dep = down * x; if (x > 40) break; }
            const float2 hh = hollow(c, lod, open_); const float gx = hollow(c + float2(e, 0), lod, open_).y - hollow(c - float2(e, 0), lod, open_).y, gy = hollow(c + float2(0, e), lod, open_).y - hollow(c - float2(0, e), lod, open_).y; const float3 at_ = float3(c, -dep), wall = unit(float3(gx, gy, 2 * e)); float3 b0, b1; const float4 s = stuff(dep * KX, at_, wall, a, pl, b0, b1); const float3 nl = unit(wall - b1 - b0 * (1 - ss(0.5, 0.8, wall.z))); const float3 nw = unit(f.x * nl.x + f.y * nl.y + f.z * nl.z);
            const float3 sl = float3(dot(sun.xyz, f.x), dot(sun.xyz, f.y), max(dot(sun.xyz, f.z), 0.02)); float lets = 1; [loop] for (int j = 1; j < 6; j++) { const float y = j * j * 0.045 / sl.z * max(dep, 0.3); const float dd = dep - sl.z * y; if (dd < 0) break; lets = min(lets, ss(-0.10, 0.12, hollow(c + sl.xy * y, lod, open_).y - dd)); }
            const float inside = saturate(-hh.x), broad = ss(0.20, 1.10, k.g * 3), ao = 1 / (1 + 1.25 * dep / (0.28 + 1.5 * inside)) * lerp(0.30, 1, broad); const float3 c_ = s.rgb * light_on(nw, sh * lit * lets * lerp(0.10, 1, broad), ao * (0.7 + 0.5 * s.w)) * lerp(1, 0.38, saturate(SUNK)); add = lerp(add, c_, cov); mul *= 1 - cov; hole = x * cov; if (cov > 0.5) o.z = saturate(unshare((away + x) / len));
        } }
    }
    /* a blow's flash: sparks and glowing metal light up road, walls and cars for a moment */
    [branch] if (life.w < 0.5) { const float3 a = at.xyz + az.xyz * 2.5 - P; const float d = dot(a, a), y = saturate(1 - d * d / 5e6); const float3 l = fire(0.62) * 260 * more.z * exp(-life.w * 13) * saturate(dot(n, a) / sqrt(d) * 0.75 + 0.25) / (d + 18) * y * y; mul += l / max(dot(up.rgb * 0.8 + sunc.rgb * sun.z * 0.35, LUM), 0.10 * disp.w) * mul; }
    if (all(abs(mul - 1) < 0.002) && dot(add, 1) < 1e-4) discard; o.k = float4(mul, 1); o.c = float4(add, 1); return o;
}

/* ================================================================== dust: rays through it, in a small picture first */
struct Out { float4 c : SV_Target0; float2 z : SV_Target1; };
static const float BAYER[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
float jitter(float2 p) { const int2 i = (int2)p & 3; return (BAYER[i.y * 4 + i.x] + 0.5) / 16; }
#define DUST_LIFE 3.8
/* how thick the dust is at P; px: how many feet a point of the small picture is wide there (nothing finer than that: it would comb); lump: its own unevenness there, for the light; f: its frame */
float dust(float3 P, float px, out float lump, out float shaded, out Frame f, out float high)
{
    const float3 m = place(P, f); float body, a, thin; float3 q; lump = 0.5; high = shaded = 0;
    if (!CRACK) {
        a = AGE; const float2 g = m.xy * KX; const float r = length(g), R = KX * (4 + 28 * (1 - exp(-2.6 * a))), w = 2.0 + 4.2 * (1 - exp(-2.2 * a)), h = KX * (2.6 + 4.6 * (1 - exp(-2.4 * a))); const float2 d = g / max(r, 0.1);
        const float ring = 1 - length(float2((r - R) / w, (m.z - 0.30 * h) / (0.80 * h))), in_ = lerp(-1, (1 - m.z / (0.62 * h)) * 0.50 - 0.10 * a, ss(R + 1.5, R - 3.5, r)); const float Hp = KX * more.z * 12 * (1 - exp(-5.5 * a)), Rp = KX * (2.6 + 4.2 * (1 - exp(-2.6 * a))), plume = (1 - length(float2(r / Rp, (m.z - 0.38 * Hp) / (0.70 * Hp + 0.5)))) * ss(1.5, 0.3, a) - 0.6 * ss(0.5, 1.6, a);
        body = max(ring, max(in_, plume)); const float grow = 1 + 0.9 * (1 - exp(-1.6 * a)); q = float3(m.xy * KX / grow, m.z / (0.75 + 0.25 * grow) - 2.0 * a); thin = 0.90 * exp(-a * 1.9) + 0.13; high = m.z / h;
    }
    else {
        a = f.since - abs(m.y) * 0.004; if (a < 0) return 0; const float u = m.x / 6.3 + SEED * 7, i = floor(u), x = ss(0, 1, u - i), hc = lerp(hash(i), hash(i + 1), x), Hc = (6.0 + 10.0 * hc) * (1 - exp(-3.6 * a)) * exp(-a * 0.10), wc = (3.2 + 6.4 * (1 - exp(-1.5 * a))) * (0.8 + 0.4 * hc), l = m.y * KY + (hash(i + 9) - 0.5) * 2;
        body = 1 - length(float3(max(max(1.5 - m.x, m.x - 118.5), 0) / 4.5, l / wc, (m.z - 0.36 * Hc) / (0.70 * Hc + 0.6))); q = float3(m.x, l, m.z - 5 * (1 - exp(-2.0 * a))) - float3(0, 0, a); q.xy *= 1 - 0.18 * (1 - exp(-1.5 * a)); thin = 0.95 * exp(-a * 1.15) + 0.14; high = m.z / max(Hc, 1);
    }
    if (body < -0.45 || a > DUST_LIFE) return 0; const float lod = log2(max(px, 0.01) * 64) + 0.6, l1 = max(lod - 2.9, 0); const float4 n0 = N.SampleLevel(wr, q * 0.052 + SEED, max(lod - 4.2, 0)), n1 = N.SampleLevel(wr, q * 0.135 + (n0.gbr - 0.5) * 0.22, l1); lump = n0.r * 0.52 + n1.r * 0.34 + 0.065;
    { const float3 qs = q + float3(dot(sun.xyz, f.x), dot(sun.xyz, f.y), dot(sun.xyz, f.z)) * 1.8; shaded = N.SampleLevel(wr, qs * 0.052 + SEED, 0).r * 0.52 + N.SampleLevel(wr, qs * 0.135 + (n0.gbr - 0.5) * 0.22, l1).r * 0.34 + 0.065; }      /* as thick as this it is a little nearer to the sun */
    const float4 n2 = N.SampleLevel(wr, q * 0.37 + (n1.brg - 0.5) * 0.25, max(lod - 1.4, 0)); lump += n2.g * 0.14 + (n2.r - 0.5) * 0.10 - 0.065;
    const float old = ss(0.4, DUST_LIFE, a), d = ss(0.0, 0.42 + 0.3 * old, body * 1.15 + (lump - 0.50) * (1.8 + 0.6 * old) - (CRACK ? 0.06 : 0.20) - 0.30 * old); return d * thin * ss(0, 0.05, a) * ss(-0.6, 0.2, m.z + 0.4) * ss(DUST_LIFE, DUST_LIFE - 1.2, a);
}
Out raw_dust(Flat a)
{
    Out o; o.c = 0; const float2 p = a.p.xy * pic.z; const float3 far_ = far_at(p); const float len = length(far_); const float3 v = far_ / len; const float end = len * share(Z.Load(int3(min(p, pic.xy - 1), 0))); o.z = end; const float3 e = eye.xyz - bo.xyz; float t0 = 0.8, t1 = min(end, 420);
    const float4 ax_[3] = { bx, by, bz }; [unroll] for (int k = 0; k < 3; k++) { const float A = dot(e, ax_[k].xyz), B = dot(v, ax_[k].xyz), b = abs(B) < 1e-4 ? 1e-4 : B, u = (-ax_[k].w - A) / b, w = (ax_[k].w - A) / b; t0 = max(t0, min(u, w)); t1 = min(t1, max(u, w)); } if (t1 <= t0) return o;
    const float j = jitter(a.p.xy), wide = pixel_at(1) * pic.z; float T = 1, near_ = end, t = t0; float3 L = 0; const float3 G0 = dye() / max(dot(dye(), LUM), 1e-6); const float3 base = lerp(float3(0.290, 0.260, 0.228), float3(0.250, 0.230, 0.208), hash(SEED * 7));
    [loop] for (int i = 0; i < 28; i++) {
        const float dt = max(1.0, max((t1 - t0) / 28, t * 0.022)); const float s = t + dt * j; if (s > t1 || T < 0.03) break; t += dt; const float3 P = eye.xyz + v * s; float lump, l2, high; Frame f; const float d = dust(P, wide * s, lump, l2, f, high); if (d < 0.004) continue;
        /* lit by the sun where it is thinner towards it, by the sky from above */
        const float lit = saturate(0.40 + (lump - l2) * 3.4 + 0.25 * high) * exp(-saturate(d + (l2 - lump) * 3.0) * saturate(1.3 - 0.8 * high) * 1.5); const float3 E0 = light_up(f.z, f.shade); const float3 al = G0 * BRIGHT / E0; const float l = max(dot(al, LUM), 1e-3); const float3 dirt = lerp(1, al / l, GROUND < 0.5 ? 0.60 : 0.75) * base * clamp(pow(l / 0.16, 0.5), 0.55, 1.6);
        const float3 c = dirt * (sunc.rgb * (1 - f.shade) * (0.07 + 0.66 * lit) * (0.35 + 0.65 * saturate(sun.z + 0.2)) + lerp(below(), up.rgb, 0.45 + 0.45 * saturate(high)) * (0.45 + 0.55 * saturate(0.35 + (lump - 0.45) * 2.2 + 0.4 * high))) * here().y + fire(0.60) * 0.17 * more.z * (CRACK ? 0 : exp(-AGE * 13));
        const float k = exp(-d * dt * 0.62 * ss(1.5, 9, s) * ss(0, 1.1, end - s + 0.35)); L += T * (1 - k) * c; if (d > 0.25) near_ = min(near_, s); T *= k;
    }
    o.c = float4(L, 1 - T); o.z = float2(end, near_); return o;
}
Out raw_empty(Flat a) { Out o; o.c = 0; const float2 p = a.p.xy * pic.z; o.z = length(far_at(p)) * share(Z.Load(int3(min(p, pic.xy - 1), 0))); return o; }
/* the sixteen places a ray can begin at, together: each of the small picture's points takes the mean of the 4 x 4 round it that lie on the same surface: one part by the distance goes evenly over a flat one */
float near_by(int2 p, int2 lo, int2 hi) { return 1 / max(D.Load(int3(clamp(p, lo, hi), 0)).x, 0.1); }
float4 raw_soft(Flat a)
{
    const int2 p = (int2)a.p.xy, lo = (int2)part.xy, hi = (int2)part.zw - 1; const float c = 1 / max(D.Load(int3(p, 0)).x, 0.1); float2 g; { const float l = c - near_by(p - int2(1, 0), lo, hi), r = near_by(p + int2(1, 0), lo, hi) - c, u = c - near_by(p - int2(0, 1), lo, hi), d = near_by(p + int2(0, 1), lo, hi) - c; g = float2(abs(l) < abs(r) ? l : r, abs(u) < abs(d) ? u : d); }
    float4 s = 0; float W = 0; [unroll] for (int y = -2; y < 2; y++) [unroll] for (int x = -2; x < 2; x++) { const int2 q = clamp(p + int2(x, y), lo, hi); const float w = 1 / (0.03 + abs(near_by(q, lo, hi) / max(c + dot(g, float2(q - p)), c * 0.2) - 1)); s += C.Load(int3(q, 0)) * w; W += w; } return s / W;
}
/* the small picture at a pixel of the scene: of its four neighbours those count whose surface lies as far away as this pixel's */
float4 small_at(float2 p, float end)
{
    const float2 q = p / pic.z - 0.5, f = frac(q); const int2 b = (int2)floor(q); float4 s = 0, c[4]; float W = 0, m = 0; float2 k[4]; [unroll] for (int i = 0; i < 4; i++) { const int2 o = int2(i & 1, i >> 1), g = clamp(b + o, (int2)part.xy, (int2)part.zw - 1); c[i] = C.Load(int3(g, 0)); k[i] = float2((i & 1 ? f.x : 1 - f.x) * (i >> 1 ? f.y : 1 - f.y), end / max(D.Load(int3(g, 0)).x, 0.1)); m += k[i].x * k[i].y; }
    const float flat_ = ss(0.10, 0.02, abs(m - 1)); [unroll] for (int j = 0; j < 4; j++) { const float w = k[j].x * lerp(0.02 / (0.02 + abs(k[j].y - 1)), 1, flat_); s += c[j] * w; W += w; } return s / max(W, 1e-6);
}
float4 raw_over(Flat a) { return small_at(a.p.xy, length(far_at(a.p.xy)) * share(Z.Load(int3(a.p.xy, 0)))); }

/* ================================================================== sparks and glowing metal: thin, added */
static const float2 QUAD[6] = { float2(0, -1), float2(0, 1), float2(1, -1), float2(1, -1), float2(0, 1), float2(1, 1) };
struct Spark { float4 p : SV_Position; float2 u : U; float3 c : C; float w : W; };
Spark vs_spark(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Spark o; o.p = float4(0, 0, -2, 1); o.u = 0; o.c = 0; o.w = 0; if (CRACK) return o; const float s0 = k * 7.13 + SEED * 300; const float3 r = hash3(s0), r2 = hash3(s0 + 411); const bool chip = k % 7 == 0; const float life_ = chip ? 0.9 + 1.1 * r2.x : 0.22 + 0.75 * r2.x * r2.y; const float t = AGE; if (t >= life_ || r2.z > 0.35 + 0.65 * more.z) return o; const float2 q = QUAD[i % 6]; const float a = r.x * TAU, sp = (chip ? 14 + 26 * r2.y : 28 + 80 * r2.y * r2.y) * (0.5 + 0.5 * more.z), el = 0.12 + 0.95 * r.z * r.z;
    const float drag_ = chip ? 0.5 : 1.7, g = chip ? 60 : 36; float3 p = float3(float2(cos(a), sin(a)) * (0.8 + 4.5 * r.y) * KX, 0.2), v = float3(cos(a) * cos(el), sin(a) * cos(el), sin(el)) * sp; const float f = (1 - exp(-drag_ * t)) / drag_; float3 L = p + v * f - float3(0, 0, 0.5 * g * t * t), V = v * exp(-drag_ * t) - float3(0, 0, g * t); if (L.z < 0.06) { L.z = 0.06 + (0.06 - L.z) * 0.22; V.z = abs(V.z) * 0.25; if (L.z > 2.5) return o; }
    float3 P = at.xyz + az.xyz * lift(0) + ax.xyz * L.x + ay.xyz * L.y + az.xyz * L.z; V = ax.xyz * V.x + ay.xyz * V.y + az.xyz * V.z; const float3 e = P - eye.xyz; const float away = length(e), px = pixel_at(away), u = t / life_, own_ = 0.4 + 1.2 * hash(k * 1.9 + 0.3), wide = chip ? 0.055 : 0.026, w = clamp(wide * own_, px * 0.9, max(px * 1.0, px * pic.y * 0.004)); float3 d = V * (chip ? 1 / 45.0 : 1 / 30.0); const float dl = length(d); d *= clamp(dl, w * 2, px * pic.y * 0.07) / max(dl, 1e-3); const float3 across = unit(cross(d, e));
    P -= d * (1 - q.x); P += across * q.y * w * (0.25 + 0.75 * q.x); o.p = on_screen(P); o.u = q; o.w = away; o.c = fire(chip ? 0.95 - 0.85 * u : 1 - 0.7 * u) * (chip ? 1.8 : 2.6) * ss(1, 0.7, u) * min(1, wide * own_ / w + 0.15) * ss(3, 14, away) * (0.7 + 0.6 * hash(floor(eye.w * 30) + k)); return o;
}
float4 raw_spark(Spark i) { const float behind = length(far_at(i.p.xy)) * share(Z.Load(int3(i.p.xy, 0))); const float x = i.u.x * i.u.x * ss(1.0, 0.90, i.u.x), y = 1 - i.u.y * i.u.y; return float4(i.c * x * y * step(i.w - 0.3, behind), 0); }

/* ================================================================== what leaves for the scene: no value that is no number (rsx_skull.hlsl says why); by its bits, a compiler may take x != x for never */
float4 fit(float4 c) { const uint4 b = asuint(c) & 0x7FFFFFFFu; return clamp(float4(b.x < 0x7F800000u ? c.x : 0, b.y < 0x7F800000u ? c.y : 0, b.z < 0x7F800000u ? c.z : 0, b.w < 0x7F800000u ? c.w : 0), -30000, 30000); }
float2 fit(float2 z) { const uint2 b = asuint(z) & 0x7FFFFFFFu; return clamp(float2(b.x < 0x7F800000u ? z.x : 0, b.y < 0x7F800000u ? z.y : 0), -65000, 65000); }
float ps_keep(Flat a) : SV_Target { return Z.Load(int3(a.p.xy, 0)); }
float4 ps_fresh(Flat a) : SV_Target { const int i = (int)a.p.y; [branch] if (i > 0) return fit(raw_lift(i - 1)); return fit(raw_fresh()); }
Lay ps_ground(Flat a_) { Lay o = raw_ground(a_); o.c = fit(o.c); o.k = fit(o.k); return o; }
float4 ps_body(Body i) : SV_Target { return fit(raw_body(i)); }
Out ps_empty(Flat a) { Out o = raw_empty(a); o.c = fit(o.c); o.z = fit(o.z); return o; }
Out ps_dust(Flat a) { Out o = raw_dust(a); o.c = fit(o.c); o.z = fit(o.z); return o; }
float4 ps_soft(Flat a) : SV_Target { return fit(raw_soft(a)); }
float4 ps_over(Flat a) : SV_Target { return fit(raw_over(a)); }
float4 ps_spark(Spark i) : SV_Target { return fit(raw_spark(i)); }
/* For upscalers: where something is drawn that no motion is known of, 0..1. */
float4 ps_cover(Flat a) : SV_Target { return saturate(raw_over(a).a * 1.2); }
float4 ps_cover_body(Body i) : SV_Target { return i.p.z <= Z.Load(int3(i.p.xy, 0)) + 2e-6 ? max(0.9 * ss(1.6, 0.9, i.u.w), SUNK > 0 && SUNK < 1 ? 0.6 : 0) : 0; }
