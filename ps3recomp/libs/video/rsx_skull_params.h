// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_skull_params.h: what the shaders of rsx_skull.hlsl are given, worked out from the title's word (rsx_skull, rsx_jet), and the skull's file. Also for the bench that draws them without the title. */
#ifndef RSX_SKULL_PARAMS_H
#define RSX_SKULL_PARAMS_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { SK_DRAG = 24 };
typedef struct {      /* the cbuffer S of rsx_skull.hlsl */
    float eye[4], r0[4], rx[4], ry[4], pic[4], part[4], view[4], vp[16], sun[4], sunc[4], up[4], dn[4];      /* as the storm's (rsx_storm_params.h); eye[3]: a clock for what flickers, sunc[3]: how much of the sun reaches it */
    float at[4];            /* the skull's middle; how large it is, 1 = 6 ft from the chin to the tips of its horns */
    float ax[4], ay[4], az[4];      /* its own axes in the world: to its left hand side, the way it looks, up; w: jaw, seconds since the shot, seconds since the explosion (below 0: not yet) */
    float whip[4];          /* the far end of the lightning, how strong */
    float held[4];          /* the caught car's middle, its size */
    float more[4];          /* how far it is pulled in, its own number 0..1, height of the ground under the skull, under the held car */
    float hill[4];          /* how steeply the ground rises there, in x and in y; how bright its fire is now (it flickers); how close it is to bursting, 0..1 */
    float speed[4];         /* feet a second; how much of it is there */
    float lash[4];          /* where the far end of the lightning was a moment ago; how much the held car glows */
    float drag[SK_DRAG][4]; /* where the held car was dragged over the ground, the newest first; seconds ago, below 0: none */
    float jet[4], jway[4];  /* the turbine: its middle, how hot 0..1; the way of the fire, how long the jet is */
    float jmore[4];         /* seconds since it began, its own number, how far it has turned, radians, how much of the jet is there */
    float jbend[4];         /* how the jet bends when the car turns: feet aside for each foot along, squared */
    float sweep[4];         /* how fast the lightning goes round, radians a second */
    float heldv[4];         /* how fast the caught car is dragged, feet a second; how hard it scrapes over the ground, 0..1 */
    float disp[4];          /* what a colour is multiplied with so that it looks the same under every sky */
} skull_params;

/* What is remembered of each skull and each jet between the title's frames, by time and not by frames: the same picture at 30 and at 240 frames a second. */
#define SK_BALL_LIFE 2.6f  /* as BALL_LIFE in rsx_skull.hlsl */
#define SK_SIZE 1.9f      /* its model is 6 ft from the chin to the tips of its horns; it stands 11 ft high in the title, wider than a car and swells to 1.45 times that before it bursts (BIG in rsx_skull.hlsl) */
typedef struct { uint32_t seed; int used, had; float age, next_drag, lash[3], lash_age, lash_was[3], at[3], v[3], angle, sweep, held[3], hv[3], drag[SK_DRAG][4], since; } skull_past;
typedef struct { uint32_t seed; int used; float age, spin, at[3], way[3], v[3], turn[3]; } jet_past;
static float sk_lim(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float sk_ss(float a, float b, float x) { x = sk_lim((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static float sk_hash(float n) { const double s = sin((double)n * 12.9898 + 4.1414) * 43758.5453; return (float)(s - floor(s)); }
static float sk_num(uint32_t seed) { uint32_t h = seed * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return (float)(h >> 8) / 16777216.f; }
static float sk_flick(float t, float seed)      /* fire: never the same, never dark */
{
    float s = 0, a = .5f, f = 7; for (int i = 0; i < 3; i++) { const float x = t * f + seed * 37 + i * 11.3f, k = floorf(x), u = x - k; s += a * (sk_hash(k) + (sk_hash(k + 1) - sk_hash(k)) * u * u * (3 - 2 * u)); a *= .5f; f *= 2.3f; } return .72f + .64f * s;
}
static void skull_follow(skull_past* m, const rsx_skull* s)      /* once in each of the title's frames */
{
    const float d = s->age - m->age; if (!m->used || m->seed != s->seed || d < 0 || d > .6f) { memset(m, 0, sizeof *m); m->used = 1; m->seed = s->seed; memcpy(m->at, s->at, 12); memcpy(m->lash, s->whip, 12); memcpy(m->lash_was, s->whip, 12); m->age = s->age; for (int i = 0; i < SK_DRAG; i++) m->drag[i][3] = -1; for (int i = 0; i < 3; i++) m->v[i] = s->way[i] * 60; }
    else if (d > 1e-5f) { const float k = 1 - expf(-d / .05f); for (int i = 0; i < 3; i++) { m->v[i] += ((s->at[i] - m->at[i]) / d - m->v[i]) * k; m->at[i] = s->at[i]; } m->age = s->age; }
    { const float a = atan2f(s->whip[1] - s->at[1], s->whip[0] - s->at[0]); float w = 0; if (d > 1e-5f && s->whip_on > 0 && s->held_size <= 0) { w = a - m->angle; w -= 6.2831853f * floorf(w / 6.2831853f + .5f); w /= d; m->sweep += (w - m->sweep) * (1 - expf(-d / .05f)); } else if (d > 1e-5f) m->sweep = 0; m->angle = a; }      /* how the lightning goes round */
    { const float k = d > 1e-5f ? 1 - expf(-d / .07f) : 0; if (s->held_size > 0) { for (int i = 0; i < 3; i++) { if (m->had && d > 1e-5f) m->hv[i] += ((s->held[i] - m->held[i]) / d - m->hv[i]) * k; m->held[i] = s->held[i]; } if (!m->had) m->since = s->age; m->had = 1; } else { m->had = 0; memset(m->hv, 0, 12); } }
    for (int i = 0; i < SK_DRAG; i++) if (m->drag[i][3] >= 0 && d > 0) m->drag[i][3] += d;
    if (s->held_size > 0 && s->boom < 0) {      /* its wheels' way over the ground: the newest place goes with the car, one is left behind every tenth of a second */
        const int low = s->held[2] - s->held_floor < 3.9f; if (low && s->age >= m->next_drag) { memmove(m->drag[1], m->drag[0], sizeof(float) * 4 * (SK_DRAG - 1)); m->next_drag = s->age + .1f; } if (low) { memcpy(m->drag[0], s->held, 8); m->drag[0][2] = s->held_floor; m->drag[0][3] = 0; }
    }
    if (s->age - m->lash_age > .03f || s->age < m->lash_age) { memcpy(m->lash_was, m->lash, 12); memcpy(m->lash, s->whip, 12); m->lash_age = s->age; }
}
/* The title multiplies its picture with an exposure, bends it into a curve and tints it, another way on every map. The colour the skull has to have for the eye is the user's wish, so that nearly all of this is taken back. */
static void skull_disp(float out[4], float expo, const float tint[3])
{
    const float l = .2126f * tint[0] + .7152f * tint[1] + .0722f * tint[2], e = powf(sk_lim(expo, .05f, 50), -.88f); for (int i = 0; i < 3; i++) out[i] = e * (l > .01f && tint[i] > .01f ? sk_lim(powf(tint[i] / l, -.65f), .5f, 2) : 1); out[3] = e;
}
/* what it gathers before it bursts, which is 4.2 s after it has caught somebody, 5.5 s after the shot otherwise; a little of it each time it opens its jaw wide */
static float skull_charge(const rsx_skull* s, const skull_past* m) { return s->boom >= 0 ? 1.f : sk_lim((s->held_size > 0 && m->had ? sk_ss(3.1f, 4.2f, s->age - m->since) : sk_ss(4.5f, 5.5f, s->age)) + .22f * sk_lim((s->jaw - .75f) * 4, 0, 1), 0, 1); }
static float skull_size(const rsx_skull* s, const skull_past* m) { const float g = sk_lim(s->there, 0, 1), k = sk_ss(.7f, 2.2f, s->age) * .33f + skull_charge(s, m) * .12f; return SK_SIZE * (s->boom >= 0 ? 1.45f : g * (2 - g) * (1 + k)); }      /* it is large at once, swells while it hangs far away, and more before it bursts */
static void skull_of(skull_params* p, const rsx_skull* s, const skull_past* m, float clock)
{
    const float n = sk_num(s->seed), size = skull_size(s, m); float f[3] = { s->way[0], s->way[1], 0 }, l = sqrtf(f[0] * f[0] + f[1] * f[1]); if (l < 1e-3f) { f[0] = 0; f[1] = 1; l = 1; } f[0] /= l; f[1] /= l; const float c = cosf(s->turn), q = sinf(s->turn);
    p->eye[3] = clock; memcpy(p->at, s->at, 12); p->at[3] = s->boom >= 0 ? 0 : size; const float y[3] = { f[0] * c - f[1] * q, f[0] * q + f[1] * c, 0 }, v = sqrtf(m->v[0] * m->v[0] + m->v[1] * m->v[1] + m->v[2] * m->v[2]);
    /* it nods into its flight, trembles before it bursts */
    const float charge = skull_charge(s, m), lean = sk_lim(v / 160, 0, 1) * .16f, shake = charge * .035f; float a = -lean * (y[0] * f[0] + y[1] * f[1]) + shake * sinf(clock * 71), b = lean * (y[1] * f[0] - y[0] * f[1]) + shake * sinf(clock * 83 + 1);
    float ay[3] = { y[0], y[1], a }, ax[3] = { y[1], -y[0], b }, d; d = 1 / sqrtf(1 + a * a); for (int i = 0; i < 3; i++) ay[i] *= d; d = ax[0] * ay[0] + ax[1] * ay[1] + ax[2] * ay[2]; for (int i = 0; i < 3; i++) ax[i] -= ay[i] * d; d = 1 / sqrtf(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]); for (int i = 0; i < 3; i++) ax[i] *= d;
    memcpy(p->ax, ax, 12); memcpy(p->ay, ay, 12); p->az[0] = ax[1] * ay[2] - ax[2] * ay[1]; p->az[1] = ax[2] * ay[0] - ax[0] * ay[2]; p->az[2] = ax[0] * ay[1] - ax[1] * ay[0]; p->ax[3] = sk_lim(s->jaw, 0, 1); p->ay[3] = s->age; p->az[3] = s->boom;
    memcpy(p->whip, s->whip, 12); p->whip[3] = s->boom >= 0 ? 0 : sk_lim(s->whip_on, 0, 1); memcpy(p->held, s->held, 12); p->held[3] = s->held_size; p->more[0] = s->pull; p->more[1] = n; p->more[2] = s->floor; p->more[3] = s->held_floor;
    p->hill[0] = s->hill[0]; p->hill[1] = s->hill[1]; p->hill[2] = sk_flick(clock, n) * (1 + .8f * charge); p->hill[3] = charge; for (int i = 0; i < 3; i++) p->speed[i] = m->v[i]; p->speed[3] = s->there; memcpy(p->lash, m->lash_was, 12); p->lash[3] = s->held_size > 0 ? (s->boom < 0 ? .55f + .45f * s->pull : 1 - sk_ss(0, 1.2f, s->boom)) : 0; p->sunc[3] = sk_lim(s->lit, 0, 1);
    p->sweep[0] = m->sweep; p->sweep[1] = p->sweep[2] = p->sweep[3] = 0; memcpy(p->heldv, m->hv, 12); { const float v2 = sqrtf(m->hv[0] * m->hv[0] + m->hv[1] * m->hv[1]), up_ = s->held[2] - s->held_floor; p->heldv[3] = s->held_size > 0 && s->boom < 0 ? sk_ss(6, 25, v2) * (1 - sk_ss(3.4f, 4.4f, up_)) : 0; }
    memcpy(p->drag, m->drag, sizeof p->drag);
}

static void jet_follow(jet_past* m, const rsx_jet* j)
{
    const float d = j->age - m->age; if (!m->used || m->seed != j->seed || d < 0 || d > .6f) { memset(m, 0, sizeof *m); m->used = 1; m->seed = j->seed; memcpy(m->at, j->at, 12); memcpy(m->way, j->way, 12); m->age = j->age; return; }
    if (d <= 1e-5f) return; const float k = 1 - expf(-d / .06f); for (int i = 0; i < 3; i++) { m->v[i] += ((j->at[i] - m->at[i]) / d - m->v[i]) * k; m->turn[i] += ((j->way[i] - m->way[i]) / d - m->turn[i]) * k; m->at[i] = j->at[i]; m->way[i] = j->way[i]; }
    m->spin += d * (6 + 70 * j->heat); if (m->spin > 6283) m->spin -= 6283; m->age = j->age;
}
/* heat 0 .. 0.35: the blades glow, from there on the jet grows out of them */
static void jet_of(skull_params* p, const rsx_jet* j, const jet_past* m, float clock)
{
    const float n = sk_num(j->seed), out = sk_ss(.33f, .85f, j->heat); p->eye[3] = clock; memcpy(p->jet, j->at, 12); p->jet[3] = sk_lim(j->heat, 0, 1); memcpy(p->jway, j->way, 12); p->jway[3] = j->length; p->jmore[0] = j->age; p->jmore[1] = n; p->jmore[2] = m->spin; p->jmore[3] = out * (.90f + .10f * sk_flick(clock * 1.7f, n)); p->hill[2] = sk_flick(clock * 1.5f, n); memcpy(p->speed, m->v, 12);
    for (int i = 0; i < 3; i++) p->jbend[i] = sk_lim(-m->turn[i] / (2 * 420), -.004f, .004f);      /* its gas leaves it with some 420 ft/s */
    p->az[3] = -1; p->more[1] = n; p->more[2] = j->at[2] - 3; p->sunc[3] = 1;
}

/* The skull's file (tools/skull/pack.py): points, corners, its pictures and a block of distances. */
enum { SK_PIECES = 64, SK_PUFFS = 176, SK_RING_POINTS = 576, SK_ARCS = 34, SK_ARC_POINTS = 576, SK_FAN_POINTS = 576, SK_SPARKS = 640 };      /* as in rsx_skull.hlsl: ARCS and four balls of light, SEGS * 6, FANS * 6, SP_BOOM */
typedef struct { uint32_t format /* DXGI */, w, h, d, mips, at, bytes, row /* bytes in a row of blocks of the largest */; } skull_picture;
typedef struct { char magic[8]; uint32_t points, corners, at_points, at_corners; skull_picture pic[4]; uint32_t bytes; } skull_file;      /* COL NRM MAT F */
static int skull_file_good(const void* data, size_t n)
{
    const skull_file* const f = (const skull_file*)data; if (n < sizeof *f || memcmp(f->magic, "CSKULL1", 8) || f->bytes != n || f->points < 3 || f->points > 65535u || f->corners % 3 || f->corners > 600000u || (uint64_t)f->at_points + SK_PIECES * 16ull + f->points * 16ull > n || (uint64_t)f->at_corners + f->corners * 2ull > n) return 0;
    for (int i = 0; i < 4; i++) { const skull_picture* const p = &f->pic[i]; if ((uint64_t)p->at + p->bytes > n || !p->w || !p->h || !p->d || p->w > 8192u || p->h > 8192u || p->d > 256u || !p->mips || p->mips > 14u) return 0; }
    { const uint16_t* const c = (const uint16_t*)((const char*)data + f->at_corners); for (uint32_t i = 0; i < f->corners; i++) if (c[i] >= f->points) return 0; } return 1;
}
#endif
