// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_upscale_motion.c: see rsx_upscale_motion.h. */
#include "rsx_upscale_motion.h"
#include <immintrin.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---- matrices, in 64 bit: 25000 feet away and a tenth of a pixel are both in them ---- */
int upm_inverse(double o[4][4], const double a[4][4])
{
    double w[4][8];
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) { w[i][j] = a[i][j]; w[i][4 + j] = i == j; }
    for (int c = 0; c < 4; c++) {
        int p = c; for (int r = c + 1; r < 4; r++) if (fabs(w[r][c]) > fabs(w[p][c])) p = r;
        if (!(fabs(w[p][c]) > 1e-30)) return 0;
        if (p != c) for (int k = 0; k < 8; k++) { const double t = w[c][k]; w[c][k] = w[p][k]; w[p][k] = t; }
        const double d = 1.0 / w[c][c]; for (int k = 0; k < 8; k++) w[c][k] *= d;
        for (int r = 0; r < 4; r++) if (r != c) { const double f = w[r][c]; for (int k = 0; k < 8; k++) w[r][k] -= f * w[c][k]; }
    }
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) o[i][j] = w[i][4 + j];
    return 1;
}
void upm_mul(double o[4][4], const double a[4][4], const double b[4][4])
{
    double t[4][4];
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) t[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + a[i][3] * b[3][j];
    memcpy(o, t, sizeof t);
}
static const double g_one[4][4] = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } };

/* ---- the title's view table: four of them in turn, written at the end of its work on a frame (0x66AF60) ---- */
#define T_BASE 0x0194DA90u
#define T_SIZE 0x2D70u
static uint32_t be32(const uint8_t* p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static float bef(const uint8_t* p) { const uint32_t v = be32(p); float f; memcpy(&f, &v, 4); return f; }

int upm_table_read(upm_table* t, const uint8_t* mem, uint32_t frame)
{
    const uint8_t* src = NULL; uint8_t b[T_SIZE];
    for (uint32_t k = 0; k < 4u && !src; k++) if (be32(mem + T_BASE + k * T_SIZE) == frame) src = mem + T_BASE + k * T_SIZE;
    if (!src) return 0;
    memcpy(b, src, sizeof b);
    if (be32(src) != frame) return -1;
    t->frame = frame; t->views = (int)be32(b + 4);
    if (t->views < 1 || t->views > UPM_VIEWS) return -1;
    for (int v = 0; v < t->views; v++) {
        upm_view* o = &t->v[v]; const uint8_t* c = b + 0x20 + v * 0x340, *r = b + 0xD20 + v * 0x10; float wv[4][4];
        for (int i = 0; i < 16; i++) { const float f = bef(c + 0x140 + i * 4); if (!(fabsf(f) < 1e9f)) return -1; o->now[i >> 2][i & 3] = f; wv[i >> 2][i & 3] = bef(c + 0xC0 + i * 4); }
        if (!upm_inverse(o->inv, o->now)) return -1;
        for (int i = 0; i < 3; i++) { o->eye[i] = wv[3][i]; for (int j = 0; j < 3; j++) o->axes[i][j] = wv[i][j]; }
        o->x = (float)(be32(r) & 0x7FFFFFu); o->y = (float)(be32(r + 4) & 0x7FFFFFu); o->w = (float)(be32(r + 8) & 0x7FFFFFu); o->h = (float)(be32(r + 12) & 0x7FFFFFu);      /* 2^23 + n as a float */
        if (!(o->w >= 16.0f && o->h >= 16.0f && o->x + o->w <= 1280.0f && o->y + o->h <= 704.0f)) return -1;
        o->fovy = bef(c + 0x328); o->znear = bef(c + 0x330); o->zfar = bef(c + 0x334);
        o->cut = b[0xD60 + v] != 0;
    }
    t->top = 1; t->moved = 0;
    for (int n = 0; n < UPM_NUMBERS; n++) {
        const uint8_t* d = b + 0xD70 + n * 0x40; int ok = n >= 2;                 /* 1 means "do not blur", not "stands still" */
        for (int i = 0; i < 4 && ok; i++) for (int j = 0; j < 3; j++) { const float f = bef(d + i * 16 + j * 4); if (!(fabsf(f) < 1e6f)) { ok = 0; break; } t->delta[n][i][j] = f; }      /* a free number holds NaN */
        for (int i = 0; i < 4; i++) { t->delta[n][i][3] = i == 3; if (!ok) for (int j = 0; j < 3; j++) t->delta[n][i][j] = i == j; }
        /* In a match every free number holds the identity, just like a thing that stands still: only what moves is known to be in use from here
         * (which numbers the title draws with: upm_title). */
        int moves = 0; for (int i = 0; i < 4 && ok; i++) for (int j = 0; j < 3; j++) moves |= t->delta[n][i][j] != (float)(i == j);
        t->used[n] = (uint8_t)moves; if (moves) { t->top = n; t->moved = 1; }
    }
    return 1;
}
int upm_table_rest(const upm_table* t, const upm_table* before)
{
    if (!before->frame || !t->moved) return 0;
    return !memcmp(t->used, before->used, sizeof t->used) && !memcmp(t->delta, before->delta, sizeof t->delta);
}

/* ---- numbers of our own ----
 * A draw is recorded long before anybody can look where it was in the last frame, so who gets a number is decided a frame ahead, by mesh:
 * a mesh is hot when one of its copies moved on its own in the last 60 frames, or was not there in the last one. */
enum { HASH = 4096, SHARE = 512, COPIES = 256, HOT_FRAMES = 60, FRESH_MOST = 24, ROOM_TITLE = 16 };
typedef struct { float m[4][4], at[3], vel[3]; uint16_t next; uint8_t number, own, view, moving; } note_t;      /* at: its place in the world; vel: its last step */
typedef struct { uint64_t key; uint32_t stamp, moved_at; uint16_t head, tail, n; uint8_t hot, view, number; float score; } mesh_t;
typedef struct { uint32_t stamp, n, n_mesh; int valid; uint16_t mesh_at[UPM_NOTES]; mesh_t h[HASH]; note_t d[UPM_NOTES]; } frame_t;
struct upm_state {
    frame_t f[2]; int cur; uint32_t stamp, serial;
    int next, lowest, refused;                       /* our next number; the last one that is ours */
    int seen; uint8_t title[UPM_NUMBERS];            /* the numbers the title itself draws with in this frame, and the highest */
    uint16_t first[UPM_NUMBERS];                     /* the first draw with that number of ours */
    uint8_t share[SHARE];                            /* draws with the same matrix share one */
};

upm_state* upm_make(void) { return (upm_state*)calloc(1, sizeof(upm_state)); }
void upm_drop(upm_state* s) { free(s); }
void upm_forget(upm_state* s) { s->f[0].valid = s->f[1].valid = 0; }

static mesh_t* mesh_find(frame_t* f, uint64_t key, int make)
{
    for (uint32_t i = (uint32_t)(key >> 52), k = 0; k < HASH; k++, i = (i + 1u) & (HASH - 1u)) {
        mesh_t* h = &f->h[i];
        if (h->stamp != f->stamp) {
            if (!make) return NULL;
            memset(h, 0, sizeof *h); h->key = key; h->stamp = f->stamp; h->head = h->tail = 0xFFFFu; f->mesh_at[f->n_mesh++] = (uint16_t)i;
            return h;
        }
        if (h->key == key) return h;
    }
    return NULL;
}
static uint32_t matrix_hash(const float m[4][4])
{
    uint64_t w[8], h = 0x9E3779B97F4A7C15ull; memcpy(w, m, sizeof w);
    for (int i = 0; i < 8; i++) { h = (h ^ w[i]) * 0xFF51AFD7ED558CCDull; h ^= h >> 32; }
    return (uint32_t)h;
}

void upm_begin(upm_state* s, int keep_free)
{
    if (s->f[s->cur].valid) s->cur ^= 1;             /* a scene that was not solved is written over: partners are looked for in the last one that was shown */
    frame_t* f = &s->f[s->cur];
    f->stamp = ++s->stamp; f->n = f->n_mesh = 0; f->valid = 0;
    s->next = UPM_NUMBERS - 1; s->lowest = keep_free + ROOM_TITLE + 1; s->refused = 0;
    memset(s->share, 0, sizeof s->share);
    memset(s->title, 0, sizeof s->title); s->seen = 1;
}
void upm_title(upm_state* s, uint32_t number) { number &= UPM_NUMBERS - 1u; s->title[number] = 1; if ((int)number > s->seen) s->seen = (int)number; }
int upm_seen(const upm_state* s) { return s->seen; }

uint32_t upm_note(upm_state* s, uint64_t mesh, int view, uint32_t number, const uint32_t m[16])
{
    frame_t* f = &s->f[s->cur];
    if (f->n >= UPM_NOTES) return number;
    const uint64_t key = (mesh ^ ((uint64_t)number << 57) ^ ((uint64_t)view << 55)) * 0x9E3779B97F4A7C15ull;
    mesh_t* k = mesh_find(f, key, 1); const uint32_t i = f->n++; note_t* a = &f->d[i];
    memcpy(a->m, m, sizeof a->m); a->next = 0xFFFFu; a->number = (uint8_t)number; a->own = 0; a->view = (uint8_t)view; a->moving = 0;
    if (!k->n) {
        frame_t* g = &s->f[s->cur ^ 1]; const mesh_t* b = g->valid ? mesh_find(g, key, 0) : NULL;
        k->view = (uint8_t)view; k->number = (uint8_t)number;
        if (b) { k->hot = b->hot; k->moved_at = b->moved_at; }
        k->head = (uint16_t)i;
    } else f->d[k->tail].next = (uint16_t)i;
    k->tail = (uint16_t)i; k->n++;
    if (!k->hot) return number;
    for (uint32_t h = matrix_hash(a->m) & (SHARE - 1u);; h = (h + 1u) & (SHARE - 1u)) {
        const uint8_t n = s->share[h];
        if (n) { const note_t* b = &f->d[s->first[n]]; if (b->view != a->view || b->number != a->number || memcmp(b->m, a->m, sizeof a->m)) continue; a->own = n; return n; }
        if (s->next < s->lowest) { s->refused++; return number; }
        a->own = (uint8_t)s->next--; s->share[h] = a->own; s->first[a->own] = (uint16_t)i;
        return a->own;
    }
}

int upm_taken(const upm_state* s, uint8_t of[UPM_NUMBERS])
{
    for (int n = s->next + 1; n < UPM_NUMBERS; n++) of[n] = s->title[n] ? (uint8_t)n : s->f[s->cur].d[s->first[n]].number;
    return UPM_NUMBERS - 1 - s->next;
}

int upm_world(const upm_state* s, uint32_t world[UPM_NUMBERS / 32])
{
    int all = 0; memset(world, 0, UPM_NUMBERS / 8);
    for (int n = s->next + 1; n < UPM_NUMBERS; n++) if (!s->title[n] && !s->f[s->cur].d[s->first[n]].number) { world[n >> 5] |= 1u << (n & 31); all++; }
    return all;
}

/* How far apart two pictures of a thing are, in pixels: its origin and six points a foot and a half from it. Points at the camera are left out. */
static float apart(const __m128 a[4], const __m128 b[4], __m128 half)
{
    const __m128 r = _mm_set1_ps(1.5f); float worst = 0;
    for (int k = 0; k < 7; k++) {
        __m128 p = a[3], q = b[3];
        if (k) { const __m128 u = _mm_mul_ps(a[(k - 1) >> 1], r), v = _mm_mul_ps(b[(k - 1) >> 1], r);
                 if (k & 1) { p = _mm_add_ps(p, u); q = _mm_add_ps(q, v); } else { p = _mm_sub_ps(p, u); q = _mm_sub_ps(q, v); } }
        const __m128 pw = _mm_shuffle_ps(p, p, 0xFF), qw = _mm_shuffle_ps(q, q, 0xFF);
        if (_mm_cvtss_f32(pw) < 1.0f || _mm_cvtss_f32(qw) < 1.0f) continue;
        __m128 e = _mm_mul_ps(_mm_sub_ps(_mm_div_ps(p, pw), _mm_div_ps(q, qw)), half);
        e = _mm_mul_ps(e, e); const float d = _mm_cvtss_f32(e) + _mm_cvtss_f32(_mm_shuffle_ps(e, e, 0x55)); if (d > worst) worst = d;
    }
    return sqrtf(worst);
}
static void through(__m128 o[4], const float m[4][4], const __m128 r[4])      /* m * r */
{
    for (int j = 0; j < 4; j++) { const __m128 u = _mm_loadu_ps(m[j]);
        o[j] = _mm_add_ps(_mm_add_ps(_mm_mul_ps(_mm_shuffle_ps(u, u, 0x00), r[0]), _mm_mul_ps(_mm_shuffle_ps(u, u, 0x55), r[1])), _mm_add_ps(_mm_mul_ps(_mm_shuffle_ps(u, u, 0xAA), r[2]), _mm_mul_ps(_mm_shuffle_ps(u, u, 0xFF), r[3]))); }
}
static void narrow(__m128 o[4], const double m[4][4]) { for (int i = 0; i < 4; i++) o[i] = _mm256_cvtpd_ps(_mm256_loadu_pd(m[i])); }
static float way2(const float a[3], const float b[3]) { const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return x * x + y * y + z * z; }

/* A thing that turned by more than 14 degrees in one frame beside its object: a wheel at speed, a spinning shot. Nothing on it can be followed from frame to
 * frame, its light stays where it is, and its rim comes from behind something else: it moves with its object, by the way its middle went. */
static int spins(double o[4][4], const note_t* a, const note_t* e, const float D[4][4], const double (*inv)[4], const double (*last)[4], const double (*last_inv)[4])
{
    double trace = 0;
    for (int i = 0; i < 3; i++) {
        double p[3] = { 0 }, q[3] = { 0 }, u[3], pp = 0, qq = 0, pq = 0;
        for (int k = 0; k < 4; k++) for (int j = 0; j < 3; j++) { p[j] += (double)a->m[i][k] * inv[k][j]; q[j] += (double)e->m[i][k] * last_inv[k][j]; }
        for (int j = 0; j < 3; j++) u[j] = D ? p[0] * D[0][j] + p[1] * D[1][j] + p[2] * D[2][j] : p[j];
        for (int j = 0; j < 3; j++) { pp += u[j] * u[j]; qq += q[j] * q[j]; pq += u[j] * q[j]; }
        if (!(pp > 0 && qq > 0)) return 0;
        trace += pq / sqrt(pp * qq);
    }
    if (!((trace - 1.0) * 0.5 < 0.97)) return 0;
    double d[4][4]; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) d[i][j] = D ? D[i][j] : g_one[i][j];
    for (int j = 0; j < 3; j++) d[3][j] = e->at[j] - (a->at[0] * d[0][j] + a->at[1] * d[1][j] + a->at[2] * d[2][j]);
    upm_mul(d, inv, d); upm_mul(o, d, last);
    return 1;
}

typedef struct { float score; uint16_t mesh; uint8_t fresh; } want_t;
static int want_order(const void* a, const void* b)
{
    const want_t* p = (const want_t*)a, *q = (const want_t*)b;
    if (p->fresh != q->fresh) return (int)q->fresh - (int)p->fresh;
    return p->score > q->score ? -1 : p->score < q->score;
}

void upm_solve(upm_state* s, upm_motion* o, const upm_table* t, const double last[UPM_VIEWS][4][4], int rest, float reach,
               const float half_w[UPM_VIEWS], const float half_h[UPM_VIEWS], upm_count* count)
{
    static __m128 follow[UPM_NUMBERS][4];            /* the title's matrices of the view in hand, in 32 bit */
    frame_t* f = &s->f[s->cur], *g = &s->f[s->cur ^ 1]; uint8_t done[UPM_NUMBERS] = { 0 }; float came[UPM_NUMBERS][3];
    memset(count, 0, sizeof *count); count->notes = (int)f->n; count->numbers = UPM_NUMBERS - 1 - s->next; count->refused = s->refused;
    s->serial++;
    for (int n = 0; n < UPM_NUMBERS; n++) { o->of[n] = (uint8_t)n; o->own[n] = 0; }

    for (int v = 0; v < t->views; v++) {
        const int still = !memcmp(t->v[v].now, last[v], sizeof t->v[v].now);
        if (still) memcpy(o->clip[v][0], g_one, sizeof g_one); else upm_mul(o->clip[v][0], t->v[v].inv, last[v]);
        for (int n = 1; n < UPM_NUMBERS; n++) {
            if (rest || !t->used[n]) { memcpy(o->clip[v][n], o->clip[v][0], sizeof o->clip[v][n]); continue; }
            double d[4][4]; for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) d[i][j] = t->delta[n][i][j];
            upm_mul(d, t->v[v].inv, d); upm_mul(o->clip[v][n], d, last[v]);
        }
    }
    for (uint32_t i = 0; i < f->n; i++) {            /* where each thing is: its origin back into the world */
        note_t* a = &f->d[i]; const double (*r)[4] = t->v[a->view < t->views ? a->view : 0].inv;
        const double x = a->m[3][0], y = a->m[3][1], z = a->m[3][2], w = a->m[3][3], q = 1.0 / (x * r[0][3] + y * r[1][3] + z * r[2][3] + w * r[3][3]);
        for (int j = 0; j < 3; j++) a->at[j] = (float)((x * r[0][j] + y * r[1][j] + z * r[2][j] + w * r[3][j]) * q);
    }

    int in_view = -1; double back[4][4]; int can_back = 0; want_t want[UPM_NOTES]; uint32_t n_want = 0, copies = 0;
    for (uint32_t mi = 0; mi < f->n_mesh; mi++) {
        mesh_t* k = &f->h[f->mesh_at[mi]]; const int v = k->view < t->views ? k->view : 0, c = k->number;
        if (v != in_view) { in_view = v; can_back = upm_inverse(back, last[v]); for (int n = 0; n < UPM_NUMBERS; n++) narrow(follow[n], o->clip[v][n]); }
        const mesh_t* b = g->valid ? mesh_find(g, k->key, 0) : NULL;
        uint16_t ia[COPIES], ib[COPIES]; int16_t with[COPIES]; uint8_t taken[COPIES]; float there[COPIES][3]; int n = 0, m = 0, left = 0;
        for (uint32_t i = k->head; i != 0xFFFFu && n < COPIES; i = f->d[i].next) ia[n++] = (uint16_t)i;
        if (b) for (uint32_t i = b->head; i != 0xFFFFu && m < COPIES; i = g->d[i].next) { taken[m] = 0; ib[m++] = (uint16_t)i; }
        /* Partners, one to one. First where it was if it moves with its object (or where another part of the same thing was found to come from), in
         * the order of the last frame: nearly all are found there. */
        const float (*D)[4] = rest ? NULL : t->delta[c];
        for (int i = 0, from = 0; i < n; i++) {
            const float* p = f->d[ia[i]].at; float* q = there[i]; const int own = f->d[ia[i]].own; with[i] = -1;
            if (own && done[own] == 2) memcpy(q, came[own], 12);
            else if (D) for (int j = 0; j < 3; j++) q[j] = p[0] * D[0][j] + p[1] * D[1][j] + p[2] * D[2][j] + D[3][j]; else memcpy(q, p, 12);
            for (int e = 0; e < m; e++) { const int j = from + e < m ? from + e : from + e - m;
                if (!taken[j] && way2(q, g->d[ib[j]].at) < 0.0025f) { with[i] = (int16_t)j; taken[j] = 1; from = j + 1 < m ? j + 1 : 0; break; } }
            left += with[i] < 0;
        }
        /* Then the nearest first, also counting where it was if it went on as in the step before. */
        for (float most = 0.0625f; left && m; most = most * 64.0f < reach * reach ? most * 64.0f : reach * reach) {
            for (int i = 0; i < n; i++) {
                if (with[i] >= 0) continue;
                const float* p = f->d[ia[i]].at; float near2 = most; int at = -1;
                for (int j = 0; j < m; j++) {
                    if (taken[j]) continue;
                    const note_t* e = &g->d[ib[j]]; float w = way2(there[i], e->at);
                    if (e->moving) { const float q[3] = { p[0] - e->vel[0], p[1] - e->vel[1], p[2] - e->vel[2] }; const float w2 = way2(q, e->at); if (w2 < w) w = w2; }
                    if (w < near2) { near2 = w; at = j; }
                }
                if (at >= 0) { with[i] = (int16_t)at; taken[at] = 1; left--; }
            }
            if (most >= reach * reach) break;
        }
        int fresh = 0; const __m128 half = _mm_setr_ps(half_w[v], half_h[v], 0, 0);
        for (int i = 0; i < n; i++) {
            note_t* a = &f->d[ia[i]]; const note_t* e = with[i] < 0 ? NULL : &g->d[ib[with[i]]]; double (*r)[4] = a->own ? o->clip[v][a->own] : NULL; float px = 0;
            __m128 p[4], q[4];
            if (e) { for (int j = 0; j < 4; j++) q[j] = _mm_loadu_ps(e->m[j]); through(p, a->m, follow[c]); px = apart(p, q, half); }
            else { fresh = 1; count->fresh++; }
            if (px > 0.1f) {
                a->moving = 1; for (int j = 0; j < 3; j++) a->vel[j] = a->at[j] - e->at[j];
                const float w = a->m[3][3] > 1.0f ? a->m[3][3] : 1.0f; if (px / w > k->score) k->score = px / w;
                k->moved_at = s->serial; count->moving++; if (px > count->worst_px) count->worst_px = px;
            }
            if (!r) continue;
            if (px <= 0.1f) { if (!done[a->own]) { memcpy(r, o->clip[v][c], sizeof o->clip[v][c]); done[a->own] = 1; o->of[a->own] = (uint8_t)c; } continue; }
            if (t->used[a->own] || s->title[a->own]) { count->clash++; continue; }                         /* the title took this number in this very frame: it keeps it */
            if (done[a->own] == 2) { if (o->own[a->own] == 2) continue; __m128 R[4]; narrow(R, r); through(p, a->m, R); count->clash += apart(p, q, half) > 0.5f; continue; }      /* another part of the same thing: it came from the same place */
            if (can_back && spins(r, a, e, D, (const double (*)[4])t->v[v].inv, last[v], (const double (*)[4])back)) {
                done[a->own] = 2; memcpy(came[a->own], e->at, 12); o->own[a->own] = 2; o->of[a->own] = (uint8_t)c; continue;
            }
            double now[4][4], old[4][4];
            for (int j = 0; j < 16; j++) { now[j >> 2][j & 3] = a->m[j >> 2][j & 3]; old[j >> 2][j & 3] = e->m[j >> 2][j & 3]; }
            if (!memcmp(a->m, e->m, sizeof a->m)) memcpy(r, g_one, sizeof g_one);
            else if (upm_inverse(now, now)) upm_mul(r, now, old);
            else memcpy(r, o->clip[v][c], sizeof o->clip[v][c]);
            done[a->own] = 2; memcpy(came[a->own], e->at, 12); o->own[a->own] = 1; o->of[a->own] = (uint8_t)c;
        }
        k->hot = (uint8_t)(fresh || (k->moved_at && s->serial - k->moved_at < HOT_FRAMES));
        if (k->hot) { want[n_want].score = k->score; want[n_want].mesh = f->mesh_at[mi]; want[n_want++].fresh = (uint8_t)fresh; copies += k->n; }
    }
    /* More hot meshes than numbers: what is new first (it has no motion yet, and is most likely a shot), then what goes away from its object furthest in the picture. */
    if ((int)copies > UPM_NUMBERS - s->lowest) {
        uint32_t seen[SHARE] = { 0 }; int most = UPM_NUMBERS - s->lowest, taken = 0, taken_fresh = 0;
        qsort(want, n_want, sizeof *want, want_order);
        for (uint32_t i = 0; i < n_want; i++) {
            mesh_t* k = &f->h[want[i].mesh]; uint32_t add[COPIES]; int n = 0;
            for (uint32_t j = k->head; j != 0xFFFFu && n < COPIES; j = f->d[j].next) {
                const uint32_t h = matrix_hash(f->d[j].m) | 1u; uint32_t q = h & (SHARE - 1u); while (seen[q] && seen[q] != h) q = (q + 1u) & (SHARE - 1u);
                if (!seen[q]) { seen[q] = h; add[n++] = q; }
                if (taken + n > most) break;
            }
            if (taken + n > most || (want[i].fresh && taken_fresh + n > FRESH_MOST)) { while (n) seen[add[--n]] = 0; k->hot = 0; continue; }
            taken += n; if (want[i].fresh) taken_fresh += n;
        }
    }
    f->valid = 1;
}
