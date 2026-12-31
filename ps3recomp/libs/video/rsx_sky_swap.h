// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_sky_swap.h: the snow that is painted into ten pictures of Metro Square (and Museum Massacre): four of houses, two of firs, a broken shop window and door, the grating round a tree, hoarfrost in the grass. It is taken off, on the player's own PC and out of his own files: a recipe of rectangles, no picture is shipped.
 * It works on RGBA of any size: twistedmetal/src/tm_sky_snow.cpp uses it on the title's own pictures in its memory (rows of blocks: sky_clean_dxt), rsx_sky_hd.h on the pack's for Evil HD. C and C++; the same numbers on Windows and Linux (one and the same program).
 * All other snow of these maps needs no recipe: tm_sky_snow.cpp. Numbers in 1024ths of the picture. */
#ifndef RSX_SKY_SWAP_H
#define RSX_SKY_SWAP_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
enum { SKY_BRIDGE, SKY_ROOF, SKY_WINDOWS, SKY_CORNICE, SKY_FIR, SKY_TWIG, SKY_SHOP, SKY_DOOR, SKY_GRATE, SKY_GRASS, SKY_PAINTED };      /* 1F1B0EEE, A1DBB825, D0C33561, D9901CD9, 99B632ED, AD09534B, 67652FD1, ED0C164B, D61D5141, 0F152F28 */
/* how 0: the rows y0..y1 are painted over with the rows from s0 to s1 of the picture as it was (s0 > s1: upside down), soft towards the edges over `soft`; key > 0: only where it is brighter than that, key < 0: only where it is as blue as snow.
 * how 1: what is brighter than key is brought down to about `level`. how 2: the same, but only what is blue as well. how 3: what is bright and blue, or white, becomes this colour.
 * how 4: snow on needles or leaves: what is brighter than key and grey, white or blue becomes this colour, rough: the snow's own light and dark drawn stronger, and a grain; with a level: its own light and dark as they are, only as bright as that. */
#ifdef __cplusplus
extern "C"
#endif
void rsx_live_draw_sky_clean(int pic, uint32_t w, uint32_t h, const uint8_t* a, uint32_t size, const uint8_t* b, uint32_t more);      /* rsx_sky_hd.h */
typedef struct { uint8_t pic, how; short x0, y0, x1, y1, s0, s1, soft, key, level; uint8_t rgb[3]; } sky_step;
static const sky_step k_sky_steps[] = {
    { SKY_BRIDGE, 0, 0, 22, 1024, 178, 700, 856, 3, 0, 0, {0} }, { SKY_BRIDGE, 0, 868, 188, 1024, 214, 234, 212, 4, 0, 0, {0} }, { SKY_BRIDGE, 1, 0, 246, 1024, 502, 0, 0, 0, 96, 82, {0} },
    { SKY_BRIDGE, 0, 0, 500, 1024, 612, 690, 802, 14, 0, 0, {0} }, { SKY_BRIDGE, 0, 0, 884, 1024, 1024, 740, 880, 22, 0, 0, {0} },
    { SKY_ROOF, 0, 0, 122, 1024, 420, 322, 620, 0, -1, 0, {0} }, { SKY_ROOF, 0, 0, 640, 1024, 960, 322, 642, 0, -1, 0, {0} },
    { SKY_WINDOWS, 2, 132, 216, 420, 750, 0, 0, 0, 78, 62, {0} }, { SKY_WINDOWS, 2, 640, 216, 925, 830, 0, 0, 0, 78, 62, {0} }, { SKY_WINDOWS, 2, 140, 812, 425, 912, 0, 0, 0, 70, 58, {0} },
    { SKY_WINDOWS, 3, 0, 160, 118, 232, 0, 0, 0, 0, 0, { 158, 149, 120 } }, { SKY_WINDOWS, 3, 440, 160, 625, 620, 0, 0, 0, 0, 0, { 158, 149, 120 } }, { SKY_WINDOWS, 3, 925, 160, 1024, 250, 0, 0, 0, 0, 0, { 150, 141, 112 } },
    { SKY_WINDOWS, 3, 50, 610, 132, 850, 0, 0, 0, 0, 0, { 140, 130, 100 } }, { SKY_WINDOWS, 3, 425, 610, 510, 850, 0, 0, 0, 0, 0, { 140, 130, 100 } }, { SKY_WINDOWS, 3, 560, 690, 625, 850, 0, 0, 0, 0, 0, { 140, 130, 100 } },
    { SKY_WINDOWS, 3, 940, 690, 1010, 850, 0, 0, 0, 0, 0, { 140, 130, 100 } }, { SKY_WINDOWS, 3, 600, 880, 960, 935, 0, 0, 0, 0, 0, { 112, 100, 76 } }, { SKY_WINDOWS, 3, 236, 930, 320, 1024, 0, 0, 0, 0, 0, { 140, 130, 100 } },
    { SKY_CORNICE, 0, 0, 0, 1024, 40, 58, 98, 3, 0, 0, {0} }, { SKY_CORNICE, 0, 0, 296, 1024, 362, 390, 362, 3, 0, 0, {0} }, { SKY_CORNICE, 0, 0, 578, 1024, 618, 634, 616, 2, 0, 0, {0} },
    { SKY_CORNICE, 0, 0, 654, 1024, 688, 712, 688, 3, 0, 0, {0} }, { SKY_CORNICE, 1, 0, 706, 1024, 790, 0, 0, 0, 176, 128, {0} }, { SKY_CORNICE, 0, 0, 874, 1024, 900, 916, 938, 3, 0, 0, {0} },
    { SKY_CORNICE, 0, 0, 942, 1024, 974, 938, 914, 3, 0, 0, {0} }, { SKY_CORNICE, 1, 0, 974, 1024, 1000, 0, 0, 0, 170, 120, {0} },
    { SKY_FIR, 4, 0, 0, 1024, 1024, 0, 0, 0, 62, 0, { 46, 58, 34 } }, { SKY_TWIG, 4, 0, 0, 1024, 1024, 0, 0, 0, 84, 0, { 56, 72, 42 } }, { SKY_GRATE, 4, 0, 0, 1024, 1024, 0, 0, 0, 118, 0, { 70, 60, 49 } }, { SKY_GRASS, 4, 0, 0, 1024, 1024, 0, 0, 0, 58, 52, { 71, 80, 47 } },
    { SKY_SHOP, 2, 40, 0, 984, 1024, 0, 0, 0, 40, 34, {0} }, { SKY_DOOR, 2, 0, 0, 1024, 1024, 0, 0, 0, 40, 34, {0} },
};
static inline float sky_ramp(float v, float from, float to) { const float t = (v - from) / (to - from); return t <= 0 ? 0 : t >= 1 ? 1 : t * t * (3 - 2 * t); }
static inline float sky_grain(uint32_t x, uint32_t y) { uint32_t n = x * 374761393u + y * 668265263u; n = (n ^ n >> 13) * 1274126177u; return (float)((n ^ n >> 16) & 1023u) / 1023.0f; }
static inline float sky_lum(const uint8_t* p) { return 0.3f * p[0] + 0.59f * p[1] + 0.11f * p[2]; }
static inline float sky_blue(const uint8_t* p, float bright) { return sky_ramp((float)p[2] - (float)p[0], 2, 20) * sky_ramp(bright, 74, 104); }
/* how 4, all of the picture; row by row in simple loops: eight pixels at a time */
static inline void sky_needles(const sky_step* s, uint8_t* px, const uint8_t* was, uint32_t w, uint32_t h)
{
    const int r = w >= 512u ? (int)(w / 256u) : 1, W = (int)w, H = (int)h; float* l = (float*)malloc((size_t)w * h * sizeof(float)); if (!l) return;
    const float key = s->key, level = s->level, own = 1.0f / (0.3f * s->rgb[0] + 0.59f * s->rgb[1] + 0.11f * s->rgb[2]), c0 = s->rgb[0], c1 = s->rgb[1], c2 = s->rgb[2];
    for (size_t i = 0; i < (size_t)w * h; i++) l[i] = 0.3f * was[4 * i] + 0.59f * was[4 * i + 1] + 0.11f * was[4 * i + 2];
    for (int y = 0; y < H; y++) {
        const float *m = l + (size_t)y * w, *u = l + (size_t)(y > r ? y - r : 0) * w, *d = l + (size_t)(y + r < H ? y + r : H - 1) * w; const uint8_t* o = was + (size_t)y * w * 4u; uint8_t* p = px + (size_t)y * w * 4u; float f[4096]; if (W > 4096) break;
        if (level > 0) for (int x = 0; x < W; x++) f[x] = (level + (m[x] - key) * 0.34f) * own;
        else for (int x = 0; x < W; x++) {
            const int xl = x > r ? x - r : 0, xr = x + r < W ? x + r : W - 1; const float round = 0.25f * (m[xl] + m[xr] + u[x] + d[x]);
            f[x] = 0.62f + 0.55f * sky_grain((uint32_t)x * 384u / w, (uint32_t)y * 384u / h) + (m[x] - round) * 0.02f + (m[x] - key) * 0.0012f; }
        for (int x = 0; x < W; x++) {
            const int rb = o[4 * x] > o[4 * x + 2] ? o[4 * x] : o[4 * x + 2]; float g = ((float)(o[4 * x + 1] - rb) - 6.0f) * 0.1f, t = (m[x] - key) * (1.0f / 30.0f), q = f[x];
            g = g < 0 ? 0 : g > 1 ? 1 : g; t = t < 0 ? 0 : t > 1 ? 1 : t; q = q < 0.3f ? 0.3f : q > 1.7f ? 1.7f : q; const float a = t * t * (3 - 2 * t) * (1 - g * g * (3 - 2 * g));
            p[4 * x] = (uint8_t)(int)(p[4 * x] + (c0 * q - p[4 * x]) * a + 0.5f); p[4 * x + 1] = (uint8_t)(int)(p[4 * x + 1] + (c1 * q - p[4 * x + 1]) * a + 0.5f); p[4 * x + 2] = (uint8_t)(int)(p[4 * x + 2] + (c2 * q - p[4 * x + 2]) * a + 0.5f); } }
    free(l);
}
/* The colours of a picture without its snow; what stands in alpha (how it shines) stays. was: a copy of it as it was. */
static inline void sky_clean(int pic, uint8_t* px, const uint8_t* was, uint32_t w, uint32_t h)
{
    for (size_t k = 0; k < sizeof k_sky_steps / sizeof *k_sky_steps; k++) {
        const sky_step* s = &k_sky_steps[k]; if (s->pic != pic) continue; if (s->how == 4) { sky_needles(s, px, was, w, h); continue; }
        const float up = 1024.0f / (float)h, across = 1024.0f / (float)w;
        for (uint32_t y = 0; y < h; y++) {
            const float v = ((float)y + 0.5f) * up; if (v < s->y0 || v >= s->y1) continue;
            const float edge = s->soft ? sky_ramp(fminf(s->y0 ? v - s->y0 : 1e3f, s->y1 < 1024 ? s->y1 - v : 1e3f), 0, s->soft) : 1.0f;
            const float from = (s->s0 + (v - s->y0) * (float)(s->s1 - s->s0) / (float)(s->y1 - s->y0)) / up; int sy = (int)from; sy = sy < 0 ? 0 : sy >= (int)h ? (int)h - 1 : sy;
            for (uint32_t x = 0; x < w; x++) {
                const float u = ((float)x + 0.5f) * across; if (u < s->x0 || u >= s->x1) continue;
                uint8_t* p = px + ((size_t)y * w + x) * 4; const uint8_t* q = was + ((size_t)sy * w + x) * 4; const uint8_t* o = was + ((size_t)y * w + x) * 4;
                const float lum = 0.3f * p[0] + 0.59f * p[1] + 0.11f * p[2]; float a = edge, c[3]; for (int i = 0; i < 3; i++) c[i] = (float)q[i];
                if (!s->how && s->key < 0) a *= sky_ramp((float)o[2] - (float)o[1], -30, -10) * sky_ramp(lum, 34, 70);
                else if (!s->how && s->key) a *= sky_ramp(lum, s->key, s->key + 24);
                else if (s->how == 1 || s->how == 2) {
                    if (lum <= s->key) continue;
                    const float to = (s->level + (lum - s->key) * 0.3f) / lum; a = s->how == 2 ? sky_ramp((float)p[2] - (float)p[0], 2, 20) * sky_ramp(lum, (float)s->key - 4, (float)s->key + 26) : sky_ramp(lum, s->key, s->key + 22); for (int i = 0; i < 3; i++) c[i] = (s->how == 2 ? 0.55f * p[i] + 0.45f * lum : (float)p[i]) * to;
                } else if (s->how == 3) { const float white = sky_ramp((float)p[2] - (float)p[0], -34, -8) * sky_ramp(lum, 178, 204), blue = sky_blue(p, lum), shade = 0.86f + 0.14f * lum / 255.0f; a = white > blue ? white : blue; for (int i = 0; i < 3; i++) c[i] = s->rgb[i] * shade; }
                for (int i = 0; i < 3; i++) p[i] = (uint8_t)(p[i] + (c[i] - p[i]) * a + 0.5f);
            }
        }
    }
}
/* ---- the title's blocks (DXT1, DXT5) ---- */
static inline void sky_565(uint32_t v, int* c) { c[0] = (int)(v >> 11) * 255 / 31; c[1] = (int)(v >> 5 & 63) * 255 / 63; c[2] = (int)(v & 31) * 255 / 31; }
static inline void sky_block_read(const uint8_t* b, uint8_t* out, size_t stride)      /* the colours of a block with four of them */
{
    int c[4][3]; const uint32_t c0 = b[0] | (uint32_t)b[1] << 8, c1 = b[2] | (uint32_t)b[3] << 8, ix = b[4] | (uint32_t)b[5] << 8 | (uint32_t)b[6] << 16 | (uint32_t)b[7] << 24; sky_565(c0, c[0]); sky_565(c1, c[1]);
    for (int i = 0; i < 3; i++) { c[2][i] = (2 * c[0][i] + c[1][i]) / 3; c[3][i] = (c[0][i] + 2 * c[1][i]) / 3; }
    for (int i = 0; i < 16; i++) { uint8_t* q = out + (size_t)(i >> 2) * stride + (size_t)(i & 3) * 4; for (int j = 0; j < 3; j++) q[j] = (uint8_t)c[ix >> (2 * i) & 3][j]; q[3] = 255; }
}
static inline void sky_block_write(uint8_t* b, const uint8_t* in, size_t stride)      /* 16 colours along the line they lie on; whole numbers and plain loops, for speed */
{
    int c[3][16], m[3] = { 0, 0, 0 }, v[6] = { 0, 0, 0, 0, 0, 0 }, t[16], lo = 1 << 30, hi = -(1 << 30); float d[3] = { 0.5f, 0.7f, 0.5f };
    for (int i = 0; i < 16; i++) { const uint8_t* p = in + (size_t)(i >> 2) * stride + (size_t)(i & 3) * 4; c[0][i] = p[0]; c[1][i] = p[1]; c[2][i] = p[2]; }
    for (int j = 0; j < 3; j++) { for (int i = 0; i < 16; i++) m[j] += c[j][i]; m[j] = (m[j] + 8) >> 4; for (int i = 0; i < 16; i++) c[j][i] -= m[j]; }
    for (int i = 0; i < 16; i++) { v[0] += c[0][i] * c[0][i]; v[1] += c[0][i] * c[1][i]; v[2] += c[0][i] * c[2][i]; v[3] += c[1][i] * c[1][i]; v[4] += c[1][i] * c[2][i]; v[5] += c[2][i] * c[2][i]; }
    for (int k = 0; k < 4; k++) { const float x = v[0] * d[0] + v[1] * d[1] + v[2] * d[2], y = v[1] * d[0] + v[3] * d[1] + v[4] * d[2], z = v[2] * d[0] + v[4] * d[1] + v[5] * d[2], n = sqrtf(x * x + y * y + z * z); if (n < 1e-3f) break; d[0] = x / n; d[1] = y / n; d[2] = z / n; }
    const int dx = (int)(d[0] * 1024.0f), dy = (int)(d[1] * 1024.0f), dz = (int)(d[2] * 1024.0f);
    for (int i = 0; i < 16; i++) t[i] = c[0][i] * dx + c[1][i] * dy + c[2][i] * dz;
    for (int i = 0; i < 16; i++) { lo = t[i] < lo ? t[i] : lo; hi = t[i] > hi ? t[i] : hi; }
    { const int in16 = (hi - lo) / 32; lo += in16; hi -= in16; }
    int e[2][3]; for (int j = 0; j < 3; j++) { const float a = m[j] + d[j] * hi / 1024.0f, z = m[j] + d[j] * lo / 1024.0f, n = j == 1 ? 63.0f : 31.0f; e[0][j] = (int)((a < 0 ? 0 : a > 255 ? 255 : a) * n / 255.0f + 0.5f); e[1][j] = (int)((z < 0 ? 0 : z > 255 ? 255 : z) * n / 255.0f + 0.5f); }
    uint32_t c0 = (uint32_t)(e[0][0] << 11 | e[0][1] << 5 | e[0][2]), c1 = (uint32_t)(e[1][0] << 11 | e[1][1] << 5 | e[1][2]), ix = 0, turn = 0;
    if (c0 < c1) { const uint32_t q = c0; c0 = c1; c1 = q; turn = 1; }
    if (c0 == c1) { if (c1) c1--; else { c0 = 1; ix = 0x55555555u; } }      /* one colour: all of it the first (black: the second) */
    else { const float k = 3.0f / (float)(hi - lo > 0 ? hi - lo : 1); static const uint8_t of[2][4] = { { 1, 3, 2, 0 }, { 0, 2, 3, 1 } };
        for (int i = 0; i < 16; i++) { int n = (int)((float)(t[i] - lo) * k + 0.5f); n = n < 0 ? 0 : n > 3 ? 3 : n; ix |= (uint32_t)of[turn][n] << (2 * i); } }
    b[0] = (uint8_t)c0; b[1] = (uint8_t)(c0 >> 8); b[2] = (uint8_t)c1; b[3] = (uint8_t)(c1 >> 8); for (int i = 0; i < 4; i++) b[4 + i] = (uint8_t)(ix >> (8 * i));
}
/* One level of a picture in the title's memory, w x h (not under 8): block = 8 (DXT1) or 16 (DXT5). Blocks nothing changes in stay as they are, bit by bit. The number of changed ones. */
static inline int sky_clean_dxt(int pic, uint8_t* at, uint32_t w, uint32_t h, uint32_t block)
{
    uint8_t* px = (uint8_t*)malloc((size_t)w * h * 8u); int n = 0; if (!px) return 0;
    uint8_t* was = px + (size_t)w * h * 4u; const size_t row = (size_t)w * 4u;
    for (uint32_t y = 0; y < h; y += 4) for (uint32_t x = 0; x < w; x += 4) sky_block_read(at + ((size_t)(y / 4) * (w / 4) + x / 4) * block + (block - 8), was + y * row + (size_t)x * 4u, row);
    memcpy(px, was, (size_t)w * h * 4u); sky_clean(pic, px, was, w, h);
    for (uint32_t y = 0; y < h; y += 4) for (uint32_t x = 0; x < w; x += 4) {
        const size_t o = y * row + (size_t)x * 4u; int same = 1; for (int i = 0; i < 4 && same; i++) same = !memcmp(px + o + i * row, was + o + i * row, 16);
        if (!same) { sky_block_write(at + ((size_t)(y / 4) * (w / 4) + x / 4) * block + (block - 8), px + o, row); n++; } }
    free(px); return n;
}
#endif
