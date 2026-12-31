// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * What somebody who watches a match (tm_watch.cpp) sees over it: the leaderboard, who blew up whom, a plate with the player he follows, the keys, and over every car its name and health.
 * For everybody in the room, once, when the match begins: who watches.
 *
 * The title's thread reads the numbers (once a frame who has died and where the cars stand, twice a second the rest) and hands them to a thread of this file, which makes the pictures (tm_page_draw.h, how they look: tm_watch_look.h)
 * and gives them to the renderer: rsx_live_draw_layer. A picture is made anew only when something in it has changed; the head with the clock is a small one of its own.
 * Names over the cars and all bars of health are plain quads (rsx_tags.h) and cost no picture; the pictures have holes for them.
 * The map (tm_watch_map.h) is the title's own picture of the level, read from its memory once when he opens it; it lies under the quads, which are its marks and names. Closed it costs nothing.
 * Units are those of the pages, 1280 x 720; at the sides the pictures stand where the HUD of a player does.
 * TM_WATCH_TAG_AGE=n (testing): the names belong to the title's frame n before this one.
 */
#include "tm_watch.h"
#include "tm_watch_in.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "tm_newcars.h"
#include "tm_cage.h"
#include "tm_pointer.h"
#include "tm_watch_look.h"
#include "tm_watch_map.h"
#include "tm_pc_options.h"
#include "tm_test_env.h"
#include "tm_hud.h"
#include "../../ps3recomp/libs/video/rsx_live_draw.h"
#include "../../ps3recomp/libs/input/cellPad.h"
std::wstring tm_watch_key(const char* job); int tm_watch_button(const char* job);      /* tm_keys_page.cpp: what he has set */
using namespace tm_watch_in; using namespace tm_watch_look; using tm_watch_map::Quads; using tm_watch_map::bar; using tm_watch_map::Rect;

namespace {
using Clock = std::chrono::steady_clock;
constexpr uint32_t ROWS = 0x015FB624u, ROW = 0x54u, R_POINTS = 0x0Cu /* what decides the match */, R_KILLS = 0x10u, R_DEATHS = 0x12u, RULES = 0x016519D6u /* SCORING RULES: 0 DOG EAT DOG, 1 NET DOG, 2 CARNAGE, 3 NET CARNAGE */, LIMIT = 0x016519DCu, MINUTES = 0x016519DEu /* 0: no end */, PLAYED = 0x016519E8u,
    P_KILLER = 0x178u /* who blew him up last: the title's own record, sent to every PC */, FRAME = 0x0194B524u, VIEW = 0x01A41570u, SHAPE = 0x01A41580u /* the picture's height to its width */, CAM_RIGHT = 0x2E0u, CAM_FWD = 0x2F0u, CAM_UP = 0x300u, CAM_PLACE = 0x310u, CAM_LENS = 0x320u;
/* ---- what is shown ---- */
struct Map { int how = tm_watch_map::OFF; uint32_t number = 0 /* another one for each picture */; Rect cut; std::shared_ptr<const tm_watch_map::Source> from; bool operator==(const Map& o) const { return how == o.how && number == o.number && cut == o.cut; } };
struct All { bool view = false; Map map; Board board; Head head; std::vector<Line> feed; Plate plate; int keys = 0 /* 1; 2 the ones of the free camera */; std::wstring note; std::vector<std::pair<int, std::wstring>> names; bool operator==(const All&) const = default; };
struct Screen { uint32_t w = 0, h = 0; int further = 0, kind = 0; bool operator==(const Screen&) const = default; float k() const { return std::min(h / 720.0f, w / 1280.0f); }
    float x(float u) const { return w * 0.5f + (u - 640) * k(); } float y(float u) const { return h * 0.5f + (u - 360) * k(); } float left() const { return std::max(0.0f, w * 0.5f - (640 + further) * k()); } float right() const { return std::min((float)w, w * 0.5f + (640 + further) * k()); } };
std::mutex s_mx; All s_all; HANDLE s_wake; bool s_runs;
/* the letters over the cars: which number they have, how wide each name is in units; cells of CELL_W x CELL_H units, two beside each other */
constexpr float LINES = (float)((PLACES + 1) / 2), CELL_W = 300, CELL_H = 30, NAME = 20; struct Letters { uint32_t number = 0; float k = 0; int cell[PLACES]; float wide[PLACES]; Letters() { std::fill_n(cell, PLACES, -1); std::fill_n(wide, PLACES, 0.0f); } }; Letters s_letters;
std::mutex s_screen_mx; Screen s_screen;      /* as the thread has seen it last */
std::atomic<uint32_t> s_map_up;      /* the map that lies under the marks now: its number * 4 and how; 0 none */

/* ---- the thread that makes the pictures ---- */
constexpr float SIDE = 16;      /* from the edge of the picture */
void away(int layer) { rsx_live_draw_layer(layer, nullptr, 0, 0, 0, 0); }
/* w x h units; x, y: its upper left corner in the window's pixels */
void picture(int layer, const Screen& s, float w, float h, float x, float y, const std::function<void(Pen&)>& paint)
{
    const float k = s.k(); const uint32_t pw = (uint32_t)std::ceil(w * k), ph = (uint32_t)std::ceil(h * k); if (!pw || !ph) { away(layer); return; }
    if (!tm_paint(pw, ph, [&](Pen& p) { p.k = k; p.ox = p.oy = 0; p.page(); paint(p); }, [&](const void* px) { rsx_live_draw_layer(layer, px, pw, ph, (int)std::lround(x), (int)std::lround(y)); })) away(layer);
}
void draw_board(const Board& b, const Screen& s) { if (!b.on || b.men.empty()) { away(RSX_LAYER_BOARD); return; } picture(RSX_LAYER_BOARD, s, B_W + 6, rows(b).h + 4, s.left() + SIDE * s.k(), s.y(B_Y), [&](Pen& p) { board(p, b); }); }
void draw_head(const Head& h, const Screen& s) { if (!h.on) { away(RSX_LAYER_CLOCK); return; } picture(RSX_LAYER_CLOCK, s, H_W, H_H, s.x(640 - H_W / 2), s.y(H_Y), [&](Pen& p) { head(p, h); }); }
void draw_feed(const std::vector<Line>& l, const Screen& s) { if (l.empty()) { away(RSX_LAYER_FEED); return; } picture(RSX_LAYER_FEED, s, K_W, K_ROW * (float)l.size() + 2, s.right() - (SIDE + K_W) * s.k(), s.y(K_Y), [&](Pen& p) { feed(p, l); }); }
void draw_plate(const Plate& f, const Screen& s) { if (!f.on) { away(RSX_LAYER_FOLLOW); return; } picture(RSX_LAYER_FOLLOW, s, F_W, F_H + F_OVER, s.x(F_X), s.y(F_Y - F_OVER), [&](Pen& p) { plate(p, f); }); }
/* Where the map's picture begins, in the window's pixels; its layer begins a torn frame farther out, on a whole pixel. */
struct Spot { float x, y, w, h; int layer_x, layer_y; };      /* w, h in units */
Spot spot(const Map& m, const Screen& s) { const Rect z = tm_watch_map::size_of(m.cut, m.how); const float k = s.k(), rim = tm_watch_map::RIM * k, x = m.how == tm_watch_map::BIG ? s.x(tm_watch_map::BIG_X - z.w() / 2) : s.right() - (SIDE + z.w()) * k, y = m.how == tm_watch_map::BIG ? s.y(tm_watch_map::BIG_Y) : s.y(720 - tm_watch_map::SMALL_UNDER - z.h());
    Spot o{ 0, 0, z.w(), z.h(), (int)std::lround(x - rim), (int)std::lround(y - rim) }; o.x = o.layer_x + rim; o.y = o.layer_y + rim; return o; }
void draw_map(const Map& m, const Screen& s)
{
    if (m.how == tm_watch_map::OFF) { s_map_up = 0; away(RSX_LAYER_MAP); return; } const auto t0 = Clock::now(); const Spot o = spot(m, s); const float k = s.k(); const int w = (int)std::lround(o.w * k), h = (int)std::lround(o.h * k); const std::vector<uint32_t> px = tm_watch_map::picture_of(m.from ? *m.from : tm_watch_map::Source{}, m.cut, w, h);
    picture(RSX_LAYER_MAP, s, o.w + 2 * tm_watch_map::RIM, o.h + 2 * tm_watch_map::RIM, (float)o.layer_x, (float)o.layer_y, [&](Pen& p) { tm_watch_map::map(p, px, w, h, o.w, o.h, m.how == tm_watch_map::SMALL); }); s_map_up = m.number * 4 + (uint32_t)m.how;
    static int said; if (said++ < 12) { fprintf(stderr, "[watch] map: %d x %d pixels made in %.0f ms\n", w, h, std::chrono::duration<double, std::milli>(Clock::now() - t0).count()); fflush(stderr); }
}
/* The keys, over the plate (with the large map: at the bottom), in what is free between the leaderboard and the small map: those two are never covered. Or, for everybody, who watches: at the top. */
void draw_hint(const All& a, const Screen& s)
{
    const int which = a.keys; const std::wstring& words = a.note; const bool low = a.map.how == tm_watch_map::BIG; const float k = s.k();
    if (which) { const float from = low || !a.board.on ? s.left() + SIDE * k : s.left() + (SIDE + B_W + 14) * k, to = a.map.how == tm_watch_map::SMALL ? spot(a.map, s).x - (tm_watch_map::RIM + 8) * k : s.right() - SIDE * k, w = (to - from) / k;
        picture(RSX_LAYER_WATCH_HINT, s, w, W_MOST, from, s.y((low ? 720 - 14 : F_Y - F_OVER - 4) - W_MOST), [&](Pen& p) { static const Own own = { tm_watch_key, tm_watch_button }; keys(p, key_lines(s.kind, which == 2, &own), w, (s.x(640) - from) / k); }); }
    else if (words.empty()) away(RSX_LAYER_WATCH_HINT); else picture(RSX_LAYER_WATCH_HINT, s, N_W, N_H, s.x(640 - N_W / 2), s.y(150), [&](Pen& p) { note(p, words); });
}
bool letters(const std::vector<std::pair<int, std::wstring>>& names, const Screen& s)      /* all names in one picture; false: no memory */
{
    static uint32_t number; Letters l; l.k = s.k(); if (names.empty() || !(l.k > 0)) return true; const uint32_t w = (uint32_t)std::ceil(2 * CELL_W * l.k), h = (uint32_t)std::ceil(CELL_H * LINES * l.k) /* whole lines: with half a line more the lower names slip upwards and lose their heads */; std::vector<uint8_t> rg((size_t)w * h * 2);
    const bool painted = tm_paint(w, h, [&](Pen& p) { p.k = l.k; p.ox = p.oy = 0; p.page(); int c = 0;
        for (const auto& [place, name] : names) { if (c == (int)PLACES || place < 0 || place >= (int)PLACES) break; const std::wstring n = fit(p, name, NAME, BOLD, CELL_W - 12); l.cell[place] = c; l.wide[place] = p.width(n, NAME, BOLD); p.text(n, (float)(c & 1) * CELL_W + 6, ((float)(c >> 1) + 0.5f) * CELL_H, NAME, 0xFFFFFF, 1, 0, BOLD, true); c++; }
    }, [&](const void* px) { const uint8_t* q = (const uint8_t*)px; for (size_t i = 0; i < (size_t)w * h; i++) { rg[2 * i] = q[4 * i]; rg[2 * i + 1] = q[4 * i + 3]; } });
    if (!painted || !rsx_live_draw_tags_letters(rg.data(), w, h, l.number = ++number)) return false; std::lock_guard<std::mutex> lk(s_mx); s_letters = l; return true;
}
void work()
{
    All up; Screen was; std::vector<std::pair<int, std::wstring>> had; bool shown_something = false, slow = false; for (;;) {
        WaitForSingleObject(s_wake, shown_something ? 250 : INFINITE); All n; { std::lock_guard<std::mutex> lk(s_mx); n = s_all; }
        Screen s; rsx_live_draw_window_size(&s.w, &s.h); s.further = (int)std::lround(tm_hud_further()); s.kind = cellPad_prompt_kind(); if (tm_pc_options_is_open()) { n = {}; }      /* under our own page they wait */
        const bool whole = !(s == was) || slow; was = s; slow = false; { std::lock_guard<std::mutex> lk(s_screen_mx); s_screen = s; } if (!s.w || !s.h) continue;
        if (n.view) { rsx_live_draw_tags_open(); if (!(n.names == had) || whole || rsx_live_draw_tags_lost()) { if (letters(n.names, s)) had = n.names; else slow = true; } }
        if (whole || !(n.board == up.board)) draw_board(n.board, s); if (whole || !(n.head == up.head)) draw_head(n.head, s); if (whole || !(n.feed == up.feed)) draw_feed(n.feed, s); if (whole || !(n.plate == up.plate)) draw_plate(n.plate, s); if (whole || n.keys != up.keys || n.note != up.note || (n.keys && (n.map.how != up.map.how || !(n.map.cut == up.map.cut) || n.board.on != up.board.on))) draw_hint(n, s);
        if (whole || !(n.map == up.map)) draw_map(n.map, s);
        up = n; shown_something = n.view || !n.note.empty() || !(n == All()); }
}
void give(const All& a)      /* the title's thread, when something has changed */
{
    static All was; if (a == was) return; was = a; if (!s_runs) { s_runs = true; s_wake = CreateEventW(nullptr, FALSE, FALSE, nullptr); std::thread(work).detach(); }
    { std::lock_guard<std::mutex> lk(s_mx); s_all = a; } SetEvent(s_wake);
}

/* ---- the numbers: the title's thread ---- */
uint32_t row(uint32_t i) { return ROWS + ROW * i; }
bool plays(uint32_t i) { return seat((int)i) && vm_read32(player(i) + P_STATE) == 12u && !tm_watches(i); }      /* somebody who drives in this match, a bot too; also one who is out of it */
bool lost(uint32_t i) { return lost_all(i); }
int s_out_as[PLACES];      /* LAST MAN STANDING: the how many-th he was when he went out; 0: nobody here has seen it */
std::wstring name_of(uint32_t i) { std::wstring s; for (uint32_t k = 0; k < 24; k++) { const uint16_t c = vm_read16(player(i) + P_WIDE + 2 * k); if (!c) break; s += c < 0x20 ? L' ' : (wchar_t)c; } return s.empty() ? L"PLAYER " + std::to_wstring(i + 1) : s; }
std::wstring car_of(ppu_context* ctx, uint32_t i)
{
    static std::wstring known[128]; const uint32_t v = vehicle(i); const TmNewCar* const ours = v ? tm_newcar_of(v) : nullptr; const uint32_t t = ours ? ours->type : v ? vm_read32(v + V_TYPE) : 0; if (t < 900u || t >= 1028u) return L""; std::wstring& s = known[t - 900u];
    if (s.empty()) { Frame f(ctx); const uint32_t at = tm_text(f, "notrans", t + 100u); if (at >= 0x10000u) for (uint32_t k = 0; k < 40; k++) { const uint16_t c = vm_read16(at + 2 * k); if (!c) break; s += (wchar_t)c; } for (wchar_t& c : s) if (c >= L'a' && c <= L'z') c -= 32; if (s.empty() || s.find(L"CANNOT FIND") == 0) s = L" "; }
    return s == L" " ? L"" : s;
}
bool same(const std::wstring& a, const std::wstring& b) { return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](wchar_t x, wchar_t y) { return towupper(x) == towupper(y); }); }      /* a bot is called what its car is */
std::vector<Man> men(ppu_context* ctx)      /* the best first; who is out at the end */
{
    std::vector<Man> l; uint32_t order[PLACES]; int n = 0; for (uint32_t k = 0; k < PLACES; k++) { const int32_t at = (int32_t)vm_read32(ORDER + 4 * k); if (at < 0) break; if (at < (int)PLACES) order[n++] = (uint32_t)at; }
    const auto add = [&](uint32_t i) { for (const Man& m : l) if (m.place == (int)i) return; if (!plays(i)) return; Man m; m.place = (int)i; m.kills = vm_read16(row(i) + R_KILLS); m.deaths = vm_read16(row(i) + R_DEATHS); m.points = vm_read8(MODE) == 6u ? m.kills : (int32_t)vm_read32(row(i) + R_POINTS); m.side = (int)(vm_read32(player(i) + P_SIDE) & 1u); m.out = lost(i); m.name = name_of(i); m.car = car_of(ctx, i); if (same(m.name, m.car)) m.car.clear(); l.push_back(m); };
    for (int k = 0; k < n; k++) add(order[k]); for (uint32_t i = 0; i < PLACES; i++) add(i); std::stable_sort(l.begin(), l.end(), [](const Man& a, const Man& b) { if (a.out != b.out) return b.out; const auto as = [](const Man& m) { return s_out_as[m.place] ? s_out_as[m.place] : 99; }; return a.out && as(a) < as(b); });      /* who went out last stands above who went out first, as the kill feed says it */ for (size_t k = 0; k < l.size(); k++) l[k].rank = (int)k + 1; return l;
}

/* Who blew up whom. The title says of every place who blew it up last, and counts its deaths; both are told to every PC, the one a moment before or after the other. */
constexpr int STAYS = 7;      /* seconds a line stays; the first two it is fresh */
struct Death { int place; int wait; int out = 0 /* LAST MAN STANDING: it was his last, and he is this one; said after who did it */; }; std::vector<Death> s_deaths; struct Shown { Line line; Clock::time_point until; }; std::vector<Shown> s_feed; int s_by[PLACES];
int side_of(uint32_t i) { return sides(vm_read8(MODE)) ? (int)(vm_read32(player(i) + P_SIDE) & 1u) : -1; }
void say(Line l) { s_feed.push_back({ std::move(l), Clock::now() + std::chrono::seconds(STAYS) }); if (s_feed.size() > 5) s_feed.erase(s_feed.begin()); }
void deaths(bool fresh)
{
    static uint16_t had[PLACES]; static bool was_out[PLACES]; static bool there[PLACES]; static Clock::time_point quiet; const auto now = Clock::now(); if (fresh) { s_deaths.clear(); s_feed.clear(); std::fill_n(s_by, PLACES, -1); std::fill_n(s_out_as, PLACES, 0); std::fill_n(there, PLACES, false); quiet = now + std::chrono::seconds(vm_f32(PLAYED) > 20 ? 15 : 0); }
    int left = 0; for (uint32_t i = 0; i < PLACES; i++) left += plays(i) && !lost(i);
    for (uint32_t i = 0; i < PLACES; i++) {
        const bool here = plays(i); const uint16_t d = vm_read16(row(i) + R_DEATHS); const bool o = here && lost(i);
        if (here && there[i] && now >= quiet) { if (d == (uint16_t)(had[i] + 1u)) s_deaths.push_back({ (int)i, 0 }); if (o && !was_out[i]) { s_out_as[i] = left + 1; bool waits = false; for (Death& e : s_deaths) if (e.place == (int)i) { e.out = left + 1; waits = true; } if (!waits) say({ L"", name_of(i), left + 1, -1, side_of(i) }); } }
        had[i] = d; was_out[i] = o; there[i] = here; }
    for (size_t k = 0; k < s_deaths.size();) { Death& d = s_deaths[k]; const int by = (int8_t)vm_read8(player((uint32_t)d.place) + P_KILLER); const bool one = by >= 0 && by < (int)PLACES && by != d.place && plays((uint32_t)by);
        if (!one && d.wait++ < 30) { k++; continue; } s_by[d.place] = one ? by : -1; say({ one ? name_of((uint32_t)by) : L"", name_of((uint32_t)d.place), 0, one ? side_of((uint32_t)by) : -1, side_of((uint32_t)d.place) }); if (d.out) say({ L"", name_of((uint32_t)d.place), d.out, -1, side_of((uint32_t)d.place) }); s_deaths.erase(s_deaths.begin() + (ptrdiff_t)k); }
    std::erase_if(s_feed, [&](const Shown& s) { return now >= s.until; });
}

/* ---- names and health over the cars ---- */
struct V3 { float x, y, z; }; V3 v3(uint32_t a) { return { vm_f32(a), vm_f32(a + 4), vm_f32(a + 8) }; } float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static_assert(PLACES * 16 + 8 + 5 /* the wall of ELECTRIC CAGE */ <= RSX_TAG_QUADS, "a name takes five quads and a row of the board two; on the map a car takes up to six more");
/* ---- the map ----
 * The title has the picture of the level in its HUD, also for one who only watches (HUD part 0xF0, the record of the picture at +0x58: 0x000A8EB0 draws the radar with it), and for each level where its edges lie in the world, in feet. */
constexpr uint32_t HUD_PICTURE = 0x00FBB020u + 0xF0u + 0x58u, EDGES = 0x00F3C638u /* x0 y0 x1 y1 of each level */, LEVEL_NUMBER = 0x0121B620u, LOCAL = 0xC0000000u /* the card's memory as the title sees it */;
struct World { float x0 = 0, y0 = 0, x1 = 0, y1 = 0; }; World s_world;
Map map_now(int how, bool fresh)      /* the title's thread; its picture is read the first time he opens it in a match, and when the title has another one */
{
    static Map m; static uint32_t level, record, offset; static int waits; if (fresh) { m = {}; level = 0; waits = 0; } if (how == tm_watch_map::OFF) return {};
    const uint32_t l = vm_read32(LEVEL), at = vm_read32(HUD_PICTURE), off = at >= 0x10000u && at < 0xC0000000u ? vm_read32(at + 20) : 0; if (!m.number || l != level || at != record || off != offset) {
        auto s = std::make_shared<tm_watch_map::Source>(); bool good = false; if (off || at) { const uint8_t f = vm_read8(at) & 0x9Fu; const int w = vm_read16(at + 8), h = vm_read16(at + 10); const size_t n = (size_t)w * h / (f == 0x86u ? 2 : 1); good = (f == 0x86u || f == 0x88u) && w == h && (w == 256 || w == 512) && !vm_read8(at + 14) && off < 0x10000000u - n;
            if (good) { s->w = w; s->h = h; s->dxt5 = f == 0x88u; s->raw.assign(vm_base + LOCAL + off, vm_base + LOCAL + off + n); s->number = tm_watch_map::number_of(s->raw.data(), n); } }
        if (!good && waits++ < 60) return {};      /* it is still loading */
        const uint32_t e = EDGES + 16u * std::min(vm_read32(LEVEL_NUMBER), 20u); s_world = { vm_f32(e), vm_f32(e + 4), vm_f32(e + 8), vm_f32(e + 12) }; level = l; record = at; offset = off; waits = 0; static uint32_t number; m.number = ++number; m.from = s;
        fprintf(stderr, "[watch] map: level %u, picture %016llX (%d, %s)%s, edges %.0f %.0f %.0f %.0f\n", vm_read32(LEVEL_NUMBER), (unsigned long long)s->number, s->w, s->dxt5 ? "DXT5" : "DXT1", good ? "" : ": there is none", s_world.x0, s_world.y0, s_world.x1, s_world.y1); fflush(stderr); }
    m.how = how; m.cut = tm_watch_map::cut_of(m.from->number, how); return m;
}
struct Lies { bool known = false, down = false; float x = 0, y = 0, z = 0, turn = 0; Clock::time_point since; }; Lies s_lies[PLACES];      /* where each one was seen last; down: he is not there now */
void map_marks(Quads& q, const Map& m, const Letters& l, const Screen& s, int whom)
{
    using namespace tm_watch_map; if (m.how == OFF || s_map_up != m.number * 4 + (uint32_t)m.how) return; const Spot o = spot(m, s); const float k = s.k(); static Labels labels; static uint32_t was; static Clock::time_point last; const auto now = Clock::now(); const float step = std::chrono::duration<float>(now - last).count(); last = now; const uint32_t is = m.number * 4 + (uint32_t)m.how; if (was != is || step > 0.5f) { was = is; labels = {}; }
    const float wide = s_world.x1 - s_world.x0, tall = s_world.y1 - s_world.y0; if (!(std::fabs(wide) > 1) || !(std::fabs(tall) > 1)) return; const auto put = [&](float X, float Y, float& x, float& y) { x = ((X - s_world.x0) / wide * 512 - m.cut.x0) / m.cut.w() * o.w; y = ((Y - s_world.y0) / tall * 512 - m.cut.y0) / m.cut.h() * o.h /* the picture's upper edge is y0: the world's y runs DOWN on it (level 11 against its road, 2026-12-29) */; const bool in = x > 6 && y > 6 && x < o.w - 6 && y < o.h - 6; x = std::clamp(x, 6.0f, o.w - 6); y = std::clamp(y, 6.0f, o.h - 6); return in; };
    if (float b[4]; tm_cage_zone(b, nullptr) >= 0) {      /* ELECTRIC CAGE: the wall that stands now, as far as the picture shows it */
        const float x0 = ((b[0] - s_world.x0) / wide * 512 - m.cut.x0) / m.cut.w() * o.w, x1 = ((b[1] - s_world.x0) / wide * 512 - m.cut.x0) / m.cut.w() * o.w, y0 = ((b[2] - s_world.y0) / tall * 512 - m.cut.y0) / m.cut.h() * o.h, y1 = ((b[3] - s_world.y0) / tall * 512 - m.cut.y0) / m.cut.h() * o.h;
        const float l = std::min(x0, x1), r = std::max(x0, x1), t = std::min(y0, y1), u = std::max(y0, y1), cl = std::clamp(l, 0.0f, o.w), cr = std::clamp(r, 0.0f, o.w), ct = std::clamp(t, 0.0f, o.h), cu = std::clamp(u, 0.0f, o.h), w = m.how == BIG ? 3.0f : 2.0f; constexpr uint32_t WALL = 0x4FD0FF;
        if (cr > cl && cu > ct) { const auto part = [&](float ax, float ay, float bx, float by, float alpha) { q.box(o.x + ax * k, o.y + ay * k, o.x + bx * k, o.y + by * k, WALL, alpha); }; part(cl, ct, cr, cu, 0.13f);
            if (l >= 0) part(cl, ct, std::min(cl + w, cr), cu, 1); if (r <= o.w) part(std::max(cr - w, cl), ct, cr, cu, 1); if (t >= 0) part(cl, ct, cr, std::min(ct + w, cu), 1); if (u <= o.h) part(cl, std::max(cu - w, ct), cr, cu, 1); } }
    Dot d[PLACES]; int n = 0; for (uint32_t i = 0; i < PLACES; i++) { const Lies& at = s_lies[i]; if (!at.known || !plays(i) || l.cell[i] < 0) continue; const double gone = at.down ? std::chrono::duration<double>(now - at.since).count() : 0; const bool out = lost(i); if (at.down && !out && gone > 9) continue;
        Dot c; c.place = (int)i; put(at.x, at.y, c.x, c.y); c.turn = at.turn; c.wreck = at.down; c.named = m.how == BIG && (!at.down || gone < 5); c.side = side_of(i); c.followed = (int)i == whom && !at.down; c.wide = l.wide[i]; c.health = at.down ? 0 : health(vehicle(i)); if (whom >= 0 && whom < (int)PLACES && (int)i != whom && s_lies[whom].known) c.storey = at.z - s_lies[whom].z > 40 ? 1 : at.z - s_lies[whom].z < -40 ? -1 : 0; d[n++] = c; }
    if (m.how == BIG) lay_out(labels, d, n, o.w, o.h, step); const float beat = 0.5f + 0.5f * std::sin(std::chrono::duration<float>(now.time_since_epoch() % std::chrono::seconds(600)).count() * 5);
    if (way() == FREE) if (const uint32_t cam = vm_read32(VIEW)) { float x, y; put(vm_f32(cam + CAM_PLACE), vm_f32(cam + CAM_PLACE + 4), x, y); q.ring(o.x + x * k, o.y + y * k, 13 * k, 2.4f * k, 0xE8C27A, 1); q.arrow(o.x + x * k, o.y + y * k, 9 * k, std::atan2(vm_f32(cam + CAM_FWD), -vm_f32(cam + CAM_FWD + 4)), 0xE8C27A, 1, 1.5f * k); }      /* the free camera itself */
    marks(q, labels, d, n, o.x, o.y, k, m.how, beat, [&](int place, float x, float y, float z, uint32_t c) { const uint32_t e = (uint32_t)l.cell[place]; const float cw = l.wide[place] + 12, u0 = (float)(e & 1) * 0.5f, v0 = (float)(e >> 1) / LINES; q.letters(x - cw / 2 * z, y - CELL_H / 2 * z, x + cw / 2 * z, y + CELL_H / 2 * z, u0, v0, u0 + cw / (2 * CELL_W), v0 + 1.0f / LINES, c, 1); });
}
void where_they_are(bool fresh)      /* once a frame of a match he watches, so that a map opened later knows who lies where */
{
    const auto now = Clock::now(); if (fresh) std::fill_n(s_lies, PLACES, Lies{}); for (uint32_t i = 0; i < PLACES; i++) { Lies& at = s_lies[i]; const uint32_t v = plays(i) && !lost(i) && on_map(i) ? vehicle(i) : 0, node = v && vm_f32(v + V_HEALTH) > 0 ? vm_read32(v + V_NODE) : 0;
        if (node >= 0x10000u && node < 0xC0000000u) { const V3 p = v3(node + 0x40u), f = v3(node + 0x20u); at.known = true; at.down = false; at.x = p.x; at.y = p.y; at.z = p.z; if (f.x * f.x + f.y * f.y > 0.02f) at.turn = std::atan2(f.x, -f.y) /* 0 is up on the map: against y */; } else if (at.known && !at.down) { at.down = true; at.since = now; } }
}
void tags(bool view, unsigned show, int whom, const Board& whole, const Map& map)
{
    static const int age = tm_test_env("TM_WATCH_TAG_AGE") ? atoi(tm_test_env("TM_WATCH_TAG_AGE")) : 0; const uint32_t frame = vm_read32(FRAME) - (uint32_t)age; static bool had; if (!view) { if (had) for (uint32_t k = 0; k < 9; k++) rsx_live_draw_tags(frame + k, nullptr, 0, 0); had = false; return; } had = true;
    static Quads q; q.n = 0; Screen s; { std::lock_guard<std::mutex> lk(s_screen_mx); s = s_screen; } static Letters l; { std::lock_guard<std::mutex> lk(s_mx); if (l.number != s_letters.number) l = s_letters; } const float k = s.k(); if (!s.w || !l.number || tm_pc_options_is_open()) { rsx_live_draw_tags(frame, nullptr, 0, 0); return; }
    if (show & SHOW_NAMES) if (const uint32_t cam = vm_read32(VIEW)) {
        const V3 right = v3(cam + CAM_RIGHT), fwd = v3(cam + CAM_FWD), up = v3(cam + CAM_UP), eye = v3(cam + CAM_PLACE); const float wide = vm_f32(cam + CAM_LENS), high = vm_f32(cam + CAM_LENS + 0xCu), shape = vm_f32(SHAPE);
        const float ph = shape > 0 ? std::min((float)s.h, s.w * shape) : (float)s.h, pw = shape > 0 ? ph / shape : (float)s.w;      /* the picture in the window; black beside it or above it */
        Tag t[PLACES]; int n = 0; TagBox at[PLACES];
        for (uint32_t i = 0; i < PLACES; i++) { if (tag_hidden((int)i) || !plays(i) || lost(i) || l.cell[i] < 0 || !on_map(i)) continue; const uint32_t v = vehicle(i), node = vm_read32(v + V_NODE); if (node < 0x10000u || !(vm_f32(v + V_HEALTH) > 0)) continue;
            V3 d = v3(node + 0x40u); d.x -= eye.x; d.y -= eye.y; d.z += 2 - eye.z; const float f0 = dot(d, fwd) * high, there = f0 > 0 ? tag_seen(dot(d, right) / f0 * wide, dot(d, up) / f0) : 0; if (!(there > 0)) continue;      /* his middle is not in the picture */
            d.z += 5; const float f = dot(d, fwd), deep = f * high, dist = std::sqrt(dot(d, d)); if (!(f >= 4) || !(deep > 0) || !(dist < 900)) continue;
            const float x = dot(d, right) / deep * wide, y = dot(d, up) / deep; if (!(std::fabs(x) < 1.2f && std::fabs(y) < 1.2f)) continue; const float size = dist <= 90 ? 1.1f : dist >= 400 ? 0.76f : 1.1f - 0.34f * (dist - 90) / 310;      /* never under 15 units */
            t[n++] = { i, dist, s.w * 0.5f + x * pw * 0.5f, s.h * 0.5f - y * ph * 0.5f, size, there * std::clamp((900 - dist) / 120, 0.0f, 1.0f), l.wide[i] }; }
        tags_stand(t, n, at, k);
        /* none shines through the leaderboard, the clock, the plate or the map */
        TagBox chart{ 0, 0, 0, 0 }; if (map.how != tm_watch_map::OFF) { const Spot o = spot(map, s); chart = { (float)o.layer_x, (float)o.layer_y, o.x + (o.w + tm_watch_map::RIM) * k, o.y + (o.h + tm_watch_map::RIM) * k }; }
        const auto over = [](const TagBox& a, float x0, float y0, float x1, float y1) { const float x = (a.x0 + a.x1) / 2; return x > x0 && x < x1 && a.y1 > y0 && a.y0 < y1; }; const float left = s.left() + SIDE * k;
        for (int i = n; i--;) { const Tag& g = t[i]; const TagBox& b = at[i]; if (!(g.a > 0)) continue; if (b.x1 > chart.x0 && b.x0 < chart.x1 && b.y1 > chart.y0 && b.y0 < chart.y1) continue; if (show & SHOW_BOARD && whole.on && (over(b, left, s.y(B_Y), left + B_W * k, s.y(B_Y + rows(whole).h)) || over(b, s.x(640 - 200), s.y(0), s.x(640 + 200), s.y(H_Y + 46)))) continue; if (show & SHOW_PLATE && whom >= 0 && over(b, s.x(F_X), s.y(F_Y), s.x(F_X + F_W), s.y(720))) continue; const float z = g.size * k, m = (b.x0 + b.x1) / 2; const uint32_t c = (uint32_t)l.cell[g.place]; const float cw = l.wide[g.place] + 12, u0 = (float)(c & 1) * 0.5f, v0 = (float)(c >> 1) / LINES;
            const uint32_t rgb = side_of(g.place) < 0 ? (int)g.place == whom ? (uint32_t)C_RED : 0u : SIDE_RED[side_of(g.place)]; q.box(b.x0, b.y0, b.x1, b.y1, GROUND, 0.58f * g.a); if (rgb) q.box(b.x0, b.y0, b.x0 + 4 * z, b.y1, rgb, g.a);
            q.letters(m - cw / 2 * z, b.y0 - 1 * z, m + cw / 2 * z, b.y0 + (CELL_H - 1) * z, u0, v0, u0 + cw / (2 * CELL_W), v0 + 1.0f / LINES, C_LIT, g.a); bar(q, m - 41 * z, b.y1 - 10 * z, m + 41 * z, b.y1 - 4.5f * z, health(vehicle(g.place)), g.a, 1.2f * z); }
    }
    if (show & SHOW_PLATE && whom >= 0) { const uint32_t v = vehicle((uint32_t)whom); const float x0 = std::round(s.x(F_X)) + BAR_X * k, y0 = std::round(s.y(F_Y - F_OVER)) + (F_OVER + BAR_Y) * k; bar(q, x0 + 1.5f * k, y0 + 1.5f * k, x0 + (BAR_W - 1.5f) * k, y0 + (BAR_H - 1.5f) * k, v && on_map((uint32_t)whom) ? health(v) : 0, 1, 1.5f * k); }
    if (show & SHOW_BOARD && whole.on) { const float x0 = std::round(s.left() + SIDE * k) + (B_NAME + 1) * k, y0 = std::round(s.y(B_Y)); for (const auto& [place, y] : rows(whole).at) if (!lost((uint32_t)place)) { const uint32_t v = vehicle((uint32_t)place); bar(q, x0, y0 + (y + BAR_IN + 0.9f) * k, x0 + (B_BAR - 2) * k, y0 + (y + BAR_IN + BAR_THICK - 0.3f) * k, v && on_map((uint32_t)place) ? health(v) : 0, 1, 0.8f * k); } }
    map_marks(q, map, l, s, whom); rsx_live_draw_tags(frame, q.q, q.n, l.number);
}
}   // namespace

int  tm_watch_in::killer(int place) { return place >= 0 && place < (int)PLACES ? s_by[place] : -1; }
void tm_watch_in::draw_frame(ppu_context* ctx, bool view)
{
    static bool was, ran; static Clock::time_point next, note_until, keys_until, way_until; static All a; static int whom_was = -1; static std::string way_was; static bool free_was; static unsigned asked; static int waits; const auto now = Clock::now();
    const bool runs = vm_read32(CLIENT) == 6u && vm_read32(STATE) == 9u && vm_read32(LEVEL); if (!view && !was && !runs && !ran && a == All()) return;
    /* for everybody: the match has begun, and somebody watches */
    if (runs) { const int me = my_place(); const bool in = me >= 0 && vm_read32(player((uint32_t)me) + P_STATE) == 12u; if (!ran && in && (view || on_map((uint32_t)me)) && ++waits > 60) { ran = true; int n = 0; std::wstring one; for (uint32_t i = 0; i < PLACES; i++) if (tm_watches(i) && (int)i != me) { n++; one = name_of(i); }
        if (n) { a.note = n == 1 ? one + L" IS WATCHING" : std::to_wstring(n) + L" PLAYERS ARE WATCHING"; note_until = now + std::chrono::seconds(6); } } } else { ran = false; waits = 0; a.note.clear(); }
    if (!a.note.empty() && now >= note_until) a.note.clear();
    if (!view) { if (was) { const std::wstring n = a.note; a = {}; a.note = n; tags(false, 0, -1, {}, {}); s_feed.clear(); } was = false; give(a); return; }
    const bool fresh = !was; was = true; deaths(fresh); unsigned show = shown(); const int chart = last_picture() ? tm_watch_map::OFF : show & SHOW_BIG_MAP ? tm_watch_map::BIG : show & SHOW_MAP ? tm_watch_map::SMALL : tm_watch_map::OFF; if (chart == tm_watch_map::BIG) show &= ~SHOW_PLATE /* it would lie on the map, which marks him itself */; const bool free = way() == FREE; const int whom = free ? -1 : followed(); const char* const how = director_on() ? "DIRECTOR" : way_name(way());
    if (fresh) { asked = hints_asked(); keys_until = now + std::chrono::seconds(8); way_was = ""; whom_was = whom; free_was = free; next = {}; } if (asked != hints_asked()) { asked = hints_asked(); keys_until = now < keys_until && !fresh ? now : now + std::chrono::seconds(8); }
    if (way_was != how) { way_was = how; way_until = now + std::chrono::milliseconds(2500); next = {}; } if (free != free_was) { free_was = free; if (free) keys_until = now + std::chrono::seconds(6); } if (whom_was != whom) { whom_was = whom; next = {}; }
    where_they_are(fresh); a.map = map_now(chart, fresh);
    a.view = true; if (vm_f32(PLAYED) < 1 && now < keys_until) keys_until = now + std::chrono::seconds(8) /* it is still dark */; a.keys = show && now < keys_until ? free ? 2 : 1 : 0; a.feed.clear(); if (show & SHOW_FEED) for (const Shown& s : s_feed) { a.feed.push_back(s.line); a.feed.back().fresh = now < s.until - std::chrono::seconds(STAYS - 2); } if (chart == tm_watch_map::BIG && a.feed.size() > 2) a.feed.erase(a.feed.begin(), a.feed.end() - 2);      /* what fits above it */
    static unsigned show_was; if (show != show_was) { show_was = show; next = {}; }
    if (now >= next) { next = now + std::chrono::milliseconds(500); const std::vector<Man> l = men(ctx); const int mode = vm_read8(MODE); const Counts by = counts(mode, vm_read8(RULES), pool());
        Board b; b.on = (show & SHOW_BOARD) != 0; Head h; h.on = b.on && !l.empty(); if (b.on) { b.mode = mode; h.mode = !mode && tm_cage_on() ? CAGE : mode; b.by = h.by = by; b.followed = whom; b.men = l; h.limit = vm_read16(LIMIT); if (sides(mode)) for (int i = 0; i < 2; i++) { int n = 0; if (by == Counts::LIVES) { for (const Man& m : l) if (m.side == i && !m.out) n += m.points; } else n = (int32_t)vm_read32(SIDES + ROW * (uint32_t)i); b.sum[i] = h.sum[i] = n; }      /* the title's own sum also has who has left; lives: of those who still drive */ if (lives(mode)) { h.limit = 0; for (const Man& m : l) h.left += !m.out; } } a.board = b; h.clock = a.head.clock; a.head = h;
        Plate f; f.mode = mode; f.by = by; f.on = (show & SHOW_PLATE) != 0; for (const Man& m : l) if (m.place == whom) f.man = m; if (!f.on || (f.man.place < 0 && !free)) f = {}; f.way = f.on ? a.plate.way : ""; a.plate = f;
        a.names.clear(); for (const Man& m : l) a.names.emplace_back(m.place, m.name); std::sort(a.names.begin(), a.names.end()); }
    a.plate.way = a.plate.on && now < way_until ? how : ""; const int played = (int)vm_f32(PLAYED), most = vm_read16(MINUTES) * 60; a.head.clock = a.head.on ? std::max(0, most ? most - played : played) : 0;
    if (tm_match_menu()) { All under = a; under.board = {}; under.plate = {}; under.feed.clear(); under.keys = 0; under.note.clear(); under.head = {}; under.map = {}; give(under); tags(true, 0, -1, {}, {}); return; }      /* a menu lies over the match: nothing of ours over it, the names stay made */
    give(a); tags(true, show, whom, a.board, a.map);
}
