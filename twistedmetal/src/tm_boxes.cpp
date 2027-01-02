/*
 * A BODY WITHOUT A PLACE. BCUS98106 1.06.
 *
 * The physics keeps the two ends of every body's box in three sorted lists (hkp3AxisSweep, its table of functions at 00EF7034), each between two end marks. A box with a number that is none
 * (0/0) becomes 80000000, which is more than the end mark: it is filed BEHIND it. Nothing happens then. Only when that body leaves, or another one moves past it, does the walk along the list run on behind
 * its end, and writes its marks over whatever lies there: other bodies, their joints, and after them anything. Then the title calls what is no function (until 1.1.9: the end of the game, exit code 3) or stands still.
 * As everybody in a room has the same wreck in the same moment, it took many of them at once.
 * And what a body without a place touches has none either a step later: cars, all of them in the end.
 * So every body that is awake is looked at before and after every step: one whose place, turn, speed or spin is no number stands still where it was at the end of the step before.
 * And every box is looked at before it goes in. A box that is none gets a small one of its own in the corner of the world: the body meets nobody and leaves as any other.
 *
 * WHERE IT COMES FROM. Who is thrown out of a wreck, or is run over, becomes a limp body (003AF938): its parts are put where his bones are (figure + 1820, so many as + 1824 says). The title asks whether he is
 * shown (00382D74), not whether his bones are there. Are they not (a picture of him that is broken or not read yet: the pointer is 0, or the turns are all zero), every part of him is a body without a place.
 * So his bones are looked at first, and those that are none are taken from the last one who had them all: all people have the same 23.
 * TM_BOXES=0: as the console. =2: only tell. =3: also tells the greatest speed, spin and place there has been. TM_BONES=0: without the second half (tests).
 */
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include "tm_guest.h"
#include "tm_test_env.h"
typedef void (*tm_box_fn)(ppu_context*);
extern "C" void ppu_register_function(uint64_t addr, tm_box_fn fn);
extern "C" uint8_t* vm_base;

namespace {
constexpr uint32_t ADD_WHOLE = 0x00A97F28u, ADD = 0x00A94528u, ADD_MANY = 0x00A9F760u, MOVE = 0x00AA3698u, MOVE_WHOLE = 0x00AA1CB8u;
constexpr uint32_t B_OFF = 0x70u, B_SCALE = 0x90u;      /* whole number = (place + off) * scale */
tm_ppu_fn s_add_whole, s_add, s_add_many, s_move, s_move_whole;
bool s_keep = true, s_most;
unsigned s_n;

inline uint32_t rd(uint32_t a) { return vm_read32(a); }
inline float rf(uint32_t a) { const uint32_t u = vm_read32(a); float f; memcpy(&f, &u, 4); return f; }
inline void wf(uint32_t a, float f) { uint32_t u; memcpy(&u, &f, 4); vm_write32(a, u); }

constexpr uint32_t BODY = 0x00EFE878u; bool s_on;
void name_of(uint32_t body, char* name) { const uint32_t t = rd(body + 0x78u) & ~1u; name[0] = 0; if (t >= 0x10000000u && t < 0x50000000u) for (uint32_t i = 0; i < 39; i++) { const uint8_t c = vm_read8(t + i); if (c < 32 || c > 126) return; name[i] = (char)c; name[i + 1] = 0; } }
void told(const char* what, uint32_t handle, uint32_t box)
{
    if (++s_n > 24 && (s_n & (s_n - 1))) return;
    const uint32_t body = handle + (uint32_t)(int32_t)(int8_t)vm_read8(handle + 5) - 0x10u; char name[40]; name_of(body, name);
    fprintf(stderr, "[boxes] a body without a place (%u times), %s: %s, body 0x%08X number %u kind %u, box %08X %08X %08X .. %08X %08X %08X%s\n", s_n, what, name[0] ? name : "no name", body, rd(handle), vm_read8(handle + 4),
            rd(box), rd(box + 4), rd(box + 8), rd(box + 16), rd(box + 20), rd(box + 24), s_keep ? "; kept away from the others" : "");
}
/* a place of its own for every number: in whole numbers, near the corner */
inline uint32_t corner(uint32_t handle) { return 0x00100000u + (rd(handle) & 0x3FFFu) * 0x10000u; }

void whole(const char* what, uint32_t handle, uint32_t box)
{
    for (uint32_t i = 0; i < 3; i++) { const int32_t lo = (int32_t)rd(box + 4 * i), hi = (int32_t)rd(box + 16 + 4 * i);
        if (lo >= 0 && hi >= lo) continue;
        told(what, handle, box); if (!s_keep) return;
        for (uint32_t k = 0; k < 3; k++) { vm_write32(box + 4 * k, corner(handle)); vm_write32(box + 16 + 4 * k, corner(handle) + 0x100u); } return; }
}
void placed(const char* what, uint32_t sweep, uint32_t handle, uint32_t box)
{
    for (uint32_t i = 0; i < 3; i++) { if (rf(box + 4 * i) <= rf(box + 16 + 4 * i) && std::isfinite(rf(box + 4 * i)) && std::isfinite(rf(box + 16 + 4 * i))) continue;
        told(what, handle, box); if (!s_keep) return;
        for (uint32_t k = 0; k < 3; k++) { const float one = 1.f / rf(sweep + B_SCALE + 4 * k), at = (float)corner(handle) * one - rf(sweep + B_OFF + 4 * k); wf(box + 4 * k, at); wf(box + 16 + 4 * k, at + 0x1000 * one); } return; }
}
inline uint32_t r(ppu_context* c, int i) { return (uint32_t)c->gpr[i]; }
void add_whole(ppu_context* c) { whole("it comes", r(c, 4), r(c, 5)); s_add_whole(c); }
void add(ppu_context* c) { placed("it comes", r(c, 3), r(c, 4), r(c, 5)); s_add(c); }
void add_many(ppu_context* c) { const uint32_t h = rd(r(c, 4)), n = rd(r(c, 4) + 4), b = rd(r(c, 5)); for (uint32_t i = 0; i < n && n < 20000; i++) placed("it comes with others", r(c, 3), rd(h + 4 * i), b + 32 * i); s_add_many(c); }
void move(ppu_context* c) { const uint32_t h = r(c, 4), b = r(c, 5), n = r(c, 6); for (uint32_t i = 0; i < n && n < 20000; i++) placed("it moves", r(c, 3), rd(h + 4 * i), b + 32 * i); s_move(c); }
void move_whole(ppu_context* c) { const uint32_t h = r(c, 4), b = r(c, 5), n = r(c, 6); for (uint32_t i = 0; i < n && n < 20000; i++) whole("it moves", rd(h + 4 * i), b + 32 * i); s_move_whole(c); }
/* ---- who is in the match, before and after every step of the physics ---- */
/* A body: + E0 its motion: + F0 three directions and the place, + 130 two places of its middle and two turns, + 1B0 speed, + 1C0 spin. The world: + 28 the groups that are awake (list, count); a group: + 4C its bodies (list, count). */
constexpr uint32_t B_NO = 0xD4u /* its number, never given twice */, STATE = 0xF0u, WORDS = 56u; /* up to + 1D0 */
struct Kept { uint32_t no = 0, step = 0, w[WORDS]; };
std::unordered_map<uint32_t, Kept> s_was; uint32_t s_step, s_back;
inline bool below(uint32_t u, uint32_t bits) { return (u >> 23 & 255u) < 127u + bits; }      /* a number, and smaller than 2 to the power of `bits` */
inline bool real(uint32_t u) { return below(u, 17); }      /* a place on a map: none is 131,072 ft wide. Until 1.1.12 sixteen million were good enough: a car with such a speed is in every box of the map at once */
/* below 2 to the power of `bits`: 32,768 ft/s, a million rad/s, 131,072 ft; a turn is a matrix or four numbers of a length of 1. Spin has to have that much room: what flies off a broken thing is BORN with 4,782 and 5,927 rad/s (LA Skyline),
 * and the physics itself brings it down in its first step. A limit of 4,096 took such pieces for broken and put them under the map. */
struct Part { uint32_t from, n, bits; const char* is; };
constexpr Part PART[] = { { 48, 3, 15, "speed" }, { 52, 3, 20, "spin" }, { 12, 3, 17, "place" }, { 0, 3, 1, "turn" }, { 4, 3, 1, "turn" }, { 8, 3, 1, "turn" }, { 16, 3, 17, "middle" }, { 20, 3, 17, "middle" }, { 24, 4, 1, "turn" }, { 28, 4, 1, "turn" } };
const Part* wrong(const uint32_t* w, uint32_t* which, const Part* from = PART)
{
    for (const Part* q = from; q != PART + sizeof PART / sizeof *PART; q++) for (uint32_t i = 0; i < q->n; i++) if (!below(w[q->from + i], q->bits)) { *which = w[q->from + i]; return q; }
    return nullptr;
}
void name_or(uint32_t b, char* name);
void most(uint32_t b, const uint32_t* w, bool after)      /* TM_BOXES=3: how near do good bodies come to the limits? */
{
    static float had[3][2]; static const uint32_t FROM[3] = { 48, 52, 12 }; static const char* const IS[3] = { "speed", "spin", "place" };
    for (int k = 0; k < 3; k++) { float f = 0; for (uint32_t i = 0; i < 3; i++) { float x; memcpy(&x, w + FROM[k] + i, 4); x = std::fabs(x); if (x > f) f = x; }
        if (!(f > had[k][after] * 1.1f)) continue; had[k][after] = f; char name[40]; name_or(b, name); fprintf(stderr, "[boxes] the greatest %s %s the physics so far: %.1f, %s, motion %u\n", IS[k], after ? "after" : "before", f, name, vm_read8(b + 0xE8u)); }
}
/* A car keeps more than its body: what its wheels touch, how they turn. Once that is no number it gives its body one again in every step, for 5 to 20 seconds (seen). So that part of it is kept as well, and what is no number in it gets what stood there before. */
constexpr uint32_t CARS = 0x012BB0F0u, PLACES = 18u, V_BODY = 0x5A48u, V_COPTER = 0x59F4u, V_KIND = 0x94u, V_FROM = 0x5A00u, V_MORE = 0x3000u, V_SIZE = V_FROM + V_MORE;
uint32_t s_car[PLACES]; uint8_t s_wheels[PLACES][V_MORE];      /* as it lies there */
inline uint32_t body_of(uint32_t v) { return rd(v + (vm_read8(v + V_KIND) == 2 ? V_COPTER : V_BODY)); }
inline bool none(uint32_t u) { return (u & 0x7FFF0000u) == 0x7FC00000u || (u & 0x7FFFFFFFu) == 0x7F800000u; }      /* no number, or without an end */
int mend(uint32_t b)      /* whose body is it? */
{
    for (uint32_t p = 0; p < PLACES; p++) { const uint32_t v = rd(CARS + 4 * p); if (v < 0x10000u || body_of(v) != b) continue;
        if (s_keep) for (uint32_t o = 0; o < V_SIZE; o += 4) if (none(rd(v + o))) { vm_write32(v + o, 0); if (o >= V_FROM && s_car[p] == v) { memcpy(vm_base + v + o, s_wheels[p] + (o - V_FROM), 4); if (none(rd(v + o))) vm_write32(v + o, 0); } }
        return (int)p; }
    return -1;
}
void name_or(uint32_t b, char* name)
{
    name_of(b, name); if (!name[0]) snprintf(name, 40, "a thing"); for (uint32_t p = 0; p < PLACES; p++) { const uint32_t v = rd(CARS + 4 * p); if (v >= 0x10000u && body_of(v) == b) snprintf(name, 40, "the car of player %u", p); }
}
void heal(uint32_t b, const uint32_t* w, const Part* what, uint32_t which, bool after)
{
    const int who = mend(b); uint32_t other; const bool stays = what < PART + 2 && !wrong(w, &other, PART + 2);      /* only how it moves is wrong, not where it is */
    const auto it = s_was.find(b); const bool had = it != s_was.end() && it->second.no == rd(b + B_NO); const uint32_t n = ++s_back;
    if (n <= 24 || !(n & (n - 1))) { char name[40]; name_of(b, name); if (who >= 0) snprintf(name, sizeof name, "the car of player %d", who); float q[3] = {}; if (had) memcpy(q, it->second.w + 12, 12);
        float f; memcpy(&f, &which, 4); char is[48]; if (std::isfinite(f)) snprintf(is, sizeof is, "too much, %.6g", f); else snprintf(is, sizeof is, "no number, %08X", which);
        fprintf(stderr, "[boxes] %s, body 0x%08X: its %s is %s, %s (%u times)%s", name[0] ? name : "a thing", b, what->is, is, after ? "after the physics" : "before the physics", n, !s_keep ? "" : had ? ", back to where it was:" : stays ? ", it stands still where it is" : ", it gets a place of its own");
        fprintf(stderr, had ? " %.1f %.1f %.1f\n" : "\n", q[0], q[1], q[2]); }
    if (!s_keep) return;
    uint32_t to[WORDS]; memcpy(to, had ? it->second.w : w, sizeof to); const uint32_t ONE = 0x3F800000u;
    if (!had && !stays) { for (uint32_t i = 0; i < 12; i++) to[i] = i % 5 ? 0 : ONE; for (uint32_t i = 12; i < 36; i++) if ((i & 3) < 3 || i >= 24) to[i] = 0; to[27] = to[31] = ONE;
        const float low = -3000; for (uint32_t i : { 14u, 18u, 22u }) memcpy(to + i, &low, 4); }
    else if (had) for (uint32_t i = 0; i < 4; i++) { if (i < 3) to[16 + i] = to[20 + i]; to[24 + i] = to[28 + i]; }      /* where it was at the end of that step, and nowhere else before */
    to[15] = w[15]; to[19] = w[19]; to[23] = w[23];      /* the clock goes on */
    for (uint32_t i = 32; i < 40; i++) if (i >= 36 || !real(to[i])) to[i] = 0;
    for (uint32_t i = 48; i < WORDS; i++) to[i] = 0;                        /* it stands still */
    for (uint32_t i = 0; i < WORDS; i++) if (to[i] != w[i]) vm_write32(b + STATE + 4 * i, to[i]);
    Kept& q = s_was[b]; q.no = rd(b + B_NO); q.step = s_step; memcpy(q.w, to, sizeof to);      /* does it come again in the next step: here it stands */
}
}
void tm_bodies_look(uint32_t world, int after)
{
    if (!s_on || !world) return;
    if (!after) s_step++;
    const uint32_t groups = rd(world + 0x28u), n = rd(world + 0x2Cu); uint32_t w[WORDS]; if (n > 4096u || groups < 0x10000u) return;
    for (uint32_t g = 0; g < n; g++) { const uint32_t at = rd(groups + 4 * g); if (at < 0x10000u) continue; const uint32_t list = rd(at + 0x4Cu), k = rd(at + 0x50u); if (k > 8192u || list < 0x10000u) continue;
        for (uint32_t i = 0; i < k; i++) { const uint32_t b = rd(list + 4 * i); if (b < 0x10000u || rd(b) != BODY) continue;
            for (uint32_t j = 0; j < WORDS; j++) w[j] = rd(b + STATE + 4 * j);
            uint32_t which; if (const Part* what = wrong(w, &which)) { heal(b, w, what, which, after != 0); continue; }
            if (s_most) most(b, w, after != 0);
            if (after) { Kept& q = s_was[b]; q.no = rd(b + B_NO); q.step = s_step; memcpy(q.w, w, sizeof w); } } }
    if (after) for (uint32_t p = 0; p < PLACES; p++) { const uint32_t v = rd(CARS + 4 * p), b = v >= 0x10000u ? body_of(v) : 0; const auto it = b ? s_was.find(b) : s_was.end(); if (s_car[p] != v) s_car[p] = 0; if (it == s_was.end() || it->second.step != s_step) continue;
        memcpy(s_wheels[p], vm_base + v + V_FROM, V_MORE); s_car[p] = v; }
    if (after && s_was.size() > 6000) for (auto it = s_was.begin(); it != s_was.end();) it = s_step - it->second.step > 2 ? s_was.erase(it) : std::next(it);
}
namespace {
/* ---- the bones of who goes limp ---- */
constexpr uint32_t THROWN = 0x003869D8u, RUN_OVER = 0x00382E18u;      /* (state): + 4 his brain, there + 54 the figure. Both are reached through the tables of their classes only */
constexpr uint32_t F_BONES = 0x1820u, F_COUNT = 0x1824u, F_OWN = 0x990u /* his own list of them, filled in the same call */, F_ROOT = 0x1740u, MOST = 24u;
constexpr uint32_t PEOPLE = 0x0171CCF0u, P_COUNT = 0x1024Cu, P_LIST = 0xFC80u;
tm_ppu_fn s_thrown, s_run_over;
float s_pose[MOST][16]; uint32_t s_posed;
bool good(const float* m) { for (int i = 0; i < 16; i++) if ((i & 3) < 3 && !(std::fabs(m[i]) < 1e5f)) return false; for (int i = 0; i < 12; i += 4) if (!(m[i] * m[i] + m[i + 1] * m[i + 1] + m[i + 2] * m[i + 2] > 1e-8f)) return false; return true; }
void get(uint32_t a, float* m) { for (uint32_t i = 0; i < 16; i++) m[i] = rf(a + 4 * i); }
void put(uint32_t a, const float* m) { for (uint32_t i = 0; i < 16; i++) wf(a + 4 * i, m[i]); }
bool pose_of(uint32_t figure)      /* are all his bones there? then they are kept */
{
    const uint32_t b = rd(figure + F_BONES), n = vm_read8(figure + F_COUNT); float m[MOST][16]; if (b < 0x10000000u || b >= 0x50000000u || !n || n > MOST) return false;
    for (uint32_t i = 0; i < n; i++) { get(b + 64 * i, m[i]); if (!good(m[i])) return false; }
    memcpy(s_pose, m, sizeof m); s_posed = n; return true;
}
void limp(ppu_context* c, tm_ppu_fn fn)
{
    const uint32_t brain = rd(r(c, 3) + 4), f = brain ? rd(brain + 0x54) : 0, n = f ? vm_read8(f + F_COUNT) : 0; static const float ONE[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
    if (!f) { fn(c); return; }
    float root[16]; get(f + F_ROOT, root); if (!good(root)) { float one[16]; memcpy(one, ONE, sizeof one); for (int i = 12; i < 15; i++) if (std::fabs(root[i]) < 1e5f) one[i] = root[i]; put(f + F_ROOT, one); fprintf(stderr, "[boxes] who goes limp stands nowhere\n"); }
    if (!n || n > MOST || pose_of(f)) { fn(c); return; }
    if (s_posed != n) { const uint32_t m = rd(PEOPLE), k = m ? rd(m + P_COUNT) : 0; for (uint32_t i = 0; i < k && i < 0xB0u && s_posed != n; i++) { const uint32_t o = rd(m + P_LIST + 8 * i + 4); if (o && vm_read32(o + 8) && vm_read8(o + F_COUNT) == n) pose_of(o); } }
    const uint32_t had = rd(f + F_BONES), b = had >= 0x10000000u && had < 0x50000000u ? had : f + F_OWN; uint32_t bad = 0;
    for (uint32_t i = 0; i < n; i++) { float m[16]; if (b == had) { get(b + 64 * i, m); if (good(m)) continue; } bad++; put(b + 64 * i, s_posed == n ? s_pose[i] : ONE); }
    static unsigned times; if (++times <= 24 || !(times & (times - 1))) fprintf(stderr, "[boxes] who goes limp has no bones (%u times): figure 0x%08X, %u of %u missing, list at 0x%08X; %s\n", times, f, bad, n, had, s_posed == n ? "he gets those of another" : "he gets straight ones");
    if (b != had) vm_write32(f + F_BONES, b);
    fn(c); drain(c);
    if (b != had) vm_write32(f + F_BONES, had);
}
void thrown(ppu_context* c) { limp(c, s_thrown); }
void run_over(ppu_context* c) { limp(c, s_run_over); }
}

void tm_boxes_install(void)
{
    if (const char* e = tm_test_env("TM_BOXES")) { if (e[0] == '0') return; if (e[0] == '2') s_keep = false; /* only tell */ s_most = e[0] == '3'; }
    const struct { uint32_t at; tm_ppu_fn* was; tm_box_fn now; } ALL[] = { { ADD_WHOLE, &s_add_whole, add_whole }, { ADD, &s_add, add }, { ADD_MANY, &s_add_many, add_many }, { MOVE, &s_move, move }, { MOVE_WHOLE, &s_move_whole, move_whole } };
    for (const auto& a : ALL) if (!(*a.was = ppu_lookup_function(a.at))) { fprintf(stderr, "[boxes] 0x%08X is not there: off\n", a.at); return; }
    for (const auto& a : ALL) ppu_register_function(a.at, a.now);
    bool bones = s_keep; if (const char* e = tm_test_env("TM_BONES")) bones = e[0] != '0';
    if (bones && (s_thrown = ppu_lookup_function(THROWN)) && (s_run_over = ppu_lookup_function(RUN_OVER))) { ppu_register_function(THROWN, thrown); ppu_register_function(RUN_OVER, run_over); } else bones = false;
    s_on = true;
    fprintf(stderr, "[boxes] every body's box is looked at%s%s\n", bones ? ", and the bones of who goes limp" : "", s_keep ? "" : ", nothing is changed");
}
