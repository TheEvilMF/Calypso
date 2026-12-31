// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The ring's clock without the game: src/tm_cage_clock.h with several PCs, each with a clock and a picture rate of its own, a line that loses and delays packets, somebody who comes late, a host who leaves, a clock set back.
 *   tests\cage\bench.bat */
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include "../../src/tm_cage_clock.h"
static int bad; static void need(bool ok, const char* what) { if (!ok) { bad++; printf("  WRONG: %s\n", what); } }
static uint32_t rnd() { static uint32_t s = 7; s = s * 1664525u + 1013904223u; return s >> 8; }
struct Packet { int64_t at; int to; bool host; int64_t ms; };
struct PC { CageClock c; int64_t off; double drift, picture; double next = 0; bool in = false; int moves = 0, sets = 0, back = 0, last = -1; int64_t mine(double t) const { return off + (int64_t)(t * drift); } };
struct Room {
    std::vector<PC> pc; std::vector<Packet> line; int host = 0; double loss = 0.02, delay = 60, jitter = 30; uint32_t number; int map; double t = 0;
    Room(int n, uint32_t no, int m) : number(no), map(m) { const double rates[] = { 60, 144, 240, 60, 90 }; for (int i = 0; i < n; i++) pc.push_back({ {}, (int64_t)rnd() * 100, 1 + (int(rnd() % 200) - 100) * 1e-6, 1000 / rates[i % 5] }); }
    void enter(int i, bool begins) { pc[i].c.load(number, map, begins); pc[i].in = true; pc[i].next = t; }
    void say(int i, bool to_all) { const int64_t ms = pc[i].c.time(pc[i].mine(t)); for (int k = 0; k < (int)pc.size(); k++) if (k != i && pc[k].in && (to_all || k == host)) if (rnd() % 10000 >= loss * 10000) line.push_back({ (int64_t)(t + delay + rnd() % 1000 / 1000.0 * jitter), k, i == host, ms }); }
    void run(double until, void (*each)(Room&) = nullptr)
    {
        for (; t < until; t += 1) {
            for (size_t k = 0; k < line.size();) if (line[k].at <= t) { const Packet p = line[k]; line.erase(line.begin() + k); PC& q = pc[p.to]; if (q.in && (p.host || (p.to == host && !q.c.knows))) q.c.word(p.ms + (int64_t)(delay + jitter / 2), q.mine(t)); } else k++;
            for (int i = 0; i < (int)pc.size(); i++) { PC& q = pc[i]; if (!q.in || q.next > t) continue; q.next = t + q.picture; const int before = q.c.step; const CageClock::What w = q.c.tick(q.mine(t)); if (w == CageClock::MOVED) q.moves++; if (w == CageClock::SET) q.sets++; if (q.c.step < before) q.back++;
                if (q.c.due(q.mine(t), i == host, w != CageClock::NOTHING)) say(i, i == host); }
            if (each) each(*this); }
    }
    double spread() { double lo = 1e18, hi = -1e18; for (PC& q : pc) if (q.in && q.c.knows) { const double v = (double)q.c.time(q.mine(t)); lo = v < lo ? v : lo; hi = v > hi ? v : hi; } return hi - lo; }
    int same() { int a = -2; for (PC& q : pc) if (q.in && q.c.knows) { if (a == -2) a = q.c.step; else if (a != q.c.step) return 0; } return 1; }
};
static double s_apart, s_worst; static void watch(Room& r) { if (!r.same()) s_apart++; const double s = r.spread(); if (s > s_worst) s_worst = s; }
int main()
{
    for (int map : { 4, 7 }) {      /* the lengths: the same out of the same number, all of the range, another match another list */
        CageClock a, b, c; a.load(12345, map, true); b.load(12345, map, false); c.load(12346, map, true); int lo = 1 << 30, hi = 0, same = 0; for (int k = 0; k < 4000; k++) { const int x = a.length(k); need(x == b.length(k), "the same number, another length"); same += x == c.length(k); lo = x < lo ? x : lo; hi = x > hi ? x : hi; }
        printf("map %d: a step stays %.1f to %.1f s, areas", map, lo / 1000.0, hi / 1000.0); for (int k = 0; k < 24; k++) printf(" %d", a.area_of(k)); printf("\n"); need(lo >= (map == 4 ? 30000 : 40000) && hi <= (map == 4 ? 45000 : 60000) && hi - lo > (map == 4 ? 14900 : 19900), "the range"); need(same < 40, "another number, the same list"); }
    for (int map : { 4, 7 }) {
        printf("map %d, 5 PCs with 60 to 240 pictures, 2%% lost, 60 to 90 ms, 15 minutes:\n", map); Room r(5, 0xC0FFEE + map, map); s_apart = s_worst = 0;
        for (int i = 0; i < 5; i++) if (i != 3) r.enter(i, true); need(r.pc[1].c.area() == 0 && r.pc[1].c.left(0) > 29, "area 0 before the match"); r.run(4000);
        for (int i : { 0, 2, 1, 4 }) { r.pc[i].c.begin(r.pc[i].mine(r.t)); r.run(r.t + 200); } r.run(180000, watch);
        r.enter(3, false); need(r.pc[3].c.area() == -1, "he came late and knows nothing yet"); r.pc[3].c.begin(r.pc[3].mine(r.t)); const double came = r.t; while (r.pc[3].c.area() < 0 && r.t < came + 20000) r.run(r.t + 1, watch); printf("  late after 180 s: knows the ring after %.1f s\n", (r.t - came) / 1000); need(r.t - came < 5000 && r.pc[3].moves == 0, "late joiner"); r.run(r.t + 100000, watch);
        r.pc[2].c.zero += 900; const int was = r.pc[2].c.step, sets = r.pc[2].back; r.run(r.t + 60000, watch); need(r.pc[2].back == sets && r.pc[2].c.step >= was, "a clock set back a little puts the ring back");
        { r.t = std::ceil(r.t); PC& q = r.pc[1]; while (q.c.step == r.pc[0].c.step && q.c.left(q.mine(r.t)) > 0.02) r.run(r.t + 1, watch); r.run(r.t + 60, watch); const int s = q.c.step, m = q.moves; q.c.zero += 400; r.run(r.t + 1500, watch); need(q.c.step == s && q.moves == m && !q.back, "right behind a move the clock goes back by 0.4 s: twice"); }
        printf("  the host leaves at %.0f s\n", r.t / 1000); r.pc[0].in = false; const int before = r.pc[2].moves; r.run(r.t + 8000, watch); r.host = 2; r.run(900000, watch); need(r.pc[2].moves > before + 5, "goes on without the host");
        int lost = 0; for (int i = 1; i < 5; i++) lost += r.pc[i].sets; printf("  moves %d %d %d %d, jumps without a word %d, clocks apart by at most %.0f ms, in different areas for %.2f s of 720\n", r.pc[1].moves, r.pc[2].moves, r.pc[3].moves, r.pc[4].moves, lost, s_worst, s_apart / 1000); need(r.pc[1].moves == r.pc[4].moves && r.pc[1].moves == r.pc[1].c.step && r.pc[3].sets <= 1, "a move missed"); need(r.same(), "at the end not the same area"); }
    { printf("the new host has just come and knows nothing:\n"); Room r(3, 99, 7); r.enter(0, true); r.enter(1, true); for (int i : { 0, 1 }) r.pc[i].c.begin(r.pc[i].mine(r.t)); r.run(100000); r.loss = 1; r.enter(2, false); r.pc[2].c.begin(r.pc[2].mine(r.t)); r.run(r.t + 500); r.pc[0].in = false; r.host = 2; r.loss = 0.02; const double at = r.t; while (r.pc[2].c.area() < 0 && r.t < at + 60000) r.run(r.t + 1); printf("  he knows it after %.1f s\n", (r.t - at) / 1000); need(r.pc[2].c.knows && r.same() && r.t - at < 12000, "the new host"); }
    { printf("no packets at all: "); Room r(2, 5, 4); r.loss = 1; r.enter(0, true); r.enter(1, true); r.run(3000); r.pc[0].c.begin(r.pc[0].mine(r.t)); r.run(3150); r.pc[1].c.begin(r.pc[1].mine(r.t)); r.run(900000); printf("%.0f ms apart after 15 minutes\n", r.spread()); need(r.spread() < 400 && r.same(), "alone"); }
    { printf("the host's word says another time by 40 s: "); Room r(2, 6, 4); r.enter(0, true); r.enter(1, true); r.pc[0].c.begin(r.pc[0].mine(0)); r.pc[1].c.begin(r.pc[1].mine(0)); r.loss = 1; r.run(70000); r.pc[1].c.zero -= 40000; r.run(r.t + 1000); const int ahead = r.pc[1].c.step; r.loss = 0; r.run(r.t + 3000); printf("step %d -> %d, the host's %d\n", ahead, r.pc[1].c.step, r.pc[0].c.step); need(r.same(), "back by more than 5 s"); }
    printf(bad ? "%d WRONG\n" : "ALL RIGHT\n", bad); return bad != 0;
}
