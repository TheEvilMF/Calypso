// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_names_letters.h: names that burn: which draw of the title has the letters of a marked name, and what its corners become (rsx_names.h, rsx_names_draw.h). A part of rsx_live_draw.c, behind dc_vertex_attr. */
#ifndef RSX_NAMES_LETTERS_H
#define RSX_NAMES_LETTERS_H
/* The films (Scaleform) draw a text with one program of each kind: corner = place (0), color as alpha, red, green, blue (3), place in the letter picture (8); vertex program at 0, place = four products with constants 0 to 3; pixel
 * program of 96 bytes: picture * color * (factor in it at +80) + (what is added, at +48). Seen in all menus of 1.06 (2027-01-02, LD_NAMES_TEST=log). */
enum { NM_MASK = 0x0109, NM_COLOR = 3, NM_PLACE = 8 };
#define NM_PROGRAM 0xa3e66f1d80b2fbb1ull
/* Is the draw being set up one with the films' letter picture (1024 x 1024, 8 bit)? Only asked while there are marks. */
static int names_letters(const rsx_vertex_layout_plan* lay)
{
    if (!g_names.n || lay->mask != NM_MASK || !(rsx_dsp_reg(&g.rsx, 0x1A0Cu) >> 31) || rsx_dsp_vp_start(&g.rsx)) return 0;
    rsx_dsp_texture t; ld_draw_texture(0u, &t); return t.width == 1024u && t.height == 1024u && (t.format & TEX_FMT_BASE_MASK) == TEX_FMT_B8 && ld_vertex_compact_payload();
}
/* Over a wide view the title's picture stands in the middle of the screen (rsx_texts.h): the same for the quad. */
static void names_shape(const float xf[8], float p[2]) { if (xf[3] != 0.0f) p[0] *= fabsf(xf[3]); if (xf[7] != 0.0f) p[1] *= fabsf(xf[7]); }
static int names_program(const float p[2], float clip[2])
{
    float c[4][4]; memcpy(c, g.rsx.constants, sizeof c); const float w = c[3][0] * p[0] + c[3][1] * p[1] + c[3][3]; if (!(fabsf(w) > 1e-6f)) return 0;
    for (int i = 0; i < 2; i++) clip[i] = (c[i][0] * p[0] + c[i][1] * p[1] + c[i][3]) / w; return fabsf(clip[0]) < 64.f && fabsf(clip[1]) < 64.f;
}
static int names_factor(float mul[4])      /* what the film does to the text's color just now; 0: another program */
{
    u32 loc = 0, size = 0; const u32 off = rsx_dsp_fragment_program(&g.rsx, &loc); const u8* const uc = guest_ptr(loc, off, 96); if (!uc || rsx_fp_fingerprint_sized(uc, 0x10000, &size) != NM_PROGRAM || size != 96u) return 0;
    for (int i = 0; i < 4; i++) { const u32 w = rsx_fp_read_word(uc + 80 + 4 * i); memcpy(&mul[i], &w, 4); if (!(mul[i] >= 0.f)) mul[i] = 0; if (mul[i] > 1.f) mul[i] = 1; } return 1;
}
static const rsx_name* names_marked(u32 mark)      /* under its lock */
{
    for (int i = 0; i < g_names.n; i++) if (g_names.s[i].mark == mark) return &g_names.s[i]; return NULL;
}
static float g_ld_name_quad[4];      /* the quad round the name in the film's own units: left, foot side, right, top */
static float g_ld_name_fade;
/* The corners of the draw being set up: six a letter. A text can come twice in one draw, its black glow in front; letters in a mark's color are a name, black ones its glow, which ours replaces; any other color: not ours. Everything
 * for names_draw is worked out here; the corners themselves stay as they are, for the title's own draw if ours cannot be. */
static int names_take(u32 prim)
{
    if (prim != 5u /* triangles */ || dc.n_verts % 6u || dc.n_verts > 1200u || !names_ready()) return 0; float box[NAMES_LETTERS][4], at[NAMES_LETTERS][4], alpha = 1, mul[4]; rsx_name is; u32 mark = 0; int n = 0; memset(&is, 0, sizeof is);
    for (u32 first = 0; first < dc.n_verts; first += 6u) {
        float fb[4]; const float* const c = dc_vertex_attr(first, NM_COLOR, fb); const u32 col = (u32)(c[1] * 255.0f + .5f) << 16 | (u32)(c[2] * 255.0f + .5f) << 8 | (u32)(c[3] * 255.0f + .5f); if (!col) continue;
        if (!mark) { AcquireSRWLockShared(&g_names.lock); const rsx_name* const s = names_marked(col); if (s) is = *s; ReleaseSRWLockShared(&g_names.lock); if (!s) return 0; mark = col; alpha = c[0]; }
        if (col != mark || n >= NAMES_LETTERS) return 0; float *const b = box[n], *const u = at[n]; b[0] = b[1] = 1e30f; b[2] = b[3] = -1e30f;
        for (u32 k = 0; k < 6u; k++) { float f0[4], f1[4]; const float *const p = dc_vertex_attr(first + k, 0, f0), *const t = dc_vertex_attr(first + k, NM_PLACE, f1); if (!(fabsf(p[0]) < 1e6f) || !(fabsf(p[1]) < 1e6f)) return 0;
            if (p[0] < b[0]) { b[0] = p[0]; u[0] = t[0]; } if (p[0] > b[2]) { b[2] = p[0]; u[2] = t[0]; } if (p[1] < b[1]) { b[1] = p[1]; u[1] = t[1]; } if (p[1] > b[3]) { b[3] = p[1]; u[3] = t[1]; } }      /* y downwards */
        if (b[2] <= b[0] || b[3] <= b[1]) continue; n++; }      /* a space */
    if (!n || !names_factor(mul)) return 0;
    /* the foot line: the lower edge most letters share; a capital: the highest of those that stand on it */
    float tall = 0; for (int i = 0; i < n; i++) if (box[i][3] - box[i][1] > tall) tall = box[i][3] - box[i][1]; const float near_ = tall * .06f; float foot = box[0][3], cap = 0; int most = 0;
    for (int i = 0; i < n; i++) { int with = 0; for (int k = 0; k < n; k++) with += fabsf(box[k][3] - box[i][3]) <= near_; if (with > most) { most = with; foot = box[i][3]; } }
    for (int i = 0; i < n; i++) if (fabsf(box[i][3] - foot) <= near_ && foot - box[i][1] > cap) cap = foot - box[i][1]; if (cap < tall * .4f) cap = tall * .75f;
    float left = 1e30f, right = -1e30f; for (int i = 0; i < n; i++) { if (box[i][0] < left) left = box[i][0]; if (box[i][2] > right) right = box[i][2]; if (fabsf(box[i][3] - box[0][3]) > 3 * cap) return 0; }      /* two lines are no name */
    names_cb* const c = &g_ld_name_cb; memset(c, 0, sizeof *c); const float L = (right - left) / cap; if (!(L > .2f) || L > 40.f) return 0; const float wide = (NAMES_STRIP_W - 4) / (L + 2 * NAMES_SIDE);
    static const float FACTOR[6] = { 1, .5f, .75f, 1, 1.4f, 1.9f }; float k = FACTOR[is.speed >= 1 && is.speed <= 5 ? is.speed : 3]; if ((is.effect == 8 || is.effect == 11) && k > 1.15f) k = 1.15f;      /* no strobe light */
    static LARGE_INTEGER per; if (!per.QuadPart) QueryPerformanceFrequency(&per); LARGE_INTEGER now; QueryPerformanceCounter(&now); const double s_ = fmod((double)now.QuadPart / (double)per.QuadPart * k + fmod(L * 7.13f + n * 3.7f, 40.0f), 512.0);      /* two names of the same kind do not move alike */
    c->a[0] = L; c->a[1] = (float)s_; c->a[3] = is.effect; c->b[0] = wide < NAMES_CAP ? wide : NAMES_CAP; c->b[1] = NAMES_UP; c->b[2] = NAMES_DOWN; c->b[3] = NAMES_SIDE; for (int i = 0; i < 3; i++) { for (int j = 0; j < 3; j++) c->c[i][j] = is.rgb[i][j] / 255.0f; c->c[i][3] = mul[i]; }
    for (int i = 0; i < n; i++) { c->letter[i][0] = (box[i][0] - left) / cap; c->letter[i][1] = (foot - box[i][3]) / cap; c->letter[i][2] = (box[i][2] - left) / cap; c->letter[i][3] = (foot - box[i][1]) / cap; c->pic[i][0] = at[i][0]; c->pic[i][1] = at[i][3]; c->pic[i][2] = at[i][2]; c->pic[i][3] = at[i][1]; }
    g_ld_name_quad[0] = left - NAMES_SIDE * cap; g_ld_name_quad[1] = foot + NAMES_DOWN * cap; g_ld_name_quad[2] = right + NAMES_SIDE * cap; g_ld_name_quad[3] = foot - (1 + NAMES_UP) * cap; g_ld_name_fade = alpha * mul[3]; return n;
}
/* Its draw, in place of the title's: where the title's own vertex program and the screen's shape (xf: posscale and posoffset) put the quad. */
static int names_put(const float xf[8], D3D12_CPU_DESCRIPTOR_HANDLE rtv, int sixteen, const D3D12_VIEWPORT* port, const D3D12_RECT* cut, u32 letters)
{
    float q[3][2]; const float* const r = g_ld_name_quad; const float p[3][2] = { { r[0], r[1] }, { r[2], r[1] }, { r[0], r[3] } };      /* lower left, lower right, upper left */
    for (int i = 0; i < 3; i++) { float clip[2]; if (!names_program(p[i], clip)) return 0; q[i][0] = clip[0] * xf[0] + xf[4]; q[i][1] = clip[1] * xf[1] + xf[5]; names_shape(xf, q[i]); }
    const float corner[2][4] = { { q[0][0], q[0][1], q[1][0] - q[0][0], q[1][1] - q[0][1] }, { q[2][0] - q[0][0], q[2][1] - q[0][1], 0, 0 } }; return names_draw(corner, g_ld_name_fade, rtv, sixteen, port, cut, letters);
}
static int names_look(u32 prim, const rsx_vertex_layout_plan* lay)
{
    if (!g_names.n || !names_letters(lay) || dc.range_mode || !dc.n_verts) return 0;
    if (dc.cv_deferred) { if (!rsx_vertex_fetch_many(&dc.fetch_plan, dc.refs, dc.n_refs, dc.compact_verts)) memset(dc.compact_verts, 0, (size_t)dc.n_refs * dc.layout.stride); dc.cv_deferred = 0; }
    const int n = names_take(prim); static int log = -1; if (log < 0) { const char* e = getenv("LD_NAMES_TEST"); log = e && !strcmp(e, "log"); }
    if (log && g_ld_frames % 300u == 0u) {
        char l[600]; int k = 0; l[0] = 0; for (u32 v = 0; v < dc.n_verts && k < 540; v += 6u) { float fb[4]; const float* const c = dc_vertex_attr(v, NM_COLOR, fb); k += snprintf(l + k, sizeof l - k, " %02X%02X%02X", (u32)(c[1] * 255 + .5f), (u32)(c[2] * 255 + .5f), (u32)(c[3] * 255 + .5f)); }
        u32 loc = 0, size = 0; const u32 off = rsx_dsp_fragment_program(&g.rsx, &loc); const u8* const uc = guest_ptr(loc, off, 16); const u64 fp = uc ? rsx_fp_fingerprint_sized(uc, 0x10000, &size) : 0;
        fprintf(stderr, "[names] frame %u prim %u corners %u fp %016llx %u stencil %u taken %d%s\n", g_ld_frames, prim, dc.n_verts, (unsigned long long)fp, size, rsx_dsp_reg(&g.rsx, 0x0328u) & 1u, n, l);
    }
    return n;
}
#endif
