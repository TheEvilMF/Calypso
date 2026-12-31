// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* pad_hid.c: DualShock 4, DualSense and Switch Pro reports decode to the right buttons, sticks and triggers over USB and
 * Bluetooth, the motion sensor to how fast the front goes up; calibration nonsense is refused; and cellPad.c gives the pads the lowest free ports, releases a pad that
 * goes away and leaves everybody else where he is, and one that shows up twice (Steam, DS4Windows, cable and Bluetooth) plays once. What the pads are told: test_pad_ps.c.
 *
 *   (Windows) clang-cl /nologo -I include -I runtime libs/input/tests/test_pad_hid.c libs/input/pad_hid.c libs/input/pad_ps.c libs/input/pad_sim.c user32.lib /Fe:test_pad_hid.exe && test_pad_hid.exe
 */
#define pad_hid_get   test_hid_get
#define pad_hid_start test_hid_start
#include <windows.h>
static HWND test_window(void) { return (HWND)1; }      /* controllers count while the game is in front */
static DWORD test_window_pid(HWND w, DWORD* pid) { (void)w; *pid = GetCurrentProcessId(); return 1; }
#define GetForegroundWindow       test_window
#define GetWindowThreadProcessId  test_window_pid
#include "../cellPad.c"
#include "../pad_more.c"
#undef pad_hid_get
#undef pad_hid_start
#include <assert.h>
uint8_t* vm_base; uint32_t ppu_vm_size; int g_resv_store_active; uint32_t g_ww_lo, g_ww_hi;
void ppu_resv_break_store(uint64_t ea) { (void)ea; }
void ps3_ww_report_inline(uint32_t a, uint64_t v, int w) { (void)a; (void)v; (void)w; }
int spu_coh_is_reserved(uint32_t a) { (void)a; return 0; }
u32 cellGcm_flip_request_count(void) { return 0; }
void spu_coh_notify_write(uint32_t a) { (void)a; }
void spu_lockline_lock(void) {}
void spu_lockline_unlock(void) {}
void ps3_at_leave(void (*f)(void)) { (void)f; }

static struct { int on, kind; pad_hid_state s; } fake[PAD_HID_SLOTS];
int  test_hid_get(int k, pad_hid_state* o, int* kind) { if (!fake[k].on) return 0; *o = fake[k].s; *kind = fake[k].kind; return 1; }
void test_hid_start(void) {}
static int xi_on[4];
static WORD xi_b = XINPUT_GAMEPAD_A;
static DWORD WINAPI xi_get(DWORD i, XINPUT_STATE* st) { memset(st, 0, sizeof *st); if (!xi_on[i]) return ERROR_DEVICE_NOT_CONNECTED; st->Gamepad.wButtons = xi_b; return 0; }

int main(void)
{
    pad_nsw_cal c; pad_hid_state s; u8 r[78];
    pad_hid_nsw_default_cal(&c);

    /* DualShock 4, USB: left stick up-left, cross + R1, d-pad right, L2 half */
    memset(r, 0, sizeof r); r[0] = 0x01; r[1] = 0; r[2] = 0; r[3] = 128; r[4] = 255; r[5] = 0x22; r[6] = 0x02; r[8] = 128; r[9] = 255;
    assert(pad_hid_parse(PAD_KIND_DS4, &c, r, 64, &s));
    assert(s.buttons == (HIDPAD_A | HIDPAD_RB | HIDPAD_RIGHT) && s.lx < -32000 && s.ly > 32000 && s.rx == 0 && s.ry < -32000 && s.lt == 128 && s.rt == 255);
    /* the same over Bluetooth, two bytes later */
    { u8 b[78] = {0}; b[0] = 0x11; memcpy(b + 3, r + 1, 9); pad_hid_state t; assert(pad_hid_parse(PAD_KIND_DS4, &c, b, 78, &t) && !memcmp(&s, &t, sizeof s)); }
    /* every d-pad direction, and none */
    { static const u16 want[9] = { 1, 9, 8, 10, 2, 6, 4, 5, 0 };
      for (int h = 0; h < 9; h++) { r[5] = (u8)h; pad_hid_parse(PAD_KIND_DS4, &c, r, 64, &s); assert((s.buttons & 15) == want[h]); } }

    /* DualSense: triggers come before the buttons; the short Bluetooth report has the DualShock 4 order */
    memset(r, 0, sizeof r); r[0] = 0x01; r[1] = r[2] = r[3] = r[4] = 128; r[5] = 10; r[6] = 200; r[8] = 0x88; r[9] = 0x21 | 0x80;
    assert(pad_hid_parse(PAD_KIND_DS5, &c, r, 64, &s) && s.buttons == (HIDPAD_Y | HIDPAD_LB | HIDPAD_START | HIDPAD_RS) && s.lt == 10 && s.rt == 200 && !s.lx && !s.ly);
    { u8 b[78] = {0}; b[0] = 0x31; memcpy(b + 2, r + 1, 10); pad_hid_state t; assert(pad_hid_parse(PAD_KIND_DS5, &c, b, 78, &t) && !memcmp(&s, &t, sizeof s)); }
    { u8 b[10] = { 0x01, 128, 128, 128, 128, 0x18, 0x10, 0, 5, 6 }; assert(pad_hid_parse(PAD_KIND_DS5, &c, b, 10, &s) && s.buttons == (HIDPAD_X | HIDPAD_BACK) && s.lt == 5 && s.rt == 6); }

    /* Switch Pro: buttons by position (B = bottom), ZR = full trigger, sticks 12-bit with up = larger */
    memset(r, 0, sizeof r); r[0] = 0x30; r[3] = 0x04 | 0x80; r[4] = 0x02; r[5] = 0x40 | 0x02;
    { const int lx = 2048 + 1400, ly = 2048, rx = 2048 - 700, ry = 2048 + 700;
      r[6] = lx & 255; r[7] = (u8)((lx >> 8) | ((ly & 15) << 4)); r[8] = (u8)(ly >> 4);
      r[9] = rx & 255; r[10] = (u8)((rx >> 8) | ((ry & 15) << 4)); r[11] = (u8)(ry >> 4); }
    assert(pad_hid_parse(PAD_KIND_NSW, &c, r, 64, &s) && s.buttons == (HIDPAD_A | HIDPAD_START | HIDPAD_LB | HIDPAD_UP) && s.rt == 255 && !s.lt);
    assert(s.lx == 32767 && s.ly == 0 && abs(s.rx + 16383) < 3 && abs(s.ry - 16383) < 3);
    { u8 f[18]; memset(f, 0xFF, 18); pad_nsw_cal t = c; assert(!pad_hid_nsw_parse_cal(f, &t) && !memcmp(&t, &c, sizeof c)); }   /* erased flash */
    { /* left: max 1500/1400, centre 2000/2100, min 1300/1200; right: centre 2050/1950, min 1450/1350, max 1250/1550 */
      const int v[9][2] = { {1500,1400},{2000,2100},{1300,1200},{2050,1950},{1450,1350},{1250,1550} }; u8 f[18];
      for (int k = 0; k < 6; k++) { f[k*3] = v[k][0] & 255; f[k*3+1] = (u8)((v[k][0] >> 8) | ((v[k][1] & 15) << 4)); f[k*3+2] = (u8)(v[k][1] >> 4); }
      pad_nsw_cal t; assert(pad_hid_nsw_parse_cal(f, &t) && t.pos[0] == 1500 && t.centre[1] == 2100 && t.neg[1] == 1200 && t.centre[2] == 2050 && t.neg[3] == 1350 && t.pos[3] == 1550); }
    /* the front of the pad goes down with 6 radians a second: about -5640 for all three */
    { const int v = -5640, w = 5640 * 7 / 8; u8 b[78] = {0};
      b[0] = 0x01; b[13] = v & 255; b[14] = (u8)(v >> 8); assert(pad_hid_parse(PAD_KIND_DS4, &c, b, 64, &s) && s.nose == v); assert(pad_hid_parse(PAD_KIND_DS4, &c, b, 10, &s) && !s.nose);
      memset(b, 0, sizeof b); b[0] = 0x11; b[15] = v & 255; b[16] = (u8)(v >> 8); assert(pad_hid_parse(PAD_KIND_DS4, &c, b, 78, &s) && s.nose == v);
      memset(b, 0, sizeof b); b[0] = 0x01; b[16] = v & 255; b[17] = (u8)(v >> 8); assert(pad_hid_parse(PAD_KIND_DS5, &c, b, 64, &s) && s.nose == v);
      memset(b, 0, sizeof b); b[0] = 0x31; b[17] = v & 255; b[18] = (u8)(v >> 8); assert(pad_hid_parse(PAD_KIND_DS5, &c, b, 78, &s) && s.nose == v);
      memset(b, 0, sizeof b); b[0] = 0x30; for (int k = 21; k < 49; k += 12) { b[k] = w & 255; b[k + 1] = (u8)(w >> 8); } assert(pad_hid_parse(PAD_KIND_NSW, &c, b, 64, &s) && abs(s.nose - v) < 3);
      pad_flick k = {0}; assert(!pad_hid_flick(&k, v, 9000) && pad_hid_flick(&k, v, 9004) && !pad_hid_flick(&k, v, 9008) && !pad_hid_flick(&k, 0, 9012) && !pad_hid_flick(&k, v, 9400) && !pad_hid_flick(&k, v, 9404)); }
    assert(!pad_hid_parse(PAD_KIND_DS4, &c, r, 3, &s) && !pad_hid_parse(PAD_KIND_NSW, &c, (const u8*)"\x3F..........", 12, &s));

    { u8 o[4]; pad_hid_nsw_rumble(0, 0, o); assert(o[0] == 0 && o[1] == 1 && o[2] == 0x40 && o[3] == 0x40);
      int last = 1; for (int k = 1; k <= 10; k++) { pad_hid_nsw_rumble(k / 10.0, 0, o); assert(o[1] >= last && o[1] <= 0xC9); last = o[1]; } }
    assert(pad_hid_kind_of(0x054C, 0x0CE6) == PAD_KIND_DS5 && pad_hid_kind_of(0x057E, 0x2009) == PAD_KIND_NSW && !pad_hid_kind_of(0x045E, 0x02FD));

    /* a controller nobody knows: the usual order of buttons, the right stick on Z and Rz (Rx, Ry: triggers) or on Rx and Ry */
    { pad_hid_raw w; memset(&w, 0, sizeof w); w.cross = -1; w.have = 0x27; w.b[1] = w.b[5] = w.b[6] = w.b[9] = 1; w.axis[0] = -1; w.axis[1] = 1; w.axis[2] = 0.5f; w.axis[5] = -1;
      pad_hid_guess(&w, &s); assert(s.buttons == (HIDPAD_A | HIDPAD_RB | HIDPAD_START) && s.lt == 255 && !s.rt && s.lx == -32767 && s.ly == -32767 && s.rx == 16383 && s.ry == 32767);
      static const u16 want[8] = { 1, 9, 8, 10, 2, 6, 4, 5 }; for (int i = 0; i < 8; i++) { w.cross = i; pad_hid_guess(&w, &s); assert((s.buttons & 15) == want[i]); }
      memset(&w, 0, sizeof w); w.cross = -1; w.have = 0x3F; w.axis[3] = -1; w.axis[4] = 1; pad_hid_guess(&w, &s); assert(!s.lt && s.rt == 255 && !s.rx && !s.ry && !s.buttons);
      w.have = 0x1B; w.axis[3] = 1; w.axis[4] = -1; pad_hid_guess(&w, &s); assert(!s.lt && !s.rt && s.rx == 32767 && s.ry == 32767); }

    /* ports */
    _putenv("PAD_CONFIG=__none.cfg"); p_xi_get_state = xi_get;
    fake[0].on = 1; fake[0].kind = PAD_KIND_DS5; fake[0].s.buttons = HIDPAD_X;
    pad_poll_xinput();
    assert(s_host_state[0].connected && s_host_state[0].buttons == CELL_PAD_CTRL_SQUARE && cellPad_port_kind(0) == PAD_KIND_DS5 && s_host_state[0].analog_lx == 128);
    assert(!s_host_state[1].connected);
    fake[1].on = 1; fake[1].kind = PAD_KIND_NSW; pad_poll_xinput();
    assert(s_host_state[1].connected && cellPad_port_kind(1) == PAD_KIND_NSW && s_port_dev[0] == PAD_XI_SLOTS + 1);
    xi_on[0] = 1; memset(s_pad_empty_until, 0, sizeof s_pad_empty_until); pad_poll_xinput();     /* an Xbox pad comes last: the others keep their ports */
    assert(cellPad_port_kind(2) == PAD_KIND_XBOX && s_host_state[2].buttons == CELL_PAD_CTRL_CROSS && cellPad_port_kind(0) == PAD_KIND_DS5 && s_host_state[0].buttons == CELL_PAD_CTRL_SQUARE);
    fake[0].on = 0; pad_poll_xinput();                                                            /* pulled out while square is held */
    assert(!s_host_state[0].connected && !s_host_state[0].buttons && !cellPad_port_kind(0) && s_host_state[1].connected && s_host_state[2].connected);
    /* the settings and what the title is told: what the triggers are, the battery, the touch pad */
    { u16 l = 0, r2 = 0; int cable = 9; fake[0].on = 1; fake[0].s.buttons = 0; fake[0].s.battery = 45; fake[0].s.touch = 1; pad_poll_xinput(); const int p = s_port_dev[0] == PAD_XI_SLOTS + 1 ? 0 : 3; assert(s_port_dev[p] == PAD_XI_SLOTS + 1);
      assert(cellPad_feels((u32)p, &l, &r2) == (PAD_FEELS_LIGHT | PAD_FEELS_TRIGGERS) && l == CELL_PAD_CTRL_L2 && r2 == CELL_PAD_CTRL_R2 && cellPad_battery((u32)p, &cable) == 45 && !cable && cellPad_touch_presses((u32)p) == 1 && !s_host_state[p].buttons);
      assert(!cellPad_feels(1, &l, &r2) && !cellPad_feels(2, &l, &r2) && cellPad_battery(2, NULL) == -1);
      pad_poll_xinput(); assert(cellPad_touch_presses((u32)p) == 1); fake[0].s.touch = 0; pad_poll_xinput(); s_pcfg.touch = 2; fake[0].s.touch = 1; pad_poll_xinput(); assert(s_host_state[p].buttons == CELL_PAD_CTRL_SELECT && cellPad_touch_presses((u32)p) == 1);
      s_pcfg.touch = 0; pad_poll_xinput(); assert(!s_host_state[p].buttons); fake[0].s.touch = 0; s_pcfg.push = 0; assert(cellPad_feels((u32)p, NULL, NULL) == PAD_FEELS_LIGHT); s_pcfg.light = 0; assert(!cellPad_feels((u32)p, NULL, NULL)); }
    /* one pad, twice: the copy goes after three presses that came on both, the real one takes its place */
    { fake[1].on = 0; fake[0].on = 0; xi_on[0] = 1; xi_b = 0; for (int p = 0; p < 4; p++) s_port_dev[p] = 0; pad_poll_xinput(); assert(s_port_dev[0] == 1); fake[0].on = 1; fake[0].s.buttons = 0; pad_poll_xinput(); assert(s_port_dev[1] == PAD_XI_SLOTS + 1);
      for (int i = 0; i < 3; i++) { fake[0].s.buttons = HIDPAD_X; pad_poll_xinput(); Sleep(20); xi_b = XINPUT_GAMEPAD_X; pad_poll_xinput(); Sleep(20); fake[0].s.buttons = 0; xi_b = 0; pad_poll_xinput(); if (i < 2) assert(s_port_dev[0] == 1); }
      pad_poll_xinput(); assert(s_port_dev[0] == PAD_XI_SLOTS + 1 && !s_port_dev[1] && cellPad_port_kind(0) == PAD_KIND_DS5); }
    { pad_twin t = {0}; unsigned long long ms = 0; for (int i = 0; i < 50; i++) { assert(!pad_twins(&t, i & 1, 0, ms += 200)); }                 /* a second player who does nothing */
      memset(&t, 0, sizeof t); for (int i = 0; i < 20; i++) { assert(!pad_twins(&t, 1, 0, ms += 150)); assert(!pad_twins(&t, 1, 1, ms += 150)); assert(!pad_twins(&t, 0, 1, ms += 150)); assert(!pad_twins(&t, 0, 0, ms += 150)); }      /* one who does the same later */
      memset(&t, 0, sizeof t); int one = 0; for (int i = 0; i < 4; i++) { pad_twins(&t, 1, 0, ms += 5); one = pad_twins(&t, 1, 1, ms += 30); pad_twins(&t, 0, 1, ms += 90); pad_twins(&t, 0, 0, ms += 16); } assert(one);
      assert(pad_twins(&t, 2, 0, ms += 100) && pad_twins(&t, 2, 0, ms += 400) && !pad_twins(&t, 2, 0, ms += 200)); }                              /* of two minds: two controllers again */
    puts("test_pad_hid: ok");
    return 0;
}
