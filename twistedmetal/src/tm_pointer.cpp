// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The mouse as a pointer: on the program's own pages (PC SETTINGS and what lies over it, the dialogs, the question after a change of the screen) and in the
 * game's own menus, whose half is tm_menu_pointer.cpp. A move chooses what lies under the arrow, a click does it, the wheel goes up and down, the right
 * button goes back. The arrow shows while the mouse moves and goes two seconds later; in a match there is none.
 *
 * The window's thread is the renderer's: it only takes down what the mouse does and never waits for the pages, whose lock the game's thread holds while it
 * draws one. The game's thread does what was taken down: on our pages with the next report of the pad (tm_page_point, tm_page_press), in its menus when the
 * page says which row is chosen (tm_pointer_menu).
 */
#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <vector>
#include "tm_pointer.h"
#include <windowsx.h>
#include "tm_page.h"
#include "../../ps3recomp/libs/input/cellPad.h"

namespace {
std::mutex s_mx; std::vector<TmDid> s_did;               /* x, y: parts of the window. The lock is held for a line or two only */
std::atomic<ULONGLONG> s_up, s_menu, s_down, s_let;             /* when something of ours, a menu of the game's was last on the screen, the left button went down; 0 = it is not. s_let: when it was let go */
std::atomic<int> s_reports, s_gap; std::atomic<bool> s_long, s_drives;
bool lately(const std::atomic<ULONGLONG>& at) { const ULONGLONG t = at; return t && GetTickCount64() - t < 300; }      /* a game that stands still has no pointer */
bool live() { return lately(s_up) || (lately(s_menu) && !s_drives); }

/* ---- the window's thread ---- */

constexpr UINT_PTR TIMER = 0x7C01; constexpr ULONGLONG STAYS = 2000;
HCURSOR s_arrow; int s_size; bool s_shown; ULONGLONG s_moved;

/* The arrow of the approved drawing as a cursor of Windows': it follows the hand at once, whatever the frame rate. s: how many pixels a unit of the drawing has. */
HCURSOR make_arrow(float s)
{
    static const float q[7][2] = { { 0, 0 }, { 0, 21 }, { 5, 16.4f }, { 8.6f, 24.4f }, { 12, 22.9f }, { 8.5f, 15.1f }, { 15.2f, 15.1f } };
    const int m = (int)std::ceil(s) + 1, W = (int)std::ceil(15.2f * s) + 2 * m, H = (int)std::ceil(24.4f * s) + 2 * m;      /* m: room for the outline; the point is at m, m */
    BITMAPINFO bi = {}; bi.bmiHeader = { sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB }; uint32_t* px = nullptr; const HDC dc = GetDC(nullptr);
    const HBITMAP color = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&px, nullptr, 0); ReleaseDC(nullptr, dc);
    const std::vector<uint8_t> ones((size_t)((W + 15) / 16 * 2 * H), 0xFF); const HBITMAP mask = CreateBitmap(W, H, 1, 1, ones.data()); HCURSOR c = nullptr;
    if (color && mask) {
        for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
            const float u = (x + 0.5f - m) / s, v = (y + 0.5f - m) / s; float d = 1e9f; bool in = false;
            for (int i = 0, j = 6; i < 7; j = i++) {
                const float ax = q[j][0], ay = q[j][1], bx = q[i][0] - ax, by = q[i][1] - ay, t = std::clamp(((u - ax) * bx + (v - ay) * by) / (bx * bx + by * by), 0.0f, 1.0f);
                d = std::min(d, std::hypot(u - ax - t * bx, v - ay - t * by)); if ((q[i][1] > v) != (ay > v) && u < bx * (v - ay) / by + ax) in = !in; }
            const float edge = std::clamp((0.75f - d) * s + 0.5f, 0.0f, 1.0f), a = in ? 1.0f : edge; uint32_t rgb = 0;      /* an outline 1.5 units wide */
            for (int b = 0; b < 24; b += 8) rgb |= (uint32_t)(((0x120806 >> b) & 255) * edge + ((0xF4EDE4 >> b) & 255) * (1 - edge) + 0.5f) << b;
            px[y * W + x] = a > 0 ? (uint32_t)(a * 255 + 0.5f) << 24 | (in ? rgb : 0x120806u) : 0; }
        GdiFlush(); ICONINFO ii = { FALSE, (DWORD)m, (DWORD)m, mask, color }; c = (HCURSOR)CreateIconIndirect(&ii); }
    if (color) DeleteObject(color); if (mask) DeleteObject(mask);
    return c;
}
void show(HWND w)
{
    RECT r; if (!GetClientRect(w, &r)) return;
    const float k = std::max(0.5f, std::min(r.right / 1280.0f, r.bottom / 720.0f)); const int size = (int)(k * 100);
    if (size != s_size) { const HCURSOR was = s_arrow; s_arrow = make_arrow(1.25f * k); s_size = size; SetCursor(s_arrow); if (was) DestroyCursor(was); }
    s_moved = GetTickCount64(); SetCursor(s_arrow); if (!s_shown) { s_shown = true; SetTimer(w, TIMER, 250, nullptr); }
}
void hide(HWND w)      /* what the window shows without us comes back by itself: nothing over the whole screen, Windows' arrow in a window */
{
    s_shown = false; KillTimer(w, TIMER); POINT p;
    if (GetCursorPos(&p) && WindowFromPoint(p) == w) SendMessageA(w, WM_SETCURSOR, (WPARAM)w, MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
}
void take(HWND w, TmDid::What what, POINT p, int notches = 0)
{
    RECT r; if (!GetClientRect(w, &r) || r.right <= 0 || r.bottom <= 0) return; const TmDid d = { what, (float)p.x / (float)r.right, (float)p.y / (float)r.bottom, notches, GetTickCount64() };
    std::lock_guard<std::mutex> lk(s_mx); if (what == TmDid::MOVED && !s_did.empty() && s_did.back().what == TmDid::MOVED) s_did.back() = d; else if (s_did.size() < 64) s_did.push_back(d);
}
}   // namespace

bool tm_pointer_msg(HWND w, UINT msg, WPARAM wp, LPARAM lp, LRESULT* answer)
{
    const POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
    switch (msg) {
    case WM_MOUSEMOVE: {
        static POINT last; static bool any; const bool moved = any && (p.x != last.x || p.y != last.y); last = p; any = true;      /* Windows sends one without a move too, when a window opens or goes */
        if (moved && live()) { show(w); take(w, TmDid::MOVED, p); }
        break; }
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN:
        if (msg == WM_LBUTTONDOWN) s_down = GetTickCount64();
        if (live() && !cellPad_key_asked()) { show(w); take(w, msg == WM_LBUTTONDOWN ? TmDid::LEFT : TmDid::RIGHT, p); }      /* while CHANGE KEYS waits for a key it is an answer, and cellPad.c takes it */
        break;
    case WM_LBUTTONUP: case WM_KILLFOCUS: if (s_down) s_let = GetTickCount64(); s_down = 0; break;
    case WM_MOUSEWHEEL: {
        static int rest; if (!live() || cellPad_key_asked()) { rest = 0; break; }
        rest += GET_WHEEL_DELTA_WPARAM(wp); const int n = rest / 120; rest -= n * 120; if (n) take(w, TmDid::WHEEL, {}, n);
        *answer = 0; return true; }
    case WM_SETCURSOR: if (LOWORD(lp) == HTCLIENT && live()) { SetCursor(s_shown ? s_arrow : nullptr); *answer = TRUE; return true; } break;
    case WM_TIMER: if (wp == TIMER) { if (!live() || GetTickCount64() - s_moved > STAYS) hide(w); *answer = 0; return true; } break;
    case WM_MOUSEACTIVATE: if (LOWORD(lp) == HTCLIENT && live()) { *answer = MA_ACTIVATEANDEAT; return true; } break;      /* the click that brings the game to the front chooses nothing */
    }
    return false;
}

/* ---- the game's thread ---- */

void tm_pointer_tick(bool up)
{
    s_up = up ? GetTickCount64() : 0; s_drives = cellPad_driving_hook && cellPad_driving_hook(); const bool menu = !up && live(); cellPad_pointer = up || menu;
    /* A click that is a button of the pad: three reports long at least; then two without it, so that the game sees the next one too. */
    if (!cellPad_press) { if (s_gap > 0) s_gap--; }
    else if (up || (++s_reports >= 3 && !(s_long && s_down && GetTickCount64() - s_down < 5000))) { s_gap = 2; cellPad_press = 0; }
    if (menu) return;      /* tm_pointer_menu takes what the mouse did */
    std::vector<TmDid> did; { std::lock_guard<std::mutex> lk(s_mx); did.swap(s_did); }
    float f[4]; if (!up || did.empty() || !tm_page_place(0, 0, 1280, 720, f)) return;
    for (const TmDid& d : did) {
        const float x = (d.x - f[0]) / (f[2] - f[0]) * 1280, y = (d.y - f[1]) / (f[3] - f[1]) * 720;
        if (d.what == TmDid::MOVED || d.what == TmDid::LEFT) tm_page_point(x, y, false);
        if (d.what == TmDid::LEFT) tm_page_point(x, y, true);
        if (d.what == TmDid::RIGHT) tm_page_press(B_O);
        for (int i = 0; d.what == TmDid::WHEEL && i < std::min(8, std::abs(d.notches)); i++) tm_page_press(d.notches > 0 ? B_UP : B_DOWN);
    }
}

bool tm_pointer_menu(TmDid* d)
{
    if (lately(s_up)) return false; s_menu = GetTickCount64(); if (s_drives || cellPad_press || s_gap > 0) return false;      /* one after the other: a click is for the row it was made on */
    float f[4]; if (!tm_page_place(0, 0, 1280, 720, f)) return false;
    std::lock_guard<std::mutex> lk(s_mx);
    while (!s_did.empty()) {
        TmDid& n = s_did.front(); *d = n; d->x = (n.x - f[0]) / (f[2] - f[0]) * 1280; d->y = (n.y - f[1]) / (f[3] - f[1]) * 720;
        if (n.what == TmDid::WHEEL && std::abs(n.notches) > 1) n.notches -= n.notches > 0 ? 1 : -1; else s_did.erase(s_did.begin());
        if (d->what == TmDid::MOVED || GetTickCount64() - d->at < 400) return true; }      /* an older click was meant for a page that has gone */
    return false;
}
bool tm_pointer_ours(void) { return lately(s_up); }
bool tm_pointer_held(ULONGLONG at) { return s_down || at <= s_let; }
void tm_pointer_press(uint16_t button, bool as_long) { s_reports = 0; s_long = as_long; cellPad_press = button; }
