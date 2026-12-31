// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_evil_shadows_hlsl.h: the shaders of rsx_evil_shadows.h. */
#ifndef RSX_EVIL_SHADOWS_HLSL_H
#define RSX_EVIL_SHADOWS_HLSL_H
/* The sun. In: the title's four near shadow maps, its depth, normals. cs_look: how much of the sun's disc is seen, 0..1, with a pattern of 4x4 pixels; cs_calm: the mean over that pattern,
 * so that nothing of it is left, and back into the title's own target (D.a).
 *   hard at the foot, soft further away: first what stands in the way is looked for in as wide a circle as the disc of the sun can matter (the blocker's distance), then the edge is as wide as
 *   distance times the disc's size. Along a surface the depth to compare with follows the surface (gx, gy), so a wide circle does not darken the ground itself.
 *   what the map cannot show (its texels are 1/20 to 3 feet) comes out of the depth picture: a short way towards the sun, as long as a few texels of the map. */
static const char g_evs_sun[] =
"#define SIZE 1472.0\n"
"#define TILE 736.0\n"
"RWTexture2D<float> out_mask : register(u0);\n"
"RWTexture2D<float4> out_d : register(u0);\n"
"float3 rel_of(int2 px, out float dist) {\n"      /* from the eye, exact far from the world's middle too */
"  dist = ev_dist(ev_t_depth.Load(int3(px, 0))); const float2 n = ev_ndc(px + .5); return (n.x * ev_u[0].xyz + n.y * ev_u[1].xyz + ev_u[2].xyz) * dist; }\n"
"static const float2 disc[16] = { float2(.0977,-.1475), float2(-.3015,.0532), float2(.3386,.2085), float2(-.0922,-.4585), float2(-.2785,.4530), float2(.5762,-.1290), float2(-.5880,-.2494), float2(.2614,.6328),\n"
"  float2(.2722,-.6766), float2(-.7117,.3135), float2(.7907,.2276), float2(-.4405,-.7296), float2(-.1764,.8777), float2(.7373,-.5715), float2(-.9426,-.0596), float2(.6533,.7393) };\n"
"float map(float2 t) { return ev_t_shadow.SampleLevel(ev_point, t / SIZE, 0); }\n"
"float less_(float2 t, float z) { return ev_t_shadow.SampleCmpLevelZero(ev_less, t / SIZE, z); }\n"
"float see(int i, float3 rel, float3 n, float2 turn, out float reach) {\n"
"  const float3 cu = float3(ev_cas[i][0].x, ev_cas[i][1].x, ev_cas[i][2].x), cv = float3(ev_cas[i][0].y, ev_cas[i][1].y, ev_cas[i][2].y), cz = float3(ev_cas[i][0].z, ev_cas[i][1].z, ev_cas[i][2].z);\n"
"  const float ku = length(cu), kv = length(cv), kz = length(cz), fine = SIZE / ev_u[3].x;\n"      /* texels of the title's map a foot; depth a foot; fine: the title's texels for one of the card's */
"  const float3 nl = float3(dot(n, cu) / ku, dot(n, cv) / kv, dot(n, cz) / kz); reach = 4 * fine / ku; const float back = ev_u[4].z * kz * (fine / ku) * (i == 3 ? 2.6 : i == 2 ? 1.4 : 1);\n"
"  const float2 slope = clamp(-nl.xy / (abs(nl.z) < .05 ? (nl.z < 0 ? -.05 : .05) : nl.z), -6, 6);\n"      /* feet deeper a foot along u, v */
"  const float3 p = rel + n * (fine / ku) * .75; const float3 t = float3(dot(p, cu) + ev_cas[i][3].x, dot(p, cv) + ev_cas[i][3].y, dot(p, cz) + ev_cas[i][3].z);\n"
"  const float2 lo = floor(t.xy / TILE) * TILE + fine, hi = lo + TILE - 2 * fine;\n"
"  const float wide = min(ev_u[3].y * ev_u[3].z * ku, ev_u[4].x * TILE * .01), least = fine * ev_u[4].y;\n"      /* the widest circle, texels */
"  float sum = 0, cnt = 0; [unroll] for (int b = 0; b < 16; b += 2) { const float2 o = float2(disc[b].x * turn.x - disc[b].y * turn.y, disc[b].x * turn.y + disc[b].y * turn.x) * max(wide, 2 * least);\n"
"    const float want = t.z + dot(slope, o / ku) * kz - back, z = map(clamp(t.xy + o, lo, hi)); if (z < want) { sum += want - z; cnt += 1; } }\n"
"  if (cnt == 0) return 1; if (cnt == 8) return 0;\n"      /* the circle that was searched is never smaller than the one that is filtered */
"  const float away = sum / cnt / kz, r = clamp(away * ev_u[3].y * ku, least, max(wide, least)); float s = 0;\n"      /* feet from what stands in the way */
"  [unroll] for (int k = 0; k < 16; k++) { const float2 o = float2(disc[k].x * turn.x - disc[k].y * turn.y, disc[k].x * turn.y + disc[k].y * turn.x) * r;\n"
"    s += less_(clamp(t.xy + o, lo, hi), t.z + dot(slope, o / ku) * kz - back); }\n"
"  return s / 16; }\n"
"[numthreads(8, 8, 1)] void cs_look(uint3 id : SV_DispatchThreadID) {\n"
"  const int2 px = int2(id.xy) + int2(ev_rect.xy); const float d = ev_t_depth.Load(int3(px, 0)); if (d > .99998) { out_mask[px] = 1; return; }\n"
"  float z, a; const float3 rel = rel_of(px, z); const float3 r1 = rel_of(px + int2(1, 0), a) - rel, r2 = rel - rel_of(px - int2(1, 0), a), d1 = rel_of(px + int2(0, 1), a) - rel, d2 = rel - rel_of(px - int2(0, 1), a);\n"
"  const float3 ex = dot(r1, r1) < dot(r2, r2) ? r1 : r2, ey = dot(d1, d1) < dot(d2, d2) ? d1 : d2; float3 n = cross(ex, ey); n *= rsqrt(max(dot(n, n), 1e-20)); if (dot(n, rel) > 0) n = -n;\n"
"  int i = 0; while (i < 4 && (ev_cas[i][3].w == 0 || z > ev_casr[i].w)) i++; if (i == 4) { out_mask[px] = 1; return; }\n"
"  const uint2 q = uint2(px) & 3; static const float bayer[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 }; const float an = (bayer[q.y * 4 + q.x] + .5) / 16; float2 turn; sincos(an * 6.2832, turn.y, turn.x);\n"
"  float reach, reach2; float s = see(i, rel, n, turn, reach); if (i < 3 && z > ev_casr[i].z && ev_cas[i + 1][3].w != 0) s = lerp(s, see(i + 1, rel, n, turn, reach2), saturate((z - ev_casr[i].z) / (ev_casr[i].w - ev_casr[i].z)));\n"
"  if (s > 0 && ev_u[5].x > 0 && z < 500) {\n"      /* the short way through the depth picture */
"    const float len = clamp(min(reach, 3.5), ev_u[5].x, z * .06); const float3 step_ = -ev_sun.xyz * len / 10, from = rel + n * (z * .0008 + .01); const float thick = max(len * .35, ev_u[5].y); float hit = 0;\n"
"    [loop] for (int k = 0; k < 10; k++) { const float3 p = from + step_ * (k + an); const float4 c = mul(float4(p + ev_eye.xyz, 1), ev_clip); if (c.w < .5) break; const float2 at = ev_rect.xy + float2(c.x / c.w * .5 + .5, .5 - c.y / c.w * .5) * ev_rect.zw;\n"
"      if (any(at < ev_rect.xy) || any(at >= ev_rect.xy + ev_rect.zw)) break; const float zs = ev_dist(ev_t_depth.Load(int3(at, 0))), in_ = c.w - zs; if (in_ > z * .0006 + .004 && in_ < thick) { hit = 1 - smoothstep(.6, 1, (k + an) / 10); break; } }\n"
"    s = min(s, 1 - hit * ev_u[5].z * saturate((500 - z) / 150)); }\n"
"  out_mask[px] = s; }\n"
"[numthreads(8, 8, 1)] void cs_keep(uint3 id : SV_DispatchThreadID) { const int2 px = int2(id.xy) + int2(ev_rect.xy); out_mask[px] = ev_t_normal.Load(int3(px, 0)).a; }\n"      /* at EV_GBUF: the relief's own small shadow stands there alone, before the title takes its shadows away from it */
"[numthreads(8, 8, 1)] void cs_calm(uint3 id : SV_DispatchThreadID) {\n"
"  const int2 px = int2(id.xy) + int2(ev_rect.xy); float4 D = ev_t_normal.Load(int3(px, 0)); const float d = ev_t_depth.Load(int3(px, 0)); if (d > .99998) { out_d[px] = D; return; }\n"
"  const float z = ev_dist(d); float s = 0, w = 0; const float dx = ev_dist(ev_t_depth.Load(int3(px + int2(1, 0), 0))) - z, ex = z - ev_dist(ev_t_depth.Load(int3(px - int2(1, 0), 0))), dy = ev_dist(ev_t_depth.Load(int3(px + int2(0, 1), 0))) - z, ey = z - ev_dist(ev_t_depth.Load(int3(px - int2(0, 1), 0)));\n"
"  const float gx = abs(dx) < abs(ex) ? dx : ex, gy = abs(dy) < abs(ey) ? dy : ey, tol = z * .003 + .02 + abs(gx) + abs(gy);\n"
"  float full = ev_x0.Load(int3(px, 0)).x; const float2 base = float2(px) - 1; float lo = 1, hi = 0; float4 m[4]; [unroll] for (int c = 0; c < 4; c++) { m[c] = ev_x0.GatherRed(ev_point, (base + float2(c & 1, c >> 1) * 2 ) * ev_size.zw); const float4 v = m[c]; lo = min(lo, min(min(v.x, v.y), min(v.z, v.w))); hi = max(hi, max(max(v.x, v.y), max(v.z, v.w))); }\n"
"  if (hi - lo > .004) { [loop] for (int y = -2; y < 2; y++) [loop] for (int x = -2; x < 2; x++) { const int2 q = clamp(px + int2(x, y), int2(ev_rect.xy), int2(ev_rect.xy + ev_rect.zw) - 1); const float e = abs(ev_dist(ev_t_depth.Load(int3(q, 0))) - z - gx * x - gy * y); if (e < tol) { s += ev_x0.Load(int3(q, 0)).x; w += 1; } } full = w > 0 ? s / w : full; }\n"
"  int l = 3; while (l >= 0 && ev_cas[l][3].w == 0) l--; if (l < 0) { out_d[px] = D; return; }\n"
"  if (ev_u[3].w > 0) full *= ev_x1.Load(int3(px, 0)).x; D.a = lerp(full, saturate((D.a - .08) / .66), saturate((z - ev_casr[l].z) / max(ev_casr[l].w - ev_casr[l].z, 1))); out_d[px] = D; }\n";

/* The lights of the cars at night: two lamps a car, what they shine on (the title's own surface colours, normals and gloss) and what stands in their way (ev_x0: a map for each car), and the
 * lamps themselves where one looks into them. ev_u: [0..2] from the picture to feet from the eye, w = 1 / half the width, height of a map a foot away, range | [3] feet between which a map is there, a texel, the lamp's size
 * [4 + 3i] middle of the two lamps from the eye, half the way between them | to the right, place in the map (-1: none) | forward, how bright */
static const char g_evs_beam[] =
"RWTexture2D<float4> out_l : register(u0);\n"
"static const float2 disc[12] = { float2(.1021,-.1770), float2(-.3480,.0616), float2(.3908,.2407), float2(-.1064,-.5291), float2(-.3214,.5227), float2(.6649,-.1489), float2(-.6785,-.2878), float2(.3016,.7302), float2(.3141,-.7807), float2(-.8212,.3617), float2(.9124,.2626), float2(-.5083,-.8419) };\n"
"float cookie(float2 a) {      /* a lamp's picture: a wide, low band with a hot middle, dark above the horizon */\n"
"  const float2 c = float2(a.x, a.y + .035); const float hot = exp(-dot(c * float2(4.2, 13), c * float2(4.2, 13))), wide = exp(-c.x * c.x * 3.2) * (c.y > 0 ? exp(-c.y * c.y * 160) : exp(-c.y * c.y * 9)); return hot * 2.4 + wide * .3; }\n"
"float open_(float3 l) {      /* how much of a lamp is seen: it sits in something (that is at most 3 feet behind it), and nothing stands before it */\n"
"  const float4 c = mul(float4(l + ev_eye.xyz, 1), ev_clip); if (c.w < 1) return 0; const float2 at = ev_rect.xy + float2(c.x / c.w * .5 + .5, .5 - c.y / c.w * .5) * ev_rect.zw; const float r = .3 * ev_rect.w / c.w; float s = 0;\n"
"  [unroll] for (int k = 0; k < 12; k++) { const int2 q = int2(at + disc[k] * r); const float e = all(q >= int2(ev_rect.xy)) && all(q < int2(ev_rect.xy + ev_rect.zw)) ? ev_dist(ev_t_depth.Load(int3(q, 0))) - c.w : 9; s += saturate((e + 1.4) * 4) * saturate((3 - e) * 2); } return saturate(s / 9); }\n"
"[numthreads(8, 8, 1)] void cs_beam(uint3 id : SV_DispatchThreadID) {\n"
"  const int2 px = int2(id.xy) + int2(ev_rect.xy); float4 light = ev_t_light.Load(int3(px, 0)); const float d = ev_t_depth.Load(int3(px, 0)), z = ev_dist(d); const float2 nd = ev_ndc(px + .5);\n"
"  const float3 ray = nd.x * ev_u[0].xyz + nd.y * ev_u[1].xyz + ev_u[2].xyz, p = ray * z, eye = -normalize(ray); const float range = ev_u[2].w; float3 add = 0; float3 n = 0, alb = 0, spc = 0; float gl = 0; bool have = false;\n"
"  const float an = ev_noise(px) * 6.2832; float2 t; sincos(an, t.y, t.x);\n"
"  [loop] for (int i = 0; i < 4; i++) { const float4 c = ev_u[4 + i * 3], r = ev_u[5 + i * 3], f = ev_u[6 + i * 3]; if (f.w <= 0) break; const float3 up = cross(r.xyz, f.xyz), v = p - c.xyz; const float w = dot(v, f.xyz), vx = dot(v, r.xyz), vy = dot(v, up);\n"
"    [branch] if (d < .99999 && w > .3 && w < range && abs(vx) < w * 1.3 + c.w + 1 && abs(vy) < w * .8 + 1) { const float below = 1 - smoothstep(6 + w * .10, 11 + w * .18, -vy);      /* through a grating it shines on the bars and not on the street far below */\n"
"      if (!have) { have = true; n = ev_nrm(ev_t_normal.Load(int3(px, 0))); alb = ev_lin(ev_t_albedo.Load(int3(px, 0)).rgb) * .5; const float4 s = ev_t_spec.Load(int3(px, 0)); spc = s.rgb * .5; gl = ev_gloss(s.a); }\n"
"      float2 k = float2(cookie(float2(vx + c.w, vy) / w), cookie(float2(vx - c.w, vy) / w)); if (max(k.x, k.y) * below > .004) {\n"
"        float s = 1; if (r.w >= 0 && w > ev_u[3].x) {\n"      /* what is in the way */
"          const float2 e = float2(vx, vy) / w, tile = float2(frac(r.w * .5) >= .5 ? .5 : 0, r.w >= 2 ? .5 : 0); if (abs(e.x) * ev_u[0].w < .98 && abs(e.y) * ev_u[1].w < .98) { const float near_ = ev_u[3].x, q = range / (range - near_), tx = ev_u[3].z; float sum = 0, cnt = 0;\n"
"            const float nl0 = max(abs(dot(n, normalize(v))), .08), bias = w * tx * 2.5 / ev_u[0].w / nl0 + .05; const float2 wide = max(ev_u[3].w / w * 1.0, 2 * tx) * float2(ev_u[0].w, ev_u[1].w) * .5; const float2 at = float2(.5 + .5 * e.x * ev_u[0].w, .5 - .5 * e.y * ev_u[1].w) * .5; const float ref = q * (1 - near_ / max(w - bias, near_));\n"
"            [unroll] for (int b = 0; b < 12; b += 2) { const float2 o = float2(disc[b].x * t.x - disc[b].y * t.y, disc[b].x * t.y + disc[b].y * t.x) * wide * 2; const float m = ev_x0.SampleLevel(ev_point, tile + clamp(at + o * .5, tx, .5 - tx), 0).x; if (m < ref) { sum += near_ / max(1 - m / q, 1e-5); cnt++; } }\n"
"            if (cnt == 6) s = 0; else if (cnt > 0) { const float wb = sum / cnt; const float2 rad = clamp(ev_u[3].w * (w - wb) / (wb * w) * float2(ev_u[0].w, ev_u[1].w) * .5, tx * 1.2, wide * 2); s = 0; [unroll] for (int g = 0; g < 8; g++) { const float2 q = disc[g + (g + 1) / 2], o = float2(q.x * t.x - q.y * t.y, q.x * t.y + q.y * t.x) * rad; s += ev_x0.SampleCmpLevelZero(ev_less, tile + clamp(at + o * .5, tx, .5 - tx), ref); } s /= 8; } } }\n"
"        if (s > 0) { const float fall = f.w * s * below / (1 + w * w * ev_u[3].y) * saturate((range - w) / (range * .35)); [unroll] for (int l = 0; l < 2; l++) { const float3 to = normalize(c.xyz + r.xyz * (l ? c.w : -c.w) - p); const float nl = saturate(dot(n, to)), hl = saturate(dot(n, normalize(to + eye)));\n"
"          const float e = fall * (l ? k.y : k.x); const float3 hi = spc * (e * pow(hl, gl) * (gl + 2) * .08 * saturate(nl * 8)); add += e * alb * nl / (nl + .22) * 1.22 + hi / (1 + max(hi.r, max(hi.g, hi.b)) / .8);      /* a highlight has a limit: bright metal keeps its colour */ } } } }\n"
"    const float face = dot(eye, f.xyz); if (face > 0) [unroll] for (int m = 0; m < 2; m++) { const float3 l = c.xyz + r.xyz * (m ? c.w : -c.w); const float along = dot(l, -eye); if (along > 1 && along < z * length(ray) + 1.4) { const float q = length(l + eye * along); [branch] if (q < 4) add += open_(l) * f.w * face * face * (exp(-q * q * 16) * 1.6 + exp(-q * q * 2.2) * .22 + .03 * saturate(1 - q / 4) / (1 + q * q * 3)) * saturate(1.5 - along / 400); } }\n"      /* into the lamp */
"  }\n"
"  out_l[px] = float4(light.rgb + add * float3(1, .80, .55), light.a); }\n";

/* A lamp of the title with a shadow: the title's own program, and what it brings is taken times evs_seen_().
 * Six pictures (cube faces, a little wider than a quarter turn) lie side by side in the map. */
static const char g_evs_lamp_head[] =
"Texture2D<float> evs_map : register(t32); Texture2D<float> evs_depth : register(t33);\n"
"SamplerComparisonState evs_less : register(s14); SamplerState evs_point : register(s15);\n"
"cbuffer evs_numbers : register(b5) { float4 evs_ax, evs_ay, evs_aw, evs_rect, evs_nf, evs_pos, evs_at, evs_at2; };\n"
"static const float2 evs_disc[12] = { float2(.1021,-.1770), float2(-.3480,.0616), float2(.3908,.2407), float2(-.1064,-.5291), float2(-.3214,.5227), float2(.6649,-.1489), float2(-.6785,-.2878), float2(.3016,.7302), float2(.3141,-.7807), float2(-.8212,.3617), float2(.9124,.2626), float2(-.5083,-.8419) };\n"
"float3 evs_rel(float2 px, float d) { const float w = evs_nf.x * evs_nf.y / (evs_nf.y - (evs_nf.y - evs_nf.x) * d); const float2 n = float2((px.x - evs_rect.x) / evs_rect.z * 2 - 1, 1 - (px.y - evs_rect.y) / evs_rect.w * 2); return (n.x * evs_ax.xyz + n.y * evs_ay.xyz + evs_aw.xyz) * w; }\n"
"float evs_z(float w) { return evs_at2.y * (1 - evs_pos.w / max(w, evs_pos.w)); }\n"
"float evs_seen_(float3 p, float3 n, float2 px) {\n"      /* p from the lamp */
"  const float3 a = abs(p); const int m = a.x >= a.y && a.x >= a.z ? 0 : a.y >= a.z ? 1 : 2; const float3 q = m == 0 ? p.yzx : m == 1 ? p.zxy : p, nn = m == 0 ? n.yzx : m == 1 ? n.zxy : n; const float s = q.z < 0 ? -1 : 1, w = max(a[m], 1e-3), k = evs_at2.x, size = evs_at.z;\n"
"  if (w <= evs_pos.w) return 1; const float2 c = q.xy / w; const float2 at = evs_at.xy + float2(s < 0 ? m + 3 : m, 0) * size; const float half_ = size * .5 * k;\n"
"  const float an = frac(52.9829189 * frac(dot(floor(px), float2(.06711056, .00583715)))) * 6.2832; float2 t; sincos(an, t.y, t.x); const float np = dot(nn, float3(q.xy, q.z)), texel = 1 / half_;\n"
"  const float wide = clamp(evs_nf.w / w * .5, 1.5 * texel, .10); float sum = 0, cnt = 0;\n"
"  [unroll] for (int b = 0; b < 12; b += 1) { const float2 o = float2(evs_disc[b].x * t.x - evs_disc[b].y * t.y, evs_disc[b].x * t.y + evs_disc[b].y * t.x) * wide, e = c + o; const float den = dot(nn, float3(e, s)), we = clamp(np / (abs(den) < 1e-4 ? 1e-4 : den), w * .75, w * 1.3) - w * texel * 2 - .03;\n"
"    const float z = evs_map.SampleLevel(evs_point, (at + clamp(float2(.5 + .5 * k * e.x, .5 - .5 * k * e.y) * size, 1, size - 1)) * float2(evs_at.w, evs_at2.w), 0), wb = evs_pos.w / max(1 - z / evs_at2.y, 1e-5); if (wb < we) { sum += wb; cnt += 1; } }\n"
"  if (cnt == 0) return 1; const float wb = sum / cnt, r = clamp(evs_nf.w * (w - wb) / (wb * w) * .5, 1.0 * texel, wide); float v = 0;\n"
"  [unroll] for (int g = 0; g < 12; g++) { const float2 o = float2(evs_disc[g].x * t.x - evs_disc[g].y * t.y, evs_disc[g].x * t.y + evs_disc[g].y * t.x) * r, e = c + o; const float den = dot(nn, float3(e, s)), we = clamp(np / (abs(den) < 1e-4 ? 1e-4 : den), w * .75, w * 1.3) - w * texel * 1.5 - .03;\n"
"    v += evs_map.SampleCmpLevelZero(evs_less, (at + clamp(float2(.5 + .5 * k * e.x, .5 - .5 * k * e.y) * size, 1, size - 1)) * float2(evs_at.w, evs_at2.w), evs_z(we)); }\n"
"  return v / 12; }\n";
/* put in front of the program's last lines */
static const char g_evs_lamp_call[] =
"    float evs_v;\n"
"    {\n#define EVS_D(x_, y_) evs_depth.Load(int3(evs_px + int2(x_, y_), 0))\n"
"      const float2 pc = evs_px + .5; const float3 p = evs_rel(pc, EVS_D(0, 0)), r1 = evs_rel(pc + float2(1, 0), EVS_D(1, 0)) - p, r2 = p - evs_rel(pc - float2(1, 0), EVS_D(-1, 0)), d1 = evs_rel(pc + float2(0, 1), EVS_D(0, 1)) - p, d2 = p - evs_rel(pc - float2(0, 1), EVS_D(0, -1));\n"
"      float3 n = cross(dot(r1, r1) < dot(r2, r2) ? r1 : r2, dot(d1, d1) < dot(d2, d2) ? d1 : d2); n *= rsqrt(max(dot(n, n), 1e-20)); if (dot(n, p) > 0) n = -n;\n"
"      evs_v = lerp(1, evs_seen_(p - evs_pos.xyz, n, pc), evs_nf.z); }\n";
/* The first `from` in the text becomes `to`. 0: it is not there, or no room */
static int evs_replace(char* text, size_t cap, const char* from, const char* to)
{
    char* p = strstr(text, from); if (!p) return 0;
    const size_t f = strlen(from), t = strlen(to), rest = strlen(p + f) + 1u; if ((size_t)(p - text) + t + rest > cap) return 0;
    memmove(p + t, p + f, rest); memcpy(p, to, t); return 1;
}
/* The title's vertex program, its place in the eye's picture turned into the lamp's: x, y and the distance w say all; evs_m = five rows for x, y, z, w and 1 */
static int evs_text_vs(char* t, size_t cap)
{
    return evs_replace(t, cap, "cbuffer VPConst : register(b0)", "cbuffer evs_turn : register(b4) { float4 evs_m[5]; };\ncbuffer VPConst : register(b0)") &&
           evs_replace(t, cap, "Out.pos = float4(_p.xyz * vp_posscale.xyz + _p.w * vp_posoffset.xyz, _p.w);", "Out.pos = _p.x * evs_m[0] + _p.y * evs_m[1] + _p.z * evs_m[2] + _p.w * evs_m[3] + evs_m[4];");
}
/* The title's lamp program in the form that is added up (ld_acc_form), its light times what the lamp's map says */
static int evs_text_lamp(char* t, size_t cap)
{
    static const char* const last[2] = { "    float4 _o = ", "    float4 _o0 = " }; static const char* const first[2] = { "float4 main(PSInput input) : SV_TARGET {\n", "PSOutput main(PSInput input) {\n" };
    const int k = strstr(t, last[0]) == NULL; static char a[4096], b[256]; snprintf(a, sizeof a, "%s%s", g_evs_lamp_call, last[k]); snprintf(b, sizeof b, "//EVS\n%s    const int2 evs_px = int2(input.position.xy);\n", first[k]);      /* the program counts in the title's pixels from its first line on */
    return evs_replace(t, cap, last[k], a) && evs_replace(t, cap, "max(_a, 0.0)", "max(_a, 0.0) * evs_v") && evs_replace(t, cap, "SamplerState rsx_samp[16]", "SamplerState rsx_samp[14]") &&      /* the last two are ours */
           evs_replace(t, cap, first[k], b) && evs_replace(t, cap, "//EVS\n", g_evs_lamp_head);
}
#endif
