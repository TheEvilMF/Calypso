// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The voice chat's arithmetic: voice_codec.c, voice_line.c, voice_in.c. Nothing is played, no microphone is opened.
 *   clang-cl /std:c17 /O2 /I libs/audio libs/audio/tests/test_voice_codec.c      (with -fsanitize=address,undefined for the packets that mean harm)
 *   cc -std=gnu17 -O2 -I libs/audio libs/audio/tests/test_voice_codec.c -lm
 * test_voice_codec                                          the checks; 0 = all well
 * test_voice_codec wav <in.wav> <out.wav> [bytes frames fine loss%]      16 kHz mono 16 bit through the coder and back, to be measured or read by a listener
 * test_voice_codec train <counts.txt> <in.wav> ...          built with VC_TRAIN: counts for tools/voice_tables.py
 */
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "../voice_codec.c"
#include "../voice_line.c"
#include "../voice_in.c"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static int s_bad, s_done;
static void check(int ok, const char* what, double seen) { s_done++; if (!ok) s_bad++; printf("%s  %s (%g)\n", ok ? "ok  " : "BAD ", what, seen); }
static uint32_t s_dice = 1; static uint32_t dice(void) { s_dice = s_dice * 1664525u + 1013904223u; return s_dice >> 8; }
static float chance(void) { return (float)(dice() & 0xFFFF) / 65536.0f; }

/* Something like a voice: a throat of 90 to 250 Hz through three hollows, hisses, pauses. */
static void voice(float* x, int n, uint32_t seed)
{
    s_dice = seed; double phase = 0, pitch = 120, loud = 0; float y[3][2] = { 0 }; double f[3] = { 500, 1500, 2500 }; int left = 0, kind = 0;
    for (int i = 0; i < n; i++) {
        if (!left--) { left = 1600 + (int)(chance() * 4000); kind = (int)(chance() * 5); pitch = 90 + chance() * 160; f[0] = 300 + chance() * 500; f[1] = 900 + chance() * 1200; f[2] = 2300 + chance() * 700; }
        const double want = kind == 0 ? 0 : kind == 1 ? 0.1 : 0.35; loud += (want - loud) * 0.004; phase += pitch * (1 + 0.02 * sin(i * 0.002)) / 16000; if (phase >= 1) phase -= 1;
        double s = kind == 1 ? (chance() - 0.5) * 2 : phase < 0.1 ? 1 - phase * 10 : -0.05; double sum = 0;
        for (int k = 0; k < 3; k++) { const double r = 0.985 - 0.005 * k, c = 2 * r * cos(6.283185307 * f[k] / 16000); const double v = (1 - r) * s * 6 + c * y[k][0] - r * r * y[k][1]; y[k][1] = y[k][0]; y[k][0] = (float)v; sum += v; }
        x[i] = (float)((kind == 1 ? s * 0.3 : sum) * loud); }
}
static int fine_float(const float* x, int n, float most) { for (int i = 0; i < n; i++) if (!(x[i] >= -most && x[i] <= most)) return 0; return 1; }

static double quality(const float* x, int n, int frames, int most, int fine, double* kbit)      /* dB over the noise, by frames of 20 ms */
{
    vc_enc e; vc_dec d; vc_enc_start(&e); vc_dec_start(&d); float* const y = (float*)calloc((size_t)n + 2000, sizeof(float)); uint8_t b[VC_BYTES]; float pcm[VC_PACK * VC_FRAME]; long bytes = 0; int packs = 0;
    for (int k = 0; k + frames * VC_FRAME <= n; k += frames * VC_FRAME) {
        const int l = vc_encode(&e, x + k, frames, b, most, fine); if (l < 1 || l > most) { check(0, "a packet is as long as allowed", l); break; } bytes += l; packs++;
        if (vc_decode(&d, b, l, pcm) != frames) { check(0, "what was written can be read", k); break; }
        for (int i = 0; i < frames * VC_FRAME; i++) { const int o = k + i - VC_FRAME; if (o >= 0) y[o] = pcm[i]; } }
    double sum = 0; int c = 0; for (int k = 0; k + 2 * VC_FRAME * frames < n; k += VC_FRAME) { double s = 0, u = 0; for (int i = k; i < k + VC_FRAME; i++) { s += x[i] * x[i]; u += (x[i] - y[i]) * (x[i] - y[i]); } if (s > 0.01) { double v = 10 * log10(s / (u + 1e-12)); sum += v > 35 ? 35 : v < -10 ? -10 : v; c++; } }
    free(y); *kbit = (double)bytes * 8 / (packs * frames * 0.02) / 1000; return c ? sum / c : 0;
}

static void coder(void)
{
    enum { N = 16000 * 20 }; static float x[N]; double k; voice(x, N, 5);
    double q = quality(x, N, 2, 160, 5, &k); check(q > 9, "2 frames, 160 bytes: dB over the noise", q); check(k < 34, "   kbit/s", k);
    q = quality(x, N, 3, 135, 4, &k); check(q > 6, "3 frames, 135 bytes: dB over the noise", q); check(k < 18.5, "   kbit/s", k);
    q = quality(x, N, 1, 240, 6, &k); check(q > 22, "as good as it gets: dB over the noise", q);
    for (int i = 0; i < N; i++) x[i] = 0.99f * sinf((float)i * 2.2f); q = quality(x, N, 1, 240, 6, &k); check(q > 15, "a high tone as loud as it can be", q);
    for (int i = 0; i < N; i++) x[i] = 0; quality(x, N, 2, 160, 5, &k); check(k < 4, "silence: kbit/s", k);
    for (int i = 0; i < N; i++) x[i] = i / 40 & 1 ? 1.0f : -1.0f; quality(x, N, 3, 60, 6, &k); check(k <= 8.01, "as loud as it can be into 60 bytes: kbit/s", k);
    for (int i = 0; i < N; i++) x[i] = chance() * 2 - 1; quality(x, N, 3, 40, 6, &k); check(k <= 5.4, "noise into 40 bytes: kbit/s", k);
    for (int i = 0; i < N; i++) x[i] = i % 7 ? 1e30f : -1e30f; quality(x, 16000, 2, 160, 5, &k); check(1, "numbers that are no sound", k);
}
static void loss(void)
{
    enum { N = 16000 * 6 }; static float x[N]; voice(x, N, 9); vc_enc e; vc_dec d; vc_enc_start(&e); vc_dec_start(&d); uint8_t b[VC_BYTES]; float pcm[VC_PACK * VC_FRAME], top = 0, end = 0; int ok = 1;
    for (int k = 0; k + VC_FRAME <= N; k += VC_FRAME) { const int l = vc_encode(&e, x + k, 1, b, 100, 5); if (k / VC_FRAME % 5 == 3) vc_conceal(&d, pcm); else vc_decode(&d, b, l, pcm); ok &= fine_float(pcm, VC_FRAME, 2.5f); }
    check(ok, "every fifth frame lost: no bang", 0);
    for (int f = 0; f < 12; f++) { vc_conceal(&d, pcm); for (int i = 0; i < VC_FRAME; i++) { const float a = fabsf(pcm[i]); if (f < 2 && a > top) top = a; if (f > 8 && a > end) end = a; } }
    check(end < 1e-4f, "nothing comes any more: silent after a moment", end);
}
static void harm(int rounds)      /* packets made up by somebody else */
{
    enum { N = 16000 * 4 }; static float x[N]; voice(x, N, 3); vc_enc e; vc_dec d; vc_enc_start(&e); vc_dec_start(&d); uint8_t b[VC_BYTES + 8]; float pcm[VC_PACK * VC_FRAME]; int ok = 1, read = 0; const clock_t t = clock();
    for (int i = 0; i < rounds; i++) {
        int l = 1 + (int)(dice() % VC_BYTES);
        if (i & 1) for (int k = 0; k < l; k++) b[k] = (uint8_t)dice();
        else { l = vc_encode(&e, x + dice() % (N - 960), 1 + (int)(dice() % 3), b, 160, 5); for (int k = 1 + (int)(dice() % 4); k > 0; k--) b[dice() % (uint32_t)l] ^= (uint8_t)(1u << (dice() & 7)); if (!(i & 6)) l = 1 + (int)(dice() % (uint32_t)l); }
        const int n = vc_decode(&d, b, l, pcm); if (n < 0 || n > VC_PACK) { ok = 0; break; } read += n > 0; if (n) ok &= fine_float(pcm, n * VC_FRAME, 1e3f); }
    check(ok && vc_decode(&d, b, 0, pcm) == 0 && vc_decode(&d, b, -5, pcm) == 0 && vc_decode(&d, b, VC_BYTES + 1, pcm) == 0, "bytes of any kind: no harm; packets read", read);
    printf("      %.0f us a packet\n", (double)(clock() - t) * 1e6 / CLOCKS_PER_SEC / rounds);
    static voice_line l; voice_line_start(&l); float o[480]; ok = 1; int heard48 = 0;
    for (int i = 0; i < rounds; i++) {
        uint8_t p[VL_HEAD + VC_BYTES]; for (int k = 0; k < (int)sizeof p; k++) p[k] = (uint8_t)dice(); p[0] = 'V'; if (dice() % 3) { p[2] = (uint8_t)(i >> 9); p[3] = (uint8_t)(i >> 1); }
        if (i % 3 == 0) vc_encode(&e, x + dice() % (N - 960), 2, p + VL_HEAD, 160, 5);
        voice_line_packet(&l, i * 7.0, p, (int)(dice() % (sizeof p + 1))); if (voice_line_take(&l, i * 7.0, o, 480)) { heard48++; ok &= fine_float(o, 480, 1e3f); } }
    check(ok, "the same into a player's line; pieces of 10 ms heard", heard48);
    for (int i = 0; i < 300; i++) heard48 = voice_line_take(&l, rounds * 7.0 + i * 10, o, 480); check(!heard48, "and it ends when nothing comes any more", 0);
}
static double a_line(double jitter, double lost, double twice, double drift, voice_line* l)      /* the part of 10 ms pieces with something in them; a sound that goes on and on */
{
    enum { S = 20 }; static float x[16000 * S]; voice(x, 16000 * S, 21); for (int i = 0; i < 16000 * S; i++) x[i] += 0.05f * sinf((float)i * 0.2f); static struct { double t; int len; uint8_t b[VL_HEAD + VC_BYTES]; } p[S * 60]; int n = 0; vc_enc e; vc_enc_start(&e); s_dice = 77;
    for (int k = 0; k + 2 <= S * 50; k += 2) {
        uint8_t b[VL_HEAD + VC_BYTES] = { 'V', 0, (uint8_t)((k + 65400) >> 8), (uint8_t)(k + 65400) }; const int len = VL_HEAD + vc_encode(&e, x + k * VC_FRAME, 2, b + VL_HEAD, 160, 5);
        const double t = (k + 2) * 20.0 * drift + 40 + chance() * jitter; if (chance() < lost) continue; for (int j = 0; j < (chance() < twice ? 2 : 1) && n < S * 60; j++) { p[n].t = t + j * 5; p[n].len = len; memcpy(p[n++].b, b, sizeof b); } }
    voice_line_start(l); int on = 0, all = 0; float o[480];
    for (double ms = 0; ms < S * 1000; ms += 10) { for (int i = 0; i < n; i++) if (p[i].t >= ms - 10 && p[i].t < ms) voice_line_packet(l, ms, p[i].b, p[i].len); const int h = voice_line_take(l, ms, o, 480); if (ms > 500) { all++; on += h; } }
    return 100.0 * on / all;
}
static void lines(void)
{
    static voice_line l; double h = a_line(4, 0, 0, 1, &l); check(h > 99 && l.lost < 4, "a good line: % heard", h); check(l.wait < 45, "   waits, ms", l.wait);
    h = a_line(60, 0.03, 0.05, 1.0003, &l); check(h > 98 && l.lost < 60, "60 ms uneven, 3 % lost, 5 % twice, another clock: % heard", h); check(l.wait < 130, "   waits, ms", l.wait);
}
static void microphone(void)
{
    enum { N = 16000 * 12 }; static float x[N]; voice(x, N, 31); static voice_in v; voice_in_start(&v); float o[VI_BLOCK]; int ok = 1, sent = 0, all = 0; double in = 0, out = 0;
    for (int k = 0; k + VI_BLOCK <= N; k += VI_BLOCK) { float q[VI_BLOCK]; for (int i = 0; i < VI_BLOCK; i++) q[i] = x[k + i] * 0.05f + (chance() - 0.5f) * 0.0008f; const int s = voice_in_block(&v, q, NULL, 0, 1, o); ok &= fine_float(o, VI_BLOCK, 1.2f); all++; sent += s; for (int i = 0; i < VI_BLOCK; i++) { in += q[i] * q[i]; if (s) out += o[i] * o[i]; } }
    check(ok && out > in * 10, "a voice far too low is made louder: dB", 10 * log10(out / in)); check(sent > all / 3, "   it is heard: % of the time", 100.0 * sent / all);
    voice_in_start(&v); sent = 0; for (int k = 0; k < 1500; k++) { float q[VI_BLOCK]; for (int i = 0; i < VI_BLOCK; i++) q[i] = (chance() - 0.5f) * 0.02f + 0.02f * sinf((float)(k * VI_BLOCK + i) * 0.0196f); sent += voice_in_block(&v, q, NULL, 0, 1, o); } check(sent < 15, "a fan and a hum open nothing: blocks of 1500", sent);
    /* loudspeakers in a room, their sound comes back 30 ms later in two ways; nobody speaks */
    static float a[N + 1000], b[N + 1000]; voice(a, N, 41); for (int i = 0; i < N; i++) { const float side = (chance() - 0.5f) * 0.02f; b[i] = a[i] * 0.35f - side; a[i] = a[i] * 0.35f + side; } voice_in_start(&v); sent = 0;
    for (int k = 0; k + VI_BLOCK <= N; k += VI_BLOCK) { float q[VI_BLOCK]; for (int i = 0; i < VI_BLOCK; i++) { const int t = k + i; q[i] = (t > 500 ? 0.3f * a[t - 480] + 0.2f * b[t - 500] : 0) + (t > 900 ? 0.08f * a[t - 860] - 0.06f * b[t - 811] : 0) + (chance() - 0.5f) * 0.0004f; }
        const float* const p[2] = { a + k, b + k }; sent += voice_in_block(&v, q, p, 1, 1, o); }
    check(sent < 90, "somebody else from the loudspeakers opens it twice at most: blocks of 750", sent);
    voice_in_start(&v); ok = 1; for (int k = 0; k < 400; k++) { float q[VI_BLOCK]; for (int i = 0; i < VI_BLOCK; i++) q[i] = k % 3 ? (i & 1 ? 1.0f : -1.0f) : 0; const float* const p[2] = { q, q }; voice_in_block(&v, q, k % 5 ? p : NULL, k & 1, k >> 5 & 1, o); ok &= fine_float(o, VI_BLOCK, 1.2f); } check(ok, "as loud as it can be, on and off: no bang", 0);
    static voice_rate r; voice_rate_start(&r, 48, 0.155); float q[512], z[4]; for (int i = 0; i < 512; i++) q[i] = 0.5f; voice_rate_put(&r, q, 512); r.at = 100.0 - 1e-13; ok = voice_rate_get(&r, z, 4, 3.0) == 4 && fine_float(z, 4, 0.51f) && z[0] > 0.49f; check(ok, "another rate, a hair before a whole sample", z[0]);
}

static float* load(const char* p, int* n)
{
    FILE* f = fopen(p, "rb"); if (!f) { printf("there is no %s\n", p); exit(2); } fseek(f, 0, SEEK_END); const long l = ftell(f) - 44; fseek(f, 44, SEEK_SET); short* s = (short*)malloc((size_t)l); *n = (int)fread(s, 2, (size_t)l / 2, f); fclose(f);
    float* x = (float*)calloc((size_t)*n + 2000, sizeof(float)); for (int i = 0; i < *n; i++) x[i] = s[i] / 32768.0f; free(s); return x;
}
static int wav(int c, char** a)
{
    int n; float* const x = load(a[2], &n); const int most = c > 4 ? atoi(a[4]) : 160, frames = c > 5 ? atoi(a[5]) : 2, fine = c > 6 ? atoi(a[6]) : 5; const float gone = c > 7 ? (float)atof(a[7]) / 100 : 0; short* const y = (short*)calloc((size_t)n + 4000, 2); vc_enc e; vc_dec d; vc_enc_start(&e); vc_dec_start(&d);
    long bytes = 0; int packs = 0; uint8_t b[VC_BYTES]; float pcm[VC_PACK * VC_FRAME];
    for (int k = 0; k < n; k += frames * VC_FRAME) { const int l = vc_encode(&e, x + k, frames, b, most, fine); bytes += l; packs++; if (chance() < gone) for (int f = 0; f < frames; f++) vc_conceal(&d, pcm + f * VC_FRAME); else vc_decode(&d, b, l, pcm);
        for (int i = 0; i < frames * VC_FRAME; i++) { const int o = k + i - VC_FRAME; const float v = pcm[i] * 32767; if (o >= 0 && o < n) y[o] = (short)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); } }
    FILE* f = fopen(a[3], "wb"); if (!f) return 2; const uint32_t data = (uint32_t)n * 2; uint32_t h[11] = { 0x46464952u, 36 + data, 0x45564157u, 0x20746D66u, 16, 0x00010001u, 16000, 32000, 0x00100002u, 0x61746164u, data }; fwrite(h, 4, 11, f); fwrite(y, 2, (size_t)n, f); fclose(f);
    printf("%s: %.1f kbit/s\n", a[3], (double)bytes * 8 / (packs * frames * 0.02) / 1000); return 0;
}
int main(int c, char** a)
{
    if (c > 3 && !strcmp(a[1], "wav")) return wav(c, a);
#ifdef VC_TRAIN
    if (c > 3 && !strcmp(a[1], "train")) {
        vc_count = 1; for (int i = 3; i < c; i++) { int n; float* const x = load(a[i], &n); vc_enc e; uint8_t b[VC_BYTES]; vc_enc_start(&e); for (int k = 0; k + 2 * VC_FRAME <= n; k += 2 * VC_FRAME) vc_encode(&e, x + k, 2, b, 160, 5); free(x); }
        FILE* f = fopen(a[2], "w"); if (!f) return 2; for (int t = 0; t < 2; t++) for (int l = 0; l < LEVELS; l++) for (int s = 0; s < SIDES; s++) fprintf(f, "%g %g\n", vc_seen[t][l][s][0], vc_seen[t][l][s][1]);
        for (int t = 0; t < 2; t++) for (int i = 0; i < 16; i++) fprintf(f, "%g 0\n", vc_env_seen[t][i]); fclose(f); return 0; }
#endif
    coder(); loss(); harm(c > 1 ? atoi(a[1]) : 20000); lines(); microphone(); printf("%d checks, %d bad\n", s_done, s_bad); return s_bad != 0;
}
