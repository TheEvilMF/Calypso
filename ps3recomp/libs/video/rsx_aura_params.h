// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_aura_params.h: what the shaders of rsx_aura.hlsl are given, worked out from rsx_aura.h. Also read by the bench (tools/aura). */
#ifndef RSX_AURA_PARAMS_H
#define RSX_AURA_PARAMS_H
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "rsx_storm_params.h"
#include "rsx_aura.h"
enum { AU_TILE = 192, AU_ROW_TILES = 4, AU_ATLAS = AU_TILE * AU_ROW_TILES, AU_MOST = AU_ROW_TILES * AU_ROW_TILES /* for one view */, AU_PATH = 7, AU_WISPS = 26 };
typedef struct {      /* the cbuffer S: up to dn as storm_params, so that storm_view fills it */
    float eye[4], r0[4], rx[4], ry[4], pic[4], part[4], view[4], vp[16], sun[4], sunc[4], up[4], dn[4];
    float at[4], x[4], y[4], z[4];        /* the car: place, side, front, up. w: kind, a number of its own 0..1, its age, how much of it there is 0..1 */
    float half[4], mid[4];                /* its box. w: how high the road lies in the car's own measure; seconds since he was destroyed */
    float flow[4];                        /* x: so many feet of smoke have been laid, without whole turns of 256; y: how much tighter light and smoke are (the vehicle page), else 1; w: speed, ft/s */
    float disp[4];                        /* what makes a brightness of ours the same on every screen */
    float opt[4];                         /* 0..1 the driver's own view; 0..1 it is seen from inside; steps through the smoke; the picture's height where his roof is, 0..1 from the top */
    float reg[4];                         /* the part of the scene that his tile holds: x0 y0, w h in pixels */
    float tile[4];                        /* where the tile lies in the atlas: x0 y0; points of the tile for a foot, across and down */
    float lo[4], hi[4];                   /* the smoke's box in the world; w: how much smoke 0..1; half the longest step between two points of the way, ft */
    float path[AU_PATH][4];               /* w: how wide, ft */
    float gh[RSX_AURA_GHOSTS * 3][4];     /* at, size; look, open; there, age, a number of its own, - */
} aura_params;
typedef struct { float body[4], tile[4], smoke[4]; int ghosts, wisps, tiled; float far_; } aura_plan;      /* pixels of the scene */
static float au_lim(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float au_num(uint32_t s) { s ^= s >> 15; s *= 0x2C1B3C6Du; s ^= s >> 12; s *= 0x297A2D39u; s ^= s >> 15; return (float)(s & 0xFFFFu) / 65536.f; }
static float au_len(const float* v) { return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
/* (as hell_box of rsx_riders.h) the part of the view that a box of the world covers, joined to o; behind: o becomes all of the view */
static int au_box(const storm_params* p, const float m[3], const float ax[3], const float ay[3], const float az[3], const float lo_[3], const float hi_[3], float o[4], float grow)
{
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }, r[4]; int behind = 0;
    for (int i = 0; i < 8; i++) {
        const float a = i & 1 ? hi_[0] : lo_[0], b = i & 2 ? hi_[1] : lo_[1], d = i & 4 ? hi_[2] : lo_[2]; float v[3], c[4];
        for (int k = 0; k < 3; k++) v[k] = m[k] + ax[k] * a + ay[k] * b + az[k] * d;
        for (int k = 0; k < 4; k++) c[k] = v[0] * p->vp[k] + v[1] * p->vp[4 + k] + v[2] * p->vp[8 + k] + p->vp[12 + k];
        if (c[3] < 1.0f) { behind++; continue; }
        const float s[2] = { p->view[0] + (c[0] / c[3] * .5f + .5f) * (p->view[2] - p->view[0]), p->view[1] + (.5f - c[1] / c[3] * .5f) * (p->view[3] - p->view[1]) };
        for (int k = 0; k < 2; k++) { if (s[k] < lo[k]) lo[k] = s[k]; if (s[k] > hi[k]) hi[k] = s[k]; }
    }
    if (behind == 8) return 0; if (behind) memcpy(r, p->view, 16);
    else { for (int k = 0; k < 2; k++) { r[k] = lo[k] - grow > p->view[k] ? floorf(lo[k] - grow) : p->view[k]; r[2 + k] = hi[k] + grow < p->view[2 + k] ? ceilf(hi[k] + grow) : p->view[2 + k]; } if (r[2] <= r[0] || r[3] <= r[1]) return 0; }
    if (o[2] <= o[0]) memcpy(o, r, 16); else for (int k = 0; k < 2; k++) { if (r[k] < o[k]) o[k] = r[k]; if (r[2 + k] > o[2 + k]) o[2 + k] = r[2 + k]; } return 1;
}
static float au_smooth(float a, float b, float x) { x = au_lim((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
/* One aura for one view. base: the view and its light; rank: how many nearer ones there are; slot: its tile. 0: nothing of it is seen */
static int au_fill(aura_params* p, aura_plan* g, const storm_params* base, const float disp[4], const rsx_aura* s, int view, int rank, int slot, float clock, float pic_z)
{
    memset(p, 0, sizeof *p); memset(g, 0, sizeof *g); memcpy(p, base, offsetof(aura_params, at)); memcpy(p->disp, disp, 16); p->eye[3] = clock; p->pic[2] = pic_z; p->sunc[3] = p->up[3] = p->ry[3] = 0;
    memcpy(p->at, s->at, 12); memcpy(p->x, s->x, 12); memcpy(p->y, s->y, 12); memcpy(p->z, s->z, 12); memcpy(p->half, s->half, 12); memcpy(p->mid, s->mid, 12);
    float c[3], e[3], g3[3]; for (int k = 0; k < 3; k++) { c[k] = s->at[k] + s->x[k] * s->mid[0] + s->y[k] * s->mid[1] + s->z[k] * s->mid[2]; e[k] = c[k] - base->eye[k]; g3[k] = s->ground[k] - s->at[k]; }
    const float away = au_len(e), own = s->own == view + 1 ? 1.f : 0.f; if (away > 900) return 0;
    const float road = s->ground[2] > -1e5f ? g3[0] * s->z[0] + g3[1] * s->z[1] + g3[2] * s->z[2] : s->mid[2] - s->half[2] - 1.2f;
    p->at[3] = (float)s->kind; p->x[3] = au_num(s->seed); p->y[3] = s->age; p->z[3] = au_lim(s->there, 0, 1); p->half[3] = au_lim(road, -9, 0); p->mid[3] = s->gone;
    p->flow[3] = au_len(s->v); p->opt[0] = own; p->opt[1] = own * au_smooth(11, 7, away); p->opt[2] = rank < 1 ? 20.f : rank < 3 ? 13.f : 7.f; p->opt[3] = .5f;
    if (own) { float w[4], top[3]; for (int k = 0; k < 3; k++) top[k] = s->at[k] + s->z[k] * (s->mid[2] + s->half[2]); for (int k = 0; k < 4; k++) w[k] = top[0] * base->vp[k] + top[1] * base->vp[4 + k] + top[2] * base->vp[8 + k] + base->vp[12 + k]; p->opt[3] = w[3] > 1 ? au_lim(.5f - .5f * w[1] / w[3], .35f, .9f) : .6f; }
    {   const float m = 15, lo[3] = { s->mid[0] - s->half[0] - m, s->mid[1] - s->half[1] - m, road - 15 }, hi[3] = { s->mid[0] + s->half[0] + m, s->mid[1] + s->half[1] + m, s->mid[2] + s->half[2] + 7 };
        if (!au_box(base, s->at, s->x, s->y, s->z, lo, hi, g->body, 4)) memset(g->body, 0, 16); }
    {   const float m = 4.2f, lo[3] = { s->mid[0] - s->half[0] - m, s->mid[1] - s->half[1] - m, road - 2.5f }, hi[3] = { s->mid[0] + s->half[0] + m, s->mid[1] + s->half[1] + m, s->mid[2] + s->half[2] + 6.5f };
        if (!au_box(base, s->at, s->x, s->y, s->z, lo, hi, g->tile, 4)) memset(g->tile, 0, 16); }
    g->tiled = slot < AU_MOST && g->tile[2] > g->tile[0]; const float ft = base->view[3] - base->view[1] > 1 ? (float)(au_len(base->ry) / fmaxf(au_len(base->rx) * 0 + sqrtf(powf(base->r0[0] + base->rx[0] * .5f * (base->view[0] + base->view[2]) + base->ry[0] * .5f * (base->view[1] + base->view[3]), 2) + powf(base->r0[1] + base->rx[1] * .5f * (base->view[0] + base->view[2]) + base->ry[1] * .5f * (base->view[1] + base->view[3]), 2) + powf(base->r0[2] + base->rx[2] * .5f * (base->view[0] + base->view[2]) + base->ry[2] * .5f * (base->view[1] + base->view[3]), 2)), 1e-3f)) * fmaxf(away, 4) : 1;      /* feet a pixel is wide where he is */
    p->reg[0] = g->tile[0]; p->reg[1] = g->tile[1]; p->reg[2] = fmaxf(g->tile[2] - g->tile[0], 1); p->reg[3] = fmaxf(g->tile[3] - g->tile[1], 1);
    p->tile[0] = (float)(slot % AU_ROW_TILES * AU_TILE); p->tile[1] = (float)(slot / AU_ROW_TILES * AU_TILE); p->tile[2] = AU_TILE / p->reg[2] / fmaxf(ft, 1e-5f); p->tile[3] = AU_TILE / p->reg[3] / fmaxf(ft, 1e-5f);
    /* the smoke: a tube along where he has been */
    const int n = s->n < 2 ? 0 : s->n > 16 ? 16 : s->n; float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f };
    /* the vehicle page looks at a small car from close by: there all of it is as much smaller, or smoke and light would fill the page */
    const float sz = s->menu ? au_lim(s->half[1] / 17, .42f, 1) : 1;
    for (int i = 0; i < AU_PATH && n; i++) {
        const float t = (float)i / (AU_PATH - 1), f = t * (float)(n - 1); const int a = (int)f < n - 2 ? (int)f : n - 2; const float w = .72f * s->half[0] + 4.9f * t * sz; p->path[i][3] = w;
        for (int k = 0; k < 3; k++) { const float v = s->path[a][k] + (s->path[a + 1][k] - s->path[a][k]) * (f - (float)a) + (k == 2 ? 6.5f * t * sqrtf(t) * sz : 0); p->path[i][k] = v; if (v - w * 1.35f < lo[k]) lo[k] = v - w * 1.35f; if (v + w * 1.35f > hi[k]) hi[k] = v + w * 1.35f; }
    }
    for (int k = 0; k < 3; k++) { p->lo[k] = lo[k]; p->hi[k] = hi[k]; } p->flow[0] = s->flow[0]; p->flow[1] = 1 / sz;
    const float lift = au_lim((s->at[2] + s->z[2] * road - (s->ground[2] > -1e5f ? s->ground[2] : -1e6f)) / 14, 0, 1); p->lo[3] = n ? 1.f : 0.f; p->hi[3] = 0; (void)lift; for (int i = 0; i + 1 < AU_PATH && n; i++) { float d_[3]; for (int k = 0; k < 3; k++) d_[k] = p->path[i + 1][k] - p->path[i][k]; p->hi[3] = fmaxf(p->hi[3], .5f * au_len(d_)); }
    const float near_ = away < 300 ? 1.f : 0.f; g->ghosts = near_ > 0 ? (rank < 3 ? s->ghosts : s->ghosts < 3 ? s->ghosts : 3) : 0; if (g->ghosts > RSX_AURA_GHOSTS) g->ghosts = RSX_AURA_GHOSTS; g->wisps = away < 170 ? AU_WISPS : 0;
    if (near_ > 0 && n) { static const float X[3] = { 1, 0, 0 }, Y[3] = { 0, 1, 0 }, Z[3] = { 0, 0, 1 }, O[3] = { 0, 0, 0 }; au_box(base, O, X, Y, Z, lo, hi, g->smoke, 4); } else p->lo[3] = 0;
    {   /* the heads, the far ones first */
        int of[RSX_AURA_GHOSTS]; float d[RSX_AURA_GHOSTS]; int m = 0;
        for (int i = 0; i < g->ghosts; i++) { const rsx_aura_ghost* const h = &s->ghost[i]; if (h->there <= 0 || h->size <= .05f) continue; float q[3]; for (int k = 0; k < 3; k++) q[k] = h->at[k] - base->eye[k]; const float l = au_len(q); int k = m++; for (; k > 0 && d[k - 1] < l; k--) { d[k] = d[k - 1]; of[k] = of[k - 1]; } d[k] = l; of[k] = i; }
        g->ghosts = m;
        for (int i = 0; i < m; i++) { const rsx_aura_ghost* const h = &s->ghost[of[i]]; float* const o = p->gh[3 * i]; float q_[3]; for (int k = 0; k < 3; k++) q_[k] = (h->at[k] - base->eye[k]) / fmaxf(d[i], 1); memcpy(o, h->at, 12); o[3] = h->size; { float l = 0; for (int k = 0; k < 3; k++) { o[4 + k] = h->look[k] * .60f - q_[k] * 1.0f; l += o[4 + k] * o[4 + k]; } l = 1 / sqrtf(fmaxf(l, 1e-4f)); for (int k = 0; k < 3; k++) o[4 + k] *= l; }      /* turned some way toward who looks: the face is seen from the side as well */ o[7] = au_lim(h->open, 0, 1); o[8] = au_lim(h->there, 0, 1) * (own > 0 ? au_smooth(15, 30, d[i]) : au_smooth(3, 8, d[i])); o[9] = h->age; o[10] = au_num(h->seed); o[11] = d[i];
            const float r = h->size * 4.9f, a[3] = { -r, -r, -r }, b[3] = { r, r, r }; static const float X[3] = { 1, 0, 0 }, Y[3] = { 0, 1, 0 }, Z[3] = { 0, 0, 1 }; au_box(base, h->at, X, Y, Z, a, b, g->smoke, 2); }
    }
    g->far_ = away + 60; p->dn[3] = g->far_; return g->body[2] > g->body[0] || g->smoke[2] > g->smoke[0];
}
#endif
