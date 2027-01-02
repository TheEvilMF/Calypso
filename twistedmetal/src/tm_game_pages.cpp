// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Two of the game's own pages under OPTIONS, changed while it runs. Both functions are called through the pages' tables only, so
 * they are replaced at run time.
 *
 * CONTROLS (class UicontrolsMenu, clip "controller_menu"): 0x00495504 fills it with its texts, once when it opens and then with
 * every frame. With the keyboard the keys stand there with what they do, in the game's own words, where the picture of the
 * controller is (its parts are gone then and three texts in their place: tm_prompts_art.h, _global.pcPad = 5). The three layouts
 * are the controller's: their row says KEYBOARD (tm_prompts.cpp) and is passed over like the game's own rows without a use.
 * A controller with the player's own layout (input.cfg pad.*) has the same list: the picture would show buttons that do other things.
 * With the launcher's lines the game's three layouts are not asked then either (tm_prompts_tick): their row says YOUR OWN and is passed over.
 *
 * DISPLAY (clip "displayMenu"): 0x00499D60 opens it. The game takes its row Camera Position out there; Screen Borders goes the
 * same way as long as the picture fills the window whatever they say (LD_FULL_FRAME, boot_main.cpp); Radar Options stands in
 * its place in our copy of the film (patch_movie, tm_prompts.cpp).
 *
 * The PAUSE menu's tab Display (no part of the film, three classes: a match with the training, a match online, an event of the
 * story) has the same four borders as sliders. They go under the same condition: tm_pause_display() after the menu is built,
 * pause_open() when it is laid out.
 */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include "ppu_recomp.h"
#include "tm_guest.h"
#include "tm_pc_options.h"

extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*)); extern "C" int cellPad_pad_classic(void);

namespace {
constexpr uint32_t CONTROLS_FILL = 0x00495504u, DISPLAY_OPEN = 0x00499D60u, HIDE = 0x005E2E80u /* page, clip, seen or not */, NEXT_ROW = 0x005F2218u /* a list: from a row without a use to the next */;
constexpr uint32_t MOVIE = 0x58, OPENS = 0xA1 /* CONTROLS: 1 while it opens */, ROWS = 0x8C, LAYOUTS = 0x9C, DISPLAY_ROWS = 0xFC, ITEMS = 0x1C, CHOSEN = 0x30 /* of a list: its rows, the chosen one */, NO_USE = 4 /* a bit of a row's half word at +2 */;

/* ---- the words ---- */

std::u16string wide(const std::string& s) { std::u16string o; for (char c : s) o += (char16_t)(uint8_t)c; return o; }
/* "{A} + {P}" with the names of the keys, "-" for what has none (key_doing in tm_prompts.cpp has the letters) */
std::u16string keys(const char* say, bool whole = true, bool* all = nullptr, int pad_layout = -1)
{
    const bool both = strstr(say, "} + {") == say + 2; bool none = false; std::string o;
    for (const char* p = say; *p; p++) { if (*p != '{') { o += *p; continue; } const std::string k = pad_layout < 0 ? tm_prompts_key(p[1], whole) : tm_prompts_pad_key(p[1], pad_layout); if (k.empty() && all) *all = false; none |= k.empty() || k == "-"; o += k.empty() ? "-" : k; p += 2; }
    if (both && none) o = "-";      /* half of it is no way */
    return wide(o);
}
/* the mouse while driving (mouse_stick in input.cfg, cellPad.c): 1 the right stick, 2 the left one, 0 nothing */
int mouse_moves()
{
    const char* p = getenv("PAD_CONFIG"); FILE* f = fopen(p && *p ? p : "input.cfg", "r"); int m = 1; char l[256], v[96]; if (!f) return m;
    while (fgets(l, sizeof l, f)) if (sscanf(l, " mouse_stick = %95s", v) == 1) m = !_stricmp(v, "left") ? 2 : !_stricmp(v, "off") || !strcmp(v, "0") ? 0 : 1;
    fclose(f); return m;
}
/* The rows from top to bottom: the keys, the game's text for it, and which part of that is meant. */
enum Part { ALL, AFTER_SIGN /* "R3 button = Change Target" */, LAST_LINE, SMALL /* it is written in capitals */, TO_DO /* "Press L3+R3 button\nto detonate" */ };
const struct { const char* keys; uint32_t text; Part part; const char* say; } k_row[] = {
    { "{G}", 0x40D9, ALL }, { "{V}", 0x4083, ALL }, { "{<} / {>}", 0x4089, ALL }, { "{T}", 0x4087, ALL }, { "{B}", 0x4077, ALL }, { "{U}", 0, ALL, "Turbo" }, { "{H}", 0x4075, LAST_LINE }, { "{J}", 0x3EC7, SMALL },
    { "{F}", 0x4080, ALL }, { "{S}", 0x407D, ALL }, { "{P}", 0x4078, ALL }, { "{N}", 0x4079, ALL }, { "{A}", 0x40D8, ALL }, { "{C}", 0x4088, AFTER_SIGN }, { "{X}", 0x345, TO_DO },
    { "{1}", 0x407A, ALL }, { "{2}", 0x407F, ALL }, { "{3}", 0x407B, ALL }, { "{4}", 0x407C, ALL }, { "MOUSE", 0x4084, ALL }, { "{Y}", 0, ALL, "Rear View" }, { "{c}", 0x4082, ALL }, { "{p}", 0x4081, ALL } };
std::u16string part_of(std::u16string s, Part part)
{
    size_t from = 0;
    if (part == AFTER_SIGN) { from = s.find(u'='); from = from == s.npos ? 0 : from + 1; }
    if (part == LAST_LINE) { from = s.rfind(u'\n'); from = from == s.npos ? 0 : from + 1; }
    if (part == TO_DO) for (const char16_t* w : { u"to ", u"pour ", u"para " }) { const size_t i = s.rfind(w); if (i != s.npos) { from = i + std::char_traits<char16_t>::length(w); break; } }
    s.erase(0, from); while (!s.empty() && (s[0] == ' ' || s[0] == '\n')) s.erase(0, 1); while (!s.empty() && (s.back() == ' ' || s.back() == '\n' || (s.back() == '.' && part == TO_DO))) s.pop_back();
    for (size_t i = 0; i < s.size(); i++) { if (s[i] == '\n') s[i] = ' '; if (part == SMALL && i && s[i] >= 'A' && s[i] <= 'Z') s[i] += 32; }
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z') s[0] -= 32;
    return s;
}
/* The game's text beside the controller, nine lines of it with an "=": what stands behind that is said with keys. */
std::u16string cars(int mouse, int pad_layout)
{
    static const char* const k_pad[9] = { "{A} + {P}", "{A} + {N}", "{s}", "{A}, {J} + {<}", "{J}", "{<}", "{R}", "{C}", "{t}" };
    static const char* const k_say[9] = { "{A} + {P}", "{A} + {N}", "{X}", "{A}, {J} + {G}", "{J}", "{w} {s} {<} {>}", "{u} / {d}", "{C}", "{t}" };      /* headlights, doors, wheelie, take off, slam; in the air: move, up and down, target, turbo */
    const std::u16string was = tm_prompts_text(0x4076u); std::u16string o; int n = 0;
    for (size_t i = 0; i < was.size();) {
        size_t e = was.find(u'\n', i); if (e == was.npos) e = was.size(); std::u16string l = was.substr(i, e - i); i = e + 1; const size_t q = l.find(u'=');
        if (q != l.npos && n < 9) {
            std::u16string then; if (n == 4) { size_t r = l.find(u"R1", q); if (r != l.npos) { then = l.substr(r + 2); if (!then.compare(0, 8, u" buttons")) then.erase(0, 8); } }      /* " in Flight" */
            if (n == 6 && mouse && l.find(u'/') != l.rfind(u'/')) then = u" / MOUSE";      /* up, down, heading */
            const std::u16string head = l.substr(0, q + 1) + u" "; const char* say = pad_layout < 0 ? k_say[n] : k_pad[n];
            if (n < 2) { const char* const alone = n ? "{O}" : "{I}"; bool has = true; keys(alone, true, &has, pad_layout); if (has) say = alone; }      /* a button of its own */
            l = head + keys(say, true, nullptr, pad_layout) + then; if (pad_layout < 0 && l.size() > 48) l = head + keys(say, false) + then;      /* the column of keys begins there */
            n++; }
        o += l; if (i <= was.size()) o += u'\n'; }
    return o;
}

/* ---- CONTROLS ---- */

tm_ppu_fn s_fill, s_open;
void fill(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; s_fill(ctx); drain(ctx);
    const uint32_t movie = vm_read32(page + MOVIE), rows = vm_read32(page + ROWS), items = rows ? vm_read32(rows + ITEMS) : 0, row = items ? vm_read32(items) : 0; if (!movie || !row) return;
    static int was = -1; static unsigned told, stamp; const int pad = tm_prompts_pad(); const uint32_t chosen = vm_read8(vm_read32(page + LAYOUTS) + CHOSEN); const bool own = pad && tm_prompts_own(), one = own && cellPad_pad_classic(); const int saved = chosen > 2u ? 0 : (int)chosen, l = one ? 0 : saved; const unsigned now = tm_prompts_told(); const bool fresh = vm_read8(page + OPENS) || pad + (own ? 4 + 4 * l : 0) != was || now != told; was = pad + (own ? 4 + 4 * l : 0); told = now;
    if (!pad || one) {
        vm_write16(row + 2u, (uint16_t)(vm_read16(row + 2u) | NO_USE)); if (!vm_read8(rows + CHOSEN)) { Frame f(ctx); f.call(NEXT_ROW, rows); }
    } else if (fresh) vm_write16(row + 2u, (uint16_t)(vm_read16(row + 2u) & ~NO_USE));
    if (!pad || own || fresh) {      /* the names and lines around the controller; a layout's own are made anew when another one is shown */
        static const char* const its[3][2] = { { "classic", "cmt_guide" }, { "dualStick", "ds_guide" }, { "race", "race_guide" } };
        for (const char* n : { "CTM_FLIPFORWARD", "CTM_SIXAXIS", its[saved][0], its[saved][1] }) { char p[96]; snprintf(p, sizeof p, "controller_menu.control_select_mc.%s._visible", n); tm_movie_set_number(ctx, movie, p, pad && !own); } }
    if (!fresh) return;
    tm_movie_set_number(ctx, movie, "controller_menu.control_select_mc.CTM_FLIPFORWARD._y", pad == 2 ? -45.6 : -113.65);      /* without the arrow between them the two texts about the turbo dash belong together */
    if (pad && !own) return;
    std::u16string k, d; const int mouse = own ? 0 : mouse_moves();
    for (const auto& r : k_row) {
        const bool look = !strcmp(r.keys, "MOUSE"); if (own && look && l == 1) continue;      /* there the right stick is the gas */
        bool all = true; std::u16string key = own ? keys(look ? "{R}" : r.text == 0x4089u ? "{<}" : r.keys, true, &all, l) : keys(r.keys, true, &all); if (!all || (look && !own && mouse != 1)) continue;
        if (r.text == 0x4089u && mouse == 2) key += u" / MOUSE";
        const std::u16string what = r.text ? part_of(tm_prompts_text(r.text), r.part) : wide(r.say); if (what.empty()) continue;
        if (!k.empty()) { k += u'\n'; d += u'\n'; } k += key; d += what; }
    const std::u16string c = cars(mouse, own ? l : -1); static std::u16string said[3];
    if (said[0] != k || said[1] != d || said[2] != c) { said[0] = k; said[1] = d; said[2] = c; stamp++; fprintf(stderr, "[prompts] CONTROLS: %d keys, %d letters beside them, change %u\n", k.empty() ? 0 : 1 + (int)std::count(k.begin(), k.end(), u'\n'), (int)c.size(), stamp); fflush(stderr); }      /* the film's fields fill themselves once for each number (says in a tool of ours) */
    tm_movie_set_text(ctx, movie, "_global.pcKeys", k); tm_movie_set_text(ctx, movie, "_global.pcDoes", d); tm_movie_set_text(ctx, movie, "_global.pcCars", c); tm_movie_set_number(ctx, movie, "_global.pcStamp", stamp);
}

/* ---- DISPLAY ---- */

void open_display(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; s_open(ctx); drain(ctx);
    const char* e = getenv("LD_FULL_FRAME"); const uint32_t rows = vm_read32(page + DISPLAY_ROWS); if (!e || !atoi(e) || !rows) return;
    Frame f(ctx); const uint32_t name = f.local(0x40); for (uint32_t i = 0; i < 8; i++) vm_write8(name + i, (uint8_t)"borders"[i]);
    f.call(HIDE, page, name, 0); const uint32_t row = vm_read32(vm_read32(rows + ITEMS) + 4u); if (row) vm_write16(row + 2u, (uint16_t)(vm_read16(row + 2u) | NO_USE));      /* the second of the four */
}

/* ---- the pause menu's tab Display ----
 * A heading (first part of the tab's box, +0xC8), then a list of five rows: left, top, right, bottom, brightness; a row is a box with its name and a slider.
 * The list is filled anew with the last row alone, so up and down have only that one; the others stay in the menu's memory (a stack of its own, gone with
 * the menu), keep their values and are never drawn. The title gives every row its place by hand each time the menu opens: for that moment the last row and
 * its slider stand where the first ones do, so the brightness gets the first row's place. */
struct Pause { uint32_t open, list, first, last, first_slider, last_slider; };
const Pause k_pause[3] = { { 0x004619A0u, 0xEC, 0xCC, 0x108, 0xDC, 0x120 }, { 0x00465FA0u, 0xF0, 0xCC, 0xDC, 0xE0, 0xF4 }, { 0x004E03A0u, 0xF0, 0xCC, 0xDC, 0xE0, 0xF4 } };      /* a match, a match online, the story */
constexpr uint32_t TAB_BOX = 0xC8, BOX_PARTS = 0x18, BOX_COUNT = 0x1C, LIST_ROWS = 0x20 /* how many */, ADD_ROW = 0x005F1874u, SLIDER_VALUE = 0x3C, UNSEEN = 0x8000 /* a mask at +6: a part is not drawn while its bits at +2 are those at +4 */;
tm_ppu_fn s_pause_open[3];
bool no_borders() { static const bool v = [] { const char* e = getenv("LD_FULL_FRAME"); return e && atoi(e); }(); return v; }
template<int N> void pause_open(ppu_context* ctx)
{
    const Pause& p = k_pause[N]; const uint32_t self = (uint32_t)ctx->gpr[3], list = vm_read32(self + p.list);
    if (!no_borders() || !list || vm_read8(list + LIST_ROWS) != 1) { s_pause_open[N](ctx); return; }
    const uint32_t row = vm_read32(self + p.first), last = vm_read32(self + p.last), a = vm_read32(self + p.first_slider), b = vm_read32(self + p.last_slider), va = vm_read32(a + SLIDER_VALUE), vb = vm_read32(b + SLIDER_VALUE);
    vm_write32(self + p.first, last); vm_write32(self + p.last, row); vm_write32(self + p.first_slider, b); vm_write32(self + p.last_slider, a);
    s_pause_open[N](ctx); drain(ctx);
    vm_write32(self + p.first, row); vm_write32(self + p.last, last); vm_write32(self + p.first_slider, a); vm_write32(self + p.last_slider, b);
    const uint32_t na = vm_read32(a + SLIDER_VALUE), nb = vm_read32(b + SLIDER_VALUE); if (na != va || nb != vb) { vm_write32(a + SLIDER_VALUE, nb); vm_write32(b + SLIDER_VALUE, na); }      /* values given meanwhile went to the wrong one */
}
}   // namespace

void tm_pause_display(ppu_context* ctx, uint32_t self, int kind)
{
    tm_game_pages_hook(); if (!no_borders() || !s_pause_open[kind]) return;
    const Pause& p = k_pause[kind]; const uint32_t box = vm_read32(self + TAB_BOX), list = vm_read32(self + p.list), last = vm_read32(self + p.last); if (!box || !list || !last) return;
    if (vm_read8(list + LIST_ROWS) != 5 || vm_read8(box + BOX_COUNT) != 2) { fprintf(stderr, "[prompts] pause menu %d: Display is not as it was, left alone\n", kind); fflush(stderr); return; }
    const uint32_t head = vm_read32(vm_read32(box + BOX_PARTS)); if (head) { vm_write16(head + 4u, 0); vm_write16(head + 6u, UNSEEN); }
    vm_write8(list + LIST_ROWS, 0); { Frame f(ctx); f.call(ADD_ROW, list, last); }
    fprintf(stderr, "[prompts] pause menu %d: Display without the screen borders, %u row\n", kind, vm_read8(list + LIST_ROWS)); fflush(stderr);
}

/* ---- the training's lessons ----
 * 001A8560 (training, lesson, four or five numbers of texts) copies a lesson's texts when the training begins: head, "PERFORM 3 TIMES", name, and its sentence of
 * one or two lines. 001ABE18 shows them, once a picture. When the words are made anew (another device in the hand, another key), the copies are too. */
double tm_fov_now(void);      /* tm_wide.cpp */
void func_001A8560_lifted(ppu_context* ctx);
void func_001ABE18_lifted(ppu_context* ctx);
namespace {
constexpr uint32_t TEXT_BY_NUMBER = 0x0035AE68u, TRAINING_TEXTS = 0x00C9A010u, LESSONS = 0x28 /* how many it has so far */, LESSON = 0x4F0, L_HEAD = 0x1A8, L_TIMES = 0x268, L_NAME = 0x328, L_SAYS = 0x3E8;
struct { uint32_t at; unsigned told; uint32_t key[64][5]; } s_train;
void copy_lesson(ppu_context* ctx, uint32_t to, uint32_t room, uint32_t key, uint32_t more)
{
    Frame f(ctx); uint32_t n = 0;
    for (const uint32_t k : { key, more }) { const uint32_t p = k ? f.call(TEXT_BY_NUMBER, TRAINING_TEXTS, k) : 0; if (!p) continue;
        if (k == more && n + 1 < room) vm_write16(to + 2 * n++, '\n');
        for (uint32_t i = 0; n + 1 < room; i++) { const uint16_t c = vm_read16(p + 2 * i); if (!c) break; vm_write16(to + 2 * n++, c); } }
    vm_write16(to + 2 * n, 0);
}
/* The boxes behind the lessons' names and the controller beside them are things of the world: the title puts them 20 feet before the camera (001A7C90, 001AA3A0), the names
 * over them are flat. With another FIELD OF VIEW the boxes shrank to the middle and the names stayed (12-24). As much nearer as the camera sees more: the size and the place of 100 %. */
void lessons_keep_size(ppu_context* ctx, uint32_t t)
{
    constexpr uint32_t CAMERA_OF_VIEW = 0x006C0878u, CONTROLLER = 0xDC; constexpr float FEET = 20; const double k = tm_fov_now(); if (k == 1.0 || !t) return;
    auto rf = [](uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; };
    Frame f(ctx); const uint32_t cam = f.call(CAMERA_OF_VIEW, 0); if (!cam) return;
    float ahead[3], eye[3]; for (uint32_t i = 0; i < 3; i++) { ahead[i] = rf(cam + 0x2F0 + 4 * i); eye[i] = rf(cam + 0x310 + 4 * i); }
    auto nearer = [&](uint32_t node) {
        if (!node || !(vm_read8(node + 0xF) & 0x80)) return;      /* not shown */
        float far_ = 0; for (uint32_t i = 0; i < 3; i++) far_ += (rf(node + 0x40 + 4 * i) - eye[i]) * ahead[i];
        if (std::fabs(far_ - FEET) > 0.1f) return;      /* not put there in this picture */
        for (uint32_t i = 0; i < 3; i++) { const float at = rf(node + 0x40 + 4 * i) + ahead[i] * (float)(FEET / k - FEET); uint32_t v; memcpy(&v, &at, 4); vm_write32(node + 0x40 + 4 * i, v); } };
    nearer(vm_read32(t + CONTROLLER));
    const uint32_t n = vm_read32(t + LESSONS); for (uint32_t i = 0; i < n && i < 32; i++) for (uint32_t part = 0x10C; part <= 0x18C; part += 0x20) nearer(vm_read32(t + vm_read32(t + 0x2C + 4 * i) * LESSON + part));
}
}   // namespace
void func_001A8560(ppu_context* ctx)
{
    const uint32_t t = (uint32_t)ctx->gpr[3], lesson = (uint32_t)ctx->gpr[4];
    if (t != s_train.at || !vm_read32(t + LESSONS)) { memset(&s_train, 0, sizeof s_train); s_train.at = t; s_train.told = tm_prompts_told(); }
    if (lesson < 64) for (int i = 0; i < 5; i++) s_train.key[lesson][i] = (uint32_t)ctx->gpr[5 + i];
    func_001A8560_lifted(ctx);
}
int tm_newcar_special_begun(void);      /* tm_newcars_special.cpp */
void func_001ABE18(ppu_context* ctx)
{
    const uint32_t t = (uint32_t)ctx->gpr[3];
    if (const unsigned told = tm_prompts_told(); t == s_train.at && told != s_train.told) {
        s_train.told = told; int n = 0;
        for (uint32_t i = 0; i < 64; i++) { const uint32_t* k = s_train.key[i], at = t + i * LESSON; if (!k[0]) continue; n++;
            copy_lesson(ctx, at + L_HEAD, 0x60, k[0], 0); copy_lesson(ctx, at + L_TIMES, 0x60, k[1], 0); copy_lesson(ctx, at + L_NAME, 0x60, k[2], 0); copy_lesson(ctx, at + L_SAYS, 0x100, k[3], k[4]); }
        fprintf(stderr, "[prompts] training: %d lessons with the new words\n", n); fflush(stderr); }
    /* Lesson 12 is FIRE, 20 the car's OTHER SPECIAL: 001AAB08 looks at the kind of weapon that was fired last (+0, -1 = none). The added cars' specials fire none of the title's weapons, so nothing was counted and the training had no end.
     * 70 counts in both, without another question. */
    if (const int begun = tm_newcar_special_begun(); begun && vm_read32(t + 0x24) < vm_read32(t + LESSONS)) {
        const uint32_t kind = vm_read32(t + 0x2C + 4 * vm_read32(t + 0x24)); if (kind == 12 || (kind == 20 && begun == 2)) { vm_write32(t, 0x70); vm_write8(t + 4, 0); vm_write32(t + 0xC0, 0); } }
    func_001ABE18_lifted(ctx); lessons_keep_size(ctx, t);
}

void tm_detail_install(void);      /* tm_detail.cpp */
void tm_bomb_lock_install(void);   /* tm_bomb_lock.cpp */
void tm_game_pages_hook(void)      /* from the movies' first step on the game's thread: by then the loader has registered the game's functions */
{
    static bool done; if (done) return; done = true; tm_lobby_hook(); tm_detail_install(); tm_bomb_lock_install();
    s_fill = ppu_lookup_function(CONTROLS_FILL); s_open = ppu_lookup_function(DISPLAY_OPEN);
    if (s_fill) ppu_register_function(CONTROLS_FILL, fill);
    if (s_open) ppu_register_function(DISPLAY_OPEN, open_display);
    for (int i = 0; i < 3; i++) s_pause_open[i] = ppu_lookup_function(k_pause[i].open);
    if (s_pause_open[0]) ppu_register_function(k_pause[0].open, pause_open<0>);
    if (s_pause_open[1]) ppu_register_function(k_pause[1].open, pause_open<1>);
    if (s_pause_open[2]) ppu_register_function(k_pause[2].open, pause_open<2>);
    if (!s_fill || !s_open) { fprintf(stderr, "[prompts] the pages CONTROLS and DISPLAY are not where they were: left alone\n"); fflush(stderr); }
}
