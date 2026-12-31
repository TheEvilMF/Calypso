// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The text of the game's car body program (match P846B440, menus P71E0320) -> the same program with a player's own design. Plain C, for get_pso_impl in rsx_live_draw.c:
 * right after the translation, where ld_acc_form stands, before rsx_fp_apply_srgb_output. 0: the text is not in the expected form, nothing was changed (draw the game's program).
 * Needs livery_hlsl.h (mkhead.py makes it from ../livery_head.hlsl and ../livery_block.hlsl). The cbuffer grows by float4 lv[4] behind fp_alpha. */
#ifndef LIVERY_FORM_H
#define LIVERY_FORM_H
#include <string.h>
#include "livery_hlsl.h"
static void livery_put(char* s, char* at, size_t cut, const char* in) { const size_t n = strlen(in); memmove(at + n, at + cut, strlen(at + cut) + 1u); memcpy(at, in, n); (void)s; }
static int livery_form(char* s, size_t cap, int menu)
{
    static const char dm[] = "Texture2D    rsx_tex[16] : register(t0);\n", d4[] = "Texture2D   rsx_tex4 : register(t4);", d5[] = "Texture2D   rsx_tex5 : register(t5);";
    static const char nm[] = "Texture2D rsx_tex0 : register(t0);\nTexture2D rsx_tex1 : register(t1);\nTexture2D rsx_tex2 : register(t2);\nTexture2D rsx_tex3 : register(t3);\n"
                             "Texture2DArray rsx_tex4 : register(t4);\nTexture2DArray rsx_tex5 : register(t5);\nTextureCube rsx_tex6 : register(t6);\n";
    static const char n4[] = "Texture2DArray rsx_tex4 : register(t4);", n5[] = "Texture2DArray rsx_tex5 : register(t5);";
    static const char al[] = "    float4 fp_alpha;\n};", nl[] = "    float4 fp_alpha;\n    float4 lv[4];\n};", ps[] = "struct PSOutput {", b0[] = "    float4 cc0 = (float4)0;", b1[] = "    PSOutput _out;";
    const char* const defs = menu ? LIVERY_DEFS_MENU : LIVERY_DEFS_MATCH;
    char *a, *b;
    /* everything is there, once and in this order, and there is room */
    const char* const p0 = strstr(s, menu ? dm : d4), * const p1 = menu ? p0 : strstr(s, d5), * const p2 = strstr(s, al), * const p3 = strstr(s, ps), * const p4 = strstr(s, b0), * const p5 = strstr(s, b1);
    if (!p0 || !p1 || !p2 || !p3 || !p4 || !p5 || p4 > p5 || p3 > p4 || !strchr(p4, '\n') || strstr(p5 + 1, b1)) return 0;
    if (!menu && !strstr(s, "TextureCube rsx_tex3 : register(t3);")) return 0;
    if (!strstr(s, "_rsx_srgb2lin(")) return 0;
    if (strlen(s) + sizeof nm + sizeof nl + 64u + strlen(LIVERY_HEAD) + strlen(LIVERY_BLOCK) + strlen(defs) + 1u > cap) return 0;
    a = strstr(s, b0); a = strchr(a, '\n') + 1; b = strstr(s, b1); livery_put(s, a, (size_t)(b - a), LIVERY_BLOCK); livery_put(s, a, 0, defs);      /* from the end to the front: earlier places stay valid */
    livery_put(s, strstr(s, ps), 0, LIVERY_HEAD);
    livery_put(s, strstr(s, al), sizeof al - 1u, nl);
    if (menu) livery_put(s, strstr(s, dm), sizeof dm - 1u, nm);
    else { livery_put(s, strstr(s, d5), sizeof d5 - 1u, n5); livery_put(s, strstr(s, d4), sizeof d4 - 1u, n4); }
    return 1;
}
#endif
