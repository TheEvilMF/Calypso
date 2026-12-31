// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_storm_params.h: what the shaders of rsx_storm.hlsl are given, and the noise they read. Also for the bench that draws them without the title. */
#ifndef RSX_STORM_PARAMS_H
#define RSX_STORM_PARAMS_H
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {      /* the cbuffer S of rsx_storm.hlsl */
    float eye[4], r0[4], rx[4], ry[4], pic[4], part[4], view[4], vp[16], sun[4], sunc[4], up[4], dn[4], foot[4], size[4], lean[4], life[4], way[4], fl[2][4], path[16][4], own[4], dye[4];
} storm_params;
typedef struct { char magic[8]; uint32_t w, h; storm_params s; float expo, tone[12], pad[3]; uint8_t data[1]; } storm_dump;      /* LD_STORM_DUMP: a scene, its light (RGBA16F), its depth (R32F) */
/* How many pixels of the scene, across and down, one of the storm's own picture stands for: 2 from afar, up to 3 for who is in the dust or right behind it (its driver) and sees it large and soft; sheets() and grain() of the shaders give what is sharp.
 * One more, within 0.4 s, while it comes apart: thin dust stops no ray, so that every ray goes through all of it (it cost twice as much then), and nothing in it is sharp any more. */
static float storm_grain(const storm_params* p) { const float x = p->foot[0] - p->eye[0], y = p->foot[1] - p->eye[1], r = p->size[3] * 1.3f + 32, near_ = 2 - sqrtf(x * x + y * y) / r, gone = p->way[3] * 2.5f; return 2 + (near_ < 0 ? 0.f : near_ < 1 ? near_ : 1.f) + (gone < 1 ? gone : 1.f); }
/* Is this the view of the one who drives the car it belongs to? 0..1: that car is near before the eye and in the middle of the picture. */
static void storm_own(storm_params* p, const float car[3])
{
    float c[4], d = 0; for (int k = 0; k < 4; k++) c[k] = car[0] * p->vp[k] + car[1] * p->vp[4 + k] + car[2] * p->vp[8 + k] + p->vp[12 + k]; for (int i = 0; i < 3; i++) { p->own[i] = car[i]; d += (car[i] - p->eye[i]) * (car[i] - p->eye[i]); }
    d = sqrtf(d); const float x = c[3] > 1 ? fabsf(c[0] / c[3]) : 9, near_ = (68 - d) / 16, mid = (.75f - x) / .3f, w = (near_ > 1 ? 1.f : near_) * (mid > 1 ? 1.f : mid); p->own[3] = near_ > 0 && mid > 0 && w > 0 ? w : d < 9 ? 1.f : 0.f;      /* d < 9: he looks out of the car itself */
}
/* The flashes sit beside the funnel's middle, however it leans (middle() of the shaders). */
static void storm_flashes(storm_params* p)
{
    for (int i = 0; i < 2; i++) if (p->fl[i][3] > 0) {
        float s = (p->fl[i][2] - p->foot[2]) / p->size[0]; s = s < 0 ? 0 : s > 1 ? 1 : s; const float a = p->lean[2] * s * (1.3f - .55f * s), w = p->life[0] * 1.9f + p->foot[3] * 6.2831853f, k = s * (.35f + .65f * s);
        p->fl[i][0] += p->lean[0] * k + a * sinf(s * 5 - w); p->fl[i][1] += p->lean[1] * k + a * cosf(s * 4.1f - w * .87f + 1);
    }
}
enum { STORM_PIECES = 82, STORM_PIECE_VERTS = 216, STORM_BOLT_VERTS = 1800, STORM_NOISE = 64 };

/* A block of 64 x 64 x 64, four sorts of noise, that goes on without a seam; the same numbers on every PC. */
static float sn_h(uint32_t x, uint32_t y, uint32_t z, uint32_t k) { uint32_t h = x * 374761393u + y * 668265263u + z * 2147483647u + k * 1274126177u; h = (h ^ h >> 13) * 1103515245u; h ^= h >> 16; h = h * 2654435761u; return (float)((h ^ h >> 15) >> 8) * (1.f / 16777216.f); }
static float sn_perlin(float x, float y, float z, int p, uint32_t k)      /* gradients on a grid of p cells a side, about -1..1 */
{
    const int X = (int)x, Y = (int)y, Z = (int)z; const float fx = x - (float)X, fy = y - (float)Y, fz = z - (float)Z; float v[8];
    for (int i = 0; i < 8; i++) {
        const uint32_t a = (uint32_t)((X + (i & 1)) % p), b = (uint32_t)((Y + (i >> 1 & 1)) % p), c = (uint32_t)((Z + (i >> 2)) % p); const float dx = fx - (float)(i & 1), dy = fy - (float)(i >> 1 & 1), dz = fz - (float)(i >> 2);
        const float t = sn_h(a, b, c, k) * 6.2831853f, u = sn_h(a, b, c, k + 7u) * 2.f - 1.f, r = sqrtf(1.f - u * u); v[i] = dx * r * cosf(t) + dy * r * sinf(t) + dz * u;
    }
    const float u = fx * fx * fx * (fx * (fx * 6 - 15) + 10), w = fy * fy * fy * (fy * (fy * 6 - 15) + 10), q = fz * fz * fz * (fz * (fz * 6 - 15) + 10);
#define SN_L(a, b, t) ((a) + ((b) - (a)) * (t))
    return 1.5f * SN_L(SN_L(SN_L(v[0], v[1], u), SN_L(v[2], v[3], u), w), SN_L(SN_L(v[4], v[5], u), SN_L(v[6], v[7], u), w), q);
}
static float sn_cells(float x, float y, float z, int p, uint32_t k)      /* 1 at a point, 0 far from all of them */
{
    const int X = (int)x, Y = (int)y, Z = (int)z; float best = 9;
    for (int c = -1; c <= 1; c++) for (int b = -1; b <= 1; b++) for (int a = -1; a <= 1; a++) {
        const uint32_t i = (uint32_t)((X + a + p) % p), j = (uint32_t)((Y + b + p) % p), l = (uint32_t)((Z + c + p) % p);
        const float dx = (float)(X + a) + sn_h(i, j, l, k) - x, dy = (float)(Y + b) + sn_h(i, j, l, k + 1u) - y, dz = (float)(Z + c) + sn_h(i, j, l, k + 2u) - z, d = dx * dx + dy * dy + dz * dz; if (d < best) best = d;
    }
    const float r = 1.f - sqrtf(best); return r > 0 ? r : 0;
}
static void sn_spread(const float* f, int n, uint8_t* out)      /* every sort uses the whole range the same way */
{
    double m = 0, s = 0; for (int i = 0; i < n; i++) m += f[i]; m /= n; for (int i = 0; i < n; i++) s += (f[i] - m) * (f[i] - m); s = sqrt(s / n);
    for (int i = 0; i < n; i++) { float v = 0.5f + 0.21f * (float)((f[i] - m) / s); v = v < 0 ? 0 : v > 1 ? 1 : v; out[i * 4] = (uint8_t)(v * 255.f + .5f); }
}
static int storm_noise(uint8_t* rgba, int n)      /* r billows, g cells, b fine and a broad waves; about half a second of one core */
{
    float* f = (float*)malloc(sizeof(float) * (size_t)n * (size_t)n * (size_t)n); if (!f) return 0; const float o = 1.f / (float)n;
    for (int c = 0; c < 4; c++) {
#define SN_ALL for (int z = 0, i = 0; z < n; z++) for (int y = 0; y < n; y++) for (int x = 0; x < n; x++, i++) { const float X = ((float)x + .5f) * o, Y = ((float)y + .5f) * o, Z = ((float)z + .5f) * o;
#define SN_P(p, k) sn_perlin(X * p, Y * p, Z * p, p, k)
#define SN_C(p, k) sn_cells(X * p, Y * p, Z * p, p, k)
        if (c == 0) SN_ALL const float w = SN_C(4, 11u) * .6f + SN_C(8, 21u) * .28f + SN_C(14, 31u) * .12f; f[i] = w + .35f * (SN_P(4, 41u) + .5f * SN_P(8, 42u)); }
        if (c == 1) SN_ALL f[i] = SN_C(6, 51u) * .5f + SN_C(12, 61u) * .3f + SN_C(20, 71u) * .2f + .25f * SN_P(10, 81u); }
        if (c == 2) SN_ALL f[i] = SN_P(8, 91u) + .55f * SN_P(16, 92u) + .3f * SN_P(28, 93u); }
        if (c == 3) SN_ALL f[i] = SN_P(3, 101u) + .5f * SN_P(6, 102u) + .25f * SN_P(12, 103u); }
        sn_spread(f, n * n * n, rgba + c);
    }
    free(f); return 1;
}
#endif
