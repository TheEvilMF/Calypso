// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_evil_pack.h: what the third recipe of the Evil HD pack brings besides colour pictures (tools/evilhd/recipe3.h). Part of rsx_live_draw.c.
 *
 * alias.txt in the pack, "<small> <full>" a line: the game keeps most of a level's textures at half their size (the .vram) and streams the full ones in
 * only for what is near. Without this a wall stood there with a quarter of its texels although the pack had it in full: in the scenes looked at 38 to
 * 82 % of the surfaces. Both get the same picture; nothing changes when the full one arrives.
 * Normal maps: BC5, x in red and y in green (kind 5). The title reads x from alpha, y from green, 1 from the rest. */
#ifndef RSX_EVIL_PACK_H
#define RSX_EVIL_PACK_H
static struct ep_alias { u64 key, hash; u16 w, h; }* g_ep_alias; static u32 g_ep_n;
static int ep_order(const void* a, const void* b) { const u64 x = ((const struct ep_alias*)a)->key, y = ((const struct ep_alias*)b)->key; return x < y ? -1 : x > y; }
static void ep_load(const char* dir)
{
    char path[1024], line[96]; snprintf(path, sizeof path, "%s\\alias.txt", dir); free(g_ep_alias); g_ep_alias = NULL; g_ep_n = 0;
    FILE* f = fopen(path, "r"); if (!f) return;
    for (u32 cap = 0; fgets(line, sizeof line, f);) {
        unsigned long long a, b; unsigned aw, ah, bw, bh; if (sscanf(line, "%16llX_%ux%u %16llX_%ux%u", &a, &aw, &ah, &b, &bw, &bh) != 6) continue;
        if (g_ep_n == cap) { void* p = realloc(g_ep_alias, (cap = cap ? cap * 2u : 4096u) * sizeof *g_ep_alias); if (!p) break; g_ep_alias = p; }
        const struct ep_alias n = { (u64)a ^ ((u64)aw << 48) ^ ((u64)ah << 32), b, (u16)bw, (u16)bh }; g_ep_alias[g_ep_n++] = n; }
    fclose(f); if (g_ep_n) qsort(g_ep_alias, g_ep_n, sizeof *g_ep_alias, ep_order);
    fprintf(stderr, "[evil-hd] %u small pictures stand for full ones\n", g_ep_n);
}
/* the full picture a small one stands for, or NULL */
static const struct ep_alias* ep_full(u64 key)
{
    static int off = -1; if (off < 0) { const char* e = getenv("LD_EVIL2_PACK"); off = e && *e == '0'; }
    const struct ep_alias k = { key }; return g_ep_n && !off ? bsearch(&k, g_ep_alias, g_ep_n, sizeof k, ep_order) : NULL;
}
/* which component of a BC5 picture stands for A, R, G, B of the title's (D3D12_SHADER_COMPONENT_MAPPING: 0 red, 1 green, 5 one) */
static const u32 ep_bc5[4] = { 0, 5, 1, 5 };
#endif
