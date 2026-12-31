// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Bots that drive for somebody who watches, and nobody else drives (tm_watch.cpp). BCUS98106 1.06.
 *
 * The title's bots hunt people only: its 0x005150F0 gives each PERSON on the map two or three hunters, 0x004F2620 looks for a person when a hunter has no prey, and all others drive about and gather weapons. With no person on the map
 * nobody hunts anybody, a whole match long (so in 1.1.7 too, where such a match ended after ten seconds). Here, and only here, they hunt each other by the title's own means: the same prey, the same state of the driver, the same
 * aim, weapons, damage and flight; only WHO the prey is, is said by this file. As soon as a person drives nothing of it runs.
 *
 * ELECTRIC CAGE (tm_watch_bots_cage), for a bot who is outside and drives in (inside: tm_bots_director.cpp): there each of the title's bots is after one and the same person, the one at place 0 (0x00518088: in the story there is nobody else), and after nobody when that place watches or is empty. Here
 * each of them has the nearest person who drives, and one who has hunters already counts as farther away; where only bots drive, the nearest bot. What he does, his way in the area, aim and weapons are the title's.
 */
#include <cstdlib>
#include "tm_watch.h"
#include "tm_watch_in.h"
#include "tm_test_env.h"
using namespace tm_watch_in;
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

namespace {
constexpr uint32_t AI_DOES = 0x7B60u /* 3 drives about and gathers weapons, 4 waits for somebody near by, 5 and 6 hunts */, AI_PREY = 0x7EA4u /* a vehicle's number, 255 nobody */, V_NUMBER = 0x4F54u, SET_PREY = 0x004F25D8u /* (driver, vehicle) */, SET_DOES = 0x004F2620u /* (driver, state, at once) */, STEP = 0x017DFE70u;
constexpr double GATHERS = 7 /* seconds between two hunts */, FIRST = 3, CROWD = 0.7 /* one who has a hunter already counts as so much farther away for the next */;
struct One { int prey = -1; double gathers = 0; bool hunts = false; } s_one[PLACES];

double step() { double d; const uint64_t b = vm_read64(STEP); memcpy(&d, &b, 8); return d > 0 && d < 10 ? std::min(d, 0.1) : 0; }
P3 at(uint32_t v) { const uint32_t n = vm_read32(v + V_NODE); return { vm_f32(n + 0x40u), vm_f32(n + 0x44u), vm_f32(n + 0x48u) }; }
bool good(int i, int me)      /* he can hunt this one */
{
    if (!seat(i) || i == me || tm_watches((uint32_t)i) || is_out((uint32_t)i) || !(vm_read32(driver_of((uint32_t)i) + C_WHO) & 2u) || !on_map((uint32_t)i) || !vm_read32(vehicle((uint32_t)i) + V_NODE)) return false;
    return !sides(vm_read8(MODE)) || (vm_read32(player((uint32_t)i) + P_SIDE) & 1u) != (vm_read32(player((uint32_t)me) + P_SIDE) & 1u);
}
bool drives(int i) { return seat(i) && !tm_watches((uint32_t)i) && !is_out((uint32_t)i) && vm_read32(driver_of((uint32_t)i) + C_WHO) & 1u; }      /* a person who plays */
bool prey(int i) { return vm_read8(vehicle((uint32_t)i) + V_NUMBER) < TM_DRIVERS; }      /* SET_PREY takes no higher number, he would be after nobody */
bool man(int i, int me) { return i != me && drives(i) && on_map((uint32_t)i) && vm_read32(vehicle((uint32_t)i) + V_NODE) && prey(i); }
bool bot(int i, int me) { return good(i, me) && prey(i); }
int nearest(int me, uint32_t car, bool (*can)(int, int) = good)
{
    int k = -1; double best = 0; const P3 here = at(car);
    for (int i = 0; i < (int)PLACES; i++) { if (!can(i, me)) continue; int hunters = 0; for (int j = 0; j < (int)PLACES; j++) hunters += j != me && s_one[j].hunts && s_one[j].prey == i;
        const double d = (len(at(vehicle((uint32_t)i)) - here) + 60) * (1 + CROWD * hunters); if (k < 0 || d < best) { k = i; best = d; } }
    return k;
}

/* What a bot's shot does to another bot is next to nothing in the title (0x00512F20): of the damage only as much as he has health left, times 0.62, and nothing at all below 38 %. So no bot ever blows up another one, in no mode of 1.1.7 either.
 * tm_watch_bots_die(true) (testing: "99 1" in the file of TM_WATCH_HIT; something has to happen in the picture): where only bots drive for somebody who watches, it does what the title lets it do to a person (0x005261C0): 0.3, 0.6 or all of it, by the room's difficulty. */
bool s_die; void (*s_hit)(ppu_context*);
void hit(ppu_context* ctx)      /* a car is hit (r3; its class, +0x14), r4: by whom (+8), how hard (+0) */
{
    const bool on = s_die; const uint32_t v = (uint32_t)ctx->gpr[3], e = (uint32_t)ctx->gpr[4], from = on && e >= 0x10000u ? vm_read32(e + 8u) : 0;
    const auto bot = [](uint32_t c) { const uint32_t d = c >= 0x10000u && c < 0xC0000000u && vm_read16(c + 4u) == 2u ? vm_read32(c + 0x41F0u) : 0; return d >= 0x10000u && (vm_read32(d + C_WHO) & 7u) == 2u ? d + C_WHO : 0u; };
    if (!from || from == v || !bot(v) || !bot(from) || tm_watch_alone() < 0) { s_hit(ctx); return; }
    const uint32_t who = bot(from); const int hard = vm_read8(0x01651A12u) >> 6; const float k = hard == 0 ? 0.3f : hard == 1 ? 0.6f : 1.0f; union { uint32_t u; float f; } x; x.f = vm_f32(e) * k; if (x.f > 0) vm_write32(e, x.u);
    vm_write32(who, vm_read32(who) & ~2u); s_hit(ctx); drain(ctx); vm_write32(who, vm_read32(who) | 2u);
}
}   // namespace

void tm_watch_bots_die(bool on) { s_die = on; fprintf(stderr, "[watch] test: bots %s other bots\n", on ? "blow up" : "only scratch"); fflush(stderr); }
void tm_watch_bots_hook(void) { s_hit = (void (*)(ppu_context*))ppu_lookup_function(0x001C2E50u); if (s_hit) ppu_register_function(0x001C2E50u, hit); }
static uint32_t match_of()      /* the level; all of them are new with each one */
{
    static uint32_t match; const uint32_t level = vm_read32(LEVEL); if (level != match) { match = level; for (int i = 0; i < (int)PLACES; i++) { s_one[i] = {}; s_one[i].gathers = FIRST + i % 5; } }      /* not all in the same moment */
    return level;
}
static int place_of(uint32_t car)
{
    if (car < 0x10000u || car >= 0xC0000000u || !vm_read32(car + V_NODE)) return -1;
    for (int i = 0; i < (int)PLACES; i++) if (seat(i) && vehicle((uint32_t)i) == car && vm_read32(driver_of((uint32_t)i) + C_WHO) & 2u) return on_map((uint32_t)i) ? i : -1;
    return -1;
}
void tm_watch_bots_cage(ppu_context* ctx, uint32_t ai)
{
    if (!match_of() || vm_read32(ai + AI_DOES) != 7u) return; const uint32_t car = vm_read32(ai); const int me = place_of(car); if (me < 0) return;
    bool people = false; for (int i = 0; i < (int)PLACES && !people; i++) people = drives(i); const auto can = people ? man : bot;
    One& o = s_one[me]; o.hunts = true; o.gathers -= step();
    if (!can(o.prey, me) || o.gathers <= 0) { o.gathers = GATHERS + me % 4; const int k = nearest(me, car, can); if (k < 0) return; o.prey = k; }      /* everybody lies in pieces: as it was */
    if (vm_read8(ai + AI_PREY) != vm_read8(vehicle((uint32_t)o.prey) + V_NUMBER)) { Frame f(ctx); f.call(SET_PREY, ai, vehicle((uint32_t)o.prey)); }
}
void tm_watch_bots(ppu_context* ctx, uint32_t ai)      /* before a computer driver thinks (0x005129C0), on the PC that drives him: the host's */
{
    if (!match_of() || tm_watch_alone() < 0) return;
    const uint32_t car = vm_read32(ai); const int me = place_of(car); if (me < 0) return;
    One& o = s_one[me]; const uint32_t does = vm_read32(ai + AI_DOES); const bool idle = does == 3u || does == 4u, hunts = does == 5u || does == 6u;
    if (idle && o.hunts) o.gathers = GATHERS + me % 4; o.hunts = hunts; if (!idle && !hunts) return;      /* he flees, looks for health, uses something: the title's */
    if (idle && (o.gathers -= step()) > 0) return;
    if (hunts && good(o.prey, me) && vm_read8(ai + AI_PREY) == vm_read8(vehicle((uint32_t)o.prey) + V_NUMBER)) return;
    const int was = o.prey, prey = nearest(me, car); o.prey = prey; if (prey < 0) return;
    { Frame f(ctx); f.call(SET_PREY, ai, vehicle((uint32_t)prey)); if (idle) f.call(SET_DOES, ai, 5, 1); }
    static const bool log = tm_test_env("TM_WATCH_LOG") && atoi(tm_test_env("TM_WATCH_LOG")); if (log) { fprintf(stderr, "[watch] bot %d hunts %d (before: %d), %.0f ft, state %u -> %u\n", me, prey, was, len(at(vehicle((uint32_t)prey)) - at(car)), does, vm_read32(ai + AI_DOES)); fflush(stderr); }
}
