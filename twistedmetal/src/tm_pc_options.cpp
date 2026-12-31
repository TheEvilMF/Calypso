// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The port's own entry in the game's menus: PC OPTIONS under OPTIONS.
 *
 * The Options page is the Flash clip "OptionsMenu" (ui.gfx: class EspPage) with five "menuBtn1" clips (class EspButton).
 * func_0049110C builds the page's list: for each entry it makes a row (func_005F7FBC: SetText on the clip) and adds it to the
 * list (func_005F1A0C: SetChildNameAtIndex on the page, then the row). The sixth entry goes the same way: its clip is a
 * copy of MoviesBtn (duplicateMovieClip) one step further down, so it looks, sounds and moves like the others.
 * func_004916F0 (onSelect) switches on the entry's number and only prints a line for one it does not know.
 */
#include <atomic>
#include <initializer_list>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "ppu_recomp.h"
#include "tm_pc_options.h"
#include "tm_guest.h"
#include "tm_sky_rows.h"
#include "tm_designs.h"
#include "tm_designs_on.h"


/* Guest texts: the unused end of the program image's last page (the file ends at 0x00EE93E8, data starts at 0x00EF0000). */
enum { GS = 0x00EEE000 };
static uint32_t gs_str(uint32_t at, const char* s) { uint32_t i = 0; for (; s[i]; i++) vm_write8(at + i, (uint8_t)s[i]); vm_write8(at + i, 0); return at; }

/* Flash values as the game passes them (16 bytes: object, type, value) and a call of a clip's function by path. */
enum { V_NUMBER = 3, V_STRING = 4, V_WSTRING = 5 };
static void val_num(uint32_t at, double d) { uint64_t u; memcpy(&u, &d, 8); vm_write32(at, 0); vm_write32(at + 4, V_NUMBER); vm_write64(at + 8, u); }
static void val_str(uint32_t at, uint32_t s) { vm_write32(at, 0); vm_write32(at + 4, V_STRING); vm_write32(at + 8, s); vm_write32(at + 12, 0); }
static uint32_t invoke(Frame& f, uint32_t movie, uint32_t path, uint32_t args, uint32_t n)
{
    const uint32_t res = f.local(0x80); vm_write64(res, 0); vm_write64(res + 8, 0);
    const uint32_t opd = vm_read32(vm_read32(movie) + 0x58u), code = opd ? vm_read32(opd) : 0;
    return code ? f.call(code, movie, path, res, args, n) & 0xFFu : 0;
}

static uint32_t gs_tmp(uint32_t k, const char* t) { return gs_str(GS + 0x200u + 0x80u * k, t); }
static void get(Frame& f, uint32_t movie, const char* path)   /* GFxMovie::GetVariable(value*, path) */
{
    const uint32_t v = f.local(0xA0); vm_write64(v, 0); vm_write64(v + 8, 0);
    const uint32_t opd = vm_read32(vm_read32(movie) + 0x44u), code = opd ? vm_read32(opd) : 0;
    const uint32_t ok = code ? f.call(code, movie, v, gs_tmp(0, path)) & 0xFFu : 0;
    const uint64_t u = vm_read64(v + 8); double d; memcpy(&d, &u, 8);
    fprintf(stderr, "[pc-options]   %s = ok %u type 0x%X %g 0x%08X\n", path, ok, vm_read32(v + 4), d, vm_read32(v + 8));
}
static bool get_num(Frame& f, uint32_t movie, const char* path, double* out)
{
    const uint32_t v = f.local(0xA0); vm_write64(v, 0); vm_write64(v + 8, 0);
    const uint32_t opd = vm_read32(vm_read32(movie) + 0x44u), code = opd ? vm_read32(opd) : 0;
    if (!code || !(f.call(code, movie, v, gs_tmp(0, path)) & 0xFFu) || (vm_read32(v + 4) & 0x3Fu) != V_NUMBER) return false;
    const uint64_t u = vm_read64(v + 8); memcpy(out, &u, 8); return true;
}
static void set_num(Frame& f, uint32_t movie, const char* path, double v)
{
    const uint32_t a = f.local(0xA0); val_num(a, v);
    const uint32_t opd = vm_read32(vm_read32(movie) + 0x40u), code = opd ? vm_read32(opd) : 0;
    if (code) f.call(code, movie, gs_tmp(2, path), a, 1);
}
void tm_movie_set_number(ppu_context* ctx, uint32_t movie, const char* path, double v)
{
    Frame f(ctx); const uint32_t a = f.local(0xA0), n = f.local(0x100); val_num(a, v); gs_str(n, path);
    const uint32_t opd = vm_read32(vm_read32(movie) + 0x40u), code = opd ? vm_read32(opd) : 0;
    if (code) f.call(code, movie, n, a, 1);
}
void tm_movie_set_text(ppu_context* ctx, uint32_t movie, const char* path, const std::u16string& s)
{
    const uint64_t sp = ctx->gpr[1]; const uint32_t text = ((uint32_t)sp - 2u * (uint32_t)s.size() - 2u) & ~15u, low = text - 0x80u;      /* on the caller's stack, under what he uses: a whole page of text can be longer than Frame has room for */
    for (size_t i = 0; i <= s.size(); i++) vm_write16(text + 2u * (uint32_t)i, i < s.size() ? (uint16_t)s[i] : 0);
    vm_write64(low, sp); ctx->gpr[1] = low;
    { Frame f(ctx); const uint32_t a = f.local(0xA0), n = f.local(0x100); vm_write32(a, 0); vm_write32(a + 4, V_WSTRING); vm_write32(a + 8, text); vm_write32(a + 12, 0); gs_str(n, path);
      const uint32_t opd = vm_read32(vm_read32(movie) + 0x40u), code = opd ? vm_read32(opd) : 0; if (code) f.call(code, movie, n, a, 1); }
    ctx->gpr[1] = sp;
}
static void set_bool(Frame& f, uint32_t movie, const char* path, bool v)     /* GFxMovie::SetVariable(path, value, kind) */
{
    const uint32_t a = f.local(0xA0); vm_write32(a, 0); vm_write32(a + 4, 2 /* boolean */); vm_write64(a + 8, v ? 0x0100000000000000ull : 0);
    const uint32_t opd = vm_read32(vm_read32(movie) + 0x40u), code = opd ? vm_read32(opd) : 0;
    if (code) f.call(code, movie, gs_tmp(2, path), a, 1);
}
static void ask_all(Frame& f, uint32_t movie)
{
    { static int n; if (!n++) { const uint32_t vt = vm_read32(movie); fprintf(stderr, "[pc-options] movie vtable 0x%08X:", vt); for (uint32_t i = 0; i < 40; i++) { const uint32_t o = vm_read32(vt + 4 * i); fprintf(stderr, " %X=%08X", 4 * i, o ? vm_read32(o) : 0); } fprintf(stderr, "\n"); } }
    static const char* const what[] = { "_x", "_y", "_xscale", "_yscale", "_visible", "_alpha", "_currentframe", "_width", "_height", "m_text", "m_ttIdx", "Text._visible", "Text.DynText.text", "banner._visible" };
    for (const char* b : { "OptionsMenu.MoviesBtn", "OptionsMenu.PcBtn" }) for (const char* w : what) { char p[96]; snprintf(p, sizeof p, "%s.%s", b, w); get(f, movie, p); }
    get(f, movie, "OptionsMenu.m_childNames.length"); get(f, movie, "OptionsMenu.m_ttChild"); get(f, movie, "OptionsMenu.m_currentFocus"); get(f, movie, "OptionsMenu._currentframe");
}

static int s_on = -1;
static bool on() { if (s_on < 0) { const char* e = getenv("TM_PC_OPTIONS"); s_on = e ? atoi(e) : 1; } return s_on != 0; }

/* What func_0049110C passes for its rows, kept from the last one. */
static thread_local struct { int active; uint32_t factory, w, h, list, a4; } t_row;
void func_005F7FBC_lifted(ppu_context* ctx);
bool tm_quit_list(ppu_context* ctx, bool before); void tm_quit_after_row(ppu_context* ctx, const uint64_t a[6]);      /* tm_quit_row.cpp: QUIT GAME in the main menu */
void func_005F7FBC(ppu_context* ctx)
{
    if (t_row.active) {
        t_row.factory = (uint32_t)ctx->gpr[3]; t_row.w = (uint32_t)ctx->gpr[4]; t_row.h = (uint32_t)ctx->gpr[5];
        static int said; if (said++ < 2) { const uint32_t s = (uint32_t)ctx->gpr[6];
            fprintf(stderr, "[pc-options] a row's text at 0x%08X: %08X %08X %08X, clip 0x%08X, movie 0x%08X\n", s, vm_read32(s), vm_read32(s + 4), vm_read32(s + 8),
                    (uint32_t)ctx->gpr[7], (uint32_t)ctx->gpr[8]); }
    }
    uint64_t a[6]; for (int i = 0; i < 6; i++) a[i] = ctx->gpr[3 + i];
    func_005F7FBC_lifted(ctx); drain(ctx); tm_quit_after_row(ctx, a);
}

/* The list is made with room for its rows (five here): one more while the Options page builds. */
void func_005F10B0_lifted(ppu_context* ctx);
void func_005F10B0(ppu_context* ctx) { if (ctx->gpr[4] == 4u && tm_designs_page_building()) ctx->gpr[4] = 5u; /* the page of a car: the row PAINT, tm_designs_menu.cpp */ else if (t_row.active && ctx->gpr[4] == 5u) ctx->gpr[4] = 6u; else if (ctx->gpr[4] == 47u) ctx->gpr[4] = tm_sky_rows_room() ? 53u : 50u; /* a match's settings: three more, two for the weather and the lock, tm_bots.cpp */ else ctx->gpr[4] += tm_sky_rows_more(ctx); /* GAME SETUP: TIME OF DAY and WEATHER */ const bool quit = tm_quit_list(ctx, true); func_005F10B0_lifted(ctx); if (quit) { drain(ctx); tm_quit_list(ctx, false); } }

static std::atomic<uint32_t> s_page;       /* the Options page object while its list has the sixth entry */
/* The rows from top to bottom and where they stand: the first where the game has it (145.6; the page's title is at 105),
 * the six a little closer together than the game's five, so that the last keeps clear of the button legend. */
static const char* const k_row[6] = { "PaintBtn", "ControlsBtn", "DisplayBtn", "AudioBtn", "MoviesBtn", "PcBtn" };
static const double k_row_y[6] = { 145.6, 181.5, 217.4, 253.3, 289.2, 325.1 };
static struct { uint32_t movie, vtable; double alpha; bool shown; } s_look;
/* The page's timeline makes its buttons (transparent when the page is built) visible at the end of the intro and fades
 * them out in the outro. A copied clip has no part in that timeline, and one that a script has moved leaves it: a copy
 * alone stayed at 0 (the entry could be chosen but not seen). All six follow the page's title instead, which the
 * timeline fades in the same way: nothing until it is fully there, then with it. */
static void follow_page(ppu_context* ctx)
{
    const uint32_t self = s_page.load(), movie = self ? vm_read32(self + 0x58u) : 0;
    if (!movie || movie != s_look.movie || vm_read32(movie) != s_look.vtable) return;
    Frame f(ctx); double t;
    const bool got = get_num(f, movie, "OptionsMenu.Title._alpha", &t);
    if (s_on == 2) { static int n; static double was = -5; double fr = -1, b1 = -1, b2 = -1; get_num(f, movie, "OptionsMenu._currentframe", &fr); get_num(f, movie, "OptionsMenu.MoviesBtn._alpha", &b1); get_num(f, movie, "OptionsMenu.AudioBtn._alpha", &b2);
        if (n < 200 && fr != was) { was = fr; n++; fprintf(stderr, "[pc-options] frame %g: title %d %g, movies %g, audio %g\n", fr, got, got ? t : -1.0, b1, b2); fflush(stderr); } }
    if (!got) return;
    if (t > 99.0) s_look.shown = true; else if (t < 1.0) s_look.shown = false;
    const double a = s_look.shown ? t : 0.0;
    if (a == s_look.alpha) return;
    s_look.alpha = a;
    for (const char* r : k_row) { char p[64]; snprintf(p, sizeof p, "OptionsMenu.%s._alpha", r); set_num(f, movie, p, a); }
}
void func_0049110C_lifted(ppu_context* ctx);
void func_0049110C(ppu_context* ctx)
{
    const uint32_t self = (uint32_t)ctx->gpr[3];
    t_row.active = on(); t_row.factory = 0;
    func_0049110C_lifted(ctx); drain(ctx);
    t_row.active = 0; s_page = 0;
    const uint32_t movie = vm_read32(self + 0x58u), list = vm_read32(self + 0x8Cu);
    if (!on() || !t_row.factory || !movie || !list) return;
    Frame f(ctx);
    const uint32_t name = gs_str(GS, "PcBtn"), path = gs_str(GS + 0x10, "OptionsMenu.PcBtn"), dup = gs_str(GS + 0x30, "OptionsMenu.MoviesBtn.duplicateMovieClip"),
                   sety = gs_str(GS + 0x60, "OptionsMenu.SetMcY"), text = GS + 0x80;
    { const char* s = "PC SETTINGS"; uint32_t i = 0; for (; s[i]; i++) vm_write16(text + 2 * i, (uint16_t)s[i]); vm_write16(text + 2 * i, 0); }
    const uint32_t a = f.local(0x40);
    val_str(a, name); val_num(a + 16, 600.0);
    const uint32_t r1 = invoke(f, movie, dup, a, 2);
    uint32_t r2 = 1;
    for (int i = 0; i < 6; i++) { val_str(a, gs_tmp(1, k_row[i])); val_num(a + 16, k_row_y[i]); r2 &= invoke(f, movie, sety, a, 2); }
    const uint32_t row = f.call(0x005F7FBCu, t_row.factory, t_row.w, t_row.h, text, path, movie);
    if (row) {
        f.call(0x005F1A0Cu, list, row, path, movie, movie);
        const uint32_t r = f.call(0x005D8C24u, list + 4u, 5u);
        f.call(0x005CE164u, r, 8u, 1u);
        s_look = { movie, vm_read32(movie), -1.0, false };
        s_page = self;
    }
    if (s_on == 2) ask_all(f, movie);
    fprintf(stderr, "[pc-options] entry added: copy %u, place %u, row 0x%08X, list 0x%08X has %u\n", r1, r2, row, list, vm_read8(list + 0x20u));
    fflush(stderr);
}

/* ---- the pause menu of a match -------------------------------------------------------------------------------------
 * func_004612FC builds it: seven rows (Quit, Restart, Event Menu, Wireless Controller, Toggle Radar, Display, Audio), each
 * with a panel below it, in a row of tabs with room for seven (func_005D4098). PC Options is the eighth, made like Quit,
 * Restart and Toggle Radar: the match's statistics below it, and something that happens on X. (Made like Event Menu it
 * was a tab that X does nothing on: that one starts out switched off, func_005D4CA0.) func_00463BE0 (onSelect) does
 * nothing for a tab it does not know. */
static uint32_t gs_wide(uint32_t at, const char* s) { uint32_t i = 0; for (; s[i]; i++) vm_write16(at + 2 * i, (uint16_t)(uint8_t)s[i]); vm_write16(at + 2 * i, 0); return at; }
enum { PAUSE_ROW = 7, NET_ROW = 11 };      /* the rows each menu has of its own: ours comes after them */
static thread_local struct { int active; uint32_t factory, tab; } t_pause;      /* active: the number of those rows */
void func_005D4098_lifted(ppu_context* ctx);
void func_005D4098(ppu_context* ctx)
{
    const bool ours = t_pause.active && ctx->gpr[4] == (uint64_t)t_pause.active;
    if (ours) { t_pause.factory = (uint32_t)ctx->gpr[3]; ctx->gpr[4]++; }
    func_005D4098_lifted(ctx); drain(ctx);
    if (ours) t_pause.tab = (uint32_t)ctx->gpr[3];
}
void func_004612FC_lifted(ppu_context* ctx);
void func_004653A0_lifted(ppu_context* ctx);
static void build_pause(ppu_context* ctx, void (*title)(ppu_context*), int row)
{
    const uint32_t self = (uint32_t)ctx->gpr[3];
    t_pause = { on() ? row : 0, 0, 0 };
    title(ctx); drain(ctx);
    tm_pause_display(ctx, self, row == PAUSE_ROW ? 0 : row == NET_ROW ? 1 : 2);
    t_pause.active = 0;
    const uint32_t tab = t_pause.tab, factory = t_pause.factory;
    if (!on() || !tab || tab != vm_read32(self + 0xACu)) return;
    Frame f(ctx);
    const uint32_t name = gs_wide(GS + 0xC0, "PC Settings"), panel = vm_read32(self + 0xB0u);      /* the statistics */
    if (panel && factory) {
        f.call(0x005D4324u, tab, panel, 0u);
        f.call(0x005D4D58u, tab, (uint32_t)row, 1u);        /* X on the tab itself: onSelect */
        f.call(0x005D4DE0u, tab, (uint32_t)row, name, name);
        if (row == NET_ROW && tm_designs_on() && vm_read32(0x015F8208u) && vm_read32(0x0156CF08u) == 1u) {      /* a match online: "Skin Complaint" becomes PLAYERS' DESIGNS (tm_designs.cpp) */
            const uint32_t w = gs_wide(TM_DESIGN_TEXT_ONLINE + 0x340u, "Players' Designs"); f.call(0x005D4DE0u, tab, 4u, w, w); }
    }
    fprintf(stderr, "[pc-options] pause menu: panel 0x%08X, list 0x%08X has %u rows\n", panel, tab, vm_read8(vm_read32(tab + 8u) + 0x20u)); fflush(stderr);
}
void func_004612FC(ppu_context* ctx) { build_pause(ctx, func_004612FC_lifted, PAUSE_ROW); }
/* The menu of an online match (Scoreboard, Quit, Vehicle ...: eleven rows) is another class with the same members: 004653A0
 * builds it, 00468870 is its onSelect. The match goes on while the page is open, as with the menu itself. */
void func_004653A0(ppu_context* ctx) { build_pause(ctx, func_004653A0_lifted, NET_ROW); }
/* The menu of an event of the story is a third class with the same members (0x00D08E38): eight rows of its own, 004DF264 builds it, 004E21D0 is its onSelect.
 * TM_STORY_OPTIONS=0: without our row. */
static bool story_row() { static const bool on = [] { const char* e = getenv("TM_STORY_OPTIONS"); return !e || e[0] != '0'; }(); return on; }
enum { STORY_ROW = 8 };
void func_004DF264_lifted(ppu_context* ctx);
void func_004DF264(ppu_context* ctx) { if (story_row()) build_pause(ctx, func_004DF264_lifted, STORY_ROW); else { const uint32_t self = (uint32_t)ctx->gpr[3]; func_004DF264_lifted(ctx); drain(ctx); tm_pause_display(ctx, self, 2); } }

static bool pause_select(ppu_context* ctx, int row)
{
    const uint32_t self = (uint32_t)ctx->gpr[3], tab = on() ? vm_read32(self + 0xACu) : 0;      /* there are four such menus, one a player: +0x55 = his controller */
    if (!tab || vm_read8(tab + 0x4Au) != row || !tm_pc_options_show(vm_read8(self + 0x55u))) return false;
    fprintf(stderr, "[pc-options] open (pause menu)\n"); fflush(stderr); return true;
}
void func_00463BE0_lifted(ppu_context* ctx);
void func_00468870_lifted(ppu_context* ctx);
void func_00463BE0(ppu_context* ctx) { if (!pause_select(ctx, PAUSE_ROW)) func_00463BE0_lifted(ctx); }
void func_00468870(ppu_context* ctx) { if (!pause_select(ctx, NET_ROW)) func_00468870_lifted(ctx); }
void func_004E21D0_lifted(ppu_context* ctx);
void func_004E21D0(ppu_context* ctx) { if (!story_row() || !pause_select(ctx, STORY_ROW)) func_004E21D0_lifted(ctx); }

static std::atomic<int> s_closed;
void tm_pc_options_closed(void) { s_closed = 1; }      /* the page's thread: the menu comes back on the game's (below) */

void func_004916F0_lifted(ppu_context* ctx);
void func_004916F0(ppu_context* ctx)
{
    const uint32_t self = (uint32_t)ctx->gpr[3], list = vm_read32(self + 0x8Cu);
    if (s_on == 2 && self == s_page.load()) { Frame f(ctx); fprintf(stderr, "[pc-options] on select:\n"); ask_all(f, vm_read32(self + 0x58u)); }
    const int sel = self == s_page.load() && list ? (int8_t)vm_read8(list + 0x30u) : -1;
    if (sel != 5) { func_004916F0_lifted(ctx); return; }
    /* The game's own code would leave the page and find no place to go: its menu stays where it is, hidden, under ours. */
    if (tm_pc_options_show()) { Frame f(ctx); set_bool(f, vm_read32(self + 0x58u), "OptionsMenu._visible", false); fprintf(stderr, "[pc-options] open\n"); fflush(stderr); }
}

/* The Options page's own update, once a frame for as long as the page is there (slot 0 of its table, 0x00D07218). Its clips
 * are touched from here only: from the end of every frame (tried 2026-12-22) the page's movie was asked for a value after it
 * had been torn down, and the title hung on the way into a match. */
void func_004916B0_lifted(ppu_context* ctx);
void func_004916B0(ppu_context* ctx)
{
    const uint32_t self = (uint32_t)ctx->gpr[3];
    if (self && self == s_page.load()) {
        follow_page(ctx);
        if (s_closed.exchange(0)) {
            const uint32_t movie = vm_read32(self + 0x58u);
            if (movie && movie == s_look.movie) { Frame f(ctx); set_bool(f, movie, "OptionsMenu._visible", true); }
            fprintf(stderr, "[pc-options] closed\n"); fflush(stderr);
        }
    }
    func_004916B0_lifted(ctx);
}
