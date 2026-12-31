// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - players' own paint jobs at a draw: a part of rsx_live_draw.c (included there, once, before texture_srv_slot; it needs the texture cache and the descriptor helpers, which are static).
 * The number that stands in a car's picture goes into the cache's entry; which design that is, is asked at every draw (rsx_livery_place). So a design that comes, goes or changes touches neither
 * the title's memory nor a texture.
 */
static void ld_draw_texture(u32 unit, rsx_dsp_texture* out);
static u64 g_ld_livery_bits[MAX_TEXTURES / 64u];      /* the entries with a number: a draw looks here first */
static void ld_livery_note(u32 index, u32 number)
{
    if (!number && rsx_livery_test && g.textures[index].livery == LIVERY_TEST_MARK) return;
    g.textures[index].livery = (u8)number;
    if (number) g_ld_livery_bits[index >> 6] |= 1ull << (index & 63u); else g_ld_livery_bits[index >> 6] &= ~(1ull << (index & 63u));
}
/* At a texture's first use, and whenever it may have been written since the last one. It asks the memory itself: not every texture's bytes are hashed (rsx_texpath.h). */
static void ld_livery_look(u32 index, const rsx_dsp_texture* t)
{
    const u32 span = (t->format & TEX_FMT_BASE_MASK) == TEX_FMT_DXT45 && t->width == t->height ? texture_source_span(t) : 0u;
    const u8* const src = span ? guest_ptr(t->location, t->offset, span) : NULL;
    ld_livery_note(index, src ? rsx_livery_number(t, src, span) : 0u);
}
/* LD_LIVERY_TEST: nobody has to write numbers: a car's picture is unit 0 of the title's program for painted bodies (one in a match, one in the menus) */
static void ld_livery_find(u32 slot)
{
    const u32 i = slot - SRV_TEXTURE_BASE;
    if (i >= MAX_TEXTURES || g.textures[i].livery || (g.textures[i].format & TEX_FMT_BASE_MASK) != TEX_FMT_DXT45 || g.textures[i].width != g.textures[i].height ||
        (g.textures[i].width != 1024u && g.textures[i].width != 512u) || !g_ld_current_pso.valid) return;
    u32 size = 0; const u8* const uc = guest_ptr(g_ld_current_pso.fp_location, g_ld_current_pso.fp_offset, g_ld_current_pso.fp_size);
    const u64 fp = uc ? rsx_fp_fingerprint_sized(uc, g_ld_current_pso.fp_size, &size) : 0;
    if (fp != 0xd591f3b7b0ff246cull && fp != 0x86933d2bddbad129ull) return;
    ld_livery_note(i, LIVERY_TEST_MARK);
    fprintf(stderr, "[livery] test: frame %u, car's picture %u:0x%08X, %u, %u levels, remap %04X, %s\n", g_ld_frames, g.textures[i].location, g.textures[i].offset, g.textures[i].width,
            g.textures[i].dbg_mips, g.textures[i].remap, fp == 0xd591f3b7b0ff246cull ? "match" : "menus");
}
/* Behind the choice of a draw's textures, and behind its memory, which keeps the title's own: a unit that reads a car's picture with a design reads the design's first sheet instead, with all its
 * levels as an Evil HD picture. (units: enabled and read by the program.) */
static void ld_livery_slots(u32 units, u32* slots, u32* smp_slots)
{
    if (rsx_livery_test && (units & 1u)) ld_livery_find(slots[0]);
    for (u32 u = 0; units >> u; u++) {
        const u32 i = slots[u] - SRV_TEXTURE_BASE;
        if (!(units >> u & 1u) || i >= MAX_TEXTURES || !(g_ld_livery_bits[i >> 6] >> (i & 63u) & 1u)) continue;
        const int place = rsx_livery_place(g.textures[i].livery);
        if (place < 0) continue;
        if (g.textures[i].remap != 0xAAE4u) {
            static u32 said; if (PS3_LOG_FIRST(said, 8)) fprintf(stderr, "[livery] unit %u reads a car's picture with its channels as %04X: the factory paint there\n", u, g.textures[i].remap);
            continue;
        }
        rsx_dsp_texture t; ld_draw_texture(u, &t);
        const u32 minf = (t.filter >> 16) & 7u;
        t.filter = (t.filter & ~(7u << 16)) | (minf == 2u || minf == 4u || minf == 6u ? 6u << 16 : 3u << 16);
        t.control0 |= 0xFFFu << 7;                    /* max LOD 15.99 */
        slots[u] = SRV_LIVERY_BASE + (u32)place * LIVERY_VIEWS + 1u;
        smp_slots[u] = sampler_slot(&t, sampler_key(&t));
    }
}
static D3D12_CPU_DESCRIPTOR_HANDLE ld_livery_slot(u32 slot) { return srv_cpu_w(SRV_LIVERY_BASE + slot); }
