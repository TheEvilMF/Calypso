// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_rain.hlsl: rain (rsx_rain.h says which pass runs when). In front of it stands g_ev_head (rsx_evil_hlsl.h). After a change: tools/evil_bench/hlsl2h.py (makes rsx_rain_hlsl.h, which is what the program holds).
 * All of it stands in the world: a drop has a place and a way of its own, one drives past it. */
#define AB0    ev_u[0]                      /* the level from above (rsx_above.h): corner x, y, cells a foot, 1 = it is there */
#define AB1    ev_u[1]                      /* height of 0, feet of 1, feet a cell */
#define WET    ev_u[2].y
#define T      ev_u[2].z                    /* seconds, 0 .. 64 and again: whatever moves is at the same place at both ends */
#define T_SLOW ev_u[2].w                    /* seconds, 0 .. 4096: clouds */
#define WIND   ev_u[3].xy                   /* feet a second */
#define FALL   ev_u[3].z
#define SHUT   ev_u[3].w                    /* how long the eye's picture of a drop is open, in frames of the scene */
#define SKY    ev_u[6].rgb                  /* the clouds' middle brightness */
#define DT     ev_u[6].w                    /* seconds of the world since the last frame */
#define AMB    ev_u[7].rgb                  /* the light of the sky in the level */
#define SIDE   ev_u[8].x                    /* a box of rain: feet a side */
#define WIDE   ev_u[8].y                    /* half a drop's width: feet */
#define SEED   ev_u[8].z
#define BRIGHT ev_u[8].w
#define PAINT  ev_u[8].x                    /* cs_wet: how smooth a wet car is at the least. With Evil HD a number from which its mirror gives nothing a clear coat that has none when it is dry (face_of in rsx_evil_ref.hlsl) */
#define OUT    ev_u[9]                      /* the target's pixels for one of the scene (x, y), number of the splashes' cells in a row, feet of one */

float  h1(float2 p) { float3 q = frac(p.xyx * 0.1031); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
float2 h2(float2 p) { float3 q = frac(p.xyx * float3(0.1031, 0.1030, 0.0973)); q += dot(q, q.yzx + 33.33); return frac((q.xx + q.yz) * q.zy); }
float4 h4(uint n) { uint4 v = n * uint4(1597334677u, 3812015801u, 2654435761u, 2246822519u) + uint4(1u, 2u, 3u, 4u) * 1013904223u; v ^= v >> 15; v *= 0x2C1B3C6Du; v ^= v >> 12; v *= 0x297A2D39u; v ^= v >> 15; return float4(v >> 8) / 16777216.0; }
float  hi(int2 p) { const uint2 q = uint2(p) * uint2(1597334673u, 3812015801u); return ((q.x ^ q.y) * 1597334673u >> 8) / 16777216.0; }      /* whole numbers: a corner is the same from all four cells (with floats one of them saw 0 where the next saw 1, and the sky had a crack) */
float  vn(float2 p) { const int2 i = int2(floor(p)); float2 f = p - floor(p); f = f * f * (3 - 2 * f); return lerp(lerp(hi(i), hi(i + int2(1, 0)), f.x), lerp(hi(i + int2(0, 1)), hi(i + 1), f.x), f.y); }
float  fbm(float2 p, int n) { float s = 0, a = 0.5; for (int i = 0; i < n; i++) { s += a * vn(p); p = float2(1.6 * p.x + 1.2 * p.y, 1.6 * p.y - 1.2 * p.x) + 7.3; a *= 0.5; } return s; }

/* ---- what lies under the open sky ---- */
float top_at(float2 p) { const float2 q = (p - AB0.xy) * AB0.z / 4096.0; if (AB0.w <= 0 || any(q <= 0) || any(q >= 1)) return -1e6; return AB1.x + AB1.y * ev_x0.SampleLevel(ev_linear, q, 0).x; }
/* 0 under a roof .. 1 open; a slope is no roof over itself: it may rise a foot or two from cell to cell */
float open_at(float3 p) { return AB0.w <= 0 ? 1 : saturate((p.z - top_at(p.xy) + 1.2 + AB1.z) / 1.2); }
/* how much of the four cells round about has nothing over it: first compared, then mixed (by hand: the card mixes in 256 steps), so it goes evenly from 0 to 1 */
float open_cells(float3 p) {
    const float2 u = (p.xy - AB0.xy) * AB0.z, c = u - 0.5, f = frac(c); if (any(u < 1) || any(u > 4095)) return 1;
    const float4 g = saturate((p.z - AB1.x - AB1.y * ev_x0.GatherRed(ev_linear, (floor(c) + 1) / 4096.0) + 1.2 + AB1.z) / 1.2); return lerp(lerp(g.w, g.z, f.x), lerp(g.x, g.y, f.x), f.y); }
/* the same, but not cut out along the cells: how much of the ground 5 feet round about is open. A pipe or a wire over it keeps nothing dry, a roof's edge is a soft, wavy one. n: which way the ground faces.
 * The places stand still: turned by a noise (as it was until 12-30), every line of equal noise was a line of the edge: rings and swirls like melted wax (as in rsx_snowfall.hlsl). Only the edge as a whole is bent. */
float open_soft(float3 p, float3 n) {
    if (AB0.w <= 0) return 1; const float2 k = -n.xy / max(n.z, .35), bend = (float2(vn(p.xy * 0.09), vn(p.yx * 0.09 + 31.7)) - 0.5) * 5; float s = 0;
    [loop] for (int i = 0; i < 9; i++) { const float a = i * 2.39996; const float2 o = float2(cos(a), sin(a)) * 5.4 * sqrt((i + 0.5) / 9) + bend; s += open_cells(p + float3(o, clamp(dot(o, k), -4, 4))); } return smoothstep(.08, .56, s / 9); }
/* three players: the fourth quarter of the screen has no picture of the level; nothing of ours belongs there. ev_eye.w: how many quarters */
bool nobody() { if (ev_eye.w < 2.5) return false; [loop] for (int i = 0; i < 12; i++) if (ev_t_depth.Load(int3(ev_rect.xy + ev_rect.zw * float2(.2 + .2 * (i & 3), .95 - .2 * (i >> 2)), 0)) < .99999) return false; return true; }
/* a drop that falls with the wind: did a roof stand in its way? */
float open_way(float3 p, float2 lean) { const float t = top_at(p.xy); if (p.z > t - 0.3) return 1; const float up = min(t - p.z, 30); return p.z + up > top_at(p.xy - lean * up) + 1 && up < 30 ? 1 : 0; }

/* a part of a car (the wheels, an axle under the big truck) with more of that car over it: it stays dry. Seen in the picture itself: straight up from here one comes behind something of a car, a few feet at the most */
float under_car(float3 p) {
    const float4 lim = float4(ev_rect.xy, ev_rect.xy + ev_rect.zw - 1); float s = 0; [loop] for (int i = 0; i < 7; i++) { const float3 w = p + float3(0, 0, 1.2 + i * (1.0 + i * 0.28)); if (mul(float4(w, 1), ev_clip).w < 0.5) break; const float3 q = ev_project(w); if (any(q.xy < lim.xy) || any(q.xy > lim.zw)) break; if (!ev_thing(ev_t_number.Load(int3(q.xy, 0)).g)) continue;
        const float a = ev_dist(q.z) - ev_dist(ev_t_depth.Load(int3(q.xy, 0))); s = max(s, smoothstep(0.35, 1.1, a) * (1 - smoothstep(13, 17, a))); } return s; }

float puddles(float3 w) { return smoothstep(0.515, 0.565, fbm(w.xy * 0.043 + 3.1, 3) + 0.05 * vn(w.xy * 0.8)); }
/* rings where drops fall: the slope of the water */
float2 rings(float2 p, float much) {
    float2 s = 0; for (int k = 0; k < 2; k++) { p = p * 1.27 + 17.1 * k; const float2 c = floor(p), f = frac(p) - 0.5;
        for (int j = 0; j < 4; j++) { const float2 o = float2(j & 1, j >> 1) * (f > 0 ? 1 : -1), h = h2(c + o + k * 31.0); const float n = floor(1.0 + 2.0 * h.x) * 1.0, a = frac(T * n * 1.0 + h.y); if (h1(c + o + 57.0 * k) > much) continue;
            const float2 v = f - o - (h - 0.5) * 0.7; const float r = length(v) + 1e-4, x = (r - a * 0.72) * 22; s += v / r * (cos(x) * exp(-x * x * 0.16)) * (1 - a) * (1 - a); } }
    return s; }

/* ---- the clouds: what stands in the sky and what the road mirrors ---- */
float3 clouds(float3 d, int n) {      /* n: how fine */
    const float up = max(d.z, 0.0); const float2 q = d.xy / (up + 0.13); const float2 go = WIND * T_SLOW * 0.00035;
    const float a = fbm(q * 0.55 - go, n), b = fbm(q * 1.5 + a * 2.1 - go * 1.7 + 3, n);
    const float dark = 0.72, light = 1.22, s = smoothstep(0.15, 0.80, a * 0.55 + b * 0.50);
    float3 c = SKY * lerp(dark, light, s); c = lerp(SKY * 1.05, c, smoothstep(0.0, 0.20, up));      /* towards the ground all of it is one grey */
    return c; }

/* A puddle gets a gloss under .2: Evil HD's own mirror leaves it out then (face_of in rsx_evil_ref.hlsl). It would show the level's ONE mirror picture there, taken somewhere in the map, its lamps four times as bright: pale blotches on the road with nothing over them. What a puddle mirrors is ps_mirror's. Wet stone stays under the gloss (.45) from which on it takes the ground for a clear coat */
/* ================ the wet world: before any lamp shines on it. What is wet is darker, smoother and mirrors: the title's own lamps and Evil HD's do the rest ================ */
RWTexture2D<float4> o_normal : register(u0); RWTexture2D<float4> o_spec : register(u1); RWTexture2D<float4> o_albedo : register(u2); RWTexture2D<float4> o_wet : register(u3);
[numthreads(8, 8, 1)] void cs_wet(uint3 id : SV_DispatchThreadID) {
    const int2 px = int2(id.xy) + int2(ev_rect.xy); float4 n4 = ev_t_normal.Load(int3(px, 0)), c4 = ev_t_spec.Load(int3(px, 0)), b4 = ev_t_albedo.Load(int3(px, 0)), o = 0; const float d = ev_t_depth.Load(int3(px, 0));
    if (d < 0.99999) {
        const float3 w = ev_world(px + 0.5, d); float3 n = ev_nrm(n4); const bool thing = ev_thing(ev_t_number.Load(int3(px, 0)).g); const float dist = length(w - ev_eye.xyz);
        float op = open_at(w + float3(n.xy * (AB1.z * 1.5 + 0.3), thing ? 1.5 : 0.3)); [branch] if (!thing && n.z > 0.35) op = open_soft(w + float3(0, 0, 0.3), n); [branch] if (thing && op > 0) op *= (1 - under_car(w)) * smoothstep(-0.55, -0.15, n.z); const float wet = op * WET;
        if (wet > 0.004) {
            const float up = smoothstep(0.35, 0.90, n.z); float3 a = ev_lin(b4.rgb); const float most = max(a.r, max(a.g, a.b)) + 1e-4, grass = smoothstep(0.03, 0.16, (a.g - max(a.r, a.b)) / most), earth = smoothstep(0.45, 0.80, 1 - min(a.r, min(a.g, a.b)) / most) * (1 - grass);
            const float stone = thing ? 0 : up * (1 - grass * 0.85) * (1 - earth * 0.80), flat_ = thing ? 0 : wet * smoothstep(0.90, 0.97, n.z) * (1 - grass * 0.9); float pud = 0; [branch] if (flat_ > 0.01) pud = flat_ * puddles(w);
            const float dark = thing ? 0.86 : lerp(0.72, 0.46, up) * lerp(1, 0.80, pud); a = pow(max(a, 1e-5), 1 + 0.12 * wet) * lerp(1, lerp(dark, 0.80, grass * 0.6), wet); b4.rgb = ev_srgb(a);
            const float gloss = thing ? max(c4.a, PAINT) : lerp(lerp(0.52, 0.74, stone), 1.0, pud), spec = thing ? 0.14 : lerp(lerp(0.07, 0.32, stone), 0.18, pud); c4.a = lerp(c4.a, max(c4.a, gloss), wet); if (!thing) c4.a = lerp(lerp(c4.a, min(c4.a, 0.45), wet * up), 0.19, smoothstep(0.1, 0.6, pud)); c4.rgb = lerp(c4.rgb, max(c4.rgb, spec), wet);
            const float foot = length(ev_world(px + float2(0.5, 1.5), d) - w) / max(dot(ev_eye.xyz - w, n) / dist, 0.02), seen = saturate(1.6 - foot * 7), seen2 = saturate(1.5 - foot * 2.6);      /* feet of ground in one pixel: what is finer than that is not drawn, it would only glitter */
            float2 r = 0, wave = 0; [branch] if (seen > 0 && n.z > 0.6 && !thing) r = rings(w.xy * 0.85, 0.75) * seen; [branch] if (pud > 0 && seen2 > 0) wave = (float2(vn(w.xy * 1.3 + WIND * T_SLOW * 0.0625), vn(w.yx * 1.3 - WIND.yx * T_SLOW * 0.0625 + 9)) - 0.5) * 0.020 * seen2;
            if (!thing) { n = normalize(lerp(n, float3(0, 0, 1), wet * max(up * 0.45, pud))); n.xy += (r * lerp(0.06, 0.26, pud) + wave * pud) * wet; n = normalize(n); }
            n4.rgb = n * 0.5 + 0.5; o = float4(wet, pud, thing ? up * 0.6 : stone, op); } }
    o_normal[px] = n4; o_spec[px] = c4; o_albedo[px] = b4; o_wet[px] = o; }

/* ================ the sky, behind the title's: clouds over it, blended (rgb x a, a) ================ */
float4 ps_sky(ev_v v) : SV_Target { if (ev_t_depth.Load(int3(v.pos.xy, 0)) < 0.99999 || nobody()) discard; const float3 d = normalize(ev_world(v.pos.xy, 0.9999) - ev_eye.xyz); const float k = 0.96 * smoothstep(-0.02, 0.05, d.z); float3 c = clouds(d, 5); return float4(c * k, k); }

/* ================ the mirror of the ground, with smoke and fire in it ================ */
float4 ps_small(ev_v v) : SV_Target { const float2 uv = v.pos.xy / (ev_size.xy / 16); float3 s = 0; for (int y = -2; y < 2; y++) for (int x = -2; x < 2; x++) s += min(ev_t_light.SampleLevel(ev_linear, uv + (float2(x, y) + 0.5) * 6 * ev_size.zw, 0).rgb, 3); return float4(s / 16, 1); }
float4 meet(float3 p, float3 r, float jit, out float2 last) {      /* what a ray from the ground meets on the screen; w = how sure; last: where it was seen last */
    last = ev_project(p).xy; float t0 = 0, t = 0.25 + 0.6 * jit; const float4 lim = float4(ev_rect.xy + 1, ev_rect.xy + ev_rect.zw - 2);
    [loop] for (int i = 0; i < 26; i++) {
        const float3 w = p + r * t; if (mul(float4(w, 1), ev_clip).w < 0.3) break;
        const float3 q = ev_project(w); if (any(q.xy < lim.xy) || any(q.xy > lim.zw)) { last = clamp(q.xy, lim.xy, lim.zw); break; } last = q.xy;
        const float a = ev_dist(q.z) - ev_dist(ev_t_depth.Load(int3(q.xy, 0)));
        if (a > 0 && a < (t - t0) * 1.6 + 0.6) {
            float lo = t0, hi = t; for (int k = 0; k < 4; k++) { const float m = 0.5 * (lo + hi); const float3 s = ev_project(p + r * m); if (ev_dist(s.z) > ev_dist(ev_t_depth.Load(int3(s.xy, 0)))) hi = m; else lo = m; }
            const float2 s = ev_project(p + r * hi).xy, e = saturate(min(s - lim.xy, lim.zw - s) / (ev_rect.zw * float2(0.07, 0.05)));
            return float4(min(ev_t_light.SampleLevel(ev_linear, s * ev_size.zw, 0).rgb, 5), e.x * e.y); }
        t0 = t; t = t * 1.27 + 0.10; }
    const float3 w = p + r * 300; if (mul(float4(w, 1), ev_clip).w > 1) { const float3 q = ev_project(w); if (all(q.xy > lim.xy) && all(q.xy < lim.zw) && ev_t_depth.Load(int3(q.xy, 0)) >= 0.99999) { const float2 e = saturate(min(q.xy - lim.xy, lim.zw - q.xy) / (ev_rect.zw * 0.06)); return float4(min(ev_t_light.SampleLevel(ev_linear, q.xy * ev_size.zw, 0).rgb, 5), e.x * e.y); } }      /* nothing met: the fire in front of the sky is on the screen all the same */
    return 0; }
/* x1: what cs_wet has found. rgb what comes back, a = 0 dry .. 1 stone .. 2 puddle */
float4 ps_mirror(ev_v v) : SV_Target {
    const float2 px = floor(v.pos.xy) * 2; const float4 k = ev_x1.Load(int3(px, 0)); if (k.x * k.z <= 0.01) return 0; const float d = ev_t_depth.Load(int3(px, 0)); if (d >= 0.99999) return 0;
    const float3 w = ev_world(px + 0.5, d), e = w - ev_eye.xyz, n = ev_nrm(ev_t_normal.Load(int3(px, 0))); const float dist = length(e); if (dist > 520) return 0; const float3 view = e / max(dist, 1e-4); const bool thing = ev_thing(ev_t_number.Load(int3(px, 0)).g);
    const float r1 = ev_noise(v.pos.xy + 17), r2 = ev_noise(v.pos.yx * 1.7 + 5); float3 m = lerp(n, float3(0, 0, 1), thing ? 0 : lerp(0.72, 0.35, k.y)); const float3 side = normalize(cross(view, float3(0, 0, 1))), fwd = cross(float3(0, 0, 1), side);
    m = normalize(m + (fwd * (r1 - 0.5) * 0.16 + side * (r2 - 0.5) * 0.03) * (thing ? 0.15 : 1 - k.y));      /* wet asphalt draws lights out towards the eye */
    float3 r = reflect(view, m); r.z = max(r.z, 0.02); r = normalize(r); float2 last; const float4 h = meet(w + float3(0, 0, 0.06 + dist * 0.003), r, ev_noise(v.pos.xy), last);
    const float3 over = clouds(r, 3), round_ = lerp(min(ev_x2.SampleLevel(ev_linear, last * ev_size.zw, 0).rgb, over), over, smoothstep(0.05, 0.34, r.z));      /* met nothing: high up there are the clouds, low down what stood around the place where the ray left the picture, never brighter than the clouds (else a fire would be there twice) */
    return float4(lerp(round_, h.rgb, h.w), 1 + k.y); }
/* x1: the mirror. Stone is made soft, more up and down than aside; a puddle stays nearly sharp. Two rounds: the second turns the other way and is smaller */
float4 soft(float2 pos, float turn, float much) {
    const int2 p = pos; const float4 c = ev_x1.Load(int3(p, 0)); if (c.a <= 0) return 0; const float k = max(2 - c.a, 0.08); const float d0 = ev_dist(ev_t_depth.Load(int3(p * 2, 0)));
    float4 s = float4(c.rgb, 1) * 0.6; const float2 size = max(float2(3.5, 14) * k * clamp(30 / d0, 0.35, 1.6), 1.2) * much * (ev_size.y / 1408);
    for (int i = 0; i < 12; i++) { const float a = turn + i * 2.39996, r = sqrt((i + 0.5) / 12); const int2 q = p + int2(round(float2(cos(a), sin(a)) * r * size)); const float4 t = ev_x1.Load(int3(q, 0)); if (t.a <= 0) continue; const float dq = ev_dist(ev_t_depth.Load(int3(q * 2, 0))); const float w = saturate(1 - abs(dq - d0) / (0.12 * d0 + 0.6)) * saturate(1.15 - abs(t.a - c.a)); s += float4(t.rgb, 1) * w; }
    return float4(s.rgb / s.a, c.a); }
float4 ps_soft(ev_v v) : SV_Target { return soft(v.pos.xy, ev_noise(v.pos.xy) * 6.2832, 1); }
float4 ps_soft2(ev_v v) : SV_Target { return soft(v.pos.xy, ev_noise(v.pos.yx + 31.7) * 6.2832, 0.6); }
/* all of it over the scene. x1 what is wet, x2 the mirror */
float4 ps_over(ev_v v) : SV_Target {
    const float2 px = v.pos.xy, uv = px * ev_size.zw; const float4 was = ev_t_light.Load(int3(px, 0)); const float d = ev_t_depth.Load(int3(px, 0)); if (d >= 0.99999) return was; float3 c = was.rgb; const float4 k = ev_x1.Load(int3(px, 0));
    const float clear_ = saturate(1 - ev_t_p.SampleLevel(ev_linear, uv * 0.5, 0).a);      /* how much of the ground is seen through smoke and fire */
    if (k.x <= 0.004) return was; const float by_day = smoothstep(0.04, 0.11, SKY.g);
    const float3 w = ev_world(px, d), e = w - ev_eye.xyz, n = ev_nrm(ev_t_normal.Load(int3(px, 0))); const float dist = length(e); const float3 view = e / max(dist, 1e-4); const bool thing = ev_thing(ev_t_number.Load(int3(px, 0)).g);
    if (k.x * k.z > 0.01 && dist < 520 && clear_ > 0.02) {
        const float2 bend = n.xy * float2(1, -1) * (0.045 * k.y + 0.012) * saturate(16 / dist + 0.12); float4 r = ev_x2.SampleLevel(ev_linear, uv + bend, 0); if (r.a < 0.9) r = ev_x2.SampleLevel(ev_linear, uv, 0);
        if (r.a > 0.5) { const float cosv = saturate(-dot(view, lerp(n, float3(0, 0, 1), 0.5))), fr = 0.04 + 0.96 * pow(1 - cosv, thing ? 5.0 : 3.7), much = thing ? 0.55 : lerp(0.62, 1, k.y); const float f = saturate(fr * much * k.x * k.z * (1 - smoothstep(380, 520, dist))) * clear_; c = c * (1 - f) + r.rgb / max(min(r.a, 1), 0.5) * f; } }
    if (thing) c += pow(1 - saturate(-dot(n, view)), lerp(4, 6, by_day)) * smoothstep(-0.3, 0.6, n.z) * SKY * lerp(1.1, 0.30, by_day) * k.x * clear_ * saturate(1.3 - dist / 900);      /* wet metal: the grey sky on every edge of a car, so one sees it in the dark. By day the sky is bright and nobody needs it: only a thin rim is left, or all the paint goes white */
    if (thing && n.z > 0.5 && dist < 90) { const float2 q = w.xy * 9.0; const float t = T * 15, h = h1(floor(q) + floor(t) * 7.0); const float2 z = frac(q) - 0.5; const float l = length(z); c += step(0.972, h) * (smoothstep(0.22, 0.02, l) + 0.5 * exp(-(l - 0.36) * (l - 0.36) * 260)) * (SKY * 0.75 + AMB * 0.25) * k.x * saturate(1.2 - dist / 60); }      /* drops that burst on a car */
    return float4(c, was.a); }

/* ================ the falling rain. Behind the upscaler, into the picture of the finished size: nothing smears it, and it is as fine as the screen ================
 * 12-30, the owner after 1.1.8: "still way too heavy". At speed every streak lay flat and pointed at the middle: a tunnel of long white lines over road and enemies. So of the car's own way only DRIVE counts in a streak (the drops themselves
 * stay where they are in the world): the rain falls, also at full turbo. And no streak is longer than LONGEST, none hangs right in front of the eye. */
#define DRIVE   0.25
#define LONGEST 110                      /* points of a picture 1440 high */
struct dv { float4 pos : SV_Position; float4 c : COLOR0; float4 q : TEXCOORD0; };      /* c: light and how much; q: across, along (-1 .. 1, 0 .. 1), feet along the view, kind */
float3 light_at(float3 p, float3 view, float2 uv, uint most) {      /* what a drop gathers: the sky, what glows on the screen near it, the lamps around it. It bends light: lamps behind it are the brightest */
    float3 c = SKY * 0.9 + AMB * 0.10 + ev_x1.SampleLevel(ev_linear, uv, 0).rgb * 0.42; const uint n = min((uint)ev_nlamp.x, most);
    [loop] for (uint i = 0; i < n; i++) { float3 to; const float3 l = ev_lamp_light(i, p, to); const float k = saturate(dot(view, to)); c += min(l, 6) * (0.05 + 0.40 * k * k * k * k); }
    return c; }
dv vs_drop(uint v : SV_VertexID, uint i : SV_InstanceID) {
    dv o; o.pos = float4(0, 0, -1, 1); o.c = 0; o.q = 0; const float4 h = h4(i + (uint)SEED * 65536u), k = h4(i * 3u + 77u + (uint)SEED * 131072u); const float loop_ = 64;
    float3 vel = float3(WIND * (0.85 + 0.3 * k.x), -FALL * (0.82 + 0.36 * k.y)); vel = round(vel * loop_ / SIDE) * SIDE / loop_;      /* after 64 seconds every drop is where it began */
    const float3 fwd = float3(ev_view._m01, ev_view._m11, ev_view._m21), mid = ev_eye.xyz + fwd * SIDE * 0.36; const float3 f = frac((h.xyz * SIDE + vel * T - mid) / SIDE) - 0.5, rel = f * SIDE + (mid - ev_eye.xyz), p = ev_eye.xyz + rel; const float dist = length(rel);
    const float4 a = mul(float4(p, 1), ev_clip), b = mul(float4(p - vel * DT, 1), ev_clip_last) + (1 - DRIVE) * (a - mul(float4(p, 1), ev_clip_last)); if (a.w < 0.6 || b.w < 0.6) return o;
    const float3 edge = abs(f); float much = saturate((0.5 - max(edge.x, max(edge.y, edge.z))) * 9) * (SIDE < 60 ? smoothstep(5, 12, dist) : smoothstep(SIDE * 0.10, SIDE * 0.24, dist)); if (much <= 0) return o;
    if (open_way(p, WIND / FALL) <= 0) return o;
    const float2 half_ = ev_rect.zw * 0.5 * OUT.xy, sa = a.xy / a.w * float2(1, -1) * half_, sb = b.xy / b.w * float2(1, -1) * half_; float2 way = (sa - sb) * SHUT; float len = length(way); const float2 dir = len > 0.01 ? way / len : float2(0, 1); const float px = ev_rect.w * OUT.y / 1440, longest = LONGEST * px; float thin = 1; if (len > longest) { thin = longest / len; len = longest; }
    const float focal = half_.y * abs(ev_clip._m21 * ev_view._m22 + ev_clip._m01 * ev_view._m02 + ev_clip._m11 * ev_view._m12), wide = WIDE * (0.6 + 0.8 * k.z * k.z) * focal / a.w, w = max(wide, 0.55 * max(px, 0.7)); thin *= min(1, wide / w + 0.08) * lerp(0.55, 1, k.w); const float2 side = float2(-dir.y, dir.x);
    const float x = v & 1 ? 1 : -1, y = v >> 1 ? 1 : 0; const float2 s = sa - dir * (y * (len + 2 * w) - w) + side * x * (w + 0.5); o.pos = float4(s / half_ * float2(1, -1) * a.w, 0.5 * a.w, a.w);
    const float2 uv = (ev_rect.xy + (a.xy / a.w * float2(0.5, -0.5) + 0.5) * ev_rect.zw) * ev_size.zw; o.c = float4(light_at(p, rel / dist, saturate(uv), SIDE < 200 ? 24 : 0), much * thin * BRIGHT); o.q = float4(x * (w + 0.5) / w, y, a.w, w); return o; }
float4 ps_drop(dv i) : SV_Target {
    const float far_ = ev_dist(ev_t_depth.Load(int3(i.pos.xy / OUT.xy, 0))); const float k = saturate((far_ - i.q.z) / (0.15 + 0.02 * i.q.z) + 0.5); if (k <= 0) discard;
    const float across = saturate((1 + 0.5 / i.q.w - abs(i.q.x)) * i.q.w), y = i.q.y, along = smoothstep(0, 0.10, y) * (1 - y) * (1.25 - 0.25 * y); const float a = across * along * i.c.a * k; return float4(i.c.rgb * a * lerp(2.1, 1.25, smoothstep(0.05, 0.15, SKY.g)), a * 0.45); }

/* ================ where it hits the ground: a little crown of water, one for every cell of the ground around the eye, each time at another place ================ */
dv vs_splash(uint v : SV_VertexID, uint i : SV_InstanceID) {
    dv o; o.pos = float4(0, 0, -1, 1); o.c = 0; o.q = 0; const uint row = (uint)OUT.z; const float cell = OUT.w; const float3 fwd3 = float3(ev_view._m01, ev_view._m11, ev_view._m21); const float2 fwd = normalize(fwd3.xy + 1e-4), mid = ev_eye.xy + fwd * row * cell * 0.42;
    const float2 id = floor(mid / cell) + float2(i % row, i / row) - row * 0.5; const float2 h = h2(id + 0.5); const float rate = 4, t = T * rate + h.x, n = floor(t), age = frac(t); const float2 at = h2(id * 1.7 + fmod(n, 256.0) * 3.1);
    float3 p = float3((id + at) * cell, 0); const float dist2 = length(p.xy - ev_eye.xy); const float reach = row * cell * 0.5; if (dist2 > reach * 1.8) return o; const float z = top_at(p.xy); if (z < -1e5) return o; p.z = z;
    float4 a = mul(float4(p, 1), ev_clip); if (a.w < 1.5) return o; float2 px = ev_rect.xy + (a.xy / a.w * float2(0.5, -0.5) + 0.5) * ev_rect.zw; if (any(px < ev_rect.xy + 1) || any(px > ev_rect.xy + ev_rect.zw - 2)) return o;
    const float d = ev_t_depth.Load(int3(px, 0)); if (d >= 0.99999) return o; const float3 g = ev_world(px, d); if (abs(g.z - p.z) > 1.0 + AB1.z * 0.5 || length(g.xy - p.xy) > 1.5 + dist2 * 0.06) return o; const float wet = ev_x2.Load(int3(px, 0)).x; if (wet < 0.3 || ev_nrm(ev_t_normal.Load(int3(px, 0))).z < 0.6) return o; p = g;      /* onto the ground as it is drawn */
    const float dist = length(p - ev_eye.xyz), size = lerp(0.12, 0.34, h.y * h.y) * (0.45 + 0.75 * sqrt(age)); a = mul(float4(p, 1), ev_clip); const float2 half_ = ev_rect.zw * 0.5 * OUT.xy; const float focal = half_.y * abs(ev_clip._m21 * ev_view._m22 + ev_clip._m01 * ev_view._m02 + ev_clip._m11 * ev_view._m12), s = size * focal / a.w; if (s < 0.8) return o;
    const float x = v & 1 ? 1 : -1, y = v >> 1 ? 1 : 0; const float2 q = a.xy / a.w * float2(1, -1) * half_ + float2(x * s, (0.35 - y * 1.55) * s); o.pos = float4(q / half_ * float2(1, -1) * a.w, 0.5 * a.w, a.w);
    o.c = float4(light_at(p + float3(0, 0, 0.3), (p - ev_eye.xyz) / dist, saturate(px * ev_size.zw), 24), BRIGHT * (1 - smoothstep(reach * 1.1, reach * 1.8, dist2))); o.q = float4(x, y * 1.55 - 0.35, a.w, age + 4 * floor(h.y * 16)); return o; }
float4 ps_splash(dv i) : SV_Target {
    const float far_ = ev_dist(ev_t_depth.Load(int3(i.pos.xy / OUT.xy, 0))); if (far_ < i.q.z - 0.5) discard; const float age = frac(i.q.w), seed = floor(i.q.w / 4); const float x = i.q.x, y = i.q.y;
    float s = 0; const float2 r = float2(x, y * 2.9); const float ring = length(r) - (0.25 + 0.65 * age); s += exp(-ring * ring * 160) * (1 - age) * 0.35;      /* the ring on the water */
    [unroll] for (int k = 0; k < 6; k++) { const float2 j = h2(float2(seed * 1.7 + 3, k * 2.3 + seed)); const float a = (j.x - 0.5) * 1.9, up = lerp(0.9, 2.6, j.y); const float2 c = float2(a * age * 0.9, up * age - 2.0 * age * age); const float2 way = float2(a * 0.9, up - 4.0 * age), e = float2(x, y) - c; const float2 n = normalize(way); const float l = dot(e, n), q = dot(e, float2(-n.y, n.x)); const float big = lerp(0.040, 0.075, j.x * j.x + 0.2 * (k == 0)); s += smoothstep(big, big * 0.2, length(float2(q, l * 0.62))) * (1 - age) * 0.85; }      /* what jumps up */
    s += exp(-(x * x * 9 + (y - 0.12) * (y - 0.12) * 34)) * saturate(1 - age * 2.4) * 0.65; const float a = saturate(s) * i.c.a; return float4(i.c.rgb * a * lerp(1.9, 1.2, smoothstep(0.05, 0.15, SKY.g)), a * 0.35); }
