// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* What the sticks and the mouse come to in the title: every place of a stick through cellPad.c's own functions and then through Twisted
 * Metal's own rule (0x5C19B8, the same for all four axes: the bytes 90 to 165 are nothing). With no line in input.cfg the stick is what
 * it is on the console; "fine" counts from 8 % on, with its whole way; a slow hand on the mouse counts from its first step on.
 *
 *   (Windows) clang-cl /nologo -I include -I runtime libs/input/tests/test_pad_deadzones.c libs/input/pad_hid.c libs/input/pad_ps.c libs/input/pad_sim.c user32.lib hid.lib setupapi.lib
 */
#include "../cellPad.c"
#include "../pad_more.c"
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

static int s_bad;
#define CHECK(x, ...) do { if (!(x)) { static int here; s_bad++; if (here++ < 3) { printf("WRONG (line %d): ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static double title(int byte)      /* what the game makes of an axis */
{
    if (byte >= 90 && byte <= 165) return 0.0;
    const double x = byte / 127.5 - 1.0; return (x - (x < 0 ? -0.2890625 : 0.2890625)) * 1.4065934;
}
static int console_byte(double way) { const int v = (int)floor(127.5 + way * 127.5 + 0.5); return v < 0 ? 0 : v > 255 ? 255 : v; }      /* a DualShock 3 gives its stick's place as it is */
static double first(float dz) { for (int r = 0; r < 32768; r++) if (title(pad_stick_cfg((short)r, dz, 1.0f, 0)) > 0) return r / 32767.0; return 9; }

int main(void)
{
    const float ours24 = 7849.0f / 32767.0f; s_pcfg.curve = 1.0f;
    printf("the stick's way   on the PS3   with 24 %% before it   now (0)   FINE\n");
    for (int p = 0; p <= 100; p += 10) { const short r = (short)(p * 327.67);
        printf("%8d %%      %9.2f      %9.2f       %9.2f %9.2f\n", p, title(console_byte(p / 100.0)), title(pad_stick_cfg(r, ours24, 1, 0)), title(pad_stick_cfg(r, 0, 1, 0)), title(pad_stick_cfg(r, PAD_DZ_FINE, 1, 0))); }
    printf("counts from      %9.1f %%    %9.1f %%     %9.1f %% %7.1f %%\n", 100 * 38.5 / 127.5, 100 * first(ours24), 100 * first(0), 100 * first(PAD_DZ_FINE));
    CHECK(first(0) > 0.29 && first(0) < 0.31, "0 begins at %.3f", first(0)); CHECK(first(PAD_DZ_FINE) >= 0.08 && first(PAD_DZ_FINE) < 0.082, "FINE begins at %.3f", first(PAD_DZ_FINE)); CHECK(first(ours24) > 0.45, "the old one");

    /* every place of the stick: the same as on the console to two steps of a byte; the right way round, also for up and down (turned); never backwards */
    for (int c = 0; c < 4; c++) {
        static const float curve[4] = { 1.0f, 1.5f, 2.5f, 0.5f }; s_pcfg.curve = curve[c]; double was[2] = { -2, -2 };
        for (int r = -32768; r < 32768; r++) {
            const double way = r / 32767.0; const u8 n = pad_stick_cfg((short)r, 0, 1, 0), f = pad_stick_cfg((short)r, PAD_DZ_FINE, 1, 0); const double tn = title(n), tf = title(f), up = title(pad_stick_cfg((short)r, PAD_DZ_FINE, 1, 1)), upn = title(pad_stick_cfg((short)r, 0, 1, 1));
            if (!c) CHECK(fabs(tn - title(console_byte(way))) < 0.03, "place %.3f: %.3f, on the console %.3f", way, tn, title(console_byte(way)));
            CHECK(tn >= was[0] - 1e-9 && tf >= was[1] - 1e-9, "place %.3f goes back", way); was[0] = tn; was[1] = tf;
            CHECK(tf * way >= 0 && up * way <= 0 && tn * way >= 0 && upn * way <= 0, "place %.3f: the wrong way round (%d, %d)", way, n, f);
            CHECK(fabs(way) < 0.0799 ? tf == 0 : fabs(way) < 0.0801 || tf != 0, "FINE at %.4f: %.3f", way, tf);
            CHECK(fabs(way) < 0.289 ? tn == 0 : fabs(way) < 0.46 || tn != 0, "curve %.1f moves the title's own deadzone: %.3f at %.3f", s_pcfg.curve, tn, way);
            if (!c && fabs(way) > 0.1) CHECK(fabs(fabs(tf) - (fabs(way) - 0.08) / 0.92) < 0.02 || fabs(way) > 1, "FINE at %.3f: %.3f", way, tf); }
        CHECK(title(pad_stick_cfg(32767, 0, 1, 0)) > 0.98 && title(pad_stick_cfg(-32767, 0, 1, 0)) < -0.98 && title(pad_stick_cfg(32767, PAD_DZ_FINE, 1, 0)) > 0.98 && title(pad_stick_cfg(-32768, PAD_DZ_FINE, 1, 0)) < -0.98, "not all the way"); }
    /* all the way is 0 and 255 on both sticks, both axes, the middle 128, one step of a byte after the other: every deadzone, every curve, INVERT too. As a controller of XInput gives
     * it, and as a DualShock 4 does through pad_hid.c (one byte an axis). The robot's rule (0x0008BBE0): the tilt times 255 as a whole number, / 255, squared, is 0.99 or more */
    { static const float dzs[] = { 0, PAD_DZ_FINE, 0.05f, 0.12f, 0.24f, 0.5f, 0.9f }, curves[] = { 0.2f, 0.5f, 1, 1.5f, 2.5f, 5 };
      for (unsigned d = 0; d < sizeof dzs / sizeof dzs[0]; d++) for (unsigned c = 0; c < sizeof curves / sizeof curves[0]; c++) for (int inv = 0; inv < 2; inv++) {
        memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load(); s_pcfg.dz_left = s_pcfg.dz_right = dzs[d]; s_pcfg.curve = curves[c]; s_pcfg.invert_ry = inv;
        int was[4] = { -1, -1, -1, -1 };
        for (int raw = -32768; raw < 32768; raw += raw > 32000 || raw < -32000 || (raw > -300 && raw < 300) ? 1 : 7) {
            XINPUT_GAMEPAD g; memset(&g, 0, sizeof g); g.sThumbLX = g.sThumbLY = g.sThumbRX = g.sThumbRY = (SHORT)raw; pad_from_gamepad(0, &g, 1, 0);
            const PadHostState* h = &s_host_state[0]; const int v[4] = { h->analog_lx, 255 - h->analog_ly, h->analog_rx, inv ? h->analog_ry : 255 - h->analog_ry };      /* all of them growing with raw; the turned ones' middle is 127 here */
            for (int a = 0; a < 4; a++) { const int turned = a == 1 || (a == 3 && !inv), mid = turned ? 127 : 128;
                if (raw <= -32767) CHECK(v[a] == 0, "axis %d, all the way down or left: %d (deadzone %.2f, curve %.1f)", a, v[a], dzs[d], curves[c]);
                if (raw == 32767) CHECK(v[a] == 255, "axis %d, all the way up or right: %d (deadzone %.2f, curve %.1f)", a, v[a], dzs[d], curves[c]);
                if (!raw) CHECK(v[a] == mid, "axis %d in the middle: %d", a, turned ? 255 - v[a] : v[a]);
                if (was[a] >= 0) CHECK(v[a] >= was[a] && (v[a] - was[a] <= 1 || curves[c] < 1 /* steep where it begins */ || (dzs[d] < 0 && (was[a] == mid || v[a] == mid)) /* FINE leaves the middle past the title's own deadzone */), "axis %d jumps from %d to %d at %d (deadzone %.2f, curve %.1f)", a, was[a], v[a], raw, dzs[d], curves[c]);
                was[a] = v[a]; } }
        for (int b = 0; b < 256; b++) { pad_nsw_cal cal; pad_hid_nsw_default_cal(&cal); u8 rep[64] = { 0x01, (u8)b, (u8)b, (u8)b, (u8)b, 8 }; pad_hid_state s; if (!pad_hid_parse(PAD_KIND_DS4, &cal, rep, 64, &s)) { CHECK(0, "no report"); break; }
            XINPUT_GAMEPAD g; memset(&g, 0, sizeof g); g.sThumbLX = s.lx; g.sThumbLY = s.ly; g.sThumbRX = s.rx; g.sThumbRY = s.ry; pad_from_gamepad(0, &g, 1, 0); const PadHostState* h = &s_host_state[0]; const int ry = inv ? 256 - h->analog_ry : h->analog_ry;
            if (b == 0 || b == 128 || b == 255) CHECK(h->analog_lx == b && h->analog_ly == b && h->analog_rx == b && (inv && b != 128 ? h->analog_ry == 255 - b : ry == b), "a DualShock 4's %d: %d %d %d %d", b, h->analog_lx, h->analog_ly, h->analog_rx, h->analog_ry);
            if (!dzs[d] && curves[c] == 1 && !inv) CHECK(abs(h->analog_lx - b) < 2 && abs(h->analog_ly - b) < 2 && abs(h->analog_rx - b) < 2 && abs(ry - b) < 2, "a DualShock 4's %d comes out as %d %d %d %d", b, h->analog_lx, h->analog_ly, h->analog_rx, ry); }
      }
      memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load();
      for (int b = 0; b < 256; b++) { const int whole = (int)(fabs(title(b)) * 255.0 + 1e-3); const double q = (whole / 255.0) * (whole / 255.0); CHECK((q >= 0.99) == (b == 0 || b == 255), "the robot at %d: %.4f", b, q); } }

    /* the right stick's speed: half of it is half in the game with FINE */
    s_pcfg.curve = 1.0f; { const double h = title(pad_stick_cfg(32767, PAD_DZ_FINE, 0.5f, 0)); CHECK(h > 0.48 && h < 0.52, "half speed: %.3f", h); }

    /* the mouse: from the first step on, both ways, and the same amount in the game as the hand gives */
    printf("the mouse, of its full tilt:");
    for (int m = 2; m <= 100; m++) { const double a = m / 100.0, r = title(pad_mouse_byte(a, 0)), l = title(pad_mouse_byte(a, 1)), before = title((u8)(128.0 + 127.0 * (0.24 + 0.76 * a)));
        if (m == 2 || m == 4 || m == 7 || m == 10 || m == 50 || m == 100) printf("  %d %%: %.3f (before %.3f)", m, r, before);
        CHECK(r > 0 && l < 0 && fabs(r - a) < 0.02 && fabs(l + a) < 0.02, "mouse %d %%: %.3f %.3f", m, r, l); }
    printf("\n"); CHECK(pad_mouse_byte(0, 0) == 128 && pad_mouse_byte(0, 1) == 128 && pad_mouse_byte(1, 0) == 255 && pad_mouse_byte(1, 1) == 0, "the mouse at rest and at its fastest");
    /* riding something that flies: the stick the other way round, 255 - x */
    for (int m = 2; m <= 100; m++) CHECK(title(255 - pad_mouse_byte(m / 100.0, 0)) < 0 && title(255 - pad_mouse_byte(m / 100.0, 1)) > 0, "riding %d %%", m);

    /* what a player's file says stays; without a word in it the new default */
    static const struct { const char* text; float l, r; } files[] = { { "", 0, 0 }, { "# deadzone_left=24\n# deadzone_right=24\nvibration=50\n", 0, 0 }, { "deadzone_left=24\ndeadzone_right=24\n", 0.24f, 0.24f },
        { "deadzone_left=fine\ndeadzone_right=12\n", PAD_DZ_FINE, 0.12f }, { "deadzone_left=FINE   # a note\n", PAD_DZ_FINE, 0 }, { "deadzone_left=95\ndeadzone_right=-3\n", 0, 0 }, { "deadzone_left=0\n", 0, 0 } };
    _putenv("PAD_CONFIG=test_dz.cfg");
    for (unsigned i = 0; i < sizeof files / sizeof files[0]; i++) {
        FILE* f = fopen("test_dz.cfg", "w"); fputs(files[i].text, f); fclose(f); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load();
        CHECK(fabsf(s_pcfg.dz_left - files[i].l) < 1e-4f && fabsf(s_pcfg.dz_right - files[i].r) < 1e-4f, "file %u: %.2f %.2f", i, s_pcfg.dz_left, s_pcfg.dz_right); }
    remove("test_dz.cfg"); _putenv("PAD_CONFIG=__no_such.cfg"); _putenv("PAD_DEADZONE=24"); memset(&s_pcfg, 0, sizeof s_pcfg); pad_cfg_load(); CHECK(fabsf(s_pcfg.dz_left - 0.24f) < 1e-4f, "PAD_DEADZONE"); _putenv("PAD_DEADZONE=");
    printf("test_pad_deadzones: %d wrong\n", s_bad); return s_bad != 0;
}
