// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The world reacts (rsx_evil_live.h): sparks and embers that bounce, and litter that lies in the streets and is whirled up. World in feet, z up; light as the title's scene has it, before exposure and tone curve.
 * rsx_evil_live_hlsl.h is made from this file: python tools/hlsl_text.py libs/video/rsx_evil_live.hlsl libs/video/rsx_evil_live_hlsl.h g_evw_hlsl
 * Up to four players look at one world: everything moves once a picture; each of them has a square of litter, a map of the ground and a map of the sparks' light around him (set), and lists of what he sees. */
#define SPARKS 49152u
#define SIDE 128
#define LAYERS 2
#define LITTER 32768u
#define GROUND 512
#define GLOW 192
#define HOME 2.5          /* a piece's own square of ground */
#define CELL 0.75         /* a square of the map of heights */
#define GCELL 2.0         /* a square of the sparks' light */
#define GG (GROUND * GROUND)
#define QG (GLOW * GLOW * 4)
#define SPARK_MOST 15.0      /* light: the title's own sparks and fire reach 15 to 16 (measured in the scene explosion); ours are laid over with MAX, so that nothing gets brighter than that */
#define SEES (SPARKS + LITTER * 2)      /* one player's lists: sparks, litter near by, litter farther away */
struct View { float4 eye, r0, rx, ry, view, vp0, vp1, vp2, vp3, la0, la1, la2, la3, jit; };
cbuffer A : register(b0) {
    View V[4]; float4 pic, sun, sunc, up, dn, time, wind, fine, coarse, coarse2;
    uint4 n, born, more, world;      /* more.x: how many players; world: a bit for each number: one of ours, and yet the world (ev_still in rsx_evil_hlsl.h) */
    float4 mover[48], blast[32], light[32], whirl[12], source[256];
};
cbuffer B : register(b1) { uint VIEW; };
static float4 eye, r0, rx, ry, view, vp0, vp1, vp2, vp3; static float expo; static uint who;
void use(uint v) { who = v; expo = V[v].jit.z; eye = V[v].eye; r0 = V[v].r0; rx = V[v].rx; ry = V[v].ry; view = V[v].view; vp0 = V[v].vp0; vp1 = V[v].vp1; vp2 = V[v].vp2; vp3 = V[v].vp3; }
struct Spark { float3 p; float life; float3 v; float heat; float size; uint kind; float seed; float all; };      /* life: seconds left; heat 0..1; all: its whole life */
struct Piece { float3 p; float age; float3 v; uint key; float4 q; float3 w; uint is; float lit, burn, still; uint tint; };      /* key: its square; is: kind + 1, 0 nothing lies here, 0xFFFF not known yet | 0x10000 awake; still: seconds without moving */
struct Cell { float z; uint key; uint nm; uint col; };      /* col: its own colour, 5 6 5 bits; from bit 16: how much sun it has had at best */
Texture2D<float> Z : register(t0);
Texture2D<uint2> S : register(t1);
Texture2D<float4> D : register(t2);
Texture2D<float4> C : register(t3);
StructuredBuffer<Spark> TS : register(t4);
StructuredBuffer<Piece> TL : register(t5);
StructuredBuffer<uint> TI : register(t6);
Texture2D<float4> TG : register(t7);
Texture2D<float4> B4 : register(t8);
RWStructuredBuffer<Spark> US : register(u0);
RWStructuredBuffer<Piece> UL : register(u1);
RWStructuredBuffer<Cell> UG : register(u2);
RWStructuredBuffer<uint> UI : register(u3);
RWByteAddressBuffer UA : register(u4);
RWStructuredBuffer<uint> UQ : register(u5);
RWTexture2D<float4> UT : register(u6);
SamplerState wr : register(s0);
SamplerState cl : register(s1);
static const float TAU = 6.2831853;

/* ---- small things ---- */
float3 lin(float3 c) { return c <= 0.04045 ? c / 12.92 : pow(abs((c + 0.055) / 1.055), 2.4); }
float3 own(int2 p) { return lin(B4.Load(int3(p, 0)).rgb) * 0.5; }      /* the colour of what stands there, without light */
float ss(float a, float b, float x) { x = saturate((x - a) / (b - a)); return x * x * (3 - 2 * x); }
uint mix(uint h) { h ^= h >> 16; h *= 0x7feb352du; h ^= h >> 15; h *= 0x846ca68bu; h ^= h >> 16; return h; }
float r1(inout uint h) { h = mix(h + 0x9e3779b9u); return (h >> 8) * (1.0 / 16777216.0); }
float3 r3(inout uint h) { float a = r1(h), b = r1(h); return float3(a, b, r1(h)); }
float h2(int2 p) { return (mix((uint)(p.x * 73856093) ^ (uint)(p.y * 19349663)) >> 8) * (1.0 / 16777216.0); }
float n2(float2 p) { int2 i = (int2)floor(p); float2 f = p - i; f = f * f * (3 - 2 * f); return lerp(lerp(h2(i), h2(i + int2(1, 0)), f.x), lerp(h2(i + int2(0, 1)), h2(i + int2(1, 1)), f.x), f.y); }
float share(float z) { return 1.0 / (z * r0.w + rx.w); }
float3 far_at(float2 p) { return r0.xyz + rx.xyz * p.x + ry.xyz * p.y; }
float4 clip(float3 w) { return w.x * vp0 + w.y * vp1 + w.z * vp2 + vp3; }
float4 clip01(float3 w) { float4 o = clip(w); o.z = 0.5 * (o.z + o.w); return o; }      /* the title's depth: 0 near .. 1 far */
float2 pixel(float4 c) { return view.xy + float2(c.x / c.w * 0.5 + 0.5, 0.5 - c.y / c.w * 0.5) * (view.zw - view.xy); }
bool inside(float4 c) { return c.w > 0.6 && all(abs(c.xy) < c.w * 0.998); }
float3 turn(float4 q, float3 v) { return v + 2 * cross(q.xyz, cross(q.xyz, v) + q.w * v); }
float4 qmul(float4 a, float4 b) { return float4(a.w * b.xyz + b.w * a.xyz + cross(a.xyz, b.xyz), a.w * b.w - dot(a.xyz, b.xyz)); }
float3 surface(int2 p) { return eye.xyz + far_at(p + 0.5) * share(Z.Load(int3(p, 0))); }
/* The surface that is seen at pixel p, and which way it faces: from the nearer neighbour on each side. */
float3 facing(int2 p, float3 at)
{
    float3 a = surface(p + int2(2, 0)) - at, b = at - surface(p - int2(2, 0)), c = surface(p + int2(0, 2)) - at, d = at - surface(p - int2(0, 2));
    float3 m = cross(dot(a, a) < dot(b, b) ? a : b, dot(c, c) < dot(d, d) ? c : d); m = normalize(m + 1e-9); return dot(m, at - eye.xyz) > 0 ? -m : m;
}
void put(uint list, uint from, uint i) { uint at; UA.InterlockedAdd(who * 64 + list * 16 + 4, 1, at); UI[who * SEES + from + at] = i; }

bool thing(uint g) { const uint i = g >> 1; return i != 0 && !(world[(i >> 5) & 3] >> (i & 31) & 1); }      /* a car, or something that moves: the question of ev_thing (rsx_evil_hlsl.h) */
/* ---- the ground, seen from above: a square of the world keeps the height that was last seen there ---- */
int2 gcell(float2 p) { return (int2)floor(p / CELL); }
uint gkey(int2 c) { return ((uint)(c.x & 0xFFFF) | (uint)(c.y & 0xFFFF) << 16) ^ 0x5A5A5A5Au; }
uint gat(int2 c) { return (uint)(c.x & (GROUND - 1)) + (uint)(c.y & (GROUND - 1)) * GROUND; }
bool ground(float2 p, out float z, out float3 m)
{
    int2 c = gcell(p); uint key = gkey(c), at = gat(c); z = 0; m = float3(0, 0, 1);
    [loop] for (uint k = 0; k < more.x; k++) { Cell g = UG[((k + who) % more.x) * GG + at]; if (g.key == key) { m.xy = (float2)((int2)(g.nm << uint2(16, 0)) >> 16) / 32767.0; m.z = sqrt(saturate(1 - dot(m.xy, m.xy))); float2 d = p - (c + 0.5) * CELL; z = g.z - dot(d, m.xy) / max(m.z, 0.3); return true; } }
    return false;
}
uint ground_col(float2 p) { int2 c = gcell(p); [loop] for (uint k = 0; k < more.x; k++) { Cell g = UG[((k + who) % more.x) * GG + gat(c)]; if (g.key == gkey(c)) return g.col; } return 0; }

[numthreads(8, 8, 1)] void cs_ground(uint3 id : SV_DispatchThreadID)
{
    use(VIEW); uint f = (uint)time.z; int2 p = (int2)view.xy + (int2)id.xy * 4 + int2((f * 5) & 3, ((f * 5) >> 2) & 3); if (any(p > (int2)view.zw - 3) || any(p < (int2)view.xy + 2)) return;
    float z = Z.Load(int3(p, 0)); float3 far_ = far_at(p + 0.5); float k = share(z), l = k * eye.w; if (l > 230 || z >= 1) return; if ((born.z & 1) && thing(S.Load(int3(p, 0)).g)) return;
    float3 P = eye.xyz + far_ * k, m = facing(p, P); if (m.z < 0.78) return;
    float lit = 1; if (born.z & 2) { float4 dn4 = D.Load(int3(p, 0)); if (dot(normalize(dn4.xyz * 2 - 1.0001), m) < 0.4) return; lit = dn4.a; }      /* something else is seen there than what was drawn into the surfaces: lava, water, glass, a thing that is lit by itself */
    float3 a = own(p), shown = C.Load(int3(p, 0)).rgb, most = a * (sunc.rgb * 1.3 + max(up.rgb, dn.rgb) * 1.5 + 1.2) + 0.12 / expo; if (max(shown.r / most.r, max(shown.g / most.g, shown.b / most.b)) > 3) return;      /* it shines by itself: nothing lies there */
    int2 c = gcell(P.xy); uint i = who * GG + gat(c), key = gkey(c); Cell g = UG[i]; float2 d = P.xy - (c + 0.5) * CELL; float gz = P.z + dot(d, m.xy) / m.z, foot = eye.z - 7;
    uint col = (uint)(saturate(a.r) * 31 + 0.5) | (uint)(saturate(a.g) * 63 + 0.5) << 5 | (uint)(saturate(a.b) * 31 + 0.5) << 11 | (uint)(saturate(lit) * 255) << 16;
    const uint two = g.key == key && abs(gz - g.z) > 1.5 ? 1u << 24 : g.key == key ? g.col & 1u << 24 : 0;      /* another floor is seen through this one: a grating, or a bridge's edge */
    if (g.key == key && abs(gz - g.z) > 1.5 && abs(gz - foot) > abs(g.z - foot)) { UG[i].col = g.col | two; return; }      /* a bridge and the road under it: what is at the driver's height counts */
    if (g.key == key && abs(gz - g.z) <= 1.5) { gz = lerp(g.z, gz, 0.4); col = (g.col & 0xFFFF) | max(g.col >> 16 & 255, col >> 16 & 255) << 16; } col |= two;
    g.z = gz; g.key = key; g.nm = ((uint)(int)(m.x * 32767) & 0xFFFF) | (uint)(int)(m.y * 32767) << 16; g.col = col; UG[i] = g;
}
[numthreads(1, 1, 1)] void cs_begin() { [unroll] for (uint v = 0; v < 4; v++) { uint a = v * 64; UA.Store4(a, uint4(6, 0, 0, 0)); UA.Store4(a + 16, uint4(72, 0, 0, 0)); UA.Store4(a + 32, uint4(6, 0, 0, 0)); UA.Store4(a + 48, uint4(6, 0, 0, 0)); } }

/* ---- the air ---- */
float3 whirling(float3 p) { return float3(sin(p.y * 1.3 + p.z * 0.7) + sin(p.z * 2.1 - p.x), sin(p.z * 1.1 + p.x * 0.8) + sin(p.x * 1.9 - p.y), sin(p.x * 1.2 + p.y * 0.9) + sin(p.y * 2.3 - p.z)) * 0.5; }
float3 air(float3 p, float high, out float hot)      /* how the air moves at p, feet a second; high: over the ground */
{
    hot = 0; float t = time.y; float gust = n2(p.xy * 0.021 - wind.xy * t * 0.02), g2 = n2(p.xy * 0.09 - wind.xy * t * 0.09); float3 o = float3(wind.xy * (0.25 + 2.3 * gust * gust * gust + 0.8 * g2 * g2 * gust) * (0.45 + 0.55 * saturate(high * 0.4)), 0);
    [loop] for (uint i = 0; i < n.x; i++) {      /* a car: air that gives way before it, and the wake it drags along */
        float4 a = mover[i * 3], b = mover[i * 3 + 1]; float v = length(b.xyz); if (v < 6) continue; float3 r = p - a.xyz, d = b.xyz / v; float rr = dot(r, r); if (rr > 95 * 95) continue;
        float R = 5.0, q = max(rr, R * R * 0.7), il = rsqrt(q); o += 0.5 * R * R * R * il * il * il * (3 * dot(b.xyz, r) * il * il * r - b.xyz) * 0.9;
        float x = dot(r, d), back = -x - a.w * 0.55; if (back > 0 && back < 80) {
            float3 s = r - d * x; float side = length(s.xy), w = b.w * 1.35 + back * 0.12, e = exp(-side * side / (w * w) - max(s.z, 0) * max(s.z, 0) / (w * w * 1.7) - back / 24.0) * saturate(back * 0.4);
            float3 sw = whirling(float3(p.xy * 0.42, p.z * 0.5 - t * 6.5) + i * 7.3); o += b.xyz * 0.52 * e + (sw * float3(0.46, 0.46, 0.34) + float3(0, 0, 0.27 + 0.14 * saturate(side / w))) * v * e; }
    }
    [loop] for (uint j = 0; j < n.y; j++) {      /* a blast: a front that runs outwards, then hot air that rises and draws in */
        float4 a = blast[j * 2], b = blast[j * 2 + 1]; float3 r = p - a.xyz; float l = length(r), age = a.w; if (l > b.x * 1.6) continue; float3 d = r / max(l, 0.5);
        float front = b.x * (1 - exp(-5.0 * age)), w = b.x * 0.16 + 3, e = (l - front) / w, s = b.y * exp(-3.4 * age) * exp(-e * e) * (1 - 0.55 * saturate(l / b.x)); d.z = max(d.z, 0.30 + 0.35 * h2(gcell(p.xy))); o += d * s;
        float c = dot(r.xy, r.xy) / (b.x * b.x * 0.12), h = b.z * exp(-c) * exp(-age * 0.9) * saturate(age * 6); o.z += h * 26 * saturate((60 - high) / 50); o.xy -= d.xy * h * 7 * saturate(1 - high * 0.1); hot += b.z * exp(-c * 0.8) * exp(-age * 2.2);
    }
    [loop] for (uint k = 0; k < n.w; k++) {
        float4 a = whirl[k * 2], b = whirl[k * 2 + 1]; float2 r = p.xy - a.xy; float l = max(length(r), 0.5), R = a.w * (0.45 + 0.9 * saturate(high / b.x)), h = p.z - a.z; if (l > a.w * 7 || h > b.x * 1.25) continue;
        float e = b.z * (l < R ? l / R : R / l) * (1 - ss(a.w * 4, a.w * 7, l)), s = clamp(TAU * R * b.y, -95, 95); float2 d = r / l; o += float3(float2(-d.y, d.x) * s * e - d * 34 * e * (l > R * 0.8 ? 1 : -0.7), 46 * e * exp(-l * l / (R * R * 3)));
    }
    return o;
}
/* The bodies of cars: outwards from the box. */
bool in_car(float3 p, out float3 m, out float3 v, out float deep)
{
    [loop] for (uint i = 0; i < n.x; i++) {
        float4 a = mover[i * 3], b = mover[i * 3 + 1], c = mover[i * 3 + 2]; float3 r = p - a.xyz; if (dot(r, r) > a.w * a.w * 1.8) continue; float3 f = c.xyz, s = normalize(float3(f.y, -f.x, 1e-4)), u = cross(s, f); float3 q = float3(dot(r, s), dot(r, f), dot(r, u)), h = float3(b.w, a.w, c.w), e = h - abs(q); if (any(e < 0)) continue;
        m = e.z < e.x && e.z < e.y ? u * sign(q.z) : e.x < e.y ? s * sign(q.x) : f * sign(q.y); deep = min(e.x, min(e.y, e.z)); v = b.xyz; return true;
    }
    m = float3(0, 0, 1); v = 0; deep = 0; return false;
}
/* Does the way from a to p end behind something that is seen there?  thick: how thick things are taken to be. */
bool behind1(float3 p, float thick, out float3 at, out float3 m)
{
    at = p; m = float3(0, 0, 1); float4 c = clip(p); if (!inside(c)) return false; int2 px = clamp((int2)pixel(c), (int2)view.xy + 2, (int2)view.zw - 3); float z = Z.Load(int3(px, 0)); if (z >= 1) return false;
    float l = share(z) * eye.w, over = c.w - l; if (over < 0 || over > thick) return false; at = surface(px); m = facing(px, at); return true;
}
bool behind(float3 p, float thick, out float3 at, out float3 m)
{
    uint was = who; bool yes = false; at = p; m = float3(0, 0, 1); [loop] for (uint v = 0; v < more.x && !yes; v++) { use(v); yes = behind1(p, thick, at, m); } use(was); return yes;
}

/* ---- sparks ---- */
float3 glow(float t) { t = saturate(t); return lerp(lerp(float3(0.55, 0.030, 0.004), float3(1.0, 0.26, 0.035), saturate(t * 2)), float3(1.0, 0.66, 0.30), saturate(t * 2 - 1)) * (0.03 + t * t * 1.0 + pow(t, 6) * 2.2); }
[numthreads(64, 1, 1)] void cs_spawn(uint3 id : SV_DispatchThreadID)
{
    use(0); uint i = id.x; if (i >= born.x) return; uint s = 0; [loop] for (uint k = 1; k < born.w; k++) if ((uint)source[k * 4].w <= i) s = k;
    float4 a = source[s * 4], b = source[s * 4 + 1], c = source[s * 4 + 2], d = source[s * 4 + 3]; uint h = mix(i * 7919u + (uint)time.z * 104729u + born.y); Spark o; float3 r = r3(h), q = r3(h);
    float cz = r.x * 2 - 1, an = r.y * TAU; float3 ball = float3(sqrt(1 - cz * cz) * float2(cos(an), sin(an)), cz), way = normalize(lerp(b.xyz, ball, b.w) + 1e-4); uint kind = (uint)d.x; if (kind != 1 && b.w > 0.8 && way.z < -0.15) way.z = -way.z * 0.7;
    o.kind = kind; o.seed = q.x; o.p = a.xyz + ball * d.w * pow(q.y, 0.4); float v = lerp(c.x, c.y, q.z * q.z); o.v = way * v; o.all = o.life = lerp(c.z, c.w, r.z * r.z); o.heat = d.y * (0.75 + 0.25 * r1(h)); o.size = d.z * (0.6 + 0.9 * r1(h)); o.p += o.v * time.x * r1(h);
    US[(born.y + i) % SPARKS] = o;
}
[numthreads(64, 1, 1)] void cs_sparks(uint3 id : SV_DispatchThreadID)
{
    use(0); uint i = id.x; Spark o = US[i]; if (born.z & 4) { if (o.life != 0) { o.life = 0; US[i] = o; } return; } if (o.life <= 0) return; float dt = time.x;
    o.life -= dt; if (o.life <= 0) { o.life = 0; US[i] = o; return; }
    if (dt > 0) {
        uint h = mix(i * 31u + (uint)time.z * 7919u); float gz; float3 gm; bool known = ground(o.p.xy, gz, gm); float high = known ? o.p.z - gz : 20, hot;
        if (o.kind == 1) { float3 a = air(o.p, high, hot); a.z += 5.0 * o.heat + 1.5; a += whirling(o.p * 0.31 + float3(o.seed * 40, time.y * 0.9, time.y * 1.3)) * 5.5; o.v += (a - o.v) * (1 - exp(-dt * lerp(1.6, 3.6, o.seed))); }      /* an ember goes with the air */
        else { float drag = o.kind == 0 ? 0.9 : 0.25; o.v *= exp(-drag * dt); o.v.z -= 44 * dt; }
        float3 to = o.p + o.v * dt, at, m, cv; float deep, soft = o.kind == 1 ? 0.1 : o.kind == 0 ? 0.46 : 0.34, len = length(o.v) * dt; bool hit = false; float3 floor_v = 0;
        if (known && to.z < gz + 0.03 && to.z > gz - 2.5 - len) { hit = true; m = gm; at = float3(to.xy, gz + 0.03); }
        if (!hit && in_car(to, m, cv, deep) && deep < 1.2 + len) { hit = true; at = to + m * (deep + 0.02); floor_v = cv; }
        if (!hit && behind(to, 1.5 + len * 1.5, at, m)) { hit = true; at += m * 0.05; if (length(at - to) > 3 + len * 2) hit = false; }
        if (hit) {
            float3 rv = o.v - floor_v; float vn = dot(rv, m); if (vn < 0) {
                float3 tang = rv - m * vn, j = r3(h) - 0.5; float bounce = soft * (0.6 + 0.8 * r1(h)); if (-vn < 3.5) { bounce = 0; tang *= exp(-dt * (o.kind == 2 ? 2.2 : 5)); } else tang *= o.kind == 2 ? 0.78 : 0.66;
                o.v = floor_v * 0.6 + tang - m * vn * bounce + j * -vn * 0.35 * (bounce > 0); if (o.kind == 0 && -vn > 18) { o.heat *= 0.93; } } to = at;
        }
        o.p = to;
    }
    float t = o.life / o.all, heat = o.heat * (o.kind == 1 ? pow(t, 0.45) : pow(t, 0.7)); US[i] = o;
    /* its light on the ground, and who sees it */
    float gz2; float3 gm2; bool near_ = ground(o.p.xy, gz2, gm2) && heat > 0.12; float high2 = o.p.z - gz2; near_ = near_ && high2 > -1 && high2 < 14;
    [loop] for (uint v = 0; v < more.x; v++) {
        use(v); int2 g = (int2)floor(o.p.xy / GCELL) - ((int2)floor(eye.xy / GCELL) - GLOW / 2);
        if (near_ && all(g >= 0) && all(g < GLOW)) {
            uint4 e = uint4(glow(heat) * o.size * (o.kind == 2 ? 2.2 : 1) * 2600 / (1 + high2 * high2 * 0.35), 0); uint at = v * QG + (g.x + g.y * GLOW) * 4; e.a = (uint)((e.r + e.g + 1) * saturate((o.p.z - eye.z + 128) / 256) * 16);
            InterlockedAdd(UQ[at], e.r); InterlockedAdd(UQ[at + 1], e.g); InterlockedAdd(UQ[at + 2], e.b); InterlockedAdd(UQ[at + 3], e.a); }
        float4 c = clip(o.p); if (c.w > 0.8 && all(abs(c.xy) < c.w * 1.05) && c.w < 700) put(0, 0, i);
    }
}
[numthreads(64, 1, 1)] void cs_clear(uint3 id : SV_DispatchThreadID) { UQ[id.x] = 0; }
[numthreads(8, 8, 1)] void cs_glow(uint3 id : SV_DispatchThreadID)      /* the light of all sparks over a square of ground, spread over its neighbours; a: how high they were */
{
    uint v = id.x / GLOW; use(v); int2 me = int2(id.x % GLOW, id.y); float4 o = 0; float W = 0; [loop] for (int y = -3; y <= 3; y++) [loop] for (int x = -3; x <= 3; x++) { int2 c = me + int2(x, y); if (any(c < 0) || any(c >= GLOW)) continue; uint at = v * QG + (c.x + c.y * GLOW) * 4; float w = exp(-(x * x + y * y) * 0.42) + 0.10 * exp(-(x * x + y * y) * 0.12); o += float4(UQ[at], UQ[at + 1], UQ[at + 2], UQ[at + 3]) * w; W += w; }
    o /= W; UT[id.xy] = float4(o.rgb / 2600, o.a / max((o.r + o.g + 1) * 16, 1) * 256 - 128 + eye.z);
}

/* ---- litter ---- */
#define LEAF 0
#define NEWS 1
#define FLYER 2
#define BALL 3
#define CUP 4
#define CAN 5
#define BAG 6
#define SHRED 7
#define GLIT 8      /* bits of foil and coloured paper */
#define SNOW 9      /* powder: not seen until something stirs it, then twelve flakes */
#define TWIG 10     /* dry stalks */
#define KINDS 11
struct Kind { float2 s; float kn, kt, wakes, lies; bool plate; };      /* half its size; how the air holds it, across and along; the wind that moves it; how high its middle lies */
Kind kind_of(uint k, uint tint)
{
    float a = (tint & 255) / 255.0, b = (tint >> 8 & 255) / 255.0; Kind o; o.plate = true; o.kt = 0.10;
    if (k == LEAF) { o.s = lerp(0.16, 0.30, a) * float2(1, lerp(0.62, 0.95, b)); o.kn = 1.5; o.wakes = 6.5; o.lies = 0.035; }
    else if (k == NEWS) { o.s = float2(0.92, 0.62) * lerp(0.75, 1.08, a); o.kn = 1.1; o.kt = 0.05; o.wakes = 11; o.lies = 0.07; }
    else if (k == FLYER) { o.s = float2(0.36, 0.50) * lerp(0.75, 1.05, a); o.kn = 1.1; o.kt = 0.06; o.wakes = 9.5; o.lies = 0.05; }
    else if (k == BALL) { o.s = lerp(0.13, 0.24, a); o.kn = o.kt = 0.17; o.wakes = 11; o.lies = o.s.x * 0.82; o.plate = false; }
    else if (k == CUP) { o.s = float2(0.26, 0.17); o.kn = o.kt = 0.11; o.wakes = 11.5; o.lies = 0.165; o.plate = false; }
    else if (k == CAN) { o.s = float2(0.22, 0.13); o.kn = o.kt = 0.022; o.wakes = 24; o.lies = 0.128; o.plate = false; }
    else if (k == BAG) { o.s = lerp(0.40, 0.62, a); o.kn = 1.3; o.kt = 0.9; o.wakes = 7.5; o.lies = o.s.x * 0.34; }
    else if (k == GLIT) { o.s = float2(lerp(0.040, 0.075, a), lerp(0.025, 0.05, b)); o.kn = 1.6; o.wakes = 6; o.lies = 0.02; }
    else if (k == SNOW) { o.s = lerp(0.45, 1.05, a); o.kn = o.kt = 1.9; o.wakes = 6.5; o.lies = 0.12; o.plate = false; }
    else if (k == TWIG) { o.s = float2(lerp(0.22, 0.62, a * a), 0.15); o.kn = 0.55; o.kt = 0.12; o.wakes = 11; o.lies = 0.045; }
    else { o.s = float2(lerp(0.10, 0.42, a * a), lerp(0.08, 0.17, b)); o.kn = 1.2; o.wakes = 7.5; o.lies = 0.035; }
    if (k == NEWS || k == FLYER || k == SHRED || k == BALL || k == LEAF) { float t = (tint >> 24 & 255) / 255.0; t = lerp(0.55, 1.15, t * t); o.s *= t; if (!o.plate) o.lies *= t; }      /* torn, crumpled: hardly two alike */
    o.wakes *= 0.8 + 0.6 * ((tint >> 16 & 255) / 255.0); return o;
}
float4 between(float3 a, float3 b) { float4 q = float4(cross(a, b), 1 + dot(a, b)); return q.w < 1e-3 ? float4(1, 0, 0, 0) : normalize(q); }
/* What lies on a square of ground: the same on every PC, for it depends on the place only. More by kerbs and walls, leaves on lawns. */
void lay(inout Piece o, int2 cell, uint layer)
{
    uint h = mix((uint)(cell.x * 73856093) ^ (uint)(cell.y * 19349663) ^ (layer * 83492791u)); float2 p = (cell + float2(r1(h), r1(h))) * HOME; float z; float3 m; if (!ground(p, z, m)) return;
    /* a kerb or a wall beside it, near by or a step farther; and does the ground end here (a grating's bars, a ledge)? What the cameras have not seen yet is a wall only when it stays unseen */
    float edge = 0; bool wait = false, hole = false, none_ = false; float2 to = 0; [unroll] for (int i = 0; i < 12; i++) {
        float2 e = float2(i & 2 ? 0 : i & 1 ? 1.6 : -1.6, i & 2 ? (i & 1 ? 1.6 : -1.6) : 0) * (i < 4 ? 1 : i < 8 ? 2.6 : 0.6); if (i >= 8) e = float2(e.x - e.y, e.x + e.y); float z2; float3 m2; bool k = ground(p + e, z2, m2); float up_ = z2 - (z - dot(e, m.xy) / m.z), v = !k ? 0.55 : ss(0.12, 0.4, up_);
        bool gap = !k || up_ < -0.8; if (k && (up_ < -0.8 || ground_col(p + e) >> 24) || gap && none_ && (i & 1)) hole = true; none_ = gap;      /* nothing on both sides: a bar */
        if (i < 8) { if (!k) wait = true; v *= i < 4 ? 1 : 0.6; edge = max(edge, v); to += e * v; } }
    if (o.burn < (wait ? 80 : 30)) { o.burn += 1; return; } if (hole || ground_col(p) >> 24) { o.is = 0; return; }
    if (dot(to, to) > 0.5) { float2 q = p + normalize(to) * (0.5 + 0.7 * r1(h)); float z2; float3 m2; if (ground(q, z2, m2) && m2.z > 0.9 && abs(z2 - z) < 0.25) { p = q; z = z2; m = m2; } }      /* the wind has pushed it there */
    uint col = ground_col(p); float3 al = float3(col & 31, (col >> 5 & 63) * 0.5, col >> 11 & 31) / 31.0, c = al / max(al.r, max(al.g, max(al.b, 1e-3))); float sunny = ss(0.1, 0.5, (col >> 16 & 255) / 255.0), white = ss(0.30, 0.46, wind.w + min(al.r, min(al.g, al.b)));
    float lawn = ss(-0.10, 0.04, c.g - c.r) * ss(0.12, 0.35, c.g - c.b), big = n2(p * 0.017 + 31), mid = n2(p * 0.085), leafy = saturate(lawn * 0.8 + ss(0.45, 0.75, n2(p * 0.03 - 17))), open = saturate(edge * 1.5 + lawn);
    float dens = layer == 0 ? 0.045 + 0.50 * ss(0.42, 0.92, mid * 0.6 + big * 0.55) * (0.6 + 0.4 * open) * (1 + edge) + 0.14 * edge : 0.10 + 0.70 * edge * ss(0.25, 0.65, n2(p * 0.05 + 77)) + 0.62 * leafy * ss(0.10, 0.6, mid) * (0.45 + 0.55 * open) + 0.22 * ss(0.55, 0.85, n2(p * 0.13 - 9));
    dens *= lerp(0.42, 1.3, saturate(edge * 1.4 + lawn * 0.7));      /* the open road is nearly bare */
    float snow = white * fine.z; dens = max(dens * wind.z, snow * 0.85); o.is = 0; if (r1(h) > dens || m.z < 0.86) return;
    float k = r1(h); uint kind = SHRED; if (k < max(layer ? 0.84 : lerp(0.36, 0.85, leafy), snow * 0.96)) {      /* what is fine and there is much of: leaves where there is sky and earth, else stalks, powder, glitter, or nothing */
        k = r1(h); float leaf = fine.x * max(lawn, sunny * 0.9 + 0.04) * (1 - snow), twig = fine.y * (1 - snow); if (k < snow) kind = SNOW; else if (k < snow + leaf) kind = LEAF; else if (k < snow + leaf + twig) kind = TWIG; else if (k < snow + leaf + twig + fine.w) kind = GLIT; else return;
    } else { float k2 = r1(h); const float w[7] = { coarse.x, coarse.y, coarse.z, coarse.w, coarse2.x, coarse2.y, coarse2.z }; float all_ = dot(coarse, 1) + dot(coarse2.xyz, 1); if (all_ <= 0 || r1(h) < snow * 0.6) return; k2 *= all_; kind = SHRED; [loop] for (int q = 0; q < 7; q++) { k2 -= w[q]; if (k2 < 0) { kind = q + 1; break; } } }
    o.is = kind + 1; o.tint = mix(h); Kind K = kind_of(kind, o.tint); o.p = float3(p, z + K.lies); o.v = 0; o.w = 0; o.lit = 1; o.burn = 0; o.still = 1; o.age += 1; float an = r1(h) * TAU, tilt = K.plate ? (r1(h) - 0.5) * 0.22 : 0;
    o.q = qmul(between(float3(0, 0, 1), m), qmul(float4(0, 0, sin(an * 0.5), cos(an * 0.5)), float4(sin(tilt), 0, 0, cos(tilt)))); if (K.plate && r1(h) < 0.4) o.q = qmul(o.q, float4(1, 0, 0, 0));
}
/* Whose piece it is, of several players near each other: the first one's whose square it lies well inside, else the first one's who has it at all. */
int2 base_of(uint v) { return (int2)floor(V[v].eye.xy / HOME) - SIDE / 2; }
uint owner(int2 cell) { uint o = 9; [loop] for (uint v = 0; v < more.x; v++) { int2 r = cell - base_of(v); if (all(r >= 8) && all(r < SIDE - 8)) return v; if (o == 9 && all(r >= 0) && all(r < SIDE)) o = v; } return o; }
[numthreads(64, 1, 1)] void cs_litter(uint3 id : SV_DispatchThreadID)
{
    uint set = id.x / LITTER, i = id.x % LITTER, at0 = id.x; use(set); int2 slot = int2(i % SIDE, (i / SIDE) % SIDE), base = base_of(set), cell = base + ((slot - base) & (SIDE - 1)); uint key = ((uint)(cell.x & 0xFFFF) | (uint)(cell.y & 0xFFFF) << 16) ^ 0x3C3C3C3Cu;
    if (more.x > 1 && owner(cell) != set) return; Piece o = UL[at0]; float dt = time.x;
    if (more.x > 1 && !(born.z & 4)) { float older = o.key == key ? o.age : 0; [loop] for (uint t2 = 0; t2 < more.x; t2++) if (t2 != set) { Piece q = UL[t2 * LITTER + i]; if (q.key == key && q.age > older) { o = q; older = q.age; } } }      /* it was another player's until now */
    if (o.key != key || (born.z & 4)) { o = (Piece)0; o.key = key; o.is = 0xFFFF; }
    { float2 home = (cell + 0.5) * HOME; bool burnt = o.is == 0x20000, off_ = !burnt && (o.is & 0xFFFF) && !(o.is & 0x10000) && dot(o.p.xy - home, o.p.xy - home) > 400;      /* burnt or swept away: the place gets its litter back while nobody looks at it */
      if (dt > 0 && (burnt || off_)) { uint hh = mix(at0 * 1973u + (uint)time.z * 9277u); bool looked = r1(hh) >= dt * 0.6; [loop] for (uint v = 0; v < more.x && !looked; v++) { use(v); float4 a = clip(float3(home, eye.z - 6)), b = burnt ? float4(9, 0, 0, 1) : clip(o.p); looked = !((a.w < 1 || abs(a.x) > a.w * 1.15) && (b.w < 1 || abs(b.x) > b.w * 1.1)); } use(set); if (!looked) o.is = 0xFFFF; } }
    if ((o.is & 0xFFFF) == 0xFFFF) { lay(o, cell, i / (SIDE * SIDE)); UL[at0] = o; }
    uint kind = (o.is & 0xFFFF) - 1; if (kind >= KINDS) return; Kind K = kind_of(kind, o.tint); uint h = mix(at0 * 977u + (uint)time.z * 6151u); o.age += dt;
    bool rests = !(o.is & 0x10000); float3 fe = o.p - eye.xyz; uint turns = dot(fe, fe) < 50 * 50 ? 1 : 3;      /* what lies still asks for the wind in turns: every second picture near by, every fourth farther away */
    if (dt > 0 && (!rests || ((i ^ (i >> 7) ^ (uint)time.z) & turns) == 0)) {
        float gz; float3 gm; bool known = ground(o.p.xy, gz, gm); float high = known ? o.p.z - gz - K.lies : 3, hot; if (known && high < -4) known = false; float3 W = air(o.p + float3(0, 0, 0.25), max(high, 0), hot); float wl = length(W); float3 cm, cv; float deep; bool car = in_car(o.p, cm, cv, deep); if (car && length(cv) < 3 && !(o.is & 0x10000)) car = false;
        if (hot > 0.55 && o.burn == 0 && kind != CAN && kind < GLIT && r1(h) < hot * dt * 3.5) o.burn = 0.01; if (kind == SNOW) { if (!rests && (o.burn += dt) > 2.6) { o.is &= 0xFFFF; o.burn = 0; o.v = 0; rests = true; } }      /* powder comes down again */
        else if (o.burn > 0) { o.burn += dt * lerp(0.16, 0.5, (o.tint >> 24) / 255.0) * (kind == LEAF ? 1.6 : 1); if (o.burn >= 1) { o.is = 0x20000; UL[at0] = o; return; } }
        if (!(o.is & 0x10000)) { if (wl > K.wakes || car) { o.is |= 0x10000; o.still = 0; if (K.plate) o.w += (r3(h) - 0.5) * 9; } }
        if (o.is & 0x10000) {
            float3 m = turn(o.q, float3(0, 0, 1)), rel = o.v - W; float sp = length(rel); if (o.burn > 0 && kind != SNOW) W.z += 2.5;
            if (K.plate) {
                float3 rn = m * dot(rel, m), rt = rel - rn; rn /= 1 + dt * K.kn * sp; rt /= 1 + dt * K.kt * sp; o.v = W + rn + rt;
                o.w += dt * (cross(m, rel) * dot(m, rel) * -0.10 / max(K.s.x, 0.25) + whirling(o.p * 0.9 + float3(o.tint & 63, time.y * 2.3, time.y * 1.7)) * sp * 1.5); o.w *= exp(-dt * (0.8 + 0.06 * sp)); }
            else o.v = W + rel / (1 + dt * K.kn * sp);
            o.v.z -= (kind == SNOW ? 7 : 32) * dt; bool lies = false; float3 to = o.p + o.v * dt;
            if (known) { float floor_ = gz + K.lies; if (to.z < floor_ + 0.02) {      /* on the ground: it slides, it rolls, a strong wind gets under it */
                lies = true; to.z = max(to.z, floor_); float vn = dot(o.v, gm); if (vn < 0) o.v -= gm * vn * (K.plate ? 1 : vn < -3 ? 1.38 : 1); float3 tang = o.v - gm * dot(o.v, gm); float ts = length(tang), rub = (K.plate ? 15 : 2.2) * dt; o.v -= tang * min(1, rub / max(ts, 1e-3));
                if (wl > K.wakes * 0.9) o.v.z += dt * wl * (K.plate ? 1.35 : 0.35) * (0.4 + 1.2 * r1(h));
                if (K.plate) { if (wl < K.wakes * 1.25) { float3 g2 = dot(m, gm) < 0 ? -gm : gm, ax = cross(m, g2); o.w = o.w * exp(-dt * 14) + ax * 5; } } else o.w = cross(gm, o.v) / K.s.y; } }
            else if (o.p.z < eye.z - 60) { o.is = 0xFFFF; o.key = 0; UL[at0] = o; return; }
            float3 at, bm; if (car) { to += cm * min(deep + 0.05, 1.5); float vn = dot(o.v - cv, cm); if (vn < 0) o.v -= cm * vn * 1.15; o.v += (cv - o.v) * 0.22; } else if (high > 0.4 && behind(to, 1.2 + length(o.v) * dt, at, bm) && length(at - to) < 3) { to = at + bm * 0.06; float vn = dot(o.v, bm); if (vn < 0) o.v -= bm * vn * 1.2; o.v *= 0.85; }
            o.p = to; float ws = length(o.w); if (ws > 22) { o.w *= 22 / ws; ws = 22; } if (ws > 1e-3) { float a = ws * dt * 0.5; o.q = normalize(qmul(float4(o.w / ws * sin(a), cos(a)), o.q)); }
            if (lies && dot(o.v, o.v) < 0.35 && wl < K.wakes) { o.still += dt; if (o.still > 0.35 && kind != SNOW) { o.is &= 0xFFFF; o.v = 0; o.w = 0; } } else o.still = 0;
        }
    }
    float s = max(K.s.x, K.s.y); bool seen[4] = { false, false, false, false }, lit = false; float px[4] = { 0, 0, 0, 0 };
    [loop] for (uint v = 0; v < more.x; v++) {
        use(v); float4 c = clip(o.p); px[v] = s * eye.w / length(rx.xyz) / max(c.w, 0.5); int2 r = cell - base_of(v); seen[v] = c.w > 1.2 && all(abs(c.xy) < c.w + s * 4 + 0.5) && all(r >= 0) && all(r < SIDE);
        if (seen[v] && !lit && (born.z & 2) && inside(c)) { int2 q = (int2)pixel(clip(float3(o.p.xy, o.p.z - K.lies * 0.5))); float l = share(Z.Load(int3(q, 0))) * eye.w; if (abs(l - c.w) < 1.5 + c.w * 0.01) { o.lit = lerp(o.lit, D.Load(int3(q, 0)).a, 0.35); lit = true; } }
    }
    UL[at0] = o; if (kind == SNOW && !(o.is & 0x10000)) return;
    [loop] for (uint v2 = 0; v2 < more.x; v2++) { if (!seen[v2] || px[v2] < (kind == SNOW ? 7 : 0.7)) continue; use(v2); if (px[v2] > 6) { put(1, SPARKS, at0); uint q; UA.InterlockedAdd(v2 * 64 + 52, 1, q); } else put(2, SPARKS + LITTER, at0); }
}

/* ---- drawing ---- */
/* What flies between the driver and what he has to find in a blink (the middle of the picture, around the crosshair: enemies, pickups, names) is thinned out; so is what comes close to the camera. */
float calm(Piece P, uint kind)
{
    if (!(P.is & 0x10000)) return 1; float4 c = clip(P.p); float2 e = c.xy / max(c.w, 0.5); float l = length(P.p - eye.xyz), wide = (view.z - view.x) / (view.w - view.y), r = length(float2(e.x * wide / 0.72, (e.y - 0.26) / 0.40));
    float hide = (1 - ss(0.65, 1.55, r)) * lerp(0.92, 0.45, ss(35, 170, l)) * (kind == SNOW ? 0.5 : 1); return saturate(((P.tint >> 9 & 255) / 255.0 - hide) * 6 + 1 - hide) * (kind == NEWS || kind == FLYER || kind == BAG ? ss(6, 20, l) : ss(4, 13, l));
}
static const float2 QUAD[6] = { float2(0, 0), float2(1, 0), float2(1, 1), float2(0, 0), float2(1, 1), float2(0, 1) };
float4 vs(uint i : SV_VertexID) : SV_Position { return float4(i == 1 ? 3 : -1, i == 2 ? -3 : 1, 0, 1); }

struct PV { float4 p : SV_Position; float3 w : TEXCOORD0; float3 m : TEXCOORD1; float2 u : TEXCOORD2; nointerpolation uint2 k : TEXCOORD3; float3 e : TEXCOORD4; nointerpolation float2 l : TEXCOORD5; };      /* k: kind, its own number; e: light of fires; l: in the sun, burnt */
float3 fires(float3 p, float3 m) { float3 o = 0; [loop] for (uint i = 0; i < n.z; i++) { float3 d = light[i * 2].xyz - p; float q = dot(d, d), R = light[i * 2].w; float f = saturate(1 - q / (R * R)); o += light[i * 2 + 1].rgb * f * f * (0.35 + 0.65 * abs(dot(m, d * rsqrt(q + 0.01)))); } return o; }
float3 shape(uint kind, Kind K, float2 u, uint tint, float moves, out float3 m)      /* a sheet's point at u 0..1 */
{
    float2 e = u * 2 - 1; float a = (tint & 255) / 255.0 * TAU, b = 0.3 + (tint >> 8 & 255) / 255.0, t = moves * time.y * 9 + a; float3 p = float3(e * K.s, 0); float2 g = 0;
    if (kind == LEAF) { float c = 0.55 * b; p.z = K.s.y * c * (e.y * e.y * 0.9 + e.x * e.x * 0.35 - 0.3); g = float2(0.7 * c * e.x * K.s.y / K.s.x, 1.8 * c * e.y); }
    else { float c = (kind == NEWS ? 0.16 : 0.13) * b * (1 + moves * 1.3), s1 = e.x * 2.3 + a, s2 = e.y * 2.9 - a * 1.7; p.z = K.s.y * c * (sin(s1 + sin(t) * moves) * 0.9 + sin(s2 + t * 0.7 * moves) * 0.6 + e.x * e.y * 0.8 + abs(e.x) * 0.9); g = c * K.s.y * float2((cos(s1) * 2.07 + e.y * 0.8 + sign(e.x) * 0.9) / K.s.x, (cos(s2) * 1.74 + e.x * 0.8) / K.s.y); }
    m = normalize(float3(-g, 1)); return p;
}
PV vs_litter(uint i : SV_VertexID, uint id : SV_InstanceID)
{
    use(VIEW); PV o; Piece P = TL[TI[who * SEES + SPARKS + id]]; uint kind = (P.is & 0xFFFF) - 1; Kind K = kind_of(kind, P.tint); uint q = i / 6; float2 c = QUAD[i % 6]; float3 p, m; float2 u = (float2(q % 4, q / 4) + c) / float2(4, 3); float moves = (P.is & 0x10000) ? saturate(length(P.v) * 0.1) : 0;
    if (kind == SNOW) {      /* twelve flakes that part from one another */
        uint hq = mix(P.tint + q * 7919u); float3 b = r3(hq) * 2 - 1; float t = P.burn, far2 = length(P.p - eye.xyz), size = lerp(0.028, 0.066, pow(r1(hq), 2)) * saturate(t * 8) * (1 - ss(1.4, 2.6, t)), least = 0.7 * far2 * length(rx.xyz) / eye.w; float2 e = c * 2 - 1; float3 d = normalize(P.p - eye.xyz), sd = normalize(float3(d.y, -d.x, 1e-4)), u2 = cross(sd, d);
        float3 w0 = P.p + b * K.s.x * (0.35 + 1.5 * (1 - exp(-t * 1.6))) * float3(1, 1, 0.6) + whirling(P.p * 0.7 + b * 3 + time.y) * 0.3 * saturate(t); o.w = w0 + (sd * e.x + u2 * e.y) * max(size, least * (size > 0)); o.m = normalize(sd * e.x * 0.6 + u2 * (e.y * 0.6 + 0.5) - d * 0.5); o.u = c; o.k = uint2(kind, P.tint + q); o.l = float2(P.lit, saturate(size / max(least, 1e-4)) * calm(P, kind)); o.e = fires(w0, o.m); o.p = clip01(o.w); return o;
    }
    if (kind == BALL || kind == BAG) {      /* crumpled */
        float x = u.x * TAU, y = (u.y - 0.5) * 3.0; m = float3(cos(y) * cos(x), cos(y) * sin(x), sin(y)); float3 z = m * 2.7 + (P.tint & 255) * 0.13; float f = 1 + 0.24 * sin(z.x * 1.7 + z.y) + 0.20 * sin(z.y * 2.1 - z.z * 1.3) + 0.14 * sin(z.z * 3.1 + z.x * 2.2); p = m * K.s.x * f; if (kind == BAG) { p.z *= 0.42 + 0.35 * moves; p.x *= 1.25; p += K.s.x * 0.12 * moves * whirling(m * 2 + time.y * 7); }
    } else if (kind == CUP || kind == CAN) {
        float a0; if (q < 8) { a0 = (q + c.x) / 8 * TAU; float w = kind == CUP ? lerp(0.72, 1.05, c.y) : 1; p = float3((c.y * 2 - 1) * K.s.x, cos(a0) * K.s.y * w, sin(a0) * K.s.y * w); m = float3(kind == CUP ? -0.2 : 0, cos(a0), sin(a0)); u = float2((q + c.x) / 8, c.y); }
        else { float e = q >= 10 ? 1 : -1; uint r = q & 1; a0 = (r * 2 + (c.y > 0.5 ? 3 - c.x : c.x) ) / 4.0 * TAU * 0.999; a0 = (r + (c.y > 0.5 ? 2.0 / 3 + (1 - c.x) / 3.0 : c.x / 3.0)) * 0.5 * TAU; float w = kind == CUP ? (e > 0 ? 1.05 : 0.72) : 1; p = float3(e * K.s.x * (kind == CUP && e > 0 ? 0.55 : 0.98), cos(a0) * K.s.y * w, sin(a0) * K.s.y * w); m = float3(e, 0, 0); u = float2(-1, e * 0.5 + 0.5); }
        if (kind == CAN && (P.tint >> 16 & 3) != 0) p.yz *= 1 - 0.35 * exp(-p.x * p.x * 40) * float2(1, 0.4);      /* stepped on */
    } else p = shape(kind, K, u, P.tint, moves, m);
    p *= saturate(P.age * 3) * calm(P, kind); float3 w = P.p + turn(P.q, p); o.w = w; o.m = turn(P.q, m); o.u = u; o.k = uint2(kind, P.tint); o.l = float2(P.lit, P.burn); o.e = fires(w, o.m); o.p = clip01(w); return o;
}
PV vs_litter_far(uint i : SV_VertexID, uint id : SV_InstanceID)      /* some pixels large: one sheet */
{
    use(VIEW); PV o; Piece P = TL[TI[who * SEES + SPARKS + LITTER + id]]; uint kind = (P.is & 0xFFFF) - 1; Kind K = kind_of(kind, P.tint); float2 c = QUAD[i], e = c * 2 - 1; float3 w, m; float grow = saturate(P.age * 3) * calm(P, kind);
    if (K.plate && kind != BAG) { w = P.p + turn(P.q, float3(e * K.s, 0)) * grow; m = turn(P.q, float3(0, 0, 1)); o.u = c; } else { float3 d = normalize(P.p - eye.xyz), s = normalize(float3(d.y, -d.x, 0)), t = cross(s, d); w = P.p + (s * e.x * K.s.x + t * e.y * K.s.y * (kind == BAG ? 0.5 : 1)) * grow; m = normalize(s * e.x * 0.7 + t * (e.y * 0.7 + 0.3) - d * 0.6); o.u = kind == CUP || kind == CAN ? float2(c.y * 0.4, c.x) : c; }
    o.w = w; o.m = m; o.k = uint2(kind, P.tint); o.l = float2(P.lit, P.burn); o.e = fires(w, m); o.p = clip01(w); return o;
}
float stripes(float x, float w) { return smoothstep(-w, w, abs(frac(x) - 0.5) - 0.25); }
float4 ps_litter(PV i, bool front : SV_IsFrontFace) : SV_Target
{
    use(VIEW); uint h = i.k.y; float a = (h & 255) / 255.0, b = (h >> 8 & 255) / 255.0, d = (h >> 16 & 255) / 255.0, thin = 0, shine = 0; float2 u = i.u, e = u * 2 - 1; float3 c, m = normalize(i.m), v = normalize(i.w - eye.xyz); const uint kind = i.k.x; float2 fw = fwidth(u);
    float dirt = n2(u * 5 + a * 91) * 0.6 + n2(u * 17 + b * 57) * 0.4;
    if (kind == LEAF) {
        float r = length(e * float2(1, 1.05)), an = atan2(e.y, -e.x), lobes = d < 0.5 ? 0.62 + 0.30 * abs(cos(an * 2.5)) + 0.07 * cos(an * 15) : (1 - 0.45 * abs(sin(an))) * (0.96 + 0.04 * cos(an * 22)); if (r > lobes && !(abs(e.y) < 0.06 && e.x > 0)) discard;
        float vein = min(abs(e.y), abs(abs(e.y) - frac(u.x * 3.0) * 0.55) * 1.4); c = lerp(lerp(float3(0.15, 0.058, 0.020), float3(0.24, 0.105, 0.028), a), lerp(float3(0.060, 0.034, 0.019), float3(0.21, 0.145, 0.040), b), d); c *= 0.6 + 0.6 * dirt; c *= 1 + 0.35 * (1 - smoothstep(0.02, 0.05 + fw.y, vein)); thin = 0.55;
    } else if (kind == NEWS) {
        float3 paper = float3(0.31, 0.285, 0.235); float2 q = u * float2(2, 1); bool right = q.x > 1; q.x = frac(q.x); float ink = 0; float far_ = saturate(1.6 - fw.x * 90);
        if (q.x > 0.08 && q.x < 0.92 && q.y > 0.06 && q.y < 0.94) { float col = frac((q.x - 0.08) / 0.28), lin = frac(q.y * 34), wd = n2(float2(q.x * 60, floor(q.y * 34) * 7.1 + a * 99)); ink = col < 0.92 ? step(0.45, lin) * step(0.30, wd) * 0.75 : 0; if (!right && q.y < 0.24) ink = q.y > 0.09 && q.y < 0.20 ? step(0.32, n2(float2(q.x * 17 + b * 31, 3))) * step(0.12, frac(q.x * 9)) : 0; if (right == (d > 0.5) && q.y > 0.30 && q.y < 0.62 && q.x > 0.36) ink = 0.35 + 0.6 * n2(q * 9 + a * 77); }
        ink = lerp(0.33 * (q.x > 0.08 && q.x < 0.92), ink, far_); c = paper * (0.62 + 0.5 * dirt) * (1 - 0.82 * ink); c = lerp(c, float3(0.16, 0.12, 0.08), ss(0.62, 0.9, n2(u * 3 + a * 13)) * 0.7); thin = 0.35; if (n2(u * 9 + b * 40) > 0.55 && any(abs(e) > 0.93 - 0.1 * n2(u * 13 + a * 9))) discard;
    } else if (kind == FLYER) {      /* the carnival comes to town */
        float3 one = d < 0.45 ? float3(0.27, 0.022, 0.016) : d < 0.75 ? float3(0.03, 0.03, 0.035) : float3(0.025, 0.14, 0.15), two = d < 0.75 ? float3(0.33, 0.275, 0.18) : float3(0.34, 0.21, 0.035); float2 q = (u - float2(0.5, 0.56)) * float2(0.72, 1); float r = length(q), ray = stripes(atan2(q.y, q.x) / TAU * 11, 0.03 + fw.x * 6); c = lerp(one, two, ray);
        if (r < 0.20) { c = two; float2 k = float2(abs(q.x), q.y); if (length((k - float2(0.075, -0.03)) * float2(1, 0.8)) < 0.045 || (k.y > 0.055 && k.y < 0.095 && k.x < 0.11 - (k.y - 0.055) && frac(q.x * 26) > 0.22) || length((k - float2(0, 0.03)) * float2(1.6, 1)) < 0.018) c = float3(0.02, 0.018, 0.02); } else if (r < 0.225) c = float3(0.02, 0.018, 0.02);
        if (u.y < 0.17) c = u.y > 0.045 && u.y < 0.135 && abs(e.x) < 0.82 && n2(float2(u.x * 13 + a * 20, 1)) > 0.28 && frac(u.x * 11) > 0.16 ? two : one; if (any(abs(e) > 0.94)) c = two; c *= 0.55 + 0.6 * dirt; if (!front) c = float3(0.29, 0.265, 0.215) * (0.5 + 0.6 * dirt); thin = 0.3; if (e.x + e.y > 1.75 - 0.5 * b) discard;
    } else if (kind == BALL) { float3 q = i.m * 3 + a * 50; m = normalize(m + (float3(n2(q.xy * 2.1), n2(q.yz * 2.1), n2(q.zx * 2.1)) - 0.5) * 1.5); c = (d < 0.7 ? float3(0.31, 0.285, 0.24) : float3(0.25, 0.16, 0.055)) * (0.55 + 0.6 * dirt); }
    else if (kind == CUP) { c = u.x < 0 ? (u.y > 0.5 ? float3(0.05, 0.03, 0.02) : float3(0.27, 0.25, 0.21)) : lerp(float3(0.25, 0.018, 0.014), float3(0.31, 0.285, 0.24), stripes(u.x * 6, 0.06)); if (u.x >= 0 && u.y > 0.93) c = float3(0.31, 0.29, 0.25); c *= 0.45 + 0.7 * dirt; shine = 0.05; }
    else if (kind == CAN) { float3 q = d < 0.3 ? float3(0.40, 0.03, 0.03) : d < 0.55 ? float3(0.03, 0.10, 0.22) : d < 0.75 ? float3(0.05, 0.16, 0.06) : float3(0.28, 0.27, 0.26); c = u.x < 0 || abs(u.y - 0.5) > 0.44 ? float3(0.34, 0.34, 0.34) : abs(u.y - 0.5 + 0.12 * sin(u.x * TAU)) < 0.10 ? float3(0.5, 0.48, 0.42) : q; float rust = ss(0.55, 0.8, dirt); c = lerp(c, float3(0.11, 0.045, 0.02), rust); shine = 0.55 * (1 - rust); }
    else if (kind == BAG) { float3 q = i.m * 2 + a * 50; m = normalize(m + (float3(n2(q.xy * 2.7), n2(q.yz * 2.7), n2(q.zx * 2.7)) - 0.5) * 1.8); c = (d < 0.35 ? float3(0.30, 0.295, 0.28) : d < 0.8 ? float3(0.022, 0.022, 0.025) : float3(0.24, 0.13, 0.03)) * (0.7 + 0.5 * dirt); thin = 0.45; shine = 0.16; }
    else if (kind == SNOW) { float r = dot(e, e); if (r > 1 || h2((int2)i.p.xy) > i.l.y * (1.25 - r)) discard; c = 0.62; thin = 0.6; }
    else if (kind == GLIT) { c = d < 0.34 ? float3(0.46, 0.45, 0.43) : d < 0.60 ? float3(0.42, 0.27, 0.06) : d < 0.78 ? float3(0.36, 0.030, 0.045) : d < 0.90 ? float3(0.04, 0.11, 0.30) : float3(0.33, 0.31, 0.27); c *= 0.4 + 0.7 * dirt; shine = d < 0.90 ? 0.75 * (0.35 + 0.65 * b) : 0; }
    else if (kind == TWIG) { float y0 = e.y - 0.20 * sin(e.x * 2.1 + a * 6), x0 = frac(e.x * 1.7 + b * 3) - 0.5, th = 0.075 + fw.y * 0.6; bool stem = abs(y0) < th * (1 - 0.5 * saturate(e.x)), side = e.x > -0.6 && abs(abs(y0) - (x0 + 0.5) * 0.75) < th * 0.8 && abs(y0) < 0.75 * n2(float2(floor(e.x * 1.7 + b * 3) + a * 30, sign(y0))); if (!stem && !side) discard; c = lerp(float3(0.10, 0.066, 0.038), float3(0.235, 0.175, 0.095), d) * (0.6 + 0.6 * dirt); thin = 0.2; }
    else { float j = 0.72 + 0.28 * n2(float2(u.x * 6 + a * 40, step(0, e.y) * 9)); if (abs(e.y) > j || abs(e.x) > 0.75 + 0.25 * n2(float2(u.y * 5 + b * 30, step(0, e.x) * 7))) discard; c = d < 0.45 ? float3(0.028, 0.025, 0.024) : d < 0.68 ? float3(0.27, 0.245, 0.20) : d < 0.80 ? float3(0.15, 0.018, 0.015) : float3(0.12, 0.080, 0.045); c *= 0.6 + 0.7 * dirt; thin = 0.25; }
    if (kind != SNOW && kind != LEAF && kind != TWIG) { float g = n2(u * 2.3 + b * 61 + a * 17); c = lerp(c, float3(0.085, 0.070, 0.052) * (0.5 + 0.9 * dirt), saturate(0.22 + 0.55 * g)) * 0.85; shine *= 0.7; }      /* it has lain in the road for weeks */
    float3 ember = 0; if (i.l.y > 0 && kind != SNOW) { float q = n2(u * 6 + a * 33) * 0.55 + n2(u * 15 + b * 71) * 0.25 + (1 - max(abs(e.x), abs(e.y))) * 0.45, at = i.l.y * 1.25 - 0.05, x = q - at; if (x < 0) discard; c *= saturate(x * 5) * 0.95 + 0.05; ember = float3(1.0, 0.20, 0.022) * exp(-x * 34) * (0.5 + 0.7 * n2(u * 21 + time.y * 5)) * 5.5 / expo; }
    if (dot(m, v) > 0) m = -m; float s = dot(m, sun.xyz), day = saturate(s) + thin * 0.55 * saturate(-s); float3 o = c * (sunc.rgb * day * i.l.x + lerp(dn.rgb, up.rgb, m.z * 0.5 + 0.5) + i.e); if (shine > 0) { float3 hv = normalize(sun.xyz - v); o += shine * (sunc.rgb * i.l.x * pow(saturate(dot(m, hv)), 36) * 1.6 + up.rgb * 0.35 * pow(1 - saturate(-dot(m, v)), 3)); }
    return float4(o + ember, 1);
}
/* What it takes from the ground: the sun's light, and a little of the sky's. */
struct SV { float4 p : SV_Position; nointerpolation float3 c : TEXCOORD0; nointerpolation float3 x : TEXCOORD1; nointerpolation float3 y : TEXCOORD2; nointerpolation float4 k : TEXCOORD3; };
SV vs_shade(uint i : SV_VertexID, uint id : SV_InstanceID)
{
    use(VIEW); SV o = (SV)0; o.p = float4(0, 0, -5, 1); Piece P = TL[TI[who * SEES + SPARKS + id]]; uint kind = (P.is & 0xFFFF) - 1; Kind K = kind_of(kind, P.tint); float2 e = QUAD[i] * 2 - 1; float s = max(K.s.x, K.s.y), l = length(P.p - eye.xyz); if (l > 110 || P.age < 0.2 || kind == SNOW || kind == GLIT) return o; s *= calm(P, kind); if (s < 0.03) return o;
    o.c = P.p; { float g = s / max(K.s.x, K.s.y); o.x = turn(P.q, float3(K.s.x * g, 0, 0)); o.y = turn(P.q, float3(0, K.s.y * g * (kind == TWIG ? 0.3 : 1), 0)); } o.k = float4(K.plate && kind != BAG ? kind == LEAF ? 1 : 0 : 2, s, P.lit * sun.w * saturate(1.4 - l / 80), kind == LEAF ? 0.8 : 1);
    float3 d = normalize(P.p - eye.xyz), a = normalize(float3(d.y, -d.x, 0)), b = cross(a, d); float2 throw_ = sun.z > 0.15 ? sun.xy / sun.z : 0; float drop = min(P.still > 0 || !(P.is & 0x10000) ? 0.25 : 2.5, 2.5); float3 mid = P.p - float3(throw_, 1) * drop * 0.5; float R = s * 1.7 + drop * 0.5 * length(float3(throw_, 1)) + 0.1; if (drop > 1 && l < 8) return o;
    o.p = clip01(mid + a * e.x * R + b * e.y * R - d * min(R, l * 0.3)); return o;
}
float4 ps_shade(SV i) : SV_Target
{
    use(VIEW); float z = Z.Load(int3(i.p.xy, 0)); if (z >= 1) discard; float3 P = eye.xyz + far_at(i.p.xy) * share(z), r = i.c - P; float s = i.k.y, dark = 0; if (dot(r, r) > (s * 3 + 6) * (s * 3 + 6)) discard; float3 L = sun.xyz;
    if (i.k.x < 1.5) { float3 N = normalize(cross(i.x, i.y)); float ln = dot(L, N); if (abs(ln) > 0.08) { float t = dot(r, N) / ln; if (t > 0.004) { float3 q = P + L * t - i.c; float2 e = float2(dot(q, i.x) / dot(i.x, i.x), dot(q, i.y) / dot(i.y, i.y)); float soft = 0.12 + t * 0.35 / s, x = i.k.x > 0.5 ? length(e) : max(abs(e.x), abs(e.y)); dark = (1 - ss(0.95 - soft, 0.95 + soft, x)) / (1 + soft * soft * 0.6); } } }
    else { float t = dot(r, L); if (t > 0) { float x = length(r - L * t) / s, soft = 0.15 + t * 0.35 / s; dark = (1 - ss(0.9 - soft, 0.9 + soft, x)) / (1 + soft * soft * 0.6); } }
    float near = length(r) / s, sky = exp(-near * near * 1.1) * 0.42 * saturate(r.z * 12 + 0.6); return float4((1 - dark * i.k.z * i.k.w * 0.9) * (1 - sky).xxx, 1);
}
/* ---- sparks ---- */
struct KV { float4 p : SV_Position; float2 u : TEXCOORD0; float d : TEXCOORD1; nointerpolation float3 c : TEXCOORD2; nointerpolation float k : TEXCOORD3; };
KV vs_spark(uint i : SV_VertexID, uint id : SV_InstanceID)
{
    use(VIEW); KV o; Spark P = TS[TI[who * SEES + id]]; float2 c = QUAD[i]; float t = P.life / P.all, heat = P.heat * (P.kind == 1 ? pow(t, 0.45) : pow(t, 0.7)), f = eye.w / length(rx.xyz); float3 a = P.p, b = a - P.v * time.w, to = a - eye.xyz; float l = length(to), wide = P.size * (P.kind == 1 ? 0.75 + 0.25 * sin(P.seed * 90 + time.y * 13) : 1), least = 0.80 * l / f, w = max(min(wide, 5.0 * l / f), least);
    float3 dir = a - b; float len = length(dir); dir = len > 1e-3 ? dir / len : float3(0, 0, 1); float3 side = cross(dir, to / l); float sl = length(side); side = sl > 0.05 ? side / sl : normalize(cross(to / l, float3(0.3, 0.2, 0.9))); float3 ahead = normalize(cross(to / l, side)); if (dot(ahead, dir) < 0) ahead = -ahead;
    float3 at = lerp(b, a, c.y) + side * (c.x * 2 - 1) * w * 2.2 + ahead * (c.y * 2 - 1) * w * 2.2; o.p = clip01(at); o.u = float2(c.x * 2 - 1, c.y * 2 - 1); o.d = l; o.k = len / (len + w * 4.4);
    float flick = P.kind == 1 ? 0.55 + 0.45 * sin(P.seed * 311 + time.y * (17 + 23 * P.seed)) : 0.8 + 0.4 * h2(int2(P.seed * 9999, time.z)); o.c = glow(heat) * flick * (wide / w) * (P.kind == 2 ? 26 : P.kind == 1 ? 15 : 24) / expo * saturate((l - 2) * 0.3) / (1 + len * 0.12); return o;
}
float4 ps_spark(KV i) : SV_Target
{
    use(VIEW); float end = length(far_at(i.p.xy)) * share(Z.Load(int3(i.p.xy, 0))); if (i.d > end + 0.25) discard; float y = saturate((abs(i.u.y) - i.k) / max(1 - i.k, 1e-3)), q = i.u.x * i.u.x + y * y; float x = 0; float tail = saturate(i.u.y * 0.5 + 0.5), thin = lerp(1, 0.30 + 0.70 * tail, i.k); q = i.u.x * i.u.x / (thin * thin) + y * y; x = exp(-q * 7.5) + 0.06 * saturate(1 - q) * saturate(1 - q);
    float3 c = i.c * x * lerp(1, 0.12 + 0.88 * tail * tail, i.k) * saturate(1 - q); return float4(c * min(1, SPARK_MOST / max(max(c.r, c.g), max(c.b, 1e-3))), 0);
}
float4 ps_glow(float4 p : SV_Position) : SV_Target      /* the light of the sparks on what stands around them */
{
    use(VIEW); float z = Z.Load(int3(p.xy, 0)); if (z >= 1) discard; float3 P = eye.xyz + far_at(p.xy) * share(z); float2 g = (P.xy / GCELL - (floor(eye.xy / GCELL) - GLOW / 2)) / GLOW; if (any(g < 0) || any(g > 1)) discard; g.x = (clamp(g.x, 0.5 / GLOW, 1 - 0.5 / GLOW) + who) * 0.25; float4 l = TG.SampleLevel(cl, g, 0); if (l.r < 0.0004) discard;
    float h = P.z - l.a; return float4(clamp(own((int2)p.xy), 0.015, 0.7) * l.rgb * 6.5 / expo / (1 + h * h * 0.12), 0);
}
/* ---- for the upscaler: where a piece was in the last picture, and that nothing of before counts where it flies ---- */
struct MV { float4 p : SV_Position; float4 was : TEXCOORD0; float d : TEXCOORD1; nointerpolation float flies : TEXCOORD2; };
struct MO { float2 v : SV_Target0; float c : SV_Target1; };
MV moved(PV o, Piece P) { MV r; r.p = o.p; bool f = (P.is & 0x10000) != 0; float3 w = o.w - (f ? P.v * time.x : 0); const View q = V[VIEW]; r.was = w.x * q.la0 + w.y * q.la1 + w.z * q.la2 + q.la3; r.d = o.p.w; r.flies = f ? 0.8 : 0; return r; }
MV vs_move(uint i : SV_VertexID, uint id : SV_InstanceID) { return moved(vs_litter(i, id), TL[TI[VIEW * SEES + SPARKS + id]]); }
MV vs_move_far(uint i : SV_VertexID, uint id : SV_InstanceID) { return moved(vs_litter_far(i, id), TL[TI[VIEW * SEES + SPARKS + LITTER + id]]); }
MO ps_move(MV i)
{
    use(VIEW); float l = share(Z.Load(int3(i.p.xy, 0))) * eye.w; if (abs(l - i.d) > 0.03 + l * 0.0015 || i.was.w < 0.3) discard; MO o; float2 at = i.p.xy - view.xy - V[VIEW].jit.xy, to = float2(i.was.x / i.was.w * 0.5 + 0.5, 0.5 - i.was.y / i.was.w * 0.5) * (view.zw - view.xy); o.v = to - at; o.c = i.flies; return o;
}
MO ps_spark_cover(KV i) { MO o; o.v = 0; o.c = saturate(max(ps_spark(i).r, 0) * expo * 0.8) * 0.9; return o; }
