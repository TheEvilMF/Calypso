// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* More than a button pressed once: every job of the pages on every kind of input: buttons, triggers and the eight directions of the sticks, once, twice quickly, two together; keys, mouse buttons and the wheel the same;
 * in the title's three layouts; driving, in menus, in the air, watching. What the title gets for each is put beside what the plain button gives (test_pad_actions.c, whose pretended devices these are).
 *
 *   (Windows) clang-cl /nologo -I include -I runtime libs/input/tests/test_pad_inputs.c libs/input/pad_hid.c libs/input/pad_ps.c libs/input/pad_sim.c user32.lib /Fe:test_pad_inputs.exe && test_pad_inputs.exe [table]
 */
#include <windows.h>
static unsigned long long t_us = 5000000;      /* the clock is ours: a wait costs nothing */
static BOOL test_qpc(LARGE_INTEGER* t) { t->QuadPart = (LONGLONG)++t_us; return TRUE; } static BOOL test_qpf(LARGE_INTEGER* t) { t->QuadPart = 1000000; return TRUE; } static void test_wait(DWORD ms) { t_us += ms * 1000ull; }
#define QueryPerformanceCounter   test_qpc
#define QueryPerformanceFrequency test_qpf
#define Sleep test_wait
#define main actions_main
#include "test_pad_actions.c"
#undef main

static void let_go(void) { memset(&xb, 0, sizeof xb); memset(t_keys, 0, sizeof t_keys); held(0); s_dash_gas[0] = 0; s_dash[0] = 0; }
static void old(void) { memset(s_talks, 0, sizeof s_talks); for (int c = 0; c < 3; c++) { for (int k = 0; k < PADI_N; k++) s_in[0][c][k].before = 0; for (int k = 0; k < PAD_VKS; k++) s_kin[c][k].before = 0; } }      /* as after a second without a press */
/* input k of the controller down or up */
static void put(int k, int down)
{
    if (k == 10) xb.bLeftTrigger = down ? 255 : 0; else if (k == 11) xb.bRightTrigger = down ? 255 : 0;
    else if (k < 16) xb.wButtons = (WORD)(down ? xb.wButtons | 1u << k : xb.wButtons & ~(1u << k));
    else { SHORT* const a[4] = { &xb.sThumbLY, &xb.sThumbLX, &xb.sThumbRY, &xb.sThumbRX }; *a[(k - 16) >> 1] = (SHORT)(!down ? 0 : k == 16 || k == 19 || k == 20 || k == 23 ? 32767 : -32767); }
}
typedef struct { unsigned b, sticks, acts, presses; int dash, talk; } Got;
static Got now_gets(int act) { Got g; g.b = held(0); g.sticks = tilt() | (stick(2) == 0 ? 1u << 18 : 0u) | (stick(2) == 255 ? 1u << 19 : 0u) | (stick(0) == 0 ? 1u << 22 : 0u) | (stick(0) == 255 ? 1u << 23 : 0u); g.acts = cellPad_acts(0); g.presses = cellPad_act_presses(0, act < 0 ? 0 : act); g.dash = s_dash_gas[0] != 0; g.talk = cellPad_talk_held(); return g; }
static const struct { const char* w; int act; unsigned b; } k_jobs[] = {      /* every job of the launcher's page for a controller while driving */
    { "GAS", PAD_ACT_GAS }, { "BRAKE", PAD_ACT_BRAKE }, { "TURN", PAD_ACT_TURN }, { "DASH", PAD_ACT_DASH }, { "TURBO", PAD_ACT_TURBO }, { "REVERSE", PAD_ACT_REVERSE }, { "REVTURBO", PAD_ACT_REVTURBO }, { "JUMP", PAD_ACT_JUMP }, { "REARVIEW", PAD_ACT_REARVIEW }, { "DETONATE", PAD_ACT_DETONATE },
    { "L3", -1, L3 }, { "LIGHTS", PAD_ACT_LIGHTS }, { "DOORS", PAD_ACT_DOORS }, { "SELECT", -1, SE }, { "START", -1, ST }, { "FIRE", PAD_ACT_FIRE }, { "SIDEARM", PAD_ACT_SIDEARM }, { "PREV", PAD_ACT_PREV }, { "NEXT", PAD_ACT_NEXT }, { "SPECIAL", PAD_ACT_SPECIAL }, { "TARGET", PAD_ACT_TARGET },
    { "UP", -1, U }, { "RIGHT", -1, R }, { "DOWN", -1, D }, { "LEFT", -1, L }, { "DROP", PAD_ACT_DROP }, { "REARFREEZE", PAD_ACT_REARFREEZE }, { "SUPERMINE", PAD_ACT_SUPERMINE }, { "ABSORB", PAD_ACT_ABSORB }, { "MAP", PAD_ACT_MAP }, { "TALK", PAD_ACT_TALK },
    { "LS_LEFT", -1, 1u << 18 }, { "LS_RIGHT", -1, 1u << 19 }, { "RS_UP", -1, 1u << 20 }, { "RS_DOWN", -1, 1u << 21 }, { "RS_LEFT", -1, 1u << 22 }, { "RS_RIGHT", -1, 1u << 23 }, { "FLYUP", PAD_ACT_FLYUP }, { "FLYDOWN", PAD_ACT_FLYDOWN } };
enum { JOBS = sizeof k_jobs / sizeof k_jobs[0] };
static unsigned want_of(int j, int l, int pad) { const int a = k_jobs[j].act; if (a < 0) return k_jobs[j].b; if (a == PAD_ACT_DASH) return k_act[PAD_ACT_GAS][l] & ~(pad ? LSU : 0u); return (unsigned)action(a, 0, 0) & ~(pad && (a == PAD_ACT_GAS || a == PAD_ACT_TURBO) ? LSU : 0u); }
static int g_table; static long g_n;
/* g = with the job, z = what is there without it: the rest of the hand */
static void judge(int j, int l, const char* in, Got g, unsigned presses, unsigned rest, int pad)
{
    unsigned w = want_of(j, l, pad); const int a = k_jobs[j].act; if (a == PAD_ACT_DASH && pad && ((l == 2 && (rest & L2)) || (l != 2 && (rest & RSD)))) w = 0;      /* driving backwards he dashes backwards: no gas */
    g_n++; const unsigned all = g.b | (g.sticks & 0xFF0000u), extra = all & ~(w | rest);
    const int ok = a == PAD_ACT_TALK ? g.talk : (all & w) == w && !extra && (a < 0 || (g.acts >> a & 1)) && (a < 0 || g.presses == presses + 1) && (a != PAD_ACT_DASH || g.dash);
    if (!ok) { if (bad++ < 40) printf("layout %d, %s on %s: buttons 0x%04X sticks 0x%X acts 0x%X presses +%u, not 0x%X (beside it 0x%X)\n", l, k_jobs[j].w, in, g.b, g.sticks, g.acts, g.presses - presses, w, rest); }
    if (g_table && !l) printf("  %-10s on %-14s -> buttons %04X sticks %02X%s%s\n", k_jobs[j].w, in, g.b, g.sticks >> 16, a == PAD_ACT_TALK ? " talks" : a >= PAD_ACT_DASH ? " and the program's own action " : "", a >= PAD_ACT_DASH && a != PAD_ACT_TALK ? s_act_names[a] : "");
}
static unsigned rest_of(int k, int l) { if (k < 16) return s_usual[k]; return 1u << k; (void)l; }

static void controller(void)
{
    char c[128], in[40]; drives[0] = 1; cellPad_talk_on = 1;
    puts("every job on every direction of a stick, on every input twice, and on pairs; three layouts");
    for (int l = 0; l < 3; l++) { layouts[0] = l; for (int j = 0; j < JOBS; j++) for (int k = 0; k < PADI_N; k++) for (int how = 0; how < 3; how++) {
        if (!how && k < 16) continue;      /* test_pad_actions.c */
        const int other = how == 2 ? (k + 7 + j) % PADI_N == k ? (k + 1) % PADI_N : (k + 7 + j) % PADI_N : 0; if (how == 2 && k >= 16 && other >= 16 && (k - 16) >> 1 == (other - 16) >> 1) continue;      /* the two ends of one axis: no hand can do that */
        if (how == 2) snprintf(in, sizeof in, "%s+%s", s_in_names[k], s_in_names[other]); else snprintf(in, sizeof in, how ? "%s*2" : "%s", s_in_names[k]);
        snprintf(c, sizeof c, "talk_button=none\nrear_view=0\npad.%s=%s\n", in, k_jobs[j].w); let_go(); cfg(c); let_go(); old(); held(0); const unsigned was = cellPad_act_presses(0, k_jobs[j].act < 0 ? 0 : k_jobs[j].act); unsigned rest = 0;
        if (how == 1) { put(k, 1); const Got f = now_gets(-1); if (k_jobs[j].act >= 0 && f.acts) { bad++; printf("%s=%s: the first press does it already\n", in, k_jobs[j].w); }
            if (k < 16 && !(f.b & s_usual[k])) { bad++; printf("%s: the first press lost its own job\n", in); } if (k >= 16 && !(f.sticks & 1u << k)) { bad++; printf("%s: the first push lost the stick: %X\n", in, f.sticks); } put(k, 0); held(0); s_dash[0] = 0; put(k, 1);
            if (k >= 16 && k < 20) rest = 1u << k; if (k < 16 && pad_goes_on(0, s_usual[k], k_jobs[j].act < 0 ? 0 : PADT_ACT + k_jobs[j].act, 0)) rest = s_usual[k]; }
        else if (how == 2) { put(k, 1); held(0); put(other, 1); rest = rest_of(k, l); if (other >= 16 && other < 20) rest |= 1u << other; }
        else { put(k, 1); }
        judge(j, l, in, now_gets(k_jobs[j].act), was, rest, 1);
        const Got h = now_gets(k_jobs[j].act); if (k_jobs[j].act >= 0 && k_jobs[j].act != PAD_ACT_TALK && !(h.acts >> k_jobs[j].act & 1)) { bad++; printf("%s=%s: does not last while it is held\n", in, k_jobs[j].w); }
        if (k_jobs[j].act >= 0 && h.presses > was + 1) { bad++; printf("%s=%s: counts twice\n", in, k_jobs[j].w); }
        if (how == 2) put(k, 0); else put(k, 0); const Got e = now_gets(k_jobs[j].act); if (k_jobs[j].act >= 0 && e.acts) { bad++; printf("%s=%s stays\n", in, k_jobs[j].w); }
        if (how == 2 && other < 16 && (e.b & s_usual[other]) && !e.dash) { bad++; printf("%s=%s: %s does its own job when the first is let go: %X\n", in, k_jobs[j].w, s_in_names[other], e.b); }
    } let_go(); }
    layouts[0] = 0; cellPad_talk_on = 0;

    puts("all pairs of the 24 inputs, both ways round");
    for (int a = 0; a < PADI_N; a++) for (int b = 0; b < PADI_N; b++) { if (a == b || (a >= 16 && b >= 16 && (a - 16) >> 1 == (b - 16) >> 1)) continue;
        snprintf(c, sizeof c, "rear_view=0\npad.%s+%s=LIGHTS\n", s_in_names[a], s_in_names[b]); let_go(); cfg(c); let_go(); old(); const u32 n = cellPad_act_presses(0, PAD_ACT_LIGHTS); put(a, 1); held(0); IS(cellPad_acts(0), 0); put(b, 1); held(0); IS(cellPad_acts(0), 1u << PAD_ACT_LIGHTS); held(0); IS(cellPad_act_presses(0, PAD_ACT_LIGHTS), n + 1); g_n++; let_go();
        IS(cellPad_acts(0), 0); put(b, 1); held(0); Sleep(PAD_NEAR_MS + 10); put(a, 1); held(0); IS(cellPad_acts(0), 0); let_go(); }

    puts("the owner's case: left stick back = reverse, B twice = reverse turbo, B alone stays the brake");
    for (int l = 0; l < 3; l++) { layouts[0] = l; cfg("pad.LS_DOWN=REVERSE\npad.B*2=REVTURBO\n"); let_go(); old(); const unsigned R_ = (unsigned)action(PAD_ACT_REVERSE, 0, 0), T_ = (unsigned)action(PAD_ACT_REVTURBO, 0, 0);
        xb.sThumbLY = -32767; unsigned h = held(0); IS(h | (tilt() & (LSD | RSD | RSU)), R_); xb.sThumbLY = -24000; xb.sThumbLX = 22000; h = held(0); IS(h | (tilt() & (LSD | RSD | RSU)), R_); IS(stick(2) > 190, 1); IS(stick(3), 128);      /* and he steers */
        xb.sThumbLX = 32767; xb.sThumbLY = -9000; h = held(0); IS(h | (tilt() & (RSD | RSU)), 0); IS(stick(3), 128); IS(stick(2), 255);      /* hard to the side, a little back: no reverse, and nothing of it for the title */
        for (int y = 32767; y > -17000; y -= 500) { xb.sThumbLY = (SHORT)y; held(0); if (cellPad_acts(0)) { bad++; printf("reverse at %d\n", y); break; } } let_go();
        { int changes = 0, on = 0; for (int i = 0; i < 40; i++) { xb.sThumbLY = (SHORT)(-18100 + (i & 1 ? 900 : -900)); held(0); const int q = cellPad_acts(0) != 0; changes += q != on; on = q; } IS(changes, 1); } let_go();      /* a hand that trembles at the point */
        xb.wButtons = 0x2000; IS(held(0), O); Sleep(60); xb.wButtons = 0; IS(held(0), 0); xb.wButtons = 0x2000; h = held(0); IS(h | (tilt() & (RSD | RSU)), T_); IS(cellPad_acts(0), 1u << PAD_ACT_REVTURBO); Sleep(500); h = held(0); IS(h | (tilt() & (RSD | RSU)), T_); xb.wButtons = 0; IS(held(0), 0); IS(cellPad_acts(0), 0);
        xb.wButtons = 0x2000; IS(held(0), O); xb.wButtons = 0; held(0); old(); xb.wButtons = 0x2000; IS(held(0), O); let_go(); old();
        xb.wButtons = 0x2000; IS(held(0), O); xb.wButtons = 0; held(0); Sleep(PAD_TWICE_MS); xb.wButtons = 0x2000; IS(held(0), O); let_go(); }      /* too slow: two brakes */
    layouts[0] = 0; old();

    puts("three presses: the third begins anew; a trigger that trembles; a dead zone that is larger than the point");
    cfg("pad.B*2=LIGHTS\npad.RT*2=DOORS\n"); { const u32 n = cellPad_act_presses(0, PAD_ACT_LIGHTS), m = cellPad_act_presses(0, PAD_ACT_DOORS); for (int i = 0; i < 5; i++) { put(13, 1); held(0); put(13, 0); held(0); } IS(cellPad_act_presses(0, PAD_ACT_LIGHTS), n + 2); let_go(); old();
        for (int i = 0; i < 20; i++) { xb.bRightTrigger = i & 1 ? 27 : 33; held(0); } IS(cellPad_act_presses(0, PAD_ACT_DOORS), m); let_go(); old(); put(11, 1); held(0); put(11, 0); held(0); put(11, 1); IS(held(0), 0); IS(cellPad_act_presses(0, PAD_ACT_DOORS), m + 1); }
    cfg("deadzone_left=70\npad.LS_UP=LIGHTS\n"); let_go(); xb.sThumbLY = 24000; held(0); IS(cellPad_acts(0), 0); xb.sThumbLY = 30000; held(0); IS(cellPad_acts(0), 1u << PAD_ACT_LIGHTS); let_go();

    puts("across a pause: goes on without a second press; pushed in the menu: nothing until it was back in the middle; menus are the usual ones");
    cfg("pad.LS_DOWN=LIGHTS\npad.LB+B=DOORS\npad.Y*2=JUMP\n"); { const u32 n = cellPad_act_presses(0, PAD_ACT_LIGHTS); xb.sThumbLY = -32767; held(0); IS(cellPad_acts(0), 1u << PAD_ACT_LIGHTS); drives[0] = 0; held(0); IS(cellPad_acts(0), 0); IS(stick(3), 255); drives[0] = 1; held(0); IS(cellPad_acts(0), 1u << PAD_ACT_LIGHTS); IS(cellPad_act_presses(0, PAD_ACT_LIGHTS), n + 1);
        let_go(); drives[0] = 0; xb.sThumbLY = -32767; held(0); drives[0] = 1; held(0); IS(cellPad_acts(0), 0); let_go(); xb.sThumbLY = -32767; held(0); IS(cellPad_acts(0), 1u << PAD_ACT_LIGHTS); let_go();
        drives[0] = 0; held(0); put(8, 1); IS(held(0), L1); put(13, 1); IS(held(0), L1 | O); let_go(); old(); put(15, 1); IS(held(0), TRI); put(15, 0); held(0); put(15, 1); IS(held(0), TRI); let_go(); drives[0] = 1; }

    puts("two together: near enough counts, too; B stays silent when LB goes first; looking back ends; L3 + R3");
    cfg("pad.LB+B=LIGHTS\npad.LS+RS=DOORS\n"); rear[0] = 1; put(13, 1); IS(held(0), O); put(8, 1); IS(held(0), L1); IS(cellPad_acts(0), 1u << PAD_ACT_LIGHTS); put(8, 0); IS(held(0), 0); let_go();
    put(6, 1); held(0); IS(cellPad_acts(0), 1u << PAD_ACT_REARVIEW); put(7, 1); IS(held(0), L3); IS(cellPad_acts(0), 1u << PAD_ACT_DOORS); let_go(); IS(held(0), 0); rear[0] = 0;

    puts("in the air and through a sight the sticks are the title's, a double press and a pair still work");
    for (int i = 0; i < 3; i++) { cfg("pad.LS_DOWN=LIGHTS\npad.B*2=DOORS\n"); drives[0] = PAD_DRIVE_CAR | (i == 0 ? PAD_DRIVE_FLIES : i == 1 ? PAD_DRIVE_AIMS : PAD_DRIVE_RIDES); xb.sThumbLY = -32767; held(0); IS(cellPad_acts(0), 0); IS(stick(3), 255); let_go(); old(); put(13, 1); held(0); put(13, 0); held(0); put(13, 1); held(0); IS(cellPad_acts(0), 1u << PAD_ACT_DOORS); let_go();
        cfg("pad.LS_DOWN=MAP\npad.LS_UP=FLYUP\n"); xb.sThumbLY = -32767; held(0); IS(cellPad_acts(0), 1u << PAD_ACT_MAP); IS(stick(3), 128); xb.sThumbLY = 32767; held(0); IS(cellPad_acts(0), 1u << PAD_ACT_FLYUP); let_go(); } drives[0] = 1;      /* what is no driving stays there, too */

    puts("the gas twice for another job: the gas goes on; two buttons of the console at once; NONE takes a line away; what cannot be is passed over; the lines for the pages");
    cfg("pad.X*2=LIGHTS\npad.LS_UP=L1+R1\npad.A*2=JUMP\npad.A*2=NONE\npad.A*3=JUMP\npad.A+A=JUMP\npad.A+=JUMP\npad.+A=JUMP\npad.*2=JUMP\npad.Q*2=JUMP\npad.LS_BACK=JUMP\npad.Y*2=DANCE\n"); IS(s_pcfg.nmore, 2); put(14, 1); IS(held(0), SQ); put(14, 0); held(0); put(14, 1); IS(held(0), SQ); IS(cellPad_acts(0), 1u << PAD_ACT_LIGHTS); let_go(); put(16, 1); IS(held(0), L1 | R1); IS(stick(3), 128); let_go();
    IS(cellPad_pad_line(16, c, sizeof c) && !strcmp(c, "X*2=LIGHTS"), 1); IS(cellPad_pad_line(17, c, sizeof c) && !strcmp(c, "LS_UP=L1+R1"), 1); IS(cellPad_pad_line(18, c, sizeof c), 0); IS(!strcmp(cellPad_pad_name_doing("LIGHTS"), "X*2") && !strcmp(cellPad_pad_name_for(L1 | R1, 1), "LS_UP"), 1);
    cfg("pad.LS_UP*2=LIGHTS\n"); let_go(); old(); put(16, 1); held(0); put(16, 0); held(0); held(0); put(16, 1); held(0); IS(cellPad_acts(0), 1u << PAD_ACT_LIGHTS); IS(s_dash[0], 0); let_go();      /* the port's own dash by the stick gives way */

    puts("two controllers at once");
    cellPad_port_drives_hook = port_drives; ds.on = 1; held(1); drives[0] = drives[1] = 1; cfg("pad.LS_DOWN=LIGHTS\npad.B*2=DOORS\n"); let_go(); ds.s.ly = -32767; held(0); held(1); IS(cellPad_acts(0), 0); IS(cellPad_acts(1), 1u << PAD_ACT_LIGHTS); ds.s.ly = 0; held(1);
    ds.s.buttons = HIDPAD_B; held(1); ds.s.buttons = 0; held(1); put(13, 1); ds.s.buttons = HIDPAD_B; held(0); held(1); IS(cellPad_acts(0), 0); IS(cellPad_acts(1), 1u << PAD_ACT_DOORS); drives[1] = PAD_DRIVE_CAR | PAD_DRIVE_FLIES; ds.s.buttons = 0; ds.s.ly = -32767; held(0); held(1); IS(cellPad_acts(1), 0); ds.s.ly = 0; let_go(); ds.on = 0; held(0); cellPad_port_drives_hook = NULL;
}

static const struct { const char* n; int vk; } k_keys[] = { { "F", 'F' }, { "SHIFT", VK_SHIFT }, { "UP", VK_UP }, { "NUM5", VK_NUMPAD5 }, { "GRAVE", 0xC0 }, { "MOUSE1", VK_LBUTTON }, { "MOUSE4", VK_XBUTTON1 }, { "WHEELUP", PADKEY_WHEELUP }, { "WHEELDOWN", PADKEY_WHEELDOWN } };
enum { KEYS_N = sizeof k_keys / sizeof k_keys[0] };
static void key(int k, int down) { const int v = k_keys[k].vk; if (v < 256) t_keys[v] = (unsigned char)down; else if (down) cellPad_mouse_wheel(v == PADKEY_WHEELUP ? 120 : -120); else for (int i = 0; i < 20; i++) held(0); }
static void keyboard(void)
{
    char c[128], in[40]; let_go(); drives[0] = 1; Sleep(1100); cfg("drive.J=GAS\n"); t_keys['J'] = 1; held(0); t_keys['J'] = 0; held(0);
    puts("every job on keys, mouse buttons and the wheel: once, twice, two together");
    for (int l = 0; l < 3; l++) { layouts[0] = l; for (int j = 0; j < JOBS; j++) for (int k = 0; k < KEYS_N; k++) for (int how = 0; how < 3; how++) {
        const int other = (k + 1 + j % (KEYS_N - 1)) % KEYS_N; if ((how == 2 && k_keys[k].vk >= 256) || (k_jobs[j].act == PAD_ACT_TALK && (k_keys[k].vk >= 256 || (how == 2 && k_keys[other].vk >= 256)))) continue;      /* the wheel cannot be held: not as the first of two, not for talking (the page says so) */
        if (how == 2) snprintf(in, sizeof in, "%s+%s", k_keys[k].n, k_keys[other].n); else snprintf(in, sizeof in, how ? "%s*2" : "%s", k_keys[k].n);
        snprintf(c, sizeof c, "mouse_stick=off\ndrive.%s=%s\ndrive.K=REARVIEW\ndrive.%s=%s\n", in, k_jobs[j].w, how ? k_keys[how == 2 ? other : k].n : "L", "MAP"); let_go(); s_wheel[0] = s_wheel[1] = 0; cfg(c); let_go(); old(); held(0); const unsigned was = cellPad_act_presses(0, k_jobs[j].act < 0 ? 0 : k_jobs[j].act); if (k_jobs[j].act == PAD_ACT_MAP && how) continue;
        if (how == 1) { key(k, 1); const Got f = now_gets(-1); IS(f.acts, 1u << PAD_ACT_MAP); key(k, 0); held(0); key(k, 1); } else if (how == 2) { key(k, 1); held(0); IS(cellPad_acts(0), 0); key(other, 1); } else key(k, 1);
        judge(j, l, in, now_gets(k_jobs[j].act), was, 0, 0); if (cellPad_acts(0) & 1u << PAD_ACT_MAP) { if (k_jobs[j].act != PAD_ACT_MAP) { bad++; printf("%s=%s: its other job, too\n", in, k_jobs[j].w); } }
        key(k, 0); const Got e = now_gets(k_jobs[j].act); if (k_jobs[j].act >= 0 && e.acts) { bad++; printf("%s=%s stays: %X\n", in, k_jobs[j].w, e.acts); } if (how == 2) key(other, 0); } }
    layouts[0] = 0;

    puts("Shift stays the turbo while Shift + F jumps; W twice: the gas goes on; the fixed keys of the menus; menus have their own; lines and names");
    cfg("drive.SHIFT=TURBO\ndrive.SHIFT+F=JUMP\ndrive.F=FIRE\ndrive.W=GAS\ndrive.W*2=LIGHTS\nmenu.ENTER*2=L1\nmenu.G*2=L1\nkey.T*2=TALK\n"); let_go(); old(); t_keys[VK_SHIFT] = 1; IS(held(0), SQ); t_keys['F'] = 1; IS(held(0), SQ | L1 | R1); t_keys[VK_SHIFT] = 0; IS(held(0), 0); t_keys['F'] = 0; held(0); t_keys['F'] = 1; IS(held(0), R2); let_go(); old();
    t_keys['W'] = 1; held(0); t_keys['W'] = 0; held(0); t_keys['W'] = 1; IS(held(0), SQ); IS(cellPad_acts(0), 1u << PAD_ACT_LIGHTS | 1u << PAD_ACT_GAS); let_go(); old();
    t_keys['T'] = 1; held(0); IS(cellPad_talk_held(), 0); t_keys['T'] = 0; held(0); t_keys['T'] = 1; held(0); IS(cellPad_talk_held(), 1); t_keys['T'] = 0; held(0); Sleep(70); IS(cellPad_talk_held(), 0); IS(!strcmp(cellPad_key_name(cellPad_talk_key(1)), "T*2"), 1);
    drives[0] = 0; held(0); old(); for (int i = 0; i < 2; i++) { t_keys[VK_RETURN] = 1; IS(held(0), X); t_keys[VK_RETURN] = 0; held(0); } t_keys['G'] = 1; IS(held(0), 0); t_keys['G'] = 0; held(0); t_keys['G'] = 1; IS(held(0), L1); let_go(); drives[0] = 1; held(0);
    { int found = 0; for (int i = 0; cellPad_key_line(i, c, sizeof c); i++) found |= !strcmp(c, "drive.SHIFT+F=JUMP") ? 1 : !strcmp(c, "drive.W*2=LIGHTS") ? 2 : 0; IS(found, 3); } IS(!strcmp(cellPad_key_name(cellPad_key_for(L1 | R1, 1)), "SHIFT+F") && !strcmp(cellPad_key_name(cellPad_key_doing("JUMP", 0)), "SHIFT+F"), 1); IS(cellPad_key_bound('F'), 1);
    puts("another window in between: what is held counts for nothing");
    old(); t_keys[VK_SHIFT] = 1; held(0); t_front = 0; t_keys['F'] = 1; held(0); t_front = 1; held(0); IS(cellPad_acts(0), 0); let_go();
}
static void watches(void)
{
    static const char* const W[15] = { "NEXT", "PREV", "CAMERA", "FREE", "DIRECTOR", "MAP", "BOARD", "NAMES", "KILLS", "PLATE", "CLEAN", "KEYS", "FAST", "UP", "DOWN" }; char c[128], in[40];
    cellPad_set_watch_hook(w_hook); cellPad_port_drives_hook = no_drive; drives[0] = PAD_DRIVE_WATCH; let_go(); Sleep(1100); xbox(1, 0, 0); xbox(0, 0, 0);
    puts("watching: every job on every input of the controller, but START");
    for (int j = 0; j < 15; j++) for (int k = 0; k < PADI_N; k++) for (int how = 0; how < 3; how++) { int other = (k + 5 + j) % PADI_N; if (other == k || other == 4) other = (k + 1) % PADI_N; if (k == 4 || (!how && k < 16) || (how == 2 && (other == 4 || (k >= 16 && other >= 16 && (k - 16) >> 1 == (other - 16) >> 1)))) continue;
        if (how == 2) snprintf(in, sizeof in, "%s+%s", s_in_names[k], s_in_names[other]); else snprintf(in, sizeof in, how ? "%s*2" : "%s", s_in_names[k]); snprintf(c, sizeof c, "watchpad.%s=%s\n", in, W[j]); let_go(); cfg(c); let_go(); old(); g_n++;
        put(k, 1); held(0); if (how == 1) { IS(w_b, k < 16 ? s_usual[k] : 0); put(k, 0); held(0); put(k, 1); held(0); } if (how == 2) { put(other, 1); held(0); }
        const unsigned rest = how == 2 && k < 16 ? s_usual[k] : 0; if ((w_b & ~rest) != (s_watch_act[j].btn & ~rest) || !(w_b & s_watch_act[j].btn) || (j == PAD_WATCH_UP && w_s[5] != 255) || (j == PAD_WATCH_DOWN && w_s[4] != 255)) { bad++; printf("watching, %s=%s: %X, not %X\n", in, W[j], w_b, s_watch_act[j].btn); }
        let_go(); IS(w_b, 0); }
    cfg("watchpad.START*2=NEXT\nwatchpad.LB+START=NEXT\nwatchpad.LS_LEFT=MAP\n"); IS(s_pcfg.nmore, 1); IS(cellPad_watch_pad_line(16, c, sizeof c) && !strcmp(c, "LS_LEFT=MAP"), 1); put(18, 1); held(0); IS(w_s[0], 128); let_go();
    puts("watching with keys"); Sleep(1100); static const char* const WK[20] = { "NEXT", "PREV", "CAMERA", "FREE", "DIRECTOR", "MAP", "BOARD", "NAMES", "KILLS", "PLATE", "CLEAN", "KEYS", "FAST", "UP", "DOWN", "FORWARD", "BACK", "LEFT", "RIGHT", "SLOW" };
    t_keys['J'] = 1; held(0); t_keys['J'] = 0; held(0); for (int j = 0; j < 20; j++) for (int how = 0; how < 3; how++) { snprintf(c, sizeof c, "watch.%s=%s\nwatch.J=NEXT\n", how == 0 ? "MOUSE3" : how == 1 ? "F*2" : "SHIFT+GRAVE", WK[j]); let_go(); cfg(c); let_go(); old(); t_keys['J'] = 1; held(0); t_keys['J'] = 0; held(0); g_n++;
        if (how == 0) t_keys[VK_MBUTTON] = 1; else if (how == 1) { t_keys['F'] = 1; held(0); IS(pad_watch_acts(0), 0); t_keys['F'] = 0; held(0); t_keys['F'] = 1; } else { t_keys[VK_SHIFT] = 1; held(0); t_keys[0xC0] = 1; } held(0); IS(pad_watch_acts(0), 1u << j); let_go(); }
    drives[0] = 1; cellPad_set_watch_hook(NULL); cellPad_port_drives_hook = NULL;
}
static void single(void)      /* the engine by itself */
{
    puts("times"); pad_in a = {0}, b = {0}; unsigned long long t = 1000;
    #define P(s, d) pad_in_step(&s, d, 1, t)
    P(a, 1); IS(pad_in_twice(&a), 0); t += 100; P(a, 0); t += PAD_TWICE_MS - 100; P(a, 1); IS(pad_in_twice(&a), 1); P(a, 0); t += 10; P(a, 1); IS(pad_in_twice(&a), 0); P(a, 0); t += PAD_TWICE_MS + 1; P(a, 1); IS(pad_in_twice(&a), 0); P(a, 0); t += 5000;
    P(b, 1); t += PAD_NEAR_MS; P(a, 1); IS(pad_in_pair(&a, &b), 1); P(a, 0); IS(b.eaten, 1); P(b, 0); IS(b.eaten, 0); t += 10; P(b, 1); IS(pad_in_twice(&b), 0); P(b, 0); t += 5000; P(b, 1); t += PAD_NEAR_MS + 1; P(a, 1); IS(pad_in_pair(&a, &b), 0); IS(pad_in_pair(&b, &a), 1);
    IS(pad_in_tilt(0, 0.54f, 0), 0); IS(pad_in_tilt(0, 0.56f, 0), 1); IS(pad_in_tilt(1, 0.40f, 0), 1); IS(pad_in_tilt(1, 0.37f, 0), 0); IS(pad_in_tilt(0, 0.70f, 0.70f), 0); IS(pad_in_tilt(0, 0.96f, 0.90f), 1);
}
int main(int n, char** v)
{
    g_table = n > 1 && !strcmp(v[1], "table");
    setvbuf(stdout, NULL, _IONBF, 0); vm_base = (uint8_t*)calloc(1, 1 << 20); ppu_vm_size = 1 << 20; _putenv("PAD_CONFIG=test_actions.cfg"); s_xi_tried = 1; p_xi_get_state = xi_get;
    cellPad_driving_hook = a_drive; cellPad_action_hook = action; cellPad_rear_hook = rears; cfg("vibration=50\n"); if (cellPadInit(4) != CELL_OK) return 1;
    single(); controller(); keyboard(); watches();
    remove("test_actions.cfg"); printf("%ld combinations of a job and an input\n", g_n); printf(bad ? "test_pad_inputs: %d WRONG\n" : "test_pad_inputs: all passed\n", bad); fflush(stdout); _exit(bad != 0);
}
