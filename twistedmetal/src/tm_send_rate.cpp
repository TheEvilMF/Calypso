// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Online play: how often the cars' data goes out. BCUS98106 1.06.
 *
 * The title counts its updates: every fourth one sends in a match (every sixth with many players), every eighth in the room. A console has 60 of
 * them a second; at 240 a host would send four times as much and fill his line. Here the count goes by sixtieths of a second. The players'
 * input goes by it too: one sample per count is sent, and the other PCs play one a frame, so they play one a sixtieth.
 * Below 60 frames a second everything is as it was.
 */
#include <algorithm>
#include <cstdint>
#include <cstring>
#include "ppu_recomp.h"
#include "tm_eighteen.h"
#include "tm_guest.h"
extern "C" int np_vlan_on(void);

namespace {
constexpr uint32_t TYPE = 0x0156CF08u /* 1: LAN */, FRAME = 0x017DFE70u /* seconds since the last frame, a double, also in menus */;
constexpr uint32_t COUNT = 0x64415u, EVERY = 0x248Cu /* 4 to 6 */;      /* in NetCodes: updates since the last packet; after how many the next goes out in a match, in the room after twice as many */
constexpr uint32_t RECORD = 0x1E0u, SAMPLES = 0x158u /* 5 bytes each: sticks, pedals, buttons */, BUTTONS = 4u, PLAYED = 0x1D1u;      /* what NetCodes has of a place */
constexpr float TICK = 1.0f / 60.0f, EARLY = 0.0002f;
bool lan() { return vm_read32(TYPE) == 1u && np_vlan_on(); }
bool tick(float& sum)      /* is another sixtieth over? Never more than one behind. */
{
    const uint64_t u = vm_read64(FRAME); double d; memcpy(&d, &u, 8); sum += std::clamp((float)d, 0.0f, 0.1f);
    if (!(sum >= TICK - EARLY)) return false;
    sum = std::min(sum - TICK, TICK); return true;
}
}   // namespace

void func_00265760_lifted(ppu_context* ctx);
void func_00265760(ppu_context* ctx)      /* NetCodes' update, once a frame (r3): in a match and as a guest in the room it adds 1 to the count and sends when it is time */
{
    static float sum; if (!lan()) { func_00265760_lifted(ctx); return; }
    const uint32_t at = (uint32_t)ctx->gpr[3] + COUNT, turn = 2u * vm_read32((uint32_t)ctx->gpr[3] + EVERY); const uint8_t n = vm_read8(at);
    const bool over = tick(sum), stay = !over && turn && n % turn;      /* at a multiple the room sends, so there the count cannot stand still: it goes on ahead of its time */
    if (stay) vm_write8(at, (uint8_t)(n - 1));
    func_00265760_lifted(ctx); drain(ctx); const uint8_t now = vm_read8(at);
    if (stay && now == (uint8_t)(n - 1)) vm_write8(at, n);      /* nothing counted in this update (the host in his room) */
    if (!over && !stay && now != n) sum -= TICK;
}

/* The own input, written into the sample of the count in every frame. A push of a button that the title tells once (value 4) must outlive the frames of the same count. */
void func_0026F308_lifted(ppu_context* ctx);
void func_0026F308(ppu_context* ctx)      /* NetCodes, place */
{
    static struct { uint8_t n, once; } was[TM_DRIVERS];
    const uint32_t net = (uint32_t)ctx->gpr[3], i = (uint32_t)ctx->gpr[4]; func_0026F308_lifted(ctx); drain(ctx); if (i >= TM_DRIVERS || !lan()) return;
    const uint8_t n = vm_read8(net + COUNT); if (n > 6u) return;
    const uint32_t b = net + i * RECORD + SAMPLES + 5u * n + BUTTONS; if (was[i].n != n) was[i] = { n, 0 };
    was[i].once |= vm_read8(b) & 4u; vm_write8(b, vm_read8(b) | was[i].once);
}

/* Another player's input: the title plays one sample a frame, from a packet's first, and holds the last. Here one a sixtieth. */
static void play(ppu_context* ctx, void (*lifted)(ppu_context*), bool car)      /* NetCodes, place */
{
    static struct { float sum; uint8_t at; } s[TM_DRIVERS]; const uint32_t i = (uint32_t)ctx->gpr[4] & 0xFFu; if (i >= TM_DRIVERS || !lan()) { lifted(ctx); return; }
    const uint32_t r = (uint32_t)ctx->gpr[3] + i * RECORD; const uint8_t n = vm_read8(r + PLAYED); if (!n && s[i].at) s[i].sum = TICK / 2;      /* a new packet; half a sixtieth ahead, so that the last sample is not cut off when the next one comes a little early */
    lifted(ctx); drain(ctx); if (!tick(s[i].sum)) vm_write8(r + PLAYED, n);
    s[i].at = vm_read8(r + PLAYED);
    if (car && n < 7u) { const uint32_t b = r + SAMPLES + 5u * n + BUTTONS; vm_write8(b, vm_read8(b) & ~4u); }      /* a push counts once */
}
void func_0026FBD8_lifted(ppu_context* ctx); void func_0026FF90_lifted(ppu_context* ctx); void func_00270288_lifted(ppu_context* ctx); void func_002705A0_lifted(ppu_context* ctx);
void func_0026FBD8(ppu_context* ctx) { play(ctx, func_0026FBD8_lifted, true); }      /* cars */
void func_0026FF90(ppu_context* ctx) { play(ctx, func_0026FF90_lifted, false); }     /* the truck */
void func_00270288(ppu_context* ctx) { play(ctx, func_00270288_lifted, false); }     /* gunners, two kinds of vehicle */
void func_002705A0(ppu_context* ctx) { play(ctx, func_002705A0_lifted, false); }
