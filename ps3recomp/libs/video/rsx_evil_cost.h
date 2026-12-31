// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_evil_cost.h: with LD_GPU_PASSES, every 300 pictures a line of what Evil HD costs the card, part by part:
 *   [evil-cost] on frame 4200: all 6.91 (95 % 8.10, most 9.02) | shadows 0.95 (1.30) light 0.80 (1.21) ...      the middle picture (95 of 100 cost less)
 * The dearer surfaces of the title's own programs (relief, pack) are in `all` only. The middle one is what counts while other programs use the card. */
#ifndef RSX_EVIL_COST_H
#define RSX_EVIL_COST_H
enum { EC_SHADOWS, EC_LIGHT, EC_REF, EC_LIVE, EC_GROUND, EC_ALL, EC_N };
static int ec_part(u32 tag)
{
    if (tag >= 0xE00000F0u && tag <= 0xE00000F8u) return EC_GROUND;
    if (tag < 0xE0000100u || tag >= 0xE0020000u) return -1;
    for (u32 i = 0; i < g_ev.n_name; i++) if (g_ev.name[i].tag == tag) {
        const char* s = g_ev.name[i].say;
        return !strncmp(s, "sun_", 4) || !strncmp(s, "lamp", 4) || !strncmp(s, "headlight", 9) ? EC_SHADOWS : !strncmp(s, "light", 5) ? EC_LIGHT : !strncmp(s, "ref", 3) ? EC_REF : !strncmp(s, "live", 4) ? EC_LIVE : EC_GROUND; }
    return EC_GROUND;
}
static int ec_less(const void* a, const void* b) { const float x = *(const float*)a, y = *(const float*)b; return (x > y) - (x < y); }
static void ev_cost(const double* by, double all)
{
    static float c[EC_N][300]; static u32 n; static int was; const int on = ev_on();
    if (on != was) { was = on; n = 0; }      /* switched: begin anew */
    float t[EC_N] = {0}; t[EC_ALL] = (float)all; for (u32 k = 0; k < g_gp.n_sum; k++) if (by[k] > 0) { const int p = ec_part(g_gp.sum[k].tag); if (p >= 0) t[p] += (float)by[k]; }
    for (int p = 0; p < EC_N; p++) c[p][n] = t[p];
    if (++n < 300u) return;
    n = 0; for (int p = 0; p < EC_N; p++) qsort(c[p], 300, sizeof(float), ec_less);
    fprintf(stderr, "[evil-cost] %s frame %u: all %.2f (95 %% %.2f, most %.2f, least %.2f) | shadows %.2f (%.2f) light %.2f (%.2f) ref %.2f (%.2f) live %.2f (%.2f) ground %.2f (%.2f)\n", on ? "on" : "off", g_ld_frames, c[EC_ALL][150], c[EC_ALL][285], c[EC_ALL][299], c[EC_ALL][3],
        c[0][150], c[0][285], c[1][150], c[1][285], c[2][150], c[2][285], c[3][150], c[3][285], c[4][150], c[4][285]);
}
#endif
