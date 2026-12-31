// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_pizza_params.h: what the shaders of rsx_pizza.hlsl are given. Also for the bench that draws them without the title (a tool of ours). */
#ifndef RSX_PIZZA_PARAMS_H
#define RSX_PIZZA_PARAMS_H
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "rsx_storm_params.h"
#include "rsx_pizza.h"
enum { PZ_TEETH = 20, PZ_SAW_CORNERS = PZ_TEETH * 108, PZ_SLICE_CORNERS = 1020, PZ_PIE_CORNERS = 6 * PZ_SLICE_CORNERS, PZ_MEAT_CORNERS = 14 * 5 * 6, PZ_DRIPS = 18, PZ_DRIP_CORNERS = 6 * 16 * 6, PZ_PUFFS = 96, PZ_SPARKS = 720, PZ_THINGS = RSX_SAWS + RSX_PIES + RSX_SPLATS, PZ_LIGHTS = 32 };
typedef struct {      /* the cbuffer S: up to dn as storm_params, so that storm_view fills it */
    float eye[4], r0[4], rx[4], ry[4], pic[4], part[4], view[4], vp[16], sun[4], sunc[4], up[4], dn[4];
    float at[4], x[4], y[4], z[4];        /* a middle, half its width; three axes. w of x, y, z: how far it has turned, heat or fire, its age */
    float more[4];                        /* kind: 0 saw, 1 pie, 2.. splat; a number of its own 0..1; saw: grind, pie: baked, splat: 0; pie: drape */
    float vel[4], disp[4];                /* feet a second, pie: burnt; what makes a brightness of ours the same on every screen */
    float swell[8];                       /* six; which slices are left; pie: how far to each side the 13 columns of g reach, feet, 0: as far as the rows */
    float g[44][4];                       /* saw: its way over the ground; pie: 13 x 13 heights */
} pizza_params;
typedef struct {      /* the cbuffer All */
    float n[4];                           /* lights, slashes, 0, 0 */
    float light[PZ_LIGHTS * 2][4];        /* where, how far; its colour, how far from a point it is (a line of light has none) */
    float slash[RSX_SLASHES * 7][4];      /* middle, half x; x, half y; y, half z; z, age; a point of the plane, seed; its normal; the saw's way */
} pizza_all;
static float pz_lim(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float pz_num(uint32_t s) { s ^= s >> 15; s *= 0x2C1B3C6Du; s ^= s >> 12; s *= 0x297A2D39u; s ^= s >> 15; return (float)(s & 0xFFFFu) / 65536.f; }
static void pz_disp(float d[4], float expo, const float tint[3]) { const float l = .2126f * tint[0] + .7152f * tint[1] + .0722f * tint[2], e = powf(pz_lim(expo, .05f, 50), -.88f); for (int i = 0; i < 3; i++) d[i] = e * (l > .01f && tint[i] > .01f ? pz_lim(powf(tint[i] / l, -.65f), .5f, 2) : 1); d[3] = e; }
static void pz_cross(const float a[3], const float b[3], float o[3]) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static void pz_unit(float v[3]) { const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 1e-6f) for (int i = 0; i < 3; i++) v[i] /= l; }
static void pz_light(pizza_all* h, const float at[3], float reach, float r, float g, float b, float size) { const int i = (int)h->n[0]; if (i >= PZ_LIGHTS || r + g + b <= 1e-3f) return; h->n[0] += 1; memcpy(h->light[i * 2], at, 12); h->light[i * 2][3] = reach; h->light[i * 2 + 1][0] = r; h->light[i * 2 + 1][1] = g; h->light[i * 2 + 1][2] = b; h->light[i * 2 + 1][3] = size; }
/* the axes of a saw: z its axle, x the way it runs, y up from the road as far as it stands on edge */
static void pz_saw(pizza_params* p, pizza_all* h, const rsx_saw* s)
{
    memcpy(p->at, s->at, 12); p->at[3] = s->r; memcpy(p->z, s->axle, 12); pz_unit(p->z); float f[3] = { s->vel[0], s->vel[1], s->vel[2] }; float d = f[0] * p->z[0] + f[1] * p->z[1] + f[2] * p->z[2]; for (int k = 0; k < 3; k++) f[k] -= p->z[k] * d;
    if (f[0] * f[0] + f[1] * f[1] + f[2] * f[2] < 1) { static const float up[3] = { 0, 0, 1 }; pz_cross(up, p->z, f); } pz_unit(f); memcpy(p->x, f, 12); pz_cross(p->z, p->x, p->y); if (p->y[2] < 0) for (int k = 0; k < 3; k++) { p->y[k] = -p->y[k]; p->z[k] = -p->z[k]; }
    p->x[3] = -7.5f * s->age; p->y[3] = pz_lim(s->heat, 0, 1); p->z[3] = s->age; p->more[0] = 0; p->more[1] = pz_num(s->seed); p->more[2] = pz_lim(s->grind, 0, 1); memcpy(p->vel, s->vel, 12); p->vel[3] = 0;
    for (int i = 0; i < RSX_SAW_WAY; i++) { const int j = i < s->ways ? i : s->ways - 1; if (j >= 0) memcpy(p->g[i], s->way[j], 16); else { memcpy(p->g[i], s->at, 12); p->g[i][3] = 0; } } p->g[RSX_SAW_WAY][0] = (float)s->ways;
    const float q = p->y[3], k = .35f + .65f * p->more[2], S = pz_lim(s->r / 2.75f, .3f, 1.2f); float a[3]; for (int i = 0; i < 3; i++) a[i] = s->at[i] - p->y[i] * s->r * .55f; a[2] += .4f; pz_light(h, a, 42 * S, 640 * q * k * S, 262 * q * k * S, 62 * q * k * S, s->r);
}
static void pz_pie(pizza_params* p, pizza_all* h, const rsx_pie* s)
{
    memcpy(p->at, s->at, 12); p->at[3] = s->r; memcpy(p->x, s->x, 12); memcpy(p->y, s->y, 12); memcpy(p->z, s->z, 12); p->x[3] = s->turn; p->y[3] = pz_lim(s->fire, 0, 1); p->z[3] = s->age; p->more[0] = 1; p->more[1] = pz_num(s->seed); p->more[2] = pz_lim(s->baked, 0, 1); p->more[3] = pz_lim(s->drape, 0, 1); memcpy(p->vel, s->vel, 12); p->vel[3] = pz_lim(s->burnt, 0, 1);
    for (int i = 0; i < 6; i++) p->swell[i] = pz_lim(s->swell[i], 0, 1); p->swell[6] = (float)(s->slices & 63u); p->swell[7] = s->wide > .5f && s->wide < 40 ? s->wide : 0; memcpy(p->g, s->high, sizeof s->high);
    int n = 0; float hot = 0; for (int i = 0; i < 6; i++) if (s->slices >> i & 1u) { n++; hot += p->swell[i] * p->swell[i]; } float a[3]; for (int i = 0; i < 3; i++) a[i] = s->at[i] + s->z[i] * 1.6f; const float q = (p->y[3] * 1.0f + .22f * hot) * (float)n / 6 * (.8f + .2f * sinf(s->age * 37) * sinf(s->age * 23)); pz_light(h, a, 46, 620 * q, 215 * q, 40 * q, s->r * .8f);
}
static void pz_splat(pizza_params* p, pizza_all* h, const rsx_splat* s)
{
    memcpy(p->at, s->at, 12); p->at[3] = s->size; memcpy(p->z, s->up, 12); pz_unit(p->z); static const float a[3] = { 0, 1, 0 }, b[3] = { 1, 0, 0 }; pz_cross(p->z[1] > .9f || p->z[1] < -.9f ? b : a, p->z, p->x); pz_unit(p->x); pz_cross(p->z, p->x, p->y); p->z[3] = s->age; p->more[0] = 2 + (float)s->kind; p->more[1] = pz_num(s->seed); memcpy(p->vel, s->vel, 12);
    const float t = s->age, q = s->kind == 0 ? expf(-t * 9) : s->kind == 1 ? .75f * expf(-t * 8) : s->kind == 3 ? .8f * expf(-t * 8) : 0; float m[3]; for (int i = 0; i < 3; i++) m[i] = s->at[i] + p->z[i] * 1.5f; pz_light(h, m, 48, 1000 * q * s->size, 430 * q * s->size, 110 * q * s->size, 2);
}
static void pz_slash(pizza_all* h, const rsx_slash* s)
{
    const int i = (int)h->n[1]; if (i >= RSX_SLASHES) return; h->n[1] += 1; float (*o)[4] = &h->slash[i * 7]; memcpy(o[0], s->at, 12); o[0][3] = s->half[0]; memcpy(o[1], s->x, 12); o[1][3] = s->half[1]; memcpy(o[2], s->y, 12); o[2][3] = s->half[2]; memcpy(o[3], s->z, 12); o[3][3] = s->age; memcpy(o[4], s->p, 12); o[4][3] = pz_num(s->seed); memcpy(o[5], s->n, 12); o[5][3] = 0; memcpy(o[6], s->way, 12); o[6][3] = 0;
}
#endif
