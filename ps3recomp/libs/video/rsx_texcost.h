// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* What textures cost the render thread, by part and frame: for the [hitch] line and the frame trace (PS3_FT_TEX_PATH).
 * Included by rsx_live_draw.c only. Until 2026-12-22 one of these was timed (the decoding of a new texture), a sixth of the
 * 0.3 to 0.4 ms each new one costs; two thirds of the slow frames of a match stand in frames with new textures. */
#ifndef RSX_TEXCOST_H
#define RSX_TEXCOST_H
enum { LT_ARM,           /* write watch set on a texture's memory; second count: none */
       LT_HASH,          /* its bytes hashed; second count: found unchanged */
       LT_NEW,           /* one seen for the first time made (everything after its hash) */
       LT_REWRITTEN,     /* one whose bytes changed made again */
       LT_SHEET, LT_FILE, LT_HEAP,      /* inside those two: a sheet with our symbols, a pack's or mod's file read, 64 MB of card memory taken */
       LT_BYTES,         /* no time: KB covered by the hashes in place of us */
       LT_MOVE,          /* blocks of texture memory the game has the chip copy (rsx_moved.h); second count: textures that kept their picture */
       LT_N };
static struct { LONGLONG qpc[LT_N]; u32 n[LT_N], n2[LT_N]; } g_tc;
#define LT_BEGIN(t)  const LONGLONG t = ld_hitch_now()
#define LT_END(k, t) do { g_tc.qpc[k] += ld_hitch_now() - (t); g_tc.n[k]++; } while (0)
static void lt_hashed(u32 bytes, int same) { g_tc.n2[LT_HASH] += same != 0; g_tc.qpc[LT_BYTES] += bytes; g_tc.n[LT_BYTES]++; }
/* at a present: the parts that had anything to do, into the trace */
static void lt_trace(LONGLONG freq, uint64_t t)
{
    for (u32 k = 0; k < LT_N; k++) {
        if (!g_tc.n[k]) continue;
        const double v = k == LT_BYTES ? (double)g_tc.qpc[k] / 1024.0 : (double)g_tc.qpc[k] * 1e6 / (double)freq;
        ps3_ft_span(PS3_FT_TEX_PATH, k, (u32)(v + 0.5), (g_tc.n[k] > 0xFFFFu ? 0xFFFFu : g_tc.n[k]) | (g_tc.n2[k] > 0xFFFFu ? 0xFFFFu : g_tc.n2[k]) << 16, t, t);
    }
}
/* the same as the end of a [hitch] line */
static const char* lt_text(LONGLONG freq)
{
    static char s[460]; const double ms = 1e3 / (double)freq;
    snprintf(s, sizeof s, "; texture path ms: watch %.1f (%u) hash %.1f (%u, %.1f MB, %u unchanged) new %.1f (%u) rewritten %.1f (%u) sheets %.1f (%u) files %.1f (%u) heaps %.1f (%u) moved %.1f (%u, %u kept)",
             (double)g_tc.qpc[LT_ARM] * ms, g_tc.n[LT_ARM], (double)g_tc.qpc[LT_HASH] * ms, g_tc.n[LT_HASH], (double)g_tc.qpc[LT_BYTES] / 1048576.0, g_tc.n2[LT_HASH],
             (double)g_tc.qpc[LT_NEW] * ms, g_tc.n[LT_NEW], (double)g_tc.qpc[LT_REWRITTEN] * ms, g_tc.n[LT_REWRITTEN], (double)g_tc.qpc[LT_SHEET] * ms, g_tc.n[LT_SHEET],
             (double)g_tc.qpc[LT_FILE] * ms, g_tc.n[LT_FILE], (double)g_tc.qpc[LT_HEAP] * ms, g_tc.n[LT_HEAP], (double)g_tc.qpc[LT_MOVE] * ms, g_tc.n[LT_MOVE], g_tc.n2[LT_MOVE]);
    return s;
}
static void lt_reset(void) { memset(&g_tc, 0, sizeof g_tc); }
#endif
