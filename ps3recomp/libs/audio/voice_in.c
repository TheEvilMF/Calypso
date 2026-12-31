// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* See voice_in.h. */
#include "voice_in.h"
#include <math.h>
#include <string.h>

#define PI 3.14159265358979323846
enum { B = VI_BLOCK, N = VI_FFT, L = VI_LINES, M = VI_PARTS };

void voice_in_start(voice_in* v)
{
    memset(v, 0, sizeof *v); vc_twiddles(v->tw, N); for (int i = 0; i < N; i++) v->win[i] = (float)sin(PI * (i + 0.5) / N);      /* twice, going and coming: together 1 */
    v->loud = 0.05f; v->gain = 1; v->leak = 0.3f; v->left = 0.5f; for (int i = 0; i < VI_PLACES; i++) v->comes[i] = 0.02f; v->share = 1;
}

/* ---- two real signals at once ---- */
static void to_lines(const voice_in* v, const float* a, const float* b, vc_cpx* A, vc_cpx* Bb)
{
    vc_cpx x[N], X[N]; for (int i = 0; i < N; i++) { x[i].re = a[i]; x[i].im = b ? b[i] : 0; }
    vc_fft(x, X, N, v->tw);
    for (int k = 0; k < L; k++) {
        const vc_cpx p = X[k], q = X[(N - k) & (N - 1)];
        A[k].re = 0.5f * (p.re + q.re); A[k].im = 0.5f * (p.im - q.im); if (Bb) { Bb[k].re = 0.5f * (p.im + q.im); Bb[k].im = 0.5f * (q.re - p.re); } }
}
static void from_lines(const voice_in* v, const vc_cpx* A, const vc_cpx* Bb, float* a, float* b)
{
    vc_cpx x[N], X[N];      /* backwards = forwards of the conjugate */
    for (int k = 0; k < N; k++) {
        const int m = k < L ? k : N - k; const float s = k < L ? 1.0f : -1.0f; const float ar = A[m].re, ai = s * A[m].im, br = Bb ? Bb[m].re : 0, bi = Bb ? s * Bb[m].im : 0;
        X[k].re = ar - bi; X[k].im = -(ai + br); }
    vc_fft(X, x, N, v->tw); for (int i = 0; i < N; i++) { a[i] = x[i].re / N; if (b) b[i] = -x[i].im / N; }
}
static float power(vc_cpx a) { return a.re * a.re + a.im * a.im; }
static void rumble(float s[4], const float* in, float* out)      /* 90 Hz, second order */
{
    static const float b0 = 0.97531f, a1 = -1.95001f, a2 = 0.95122f;
    for (int i = 0; i < B; i++) { const float x = in[i], y = b0 * (x - 2 * s[0] + s[1]) - a1 * s[2] - a2 * s[3]; s[1] = s[0]; s[0] = x; s[3] = s[2]; s[2] = y + 1e-20f; out[i] = y; }
}

/* ---- what the loudspeakers say ------------------------------------------------------------------------------------------------
 * The way from the mixer into the microphone is learnt while it plays: twelve blocks of it, in lines (a "partitioned block" filter). Two of them: one is used, the other learns, and
 * takes the first one's place when it has become better: somebody speaking himself would spoil what is learnt. */
static void echo_of(const voice_in* v, int which, vc_cpx* Y)
{
    memset(Y, 0, L * sizeof *Y);
    for (int m = 0; m < M; m++) for (int c = 0; c < 2; c++) {
        const vc_cpx* const w = v->way[which][m][c]; const vc_cpx* const x = v->play[(v->newest + M - m) % M][c];
        for (int k = 0; k < L; k++) { Y[k].re += w[k].re * x[k].re - w[k].im * x[k].im; Y[k].im += w[k].re * x[k].im + w[k].im * x[k].re; } }
}
static float energy(const float* x) { float s = 0; for (int i = 0; i < B; i++) s += x[i] * x[i]; return s; }
/* d: the microphone. What is left goes to e, what was taken out to y (the last B of N samples). */
static void without_echo(voice_in* v, const float* d, const float* const play[2], float* e, float* y)
{
    float x[2][N]; vc_cpx Y[2][L]; float t[2][N];
    for (int c = 0; c < 2; c++) { float f[B]; if (play) rumble(v->hp[1 + c], play[c], f); else memset(f, 0, sizeof f); memcpy(x[c], v->play_last[c], sizeof f); memcpy(x[c] + B, f, sizeof f); memcpy(v->play_last[c], f, sizeof f); }
    v->newest = (v->newest + 1) % M; to_lines(v, x[0], x[1], v->play[v->newest][0], v->play[v->newest][1]);
    float sum = 0; for (int k = 0; k < L; k++) { float p = 0; for (int m = 0; m < M; m++) p += power(v->play[m][0][k]) + power(v->play[m][1][k]); v->play_power[k] = p; sum += p; }
    if (sum < 1e-3f) { memcpy(e, d, B * sizeof *e); memset(y, 0, B * sizeof *y); return; }      /* silence: nothing to take out, nothing to learn */
    if (v->plays < 1000) v->plays++;
    echo_of(v, 0, Y[0]); echo_of(v, 1, Y[1]); from_lines(v, Y[0], Y[1], t[0], t[1]);
    float e0[B], e1[B], apart = 0; for (int i = 0; i < B; i++) { e0[i] = d[i] - t[0][B + i]; e1[i] = d[i] - t[1][B + i]; const float q = t[0][B + i] - t[1][B + i]; apart += q * q; }
    const float s0 = energy(e0), s1 = energy(e1), sd = energy(d);
    v->d_slow = 0.8f * v->d_slow + 0.2f * (s0 - s1); v->d_var = 0.64f * v->d_var + 0.04f * s0 * apart;      /* is the learner better, and by more than chance? */
    if ((s0 - s1) * fabsf(s0 - s1) > s0 * apart * 0.6f || v->d_slow * fabsf(v->d_slow) > 0.5f * v->d_var) {
        memcpy(v->way[0], v->way[1], sizeof v->way[0]); v->d_slow = v->d_var = 0;
        for (int i = 0; i < B; i++) { const float a = (i + 0.5f) / B; e0[i] = (1 - a) * e0[i] + a * e1[i]; t[0][B + i] = (1 - a) * t[0][B + i] + a * t[1][B + i]; }
    } else if (v->d_slow < 0 && v->d_slow * v->d_slow > 4 * v->d_var) { memcpy(v->way[1], v->way[0], sizeof v->way[1]); memcpy(e1, e0, sizeof e1); memcpy(t[1] + B, t[0] + B, B * sizeof(float)); v->d_slow = v->d_var = 0; }
    if (energy(e0) > 4 * sd + 1e-6f) { memset(v->way, 0, sizeof v->way); v->learnt = 0; memcpy(e, d, B * sizeof *e); memset(y, 0, B * sizeof *y); return; }      /* it makes things worse: from the start */
    memcpy(e, e0, sizeof e0); memcpy(y, t[0] + B, B * sizeof *y);

    /* learn: each line by how much of what is left is still echo, and how much is he himself or the room */
    float z[N] = { 0 }, u[N] = { 0 }; vc_cpx E[L], U[L]; memcpy(z + B, e1, sizeof e1); memcpy(u + B, t[1] + B, sizeof e1); to_lines(v, z, u, E, U);
    float pey = 0, pyy = 0, see = 0, syy = 0;
    for (int k = 0; k < L; k++) { const float pe = power(E[k]), py = power(U[k]), de = pe - v->eh[k], dy = py - v->yh[k]; pey += de * dy; pyy += dy * dy; v->eh[k] += 0.05f * de; v->yh[k] += 0.05f * dy; see += pe; syy += py; }
    pyy = sqrtf(pyy); pey /= pyy + 1e-9f; { float a = 0.03f * syy / (see + 1e-9f); if (a > 0.03f) a = 0.03f; v->pey = (1 - a) * v->pey + a * pey; v->pyy = (1 - a) * v->pyy + a * pyy; }
    if (v->pyy < 1e-9f) v->pyy = 1e-9f; if (v->pey < 0.005f * v->pyy) v->pey = 0.005f * v->pyy; if (v->pey > v->pyy) v->pey = v->pyy; v->leak = v->pey / v->pyy;
    float all = v->leak * syy / (see + 1e-9f); if (all > 0.5f) all = 0.5f;
    if (v->learnt < 1 && syy * v->leak > 0.03f * syy) v->learnt += 0.25f * (sum / M < see ? sum / M / (see + 1e-9f) : 1) / M + (sum > 1 ? 0.01f : 0);
    vc_cpx G[L];
    for (int k = 0; k < L; k++) {
        float mu; if (v->learnt < 1) mu = 0.35f * v->share; else { const float r = v->leak * power(U[k]) / (power(E[k]) + 1e-9f); mu = 0.7f * (r > 0.5f ? 0.5f : r) + 0.3f * all; }
        mu /= v->play_power[k] + 0.02f * sum / L + 1e-3f; G[k].re = mu * E[k].re; G[k].im = mu * E[k].im; }
    for (int m = 0; m < M; m++) for (int c = 0; c < 2; c++) {
        vc_cpx* const w = v->way[1][m][c]; const vc_cpx* const a = v->play[(v->newest + M - m) % M][c];
        for (int k = 0; k < L; k++) { w[k].re += a[k].re * G[k].re + a[k].im * G[k].im; w[k].im += a[k].re * G[k].im - a[k].im * G[k].re; } }
    for (int i = 0; i < 3; i++) {      /* a part may only be as long as a block: some of them with every call */
        const int m = i ? (v->turn = (v->turn + 1) % M) : 0; vc_cpx* const w0 = v->way[1][m][0]; vc_cpx* const w1 = v->way[1][m][1]; float a[N], b[N];
        from_lines(v, w0, w1, a, b); memset(a + B, 0, B * sizeof *a); memset(b + B, 0, B * sizeof *b); to_lines(v, a, b, w0, w1); }
}

/* ---- the room, and he ------------------------------------------------------------------------------------------------------------ */

int voice_in_block(voice_in* v, const float* mic, const float* const play[2], int others, int always, float* out)
{
    float d[B], e[B], y[B], a[N], b[N]; vc_cpx E[L], Y[L];
    rumble(v->hp[0], mic, d); without_echo(v, d, play, e, y);
    for (int i = 0; i < B; i++) { a[i] = v->last[i] * v->win[i]; a[B + i] = e[i] * v->win[B + i]; b[i] = v->echo_last[i] * v->win[i]; b[B + i] = y[i] * v->win[B + i]; }
    memcpy(v->last, e, sizeof e); memcpy(v->echo_last, y, sizeof y); to_lines(v, a, b, E, Y);
    if (!(v->blocks++ % 96)) { if (v->blocks == 1) for (int k = 0; k < L; k++) v->smooth[k] = v->low[k] = v->low_next[k] = v->noise[k] = power(E[k]) + 1e-9f; else { memcpy(v->low, v->low_next, sizeof v->low); memcpy(v->low_next, v->smooth, sizeof v->low); } }      /* 1.5 s */
    v->left = v->leak < v->left ? v->left + 0.1f * (v->leak - v->left) : v->left * 1.005f;      /* while he speaks himself the guess is much too high */
    const float still = v->learnt < 1 || v->left > 0.5f ? 1.0f : 2 * v->left; float he = 0, there = 0, it = 0, whole = 0, mine = 0, top[L]; for (int k = 0; k < L; k++) top[k] = 1e9f;
    if (play) for (int i = 0; i < VI_PLACES; i++) {
        /* How loud the loudspeakers may come back at the most, whatever has been learnt of the way: what they played in the last moments, times the part of it that came lately. That part falls soon and
         * rises slowly: he himself may be speaking meanwhile. With headphones it is nothing. */
        static const uint8_t edge[VI_PLACES + 1] = { 6, 10, 16, 24, 34, 48, 66, 90, 122 }; float x = 0, least = 1e30f, d2 = 0;
        for (int m = 0; m < 7; m++) { float q = 0; for (int k = edge[i]; k < edge[i + 1]; k++) q += power(v->play[(v->newest + M - m) % M][0][k]) + power(v->play[(v->newest + M - m) % M][1][k]); if (q > x && m < 4) x = q; if (q < least) least = q; }
        x = v->loudest[i] = x > 0.6f * v->loudest[i] ? x : 0.6f * v->loudest[i]; for (int k = edge[i]; k < edge[i + 1]; k++) { const vc_cpx both = { E[k].re + Y[k].re, E[k].im + Y[k].im }; d2 += power(both); }
        if (least > 0.15f * x && x > 1e-3f) {      /* in the middle of a sound: where it begins and ends, the way through the room makes the two unlike */
            const float part = d2 / x; v->comes[i] = part > v->comes[i] ? v->comes[i] * 1.01f + 1e-9f : v->comes[i] + 0.1f * (part - v->comes[i]); }
        const float most = 4 * v->comes[i] * x; whole += most; mine += d2; for (int k = i ? edge[i] : 0; k < (i == VI_PLACES - 1 ? L : edge[i + 1]); k++) top[k] = 6 * most / (float)(edge[i + 1] - edge[i]); }
    if (play) { v->share = 2 * whole / (mine + 1e-6f); if (v->share > 1) v->share = 1; }      /* the less can be theirs, the less there is to learn from it */
    for (int k = 0; k < L; k++) {
        const float p = power(E[k]) + 1e-10f; v->smooth[k] += 0.25f * (p - v->smooth[k]); if (v->smooth[k] < v->low[k]) v->low[k] = v->smooth[k]; if (v->smooth[k] < v->low_next[k]) v->low_next[k] = v->smooth[k];
        float r = still * power(Y[k]); if (r > top[k]) r = top[k]; v->back[k] = r > 0.75f * v->back[k] ? r : 0.75f * v->back[k];      /* what the filter leaves of the loudspeakers, and the room's tail behind it */
        if (v->smooth[k] < 5 * v->low[k] && r < p) v->noise[k] += (v->blocks < 60 ? 0.2f : 0.04f) * (p - v->noise[k]); if (v->noise[k] < v->low[k]) v->noise[k] = v->low[k];
        const float n = 1.4f * v->noise[k] + 1.5f * v->back[k] + 1e-9f, post = p / n > 1 ? p / n - 1 : 0; float prior = 0.85f * v->was[k] / n + 0.15f * post; if (prior < 0.003f) prior = 0.003f;
        float g = prior / (1 + prior); g = sqrtf(g * (post > 0 ? 0.5f * (g + post / (post + 1)) : g)); if (g < 0.12f) g = 0.12f;
        if (k >= 6 && k < 122) { he += p; there += v->noise[k]; it += v->back[k]; }      /* 190 to 3800 Hz: where a voice is */
        E[k].re *= g; E[k].im *= g; v->was[k] = g * g * p; }
    from_lines(v, E, NULL, a, NULL);
    float o[B], sum = 0; for (int i = 0; i < B; i++) { o[i] = v->over[i] + a[i] * v->win[i]; v->over[i] = a[B + i] * v->win[B + i]; sum += o[i] * o[i]; }
    const float level = sqrtf(sum / B); v->level = level; v->over_noise = he / (1.2f * there + 2 * it + 1e-7f);

    /* does he speak? With the button held he says so himself */
    const float most = always ? (others ? 14.0f : 7.0f) : 2.5f; const int now = v->over_noise > most && !(always && he < whole) && level > (always ? 0.0012f : 0.0004f) && !(always && v->plays && v->plays < 60);      /* the first second: his loudspeakers, or he? */
    v->speaks = now ? v->speaks + 1 : 0; if (v->speaks >= (always ? 2 : 1)) v->hang = always ? 40 : 45; else if (v->hang) v->hang--;
    /* the loudness everybody has: learnt from what is plainly his voice */
    if (now && v->over_noise > 10 && level > 0.002f) { const float d2 = level - v->loud; v->loud += (d2 > 0 ? 0.08f : 0.006f) * d2; if (v->loud < 0.003f) v->loud = 0.003f; }
    float want = 0.11f / v->loud; if (want > 16) want = 16; if (want < 0.25f) want = 0.25f; if (always && others) want *= 0.6f;
    const float from = v->gain; float to = from; if (v->hang || want < from) to = want > from * 1.02f ? from * 1.02f : want < from * 0.93f ? from * 0.93f : want;
    float peak = 1e-6f; for (int i = 0; i < B; i++) { const float q = fabsf(o[i]); if (q > peak) peak = q; } if (peak * to > 0.89f) to = 0.89f / peak;
    for (int i = 0; i < B; i++) { float s = o[i] * (from + (to - from) * (float)i / B); out[i] = s > 0.95f ? 0.95f : s < -0.95f ? -0.95f : s; }
    v->gain = to; if (!always) { v->kept = 0; return v->hang > 0; }
    /* a word begins softly, before it is plain that it is one: three blocks later is early enough */
    float now3[B]; memcpy(now3, out, sizeof now3); if (v->kept < 3) memset(out, 0, sizeof now3), v->kept++; else memcpy(out, v->early[v->turn3], sizeof now3);
    memcpy(v->early[v->turn3], now3, sizeof now3); v->turn3 = (v->turn3 + 1) % 3; return v->hang > 0;
}
