/*
 * Keyboard and mouse: tells cellPad when the player drives or flies (the keys mean other things in menus: W drives, or
 * moves up) and which button does what in the control layout picked in the game's options, and takes the mouse's moves and
 * wheel from the game's window. input.cfg: key.*, drive.*, fly.*, menu.*, mouse_* (cellPad.c).
 */
#include <windows.h>
#include <windowsx.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "ppu_recomp.h"
#include "tm_display.h"
#include "tm_pc_options.h"
#include "tm_perf.h"
#include "tm_music.h"
#include "tm_pointer.h"
#include "../../ps3recomp/libs/input/cellPad.h"
#include "ps3emu/ps3_notice.h"
extern "C" int rsx_live_draw_in_match(void);

extern "C" volatile long g_tm_players_upd;      /* hle_extra.cpp: the game's per-frame update of the players, which a pause or a menu stops */
extern "C" {
extern LRESULT (*rsx_d3d12_msg_hook)(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp, int* done);
}

int tm_text_char(unsigned c, bool again);      /* tm_pc_options_ui.cpp */
bool tm_look_takes(void);                       /* tm_look.cpp */
bool tm_aim_on(void); bool tm_aim_steers(void); /* tm_aim.cpp: the mouse turns sights, guns and steered weapons itself; it steers the Nuke missile or the baby head now */

namespace {
/* What the game keeps: a control layout for each controller (0 classic, 1 right stick gas, 2 race), the match's vehicles, a vehicle's
 * kind (1 car, 2 helicopter), its player and Sweet Tooth's robot in the air; a player's controller (-1: nobody here holds it). */
constexpr uint32_t LAYOUT = 0x00FCAC40, VEHICLES = 0x012BB0F0, V_KIND = 0x94, V_PLAYER = 0x41F0, V_ROBOT_FLIES = 0x8454, V_TYPE = 0x68, V_SPECIAL = 0x2D40 /* its special weapon; what that does: helicopter +0x170, 3 = the gunner's view; rat rocket +0x150, 5 = ridden; gurney +0x148, 6 = ridden */, V_PLACE = 0x3940 /* 4x4, the position in the last row, z up */, P_PAD = 0x9524;
/* What the aimed specials keep: a byte for each local player while the view is through the sight. */
constexpr uint32_t AIMER = 0x00F49624, AIMER_ON = 0x18, V_LIFTS = 0x3D08 /* the coffin's aim is on */;
/* The two turrets on the trailer of the truck (type 909): the player who sits there, one of the 16 (or 0); a player's +0x104 is what V_PLAYER is for a vehicle. */
constexpr uint32_t TRUCK = 909, TURRET[2] = { 0xDD80, 0xEA60 }, PLAYERS = 0x01695380, PLAYER_SIZE = 0x200, PLAYER_PLAYS = 0x104;
volatile bool s_flies, s_heli, s_cockpit, s_rides, s_aims, s_turret, s_lifts /* the coffin is aimed: up and down is for it */;
volatile unsigned s_views;      /* the controllers whose right stick turns a view now: in the air, in a turret (bit = port) */

/* The training's own words for the three layouts: classic, right stick gas, race. Bits 16-23 = LS up down left right, RS up down left right. */
constexpr uint32_t LS_UP = 1u << 16, LS_DOWN = 1u << 17, RS_UP = 1u << 20, RS_DOWN = 1u << 21, L1 = CELL_PAD_CTRL_L1, R1 = CELL_PAD_CTRL_R1, L2 = CELL_PAD_CTRL_L2, R2 = CELL_PAD_CTRL_R2, L3 = CELL_PAD_CTRL_L3, R3 = CELL_PAD_CTRL_R3,
    X = CELL_PAD_CTRL_CROSS, O = CELL_PAD_CTRL_CIRCLE, SQ = CELL_PAD_CTRL_SQUARE, TRI = CELL_PAD_CTRL_TRIANGLE;
constexpr uint32_t k_act[13][3] = {      /* the gas also tilts the left stick forward: the robot takes off with it, the sniper's sight zooms */
    { SQ | LS_UP, RS_UP | LS_UP, R2 | LS_UP }, { RS_DOWN, RS_DOWN, L2 }, { O, O, R1 }, { X, L3, L1 },                    /* gas, reverse, brake, tight turn */
    { SQ | LS_UP, RS_UP | LS_UP | R3, R2 | LS_UP }, { L1 | R1, L1 | R1, L1 | R1 }, { R2, R2, X }, { L2, L2, SQ },        /* turbo, jump, main weapon, sidearm */
    { L1, L1, TRI }, { R1, R1, O }, { TRI, TRI, R3 }, { R3, L3, L3 },                            /* weapon before, after, alternate special, target */
    { LS_DOWN | L3 | R3, LS_DOWN | L3 | R3, LS_DOWN | L3 | R3 } };                                    /* set off the bomb, wheelie */
}
uint32_t tm_mouse_act(int a, int layout) { return a < 0 || a > 12 || layout < 0 || layout > 2 ? 0 : k_act[a][layout]; }      /* for the page CONTROLS (tm_prompts.cpp) */
namespace {
int layout() { const uint32_t v = vm_read32(LAYOUT); return s_heli || v > 2 ? 0 : (int)v; }      /* the helicopter has the classic weapons in all three */
unsigned long long action(int a, unsigned held)
{
    if (a == PAD_ACT_FLYUP || a == PAD_ACT_FLYDOWN) return held == PAD_ACT_ASK ? 0 : (a == PAD_ACT_FLYUP ? RS_UP : RS_DOWN) | (s_cockpit ? L2 : 0u);
    if (a < 0 || a > 12) return 0;
    const int l = layout(); uint32_t b = k_act[a][l]; if (held == PAD_ACT_ASK) return a == PAD_ACT_TURBO ? 0 : b;
    if (s_rides) { if (a == PAD_ACT_GAS || a == PAD_ACT_TURBO) return RS_UP; if (a == PAD_ACT_REVERSE || a == PAD_ACT_BRAKE) return RS_DOWN; }      /* faster, slower; the mouse steers */
    if (s_aims) { if (a == PAD_ACT_GAS) return LS_UP; if (a == PAD_ACT_REVERSE) return LS_DOWN; }      /* it stands still while it aims, and the left stick zooms */
    if (s_aims || s_rides) b &= ~(LS_UP | LS_DOWN);      /* here the left stick zooms, or steers */
    static ULONGLONG back; const ULONGLONG now = GetTickCount64(); if (a == PAD_ACT_REVERSE) back = now;
    if (a == PAD_ACT_TURBO && now - back < 60) {      /* turbo while reversing: the reverse turbo */
        if (l != 2) return R3;
        const unsigned t = held / 60; return t == 0 || t == 2 ? (unsigned long long)L2 << 32 : L2; }
    if (a == PAD_ACT_TURBO && l != 1) {      /* twice on the gas, then held: also when the gas is down already */
        const unsigned t = held / 60; if (t == 0 || t == 2) return (unsigned long long)(uint16_t)b << 32; }
    return b;
}
/* A player has a page with buttons before him while the match goes on: the menu of an online match with what opens from it, or RESPAWN.
 * The match's pages stand in a stack for each player, the top one counts. The page, 0 = none. */
uint32_t page_of(uint32_t player)
{
    const auto there = [](uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; };
    uint32_t ui = vm_read32(0x00F52C18); if (!ui) ui = vm_read32(0x00F52D94);      /* the pages of an online match, of one at home */
    const uint32_t depth = there(ui) ? vm_read32(ui + 0x2A14 + 4 * player) : 0, page = depth - 1 < 10 ? vm_read32(ui + 0x14 + 40 * player + 4 * depth) : 0;
    switch (there(page) ? vm_read32(page) : 0) {      /* its class: in-game menu, the same in mode 7, event menu, complaint, RESPAWN */
    case 0x00D06810: case 0x00D08E38: case 0x00D05898: case 0x00D06990: case 0x00D06910: return page;
    case 0x00D06590: case 0x00D06610: case 0x00D06690: case 0x00D08D38: case 0x00D08DB8: return page;      /* EXIT GAME?, RESTART GAME?: online the match goes on behind them */
    case 0x00D084D0: case 0x00D06508: case 0x00D08558: return vm_read8(page + 0x99) || vm_read8(page + 0x9A) ? page : 0;      /* a box, while it takes an answer */
    case 0x00D085E0: return vm_read8(page + 0xA1) || vm_read8(page + 0xA2) ? page : 0; }
    return 0;
}
bool page_open() { return page_of(0) != 0; }      /* player 1's */
bool runs()      /* the match goes on */
{
    static long last; static ULONGLONG at; const ULONGLONG now = GetTickCount64(); const long n = g_tm_players_upd;
    if (n != last) { last = n; at = now; }
    return at && now - at < 250;
}
int driving(void)
{
    const int d = runs() && !tm_pc_options_is_open() && !page_open();
    static int said = -1; if (said != d) { said = d; static int c; if (c++ < 40) { fprintf(stderr, "[keys] %s\n", d ? "driving" : "menus"); fflush(stderr); } }
    const uint32_t v = vm_read32(LAYOUT);
    const int direct = tm_aim_on() ? PAD_DRIVE_DIRECT : 0;
    return !d ? 0 : s_flies ? PAD_DRIVE_FLIES | PAD_DRIVE_MOUSE_Y | (s_cockpit ? direct : 0) : s_rides ? PAD_DRIVE_CAR | PAD_DRIVE_RIDES | direct : s_aims ? PAD_DRIVE_CAR | PAD_DRIVE_MOUSE_Y | PAD_DRIVE_AIMS | direct : s_turret ? PAD_DRIVE_CAR | PAD_DRIVE_MOUSE_Y | direct
        : PAD_DRIVE_CAR | (tm_look_takes() ? PAD_DRIVE_LOOK : 0) | (v != 1 && !(s_lifts && direct) ? PAD_DRIVE_MOUSE_UP : 0);      /* 1: the right stick is the gas */
}

/* A story scene (the flight before a match) or a film plays, and CROSS skips it, or asks whether to: ENTER and ESC do the same. While the question is up ESC says no, as in every
 * dialog. LEVEL + 1C6C: 5 = the level's scene, 2 = the match; + 1D24: the scene is over or skipped. FILM: the title's film script is there. TM_SKIP_KEYS=0: SPACE only. */
int skips(void)
{
    static const bool off = getenv("TM_SKIP_KEYS") && getenv("TM_SKIP_KEYS")[0] == '0'; if (off || tm_pc_options_is_open() || tm_pointer_ours()) return 0;
    constexpr uint32_t LEVEL = 0x00F3EB44, FILM = 0x0193EAA9; const uint32_t level = vm_read32(LEVEL);
    const int s = level > 0x10000u && level < 0xC0000000u && vm_read32(level + 0x1C6C) == 5 && !vm_read32(level + 0x1D24) ? PAD_SKIP_ENTER | PAD_SKIP_ESC : vm_read8(FILM) ? PAD_SKIP_ESC : 0;
    static int said; if (s != said) { said = s; static int c; if (c++ < 60) { fprintf(stderr, "[keys] %s\n", s == PAD_SKIP_ESC ? "a film plays" : s ? "a story scene plays" : "no scene plays"); fflush(stderr); } }
    return s;
}

/* For the controllers (cellPad.h): a match is there, a paused one too; whose right stick turns a view; somebody's controller is gone. */
int a_match(void) { return rsx_live_draw_in_match(); }
/* The player's own layout of the controller (input.cfg pad.*) counts for this one: he drives or flies, and no page takes his buttons (a page's +54: a bit for each controller), no scene waits for CROSS. */
int port_drives(u32 port)
{
    if (!runs() || tm_pc_options_is_open() || skips()) return 0; if (!port) return !page_open();
    for (uint32_t k = 0; k < 4; k++) if (const uint32_t page = page_of(k); page && (vm_read8(page + 0x54u) >> port & 1)) return 0;
    return 1;
}
int a_view(u32 port) { return (s_views >> port) & 1; }
int a_lost(u32 port)
{
    constexpr uint32_t TYPE = 0x0156CF08, STATE = 0x015F8208;      /* 1 LAN, 2 internet; 0: the title's network is shut down (tm_online.cpp) */
    if (!a_match() || (vm_read32(STATE) && vm_read32(TYPE) - 1u < 2u)) return 0;      /* an online match goes on without him */
    char s[160]; snprintf(s, sizeof s, port && cellPad_keyboard_player(-1) ? "Player %u's controller is gone.\n\nConnect it again%s." : "Controller %u is gone.\n\nConnect it again%s.", port + 1, port ? ". Until then the others can use the menu" : " or use the keyboard");
    ps3_notice(s); return driving() != 0;      /* START pauses the match, and would end a pause */
}

bool s_clipped;
void let_go() { if (s_clipped) { ClipCursor(nullptr); s_clipped = false; } }
void keep_in(HWND w)      /* while the mouse aims: the pointer stays over the game, so that a click does not land in another window */
{
    if (!cellPad_mouse_taken() || GetForegroundWindow() != w) { let_go(); return; }
    RECT r; if (!GetClientRect(w, &r)) return;
    MapWindowPoints(w, nullptr, (POINT*)&r, 2); InflateRect(&r, -2, -2); ClipCursor(&r); s_clipped = true;
}
bool whole_screen(HWND w)      /* with a title bar it is a window, also a maximised one on a screen without a taskbar */
{
    RECT r; MONITORINFO m = { sizeof m }; GetWindowRect(w, &r);
    return !(GetWindowLongPtrA(w, GWL_STYLE) & WS_CAPTION) && GetMonitorInfoA(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &m) && r.left <= m.rcMonitor.left && r.top <= m.rcMonitor.top && r.right >= m.rcMonitor.right && r.bottom >= m.rcMonitor.bottom;
}
/* Window <-> borderless over the whole screen the window is on (Alt+Enter, F11, the options page). The renderer follows the size. */
constexpr UINT SCREEN_MSG = WM_APP + 0x54;      /* 0 a window, 1 the whole screen, 2 to another screen (its HMONITOR), 3 a window of this size (width, height; 0 = three quarters of the screen) */
HWND s_window;
int s_ww, s_wh; const int s_wn = sscanf(getenv("PS3_WINDOW") ? getenv("PS3_WINDOW") : "", "%dx%d", &s_ww, &s_wh);      /* the size of the window the player has chosen; 0 = none */
static RECT s_pulled;      /* its inside before somebody pulled at its edges */
WINDOWPLACEMENT was = { sizeof was };           /* the window before it covered the screen */
void window_size(HWND w, HMONITOR on, int cw, int ch, UINT how)      /* in the middle of that screen, never larger than the desktop leaves room for */
{
    MONITORINFO m = { sizeof m }; if (!GetMonitorInfoA(on, &m)) return;
    const int sw = m.rcWork.right - m.rcWork.left, sh = m.rcWork.bottom - m.rcWork.top;
    if (cw <= 0 || ch <= 0) { cw = (m.rcMonitor.right - m.rcMonitor.left) * 3 / 4; ch = (m.rcMonitor.bottom - m.rcMonitor.top) * 3 / 4; }
    RECT r = {}; AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow(w)); const int fw = r.right - r.left, fh = r.bottom - r.top;      /* its frame */
    if (cw > sw - fw) { ch = ch * (sw - fw) / cw; cw = sw - fw; } if (ch > sh - fh) { cw = cw * (sh - fh) / ch; ch = sh - fh; }
    SetWindowPos(w, HWND_NOTOPMOST, m.rcWork.left + (sw - cw - fw) / 2, m.rcWork.top + (sh - ch - fh) / 2, cw + fw, ch + fh, how);
}
void screen_move(HWND w, HMONITOR to)
{
    MONITORINFO m = { sizeof m }; if (!GetMonitorInfoA(to, &m)) return; const RECT& r = m.rcMonitor;
    if (whole_screen(w)) { was.showCmd = 0; SetWindowPos(w, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, 0); }      /* its window is made anew there */
    else { if (IsZoomed(w)) ShowWindow(w, SW_RESTORE); GetClientRect(w, &m.rcWork); window_size(w, to, m.rcWork.right, m.rcWork.bottom, 0); }
}
void screen_switch(HWND w, bool full)
{
    if (full == whole_screen(w)) return;
    MONITORINFO m = { sizeof m }; if (!GetMonitorInfoA(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &m)) return;
    if (full) {
        was.length = sizeof was; GetWindowPlacement(w, &was);
        SetWindowLongPtrA(w, GWL_STYLE, WS_POPUP | WS_VISIBLE);
        SetWindowPos(w, HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left, m.rcMonitor.bottom - m.rcMonitor.top, SWP_FRAMECHANGED);
    } else {
        SetWindowLongPtrA(w, GWL_STYLE, WS_OVERLAPPEDWINDOW | WS_VISIBLE);
        if (was.showCmd) { SetWindowPlacement(w, &was); SetWindowPos(w, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED); }
        else window_size(w, MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), s_ww, s_wh, SWP_FRAMECHANGED);      /* started over the whole screen, or moved to another one */
    }
    fprintf(stderr, "[screen] %s\n", full ? "the whole screen" : "a window"); fflush(stderr);
}
bool s_moves;      /* the mouse's moves have arrived at least once */
HWND s_raw;        /* the window they are sent to */
int s_pointer;     /* the pointer moved over the window that often while no such move has arrived */
constexpr UINT MOVED_MSG = WM_APP + 0x55;
void ask_for_moves(HWND w)      /* the mouse as counts: no pointer speed, no edge of the screen; only while the game is in front */
{
    const RAWINPUTDEVICE d = { 1, 2, 0, w }; s_raw = w;
    if (!RegisterRawInputDevices(&d, 1, sizeof d)) fprintf(stderr, "[keys] no raw mouse input (error %lu)\n", GetLastError());
}
void on_move(LPARAM lp)
{
    RAWINPUT in; UINT n = sizeof in; if (!s_moves) { s_moves = true; fprintf(stderr, "[keys] the mouse moves\n"); fflush(stderr); }
    if (GetRawInputData((HRAWINPUT)lp, RID_INPUT, &in, &n, sizeof(RAWINPUTHEADER)) != (UINT)-1 && in.header.dwType == RIM_TYPEMOUSE) {
        const RAWMOUSE& m = in.data.mouse; static LONG px, py; static bool places;
        if (!(m.usFlags & MOUSE_MOVE_ABSOLUTE)) { places = false; cellPad_mouse_move(m.lLastX, m.lLastY); }
        else {      /* remote desktop, a virtual PC, a pen: places from 0 to 65535 over the screen, or over all of them. How far it is from the last one. TM_MOUSE_PLACES=1; without it they count for nothing, as before */
            static const bool off = !getenv("TM_MOUSE_PLACES") || getenv("TM_MOUSE_PLACES")[0] != '1'; const bool all = (m.usFlags & MOUSE_VIRTUAL_DESKTOP) != 0;
            const LONG x = MulDiv(m.lLastX, GetSystemMetrics(all ? SM_CXVIRTUALSCREEN : SM_CXSCREEN), 65535), y = MulDiv(m.lLastY, GetSystemMetrics(all ? SM_CYVIRTUALSCREEN : SM_CYSCREEN), 65535);
            if (places && !off) cellPad_mouse_move(x - px, y - py);
            if (!places) { static int said; if (!said++) { fprintf(stderr, "[keys] the mouse sends places (remote desktop, a virtual PC or a pen)\n"); fflush(stderr); } }
            places = true; px = x; py = y; } }
    static ULONGLONG at; const ULONGLONG t = GetTickCount64(); if (t - at > 100) { at = t; PostMessageA(s_window, MOVED_MSG, 0, 0); }
}
/* The moves come to a thread of their own: the window's thread draws the picture and would hand them over in lumps, and the view that follows the hand would stutter. */
DWORD WINAPI mouse_thread(void*)
{
    const HWND w = CreateWindowExA(0, "Message", nullptr, 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr); if (!w) { ask_for_moves(s_window); return 0; }
    ask_for_moves(w); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    for (MSG m; GetMessageA(&m, nullptr, 0, 0) > 0; DispatchMessageA(&m)) if (m.message == WM_INPUT) on_move(m.lParam);      /* DefWindowProc cleans up after it */
    return 0;
}
void who_has_the_mouse(HWND w)      /* a wheel, a click or the pointer came, a move never did: say where Windows sends the raw input, and take it at the window */
{
    static int c; if (s_moves || c++ >= 3) return;
    RAWINPUTDEVICE d[16]; UINT n = 16; const UINT k = GetRegisteredRawInputDevices(d, &n, sizeof d[0]);
    fprintf(stderr, "[keys] no mouse move has arrived so far; raw input is registered for");
    for (UINT i = 0; k != (UINT)-1 && i < k; i++) fprintf(stderr, " %u/%u flags 0x%lX window %p,", d[i].usUsagePage, d[i].usUsage, d[i].dwFlags, (void*)d[i].hwndTarget);
    fprintf(stderr, " ours is %p\n", (void*)s_raw); fflush(stderr); if (s_pointer >= 50) ask_for_moves(w);
}
LRESULT on_msg(HWND w, UINT msg, WPARAM wp, LPARAM lp, int* done)
{
    s_window = w; { LRESULT r = 0; if (tm_pointer_msg(w, msg, wp, lp, &r)) { *done = 1; return r; } }      /* the mouse on our own pages */
    tm_display_msg(w, msg, wp);
    if (msg == SCREEN_MSG) {
        if (wp == 2) screen_move(w, (HMONITOR)lp); else if (wp != 3) screen_switch(w, wp != 0);
        else { s_ww = LOWORD(lp); s_wh = HIWORD(lp); if (!whole_screen(w)) { if (IsZoomed(w)) ShowWindow(w, SW_RESTORE); window_size(w, MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), s_ww, s_wh, 0); } }
        *done = 1; return 0; }
    if ((msg == WM_SYSKEYDOWN && wp == VK_RETURN) || (msg == WM_KEYDOWN && wp == VK_F11)) {
        if (!((lp >> 30) & 1)) screen_switch(w, !whole_screen(w));
        *done = 1; return 0;
    }
    if (msg == WM_SYSCHAR && wp == VK_RETURN) { *done = 1; return 0; }      /* no beep */
    if ((msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN) && !(lp & (1 << 29)) && !((lp >> 30) & 1) && (tm_perf_key((int)wp) || tm_music_key((int)wp))) { *done = 1; return 0; }      /* not with Alt: Alt+F10 belongs to the recorder of the graphics card */
    static bool listens;
    if (!listens && msg != WM_NCCREATE && msg != WM_GETMINMAXINFO && msg != WM_NCDESTROY && msg != WM_DESTROY) {
        listens = true; const HANDLE h = CreateThread(nullptr, 0, mouse_thread, nullptr, 0, nullptr); if (h) CloseHandle(h); else ask_for_moves(w); }
    switch (msg) {
    case WM_INPUT: on_move(lp); break;
    case MOVED_MSG: keep_in(w); *done = 1; return 0;
    case WM_LBUTTONDOWN: who_has_the_mouse(w); break;
    case WM_MOUSEMOVE: if (!s_moves && ++s_pointer == 50) who_has_the_mouse(w); break;
    case WM_MOUSEWHEEL: who_has_the_mouse(w); cellPad_mouse_wheel(GET_WHEEL_DELTA_WPARAM(wp)); *done = 1; return 0;
    case WM_KEYDOWN: if (wp == VK_ESCAPE) { *done = 1; return 0; } break;    /* pause or back, no longer the end of the program (that is Alt+F4) */
    case WM_CHAR: if (tm_text_char((unsigned)wp, (lp >> 30) & 1)) { *done = 1; return 0; } break;      /* a text field of the title is up */
    case WM_SYSKEYDOWN: if (wp == VK_MENU || wp == VK_F10) { *done = 1; return 0; } break;       /* Alt alone does not stop the game for a window menu */
    case WM_SYSKEYUP: if (wp == VK_MENU || wp == VK_F10) { *done = 1; return 0; } break;
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT && (whole_screen(w) || cellPad_mouse_taken())) { SetCursor(nullptr); *done = 1; return TRUE; } break;
    case WM_ACTIVATE: if (LOWORD(wp) == WA_INACTIVE) let_go(); break;
    case WM_ENTERSIZEMOVE: GetClientRect(w, &s_pulled); break;
    case WM_EXITSIZEMOVE: { RECT r; if (GetClientRect(w, &r) && (r.right != s_pulled.right || r.bottom != s_pulled.bottom)) { s_ww = r.right; s_wh = r.bottom; tm_display_pulled(s_ww, s_wh); } break; }
    case WM_KILLFOCUS: case WM_DESTROY: let_go(); break;
    }
    return 0;
}
}   // namespace

bool tm_mouse_drives(void) { return !(s_flies || s_rides || s_aims || s_turret); }      /* player 1 sits in a plain car: the mouse turns the view (tm_look.cpp) */
bool tm_mouse_page(void) { return tm_pc_options_is_open() || page_open(); }      /* a page is before him while the match may go on: there the mouse turns nothing */

/* From the options page (any thread). */
HWND tm_screen_window(void) { return s_window; }
void tm_screen_set(bool full) { if (s_window) PostMessageA(s_window, SCREEN_MSG, full ? 1 : 0, 0); }
int tm_screen_full(void) { return s_window ? whole_screen(s_window) : -1; }
void tm_screen_move(HMONITOR to) { if (s_window) PostMessageA(s_window, SCREEN_MSG, 2, (LPARAM)to); }
void tm_window_size(int w, int h) { if (s_window) PostMessageA(s_window, SCREEN_MSG, 3, MAKELPARAM(w, h)); }

void tm_mouse_players(void)      /* with every update of the players, on the game's thread: does player 1 drive or fly? */
{
    unsigned views = 0;
    static int at; bool flies = false, heli = false, cockpit = false, rides = false, aims = false, lifts = false; static const bool log_pos = getenv("TM_POS_LOG") != nullptr;
    for (int i = 0; i < 16; i++) {
        const int k = (at + i) & 15; const uint32_t v = vm_read32(VEHICLES + 4u * (uint32_t)k); if (v < 0x10000u || v >= 0xC0000000u) continue;
        const uint32_t p = vm_read32(v + V_PLAYER); if (p < 0x10000u || p >= 0xC0000000u || vm_read32(p + P_PAD) != 0) continue;
        const uint32_t type = vm_read32(v + V_TYPE); heli = vm_read8(v + V_KIND) == 2; flies = heli || ((type == 905 || type == 922) && vm_read8(v + V_ROBOT_FLIES)); at = k;
        cockpit = heli && vm_read32(v + V_SPECIAL + 0x170) == 3; rides = (type == 918 && vm_read32(v + V_SPECIAL + 0x150) == 5) || (type == 917 && vm_read32(v + V_SPECIAL + 0x148) == 6);
        rides |= tm_aim_steers(); lifts = type == 919 && vm_read8(v + V_LIFTS);
        { const uint32_t a = vm_read32(AIMER); aims = a >= 0x10000u && a < 0xC0000000u && vm_read8(a + AIMER_ON); if (aims) rides = false; }
        if (log_pos) {      /* testing: where the car is and which way it points, four times a second */
            static ULONGLONG said; const ULONGLONG t = GetTickCount64();
            if (t - said >= 250) { said = t; float f[16]; for (int j = 0; j < 16; j++) { const uint32_t u = vm_read32(v + V_PLACE + 4u * (uint32_t)j); memcpy(&f[j], &u, 4); }
                float c[16]; for (int j = 0; j < 16; j++) { const uint32_t u = vm_read32(0x011AEA00u + 4u * (uint32_t)j); memcpy(&c[j], &u, 4); }      /* the camera */
                fprintf(stderr, "[pos] %llu type %u at %.1f %.1f %.1f x %.2f %.2f %.2f y %.2f %.2f %.2f view %u cam %.2f %.2f %.2f, %.2f %.2f %.2f, %.2f %.2f %.2f\n", t, type, f[12], f[13], f[14], f[0], f[1], f[2], f[4], f[5], f[6], vm_read32(v + V_SPECIAL + (type == 918 ? 0x150u : type == 917 ? 0x148u : 0x170u)), c[0], c[1], c[2], c[4], c[5], c[6], c[8], c[9], c[10]); fflush(stderr); } }
        break;
    }
    bool turret = false;      /* in somebody's truck he aims with the right stick, up and down too */
    for (uint32_t i = 0; i < 16; i++) {
        const uint32_t v = vm_read32(VEHICLES + 4u * i); if (v < 0x10000u || v >= 0xC0000000u) continue;
        const uint32_t type = vm_read32(v + V_TYPE), by = vm_read32(v + V_PLAYER);
        if ((vm_read8(v + V_KIND) == 2 || ((type == 905 || type == 922) && vm_read8(v + V_ROBOT_FLIES))) && by >= 0x10000u && by < 0xC0000000u && vm_read32(by + P_PAD) < 4u) views |= 1u << vm_read32(by + P_PAD);
        if (type != TRUCK) continue;
        for (const uint32_t seat : TURRET) { const uint32_t who = vm_read32(v + seat); if (who - PLAYERS >= 16 * PLAYER_SIZE) continue;
            const uint32_t p = vm_read32(who + PLAYER_PLAYS); if (p < 0x10000u || p >= 0xC0000000u) continue;
            const uint32_t pad = vm_read32(p + P_PAD); turret |= pad == 0; if (pad < 4u) views |= 1u << pad; } }
    s_views = views;
    static const bool log_all = log_pos && getenv("TM_POS_LOG")[0] == '2';
    if (log_all) {      /* testing, online play: every car, ten times a second (the clock is the same in both copies on one PC) */
        static ULONGLONG said; const ULONGLONG t = GetTickCount64();
        if (t - said >= 100) { said = t;
            for (int k = 0; k < 16; k++) { const uint32_t v = vm_read32(VEHICLES + 4u * (uint32_t)k); if (v < 0x10000u || v >= 0xC0000000u) continue;
                const uint32_t p = vm_read32(v + V_PLAYER); float f[3]; for (int j = 0; j < 3; j++) { const uint32_t u = vm_read32(v + V_PLACE + 48u + 4u * (uint32_t)j); memcpy(&f[j], &u, 4); }
                fprintf(stderr, "[car] %llu %d pad %d type %u at %.2f %.2f %.2f\n", t, k, p < 0x10000u || p >= 0xC0000000u ? -9 : (int)vm_read32(p + P_PAD), vm_read32(v + V_TYPE), f[0], f[1], f[2]); }
            fflush(stderr); } }
    if (flies != s_flies) { static int c; if (c++ < 40) { fprintf(stderr, "[keys] %s\n", flies ? "flying" : "on the ground"); fflush(stderr); } }
    if (rides != s_rides || aims != s_aims || turret != s_turret) { static int c; if (c++ < 40) { fprintf(stderr, "[keys] %s\n", rides ? "riding" : aims ? "aiming" : turret ? "in a turret" : "driving again"); fflush(stderr); } }
    s_lifts = lifts; s_rides = rides; s_aims = aims; s_turret = turret; s_heli = heli; s_flies = flies; s_cockpit = cockpit;
}

void tm_mouse_install(void)
{
    const char* e = getenv("TM_KEYS"); if (e && e[0] == '0') return;      /* 0 = the plain keyboard map of before, Esc ends the program */
    cellPad_driving_hook = driving; cellPad_skip_hook = skips; cellPad_action_hook = action; rsx_d3d12_msg_hook = on_msg;
    cellPad_port_drives_hook = port_drives; cellPad_match_hook = a_match; cellPad_view_hook = a_view; cellPad_lost_hook = a_lost;
}
