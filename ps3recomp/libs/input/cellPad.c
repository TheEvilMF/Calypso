/*
 * ps3recomp - cellPad HLE implementation
 *
 * Reads real gamepad input from the host and translates to PS3 pad format.
 *
 * Backend selection:
 *   - Windows default: PlayStation and Switch pads read directly (pad_hid.c), and
 *     XInput, loaded at run time from System32 (XInput1_4.dll,
 *     XInput1_3.dll, XInput9_1_0.dll); no XInput DLL means no pads
 *   - Everywhere else / if PS3RECOMP_PAD_USE_SDL2 is defined: SDL2 GameController
 *
 * Define PS3RECOMP_PAD_USE_SDL2 to force SDL2 backend on Windows.
 */

#include <time.h>
#include "cellPad.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../../runtime/platform/win32_compat.h"   /* GetTickCount64 on POSIX */
#include "../../runtime/ppu/ppu_memory.h"   /* GUEST_PTR, vm_write*: guest EA -> host */
#include "ps3emu/log_first.h"
#include "pad_more.h"

/* PAD_CLOCK=flips: PAD_SCRIPT and PAD_STICK times count guest flips instead of
 * wall-clock seconds. A loaded machine runs a title at a third of its usual
 * frame rate, and a wall-clock schedule then presses START on the logos; a
 * flip schedule replays the same screens however slow the run is. */
extern u32 cellGcm_flip_request_count(void);
static double pad_clock(unsigned long long t0_ms)
{
    static int flips = -1;
    if (flips < 0) { const char* e = getenv("PAD_CLOCK"); flips = e && !strcmp(e, "flips"); }
    return flips ? (double)cellGcm_flip_request_count()
                 : (double)(GetTickCount64() - t0_ms) / 1000.0;
}

/* ---------------------------------------------------------------------------
 * Backend selection
 * -----------------------------------------------------------------------*/

#if defined(PS3RECOMP_PAD_USE_SDL2)
  #define PAD_BACKEND_SDL2  1
  #define PAD_BACKEND_XINPUT 0
#elif defined(_WIN32)
  #define PAD_BACKEND_SDL2  0
  #define PAD_BACKEND_XINPUT 1
#else
  #define PAD_BACKEND_SDL2  1
  #define PAD_BACKEND_XINPUT 0
#endif

#if PAD_BACKEND_XINPUT
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
  /* Types only. The exe must not import an XInput DLL: MinGW's libxinput is
   * xinput1_3.dll, which only the DirectX June 2010 redistributable installs,
   * so on a stock Windows 10/11 the exe did not start (0xC0000135). The DLL is
   * loaded at run time instead, see pad_xinput_load(). */
  #include <xinput.h>
  #include "pad_hid.h"   /* PlayStation and Switch pads, read directly */
#endif

#if PAD_BACKEND_SDL2
  #include <SDL2/SDL.h>
  #include "pad_hid.h"   /* PAD_KIND_* */
#endif

/* ---------------------------------------------------------------------------
 * Internal state
 * -----------------------------------------------------------------------*/

#define PAD_MAX_HOST_PORTS  4  /* XInput supports max 4; SDL may support more */

typedef struct {
    int  connected;
    u16  buttons;           /* CELL_PAD_CTRL_* bitmask */
    u8   analog_lx;         /* 0-255, center=128 */
    u8   analog_ly;
    u8   analog_rx;
    u8   analog_ry;
    u8   trigger_l2;        /* 0-255 */
    u8   trigger_r2;        /* 0-255 */
    /* Pressure-sensitive face buttons (0-255) */
    u8   press_right;
    u8   press_left;
    u8   press_up;
    u8   press_down;
    u8   press_triangle;
    u8   press_circle;
    u8   press_cross;
    u8   press_square;
    u8   press_l1;
    u8   press_r1;
    u32  acts;              /* the actions held on it, by key or by button (cellPad_acts) */
    u32  watch;             /* what somebody who only watches does with it, beside the usual buttons (bit PAD_WATCH_*) */
} PadHostState;

static int           s_pad_initialized = 0;
static u32           s_max_connect = 0;
static u32           s_port_setting[CELL_PAD_MAX_PORT_NUM];
static PadHostState  s_host_state[PAD_MAX_HOST_PORTS];
/* Per-port "a report has arrived since your last read" flag; see cellPadGetData. */
static int s_data_fresh[PAD_MAX_HOST_PORTS];

#if PAD_BACKEND_SDL2
/* PS3 port i's controller, by SDL instance id (-1 = none); the port keeps the
 * GUID of the last one it had so that pad gets the same port back. */
static SDL_GameController* s_sdl_controllers[PAD_MAX_HOST_PORTS];
static SDL_JoystickID      s_sdl_ids[PAD_MAX_HOST_PORTS] = { -1, -1, -1, -1 };
static SDL_JoystickGUID    s_sdl_last_guid[PAD_MAX_HOST_PORTS];
static int                 s_sdl_had[PAD_MAX_HOST_PORTS];
static unsigned long long  s_sdl_scan_ms;   /* last device-list scan (pad_now_ms) */
static int s_sdl_inited = 0;
#endif

/* A port with no device behind it: nothing pressed and both sticks CENTRED.
 * Zero is not neutral for a stick -- 0 is full deflection up / left. Port 0 is
 * served even with no device (see cellPadGetData), and with the SDL2 backend
 * and no controller plugged in its state was the zeroed array: every title
 * read both sticks pushed to the top-left corner. Twisted Metal's car drove
 * itself in circles and its chase camera pitched up at the sky, so the
 * player's own vehicle left the screen within seconds of a match starting.
 * A pad unplugged mid-game kept its last report the same way. */
/* PAD_FAKE_PORTS / PAD_FAKE_MIRROR (testing, see pad_poll_xinput and the PAD_FILE read) */
static int pad_fake_ports(void) { static int n = -1; if (n < 0) { const char* e = getenv("PAD_FAKE_PORTS"); n = e ? atoi(e) : 0; } return n; }
static unsigned s_pf_cur_mask;   /* the PAD_FILE press being held on port 0 right now (0: none) */
static void pad_host_release(PadHostState* hs)
{
    memset(hs, 0, sizeof(*hs));
    hs->analog_lx = hs->analog_ly = 128;
    hs->analog_rx = hs->analog_ry = 128;
}

/* One poll at a time: the guest polls from several threads, and a poll that
 * opens or closes a controller must not race another one using it.
 * cellPadSetActDirect takes it too (it talks to the controller). */
#ifdef _WIN32
  #define pad_yield() Sleep(0)
#else
  #include <sched.h>
  #define pad_yield() sched_yield()
#endif
static volatile char s_poll_lock;
static int  pad_lock_try(void) { return !__atomic_test_and_set(&s_poll_lock, __ATOMIC_ACQUIRE); }
static void pad_lock(void)     { while (!pad_lock_try()) pad_yield(); }
static void pad_unlock(void)   { __atomic_clear(&s_poll_lock, __ATOMIC_RELEASE); }

/* CELL_PAD_STATUS_ASSIGN_CHANGES: a port whose reported connection changed
 * since the title last asked (cellPadGetInfo/GetInfo2/PeriphGetInfo), as
 * libpad reports a controller plugged in or taken away. */
static int s_port_reported[PAD_MAX_HOST_PORTS];
static int s_port_changed[PAD_MAX_HOST_PORTS];
static void pad_track_assign(void)
{
    for (int i = 0; i < PAD_MAX_HOST_PORTS; i++) {
        const int on = s_host_state[i].connected || i == 0;   /* port 0: the virtual pad */
        if (on != s_port_reported[i]) { s_port_reported[i] = on; s_port_changed[i] = 1; }
    }
}
static u32 pad_status_take(u32 port)
{
    if (port >= PAD_MAX_HOST_PORTS) return 0;
    const int ch = __atomic_exchange_n(&s_port_changed[port], 0, __ATOMIC_RELAXED);
    return ch ? CELL_PAD_STATUS_ASSIGN_CHANGES : 0;
}

/* ---------------------------------------------------------------------------
 * Rumble (cellPadSetActDirect)
 *
 * A DualShock 3 has two motors: the small one (motor[0]) is on or off, the
 * large one (motor[1]) takes 0-255. A title sets them and they stay that way
 * until it sets them again; some titles only call when the value changes.
 * SDL's rumble runs for a duration instead, so the last request per port is
 * kept and renewed from the pad poll while it is non-zero. If the title stops
 * polling (a hang, a closed window), the motors stop within
 * PAD_RUMBLE_HOLD_MS. Large -> the host's low-frequency motor, small -> the
 * high-frequency one, which is how DualShock 4, DualSense and Xbox pads are
 * laid out too.
 * -------------------------------------------------------------------------*/

#define PAD_RUMBLE_HOLD_MS     1000   /* one SDL request lasts this long ... */
#define PAD_RUMBLE_RENEW_MS     400   /* ... and is renewed this often */

typedef struct {
    u16 lo, hi;                 /* what the host motors were last asked for */
    unsigned long long sent_ms; /* when (pad_now_ms), 0 = nothing to renew */
} PadRumble;
static PadRumble s_rumble[PAD_MAX_HOST_PORTS];

static unsigned long long pad_now_ms(void);

/* The two host motor levels (0-65535) for a PS3 actuator request. */
static void pad_rumble_levels(u8 small_on, u8 large, u16* lo, u16* hi)
{
    *lo = (u16)(large * 257u);
    *hi = small_on ? 0xFFFFu : 0u;
}

/* Keyboard fallback for port 0.
 *
 * On a machine with no controller plugged in a title gets a pad that is reported
 * present and never presses anything -- it can be watched but not played. That is
 * what The Simpsons Arcade Game hit: it reached its attract loop and no input
 * existed to start a game.
 *
 * Only for port 0, where it takes turns with a controller: what was used last
 * plays (pad_keyboard_turn), and with no controller there it is always the keyboard. Keys
 * are read only while a window of THIS process is in the foreground, so typing in
 * another application does not drive the game. Set PAD_NO_KEYBOARD=1 to
 * disable it entirely.
 *
 * Arrows = d-pad, Z/X/A/S = cross/circle/square/triangle, Q/W = L1/R1,
 * 1/2 = L2/R2, Enter = START, Tab = SELECT. The left stick mirrors the d-pad
 * so a title that reads the stick instead is playable too.
 *
 * Where the keys come from: GetAsyncKeyState with the XInput backend; on macOS
 * CGEventSourceKeyState, which needs no event tap and no window; elsewhere SDL's
 * keyboard state, which is kept current by whoever pumps SDL's events (in
 * practice the window of the video backend). PS3RECOMP_PAD_KEYBOARD_SDL selects
 * the SDL source on macOS too, which is how the keyboard test is built. */
#if defined(_WIN32)
#define PADKEY_CLICK1 VK_LBUTTON
#define PADKEY_CLICK2 VK_RBUTTON
#else
#define PADKEY_CLICK1 0x1FF
#define PADKEY_CLICK2 0x1FF
#endif
#if PAD_BACKEND_XINPUT
static unsigned long long pad_now_us(void);
/* PAD_KEYS_FILE=<path> (testing): the keys held right now, as hex virtual-key codes, and the mouse's moves in counts a second
 * ("57 10 m 600 -40": W and Shift, mouse to the right and a little up; "cfg" in front, once: input.cfg is read again). Read every 15 ms; takes the place of the real keyboard. */
static void pad_cfg_again(void); static unsigned char s_kf_down[256]; static int s_kf = -1;
static int pad_keys_file(void)
{
    static char path[512]; static unsigned long long at, moved; static double mx, my, rx, ry; static int first = 1;
    if (s_kf < 0) { const char* e = getenv("PAD_KEYS_FILE"); s_kf = e && *e; if (s_kf) { strncpy(path, e, sizeof path - 1); } }
    if (!s_kf) return 0;
    const unsigned long long t = GetTickCount64();
    if (t - at >= 15) {
        at = t; FILE* f = fopen(path, "rb"); char b[256]; size_t n = 0;
        if (f) { n = fread(b, 1, sizeof b - 1, f); fclose(f); b[n] = 0; memset(s_kf_down, 0, sizeof s_kf_down); mx = my = 0;
            char* q = strchr(b, 'm'); if (q) { *q++ = 0; mx = strtod(q, &q); my = strtod(q, &q); }
            static int again; const int cfg = !strncmp(b, "cfg", 3); if (cfg && !again) pad_cfg_again(); again = cfg;
            for (char* k = b + 3 * cfg; *k;) { char* end; const unsigned long v = strtoul(k, &end, 16); if (end == k) break; if (v < 256) s_kf_down[v] = 1; k = end; } } }
    const unsigned long long us = pad_now_us();      /* the moves by the fine clock, at every call: as even as a hand */
    if (!first) { rx += mx * (double)(us - moved) * 1e-6; ry += my * (double)(us - moved) * 1e-6; const int ix = (int)rx, iy = (int)ry; if (ix || iy) { rx -= ix; ry -= iy; cellPad_mouse_move(ix, iy); } }
    moved = us; first = 0;
    return 1;
}
static int pad_window_in_front(void)
{
    HWND fg = GetForegroundWindow();
    if (!fg) return 0;
    DWORD pid = 0;
    GetWindowThreadProcessId(fg, &pid);
    return pid == GetCurrentProcessId();
}
static int pad_host_window_focused(void) { return pad_keys_file() || pad_window_in_front(); }
static int pad_key_down(int key)
{
    if (pad_keys_file()) return s_kf_down[key & 255];
    if (key == VK_RETURN && (GetAsyncKeyState(VK_MENU) & 0x8000)) return 0;      /* Alt+Enter: window or whole screen, not a shot */
    return (GetAsyncKeyState(key) & 0x8000) != 0;
}
#define PADKEY_UP VK_UP
#define PADKEY_DOWN VK_DOWN
#define PADKEY_LEFT VK_LEFT
#define PADKEY_RIGHT VK_RIGHT
#define PADKEY_Z 'Z'
#define PADKEY_X 'X'
#define PADKEY_A 'A'
#define PADKEY_S 'S'
#define PADKEY_Q 'Q'
#define PADKEY_W 'W'
#define PADKEY_1 '1'
#define PADKEY_2 '2'
#define PADKEY_RETURN VK_RETURN
#define PADKEY_TAB VK_TAB
#elif defined(__APPLE__) && !defined(PS3RECOMP_PAD_KEYBOARD_SDL)
/* macOS: virtual key codes (Carbon HIToolbox/Events.h kVK_*), polled with CGEventSourceKeyState,
 * which needs no event tap and no window. "Focused" is NSApplication.isActive of this process,
 * queried through the Objective-C runtime so this file stays plain C. */
/* The system headers are not included on purpose: ApplicationServices / objc.h clash with this
 * project's own `bool` and GetCurrentThread/GetCurrentProcess names, so the three entry points
 * are declared by hand (CGKeyCode is uint16_t, kCGEventSourceStateCombinedSessionState is 0). */
extern unsigned char CGEventSourceKeyState(int stateID, unsigned short key);
extern void* objc_getClass(const char* name);
extern void* sel_registerName(const char* name);
extern void objc_msgSend(void);
static int pad_host_window_focused(void)
{
    void* cls = objc_getClass("NSApplication");
    if (!cls) return 0;
    void* app = ((void* (*)(void*, void*))objc_msgSend)(cls, sel_registerName("sharedApplication"));
    return app && ((signed char (*)(void*, void*))objc_msgSend)(app, sel_registerName("isActive"));
}
static int pad_key_down(int key)
{
    return CGEventSourceKeyState(0, (unsigned short)key) != 0;
}
#define PADKEY_UP 126
#define PADKEY_DOWN 125
#define PADKEY_LEFT 123
#define PADKEY_RIGHT 124
#define PADKEY_Z 6
#define PADKEY_X 7
#define PADKEY_A 0
#define PADKEY_S 1
#define PADKEY_Q 12
#define PADKEY_W 13
#define PADKEY_1 18
#define PADKEY_2 19
#define PADKEY_RETURN 36
#define PADKEY_TAB 48
#elif PAD_BACKEND_SDL2
/* Everywhere else the keyboard is SDL's: scancodes are physical keys, like the macOS codes above. The state is kept
 * current by whoever pumps SDL's events (the window of the RSX backend); without a video subsystem nothing is ever
 * pressed. "Focused" is that some window of this process has the keyboard focus. */
static int pad_host_window_focused(void)
{
    return SDL_GetKeyboardFocus() != NULL;
}
static int pad_key_down(int key)
{
    return SDL_GetKeyboardState(NULL)[key] != 0;
}
#define PADKEY_UP SDL_SCANCODE_UP
#define PADKEY_DOWN SDL_SCANCODE_DOWN
#define PADKEY_LEFT SDL_SCANCODE_LEFT
#define PADKEY_RIGHT SDL_SCANCODE_RIGHT
#define PADKEY_Z SDL_SCANCODE_Z
#define PADKEY_X SDL_SCANCODE_X
#define PADKEY_A SDL_SCANCODE_A
#define PADKEY_S SDL_SCANCODE_S
#define PADKEY_Q SDL_SCANCODE_Q
#define PADKEY_W SDL_SCANCODE_W
#define PADKEY_1 SDL_SCANCODE_1
#define PADKEY_2 SDL_SCANCODE_2
#define PADKEY_RETURN SDL_SCANCODE_RETURN
#define PADKEY_TAB SDL_SCANCODE_TAB
#endif

/* ---------------------------------------------------------------------------
 * input.cfg (PAD_CONFIG=<file>, default input.cfg in the working directory; missing = the defaults below):
 * the controller and keyboard settings a player can change (the launcher / PC options write it). Lines:
 *   deadzone_left=0  deadzone_right=0     stick deadzones, percent of full travel, before the title's own (Twisted Metal takes the first
 *                                         29 % for nothing). Default 0: as on the console. fine = without the title's own: the stick
 *                                         counts from 8 % on, with its whole way
 *   trigger_threshold=30                  L2/R2 count as pressed above this (0..255)
 *   stick_curve=1.0                       response: travel^curve (above 1 = finer aim near the centre)
 *   sensitivity_right=100                 right stick scale, percent
 *   invert_right_y=0                      1 = the right stick's up/down swapped, where it turns a view (cellPad_view_hook)
 *   vibration=100                         rumble strength, percent (0 = off)
 *   trigger_effects=100                   DualSense: how strongly the triggers push back, percent (0 = off, up to 200)
 *   light_bar=1                           DualSense, DualShock 4: 0 = the light bar and the player lights are left alone
 *   touch_pad=map                         DualSense, DualShock 4, a press on it: map (what the title makes of it: cellPad_touch_presses),
 *                                         camera (SELECT) or off
 *   pad.<button>=<PS3 button>             controller remap: A B X Y LB RB LT RT BACK START LS RS UP DOWN LEFT RIGHT. It counts while driving
 *                                         and flying; in menus (a title that tells them apart: cellPad_driving_hook) every controller has
 *                                         its usual buttons, so that no layout takes BACK or the d-pad away
 *   key.<key>=<PS3 button or stick>       keyboard: a letter, a digit, F1..F12, UP DOWN LEFT RIGHT SPACE ENTER TAB
 *                                         ESC SHIFT CTRL ALT BACKSPACE; to CROSS CIRCLE SQUARE TRIANGLE L1 R1 L2 R2
 *                                         L3 R3 START SELECT UP DOWN LEFT RIGHT, or LS_UP LS_DOWN LS_LEFT LS_RIGHT
 *                                         RS_UP RS_DOWN RS_LEFT RS_RIGHT (full tilt), or NONE; two together: L1+R1.
 *                                         Mouse: MOUSE1..MOUSE5 WHEELUP WHEELDOWN
 *   drive.<key>=  fly.<key>=  menu.<key>= the same, only while driving / flying / in menus (a title that tells them
 *                                         apart: cellPad_driving_hook). While flying a key without a fly line does its drive one.
 *                                         Such a title also knows what its buttons do, whatever control layout the player
 *                                         picked in it (cellPad_action_hook): GAS REVERSE BRAKE TURN TURBO JUMP FIRE
 *                                         SIDEARM PREV NEXT SPECIAL TARGET DETONATE FLYUP FLYDOWN DASH TALK, and what has no button of its own on
 *                                         the console: REVTURBO DROP REARVIEW LIGHTS DOORS REARFREEZE SUPERMINE ABSORB MAP
 *   rear_view=1                           L3 alone looks back while it is held, where the title has nothing on it; 0 or off = it stays L3. A pad line with REARVIEW takes its place
 *   mouse_stick=right                     what moving the mouse does: right, left (that stick) or off
 *   mouse_speed=100  mouse_invert_y=0     percent; 1 = up and down swapped
 *   prompts=auto                          button symbols: auto (the controller in use), xbox, ps, switch, keys
 *   talk_button=BACK                      the controller's button that lets the other players hear us while it is held (its short press stays what it is), or NONE. The key is
 *                                         a line like the others: key.T=TALK; without one it is T, if nothing else is on T
 * An input is more than a button pressed once. Everywhere in front of the = (pad., watchpad., drive., fly., menu., key., watch.):
 *   pad.LS_DOWN=REVERSE                   the controller's stick pushed that way: LS_UP LS_DOWN LS_LEFT LS_RIGHT RS_UP RS_DOWN RS_LEFT RS_RIGHT. The title does not get that direction any more
 *                                         while he drives; in the air, through a sight and while he steers a weapon the sticks are the title's
 *   pad.B*2=REVTURBO   drive.F*2=JUMP     pressed twice quickly (PAD_TWICE_MS): on from the second press for as long as that is held. The first press is what it always is, the second is nothing else
 *                                         (the gas and the steering go on)
 *   pad.LB+B=JUMP   drive.SHIFT+F=JUMP    B while LB is held: on as long as both are. LB is what it always is, B nothing else until it is let go
 * A Calypso before 1.1.9 passes such lines over.
 * pad.<button>= takes the same words while driving: a PS3 button, an action, a stick's direction or NONE. A button with an action never presses its old one.
 * Giving any key.*, drive.* or menu.* line replaces the whole default keyboard map.
 * -----------------------------------------------------------------------*/
enum { PADT_BTN = 0, PADT_LS_UP = 1, PADT_LS_DOWN, PADT_LS_LEFT, PADT_LS_RIGHT, PADT_RS_UP, PADT_RS_DOWN, PADT_RS_LEFT, PADT_RS_RIGHT };
enum { PADK_ALWAYS = 0, PADK_DRIVE = 1, PADK_MENU = 2, PADK_FLY = 4, PADK_WATCH = 8 };
enum { PADH_ONCE, PADH_TWICE, PADH_WITH };      /* how: once, twice quickly, the second while the first is held */
typedef struct { int key; u8 kind; u16 btn; u8 ctx, how; int key2; } pad_key_bind;
enum { PADI_WAYS = 16, PADI_N = 24, PAD_MORE = 64, PAD_VKS = 0x104 };      /* a controller's inputs: 0-15 its buttons (s_usual), then the sticks' directions, LS_UP .. RS_RIGHT; keys and the wheel */
typedef struct { u8 how, a, b, ctx, kind; u16 btn; } pad_rule;             /* kind, btn: as of a key; while watching kind = PAD_WATCH_* */
static struct {
    int loaded;
    float dz_left, dz_right, curve, sens_right; int trig, vib, invert_ry, push, light, touch;      /* touch: 0 off, 1 map, 2 camera */
    u16 xmap[16];                 /* XInput button bit index -> CELL_PAD_CTRL_* (0 = nothing) */
    u16 lt, rt;                   /* what the triggers press */
    u8 xact[16];                  /* instead of that, bit for bit (10, 11 the triggers): an action or a stick's direction (PADT_*), 0 = the buttons above */
    pad_key_bind keys[128 + 9]; int nkeys, keys_given;      /* the lines of the file, T to talk, two to look back, and the fixed keys of the menus */
    int mouse_stick, mouse_speed, mouse_inv_y, prompts;     /* 0 off, 1 right, 2 left; percent; 0/1; 0 auto, else 1 + PAD_KIND_* */
    u16 talk; int talk_said;      /* talk_button's bit; the file has a line about talking, or about the key T */
    int rear, rear_said;          /* L3 alone looks back; the file has a key for it */
    struct { int key; u8 act, how; int key2; } watch[40]; int nwatch, watch_given;      /* the keys of somebody who watches (s_watch_act) */
    pad_rule more[PAD_MORE]; int nmore;      /* the controller's lines that are no button pressed once */
    u8 used[PAD_VKS]; int nused;             /* the keys that are in a line with twice or two together */
} s_pcfg;
int (*cellPad_driving_hook)(void);
int (*cellPad_port_drives_hook)(u32 port);
int (*cellPad_skip_hook)(void);
unsigned long long (*cellPad_action_hook)(int action, unsigned held_ms, u32 port);
int (*cellPad_rear_hook)(u32 port);
int (*cellPad_match_hook)(void);
int (*cellPad_view_hook)(u32 port);
int (*cellPad_seat_hook)(u32 port);
void (*cellPad_left_stick_hook)(u32 port, u8* x, u8* y);
int (*cellPad_lost_hook)(u32 port);
#define PADT_ACT 0x40
#define PAD_ACT_N (sizeof s_act_names / sizeof s_act_names[0])
static const char* const s_act_names[] = { "GAS", "REVERSE", "BRAKE", "TURN", "TURBO", "JUMP", "FIRE", "SIDEARM", "PREV", "NEXT", "SPECIAL", "TARGET", "DETONATE", "FLYUP", "FLYDOWN", "DASH", "TALK",
    "REVTURBO", "DROP", "REARVIEW", "LIGHTS", "DOORS", "REARFREEZE", "SUPERMINE", "ABSORB", "MAP" };      /* PAD_ACT_* */
#define PADT_DASH (PADT_ACT + PAD_ACT_DASH)      /* the ones that are no button: this (pad_more.h) */
#define PADT_TALK (PADT_ACT + PAD_ACT_TALK)      /* and this (cellPad_talk_held) */
#define PADT_REAR (PADT_ACT + PAD_ACT_REARVIEW)
/* The actions that are buttons of the title: its hook says which. The others the program does itself (cellPad_acts). */
static int pad_act_buttons(int kind) { const int a = kind - PADT_ACT; return a >= 0 && (a < PAD_ACT_DASH || a == PAD_ACT_REVTURBO || a == PAD_ACT_DROP); }
static const char* const s_in_names[PADI_N] = { "UP", "DOWN", "LEFT", "RIGHT", "START", "BACK", "LS", "RS", "LB", "RB", "LT", "RT", "A", "B", "X", "Y", "LS_UP", "LS_DOWN", "LS_LEFT", "LS_RIGHT", "RS_UP", "RS_DOWN", "RS_LEFT", "RS_RIGHT" };
static int pad_cfg_in(const char* n) { for (int i = 0; i < PADI_N; i++) if (!strcmp(n, s_in_names[i])) return i; return -1; }
/* "B", "B*2", "LB+B": how, and the numbers of its one or two inputs by `one` (which gives `none` for a word it does not know). 0 = no input. */
static int pad_cfg_input(const char* n, int (*one)(const char*), int none, u8* how, int* a, int* b)
{
    char w[32]; const char* const plus = strchr(n, '+'), *const star = strchr(n, '*'), *const at = plus ? plus : star; *how = PADH_ONCE; *b = 0;
    if (!at) { *a = one(n); return *a != none; }
    if (at - n >= (int)sizeof w) return 0; memcpy(w, n, (size_t)(at - n)); w[at - n] = 0; *a = one(w); if (*a == none) return 0;
    if (!plus) { *how = PADH_TWICE; return !strcmp(star, "*2"); }
    *how = PADH_WITH; *b = one(plus + 1); return *b != none && *b != *a;
}
static void pad_in_text(char* out, size_t cap, const char* a, const char* b, int how) { snprintf(out, cap, how == PADH_WITH ? "%s+%s" : how == PADH_TWICE ? "%s*2" : "%s", a, b); }
static void pad_cfg_more(const pad_rule* r);
static u16 pad_cfg_ps3_button(const char* v, u8* kind)
{
    { const char* plus = strchr(v, '+');                       /* two buttons at once */
      if (plus && plus[1] && plus != v && plus - v < 16) {
          char a[16]; memcpy(a, v, (size_t)(plus - v)); a[plus - v] = 0; u8 ka = 0, kb = 0; const u16 x = pad_cfg_ps3_button(a, &ka), y = pad_cfg_ps3_button(plus + 1, &kb);
          if (kind) *kind = ka || kb || !x || !y ? 0xFF : 0; return ka || kb || !x || !y ? 0 : (u16)(x | y); } }
    static const struct { const char* n; u16 b; u8 k; } t[] = {
        {"CROSS", CELL_PAD_CTRL_CROSS, 0}, {"CIRCLE", CELL_PAD_CTRL_CIRCLE, 0}, {"SQUARE", CELL_PAD_CTRL_SQUARE, 0},
        {"TRIANGLE", CELL_PAD_CTRL_TRIANGLE, 0}, {"L1", CELL_PAD_CTRL_L1, 0}, {"R1", CELL_PAD_CTRL_R1, 0},
        {"L2", CELL_PAD_CTRL_L2, 0}, {"R2", CELL_PAD_CTRL_R2, 0}, {"L3", CELL_PAD_CTRL_L3, 0}, {"R3", CELL_PAD_CTRL_R3, 0},
        {"START", CELL_PAD_CTRL_START, 0}, {"SELECT", CELL_PAD_CTRL_SELECT, 0}, {"UP", CELL_PAD_CTRL_UP, 0},
        {"DOWN", CELL_PAD_CTRL_DOWN, 0}, {"LEFT", CELL_PAD_CTRL_LEFT, 0}, {"RIGHT", CELL_PAD_CTRL_RIGHT, 0},
        {"LS_UP", 0, PADT_LS_UP}, {"LS_DOWN", 0, PADT_LS_DOWN}, {"LS_LEFT", 0, PADT_LS_LEFT}, {"LS_RIGHT", 0, PADT_LS_RIGHT},
        {"RS_UP", 0, PADT_RS_UP}, {"RS_DOWN", 0, PADT_RS_DOWN}, {"RS_LEFT", 0, PADT_RS_LEFT}, {"RS_RIGHT", 0, PADT_RS_RIGHT},
        {"NONE", 0, 0} };
    for (unsigned i = 0; i < sizeof t / sizeof t[0]; i++) if (!strcmp(v, t[i].n)) { if (kind) *kind = t[i].k; return t[i].b ? t[i].b : 0; }
    for (unsigned i = 0; kind && i < PAD_ACT_N; i++) if (!strcmp(v, s_act_names[i])) { *kind = (u8)(PADT_ACT + i); return 0; }
    if (kind) *kind = 0xFF;
    return 0;
}
#if defined(_WIN32)
#define PADKEY_WHEELUP 0x101
#define PADKEY_WHEELDOWN 0x102
static const struct { const char* n; int vk; } s_key_names[] = {
    {"UP", VK_UP}, {"DOWN", VK_DOWN}, {"LEFT", VK_LEFT}, {"RIGHT", VK_RIGHT}, {"SPACE", VK_SPACE}, {"ENTER", VK_RETURN}, {"TAB", VK_TAB},
    {"ESC", VK_ESCAPE}, {"SHIFT", VK_SHIFT}, {"CTRL", VK_CONTROL}, {"ALT", VK_MENU}, {"BACKSPACE", VK_BACK},
    {"MOUSE1", VK_LBUTTON}, {"MOUSE2", VK_RBUTTON}, {"MOUSE3", VK_MBUTTON}, {"MOUSE4", VK_XBUTTON1}, {"MOUSE5", VK_XBUTTON2},
    {"WHEELUP", PADKEY_WHEELUP}, {"WHEELDOWN", PADKEY_WHEELDOWN}, {"CAPSLOCK", VK_CAPITAL}, {"INSERT", VK_INSERT}, {"DELETE", VK_DELETE},
    {"HOME", VK_HOME}, {"END", VK_END}, {"PAGEUP", VK_PRIOR}, {"PAGEDOWN", VK_NEXT}, {"COMMA", VK_OEM_COMMA}, {"PERIOD", VK_OEM_PERIOD},
    {"MINUS", VK_OEM_MINUS}, {"PLUS", VK_OEM_PLUS}, {"NUM0", VK_NUMPAD0}, {"NUM1", VK_NUMPAD1}, {"NUM2", VK_NUMPAD2}, {"NUM3", VK_NUMPAD3},
    {"NUM4", VK_NUMPAD4}, {"NUM5", VK_NUMPAD5}, {"NUM6", VK_NUMPAD6}, {"NUM7", VK_NUMPAD7}, {"NUM8", VK_NUMPAD8}, {"NUM9", VK_NUMPAD9},
    {"NUMPLUS", VK_ADD}, {"NUMMINUS", VK_SUBTRACT}, {"NUMPERIOD", VK_DECIMAL}, {"NUMSTAR", VK_MULTIPLY}, {"NUMSLASH", VK_DIVIDE}, {"SEMICOLON", VK_OEM_1}, {"SLASH", VK_OEM_2}, {"GRAVE", VK_OEM_3},
    {"LBRACKET", VK_OEM_4}, {"BACKSLASH", VK_OEM_5}, {"RBRACKET", VK_OEM_6}, {"QUOTE", VK_OEM_7}, {"LESS", VK_OEM_102} };      /* called as on a US keyboard; the launcher's page has them all (InputConfig.cs) */
static int pad_cfg_key(const char* n)
{
    if (n[0] && !n[1] && ((n[0] >= 'A' && n[0] <= 'Z') || (n[0] >= '0' && n[0] <= '9'))) return n[0];
    if (n[0] == 'F' && n[1] >= '1' && n[1] <= '9') { const int f = atoi(n + 1); if (f >= 1 && f <= 12) return VK_F1 + f - 1; }
    for (unsigned i = 0; i < sizeof s_key_names / sizeof s_key_names[0]; i++) if (!strcmp(n, s_key_names[i].n)) return s_key_names[i].vk;
    return 0;
}
#else
static int pad_cfg_key(const char* n) { (void)n; return 0; }
#endif
/* The keyboard map when input.cfg gives none. The first key of a button is the one the prompts show. */
static void pad_cfg_default_keys(void)
{
    static const struct { u8 ctx; const char *key, *to; } drive[] = {      /* a title that says when the player drives */
        { PADK_DRIVE, "W", "GAS" }, { PADK_DRIVE, "S", "REVERSE" }, { PADK_DRIVE, "A", "LS_LEFT" }, { PADK_DRIVE, "D", "LS_RIGHT" }, { PADK_DRIVE, "SPACE", "TURN" },
        { PADK_DRIVE, "SHIFT", "TURBO" }, { PADK_DRIVE, "CTRL", "BRAKE" }, { PADK_DRIVE, "F", "JUMP" },
        { PADK_DRIVE, "MOUSE1", "FIRE" }, { PADK_DRIVE, "MOUSE2", "SIDEARM" }, { PADK_DRIVE, "Q", "PREV" }, { PADK_DRIVE, "E", "NEXT" }, { PADK_DRIVE, "WHEELUP", "PREV" },
        { PADK_DRIVE, "WHEELDOWN", "NEXT" }, { PADK_DRIVE, "R", "SPECIAL" }, { PADK_DRIVE, "C", "TARGET" }, { PADK_DRIVE, "MOUSE3", "TARGET" }, { PADK_DRIVE, "ENTER", "FIRE" }, { PADK_DRIVE, "X", "DETONATE" }, { PADK_DRIVE, "G", "DASH" },
        { PADK_DRIVE, "B", "REARVIEW" }, { PADK_DRIVE, "MOUSE4", "REARVIEW" },
        { PADK_FLY, "W", "LS_UP" }, { PADK_FLY, "S", "LS_DOWN" }, { PADK_FLY, "SPACE", "FLYUP" }, { PADK_FLY, "CTRL", "FLYDOWN" }, { PADK_FLY, "SHIFT", "L3" },
        { PADK_DRIVE, "1", "UP" }, { PADK_DRIVE, "2", "RIGHT" }, { PADK_DRIVE, "3", "DOWN" }, { PADK_DRIVE, "4", "LEFT" },
        { PADK_ALWAYS, "UP", "UP" }, { PADK_ALWAYS, "DOWN", "DOWN" }, { PADK_ALWAYS, "LEFT", "LEFT" }, { PADK_ALWAYS, "RIGHT", "RIGHT" },
        { PADK_ALWAYS, "T", "TALK" }, { PADK_ALWAYS, "TAB", "SELECT" }, { PADK_DRIVE, "V", "SELECT" }, { PADK_ALWAYS, "P", "START" }, { PADK_DRIVE, "ESC", "START" },
        { PADK_MENU, "ENTER", "CROSS" }, { PADK_MENU, "SPACE", "CROSS" }, { PADK_MENU, "ESC", "CIRCLE" }, { PADK_MENU, "BACKSPACE", "CIRCLE" }, { PADK_MENU, "F", "SQUARE" },
        { PADK_MENU, "W", "UP" }, { PADK_MENU, "S", "DOWN" }, { PADK_MENU, "A", "LEFT" }, { PADK_MENU, "D", "RIGHT" }, { PADK_MENU, "1", "L2" }, { PADK_MENU, "2", "R2" },
        { PADK_MENU, "Q", "L1" }, { PADK_MENU, "E", "R1" }, { PADK_MENU, "R", "TRIANGLE" }, { PADK_MENU, "C", "L3" }, { PADK_MENU, "V", "R3" } };
    static const struct { int vk; u16 btn; } plain[] = {
        { PADKEY_UP, CELL_PAD_CTRL_UP }, { PADKEY_DOWN, CELL_PAD_CTRL_DOWN }, { PADKEY_LEFT, CELL_PAD_CTRL_LEFT }, { PADKEY_RIGHT, CELL_PAD_CTRL_RIGHT },
        { PADKEY_Z, CELL_PAD_CTRL_CROSS }, { PADKEY_X, CELL_PAD_CTRL_CIRCLE }, { PADKEY_A, CELL_PAD_CTRL_SQUARE }, { PADKEY_S, CELL_PAD_CTRL_TRIANGLE },
        { PADKEY_Q, CELL_PAD_CTRL_L1 }, { PADKEY_W, CELL_PAD_CTRL_R1 }, { PADKEY_1, CELL_PAD_CTRL_L2 }, { PADKEY_2, CELL_PAD_CTRL_R2 },
        { PADKEY_RETURN, CELL_PAD_CTRL_START }, { PADKEY_TAB, CELL_PAD_CTRL_SELECT } };
    s_pcfg.nkeys = 0;
    if (cellPad_driving_hook)
        for (unsigned i = 0; i < sizeof drive / sizeof drive[0]; i++) {
            pad_key_bind b = { pad_key_place(pad_cfg_key(drive[i].key)), 0, 0, drive[i].ctx }; b.btn = pad_cfg_ps3_button(drive[i].to, &b.kind);
            if (b.key && b.kind != 0xFF) s_pcfg.keys[s_pcfg.nkeys++] = b; }
    if (!s_pcfg.nkeys)
        for (unsigned i = 0; i < sizeof plain / sizeof plain[0]; i++) { pad_key_bind b = { plain[i].vk, 0, plain[i].btn, PADK_ALWAYS }; s_pcfg.keys[s_pcfg.nkeys++] = b; }
}
/* A map from before there was anything to say: T, if it is free. Then what cellPad_talk_held looks at, which waits for nobody. */
static volatile int s_talk_key[4]; static volatile u8 s_talk_ctx[4];
static int pad_key_code(int key, int key2, int how) { return key | key2 << 10 | how << 20; }      /* a line's keys as one number, for cellPad_key_name: a key pressed once is its own */
static void pad_cfg_talk(void)
{
#if defined(_WIN32)
    int free = !s_pcfg.talk_said && cellPad_driving_hook != NULL; for (int i = 0; i < s_pcfg.nkeys; i++) if (s_pcfg.keys[i].key == 'T' && !s_pcfg.keys[i].how) free = 0;
    if (free) { const pad_key_bind b = { 'T', PADT_TALK, 0, PADK_ALWAYS }; s_pcfg.keys[s_pcfg.nkeys++] = b; }
#endif
    int n = 0; for (int i = 0; i < s_pcfg.nkeys && n < 4; i++) if (s_pcfg.keys[i].kind == PADT_TALK) { s_talk_ctx[n] = s_pcfg.keys[i].ctx; s_talk_key[n++] = pad_key_code(s_pcfg.keys[i].key, s_pcfg.keys[i].key2, s_pcfg.keys[i].how); }
    while (n < 4) s_talk_key[n++] = 0;
}
/* A map from before one could look back: B and the thumb button of the mouse, where they are free. */
static void pad_cfg_rear(void)
{
#if defined(_WIN32)
    static const int k[2] = { 'B', VK_XBUTTON1 }; if (s_pcfg.rear_said || !cellPad_driving_hook) return;
    for (int j = 0; j < 2; j++) {
        int free = 1; for (int i = 0; i < s_pcfg.nkeys; i++) if (s_pcfg.keys[i].key == k[j] && !s_pcfg.keys[i].how && s_pcfg.keys[i].ctx != PADK_MENU) free = 0;
        if (free) { const pad_key_bind b = { k[j], PADT_REAR, 0, PADK_DRIVE }; s_pcfg.keys[s_pcfg.nkeys++] = b; } }
#endif
}
/* In menus Esc, Enter and the arrows always do what everybody expects of them, whatever the file says: with a map that takes them away nobody leaves a menu. */
static void pad_cfg_fixed_keys(void)
{
#if defined(_WIN32)
    static const struct { int vk; u16 btn; } fixed[] = { { VK_ESCAPE, CELL_PAD_CTRL_CIRCLE }, { VK_RETURN, CELL_PAD_CTRL_CROSS }, { VK_UP, CELL_PAD_CTRL_UP }, { VK_DOWN, CELL_PAD_CTRL_DOWN },
        { VK_LEFT, CELL_PAD_CTRL_LEFT }, { VK_RIGHT, CELL_PAD_CTRL_RIGHT } };
    if (!cellPad_driving_hook) return;      /* a title that does not tell its menus apart: its map is the player's own business */
    for (unsigned f = 0; f < sizeof fixed / sizeof fixed[0]; f++) {
        int there = 0, n = 0;
        for (int i = 0; i < s_pcfg.nkeys; i++) {
            pad_key_bind b = s_pcfg.keys[i];
            if (b.how) { if ((b.key == fixed[f].vk || b.key2 == fixed[f].vk) && !(b.ctx & (PADK_DRIVE | PADK_FLY))) { if (b.ctx == PADK_MENU) continue; b.ctx = PADK_DRIVE; } s_pcfg.keys[n++] = b; continue; }
            if (b.key == fixed[f].vk && !(b.ctx & (PADK_DRIVE | PADK_FLY))) {
                if (!b.kind && b.btn == fixed[f].btn) there = 1;
                else if (b.ctx == PADK_MENU) continue;
                else b.ctx = PADK_DRIVE; }
            s_pcfg.keys[n++] = b; }
        s_pcfg.nkeys = n;
        if (!there) { const pad_key_bind b = { fixed[f].vk, 0, fixed[f].btn, PADK_MENU }; s_pcfg.keys[s_pcfg.nkeys++] = b; }
    }
#endif
}
/* A stick's deadzone: percent of its way as a part of it, "fine" = PAD_DZ_FINE. Nothing in the file: PAD_DEADZONE=<percent or fine> (24 = what it was
 * before the title's own one was known: the two together took nearly half the way), else 0. */
#define PAD_DZ_FINE (-1.0f)
#define PAD_DZ_FINE_FROM 0.08f
static float pad_cfg_deadzone(const char* v)      /* v in capitals, NULL = the default */
{
    if (!v) { v = getenv("PAD_DEADZONE"); if (!v || !*v) return 0.0f; }
    if (!_stricmp(v, "FINE")) return PAD_DZ_FINE;
    const float d = (float)atof(v) / 100.0f; return d < 0.0f || d > 0.9f ? 0.0f : d;
}
/* XInput's wButtons bits, in order: UP DOWN LEFT RIGHT START BACK LS RS LB RB (10, 11 unused) A B X Y; in 10 and 11 our own bits for the triggers (PADX_LT, PADX_RT) */
static const u16 s_usual[16] = { CELL_PAD_CTRL_UP, CELL_PAD_CTRL_DOWN, CELL_PAD_CTRL_LEFT, CELL_PAD_CTRL_RIGHT,
    CELL_PAD_CTRL_START, CELL_PAD_CTRL_SELECT, CELL_PAD_CTRL_L3, CELL_PAD_CTRL_R3, CELL_PAD_CTRL_L1, CELL_PAD_CTRL_R1,
    CELL_PAD_CTRL_L2, CELL_PAD_CTRL_R2, CELL_PAD_CTRL_CROSS, CELL_PAD_CTRL_CIRCLE, CELL_PAD_CTRL_SQUARE, CELL_PAD_CTRL_TRIANGLE };
enum { PADX_LT = 0x400, PADX_RT = 0x800 };
/* What bit b of a controller presses: the player's own (driving), or the usual one of the menus. */
static u16 pad_gives(int b, int own) { return !own ? s_usual[b] : b == 10 ? s_pcfg.lt : b == 11 ? s_pcfg.rt : s_pcfg.xmap[b]; }
/* The bits that mean something else in the player's own layout: none without a pad line. */
static u16 pad_moved(void) { u16 m = 0; for (int b = 0; b < 16; b++) if (s_pcfg.xact[b] || pad_gives(b, 1) != s_usual[b]) m |= (u16)(1u << b); return m; }
/* The PS3 buttons of bit b as they are now, an action's too: 0 = a stick, nothing, or nothing with a name of its own (turbo). */
static u16 pad_means(int b, int own, u32 port)
{
    const int a = own ? s_pcfg.xact[b] : 0; if (!a) return pad_gives(b, own);
    return pad_act_buttons(a) && cellPad_action_hook ? (u16)cellPad_action_hook(a - PADT_ACT, PAD_ACT_ASK, port) : 0;
}
/* What somebody can do who only watches a match, in the order of PAD_WATCH_* (cellPad.h): the word in input.cfg (watch.E=NEXT, watchpad.RB=NEXT), the button that says it to the program, the usual key. ESC and START are the match's menu, always. */
enum { WATCH_ACTS = PAD_WATCH_N };
static const struct { const char* n; u16 btn; const char* key; } s_watch_act[WATCH_ACTS] = { { "NEXT", CELL_PAD_CTRL_R1, "E" }, { "PREV", CELL_PAD_CTRL_L1, "Q" }, { "CAMERA", CELL_PAD_CTRL_TRIANGLE, "C" }, { "FREE", CELL_PAD_CTRL_SQUARE, "V" }, { "DIRECTOR", CELL_PAD_CTRL_CROSS, "SPACE" },
    { "MAP", CELL_PAD_CTRL_SELECT, "M" }, { "BOARD", CELL_PAD_CTRL_UP, "1" }, { "NAMES", CELL_PAD_CTRL_RIGHT, "2" }, { "KILLS", CELL_PAD_CTRL_DOWN, "3" }, { "PLATE", CELL_PAD_CTRL_LEFT, "4" }, { "CLEAN", CELL_PAD_CTRL_R3, "H" }, { "KEYS", CELL_PAD_CTRL_CIRCLE, "I" },
    { "FAST", CELL_PAD_CTRL_L3, "SHIFT" }, { "UP", CELL_PAD_CTRL_R2, "R" }, { "DOWN", CELL_PAD_CTRL_L2, "F" }, { "FORWARD", 0, "W" }, { "BACK", 0, "S" }, { "LEFT", 0, "A" }, { "RIGHT", 0, "D" }, { "SLOW", 0, "CTRL" } };
#define WATCH_(a) (1u << PAD_WATCH_##a)
#define WATCH_MENU (1u << 31)          /* ESC */
#define WATCH_PRESSES (WATCH_(UP) - 1)      /* the ones before it: a press, or a button held; the others are ways of the camera */
static const u8 s_watch_usual[16] = { PAD_WATCH_BOARD, PAD_WATCH_KILLS, PAD_WATCH_PLATE, PAD_WATCH_NAMES, 0 /* START */, PAD_WATCH_MAP, PAD_WATCH_FAST, PAD_WATCH_CLEAN, PAD_WATCH_PREV, PAD_WATCH_NEXT, PAD_WATCH_DOWN, PAD_WATCH_UP, PAD_WATCH_DIRECTOR, PAD_WATCH_KEYS, PAD_WATCH_FREE, PAD_WATCH_CAMERA };
static u8 s_watch_pad[16] = { PAD_WATCH_BOARD, PAD_WATCH_KILLS, PAD_WATCH_PLATE, PAD_WATCH_NAMES, 0, PAD_WATCH_MAP, PAD_WATCH_FAST, PAD_WATCH_CLEAN, PAD_WATCH_PREV, PAD_WATCH_NEXT, PAD_WATCH_DOWN, PAD_WATCH_UP, PAD_WATCH_DIRECTOR, PAD_WATCH_KEYS, PAD_WATCH_FREE, PAD_WATCH_CAMERA };
static int pad_watch_act(const char* n) { for (int i = 0; i < WATCH_ACTS; i++) if (!strcmp(n, s_watch_act[i].n)) return i; return -1; }
static void pad_cfg_watch(void)      /* no line for one who watches: the usual keys */
{
    if (s_pcfg.watch_given) return; s_pcfg.nwatch = 0;
    for (int i = 0; i < WATCH_ACTS; i++) { const int k = pad_key_place(pad_cfg_key(s_watch_act[i].key)); if (k) { s_pcfg.watch[s_pcfg.nwatch].key = k; s_pcfg.watch[s_pcfg.nwatch++].act = (u8)i; } }
}
static void pad_cfg_again(void) { memset(&s_pcfg, 0, sizeof s_pcfg); }      /* (whoever calls holds the lock) */
static void pad_cfg_more(const pad_rule* r)      /* the last line about an input counts; one with NONE takes it away */
{
    int at = 0; while (at < s_pcfg.nmore && !(s_pcfg.more[at].how == r->how && s_pcfg.more[at].a == r->a && s_pcfg.more[at].b == r->b && s_pcfg.more[at].ctx == r->ctx)) at++;
    if (r->ctx != PADK_WATCH && !r->kind && !r->btn) { if (at < s_pcfg.nmore) s_pcfg.more[at] = s_pcfg.more[--s_pcfg.nmore]; return; }
    if (at < PAD_MORE) { s_pcfg.more[at] = *r; if (at == s_pcfg.nmore) s_pcfg.nmore++; }
}
static u8 s_more_on[PAD_MAX_HOST_PORTS][PAD_MORE], s_key_on[128 + 9]; static pad_in s_in[PAD_MAX_HOST_PORTS][3][PADI_N], s_kin[3][PAD_VKS]; static u8 s_ways[PAD_MAX_HOST_PORTS];      /* three times: while driving, in menus, while watching */
static void pad_cfg_used(void)      /* the end of the reading */
{
    memset(s_more_on, 0, sizeof s_more_on); memset(s_key_on, 0, sizeof s_key_on); memset(s_pcfg.used, 0, sizeof s_pcfg.used); s_pcfg.nused = 0;
    for (int i = 0; i < s_pcfg.nkeys; i++) if (s_pcfg.keys[i].how) { s_pcfg.used[s_pcfg.keys[i].key] = s_pcfg.used[s_pcfg.keys[i].key2] = 1; s_pcfg.nused++; }
    for (int i = 0; i < s_pcfg.nwatch; i++) if (s_pcfg.watch[i].how) { s_pcfg.used[s_pcfg.watch[i].key] = s_pcfg.used[s_pcfg.watch[i].key2] = 1; s_pcfg.nused++; }
    s_pcfg.used[0] = 0;
}
static void pad_cfg_load(void)
{
    if (s_pcfg.loaded) return;
    s_pcfg.loaded = 1;
    s_pcfg.dz_left = s_pcfg.dz_right = pad_cfg_deadzone(NULL); s_pcfg.trig = 30; s_pcfg.vib = 100; s_pcfg.push = 100; s_pcfg.light = s_pcfg.touch = 1;
    s_pcfg.curve = 1.0f; s_pcfg.sens_right = 1.0f;
    memcpy(s_pcfg.xmap, s_usual, sizeof s_usual); s_pcfg.xmap[10] = s_pcfg.xmap[11] = 0; s_pcfg.lt = CELL_PAD_CTRL_L2; s_pcfg.rt = CELL_PAD_CTRL_R2;
    s_pcfg.mouse_stick = 1; s_pcfg.mouse_speed = 100; s_pcfg.talk = 1u << 5; s_pcfg.talk_said = 0; s_pcfg.rear = 1; s_pcfg.rear_said = 0;
    const char* path = getenv("PAD_CONFIG"); if (!path || !*path) path = "input.cfg";
    FILE* f = fopen(path, "r"); if (!f) { memcpy(s_watch_pad, s_watch_usual, 16); pad_cfg_default_keys(); pad_cfg_talk(); pad_cfg_watch(); pad_cfg_used(); return; }
    static const char* const pads[16] = { "UP", "DOWN", "LEFT", "RIGHT", "START", "BACK", "LS", "RS", "LB", "RB", "", "", "A", "B", "X", "Y" };
    char line[256]; int n = 0; u8 watch_pad[16]; memcpy(watch_pad, s_watch_usual, 16);
    while (fgets(line, sizeof line, f)) {
        char* h = strchr(line, '#'); if (h) *h = 0;
        char k[96], v[96]; if (sscanf(line, " %95[^= \t] = %95s", k, v) != 2) continue;
        for (char* c = v; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
        n++;
        if (!strcmp(k, "deadzone_left")) s_pcfg.dz_left = pad_cfg_deadzone(v);
        else if (!strcmp(k, "deadzone_right")) s_pcfg.dz_right = pad_cfg_deadzone(v);
        else if (!strcmp(k, "trigger_threshold")) s_pcfg.trig = atoi(v);
        else if (!strcmp(k, "stick_curve")) s_pcfg.curve = (float)atof(v);
        else if (!strcmp(k, "sensitivity_right")) s_pcfg.sens_right = (float)atof(v) / 100.0f;
        else if (!strcmp(k, "invert_right_y")) s_pcfg.invert_ry = atoi(v) != 0;
        else if (!strcmp(k, "vibration")) s_pcfg.vib = atoi(v);
        else if (!strcmp(k, "trigger_effects")) s_pcfg.push = atoi(v) < 0 ? 0 : atoi(v) > 200 ? 200 : atoi(v);
        else if (!strcmp(k, "light_bar")) s_pcfg.light = atoi(v) != 0;
        else if (!strcmp(k, "touch_pad")) s_pcfg.touch = !strcmp(v, "OFF") || !strcmp(v, "0") ? 0 : !strcmp(v, "CAMERA") ? 2 : 1;
        else if (!strcmp(k, "mouse_stick")) s_pcfg.mouse_stick = !strcmp(v, "LEFT") ? 2 : !strcmp(v, "OFF") || !strcmp(v, "0") ? 0 : 1;
        else if (!strcmp(k, "mouse_speed")) s_pcfg.mouse_speed = atoi(v);
        else if (!strcmp(k, "mouse_invert_y")) s_pcfg.mouse_inv_y = atoi(v) != 0;
        else if (!strcmp(k, "prompts")) s_pcfg.prompts = !strcmp(v, "XBOX") ? 2 : !strcmp(v, "PS") ? 3 : !strcmp(v, "SWITCH") ? 5 : !strcmp(v, "KEYS") ? 1 : 0;
        else if (!strcmp(k, "rear_view")) s_pcfg.rear = strcmp(v, "OFF") && strcmp(v, "NO") && strcmp(v, "FALSE") && strcmp(v, "NONE") && !(v[0] >= '0' && v[0] <= '9' && !atoi(v));
        else if (!strcmp(k, "talk_button")) { s_pcfg.talk = !strcmp(v, "LT") ? 1u << 10 : !strcmp(v, "RT") ? 1u << 11 : 0; for (int i = 0; i < 16; i++) if (pads[i][0] && !strcmp(v, pads[i])) s_pcfg.talk = (u16)(1u << i); }
        else if (!strncmp(k, "pad.", 4)) {
            char b[32]; snprintf(b, sizeof b, "%s", k + 4); for (char* c = b; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
            u8 kind = 0; const u16 to = pad_cfg_ps3_button(v, &kind);
            if (kind == 0xFF) continue;         /* a word of a later version, or a slip: the button stays what it was */
            u8 how; int in, with; if (!pad_cfg_input(b, pad_cfg_in, -1, &how, &in, &with)) continue;
            if (how || in >= PADI_WAYS) { const pad_rule r = { how, (u8)in, (u8)with, PADK_DRIVE, kind, to }; pad_cfg_more(&r); continue; }
            const int at = in;
            if (kind == PADT_TALK) { s_pcfg.talk = (u16)(1u << at); continue; }      /* talk_button's other name: a short press stays what it is */
            s_pcfg.xact[at] = kind; if (at == 10) s_pcfg.lt = to; else if (at == 11) s_pcfg.rt = to; else s_pcfg.xmap[at] = to;
        } else if (!strncmp(k, "watchpad.", 9)) {
            char b[32]; snprintf(b, sizeof b, "%s", k + 9); for (char* c = b; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
            u8 how; int at, with; const int act = pad_watch_act(v); if (!pad_cfg_input(b, pad_cfg_in, -1, &how, &at, &with) || at == 4 || (how == PADH_WITH && with == 4) || act < 0) continue;      /* START is the menu */
            if (how || at >= PADI_WAYS) { const pad_rule r = { how, (u8)at, (u8)with, PADK_WATCH, (u8)act, 0 }; if (act <= PAD_WATCH_DOWN) pad_cfg_more(&r); } else watch_pad[at] = (u8)act;
        } else if (!strncmp(k, "watch.", 6)) {
            char b[32]; snprintf(b, sizeof b, "%s", k + 6); for (char* c = b; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
            u8 how; int vk, vk2; const int act = pad_watch_act(v), is = pad_cfg_input(b, pad_cfg_key, 0, &how, &vk, &vk2); s_pcfg.watch_given = 1;
            if (is && vk > 0 && vk < 256 && vk2 < 256 && act >= 0 && !strstr(b, "ESC") && s_pcfg.nwatch < 40) { s_pcfg.watch[s_pcfg.nwatch].how = how; s_pcfg.watch[s_pcfg.nwatch].key2 = vk2; s_pcfg.watch[s_pcfg.nwatch].key = vk; s_pcfg.watch[s_pcfg.nwatch++].act = (u8)act; }      /* (the wheel has numbers past 255: it moves the camera) */
        } else if ((!strncmp(k, "key.", 4) || !strncmp(k, "drive.", 6) || !strncmp(k, "fly.", 4) || !strncmp(k, "menu.", 5)) && s_pcfg.nkeys < 128) {
            const u8 ctx = k[0] == 'd' ? PADK_DRIVE : k[0] == 'm' ? PADK_MENU : k[0] == 'f' ? PADK_FLY : PADK_ALWAYS;
            char b[32]; snprintf(b, sizeof b, "%s", strchr(k, '.') + 1); for (char* c = b; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
            u8 kind = 0, how; const u16 to = pad_cfg_ps3_button(v, &kind); int vk, vk2; if (!pad_cfg_input(b, pad_cfg_key, 0, &how, &vk, &vk2)) vk = 0;
            s_pcfg.keys_given = 1; if (kind == PADT_TALK || !strcmp(b, "T")) s_pcfg.talk_said = 1; if (kind == PADT_REAR) s_pcfg.rear_said = 1;
            if (vk && kind != 0xFF && (to || kind)) { s_pcfg.keys[s_pcfg.nkeys].key = vk; s_pcfg.keys[s_pcfg.nkeys].kind = kind; s_pcfg.keys[s_pcfg.nkeys].btn = to; s_pcfg.keys[s_pcfg.nkeys].ctx = ctx; s_pcfg.keys[s_pcfg.nkeys].how = how; s_pcfg.keys[s_pcfg.nkeys].key2 = vk2; s_pcfg.nkeys++; }
        }
    }
    fclose(f);
    if (!s_pcfg.keys_given) pad_cfg_default_keys(); else { pad_cfg_rear(); pad_cfg_fixed_keys(); }
    pad_cfg_talk(); pad_cfg_watch(); memcpy(s_watch_pad, watch_pad, 16);
    for (int i = 0; i < 16; i++) if (s_pcfg.xact[i] == PADT_REAR) s_pcfg.rear = 0;      /* he has a button for it: L3 is L3 */
    for (int i = 0; i < s_pcfg.nmore; i++) if (s_pcfg.more[i].ctx == PADK_DRIVE && s_pcfg.more[i].kind == PADT_REAR) s_pcfg.rear = 0;
    pad_cfg_used();
    if (s_pcfg.mouse_speed < 5 || s_pcfg.mouse_speed > 1000) s_pcfg.mouse_speed = 100;
    if (s_pcfg.curve < 0.2f || s_pcfg.curve > 5.0f) s_pcfg.curve = 1.0f;
    if (s_pcfg.sens_right < 0.1f || s_pcfg.sens_right > 4.0f) s_pcfg.sens_right = 1.0f;
    if (s_pcfg.trig < 0 || s_pcfg.trig > 254) s_pcfg.trig = 30;
    if (s_pcfg.vib < 0) s_pcfg.vib = 0; if (s_pcfg.vib > 200) s_pcfg.vib = 200;
    char dz[2][8]; for (int i = 0; i < 2; i++) { const float d = i ? s_pcfg.dz_right : s_pcfg.dz_left; if (d < 0.0f) snprintf(dz[i], 8, "fine"); else snprintf(dz[i], 8, "%.0f%%", d * 100.0f); }
    printf("[cellPad] %s: %d settings (deadzones %s/%s, trigger %d, curve %.2f, vibration %d%%, %d keys)\n",
           path, n, dz[0], dz[1], s_pcfg.trig, s_pcfg.curve, s_pcfg.vib, s_pcfg.nkeys);
    fflush(stdout);
}

/* ---- the mouse: moves and wheel come from the window (raw input), its buttons are keys like any other ---- */
static volatile int s_kb_player;           /* the keyboard and the mouse are a player of their own on port 0, the controllers begin at port 1 (cellPad_keyboard_player) */
static volatile int s_keyboard_plays;      /* player 1 has the keyboard and the mouse at the moment (pad_keyboard_turn) */
static volatile int s_stands = -1;         /* the port whose page the other players work now (pad_stand_in), -1 = none */
static volatile long s_mouse_dx, s_mouse_dy, s_wheel[2], s_look_dx, s_look_way, s_aim_dx, s_aim_dy;
void cellPad_mouse_move(int dx, int dy)
{
    __atomic_fetch_add(&s_mouse_dx, (long)dx, __ATOMIC_RELAXED); __atomic_fetch_add(&s_mouse_dy, (long)dy, __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_look_dx, (long)dx, __ATOMIC_RELAXED); __atomic_fetch_add(&s_look_way, labs((long)dx) + labs((long)dy), __ATOMIC_RELAXED);
    __atomic_fetch_add(&s_aim_dx, (long)dx, __ATOMIC_RELAXED); __atomic_fetch_add(&s_aim_dy, (long)dy, __ATOMIC_RELAXED);
}
int cellPad_mouse_look(double* counts, double* way)
{
#if PAD_BACKEND_XINPUT
    if (s_kf > 0 && pad_lock_try()) { pad_keys_file(); pad_unlock(); }      /* the scripted mouse moves with every frame too */
#endif
    const long dx = __atomic_exchange_n(&s_look_dx, 0, __ATOMIC_RELAXED), w = __atomic_exchange_n(&s_look_way, 0, __ATOMIC_RELAXED);
    const int on = s_keyboard_plays && s_pcfg.loaded && s_pcfg.mouse_stick == 1, takes = on && !cellPad_keys_off;
    *counts = takes ? (double)dx * s_pcfg.mouse_speed / 100.0 : 0.0; *way = takes ? (double)w : 0.0;
    return on;
}
int cellPad_mouse_aim(double* right, double* up)
{
#if PAD_BACKEND_XINPUT
    if (s_kf > 0 && pad_lock_try()) { pad_keys_file(); pad_unlock(); }
#endif
    const long dx = __atomic_exchange_n(&s_aim_dx, 0, __ATOMIC_RELAXED), dy = __atomic_exchange_n(&s_aim_dy, 0, __ATOMIC_RELAXED);
    const int on = s_keyboard_plays && s_pcfg.loaded && s_pcfg.mouse_stick; const double k = on && !cellPad_keys_off ? s_pcfg.mouse_speed / 100.0 : 0.0;
    *right = (double)dx * k; *up = (double)(s_pcfg.mouse_inv_y ? dy : -dy) * k;
    return on;
}
void cellPad_mouse_wheel(int delta) { static int rest; rest += delta; for (; rest >= 120; rest -= 120) if (s_wheel[0] < 3) __atomic_fetch_add(&s_wheel[0], 1, __ATOMIC_RELAXED); for (; rest <= -120; rest += 120) if (s_wheel[1] < 3) __atomic_fetch_add(&s_wheel[1], 1, __ATOMIC_RELAXED); }
int cellPad_mouse_notches(void) { const int up = (int)__atomic_exchange_n(&s_wheel[0], 0, __ATOMIC_RELAXED); return up - (int)__atomic_exchange_n(&s_wheel[1], 0, __ATOMIC_RELAXED); }
static unsigned long long pad_now_us(void);
static int pad_wheel_down(int w)     /* a notch is a press of 50 ms, then 30 ms let go */
{
    static unsigned long long until[2], gap[2]; const unsigned long long t = pad_now_us();
    if (t < until[w]) return 1;
    if (t < gap[w] || __atomic_load_n(&s_wheel[w], __ATOMIC_RELAXED) <= 0) return 0;
    __atomic_fetch_sub(&s_wheel[w], 1, __ATOMIC_RELAXED); until[w] = t + 50000; gap[w] = t + 80000; return 1;
}
/* What is to count from its first step on goes past the title's own deadzone: the mouse, and a stick with deadzone_left/right=fine. Twisted Metal
 * (0x5C19B8, all four axes): the bytes 90 to 165 are nothing, of the others (byte / 127.5 - 1 -+ 0.2890625) * 1.4065934 is the tilt. a: that tilt,
 * 0..1; low = to the left or up. All the way is 0 and 255, never 1: the title has a rule that takes nothing less (pad_stick_cfg). PAD_OWN_EDGE=0: as it was, the mouse with 0.24 for the
 * deadzone (a slow hand moved nothing), stick_curve over the deadzone too (which grew with it). */
#define PAD_OWN_DEADZONE 0.2890625
static int pad_own_edge(void) { static int on = -1; if (on < 0) { const char* e = getenv("PAD_OWN_EDGE"); on = !e || *e != '0'; } return on; }
static u8 pad_past_own(double a, int low)
{
    if (a <= 0.0) return 128;
    const double o = PAD_OWN_DEADZONE + (1.0 - PAD_OWN_DEADZONE) * (a > 1.0 ? 1.0 : a); const int v = (int)(127.5 + (low ? -127.5 : 127.5) * o + 0.5);
    return (u8)(low ? v > 89 ? 89 : v < 0 ? 0 : v : v < 166 ? 166 : v > 255 ? 255 : v);
}
static u8 pad_mouse_byte(double a, int low)
{
    if (pad_own_edge()) return pad_past_own(a, low);
    const double o = a <= 0.0 ? 0.0 : 0.24 + 0.76 * a; return (u8)(128.0 + (low ? -128.0 : 127.0) * (o > 1.0 ? 1.0 : o));
}
/* A moved mouse as a tilted stick: how far = how fast. What one report cannot hold is carried over for a moment, so a flick is not lost. */
static void pad_mouse_stick(u8* x, u8* y)
{
    static double rest[2], v[2]; static unsigned long long last; static u8 out[2] = { 128, 128 };
    const unsigned long long t = pad_now_us(); const double dt = last ? (double)(t - last) * 1e-6 : 0.0;
    if (!last || dt > 0.25) { last = t; __atomic_exchange_n(&s_mouse_dx, 0, __ATOMIC_RELAXED); __atomic_exchange_n(&s_mouse_dy, 0, __ATOMIC_RELAXED); rest[0] = rest[1] = v[0] = v[1] = 0; out[0] = out[1] = 128; }
    else if (dt >= 0.003) {
        last = t; const double full = 3000.0 * 100.0 / s_pcfg.mouse_speed, most = full * dt, keep = full * 0.06;
        const long d[2] = { __atomic_exchange_n(&s_mouse_dx, 0, __ATOMIC_RELAXED), __atomic_exchange_n(&s_mouse_dy, 0, __ATOMIC_RELAXED) };
        for (int i = 0; i < 2; i++) {
            rest[i] += i && s_pcfg.mouse_inv_y ? -(double)d[i] : (double)d[i];
            const double take = rest[i] > most ? most : rest[i] < -most ? -most : rest[i];
            rest[i] -= take; if (rest[i] > keep) rest[i] = keep; if (rest[i] < -keep) rest[i] = -keep;
            v[i] += (take / most - v[i]) * (dt >= 0.02 ? 1.0 : dt / 0.02);
            const double a = v[i] < 0 ? -v[i] : v[i];
            out[i] = pad_mouse_byte(a < 0.02 ? 0.0 : a, v[i] < 0);
        }
    }
    if (out[0] != 128) *x = out[0];
    if (out[1] != 128) *y = out[1];
}

/* The mouse up and down in a car: the view goes up with the right stick and stays there until the stick comes back. The stick held back with
 * the view level is reverse in some layouts, so no more comes back than went up. A nudge while clicking or steering the pointer aside is none. */
static u8 pad_mouse_up(void)
{
    static double up, sum[2], v; static unsigned long long last, moved; static int on;      /* up: tilt x seconds, 0.15 = all the way */
    const unsigned long long t = pad_now_us(); const double dt = last ? (double)(t - last) * 1e-6 : 0.0; const long dy0 = __atomic_exchange_n(&s_mouse_dy, 0, __ATOMIC_RELAXED);
    const double dx = (double)__atomic_load_n(&s_mouse_dx, __ATOMIC_RELAXED), dy = s_pcfg.mouse_inv_y ? (double)dy0 : (double)-dy0;
    last = t; if (dt > 0.25 || dt <= 0.0) { sum[0] = sum[1] = v = 0; on = 0; return 128; }
    sum[0] += dx < 0 ? -dx : dx; sum[1] += dy; if (dy != 0) moved = t;
    if (t - moved > 200000) { sum[0] = sum[1] = 0; on = 0; }
    const double most = sum[1] < 0 ? -sum[1] : sum[1]; if (!on && most > 80 && most > sum[0]) { on = 1; v = sum[1]; } else if (on) v += dy;
    if (!on || v == 0) return 128;
    const double full = 2000.0 * 100.0 / s_pcfg.mouse_speed * dt; double a = v / full; a = a > 1 ? 1 : a < -1 ? -1 : a; v -= a * full;
    if (v < 1 && v > -1) v = 0;
    if (a < 0 && up <= -0.02) { v = 0; return 128; }
    up += a < 0 ? a * dt * 0.4 : a * dt; if (up > 0.15) up = 0.15;      /* the way back is slower */
    return pad_mouse_byte(a < 0 ? -a : a, a > 0);
}

/* Which lines count now; *how = the hook's answer. */
static int pad_ctx_mask(int* how)
{
    const int h = cellPad_driving_hook ? cellPad_driving_hook() : 0; if (how) *how = h;
    return !cellPad_driving_hook ? PADK_DRIVE | PADK_MENU : (h & PAD_DRIVE_FLIES) ? PADK_DRIVE | PADK_FLY : h ? PADK_DRIVE : PADK_MENU;
}
#if PAD_BACKEND_XINPUT
/* 1 = the player's own controller layout counts on this port now, 0 = he is in a menu: the usual one. PAD_OWN_IN_MENUS=1: his own everywhere, as it was before. */
/* On this port the sticks are the title's own at the moment, also where a job lies on one of their directions: in the air, through a sight, while he steers a weapon. */
static int pad_sticks_free(u32 port)
{
    const int h = !cellPad_driving_hook ? 0 : port && cellPad_port_drives_hook ? cellPad_port_drives_hook(port) : cellPad_driving_hook(); return h & (PAD_DRIVE_FLIES | PAD_DRIVE_AIMS | PAD_DRIVE_RIDES);
}
/* A job that only the car on the ground has: on a direction of a stick it gives way there (the page says so); a weapon, the map, talking, going up stay. */
static int pad_ground_job(int kind)
{
    const int a = kind - PADT_ACT; if (kind >= PADT_LS_UP && kind <= PADT_RS_RIGHT) return 1;
    return kind >= PADT_ACT && (a == PAD_ACT_GAS || a == PAD_ACT_BRAKE || a == PAD_ACT_TURN || a == PAD_ACT_DASH || a == PAD_ACT_REVERSE || a == PAD_ACT_REVTURBO || a == PAD_ACT_JUMP || a == PAD_ACT_DETONATE || a == PAD_ACT_REARVIEW || a == PAD_ACT_LIGHTS || a == PAD_ACT_DOORS);
}
static int pad_own_now(u32 port)
{
    static int all = -1; if (all < 0) { const char* e = getenv("PAD_OWN_IN_MENUS"); all = e && *e == '1'; }
    return all || !cellPad_driving_hook ? 1 : cellPad_port_drives_hook ? cellPad_port_drives_hook(port) != 0 : cellPad_driving_hook() != 0;
}
#endif
/* The PS3 buttons of a line (an action's as they are now), 0 = a stick or nothing. */
static u16 pad_bind_buttons(const pad_key_bind* b)
{
    if (!b->kind) return b->btn;
    return pad_act_buttons(b->kind) && cellPad_action_hook ? (u16)cellPad_action_hook(b->kind - PADT_ACT, PAD_ACT_ASK, 0) : 0;
}
/* For button prompts: the key (a virtual-key code or a wheel code) that presses a PS3 button while driving or in a menu, 0 = none;
 * a key's name in input.cfg; the controller button (pad.* name) that gives a PS3 button; whose symbols to show (PAD_KIND_*). */
int cellPad_key_for(u16 button, int driving)
{
    int k = 0; pad_lock(); pad_cfg_load();
    for (int more = 0; more < 2 && !k; more++)      /* a key pressed once first */
        for (int i = 0; i < s_pcfg.nkeys && !k; i++) if (!s_pcfg.keys[i].how == !more && pad_bind_buttons(&s_pcfg.keys[i]) == button && (!s_pcfg.keys[i].ctx || s_pcfg.keys[i].ctx == (driving ? PADK_DRIVE : PADK_MENU))) k = pad_key_code(s_pcfg.keys[i].key, s_pcfg.keys[i].key2, s_pcfg.keys[i].how);
    pad_unlock(); return k;
}
/* 1 = the player's key map uses this key; while he watches a match, that one's too. */
int cellPad_key_bound(int key)
{
    int is = 0; pad_lock(); pad_cfg_load();
    for (int i = 0; i < s_pcfg.nkeys && !is; i++) is = s_pcfg.keys[i].key == key || (key && s_pcfg.keys[i].key2 == key);
    if (cellPad_driving_hook && (cellPad_driving_hook() & PAD_DRIVE_WATCH)) for (int i = 0; i < s_pcfg.nwatch && !is; i++) is = s_pcfg.watch[i].key == key || (key && s_pcfg.watch[i].key2 == key);
    pad_unlock(); return is;
}
int cellPad_key_doing(const char* to, int flies)
{
    u8 kind = 0; const u16 btn = pad_cfg_ps3_button(to, &kind); int k = 0; if (kind == 0xFF) return 0;
    pad_lock(); pad_cfg_load();
    for (int pass = flies ? 0 : 1; pass < 2 && !k; pass++)
        for (int i = 0; i < s_pcfg.nkeys && !k; i++) if (s_pcfg.keys[i].kind == kind && s_pcfg.keys[i].btn == btn && s_pcfg.keys[i].ctx == (pass ? PADK_DRIVE : PADK_FLY)) k = pad_key_code(s_pcfg.keys[i].key, s_pcfg.keys[i].key2, s_pcfg.keys[i].how);
    pad_unlock(); return k;
}
int cellPad_key_down(int key) { return pad_host_window_focused() && pad_key_down(key); }
const char* cellPad_key_name(int key)
{
#if defined(_WIN32)
    static const char* const f[12] = { "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12" };
    static char one[128][2];
    if (key >= 1 << 20) {      /* pad_key_code */
        static char two[4][40]; static int n; char* const t = two[n = (n + 1) & 3]; pad_in_text(t, sizeof two[0], cellPad_key_name(key & 1023), key >> 10 & 1023 ? cellPad_key_name(key >> 10 & 1023) : "", key >> 20); return t; }
    if ((key >= 'A' && key <= 'Z') || (key >= '0' && key <= '9')) { one[key][0] = (char)key; return one[key]; }
    if (key >= VK_F1 && key < VK_F1 + 12) return f[key - VK_F1];
    for (unsigned i = 0; i < sizeof s_key_names / sizeof s_key_names[0]; i++) if (s_key_names[i].vk == key) return s_key_names[i].n;
#endif
    (void)key; return "";
}
static const char* pad_rule_name(const pad_rule* r) { static char t[4][24]; static int n; n = (n + 1) & 3; pad_in_text(t[n], sizeof t[0], s_in_names[r->a], s_in_names[r->b], r->how); return t[n]; }
static u16 pad_rule_buttons(const pad_rule* r) { return !r->kind ? r->btn : pad_act_buttons(r->kind) && cellPad_action_hook ? (u16)cellPad_action_hook(r->kind - PADT_ACT, PAD_ACT_ASK, 0) : 0; }
const char* cellPad_pad_name_for(u16 button, int driving)
{
    static const char* const n[16] = { "UP", "DOWN", "LEFT", "RIGHT", "START", "BACK", "LS", "RS", "LB", "RB", "LT", "RT", "A", "B", "X", "Y" }; const char* r = "";
    const int own = driving || !cellPad_driving_hook;
    pad_lock(); pad_cfg_load();
    if (pad_means(10, own, 0) == button) r = "LT"; else if (pad_means(11, own, 0) == button) r = "RT"; else for (int i = 0; i < 16; i++) if (pad_means(i, own, 0) == button) { r = n[i]; break; }
    for (int i = 0; own && !*r && i < s_pcfg.nmore; i++) if (s_pcfg.more[i].ctx == PADK_DRIVE && pad_rule_buttons(&s_pcfg.more[i]) == button) r = pad_rule_name(&s_pcfg.more[i]);
    pad_unlock(); return r;
}
/* The controller's button with this word in its own line, "" = none has one. */
const char* cellPad_pad_name_doing(const char* to)
{
    static const char* const n[16] = { "UP", "DOWN", "LEFT", "RIGHT", "START", "BACK", "LS", "RS", "LB", "RB", "LT", "RT", "A", "B", "X", "Y" };
    u8 kind = 0; pad_cfg_ps3_button(to, &kind); if (!kind || kind == 0xFF) return ""; int at = -1;
    pad_lock(); pad_cfg_load(); for (int i = 0; i < 16 && at < 0; i++) if (s_pcfg.xact[i] == kind) at = i;
    const char* r = at < 0 ? "" : n[at]; for (int i = 0; at < 0 && !*r && i < s_pcfg.nmore; i++) if (s_pcfg.more[i].ctx == PADK_DRIVE && s_pcfg.more[i].kind == kind) r = pad_rule_name(&s_pcfg.more[i]);
    pad_unlock(); return r;
}
int cellPad_rear_default(void) { pad_lock(); pad_cfg_load(); const int r = s_pcfg.rear; pad_unlock(); return r; }
volatile int cellPad_talk_on, cellPad_talk_arrows;
const char* cellPad_talk_button(void)
{
    static const char* const n[16] = { "UP", "DOWN", "LEFT", "RIGHT", "START", "BACK", "LS", "RS", "LB", "RB", "LT", "RT", "A", "B", "X", "Y" };
    pad_lock(); pad_cfg_load(); const u16 b = s_pcfg.talk; pad_unlock(); for (int i = 0; i < 16; i++) if (b == 1u << i) return n[i]; return b ? "" : cellPad_pad_name_doing("TALK");
}
int cellPad_talk_key(int driving)
{
    pad_lock(); pad_cfg_load(); pad_unlock(); for (int i = 0; i < 4; i++) if (s_talk_key[i] && (!s_talk_ctx[i] || s_talk_ctx[i] == (driving ? PADK_DRIVE : PADK_MENU))) return s_talk_key[i]; return 0;
}
/* 1 = the player has given his controller a layout of his own: while he drives its buttons are others than in the menus. */
int cellPad_pad_own(void) { pad_lock(); pad_cfg_load(); const int own = cellPad_driving_hook && (pad_moved() || s_pcfg.nmore); pad_unlock(); return own; }
/* 1 = with lines that name PS3 buttons (from before there were actions, and the launcher's): they mean the title's classic layout. An action is the same in all three, and so are the d-pad, Start and Select. */
int cellPad_pad_classic(void)
{
    const u16 same = CELL_PAD_CTRL_UP | CELL_PAD_CTRL_DOWN | CELL_PAD_CTRL_LEFT | CELL_PAD_CTRL_RIGHT | CELL_PAD_CTRL_START | CELL_PAD_CTRL_SELECT;
    pad_lock(); pad_cfg_load(); int is = 0; for (int b = 0; b < 16; b++) if (!s_pcfg.xact[b] && pad_gives(b, 1) != s_usual[b] && (pad_gives(b, 1) & ~same)) is = 1;
    pad_unlock(); return is && cellPad_driving_hook;
}
int cellPad_prompt_kind(void)
{
    pad_lock(); pad_cfg_load(); const int p = s_pcfg.prompts; pad_unlock(); if (p) return p - 1;
    if (s_kb_player) for (u32 i = 1; i < PAD_MAX_HOST_PORTS; i++) { const int k = cellPad_port_kind(i); if (k) return k; }      /* one line for two players: the controller's */
    return cellPad_port_kind(0);
}
/* The keyboard and mouse play, and the mouse moves a stick right now: the window keeps the pointer in and out of sight. */
int cellPad_mouse_taken(void) { return s_keyboard_plays && s_pcfg.loaded && s_pcfg.mouse_stick && (!cellPad_driving_hook || cellPad_driving_hook()); }

/* Pressure-sensitive buttons: XInput and keys have digital only, so 0 or 255 */
static void pad_press_from_buttons(PadHostState* h, u16 btns)
{
    h->press_up       = (btns & CELL_PAD_CTRL_UP)       ? 255 : 0;
    h->press_down     = (btns & CELL_PAD_CTRL_DOWN)     ? 255 : 0;
    h->press_left     = (btns & CELL_PAD_CTRL_LEFT)     ? 255 : 0;
    h->press_right    = (btns & CELL_PAD_CTRL_RIGHT)    ? 255 : 0;
    h->press_triangle = (btns & CELL_PAD_CTRL_TRIANGLE) ? 255 : 0;
    h->press_circle   = (btns & CELL_PAD_CTRL_CIRCLE)   ? 255 : 0;
    h->press_cross    = (btns & CELL_PAD_CTRL_CROSS)    ? 255 : 0;
    h->press_square   = (btns & CELL_PAD_CTRL_SQUARE)   ? 255 : 0;
    h->press_l1       = (btns & CELL_PAD_CTRL_L1)       ? 255 : 0;
    h->press_r1       = (btns & CELL_PAD_CTRL_R1)       ? 255 : 0;
}

/* What the held keys and buttons of a player do now, put together. */
typedef struct { u16 btns, off; u32 stick, acts; } pad_doing;      /* PS3 buttons; those let go for the moment; bit (kind - 1) per LS_/RS_ direction; bit PAD_ACT_* */
static u32 s_act_presses[PAD_MAX_HOST_PORTS][PAD_ACT_N]; static unsigned long long s_dash_gas[PAD_MAX_HOST_PORTS];
u32 cellPad_acts(u32 port) { return port < PAD_MAX_HOST_PORTS ? s_host_state[port].acts : 0; }
u32 cellPad_act_presses(u32 port, int act) { return port < PAD_MAX_HOST_PORTS && act >= 0 && act < (int)PAD_ACT_N ? s_act_presses[port][act] : 0; }
static void pad_do(u32 port, int kind, unsigned held_ms, int fresh, pad_doing* d)      /* a line that is no plain button (PADT_*); fresh: once for each press */
{
    if (kind < PADT_ACT) { d->stick |= 1u << (kind - 1); return; }
    const int a = kind - PADT_ACT; d->acts |= 1u << a;
    if (fresh) { s_act_presses[port][a]++; if (a == PAD_ACT_DASH) { pad_dash_start(port); s_dash_gas[port] = pad_now_ms() + 250; } }
    if (!pad_act_buttons(kind) || !cellPad_action_hook) return;
    const unsigned long long b = cellPad_action_hook(a, held_ms, port); d->btns |= (u16)b; d->stick |= (u32)(b >> 16) & 0xFFu; d->off |= (u16)(b >> 32);
}
/* A press that belongs to a double one or to a pair is nothing else, but for this: with the double press the gas stays down and the car goes on steering, unless the new job drives, too. */
static int pad_goes_on(int kind, u16 btn, int job, u32 port)
{
    if (kind >= PADT_LS_UP && kind <= PADT_LS_RIGHT) return 1;
    if (job == PADT_ACT + PAD_ACT_REVERSE || job == PADT_ACT + PAD_ACT_REVTURBO || job == PADT_ACT + PAD_ACT_BRAKE) return 0;
    return kind == PADT_ACT + PAD_ACT_GAS || (!kind && btn && cellPad_action_hook && (u16)cellPad_action_hook(PAD_ACT_GAS, PAD_ACT_ASK, port) == btn);
}
/* The title dashes only with the gas down: the button for it holds it while the flick plays, unless he drives backwards or has it down already. ry: where the player's own right stick is (reverse in two of the
 * three layouts): past the title's deadzone it is held back. */
static void pad_do_dash(u32 port, pad_doing* d, u8 ry)
{
    if (!s_dash_gas[port] || !cellPad_action_hook) return; if (pad_now_ms() >= s_dash_gas[port]) { s_dash_gas[port] = 0; return; }
    const unsigned long long back = cellPad_action_hook(PAD_ACT_REVERSE, PAD_ACT_ASK, port), gas = cellPad_action_hook(PAD_ACT_GAS, PAD_ACT_ASK, port);
    if ((d->btns & (u16)back) || (d->stick & (u32)(back >> 16) & 0xFFu) || ((back >> 16 & 1u << (PADT_RS_DOWN - 1)) && ry > 165)) return; d->btns |= (u16)gas; d->stick |= (u32)(gas >> 16) & 0xFFu;
}

/* A key held across the change from menu to match (or back) says nothing in the new one until it is pressed again. Looked at with every sweep, whoever plays: a controller chose the match, and
 * the first W in it was taken for one held since the menu. */
static u8 s_key_stale[sizeof s_pcfg.keys / sizeof s_pcfg.keys[0]]; static int s_key_ctx, s_key_how, s_key_turned;
/* The keys of somebody who only watches a match (PAD_DRIVE_WATCH), bit for bit s_watch_act. What is held when that begins, or when a page over it closes, counts after it was let go; not what flies the camera. */
static u32 pad_watch_acts(int turned)
{
#if defined(_WIN32)
    static u32 stale; u32 b = 0; pad_in* const in = s_kin[2];
    for (int i = 0; i < s_pcfg.nwatch; i++) if (s_pcfg.watch[i].how == PADH_WITH && pad_in_pair(&in[s_pcfg.watch[i].key], &in[s_pcfg.watch[i].key2])) b |= 1u << s_pcfg.watch[i].act;
    for (int i = 0; i < s_pcfg.nwatch; i++) if (s_pcfg.watch[i].how == PADH_TWICE && pad_in_twice(&in[s_pcfg.watch[i].key])) b |= 1u << s_pcfg.watch[i].act;
    for (int i = 0; i < s_pcfg.nwatch; i++) {
        const int k = s_pcfg.watch[i].key; if (s_pcfg.watch[i].how || (cellPad_pointer && (k == VK_LBUTTON || k == VK_RBUTTON)) || !pad_key_down(k)) continue;
        if (s_pcfg.used[k]) { int quiet = in[k].eaten; for (int j = 0; j < s_pcfg.nwatch; j++) if (s_pcfg.watch[j].how == PADH_TWICE && s_pcfg.watch[j].key == k && pad_in_twice(&in[k]) && s_pcfg.watch[i].act < PAD_WATCH_FORWARD) quiet = 1; if (quiet) continue; }
        b |= 1u << s_pcfg.watch[i].act; }
    if (pad_key_down(VK_ESCAPE)) b |= WATCH_MENU;
    if (turned) stale = b & (WATCH_PRESSES | WATCH_MENU); stale &= b; return b & ~stale;
#else
    (void)turned; return 0;
#endif
}
static u16 pad_watch_keys(int turned)      /* as the controller's buttons they stand for */
{
    const u32 a = pad_watch_acts(turned); u16 b = a & WATCH_MENU ? CELL_PAD_CTRL_START : 0; for (int i = 0; i < PAD_WATCH_UP; i++) if (a >> i & 1) b |= s_watch_act[i].btn; return b;
}
/* His free camera flies with W A S D as with the left stick (CTRL: half as far), R and F are the triggers, up and down. The mouse goes past the stick: cellPad_mouse_aim. */
static void pad_watch_sticks(PadHostState* hs)
{
    const u32 a = pad_watch_acts(0); const int far_out = a & WATCH_(SLOW) ? 58 : 127, x = !!(a & WATCH_(RIGHT)) - !!(a & WATCH_(LEFT)), y = !!(a & WATCH_(BACK)) - !!(a & WATCH_(FORWARD));
    hs->analog_rx = hs->analog_ry = 128; hs->analog_lx = (u8)(128 + x * far_out); hs->analog_ly = (u8)(128 + y * far_out); hs->trigger_r2 = a & WATCH_(UP) ? 255 : 0; hs->trigger_l2 = a & WATCH_(DOWN) ? 255 : 0;
}
/* The same for a controller: he watches with the usual buttons, whatever he drives with, and each does what its line watchpad.<button> says; the triggers go as far as they are pressed. */
static u16 pad_watch_buttons(u16 b, u8* l2, u8* r2, u32 more)      /* more: what he does with the inputs that are no button pressed once */
{
    const u8 left = *l2, right = *r2; u16 o = b & CELL_PAD_CTRL_START; *l2 = more & WATCH_(DOWN) ? 255 : 0; *r2 = more & WATCH_(UP) ? 255 : 0; for (int i = 0; i <= PAD_WATCH_DOWN; i++) if (more >> i & 1) o |= s_watch_act[i].btn;
    for (int i = 0; i < 16; i++) {
        const int a = s_watch_pad[i], on = (b & s_usual[i]) != 0, far_down = i == 10 ? left : i == 11 ? right : on ? 255 : 0; if (i == 4) continue;
        if (a == PAD_WATCH_UP && far_down > *r2) *r2 = (u8)far_down; if (a == PAD_WATCH_DOWN && far_down > *l2) *l2 = (u8)far_down; if (on) o |= s_watch_act[a].btn; }
    return o;
}
static int pad_no_keyboard(void) { static int off = -1; if (off < 0) off = getenv("PAD_NO_KEYBOARD") ? 1 : 0; return off; }

/* The keys that are pressed twice or two together somewhere, with every sweep, whoever plays. */
static volatile unsigned long long s_talks_more;      /* when somebody last held such an input that is there to talk */
static int pad_key_ctx(const pad_key_bind* b, int ctx) { return b->ctx == PADK_MENU || (!b->ctx && !(ctx & PADK_DRIVE)) ? 1 : 0; }
static void pad_keys_step(int listens, int ctx, int how)
{
    if (!s_pcfg.nused) return; const unsigned long long now = pad_now_ms(); const int mine[3] = { (ctx & (PADK_DRIVE | PADK_FLY)) && !(how & PAD_DRIVE_WATCH), (ctx & PADK_MENU) != 0, (how & PAD_DRIVE_WATCH) != 0 };
    for (int k = 1; k < 256; k++) if (s_pcfg.used[k]) {
        const int down = !listens || pad_key_down(k);
        for (int c = 0; c < 3; c++) { if (!listens) { memset(&s_kin[c][k], 0, sizeof s_kin[c][k]); } pad_in_step(&s_kin[c][k], down, listens && mine[c], now); } }
    if (listens && !cellPad_key_asked()) for (int i = 0; i < s_pcfg.nkeys; i++) {      /* talking goes past the title, and somebody with a controller may do it with a key */
        const pad_key_bind* b = &s_pcfg.keys[i]; if (!b->how || b->kind != PADT_TALK || (b->ctx && !(b->ctx & ctx))) continue;
        pad_in* const in = s_kin[how & PAD_DRIVE_WATCH ? 2 : pad_key_ctx(b, ctx)]; if (b->how == PADH_WITH ? pad_in_pair(&in[b->key], &in[b->key2]) : pad_in_twice(&in[b->key])) s_talks_more = now; }
}

/* Player 1 plays with what he used last: the controller on port 0, or the keyboard with the mouse. The symbols on the screen follow it. */
static int pad_keyboard_turn(void)
{
    static u8 was[sizeof s_pcfg.keys / sizeof s_pcfg.keys[0]]; static u16 held; static u32 acts_held; u32 acts = 0;
    const int own = s_kb_player; int controller = 0; u16 now = 0;      /* own: nobody takes turns; what was used last is kept in mind for the time after it */
    for (int p = own ? 1 : 0; p < (own ? PAD_MAX_HOST_PORTS : 1); p++) if (s_host_state[p].connected) { controller = 1; now |= s_host_state[p].buttons; acts |= s_host_state[p].acts; }
    const int listens = !pad_no_keyboard() && pad_host_window_focused() && !cellPad_keys_off;
    pad_cfg_load(); const int ctx = pad_ctx_mask(&s_key_how), turned = s_key_ctx && s_key_ctx != ctx; int key = 0; s_key_ctx = ctx; if (turned) s_key_turned = 1; pad_keys_step(listens, ctx, s_key_how);
    for (int i = 0; i < s_pcfg.nkeys; i++) {
        const pad_key_bind* b = &s_pcfg.keys[i];
#if defined(_WIN32)
        if (b->key >= 256) continue;
#endif
        if (b->kind == PADT_TALK) continue;      /* somebody with a controller may talk with a key */
        const u8 down = (u8)(!listens || pad_key_down(b->key) || (b->how == PADH_WITH && b->key2 < 256 && pad_key_down(b->key2)));       /* what is held when the window comes to the front was not pressed for the game */
        if (!down) s_key_stale[i] = 0; else if (turned && b->ctx && was[i]) s_key_stale[i] = 1;
        if (down && !was[i] && (!b->ctx || (b->ctx & ctx))) key = 1;
        was[i] = down; }
    { static u16 w; const u16 n = listens && (s_key_how & PAD_DRIVE_WATCH) ? pad_watch_keys(turned) : 0; if (n & ~w) key = 1; w = n; }
    const int button = (now & ~held) != 0 || (acts & ~acts_held) != 0; held = now; acts_held = acts;
    const int plays = pad_keys_play(controller, key, button, pad_now_ms()) || own;
    if (plays && !s_keyboard_plays) { __atomic_store_n(&s_wheel[0], 0, __ATOMIC_RELAXED); __atomic_store_n(&s_wheel[1], 0, __ATOMIC_RELAXED); }      /* turned while the controller played */
    return plays;
}

static void pad_poll_keyboard(void)
{
    if (pad_no_keyboard()) return;

    PadHostState* hs = &s_host_state[0];
    static int away; if (!pad_host_window_focused()) away = 1;
    if (!pad_host_window_focused() || cellPad_keys_off || cellPad_key_asked()) {
        /* Release everything on focus loss, or a key held while alt-tabbing
         * would stay down forever. */
        hs->buttons = 0;
        hs->analog_lx = hs->analog_ly = 128;
        hs->analog_rx = hs->analog_ry = 128;
        hs->trigger_l2 = hs->trigger_r2 = 0; pad_press_from_buttons(hs, 0); hs->acts = 0;
        hs->connected = 1;
        return;
    }

    pad_cfg_load();
    hs->watch = 0; u16 btns = 0; unsigned stick = 0; pad_doing d = {0};   /* stick: bit (kind - 1) per held LS_/RS_ direction */
    const int how = s_key_how, ctx = s_key_ctx, turned = s_key_turned; const unsigned long long now = pad_now_us(); u8* const stale = s_key_stale; s_key_turned = 0;      /* pad_keyboard_turn has just looked */
    static unsigned long long since[sizeof s_pcfg.keys / sizeof s_pcfg.keys[0]];
    if (turned) { __atomic_store_n(&s_wheel[0], 0, __ATOMIC_RELAXED); __atomic_store_n(&s_wheel[1], 0, __ATOMIC_RELAXED); }      /* turned in a menu: no weapon changes when the match begins */
    /* The window has just come to the front: the click that brought it back is no shot, the Tab of Alt+Tab no button, a wheel turned over it from
     * behind no weapon. They count once they were let go. PAD_BACK_CLICK=1: they count at once, as before. */
    static int old_click = -1; if (old_click < 0) { const char* e = getenv("PAD_BACK_CLICK"); old_click = e && *e == '1'; }
    const int back = away && !old_click; away = 0;
    if (back) { __atomic_store_n(&s_wheel[0], 0, __ATOMIC_RELAXED); __atomic_store_n(&s_wheel[1], 0, __ATOMIC_RELAXED); }
#if defined(_WIN32)
    /* ENTER and ESC where CROSS skips what plays. A key that was down before says nothing new; one that skipped is no shot and no START in the match that begins. */
    static const int skip_key[2] = { VK_RETURN, VK_ESCAPE }; static u8 skip_was[2], skip_takes[2]; const int skip = cellPad_skip_hook ? cellPad_skip_hook() : 0;
    for (int i = 0; i < 2; i++) {
        const u8 down = (u8)(pad_key_down(skip_key[i]) != 0);
        if (!down) skip_takes[i] = 0; else if (!skip_was[i] && !back && (skip >> i & 1)) skip_takes[i] = 1;
        skip_was[i] = down; if (skip_takes[i] && (skip >> i & 1)) btns |= CELL_PAD_CTRL_CROSS; }
#endif
    if (how & PAD_DRIVE_WATCH) {
        hs->buttons = pad_watch_keys(0); hs->acts = 0; hs->connected = 1; pad_watch_sticks(hs); pad_press_from_buttons(hs, hs->buttons); return; }
    /* First two together, then twice: what belongs to one of them does nothing else. */
    static u8 quiet[PAD_VKS];
    if (s_pcfg.nused) {
        memset(quiet, 0, sizeof quiet);
        #define SAME_IN(x, y) ((x)->key == (y)->key && (x)->how == (y)->how && (x)->key2 == (y)->key2)
        const int clicks = !cellPad_pointer, turns = clicks && !(how & PAD_DRIVE_AIMS);
#if defined(_WIN32)
        for (int w = PADKEY_WHEELUP; w <= PADKEY_WHEELDOWN; w++) if (s_pcfg.used[w]) { const int down = turns && pad_wheel_down(w - PADKEY_WHEELUP); for (int c = 0; c < 2; c++) pad_in_step(&s_kin[c][w], down, ctx & (c ? PADK_MENU : PADK_DRIVE | PADK_FLY), now / 1000ull); }
#endif
        for (int with = 1; with >= 0; with--) for (int i = 0; i < s_pcfg.nkeys; i++) {
            const pad_key_bind* b = &s_pcfg.keys[i]; if (!b->how || (b->how == PADH_WITH) != with) continue; int in = !b->ctx || (b->ctx & ctx); pad_in* const st = s_kin[pad_key_ctx(b, ctx)], *const k = &st[b->key];
            if (in && b->ctx == PADK_DRIVE && (ctx & PADK_FLY)) for (int j = 0; j < s_pcfg.nkeys; j++) if (s_pcfg.keys[j].ctx == PADK_FLY && SAME_IN(&s_pcfg.keys[j], b)) in = 0;
            if (!clicks && (b->key == PADKEY_CLICK1 || b->key == PADKEY_CLICK2 || b->key2 == PADKEY_CLICK1 || b->key2 == PADKEY_CLICK2)) in = 0;
            const int on = in && (with ? pad_in_pair(k, &st[b->key2]) : pad_in_twice(k)), fresh = on && !s_key_on[i]; s_key_on[i] = (u8)on; if (!on) continue;
            if (with) quiet[b->key2] = 1;
            else { int goes = 0; for (int j = 0; j < s_pcfg.nkeys; j++) if (!s_pcfg.keys[j].how && s_pcfg.keys[j].key == b->key && (!s_pcfg.keys[j].ctx || (s_pcfg.keys[j].ctx & ctx)) && pad_goes_on(s_pcfg.keys[j].kind, s_pcfg.keys[j].btn, b->kind, 0)) goes = 1; if (!goes) quiet[b->key] = 1; }
            if (b->kind == PADT_TALK) continue; const unsigned long long at = with && st[b->key2].at > k->at ? st[b->key2].at : k->at;
            if (b->kind) pad_do(0, b->kind, (unsigned)(now / 1000ull - at), fresh, &d); else btns |= b->btn; }
        for (int k = 1; k < PAD_VKS; k++) if (s_pcfg.used[k] && s_kin[(ctx & PADK_DRIVE) ? 0 : 1][k].eaten) quiet[k] = 1;      /* the first of the two is let go already */
    }
    for (int i = 0; i < s_pcfg.nkeys; i++) {
        const pad_key_bind* b = &s_pcfg.keys[i]; int in = !b->ctx || (b->ctx & ctx); if (b->how) continue;
        if (in && b->ctx == PADK_DRIVE && (ctx & PADK_FLY)) for (int j = 0; j < s_pcfg.nkeys; j++) if (s_pcfg.keys[j].ctx == PADK_FLY && !s_pcfg.keys[j].how && s_pcfg.keys[j].key == b->key) in = 0;
#if defined(_WIN32)
        const int down = cellPad_pointer && (b->key == VK_LBUTTON || b->key == VK_RBUTTON || b->key == PADKEY_WHEELUP || b->key == PADKEY_WHEELDOWN) ? 0 :
            b->key == PADKEY_WHEELUP || b->key == PADKEY_WHEELDOWN ? in && pad_wheel_down(b->key - PADKEY_WHEELUP) : pad_key_down(b->key);
#else
        const int down = pad_key_down(b->key);
#endif
        if (back && down) stale[i] = 1;
#if defined(_WIN32)
        if (!down && (b->key == PADKEY_WHEELUP || b->key == PADKEY_WHEELDOWN)) stale[i] = 0;      /* the others: pad_keyboard_turn, by the key itself, also while the mouse is a pointer */
#endif
        if (!down) { since[i] = 0; continue; }
        if (!in || stale[i]) continue;
#if defined(_WIN32)
        if ((skip_takes[0] && b->key == VK_RETURN) || (skip_takes[1] && b->key == VK_ESCAPE)) continue;
#endif
        if (s_pcfg.nused && quiet[b->key]) { if (!since[i]) since[i] = now - 1; continue; }      /* (and is no new press afterwards) */
        if (!since[i]) since[i] = now;
        if ((how & PAD_DRIVE_AIMS) && (b->key == PADKEY_WHEELUP || b->key == PADKEY_WHEELDOWN)) { stick |= b->key == PADKEY_WHEELUP ? 1u : 2u; continue; }
        if (b->kind == PADT_TALK) continue;
        if (b->kind) pad_do(0, b->kind, (unsigned)((now - since[i]) / 1000ull), since[i] == now, &d); else btns |= b->btn;
    }

    d.btns |= btns; d.stick |= stick; pad_do_dash(0, &d, 128);
    btns = (u16)(d.btns & ~d.off); stick = d.stick;
    hs->buttons   = btns; hs->acts = d.acts;
    hs->connected = 1;
    hs->analog_lx = (u8)((stick & 4u) ? 0 : (stick & 8u) ? 255 : 128);
    hs->analog_ly = (u8)((stick & 2u) ? 255 : (stick & 1u) ? 0 : 128);      /* back wins: the gas may tilt it forward (a wheelie at full gas) */
    hs->analog_rx = (u8)((stick & 64u) ? 0 : (stick & 128u) ? 255 : 128);
    hs->analog_ry = (u8)((stick & 16u) ? 0 : (stick & 32u) ? 255 : 128);
    if (!cellPad_driving_hook && !s_pcfg.keys_given) {      /* the plain map: the left stick goes with the d-pad */
        hs->analog_lx = (u8)((btns & CELL_PAD_CTRL_LEFT) ? 0 : (btns & CELL_PAD_CTRL_RIGHT) ? 255 : 128);
        hs->analog_ly = (u8)((btns & CELL_PAD_CTRL_UP) ? 0 : (btns & CELL_PAD_CTRL_DOWN) ? 255 : 128);
    }
    if (s_pcfg.mouse_stick && (ctx & PADK_DRIVE)) {
        u8 none = 128; const int left = s_pcfg.mouse_stick == 2 && !(ctx & PADK_FLY), y = !cellPad_driving_hook || (how & PAD_DRIVE_MOUSE_Y);      /* flying steers with the right stick */
        if (how & PAD_DRIVE_DIRECT) pad_mouse_stick(&none, &none);      /* the title turns the sight, the gun or the weapon itself (cellPad_mouse_aim) */
        else {
        if ((how & PAD_DRIVE_MOUSE_UP) && !left) { const u8 u = pad_mouse_up(); if (u != 128) hs->analog_ry = u; }
        if ((how & PAD_DRIVE_LOOK) && !left) pad_mouse_stick(&none, &none);      /* the title turns the view itself (cellPad_mouse_look) */
        else if (how & PAD_DRIVE_RIDES) { u8 v = 128; pad_mouse_stick(&hs->analog_lx, &v); if (v != 128) hs->analog_ly = (u8)(255 - v); }      /* the stick forward = the nose down, the mouse up = the nose up */
        else pad_mouse_stick(left ? &hs->analog_lx : &hs->analog_rx, !y || left ? &none : &hs->analog_ry);
        }
    }
    hs->trigger_l2 = (u8)((btns & CELL_PAD_CTRL_L2) ? 255 : 0);
    hs->trigger_r2 = (u8)((btns & CELL_PAD_CTRL_R2) ? 255 : 0);
    pad_press_from_buttons(hs, btns);

    { static int said = 0;
      if (!said && btns) { said = 1;
          printf("[cellPad] the keyboard plays port 0\n");
          fflush(stdout); } }
}

/* ---------------------------------------------------------------------------
 * XInput backend
 * -----------------------------------------------------------------------*/

#if PAD_BACKEND_XINPUT

/* Deadzone for analog sticks (same as XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE) */
#define PAD_STICK_DEADZONE  7849
#define PAD_TRIGGER_THRESHOLD 30

/* XInput is resolved at run time. Only XInputGetState and XInputSetState are
 * called, and XInput9_1_0.dll exports both, so any of the three DLLs serves.
 * Loaded once, from System32 only (not the exe folder, the working directory
 * or PATH), and kept loaded until exit. No DLL, or one without the two entry
 * points, means every slot reads as unplugged. */
typedef DWORD (WINAPI *pad_xi_get_state_fn)(DWORD, XINPUT_STATE*);
typedef DWORD (WINAPI *pad_xi_set_state_fn)(DWORD, XINPUT_VIBRATION*);
static pad_xi_get_state_fn p_xi_get_state;
static pad_xi_set_state_fn p_xi_set_state;
static int s_xi_tried;

static int pad_xinput_load(void)
{
    static const wchar_t* const names[] = { L"XInput1_4.dll", L"XInput1_3.dll", L"XInput9_1_0.dll" };
    if (s_xi_tried) return p_xi_get_state != NULL;
    s_xi_tried = 1;
    for (size_t k = 0; k < sizeof(names) / sizeof(names[0]); k++) {
        HMODULE m = LoadLibraryExW(names[k], NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        pad_xi_get_state_fn g;
        pad_xi_set_state_fn st;
        if (!m) continue;
        g  = (pad_xi_get_state_fn)(void (*)(void))GetProcAddress(m, "XInputGetState");
        st = (pad_xi_set_state_fn)(void (*)(void))GetProcAddress(m, "XInputSetState");
        if (!g || !st) { FreeLibrary(m); continue; }
        p_xi_get_state = g;
        p_xi_set_state = st;
        printf("[cellPad] XInput from %ls\n", names[k]);
        return 1;
    }
    printf("[cellPad] no XInput DLL (XInput1_4, XInput1_3, XInput9_1_0): no XInput pads\n");
    return 0;
}

/* A stick axis with input.cfg's deadzone (fraction of travel, PAD_DZ_FINE), response curve and scale. The curve bends what the title makes of the
 * stick: from the end of its own deadzone on, which stays where it is. turned: up and down, where XInput counts up and the PS3 down.
 * All the way must be 0 or 255 and the middle 128: Sweet Tooth's robot takes off with the left or right stick at 0.99 of the way squared
 * (0x0008BBE0), and only these two bytes are that. No 256 - x for the turned ones: that made 1 of a full 255. */
static u8 pad_stick_cfg(short raw, float dz, float scale, int turned)
{
    const int fine = dz < 0.0f; if (fine) dz = PAD_DZ_FINE_FROM;
    float x = (float)raw / 32767.0f; const float a = x < 0.0f ? -x : x;
    const int low = (x < 0.0f) != (turned != 0); float o = a <= dz ? 0.0f : (a - dz) / (1.0f - dz);
    if (o > 1.0f) o = 1.0f;
    const float own = fine || !pad_own_edge() ? 0.0f : (float)PAD_OWN_DEADZONE;
    if (s_pcfg.curve != 1.0f && o > own) o = own + (1.0f - own) * powf((o - own) / (1.0f - own), s_pcfg.curve);
    o *= scale; if (o > 1.0f) o = 1.0f;
    if (fine) return pad_past_own(o, low);
    return (u8)(low ? 128 - (int)(o * 128.0f + 0.5f) : 128 + (int)(o * 127.0f + 0.5f));
}
static u8 pad_xinput_stick_to_u8(short raw, short deadzone)
{
    float normalized;
    if (raw > deadzone)
        normalized = (float)(raw - deadzone) / (float)(32767 - deadzone);
    else if (raw < -deadzone)
        normalized = (float)(raw + deadzone) / (float)(32767 - deadzone);
    else
        normalized = 0.0f;

    /* Map -1.0..1.0 to 0..255 with center at 128 */
    int val = (int)(normalized * 127.0f) + 128;
    if (val < 0) val = 0;
    if (val > 255) val = 255;
    return (u8)val;
}

/* XInputGetState on a slot with nothing plugged in costs about 140 us (2 us on
 * a connected one), and the backend is polled at least once a frame: three
 * empty slots beside one pad were 0.6 ms of every frame on God of War HD's
 * main thread, and with the driver of some device in between it can be far
 * more. So a thread of its own looks at the empty slots, one after the other,
 * each once a second (which is how soon a pad plugged in there is seen); the
 * title's thread asks only the slots somebody is in. */
#define PAD_EMPTY_RECHECK_MS 1000
#define PAD_XI_SLOTS 4
#define PAD_CONTROLLERS (PAD_XI_SLOTS + PAD_HID_SLOTS)      /* XInput's, then pad_hid.c's */
static volatile LONG s_pad_there;                /* a bit for each slot somebody is in */
static int s_port_kind[PAD_MAX_HOST_PORTS];      /* PAD_KIND_*: whose controller the port has */
static int s_port_dev[PAD_MAX_HOST_PORTS];       /* which controller that is, + 1 (0 = none) */
static int s_port_motion[PAD_MAX_HOST_PORTS];    /* 1 = its controller has motion sensors: a flick of it is the turbo dash */
static u8 s_port_battery[PAD_MAX_HOST_PORTS], s_port_cable[PAD_MAX_HOST_PORTS]; static volatile u32 s_touch_presses[PAD_MAX_HOST_PORTS];
static int s_lost0;                              /* player 1's controller is gone in the middle of a match: the keyboard goes on for him, the others may help */

/* The motors. The call that writes to a device takes tens of microseconds to a millisecond, and a title makes it every frame: it is made
 * from a thread of its own, only when a level changed. XInput keeps the motors at what they were last set to, no renewal. */
static volatile LONG s_motor[PAD_CONTROLLERS];       /* wanted: (lo << 16 | hi) + 1, 0 = never set */
static LONG s_motor_sent[PAD_CONTROLLERS];
static SRWLOCK s_motor_lock; static HANDLE s_motor_wake; static volatile LONG s_ended;
static void pad_motor_send(int c, LONG v)
{
    const u32 L = ((u32)v - 1u) >> 16, R = ((u32)v - 1u) & 0xFFFFu, k = (u32)s_pcfg.vib;      /* input.cfg vibration % */
    XINPUT_VIBRATION vib;
    vib.wLeftMotorSpeed  = (WORD)(L * k / 100u > 0xFFFFu ? 0xFFFFu : L * k / 100u);
    vib.wRightMotorSpeed = (WORD)(R * k / 100u > 0xFFFFu ? 0xFFFFu : R * k / 100u);
    if (c >= PAD_XI_SLOTS) pad_hid_rumble(c - PAD_XI_SLOTS, vib.wLeftMotorSpeed, vib.wRightMotorSpeed);
    else if (p_xi_set_state) p_xi_set_state((DWORD)c, &vib);
    s_motor_sent[c] = v;
}
static DWORD WINAPI pad_motor_thread(LPVOID unused)
{
    (void)unused;
    for (;;) {
        WaitForSingleObject(s_motor_wake, INFINITE);
        AcquireSRWLockExclusive(&s_motor_lock);
        for (int c = 0; c < PAD_CONTROLLERS && !s_ended; c++) { const LONG v = s_motor[c]; if (v && v != s_motor_sent[c]) pad_motor_send(c, v); }
        ReleaseSRWLockExclusive(&s_motor_lock);
    }
}
static void pad_motors(int c, u16 lo, u16 hi)
{
    static volatile LONG started;
    const LONG v = (LONG)((((u32)lo << 16) | (hi & 0xFFFEu)) + 1u);      /* never 0, both at their full level too */
    if (InterlockedExchange(&s_motor[c], v) == v || (!s_motor_wake && v == 1)) return;
    if (!s_motor_wake) {
        HANDLE h = CreateEventA(NULL, FALSE, FALSE, NULL);
        if (InterlockedCompareExchangePointer((PVOID volatile*)&s_motor_wake, h, NULL) != NULL) CloseHandle(h);
    }
    if (InterlockedCompareExchange(&started, 1, 0) == 0) { HANDLE t = CreateThread(NULL, 0, pad_motor_thread, NULL, 0, NULL); if (t) CloseHandle(t); }
    SetEvent(s_motor_wake);
}
static volatile int s_front;      /* our window was in front at the last sweep */
static u16 s_was[PAD_CONTROLLERS], s_stale[PAD_CONTROLLERS];      /* what was held at the last sweep; what of it counts for nothing until it is let go */
static u16 s_by_own[PAD_CONTROLLERS];      /* of what is held: pressed while the player's own layout counted. A button that means something else in the menus says nothing across the change, as the
                                            * keys do; back in the layout it was pressed in, it is that button again: who holds the gas and pauses drives on afterwards */

/* PAD_FAKE_PAD=<path> (testing): an Xbox controller that is not there, in XInput's first slot. The file: its buttons as XInput's bits in hex, then both triggers and the four stick axes if
 * wanted ("1000 0 255 0 32767": A, the right trigger, the left stick forward); "gone" = pulled out. Read every 15 ms; with it the controllers count behind other windows too.
 * Is there a file <path>2 as well when the game starts, it is another one, in the second slot, for a split screen. */
static int pad_fake_pad(int c, XINPUT_GAMEPAD* gp)
{
    static struct { int known, on, there; char path[512]; unsigned long long at; XINPUT_GAMEPAD last; } pads[2]; if (c > 1) return 0;
    if (!pads[c].known) { const char* e = getenv("PAD_FAKE_PAD"); pads[c].known = 1; pads[c].on = e && *e; if (pads[c].on) snprintf(pads[c].path, sizeof pads[c].path, c ? "%s2" : "%s", e); if (pads[c].on && c) { FILE* f = fopen(pads[c].path, "rb"); if (f) fclose(f); else pads[c].on = 0; } }
    if (!pads[c].on || !gp) return pads[c].on;
    const unsigned long long t = pad_now_ms();
    if (!pads[c].at || t - pads[c].at >= 15) {
        pads[c].at = t; char b[128] = ""; FILE* f = fopen(pads[c].path, "rb"); if (f) { b[fread(b, 1, sizeof b - 1, f)] = 0; fclose(f); }
        unsigned m = 0; int v[6] = {0}; pads[c].there = strncmp(b, "gone", 4) != 0; sscanf(b, "%x %d %d %d %d %d %d", &m, v, v + 1, v + 2, v + 3, v + 4, v + 5);
        pads[c].last.wButtons = (WORD)m; pads[c].last.bLeftTrigger = (BYTE)v[0]; pads[c].last.bRightTrigger = (BYTE)v[1]; pads[c].last.sThumbLX = (SHORT)v[2]; pads[c].last.sThumbLY = (SHORT)v[3]; pads[c].last.sThumbRX = (SHORT)v[4]; pads[c].last.sThumbRY = (SHORT)v[5]; }
    *gp = pads[c].last; return pads[c].there;
}

static int pad_sim_on(void) { static int on = -1; if (on < 0) { const char* e = getenv("PAD_SIM"); on = e && *e; } return on; }      /* the same for the PlayStation pad that is not there (pad_sim.h) */

/* How hard the PS3 button `to` (L2, R2) is pressed: as hard as the trigger that has it. A title may read the pressure alone, so a
 * trigger that is another button now must not press its old one as well; a button without pressure that has it presses fully (cellPadGetData). */
static u8 pad_trigger_gives(const XINPUT_GAMEPAD* gp, u16 to, u16 lt, u16 rt)      /* lt, rt: the PS3 buttons of the two now */
{
    u8 v = 0; if (lt & to) v = gp->bLeftTrigger;
    if ((rt & to) && gp->bRightTrigger > v) v = gp->bRightTrigger;
    return v;
}
/* One controller in XInput's layout (an Xbox pad, or pad_hid.c's) as port i's PS3 pad. own: the player's own layout counts (pad_own_now). */
/* talk_button: held for a quarter of a second it talks; let go before that it is what it always was, a little later. */
static struct { unsigned long long since, until, pair; int talks; u16 old, arrows; } s_talks[PAD_MAX_HOST_PORTS]; static volatile unsigned long long s_talk_seen;
static void pad_talk_ends(int p) { memset(&s_talks[p], 0, sizeof s_talks[p]); }
static u16 pad_talk_button(int p, u16 held)
{
    const u16 b = s_pcfg.talk; const unsigned long long now = pad_now_ms(); s_talk_seen = now;
    if (!cellPad_talk_on || !b) { pad_talk_ends(p); return held; }
    if (cellPad_talk_arrows && b == 1u << 5) {      /* BACK and an arrow pressed after it are the title's: for a moment BACK alone, then both, however short the tap was; then as they are held. No talking until BACK is let go */
        enum { ARROWS = 0xF }; if (!s_talks[p].since) s_talks[p].old = held & ARROWS; s_talks[p].old &= held; const u16 hit = (u16)(held & ARROWS & ~s_talks[p].old);
        if ((held & b) && s_talks[p].since && hit && !s_talks[p].pair) { s_talks[p].pair = now; s_talks[p].arrows = hit; s_talks[p].talks = 0; s_talks[p].until = 0; }
        if (s_talks[p].pair) {
            const unsigned long long t = now - s_talks[p].pair; if (t < 50) return (u16)((held | b) & ~s_talks[p].arrows); if (t < 100) return (u16)(held | b | s_talks[p].arrows);
            if (!(held & b)) pad_talk_ends(p); return held; } }
    if (held & b) { if (!s_talks[p].since) s_talks[p].since = now; if (now - s_talks[p].since >= 250) s_talks[p].talks = 1; s_talks[p].until = 0; return (u16)(held & ~b); }
    if (s_talks[p].since && !s_talks[p].talks) s_talks[p].until = now + 80;
    s_talks[p].since = 0; s_talks[p].talks = 0; return now < s_talks[p].until ? (u16)(held | b) : held;
}
/* When each button of a port's controller went down. What says nothing at the moment (muted: held since a menu) counts as down all the same, so that it is no new press afterwards. */
static unsigned long long s_down_at[PAD_MAX_HOST_PORTS][16];
/* L3 alone looks back (rear_view, cellPad_rear_hook). Where the title has nothing on it: at once, and it still gets its L3. Where a short press has a job: after 0.2 s, and the job is done when it is let go.
 * With R3 both are the title's, at once. l3: held by the button that is L3. */
static struct { unsigned long long since, until; int looks; } s_rears[PAD_MAX_HOST_PORTS];
static void pad_rear(int p, int l3, pad_doing* d)      /* l3 2: it is one of two that do something together */
{
    const int how = s_pcfg.rear && cellPad_rear_hook ? cellPad_rear_hook((u32)p) : 0; const unsigned long long now = pad_now_ms();
    if (!how) { memset(&s_rears[p], 0, sizeof s_rears[p]); return; }
    if (l3) {
        if (!s_rears[p].since) s_rears[p].since = now; s_rears[p].until = 0;
        if (l3 == 2 || (d->btns & CELL_PAD_CTRL_R3)) { s_rears[p].looks = 1; return; }      /* no short press afterwards */
        if (how == 1 || now - s_rears[p].since >= 200) s_rears[p].looks = 1;
        if (s_rears[p].looks) d->acts |= 1u << PAD_ACT_REARVIEW;
        if (how != 1) d->off |= CELL_PAD_CTRL_L3; return; }
    if (s_rears[p].since && !s_rears[p].looks) s_rears[p].until = now + 80;
    s_rears[p].since = 0; s_rears[p].looks = 0; if (now < s_rears[p].until) d->btns |= CELL_PAD_CTRL_L3;
}
/* The inputs of a controller that are more than a button pressed once (s_pcfg.more). raw: what is held, whatever it means now. Gives the buttons that do nothing else meanwhile (bits as in raw), and takes the sticks'
 * directions away that are a job's. */
static u32 pad_more_do(int i, XINPUT_GAMEPAD* gp, u32 raw, int own, pad_doing* d, int* l3)
{
    PadHostState* const hs = &s_host_state[i]; hs->watch = 0; if (!s_pcfg.nmore) return 0;
    const unsigned long long now = pad_now_ms(); const int watch = !own && !i && cellPad_driving_hook && (cellPad_driving_hook() & PAD_DRIVE_WATCH), c = own ? 0 : watch ? 2 : 1, free = own && pad_sticks_free((u32)i);
    SHORT* const axis[4] = { &gp->sThumbLY, &gp->sThumbLX, &gp->sThumbRY, &gp->sThumbRX }; u32 silent = 0, cut = 0, twos = 0;
    if ((s_in[i][c][10].down) && gp->bLeftTrigger > s_pcfg.trig / 2) raw |= PADX_LT; if ((s_in[i][c][11].down) && gp->bRightTrigger > s_pcfg.trig / 2) raw |= PADX_RT;      /* a trigger that trembles at its point is not pressed twice */
    for (int k = 0; k < 8; k++) {
        const float v = (float)*axis[k >> 1] / 32767.0f, dz = k < 4 ? s_pcfg.dz_left : s_pcfg.dz_right; const int on = pad_in_tilt(s_ways[i] >> k & 1, (k & 1) == (k >> 1 & 1) ? v : -v, dz < 0.0f ? PAD_DZ_FINE_FROM : dz);      /* up and right are XInput's plus */
        s_ways[i] = (u8)((s_ways[i] & ~(1u << k)) | (u32)on << k); }
    raw |= (u32)s_ways[i] << PADI_WAYS;
    for (int k = 0; k < PADI_N; k++) for (int q = 0; q < 3; q++) pad_in_step(&s_in[i][q][k], raw >> k & 1, q == c, now);
    pad_in* const in = s_in[i][c];
    for (int how = PADH_WITH; how >= PADH_ONCE; how--) for (int r = 0; r < s_pcfg.nmore; r++) {
        const pad_rule* const u = &s_pcfg.more[r]; if (u->how != how) continue; const int talk = u->kind == PADT_TALK && u->ctx == PADK_DRIVE;
        const int counts = u->ctx == PADK_WATCH ? watch : own || (talk && how != PADH_ONCE); pad_in* const a = &in[u->a], *const b = &in[u->b]; if (!counts) continue;      /* (s_more_on stays: held across a pause it is no new press) */
        if (how == PADH_ONCE) { if (free && pad_ground_job(u->kind)) continue; cut |= 1u << u->a; }
        const int on = how == PADH_WITH ? pad_in_pair(a, b) : how == PADH_TWICE ? pad_in_twice(a) : a->down && !(silent >> u->a & 1) && !a->eaten, fresh = on && !s_more_on[i][r]; s_more_on[i][r] = (u8)on; if (!on) continue;
        if (how == PADH_WITH) { silent |= 1u << u->b; twos |= 1u << u->a | 1u << u->b; }
        else if (how == PADH_TWICE) {      /* what the first press does: a button's job, or that of the stick's direction */
            int kind = u->a < PADI_WAYS ? s_pcfg.xact[u->a] : 0; u16 btn = u->a < PADI_WAYS ? pad_gives(u->a, 1) : 0; for (int o = 0; o < s_pcfg.nmore; o++) if (s_pcfg.more[o].how == PADH_ONCE && s_pcfg.more[o].a == u->a && s_pcfg.more[o].ctx == u->ctx) { kind = s_pcfg.more[o].kind; btn = s_pcfg.more[o].btn; }
            if (u->ctx == PADK_WATCH || !pad_goes_on(kind, btn, u->kind, (u32)i)) silent |= 1u << u->a; }
        if (u->ctx == PADK_WATCH) { hs->watch |= 1u << u->kind; continue; }
        if (talk) { if (cellPad_talk_on) s_talks_more = now; continue; }
        if (!u->kind) { d->btns |= u->btn; continue; }
        const unsigned long long at = how == PADH_WITH && b->at > a->at ? b->at : a->at; pad_doing one = {0}; pad_do((u32)i, u->kind, (unsigned)(now - at), fresh, &one);
        if (u->kind == PADT_ACT + PAD_ACT_GAS || u->kind == PADT_ACT + PAD_ACT_TURBO) one.stick &= ~1u;      /* as with a button: the gas does not tilt the left stick */
        d->btns |= one.btns; d->stick |= one.stick; d->off |= one.off; d->acts |= one.acts; }
    for (int k = 0; k < PADI_N; k++) if (in[k].eaten) silent |= 1u << k;
    for (int k = 0; k < 16; k++) if ((twos >> k & 1) && own && pad_gives(k, 1) == CELL_PAD_CTRL_L3 && !s_pcfg.xact[k]) *l3 = 2;
    cut |= silent & 0xF00000u;      /* the right stick is a job too (reverse, the gas, the view); the left one goes on steering */
    for (int k = 0; k < 8; k++) if (cut >> (PADI_WAYS + k) & 1) { SHORT* const v = axis[k >> 1]; if ((k & 1) == (k >> 1 & 1) ? *v > 0 : *v < 0) *v = 0; }
    if (silent & PADX_LT) gp->bLeftTrigger = 0; if (silent & PADX_RT) gp->bRightTrigger = 0;
    return silent & 0xFFFFu;
}
static void pad_more_forget(int p) { memset(s_in[p], 0, sizeof s_in[p]); memset(s_more_on[p], 0, sizeof s_more_on[p]); s_ways[p] = 0; for (int c = 0; c < 3; c++) for (int k = 0; k < PADI_N; k++) s_in[p][c][k].other = 1; }      /* what is held now counts after it was let go */
static void pad_from_gamepad(int i, const XINPUT_GAMEPAD* given, int own, u16 muted)
{
    XINPUT_GAMEPAD its = *given, *const gp = &its; s_host_state[i].connected = 1;

    /* Map XInput buttons to PS3 CELL_PAD_CTRL_* (input.cfg may remap them) */
    pad_cfg_load();
    pad_doing d = {0}; u16 trig[2] = { pad_gives(10, own), pad_gives(11, own) }; int l3 = 0, two = 0; const unsigned long long now = pad_now_ms();
    u16 held = (u16)((gp->wButtons & ~(PADX_LT | PADX_RT)) | (gp->bLeftTrigger > s_pcfg.trig ? PADX_LT : 0) | (gp->bRightTrigger > s_pcfg.trig ? PADX_RT : 0));
    const u16 silent = (u16)pad_more_do(i, gp, held | muted, own, &d, &two); muted |= silent; held = pad_talk_button(i, (u16)(held & ~silent));
    if (own && s_pcfg.xact[10]) trig[0] = 0; if (own && s_pcfg.xact[11]) trig[1] = 0;
    for (int b = 0; b < 16; b++) {
        const int on = held >> b & 1, a = own ? s_pcfg.xact[b] : 0; if (!on && !(muted >> b & 1)) { s_down_at[i][b] = 0; continue; }
        const int fresh = !s_down_at[i][b]; if (fresh) s_down_at[i][b] = now ? now : 1; if (!on) continue;
        if (!a) { d.btns |= pad_gives(b, own); l3 |= own && pad_gives(b, own) == CELL_PAD_CTRL_L3; continue; }
        pad_doing one = {0}; pad_do((u32)i, a, (unsigned)(now - s_down_at[i][b]), fresh, &one); if (a == PADT_ACT + PAD_ACT_GAS || a == PADT_ACT + PAD_ACT_TURBO) one.stick &= ~1u;      /* the left stick is under his thumb: the gas does not tilt it */
        d.btns |= one.btns; d.stick |= one.stick; d.off |= one.off; d.acts |= one.acts; if (b == 10 || b == 11) trig[b - 10] = one.btns; }
    const u8 ry = pad_stick_cfg(gp->sThumbRY, s_pcfg.dz_right, s_pcfg.sens_right, !(s_pcfg.invert_ry && (!cellPad_view_hook || cellPad_view_hook((u32)i))));
    if (own) { if (i || !s_keyboard_plays) /* a dash by a key is no press of the controller that lies beside it: it took the turn */ { const u32 before = d.stick & 1u; pad_do_dash((u32)i, &d, ry); d.stick = (d.stick & ~1u) | before; } pad_rear(i, two ? 2 : l3, &d); } else memset(&s_rears[i], 0, sizeof s_rears[i]);

    const u16 btns = (u16)(d.btns & ~d.off); s_host_state[i].buttons = btns; s_host_state[i].acts = d.acts;

    /* Analog sticks. PS3 Y axis is inverted vs XInput (up = 0): pad_stick_cfg turns
     * it, with the middle at 128. Never 127, whose bits (0x7F) alias SELECT+START
     * and can make the guest self-exit (via sagemono, PR #42). */
    (void)pad_xinput_stick_to_u8;
    s_host_state[i].analog_lx = pad_stick_cfg(gp->sThumbLX, s_pcfg.dz_left, 1.0f, 0);
    s_host_state[i].analog_ly = pad_stick_cfg(gp->sThumbLY, s_pcfg.dz_left, 1.0f, 1);
    s_host_state[i].analog_rx = pad_stick_cfg(gp->sThumbRX, s_pcfg.dz_right, s_pcfg.sens_right, 0);
    s_host_state[i].analog_ry = ry;
    if (d.stick & 0x0Cu) s_host_state[i].analog_lx = (u8)(d.stick & 4u ? 0 : 255); if (d.stick & 0x03u) s_host_state[i].analog_ly = (u8)(d.stick & 2u ? 255 : 0);      /* a button that is a stick's direction: all the way */
    if (d.stick & 0xC0u) s_host_state[i].analog_rx = (u8)(d.stick & 64u ? 0 : 255); if (d.stick & 0x30u) s_host_state[i].analog_ry = (u8)(d.stick & 16u ? 0 : 255);

    /* Triggers */
    s_host_state[i].trigger_l2 = pad_trigger_gives(gp, CELL_PAD_CTRL_L2, trig[0], trig[1]);
    s_host_state[i].trigger_r2 = pad_trigger_gives(gp, CELL_PAD_CTRL_R2, trig[0], trig[1]);

    pad_press_from_buttons(&s_host_state[i], btns);
}

/* One pad counts once. Steam and DS4Windows make an Xbox controller (or a DualShock 4) out of a PlayStation pad, and Windows shows both; a pad on the cable that is still paired over Bluetooth is there
 * twice, too. The one read directly stays: it has the lights, the triggers and the motion. It takes the place its copy had among the players. PAD_TWINS=0: every one counts. */
static void pad_one_each(const XINPUT_GAMEPAD* gp, u8* kind, unsigned long long now)
{
    static int off = -1; if (off < 0) { const char* e = getenv("PAD_TWINS"); off = e && *e == '0'; } if (off) return;
    static pad_twin t[PAD_HID_SLOTS][PAD_CONTROLLERS]; int copy_of[PAD_CONTROLLERS] = {0};
    for (int k = 0; k < PAD_HID_SLOTS; k++) {
        const int c = PAD_XI_SLOTS + k; if (!kind[c]) { memset(t[k], 0, sizeof t[k]); continue; }
        const int same = pad_hid_same(k); if (same && kind[PAD_XI_SLOTS + same - 1]) { copy_of[c] = PAD_XI_SLOTS + same; continue; }
        if (kind[c] < PAD_KIND_DS4) continue;
        for (int o = 0; o < PAD_CONTROLLERS; o++) {
            if (o == c || !(kind[o] == PAD_KIND_XBOX || (kind[o] == PAD_KIND_DS4 && kind[c] == PAD_KIND_DS5))) { memset(&t[k][o], 0, sizeof t[k][o]); continue; }
            const int was = t[k][o].one; if (pad_twins(&t[k][o], gp[c].wButtons, gp[o].wButtons, now) && !copy_of[o]) copy_of[o] = c + 1;
            if (was != t[k][o].one) { printf("[cellPad] controller %d is %s controller %d\n", o + 1, was ? "no longer the copy of" : "a copy another program makes of", c + 1); fflush(stdout); } } }
    for (int c = 0; c < PAD_CONTROLLERS; c++) {
        if (!copy_of[c]) continue; kind[c] = 0; int at = -1, own = -1;
        for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) { if (s_port_dev[p] == c + 1) at = p; if (s_port_dev[p] == copy_of[c]) own = p; }
        if (at < 0) continue;
        pad_motors(c, 0, 0); s_port_dev[at] = 0;
        if (own < 0 || own > at) { if (own >= 0) s_port_dev[own] = 0; s_port_dev[at] = copy_of[c]; } }
}

static void pad_look_once(int i)
{
    XINPUT_STATE state; memset(&state, 0, sizeof(state));
    if (!(s_pad_there >> i & 1) && p_xi_get_state && p_xi_get_state((DWORD)i, &state) == ERROR_SUCCESS) InterlockedOr(&s_pad_there, 1L << i);
}
static DWORD WINAPI pad_look_thread(LPVOID p)
{
    (void)p; for (int i = 0; i < PAD_XI_SLOTS; i++) pad_look_once(i);
    for (int i = 0;; i = (i + 1) % PAD_XI_SLOTS) { Sleep(PAD_EMPTY_RECHECK_MS / PAD_XI_SLOTS); pad_look_once(i); }
}

/* Every controller of the PC, then the ports (pad_ports_give). They count only while our window is in front, as the keyboard does. */
static void pad_poll_xinput(void)
{
    const unsigned long long now = pad_now_ms(); const int front = pad_window_in_front() || pad_fake_pad(0, NULL) || pad_sim_on(); int takes = -1;
    static u8 there[PAD_CONTROLLERS], played[PAD_CONTROLLERS], hands[PAD_CONTROLLERS], flicks[PAD_HID_SLOTS]; u16 *const was = s_was, *const stale = s_stale;
    XINPUT_GAMEPAD gp[PAD_CONTROLLERS]; u8 kind[PAD_CONTROLLERS] = {0}, motion[PAD_CONTROLLERS] = {0}, flicked[PAD_CONTROLLERS] = {0};
    static u8 touched[PAD_HID_SLOTS]; u8 battery[PAD_HID_SLOTS] = {0}, cable[PAD_HID_SLOTS] = {0}, pressed[PAD_HID_SLOTS] = {0};
    for (int i = 0; i < PAD_XI_SLOTS; i++) {
        if (i < 2 && pad_fake_pad(i, NULL)) { if (pad_fake_pad(i, &gp[i])) kind[i] = PAD_KIND_XBOX; continue; }
        if (!(s_pad_there >> i & 1)) continue;
        XINPUT_STATE state;
        memset(&state, 0, sizeof(state));
        if (!p_xi_get_state || p_xi_get_state((DWORD)i, &state) != ERROR_SUCCESS) {
            InterlockedAnd(&s_pad_there, ~(1L << i));
            continue;
        }
        kind[i] = PAD_KIND_XBOX; gp[i] = state.Gamepad;
    }
    for (int k = 0; k < PAD_HID_SLOTS; k++) {
        const int c = PAD_XI_SLOTS + k; pad_hid_state h; int kd = 0;
        if (!pad_hid_get(k, &h, &kd)) continue;
        gp[c].wButtons = h.buttons; gp[c].bLeftTrigger = h.lt; gp[c].bRightTrigger = h.rt;
        gp[c].sThumbLX = h.lx; gp[c].sThumbLY = h.ly; gp[c].sThumbRX = h.rx; gp[c].sThumbRY = h.ry;
        kind[c] = (u8)kd; motion[c] = h.motion; flicked[c] = front && there[c] && h.flicks != flicks[k]; flicks[k] = h.flicks;
        battery[k] = h.battery; cable[k] = h.cable; pressed[k] = h.touch && !touched[k]; touched[k] = h.touch;
    }
    pad_cfg_load();
    pad_one_each(gp, kind, now);
    for (int k = 0; k < PAD_HID_SLOTS; k++) if (touched[k] && s_pcfg.touch == 2 && kind[PAD_XI_SLOTS + k]) gp[PAD_XI_SLOTS + k].wButtons |= HIDPAD_BACK;
    pad_hid_set(s_pcfg.push, s_pcfg.light);
    u16 held[PAD_CONTROLLERS]; memcpy(held, s_was, sizeof held);      /* since the last sweep or longer */
    for (int c = 0; c < PAD_CONTROLLERS; c++) {
        there[c] = kind[c] != 0; if (!there[c]) { was[c] = stale[c] = 0; hands[c] = 0; continue; }
        enum { LT = PADX_LT, RT = PADX_RT };                    /* bits XInput does not use */
        const u16 down = (u16)(gp[c].wButtons | (gp[c].bLeftTrigger > s_pcfg.trig ? LT : 0) | (gp[c].bRightTrigger > s_pcfg.trig ? RT : 0));
        stale[c] = front ? stale[c] & down : down;              /* held since another window was in front: nothing until it is let go */
        gp[c].wButtons &= (WORD)~stale[c]; if (stale[c] & LT) gp[c].bLeftTrigger = 0; if (stale[c] & RT) gp[c].bRightTrigger = 0;
        if (played[c] && (was[c] & ~down)) hands[c] = 1;         /* pressed and let go: a pedal that rests half way down never is */
        if (down & ~was[c] & ~stale[c]) { takes = c; played[c] = 1; }
        s_by_own[c] &= was[c]; was[c] = down; }                 /* s_by_own: what is new gets its layout below, where its port is known */
    int before[PAD_MAX_HOST_PORTS]; memcpy(before, s_port_dev, sizeof before);
    /* In a match (its pause too) places change only for a controller whose place has no car there while the first one has: one player alone. */
    int may = cellPad_match_hook && !cellPad_match_hook(); if (!may && takes >= 0 && cellPad_seat_hook && cellPad_seat_hook(0)) { may = 1; for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) if (s_port_dev[p] == takes + 1 && cellPad_seat_hook((u32)p)) may = 0; }
    pad_ports_give(there, hands, PAD_CONTROLLERS, s_port_dev + s_kb_player, PAD_MAX_HOST_PORTS - s_kb_player, may ? takes : -1);
    { const int f = s_kb_player, c0 = before[f], c1 = s_port_dev[f]; if (c0 && c1 && c0 != c1 && there[c0 - 1]) fprintf(stderr, "[cellPad] controller %d is played, controller %d by nobody yet: it has the first place now\n", c1, c0); }
    for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) {
        const int c = s_port_dev[p] - 1;
        s_port_kind[p] = c < 0 ? PAD_KIND_NONE : kind[c]; s_port_motion[p] = c >= 0 && motion[c];
        { const int k = c - PAD_XI_SLOTS; s_port_battery[p] = k >= 0 ? battery[k] : PAD_BATTERY_UNKNOWN; s_port_cable[p] = k >= 0 && cable[k];
          if (k >= 0) { pad_hid_player(k, p + 1); if (front && pressed[k] && s_pcfg.touch == 1) s_touch_presses[p]++; } }
        if (c < 0 || !front) { pad_talk_ends(p); pad_more_forget(p); memset(s_down_at[p], 0, sizeof s_down_at[p]); memset(&s_rears[p], 0, sizeof s_rears[p]); pad_host_release(&s_host_state[p]); s_host_state[p].connected = c >= 0; continue; }
        const int own = pad_own_now((u32)p); const u16 fresh = (u16)(was[c] & ~held[c]); if (own) s_by_own[c] |= fresh; else s_by_own[c] &= (u16)~fresh;
        const u16 mute = (u16)(was[c] & pad_moved() & (own ? ~s_by_own[c] : s_by_own[c]));
        gp[c].wButtons &= (WORD)~mute; if (mute & PADX_LT) gp[c].bLeftTrigger = 0; if (mute & PADX_RT) gp[c].bRightTrigger = 0;
        pad_from_gamepad(p, &gp[c], own, mute);
        if (flicked[c]) pad_dash_start((u32)p);
    }
    for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) {
        const int c = before[p] - 1; if (c < 0) continue;
        if (!there[c]) {        /* gone; the one that only lay there while the keyboard played nobody misses */
            if (played[c] && !(p == 0 && s_keyboard_plays) && cellPad_lost_hook && cellPad_lost_hook((u32)p)) pad_bye_start((u32)p, now);
            if (p == 0 && played[c] && !s_keyboard_plays && cellPad_match_hook && cellPad_match_hook()) s_lost0 = 1;
            played[c] = 0; }
        if (!front || s_port_dev[p] != before[p] || (p == 0 && s_keyboard_plays)) pad_motors(c, 0, 0);
    }
    for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) if (pad_bye((u32)p, now)) s_host_state[p].connected = 1;
    s_front = front;
    if (!s_ended) pad_key_helpers(pad_window_in_front());
    /* PAD_FAKE_PORTS=<n> (testing): ports below n with no controller read as connected, idle pads
     * (sticks centred, nothing pressed) -- for trying what a title offers with more controllers
     * plugged in (Twisted Metal's MULTI-PLAYER / split-screen) on a machine with one. */
    { const int fake = pad_fake_ports();
      for (int i = 1; i < fake && i < PAD_MAX_HOST_PORTS; i++)   /* port 0 is the virtual pad already */
          if (!s_host_state[i].connected) { pad_host_release(&s_host_state[i]); s_host_state[i].connected = 1; } }
}

/* A dead controller locks nobody out. The title says whose buttons the page on top takes (cellPad_page_asks). Is nobody of them there any more, the others work it: what they press goes to his
 * port instead of theirs, first of all the keyboard's, until the page is closed, also when his controller is back meanwhile (then both can). Not while somebody plays, and not while one who is there has
 * a page of his own. What was held when it begins, or is still held when it ends, says nothing until it was let go. PAD_STAND_IN=0: never. */
static struct { volatile u32 ports; volatile unsigned long long ms; } s_asks[PAD_MAX_HOST_PORTS];
void cellPad_page_asks(u32 ports)
{
    ports &= (1u << PAD_MAX_HOST_PORTS) - 1u; if (!ports) return;
    u32 p = 0; while (!(ports >> p & 1u)) p++;
    s_asks[p].ports = ports; s_asks[p].ms = pad_now_ms();
}
static void pad_stand_in(unsigned long long now)
{
    static int off = -1; if (off < 0) { const char* e = getenv("PAD_STAND_IN"); off = e && *e == '0'; } if (off) return;
    static u16 stale[PAD_MAX_HOST_PORTS], last[PAD_MAX_HOST_PORTS]; static u8 tilted[PAD_MAX_HOST_PORTS];
    if (s_port_dev[0] || (s_lost0 && cellPad_match_hook && !cellPad_match_hook())) s_lost0 = 0;
    const int was = s_stands; int want = -1, own_page = 0, fresh = 0; u32 there = 0;
    for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) if (p ? s_port_dev[p] || p < pad_fake_ports() : s_kb_player || !s_lost0) there |= 1u << p;
    if (!(cellPad_driving_hook && cellPad_driving_hook()))
        for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) {
            const unsigned long long at = s_asks[p].ms, age = now > at ? now - at : 0; if (!at || age > 150) continue;
            if (p != was && (s_asks[p].ports & there)) own_page = 1; else if (want < 0 || p == was) { want = p; fresh = age < 50; } }
    if (own_page) want = -1;
    if (want != was) {
        for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) { stale[p] = want >= 0 ? 0xFFFF : last[p]; tilted[p] = want >= 0; }
        s_stands = want;
        if (want >= 0) printf("[cellPad] player %d's controller is gone: the others work his page\n", want + 1); else printf("[cellPad] everybody has his own page again\n"); fflush(stdout); }
    for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) {
        const u16 down = s_host_state[p].buttons; stale[p] &= down; last[p] = fresh ? down : last[p] & down;
        if (stale[p]) { s_host_state[p].buttons = down & (u16)~stale[p]; pad_press_from_buttons(&s_host_state[p], s_host_state[p].buttons); } }
    if (want < 0) return;
    PadHostState* const to = &s_host_state[want]; to->connected = 1;
    for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) {
        PadHostState* const h = &s_host_state[p]; if (p == want || !h->connected) continue;
        const int pushed = abs(h->analog_lx - 128) > 40 || abs(h->analog_ly - 128) > 40; if (!pushed) tilted[p] = 0;
        to->buttons |= h->buttons; if (pushed && !tilted[p]) { to->analog_lx = h->analog_lx; to->analog_ly = h->analog_ly; }
        const int on = h->connected; pad_host_release(h); h->connected = on; }
    pad_press_from_buttons(to, to->buttons);
}
int cellPad_stands_for(void) { return s_stands; }

/* Every controller goes one port on, or back; what it holds at that moment (the button that chose split screen) says nothing on the new port. */
int cellPad_keyboard_player(int on)
{
    if (on < 0 || !on == !s_kb_player) return s_kb_player;
    pad_lock(); const int last = PAD_MAX_HOST_PORTS - 1;
    if (on && (pad_no_keyboard() || s_port_dev[last])) { pad_unlock(); return 0; }      /* no keyboard, or a controller for every port */
    if (on) { memmove(s_port_dev + 1, s_port_dev, last * sizeof *s_port_dev); s_port_dev[0] = 0; }
    else if (!s_port_dev[0]) { memmove(s_port_dev, s_port_dev + 1, last * sizeof *s_port_dev); s_port_dev[last] = 0; }
    int kind[PAD_CONTROLLERS] = {0}, motion[PAD_CONTROLLERS] = {0}, n = 0;
    for (int p = 0; p <= last; p++) { const int c = s_port_dev[p] - 1, old = on ? p - 1 : p + 1; if (c >= 0 && old >= 0 && old <= last) { kind[c] = s_port_kind[old]; motion[c] = s_port_motion[old]; } }
    for (int p = 0; p <= last; p++) {
        const int c = s_port_dev[p] - 1; pad_more_forget(p); pad_host_release(&s_host_state[p]); s_host_state[p].connected = c >= 0; s_port_kind[p] = c < 0 ? PAD_KIND_NONE : kind[c]; s_port_motion[p] = c >= 0 && motion[c];
        if (c >= 0) { n++; s_stale[c] = s_was[c]; pad_motors(c, 0, 0); } }
    s_kb_player = !!on; s_stands = -1; s_lost0 = 0; for (int p = 0; p <= last; p++) s_asks[p].ms = 0; if (on) { s_keyboard_plays = 1; s_host_state[0].connected = 1; }
    pad_track_assign(); pad_unlock();
    printf(on ? "[cellPad] keyboard and mouse are player 1, %d controller(s) from player 2 on\n" : "[cellPad] keyboard, mouse and the first controller are player 1 again (%d controllers)\n", n); fflush(stdout);
    return s_kb_player;
}
int cellPad_controllers(void) { int n = 0; for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) n += s_port_dev[p] != 0; return n; }

static void pad_init_backend(void)
{
    /* XInput needs no explicit init, only the run-time load of the DLL */
    { static volatile LONG once; if (pad_xinput_load() && !InterlockedExchange(&once, 1)) { HANDLE t = CreateThread(NULL, 0, pad_look_thread, NULL, 0, NULL); if (t) CloseHandle(t); } }
    pad_hid_start();
}

static void pad_shutdown_backend(void)
{
    /* XInput needs no explicit shutdown */
}

#endif /* PAD_BACKEND_XINPUT */

/* ---------------------------------------------------------------------------
 * SDL2 backend
 * -----------------------------------------------------------------------*/

#if PAD_BACKEND_SDL2

int cellPad_keyboard_player(int on) { (void)on; return 0; }      /* not on this backend yet */
void cellPad_page_asks(u32 ports) { (void)ports; }
int cellPad_stands_for(void) { return -1; }
int cellPad_controllers(void) { int n = 0; for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) n += s_sdl_controllers[p] != NULL; return n; }

static u8 pad_sdl_axis_to_u8(int raw)
{
    /* SDL axis: -32768..32767 -> 0..255 with center at 128 */
    int val = ((raw + 32768) * 255) / 65535;
    if (val < 0) val = 0;
    if (val > 255) val = 255;
    return (u8)val;
}

static u8 pad_sdl_trigger_to_u8(int raw)
{
    /* SDL trigger: 0..32767 -> 0..255 */
    int val = (raw * 255) / 32767;
    if (val < 0) val = 0;
    if (val > 255) val = 255;
    return (u8)val;
}

/* Send port i's rumble state to its controller, with a fresh duration. */
static void pad_sdl_rumble_send(int i)
{
    SDL_GameController* gc = s_sdl_controllers[i];
    if (!gc) return;
    PadRumble* r = &s_rumble[i];
    const int on = r->lo || r->hi;
    SDL_GameControllerRumble(gc, r->lo, r->hi, on ? PAD_RUMBLE_HOLD_MS : 0);
    r->sent_ms = on ? pad_now_ms() : 0;
}

/* ---- what a PlayStation controller has besides (cellPad.h: cellPad_feel ...), the way pad_hid.c does it on Windows. SDL keeps the pad's own protocol, checksum
 * and thread to itself; it takes the 47 bytes that a cable and Bluetooth have in common. Where it has no way to the pad itself (no right to open hidraw), it
 * says so once and the rest goes on as without. */
static struct { pad_feel want; unsigned long long want_ms, sent_ms; u8 last[47], known, off, touch, mic; u32 touches; } s_sdl_ps[PAD_MAX_HOST_PORTS];
static u32 s_sdl_mics; static u8 s_sdl_mic_light;
static int pad_sdl_kind(int p)
{
    if (!s_sdl_controllers[p]) return PAD_KIND_NONE;
    switch (SDL_GameControllerGetType(s_sdl_controllers[p])) {
    case SDL_CONTROLLER_TYPE_PS4: return PAD_KIND_DS4;
    case SDL_CONTROLLER_TYPE_PS5: return PAD_KIND_DS5;
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO: return PAD_KIND_NSW;
    default: return PAD_KIND_XBOX; }
}
static void pad_sdl_feel_send(int p, int end)
{
    static const u8 own[4][3] = { { 0, 0, 64 }, { 64, 0, 0 }, { 0, 64, 0 }, { 32, 0, 32 } };      /* the player's colour outside a match */
    const int kind = pad_sdl_kind(p); if ((kind != PAD_KIND_DS4 && kind != PAD_KIND_DS5) || s_sdl_ps[p].off) return;
    const unsigned long long now = pad_now_ms(); if (!end && now - s_sdl_ps[p].sent_ms < 30) return;
    const int fresh = !end && s_sdl_ps[p].want_ms && now - s_sdl_ps[p].want_ms < 500; const pad_feel* const f = &s_sdl_ps[p].want; const pad_trigger loose = { 0 };
    pad_ps_state s; memset(&s, 0, sizeof s); u8 o[47];
    if (kind == PAD_KIND_DS5) { s.triggers = 1; pad_ps_trigger(fresh ? &f->lt : &loose, s_pcfg.push, s.lt); pad_ps_trigger(fresh ? &f->rt : &loose, s_pcfg.push, s.rt); s.mic = s_sdl_mic_light ? 2 : 1; s.lamps = (u8)(p + 1); }
    if (s_pcfg.light) { s.light = 1; const int by_feel = fresh && f->light; s.r = by_feel ? f->r : own[p][0]; s.g = by_feel ? f->g : own[p][1]; s.b = by_feel ? f->b : own[p][2]; }
    pad_ps_common(&s, o); if (s_sdl_ps[p].known && !memcmp(o, s_sdl_ps[p].last, 47)) return;      /* never twice the same */
    const int bad = kind == PAD_KIND_DS5 ? SDL_GameControllerSendEffect(s_sdl_controllers[p], o, 47) : s.light ? SDL_GameControllerSetLED(s_sdl_controllers[p], s.r, s.g, s.b) : 0;
    s_sdl_ps[p].sent_ms = now; s_sdl_ps[p].known = 1; memcpy(s_sdl_ps[p].last, o, 47);
    if (bad) { s_sdl_ps[p].off = 1; fprintf(stderr, "[cellPad] SDL controller on port %d: no way to its light bar and triggers (%s)\n", p, SDL_GetError()); }
}
/* touch pad and microphone button; gives the buttons they add */
static u16 pad_sdl_feel_poll(int p)
{
    SDL_GameController* const gc = s_sdl_controllers[p]; const u8 touch = SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_TOUCHPAD), mic = pad_sdl_kind(p) == PAD_KIND_DS5 && SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_MISC1);
    if (touch && !s_sdl_ps[p].touch && s_pcfg.touch == 1) s_sdl_ps[p].touches++;
    if (mic && !s_sdl_ps[p].mic) s_sdl_mics++;
    s_sdl_ps[p].touch = touch; s_sdl_ps[p].mic = mic; pad_sdl_feel_send(p, 0);
    return touch && s_pcfg.touch == 2 ? CELL_PAD_CTRL_SELECT : 0;
}

/* ---- hot-plug ------------------------------------------------------------
 * A DualSense over Bluetooth drops off when it is switched off or idles, and
 * comes back as a NEW SDL device (a new instance id, maybe another index).
 * This used to open controllers by device index == PS3 port and ask
 * SDL_IsGameController(port) again on every poll. With Homebrew's SDL2, which
 * is sdl2-compat over SDL3, a device index is resolved through a list that is
 * refreshed only by SDL_NumJoysticks() or by the SDL2 event filter (installed
 * with an SDL window, which the Metal build never makes): the list kept the
 * switched-off pad's instance id, SDL_IsGameController(0) stayed false, and
 * the pad that came back was never opened until the game was restarted.
 *
 * Now each poll drains SDL's joystick/controller events (nothing else here
 * reads them, and without a window nothing else does either, so they piled up
 * in the queue), closes a controller SDL says is gone, by its own handle, and
 * on a device event -- or every PAD_SDL_RESCAN_MS while a port is free, in
 * case a window's event loop ate the event -- walks the device list from
 * SDL_NumJoysticks() and opens every game controller that is not open yet:
 * into the port its GUID had last (the same pad reconnecting gets its port
 * back), else the lowest free one. A new controller starts with its motors
 * off and no rumble left over. The port reads connected again on the next
 * poll, and cellPadGetInfo/GetInfo2/PeriphGetInfo flag the change once with
 * CELL_PAD_STATUS_ASSIGN_CHANGES (port 0 is the virtual pad and never reads
 * disconnected). */
#define PAD_SDL_RESCAN_MS 1000

static int pad_sdl_port_of(SDL_JoystickID id)
{
    for (int p = 0; p < PAD_MAX_HOST_PORTS; p++)
        if (s_sdl_controllers[p] && s_sdl_ids[p] == id) return p;
    return -1;
}

/* Close port p's controller (gone, or shutting down). */
static void pad_sdl_close(int p, int gone)
{
    SDL_GameController* gc = s_sdl_controllers[p];
    if (!gc) return;
    if (gone) fprintf(stderr, "[cellPad] SDL controller on port %d disconnected (instance %d)\n", p, (int)s_sdl_ids[p]);
    else      { SDL_GameControllerRumble(gc, 0, 0, 0); pad_sdl_feel_send(p, 1); }
    { const u32 touches = s_sdl_ps[p].touches; memset(&s_sdl_ps[p], 0, sizeof s_sdl_ps[p]); s_sdl_ps[p].touches = touches; }
    SDL_GameControllerClose(gc);
    s_sdl_controllers[p] = NULL;
    s_sdl_ids[p] = -1;
    memset(&s_rumble[p], 0, sizeof s_rumble[p]);
    pad_host_release(&s_host_state[p]);
}

/* Open every game controller SDL lists that no port has yet. */
static void pad_sdl_scan(void)
{
    const int n = SDL_NumJoysticks();   /* also refreshes sdl2-compat's index list */
    for (int idx = 0; idx < n; idx++) {
        if (!SDL_IsGameController(idx)) continue;
        const SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(idx);
        if (id < 0 || pad_sdl_port_of(id) >= 0) continue;
        const SDL_JoystickGUID guid = SDL_JoystickGetDeviceGUID(idx);
        int port = -1, back = 0;
        for (int p = 0; p < PAD_MAX_HOST_PORTS && port < 0; p++)
            if (!s_sdl_controllers[p] && s_sdl_had[p] && !memcmp(&s_sdl_last_guid[p], &guid, sizeof guid)) { port = p; back = 1; }
        for (int p = 0; p < PAD_MAX_HOST_PORTS && port < 0; p++)
            if (!s_sdl_controllers[p]) port = p;
        if (port < 0) return;                 /* every port has a controller */
        SDL_GameController* gc = SDL_GameControllerOpen(idx);
        if (!gc) {
            fprintf(stderr, "[cellPad] SDL controller %d: open failed: %s\n", idx, SDL_GetError());
            continue;
        }
        s_sdl_controllers[port] = gc;
        s_sdl_ids[port] = id;
        s_sdl_last_guid[port] = guid;
        s_sdl_had[port] = 1;
        memset(&s_rumble[port], 0, sizeof s_rumble[port]);   /* nothing left over from before */
        SDL_GameControllerRumble(gc, 0, 0, 0);
        const char* name = SDL_GameControllerName(gc);
        fprintf(stderr, "[cellPad] SDL controller %s on port %d: %s (instance %d)%s\n",
                back ? "reconnected" : "connected", port, name ? name : "?", (int)id,
                SDL_GameControllerHasRumble(gc) ? "" : " (no rumble)");
    }
}

/* Device changes since the last poll; force = scan now (init). */
static void pad_sdl_hotplug(int force)
{
    int changed = force;
    SDL_Event ev[32];
    int got;
    /* SDL_JOYAXISMOTION (0x600) up to the touch events (0x700): every
     * joystick and game controller event, which only this file uses. */
    while ((got = SDL_PeepEvents(ev, 32, SDL_GETEVENT, SDL_JOYAXISMOTION, SDL_JOYAXISMOTION + 0xFF)) > 0)
        for (int i = 0; i < got; i++)
            if (ev[i].type == SDL_JOYDEVICEADDED || ev[i].type == SDL_JOYDEVICEREMOVED ||
                ev[i].type == SDL_CONTROLLERDEVICEADDED || ev[i].type == SDL_CONTROLLERDEVICEREMOVED)
                changed = 1;
    for (int p = 0; p < PAD_MAX_HOST_PORTS; p++)
        if (s_sdl_controllers[p] && !SDL_GameControllerGetAttached(s_sdl_controllers[p])) {
            pad_sdl_close(p, 1);
            changed = 1;
        }
    int free_port = 0;
    for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) if (!s_sdl_controllers[p]) free_port = 1;
    if (!free_port) return;
    const unsigned long long now = pad_now_ms();
    if (!changed && s_sdl_scan_ms && now - s_sdl_scan_ms < PAD_SDL_RESCAN_MS) return;
    s_sdl_scan_ms = now;
    pad_sdl_scan();
}

static void pad_poll_sdl2(void)
{
    SDL_GameControllerUpdate();
    pad_sdl_hotplug(0);

    for (int i = 0; i < PAD_MAX_HOST_PORTS; i++) {
        SDL_GameController* gc = s_sdl_controllers[i];
        if (!gc) {
            pad_host_release(&s_host_state[i]);
            memset(&s_rumble[i], 0, sizeof s_rumble[i]);
            continue;
        }

        s_host_state[i].connected = 1;

        /* Keep a rumble the title set going (see PAD_RUMBLE_HOLD_MS). */
        if (s_rumble[i].sent_ms && pad_now_ms() - s_rumble[i].sent_ms >= PAD_RUMBLE_RENEW_MS)
            pad_sdl_rumble_send(i);

        u16 btns = 0;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_BACK))          btns |= CELL_PAD_CTRL_SELECT;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_LEFTSTICK))     btns |= CELL_PAD_CTRL_L3;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_RIGHTSTICK))    btns |= CELL_PAD_CTRL_R3;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_START))         btns |= CELL_PAD_CTRL_START;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_UP))       btns |= CELL_PAD_CTRL_UP;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_RIGHT))    btns |= CELL_PAD_CTRL_RIGHT;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_DOWN))     btns |= CELL_PAD_CTRL_DOWN;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_DPAD_LEFT))     btns |= CELL_PAD_CTRL_LEFT;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_LEFTSHOULDER))  btns |= CELL_PAD_CTRL_L1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) btns |= CELL_PAD_CTRL_R1;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_Y))             btns |= CELL_PAD_CTRL_TRIANGLE;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_B))             btns |= CELL_PAD_CTRL_CIRCLE;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_A))             btns |= CELL_PAD_CTRL_CROSS;
        if (SDL_GameControllerGetButton(gc, SDL_CONTROLLER_BUTTON_X))             btns |= CELL_PAD_CTRL_SQUARE;

        /* Triggers via axis */
        int lt = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
        int rt = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
        if (lt > 3000) btns |= CELL_PAD_CTRL_L2;
        if (rt > 3000) btns |= CELL_PAD_CTRL_R2;

        btns |= pad_sdl_feel_poll(i);
        s_host_state[i].buttons = btns;

        /* Analog sticks */
        s_host_state[i].analog_lx = pad_sdl_axis_to_u8(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX));
        s_host_state[i].analog_ly = pad_sdl_axis_to_u8(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY));
        s_host_state[i].analog_rx = pad_sdl_axis_to_u8(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_RIGHTX));
        s_host_state[i].analog_ry = pad_sdl_axis_to_u8(SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_RIGHTY));

        /* Triggers */
        s_host_state[i].trigger_l2 = pad_sdl_trigger_to_u8(lt);
        s_host_state[i].trigger_r2 = pad_sdl_trigger_to_u8(rt);

        /* Pressure: SDL has digital buttons, so 0 or 255 */
        s_host_state[i].press_up       = (btns & CELL_PAD_CTRL_UP)       ? 255 : 0;
        s_host_state[i].press_down     = (btns & CELL_PAD_CTRL_DOWN)     ? 255 : 0;
        s_host_state[i].press_left     = (btns & CELL_PAD_CTRL_LEFT)     ? 255 : 0;
        s_host_state[i].press_right    = (btns & CELL_PAD_CTRL_RIGHT)    ? 255 : 0;
        s_host_state[i].press_triangle = (btns & CELL_PAD_CTRL_TRIANGLE) ? 255 : 0;
        s_host_state[i].press_circle   = (btns & CELL_PAD_CTRL_CIRCLE)   ? 255 : 0;
        s_host_state[i].press_cross    = (btns & CELL_PAD_CTRL_CROSS)    ? 255 : 0;
        s_host_state[i].press_square   = (btns & CELL_PAD_CTRL_SQUARE)   ? 255 : 0;
        s_host_state[i].press_l1       = (btns & CELL_PAD_CTRL_L1)       ? 255 : 0;
        s_host_state[i].press_r1       = (btns & CELL_PAD_CTRL_R1)       ? 255 : 0;
    }
}

static void pad_init_backend(void)
{
    if (!s_sdl_inited) {
        /* Face buttons by position, as on a PlayStation pad: SDL's A is
         * the bottom one (Cross), B the right one (Circle). By default
         * SDL 2 maps a Nintendo controller by its printed labels, which
         * put Cross on the right (the button marked A) and Circle at the
         * bottom: confirm and cancel swapped against a PS3 pad, with
         * Square and Triangle swapped too. Everything a PS3 title shows
         * is a PS3 symbol, so the position is what counts. Xbox and
         * PlayStation pads are the same either way. Set before the
         * subsystem is started (or found already started), so it holds for
         * the first controller.
         * SDL_GAMECONTROLLER_USE_BUTTON_LABELS=1 in the environment
         * still wins over this. */
        SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");
        if (SDL_WasInit(SDL_INIT_GAMECONTROLLER) == 0) {
            /* The game is not always the focused app: on macOS its window
             * can belong to another process (the launcher in
             * tools/host_window), and then this process is never in the
             * foreground. Controller input must not depend on focus. The
             * hint stops SDL dropping joystick events while it has no
             * focused window and lets Apple's GameController framework
             * deliver them to a background process
             * (GCController.shouldMonitorBackgroundEvents). The HIDAPI
             * drivers (DualShock 4, DualSense) read IOKit directly and never
             * cared. SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS=0 in the
             * environment still wins over this. */
            SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
            SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER);
        }
        s_sdl_inited = 1;
    }
    memset(s_sdl_controllers, 0, sizeof(s_sdl_controllers));
    for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) s_sdl_ids[p] = -1;

    /* Open any controllers already connected */
    pad_sdl_hotplug(1);
}

static void pad_shutdown_backend(void)
{
    for (int i = 0; i < PAD_MAX_HOST_PORTS; i++) pad_sdl_close(i, 0);
    memset(s_rumble, 0, sizeof s_rumble);
}

#endif /* PAD_BACKEND_SDL2 */

/* ---------------------------------------------------------------------------
 * Poll dispatcher
 * -----------------------------------------------------------------------*/

/* Re-poll the host at most every PAD_POLL_INTERVAL_MS; serve cached state in
 * between.
 *
 * XInputGetState is a driver call, and on a slot with nothing plugged in it is
 * an expensive one: measured at 97.6 us for a sweep of the 7 host ports on a
 * machine with no controller attached. cellPadGetData ran that sweep on EVERY
 * call, and a guest that polls the pad from a spin loop -- The Simpsons Arcade
 * Game does, in its input stage -- therefore spends its whole main thread
 * inside the input driver.
 *
 * 3.5 ms is 285 Hz, well above the 60 Hz a title can actually observe (and above
 * a real DualShock 3's own report rate), so no game can tell the difference,
 * including one sampling for button-press edges. */
#define PAD_POLL_INTERVAL_US 3500

/* Not GetTickCount64: it moves in steps of 15.6 ms, so "every 4 ms" was 64 times a second, and a press waited up to a
 * step before a title running at 165 frames a second could see it. */
static unsigned long long pad_now_us(void)
{
#ifdef _WIN32
    static LARGE_INTEGER f; LARGE_INTEGER t; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t);
    return (unsigned long long)(t.QuadPart / f.QuadPart) * 1000000ull + (unsigned long long)(t.QuadPart % f.QuadPart) * 1000000ull / (unsigned long long)f.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000000ull + (unsigned long long)ts.tv_nsec / 1000ull;
#endif
}

static unsigned long long pad_now_ms(void) { return pad_now_us() / 1000ull; }

static void pad_poll_backend(void)
{
    static unsigned long long s_last_us = 0;
    unsigned long long now = pad_now_us();
    if (s_last_us && now - s_last_us < PAD_POLL_INTERVAL_US) return;
    if (!pad_lock_try()) return;   /* another thread is polling: its result serves this read */
    s_last_us = now;
    /* A real pad streams reports at roughly this rate whether or not anything
     * changed, and libpad buffers them; a fresh sweep is a fresh report for
     * every port. cellPadGetData hands each one out exactly once. */
    for (int _i = 0; _i < PAD_MAX_HOST_PORTS; _i++) s_data_fresh[_i] = 1;

#if PAD_BACKEND_XINPUT
    pad_poll_xinput();
#elif PAD_BACKEND_SDL2
    pad_poll_sdl2();
#endif
    s_keyboard_plays = pad_keyboard_turn();
    if (s_keyboard_plays) pad_poll_keyboard();
#if PAD_BACKEND_XINPUT
    pad_stand_in(pad_now_ms());
#endif
    pad_track_assign();
    pad_unlock();
}

/* ---------------------------------------------------------------------------
 * API implementations
 * -----------------------------------------------------------------------*/

s32 cellPadInit(u32 max_connect)
{
    printf("[cellPad] Init(max_connect=%u)\n", max_connect);

    if (s_pad_initialized)
        return CELL_PAD_ERROR_ALREADY_OPENED;

    /* The bound is the 127-slot pad table, not the 7 ports: larger requests
     * are accepted and clamped. Resistance: Fall of Man asks for 8; rejected,
     * the library stayed closed, every GetInfo failed and the title never
     * polled the pad -- stuck on "Press the START button". */
    if (max_connect == 0 || max_connect > 127)
        return CELL_PAD_ERROR_INVALID_PARAMETER;

    s_pad_initialized = 1;
    s_max_connect = max_connect > CELL_PAD_MAX_PORT_NUM ? CELL_PAD_MAX_PORT_NUM : max_connect;
    memset(s_port_setting, 0, sizeof(s_port_setting));
    for (int i = 0; i < PAD_MAX_HOST_PORTS; i++)
        pad_host_release(&s_host_state[i]);

    pad_lock();
    pad_init_backend();
    pad_unlock();
    { static int once; if (!once) { once = 1; { extern void ps3_at_leave(void (*)(void)); ps3_at_leave(cellPad_at_end); } } }

    /* Do an initial poll to detect connected controllers */
    pad_poll_backend();
    /* What is there at start is the baseline; only later changes are
     * flagged CELL_PAD_STATUS_ASSIGN_CHANGES. */
    for (int i = 0; i < PAD_MAX_HOST_PORTS; i++) {
        s_port_reported[i] = s_host_state[i].connected || i == 0;
        s_port_changed[i] = 0;
    }

    return CELL_OK;
}

s32 cellPadEnd(void)
{
    printf("[cellPad] End()\n");

    if (!s_pad_initialized)
        return CELL_PAD_ERROR_NOT_OPENED;

    pad_lock();
    pad_shutdown_backend();
    pad_unlock();

    s_pad_initialized = 0;
    s_max_connect = 0;
    return CELL_OK;
}

#if PAD_BACKEND_XINPUT
static int pad_ps_slot(u32 port)      /* the slot of the PlayStation pad that plays this port now, -1 = none does */
{
    if (port >= PAD_MAX_HOST_PORTS || (port == 0 && s_keyboard_plays) || !s_front) return -1;
    const int c = s_port_dev[port] - 1, k = s_port_kind[port]; return c >= PAD_XI_SLOTS && (k == PAD_KIND_DS4 || k == PAD_KIND_DS5) ? c - PAD_XI_SLOTS : -1;
}
int cellPad_feels(u32 port, u16* lt, u16* rt)
{
    if (pad_ps_slot(port) < 0) return 0;
    if (lt) *lt = pad_means(10, 1, port); if (rt) *rt = pad_means(11, 1, port);
    return (s_pcfg.light ? PAD_FEELS_LIGHT : 0) | (s_pcfg.push && s_port_kind[port] == PAD_KIND_DS5 ? PAD_FEELS_TRIGGERS : 0);
}
void cellPad_feel(u32 port, const pad_feel* f) { const int k = pad_ps_slot(port); if (k >= 0) pad_hid_feel(k, f); }
int  cellPad_battery(u32 port, int* cable)
{
    if (port >= PAD_MAX_HOST_PORTS || !s_port_dev[port] || s_port_battery[port] == PAD_BATTERY_UNKNOWN) return -1;
    if (cable) *cable = s_port_cable[port]; return s_port_battery[port];
}
u32  cellPad_touch_presses(u32 port) { return port < PAD_MAX_HOST_PORTS ? s_touch_presses[port] : 0; }
u32  cellPad_mic_presses(void) { return pad_hid_mic_presses(-1); }
void cellPad_mic_light(int on) { pad_hid_mic_light(-1, on); }
#elif PAD_BACKEND_SDL2
static int pad_sdl_plays(u32 port) { return port < PAD_MAX_HOST_PORTS && s_sdl_controllers[port] != NULL && !(port == 0 && s_keyboard_plays); }
int cellPad_feels(u32 port, u16* lt, u16* rt)
{
    if (!pad_sdl_plays(port) || s_sdl_ps[port].off) return 0;
    if (lt) *lt = CELL_PAD_CTRL_L2; if (rt) *rt = CELL_PAD_CTRL_R2; const int kind = pad_sdl_kind(port);
    return (s_pcfg.light && (kind == PAD_KIND_DS4 || kind == PAD_KIND_DS5) ? PAD_FEELS_LIGHT : 0) | (s_pcfg.push && kind == PAD_KIND_DS5 ? PAD_FEELS_TRIGGERS : 0);
}
void cellPad_feel(u32 port, const pad_feel* f) { pad_lock(); if (pad_sdl_plays(port)) { s_sdl_ps[port].want = *f; s_sdl_ps[port].want_ms = pad_now_ms(); } pad_unlock(); }      /* the next poll sends it */
int  cellPad_battery(u32 port, int* cable)
{
    if (!pad_sdl_plays(port)) return -1;
    const SDL_JoystickPowerLevel l = SDL_JoystickCurrentPowerLevel(SDL_GameControllerGetJoystick(s_sdl_controllers[port])); if (cable) *cable = l == SDL_JOYSTICK_POWER_WIRED;
    return l == SDL_JOYSTICK_POWER_EMPTY ? 5 : l == SDL_JOYSTICK_POWER_LOW ? 20 : l == SDL_JOYSTICK_POWER_MEDIUM ? 60 : l == SDL_JOYSTICK_POWER_FULL || l == SDL_JOYSTICK_POWER_WIRED ? 100 : -1;
}
u32  cellPad_touch_presses(u32 port) { return port < PAD_MAX_HOST_PORTS ? s_sdl_ps[port].touches : 0; }
u32  cellPad_mic_presses(void) { return s_sdl_mics; }
void cellPad_mic_light(int on) { s_sdl_mic_light = on != 0; }
#else
int  cellPad_feels(u32 port, u16* lt, u16* rt) { (void)port; (void)lt; (void)rt; return 0; }
void cellPad_feel(u32 port, const pad_feel* f) { (void)port; (void)f; }
int  cellPad_battery(u32 port, int* cable) { (void)port; (void)cable; return -1; }
u32  cellPad_touch_presses(u32 port) { (void)port; return 0; }
u32  cellPad_mic_presses(void) { return 0; }
void cellPad_mic_light(int on) { (void)on; }
#endif

/* What plays a port now (pad_hid.h PAD_KIND_*; 0 = the keyboard, or nothing): button prompts follow it. */
int cellPad_port_kind(u32 port)
{
#if PAD_BACKEND_XINPUT
    return port < PAD_MAX_HOST_PORTS && !(port == 0 && s_keyboard_plays) ? s_port_kind[port] : 0;
#elif PAD_BACKEND_SDL2
    return pad_sdl_plays(port) ? pad_sdl_kind(port) : 0;
#else
    (void)port; return 0;
#endif
}

void cellPad_config_reload(void) { pad_lock(); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load(); pad_unlock(); }   /* input.cfg changed */

/* ---- for a page of the title's that changes the keys (cellPad.h) ---- */
volatile int cellPad_pointer; volatile unsigned cellPad_press;
static volatile unsigned long long s_asked_ms;      /* when a page last asked for a key */
int cellPad_key_asked(void) { const unsigned long long t = s_asked_ms; return t && pad_now_ms() - t < 250; }
unsigned cellPad_keys_sum(void)
{
    pad_lock(); pad_cfg_load(); unsigned h = 0;
    for (int i = 0; i < s_pcfg.nkeys; i++) { const pad_key_bind* b = &s_pcfg.keys[i]; h = (((h * 31 + (unsigned)pad_key_code(b->key, b->key2, b->how)) * 31 + b->kind) * 31 + b->btn) * 31 + b->ctx; }
    pad_unlock(); return h;
}
int cellPad_key_line(int i, char* out, u32 cap)
{
    static const char* const button[16] = { "SELECT", "L3", "R3", "START", "UP", "RIGHT", "DOWN", "LEFT", "L2", "R2", "L1", "R1", "TRIANGLE", "CIRCLE", "CROSS", "SQUARE" };      /* CELL_PAD_CTRL_* */
    static const char* const tilt[8] = { "LS_UP", "LS_DOWN", "LS_LEFT", "LS_RIGHT", "RS_UP", "RS_DOWN", "RS_LEFT", "RS_RIGHT" };
    pad_lock(); pad_cfg_load();
    const int there = i >= 0 && i < s_pcfg.nkeys; const pad_key_bind b = s_pcfg.keys[there ? i : 0]; pad_unlock();
    if (!there || !cap) return 0;
    const char* when = b.ctx == PADK_DRIVE ? "drive." : b.ctx == PADK_MENU ? "menu." : b.ctx == PADK_FLY ? "fly." : "key."; int n = snprintf(out, cap, "%s%s=", when, cellPad_key_name(pad_key_code(b.key, b.key2, b.how)));
    if (b.kind >= PADT_ACT) snprintf(out + n, n < (int)cap ? cap - (u32)n : 0, "%s", s_act_names[b.kind - PADT_ACT]);
    else if (b.kind) snprintf(out + n, n < (int)cap ? cap - (u32)n : 0, "%s", tilt[b.kind - 1]);
    else for (int k = 0, m = 0; k < 16 && n < (int)cap; k++) if (b.btn & (1u << k)) n += snprintf(out + n, cap - (u32)n, m++ ? "+%s" : "%s", button[k]);
    return 1;
}
int cellPad_watch_line(int i, char* out, u32 cap)
{
    pad_lock(); pad_cfg_load(); const int there = i >= 0 && i < s_pcfg.nwatch, k = there ? pad_key_code(s_pcfg.watch[i].key, s_pcfg.watch[i].key2, s_pcfg.watch[i].how) : 0, a = there ? s_pcfg.watch[i].act : 0; pad_unlock();
    if (!there || !cap) return 0; snprintf(out, cap, "watch.%s=%s", cellPad_key_name(k), s_watch_act[a].n); return 1;
}
/* The lines after the 16 buttons: "LS_DOWN=REVERSE", "B*2=REVTURBO", "LB+B=JUMP" */
static int pad_more_line(int i, int ctx, char* out, u32 cap)
{
    static const char* const button[16] = { "SELECT", "L3", "R3", "START", "UP", "RIGHT", "DOWN", "LEFT", "L2", "R2", "L1", "R1", "TRIANGLE", "CIRCLE", "CROSS", "SQUARE" };
    pad_lock(); pad_cfg_load(); int n = -1; for (int k = 0; k < s_pcfg.nmore && n < 0; k++) if (s_pcfg.more[k].ctx == ctx && !i--) n = k; const pad_rule r = s_pcfg.more[n < 0 ? 0 : n]; char in[24]; snprintf(in, sizeof in, "%s", pad_rule_name(&r)); pad_unlock();
    if (n < 0 || !cap) return 0; int l = snprintf(out, cap, "%s=%s", in, ctx == PADK_WATCH ? s_watch_act[r.kind].n : r.kind >= PADT_ACT ? s_act_names[r.kind - PADT_ACT] : r.kind ? s_in_names[PADI_WAYS + r.kind - 1] : "");
    for (int k = 0, m = 0; ctx != PADK_WATCH && !r.kind && k < 16 && l < (int)cap; k++) if (r.btn & (1u << k)) l += snprintf(out + l, cap - (u32)l, m++ ? "+%s" : "%s", button[k]);
    return 1;
}
int cellPad_watch_pad_line(int i, char* out, u32 cap)
{
    static const char* const n[16] = { "UP", "DOWN", "LEFT", "RIGHT", "START", "BACK", "LS", "RS", "LB", "RB", "LT", "RT", "A", "B", "X", "Y" };
    if (i >= 16) return pad_more_line(i - 16, PADK_WATCH, out, cap); if (i < 0 || !cap) return 0; pad_lock(); pad_cfg_load(); const int a = s_watch_pad[i]; pad_unlock(); snprintf(out, cap, "%s=%s", n[i], i == 4 ? "MENU" : s_watch_act[a].n); return 1;
}
/* The same for the controller, bit by bit (all 16 of them are there): "LB=L1", "Y=DASH", "A=NONE". */
int cellPad_pad_line(int i, char* out, u32 cap)
{
    static const char* const n[16] = { "UP", "DOWN", "LEFT", "RIGHT", "START", "BACK", "LS", "RS", "LB", "RB", "LT", "RT", "A", "B", "X", "Y" };
    static const char* const button[16] = { "SELECT", "L3", "R3", "START", "UP", "RIGHT", "DOWN", "LEFT", "L2", "R2", "L1", "R1", "TRIANGLE", "CIRCLE", "CROSS", "SQUARE" };
    static const char* const tilt[8] = { "LS_UP", "LS_DOWN", "LS_LEFT", "LS_RIGHT", "RS_UP", "RS_DOWN", "RS_LEFT", "RS_RIGHT" };
    if (i >= 16) return pad_more_line(i - 16, PADK_DRIVE, out, cap); if (i < 0 || !cap) return 0; pad_lock(); pad_cfg_load(); const int a = s_pcfg.xact[i]; const u16 b = pad_gives(i, 1); pad_unlock();
    int l = snprintf(out, cap, "%s=%s", n[i], a >= PADT_ACT ? s_act_names[a - PADT_ACT] : a ? tilt[a - 1] : b ? "" : "NONE");
    for (int k = 0, m = 0; !a && k < 16 && l < (int)cap; k++) if (b & (1u << k)) l += snprintf(out + l, cap - (u32)l, m++ ? "+%s" : "%s", button[k]);
    return 1;
}
#if PAD_BACKEND_XINPUT
/* Which button of any controller is pressed: start = 1 once, then 0 with every picture. What is down at the start counts only after it was let go. 0 = none yet, else its number in cellPad_pad_line + 1. */
int cellPad_pad_pressed(int start)
{
    static u16 was; static int pushed = 1; int push = 0; pad_lock(); for (int p = 0; s_front && p < PAD_MAX_HOST_PORTS; p++) if (s_host_state[p].connected && !(p == 0 && s_keyboard_plays)) { const PadHostState* const h = &s_host_state[p]; push |= abs(h->analog_lx - 128) > 90 || abs(h->analog_ly - 128) > 90 || abs(h->analog_rx - 128) > 90 || abs(h->analog_ry - 128) > 90; }
    u16 now = 0; for (int c = 0; c < PAD_CONTROLLERS; c++) now |= s_front ? s_was[c] : 0; const u16 fresh = start ? 0 : (u16)(now & ~was); was = start ? 0xFFFF : now; pad_unlock();
    const int stick = push && !pushed && !start; pushed = start || push; for (int b = 0; b < 16; b++) if (fresh & (1u << b)) return b + 1; return stick ? 17 : 0;      /* 17: a stick was pushed, which that page does not take */
}
int cellPad_pad_held(void) { pad_lock(); u16 now = 0; for (int c = 0; c < PAD_CONTROLLERS; c++) now |= s_was[c]; pad_unlock(); return now != 0; }
/* 1 = a key somebody can mean, 0 = none of those: signs of controllers, languages, the left and right one of Shift, Ctrl and Alt, volume, the Windows key, Print */
static int pad_key_counts(int vk)
{
    return *cellPad_key_name(vk) || vk == VK_PAUSE || vk == VK_APPS || (vk >= VK_MULTIPLY && vk <= VK_DIVIDE) || (vk >= VK_F13 && vk <= VK_F24) || vk == VK_NUMLOCK || vk == VK_SCROLL ||
           vk == VK_OEM_1 || vk == VK_OEM_2 || vk == VK_OEM_3 || (vk >= VK_OEM_4 && vk <= VK_OEM_8) || vk == VK_OEM_102;
}
int cellPad_key_pressed(int start)
{
    static u8 was[256]; static int alt; int got = 0;
    pad_lock(); s_asked_ms = pad_now_ms();
    const int here = pad_host_window_focused(), alt_now = !here || pad_key_down(VK_MENU);
    const long up = __atomic_exchange_n(&s_wheel[0], 0, __ATOMIC_RELAXED), down = __atomic_exchange_n(&s_wheel[1], 0, __ATOMIC_RELAXED);
    if (start || !here) alt = 0;
    else {
        if (up > 0) got = PADKEY_WHEELUP; else if (down > 0) got = PADKEY_WHEELDOWN;
        if (alt_now && !was[VK_MENU]) alt = 1; else if (!alt_now && alt) { alt = 0; got = VK_MENU; } }
    for (int vk = 1; vk < 256; vk++) {
        const u8 now = (u8)(!here || (vk == VK_MENU ? alt_now : pad_key_down(vk))), fresh = now && !was[vk] && !start && here; was[vk] = now;
        if (!fresh || vk == VK_MENU || !pad_key_counts(vk)) continue;
        if (alt_now) alt = 0; else if (!got) got = *cellPad_key_name(vk) && vk != VK_F11 ? vk : -1; }      /* F11: window or whole screen */
    pad_unlock(); return got;
}
int cellPad_key_held(int key)
{
    pad_lock(); s_asked_ms = pad_now_ms(); __atomic_store_n(&s_wheel[0], 0, __ATOMIC_RELAXED); __atomic_store_n(&s_wheel[1], 0, __ATOMIC_RELAXED);
    const int down = key > 0 && key < 256 && pad_host_window_focused() && pad_key_down(key); if (!down) s_asked_ms = 0;
    pad_unlock(); return down;
}
int cellPad_talk_held(void)      /* the microphone's thread asks: no lock */
{
    const unsigned long long now = pad_now_ms();
    if (now - s_talks_more < 60 && !cellPad_keys_off) return 1;
    if (now - s_talk_seen < 300) for (int p = 0; p < PAD_MAX_HOST_PORTS; p++) if (s_talks[p].talks) return 1;
    if (pad_no_keyboard() || cellPad_keys_off || now - s_asked_ms < 300 || (s_kf <= 0 && !pad_window_in_front())) return 0;
    const int how = cellPad_driving_hook ? cellPad_driving_hook() : 0;
    for (int i = 0; i < 4; i++) { const int k = s_talk_key[i], c = s_talk_ctx[i]; if (k > 0 && k < 256 && (!c || c == (how ? PADK_DRIVE : PADK_MENU) || (c == PADK_FLY && (how & PAD_DRIVE_FLIES))) && (s_kf > 0 ? s_kf_down[k] : GetAsyncKeyState(k) & 0x8000)) return 1; }
    return 0;
}
#else
int cellPad_key_pressed(int start) { (void)start; return 0; }
int cellPad_key_held(int key) { (void)key; return 0; }
int cellPad_pad_pressed(int start) { (void)start; return 0; }
int cellPad_pad_held(void) { return 0; }
int cellPad_talk_held(void) { return 0; }
#endif

void cellPad_poll(void)
{
    if (s_pad_initialized) {
        pad_poll_backend();
    }
}

/* HLE args are GUEST effective addresses; guest structs are BIG-ENDIAN. The
 * vm_write helpers from ppu_memory.h translate + byte-swap. (cellPad was
 * written for host pointers and was never actually invoked until its NIDs
 * were fixed.) These used to be redeclared here with a 64-bit address
 * parameter, which conflicts with the header now that it is included. */

/* The buttons of pad 0 right now, as one mask (digital1 | digital2 << 8: CROSS 0x4000, CIRCLE
 * 0x2000), read from the host devices directly -- for the system dialogs, which take the pad
 * while they are up (the title may not poll it then). A press waiting in PAD_FILE counts too
 * and is taken from the file, as cellPadGetData would take it. */
u32 cellpad_host_buttons(void)
{
    pad_poll_backend();
    u32 m = s_host_state[0].buttons; if (s_stands > 0) m |= s_host_state[s_stands].buttons;
    static int s_pf = -1; static char pf_path[512];
    if (s_pf < 0) { const char* e = getenv("PAD_FILE"); s_pf = (e && *e) ? 1 : 0;
                    if (s_pf) { strncpy(pf_path, e, sizeof pf_path - 1); pf_path[sizeof pf_path - 1] = 0; } }
    if (s_pf) {
        FILE* f = fopen(pf_path, "rb");
        if (f) {
            char buf[64]; buf[0] = 0;
            const int got = fgets(buf, sizeof buf, f) != NULL;
            fclose(f);
            const unsigned fm = got ? (unsigned)strtoul(buf, 0, 0) : 0u;
            if (fm) { m |= fm; FILE* w = fopen(pf_path, "wb"); if (w) fclose(w); }
        }
    }
    return m;
}

volatile int cellPad_keys_off;      /* 1: the keyboard is typing, it is no controller for now */
static cellPad_ui_hook_fn s_pad_ui_hook;
void cellPad_set_ui_hook(cellPad_ui_hook_fn fn) { s_pad_ui_hook = fn; }
static cellPad_watch_hook_fn s_pad_watch_hook;
void cellPad_set_watch_hook(cellPad_watch_hook_fn fn) { s_pad_watch_hook = fn; }

/* The controller of this port is one that cannot be flicked. */
static int pad_without_motion(u32 port)
{
#if PAD_BACKEND_XINPUT
    if (s_port_motion[port]) return 0;
#endif
    return s_host_state[port].connected && !(port == 0 && s_keyboard_plays);
}

s32 cellPadGetData(u32 port_no, CellPadData* data_guest)
{
    { static int _once = 0;
      if (!_once++) printf("[cellPad] GetData polling begins (port %u)\n", port_no); }
    if (!s_pad_initialized)
        return CELL_PAD_ERROR_NOT_OPENED;

    /* libio (FW 4.93) cellPadGetData: port_no > 126 (unsigned) or data == NULL
     * is INVALID_PARAMETER; a port whose connection byte is not set is
     * NO_DEVICE. libio has no comparison with max_connect, the byte is simply
     * never set for a port the connect handler refused, and a port at or past
     * max_connect is such a port. RPCS3 cellPad.cpp agrees. */
    if (port_no >= CELL_MAX_PADS || !data_guest)
        return CELL_PAD_ERROR_INVALID_PARAMETER;
    if (port_no >= s_max_connect)
        return CELL_PAD_ERROR_NO_DEVICE;

    /* Build in a local host struct, then copy to guest memory big-endian. */
    CellPadData _d; CellPadData* data = &_d;
    memset(data, 0, sizeof(CellPadData));

    /* Poll fresh state */
    pad_poll_backend();

    /* YDKJ_INJECT_PAD: the game's wait loop polls the pad (cellPadSetActDirect /
     * GetData) -- if it's parked on a "press button" prompt after loading, no
     * host input means it waits forever. Inject a real button PULSE (CROSS+START+
     * CIRCLE) so it advances. Legit input simulation, not forged pixels. */
    /* NOTE: cache getenv() -- this runs on every poll from multiple threads, and the
     * uncached version crashed deterministically (varying fault address = race). Every
     * other probe in this tree uses the cached `static int x=-1` pattern; match it. */
    static int  s_inj   = -1;
    static u16  s_btn   = 0x0008u;   /* default START */
    static long s_delay = 3000;
    if (s_inj < 0) {
        s_inj = getenv("YDKJ_INJECT_PAD") ? 1 : 0;
        const char* be = getenv("YDKJ_PAD_BTN");   if (be) s_btn   = (u16)strtoul(be,0,0);
        const char* de = getenv("YDKJ_PAD_DELAY"); if (de) s_delay = strtol(de,0,0);
    }
    /* Gate on WALL-CLOCK, not poll count: the game polls the pad hundreds of thousands
     * of times inside an early wait loop, so any count-based delay fires during init
     * (crash: guest ctr=0x0005F8A0 r3=0 -- button handler on an unconstructed object).
     * YDKJ_PAD_DELAY is now SECONDS to wait before the first injected press. */
    if (s_inj && port_no < PAD_MAX_HOST_PORTS) {
        static long _pc = 0; _pc++;
        /* Cheap counter gate FIRST: clock() is a slow call and this poll loop is hammered
         * by the guest from multiple threads; sampling it every poll perturbs timing. Only
         * consult the clock once every 256 polls, and never after arming. */
        static int     s_armed = 0;
        static clock_t s_t0    = 0;
        if (!s_armed) {
            if ((_pc & 0xFF) == 0) {
                if (!s_t0) s_t0 = clock();
                else if ((double)(clock() - s_t0) / (double)CLOCKS_PER_SEC >= (double)s_delay) s_armed = 1;
            }
            goto skip_inject;
        }
        u16 btn = s_btn; long delay = 0;
        /* Delay past init, then a single clean pulse every ~180 calls (press 15, release 165). */
        if (_pc > delay) {
            long ph = (_pc - delay) % 180;
            if (ph < 15) s_host_state[port_no].buttons |= btn;
            else         s_host_state[port_no].buttons &= ~btn;
            s_host_state[port_no].connected = 1;
        }
    }
skip_inject: ;

    if (port_no >= PAD_MAX_HOST_PORTS || (!s_host_state[port_no].connected && port_no != 0)) {
        goto emit;   /* data stays zeroed -> len=0 */
    }
    /* port 0 is always a valid (virtual) pad; s_host_state[0] is neutral if no
     * physical device, which yields no-buttons-pressed data below. */

    {
    PadHostState* hs = &s_host_state[port_no];
    u32 setting = s_port_setting[port_no];

    /* Determine data length based on port settings */
    s32 len = CELL_PAD_LEN_CHANGE_DEFAULT;
    if (setting & CELL_PAD_SETTING_SENSOR_ON)
        len = CELL_PAD_LEN_CHANGE_SENSOR_ON;
    else if (setting & CELL_PAD_SETTING_PRESS_ON)
        len = CELL_PAD_LEN_CHANGE_PRESS_ON;

    data->len = len;
    /* Finalize this call's packet freshness before any injected hold budget
     * advances. len=0 drain reads still build the ordinary payload, but do
     * not consume a PAD_FILE report. See the emission contract below. */
    {
        static int always = -1;
        if (always < 0) always = getenv("PAD_ALWAYS_CHANGE") ? 1 : 0;
        if (!always && port_no < PAD_MAX_HOST_PORTS && data->len) {
            if (!s_data_fresh[port_no]) data->len = 0;   /* nothing new: end the drain */
            else                        s_data_fresh[port_no] = 0;
        }
    }
    /* button[0] is reserved and 0 on hardware; button[1] carries the pad mode
     * in its high nibble (0x7) and len/2 in its low one. GH3 drops any packet
     * whose button[0] is non-zero -- with len (8) there, every press was
     * received and thrown away, and "Press any button" never advanced. */
    data->button[0] = 0;
    data->button[1] = (u16)(0x70 | ((len / 2) & 0xF));

    /* Digital buttons. hs->buttons packs both halves into one 16-bit mask
     * (SELECT=bit0..LEFT=bit7 = DIGITAL1; L2=bit8..SQUARE=bit15 = DIGITAL2).
     * Split correctly — writing the whole value into DIGITAL1 with DIGITAL2=0
     * left every face button (cross/circle/triangle/square, L1/L2/R1/R2) dead.
     * (via sagemono, PR #42) */
    data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] = (u16)(hs->buttons & 0xFF);
    data->button[CELL_PAD_BTN_OFFSET_DIGITAL2] = (u16)((hs->buttons >> 8) & 0xFF);

    data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] |= pad_bye_start_button(port_no, data->len > 0);

    /* PAD_AUTOPRESS: headless bring-up input -- pulse CROSS then START every few
     * seconds of polling so boot screens that wait for input advance without a
     * human at the pad. Env-gated test scaffolding, off by default. */
    { static int s_ap = -1; static unsigned s_apn = 0;
      if (s_ap < 0) s_ap = getenv("PAD_AUTOPRESS") ? 1 : 0;
      if (s_ap && port_no == 0) {
          unsigned ph = s_apn++ % 240;
          if (ph < 12)
              data->button[CELL_PAD_BTN_OFFSET_DIGITAL2] |= 0x40;   /* CROSS */
          else if (ph >= 120 && ph < 132)
              data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] |= 0x08;   /* START */
      } }

    /* PAD_SCRIPT="<sec>:<mask>,<sec>:<mask>,..." -- press a NAMED button at a
     * given wall-clock second (or flip, under PAD_CLOCK=flips), each held ~250 ms. PAD_AUTOPRESS only pulses
     * CROSS and START, which is enough to clear a "press start" screen but not
     * to navigate a menu: You Don't Know Jack needs DOWN to move off its name
     * field before CROSS means anything. Masks are CELL_PAD_CTRL_* packed as
     * (DIGITAL2 << 8) | DIGITAL1: START 0x0008, UP 0x0010, DOWN 0x0040,
     * LEFT 0x0080, RIGHT 0x0020, CROSS 0x4000, CIRCLE 0x2000, TRIANGLE 0x1000.
     * Legit input simulation on the same footing as PAD_AUTOPRESS/PAD_STICK. */
    { static int s_sc = -1;
      static struct { double t; unsigned mask; } ev[256]; static int n_ev = 0;
      static unsigned long long t0 = 0;   /* not ULONGLONG: this builds on POSIX too */
      if (s_sc < 0) {
          s_sc = 0;
          const char* e = getenv("PAD_SCRIPT");
          if (e && *e) {
              s_sc = 1; t0 = GetTickCount64();
              const char* p = e;
              while (*p && n_ev < 256) {
                  double t = strtod(p, (char**)&p);
                  if (*p == ':') p++;
                  unsigned m = (unsigned)strtoul(p, (char**)&p, 0);
                  ev[n_ev].t = t; ev[n_ev].mask = m; n_ev++;
                  while (*p == ',' || *p == ' ') p++;
              }
              printf("[cellPad] PAD_SCRIPT: %d event(s)%s\n", n_ev,
                     *p ? " -- TRUNCATED at 256, the rest are ignored" : "");
          }
      }
      if (s_sc && port_no == 0) {
          double now = pad_clock(t0);
          /* Latch, do not window. A fixed time window is missed whenever the
           * title stops polling the pad for longer than the window (it does
           * exactly that on a loading screen), so the press silently never
           * happens. Fire on the first poll at or after the event time and
           * hold it for a fixed number of polls, which is what a real press
           * looks like regardless of poll rate. */
          static int fired[256], held[256];
          for (int i = 0; i < n_ev; i++) {
              if (!fired[i] && now >= ev[i].t) { fired[i] = 1; held[i] = 40; }
              if (held[i] > 0) {
                  held[i]--;
                  data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] |= (u16)(ev[i].mask & 0xFF);
                  data->button[CELL_PAD_BTN_OFFSET_DIGITAL2] |= (u16)((ev[i].mask >> 8) & 0xFF);
                  static int said[256];
                  if (!said[i]) { said[i] = 1;
                      printf("[cellPad] PAD_SCRIPT t=%.1fs press 0x%04X\n", ev[i].t, ev[i].mask); }
              }
          }
      } }

    const u32 first = s_stands > 0 ? (u32)s_stands : 0;      /* where what is player 1's goes now */
    { const unsigned press = port_no == first ? cellPad_press : 0;      /* a click of the pointer in the title's own menus */
      data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] |= (u16)(press & 0xFF); data->button[CELL_PAD_BTN_OFFSET_DIGITAL2] |= (u16)(press >> 8 & 0xFF); }
    /* PAD_FILE=<path> -- closed-loop input. Each poll, if the file holds a
     * button mask (same encoding as PAD_SCRIPT), press it for a fixed number
     * of positive guest reports and empty the file on admission. A driver
     * outside the process can look at the log or a frame dump, decide which
     * screen the title is on, and
     * write the next button -- which a fixed time schedule cannot do, because
     * a menu system with several screens wanders when driven blind.
     *
     *   echo 0x0008 > pad.txt    # START
     *   echo 0x4000 > pad.txt    # CROSS
     *   echo 0x0040 4 > pad.txt  # DOWN for 4 reports (menus auto-repeat a
     *                            # long hold; the default is 40)
     */
    { static int s_pf = -1; static char pf_path[512];
      static unsigned held_mask = 0; static int held_n = 0;
      if (s_pf < 0) { const char* e = getenv("PAD_FILE");
                      s_pf = (e && *e) ? 1 : 0;
                      if (s_pf) { strncpy(pf_path, e, sizeof pf_path - 1); pf_path[sizeof pf_path - 1] = 0; } }
      if (s_pf && port_no == first) {
          if (held_n <= 0) {
              FILE* f = fopen(pf_path, "rb");
              if (f) {
                  char buf[64]; buf[0] = 0;
                  if (fgets(buf, sizeof buf, f)) {
                      char* rest;
                      unsigned m = (unsigned)strtoul(buf, &rest, 0);
                      int n = (int)strtol(rest, 0, 0);
                      if (m) { held_mask = m; held_n = n > 0 ? n : 40;
                               printf("[cellPad] PAD_FILE press 0x%04X\n", m); fflush(stdout); }
                  }
                  fclose(f);
                  if (held_n > 0) { FILE* w = fopen(pf_path, "wb"); if (w) fclose(w); }
              }
          }
          if (held_n > 0) {
              if (data->len > 0) held_n--;
              data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] |= (u16)(held_mask & 0xFF);
              data->button[CELL_PAD_BTN_OFFSET_DIGITAL2] |= (u16)((held_mask >> 8) & 0xFF); }
          s_pf_cur_mask = held_n > 0 ? held_mask : 0u;
      }
      /* PAD_FAKE_MIRROR=1: the fake ports (PAD_FAKE_PORTS) press what PAD_FILE presses on port 0, so a
       * scripted test can get a second player through vehicle select and drive it (split-screen). */
      { static int mir = -1; if (mir < 0) mir = getenv("PAD_FAKE_MIRROR") ? 1 : 0;
        if (s_pf && mir && port_no > 0 && (int)port_no < pad_fake_ports() && s_pf_cur_mask) {
            data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] |= (u16)(s_pf_cur_mask & 0xFF);
            data->button[CELL_PAD_BTN_OFFSET_DIGITAL2] |= (u16)((s_pf_cur_mask >> 8) & 0xFF); } } }

    /* Analog sticks */
    /* PAD_STICK="lx,ly,rx,ry" (0-255, 128 = centred): hold the analog sticks at
     * fixed positions. Rubber Ducky drives its camera from the sticks and never
     * moves on its own, so with no host pad the view is frozen wherever it
     * started -- which can leave the subject of the demo off-screen or too far
     * away to make out. Legit input simulation, same footing as YDKJ_INJECT_PAD. */
    { static int s_st = -1;
      static unsigned char s_v[4] = {128,128,128,128};
      /* Optional 5th/6th fields: the seconds the hold starts and ends, so the menus
       * before gameplay are not driven by it (PAD_STICK="128,0,128,128,300,320"). */
      static double s_from = 0, s_until = 1e30; static unsigned long long s_t0 = 0;
      if (!s_t0) s_t0 = GetTickCount64();
      if (s_st < 0) { const char* e = getenv("PAD_STICK");
        s_st = e ? 1 : 0;
        if (e) { int a=128,b=128,c=128,d=128;
                 sscanf(e, "%d,%d,%d,%d,%lf,%lf", &a,&b,&c,&d,&s_from,&s_until);
                 s_v[0]=(unsigned char)a; s_v[1]=(unsigned char)b;
                 s_v[2]=(unsigned char)c; s_v[3]=(unsigned char)d; } }
      if (s_st && pad_clock(s_t0) >= s_from && pad_clock(s_t0) < s_until) { hs->analog_lx = s_v[0]; hs->analog_ly = s_v[1];
                  hs->analog_rx = s_v[2]; hs->analog_ry = s_v[3];
                  hs->connected = 1; }
      /* PAD_SWEEP=<seconds per step>: walk the sticks through a fixed set of
       * deflections instead of holding one. Guessing a single stick position and
       * re-running costs ~5 minutes a try; a sweep answers "can input move the
       * camera anywhere useful" in one run, and the frame dumps say which step
       * paid off. Steps: centre, each left-stick direction, then each right. */
      { static int sw = -1; static clock_t t0 = 0;
        if (sw < 0) { const char* e = getenv("PAD_SWEEP");
                      sw = e ? atoi(e) : 0; if (sw < 0) sw = 0; }
        if (sw) {
            static const unsigned char steps[9][4] = {
                {128,128,128,128},
                {128,  0,128,128}, {128,255,128,128},
                {  0,128,128,128}, {255,128,128,128},
                {128,128,128,  0}, {128,128,128,255},
                {128,128,  0,128}, {128,128,255,128},
            };
            if (!t0) t0 = clock();
            long el = (long)((double)(clock() - t0) / (double)CLOCKS_PER_SEC);
            int k = (int)((el / (sw > 0 ? sw : 1)) % 9);
            hs->analog_lx = steps[k][0]; hs->analog_ly = steps[k][1];
            hs->analog_rx = steps[k][2]; hs->analog_ry = steps[k][3];
            hs->connected = 1;
            { static int lastk = -1;
              if (k != lastk) { lastk = k;
                fprintf(stderr, "[PADSWEEP] step %d: l=(%u,%u) r=(%u,%u)%c", k,
                        steps[k][0], steps[k][1], steps[k][2], steps[k][3], 10); } }
        } } }
    data->button[CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_X] = hs->analog_rx;
    data->button[CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_Y] = hs->analog_ry;
    data->button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X]  = hs->analog_lx;
    data->button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y]  = hs->analog_ly;
    /* PAD_FILE: bits 16-23 of the mask are the sticks, all the way (LS_UP LS_DOWN LS_LEFT LS_RIGHT RS_UP ...). */
    const unsigned tilt = port_no == 0 ? s_pf_cur_mask >> 16 & 0xFFu : 0u;
    for (int k = 0; k < 8; k++) if (tilt & (1u << k)) {
        static const u8 axis[4] = { CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y, CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X, CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_Y, CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_X };
        data->button[axis[k >> 1]] = (k & 1) ? 255 : 0; }
    if (data->len > 0) {
        int stick = tilt || pad_without_motion(port_no); for (int k = 0; k < s_pcfg.nmore; k++) if (s_pcfg.more[k].ctx == PADK_DRIVE && (s_pcfg.more[k].a == PADI_WAYS || (s_pcfg.more[k].how == PADH_WITH && s_pcfg.more[k].b == PADI_WAYS))) stick = 0;      /* he has given that push another job */
        if (pad_dash_stick(port_no, stick ? (u8)data->button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X] : 128, stick ? (u8)data->button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y] : 128, pad_now_ms()))
            pad_dash_start(port_no); }

    /* Pressure-sensitive buttons (only meaningful if PRESS_ON) */
    if (setting & CELL_PAD_SETTING_PRESS_ON) {
        data->button[CELL_PAD_BTN_OFFSET_PRESS_RIGHT]    = hs->press_right;
        data->button[CELL_PAD_BTN_OFFSET_PRESS_LEFT]     = hs->press_left;
        data->button[CELL_PAD_BTN_OFFSET_PRESS_UP]       = hs->press_up;
        data->button[CELL_PAD_BTN_OFFSET_PRESS_DOWN]     = hs->press_down;
        data->button[CELL_PAD_BTN_OFFSET_PRESS_TRIANGLE] = hs->press_triangle;
        data->button[CELL_PAD_BTN_OFFSET_PRESS_CIRCLE]   = hs->press_circle;
        data->button[CELL_PAD_BTN_OFFSET_PRESS_CROSS]    = hs->press_cross;
        data->button[CELL_PAD_BTN_OFFSET_PRESS_SQUARE]   = hs->press_square;
        data->button[CELL_PAD_BTN_OFFSET_PRESS_L1]       = hs->press_l1;
        data->button[CELL_PAD_BTN_OFFSET_PRESS_R1]       = hs->press_r1;
        data->button[CELL_PAD_BTN_OFFSET_PRESS_L2]       = hs->trigger_l2;
        data->button[CELL_PAD_BTN_OFFSET_PRESS_R2]       = hs->trigger_r2;
        /* A button whose digital bit is set reads full pressure. Injected
         * input (PAD_FILE/PAD_SCRIPT/PAD_AUTOPRESS, keyboard) only sets the
         * digital bits, and the host values above zeroed any pressure it had
         * written -- so a title keying its menus off the pressure words (GH3,
         * Tornado Outbreak's title screen) never saw the press. */
        static const struct { u8 word; u8 bit; u8 off; } pm[] = {
            { CELL_PAD_BTN_OFFSET_DIGITAL1, 0x20, CELL_PAD_BTN_OFFSET_PRESS_RIGHT },
            { CELL_PAD_BTN_OFFSET_DIGITAL1, 0x80, CELL_PAD_BTN_OFFSET_PRESS_LEFT },
            { CELL_PAD_BTN_OFFSET_DIGITAL1, 0x10, CELL_PAD_BTN_OFFSET_PRESS_UP },
            { CELL_PAD_BTN_OFFSET_DIGITAL1, 0x40, CELL_PAD_BTN_OFFSET_PRESS_DOWN },
            { CELL_PAD_BTN_OFFSET_DIGITAL2, 0x10, CELL_PAD_BTN_OFFSET_PRESS_TRIANGLE },
            { CELL_PAD_BTN_OFFSET_DIGITAL2, 0x20, CELL_PAD_BTN_OFFSET_PRESS_CIRCLE },
            { CELL_PAD_BTN_OFFSET_DIGITAL2, 0x40, CELL_PAD_BTN_OFFSET_PRESS_CROSS },
            { CELL_PAD_BTN_OFFSET_DIGITAL2, 0x80, CELL_PAD_BTN_OFFSET_PRESS_SQUARE },
            { CELL_PAD_BTN_OFFSET_DIGITAL2, 0x04, CELL_PAD_BTN_OFFSET_PRESS_L1 },
            { CELL_PAD_BTN_OFFSET_DIGITAL2, 0x08, CELL_PAD_BTN_OFFSET_PRESS_R1 },
            { CELL_PAD_BTN_OFFSET_DIGITAL2, 0x01, CELL_PAD_BTN_OFFSET_PRESS_L2 },
            { CELL_PAD_BTN_OFFSET_DIGITAL2, 0x02, CELL_PAD_BTN_OFFSET_PRESS_R2 } };
        for (unsigned k = 0; k < sizeof pm / sizeof pm[0]; k++)
            if ((data->button[pm[k].word] & pm[k].bit) && data->button[pm[k].off] < 255)
                data->button[pm[k].off] = 255;
    }

    /* Sensor data (only meaningful if SENSOR_ON) */
    if (setting & CELL_PAD_SETTING_SENSOR_ON) {
        /* Default sensor values: accelerometer at rest (512 = 1g center) */
        data->button[CELL_PAD_BTN_OFFSET_SENSOR_X] = 512;
        data->button[CELL_PAD_BTN_OFFSET_SENSOR_Y] = 399; /* gravity */
        data->button[CELL_PAD_BTN_OFFSET_SENSOR_Z] = pad_dash_z(port_no, data->len > 0);
        data->button[CELL_PAD_BTN_OFFSET_SENSOR_G] = 512;
    }
    /* A page of the program's own (the title's PC options) takes the pad: it sees every report, the title an idle pad. */
    const int ui = s_pad_ui_hook && data->len > 0 ?
        s_pad_ui_hook(port_no, (u16)(data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] | (data->button[CELL_PAD_BTN_OFFSET_DIGITAL2] << 8)),
                      (u8)data->button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X], (u8)data->button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y]) : 0;
    if (ui & CELL_PAD_UI_BUTTONS) {
        data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] = ui & 0xFF;
        static const u8 arrow[4] = { CELL_PAD_BTN_OFFSET_PRESS_UP, CELL_PAD_BTN_OFFSET_PRESS_RIGHT, CELL_PAD_BTN_OFFSET_PRESS_DOWN, CELL_PAD_BTN_OFFSET_PRESS_LEFT };
        for (int k = 0; k < 4; k++) if (!(ui & (0x10 << k))) data->button[arrow[k]] = 0; }
    u8 sticks6[6] = { (u8)data->button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X], (u8)data->button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y], (u8)data->button[CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_X], (u8)data->button[CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_Y],
                   (u8)(data->button[CELL_PAD_BTN_OFFSET_PRESS_L2] ? data->button[CELL_PAD_BTN_OFFSET_PRESS_L2] : hs->trigger_l2), (u8)(data->button[CELL_PAD_BTN_OFFSET_PRESS_R2] ? data->button[CELL_PAD_BTN_OFFSET_PRESS_R2] : hs->trigger_r2) };
    u16 pressed = (u16)(data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] | (data->button[CELL_PAD_BTN_OFFSET_DIGITAL2] << 8)); if (port_no || !s_keyboard_plays) pressed = pad_watch_buttons(pressed, &sticks6[4], &sticks6[5], hs->watch);      /* the keys are his own already */
    const int watches = !ui && s_pad_watch_hook && data->len > 0 && s_pad_watch_hook(port_no, pressed, sticks6);
    if (watches || (ui && !(ui & CELL_PAD_UI_BUTTONS))) {
        const u16 start = watches ? data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] & CELL_PAD_CTRL_START : 0;
        for (int k = CELL_PAD_BTN_OFFSET_DIGITAL1; k < CELL_PAD_BTN_OFFSET_SENSOR_X; k++) data->button[k] = 0;
        data->button[CELL_PAD_BTN_OFFSET_DIGITAL1] = start;
        data->button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X] = data->button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y] = 128;
        data->button[CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_X] = data->button[CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_Y] = 128;
    } else if (!ui && cellPad_left_stick_hook) {
        u8 x = sticks6[0], y = sticks6[1]; cellPad_left_stick_hook(port_no, &x, &y);
        data->button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X] = x; data->button[CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y] = y;
    }
    }  /* end connected block */

emit:
    /* A non-zero len means "here is a CHANGE packet" -- the constant is literally
     * named CELL_PAD_LEN_CHANGE_DEFAULT. Hardware reports len = 0 once the port
     * has nothing new, and titles DRAIN on that: The Simpsons Arcade Game's
     * input stage is
     *
     *     while (cellPadGetData(port, &d) == CELL_OK && d.len > 0) { ... }
     *
     * (func_0013CFA8, loop 0x13D648 -> 0x13D040). Reporting a change on every
     * call made that loop infinite: the main thread pegged one core inside
     * libpad and the title never got past its first rendered screen.
     *
     * Freshness was finalized before input injection above. Hand out one
     * packet per host report and report len = 0 for any read
     * after that until the next one arrives (pad_poll_backend sets the flag when
     * it actually re-polls, every PAD_POLL_INTERVAL_MS). That is what the
     * hardware does: a pad streams reports at a fixed rate whether or not
     * anything changed, and libpad buffers them.
     *
     * Reporting only on CHANGE instead is wrong and was tried: a HELD button
     * produces exactly one packet, so a title that reads button[] only when
     * len > 0 sees the press for a single frame and then sees nothing. In this
     * game that came out as jump being the only control that seemed to work and
     * attack firing once.
     *
     * PAD_ALWAYS_CHANGE=1 restores the old always-a-packet behaviour. */
    {
        unsigned int ea = (unsigned int)(uintptr_t)data_guest;
        vm_write32((unsigned long long)ea + 0, (unsigned int)data->len);   /* len (s32) */
        for (int _i = 0; _i < CELL_PAD_MAX_CODES; _i++)                    /* button[] u16 */
            vm_write16((unsigned long long)ea + 4 + (unsigned int)_i * 2, data->button[_i]);
    }
    return CELL_OK;
}

/* cellPadGetInfo (v1 API, NID 0x3AAAD464) — used by PSL1GHT's ioPadGetInfo.
 * Layout (RPCS3 cellPad.h CellPadInfo, all big-endian):
 *   +0x00 u32 max_connect        +0x04 u32 now_connect   +0x08 u32 system_info
 *   +0x0C u16 vendor_id[127]     +0x10A u16 product_id[127] +0x208 u8 status[127]
 *   (CELL_MAX_PADS / PSL1GHT MAX_PADS = 127 -- NOT 7; see below)
 * Leaving this unimplemented let the guest read stack garbage as pad state and
 * run off into the weeds before ever reaching gcm init. */
s32 cellPadGetInfo(CellPadInfo2* info)
{
    uint32_t gaddr = (uint32_t)(uintptr_t)info;
    if (!s_pad_initialized)
        return CELL_PAD_ERROR_NOT_OPENED;
    if (!gaddr)
        return CELL_PAD_ERROR_INVALID_PARAMETER;

    pad_poll_backend();

    /* Present a virtual pad on port 0 when nothing physical is attached, the
     * same as cellPadGetInfo2 does.
     *
     * The two entry points disagreed: GetInfo2 carried the fallback and GetInfo
     * did not, so which one a title imports decided whether it believed a
     * controller existed. The Orange Box's chooser imports GetInfo (v1) and
     * never GetInfo2, so it saw zero pads, opened "SIXAXIS wireless controller
     * not detected", took the auto-OK, and opened it again -- forever, before
     * it ever finished booting. Both entry points describe the same hardware
     * and have to answer the same way. */
    u32 connected = 0;
    for (u32 i = 0; i < s_max_connect && i < PAD_MAX_HOST_PORTS; i++)
        if (s_host_state[i].connected || i == 0) connected++;

    vm_write32(gaddr + 0x00, s_max_connect);
    vm_write32(gaddr + 0x04, connected);
    vm_write32(gaddr + 0x08, 0);                       /* system_info */
    /* CellPadInfo (v1) sizes its arrays by CELL_MAX_PADS = 127, not by the 7
     * ports: vendor_id[127] @0x0C, product_id[127] @0x10A, status[127] @0x208.
     * Packed for 7 ports, status landed at 0x28 and GH3 -- which reads
     * info+0x208+port -- saw port 0 disconnected and never polled the pad. */
    for (u32 i = 0; i < CELL_PAD_MAX_PORT_NUM; i++) {
        int on = (i < s_max_connect && i < PAD_MAX_HOST_PORTS &&
                  (s_host_state[i].connected || i == 0));
        vm_write16(gaddr + 0x00C + i * 2, on ? 0x054C : 0);   /* vendor: Sony  */
        vm_write16(gaddr + 0x10A + i * 2, on ? 0x0268 : 0);   /* product: DS3  */
        vm_write8(gaddr + 0x208 + i, (u8)((on ? CELL_PAD_STATUS_CONNECTED : 0) | pad_status_take(i)));
    }
    return CELL_OK;
}

s32 cellPadGetInfo2(CellPadInfo2* info_guest)
{
    if (!s_pad_initialized)
        return CELL_PAD_ERROR_NOT_OPENED;

    if (!info_guest)
        return CELL_PAD_ERROR_INVALID_PARAMETER;

    /* Poll to get latest connection state */
    pad_poll_backend();

    /* Build in a local host struct, then copy to guest memory big-endian. */
    CellPadInfo2 _in; CellPadInfo2* info = &_in;
    memset(info, 0, sizeof(CellPadInfo2));
    info->max_connect = s_max_connect;

    u32 connected = 0;
    for (u32 i = 0; i < s_max_connect && i < PAD_MAX_HOST_PORTS; i++) {
        /* Always present a virtual pad on port 0 (standard emulator behavior) so
         * boot flows that block until a controller is connected can proceed even
         * with no physical device attached. */
        if (s_host_state[i].connected || i == 0) {
            info->port_status[i]       = CELL_PAD_STATUS_CONNECTED | pad_status_take(i);
            info->port_setting[i]      = s_port_setting[i];
            info->device_capability[i] = CELL_PAD_CAPABILITY_PS3_CONFORMITY
                                       | CELL_PAD_CAPABILITY_PRESS_MODE
                                       | CELL_PAD_CAPABILITY_SENSOR_MODE
                                       | CELL_PAD_CAPABILITY_HP_ANALOG_STICK
                                       | CELL_PAD_CAPABILITY_ACTUATOR;
            info->device_type[i]       = CELL_PAD_DEV_TYPE_STANDARD;
            connected++;
        } else {
            info->port_status[i] = CELL_PAD_STATUS_DISCONNECTED | pad_status_take(i);
        }
    }
    info->now_connect = connected;

    /* copy to guest big-endian (CellPadInfo2 is all u32 fields) */
    {
        unsigned int ea = (unsigned int)(uintptr_t)info_guest;
        for (unsigned int _o = 0; _o < sizeof(CellPadInfo2); _o += 4)
            vm_write32((unsigned long long)ea + _o, *(u32*)((char*)info + _o));
    }
    return CELL_OK;
}

/* cellPadPeriphGetInfo -- the peripheral-class view of the pad ports (NID
 * 0x4CC9B68D). LBP polls this during boot; leaving it unresolved returned
 * CELL_OK with the caller's CellPadPeriphInfo left as uninitialised stack
 * garbage, so the game read junk port_status/pclass_type for all 7 ports.
 *
 * Layout (SDK cell/pad/pad_codes.h) -- all u32, so the whole struct marshals
 * big-endian in one sweep like cellPadGetInfo2:
 *   max_connect, now_connect, system_info,
 *   port_status[7], port_setting[7], device_capability[7],
 *   device_type[7], pclass_type[7], pclass_profile[7]
 * We report a standard DUALSHOCK-class pad (pclass_type STANDARD = 0, no
 * profile bits) mirroring the ports cellPadGetInfo2 already reports. */
s32 cellPadPeriphGetInfo(CellPadPeriphInfo* info_guest)
{
    if (!s_pad_initialized)
        return CELL_PAD_ERROR_NOT_OPENED;
    if (!info_guest)
        return CELL_PAD_ERROR_INVALID_PARAMETER;

    pad_poll_backend();

    CellPadPeriphInfo _in; CellPadPeriphInfo* info = &_in;
    memset(info, 0, sizeof(CellPadPeriphInfo));
    info->max_connect = s_max_connect;
    info->system_info = 0;

    u32 connected = 0;
    for (u32 i = 0; i < s_max_connect && i < CELL_PAD_MAX_PORT_NUM; i++) {
        /* Same virtual-pad-on-port-0 rule as cellPadGetInfo2, so both views of
         * the ports agree (a game that cross-checks them must see one truth). */
        if ((i < PAD_MAX_HOST_PORTS && s_host_state[i].connected) || i == 0) {
            info->port_status[i]       = CELL_PAD_STATUS_CONNECTED | pad_status_take(i);
            info->port_setting[i]      = s_port_setting[i];
            info->device_capability[i] = CELL_PAD_CAPABILITY_PS3_CONFORMITY
                                       | CELL_PAD_CAPABILITY_PRESS_MODE
                                       | CELL_PAD_CAPABILITY_SENSOR_MODE
                                       | CELL_PAD_CAPABILITY_HP_ANALOG_STICK
                                       | CELL_PAD_CAPABILITY_ACTUATOR;
            info->device_type[i]       = CELL_PAD_DEV_TYPE_STANDARD;
            info->pclass_type[i]       = CELL_PAD_PCLASS_TYPE_STANDARD;
            info->pclass_profile[i]    = 0;
            connected++;
        } else {
            info->port_status[i] = CELL_PAD_STATUS_DISCONNECTED | pad_status_take(i);
        }
    }
    info->now_connect = connected;

    { unsigned int ea = (unsigned int)(uintptr_t)info_guest;
      for (unsigned int _o = 0; _o < sizeof(CellPadPeriphInfo); _o += 4)
          vm_write32((unsigned long long)ea + _o, *(u32*)((char*)info + _o)); }

    { static int _n = 0;
      if (PS3_LOG_FIRST(_n, 2))
          printf("[cellPad] PeriphGetInfo(max=%u now=%u) -> STANDARD class\n",
                 info->max_connect, connected); }
    return CELL_OK;
}

s32 cellPadSetPortSetting(u32 port_no, u32 port_setting)
{
    printf("[cellPad] SetPortSetting(port=%u, setting=0x%X)\n",
           port_no, port_setting);

    if (!s_pad_initialized)
        return CELL_PAD_ERROR_NOT_OPENED;

    if (port_no >= CELL_PAD_MAX_PORT_NUM)
        return CELL_PAD_ERROR_INVALID_PARAMETER;

    s_port_setting[port_no] = port_setting;
    return CELL_OK;
}

/* cellPadInfoPressMode (NID 0x0E2DFAAD) / cellPadSetPressMode (NID 0xF83F8182)
 *
 * Press mode makes the digital buttons report an analog 0..255 pressure in the
 * extended part of CellPadData. A DS3 supports it, and the virtual pad reported
 * by cellPadGetInfo/GetInfo2 already advertises CELL_PAD_CAPABILITY_PRESS_MODE,
 * so these have to agree with that claim rather than fall through to the
 * unresolved-NID path.
 *
 * Info returns 1 when the port supports press mode; Set toggles it, recorded in
 * the same s_port_setting word cellPadSetPortSetting uses so a title that reads
 * the setting back sees what it asked for. */
s32 cellPadInfoPressMode(u32 port_no)
{
    if (!s_pad_initialized)
        return CELL_PAD_ERROR_NOT_OPENED;
    if (port_no >= CELL_PAD_MAX_PORT_NUM)
        return CELL_PAD_ERROR_INVALID_PARAMETER;
    return 1;                                  /* supported */
}

s32 cellPadSetPressMode(u32 port_no, u32 mode)
{
    if (!s_pad_initialized)
        return CELL_PAD_ERROR_NOT_OPENED;
    if (port_no >= CELL_PAD_MAX_PORT_NUM)
        return CELL_PAD_ERROR_INVALID_PARAMETER;
    if (mode)
        s_port_setting[port_no] |= CELL_PAD_SETTING_PRESS_ON;
    else
        s_port_setting[port_no] &= ~(u32)CELL_PAD_SETTING_PRESS_ON;
    return CELL_OK;
}

/* cellPadInfoSensorMode (NID 0x78200559) / cellPadSetSensorMode (NID 0xBE5BE3BA)
 *
 * The same pair for the SIXAXIS sensors, which the virtual pad also advertises
 * (CELL_PAD_CAPABILITY_SENSOR_MODE). Unresolved, Info answered 0 -- "no
 * sensors" from a pad whose capability word says otherwise -- and Set never
 * turned the sensor block of CellPadData on. With SENSOR_ON the packet grows to
 * CELL_PAD_LEN_CHANGE_SENSOR_ON and carries the at-rest readings (see
 * cellPadGetData), which is what a DS3 lying still reports. */
s32 cellPadInfoSensorMode(u32 port_no)
{
    if (!s_pad_initialized)
        return CELL_PAD_ERROR_NOT_OPENED;
    if (port_no >= CELL_PAD_MAX_PORT_NUM)
        return CELL_PAD_ERROR_INVALID_PARAMETER;
    return 1;                                  /* supported */
}

s32 cellPadSetSensorMode(u32 port_no, u32 mode)
{
    if (!s_pad_initialized)
        return CELL_PAD_ERROR_NOT_OPENED;
    if (port_no >= CELL_PAD_MAX_PORT_NUM)
        return CELL_PAD_ERROR_INVALID_PARAMETER;
    const u32 was = s_port_setting[port_no] & CELL_PAD_SETTING_SENSOR_ON;
    if (mode)
        s_port_setting[port_no] |= CELL_PAD_SETTING_SENSOR_ON;
    else
        s_port_setting[port_no] &= ~(u32)CELL_PAD_SETTING_SENSOR_ON;
    if (was != (s_port_setting[port_no] & CELL_PAD_SETTING_SENSOR_ON))
        printf("[cellPad] SetSensorMode(port %u) -> %s\n", port_no, mode ? "on" : "off");
    return CELL_OK;
}

s32 cellPadGetCapabilityInfo(u32 port_no, CellPadCapabilityInfo* info)
{
    if (!s_pad_initialized)
        return CELL_PAD_ERROR_NOT_OPENED;

    if (port_no >= CELL_PAD_MAX_PORT_NUM || !info)
        return CELL_PAD_ERROR_INVALID_PARAMETER;

    u32 info_ea = (u32)(uintptr_t)info;
    for (u32 i = 0; i < CELL_PAD_MAX_CODES; i++)
        vm_write32(info_ea + i * 4, 0);

    /* Report standard DualShock 3 capabilities */
    vm_write32(info_ea, CELL_PAD_CAPABILITY_PS3_CONFORMITY
                        | CELL_PAD_CAPABILITY_PRESS_MODE
                        | CELL_PAD_CAPABILITY_SENSOR_MODE
                        | CELL_PAD_CAPABILITY_HP_ANALOG_STICK
                        | CELL_PAD_CAPABILITY_ACTUATOR);

    return CELL_OK;
}

s32 cellPadSetActDirect(u32 port_no, CellPadActParam* param)
{
    if (!s_pad_initialized)
        return CELL_PAD_ERROR_NOT_OPENED;

    if (port_no >= CELL_PAD_MAX_PORT_NUM || !param)
        return CELL_PAD_ERROR_INVALID_PARAMETER;

    param = GUEST_PTR(param, CellPadActParam*);

    if (port_no >= PAD_MAX_HOST_PORTS)
        return CELL_OK;

    u16 lo, hi;
    pad_rumble_levels(param->motor[CELL_PAD_ACTUATOR_PARAM_SMALL],
                      param->motor[CELL_PAD_ACTUATOR_PARAM_LARGE], &lo, &hi);
    s_rumble[port_no].lo = lo;
    s_rumble[port_no].hi = hi;

#if PAD_BACKEND_XINPUT
    /* A controller that lies there while the keyboard plays, or while another window is in front, stands still. */
    if (s_port_dev[port_no]) { const int on = s_front && !(port_no == 0 && s_keyboard_plays); pad_motors(s_port_dev[port_no] - 1, on ? lo : 0, on ? hi : 0); }
#endif

#if PAD_BACKEND_SDL2
    pad_lock();
    pad_sdl_rumble_send((int)port_no);
    pad_unlock();
#endif

    return CELL_OK;
}

/* The end of the program, whichever way it comes; it can come on any thread, and while another one is in the middle of something. */
void cellPad_at_end(void)
{
#if PAD_BACKEND_XINPUT
    if (InterlockedExchange(&s_ended, 1)) return;
    int mine = 0; for (int n = 0; n < 50 && !(mine = TryAcquireSRWLockExclusive(&s_motor_lock)); n++) Sleep(1);
    for (int c = 0; c < PAD_XI_SLOTS; c++) if (s_motor_sent[c] && s_motor_sent[c] != 1) pad_motor_send(c, 1);
    pad_key_helpers(0);
    pad_hid_quiet(100);
    if (mine) ReleaseSRWLockExclusive(&s_motor_lock);
#endif
}

s32 cellPadClearBuf(u32 port_no)
{
    if (!s_pad_initialized)
        return CELL_PAD_ERROR_NOT_OPENED;

    /* libio (FW 4.93) cellPadClearBuf: port_no > 126 -> INVALID_PARAMETER, a
     * port that is not connected -> NO_DEVICE, as for cellPadGetData. */
    if (port_no >= CELL_MAX_PADS)
        return CELL_PAD_ERROR_INVALID_PARAMETER;
    if (port_no >= s_max_connect)
        return CELL_PAD_ERROR_NO_DEVICE;

    /* Nothing to clear in our implementation -- state is polled fresh */
    return CELL_OK;
}
