// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_quake_params.h: the broken road of rsx_quake.h without the card: how a road breaks (its cracks and its slabs, worked out from numbers, no file), and what the shaders are given for one
 * blow or one crack (rsx_blow, rsx_crack). Also for the bench that draws them without the title (tools/quake). */
#ifndef RSX_QUAKE_PARAMS_H
#define RSX_QUAKE_PARAMS_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* ---- how the road breaks: a few patterns, made once, the same on every PC ----
 * A star (a blow) lies on a square of QK_STAR ft, its middle in the middle. A strip (the road breaker) goes from QK_BACK ft before the first point of the way to 128 - QK_BACK behind it, QK_WIDE ft across.
 * Its picture: how far a place is from the nearest open crack or broken out slab (feet, below 0 inside), how deep it is there, how far from the nearest hair crack. */
enum { QK_STARS = 4 /* the last of them is rubble, stones upon stones, 8 ft wide and without a seam */, QK_BLOWS = 3, QK_STRIPS = 2, QK_KITS = QK_STARS + QK_STRIPS, QK_STAR_PX = 768, QK_STRIP_PX = 2048, QK_STRIP_PY = 352, QK_SLABS = 320, QK_CORNERS = 220000, QK_SLAB_FLOATS = 16 };
#define QK_STAR 44.f
#define QK_LONG 128.f
#define QK_WIDE 22.f
#define QK_BACK 4.f
#define QK_NEAR 2.f       /* R of the picture: -QK_NEAR .. QK_NEAR */
#define QK_DEEP 3.f       /* G: 0 .. QK_DEEP */
#define QK_HAIR 1.f       /* B: 0 .. QK_HAIR */
typedef struct { float at[2], out[2]; float half_, thick, rnd, kind; float tilt, high, twist, late; float area, across, pad[2]; } qk_slab;      /* its middle; the way its low edge lies; half its length that way; how thick; a number of its own 0..1; 0 a slab, 1 a small one further out; how far it tips over, radians; how high it jumps, ft; its turn; how much later than the front it comes, s; ft^2; half its width */
typedef struct { float p[3]; uint32_t k; } qk_corner;      /* feet in the pattern, z = 0 the road; slab * 4 + 0 top, 1 broken side, 2 below */
typedef struct {
    uint32_t* px[QK_KITS]; int w[QK_KITS], h[QK_KITS];      /* 10 bits each */
    qk_slab slab[QK_SLABS]; qk_corner* c; uint32_t slabs, corners, first[QK_KITS], count[QK_KITS] /* corners of each pattern */, slab0[QK_KITS + 1];
    float *sd, *deep, *hair; float x0, y0, s; int W, H; uint32_t r; int kit;
} quake_kit;
typedef struct { float x, y; } qk_v;
typedef struct { qk_v p[48]; float w[48]; int n; } qk_line;
static float qk_rnd(quake_kit* k) { k->r = k->r * 1664525u + 1013904223u; { const uint32_t h = (k->r ^ k->r >> 16) * 2246822519u; return (float)((h ^ h >> 13) >> 8) * (1.f / 16777216.f); } }
static float qk_mid(quake_kit* k, float a) { return (qk_rnd(k) * 2 - 1) * a; }
static float qk_in(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static qk_v qk_mix(qk_v a, qk_v b, float t) { qk_v o; o.x = a.x + (b.x - a.x) * t; o.y = a.y + (b.y - a.y) * t; return o; }
/* one stretch of a crack, wa and wb wide at its ends */
static void qk_cut(quake_kit* k, qk_v a, qk_v b, float wa, float wb)
{
    const float R = QK_NEAR; const int x0 = (int)floorf(((a.x < b.x ? a.x : b.x) - R - k->x0) * k->s), x1 = (int)ceilf(((a.x > b.x ? a.x : b.x) + R - k->x0) * k->s), y0 = (int)floorf(((a.y < b.y ? a.y : b.y) - R - k->y0) * k->s), y1 = (int)ceilf(((a.y > b.y ? a.y : b.y) + R - k->y0) * k->s);
    const float ex = b.x - a.x, ey = b.y - a.y, l2 = ex * ex + ey * ey + 1e-9f; const int hair = wa < .07f && wb < .07f;
    for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < k->H; y++) for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < k->W; x++) {
        const float px = k->x0 + ((float)x + .5f) / k->s - a.x, py = k->y0 + ((float)y + .5f) / k->s - a.y, t = qk_in((px * ex + py * ey) / l2, 0, 1), dx = px - ex * t, dy = py - ey * t, w = (wa + (wb - wa) * t) * .5f, d = sqrtf(dx * dx + dy * dy) - w; const int i = y * k->W + x;
        if (d < k->hair[i]) k->hair[i] = d; if (hair) continue; if (d < k->sd[i]) k->sd[i] = d; { const float g = qk_in(w * 5.0f + .20f, 0, 2.6f) * qk_in(1.2f - d * 2.5f, 0, 1); if (g > k->deep[i]) k->deep[i] = g; }
    }
}
static void qk_cuts(quake_kit* k, const qk_line* l) { for (int i = 0; i + 1 < l->n; i++) qk_cut(k, l->p[i], l->p[i + 1], l->w[i], l->w[i + 1]); }
/* a hole where a slab has broken out */
static void qk_hole(quake_kit* k, const qk_v* p, int n, float deep)
{
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }; for (int i = 0; i < n; i++) { if (p[i].x < lo[0]) lo[0] = p[i].x; if (p[i].x > hi[0]) hi[0] = p[i].x; if (p[i].y < lo[1]) lo[1] = p[i].y; if (p[i].y > hi[1]) hi[1] = p[i].y; }
    const int x0 = (int)floorf((lo[0] - QK_NEAR - k->x0) * k->s), x1 = (int)ceilf((hi[0] + QK_NEAR - k->x0) * k->s), y0 = (int)floorf((lo[1] - QK_NEAR - k->y0) * k->s), y1 = (int)ceilf((hi[1] + QK_NEAR - k->y0) * k->s);
    for (int y = y0 < 0 ? 0 : y0; y <= y1 && y < k->H; y++) for (int x = x0 < 0 ? 0 : x0; x <= x1 && x < k->W; x++) {
        const float X = k->x0 + ((float)x + .5f) / k->s, Y = k->y0 + ((float)y + .5f) / k->s; float d = 1e9f; int in = 0;
        for (int i = 0, j = n - 1; i < n; j = i++) { const float ex = p[j].x - p[i].x, ey = p[j].y - p[i].y, wx = X - p[i].x, wy = Y - p[i].y, t = qk_in((wx * ex + wy * ey) / (ex * ex + ey * ey + 1e-9f), 0, 1), q = (wx - ex * t) * (wx - ex * t) + (wy - ey * t) * (wy - ey * t); if (q < d) d = q; if ((p[i].y > Y) != (p[j].y > Y) && X < (p[j].x - p[i].x) * (Y - p[i].y) / (p[j].y - p[i].y) + p[i].x) in = !in; }
        d = sqrtf(d) * (in ? -1.f : 1.f); const int i = y * k->W + x; if (d < k->sd[i]) k->sd[i] = d; if (d < k->hair[i]) k->hair[i] = d; { const float g = deep * qk_in(1.2f - d * 2.5f, 0, 1); if (g > k->deep[i]) k->deep[i] = g; }
    }
}
static void qk_put(quake_kit* k, float x, float y, float z, uint32_t s, uint32_t kind) { if (k->corners < QK_CORNERS) { qk_corner* const c = &k->c[k->corners++]; c->p[0] = x; c->p[1] = y; c->p[2] = z; c->k = s * 4 + kind; } }
/* One slab out of its outline (any way round): a top that is not quite flat, a broken side in four rows of teeth, a lumpy underside. to: where its low edge lies, seen from its middle. */
static void qk_make_slab(quake_kit* k, const qk_v* in, int n, qk_v to, float thick, float tilt, float high, float kind, float late)
{
    if (k->slabs >= QK_SLABS || n < 3) return; qk_v p[96]; int m = 0; float A = 0; qk_v c = { 0, 0 };
    for (int i = 0, j = n - 1; i < n; j = i++) { const float q = in[j].x * in[i].y - in[i].x * in[j].y; A += q; c.x += (in[j].x + in[i].x) * q; c.y += (in[j].y + in[i].y) * q; } if (fabsf(A) < 1e-3f) return; c.x /= 3 * A; c.y /= 3 * A;
    for (int i = 0; i < n && m < 95; i++) { const qk_v a = A > 0 ? in[i] : in[n - 1 - i], b = A > 0 ? in[(i + 1) % n] : in[(2 * n - 2 - i) % n]; const float l = hypotf(b.x - a.x, b.y - a.y); const int q = l > 1.15f ? (int)(l / .75f) : 1; for (int j = 0; j < q && m < 95; j++) p[m++] = qk_mix(a, b, (float)j / (float)q); }      /* counter-clockwise, a point every .75 ft */
    qk_slab* const s = &k->slab[k->slabs]; const uint32_t me = k->slabs++; memset(s, 0, sizeof *s); { const float l = hypotf(to.x, to.y) + 1e-6f; s->out[0] = to.x / l; s->out[1] = to.y / l; } s->at[0] = c.x; s->at[1] = c.y; s->thick = thick; s->rnd = qk_rnd(k); s->kind = kind; s->tilt = tilt; s->high = high; s->twist = qk_mid(k, .35f); s->late = late; s->area = fabsf(A) * .5f;
    float top[96][3], row[4][96][3]; float r_ = 0;
    for (int i = 0; i < m; i++) {      /* a finger's breadth smaller than its hole; the edge is chipped */
        const float dx = p[i].x - c.x, dy = p[i].y - c.y, l = hypotf(dx, dy) + 1e-6f, f = 1 - (.07f + .10f * qk_rnd(k) * qk_rnd(k)) / l; if (l > r_) r_ = l; top[i][0] = c.x + dx * f; top[i][1] = c.y + dy * f; top[i][2] = 0;
        { const float a = dx * s->out[0] + dy * s->out[1], b = fabsf(dx * s->out[1] - dy * s->out[0]); if (a > s->half_) s->half_ = a; if (b > s->across) s->across = b; }
        for (int j = 0; j < 4; j++) { const float u = (float)(j + 1) / 4, g = f + ((j == 3 ? -.30f : j == 1 ? .02f : -.07f) * thick + qk_mid(k, .13f) * thick) / l; row[j][i][0] = c.x + dx * g; row[j][i][1] = c.y + dy * g; row[j][i][2] = -thick * (u + (j < 3 ? qk_mid(k, .09f) : qk_mid(k, .16f))); }
    }
#define QK_P(v, kind_) qk_put(k, (v)[0], (v)[1], (v)[2], me, kind_)
    float in1[96][3], in2[96][3]; const float mid[3] = { c.x, c.y, .03f }, low[3] = { c.x, c.y, -thick * 1.18f };
    for (int i = 0; i < m; i++) { const float u = .52f + qk_mid(k, .10f), w = .50f + qk_mid(k, .16f); for (int q = 0; q < 2; q++) { in1[i][q] = c.x * (q == 0) + c.y * (q == 1) + (top[i][q] - (q ? c.y : c.x)) * u; in2[i][q] = (q ? c.y : c.x) + (row[3][i][q] - (q ? c.y : c.x)) * w; } in1[i][2] = .02f + qk_mid(k, .02f); in2[i][2] = -thick * (1.16f + qk_mid(k, .22f)); }
    for (int i = 0; i < m; i++) {
        const int j = (i + 1) % m; QK_P(mid, 0); QK_P(in1[i], 0); QK_P(in1[j], 0); QK_P(in1[i], 0); QK_P(top[i], 0); QK_P(top[j], 0); QK_P(in1[i], 0); QK_P(top[j], 0); QK_P(in1[j], 0);
        for (int q = 0; q < 4; q++) { const float* const a = q ? row[q - 1][i] : top[i], *const b = q ? row[q - 1][j] : top[j], *const d = row[q][i], *const e = row[q][j]; QK_P(a, 1); QK_P(d, 1); QK_P(b, 1); QK_P(b, 1); QK_P(d, 1); QK_P(e, 1); }
        QK_P(low, 2); QK_P(in2[j], 2); QK_P(in2[i], 2); QK_P(in2[i], 2); QK_P(row[3][j], 2); QK_P(row[3][i], 2); QK_P(in2[i], 2); QK_P(in2[j], 2); QK_P(row[3][j], 2);
    }
#undef QK_P
}
static qk_v qk_at(const qk_line* l, const float* r, float x) { int i = 0; while (i + 2 < l->n && r[i + 1] < x) i++; return qk_mix(l->p[i], l->p[i + 1], qk_in((x - r[i]) / (r[i + 1] - r[i] + 1e-6f), 0, 1)); }
/* a jagged line from a to b; w wide in the middle */
static void qk_jag(quake_kit* k, qk_line* o, qk_v a, qk_v b, float step, float amp, float w)
{
    const float l = hypotf(b.x - a.x, b.y - a.y); int n = (int)(l / step) + 1; if (n > 46) n = 46; if (n < 2) n = 2; const float nx = -(b.y - a.y) / (l + 1e-6f), ny = (b.x - a.x) / (l + 1e-6f); float off = 0; o->n = n + 1;
    for (int i = 0; i <= n; i++) { const float t = (float)i / (float)n, e = 4 * t * (1 - t); off = off * .45f + qk_mid(k, amp); o->p[i] = qk_mix(a, b, i && i < n ? qk_in(t + qk_mid(k, .22f / (float)n), 0, 1) : t); o->p[i].x += nx * off * (e > .6f ? 1 : e / .6f); o->p[i].y += ny * off * (e > .6f ? 1 : e / .6f); o->w[i] = w * (.55f + .9f * qk_rnd(k)); }
}
/* a crack that sets out from p the way a, l long, thinner and thinner, with twigs */
static void qk_twig(quake_kit* k, qk_v p, float a, float l, float w, int depth)
{
    qk_line o; o.n = 0; const float step = .55f + .25f * qk_rnd(k); float gone = 0, turn = 0; while (gone < l && o.n < 47) { o.p[o.n] = p; o.w[o.n++] = w * powf(1 - gone / l, .8f) + .012f; turn = turn * .3f + qk_mid(k, .75f); const float s = step * (.6f + .8f * qk_rnd(k)); p.x += cosf(a + turn) * s; p.y += sinf(a + turn) * s; gone += s; a += qk_mid(k, .10f); if (depth > 0 && o.n > 1 && qk_rnd(k) < .30f) qk_twig(k, p, a + (qk_rnd(k) < .5f ? -1.f : 1.f) * (.45f + .65f * qk_rnd(k)), (l - gone) * (.35f + .4f * qk_rnd(k)), w * (1 - gone / l) * .6f, depth - 1); }
    if (o.n > 1) qk_cuts(k, &o);
}
static int qk_begin(quake_kit* k, int kit, int w, int h, float x0, float y0, float s, uint32_t seed)
{
    const size_t n = (size_t)w * (size_t)h; k->kit = kit; k->W = k->w[kit] = w; k->H = k->h[kit] = h; k->x0 = x0; k->y0 = y0; k->s = s; k->r = seed; k->first[kit] = k->corners; k->slab0[kit] = k->slabs; k->sd = (float*)malloc(n * 4); k->deep = (float*)malloc(n * 4); k->hair = (float*)malloc(n * 4); if (!k->sd || !k->deep || !k->hair) return 0;
    for (size_t i = 0; i < n; i++) { k->sd[i] = k->hair[i] = 9; k->deep[i] = 0; } return 1;
}
static uint32_t* qk_levels(uint32_t* p, int w, int h, int levels) { uint32_t* a = p; for (int l = 1; l < levels; l++) { uint32_t* const b = a + w * h; const int W = w / 2, H = h / 2; for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) { uint32_t o = 0; for (int c = 0; c < 30; c += 10) { uint32_t s = 2; for (int i = 0; i < 4; i++) s += a[(2 * y + (i >> 1)) * w + 2 * x + (i & 1)] >> c & 1023u; o |= s / 4u << c; } b[y * W + x] = o; } a = b; w = W; h = H; } return p; }
enum { QK_LEVELS = 5 };
static size_t qk_texels(int w, int h) { size_t n = 0; for (int l = 0; l < QK_LEVELS; l++) n += (size_t)(w >> l) * (size_t)(h >> l); return n; }
static int qk_end(quake_kit* k)
{
    const size_t n = (size_t)k->W * (size_t)k->H; uint32_t* const o = (uint32_t*)malloc(qk_texels(k->W, k->H) * 4); if (o) { for (size_t i = 0; i < n; i++) { const uint32_t a = (uint32_t)(qk_in(k->sd[i] / (2 * QK_NEAR) + .5f, 0, 1) * 1023 + .5f), b = (uint32_t)(qk_in(k->deep[i] / QK_DEEP, 0, 1) * 1023 + .5f), c = (uint32_t)(qk_in(k->hair[i] / QK_HAIR * .9f + .1f, 0, 1) * 1023 + .5f); o[i] = a | b << 10 | c << 20 | 3u << 30; } qk_levels(o, k->W, k->H, QK_LEVELS); }
    k->px[k->kit] = o; k->count[k->kit] = k->corners - k->first[k->kit]; k->slab0[k->kit + 1] = k->slabs; free(k->sd); free(k->deep); free(k->hair); k->sd = k->deep = k->hair = NULL; return o != NULL;
}
static int qk_star(quake_kit* k, int kit)
{
    enum { N = 12 }; if (!qk_begin(k, kit, QK_STAR_PX, QK_STAR_PX, -QK_STAR / 2, -QK_STAR / 2, QK_STAR_PX / QK_STAR, 7001u + 977u * (uint32_t)kit)) return 0;
    float th[N + 1], sum = 0, r0[N], r1[N], r2[N], rr[N][48]; qk_line ray[N], arc[3][N]; for (int i = 0; i < N; i++) { th[i] = sum; sum += .55f + .95f * qk_rnd(k); } for (int i = 0; i < N; i++) th[i] = th[i] / sum * 6.2831853f + kit;
    for (int i = 0; i < N; i++) {      /* the rays */
        const float L = 15.5f + 5.8f * qk_rnd(k), w = .38f + .40f * qk_rnd(k); float r = 0, off = 0; r0[i] = 3.3f + qk_mid(k, .7f); r1[i] = 8.6f + qk_mid(k, 1.5f); r2[i] = 12.3f + qk_mid(k, 1.2f); ray[i].n = 0;
        while (r < L && ray[i].n < 47) { const float a = th[i] + off / (r > 3 ? r : 3.f); const int j = ray[i].n++; ray[i].p[j].x = r * cosf(a); ray[i].p[j].y = r * sinf(a); rr[i][j] = r; ray[i].w[j] = w * powf(1 - r / L, .75f) + .015f; off = off * .86f + qk_mid(k, .62f) + (qk_rnd(k) < .12f ? qk_mid(k, 1.1f) : 0); r += .42f + .5f * qk_rnd(k); } rr[i][ray[i].n - 1] = r;
        for (int j = 0; j < 4; j++) { const float q = r1[i] + (L - r1[i]) * (.05f + .8f * qk_rnd(k)); const qk_v p = qk_at(&ray[i], rr[i], q); qk_twig(k, p, th[i] + (qk_rnd(k) < .5f ? -1.f : 1.f) * (.35f + .75f * qk_rnd(k)), 2.5f + 6 * qk_rnd(k), .13f + .15f * qk_rnd(k), 2); }
    }
    const float* const R[3] = { r0, r1, r2 }; for (int q = 0; q < 3; q++) for (int i = 0; i < N; i++) { const int j = (i + 1) % N; qk_v a = qk_at(&ray[i], rr[i], R[q][i]), b = qk_at(&ray[j], rr[j], R[q][j]); qk_jag(k, &arc[q][i], a, b, .62f, .17f + .05f * q, q == 0 ? .3f : q == 1 ? .2f : .10f); const float push = .06f * hypotf(b.x - a.x, b.y - a.y); for (int t = 1; t + 1 < arc[q][i].n; t++) { const float u = (float)t / (float)(arc[q][i].n - 1), l = hypotf(arc[q][i].p[t].x, arc[q][i].p[t].y) + 1e-6f, f = 1 + push * 4 * u * (1 - u) / l; arc[q][i].p[t].x *= f; arc[q][i].p[t].y *= f; } }
    for (int i = 0; i < N; i++) qk_cuts(k, &ray[i]); for (int i = 0; i < N; i++) { qk_cuts(k, &arc[0][i]); qk_cuts(k, &arc[1][i]); if (qk_rnd(k) < .7f) qk_cuts(k, &arc[2][i]); }
    { qk_v pit[600]; int n = 0; for (int i = 0; i < N; i++) for (int t = 0; t + 1 < arc[0][i].n && n < 600; t++) pit[n++] = arc[0][i].p[t]; qk_hole(k, pit, n, 1.7f); }
    for (int q = 0; q < 2; q++) for (int i = 0; i < N; i++) {      /* the slabs between them: all of the inner ring breaks out, of the outer some */
        const int j = (i + 1) % N; if (q && qk_rnd(k) > .42f) continue; qk_v c[200]; int n = 0; const float *const a = R[q], *const b = R[q + 1];
        for (int t = 0; t + 1 < arc[q + 1][i].n; t++) c[n++] = arc[q + 1][i].p[t]; c[n++] = qk_at(&ray[j], rr[j], b[j]); for (int t = ray[j].n - 1; t >= 0; t--) if (rr[j][t] < b[j] - .2f && rr[j][t] > a[j] + .2f) c[n++] = ray[j].p[t];
        for (int t = arc[q][i].n - 1; t > 0; t--) c[n++] = arc[q][i].p[t]; c[n++] = qk_at(&ray[i], rr[i], a[i]); for (int t = 0; t < ray[i].n; t++) if (rr[i][t] > a[i] + .2f && rr[i][t] < b[i] - .2f) c[n++] = ray[i].p[t];
        qk_v m = { 0, 0 }; for (int t = 0; t < n; t++) { m.x += c[t].x / n; m.y += c[t].y / n; } const float l = hypotf(m.x, m.y) + 1e-6f; const int over = q || qk_rnd(k) < .62f;      /* the inner edge is thrown up, or it is beaten down and the outer one stands up */
        const float a_ = qk_mid(k, .5f), ca = cosf(a_), sa = sinf(a_); qk_v to = { m.x / l * (over ? 1 : -1), m.y / l * (over ? 1 : -1) }; { const qk_v u = to; to.x = u.x * ca - u.y * sa; to.y = u.x * sa + u.y * ca; }
        qk_hole(k, c, n, q ? .8f : 1.45f); qk_make_slab(k, c, n, to, q ? .62f + .20f * qk_rnd(k) : .85f + .40f * qk_rnd(k), q ? .16f + .22f * qk_rnd(k) : over ? .62f + .50f * qk_rnd(k) : .42f + .3f * qk_rnd(k), q ? .8f + qk_rnd(k) : 2.2f + 2.4f * qk_rnd(k), (float)q, q ? .05f : .02f * qk_rnd(k));
    }
    return qk_end(k);
}
static int qk_strip(quake_kit* k, int kit)
{
    if (!qk_begin(k, kit, QK_STRIP_PX, QK_STRIP_PY, -QK_BACK, -QK_WIDE / 2, QK_STRIP_PX / QK_LONG, 90001u + 7331u * (uint32_t)(kit - QK_STARS + QK_BLOWS))) return 0; const float end = QK_LONG - QK_BACK - 3;
    /* the crack itself: a zigzag, its two edges each with teeth of their own */
    enum { M = 120 }; qk_v mid[M], edge[2][M]; float wide[M]; int n = 0; float x = -2.5f, side = qk_rnd(k) < .5f ? -1.f : 1.f, y = 0, goal = 0, from = x, next = x; { float y0 = 0; while (x < end && n < M - 1) { if (x >= next) { y0 = goal; from = next; side = qk_rnd(k) < .8f ? -side : side; goal = side * (.35f + 1.25f * qk_rnd(k)); next = from + 3 + 4.2f * qk_rnd(k); } y = y0 + (goal - y0) * qk_in((x - from) / (next - from), 0, 1) + qk_mid(k, .16f); mid[n].x = x; mid[n].y = y; wide[n] = (1.15f + 1.15f * qk_rnd(k)) * qk_in((x + 3.0f) / 4, .1f, 1) * qk_in((end + 1 - x) / 9, .06f, 1); n++; x += .75f + .7f * qk_rnd(k); } }
    for (int i = 0; i < n; i++) for (int s = 0; s < 2; s++) { edge[s][i] = mid[i]; edge[s][i].y += (s ? 1.f : -1.f) * wide[i] * .5f + qk_mid(k, .10f); }
    for (int i = 0; i + 1 < n; i++) qk_cut(k, mid[i], mid[i + 1], wide[i], wide[i + 1]);
    for (int s = 0; s < 2; s++) {
        const float S = s ? 1.f : -1.f; enum { T = 40 }; int at[T], nt = 0; qk_line cut[T], rim[T]; float out[T];
        for (int i = 1 + (int)(3 * qk_rnd(k)); i < n - 2 && nt < T;) { at[nt] = i; out[nt] = 5.2f + 2.1f * qk_rnd(k); nt++; const float to_ = mid[i].x + 3.9f + 3.6f * qk_rnd(k); while (i < n - 2 && mid[i].x < to_) i++; }
        for (int q = 0; q < nt; q++) {      /* the side cracks, a little forward, and on beyond the slabs */
            const qk_v a = edge[s][at[q]]; const float grow = qk_in((end - a.x) / 12, .35f, 1), lean = .15f + .75f * qk_rnd(k); out[q] *= grow < .6f ? .6f : 1; const qk_v b = { a.x + (out[q] - fabsf(a.y)) * lean, S * out[q] }; qk_jag(k, &cut[q], a, b, .62f, .15f, .22f); for (int i = 0; i < cut[q].n; i++) cut[q].w[i] = (.42f - .26f * (float)i / (float)cut[q].n) * (.7f + .6f * qk_rnd(k)); qk_cuts(k, &cut[q]);
            qk_twig(k, b, S * (.75f + .7f * qk_rnd(k)), 2.0f + 3.4f * qk_rnd(k), .24f, 2); if (qk_rnd(k) < .6f) qk_twig(k, cut[q].p[cut[q].n / 2], S * (1.2f + 1.5f * qk_rnd(k)), 1.5f + 2.5f * qk_rnd(k), .08f, 0);
        }
        for (int q = 0; q + 1 < nt; q++) {
            qk_jag(k, &rim[q], cut[q].p[cut[q].n - 1], cut[q + 1].p[cut[q + 1].n - 1], .66f, .22f, .13f); qk_cuts(k, &rim[q]); if (qk_rnd(k) < .10f) continue;
            qk_v c[200]; int m = 0; for (int i = at[q]; i < at[q + 1]; i++) c[m++] = edge[s][i]; for (int i = 0; i < cut[q + 1].n; i++) c[m++] = cut[q + 1].p[i]; for (int i = rim[q].n - 2; i > 0; i--) c[m++] = rim[q].p[i]; for (int i = cut[q].n - 1; i > 0; i--) c[m++] = cut[q].p[i];
            const float big = qk_rnd(k); int parts = 1; qk_line split; int ia = cut[q].n / 2, ib = cut[q + 1].n / 2; if (big < .42f && cut[q].n > 5 && cut[q + 1].n > 5) { parts = 2; qk_jag(k, &split, cut[q].p[ia], cut[q + 1].p[ib], .62f, .16f, .18f); qk_cuts(k, &split); }
            for (int h = 0; h < parts; h++) {
                qk_v d[200]; int e = 0; if (parts == 1) { memcpy(d, c, sizeof(qk_v) * (size_t)m); e = m; }
                else if (h == 0) { for (int i = at[q]; i < at[q + 1]; i++) d[e++] = edge[s][i]; for (int i = 0; i <= ib; i++) d[e++] = cut[q + 1].p[i]; for (int i = split.n - 2; i > 0; i--) d[e++] = split.p[i]; for (int i = ia; i > 0; i--) d[e++] = cut[q].p[i]; }
                else { for (int i = 0; i < split.n; i++) d[e++] = split.p[i]; for (int i = ib + 1; i < cut[q + 1].n; i++) d[e++] = cut[q + 1].p[i]; for (int i = rim[q].n - 2; i > 0; i--) d[e++] = rim[q].p[i]; for (int i = cut[q].n - 1; i > ia; i--) d[e++] = cut[q].p[i]; if (qk_rnd(k) < .3f) continue; }
                const float a_ = qk_mid(k, h ? .5f : .95f); qk_v to = { sinf(a_), S * cosf(a_) }; const float grow = qk_in((end + 2 - d[0].x) / 14, .35f, 1);      /* the edge at the crack bursts up, it lies on its outer one, more or less */
                qk_hole(k, d, e, h ? .8f : 1.35f); qk_make_slab(k, d, e, to, (h ? .70f : .98f) + .42f * qk_rnd(k), (h ? .14f + .26f * qk_rnd(k) : .52f + .62f * qk_rnd(k)) * grow, (h ? .8f + qk_rnd(k) : 2.4f + 2.6f * qk_rnd(k)) * grow, (float)h, h ? .06f + .05f * qk_rnd(k) : .05f * qk_rnd(k));
            }
        }
    }
    return qk_end(k);
}
/* Rubble: stones with flat faces, big ones and small ones between them, in earth. Red: how high, 0 .. 1 ft; green: 0 earth, else how pale the stone is; blue: grain. */
static float qk_lattice(int x, int y, int n, uint32_t s) { x &= n - 1; y &= n - 1; { uint32_t h = ((uint32_t)x * 374761393u + (uint32_t)y * 668265263u) ^ s * 2246822519u; h = (h ^ h >> 13) * 1274126177u; return (float)((h ^ h >> 16) & 65535u) * (1.f / 65535.f); } }
static int qk_rubble(quake_kit* k, int kit)
{
    enum { P = QK_STAR_PX }; if (!qk_begin(k, kit, P, P, 0, 0, 1, 5113u)) return 0; float *const h = k->sd, *const t = k->deep, *const g = k->hair; const float ft = P / 8.f;
    for (int y = 0; y < P; y++) for (int x = 0; x < P; x++) { float v[2] = { 0, 0 }; for (int o = 0; o < 5; o++) { const int n = o < 4 ? 8 << o : 256; const float u = (float)x * (float)n / P, w = (float)y * (float)n / P; const int i = (int)u, j = (int)w; float a = u - (float)i, b = w - (float)j; a = a * a * (3 - 2 * a); b = b * b * (3 - 2 * b); { const float p = qk_lattice(i, j, n, 7u + (uint32_t)o), q = qk_lattice(i + 1, j, n, 7u + (uint32_t)o), r = qk_lattice(i, j + 1, n, 7u + (uint32_t)o), s = qk_lattice(i + 1, j + 1, n, 7u + (uint32_t)o), e = (p + (q - p) * a) * (1 - b) + (r + (s - r) * a) * b; v[0] += (e - .5f) / (float)(1 << (o < 4 ? o : 3)); if (o > 1) v[1] += (e - .5f) * .6f; } } h[y * P + x] = .20f + .15f * v[0]; t[y * P + x] = 0; g[y * P + x] = qk_in(.5f + v[1], 0, 1); }
    static const struct { int n; float a, b, up; } S[4] = { { 15, .42f, .86f, .46f }, { 170, .16f, .34f, .62f }, { 1500, .066f, .15f, .80f }, { 8000, .026f, .062f, 1.0f } };      /* how many, how big (ft, half across), how far they stand out */
    for (int q = 0; q < 4; q++) for (int c = 0; c < S[q].n; c++) {
        const float u = qk_rnd(k), r = S[q].a + (S[q].b - S[q].a) * u * u, X = qk_rnd(k) * P, Y = qk_rnd(k) * P, turn = qk_rnd(k) * 6.2831853f, pale = .22f + .78f * qk_rnd(k), high = .20f + r * S[q].up * (.75f + .5f * qk_rnd(k)); const int n = 5 + (int)(3.99f * qk_rnd(k)), R = (int)(r * 1.25f * ft) + 2; float E[9][4], T[3][2]; for (int i = 0; i < n; i++) { const float a = turn + ((float)i + qk_mid(k, .32f)) / (float)n * 6.2831853f; E[i][0] = cosf(a); E[i][1] = sinf(a); E[i][2] = r * (.70f + .42f * qk_rnd(k)); E[i][3] = .8f + 2.6f * qk_rnd(k); } for (int i = 0; i < 3; i++) { T[i][0] = qk_mid(k, .55f); T[i][1] = qk_mid(k, .55f); }
        for (int j = -R; j <= R; j++) for (int i = -R; i <= R; i++) { const float x = (float)i / ft, y = (float)j / ft; float z = high; for (int e = 0; e < 3; e++) { const float v = high + .06f * r * (float)e + T[e][0] * x + T[e][1] * y; if (v < z) z = v; } for (int e = 0; e < n; e++) { const float v = (E[e][2] - E[e][0] * x - E[e][1] * y) * E[e][3] + .10f; if (v < z) z = v; } { const int xx = (((int)X + i) % P + P) % P, yy = (((int)Y + j) % P + P) % P, o = yy * P + xx; if (z > h[o]) { h[o] = z; t[o] = pale; } } }
    }
    uint32_t* const o = (uint32_t*)malloc(qk_texels(P, P) * 4); if (o) { for (size_t i = 0; i < (size_t)P * P; i++) o[i] = (uint32_t)(qk_in(h[i], 0, 1) * 1023 + .5f) | (uint32_t)(qk_in(t[i], 0, 1) * 1023 + .5f) << 10 | (uint32_t)(g[i] * 1023 + .5f) << 20 | 3u << 30; qk_levels(o, P, P, QK_LEVELS); }
    k->px[kit] = o; k->count[kit] = 0; k->slab0[kit + 1] = k->slabs; free(k->sd); free(k->deep); free(k->hair); k->sd = k->deep = k->hair = NULL; return o != NULL;
}
static void quake_kit_free(quake_kit* k) { for (int i = 0; i < QK_KITS; i++) free(k->px[i]); free(k->c); memset(k, 0, sizeof *k); }
static int quake_kit_make(quake_kit* k) { memset(k, 0, sizeof *k); k->c = (qk_corner*)malloc(sizeof(qk_corner) * QK_CORNERS); int ok = k->c != NULL; for (int i = 0; i < QK_KITS && ok; i++) ok = i < QK_BLOWS ? qk_star(k, i) : i < QK_STARS ? qk_rubble(k, i) : qk_strip(k, i); if (!ok) quake_kit_free(k); return ok; }

/* ---- what the shaders of rsx_quake.hlsl are given: its cbuffer S ---- */
enum { QUAKE_WAY = 17, QUAKE_STONES = 230, QUAKE_SPARKS = 190 };
#define QUAKE_STEP 7.5f
typedef struct {
    float eye[4], r0[4], rx[4], ry[4], pic[4], part[4], view[4], vp[16], sun[4], sunc[4], up[4], dn[4];      /* as the storm's (rsx_storm_params.h) */
    float what[4];          /* 0 a blow, 1 a crack; which pattern; its own number 0..1; seconds since it began */
    float more[4];          /* how large the pattern lies in the world, across and (a blow) along; strength; how far the crack has torn, ft; which ground: 0 road, 1 earth, 2 sand, 3 grass, 4 stone */
    float life[4];          /* 0..1 how far the slabs have sunk back; 1..0 how much of the cracks is still to be seen; how much of the sun is kept away from a blow; seconds a blow's flash is old */
    float at[4], ax[4], ay[4], az[4];      /* a blow: its middle and the pattern's own axes in the world */
    float way[QUAKE_WAY][4];/* the crack's way over the ground; w: seconds since the front was there, below 0: not yet */
    float side[QUAKE_WAY][4], top[QUAKE_WAY][4];      /* across it, to the left; w: how much of the sun is kept away there; up from the ground */
    float sh[3][4];         /* the world in its picture from the sun: across 0..1, down 0..1, how far 0..1 */
    float tile[4];          /* where that lies in the picture of all of them: x0 y0 w h, 0..1; w 0 = none */
    float disp[4];          /* what a light of its own is multiplied with so that it looks the same under every sky; w: that of the exposure alone */
    float fresh[4];         /* the column of its ground's colour in the picture of these; how much of what is seen now goes into it; its pattern's first corner; a blow: how far its pattern is turned from the way he looks, radians */
    float bo[4], bx[4], by[4], bz[4];      /* a box round its dust: the middle, three axes; w: half its length that way; bo w: 0 = there is none any more */
} quake_params;

typedef struct { uint32_t seed; int used; float age, reach, when[QUAKE_WAY]; } crack_past;      /* when: its age as the front was at each point; below 0: not there yet */
static float quake_number(uint32_t seed) { uint32_t h = seed * 2654435761u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; return (float)(h >> 8) / 16777216.f; }
static void quake_unit(float* v) { const float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (l > 1e-5f) { v[0] /= l; v[1] /= l; v[2] /= l; } else { v[0] = v[1] = 0; v[2] = 1; } }
static void quake_cross(const float* a, const float* b, float* o) { const float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0]; o[0] = x; o[1] = y; o[2] = z; }
#define QUAKE_SPEED 120.f
static void crack_follow(crack_past* m, const rsx_crack* c)      /* once in each of the title's frames: remembers when the front was where */
{
    if (!m->used || m->seed != c->seed || c->age < m->age - .05f || c->reach < m->reach - 1) { memset(m, 0, sizeof *m); m->used = 1; m->seed = c->seed; for (int i = 0; i < QUAKE_WAY; i++) m->when[i] = (float)i * QUAKE_STEP <= c->reach ? c->age - (c->reach - (float)i * QUAKE_STEP) / QUAKE_SPEED : -1; }      /* seen for the first time: as if it had come here with its usual speed */
    else for (int i = 0; i < QUAKE_WAY; i++) { const float s = (float)i * QUAKE_STEP; if (m->when[i] < 0 && s <= c->reach) { const float d = c->reach - m->reach; m->when[i] = m->age + (c->age - m->age) * (d > 1e-4f ? qk_in((s - m->reach) / d, 0, 1) : 1); if (m->when[i] < 0) m->when[i] = 0; } }
    m->age = c->age; m->reach = c->reach;
}
static void quake_blow(quake_params* p, const rsx_blow* b, float over)      /* over: seconds since another one struck the same place, below 0: none has */
{
    const float n = quake_number(b->seed), k = qk_in(b->strength, .1f, 1.2f); p->what[0] = 0; p->what[1] = (float)((int)(n * 3 * QK_BLOWS) % QK_BLOWS); p->what[2] = n; p->what[3] = b->age; p->more[0] = p->more[1] = .42f + .58f * k; p->more[2] = k; p->more[3] = (float)b->ground;
    p->life[0] = qk_in((b->age - 5.0f) / 1.6f, 0, 1); p->life[1] = 1 - qk_in((b->age - 9.5f) / 4.5f, 0, 1); p->life[2] = qk_in(b->shade, 0, 1); p->life[3] = b->age;
    if (over >= 0) { const float s = qk_in(over / .10f, 0, 1), t = 1 - qk_in((over - .05f) / .35f, 0, 1); if (s > p->life[0]) p->life[0] = s; if (t < p->life[1]) p->life[1] = t; }      /* what stood there is smashed; the new star takes its place under its own dust */
    memcpy(p->at, b->at, 12); memcpy(p->az, b->up, 12); quake_unit(p->az); { const float a = n * 41.f, c = cosf(a), s = sinf(a); p->fresh[3] = a; float x[3] = { b->way[0], b->way[1], b->way[2] }, y[3]; if (fabsf(x[0]) + fabsf(x[1]) + fabsf(x[2]) < 1e-3f) x[1] = 1; quake_cross(p->az, x, y); quake_unit(y); quake_cross(y, p->az, x); quake_unit(x); for (int i = 0; i < 3; i++) { p->ax[i] = x[i] * c + y[i] * s; p->ay[i] = y[i] * c - x[i] * s; } }
}
/* Seconds since a newer one of these blows struck where b did; -1: none. */
static float quake_over(const rsx_blow* b, const rsx_blow* all, int n)
{
    float o = -1; for (int i = 0; i < n; i++) { const rsx_blow* const a = &all[i]; const float x = a->at[0] - b->at[0], y = a->at[1] - b->at[1], z = a->at[2] - b->at[2]; if (a->age < 0 || a->age >= b->age || (a->age == b->age && a->seed == b->seed) || a->strength < .7f * b->strength || x * x + y * y + z * z > 13 * 13) continue; if (a->age > o) o = a->age; } return o;
}
static void quake_crack(quake_params* p, const rsx_crack* c, const crack_past* m)
{
    const float n = quake_number(c->seed); p->what[0] = 1; p->what[1] = (float)((int)(n * 3 * QK_STRIPS) % QK_STRIPS); p->what[2] = n; p->what[3] = c->age; p->more[0] = 1; p->more[1] = qk_in(c->width / 12.5f, .4f, 1.4f); p->more[2] = c->reach; p->more[3] = (float)c->ground;
    p->life[0] = qk_in(c->gone, 0, 1); p->life[1] = 1 - qk_in(c->gone > 1 ? c->gone - 1 : c->gone < 1 ? 0 : (c->age - 12.5f) / 4.3f, 0, 1) /* who says no more than "sunk" gets it faded until second 17 */; p->life[3] = 99; memcpy(p->at, c->path[0], 12); p->az[2] = 1;
    for (int i = 0; i < QUAKE_WAY; i++) {
        const float *const a = c->path[i ? i - 1 : 0], *const b = c->path[i + 1 < QUAKE_WAY ? i + 1 : i]; float t[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, u[3] = { c->up[i][0], c->up[i][1], c->up[i][2] }, s[3]; quake_unit(u); quake_unit(t); quake_cross(u, t, s); quake_unit(s); quake_cross(t, s, u); quake_unit(u); if (u[2] < 0) { for (int q = 0; q < 3; q++) u[q] = -u[q], s[q] = -s[q]; }
        memcpy(p->way[i], c->path[i], 12); p->way[i][3] = m->when[i] >= 0 ? c->age - m->when[i] : (c->reach - (float)i * QUAKE_STEP) / QUAKE_SPEED - 1e-3f; memcpy(p->side[i], s, 12); p->side[i][3] = qk_in(c->shade[i], 0, 1); memcpy(p->top[i], u, 12); }
}
/* The picture from the sun: a box round all of it, as the light sees it, as tight as it can be. */
static void quake_sun(quake_params* p)
{
    float z[3] = { p->sun[0], p->sun[1], p->sun[2] }, x[3], y[3], lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }; const int crack = p->what[0] > .5f; { float s = 0; if (crack) { for (int i = 0; i < QUAKE_WAY; i++) s += p->side[i][3] / QUAKE_WAY; } else s = p->life[2]; p->pic[3] = p->sun[3] * (1 - s) < .15f ? 1.f : 0.f; if (p->pic[3] > 0) { z[0] = .22f; z[1] = .12f; z[2] = 1; } }      /* at night, or in a house's shade: what stands there keeps the sky away from the ground */
    quake_unit(z); if (crack) for (int i = 0; i < 3; i++) x[i] = p->way[QUAKE_WAY - 1][i] - p->way[0][i]; else memcpy(x, p->ax, 12);
    quake_cross(z, x, y); if (y[0] * y[0] + y[1] * y[1] + y[2] * y[2] < 1e-4f) { x[0] = 1; x[1] = x[2] = 0; quake_cross(z, x, y); } quake_unit(y); quake_cross(y, z, x); quake_unit(x);
    for (int i = 0; i < (crack ? QUAKE_WAY : 1); i++) for (int j = 0; j < 8; j++) {
        float q[3]; const float s = j & 1 ? 1.f : -1.f, h = j & 2 ? 9.f : -3.f, a = j & 4 ? 1.f : -1.f; for (int k = 0; k < 3; k++) q[k] = crack ? p->way[i][k] + p->side[i][k] * s * 11 * p->more[1] + p->top[i][k] * h + (p->way[QUAKE_WAY - 1][k] - p->way[0][k]) * (i == 0 ? -.03f : i == QUAKE_WAY - 1 ? .03f : 0) : p->at[k] + (p->ax[k] * s + p->ay[k] * a) * 22 * p->more[0] + p->az[k] * h * p->more[0];
        const float v[3] = { q[0] * x[0] + q[1] * x[1] + q[2] * x[2], q[0] * y[0] + q[1] * y[1] + q[2] * y[2], q[0] * z[0] + q[1] * z[1] + q[2] * z[2] }; for (int k = 0; k < 3; k++) { if (v[k] < lo[k]) lo[k] = v[k]; if (v[k] > hi[k]) hi[k] = v[k]; } }
    const float* const ax[3] = { x, y, z }; for (int k = 0; k < 3; k++) { lo[k] -= .5f; hi[k] += .5f; const float f = (k == 2 ? -1.f : 1.f) / (hi[k] - lo[k]); for (int i = 0; i < 3; i++) p->sh[k][i] = ax[k][i] * f; p->sh[k][3] = k == 2 ? hi[k] / (hi[k] - lo[k]) : -lo[k] / (hi[k] - lo[k]); }      /* the depth: 0 near the sun */
}
/* The title multiplies its picture with an exposure, bends it into a curve and tints it, another way on every map (as skull_disp). */
static void quake_disp(float out[4], float expo, const float tint[3]) { const float l = .2126f * tint[0] + .7152f * tint[1] + .0722f * tint[2], e = powf(qk_in(expo, .05f, 50), -.88f); for (int i = 0; i < 3; i++) out[i] = e * (l > .01f && tint[i] > .01f ? qk_in(powf(tint[i] / l, -.65f), .5f, 2) : 1); out[3] = e; }
/* The box its dust fills now, as dust() of the shaders has it. */
#define QUAKE_DUST 3.8f
static void quake_dust(quake_params* p)
{
    float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }, x[3], y[3], z[3]; const float* o = p->at; int any = 0;
    if (p->what[0] < .5f) {
        const float a = p->what[3], K = p->more[0]; memcpy(x, p->ax, 12); memcpy(y, p->ay, 12); memcpy(z, p->az, 12); any = a >= 0 && a < QUAKE_DUST; const float r = K * (4 + 28 * (1 - expf(-2.6f * a))) + 1.5f * (2.0f + 4.2f * (1 - expf(-2.2f * a))) + .5f, h = 1.75f * K * (2.6f + 4.6f * (1 - expf(-2.4f * a))) + .5f, H = K * p->more[2] * 12 * (1 - expf(-5.5f * a)) * 1.45f + 1;
        lo[0] = lo[1] = -r; hi[0] = hi[1] = r; lo[2] = -1.5f; hi[2] = h > H ? h : H;
    } else {
        o = p->way[0]; for (int i = 0; i < 3; i++) { x[i] = p->way[QUAKE_WAY - 1][i] - p->way[0][i]; z[i] = p->top[8][i]; } quake_unit(x); quake_cross(z, x, y); quake_unit(y); quake_cross(x, y, z);
        for (int i = 0; i < QUAKE_WAY; i++) { const float a = p->way[i][3], b = i ? p->way[i - 1][3] : a, c = i + 1 < QUAKE_WAY ? p->way[i + 1][3] : a; if ((a < 0 && b < 0) || (a > QUAKE_DUST && c > QUAKE_DUST)) continue; any = 1; for (int j = 0; j < 4; j++) { float q[3]; const float s = (j & 1 ? 14.f : -14.f) * p->more[1], h = j & 2 ? 19.f : -1.5f; for (int k = 0; k < 3; k++) q[k] = p->way[i][k] + p->side[i][k] * s + p->top[i][k] * h - o[k]; const float v[3] = { q[0] * x[0] + q[1] * x[1] + q[2] * x[2], q[0] * y[0] + q[1] * y[1] + q[2] * y[2], q[0] * z[0] + q[1] * z[1] + q[2] * z[2] }; for (int k = 0; k < 3; k++) { if (v[k] < lo[k]) lo[k] = v[k]; if (v[k] > hi[k]) hi[k] = v[k]; } } }
        lo[0] -= 4; hi[0] += 4;
    }
    const float* const ax[3] = { x, y, z }; float* const out[3] = { p->bx, p->by, p->bz }; memcpy(p->bo, o, 12); p->bo[3] = any ? 1.f : 0.f; if (!any) return;
    for (int k = 0; k < 3; k++) { for (int i = 0; i < 3; i++) { out[k][i] = ax[k][i]; p->bo[i] += ax[k][i] * (lo[k] + hi[k]) * .5f; } out[k][3] = (hi[k] - lo[k]) * .5f; }
}
/* The part of a view (x0 y0 x1 y1, pixels of the scene) that a box of the world covers, added to o: its middle c, three half edges. Cut off a foot before the eye. */
static void quake_box(const quake_params* p, const float c[3], const float x[3], const float y[3], const float z[3], float o[4])
{
    float q[8][4]; for (int i = 0; i < 8; i++) { float v[3]; for (int k = 0; k < 3; k++) v[k] = c[k] + (i & 1 ? x[k] : -x[k]) + (i & 2 ? y[k] : -y[k]) + (i & 4 ? z[k] : -z[k]); for (int k = 0; k < 4; k++) q[i][k] = v[0] * p->vp[k] + v[1] * p->vp[4 + k] + v[2] * p->vp[8 + k] + p->vp[12 + k]; }
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f }; const float N = 1; for (int i = 0; i < 8; i++) for (int b = 1; b < 8; b *= 2) {
        if (i & b) continue; const float *const s = q[i], *const t = q[i | b]; float u = 0, w = 1; if (s[3] < N && t[3] < N) continue; if (s[3] < N) u = (N - s[3]) / (t[3] - s[3]); if (t[3] < N) w = (N - s[3]) / (t[3] - s[3]);
        for (int e = 0; e < 2; e++) { const float f = e ? w : u, W = s[3] + (t[3] - s[3]) * f, g[2] = { p->view[0] + ((s[0] + (t[0] - s[0]) * f) / W * .5f + .5f) * (p->view[2] - p->view[0]), p->view[1] + (.5f - (s[1] + (t[1] - s[1]) * f) / W * .5f) * (p->view[3] - p->view[1]) }; for (int k = 0; k < 2; k++) { if (g[k] < lo[k]) lo[k] = g[k]; if (g[k] > hi[k]) hi[k] = g[k]; } } }
    float r[4]; for (int k = 0; k < 2; k++) { r[k] = lo[k] - 4 > p->view[k] ? floorf(lo[k] - 4) : p->view[k]; r[2 + k] = hi[k] + 4 < p->view[2 + k] ? ceilf(hi[k] + 4) : p->view[2 + k]; } if (!(r[2] > r[0] && r[3] > r[1])) return;
    if (o[2] <= o[0]) memcpy(o, r, 16); else for (int k = 0; k < 2; k++) { if (r[k] < o[k]) o[k] = r[k]; if (r[2 + k] > o[2 + k]) o[2 + k] = r[2 + k]; }
}
typedef struct { float ground[4], dust[4], any[4]; int sparks; float far_; } quake_parts;      /* where in the view its cracks, slabs and their shadows are; where its dust; where anything of it */
static void quake_where(const quake_params* p, quake_parts* o)
{
    memset(o, 0, sizeof *o); const int crack = p->what[0] > .5f; const float down = p->sun[2] > .12f ? 6.f / p->sun[2] : 50.f; float off[3], half_[3]; for (int k = 0; k < 3; k++) { off[k] = k < 2 && p->pic[3] < .5f && p->sun[3] > .02f ? -p->sun[k] * down * .5f : 0; half_[k] = fabsf(off[k]); }      /* the shadows: as far as something 6 ft high throws them */
    if (!crack && p->life[3] < .5f) memcpy(o->ground, p->view, 16);
    else if (!crack) { const float R = 22 * p->more[0], c[3] = { p->at[0] + off[0], p->at[1] + off[1], p->at[2] }, x[3] = { R + half_[0], 0, 0 }, y[3] = { 0, R + half_[1], 0 }, z[3] = { 0, 0, 3 + R * .35f }; quake_box(p, c, x, y, z, o->ground); }
    else for (int i = 0; i + 1 < QUAKE_WAY; i++) { if (p->way[i][3] < 0) break; float c[3], x[3]; for (int k = 0; k < 3; k++) { c[k] = (p->way[i][k] + p->way[i + 1][k]) * .5f + off[k]; x[k] = fabsf(p->way[i + 1][k] - p->way[i][k]) * .5f + 1.5f + fabsf(p->side[i][k]) * 11 * p->more[1] + half_[k]; } const float a[3] = { x[0], 0, 0 }, b[3] = { 0, x[1], 0 }, d[3] = { 0, 0, x[2] + 1.5f }; quake_box(p, c, a, b, d, o->ground); }
    if (p->bo[3] > 0) { float x[3], y[3], z[3]; for (int k = 0; k < 3; k++) { x[k] = p->bx[k] * p->bx[3]; y[k] = p->by[k] * p->by[3]; z[k] = p->bz[k] * p->bz[3]; } quake_box(p, p->bo, x, y, z, o->dust); }
    { const float *const a = p->way[0], *const b = p->way[QUAKE_WAY - 1], R = crack ? 26.f : 34.f; float c[3], x[3], y[3], z[3] = { 0, 0, R * .6f }; for (int k = 0; k < 3; k++) { c[k] = (crack ? (a[k] + b[k]) * .5f : p->at[k]) + (k == 2 ? R * .4f : 0); x[k] = crack && k < 2 ? (b[k] - a[k]) * .55f : k == 0 ? R : 0; } if (crack) z[2] += fabsf(b[2] - a[2]) * .5f + 8; const float l = hypotf(x[0], x[1]) + 1e-3f; y[0] = -x[1] / l * R; y[1] = x[0] / l * R; y[2] = 0; if (p->life[1] > 0) quake_box(p, c, x, y, z, o->any); }
    o->sparks = !crack && p->what[3] < 2; for (int i = 0; i < 3; i++) { const float d = (crack ? p->way[8][i] : p->at[i]) - p->eye[i]; o->far_ += d * d; }
}
static void quake_join(float a[4], const float b[4]) { if (b[2] <= b[0]) return; if (a[2] <= a[0]) { memcpy(a, b, 16); return; } for (int k = 0; k < 2; k++) { if (b[k] < a[k]) a[k] = b[k]; if (b[2 + k] > a[2 + k]) a[2 + k] = b[2 + k]; } }
static float quake_area(const float r[4]) { return r[2] > r[0] ? (r[2] - r[0]) * (r[3] - r[1]) : 0; }
/* How many pixels of the scene, across and down, one of the small picture stands for: 2, more where dust fills the view. */
static float quake_grain(const quake_parts* w, int n) { float a = 0, k = 2; for (int i = 0; i < n; i++) a += quake_area(w[i].dust); while (k < 4 && a > 260000 * k * k) k += .5f; return k; }
#endif
