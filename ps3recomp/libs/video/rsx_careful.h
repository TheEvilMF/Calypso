// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - a graphics card that stops answering: what the renderer then leaves out, by hand (LD_CAREFUL) or by itself
 *
 * Players with AMD cards (RX 6600, RX 6650 XT, RX 9060 XT) were thrown out with DEVICE_HUNG half a minute to a minute after the start, in the menus and in
 * matches. The cause is not known. In all seven logs a frame went to the card in many lists; the two runs in which it went in two held (2026-12-24).
 * Each word goes round one thing that ordinary games seldom do, by a way that is in this program anyway; the speed is not the same.
 *   lists   a frame is handed to the card in two pieces, the picture and the window, not in many (LD_SUBMIT_DRAWS=0): costs next to nothing
 *   waits   that, and it is waited for before the next one is recorded (LD_PRESENT_NOWAIT=0): costs a third to a half of the pictures a second
 *   states  a picture goes back to "target" right behind each draw that reads it (LD_OPT_OFF=23)
 *   bounds  the depth bounds test is made by the pixel programs, not by the card (LD_DEPTH_BOUNDS=2)
 *   counts  no occlusion queries: nothing of a lamp or of the sun counts as seen, so there are no lens flares (until 1.1.3 all of it
 *           counted as seen, and they shone through walls)
 *   record  Windows' record of the commands is off (DRED): then a crash log says less, so it is not part of "all"
 *   all     all of them but record;  none  nothing, whatever the card and the note say
 *
 * Without LD_CAREFUL the program decides, by steps:
 *   0  the usual way
 *   1  lists, states: what costs next to nothing. An AMD card with AMD's own driver (on Linux it is another one) begins here (LD_CAREFUL_AMD).
 *      Not bounds: on AMD cards it puts stripes into the light (three players with 1.1.4 to 1.1.6; gone with states,lists, 2026-12-27). Not seen on an NVIDIA card
 *   2  bounds and waits as well
 *   3  counts as well
 * When a card went away, a note beside the shaders says so, and the next start goes one step further. The note belongs to the card: it stays through a
 * new driver and a new version, for a step that holds is worth more than the speed. Back: LD_CAREFUL=none, or without the note; and with a higher
 * LD_CAREFUL_EDITION, raised when the cause is found and cured.
 * Tests: LD_CAREFUL_NOTE=<file> is the note then. A card taken away by LD_FAIL_DEVICE is noted only there: the next tests with this program are to run as always.
 *        RSX_CARD_AS=<vendor>:<device> (hexadecimal): the program takes the card for that one (rsx_d3d12_device.h).
 */
#ifndef RSX_CAREFUL_H
#define RSX_CAREFUL_H
#include "rsx_store.h"
static int ld_store_dir(char* dir, size_t size);      /* rsx_shaders.h */
static int ld_wine(void);                             /* rsx_wine.h */

#define LD_CAREFUL_EDITION 1
enum { LC_BOUNDS = 1, LC_COUNTS = 2, LC_WAITS = 4, LC_STATES = 8, LC_RECORD = 16, LC_LISTS = 32, LC_N = 6 };
#define LD_CAREFUL_AMD 1      /* the step an AMD card begins with; 0: it is played as every other one until it stops */
static const char* const g_careful_word[LC_N] = { "bounds", "counts", "waits", "states", "record", "lists" };
static const u32 g_careful_step[] = { 0, LC_LISTS | LC_STATES, LC_LISTS | LC_STATES | LC_BOUNDS | LC_WAITS, LC_LISTS | LC_STATES | LC_BOUNDS | LC_WAITS | LC_COUNTS };
#define LD_CAREFUL_STEPS 3
static struct { int read, by_hand, step; u32 words; char card[96], note[RSX_STORE_PATH]; } g_careful;

static void ld_careful_say(const char* why)
{
    if (g_careful.by_hand) fprintf(stderr, "[careful]"); else fprintf(stderr, "[careful] step %d of %d:", g_careful.step, LD_CAREFUL_STEPS);
    for (u32 i = 0; i < LC_N; i++) if (g_careful.words >> i & 1u) fprintf(stderr, " %s", g_careful_word[i]);
    fprintf(stderr, "%s: %s\n", g_careful.words ? "" : " nothing", why);
}
static u32 ld_careful(void)
{
    if (!g_careful.read) {
        const char* e = getenv("LD_CAREFUL"); g_careful.read = 1; if (!e || !*e) return 0;
        g_careful.by_hand = 1; if (strstr(e, "all")) g_careful.words = g_careful_step[LD_CAREFUL_STEPS];
        for (u32 i = 0; i < LC_N; i++) if (strstr(e, g_careful_word[i])) g_careful.words |= 1u << i;
        ld_careful_say("LD_CAREFUL says so");
    }
    return g_careful.words;
}
/* The device is there, nothing is made with it yet: what is known about this card? */
static void ld_careful_open(void)
{
    (void)ld_careful(); if (g_careful.by_hand) return;
    const unsigned long long d = g_rsx_card.driver; char dir[RSX_STORE_PATH - 32]; if (!g_rsx_card.vendor) return;
    snprintf(g_careful.card, sizeof g_careful.card, "%04X:%04X driver %u.%u.%u.%u", g_rsx_card.vendor, g_rsx_card.device, (u32)(d >> 48), (u32)(d >> 32) & 0xFFFFu, (u32)(d >> 16) & 0xFFFFu, (u32)d & 0xFFFFu);
    const char* const own = getenv("LD_CAREFUL_NOTE");
    if (own && *own) snprintf(g_careful.note, sizeof g_careful.note, "%s", own); else if (!getenv("LD_FAIL_DEVICE") && ld_store_dir(dir, sizeof dir)) snprintf(g_careful.note, sizeof g_careful.note, "%s\\careful.txt", dir);
    char line[160] = ""; int v = 0, step = 0, at = 0; FILE* f = g_careful.note[0] ? fopen(g_careful.note, "r") : NULL;
    if (f) { if (!fgets(line, sizeof line, f)) line[0] = 0; fclose(f); line[strcspn(line, "\r\n")] = 0; }
    const int noted = sscanf(line, "v%d step %d %n", &v, &step, &at) >= 2 && at && v == LD_CAREFUL_EDITION && step > 0 && !strncmp(line + at, g_careful.card, 10);
    const int first = g_rsx_card.vendor == 0x1002u && !ld_wine() ? LD_CAREFUL_AMD : 0; if (!noted || step < first) step = first;
    g_careful.step = step < LD_CAREFUL_STEPS ? step : LD_CAREFUL_STEPS; g_careful.words = g_careful_step[g_careful.step];
    ld_careful_say(noted ? "this card has stopped answering before (careful.txt beside the shaders; LD_CAREFUL=none plays the usual way)"
                 : step ? "an AMD card: some of them stopped answering when played the usual way (LD_CAREFUL=none)"
                        : "the usual way (for a card that stops answering: LD_CAREFUL=all, or some of bounds,counts,lists,waits,states,record)");
}
/* The card went away: the next start goes one step further. 1 = noted. Only when it hung or its driver broke down: a driver that was replaced, or a
 * laptop that changed to its other card, says nothing about the way it was played (LD_FAIL_DEVICE stands for a card that hung). */
static int ld_careful_lost(HRESULT why)
{
    if (g_careful.by_hand || !g_careful.note[0]) return 0;
    if (why != DXGI_ERROR_DEVICE_HUNG && why != DXGI_ERROR_DRIVER_INTERNAL_ERROR && !getenv("LD_FAIL_DEVICE")) return 0;
    const int step = g_careful.step < LD_CAREFUL_STEPS ? g_careful.step + 1 : LD_CAREFUL_STEPS; FILE* const f = fopen(g_careful.note, "w"); if (!f) return 0;
    const int ok = fprintf(f, "v%d step %d %s\n", LD_CAREFUL_EDITION, step, g_careful.card) > 0; if (fclose(f) || !ok) return 0;
    fprintf(stderr, "[careful] noted for the next start: step %d for %s\n", step, g_careful.card); fflush(stderr);
    return step > g_careful.step;
}
#endif
