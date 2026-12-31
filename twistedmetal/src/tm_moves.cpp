// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * One button for what takes two of them, or a flick, on the console.
 *
 * Turbo is the gas twice and held, reverse turbo the reverse twice (race): while its button is held the title's question "tapped twice?" gets a yes, and turbo comes with the first picture. Headlights, truck
 * doors and the three story upgrades are the special held with something else: they are written into the car's commands of the picture, behind the clearing and before the control layout reads its
 * buttons, so nothing else happens with them: no weapon changes, no special switches. What the title asks before one of them (is it unlocked, is there energy) is asked here too.
 * The buttons for jump, reverse turbo and dropping somebody are the title's own (tm_mouse.cpp action); the dash and the way back to them all: ps3recomp/libs/input/cellPad.c.
 */
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "ppu_recomp.h"
#include "tm_guest.h"
#include "tm_moves.h"
#include "../../ps3recomp/libs/input/cellPad.h"
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

namespace {
/* A pad's looks: 40 of 0x24 bytes. The amounts stand behind the first byte: L1 L2 L3 R1 R2 R3 cross circle triangle square, left right up down of the d-pad ..., the right stick back at +0x19. */
constexpr uint32_t PADS = 0x01913578u, PAD_SIZE = 0x5C4u;
enum : uint32_t { A_L2 = 3, A_BACK = 0x19 };
/* The commands of a car (the title's control object, vehicle + 0xA9D8). The helicopter's has other things in these places. */
constexpr uint32_t CONTROL = 0x000F9948u, CAR = 0x00CFB790u, K_MOVES = 0x10, K_CAR = 0x1C, K_PAD = 8, K_USED = 0x21 /* the special was held for something else: letting it go does not switch it */, K_LIGHTS = 0x82, K_DOORS = 0xCC;
constexpr uint32_t M_SUPERMINE = 0x20, M_REARFREEZE = 0x40, M_ABSORB = 0x80;
constexpr uint32_t bit(int act) { return 1u << act; }
void (*s_control)(ppu_context*);
volatile bool s_back[4];
uint32_t s_seen[4][32];      /* how often each action was pressed when it was last carried out */
float number(uint32_t at) { const uint32_t u = vm_read32(at); float f; memcpy(&f, &u, 4); return f; }
bool there(uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }
bool pressed(uint32_t port, int act) { const uint32_t n = cellPad_act_presses(port, act); const bool now = n != s_seen[port][act]; s_seen[port][act] = n; return now; }
bool unlocked(ppu_context* ctx, uint32_t what) { Frame f(ctx); return f.call(0x001826C4u, what) != 0; }

void control(ppu_context* ctx)      /* r3 the commands, r4 the look they are made from */
{
    const uint32_t k = (uint32_t)ctx->gpr[3]; s_control(ctx); drain(ctx);
    const uint32_t from = vm_read32(k + K_PAD) - PADS, port = from / PAD_SIZE; if (from % PAD_SIZE || port > 3) return;
    const bool lights = pressed(port, PAD_ACT_LIGHTS), doors = pressed(port, PAD_ACT_DOORS), freeze = pressed(port, PAD_ACT_REARFREEZE), mine = pressed(port, PAD_ACT_SUPERMINE), absorb = pressed(port, PAD_ACT_ABSORB);
    const uint32_t car = vm_read32(k + K_CAR); if (vm_read32(k) != CAR || !there(car)) return;
    const uint32_t who = vm_read32(car + 0x41F0u);
    if (vm_read32(car + 0x3C00u) || !there(who) || ((vm_read32(who + 0x8E94u) & 0x10u) && (number(car + 0x3EE0u) > 0 || number(car + 0x3EE4u) > 0))) return;      /* the title's own test: he cannot act now */
    if (cellPad_acts(port) & bit(PAD_ACT_DROP)) vm_write8(k + K_USED, 1);
    if (lights) vm_write8(k + K_LIGHTS, 1);
    if (doors) vm_write32(k + K_DOORS, vm_read32(k + K_DOORS) ^ 0x2000u);
    uint32_t moves = 0;
    if (freeze && unlocked(ctx, 0x29)) moves |= M_REARFREEZE;
    if (mine && unlocked(ctx, 0x27)) moves |= M_SUPERMINE;
    if (absorb && unlocked(ctx, 0x2A) && !(number(car + 0x4D40u) < number(0x00F3D820u) * number(0x00F474F4u + 40u * vm_read32(car + 0x6Cu))) && !(number(car + 0x4D4Cu) > 0) && !(vm_read32(car + 0x4CE0u) & 0x30000000u)) moves |= M_ABSORB;
    if (moves) vm_write32(k + K_MOVES, vm_read32(k + K_MOVES) | moves);
}
}

void tm_moves_look(uint32_t port, uint32_t look) { if (port < 4) s_back[port] = vm_read8(look + (tm_mouse_layout(port) == 2 ? A_L2 : A_BACK)) != 0; }
bool tm_moves_back(uint32_t port) { return port < 4 && (s_back[port] || (cellPad_acts(port) & bit(PAD_ACT_REVERSE))); }
bool tm_moves_twice(uint32_t port, uint32_t button)
{
    const uint32_t acts = cellPad_acts(port); if (!(acts & (bit(PAD_ACT_TURBO) | bit(PAD_ACT_REVTURBO)))) return false;
    const int l = tm_mouse_layout(port); const bool back = (acts & bit(PAD_ACT_REVTURBO)) || tm_moves_back(port);
    return back ? l == 2 && button == 2 : l != 1 && button == (l == 2 ? 5u : 10u);      /* L2; R2 or square */
}
void tm_moves_hook(void)
{
    s_control = (void (*)(ppu_context*))ppu_lookup_function(CONTROL);
    if (s_control) ppu_register_function(CONTROL, control); else { fprintf(stderr, "[moves] the car's commands are not where they were: no button for lights, doors and story upgrades\n"); fflush(stderr); }
}
void tm_moves_log(uint32_t port, uint32_t v)
{
    static uint32_t was[4][14]; if (port > 3) return; const uint32_t k = v + 0xA9D8u;
    const uint32_t now[14] = { cellPad_acts(port), vm_read32(k + 0x5Cu), vm_read32(k + 0x60u), vm_read32(k + 0x68u), vm_read32(k + 0x98u), vm_read32(k + 0xCCu) & 0x40402000u, vm_read32(k + K_MOVES),
        vm_read8(k + 0x22u), vm_read8(k + 0x23u), vm_read8(k + 0x24u), vm_read8(k + 0x25u), vm_read8(k + 0x26u) | (uint32_t)vm_read8(k + 0x27u) << 8, vm_read8(k + K_LIGHTS), vm_read8(k + K_USED) };
    if (!memcmp(was[port], now, sizeof now)) return; memcpy(was[port], now, sizeof now); float f[4]; memcpy(f, now + 1, sizeof f); float s[3]; for (int i = 0; i < 3; i++) s[i] = number(v + 0x3940u + 48u + 4u * (uint32_t)i);
    fprintf(stderr, "[moves] pad %u acts %07X gas %.2f turbo %.0f brake %.0f dash %.0f jump/turn/doors %08X energy moves %03X target %u side %u main %u bomb %u weapon %04X lights %u used %u | turbo %.1f energy %.1f at %.1f %.1f %.1f\n",
        port, now[0], f[0], f[1], f[2], f[3], now[5], now[6], now[7], now[8], now[9], now[10], now[11], now[12], now[13], number(v + 0x4D70u), number(v + 0x4D40u), s[0], s[1], s[2]); fflush(stderr);
}
