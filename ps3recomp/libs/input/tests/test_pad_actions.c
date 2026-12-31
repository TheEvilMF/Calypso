// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Everything on any button (input.cfg pad.<button>=<action>): while driving the action, as buttons of the title or as something the program does itself; in menus every button is its usual one. Every action on
 * every button in the title's three layouts, presses, holds across menus, the dash with its gas, L3 to look back, split screen, triggers.
 *
 *   (Windows) clang-cl /nologo -I include -I runtime libs/input/tests/test_pad_actions.c libs/input/pad_hid.c libs/input/pad_ps.c libs/input/pad_sim.c user32.lib /Fe:test_pad_actions.exe && test_pad_actions.exe
 */
#define pad_hid_get    test_hid_get
#define pad_hid_start  test_hid_start
#define pad_hid_rumble test_hid_rumble
#define pad_hid_quiet  test_hid_quiet
#include <windows.h>
static int t_front = 1; static HWND test_window(void) { return (HWND)(intptr_t)(t_front ? 1 : 2); }
static DWORD test_window_pid(HWND w, DWORD* pid) { *pid = w == (HWND)1 ? GetCurrentProcessId() : 4; return 1; }
static unsigned char t_keys[256]; static SHORT WINAPI test_key(int k) { return k >= 0 && k < 256 && t_keys[k] ? (SHORT)0x8000 : 0; }
#define GetForegroundWindow       test_window
#define GetWindowThreadProcessId  test_window_pid
#define GetAsyncKeyState          test_key
#include "../cellPad.c"
#include "../pad_more.c"
#undef pad_hid_get
#undef pad_hid_start
#undef pad_hid_rumble
#undef pad_hid_quiet
uint8_t* vm_base; uint32_t ppu_vm_size; int g_resv_store_active; uint32_t g_ww_lo, g_ww_hi;
void ppu_resv_break_store(uint64_t ea) { (void)ea; }
void ps3_ww_report_inline(uint32_t a, uint64_t v, int w) { (void)a; (void)v; (void)w; }
int spu_coh_is_reserved(uint32_t a) { (void)a; return 0; }
u32 cellGcm_flip_request_count(void) { return 0; }
void spu_coh_notify_write(uint32_t a) { (void)a; }
void spu_lockline_lock(void) {}
void spu_lockline_unlock(void) {}
void ps3_at_leave(void (*f)(void)) { (void)f; }

static XINPUT_GAMEPAD xb; static struct { int on; pad_hid_state s; } ds;
static DWORD WINAPI xi_get(DWORD i, XINPUT_STATE* st) { if (i) return ERROR_DEVICE_NOT_CONNECTED; memset(st, 0, sizeof *st); st->Gamepad = xb; return ERROR_SUCCESS; }
int  test_hid_get(int k, pad_hid_state* o, int* kind) { if (k || !ds.on) return 0; *o = ds.s; *kind = PAD_KIND_DS5; return 1; }
void test_hid_start(void) {}
void test_hid_rumble(int k, u16 l, u16 r) { (void)k; (void)l; (void)r; }
void test_hid_quiet(u32 ms) { (void)ms; }
static int drives[4]; static int a_drive(void) { return drives[0]; } static int port_drives(u32 p) { return drives[p]; }

enum { EA = 0x10000, X = CELL_PAD_CTRL_CROSS, O = CELL_PAD_CTRL_CIRCLE, SQ = CELL_PAD_CTRL_SQUARE, TRI = CELL_PAD_CTRL_TRIANGLE, U = CELL_PAD_CTRL_UP, D = CELL_PAD_CTRL_DOWN, L = CELL_PAD_CTRL_LEFT, R = CELL_PAD_CTRL_RIGHT,
       L1 = CELL_PAD_CTRL_L1, R1 = CELL_PAD_CTRL_R1, L2 = CELL_PAD_CTRL_L2, R2 = CELL_PAD_CTRL_R2, L3 = CELL_PAD_CTRL_L3, R3 = CELL_PAD_CTRL_R3, ST = CELL_PAD_CTRL_START, SE = CELL_PAD_CTRL_SELECT };
static int bad; static void is(unsigned got, unsigned want, const char* what, int line) { if (got != want) { bad++; printf("line %d: %s: 0x%04X, not 0x%04X\n", line, what, got, want); } }
#define IS(got, want) is((unsigned)(got), (unsigned)(want), #got " == " #want, __LINE__)
static unsigned held(u32 port) { Sleep(5); cellPadGetData(port, (CellPadData*)EA); return !vm_read32(EA) ? 0 : (unsigned)vm_read16(EA + 4 + 2 * CELL_PAD_BTN_OFFSET_DIGITAL1) | (unsigned)vm_read16(EA + 4 + 2 * CELL_PAD_BTN_OFFSET_DIGITAL2) << 8; }
static unsigned xbox(unsigned buttons, int lt, int rt) { xb.wButtons = (WORD)buttons; xb.bLeftTrigger = (BYTE)lt; xb.bRightTrigger = (BYTE)rt; return held(0); }
static void cfg(const char* text) { FILE* f = fopen("test_actions.cfg", "w"); fputs(text, f); fclose(f); cellPad_config_reload(); }
static const char* const HIS = "# pad.A=CROSS\npad.B=L3\n# prompts=auto\npad.RT=SQUARE\npad.X=R3\npad.LT=CIRCLE\npad.RB=R2\npad.LB=L2\npad.LEFT=L1\npad.RIGHT=R1\npad.UP=TRIANGLE\npad.Y=UP\npad.RS=RIGHT\npad.LS=LEFT\n";

static const struct { unsigned bit; int lt, rt; unsigned usual; const char* n; } all[] = { { 1, 0, 0, U, "UP" }, { 2, 0, 0, D, "DOWN" }, { 4, 0, 0, L, "LEFT" }, { 8, 0, 0, R, "RIGHT" }, { 0x10, 0, 0, ST, "START" }, { 0x20, 0, 0, SE, "BACK" }, { 0x40, 0, 0, L3, "LS" }, { 0x80, 0, 0, R3, "RS" },
    { 0x100, 0, 0, L1, "LB" }, { 0x200, 0, 0, R1, "RB" }, { 0x1000, 0, 0, X, "A" }, { 0x2000, 0, 0, O, "B" }, { 0x4000, 0, 0, SQ, "X" }, { 0x8000, 0, 0, TRI, "Y" }, { 0, 255, 0, L2, "LT" }, { 0, 0, 255, R2, "RT" } };
/* tm_mouse.cpp's table: classic, right stick gas, race; sticks from bit 16 on */
enum { LSU = 1 << 16, LSD = 1 << 17, RSU = 1 << 20, RSD = 1 << 21 };
static const unsigned k_act[13][3] = { { SQ | LSU, RSU | LSU, R2 | LSU }, { RSD, RSD, L2 }, { O, O, R1 }, { X, L3, L1 }, { SQ | LSU, RSU | LSU | R3, R2 | LSU }, { L1 | R1, L1 | R1, L1 | R1 }, { R2, R2, X }, { L2, L2, SQ }, { L1, L1, TRI }, { R1, R1, O }, { TRI, TRI, R3 }, { R3, R3, L3 }, { LSD | L3 | R3, LSD | L3 | R3, LSD | L3 | R3 } };
static int layouts[4], rear[4];
static unsigned long long action(int a, unsigned ms, u32 port)
{
    if (a == PAD_ACT_REVTURBO) return layouts[port] == 2 ? L2 : RSD | R3; if (a == PAD_ACT_DROP) return (layouts[port] == 2 ? R3 : TRI) | D; if (a < 0 || a > 12) return 0; if (ms == PAD_ACT_ASK && a == PAD_ACT_TURBO) return 0; if (a == PAD_ACT_TARGET && layouts[port] == 1 && ms != PAD_ACT_ASK && ms > 50) return 0; return k_act[a][layouts[port]];
}
static int rears(u32 p) { return rear[p]; }
static unsigned stick(int w) { return vm_read16(EA + 4 + 2 * (CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_X + w)); }      /* RX RY LX LY */
static unsigned tilt(void) { return (stick(3) == 0 ? LSU : 0u) | (stick(3) == 255 ? LSD : 0u) | (stick(1) == 0 ? RSU : 0u) | (stick(1) == 255 ? RSD : 0u); }

/* somebody who only watches: what the program hears */
static unsigned w_b; static u8 w_s[6]; static int w_hook(u32 port, u16 b, const u8 s[6]) { if (port) return 0; w_b = b; memcpy(w_s, s, 6); return 1; } static int no_drive(u32 p) { (void)p; return 0; }
static unsigned key_does(int k) { t_keys[k] = 1; held(0); const unsigned b = held(0) | w_b; t_keys[k] = 0; const u8 s[6] = { w_s[0], w_s[1], w_s[2], w_s[3], w_s[4], w_s[5] }; held(0); held(0); memcpy(w_s, s, 6); return b; }
static void watching(void)
{
    static const struct { int k; unsigned b; } K[] = { { 'E', R1 }, { 'Q', L1 }, { 'C', TRI }, { 'V', SQ }, { VK_SPACE, X }, { 'M', SE }, { '1', U }, { '2', R }, { '3', D }, { '4', L }, { 'H', R3 }, { 'I', O }, { VK_SHIFT, L3 }, { VK_ESCAPE, ST } };
    char b[64]; cellPad_set_watch_hook(w_hook); cellPad_port_drives_hook = no_drive; drives[0] = PAD_DRIVE_WATCH; memset(t_keys, 0, sizeof t_keys); held(0); Sleep(1100); xbox(0, 0, 0);

    puts("watching, an old file: the usual keys and buttons, whatever he drives with");
    cfg("drive.H=GAS\ndrive.M=FIRE\npad.LB=DASH\npad.Y=JUMP\n"); for (unsigned i = 0; i < 16; i++) { const unsigned h = xbox(all[i].bit, all[i].lt, all[i].rt); IS(w_b, all[i].usual); IS(h, all[i].usual == ST ? ST : 0); } xbox(0, 0, 0); IS(w_b, 0);
    xbox(0, 20, 0); IS(w_b, 0); IS(w_s[4], 20); xbox(0, 0, 200); IS(w_s[5], 255); IS(w_s[4], 0); xbox(0, 0, 0); Sleep(1100);
    for (unsigned i = 0; i < sizeof K / sizeof K[0]; i++) IS(key_does(K[i].k), K[i].b);
    key_does('W'); IS(w_s[1], 1); key_does('D'); IS(w_s[0], 255); t_keys[VK_CONTROL] = 1; key_does('A'); IS(w_s[0], 70); t_keys[VK_CONTROL] = 0; key_does('R'); IS(w_s[5], 255); IS(w_s[4], 0); key_does('F'); IS(w_s[4], 255); held(0);

    puts("his own keys: only those; ESC stays the menu; no wheel, no word of a later version");
    cfg("watch.E=MAP\nwatch.MOUSE3=NEXT\nwatch.W=PREV\nwatch.UP=FORWARD\nwatch.ESC=MAP\nwatch.WHEELUP=MAP\nwatch.K=DANCE\nwatch.J=SLOW\n"); IS(key_does('E'), SE); IS(key_does(VK_MBUTTON), R1); IS(key_does('W'), L1); IS(w_s[1], 128); key_does(VK_UP); IS(w_s[1], 1); IS(key_does(VK_ESCAPE), ST); IS(key_does('M'), 0); IS(key_does('K'), 0);
    IS(cellPad_watch_line(0, b, sizeof b) && !strcmp(b, "watch.E=MAP"), 1); IS(cellPad_watch_line(4, b, sizeof b) && !strcmp(b, "watch.J=SLOW"), 1); IS(cellPad_watch_line(5, b, sizeof b), 0); IS(cellPad_key_line(0, b, sizeof b) && !strcmp(b, "drive.W=GAS"), 1);
    IS(cellPad_key_bound('J'), 1); drives[0] = 1; IS(cellPad_key_bound('J'), 0); IS(cellPad_key_bound('W'), 1);
    drives[0] = 0; t_keys['E'] = 1; held(0); drives[0] = PAD_DRIVE_WATCH; held(0); IS(w_b, 0); t_keys['E'] = 0; held(0); IS(key_does('E'), SE);      /* held when the watching begins: nothing until it is let go */

    puts("the signs and the number pad");
    { static const struct { const char* n; int vk; } N[] = { { "NUMPLUS", VK_ADD }, { "NUMMINUS", VK_SUBTRACT }, { "NUMPERIOD", VK_DECIMAL }, { "NUMSTAR", VK_MULTIPLY }, { "NUMSLASH", VK_DIVIDE }, { "SEMICOLON", 0xBA }, { "SLASH", 0xBF }, { "GRAVE", 0xC0 }, { "LBRACKET", 0xDB }, { "BACKSLASH", 0xDC }, { "RBRACKET", 0xDD }, { "QUOTE", 0xDE }, { "LESS", 0xE2 } };
      for (unsigned i = 0; i < sizeof N / sizeof N[0]; i++) { char l[96]; snprintf(l, sizeof l, "drive.%s=GAS\nwatch.%s=NEXT\n", N[i].n, N[i].n); cfg(l); IS(key_does(N[i].vk), R1); IS(cellPad_key_line(0, l, sizeof l) && !strncmp(l + 6, N[i].n, strlen(N[i].n)), 1); } }

    puts("his own buttons; START stays; a trigger as a button, a button as a trigger");
    cfg("watchpad.LB=UP\nwatchpad.RT=PREV\nwatchpad.a=MAP\nwatchpad.START=MAP\nwatchpad.B=DANCE\nwatchpad.Q=MAP\n"); xbox(0x100, 0, 0); IS(w_b, R2); IS(w_s[5], 255); xbox(0, 0, 255); IS(w_b, L1); IS(w_s[5], 0); xbox(0x1000, 0, 0); IS(w_b, SE); IS(xbox(0x10, 0, 0), ST); IS(w_b, ST); xbox(0x2000, 0, 0); IS(w_b, O); xbox(0, 20, 0); IS(w_s[4], 20);
    IS(cellPad_watch_pad_line(8, b, sizeof b) && !strcmp(b, "LB=UP"), 1); IS(cellPad_watch_pad_line(4, b, sizeof b) && !strcmp(b, "START=MENU"), 1); xbox(0, 0, 0); Sleep(1100); IS(key_does('M'), SE);      /* the keys are the usual ones */
    drives[0] = 1; IS(cellPad_key_line(0, b, sizeof b) && !strcmp(b, "drive.W=GAS"), 1); cellPad_set_watch_hook(NULL); cellPad_port_drives_hook = NULL;
}

int main(void)
{
    char c[512];
    setvbuf(stdout, NULL, _IONBF, 0); vm_base = (uint8_t*)calloc(1, 1 << 20); ppu_vm_size = 1 << 20; _putenv("PAD_CONFIG=test_actions.cfg"); s_xi_tried = 1; p_xi_get_state = xi_get;
    cellPad_driving_hook = a_drive; cellPad_action_hook = action; cellPad_rear_hook = rears; cfg("vibration=50\n"); if (cellPadInit(4) != CELL_OK) return 1;

    puts("every action on every button, in the three layouts; in the menus the usual button");
    for (int l = 0; l < 3; l++) { layouts[0] = l; for (unsigned a = 0; a < PAD_ACT_N; a++) if (a != PAD_ACT_TALK) for (int b = 0; b < 16; b++) {
        snprintf(c, sizeof c, "pad.%s=%s\n", all[b].n, s_act_names[a]); cfg(c); drives[0] = 1; xbox(0, 0, 0); s_dash_gas[0] = 0; const u32 was = cellPad_act_presses(0, (int)a);
        unsigned got = xbox(all[b].bit, all[b].lt, all[b].rt), sticks = tilt(); const unsigned long long w = a == PAD_ACT_DASH ? (k_act[PAD_ACT_GAS][l] & ~LSU) : action((int)a, 0, 0) & ~(a == PAD_ACT_GAS || a == PAD_ACT_TURBO ? LSU : 0ull);
        if (got != (u16)w || sticks != ((unsigned)w & 0xFF0000u) || cellPad_acts(0) != 1u << a || cellPad_act_presses(0, (int)a) != was + 1) { bad++; printf("layout %d, %s on %s: buttons 0x%04X sticks 0x%X acts 0x%X, not 0x%llX\n", l, s_act_names[a], all[b].n, got, sticks, cellPad_acts(0), w); }
        xbox(0, 0, 0); if (cellPad_acts(0)) { bad++; printf("%s stays\n", s_act_names[a]); }
        s_dash_gas[0] = 0; if (l) continue; drives[0] = 0; xbox(0, 0, 0); got = xbox(all[b].bit, all[b].lt, all[b].rt); if (got != all[b].usual || cellPad_acts(0) || tilt() || cellPad_act_presses(0, (int)a) != was + 1) { bad++; printf("menu, %s on %s: 0x%04X\n", s_act_names[a], all[b].n, got); } xbox(0, 0, 0); } }
    layouts[0] = 0;

    puts("a direction of a stick; the other buttons keep their jobs");
    cfg("pad.LB=LS_LEFT\npad.RB=RS_UP\n"); drives[0] = 1; IS(xbox(0x100, 0, 0), 0); IS(stick(2), 0); IS(xbox(0x200, 0, 0), 0); IS(stick(1), 0); IS(stick(2), 128); IS(xbox(0x1000, 0, 0), X); xbox(0, 0, 0);

    puts("held across a pause: no second press; pressed in a menu: nothing in the match until it is let go");
    cfg("pad.Y=LIGHTS\n"); { const u32 n = cellPad_act_presses(0, PAD_ACT_LIGHTS); IS(xbox(0x8000, 0, 0), 0); IS(cellPad_act_presses(0, PAD_ACT_LIGHTS), n + 1); held(0); IS(cellPad_act_presses(0, PAD_ACT_LIGHTS), n + 1);
      drives[0] = 0; IS(held(0), 0); IS(cellPad_acts(0), 0); drives[0] = 1; IS(held(0), 0); IS(cellPad_acts(0), 1u << PAD_ACT_LIGHTS); IS(cellPad_act_presses(0, PAD_ACT_LIGHTS), n + 1);
      xbox(0, 0, 0); drives[0] = 0; held(0); IS(xbox(0x8000, 0, 0), TRI); drives[0] = 1; IS(held(0), 0); IS(cellPad_acts(0), 0); xbox(0, 0, 0); IS(cellPad_act_presses(0, PAD_ACT_LIGHTS), n + 1); xbox(0x8000, 0, 0); IS(cellPad_act_presses(0, PAD_ACT_LIGHTS), n + 2); xbox(0, 0, 0); }

    puts("the dash: a flick, with the gas for a quarter of a second, once for each press; not while he drives backwards");
    cfg("pad.Y=DASH\npad.LB=REVERSE\n"); xbox(0, 0, 0); { int low = 0, gas = 0; const unsigned long long t0 = pad_now_ms(); for (int i = 0; i < 60; i++) { const unsigned h = xbox(i < 5 ? 0x8000 : 0, 0, 0); if (h == SQ) gas++; else if (h) bad++; const int z = (int)vm_read16(EA + 4 + 2 * CELL_PAD_BTN_OFFSET_SENSOR_Z); (void)z; low |= s_dash[0] != 0; }
      printf("  %d reports with the gas, %llu ms\n", gas, pad_now_ms() - t0); IS(low, 1); IS(gas > 5 && gas < 55, 1); }
    IS(xbox(0x100, 0, 0), 0); IS(xbox(0x100 | 0x8000, 0, 0), 0); IS(stick(1), 255); Sleep(260); xbox(0, 0, 0);
    for (int l = 0; l < 3; l++) {      /* his own hand drives backwards, with the stick or in race with L2: no gas, and the stick stays his; hardly moved it is not back */
        layouts[0] = l; cfg("pad.Y=DASH\n"); xb.sThumbRY = l < 2 ? -32768 : 0; const int lt = l == 2 ? 255 : 0; xbox(0, lt, 0); const unsigned ry = stick(1); IS(ry, l < 2 ? 255 : 128); IS(xbox(0x8000, lt, 0), l == 2 ? L2 : 0); IS(stick(1), ry); IS(s_dash_gas[0] != 0, 1);
        xb.sThumbRY = 0; xbox(0, 0, 0); s_dash_gas[0] = 0; if (l < 2) { xb.sThumbRY = -6000; xbox(0x8000, 0, 0); IS(l ? stick(1) : held(0), l ? 0 : SQ); xb.sThumbRY = 0; xbox(0, 0, 0); s_dash_gas[0] = 0; } }
    layouts[0] = 0;
    cfg("pad.Y=DASH\npad.RT=GAS\n"); xbox(0, 0, 255); IS(xbox(0x8000, 0, 255), SQ); Sleep(260); IS(xbox(0x8000, 0, 255), SQ); xbox(0, 0, 0);

    puts("change target where R3 is the turbo too: the press only; elsewhere as long as it is held");
    cfg("pad.Y=TARGET\n"); for (int l = 0; l < 3; l++) { layouts[0] = l; xbox(0, 0, 0); IS(xbox(0x8000, 0, 0), l == 2 ? L3 : R3); Sleep(70); IS(held(0), l == 1 ? 0 : l == 2 ? L3 : R3); xbox(0, 0, 0); IS(xbox(0x8000, 0, 0), l == 2 ? L3 : R3); xbox(0, 0, 0); } layouts[0] = 0;

    puts("L3 to look back");
    cfg("vibration=50\n"); enum { LOOKS = 1u << PAD_ACT_REARVIEW, LS = 0x40, RS = 0x80 };
    rear[0] = 0; IS(xbox(LS, 0, 0), L3); IS(cellPad_acts(0), 0); xbox(0, 0, 0);
    rear[0] = 1; IS(xbox(LS, 0, 0), L3); IS(cellPad_acts(0), LOOKS); IS(xbox(LS | RS, 0, 0), L3 | R3); IS(cellPad_acts(0), 0); IS(xbox(LS, 0, 0), L3); IS(cellPad_acts(0), LOOKS); xbox(0, 0, 0); IS(cellPad_acts(0), 0);
    rear[0] = 2; IS(xbox(LS, 0, 0), 0); IS(cellPad_acts(0), 0); IS(xbox(0, 0, 0), L3); Sleep(90); IS(held(0), 0);      /* a short press is its job */
    IS(xbox(LS, 0, 0), 0); Sleep(210); IS(held(0), 0); IS(cellPad_acts(0), LOOKS); IS(xbox(0, 0, 0), 0); IS(cellPad_acts(0), 0); Sleep(90); IS(held(0), 0);      /* a long one looks, and nothing else */
    IS(xbox(LS, 0, 0), 0); IS(xbox(LS | RS, 0, 0), L3 | R3); IS(xbox(0, 0, 0), 0);
    drives[0] = 0; IS(xbox(LS, 0, 0), L3); IS(cellPad_acts(0), 0); xbox(0, 0, 0); drives[0] = 1; rear[0] = 1; cfg("rear_view=0\n"); IS(xbox(LS, 0, 0), L3); IS(cellPad_acts(0), 0); xbox(0, 0, 0);
    { static const struct { const char* line; int on; } w[] = { { "rear_view=on\n", 1 }, { "rear_view=true\n", 1 }, { "rear_view=1\n", 1 }, { "vibration=50\n", 1 }, { "rear_view=off\n", 0 }, { "rear_view=False\n", 0 }, { "rear_view=0\n", 0 }, { "rear_view=00\n", 0 } };
      for (unsigned i = 0; i < sizeof w / sizeof w[0]; i++) { cfg(w[i].line); if (cellPad_rear_default() != w[i].on) { bad++; printf("%s is %d\n", w[i].line, cellPad_rear_default()); } } }
    cfg("pad.LB=REARVIEW\n"); IS(xbox(LS, 0, 0), L3); IS(cellPad_acts(0), 0); IS(xbox(0x100, 0, 0), 0); IS(cellPad_acts(0), LOOKS); xbox(0, 0, 0);
    cfg("pad.B=L3\npad.LS=DASH\n"); IS(xbox(0x2000, 0, 0), L3); IS(cellPad_acts(0), LOOKS); xbox(0, 0, 0); rear[0] = 0;

    puts("how hard: a trigger with an action presses the action's button as hard, not its own");
    #define HARD(w) vm_read16(EA + 4 + 2 * CELL_PAD_BTN_OFFSET_PRESS_##w)
    cellPadSetPressMode(0, 1); layouts[0] = 2; cfg("pad.LT=GAS\npad.RT=DASH\n"); xbox(0, 0, 0); IS(xbox(0, 120, 0), R2); IS(HARD(R2), 255); IS(HARD(L2), 0); s_dash_gas[0] = 0; xbox(0, 0, 0); xbox(0, 0, 200); IS(HARD(L2), 0); Sleep(260); xbox(0, 0, 0); layouts[0] = 0;

    puts("two controllers, each with its own layout of the title; the first has a page, the second drives");
    cellPad_port_drives_hook = port_drives; ds.on = 1; ds.s.buttons = 0; held(1); IS(s_port_dev[1] != 0, 1); layouts[0] = 0; layouts[1] = 2; cfg("pad.Y=GAS\npad.B=SUPERMINE\n");
    drives[0] = drives[1] = 1; xb.wButtons = 0; ds.s.buttons = 0; held(0); held(1); xb.wButtons = 0x8000; ds.s.buttons = HIDPAD_Y; IS(held(0), SQ); IS(held(1), R2);
    { cfg("pad.RT=GAS\npad.LT=FIRE\n"); IS(pad_means(11, 1, 0), SQ); IS(pad_means(11, 1, 1), R2); IS(pad_means(10, 1, 1), X); s_front = 1; u16 lt = 0, rt = 0; IS(cellPad_feels(1, &lt, &rt) != 0, 1); IS(lt, X); IS(rt, R2); cfg("pad.Y=GAS\npad.B=SUPERMINE\n"); }      /* what each trigger is, for its feel: by the layout of who holds it */ xb.wButtons = 0; ds.s.buttons = 0; held(0); held(1);
    drives[0] = 0; held(0); xb.wButtons = 0x2000; ds.s.buttons = HIDPAD_B; IS(held(0), O); IS(held(1), 0); IS(cellPad_acts(0), 0); IS(cellPad_acts(1), 1u << PAD_ACT_SUPERMINE); xb.wButtons = 0; ds.s.buttons = 0; held(0); held(1); ds.on = 0; held(0); cellPad_port_drives_hook = NULL; drives[0] = 1;

    puts("the words of the prompts, and which button is pressed");
    cfg("pad.Y=JUMP\npad.LB=FIRE\npad.RT=NONE\npad.RS=TURBO\n"); IS(!strcmp(cellPad_pad_name_for(R2, 1), "LB") && !strcmp(cellPad_pad_name_for(L1 | R1, 1), "Y") && !strcmp(cellPad_pad_name_doing("TURBO"), "RS") && !strcmp(cellPad_pad_name_for(R2, 0), "RT"), 1);
    xbox(0x100, 0, 0); IS(cellPad_pad_pressed(1), 0); held(0); IS(cellPad_pad_pressed(0), 0); IS(cellPad_pad_held(), 1); xbox(0, 0, 0); IS(cellPad_pad_pressed(0), 0); xbox(0, 0, 255); IS(cellPad_pad_pressed(0), 12); IS(cellPad_pad_pressed(0), 0); xbox(0, 0, 0); IS(cellPad_pad_held(), 0);

    puts("the same by keys");
    t_keys['H'] = 0; cfg("drive.H=LIGHTS\ndrive.J=DASH\ndrive.K=TURBO\ndrive.W=GAS\n"); drives[0] = 1; Sleep(1100); held(0); t_keys['K'] = 1; held(0); IS(held(0), SQ); IS(cellPad_acts(0), 1u << PAD_ACT_TURBO); t_keys['K'] = 0; IS(held(0), 0); IS(cellPad_acts(0), 0);
    { const u32 n = cellPad_act_presses(0, PAD_ACT_LIGHTS); t_keys['H'] = 1; held(0); held(0); IS(cellPad_act_presses(0, PAD_ACT_LIGHTS), n + 1); t_keys['H'] = 0; held(0); }
    t_keys['J'] = 1; IS(held(0), SQ); t_keys['J'] = 0; IS(held(0), SQ); Sleep(260); IS(held(0), 0); t_keys['B'] = 1; held(0); IS(cellPad_acts(0), LOOKS); t_front = 0; held(0); IS(cellPad_acts(0), 0); t_front = 1; t_keys['B'] = 0; held(0);

    watching();
    remove("test_actions.cfg"); printf(bad ? "test_pad_actions: %d WRONG\n" : "test_pad_actions: all passed\n", bad); fflush(stdout); _exit(bad != 0);
}
