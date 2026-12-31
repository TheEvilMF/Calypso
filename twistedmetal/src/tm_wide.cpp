// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Wide windows: the game draws a picture of the window's own shape instead of 16:9 (our notes has how the game
 * makes its picture's shape; 1.06). As high as before and wider to the sides; in a window narrower than 16:9 as wide as
 * before and higher.
 *
 *   TM_WIDE=auto     the window's shape, followed when it changes      TM_WIDE=2.389, 21:9, 4:3   that shape,
 *   not set or 0     16:9, as the title                                1.25 to 3.6; black beside it or above it
 *   TM_FOV=80..130   how much the camera sees, in percent of the title's (the size of the picture at one distance); every view, split screen too
 *   TM_WIDE_TOUR=20:2.389,60:3.556,100:1.333   (testing) seconds from the start : shape. TM_WIDE_NAMES=0: names and numbers of the cars as before 12-22
 *
 * The title's 1280x704 pictures keep their size: the wide view is squeezed into them and the renderer shows them drawn out
 * to the window again (rsx_live_draw_wide), the screen of a match and the menus excepted.
 *
 * The functions below are called directly by the title's code: tools/post_lift.py renames the originals to _lifted
 * (00680978, 00680A20, 00680B48, 00680DB8, 00680F68, 0066AF60, 006C08B8, 006C0694). tm_frame_begin (hle_extra.cpp) calls tm_wide_frame.
 */
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <chrono>
#include "ppu_recomp.h"
#include "tm_addr.h"

extern "C" {
void rsx_live_draw_window_size(uint32_t* w, uint32_t* h);
void rsx_live_draw_wide(float shape);
void rsx_live_draw_wide_menus(int on);
void rsx_live_draw_wide_arrows(float further);
int  rsx_live_draw_tm_gpufx(void);
}
double tm_wide_shape(const char* v);
double tm_fov_share(int percent);
double tm_hud_further(void);      /* tm_hud.h */
void func_006C08B8_lifted(ppu_context* ctx);    /* (corner, view, x out, y out; f1): how far in from a corner the screen's 3D parts sit, how large they are */
void func_00680DB8_lifted(ppu_context* ctx);    /* (camera, point, .., .., rectangle, x out, y out): a point of the world to the screen, for labels */
void func_006C02C0(ppu_context* ctx);           /* (split layout): every view's camera gets its shape */
void func_00680978_lifted(ppu_context* ctx);    /* (camera, f1): field of view across */
void func_00680A20_lifted(ppu_context* ctx);    /* (camera, f1): shape */
void func_00680B48_lifted(ppu_context* ctx);    /* (camera, f1): field of view across, from its tangent: the turbo dash */
void func_00680F68_lifted(ppu_context* ctx);    /* (camera, out x y z w, point, rectangle): the twin of 680DB8 for names, bars and damage numbers */
bool tm_look_cut(uint32_t copy);                /* tm_look.cpp */
bool tm_watch_sharp(void);                      /* tm_watch_cam.cpp */
void func_0066AF60_lifted(ppu_context* ctx);    /* the cameras of a frame into the renderer's table */
void func_006C0694_lifted(ppu_context* ctx);    /* the picture's shape (f1) */

namespace {
constexpr uint32_t SHAPE = 0x01A41580u, SHAPE_VIEW = 0x01A41584u, LAYOUT = 0x01A41510u, TABLE = 0x0194DA90u, TABLE_NEXT = 0x00F5A618u;
constexpr float TITLE = 0.5625f;
constexpr double ULTRAWIDE = 64.0 / 27.0;      /* "21:9": 2.370, as 2560x1080 is. The others sold under that name are near it (3440x1440 2.389, 3840x1600 2.4); 21 / 9 = 2.333 itself is no screen */
constexpr double DEG = 57.29577951308232;

float rf(uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; }
void wf(uint32_t a, float f) { uint32_t v; memcpy(&v, &f, 4); vm_write32(a, v); }

/* how much further a camera sees up and down than the title's own sum says: above 1 only in a wide window */
double gain() { const float s = rf(SHAPE); return s > 0.05f && s < TITLE - 0.0005f ? (double)TITLE / s : 1.0; }

/* The player's field of view: how much larger the piece of the world in the picture is than the title's. s_more: as the cameras have it. */
volatile double s_more_want = -1; double s_more = 1;
/* A new shape or field of view while the match is paused: the camera "of the frame before" would keep the old one until play goes on, and the motion blur would smear the whole view. */
bool s_new_in_pause; bool paused() { return vm_read8(0x017DFD98u) || vm_read8(0x017DFD9Au); }
bool s_again;      /* while all cameras are gone through for a new field of view: 680A20 does nothing for a shape it already has, so their matrices would wait until the title sets a lens itself, which it does not while paused */
constexpr uint32_t LEVEL = 0x00F3EB44u;      /* 0: no match is loaded: the garage and the menus keep the title's */
double more_wanted() { if (!vm_read32(LEVEL)) return 1; if (s_more_want < 0) { const char* e = getenv("TM_FOV"); s_more_want = tm_fov_share(e ? atoi(e) : 100); } return s_more_want; }
/* One of the screen's: the picture's shape, or that of one player's part of it. The others (mirrors, missiles, the screen's 3D marks) draw pictures of their own. */
bool of_the_screen(uint32_t cam) { const float s = rf(cam + 0x320u); return std::fabs(s - rf(SHAPE)) <= 0.001f || std::fabs(s - rf(SHAPE_VIEW)) <= 0.001f; }

/* The title works out up-and-down from across: shape * tan(across / 2). In a wide shape that would cut the top and bottom
 * off; with the gain the height is what it is in 16:9. +0x324 keeps the title's own number: it reads it back. */
void lens(uint32_t cam)
{
    const double k = gain() * s_more;
    if ((k == 1.0 && !s_again) || !cam || !vm_read8(cam + 0x338u) || !of_the_screen(cam)) return;
    const double t = rf(cam + 0x320u) * std::tan(rf(cam + 0x324u) / DEG * 0.5) * k;
    if (!(t > 0.0 && t < 100.0)) return;
    wf(cam + 0x32Cu, (float)t); wf(cam + 0x328u, (float)(2.0 * std::atan(t) * DEG));
    if (s_again) vm_write8(cam + 0x339u, 1);      /* the title's own mark for "work it out again" */
}

double tour()      /* testing: the shape TM_WIDE_TOUR asks for now, 0 = none */
{
    static const char* const e = getenv("TM_WIDE_TOUR"); if (!e) return 0;
    static const auto from = std::chrono::steady_clock::now(); const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
    double at, shape, now = 0; int n; for (const char* p = e; sscanf(p, "%lf:%lf%n", &at, &shape, &n) == 2; p += n + (p[n] == ',')) if (t >= at) now = shape;
    return now > 1.2 && now < 3.7 ? now : 0;
}

volatile double s_shape = -1;      /* width to height: 0 = the window's; below 0: not asked yet */
float wanted()
{
    if (s_shape < 0) { const char* e = getenv("TM_WIDE"); s_shape = tm_wide_shape(e ? e : ""); }
    if (vm_read32(LAYOUT)) return TITLE;                     /* two or more views: their panels fill 16:9 exactly */
    if (!rsx_live_draw_tm_gpufx()) return TITLE;             /* the title's own effects: the renderer does not draw their picture out, the cars would be thin */
    double s = s_shape; if (const double t = tour()) s = t;
    if (!s || s == ULTRAWIDE) {
        uint32_t w = 0, h = 0; rsx_live_draw_window_size(&w, &h); if (!w || !h) return TITLE;
        const double window = (double)w / h; if (!s || std::fabs(window - s) < 0.05) s = window; }      /* "21:9" on a screen sold as one: its own shape, without thin bars */
    s = 1 / s; if (std::fabs(s - TITLE) < 0.006) return TITLE;
    return s < 0.27 ? 0.27f : s > 0.7499 ? 0.7499f : (float)s;      /* exactly 3/4 is the title's word for a 4:3 television */
}
}

/* Where the pictures of the weapons stand, as slopes from the camera (15F740; nine numbers for each player, three layouts of the screen): the sparks of a thing picked up
 * fly there, two feet before the camera. Made for the title's own field of view: with a wider one they came together beside the picture. */
static const uint32_t SLOT = 0x00F3F95Cu; enum { SLOTS = 3 * 4 * 9 };

double tm_fov_share(int percent) { return percent >= 50 && percent <= 200 ? percent / 100.0 : 1.0; }
void tm_fov_set(int percent) { s_more_want = tm_fov_share(percent); }      /* the options page */
double tm_fov_now(void) { return s_more; }      /* as the cameras have it in this picture */

double tm_wide_shape(const char* v)      /* TM_WIDE, and `wide` in Calypso.json */
{
    if (!strcmp(v, "auto")) return 0;
    if (!strcmp(v, "21:9")) return ULTRAWIDE;
    char* q; double s = strtod(v, &q); if (*q == ':') s /= atof(q + 1);
    return s > 1.2 && s < 3.7 ? s : 16.0 / 9.0;
}
/* The options page. */
void tm_wide_set(double shape) { s_shape = shape; }

/* From the start of a frame: the window's shape into the title, which hands it to its cameras. */
void tm_wide_frame(ppu_context* ctx)
{
    const float now = rf(SHAPE); if (!(now > 0.05f && now < 2.0f)) return;       /* the title has not set itself up yet */
    rsx_live_draw_wide_menus(!vm_read32(LEVEL)); rsx_live_draw_wide_arrows((float)tm_hud_further()); const float s = wanted(); const double more = more_wanted();
    if (std::fabs(s - now) < 0.0002f && more == s_more) return;
    ppu_context* c = (ppu_context*)malloc(sizeof *ctx); if (!c) return;
    memcpy(c, ctx, sizeof *ctx); s_new_in_pause = paused();
    if (more != s_more) { s_again = true;      /* the HUD's 3D parts stand 20 feet x these two before the camera: with this they keep their size */
        s_more = more; wf(0x00137AF4u, (float)(1 / more)); wf(0x000D6D30u, (float)(1 / more));
        /* Not 0x2052C, 0x17124C, 0x17F5F0, 0x137E98, which look alike: the bars of the bosses and of the story's special events stand right with the title's 1 at every field of
         * view, and with another number they are drawn in another order (the second boss's green went pale). The arrow of F8918 is never made (0xF492BC). */
        static float slot[SLOTS]; if (!slot[0]) for (int i = 0; i < SLOTS; i++) slot[i] = rf(SLOT + 4 * (uint32_t)i);
        for (int i = 0; i < SLOTS; i++) wf(SLOT + 4 * (uint32_t)i, (float)(slot[i] * more));
        fprintf(stderr, "[wide] field of view %.0f %%\n", more * 100); }
    wf(SHAPE, s); ctx->gpr[3] = vm_read32(LAYOUT); func_006C02C0(ctx); s_again = false;
    memcpy(ctx, c, sizeof *ctx); free(c);
    if (std::fabs(s - now) < 0.0002f) return;
    rsx_live_draw_wide(s);
    fprintf(stderr, "[wide] picture %.3f : 1 (was %.3f : 1)\n", 1.0 / s, 1.0 / now);
}

void func_00680978(ppu_context* ctx) { const uint32_t cam = (uint32_t)ctx->gpr[3]; func_00680978_lifted(ctx); lens(cam); }
void func_00680A20(ppu_context* ctx) { const uint32_t cam = (uint32_t)ctx->gpr[3]; func_00680A20_lifted(ctx); lens(cam); }
void func_00680B48(ppu_context* ctx) { const uint32_t cam = (uint32_t)ctx->gpr[3]; func_00680B48_lifted(ctx); lens(cam); }
/* Asked for by what lies over the view (the radar makes itself square with it, texts likewise): that is drawn for 16:9 and
 * squeezed by the renderer. */
void func_006C0694(ppu_context* ctx)
{
    func_006C0694_lifted(ctx);
    if (!vm_read32(LAYOUT)) { const float s = rf(SHAPE); if (s > 0.2f && s < 0.74995f) ctx->fpr[1] = TITLE; }
}
/* The screen's 3D parts (health and turbo, the d-pad, the arrows to the opponents) stand in front of the view's camera at places worked
 * out from the picture's shape. With the places of 16:9 they end up in the middle 16:9 of a wide view by themselves: the renderer
 * does not squeeze what is drawn in perspective. A view higher than 16:9 the same: there they stood a tenth too near to the middle. */
void func_006C08B8(ppu_context* ctx)
{
    const float s = rf(SHAPE_VIEW); const bool other = !vm_read32(LAYOUT) && std::fabs(s - TITLE) > 0.0005f;
    if (other) wf(SHAPE_VIEW, TITLE);
    func_006C08B8_lifted(ctx);
    if (other) wf(SHAPE_VIEW, s);
}
/* The renderer draws flat things over the view towards the middle (as in 16:9), labels on cars included: those go further out
 * first, so that they end up where the car is. The rectangle: x, y, width, height, each as a float of 2^23 + the number. */
void func_00680DB8(ppu_context* ctx)
{
    const uint32_t cam = (uint32_t)ctx->gpr[3], rect = (uint32_t)ctx->gpr[7], x = (uint32_t)ctx->gpr[8]; const double k = gain();
    const bool wide = k != 1.0 && cam && rect && x && std::fabs(rf(cam + 0x320u) - rf(SHAPE)) < 0.001f;
    const double mid = wide ? (rf(rect) - 8388608.0) + 0.5 * (rf(rect + 8u) - 8388608.0) : 0.0;
    func_00680DB8_lifted(ctx);
    if (wide) wf(x, (float)(mid + (rf(x) - mid) * k));
}
/* The same for names, health bars and damage numbers (out: x, y, z, w). 1382B8, which asks for them, then holds x inside the rectangle: that is
 * the middle 16:9, and a car beside it would have its name there. tm_look.cpp puts the x from here back (tm_wide_name). */
static thread_local bool s_name_wide; static thread_local float s_name_x;
void func_00680F68(ppu_context* ctx)
{
    static const bool off = [] { const char* e = getenv("TM_WIDE_NAMES"); return e && *e == '0'; }();
    const uint32_t cam = (uint32_t)ctx->gpr[3], out = (uint32_t)ctx->gpr[4], rect = (uint32_t)ctx->gpr[6]; const double k = gain();
    s_name_wide = k != 1.0 && !off && cam && out && rect && std::fabs(rf(cam + 0x320u) - rf(SHAPE)) < 0.001f;
    const double mid = s_name_wide ? (rf(rect) - 8388608.0) + 0.5 * (rf(rect + 8u) - 8388608.0) : 0.0;
    func_00680F68_lifted(ctx);
    if (s_name_wide) { s_name_x = (float)(mid + (rf(out) - mid) * k); wf(out, s_name_x); }
}
/* Around 1382B8 (out): before = true, then false with what it answered. z = 1: the point is in the picture; -1: it is not, and stands at the edge. */
void tm_wide_name(bool before, uint32_t out, bool answer)
{
    if (before) { s_name_wide = false; return; }
    if (s_name_wide && answer && rf(out + 8u) == 1.0f) wf(out, s_name_x);
    s_name_wide = false;
}
void func_0066AF60(ppu_context* ctx)
{
    const uint32_t base = TABLE + (vm_read32(TABLE_NEXT) & 3u) * 0x2D70u;
    func_0066AF60_lifted(ctx); vm_write8(base + 0x17u, tm_watch_sharp());      /* a free byte of the list (+14 blur, +15 the one in the distance, +16 are the title's): rsx_live_draw.c leaves the motion blur of this picture out */
    const uint32_t n = vm_read32(base + 4u);
    if (s_new_in_pause && (s_new_in_pause = paused())) for (uint32_t k = 0; k < n && k < 4u; k++) { const uint32_t c = base + 0x20u + 0x340u * k; memcpy(vm_base + c + 0x100u, vm_base + c + 0x140u, 0x40); }      /* before = now */
    for (uint32_t k = 0; k < n && k < 4u; k++) if (const uint32_t c = base + 0x20u + 0x340u * k; tm_look_cut(c)) memcpy(vm_base + c + 0x100u, vm_base + c + 0x140u, 0x40);      /* he looks back from this picture on */
    if (gain() * s_more == 1.0) return;
    for (uint32_t k = 0; k < n && k < 4u; k++) {             /* the renderer's copies: how far they really see across */
        const uint32_t c = base + 0x20u + 0x340u * k; const double t = rf(c + 0x32Cu), s = rf(c + 0x320u);
        if (s > 0.01 && t > 0.0) wf(c + 0x324u, (float)(2.0 * std::atan(t / s) * DEG));
    }
}
