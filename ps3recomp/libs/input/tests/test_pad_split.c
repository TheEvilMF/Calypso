// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* cellPad_keyboard_player: the keyboard with the mouse as player 1, the controllers from port 1 on. What the title reads (cellPadGetInfo2, cellPadGetData), whose motors turn, what a button does
 * that is held across the change, controllers that come and go in the menus and in a match, and the way back.
 *
 *   (Windows) clang-cl /nologo -I include -I runtime libs/input/tests/test_pad_split.c libs/input/pad_hid.c libs/input/pad_ps.c libs/input/pad_sim.c user32.lib /Fe:test_pad_split.exe && test_pad_split.exe
 */
#define pad_hid_get    test_hid_get
#define pad_hid_start  test_hid_start
#define pad_hid_rumble test_hid_rumble
#include <windows.h>
static HWND test_window(void) { return (HWND)1; }
static DWORD test_window_pid(HWND w, DWORD* pid) { (void)w; *pid = GetCurrentProcessId(); return 1; }
static u_char key[256]; static SHORT WINAPI test_key(int k) { return key[k & 255] ? (SHORT)0x8000 : 0; }
#define GetForegroundWindow       test_window
#define GetWindowThreadProcessId  test_window_pid
#define GetAsyncKeyState          test_key
#include "../cellPad.c"
#include "../pad_more.c"
#undef pad_hid_get
#undef pad_hid_start
#undef pad_hid_rumble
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
static int turns[PAD_HID_SLOTS]; void test_hid_rumble(int k, u16 l, u16 r) { turns[k] = l || r; }
static DWORD WINAPI xi_none(DWORD i, XINPUT_STATE* st) { (void)i; (void)st; return ERROR_DEVICE_NOT_CONNECTED; }
static int match, lost = -1; static int a_match(void) { return match; } static int a_lost(u32 p) { if (!match) return 0; lost = (int)p; return 1; }

enum { EA = 0x10000, X = CELL_PAD_CTRL_CROSS, SQ = CELL_PAD_CTRL_SQUARE, ST = CELL_PAD_CTRL_START };
static unsigned pads(void) { Sleep(4); cellPadGetInfo2((CellPadInfo2*)EA); unsigned m = 0; for (int i = 0; i < 4; i++) m |= (vm_read32(EA + 8 + 4 + 4 * i) & 1u) << i; assert(vm_read32(EA + 4) == (m & 1) + (m >> 1 & 1) + (m >> 2 & 1) + (m >> 3 & 1)); return m; }
static unsigned held(u32 port) { Sleep(4); cellPadGetData(port, (CellPadData*)EA); return !vm_read32(EA) ? 0 : (unsigned)vm_read16(EA + 4 + 2 * CELL_PAD_BTN_OFFSET_DIGITAL1) | (unsigned)vm_read16(EA + 4 + 2 * CELL_PAD_BTN_OFFSET_DIGITAL2) << 8; }
static void motor(u32 port, int on) { vm_write8(EA, 0); vm_write8(EA + 1, on ? 200 : 0); cellPadSetActDirect(port, (CellPadActParam*)EA); Sleep(30); }
static void look(const char* s) { puts(s); fflush(stdout); }

static int drives; static int a_drive(void) { return drives; } static unsigned long long an_action(int a, unsigned ms, u32 port) { (void)ms; return a == PAD_ACT_GAS ? SQ : 0; }
static int page; static unsigned pads_(void) { if (page) cellPad_page_asks((u32)page); return pads(); }      /* the title with a page on top that takes the buttons of these ports */
static unsigned asks(u32 port) { if (page) cellPad_page_asks((u32)page); return held(port); }
static void tap_ms(int ms) { for (int i = 0; i < ms / 5; i++) { asks(0); asks(1); } }
static void more(void)
{
    enum { O = CELL_PAD_CTRL_CIRCLE }; cellPad_driving_hook = a_drive; cellPad_action_hook = an_action; cellPad_config_reload(); for (int i = 0; i < PAD_HID_SLOTS; i++) { fake[i].on = 0; memset(&fake[i].s, 0, sizeof fake[i].s); } memset(key, 0, sizeof key);

    look("the controller has chosen the match; the first W in it counts, and one held since the menu does not");
    drives = 0; match = 0; fake[0].on = 1; fake[0].kind = PAD_KIND_XBOX; pads(); key[VK_RETURN] = 1; held(0); key[VK_RETURN] = 0; held(0); Sleep(1050); fake[0].s.buttons = HIDPAD_A; held(0); fake[0].s.buttons = 0; held(0);
    assert(!s_keyboard_plays); match = drives = 1; held(0); Sleep(1050); held(0); key['W'] = 1; held(0); { int on = 0; for (int i = 0; i < 20; i++) { held(0); on |= s_host_state[0].buttons || s_host_state[0].analog_ly != 128 || s_host_state[0].analog_ry != 128; } assert(on); }
    drives = 0; held(0); drives = 1; held(0); held(0); assert(!s_host_state[0].buttons && s_host_state[0].analog_ly == 128 && s_host_state[0].analog_ry == 128); key['W'] = 0; held(0); key['W'] = 1; held(0); assert(s_host_state[0].buttons || s_host_state[0].analog_ly != 128 || s_host_state[0].analog_ry != 128); key['W'] = 0; held(0);

    look("keyboard and one controller: player 2's is gone, player 1 works his pause menu, with the mouse too");
    match = 0; drives = 0; assert(cellPad_keyboard_player(1)); match = drives = 1; fake[0].s.buttons = HIDPAD_X; held(1); assert(held(1) == SQ); fake[0].on = 0; fake[0].s.buttons = 0; for (int i = 0; i < 12; i++) held(1);
    assert(pads() == 1 && cellPad_stands_for() == -1); page = 2; assert(pads_() == 1);      /* while player 1 drives his keys are his car's */
    key[VK_RETURN] = 1; drives = 0; assert(pads_() == 3 && cellPad_stands_for() == 1); assert(!asks(1) && !asks(0));      /* held since before: nothing */
    key[VK_RETURN] = 0; tap_ms(20); key[VK_RETURN] = 1; { const unsigned b = asks(1); assert(b && !asks(0)); } key[VK_RETURN] = 0; tap_ms(20);
    key[VK_ESCAPE] = 1; assert(asks(1)); key[VK_ESCAPE] = 0; tap_ms(20); cellPad_press = X; assert(asks(1) == X && !asks(0)); cellPad_press = 0; assert(!asks(1));

    look("he is back: both can work it; what is held when it closes says nothing");
    fake[0].on = 1; tap_ms(20); fake[0].s.buttons = HIDPAD_B; assert(asks(1) == O); fake[0].s.buttons = 0; tap_ms(20); key[VK_ESCAPE] = 1; assert(asks(1) && !asks(0));
    page = 0; Sleep(170); assert(!held(0) && !held(1) && cellPad_stands_for() == -1); key[VK_ESCAPE] = 0; held(0); drives = 1; held(0); fake[0].s.buttons = HIDPAD_X; assert(held(1) == SQ && !held(0)); fake[0].s.buttons = 0; held(1);

    look("his page while his controller is there: nobody else's; the match's own words are the title's affair");
    drives = 0; page = 2; key[VK_ESCAPE] = 1; tap_ms(20); assert(!asks(1) && asks(0) && cellPad_stands_for() == -1); cellPad_press = X; assert(!(asks(1) & X) && (asks(0) & X)); cellPad_press = 0; key[VK_ESCAPE] = 0; page = 1; tap_ms(20); cellPad_press = X; assert(asks(0) == X && !asks(1)); cellPad_press = 0; tap_ms(20);

    look("player 1 has a page of his own beside it: it stays his");
    fake[0].on = 0; page = 1; asks(0); page = 2; for (int i = 0; i < 6; i++) { cellPad_page_asks(1); asks(1); } key[VK_ESCAPE] = 1; cellPad_page_asks(1); asks(0); assert(asks(0) && !asks(1)); key[VK_ESCAPE] = 0; page = 0; Sleep(170); held(0);

    look("the way out while he is gone: quit by player 1, the main menu, one player; both are player 1");
    page = 2; tap_ms(20); assert(cellPad_stands_for() == 1); key[VK_ESCAPE] = 1; assert(asks(1)); key[VK_ESCAPE] = 0; tap_ms(20); page = 0; match = 0; assert(!cellPad_keyboard_player(0) && cellPad_stands_for() == -1 && pads() == 1);
    fake[1].on = 1; fake[1].kind = PAD_KIND_DS4; assert(pads() == 1 && cellPad_controllers() == 1); fake[1].s.buttons = HIDPAD_Y; for (int i = 0; i < 4; i++) held(0); fake[1].s.buttons = 0; held(0); Sleep(1050); fake[1].s.buttons = HIDPAD_X; assert(held(0) == SQ && !held(1)); fake[1].s.buttons = 0; held(0);
    Sleep(1050); key[VK_RETURN] = 1; held(0); assert(held(0)); key[VK_RETURN] = 0; held(0);

    look("another controller is plugged in between, the first one stays away: quit, one player");
    fake[0].on = 1; fake[1].on = 0; pads(); Sleep(5); assert(cellPad_keyboard_player(1)); match = 1; fake[0].on = 0; pads(); fake[2 % PAD_HID_SLOTS].on = 1; fake[2 % PAD_HID_SLOTS].kind = PAD_KIND_DS4; assert(pads() == 3 && cellPad_controllers() == 1);      /* it is player 2's now */
    match = 0; assert(!cellPad_keyboard_player(0) && pads() == 1 && cellPad_controllers() == 1); fake[2 % PAD_HID_SLOTS].on = 0; pads();

    look("two controllers, no keyboard player: 2 is gone, 1 works his menu; 1 is gone, the keyboard and 2 do");
    fake[0].on = fake[1].on = 1; assert(pads() == 3); match = drives = 1; fake[0].s.buttons = fake[1].s.buttons = HIDPAD_X; Sleep(1050); held(0); held(1); fake[0].s.buttons = fake[1].s.buttons = 0; held(0); assert(!s_keyboard_plays);
    fake[1].on = 0; for (int i = 0; i < 12; i++) held(1); drives = 0; page = 2; assert(pads_() == 3); fake[0].s.buttons = HIDPAD_B; assert(asks(1) == O && !asks(0)); fake[0].s.buttons = 0; tap_ms(20);
    fake[1].on = 1; tap_ms(20); page = 0; Sleep(170); held(0); drives = 1; fake[1].s.buttons = HIDPAD_X; assert(held(1) == SQ); fake[1].s.buttons = 0; held(1);
    fake[0].on = 0; for (int i = 0; i < 12; i++) held(0); drives = 0; page = 1; tap_ms(20); assert(cellPad_stands_for() == 0); fake[1].s.buttons = HIDPAD_B; assert(asks(0) == O && !asks(1)); fake[1].s.buttons = 0; tap_ms(20); key[VK_ESCAPE] = 1; assert(asks(0)); key[VK_ESCAPE] = 0; tap_ms(20);
    fake[0].on = 1; page = 0; Sleep(170); held(0); assert(cellPad_stands_for() == -1 && pads() == 3);

    look("three and four: the last one left works the page of any other");
    if (PAD_HID_SLOTS >= 4) { fake[2].on = fake[3].on = 1; assert(pads() == 15); fake[1].on = fake[2].on = 0; pads(); page = 4; assert(pads_() & 4); fake[3].s.buttons = HIDPAD_B; assert(asks(2) == O && !asks(3)); fake[3].s.buttons = 0; tap_ms(1050); fake[0].s.buttons = HIDPAD_B; assert(asks(2) == O); fake[0].s.buttons = 0; page = 0; Sleep(170); held(0); for (int i = 1; i < 4; i++) fake[i].on = 0; pads(); }

    look("one player whose only controller dies: the keyboard and the mouse at once");
    fake[1].on = 0; pads(); drives = 1; fake[0].s.buttons = HIDPAD_X; Sleep(1050); held(0); assert(!s_keyboard_plays); fake[0].s.buttons = 0; held(0); fake[0].on = 0; lost = -1; for (int i = 0; i < 10; i++) held(0); assert(lost == 0 && s_keyboard_plays);      /* the first eight reports are his START */
    { double c, w; cellPad_mouse_look(&c, &w); cellPad_mouse_move(30, 0); assert(cellPad_mouse_look(&c, &w) == 1 && c == 30); }
    for (int i = 0; i < 12; i++) held(0); drives = 0; page = 1; tap_ms(20); key[VK_ESCAPE] = 1; assert(asks(0)); key[VK_ESCAPE] = 0; tap_ms(20); cellPad_press = X; assert(asks(0) == X); cellPad_press = 0; assert(cellPad_prompt_kind() == PAD_KIND_NONE);
}

/* The button to talk (talk_button) across ports: a controller that goes while it is held says nothing more, whoever else still plays; with cellPad_talk_arrows it and an arrow are the title's. */
static void talks(void)
{
    enum { SEL = CELL_PAD_CTRL_SELECT, RI = CELL_PAD_CTRL_RIGHT }; cellPad_driving_hook = a_drive; drives = 0; match = 0; page = 0; for (int i = 0; i < PAD_HID_SLOTS; i++) { fake[i].on = 0; memset(&fake[i].s, 0, sizeof fake[i].s); } memset(key, 0, sizeof key); pads();
    look("to talk: two controllers, the one that talks goes away"); cellPad_talk_on = 1;
    fake[0].on = fake[1].on = 1; fake[0].kind = PAD_KIND_DS5; fake[1].kind = PAD_KIND_NSW; assert(pads() == 3); match = drives = 1;
    fake[0].s.buttons = HIDPAD_BACK; held(0); assert(!cellPad_talk_held()); Sleep(300); held(0); assert(cellPad_talk_held());
    fake[0].on = 0; for (int i = 0; i < 100; i++) held(1); assert(!cellPad_talk_held()); fake[0].s.buttons = 0; fake[0].on = 1; pads(); held(0);

    look("to talk: with an arrow it is the title's, when the title wants that"); fake[1].on = 0; pads(); match = drives = 0; Sleep(1050);
    cellPad_talk_arrows = 0; fake[0].s.buttons = HIDPAD_BACK; held(0); fake[0].s.buttons = HIDPAD_BACK | HIDPAD_RIGHT; assert(held(0) == RI); fake[0].s.buttons = 0; held(0); Sleep(120); assert(!held(0));
    cellPad_talk_arrows = 1; for (int late = 0; late < 2; late++) {      /* late: he talks already */
        int alone = 0, both = 0, arrow = 0; fake[0].s.buttons = HIDPAD_BACK; assert(!held(0)); if (late) { Sleep(300); held(0); } assert(cellPad_talk_held() == late);
        fake[0].s.buttons = HIDPAD_BACK | HIDPAD_RIGHT; for (int i = 0; i < 60; i++) { if (i == 2) fake[0].s.buttons = 0; /* a short tap */ const unsigned b = held(0); alone += b == SEL && !both; both += b == (SEL | RI); arrow += b == RI; assert(!cellPad_talk_held()); }
        assert(alone && both && !arrow && !held(0)); }
    fake[0].s.buttons = HIDPAD_RIGHT; assert(held(0) == RI); fake[0].s.buttons |= HIDPAD_BACK; assert(held(0) == RI); Sleep(300); assert(held(0) == RI && cellPad_talk_held()); fake[0].s.buttons = 0; held(0);      /* an arrow from before is no such pair */
    fake[0].s.buttons = HIDPAD_BACK; held(0); fake[0].s.buttons = 0; assert(held(0) == SEL); Sleep(120); assert(!held(0)); cellPad_talk_arrows = cellPad_talk_on = 0;
}

int main(void)
{
    vm_base = (uint8_t*)calloc(1, 1 << 20); ppu_vm_size = 1 << 20; _putenv("PAD_CONFIG=__none.cfg"); s_xi_tried = 1; p_xi_get_state = xi_none;
    cellPad_match_hook = a_match; cellPad_lost_hook = a_lost;
    fake[0].on = 1; fake[0].kind = PAD_KIND_DS5; assert(cellPadInit(4) == CELL_OK);

    look("one controller, as ever: both are player 1, the one used last");
    assert(pads() == 1 && cellPad_controllers() == 1 && !cellPad_keyboard_player(-1));
    fake[0].s.buttons = HIDPAD_A; assert(held(0) == X && !held(1)); assert(cellPad_port_kind(0) == PAD_KIND_DS5);

    look("split screen is chosen with the controller's button, which is still down");
    assert(cellPad_keyboard_player(1) == 1 && cellPad_keyboard_player(-1) == 1);
    assert(pads() == 3 && cellPad_controllers() == 1); assert(!held(0) && !held(1));      /* it chose the row, it says nothing on the next page */
    fake[0].s.buttons = 0; held(1); fake[0].s.buttons = HIDPAD_X; assert(held(1) == SQ && !held(0));
    key[VK_RETURN] = 1; assert(held(0) & ST); assert(held(1) == SQ); key[VK_RETURN] = 0; fake[0].s.buttons = 0; assert(!held(0) && !held(1));
    assert(cellPad_port_kind(0) == PAD_KIND_NONE && cellPad_port_kind(1) == PAD_KIND_DS5 && cellPad_prompt_kind() == PAD_KIND_DS5);
    fake[0].s.lx = 32767; held(1); assert(s_host_state[1].analog_lx == 255 && s_host_state[0].analog_lx == 128); fake[0].s.lx = 0;

    look("the motors: player 2's only");
    motor(0, 1); assert(!turns[0]); motor(1, 1); assert(turns[0]); motor(1, 0); assert(!turns[0]);

    look("the mouse stays with player 1, whatever the controller does");
    { double c, w; fake[0].s.buttons = HIDPAD_Y; held(1); Sleep(4); held(0); cellPad_mouse_look(&c, &w); cellPad_mouse_move(30, 0); assert(cellPad_mouse_look(&c, &w) == 1 && c == 30); assert(s_keyboard_plays); fake[0].s.buttons = 0; held(1); }

    look("unplugged in the menus and back, without a word");
    fake[0].on = 0; assert(pads() == 1 && lost == -1 && !cellPad_controllers()); fake[0].on = 1; assert(pads() == 3 && cellPad_port_kind(1) == PAD_KIND_DS5);

    look("unplugged in the match: START for player 2 once, he is told; the keyboard goes on; back on his port");
    match = 1; fake[0].s.buttons = HIDPAD_A; held(1); fake[0].on = 0; key[VK_RETURN] = 1;
    { int start = 0; for (int i = 0; i < 12; i++) { start += held(1) == ST; assert(held(0) & ST); } assert(lost == 1 && start >= 1 && start <= 4); } key[VK_RETURN] = 0;
    assert(pads() == 1); fake[0].on = 1; fake[0].s.buttons = 0; assert(pads() == 3); fake[0].s.buttons = HIDPAD_X; assert(held(1) == SQ && !held(0));
    lost = -1; key[VK_ESCAPE] = 0; motor(1, 1); assert(turns[0]);

    look("a second controller is plugged in in the match: player 3's port");
    fake[1].on = 1; fake[1].kind = PAD_KIND_NSW; assert(pads() == 7 && cellPad_port_kind(2) == PAD_KIND_NSW && held(1) == SQ);
    fake[0].on = 0; pads(); for (int i = 0; i < 12; i++) held(1); assert(pads() == 5); fake[0].on = 1; assert(pads() == 7 && cellPad_port_kind(1) == PAD_KIND_DS5);      /* everybody else stays where he is */

    look("back in the main menu: one player with both again, a held button says nothing, the motors stand");
    match = 0; assert(cellPad_keyboard_player(0) == 0); Sleep(30); assert(!turns[0]); assert(pads() == 3 && cellPad_port_kind(1) == PAD_KIND_NSW && !held(0) && !held(1));
    fake[0].s.buttons = 0; held(0); Sleep(1000); fake[0].s.buttons = HIDPAD_X; assert(held(0) == SQ && !held(1) && cellPad_port_kind(0) == PAD_KIND_DS5);

    look("two controllers and the keyboard: three players; four controllers: no place for it");
    fake[0].s.buttons = 0; assert(cellPad_keyboard_player(1) == 1 && pads() == 7 && cellPad_controllers() == 2); assert(cellPad_keyboard_player(0) == 0 && pads() == 3);
    for (int i = 2; i < 4 && i < PAD_HID_SLOTS; i++) { fake[i].on = 1; fake[i].kind = PAD_KIND_DS4; } if (PAD_HID_SLOTS >= 4) { assert(pads() == 15); assert(cellPad_keyboard_player(1) == 0 && pads() == 15 && cellPad_port_kind(3) == PAD_KIND_DS4); }

    look("the last one is pulled out while the keyboard is a player, then the way back: nothing is left on port 1");
    for (int i = 1; i < PAD_HID_SLOTS; i++) fake[i].on = 0; pads(); assert(cellPad_keyboard_player(1) == 1); fake[0].on = 0; assert(pads() == 1 && cellPad_keyboard_player(0) == 0 && pads() == 1);
    fake[0].on = 1; assert(pads() == 1 && cellPad_controllers() == 1);
    more(); talks(); puts("test_pad_split: ok"); fflush(stdout); return 0;
}
