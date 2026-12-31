// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Pizza Boy's two specials (rsx_pizza_draw.h): his saws, big and white-hot at the rim, their sparks, the cuts they leave in a car; the pizza from the dough to the last slice, its fire, its cheese, what bursts out of it; their light. World in feet, z up; light as the scene of the title has it, before exposure and tone curve. rsx_pizza_hlsl.h is made from this file by tools/hlsl_text.py. */
cbuffer S : register(b0) {
    float4 eye;       /* w: a clock, seconds */
    float4 r0, rx, ry;/* the far point behind pixel p of the scene, seen from the eye: r0 + rx * p.x + ry * p.y; 1 / (z * r0.w + rx.w) = the share of the far distance that depth z stands for */
    float4 pic, part; /* the scene: w h; w: the number of the picture */
    float4 view;      /* the player's part of the scene: x0 y0 x1 y1 */
    float4 vp0, vp1, vp2, vp3;      /* world to clip, row vectors */
    float4 sun;       /* towards it; w: its share of the light on level ground */
    float4 sunc, up, dn;            /* sunlight, light from above, from below */
    float4 at, X, Y, Z, more, vel, disp, swell0, swell1;      /* rsx_pizza_params.h */
    float4 G[44];     /* RSX_PIE_GRID squared, or the way of a saw */
};
cbuffer All : register(b1) { float4 count; float4 light[64]; float4 slash[112];      /* PZ_LIGHTS * 2, RSX_SLASHES * 7 */ };
Texture3D<float4> N : register(t0);      /* r billows, g cells, b fine and a broad waves (storm_noise) */
Texture2D<float> D0 : register(t1);      /* the title's depth */
SamplerState wr : register(s0);
static const float TAU = 6.2831853;
static const float3 LUM = float3(0.3, 0.6, 0.1);
#define R at.w
#define TURN X.w
#define HEAT Y.w
#define AGE Z.w
#define KIND more.x
#define SEED more.y
float ss(float a, float b, float x) { x = saturate((x - a) / (b - a)); return x * x * (3 - 2 * x); }
float share(float z) { return 1.0 / (z * r0.w + rx.w); }
float3 far_at(float2 p) { return r0.xyz + rx.xyz * p.x + ry.xyz * p.y; }
float hash(float n) { return frac(sin(n * 12.9898 + 4.1414) * 43758.5453); }
float3 hash3(float n) { return float3(hash(n), hash(n + 57.31), hash(n + 113.7)); }
float3 unit(float3 v) { return v / max(length(v), 1e-6); }
float4 on_screen(float3 p) { float4 c = p.x * vp0 + p.y * vp1 + p.z * vp2 + vp3; c.z = 0.5 * (c.z + c.w); return c; }
/* A pizza on a car lies on his hard shape, and what one sees of him stands out of that: rails, a coffin on the roof, doors that bulge. So all of it (the dough, its fire, its bursts) counts as lying so many feet nearer to the eye than it does: it covers them, as dough would. */
float nearer() { return KIND > 0.5 && KIND < 1.5 ? 2.4 * more.w : (KIND > 1.5 && KIND < 2.5) || (KIND > 3.5 && KIND < 4.5) ? 2.4 : 0; }
float4 over_him(float3 p) { float4 c = on_screen(p); const float3 e = p - eye.xyz; const float away = length(e), by = min(nearer(), 0.25 * away); if (by > 0) { const float4 n = on_screen(p - e / max(away, 1e-3) * by); if (n.w > 0.05) c.z = n.z / n.w * c.w; } return c; }
float pixel_at(float away) { return away * length(ry.xyz) / max(length(r0.xyz + rx.xyz * pic.x * 0.5 + ry.xyz * pic.y * 0.5), 1e-3); }      /* feet a pixel is wide so far away */
float far_big() { return 1 + 0.6 * ss(50, 150, length(at.xyz - eye.xyz)); }      /* who fired sees it from 60 to 130 ft away, its victim from 25: the same burst is made larger for the first */
float3 abroad(float3 v) { return X.xyz * v.x + Y.xyz * v.y + Z.xyz * v.z; }
float3 own(float3 v) { return float3(dot(v, X.xyz), dot(v, Y.xyz), dot(v, Z.xyz)); }
/* what glows, from dark red (0) to white (1) */
float3 ramp(float h) { const float3 a = float3(0.30, 0.014, 0.002), b = float3(1.55, 0.200, 0.014), c = float3(3.30, 1.050, 0.110), d = float3(5.60, 3.900, 1.650); h = saturate(h); return (h < 0.35 ? lerp(a * 0.2, a, h / 0.35) * saturate(h * 8) : h < 0.6 ? lerp(a, b, (h - 0.35) / 0.25) : h < 0.82 ? lerp(b, c, (h - 0.6) / 0.22) : lerp(c, d, (h - 0.82) / 0.18)) * disp.rgb; }
static const float2 QUAD[6] = { float2(0, -1), float2(0, 1), float2(1, -1), float2(1, -1), float2(0, 1), float2(1, 1) };
struct Flat { float4 p : SV_Position; };
Flat vs(uint i : SV_VertexID) { Flat o; o.p = float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); return o; }

/* ================================================================== light on what is round them, and the cuts in a car */
struct Lay { float4 c : SV_Target0; float4 k : SV_Target1; };
bool surface(float2 p, out float3 P, out float3 n, out float3 v)
{
    P = n = v = 0; const int2 q = (int2)p; const float z = D0.Load(int3(q, 0)); if (z > 0.99999) return false; const float3 f = far_at(p), c = f * share(z), l = far_at(p - float2(1, 0)) * share(D0.Load(int3(q - int2(1, 0), 0))), r = far_at(p + float2(1, 0)) * share(D0.Load(int3(q + int2(1, 0), 0))), u = far_at(p - float2(0, 1)) * share(D0.Load(int3(q - int2(0, 1), 0))), w = far_at(p + float2(0, 1)) * share(D0.Load(int3(q + int2(0, 1), 0)));
    const float3 dx = dot(l - c, l - c) < dot(r - c, r - c) ? c - l : r - c, dy = dot(u - c, u - c) < dot(w - c, w - c) ? c - u : w - c; n = unit(cross(dy, dx)); v = unit(f); if (dot(n, v) > 0) n = -n; P = eye.xyz + c; return true;
}
Lay raw_light(Flat a)
{
    Lay o; o.c = 0; o.k = 1; float3 P, n, v; if (!surface(a.p.xy, P, n, v)) return o; const float E = max(dot(up.rgb * 0.8 + sunc.rgb * sun.z * 0.35, LUM), 0.10 * disp.w); float3 l = 0; const int m = (int)count.x, cuts = (int)count.y;
    [loop] for (int i = 0; i < m; i++) { const float3 d = light[i * 2].xyz - P; const float dd = dot(d, d), w = saturate(1 - dd / (light[i * 2].w * light[i * 2].w)); if (w <= 0) continue; l += light[i * 2 + 1].rgb * disp.rgb * saturate(dot(n, d) * rsqrt(max(dd, 0.05)) * 0.8 + 0.2) * w * w / (dd + 9 + light[i * 2 + 1].w * light[i * 2 + 1].w * 1.4); }
    o.k = float4(1 + l * 0.42 / E, 1); o.c.rgb = l * 0.018;
    [loop] for (int j = 0; j < cuts; j++) {      /* only the skin of that car: what lies in his box and above the road */
        const float4 s0 = slash[j * 7], s1 = slash[j * 7 + 1], s2 = slash[j * 7 + 2], s3 = slash[j * 7 + 3], p0 = slash[j * 7 + 4]; const float3 nn = slash[j * 7 + 5].xyz, ww = slash[j * 7 + 6].xyz, e = P - s0.xyz, q = float3(dot(e, s1.xyz), dot(e, s2.xyz), dot(e, s3.xyz)), h = float3(s0.w, s1.w, s2.w); const float t = s3.w; if (any(abs(q) > h + float3(0.45, 0.6, 0.35)) || q.z < 0.32 - h.z) continue;
        const float3 u = q * 0.55 + p0.w * 7; const float4 n0 = N.SampleLevel(wr, u, 0), n1 = N.SampleLevel(wr, u * 3.7, 0); const float along = dot(q - p0.xyz, ww), open_ = saturate(t * 14 - along * 0.10 + 0.6), lies = length(cross(float3(dot(n, s1.xyz), dot(n, s2.xyz), dot(n, s3.xyz)), nn)), off = abs(dot(q - p0.xyz, nn) + (n0.r - 0.5) * 0.035 + (n1.r - 0.5) * 0.020) / max(lies, 0.10), cool = saturate(t / 2.6), wide = (0.045 + 0.075 * n1.g) * (1 - 0.55 * cool) + 1.5 * pixel_at(length(P - eye.xyz)), burnt = ss(0.55, 0.08, off + 0.25 * (n1.r - 0.5)) * open_ * ss(1, 0.75, cool), hot = ss(wide, wide * 0.35, off) * open_;
        const float run = ss(0.22, 0.0, abs(frac(dot(q, float3(0.9, 0.9, 0)) + p0.w) - 0.5) - 0.02) * ss(0.55, 0.2, off) * ss(0, 0.5, t);      /* drops that run down from it */
        o.k.rgb *= 1 - 0.82 * burnt; o.c.rgb += (ramp(1.05 - 0.75 * pow(cool, 0.6)) * (hot * 1.5 + 0.20 * run * (1 - cool)) + ramp(0.66) * 0.45 * ss(0.85, 0.05, off) * exp(-t * 2.2)) * open_ * ss(1, 0.80, cool);
    }
    return o;
}

/* ================================================================== solid bodies: the saw, the pizza, its pepperoni, the cheese that hangs from it */
struct Solid { float4 p : SV_Position; float3 w : W; float3 q : Q; nointerpolation float4 k : K; float3 n : N; };      /* q: the place on it; k: which part, a number; n: its normal where the shape is round (0: take the triangle's) */
Solid none() { Solid o; o.p = float4(0, 0, -2, 1); o.w = o.q = o.n = 0; o.k = 0; return o; }
static const float2 SAW[6] = { float2(0.001, 0.105), float2(0.115, 0.105), float2(0.150, 0.075), float2(0.165, 0.026), float2(0.50, 0.021), float2(0.840, 0.019) };      /* from its middle outwards: half its thickness, in halves of its width */
static const float2 TOOTH[6] = { float2(0, 0.835), float2(0.34, 0.905), float2(1.02, 1.0), float2(0.80, 0.915), float2(0.72, 0.842), float2(1, 0.835) };      /* share of a tooth's room, radius */
static const uint FAN[9] = { 0, 1, 4, 1, 3, 4, 1, 2, 3 };
Solid vs_saw(uint i : SV_VertexID)
{
    if (KIND > 0.5 || R < 0.05) return none(); Solid o; const uint tooth = i / 108; uint c = i % 108; const float pitch = TAU / 20; float2 g; float z, tag = 0; float flip = 1;
    if (c < 78) { flip = c < 39 ? 1 : -1; c %= 39; if (c < 30) { const float2 q = QUAD[c % 6]; const float2 s = SAW[c / 6 + (uint)q.x]; g = float2(-(tooth + 0.5 + 0.5 * q.y) * pitch, s.x); z = s.y * flip; } else { const uint f = FAN[c - 30]; const float2 t = TOOTH[f]; g = float2(-(tooth + t.x) * pitch, t.y); z = (f == 2 ? 0.010 : 0.019) * flip + (f == 2 || f == 1 ? 0.010 * (tooth & 1 ? 1 : -1) : 0); tag = 1; } }
    else { c -= 78; const float2 q = QUAD[c % 6]; const uint f = c / 6 + (uint)q.x; const float2 t = TOOTH[f]; g = float2(-(tooth + t.x) * pitch, t.y); z = (f == 2 ? 0.010 : 0.019) * q.y + (f == 2 || f == 1 ? 0.010 * (tooth & 1 ? 1 : -1) : 0); tag = 2; }
    const float a = g.x + TURN; const float3 l = float3(cos(a) * g.y, sin(a) * g.y, z); o.w = at.xyz + abroad(l) * R; o.p = on_screen(o.w); o.q = float3(cos(g.x) * g.y, sin(g.x) * g.y, z); o.k = float4(0, tag, tooth, 0); o.n = 0; return o;
}
/* sky and ground as a polished surface shows them */
float3 mirror(float3 r, float rough) { const float h = r.z * 0.5 + 0.5; return lerp(dn.rgb * 0.7, up.rgb * 1.25 + sunc.rgb * 0.10, ss(0.5 - 0.5 * rough - 0.06, 0.5 + 0.5 * rough + 0.06, h)); }
float4 raw_saw(Solid i)
{
    const float2 q = i.q.xy; const float r = length(q), ang = atan2(q.y, q.x), px = pixel_at(length(i.w - eye.xyz)) / R; const float hole = ang / TAU * 8; const float2 hq = float2((frac(hole) - 0.5) * TAU / 8 * r, r - 0.46); const float hd = length(hq), plate = i.k.y < 0.5 ? 1 : 0; const float3 seen = i.w - eye.xyz, dx = ddx(seen), dy = ddy(seen); clip(plate > 0.5 && hd < 0.075 ? -1 : 1);
    float3 n = unit(cross(dx, dy)); const float3 v = unit(eye.xyz - i.w); if (dot(n, v) < 0) n = -n; const float3 radial = unit(X.xyz * cos(ang + TURN) + Y.xyz * sin(ang + TURN)), t = unit(cross(Z.xyz, radial));
    const float4 g0 = N.SampleLevel(wr, float3(r * 5.5, 0.3, SEED * 9), 0), g1 = N.SampleLevel(wr, float3(r * 3.1, frac(ang / TAU) * 1.0, SEED * 5), 0), g2 = N.SampleLevel(wr, float3(q * 6, SEED * 3), 0); const float grind = saturate(1 - px * 40); n = unit(n + radial * (g0.g - 0.5) * 0.28 * plate + (g2.rgb - 0.5) * 0.16 * grind);
    const float grime = ss(0.42, 0.66, g1.r * 0.7 + g2.g * 0.3), groove = 1 - 0.45 * ss(0.012, 0.0, abs(r - 0.70)) - 0.45 * ss(0.012, 0.0, abs(r - 0.30)) - 0.5 * ss(0.10, 0.076, hd); const float3 metal = lerp(float3(0.20, 0.205, 0.215), float3(0.075, 0.060, 0.050), 0.75 * grime) * (0.75 + 0.5 * g0.r) * groove;
    const float3 refl = reflect(-v, n), h_ = unit(sun.xyz + v); const float along = dot(t, h_), aniso = pow(saturate(1 - along * along), 40) * saturate(dot(n, sun.xyz) * 1.5 + 0.2), diff = saturate(dot(n, sun.xyz)); float3 c = metal * (mirror(refl, 0.40) * 0.80 + lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5) * 0.25 + (sunc.rgb + 0.35 * up.rgb) * (0.22 * diff + 2.2 * aniso * (1 - 0.6 * grime)));
    /* the rim glows, the teeth white; streaks run round in it */
    const float run = N.SampleLevel(wr, float3((ang + TURN * 3.1) * 1.3, r * 2, eye.w * 2), 0).r, edge = ss(0.66, 0.92, r + 0.07 * (run - 0.5)), white = ss(0.80, 0.97, r); const float hot = HEAT * (0.10 + 0.52 * edge + 0.36 * white + 0.40 * (run - 0.5)); c = c * (1 - 0.7 * edge * HEAT) + ramp(hot) * edge * HEAT * (i.k.y > 1.5 ? 1.3 : i.k.y > 0.5 ? 1.0 : 0.65);
    return float4(c, 1);
}

/* ---- the pizza. p: right and ahead of its middle, feet; how high the car is there */
float high_at(float2 p)
{
    const float2 g = clamp((p / float2(swell1.w > 0 ? swell1.w : 1.25 * R, 1.25 * R) + 1) * 6, 0, 11.999), f = frac(g); const uint2 c = (uint2)g; const uint k = c.y * 13 + c.x; const float a = G[k / 4][k % 4], b = G[(k + 1) / 4][(k + 1) % 4], d = G[(k + 13) / 4][(k + 13) % 4], e = G[(k + 14) / 4][(k + 14) % 4]; return lerp(lerp(a, b, f.x), lerp(d, e, f.x), f.y);
}
/* where a point of it is: s feet from its middle along the dough, in the direction a. Hanging over a car it follows him downwards, not further than a cloth would, and is as long as it was */
float3 dough_at(float a, float s, out float3 out_)
{
    const float2 d = float2(cos(a), sin(a)); const float u = s / R, wob = (1 - 0.55 * more.z) * 0.085 + 0.018; float3 p = float3(d * s, R * wob * u * u * (sin(2 * a + AGE * 15) + 0.6 * sin(3 * a - AGE * 21)) - 0.05 * s * u * more.z); out_ = float3(d, 0);
    if (more.w > 0) { float2 q = 0; float z = high_at(0), last = z; const float step_ = s / 12; float3 way = float3(d, 0); [loop] for (int i = 0; i < 12; i++) { const float2 t = q + d * step_; const float zt = min(high_at(t) + 0.02, z + 0.30 * step_); const float fall = clamp((zt - z) / max(step_, 1e-3), -7, 0.35), k = rsqrt(1 + fall * fall); q += d * step_ * k; z += step_ * k * fall; way = float3(d * k, k * fall); }
        const float flap = 0.05 * ss(0.55, 1, u) * R * 0.22 * sin(eye.w * 13 + 3 * a) * saturate(length(vel.xyz) / 60); p = lerp(p, float3(q, z) + float3(0, 0, flap), more.w); out_ = lerp(out_, way, more.w); }
    return p;
}
float3 dough_up(float a, float3 out_) { const float3 side = float3(-sin(a), cos(a), 0); return unit(cross(out_, side)); }
static const float2 PROFILE[16] = { float2(0.0, 0.17), float2(0.10, 0.175), float2(0.20, 0.17), float2(0.32, 0.18), float2(0.44, 0.17), float2(0.56, 0.18), float2(0.68, 0.17), float2(0.80, 0.18), float2(0.865, 0.24), float2(0.905, 0.42), float2(0.945, 0.50), float2(0.98, 0.40), float2(1.0, 0.20), float2(0.97, 0.02), float2(0.55, 0.0), float2(0.0, 0.0) };      /* share of its radius, feet over its underside */
bool has_slice(uint k) { return ((uint)(swell1.z + 0.5) >> k & 1) != 0; }
float swollen(uint k) { return k < 4 ? swell0[k] : swell1[k - 4]; }
float thick_at(float a, float s) { return (1 + 0.5 * (1 - more.z)) * (0.80 + 0.24 * sin(a * 9 + SEED * 40) * ss(0.85, 0.95, s) + 0.12 * sin(a * 23 + SEED * 11) * ss(0.85, 0.95, s)) * saturate(R / 3); }
Solid vs_pie(uint i : SV_VertexID)
{
    const uint k = i / 1020; uint c = i % 1020; if (KIND < 0.5 || KIND > 1.5 || !has_slice(k) || R < 0.05) return none(); Solid o; const float2 q = QUAD[c % 6]; float a, s, h, part_ = 0; const bool alone = !has_slice((k + 5) % 6), alone1 = !has_slice((k + 1) % 6); const float gap = 0.010;
    if (c < 900) { const uint n = c / 6, ring = n / 10, cell = n % 10 + (uint)(q.y > 0); a = lerp(gap, 1 - gap, cell / 10.0); const float2 f = PROFILE[ring + (uint)q.x]; s = f.x; h = f.y; part_ = ring >= 12 ? 1 : 0; }
    else { c -= 900; const uint n = c / 6, j = n % 10; const bool end_ = n >= 10; if (end_ ? !alone1 : !alone) return none(); const float2 f = PROFILE[j + (uint)q.x + (j + (uint)q.x > 0 ? 2 : 0)]; a = end_ ? 1 - gap : gap; s = f.x; h = q.y > 0 ? f.y : 0; part_ = 2; }
    const float A = (k + a) * TAU / 6; float3 out_; const float3 b = dough_at(A + TURN, s * R, out_), u = dough_up(A + TURN, out_); const float th = thick_at(A, s); const float3 l = b + u * h * th; o.w = at.xyz + abroad(l); o.p = over_him(o.w); o.q = float3(A, s, h); o.k = float4(1, part_, k, alone || alone1); o.n = 0; return o;
}
float3 shine(float3 n, float3 v, float3 alb, float gloss, float3 L)
{
    const float d = saturate(dot(n, sun.xyz) * 0.80 + 0.20); const float3 h = unit(sun.xyz + v); const float f = 0.04 + 0.5 * pow(1 - saturate(dot(n, v)), 5); return alb * (sunc.rgb * d * 0.95 + lerp(dn.rgb, up.rgb, n.z * 0.5 + 0.5) * 1.05 + L) + gloss * (sunc.rgb * pow(saturate(dot(n, h)), 90) * 1.6 + mirror(reflect(-v, n), 0.3) * f);
}
float3 own_light(float3 P, float3 n)      /* its fire lights the pizza itself */
{
    float3 l = 0; const float w = eye.w * 9; l += ramp(0.80) * 0.16 * HEAT * (0.6 + 0.4 * N.SampleLevel(wr, P * 0.12 + float3(0, 0, -w * 0.1), 0).r * 2) * (0.4 + 0.6 * saturate(n.z)); return l;
}
float4 raw_pie(Solid i)
{
    const float A = i.q.x, s = i.q.y; const float2 c = float2(cos(A), sin(A)) * s * R; const float away = length(i.w - eye.xyz), near_ = saturate(0.10 / max(pixel_at(away), 0.004)); float3 n = unit(cross(ddx(i.w - eye.xyz), ddy(i.w - eye.xyz))); const float3 v = unit(eye.xyz - i.w); if (dot(n, v) < 0) n = -n;
    const float4 n0 = N.SampleLevel(wr, float3(c * 0.085, SEED * 3), 0), n1 = N.SampleLevel(wr, float3(c * 0.27, SEED * 5), 0), n2 = N.SampleLevel(wr, float3(c * 0.80, SEED * 7), 0), n3 = N.SampleLevel(wr, float3(c * 2.3, SEED), 0);
    const float lump = n1.r * 0.5 + n2.r * 0.35 + n3.g * 0.15, B = more.z, rim = ss(0.835, 0.885, s + (n2.r - 0.5) * 0.05), sauce = ss(0.80, 0.84, s + (n1.g - 0.5) * 0.07 + (n2.r - 0.5) * 0.04) * (1 - rim); float gloss = 0.5; float3 alb;
    const float3 raw_ = float3(0.60, 0.42, 0.20) * (0.80 + 0.35 * n2.r);
    /* the crust: gold to brown, blistered; charred where it burnt */
    const float brown = saturate(0.15 + 1.5 * (n1.r - 0.35) + 0.9 * (n2.g - 0.5) + 0.7 * ss(0.94, 1.0, s)); float3 crust = lerp(float3(0.74, 0.47, 0.19), float3(0.36, 0.155, 0.040), brown); crust = lerp(crust, float3(0.030, 0.020, 0.015), ss(0.60, 0.74, n2.g * 0.6 + n1.r * 0.4 + 0.10 * HEAT));
    /* cheese: melted, in lakes; brown blisters; red where the sauce comes through */
    const float lake = ss(0.36, 0.60, lump), blister = ss(0.60, 0.72, n1.g * 0.45 + n2.g * 0.55); float3 cheese = lerp(float3(0.88, 0.50, 0.105), float3(0.98, 0.78, 0.36), lake); cheese = lerp(cheese, float3(0.46, 0.175, 0.040), 0.85 * blister); const float hole = ss(0.40, 0.31, n0.r * 0.35 + n1.b * 0.65) ; cheese = lerp(cheese, float3(0.52, 0.055, 0.016), 0.85 * hole); const float leaf = ss(0.665, 0.69, n2.r * 0.35 + n1.a * 0.65); cheese = lerp(cheese, float3(0.055, 0.135, 0.022), leaf * (1 - rim));
    const float3 red = float3(0.50, 0.040, 0.012) * (0.7 + 0.6 * n2.r);
    if (i.k.y < 0.5) { const float w1 = ss(0.0, 0.10, B * 2.2 - 0.25 - s * 0.6 + 0.2 * (n1.r - 0.5)), w2 = ss(0.0, 0.10, B * 2.2 - 0.95 - s * 0.6 + 0.3 * (n1.r - 0.5)); alb = lerp(raw_, lerp(red, cheese, w2), w1 * (1 - rim)); alb = lerp(alb, red, sauce * w1); alb = lerp(alb, lerp(raw_, crust, ss(0.3, 1.0, B)), rim); gloss = lerp(0.12, 0.85, (1 - rim) * w1); }
    else if (i.k.y < 1.5) { alb = lerp(raw_, lerp(float3(0.62, 0.40, 0.18), float3(0.10, 0.055, 0.028), ss(0.42, 0.62, n1.g * 0.5 + n2.r * 0.5)), ss(0.2, 0.9, B)); gloss = 0.06; }
    else { const float h = i.q.z; alb = lerp(float3(0.80, 0.62, 0.36), h > 0.115 ? cheese : red, ss(0.075, 0.10, h) * (1 - rim)); gloss = 0.4; }
    /* between two slices a groove */
    { const float e = min(frac(A / TAU * 6), 1 - frac(A / TAU * 6)) * TAU / 6 * s * R; alb *= lerp(1, 0.35, ss(0.10, 0.02, e) * ss(0.35, 0.7, B)); }
    { const float3 b = abroad(float3(n2.gb - 0.5, 0) * 0.9 + float3(n1.gb - 0.5, 0) * 0.7 + float3(n3.rg - 0.5, 0) * 0.5 * near_); n = unit(n + (b - dot(b, n) * n) * lerp(0.55, 0.85, rim)); }
    const uint k = (uint)(A / TAU * 6) % 6; const float mid = (k + 0.5) * TAU / 6; const float2 pm = float2(cos(mid), sin(mid)) * 0.56 * R; const float dm = length(c - pm), sw = swollen(k), black = vel.w * ss(2.6, 0.4, dm + (n1.r - 0.5)); alb *= 1 - 0.85 * black;
    float3 e = ramp(0.30 + 0.45 * sw) * sw * sw * ss(1.9, 0.6, dm) * (0.5 + 0.9 * n2.r) * 0.50;      /* it glows round a pepperoni that swells */
    e += ramp(0.45 + 0.35 * n2.r) * HEAT * (rim * ss(0.56, 0.70, n2.g * 0.6 + n1.r * 0.4) * 0.9 + (i.k.y > 1.5 ? 0.45 : 0));
    return float4(shine(n, v, alb, gloss * (0.55 + 0.45 * lake), own_light(i.w, n)) + e, 1);
}
/* a slice of pepperoni on each slice: a cup; it swells to a dome */
Solid vs_meat(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    if (KIND < 0.5 || KIND > 1.5 || k >= 6 || !has_slice(k)) return none(); const float there = ss(0.80 + 0.02 * k, 0.88 + 0.02 * k, more.z); if (there <= 0) return none(); Solid o; const float2 q = QUAD[i % 6]; const uint n = i / 6, ring = n / 14; const float u = (ring + q.x) / 5, a = (n % 14 + (q.y > 0 ? 1 : 0)) / 14.0 * TAU, sw = swollen(k), wide = R * (0.195 + 0.075 * sw) * there, wv = 1 + 0.05 * sin(a * 3 + k * 2.0) * (1 - sw);
    const float mid = (k + 0.5) * TAU / 6; const float2 m = float2(cos(mid), sin(mid)) * 0.56 * R + float2(cos(a), sin(a)) * u * wide * wv; const float s = length(m), A = atan2(m.y, m.x); float3 out_; const float3 b = dough_at(A + TURN, s, out_), up_ = dough_up(A + TURN, out_);
    const float cup = 0.05 + 0.16 * pow(u, 3) * (1 - sw) - ss(0.93, 1, u) * 0.12 * (1 - sw), dome = R * 0.21 * sw * sqrt(saturate(1 - u * u * 0.985)), h = 0.17 * saturate(R / 3) + (cup * saturate(R / 4) + dome) * there; const float3 l = b + up_ * h; o.w = at.xyz + abroad(l); o.p = over_him(o.w); o.q = float3(float2(cos(a), sin(a)) * u, k); o.k = float4(2, sw, k, 0);
    const float3 r3 = unit(out_ * cos(a + mid * 0) + unit(cross(up_, out_)) * sin(a)); o.n = sw > 0.05 ? abroad(unit(up_ * (1 - 0.6 * u) + r3 * u * sw)) : 0; return o;
}
float4 raw_meat(Solid i)
{
    const float2 q = i.q.xy; const float u = length(q), sw = i.k.y; float3 n = unit(cross(ddx(i.w - eye.xyz), ddy(i.w - eye.xyz))); const float3 v = unit(eye.xyz - i.w); if (dot(n, v) < 0) n = -n; const float4 n1 = N.SampleLevel(wr, float3(q * 0.35, i.q.z * 0.37 + SEED), 0), n2 = N.SampleLevel(wr, float3(q * 1.1, i.q.z * 0.21 + SEED), 0), n3 = N.SampleLevel(wr, float3(q * 0.42, i.q.z * 0.17 + eye.w * 0.5), 0); { const float3 b = (n2.rgb - 0.5) * 0.7; n = unit(n + (b - dot(b, n) * n) * 0.8); }
    float3 alb = lerp(float3(0.56, 0.060, 0.022), float3(0.30, 0.022, 0.010), n1.r); alb = lerp(alb, float3(0.74, 0.32, 0.17), ss(0.60, 0.70, n2.g) * 0.7); alb = lerp(alb, float3(0.13, 0.014, 0.008), ss(0.78, 0.97, u) * (1 - 0.5 * sw)); const float beat = 0.72 + 0.28 * sin(AGE * (14 + 34 * sw) + i.q.z), crack = ss(0.075, 0.012, abs(n1.b - 0.5)) + 0.5 * ss(0.07, 0.01, abs(n2.b - 0.5));
    const float3 e = (ramp(0.30 + 0.24 * sw + 0.20 * (n1.r - 0.4)) * sw * (0.15 + 0.55 * sw * (1 - 0.6 * u) * n2.r) + ramp(0.55 + 0.30 * sw) * crack * ss(0.05, 0.6, sw) * 0.65) * beat * 0.60; return float4(shine(n, v, alb, 0.9, own_light(i.w, n)) + e, 1);
}
/* cheese and dough that hang from its edge: down to the road when it lies on a car, behind it when it flies */
Solid vs_drip(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    if (KIND < 0.5 || KIND > 1.5 || more.z < 0.9 || !has_slice(k / 3)) return none(); Solid o; const float3 r = hash3(k * 3.7 + SEED * 91); const float2 q = QUAD[i % 6]; const uint n = i / 6; const float u = pow((n / 6 + q.x) / 16, 0.8), a = (n % 6 + (q.y > 0 ? 1 : 0)) / 6.0 * TAU, A = ((k + 0.15 + 0.7 * r.x) / 18) * TAU; float3 out_; const float3 b = dough_at(A + TURN, 0.955 * R, out_); const float3 P0 = at.xyz + abroad(b + dough_up(A + TURN, out_) * 0.10);
    const float grown = more.w > 0 ? saturate(AGE * (0.8 + 0.9 * r.y)) : 1, len = more.w > 0 ? (0.7 + 2.3 * r.z * r.z) * grown : (0.5 + 2.1 * r.z * r.z) * saturate(R / 4); const float3 o3 = abroad(unit(float3(out_.xy, 0) + 1e-4)), air = vel.xyz * (more.w > 0 ? 0.010 : 0.004), pull = more.w > 0 ? float3(0, 0, -1) - air + o3 * 0.12 : o3 * 0.75 + unit(cross(Z.xyz, o3)) * 0.65 - air * 2 - float3(0, 0, 0.35);
    const float3 d = unit(pull); const float sway = 0.16 * u * u * sin(eye.w * (7 + 5 * r.y) + k * 1.9); const float3 side = unit(cross(d, o3 + float3(0.01, 0.02, 0))), oth = cross(side, d), P = P0 + d * len * u + side * sway * len; const float end_ = ss(0.68, 0.90, u) * sqrt(saturate((1 - u) * 10)) * (more.w > 0 ? 1 : 0.35), w = saturate(R / 4) * (lerp(0.20, 0.030, pow(saturate(u / 0.45), 0.6)) + 0.055 * end_) * sqrt(saturate((1 - u) * 14)); const float3 nn = side * cos(a) + oth * sin(a); o.w = P + nn * w; o.p = over_him(o.w); o.q = float3(u, a, r.x); o.k = float4(3, 0, k, 0); o.n = nn; return o;
}
float4 raw_drip(Solid i) { const float3 v = unit(eye.xyz - i.w); float3 n = unit(i.n); if (dot(n, v) < 0) n = -n; const float3 alb = lerp(float3(0.96, 0.74, 0.32), float3(0.90, 0.52, 0.12), i.q.z); return float4(shine(n, v, alb, 0.8, own_light(i.w, n)), 1); }

/* ================================================================== fire, smoke, sauce: soft ones and small wet ones */
struct Puff { float4 p : SV_Position; float2 u : U; float2 w : W; nointerpolation float4 k : K; nointerpolation float3 c : C; nointerpolation float2 d : D; };      /* w: how far, how big; k: how thick, a number, heat, sort: 0 smoke, 1 flame, 2 a wet lump that pulls a string, 3 a splinter of metal */
Puff vs_puff(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Puff o; o.p = float4(0, 0, -2, 1); o.u = 0; o.w = 0; o.k = 0; o.c = 0; o.d = 0; const float2 q = QUAD[i % 6]; const float3 r = hash3(k * 3.13 + SEED * 57 + 1), r2 = hash3(k * 7.7 + SEED * 31); float3 P, flow = float3(0, 0, 1); float3 bend = 0; float wide = 0, long_ = 1, thick = 0, heat = 0, sort = 0, path = 1e9; o.c = 0.10;
    if (KIND < 0.5) {      /* smoke and hot dust off the road behind a saw */
        if (k >= 26 || G[12].x < 2 || more.z <= 0) return o; const float life = 0.45 + 0.45 * r.x, x = eye.w / life + r.y, t = frac(x) * life, u = t / life; if (t > AGE) return o; const int j = (int)min(t / 0.05, G[12].x - 1); const float3 b = G[min(j, 11)].xyz; P = b + float3((r.xy - 0.5) * 1.2, 0.3 + 5.5 * u * (0.5 + r.z)) - unit(vel.xyz) * r2.x * 3; wide = 0.5 + 2.2 * sqrt(u); thick = 0.34 * pow(1 - u, 1.4) * ss(0, 0.1, u) * more.z; heat = 1.5 * exp(-t * 7); o.c = 0.13; }
    else if (KIND < 1.5) {
        const bool on = more.w > 0; if (k < 38) {
            if (HEAT <= 0) return o; if (on) {      /* a column of steam over a car that carries it: seen from everywhere. White, and red from the fire below */
                const float life = 1.75, x = eye.w / life + k * 0.618034 + 0.02 * r.y, t = frac(x) * life, u = t / life; if (t > AGE) return o; const float3 g = hash3(floor(x) * 5.3 + k); const float a = g.x * TAU, big = far_big(), rise = (27 * t + 3 * sqrt(t)) * (0.88 + 0.24 * g.z); P = at.xyz + float3(cos(a), sin(a), 0) * R * 0.60 * sqrt(g.y) * (1 - 0.70 * ss(0, 0.45, u)) + float3(0.5 * sin(rise * 0.17 + eye.w * 1.3), 0.5 * cos(rise * 0.13 + eye.w), 0.6 + rise * (0.8 + 0.2 * big)) - vel.xyz * t * 0.35; wide = (1.8 + 3.2 * sqrt(u)) * (0.80 + 0.4 * r.z) * (0.5 + 0.5 * big);
                thick = 0.58 * pow(1 - u, 0.9) * ss(0, 0.05, u) * (0.40 + 0.60 * ss(26, 60, length(P - eye.xyz)));      /* its driver sees through it */ o.c = 0.60; sort = 0.02 + 0.47 * HEAT * exp(-rise / 18); }
            else { if (k >= 14) return o;      /* black smoke behind it */
                const float life = 0.5 + 0.5 * r.x, x = eye.w / life + r.y, t = frac(x) * life, u = t / life; const float a = r.z * TAU; float3 z_; const float3 b = dough_at(a, R * 0.8 * r2.x, z_); P = at.xyz + abroad(b) + float3(0, 0, 0.8 + 4 * t) - vel.xyz * t * 0.75; wide = (0.9 + 2.6 * u) * saturate(R / 4); thick = 0.42 * HEAT * pow(1 - u, 1.3) * ss(0, 0.15, u); heat = 1.2 * exp(-t * 6); o.c = 0.030; } }
        else {      /* flames: along its edge, and out of the middle; they lean back in the wind */
            if (HEAT <= 0 || (!on && k >= 88)) return o; const float life = (on ? 0.30 : 0.20) + 0.22 * r.x, x = eye.w / life + r.y, t = frac(x) * life, u = t / life; const float3 g = hash3(floor(x) * 5.3 + k); const float a = (k * 0.618034 + g.x * 0.15) * TAU; if (!has_slice((uint)(frac((a - TURN) / TAU + 8) * 6))) return o; float3 z_; const float3 b = dough_at(a, R * (k % 5 ? 0.96 : 0.55 + 0.3 * g.y), z_); const float3 wind = -vel.xyz * (on ? 0.16 : 0.10) + float3(0, 0, on ? 15 : 6) + abroad(float3(cos(a), sin(a), 0.35)) * (on ? 2 : 6); P = at.xyz + abroad(b) + Z.xyz * 0.25 + wind * t; flow = unit(wind); wide = (0.40 + 0.55 * g.z) * saturate(R / 4) * (1 - 0.35 * u) * (on ? 1.15 * far_big() : 1); long_ = 1.9 + 0.9 * g.x; if (on) P += flow * wide * long_ * 0.7;      /* it stands on the crust, nothing of it hangs below */ thick = min(HEAT * (on ? 1.5 : 1), 1) * ss(0, 0.16, u) * pow(1 - u, 0.8); heat = 0.86 - 0.36 * u; sort = 1; } }
    else {
        const float t = AGE, S = R * (KIND < 2.5 || (KIND > 3.5 && KIND < 4.5) ? far_big() : 1); if (KIND < 2.5) {      /* a pepperoni bursts: a ball of fire, sauce and cheese all round */
            const bool last = R > 2; if (k < 30) { const float life = (last ? 0.55 : 0.36) + 0.45 * r.x, u = (t - 0.04 * r.y) / life; if (u <= 0 || u >= 1) return o; const float3 d = unit(float3(0, 0, 0.9) + (r2 - 0.5) * 2.6); P = at.xyz + d * S * (0.4 + 5.6 * (1 - exp(-7 * t)) * (0.35 + 0.65 * r.z)) + vel.xyz * t * 0.6 + float3(0, 0, (last ? 17 : 8) * t); wide = S * (0.9 + 1.9 * sqrt(u)) * (0.6 + 0.6 * r.y); thick = 0.95 * pow(1 - u, 0.8); heat = 3.8 * exp(-t * (last ? 4.4 : 5.6)); o.c = 0.026; }
            else if (k < (last ? 42u : 36u)) {      /* slices of pepperoni fly, their rims on fire */
                const float life = 1.15 + 0.5 * r.x; if (t >= life) return o; const float a = (k * 0.382 + r.y * 0.2) * TAU, f = sqrt(S); const float3 V = float3(0, 0, 25 + 21 * r.z) * f + (X.xyz * cos(a) + Y.xyz * sin(a)) * (9 + 17 * r2.x) * f + vel.xyz * 0.7; P = at.xyz + V * t - float3(0, 0, 44 * t * t); const float sp = t * (6 + 7 * r2.y) + r.x * 6; const float3 e1 = unit(hash3(k * 9.1 + SEED * 17) - 0.5), e2 = unit(cross(e1, float3(0.3, 0.5, 0.8))), e3 = cross(e1, e2); flow = e1; bend = e2 * cos(sp) + e3 * sin(sp); wide = max(clamp(0.72 * f, 0.7, 1.5), pixel_at(length(P - eye.xyz)) * 5) * ss(life, life - 0.2, t); thick = 1; sort = 4; heat = exp(-t * 1.1); o.c = 1; }
            else { const float life = 0.55 + 0.60 * r.x; if (t >= life) return o; const float a = r.y * TAU, f = sqrt(S); const float3 V = (float3(0, 0, 15 + 32 * r.z) + (X.xyz * cos(a) + Y.xyz * sin(a)) * (9 + 32 * r2.x)) * f + vel.xyz * 0.7; P = at.xyz + V * t - float3(0, 0, 44 * t * t); flow = unit(V - float3(0, 0, 88 * t)); path = length(V) * t; wide = f * (0.06 + 0.16 * r2.y * r2.y) * ss(life, life - 0.15, t); long_ = 2.4 + 5.5 * r2.z; thick = 1; sort = 2; o.c = r2.x > 0.45 ? float3(0.36, 0.026, 0.008) : float3(0.95, 0.50, 0.10); heat = exp(-t * 3.5); } }
        else if (KIND < 3.5 || KIND > 4.5) {      /* a saw goes through metal: smoke, splinters */
            if (k < 16) { const float life = 0.45 + 0.7 * r.x, u = t / life; if (u >= 1) return o; P = at.xyz + (X.xyz * (r.y - 0.5) + Y.xyz * (r.z - 0.5)) * 5 * S + Z.xyz * (0.4 + 7 * u * r2.x) + vel.xyz * 0.10 * (1 - exp(-3 * t)); wide = S * (0.8 + 2.4 * sqrt(u)); thick = 0.26 * pow(1 - u, 1.4) * ss(0, 0.06, u); heat = 1.2 * exp(-t * 7); o.c = 0.06; }
            else { if (k > 50) return o; const float life = 0.5 + 0.7 * r.x; if (t >= life) return o; const float3 V = vel.xyz * (0.15 + 0.35 * r.y) + float3((r2.xy - 0.5) * 60, 14 + 44 * r.z); P = at.xyz + (r2 - 0.5) * 2.5 * S + V * t - float3(0, 0, 44 * t * t); flow = unit(cross(V, r2 - 0.5) + 0.01) * sin(t * 30 * r.x) + unit(V) * cos(t * 30 * r.x); flow = unit(flow); wide = S * (0.020 + 0.090 * r2.z * r2.z * r2.z) * far_big(); long_ = 5 + 7 * r.y; thick = 1; sort = 3; o.c = 0.05 + 1.5 * pow(abs(sin(t * (9 + 22 * r2.x) + r.z * 6)), 10); heat = 1.5 * exp(-t * 2.2); } }
        else {      /* it slaps on a roof: flour and steam roll outwards, lumps of cheese fly */
            const float a = (k * 0.618034 + r.x * 0.03) * TAU; const float3 d = X.xyz * cos(a) + Y.xyz * sin(a); if (k < 30) { const float life = 0.35 + 0.35 * r.y, u = t / life; if (u >= 1) return o; P = at.xyz + d * S * (3.2 + 6.5 * (1 - exp(-4 * t)) * (0.6 + 0.4 * r.z)) + Z.xyz * (0.3 + 2.5 * u) + vel.xyz * t; wide = S * (0.7 + 1.9 * sqrt(u)); thick = 0.46 * pow(1 - u, 1.2) * ss(0, 0.06, u); o.c = 0.55; }
            else { const float life = 0.5 + 0.5 * r.x; if (t >= life) return o; const float3 V = d * (16 + 30 * r.z) + Z.xyz * (9 + 24 * r2.x) + vel.xyz; P = at.xyz + d * S * (1.5 + 2.5 * r.y) + V * t - float3(0, 0, 44 * t * t); flow = unit(V - vel.xyz - float3(0, 0, 88 * t)); path = length(V - vel.xyz) * t; wide = S * (0.05 + 0.13 * r2.y * r2.y) * ss(life, life - 0.15, t) * 0.85; long_ = 2.2 + 4.5 * r2.z; thick = 1; sort = 2; o.c = r2.x > 0.6 ? float3(0.36, 0.026, 0.008) : float3(0.95, 0.52, 0.12); } } }
    const float3 e = P - eye.xyz; const float away = length(e); if (away < wide * 0.6 + 0.7) return o; const float2 g = float2(q.x * 2 - 1, q.y); float3 s, v; if (sort > 3.5) { s = flow; v = bend; } else if (sort > 0.5) { v = flow; s = unit(cross(flow, e / away)); const float seen = sqrt(saturate(1 - pow(dot(flow, e / away), 2))); long_ = lerp(1, long_, seen); v = cross(s, e / away); v = dot(v, flow) < 0 ? -v : v; } else { s = unit(cross(e, float3(0, 0, 1))); v = cross(s, e / away); const float w = r.x * TAU + eye.w * (r.y - 0.5) * 1.4, sw = sin(w), cw = cos(w); const float3 s1 = s * cw + v * sw; v = v * cw - s * sw; s = s1; }
    if (sort > 1.5 && sort < 3.5) { const float born = ss(-0.004, 0.07, AGE); long_ = min(long_, 1 + 0.5 * path / max(wide, 1e-3)); wide *= born; wide = max(wide, pixel_at(away) * (sort > 2.5 ? 0.6 : 0.7)); thick *= ss(5, 13, away); } P += s * g.x * wide + v * g.y * wide * long_; o.p = on_screen(P); o.u = g; o.w = float2(away - nearer(), wide); o.k = float4(thick * ss(wide * 0.5 + 1, wide + 6, away), r.z + k * 0.31, heat, sort); const float2 l = float2(dot(sun.xyz, s), dot(sun.xyz, v)); o.d = sort > 1.5 ? l : (l * sun.w + float2(dot(s, float3(0, 0, 0.6)), dot(v, float3(0, 0, 0.6)))); return o;
}
float4 raw_puff(Puff i)
{
    const float end = length(far_at(i.p.xy)) * share(D0.Load(int3(i.p.xy, 0))), r2 = dot(i.u, i.u); if (r2 >= 1 || i.k.x <= 0) return 0;
    if (i.k.w > 3.5) {      /* a slice of pepperoni that flies: dark red with lumps of fat, its rim curled and burning */
        if (i.w.x > end + 0.2) return 0; const float r = sqrt(r2), a = ss(1.0, 0.93, r); const float4 n = N.SampleLevel(wr, float3(i.u * 0.33 + i.k.y, i.k.y * 3), 0), m = N.SampleLevel(wr, float3(i.u * 0.9 - i.k.y, i.k.y), 0); float3 alb = lerp(float3(0.62, 0.060, 0.022), float3(0.34, 0.022, 0.010), n.r); alb = lerp(alb, float3(0.78, 0.36, 0.19), ss(0.58, 0.70, m.g) * 0.7); alb *= 0.62 - 0.45 * ss(0.76, 0.96, r); return float4((alb * (sunc.rgb * 0.55 + lerp(dn.rgb, up.rgb, 0.6)) + ramp(0.30 + 0.40 * i.k.z * (0.5 + m.r)) * i.k.z * (0.03 + ss(0.66, 0.97, r + 0.3 * (m.r - 0.5)) * 0.9)) * a, a); }
    if (i.k.w > 2.5) {      /* a long, bent splinter, white-hot at first; it flashes as it turns */
        if (i.w.x > end + 0.2) return 0; const float y = i.u.y, hw = (1 - y * y) * (0.55 + 0.30 * sin(y * 5 + i.k.y * 40)) + 0.03, x = i.u.x - 0.30 * sin(y * 3 + i.k.y * 17) * (1 - y * y), a = ss(hw + 0.25, hw - 0.05, abs(x)); return float4((i.c * (sunc.rgb * (0.25 + 0.5 * step(0, x)) + up.rgb * 0.5) + ramp(saturate(0.45 + 0.32 * i.k.z)) * i.k.z * 0.9) * a, a); }
    if (i.k.w > 1.5) {      /* a drop with a round head and the string it pulls behind it */
        if (i.w.x > end + 0.2) return 0; const float y = i.u.y * 0.5 + 0.5, hw = lerp(0.10, 1, pow(y, 2.2)) * sqrt(saturate((1 - y) * 4.5)) * (0.85 + 0.25 * sin(y * 11 + i.k.y * 30)), x = i.u.x - 0.22 * (1 - y) * sin(y * 6 + i.k.y * 23), q = x / max(hw, 0.02), a = ss(1.0, 0.72, abs(q)); if (a <= 0) return 0; const float b = sqrt(saturate(1 - q * q)); const float2 l = i.d, m = float2(q, (y - 0.7) * 0.8); const float lit = saturate(dot(m, l) * 0.8 + 0.45 * b + 0.10), spec = pow(saturate(dot(unit(float3(m - 0.6 * l, b)), float3(0, 0, 1))), 24);
        return float4((i.c * (sunc.rgb * lit * 0.9 + lerp(dn.rgb, up.rgb, 0.65)) + i.c * 0.35 * i.k.z + spec * (sunc.rgb * 0.30 + up.rgb * 0.12) + ramp(0.72) * i.k.z * 0.5) * a, a); }
    if (i.k.w > 0.5) {      /* a tongue of fire: broad below, torn at its end */
        const float y = i.u.y * 0.5 + 0.5; const float3 w = float3(i.u.x * 0.20 + i.k.y, y * 0.36 - eye.w * 1.5 + i.k.y * 3, i.k.y * 5 + eye.w * 0.3); const float n = N.SampleLevel(wr, w, 0).r * 0.55 + N.SampleLevel(wr, w * float3(2.7, 2.2, 1) + 0.3, 0).r * 0.45, wide = sqrt(saturate(y / 0.22)) * pow(saturate(1 - y), 0.80) * 0.95, e = wide - abs(i.u.x + (N.SampleLevel(wr, w * 0.6 + 0.5, 0).g - 0.5) * 1.5 * y) + (n - 0.55) * (0.9 + 2.6 * y); const float d = ss(0.02, 0.42, e) * saturate((end - i.w.x) / (i.w.y * 0.5) + 0.5) * i.k.x; const float h = saturate(i.k.z - 0.50 * y + 0.34 * e - 0.12); return float4(ramp(h) * d * 0.60, d * 0.22); }
    const float bulge = sqrt(1 - r2); const float3 w0 = float3(i.u * 0.24 + i.k.y, i.k.y * 0.7 + eye.w * 0.10); const float4 n = N.SampleLevel(wr, w0, 0); const float3 w1 = float3(i.u * 0.62 + i.k.y * 1.7 + (n.gb - 0.5) * 0.25, i.k.y + eye.w * 0.17); const float4 n1 = N.SampleLevel(wr, w1, 0), n2 = N.SampleLevel(wr, float3(i.u * 1.4 - i.k.y, i.k.y + eye.w * 0.2), 0); const float lump = n.r * 0.42 + n1.r * 0.36 + n2.g * 0.22, soft = i.k.w > 0 ? 1 : 0, a = saturate((bulge + (lump - lerp(0.60, 0.56, soft)) * lerp(2.0, 1.5, soft)) * lerp(1.2, 1.0, soft)) * ss(0, lerp(0.45, 0.80, soft), 1 - r2) * i.k.x * saturate((end - i.w.x) / (i.w.y * 0.6) + 0.35);
    const float2 l = i.d * 0.16; const float lit = saturate(0.5 + (lump - (N.SampleLevel(wr, w0 + float3(l * 0.24, 0), 0).r * 0.42 + N.SampleLevel(wr, w1 + float3(l * 0.62, 0), 0).r * 0.36 + n2.g * 0.22)) * 4 + 0.30 * dot(i.u, i.d)); const float cool = lerp(0.60, 0.34, saturate(i.k.z * 0.6)), hot = ss(cool, cool + 0.24, lump) * i.k.z;      /* it cools from its hollows: glowing seams in black smoke */ return float4((i.c * (sunc.rgb * (0.10 + 0.62 * lit) + lerp(dn.rgb, up.rgb, 0.35 + 0.6 * lit)) + ramp(saturate(0.40 + 0.24 * hot)) * min(hot, 1.6) * 0.55 + ramp(0.50 + 0.35 * i.k.w) * i.k.w * (0.25 + lump) * 0.55) * a, a);
}

/* ================================================================== sparks */
struct Spark { float4 p : SV_Position; float2 u : U; float3 c : C; float w : W; nointerpolation float2 l : L; };      /* u: along and across, in halves of its width; l: how long it is in the same; what it is: 0 a spark, 1 a round light, 2 the ring of a saw */
float3 way_at(float ago, out float3 v)      /* where the saw touched the road so long ago, and how fast it went there */
{
    const int m = (int)G[12].x; v = vel.xyz; if (m < 2) return G[0].xyz; [loop] for (int i = 0; i < m - 1; i++) { const float4 a = G[i], b = G[i + 1]; if (ago <= b.w || i == m - 2) { const float d = max(b.w - a.w, 1e-3); v = (a.xyz - b.xyz) / d; return lerp(a.xyz, b.xyz, saturate((ago - a.w) / d)); } } return G[0].xyz;
}
Spark vs_spark(uint i : SV_VertexID, uint k : SV_InstanceID)
{
    Spark o; o.p = float4(0, 0, -2, 1); o.u = 0; o.c = 0; o.w = 0; o.l = 0; const float2 q = QUAD[i % 6]; const float3 r = hash3(k * 1.37 + SEED * 300), r2 = hash3(k * 2.91 + SEED * 71); float3 P, V; float u, bright = 1, wide = 0.040, stretch = 1 / 42.0, been = 1;
    if (KIND < 0.5) {
        if (k == 0) {      /* the ring of light round its teeth */
            const float2 g = float2(q.x * 2 - 1, q.y) * 1.42; P = at.xyz + (X.xyz * g.x + Y.xyz * g.y) * R; o.p = on_screen(P); o.u = g; o.w = length(P - eye.xyz); o.l = float2(R, 2); o.c = HEAT; return o; }
        if (k == 1) { if (more.z <= 0 || G[12].x < 1) return o; P = G[0].xyz + float3(0, 0, 0.35); const float3 e = P - eye.xyz; const float away = length(e), w = max(1.9 * R / 2.75, pixel_at(away) * 6); const float3 s = unit(cross(e, float3(0, 0, 1))), v = cross(s, e / away); const float2 g = float2(q.x * 2 - 1, q.y); P += (s * g.x + v * g.y) * w; o.p = on_screen(P); o.u = g; o.w = away - 1.5 - nearer(); o.l = float2(w, 1); o.c = ramp(1) * more.z * (0.55 + 0.45 * hash(floor(eye.w * 45))); return o; }
        const float life = 0.16 + 0.60 * r.x * r.x, x = eye.w / life + r.y, t = frac(x) * life; if (more.z <= 0 || t > AGE || r2.z > 0.25 + 0.75 * more.z) return o; u = t / life; const float3 g = hash3(floor(x) * 3.3 + k), g2 = hash3(floor(x) * 7.9 + k * 1.3); float3 v; P = way_at(t, v); if (t > G[max((int)G[12].x - 1, 0)].w + 0.03) return o; const float3 d = unit(v), side = unit(cross(d, float3(0, 0, 1)));
        const float up_ = 5 + 26 * g.x * g.x + 34 * pow(g.x, 9);      /* most stay lower than the saw: it is to be seen over them */ V = d * (length(v) * 0.22 - 78 * g.y * (0.3 + 0.7 * g2.y)) + side * (g.z - 0.5) * (14 + 34 * g2.x) + float3(0, 0, up_); P += float3(0, 0, 0.15) + side * (g2.z - 0.5) * 0.3 + V * t; P.z -= 46 * t * t; V.z -= 92 * t; const float over = P.z - G[0].z; if (V.z < -12 && over < 0.05 && over > -9) { P.z = G[0].z + 0.05 + abs(over) * 0.30; V.z = abs(V.z) * 0.3; } bright = 1.45; wide = 0.034; }
    else if (KIND < 1.5) {      /* embers off the burning edge */
        if (k < 6 && more.w > 0) {      /* a light over each pepperoni that swells: it beats faster and faster, and the one who fired sees the next blow come */
            const float sw = swollen(k); if (sw < 0.03 || !has_slice(k)) return o; float3 z_; const float3 b = dough_at((k + 0.5) * TAU / 6 + TURN, 0.56 * R, z_); P = at.xyz + abroad(b) + Z.xyz * 0.9; const float3 e = P - eye.xyz; const float away = length(e), w = max((0.8 + 2.6 * sw) * far_big(), pixel_at(away) * 6); const float3 s = unit(cross(e, float3(0, 0, 1))), v = cross(s, e / away); const float2 g = float2(q.x * 2 - 1, q.y); P += (s * g.x + v * g.y) * w; o.p = on_screen(P); o.u = g; o.w = away - 1.5 - nearer(); o.l = float2(w, 1); o.c = ramp(0.50 + 0.30 * sw) * sw * (0.55 + 0.45 * sin(AGE * (14 + 34 * sw) + k)) * 1.6 * ss(8, 40, away); return o; }
        if (k >= 90 || HEAT <= 0) return o; const float life = 0.25 + 0.55 * r.x, x = eye.w / life + r.y, t = frac(x) * life; u = t / life; const float3 g = hash3(floor(x) * 3.3 + k); const float a = g.x * TAU; if (!has_slice((uint)(frac((a - TURN) / TAU + 8) * 6))) return o; float3 z_; const float3 b = abroad(dough_at(a, R * 0.95, z_)), o3 = abroad(float3(cos(a), sin(a), 0)); V = (more.w > 0 ? float3(0, 0, 10 + 14 * g.y) : (unit(cross(Z.xyz, o3)) * 26 + o3 * 9)) - vel.xyz * (more.w > 0 ? 0.35 : 0.3) + (r2 - 0.5) * 12; P = at.xyz + b + V * t; V.z -= 12 * t; bright = 1.1 * HEAT; wide = 0.050; }
    else {
        const bool metal = KIND > 2.5 && KIND < 3.5, wall = KIND > 4.5; if (KIND > 3.5 && !wall) return o; const float S = R * (wall ? 1 : far_big()); if (k >= (metal ? 330u : wall ? (uint)(170 * saturate(R * R)) : 70u + (uint)(60 * R))) return o;
        if (k == 0 && !metal && !wall) { if (AGE > 0.16) return o; const float3 e = at.xyz - eye.xyz; const float away = length(e), w = 7.5 * S; const float3 s = unit(cross(e, float3(0, 0, 1))), v = cross(s, e / away); const float2 g = float2(q.x * 2 - 1, q.y); P = at.xyz + (s * g.x + v * g.y) * w; o.p = on_screen(P); o.u = g; o.w = away - 3 - nearer(); o.l = float2(w, 1); o.c = ramp(0.95) * 1.6 * ss(0.16, 0.03, AGE) * ss(6, 30, away); return o; }      /* the flash */
        const float t = AGE - (metal ? 0.20 * r2.z : 0.02 * r2.z), life = (metal ? 0.20 + 0.70 * r.x * r.x : 0.25 + 0.6 * r.x); if (t <= 0 || t >= life) return o; u = t / life; been = t + 0.004; const float3 g = hash3(k * 5.9 + SEED * 13); const float a = g.x * TAU; const float3 d = metal ? unit(vel.xyz + 1e-3) : Z.xyz;
        if (metal) { const float3 side = unit(cross(d, float3(0, 0, 1))); V = d * lerp(24, 135, g.y) + side * (g.z - 0.5) * 46 + float3(0, 0, 6 + 60 * r.y * r.y); P = at.xyz + d * r2.x * 4 * S + float3(0, 0, (r2.y - 0.6) * 2.6 * S);      /* two sheets of sparks that run ahead of it: the saw stands before them, not inside a ball */ wide = 0.075; bright = 2.4; } else { V = (X.xyz * cos(a) + Y.xyz * sin(a)) * (12 + 46 * g.y) + Z.xyz * (14 + 60 * g.z) + vel.xyz * 0.6; P = at.xyz + (r2 - 0.5) * S; bright = 1.5; }
        P += V * t; P.z -= 46 * t * t; V.z -= 92 * t; }
    const float3 e = P - eye.xyz; const float away = length(e), px = pixel_at(away), own_ = 0.35 + 1.3 * hash(k * 1.9 + 0.3), w = clamp(wide * own_ * 0.6, px * 0.75, max(px * 0.8, px * pic.y * 0.0012)); const float3 way_ = V * min(stretch * (0.6 + 0.8 * own_), been);      /* no tail longer than its way so far */ const float al = min(length(way_), px * pic.y * 0.11), pad = w * 2.7; const float3 dir = length(way_) > 1e-4 ? unit(way_) : float3(0, 0, 1), side_ = unit(cross(dir, e));
    const float x_ = lerp(-pad, al + pad, q.x); P += dir * (x_ - al) + side_ * q.y * pad; o.p = on_screen(P); o.u = float2(x_, q.y * pad) / w; o.l = float2(al / w, 0); o.w = away - nearer(); o.c = ramp(1 - 0.60 * u) * 1.5 * bright * ss(1, 0.7, u) * min(1, wide * own_ / w + 0.12) * ss(3, 9, away) * (0.6 + 0.8 * hash(floor(eye.w * 30) + k)); return o;
}
float3 streak(float2 u, float len, float3 c) { const float x = u.x - clamp(u.x, 0, len), d = x * x + u.y * u.y, tail = lerp(1, pow(saturate(u.x / max(len, 1e-3)), 1.7), ss(1.5, 6, len)), core = exp(-d * 1.5), rim = max(exp(-d * 0.42) - 0.047, 0); return (lerp(c, dot(c, LUM) * float3(1.5, 1.35, 1.05), 0.55) * core * 1.25 + c * rim * 0.45) * tail; }
float4 raw_spark(Spark i)
{
    float4 col = 0; const float behind = length(far_at(i.p.xy)) * share(D0.Load(int3(i.p.xy, 0)));
    if (i.l.y > 1.5) {      /* the teeth run so fast that they are a ring; long streaks in it, and what they throw off along their way */
        const float r = length(i.u), ang = atan2(i.u.y, i.u.x); const float n = N.SampleLevel(wr, float3(cos(ang + eye.w * 31) * 0.55, sin(ang + eye.w * 31) * 0.55, r * 0.9), 0).r, n1 = N.SampleLevel(wr, float3(cos(ang + r * 2.2 + eye.w * 23) * 1.3, sin(ang + r * 2.2 + eye.w * 23) * 1.3, r * 0.25 + 0.5), 0).g; const float ring = ss(0.78, 0.93, r) * ss(1.09, 0.99, r) * (0.06 + 0.95 * ss(0.44, 0.72, n)), halo = exp(-abs(r - 0.99) * 11) * 0.24, thrown = ss(1.38, 0.98, r) * step(0.95, r) * ss(0.56, 0.74, n1) * 0.7; col = float4((ramp(0.94) * ring * 0.95 + ramp(0.74) * halo + ramp(0.86) * thrown) * i.c.x * saturate((behind - i.w) * 2 + 0.6) * step(0.55, r), 0); }
    else if (i.l.y > 0.5) { const float r2 = dot(i.u, i.u), g = saturate(1 - r2); col = float4(i.c * (exp(-r2 * 30) * 1.6 + exp(-r2 * 7) * 0.20 + 0.05 * g * g) * saturate((behind - i.w) * 0.5 + 0.2), 0); }
    else col = float4(streak(i.u, i.l.x, i.c) * step(i.w - 0.3, behind), 0);
    return col;
}
/* for upscalers: where something is drawn that no motion is known of, 0..1 */
float4 ps_cover(Solid i) : SV_Target { return i.p.z <= D0.Load(int3(i.p.xy, 0)) + 2e-6 ? 0.85 : 0; }
float4 ps_cover_puff(Puff i) : SV_Target { return saturate(raw_puff(i).a * 1.3 + dot(raw_puff(i).rgb, LUM) * 0.4 / max(disp.w, 1e-3)); }
/* no pixel of these is ever "not a number" */
float4 fit(float4 c) { const uint4 b = asuint(c) & 0x7FFFFFFFu; return clamp(float4(b.x < 0x7F800000u ? c.x : 0, b.y < 0x7F800000u ? c.y : 0, b.z < 0x7F800000u ? c.z : 0, b.w < 0x7F800000u ? c.w : 0), 0, 8000); }
Lay ps_light(Flat a) { Lay o = raw_light(a); o.c = fit(o.c); o.k = min(fit(o.k), 100); return o; }
float4 ps_saw(Solid i) : SV_Target { return fit(raw_saw(i)); }
float4 ps_pie(Solid i) : SV_Target { return fit(raw_pie(i)); }
float4 ps_meat(Solid i) : SV_Target { return fit(raw_meat(i)); }
float4 ps_drip(Solid i) : SV_Target { return fit(raw_drip(i)); }
float4 ps_puff(Puff i) : SV_Target { float4 c = fit(raw_puff(i)); c.a = saturate(c.a); return c; }
float4 ps_spark(Spark i) : SV_Target { return fit(raw_spark(i)); }
