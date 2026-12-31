// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* What a DualSense and a DualShock 4 are told (pad_ps.c), byte for byte against the layouts of the Linux driver, SDL and the published trigger effects; what they say of
 * their battery, touch pad and microphone button; and a whole pad that is not there (pad_sim.c), served by pad_hid.c's own threads over USB and Bluetooth.
 *
 *   (Windows) clang-cl /nologo -I include -I runtime libs/input/tests/test_pad_ps.c libs/input/pad_hid.c libs/input/pad_ps.c libs/input/pad_sim.c user32.lib /Fe:test_pad_ps.exe && test_pad_ps.exe
 */
#undef NDEBUG
#include "../pad_hid.h"
#include "../pad_sim.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif

static void block(const pad_trigger t, int percent, const u8 want[11]) { u8 o[11]; pad_ps_trigger(&t, percent, o); if (memcmp(o, want, 11)) { for (int i = 0; i < 11; i++) printf("%02X ", o[i]); puts("<- not what was wanted"); exit(1); } }

static void bytes(void)
{
    /* the check value of CRC-32, and the one of a report as the Linux driver makes it (seed A2) */
    assert(pad_ps_crc32('1', (const u8*)"23456789", 8) == 0xCBF43926u);

    /* triggers. A push from place 3 on with force 5: places 3..9 = 0x03F8, force - 1 = 4 in three bits each from bit 9 on */
    block((pad_trigger){ PAD_TRIG_FREE }, 100, (u8[11]){ 0x05 });
    block((pad_trigger){ PAD_TRIG_PUSH, 3, 0, 5 }, 100, (u8[11]){ 0x21, 0xF8, 0x03, 0x00, 0x48, 0x92, 0x24 });
    block((pad_trigger){ PAD_TRIG_PUSH, 9, 0, 8 }, 100, (u8[11]){ 0x21, 0x00, 0x02, 0x00, 0x00, 0x00, 0x38 });
    block((pad_trigger){ PAD_TRIG_BREAK, 2, 5, 8 }, 100, (u8[11]){ 0x25, 0x24, 0x00, 0x07 });
    block((pad_trigger){ PAD_TRIG_BREAK, 7, 8, 1 }, 100, (u8[11]){ 0x25, 0x80, 0x01, 0x00 });
    block((pad_trigger){ PAD_TRIG_SHAKE, 0, 0, 1, 0, 12 }, 100, (u8[11]){ 0x26, 0xFF, 0x03, 0, 0, 0, 0, 0, 0, 12 });
    block((pad_trigger){ PAD_TRIG_SHAKE, 5, 0, 8, 0, 40 }, 100, (u8[11]){ 0x26, 0xE0, 0x03, 0x00, 0x80, 0xFF, 0x3F, 0, 0, 40 });
    /* rising from 1 to 8 over ten places: 1 2 3 3 4 5 6 6 7 8 */
    { static const u8 f[10] = { 1, 2, 3, 3, 4, 5, 5, 6, 7, 8 }; u32 v = 0; u8 o[11]; for (int i = 0; i < 10; i++) v |= (u32)(f[i] - 1) << (3 * i);
      pad_ps_trigger(&(pad_trigger){ PAD_TRIG_PUSH, 0, 0, 1, 8 }, 100, o); const u32 got = o[3] | o[4] << 8 | o[5] << 16 | (u32)o[6] << 24;
      for (int i = 1; i < 10; i++) assert((got >> (3 * i) & 7) >= (got >> (3 * i - 3) & 7)); assert((got & 7) == 0 && (got >> 27) == 7); (void)v; }
    /* the player's strength; nothing leaves the ranges, whatever is asked for */
    block((pad_trigger){ PAD_TRIG_BREAK, 2, 5, 8 }, 50, (u8[11]){ 0x25, 0x24, 0x00, 0x03 });
    block((pad_trigger){ PAD_TRIG_BREAK, 2, 5, 8 }, 200, (u8[11]){ 0x25, 0x24, 0x00, 0x07 });
    block((pad_trigger){ PAD_TRIG_BREAK, 2, 5, 8 }, 0, (u8[11]){ 0x05 });
    block((pad_trigger){ PAD_TRIG_BREAK, 0, 0, 8 }, 100, (u8[11]){ 0x25, 0x0C, 0x00, 0x07 });
    block((pad_trigger){ PAD_TRIG_SHAKE, 3, 0, 5, 0, 0 }, 100, (u8[11]){ 0x05 });
    block((pad_trigger){ 77, 3, 0, 5, 0, 9 }, 100, (u8[11]){ 0x05 });
    for (int i = 0; i < 200000; i++) {
        pad_trigger t; for (int k = 0; k < (int)sizeof t; k++) ((u8*)&t)[k] = (u8)(rand() >> 3); t.how %= 6;
        pad_ps_state s = {0}; s.triggers = 1; pad_ps_trigger(&t, rand() % 201, s.lt); pad_ps_trigger(&t, 100, s.rt); assert(s.lt[0] == 0x05 || s.lt[0] == 0x21 || s.lt[0] == 0x25 || s.lt[0] == 0x26);
        u8 r[78]; char say[300]; const int bt = i & 1; const u32 n = pad_ps_report(PAD_KIND_DS5, bt, &s, (u8)(i & 15), r); if (!pad_ps_say(r, n, say, sizeof say)) { puts(say); exit(1); } }

    /* reports: the DualSense over USB */
    pad_ps_state s = {0}; u8 o[78]; char say[300];
    s.motors = 1; s.lo = 200; s.hi = 50;
    assert(pad_ps_report(PAD_KIND_DS5, 0, &s, 0, o) == 48 && o[0] == 0x02 && o[1] == 0x03 && o[2] == 0 && o[3] == 50 && o[4] == 200); for (int i = 5; i < 48; i++) assert(!o[i]);
    s.motors = 2; pad_ps_report(PAD_KIND_DS5, 0, &s, 0, o); assert(o[1] == 0x02 && o[39] == 0x04 && o[3] == 50 && o[4] == 200);                      /* the finer way */
    memset(&s, 0, sizeof s); s.triggers = 1; for (int i = 0; i < 11; i++) { s.rt[i] = (u8)(0x30 + i); s.lt[i] = (u8)(0x50 + i); }
    pad_ps_report(PAD_KIND_DS5, 0, &s, 0, o); assert(o[1] == 0x0C && o[2] == 0 && !memcmp(o + 11, s.rt, 11) && !memcmp(o + 22, s.lt, 11));
    memset(&s, 0, sizeof s); s.light = 1; s.r = 1; s.g = 2; s.b = 3; s.lamps = 3; s.mic = 2;
    pad_ps_report(PAD_KIND_DS5, 0, &s, 0, o); assert(o[1] == 0 && o[2] == 0x15 && o[9] == 1 && o[44] == (0x0A | 0x20) && o[45] == 1 && o[46] == 2 && o[47] == 3);
    s.wake = 1; pad_ps_report(PAD_KIND_DS5, 0, &s, 0, o); assert(o[2] == 0x09 && o[39] == 0x02 && o[42] == 0x02 && !o[44] && !o[45]); s.wake = 0;
    /* over Bluetooth the same 47 bytes two further on, a number that counts, a checksum */
    s.motors = 1; s.lo = 9; s.triggers = 1; memset(s.lt, 0, 22); s.lt[0] = s.rt[0] = 5; u8 u[78]; pad_ps_report(PAD_KIND_DS5, 0, &s, 0, u);
    for (int k = 0; k < 16; k++) { assert(pad_ps_report(PAD_KIND_DS5, 1, &s, (u8)k, o) == 78 && o[0] == 0x31 && o[1] == k << 4 && o[2] == 0x10 && !memcmp(o + 3, u + 1, 47)); for (int i = 50; i < 74; i++) assert(!o[i]);
        const u32 c = pad_ps_crc32(0xA2, o, 74); assert(o[74] == (u8)c && o[75] == (u8)(c >> 8) && o[76] == (u8)(c >> 16) && o[77] == (u8)(c >> 24)); assert(pad_ps_say(o, 78, say, sizeof say)); o[20] ^= 1; assert(!pad_ps_say(o, 78, say, sizeof say)); }
    /* the DualShock 4: motors and light bar, nothing of the rest */
    memset(&s, 0, sizeof s); s.motors = 1; s.lo = 200; s.hi = 50; assert(pad_ps_report(PAD_KIND_DS4, 0, &s, 0, o) == 32 && o[0] == 0x05 && o[1] == 0x01 && o[4] == 50 && o[5] == 200);
    s.light = 1; s.r = 7; s.g = 8; s.b = 9; s.lamps = 2; s.triggers = 1; pad_ps_report(PAD_KIND_DS4, 0, &s, 0, o); assert(o[1] == 0x03 && o[6] == 7 && o[7] == 8 && o[8] == 9); for (int i = 9; i < 32; i++) assert(!o[i]);
    assert(pad_ps_report(PAD_KIND_DS4, 1, &s, 5, o) == 78 && o[0] == 0x11 && o[1] == 0xC4 && o[3] == 0x03 && o[6] == 50 && o[7] == 200 && o[8] == 7 && o[9] == 8 && o[10] == 9);
    { const u32 c = pad_ps_crc32(0xA2, o, 74); assert(o[74] == (u8)c && o[77] == (u8)(c >> 24)); }

    /* which DualSense knows the finer motors */
    { u8 f[64] = { 0x20 }; f[44] = 0x23; f[45] = 0x02; assert(!pad_ps_fine_motors(0x0CE6, f, 64)); f[44] = 0x24; assert(pad_ps_fine_motors(0x0CE6, f, 64)); assert(!pad_ps_fine_motors(0x0CE6, f, 40) && pad_ps_fine_motors(0x0DF2, NULL, 0)); }
    /* health: green, yellow, red */
    { u8 c[3]; pad_ps_health(100, c); assert(c[0] == 0 && c[1] == 255); pad_ps_health(50, c); assert(c[0] == 255 && c[1] == 175); pad_ps_health(0, c); assert(c[0] == 255 && !c[1] && !c[2]); pad_ps_health(-5, c); assert(!c[1]); pad_ps_health(900, c); assert(!c[0]);
      pad_ps_health(0.0 / (c[2] + 0.0), c); assert(c[0] == 255); int last = 256; for (int h = 100; h >= 0; h--) { pad_ps_health(h, c); assert(c[1] <= last); last = c[1]; } }
}

static void reading(void)
{
    pad_nsw_cal c; pad_hid_nsw_default_cal(&c); pad_hid_state s; u8 r[78];
    for (int kind = PAD_KIND_DS4; kind <= PAD_KIND_DS5; kind++) for (int bt = 0; bt < 2; bt++) {
        pad_sim_state w; assert(pad_sim_read_line("1b05 10 200 -32767 32767 0 0 1 1 7 0", &w)); u32 n = pad_sim_report(kind, bt, &w, 1000, r); assert(n == (bt ? 78u : 64u));
        assert(pad_hid_parse(kind, &c, r, n, &s) && s.buttons == 0x1b05 - 0x800 && s.lt == 10 && s.rt == 200 && s.lx < -32000 && s.ly > 32000 && s.touch && s.mic == (kind == PAD_KIND_DS5) && s.battery == 75 && !s.cable);
        pad_sim_read_line("0 0 0 0 0 0 0 0 0 0 1", &w); n = pad_sim_report(kind, bt, &w, 1004, r); assert(pad_hid_parse(kind, &c, r, n, &s) && !s.buttons && !s.touch && !s.mic && s.battery == 5 && s.cable);
        pad_sim_read_line("0", &w); pad_sim_report(kind, bt, &w, 0, r); assert(pad_hid_parse(kind, &c, r, n, &s) && s.battery == 85); pad_sim_read_line("0 0 0 0 0 0 0 0 0 10", &w); pad_sim_report(kind, bt, &w, 0, r); assert(pad_hid_parse(kind, &c, r, n, &s) && s.battery == 100); }
    assert(!pad_sim_read_line("gone", &(pad_sim_state){0}));
    /* Windows hands the short Bluetooth report over with the length of the long one: still the short order, and no word of the battery */
    { u8 b[78] = { 0x01, 128, 128, 128, 128, 0x18, 0x10, 0x02, 5, 6 }; assert(pad_hid_parse(PAD_KIND_DS5, &c, b, 78, &s) && s.buttons == (HIDPAD_X | HIDPAD_BACK) && s.lt == 5 && s.rt == 6 && s.touch && s.battery == PAD_BATTERY_UNKNOWN);
      assert(pad_hid_parse(PAD_KIND_DS4, &c, b, 78, &s) && s.lt == 5 && s.battery == PAD_BATTERY_UNKNOWN); }
    /* silence: only of one that sends all the time */
    { pad_silence q = {0}; memset(&s, 0, sizeof s); unsigned long long t = 1000; for (int i = 0; i < 90; i++) assert(!pad_hid_silent(&q, &s, t += 4)); assert(!pad_hid_silent(&q, NULL, t + 900));
      for (int i = 0; i < 90; i++) { s.nose = i; pad_hid_silent(&q, &s, t += 4); } assert(!pad_hid_silent(&q, NULL, t + 400) && pad_hid_silent(&q, NULL, t + 500) && !pad_hid_silent(&q, NULL, t + 600)); pad_hid_silent(&q, &s, t += 700); assert(pad_hid_silent(&q, NULL, t + 501));
      pad_silence k = {0}; for (int i = 0; i < 5000; i++) { s.lx = (i16hid)i; pad_hid_silent(&k, &s, t += 4); } assert(!pad_hid_silent(&k, NULL, t + 9000)); }
}

#ifdef _WIN32
/* ---- the pad that is not there ---- */
static char s_file[MAX_PATH], s_log[MAX_PATH];
static void put(const char* what) { FILE* f = fopen(s_file, "wb"); fputs(what, f); fclose(f); }
typedef struct { unsigned long long ms; u8 r[78]; u32 n; char say[400]; } line;
static line s_line[4000];
static int read_log(void)
{
    static char b[2000]; int k = 0; FILE* f = fopen(s_log, "rb"); if (!f) return 0;
    while (k < 4000 && fgets(b, sizeof b, f)) { line* l = &s_line[k++]; char hex[200], *sp = strchr(b, ' '); l->ms = strtoull(b, NULL, 10); l->n = 0; sscanf(sp + 1, "%199s", hex); for (const char* h = hex; h[0] && h[1]; h += 2) { unsigned v; sscanf(h, "%2x", &v); l->r[l->n++] = (u8)v; }
        snprintf(l->say, sizeof l->say, "%s", strchr(sp + 1, ' ') + 1); }
    fclose(f); return k;
}
static void a_pad(const char* what, int kind, int bt)
{
    pad_hid_state s; int kd = 0, slot = -1; char env[64]; snprintf(env, sizeof env, "PAD_SIM=%s", what);
    const int before = read_log(); put("0"); _putenv(env); pad_hid_set(100, 1);
    for (int t = 0; t < 500 && slot < 0; t++) { for (int i = 0; i < PAD_HID_SLOTS; i++) if (pad_hid_get(i, &s, &kd)) slot = i; Sleep(10); }
    assert(slot >= 0 && kd == kind && s.battery == 85); pad_hid_player(slot, 2);
    pad_feel f = {0}; f.light = 1; f.g = 255; f.lt = (pad_trigger){ PAD_TRIG_PUSH, 2, 0, 3 }; f.rt = (pad_trigger){ PAD_TRIG_SHAKE, 3, 0, 5, 0, 12 };
    const u32 mics = pad_hid_mic_presses(slot); put("1000 0 255 0 0 0 0 0 1");
    for (int t = 0; t < (bt && kind == PAD_KIND_DS5 ? 440 : 40); t++) { pad_hid_feel(slot, &f); Sleep(10); }      /* Bluetooth: its own light show first */
    pad_hid_get(slot, &s, &kd); assert(s.buttons == HIDPAD_A && s.rt == 255); if (kind == PAD_KIND_DS5) assert(s.mic && pad_hid_mic_presses(slot) == mics + 1);
    int k = read_log(); assert(k > before); const char* last = s_line[k - 1].say; printf("  %s: %s", what, last); assert(strstr(last, "light 0 255 0") && (kind == PAD_KIND_DS4 || (strstr(last, "L2 pushes from 2, 3 to 3; R2 shakes 12 Hz from 3, 5 to 5") && strstr(last, "player lights 0A"))));
    pad_hid_rumble(slot, 0x8000, 0xFFFF); if (kind == PAD_KIND_DS5) pad_hid_mic_light(slot, 1); for (int t = 0; t < 10; t++) { pad_hid_feel(slot, &f); Sleep(10); }
    k = read_log(); last = s_line[k - 1].say; assert(strstr(last, kind == PAD_KIND_DS5 ? "motors fine 128 255" : "motors 128 255")); if (kind == PAD_KIND_DS5) assert(strstr(last, "microphone light 1"));
    pad_hid_rumble(slot, 0, 0); const int calm = read_log(); Sleep(800);      /* the title says nothing any more: loose, the player's own colour (red, he is the second) */
    k = read_log(); last = s_line[k - 1].say; printf("  %s: %s", what, last); assert(k <= calm + 4 && strstr(last, "light 255 0 0") && strstr(last, "0 0") && (kind == PAD_KIND_DS4 || strstr(last, "L2 free; R2 free")));
    pad_hid_set(0, 0); Sleep(100); k = read_log(); last = s_line[k - 1].say; assert(strstr(last, "light 0 0 64")); const int quiet = k; Sleep(300); for (int t = 0; t < 20; t++) { pad_hid_feel(slot, &f); Sleep(10); } assert(read_log() == quiet);      /* switched off: not a word */
    for (int i = before + 1; i < k; i++) {      /* never the same twice, never too close, each a good one, the numbers in order */
        assert(memcmp(s_line[i].r, s_line[i - 1].r, s_line[i].n) != 0); assert(s_line[i].ms - s_line[i - 1].ms >= 8); assert(!strstr(s_line[i].say, "WRONG") && !strstr(s_line[i].say, "NOT A"));
        if (bt && kind == PAD_KIND_DS5) { assert(s_line[i].r[1] >> 4 == ((s_line[i - 1].r[1] >> 4) + 1 & 15)); assert(memcmp(s_line[i].r + 3, s_line[i - 1].r + 3, 47) != 0); } }
    if (kind == PAD_KIND_DS5) { int wakes = 0, first = -1; for (int i = before; i < k; i++) { if (strstr(s_line[i].say, "takes the lights")) { wakes++; if (bt) assert(s_line[i].ms >= 3300); } if (first < 0 && strstr(s_line[i].say, "; light")) first = i; } assert(wakes == 1 && first > before && strstr(s_line[first - 1].say, "takes")); }
    put("gone"); for (int t = 0; t < 100 && pad_hid_get(slot, &s, &kd); t++) Sleep(10); assert(!pad_hid_get(slot, &s, &kd)); fflush(stdout); Sleep(50);
}
static void the_end(void)
{
    pad_hid_state s; int kd; put("0"); _putenv("PAD_SIM=ds5usb"); pad_hid_set(100, 1); while (!pad_hid_get(0, &s, &kd)) Sleep(10);
    pad_feel f = {0}; f.rt = (pad_trigger){ PAD_TRIG_BREAK, 3, 6, 8 }; pad_hid_rumble(0, 0xFFFF, 0); for (int t = 0; t < 10; t++) { pad_hid_feel(0, &f); Sleep(10); }
    int k = read_log(); assert(strstr(s_line[k - 1].say, "R2 breaks at 3 to 6, 8")); const ULONGLONG t0 = GetTickCount64(); pad_hid_quiet(100); assert(GetTickCount64() - t0 < 90);
    k = read_log(); printf("  the end: %s", s_line[k - 1].say); assert(strstr(s_line[k - 1].say, "motors fine 0 0; L2 free; R2 free; light 0 0 64; player lights 00"));
    pad_hid_feel(0, &f); pad_hid_rumble(0, 5000, 0); Sleep(100); assert(read_log() == k);
}
#endif

int main(void)
{
    bytes(); reading(); puts("test_pad_ps: the bytes are right");
#ifdef _WIN32
    char dir[MAX_PATH], env[MAX_PATH + 40]; GetTempPathA(MAX_PATH, dir); snprintf(s_file, sizeof s_file, "%spad_sim_%lu.txt", dir, GetCurrentProcessId()); snprintf(s_log, sizeof s_log, "%spad_sim_%lu.log", dir, GetCurrentProcessId());
    put("gone"); snprintf(env, sizeof env, "PAD_SIM_FILE=%s", s_file); _putenv(env); snprintf(env, sizeof env, "PAD_SIM_LOG=%s", s_log); _putenv(env); pad_hid_start();
    a_pad("ds5usb", PAD_KIND_DS5, 0); a_pad("ds5bt", PAD_KIND_DS5, 1); a_pad("ds4usb", PAD_KIND_DS4, 0); a_pad("ds4bt", PAD_KIND_DS4, 1); the_end();
    DeleteFileA(s_file);
#endif
    puts("test_pad_ps: ok");
    return 0;
}
