// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Textures the game only moves. Part of rsx_live_draw.c.
 *
 * Twisted Metal keeps its near textures without gaps in 28 MB of local memory (003CB698, once a picture). When it throws one out,
 * the chip copies everything behind it down, in blocks of 128 KB, up to 4 MB a picture. More than half of a match's slow frames are
 * these pictures (our notes): a fault for each of about 1,080 pages the write watch had protected, and
 * then some 13 textures made anew that were there already, only at another address.
 *  21  the pages a block goes to leave the watch with one call before it, not with a fault each
 *  22  a texture that was copied as a whole keeps its picture, view and hash, and gets its new address */
#ifndef RSX_MOVED_H
#define RSX_MOVED_H
typedef struct { u32 ea, len, done, by; u16 at; } tp_moving;      /* a texture's bytes, how many are through, how far down; its place in the cache */
static struct { tp_moving m[MAX_TEXTURES]; u16 through[MAX_TEXTURES]; u32 n, n_through; int listed; LONGLONG began; } g_mv;

/* An entry leaves the index of the cache; those behind it that would not be found over the gap move up. */
static void tex_index_remove(u32 at)
{
    #define HOME(i) tex_index_hash(g.textures[i].location, g.textures[i].offset, g.textures[i].format, g.textures[i].width, g.textures[i].height)
    const u32 mask = TEX_INDEX_SIZE - 1u; u32 gap = HOME(at);
    while (g_tex_index[gap] != at + 1u) { if (!g_tex_index[gap]) return; gap = (gap + 1u) & mask; }
    for (u32 h = (gap + 1u) & mask; g_tex_index[h]; h = (h + 1u) & mask)
        if (((h - HOME(g_tex_index[h] - 1u)) & mask) >= ((h - gap) & mask)) { g_tex_index[gap] = g_tex_index[h]; gap = h; }
    g_tex_index[gap] = 0;
    #undef HOME
}
/* Another entry with the same key: its place + 1, 0 = none. */
static u32 tex_index_same(const texcache_t* k)
{
    for (u32 h = tex_index_hash(k->location, k->offset, k->format, k->width, k->height); g_tex_index[h]; h = (h + 1u) & (TEX_INDEX_SIZE - 1u)) {
        const texcache_t* e = &g.textures[g_tex_index[h] - 1u];
        if (e != k && e->location == k->location && e->offset == k->offset && e->format == k->format && e->width == k->width && e->height == k->height &&
            e->pitch == k->pitch && e->remap == k->remap && e->cubemap == k->cubemap && e->depth == k->depth) return g_tex_index[h];
    }
    return 0;
}
/* Its memory is as it was when its picture was made; in the pages it shares with neighbours, its own bytes are. */
static int tp_unwritten(const texcache_t* e)
{
    if (vm_clean_since(e->watch_ea, e->watch_len, e->watch_epoch)) return 1;
    u32 from, bytes; const u32 own = tp_own_pages(e->watch_ea, e->watch_len, &from);
    return e->shared && (!own || vm_clean_since(from, own, e->watch_epoch)) && tp_shared_bytes(e->watch_ea, e->watch_len, &bytes) == e->shared;
}
/* Before a block is copied: which textures begin in it or go on in it. The blocks come in rising order and go down, so what a later
 * one takes along is untouched until it comes. */
static void tp_moves(u32 from, u32 to, u32 bytes)
{
    if (!g_mv.listed) {
        g_mv.listed = 1; g_mv.n = g_mv.n_through = 0; g_ld_tex_evict_gen++;      /* what the units were bound to is asked again (optimization 10) */
        for (u32 i = 0; i < g.n_textures; i++) {
            const texcache_t* e = &g.textures[i];
            if (e->tex && !e->location && e->watch_epoch && e->watch_ea >= from) g_mv.m[g_mv.n++] = (tp_moving){ e->watch_ea, e->watch_len, 0, 0, (u16)i };
        }
    }
    if (to >= from || from - to < 4096u) return;
    for (u32 k = 0; k < g_mv.n; k++) {
        tp_moving* const m = &g_mv.m[k]; const u32 a = m->ea + m->done, z = m->ea + m->len;
        if (a == z || a >= from + bytes || z <= from) continue;
        const texcache_t* const e = &g.textures[m->at]; const u32 end = z < from + bytes ? z : from + bytes;
        int whole = from <= a && (!m->done || m->by == from - to);
        if (whole && !m->done) whole = tp_unwritten(e);
        else if (whole) { const u32 p = a & ~4095u, q = (end == z ? end : end + 4095u) & ~4095u; whole = q <= p || vm_clean_since(p, q - p, e->watch_epoch); }
        if (!whole) { m->done = m->len; continue; }                             /* it is made anew when it is drawn again */
        m->by = from - to; m->done = end - m->ea;
        if (end == z) g_mv.through[g_mv.n_through++] = (u16)k;
    }
}
/* After the blocks, before the next look at a texture. */
static void tp_moves_through(void)
{
    g_mv.listed = 0; u32 upto = 0, n = 0; u64 epoch = 0;
    /* All of them leave the index first: one that goes to where a neighbour of its kind is still listed, which moves as well, took that
     * neighbour for the one that lay there before. One let go or lost since the copy (ld_tex_age_out, ld_lost_again) is made anew. */
    for (u32 k = 0; k < g_mv.n_through; k++) {
        const tp_moving* const m = &g_mv.m[g_mv.through[k]]; texcache_t* const e = &g.textures[m->at];
        if (!e->tex || !e->watch_epoch) continue;
        tex_index_remove(m->at); e->offset -= m->by; g_mv.through[n++] = g_mv.through[k];
    }
    g_mv.n_through = n;
    for (u32 k = 0; k < g_mv.n_through; k++) {
        const tp_moving* const m = &g_mv.m[g_mv.through[k]]; texcache_t* const e = &g.textures[m->at]; u32 bytes;
        const u32 old = tex_index_same(e);                                      /* the one that lay there before; its bytes are gone, its place is free */
        if (old) { texcache_t* const o = &g.textures[old - 1u]; retire_texture(o->tex); o->tex = NULL; o->location = 0xFFFFFFFFu; o->last_use_serial = 0; o->watch_epoch = 0;
                   g_tex_dead[g_tex_n_dead++] = (u16)(old - 1u); }
        tex_index_add(m->at);
        e->watch_ea -= m->by;
        if (e->watch_ea + e->watch_len > upto) {                                /* those that lie side by side are watched with one call */
            upto = e->watch_ea + e->watch_len;
            for (u32 j = k + 1u; j < g_mv.n_through; j++) { const tp_moving* const o = &g_mv.m[g_mv.through[j]]; const u32 at = o->ea - o->by;
                if (at < e->watch_ea || at > upto + 4096u) break; if (at + o->len > upto) upto = at + o->len; }
            epoch = vm_watch(e->watch_ea, upto - e->watch_ea);
        }
        e->watch_epoch = epoch ? epoch : vm_watch(e->watch_ea, e->watch_len);
        if (e->shared) e->shared = tp_shared_bytes(e->watch_ea, e->watch_len, &bytes);
        if (e->job) e->job = HD_LATER;                                          /* the thread would read its bytes at the old place */
        g_tc.n2[LT_MOVE]++;
    }
    g_mv.n_through = 0;
}
/* A block of local memory is copied to another place in it without a gap: called before and after. */
void rsx_live_draw_block_copy(u32 from, u32 to, u32 bytes)
{
    g_mv.began = ld_hitch_now();
    if (ld_opt(22)) tp_moves(from, to, bytes);
    if (ld_opt(21)) vm_note_write(to, bytes);
}
void rsx_live_draw_block_copied(void) { LT_END(LT_MOVE, g_mv.began); }
#endif
