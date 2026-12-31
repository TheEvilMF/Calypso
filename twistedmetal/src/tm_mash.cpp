// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Tapping a button to get out of the ice and out of a magnet: a tap counts as much as on the console at every frame rate.
 *
 * 0x001CF1F0 (ice: car +0x4D58) and 0x001D0048 (held by a magnet, 0x001B9BD0: +0x4D6C) add for every tap
 *     length of this picture x length of this picture x 5 / seconds since the last tap
 * and let the car go when the sum reaches the car's own number (FreezeBreakMashTime; 0x00F47A18 for the magnet). The length counts twice, so at 60 frames
 * a second a tap was worth a quarter of what it was at the title's 30, at 165 a thirtieth: nobody taps that fast, the ice stayed to its end.
 * What the title has added is multiplied here with (1/30 s / this picture)^2. At 30 frames a second and below nothing changes.
 * TM_MASH=0: as the title has it. */
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include "tm_guest.h"

extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

namespace {
constexpr uint32_t DT = 0x017DFD88u, SCALE = 0x017DFD94u, ICE = 0x001CF1F0u, HELD = 0x001D0048u;
tm_ppu_fn s_ice, s_held;

float number(uint32_t at) { const uint32_t w = vm_read32(at); float f; std::memcpy(&f, &w, 4); return f; }
void tapped(ppu_context* ctx, tm_ppu_fn title, uint32_t sum)
{
    const uint32_t at = (uint32_t)ctx->gpr[3] + sum; const float before = number(at); title(ctx); drain(ctx);
    const float after = number(at), dt = number(DT) * number(SCALE); if (!(after > before) || !(dt > 1e-5f) || dt >= 1.0f / 30.0f) return;
    const float part = 1.0f / 30.0f / dt, now = before + (after - before) * part * part; uint32_t w; std::memcpy(&w, &now, 4); vm_write32(at, w);
}
void ice(ppu_context* ctx) { tapped(ctx, s_ice, 0x4D58u); }
void held(ppu_context* ctx) { tapped(ctx, s_held, 0x4D6Cu); }
}

void tm_mash_install(void)
{
    if (const char* e = getenv("TM_MASH"); e && e[0] == '0') return;
    if ((s_ice = ppu_lookup_function(ICE))) ppu_register_function(ICE, ice);
    if ((s_held = ppu_lookup_function(HELD))) ppu_register_function(HELD, held);
}
