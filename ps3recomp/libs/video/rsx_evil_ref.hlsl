/* rsx_evil_ref.hlsl: contact and reflections of Evil HD (rsx_evil_ref.h says which pass runs when). In front of it stands g_ev_head (rsx_evil_hlsl.h).
 * After a change: tools/evil_bench/text.py rsx_evil_ref (makes rsx_evil_ref_hlsl.h, which is what the program holds).
 * A cell is one pixel of the working pictures, ev_u[0].x pixels of the scene wide: they are about 1280x704 whatever the scale. */
#define CELL   ev_u[0].x                    /* pixels of the scene in a cell, one way */
#define AO_R   ev_u[1].x                    /* how far something can darken: feet */
#define AO_POW max(ev_u[1].y, .001)
#define BOUNCE ev_u[1].z
#define AO_ALL ev_u[1].w                    /* how much of the contact also counts for the sun's light */
#define R_ALL  ev_u[2].x                    /* reflections as a whole */
#define R_ENV  ev_u[2].y                    /* the level's reflection picture where the screen has nothing */
#define R_COAT ev_u[2].z                    /* clear coat of the cars */
#define R_DAMP ev_u[2].w                    /* how much smoother a dark spot of a floor is */
#define SHOW   ev_u[3].x                    /* for looking: 1 contact, 2 reflections alone, 3 what was hit, 4 bounce, 5 what they add, 6 the title's own picture, 7 the balance, 8 gloss */
#define R_LEN  ev_u[3].y                    /* the longest way of a reflected ray: feet */
#define R_KEEP ev_u[3].z
#define R_SHARP ev_u[3].w                   /* exponents times this */
#define AO_CAR ev_u[4].x                   /* how much of the contact counts on cars: their backs are dark enough */
#define AO_OPEN ev_u[4].y                  /* what the corners lose the open faces get */
#define R_BUMP ev_u[4].z                   /* cells that a normal of its own moves the reflection */
#define R_LACK ev_u[4].w                   /* what a clear coat gives back straight on */
#define R_SKY ev_u[5].x                    /* the level's reflection picture on a clear coat */
#define SMALLEST ev_u[5].y
#define R_LAMPS ev_u[5].z                  /* lit windows and signs */
#define R_PALE ev_u[5].w                   /* how much a pale dry floor gives back, against a dark one */
#define R_WET ev_u[6].x                    /* how much darker a smooth floor is by itself: what it mirrors it does not scatter (wet stone is darker than dry stone) */
#define R_MOST ev_u[6].y                   /* the brightest a reflection gets: bright ones are pressed together below it */
#define R_FADE ev_u[6].z                   /* feet after which a rough floor shows less of a thing: near its foot the reflection is the strongest */
#define R_GLOW ev_u[6].w                   /* ... but never brighter than this for it */
#define EVEN   ev_u[7].x                    /* what Evil HD adds without standing out is no light but a grey veil: below this share of the picture's brightness it is taken back */
#define EVEN_TO ev_u[7].z                 /* ... by day the picture is bright, but its shade is not: brighter than this counts no more */
#define KEEP   ev_u[7].y                    /* how bright the picture as a whole shall be, against the title's (1 = as bright) */
#define HOLD   ev_u[7].w                    /* that is held: what Evil HD brings is taken from all of the picture, from its dark more than from its bright (black stays black, lamps and fire stay bright). Measured as l / (l + this * the mean): a small number counts the dark for more */
#define RATE   ev_u[8].x                    /* ... and how fast (share a frame) */
#define AO_LEAST ev_u[8].z                  /* the title has a contact shadow of its own, and it stays: ours makes it deeper, never lighter, and at most by this much. Leaves keep the title's: a tree is all corners */
#define AO_TITLE ev_u[8].w                  /* 1: the title's stands in ev_t_shadow (ps_over) */
#define AO_ADDED ev_u[9].x                  /* how much of the contact counts for light that Evil HD has added: under a car no fire shines */
#define DAY_GREY ev_u[9].y                  /* by day a dry floor takes brightness from what it mirrors and hardly any of its colour */
#define SHADE    ev_u[9].z                  /* how much brighter the sun's shadows may become without a fire's light */
#define NIGHT    ev_u[9].w                  /* how much more smooth floors show at night */
#define PAINT    ev_u[10].x                 /* sky and horizon on a car's paint by day */
#define SNOW   ev_u[10].y                    /* 1: snow lies in this picture, and ev_t_motion holds how thick (a, ps_lie of rsx_snowfall.hlsl; ps_over) */
#define RAIN   ev_u[10].z                    /* 1: it rains: wet paint keeps its colour, the wide band of a bright grey sky would lie on it as a white film */
#define WALL   ev_u[11].x                    /* 1: dull upright walls mirror nothing of the screen's sky and edge (dull_wall) */
#define FLAT   ev_u[10].w                    /* 1: an hour or a weather was chosen: the level's one picture is another level's then, full of lamps that burn nowhere here. A dark smooth place of a road came over the 900 from which on a surface was taken for a clear coat, and showed them, four times as bright: sandy patches on the ground. Then only what is a thing has a coat, and stone takes no more than the picture's colour */
#define LEAST  ev_u[8].y                    /* ... and never darker than this */
#define COAT_E 1800.0
#define SKY    20000.0
TextureCube<float4> ev_cube : register(t16);
static const float PI = 3.14159265;

/* ---- where things are, from the eye: feet along the view and a ray for every pixel ---- */
struct rays { float3 o, x, y; };
rays ray_set()
{
    float4 a = mul(float4(0, 0, .9, 1), ev_world_of), b = mul(float4(1, 0, .9, 1), ev_world_of), c = mul(float4(0, 1, .9, 1), ev_world_of); const float d = ev_dist(.95); rays r;
    r.o = (a.xyz / a.w - ev_eye.xyz) / d; r.x = (b.xyz / b.w - ev_eye.xyz) / d - r.o; r.y = (c.xyz / c.w - ev_eye.xyz) / d - r.o; return r;
}
float3 ray_at(rays r, float2 px) { const float2 n = ev_ndc(px); return r.o + n.x * r.x + n.y * r.y; }
float2 cell_px(int2 c) { return (float2(c) + .5) * CELL; }
int4 cell_view() { return int4(floor(ev_rect.xy / CELL + .5), ceil((ev_rect.xy + ev_rect.zw) / CELL - .01) - 1); }     /* the first and the last cell of this view */
float hash4(int2 c) { static const uint t[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 }; return (t[(c.x & 3) + (c.y & 3) * 4] + .5) / 16.0; }

/* ---- 1. what is in a cell: its distance (one of its pixels), the mean normal and the gloss that is left of a rough normal map ---- */
RWTexture2D<float4> prep_z : register(u0);
RWTexture2D<float4> prep_n : register(u1);
/* what a surface is to a mirror: x = the highlight's exponent, y = how much of the reflection it gives back. The title's gloss is the ground of it. A dark spot of a hard floor (oil, damp, tyre marks) is
 * smoother than the dry pale stone around it, so a reflection is broken by the texture; clean paint of a car has a clear coat, its rust (a low gloss) has none */
struct face { float e, gives, coat, wet; };
face face_of(float a, float3 albedo2, float3 n, bool thing)
{
    face f; f.e = 0; f.gives = 1; f.coat = f.wet = 0; if (a < .2) return f;
    f.e = ev_gloss(a) * R_SHARP; const float l = dot(ev_lin(albedo2) * .5, float3(.3, .59, .11));
    if (thing) { f.coat = smoothstep(.42, .60, a) * R_COAT; f.e = lerp(f.e, COAT_E, saturate(f.coat)); }
    else { const float dark = 1 - smoothstep(.02, .22, l), floor_ = saturate(n.z * 4 - 3) * smoothstep(.40, .50, a); f.e *= 1 + R_DAMP * dark * dark * floor_; f.gives = lerp(1, lerp(R_PALE, 1.2, dark), floor_); f.wet = dark * dark * floor_; f.gives *= lerp(.7, 1, saturate(n.z * 4 - 3)); }     /* walls less: they stand in the dark for a reason */
    return f;
}
bool thing_at(int2 p) { return ev_thing(ev_t_number.Load(int3(p, 0)).g); }      /* a car, a pickup, a person: not the world, and not a piece of the world that has one of our numbers for a frame (DLSS, FSR, XeSS): it got a car's clear coat and stood there pale */
/* drivers and gunners: one gloss (135 of 255) all over, where a car's comes from its picture. Skin and cloth mirror nothing */
bool person_at(int2 p, float a) { const float4 q = float4(ev_t_spec.Load(int3(p + int2(3, 0), 0)).a, ev_t_spec.Load(int3(p - int2(3, 0), 0)).a, ev_t_spec.Load(int3(p + int2(0, 3), 0)).a, ev_t_spec.Load(int3(p - int2(0, 3), 0)).a); return abs(a * 255 - 135) < .5 && dot(abs(q * 255 - 135) < .5 ? 1 : 0, 1) > 1.5; }

[numthreads(8, 8, 1)] void cs_prep(uint2 id : SV_DispatchThreadID)
{
    const int4 V = cell_view(); const int2 c = V.xy + int2(id); if (any(c > V.zw)) return;
    const int n = (int)CELL; const int2 p0 = c * n; const int2 last = int2(ev_rect.xy + ev_rect.zw) - 1; const bool nearest = ((c.x + c.y) & 1) != 0; float zb = nearest ? 2 : -1; int2 at = p0;
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) { const int2 q = min(p0 + int2(x, y), last); const float d = ev_t_depth.Load(int3(q, 0)); if (nearest ? d < zb : d > zb) { zb = d; at = q; } }
    if (zb > .999995) { prep_z[c] = 25000; prep_n[c] = float4(0, 0, 1, 0); return; }
    const float z = ev_dist(zb); float3 s = 0; float w = 0; const float3 n0 = ev_t_normal.Load(int3(at, 0)).xyz * 2 - 1;
    for (int j = -1; j <= n; j++) for (int i = -1; i <= n; i++) { const int2 q = clamp(p0 + int2(i, j), int2(ev_rect.xy), last); const float k = abs(ev_dist(ev_t_depth.Load(int3(q, 0))) - z) < z * .02 ? 1 : 0; s += k * (ev_t_normal.Load(int3(q, 0)).xyz * 2 - 1); w += k; }
    s = w > 0 ? s / w : n0; const float l = clamp(length(s), .05, 1); const float3 N = s / l;
    const float4 C = ev_t_spec.Load(int3(at, 0)); const bool thing = thing_at(at); float e = thing && person_at(at, C.a) ? 0 : face_of(C.a, ev_t_albedo.Load(int3(at, 0)).rgb, N, thing).e; e = e * l / (l + e * (1 - l));      /* a rough normal map scatters: Toksvig */
    prep_z[c] = z; prep_n[c] = float4(N, e);
}

/* ---- 1b. the surface as a mirror sees it: its normal over 8x8 cells of one plane. The fine normals would throw every ray another way (noise); their scatter goes into the gloss,
 * and their direction moves the finished reflection about in ps_over ---- */
[numthreads(8, 8, 1)] void cs_plane(uint2 id : SV_DispatchThreadID)
{
    const int4 V = cell_view(); const int2 c = V.xy + int2(id); if (any(c > V.zw)) return;
    const float z = ev_x0.Load(int3(c, 0)).x; const float4 n = ev_x1.Load(int3(c, 0)); prep_z[c] = n; if (z > SKY || n.w < 4) return;
    const rays R = ray_set(); const float3 P = ray_at(R, cell_px(c)) * z; const float tol = 1 / (.05 + z * .012); float3 s = n.xyz * .5; float e = n.w * .5, w = .5;
    [unroll] for (int y = -3; y <= 3; y += 2) [unroll] for (int x = -3; x <= 3; x += 2) {
        const int2 q = clamp(c + int2(x, y), V.xy, V.zw); const float4 m = ev_x1.Load(int3(q, 0)); const float3 Q = ray_at(R, cell_px(q)) * ev_x0.Load(int3(q, 0)).x - P;
        const float k = saturate(1.5 - abs(dot(Q, n.xyz)) * tol) * saturate(dot(n.xyz, m.xyz) * 3 - 1.7) * (m.w >= 4 ? 1 : 0); s += m.xyz * k; e += m.w * k; w += k;
    }
    s /= w; e /= w; const float l = clamp(length(s), .05, 1); prep_z[c] = float4(s / l, max(4, e * l / (l + e * (1 - l) * .5)));
}

/* ---- 2. the picture for reflections and bounced light: the solid scene with smoke and fire over it, in four sizes ---- */
RWTexture2D<float4> out0 : register(u0);
RWTexture2D<float4> out1 : register(u1);
[numthreads(8, 8, 1)] void cs_colour(uint2 id : SV_DispatchThreadID)
{
    const int4 V = cell_view(); const int2 c = V.xy + int2(id); if (any(c > V.zw)) return;
    const float2 p = cell_px(c), lo = ev_rect.xy + 1, hi = ev_rect.xy + ev_rect.zw - 1; float3 l = 0; const float o = max(CELL * .25, 0);
    [unroll] for (int i = 0; i < 4; i++) l += min(ev_t_light.SampleLevel(ev_linear, clamp(p + float2(i & 1 ? o : -o, i & 2 ? o : -o), lo, hi) * ev_size.zw, 0).rgb, 40) * .25;
    float w, h; ev_t_p.GetDimensions(w, h); const float4 q = ev_t_p.SampleLevel(ev_linear, clamp(p * .5, lo * .5 + .5, hi * .5 - .5) / float2(w, h), 0);
    out0[c] = float4(min(max(l, 0) * (1 - saturate(q.a)) + 2 * max(q.rgb, 0), 40), 1);
}
[numthreads(8, 8, 1)] void cs_smaller(uint2 id : SV_DispatchThreadID)     /* ev_x0 -> half its size, 4x4 pixels each */
{
    float w, h, W, H; ev_x0.GetDimensions(W, H); out0.GetDimensions(w, h); const float2 s = float2(W, H) * ev_size.zw, t = float2(w, h) * ev_size.zw; const int2 c = int2(ev_rect.xy * t + .5) + int2(id);
    const float2 p = (float2(c) + .5) * s / t, lo = ev_rect.xy * s + .5, hi = (ev_rect.xy + ev_rect.zw) * s - .5; if (any(float2(c) >= (ev_rect.xy + ev_rect.zw) * t)) return; float4 a = 0;
    [unroll] for (int i = 0; i < 4; i++) a += ev_x0.SampleLevel(ev_linear, clamp(p + float2(i & 1 ? 1 : -1, i & 2 ? 1 : -1), lo, hi) / float2(W, H), 0) * .25;
    a.a = 0; if (SMALLEST > .5) { [unroll] for (int j = 0; j < 15; j++) a.a += min(dot(ev_x0.SampleLevel(ev_linear, lerp(lo, hi, float2((j % 5) + .5, (j / 5) + .5) / float2(5, 3)) / float2(W, H), 0).rgb, float3(.3, .59, .11)), .6) / 15; }     /* how bright it is here, the same number everywhere */
    out0[c] = a;
}

/* ---- 3. contact: how much of the half sphere over a point is open, and what the closed part of it sends ---- 
 * Two slices through the view ray a cell, both ways, six steps each that grow with the square: the first ones are the tyre on the road, the last ones the car over it. The 16 cells of a 4x4 block look 16 ways. */
#define SLICES 2
#define STEPS 6
[numthreads(8, 8, 1)] void cs_contact(uint2 id : SV_DispatchThreadID)
{
    const int4 V = cell_view(); const int2 c = V.xy + int2(id); if (any(c > V.zw)) return;
    const float z = ev_x0.Load(int3(c, 0)).x; if (z > SKY) { out0[c] = float4(0, 0, 0, 1); return; }
    const rays R = ray_set(); const float3 P = ray_at(R, cell_px(c)) * z, Vd = -normalize(P); const float3 N = ev_x1.Load(int3(c, 0)).xyz;
    const float rad = AO_R * (1 + z * .010), perfoot = ev_rect.z / CELL * .5 / length(R.x) / z; float reach = min(rad * perfoot, 150); if (reach < 2) { out0[c] = float4(0, 0, 0, 1); return; }
    const float u = hash4(c), v = hash4(int2(c.y + 1, c.x + 2)); const float3 sx = normalize(R.x), sy = -normalize(R.y); float open = 0; float3 sent = 0; float ws = 0;
    float cw, ch; ev_x2.GetDimensions(cw, ch); const float2 ck = CELL * ev_size.zw;
    [unroll] for (int s = 0; s < SLICES; s++) {
        const float f = (s + u) * PI / SLICES; float2 d; sincos(f, d.y, d.x); const float3 D = d.x * sx + d.y * sy;            /* the slice: D on the screen (y down) and the way to the eye */
        const float3 T = D - dot(D, Vd) * Vd, ax = normalize(cross(T, Vd)); const float3 Np = N - ax * dot(N, ax); const float nl = max(length(Np), 1e-3); const float3 Td = normalize(T);
        const float g = (dot(Np, Td) < 0 ? -1 : 1) * acos(clamp(dot(Np, Vd) / nl, -1, 1)); float hz[2];
        [unroll] for (int k = 0; k < 2; k++) {
            const float sg = k ? 1 : -1; const float low = cos(clamp(g + sg * PI * .5, -PI, PI)); float best = low; float3 got = 0; float dn = sin(sg * g);
            [unroll] for (int i = 0; i < STEPS; i++) {
                const float t = (i + v) / STEPS; const float2 q = float2(c) + .5 + sg * d * (t * t * reach + 1.0); const int2 qi = int2(floor(q)); if (any(qi < V.xy) || any(qi > V.zw)) break;
                const float zs = ev_x0.Load(int3(qi, 0)).x; const float3 Q = ray_at(R, cell_px(qi)) * zs - P; const float l2 = dot(Q, Q), l = sqrt(l2);
                const float w = saturate(1.3 - 1.3 * l2 / (rad * rad)); const float h = lerp(low, dot(Q, Vd) / max(l, 1e-4), w);
                if (h > best) {
                    const float3 L = Q / max(l, 1e-4); const float add = (h - best); const float3 col = ev_x2.SampleLevel(ev_linear, (float2(qi) + .5) * ck, 0).rgb;
                    got += min(col, 4) * add * saturate(dot(N, L)) * w; best = h;
                }
            }
            hz[k] = sg * acos(clamp(best, -1, 1)); sent += got * nl;
        }
        const float h0 = g + max(hz[0] - g, -PI * .5), h1 = g + min(hz[1] - g, PI * .5);
        open += nl * .25 * (-cos(2 * h0 - g) + cos(g) + 2 * h0 * sin(g)) + nl * .25 * (-cos(2 * h1 - g) + cos(g) + 2 * h1 * sin(g)); ws += 1;
    }
    out0[c] = float4(sent / (2 * SLICES), saturate(open / SLICES));
}

/* ---- 4. reflections: one ray a cell, 16 ways in a 4x4 block, spread as the surface's gloss spreads them ---- */
float3 half_way(float2 r, float alpha, float3 N)
{
    const float a2 = alpha * alpha, ct = sqrt((1 - r.x) / (1 + (a2 - 1) * r.x)), st = sqrt(max(0, 1 - ct * ct)), ph = 2 * PI * r.y; float s, k; sincos(ph, s, k);
    const float3 up = abs(N.z) < .9 ? float3(0, 0, 1) : float3(0, 1, 0), t = normalize(cross(up, N)), b = cross(N, t); return normalize(t * (st * k) + b * (st * s) + N * ct);
}
float3 colour_at(float2 cell, float mip)
{
    const float2 uv = cell * CELL * ev_size.zw; mip = clamp(mip, 0, 3); const int m = (int)mip; const float f = mip - m; float3 a, b;
    [branch] if (m == 0) { a = ev_x2.SampleLevel(ev_linear, uv, 0).rgb; b = ev_x3.SampleLevel(ev_linear, uv, 0).rgb; }
    else if (m == 1) { a = ev_x3.SampleLevel(ev_linear, uv, 0).rgb; b = ev_x4.SampleLevel(ev_linear, uv, 0).rgb; }
    else { a = ev_x4.SampleLevel(ev_linear, uv, 0).rgb; b = ev_x5.SampleLevel(ev_linear, uv, 0).rgb; }
    return lerp(a, b, m == 3 ? 1 : f);
}
float3 level_picture(float3 r, float e, float bright)      /* the title's reflection picture of this level. It is one for the whole map, so under a roof or in a dark yard it would shine wrongly: it only says how the light is spread, how much there is says the screen */
{
    float w, h, n; ev_cube.GetDimensions(0, w, h, n); if (w < 8) return bright;
    float3 c = ev_lin(ev_cube.SampleLevel(ev_linear, r, max(FLAT > 0 && e < 900 ? 5 : 0, log2(w * 1.73) - .5 * log2(e + 1) - (e > 900 ? 2.6 : 1.5))).rgb); const float3 all_ = ev_lin(ev_cube.SampleLevel(ev_linear, r, 7).rgb) * .5 + ev_lin(ev_cube.SampleLevel(ev_linear, -r, 7).rgb) * .5; const float3 L = float3(.3, .59, .11);
    if (e > 900) c *= 1 + 3 * smoothstep(.25, .8, dot(c, L));      /* its lamps and windows end at white: on a clear coat they are lights again */
    return lerp(dot(c, L), c, .6) * min(bright / max(dot(all_, L), .01), 1.5);
}
#define RAY 20
float day_now() { return ev_sun.w * smoothstep(.45, .9, dot(ev_suncol.rgb, float3(.3, .59, .11))); }      /* 1 = the sun shines, 0 = night */
/* A dull upright wall (brick, plaster, stone) shows no picture of what it mirrors, only how bright it is out there. The sky and the picture's edge changed that with every turn of the camera: sunlit patches on a wall
 * faded while one looked round. So there it gets neither from the screen, and the level's own picture in a strength that hangs on day and night alone. 1 = such a wall, 0 = floors, roofs, glass, metal, cars */
float dull_wall(float4 ne, bool thing) { return thing ? 0 : (1 - smoothstep(.35, .7, abs(ne.z))) * (1 - smoothstep(60, 200, ne.w)); }
float4 ps_mirror(float4 pos : SV_Position) : SV_Target
{
    const int2 c = int2(pos.xy); const float z = ev_x0.Load(int3(c, 0)).x; if (z > SKY) return 0;
    const float4 ne = ev_x1.Load(int3(c, 0)); float e = ne.w; [branch] if (e < 4) return 0; if (FLAT > 0 && e > 899 && !thing_at(int2(cell_px(c)))) e = 899;
    const int4 V = cell_view(); const rays R = ray_set(); const float3 ray = ray_at(R, cell_px(c)), P = ray * z, I = normalize(ray); float3 N = ne.xyz; const float nv = dot(N, -I); if (nv < .02) N = normalize(N - I * (.02 - nv));
    const float u = hash4(c), v = hash4(int2(c.y + 2, c.x + 1)); const float alpha = sqrt(2 / (e + 2)); const float3 H = half_way(float2(u * .9, v), alpha, N); float3 r = reflect(I, H); const float rn = dot(r, N); if (rn < .03) r = normalize(r + N * (.03 - rn));
    /* the way of the ray on the screen: straight there, 1/distance even along it */
    const float3 S = ev_eye.xyz + P + N * (.02 + z * .0015); const float4 q0 = mul(float4(S, 1), ev_clip), dq = mul(float4(r, 0), ev_clip); float len = R_LEN; if (dq.w < 0) len = min(len, (q0.w - max(1.5, q0.w * .1)) / -dq.w);
    const float4 q1 = q0 + dq * len; const float2 hs = ev_rect.zw / CELL * .5, mid = ev_rect.xy / CELL + hs; const float2 a = mid + float2(q0.x, -q0.y) / q0.w * hs, b = mid + float2(q1.x, -q1.y) / q1.w * hs; const float ka = 1 / q0.w, kb = 1 / q1.w;
    const float2 d = b - a; float most = 1; { const float2 lim = d > 0 ? float2(V.zw) + 1 - a : float2(V.xy) - a; const float2 m = abs(d) > 1e-3 ? lim / d : 1e9; most = saturate(min(m.x, m.y)); }
    const float px = length(d) * most; float hit = 0, sh = 0; const float wall = WALL * dull_wall(ne, thing_at(int2(cell_px(c)))), bright = lerp(ev_x5.SampleLevel(ev_linear, (ev_rect.xy + ev_rect.zw * .5) * ev_size.zw, 0).a, lerp(.018, .13, day_now()), wall); float3 all_ = level_picture(r, e, bright); float before = 0, zb = z;
    [branch] if (px > 1.5) {
        const float jit = hash4(int2(c.x + 1, c.y + 3)); const int n = RAY; float s0 = 0; const float bias = z * .004 + .03;
        [loop] for (int i = 0; i < n; i++) {
            float t = (i + .3 + jit * .7) / n; t = most * t * lerp(t, 1, .35); const float2 q = a + d * t; const float zr = 1 / lerp(ka, kb, t), zs = ev_x0.Load(int3(q, 0)).x;
            const float gap = zr - zs; if (gap > bias && gap < max(abs(zr - zb) * 1.2, 1.2 + zr * .02)) {
                float lo = s0, hi = t; [unroll] for (int j = 0; j < 5; j++) { const float m = (lo + hi) * .5; const float zm = 1 / lerp(ka, kb, m); if (zm - ev_x0.Load(int3(a + d * m, 0)).x > bias * .5) hi = m; else lo = m; }
                const float2 qh = a + d * hi; const float zh = 1 / lerp(ka, kb, hi), zo = ev_x0.Load(int3(qh, 0)).x; if (abs(zh - zo) < 1.0 + zh * .015) { hit = 1; sh = hi; zb = zo; break; }
            }
            s0 = t; zb = zr;
        }
        if (!hit) { const float2 q = a + d * most * .995; if (kb < 1.0 / (R_LEN * .2) && ev_x0.Load(int3(q, 0)).x > SKY) { hit = most > .999 ? 1 : 0; sh = most * .995; zb = 25000; } }      /* it ends in the sky that is on the screen */
    }
    float3 col = all_ * (e > 900 ? R_SKY : R_ENV);
    {   /* a ray that leaves the picture on its way forward: what is at the edge there goes on outside, more or less */
        const float2 lim = float2(6, 6), q = clamp(a + d * most, V.xy + lim, V.zw - lim); const float onward = saturate(dot(r, normalize(R.o)) * 3 + .2); col = lerp(col, min(colour_at(q, 3), bright * 3), onward * .85 * (1 - wall));
        col = lerp(col, min(colour_at(a, 3), bright * 2) * .6, saturate(-r.z * 3)); }      /* downward there is the ground it stands on */
    [branch] if (hit) {
        const float2 q = a + d * sh; const float along = zb > SKY ? R_LEN : length(ray_at(R, q * CELL) * zb - P); const float wide = along * alpha * .30 / zb * ev_rect.z / CELL * .5 / length(R.x);
        const float2 edge = min(q - V.xy, V.zw + 1 - q) / (float2(V.zw - V.xy) + 1); hit = saturate(edge.x * 14) * saturate(edge.y * 14) * saturate(1.6 - 1.6 * dot(r, -I) - .2);
        const bool near_ = e < 900 && zb < SKY && thing_at(int2(q * CELL)); float3 there = colour_at(q, max(log2(max(wide, 1)), near_ ? 2 : 0)); if (near_) there *= .3;      /* smoke and fire have no depth: in front of a car they seem to be on it */
        /* lit windows, signs and lamp heads are painted hardly brighter than a pale wall in the title: what stands out from the picture counts for more, what shines by itself is bright enough */
        const float l = dot(there, float3(.3, .59, .11)), over = l / max(bright, .004); there *= (1 + clamp(R_GLOW / max(l, 1e-3) - 1, 0, R_LAMPS) * (near_ ? 0 : smoothstep(2.2, 6, over))) / (1 + .3 * l); hit *= e > 900 || zb > SKY ? 1 : lerp(.3, 1, exp(-along / R_FADE)); if (zb > SKY) hit *= 1 - wall; col = lerp(col, there, hit);
    }
    col = min(col, 12); return float4(col, hit);
}

/* ---- 5. both smoothed over the block of 16 cells, not across an edge ---- */
[numthreads(8, 8, 1)] void cs_smooth(uint2 id : SV_DispatchThreadID)
{
    const int4 V = cell_view(); const int2 c = V.xy + int2(id); if (any(c > V.zw)) return;
    const float z = ev_x0.Load(int3(c, 0)).x; if (z > SKY) { out0[c] = float4(0, 0, 0, 1); out1[c] = 0; return; } const float4 n = ev_x1.Load(int3(c, 0)); const rays R = ray_set(); const float3 P = ray_at(R, cell_px(c)) * z; const float tol = 1 / (.02 + z * .006);
    float4 a = 0, m = 0; float wa = 0, wm = 0;
    [unroll] for (int y = -2; y <= 1; y++) [unroll] for (int x = -2; x <= 1; x++) {
        const int2 q = clamp(c + int2(x, y), V.xy, V.zw); const float zq = ev_x0.Load(int3(q, 0)).x; const float4 nq = ev_x1.Load(int3(q, 0)); const float3 Q = ray_at(R, cell_px(q)) * zq - P;
        const float flat_ = saturate(1.5 - abs(dot(Q, n.xyz)) * tol), w = flat_ * saturate(dot(n.xyz, nq.xyz) * 4 - 2.6) + 1e-4, wr = nq.w >= 4 ? flat_ * pow(saturate(dot(n.xyz, nq.xyz)), 24) + 1e-4 : 1e-6;
        a += ev_x2.Load(int3(q, 0)) * w; wa += w; const float4 r = ev_x3.Load(int3(q, 0)); const float k = wr / (1 + dot(r.rgb, .33)); m += r * k; wm += k;
    }
    out0[c] = a / wa; out1[c] = m / wm;
}

/* ... the reflections once more, the other way about (two boxes of four make a round one: no steps at the edge of a bright reflection) */
[numthreads(8, 8, 1)] void cs_smooth2(uint2 id : SV_DispatchThreadID)
{
    const int4 V = cell_view(); const int2 c = V.xy + int2(id); if (any(c > V.zw)) return;
    const float z = ev_x0.Load(int3(c, 0)).x; const float4 n = ev_x1.Load(int3(c, 0)), own = ev_x2.Load(int3(c, 0)); if (z > SKY) { out0[c] = own; return; } const rays R = ray_set(); const float3 P = ray_at(R, cell_px(c)) * z; const float tol = 1 / (.02 + z * .006);
    float4 m = 0; float wm = 0;
    [unroll] for (int y = -1; y <= 2; y++) [unroll] for (int x = -1; x <= 2; x++) {
        const int2 q = clamp(c + int2(x, y), V.xy, V.zw); const float4 nq = ev_x1.Load(int3(q, 0)); const float3 Q = ray_at(R, cell_px(q)) * ev_x0.Load(int3(q, 0)).x - P;
        const float k = nq.w >= 4 ? saturate(1.5 - abs(dot(Q, n.xyz)) * tol) * pow(saturate(dot(n.xyz, nq.xyz)), 24) + 1e-4 : 1e-6; m += ev_x2.Load(int3(q, 0)) * k; wm += k;
    }
    out0[c] = m / wm;
}

/* ---- 6. over the scene, at its full size ---- */
float3 sent_back(float3 f0, float e, float nv)      /* how much of what comes from there goes to the eye, all directions together (Karis' fit of the usual table) */
{
    const float rough = sqrt(sqrt(2 / (e + 2))); const float4 r = rough * float4(-1, -.0275, -.572, .022) + float4(1, .0425, 1.04, -.04); const float a = min(r.x * r.x, exp2(-9.28 * nv)) * r.x + r.y; const float2 k = float2(-1.04, 1.04) * a + r.zw; return f0 * k.x + k.y;
}
/* The title's own contact shadow at this pixel, as ps_combine (rsx_live_draw.c) laid it over the light from everywhere: from the four places of its half size that are as far away */
float title_ao(float2 px, float z)
{
    float w, h; ev_t_shadow.GetDimensions(w, h); const float2 s = float2(w, h) * ev_size.zw, q = px * s - .5; const int2 b = int2(floor(q)), lo = int2(ev_rect.xy * s + .5), hi = int2((ev_rect.xy + ev_rect.zw) * s + .5) - 1; const float2 f = q - b; float v = 0, sw = 0;
    [unroll] for (int i = 0; i < 4; i++) { const int2 o = int2(i & 1, i >> 1), a = clamp(b + o, lo, hi); const float k = ((o.x ? f.x : 1 - f.x) * (o.y ? f.y : 1 - f.y) + 1e-3) / (.002 + abs(ev_x0.Load(int3((float2(a) + .5) / (s * CELL), 0)).x - z) / z); v += k * ev_t_shadow.Load(int3(a, 0)); sw += k; }
    v /= sw; return v < 1 ? v * v : 1 + (v - 1) * (v - 1);
}
float4 ps_over(float4 pos : SV_Position) : SV_Target
{
    const int3 p = int3(pos.xy, 0); const float4 c4 = ev_t_light.Load(p); const float3 c = c4.rgb, T0 = ev_t_p.Load(p).rgb, K = float3(.3, .59, .11); const float d = ev_t_depth.Load(p); const float4 bal = ev_x5.Load(int3(0, 0, 0)); const float hold = bal.a > .5 ? bal.r : 1; [branch] if (d > .999995) return float4(c, 1);      /* the sky is the title's */
    const float z = ev_dist(d); const float4 D = ev_t_normal.Load(p), B = ev_t_albedo.Load(p), C = ev_t_spec.Load(p); const float3 N = ev_nrm(D), al = ev_lin(B.rgb) * .5; const rays R = ray_set(); const float3 ray = ray_at(R, pos.xy), P = ray * z, I = normalize(ray);
    const bool thing = thing_at(p.xy); const float fog = 1 - saturate(ev_x4.SampleLevel(ev_linear, pos.xy * ev_size.zw, 0).x);
    /* contact, from the four cells around it that lie in its plane: on what comes from everywhere and from the lamps (A) */
    const int4 V = cell_view(); const float2 h = pos.xy / CELL - .5; const float tol = 1 / (.03 + z * .006); float4 a = 0; float wa = 0; float3 plane = 0; int2 b = int2(floor(h)); float2 f = h - b;
    [unroll] for (int i = 0; i < 4; i++) {
        const int2 o = int2(i & 1, i >> 1), q = clamp(b + o, V.xy, V.zw); const float3 Q = ray_at(R, cell_px(q)) * ev_x0.Load(int3(q, 0)).x - P; const float4 nq = ev_x1.Load(int3(q, 0)); const float t = dot(Q, N) * tol;
        const float w = ((o.x ? f.x : 1 - f.x) * (o.y ? f.y : 1 - f.y) + .02) / (1 + 40 * t * t) * (.05 + saturate(dot(N, nq.xyz))); a += w * ev_x2.Load(int3(q, 0)); wa += w; plane += w * nq.xyz;
    }
    a /= max(wa, 1e-6); plane = normalize(plane + N * 1e-3);
    /* leaves and twigs: near by, and hardly a place around lies in this one's plane. An edge has at least one side that does; it must not look like a leaf, or every far outline gets dots */
    float solid = 1; [branch] if (!thing && z < 170) { float near_ = 0; [unroll] for (int j = 0; j < 8; j++) { const int2 q = clamp(int2(floor(h + .5)) + int2(j & 1 ? 3 : -3, j & 2 ? 2 : -2) * (j < 4 ? 1 : 2), V.xy, V.zw); const float t = dot(ray_at(R, cell_px(q)) * ev_x0.Load(int3(q, 0)).x - P, N) * tol; near_ += 1 / (1 + 4 * t * t); } solid = max(smoothstep(.10, .34, near_ / 8), smoothstep(90, 170, z)); }
    const float was = AO_TITLE > .5 ? title_ao(pos.xy, z) : 1; const float3 A = min(ev_rgbm(ev_t_a.Load(p)) * was, T0); const float ao = pow(saturate(a.a), AO_POW); const float3 k = saturate(al * 1.2); const float3 aoc = max(ao, ((ao * (2.0404 * k - .3324) + (-4.7951 * k + .6417)) * ao + (2.7552 * k + .6903)) * ao);      /* light that goes to and fro in a corner takes the surface's colour (Jimenez) */
    const float own = !thing ? 0 : smoothstep(.7, 2, dot(A, K) / (dot(al, K) + .01));      /* a tail lamp, a lit window: its light is its own */
    const float on = (thing ? AO_CAR : 1) * (1 - own) * solid * fog;      /* none in the haze: what is far stays one pale shape */
    const float3 more = c - T0; float3 o = T0 - A + A * lerp(1, clamp(aoc / max(was, .02), AO_LEAST, 1), on) * (1 + AO_OPEN * ao * ao); o *= lerp(1, max(aoc, AO_LEAST), AO_ALL * on);
    o += min(more, 0) + max(more, 0) * lerp(1, max(aoc, .1), AO_ADDED * on) + al * a.rgb * BOUNCE * fog;
    /* reflections: the finished ones, moved about by what the fine normals are off the plane */
    face s = face_of(C.a, B.rgb, N, thing); if (thing && person_at(p.xy, C.a)) s.e = 0; float bare = 1; [branch] if (SNOW > 0 && !thing) { bare = 1 - SNOW * smoothstep(.04, .30, ev_t_motion.Load(p).a); if (bare < .004) s.e = 0; }      /* snow mirrors nothing, however smooth the wet stone under it is */
    float3 back = 0; float4 m = 0;
    [branch] if (s.e >= 4) {
        const float nv = saturate(dot(N, -I)); const float3 dn = N - plane; const float2 off = clamp(float2(dot(dn, normalize(R.x)), -dot(dn, normalize(R.y))) * R_BUMP * (thing ? .2 : 1), -10, 10), g = h + off; b = int2(floor(g)); f = g - b; float wm = 0;
        [unroll] for (int i = 0; i < 4; i++) {
            const int2 o2 = int2(i & 1, i >> 1), q = clamp(b + o2, V.xy, V.zw); const float3 Q = ray_at(R, cell_px(q)) * ev_x0.Load(int3(q, 0)).x - P; const float4 nq = ev_x1.Load(int3(q, 0)); const float t = dot(Q, plane) * tol;
            const float w = ((o2.x ? f.x : 1 - f.x) * (o2.y ? f.y : 1 - f.y) + .02) / (1 + 40 * t * t) * (.02 + saturate(dot(plane, nq.xyz))) * (nq.w >= 4 ? 1 : 1e-3); m += w * ev_x3.Load(int3(q, 0)); wm += w;
        }
        const float day = day_now(), lacquer = thing ? PAINT * day * saturate(s.coat * 1.5) * (1 - RAIN) : 0;
        [branch] if (lacquer > 0) {      /* old paint is no mirror: by day a wide soft band of sky and horizon, gathered over the panel */
            m *= .1 / max(wm, 1e-6); wm = .1; const float turn_ = ev_noise(pos.xy) * 6.2832;
            [loop] for (int i = 0; i < 16; i++) { const float r_ = sqrt((i + .5) / 16) * min(26, 500 / z), an = i * 2.39996 + turn_; const int2 q = clamp(int2(floor(h + float2(cos(an), sin(an) * .6) * r_ + .5)), V.xy, V.zw); const float4 nq = ev_x1.Load(int3(q, 0)); if (!thing_at(int2(cell_px(q)))) continue;
                const float3 Q = ray_at(R, cell_px(q)) * ev_x0.Load(int3(q, 0)).x - P; const float t = dot(Q, plane) * tol, w = 1 / (1 + 6 * t * t) * saturate(dot(plane, nq.xyz) * 4 - 3) * (nq.w >= 4 ? 1 : 1e-3); m += w * ev_x3.Load(int3(q, 0)); wm += w; }
        }
        m /= max(wm, 1e-6); const float rough = sqrt(sqrt(2 / (s.e + 2))), so = saturate(pow(max(nv + a.a, 1e-3), exp2(-16 * rough - 1)) - 1 + a.a);      /* a corner that is closed reflects nothing from outside */
        const float up = 1 - nv; float3 F = sent_back(C.rgb * .5 * R_KEEP, s.e, nv) * s.gives; F = max(F, s.coat * (R_LACK + (1 - R_LACK) * up * up * up * up * up)) * (R_ALL * bare); F = min(F, thing ? .6 : .85); if (thing) F *= lerp(.2, 1, saturate(plane.z * 2.5 + 1));      /* the edge of a sill looks down on a lit road: that is no light the eye expects there */
       
        /* how bright a mirrored thing may be: at night more on smooth floors (lamps and signs in broken streaks), by day more on paint (sky and horizon), less where it is rusty or dirty */
        const float wide = thing ? 1 + lacquer * 5 : 1 + NIGHT * (1 - day) * saturate(plane.z * 2 - 1) * smoothstep(8, 60, s.e) * saturate(1.7 - z / 32) * 2;      /* not far away: a thin girder shows a row of windows as a row of dots */
        back = m.rgb * F * lerp(so, 1, m.a) * fog * lerp(1, wide, .25); back /= 1 + dot(back, K) / (R_MOST * wide);
        [branch] if (!thing && plane.z > .3) { back = lerp(back, dot(back, K) * o / max(dot(o, K), 1e-5), DAY_GREY * day); }
        /* what is mirrored is not scattered, and wet stone is darker. But hardly more goes than comes: a dry road in the sun stays as bright as it was */
        const float3 less = (F * (thing ? .3 : .8) + R_WET * s.wet * bare) * (1 - own); o = o * (1 - min(min(less, .9), 1.25 * dot(back, K) / max(dot(o, K), 1e-4))) + back;
    }
    /* the balance (ev_t_p is the title's own picture here): black stays black. Everything the light and the reflections have added up to here, against the title's own picture: what stands out passes, what lies evenly over the dark goes */
    { const float3 D = o - T0; const float l = dot(D, K), there = min(bal.g, EVEN_TO); if (l > 0) o = T0 + D * (l / (l + EVEN * there * there / (there + 2 * dot(T0, K) + 1e-5))); }
    if (SHOW > .5) return float4(SHOW < 1.5 ? aoc * on * .25 : SHOW > 8.5 ? (SHOW < 9.5 ? was.xxx * .25 : SHOW < 10.5 ? day_now().xxx * .1 : SHOW < 11.5 ? (c4.aaa - 1) : SHOW < 12.5 ? solid.xxx * .1 : float3(thing, own, 0) * .1) : SHOW < 2.5 ? m.rgb : SHOW < 3.5 ? m.aaa * .25 : SHOW < 4.5 ? a.rgb : SHOW < 5.5 ? back : SHOW < 6.5 ? ev_t_p.Load(p).rgb : SHOW < 7.5 ? hold.xxx * .1 : (float3)(log2(s.e + 1) / 40), 1);
    { const float l = dot(o, K); /* leaves are dark enough. Cars, and what stands upright like a pickup (it has no number), are what one looks for: there it takes back what came on top, never the title's own light */ float give = pow(hold, lerp(thing ? .8 : lerp(.6, 2.1, solid), .3, l / (l + bal.g + 1e-4))); give = lerp(give, max(give, min(1, dot(T0, K) / max(l, 1e-5))), thing ? 1 : solid * (1 - smoothstep(.35, .7, plane.z))); o *= give; }
    /* the title's own shadows stay as dark as they are: in them only a fire's own light may add to the picture */
    { const float sh = ev_sun.w * smoothstep(.3, .5, dot(ev_suncol.rgb, K)) * saturate(1 - D.a * 1.3), l = dot(o, K), most = dot(T0, K) * (1 + SHADE) + max(c4.a - 1, 0); if (sh > 0 && l > most) o *= lerp(1, most / l, sh); }
    return float4(o, 1);
}
/* how much of its brightness the picture has to give back, for the next frame: r. What reflections, lamps in the air and bounced light bring is taken from all of it (g = how bright the title's picture is).
 * A place that has become much brighter (a fire beside it) counts only in part: fire may be bright where it burns */
groupshared float3 part[64];
[numthreads(8, 8, 1)] void cs_even(uint2 g : SV_GroupID, uint2 id : SV_GroupThreadID, uint at : SV_GroupIndex)      /* 1280 places, 20 for each of 64 threads that work side by side */
{
    if (any(g)) return; const float3 K = float3(.3, .59, .11); const float4 old = ev_x0.Load(int3(0, 0, 0)); const bool ok = old.a > .5; const float m = HOLD * (ok ? old.g : .03) + 1e-4; float3 s = 0;
    [unroll] for (int y = 0; y < 4; y++) [unroll] for (int x = 0; x < 5; x++) { const int3 q = int3((float2(id) + (float2(x, y) + .5) / float2(5, 4)) / 8 * ev_size.xy, 0); const float a = dot(max(ev_t_p.Load(q).rgb, 0), K), e = clamp(dot(ev_t_light.Load(q).rgb, K), 0, 2 * a + .004); s += float3(a / (a + m), e / (e + m), min(a, .6)); }
    part[at] = s; GroupMemoryBarrierWithGroupSync(); if (at) return; s = 0; [loop] for (int i = 0; i < 64; i++) s += part[i]; const float there = s.z / 1280;
    out0[int2(0, 0)] = float4(clamp((ok ? old.r : 1) * pow(KEEP * max(s.x, 1e-3) / max(s.y, 1e-3), 1.5 * (ok ? RATE : 1)), LEAST, 1.05), ok ? lerp(old.g, there, RATE) : there, 0, 1);
}
/* the share of fog in the lit picture P, before the smoke is drawn into its corner */
float4 ps_fog(float4 pos : SV_Position) : SV_Target { return ev_t_p.Load(int3(pos.xy * CELL, 0)).a; }
