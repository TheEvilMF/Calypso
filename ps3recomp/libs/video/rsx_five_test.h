// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_five_test.h: for tests only: the forms of rsx_five.h in motion, out of the time alone, without the cars. For the program (LD_FIVE_TEST, rsx_five_draw.h) and for tools/five/bench.cpp. */
#ifndef RSX_FIVE_TEST_H
#define RSX_FIVE_TEST_H
#include "rsx_five_params.h"
typedef struct { float eye[3], f[2], ground, at[2], hill[2], car[7]; } five_stage;      /* where the camera stands and looks, how high the road is there, feet ahead and to the right of it, how the ground rises, a car that is there: ahead, right, degrees, the height of its middle, half its size */
static void ft_spot(const five_stage* s, float a, float r, float o[3]) { o[0] = s->eye[0] + s->f[0] * a + s->f[1] * r; o[1] = s->eye[1] + s->f[1] * a - s->f[0] * r; o[2] = s->ground; }
static void ft_ring(const five_stage* s, rsx_five* f, float t, float since, float speed, float width, float high, float strength, float last, int kind, float r_, float g_, float b_, uint32_t seed)
{
    const float a = t - since; if (a <= 0 || f->rings >= RSX_FIVE_RINGS || speed * a > last * 1.15f) return; rsx_ring* const r = &f->ring[f->rings++]; memset(r, 0, sizeof *r); ft_spot(s, s->at[0], s->at[1], r->at); r->up[0] = -s->hill[0]; r->up[1] = -s->hill[1]; r->up[2] = 1; r->radius = speed * a; r->width = width;
    const float gone = fv_in((r->radius / last - .7f) / .4f, 0, 1); r->high = high * (1 - .5f * gone); r->strength = strength * (1 - gone * gone); r->age = a; r->rgb[0] = r_; r->rgb[1] = g_; r->rgb[2] = b_; r->seed = seed; r->kind = kind;
}
static float ft_ss(float a, float b, float x) { const float t = fv_in((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static void ft_ghost(const five_stage* s, rsx_five* f, float ahead, float right, float turn, float there, float torn, float age)      /* turn: degrees, 0: it drives the way one looks, 90: to the left */
{
    rsx_ghost* const g = &f->ghost[f->ghosts++]; memset(g, 0, sizeof *g); ft_spot(s, ahead, right, g->at); g->at[2] += 3.5f; const float c = cosf(turn * .0174533f), n = sinf(turn * .0174533f); g->y[0] = s->f[0] * c - s->f[1] * n; g->y[1] = s->f[1] * c + s->f[0] * n; g->x[0] = g->y[1]; g->x[1] = -g->y[0]; g->z[2] = 1; g->there = there; g->torn = torn; g->age = age; g->seed = 77;
}
static rsx_strand* ft_line(const five_stage* s, rsx_five* f, float a0, float r0, float z0, float a1, float r1, float z1, float sag, float thick, float tight, float torn, float age, int kind, uint32_t seed)
{
    if (f->strands >= RSX_FIVE_STRANDS) return 0; rsx_strand* const r = &f->strand[f->strands++]; memset(r, 0, sizeof *r); ft_spot(s, s->at[0] + a0, s->at[1] + r0, r->a); ft_spot(s, s->at[0] + a1, s->at[1] + r1, r->b); r->a[2] += z0; r->b[2] += z1; r->sag = sag; r->thick = thick; r->tight = tight; r->torn = torn; r->age = age; r->kind = kind; r->seed = seed; return r;
}
static void ft_track(const five_stage* s, rsx_five* f, float t, float speed, float off, float width, int kind, float bend)      /* it comes from the left, passes `at` at t = 1 and goes on to the right */
{
    rsx_cut* const c = &f->cut[f->cuts++]; memset(c, 0, sizeof *c); c->width = width; c->kind = kind; c->seed = 5 + (uint32_t)f->cuts; const float end = 1.9f, x0 = speed * (fv_in(t, 0, end) - 1), step = 4; c->age = t > end ? t - end : 0; for (int i = 0; i < 24; i++) { const float x = i ? floorf(x0 / step - (float)i + 1) * step : x0; if (x < -speed) break; ft_spot(s, s->at[0] + off + bend * sinf(x * .045f), s->at[1] + x, c->path[c->n]); c->n++; }
}
static void five_act(rsx_five* f, const char* a, float t, const five_stage* s)      /* act=column, steam: at `at`; coat, web, burst: on the car; whip: a rope tears */
{
    if (!strcmp(a, "bass") || !strcmp(a, "drop")) { if (*a == 'b') { ft_ring(s, f, t, .55f, 150, 5, .7f, 1, 60, 0, 1.7f, .35f, 1.05f, 11); ft_ring(s, f, t, 1.10f, 165, 6.5f, 1.1f, 1, 80, 0, 1.9f, .85f, .55f, 12); } ft_ring(s, f, t, *a == 'b' ? 1.95f : 0, 190, 9, 2.4f, 1, 110, 0, 2.2f, .55f, 1.15f, 13);
        if (f->rings && f->ring[f->rings - 1].seed == 13 && f->ring[f->rings - 1].radius > 30 && f->rings < RSX_FIVE_RINGS) { rsx_ring* const e = &f->ring[f->rings]; *e = e[-1]; e->radius -= 26; e->width = 6; e->high *= .5f; e->strength *= .7f; e->seed += 77; e->rgb[0] = 2.6f; e->rgb[1] = 1.5f; e->rgb[2] = .35f; f->rings++; } }      /* a golden one behind the great one */      /* as THM_RING of tm_newcars_thumper.inc */
    if (!strcmp(a, "land")) { ft_ring(s, f, 1, 0, 14 - 7 * fv_in(t, 0, 1), 1.6f, .4f, .5f + .5f * fv_in(t, 0, 1), 60, 0, 1, .1f, .04f, 16); if (f->rings) f->ring[f->rings - 1].age = t; }      /* where Dark Tooth will come down */
    if (!strcmp(a, "aim")) { ft_ring(s, f, 1, 0, 24 - 2.5f * ft_ss(0, 1, t - 1), 10, 1, 1, 60, 5, 1, .1f, .5f, 18); if (f->rings) f->ring[f->rings - 1].high = fv_in(t - 1, 0, 1); }      /* where his five heads will come down; from t = 1 to 2 somebody comes into it */
    if (!strcmp(a, "slam")) { ft_ring(s, f, 1, 0, 4 + 17 * (1 - expf(-4.5f * t)), 4, 3.4f, fv_in(1.1f - t / 1.3f, 0, 1), 60, 0, 1, .42f, .1f, 17); if (f->rings) f->ring[f->rings - 1].age = t; }      /* and where he came down */
    if (!strcmp(a, "fire")) ft_ring(s, f, t, 0, 95, 6, 3, 1, 22, 1, 2.6f, 1.1f, .3f, 14);
    if (!strcmp(a, "ghost")) ft_ghost(s, f, s->at[0], s->at[1] + 30 * (t - 1), -90, ft_ss(0, .3f, t), 0, t);                          /* he drives by, to the right */
    if (!strcmp(a, "near")) ft_ghost(s, f, s->at[0], s->at[1], 150 + 25 * t, 1, 0, t); if (!strcmp(a, "back")) ft_ghost(s, f, s->at[0] + 40 * (t - 1), s->at[1], 0, 1, 0, t);      /* it turns on the spot; it drives away */
    if (!strcmp(a, "sit")) { ft_ghost(s, f, s->car[0], s->car[1], s->car[2], 1, 0, t); f->ghost[f->ghosts - 1].inside = 1; }      /* it sits in the car */
    if (!strcmp(a, "torn")) ft_ghost(s, f, s->at[0], s->at[1], -60, 1 - ft_ss(.75f, 1, t), fv_in(t, 0, 1), t);
    if (!strcmp(a, "cut")) { ft_track(s, f, t, 70, 0, .8f, 0, 3); ft_track(s, f, t, 70, 7, .8f, 0, 3); } if (!strcmp(a, "track")) { ft_track(s, f, t, 60, 0, 1.1f, 1, 0); ft_track(s, f, t, 60, 6.2f, 1.1f, 1, 0); }
    if (!strcmp(a, "silk")) { const float g = ft_ss(1, 1.9f, t), x = fv_in((t - 2) / .6f, 0, 1); ft_line(s, f, 0, -14, 3.4f, 2, 14, 4, 2.6f * (1 - g), .7f, g, x, t, 0, 21); }      /* it hangs, is pulled tight, tears */
    if (!strcmp(a, "cheese")) for (int i = 0; i < 6; i++) { const float h = (float)i, l = 2 + 9 * ft_ss(0, 1.2f, t), z = fv_num(i * 3u + 7u); ft_line(s, f, 1.5f * sinf(h * 2.1f), 1.8f * cosf(h * 2.1f), .2f, .5f * sinf(h * 2.1f), .7f * cosf(h * 2.1f), l, 0, .28f + .22f * z, .4f + .6f * ft_ss(.6f, 1.6f, t), fv_in((t - 1.6f - .5f * z) / .7f, 0, 1), t, 1, 31u + (uint32_t)i); }
    if (!strcmp(a, "crash")) for (int i = 0; i < 9 && t < 1.05f; i++) { const float an = 6.2832f * fv_num(300u + (uint32_t)i), z = -.1f + .9f * fv_num(330u + (uint32_t)i), n = sqrtf(1 - z * z), o = (12 + 16 * fv_num(360u + (uint32_t)i)) * (1 - expf(-5 * t)), d = -16 * t * t; ft_line(s, f, n * cosf(an) * .35f * o, n * sinf(an) * .35f * o, 4 + z * .35f * o + d, n * cosf(an) * (o + 3), n * sinf(an) * (o + 3), 4 + z * (o + 3) + d * 1.6f, 1 + 5 * t, .4f, 0, t / 1.05f, t, 0, 41u + (uint32_t)i); }
    if (!strcmp(a, "brood") || !strcmp(a, "climb") || !strcmp(a, "bite")) {      /* the egg lies there 1 s, bursts, they run to the car (45 ft a second), climb it, sit on it 6 s, the last ones burst */
        rsx_swarm* const w = &f->swarm[f->swarms++]; memset(w, 0, sizeof *w); w->seed = 9; const float b = t - (*a == 'b' && a[1] == 'r' ? 1.f : 0.f), go = s->car[5] > 0 ? 1.4f : 99; w->left = 1; ft_spot(s, s->at[0], s->at[1], w->egg); w->egg[2] += 1.9f; memcpy(w->at, w->egg, 12); if (b < 0) { w->age = t; return; }
        float car[3]; ft_spot(s, s->car[0], s->car[1], car); car[2] += s->car[3]; w->state = 1; w->age = b; const float k = go > 9 ? 0 : fv_in(b / go, 0, .95f); for (int i = 0; i < 2; i++) w->at[i] += (car[i] - w->at[i]) * k; if (go > 9) w->at[1] += 0; w->at[2] = s->ground; const float e = *a == 'c' ? b : *a == 'b' && a[1] == 'i' ? b + 9 : b - go + .2f;
        if (go < 9 && e > 0) { const float c = cosf(s->car[2] * .0174533f), n = sinf(s->car[2] * .0174533f); w->state = 2; w->climbed = fv_in(e / 1.1f, 0, 1); memcpy(w->car, car, 12); w->y[0] = s->f[0] * c - s->f[1] * n; w->y[1] = s->f[1] * c + s->f[0] * n; w->x[0] = w->y[1]; w->x[1] = -w->y[0]; memcpy(w->half, s->car + 4, 12); w->left = 1 - fv_in((e - 7.1f) / .7f, 0, *a == 'b' && a[1] == 'i' ? 0 : 1); if (e > 7.1f && w->left < 1) w->state = 3; }
    }
    if (!strcmp(a, "column") || !strcmp(a, "steam")) { rsx_column* const c = &f->column[f->columns++]; memset(c, 0, sizeof *c); ft_spot(s, s->at[0], s->at[1], c->at); const int w = *a == 's'; c->kind = w; c->radius = w ? 4.f : 3.6f * (1 - .5f * ft_ss(.9f, 1.8f, t)); c->high = w ? 26 * ft_ss(0, .8f, t) : 70 * ft_ss(-.05f, .22f, t); c->strength = ft_ss(0, .08f, t) * (1 - ft_ss(w ? 2.5f : 1.f, w ? 4.f : 1.8f, t)); c->age = t; c->rgb[0] = w ? 1.f : .6f; c->rgb[1] = 1; c->rgb[2] = w ? 1.f : 1.6f; c->seed = 3; }
    if (!strcmp(a, "coat") || !strcmp(a, "web")) { rsx_coat* const c = &f->coat[f->coats++]; memset(c, 0, sizeof *c); ft_spot(s, s->car[0], s->car[1], c->at); c->at[2] += s->car[3]; const float u = cosf(s->car[2] * .0174533f), n = sinf(s->car[2] * .0174533f); c->y[0] = s->f[0] * u - s->f[1] * n; c->y[1] = s->f[1] * u + s->f[0] * n; c->x[0] = c->y[1]; c->x[1] = -c->y[0]; memcpy(c->half, s->car + 4, 12); c->kind = *a == 'w'; c->much = ft_ss(0, .5f, t) * (1 - ft_ss(1.5f, 2.2f, t)); c->age = t; c->seed = 12; }
    if (!strcmp(a, "whip")) { const float x = fv_in(t / .8f, 0, 1); rsx_strand* const r = ft_line(s, f, 0, -18, 3.4f, 6, 18, 4, 0, 1, 1, x, t, 0, 21); if (r) r->whip = 1, r->glow = 1 - x; }      /* a tight rope tears at 0 and lashes back */
    if (!strcmp(a, "burst")) { rsx_swarm* const w = &f->swarm[f->swarms++]; memset(w, 0, sizeof *w); w->state = 3; w->seed = 9; w->age = 9 + t; w->burst = t + .001f; ft_spot(s, s->car[0], s->car[1], w->car); memcpy(w->at, w->car, 12); w->car[2] += s->car[3]; memcpy(w->half, s->car + 4, 12); w->x[0] = w->y[1] = 1; }
    if (!strcmp(a, "room")) for (int i = 0; i < 8; i++) { five_stage q = *s; q.at[0] += 26.f * (float)(i / 2); q.at[1] += i & 1 ? 16.f : -16.f; five_act(f, "ghost", 1 + .3f * t, &q); five_act(f, "brood", 1.8f + .1f * (float)i, &q); five_act(f, "silk", 1.2f, &q); }      /* 8 of each at once */
    if (!strcmp(a, "frost")) ft_ring(s, f, t, 0, 60, 6, 1.2f, 1, 26, 2, 1.1f, 1.9f, 3.2f, 15);
}
#endif
