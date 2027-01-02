// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The list of games of online play (UiLanLobbyMenu, "ONLINE LOBBY") and what belongs to it. BCUS98106 1.06.
 *
 * The games come from the server (np_vlan.h), which has them from their hosts; the title takes them for answers to its own search. It
 * searches once when the page opens, never looks at a game's later answers and forgets nothing. Here it searches every three seconds, what
 * it knows is brought up to date, and a game the server no longer has leaves the list.
 * Bars: the title has a number of milliseconds in the last column and asks for it with a packet that never leaves the PC. The port's copy
 * of ui.gfx (tm_prompts.cpp) has a clip "bars" there; its frame is set here. With another ui.gfx (a mod's) the number stays.
 */
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>
#include "ppu_recomp.h"
#include "tm_cage.h"
#include "tm_cage_page.h"
#include "tm_sky_rows.h"
#include "tm_lock.h"
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "tm_honors.h"
#include "np_vlan.h"
#include "tm_lobby_art.h"
#include "tm_online.h"
#include "tm_files.h"
#include "tm_name.h"
#include "tm_ask.h"
#include "tm_report.h"
#include "tm_watch.h"
#include "tm_door.h"
#include "tm_join.h"
#include "tm_moves.h"
void tm_notice(const char* text);        /* tm_pc_options_ui.cpp */
void tm_menu_pointer_out(ppu_context* ctx, uint32_t page);      /* tm_menu_pointer.cpp: right click and the words at the bottom, on a page without a mouse of its own */
bool tm_question_pointer(ppu_context* ctx, uint32_t page);      /* the same: the mouse on a question or a box, everywhere */
bool tm_menu_pointer(ppu_context* ctx, uint32_t page);          /* the same: the mouse on a page with a list */
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
extern "C" int cellPad_keyboard_player(int on); extern "C" int cellPad_controllers(void); extern "C" void cellPad_page_asks(uint32_t ports);      /* cellPad.h */
void tm_quit_frame(ppu_context* ctx, uint32_t page); void tm_quit_hook(void); void tm_quit_open(ppu_context* ctx, uint32_t page); bool tm_quit_chosen(ppu_context* ctx, uint32_t page);      /* tm_quit_row.cpp: the row QUIT GAME */
bool tm_lobby_clip;                      /* the movie in use has the clip (set by tm_prompts.cpp) */

namespace {
constexpr uint32_t TYPE = 0x0156CF08u /* 1: LAN */, NET = 0x015F8208u /* 0x37: LAN is up */, COUNT = 0x0151BF2Cu, SORT = 0x0151BF30u /* put the list in order */, LIST = 0x0151BF34u, SIZE = 0x1E8u, MOST = 250u,
    TARGET = 0x0156CFD4u /* whom the title searches or joins, its address at +4 */, VERSION = 0x0156CD28u, UI = 0x00F52408u /* all menus */, OWNER = TM_AT_OWNER /* a place's player: number of his PC, negative: nobody or the computer */, HERE = 0x01220A94u /* people at this PC (split screen) */;
constexpr uint32_t G_PLAYERS = 0x20u, G_MAX = 0x24u, G_LOCKED = 0x54u, G_IP = 0xA0u, G_OLD = 0x1A8u /* set by each search */, G_ADDR = 0x1CCu /* 24 bytes */, G_SKY = 0x1C9u /* the room's time of day and weather (tm_sky.h) */;      /* a game's */
constexpr uint32_t ROWS = 0x169Cu /* games in the list */, ORDER = 0x111Cu, FIRST = 0x110Cu, IN_LIST = 0x16A4u, TAB = 0x16ACu, BUSY = 0xDDCu /* emptied, searching */, JOINS = 0xDDEu, STEP = 0x80u, CURSOR = 0x1590u, TABS = 0x1558u, JOIN_BOX = 0x84u /* "Joining ..." */;      /* the page's */
constexpr uint32_t ROOM = 0x01653B00u, R_WORD = 0x40u /* to 0x5C and 0x5F: always 0 */, R_SKY = 0x5Du /* time of day and weather, 0: as made (tm_sky.h) */, R_WATCH = 0x5Eu /* 0, or 0x80 and how many seats for watchers are free */, R_VERSION = 0x60u, R_GONE = 0x64u, R_MINUTES = 0x74u, R_STATE = 0x76u, R_MAP = 0x77u, R_MODE = 0x78u, R_MAX = 0x79u, R_PLAYERS = 0x7Au, R_LOCKED = 0x7Bu /* 1: he asks for a password */;      /* what a host says about his room, 0x7C bytes */
constexpr uint32_t FULL = 0x01220AC9u /* the host said so */, NOW = 0x00F52C30u, SINCE = 0x00F52C34u /* a try to join: the time now, its start */;
enum { NO_WAY = 7, WAIT = 8 };      /* the clip's frames: 1 nothing, 2-6 one to five bars, these two */
struct { int64_t opened, listed, wanted; uint32_t lists, seen; bool fresh, quick; } s_page;      /* when it was opened or emptied; when the first list after that came, 0: not yet; when QUICK ONLINE ACTION was chosen in the main menu, 0: it was not; the server's lists when it was opened or emptied, and as far as looked at; not drawn since it was opened; QUICK ONLINE ACTION is choosing a game */

int64_t ms() { using namespace std::chrono; return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count(); }
uint32_t put(uint32_t at, const char* s) { uint32_t i = 0; do vm_write8(at + i, (uint8_t)s[i]); while (s[i++]); return at; }
uint32_t put16(uint32_t at, const char* s) { uint32_t i = 0; do vm_write16(at + 2 * i, (uint8_t)s[i]); while (s[i++]); return at; }
uint32_t trans(Frame& f, uint32_t id) { return f.call(0x0035AE68u, put(f.local(0xC0), "trans"), id); }      /* the game's text in the player's language */
bool ours() { return vm_read32(TYPE) == 1u && np_vlan_on(); }
bool answered() { if (!s_page.listed && np_vlan_lists() != s_page.lists) s_page.listed = ms(); return s_page.listed != 0; }      /* the server's list has come since the page was opened or emptied */
uint32_t count() { return std::min(vm_read32(COUNT), MOST); }
uint32_t game(uint32_t page, uint32_t i) { const uint32_t k = i < MOST ? vm_read32(page + ORDER + 4 * i) : MOST; return k < count() ? LIST + k * SIZE : 0; }      /* the i-th in the order shown */
void ip_of(uint32_t at, uint8_t ip[4]) { for (uint32_t i = 0; i < 4; i++) ip[i] = vm_read8(at + i); }
uint32_t cursor(uint32_t page) { const uint32_t l = vm_read32(page + CURSOR); return l ? vm_read32(page + FIRST) + vm_read8(l + 0x30u) : MOST; }
int picture(uint32_t g, np_vlan_quality_t& q)
{
    uint8_t ip[4]; ip_of(g + G_IP, ip);
    q = np_vlan_quality_t{ 0, -1, -1, -1, 0 }; if (!np_vlan_quality(ip, &q)) return WAIT;
    return q.state == 4 || !q.bars ? NO_WAY : q.bars > 0 ? 1 + std::min(q.bars, 5) : WAIT;
}
int place(uint32_t g) { np_vlan_quality_t q; const int p = picture(g, q); return (vm_read16(g + G_PLAYERS) + std::clamp(vm_read32(HERE), 1u, 4u) >= vm_read16(g + G_MAX) ? 8 : 0) + (p < NO_WAY ? 6 - p : p == WAIT ? 5 : 6); }      /* room first, then the best connection: 0-4 five to one bar */
bool in_order(uint32_t page) { for (uint32_t i = 1; i < count(); i++) { const uint32_t a = game(page, i - 1), b = game(page, i); if (a && b && place(a) > place(b)) return false; } return true; }

/* What a host says goes into tables and texts of the title without a look at it. */
uint32_t state_and(uint32_t state, const char* more, uint32_t to)      /* what the title says about a game's state, and a line under it */
{
    const uint32_t from = state < 32u ? vm_read32(0x0160850Cu + 4 * state) : 0; uint32_t n = 0; for (uint16_t c; from >= 0x10000u && n < 40u && (c = vm_read16(from + 2 * n)) != 0; n++) vm_write16(to + 2 * n, c);
    if (!n) more++; do vm_write16(to + 2 * n++, (uint8_t)*more); while (*more++); return to;
}
bool sane(uint32_t d)
{
    bool any = false; uint32_t k = 0;
    for (; k < 0x40u; k++) { const uint8_t c = vm_read8(d + k); if (!c) break; if (c < 0x20u || c == 0x7Fu) return false; any |= c != ' '; }
    uint32_t w = R_WORD; while (w < R_VERSION && vm_read8(d + w)) w++;      /* a text of 32 letters has no end, and the title copies it as one */
    const uint32_t most = vm_read8(d + R_MAX);
    return any && k < 0x40u && w < R_VERSION && vm_read8(d + R_STATE) <= 12u && vm_read8(d + R_MAP) <= 20u && vm_read8(d + R_MODE) <= 7u && most >= 2u && most <= TM_ROOM + 1u && vm_read8(d + R_PLAYERS) < most;
}
/* A game the server no longer has: its host has closed it or is gone. Whom the server keeps out has none: with a connection that still stands he could join one. */
void drop_gone(uint32_t page)
{
    const uint32_t lists = np_vlan_lists(), was = count(); const bool out = np_vlan_ban(nullptr, 0, nullptr); if (lists == s_page.seen && !(out && was)) return;
    s_page.seen = lists; uint32_t n = was; uint8_t ip[4];
    for (uint32_t i = 0; i < n;) {
        const uint32_t g = LIST + i * SIZE; ip_of(g + G_IP, ip); if (!out && np_vlan_listed(ip)) { i++; continue; }      /* 1 there, -1 nobody knows */
        const uint32_t last = LIST + --n * SIZE; for (uint32_t a = g; a < last; a += 4) vm_write32(a, vm_read32(a + SIZE)); for (uint32_t a = 0; a < SIZE; a += 4) vm_write32(last + a, 0); }
    if (n == was) return;
    vm_write32(COUNT, n); vm_write8(SORT, 1); vm_write32(page + FIRST, std::min(vm_read32(page + FIRST), n > 8u ? n - 8u : 0u));
}
/* QUICK ONLINE ACTION: into the game with the best connection that has room, as soon as the lines are measured. Without one the player has the list. */
void go_quick(ppu_context* ctx, uint32_t page)
{
    const int64_t t = ms(); if (vm_read32(page + TAB) || vm_read8(page + JOINS)) { s_page.quick = false; return; }
    if (!answered() && t < s_page.opened + 4000) return;      /* no word from the server yet */
    int best = 5; uint32_t at = 0; bool open = false;
    for (uint32_t i = 0; i < count(); i++) if (const uint32_t g = game(page, i); g && !vm_read32(g + G_LOCKED)) { const int p = place(g); if (p < best) { best = p; at = i; } open |= p == 5; }
    if (open && best && t < s_page.listed + 2500) return;
    s_page.quick = false; const uint32_t list = vm_read32(page + CURSOR); if (best > 4 || !list) return;
    Frame f(ctx); const uint32_t first = at > 7u ? at - 7u : 0u; vm_write32(page + FIRST, first); f.call(0x005F1DB8u, list, at - first); f.call(0x0047CFE4u, page);
}
/* What stands between the player and a game, once a frame while the list is up. Names first: without one there is no door to stand at. true: he has to choose his name. */
bool lobby_frame(ppu_context* ctx, uint32_t page) { const bool needs = tm_name_lobby(ctx, page); tm_door_lobby(ctx, page); return needs; }
}   // namespace

/* tm_prompts.cpp, for each tag of ui.gfx (its head included): the row's number (sprite 752, known by its bytes) goes out of the picture, the clip takes its place. true: written to o. */
bool tm_lobby_tag(std::vector<uint8_t>& o, const uint8_t* tag, size_t n)
{
    static const uint8_t was[64] = { 0xff,0x09,0x3a,0,0,0,0xf0,2,1,0,0xbf,0x11,0x2c,0,0,0,0x26,1,1,0,0xef,2,0x20,0xab,0xb8,0,0x44,0x44,0x79,0x6e,0x54,0x65,0x78,0x74,0,1,0,0,0,0,0xff,0,0,2,0,0,0,2,0,0,0,0,0,0,0,0,0,0,5,0x22,0x40,0,0,0 };
    if (n != sizeof was || memcmp(tag, was, n)) return false;
    o.insert(o.end(), k_bars, k_bars + sizeof k_bars);
    const size_t at = o.size(); o.insert(o.end(), was, was + n - 4); o.insert(o.end(), k_bars_place, k_bars_place + sizeof k_bars_place); o.insert(o.end(), was + n - 4, was + n);
    o[at + 2] = (uint8_t)(0x3a + sizeof k_bars_place); o[at + 24] = 0xb9; o[at + 25] = o[at + 26] = 0; return true;      /* the text's place: y 1.7 -> -1638.4 */
}

/* The page opens. */
void func_00479144_lifted(ppu_context* ctx);
void func_00479144(ppu_context* ctx)
{
    const uint32_t lists = np_vlan_lists(), page = (uint32_t)ctx->gpr[3]; func_00479144_lifted(ctx); drain(ctx); if (!ours()) return;      /* it asks for the games */
    s_page.opened = ms(); s_page.quick = s_page.wanted && s_page.opened < s_page.wanted + 30000; s_page.wanted = 0;      /* only for this visit: who leaves the page and opens it by hand chooses himself */
    s_page.listed = 0; s_page.lists = s_page.seen = lists; s_page.fresh = true; tm_online_visit(); tm_name_lobby_open(ctx, page);
}

/* The order of the list. The title's is A-Z (its page for the internet went by the ping): the best connection first, A-Z among equals. */
void func_0047BA04_lifted(ppu_context* ctx);
void func_0047BA04(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; func_0047BA04_lifted(ctx); drain(ctx); if (!ours()) return;
    std::vector<std::pair<int, uint32_t>> v; for (uint32_t i = 0; i < count(); i++) if (const uint32_t g = game(page, i)) v.push_back({ place(g), (g - LIST) / SIZE });
    std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (uint32_t i = 0; i < v.size(); i++) vm_write32(page + ORDER + 4 * i, v[i].second);
}

/* Once a frame while the page is up: its rows. */
void func_0047BCD0_lifted(ppu_context* ctx);
void func_0047BCD0(ppu_context* ctx)
{
    if (!ours()) { func_0047BCD0_lifted(ctx); return; }
    static bool shown; static int64_t search, look, order; static std::unordered_map<uint32_t, int64_t> looked;      /* the page has shown games since the list was emptied; when to search again, to ask for the lines again, to look at the order again; the last look at each host */
    const uint32_t page = (uint32_t)ctx->gpr[3]; const int64_t t = ms(); const bool joining = vm_read8(page + JOINS) && vm_read32(page + STEP) - 1u < 3u;
    if (vm_read8(page + BUSY)) { if (!s_page.fresh) { s_page.listed = 0; s_page.lists = np_vlan_lists(); } s_page.opened = t; search = t + 1000; looked.clear(); } if (vm_read8(page + BUSY) || !count()) shown = false;
    s_page.fresh = false; answered();
    const uint32_t on = shown ? game(page, cursor(page)) : 0, on_ip = on ? vm_read32(on + G_IP) : 0;
    if (!joining) {
        drop_gone(page);
        if (t >= search && !vm_read32(page + TAB)) { search = t + 3000; Frame f(ctx); f.call(0x0029A10Cu, TARGET); }
        if (t >= order && (!vm_read32(page + IN_LIST) || t < s_page.opened + 4000)) { order = t + 500; if (!in_order(page)) vm_write8(SORT, 1); } }      /* rows do not move under the cursor because a line got better */
    const bool sorts = vm_read8(SORT) != 0; func_0047BCD0_lifted(ctx); drain(ctx);
    const bool needs = lobby_frame(ctx, page); if (needs) s_page.opened = t;      /* the server gives him no games yet */
    const uint32_t n = count(), list = vm_read32(page + CURSOR); shown = n != 0; if (!vm_read32(page + 0x58u) || !list) return;
    Frame f(ctx);
    if (sorts && n) {      /* the cursor stays on its game */
        uint32_t i = std::min(cursor(page), n - 1); if (on_ip && vm_read32(page + IN_LIST)) for (uint32_t k = 0; k < n; k++) if (const uint32_t g = game(page, k); g && vm_read32(g + G_IP) == on_ip) i = k;
        const uint32_t first = std::min(std::max(vm_read32(page + FIRST), i > 7u ? i - 7u : 0u), i); vm_write32(page + FIRST, first); if (vm_read8(list + 0x30u) != i - first) f.call(0x005F1DB8u, list, i - first); }
    if (vm_read32(page + TAB)) return;
    const uint32_t top = vm_read32(page + FIRST); uint8_t ip[4]; const bool again = t >= look; if (again) look = t + 1000;
    for (uint32_t i = 0; i < n; i++) if (const uint32_t g = game(page, i)) {      /* a look counts for 5 s and costs the host an answer a second: all games once, the rows on the screen all the time, the others now and then, for the order */
        int64_t& w = looked[vm_read32(g + G_IP)]; if (!w || (again && (i - top < 8u || t > w + 30000))) { w = t; ip_of(g + G_IP, ip); np_vlan_look(ip); } }
    const uint32_t clip = f.local(0), text = f.local(0x60), pane = put(f.local(0x80), "_lanLobby"), long_text = f.local(0xA0);
    for (uint32_t r = 0; r < 8u && r < n; r++) {
        const uint32_t g = game(page, r + top); if (!g) continue;
        np_vlan_quality_t q; const int pic = picture(g, q); char s[64], c[8] = ""; const int len = snprintf(s, sizeof s, "gameInfo.gamebar%u.focusLoop.ping", r);
        if (!tm_lobby_clip) snprintf(c, sizeof c, pic == NO_WAY ? "   -" : pic == WAIT ? "   ?" : "%4d", std::min(q.rtt_ms, 999));
        if (tm_lobby_clip) { memcpy(s + len, ".bars", 6); f.call(0x005E19D4u, page, put(clip, s), (uint32_t)pic); }
        else f.call(0x005DCF60u, page, pane, put(clip, s), put(text, c));
        if (tm_honors_any()) {      /* a room is called like its host: does he have a name that glows? */
            uint8_t at[4]; char who[17]; TmHonor h; ip_of(g + G_IP, at); bool is = np_vlan_name_of(at, who) && *who; for (uint32_t k = 0; is && k < 17u; k++) { if ((char)vm_read8(g + 0x60u + k) != who[k]) is = false; if (!who[k]) break; }
            char field[80]; snprintf(field, sizeof field, "_lanLobby.gameInfo.gamebar%u.focusLoop.gameName", r); tm_honors_mark(ctx, vm_read32(page + 0x58u), field, is && tm_honor_of(who, &h) ? &h : nullptr); }
        const bool car_lock = vm_read8(g + G_SKY) & TM_LOCK_BIT;
        if (vm_read32(g + G_LOCKED) || car_lock) { snprintf(s, sizeof s, "gameInfo.gamebar%u.focusLoop.gameState", r); f.call(0x005DEBC8u, page, pane, put(clip, s), vm_read32(g + G_LOCKED) ? put16(text, car_lock ? "LOCKED\nCAR LOCK" : "LOCKED") : state_and(vm_read32(g + 0x3Cu), "\nCAR LOCK", long_text), 0); }      /* it asks for a password: in place of what the title says about its state */
        if (tm_cage_game(g)) { snprintf(s, sizeof s, "gameInfo.gamebar%u.focusLoop.gameType", r); f.call(0x005DEBC8u, page, pane, put(clip, s), tm_cage_word(TM_CAGE_NAME), 0); }
        if (const uint8_t b = tm_sky_heard(vm_read8(g + G_SKY) & (uint8_t)~TM_LOCK_BIT); b && tm_sky_known(b)) {      /* METRO SQUARE, NIGHT, RAIN */
            tm_sky_behind(long_text, f.call(0x0013EDE4u, vm_read32(g + 0x28u)), b, TM_SKY_LIST); snprintf(s, sizeof s, "gameInfo.gamebar%u.focusLoop.levelName", r); f.call(0x005DEBC8u, page, pane, put(clip, s), long_text, 0); } }
    if (s_page.quick && !joining && !needs) go_quick(ctx, page);
}

/* The line of an empty list. The title's, "No games were found", is true only when the server has been asked. */
void func_00479CD8_lifted(ppu_context* ctx);
void func_00479CD8(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; func_00479CD8_lifted(ctx); drain(ctx); if (!ours() || vm_read32(page + TAB) || vm_read32(page + ROWS)) return;
    const char* s = nullptr;
    if (np_vlan_ban(nullptr, 0, nullptr)) s = "You are banned from online play.";      /* first: the state says JOINED while players are connected */
    else if (const char* files = tm_files_line()) s = files;
    else if (const char* name = tm_name_line()) s = name;
    else switch (np_vlan_state()) {
    case NP_VLAN_JOINED: if (!answered() && ms() < s_page.opened + 4000) s = ""; break;      /* asked, no answer yet */
    case NP_VLAN_CONNECTING: s = "Connecting to the online server..."; break;
    case NP_VLAN_WRONG_VERSION: s = getenv("TM_UPDATES") ? "Too old: start Calypso again." : "Too old for online play."; break;
    case NP_VLAN_OFF: s = "Turn your mods off to play online."; break;
    case NP_VLAN_NOT_YET: s = "Online play is not open yet."; break;
    case NP_VLAN_ELSEWHERE: s = "Your name is playing on another PC."; break;
    default: s = "No connection to the online server."; }
    if (s) { Frame f(ctx); f.call(0x005DE72Cu, page, put(f.local(0xA0), "info"), put16(f.local(0), s)); }
}

/* A button on the page: JOIN. What can stand in the way, in this order: a ban, changed files, no name yet; then the game itself, a host nobody can reach; then the door. */
void func_0047CFE4_lifted(ppu_context* ctx);
void func_0047CFE4(ppu_context* ctx)
{
    const uint32_t page = (uint32_t)ctx->gpr[3], tabs = vm_read32(page + TABS); s_page.quick = false;
    if (ours() && tabs && !vm_read8(tabs + 0x4Au) && !vm_read8(page + BUSY) && count()) {
        np_vlan_quality_t q; if (tm_ban_notice() || tm_files_notice() || tm_name_needed()) return;
        const uint32_t g = game(page, cursor(page)); if (!g) return;      /* an empty line: the title would read what lies in front of its list */
        if (picture(g, q) == NO_WAY) { tm_notice("This host cannot be reached from your connection.\n\nPick another game."); return; }
        tm_watch_ask(false); if (tm_door_join(ctx, page, g)) return; }
    func_0047CFE4_lifted(ctx);
    if (!ours() || vm_read32(page + STEP) != 1u) return;
    drain(ctx); const uint32_t box = vm_read32(page + JOIN_BOX), words = box ? vm_read32(box + 0xB8u) : 0;      /* it joins: the word BACK under the box, as the title does it for boxes that can be left (0x004C701C) */
    if (words && !vm_read32(words + 0x488u) && !vm_read8(box + 0xCCu)) { Frame f(ctx); f.call(0x005D9454u, words, 3001u); }
}

/* The door has let him in (tm_door.cpp): JOIN on the game of this host, wherever it stands by now. false: it is not in the list any more. */
bool tm_lobby_join(ppu_context* ctx, uint32_t page, uint32_t ip)
{
    const uint32_t list = vm_read32(page + CURSOR); if (!list || vm_read32(page + TAB)) return false;
    for (uint32_t i = 0; i < count(); i++) if (const uint32_t g = game(page, i); g && vm_read32(g + G_IP) == ip) {
        const uint32_t top = vm_read32(page + FIRST), first = i < top ? i : i > top + 7u ? i - 7u : top; Frame f(ctx); vm_write32(page + FIRST, first); f.call(0x005F1DB8u, list, i - first); f.call(0x0047CFE4u, page); return true; }
    return false;
}

/* ---- The way out. One BACK leads out of every page of online play, also while it joins and out of a box that has only an OK; with the mouse it is the right button. ---- */
static bool back_pressed(ppu_context* ctx, uint32_t page) { Frame f(ctx); return (f.call(0x005CDC68u, vm_read32(page + 0xCu) + 0xB4u, vm_read32(page + 8u), 0xFu) & 0xFFu) != 0; }      /* as the page asks for REFRESH (0x0047CD68); +8: the title's button for BACK */
void func_004C5360_lifted(ppu_context* ctx);
void func_004C52B0(ppu_context* ctx);
void func_004C5360(ppu_context* ctx)      /* BACK on a box. The title lets it do nothing where there is no second answer ("Unable to join the game", GAME FULL): here it is the OK */
{
    const uint32_t box = (uint32_t)ctx->gpr[3], cls = vm_read32(box); const bool plain = vm_read32(vm_read32(cls + 0x20u)) == 0x004C5360u && vm_read32(vm_read32(cls + 0x1Cu)) == 0x004C52B0u;      /* boxes with buttons of their own come here too, from theirs */
    if (plain && ours() && vm_read8(box + 0x99u) /* OK */ && !vm_read8(box + 0x9Au) /* BACK */) func_004C52B0(ctx); else func_004C5360_lifted(ctx);
}
static void mp_true(); static void one_player(); static void menu_is_there();
void func_005DD434_lifted(ppu_context* ctx);
void func_005DD434(ppu_context* ctx)      /* the buttons of the page on top, once a frame */
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; mp_true();
    if (page && vm_read32(page) != 0x00D06710u /* the match itself, one for each player, under everything */) cellPad_page_asks(vm_read8(page + 0x54u));      /* whose buttons: a bit for each controller. Is he gone, the others work it */
    if (page && !tm_menu_pointer(ctx, page) && !tm_question_pointer(ctx, page) && ours() && !vm_read32(0x00F3EB44u) /* no match is loaded */) tm_menu_pointer_out(ctx, page);
    if (page) { tm_watch_buttons(ctx, page); tm_door_buttons(ctx, page); }
    func_005DD434_lifted(ctx);
}

/* A try to join, once a frame. The title waits 30 seconds for everything, and "the room is full" from the host reaches only its page for the internet. */
void func_0047D818_lifted(ppu_context* ctx);
void func_0047D818(ppu_context* ctx)
{
    if (!ours()) { func_0047D818_lifted(ctx); return; }
    const uint32_t page = (uint32_t)ctx->gpr[3], step = vm_read32(page + STEP); np_vlan_quality_t q; uint8_t ip[4];
    if (step - 1u < 3u && back_pressed(ctx, page)) { vm_write8(FULL, 0); vm_write32(page + STEP, (uint32_t)-1); fprintf(stderr, "[lobby] BACK while it joins (step %u)\n", step); fflush(stderr); func_0047D818_lifted(ctx); return; }      /* where the OK of "it did not work" leads (0x0047DDB4): the title hangs up, takes the box away and searches anew */
    if (step == 1u) vm_write8(FULL, 0);
    if ((step == 2u || step == 3u) && vm_read8(FULL)) {      /* two people took the last place at the same time */
        vm_write8(FULL, 0); vm_write32(page + STEP, 0); Frame f(ctx); const uint32_t head = trans(f, 0x139Cu); f.call(0x003CF390u, head, trans(f, 0x139Du), 0x00F16380u, page); return; }      /* its OK cleans up (0x0047DDB4) */
    if (step == 2u) { ip_of(TARGET + 4u, ip); if (np_vlan_quality(ip, &q) && q.state == 4) vm_write32(SINCE, vm_read32(NOW) - 30001u); }      /* nothing gets there: the title's own message now */
    if (tm_join_box(ctx, page, step)) return;      /* the host has not called him yet */
    func_0047D818_lifted(ctx); drain(ctx);
    tm_join_log(step, page);      /* The title's own 30 s for all of it. They are not the cause of "Unable to join" (2026-12-28, a room of 11: the host had answered after 3 to 4 s, the others were not all there after 12 more), and waiting longer alone cures nothing: people who join at the same time wait for each other, and for those who have given up meanwhile */
}

/* A game answers the search. The title keeps what it said first; here it is brought up to date. */
void func_002AEDF0_lifted(ppu_context* ctx);
void func_002AEDF0(ppu_context* ctx)
{
    if (!ours()) { func_002AEDF0_lifted(ctx); return; }
    const uint32_t a = (uint32_t)ctx->gpr[3], d = vm_read32(a + 0xB4u), ip = vm_read32(a + 0x2Cu);
    if (vm_read32(a + 0xB0u) != 0x7Cu || !d || vm_read32(d + R_VERSION) != vm_read32(VERSION) || !sane(d)) return;
    for (uint32_t i = 0; i < count(); i++) {
        const uint32_t g = LIST + i * SIZE; if (vm_read32(g + G_IP) != ip) continue;      /* one PC, one room */
        const uint32_t players = vm_read8(d + R_PLAYERS), most = vm_read8(d + R_MAX), len = vm_read16(d + R_MINUTES), gone = vm_read32(d + R_GONE);
        for (uint32_t k = 0; k < 24u; k += 4) vm_write32(g + G_ADDR + k, vm_read32(a + 0x28u + k));      /* the second half of the address is another one with every room */
        for (uint32_t k = 0; k < 0x3Fu; k++) vm_write8(g + 0x60u + k, vm_read8(d + k));
        for (uint32_t k = 0; k < 0x1Fu; k++) vm_write8(g + 0x1ACu + k, vm_read8(d + R_WORD + k));      /* R_WATCH is at +0x1CA then (tm_watch_seats) */
        vm_write32(g + 0x28u, vm_read8(d + R_MAP)); vm_write32(g + 0x30u, vm_read8(d + R_MODE)); vm_write16(g + G_PLAYERS, (uint16_t)players); vm_write16(g + G_MAX, (uint16_t)most);
        vm_write32(g + 0x44u, vm_read32(d + 0x70u)); vm_write32(g + G_LOCKED, vm_read8(d + R_LOCKED)); vm_write32(g + 0x34u, len << 16 | (len * 60u > gone ? (len * 60u - gone) & 0xFFFFu : 0u)); vm_write32(g + 0x3Cu, vm_read8(d + R_STATE)); vm_write32(g + 0x40u, vm_read32(d + 0x6Cu));
        vm_write32(g + 0x4Cu, players << 1 | (players + 1u >= most ? 1u : 0u)); vm_write8(g + G_OLD, 0); return; }
    func_002AEDF0_lifted(ctx);
}

/* What this PC says about its own room. The title counts computer drivers as players (a room full of them cannot be joined then), and sends a password in clear: its place is wiped first, always, and only then a seat for watchers is written into it. */
void func_002AF1A4_lifted(ppu_context* ctx);
void func_002AF1A4(ppu_context* ctx)
{
    func_002AF1A4_lifted(ctx); drain(ctx); if (!ours()) return;
    uint32_t n = 0; const uint32_t most = vm_read8(ROOM + R_MAX); for (uint32_t i = 0; i + 1u < most && i < TM_DRIVERS; i++) n += (int8_t)vm_read8(OWNER + i) >= 0;      /* the last place is the truck's */
    vm_write8(ROOM + R_PLAYERS, (uint8_t)std::max(n, 1u)); for (uint32_t i = 0; i < 0x20u; i++) vm_write8(ROOM + R_WORD + i, 0);
    vm_write8(ROOM + 0x6Cu, (uint8_t)((vm_read8(ROOM + 0x6Cu) & ~8u) | (tm_cage_on() ? 8u : 0u)));      /* the type is ELECTRIC CAGE; in the title's own word the bit is away for a moment in every picture */
    vm_write8(ROOM + R_SKY, tm_sky_room() | (tm_lock_room() ? TM_LOCK_BIT : 0u)); vm_write8(ROOM + R_WATCH, tm_watch_room()); vm_write8(ROOM + R_LOCKED, tm_door_locked());
}

/* ---- QUICK ONLINE ACTION in the main menu: a row for those who are signed in to Sony's network, locked for everybody since that is gone. ----
 * The title also locks MULTI-PLAYER for one controller (or keyboard and mouse alone) as long as its network is not up, and the cursor jumps over locked rows without a word. Both rows are
 * open, always; what is missing is said when a row is chosen. TM_MENU_ROWS=0: without online play the title's own locks. */
constexpr uint32_t PADS = 0x017B62D4u /* controllers there, counted anew in every frame (003D0E94), after the pages */, NET_STEP = 0x015D4DA0u, NET_WIRE = 0x00F49050u;
static uint32_t s_pads, s_step; static bool s_as_if;      /* what stands there really while the page MULTI-PLAYER is told otherwise */
static bool open_rows() { static const bool v = [] { const char* e = getenv("TM_MENU_ROWS"); return !(e && e[0] == '0'); }(); return v; }
static bool net_up() { return vm_read32(NET_STEP) == 6u && vm_read8(NET_WIRE); }      /* the title's network has started (a thread of its own, up to 3 s when the server is silent) */
/* With a mod on there is no online play (tm_mods.cpp), and one answer is all it takes to have it back: YES turns all mods off and starts the game anew. */
bool tm_mods_on(void); void tm_mods_restart(bool all_off);
static bool s_mods_asked;
static bool ask_mods() { if (!tm_mods_on()) return false; if (!s_mods_asked && tm_ask("A mod is on, so online play is off. Turn all mods off and start again?")) s_mods_asked = true; return true; }
static void mods_answer() { if (!s_mods_asked) return; const int a = tm_ask_state(); if (!a) return; s_mods_asked = false; tm_ask_close(); fprintf(stderr, "[lobby] a mod is on: %s\n", a == 1 ? "all off, once more" : "it stays"); fflush(stderr); if (a == 1) tm_mods_restart(true); }
static const char* const SWITCHED_OFF = "Online play is switched off in the launcher.", * const STARTING = "Online play is still starting.\n\nTry again in a moment.";
/* The bottom line of the main menu: triangle with NETWORK LOG IN or OUT and SELECT with EVENT MANAGER are Sony's network, which is gone. While a network is up the title shows both signs, whether their words are
 * there or not; without one it takes signs and words away itself (0x0048F1A8, the last lines), and that is done here after it in every case. Nothing stands behind them, so no hole is left. Triangle's press is
 * main_triangle. */
static void no_sony(ppu_context* ctx, uint32_t page)
{
    const uint32_t net = vm_read32(NET); if (!net_up() || (net && net != 0x37u && net != 0x38u)) return;      /* the title has done it */
    Frame f(ctx); const uint32_t menu = put(f.local(0), "MainMenu"), legend = put(f.local(0x10), "legend"), none = trans(f, 0);
    f.call(0x005E30CCu, page, menu, legend, put(f.local(0x20), "tri"), 0); f.call(0x005DEBC8u, page, menu, put(f.local(0x30), "legend.lgd3"), none, 0);
    f.call(0x005E30CCu, page, menu, legend, put(f.local(0x40), "btn_select"), 0); f.call(0x005DEBC8u, page, menu, put(f.local(0x50), "legend.lgd4"), none, 0);
}
static void (*s_main_open)(ppu_context*), (*s_main_triangle)(ppu_context*);
static void main_open(ppu_context* ctx) { const uint32_t page = (uint32_t)ctx->gpr[3]; tm_quit_open(ctx, page); s_main_open(ctx); drain(ctx); no_sony(ctx, page); }
static void main_triangle(ppu_context*) {}      /* 0x0048FC10: the log in to Sony's network, or its page when one is in */
void func_0048F1A8_lifted(ppu_context* ctx);
void func_0048F1A8(ppu_context* ctx)      /* once a frame: which rows can be chosen */
{
    const uint32_t page = (uint32_t)ctx->gpr[3]; menu_is_there(); mods_answer(); tm_quit_frame(ctx, page); const uint32_t list = open_rows() || np_vlan_on() ? vm_read32(page + 0x88u) : 0; if (!list) { func_0048F1A8_lifted(ctx); drain(ctx); no_sony(ctx, page); return; }
    const uint8_t row = vm_read8(list + 0x30u); const bool here = row == 1u || row == 2u; if (here) vm_write8(list + 0x30u, 0);      /* the title moves the cursor away from a row it locks */
    func_0048F1A8_lifted(ctx); drain(ctx); Frame f(ctx);
    for (uint32_t i = 1; i < 3u; i++) f.call(0x005CE164u, f.call(0x005D8C24u, list + 4u, i), 4, 0);
    if (here) vm_write8(list + 0x30u, row);
    no_sony(ctx, page);
}
void func_0048FAA4_lifted(ppu_context* ctx);
void func_0048FAA4(ppu_context* ctx)      /* a row is chosen */
{
    if (tm_quit_chosen(ctx, (uint32_t)ctx->gpr[3])) return;
    one_player(); s_page.wanted = 0; const uint32_t list = open_rows() || np_vlan_on() ? vm_read32((uint32_t)ctx->gpr[3] + 0x88u) : 0; const uint8_t row = list ? vm_read8(list + 0x30u) : 0;
    if (row == 1u && !np_vlan_on()) { if (!ask_mods()) tm_notice(SWITCHED_OFF); return; }
    if ((row == 1u || (row == 2u && !open_rows() && vm_read32(PADS) < 2u)) && !net_up()) { tm_notice(STARTING); return; }      /* MULTI-PLAYER would close again at once */
    if (row != 1u) { func_0048FAA4_lifted(ctx); return; }
    const uint32_t ui = vm_read32(UI), was = vm_read32(ui + 0x3A28u), lobby = vm_read32(ui + 0x3AB4u); uint32_t to;
    s_page.wanted = ms(); { Frame f(ctx); f.call(0x003D3494u, ui, 0);      /* as the row for local play under MULTI-PLAYER does (0x004AADFC) */
        if (vm_read32(TYPE) == 1u && vm_read32(NET) == 0x37u) to = lobby;
        else if (!vm_read32(0x0162B43Cu)) { to = vm_read32(ui + 0x3AC0u); s_page.wanted = 0; }      /* this PC has no network: MULTI-PLAYER, which says so */
        else {
            vm_write32(0x0121B688u, 1); vm_write32(0x015F8210u, 1); vm_write32(0x015F8214u, lobby);      /* LAN, and where to go when it is up */
            const bool fresh = !vm_read32(NET); if (fresh) f.call(0x002939BCu, 0x015F8200u); to = vm_read32(ui + (fresh ? 0x3B20u : 0x3B18u)); } }
    vm_write32(0x01651AA4u, vm_read32(0x017B62D4u) < 2u ? 1u : 2u);
    vm_write32(ui + 0x3A28u, to); func_0048FAA4_lifted(ctx); drain(ctx); vm_write32(ui + 0x3A28u, was);      /* the title opens the page of this row */
}

/* ---- The page MULTI-PLAYER (UiMpMenu): the internet (locked for good), ONLINE, and split screen for two to four. ----
 * With one controller and no network the title closes it in its first frame; with one controller and a network it jumps off the row of split screen. Its update asks three numbers for that
 * and for nothing else: it is told that the network is up and two controllers are there. The numbers are put back before it takes its buttons, so whatever a button leads to sees the true
 * ones. The network's two come from threads of its own: AS_IF tells our number from one that arrived in between, and with online play on the step is left alone (a step lost would be a
 * network that never starts). The page is called through its table only: no hook in the lifted code. */
enum { AS_IF = 2 };
static void mp_true()
{
    if (!s_as_if) return;
    s_as_if = false; vm_write32(PADS, s_pads); if (s_step != 6u) vm_write32(NET_STEP, s_step); if (vm_read8(NET_WIRE) == AS_IF) vm_write8(NET_WIRE, 0);
}
static void (*s_mp_open)(ppu_context*), (*s_mp_update)(ppu_context*), (*s_mp_select)(ppu_context*);
/* Split screen with the keyboard and one controller: the keyboard with the mouse is player 1, the controllers are the others, from the choice of the row until the main menu or this page is
 * back (cellPad_keyboard_player). Only when the controllers are one too few for the row; with enough of them the keyboard goes with the first one as ever. TM_KEYBOARD_PLAYER=0: never. */
static bool keyboard_player() { static const bool v = [] { const char* e = getenv("TM_KEYBOARD_PLAYER"); return !(e && e[0] == '0'); }(); return v; }
static uint32_t split_room(uint32_t pads) { const int n = keyboard_player() ? cellPad_controllers() : 0; return n > 0 ? std::max(pads, (uint32_t)std::min(n + 1, 4)) : pads; }      /* how many can play here */
static void one_player() { if (cellPad_keyboard_player(-1)) cellPad_keyboard_player(0); }
/* The main menu, once a frame. After a film or a match the menus are loaded anew and begin with it, black, only to go on to the page that waits (GO_ON: an event 0..11, 12 the training; -1 none,
 * 0x0048F6D8): two who play the story together were one player from there on. It counts once the player has it: half a second without a break, no page waiting. A row chosen before that counts too. */
constexpr uint32_t GO_ON = 0x00F523A0u;
static void menu_is_there()
{
    static uint64_t since, last; const uint64_t now = ms(); if (!since || now > last + 250u || (int32_t)vm_read32(GO_ON) >= 0) since = now;
    last = now; if (now >= since + 500u) one_player();
}
static void mp_open(ppu_context* ctx)
{
    one_player();
    const uint32_t page = (uint32_t)ctx->gpr[3]; s_mp_open(ctx); drain(ctx);
    if (const uint32_t list = vm_read32(page + 0x8Cu); list && !np_vlan_on()) { Frame f(ctx); f.call(0x005F1DB8u, list, 2); }      /* without online play it begins on split screen */
}
static void mp_update(ppu_context* ctx)
{
    mods_answer(); mp_true(); s_pads = vm_read32(PADS); s_step = np_vlan_on() ? 6u : vm_read32(NET_STEP); s_as_if = true;
    vm_write32(PADS, std::max(split_room(s_pads), 2u)); if (s_step != 6u) vm_write32(NET_STEP, 6); if (!vm_read8(NET_WIRE)) vm_write8(NET_WIRE, AS_IF);
    s_mp_update(ctx); drain(ctx); mp_true();
}
static void mp_select(ppu_context* ctx)
{
    mp_true(); const uint32_t list = vm_read32((uint32_t)ctx->gpr[3] + 0x8Cu); const uint8_t row = list ? vm_read8(list + 0x30u) : 0; const char* say = nullptr;
    if (row == 1u && !np_vlan_on() && ask_mods()) return;
    if (row == 1u) say = !np_vlan_on() ? SWITCHED_OFF : !net_up() ? STARTING : nullptr;
    else if (row == 2u) {
        const uint32_t split = vm_read32((uint32_t)ctx->gpr[3] + 0x98u), want = 2u + (split ? std::min<uint32_t>(vm_read8(split + 0x30u), 2u) : 0u), pads = vm_read32(PADS);      /* the row 2, 3 or 4 PLAYERS */
        if (pads < want && split_room(pads) >= want && cellPad_keyboard_player(1)) vm_write32(PADS, want);      /* the title counts them itself at the end of this frame, and gets the same */
        else if (pads < 2u) say = keyboard_player() ? "Split screen needs a controller for player 2.\n\nConnect one. Player 1 plays with the keyboard and the mouse."
                                                    : "Split screen needs a controller for each player.\n\nConnect a second controller. Keyboard and mouse belong to player 1."; }
    if (say) { fprintf(stderr, "[lobby] MULTI-PLAYER, row %u: %.44s\n", row, say); fflush(stderr); tm_notice(say); return; }
    s_mp_select(ctx);
}
void tm_lobby_hook(void)      /* tm_game_pages.cpp: once, when the loader has registered the game's functions */
{
    const auto found = [](uint32_t a, void (*&was)(ppu_context*)) { was = (void (*)(ppu_context*))ppu_lookup_function(a); return was != nullptr; };
    if (!found(0x0048E9F0u, s_main_open) || !found(0x0048FC10u, s_main_triangle)) { fprintf(stderr, "[lobby] the main menu is not where it was: triangle is left alone\n"); fflush(stderr); }      /* both are called through the page's table only (0x00D07124, 0x00D07148) */
    else { ppu_register_function(0x0048E9F0u, main_open); ppu_register_function(0x0048FC10u, main_triangle); tm_quit_hook(); }
    tm_join_hook(); tm_door_hook(); tm_name_hook(); tm_watch_hook(); tm_report_hook(); tm_moves_hook();
    if (!open_rows()) return;
    if (!found(0x004AA088u, s_mp_open) || !found(0x004AA644u, s_mp_update) || !found(0x004AAB08u, s_mp_select)) { fprintf(stderr, "[lobby] the page MULTI-PLAYER is not where it was: left alone\n"); fflush(stderr); return; }
    ppu_register_function(0x004AA088u, mp_open); ppu_register_function(0x004AA644u, mp_update); ppu_register_function(0x004AAB08u, mp_select);
}
