// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The head of the computer drivers in online matches: how well they do what tm_bots_director.cpp tells them. BCUS98106 1.06.
 *
 * COUNTED before this file (12-30, Sunsprings, 8 bots, one person, NORMAL | TWISTED): two of eight fought, three gathered 1500 ft away, three were running away, median 33 s and with three quarters of their health;
 * nobody was ever after another bot; an attacker who saw his man had him in front a third of the time; NORMAL shot beside the car on purpose with four of five missiles. So here, around the title's own thought (0x005129C0):
 *
 *   FLIGHT    who is healthy does not run: the clocks that send him away stay at 0. Who runs comes back after a breath.
 *   HEALTH    who is low drives to the nearest health box by the title's own way for that (0x00510A88 .. 0x0050E648; in a match it returned before the last step), one bot for one box, and comes back.
 *   SKILL     the number most of his decisions ask (driver + 7E04) is lent higher for the thought only. The title's shares of damage ask it outside of the thought and see the room's own: nobody hits harder. What the thought would fill up
 *             for a higher number (turbo, energy) is taken back.
 *   AIM       how often he shoots beside on purpose (vehicle + 184) is a chance of our own, from behind the same as from the front. A round with nobody before it is held back.
 *   DRIVING   straight at whom he sees; a handbrake turn when he is beside or behind him; back from a wall at once.
 *   FOES      who is not after a person is after another bot. Who is hit turns on whom it was, and a person who drives by in front of him is shot at; never more than MOST of them on one person.
 *   MISSILES  one that comes at him: a side dash or a shield, both at the title's price.
 *
 * Only decisions: no damage, health, speed, reload; what he presses goes through the title's own pad. All numbers stand in the table below, a row for each difficulty.
 */
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "tm_bots_director.h"
#include "tm_guest.h"
#include "tm_test_env.h"
#include "tm_watch.h"
#include "tm_watch_in.h"
using namespace tm_watch_in;

namespace {
constexpr bool IN_A_CHALLENGE = false;      /* true: the bots of a CHALLENGE and of the story get this head, too (their orders stay the title's) */

struct Level {
    float skill;         /* lent for the thought. The title's own: .2, .5, .7 */
    float beside;        /* share of the shots that go beside on purpose. The title's: .80 (.95 from behind), .50 (.88), .30 (.83) */
    float flees, fetches, healed;      /* share of health: under the first he may run away, under the second he fetches health, over the third he has enough */
    float breath;        /* s: so long he stays away at most when nobody has health for him */
    int   hunters, most; /* after one person who is alone against them; at most on one person when they turn on him by themselves */
    float turns;         /* how often he turns on whoever has hit him */
    float side;          /* handbrake turn when the nose is farther off than this (cosine) */
    float turbo;         /* ft: farther away than this he goes for him with turbo */
    float gap;           /* s between two shots of one who does not attack */
    float dodge, shield; /* how often he sees a missile come in time; how often he takes the shield and not the dash */
    float late;          /* s before it hits that he acts */
    float angle;         /* a round leaves only with him at least so far in front (cosine) */
};
constexpr Level LEVELS[3] = {
    /*           skill beside flees fetches healed breath hunt most turns  side turbo  gap dodge shield late angle */
    /* NORMAL  */ { .5f, .40f, .30f,  .42f,  .70f,   7,    3,   3,  .50f,   0,  450, 1.8f, .25f,  .30f, .45f, .80f },
    /* HARD    */ { .7f, .22f, .26f,  .46f,  .80f,   5,    3,   4,  .75f, .34f, 320, 1.2f, .50f,  .40f, .60f, .88f },
    /* TWISTED */ { 1.f, .08f, .22f,  .50f,  .90f,   4,    4,   5,   1.f, .50f, 220,  .8f, .85f,  .50f, .75f, .93f } };
constexpr float SKILLS[3] = { .2f, .5f, .7f };      /* 0x004F2ED8 */

constexpr float FEUD = 28, PAUSE = 2 /* s after a feud */, FEUD_FAR = 2500 /* ft */, FEUD_CROWD = 500 /* ft: one who has a foe already counts as so much farther away */, WORTH = .45f /* health: below .38 a bot does nothing to a bot (0x00512F20) */,
    HEAL_MOST = 14 /* s on the way to a box, and a second more for every */, HEAL_FAST = 75 /* ft of road */, HEAL_FAR = 7000 /* ft of road: SEEN, there are three in reach on a whole map */, HEAL_NEAR = 2500 /* .. as long as he is not low enough to run away: SEEN with 7000 for all, a third of their time went into it */, HEAL_CROWD = 1500 /* ft: so much farther away is one that somebody else drives to */, HEAL_AGAIN = 6, HEAL_BAD = 60 /* s without a try at one he has not got */, HEAL_LAST = 190 /* ft: from here on straight at it, once he has come by the point of the road next to it, */, HEAL_NEXT = 60 /* ft from that */, REST = 15 /* s without another flight */, SEEN_BY = 330 /* ft: a person who drives by */, HIT_FAR = 900,
    SLOW = 10 /* ft/s */, HANGS = .6f, BACK = .75f, HOLDS = .8f /* s on the brake without moving: two who stand nose to nose, or his back to a wall */, GO = .9f, FIGHTS_AT = 55 /* ft/s: slower than this nobody brakes in a fight */, NEAR_TURN = 420 /* ft */, RATE = .2f,
    CLINCH = 70 /* ft */, CLINCH_FOR = 1.8f /* s so near without having him in front. SEEN 12-30: two of them round and round on each other's bumper for up to 52 s with full arms, a quarter of all their time */, PAST = 2.6f, PAST_FAR = 240 /* ft: then he turns and comes back with him in front */;
constexpr uint32_t A_NOW = 0x14u, A_PAD = 0x7A80u, A_DOES = 0x7B60u, A_STATE = 0x7B78u, A_WEAPON = 0x7B7Cu, A_FLIGHT = 0x7B94u /* how he flees: 5, on and on */, A_SIDE = 0x7BE0u, A_NOSE = 0x7BE4u /* where his prey is, in his own axes, of length 1 */, A_ENEMY = 0x7C60u, A_BOX_WAS = 0x7C6Cu, A_BOX = 0x7C70u,
    A_HURT = 0x7C88u, A_JOLT = 0x7C8Cu, A_HURT3 = 0x7C94u, A_TO_PREY = 0x7CACu, A_LOW = 0x7CD4u, A_AGE = 0x7D0Cu, A_FLED = 0x7D14u, A_SEEN = 0x7D3Cu, A_STUCK = 0x7D70u, A_NOT_STRAIGHT = 0x7DCCu, A_TRUCK = 0x7DFCu /* s without a look for the health truck */, A_SKILL = 0x7E04u, A_PREY = 0x7EA4u, A_SHOTS = 0x88A0u, A_BITS = 0x8904u;
constexpr uint32_t V_BESIDE = 0x184u, V_BY = 0x41ECu, V_ENERGY = 0x4D40u, V_TURBO = 0x4D70u, V_TAKEN = 0x4D98u, V_NUMBER = 0x4F54u;
constexpr uint32_t P_KEYS = 0x10u, P_GAS = 0x5Cu, P_TURBO = 0x60u, P_BACK = 0x68u, P_DASH = 0x94u, P_STEER = 0xC0u, P_HAND = 0xCCu;
constexpr uint32_t SET_PREY = 0x004F25D8u, SET_DOES = 0x004F2620u, MUST_DO = 0x004F20A8u, LOOK_FOR_HEALTH = 0x00510A88u, GOAL = 0x016519D6u, ROOM_SKILL = 0x01651A12u, OWN_SKILL = 0x011F71D8u, SPECIAL_LEVEL = 0x012209E4u, SINCE_SHOT = 0x00F53780u, SINCE_SHIELD = 0x00F53770u, SINCE_FREEZE = 0x00F5377Cu, STEP = 0x017DFE70u;
constexpr uint32_t SHOT_LIST = 0x012C9790u, SHOTS = 0x012CB590u, SHOT = 0xCF0u, SHOT_FROM = 0x3CCu, SHOT_NODE = 0x3D4u; constexpr int SHOTS_MOST = 640;
constexpr uint32_t B_HEALTH = 1u << 10, B_AWAY = 1u << 12, B_STRAIGHT = 1u << 17, B_SEES = 1u << 29;
enum { FLEES = 2, GATHERS = 3, AMBUSH = 4, ATTACKS = 5, CLOSE = 6, DRIVES = 7, ROAMS = 0x12 /* the title's for one it has no region left for (0x0051A098). SEEN: with 17 bots a fifth of all their time, and nobody gave them a foe */ };
constexpr uint32_t THINGS = 0x011FC3B0u, T_FIRST = 0xB4u, T_MANY = 0x20B4u;      /* what lies about: 20h each, +4 what (8, 12 health), +10h its node; it is there while bit 7 of the node's +0Fh is set (0x0015E798) */

struct One {
    uint32_t v = 0; float real = 0, lent = 0, turbo = 0, energy = 0, freeze = 0, shot = 0; bool held = false, asked = false; uint32_t shots = 0; float taken = -1, quiet = 0;
    bool feud = false; float feuds = 0, pause = 0; bool heals = false; float healing = 0, no_heal = 0, fled = 0, rest = 0, bad_for = 0; int box = -1, bad = -1; uint32_t by = 0 /* the point of the road next to it */; float share = 0, late = 0; bool last = false;
    P3 was{}; bool known = false, moved = false; float speed = 0, hangs = 0, holds = 0, go = 0, back = 0, wheel = 0, turn = 0, evade = 0, evade_to = 0, shield = 0, clinch = 0, past = 0; int backs = 0;
} s_one[PLACES];
struct Missile { P3 at{}, go{}; uint32_t from = 0, node = 0, seen = 0 /* a bit for each place that has made up his mind */; bool there = false, flies = false; } s_shot[SHOTS_MOST]; int s_flying[SHOTS_MOST], s_flies;
int s_level = 0, s_turn = 0; bool s_directed = false; float s_dt = 0;
struct { int flights, short_, heals, healed, feuds, turned, passed, backs, goes, hand, dash, shields, held, shots, beside, apart; } s_did;

/* What all of this costs, with TM_BOTS_LOG in own builds: a line every five seconds. A picture ends where the next one begins, tm_bots_head_frame() */
struct { double sum = 0, now = 0, most = 0; int pictures = 0; } s_cost;
struct Cost { bool on; std::chrono::steady_clock::time_point t; Cost() : on([] { static const bool log = tm_test_env("TM_BOTS_LOG") != nullptr; return log; }()) { if (on) t = std::chrono::steady_clock::now(); } ~Cost() { if (on) s_cost.now += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); } };
void next_picture() { s_cost.sum += s_cost.now; s_cost.most = std::max(s_cost.most, s_cost.now); s_cost.pictures++; s_cost.now = 0; }

bool ptr(uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }
void wf(uint32_t a, float f) { union { float f; uint32_t u; } x; x.f = f; vm_write32(a, x.u); }
float rnd() { static uint32_t x = 0x9E3779B9u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return (float)(x >> 8) / 16777216.f; }
P3 point(uint32_t p) { return { vm_f32(p), vm_f32(p + 4), vm_f32(p + 8) }; }
P3 at(uint32_t v) { return point(vm_read32(v + V_NODE) + 0x40u); }
P3 right(uint32_t v) { return point(vm_read32(v + V_NODE) + 0x10u); }
P3 nose(uint32_t v) { return point(vm_read32(v + V_NODE) + 0x20u); }      /* MEASURED 12-30 in a match: he drives along this one */
bool there(uint32_t v) { return ptr(v) && vm_read32(v + V_LOADED) == 4u && (vm_read32(v + V_ON_MAP) >> 30) == 1u && ptr(vm_read32(v + V_NODE)); }      /* and not in pieces */
bool frozen(uint32_t v) { return vm_read32(v + V_ON_MAP) >> 28 & 1u; }
uint32_t who(uint32_t v) { const uint32_t d = vm_read32(v + 0x41F0u); return ptr(d) ? vm_read32(d + C_WHO) & 7u : 0; }
bool person(uint32_t v) { return (who(v) & 3u) == 1u; }
int place(uint32_t v) { const uint32_t d = ptr(v) ? vm_read32(v + 0x41F0u) : 0, i = ptr(d) ? vm_read32(d + 0x951Cu) : PLACES; return i < PLACES ? (int)i : -1; }
uint32_t prey(uint32_t ai) { const uint8_t n = vm_read8(ai + A_PREY); const uint32_t v = n < PLACES ? vm_read32(VEHICLES + 4u * n) : 0; return there(v) ? v : 0; }
uint32_t does(uint32_t ai) { return vm_read32(ai + A_DOES); }
bool fights(uint32_t d) { return d == ATTACKS || d == CLOSE; }
bool foe(uint32_t v, uint32_t o)      /* he may fight that one */
{
    if (v == o || !there(o) || vm_read8(o + V_NUMBER) >= PLACES || (who(o) & 4u) || !(who(o) & 3u)) return false;
    const int a = place(v), b = place(o); if (a < 0 || b < 0 || !seat(b) || tm_watches((uint32_t)b)) return false;
    return !sides(vm_read8(MODE)) || (vm_read32(player((uint32_t)a) + P_SIDE) & 1u) != (vm_read32(player((uint32_t)b) + P_SIDE) & 1u);
}
int after_him(const TmBot* bot, int n, uint32_t v) { int k = 0; for (int i = 0; i < n; i++) k += fights(does(bot[i].ai)) && prey(bot[i].ai) == v; return k; }
bool feuds_here() { const int m = vm_read8(MODE); return m == 0 || m == 1 || m == 3 || m == 4; }      /* everybody against everybody, for points or lives. HUNTED: only the one who is it counts */

void look_at_shots(float dt)      /* once a frame: what flies, and where to */
{
    s_flies = 0; if (dt <= 0) return;
    for (int k = 0; k < SHOTS_MOST; k++) {
        Missile& m = s_shot[k]; if (!vm_read8(SHOT_LIST + 12u * (uint32_t)k)) { m.there = m.flies = false; continue; }
        const uint32_t w = SHOTS + SHOT * (uint32_t)k, node = vm_read32(w + SHOT_NODE), from = vm_read32(w + SHOT_FROM); if (!ptr(node)) { m.there = m.flies = false; continue; }
        const P3 p = point(node + 0x40u); if (!m.there || m.node != node || m.from != from) { m = Missile(); m.there = true; m.node = node; m.from = from; m.at = p; continue; }
        const P3 d = p - m.at; const double l = len(d); if (l > 120) { m.flies = false; m.at = p; m.seen = 0; continue; } m.go = d * (1.0 / dt); m.at = p; m.flies = l / dt > 90; if (m.flies) s_flying[s_flies++] = k; }
}
bool give(Frame& f, const TmBot& b, uint32_t v)      /* he goes for this one */
{
    f.call(SET_PREY, b.ai, v); f.call(SET_DOES, b.ai, ATTACKS, 1); if (!fights(does(b.ai)) || prey(b.ai) != v) return false; wf(b.ai + A_NOT_STRAIGHT, 0); return true;
}
uint32_t box_node(int i) { const uint32_t e = THINGS + T_FIRST + 0x20u * (uint32_t)i, k = vm_read32(e + 4), q = vm_read32(e + 0x10u); return (k == 8u || k == 12u) && ptr(q) && (vm_read8(q + 0xFu) & 0x80u) ? q : 0; }      /* 0: taken */
void no_box(One& o, float again) { o.heals = o.last = false; o.healing = 0; o.box = -1; o.no_heal = again; }
/* The title's own search takes the nearest as the crow flies: SEEN 12-30, bots drove round under one on a roof, 14 of 22 times. Here: by road, and only one that has a road at its own height. */
int find_box(const TmBot& b, One& o, uint32_t& by)
{
    static float where[24][4]; static int which[24]; int n = 0; const int many = std::min<int>((int)vm_read32(THINGS + T_MANY), 256);
    for (int i = 0; i < many && n < 24; i++) { const uint32_t q = box_node(i); if (!q || (i == o.bad && o.bad_for > 0)) continue; bool taken = false; for (const One& e : s_one) taken |= &e != &o && e.heals && e.box == i; const P3 p = point(q + 0x40u); where[n][0] = (float)p.x; where[n][1] = (float)p.y; where[n][2] = (float)p.z; where[n][3] = taken ? HEAL_CROWD : 0; which[n++] = i; }
    float far_ = health(b.v) > LEVELS[s_level].flees ? HEAL_NEAR : HEAL_FAR; const int k = n ? tm_bots_by_road(b, where, n, 0, &far_, &by) : -1; o.late = HEAL_MOST + far_ / HEAL_FAST; return k < 0 ? -1 : which[k];
}
void come_back(Frame& f, const TmBot& b, One& o)
{
    vm_write32(b.ai + A_BITS, vm_read32(b.ai + A_BITS) & ~B_AWAY); f.call(MUST_DO, b.ai, GATHERS, 1); for (uint32_t a : { A_HURT, A_JOLT, A_HURT3, A_AGE, A_NOT_STRAIGHT }) wf(b.ai + a, 0); o.fled = 0; o.pause = 0;
}
void flight_and_health(ppu_context* ctx, const TmBot& b, One& o, const Level& L, bool my_turn)
{
    const float share = health(b.v); uint32_t d = does(b.ai); o.no_heal = std::max(0.f, o.no_heal - s_dt); o.rest = std::max(0.f, o.rest - s_dt);
    if (share > L.flees || o.rest > 0) { for (uint32_t a : { A_HURT, A_JOLT, A_HURT3, A_AGE }) wf(b.ai + a, 0); if (d != FLEES) vm_write32(b.ai + A_BITS, vm_read32(b.ai + A_BITS) & ~B_AWAY); }
    o.bad_for = std::max(0.f, o.bad_for - s_dt);
    if (o.heals) {
        o.healing += s_dt; const bool lies = box_node(o.box), late = o.healing > o.late; Frame f(ctx); if (share > o.share + .05f) s_did.healed++;
        if (lies && !late && share <= L.healed && !tm_bots_ring() && tm_bots_go(ctx, b, o.by)) return;
        if (late) { o.bad = o.box; o.bad_for = HEAL_BAD; } no_box(o, late ? HEAL_AGAIN : 0); if (const uint32_t now = does(b.ai); now == DRIVES || now == FLEES) come_back(f, b, o); return; }
    if (share < L.fetches && my_turn && o.no_heal <= 0 && !tm_bots_ring() && (d == FLEES || (d >= GATHERS && d <= CLOSE))) {
        const uint32_t v = prey(b.ai); if (fights(d) && share > L.flees && v && health(v) < share && vm_f32(b.ai + A_TO_PREY) < 300) return;      /* he is winning this one */
        if (const int k = find_box(b, o, o.by); k >= 0 && tm_bots_go(ctx, b, o.by)) { vm_write32(b.ai + A_BITS, vm_read32(b.ai + A_BITS) & ~(B_HEALTH | B_AWAY)); o.heals = true; o.last = false; o.healing = 0; o.box = k; o.share = share; o.feud = false; o.fled = 0; s_did.heals++; return; }
        o.no_heal = HEAL_AGAIN; }
    if (d != FLEES) { o.fled = 0; return; }
    if (o.fled == 0) s_did.flights++; o.fled += s_dt; o.feud = false; if (o.fled < (share > L.flees ? 1.f : L.breath)) return;
    s_did.short_++; if (share <= L.flees) o.rest = REST; Frame f(ctx); come_back(f, b, o);
}
bool danger(const One& o, const TmBot& b, const Level& L, P3& side)      /* a missile that will hit him within L.late seconds and that he sees in time */
{
    const P3 p = at(b.v); const uint32_t mine = 1u << b.place; for (int q = 0; q < s_flies; q++) {
        Missile& m = s_shot[s_flying[q]]; if (m.from == b.v || (m.seen & mine)) continue; const P3 d = p - m.at; const double fast = len(m.go), along = dot(d, m.go) / fast; if (along <= 0 || along > fast * L.late) continue;
        const P3 off = d - m.go * (along / fast); if (len(off) > 14) continue; m.seen |= mine; if (rnd() >= L.dodge) continue; side = m.go * (1 / fast); return true; }
    (void)o; return false;
}
void press(uint32_t pad, float gas, float turbo, float back) { wf(pad + P_GAS, gas); wf(pad + P_TURBO, turbo); wf(pad + P_BACK, back); }
bool room() { return (int32_t)vm_read32(CLIENT) > 0 && vm_read8(MODE) != 7u; }
bool on() { return (IN_A_CHALLENGE || room()) && vm_read32(SPECIAL_LEVEL) != 8u; }
int level() { return std::min<int>(room() ? vm_read8(ROOM_SKILL) >> 6 : vm_read8(OWN_SKILL), 2); }
float step() { double d; const uint64_t b = vm_read64(STEP); memcpy(&d, &b, 8); return d > 0 && d < 10 ? (float)std::min(d, 0.1) : 0; }
bool off_for_a_test() { static const bool off = tm_test_env("TM_BOTS_HEAD") && !atoi(tm_test_env("TM_BOTS_HEAD")); return off; }
}   // namespace

/* ---- for tm_bots_director.cpp ---- */
int tm_bots_head_hunters(int people, int bots) { const int n = people > 1 ? 3 : bots >= 6 ? LEVELS[level()].hunters : 2; return off_for_a_test() ? (people > 1 ? 3 : 2) : n; }
bool tm_bots_head_heals(int me) { return me >= 0 && s_one[me].heals; }
bool tm_bots_head_feud(int me) { return me >= 0 && s_one[me].feud; }
void tm_bots_head_taken(int me) { if (me >= 0) s_one[me].feud = false; }
void tm_bots_head_rest() { s_directed = false; }
void tm_bots_head_new() { for (One& o : s_one) o = One(); for (Missile& m : s_shot) m = Missile(); }
/* Once a frame, behind the orders of tm_bots_director.cpp: who is not after a person gets a foe. */
void tm_bots_head_frame(ppu_context* ctx, const TmBot* bot, int n, float dt, int people)
{
    next_picture(); const Cost cost; s_dt = dt; s_directed = people > 0; if (off_for_a_test()) return; s_level = level(); const Level& L = LEVELS[s_level]; look_at_shots(dt); s_turn++; if (!people || n <= 0) return;
    const bool wild = feuds_here(); Frame f(ctx); bool given = false;
    for (int i = 0; i < n; i++) {
        const TmBot& b = bot[(i + s_turn) % n]; One& o = s_one[b.place]; const uint32_t d = does(b.ai), v = prey(b.ai); o.pause = std::max(0.f, o.pause - dt);
        const float taken = vm_f32(b.v + V_TAKEN); const uint32_t by = o.taken >= 0 && taken > o.taken + .5f ? vm_read32(b.v + V_BY) : 0; o.taken = taken;
        if (tm_bots_ring() && tm_bots_drives_in(b.ai)) { o.feud = false; continue; }
        if (o.feud) { o.feuds += dt; const bool ends = !v || !fights(d) || person(v) || health(v) < WORTH || o.feuds > FEUD; if (ends) { o.feud = false; o.pause = PAUSE; if (fights(d) && !(v && person(v))) f.call(MUST_DO, b.ai, GATHERS, 1); } }
        const bool free = o.feud || d == GATHERS || d == AMBUSH || d == ROAMS; if (!free || o.heals) continue;
        /* he is hit: he turns on whoever it was. A person right in front of him: the same */
        if (ptr(by) && by != v && foe(b.v, by) && len(at(by) - at(b.v)) < HIT_FAR && rnd() < L.turns) { const bool man = person(by); if (man ? after_him(bot, n, by) < L.most : wild && health(by) > WORTH) { if (give(f, b, by)) { o.feud = !man; o.feuds = 0; s_did.turned++; continue; } } }
        if (const P3 p = at(b.v), front = nose(b.v); (i + s_turn) % 4 == 0) for (int k = 0; k < (int)PLACES; k++) {
            const uint32_t w = seat(k) ? vehicle((uint32_t)k) : 0; if (!w || !person(w) || w == v || !foe(b.v, w)) continue; const P3 to = at(w) - p; const double l = len(to); if (l > SEEN_BY || std::fabs(to.z) > 30 || dot(to, front) < l * .85 || after_him(bot, n, w) >= L.most) continue;
            if (give(f, b, w)) { o.feud = false; s_did.passed++; break; } }
        if (o.feud || given || !wild || o.pause > 0 || (does(b.ai) != GATHERS && does(b.ai) != ROAMS)) continue;
        uint32_t best = 0; double least = FEUD_FAR; const P3 p = at(b.v); for (int k = 0; k < n; k++) { const uint32_t w = bot[k].v; if (!foe(b.v, w) || health(w) < WORTH + .1f) continue; const double l = len(at(w) - p) + FEUD_CROWD * after_him(bot, n, w); if (l < least) { least = l; best = w; } }
        if (best) { given = true; if (give(f, b, best)) { o.feud = true; o.feuds = 0; s_did.feuds++; } else o.pause = PAUSE; } }
}

/* ---- around the thought of one ---- */
void tm_bots_head_before(ppu_context* ctx, uint32_t ai)
{
    const Cost cost;
    const uint32_t v = ptr(ai) ? vm_read32(ai) : 0; const int me = place(v); if (me < 0) return; One& o = s_one[me]; o.v = 0; if (!on() || off_for_a_test() || !there(v)) return;
    const Level& L = LEVELS[s_level = level()]; const TmBot b = { ai, v, me }; o.v = v; o.real = vm_f32(ai + A_SKILL); o.lent = L.skill; s_dt = step();
    const bool orders = s_directed && !(tm_bots_ring() && tm_bots_drives_in(ai)) && vm_read8(MODE) < 6; const uint32_t d0 = does(ai); if (d0 > 7 && d0 != ROAMS) { o.v = 0; return; }      /* the truck, somebody who is held, the title's special orders */
    if (!orders && o.heals) { no_box(o, 0); if (d0 == DRIVES && !tm_bots_ring()) { Frame f(ctx); come_back(f, b, o); } }      /* nobody drives any more, or the ring calls */
    const float fuel = vm_f32(v + V_TURBO); if (orders) flight_and_health(ctx, b, o, L, (uint32_t)(s_turn % (int)PLACES) == (uint32_t)me); if (vm_f32(v + V_TURBO) > fuel) wf(v + V_TURBO, fuel);      /* (an order to flee fills it) */
    const uint32_t d = does(ai), bits = vm_read32(ai + A_BITS); if (fights(d)) wf(ai + A_NOT_STRAIGHT, 0);
    o.turbo = vm_f32(v + V_TURBO); o.energy = vm_f32(v + V_ENERGY); o.shots = vm_read32(ai + A_SHOTS); o.quiet += s_dt; o.held = o.asked = false; wf(ai + A_SKILL, L.skill); wf(SINCE_SHIELD, 100);      /* the shield: his own clock, not one for all */
    const float far_ = vm_f32(ai + A_TO_PREY), front = vm_f32(ai + A_NOSE); const uint32_t w = vm_read32(ai + A_WEAPON); const bool sees = bits & B_SEES;
    if (!fights(d) && sees && front > .9f && far_ < 700 && o.quiet > L.gap) { o.asked = true; o.shot = vm_f32(SINCE_SHOT); wf(SINCE_SHOT, 10); }
    /* rounds that fly ahead (8 to B, F, 12h, 14h): nobody there, none leaves. 0x0051B550 lets nobody shoot in the half second after a freeze: that is lent */
    if ((w >= 8 && w <= 0xB) || w == 0xF || w == 0x12 || w == 0x14) if (const float reach = w == 9 || w == 0xF || w == 0x12 ? 1000.f : 600.f; far_ > reach || (std::fabs(front) < (w == 9 ? L.angle - .35f : L.angle)) || (!sees && far_ > 250)) { o.held = true; o.freeze = vm_f32(SINCE_FREEZE); wf(SINCE_FREEZE, 0); }
}
void tm_bots_head_after(ppu_context*, uint32_t ai)
{
    const Cost cost;
    const uint32_t v = ptr(ai) ? vm_read32(ai) : 0; const int me = place(v); if (me < 0) return; One& o = s_one[me]; if (!o.v || o.v != v) return; const Level& L = LEVELS[s_level]; const float dt = s_dt;
    if (vm_f32(ai + A_SKILL) == o.lent) wf(ai + A_SKILL, o.real);      /* another one now: he has just been made anew */
    const float own = SKILLS[s_level]; if (const float t = vm_f32(v + V_TURBO); t > o.turbo) wf(v + V_TURBO, std::max(o.turbo, std::min(t, own))); if (const float e = vm_f32(v + V_ENERGY); e > o.energy) wf(v + V_ENERGY, std::max(o.energy, std::min(e, own)));
    if (o.held) { wf(SINCE_FREEZE, o.freeze); s_did.held++; } if (o.asked && vm_f32(SINCE_SHOT) >= 10) wf(SINCE_SHOT, o.shot);
    if (const uint32_t n = vm_read32(ai + A_SHOTS); n > o.shots) { o.quiet = 0; const bool beside = rnd() < L.beside; vm_write32(v + V_BESIDE, beside); s_did.shots++; s_did.beside += beside; }
    const uint32_t pad = vm_read32(ai + A_PAD); if (!ptr(pad) || !there(v)) { o.known = false; return; }
    const P3 p = at(v); if (!o.known || dt <= 0) { o.was = p; o.known = true; o.moved = false; o.speed = 0; o.hangs = o.holds = o.go = o.back = o.turn = o.evade = o.clinch = o.past = 0; return; }
    const double step = len(p - o.was); o.was = p; if (step > 60) { o.moved = false; o.hangs = o.back = 0; return; } o.speed += ((float)step / dt - o.speed) * std::min(1.f, dt / .12f); if (o.speed > 40) { o.moved = true; o.backs = 0; } o.shield = std::max(0.f, o.shield - dt);
    if (frozen(v) || !o.moved || (tm_bots_ring() && tm_bots_drives_in(ai))) { o.hangs = o.holds = o.go = o.back = o.turn = o.evade = o.clinch = o.past = 0; return; }
    /* a wall: back at once with the wheel the other way round; the second time the title looks for another point, too. (Back is gas below 0: +68 only brakes) */
    if (o.back > 0) { o.back -= dt; press(pad, -1, 0, 0); wf(pad + P_STEER, -o.wheel); if (o.back <= 0 && o.backs > 1) wf(ai + A_STUCK, 10.5f); return; }
    /* near his prey the title stands on the brake (SEEN: every tenth second of a fight, two of them nose to nose): he goes on and turns to him */
    if (fights(does(ai)) && (vm_read32(ai + A_BITS) & B_SEES) && vm_f32(pad + P_BACK) > .4f && o.speed < FIGHTS_AT && vm_f32(ai + A_TO_PREY) < 400) { press(pad, 1, 0, 0); if (vm_f32(ai + A_NOSE) < .9f) wf(pad + P_STEER, vm_f32(ai + A_SIDE) > 0 ? 1.f : -1.f); }
    o.holds = o.go <= 0 && vm_f32(pad + P_BACK) > .4f && o.speed < SLOW && does(ai) != AMBUSH ? o.holds + dt : 0;
    if (o.holds > HOLDS) { o.holds = 0; o.go = GO; o.wheel = rnd() < .5f ? 1.f : -1.f; s_did.goes++; }
    if (o.go > 0) { o.go -= dt; press(pad, 1, 0, 0); if (fights(does(ai)) && vm_f32(ai + A_TO_PREY) < 90 && vm_f32(ai + A_NOSE) > .3f) wf(pad + P_STEER, o.wheel); }      /* past him, not into him */
    o.hangs = vm_f32(pad + P_GAS) > .4f && o.speed < SLOW ? o.hangs + dt : 0; if (o.hangs > HANGS) { o.hangs = o.clinch = o.past = 0; o.backs++; if (o.last) { const P3 q = point(o.box >= 0 && box_node(o.box) ? box_node(o.box) + 0x40u : o.by); const float to[1][4] = { { (float)q.x, (float)q.y, (float)q.z, 0 } }; float far_ = HEAL_FAR; tm_bots_by_road({ ai, v, me }, to, 1, o.by, &far_, &o.by); o.last = false; }      /* something stands between: from the other side */
        o.go = 0; o.back = BACK * std::min(2.2f, .6f + .4f * (float)o.backs) + .5f * rnd(); const float s = vm_f32(pad + P_STEER); o.wheel = std::fabs(s) > .2f ? (s > 0 ? 1.f : -1.f) : rnd() < .5f ? 1.f : -1.f; s_did.backs++; return; }
    /* a missile */
    if (P3 way{}; o.evade <= 0 && danger(o, { ai, v, me }, L, way)) {
        const float s = dot(right(v), way) > 0 ? -1.f : 1.f;      /* steer +1 = to the right */
        const float price = vm_f32(0x00F3D7F4u) * vm_f32(0x00F474F4u + 40u * (vm_read32(v + V_TYPE) - 900u));
        if (o.shield <= 0 && rnd() < L.shield && price > 0 && vm_f32(v + V_ENERGY) > price) { vm_write32(pad + P_KEYS, vm_read32(pad + P_KEYS) | 4u); o.shield = 9; s_did.shields++; }
        else { o.evade = .4f; o.evade_to = s; if (vm_f32(v + V_TURBO) > .5f && o.speed > 60) { wf(pad + P_DASH, s); s_did.dash++; } } }
    if (o.evade > 0) { o.evade -= dt; wf(pad + P_STEER, o.evade_to); return; }
    /* the last bit to the health: no road leads there, straight at it */
    if (const uint32_t q = o.heals && does(ai) == DRIVES ? box_node(o.box) : 0) if (const P3 to = point(q + 0x40u) - p; std::hypot(to.x, to.y) < HEAL_LAST && std::fabs(to.z) < 30 && (o.last || len(to) < HEAL_NEXT || len(point(o.by) - p) < HEAL_NEXT)) {
        o.last = true;
        const double l = std::max(1.0, std::hypot(to.x, to.y)); const float ahead = (float)(dot(nose(v), to) / l), aside = (float)(dot(right(v), to) / l); const bool past = ahead < .3f;
        press(pad, past && o.speed > 45 ? 0.f : 1.f, 0, past && o.speed > 70 ? 1.f : 0.f); wf(pad + P_STEER, past ? (aside > 0 ? 1.f : -1.f) : std::clamp(aside * 2.5f, -1.f, 1.f)); if (past && o.speed > 35) vm_write32(pad + P_HAND, vm_read32(pad + P_HAND) | 0x80000000u); return; }
    /* so near that nobody has the other in front: away from him, straight on with turbo, and back with the nose on him. No road is asked for these few seconds; a wall ends it (above) */
    const uint32_t d = does(ai); const float far_ = vm_f32(ai + A_TO_PREY), front = vm_f32(ai + A_NOSE); if (!fights(d)) { o.turn = o.clinch = o.past = 0; return; }
    if (o.past > 0) { o.past -= dt; if (far_ > PAST_FAR || (o.past < PAST - 1 && o.speed < 30)) o.past = 0; else { o.turn = 0; press(pad, 1, vm_f32(v + V_TURBO) > .1f ? 1.f : 0.f, 0); wf(pad + P_STEER, front < .2f ? 0 : vm_f32(ai + A_SIDE) > 0 ? -.5f : .5f); return; } }
    o.clinch = far_ < CLINCH && front < L.angle ? o.clinch + dt : std::max(0.f, o.clinch - 2 * dt); if (o.clinch > CLINCH_FOR) { o.clinch = 0; o.past = PAST; s_did.apart++; }
    /* whom he attacks and sees */
    if (!(vm_read32(ai + A_BITS) & B_SEES)) { o.turn = 0; return; }
    if (front < L.side && far_ > 35 && far_ < NEAR_TURN && o.speed > 35) o.turn += dt; else o.turn = 0;
    if (o.turn > .15f && o.turn < 2.5f) { if (o.turn - dt <= .15f) s_did.hand++; press(pad, 1, 0, 0); wf(pad + P_STEER, vm_f32(ai + A_SIDE) > 0 ? 1.f : -1.f); vm_write32(pad + P_HAND, vm_read32(pad + P_HAND) | 0x80000000u); }
    else if (front > .95f && far_ > L.turbo && vm_f32(pad + P_GAS) > .5f && vm_f32(v + V_TURBO) > .1f && (vm_read32(ai + A_BITS) & B_STRAIGHT)) wf(pad + P_TURBO, 1);
}
void tm_bots_head_log()      /* own builds: behind the line of tm_bots_director.cpp, every five seconds */
{
    fprintf(stderr, "[bots] head, level %d: flights %d cut %d, health %d got %d, feuds %d, turned %d passed %d, walls %d, off the brake %d, handbrake %d, dash %d shield %d, shots %d beside %d, apart %d, pictures held %d, cost %.3f ms a picture, most %.3f\n", s_level, s_did.flights, s_did.short_, s_did.heals, s_did.healed, s_did.feuds, s_did.turned, s_did.passed, s_did.backs, s_did.goes, s_did.hand, s_did.dash, s_did.shields, s_did.shots, s_did.beside, s_did.apart, s_did.held, s_cost.sum / std::max(1, s_cost.pictures), s_cost.most); s_did = {}; s_cost = {};
}
