// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_ice_params.h: what the shaders of rsx_ice.hlsl are given. */
#ifndef RSX_ICE_PARAMS_H
#define RSX_ICE_PARAMS_H
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "rsx_storm_params.h"
#include "rsx_ice.h"
enum { IC_ROPE_LONG = 72, IC_ROPE_ROUND = 20, IC_ROPE_CORNERS = IC_ROPE_LONG * IC_ROPE_ROUND * 6, IC_HEAP_CORNERS = 44 * 28 * 6, IC_STICK_CORNERS = 10 * 16 * 6, IC_PIECES = 150, IC_PUFFS = 64, IC_SPARKS = 320,
       IC_THINGS = RSX_CREAMS + RSX_BARS + RSX_BURSTS + RSX_HEAPS, IC_LIGHTS = 24, IC_SPOTS = RSX_BARS + RSX_BURSTS + RSX_HEAPS };
enum { IC_CREAM, IC_BAR, IC_BURST, IC_HEAP, IC_NOTHING };
typedef struct {      /* the cbuffer S: up to dn as storm_params, so that storm_view fills it */
    float eye[4], r0[4], rx[4], ry[4], pic[4], part[4], view[4], vp[16], sun[4], sunc[4], up[4], dn[4];
    float at[4], x[4], y[4], z[4];        /* a middle, its size; three axes. w of x, y, z: its age, a number of its own 0..1, what it is (IC_) */
    float a[4], b[4], c[4], d[4];         /* bar: half sizes, grown; frozen, crack, bite; where the cream came from, 0; 0. burst: half sizes, kind; push, 0; road, 0; its normal, 0. cream: tail, head, half width, length. heap: left */
    float vel[4], disp[4];                /* feet a second; what makes a brightness of ours the same on every screen */
    float g[8][4];                        /* cream: both ropes' points */
} ice_params;
typedef struct {      /* the cbuffer All */
    float n[4];                           /* lights, spots, 0, 0 */
    float light[IC_LIGHTS * 2][4];        /* where, how far; its colour, how far from a point it is */
    float spot[IC_SPOTS * 3][4];          /* what lies on the road: where, half its length; its front, half its width; what it is (0 frost, 1 slush of a burst, 2 cream), its age, how much of it, a number */
} ice_all;
static float ic_lim(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float ic_num(uint32_t s) { s ^= s >> 15; s *= 0x2C1B3C6Du; s ^= s >> 12; s *= 0x297A2D39u; s ^= s >> 15; return (float)(s & 0xFFFFu) / 65536.f; }
static void ic_disp(float d[4], float expo, const float tint[3]) { const float l = .2126f * tint[0] + .7152f * tint[1] + .0722f * tint[2], e = powf(ic_lim(expo, .05f, 50), -.88f); for (int i = 0; i < 3; i++) d[i] = e * (l > .01f && tint[i] > .01f ? ic_lim(powf(tint[i] / l, -.65f), .5f, 2) : 1); d[3] = e; }
static void ic_cross(const float a[3], const float b[3], float o[3]) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static void ic_unit(float v[3]) { const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 1e-6f) for (int i = 0; i < 3; i++) v[i] /= l; }
static void ic_light(ice_all* h, const float at[3], float reach, float r, float g, float b, float size) { const int i = (int)h->n[0]; if (i >= IC_LIGHTS || r + g + b <= 1e-3f) return; h->n[0] += 1; memcpy(h->light[i * 2], at, 12); h->light[i * 2][3] = reach; h->light[i * 2 + 1][0] = r; h->light[i * 2 + 1][1] = g; h->light[i * 2 + 1][2] = b; h->light[i * 2 + 1][3] = size; }
static void ic_spot(ice_all* h, const float at[3], const float way[3], float half_long, float half_wide, int kind, float age, float much, uint32_t seed) { const int i = (int)h->n[1]; if (i >= IC_SPOTS || much <= 0) return; h->n[1] += 1; float (*o)[4] = &h->spot[i * 3]; memcpy(o[0], at, 12); o[0][3] = half_long; memcpy(o[1], way, 12); o[1][3] = half_wide; o[2][0] = (float)kind; o[2][1] = age; o[2][2] = much; o[2][3] = ic_num(seed); }
static void ic_cream(ice_params* p, ice_all* h, const rsx_cream* s)
{
    float l = 0; for (int i = 0; i < 3; i++) { const float d = s->p[0][3][i] - s->p[0][0][i]; l += d * d; p->at[i] = .5f * (s->p[0][0][i] + s->p[0][3][i]); } p->a[0] = s->tail; p->a[1] = s->head; p->a[2] = s->r; p->a[3] = sqrtf(l); memcpy(p->vel, s->vel, 12);
    for (int k = 0; k < 2; k++) for (int i = 0; i < 4; i++) { memcpy(p->g[k * 4 + i], s->p[k][i], 12); } (void)h;
}
static void ic_bar(ice_params* p, ice_all* h, const rsx_bar* s)
{
    memcpy(p->at, s->at, 12); memcpy(p->x, s->x, 12); memcpy(p->y, s->y, 12); memcpy(p->z, s->z, 12); memcpy(p->a, s->half, 12); p->a[3] = ic_lim(s->grown, 0, 1); p->b[0] = ic_lim(s->frozen, 0, 1); p->b[1] = ic_lim(s->crack, 0, 1); p->b[2] = s->bite[0]; p->b[3] = s->bite[1]; memcpy(p->c, s->from, 12); memcpy(p->vel, s->vel, 12);
    float a[3]; for (int i = 0; i < 3; i++) a[i] = s->at[i] - s->z[i] * s->half[2] * .4f; const float f = p->b[0]; ic_light(h, a, 34, 46 * f, 15 * f, 62 * f, s->half[1]); for (int i = 0; i < 3; i++) a[i] = s->at[i] - s->z[i] * s->half[2]; ic_spot(h, a, s->y, s->half[1] + 7 * f, s->half[0] + 7 * f, 0, s->age, ic_lim(s->age * 2.2f, 0, 1), s->seed);
}
static void ic_burst(ice_params* p, ice_all* h, const rsx_burst* s)
{
    memcpy(p->at, s->at, 12); memcpy(p->x, s->x, 12); memcpy(p->y, s->y, 12); memcpy(p->z, s->z, 12); memcpy(p->a, s->half, 12); p->a[3] = (float)s->kind; memcpy(p->b, s->push, 12); memcpy(p->c, s->road, 12); memcpy(p->d, s->up, 12); ic_unit(p->d); memcpy(p->vel, s->vel, 12);
    if (s->kind) { const float k = s->kind == 2 ? 1 : .45f, q = k * expf(-s->age * 7); ic_light(h, s->at, 70, 620 * q, 260 * q, 760 * q, 4); ic_spot(h, s->road, s->y, s->kind == 2 ? 34.f : 19.f, s->kind == 2 ? 34.f : 17.f, 1, s->age, k * ic_lim((RSX_BURST_LASTS - s->age) * .8f, 0, 1), s->seed); }
}
static void ic_heap(ice_params* p, ice_all* h, const rsx_heap* s)
{
    memcpy(p->at, s->at, 12); p->at[3] = s->r; memcpy(p->z, s->up, 12); ic_unit(p->z); static const float a[3] = { 0, 1, 0 }, b[3] = { 1, 0, 0 }; ic_cross(p->z[1] > .9f || p->z[1] < -.9f ? b : a, p->z, p->x); ic_unit(p->x); ic_cross(p->z, p->x, p->y); p->a[0] = ic_lim(s->left, 0, 1);
    const float k = s->r * (1.25f + .9f * (1 - p->a[0])) * ic_lim(s->age * 7, 0, 1); ic_spot(h, s->at, p->y, k * 1.6f, k * 1.6f, 2, s->age, ic_lim(s->left * 3, 0, 1), s->seed);
}
#endif
