// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * The director of the computer drivers in online matches. BCUS98106 1.06.
 *
 * The title gives its bots their orders from one place (0x017E1F10, once a frame on the PC that drives them): so many attack, one lies in ambush, the others gather weapons near the people. In a CHALLENGE that is 0x00516208: two attackers for
 * one person, three when there are more, given out anew every five seconds, and whoever stops attacking is replaced in the very next picture. In a room it is 0x00514940, which was never finished: ONE attacker for each person, chosen by his
 * number in a list and not by his way, sent anew every five seconds only, nobody instead of him when he flees or dies, no ambush. MEASURED with five bots (12-30): .9 attackers instead of 2.0, half as many specials, three of four bots
 * standing by. In the ELECTRIC CAGE (0x00518088, made for one event of the story) nobody attacks at all: each has a point of the area to drive to and stands on it with his brakes on.
 * 0x00516208 itself can not be called online: it takes the number of a person in a list for his place and for the number of his car, which is the same only offline (places 0 to 3 without a gap). So what it does is done here with real
 * places, in every type of match, for up to 18 cars; each order is still given by the title's own routines (0x004F2620, 0x004F25D8), and how a bot carries it out (his way, aim, weapons, specials, turbo, flight) is the title's.
 * No number of a car, a weapon or a difficulty is touched.
 *
 *   TEAMS     each side has its own: its bots go after the people of the other side, and where that has none, after its bots.
 *   CAGE      a bot inside the area gets the same orders as in a Death Match, after people who are inside; who gathers does it from place to place of the area. A bot outside drives in, at once and to a place of his own, by the title's own
 *             state for that (7: full throttle and turbo, 0x004F4228), and shoots at whom he meets (tm_watch_bots.cpp). The place is the nearest by ROAD, and the shortest way there is worked out here (struct Roads) and put where the title keeps the way
 *             it has found: its own search is right only after many pictures and gets better for one bot in a picture, so some of them drove round half the map (SEEN 12-30: 4700 ft instead of 1300). Who is really stuck is put in: tm_cage.cpp.
 *   NOBODY    drives, somebody watches: tm_watch_bots.cpp.
 *   > 4 PEOPLE 0x00518D90 writes each bot's way to every person into a table for four and with more over his clocks behind it (0x7CFC: when he last dodged, fled, was hit). They are put back.
 *
 * TM_BOTS_LOG=1 (own builds): a line every five seconds.
 */
#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <utility>
#include <vector>
#include "tm_bots_director.h"
#include "tm_cage.h"
#include "tm_cage_places.h"
#include "tm_guest.h"
#include "tm_test_env.h"
#include "tm_watch.h"
#include "tm_watch_in.h"
using namespace tm_watch_in;

namespace {
constexpr uint32_t BOSS = 0x017E1F10u, B_CLOCK = 0x70u /* seconds since the title's last orders; above 5 it gives some */, B_HIT_MOST = 0x50u, B_HIT_LEAST = 0x54u, B_PEOPLE = 0x27Cu, B_BOTS = 0x280u, B_LOOKED = 0x28Cu /* whose ways it measured in this frame */, B_MARKS = 0x298u /* 32 */,
    LIST = TM_E18_DOORS ? 0x7F406200u : BOSS + 0x10u /* the bots */, POINTS = 0x017E73A0u, REGIONS = 0x0180C090u, SPECIAL_LEVEL = 0x012209E4u, STEP = 0x017DFE70u, D_PLACE = 0x951Cu;
constexpr uint32_t A_TARGET = 0x08u, A_NEXT = 0x10u, A_NOW = 0x14u, A_WAY = 0x150u /* the way the title has found: where to; +4: where the search goes */, A_DOES = 0x7B60u, A_HOW = 0x7B6Cu, A_ARMS = 0x7C04u, A_TO_PREY = 0x7CACu, A_WAYS = 0x7CECu, A_CLOCKS = 0x7CFCu, A_ATTACKS = 0x7D1Cu, A_SKILL = 0x7E04u, A_STANDS_BY = 0x7E10u, A_THERE = 0x7E74u, A_PREY = 0x7EA4u, A_REGION = 0x88B0u, A_BITS = 0x8904u;
constexpr uint32_t A_PAD = 0x7A80u, P_GAS = 0x5Cu, P_TURBO = 0x60u, P_BACK = 0x68u;      /* what he presses, 0.0 to 1.0 */
constexpr uint32_t V_NUMBER = 0x4F54u, V_POINT = 0x59A8u, V_STANDS = 0x59D0u, V_STATE = 0x95u;
constexpr uint32_t SET_PREY = 0x004F25D8u /* (driver, vehicle) */, SET_DOES = 0x004F2620u /* (driver, order): he may refuse, a bot who flees or is in the middle of it does */, MUST_DO = 0x004F20A8u /* (driver, order, 1) */, SET_TARGET = 0x0051EA50u /* (driver, point) */, NEXT_WAY = 0x004F1794u,
    POINT_OF = 0x00543F8Cu /* (points, region) */, SET_REGION = 0x00514414u /* (boss, driver, region) */;
enum { FLEES = 2, GATHERS = 3, AMBUSH = 4, ATTACKS = 5, CLOSE = 6, DRIVES_IN = 7, SPECIAL = 0xD };
constexpr float EVERY = 5, EVERY_STANDING = 20, STANDS = 10, FAR_FIRST = 123456, IDLE = 6 /* s */, IDLE_FAR = 400 /* ft: who stands so long so far from his prey does not get there (SEEN 12-30, map 4: an attacker without a way stood for 110 s): somebody else, and he gathers */, OUT_FOR = 2.5f /* s outside, then he turns back */, OUT_BY = 100 /* ft: at once */, IN_BY = 40, HANGS_BY = 20 /* ft */, HANGS = 2.5f /* s on one spot on his way in: he hangs on something */, BACK = 1.4f /* s he backs up then */, EDGE = 30 /* ft: a person so near still counts as inside */;
constexpr int SPOTS = 18, CLOCKS = 14;

using Bot = TmBot;
struct One { uint32_t ai = 0, clocks[CLOCKS] = {}; bool kept = false, thought = false, out = false /* of the ring */; float outside = 0; int spot = -1; float still = 0, back = 0; int times = 0; P3 was = {}; } s_one[PLACES];
uint32_t s_level; float s_since; int s_area = -1; std::chrono::steady_clock::time_point s_last; float s_shown; int s_choices /* how many may still choose their way in this picture */, s_seen, s_attackers, s_none;

bool ptr(uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }
float step() { double d; const uint64_t b = vm_read64(STEP); memcpy(&d, &b, 8); return d > 0 && d < 10 ? (float)std::min(d, 0.1) : 0; }
void wf(uint32_t a, float f) { union { float f; uint32_t u; } x; x.f = f; vm_write32(a, x.u); }
uint32_t rnd(uint32_t n) { static uint32_t x = 0x2545F491u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x % n; }
P3 point(uint32_t p) { return { vm_f32(p), vm_f32(p + 4), vm_f32(p + 8) }; }
P3 at(uint32_t v) { return point(vm_read32(v + V_NODE) + 0x40u); }
bool lies(uint32_t v) { return vm_read32(v + V_ON_MAP) >> 31; }
bool there(uint32_t v) { return ptr(v) && vm_read32(v + V_LOADED) == 4u && (vm_read32(v + V_ON_MAP) >> 30 & 1u) && ptr(vm_read32(v + V_NODE)); }
bool busy(uint32_t ai) { const uint32_t v = vm_read32(ai); const uint8_t a = vm_read8(v + V_STATE), b = vm_read8(v + V_STATE + 1); return a == 4 || a == 2 || b == 1 || b == 2; }      /* 0x0051D2B8 */
uint32_t does(const Bot& b) { return vm_read32(b.ai + A_DOES); }
/* How far one is from the other: the title's own measure (0x00546420), by the driving points next to them. */
float way(uint32_t a, uint32_t b)
{
    const uint32_t p = vm_read32(a + V_POINT), q = vm_read32(b + V_POINT); if (!ptr(p) || !ptr(q)) return (float)(1.75 * len(at(a) - at(b)));
    return (float)(1.75 * len(point(p) - point(q)) + len(at(a) - point(p)) + len(at(b) - point(q)));
}
bool person(uint32_t i) { const uint32_t w = vm_read32(driver_of(i) + C_WHO); return (w & 1u) && !(w & 6u) && !tm_watches(i); }
uint32_t side(uint32_t i) { return vm_read32(player(i) + P_SIDE) & 1u; }
void order(Frame& f, const Bot& b, uint32_t what) { f.call(SET_DOES, b.ai, what, 1); }
void after(Frame& f, const Bot& b, uint32_t v) { f.call(SET_PREY, b.ai, v); }

/* ---- the ring ---- */
struct Ring { bool on = false; float box[4]; uint32_t spot[SPOTS]; int spots = 0; } s_ring;
float outside(const P3& p) { const float* b = s_ring.box; const double x = std::max({ b[0] - p.x, p.x - b[1], 0.0 }), y = std::max({ b[2] - p.y, p.y - b[3], 0.0 }); return (float)std::sqrt(x * x + y * y); }
float depth(const P3& p) { const float* b = s_ring.box; return (float)std::min(std::min(p.x - b[0], b[1] - p.x), std::min(p.y - b[2], b[3] - p.y)); }
/* The title's roads: points of 40h bytes, up to five ways out (+20h, how many: +1Fh) and in (+30h, +1Eh). Costs as in 0x0053E1C0: narrow roads and marked ones count for more. */
struct Roads {
    static constexpr int MOST_POINTS = 1536; struct Point { P3 p; int wide; bool slow; int outs, ins; int16_t out[5], in[5]; } n[MOST_POINTS]; int points = 0; uint32_t table = 0; float far_[MOST_POINTS]; int16_t next[MOST_POINTS];
    void read()
    {
        table = vm_read32(POINTS + 4); points = std::min<int>((int)vm_read32(POINTS + 0xD0u), MOST_POINTS); for (int i = 0; i < points; i++) { const uint32_t a = table + 0x40u * (uint32_t)i; Point& c = n[i]; c.p = point(a); c.slow = vm_read16(a + 0x14u) >> 2 & 1u; c.wide = (int8_t)vm_read8(a + 0x1Du); c.ins = std::clamp<int>((int8_t)vm_read8(a + 0x1Eu), 0, 5); c.outs = std::clamp<int>((int8_t)vm_read8(a + 0x1Fu), 0, 5);
            for (uint32_t k = 0; k < 5; k++) { c.out[k] = (int16_t)vm_read16(a + 0x20u + 2 * k); c.in[k] = (int16_t)vm_read16(a + 0x30u + 2 * k); } }
    }
    int number(uint32_t p) const { return p >= table && p < table + 0x40u * (uint32_t)points ? (int)((p - table) / 0x40u) : -1; }
    float leg(int from, int to) const { const float d = (float)len(n[from].p - n[to].p) * (n[to].slow ? 2.0f : 1.0f); const int w = std::min(n[from].wide, n[to].wide); return d * (w < 12 ? 1.75f : w < 20 ? 1.25f : 1.0f); }
    void search(int from, bool back)      /* far_: how far every point is from this one; back: how far it is from every point to this one, and next: the point after each on the way here */
    {
        static std::vector<std::pair<float, int>> heap; heap.clear(); for (int i = 0; i < points; i++) { far_[i] = -1; next[i] = -1; } far_[from] = 0; heap.push_back({ 0.0f, from }); const std::greater<std::pair<float, int>> least;
        while (!heap.empty()) { std::pop_heap(heap.begin(), heap.end(), least); const auto [d, i] = heap.back(); heap.pop_back(); if (d > far_[i]) continue; const Point& c = n[i];
            for (int k = 0; k < (back ? c.ins : c.outs); k++) { const int j = back ? c.in[k] : c.out[k]; if (j < 0 || j >= points) continue; const float e = d + (back ? leg(j, i) : leg(i, j)); if (far_[j] < 0 || e < far_[j]) { far_[j] = e; next[j] = (int16_t)i; heap.push_back({ e, j }); std::push_heap(heap.begin(), heap.end(), least); } } }
    }
    void give(uint32_t ai, int to)      /* what the title has when its own search is over: (driver + 150h) +0, +4 where to, +20h, +1820h how far, +4820h, +5420h the next point, +7834h.. how far the search is */
    {
        search(to, true); const uint32_t w = ai + 0x150u, t = table + 0x40u * (uint32_t)to; vm_write32(w, t); vm_write32(w + 4, t);
        for (int i = 0; i < points; i++) { const float d = i == to ? 1 : far_[i]; const uint16_t k = i == to ? 0xFFFFu : (uint16_t)next[i]; for (uint32_t a : { 0x20u, 0x1820u }) wf(w + a + 4 * (uint32_t)i, d); for (uint32_t a : { 0x4820u, 0x5420u }) vm_write16(w + a + 2 * (uint32_t)i, k); }
        vm_write8(w + 0x7834u, 1); vm_write8(w + 0x7835u, 0); vm_write8(w + 0x7836u, 0); vm_write8(w + 0x7838u, 0); vm_write32(w + 0x7820u, 0); vm_write32(w + 0x7824u, 0);
    }
} s_roads;
int spot_for(const Bot& b, int not_this)      /* the nearest place of the area by road, one nobody else has yet if he can */
{
    int k = -1; float best = 0; const P3 here = at(b.v); int from = s_roads.number(vm_read32(b.ai + A_NOW)); if (from < 0) from = s_roads.number(vm_read32(b.v + V_POINT)); if (from >= 0) s_roads.search(from, false);
    for (int i = 0; i < s_ring.spots; i++) { if (i == not_this) continue; const int to = s_roads.number(s_ring.spot[i]); const float road = from >= 0 && to >= 0 ? s_roads.far_[to] : -1; float d = road >= 0 ? road : 20000 + (float)len(point(s_ring.spot[i]) - here); for (const One& o : s_one) if (&o != &s_one[b.place] && o.out && o.spot == i) d += 200; if (k < 0 || d < best) { k = i; best = d; } }
    return k;
}
void ring_frame(const Bot* bot, int n, float dt)
{
    s_ring.on = false; if (!tm_cage_on() || vm_read8(MODE)) { s_area = -1; return; }
    const int a = tm_cage_zone(s_ring.box, nullptr); if (a < 0) { s_area = -1; return; } s_ring.spots = 0; for (uint32_t k = 0; k < SPOTS; k++) if (const uint32_t p = tm_cage_places_point(k)) s_ring.spot[s_ring.spots++] = p; if (!s_ring.spots) return;
    s_ring.on = true; const bool moved = a != s_area; s_area = a; if (moved) { s_since = EVERY_STANDING + 1; for (One& o : s_one) o.spot = -1; s_roads.read(); } s_choices = 2;
    for (int i = 0; i < n; i++) {
        const Bot& b = bot[i]; One& o = s_one[b.place]; const P3 p = at(b.v); const float far_out = outside(p); o.outside = far_out > 0 ? o.outside + dt : 0;
        if (o.out ? far_out <= 0 && (depth(p) >= IN_BY || (o.spot >= 0 && len(point(s_ring.spot[o.spot % s_ring.spots]) - p) < IN_BY)) : far_out > 0 && (moved || o.outside > OUT_FOR || far_out > OUT_BY)) { o.out = !o.out; o.spot = -1; o.still = o.back = 0; o.times = 0; o.was = p; if (!o.out) s_since = std::max(s_since, EVERY_STANDING + 1); } }
}
bool go(ppu_context* ctx, const Bot& b, uint32_t p)      /* he drives to this point of the road and nowhere else */
{
    const uint32_t d = does(b); Frame f(ctx); if (d >= GATHERS && d <= CLOSE) f.call(SET_DOES, b.ai, DRIVES_IN, 1); else if (d == FLEES) f.call(MUST_DO, b.ai, DRIVES_IN, 1); if (does(b) != DRIVES_IN) return false;
    if (vm_read32(b.ai + A_TARGET) != p || vm_read32(b.ai + A_WAY) != p || vm_read32(b.ai + A_WAY + 4) != p) { if (const int to = s_roads.number(p); to >= 0 && (vm_read32(b.ai + A_WAY) != p || vm_read32(b.ai + A_WAY + 4) != p)) s_roads.give(b.ai, to); f.call(SET_TARGET, b.ai, p); f.call(NEXT_WAY, b.ai); }
    return true;
}
/* In front of each thought: which way he drives while he is outside; inside, where he goes when he is not after somebody. */
void ring_ways(ppu_context* ctx, const Bot& b, float dt)
{
    One& o = s_one[b.place]; const uint32_t d = does(b);
    if (o.out) {
        if (o.spot < 0) { if (s_choices-- <= 0) return; o.spot = spot_for(b, -1); } if (o.spot < 0) return;
        const P3 p0 = at(b.v); if (len(p0 - o.was) > HANGS_BY) { o.was = p0; o.still = 0; o.times = 0; } else o.still += dt; o.back = std::max(0.0f, o.back - dt);
        if (o.still > HANGS && o.back <= 0) { o.back = BACK; o.still = 0; if (++o.times % 2 == 0) o.spot = spot_for(b, o.spot); }      /* he hangs on something: back a little, the second time to another place */
        go(ctx, b, s_ring.spot[o.spot % s_ring.spots]); return; }
    if (d == DRIVES_IN) { Frame f(ctx); f.call(MUST_DO, b.ai, GATHERS, 1); s_since = std::max(s_since, EVERY_STANDING + 1); }
    if (const uint32_t now = does(b); now != GATHERS && now != AMBUSH) return;
    const uint32_t t = vm_read32(b.ai + A_TARGET); const bool crowd = vm_f32(b.ai + A_THERE) > 9;      /* the title sends him to another part of the map then, 0x0050AED8 */
    if (ptr(t) && !crowd && outside(point(t)) <= 0 && t != vm_read32(b.ai + A_NOW) && t != vm_read32(b.ai + A_NEXT)) return;
    const P3 here = at(b.v); int k = -1; for (int n = 0; n < 6; n++) { const int j = (int)rnd((uint32_t)s_ring.spots); if (k < 0 || (s_ring.spot[j] != t && len(point(s_ring.spot[j]) - here) > 120)) k = j; if (s_ring.spot[k] != t && len(point(s_ring.spot[k]) - here) > 120) break; }
    wf(b.ai + A_THERE, 0); Frame f(ctx); f.call(SET_TARGET, b.ai, s_ring.spot[k]);
}

/* ---- the orders of one side ---- */
struct Front { Bot bot[PLACES]; int bots = 0; uint32_t foe[PLACES]; int foes = 0; bool people = true /* its foes are people */; };
int nearest_foe(const Front& w, uint32_t v) { int k = -1; float best = 0; for (int j = 0; j < w.foes; j++) { const float d = way(v, w.foe[j]); if (k < 0 || d < best) { k = j; best = d; } } return k; }
uint32_t prey_of(uint32_t ai) { const uint8_t n = vm_read8(ai + A_PREY); const uint32_t v = n < PLACES ? vm_read32(VEHICLES + 4u * n) : 0; return there(v) ? v : 0; }
bool ambush(const Front& w, const Bot& b)      /* 0x00514E30 */
{
    const uint32_t v = prey_of(b.ai); if (!v || !(vm_f32(b.ai + A_SKILL) >= .3f) || !(vm_f32(b.ai + A_STANDS_BY) < 1) || !(vm_f32(b.ai + A_ARMS) > .7f) || !(vm_f32(b.ai + A_TO_PREY) < 1000)) return false;
    const float d = way(b.v, v); for (int i = 0; i < w.bots; i++) if (const Bot& o = w.bot[i]; o.ai != b.ai && does(o) == AMBUSH && prey_of(o.ai) == v && way(o.v, v) < d) return false;
    return true;
}
void regions(Frame& f, const Front& w)      /* 0x00515B10: who does not attack gathers near the people, each at a place of his own */
{
    int n = 0; bool free[PLACES] = {}; for (int i = 0; i < w.bots; i++) { const Bot& b = w.bot[i]; vm_write32(b.ai + A_THERE, 0); vm_write32(b.ai + A_REGION, 0xFFFFFFFFu); free[i] = does(b) == GATHERS || does(b) == AMBUSH; n += free[i]; }
    const uint32_t last = vm_read32(REGIONS); bool used[SPOTS] = {};
    for (int q = 0; q < n; q++) {
        const uint32_t v = w.foe[q % w.foes]; uint32_t p = 0, r = 0; double best = 0; const P3 to = at(v);
        if (s_ring.on) { for (int k = 0; k < s_ring.spots; k++) if (!used[k]) { const double d = len(point(s_ring.spot[k]) - to); if (!p || d < best) { p = s_ring.spot[k]; r = (uint32_t)k; best = d; } } }
        else for (uint32_t k = 1; k <= last && k < 32; k++) if (!vm_read8(BOSS + B_MARKS + k)) { const uint32_t c = f.call(POINT_OF, POINTS, k); if (!ptr(c)) continue; const double d = len(point(c) - to); if (!p || d < best) { p = c; r = k; best = d; } }
        if (!p) return;
        int i = -1; best = 0; for (int k = 0; k < w.bots; k++) if (free[k]) { const double d = len(point(p) - at(w.bot[k].v)); if (i < 0 || d < best) { i = k; best = d; } }
        if (i < 0) return; free[i] = false; after(f, w.bot[i], v); if (s_ring.on) { used[r] = true; f.call(SET_TARGET, w.bot[i].ai, p); } else f.call(SET_REGION, BOSS, w.bot[i].ai, r); }
}
void hand_out(Frame& f, const Front& w, int hunters)      /* 0x00515FE0, 0x00515D58: the nearest attack, person after person */
{
    const uint32_t most = vm_read32(BOSS + B_HIT_MOST), least = vm_read32(BOSS + B_HIT_LEAST); bool has[PLACES] = {}; const int targets = w.people ? w.foes : 1, all = hunters * targets;
    for (int n = 0; n < w.bots; n++) {
        const bool attack = n < all; int best = -1; float d0 = FLT_MAX; uint32_t prey = 0;
        for (int i = 0; i < w.bots; i++) {
            if (has[i]) continue; const Bot& b = w.bot[i]; if (busy(b.ai) || tm_bots_head_heals(b.place)) { has[i] = true; continue; } const uint32_t v = w.people ? w.foe[n % targets] : w.foe[nearest_foe(w, b.v)]; float d = way(b.v, v);
            if (attack && vm_f32(v + V_STANDS) > STANDS) { if (b.ai == least) d = 0; else if (b.ai == most) d += FAR_FIRST; else if (does(b) == ATTACKS) d += vm_f32(b.ai + A_ATTACKS) * 100; }      /* he stands: they take turns */
            if (vm_read32(b.ai + A_BITS) & (1u << 12 | 1u << 10) || (vm_f32(b.v + V_STANDS) > IDLE && d > IDLE_FAR)) d += FAR_FIRST; if (d < d0) { d0 = d; best = i; prey = v; } }
        if (best < 0) break; const Bot& b = w.bot[best]; has[best] = true; if (tm_bots_head_feud(b.place)) { if (!attack) continue; tm_bots_head_taken(b.place); } after(f, b, prey); if (!(vm_read32(b.ai + A_BITS) >> 12 & 1u)) order(f, b, attack ? ATTACKS : GATHERS); }
    if (w.foes) regions(f, w);
}
void every_frame(Frame& f, const Front& w, int hunters)      /* 0x005150F0: never one attacker too few */
{
    const int targets = w.people ? w.foes : 1, waits = [&] { int n = 0; for (int i = 0; i < w.bots; i++) n += does(w.bot[i]) == AMBUSH; return n; }();
    for (int j = 0; j < targets; j++) {
        int n = 0; for (int i = 0; i < w.bots; i++) { const Bot& b = w.bot[i]; const uint32_t d = does(b); if (w.people && tm_bots_head_feud(b.place)) continue; n += d == ATTACKS || (d == SPECIAL && (!w.people || prey_of(b.ai) == w.foe[j])) || vm_read32(b.ai + A_HOW) == 3u; }
        for (; n < hunters; n++) {
            int best = -1; float d0 = 0; for (int i = 0; i < w.bots; i++) if (does(w.bot[i]) == GATHERS || (w.people && tm_bots_head_feud(w.bot[i].place))) { const uint32_t v = w.people ? w.foe[j] : w.foe[nearest_foe(w, w.bot[i].v)]; const float d = way(w.bot[i].v, v); if (best < 0 || d < d0) { best = i; d0 = d; } }
            if (best < 0) break; const Bot& b = w.bot[best]; tm_bots_head_taken(b.place); after(f, b, w.people ? w.foe[j] : w.foe[nearest_foe(w, b.v)]); order(f, b, ATTACKS); } }
    for (int i = 0; i < w.bots; i++) { const uint32_t d = does(w.bot[i]); if (d == GATHERS ? !waits && ambush(w, w.bot[i]) : d == AMBUSH && !ambush(w, w.bot[i])) order(f, w.bot[i], d == GATHERS ? AMBUSH : GATHERS); }
}

int bots(Bot* b)      /* all that drive here and are whole */
{
    int n = 0; const uint32_t count = std::min(vm_read32(BOSS + B_BOTS), 32u);
    for (uint32_t k = 0; k < count && n < (int)PLACES; k++) { const uint32_t ai = vm_read32(LIST + 4 * k), v = ptr(ai) ? vm_read32(ai) : 0; if (!there(v) || lies(v)) continue; const uint32_t d = vm_read32(v + 0x41F0u), i = ptr(d) ? vm_read32(d + D_PLACE) : PLACES; if (i >= PLACES || !seat((int)i) /* the truck with health at place 15 has an order of its own */ || !(vm_read32(d + C_WHO) & 2u)) continue; b[n++] = { ai, v, (int)i }; }
    return n;
}
void clocks_back()      /* what 0x00518D90 wrote behind its table in this frame */
{
    const uint32_t people = vm_read32(BOSS + B_PEOPLE), k = vm_read32(BOSS + B_LOOKED); if (people <= 4 || k >= 32) return; const uint32_t ai = vm_read32(LIST + 4 * k); if (!ptr(ai)) return;
    for (const One& o : s_one) if (o.kept && o.ai == ai) { const int n = std::min<int>(CLOCKS, (int)people - 4); for (int i = 0; i < n; i++) vm_write32(ai + A_CLOCKS + 4 * (uint32_t)i, o.clocks[i]); return; }
}
void frame(ppu_context* ctx, float dt)      /* once a frame, before the first of them thinks */
{
    clocks_back(); Bot all[PLACES]; const int n = bots(all); ring_frame(all, n, dt); if (s_ring.on) vm_write32(BOSS + B_CLOCK, 0);
    uint32_t foe[2][PLACES]; int foes[2] = {}, people = 0; const int mode = vm_read8(MODE); const bool teams = sides(mode);
    for (uint32_t i = 0; i < PLACES; i++) { if (!seat((int)i) || !person(i)) continue; people++; const uint32_t v = vehicle(i); if (!there(v) || (s_ring.on && outside(at(v)) > EDGE)) continue; const uint32_t s = teams ? side(i) : 0; foe[s][foes[s]++] = v; }
    if (!people) { tm_bots_head_frame(ctx, all, n, dt, 0); return; }      /* nobody drives: tm_watch_bots.cpp */
    vm_write32(BOSS + B_CLOCK, 0);      /* the title's own orders for a room stay away */
    s_since += dt; const int hunters = tm_bots_head_hunters(people, n); bool stands = foes[0] + foes[1] > 0; for (int s = 0; s < 2; s++) for (int j = 0; j < foes[s]; j++) stands &= vm_f32(foe[s][j] + V_STANDS) > STANDS;
    const bool anew = s_since > (stands ? EVERY_STANDING : EVERY); if (anew) { s_since = 0; for (uint32_t k = 0; k < 32; k++) vm_write8(BOSS + B_MARKS + k, 0); }
    Frame f(ctx); int attackers = 0;
    for (uint32_t s = 0; s < (teams ? 2u : 1u); s++) {
        Front w; for (int i = 0; i < n; i++) if ((!teams || side((uint32_t)all[i].place) == s) && !(s_ring.on && s_one[all[i].place].out)) w.bot[w.bots++] = all[i];
        const uint32_t o = teams ? s ^ 1u : 0; for (int j = 0; j < foes[o]; j++) w.foe[w.foes++] = foe[o][j];
        if (!w.foes && teams) { w.people = false; for (int i = 0; i < n; i++) if (side((uint32_t)all[i].place) == o) w.foe[w.foes++] = all[i].v; }
        if (!w.bots) continue;
        if (!w.foes) { if (s_ring.on) for (int i = 0; i < w.bots; i++) if (const uint32_t d = does(w.bot[i]); d == ATTACKS || d == CLOSE) order(f, w.bot[i], GATHERS); continue; }      /* all people lie in pieces or are outside of the ring: nobody drives out after them */
        if (anew) hand_out(f, w, hunters); else every_frame(f, w, hunters); for (int i = 0; i < w.bots; i++) attackers += does(w.bot[i]) == ATTACKS || does(w.bot[i]) == CLOSE; }
    tm_bots_head_frame(ctx, all, n, dt, people);
    static const bool log = tm_test_env("TM_BOTS_LOG") != nullptr; if (!log) return; s_seen++; s_attackers += attackers; s_none += !attackers; if ((s_shown += dt) < 5) return;
    fprintf(stderr, "[bots] orders: %d people, %d bots%s, attackers %.2f, nobody %.0f %%:", people, n, s_ring.on ? " (ring)" : "", (double)s_attackers / s_seen, 100.0 * s_none / s_seen); for (int i = 0; i < n; i++) fprintf(stderr, " %d%s:%u>%u", all[i].place, s_one[all[i].place].out ? "o" : "", does(all[i]), vm_read8(all[i].ai + A_PREY)); fputc('\n', stderr); tm_bots_head_log(); fflush(stderr); s_shown = 0; s_seen = s_attackers = s_none = 0;
}
int place_of(uint32_t ai) { const uint32_t v = ptr(ai) ? vm_read32(ai) : 0, d = ptr(v) ? vm_read32(v + 0x41F0u) : 0, i = ptr(d) ? vm_read32(d + D_PLACE) : PLACES; return i < PLACES ? (int)i : -1; }
}   // namespace

void tm_bots_direct(ppu_context* ctx, uint32_t ai)
{
    if ((int32_t)vm_read32(CLIENT) <= 0 || vm_read8(MODE) >= 6 || vm_read32(SPECIAL_LEVEL) == 8u) { s_ring.on = false; tm_bots_head_rest(); return; }      /* not ours (a CHALLENGE, the story): nor is the ring of the room he has left, tm_bots_thought() would go on with it */
    const int me = place_of(ai); if (me < 0) return;
    const auto now = std::chrono::steady_clock::now(); const uint32_t level = vm_read32(LEVEL); if (level != s_level || now - s_last > std::chrono::seconds(3)) { s_level = level; for (One& o : s_one) o = One(); tm_bots_head_new(); s_roads.points = 0; s_since = EVERY + 1; s_area = -1; } s_last = now;      /* another match, or this PC drives them from now on */
    static float dt; if (s_one[me].thought) for (One& o : s_one) o.thought = false; bool first = true; for (const One& o : s_one) first &= !o.thought; if (first) { dt = step(); frame(ctx, dt); } s_one[me].thought = true;
    if (s_ring.on) if (const uint32_t v = vm_read32(ai); there(v) && !lies(v)) ring_ways(ctx, { ai, v, me }, dt);
}
void tm_bots_thought(uint32_t ai)
{
    const int me = place_of(ai); if (me < 0) return; One& o = s_one[me]; if (s_ring.on && o.out && o.back > 0) if (const uint32_t pad = vm_read32(ai + A_PAD); ptr(pad)) { wf(pad + P_GAS, 0); wf(pad + P_TURBO, 0); wf(pad + P_BACK, 1); }
    if (vm_read32(BOSS + B_PEOPLE) <= 4) return; o.ai = ai; o.kept = true; for (uint32_t i = 0; i < CLOCKS; i++) o.clocks[i] = vm_read32(ai + A_CLOCKS + 4 * i);
}
int tm_bots_by_road(const TmBot& b, const float (*place)[4] /* x, y, z, so much farther away */, int n, uint32_t not_by, float* most, uint32_t* by)      /* the nearest of these places by road, -1: none; most: how far at most, then how far it is; by: the point of the road next to it, not this one. One without a road at its own height (a roof) does not count */
{
    if (!s_roads.points) s_roads.read(); int from = s_roads.number(vm_read32(b.ai + A_NOW)); if (from < 0) from = s_roads.number(vm_read32(b.v + V_POINT)); if (from < 0) return -1; s_roads.search(from, false); int best = -1; float least = *most;
    for (int k = 0; k < n; k++) {
        int j = -1; double d0 = 0; const P3 p = { place[k][0], place[k][1], place[k][2] }; for (int i = 0; i < s_roads.points; i++) { if (s_roads.table + 0x40u * (uint32_t)i == not_by) continue; const P3 d = s_roads.n[i].p - p; const double l = d.x * d.x + d.y * d.y + d.z * d.z; if (j < 0 || l < d0) { j = i; d0 = l; } }
        if (j < 0 || std::fabs(s_roads.n[j].p.z - p.z) > 28 || d0 > 185.0 * 185.0 || s_roads.far_[j] < 0) continue; if (const float d = s_roads.far_[j] + (float)std::sqrt(d0) + place[k][3]; d < least) { least = d; best = k; *by = s_roads.table + 0x40u * (uint32_t)j; } }
    *most = least; return best;
}
bool tm_bots_go(ppu_context* ctx, const TmBot& b, uint32_t p) { return go(ctx, b, p); }
bool tm_bots_ring() { return s_ring.on; }
bool tm_bots_drives_in(uint32_t ai) { const int me = place_of(ai); return !s_ring.on || me < 0 || s_one[me].out; }
