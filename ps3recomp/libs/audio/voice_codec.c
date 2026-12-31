// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* See voice_codec.h. */
#include "voice_codec.h"
#include <math.h>
#include <string.h>

#define PI 3.14159265358979323846

/* ---- the transform ----------------------------------------------------------------------------------------------------- */

void vc_twiddles(vc_cpx* tw, int n) { for (int i = 0; i < n; i++) { tw[i].re = (float)cos(2 * PI * i / n); tw[i].im = (float)-sin(2 * PI * i / n); } }
static vc_cpx mul(vc_cpx a, vc_cpx b) { vc_cpx r = { a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re }; return r; }
static vc_cpx add(vc_cpx a, vc_cpx b) { vc_cpx r = { a.re + b.re, a.im + b.im }; return r; }
static vc_cpx sub(vc_cpx a, vc_cpx b) { vc_cpx r = { a.re - b.re, a.im - b.im }; return r; }
static void part(const vc_cpx* in, vc_cpx* out, int n, int step, const vc_cpx* tw, int all)
{
    if (n == 1) { *out = *in; return; }
    const int p = !(n % 4) ? 4 : !(n % 2) ? 2 : !(n % 3) ? 3 : !(n % 5) ? 5 : n, m = n / p;
    for (int i = 0; i < p; i++) part(in + i * step, out + i * m, m, step * p, tw, all);
    for (int k = 0; k < m; k++) {
        if (p == 4) {
            const vc_cpx a = out[k], b = mul(out[k + m], tw[k * step]), c = mul(out[k + 2 * m], tw[2 * k * step]), d = mul(out[k + 3 * m], tw[3 * k * step]);
            const vc_cpx s = add(a, c), t = sub(a, c), u = add(b, d), v = sub(b, d);
            out[k] = add(s, u); out[k + 2 * m] = sub(s, u);
            out[k + m].re = t.re + v.im; out[k + m].im = t.im - v.re; out[k + 3 * m].re = t.re - v.im; out[k + 3 * m].im = t.im + v.re;
        } else if (p == 2) {
            const vc_cpx a = out[k], b = mul(out[k + m], tw[k * step]); out[k] = add(a, b); out[k + m] = sub(a, b);
        } else {
            vc_cpx t[8]; if (p > 8) return;
            for (int i = 0; i < p; i++) t[i] = i ? mul(out[k + i * m], tw[i * k * step]) : out[k];
            for (int q = 0; q < p; q++) { vc_cpx s = t[0]; for (int i = 1; i < p; i++) s = add(s, mul(t[i], tw[(i * q * m * step) % all])); out[k + q * m] = s; } } }
}
void vc_fft(const vc_cpx* in, vc_cpx* out, int n, const vc_cpx* tw) { part(in, out, n, 1, tw, n); }

static vc_cpx s_tw[VC_FRAME / 2], s_turn[VC_FRAME / 2]; static float s_win[2 * VC_FRAME]; static volatile int s_ready;      /* 1 the transform's tables, 2 all */
static void tables(void)      /* the same every time: two threads that make them at once do no harm */
{
    if (s_ready) return;
    vc_twiddles(s_tw, VC_FRAME / 2);
    for (int i = 0; i < VC_FRAME / 2; i++) { s_turn[i].re = (float)cos(PI * (4 * i + 1) / (4 * VC_FRAME)); s_turn[i].im = (float)-sin(PI * (4 * i + 1) / (4 * VC_FRAME)); }
    for (int i = 0; i < 2 * VC_FRAME; i++) { const double s = sin(PI * (i + 0.5) / (2 * VC_FRAME)); s_win[i] = (float)sin(PI / 2 * s * s); }
    s_ready = 1;
}
/* Its own inverse, but for 2 / VC_FRAME. */
static void dct4(const float* y, float* X)
{
    enum { N = VC_FRAME }; vc_cpx z[N / 2], Z[N / 2];
    for (int n = 0; n < N / 2; n++) { const vc_cpx a = { y[2 * n], y[N - 1 - 2 * n] }; z[n] = mul(a, s_turn[n]); }
    vc_fft(z, Z, N / 2, s_tw);
    for (int k = 0; k < N / 2; k++) { const vc_cpx w = mul(Z[k], s_turn[k]); X[2 * k] = w.re; X[N - 1 - 2 * k] = -w.im; }
}
static void forward(const float* x /* 2 frames */, float* X)      /* the lines keep the samples' loudness: rms of X = rms of x */
{
    enum { N = VC_FRAME }; float y[N];
#define W(i) (x[i] * s_win[i])
    for (int n = 0; n < N / 2; n++) { y[n] = -W(3 * N / 2 - 1 - n) - W(3 * N / 2 + n); y[N / 2 + n] = W(n) - W(N - 1 - n); }
#undef W
    dct4(y, X); const float k = sqrtf(2.0f / N); for (int i = 0; i < N; i++) X[i] *= k;
}
static void back(const float* X, float* half, float* out)
{
    enum { N = VC_FRAME }; float y[N]; dct4(X, y); const float k = sqrtf(2.0f / N);
    for (int n = 0; n < N / 2; n++) { out[n] = half[n] + k * y[N / 2 + n] * s_win[n]; out[N / 2 + n] = half[N / 2 + n] - k * y[N - 1 - n] * s_win[N / 2 + n]; }
    for (int n = 0; n < N / 2; n++) { half[n] = -k * y[N / 2 - 1 - n] * s_win[N + n]; half[N / 2 + n] = -k * y[n] * s_win[3 * N / 2 + n]; }
}

/* ---- the range coder ----------------------------------------------------------------------------------------------------- */

enum { WHOLE = 15 };      /* what is likely is counted in parts of 1 << WHOLE */
typedef struct { uint8_t* p; int n, cap; uint64_t low; uint32_t range; uint8_t hold; uint32_t held; } rc_out;
static void rc_byte(rc_out* r, int b) { if (r->n >= 0 && r->n < r->cap) r->p[r->n] = (uint8_t)b; r->n++; }
static void rc_shift(rc_out* r)      /* the top byte leaves; one that may still get a carry waits */
{
    if ((uint32_t)r->low < 0xFF000000u || r->low >> 32) {
        const int carry = (int)(r->low >> 32); int b = r->hold;
        do { rc_byte(r, b + carry); b = 0xFF; } while (--r->held);
        r->hold = (uint8_t)(r->low >> 24); }
    r->held++; r->low = (uint64_t)((uint32_t)r->low << 8);
}
static void rc_open(rc_out* r, uint8_t* p, int cap) { memset(r, 0, sizeof *r); r->p = p; r->cap = cap; r->range = 0xFFFFFFFFu; r->held = 1; r->n = -1; }      /* -1: the first byte is always 0 and stays at home */
static void rc_put(rc_out* r, uint32_t from, uint32_t size, int whole)
{
    r->range >>= whole; r->low += (uint64_t)from * r->range; r->range *= size;
    while (r->range < 1u << 24) { r->range <<= 8; rc_shift(r); }
}
static int rc_close(rc_out* r)      /* the shortest end that still says all: a reader finds zeros behind it. > cap: it was too much */
{
    for (int b = 40; b >= 0; b--) { const uint64_t m = ((uint64_t)1 << b) - 1, v = (r->low + m) & ~m; if (v < r->low + r->range) { r->low = v; break; } }
    for (int i = 0; i < 5; i++) rc_shift(r);
    if (r->n > r->cap) return r->n; while (r->n > 0 && !r->p[r->n - 1]) r->n--;
    return r->n;
}
typedef struct { const uint8_t* p; int n, at; uint32_t code, range; } rc_in;
static uint32_t rc_next(rc_in* r) { const uint32_t b = r->at < r->n ? r->p[r->at] : 0; if (r->at < r->n + 64) r->at++; return b; }
static void rc_read(rc_in* r, const uint8_t* p, int n) { r->p = p; r->n = n; r->at = 0; r->range = 0xFFFFFFFFu; r->code = 0; for (int i = 0; i < 4; i++) r->code = r->code << 8 | rc_next(r); }
static uint32_t rc_where(rc_in* r, int whole) { r->range >>= whole; const uint32_t v = r->code / r->range; return v >> whole ? (1u << whole) - 1 : v; }
static void rc_took(rc_in* r, uint32_t from, uint32_t size) { r->code -= from * r->range; r->range *= size; while (r->range < 1u << 24) { r->range <<= 8; r->code = r->code << 8 | rc_next(r); } }
static uint32_t rc_bits(rc_in* r, int n) { const uint32_t v = rc_where(r, n); rc_took(r, v, 1); return v; }
/* One of n values; upto[i]: the parts of all before value i, upto[n] = the whole. */
static void rc_put_of(rc_out* r, const uint16_t* upto, int v) { rc_put(r, upto[v], (uint32_t)(upto[v + 1] - upto[v]), WHOLE); }
static int rc_get_of(rc_in* r, const uint16_t* upto) { const uint32_t w = rc_where(r, WHOLE); int v = 0; while (upto[v + 1] <= w) v++; rc_took(r, upto[v], (uint32_t)(upto[v + 1] - upto[v])); return v; }

/* ---- what is likely ------------------------------------------------------------------------------------------------------- */

static const short s_edge[VC_BANDS + 1] = { 0, 4, 8, 12, 16, 20, 24, 28, 32, 38, 44, 52, 60, 70, 80, 92, 106, 122, 140, 160, 184, 212, 248, VC_LINES };
enum { KINDS = 24, MOST = 14 /* a larger value says how much larger behind it */, LEVELS = 24, SIDES = 8, UNDER = 5 /* levels under the step */ };
#include "voice_codec_tables.h"
static uint16_t s_size[KINDS][MOST + 3], s_env[2][17];
static void likely(void)
{
    for (int c = 0; c < KINDS; c++) {      /* zero first, then each size the same part of the one before: k_kind has that part */
        uint32_t left = 1u << WHOLE, at = 0; s_size[c][0] = 0;
        for (int v = 0; v <= MOST; v++) {
            uint32_t f = v ? left * (32768u - k_kind[c][1]) >> 15 : k_kind[c][0]; const uint32_t rest = (uint32_t)(MOST + 1 - v);
            if (f < 1) f = 1; if (f > left - rest) f = left - rest;
            at += f; left -= f; s_size[c][v + 1] = (uint16_t)at; }
        s_size[c][MOST + 2] = 1u << WHOLE; }
    for (int i = 0; i < 2; i++) { uint32_t at = 0; for (int v = 0; v < 16; v++) { s_env[i][v] = (uint16_t)at; at += k_env[i][v]; } s_env[i][16] = 1u << WHOLE; }
}
/* The lines beside (b and a: the next lower ones) and in the frame before (p: around the same place). */
static int side_of(const uint8_t* q, const uint8_t* p, int k)
{
    const int a = k ? q[k - 1] : 0, b = k > 1 ? q[k - 2] : 0; int s = 2 * a + b;
    if (!p) return s < 4 ? s : s < 6 ? 4 : s < 9 ? 5 : s < 16 ? 6 : 7;
    s = s * 2 + (k ? p[k - 1] : 0) + 2 * p[k] + (k + 1 < VC_LINES ? p[k + 1] : 0);
    return s < 3 ? s : s < 5 ? 3 : s < 8 ? 4 : s < 14 ? 5 : s < 26 ? 6 : 7;
}
static int kind_of(int level, int side, int later) { return k_kind_of[later][level >= LEVELS ? LEVELS - 1 : level][side]; }
static const signed char k_tilt[VC_BANDS] = { 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 2, 3 };      /* the lowest band and the hiss need less */

/* How loud a band may be guessed from the one below it and from the frame before. */
static int guess(const uint8_t* e, const uint8_t* was, int b) { return was ? b ? (2 * was[b] + e[b - 1] - was[b - 1] + 1) >> 1 : was[0] : b ? e[b - 1] : 12; }

/* A step of 1.5 dB, and the loudness e (3 dB) as an amplitude: 1 = one step of 16 bit. */
static float s_step[96];
static void ready(void)
{
    if (s_ready == 2) return;
    tables(); likely(); for (int i = 0; i < 96; i++) s_step[i] = (float)pow(2.0, i / 4.0); s_ready = 2;
}

/* ---- to and fro ----------------------------------------------------------------------------------------------------------- */

#ifdef VC_TRAIN
double vc_seen[2][LEVELS][SIDES][2], vc_env_seen[2][16]; int vc_count;
#endif
void vc_enc_start(vc_enc* e) { memset(e, 0, sizeof *e); ready(); }
int vc_encode(vc_enc* en, const float* pcm, int frames, uint8_t* out, int most, int fine)
{
    ready(); if (frames < 1 || frames > VC_PACK || most < 8) return 0; if (most > VC_BYTES) most = VC_BYTES;
    float X[VC_PACK][VC_FRAME], in[2 * VC_FRAME]; uint8_t E[VC_PACK][VC_BANDS], Q[VC_PACK][VC_LINES];
    for (int f = 0; f < frames; f++) {
        memcpy(in, en->last, sizeof en->last); memcpy(in + VC_FRAME, pcm + f * VC_FRAME, sizeof en->last); memcpy(en->last, in + VC_FRAME, sizeof en->last); forward(in, X[f]);
        for (int b = 0; b < VC_BANDS; b++) {
            float s = 0; for (int k = s_edge[b]; k < s_edge[b + 1]; k++) s += X[f][k] * X[f][k];
            s = sqrtf(s / (float)(s_edge[b + 1] - s_edge[b])) * 32768.0f; const int e = s > 1 ? (int)lrintf(2 * log2f(s)) : 0; E[f][b] = (uint8_t)(e > 31 ? 31 : e); } }
    if (fine < 0) fine = 0; if (fine > 6) fine = 6;      /* a value is 200 steps at most */
    int lo = 32 - 2 * fine, hi = 47, got = 0;      /* the finest step the bytes allow */
    for (int s = lo; lo <= hi;) {
        rc_out r; rc_open(&r, out, most); rc_put(&r, (uint32_t)(frames - 1), 1, 2); rc_put(&r, (uint32_t)s, 1, 6);
        for (int f = 0; f < frames; f++) {
            const uint8_t* const was = f ? E[f - 1] : NULL; const uint8_t* const p = f ? Q[f - 1] : NULL;
            for (int b = 0; b < VC_BANDS; b++) {
                const int d = E[f][b] - guess(E[f], was, b) + 7;
                if (d >= 0 && d < 15) rc_put_of(&r, s_env[f > 0], d); else { rc_put_of(&r, s_env[f > 0], 15); rc_put(&r, E[f][b], 1, 5); }
#ifdef VC_TRAIN
                if (vc_count && lo == hi) vc_env_seen[f > 0][d >= 0 && d < 15 ? d : 15]++;
#endif
            }
            for (int b = 0; b < VC_BANDS; b++) {
                const int e = E[f][b], level = e - s - k_tilt[b] + 8 + UNDER, step = e + s + k_tilt[b] - 8; const float by = 32768.0f / s_step[step < 0 ? 0 : step];      /* level: how far the band stands over its step */
                for (int k = s_edge[b]; k < s_edge[b + 1]; k++) {
                    if (!e || level < 0) { Q[f][k] = 0; continue; }
                    const float x = X[f][k] * by, a = x < 0 ? -x : x; int q = (int)(a + 0.36f); if (q > 200) q = 200; Q[f][k] = (uint8_t)q;
                    const int side = side_of(Q[f], p, k); const uint16_t* const u = s_size[kind_of(level, side, f > 0)];
#ifdef VC_TRAIN
                    if (vc_count && lo == hi) { double* const t = vc_seen[f > 0][level >= LEVELS ? LEVELS - 1 : level][side]; t[0]++; t[1] += q; }
#endif
                    if (q <= MOST) rc_put_of(&r, u, q); else { rc_put_of(&r, u, MOST + 1); int v = q - MOST, n = 0; while (v >> (n + 1)) n++; for (int i = 0; i < n; i++) rc_put(&r, 1, 1, 1); rc_put(&r, 0, 1, 1); if (n) rc_put(&r, (uint32_t)(v - (1 << n)), 1, n); }
                    if (q) rc_put(&r, x < 0, 1, 1); } } }
        const int n = rc_close(&r); got = n;
        if (lo == hi) break;
        if (n <= most) hi = s; else lo = s + 1;
        s = lo == hi ? lo : (lo + hi) >> 1; }
    return got > most ? 0 : got ? got : 1;      /* nothing at all is one byte, a zero */
}

void vc_dec_start(vc_dec* d) { memset(d, 0, sizeof *d); d->noise = 0x1234567u; ready(); }
static float hiss(vc_dec* d) { d->noise = d->noise * 1664525u + 1013904223u; return (float)(int32_t)d->noise * (1.0f / 2147483648.0f); }      /* -1..1 */
static void heard(vc_dec* d, const float* X, float* pcm)
{
    back(X, d->half, pcm); memmove(d->past, d->past + VC_FRAME, VC_FRAME * sizeof(float)); memcpy(d->past + VC_FRAME, pcm, VC_FRAME * sizeof(float));
}
int vc_decode(vc_dec* d, const uint8_t* in, int len, float* pcm)
{
    ready(); if (len < 1 || len > VC_BYTES) return 0;
    rc_in r; rc_read(&r, in, len); const int frames = (int)rc_bits(&r, 2) + 1, s = (int)rc_bits(&r, 6); if (frames > VC_PACK) return 0;
    float X[VC_PACK][VC_FRAME]; uint8_t E[VC_PACK][VC_BANDS], Q[VC_PACK][VC_LINES]; const uint32_t noise = d->noise;
    for (int f = 0; f < frames; f++) {
        const uint8_t* const was = f ? E[f - 1] : NULL; const uint8_t* const p = f ? Q[f - 1] : NULL; memset(X[f], 0, sizeof X[f]);
        for (int b = 0; b < VC_BANDS; b++) {
            const int v = rc_get_of(&r, s_env[f > 0]); const int e = v < 15 ? guess(E[f], was, b) + v - 7 : (int)rc_bits(&r, 5);
            if (e < 0 || e > 31) { d->noise = noise; return 0; } E[f][b] = (uint8_t)e; }
        for (int b = 0; b < VC_BANDS; b++) {
            const int e = E[f][b], level = e - s - k_tilt[b] + 8 + UNDER, n = s_edge[b + 1] - s_edge[b], step = e + s + k_tilt[b] - 8; const float one = s_step[step < 0 ? 0 : step] / 32768.0f; float has = 0; int empty = 0;
            for (int k = s_edge[b]; k < s_edge[b + 1]; k++) {
                if (!e || level < 0) { Q[f][k] = 0; empty++; continue; }
                int q = rc_get_of(&r, s_size[kind_of(level, side_of(Q[f], p, k), f > 0)]);
                if (q > MOST) { int n2 = 0; while (n2 < 8 && rc_bits(&r, 1)) n2++; if (n2 > 7) { d->noise = noise; return 0; } q = MOST + (1 << n2) + (n2 ? (int)rc_bits(&r, n2) : 0); if (q > 200) { d->noise = noise; return 0; } }
                Q[f][k] = (uint8_t)q; if (!q) { empty++; continue; } if (r.at > r.n + 8) { d->noise = noise; return 0; }      /* behind its end there can only be zeros: not one of ours */
                const float a = ((float)q - (q == 1 ? 0.04f : 0.02f)) * one; X[f][k] = rc_bits(&r, 1) ? -a : a; has += a * a; }
            if (!empty || !e) continue;
            const float full = s_step[2 * e] / 32768.0f, rest = full * full * (float)n - has; if (rest <= 0) continue;
            float a = sqrtf(rest / (float)empty), top = 0.36f * one; if (empty == n) top = 0.62f * one; if (a > top) a = top; a *= empty == n ? 1.5f : 1.2f;      /* hiss is even between -1 and 1: its rms is .58 */
            for (int k = s_edge[b]; k < s_edge[b + 1]; k++) if (!Q[f][k]) X[f][k] = a * hiss(d); }
    }
    for (int f = 0; f < frames; f++) heard(d, X[f], pcm + f * VC_FRAME);
    d->lost = 0; return frames;
}

/* The last moment of the voice once more and once more, a whole number of its own waves long; it goes the same way as a frame that came, so that it blends with what was there
 * and with what comes. */
void vc_conceal(vc_dec* d, float* pcm)
{
    enum { HAVE = 2 * VC_FRAME }; float x[2 * VC_FRAME], X[VC_FRAME]; ready();
    if (d->lost >= 6) { memset(X, 0, sizeof X); heard(d, X, pcm); return; }
    int best = VC_FRAME / 2; float most = 0.0f; const float* const end = d->past + HAVE;
    for (int lag = 40; lag <= VC_FRAME; lag++) {      /* 50 to 400 waves a second */
        float c = 0, a = 1e-6f, b = 1e-6f; for (int i = 1; i <= VC_FRAME; i += 2) { const float u = end[-i], v = end[-i - lag]; c += u * v; a += u * u; b += v * v; }
        c /= sqrtf(a * b); if (c > most * (lag > best * 3 / 2 ? 1.08f : 1.0f)) { most = c; best = lag; } }      /* not twice the wave for nothing */
    const int voiced = most > 0.5f; if (!voiced) best = VC_FRAME;
    const float now = d->lost ? 0.72f : 1.0f, then = d->lost ? 0.45f : 0.6f;
    for (int i = 0; i < 2 * VC_FRAME; i++) {
        float v = i < best ? end[i - best] : x[i - best]; if (!voiced && i < best) v = end[-1 - i] * (hiss(d) > 0 ? 1.0f : 0.8f);      /* a hiss: backwards, or it would sound like a wave */
        x[i] = v; }
    for (int i = 0; i < 2 * VC_FRAME; i++) x[i] *= i < VC_FRAME ? now + (then - now) * (float)i / VC_FRAME : then * (1.0f - 0.5f * (float)(i - VC_FRAME) / VC_FRAME);
    forward(x, X); d->lost++; heard(d, X, pcm);
}
