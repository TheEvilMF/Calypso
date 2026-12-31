// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* What rsx_careful.h decides, without a game and without a card: by the note file, the card, its driver, LD_CAREFUL, Linux. Windows only.
 *   clang-cl /nologo /I libs/video libs/video/tests/test_rsx_careful.c     then run it in an empty folder */
#include <windows.h>
#include <dxgi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned int u32;
static struct { char text[320]; unsigned vendor, device; unsigned long long driver; } g_rsx_card;
#include "rsx_careful.h"
static int s_wine, s_store = 1, s_bad;
static int ld_store_dir(char* dir, size_t size) { snprintf(dir, size, "."); return s_store; }
static int ld_wine(void) { return s_wine; }

static void put(const char* line) { FILE* f = fopen("careful.txt", "w"); if (f) { fputs(line, f); fclose(f); } }
static void is(const char* what, u32 have, u32 want) { if (have != want) s_bad++; fprintf(stderr, "%s %s: 0x%X%s\n", have == want ? "[PASS]" : "[FAIL]", what, have, have == want ? "" : " is wrong"); }
static u32 start(unsigned vendor, unsigned device, unsigned long long driver, const char* by_hand)      /* a start of the program: its words */
{
    memset(&g_careful, 0, sizeof g_careful); _putenv_s("LD_CAREFUL", by_hand); g_rsx_card.vendor = 0; (void)(ld_careful() & LC_RECORD);      /* asked before there is a device, as the renderer does */
    g_rsx_card.vendor = vendor; g_rsx_card.device = device; g_rsx_card.driver = driver; ld_careful_open(); return ld_careful();
}
int main(void)
{
    const unsigned long long d1 = 0x0020000014010BB8ull, d2 = d1 + 1u; const u32 free3 = LC_LISTS | LC_STATES | LC_BOUNDS, waits = free3 | LC_WAITS, all = waits | LC_COUNTS;
    remove("careful.txt"); _putenv_s("LD_FAIL_DEVICE", ""); _putenv_s("LD_CAREFUL_NOTE", "");
    is("another maker's card, no note", start(0x10DE, 1, d1, ""), 0);
    is("  its driver was replaced: not noted", (u32)ld_careful_lost(DXGI_ERROR_DEVICE_REMOVED), 0); is("  reset for another program: not noted", (u32)ld_careful_lost(DXGI_ERROR_DEVICE_RESET), 0);
    is("  still the usual way", start(0x10DE, 1, d1, ""), 0);
    is("  it hung: noted", (u32)ld_careful_lost(DXGI_ERROR_DEVICE_HUNG), 1); is("  next start: what costs nothing", start(0x10DE, 1, d1, ""), free3);
    is("  LD_CAREFUL=none goes before the note", start(0x10DE, 1, d1, "none"), 0); is("  and notes nothing", (u32)ld_careful_lost(DXGI_ERROR_DEVICE_HUNG), 0); is("  the note is still there", start(0x10DE, 1, d1, ""), free3);
    is("  another driver: it stays", start(0x10DE, 1, d2, ""), free3); is("  another card: the usual way", start(0x10DE, 2, d1, ""), 0);
    start(0x10DE, 1, d2, ""); is("  hung again: noted", (u32)ld_careful_lost(DXGI_ERROR_DEVICE_HUNG), 1); is("  next start: waits as well", start(0x10DE, 1, d1, ""), waits);
    is("  hung again: noted", (u32)ld_careful_lost(DXGI_ERROR_DEVICE_HUNG), 1); is("  next start: all", start(0x10DE, 1, d1, ""), all);
    is("  and again: nothing more to do", (u32)ld_careful_lost(DXGI_ERROR_DRIVER_INTERNAL_ERROR), 0); is("  it stays at all", start(0x10DE, 1, d1, ""), all);
    is("by hand: waits", start(0x10DE, 1, d1, "waits"), LC_WAITS); is("by hand: all", start(0x10DE, 1, d1, "all"), all); is("by hand: all,record", start(0x10DE, 1, d1, "all,record"), all | LC_RECORD);
    is("by hand: lists", start(0x10DE, 1, d1, "lists"), LC_LISTS);
    remove("careful.txt"); is("an AMD card, no note: what costs nothing", start(0x1002, 0x7590, d1, ""), free3); is("  its driver was replaced: not noted", (u32)ld_careful_lost(DXGI_ERROR_DEVICE_REMOVED), 0);
    is("  none", start(0x1002, 0x7590, d1, "none"), 0); s_wine = 1; is("  on Linux: the usual way", start(0x1002, 0x7590, d1, ""), 0); s_wine = 0;
    start(0x1002, 0x7590, d1, ""); is("  hung: noted", (u32)ld_careful_lost(DXGI_ERROR_DEVICE_HUNG), 1); is("  next start: waits as well", start(0x1002, 0x7590, d1, ""), waits);
    is("  another driver: it stays", start(0x1002, 0x7590, d2, ""), waits); is("  another AMD card: what costs nothing", start(0x1002, 0x73FF, d1, ""), free3); start(0x1002, 0x7590, d2, "");
    is("  hung again: noted", (u32)ld_careful_lost(DXGI_ERROR_DEVICE_HUNG), 1); is("  next start: all", start(0x1002, 0x7590, d1, ""), all); is("  and again: nothing more to do", (u32)ld_careful_lost(DXGI_ERROR_DEVICE_HUNG), 0);
    static const char* const broken[] = { "", "\n", "v1", "v1 step 2", "v1 step 9 10DE:0001 driver 32.0.5121.3000", "v2 step 1 10DE:0001 driver 32.0.5121.3000", "v1 step -1 10DE:0001 driver 32.0.5121.3000", "v1 step 1 10DE:000", "\xFF\xFE" "v1 step 1" };
    for (int i = 0; i < 9; i++) { put(broken[i]); char t[64]; snprintf(t, sizeof t, "a note that is not one, %d", i); is(t, start(0x10DE, 1, d1, ""), i == 4 ? all : 0); }
    s_store = 0; put("v1 step 1 10DE:0001 driver 32.0.5121.3000\n"); is("nothing is kept: the usual way", start(0x10DE, 1, d1, ""), 0); is("  and nothing is noted", (u32)ld_careful_lost(DXGI_ERROR_DEVICE_HUNG), 0); s_store = 1;
    is("a card taken away in a test: the note is not looked at", (_putenv_s("LD_FAIL_DEVICE", "100"), start(0x10DE, 1, d1, "")), 0); is("  and nothing is noted", (u32)ld_careful_lost(DXGI_ERROR_DEVICE_REMOVED), 0);
    _putenv_s("LD_CAREFUL_NOTE", "own.txt"); remove("own.txt"); start(0x10DE, 1, d1, ""); is("  but in a note of its own", (u32)ld_careful_lost(DXGI_ERROR_DEVICE_REMOVED), 1); is("  which counts then", start(0x10DE, 1, d1, ""), free3);
    remove("own.txt"); remove("careful.txt"); fprintf(stderr, "%d wrong\n", s_bad); return s_bad != 0;
}
