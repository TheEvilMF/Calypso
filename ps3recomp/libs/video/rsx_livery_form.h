// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - players' own paint jobs: the finishes (chrome, candy, matt, flakes, glow) and the two sides of a car. A part of rsx_live_draw.c (included there, once, behind ld_acc_wanted).
 * One program of the title paints every car in a match, one more in its menus. For a car that wears a design livery_form.h writes that program anew: it reads the design's sheet of ITS side
 * (so lettering reads the right way round on both) and the finish that lies beside the colour, and puts the result into the title's own four pictures, so every light, shadow and effect of the
 * title works on it. No design on the card: one comparison a draw. A draw that cannot have it (another texture setting, or the pipeline is still being made): the title's program with the
 * first sheet, never a car that is missing.
 */
#ifndef RSX_LIVERY_FORM_H
#define RSX_LIVERY_FORM_H
enum { LIVERY_MATCH = 1, LIVERY_MENU = 2 };           /* g_ld_livery; in a recipe bits 2 and 3 of ld_ps_recipe.acc */
static int g_ld_livery; static u32 g_ld_livery_spot;  /* the draw being set up paints such a car; its design's place on the card */
static const u64 g_ld_livery_fp[3] = { 0, 0xd591f3b7b0ff246cull, 0x86933d2bddbad129ull };      /* rsx_fp_fingerprint_sized of the title's two programs */

/* The draw being set up: a car's paint, and does it wear a design? Before get_pso; what costs least is asked first. */
static int ld_livery_wanted(void)
{
    static int form_ = -1; if (form_ < 0) { const char* e = getenv("LD_LIVERY_FORM"); form_ = !(e && e[0] == '0'); }      /* 0: only the colours, as before 2026-12-23 */
    if (!form_) return 0;
    if ((rsx_dsp_reg(&g.rsx, 0x0220u) & 0x13u) != 0x13u) return 0;      /* the four pictures at once; two of them for a car that fades */
    rsx_dsp_texture t; ld_draw_texture(0, &t);
    if (!t.enabled || (t.format & TEX_FMT_BASE_MASK) != TEX_FMT_DXT45 || t.width != t.height || (t.width != 1024u && t.width != 512u) || t.remap != 0xAAE4u) return 0;
    u32 loc = 0, size = 0; const u32 off = rsx_dsp_fragment_program(&g.rsx, &loc); const u8* const uc = guest_ptr(loc, off, 16);
    const u64 fp = uc ? rsx_fp_fingerprint_sized(uc, 0x10000, &size) : 0;
    const int form = fp == g_ld_livery_fp[LIVERY_MATCH] ? LIVERY_MATCH : fp == g_ld_livery_fp[LIVERY_MENU] ? LIVERY_MENU : 0;
    if (!form || (form == LIVERY_MENU && !rsx_livery_room())) return 0;
    ld_bind_memo_t* const bm = ld_bind_memo_mode() == 1 ? ld_bind_memo_at(0) : NULL;
    const u32 i = (bm && ld_bind_memo_is(bm, 0) ? bm->slot : texture_srv_slot(&t)) - SRV_TEXTURE_BASE;
    if (i >= MAX_TEXTURES || !g.textures[i].livery) return 0;
    const int spot = rsx_livery_place(g.textures[i].livery); if (spot < 0) return 0;
    g_ld_livery_spot = (u32)spot; return form;
}
/* What the new program takes for granted about the textures' settings (it reads them itself). */
static int ld_livery_fits(const u8 gamma[16], u32 gamma_units, u32 expand, u32 cube, u32 other)
{
    if (gamma_units == 0xDu && (gamma[0] & 7u) == 7u && (gamma[2] & 7u) == 7u && (gamma[3] & 7u) == 7u && !expand && !other && cube == (g_ld_livery == LIVERY_MATCH ? 8u : 0u)) return 1;
    static u32 said; if (PS3_LOG_FIRST(said, 8)) fprintf(stderr, "[livery] a car's program with other texture settings (sRGB 0x%X, signed 0x%X, cube 0x%X, others 0x%X): drawn without its finish\n", gamma_units, expand, cube, other);
    return 0;
}
/* How much stronger the level's mirror picture is made: a chrome car is to shine at night, too. By the picture's smallest level, 1 (as it is) to 2. */
static float ld_livery_mirror(void)
{
    static struct { u32 loc, off, frame; float k; } m;
    rsx_dsp_texture t; ld_draw_texture(3, &t);
    if (m.k > 0.f && m.loc == t.location && m.off == t.offset && g_ld_frames - m.frame < 256u) return m.k;
    m.loc = t.location; m.off = t.offset; m.frame = g_ld_frames; m.k = 1.f;
    if (!t.cubemap || (t.format & TEX_FMT_BASE_MASK) != TEX_FMT_DXT45 || !t.width || t.width != t.height || !t.mipmaps || t.width >> (t.mipmaps - 1u) > 4u) return m.k;
    u32 bytes = 0, last = 0; for (u32 l = 0; l < t.mipmaps; l++) { const u32 b = ((t.width >> l ? t.width >> l : 1u) + 3u) / 4u; last = bytes; bytes += b * b * 16u; }
    const u32 face = (bytes + 127u) & ~127u; const u8* const p = guest_ptr(t.location, t.offset, face * 5u + bytes); if (!p) return m.k;
    float sum = 0.f;
    for (u32 f = 0; f < 6u; f++) {
        const u8* const b = p + f * face + last + 8u; const u32 c[2] = { (u32)b[0] | (u32)b[1] << 8, (u32)b[2] | (u32)b[3] << 8 }, at = b[4] & 3u; static const float share[4] = { 0.f, 1.f, 1.f / 3.f, 2.f / 3.f };
        static const float weight[3] = { .2126f, .7152f, .0722f };
        for (u32 k = 0; k < 3u; k++) {
            float v[2]; for (u32 e = 0; e < 2u; e++) v[e] = k == 0 ? (float)(c[e] >> 11) / 31.f : k == 1 ? (float)(c[e] >> 5 & 63u) / 63.f : (float)(c[e] & 31u) / 31.f;
            sum += weight[k] * powf(v[0] + (v[1] - v[0]) * share[at], 2.2f);
        }
    }
    const float k = .12f / (sum / 6.f > 1e-4f ? sum / 6.f : 1e-4f); m.k = k < 1.f ? 1.f : k > 2.f ? 2.f : k;
    static u32 said; if (PS3_LOG_FIRST(said, 32)) fprintf(stderr, "[livery] mirror picture %u:0x%08X: brightness %.3f, strength %.2f\n", t.location, t.offset, (double)(sum / 6.f), (double)m.k);
    return m.k;
}
/* lv[4] of the new program, behind all other constants of a draw */
static void ld_livery_constants(u8* to)
{
    float v[16]; memcpy(v, rsx_livery_params(g_ld_livery_spot), sizeof v);
    if (g_ld_livery == LIVERY_MATCH) v[0] *= ld_livery_mirror();
    memcpy(to, v, sizeof v);
}
/* t4, t5: the design's colour and finish, both sheets, all levels, sharp at a slant; t6: the room that the menus' cars mirror. The title's program reads none of these units. */
static void ld_livery_bind(u32* slots, u32* smp_slots)
{
    rsx_dsp_texture t; ld_draw_texture(0, &t);
    t.wrap = 1u | 1u << 8 | 1u << 16; t.filter = 6u << 16 | 2u << 24; t.control0 = 0x80000000u | 0xFFFu << 7 | 4u << 4;      /* repeat, trilinear, every level, at least 8 times along a surface */
    const u32 base = SRV_LIVERY_BASE + g_ld_livery_spot * LIVERY_VIEWS;
    slots[4] = base; slots[5] = base + 2u; smp_slots[4] = smp_slots[5] = sampler_slot(&t, sampler_key(&t));
    if (g_ld_livery == LIVERY_MENU) { slots[6] = SRV_LIVERY_BASE + LIVERY_SLOTS - 1u; smp_slots[6] = smp_slots[4]; }
}
#endif
