// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_sky_hd.h: Evil HD's pictures of the ten whose painted snow is gone (rsx_sky_swap.h). Part of rsx_live_draw.c.
 * tm_sky_snow.cpp takes the snow off the title's own picture in its memory; that is another picture then, and the pack does not know it. So it says here what its hash is now. Asked for a file for it, the answer is the pack's
 * file of the picture as it was with "|<which>" behind it, and hd_read takes the snow off that one too before anybody sees it, in the thread that loads or on the spot. A mod's picture of the snowy wall is not taken. */
#ifndef RSX_SKY_HD_H
#define RSX_SKY_HD_H
#include "rsx_sky_swap.h"
static const struct { u64 hash; u16 w, h; } k_sky_was[SKY_PAINTED] = { { 0x1F1B0EEE72E629A1ull, 256, 256 }, { 0xA1DBB825B15B5A1Eull, 256, 256 }, { 0xD0C3356132C7C844ull, 256, 256 }, { 0xD9901CD93CBBCA4Aull, 512, 512 },
    { 0x99B632EDE2982F8Cull, 512, 512 }, { 0xAD09534BA31A2676ull, 256, 256 }, { 0x67652FD153C22AB6ull, 256, 256 }, { 0xED0C164B2F1A16A2ull, 256, 256 }, { 0xD61D514198D19279ull, 256, 256 }, { 0x0F152F28CF7C4081ull, 512, 512 } };
static struct { u64 key; int pic; } g_sky_now[32]; static volatile LONG g_sky_n;
/* The title's thread: `size` bytes at a and then `more` at b are picture `pic`, w x h, without its snow. The hash is that of texture_content_hash. */
void rsx_live_draw_sky_clean(int pic, u32 w, u32 h, const u8* a, u32 size, const u8* b, u32 more)
{
    u64 x = 1469598103934665603ull, v; for (u32 i = 0; i + 8u <= size; i += 8u) { memcpy(&v, a + i, 8); x = (x ^ v) * 1099511628211ull; } for (u32 i = 0; i + 8u <= more; i += 8u) { memcpy(&v, b + i, 8); x = (x ^ v) * 1099511628211ull; }
    x ^= ((u64)w << 48) ^ ((u64)h << 32); const LONG n = g_sky_n; for (LONG i = 0; i < n; i++) if (g_sky_now[i].key == x) return;
    if (n < 32 && pic >= 0 && pic < SKY_PAINTED) { g_sky_now[n].key = x; g_sky_now[n].pic = pic; InterlockedExchange(&g_sky_n, n + 1); }
}
static int sky_hd_file(u64 key, char* path, size_t cap)      /* ld_hd_file: 2 = the pack has it */
{
    if (g_evil_hd_on) for (LONG i = 0; i < g_sky_n; i++) if (g_sky_now[i].key == key) {
        const int p = g_sky_now[i].pic; const u64 q = k_sky_was[p].hash ^ ((u64)k_sky_was[p].w << 48) ^ ((u64)k_sky_was[p].h << 32);
        for (u32 j = 0; j < g_ehd_nkeys; j++) if (g_ehd_keys[j] == q) { snprintf(path, cap, "%s\\%016llX_%ux%u.dds|%d", g_ehd_dir, (unsigned long long)k_sky_was[p].hash, k_sky_was[p].w, k_sky_was[p].h, p); return 2; } }
    return 0;
}
static int sky_hd_cut(char* path) { char* bar = strrchr(path, '|'); if (!bar) return -1; *bar = 0; return atoi(bar + 1); }
/* The file's bytes (BC7 as the pack has it, or 32 bits) > the same without snow, 32 bits, all levels, as a DDS file again. NULL: it could not be done, and the title's own is taken. */
static u8* sky_hd_make(int pic, u8* d, long* len)
{
    u32 h, w, f = 0; memcpy(&h, d + 12, 4); memcpy(&w, d + 16, 4); if (*len >= 148 && !memcmp(d + 84, "DX10", 4)) memcpy(&f, d + 128, 4);
    u8 *o = NULL, *was = NULL; const size_t n = (size_t)w * h; int ok = 0;
    if (w >= 8u && h >= 8u && w <= 4096u && h <= 4096u && !((w | h) & 3u) && (o = (u8*)malloc(128u + n * 6u + 64u)) != NULL && (was = (u8*)malloc(n * 4u)) != NULL)
        ok = f == 98u ? (size_t)*len >= 148u + n && sheet_bc7(d + 148, w, h, was) : !f && (size_t)*len >= 128u + n * 4u && memcmp(d + 84, "DXT", 3) ? (memcpy(was, d + 128, n * 4u), 1) : 0;
    if (ok) {
        memset(o, 0, 128); memcpy(o, "DDS ", 4); memcpy(o + 12, &h, 4); memcpy(o + 16, &w, 4); { const u32 bits = 32; memcpy(o + 88, &bits, 4); }
        u8* at = o + 128; memcpy(at, was, n * 4u); sky_clean(pic, at, was, w, h); u32 levels = 1;
        while (w > 1u || h > 1u) { const u32 w2 = w > 1u ? w / 2u : 1u, h2 = h > 1u ? h / 2u : 1u; u8* to = at + (size_t)w * h * 4u; const size_t dx = w > 1u ? 4u : 0u, dy = h > 1u ? (size_t)w * 4u : 0u;
            for (u32 y = 0; y < h2; y++) for (u32 x = 0; x < w2; x++) for (u32 c = 0; c < 4u; c++) { const u8* q = at + (size_t)y * 2u * dy + (size_t)x * 2u * dx + c; to[((size_t)y * w2 + x) * 4u + c] = (u8)((q[0] + q[dx] + q[dy] + q[dx + dy] + 2) >> 2); }
            at = to; w = w2; h = h2; levels++; }
        memcpy(o + 28, &levels, 4); *len = (long)(at + 4 - o); }
    free(was); free(d); if (!ok) { free(o); o = NULL; } return o;
}
#endif
