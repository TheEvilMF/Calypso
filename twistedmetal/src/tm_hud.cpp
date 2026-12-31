// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The match HUD at the player's size and distances (PC SETTINGS, page HUD; design: our notes 2-4).
 *
 * Where a flat thing of the title lands on the screen depends on the viewport alone. So a part of the HUD, a list or a text of
 * the moment is moved by sending another viewport while it is drawn (006C0C98); it goes out again when the part is done. The 3D
 * parts stand in front of the view's camera and get another place there for the one call that puts them up. Which part goes with
 * which corner: tm_hud_layout. What draws what in the title: our notes.
 *
 * With the game's own values, the performance display off and no page HUD every hook here goes straight to the original.
 *
 *   TM_HUD=size,sides,topbottom   percent. sides, topbottom: 1 .. 15 in from the edges, -1 .. -95 out (wide windows), -100 = to the edge
 *   without it: hudSize, hudSides, hudTopBottom in Calypso.json
 *
 * The functions below that carry an address stand in for the title's (tools/post_lift.py, group hud); the tm_hud_* at the end run before a call of the title.
 */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include "tm_cage.h"
#include "tm_watch.h"
#include "tm_guest.h"
#include "tm_hud.h"
#include "tm_page.h"
#include "tm_perf.h"
using namespace tmhud;
extern "C" volatile unsigned rsx_sheet_state_first;      /* rsx_live_draw.h */

namespace {
typedef void (*Lifted)(ppu_context*);
constexpr uint32_t GCM = 0x01A5DB40u, LAYOUT = 0x01A41510u, SHAPE = 0x01A41580u, RECT = 0x01A415E0u, CANVAS = 0x01A41600u, PIXELS = 0x01A41610u;     /* RECT: the current rectangle; numbers in it are floats of 2^23 + n */
constexpr uint32_t MANAGER = 0x00FBB010u, HUDS = 0x00FBB020u, HUD = 0x24A0u, RADAR_PART = 0xF0u, MESSAGES = 0x00F3F0A8u, CAMERAS = 0x01A41570u, PLAYER0 = 0x01695300u;
constexpr uint32_t MODE = 0x016519D5u, PAUSED_A = 0x017DFD98u, PAUSED_B = 0x017DFD9Au;
constexpr double WHOLE = 8388608.0;

float rf(uint32_t a) { const uint32_t v = vm_read32(a); float f; memcpy(&f, &v, 4); return f; }
void wf(uint32_t a, double x) { const float f = (float)x; uint32_t v; memcpy(&v, &f, 4); vm_write32(a, v); }
bool paused() { return vm_read8(PAUSED_A) || vm_read8(PAUSED_B); }
uint32_t hud_of(int player) { return HUDS + (uint32_t)player * HUD; }
int view_in(uint32_t hud) { return (int)(vm_read32(hud + 0x98u) & 3u); }

/* ---- where everything stands ------------------------------------------------------------------------------------------ */

/* The groups of the layout first, then what changes its group with the number of players, then the texts of the moment. */
enum Slot { RADAR_AT = GROUPS, TIMER_AT, LIST_AT, SCORES_AT, LEADERS_AT, RESPAWNS_AT }; constexpr int TEXT_AT = RESPAWNS_AT + 1, SLOTS = TEXT_AT + TEXTS;
struct Look { float size, sides, tb, shape, arena[4]; int lay, players; unsigned parts, map; float under; };      /* everything the places hang on */

std::atomic<uint32_t> s_want{ 0 };        /* the player's values, packed; 0 = the game's own */
std::atomic<bool> s_board_want{ false };  /* the page HUD lies over the match */
std::atomic<unsigned long long> s_page_at{ 0 };      /* when the pause page was last drawn */

bool s_act, s_board;                      /* s_act: the HUD is moved, or the performance display asks where it stands, or the page HUD lies over it */
Look s_look; Scene s_scene; Move s_at[4][SLOTS]; Places s_place[4]; uint32_t s_plate[4];      /* s_at: on the canvas */
unsigned s_parts, s_window[4];            /* parts seen in this match; small camera pictures that are open */
unsigned long long s_seen[4];             /* when the HUD of a view was last drawn */
uint32_t s_frame, s_ran, s_page_frame;    /* now; the last frame in which the match went on; the last one with the pause page */
int s_view = -1;                          /* the view whose parts are being drawn */

SRWLOCK s_lock = SRWLOCK_INIT; TmHudNow s_now_out;

uint32_t pack(int size, int sides, int tb) { return size == 100 && !sides && !tb ? 0u : (uint32_t)size | (uint32_t)(sides + 128) << 8 | (uint32_t)(tb + 128) << 16; }
void unpack(uint32_t w, Look& l) { l.size = w ? (float)(w & 255) : 100.f; l.sides = w ? (float)((int)(w >> 8 & 255) - 128) : 0.f; l.tb = w ? (float)((int)(w >> 16 & 255) - 128) : 0.f; }

bool big_map(uint32_t hud) { return vm_read32(hud + RADAR_PART + 0x190u) == 4u; }
int layout() { const uint32_t l = vm_read32(LAYOUT); return l == 1 ? 2 : l == 2 ? 4 : 1; }
Scene picture(int lay, float shape)      /* shape: height / width of the game's picture */
{
    Scene s; s.lay = lay; if (lay == 1 && shape > .2f && shape < .5620f) s.wide = 720 / shape; else if (lay == 1 && shape > .5630f && shape < 1.f) s.high = 1280 * shape; return s;
}
constexpr float CAGE_LINES = 46;           /* two players, ELECTRIC CAGE online: the title made its three lines for the story, which has no list of the leaders under the radar; it covered the third, RING ACTIVE */
bool cage_in_two() { return tm_cage_on() && layout() == 2; }
Look look()
{
    Look l; memset(&l, 0, sizeof l); unpack(s_want.load(std::memory_order_relaxed), l); l.lay = layout(); l.shape = rf(SHAPE); l.players = vm_read8(MANAGER); l.parts = s_parts; l.under = cage_in_two() ? CAGE_LINES : 0;
    for (int p = 0; p < l.players && p < 4; p++) { const uint32_t h = hud_of(p); if (!big_map(h)) continue;
        const int v = view_in(h); const float a = rf(h + RADAR_PART + 0x1C4u) / rf(h + RADAR_PART + 0x1C8u); l.map |= 1u << v; l.arena[v] = a > .1f && a < 10.f ? a : 1.f; }
    return l;
}
void lay_texts(int v, const Move* left_messages = nullptr);
Move on_canvas(const Move& m, const Box& view) { return { m.s, view.x0 * (1 - m.s) + m.x, view.y0 * (1 - m.s) + m.y }; }
void lay_out(const Look& l)
{
    const Set set = { l.size, l.sides, l.tb }; Scene sc = picture(l.lay, l.shape); sc.parts = l.parts; sc.under = l.under;
    s_look = l; s_scene = sc;
    for (int v = 0; v < l.lay; v++) {
        const Box view = view_box(l.lay, v); const bool map = l.map >> v & 1; Move* at = s_at[v]; Move big, beside;
        if (map) { const BigMap m = with_map(sc, set, v, l.arena[v]); const Move& tl = m.places.t[TL]; s_place[v] = m.places; big = on_canvas(m.t, view);
            /* the title puts the messages of the left side beside the map: 10 units from its edge */
            const double W = view.x1 - view.x0, H = view.y1 - view.y0, s = std::min(1., tl.s), low = (m.messages.y1 - tl.y) / tl.s;
            beside = on_canvas({ s, m.messages.x0 - s * (W / 2 + .4 * H * l.arena[v] + 10), m.messages.y1 - s * low }, view); }
        else s_place[v] = hud_places(sc, set, v);
        const Places& p = s_place[v]; for (int g = 0; g < GROUPS; g++) at[g] = p.has[g] ? on_canvas(p.t[g], view) : Move{};
        const bool side = l.lay == 2; const Move panel = side ? panel_places(set, v, l.under).t : Move{};      /* two players: the black panel beside the view */
        at[RADAR_AT] = map ? big : side ? panel : at[TL]; at[TIMER_AT] = l.lay == 1 ? at[BL] : Move{}; at[LIST_AT] = side ? panel : at[LM]; at[SCORES_AT] = side ? panel : at[RM];
        at[LEADERS_AT] = side ? Move{ panel.s, panel.x, panel.y + panel.s * l.under } : l.lay == 1 ? at[BL] : Move{}; at[RESPAWNS_AT] = side ? panel : l.lay == 1 ? at[BL] : at[LM];
        lay_texts(v, map ? &beside : nullptr);
    }
}
/* The texts of the moment go with their corner and step aside for the performance display. */
void lay_texts(int v, const Move* left_messages)
{
    static const Group g[TEXTS] = { TL, TL, TR, TR, BR, BR, TC }; Box plate; const uint32_t n = s_plate[v] = tm_perf_plate(v, plate); const TextPlaces p = n ? text_places(s_scene, s_place[v], plate) : TextPlaces{};
    for (int t = 0; t < TEXTS; t++) { Move m = s_at[v][g[t]]; m.x += p.at[t].dx; m.y += p.at[t].dy; s_at[v][TEXT_AT + t] = t == MSG_LEFT && left_messages ? *left_messages : m; }
}
void lay_out_if_new() { const Look l = look(); if (memcmp(&l, &s_look, sizeof l)) lay_out(l); }

/* For the performance display, when something of it has changed. */
void tell()
{
    TmHudNow n; const unsigned long long t = GetTickCount64(); n.scene = s_scene; n.set = { s_look.size, s_look.sides, s_look.tb }; n.gone = s_look.lay == 4 && s_look.players == 3 ? 3 : -1; n.map = s_look.map; n.board = s_board;
    for (int v = 0; v < 4; v++) { if (s_seen[v] && t - s_seen[v] < 120) n.shown |= 1u << v; n.shape[v] = s_look.arena[v] > 0 ? s_look.arena[v] : 1; n.window[v] = s_window[v]; }
    const auto same = [](const TmHudNow& a, const TmHudNow& b) { return a.scene.lay == b.scene.lay && a.scene.parts == b.scene.parts && a.scene.under == b.scene.under && a.scene.wide == b.scene.wide && a.scene.high == b.scene.high && a.set.size == b.set.size && a.set.sides == b.set.sides && a.set.tb == b.set.tb
        && a.shown == b.shown && a.gone == b.gone && a.map == b.map && a.board == b.board && !memcmp(a.shape, b.shape, sizeof a.shape) && !memcmp(a.window, b.window, sizeof a.window); };
    if (same(n, s_now_out)) return;      /* only this thread writes it */
    AcquireSRWLockExclusive(&s_lock); n.serial = s_now_out.serial + 1; s_now_out = n; ReleaseSRWLockExclusive(&s_lock); tm_perf_wake();
}

/* ---- the viewport ----------------------------------------------------------------------------------------------------- */

struct { ppu_context* of = nullptr; Move m; } s_now;      /* what is being drawn is moved by m; of: the thread it holds for, none = nothing is moved */
bool s_whole;                                              /* the title's last scissor was the whole picture (the radar leaves it so) */
ppu_context* s_picture; int s_rects;                       /* inside 0017CBC8: rectangles set there */

uint32_t written() { return vm_read32(vm_read32(GCM) + 8u); }      /* how far the commands of the frame go: it moves when something is drawn */
/* Room for n commands in one piece, so that the original writes them where they can be changed. */
uint32_t room(ppu_context* ctx, uint32_t n)
{
    const uint32_t g = vm_read32(GCM); if (vm_read32(g + 4u) < vm_read32(g + 8u) + 4u * n) { Frame f(ctx); f.call(0x007905ECu, g, n); }
    return vm_read32(g + 8u);
}
/* From here on everything flat is moved by m. The viewport goes out anew with the rectangle that holds now: a part may have set one of its own. */
void put(ppu_context* ctx, const Move& m)
{
    const bool own = own_place(m); if (own ? s_now.of != ctx : s_now.of == ctx && s_now.m.s == m.s && s_now.m.x == m.x && s_now.m.y == m.y) return;
    s_now.of = own ? nullptr : ctx; s_now.m = m; const bool whole = s_whole; Frame f(ctx); f.call(0x006C0FA0u, RECT); if (whole) f.call(0x006C10B4u, CANVAS);
}
struct In {
    ppu_context* c; ppu_context* of; Move m;
    explicit In(ppu_context* ctx) : c(ctx), of(s_now.of), m(s_now.m) {}
    In(ppu_context* ctx, const Move& to) : In(ctx) { put(ctx, to); }
    ~In() { put(c, of == c ? m : Move{}); }
};
void run(ppu_context* ctx, Lifted f) { f(ctx); drain(ctx); }

/* Whose signs: with keyboard and controller in split screen the first view shows other buttons than the rest (tm_prompts.cpp). Which view a thing belongs to cannot be read from where it is
 * drawn: the radar and the timer leave the whole picture as the rectangle, and the weapons with the special's button come after them. So it is said in the commands, view + 1 before and
 * what held before afterwards (RSX_SHEET_VIEW, rsx_live_draw.h). Everybody has the same buttons: nothing is written. */
int s_signs;
struct Signs {
    ppu_context* c; int was = s_signs; bool on = rsx_sheet_state_first != 0;
    Signs(ppu_context* ctx, int view) : c(ctx) { if (on) say(view + 1); }
    ~Signs() { if (on) say(was); }
    void say(int v) { const uint32_t at = room(c, 2); vm_write32(at, 0x00040140u); vm_write32(at + 4u, (uint32_t)v); vm_write32(vm_read32(GCM) + 8u, at + 8u); s_signs = v; }
};

/* A part of the loop. It has drawn: it belongs to this match. */
void part(ppu_context* ctx, Lifted f, int slot, unsigned bit = 0)
{
    if (s_view < 0) { f(ctx); return; }
    In in(ctx, s_at[s_view][slot]); const uint32_t from = bit ? written() : 0; run(ctx, f); if (bit && written() != from) s_parts |= bit;
}

/* ---- 3D parts --------------------------------------------------------------------------------------------------------- */

/* Three floats of the title: x to the left and y up from the middle of the view, and the size. Moved for as long as this lives. */
struct Model {
    uint32_t at[3], was[3];
    Model(uint32_t x, uint32_t y, uint32_t s, int view, const Move& m) : at{ x, y, s }
    {
        double v[3]; for (int i = 0; i < 3; i++) { was[i] = vm_read32(at[i]); v[i] = rf(at[i]); }
        moved_to(m, view, v[0], v[1], v[2]); for (int i = 0; i < 3; i++) wf(at[i], v[i]);
    }
    ~Model() { for (int i = 0; i < 3; i++) vm_write32(at[i], was[i]); }
    static void moved_to(const Move& m, int view, double& x, double& y, double& s)
    {
        static const double unit[3][2] = { { 358.4, 201.6 }, { 352.8, 124.0 }, { 257.8, 145.0 } };      /* canvas units for 1.0 */
        const double* u = unit[s_look.lay == 1 ? 0 : s_look.lay == 2 ? 1 : 2]; const Box b = view_box(s_look.lay, view);
        x = m.s * x + ((b.x0 + b.x1) / 2 * (1 - m.s) - m.x) / u[0]; y = m.s * y + ((b.y0 + b.y1) / 2 * (1 - m.s) - m.y) / u[1]; s *= m.s;
    }
};

/* ---- the lists of the mode ---------------------------------------------------------------------------------------------- */

/* As the last running frame drew them: while the match is paused the page HUD has them drawn again. keep: the object counts its times down while it draws, they are put back. */
struct List { Lifted f; uint32_t a, b, keep, bytes; } s_list[16]; int s_lists; uint32_t s_list_frame; bool s_again;
void remember(Lifted f, uint32_t a, uint32_t b = 0, uint32_t keep = 0, uint32_t bytes = 0)
{
    if (s_again || paused()) return;
    if (s_list_frame != s_frame) { s_list_frame = s_frame; s_lists = 0; }
    if (s_lists < 16) s_list[s_lists++] = { f, a, b, keep, bytes };
}
/* Drawn by one function for all players, a round for each: tm_hud_round_* begin it. Here everything ends. */
void rounds(ppu_context* ctx, Lifted f) { if (!s_act) { f(ctx); return; } In in(ctx); run(ctx, f); }
void round_of(ppu_context* ctx, int view, unsigned bit) { if (!s_act) return; s_parts |= bit; put(ctx, s_at[view & 3][LIST_AT]); }
int s_round;                              /* the view of the round: some of them draw something of the middle of the screen in between */

/* ---- the page HUD over a match --------------------------------------------------------------------------------------------- */

uint32_t s_hint_y[4]; bool s_was[4], s_leaving;
struct Unpaused { const uint8_t a = vm_read8(PAUSED_A), b = vm_read8(PAUSED_B); Unpaused() { vm_write8(PAUSED_A, 0); vm_write8(PAUSED_B, 0); } ~Unpaused() { vm_write8(PAUSED_A, a); vm_write8(PAUSED_B, b); } };
uint32_t hint_y() { return vm_read32(MESSAGES) + 0xF818u; }      /* where the next hint line goes, by view */

/* A page of the title hides the HUD while it is open. Shown for the page HUD and hidden again behind it; the frame after, because the title shows it itself when the pause ends with it. */
void board(ppu_context* ctx)
{
    const bool want = s_board_want.load(std::memory_order_relaxed) && s_frame - s_page_frame <= 2; const int n = std::min<int>(vm_read8(MANAGER), 4);
    if (want && !s_board) { Frame f(ctx); for (int p = 0; p < n; p++) { s_was[p] = vm_read8(hud_of(p) + 2u) != 0; f.call(0x0004B208u, MANAGER, (uint32_t)p, 1); vm_write16(hud_of(p) + 4u, 255); } for (uint32_t v = 0; v < 4; v++) s_hint_y[v] = vm_read32(hint_y() + 4u * v); }
    if (s_leaving && !want && s_page_frame + 1 >= s_frame) { Frame f(ctx); for (int p = 0; p < n; p++) if (!s_was[p]) f.call(0x0004B208u, MANAGER, (uint32_t)p, 0); }
    s_leaving = s_board && !want; s_board = want;
}
/* In place of the pause page's own drawing. While the match goes on (online) the loop runs where it always does. */
bool board_drawn(ppu_context* ctx)
{
    s_page_frame = s_frame; s_page_at.store(GetTickCount64(), std::memory_order_relaxed); if (!s_board) return false; if (!paused()) return true;
    Frame f(ctx); for (uint32_t v = 0; v < 4; v++) vm_write32(hint_y() + 4u * v, s_hint_y[v]);
    for (int p = 0; p < std::min<int>(vm_read8(MANAGER), 4); p++) f.call(0x00137320u, hud_of(p));
    if (s_ran - s_list_frame > 1) return true;
    s_again = true; static uint8_t kept[0x1200];
    for (int i = 0; i < s_lists; i++) { const List& l = s_list[i]; Unpaused now; for (uint32_t k = 0; k < l.bytes; k += 4) { const uint32_t w = vm_read32(l.keep + k); memcpy(kept + k, &w, 4); }
        ctx->gpr[3] = l.a; ctx->gpr[4] = l.b; run(ctx, l.f); for (uint32_t k = 0; k < l.bytes; k += 4) { uint32_t w; memcpy(&w, kept + k, 4); vm_write32(l.keep + k, w); } }
    s_again = false; return true;
}
}   // namespace

/* ---- for the rest of the program ----------------------------------------------------------------------------------------- */

void tm_hud_set(int size, int sides, int topbottom)
{
    const auto distance = [](int v) { return v >= (int)EDGE && v <= 15 ? v : 0; };
    s_want = pack(size >= 70 && size <= 130 ? size : 100, distance(sides), distance(topbottom));
}
void tm_hud_start(void)
{
    int v[3] = { 100, 0, 0 }; const char* e = getenv("TM_HUD"); static const char* const key[3] = { "hudSize", "hudSides", "hudTopBottom" };
    for (int i = 0; i < 3; i++) {
        const std::string t = e ? e : tm_setting(key[i]); char* end; const long n = strtol(t.c_str(), &end, 10); if (end != t.c_str() && n > -1000 && n < 1000) v[i] = (int)n;
        if (e) { e = strchr(e, ','); if (!e) break; e++; } }
    tm_hud_set(v[0], v[1], v[2]);
}
void tm_hud_preview(bool on) { s_board_want = on; }
Scene tm_hud_picture(void) { return picture(layout(), rf(SHAPE)); }
double tm_hud_further(void) { const double room = s_scene.beyond_x(); return s_look.sides >= 0 ? 0 : s_look.sides <= EDGE ? room : std::min(room, -s_look.sides * 12.8); }
bool tm_hud_over_match(void) { return GetTickCount64() - s_page_at.load(std::memory_order_relaxed) < 300; }
void tm_hud_group_begin(ppu_context* ctx, int view, Group g) { if (s_act) put(ctx, s_at[view & 3][g]); }
void tm_hud_group_end(ppu_context* ctx) { if (s_act) put(ctx, {}); }
void tm_hud_now(TmHudNow& now) { AcquireSRWLockShared(&s_lock); now = s_now_out; ReleaseSRWLockShared(&s_lock); }

void tm_hud_frame(ppu_context* ctx)
{
    s_frame++; if (!paused()) s_ran = s_frame;
    const bool act = s_want.load(std::memory_order_relaxed) || tm_perf_on() || s_board_want.load(std::memory_order_relaxed) || s_board || s_leaving || cage_in_two();
    if (!act && !s_act) return;
    s_act = act; s_now.of = nullptr; s_view = -1; board(ctx); lay_out_if_new();
    for (int v = 0; v < s_look.lay; v++) { Box b; if (!(s_look.map >> v & 1) && tm_perf_plate(v, b) != s_plate[v]) lay_texts(v); }
    tell();
}

/* ---- in place of the title's functions ------------------------------------------------------------------------------------- */

#define TITLE(addr) void func_##addr##_lifted(ppu_context* ctx); void func_##addr(ppu_context* ctx)
#define PART(addr, ...) TITLE(addr) { part(ctx, func_##addr##_lifted, __VA_ARGS__); }

TITLE(006C0C98)      /* (f1, f2, rectangle in pixels): sends the viewport and the scissor of everything flat, and of the scene */
{
    if (!s_act) { func_006C0C98_lifted(ctx); return; }
    s_whole = false; if (s_picture == ctx) s_rects++;
    if (s_now.of != ctx) { func_006C0C98_lifted(ctx); return; }
    const uint32_t at = room(ctx, 27); run(ctx, func_006C0C98_lifted); const Move& m = s_now.m;
    const double px = (rf(PIXELS + 8u) - WHOLE) / (rf(CANVAS + 8u) - WHOLE), py = (rf(PIXELS + 12u) - WHOLE) / (rf(CANVAS + 12u) - WHOLE);
    for (const uint32_t v : { at + 24u, at + 60u }) if (vm_read32(v) == 0x00200A20u) {      /* it stands there twice: offset x, y, -, -, scale x, y */
        wf(v + 4u, m.s * rf(v + 4u) + m.x * px); wf(v + 8u, m.s * rf(v + 8u) + m.y * py); wf(v + 20u, m.s * rf(v + 20u)); wf(v + 24u, m.s * rf(v + 24u)); }
}
TITLE(006C10B4)      /* (rectangle): the scissor alone. The radar cuts its map with it and then gives it the whole picture */
{
    const uint32_t r = (uint32_t)ctx->gpr[3]; if (s_act) s_whole = r == CANVAS;
    if (s_now.of != ctx || r == CANVAS) { func_006C10B4_lifted(ctx); return; }
    const double px = (rf(PIXELS + 8u) - WHOLE) / (rf(CANVAS + 8u) - WHOLE), py = (rf(PIXELS + 12u) - WHOLE) / (rf(CANVAS + 12u) - WHOLE); double v[4]; for (uint32_t i = 0; i < 4; i++) v[i] = rf(r + 4u * i) - WHOLE;
    const uint32_t at = room(ctx, 3); run(ctx, func_006C10B4_lifted); if (vm_read32(at) != 0x000808C0u) return;
    const Move& m = s_now.m; const auto word = [](double lo, double hi) { const long a = std::lround(lo), b = std::lround(hi); return (uint32_t)(b - a) << 16 | ((uint32_t)a & 0xFFFFu); };      /* past the left edge of a wide window: below 0 */
    vm_write32(at + 4u, word((m.s * v[0] + m.x) * px, (m.s * (v[0] + v[2]) + m.x) * px)); vm_write32(at + 8u, word((m.s * v[1] + m.y) * py, (m.s * (v[1] + v[3]) + m.y) * py));
}

TITLE(000C8520) { if (vm_read32((uint32_t)ctx->gpr[3] + 0x98u) == 0) s_parts = 0; func_000C8520_lifted(ctx); }      /* (hud): a match begins */
TITLE(00137320)      /* (hud): the loop over the parts of one player's HUD */
{
    if (tm_watch_bare()) { const uint32_t hud = (uint32_t)ctx->gpr[3]; if (vm_read8(hud + 2u)) { Frame f(ctx); f.call(0x00137588u, hud, 0); } return; }      /* he only watches: the title's own switch for all parts, the ones that stand in front of the camera too */      /* who only watches has no car: the pictures of tm_watch_draw.cpp instead */
    const Signs signs(ctx, view_in((uint32_t)ctx->gpr[3])); if (!s_act) { run(ctx, func_00137320_lifted); return; }
    const uint32_t from = written(); s_view = view_in((uint32_t)ctx->gpr[3]); run(ctx, func_00137320_lifted); if (written() != from) s_seen[s_view] = GetTickCount64(); s_view = -1;
}
TITLE(000A8EB0)      /* (part): the radar. The big map comes and goes in the middle of a frame */
{
    if (s_view >= 0 && (vm_read32((uint32_t)ctx->gpr[3] + 0x190u) == 4u) != (s_look.map >> s_view & 1u)) lay_out_if_new();
    part(ctx, func_000A8EB0_lifted, RADAR_AT);
}
PART(002915B0, TIMER_AT)
PART(000B79C0, TEXT_AT + HINT_RIGHT)
PART(000AC770, BC)                              /* "Press FIRE to detonate" */
PART(0028E690, SCORES_AT, 1u << TEAMS)
PART(0028F508, LEADERS_AT, 1u << LEADERS)
PART(002902A0, TC, 1u << CLOCK)
PART(000C52E8, BC)                              /* experience */
PART(000C0E08, BC)                              /* the weapon list. This one and the next: inside the part of health and turbo */
PART(000BEB70, BL)                              /* the gun */
PART(000BF278, TC)                              /* marks of the story */
PART(000BF518, BR)                              /* numbers on the bars */
TITLE(000C1C30) { if (s_view < 0) { func_000C1C30_lifted(ctx); return; } In in(ctx); run(ctx, func_000C1C30_lifted); }      /* respawns and opponents left: tm_hud_respawns, tm_hud_opponents */

TITLE(00137B00)      /* (part): puts a 3D part up in front of the camera */
{
    static const struct { uint32_t part; int slot; unsigned bit; } k[] = { { 0x17A0, BL, 0 }, { 0x148C, BR, 0 }, { 0x19F8, TC, 1u << BOSS }, { 0x1A84, TC, 1u << BOSS }, { 0x1B10, TC, 1u << BOSS }, { 0x1B88, TC, 1u << BOSS }, { 0x1C08, TR, 0 }, { 0x1C80, BC, 0 } };
    const uint32_t p = (uint32_t)ctx->gpr[3];
    if (s_view >= 0) for (const auto& e : k) if (p - vm_read32(p + 8u) == e.part) {
        s_parts |= e.bit; const Move& m = s_at[s_view][e.slot]; if (own_place(m)) break;
        static const uint32_t at[3][3] = { { 0x0C, 0x10, 0x14 }, { 0x24, 0x28, 0x38 }, { 0x4C, 0x50, 0x48 } }; const uint32_t* a = at[s_look.lay == 1 ? 0 : s_look.lay == 2 ? 1 : 2];
        Model there(p + a[0], p + a[1], p + a[2], s_view, m); run(ctx, func_00137B00_lifted); return; }
    func_00137B00_lifted(ctx);
}
TITLE(002CC9A8)      /* (object, view): nuke: a team's meter and the arrow to its goal */
{
    const uint32_t o = (uint32_t)ctx->gpr[3]; const int v = (int)ctx->gpr[4] & 3; if (!s_act) { func_002CC9A8_lifted(ctx); return; }
    if (vm_read32(o + 8u)) s_parts |= 1u << TEAMS;
    Model meter(o + 0x1Cu, o + 0x20u, o + 0x24u, v, s_at[v][RM]), arrow(o + 0x54u, o + 0x58u, o + 0x5Cu, v, s_at[v][TC]); run(ctx, func_002CC9A8_lifted);
}
TITLE(000F8918)      /* (object): nuke: the arrow at the top */
{
    const uint32_t o = (uint32_t)ctx->gpr[3]; if (!s_act) { func_000F8918_lifted(ctx); return; }
    const int v = vm_read8(o + 0x15u) & 3; Model there(o + 8u, o + 12u, o + 16u, v, s_at[v][TC]); run(ctx, func_000F8918_lifted);
}
TITLE(0017F5F8)      /* (object, node, f1 x, f2 y, f3 size; r8 view): cage: the arrow over its lines */
{
    if (s_act && s_look.lay != 2) Model::moved_to(s_at[ctx->gpr[8] & 3][LIST_AT], (int)ctx->gpr[8] & 3, ctx->fpr[1], ctx->fpr[2], ctx->fpr[3]);
    func_0017F5F8_lifted(ctx);
}
TITLE(00171258)      /* (race): the arrow to the next gate. Its place are numbers inside: what comes out is moved */
{
    const uint32_t node = vm_read32((uint32_t)ctx->gpr[3] + 0x88u); if (!s_act || !node || s_look.lay != 1 || own_place(s_at[0][LIST_AT])) { func_00171258_lifted(ctx); return; }
    run(ctx, func_00171258_lifted); const uint32_t cam = vm_read32(CAMERAS); if (!cam || !(vm_read8(node + 0xFu) & 0x80u)) return;
    /* it stands at camera + across * (left * X) + up * Y + ahead * 20 */
    const auto axis = [&](uint32_t row, int i) { return (double)rf(cam + row + 4u * (uint32_t)i); }; double X = 0, Y = 0, x = 1.57, y = .15, size = .5;
    for (int i = 0; i < 3; i++) { const double d = rf(node + 0x40u + 4u * (uint32_t)i) - axis(0x310, i) - 20 * axis(0x2F0, i); X += d * axis(0x2E0, i); Y += d * axis(0x300, i); }
    Model::moved_to(s_at[0][LIST_AT], 0, x, y, size);
    for (int i = 0; i < 3; i++) wf(node + 0x40u + 4u * (uint32_t)i, rf(node + 0x40u + 4u * (uint32_t)i) + axis(0x2E0, i) * X * (x / 1.57 - 1) + axis(0x300, i) * Y * (y / .15 - 1));
    wf(node + 0x5Cu, size);
}

TITLE(001393E0)      /* (message, x, y, ..): one message of the match. What kind it is says the row it stands in */
{
    static const struct { uint32_t from, view; int slot; } k[] = { { 0x60, 0x358, TEXT_AT + MSG_MIDDLE }, { 0xDD0, 0x6B0, TEXT_AT + MSG_LEFT }, { 0x28A8, 0x10B8, -1 }, { 0x6B98, 0x504, -1 }, { 0x7FB8, 0x504, TEXT_AT + MSG_LEFT }, { 0x93D8, 0x504, TEXT_AT + MSG_RIGHT }, { 0xA7F8, 0x504, -1 }, { 0xBC18, 0x85C, TEXT_AT + MSG_BARS } };
    const uint32_t entry = (uint32_t)ctx->gpr[3], off = entry - vm_read32(MESSAGES); Move m; int view = -1;
    if (!(off >= 0xA7F8u && off < 0xBC18u) && tm_watch_bare()) return;      /* who watches has a list of his own for who killed whom, wins no points and has no side: only the large words in the middle, for everybody */
    for (const auto& e : k) if (off >= e.from && off < e.from + 4u * e.view) { view = (int)((off - e.from) / e.view); const int slot = e.from == 0xDD0u && vm_read32(entry + 0x1A0u) == 1u ? (int)BC : e.slot; if (slot >= 0) m = s_at[(off - e.from) / e.view][slot]; }
    const Signs signs(ctx, view); if (!s_act) { run(ctx, func_001393E0_lifted); return; }
    In in(ctx, m); run(ctx, func_001393E0_lifted);
}
TITLE(0013DAB8)      /* (messages, player, text, colour): the hint line under the radar */
{
    const Signs signs(ctx, view_in(hud_of((int)ctx->gpr[4] & 3))); if (!s_act) { run(ctx, func_0013DAB8_lifted); return; }
    if (vm_read8(MODE) == 6u) s_parts |= 1u << OFFENSE;
    In in(ctx, s_at[view_in(hud_of((int)ctx->gpr[4] & 3))][TEXT_AT + HINT_LINE]); run(ctx, func_0013DAB8_lifted);
}

/* The lists of a challenge: one call for each player (r4), but the first */
TITLE(001538A0) { const uint32_t o = (uint32_t)ctx->gpr[3]; remember(func_001538A0, o, 0, o + 0xCB50u, 0x40); if (!s_act) { func_001538A0_lifted(ctx); return; }
    const int v = vm_read8(vm_read32(PLAYER0) + 0x174u) & 3; In in(ctx, s_at[v][LM]); const uint32_t from = written(); run(ctx, func_001538A0_lifted); if (written() != from) s_parts |= 1u << LINE; }
TITLE(00153420);
TITLE(00152E18) { if (!s_act) { func_00152E18_lifted(ctx); return; } In in(ctx, s_at[vm_read8((uint32_t)ctx->gpr[4] + 0x174u) & 3][LIST_AT]); run(ctx, func_00152E18_lifted); }
static void kills_to_win(ppu_context* ctx)      /* both halves of the list, as 00153D2C calls them */
{
    const uint32_t o = (uint32_t)ctx->gpr[3], player = (uint32_t)ctx->gpr[4]; Frame f(ctx); const uint32_t y = f.local(0), x = f.local(4);
    f.call(0x00153420u, o, player, y, x); ctx->fpr[1] = rf(x); f.call(0x00152E18u, o, player, y);
}
void func_00153420(ppu_context* ctx) { remember(kills_to_win, (uint32_t)ctx->gpr[3], (uint32_t)ctx->gpr[4]); if (!s_act) { func_00153420_lifted(ctx); return; }
    s_parts |= 1u << LIST; In in(ctx, s_at[vm_read8((uint32_t)ctx->gpr[4] + 0x174u) & 3][LIST_AT]); run(ctx, func_00153420_lifted); }
TITLE(00152828) { remember(func_00152828, (uint32_t)ctx->gpr[3], (uint32_t)ctx->gpr[4]); if (!s_act) { func_00152828_lifted(ctx); return; }
    In in(ctx, s_at[vm_read8((uint32_t)ctx->gpr[4] + 0x174u) & 3][LIST_AT]); const uint32_t from = written(); run(ctx, func_00152828_lifted); if (written() != from) s_parts |= 1u << LIST; }
/* The lists of the story, the race and the cage: one call for all players. The first two bring new opponents when their time is up: not while the match is paused. */
TITLE(00050138) { const uint32_t o = (uint32_t)ctx->gpr[3]; if (s_again && rf(o + 0x1D4u) < .1f) return; remember(func_00050138, o, 0, o, 0x2C0); rounds(ctx, func_00050138_lifted); }
TITLE(0004F6C8) { rounds(ctx, func_0004F6C8_lifted); }
TITLE(00051598) { const uint32_t o = (uint32_t)ctx->gpr[3]; if (s_again && (int32_t)vm_read32(o + 0x88u) < 1) return; remember(func_00051598, o, 0, o, 0x2C0); rounds(ctx, func_00051598_lifted); }
TITLE(00171530) { rounds(ctx, func_00171530_lifted); }
TITLE(00171C10) { const uint32_t o = (uint32_t)ctx->gpr[3]; remember(func_00171C10, o, 0, o, 0x1200); rounds(ctx, func_00171C10_lifted); }
TITLE(0017F8C0) { const uint32_t o = (uint32_t)ctx->gpr[3]; remember(func_0017F8C0, o, 0, o, 0x8C0); rounds(ctx, func_0017F8C0_lifted); }

TITLE(0017CBC8)      /* (object, view, ..): the small camera pictures and the mirror. Only watched: the performance display keeps clear of them */
{
    if (!s_act) { func_0017CBC8_lifted(ctx); return; }
    const uint32_t o = (uint32_t)ctx->gpr[3]; const int v = (int)ctx->gpr[4] & 3; s_picture = ctx; s_rects = 0; run(ctx, func_0017CBC8_lifted); s_picture = nullptr;
    const float x = s_rects ? rf(vm_read32(o + 0x48u) + 4u) : 0; const uint32_t kind = vm_read32(o + 0x2D4u);      /* where it stands across the view tells them apart */
    s_window[v] = !s_rects ? 0u : 1u << (kind == 6 || kind == 7 ? W_FACE : x < .5f ? W_WIDE_MIRROR : x < .75f ? W_MIRROR : x < .81f ? W_BOSS : W_SPECIAL);
}

/* The page HUD over a match */
void tm_pause_pointer(ppu_context* ctx);      /* tm_menu_pointer.cpp: the mouse in the pause menu */
void tm_door_pause(ppu_context* ctx, uint32_t page);      /* tm_door.cpp: the host's KICK PLAYER in it */
TITLE(00463038) { if (!board_drawn(ctx)) { tm_pause_pointer(ctx); func_00463038_lifted(ctx); } }      /* (page): draws the pause page */
TITLE(00467988) { if (!board_drawn(ctx)) { const uint32_t page = (uint32_t)ctx->gpr[3]; tm_pause_pointer(ctx); func_00467988_lifted(ctx); tm_door_pause(ctx, page); } }      /* the same online */
TITLE(0015682C) { if (s_board && s_view >= 0) { Unpaused now; run(ctx, func_0015682C_lifted); } else func_0015682C_lifted(ctx); }      /* is the timer drawn: not while paused */
TITLE(0040A050) { if (s_board && s_view >= 0) ctx->gpr[3] = 0; else func_0040A050_lifted(ctx); }      /* is a page open */
TITLE(000C27FC) { if (!s_board) func_000C27FC_lifted(ctx); }      /* next and previous weapon from the controller: in the loop too */

/* ---- before a call of the title -------------------------------------------------------------------------------------------------- */

void tm_hud_killstreak(ppu_context* ctx) { if (s_view >= 0) put(ctx, s_at[s_view][TEXT_AT + KILL_STREAK]); }
void tm_hud_killstreak_end(ppu_context* ctx) { if (s_view >= 0) put(ctx, {}); }      /* the other texts of the function stand in the middle */
void tm_hud_respawns(ppu_context* ctx) { if (s_view >= 0) { s_parts |= 1u << RESPAWNS; put(ctx, s_at[s_view][RESPAWNS_AT]); } }
void tm_hud_opponents(ppu_context* ctx) { if (s_view >= 0) { s_parts |= 1u << LIVES; put(ctx, s_at[s_view][LIST_AT]); } }

/* The title asks for the view's rectangle (r3 = view): the round of a player begins. */
void tm_hud_round_opponents(ppu_context* ctx) { round_of(ctx, (int)ctx->gpr[3], (int32_t)vm_read32((uint32_t)ctx->gpr[31] + 0x3Cu) < 0 ? 1u << LINE : 1u << LIST); }      /* r31: the mode. New ones to come: two lines more under it */
void tm_hud_round_new(ppu_context* ctx) { round_of(ctx, (int)ctx->gpr[3], 1u << LIST); }
void tm_hud_round_next(ppu_context* ctx) { round_of(ctx, (int)ctx->gpr[3], 1u << LIST); }
void tm_hud_round_killed(ppu_context* ctx) { round_of(ctx, (int)ctx->gpr[3], 1u << LIST); }
void tm_hud_round_start(ppu_context* ctx) { round_of(ctx, (int)ctx->gpr[3], 1u << RACE); }
void tm_hud_round_cage(ppu_context* ctx) { round_of(ctx, s_round = (int)ctx->gpr[3], 1u << CAGE); }
void tm_hud_cage_middle(ppu_context* ctx) { if (s_act) put(ctx, {}); }                 /* "Out of cage" */
void tm_hud_cage_list(ppu_context* ctx) { round_of(ctx, s_round, 1u << CAGE); }
void tm_hud_round_race(ppu_context* ctx) { s_round = (int)ctx->gpr[3]; }
void tm_hud_race_list(ppu_context* ctx) { round_of(ctx, s_round, 1u << RACE); }       /* not the countdown in its place */
void tm_hud_race_wrong(ppu_context* ctx) { if (s_act) put(ctx, {}); }                  /* what comes behind the list stands in the middle or on the right */
void tm_hud_race_missed(ppu_context* ctx) { if (s_act) put(ctx, {}); }
void tm_hud_race_picture(ppu_context* ctx) { if (s_act) put(ctx, {}); }
void tm_hud_race_rest(ppu_context* ctx) { if (s_act) put(ctx, {}); }
