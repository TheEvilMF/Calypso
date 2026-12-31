// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_evil_light.hlsl: the shaders of rsx_evil_light.h. The head of rsx_evil_hlsl.h stands before it. Units: feet, the scene's linear light.
 * After a change: python tools/evil_bench/hlsl2h.py libs/video/rsx_evil_light.hlsl (writes rsx_evil_light_hlsl.h). While working: LD_EVIL_SHADERS=<folder> with this file as light.hlsl. */
RWTexture2D<float4> o0 : register(u0); RWTexture2D<float4> o1 : register(u1); RWTexture2D<float4> o2 : register(u2); RWTexture2D<float4> o3 : register(u3);
static const float2 AIR = float2(640, 352);      /* at 16:9. A wider picture has as many more across: * WIDE, and what is divided by it * SLIM; both 1 at 16:9 */
#define WIDE float2(ev_nlamp.y, 1)
#define SLIM float2(ev_nlamp.z, 1)
float lum(float3 c) { return dot(c, float3(0.2126, 0.7152, 0.0722)); }
float top3(float3 c) { return max(c.r, max(c.g, c.b)); }
float hg(float c, float g) { return (1 - g * g) * pow(abs(1 + g * g - 2 * g * c), -1.5); }      /* 1 in the middle: how much is seen from the side the light comes from */
float focal() { return length(float3(ev_clip[0].y, ev_clip[1].y, ev_clip[2].y)) * ev_rect.w * .5; }      /* pixels of the scene for a thing as wide as it is far */
uint number_at(int3 p) { uint g = ev_t_number.Load(p).g; return ev_thing(g) ? g >> 1 : 0; }      /* 0 = the world, also where it has one of our numbers for a frame (DLSS, FSR, XeSS) */
int2 flux_at(int j) { return int2(ev_rect.xy * float2(80, 4) * ev_size.zw + .5) + int2(j, 0); }

/* ---- sun in the air: how much of the way to this pixel does the sun reach? x = lit way, y = whole way, z = distance ---- */
float sun_at(float3 q, float z) {
    int i = 0; while (i < 4 && (ev_cas[i][3].w == 0 || z > ev_casr[i].z)) i++;
    if (i == 4) return 1;
    float3 t = q.x * ev_cas[i][0].xyz + q.y * ev_cas[i][1].xyz + q.z * ev_cas[i][2].xyz + ev_cas[i][3].xyz;
    return ev_t_shadow.SampleCmpLevelZero(ev_less, t.xy / 1472, t.z);
}
float4 ps_sunair(float4 p : SV_Position) : SV_Target {
    float2 px = floor(p.xy * ev_size.xy / AIR * SLIM) + .5; float d = ev_t_depth.Load(int3(px, 0)); float3 r = ev_world(px, d) - ev_eye.xyz; float L = length(r), z = ev_dist(d); r /= L;
    if (ev_sun.w == 0) return float4(0, 0, z, 1);
    float E = min(L, ev_u[0].x), k = z / L, lit = 0, all = 0, t0 = 0, n = ev_noise(floor(p.xy) + .5);
    [loop] for (int i = 1; i <= 26; i++) {
        float u = i / 26.0, t1 = E * u * sqrt(u), t = lerp(t0, t1, n); float3 q = r * t; float a = (t1 - t0) * exp(-max(q.z + 5, 0) / ev_u[0].y - t * ev_u[0].z);
        lit += a * sun_at(q, t * k); all += a; t0 = t1;
    }
    return float4(lit, all, z, 1);
}

/* How much of a particle's colour is light of its own: smoke is lit from outside and grey, so it has to be brighter than smoke can be; what is as red or as blue as a flame needs less for that */
float shines(float3 e, float a, float smoke) { float l = lum(e), t = top3(e), k = 1 - min(e.r, min(e.g, e.b)) / max(t, 1e-4); return saturate((l - smoke * saturate(a) * lerp(1, .12, smoothstep(.62, .88, k))) / max(l, 1e-4)); }
/* ---- fire: the light in the title's particle picture that is no lit smoke, in cells of 8 of its pixels ---- */
float4 ps_cells(float4 p : SV_Position) : SV_Target {
    float2 s = ev_size.xy * .5 / float2(160, 88) * SLIM, b = floor(p.xy) * s; float3 c = 0;      /* the picture is the first quarter of P */
    [unroll] for (int y = 0; y < 4; y++) [unroll] for (int x = 0; x < 4; x++) { float4 v = ev_t_p.Load(int3(b + (float2(x, y) + .5) * .25 * s, 0)); float3 e = 2 * max(v.rgb, 0); c += e * shines(e, v.a, ev_u[0].x); }
    float sum = 1e-4, f = focal(); float2 a = p.xy * ev_size.xy / float2(160, 88) * SLIM;
    [loop] for (int j = 0; j < (int)ev_nfire.x; j++) { float4 F = ev_fire[j], q = mul(float4(F.xyz, 1), ev_clip); if (F.w == 0 || q.w <= 1) continue; float2 e = a - ev_rect.xy - float2(q.x / q.w * .5 + .5, .5 - q.y / q.w * .5) * ev_rect.zw; float v = max(abs(F.w) * f / q.w, 10); sum += exp(-dot(e, e) / (2 * v * v)); }
    return float4(min(c / 16, 12), sum);      /* a = how many balls lie over this cell */
}
/* What burns hides the middle of its own small fire: the flames one sees of it are around the thing (1; 0 = nothing before it, or something farther away, or it is a big fire). By its colour: only flames; the glow of a weapon or a pickup is wide enough to be seen whole */
float burns_on(float4 F, float3 c) {
    float a = c.g / max(c.r, 1e-5), b = c.b / max(c.g, 1e-5), flame = smoothstep(.1, .2, a) * (1 - smoothstep(.7, .85, a)) * (1 - smoothstep(.55, .75, b)); if (flame <= 0) return 0;
    float4 m = mul(float4(F.xyz, 1), ev_clip); float2 p = ev_rect.xy + float2(m.x / m.w * .5 + .5, .5 - m.y / m.w * .5) * ev_rect.zw; if (m.w <= 1 || any(p < ev_rect.xy) || any(p >= ev_rect.xy + ev_rect.zw)) return 0;
    float o = m.w - ev_dist(ev_t_depth.Load(int3(p, 0))); return o > 0 ? saturate(3 - o / 4) * saturate(2 - abs(F.w) / 5) * flame : 0;
}
/* how much light each ball gives: what is seen of it, measured in the cells around it. Out: X with light = X / (distance^2 + radius^2) */
float4 ps_flux(float4 p : SV_Position) : SV_Target {
    int2 o = flux_at(0); int me = (int)p.x - o.x; float4 old = ev_x1.Load(int3(p.xy, 0)); if ((int)p.y != o.y) return 0;
    if (me == 36) {      /* and how much of its way the sun reaches, on the whole: only what is more or less than that is seen of it */
        float2 v = 0; [unroll] for (int y = 0; y < 8; y++) [unroll] for (int x = 0; x < 12; x++) v += ev_x2.SampleLevel(ev_point, (ev_rect.xy + (float2(x, y) + .5) / float2(12, 8) * ev_rect.zw) * ev_size.zw, 0).xy;
        float m = v.x / max(v.y, 1e-3); return float4(old.g > 0 ? lerp(old.r, m, ev_u[1].y) : m, 1, 0, 1);
    }
    if (me == 37) {      /* r = the same for the light of the surfaces, from the last frame; b = how bright the picture is */
        float2 v = 0; float n = 1e-3, m = 0; [unroll] for (int y = 0; y < 8; y++) [unroll] for (int x = 0; x < 12; x++) { float2 a = (ev_rect.xy + (float2(x, y) + .5) / float2(12, 8) * ev_rect.zw) * ev_size.zw; float g = ev_x3.SampleLevel(ev_point, a, 0).a; if (g > 0) { v.x += log2(g); n++; } v.y += log2(1e-4 + lum(max(ev_t_light.SampleLevel(ev_point, a, 0).rgb, 0))); }
        v = exp2(float2(v.x / n, v.y / 96)); if (n < 1) v.x = 0; return float4(old.g > 0 ? lerp(old.r, v.x, ev_u[1].y) : v.x, 1, old.g > 0 ? lerp(old.b, v.y, ev_u[1].y * .4) : v.y, 1);
    }
    if (me >= (int)ev_nfire.x || ev_fire[me].w == 0) return 0;
    float f = focal(); float4 q = mul(float4(ev_fire[me].xyz, 1), ev_clip); if (ev_fire[me].w < 0 || q.w <= 1) return old * ev_u[0].z;
    float2 m = ev_rect.xy + float2(q.x / q.w * .5 + .5, .5 - q.y / q.w * .5) * ev_rect.zw; float w = max(ev_fire[me].w * f / q.w, 10), step = w * 2.6 / 8, area = step * step * (q.w / f) * (q.w / f), in_ = 0, all = 0; float3 s = 0;
    [loop] for (int y = -8; y <= 8; y++) for (int x = -8; x <= 8; x++) {
        float2 a = m + float2(x, y) * step; float g = exp(-(x * x + y * y) * step * step / (2 * w * w)); all += g; if (any(a < ev_rect.xy) || any(a >= ev_rect.xy + ev_rect.zw)) continue;
        float4 c = ev_x0.SampleLevel(ev_linear, a * ev_size.zw, 0); in_ += g; s += c.rgb * min(g / c.a, 1);
    }
    /* the title paints a fire equally bright by day and by night: by day it has to give more light to be seen */
    s *= area / 3.14159 * clamp(sqrt(ev_x1.Load(int3(flux_at(37), 0)).b * ev_u[0].w), 1, ev_u[1].x); float seen = in_ / all; s *= min(pow(max(lum(s), 1e-3) / ev_u[1].z, -ev_u[1].w), 8);      /* and next to an explosion a burning tyre would give no light one can see: the small ones get more */
    s *= 1 + ev_u[2].x * burns_on(ev_fire[me], s);      /* a part of its flames is behind the thing they burn on */
    { float l = lum(s), k = smoothstep(.1, .3, s.g / max(s.r, 1e-5)) * (1 - smoothstep(.5, .75, s.b / max(s.g, 1e-5))) * ev_u[2].y; s.g = lerp(s.g, max(s.g, s.r * .56), k); s *= l / max(lum(s), 1e-6); }      /* a flame's light is orange, not red: on snow and stone the red of the painted flame would be pink. As bright as before */
    s = min(s, 4000);
    float3 r = seen > .5 ? s / seen : max(s, old.rgb * ev_u[0].z);      /* partly beside the picture: at least what it was, going out */
    return float4(lerp(old.rgb, r, lum(r) > lum(old.rgb) ? ev_u[0].x : ev_u[0].y), 1);
}

/* ---- the cars before a fire: 1 = none, 0 = a car stands between p and the fire. A car is two boxes, its body and its cabin (a van is one). The longer the way through it, the darker: so the edge is soft, and softer the farther the car is from the ground there. me: p's own number, it does not throw on itself ---- */
float box_way(float3 o, float3 d, float3 mid, float3 half_) { float3 m = 1 / (abs(d) < 1e-5 ? 1e-5 : d), n = m * (o - mid), k = abs(m) * half_; float a = max(max(-n.x - k.x, -n.y - k.y), -n.z - k.z), b = min(min(-n.x + k.x, -n.y + k.y), -n.z + k.z); return max(b - max(a, 0), 0); }
float cars_before(float3 p, float4 F, uint me) {
    float s = 1; [loop] for (int i = 0; i < (int)ev_nbox.x; i++) {
        float4 M = ev_box[i * 4]; if (me == (uint)M.w) continue; float4 X = ev_box[i * 4 + 1], Y = ev_box[i * 4 + 2], Z = ev_box[i * 4 + 3]; float3 q = p - M.xyz, D = F.xyz - p; float l = length(D), R = X.w + Y.w; D /= l; float t = dot(M.xyz - p, D), h2 = dot(q, q) - t * t; if (t < -R || t > l + R || h2 > R * R) continue;
        float3 f = F.xyz - M.xyz; f = float3(dot(f, X.xyz), dot(f, Y.xyz), dot(f, Z.xyz)); float own = smoothstep(1.1, 1.7, max(abs(f.x), max(abs(f.y), abs(f.z)))); if (own == 0) continue;      /* it burns itself; a fire that leaves it brings the shadow little by little */
        float3 o = float3(dot(q, X.xyz), dot(q, Y.xyz), dot(q, Z.xyz)), d = float3(dot(D, X.xyz), dot(D, Y.xyz), dot(D, Z.xyz)); float w;
        if (Z.w > .5 * Y.w || Z.w > X.w) w = box_way(o, d, 0, .95); else w = max(box_way(o, d, float3(0, 0, -.40), float3(.96, .96, .55)), box_way(o, d, float3(0, -.12, .3), float3(.74, .42, .62)));
        float soft = .4 + min(abs(F.w), 12) * max(t, 0) / max(l - max(t, 0), 4) * .8; s *= 1 - own * saturate(w / soft) * saturate((l - t) / 3);
    }
    return s;
}
/* ---- shadows of the four biggest fires: a short way through the depth from the pixel towards the fire, and the cars ---- */
float4 ps_shade(float4 p : SV_Position) : SV_Target {
    float2 px = floor(p.xy * ev_size.xy / AIR * SLIM) + .5; float d = ev_t_depth.Load(int3(px, 0)); if (d > .99998) return 1;
    float3 w = ev_world(px, d); float z = ev_dist(d); uint me = number_at(int3(px, 0)); w += ev_nrm(ev_t_normal.Load(int3(px, 0))) * (.12 + z * .002); float n = ev_noise(floor(p.xy) + .5); float4 r = 1;
    [loop] for (int i = 0; i < 4; i++) {
        int j = (int)ev_u[0][i]; if (j < 0) continue;
        float4 F = ev_fire[j]; float3 D = F.xyz - w; float l = length(D), E = min(l - abs(F.w) * ev_u[1].w, ev_u[1].x); if (E < .1 || top3(ev_x0.Load(int3(flux_at(j), 0)).rgb) * ev_u[1].z < .004 * l * l) continue;
        float in_ = burns_on(F, ev_x0.Load(int3(flux_at(j), 0)).rgb);
        D /= l; float hit = 0;
        [loop] for (int k = 0; k < 12; k++) {
            float t = (k + n) / 12; t = E * t * t; float3 q = w + D * t; float4 c = mul(float4(q, 1), ev_clip); if (c.w < 1) break;
            float2 s = ev_rect.xy + float2(c.x / c.w * .5 + .5, .5 - c.y / c.w * .5) * ev_rect.zw; if (any(s < ev_rect.xy) || any(s >= ev_rect.xy + ev_rect.zw)) break;
            float behind = c.w - ev_dist(ev_t_depth.Load(int3(s, 0))); if (behind > .06 + c.w * .004 && behind < ev_u[1].y) { hit = 1 - t / ev_u[1].x * .5; break; }
        }
        r -= max(hit * (1 - .8 * in_), ev_u[2].x * (1 - cars_before(w, F, me))) * float4(i == 0, i == 1, i == 2, i == 3);
    }
    return r;
}
float4 ps_shade2(float4 p : SV_Position) : SV_Target {      /* the noise out of it, 4x4 as the noise repeats, along the surface */
    float2 s = ev_size.xy / AIR * SLIM; int2 q = int2(p.xy), lo = int2(ev_rect.xy / s + .5), hi = int2((ev_rect.xy + ev_rect.zw) / s + .5) - 1; float z = ev_dist(ev_t_depth.Load(int3(floor(p.xy * s), 0))), sw = 0; float4 r = 0;
    [unroll] for (int y = -2; y <= 2; y++) [unroll] for (int x = -2; x <= 2; x++) { int2 a = clamp(q + int2(x, y), lo, hi); float v = ev_dist(ev_t_depth.Load(int3(floor((a + .5) * s), 0))), w = 1 / (.02 + abs(v - z) / z); r += ev_x0.Load(int3(a, 0)) * w; sw += w; }
    return r / sw;
}

/* ---- surfaces give each other light: 64x36 places that shine, gathered at 160x88 points, a quarter of the places each ---- */
/* What shines in a field is the surface that fills most of it: its middle, its mean direction, and only the share of the field that it covers. One pixel in the middle decided that before: when a turn of the camera put it on a bar
 * of a fence, the whole field was a lit wall beside the stone pillar, one pixel on it was none, and the pillars jumped. At the sides of the picture a field comes and goes over six fields, not at once. */
bool same_face(float3 p, float v, float3 at, float z, float3 n) { return v > 0 && (abs(v - z) < z * .1 || abs(dot(p - at, n)) < z * .01 + .1); }
[numthreads(8, 8, 1)] void cs_src(uint3 id : SV_DispatchThreadID) {
    float2 s = ev_size.xy / float2(64, 36), org = ev_rect.xy / s; int2 me = int2(org + .5) + int2(id.xy); if (any(me >= int2((ev_rect.xy + ev_rect.zw) / s + .5))) return;
    float3 P[36]; float V[36]; int q, best = -1; float most = 0, w = 0; float3 n = 0, c = 0, r = 0, m = 0;
    [loop] for (q = 0; q < 36; q++) { float2 a = int2((me + (float2(q % 6, q / 6) + .5) / 6) * s) + .5; float d = ev_t_depth.Load(int3(a, 0)); V[q] = d > .99998 ? 0 : ev_dist(d); P[q] = ev_world(a, d) - ev_eye.xyz; }
    [loop] for (int k = 0; k < 9; k++) {      /* nine of the 36 stand for election */
        int b = k * 4 + (k & 1) + 1; if (V[b] <= 0) continue; float3 nb = ev_nrm(ev_t_normal.Load(int3((me + (float2(b % 6, b / 6) + .5) / 6) * s, 0))); float has = 0;
        [loop] for (q = 0; q < 36; q++) has += same_face(P[q], V[q], P[b], V[b], nb); if (has > most) { most = has; best = b; n = nb; } }
    o0[me] = 0; o1[me] = 0; if (best < 0 || V[best] > 900) return;
    [loop] for (q = 0; q < 36; q++) if (same_face(P[q], V[q], P[best], V[best], n)) { int3 a = int3((me + (float2(q % 6, q / 6) + .5) / 6) * s, 0); c += min(max(ev_t_light.Load(a).rgb, 0), ev_u[0].x); r += P[q]; m += ev_nrm(ev_t_normal.Load(a)); w++; }
    r /= w; m = normalize(m + 1e-4); float z = V[best], L = length(r), f = focal(), a = s.x * s.y * z * z / (f * f) * (z / L) * w / 36 / max(-dot(m, r) / L, .15);      /* its face as seen from the eye */
    float2 u = float2(me) + .5 - org; u = min(u, ev_rect.zw / s - u) / float2(6, 3); a *= saturate(u.x) * saturate(u.y);
    o0[me] = float4(c / w, a); m /= abs(m.x) + abs(m.y) + abs(m.z); float2 e = m.z >= 0 ? m.xy : (1 - abs(m.yx)) * (m.xy >= 0 ? 1 : -1); e = round((e * .5 + .5) * 31); o1[me] = float4(r, e.x + e.y * 32);
}
float3 far_normal(float v) { float2 e = float2(fmod(v, 32), floor(v / 32)) / 31 * 2 - 1; float3 m = float3(e, 1 - abs(e.x) - abs(e.y)); float t = max(-m.z, 0); m.xy += m.xy >= 0 ? -t : t; return normalize(m); }
[numthreads(8, 8, 1)] void cs_bounce(uint3 id : SV_DispatchThreadID) {
    float2 s = ev_size.xy / float2(160, 88) * SLIM; int2 me = int2(ev_rect.xy / s + .5) + int2(id.xy); if (any(me >= int2((ev_rect.xy + ev_rect.zw) / s + .5))) return;
    float2 px = floor((me + .5) * s) + .5; float d = ev_t_depth.Load(int3(px, 0)), z = ev_dist(d); if (d > .99998 || z > 900) { o0[me] = float4(0, 0, 0, z); o1[me] = 0; return; }
    float3 w = ev_world(px, d) - ev_eye.xyz, n = ev_nrm(ev_t_normal.Load(int3(px, 0))), e = 0; float4 to = 0; float2 t = ev_size.xy / float2(64, 36); int2 lo = int2(ev_rect.xy / t + .5), hi = int2((ev_rect.xy + ev_rect.zw) / t + .5);
    [branch] if (ev_u[0].x > 0) [loop] for (int y = lo.y + (me.y & 1); y < hi.y; y += 2) [loop] for (int x = lo.x + (me.x & 1); x < hi.x; x += 2) {
        float4 c = ev_x0.Load(int3(x, y, 0)); if (c.a == 0) continue;
        float4 q = ev_x1.Load(int3(x, y, 0)); float3 D = q.xyz - w; float l2 = dot(D, D); D *= rsqrt(max(l2, 1e-4)); float near_ = dot(n, D) + .15; if (near_ <= 0) continue;
        float f = saturate(-dot(far_normal(q.w), D)) * saturate(near_) * c.a / (3.14159 * l2 + c.a * 2); e += c.rgb * f; float g = lum(c.rgb) * f; to += float4(D * g, g);
    }
    /* the title's even light stands for what comes from everywhere: only what is more than usual, and its colour, is new */
    e *= 4; float got = lum(e), grey = min(e.r, min(e.g, e.b)) / max(top3(e), 1e-6), over = max(got - ev_x3.Load(int3(flux_at(37), 0)).r * ev_u[0].z * grey, 0) / max(got, 1e-6); e = max(lerp(got, e, ev_u[0].w), 0) * over * ev_u[0].x; to *= 4 * over * ev_u[0].x;
    float3 fires = 0; float4 fto = 0; uint me_ = number_at(int3(px, 0)); if (ev_u[0].y > 0) [loop] for (int j = 0; j < (int)ev_nfire.x; j++) {      /* the fires that are not among the four big ones: together, by the way their light comes */
        float4 F = ev_fire[j]; if (F.w == 0 || any((int4)ev_u[1] == j)) continue; float3 D = F.xyz - ev_eye.xyz - w; float l2 = dot(D, D); float3 X = ev_x3.Load(int3(flux_at(j), 0)).rgb * (ev_u[0].y / (l2 + F.w * F.w)); float m = top3(X); if (m < .002) continue;
        D *= rsqrt(max(l2, 1e-4)); X *= (m - .002) / m * saturate(dot(n, D) * .7 + .5); if (m > .01) X *= 1 - ev_u[2].y * (1 - cars_before(w + ev_eye.xyz + n * .2, F, me_)); fires += X; float g = lum(X); fto += float4(D * g, g);
    }
    float cap = 1 / (1 + top3(fires) * ev_u[2].x); e += fires * cap; to += fto * cap;
    o0[me] = float4(e, z); o1[me] = float4(to.xyz / max(to.w, 1e-6), got);
}

/* ---- the air: sun, lamps and fire seen in it, 640x352. o0 = lamps and fire, a = the sun's way, more or less than usual; o1 = fire's alone, a = distance; o2, o3 = the surfaces' light and its way, made as fine as the air ---- */
float way(float m, float h2, float t0, float t1) { float h = sqrt(h2 + ev_u[1].y * ev_u[1].y); return (atan((t1 - m) / h) - atan((t0 - m) / h)) / h; }      /* 1 / distance^2 along the way from t0 to t1 */
[numthreads(8, 8, 1)] void cs_air(uint3 id : SV_DispatchThreadID) {
    float2 s = ev_size.xy / AIR * SLIM; int2 lo = int2(ev_rect.xy / s + .5), hi = int2((ev_rect.xy + ev_rect.zw) / s + .5), me = lo + int2(id.xy); if (any(me >= hi)) return;
    float2 px = floor((me + .5) * s) + .5; float d = ev_t_depth.Load(int3(px, 0)), z = ev_dist(d); float3 r = ev_world(px, d) - ev_eye.xyz; float L = length(r); r /= L; float3 air = 0, fire = 0; float lit = 0;
    if (ev_u[0].x > 0) {
        float2 v = 0; float sw = 0; [unroll] for (int y = -2; y <= 2; y++) [unroll] for (int x = -2; x <= 2; x++) { float4 a = ev_x0.Load(int3(clamp(me + int2(x, y), lo, hi - 1), 0)); float w = (abs(x) == 2 ? .5 : 1) * (abs(y) == 2 ? .5 : 1) / (.03 + abs(a.z - z) / z); v += a.xy * w; sw += w; }
        v /= sw; float usual = ev_x1.Load(int3(flux_at(36), 0)).r, more = v.x - min(usual * ev_u[2].y, .98) * v.y; float c = -dot(r, ev_sun.xyz), g = lerp(hg(c, ev_u[0].w), 1, ev_u[1].x); lit = more * g;      /* how much more or less of the sun than usual lies on the way: the picture behind is multiplied by it, so that black stays black and green stays green */
    }
    float E = min(L, 700);
    if (ev_u[0].y > 0) [loop] for (uint i = 0; i < (uint)ev_nlamp.x; i++) {
        float4 a = ev_lamp[i * 3], b = ev_lamp[i * 3 + 1], c = ev_lamp[i * 3 + 2]; float3 m = a.xyz - ev_eye.xyz; float tc = dot(m, r), h2 = max(dot(m, m) - tc * tc, 0), R2 = a.w * a.w; if (h2 >= R2) continue;
        float w = sqrt(R2 - h2), t0 = max(tc - w, 0), t1 = min(tc + w, E); if (t1 <= t0) continue;
        float g = 1 - h2 / R2; g *= g;
        if (b.w > -1.5) {      /* the part of the way inside the cone */
            float k = max(b.w, .02); k *= k; float da = dot(r, c.xyz), d0 = -dot(m, c.xyz), A = da * da - k, B = da * d0 + k * tc, C = d0 * d0 - k * dot(m, m), D = B * B - A * C; if (D <= 0 || abs(A) < 1e-5) continue;
            D = sqrt(D); float x0 = min((-B - D) / A, (-B + D) / A), x1 = max((-B - D) / A, (-B + D) / A);
            if (A < 0) { t0 = max(t0, x0); t1 = min(t1, x1); } else if (da > 0) t0 = max(t0, x1); else t1 = min(t1, x0);
            if (t1 <= t0) continue; float tm = clamp(tc, t0, t1); tm = lerp(tm, (t0 + t1) * .5, .5); float3 q = r * tm - m; float cs = dot(q, c.xyz) / max(length(q), .01); if (cs <= 0) continue;
            g *= saturate((cs - b.w) / max(c.w - b.w, .05));
        } else g *= ev_u[2].z;      /* a round lamp fills a room with its light: hardly any of it in the air, or it is a veil */
        float3 X = b.rgb * (.06 * min(R2, 60 * a.w) * g * ev_u[0].y * way(tc, h2, t0, t1)); float m1 = top3(X); air += X * (max(m1 - ev_u[2].x, 0) / max(m1, 1e-6)) / (1 + m1 / ev_u[1].z);
    }
    if (ev_u[0].z > 0) [loop] for (int j = 0; j < (int)ev_nfire.x; j++) {
        float4 F = ev_fire[j]; if (F.w == 0) continue; float3 X = ev_x1.Load(int3(flux_at(j), 0)).rgb, m = F.xyz - ev_eye.xyz; float tc = dot(m, r), h2 = max(dot(m, m) - tc * tc, 0) + F.w * F.w, h = sqrt(h2), R = 120 + abs(F.w); float g = saturate(1 - h2 / (R * R)); if (g == 0) continue;
        fire += X * (g * g * (atan((E - tc) / h) - atan(-tc / h)) / h);
    }
    fire *= ev_u[0].z; o0[me] = float4(air + fire, lit); o1[me] = float4(fire, z);
    float3 e = 0, t = 0; if (d < .99998 && ev_u[2].w > 0) {
        float2 q = (me + .5) * .25 - .5; int2 b = int2(floor(q)), l = int2(ev_rect.xy * float2(160, 88) * ev_size.zw * WIDE + .5), h = int2((ev_rect.xy + ev_rect.zw) * float2(160, 88) * ev_size.zw * WIDE + .5) - 1; float2 f = q - b, c = ev_size.xy / float2(160, 88) * SLIM; float sw = 0;
        float3 n = ev_nrm(ev_t_normal.Load(int3(px, 0))), at = r * L / z, ax = (ev_world(px + float2(c.x, 0), d) - ev_eye.xyz) / z - at, ay = (ev_world(px + float2(0, c.y), d) - ev_eye.xyz) / z - at; float pl = dot(n, at) * z;      /* the plane this place lies in: how far it is at each neighbour, so that a floor is one surface however flat it is seen */
        [unroll] for (int y = -1; y <= 2; y++) [unroll] for (int x = -1; x <= 2; x++) { int3 a = int3(clamp(b + int2(x, y), l, h), 0); float4 k = ev_x2.Load(a); float g = dot(n, at + ax * (x - f.x) + ay * (y - f.y)), zp = g * pl > 0 ? pl / g : 1e9; float2 v = saturate(1 - abs(float2(x, y) - f) * .5); float3 m = ev_x3.Load(a).xyz; float u = (v.x * v.y + 1e-4) / (.03 + min(abs(k.a - z), abs(k.a - zp)) / z); e += k.rgb * u; t += m * u; sw += u; }
        e /= sw; t /= sw; }
    o2[me] = float4(e, 0); o3[me] = float4(t, 0);
}

/* light on metal has a limit and keeps the metal's colour: rust and soot near a fire are orange-brown, not white. c.rgb over cap comes closer and closer to it, all three together */
float3 soft_cap(float3 c, float cap) { float m = top3(c); return c / (1 + max(m - cap * .5, 0) / cap); }
/* ---- what all of this brings to the opaque picture. a = 1 + the fires' part of it, for rsx_evil_ref.hlsl ---- */
float4 ps_light(float4 p : SV_Position) : SV_Target {
    int3 at = int3(p.xy, 0); float3 c = ev_t_light.Load(at).rgb, add = 0, own = 0; float d = ev_t_depth.Load(at), z = ev_dist(d), sw = 0; float4 air = 0, fire = 0, sh = 0; float3 e = 0, t = 0;
    float2 q = p.xy * AIR * ev_size.zw * WIDE - .5; int2 b = int2(floor(q)), lo = int2(ev_rect.xy * AIR * ev_size.zw * WIDE + .5), hi = int2((ev_rect.xy + ev_rect.zw) * AIR * ev_size.zw * WIDE + .5) - 1; float2 f = q - b;
    [unroll] for (int i = 0; i < 4; i++) {      /* the four nearest places of the pictures of 640x352, those at another distance count less */
        int2 o = int2(i & 1, i >> 1); int3 a = int3(clamp(b + o, lo, hi), 0); float4 v = ev_x1.Load(a); float w = ((o.x ? f.x : 1 - f.x) * (o.y ? f.y : 1 - f.y) + 1e-3) / (.01 + abs(v.a - z) / z);
        air += ev_x0.Load(a) * w; fire += v * w; e += ev_x2.Load(a).rgb * w; t += ev_x3.Load(a).rgb * w; sh += ev_x5.Load(a) * w; sw += w; }
    air /= sw; fire /= sw; e /= sw; t /= sw; sh = 1 - (1 - sh / sw) * ev_u[2].x;
    bool thing = number_at(at) != 0; if (d < .99998) {
        float3 w = ev_world(p.xy, d), n = ev_nrm(ev_t_normal.Load(at)), al = ev_lin(ev_t_albedo.Load(at).rgb) * .5;
        [branch] if (any(ev_u[1] >= 0)) {      /* the four big fires */
            float3 r = normalize(ev_eye.xyz - w); float4 sp = ev_t_spec.Load(at); float3 sc = ev_lin(sp.rgb) * .5, sum = 0; float ex = ev_gloss(sp.a);
            float3 hue = al / max(top3(al), .02), tint = sc * lerp(1, hue, .7), tint_edge = lerp(.35, hue, .5) * (.04 + top3(sc) * .5); float edge = pow(1 - saturate(dot(n, r)), 3);
            [unroll] for (int k = 0; k < 4; k++) {
                int j = (int)ev_u[1][k]; if (j < 0) continue; float4 F = ev_fire[j]; float3 D = F.xyz - w; float l2 = dot(D, D), R2 = F.w * F.w; float3 X = ev_x4.Load(int3(flux_at(j), 0)).rgb * (ev_u[0].x / (l2 + R2)); float m = top3(X); if (m < .002) continue; X *= (m - .002) / m * sh[k];
                float l = sqrt(l2); D /= l; float a = saturate(abs(F.w) / l) * .5, nl = saturate((dot(n, D) + a) / (1 + a)); if (nl <= 0) continue;
                float u = min(ex, 4 + 6 * l2 / R2), nh = saturate(dot(n, normalize(D + r))); float hi = pow(nh, u) * min((u + 2) / 8, 10) * ev_u[0].y; sum += X * nl; add += al * X * nl + soft_cap(tint * (hi * nl) * X, ev_u[3].x);
                [branch] if (thing) add += X * edge * (.35 + .65 * nl) * ev_u[3].y * tint_edge;      /* seen flat, even dull paint throws the light on: a warm line round a car before a fire */
            }
            add *= exp(-z * .0006) / (1 + top3(sum) * ev_u[2].w);      /* all of them together have a limit: a wall beside an explosion is bright, not white */
        }
        float g = length(t); own = e * al * max(0, lerp(.6, 1.25 * dot(n, t / max(g, 1e-3)) + .15, saturate(g)));      /* the light of the surfaces around and of the small fires, from the way it mostly comes */
    }
    if (d < .99998) { float h = air.a * ev_u[2].y; h = h > 0 ? .34 * tanh(h / .34) : .3 * tanh(h / .3); [flatten] if (thing) air.rgb = fire.rgb * ev_u[3].w + max(air.rgb - fire.rgb, 0) * ev_u[3].z;      /* the haze of lamps stands behind and beside a car, not on it: it has to be seen what one shoots at */
        c = c * ev_u[0].w * exp(h) + add + own + air.rgb; }      /* the sky is the title's, to the bit */
    [branch] if (ev_u[2].z >= 6) { c *= .3; for (int j = 0; j < (int)ev_nfire.x; j++) { float4 F = ev_fire[j]; if (F.w == 0) continue; float4 q = mul(float4(F.xyz, 1), ev_clip); if (q.w < 1) continue; float2 m = ev_rect.xy + float2(q.x / q.w * .5 + .5, .5 - q.y / q.w * .5) * ev_rect.zw; float l = length(p.xy - m), R = abs(F.w) * focal() / q.w; if (abs(l - R) < 3) c = float3(0, 1, 0); if (l < 10) c = ev_x4.Load(int3(flux_at(j), 0)).rgb * .01; }
        if (p.y > ev_size.y - 40) c = ev_x4.Load(int3(flux_at((int)(p.x / 40)), 0)).rgb * .01; }      /* the balls, and how bright they are */
    if (ev_u[2].z == 1) c = add; if (ev_u[2].z == 2) c = own; if (ev_u[2].z == 3) c = air.rgb; if (ev_u[2].z == 4) c = fire.rgb; if (ev_u[2].z == 5) c = ev_x5.Load(int3(p.xy * AIR * ev_size.zw * WIDE, 0)).rgb * .2;
    return float4(max(c, 0), 1 + lum(add));
}

/* ---- the glow of bright things: a little of the light goes wide, and is missing where it comes from ---- */
float2 inside(float2 a, float2 px) { float2 lo = ev_rect.xy * ev_size.zw, hi = (ev_rect.xy + ev_rect.zw) * ev_size.zw; return clamp(a, lo + px, hi - px); }
float4 ps_down(float4 p : SV_Position) : SV_Target {
    float2 me = floor(AIR * WIDE / exp2(ev_u[0].x)), a = p.xy / me; float3 c = 0;
    if (ev_u[0].x == 0) { float2 q = .25 / me; [unroll] for (int i = 0; i < 4; i++) { float2 t = inside(a + q * (float2(i & 1, i >> 1) * 2 - 1), ev_size.zw); float3 l = max(ev_t_light.SampleLevel(ev_linear, t, 0).rgb, 0); if (ev_u[0].y > 0) { float4 v = max(ev_t_p.SampleLevel(ev_linear, t * .5, 0), 0); l = l * (1 - saturate(v.a)) + 2 * v.rgb; } c += min(l, 24); } return float4(c * .25, 1); }
    float2 q = .5 / me; [unroll] for (int i = 0; i < 4; i++) c += ev_x0.SampleLevel(ev_linear, inside(a + q * (float2(i & 1, i >> 1) * 2 - 1), q), 0).rgb; return float4(c * .25, 1);
}
float4 ps_up(float4 p : SV_Position) : SV_Target {      /* x0 = this step of the pyramid, x1 = the wider one */
    uint W, H; ev_x0.GetDimensions(W, H); float2 a = p.xy / float2(W, H), q = 1 / float2(W, H); float3 c = 0; [unroll] for (int i = 0; i < 4; i++) c += ev_x1.SampleLevel(ev_linear, inside(a + q * (float2(i & 1, i >> 1) * 2 - 1), q), 0).rgb;
    return float4(lerp(ev_x0.Load(int3(p.xy, 0)).rgb, c * .25, ev_u[0].x), 1);
}
/* the farthest depth under each pixel of the particle picture, as a distance: that is the depth the title's particles were tested against */
float4 ps_far(float4 p : SV_Position) : SV_Target {
    int2 b = int2(p.xy) * 2; float d = 0; [unroll] for (int i = 0; i < 4; i++) d = max(d, ev_t_depth.Load(int3(b + int2(i & 1, i >> 1), 0))); return ev_dist(d);
}
/* The particles over the picture, instead of the title's own pass: 16 of their pixels instead of 4, those at this pixel's depth, so that a roof or a car before a fire has a clean edge. x2 = ps_far */
float4 particles(float2 px, float z) {
    float2 q = px * .5 - .5; int2 b = int2(floor(q)), lo = int2(ev_rect.xy * .5 + .5), hi = int2((ev_rect.xy + ev_rect.zw) * .5 + .5) - 1; float2 f = q - b, one = .5 * ev_size.zw * 2, c = (b + 1) * ev_size.zw; float4 any_ = 0;
    [unroll] for (int k = 0; k < 4; k++) any_ += abs(ev_t_p.SampleLevel(ev_linear, c + (float2(k & 1, k >> 1) * 2 - 1) * ev_size.zw, 0)); [branch] if (!any(any_)) return 0;
    float4 r = 0; float sw = 0;
    [unroll] for (int y = -1; y <= 2; y++) [unroll] for (int x = -1; x <= 2; x++) { int3 a = int3(clamp(b + int2(x, y), lo, hi), 0); float2 h = saturate(1 - abs(float2(x, y) - f) * .5); h *= h; float u = (h.x * h.y + 1e-5) / (.004 + abs(ev_x2.Load(a).x - z) / z); r += max(ev_t_p.Load(a), 0) * u; sw += u; }
    return r / sw;
}
float4 ps_scene(float4 p : SV_Position) : SV_Target {
    float3 c = ev_t_light.Load(int3(p.xy, 0)).rgb; float2 a = p.xy * ev_size.zw; float4 v = 0;
    if (ev_u[1].x > 0) {
        v = particles(p.xy, ev_dist(ev_t_depth.Load(int3(p.xy, 0)))); float3 e = 2 * v.rgb; float l = lum(e), hot = saturate((l - ev_u[1].z * saturate(v.a)) / max(l, 1e-4));      /* hot = how much of it is fire and not lit smoke */
        e *= lerp(1, pow(max(l / ev_u[1].w, 1e-3), ev_u[1].y), hot * hot); c = c * (1 - saturate(v.a)) + e;
    } else if (ev_u[0].y > 0) v = ev_t_p.SampleLevel(ev_linear, inside(a, ev_size.zw) * .5, 0);
    if (ev_u[0].y > 0) { float s = saturate(v.a) * saturate(1 - lum(max(v.rgb, 0)) * 4); if (s > 0) c += ev_x1.SampleLevel(ev_linear, inside(a, .5 / AIR * SLIM), 0).rgb * s * ev_u[0].y; }      /* smoke, lit by the fire in it */
    if (ev_u[0].x > 0 && ev_t_depth.Load(int3(p.xy, 0)) < .99998) c = lerp(c, ev_x0.SampleLevel(ev_linear, inside(a, .5 / AIR * SLIM), 0).rgb, ev_u[0].x);
    return float4(c, 1);
}
