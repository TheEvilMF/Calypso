// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The helicopter's turbo at the same speed at every frame rate.
 *
 * Its three ways of flying (0x0012FCF0, 0x00130588, 0x00130F78) push it by 2.5 (0x00F3EEE0) x mass x stick in every picture while the turbo is on. Each has the push twice: for the
 * gunner's view, where tools/rate_places.txt makes it one by time (12FE04, 1306A4, 13108C), and for the usual view (1304AC, 130E98, 131768), which the list did not have: twice the push
 * at 60 pictures a second, five and a half times at 165 (seen: 233 ft/s after two seconds at 30, 297 at 60, over 350 at 165). In the list they would change the game's file, and every
 * player would have to make it anew; so the number itself is made shorter here while the helicopter's own turn (0x00120128, table 0x00CFC8F4) runs in the usual view.
 * TM_TALON=0: as the title has it. */
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include "tm_guest.h"

extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

namespace {
constexpr uint32_t DT = 0x017DFD88u, SCALE = 0x017DFD94u, TURN = 0x00120128u, PUSH = 0x00F3EEE0u, WEAPON = 0x0032E5B4u;
tm_ppu_fn s_turn;

float number(uint32_t at) { const uint32_t w = vm_read32(at); float f; std::memcpy(&f, &w, 4); return f; }
void turn(ppu_context* ctx)
{
    const uint32_t copter = (uint32_t)ctx->gpr[3]; const float dt = number(DT) * number(SCALE); bool usual = dt > 1e-5f && dt < 1.0f / 30.0f;
    if (usual) { Frame f(ctx); const uint32_t gun = f.call(WEAPON, copter + 0x168u, 0), view = gun ? vm_read32(gun + 0x170u) : 0; usual = !(view == 2 || view == 3); }      /* as 0x0012FD80 asks */
    const uint32_t was = vm_read32(PUSH); if (usual) { const float now = number(PUSH) * dt * 30.0f; uint32_t w; std::memcpy(&w, &now, 4); vm_write32(PUSH, w); }
    s_turn(ctx); drain(ctx); if (usual) vm_write32(PUSH, was);
}
}

void tm_talon_install(void)
{
    if (const char* e = getenv("TM_TALON"); e && e[0] == '0') return;
    if ((s_turn = ppu_lookup_function(TURN))) ppu_register_function(TURN, turn);
}
