// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* input.cfg (PAD_CONFIG): deadzones, response curve, right-stick scale and invert, trigger threshold, vibration,
 * controller remap and keyboard bindings are read as written; bad values fall back to the defaults.
 *
 *   (Windows) clang-cl /nologo -I include -I runtime libs/input/tests/test_pad_config.c libs/input/pad_hid.c libs/input/pad_ps.c libs/input/pad_sim.c user32.lib /Fe:test_pad_config.exe && test_pad_config.exe
 */
#include "../cellPad.c"
#include "../pad_more.c"
#include <assert.h>
uint8_t* vm_base;
uint32_t ppu_vm_size;
int g_resv_store_active;
uint32_t g_ww_lo, g_ww_hi;
void ppu_resv_break_store(uint64_t ea) { (void)ea; }
void ps3_ww_report_inline(uint32_t a, uint64_t v, int w) { (void)a; (void)v; (void)w; }
int spu_coh_is_reserved(uint32_t a) { (void)a; return 0; }
u32 cellGcm_flip_request_count(void) { return 0; }
void spu_coh_notify_write(uint32_t a) { (void)a; }
void spu_lockline_lock(void) {}
void spu_lockline_unlock(void) {}
void ps3_at_leave(void (*f)(void)) { (void)f; }

static int approx(float a, float b) { return fabsf(a - b) < 0.002f; }

static int s_how = 1;
static int driving(void) { return s_how; }
static unsigned long long action(int a, unsigned held, u32 port)
{
    (void)held; (void)port; if (a == PAD_ACT_GAS) return CELL_PAD_CTRL_SQUARE; if (a == PAD_ACT_FIRE) return CELL_PAD_CTRL_R2; if (a == PAD_ACT_REVERSE) return 0x20ull << 16; return a == PAD_ACT_JUMP ? CELL_PAD_CTRL_L1 | CELL_PAD_CTRL_R1 : 0;
}

int main(void)
{
    /* defaults: no file */
    _putenv("PAD_CONFIG=__no_such_input.cfg");
    memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load();
    assert(s_pcfg.dz_left == 0 && s_pcfg.dz_right == 0 && s_pcfg.trig == 30 && s_pcfg.vib == 100 && s_pcfg.push == 100 && s_pcfg.light == 1 && s_pcfg.touch == 1 && !s_pcfg.keys_given);      /* the title has a deadzone of its own: test_pad_deadzones.c */
    assert(s_pcfg.nkeys == 14 && s_pcfg.mouse_stick == 1 && s_pcfg.mouse_speed == 100);      /* no driving hook: the plain map */
    { u8 k = 0; assert(pad_cfg_ps3_button("L1+R1", &k) == (CELL_PAD_CTRL_L1 | CELL_PAD_CTRL_R1) && !k);
      assert(!pad_cfg_ps3_button("L1+LS_UP", &k) && k == 0xFF); }
    cellPad_driving_hook = driving; cellPad_action_hook = action; memset(&s_pcfg, 0, sizeof s_pcfg);
    assert(cellPad_key_for(CELL_PAD_CTRL_SQUARE, 1) == 'W' && cellPad_key_for(CELL_PAD_CTRL_SQUARE, 0) == 'F' && cellPad_key_for(CELL_PAD_CTRL_R2, 1) == VK_LBUTTON);
    assert(cellPad_key_for(CELL_PAD_CTRL_CROSS, 0) == VK_RETURN && cellPad_key_for(CELL_PAD_CTRL_START, 1) == 'P');
    for (int i = 0; i < s_pcfg.nkeys; i++) { assert(s_pcfg.keys[i].key && *cellPad_key_name(s_pcfg.keys[i].key)); assert(pad_cfg_key(cellPad_key_name(s_pcfg.keys[i].key)) == s_pcfg.keys[i].key);
        for (int j = 0; j < i; j++) assert(s_pcfg.keys[i].key != s_pcfg.keys[j].key || (s_pcfg.keys[i].ctx && s_pcfg.keys[j].ctx && s_pcfg.keys[i].ctx != s_pcfg.keys[j].ctx)); }   /* one key, one meaning */
    assert(!strcmp(cellPad_pad_name_for(CELL_PAD_CTRL_CROSS, 1), "A") && !strcmp(cellPad_pad_name_for(CELL_PAD_CTRL_R2, 0), "RT"));
    /* the wheel: a press for each notch; the mouse: faster is further, and it comes to rest */
    cellPad_mouse_wheel(60); assert(!pad_wheel_down(0)); cellPad_mouse_wheel(60); assert(pad_wheel_down(0)); Sleep(60); assert(!pad_wheel_down(0)); Sleep(30); assert(!pad_wheel_down(0));
    { u8 x = 128, y = 128; pad_mouse_stick(&x, &y); unsigned long long t = pad_now_us(), n; double most = 0;      /* counts for the time that really went by: Sleep(10) is 40 ms on a busy PC */
      for (int i = 0; i < 20; i++) { Sleep(10); n = pad_now_us(); if ((n - t) * 1e-3 > most) most = (n - t) * 1e-3; cellPad_mouse_move((int)((n - t) * 15 / 10000), 0); t = n; x = y = 128; pad_mouse_stick(&x, &y); } fprintf(stderr, "slow %d\n", x); assert(x > 165 && x < 235 && y == 128);
      for (int i = 0; i < 20; i++) { Sleep(10); n = pad_now_us(); if ((n - t) * 1e-3 > most) most = (n - t) * 1e-3; cellPad_mouse_move(0, -(int)((n - t) / 100)); t = n; x = y = 128; pad_mouse_stick(&x, &y); } fprintf(stderr, "fast %d, the longest Sleep(10) %.1f ms\n", y, most); assert(y <= 2);
      for (int i = 0; i < 25; i++) { Sleep(10); x = y = 128; pad_mouse_stick(&x, &y); } assert(x == 128 && y == 128); }
    /* a view the title turns: every count once, times mouse_speed; none when the mouse has another job or a page of ours is open */
    { double c, w; s_keyboard_plays = 1; cellPad_mouse_look(&c, &w); s_pcfg.mouse_speed = 200; cellPad_mouse_move(30, -10); cellPad_mouse_move(-5, 0);
      assert(cellPad_mouse_look(&c, &w) == 1 && c == 50 && w == 45); assert(cellPad_mouse_look(&c, &w) == 1 && c == 0 && w == 0);
      cellPad_keys_off = 1; cellPad_mouse_move(30, 0); assert(cellPad_mouse_look(&c, &w) == 1 && c == 0 && w == 0); cellPad_keys_off = 0; assert(cellPad_mouse_look(&c, &w) == 1 && c == 0);
      s_pcfg.mouse_stick = 2; cellPad_mouse_move(30, 0); assert(!cellPad_mouse_look(&c, &w) && c == 0 && w == 0); s_pcfg.mouse_stick = 1; s_pcfg.mouse_speed = 100; s_keyboard_plays = 0; assert(!cellPad_mouse_look(&c, &w)); }
    { int how; assert(pad_ctx_mask(&how) == PADK_DRIVE); s_how = PAD_DRIVE_FLIES; assert(pad_ctx_mask(&how) == (PADK_DRIVE | PADK_FLY)); s_how = 0; assert(pad_ctx_mask(&how) == PADK_MENU); s_how = 1; }
    cellPad_driving_hook = NULL; cellPad_action_hook = NULL;
    assert(s_pcfg.xmap[12] == CELL_PAD_CTRL_CROSS && s_pcfg.xmap[15] == CELL_PAD_CTRL_TRIANGLE && s_pcfg.lt == CELL_PAD_CTRL_L2);
    assert(pad_stick_cfg(0, s_pcfg.dz_left, 1.0f, 0) == 128 && pad_stick_cfg(32767, s_pcfg.dz_left, 1.0f, 0) == 255 &&
           pad_stick_cfg(-32767, s_pcfg.dz_left, 1.0f, 0) == 0 && pad_stick_cfg(32767, s_pcfg.dz_left, 1.0f, 1) == 0);
    assert(pad_stick_cfg(7000, 0.24f, 1.0f, 0) == 128);              /* inside the deadzone */

    FILE* f = fopen("test_input.cfg", "w");
    fputs("# a player's settings\n"
          "deadzone_left = 10\n deadzone_right=15\ntrigger_threshold=80\nstick_curve=2.0\nsensitivity_right=50\n"
          "invert_right_y=1\nvibration=40\n"
          "pad.A=circle\npad.B = cross\npad.LT=L1\npad.Y=NONE\npad.X=LS_UP\npad.LB=dash\npad.RB=WARP   # a word of a later version: ignored\n"
          "key.W=LS_UP\nkey.s=ls_down\nkey.space=CROSS\nkey.F1=SELECT\nkey.Q=bogus\n", f);
    fclose(f);
    _putenv("PAD_CONFIG=test_input.cfg");
    memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load();
    assert(approx(s_pcfg.dz_left, 0.10f) && approx(s_pcfg.dz_right, 0.15f) && s_pcfg.trig == 80 && approx(s_pcfg.curve, 2.0f));
    assert(approx(s_pcfg.sens_right, 0.5f) && s_pcfg.invert_ry == 1 && s_pcfg.vib == 40);
    assert(s_pcfg.xmap[12] == CELL_PAD_CTRL_CIRCLE && s_pcfg.xmap[13] == CELL_PAD_CTRL_CROSS);
    assert(s_pcfg.xmap[15] == 0 && s_pcfg.xact[15] == 0 && s_pcfg.xmap[14] == 0 && s_pcfg.xact[14] == PADT_LS_UP && s_pcfg.lt == CELL_PAD_CTRL_L1 && s_pcfg.xact[8] == PADT_DASH && !s_pcfg.xact[9] && s_pcfg.xmap[9] == CELL_PAD_CTRL_R1);
    assert(s_pcfg.keys_given && s_pcfg.nkeys == 4);                        /* the bogus one is dropped */
    assert(s_pcfg.keys[0].key == 'W' && s_pcfg.keys[0].kind == PADT_LS_UP);
    assert(s_pcfg.keys[1].key == 'S' && s_pcfg.keys[1].kind == PADT_LS_DOWN);
    assert(s_pcfg.keys[2].key == VK_SPACE && s_pcfg.keys[2].btn == CELL_PAD_CTRL_CROSS);
    assert(s_pcfg.keys[3].key == VK_F1 && s_pcfg.keys[3].btn == CELL_PAD_CTRL_SELECT);
    /* curve 2: half of the way that counts in the title (past its own deadzone) -> a quarter of what it can give */
    { const short half = (short)(32767.0f * (0.10f + 0.90f * (0.2890625f + 0.7109375f * 0.5f)));
      const int v = pad_stick_cfg(half, s_pcfg.dz_left, 1.0f, 0); assert(v >= 186 && v <= 188); }
    /* right stick at 50%: full tilt gives half */
    { const int v = pad_stick_cfg(32767, s_pcfg.dz_right, s_pcfg.sens_right, 0); assert(v >= 190 && v <= 192); }

    /* out-of-range values fall back */
    f = fopen("test_input.cfg", "w"); fputs("deadzone_left=95\nstick_curve=9\nvibration=-5\ntrigger_threshold=300\ntrigger_effects=900\nlight_bar=0\ntouch_pad=camera\n", f); fclose(f);
    memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load();
    assert(s_pcfg.dz_left == 0 && approx(s_pcfg.curve, 1.0f) && s_pcfg.vib == 0 && s_pcfg.trig == 30 && s_pcfg.push == 200 && !s_pcfg.light && s_pcfg.touch == 2);
    /* to talk: T and the back button by themselves; held it talks and is no button, a short press is what it was before; in no room it is only a button */
    f = fopen("test_input.cfg", "w"); fputs("vibration=100\n", f); fclose(f); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load();
    cellPad_driving_hook = driving; memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load();
    { const u16 back = XINPUT_GAMEPAD_BACK; assert(s_pcfg.talk == back && cellPad_talk_key(1) == 'T' && cellPad_talk_key(0) == 'T' && !strcmp(cellPad_talk_button(), "BACK"));
      cellPad_talk_on = 0; assert(pad_talk_button(0, back) == back); Sleep(300); assert(pad_talk_button(0, back) == back && !s_talks[0].talks); pad_talk_button(0, 0);
      cellPad_talk_on = 1; assert(!pad_talk_button(0, back)); Sleep(300); assert(!pad_talk_button(0, back) && s_talks[0].talks && cellPad_talk_held()); assert(!pad_talk_button(0, 0) && !s_talks[0].talks); Sleep(100); assert(!pad_talk_button(0, 0));
      assert(pad_talk_button(0, back | XINPUT_GAMEPAD_A) == XINPUT_GAMEPAD_A); Sleep(60); assert(pad_talk_button(0, 0) == back); Sleep(120); assert(!pad_talk_button(0, 0)); cellPad_talk_on = 0; }
    f = fopen("test_input.cfg", "w"); fputs("talk_button=NONE\nkey.T=PAUSE\n", f); fclose(f); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load(); assert(!s_pcfg.talk && !cellPad_talk_key(1) && !*cellPad_talk_button());      /* T is his for something else */
    f = fopen("test_input.cfg", "w"); fputs("talk_button=LS\nkey.K=TALK\n", f); fclose(f); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load(); assert(s_pcfg.talk == XINPUT_GAMEPAD_LEFT_THUMB && cellPad_talk_key(1) == 'K');
    /* to look back: B and the mouse's thumb button by themselves, also in a map from before there was such a word; L3 unless he has a button for it or does not want it */
    f = fopen("test_input.cfg", "w"); fputs("vibration=100\n", f); fclose(f); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load(); assert(cellPad_key_doing("REARVIEW", 0) == 'B' && s_pcfg.rear);
    f = fopen("test_input.cfg", "w"); fputs("drive.W=GAS\nkey.K=TALK\n", f); fclose(f); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load(); assert(cellPad_key_doing("REARVIEW", 0) == 'B' && s_pcfg.nkeys == 4 + 6);
    f = fopen("test_input.cfg", "w"); fputs("drive.B=BRAKE\ndrive.MOUSE4=FIRE\nmenu.B=L1\n", f); fclose(f); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load(); assert(!cellPad_key_doing("REARVIEW", 0));      /* both are his for something else */
    f = fopen("test_input.cfg", "w"); fputs("drive.H=REARVIEW\n", f); fclose(f); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load(); assert(cellPad_key_doing("REARVIEW", 0) == 'H'); { int n = 0; for (int i = 0; i < s_pcfg.nkeys; i++) n += s_pcfg.keys[i].kind == PADT_REAR; assert(n == 1); }
    f = fopen("test_input.cfg", "w"); fputs("rear_view=0\n", f); fclose(f); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load(); assert(!cellPad_rear_default());
    f = fopen("test_input.cfg", "w"); fputs("pad.Y=REARVIEW\n", f); fclose(f); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load(); assert(!cellPad_rear_default() && !strcmp(cellPad_pad_name_doing("REARVIEW"), "Y") && !*cellPad_pad_name_doing("DASH") && !cellPad_pad_classic() && cellPad_pad_own());
    f = fopen("test_input.cfg", "w"); fputs("pad.Y=REARVIEW\npad.X=CROSS\npad.A=TALK\npad.UP=NONE\n", f); fclose(f); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load(); assert(cellPad_pad_classic() && s_pcfg.talk == XINPUT_GAMEPAD_A && !s_pcfg.xact[12]);
    { static const char* const want[16] = { "UP=NONE", "DOWN=DOWN", "LEFT=LEFT", "RIGHT=RIGHT", "START=START", "BACK=SELECT", "LS=L3", "RS=R3", "LB=L1", "RB=R1", "LT=L2", "RT=R2", "A=CROSS", "B=CIRCLE", "X=CROSS", "Y=REARVIEW" };
      char l[64]; for (int i = 0; i < 16; i++) assert(cellPad_pad_line(i, l, sizeof l) && !strcmp(l, want[i])); assert(!cellPad_pad_line(16, l, sizeof l)); }
    /* as many lines as fit, none of them for the keys that come by themselves */
    f = fopen("test_input.cfg", "w"); for (int i = 0; i < 140; i++) fprintf(f, "drive.F%d=GAS\n", i % 12 + 1); fclose(f); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load(); assert(s_pcfg.nkeys == 128 + 9 && s_pcfg.nkeys <= (int)(sizeof s_pcfg.keys / sizeof s_pcfg.keys[0]));
    remove("test_input.cfg");
    printf("test_pad_config: all passed\n");
    return 0;
}
