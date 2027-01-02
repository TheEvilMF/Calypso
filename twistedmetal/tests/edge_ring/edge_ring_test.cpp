// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The output rings of the Edge geometry jobs (src/tm_edge_give.h), without the game: a title that pushes jobs, ten workers with a ring each, and a
 * walker that reads the command stream. The workers and the walker do what the lifted job and cellGcmSys.c do with the ring's state block, its
 * label and the holes. Then pictures are lost, jobs get larger than a ring, rings get small, jobs are cut into parts, workers are held up.
 *   Asked: does it ever stand still, and is a segment ever written over that the walker would still have read.
 * The same with the rule switched off must stand still: else this bench sees nothing. And the rule as it was first (it took the time of the push
 * for the order, and the parts of a cut job have one time) must give back rings that are still to be read, where nothing is lost at all. */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <random>
#include <vector>
#include "../../src/tm_edge_give.h"

struct Mem { uint32_t key[4096] = {}, v[4096] = {}; uint32_t& at(uint32_t a) { const uint32_t i = (a >> 2 ^ a >> 18) & 4095u; if (key[i] && key[i] != a) { printf("two addresses in one place\n"); exit(2); } key[i] = a; return v[i]; }
    uint32_t r32(uint32_t a) { return at(a); } void w32(uint32_t a, uint32_t x) { at(a) = x; } };
/* the labels as the rule sees them when a test makes the rings smaller (TM_EDGE_TEST_HOLD, in hle_extra.cpp the same) */
struct Held { Mem& m; uint32_t hold; static bool lab(uint32_t a) { return a >= 0x20000800u && a < 0x200008E0u; }
    uint32_t r32(uint32_t a) { return lab(a) ? (m.r32(a) + hold) % 42u : m.r32(a); } void w32(uint32_t a, uint32_t x) { m.w32(a, lab(a) ? (x + 42u - hold) % 42u : x); } };
struct Job { unsigned frame, need, made = 0, linked = 0; bool done = false, lost = false, barrier = false; int ring = -1; std::vector<unsigned> seg; uint64_t number, time; };
struct Worker { int job = -1; unsigned ring = 0; uint32_t seg0 = 0, seg = 0; uint64_t began = 0, before = 0; unsigned held = 0; };
enum { HOLE, INSIDE, AT_PUT };      /* where the walker stands */
struct Result { bool stood = false; int where = 0; unsigned frames = 0, given = 0, spare = 0, by[3] = {}, over_read = 0, over_unread = 0; uint64_t steps = 0; };

enum { OFF, FIRST, NOW };           /* no rule, the rule as it was first, the rule */
struct Case { unsigned workers = 10, jobs = 60, most = 4, giant = 0, ring = 42, lose = 0; bool late_put = false; unsigned parts = 0, held = 0, spares = 0, barrier = 0; int give = NOW; bool only_hole = false; };

static Result run(const Case& c, uint32_t seed)
{
    std::mt19937 rnd(seed); Mem m; Result r; std::vector<Job> job; std::deque<int> queue; std::vector<Worker> w(c.workers);
    const auto state = [](unsigned i) { return 0x01000000u + 16u * i; }; const auto label = [](unsigned i) { return 0x20000800u + 16u * i; };
    const unsigned rings = c.workers + c.spares; std::vector<uint64_t> newest(rings, 0);                 /* the first workers have a spare ring each (tm_edge_ring_for) */
    std::vector<std::vector<int>> owner(rings, std::vector<int>(42, -1));           /* what a segment holds: the job that wrote it */
    std::vector<std::vector<char>> unread(rings, std::vector<char>(42, 0));
    for (unsigned i = 0; i < rings; i++) { m.w32(state(i), 0x59000000u + 0x160000u * i); m.w32(state(i) + 4, 0); m.w32(state(i) + 8, 0x80 + i); m.w32(state(i) + 12, label(i)); m.w32(label(i), (42u - (42u - c.ring)) % 42u); }
    Held h{ m, 42u - c.ring };
    size_t at = 0, put = 0; unsigned in = 0, frame = 0; std::vector<size_t> begin; uint64_t quiet = 0, parked = 0, t = 0; const unsigned hold = 42u - c.ring;
    auto open_before = [&](unsigned f) { for (size_t i = begin.size() > 3 ? begin[begin.size() - 4] : 0; i < job.size(); i++) if (job[i].frame < f && !job[i].done) return true; return false; };
    auto room = [&](unsigned q) { return (m.r32(label(q)) % 42u + 83u - m.r32(state(q) + 4)) % 42u; };
    auto running = [&] { std::vector<tm_edge_give::Running> v; for (unsigned i = 0; i < c.workers; i++) v.push_back({ w[i].job >= 0 ? state(w[i].ring) : 0u, w[i].seg0, w[i].job >= 0 ? job[w[i].job].number : 0, w[i].before, w[i].began }); return v; };
    bool waits = false; const unsigned FRAMES = 60;
    while (frame < FRAMES || at < job.size() || !queue.empty()) {
        t++; bool moved = false;
        /* the title: a picture's jobs, when those of the picture before the last have ended; `put` behind them, or (late_put) a picture too late */
        waits = frame >= 2 && open_before(frame < FRAMES ? frame - 1 : frame);      /* at the end it waits for all of them */
        if (frame < FRAMES && !waits && at + 3 * c.jobs > job.size()) {
            begin.push_back(job.size()); const size_t old = begin.size() > 1 ? begin[begin.size() - 2] : 0;
            for (unsigned i = 0, more = 0; i < c.jobs; i++) { Job j; j.frame = frame; j.need = 1 + rnd() % c.most; if (c.giant && !(rnd() % 40)) j.need = c.giant;
                if (more) more--; else { t++; if (c.parts) more = rnd() % c.parts; if (c.barrier) j.barrier = !(rnd() % c.barrier); } j.time = t; j.number = job.size() + 1; queue.push_back((int)job.size()); job.push_back(j); }
            put = c.late_put ? old : job.size(); frame++; moved = true;
        }
        if (frame >= FRAMES) put = job.size();
        /* a picture is lost: the title wrote over it, or the walker jumped to put. Not while everything stands: then the title writes nothing */
        if (c.lose && quiet < 200 && at < put && !(rnd() % c.lose)) {
            const size_t to = std::min(put, at + 1 + rnd() % (2 * c.jobs));
            for (size_t i = at; i < to; i++) { job[i].lost = true; for (unsigned q = 0; q < rings; q++) for (unsigned s = 0; s < 42; s++) if (owner[q][s] == (int)i) unread[q][s] = 0; }
            at = to; in = 0; parked = 0; moved = true;
        }
        /* the workers, in the order of the queue (cellSpurs job queue; tm_jq_worker's pick) */
        for (unsigned i = 0; i < c.workers; i++) {
            Worker& k = w[i];
            if (k.job < 0) {
                if (queue.empty()) continue;
                if (job[queue.front()].barrier) { bool busy = false; for (const Worker& o : w) busy |= o.job >= 0; if (busy) continue; }      /* it waits for all that run, and all behind it wait for it */
                k.job = queue.front(); queue.pop_front(); k.ring = i;
                if (i < c.spares && room(i) < 3 && room(c.workers + i) > room(i)) { k.ring = c.workers + i; r.spare++; }
                k.seg0 = k.seg = m.r32(state(k.ring) + 4); k.began = t; k.before = newest[k.ring]; newest[k.ring] = std::max(k.before, job[k.job].number); job[k.job].ring = (int)k.ring; moved = true; continue; }
            if (k.held) { k.held--; continue; }                                     /* the PC does something else */
            if (c.held && !(rnd() % 2000)) { k.held = c.held; continue; }
            if (rnd() % 3) continue;                                                /* it computes */
            Job& j = job[k.job];
            if (j.made < j.need) {
                const uint32_t next = (k.seg + 1) % 42u; if (m.r32(label(k.ring)) == next) continue;      /* waits for room: 0x1EB4, 0x20A0 */
                if (unread[k.ring][next]) { if (owner[k.ring][next] >= 0 && !job[owner[k.ring][next]].lost) r.over_unread++; } else r.over_read++;
                j.linked = j.made; k.seg = next; j.seg.push_back(next); j.made++; owner[k.ring][next] = k.job; unread[k.ring][next] = j.lost ? 0 : 1;      /* the segment before is now joined on: 0x2110 */
            } else { j.linked = j.need; j.done = true; m.w32(state(k.ring) + 4, k.seg); k.job = -1; }
            moved = true;
        }
        /* the walker */
        if (at < put) {
            Job& j = job[at];
            auto left = [&] { const unsigned s = j.seg[in - 1]; m.w32(label(j.ring), (s + 42u - hold) % 42u); unread[j.ring][s] = 0; };      /* read to its end: now the label says so */
            if (in < j.linked) { if (in) left(); in++; parked = 0; moved = true; }
            else if (j.done) { if (in) left(); at++; in = 0; parked = 0; moved = true; }
            else if (++parked >= 50 && !(parked % 50) && c.give) {                  /* tm_jq_park_hold: it stands at the job's hole, or at the end of its segment in-1 */
                std::vector<tm_edge_give::Running> run = running(); const tm_edge_give::Running* own = nullptr; for (unsigned i = 0; in && i < c.workers; i++) if (w[i].job == (int)at) own = &run[i];
                unsigned n = 0, k = 0;
                if (own && !c.only_hole) k = tm_edge_give::in_ring(h, *own, m.r32(state(j.ring)) + 0x8000u * j.seg[in - 1] + 0x13F0u);
                if (c.give == NOW) n = tm_edge_give::at_hole(h, run.data(), c.workers, j.number, own);
                else for (unsigned i = 0; i < c.workers; i++) if (run[i].state && job[w[i].job].time <= j.time - (in ? 1 : 0) && tm_edge_give::give(h, run[i])) n++;
                n += k; r.by[in ? INSIDE : HOLE] += n;
                r.given += n; if (n) moved = true;
            }
        }
        quiet = moved ? 0 : quiet + 1;
        if (c.give && !c.only_hole && waits && quiet && !(quiet % 500) && at >= put) {              /* tm_jq_port_try_sync: nothing left to read */
            const auto run = running(); const unsigned n = tm_edge_give::nothing_left(h, run.data(), c.workers, t, 500); r.given += n; r.by[AT_PUT] += n;
        }
        if (quiet > 20000) { r.stood = true; r.where = at >= put ? AT_PUT : in ? INSIDE : HOLE; break; }
    }
    r.frames = frame; r.steps = t; return r;
}

int main(int argc, char** argv)
{
    const unsigned N = argc > 1 ? (unsigned)atoi(argv[1]) : 30; unsigned wrong = 0, points = 0, first_seen = 0, holes = 0, further = 0;
    struct Row { const char* name; Case c; bool must_stand; bool whole; } rows[] = {
        { "as in a match, nothing lost",                        { 10, 60, 4, 0, 42, 0, false }, false, true },
        { "a picture lost now and then",                        { 10, 60, 4, 0, 42, 900, false }, true, true },
        { "a picture lost now and then, six workers",           { 6, 80, 5, 0, 42, 900, false }, true, true },
        { "lost all the time",                                  { 10, 60, 4, 0, 42, 60, false }, true, true },
        { "large jobs, a picture lost now and then",            { 10, 60, 12, 0, 42, 900, false }, true, true },
        { "rings of 28, a picture lost now and then",           { 10, 60, 4, 0, 28, 900, false }, true, true },
        { "a job of 60 segments, a ring has 42",                { 10, 60, 4, 60, 42, 0, false }, false, true },
        { "more geometry than the rings hold, handed over late", { 6, 150, 5, 0, 42, 0, true }, true, false },      /* not lost and still written over: allowed here */
        { "jobs in up to 16 parts, workers held up, nothing lost", { 6, 150, 4, 0, 42, 0, false, 16, 3000 }, false, true },
        { "jobs in up to 8 parts, workers held up, nothing lost", { 6, 120, 4, 0, 42, 0, false, 8, 1000 }, false, true },
        { "the same with ten workers and rings of 28",          { 10, 150, 4, 0, 28, 0, false, 16, 3000 }, false, true },
        { "as a player has it: 6 + 4 workers, 4 spares, barriers", { 10, 150, 4, 0, 42, 0, false, 16, 3000, 4, 40 }, false, true },
        { "as a player has it, a picture lost now and then",    { 10, 150, 4, 0, 42, 900, false, 16, 3000, 4, 40 }, true, true },
        { "the same with rings of 28",                          { 10, 150, 4, 0, 28, 900, false, 16, 3000, 4, 40 }, true, true },
        { "a PC with few threads: 6 workers, 6 spares, a loss", { 6, 150, 4, 0, 42, 900, false, 16, 3000, 6, 40 }, true, true },
        { "jobs in parts, workers held up, a picture lost",     { 6, 150, 4, 0, 42, 900, false, 16, 3000 }, true, true },
        { "the same with ten workers",                          { 10, 150, 4, 0, 42, 900, false, 16, 3000 }, true, true },
    };
    for (const Row& q : rows) {
        unsigned stood_off = 0, stood_on = 0, over = 0, given = 0, first_given = 0, first_over = 0, spare = 0, where[3] = {}, by[3] = {};
        for (unsigned s = 1; s <= N; s++) {
            Case c = q.c; c.give = OFF; const Result o = run(c, s); if (o.stood) { stood_off++; where[o.where]++;
                if (o.where == HOLE) { c.give = NOW; c.only_hole = true; const Result a = run(c, s); c.only_hole = false; holes++; further += a.by[HOLE] && !(a.stood && a.where == HOLE); points++; } }
            c.give = NOW; const Result r = run(c, s); stood_on += r.stood; over += r.over_unread; given += r.given; spare += r.spare; for (int i = 0; i < 3; i++) by[i] += r.by[i]; points += 2;
            if (c.parts) { c.give = FIRST; const Result f = run(c, s); first_given += f.given; first_over += f.over_unread; points++; }
        }
        const bool blind = q.c.parts && q.whole && !q.must_stand && !first_given, bad = stood_on || (q.whole && over) || (q.must_stand && !stood_off) || (!q.must_stand && stood_off) || (!q.must_stand && given) || blind; wrong += bad;
        first_seen += q.c.parts && !q.must_stand ? first_over : 0;
        printf("%-56s stands still: before %3u of %u (at a hole %u, inside a ring %u, at put %u), now %u; rings given back %u (%u, %u, %u); unread segments written over %u%s\n",
               q.name, stood_off, N, where[HOLE], where[INSIDE], where[AT_PUT], stood_on, given, by[HOLE], by[INSIDE], by[AT_PUT], over, bad ? "   WRONG" : "");
        if (q.c.parts) printf("%-56s     the first rule: rings given back %u, unread segments written over %u\n", "", first_given, first_over);
        if (q.c.spares) { points++; wrong += !spare; printf("%-56s     jobs on a spare ring %u%s\n", "", spare, spare ? "" : "   WRONG"); }
    }
    points += 2; if (!first_seen) { wrong++; printf("WRONG: the first rule writes over nothing that is still to be read: this bench does not see the mistake\n"); }
    if (!holes || further != holes) wrong++;
    printf("standstills with the walker at a hole, as at 16:07: %u; with nothing but the rule for that place (at_hole) %u of them never stand at a hole again%s\n", holes, further, !holes || further != holes ? "   WRONG" : "");
    /* the header's edges */
    { Mem m; m.w32(0x1000, 0x59000000); m.w32(0x1004, 7); m.w32(0x100C, 0x20000820); m.w32(0x20000820, 9);
      auto check = [&](bool ok, const char* what) { points++; if (!ok) { wrong++; printf("WRONG: %s\n", what); } };
      check(!tm_edge_give::give(m, { 0, 7, 0, 0, 0 }), "no ring"); check(!tm_edge_give::give(m, { 0x1000, 42, 0, 0, 0 }), "a segment that is none");
      check(tm_edge_give::give(m, { 0x1000, 7, 0, 0, 0 }) && m.r32(0x20000820) == 7, "the label becomes the last segment in use"); check(!tm_edge_give::give(m, { 0x1000, 7, 0, 0, 0 }), "a second time there is nothing to do");
      m.w32(0x100C, 0x20000420); m.w32(0x20000420, 1); check(!tm_edge_give::give(m, { 0x1000, 7, 0, 0, 0 }) && m.r32(0x20000420) == 1, "a label that is no ring's is left alone");
      m.w32(0x100C, 0x20000820); m.w32(0x20000820, 4); check(!tm_edge_give::in_ring(m, { 0x1000, 3, 5, 4, 0 }, 0x59000000 + 5 * 0x8000 + 0x10) && !tm_edge_give::in_ring(m, { 0x1000, 3, 5, 4, 0 }, 0x59000000 + 4 * 0x8000), "in a healthy ring there is nothing to do");
      m.w32(0x20000820, 9); check(tm_edge_give::in_ring(m, { 0x1000, 3, 5, 4, 0 }, 0x59000000 + 5 * 0x8000 + 0x10) && m.r32(0x20000820) == 4, "the segment before the one it is in");
      m.w32(0x20000820, 9); check(tm_edge_give::in_ring(m, { 0x1000, 3, 5, 4, 0 }, 0x59000000 + 0x10) && m.r32(0x20000820) == 41, "the same at the ring's start");
      check(tm_edge_give::inside(m, 0x1000, 0x59000000) && tm_edge_give::inside(m, 0x1000, 0x59000000 + 42 * 0x8000 - 4) && !tm_edge_give::inside(m, 0x1000, 0x59000000 + 42 * 0x8000) && !tm_edge_give::inside(m, 0x1000, 0x58FFFFFC), "inside the ring");
      m.w32(0x20000820, 9); check(!tm_edge_give::in_ring(m, { 0x1000, 3, 5, 6, 0 }, 0x59000000 + 5 * 0x8000 + 0x10), "a later job's output is in the ring: left alone");
      /* the walker at the hole of part 3 of a cut job; the worker has finished part 5 and runs part 7: its ring is still to be read */
      check(!tm_edge_give::at_hole(m, std::vector<tm_edge_give::Running>{ { 0x1000, 7, 107, 105, 0 } }.data(), 1, 103), "a later part of the same job is in the ring: left alone");
      check(!tm_edge_give::at_hole(m, std::vector<tm_edge_give::Running>{ { 0x1000, 7, 107, 103, 0 } }.data(), 1, 103), "the job at the hole itself is in the ring: left alone");
      check(tm_edge_give::at_hole(m, std::vector<tm_edge_give::Running>{ { 0x1000, 7, 107, 102, 0 } }.data(), 1, 103) == 1 && m.r32(0x20000820) == 7, "only what the walker has passed is in the ring: given back"); }
    /* Three standstills as the logs have them: {label, free segments}; `free` is counted from the segment the ring had when the running job began, so
     * that one is label - 1 - free, and every job waits at label - 1 for the segment of the label. (With TM_EDGE_TEST_HOLD the label is seen `hold` higher.) */
    { struct Ring { uint32_t label, free; }; auto look = [&](const char* name, std::vector<Ring> ring, uint32_t hold, int at, uint64_t others) {
          Mem m; Held h{ m, hold }; std::vector<tm_edge_give::Running> run; unsigned full = 0, freed = 0, touched = 0;
          for (uint32_t i = 0; i < ring.size(); i++) { const uint32_t st = 0x1000 + 16 * i; m.w32(st, 0x59000000 + 0x160000 * i); m.w32(st + 12, 0x20000800 + 16 * i); m.w32(0x20000800 + 16 * i, ring[i].label);
              run.push_back({ st, (ring[i].label + 83 - ring[i].free) % 42, (int)i == at ? 100u : 101u + i, (int)i == at ? 99u : others, 0 }); full++; }
          if (at >= 0) tm_edge_give::at_hole(h, run.data(), (unsigned)run.size(), 100); else tm_edge_give::nothing_left(h, run.data(), (unsigned)run.size(), 1000000000ull, 500000000ull);
          for (uint32_t i = 0; i < ring.size(); i++) { const bool room = m.r32(0x20000800 + 16 * i) != ring[i].label; freed += room; if ((int)i != at) touched += room; }
          const bool ok = at >= 0 ? freed - touched == 1 && touched == (others < 100 ? full - 1 : 0) : freed == full; points++; wrong += !ok;
          printf("%-56s %u rings full, %u with room after the rule%s\n", name, full, freed, ok ? "" : "   WRONG"); };
      const std::vector<Ring> look3 = { { 0x22, 1 }, { 0x25, 0 }, { 0x24, 0 }, { 0x0A, 3 }, { 0x0A, 0 }, { 0x17, 3 } };
      look("16:07, at the hole of worker 2, the others hold later work", look3, 0, 2, 101); look("16:07, the others hold only earlier work", look3, 0, 2, 99);
      look("16:43, at put", { { 0x20, 1 }, { 0x1A, 1 }, { 0x0A, 2 }, { 0x03, 0 }, { 0x14, 0 }, { 0x03, 1 }, { 0x28, 2 }, { 0x1C, 0 }, { 0x05, 4 }, { 0x1F, 2 } }, 14, -1, 0);
      look("16:51, at put, four spare rings, worker 4 alone", { { 0x12, 2 } }, 14, -1, 0); }
    printf("edge_ring_test: %u wrong of %u\n", wrong, points);
    return wrong != 0;
}
