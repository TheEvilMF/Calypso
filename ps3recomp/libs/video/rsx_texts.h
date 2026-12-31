// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The HLSL of a shader, from a program of the title and a recipe: what a draw adds to the program. The draw (get_pso_impl) and the preparation
 * (rsx_prepare.h), which has the recipes of all draws in a list, take it from here, so both get the same text, the same compiled shader and the
 * same pipeline. A recipe is a few numbers and holds nothing of the program, only its hash.
 * Included by rsx_live_draw.c behind ld_acc_form and ld_x32_apply. Any thread; the translators keep static state, so one text at a time. */
#ifndef RSX_TEXTS_H
#define RSX_TEXTS_H
#include "rsx_text_final.h"
#include "livery_form.h"
#include "rsx_evil_relief_form.h"

#define LD_TEXT_CAP (256u * 1024u)

/* What of the shader control word a text depends on. */
static u32 ld_recipe_ctrl(u32 ctrl) { return ctrl == RSX_FP_CTRL_AUTO ? ctrl : (ctrl & 0x40u) | (ctrl & 0xEu ? 0xEu : 0u); }

static SRWLOCK g_ld_text_lock = SRWLOCK_INIT;
static char g_ld_text_raw[LD_TEXT_CAP];         /* under the lock: the translator's text, before the last pass */

/* Over a wide view: towards the middle by the factors in the two free lanes of the viewport constants. What lies on
 * the picture's edge stays there, and a corner of something larger than the picture too, so a fade still covers all of
 * it and a panel that starts at the edge still does. A mark that hangs over one edge goes in whole, and so
 * does everything that is smaller than the picture (g_ld_over_small: the arrows to the opponents touch the edge). What is drawn in
 * perspective (w is not 1: parts of the screen that are 3D models) went through the wide view's own camera already. */
static int ld_text_squeeze(char* text, size_t cap)
{
    static const char at[] = "    Out.col0 = o[1];", more[] =
        "    if (abs(Out.pos.w - 1.0) < 1e-4) { const bool wide_all = vp_posscale.w < 0.0; const float2 wide_a = abs(Out.pos.xy) / max(abs(Out.pos.w), 1e-9); const bool2 wide_on = wide_a > 0.9997, wide_far = wide_a > 1.0003;\n"
        "    if (wide_all || !wide_on.x || (wide_far.x && !wide_on.y)) Out.pos.x *= abs(vp_posscale.w);\n"
        "    if (wide_all || !wide_on.y || (wide_far.y && !wide_on.x)) Out.pos.y *= vp_posoffset.w; }\n";
    char* const p = strstr(text, at); const size_t rest = p ? strlen(p) + 1u : 0u, ml = sizeof more - 1u;
    if (!p || (size_t)(p - text) + rest + ml > cap) return 0;
    memmove(p + ml, p, rest); memcpy(p, more, ml);
    return 1;
}
/* Length of the text in out, or <= 0: this program cannot be drawn. */
static int ld_text_vs(const u8* vp, u32 size, const ld_vs_recipe* r, char* out, u32 cap)
{
    AcquireSRWLockExclusive(&g_ld_text_lock);
    rsx_vp_set_branch_base(r->start);
    rsx_vp_set_branch_bits(r->branch_bits);
    int n = rsx_vp_decompile_compact_ex(vp, size, r->vtex, r->inputs, g_ld_text_raw, sizeof g_ld_text_raw);
    if (n > 0 && r->over >> 1 && rsx_vp_apply_user_clip(g_ld_text_raw, sizeof g_ld_text_raw, r->over >> 1) < 0) {
        static int said; if (!said++) fprintf(stderr, "[clip] a vertex program is not in the expected form: drawn uncut\n");
    }
    if (n > 0 && r->over & 1u && !ld_text_squeeze(g_ld_text_raw, sizeof g_ld_text_raw)) {
        static int said; if (!said++) fprintf(stderr, "[wide] a vertex program is not in the expected form: drawn unsqueezed\n");
    }
    if (n > 0) n = ld_text_final_vs(g_ld_text_raw, out, cap);
    ReleaseSRWLockExclusive(&g_ld_text_lock);
    return n;
}
/* A card without the depth bounds test: the unit on which the program finds the stored depth, one it does not sample; -1 = it samples all 16 and is drawn without its bounds. */
static int ld_bounds_unit(const u8* fp, u32 size) { const u32 sampled = rsx_fp_texture_units(fp, size); int u = 15; while (u >= 0 && (sampled >> u & 1u)) u--; return u; }
/* A draw that touches only some pixels of every 2x2 (ld_fade_mask): fp_alpha.w = which. In the card's pixels, not the title's:
 * at 2x the pattern is as fine as the picture. */
static int ld_text_fade(char* text, size_t cap)
{
    static const char more[] = "    { const uint2 fade_q = uint2(input.position.xy) & 1u; if (!((uint(fp_alpha.w) >> (fade_q.x + 2u * fade_q.y)) & 1u)) discard; }\n";
    char* p = strstr(text, " main(PSInput input)"); p = p ? strstr(p, "{\n") : NULL; const size_t len = strlen(text), ml = sizeof more - 1u;
    if (!p || len + ml + 1u > cap || !strstr(text, "float4 fp_alpha;")) return -1;
    p += 2; memmove(p + ml, p, len - (size_t)(p - text) + 1u); memcpy(p, more, ml); return (int)(len + ml);
}
/* fc: the program's inline constants (rsx_fp_collect_constants). */
static int ld_text_ps(const u8* fp, u32 size, const ld_ps_recipe* r, const rsx_fp_constant_block* fc, char* out, u32 cap)
{
    static const u32 size_one[16][3] = { {1,1}, {1,1}, {1,1}, {1,1}, {1,1}, {1,1}, {1,1}, {1,1}, {1,1}, {1,1}, {1,1}, {1,1}, {1,1}, {1,1}, {1,1}, {1,1} };    /* the last pass puts ld_set[] there */
    char* const t = g_ld_text_raw; const u32 tc = sizeof g_ld_text_raw;
    int gamma = 0, expand = 0, compare = 0;
    for (u32 u = 0; u < 16u; u++) { gamma |= r->gamma[u]; expand |= r->expand[u]; compare |= r->shadow[u].enabled; }
    const u8 *gm = gamma ? r->gamma : NULL, *em = expand ? r->expand : NULL;
    AcquireSRWLockExclusive(&g_ld_text_lock);
    int n = -1; u32 nc = 0;
    for (const rsx_fp_shadow_desc* sh = compare ? r->shadow : NULL;; sh = NULL) {
        n = r->vol || gm || em ? rsx_fp_decompile_buffered_shadow_color_expand_vol_ex(fp, size, r->ctrl, r->cube, r->vol, sh, gm, em, t, tc, &nc)
          : sh ? rsx_fp_decompile_buffered_shadow_ex(fp, size, r->ctrl, r->cube, sh, t, tc, &nc)
               : rsx_fp_decompile_buffered_ex(fp, size, r->ctrl, r->cube, t, tc, &nc);
        if (n > 0 || !sh) break;
        /* The comparison is refused for some fetches (TXB/TXL/TXD on a comparing unit). Drawn uncompared rather than not at all. */
        static u32 said; if (PS3_LOG_FIRST(said, 4)) fprintf(stderr, "[shadow16] a program's comparison was rejected by the translator: translated without it\n");
    }
    if (n > 0 && nc != fc->count) n = -1;
    if (n > 0 && (r->acc >> 2 & 3u) && !livery_form(t, tc, (r->acc >> 2 & 3u) == 2u)) {
        static int said; if (!said++) fprintf(stderr, "[livery] a car's program is not in the expected form: drawn without its finish\n");
        n = -1;
    }
    if (n > 0 && r->acc & 16u) { rl_plan pl; (void)rl_form(t, tc, &pl); }      /* Evil HD's relief; what does not fit stays the title's */
    if (n > 0 && r->acc & 1u && !ld_acc_form(t, fc, 1)) {
        static int said; if (!said++) fprintf(stderr, "[lights] a light's program is not in the expected form after all: not drawn\n");
        n = -1;
    }
    if (n > 0 && r->srgb && rsx_fp_apply_srgb_output(t, tc) < 0) {
        static u32 said; if (PS3_LOG_FIRST(said, 4)) fprintf(stderr, "[tex-decode] sRGB output: program text not in the expected form, drawn without the encode\n");
    }
    if (n > 0 && r->alpha && rsx_fp_apply_alpha_test_buffered(t, tc, 0x200u + r->alpha - 1u) < 0) n = -1;
    if (n > 0 && rsx_fp_apply_unnorm_scale(t, tc, r->unnorm, size_one, r->cube, r->vol) < 0) n = -1;
    if (n > 0 && r->x32 && ld_x32_apply(t, tc, r->x32) < 0) n = -1;
    if (n > 0) n = ld_text_final_ps(t, out, cap);
    if (n > 0 && r->acc & 2u) n = ld_text_fade(out, cap);      /* behind the last pass: the position counts in the card's pixels there, too */
    /* the last one: its line comes first in the program, where the position still counts in the card's pixels */
    const int db = n > 0 && r->bounds ? ld_bounds_unit(fp, size) : -1; if (db >= 0) n = rsx_fp_apply_depth_bounds(out, cap, (u32)db) < 0 ? -1 : (int)strlen(out);
    ReleaseSRWLockExclusive(&g_ld_text_lock);
    return n;
}
#endif
