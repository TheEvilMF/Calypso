// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_five_params.h: the forms of rsx_five.h made ready for the shaders of rsx_five.hlsl, and the order in which they are drawn: which pass, over which part of the picture, how many corners.
 * No card in here: rsx_five_draw.h (the program) and tools/five/bench.cpp (without the title) go through the same list. Everything by time or by place, nothing by frames. */
#ifndef RSX_FIVE_PARAMS_H
#define RSX_FIVE_PARAMS_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "rsx_storm_params.h"      /* the camera and the light, the noise */
#include "rsx_five.h"
#include "rsx_five_mesh.h"       /* Spectre's body as his ghost: g_five_mesh, corner by corner (tools/five/ghost.py, mesh.py) */

enum { FV_GROUND_W = 128, FV_GROUND_H = 2 * RSX_FIVE_RINGS + RSX_FIVE_SWARMS, FV_ROPE = 32 * 4 * 6 * 6, FV_SPIDER = 48 * 6 + 24 * 6 + 8 * 3 * 4 * 6, FV_EGG = 48 * 14 * 6, FV_BOX = 36,
       FV_VX = 40, FV_VY = 96, FV_VZ = 28 /* the ghost's body as fog */, FV_PLATES = 1024, FV_BITS = 260, FV_BIT_CORNERS = 60, FV_LAMPS = 80, FV_RISES = 90 /* what streams up in a column */ };
#define FV_TILE 21.0f        /* feet of road on one picture of its plates (TILE in rsx_five.hlsl) */
#define FV_SPAN 6.0f         /* how far a plate's middle can be written away from a point of it, both ways together (SPAN) */
#define FV_EDGE 1.6f         /* the largest distance to an edge that is written (EDGE) */

typedef struct {             /* the cbuffer S: as storm_params up to dn */
    float eye[4], r0[4], rx[4], ry[4], pic[4], part[4], view[4], vp[16], sun[4], sunc[4], up[4], dn[4];
    float disp[4];           /* what a colour is multiplied with so that it looks the same under every sky; w: the same without colour */
    float n[4], m[4];        /* rings, cuts, strands, ghosts; swarms, lamps, a clock (seconds), - */
} five_view;
typedef struct {             /* the cbuffer A */
    float ring[RSX_FIVE_RINGS][5][4];        /* at, radius | up, width | x, high | rgb, strength | age, seed 0..1, kind, feet a second */
    float cut[RSX_FIVE_CUTS][2][4];          /* n, width, age, kind | seed, length, feet a second it is made with, - */
    float path[RSX_FIVE_CUTS][24][4];        /* w: how far behind the newest point, along the path */
    float strand[RSX_FIVE_STRANDS][4][4];    /* a, sag | b, thick | tight, torn, age, kind | seed, length, where it tears 0..1, glow in hundredths and behind the point whip */
    float ghost[RSX_FIVE_GHOSTS][6][4];      /* at, there | x, torn | y, age | z, inside | speed, seed | - */
    float swarm[RSX_FIVE_SWARMS][4][4];      /* at, state | egg, age | seed 0..1 and before the point 64 x its size, how many spiders, its first in spider[], glow | where it bursts at the end, how long ago; below 0: it sits on a car, his middle and how far the glow round him reaches */
    float spider[RSX_FIVE_SWARMS * RSX_FIVE_SPIDERS][3][4];      /* where (before it is set down on what the scene shows there), size | the way up there, its number 0..1 | the way it looks, how far its legs have gone + 512 x how its mark glows, 0..15 */
    float lamp[FV_LAMPS][2][4];              /* where, how far it reaches | its light, how large it is */
    float column[RSX_FIVE_COLUMNS][3][4];    /* at, radius | rgb, strength | age, seed, kind, high */
    float coat[RSX_FIVE_COATS][5][4];        /* at, much | x, age | y, seed | z, kind | half, glow */
} five_all;

/* the passes; how each is laid on what is there: FK_ */
enum { FD_GROUND, FD_LIGHT, FD_FLOOR, FD_HEAVE, FD_BIT, FD_EMPTY, FD_DUST, FD_SOFT, FD_OVER, FD_SPARK, FD_COVER, FD_COVER_HEAVE, FD_CUT, FD_FROST, FD_SEAT, FD_SHADE, FD_GHOST_Z, FD_GHOST, FD_FOG, FD_ROPE, FD_COVER_ROPE, FD_SPIDER, FD_EGG, FD_COVER_GHOST, FD_COVER_SPIDER, FD_COAT, FD_COLUMN, FD_RISE, FD_MARK, FD_PSOS };
enum { FK_PLAIN, FK_LAY, FK_BOX, FK_BODY, FK_ROPE, FK_DEEP, FK_THIN, FK_NEW, FK_SMALL, FK_SOFT, FK_OVER, FK_ADD, FK_COVER };      /* BOX: a LAY inside a box one can stand in; ROPE: a body with soft edges; DEEP: into the ghosts' own depth, THIN: what is foremost there, over the scene */
typedef struct { const char *vs, *ps; int kind; } five_way;
static const five_way g_five_way[FD_PSOS] = { { "vs", "ps_ground", FK_PLAIN }, { "vs", "ps_light", FK_LAY }, { "vs", "ps_floor", FK_LAY }, { "vs", "ps_heave", FK_OVER }, { "vs_bit", "ps_bit", FK_BODY }, { "vs", "ps_empty", FK_NEW }, { "vs", "ps_dust", FK_SMALL },
    { "vs", "ps_soft", FK_SOFT }, { "vs", "ps_over", FK_OVER }, { "vs_spark", "ps_spark", FK_ADD }, { "vs", "ps_cover", FK_COVER }, { "vs", "ps_cover_heave", FK_COVER }, { "vs_cut", "ps_cut", FK_BOX }, { "vs_cut", "ps_frost", FK_BOX }, { "vs", "ps_seat", FK_PLAIN }, { "vs_shade", "ps_shade", FK_BOX },
    { "vs_ghost", "ps_ghost_z", FK_DEEP }, { "vs_ghost", "ps_ghost", FK_THIN }, { "vs", "ps_fog", FK_SMALL }, { "vs_rope", "ps_rope", FK_ROPE }, { "vs_rope", "ps_cover_rope", FK_COVER }, { "vs_spider", "ps_spider", FK_BODY }, { "vs_egg", "ps_egg", FK_BODY }, { "vs_ghost", "ps_cover_ghost", FK_COVER }, { "vs_spider", "ps_cover_spider", FK_COVER },
    { "vs_coat", "ps_coat", FK_BOX }, { "vs", "ps_column", FK_SMALL }, { "vs_rise", "ps_spark", FK_ADD }, { "vs_mark", "ps_mark", FK_ADD } };
static const char* const g_five_entry[] = { "vs", "vs_bit", "vs_spark", "vs_cut", "vs_shade", "vs_ghost", "vs_rope", "vs_spider", "vs_egg", "ps_ground", "ps_light", "ps_floor", "ps_heave", "ps_bit", "ps_empty", "ps_dust", "ps_soft", "ps_over", "ps_spark", "ps_cover", "ps_cover_heave", "ps_cut", "ps_frost", "ps_seat", "ps_shade", "ps_ghost_z", "ps_ghost", "ps_fog", "ps_rope", "ps_cover_rope",
    "ps_spider", "ps_egg", "ps_cover_ghost", "ps_cover_spider", "vs_coat", "vs_rise", "vs_mark", "ps_coat", "ps_column", "ps_mark" };
enum { FV_ENTRIES = sizeof g_five_entry / sizeof *g_five_entry };

/* Where a pass goes to, in this order. FS_GROUND: the picture of the ground's height under the rings and of the seats of the spiders. FS_LAY: the scene. Behind it the scene is copied (keep), and FS_HEAVE reads the copy. FS_BODY: the scene and the title's depth.
 * FS_DEEP: the ghosts' own depth, FS_THIN: the scene, tested against that. FS_SMALL: the small picture, which is smoothed and laid over the scene behind it. FS_ADD: the scene. FS_COVER: the upscaler's. */
enum { FS_GROUND, FS_LAY, FS_HEAVE, FS_BODY, FS_DEEP, FS_THIN, FS_SMALL, FS_ADD, FS_COVER, FS_STAGES };
enum { FV_STEPS = 384, FV_LAST = 32 };      /* LAST: who + 32 is not the brood's egg but its burst at the end (its mark: the egg's) */
typedef struct { int stage, pso, who; uint32_t corners, times; float rect[4]; int view; } five_step;      /* rect: pixels of the scene; view 1: the camera's own picture (bodies), 0: one triangle over all of it */
typedef struct { five_step s[FV_STEPS]; int n; float keep[4], small_[4], grain; } five_plan;

static float fv_in(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static float fv_ss(float a, float b, float x) { x = fv_in((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static float fv_dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void fv_unit(float* v) { const float l = sqrtf(fv_dot(v, v)); if (l > 1e-6f) for (int i = 0; i < 3; i++) v[i] /= l; else { v[0] = v[1] = 0; v[2] = 1; } }
static void fv_cross(const float* a, const float* b, float* o) { const float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0]; o[0] = x; o[1] = y; o[2] = z; }
static float fv_num(uint32_t seed) { uint32_t h = seed * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return (float)(h >> 8) / 16777216.f; }
static void fv_disp(float out[4], float expo, const float tint[3]) { const float l = .2126f * tint[0] + .7152f * tint[1] + .0722f * tint[2], e = powf(fv_in(expo, .05f, 50), -.88f); for (int i = 0; i < 3; i++) out[i] = e * (l > .01f && tint[i] > .01f ? fv_in(powf(tint[i] / l, -.65f), .5f, 2) : 1); out[3] = e; }

/* The road's plates: a pattern of cells that goes on without a seam. rg: from a point to its plate's middle, b: how far the nearest edge is, a: a number of the plate's own. The same on every PC; about a tenth of a second. */
static int five_plates(uint8_t* rgba, int n)
{
    enum { C = 10 }; const float cell = FV_TILE / C; float s[C * C][2]; float* w = (float*)malloc(sizeof(float) * 2u * (size_t)n * (size_t)n); if (!w) return 0;
    for (int i = 0; i < C * C; i++) { s[i][0] = ((float)(i % C) + .08f + .84f * sn_h((uint32_t)i, 3u, 7u, 5u)) * cell; s[i][1] = ((float)(i / C) + .08f + .84f * sn_h((uint32_t)i, 4u, 9u, 6u)) * cell; }
    for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) {
        const float u = ((float)x + .5f) / (float)n, v = ((float)y + .5f) / (float)n; float q[2] = { u * FV_TILE, v * FV_TILE };      /* broken edges are not straight */
        q[0] += .26f * sn_perlin(u * 14, v * 14, .37f, 14, 31u) + .11f * sn_perlin(u * 40, v * 40, .61f, 40, 32u) + .05f * sn_perlin(u * 90, v * 90, .2f, 90, 35u); q[1] += .26f * sn_perlin(u * 14, v * 14, .71f, 14, 33u) + .11f * sn_perlin(u * 40, v * 40, .13f, 40, 34u) + .05f * sn_perlin(u * 90, v * 90, .8f, 90, 36u);
        const int X = (int)floorf(q[0] / cell), Y = (int)floorf(q[1] / cell); float best = 1e9f, m[2] = { 0, 0 }, near_[25][2]; int id = 0, k = 0;
        for (int b = -2; b <= 2; b++) for (int a = -2; a <= 2; a++, k++) { const int i = ((X + a) % C + C) % C + ((Y + b) % C + C) % C * C; near_[k][0] = s[i][0] + floorf((float)(X + a) / C) * FV_TILE; near_[k][1] = s[i][1] + floorf((float)(Y + b) / C) * FV_TILE; const float dx = near_[k][0] - q[0], dy = near_[k][1] - q[1], d = dx * dx + dy * dy; if (d < best) { best = d; m[0] = near_[k][0]; m[1] = near_[k][1]; id = i; } }
        float e = FV_EDGE; for (k = 0; k < 25; k++) { const float dx = near_[k][0] - m[0], dy = near_[k][1] - m[1], l = sqrtf(dx * dx + dy * dy); if (l < 1e-3f) continue; const float g = ((m[0] + near_[k][0]) * .5f - q[0]) * dx / l + ((m[1] + near_[k][1]) * .5f - q[1]) * dy / l; if (g < e) e = g; }
        uint8_t* const o = rgba + ((size_t)y * (size_t)n + (size_t)x) * 4u; const float O[2] = { m[0] - u * FV_TILE, m[1] - v * FV_TILE }; for (int c = 0; c < 2; c++) o[c] = (uint8_t)(fv_in(O[c] / FV_SPAN + .5f, 0, 1) * 255.f + .5f); o[2] = (uint8_t)(fv_in(e / FV_EDGE, 0, 1) * 255.f + .5f); o[3] = (uint8_t)(sn_h((uint32_t)id, 11u, 5u, 9u) * 255.f);
    }
    free(w); return 1;
}

/* The part of the view that a box covers, joined to o: its middle m, its axes, from lo to hi along them; reaches behind the camera: all of the view. (As hell_box of rsx_riders.h.) */
static int five_box(const five_view* p, const float m[3], const float ax[3], const float ay[3], const float az[3], const float lo_[3], const float hi_[3], float o[4])
{
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }, r[4]; int behind = 0;
    for (int i = 0; i < 8; i++) {
        const float a = i & 1 ? hi_[0] : lo_[0], b = i & 2 ? hi_[1] : lo_[1], d = i & 4 ? hi_[2] : lo_[2]; float v[3], c[4]; for (int k = 0; k < 3; k++) v[k] = m[k] + ax[k] * a + ay[k] * b + az[k] * d; for (int k = 0; k < 4; k++) c[k] = v[0] * p->vp[k] + v[1] * p->vp[4 + k] + v[2] * p->vp[8 + k] + p->vp[12 + k];
        if (c[3] < 1.0f) { behind++; continue; } const float s[2] = { p->view[0] + (c[0] / c[3] * .5f + .5f) * (p->view[2] - p->view[0]), p->view[1] + (.5f - c[1] / c[3] * .5f) * (p->view[3] - p->view[1]) }; for (int k = 0; k < 2; k++) { if (s[k] < lo[k]) lo[k] = s[k]; if (s[k] > hi[k]) hi[k] = s[k]; }
    }
    if (behind == 8) return 0; if (behind) memcpy(r, p->view, 16); else { for (int k = 0; k < 2; k++) { r[k] = lo[k] - 4 > p->view[k] ? floorf(lo[k] - 4) : p->view[k]; r[2 + k] = hi[k] + 4 < p->view[2 + k] ? ceilf(hi[k] + 4) : p->view[2 + k]; } if (r[2] <= r[0] || r[3] <= r[1]) return 0; }
    if (o[2] <= o[0]) memcpy(o, r, 16); else for (int k = 0; k < 2; k++) { if (r[k] < o[k]) o[k] = r[k]; if (r[2 + k] > o[2 + k]) o[2 + k] = r[2 + k]; } return 1;
}
static void five_join(float o[4], const float r[4]) { if (r[2] <= r[0]) return; if (o[2] <= o[0]) memcpy(o, r, 16); else for (int k = 0; k < 2; k++) { if (r[k] < o[k]) o[k] = r[k]; if (r[2 + k] > o[2 + k]) o[2 + k] = r[2 + k]; } }
static void five_add(five_plan* P, int stage, int pso, int who, uint32_t corners, uint32_t times, const float r[4], int view) { if (P->n >= FV_STEPS || r[2] <= r[0] || r[3] <= r[1]) return; five_step* const s = &P->s[P->n++]; s->stage = stage; s->pso = pso; s->who = who; s->corners = corners; s->times = times; memcpy(s->rect, r, 16); s->view = view; }
static void five_lamp(five_all* A, five_view* V, const float at[3], float reach, const float rgb[3], float k, float size) { const int i = (int)V->m[1]; if (i >= FV_LAMPS || k <= 0) return; V->m[1] += 1; memcpy(A->lamp[i][0], at, 12); A->lamp[i][0][3] = reach; for (int c = 0; c < 3; c++) A->lamp[i][1][c] = rgb[c] * k; A->lamp[i][1][3] = size; }

/* ---- the rings ---- */
enum { FR_BEAT, FR_FIRE, FR_FROST, FR_DYED, FR_CRACKS, FR_AIM };      /* rsx_ring.kind; the shader knows a dyed fire as 1.25: a fire, but in its own colour */
enum { FC_LIGHT, FC_STEAM, FC_FIRE, FC_DYED };     /* rsx_column.kind */
static float five_ring_high(const rsx_ring* r) { return r->high > .05f ? fv_in(r->high, 0, 12) : r->kind == FR_FIRE || r->kind == FR_DYED ? 5.f : .8f; }
static void five_ring(five_plan* P, five_all* A, five_view* V, const rsx_ring* r)
{
    const int i = (int)V->n[0]; float (*const o)[4] = A->ring[i]; if (r->strength <= .002f || r->radius <= 0) return; V->n[0] += 1; float up[3], x[3], y[3]; memcpy(up, r->up, 12); fv_unit(up); const float s = fv_num(r->seed), a = s * 6.2831853f, h[3] = { cosf(a), sinf(a), 0 }, d = fv_dot(h, up); for (int k = 0; k < 3; k++) x[k] = h[k] - up[k] * d; fv_unit(x); fv_cross(up, x, y);
    const int aim = r->kind == FR_AIM; const float high = aim ? fv_in(r->high, 0, 1) : five_ring_high(r), wide = r->kind == FR_CRACKS ? r->width : fv_in(r->width > .2f ? r->width : 7, 2, 40), R = r->radius; memcpy(o[0], r->at, 12); o[0][3] = R; memcpy(o[1], up, 12); o[1][3] = wide; memcpy(o[2], x, 12); o[2][3] = high; for (int k = 0; k < 3; k++) o[3][k] = r->rgb[k] * (r->width < 2 ? 3.f : 1.f); o[3][3] = fv_in(r->strength, 0, 1.5f); o[4][0] = r->age; o[4][1] = s; o[4][2] = r->kind == FR_DYED ? 1.25f : (float)r->kind; o[4][3] = fv_in(R / (r->age > .02f ? r->age : .02f), 15, 260);
    /* what of the view it can touch: the road that heaves and the air over it, its light, its dust */
    const float sink = aim ? 3 + .16f * R : 1.5f + .06f * R; float heave[4] = {0}, light[4] = {0}, dust[4] = {0}, all[4] = {0}; const float g[4] = { 0, (float)i, FV_GROUND_W, (float)i + 1 }, c[4] = { 0, (float)(RSX_FIVE_RINGS + i), FV_GROUND_W, (float)(RSX_FIVE_RINGS + i + 1) }; const float out_ = aim ? R + 7 : r->kind == FR_CRACKS ? (R < wide ? R : wide) : R + wide * .6f;
    { const float lo[3] = { -out_, -out_, -sink }, hi[3] = { out_, out_, sink + high * 2 + (r->kind == FR_BEAT ? 5.f : 1.f) }; five_box(V, o[0], x, y, up, lo, hi, heave); } { const float e = R + 22, lo[3] = { -e, -e, -sink - 6 }, hi[3] = { e, e, sink + 24 }; five_box(V, o[0], x, y, up, lo, hi, light); } { const float e = out_ + 4, lo[3] = { -e, -e, -sink }, hi[3] = { e, e, sink + 4 + high * 5 }; five_box(V, o[0], x, y, up, lo, hi, dust); }
    five_join(all, V->view); five_add(P, FS_GROUND, FD_GROUND, i, 3, 1, g, 0); if (!aim) five_add(P, FS_GROUND, FD_GROUND, i, 3, 1, c, 0);
    const int thin = r->width < 2;      /* only a line of light on the road (where Dark Tooth will come down): nothing is thrown up */
    if (r->kind == FR_BEAT) { five_join(P->keep, heave); five_add(P, FS_HEAVE, FD_HEAVE, i, 3, 1, heave, 0); if (!thin) five_add(P, FS_BODY, FD_BIT, i, FV_BIT_CORNERS, FV_BITS, all, 1); five_add(P, FS_COVER, FD_COVER_HEAVE, i, 3, 1, heave, 0); }
    else if (r->kind != FR_DYED || (r->at[0] - V->eye[0]) * (r->at[0] - V->eye[0]) + (r->at[1] - V->eye[1]) * (r->at[1] - V->eye[1]) + (r->at[2] - V->eye[2]) * (r->at[2] - V->eye[2]) > 36 * 36.f) five_add(P, FS_LAY, FD_FLOOR, i, 3, 1, heave, 0);      /* five of the pink ones burst round one car: their burnt floor (a whole picture each) only from afar, it fades in the shader before that */
    if (r->kind == FR_CRACKS || aim) return;      /* they lie in the road: no dust, no sparks, no light */
    five_add(P, FS_SMALL, FD_DUST, i, 3, 1, dust, 0); if (!thin) five_add(P, FS_ADD, FD_SPARK, i, 6, 160, all, 1); five_join(P->small_, dust); (void)light;
}

/* ---- cuts ---- */
static void five_cut(five_plan* P, five_all* A, five_view* V, const rsx_cut* c)
{
    const int i = (int)V->n[1]; const int n = c->n > 24 ? 24 : c->n; if (n < 2 || c->width <= 0) return; V->n[1] += 1; float l = 0, r[4] = {0}; static const float X[3] = { 1, 0, 0 }, Y[3] = { 0, 1, 0 }, Z[3] = { 0, 0, 1 }; const float e = c->width * .5f + 2.6f, lo[3] = { -e, -e, -2.5f }, hi[3] = { e, e, 2.5f };
    for (int k = 0; k < n; k++) { if (k) { float d[3]; for (int j = 0; j < 3; j++) d[j] = c->path[k][j] - c->path[k - 1][j]; l += sqrtf(fv_dot(d, d)); } memcpy(A->path[i][k], c->path[k], 12); A->path[i][k][3] = l; five_box(V, c->path[k], X, Y, Z, lo, hi, r); }
    A->cut[i][0][0] = (float)n; A->cut[i][0][1] = c->width; A->cut[i][0][2] = c->age; A->cut[i][0][3] = (float)c->kind; A->cut[i][1][0] = fv_num(c->seed); A->cut[i][1][1] = l; A->cut[i][1][2] = 90; five_add(P, FS_LAY, c->kind ? FD_FROST : FD_CUT, i, FV_BOX, (uint32_t)(n - 1), r, 1);
    if (!c->kind) { static const float hot[3] = { 3.4f, 1.15f, .22f }; float at[3]; memcpy(at, c->path[0], 12); at[2] += .5f; five_lamp(A, V, at, 13, hot, expf(-2.2f * c->age) * fv_in(c->width * 2, .4f, 1.3f), 1.6f); }
}
/* ---- strands ---- */
static void five_strand(five_all* A, five_view* V, const rsx_strand* s, float r[4])
{
    const int i = (int)V->n[2]; float d[3], m[3]; for (int k = 0; k < 3; k++) { d[k] = s->b[k] - s->a[k]; m[k] = (s->a[k] + s->b[k]) * .5f; } const float l = sqrtf(fv_dot(d, d)); if (l < .02f || s->thick <= .001f || s->torn >= 1) return;
    static const float X[3] = { 1, 0, 0 }, Y[3] = { 0, 1, 0 }, Z[3] = { 0, 0, 1 }; const float g = fabsf(s->sag) + s->thick * 2 + .9f + l * (.15f + .25f * s->whip) * s->torn + l * .012f, hi[3] = { fabsf(d[0]) * .5f + g, fabsf(d[1]) * .5f + g, fabsf(d[2]) * .5f + g }, lo[3] = { -hi[0], -hi[1], -hi[2] }; if (!five_box(V, m, X, Y, Z, lo, hi, r)) return;
    V->n[2] += 1; float (*const o)[4] = A->strand[i]; memcpy(o[0], s->a, 12); o[0][3] = s->sag; memcpy(o[1], s->b, 12); o[1][3] = s->thick; o[2][0] = fv_in(s->tight, 0, 1); o[2][1] = fv_in(s->torn, 0, 1); o[2][2] = s->age; o[2][3] = (float)s->kind; o[3][0] = fv_num(s->seed); o[3][1] = l; o[3][2] = .32f + .36f * fv_num(s->seed * 7u + 3u); o[3][3] = floorf(fv_in(s->glow, 0, 2) * 100 + .5f) + .99f * fv_in(s->whip, 0, 1);
}
/* ---- ghosts ---- */
static const float k_five_ghost_lo[3] = { -5.4f, -30.f, -3.9f }, k_five_ghost_hi[3] = { 5.4f, 26.f, 4.2f };      /* his fog and the light of his lamps, in his own feet */
static void five_ghost(five_plan* P, five_all* A, five_view* V, const rsx_ghost* g)
{
    const int i = (int)V->n[3]; if (g->there <= .004f) return; V->n[3] += 1; float (*const o)[4] = A->ghost[i]; float x[3], y[3], z[3]; memcpy(x, g->x, 12); memcpy(y, g->y, 12); memcpy(z, g->z, 12); fv_unit(x); fv_unit(y); fv_unit(z); memcpy(o[0], g->at, 12); o[0][3] = fv_in(g->there, 0, 1); memcpy(o[1], x, 12); o[1][3] = fv_in(g->torn, 0, 1); memcpy(o[2], y, 12); o[2][3] = g->age; memcpy(o[3], z, 12); o[3][3] = (float)(g->inside != 0); o[4][0] = fv_num(g->seed);
    const float in = g->torn * 5, lo[3] = { -4.6f - in, -9.8f - in * 1.5f, -4 - in * .5f }, hi[3] = { 4.6f + in, 9.4f + in, 2 + in }; float r[4] = {0}, fog[4] = {0}, all[4] = {0}; five_box(V, o[0], x, y, z, lo, hi, r); five_box(V, o[0], x, y, z, k_five_ghost_lo, k_five_ghost_hi, fog); five_join(all, V->view);
    five_add(P, FS_DEEP, FD_GHOST_Z, i, FV_GHOST, 1, r, 1); five_add(P, FS_THIN, FD_GHOST, i, FV_GHOST, 1, r, 1); five_add(P, FS_SMALL, FD_FOG, i, 3, 1, fog, 0); five_join(P->small_, fog); five_add(P, FS_COVER, FD_COVER_GHOST, i, FV_GHOST, 1, r, 1);
    static const float ice[3] = { .62f, 1.0f, 1.55f }; const float k = g->there * (1 - .5f * g->torn); float p[3]; for (int j = 0; j < 3; j++) p[j] = g->at[j] - z[j] * .6f; five_lamp(A, V, p, 19, ice, .62f * k, 4); for (int j = 0; j < 3; j++) p[j] = g->at[j] + y[j] * 14 - z[j] * .5f; five_lamp(A, V, p, 17, ice, 1.05f * k, 4.5f);      /* what glows of him, and the pool of his lamps before him */
}
/* ---- a brood ---- Every spider's place follows from what the hooks say and the clock alone: nothing is remembered. */
static void fv_mix(const float* a, const float* b, float t, float* o) { for (int i = 0; i < 3; i++) o[i] = a[i] + (b[i] - a[i]) * t; }
static void five_swarm(five_plan* P, five_all* A, five_view* V, const rsx_swarm* w, float clock)
{
    static const float X[3] = { 1, 0, 0 }, Y[3] = { 0, 1, 0 }, Z[3] = { 0, 0, 1 };
    const int i = (int)V->m[0]; V->m[0] += 1; float (*const o)[4] = A->swarm[i]; const int first = (int)V->m[3]; const float seed = fv_num(w->seed); const int flat = fv_dot(w->egg, w->egg) < 1; const float* const egg = flat ? w->at : w->egg; memcpy(o[0], w->at, 12); o[0][3] = (float)w->state; memcpy(o[1], egg, 12); o[1][3] = w->age; const float big = w->big > .05f ? fv_in(w->big, .2f, 4) : 1, glow = fv_in(w->glow, 0, 1); o[2][0] = seed * .999f + floorf(big * 64); o[2][2] = (float)first; o[2][3] = glow; static const float red[3] = { 2.2f, .10f, .05f }; float all[4] = {0}; five_join(all, V->view);
    if (w->burst > 0 && w->burst < 1.25f) { const float e = 7 + 20 * w->burst, lo[3] = { -e, -e, -e }, hi[3] = { e, e, e }; const float* const c = w->half[0] > .05f ? w->car : w->at; float g[4] = {0}; memcpy(o[3], c, 12); o[3][3] = w->burst; five_box(V, c, X, Y, Z, lo, hi, g); five_add(P, FS_BODY, FD_EGG, i + FV_LAST, FV_EGG, 1, g, 1); five_add(P, FS_ADD, FD_MARK, i + FV_LAST, 6, 1, all, 1); float at[3]; memcpy(at, c, 12); at[2] += w->half[2] + 2; five_lamp(A, V, at, 38, red, 3.2f * expf(-5 * w->burst), 6); }
    float r[4] = {0};
    if (w->state <= 0 || w->age < 1.2f) { const float e = (w->state <= 0 ? 4.f : 4 + 14 * w->age) * (big > 1 ? big : 1), lo[3] = { -e, -e, -e }, hi[3] = { e, e, e }; float g[4] = {0}; five_box(V, w->state <= 0 ? w->at : egg, X, Y, Z, lo, hi, g); if (w->state <= 0) memcpy(o[1], w->at, 12); five_add(P, FS_BODY, FD_EGG, i, FV_EGG, 1, g, 1); if (w->state <= 0) { five_add(P, FS_LAY, FD_SHADE, i, FV_BOX, 1, g, 1); five_add(P, FS_ADD, FD_MARK, i + FV_LAST, 6, 1, all, 1); five_lamp(A, V, w->at, 13 * big, red, .45f + .25f * sinf(clock * 7) + 1.4f * glow, 2.2f); } }
    if (w->state <= 0) return;
    const int on_him = w->half[0] > .05f; float way[3] = { w->at[0] - egg[0], w->at[1] - egg[1], 0 }, up[3]; if (on_him) for (int k = 0; k < 2; k++) way[k] = w->car[k] - w->at[k]; if (fv_dot(way, way) < .04f) { way[0] = cosf(seed * 6.28f); way[1] = sinf(seed * 6.28f); } fv_unit(way); const float right[3] = { way[1], -way[0], 0 }; fv_cross(w->x, w->y, up);
    const float spread = 1.2f + 5.8f * (1 - expf(-2.6f * (w->state == 1 ? w->age : 3))); int n = 0;
    for (int k = 0; k < RSX_FIVE_SPIDERS && first + n < RSX_FIVE_SWARMS * RSX_FIVE_SPIDERS; k++) {
        const uint32_t s = w->seed * 131u + (uint32_t)k; const float h0 = fv_num(s), h1 = fv_num(s + 7001u), h2 = fv_num(s + 9001u), h3 = fv_num(s + 11003u), rank = ((float)((k * 7 + 3) % RSX_FIVE_SPIDERS) + .5f) / RSX_FIVE_SPIDERS, dies = ((float)((k * 11 + 5) % RSX_FIVE_SPIDERS) + .5f) / RSX_FIVE_SPIDERS;
        const float alive = fv_in((w->left * 1.06f - dies) * RSX_FIVE_SPIDERS * .7f + .2f, 0, 1); if (alive <= 0) continue; const float t = on_him ? fv_in((w->climbed * 1.34f - rank) / .34f, 0, 1) : 0; const float size = (.74f + .5f * h2) * big * fv_ss(0, .3f, alive) * (1 + .8f * (1 - alive)), hot = fv_in(.30f + .22f * sinf(clock * (3.1f + 2 * h1) + h0 * 20) + .5f * glow + (1 - alive), 0, 1);      /* the last thing one does: it swells and glows */
        /* on the road: a loose heap that rolls on, each with a way of its own in it */
        const float a = h0 * 6.2831853f, d = spread * (.18f + .82f * sqrtf(h1)), ax = cosf(a) * d * .8f + .7f * sinf(clock * (1.1f + h2) + h3 * 6.3f), ay = sinf(a) * d * 1.25f + .9f * sinf(clock * (.8f + h3) + h1 * 6.3f); float p[3], u[3] = { 0, 0, 1 }, f[3]; for (int j = 0; j < 3; j++) p[j] = w->at[j] + right[j] * ax + way[j] * ay; const float turn = .5f * sinf(clock * (1.7f + h1) + h0 * 9); for (int j = 0; j < 3; j++) f[j] = way[j] * cosf(turn) + right[j] * sinf(turn);
        float run = clock * (19 + 6 * h2) + h0 * 6.3f, reach = 2.5f;
        if (t > 0) {      /* up a wheel or a door, then to a seat of its own on roof, hood, side or tail; there it goes a step, stops, gnaws */
            const float side = k & 1 ? 1.f : -1.f, pace = .5f * clock * (.35f + .3f * h3) + h2 * 9, crawl = pace - .16f * sinf(6.2831853f * pace) * .9f, u1 = .78f * sinf(crawl * 1.3f + h0 * 6.3f), v1 = .86f * sinf(crawl * .9f + h1 * 6.3f), u2 = .78f * sinf(crawl * 1.3f + .08f + h0 * 6.3f), v2 = .86f * sinf(crawl * .9f + .055f + h1 * 6.3f); const int where = h3 < .62f ? 0 : h3 < .88f ? 1 : 2; float q[3], q1[3], foot[3], nrm[3], g[3];
            for (int j = 0; j < 3; j++) {
                if (where == 0) { q[j] = w->car[j] + w->x[j] * w->half[0] * u1 * .8f + w->y[j] * w->half[1] * v1 + up[j] * w->half[2] * 1.15f; q1[j] = w->car[j] + w->x[j] * w->half[0] * u2 * .8f + w->y[j] * w->half[1] * v2 + up[j] * w->half[2] * 1.15f; nrm[j] = up[j]; }
                else if (where == 1) { q[j] = w->car[j] + w->x[j] * side * (w->half[0] + .5f) + w->y[j] * w->half[1] * v1 * .9f + up[j] * w->half[2] * (.05f + .4f * u1); q1[j] = w->car[j] + w->x[j] * side * (w->half[0] + .5f) + w->y[j] * w->half[1] * v2 * .9f + up[j] * w->half[2] * (.05f + .4f * u2); nrm[j] = w->x[j] * side; }
                else { const float e = h1 < .5f ? 1.f : -1.f; q[j] = w->car[j] + w->y[j] * e * (w->half[1] + .5f) + w->x[j] * w->half[0] * u1 + up[j] * w->half[2] * (.1f + .4f * v1); q1[j] = w->car[j] + w->y[j] * e * (w->half[1] + .5f) + w->x[j] * w->half[0] * u2 + up[j] * w->half[2] * (.1f + .4f * v2); nrm[j] = w->y[j] * e; }
                foot[j] = w->car[j] + w->x[j] * side * (w->half[0] + .4f) + w->y[j] * w->half[1] * v1 * .8f - up[j] * w->half[2] * .8f; g[j] = q1[j] - q[j];
            }
            if (t < .5f) { fv_mix(p, foot, t * 2, p); float s2[3]; for (int j = 0; j < 3; j++) s2[j] = w->x[j] * side; const float b = fv_ss(.7f, 1, t * 2); fv_mix(u, s2, b, u); fv_mix(f, up, b, f); reach = 2.5f + .5f * w->half[0] * b; }
            else { const float b = t * 2 - 1; float s2[3]; for (int j = 0; j < 3; j++) s2[j] = w->x[j] * side; fv_mix(foot, q, b, p); if (where == 0) for (int j = 0; j < 3; j++) p[j] += w->x[j] * side * w->half[0] * .5f * sinf(3.14159f * b); fv_mix(s2, nrm, fv_ss(.3f, 1, b), u); fv_unit(g); fv_mix(up, g, fv_ss(.4f, 1, b), f); run = b < 1 ? run : crawl * 23 + h0 * 6.3f; reach = where == 0 ? 1.7f * w->half[2] : .6f * w->half[where == 1 ? 0 : 1] + .8f; }
        }
        fv_unit(u); float (*const q)[4] = A->spider[first + n]; memcpy(q[0], p, 12); q[0][3] = size; memcpy(q[1], u, 12); q[1][3] = h0 * .999f + floorf(reach * 8); fv_unit(f); memcpy(q[2], f, 12); q[2][3] = fmodf(run, 6.2831853f * 64) + 512 * floorf(hot * 15 + .5f); if (q[2][3] < 0) q[2][3] += 6.2831853f * 64; n++;
        { const float e = 4.6f * (big > 1 ? big : 1), lo[3] = { -e, -e, -e }, hi[3] = { e, e, e }; five_box(V, p, X, Y, Z, lo, hi, r); }
    }
    V->m[3] += (float)n; o[2][1] = (float)n; if (!n || r[2] <= r[0]) return; const float seats[4] = { 0, (float)(2 * RSX_FIVE_RINGS + i), (float)n, (float)(2 * RSX_FIVE_RINGS + i + 1) };
    five_add(P, FS_GROUND, FD_SEAT, i, 3, 1, seats, 0); five_add(P, FS_LAY, FD_SHADE, i, FV_BOX, (uint32_t)n, r, 1); five_add(P, FS_BODY, FD_SPIDER, i, FV_SPIDER, (uint32_t)n, r, 1); five_add(P, FS_ADD, FD_MARK, i, 6, (uint32_t)n, all, 1); five_add(P, FS_COVER, FD_COVER_SPIDER, i, FV_SPIDER, (uint32_t)n, r, 1);
    if (on_him) { float at[3]; for (int k = 0; k < 3; k++) at[k] = w->car[k] + up[k] * (w->half[2] + 2.2f); five_lamp(A, V, at, 16, red, w->climbed * (float)n / RSX_FIVE_SPIDERS * (.42f + .16f * sinf(clock * 5)) + 1.3f * glow, 3.5f);      /* he glows red under them, and stands before a red glow */
        if (!(w->burst > 0) && glow > .01f) { memcpy(o[3], w->car, 12); o[3][3] = -(6 + .75f * fmaxf(w->half[0], w->half[1])); five_add(P, FS_ADD, FD_MARK, i + FV_LAST, 6, 1, all, 1); } }
}
/* ---- a column over the arena ---- */
static void five_column(five_plan* P, five_all* A, five_view* V, const rsx_column* c, int i)
{
    if (c->strength <= .003f || c->radius <= .05f || c->high <= .5f) return; float (*const o)[4] = A->column[i]; static const float X[3] = { 1, 0, 0 }, Y[3] = { 0, 1, 0 }, Z[3] = { 0, 0, 1 }; const float R = fv_in(c->radius, .3f, 20), H = fv_in(c->high, 1, 200), k = fv_in(c->strength, 0, 1.5f); memcpy(o[0], c->at, 12); o[0][3] = R; memcpy(o[1], c->rgb, 12); o[1][3] = k; o[2][0] = c->age; o[2][1] = fv_num(c->seed); o[2][2] = (float)c->kind; o[2][3] = H;
    const float e = R * (c->kind ? 2.6f : 2.2f), lo[3] = { -e, -e, -1.5f }, hi[3] = { e, e, H * 1.05f }; float r[4] = {0}, all[4] = {0}; if (!five_box(V, c->at, X, Y, Z, lo, hi, r)) return; five_join(all, V->view); five_add(P, FS_SMALL, FD_COLUMN, i, 3, 1, r, 0); five_join(P->small_, r);
    if (c->kind != FC_STEAM) { five_add(P, FS_ADD, FD_RISE, i, 6, FV_RISES, all, 1); float at[3]; memcpy(at, c->at, 12); at[2] += 4; five_lamp(A, V, at, 46, c->rgb, .85f * k, 9); }
}
/* ---- what lies on a car's skin ---- */
static void five_coat(five_plan* P, five_all* A, five_view* V, const rsx_coat* c, int i)
{
    if (c->much <= .004f || c->half[0] <= .05f) return; float (*const o)[4] = A->coat[i]; float x[3], y[3], z[3]; memcpy(x, c->x, 12); memcpy(y, c->y, 12); fv_unit(x); fv_unit(y); fv_cross(x, y, z); fv_unit(z); memcpy(o[0], c->at, 12); o[0][3] = fv_in(c->much, 0, 1); memcpy(o[1], x, 12); o[1][3] = c->age; memcpy(o[2], y, 12); o[2][3] = fv_num(c->seed); memcpy(o[3], z, 12); o[3][3] = (float)c->kind; memcpy(o[4], c->half, 12); o[4][3] = fv_in(c->glow, 0, 1);
    float hi[3], lo[3], r[4] = {0}; for (int k = 0; k < 3; k++) { hi[k] = c->half[k] + .8f; lo[k] = -hi[k]; } if (five_box(V, c->at, x, y, z, lo, hi, r)) five_add(P, FS_LAY, FD_COAT, i, FV_BOX, 1, r, 1);
}

/* All of one title's frame for one view. V: its camera and light are there (storm_view) and disp; clock: seconds, the same for all. */
static void five_make(five_plan* P, five_all* A, five_view* V, const rsx_five* f, float clock)
{
    memset(P, 0, sizeof *P); memset(A, 0, sizeof *A); memset(V->n, 0, 32); V->m[2] = clock;
    for (int i = 0; i < f->rings && i < RSX_FIVE_RINGS; i++) five_ring(P, A, V, &f->ring[i]); for (int i = 0; i < f->cuts && i < RSX_FIVE_CUTS; i++) five_cut(P, A, V, &f->cut[i]); for (int i = 0; i < f->ghosts && i < RSX_FIVE_GHOSTS; i++) five_ghost(P, A, V, &f->ghost[i]); for (int i = 0; i < f->swarms && i < RSX_FIVE_SWARMS; i++) five_swarm(P, A, V, &f->swarm[i], clock);
    for (int i = 0; i < f->coats && i < RSX_FIVE_COATS; i++) five_coat(P, A, V, &f->coat[i], i); for (int i = 0; i < f->columns && i < RSX_FIVE_COLUMNS; i++) five_column(P, A, V, &f->column[i], i);
    { float r[4] = {0}; for (int i = 0; i < f->strands && i < RSX_FIVE_STRANDS; i++) five_strand(A, V, &f->strand[i], r); if (V->n[2] > 0) { five_add(P, FS_BODY, FD_ROPE, 0, FV_ROPE, (uint32_t)V->n[2], r, 1); five_add(P, FS_COVER, FD_COVER_ROPE, 0, FV_ROPE, (uint32_t)V->n[2], r, 1); } }
    /* the light of all of them in one go, over the part of the view that any of them reaches */
    { float r[4] = {0}; static const float X[3] = { 1, 0, 0 }, Y[3] = { 0, 1, 0 }, Z[3] = { 0, 0, 1 }; for (int i = 0; i < (int)V->n[0]; i++) { if (A->ring[i][4][2] > 2.5f) continue; /* cracks light nothing */ const float e = A->ring[i][0][3] + 22, lo[3] = { -e, -e, -8 }, hi[3] = { e, e, 24 }; float y[3]; fv_cross(A->ring[i][1], A->ring[i][2], y); five_box(V, A->ring[i][0], A->ring[i][2], y, A->ring[i][1], lo, hi, r); }
      for (int i = 0; i < (int)V->m[1]; i++) { const float e = A->lamp[i][0][3], lo[3] = { -e, -e, -e }, hi[3] = { e, e, e }; five_box(V, A->lamp[i][0], X, Y, Z, lo, hi, r); } five_add(P, FS_LAY, FD_LIGHT, 0, 3, 1, r, 0); }
    float area = 0; for (int i = 0; i < P->n; i++) if (P->s[i].stage == FS_SMALL) { const float* const r = P->s[i].rect; area += (r[2] - r[0]) * (r[3] - r[1]); } P->grain = 2; while (P->grain < 4 && area > 330000 * P->grain * P->grain) P->grain += .5f;
    if (P->small_[2] > P->small_[0]) five_add(P, FS_COVER, FD_COVER, 0, 3, 1, P->small_, 0); V->pic[2] = P->grain; for (int k = 0; k < 4; k++) V->part[k] = k < 2 ? floorf(P->small_[k] / P->grain) : ceilf(P->small_[k] / P->grain);
}

/* The ghost's body as fog: how much of the car is near each of FV_VX x FV_VY x FV_VZ places of the box k_five_fog_*, 0..255. */
static const float k_five_fog_lo[3] = { -5.0f, -10.5f, -3.9f }, k_five_fog_hi[3] = { 5.0f, 10.0f, 2.6f };
static void fv_corner(int c, float o[3]) { const uint32_t w = g_five_mesh[c * 2], q = g_five_mesh[c * 2 + 1]; o[0] = (float)(int16_t)(w & 0xFFFFu) / 2048.f; o[1] = (float)(int16_t)(w >> 16) / 2048.f; o[2] = (float)((int32_t)((q & 0x1FFFu) << 19) >> 19) / 800.f; }
static int five_fog(uint8_t* out)
{
    enum { N = FV_VX * FV_VY * FV_VZ }; float *a = (float*)calloc(N, 4), *b = (float*)calloc(N, 4); if (!a || !b) { free(a); free(b); return 0; } const int d[3] = { FV_VX, FV_VY, FV_VZ }, st[3] = { 1, FV_VX, FV_VX * FV_VY };
    for (int t = 0; t < FV_GHOST / 3; t++) { float p[3][3]; for (int k = 0; k < 3; k++) fv_corner(t * 3 + k, p[k]); float e1[3], e2[3], c[3]; for (int k = 0; k < 3; k++) { e1[k] = p[1][k] - p[0][k]; e2[k] = p[2][k] - p[0][k]; } fv_cross(e1, e2, c); const float area = .5f * sqrtf(fv_dot(c, c)); const int m = 1 + (int)(area * 60);
        for (int j = 0; j < m; j++) { float u = sn_h((uint32_t)t, (uint32_t)j, 1u, 9u), v = sn_h((uint32_t)t, (uint32_t)j, 2u, 9u); if (u + v > 1) { u = 1 - u; v = 1 - v; } int q = 0, ok = 1; for (int k = 0; k < 3; k++) { const float x = (p[0][k] + e1[k] * u + e2[k] * v - k_five_fog_lo[k]) / (k_five_fog_hi[k] - k_five_fog_lo[k]) * (float)d[k]; const int n = (int)x; if (x < 0 || n >= d[k]) ok = 0; q += n * st[k]; } if (ok) a[q] += area / (float)m; } }
    for (int pass = 0; pass < 2; pass++) for (int k = 0; k < 3; k++) { for (int i = 0; i < N; i++) { const int x = i / st[k] % d[k]; float s = 0; for (int j = -2; j <= 2; j++) if (x + j >= 0 && x + j < d[k]) s += a[i + j * st[k]]; b[i] = s / 5; } float* const t = a; a = b; b = t; }
    float most = 0; for (int i = 0; i < N; i++) if (a[i] > most) most = a[i]; for (int i = 0; i < N; i++) out[i] = (uint8_t)(255 * sqrtf(fv_in(a[i] / (most * .5f + 1e-9f), 0, 1))); free(a); free(b); return 1;
}
#endif
