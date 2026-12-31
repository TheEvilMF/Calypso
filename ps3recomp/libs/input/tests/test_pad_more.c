// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* What a PC adds to the pad (pad_more.c, and how cellPad.c uses it), with a clock, a keyboard, a window and controllers of the test's own.
 *
 *   (Windows) clang-cl /nologo -I include -I runtime libs/input/tests/test_pad_more.c libs/input/pad_hid.c libs/input/pad_ps.c libs/input/pad_sim.c /Fe:test_pad_more.exe user32.lib && test_pad_more.exe
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <xinput.h>
#include <stdint.h>

/* ---- the PC ---- */
static unsigned long long t_us = 5000000;
static unsigned char t_key[256]; static int t_front = 1;      /* the game's window is in front */
static BOOL test_qpc(LARGE_INTEGER* p) { p->QuadPart = (LONGLONG)t_us; return TRUE; }
static BOOL test_qpf(LARGE_INTEGER* p) { p->QuadPart = 1000000; return TRUE; }
static ULONGLONG test_tick(void) { return t_us / 1000; }
static SHORT test_key(int k) { return t_key[k & 255] ? (SHORT)0x8000 : 0; }
static HWND test_window(void) { return (HWND)(intptr_t)(t_front ? 1 : 2); }
static DWORD test_window_pid(HWND w, DWORD* pid) { *pid = w == (HWND)1 ? GetCurrentProcessId() : 4; return 1; }
#define QueryPerformanceCounter   test_qpc
#define QueryPerformanceFrequency test_qpf
#define GetTickCount64            test_tick
#define GetAsyncKeyState          test_key
#define GetForegroundWindow       test_window
#define GetWindowThreadProcessId  test_window_pid
/* Windows' keyboard: 0 American, 1 French, 2 Dvorak; the flags of Sticky, Filter and Toggle Keys */
static int t_layout; static DWORD t_help[3] = { SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY | SKF_AVAILABLE, FKF_HOTKEYACTIVE | FKF_AVAILABLE, TKF_HOTKEYACTIVE | TKF_CONFIRMHOTKEY }; static int t_help_set;
static UINT test_map(UINT scan, UINT how, HKL l)
{
    (void)l; static const unsigned char code[] = { 0x11, 0x1E, 0x1F, 0x20, 0x10, 0x12, 0x13, 0x21, 0x22, 0x2D, 0x2E, 0x2F };
    static const char* const letters[3] = { "WASDQERFGXCV", "ZQSDAERFGXCV", "\xBC" "AOE" "\xDE" "." "PUIQJK" };
    for (int i = 0; how == MAPVK_VSC_TO_VK_EX && i < 12; i++) if (code[i] == scan) return (unsigned char)letters[t_layout][i];
    return 0;
}
static BOOL test_spi(UINT what, UINT n, void* p, UINT how)
{
    STICKYKEYS* const s = (STICKYKEYS*)p; (void)n; (void)how;
    const int k = what == SPI_GETSTICKYKEYS || what == SPI_SETSTICKYKEYS ? 0 : what == SPI_GETFILTERKEYS || what == SPI_SETFILTERKEYS ? 1 : 2;
    if (what == SPI_GETSTICKYKEYS || what == SPI_GETFILTERKEYS || what == SPI_GETTOGGLEKEYS) s->dwFlags = t_help[k]; else { t_help[k] = s->dwFlags; t_help_set++; }
    return TRUE;
}
#define MapVirtualKeyExW          test_map
#define SystemParametersInfoW     test_spi
#define pad_hid_get    test_hid_get
#define pad_hid_start  test_hid_start
#define pad_hid_rumble test_hid_rumble
#define pad_hid_quiet  test_hid_quiet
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

static struct { int on, kind; pad_hid_state s; } hid[PAD_HID_SLOTS];
int  test_hid_get(int k, pad_hid_state* o, int* kind) { if (!hid[k].on) return 0; *o = hid[k].s; *kind = hid[k].kind; return 1; }
void test_hid_start(void) {}
static volatile int hid_motor[PAD_HID_SLOTS]; static int hid_quiet;
void test_hid_rumble(int k, u16 lo, u16 hi) { hid_motor[k] = lo + hi; }
void test_hid_quiet(u32 ms) { (void)ms; hid_quiet++; for (int k = 0; k < PAD_HID_SLOTS; k++) hid_motor[k] = 0; }
static struct { int on; XINPUT_GAMEPAD g; } xi[4];
static volatile int xi_motor[4];
static DWORD WINAPI xi_set(DWORD i, XINPUT_VIBRATION* v) { xi_motor[i] = v->wLeftMotorSpeed + v->wRightMotorSpeed; return 0; }
static DWORD WINAPI xi_get(DWORD i, XINPUT_STATE* st) { memset(st, 0, sizeof *st); if (!xi[i].on) return ERROR_DEVICE_NOT_CONNECTED; st->Gamepad = xi[i].g; return 0; }

/* ---- the title ---- */
static int t_how = PAD_DRIVE_CAR, t_wrong;
static int driving(void) { return t_how; }
static unsigned long long action(int a, unsigned held, u32 port)
{
    static const u32 classic[13] = { CELL_PAD_CTRL_SQUARE | 0x10000u, 0x200000u, CELL_PAD_CTRL_CIRCLE, CELL_PAD_CTRL_CROSS, CELL_PAD_CTRL_SQUARE | 0x10000u, CELL_PAD_CTRL_L1 | CELL_PAD_CTRL_R1,
        CELL_PAD_CTRL_R2, CELL_PAD_CTRL_L2, CELL_PAD_CTRL_L1, CELL_PAD_CTRL_R1, CELL_PAD_CTRL_TRIANGLE, CELL_PAD_CTRL_R3, 0x20000u };
    if (a < 0 || a > PAD_ACT_FLYDOWN) { t_wrong++; return 0; }      /* its table ends there */
    if (a > 12) return 0;
    if (a == PAD_ACT_TURBO && held != PAD_ACT_ASK && (held / 60 == 0 || held / 60 == 2)) return (unsigned long long)(u16)classic[a] << 32;      /* twice on the gas */
    return classic[a];
}
/* Its rule for the turbo dash (EBOOT 1.06, 0x5C19B8 -> 0x792CD0 -> 0x5BD330 -> 0x816F8), called once a frame: a low pass on X and Z, then a
 * fall of Z by more than 0.05 from one read to the next, to below the middle, X in the middle, the last one a second or more ago. */
typedef struct { int w1, w2; } lowpass;
static int low(lowpass* f, int x)
{
    const int w = (int)(((x - 512) << 18) + f->w2 * -2811 + 0x2000) >> 14, y = (int)((f->w1 * 9597 + f->w2 * 4798 + w * 4798 + 0x2000) >> 18) + 512;
    f->w2 = f->w1; f->w1 = w; return y < 0 ? 0 : y > 1023 ? 1023 : y;
}
static struct { lowpass x, z; float was, since; int dashes, backs, sx, sz; } rule;
static void rule_new(void) { memset(&rule, 0, sizeof rule); rule.since = 9; rule.sx = rule.sz = 512; }
static float axis(int v) { return (float)(u16)(int)((float)v / 1023.0f * 65535.0f) * 3.0518044e-05f - 1.0f; }
static void rule_frame(float dt)
{
    const float x = axis(low(&rule.x, rule.sx)), z = axis(low(&rule.z, rule.sz)), dz = z - rule.was; rule.was = z; rule.since += dt;
    if (rule.since >= 1.0f && x < 0.1f && x > -0.1f && ((dz > 0.04f && z > 0) || (dz < -0.05f && z < 0))) { rule.since = 0; if (dz < 0) rule.dashes++; else rule.backs++; }
}

static int s_bad;
#define CHECK(c, ...) do { const int ok_ = (c) != 0; char w_[200]; snprintf(w_, sizeof w_, __VA_ARGS__); printf("[%s] %s\n", ok_ ? "PASS" : "FAIL", w_); if (!ok_) s_bad++; } while (0)
static unsigned word(int k) { const uint8_t* b = vm_base + 0x2004 + k * 2; return (unsigned)b[0] << 8 | b[1]; }
static struct { unsigned buttons; int lx, ly, rx, ry; } seen[4];      /* the last packet of each port */
/* One frame of the title: it reads every port until there is nothing new, then its rule runs. */
static void frame(int fps)
{
    for (u32 p = 0; p < 4; p++) for (int n = 0; n < 5; n++) {
        cellPadGetData(p, (CellPadData*)(uintptr_t)0x2000); if (!vm_base[0x2003]) break;
        seen[p].buttons = word(CELL_PAD_BTN_OFFSET_DIGITAL1) | word(CELL_PAD_BTN_OFFSET_DIGITAL2) << 8;
        seen[p].lx = (int)word(CELL_PAD_BTN_OFFSET_ANALOG_LEFT_X); seen[p].ly = (int)word(CELL_PAD_BTN_OFFSET_ANALOG_LEFT_Y);
        seen[p].rx = (int)word(CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_X); seen[p].ry = (int)word(CELL_PAD_BTN_OFFSET_ANALOG_RIGHT_Y);
        if (!p) { rule.sx = (int)word(CELL_PAD_BTN_OFFSET_SENSOR_X); rule.sz = (int)word(CELL_PAD_BTN_OFFSET_SENSOR_Z); } }
    rule_frame(1.0f / (float)fps);
    t_us += 1000000ull / (unsigned)fps;
}
static void frames(double s, int fps) { for (int n = (int)(s * fps + 0.5); n > 0; n--) frame(fps); }

static void press(int k) { t_key[k] = 1; frames(0.1, 60); t_key[k] = 0; frames(0.1, 60); }
static const int k_fps[] = { 30, 60, 120, 165 };

static void file(const char* s) { FILE* f = fopen(getenv("PAD_FILE"), "wb"); if (f) { fputs(s, f); fclose(f); } }

static void test_dash(void)
{
    puts("-- the turbo dash");
    for (int i = 0; i < 4; i++) {
        const int f = k_fps[i]; rule_new(); frames(2, f);
        t_key['W'] = 1; t_key['G'] = 1; frames(0.1, f); t_key['G'] = 0; frames(2, f); const int one = rule.dashes;
        t_key['G'] = 1; frames(3, f); t_key['G'] = 0; frames(1, f); const int held = rule.dashes - one;
        t_key['G'] = 1; frames(0.1, f); t_key['G'] = 0; frames(1.2, f); t_key['G'] = 1; frames(0.1, f); t_key['G'] = 0; frames(2, f); const int two = rule.dashes - one - held; t_key['W'] = 0;
        CHECK(one == 1 && held == 1 && two == 2 && !rule.backs, "G at %d frames a second: %d for a press, %d for one held 3 s, %d for two presses", f, one, held, two); }
    /* ten minutes of all the other keys, the mouse and its wheel */
    { unsigned r = 12345; rule_new();
      for (int n = 0; n < 10 * 60 * 60; n++) {
          if (n % 3 == 0) for (int k = 0; k < s_pcfg.nkeys; k++) { const int vk = s_pcfg.keys[k].key; r = r * 1103515245u + 12345u; if (vk < 256 && vk != 'G' && (r >> 16) % 7 == 0) t_key[vk] ^= 1; }
          cellPad_mouse_move((int)(r >> 20) % 60 - 30, (int)(r >> 24) % 60 - 30); if (n % 50 == 0) cellPad_mouse_wheel(n % 100 ? 120 : -120);
          frame(60); }
      memset(t_key, 0, sizeof t_key); CHECK(!rule.dashes && !rule.backs, "10 minutes of the other keys: %d", rule.dashes); }
    CHECK(!t_wrong && !cellPad_key_for(0xFFFF, 1) && cellPad_key_doing("DASH", 0) == 'G', "the title is never asked about DASH (%d times), its key is G", t_wrong);

    /* controllers */
    xi[0].on = 1; xi[0].g.wButtons = XINPUT_GAMEPAD_X;
    for (int i = 0; i < 4; i++) {
        const int f = k_fps[i]; rule_new(); frames(2, f); const short up = 32767; int got[4];
        #define PUSH(y, s) (xi[0].g.sThumbLY = (y), frames(s, f))
        PUSH(up, 0.1); PUSH(0, 0.1); PUSH(up, 0.5); PUSH(0, 2); got[0] = rule.dashes;
        PUSH(up, 0.25); PUSH(0, 0.25); PUSH(up, 0.1); PUSH(0, 2); got[1] = rule.dashes - got[0];
        xi[0].g.sThumbLX = 30000; PUSH(up, 0.1); PUSH(0, 0.1); PUSH(up, 0.5); PUSH(0, 2); xi[0].g.sThumbLX = 0; got[2] = rule.dashes - got[0] - got[1];
        PUSH(20000, 0.1); PUSH(0, 0.1); PUSH(up, 0.5); PUSH(16000, 0.1); PUSH(up, 0.1); PUSH(0, 2); got[3] = rule.dashes - got[0] - got[1] - got[2];
        CHECK(got[0] == 1 && !got[1] && !got[2] && !got[3], "a controller at %d frames a second: %d for two quick pushes, %d for slow ones, %d to the side, %d for half ones", f, got[0], got[1], got[2], got[3]); }
    { rule_new(); frames(1, 60); xi[0].on = 0; frames(2, 60);
      hid[0].on = 1; hid[0].kind = PAD_KIND_DS4; hid[0].s.motion = 1; hid[0].s.flicks = 3; frames(2, 60); const int plugged = rule.dashes;
      hid[0].s.flicks = 4; frames(2, 60); const int one = rule.dashes - plugged; hid[0].on = 0; frames(1, 60);
      CHECK(!plugged && one == 1, "a controller with motion sensors: %d when it is plugged in, %d for a flick", plugged, one); }
    { pad_flick f = {0}; int down = 0, up = 0, shaken = 0; unsigned long long ms = 10000;
      for (int k = 0; k < 40; k++, ms += 4) down += pad_hid_flick(&f, k >= 10 && k < 30 ? -(int)(8 * 57.3 * 16.4 * sin((k - 10) / 20.0 * 3.14159)) : 60, ms);
      for (int k = 0; k < 40; k++, ms += 4) up += pad_hid_flick(&f, k >= 10 && k < 30 ? 7500 : -60, ms);
      ms += 1000; for (int k = 0; k < 5000; k++, ms += 4) shaken += pad_hid_flick(&f, (int)(3 * 57.3 * 16.4 * sin(k / 9.0)), ms);
      CHECK(down == 1 && !up && !shaken, "the sensor: %d for a flick of 8 rad/s, %d for the way back up, %d for 20 s of shaking with 3 rad/s", down, up, shaken); }
    { rule_new(); frames(2, 60); file("0x10200 4"); frames(0.1, 60); const int y = seen[0].ly, b = seen[0].buttons & CELL_PAD_CTRL_R2; file("0x0200 3"); frames(0.08, 60); const int back = seen[0].ly; file("0x10200 40"); frames(2, 60);
      CHECK(rule.dashes == 1 && back == 128 && seen[0].ly == 128 && !seen[0].buttons, "PAD_FILE pushes the stick (%d, R2 %X, back %d): %d", y, b, back, rule.dashes);
      file("0x800000 3"); frame(60); CHECK(seen[0].rx == 255 && seen[0].ry == 128 && seen[0].lx == 128, "RS_RIGHT: %d %d", seen[0].rx, seen[0].ry); frames(1, 60); }
}

static int t_match = 1, t_view, t_lost[4], t_pause = 1;
static int match(void) { return t_match; }
static int view(u32 port) { return port == 0 && t_view; }
static int lost(u32 port) { t_lost[port]++; return t_pause; }
static int there(u32 port) { cellPadGetInfo2((CellPadInfo2*)(uintptr_t)0x3000); return (int)vm_read32(0x3000 + 12 + 4 * port) & 1; }
static void pads_away(void) { for (int i = 0; i < 4; i++) { xi[i].on = 0; memset(&xi[i].g, 0, sizeof xi[i].g); } for (int k = 0; k < PAD_HID_SLOTS; k++) { hid[k].on = 0; memset(&hid[k].s, 0, sizeof hid[k].s); } frames(4, 60); memset(t_lost, 0, sizeof t_lost); }

static void test_ports(void)
{
    puts("-- who plays what");
    pads_away(); cellPad_match_hook = match; cellPad_view_hook = view; cellPad_lost_hook = NULL;
    CHECK(cellPad_port_kind(0) == 0 && cellPad_mouse_taken(), "no controller: the keyboard and the mouse"); press('W');
    xi[0].on = 1; frames(4, 60); CHECK(cellPad_port_kind(0) == 0, "a controller is plugged in while the keyboard plays: the keyboard goes on");
    xi[0].g.wButtons = XINPUT_GAMEPAD_A; frame(60); frame(60); CHECK(cellPad_port_kind(0) == PAD_KIND_XBOX && (seen[0].buttons & CELL_PAD_CTRL_CROSS) && !cellPad_mouse_taken(), "its A button: it plays");
    xi[0].g.wButtons = 0; frames(1.5, 60); cellPad_mouse_move(300, 0); cellPad_mouse_wheel(120); frames(0.5, 60); CHECK(cellPad_port_kind(0) == PAD_KIND_XBOX && seen[0].rx == 128, "the mouse is moved: the controller plays on");
    t_key['W'] = 1; frames(0.2, 60); CHECK(cellPad_port_kind(0) == 0 && seen[0].ly == 0, "W: the keyboard plays"); t_key['W'] = 0; frames(1.5, 60);
    xi[0].g.sThumbLX = 9000; frames(1, 60); CHECK(cellPad_port_kind(0) == 0 && seen[0].lx == 128, "a stick that drifts: the keyboard plays on"); xi[0].g.sThumbLX = 0;
    { int turns = 0, was = cellPad_port_kind(0); for (int n = 0; n < 600; n++) { t_key['W'] = n % 20 < 5; xi[0].g.wButtons = n % 20 >= 10 && n % 20 < 15 ? XINPUT_GAMEPAD_A : 0; frame(60); const int k = cellPad_port_kind(0); turns += k != was; was = k; }
      t_key['W'] = 0; xi[0].g.wButtons = 0; CHECK(turns >= 5 && turns <= 11, "both at once for 10 s: %d changes", turns); }
    /* a second one, an earlier slot: nobody moves */
    pads_away(); xi[2].on = 1; frames(3, 60); xi[2].g.wButtons = XINPUT_GAMEPAD_A; frames(0.1, 60); xi[2].g.wButtons = 0; frames(1, 60);
    xi[0].on = 1; hid[0].on = 1; hid[0].kind = PAD_KIND_DS4; frames(3, 60); xi[0].g.wButtons = XINPUT_GAMEPAD_B; frame(60); frame(60);
    { const int mine = !(seen[0].buttons & CELL_PAD_CTRL_CIRCLE), second = (seen[1].buttons | seen[2].buttons) & CELL_PAD_CTRL_CIRCLE; xi[0].g.wButtons = 0; hid[0].s.buttons = XINPUT_GAMEPAD_Y; frame(60); frame(60);
      CHECK(mine && second && !(seen[0].buttons & CELL_PAD_CTRL_TRIANGLE) && ((seen[1].buttons | seen[2].buttons) & CELL_PAD_CTRL_TRIANGLE) && there(1) && there(2) && !there(3), "a second and a third controller: ports 2 and 3, player 1 keeps his"); hid[0].s.buttons = 0; frames(0.2, 60); }
    /* the first goes away: in a match the others stay where they are, in the menus the next one that is used takes port 1 */
    xi[2].on = 0; frames(3, 60); xi[0].g.wButtons = XINPUT_GAMEPAD_B; frames(0.1, 60);
    { const int stays = !(seen[0].buttons & CELL_PAD_CTRL_CIRCLE); xi[0].g.wButtons = 0; frames(1.2, 60); t_match = 0; xi[0].g.wButtons = XINPUT_GAMEPAD_B; frame(60); frame(60);
      CHECK(stays && (seen[0].buttons & CELL_PAD_CTRL_CIRCLE), "the first is gone: the others stay in a match, in the menus the one that is used is the first"); xi[0].g.wButtons = 0; t_match = 1; frames(1.5, 60); }
    /* another window */
    pads_away(); xi[0].on = 1; frames(3, 60); press('W'); frames(1, 60); xi[0].g.wButtons = XINPUT_GAMEPAD_A; frames(0.2, 60); t_front = 0; frames(0.2, 60);
    { const int off = !seen[0].buttons && there(0); t_front = 1; frames(0.5, 60); const int held = !seen[0].buttons; xi[0].g.wButtons = 0; frames(0.1, 60); xi[0].g.wButtons = XINPUT_GAMEPAD_A; frames(0.1, 60);
      CHECK(off && held && (seen[0].buttons & CELL_PAD_CTRL_CROSS), "another window in front: nothing; what was held then counts when it is pressed again"); xi[0].g.wButtons = 0; frames(1.5, 60); }
    /* the inverted stick */
    s_pcfg.invert_ry = 1; xi[0].g.sThumbRY = -32768; frames(0.2, 60); const int car = seen[0].ry; t_view = 1; frames(0.2, 60); const int flies = seen[0].ry; t_view = 0; s_pcfg.invert_ry = 0; xi[0].g.sThumbRY = 0; frames(0.2, 60);
    CHECK(car == 255 && flies < 3, "right stick back with INVERT: %d in a car (reverse), %d in the air", car, flies);
}

static void motors(u32 port, int level) { vm_base[0x4000] = level == 255; vm_base[0x4001] = (u8)level; cellPadSetActDirect(port, (CellPadActParam*)(uintptr_t)0x4000); Sleep(30); }
static void test_lost(void)
{
    puts("-- a controller is gone, the motors");
    pads_away(); cellPad_lost_hook = lost; int starts = 0, was = 0;
    xi[0].on = 1; frames(3, 60); xi[0].g.wButtons = XINPUT_GAMEPAD_A; frames(0.1, 60); xi[0].g.wButtons = 0; frames(2, 60); xi[0].on = 0;
    for (int n = 0; n < 180; n++) { frame(60); const int s = (seen[0].buttons & CELL_PAD_CTRL_START) != 0; starts += s && !was; was = s; }
    CHECK(starts == 1 && t_lost[0] == 1 && !was && cellPad_port_kind(0) == 0, "player 1's: START %d time, said %d time, the keyboard is his now", starts, t_lost[0]);
    pads_away(); xi[0].on = 1; frames(3, 60); press('W'); frames(1, 60); xi[0].on = 0; frames(3, 60); CHECK(!t_lost[0], "one that only lay there: nobody hears of it (%d)", t_lost[0]);
    pads_away(); xi[0].on = 1; frames(3, 60); hid[0].on = 1; hid[0].kind = PAD_KIND_DS5; frames(1, 60); hid[0].s.buttons = XINPUT_GAMEPAD_A; frames(0.1, 60); hid[0].s.buttons = 0; frames(1, 60); hid[0].on = 0; starts = was = 0; int first = 0;
    for (int n = 0; n < 180; n++) { frame(60); const int s = (seen[1].buttons & CELL_PAD_CTRL_START) != 0; starts += s && !was; was = s; first |= seen[0].buttons & CELL_PAD_CTRL_START; }
    CHECK(starts == 1 && !first && t_lost[1] == 1 && !there(1), "player 2's: START %d time from port 2, then the port is empty", starts);
    pads_away(); t_pause = 0; xi[0].on = 1; frames(3, 60); xi[0].g.wButtons = XINPUT_GAMEPAD_A; frames(0.1, 60); xi[0].g.wButtons = 0; frames(1, 60); xi[0].on = 0; starts = 0; for (int n = 0; n < 180; n++) { frame(60); starts += (seen[0].buttons & CELL_PAD_CTRL_START) != 0; } t_pause = 1;
    CHECK(!starts && t_lost[0] == 1, "the title says no (menus, online): no START");

    pads_away(); xi[0].on = 1; frames(3, 60); hid[0].on = 1; hid[0].kind = PAD_KIND_DS5; frames(1, 60); xi[0].g.wButtons = XINPUT_GAMEPAD_A; frames(0.1, 60); xi[0].g.wButtons = 0; frames(1, 60);
    motors(0, 200); motors(1, 100); const int one = xi_motor[0], two = hid_motor[0]; t_front = 0; frames(0.1, 60); Sleep(30); const int behind = xi_motor[0] + hid_motor[0]; t_front = 1; frames(0.1, 60);
    motors(0, 200); frames(1, 60); t_key['W'] = 1; frames(0.2, 60); t_key['W'] = 0; Sleep(30); const int keys = xi_motor[0]; frames(1.2, 60); xi[0].g.wButtons = XINPUT_GAMEPAD_A; frames(0.1, 60); xi[0].g.wButtons = 0; motors(0, 200); motors(1, 100); const int again = xi_motor[0], other = hid_motor[0];
    motors(0, 255); CHECK(xi_motor[0] > 131000, "both motors at their full level: %d", xi_motor[0]); motors(0, 200);
    cellPad_at_end(); const int end = xi_motor[0] + hid_motor[0]; motors(0, 250); frames(0.1, 60); Sleep(30);
    CHECK(one && two && !behind && !keys && again && other && !end && hid_quiet == 1 && !xi_motor[0], "motors %d and %d; another window %d; the keyboard plays %d; again %d; the end %d, and nothing after it %d", one, two, behind, keys, again, end, xi_motor[0]);
}

static void test_keyboard(void)
{
    puts("-- Windows' keyboard");
    __typeof__(s_pcfg) was = s_pcfg; s_pcfg.nkeys = 0;
    #define KEYS() (pad_cfg_default_keys(), cellPad_key_doing("GAS", 0) << 24 | cellPad_key_doing("LS_LEFT", 0) << 16 | cellPad_key_doing("PREV", 0) << 8 | cellPad_key_doing("DASH", 0))
    t_layout = 1; const unsigned fr = (unsigned)KEYS(); t_layout = 2; const unsigned dv = (unsigned)KEYS(); t_layout = 0; const unsigned us = (unsigned)KEYS(); s_pcfg = was;
    CHECK(us == 0x57415147 && fr == 0x5A514147 && dv == us, "gas, left, weapon before, dash: %.4s American, %.4s French, %.4s Dvorak (backwards)", (const char*)&us, (const char*)&fr, (const char*)&dv);
    pad_key_helpers(0); t_help_set = 0; const DWORD a = t_help[0], b = t_help[1], c = t_help[2];      /* the sweeps before had them off */
    pad_key_helpers(1); pad_key_helpers(1); const int off = !(t_help[0] & (SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY)) && !(t_help[1] & FKF_HOTKEYACTIVE) && !(t_help[2] & TKF_HOTKEYACTIVE) && (t_help[0] & SKF_AVAILABLE), sets = t_help_set;
    pad_key_helpers(0); pad_key_helpers(0); CHECK(off && sets == 3 && t_help[0] == a && t_help[1] == b && t_help[2] == c, "the shortcuts of the three helpers: off while the game is in front, afterwards as before");
    t_help[0] |= SKF_STICKYKEYSON; pad_key_helpers(1); CHECK(t_help[0] == (a | SKF_STICKYKEYSON), "somebody who uses Sticky Keys keeps them as they are"); pad_key_helpers(0); t_help[0] = a;
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0); _putenv("PAD_CONFIG=__none.cfg"); _putenv("PAD_KEYS_FILE=");
    { char t[MAX_PATH], v[MAX_PATH + 40]; GetTempPathA(sizeof t, t); snprintf(v, sizeof v, "PAD_FILE=%stest_pad_more.txt", t); _putenv(v); file(""); }
    vm_base = (uint8_t*)calloc(1, 1u << 20); cellPad_driving_hook = driving; cellPad_action_hook = action;
    cellPadInit(4); p_xi_get_state = xi_get; p_xi_set_state = xi_set;
    for (u32 p = 0; p < 4; p++) cellPadSetPortSetting(p, 0x1F);      /* as the title does */
    test_dash(); test_ports(); test_keyboard(); test_lost();
    remove(getenv("PAD_FILE"));
    puts(s_bad ? "BAD" : "test_pad_more: all right");
    return s_bad != 0;
}
