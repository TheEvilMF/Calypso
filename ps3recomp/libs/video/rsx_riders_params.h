// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_riders_params.h: how the four horsemen of Minion's first special ride: their bones at the gallop, what the shaders of rsx_riders.hlsl are given, worked out from the title's word
 * (rsx_rider, rsx_muzzle, rsx_hit, rsx_hoof). Also for the bench that draws them without the title (tools/riders/bench.cpp). All of it by time or by the way run, nothing by frames. */
#ifndef RSX_RIDERS_PARAMS_H
#define RSX_RIDERS_PARAMS_H
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "rsx_riders_mesh.h"
#include "rsx_riders_path.h"
enum { RSX_RIDERS = 12, RSX_MUZZLES = 12, RSX_HITS = 12, RD_THINGS = RSX_RIDERS + RSX_MUZZLES + RSX_HITS, RD_CAPS = 20, RD_LIGHTS = 48, RD_PRINTS = 240, RD_PUFFS = 96, RD_SPARKS = 220, RD_PIECES = 13, RD_PIECE_CORNERS = 240 };
typedef struct {      /* the cbuffer S of rsx_riders.hlsl; as the storm's up to dn */
    float eye[4], r0[4], rx[4], ry[4], pic[4], part[4], view[4], vp[16], sun[4], sunc[4], up[4], dn[4];
    float at[4];            /* a rider: the ground under him, how large; a muzzle: its mouth; a hit: the ground there */
    float x[4], y[4], z[4]; /* his right, the way he rides, up from the ground; w: which of the four, seconds since it began, how far it has burst 0..1 */
    float move[4];          /* feet a second; a number of its own 0..1 */
    float more[4];          /* what it is: 0 rider, 1 muzzle, 2 hit; how bright its fire is now; strength; how large the death's one is */
    float tank[4];          /* a muzzle: the ground under the tank, 1 = there is one; a rider: to which side what is loose on him streams */
    float disp[4];          /* what a colour is multiplied with so that it looks the same under every sky */
    float cap[RD_CAPS * 2][4];      /* what burns on him, rods in his own feet: from (radius), to (how long its flames are) */
    float bone[RD_BONES * 3][4];    /* his bones: three rows each */
} riders_params;
typedef struct { float n[4]; /* lights, prints */ float light[RD_LIGHTS * 2][4]; /* where, how far it reaches; colour, how large it is */ float print[RD_PRINTS * 3][4]; /* where, age; up, which; way, size */ } riders_all;      /* the cbuffer H */

static float rd_lim(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float rd_ss(float a, float b, float x) { x = rd_lim((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static float rd_num(uint32_t seed) { uint32_t h = seed * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return (float)(h >> 8) / 16777216.f; }
static float rd_hash(float n) { const double s = sin((double)n * 12.9898 + 4.1414) * 43758.5453; return (float)(s - floor(s)); }
static float rd_flick(float t, float seed) { float s = 0, a = .5f, f = 7; for (int i = 0; i < 3; i++) { const float x = t * f + seed * 37 + i * 11.3f, k = floorf(x), u = x - k; s += a * (rd_hash(k) + (rd_hash(k + 1) - rd_hash(k)) * u * u * (3 - 2 * u)); a *= .5f; f *= 2.3f; } return .72f + .64f * s; }
static void rd_unit(float* v) { const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 1e-6f) for (int i = 0; i < 3; i++) v[i] /= l; else { v[0] = v[1] = 0; v[2] = 1; } }
static void rd_cross(const float* a, const float* b, float* o) { const float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0]; o[0] = x; o[1] = y; o[2] = z; }
static float rd_dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

/* ---- the gallop. For each leg, from its hoof's touching down (0) round to the next (1): the angles of its bones against straight down, degrees, the lower end forwards is above 0.
 * Fore: shoulder blade, upper arm, forearm, cannon, pastern. Hind: thigh, shank, cannon, pastern. The hoof stands on the ground from 0 to .24. */
enum { RD_KEYS = 11 };
static const float k_rd_fore[RD_KEYS][6] = {      /* when */
    { 0.00f,  34, -20,  26,  27,  50 }, { 0.08f,  29, -32,   9,  10,  58 }, { 0.16f,  23, -45, -11, -10,  45 }, { 0.24f,  17, -56, -29, -34,   2 },
    { 0.33f,  14, -58, -32, -82, -78 }, { 0.44f,  18, -50, -12, -118, -150 }, { 0.56f, 25, -32, 28, -112, -160 }, { 0.68f, 32, -14, 62, -62, -118 },
    { 0.79f,  37,  -4,  76,   8, -28 }, { 0.89f,  38,  -5,  64,  56,  38 }, { 0.96f,  36, -13,  40,  42,  50 } };
static const float k_rd_hind[RD_KEYS][5] = {
    { 0.00f,  50,  -8,  30,  56 }, { 0.08f,  34, -24,  14,  60 }, { 0.16f,  15, -40,  -4,  42 }, { 0.24f,  -6, -52, -34,  -6 },
    { 0.32f, -14, -72, -58, -72 }, { 0.42f,   4, -98, -44, -112 }, { 0.54f, 34, -96, -8, -96 }, { 0.66f, 56, -68, 24, -52 },
    { 0.78f,  66, -26,  50,   6 }, { 0.88f,  64,   0,  54,  48 }, { 0.95f,  57,  -3,  42,  58 } };
static float rd_keys(const float* k, int cols, int c, float t)      /* a smooth way through the keys, round and round */
{
    t -= floorf(t); int i = RD_KEYS - 1; while (i > 0 && k[i * cols] > t) i--; const int n = RD_KEYS, a = (i + n - 1) % n, b = i, d = (i + 1) % n, e = (i + 2) % n; const float tb = k[b * cols], ta = k[a * cols] - (a > b ? 1 : 0), td = k[d * cols] + (d < b ? 1 : 0), te = k[e * cols] + (e < b ? 1 : 0);
    const float pa = k[a * cols + c], pb = k[b * cols + c], pd = k[d * cols + c], pe = k[e * cols + c], h = td - tb, u = (t - tb) / h, mb = (pd - pa) / (td - ta) * h, md = (pe - pb) / (te - tb) * h, u2 = u * u, u3 = u2 * u; return pb * (2 * u3 - 3 * u2 + 1) + mb * (u3 - 2 * u2 + u) + pd * (3 * u2 - 2 * u3) + md * (u3 - u2);
}
typedef struct { float x[3], y[3], z[3], o[3]; } rd_frame;      /* its axes and its joint, in the rider's own feet: x right, y the way he rides, z up from the ground */
static void rd_place(const rd_frame* f, float x, float y, float z, float o[3]) { for (int i = 0; i < 3; i++) o[i] = f->o[i] + f->x[i] * x + f->y[i] * y + f->z[i] * z; }
static rd_frame rd_turn(const rd_frame* f, float ox, float oy, float oz, float pitch, float yaw, float roll)      /* a frame in a frame: pitch lifts what lies ahead, yaw turns it to the left, roll lifts the right */
{
    rd_frame o; rd_place(f, ox, oy, oz, o.o); const float cp = cosf(pitch), sp = sinf(pitch), cy = cosf(yaw), sy = sinf(yaw), cr = cosf(roll), sr = sinf(roll);
    const float X[3] = { cy * cr - sy * sp * sr, sy * cr + cy * sp * sr, -cp * sr }, Y[3] = { -sy * cp, cy * cp, sp }, Z[3] = { cy * sr + sy * sp * cr, sy * sr - cy * sp * cr, cp * cr }; for (int i = 0; i < 3; i++) { o.x[i] = f->x[i] * X[0] + f->y[i] * X[1] + f->z[i] * X[2]; o.y[i] = f->x[i] * Y[0] + f->y[i] * Y[1] + f->z[i] * Y[2]; o.z[i] = f->x[i] * Z[0] + f->y[i] * Z[1] + f->z[i] * Z[2]; } return o;
}
static rd_frame rd_hang(const float at[3], float deg, float out)      /* a bone of a leg: it hangs from `at`, deg against straight down, `out` to the side */
{
    rd_frame o; memcpy(o.o, at, 12); const float a = deg * .0174533f; float d[3] = { out, sinf(a), -cosf(a) }; rd_unit(d); for (int i = 0; i < 3; i++) o.z[i] = -d[i]; const float r[3] = { 1, 0, 0 }; rd_cross(o.z, r, o.y); rd_unit(o.y); rd_cross(o.y, o.z, o.x); return o;
}
static rd_frame rd_rod(const float a[3], const float b[3], const float ahead[3])      /* a bone from a to b (along its -z), its y towards `ahead` */
{
    rd_frame o; memcpy(o.o, a, 12); for (int i = 0; i < 3; i++) o.z[i] = a[i] - b[i]; rd_unit(o.z); rd_cross(ahead, o.z, o.x); rd_unit(o.x); rd_cross(o.z, o.x, o.y); return o;
}
static void rd_knee(const float a[3], float to[3], float l1, float l2, const float hint[3], float k[3])      /* two bones that reach from a to `to` (drawn nearer when it is too far): where they bend */
{
    float d[3]; for (int i = 0; i < 3; i++) d[i] = to[i] - a[i]; float l = sqrtf(rd_dot(d, d)); const float most = (l1 + l2) * .985f; if (l > most) { for (int i = 0; i < 3; i++) to[i] = a[i] + d[i] * most / l; for (int i = 0; i < 3; i++) d[i] = to[i] - a[i]; l = most; } if (l < 1e-3f) l = 1e-3f; for (int i = 0; i < 3; i++) d[i] /= l;
    const float x = (l * l + l1 * l1 - l2 * l2) / (2 * l), y = sqrtf(rd_lim(l1 * l1 - x * x, 0, 99)), h = rd_dot(hint, d); float s[3]; for (int i = 0; i < 3; i++) s[i] = hint[i] - d[i] * h; rd_unit(s); for (int i = 0; i < 3; i++) k[i] = a[i] + d[i] * x + s[i] * y;
}
/* where the bones of a leg meet its body, how long they are */
static const float k_rd_beat[4] = { .44f, .30f, .11f, 0 };      /* when each hoof comes down: fore right (it leads), fore left, hind right, hind left; from .68 on all four are in the air, drawn together under him */
static float rd_leg(const rd_frame* body, int leg, float side, float t, rd_frame* o)      /* leg: 0 fore, 1 hind; returns how high its hoof's sole is */
{
    float p[3], q[3]; if (leg) rd_place(body, side * .54f, -1.45f, -.80f, p); else rd_place(body, side * .43f, 1.02f, -.02f, p); const float out = side * (leg ? .24f : .07f); const int n = leg ? 4 : 5; static const float lf[5] = { 1.75f, 1.10f, 1.75f, 1.12f, .52f }, lh[4] = { 1.55f, 1.60f, 1.42f, .52f };
    for (int i = 0; i < n; i++) { o[i] = rd_hang(p, leg ? rd_keys(k_rd_hind[0], 5, 1 + i, t) : rd_keys(k_rd_fore[0], 6, 1 + i, t), i ? out * .5f : (leg ? out : side * .16f)); rd_place(&o[i], 0, 0, -(leg ? lh[i] : lf[i]), q); memcpy(p, q, 12); }
    rd_place(&o[n - 1], 0, -.17f, -.69f, q); return q[2];      /* the middle of the sole: hoof() of tools/riders/horse.py */
}
#define RD_LIVE 60
static float s_rd_high[RD_LIVE]; static int s_rd_known;
static void rd_body(float t, float high, float lively, rd_frame* body, rd_frame* loin)      /* his trunk: it rocks, its hind part is drawn under it and stretched */
{
    const float w = 6.2831853f * t; rd_frame root = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 0, 0, high } }; *body = rd_turn(&root, 0, 0, 0, (.045f + .115f * sinf(w - 1.35f)) * lively, .03f * sinf(w + .5f), .035f * sinf(w + 1.1f)); *loin = rd_turn(body, 0, -1.1f, 0, (.12f + .22f * sinf(w + 1.9f)) * lively, 0, 0);
}
static float rd_high(float t)      /* how high his back has to be so that the hoof that stands meets the ground: worked out once for the whole stride */
{
    if (!s_rd_known) {
        float raw[RD_LIVE]; for (int i = 0; i < RD_LIVE; i++) { const float u = (float)i / RD_LIVE; rd_frame b, l, o[5]; rd_body(u, 0, 1, &b, &l); float s = 0, sw = 0; for (int k = 0; k < 4; k++) { float v = u - k_rd_beat[k]; v -= floorf(v); const float z = rd_leg(k < 2 ? &b : &l, k >= 2, k & 1 ? -1.f : 1.f, v, o), a = rd_ss(-.03f, .05f, v > .8f ? v - 1 : v) * rd_ss(.30f, .20f, v > .8f ? v - 1 : v); s -= z * a; sw += a; } raw[i] = sw > .02f ? s / sw : -1; }
        for (int i = 0; i < RD_LIVE; i++) if (raw[i] < 0) { int a = i, b = i; while (raw[(a + RD_LIVE) % RD_LIVE] < 0) a--; while (raw[b % RD_LIVE] < 0) b++; const float u = (float)(i - a) / (float)(b - a); s_rd_high[i] = raw[(a + RD_LIVE) % RD_LIVE] * (1 - u) + raw[b % RD_LIVE] * u + .55f * 4 * u * (1 - u) * (float)(b - a) / RD_LIVE; } else s_rd_high[i] = raw[i];
        for (int n = 0; n < 3; n++) { float x[RD_LIVE]; for (int i = 0; i < RD_LIVE; i++) { float s = 0; for (int k = -2; k <= 2; k++) s += s_rd_high[(i + k + RD_LIVE) % RD_LIVE]; x[i] = s / 5; } memcpy(s_rd_high, x, sizeof x); } s_rd_known = 1;
    }
    t -= floorf(t); const float x = t * RD_LIVE; const int i = (int)x % RD_LIVE; const float u = x - floorf(x); return s_rd_high[i] * (1 - u) + s_rd_high[(i + 1) % RD_LIVE] * u;
}
static void rd_out(riders_params* p, int b, const rd_frame* f) { float (*r)[4] = &p->bone[b * 3]; for (int i = 0; i < 3; i++) { r[i][0] = f->x[i]; r[i][1] = f->y[i]; r[i][2] = f->z[i]; r[i][3] = f->o[i]; } }
static void rd_cap(riders_params* p, int i, const float a[3], const float b[3], float r, float l) { memcpy(p->cap[i * 2], a, 12); p->cap[i * 2][3] = r; memcpy(p->cap[i * 2 + 1], b, 12); p->cap[i * 2 + 1][3] = l; }
/* All bones at place t of the stride (0..1), time s; hoofs: where the middles of the soles are, in his feet */
static void rd_pose(riders_params* p, int which, float t, float s, float seed, int mirrored, float hoofs[4][3])
{
    rd_frame f[RD_BONES], leg[5]; const float w = 6.2831853f * t, big = 6.2831853f; memset(f, 0, sizeof f); rd_body(t, rd_high(t), 1, &f[RB_BODY], &f[RB_LOIN]); const rd_frame body = f[RB_BODY], loin = f[RB_LOIN];
    for (int k = 0; k < 4; k++) {
        const float side = (k & 1) ? -1.f : 1.f, own = mirrored ? -side : side; float v = t - k_rd_beat[k]; rd_leg(k < 2 ? &body : &loin, k >= 2, own, v, leg); const int first = k < 2 ? (own < 0 ? RB_SCAP_L : RB_SCAP_R) : (own < 0 ? RB_FEM_L : RB_FEM_R), n = k < 2 ? 5 : 4; memcpy(&f[first], leg, sizeof(rd_frame) * (size_t)n); if (hoofs) rd_place(&leg[n - 1], 0, -.17f, -.69f, hoofs[k]);
    }
    /* his neck works against his trunk: down and forward as the fore feet land, up as he is drawn together. Each of the four bears it his own way */
    static const float neck[4][5] = { { 42, 16, -66, 14, .85f }, { 25, 12, -36, 30, 1.25f }, { 12, 8, -42, 22, 1.1f }, { 45, 24, -76, 20, .9f } };      /* the lower and the upper half against the road, the head, how far the jaw is open, how much it works */
    { const float* k = neck[which]; const float beat = sinf(w - 2.4f) * 7 * k[4], shake = which == 2 ? 4 * sinf(s * 9 + seed * 9) : which == 1 ? 3 * sinf(s * 13) : 0, d = .0174533f; rd_frame h = body; f[RB_NECK1] = rd_turn(&h, 0, 1.95f, .06f, (k[0] + beat) * d, .05f * sinf(s * 3 + seed * 20), 0); f[RB_NECK2] = rd_turn(&f[RB_NECK1], 0, 1.30f, 0, (k[1] - k[0] * .15f + beat * .4f) * d, .05f * sinf(s * 3.3f + seed * 20), 0); f[RB_HEAD] = rd_turn(&f[RB_NECK2], 0, 1.12f, .08f, (k[2] - beat * 1.2f + shake) * d, .06f * sinf(s * 4.1f + seed), .10f * sinf(s * 3.7f + seed * 5)); f[RB_JAW] = rd_turn(&f[RB_HEAD], 0, .16f, -.21f, -(k[3] + 6 * sinf(w * 1 + 1)) * d, 0, 0); }
    f[RB_TAIL1] = rd_turn(&loin, 0, -2.05f, -.10f, -(.15f + .22f * sinf(w - .6f)) , .12f * sinf(w * 1 + 2), 0); f[RB_TAIL2] = rd_turn(&f[RB_TAIL1], 0, -.70f, 0, .20f + .25f * sinf(w - 1.6f), .20f * sinf(w + 1), 0);
    /* the rider goes with it, softer; his seat leaves the saddle a little */
    static const float ride[4][3] = { { -.10f, -.85f, 0 }, { -.62f, .10f, 0 }, { -.78f, -.15f, .10f }, { -.10f, -.30f, 0 } };      /* how he leans, turns, tilts */
    rd_frame seat = body; { const float* a = ride[which]; float o[3]; rd_place(&body, 0, -.12f, .50f + .07f * sinf(w + 2.2f), o); memcpy(seat.o, o, 12); rd_frame flat = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { o[0], o[1], o[2] } }; seat = rd_turn(&flat, 0, 0, 0, .05f * sinf(w - 1.0f), 0, 0); f[RB_SEAT] = seat; f[RB_CHEST] = rd_turn(&seat, 0, 0, .12f, a[0] + .07f * sinf(w + .4f), a[1], a[2] + .04f * sinf(w)); f[RB_HOOD] = rd_turn(&f[RB_CHEST], 0, .04f, 2.05f, -a[0] * .75f - .06f + .05f * sinf(w + 1.4f), -a[1] * .92f + .05f * sinf(s * 2 + seed), 0); }
    const rd_frame chest = f[RB_CHEST]; rd_frame flat = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { chest.o[0], chest.o[1], chest.o[2] } }; float gr[2][3], hint[2][3] = { { -.8f, -.3f, -1 }, { .8f, -.3f, -1 } }; const float ahead[3] = { 0, 1, 0 }, up_[3] = { 0, 0, 1 }; rd_frame th = flat, t2 = flat, t3 = flat; (void)up_;
    rd_place(&f[RB_NECK1], -.42f, .55f, .05f, gr[0]); rd_place(&f[RB_NECK1], .42f, .55f, .05f, gr[1]);      /* the reins */
    if (which == 0) {      /* CONQUEST draws his bow: the left arm stretched out ahead, the right hand at his cheek */
        const float sway = .05f * sinf(w + .8f); rd_frame aim = rd_turn(&flat, -.30f, .10f, 2.15f, .06f + sway, .10f, 0); rd_place(&aim, 0, 2.35f, 0, gr[0]); rd_place(&aim, .10f, -.42f, 0, gr[1]); th = aim; memcpy(th.o, gr[0], 12); th = rd_turn(&th, 0, 0, 0, 0, 0, -.22f); t3 = aim; memcpy(t3.o, gr[1], 12); hint[0][2] = -.6f; hint[1][0] = 1; hint[1][1] = -.6f; hint[1][2] = .25f; }
    else if (which == 1) { const float sw = .28f * sinf(s * 5.2f + seed * 7); rd_place(&flat, .72f, .10f, 3.15f + .12f * sinf(w), gr[1]); th = flat; memcpy(th.o, gr[1], 12); th = rd_turn(&th, 0, 0, 0, .62f + sw, .30f, .16f); hint[1][0] = 1; hint[1][1] = .3f; hint[1][2] = .2f; }      /* WAR swings his sword over his head */
    else if (which == 2) {      /* FAMINE holds his scales out; the pans stream back and swing */
        rd_place(&flat, -1.35f, 1.55f, 2.30f + .10f * sinf(w), gr[0]); th = flat; memcpy(th.o, gr[0], 12); th = rd_turn(&th, 0, 0, 0, 0, .85f, .22f * sinf(s * 6.3f + seed * 3)); float a[3], b[3]; rd_place(&th, -1.42f, 0, 0, a); rd_place(&th, 1.42f, 0, 0, b); t2 = rd_hang(a, -38 + 14 * sinf(s * 7.1f), .10f * sinf(s * 5)); t3 = rd_hang(b, -38 + 14 * sinf(s * 7.9f + 2), .10f * sinf(s * 5.7f)); hint[0][2] = -1.4f; }
    else { th = rd_turn(&flat, .30f, 1.02f, 1.30f, -.16f + .06f * sinf(w), 3.14159f - .52f, .30f + .05f * sinf(s * 2.7f)); rd_place(&th, 0, .02f, 1.15f, gr[1]); rd_place(&th, 0, .02f, -.55f, gr[0]); hint[1][0] = 1; hint[1][2] = -.7f; }      /* DEATH holds the scythe before him with both hands, its blade over the horse's head */
    f[RB_THING] = th; f[RB_THING2] = t2; f[RB_THING3] = t3;
    for (int k = 0; k < 2; k++) {
        const float side = k ? 1.f : -1.f; float a[3], b[3]; rd_place(&chest, side * .66f, -.06f, 1.66f, a); rd_knee(a, gr[k], 1.22f, 1.30f, hint[k], b); f[k ? RB_UARM_R : RB_UARM_L] = rd_rod(a, b, ahead); f[k ? RB_FARM_R : RB_FARM_L] = rd_rod(b, gr[k], ahead);
        float hip[3], foot[3], kn[3]; rd_place(&seat, side * .36f, .10f, .0f, hip); rd_place(&body, side * 1.16f, .55f, -1.75f, foot); { const float h[3] = { side * .55f, 1, .25f }; rd_knee(hip, foot, 1.72f, 1.62f, h, kn); } f[k ? RB_THIGH_R : RB_THIGH_L] = rd_rod(hip, kn, ahead); f[k ? RB_SHIN_R : RB_SHIN_L] = rd_rod(kn, foot, ahead);
    }
    for (int i = 0; i < RD_BONES; i++) rd_out(p, i, &f[i]);
    /* what burns on him */
    float a[3], b[3]; int c = 0;
#define RD_FROM(bone, x, y, z) rd_place(&f[bone], x, y, z, a)
#define RD_TO(bone, x, y, z, r, l) do { rd_place(&f[bone], x, y, z, b); rd_cap(p, c++, a, b, r, l); } while (0)
    RD_FROM(RB_HEAD, 0, .10f, .35f); RD_TO(RB_NECK2, 0, .30f, .42f, .52f, 6.0f); memcpy(a, b, 12); RD_TO(RB_NECK1, 0, .10f, .50f, .62f, 7.0f);      /* mane */
    RD_FROM(RB_TAIL1, 0, 0, 0); RD_TO(RB_TAIL2, 0, -.6f, .05f, .50f, 9.0f); RD_FROM(RB_CHEST, -.8f, -.35f, 1.35f); RD_TO(RB_CHEST, .8f, -.35f, 1.35f, .55f, 7.0f); { const float* const o_ = f[RB_CHEST].o; const float out_ = which == 0 || which == 2 ? -.4f : .4f, g_[3] = { o_[0], o_[1] - 1.2f, o_[2] + 1.0f }, h_[3] = { o_[0] + out_, o_[1] - 3.3f, o_[2] - .4f }; rd_cap(p, c++, g_, h_, .62f, 5.0f); }      /* tail, shoulders, cloak: where vs_horse lets it stream */
    RD_FROM(RB_HOOD, 0, -.1f, .3f); RD_TO(RB_HOOD, 0, -.6f, .85f, .45f, 4.6f); RD_FROM(RB_BODY, 0, .6f, .35f); RD_TO(RB_LOIN, 0, -1.8f, .1f, .62f, 5.5f);
    for (int k = 0; k < 2; k++) { const int s_ = k ? RB_SCAP_R : RB_SCAP_L, h = k ? RB_FEM_R : RB_FEM_L; RD_FROM(s_ + 3, 0, 0, -.2f); RD_TO(s_ + 4, 0, 0, -.7f, .32f, 5.2f); RD_FROM(h + 2, 0, 0, -.1f); RD_TO(h + 3, 0, 0, -.7f, .32f, 5.8f); RD_FROM(s_ + 1, 0, 0, 0); RD_TO(s_ + 2, 0, 0, -1.3f, .28f, 2.6f); RD_FROM(h, 0, 0, -.2f); RD_TO(h + 1, 0, 0, -1.2f, .34f, 3.4f); }
    RD_FROM(RB_HEAD, 0, 2.05f, -.35f); RD_TO(RB_JAW, 0, 1.05f, -.35f, .20f, 3.0f);      /* his breath */
    if (which == 0) { RD_FROM(RB_THING3, 0, 1.2f, 0); RD_TO(RB_THING3, 0, 3.2f, 0, .13f, 2.6f); RD_FROM(RB_THING, 0, -.6f, 1.8f); RD_TO(RB_THING, 0, -.6f, -1.8f, .09f, 1.0f); } else if (which == 1) { RD_FROM(RB_THING, 0, 0, .8f); RD_TO(RB_THING, 0, 0, 5.2f, .30f, 3.8f); } else if (which == 2) { RD_FROM(RB_THING2, 0, 0, -1.5f); RD_TO(RB_THING2, 0, 0, -1.7f, .50f, 2.6f); RD_FROM(RB_THING3, 0, 0, -1.5f); RD_TO(RB_THING3, 0, 0, -1.7f, .50f, 2.6f); } else { RD_FROM(RB_THING, 0, 0, 3.9f); RD_TO(RB_THING, 0, -3.2f, 2.9f, .30f, 4.0f); }
#undef RD_FROM
#undef RD_TO
    if (which < 2) for (int i = 0; i < c - which; i++) { p->cap[i * 2][3] *= which ? .78f : .84f; p->cap[i * 2 + 1][3] *= which ? .66f : .78f; }      /* less fire round the first two: horse and rider are seen; War's sword (the last) burns as before */
    while (c < RD_CAPS) { const float none[3] = { 0, 0, -99 }; rd_cap(p, c++, none, none, .01f, .01f); } (void)big;
}

/* ---- what is remembered of each rider between the title's frames: how fast he is, his hoofs' prints */
typedef struct { uint32_t seed; int used; float at[3], v[3], age, ran, was; } rider_past;
typedef struct { float at[3], up[3], way[3], born, size; int which; uint32_t seed; } rd_print;
#define RD_STRIDE 27.f      /* feet of one stride of a horse 11 ft high as the eye wants it: at 230 ft/s a true one would be 72 */
#define RD_SIZE(w) ((w) == 3 ? 2.2f : 1.5f)
static float rd_ran(const rsx_rider* r, float seed) { return (r->stride > 0 ? r->stride : r->age * (r->which == 3 ? 2.55f : 3.05f + .25f * seed)) + seed * 3; }      /* how many strides he has done */
static void riders_frame(riders_params* p, const float at[3], const float way[3], const float up[3])      /* right, ahead, up from the ground */
{
    memcpy(p->at, at, 12); float y[3], z[3], x[3]; memcpy(z, up, 12); rd_unit(z); const float d = rd_dot(way, z); for (int i = 0; i < 3; i++) y[i] = way[i] - z[i] * d; rd_unit(y); rd_cross(y, z, x); rd_unit(x); memcpy(p->x, x, 12); memcpy(p->y, y, 12); memcpy(p->z, z, 12);
}
static void riders_rider(riders_params* p, const rsx_rider* r, const float v[3], float clock, float hoofs[4][3])
{
    const float n = rd_num(r->seed), ran = rd_ran(r, n); const int which = r->which & 3; riders_frame(p, r->at, r->way, r->up); p->at[3] = (r->size > 0 ? r->size : RD_SIZE(which)) * (.35f + .65f * rd_ss(0, .10f, r->age)); p->x[3] = (float)which; p->y[3] = r->age; p->z[3] = rd_lim(r->gone, 0, 1); memcpy(p->move, v, 12); p->move[3] = n;
    { static const float s[4] = { -.30f, .30f, -.30f, .20f }; p->tank[0] = s[which]; }      /* mane, tail and cloak stream outwards */ p->more[0] = 0; p->more[1] = rd_flick(clock, n); p->more[2] = 1; p->more[3] = ran; rd_pose(p, which, ran - floorf(ran), clock, n, r->seed & 1, hoofs);
    if (r->gone > 0) for (int i = 0; i < RD_BONES; i++) { float (*b)[4] = &p->bone[i * 3]; const float g = r->gone, k[3] = { rd_hash(i * 3.1f + n) - .5f, rd_hash(i * 5.7f + n) - .3f, rd_hash(i * 7.9f + n) - .35f }; b[0][3] += (b[0][3] * 1.1f + k[0] * 5) * g; b[1][3] += (k[1] * 8 + 2) * g; b[2][3] += ((b[2][3] - 5) * .7f + k[2] * 7) * g; }      /* it flies apart */
}
static void riders_muzzle(riders_params* p, const rsx_muzzle* m, float clock)
{
    const float up[3] = { 0, 0, 1 }; riders_frame(p, m->at, m->way, up); { float y[3]; memcpy(y, m->way, 12); rd_unit(y); memcpy(p->y, y, 12); rd_cross(p->x, y, p->z); rd_unit(p->z); } p->at[3] = .75f + .5f * m->strength; p->x[3] = (float)(m->which & 3); p->y[3] = m->age; p->z[3] = 0; p->move[3] = rd_num(m->seed); p->more[0] = 1; p->more[1] = rd_flick(clock * 1.5f, p->move[3]); p->more[2] = m->strength; memcpy(p->tank, m->tank, 12); p->tank[3] = m->tank[0] != 0 || m->tank[1] != 0 || m->tank[2] != 0 ? (m->way[2] > .9f ? 2.f : 1.f) : 0;      /* 2: straight up, no flames out of the brake's sides */
}
static void riders_hit(riders_params* p, const rsx_hit* h, float clock)
{
    const float way[3] = { cosf(rd_num(h->seed) * 6.28f), sinf(rd_num(h->seed) * 6.28f), 0 }; riders_frame(p, h->at, way, h->up); p->at[3] = (h->which & 3) == 3 ? 1.80f : 1.20f; p->at[3] *= .6f + .4f * rd_lim(h->strength, 0, 1); p->x[3] = (float)(h->which & 3); p->y[3] = h->age; p->z[3] = 0; p->move[3] = rd_num(h->seed);
    {      /* the eye of him who is hit: how near (tank[0], 0..1), how far his room reaches (tank[1], feet); for him the ball is at most six tenths of his picture wide */
        const float e[3] = { p->eye[0] - h->at[0], p->eye[1] - h->at[1], p->eye[2] - h->at[2] }, d = sqrtf(rd_dot(e, e)), near_ = 1 - rd_ss(40, 56, d); float mid[3], half = sqrtf(rd_dot(p->rx, p->rx)) * (p->view[2] - p->view[0]) * .5f; for (int i = 0; i < 3; i++) mid[i] = p->r0[i] + p->rx[i] * (p->view[0] + p->view[2]) * .5f + p->ry[i] * (p->view[1] + p->view[3]) * .5f; half = d * half / rd_lim(sqrtf(rd_dot(mid, mid)), 1e-3f, 1e9f); const float most = rd_lim(half * .60f / 12.5f, .45f, 9); const float ez = p->eye[2] - h->at[2], car = p->ry[3] > 0 ? sqrtf(p->ry[3] * p->ry[3] + ez * ez) : 0, to = car > d ? (car < d + 8 ? car : d + 8) : d;      /* his car has gone on a little already: up to there */ p->tank[0] = near_; p->tank[1] = rd_lim(to - 5.0f, 9, 40); p->tank[2] = p->tank[3] = 0; if (p->at[3] > most) p->at[3] += (most - p->at[3]) * near_; }
    p->more[0] = 2; p->more[1] = rd_flick(clock * 1.2f, p->move[3]); p->more[2] = h->strength;
}
/* how far the fire and smoke of hit i have gone because a younger one stands before them: from 1.2 s on they are not seen behind it and need not be drawn, 0..1 */
static float riders_covered(const rsx_hit* h, int n, int i)
{
    float o = 0; for (int k = 0; k < n; k++) if (k != i && h[k].age < h[i].age - .05f) { const float x = h[k].at[0] - h[i].at[0], y = h[k].at[1] - h[i].at[1]; if (x * x + y * y > 12 * 12) continue; const float g = rd_ss(1.2f, 1.45f, h[i].age) * rd_ss(.02f, .20f, h[k].age); if (g > o) o = g; } return o;
}
/* fires that lie over each other in the picture cost most and hide each other's edges: more than two of them, and the small picture is a third of the scene. r: their parts of it */
static float riders_grain(float grain, const float (*r)[4], int n)
{
    int most = 0; for (int i = 0; i < n; i++) { int c = 0; const float x = (r[i][0] + r[i][2]) * .5f, y = (r[i][1] + r[i][3]) * .5f; if (r[i][2] <= r[i][0]) continue; for (int k = 0; k < n; k++) if (r[k][2] > r[k][0] && x >= r[k][0] && x <= r[k][2] && y >= r[k][1] && y <= r[k][3]) c++; if (c > most) most = c; } return most > 2 && grain < 3 ? 3 : grain;
}
/* The colour that each of the four throws on what is round him. */
static const float k_rd_light[4][3] = { { 1.f, .66f, .26f }, { 1.f, .075f, .035f }, { 1.f, .30f, .055f }, { .36f, 1.f, .60f } };
static void riders_lamp(riders_all* a, const float at[3], float reach, int which, float bright, float large, const float disp[4]) { int i = (int)a->n[0]; if (i >= RD_LIGHTS || bright < .01f) return; a->n[0] += 1; memcpy(a->light[i * 2], at, 12); a->light[i * 2][3] = reach; for (int k = 0; k < 3; k++) a->light[i * 2 + 1][k] = k_rd_light[which & 3][k] * bright * disp[k]; a->light[i * 2 + 1][3] = large; }
static void riders_lights(riders_all* a, const riders_params* p)
{
    const int kind = (int)p->more[0], w = (int)p->x[3]; const float t = p->y[3], s = p->at[3]; float o[3];
    if (kind == 0) { for (int k = 0; k < 2; k++) { for (int i = 0; i < 3; i++) o[i] = p->at[i] + p->z[i] * (k ? 2.2f : 5.0f) * s + p->y[i] * (k ? -7.5f : .6f) * s; riders_lamp(a, o, 62 * s, w, (k ? 26 : 62) * s * s * p->more[1] * (w == 2 ? .72f : w == 1 ? 1.25f : w == 0 ? .70f : .85f) * (1 - .4f * p->z[3]), 2, p->disp); } }
    else if (kind == 1) { for (int i = 0; i < 3; i++) o[i] = p->at[i] + p->y[i] * 3.5f * s; riders_lamp(a, o, 95 * s, w, 720 * s * (expf(-t * 13) + .10f * expf(-t * 3.5f)) * p->more[1], 4, p->disp); }
    else { for (int i = 0; i < 3; i++) o[i] = p->at[i] + p->z[i] * (5 + 6 * rd_lim(t, 0, 1.5f)) * s; riders_lamp(a, o, 130 * s, w, 900 * s * s * (expf(-t * 9) + .30f * expf(-t * 2.2f)) * p->more[1], 6, p->disp); }
}
/* The title multiplies its picture with an exposure, bends it into a curve and tints it, another way on every map: nearly all of this is taken back (as skull_disp). */
static void riders_disp(float out[4], float expo, const float tint[3]) { const float l = .2126f * tint[0] + .7152f * tint[1] + .0722f * tint[2], e = powf(rd_lim(expo, .05f, 50), -.88f); for (int i = 0; i < 3; i++) out[i] = e * (l > .01f && tint[i] > .01f ? rd_lim(powf(tint[i] / l, -.65f), .5f, 2) : 1); out[3] = e; }
#endif
