// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_evil_light.h: Evil HD's light: fire and glow light what stands around them, air in which sun, lamps and fire are seen, light that surfaces give each other, a finer and wider glow.
 * The shaders are in rsx_evil_light.hlsl (rsx_evil_light_hlsl.h is made from it by tools/evil_bench/hlsl2h.py). Included by rsx_evil_parts.h.
 *
 * Fire: the title draws its fire, glows and flashes as particles into a picture of their own, without a depth, and gives an explosion one lamp at most. Where they are comes from their
 * draws' vertices (evl_draw: the middle of every particle, a few hundred a frame), put together to at most 32 balls that keep their place in the list from frame to frame. How much
 * light and of which colour is measured on the card in the title's own picture of them: so the light has the effect's own colour, flicker and fade, and nothing has to be known about it.
 * LD_EVIL2_LIGHT=0: all of it off. Single things by the live file (evil2 light.*): 0 = without it. */
#ifndef RSX_EVIL_LIGHT_H
#define RSX_EVIL_LIGHT_H
#include "rsx_evil_light_hlsl.h"

enum { EVL_RAW = 768, EVL_GONE = 30 };      /* particles taken a frame; frames a ball stays after its last particle, going out */
static struct { float raw[EVL_RAW][4]; u32 n; u32 frame, done; struct { float p[3], r, w, born; u32 seen; } ball[EV_FIRES]; } g_evl = { .frame = ~0u, .done = ~0u };

/* The particles' fragment programs that are no light: smoke and dust, the sun's rays, clears, falling snow (thousands of flakes: they were taken for fires and got the real fires' light). Everything else that is a quad with a place in the world may shine; if it does not, the measuring finds nothing. */
static int evl_shines(u64 fp) { return fp != 0xD08E034230B401A0ull && fp != 0x3CC5C43D3406DE8Full && fp != 0x36E1998D85FEF7D9ull && fp != 0x2ED10D63EAFEDF3Bull && fp != 0x9C582B4DBDE90C4Bull; }

/* What hangs on a car or a man (its flames, its muzzle's flash, its jet) has its particles in that thing's own space: constants 0 to 3 of the title's particle programs are the way from there to the
 * camera, and the camera's own place comes back out with the view's inverse. 0: they stand in the world already. */
static int evl_hangs(float m[4][3])
{
    const float (*c)[4] = (const float(*)[4])g.rsx.constants; if (c[3][3] != 1.0f || c[0][3] != 0.0f || c[1][3] != 0.0f || c[2][3] != 0.0f) return 0;
    rsx_dsp_viewport vp; rsx_dsp_get_viewport(&g.rsx, &vp); const u32 t = ev_table(0); if (!t) return 0; u32 v = 0; float best = 1e9f;
    for (u32 e = 0; e < g_ev.views && e < 4u; e++) { const float* q = g_ev.f[e].rect; const float k = 2.0f * g_ev.f[e].time[2], x = q[0] / k - (float)vp.x, y = q[1] / k - (float)vp.y, d = x * x + y * y; if (d < best) { best = d; v = e; } }      /* the picture of the particles is half as wide as the title's */
    float o[4][3]; for (u32 a = 0; a < 4u; a++) for (u32 b = 0; b < 3u; b++) o[a][b] = ev_be(t + 0x20u + v * 0x340u + 0xC0u + a * 16u + b * 4u);
    float off = 0.0f; for (u32 a = 0; a < 4u; a++) for (u32 b = 0; b < 3u; b++) { m[a][b] = c[a][0] * o[0][b] + c[a][1] * o[1][b] + c[a][2] * o[2][b] + (a == 3u ? o[3][b] : 0.0f); const float d = fabsf(m[a][b] - (a == b ? 1.0f : 0.0f)); if (a < 3u ? d > off : d > 2.0f) off = a < 3u ? d : 1.0f; }
    if (off < 0.01f) return 0;
    for (u32 a = 0; a < 3u; a++) { const float l = m[a][0] * m[a][0] + m[a][1] * m[a][1] + m[a][2] * m[a][2]; if (!(l > 0.0001f && l < 10000.0f)) return 0; }
    return 1;
}
/* A particle draw of the title: remember where its particles are. first, n: its vertices, four a particle; the place is attribute 0, one for four vertices */
static void evl_run(int stage);
static void evl_draw(u32 target, u32 first, u32 n)
{
    const surface_t* s = &g.surfaces[target]; if (g_ev.phase < 5 || s->offset != 0x1BE0000u || s->location || g.rsx.current_primitive != 8u || n < 4u || !ev_on()) return;
    if (g_evl.frame != g_ld_frames) { g_evl.frame = g_ld_frames; g_evl.n = 0; }
    rsx_dsp_vertex_attr a; rsx_dsp_get_vertex_attr(&g.rsx, 0, &a); if (a.type != RSX_VTX_TYPE_FLOAT || a.size < 3u || a.frequency < 2u) return;
    static u32 at_last, loc_last; static u64 fp_last; const ld_pso_metadata* p = &g_ld_current_pso;
    if (p->fp_offset != at_last || p->fp_location != loc_last || !fp_last) { const u8* fu = guest_ptr(p->fp_location, p->fp_offset, p->fp_size); if (!fu) return; fp_last = rsx_fp_structural_hash(fu, p->fp_size, LD_HASH_SEED); at_last = p->fp_offset; loc_last = p->fp_location; }
    if (!evl_shines(fp_last)) return;
    const u32 k = n / 4u, base = rsx_dsp_vertex_data_base_offset(&g.rsx), step = k > 128u ? (k + 127u) / 128u : 1u; const float w = (float)step; float m[4][3]; const int hangs = evl_hangs(m);
    for (u32 q = 0; q < k && g_evl.n < EVL_RAW; q += step) {
        float v[4]; if (!fetch_attr(0, base, first + q * 4u, 0, v)) return;
        if (!(fabsf(v[0]) < 30000.0f && fabsf(v[1]) < 30000.0f && fabsf(v[2]) < 30000.0f)) continue;
        if (hangs) { float h[3]; for (u32 b = 0; b < 3u; b++) h[b] = v[0] * m[0][b] + v[1] * m[1][b] + v[2] * m[2][b] + m[3][b]; memcpy(v, h, 12); }
        memcpy(g_evl.raw[g_evl.n], v, 12); g_evl.raw[g_evl.n++][3] = w;
    }
}
static float evl_apart(const float* a, const float* b) { const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrtf(x * x + y * y + z * z); }

/* Once a frame: the particles become balls, each ball finds itself in the list of the last frame, and the list goes to all views */
static void evl_balls(void)
{
    if (g_evl.done == g_ld_frames) return;
    g_evl.done = g_ld_frames; const u32 n = g_evl.frame == g_ld_frames ? g_evl.n : 0u;
    static struct { double s[3], q; float m[3], w; } c[EV_FIRES * 2]; u32 nc = 0; const float most = (float)(EV_FIRES * 2);
    for (u32 i = 0; i < n; i++) {
        const float* v = g_evl.raw[i]; float near2 = 1e9f; for (u32 e = 0; e < g_ev.views; e++) { const float d = evl_apart(v, g_ev.f[e].eye); if (d < near2) near2 = d; }
        if (near2 > 900.0f) continue;
        float m = 3.0f + 0.035f * near2, best = 1e9f; u32 b = 0; for (u32 k = 0; k < nc; k++) { const float d = evl_apart(v, c[k].m); if (d < best) { best = d; b = k; } }
        if (best > m && nc < (u32)most) { b = nc++; memset(&c[b], 0, sizeof c[b]); memcpy(c[b].m, v, 12); }
        const float w = v[3]; for (u32 q = 0; q < 3u; q++) c[b].s[q] += (double)v[q] * w; c[b].q += ((double)v[0] * v[0] + (double)v[1] * v[1] + (double)v[2] * v[2]) * w; c[b].w += w;
        for (u32 q = 0; q < 3u; q++) c[b].m[q] = (float)(c[b].s[q] / c[b].w);
    }
    int taken[EV_FIRES * 2] = {0};
    for (u32 j = 0; j < EV_FIRES; j++) if (g_evl.ball[j].w > 0.0f) {      /* who was there keeps his place */
        float best = 1e9f; u32 b = 0; for (u32 k = 0; k < nc; k++) if (!taken[k]) { const float d = evl_apart(g_evl.ball[j].p, c[k].m); if (d < best) { best = d; b = k; } }
        if (best < 8.0f + g_evl.ball[j].r) {
            taken[b] = 1; const float w = c[b].w; double v2 = c[b].q / w; for (u32 q = 0; q < 3u; q++) v2 -= (c[b].s[q] / w) * (c[b].s[q] / w);
            const float r = 1.5f + (float)sqrt(v2 > 0.0 ? v2 : 0.0), f = best > 3.0f ? 1.0f : 0.5f; for (u32 q = 0; q < 3u; q++) g_evl.ball[j].p[q] += (c[b].m[q] - g_evl.ball[j].p[q]) * f;
            g_evl.ball[j].r += (r - g_evl.ball[j].r) * 0.3f; g_evl.ball[j].w = w; g_evl.ball[j].seen = g_ld_frames;
        } else if (g_ld_frames - g_evl.ball[j].seen > (u32)EVL_GONE) g_evl.ball[j].w = 0.0f;
    }
    for (u32 k = 0; k < nc; k++) if (!taken[k]) {      /* the new ones: a free place, or that of the smallest one when they are bigger */
        u32 j = 0, least = 0; for (; j < EV_FIRES && g_evl.ball[j].w > 0.0f; j++) if (g_evl.ball[j].w < g_evl.ball[least].w) least = j;
        if (j == EV_FIRES) { if (g_evl.ball[least].w >= c[k].w) continue; j = least; }
        const float w = c[k].w; double v2 = c[k].q / w; for (u32 q = 0; q < 3u; q++) v2 -= (c[k].s[q] / w) * (c[k].s[q] / w);
        memcpy(g_evl.ball[j].p, c[k].m, 12); g_evl.ball[j].r = 1.5f + (float)sqrt(v2 > 0.0 ? v2 : 0.0); g_evl.ball[j].w = w; g_evl.ball[j].seen = g_ld_frames; g_evl.ball[j].born = (float)(g_ld_frames & 0xFFFFFu);
    }
    u32 top = 0; memset(g_ev.fire, 0, sizeof g_ev.fire); memset(g_ev.nfire, 0, sizeof g_ev.nfire);
    for (u32 j = 0; j < EV_FIRES; j++) if (g_evl.ball[j].w > 0.0f) {
        memcpy(g_ev.fire[j], g_evl.ball[j].p, 12); g_ev.fire[j][3] = g_evl.ball[j].seen == g_ld_frames ? g_evl.ball[j].r : -g_evl.ball[j].r; top = j + 1u; }
    g_ev.nfire[0] = (float)top;
}
/* The four balls whose light is reckoned for every pixel and gets shadows: big and near to one of the players, and who has it keeps it unless another one is clearly better */
static void evl_four(float* four)
{
    static int had[4] = { -1, -1, -1, -1 }; float worth[EV_FIRES]; int now[4];
    for (u32 j = 0; j < EV_FIRES; j++) { float near2 = 1e9f; for (u32 e = 0; e < g_ev.views; e++) { const float d = evl_apart(g_evl.ball[j].p, g_ev.f[e].eye); if (d < near2) near2 = d; } worth[j] = g_evl.ball[j].w > 0.0f ? sqrtf(g_evl.ball[j].w) * g_evl.ball[j].r / (20.0f + near2) : 0.0f; for (u32 q = 0; q < 4u; q++) if (had[q] == (int)j) worth[j] *= 1.5f; }
    for (u32 q = 0; q < 4u; q++) { int b = -1; for (u32 j = 0; j < EV_FIRES; j++) if (worth[j] > 0.0f && (b < 0 || worth[j] > worth[b])) b = (int)j; now[q] = b; if (b >= 0) worth[b] = 0.0f; }
    for (u32 q = 0; q < 4u; q++) { int keep = 0; for (u32 e = 0; e < 4u; e++) keep |= had[q] == now[e] && now[e] >= 0; if (!keep) had[q] = -1; }      /* each stays in its channel */
    for (u32 e = 0; e < 4u; e++) { if (now[e] < 0) continue; int in = 0; for (u32 q = 0; q < 4u; q++) in |= had[q] == now[e]; for (u32 q = 0; q < 4u && !in; q++) if (had[q] < 0) { had[q] = now[e]; in = 1; } }
    for (u32 q = 0; q < 4u; q++) four[q] = (float)had[q];
}

#define EVL_PASS(id, say, entry, cs, fmt) { say, g_evl_hlsl, sizeof g_evl_hlsl - 1, entry, cs, fmt, 0 }
enum { EVL_SUN, EVL_CELLS, EVL_FLUX, EVL_SRC, EVL_BOUNCE, EVL_SHADE, EVL_SHADE2, EVL_AIR, EVL_LIGHT, EVL_DOWN, EVL_UP, EVL_SCENE, EVL_FAR, EVL_PASSES };
static ev_pass g_evl_pass[EVL_PASSES] = {
    EVL_PASS(0, "light", "ps_sunair", 0, DXGI_FORMAT_R16G16B16A16_FLOAT), EVL_PASS(0, "light", "ps_cells", 0, DXGI_FORMAT_R16G16B16A16_FLOAT), EVL_PASS(0, "light", "ps_flux", 0, DXGI_FORMAT_R16G16B16A16_FLOAT),
    EVL_PASS(0, "light", "cs_src", 1, DXGI_FORMAT_R16G16B16A16_FLOAT), EVL_PASS(0, "light", "cs_bounce", 1, DXGI_FORMAT_R16G16B16A16_FLOAT), EVL_PASS(0, "light", "ps_shade", 0, DXGI_FORMAT_R8G8B8A8_UNORM),
    EVL_PASS(0, "light", "ps_shade2", 0, DXGI_FORMAT_R8G8B8A8_UNORM), EVL_PASS(0, "light", "cs_air", 1, DXGI_FORMAT_R16G16B16A16_FLOAT), EVL_PASS(0, "light", "ps_light", 0, DXGI_FORMAT_R16G16B16A16_FLOAT),
    EVL_PASS(0, "light", "ps_down", 0, DXGI_FORMAT_R16G16B16A16_FLOAT), EVL_PASS(0, "light", "ps_up", 0, DXGI_FORMAT_R16G16B16A16_FLOAT), EVL_PASS(0, "light", "ps_scene", 0, DXGI_FORMAT_R16G16B16A16_FLOAT), EVL_PASS(0, "light", "ps_far", 0, DXGI_FORMAT_R32_FLOAT) };
static ev_tex* evl_get(const char* name, u32 w, u32 h) { return ev_get(name, w, h, DXGI_FORMAT_R16G16B16A16_FLOAT); }

/* The title's own pass that lays the particles over the picture is left out: ps_scene does it. Not with an upscaler, which wants to know the particles' cover from that pass. */
static int g_evl_own;
static int evl_lays_particles(void) { g_evl_own = 0; if (!ev_on() || g_ups_on || g_ev.sp == LD_INVALID_SURFACE || !g_evl_pass[EVL_SCENE].pso || !g_evl_pass[EVL_FAR].pso) return 0;
    for (u32 i = 0; i < g_ev.n_part; i++) if (g_ev.part[i].run == evl_run) return g_evl_own = ev_live("light.edges", 1.0f) > 0.0f; return 0; }
static void evl_run(int stage)
{
    enum { AH = 352 }; const u32 CW = LD_SA(LD_SQ(&g.surfaces[g_ev.sa])), AW = 4u * CW;      /* the air's picture, at every size of the scene: 640 x 352 at 16:9, as many more across as the picture is wider; the cells' is a quarter of it */
    static u32 sun_frame = ~0u, air_frame = ~0u, flip; ev_pass* P = g_evl_pass; ev_tex *t[6], *x[6];
    const float sun = ev_live("light.sun", 1.0f), lamp = ev_live("light.lamp", 1.0f), fire = ev_live("light.fire", 1.0f), bounce = ev_live("light.bounce", 1.0f), glow = ev_live("light.glow", 1.0f), debug = ev_live("light.debug", 0.0f);
    float u[64] = {0};
    if (stage == EV_SUN) {      /* the sun's four maps stand only now */
        t[0] = evl_get("evl sun", AW, AH); u[0] = ev_live("light.sun.far", 900.0f); u[1] = ev_live("light.sun.high", 70.0f); u[2] = ev_live("light.sun.out", 0.0012f);
        if (sun > 0.0f && t[0] && g_ev.src[EV_T_SHADOW] && ev_run(&P[EVL_SUN], t, 1, NULL, 0, u, 16)) sun_frame = g_ld_frames;
        return;
    }
    if (stage == EV_OPAQUE) {
        static LARGE_INTEGER last, fq; LARGE_INTEGER now; if (!fq.QuadPart) QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&now); const double gone = (double)(now.QuadPart - last.QuadPart) * 1000.0 / (double)fq.QuadPart; last = now;
        const float ms = gone > 0.5 ? gone < 50.0 ? (float)gone : 50.0f : 0.5f;      /* what comes and goes does so in ms, at every frame rate */
        evl_balls(); flip ^= 1u; const int fires = fire > 0.0f && g_ev.nfire[0] > 0.0f;
        ev_tex *cells = evl_get("evl cells", CW, 88), *flux = evl_get(flip ? "evl flux 1" : "evl flux 0", 80, 4), *flux_old = evl_get(flip ? "evl flux 0" : "evl flux 1", 80, 4), *shade = ev_get("evl shade", AW, AH, DXGI_FORMAT_R8G8B8A8_UNORM), *shade2 = ev_get("evl shade 2", AW, AH, DXGI_FORMAT_R8G8B8A8_UNORM);
        ev_tex *src[2] = { evl_get("evl src", 64, 36), evl_get("evl src at", 64, 36) }, *bn[2] = { evl_get("evl bounce", CW, 88), evl_get("evl bounce to", CW, 88) }, *air[4] = { evl_get("evl air", AW, AH), evl_get("evl air fire", AW, AH), evl_get("evl round", AW, AH), evl_get("evl round to", AW, AH) }, *sa = evl_get("evl sun", AW, AH);
        if (!cells || !flux || !flux_old || !shade || !shade2 || !src[0] || !src[1] || !bn[0] || !bn[1] || !air[0] || !air[1] || !air[2] || !air[3] || !sa) return;
        float four[4] = { -1, -1, -1, -1 }; if (fires) evl_four(four);
        const float much = fires ? fire * ev_live("light.fire.much", 16.0f) : 0.0f; const int sun_there = sun_frame == g_ld_frames;
        if (fires) { u[0] = ev_live("light.fire.smoke", 0.45f); ev_run(&P[EVL_CELLS], &cells, 1, NULL, 0, u, 16); }
        { x[0] = cells; x[1] = flux_old; x[2] = sa; x[3] = bn[1]; u[0] = 1.0f - expf(-ms / ev_live("light.fire.rise", 20.0f)); u[1] = 1.0f - expf(-ms / ev_live("light.fire.fall", 60.0f)); u[2] = expf(-ms / ev_live("light.fire.gone", 90.0f)); u[3] = ev_live("light.fire.day", 100.0f); u[4] = ev_live("light.fire.day.most", 3.0f); u[5] = 1.0f - expf(-ms / 250.0f); u[6] = ev_live("light.fire.ref", 20.0f); u[7] = ev_live("light.fire.even", 0.4f); u[8] = ev_live("light.fire.behind", 1.5f); u[9] = ev_live("light.fire.orange", 0.5f); ev_run(&P[EVL_FLUX], &flux, 1, x, 4, u, 16); }
        if (four[0] >= 0 || four[1] >= 0 || four[2] >= 0 || four[3] >= 0) {
            memcpy(u, four, 16); u[4] = ev_live("light.shadow.far", 40.0f); u[5] = ev_live("light.shadow.thick", 5.0f); u[6] = much; u[7] = ev_live("light.shadow.edge", 1.2f); u[8] = ev_live("light.shadow.cars", 1.0f); x[0] = flux; if (ev_run(&P[EVL_SHADE], &shade, 1, x, 1, u, 16)) ev_run(&P[EVL_SHADE2], &shade2, 1, &shade, 1, u, 16); }
        u[0] = ev_live("light.bounce.top", 6.0f); if (bounce > 0.0f) ev_run(&P[EVL_SRC], src, 2, NULL, 0, u, 16);
        u[0] = bounce * ev_live("light.bounce.much", 10.0f); u[1] = much; u[2] = ev_live("light.bounce.usual", 3.0f); u[3] = ev_live("light.bounce.colour", 1.3f); memcpy(u + 4, four, 16); u[8] = ev_live("light.fire.knee", 1.0f); u[9] = ev_live("light.shadow.cars", 1.0f) * .9f; x[0] = src[0]; x[1] = src[1]; x[2] = NULL; x[3] = flux; const int round_ = u[0] > 0.0f || fires; if (round_) ev_run(&P[EVL_BOUNCE], bn, 2, x, 4, u, 16);
        memset(u, 0, sizeof u); u[0] = sun_there ? sun * ev_live("light.sun.much", 0.0004f) : 0.0f; u[1] = lamp * ev_live("light.lamp.much", 0.0005f); u[2] = fires ? fire * ev_live("light.fire.air", 0.0002f) : 0.0f; u[3] = ev_live("light.sun.g", 0.72f);
        u[4] = ev_live("light.sun.even", 0.35f); u[5] = ev_live("light.lamp.size", 0.8f); u[6] = ev_live("light.lamp.top", 0.12f); u[7] = ev_live("light.sun.out", 0.0012f); u[8] = ev_live("light.lamp.least", 0.012f); u[9] = ev_live("light.sun.usual", 1.0f); u[10] = ev_live("light.lamp.round", 0.06f); u[11] = round_ ? 1.0f : 0.0f;
        x[0] = sa; x[1] = flux; x[2] = bn[0]; x[3] = bn[1]; ev_run(&P[EVL_AIR], air, 4, x, 4, u, 16); air_frame = g_ld_frames;
        u[0] = much; u[1] = ev_live("light.fire.shine", 1.0f); u[2] = round_ ? 1.0f : 0.0f; u[3] = ev_live("light.keep", 0.94f);
        memcpy(u + 4, four, 16); u[8] = ev_live("light.shadow", 0.92f); u[9] = sun * ev_live("light.sun.dark", 0.0006f); u[10] = debug; u[11] = ev_live("light.fire.knee", 1.0f); u[12] = ev_live("light.metal.most", 0.8f); u[13] = ev_live("light.edge", 1.0f); u[14] = ev_live("light.lamp.things", 0.2f); u[15] = ev_live("light.fire.things", 0.6f);
        x[0] = air[0]; x[1] = air[1]; x[2] = air[2]; x[3] = air[3]; x[4] = flux; x[5] = shade2;
        ev_tex* n = ev_next_light(); if (n && ev_run(&P[EVL_LIGHT], &n, 1, x, 6, u, 16)) ev_take_light(n);
        return;
    }
    if (stage == EV_SCENE) {      /* a pyramid of the finished light: 640, 320, 160, 80, 40 wide, and up again */
        static const char* const dn[5] = { "evl down 0", "evl down 1", "evl down 2", "evl down 3", "evl down 4" }; static const char* const un[4] = { "evl up 0", "evl up 1", "evl up 2", "evl up 3" }; ev_tex *d[5], *o[5];
        const int own = g_evl_own; int there = glow > 0.0f; for (u32 i = 0; i < 5u; i++) there &= (d[i] = evl_get(dn[i], AW >> i, AH >> i)) != NULL; for (u32 i = 0; i < 4u; i++) there &= (o[i] = evl_get(un[i], AW >> i, AH >> i)) != NULL; o[4] = d[4];
        ev_tex* far_ = ev_get("evl far", (u32)g_ev.f[0].size[0] / 2u, (u32)g_ev.f[0].size[1] / 2u, DXGI_FORMAT_R32_FLOAT); if (far_ && (own || !P[EVL_FAR].pso)) ev_run(&P[EVL_FAR], &far_, 1, NULL, 0, u, 16);
        for (u32 i = 0; i < 5u && there; i++) { u[0] = (float)i; u[1] = (float)own; x[0] = i ? d[i - 1u] : NULL; there = ev_run(&P[EVL_DOWN], &d[i], 1, x, 1, u, 16); }
        for (int i = 3; i >= 0 && there; i--) { u[0] = ev_live("light.glow.wide", 0.62f); x[0] = d[i]; x[1] = o[i + 1]; there = ev_run(&P[EVL_UP], &o[i], 1, x, 2, u, 16); }
        u[0] = there ? glow * ev_live("light.glow.much", 0.04f) : 0.0f; u[1] = air_frame == g_ld_frames && fire > 0.0f && g_ev.nfire[0] > 0.0f ? fire * ev_live("light.fire.smoke.lit", 4.0f) : 0.0f; u[2] = debug;
        u[4] = (float)own; u[5] = ev_live("light.fire.core", 0.35f); u[6] = ev_live("light.fire.smoke", 0.45f); u[7] = ev_live("light.fire.core.at", 1.2f); x[2] = far_;
        x[0] = o[0]; x[1] = evl_get("evl air fire", AW, AH); ev_tex* n = ev_next_light(); if (n && (own || u[0] > 0.0f || u[1] > 0.0f) && ev_run(&P[EVL_SCENE], &n, 1, x, 3, u, 16)) ev_take_light(n);
    }
}
#endif
