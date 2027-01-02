// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * THE LIST OF THE PHYSICS' SOLVER. BCUS98106 1.06.
 *
 * What touches or hangs together in the physics makes an island. For every step the title writes ONE list of an island: a head for each constraint (two bodies that touch, a joint), then what is to be solved for it, an end mark.
 * Three go over it: who writes it (00B6FA08), who solves (00C77D08) and who takes the results back (00C83940). They find their way by one byte of each entry, its kind; 32 kinds there are. To who solves, a kind that there is not
 * is the end. Who takes the results back reads the same byte again and again, FOR EVER: the whole game stands still (1.1.12, 01-01: twelve of fourteen at once; what had broken the list there is not known).
 * The list has exactly the room that was counted for it before (island + 0C, constraint + 14), and right behind it lie the numbers the solver works with. So a constraint that writes more than was counted for it breaks the list.
 *
 * So every list is gone over before it is solved: is every entry one that there is, does it lie in its room, does it belong to bodies of this island? Else it ends before the first constraint that is not whole: that heap is solved
 * without the rest of it for one step, a 60th of a second, and nobody stands still. The log says between whom.
 * All jobs of an island go through one function that the title calls by a pointer (00B66D44), so nothing of the game's own code is changed.
 *
 * Three things, one under the other:
 *   1. ROOM. Before an island's memory is laid out (job 0) its constraints are counted anew, and it gets 4 KB and 128 numbers more than they need. So who writes more than was counted for him writes into empty room. A small heap
 *      has 16 bytes to spare on the console; it is laid out and solved within that one job, so this is all that can be done for it from outside.
 *   2. THE LOOK at every list before it is solved, as said above.
 *   3. THE NET. A thread looks how long the step of the physics takes. After a quarter of a second it goes over the list as 00C83940 does, and where that cannot go on it writes the end into the list. 00C83940 reads the
 *      byte anew with every round, so it ends there; the list is thrown away after the step anyway. The match has stood for a quarter of a second and goes on. For a small heap it asks the registers of the game's thread.
 *      Was there one within the last five seconds, it waits for 60 ms only: lists that break step after step are a slow game then, not one that stands.
 *      It writes while the game's thread is stopped, and only if that one is still in the same job: a step that is only slow (a PC that hitches) is left alone, whatever its memory is used for meanwhile.
 *
 * TM_SOLVER=0: as the console. =2: only tell. TM_SOLVER_ROOM=0: no more room. TM_SOLVER_NET=<ms>, 0: no net; below 0: only by the registers, as for a small heap. TM_SOLVER_BREAK=n: breaks the n-th list and every n-th after it on purpose, before the look (tests); =-n: behind it, so that only the net is left.
 * TM_SOLVER_SLOW=n: every n-th job of the solver waits for 0.7 s, every n-th but one goes round in the game's thread for as long (tests: a step that is only slow; the net must not touch it).
 */
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include "tm_guest.h"
#include "tm_test_env.h"      /* and tm_gamefile.h: where the game's code lies */
typedef void (*tm_solver_fn)(ppu_context*);
extern "C" void ppu_register_function(uint64_t addr, tm_solver_fn fn);
extern "C" uint8_t* vm_base;

namespace {
constexpr uint32_t HANDLER = 0x00B66D44u;      /* (queue, job) */
enum : uint8_t { J_INTEGRATE = 0, J_BUILD = 4, J_SOLVE = 6, J_PART = 8, J_BACK = 10 };
/* the kinds: 0 end, 1 head of a constraint (+ 4, + 6 its bodies, + 8 where its results go, + C the constraint), 2 go on so far away (+ 4), 3 results further on; 29, 30 and 31 are chains and say their length themselves */
constexpr uint8_t SIZES[32]  = { 16, 16, 16, 16, 0, 48, 48, 64, 64, 64, 80, 64, 32, 48, 48, 64, 48, 48, 48, 48, 112, 112, 112, 144, 80, 32, 32, 96, 0, 0, 0, 0 };      /* as at 00FA4B98 */
constexpr uint8_t TEMPS[32] = {  0,  0,  0,  0, 0,  1,  1,  1,  1,  2,  3,  1,  1,  1,  2,  3,  1,  1,  1,  1,   2,   2,   3,   4,  3,  0,  0,  0, 0, 0, 0, 0 };      /* as at 00FA4BB8 */
constexpr uint32_t C_BODIES = 4, C_ATOMS = 0xC, C_BYTES = 0x14, C_RESULTS = 0x16, C_TEMPS = 0x18;      /* what the title keeps of a constraint: + 0 itself, its two bodies, what it is made of, and what was counted for it */
tm_ppu_fn s_handler; bool s_keep = true; int s_break; unsigned s_lists, s_parts, s_wrong, s_more; bool s_measure;

inline uint32_t rd(uint32_t a) { return vm_read32(a); }
inline uint32_t rh(uint32_t a) { return vm_read16(a); }
inline uint32_t r(ppu_context* c, int i) { return (uint32_t)c->gpr[i]; }
inline bool heap(uint32_t a) { return a >= 0x10000u && a < 0x62000000u && !(a & 3u); }      /* the title's own memory, its heaps and ours, the cars of the other players (from 0x50800000) */

constexpr uint32_t B_OWN = 0xAC /* the constraints a body keeps, and how many */, CARS = 0x012BB0F0u, V_TYPE = 0x68u, V_BODY = 0x5A48u, V_COPTER = 0x59F4u, B_KIND = 0xE8u /* of its motion: 5 = it never moves */;
struct Seen { const char* why = nullptr; uint32_t at = 0, cut = 0 /* the head of the constraint that is not whole */, end = 0, kind = 0, temps = 0, heads = 0, before = 0; };
/* goes over a list. each(head, bytes, working numbers): a whole constraint */
template <class F> Seen over(uint32_t from, uint32_t room, uint32_t temps, uint32_t bodies, F each)
{
    Seen s; uint32_t p = from, head = 0, bytes = 0, t0 = 0;
    const auto done = [&] { if (head) each(head, bytes, s.temps - t0); head = 0; };
    const auto bad = [&](const char* why) { s.why = why; s.at = p; s.cut = head ? head : p; return s; };
    for (uint32_t n = 0;; n++) {
        if (p < from || p > room - 16u || (p & 15u)) return bad("it runs out of its room");
        const uint32_t k = s.kind = vm_read8(p + 3); uint32_t size = k < 32 ? SIZES[k] : 0;
        if (k == 0) { done(); s.end = p; return s; }
        if (k == 2) { done(); const uint32_t far = rd(p + 4); if (!far || (far & 15u) || far > room - p || n > 400000u) return bad("a jump to nowhere"); p += far; continue; }
        if (k == 29) { size = rd(p + 4); s.temps += rh(p); } else if (k == 30) { size = rd(p + 4); s.temps += 3 * rh(p); } else if (k == 31) { size = rd(p + 0x10); s.temps += 6 * rh(p + 4); } else if (k < 32) s.temps += TEMPS[k];
        if (!size || (size & 15u) || size > room - p) return bad(k > 31 || !size ? "an entry of a kind that there is not" : "an entry longer than its room");
        if (k == 1) { done(); head = p; bytes = 0; t0 = s.temps; s.heads++; if (bodies && (rh(p + 4) > bodies || rh(p + 6) > bodies)) return bad("a body that is not there"); }
        else if (!head) return bad("an entry before the first constraint");
        if (s.temps > temps) return bad("more working numbers than there is room for");
        bytes += size; p += size;
    }
}
uint32_t inner_of(uint32_t c)      /* what the title keeps of this constraint */
{
    static uint32_t s_at; if (!heap(c)) return 0;
    if (!s_at) for (uint32_t o = 0x14; o < 0x50; o += 4) { const uint32_t i = rd(c + o); if (heap(i) && i >= 0x10000000u && rd(i) == c) { s_at = o; fprintf(stderr, "[solver] a constraint has its keeper at + %X\n", o); break; } }
    const uint32_t i = s_at ? rd(c + s_at) : 0; return heap(i) && i >= 0x10000000u && rd(i) == c ? i : 0;
}
void name_of(uint32_t body, char* name)
{
    name[0] = 0; if (!heap(body)) { snprintf(name, 40, "nobody"); return; }
    for (uint32_t p = 0; p < 18; p++) { const uint32_t v = rd(CARS + 4 * p); if (heap(v) && v >= 0x10000u && (rd(v + V_BODY) == body || rd(v + V_COPTER) == body)) { snprintf(name, 40, "car %u of place %u", rd(v + V_TYPE), p); return; } }
    const uint32_t t = rd(body + 0x78u) & ~1u; if (t >= 0x10000000u && t < 0x62000000u) for (uint32_t i = 0; i < 39; i++) { const uint8_t c = vm_read8(t + i); name[i] = c >= 32 && c < 127 ? (char)c : 0; name[i + 1] = 0; if (!name[i]) break; }
    if (!name[0]) snprintf(name, 40, "%s %08X of %08X", vm_read8(body + B_KIND) == 5 ? "the level" : "body", body, rd(body + 0x10));
}
void tell(const char* what, uint32_t c, uint32_t bytes, uint32_t temps)
{
    const uint32_t i = inner_of(c); if (!i) { fprintf(stderr, "[solver] %s: constraint %08X, kept by nobody\n", what, c); return; }
    char a[44], b[44]; name_of(rd(i + 4), a); name_of(rd(i + 8), b); const uint32_t t = rd(i + C_ATOMS); uint32_t w[8] = {}; if (heap(t)) for (uint32_t k = 0; k < 8; k++) w[k] = rd(t + 4 * k);
    fprintf(stderr, "[solver] %s: %s and %s, constraint %08X of kind %u (%08X %08X %08X %08X %08X %08X), counted %u bytes, %u results, %u numbers; written %u bytes, %u numbers\n", what, a, b, c, w[0] >> 16, w[0], w[1], w[2], w[3], w[4], w[5],
            rh(i + C_BYTES), rh(i + C_RESULTS), rh(i + C_TEMPS), bytes, temps);
}
bool often(unsigned n) { return n <= 24 || !(n & (n - 1)); }
uint64_t ms() { return (uint64_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

void spoil(uint32_t list, uint32_t room, unsigned n)      /* tests: in the middle of this list comes an entry of a kind that there is not */
{
    uint32_t to = 0, k = 0; const Seen all = over(list, room, 0x7FFFFFFFu, 0, [&](uint32_t, uint32_t, uint32_t) { k++; }); if (all.why || !k) return; const uint32_t half = k / 2; k = 0;
    over(list, room, 0x7FFFFFFFu, 0, [&](uint32_t head, uint32_t, uint32_t) { if (k++ == half) to = head + 16; }); if (to) { vm_write8(to + 3, 0x7F); fprintf(stderr, "[solver] test: list %u of %u constraints is broken on purpose at %08X\n", n, all.heads, to); }
}
void before_solve(uint32_t job)
{
    const uint32_t h = rd(job + 0x10); if (!heap(h)) return;
    const uint32_t list = rd(h + 0x3C), work = rd(h + 0x40), temps = rd(job + 0x30) & 0x3FFFFFFFu, bodies = rh(h + 0x54); if (!heap(list) || !heap(work) || work <= list) return;
    const unsigned n = ++s_lists;
    if (s_break > 0 && n % (unsigned)s_break == 0) spoil(list, work, n);
    uint32_t last = 0; const Seen s = over(list, work, temps, bodies, [&](uint32_t head, uint32_t bytes, uint32_t used) { last = head; if (!s_measure) return; const uint32_t c = rd(head + 0xC), i = inner_of(c);
        if (i) { const uint32_t a = rd(i + C_ATOMS); static uint32_t most = 16; static uint64_t s_kinds; if (heap(a) && rh(a) != 24) { uint32_t k = rh(a) & 31u; if (k == 2 || k == 3) k = 32 + (rh(a + (k == 2 ? 0x90u : 0x30u)) & 31u); if (!(s_kinds >> k & 1)) { s_kinds |= 1ull << k; tell("a kind of joint seen first", c, bytes, used); } } if (heap(a) && rh(a) == 24 && rh(a + 4) > most) { most = rh(a + 4) + (rh(a + 4) >> 2); tell("the most points of a contact so far", c, bytes, used); } }
        if (!i) { if (often(++s_more)) fprintf(stderr, "[solver] a head without a constraint: %08X at %08X\n", c, head); return; }
        if (bytes > rh(i + C_BYTES) || used > rh(i + C_TEMPS)) { if (often(++s_more)) tell("writes more than was counted", c, bytes, used); } });
    if (s.why) { const unsigned m = ++s_wrong;
        if (often(m)) { fprintf(stderr, "[solver] the list of an island of %u bodies is broken (%u times): %s, kind %u at %08X, %u constraints before it; list %08X to %08X, %u numbers of %u%s\n", bodies, m, s.why, s.kind, s.at, s.heads, list, work, s.temps, temps, s_keep ? "; it ends there" : "");
            if (last) tell("the last whole one", rd(last + 0xC), 0, 0); if (s.cut && vm_read8(s.cut + 3) == 1) tell("the first broken one", rd(s.cut + 0xC), 0, 0);
            char t[200]; int k = 0; for (uint32_t i = 0; i < 16; i++) k += snprintf(t + k, sizeof t - k, " %08X", rd((s.at & ~15u) - 32u + 4 * i)); fprintf(stderr, "[solver]   from %08X:%s\n", (s.at & ~15u) - 32u, t); }
        if (s_keep && s.cut >= list && s.cut < work) vm_write8(s.cut + 3, 0); }
    if (s_measure && !s.why) { static uint32_t most = 60; if (s.heads > most) { most = s.heads + s.heads / 8; fprintf(stderr, "[solver] the greatest island so far: %u bodies, %u constraints, %u bytes of %u, %u numbers of %u\n", bodies, s.heads, s.end + 16 - list, work - list, s.temps, temps); } }
    if (!s.why && s_measure && !(n % 3000u)) fprintf(stderr, "[solver] %u lists; this one: %u bodies, %u constraints, %u bytes of %u, %u numbers of %u\n", n, bodies, s.heads, s.end + 16 - list, work - list, s.temps, temps);
    if (s_break < 0 && n % (unsigned)-s_break == 0) spoil(list, work, n);
}
void before_back(uint32_t job)      /* a heap too big for one piece: its parts are solved by others, and here the results are taken back, part by part */
{
    const uint32_t t = rd(job + 0x18); if (!heap(t)) return;
    const uint32_t list = rd(t + 0xC); if (!heap(list) || list < 0x10000000u) return;
    const uint32_t room = list + 0x400000u; const unsigned n = ++s_parts; if (s_break > 0 && n % (unsigned)s_break == 0) spoil(list, room, n);
    const Seen s = over(list, room, 0x7FFFFFFFu, 0, [](uint32_t, uint32_t, uint32_t) {});
    if (s_break < 0 && n % (unsigned)-s_break == 0) spoil(list, room, n);
    if (!s.why) { if (s_measure && !(n % 3000u)) fprintf(stderr, "[solver] %u parts of islands; this one: %u constraints, %u numbers\n", n, s.heads, s.temps); return; }
    if (often(++s_wrong)) { fprintf(stderr, "[solver] the list of a part of an island is broken (%u times): %s, kind %u at %08X, %u constraints before it%s\n", s_wrong, s.why, s.kind, s.at, s.heads, s_keep ? "; it ends there" : ""); if (s.cut && vm_read8(s.cut + 3) == 1) tell("the first broken one", rd(s.cut + 0xC), 0, 0); }
    if (s_keep && s.cut >= list) vm_write8(s.cut + 3, 0);
}
/* ---- measuring (TM_SOLVER_MEASURE): does an island grow after its memory was measured, do two have the same memory, who works in between? ---- */
struct Isle { uint32_t people = 0, size = 0, bytes = 0, temps = 0, bodies = 0, n = 0; } s_isle[256]; unsigned s_isle_n;
struct Live { uint32_t head = 0, from = 0, to = 0; } s_live[256];
uint32_t room_of(uint32_t i, Isle& q)      /* as 00B99768 asks for it */
{
    q.people = rd(i + 0x4C); q.bytes = rd(i + 0xC); q.temps = rd(i + 0x14); q.bodies = rd(i + 0x50); q.n = rd(i + 0x1C); const uint32_t t = q.n / 63 + 4;
    return q.size = q.bodies * 0x80 + q.bytes + 0xA0 + t * 32 + ((t * 24 + q.temps * 4 + 0x17) & ~15u);
}
void cars_now()      /* every 10 s: where everybody is, and what his body does; =2: this PC's own car does not die */
{
    static uint64_t s_next; static const bool safe = [] { const char* e = tm_test_env("TM_SOLVER_MEASURE"); return e && e[0] == '2'; }(); const uint32_t me = rd(0x0156CF30u); const uint64_t t = ms();
    if (safe && me < 18) { const uint32_t v = rd(CARS + 4 * me); if (heap(v) && v >= 0x10000u && rd(v + 0x28) && rd(v + 0x28) < 0x447A0000u && !(rd(v + 0x28) >> 31)) vm_write32(v + 0x28, 0x447A0000u); }
    if (t < s_next) return; s_next = t + 10000; const auto f = [](uint32_t a) { const uint32_t u = rd(a); float x; memcpy(&x, &u, 4); return x; };
    for (uint32_t p = 0; p < 18; p++) { const uint32_t v = rd(CARS + 4 * p); if (!heap(v) || v < 0x10000u) continue; const uint32_t b = rd(v + V_BODY); if (!heap(b) || b < 0x10000000u) continue; const uint32_t m = rh(b + B_OWN + 4); uint32_t pts = 0; for (uint32_t k = 0; k < m && k < 64; k++) { const uint32_t at = rd(rd(b + B_OWN) + 0x30 * k + 0xC); if (heap(at) && rh(at) == 24) pts += rh(at + 4); }
        fprintf(stderr, "[solver]   place %u: car %u, health %.0f, at %.1f %.1f %.1f, speed %.1f %.1f %.1f, in the world %d, motion %u, meets %08X, keeps %u constraints, %u points\n", p, rd(v + V_TYPE), f(v + 0x28), f(b + 0x120), f(b + 0x124), f(b + 0x128), f(b + 0x1B0), f(b + 0x1B4), f(b + 0x1B8), rd(b + 8) != 0, vm_read8(b + B_KIND), rd(b + 0x2C), m, pts); }
}
void heap_up()      /* TM_SOLVER_PILE=<seconds>: for so long all cars are drawn into one heap, then for as long left alone, and so on: the greatest island a match can have */
{
    static const int s_for = [] { const char* e = tm_test_env("TM_SOLVER_PILE"); return e ? atoi(e) : 0; }(); if (s_for <= 0) return; const uint64_t t = ms() / 1000; static float at[3]; static uint64_t s_round; const uint64_t round = t / (2u * (unsigned)s_for); if (t % (2u * (unsigned)s_for) >= (unsigned)s_for) return;
    const auto f = [](uint32_t a) { const uint32_t u = rd(a); float x; memcpy(&x, &u, 4); return x; }; const auto wf = [](uint32_t a, float x) { uint32_t u; memcpy(&u, &x, 4); vm_write32(a, u); }; unsigned n = 0;
    for (uint32_t p = 0; p < 18; p++) { const uint32_t v = rd(CARS + 4 * p), b = heap(v) ? rd(v + V_BODY) : 0; if (!heap(b) || b < 0x10000000u || !rd(b + 8) || vm_read8(b + B_KIND) == 5) continue;
        if (s_round != round) { s_round = round; for (uint32_t k = 0; k < 3; k++) at[k] = f(b + 0x120 + 4 * k); fprintf(stderr, "[solver] test: all cars are drawn to place %u at %.0f %.0f %.0f\n", p, at[0], at[1], at[2]); }
        float d[3], l = 0; for (uint32_t k = 0; k < 3; k++) d[k] = at[k] - f(b + 0x120 + 4 * k), l += d[k] * d[k]; l = std::sqrt(l); const float go = l > 60 ? 260.f / l : l > 1 ? 40.f / l : 0; n++; for (uint32_t k = 0; k < 3; k++) wf(b + 0x1B0 + 4 * k, d[k] * go + (k == 2 && l > 60 ? 45.f : 0)); }
}
void measure(ppu_context* c, uint32_t job, uint8_t kind)
{
    cars_now();
    static std::string s_row; if (s_row.size() < 400) { s_row += (char)(kind < 10 ? '0' + kind : 'A' + kind - 10); } static unsigned s_rows;
    if (kind == J_INTEGRATE) { const uint32_t i = rd(job + 0xC); if (!heap(i)) return; if (rd(i + 0xC)) room_of(i, s_isle[s_isle_n++ & 255u]);
        const uint32_t l = rd(i + 0x3C), n = rd(i + 0x40); static uint32_t s_acts[40]; static unsigned s_acts_n;
        for (uint32_t k = 0; k < n && k < 64 && heap(l); k++) { const uint32_t a = rd(l + 4 * k); if (!heap(a)) continue; const uint32_t v = rd(a); bool had = false; for (unsigned m = 0; m < s_acts_n; m++) had = had || s_acts[m] == v; if (had || s_acts_n >= 40) continue; s_acts[s_acts_n++] = v;
            uint32_t ti = heap(v) ? rd(v - 4) : 0; char name[60] = ""; if (heap(ti)) { const uint32_t s = rd(ti + 4); if (heap(s & ~3u)) for (uint32_t m = 0; m < 59; m++) { name[m] = (char)vm_read8(s + m); name[m + 1] = 0; if (!name[m]) break; } }
            fprintf(stderr, "[solver] works within the step: %s, table %08X, its work %08X\n", name, v, heap(v) ? rd(rd(v + 0x10)) : 0); } }
    else if (kind == J_SOLVE || kind == 1 || kind == 3 || kind == J_BUILD) { const uint32_t h = kind == J_BUILD ? rd(rd(job + 0x18) + 4) : rd(job + 0x10); if (!heap(h)) return; const uint32_t from = rd(h + 0x14), size = rd(h + 0x18); if (!heap(from) || size > 0x1000000u) return;
        Live* mine = nullptr; Live* room = nullptr; for (auto& q : s_live) { if (q.head == h) mine = &q; else if (!q.head) room = &q; }
        if (!mine && room) { mine = room; *mine = { h, from, from + size }; unsigned n = 0; for (auto& q : s_live) if (q.head && &q != mine) { n++; if (q.from < mine->to && mine->from < q.to && often(++s_more)) fprintf(stderr, "[solver] TWO ISLANDS HAVE THE SAME MEMORY: %08X to %08X and %08X to %08X\n", from, from + size, q.from, q.to); }
            static unsigned most; if (n + 1 > most) { most = n + 1; fprintf(stderr, "[solver] %u islands have their memory at the same time\n", most); }
            const uint32_t people = rd(h + 0x50); for (unsigned k = 0; k < 256; k++) { const Isle& q = s_isle[(s_isle_n - 1 - k) & 255u]; if (q.people != people) continue; if (q.size != size && often(++s_more)) fprintf(stderr, "[solver] AN ISLAND HAS GROWN after its memory was measured: %u bytes asked for, %u laid out (list %u, numbers %u, bodies %u, constraints %u before)\n", q.size, size, q.bytes, q.temps, q.bodies, q.n); break; } }
        if (kind == J_SOLVE) for (auto& q : s_live) if (q.head == h) q.head = 0; }
    if (!(++s_rows % 60000u)) { fprintf(stderr, "[solver] the work of a while: %s\n", s_row.c_str()); const uint32_t m = rd((uint32_t)c->gpr[13] - 0x6D5Cu), v = heap(m) ? rd(m + 0x34) : 0; if (heap(v)) { char t[200]; int k = 0; for (uint32_t i = 0; i < 16; i++) k += snprintf(t + k, sizeof t - k, " %08X", rd(v + 4 * i)); fprintf(stderr, "[solver] who gives the memory: %08X:%s\n", v, t); } }
    if (!(s_rows % 60000u) || s_row.size() >= 400) { if (!(s_rows % 60000u)) s_row.clear(); }
}
/* ---- 1. room ---- */
constexpr uint32_t I_BYTES = 0xC, I_TEMPS = 0x14, I_COUNT = 0x1C, I_BODIES = 0x4C, KEEP = 0x30, MORE_BYTES = 0x1000, MORE_TEMPS = 128;
bool s_room = true;
struct Room { uint32_t i = 0, bytes = 0, temps = 0; };
Room more_room(uint32_t job)
{
    Room q; const uint32_t i = rd(job + 0xC); if (!heap(i) || i < 0x10000000u) return q; const uint32_t own = rd(i + I_BYTES), temps = rd(i + I_TEMPS), people = rd(i + I_BODIES), n = rd(i + I_BODIES + 4) & 0x3FFFFFFFu; if (!own || own > 0x800000u || temps > 0x200000u || !heap(people) || n > 4096u) return q;
    uint32_t bytes = 0, nums = 0, count = 0; for (uint32_t k = 0; k < n; k++) { const uint32_t b = rd(people + 4 * k), at = heap(b) ? rd(b + B_OWN) : 0, m = heap(at) ? rh(b + B_OWN + 4) : 0; if (m > 4096u) continue; for (uint32_t j = 0; j < m; j++) { bytes += rh(at + KEEP * j + C_BYTES); nums += rh(at + KEEP * j + C_TEMPS); count++; } }
    if (bytes != own || nums != temps) { static unsigned s_off; if (bytes > own || nums > temps) { if (often(++s_off)) fprintf(stderr, "[solver] AN ISLAND IS COUNTED WRONG (%u times): %u bytes, %u numbers, %u constraints; its %u bodies keep %u bytes, %u numbers, %u constraints\n", s_off, own, temps, rd(i + I_COUNT), n, bytes, nums, count); }
        else if (s_measure) { static unsigned s_less; if (often(++s_less)) fprintf(stderr, "[solver] an island has more room than it needs (%u times): %u bytes, %u numbers, %u constraints; its %u bodies keep %u, %u, %u\n", s_less, own, temps, rd(i + I_COUNT), n, bytes, nums, count); } }
    q = { i, (bytes > own ? (bytes - own + 15u) & ~15u : 0) + MORE_BYTES, (nums > temps ? nums - temps : 0) + MORE_TEMPS }; vm_write32(i + I_BYTES, own + q.bytes); vm_write32(i + I_TEMPS, temps + q.temps); return q;
}
void less_room(const Room& q) { if (q.i) { vm_write32(q.i + I_BYTES, rd(q.i + I_BYTES) - q.bytes); vm_write32(q.i + I_TEMPS, rd(q.i + I_TEMPS) - q.temps); } }      /* the title counts on from its own numbers */

/* ---- 3. the net ---- */
std::atomic<uint64_t> s_since{ 0 };      /* ms: when the step that goes on began; 0: none */
std::atomic<uint32_t> s_now{ 0 };        /* the list that is being solved */
std::atomic<uint32_t> s_jobs{ 0 };       /* goes on by one when a job begins and when it ends: the same number, the same job */
int s_net = 250; int s_slow; uint32_t s_freed; bool s_blind;
bool stuck_at(uint32_t p)      /* who stands at this entry never gets on */
{
    const uint32_t k = vm_read8(p + 3); if (!k) return false; if (k == 2 || k == 29 || k == 30) return !rd(p + 4); if (k == 31) return !rd(p + 0x10); return k > 31 || !SIZES[k];
}
uint32_t stuck_in(uint32_t list, uint32_t* head)      /* goes the way of 00C83940; 0: it comes to an end */
{
    uint32_t p = list; for (uint32_t n = 0; n < 2000000u; n++) { if (!heap(p) || p < 0x10000u) return 0; const uint32_t k = vm_read8(p + 3); if (!k) return 0; if (stuck_at(p)) return p; if (k == 1) *head = p; p += k == 2 || k == 29 || k == 30 ? rd(p + 4) : k == 31 ? rd(p + 0x10) : SIZES[k]; } return p;      /* round and round */
}
uint32_t stuck_by_registers(void);
bool end_there(uint32_t p, uint64_t t, uint32_t job);      /* writes the end, with the game's thread stopped; false: it has gone on meanwhile */
void net()
{
    for (uint64_t told = 0, last = 0;;) { const bool again = last && ms() - last < 5000; std::this_thread::sleep_for(std::chrono::milliseconds(again ? 15 : 50)); const uint64_t t = s_since.load(); if (!t || (int64_t)(ms() - t) < (again && s_net > 60 ? 60 : s_net)) continue;
        const uint32_t job = s_jobs.load();
        uint32_t head = 0; const uint32_t list = s_blind ? 0 : s_now.load(); uint32_t p = list ? stuck_in(list, &head) : 0; const char* how = "the list of an island"; if (!p) { p = stuck_by_registers(); how = "a small heap, found by the registers"; }
        if (!p) { if (told != t && ms() - t > 2000) { told = t; fprintf(stderr, "[solver] one step of the physics takes longer than 2 s, and it is not the solver's list\n"); fflush(stderr); } continue; }
        const uint8_t k = vm_read8(p + 3); if (!end_there(p, t, job)) continue; s_freed++; last = ms();
        fprintf(stderr, "[solver] THE GAME STOOD STILL FOR %.2f s AND GOES ON: the solver's list had no end (%u times so far), kind %u at %08X: %s\n", (double)(ms() - t) / 1000, s_freed, k, p, how);
        if (head) tell("the constraint there", rd(head + 0xC), 0, 0); char w[200]; int n = 0; for (uint32_t i = 0; i < 16; i++) n += snprintf(w + n, sizeof w - n, " %08X", rd(p - 32u + 4 * i)); fprintf(stderr, "[solver]   from %08X:%s\n", p - 32u, w); fflush(stderr);
        for (int i = 0; i < 40 && s_since.load() == t && s_jobs.load() == job; i++) std::this_thread::sleep_for(std::chrono::milliseconds(5)); }      /* the same step may come to another one */
}
void slow();
void handler(ppu_context* c)
{
    const uint32_t job = r(c, 4); const uint8_t kind = heap(job) ? vm_read8(job) : 255; Room q; s_jobs++;
    if (kind == J_INTEGRATE && s_room) q = more_room(job);
    else if (kind == J_SOLVE) { before_solve(job); const uint32_t h = rd(job + 0x10); s_now = heap(h) ? rd(h + 0x3C) : 0; }
    else if (kind == J_BACK) { before_back(job); const uint32_t t = rd(job + 0x18); s_now = heap(t) ? rd(t + 0xC) : 0; }
    if (s_measure && kind != 255) measure(c, job, kind);
    if (s_slow) slow();
    s_handler(c); s_now = 0; s_jobs++; less_room(q);
}
}

void tm_solver_install(void)
{
    if (const char* e = tm_test_env("TM_SOLVER")) { if (e[0] == '0') return; if (e[0] == '2') s_keep = false; /* only tell */ }
    if (const char* e = tm_test_env("TM_SOLVER_BREAK")) s_break = atoi(e);
    if (const char* e = tm_test_env("TM_SOLVER_ROOM")) s_room = atoi(e) != 0;
    if (const char* e = tm_test_env("TM_SOLVER_NET")) { s_net = atoi(e); if (s_net < 0) s_net = -s_net, s_blind = true; }
    if (const char* e = tm_test_env("TM_SOLVER_SLOW")) s_slow = atoi(e);
    s_measure = tm_test_env("TM_SOLVER_MEASURE") != nullptr;
    if (!(s_handler = ppu_lookup_function(HANDLER))) { fprintf(stderr, "[solver] 0x%08X is not there: off\n", HANDLER); return; }
    ppu_register_function(HANDLER, handler); if (!s_keep) s_room = false;
    if (s_net > 0) std::thread(net).detach();
    fprintf(stderr, "[solver] every list of the physics' solver is looked at before it is solved%s%s; %s\n", s_keep ? "" : ", nothing is changed", s_room ? ", with room to spare" : "", s_net > 0 ? "a step that never ends is ended" : "no net");
}
extern "C" uint32_t tm_solver_freed(void) { return s_freed; }
namespace {
inline bool end_here(uint32_t p, uint64_t t, uint32_t job) { if (s_since.load() != t || s_jobs.load() != job || !stuck_at(p)) return false; *(volatile uint8_t*)(vm_base + p + 3) = 0; return true; }
void slow()      /* tests: a step that is only slow. By turns it waits and it works */
{
    static unsigned n; if (++n % (unsigned)s_slow) return; const bool works = n / (unsigned)s_slow & 1u; const uint64_t t = ms(); const uint32_t was = s_freed; volatile uint32_t x = 0;
    if (works) while (ms() - t < 700) x = x + 1; else std::this_thread::sleep_for(std::chrono::milliseconds(700));
    fprintf(stderr, "[solver] test: job %u %s for %llu ms; the net %s\n", n, works ? "worked" : "waited", (unsigned long long)(ms() - t), s_freed == was ? "let it be" : "WROTE INTO IT");
}
}

/* A small heap is laid out and solved within one job; where its list lies only the game's thread knows, in the registers it goes round with: one holds the address of the byte of the kind (the entry + 3). */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include "../../ps3recomp/runtime/platform/win32_compat.h"      /* the same calls for Linux */
#endif
#if defined(_M_X64) || defined(__x86_64__)
namespace {
std::atomic<HANDLE> s_game{ nullptr };      /* the thread the physics runs on. It opens itself: on Linux only a thread that did is known */
bool in_the_game(uint64_t rip)      /* is it in the game's own code? Who only waits is in the system's */
{
    if (tm_game_code_lo) return rip >= tm_game_code_lo && rip < tm_game_code_hi;
    const int64_t off = (int64_t)(rip - (uint64_t)(uintptr_t)s_handler); return off > -0x20000000ll && off < 0x20000000ll;      /* tests: the code is linked in */
}
bool end_there(uint32_t p, uint64_t t, uint32_t job)
{
    const HANDLE h = s_game.load(); const bool held = h && SuspendThread(h) != (DWORD)-1;
    if (held) { alignas(16) CONTEXT c; memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_CONTROL; GetThreadContext(h, &c); }      /* only who has been asked for his registers stands for certain. No word, no lock until he goes on */
    const bool done = end_here(p, t, job); if (held) ResumeThread(h); return done;
}
uint32_t stuck_by_registers(void)
{
    const HANDLE h = s_game.load(); if (!h) return 0;
    uint32_t same = 0; int times = 0; uint64_t lo = ~0ull, hi = 0;
    for (int i = 0; i < 6; i++) { alignas(16) CONTEXT c; memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER; if (SuspendThread(h) == (DWORD)-1) break; const bool ok = GetThreadContext(h, &c) != 0; ResumeThread(h); if (!ok) break;
        if (!in_the_game(c.Rip)) { times = 0; break; }
        if (c.Rip < lo) lo = c.Rip; if (c.Rip > hi) hi = c.Rip; if (hi - lo > 160) { times = 0; break; }      /* it does more than go round in a small loop */
        uint32_t found = 0; const uint64_t reg[] = { c.Rax, c.Rbx, c.Rcx, c.Rdx, c.Rsi, c.Rdi, c.Rbp, c.R8, c.R9, c.R10, c.R11, c.R12, c.R13, c.R14, c.R15 }; for (int k = 0; k < 15 && !found; k++) for (const uint64_t a : { reg[k], reg[k] - (uint64_t)(uintptr_t)vm_base }) { if (a < 0x10000000u || a >= 0xE0000000u || (a & 15u) != 3u) continue; MEMORY_BASIC_INFORMATION m;
            if (!VirtualQuery(vm_base + a, &m, sizeof m) || m.State != MEM_COMMIT || (m.Protect & (PAGE_GUARD | PAGE_NOACCESS))) continue; if (stuck_at((uint32_t)a - 3u)) { found = (uint32_t)a - 3u; break; } }
        if (!found || (same && found != same)) { times = 0; break; } same = found; times++; Sleep(3); }
    return times == 6 ? same : 0;
}
}
extern "C" void tm_solver_step(int begins)      /* around the step of the physics (hle_extra.cpp) */
{
    if (begins) { if (!s_game.load()) s_game = OpenThread(THREAD_GET_CONTEXT | THREAD_SUSPEND_RESUME, FALSE, GetCurrentThreadId()); if (s_measure) { heap_up(); for (auto& q : s_live) q.head = 0; } } s_since = begins ? ms() : 0;
}
#else
namespace { uint32_t stuck_by_registers(void) { return 0; } bool end_there(uint32_t p, uint64_t t, uint32_t job) { return end_here(p, t, job); } }
extern "C" void tm_solver_step(int begins) { if (begins && s_measure) { heap_up(); for (auto& q : s_live) q.head = 0; } s_since = begins ? ms() : 0; }
#endif
