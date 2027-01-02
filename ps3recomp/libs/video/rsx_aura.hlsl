// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The aura of a tournament's winner (rsx_aura_draw.h): a pale green rim on the car's true outline, light that pours onto the road, mist that crawls over the lower half of the body, smoke that streams back along his way, and in it
   heads with torn open mouths. All of it is worked out here, nothing is a picture. The car's outline comes from the scene's own depth, so that every car, mod and paint has its own. */
cbuffer S : register(b0) {
    float4 eye;       /* w: a clock, seconds */
    float4 r0, rx, ry;/* the far point behind pixel p of the scene, seen from the eye: r0 + rx * p.x + ry * p.y; 1 / (z * r0.w + rx.w) = the share of the far distance that depth z stands for */
    float4 pic, part; /* the scene: w h; z: so many of its pixels are one of the small picture; w: the number of the picture. part: of the small picture */
    float4 view;      /* the player's part of the scene: x0 y0 x1 y1 */
    float4 vp0, vp1, vp2, vp3;      /* world to clip, row vectors */
    float4 sun, sunc, up, dn;       /* dn.w: everything of it is nearer */
    float4 at, X, Y, Z, half_, mid, flow, disp, opt, reg, tile, lo, hi;      /* rsx_aura_params.h */
    float4 path[7];
    float4 gh[21];
};
Texture3D<float4> N : register(t0);      /* r billows, g cells, b fine and a broad waves (storm_noise) */
Texture2D<float> D0 : register(t1);      /* the title's depth */
Texture2D<float4> K : register(t2);      /* the small picture, or the atlas of the outlines */
Texture2D<float2> D : register(t3);      /* how far away what is behind the small picture's points is */
SamplerState wr : register(s0);
SamplerState cl : register(s1);
static const float3 DEEP = float3(0.022, 0.085, 0.048), MIDDLE = float3(0.115, 0.42, 0.245), LIGHT = float3(0.33, 0.85, 0.56), PALE = float3(0.56, 1.14, 0.83), LAMP = float3(0.50, 1.0, 0.70);
static const float TILE = 192, ATLAS = 768;
#define SEED X.w
#define AGE Y.w
#define THERE Z.w
#define ROAD half_.w
#define GONE mid.w
#define OWN opt.x
#define INSIDE opt.y
struct Flat { float4 p : SV_Position; };
struct Out { float4 c : SV_Target0; float2 z : SV_Target1; };
struct Lay { float4 c : SV_Target0; float4 k : SV_Target1; };
Flat vs(uint i : SV_VertexID) { Flat o; o.p = float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); return o; }
float ss(float a_, float b_, float x) { x = saturate((x - a_) / (b_ - a_)); return x * x * (3 - 2 * x); }
float share(float z) { return 1.0 / (z * r0.w + rx.w); }
float3 far_at(float2 p) { return r0.xyz + rx.xyz * p.x + ry.xyz * p.y; }
float hash(float n) { return frac(sin(n * 12.9898 + 4.1414) * 43758.5453); }
float3 unit(float3 v) { return v / max(length(v), 1e-6); }
float3 own(float3 v) { return float3(dot(v, X.xyz), dot(v, Y.xyz), dot(v, Z.xyz)); }
float3 abroad(float3 v) { return X.xyz * v.x + Y.xyz * v.y + Z.xyz * v.z; }
float4 on_screen(float3 p) { float4 o = p.x * vp0 + p.y * vp1 + p.z * vp2 + vp3; o.z = 0.5 * (o.z + o.w); return o; }
float4 fit(float4 c) { const uint4 b = asuint(c) & 0x7FFFFFFFu; return clamp(float4(b.x < 0x7F800000u ? c.x : 0, b.y < 0x7F800000u ? c.y : 0, b.z < 0x7F800000u ? c.z : 0, b.w < 0x7F800000u ? c.w : 0), 0, 8000); }
float2 fit(float2 z) { const uint2 b = asuint(z) & 0x7FFFFFFFu; return clamp(float2(b.x < 0x7F800000u ? z.x : 0, b.y < 0x7F800000u ? z.y : 0), -65000, 65000); }
static const float BAYER[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
float jitter(float2 p) { const int2 i = (int2)p & 3; return frac((BAYER[i.y * 4 + i.x] + 0.5) / 16 + pic.w * 0.618034); }
float2 clip_box(float3 e, float3 v, float3 a_, float3 b_) { const float3 b = float3(abs(v.x) < 1e-5 ? 1e-5 : v.x, abs(v.y) < 1e-5 ? 1e-5 : v.y, abs(v.z) < 1e-5 ? 1e-5 : v.z), p = (a_ - e) / b, q = (b_ - e) / b, m = min(p, q), M = max(p, q); return float2(max(m.x, max(m.y, m.z)), min(M.x, min(M.y, M.z))); }
/* a fold of silk: thin and bright where a slow noise crosses its middle */
float fold(float n, float thin) { return exp(-abs(n - 0.5) * thin); }
/* the driver's own view: a window in the middle, from the picture's top to his roof, in which nothing stands between him and the road */
float window(float2 p)
{
    if (OWN <= 0) return 1; const float2 u = (p - view.xy) / max(view.zw - view.xy, 1); const float2 r = float2((u.x - 0.5) / 0.235, (u.y - opt.w * 0.5) / (opt.w * 0.60));
    return lerp(0.10, 1, ss(0.72, 1.18, length(r))) * lerp(0.10, 1, ss(0.15, 0.32, abs(u.x - 0.5))) * (1 - INSIDE);
}

/* ================================================================== the car's own pixels, and how near one is to them */
float his(float3 l)      /* l: a point in the car's own measure */
{
    const float3 d = l - mid.xyz; const float2 side_ = half_.xy + 0.55; if (abs(d.x) > side_.x || abs(d.y) > side_.y) return 0;
    const float top = mid.z + half_.z + 0.5; return ss(ROAD + 0.12, ROAD + 0.42, l.z) * (1 - ss(top + 1.0, top + 3.5, l.z));
}
float3 seen_at(int2 q) { return own(eye.xyz + far_at(q + 0.5) * share(D0.Load(int3(q, 0))) - at.xyz); }
float his_at(float2 p)
{
    const int2 q = clamp((int2)p, (int2)view.xy, (int2)view.zw - 2); if (D0.Load(int3(q, 0)) > 0.99999) return 0; const float3 l = seen_at(q); const float m = his(l); if (m <= 0 || l.z > ROAD + 1.9) return m;
    /* low down, what lies flat is the road: no table knows to the inch how high each car stands, and roads are not level */
    const float3 n = unit(cross(seen_at(q + int2(1, 0)) - l, seen_at(q + int2(0, 1)) - l)); return m * (1 - ss(0.80, 0.93, abs(n.z)) * ss(ROAD + 1.9, ROAD + 1.3, l.z));
}
float4 raw_mask(Flat i)
{
    const float2 t = (i.p.xy - tile.xy) / TILE, s = reg.zw / TILE * 0.25, p = reg.xy + t * reg.zw;
    return float4((his_at(p + s * float2(-1, -1)) + his_at(p + s * float2(1, -1)) + his_at(p + s * float2(-1, 1)) + his_at(p + s * float2(1, 1))) * 0.25, 0, 0, 1);
}
/* r: smeared over about .3 ft, g: over about 1.7 ft */
float4 smear(float2 p, float2 along, float foot, bool first)
{
    const float n = clamp(0.30 * foot, 1.1, 9), w = clamp(1.75 * foot, 3, 42); float2 s = 0, W = 0; const float2 a = tile.xy + 0.5, b = tile.xy + TILE - 0.5;
    [loop] for (int i = -12; i <= 12; i++) {
        const float u = i / 12.0 * 2.5, g = exp(-0.5 * u * u); const float2 e0 = p + along * u * n, e1 = p + along * u * w; const float k0 = all(e0 >= a && e0 <= b) ? 1 : 0, k1 = all(e1 >= a && e1 <= b) ? 1 : 0;
        s.x += g * k0 * K.SampleLevel(cl, clamp(e0, a, b) / ATLAS, 0).r; const float4 c = K.SampleLevel(cl, clamp(e1, a, b) / ATLAS, 0); s.y += g * k1 * (first ? c.r : c.g); W += g; }
    return float4(s / W, 0, 1);
}
float4 ps_mask(Flat i) : SV_Target { return fit(raw_mask(i)); }
float4 ps_smear_x(Flat i) : SV_Target { return fit(smear(i.p.xy, float2(1, 0), tile.z, true)); }
float4 ps_smear_y(Flat i) : SV_Target { return fit(smear(i.p.xy, float2(0, 1), tile.w, false)); }
float2 round_him(float2 p) { const float2 t = (p - reg.xy) / reg.zw; const float2 e = min(t, 1 - t); const float k = ss(0, 0.05, min(e.x, e.y)); return k * K.SampleLevel(cl, (tile.xy + clamp(t, 0.5 / TILE, 1 - 0.5 / TILE) * TILE) / ATLAS, 0).rg; }

/* ================================================================== rim, glow, mist on the body, light on the road. The scene is multiplied by k and c is added */
Lay raw_body(Flat i)
{
    Lay o; o.c = 0; o.k = 1; const float2 p = i.p.xy; const float z = D0.Load(int3((int2)p, 0)); const bool sky = z > 0.99999; const float3 f = far_at(p), d = unit(f); const float away = sky ? 1e5 : length(f) * share(z);
    const float3 C = at.xyz + abroad(mid.xyz), e = C - eye.xyz; const float he = length(e), t = eye.w; const float3 P = eye.xyz + d * away, l = own(P - at.xyz); const float mine = sky ? 0 : his_at(p);
    /* the same place on a sheet that stands through his middle and faces the eye: what moves round him lies on it */
    const float3 q = own(eye.xyz + d * (he / max(dot(d, e / max(he, 1e-3)), 0.2)) - at.xyz); const float go = 2.2 + 0.16 * min(flow.w, 110); const float3 back = float3(0, go * t, -1.9 * t) + SEED * 37;
    const float4 n0 = N.SampleLevel(wr, (q + back) * float3(0.022, 0.014, 0.026), 0); const float4 n1 = N.SampleLevel(wr, (q + back * 1.35) * float3(0.036, 0.018, 0.042) + (n0.xyz - 0.5) * 0.30, 0);
    const float licks = fold(n1.r, 6) * 0.80 + fold(n1.a, 6) * 0.35; const float2 px = reg.zw / TILE;      /* pixels of the scene for a point of the tile */
    const float2 pull = float2(0, 1) * (0.5 + 1.9 * n0.r) * tile.w * px.y;                                /* the wide glow rises and licks upward */
    const float2 near_ = round_him(p), wide = round_him(p + pull); const float before = ss(-half_.y - 3.5, -half_.y * 0.55, away - he);      /* what stands before him is not lit by what is round him */
    const float out_ = (1 - mine) * before, rim = saturate(near_.r * 2); const float top = ss(ROAD, mid.z + half_.z, q.z);
    float3 add = PALE * (pow(rim, 2.4) * 0.92 * (0.30 + 1.2 * n0.r)) * out_;
    /* the wind of his way draws the glow out behind him */
    const float4 c0 = on_screen(C), c1 = on_screen(C + Y.xyz * 2); const float2 fw = (c1.xy / max(c1.w, 1) - c0.xy / max(c0.w, 1)) * float2(0.25, -0.25) * (view.zw - view.xy); float trail = 0; const float far2 = 0.35 + 0.65 * ss(4, 50, flow.w);
    [unroll] for (int k = 1; k <= 5; k++) { const float2 s = p + fw * (k * 1.5 * far2 * (0.75 + 0.6 * n1.b)) + pull * (0.45 * k * (0.3 + n0.a)); const float2 r_ = round_him(s); trail += (r_.g * 0.6 + r_.r * 0.4) * (1 - k * 0.17); }
    add += lerp(LIGHT, PALE, 0.45 * licks) * out_ * (pow(saturate(wide.g * 1.15), 1.6) * (0.35 + 0.85 * licks) + trail * trail * 0.115 * (0.10 + 1.15 * licks * licks)) * lerp(0.62, 1.0, top);
    o.k.rgb *= 1 - float3(0.72, 0.30, 0.46) * saturate(dot(add, float3(0.25, 0.5, 0.25)) * 1.5) * THERE;      /* what lies behind the glow gives way to it, or the glow would take its colour: over red earth it would be yellow */
    /* on the car itself: its edge from within, and curls of mist over the lower half */
    if (mine > 0) {
        const float edge = saturate((1 - near_.r) * 2); add += PALE * mine * (0.40 * pow(edge, 3) + 0.05 * edge);
        const float h = saturate((l.z - ROAD) / max(mid.z + half_.z - ROAD, 1)); const float3 m = l + float3(0, (1.6 + 0.05 * min(flow.w, 110)) * t, -0.7 * t) + SEED * 19; const float4 a = N.SampleLevel(wr, m * float3(0.024, 0.015, 0.028), 0), b = N.SampleLevel(wr, m * float3(0.050, 0.030, 0.056) + (a.xyz - 0.5) * 0.34, 0);
        const float curl = (fold(b.r, 9) + 0.7 * fold(b.a, 8) * a.r) * ss(0.72, 0.10, h) + 0.25 * ss(0.30, 0.0, h); o.k.rgb = 1 - 0.15 * mine * saturate(curl) * THERE; add += lerp(MIDDLE, LIGHT, saturate(curl)) * curl * lerp(0.30, 0.15, OWN) * mine;
    }
    /* light that pours out under him and lies on the road */
    if (!sky && mine < 1) {
        const float2 b = max(abs(l.xy - mid.xy) - half_.xy * float2(0.96, 0.97), 0); const float dd = length(b) * flow.y, h = l.z - ROAD;
        const float4 v = N.SampleLevel(wr, float3(P.xy * 0.026 - unit(float3(P.xy - C.xy, 0.01)).xy * t * 0.04, t * 0.03 + SEED), 0), w = N.SampleLevel(wr, float3(P.xy * 0.050 + (v.xy - 0.5) * 0.30, t * 0.04), 0);
        float s = (1.00 * exp(-dd * dd * 0.20) + 0.42 * exp(-dd * 0.34)) * exp(-max(h, 0) * 0.30) * ss(-13, -1.0, h) * (1 - ss(11, 15, dd)); s *= 0.50 + 0.80 * v.r + 0.32 * fold(w.r, 6) * ss(8, 1, dd);
        const float under = 1 - ss(0, 0.9, dd); o.k.rgb *= lerp(1, float3(0.48, 1.55, 1.05) + LAMP * s * 0.5, saturate(s * 1.25) * (1 - mine) * THERE); add += (MIDDLE * 0.42 * s + LIGHT * 0.42 * s * s + PALE * 0.10 * s * s * s * under) * (1 - mine) * lerp(1, 0.55, saturate(h / 3));
    }
    const float show = lerp(1, 0.35, INSIDE); o.c.rgb = add * disp.rgb * THERE * show; return o;
}

/* ================================================================== the small picture: smoke and heads. c: covering times colour, covering; z: how far away what is behind is */
Out raw_empty(Flat a) { Out o; o.c = 0; const float2 p = a.p.xy * pic.z; o.z = length(far_at(p)) * share(D0.Load(int3(min(p, pic.xy - 1), 0))); return o; }
float behind_at(float2 p) { const int2 q = (int2)min(p, pic.xy - 1); return length(far_at(p)) * share(D0.Load(int3(q, 0))); }
/* the nearest place of the way he has come. x: how far from it, as a share of the tube's width; y: 0 at him .. 1 at its end; S: so many feet to the side, up, and along the way: a measure that bends with the way, in which the folds lie */
float2 tube(float3 P, out float3 S)
{
    float2 o = float2(9, 1); S = 0; float run = 0;
    [loop] for (int i = 0; i < 6; i++) {
        const float3 a = path[i].xyz, b = path[i + 1].xyz - a, c = P - a; const float l = length(b), u = saturate(dot(c, b) / max(l * l, 1e-3)); const float3 e = c - b * u; const float r = length(e * float3(1, 1, 0.82)) / max(lerp(path[i].w, path[i + 1].w, u), 0.3);
        if (r < o.x) { o = float2(r, (i + u) / 6); S = float3((e.x * b.y - e.y * b.x) / max(length(b.xy), 0.05), e.z, run + l * u); } run += l; }
    return o;
}
Out raw_smoke(Flat i)
{
    Out o; const float2 p = i.p.xy * pic.z; const float3 f = far_at(p), d = unit(f); const float end = behind_at(p); o.c = 0; o.z = end; if (lo.w <= 0) return o;
    /* where the ray goes through the smoke at all: balls round the points of the way, each so large that they close the tube; what misses them all is done */
    float2 s = float2(1e9, -1e9); [unroll] for (int b_ = 0; b_ < 7; b_++) { const float3 e = eye.xyz - path[b_].xyz; const float b = dot(e, d), R = 1.25 * path[b_].w, c_ = dot(e, e) - R * R - hi.w * hi.w, h = b * b - c_; if (h > 0) { const float r = sqrt(h); s = float2(min(s.x, -b - r), max(s.y, r - b)); } }
    s.x = max(s.x, 1.5); s.y = min(s.y, end); if (s.y <= s.x) return o;
    const int n = (int)clamp((s.y - s.x) * 0.75, 5, opt.z); const float ds = (s.y - s.x) / n; float T = 1; float3 c = 0; const float t = eye.w, j = jitter(i.p.xy);
    [loop] for (int k = 0; k < n; k++) {
        const float x = s.x + (k + j) * ds; const float3 P = eye.xyz + d * x; float3 S_; const float2 q = tube(P, S_); if (q.x > 1.35) continue;
        /* flow.x: so many feet of smoke have been laid, without whole turns of 256: the folds stay where they were left */
        const float3 m = float3(S_.x + SEED * 53, S_.y - 1.5 * t, S_.z - flow.x) / 256; const float4 a = N.SampleLevel(wr, m * float3(5, 5, 2), 0), b = N.SampleLevel(wr, m * float3(9, 9, 4) + (a.xyz - 0.5) * 0.36, 0), w = N.SampleLevel(wr, m * float3(19, 19, 8) + (b.xyz - 0.5) * 0.28, 0);
        const float silk = fold(b.r, 8) * 0.85 + fold(w.r, 7) * 0.40, body = ss(1.15, 0.25, q.x + (a.a - 0.5) * 0.9 + (b.a - 0.5) * 0.9); float den = body * (0.05 + 1.55 * silk * silk * silk) * ss(0, 0.05, q.y) * pow(saturate(1 - q.y), 0.6); if (den <= 0.002) continue;
        den *= 0.46 * ss(3, OWN > 0 ? 26 : 13, x) * saturate((end - x) / 1.2); const float a_ = 1 - exp(-den * ds), hot = exp(-q.y * 5.5); c += T * a_ * (lerp(MIDDLE * 0.38, LIGHT * 1.15, ss(0.15, 1.05, silk)) * (0.72 + 1.0 * hot) + PALE * 0.35 * hot * silk); T *= 1 - a_; if (T < 0.02) break; }
    const float k_ = THERE * window(p) * lo.w * lerp(1, 0.40, OWN); o.c = float4(c * disp.rgb, 1 - T) * k_; return o;
}

/* ---- a screaming head: its distance; x right, y up, z to where it looks; the head about 2 high (tools/aura/ghost_ref.py) ---- */
float ell(float3 p, float3 r) { const float3 a = p / r, b = a / r; const float k0 = length(a), k1 = length(b) + 1e-6; return k0 * (k0 - 1) / k1; }
float smin(float a, float b, float k) { const float h = max(k - abs(a - b), 0) / k; return min(a, b) - h * h * k * 0.25; }
float smax(float a, float b, float k) { return -smin(-a, -b, k); }
float whole(float3 p, float o)
{
    const float X_ = abs(p.x); float d = ell(p - float3(0, 0.44, -0.08), float3(0.60, 0.62, 0.70)); d = smin(d, ell(p - float3(0, -0.52 - 0.34 * o, 0.12), float3(0.40 - 0.03 * o, 0.58 + 0.34 * o, 0.42)), 0.36);
    d = smin(d, ell(float3(X_ - 0.40, p.y - 0.10 * X_ + 0.10, p.z - 0.40), float3(0.15, 0.10, 0.16)), 0.24); d = smin(d, ell(float3(X_ - 0.28, p.y + 0.18 * (X_ - 0.25) - 0.36, p.z - 0.48), float3(0.30, 0.07, 0.15)), 0.20);
    return smin(d, ell(p - float3(0, 0.08, 0.60), float3(0.05, 0.26, 0.12)), 0.12);
}
float head(float3 p, float o)
{
    const float X_ = abs(p.x); float d = whole(p, o); d = smax(d, -ell(float3(X_ - 0.265, p.y + 0.28 * (X_ - 0.25) - 0.09, p.z - 0.70), float3(0.225, 0.240, 0.56)), 0.045);
    d = smax(d, -ell(p - float3(0, -0.70 - 0.30 * o, 0.60), float3(0.20 + 0.06 * o, 0.14 + 0.44 * o, 0.66)), 0.06); return smax(d, -ell(float3(X_ - 0.50, p.y + 0.52, p.z - 0.34), float3(0.16, 0.34, 0.24)), 0.14);
}
struct Ghost { float4 p : SV_Position; nointerpolation uint i : TEXCOORD0; };
void frame_of(uint i, out float3 x, out float3 y, out float3 z) { z = unit(gh[i * 3 + 1].xyz); x = unit(cross(z, abs(z.z) > 0.97 ? float3(0, 1, 0) : float3(0, 0, 1))); y = cross(x, z); }
Ghost vs_ghost(uint v : SV_VertexID, uint i : SV_InstanceID)
{
    Ghost o; o.i = i; float3 x, y, z; frame_of(i, x, y, z); const float R = gh[i * 3].w; float2 a = 9, b = -9; bool back = false;
    [unroll] for (int k = 0; k < 8; k++) { const float3 c = float3(k & 1 ? 1.25 : -1.25, k & 2 ? 1.25 : -2.9, k & 4 ? 1.1 : -4.4) * R; const float4 h = on_screen(gh[i * 3].xyz + x * c.x + y * c.y + z * c.z); if (h.w < 0.7) back = true; const float2 n = h.xy / max(h.w, 0.7); a = min(a, n); b = max(b, n); }
    const float2 q = float2(v == 0 || v == 1 || v == 4 ? 0 : 1, v == 0 || v == 2 || v == 3 ? 0 : 1); o.p = float4(lerp(clamp(a, -1.01, 1.01), clamp(b, -1.01, 1.01), q), 0, back || gh[i * 3 + 2].x <= 0 ? 0 : 1); if (back || gh[i * 3 + 2].x <= 0) o.p = float4(2, 2, 2, 1); return o;
}
Out raw_ghost(Ghost i)
{
    Out o; const float2 p = i.p.xy * pic.z; const float end = behind_at(p); o.c = 0; o.z = end; float3 x, y, z; frame_of(i.i, x, y, z); const float4 A = gh[i.i * 3], B = gh[i.i * 3 + 1], G = gh[i.i * 3 + 2]; const float R = A.w, op = B.w, t = eye.w + G.z * 40;
    const float3 dw = unit(far_at(p)), e_ = (eye.xyz - A.xyz) / R, e = float3(dot(e_, x), dot(e_, y), dot(e_, z)), d = float3(dot(dw, x), dot(dw, y), dot(dw, z)); const float stop = end / R;
    /* the head */
    float a = 0, at_ = 1e5; float3 c = 0; const float fray = saturate((G.y - 1.9) / 0.7); float2 s = clip_box(e, d, float3(-0.95, -1.95, -0.95), float3(0.95, 1.2, 0.98)); s.x = max(s.x, 0.02);
    if (s.y > s.x) {
        float u = s.x; bool hit = false; float3 q = e + d * u; const float w0 = N.SampleLevel(wr, (e + d * (s.x + s.y) * 0.5) * 0.30 + float3(G.z * 7, -t * 0.10, 0), 0).r - 0.5;
        [loop] for (int k = 0; k < 20; k++) { q = e + d * u; const float g = head(q, op) + 0.16 * w0 * saturate(0.5 - q.y) + fray * 0.05; if (g < 0.012) { hit = true; break; } u += max(g * 0.85, 0.012); if (u > s.y) break; }
        if (hit) {
            const float2 h = float2(1, -1) * 0.022; const float3 n = unit(h.xyy * head(q + h.xyy, op) + h.yyx * head(q + h.yyx, op) + h.yxy * head(q + h.yxy, op) + h.xxx * head(q + h.xxx, op)); const float nv = saturate(-dot(n, d)), hole = ss(0.01, 0.15, -whole(q, op)), deep = saturate(0.35 + head(q + n * 0.2, op) * 3.4);
            const float skyward = saturate((n.x * x.z + n.y * y.z + n.z * z.z) * 0.8 + 0.2); const float lit = saturate(0.10 + 0.55 * skyward + 0.55 * nv) * deep * deep, rim = pow(1 - nv, 3), v = saturate(lit * 1.02 + rim * 0.45);
            c = lerp(lerp(DEEP, MIDDLE, saturate(v * 2.5)), lerp(LIGHT, PALE, saturate(v * 2 - 1)), ss(0.25, 0.75, v)); c *= (1 - 0.97 * hole) * lerp(0.42, 1.55, v * v);
            const float m = N.SampleLevel(wr, q * float3(0.30, 0.22, 0.30) + float3(G.z * 9, t * 0.07, 0), 0).r, m2 = N.SampleLevel(wr, q * 0.75 + float3(0, t * 0.13, G.z * 5), 0).r;
            a = saturate(0.52 + 0.45 * v + 0.60 * hole) * ss(-1.75 - 0.35 * op, -0.95 - 0.30 * op, q.y + 0.9 * (m - 0.5)) * lerp(1, ss(0.25, 0.75, m2 * 0.6 + m * 0.4 + 0.5 - fray * 0.9), ss(0, 0.15, fray)); at_ = u; }
    }
    /* what streams away behind and below it */
    float2 r = clip_box(e, d, float3(-1.2, -2.8, -4.3), float3(1.2, 1.15, 0.7)); r.x = max(r.x, 0.05); r.y = min(min(r.y, stop), at_); float T = 1; float3 tc = 0;
    if (r.y > r.x) { const float ds = (r.y - r.x) / 9, j = jitter(i.p.xy + 2); [loop] for (int k = 0; k < 9; k++) { const float3 q = e + d * (r.x + (k + j) * ds); const float u = -q.z * 0.8 - q.y * 0.45, w = 0.58 * exp(-max(u - 0.2, 0) * 0.40), sx = 0.22 * sin(u * 2.1 - t * 2.2) * saturate(u * 0.5);
            const float2 k2 = float2(q.x - sx, (q.y * 0.8 - q.z * 0.3 + 0.25) * 0.8); const float g = length(k2) - w; if (g > 0.55) continue; const float4 m = N.SampleLevel(wr, q * float3(0.20, 0.20, 0.13) + float3(G.z * 3, 0, t * 0.16), 0), m3 = N.SampleLevel(wr, q * float3(0.5, 0.5, 0.28) + (m.xyz - 0.5) * 0.5 + float3(0, 0, t * 0.30), 0);
            const float silk = fold(m3.r, 8), den = ss(0.12, -0.35, g + (m.r - 0.5) * 1.0) * ss(4.2, 0.5, u) * ss(0.30, -0.45, q.z + 0.30 * max(q.y, -0.6)) * (0.25 + 1.3 * silk) * 1.25, a_ = 1 - exp(-den * ds); tc += T * a_ * lerp(MIDDLE * 0.55, LIGHT * 1.1, saturate(silk * 1.1)); T *= 1 - a_; } }
    a *= saturate((stop - at_) * R / 0.8); c = tc + T * min(c, 0.97) * a;      /* never brighter than white: the title's lens would throw a green patch across the picture */ a = 1 - T * (1 - a); const float k_ = G.x * THERE * window(p) * lerp(1, 0.72, OWN); o.c = float4(c * disp.rgb, a) * k_; return o;
}
float4 raw_soft(Flat a)
{
    const int2 p = (int2)a.p.xy; const float end = min(D.Load(int3(p, 0)).x, dn.w); float4 s = 0; float W = 0;
    [unroll] for (int y = -2; y <= 2; y++) [unroll] for (int x = -2; x <= 2; x++) { const int2 q = clamp(p + int2(x, y), (int2)part.xy, (int2)part.zw - 1); const float w = (abs(x) == 2 ? 1 : 2) * (abs(y) == 2 ? 1 : 2) / (0.03 * end + 1e-3 + abs(min(D.Load(int3(q, 0)).x, dn.w) - end)); s += K.Load(int3(q, 0)) * w; W += w; } return s / max(W, 1e-6);
}
float4 raw_over(Flat a)
{
    const float2 p = a.p.xy, q = p / pic.z, c = floor(q), f = q - c - 0.5; const float2 h[3] = { 0.5 * (0.5 - f) * (0.5 - f), 0.75 - f * f, 0.5 * (0.5 + f) * (0.5 + f) }; float4 s = 0; float W = 0; const float end = min(length(far_at(p)) * share(D0.Load(int3(p, 0))), dn.w);
    [unroll] for (int y = 0; y < 3; y++) [unroll] for (int x = 0; x < 3; x++) { const int2 g = clamp((int2)c + int2(x - 1, y - 1), (int2)part.xy, (int2)part.zw - 1); const float w = h[x].x * h[y].y / (0.02 * end + 1e-3 + abs(min(D.Load(int3(g, 0)).x, dn.w) - end)); s += K.Load(int3(g, 0)) * w; W += w; } return s / max(W, 1e-6);
}
/* ================================================================== bright threads that the wind tears off him */
struct Wisp { float4 p : SV_Position; float2 u : TEXCOORD0; nointerpolation float a : TEXCOORD1; float w : TEXCOORD2; };
Wisp vs_wisp(uint v : SV_VertexID, uint i : SV_InstanceID)
{
    Wisp o; const float life = 1.1 + 0.7 * hash(i * 3.7 + SEED * 91), T = eye.w / life + hash(i * 1.3 + SEED), turn = floor(T), a = T - turn, s = i * 7.1 + turn * 3.3 + SEED * 50; const float h1 = hash(s), h2 = hash(s + 1.7), h3 = hash(s + 2.9);
    const float w = min(flow.w, 90); const float3 b = float3((h1 * 2 - 1) * half_.x * 1.05, (h2 * 2 - 1.1) * half_.y, lerp(ROAD + 1, mid.z + half_.z, h3)) + mid.xyz * float3(1, 1, 0), g = float3((h1 - 0.5) * 3, -(0.20 * w + 2.5), 3.2 + 2 * h2);
#define AT_(u) (at.xyz + abroad(b + g * (u) * life + float3(0.5 * sin((u) * 9 + h3 * 6), 0, 0.35 * cos((u) * 8 + h2 * 6))))
    const float3 A = AT_(a), B = AT_(a + 0.10); const float4 p = on_screen(A), q = on_screen(B); const float2 m = (view.zw - view.xy) * 0.5, n0 = q.xy / max(q.w, 0.3) * m - p.xy / max(p.w, 0.3) * m, d = length(n0) > 1e-3 ? n0 / length(n0) : float2(1, 0);
    const float2 c = float2(v == 0 || v == 1 || v == 4 ? 0 : 1, v == 0 || v == 2 || v == 3 ? -1 : 1); float4 k = c.x > 0 ? q : p; const float wide = max(0.05 * length(vp0.xyz) / max(k.w, 0.3) * m.y, 0.9) * 2.0; k.xy += float2(-d.y, d.x) * c.y * wide / m * k.w; if (p.w < 1 || q.w < 1) k = float4(2, 2, 2, 1);
    o.p = k; o.u = c; o.a = ss(0, 0.2, a) * ss(1, 0.45, a) * THERE * lerp(1, 0.4, OWN) * (1 - INSIDE); o.w = k.w; return o;
}
float4 raw_wisp(Wisp i) { const float z = D0.Load(int3((int2)i.p.xy, 0)); if (i.p.z > z + 2e-6) return 0; const float x = i.u.x * 2 - 1; return float4((PALE * 0.9 + LIGHT * 0.3) * exp(-i.u.y * i.u.y * 5) * (1 - x * x) * i.a * 0.85 * disp.rgb, 0); }
Lay ps_body(Flat i) { Lay o = raw_body(i); o.c = fit(o.c); o.k = min(fit(o.k), 100); return o; }
Out safe(Out o) { o.c = fit(o.c); o.c.a = saturate(o.c.a); o.z = fit(o.z); return o; }
Out ps_empty(Flat i) { return safe(raw_empty(i)); }
Out ps_smoke(Flat i) { return safe(raw_smoke(i)); }
Out ps_ghost(Ghost i) { return safe(raw_ghost(i)); }
float4 ps_soft(Flat i) : SV_Target { return fit(raw_soft(i)); }
float4 ps_over(Flat i) : SV_Target { return fit(raw_over(i)); }
float4 ps_wisp(Wisp i) : SV_Target { return fit(raw_wisp(i)); }
float4 ps_cover(Flat i) : SV_Target { return saturate(raw_over(i).a * 1.2); }
