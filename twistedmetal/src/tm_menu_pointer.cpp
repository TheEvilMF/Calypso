/*
 * The mouse in the game's own menus. BCUS98106 1.06.
 *
 * Every page of the menus' film (ui.gfx) that has a list says once a frame which of its rows is chosen: 5DDF18(page, place). The mouse chooses where the
 * page takes the pad's buttons, 5DD434: between the two calls OPTIONS, AUDIO notes the values it has shown, and a bar pulled in 5DDF18 was never drawn (until
 * 12-23; the lines of help stood still in the same way). The film is asked which row lies under the arrow (hitTest of the rows' clips; m_childNames has their names in the order
 * of the list), and the list takes the place through the game's own function, as from the pad. A click is a button of the first pad: CROSS on a button,
 * LEFT or RIGHT on a value, and on the words at the bottom (SELECT, SAVE, BACK) the button whose sign stands there.
 *
 * Online play has two pages with a row of tabs, the list of games and the room (tabs_mouse): a click opens a tab as LEFT or RIGHT and then CROSS would, START of the room asks for a second click; the arrow over a game, a
 * setting or YES and NO goes in by itself. Other pages with several lists (profile, rewards) and pages without one keep keys and pad; in online play the right button and the words at the bottom work on them too.
 *
 * A volume (the class SLIDER, in the film's pages and in the pause menu) goes where the click is and follows the arrow as long as the button is down.
 *
 * The pause menu of a match (three classes, the same members) is no part of the film: it has its numbers itself, in the same units. Where they stand was found
 * by Simon SAR (his port's pause_menu.cpp). Under a tab lies a FORM (the controller), a BOX with a list of rows with bars (display, audio), or words and
 * tables that do nothing. The arrow over a row goes into the form by itself; a click on another tab keeps what was changed, as ACCEPT does, the right button
 * throws it away, as BACK does. EXIT GAME? and RESTART GAME? take the page's place: YES and NO are tabs there; these and every other
 * question of the title (leaving an online match, deleting a game, its boxes) get the mouse in tm_question_pointer. tests/pointer runs this file over pictures of
 * the title's memory. TM_PAUSE_POINTER=0 turns it off.
 */
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#include "ppu_recomp.h"
#include "tm_guest.h"
#include "tm_pointer.h"
#include "../../ps3recomp/libs/input/cellPad.h"

namespace {
enum { CHOOSE = 0x005F1CB0u /* (list, place) -> 1: it was another */, GIVE_BACK = 0x008280B8u /* (owner, value, data) */, LIST = 0x00D09BD8u /* the class of the lists */, SOUNDS = 0x00F58BBCu };
enum { LIST_ROWS = 0x1C, LIST_COUNT = 0x20, LIST_PLACE = 0x30, PAGE_FILM = 0x58, PAGE_NAME = 0x5D, PAGE_LEAVES = 0x7F, FILM_GET = 0x44, FILM_INVOKE = 0x58, SOUND_MOVED = 0x0C, ROW_BUTTON = 2 /* the kind of a row that is only a button */ };
enum { LEFT = 0x0080, RIGHT = 0x0020, UP = 0x0010, DOWN = 0x0040, CROSS = 0x4000, CIRCLE = 0x2000 };

/* The pages by their class: where they keep their list, and what a click does on a row that has a value: changes it; goes on (CROSS); or both, on the value and beside it. */
struct Page { uint32_t cls; uint16_t list; enum { VALUE, GO, BOTH } click; };
constexpr Page k_pages[] = {
    { 0x00D07118, 0x088, Page::VALUE }, /* MainMenu */       { 0x00D07218, 0x08C, Page::VALUE }, /* OptionsMenu */     { 0x00D07518, 0x108, Page::VALUE }, /* audioMenu */
    { 0x00D07598, 0x0FC, Page::VALUE }, /* displayMenu */    { 0x00D07498, 0x08C, Page::VALUE }, /* controller_menu */ { 0x00D07298, 0x0F8, Page::GO },    /* moviesMenu */
    { 0x00D07418, 0x08C, Page::VALUE }, /* DifficultyMenu */ { 0x00D07B28, 0x08C, Page::VALUE }, /* _training */       { 0x00D089B8, 0x08C, Page::VALUE }, /* _tips */
    { 0x00D07AA8, 0x08C, Page::VALUE }, /* _1pModes */       { 0x00D079A8, 0x08C, Page::VALUE }, /* _2pModes */        { 0x00D07A28, 0x08C, Page::VALUE }, /* _3p4pModes */
    { 0x00D07928, 0x08C, Page::BOTH },  /* mpMenu */         { 0x00D07C28, 0x0AC, Page::VALUE }, /* AutoMatchMenu */   { 0x00D04D40, 0x09C, Page::BOTH },  /* StoryMainMenu */
    { 0x00D04E40, 0x118, Page::GO },    /* StorySaveMenu */  { 0x00D04FC0, 0x1F4, Page::VALUE }, /* GameSetup_1P */    { 0x00D05040, 0x2F4, Page::VALUE }, /* GameSetup_2P */
    { 0x00D050C0, 0x314, Page::VALUE }, /* GameSetup_4P */   { 0x00D07618, 0x0A0, Page::VALUE }, /* carsel_MP */       { 0x00D07898, 0x088, Page::VALUE }, /* customizeMenu */
};

/* Questions to the film, as the game asks them. */
struct Film {
    Frame f; uint32_t film; std::string page;
    Film(ppu_context* ctx, uint32_t p) : f(ctx), film(vm_read32(p + PAGE_FILM)) { for (uint32_t i = 0; i < 32; i++) { const char c = (char)vm_read8(p + PAGE_NAME + i); if (!c) break; page += c; } }
    uint32_t text(const std::string& s) const { const uint32_t at = f.local(0x60); for (size_t i = 0; i <= s.size() && i < 0x90; i++) vm_write8(at + (uint32_t)i, i < 0x8F ? (uint8_t)s.c_str()[i] : 0); return at; }
    uint32_t fn(uint32_t slot) const { const uint32_t o = vm_read32(vm_read32(film) + slot); return o ? vm_read32(o) : 0; }
    /* what stands at `path`: a kind (0 nothing, 2 yes or no, 3 a number, 4 a text, 8 a clip), its value in *v and *s */
    uint32_t get(const std::string& path, double* v = nullptr, std::string* s = nullptr)
    {
        const uint32_t at = f.local(0); vm_write64(at, 0); vm_write64(at + 8, 0);
        const uint32_t code = fn(FILM_GET); if (!code || !(f.call(code, film, at, text(path)) & 0xFFu)) return 0;
        const uint32_t type = vm_read32(at + 4), kind = type & 0x3Fu; const uint64_t data = vm_read64(at + 8);
        if (v && kind == 2) *v = (data >> 56) != 0; if (v && kind == 3) memcpy(v, &data, 8);
        if (s && kind == 4) for (uint32_t p = type & 0x40u ? vm_read32((uint32_t)(data >> 32)) : (uint32_t)(data >> 32), i = 0; p && i < 64; i++) { const char c = (char)vm_read8(p + i); if (!c) break; *s += c; }
        if (type & 0x40u) f.call(GIVE_BACK, vm_read32(at), at, (uint32_t)(data >> 32));
        return kind;
    }
    bool shown(const std::string& clip) { double v = 0; return get(clip + "._visible", &v) == 2 && v != 0; }
    bool hit(const std::string& clip, float x, float y)      /* the point is in the box of the clip; units of the stage, 1280x720 */
    {
        const uint32_t res = f.local(0), a = f.local(0x10); for (uint32_t i = 0; i < 0x40; i += 8) vm_write64(res + i, 0);
        const double d[2] = { x, y }; for (uint32_t i = 0; i < 2; i++) { uint64_t u; memcpy(&u, &d[i], 8); vm_write32(a + 16 * i + 4, 3); vm_write64(a + 16 * i + 8, u); }
        vm_write32(a + 36, 2); const uint32_t code = fn(FILM_INVOKE);
        return code && (f.call(code, film, text(clip + ".hitTest"), res, a, 3) & 0xFFu) && (vm_read32(res + 4) & 0x3Fu) == 2 && vm_read8(res + 8);
    }
};

/* A bar with a value from 0 to 1, the same part in the film's pages (not seen, the film draws its own) and in the pause menu. */
enum { SLIDER = 0x00D09B80u, S_X = 0x0C, S_Y = 0x0E, S_WIDE = 0x10, S_HIGH = 0x12, S_EDGE = 0x14, S_EDGE2 = 0x16, S_SIDE = 0x20, S_LEFT = 0x24, S_RIGHT = 0x26, S_VALUE = 0x3C, S_LONG = 0x40, S_PLAIN = 0x5A, S_WORDS = 0x5C, S_SAYS = 0x64, S_GRID = 0xA1 };
enum { TYPE_BOX = 9, W_CHILDREN = 0x18, W_COUNT = 0x1C, L_KIND = 0x4C /* 1: the choices of a value, one of them shown */ };
bool there(uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }
float real(uint32_t at) { const uint32_t u = vm_read32(at); float f; memcpy(&f, &u, 4); return f == f ? f : 0; }
struct Drag { uint32_t slider = 0; float x0 = 0, range = 0; } s_drag;      /* the bar the button went down on; its value is (x - x0) / range */
bool slide(const Drag& d, float x)
{
    if (!there(d.slider) || vm_read32(d.slider) != SLIDER || d.range <= 0) return false;      /* the page has gone */
    int v = (int)(std::clamp((x - d.x0) / d.range, 0.0f, 1.0f) * 100 + 0.5f); if (const int g = vm_read8(d.slider + S_GRID)) v = v / g * g;
    const float f = (float)v / 100; uint32_t u; memcpy(&u, &f, 4); if (vm_read32(d.slider + S_VALUE) == u) return false; vm_write32(d.slider + S_VALUE, u); return true;
}
bool dragged(const TmDid& d)      /* a move that belongs to a bar */
{
    if (!s_drag.slider) return false;
    if (d.what == TmDid::MOVED && tm_pointer_held(d.at)) { slide(s_drag, d.x); return true; }
    static const bool log = getenv("TM_POINTER_LOG") != nullptr;
    if (log && there(s_drag.slider) && vm_read32(s_drag.slider) == SLIDER) { fprintf(stderr, "[pointer] the bar is let go at %.0f of 100\n", real(s_drag.slider + S_VALUE) * 100); fflush(stderr); }
    s_drag.slider = 0; return false;
}
uint32_t slider_in(uint32_t w)      /* the bar of a row: the row itself or one of its parts */
{
    if (!there(w)) return 0; if (vm_read32(w - 4) == SLIDER) return w - 4; if (vm_read8(w) != TYPE_BOX) return 0;
    for (uint32_t i = 0; i < vm_read8(w + W_COUNT); i++) { const uint32_t c = vm_read32(vm_read32(w + W_CHILDREN) + 4 * i); if (there(c) && vm_read32(c - 4) == SLIDER) return c - 4; }
    return 0;
}

struct Row { int i; std::string name, clip; };
bool row_at(Film& m, uint32_t list, float x, float y, Row* out)
{
    const uint32_t rows = vm_read32(list + LIST_ROWS), n = vm_read8(list + LIST_COUNT); std::vector<Row> at;
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t row = vm_read32(rows + 4 * i); std::string name;
        if (!row || (vm_read16(row + 2) & 4u) || m.get(m.page + ".m_childNames." + std::to_string(i), nullptr, &name) != 4 || name.empty()) continue;      /* 4: it cannot be chosen now */
        const std::string clip = m.page + "." + name; if (m.hit(clip, x, y) && m.shown(clip)) at.push_back({ (int)i, name, clip }); }
    /* The boxes of neighbours reach into each other: the row whose middle is nearest. */
    for (float d = 3; at.size() > 1 && d < 120; d += 3) { std::vector<Row> in; for (const Row& r : at) if (m.hit(r.clip, x, y - d) && m.hit(r.clip, x, y + d)) in.push_back(r); if (in.empty()) break; at = in; }
    if (at.empty()) return false;
    *out = at[0]; return true;
}
int choose(Film& m, uint32_t list, const Row& r)
{
    if (vm_read8(list + LIST_PLACE) == r.i || !(m.f.call(CHOOSE, list, (uint32_t)r.i) & 0xFFu)) return 0;
    const uint32_t s = vm_read32(SOUNDS), o = s ? vm_read32(vm_read32(s) + SOUND_MOVED) : 0; if (o) m.f.call(vm_read32(o), s);
    return 1;
}
int side(Film& m, const std::string& clip, float x, float y)      /* the half of the clip the point is in */
{
    for (float d = 4; d < 700; d += 4) { if (!m.hit(clip, x + d, y)) return RIGHT; if (!m.hit(clip, x - d, y)) return LEFT; }
    return RIGHT;
}
int button_for(Film& m, const Page& p, uint32_t list, const Row& r, float x, float y)
{
    if (vm_read8(vm_read32(vm_read32(list + LIST_ROWS) + 4 * r.i)) == ROW_BUTTON || p.click == Page::GO || r.name == "manageSkinsBtn" || r.name == "cs_custom_btn") return CROSS;      /* two buttons that are rows with a value to the game */
    std::string value = r.clip; for (const char* c : { ".Button1", ".slider" }) if (m.get(r.clip + c)) value = r.clip + c;
    if (m.hit(value, x, y)) return side(m, value, x, y);
    return p.click == Page::BOTH ? CROSS : RIGHT;
}
/* Which of the words lgd1.. in the last line of a page have a sign for CROSS or CIRCLE (ui.gfx 1.06), a bit for each: a question for one that is not there is a line of error in the log. A page that is not named has 2 and 3. */
unsigned words_of(const std::string& page)
{
    static const struct { const char* page; unsigned has; } k[] = {
        { "MainMenu", 0x04 }, { "audioMenu", 0x28 }, { "displayMenu", 0x28 }, { "controller_menu", 0x28 }, { "GameSetup_1P", 0x28 }, { "GameSetup_2P", 0x28 }, { "GameSetup_4P", 0x28 }, { "StorySaveMenu", 0x48 }, { "StoryMainMenu", 0x48 },
        { "customizeMenu", 0x12 }, { "CreditsMenu", 0x02 }, { "netGameResults", 0x02 }, { "netGameXpResults", 0x02 }, { "garageInfoMenu", 0x06 }, { "_tipsGameplay", 0x04 }, { "_tipsGamemode", 0x08 }, { "_tipsLevel", 0x08 }, { "_tipsVehicle", 0x08 },
        { "_lanLobby", 0 }, { "_Lobby", 0 }, { "_gameRoom", 0 }, { "xpMenu", 0 }, { "checkSaved", 0 }, { "blackFader", 0 }, { "invite_notice", 0 }, { "dirtFrame", 0 }, { "legal_havok", 0 }, { "legal_esrb", 0 }, { "legal_esp", 0 }, { "legal_santaMonica", 0 } };
    for (const auto& w : k) if (page == w.page) return w.has;
    return page.compare(0, 6, "_pane_") ? 0x0C : 0;
}
int button_of_words(Film& m, float x, float y)      /* the last line: its words say with a sign which button they stand for */
{
    const unsigned has = words_of(m.page);
    for (int i = 1; i <= 7; i++) {
        if (!(has >> i & 1)) continue;
        const std::string clip = m.page + ".legend.lgd" + std::to_string(i); double v = 0;
        if (m.hit(clip, x, y) && m.shown(clip) && m.get(clip + ".xORcirImg._currentframe", &v) == 3) return v == 1 ? CROSS : v == 2 ? CIRCLE : 0; }
    return 0;
}
bool grip(Film& m, uint32_t list, const Row& r, float x, float y)      /* a click on the bar of a volume: it goes there, and with the arrow until the button is up */
{
    const uint32_t s = slider_in(vm_read32(vm_read32(list + LIST_ROWS) + 4 * r.i)); const bool gamma = m.page == "displayMenu"; const std::string clip = gamma ? m.page + ".gammaSlider" : r.clip + ".slider"; if (!s || !m.hit(clip, x, y)) return false;
    float a = x, b = x; for (float step = 64; step >= 1; step /= 2) { while (a > -200 && m.hit(clip, a - step, y)) a -= step; while (b < 1480 && m.hit(clip, b + step, y)) b += step; }
    /* ui.gfx: the clip is 328.1 wide, its bar ends between 9.2 (nothing) and 240.7 (all), then the number; gammaSlider 245.9 wide, 8.5 and 240.0, no number */
    if (!gamma && x > a + (b - a) * 0.745f) return false;
    s_drag = gamma ? Drag{ s, a + (b - a) * 0.0346f, (b - a) * 0.9414f } : Drag{ s, a + (b - a) * 0.028f, (b - a) * 0.7056f }; slide(s_drag, x); return true;
}
void mouse(ppu_context* ctx, uint32_t page, const Page& p, uint32_t list, const TmDid& d)
{
    static const bool log = getenv("TM_POINTER_LOG") != nullptr; Film m(ctx, page); Row r = { -1 }; int b = 0, moved = 0; if (!m.film || m.page.empty() || dragged(d)) return;
    if (d.what == TmDid::WHEEL) b = d.notches > 0 ? UP : DOWN;
    else if (d.what == TmDid::RIGHT) b = CIRCLE;
    else if (m.shown(m.page)) {
        if (row_at(m, list, d.x, d.y, &r) || (m.page == "displayMenu" && m.hit("displayMenu.gammaSlider", d.x, d.y) && (r = { 0, "gamma", "displayMenu.gamma" }, true))) {      /* the bar stands beside its row */ moved = choose(m, list, r); if (d.what == TmDid::LEFT && !grip(m, list, r, d.x, d.y)) b = button_for(m, p, list, r, d.x, d.y); }
        else if (d.what == TmDid::LEFT) b = button_of_words(m, d.x, d.y); }
    if (b) tm_pointer_press((uint16_t)b, b == LEFT || b == RIGHT);
    if (log && (moved || d.what != TmDid::MOVED)) { double focus = -1; m.get(m.page + ".m_currentFocus", &focus);
        fprintf(stderr, "[pointer] %s %.0f,%.0f row %d %s, place %d, marked before %g, button 0x%04X", m.page.c_str(), d.x, d.y, r.i, r.name.c_str(), vm_read8(list + LIST_PLACE), focus, b);
        if (s_drag.slider) fprintf(stderr, ", bar at %.0f of 100", real(s_drag.slider + S_VALUE) * 100); fprintf(stderr, "\n"); fflush(stderr); }
}
}   // namespace

static struct { uint32_t page; ULONGLONG at; } s_says;      /* the page that said the place of its own list last, and when */
void func_005DDF18_lifted(ppu_context* ctx);
void func_005DDF18(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3], cls = page ? vm_read32(page) : 0;
    for (const Page& p : k_pages) if (p.cls == cls) { const uint32_t list = vm_read32(page + p.list); if (list && vm_read32(list) == LIST && vm_read8(list + LIST_PLACE) == (uint8_t)ctx->gpr[4]) s_says = { page, GetTickCount64() }; break; }
    func_005DDF18_lifted(ctx);
}
/* The page on top takes its buttons (5DD434, the hook is tm_lobby.cpp's), once a frame. true: it is one of these pages, the mouse is dealt with. */
bool tm_menu_pointer(ppu_context* ctx, uint32_t page)
{
    static const bool off = [] { const char* e = getenv("TM_MENU_POINTER"); return e && e[0] == '0'; }(); if (off || !page) return false;
    const uint32_t cls = vm_read32(page);
    for (const Page& p : k_pages) if (p.cls == cls) {
        const uint32_t list = vm_read32(page + p.list);
        if (list && vm_read32(list) == LIST && s_says.page == page && GetTickCount64() - s_says.at < 500 && !vm_read8(page + PAGE_LEAVES) && !(cellPad_driving_hook && cellPad_driving_hook())) { TmDid d; while (tm_pointer_menu(&d)) mouse(ctx, page, p, list, d); }
        return true; }
    return false;
}

/* ---- the pause menu ------------------------------------------------------------------------------------------------------ */

namespace {
enum { P_TABS = 0xAC, T_LIST = 0x08, T_TABLE = 0x10 /* 12 bytes a tab, its words at +4 */, T_KIND = 0x0C /* 2: in the middle */, T_WIDE = 0x14, T_X = 0x1C, T_Y = 0x20, T_HIGH = 0x18, T_FIRST = 0x28, T_LAST = 0x2A, T_IN = 0x49 /* inside the form of the tab */, T_NOW = 0x4A,
       W_X = 0x14, W_WIDE = 0x18, FORM = 0x00D09B38, F_ROWS = 0x0E, F_X = 0x10, F_Y = 0x12, F_WIDE = 0x14, F_HIGH = 0x18 /* of a row */, F_HEAD = 0x1A, F_GAP = 0x22, F_TABLE = 0x54, F_NOW = 0x58, F_SHOWN = 0x60, F_TOP = 0x64,
       ROW_VALUES = 0x00D09C38 /* the class of a row with a value */, ROW_LIST = 0x40 };
enum { AREA_OF = 0x005D4EF8u, TAB_TO = 0x005D43DCu, TAB_IN = 0x005D435Cu, IS = 0x005CE198u /* (widget, 4): it is off */, CONTENT = 0x005D8C24u, FORM_TO = 0x005E9B0Cu };
void moved_sound(Frame& f) { const uint32_t s = vm_read32(SOUNDS), o = s ? vm_read32(vm_read32(s) + SOUND_MOVED) : 0; if (o) f.call(vm_read32(o), s); }
bool mine(uint32_t owner) { return owner == 0 || (int)owner == cellPad_stands_for(); }      /* the first player's page, or one of somebody whose controller is gone */
bool uppermost(ppu_context* ctx, uint32_t page)      /* the first player's, and nothing lies over it: a question, another page. The pages stand in a stack for each player */
{
    const uint32_t pages = vm_read32(page + 0x0C), o = vm_read32(vm_read32(page) + 0x50); if (!there(pages) || !there(o)) return false;
    { Frame f(ctx); if (!mine(f.call(vm_read32(o), page))) return false; }      /* whose it is; the mouse is the first one's */
    const uint32_t own = vm_read8(page + 0x55), depth = vm_read32(pages + 0x2A10 + 4 * own); return own < 4 && depth < 10 && vm_read32(pages + 0x10 + 40 * own + 4 * depth) == page;
}
int s16(uint32_t at) { return (int16_t)vm_read16(at); }
constexpr uint32_t HALTED = 0x017DFD98u;      /* two bytes, 2 apart: the match stands still */
uint32_t s_book, s_open; std::atomic<ULONGLONG> s_drawn;      /* the stacks and the page of the pause menu drawn last, and when */
/* SELECT or ACCEPT, and BACK at the bottom, in the middle: a line with the signs of the buttons, one word or two. */
int button_below(uint32_t page, float x, float y)
{
    uint32_t bar = 0; for (const uint32_t o : { 0xA0u, 0x98u, 0xBCu }) if (const uint32_t w = vm_read32(page + o); !bar && there(w) && vm_read8(w) == 0x1D) bar = w;
    if (!bar || y < 680 || x < 490 || x > 790) return 0; const uint32_t n = vm_read32(bar + 0x488), all = vm_read32(bar + 0x4CC); if (n < 2 || !all) return n ? CIRCLE : 0;
    return x < 640 + ((float)vm_read8(bar + 0x409) / (float)all - 0.5f) * 100 ? CROSS : CIRCLE;
}

/* What lies under a tab that can be chosen: the rows of a FORM, or of the list in a BOX. Units of the stage. */
struct Line { uint32_t slider, values; float x, y, wide, high; int i; };      /* values: the list of its choices */
struct Under { uint32_t form = 0, list = 0; std::vector<Line> lines; };
bool dead(uint32_t w) { const uint32_t f = vm_read16(w + 2), m = vm_read16(w + 6); return (f & 4u) || (m && (f & m) == vm_read16(w + 4)); }      /* it is off, or hidden */
bool is_list(uint32_t w) { return vm_read32(w - 4) == LIST; }
Under under(uint32_t content, float x, float y)
{
    Under u; if (!there(content)) return u;
    if (vm_read32(content - 4) == FORM) {
        const uint32_t f = u.form = content - 4; const float h = (float)vm_read16(f + F_HIGH); if (h <= 0) return u;
        x += (float)s16(f + F_X); y += (float)s16(f + F_Y) + (float)vm_read16(f + F_HEAD) + (float)vm_read8(f + F_GAP);
        const int n = std::min<int>(vm_read16(f + F_ROWS), vm_read16(f + F_SHOWN)), top = vm_read16(f + F_TOP);
        for (int i = 0; i < n; i++) { const uint32_t r = vm_read32(vm_read32(f + F_TABLE) + 4u * (uint32_t)(top + i)); const uint32_t v = there(r) && vm_read32(r) == ROW_VALUES ? vm_read32(r + ROW_LIST) : 0;
            u.lines.push_back({ 0, there(v) ? v : 0, x, y + h * (float)i, (float)vm_read16(f + F_WIDE), h, i }); }
        return u; }
    if (vm_read8(content) != TYPE_BOX) return u;
    /* A part stands where its box is, plus the box's own place (+10, +14) and a step (+8, +C) for each part before it. */
    const auto at = [](uint32_t w, uint32_t i, float& px, float& py) { px += real(w + 0x10) + real(w + 8) * (float)i; py += real(w + 0x14) + real(w + 0x0C) * (float)i; };
    for (uint32_t k = 0; k < vm_read8(content + W_COUNT) && !u.list; k++) {
        const uint32_t l = vm_read32(vm_read32(content + W_CHILDREN) + 4 * k); if (!there(l) || !is_list(l) || dead(l) || vm_read32(l - 4 + L_KIND) == 1) continue;
        float lx = x, ly = y; at(content, k, lx, ly); u.list = l - 4;
        for (uint32_t i = 0; i < vm_read8(l + W_COUNT); i++) {
            const uint32_t r = vm_read32(vm_read32(l + W_CHILDREN) + 4 * i); if (!there(r) || dead(r)) continue; float rx = lx, ry = ly; at(l, i, rx, ry);
            const bool box = vm_read8(r) == TYPE_BOX; uint32_t values = 0; const uint32_t s = slider_in(r);
            for (uint32_t c = 0; box && c < vm_read8(r + W_COUNT); c++) { const uint32_t w = vm_read32(vm_read32(r + W_CHILDREN) + 4 * c); if (there(w) && is_list(w)) values = w - 4; if (there(w) && w - 4 == s) at(r, c, rx, ry); }
            if (s) u.lines.push_back({ s, values, rx + (float)s16(s + S_X), ry + (float)s16(s + S_Y), (float)vm_read16(s + S_WIDE), (float)vm_read16(s + S_HIGH), (int)i }); } }
    return u;
}
int over(const Under& u, float x, float y)      /* which of them the arrow is over, in u.lines; the words on the left belong to a bar, and the room between two bars to the nearer one */
{
    int best = -1; float least = 1e9f;
    for (size_t k = 0; k < u.lines.size(); k++) { const Line& l = u.lines[k]; const float left = l.slider ? l.x - 220 : l.x, off = std::abs(y - l.y - l.high / 2);
        if (x >= left && x <= l.x + l.wide + (l.slider ? 12 : 0) && off <= l.high / 2 + (l.slider ? 8 : 0) && off < least) { least = off; best = (int)k; } }
    return best;
}
bool grip(const Line& l, float x)      /* the title draws the knob in 5ED888 from the same numbers */
{
    const uint32_t s = l.slider; if (!s || x < l.x - 6 || x > l.x + l.wide + 12) return false;
    const float edge = (float)std::max(vm_read16(s + S_EDGE), vm_read16(s + S_EDGE2)), track = l.wide - (float)vm_read16(s + S_LEFT) - (float)vm_read16(s + S_RIGHT) - (float)vm_read16(s + (vm_read8(s + S_SAYS) ? S_WORDS : S_PLAIN)) - 2 * edge;
    const float bar = std::floor(real(s + S_LONG) * track), knob = std::floor(std::floor((l.high - 2 * edge) * 0.8f) * 0.25f), x0 = l.x + (float)vm_read16(s + S_LEFT) + (vm_read32(s + S_SIDE) == 1 ? 4 : track - bar);
    s_drag = { s, x0 + knob / 2, bar - knob }; slide(s_drag, x); return true;
}
std::vector<uint32_t> what_stands(const Under& u) { std::vector<uint32_t> v; for (const Line& l : u.lines) v.push_back(l.slider ? vm_read32(l.slider + S_VALUE) : l.values ? vm_read8(l.values + LIST_PLACE) : 0u); return v; }
struct Entered { uint32_t tabs = 0; int tab = -1; std::vector<uint32_t> had; } s_in;      /* the form the arrow went into by itself, and what stood in it */

void pause_mouse(ppu_context* ctx, uint32_t page, uint32_t tabs, const TmDid& d)
{
    static const bool log = getenv("TM_POINTER_LOG") != nullptr; const bool click = d.what == TmDid::LEFT; if (dragged(d)) return;
    int b = 0, tab = -1, row = -1; const char* why = ""; Frame f(ctx);
    const uint32_t list = vm_read32(tabs + T_LIST), table = vm_read32(tabs + T_TABLE); const int now = (int8_t)vm_read8(tabs + T_NOW); const bool sound_tabs = there(list) && there(table);
    const int n = sound_tabs ? vm_read8(list + LIST_COUNT) : 0; bool in = vm_read8(tabs + T_IN) != 0; const bool was = in;
    const uint32_t out = f.local(0); f.call(AREA_OF, tabs, out);
    const float wide = (float)s16(out + 4), high = (float)s16(out + 6), left = (float)(int32_t)vm_read32(tabs + T_X), top = (float)(int32_t)vm_read32(tabs + T_Y), y0 = top + (float)(int32_t)vm_read32(tabs + T_HIGH) - high;      /* what lies under the tabs */
    const uint32_t content = now >= 0 && now < n ? f.call(CONTENT, list + 4u, (uint32_t)now) : 0; Under u = under(content, left, y0);
    const auto word = [&](int i) { return vm_read32(table + 12u * (uint32_t)i + 4u); }; const auto off = [&](int i) { return (f.call(IS, word(i), 4) & 1u) != 0; };
    const auto unchanged = [&] { return s_in.tabs == tabs && s_in.tab == now && s_in.had == what_stands(u); };
    const auto leave = [&](bool keep) {      /* out of the form. keep: what was changed, by the page's own ACCEPT */
        if (keep && !unchanged()) { const uint32_t o = vm_read32(vm_read32(page) + 0x1C); if (there(o)) f.call(vm_read32(o), page); }
        if (vm_read8(tabs + T_IN)) f.call(TAB_IN, tabs, 0); in = false; s_in.tab = -1; };
    if (!sound_tabs) why = "no tabs";
    else if (const int w = click ? button_below(page, d.x, d.y) : 0) b = w;
    else if (d.what == TmDid::WHEEL) b = d.notches > 0 ? UP : DOWN;
    else if (d.what == TmDid::RIGHT) { if (in && unchanged()) leave(false); b = CIRCLE; }      /* the arrow went in by itself: one click is enough to close the menu */
    else if (d.y < y0) {      /* the row of tabs: a click chooses one, a second one does what CROSS does on it */
        const int first = s16(tabs + T_FIRST), last = s16(tabs + T_LAST);
        if (d.y < top) why = "above the tabs";
        else if (first < 0 || last >= n || last < first) why = "no tab is shown";
        else if (!click) { if (in && unchanged()) leave(false); why = "over the tabs"; }
        else {
            for (int i = first; i <= last && tab < 0; i++) { const float x = left + (float)vm_read16(word(i) + W_X); if (!off(i) && d.x >= x && d.x <= x + (float)vm_read16(word(i) + W_WIDE)) tab = i; }
            if (tab < 0) {      /* beside them stand the signs for more: the next one that does not fit */
                const int way = d.x < left - 60 || d.x > left + wide + 60 ? 0 : d.x > left + (float)vm_read16(word(last) + W_X) + (float)vm_read16(word(last) + W_WIDE) ? 1 : d.x < left + (float)vm_read16(word(first) + W_X) ? -1 : 0;
                tab = way > 0 ? last + 1 : first - 1; while (way && tab >= 0 && tab < n && off(tab)) tab += way; if (!way || tab < 0 || tab >= n) { tab = -1; why = "beside the tabs"; } }
            if (tab == now && !in) b = CROSS;
            else if (tab >= 0) { if (in) leave(true); if (tab != now) f.call(TAB_TO, tabs, (uint32_t)tab); moved_sound(f); } }
    } else if (d.x < left || d.x > left + wide || d.y > y0 + high) why = "beside the menu";
    else if (u.lines.empty()) why = "nothing to choose under this tab";
    else {
        const int k = over(u, d.x, d.y);
        if (k < 0) why = "between the rows";
        else {
            const Line& l = u.lines[(size_t)k]; row = l.i;
            if (!in) { f.call(TAB_IN, tabs, 1); in = true; s_in = { tabs, now, what_stands(u) }; }
            if (u.form ? (int32_t)vm_read32(u.form + F_NOW) != row : vm_read8(u.list + LIST_PLACE) != row) { if (u.form) f.call(FORM_TO, u.form, (uint32_t)row, 1); else f.call(CHOOSE, u.list, (uint32_t)row); moved_sound(f); }
            if (click && !grip(l, d.x)) { const float half = l.x + l.wide / 2; if (u.form) b = !l.values ? CROSS : d.x <= half ? 0 : d.x < l.x + l.wide * 0.75f ? LEFT : RIGHT; if (!b) why = "on the name of the row"; } } }
    if (b) tm_pointer_press((uint16_t)b, b == LEFT || b == RIGHT);
    static int s_row = -1, s_tab = -1; const bool other = row >= 0 && (row != s_row || now != s_tab); if (row >= 0) { s_row = row; s_tab = now; }
    if (log && (d.what != TmDid::MOVED || other)) {
        fprintf(stderr, "[pointer] pause menu %.0f,%.0f%s: tab %d (was %d of %d%s), row %d of %d", d.x, d.y, click ? " click" : "", tab, now, n, was ? ", in its form" : in ? ", into its form" : "", row, (int)u.lines.size());
        if (s_drag.slider) fprintf(stderr, ", bar at %.0f of 100", real(s_drag.slider + S_VALUE) * 100);
        fprintf(stderr, ", button 0x%04X%s%s; under the tabs %.0f,%.0f %.0f x %.0f\n", b, *why ? ", " : "", why, left, y0, wide, high); fflush(stderr); }
}
/* EXIT GAME?, RESTART GAME?: the page stands where the pause menu stood; two tabs in the middle, YES and NO, and nothing under them but words. */
bool is_question(uint32_t page)
{
    if (!there(page) || page == s_open || vm_read32(page + 0x0C) != s_book) return false; const uint32_t t = vm_read32(page + 0xA8);
    return there(t) && vm_read8(t) == 0x1A && vm_read16(t + T_KIND) == 2 && there(vm_read32(t + T_LIST)) && there(vm_read32(t + T_TABLE)) && vm_read8(vm_read32(t + T_LIST) + LIST_COUNT) == 2;
}
uint32_t on_top() { if (!there(s_book)) return 0; const uint32_t depth = vm_read32(s_book + 0x2A10); return depth < 10 ? vm_read32(s_book + 0x10 + 4 * depth) : 0; }
void question_mouse(ppu_context* ctx, uint32_t page, const char* name, const TmDid& d)
{
    static const bool log = getenv("TM_POINTER_LOG") != nullptr; const uint32_t t = vm_read32(page + 0xA8), table = vm_read32(t + T_TABLE); const int now = (int8_t)vm_read8(t + T_NOW); int over = -1, b = 0; Frame f(ctx);
    const uint32_t out = f.local(0); f.call(AREA_OF, t, out); const float top = (float)(int32_t)vm_read32(t + T_Y), end = top + (float)(int32_t)vm_read32(t + T_HIGH) - (float)s16(out + 6);
    float wide[2]; for (uint32_t i = 0; i < 2; i++) wide[i] = (float)vm_read16(vm_read32(table + 12 * i + 4) + W_WIDE);
    const float x = (float)(int32_t)vm_read32(t + T_X) + ((float)(int32_t)vm_read32(t + T_WIDE) - wide[0] - wide[1]) / 2;
    if (d.y >= top && d.y < end && d.x >= x && d.x < x + wide[0] + wide[1]) over = d.x < x + wide[0] ? 0 : 1;
    if (over >= 0 && over != now) { f.call(TAB_TO, t, (uint32_t)over); moved_sound(f); }
    if (d.what == TmDid::RIGHT) b = CIRCLE; else if (d.what == TmDid::LEFT) b = over >= 0 ? CROSS : button_below(page, d.x, d.y);
    if (b) tm_pointer_press((uint16_t)b, false);
    if (log && (d.what != TmDid::MOVED || (over >= 0 && over != now))) { fprintf(stderr, "[pointer] question %s %.0f,%.0f%s: %s (was %s), button 0x%04X; YES from %.0f, NO to %.0f, %.0f to %.0f high\n", name, d.x, d.y, d.what == TmDid::LEFT ? " click" : "", over < 0 ? "neither" : over ? "NO" : "YES", now ? "NO" : "YES", b, x, x + wide[0] + wide[1], top, end); fflush(stderr); }
}
/* YES and NO as two rows of a list, one under the other: leaving an online match, deleting a game of the story. The words at the bottom are drawn there without a part of their own. */
void rows_mouse(ppu_context* ctx, uint32_t page, const char* name, uint32_t list, uint32_t box, bool resumes, const TmDid& d)
{
    static const bool log = getenv("TM_POINTER_LOG") != nullptr; const uint32_t w = list + 4; const float step = real(w + 0x0C), y0 = real(box + 0x14) + real(w + 0x14); int over = -1, b = 0; const int now = vm_read8(list + LIST_PLACE); float x = 640, first = 0;
    for (uint32_t i = 0; i < vm_read8(list + LIST_COUNT); i++) { const uint32_t r = vm_read32(vm_read32(list + LIST_ROWS) + 4 * i); if (!there(r)) continue; x = (float)s16(r + 8); const float y = y0 + (float)s16(r + 0x0A) + step * (float)i; if (!i) first = y; if (d.y >= y && d.y < y + step && std::abs(d.x - x) < 160) over = (int)i; }
    if (over >= 0 && over != now) { Frame f(ctx); f.call(CHOOSE, list, (uint32_t)over); moved_sound(f); }
    if (d.what == TmDid::RIGHT) b = CIRCLE; else if (d.what == TmDid::WHEEL) b = d.notches > 0 ? UP : DOWN;
    else if (d.what == TmDid::LEFT) b = over >= 0 ? CROSS : d.y < 676 ? 0 : resumes ? (d.x > 560 && d.x < 680 ? CROSS : d.x >= 680 && d.x < 875 ? CIRCLE : 0) : d.x > 525 && d.x < 648 ? CROSS : d.x >= 648 && d.x < 755 ? CIRCLE : 0;
    if (b) tm_pointer_press((uint16_t)b, false);
    if (log && (d.what != TmDid::MOVED || (over >= 0 && over != now))) { fprintf(stderr, "[pointer] question %s %.0f,%.0f%s: row %d (was %d), button 0x%04X; the first at %.0f,%.0f, %.0f a row\n", name, d.x, d.y, d.what == TmDid::LEFT ? " click" : "", over, now, b, x, first, step); fflush(stderr); }
}
/* A box of the title's: its answers are words in one line at its lower edge, each with the sign of its button (0E: CROSS, 0F: CIRCLE). yes, no: does it take that button now? */
int answer_at(uint32_t bar, float x, float y, bool yes, bool no)
{
    const float wide = (float)vm_read32(bar + 0x4D0), all = (float)vm_read32(bar + 0x4CC), top = (float)vm_read16(bar + 0x4DA); const uint32_t n = vm_read32(bar + 0x488); if (y < top || y > top + (float)vm_read16(bar + 0x4DE) || wide <= 0 || all <= 0 || !n || n > 8) return 0;
    const float in = (float)vm_read16(bar + 0x4F0), left = (float)vm_read16(bar + 0x4D8) + in + ((float)vm_read16(bar + 0x4DC) - in - (float)vm_read16(bar + 0x4F2) - wide) / 2, at = (x - left) / wide * all; if (at < -1 || at > all + 1) return 0;
    uint32_t i = 0; while (i + 1 < n && at >= (float)vm_read8(bar + 0x409 + i) - 0.5f) i++;
    const uint32_t from = vm_read8(bar + 0x408 + i); int b = 0; for (uint32_t k = from; k < from + 2 && !b; k++) { const uint16_t c = vm_read16(bar + 8 + 2 * k); b = c == 0x0E ? CROSS : c == 0x0F ? CIRCLE : 0; }
    if (!b) b = i == 0 && yes ? CROSS : CIRCLE;      /* a word without a sign */
    return b == CROSS ? (yes ? b : 0) : no ? b : 0;
}
int sign_at(uint32_t bar, float x, float y);
void box_mouse(ppu_context* ctx, uint32_t page, const char* name, uint32_t bar, bool yes, bool no, bool cars, const TmDid& d)      /* cars: RESPAWN, whose two lines are the car and the weapon of the driver: LEFT and RIGHT by the half that is clicked */
{
    static const bool log = getenv("TM_POINTER_LOG") != nullptr; int b = d.what == TmDid::LEFT ? (cars ? sign_at(bar, d.x, d.y) : answer_at(bar, d.x, d.y, yes, no)) : d.what == TmDid::RIGHT ? (no ? CIRCLE : yes ? CROSS : 0) : d.what == TmDid::WHEEL ? (d.notches > 0 ? UP : DOWN) : 0;      /* only an OK there: the right button is the OK */
    if (cars && d.what != TmDid::RIGHT && d.what != TmDid::WHEEL && d.y >= 390 && d.y < 545 && d.x > 290 && d.x < 990) {      /* where the lines stand: seen in the game */
        const uint32_t list = vm_read32(page + 0xDC); const int row = d.y < 472 ? 0 : 1; if (there(list) && vm_read32(list) == LIST && vm_read8(list + LIST_COUNT) > row && vm_read8(list + LIST_PLACE) != row) { Frame f(ctx); f.call(CHOOSE, list, (uint32_t)row); moved_sound(f); }
        if (d.what == TmDid::LEFT) b = row == 0 && d.y < 432 && d.x > 535 && d.x < 745 ? (d.x < 640 ? 0x0100 : 0x0200) /* [1] the design [2]: L2, R2 */ : d.x < 640 ? LEFT : RIGHT; }
    if (b) tm_pointer_press((uint16_t)b, b == LEFT || b == RIGHT);
    if (log && d.what != TmDid::MOVED) { fprintf(stderr, "[pointer] question %s %08X %.0f,%.0f%s: button 0x%04X; its answers%s%s in the line %d to %d high, %u wide\n", name, page, d.x, d.y, d.what == TmDid::LEFT ? " click" : "", b, yes ? " yes" : "", no ? " no" : "", vm_read16(bar + 0x4DA), vm_read16(bar + 0x4DA) + vm_read16(bar + 0x4DE), vm_read32(bar + 0x4D0)); fflush(stderr); }
}
}   // namespace

/* ---- online play: the list of games and the room ---- */

namespace {
enum { GAMES = 0x00D06B90, ROOM = 0x00D06098, TRIANGLE = 0x1000, SQUARE = 0x8000, G_TABS = 0x1558, G_LIST = 0x1590, G_BUSY = 0xDDC, R_TABS = 0x1F8, R_PANE = 0x128 /* the name of the film's part with the settings */, R_KIND = 0xE4 /* which of the three lists of settings */, R_SETTINGS = 0x234, R_CAR_ROWS = 0x808, R_QUIT = 0x7EC };
enum { START_TAB, SETTINGS_TAB, VEHICLE_TAB, QUIT_TAB = 7 };
constexpr uint32_t GAME_COUNT = 0x0151BF2Cu, ROOM_STEP = 0x01652074u /* 0: the room is not open yet, its name and kind are chosen; 3: the match begins */, HOST = 0x002543E8u /* () -> this PC is the host */;
/* The last line of these two pages: each word with the sign before it. */
struct Word { const char* clip; int button, second; };      /* second: of a pair, the right half */
constexpr Word k_games_words[] = { { "cirTxt", CIRCLE }, { "triTxt", TRIANGLE }, { "triImg", TRIANGLE }, { "sqrTxt", SQUARE }, { "sqrImg", SQUARE }, { "xTxt", CROSS }, { "arwTxt", LEFT, RIGHT } },
               k_room_words[] = { { "cancelTxt", CIRCLE }, { "sqrTxt", SQUARE }, { "sqr", SQUARE }, { "enterTxt", CROSS }, { "triTxt", TRIANGLE }, { "tri", TRIANGLE }, { "LRtxt", LEFT, RIGHT }, { "UDtxt", UP, DOWN } };
/* PREV/NEXT: is the right word clicked? The box of the words is wider than they are. */
bool second_word(Film& m, const std::string& clip, float x, float y)
{
    float a = x, b = x; while (a > 0 && m.hit(clip, a - 4, y)) a -= 4; while (b < 1280 && m.hit(clip, b + 4, y)) b += 4;
    double text = 0, box = 0; if (m.get(clip + ".DynText.textWidth", &text) != 3 || m.get(clip + ".DynText._width", &box) != 3 || text <= 0 || box <= text) text = box = 1;
    return x > a + (b - a) * (float)(text / box) / 2;
}
int word_at(Film& m, const char* page, bool room, float x, float y)
{
    if (y < 600) return 0; const std::string line = std::string(page) + ".legend."; const Word* w = room ? k_room_words : k_games_words; const size_t n = room ? std::size(k_room_words) : std::size(k_games_words);
    for (const float before : { 0.0f, 22.0f }) for (size_t i = 0; i < n; i++) {      /* the sign stands before the word's box */
        const std::string clip = line + w[i].clip; if (!m.hit(clip, x + before, y) || !m.shown(clip)) continue; std::string says; if (!clip.compare(clip.size() - 3, 3, "Txt") && m.get(clip + ".DynText.text", nullptr, &says) == 4 && says.empty()) continue;
        return !w[i].second || before > 0 || !second_word(m, clip, x, y) ? w[i].button : w[i].second; }
    return 0;
}
/* The names of the rows' clips; the row whose middle is nearest, as in row_at. */
int clip_at(Film& m, const std::vector<std::string>& clips, float x, float y)
{
    std::vector<int> at; for (size_t i = 0; i < clips.size(); i++) if (!clips[i].empty() && m.hit(clips[i], x, y) && m.shown(clips[i])) at.push_back((int)i);
    for (float d = 3; at.size() > 1 && d < 120; d += 3) { std::vector<int> in; for (const int i : at) if (m.hit(clips[i], x, y - d) && m.hit(clips[i], x, y + d)) in.push_back(i); if (in.empty()) break; at = in; }
    return at.empty() ? -1 : at[0];
}
/* A click on another tab while the game is inside of one: first the button that leaves it, then, when the form has gone, that tab. */
struct { uint32_t page; int tab; ULONGLONG since, out; } s_want;
void go_on(ppu_context* ctx, uint32_t page, bool room)      /* once a frame */
{
    if (!s_want.page) return; const uint32_t tabs = vm_read32(page + (room ? R_TABS : G_TABS)); const ULONGLONG t = GetTickCount64(); if (s_want.page != page || !there(tabs) || t - s_want.since > 4000) { s_want.page = 0; return; }
    if (vm_read8(tabs + T_IN)) { s_want.out = 0; if (t - s_want.since > 1500) { Frame f(ctx); f.call(TAB_IN, tabs, 0); } return; }
    if (!s_want.out) s_want.out = t; if (t - s_want.out < 300) return;
    { Frame f(ctx); f.call(TAB_TO, tabs, (uint32_t)s_want.tab); moved_sound(f); } if (!room || s_want.tab != START_TAB) tm_pointer_press(CROSS, false); s_want.page = 0;
}
void tabs_mouse(ppu_context* ctx, uint32_t page, bool room, const TmDid& d)
{
    static const bool log = getenv("TM_POINTER_LOG") != nullptr; const char* const name = room ? "_gameRoom" : "_lanLobby"; const std::string P = name; const bool click = d.what == TmDid::LEFT;
    Film m(ctx, page); Frame& f = m.f; const uint32_t tabs = vm_read32(page + (room ? R_TABS : G_TABS)); if (!m.film || !there(tabs)) return; const uint32_t list = vm_read32(tabs + T_LIST), table = vm_read32(tabs + T_TABLE); if (!there(list) || !there(table)) return;
    const int n = std::min<int>(vm_read8(list + LIST_COUNT), 8); int now = (int8_t)vm_read8(tabs + T_NOW), tab = -1, row = -1, b = 0; const bool was = vm_read8(tabs + T_IN) != 0, opening = room && !vm_read32(ROOM_STEP); const char* why = "";
    const auto off = [&](int i) { return (f.call(IS, vm_read32(table + 12u * (uint32_t)i + 4u), 4) & 1u) != 0; };
    const auto enter = [&] { if (!vm_read8(tabs + T_IN)) f.call(TAB_IN, tabs, 1); };
    const auto choose_row = [&](uint32_t l, int i) { enter(); if (vm_read8(l + LIST_PLACE) != i && (f.call(CHOOSE, l, (uint32_t)i) & 0xFFu)) moved_sound(f); };
    if (!m.shown(P)) return;
    if (d.what == TmDid::RIGHT) { if (!room && was) f.call(TAB_IN, tabs, 0); b = CIRCLE; }      /* the arrow went into the list by itself: one click leads out of the page */
    else if (d.what == TmDid::WHEEL) { if (!room && now == 0 && vm_read32(GAME_COUNT) && !was) enter(); if (vm_read8(tabs + T_IN)) b = d.notches > 0 ? UP : DOWN; else why = "nothing to turn"; }
    else {
        if (click && d.y < 200) for (int i = n - 1; i >= 0; i--) {      /* from the right: the box of a word in the lobby reaches into the next tab */
            const std::string clip = P + ".btn" + std::to_string(i); if (!m.hit(room ? clip + ".tabBG" : clip, d.x, d.y) || !m.shown(clip)) continue; if (off(i)) why = "this tab is off"; else tab = i; break; }
        if (tab >= 0) {
            if (tab == now) { if (!was) b = CROSS; else if (room && !opening && now != QUIT_TAB) b = CROSS; }
            else if (opening && tab != QUIT_TAB && tab != SETTINGS_TAB) why = "the room is not open yet";
            else if (was && room) { s_want = { page, tab, GetTickCount64(), 0 }; b = !opening && (now == VEHICLE_TAB || (now == SETTINGS_TAB && (f.call(HOST) & 0xFFu))) ? CROSS : CIRCLE; }      /* what was changed in the settings or at the car counts, as with ACCEPT */
            else { if (was) f.call(TAB_IN, tabs, 0); f.call(TAB_TO, tabs, (uint32_t)tab); moved_sound(f); if (!room || tab != START_TAB) b = CROSS; }      /* START begins the match: the first click only shows who is there */
        } else if (click && (b = word_at(m, name, room, d.x, d.y)) != 0) {}
        else if (!room) {
            if (now == 0 && vm_read32(GAME_COUNT) && !vm_read8(page + G_BUSY)) {
                std::vector<std::string> clips; for (uint32_t i = 0; i < 8 && i < vm_read32(GAME_COUNT); i++) clips.push_back(P + ".gameInfo.gamebar" + std::to_string(i));
                if (d.y > 140 && d.y < 660) row = clip_at(m, clips, d.x, d.y); const uint32_t l = vm_read32(page + G_LIST); if (row >= 0 && there(l)) { choose_row(l, row); if (click) b = CROSS; } }
            else if (click && m.hit(P + ".info", d.x, d.y)) b = now == 0 && was ? TRIANGLE : now == 2 ? 0 : CROSS;      /* "Select to enable list refresh", "Press X to create a game room", and in the empty list its REFRESH */
        } else if (now == SETTINGS_TAB) {
            const uint32_t kind = vm_read32(page + R_KIND), l = kind < 3 ? vm_read32(page + R_SETTINGS + 4 * kind) : 0; std::string pane; for (uint32_t i = 0; i < 31; i++) { const char c = (char)vm_read8(page + R_PANE + i); if (!c) break; pane += c; }
            if (!there(l) || pane.empty()) why = "no settings";
            else if (!(f.call(HOST) & 0xFFu)) why = "the host's settings";
            else if (vm_read32(ROOM_STEP) >= 3) why = "the match begins";
            else {
                std::vector<std::string> clips; for (uint32_t i = 0; i < vm_read8(l + LIST_COUNT) && i < 64; i++) { const uint32_t r = vm_read32(vm_read32(l + LIST_ROWS) + 4 * i); clips.push_back(!there(r) || (vm_read16(r + 2) & 4u) ? "" : pane + ".line" + std::to_string(i)); }
                if (d.y > 170 && d.y < 650) row = clip_at(m, clips, d.x, d.y);
                if (row >= 0) { choose_row(l, row); if (click) { b = opening && row < 2 ? CROSS : d.x >= 325 && d.x < 505 ? LEFT : RIGHT; } }      /* the value stands between its arrows at 337 and 670 (ui.gfx); its own box begins further to the right */
                else if (click && !was && m.hit(P + ".info", d.x, d.y)) b = CROSS; }
        } else if (now == VEHICLE_TAB && was && click && d.y > 590 && d.y < 628 && d.x > 450 && d.x < 745) b = d.x < 598 ? 0x0100 : 0x0200;      /* [1] the design [2]: L2, R2 */
        else if (now == VEHICLE_TAB) {
            const uint32_t l = vm_read32(page + R_CAR_ROWS); static const char* const k[] = { "carname_art", "sidearm_names", "faction_names" };
            if (!was) { if (click && d.y > 180 && d.y < 640) b = CROSS; }
            else if (there(l)) { std::vector<std::string> clips; for (uint32_t i = 0; i < 3 && i < vm_read8(l + LIST_COUNT); i++) clips.push_back(std::string("_pane_carsel.") + k[i]);
                row = clip_at(m, clips, d.x, d.y); if (row >= 0) { choose_row(l, row); if (click) b = side(m, clips[(size_t)row], d.x, d.y); } }
        } else if (now == QUIT_TAB) {
            const uint32_t l = vm_read32(page + R_QUIT); row = clip_at(m, { "_pane_quit.noBtn", "_pane_quit.yesBtn" }, d.x, d.y); if (row >= 0 && there(l)) { choose_row(l, row); if (click) b = CROSS; } }
    }
    if (b) tm_pointer_press((uint16_t)b, b == LEFT || b == RIGHT);
    static int s_row; const bool other = row >= 0 && row != s_row; s_row = row;
    if (log && (d.what != TmDid::MOVED || other)) { fprintf(stderr, "[pointer] %s %.0f,%.0f%s: tab %d (was %d of %d%s, now %d%s), row %d, button 0x%04X%s%s\n", name, d.x, d.y, click ? " click" : "", tab, now, n, was ? ", in it" : "", (int8_t)vm_read8(tabs + T_NOW), vm_read8(tabs + T_IN) ? ", in it" : "", row, b, *why ? ", " : "", why); fflush(stderr); }
}
}   // namespace

namespace {
/* VOICE CHAT and the like: a line of words at the lower edge of a box, each with the sign of its button. 0: there is no such line, or no sign before that word. */
int sign_at(uint32_t bar, float x, float y)
{
    if (!there(bar) || vm_read8(bar) != 0x1D) return 0; const float wide = (float)vm_read32(bar + 0x4D0), all = (float)vm_read32(bar + 0x4CC), top = (float)vm_read16(bar + 0x4DA); const uint32_t n = vm_read32(bar + 0x488);
    if (y < top || y > top + (float)vm_read16(bar + 0x4DE) || wide <= 0 || all <= 0 || !n || all > 500) return 0;
    const float from_x = (float)vm_read16(bar + 0x4D8), room = (float)vm_read16(bar + 0x4DC), in = (float)vm_read16(bar + 0x4F0); if (x < from_x || x > from_x + room) return 0;
    float along = x - from_x - in - (room - in - (float)vm_read16(bar + 0x4F2) - wide) / 2; if (wide > room) along = std::fmod(x - from_x + (float)vm_read32(bar + 0x4E4) / 4, wide);      /* too long for the box: it runs through it from right to left, +4E4: how far, in quarters */
    const float at = along / wide * all; if (at < -1 || at > all + 1) return 0;
    for (int k = std::min((int)at, (int)all - 1); k >= 0; k--) {      /* the sign before that place: several words can be one piece of text */
        const uint16_t c = vm_read16(bar + 8 + 2 * (uint32_t)k); if (!c || c >= 0x20) continue; return c == 0x0E ? CROSS : c == 0x0F ? CIRCLE : c == 0x17 ? 0x0100 /* L2 */ : c == 0x19 ? 0x0200 /* R2 */ : 0; }
    return 0;
}
}   // namespace
/* A page that is none of these (the list of games, a room, a box): the right button is BACK, a click on the words at the bottom is their button. From tm_lobby.cpp, once a frame. */
void tm_menu_pointer_out(ppu_context* ctx, uint32_t page)
{
    static const bool off = [] { const char* e = getenv("TM_MENU_POINTER"); return e && e[0] == '0'; }();
    if (off || vm_read8(page + PAGE_LEAVES)) return; const uint32_t cls = vm_read32(page); for (const Page& p : k_pages) if (p.cls == cls) return;
    if (cls == GAMES || cls == ROOM) go_on(ctx, page, cls == ROOM);
    TmDid d; while (tm_pointer_menu(&d)) {
        if (cls == GAMES || cls == ROOM) { if (!s_want.page) tabs_mouse(ctx, page, cls == ROOM, d); continue; }
        int b = d.what == TmDid::RIGHT ? CIRCLE : 0;
        if (d.what == TmDid::LEFT) { Film m(ctx, page); if (m.film && !m.page.empty() && m.shown(m.page)) b = button_of_words(m, d.x, d.y); if (!b && !m.film) b = sign_at(vm_read32(page + 0xA0), d.x, d.y); }
        else if (d.what == TmDid::WHEEL && there(vm_read32(page + 0xA0)) && vm_read8(vm_read32(page + 0xA0)) == 0x1D) b = d.notches > 0 ? UP : DOWN;
        static const bool log = getenv("TM_POINTER_LOG") != nullptr; if (log && d.what != TmDid::MOVED) { fprintf(stderr, "[pointer] page %08X class %08X %.0f,%.0f: button 0x%04X, line %08X %02X\n", page, cls, d.x, d.y, b, vm_read32(page + 0xA0), there(vm_read32(page + 0xA0)) ? vm_read8(vm_read32(page + 0xA0)) : 0); fflush(stderr); }
        if (b) tm_pointer_press((uint16_t)b, false); }
}

namespace {
/* The pages that ask. TABS: list, box unused. ROWS: where the page has its list and the box around it. BOX: where it has the line with its answers, and the two bytes that say which it takes (0: always). */
struct Asks { uint32_t cls; const char* name; enum { TABS, ROWS, BOX } kind; uint16_t a, b, c; };
constexpr Asks k_asks[] = {
    { 0x00D06610, "exit game?", Asks::TABS },              { 0x00D06690, "restart game?", Asks::TABS }, { 0x00D08D38, "exit game? (story)", Asks::TABS }, { 0x00D08DB8, "restart game? (story)", Asks::TABS },
    { 0x00D06590, "exit game? (online)", Asks::ROWS, 0x8C, 0x84 }, { 0x00D04DC0, "delete game?", Asks::ROWS, 0x9C, 0x98 },
    { 0x00D084D0, "box", Asks::BOX, 0xA0, 0x99, 0x9A },    { 0x00D06508, "box (in a match)", Asks::BOX, 0xA0, 0x99, 0x9A }, { 0x00D08668, "box (waits)", Asks::BOX, 0xA0, 0x99, 0x9A }, { 0x00D086F0, "box (waits)", Asks::BOX, 0xA0, 0x99, 0x9A },
    { 0x00D061A0, "kick player", Asks::BOX, 0xA0, 0x99, 0x9A },
    { 0x00D08558, "box (list)", Asks::BOX, 0xA0, 0x99, 0x9A }, { 0x00D085E0, "box (three answers)", Asks::BOX, 0xB8, 0xA1, 0xA2 }, { 0x00D091C0, "game info", Asks::BOX, 0xBC, 0, 0 }, { 0x00D06910, "change vehicle", Asks::BOX, 0x120, 0, 0 },
};
struct { uint32_t page; ULONGLONG since, seen; const char* why; } s_asked;      /* the page on top that was talked about last */
void asked(uint32_t page, uint32_t cls, const char* name, const char* why)      /* one line when it comes up, one more for each reason why the mouse does nothing on it */
{
    const ULONGLONG t = GetTickCount64(); const bool first = page != s_asked.page || t - s_asked.seen > 500; s_asked.seen = t; if (first) { s_asked.page = page; s_asked.since = t; s_asked.why = nullptr; } else if (why == s_asked.why) return;
    if (why || first) { fprintf(stderr, "[pointer] question up: %s, page %08X class %08X: %s\n", name, page, cls, why ? why : "takes the mouse"); fflush(stderr); }
    s_asked.why = why;
}
bool off() { static const bool v = [] { const char *e = getenv("TM_PAUSE_POINTER"), *m = getenv("TM_MENU_POINTER"); return (e && e[0] == '0') || (m && m[0] == '0'); }(); return v; }
}   // namespace

extern "C" void rsx_live_draw_small_picture_not(void);
void tm_pause_pointer(ppu_context* ctx)      /* (page), before the title's own function of a picture; the registers stay */
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; if (!there(page)) return;
    s_book = vm_read32(page + 0x0C); s_open = page; s_drawn = GetTickCount64(); rsx_live_draw_small_picture_not();      /* one that was asked for a moment ago would show the menu */
    if (off()) return; static uint32_t said; const bool mine = uppermost(ctx, page);
    if (!mine && said != page) { fprintf(stderr, "[pointer] pause menu %08X is another player's, or another page lies over it: not for the mouse\n", page); fflush(stderr); } said = mine ? 0 : page;
    if (mine) { const uint32_t tabs = vm_read32(page + P_TABS); TmDid d; if (there(tabs)) while (tm_pointer_menu(&d)) pause_mouse(ctx, page, tabs, d); }
}
/* Every page on top asks once a frame for its buttons (5DD434; the hook is tm_lobby.cpp's), in the menus and in a match, also while the match stands still. The players' update (D9AD0), where the questions
 * were looked for before, is not called then (154618: only while 17DFD98 and 17DFD9A are 0): no question of a match at home was ever seen there. true: the page is a question, nobody else looks for the mouse on it. */
bool tm_question_pointer(ppu_context* ctx, uint32_t page)
{
    if (off() || !there(page)) return false; const uint32_t cls = vm_read32(page); const Asks* q = nullptr; for (const Asks& a : k_asks) if (a.cls == cls) q = &a;
    if (!q) {      /* in a match one line for each page nobody knows: the next question that does nothing is found by it */
        static uint32_t others[4], n; bool other = true; for (const uint32_t o : others) other &= o != page;      /* split screen has one for each player */
        if (other && vm_read32(0x00F3EB44u) && cls != 0x00D06790u && cls != 0x00D06810u && cls != 0x00D08E38u) { others[n++ % 4] = page; fprintf(stderr, "[pointer] page %08X class %08X lies on top: no question, no mouse on it\n", page, cls); fflush(stderr); }
        return false; }
    s_drag.slider = 0; const char* why = nullptr; const uint32_t o = vm_read32(cls + 0x50), a = vm_read32(page + q->a), box = q->kind == Asks::ROWS ? vm_read32(page + q->b) : 0; bool yes = true, no = true;
    { Frame f(ctx); if (!there(o)) why = "nobody owns it"; else if (!mine(f.call(vm_read32(o), page))) why = "it is another player's, the mouse is the first one's"; }
    if (why) ;
    else if (q->kind == Asks::TABS) { const uint32_t t = vm_read32(page + 0xA8); if (!there(t) || vm_read8(t) != 0x1A || !there(vm_read32(t + T_LIST)) || !there(vm_read32(t + T_TABLE)) || vm_read8(vm_read32(t + T_LIST) + LIST_COUNT) != 2) why = "its YES and NO are not where they were expected"; }
    else if (q->kind == Asks::ROWS) { if (!there(a) || vm_read32(a) != LIST || !there(box) || !there(vm_read32(a + LIST_ROWS)) || vm_read8(a + LIST_COUNT) != 2) why = "its two rows are not where they were expected"; }
    else if (!there(a) || vm_read8(a) != 0x1D) why = "the line with its answers is not where it was expected";
    else { yes = !q->b || vm_read8(page + q->b); no = !q->c || vm_read8(page + q->c); if (!yes && !no) why = "it takes no answer now"; }
    if (!why && tm_pointer_ours()) why = "a page of ours lies over it";
    if (!why && s_asked.page == page && GetTickCount64() - s_asked.since > 600 && cellPad_driving_hook && cellPad_driving_hook()) why = "the game counts as driving: keys and mouse belong to the car";
    asked(page, cls, q->name, why);
    TmDid d; while (tm_pointer_menu(&d)) if (!why) { if (q->kind == Asks::TABS) question_mouse(ctx, page, q->name, d); else if (q->kind == Asks::ROWS) rows_mouse(ctx, page, q->name, a, box, cls == 0x00D06590u, d); else box_mouse(ctx, page, q->name, a, yes, no, cls == 0x00D06910u, d); }
    return true;
}
bool tm_match_halted(void) { return vm_read8(HALTED) || vm_read8(HALTED + 2); }
static bool asks_on_top() { const uint32_t p = on_top(), c = there(p) ? vm_read32(p) : 0; for (const Asks& a : k_asks) if (a.cls == c) return c != 0x00D06910u; return false; }      /* EXIT GAME? of an online match and the boxes over the menu; not the page after a death (change vehicle), which has a place of its own in the picture */
bool tm_match_menu(void) { return tm_match_halted() || GetTickCount64() - s_drawn.load() < 300u || is_question(on_top()) || asks_on_top() || tm_pointer_ours(); }      /* a menu lies over the match, the title's or ours */

/* The story's; the ones of a match at home and online (00463038, 00467988) are tm_hud.cpp's, which calls this too. */
void func_004E1748_lifted(ppu_context* ctx);
void func_004E1748(ppu_context* ctx) { tm_pause_pointer(ctx); func_004E1748_lifted(ctx); }
