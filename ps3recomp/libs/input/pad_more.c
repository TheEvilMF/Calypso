// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* What a PC adds to a PS3 pad (pad_more.h). */
#include "pad_more.h"
#include "cellPad.h"

/* ---- the turbo dash -------------------------------------------------------------------------------------------------- */

/* The title wants a fall of more than about 26 from one packet to the next, to below about 504. The values are held to exactly one
 * dash at 30 to 165 packets a second, also behind the title's own low pass. A second one within a second does not count for it. */
static const u16 k_dash[] = { 260, 260, 340, 420, 480, 512 };
enum { DASH_N = sizeof k_dash / sizeof k_dash[0] };
static volatile int s_dash[PAD_PORTS];      /* how many of them are still to go out */

void pad_dash_start(u32 port) { if (port < PAD_PORTS && !s_dash[port]) s_dash[port] = DASH_N; }

u16 pad_dash_z(u32 port, int goes_out)
{
    const int left = port < PAD_PORTS ? s_dash[port] : 0;
    if (!left) return 512;
    if (goes_out) s_dash[port] = left - 1;
    return k_dash[DASH_N - left];
}

int pad_dash_stick(u32 port, u8 x, u8 y, unsigned long long ms)
{
    enum { REST, PUSHED, BACK, DONE };
    static struct { int step; unsigned long long at; } s[PAD_PORTS];
    if (port >= PAD_PORTS) return 0;
    const int up = 128 - y, side = x > 128 ? x - 128 : 128 - x;
    const int pushed = up > 115 && side < 64, back = up < 38;       /* 0.9 and 0.3 of the way */
    int now = 0;
    switch (s[port].step) {
    case REST:   if (pushed) { s[port].step = PUSHED; s[port].at = ms; } break;
    case PUSHED: if (back) s[port].step = BACK; break;
    case BACK:   if (pushed) { now = ms - s[port].at <= 400; s[port].step = now ? DONE : PUSHED; s[port].at = ms; } break;      /* too late: the first push of another try */
    case DONE:   if (back) s[port].step = REST; break;
    }
    return now;
}

/* ---- one input ------------------------------------------------------------------------------------------------------- */

void pad_in_step(pad_in* s, int down, int mine, unsigned long long ms)
{
    if (!down) { s->down = s->twice = s->eaten = s->other = 0; return; }
    if (s->down || s->other) return;
    if (!mine) { s->other = 1; s->before = 0; return; }
    s->down = 1; s->eaten = 0; s->at = ms ? ms : 1; s->twice = s->before && ms - s->before <= PAD_TWICE_MS; s->before = s->twice ? 0 : s->at;      /* the third of three begins anew */
}
int pad_in_pair(pad_in* a, pad_in* b)
{
    if (!a->down || !b->down || (b->at < a->at && a->at - b->at > PAD_NEAR_MS)) return 0;
    b->eaten = 1; a->before = b->before = 0; return 1;
}
int pad_in_twice(const pad_in* s) { return s->down && s->twice && !s->eaten; }
int pad_in_tilt(int was, float part, float from)
{
    float on = from + 0.1f; if (on < 0.55f) on = 0.55f; if (on > 0.95f) on = 0.95f;
    return part > (was ? on - 0.17f : on);
}

/* ---- who plays what ------------------------------------------------------------------------------------------------- */

/* hands: somebody has pressed something on it and let it go again. One without hands on the first place is no player: another program's
 * controller that nobody holds, a receiver, a wheel or pedals in the corner. It gives the first place to the one a button is pressed on. */
void pad_ports_give(const u8* there, const u8* hands, int controllers, int* of_port, int ports, int takes)
{
    for (int p = 0; p < ports; p++) {
        if (of_port[p] && !there[of_port[p] - 1]) of_port[p] = 0;
        if (p && of_port[p] && of_port[p] == takes + 1 && (!of_port[0] || !hands[of_port[0] - 1])) { const int had = of_port[0]; of_port[0] = of_port[p]; of_port[p] = had; } }
    for (int c = 0; c < controllers; c++) {
        int has = 0, at = -1;
        for (int p = ports - 1; p >= 0; p--) { if (of_port[p] == c + 1) has = 1; if (!of_port[p]) at = p; }
        if (there[c] && !has && at >= 0) of_port[at] = c + 1; }
}

int pad_keys_play(int controller, int key, int button, unsigned long long ms)
{
    enum { NOTHING, KEYS, CONTROLLER };
    static int last, wants; static unsigned long long at;
    if (key != button) wants = key ? KEYS : CONTROLLER;
    if (wants != last && (!controller || last == NOTHING || ms - at >= 1000)) { last = wants; at = ms; }      /* a press that comes too early counts when the second is over */
    return !controller || last == KEYS;
}

int pad_twins(pad_twin* t, u16 a, u16 b, unsigned long long ms)
{
    if (a != b) {
        if (!t->apart) { t->apart = 1; t->at = ms; }
        if (ms - t->at > (t->one ? 500u : 125u)) t->n = t->one = 0; }
    else {
        const int late = t->apart && ms - t->at > 125; t->apart = 0;
        if (a != t->same) { t->same = a; if (a && !late && t->n < 3 && ++t->n == 3) t->one = 1; } }
    return t->one;
}

/* ---- a controller that is gone in the middle of a match -------------------------------------------------------------- */

static volatile int s_bye[PAD_PORTS];                 /* packets still to go out: START in the first four, then it is let go */
static unsigned long long s_bye_until[PAD_PORTS];     /* a title that does not read any more */

void pad_bye_start(u32 port, unsigned long long ms) { if (port < PAD_PORTS) { s_bye_until[port] = ms + 1000; s_bye[port] = 8; } }
int  pad_bye(u32 port, unsigned long long ms)
{
    if (port >= PAD_PORTS || !s_bye[port]) return 0;
    if (ms > s_bye_until[port]) s_bye[port] = 0;
    return s_bye[port] != 0;
}
u16 pad_bye_start_button(u32 port, int goes_out)
{
    const int left = port < PAD_PORTS ? s_bye[port] : 0;
    if (left && goes_out) s_bye[port] = left - 1;
    return left > 4 ? CELL_PAD_CTRL_START : 0;
}

/* ---- Windows' keyboard ----------------------------------------------------------------------------------------------- */

#ifdef _WIN32
#include <windows.h>

int pad_key_place(int vk)
{
    static const struct { char letter; unsigned char scan; } k[] = { {'W',0x11}, {'A',0x1E}, {'S',0x1F}, {'D',0x20}, {'Q',0x10}, {'E',0x12}, {'R',0x13}, {'F',0x21}, {'G',0x22}, {'X',0x2D}, {'C',0x2E}, {'V',0x2F} };
    enum { N = sizeof k / sizeof k[0] };
    const HKL layout = GetKeyboardLayout(0); int at = 0;
    for (int i = 0; i < N; i++) {
        const UINT v = MapVirtualKeyExW(k[i].scan, MAPVK_VSC_TO_VK_EX, layout);
        if (v < 'A' || v > 'Z') return vk;
        if (k[i].letter == vk) at = (int)v; }
    return at ? at : vk;
}

void pad_key_helpers(int front)
{
    static struct { UINT get, set, size; DWORD on, keys; DWORD was; int off; union { STICKYKEYS s; FILTERKEYS f; TOGGLEKEYS t; } u; } h[3] = {
        { SPI_GETSTICKYKEYS, SPI_SETSTICKYKEYS, sizeof(STICKYKEYS), SKF_STICKYKEYSON, SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY },
        { SPI_GETFILTERKEYS, SPI_SETFILTERKEYS, sizeof(FILTERKEYS), FKF_FILTERKEYSON, FKF_HOTKEYACTIVE | FKF_CONFIRMHOTKEY },
        { SPI_GETTOGGLEKEYS, SPI_SETTOGGLEKEYS, sizeof(TOGGLEKEYS), TKF_TOGGLEKEYSON, TKF_HOTKEYACTIVE | TKF_CONFIRMHOTKEY } };
    static volatile LONG now, busy;      /* the end of the program can come on another thread */
    if (now == !!front || InterlockedExchange(&busy, 1)) return;
    now = !!front;
    for (int i = 0; i < 3; i++) {
        h[i].u.s.cbSize = h[i].size;                                      /* each begins with its size and its flags */
        if (!SystemParametersInfoW(h[i].get, h[i].size, &h[i].u, 0)) continue;
        DWORD* const flags = &h[i].u.s.dwFlags;
        if (front) { if ((*flags & h[i].on) || !(*flags & h[i].keys)) continue; h[i].was = *flags & h[i].keys; *flags &= ~h[i].keys; h[i].off = 1; }
        else { if (!h[i].off) continue; h[i].off = 0; *flags |= h[i].was; }
        SystemParametersInfoW(h[i].set, h[i].size, &h[i].u, 0); }
    InterlockedExchange(&busy, 0);
}
#else
int  pad_key_place(int vk) { return vk; }
void pad_key_helpers(int front) { (void)front; }
#endif
