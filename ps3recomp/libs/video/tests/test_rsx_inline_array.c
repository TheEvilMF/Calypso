// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* INLINE_ARRAY streams of every length: one as long as a page of text (Twisted Metal's description of the NUKE mode, over 64 KB) arrives
 * whole at the sink; one over the cap is not delivered at all, not its tail either, is counted once, and the next draw is drawn again.
 *   clang -O1 -I libs/video -I include -o t.exe libs/video/tests/test_rsx_inline_array.c libs/video/rsx_dispatch.c && t.exe */
#include "rsx_dispatch.h"
#include <stdio.h>
#include <stdlib.h>

static u32 g_bytes, g_calls, g_ends, g_wrong;
static void on_inline(void* u, const rsx_dispatch* r, const u8* d, u32 n)
{
    (void)u; (void)r; g_calls++; g_bytes = n;
    for (u32 i = 0; i + 4u <= n; i += 4u)
        if ((((u32)d[i] << 24) | ((u32)d[i + 1] << 16) | ((u32)d[i + 2] << 8) | d[i + 3]) != 0xA5000000u + i / 4u) g_wrong++;
}
static void on_end(void* u, const rsx_dispatch* r) { (void)u; (void)r; g_ends++; }

static int one(rsx_dispatch* r, u32 words, u32 calls, u32 dropped)
{
    g_bytes = g_calls = g_ends = g_wrong = 0;
    rsx_dispatch_method(r, 0x1808, 5);
    for (u32 i = 0; i < words; i++) rsx_dispatch_method(r, 0x1818, 0xA5000000u + i);
    rsx_dispatch_method(r, 0x1808, 0);
    const int ok = g_calls == calls && g_bytes == (calls ? words * 4u : 0u) && !g_wrong && g_ends == 1u && r->inline_dropped == dropped;
    printf("%s %u bytes: delivered %u time(s), %u bytes, %u wrong words, lost so far %u\n", ok ? "ok  " : "FAIL", words * 4u, g_calls, g_bytes, g_wrong, r->inline_dropped);
    return !ok;
}
int main(void)
{
    rsx_dispatch* r = (rsx_dispatch*)calloc(1, sizeof *r); rsx_dispatch_sink s = {0}; s.inline_array = on_inline; s.end = on_end;
    if (!r) return 1;
    rsx_dispatch_init(r, &s);
    const u32 max = RSX_DSP_INLINE_MAX_BYTES / 4u; int bad = 0;
    bad += one(r, 24, 1, 0); bad += one(r, 16384, 1, 0); bad += one(r, 16385, 1, 0); bad += one(r, 25000, 1, 0); bad += one(r, max, 1, 0);
    bad += one(r, max + 1u, 0, 1); bad += one(r, 2u * max + 100u, 0, 2); bad += one(r, 24, 1, 2);
    puts(bad ? "FAILED" : "all right"); free(r); return bad != 0;
}
