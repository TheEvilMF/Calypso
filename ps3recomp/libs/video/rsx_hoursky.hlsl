// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_hoursky.hlsl: the shader of rsx_hoursky.h. The head of rsx_evil_hlsl.h stands before it. The scene's linear light.
 * After a change: python tools/evil_bench/hlsl2h.py libs/video/rsx_hoursky.hlsl g_hsky_text > libs/video/rsx_hoursky_hlsl.h. While working: LD_EVIL_SHADERS=<folder> with this file as hoursky.hlsl. */
#define TIME ev_u[0].x
#define NIGHT ev_u[0].y
#define BRIGHT ev_u[0].z
#define COVER ev_u[0].w     /* how much of the sky the clouds take */
#define SUNC ev_u[1].rgb    /* the light of the sun or the moon as the level has it */
float hash2(float2 p) { float3 q = frac(p.xyx * float3(.1031, .1030, .0973)); q += dot(q, q.yzx + 33.33); return frac((q.x + q.y) * q.z); }
float noise2(float2 p) { float2 i = floor(p), f = p - i; f = f * f * f * (f * (f * 6 - 15) + 10); return lerp(lerp(hash2(i), hash2(i + float2(1, 0)), f.x), lerp(hash2(i + float2(0, 1)), hash2(i + 1), f.x), f.y); }
static const float2x2 TURN = float2x2(1.6, 1.2, -1.2, 1.6);
float fbm(float2 p, int n) { float s = 0, a = .5, w = 0; [loop] for (int i = 0; i < n; i++) { s += a * noise2(p); w += a; a *= .5; p = mul(TURN, p) + 7.7; } return s / w; }
float puffs(float2 p, int n) { float big = fbm(p * .42 + 3.1, 2), b = fbm(p, n); return saturate((b * .72 + big * .5 - (1.0 - COVER * .72)) * 4.2); }
float3 day(float3 d, float3 s) {
    const float up = saturate(d.z), mu = dot(d, s); float3 c = lerp(float3(.105, .27, .74), float3(.23, .47, .93), pow(1 - up, 2.4)); c = lerp(c, float3(.66, .81, .98), pow(1 - up, 7));
    c += float3(1, .86, .62) * (.16 * pow(saturate(mu), 6) + .5 * pow(saturate(mu), 60)); const float disc = smoothstep(.99985, .99994, mu); c += float3(1, .95, .85) * (2.2 * pow(saturate(mu), 900) + 30 * disc);
    if (d.z > .015) {
        const float2 p = d.xy / (d.z + .10) * 1.15 + TIME * float2(.0022, .0011), t = normalize(s.xy + 1e-4) * .16; const float a = puffs(p, 6);
        if (a > 0) {
            const float thick = puffs(p + t, 4) * .6 + puffs(p + t * 2.6, 3) * .4, lit = exp(-2.1 * thick) , rim = pow(saturate(mu), 14) * exp(-3 * a);
            float3 w = lerp(float3(.47, .56, .72), float3(1.28, 1.22, 1.12), saturate(lit * 1.15 - .1)) + float3(1.5, 1.25, .95) * rim; w = lerp(float3(.72, .84, .98), w, smoothstep(0, .22, d.z)); c = lerp(c, w, smoothstep(0, .75, a) * smoothstep(.015, .11, d.z) * .97); } }
    return c;
}
/* w: a pixel, as an angle. A star is round in the sky and about a pixel to each side; made wider it gets fainter by as much (.68: what is still too much of it on the screen after the tone curve), so the sky is as bright as it was. Until 1.1.8 it was .75 of
 * that and up to a fifth of the area towards the edges and corners of the cube the cells lie on: with every step of the camera it fell upon a pixel's middle or beside it, went nearly out and came back, picture by picture, all over the sky (its brightest pixel
 * swung by 48 % at scale 1.5 and 2, now 13 and 15; at 3, 45 and 22). The cells get smaller towards the edges, up to five to the same piece of sky: as many of them are left out, so it is equally full everywhere. The nearest four cells are looked at, so no
 * star is cut off at the border of its cell. */
float3 stars(float3 d, float w) {
    float3 c = 0; const float3 a = abs(d); const int face = a.x > a.y && a.x > a.z ? 0 : a.y > a.z ? 1 : 2; const float2 q = face == 0 ? d.yz / a.x : face == 1 ? d.xz / a.y : d.xy / a.z; const float up = face == 0 ? sign(d.x) : face == 1 ? sign(d.y) : sign(d.z), side = 1 + 4 * face + up;
    [unroll] for (int k = 0; k < 2; k++) { const float n = k ? 46 : 110, least = k ? .00065 : .00045, size = max(w * 1.15, least), thin = max(w * .75, least) / size; const float2 g = q * n, first = floor(g - .5);
        [unroll] for (int j = 0; j < 4; j++) { const float2 i = first + float2(j & 1, j >> 1); const float m = hash2(i + side * 5.1 + 77 * (k + 1)); [branch] if (m >= (k ? .93 : .84)) {
            const float2 h = float2(hash2(i + side * 31.7 + k * 9), hash2(i.yx + side * 17.3 + 4)), z = (i + .2 + .6 * h) / n; if (any(abs(z) > 1 - .8 / n) || hash2(i.yx + side * 11.3 + 51) > pow(1 + dot(z, z), -1.5)) continue;      /* over the edge of the cube's side nobody would draw its other half */
            const float3 v = d - normalize(face == 0 ? float3(up, z) : face == 1 ? float3(z.x, up, z.y) : float3(z, up)); const float power = pow(saturate((m - (k ? .93 : .84)) / (k ? .07 : .16)), 6) * (k ? 4.2 : 1.5) + .05;
            c += lerp(float3(.72, .84, 1.2), float3(1.15, .95, .78), h.x) * power * .68 * thin * thin * exp(-dot(v, v) / (size * size)) * (.8 + .2 * sin(TIME * (2 + 5 * h.y) + 40 * h.x)); } } }
    return c;
}
float night_clouds(float3 d) { return d.z > .015 ? smoothstep(.06, 1, puffs(d.xy / (d.z + .12) * .95 + TIME * float2(.0026, .0009) + 40, 5)) * smoothstep(.015, .16, d.z) : 0; }
static const float MOON = 1.35 * .0174533;
float3 night(float3 d, float3 s) {
    const float up = saturate(d.z), mu = dot(d, s), x = acos(clamp(mu, -1, 1)) / MOON; float3 c = lerp(float3(.0065, .0115, .034), float3(.015, .024, .052), pow(1 - up, 3)) + float3(.30, .38, .55) * (.10 * exp(-x * .10) + .30 * exp(-x * .55));
    const float3 band = normalize(float3(.55, -.35, .76)); c += float3(.020, .024, .036) * exp(-pow(dot(d, band) * 3.6, 2)) * (.35 + .9 * fbm(d.xy * 3.1 + d.z * 2 + 5, 4)) * up;
    const float a = night_clouds(d), near_ = .16 * pow(saturate(mu), 4) + .95 * pow(saturate(mu), 90); return lerp(c, float3(.012, .017, .031) + float3(.42, .50, .66) * near_ * (.18 + 1.2 * exp(-2.4 * a) * saturate(a * 4)), a * .9);
}
/* stars and the moon itself come later, behind the title's blur of all that is far and in front of the upscaler: small and sharp. Not over fire and smoke */
/* three players: the fourth quarter of the screen has no picture of the level; nothing of ours belongs there. ev_eye.w: how many quarters */
bool nobody() { if (ev_eye.w < 2.5) return false; [loop] for (int i = 0; i < 12; i++) if (ev_t_depth.Load(int3(ev_rect.xy + ev_rect.zw * float2(.2 + .2 * (i & 3), .95 - .2 * (i >> 2)), 0)) < .99999) return false; return true; }
float4 ps_stars(float4 p : SV_Position) : SV_Target {
    const int3 at = int3(p.xy, 0); float4 c = ev_t_light.Load(at); const float3 d = normalize(ev_world(p.xy, .9999) - ev_eye.xyz), s = -ev_sun.xyz; const float wide = max(length(fwidth(d)) * .6, 1e-5); [branch] if (ev_t_depth.Load(at) < .99999 || d.z < .01 || nobody()) return c; float3 st = stars(d, wide);
    const float x = acos(clamp(dot(d, s), -1, 1)) / MOON, top = max(c.r, max(c.g, c.b)), open_ = saturate(1 - night_clouds(d) * 1.5), clear_ = x < 6 ? 1 : saturate(1.5 - top * 5 / BRIGHT) * smoothstep(.002, .007, top / BRIGHT);
    const float3 band = normalize(float3(.55, -.35, .76)); st *= (.45 + .9 * exp(-pow(dot(d, band) * 3.6, 2))) * smoothstep(.02, .22, d.z) * smoothstep(1.4, 9, x); c.rgb += st * (open_ * clear_ * BRIGHT);
    if (x < 1.05) { const float3 e = normalize(cross(s, float3(0, 0, 1))), f = cross(e, s); const float2 q = float2(dot(d, e), dot(d, f)) / MOON; const float z = sqrt(saturate(1 - dot(q, q))), sea = smoothstep(.42, .62, fbm(q * 1.7 + 11, 4));
        c.rgb = lerp(c.rgb, max(c.rgb, float3(1.75, 1.72, 1.6) * (.62 + .38 * z) * lerp(1, .56, sea) * BRIGHT), smoothstep(1.03, .97, x) * open_); }
    return c;
}
/* Smoke, steam and dust in the title's picture of them have a brightness of their own: what the makers gave it for the level's own hour. In our night a cloud of dust shone like a lamp. ev_u[0].x: what is left of it. Fire, sparks and what glows (brighter
 * than smoke can be, or as red or blue as a flame) stay as they are */
float4 ps_smoke(float4 p : SV_Position) : SV_Target {
    const float4 c = ev_t_p.Load(int3(p.xy, 0)); const float3 e = 2 * max(c.rgb, 0); const float l = dot(e, float3(.3, .59, .11)), t = max(e.r, max(e.g, e.b)), k = 1 - min(e.r, min(e.g, e.b)) / max(t, 1e-4);
    const float own = saturate((l - ev_u[0].y * saturate(c.a) * lerp(1, .12, smoothstep(.62, .88, k))) / max(l, 1e-4)); return float4(c.rgb * lerp(ev_u[0].x, 1, saturate(own * 1.6)), c.a);
}
float4 ps_back(float4 p : SV_Position) : SV_Target { return ev_x0.Load(int3(p.xy, 0)); }
float4 ps_sky(float4 p : SV_Position) : SV_Target {
    const int3 at = int3(p.xy, 0); const float4 c = ev_t_light.Load(at); [branch] if (ev_t_depth.Load(at) < .99999 || nobody()) return c;
    const float3 d = normalize(ev_world(p.xy, .9999) - ev_eye.xyz); float3 k; [branch] if (NIGHT > 0) k = night(d, -ev_sun.xyz); else k = day(d, -ev_sun.xyz);
    return float4(k * BRIGHT * (1 + (ev_noise(floor(p.xy) + .5) - .5) * .03), c.a);
}
