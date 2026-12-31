// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The buttons of somebody who watches a match (tm_watch.cpp). The same on every controller, whatever layout he drives with; the keys that stand for them are in cellPad.c (pad_watch_keys).
 *   R1 / L1 (E, Q) next and previous player    triangle (C) CHASE, CLOSE, WIDE, ORBIT    square (V) FREE CAMERA    cross (SPACE) the director    arrows up, right, down, left (1 to 4) leaderboard, names, kill feed, plate
 *   SELECT (M) the map: large, small in a corner, away
 *   R3 (H) clean picture: everything away, and as it was    circle (I) shows the keys    START (ESC) the match's menu, the title's own
 *   right stick (mouse) around the car, R2 / L2 (wheel) nearer and farther. FREE: left stick (W A S D) flies, right stick (mouse) looks, R2 / L2 (R, F) up and down, L3 held (SHIFT) fast
 */
#include <atomic>
#include <string>
#include <thread>
#include "tm_watch.h"
#include "tm_watch_in.h"
#include "tm_pc_options.h"
#include "../../ps3recomp/libs/input/cellPad.h"
std::string tm_setting(const char* key); bool tm_setting_set(const char* key, const std::string& val);      /* tm_pc_options_ui.cpp */
bool tm_mouse_page(void);      /* tm_mouse.cpp: a page is open over the match */
using namespace tm_watch_in;

namespace {
std::atomic<unsigned> s_shown{ SHOW_ALL }, s_hints; std::atomic<bool> s_clean, s_changed; std::atomic<uint64_t> s_sticks;      /* six bytes, and L3 */

int report(u32 port, u16 b, const u8 sticks[6])      /* the thread that reads the controllers, once a report */
{
    static u16 was; if (port) return 0; const bool on = tm_watch_view() && !last_picture() && !tm_mouse_page(); static bool on_was; const u16 hit = on && on_was ? b & ~was : 0; was = b; on_was = on; { uint64_t s = 0x8080808000000000ull; if (on) { s = 0; for (int i = 0; i < 6; i++) s = s << 8 | sticks[i]; s = s << 16 | (b & CELL_PAD_CTRL_L3 ? 1u : 0u); } s_sticks = s; } if (!on) return 0;      /* what was down when a page closed says nothing */
    if (hit & CELL_PAD_CTRL_R1) ask_step(1); if (hit & CELL_PAD_CTRL_L1) ask_step(-1); if (hit & CELL_PAD_CTRL_TRIANGLE) ask_way(); if (hit & CELL_PAD_CTRL_SQUARE) ask_free(); if (hit & CELL_PAD_CTRL_CROSS) ask_director();
    static const struct { u16 button; unsigned show; } T[] = { { CELL_PAD_CTRL_UP, SHOW_BOARD }, { CELL_PAD_CTRL_RIGHT, SHOW_NAMES }, { CELL_PAD_CTRL_DOWN, SHOW_FEED }, { CELL_PAD_CTRL_LEFT, SHOW_PLATE } };
    for (const auto& t : T) if (hit & t.button) { if (s_clean.exchange(false)) s_shown |= t.show; else s_shown ^= t.show; s_changed = true; }      /* out of the clean picture: this one is wanted */
    if (hit & CELL_PAD_CTRL_SELECT) { const unsigned n = s_clean.exchange(false) ? 0u : (unsigned)s_shown & (SHOW_MAP | SHOW_BIG_MAP); s_shown = ((unsigned)s_shown & ~(SHOW_MAP | SHOW_BIG_MAP)) | (n & SHOW_BIG_MAP ? SHOW_MAP : n ? 0u : (unsigned)SHOW_BIG_MAP); s_changed = true; }
    if (hit & CELL_PAD_CTRL_R3) s_clean = !s_clean; if (hit & CELL_PAD_CTRL_CIRCLE) { if (s_clean.exchange(false)) {} s_hints++; }
    return 1;
}
}   // namespace

unsigned tm_watch_in::shown() { return s_clean ? 0 : (unsigned)s_shown; }
unsigned tm_watch_in::hints_asked() { return s_hints; }
Sticks   tm_watch_in::sticks()
{
    const uint64_t s = s_sticks; const auto a = [&](int i) { return std::clamp(((int)(s >> (56 - 8 * i) & 255) - 128) / 127.0f, -1.0f, 1.0f); }; const auto t = [&](int i) { return (float)(s >> (56 - 8 * i) & 255) / 255.0f; };
    if (!s) return {}; return { a(0), -a(1), a(2), -a(3), t(5) - t(4), (s & 1) != 0 };
}
void     tm_watch_in::keys_hook() { cellPad_set_watch_hook(report); }
void     tm_watch_in::keys_frame(bool view)      /* the title's thread. What he has switched on stays for the next time (Calypso.json) */
{
    static bool was; if (view && !was) { s_clean = false; const std::string v = tm_setting("watchShow"); if (!v.empty()) s_shown = (unsigned)atoi(v.c_str()) & (SHOW_ALL | SHOW_MAP); else s_shown &= ~SHOW_BIG_MAP; } was = view;
    if (s_changed.exchange(false)) { const std::string v = std::to_string((unsigned)s_shown & (SHOW_ALL | SHOW_MAP)); std::thread([v] { tm_setting_set("watchShow", v); }).detach(); fprintf(stderr, "[watch] shows %s%s\n", v.c_str(), (unsigned)s_shown & SHOW_BIG_MAP ? ", the map" : ""); fflush(stderr); }
}
