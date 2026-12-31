// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The physics' time, for frame rates the console never had. BCUS98106 1.06. Hooks: tools/post_lift.py, GROUPS['floor'].
 *
 * Parts of the level that move (the roller coaster, trains, lifts) are bodies the game drives: before each step of the physics it
 * works out where a part has to be at the end of this frame and gives it the speed that brings it there in this frame's time. The
 * step then takes another time, a smoothed one: last step + 0.1 x (this frame - last step). At 30 fps the two are close. At 120 to
 * 165 fps one long frame makes the next ten or twenty steps two to nine times longer than the time the speeds were worked out for:
 * the parts fly past their places, get a higher speed back, and at 20 ft from its place a part is put there with the speed it has,
 * which nothing changes any more. It stays at some 2,000 ft/s; a step of the physics looks for everything on the way of such a body
 * and takes longer than the time it covers, which makes the next one longer still: whole minutes at 1 to 3 fps (seen on maps 1 and 3,
 * 2026-12-20 and 21). The same smoothing let every car leap 35 to 580 ms ahead after a stutter.
 *
 * TM_PHYS_DT=0: as the console does it.
 */
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "tm_test_env.h"
#include "ppu_recomp.h"

namespace {
bool on() { static const bool v = [] { const char* e = tm_test_env("TM_PHYS_DT"); return !e || atoi(e) != 0; }(); return v; }
float f32(uint32_t a) { const uint32_t u = vm_read32(a); float f; memcpy(&f, &u, 4); return f; }
unsigned s_whole;       /* steps that took their frame's whole time since the last line of TM_PHYS_STATS */
}

/* Before the smoothing: f1 = the last step's time, f2 = this frame's, f3 = how much of the difference counts. A frame of more than a
 * tick (1/60 s) that is far longer than the last step counts whole and at once, and so does the return to short ones. Frames within a
 * tick are smoothed as ever: up to there the smoothing neither gains time nor makes a step twice as long as its frame, and without it
 * the ordinary unevenness of 120 to 165 fps (4 ms, 8 ms, ...) would be seen in every moving thing. */
void tm_phys_dt(ppu_context* ctx)
{
    const double last = ctx->fpr[1], now = ctx->fpr[2], more = now > last ? now : last, less = now > last ? last : now;
    if (on() && more > 1.0 / 60.0 && more > 1.5 * less) { ctx->fpr[3] = 1.0; s_whole++; }
}
/* Before a part is put where it belongs without being driven there (r3 = its body): the speed it has is left as it is. The console's
 * 30 fps could leave 600 ft/s at most (20 ft in a frame); a part with more has it from the overshoot above and stops here. */
void tm_part_put(ppu_context* ctx)
{
    const uint32_t v = (uint32_t)ctx->gpr[3] + 0x1B0u;      /* speed, and at +0x10 the spin */
    const float x = f32(v), y = f32(v + 4), z = f32(v + 8), s = x * x + y * y + z * z;
    if (!on() || s <= 600.0f * 600.0f) return;
    for (uint32_t i = 0; i < 0x20u; i += 4) vm_write32(v + i, 0);
    static int said; if (said++ < 8) { fprintf(stderr, "[physics] a moving part of the level had %.0f ft/s: stopped\n", __builtin_sqrtf(s)); fflush(stderr); }
}
extern "C" {
unsigned tm_phys_whole(void) { const unsigned n = s_whole; s_whole = 0; return n; }
/* For TM_PHYS_STATS: how many parts of the level move, and the fastest one's speed. The game's table: 0x14 bytes each, the body at +8. */
float tm_parts_fastest(int* moving)
{
    const uint32_t n = vm_read32(0x00F3EEACu); float best = 0; *moving = 0;
    for (uint32_t i = 0; i < n && n <= 256u; i++) {
        const uint32_t b = vm_read32(0x011CADE8u + 0x14u * i + 8u); if (b < 0x30000000u || b >= 0x60000000u) continue;
        const float x = f32(b + 0x1B0u), y = f32(b + 0x1B4u), z = f32(b + 0x1B8u), s = x * x + y * y + z * z;
        *moving += s > 1.0f; if (s > best) best = s; }
    return __builtin_sqrtf(best);
}
}

/* ---- Loose pieces of an explosion (up to 512, 4 s each).
 * The game slows each piece in the air and pulls it down by hand, once a frame, and wakes it for both. So none ever comes to rest: Havok lets
 * one that lies still fall asleep and the game wakes it a frame later, and every step of the physics works on all of them, 9 us each. A piece
 * that Havok has put to sleep is left alone here: it gets the place it lies at and nothing else. Whoever touches it wakes it, as ever. Two
 * things Havok does not tell a sleeper: that what it lies on begins to move (a lift), and that it is gone (a wall that breaks). Both are looked
 * for here, and the game's own function wakes the piece as before.
 * TM_DEBRIS_SLEEP=0: as the console does it; =ab: in turn (TM_AB). */
void func_000FB370_lifted(ppu_context* ctx);
extern "C" int tm_ab_phase(void);
namespace {
constexpr uint32_t PIECES = 0x010F8D80u, PIECE = 0x250u;
struct Bed { uint32_t body, on; } s_bed[512];      /* what a sleeping piece lies on: the sum of its neighbours' addresses */
unsigned s_asleep;
bool pieces_sleep() { static const int v = [] { const char* e = getenv("TM_DEBRIS_SLEEP"); return !e ? 1 : *e == 'a' ? 2 : atoi(e) != 0; }(); return v == 2 ? tm_ab_phase() != 0 : v != 0; }
bool lies_still(uint32_t piece, uint32_t body)
{
    const uint32_t island = vm_read32(body + 0xCCu), i = (piece - PIECES) / PIECE;
    if (!island || i >= 512u) return false;
    Bed& bed = s_bed[i];
    if (vm_read32(island + 0x24u) >> 12 & 3u) { bed.body = 0; return false; }       /* awake */
    const uint32_t list = vm_read32(body + 0x60u), n = vm_read32(body + 0x64u); uint32_t on = n;
    if (!n || n > 64u) return false;
    for (uint32_t k = 0; k < n; k++) {
        const uint32_t other = vm_read32(list + 8u * k + 4u) - 0x10u; on += other;
        if (vm_read8(other + 0xE8u) != 4) continue;                                  /* 4: a part of the level that the game moves */
        for (uint32_t w = 0; w < 7; w++) if (w != 3 && f32(other + 0x1B0u + 4u * w) != 0.0f) return false;      /* its speed and its spin */
    }
    if (bed.body != body) { bed.body = body; bed.on = on; }
    return bed.on == on;
}
}
void func_000FB370(ppu_context* ctx)                /* r3 = the piece: +8 what is drawn, its matrix at +0x10; +0x80 its body */
{
    const uint32_t piece = (uint32_t)ctx->gpr[3], body = vm_read32(piece + 0x80u);
    if (!body || !pieces_sleep() || !lies_still(piece, body)) { func_000FB370_lifted(ctx); return; }
    const uint32_t to = vm_read32(piece + 8u);
    for (uint32_t row = 0; row < 0x40u; row += 0x10u) {
        for (uint32_t k = 0; k < 12u; k += 4u) vm_write32(to + 0x10u + row + k, vm_read32(body + 0xF0u + row + k));
        if (row < 0x30u) vm_write32(to + 0x1Cu + row, 0); }
    s_asleep++;
}
extern "C" unsigned tm_debris_asleep(void) { const unsigned n = s_asleep; s_asleep = 0; return n; }
