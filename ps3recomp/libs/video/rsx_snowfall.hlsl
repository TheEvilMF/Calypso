// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Snow on every map (rsx_snowfall.h): what lies and what falls. Stands behind g_ev_head (rsx_evil_hlsl.h): camera, targets, lamps. Feet, z up.
 * rsx_snowfall_hlsl.h is made from this file: python tools/hlsl_text.py libs/video/rsx_snowfall.hlsl libs/video/rsx_snowfall_hlsl.h g_snf_hlsl
 * ev_u[0], [1]: the level from above (rsx_above.h): corner, cells a foot, 1 = there | height of 0, feet of 1
 *     [2]: how deep it lies, how thick it falls, 1 = night, seconds       [3]: the wind in feet a second, how long the shutter is open against the time between two pictures
 *     [4]: light of the sky (x: feet a cell of the wide picture, or feet once round the tracks, for their own passes)     [5]: x feet once round the tracks (0: none), y 1 = a map with snow of its own: ours lies over all of it, one cover (12-30: it filled what looked bare in the picture of the ground, pixel by pixel: two snows that changed places as one drove), z 0..1 it comes in when the picture from above is there, w seconds between two pictures     [6]: y 1 = the wide picture is there; z flakes near, w in the middle (the rest: far); for ps_form x = feet a cell, for tracks x = feet once round
 *     [7]: sun, how much of it reaches the flakes     [8]: light of the ground, pixels of the scene for one of the finished picture (the flakes are drawn behind the upscaler) */
#define DEEP ev_u[2].x
#define FALL ev_u[2].y
#define NIGHT ev_u[2].z
#define TIME ev_u[2].w
#define WIND ev_u[3].xyz
#define SHUTTER ev_u[3].w
#define SKY ev_u[4].rgb
#define GROUND ev_u[8].rgb
#define ABOVE_N 4096.0
#define ABOVE ev_x0        /* height of the highest solid thing */
#define NOISE ev_x1        /* made once: r broad lumps, g broader ones, b crumbs, a drifts drawn out by the wind; with smaller levels, so nothing swims far away */
#define FORM ev_x2         /* r walls and kerbs close by, g how far the next kerb is */
#define OWN ev_u[5].y
#define TRACKS ev_x3       /* where wheels have gone */
#define WHAT ev_x4         /* the lying snow of this picture: normal (two halves of a ball), tone, how much */

float ss(float a, float b, float x) { x = saturate((x - a) / (b - a)); return x * x * (3 - 2 * x); }
float3 two(float2 e) { e = e * 2 - 1; float3 n = float3(e, 1 - abs(e.x) - abs(e.y)); if (n.z < 0) n.xy = (1 - abs(n.yx)) * (n.xy >= 0 ? 1 : -1); return normalize(n); }
float2 one(float3 n) { n /= abs(n.x) + abs(n.y) + abs(n.z); if (n.z < 0) n.xy = (1 - abs(n.yx)) * (n.xy >= 0 ? 1 : -1); return n.xy * 0.5 + 0.5; }
float top_at(float2 p) { return ev_u[1].x + ev_u[1].y * ABOVE.SampleLevel(ev_linear, (p - ev_u[0].xy) * ev_u[0].z / ABOVE_N, 0).r; }
/* 1: nothing is over this place */
float open_at(float3 p, float soft)
{
    if (ev_u[0].w <= 0) return 1; const float2 q = (p.xy - ev_u[0].xy) * ev_u[0].z / ABOVE_N; if (any(q < 0) || any(q > 1)) return 1;
    return saturate((p.z - ev_u[1].x - ev_u[1].y * ABOVE.SampleLevel(ev_linear, q, 0).r) / soft + 1);
}
/* mixed by hand: the card itself mixes in 256 steps, and the slope of the snow would show each of them as a line */
float mixed(float4 g, float2 f) { return lerp(lerp(g.w, g.z, f.x), lerp(g.x, g.y, f.x), f.y); }
/* how much of the four cells round about has nothing over it: first compared, then mixed, so it goes evenly from 0 to 1 */
float open_cells(float3 p, float soft)
{
    const float2 u = (p.xy - ev_u[0].xy) * ev_u[0].z, c = u - 0.5; if (any(u < 1) || any(u > ABOVE_N - 1)) return 1;
    return mixed(saturate((p.z - ev_u[1].x - ev_u[1].y * ABOVE.GatherRed(ev_linear, (floor(c) + 1) / ABOVE_N)) / soft + 1), frac(c));
}
/* the same, but not cut out along the cells: how much of the ground 5 feet round about is open. A pipe or a wire over it keeps nothing dry, a roof's edge is a soft, wavy one. n: which way the ground faces.
 * The places stand still: turned by a noise (as it was until 12-30), every line of equal noise was a line of the edge: rings and swirls like melted wax, where the snow meets a road under a bridge. Only the edge as a whole is bent. */
float open_soft(float3 p, float3 n) {
    if (ev_u[0].w <= 0) return 1; const float2 k = -n.xy / max(n.z, .35), bend = (NOISE.SampleLevel(ev_wrap, p.xy / 131.0, 2).rg - 0.5) * 7; float s = 0;
    [loop] for (int i = 0; i < 9; i++) { const float a = i * 2.39996; const float2 o = float2(cos(a), sin(a)) * 5.4 * sqrt((i + 0.5) / 9) + bend; s += open_cells(p + float3(o, clamp(dot(o, k), -4, 4)), 2.2); } return smoothstep(.08, .56, s / 9); }
float4 h4(uint n) { uint4 k = n * uint4(0x9E3779B1u, 0x85EBCA6Bu, 0xC2B2AE35u, 0x27D4EB2Fu) + uint4(1, 7, 13, 29); k ^= k >> 15; k *= 0x2C1B3C6Du; k ^= k >> 12; k *= 0x297A2D39u; k ^= k >> 15; return (k >> 8) / 16777216.0; }
float4 h4s(float3 c) { const int3 q = (int3)c; return h4((uint)(q.x * 73856093 ^ q.y * 19349663 ^ q.z * 83492791)); }
float3 seen(int2 p) { return ev_world(p + 0.5, ev_t_depth.Load(int3(p, 0))); }

/* ---- what the level is like from above. r: hollow or not close by: at the foot of a wall, along a kerb, in a ditch it is more than .5, on an edge less; g: how far the next kerb is, 1 = 48 feet and more. Made once for each level, in stripes ---- */
float4 ps_form(ev_v v) : SV_Target
{
    const float2 p = ev_u[0].xy + v.pos.xy * ev_u[6].x; const float z = top_at(p); float near_ = 0;
    [loop] for (int i = 0; i < 12; i++) { const float a = i * 2.39996, r = 2 + 6 * sqrt((i + 0.5) / 12); const float2 o = r * float2(cos(a), sin(a)); near_ += clamp(((top_at(p + o) + top_at(p - o)) * 0.5 - z) * 1.6, -1, 1); }
    /* how far it is to the next kerb or wall, up to 48 feet: where the ground has a step, not a slope */
    float kerb = 48; [loop] for (int j = 0; j < 16; j++) { const float a = j * 0.3926991 + 0.13; const float2 o = float2(cos(a), sin(a)) * 2.5; float h0 = z, h1 = top_at(p + o); [loop] for (int k = 2; k < 19 && k * 2.5 < kerb; k++) { const float h2 = top_at(p + o * k); if (abs(h2 - 2 * h1 + h0) > 0.24) { kerb = (k - 1) * 2.5; break; } h0 = h1; h1 = h2; } }
    return float4(near_ / 24 + 0.5, kerb / 48, 0, 1);
}
/* ---- where wheels go: a stripe from where the wheel was to where it is; and new snow that fills it up again ---- */
struct tv { float4 pos : SV_Position; float2 w : TEXCOORD0; nointerpolation float4 a : TEXCOORD1; nointerpolation float4 b : TEXCOORD2; };
#define ROUND ev_u[6].x      /* feet once round the picture of the tracks */
tv vs_track(uint v : SV_VertexID, uint i : SV_InstanceID)
{
    tv o; const uint k = i >> 2; o.a = ev_lamp[k * 2]; o.b = ev_lamp[k * 2 + 1]; const float R = o.b.x + 0.6; const float2 lo = min(o.a.xy, o.a.zw) - R, hi = max(o.a.xy, o.a.zw) + R, u = float2(v == 1 || v == 2 || v == 4, v == 2 || v == 4 || v == 5);
    o.w = lerp(lo, hi, u); const float2 at = o.w - floor(lo / ROUND) * ROUND - float2(i & 1, i >> 1 & 1) * ROUND; o.pos = float4(at.x / ROUND * 2 - 1, 1 - at.y / ROUND * 2, 0.5, 1); return o;
}
float4 ps_track(tv i) : SV_Target
{
    const float2 d = i.a.zw - i.a.xy, q = i.w - i.a.xy; const float l = length(q - d * saturate(dot(q, d) / max(dot(d, d), 1e-4))); if (l > i.b.x + 0.5) discard;
    if (ev_u[0].w > 0 && abs(top_at(i.w) - i.b.z) > 3) discard;      /* in the air, or a roof is over it */
    return (1 - ss(i.b.x * 0.65, i.b.x + 0.45, l)) * i.b.y;
}
float4 ps_fill(ev_v v) : SV_Target { return 1.0 / 255; }

/* ---- the snow that lies: found once for every pixel, before there is any light ---- */
float kerb_at(float2 p) { const float2 u = (p - ev_u[0].xy) * ev_u[0].z / ABOVE_N * 2048 - 0.5; return mixed(FORM.GatherGreen(ev_linear, (floor(u) + 1) / 2048), frac(u)); }
float2 form_at(float2 p) { const float2 u = (p - ev_u[0].xy) * ev_u[0].z / ABOVE_N * 2048 - 0.5; return float2(mixed(FORM.GatherRed(ev_linear, (floor(u) + 1) / 2048), frac(u)), kerb_at(p)); }
float grey_at(int2 p) { const float3 c = ev_lin(ev_t_albedo.Load(int3(clamp(p, int2(ev_rect.xy), int2(ev_rect.xy + ev_rect.zw) - 1), 0)).rgb) * 0.5; const float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b)); return 1 - ss(0.22, 0.45, (hi - lo) / max(hi, 0.02)); }
float4 ps_lie(ev_v v) : SV_Target
{
    const int2 p = v.pos.xy; const float d = ev_t_depth.Load(int3(p, 0)); if (d >= 0.99999) return 0;
    if (ev_thing(ev_t_number.Load(int3(p, 0)).g)) return 0;      /* a car, or something that moves */
    const float3 w = ev_world(p + 0.5, d), e = w - ev_eye.xyz; const float dist = length(e), foot = dist * 2 / (ev_rect.w * length(float3(ev_clip[0].y, ev_clip[1].y, ev_clip[2].y)));      /* foot: how many feet a pixel is */
    { const uint things = (uint)ev_nlamp.x; [loop] for (uint i = 0; i < things; i++) { const float3 q = w - ev_lamp[i].xyz; if (dot(q, q) < ev_lamp[i].w) return 0; } }      /* a pickup, or something else that is no part of the level (snf_things) */
    const float3 dn = ev_nrm(ev_t_normal.Load(int3(p, 0)));
    /* which way the surface itself faces: from the nearer neighbour on each side */
    const float3 a0 = seen(p + int2(2, 0)) - w, b0 = w - seen(p - int2(2, 0)), c0 = seen(p + int2(0, 2)) - w, d0 = w - seen(p - int2(0, 2)); const float4 l4 = float4(dot(a0, a0), dot(b0, b0), dot(c0, c0), dot(d0, d0));
    float3 m = cross(l4.x < l4.y ? a0 : b0, l4.z < l4.w ? c0 : d0); m = normalize(m + 1e-9); if (dot(m, e) > 0) m = -m;
    const float torn = dot(l4 > (foot * 14 + 0.25) * (foot * 14 + 0.25), 0.25);      /* how much of what is around it is something else: leaves, wires, bars */
    if (torn > 0.2 && dot(m, dn) < 0.3) m = dn;      /* on whole ground the depth is right and a rough picture of its bumps is not */
    const float open = m.z > 0.6 ? open_soft(w + float3(0, 0, 0.3), m) : open_at(w + dn * 0.5 + float3(0, 0, 0.2), 2.2); if (open <= 0) return 0;

    const float4 n1 = NOISE.Sample(ev_wrap, w.xy / 87.0), n2 = NOISE.Sample(ev_wrap, w.yx / 23.0 + 0.37), n3 = NOISE.Sample(ev_wrap, w.xy / 5.1), n4 = NOISE.Sample(ev_wrap, w.xy / 1.3); const float2 fm = ev_u[6].y > 0 ? form_at(w.xy) : float2(0.5, 0);
    const float3 al = ev_lin(ev_t_albedo.Load(int3(p, 0)).rgb) * 0.5; const float hi = max(al.r, max(al.g, al.b)), lo = min(al.r, min(al.g, al.b)), y = dot(al, float3(0.3, 0.6, 0.1)), full = (hi - lo) / max(hi, 0.02);
    const float up = m.z * 0.65 + dn.z * 0.35, flat_ = ss(0.93, 0.985, m.z), hollow = fm.r * 2 - 1, far_ = ss(120, 600, dist), near_ = 1 - ss(0.008, 0.03, foot);
    /* how deep, in feet: broad waves, crumbs, more in hollows and at the foot of walls */
    float h = 0.45 + 0.22 * (n1.g - 0.5) + 0.30 * (n2.r - 0.5) + 0.05 * (n2.a - 0.5) + 0.06 * (n3.r - 0.5) + 0.0035 * (n4.b - 0.5) * near_ + 1.1 * max(hollow, 0) + 0.3 * min(hollow, 0);
    float lies = ss(0.34, 0.74, up + (n2.r - 0.5) * 0.35 + (n3.r - 0.5) * 0.2);
    /* grey and flat is a road: thinner where cars drive, with their ruts along the street, thick at its edges */
    float road = 0; if (flat_ > 0 && OWN <= 0) {      /* a map with snow of its own (OWN): its white ground is neither road nor not, that changed with every step of the camera, and ruts came and went */
        const int r = clamp(1.2 / foot, 1, 60), q = max(r * 2 / 5, 1); road = flat_ * ss(0.35, 0.65, (grey_at(p) + grey_at(p + int2(r, q)) + grey_at(p + int2(-r, q)) + grey_at(p + int2(r / 2, -q)) + grey_at(p + int2(-r / 2, -q))) * 0.2); }      /* over a foot round about: a pebble or a painted line says nothing */
    /* It comes from single pixels of the ground's colour: on gravel it jumped from pixel to pixel, and the slope of the snow with it (dark grain, until 12-31). So one value for each 2 x 2 pixels: the slope is taken inside them (ddx, ddy). */
    road += (0.5 - (p.x & 1)) * ddx_fine(road); road += (0.5 - (p.y & 1)) * ddy_fine(road);
    float rut = 0; const float kerb = flat_ > 0 && ev_u[6].y > 0 ? (fm.g + kerb_at(w.xy + float2(7, 3)) + kerb_at(w.xy + float2(-3, 7)) + kerb_at(w.xy + float2(-7, -3)) + kerb_at(w.xy + float2(3, -7))) * 9.6 : 48, lanes = ev_u[6].y > 0 ? 1 - ss(22, 34, kerb) : 0;
    [branch] if (road > 0.05 && dist < 520 && lanes > 0) {
        /* wheels run along the kerb, two and two, a lane of 12 feet beside the other */
        const float x = kerb + (NOISE.SampleLevel(ev_wrap, w.xy / 640.0, 0).g - 0.5) * 5.0 + (n2.g - 0.5) * 0.3 + (n3.r - 0.5) * 0.15, lane = frac((x - 2.5) / 12) * 12; rut = max(1 - ss(0.35, 1.15, abs(lane - 3.0)), 1 - ss(0.35, 1.15, abs(lane - 8.4))) * lanes * ss(0.44, 0.64, n1.g * 0.92 + n2.r * 0.12) * (1 - ss(260, 520, dist)); }
    const float driven = road * saturate(1 - max(hollow, 0) * 3); h += road * (1 - ss(1.5, 6.0, kerb)) * (ev_u[6].y > 0) * 0.25; h -= road * 0.18 * (n2.r - 0.5); h -= driven * (0.13 + 0.26 * ss(0.42, 0.78, n1.r)) * (1 - 0.6 * far_) + road * rut * 0.28;      /* pushed aside, it lies along the kerb */
    float track = 0; [branch] if (ev_u[5].x > 0 && dist < 380 && flat_ > 0) { track = TRACKS.SampleLevel(ev_wrap, w.xy / ev_u[5].x, 0).r * (1 - ss(230, 380, dist)); h += track * (1 - track) * 0.34 - track * min(max(h, 0) * 0.78 + 0.05, 0.36); }
    h *= DEEP; const float rough = (0.030 * (n3.b - 0.5) + 0.030 * (n4.b - 0.5)) * (1 - 0.7 * far_) * (1 - ss(-0.01, 0.05, h));      /* it does not end in a line: crumbs, only where it is thin */
    float much = ss(-0.03 - 0.07 * road, 0.09 + 0.10 * road, h + rough) * lies;
    [branch] if (torn > 0.2 && full > 0.12 || flat_ <= 0 && torn >= 0.5) { const float leaf = NOISE.Sample(ev_wrap, float2(w.x + w.y, w.z * 1.7) / 17.0).r * 0.6 + n2.r * 0.4; much = max(much * (1 - torn), ss(0.42, 0.62, leaf + dn.z * 0.24 + (n3.b - 0.5) * 0.22) * 0.94); }      /* on leaves: in clumps, more on top */
    else [branch] if (m.z < 0.6) {      /* a wall: what the wind has pushed against its foot, a cap along its upper edge, a breath of it where the wind blows on it */
        const float low = w.z - top_at(w.xy + normalize(m.xy + 1e-4) * 3.0), foot_ = 0.3 + 2.6 * n1.g * n2.r; const float drift = (1 - ss(foot_ * 0.5, foot_, low)) * (low > -1.5);
        const float cap = max(0.35 + 0.8 * n3.r * n2.r, foot * 2.6); const float3 q = ev_project(w + float3(0, 0, cap)); float rim = 0; if (all(q.xy > ev_rect.xy) && all(q.xy < ev_rect.xy + ev_rect.zw)) rim = ev_dist(ev_t_depth.Load(int3(q.xy, 0))) > ev_dist(q.z) + 0.7 + foot * 5; rim *= m.z > -0.3 && cap < 4;
        const float wind = ss(0.62, 0.84, n2.r * 0.5 + n3.r * 0.3 + NOISE.Sample(ev_wrap, float2(w.x - w.y, w.z) / 29.0).g * 0.45) * saturate(-dot(dn.xy, normalize(ev_u[3].xy + 1e-4))) * 0.6; const float more = max(drift, max(rim, wind)); if (more > much) { much = more; m = normalize(m + float3(0, 0, max(drift, rim) * 1.4)); h = 0.25; } }
    much *= ss(0.05, 0.75, open + (n3.r - 0.5) * 0.6);
    /* the picture's own step from pixel to pixel gives the slope of its surface */
    const float3 sx = ddx(w), sy = ddy(w); const float hh = max(h, 0); const float3 r1 = cross(sy, m), r2 = cross(m, sx); const float det = dot(sx, r1);
    const float3 g = sign(det) * (ddx(hh) * r1 + ddy(hh) * r2) * saturate(1.4 - dist / 220) * flat_; float3 n = normalize(abs(det) * m - g * 0.8 + 1e-9); n = normalize(lerp(n, dn, flat_ > 0 ? 0.2 * saturate(1 - h * 3) : 0.35));
    much *= ev_u[5].z; const float tone = saturate(0.78 + 0.22 * ss(0, 0.22, h) + 0.06 * (n1.r - 0.5) - 0.13 * max(track, rut * road));
    return float4(one(n), tone, saturate(much));
}
/* ... and laid onto the title's own colour, gloss, normal and mirror light, so that sun, lamps and fire light it by themselves */
struct four { float4 b : SV_Target0, c : SV_Target1, d : SV_Target2, a : SV_Target3; };
four ps_put(ev_v v)
{
    const int2 p = v.pos.xy; const float4 s = WHAT.Load(int3(p, 0)); const float d = ev_t_depth.Load(int3(p, 0)); if (d >= 0.99999 || ev_thing(ev_t_number.Load(int3(p, 0)).g)) discard; four o; float3 n = two(s.rg); const float k = s.a, t = s.b; if (t <= 0) discard;
    const float3 w = ev_world(p + 0.5, d); const float dist = distance(w, ev_eye.xyz); const float wet = (1 - k) * 0.42 * ev_u[5].z * ss(0.6, 0.95, ev_nrm(ev_t_normal.Load(int3(p, 0))).z) * open_soft(w + float3(0, 0, 0.3), float3(0, 0, 1));      /* what is bare is wet: darker */
    if (k < 0.004 && wet < 0.01) discard; float3 spec = float3(0.028, 0.030, 0.033);
    [branch] if (dist < 90 && k > 0.5) {      /* crystals: one in many stands so that the light meets the eye */
        const float size = dist < 14 ? 0.015 : dist < 28 ? 0.03 : dist < 56 ? 0.06 : 0.12; const float4 c = h4s(floor(w / size)); if (c.x > 0.998) { spec = lerp(spec, 0.30, k * (1 - ss(60, 90, dist))); n = normalize(n + (c.yzw - 0.5) * 0.3); } }
    const float all_ = k + wet;
    o.b = float4(ev_srgb(saturate(float3(0.95, 0.975, 1.0) * t * t)) * k, all_);      /* the title keeps twice the colour: 1 is as white as it can be */
    o.c = float4(spec * k, k); o.d = float4((n * 0.5 + 0.5) * k, k); o.a = float4(0, 0, 0, k); return o;
}

/* ---- the snow that falls: flakes in a box around the eye, each with a place of its own in the world ---- */
struct fl { float4 pos : SV_Position; float4 uv : TEXCOORD0; nointerpolation float4 col : TEXCOORD1; };      /* uv: across, along, half its length in half widths, how far away */
fl vs_flake(uint v : SV_VertexID, uint i : SV_InstanceID)
{
    fl o; o.pos = float4(0, 0, -1, 1); o.uv = 0; o.col = 0; const uint n0 = (uint)ev_u[6].z, n1 = n0 + (uint)ev_u[6].w; const int box = i < n0 ? 0 : i < n1 ? 1 : 2; const float L = box == 0 ? 60 : box == 1 ? 190 : 480, t = TIME; const float4 r = h4(i), q = h4(i + 77777u);
    const float3 go = WIND * (0.75 + 0.5 * q.x) - float3(0, 0, 4.2 + 3.2 * q.y), sway = float3(sin(t * (0.7 + q.z) + r.x * 40), cos(t * (0.6 + q.w) + r.y * 40), 0) * (0.5 + 0.8 * q.x);
    const float3 fwd = float3(ev_view[0].y, ev_view[1].y, ev_view[2].y), c = ev_eye.xyz + fwd * L * 0.36; float3 p = r.xyz * L + go * t + sway; p = c + (frac((p - c) / L + 0.5) - 0.5) * L;
    const float4 k = mul(float4(p, 1), ev_clip); if (k.w < (box == 0 ? 3 : box == 1 ? 22 : 80) || abs(k.x) > k.w * 1.15 || abs(k.y) > k.w * 1.15) return o; const float3 off = abs(p - c) / L; const float edge = 1 - ss(0.40, 0.5, max(off.x, max(off.y, off.z))); if (edge <= 0 || open_at(p, 1.0) < 0.6) return o;
    /* how long it is drawn: the way it goes in the picture while the shutter is open, the camera's drive in it */
    const float2 a = ev_project(p).xy; const float3 was = p - go * ev_u[5].w; float2 s = 0; if (mul(float4(was, 1), ev_clip_last).w > 0.5) s = (a - ev_before(was).xy) * SHUTTER; float len = length(s); const float most = 0.045 * ev_rect.w; if (len > most) { s *= most / len; len = most; }
    const float foot = 0.5 * ev_rect.w * length(float3(ev_clip[0].y, ev_clip[1].y, ev_clip[2].y)) / k.w, least = 0.00085 * ev_rect.w; float size = (box == 0 ? lerp(0.014, 0.030, r.w * r.w) : box == 1 ? lerp(0.030, 0.052, r.w) : lerp(0.06, 0.12, r.w)) * foot, al = 1; if (size < least) { al = max(size / least, 0.3); size = least; }
    al *= edge * lerp(0.15, 1, ss(3, 12, k.w)) * lerp(1, 0.55, saturate(len / (size * 10)));
    const float2 dir = len > 0.5 ? s / len : float2(1, 0), side = float2(-dir.y, dir.x), u = float2(v == 1 || v == 2 || v == 4 ? 1 : -1, v == 2 || v == 4 || v == 5 ? 1 : -1); const float half_ = 1 + len * 0.5 / size;
    const float2 at = (a - s * 0.5 + (dir * u.x * half_ + side * u.y) * size) * ev_size.zw;
    float3 light = SKY * 0.62 + GROUND * 0.30 + ev_u[7].rgb * ev_u[7].w; const uint nl = (uint)ev_nlamp.x; float3 to; [loop] for (uint j = 0; j < nl; j++) light += ev_lamp_light(j, p, to) * 0.7;
    o.pos = float4(at.x * 2 - 1, 1 - at.y * 2, 0.5, 1); o.uv = float4(u.y, u.x * half_, half_ - 1, k.w); o.col = float4(light, al * (box < 2 ? 1 - 0.45 * ss(60, 170, k.w) : 0.55 * (1 - ss(150, 330, k.w)))); return o;
}
float4 ps_flake(fl i) : SV_Target
{
    const float far_ = ev_dist(ev_t_depth.Load(int3(i.pos.xy * ev_u[8].w, 0))); if (far_ < i.uv.w) discard;
    const float2 q = float2(i.uv.x, max(abs(i.uv.y) - i.uv.z, 0)); const float r2 = dot(q, q), al = saturate(1 - r2) * saturate(1.5 - r2) * i.col.a * saturate((far_ - i.uv.w) * 2); return float4(i.col.rgb * al, al);
}

/* ---- the title's own dust, in its picture of smoke and fire (colour times cover, half of what it looks like): it is brown as the ground it knows. Over snow it is powder. Fire, blood, and smoke that is black already stay what they are ---- */
float4 ps_dust(ev_v v) : SV_Target
{
    const float4 c = ev_x0.Load(int3(v.pos.xy, 0)); if (c.a < 0.003) discard; const float3 a = max(c.rgb, 0) * 2 / c.a, sky = SKY * 0.62 + GROUND * 0.30 + ev_u[7].rgb * 0.25;
    const float most = max(a.r, 1e-5), brown = (a.r - a.b) / most, green = (a.g - a.b) / max(a.r - a.b, 1e-5), L = dot(a, float3(0.3, 0.59, 0.11)), W = dot(sky, float3(0.3, 0.59, 0.11));
    const float w = ss(0.10, 0.24, brown) * (1 - ss(0.80, 0.92, brown)) * ss(0.22, 0.40, green) * (1 - ss(1.2, 2.2, L / max(W, 0.02))); if (w <= 0) discard;
    const float3 powder = sky / max(W, 1e-4) * (L * 3.2 / (1 + L * 1.4 / max(W, 0.02))); return float4(lerp(a, powder, w) * 0.5 * c.a, c.a);
}
