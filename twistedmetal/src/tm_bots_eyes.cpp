// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * What a computer driver shoots at he must see (every mode, story and CHALLENGE too). BCUS98106 1.06.
 *
 * The title looks itself once a frame (0x005386D0, bit 29 of driver + 8904), but shoots by a memory of it: the seconds he has seen his prey (+7D3C) only melt away after a whole second behind a wall, farther away than 700 ft
 * nothing is asked, and its one ray that ends on a floor (a roof, an upper storey) leaves the old answer standing. So: a wall between the two and his guns rest until it is gone. Nothing else of him changes: no damage, aim,
 * speed or number of shots, and what he has in the air flies on.
 *
 * A line is free by the title's own ray 0x00526438 (what can be broken, and other cars, are no wall to it either), from the height of his guns or his roof to the middle or the roof of the other: one of four is enough.
 * Both of his triggers ask how long ago anybody was frozen (0x00F5377C: sidearm 0x00529088, the rest 0x0051B550); with 0 they stay still of themselves and no round is counted as shot. That is lent for his thought only.
 * What is not aimed at anybody (a remote bomb is laid, 14) he may always do. A trigger that is held already is not let go for him: some weapons fire then.
 */
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include "tm_bots_eyes.h"
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "tm_test_env.h"

namespace {
constexpr uint32_t CARS = 0x012BB0F0u, SINCE_FREEZE = 0x00F5377Cu, RAY = 0x00526438u, A_PAD = 0x7A80u, A_WEAPON = 0x7B7Cu, A_PREY = 0x7EA4u, A_BITS = 0x8904u, V_NODE = 8u, V_LOADED = 0x8Cu, V_BITS = 0x4CE0u, V_PLACE = 0x4F54u, P_KEYS = 0x10u;
constexpr uint32_t GUN = 1u, FIRE = 0x10u, LAID = 14u; constexpr float AGAIN = .1f /* s a look holds */, FLOOR = .7f /* a surface that lies flatter */;
typedef std::chrono::steady_clock Clock;
struct One { uint32_t v = 0, prey = 0, was = 0 /* his triggers of the frame before */; bool wall = false, lent = false; float since = 0; Clock::time_point looked{}; } s_one[32];
struct Did { int gun, gun_wall, fire, fire_wall, looks; float time; } s_did[2]; Clock::time_point s_said, s_last; int s_way = 1;
float f32(uint32_t a) { union { uint32_t u; float f; } x; x.u = vm_read32(a); return x.f; }
bool ptr(uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }
bool there(uint32_t v) { return ptr(v) && vm_read32(v + V_LOADED) == 4u && (vm_read32(v + V_BITS) >> 30 & 1u) && ptr(vm_read32(v + V_NODE)); }
int mode() { static const int m = tm_test_env("TM_BOTS_EYES") ? atoi(tm_test_env("TM_BOTS_EYES")) : 1; return s_way = m == 2 ? (int)(Clock::now().time_since_epoch() / std::chrono::seconds(20) & 1) : m; }      /* 0: only look and count; 2: for tests, 20 s this way and 20 s that */
bool logs() { static const bool on = tm_test_env("TM_BOTS_LOG") != nullptr; return on; }

uint64_t two(float a, float b) { union { float f; uint32_t u; } x, y; x.f = a; y.f = b; return (uint64_t)x.u << 32 | y.u; }
bool free_line(ppu_context* ctx, uint32_t ai, uint32_t a, uint32_t b)
{
    const uint32_t p = vm_read32(a + V_NODE) + 0x40u, q = vm_read32(b + V_NODE) + 0x40u; const float ax = f32(p), ay = f32(p + 4), az = f32(p + 8), bx = f32(q), by = f32(q + 4), bz = f32(q + 8);
    if (!(ax - ax == 0 && ay - ay == 0 && az - az == 0 && bx - bx == 0 && by - by == 0 && bz - bz == 0)) return true;      /* no number: nothing is asked */
    static const float UP[4][2] = { { 5, 4 }, { 8, 6 }, { 5, 7 }, { 9, 2.5f } };
    for (const auto& up : UP) {
        Frame f(ctx, 0x400u); const uint32_t hit = f.local(0); for (uint32_t i = 0; i < 0x50u; i += 4) vm_write32(hit + i, i == 8 ? 0xFFFFFFFFu : 0);
        ppu_context* const c = f.c; c->gpr[3] = ai; c->gpr[4] = a; c->gpr[5] = two(ax, ay); c->gpr[6] = two(az + up[0], 0); c->gpr[7] = two(bx, by); c->gpr[8] = two(bz + up[1], 0); c->gpr[9] = hit; s_did[s_way].looks++;
        if ((f.run(RAY) & 1u) && !(vm_read16(hit + 10u) == 0 && f32(hit + 0x38u) > FLOOR)) return true;
    }
    return false;
}
One* of(uint32_t ai, uint32_t* v) { *v = ptr(ai) ? vm_read32(ai) : 0; if (!there(*v)) return nullptr; const uint32_t i = vm_read8(*v + V_PLACE); return i < 32 ? &s_one[i] : nullptr; }
}

void tm_bots_eyes_before(ppu_context* ctx, uint32_t ai)
{
    uint32_t v; One* const o = of(ai, &v); if (!o) return; o->lent = false; if (o->v != v) *o = One{}, o->v = v;
    const uint32_t n = vm_read8(ai + A_PREY), prey = n < (uint32_t)TM_DRIVERS ? vm_read32(CARS + 4u * n) : 0;
    if (!there(prey) || prey == v) { o->prey = 0; o->wall = false; return; }
    const auto now = Clock::now(); if (prey != o->prey || now - o->looked > std::chrono::duration<float>(AGAIN)) { o->wall = !free_line(ctx, ai, v, prey); o->prey = prey; o->looked = now; }
    if (!o->wall || !mode() || vm_read32(ai + A_WEAPON) == LAID || (o->was & FIRE)) return;
    o->since = f32(SINCE_FREEZE); vm_write32(SINCE_FREEZE, 0); o->lent = true;
}
void tm_bots_eyes_after(uint32_t ai)
{
    uint32_t v; One* const o = of(ai, &v); if (o && o->lent && vm_read32(SINCE_FREEZE) == 0) { union { float f; uint32_t u; } x; x.f = o->since; vm_write32(SINCE_FREEZE, x.u); } if (!o) return; o->lent = false;
    const uint32_t pad = vm_read32(ai + A_PAD); if (!ptr(pad)) return; uint32_t keys = vm_read32(pad + P_KEYS); const uint32_t w = vm_read32(ai + A_WEAPON);
    if (o->wall && mode()) { uint32_t k = keys & ~GUN; if (w != LAID && !(o->was & FIRE)) k &= ~FIRE; if (k != keys) vm_write32(pad + P_KEYS, keys = k); }      /* ways past both questions: the title's own hard specials */
    const uint32_t down = keys & ~o->was; o->was = keys & (GUN | FIRE); if (!logs()) return;
    Did& d = s_did[s_way]; if (down & GUN) { d.gun++; d.gun_wall += o->wall; } if ((down & FIRE) && w != LAID) { d.fire++; d.fire_wall += o->wall; if (o->wall) fprintf(stderr, "[bots] eyes: weapon %u through a wall, title's sight %u\n", w, vm_read32(ai + A_BITS) >> 29 & 1u); }
    const auto now = Clock::now(); const float dt = std::chrono::duration<float>(now - s_last).count(); s_last = now; if (dt < .5f) d.time += dt; if (now - s_said < std::chrono::seconds(10)) return; s_said = now;
    for (int i = 0; i < 2; i++) if (const Did& e = s_did[i]; e.time > 0) fprintf(stderr, "[bots] eyes %d, %.0f s: sidearm %d, through a wall %d; weapons %d, through a wall %d; rays %d\n", i, e.time, e.gun, e.gun_wall, e.fire, e.fire_wall, e.looks); fflush(stderr);
}
