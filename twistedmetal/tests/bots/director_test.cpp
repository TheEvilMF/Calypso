// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The orders of the computer drivers without the game: src/tm_bots_director.cpp itself on a made-up memory; the title's routines that carry an order out are stand-ins which do what those do to the driver. tests\bots\director.bat runs it. */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define POINTS WIN_POINTS
#include <windows.h>
#undef POINTS
#include "ppu_recomp.h"
[[noreturn]] static void stray(const char* what, uint64_t a) { printf("BAD  %s at %llX\n", what, (unsigned long long)a); exit(2); }
extern "C" {
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = 0x7F800000u, ppu_hle_inject_base = 0xD0000000u; uint32_t g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
uint8_t  (vm_read8)(uint64_t a)  { stray("read", a); }  uint16_t (vm_read16)(uint64_t a) { stray("read", a); }  uint32_t (vm_read32)(uint64_t a) { stray("read", a); }  uint64_t (vm_read64)(uint64_t a) { stray("read", a); }
void (vm_write8)(uint64_t a, uint8_t)   { stray("write", a); }  void (vm_write16)(uint64_t a, uint16_t) { stray("write", a); }  void (vm_write32)(uint64_t a, uint32_t) { stray("write", a); }  void (vm_write64)(uint64_t a, uint64_t) { stray("write", a); }
uint64_t ppu_timebase_now(void) { return 1; }
}
#include "../../src/tm_bots_director.cpp"
#include "../../src/tm_gamefile.h"
extern const tm_gameface* const g_tm_gameface = nullptr;
static uint32_t s_watch; bool tm_watches(uint32_t p) { return s_watch >> p & 1u; }
static int s_zone; static const float BOX[3][4] = { { 0, 600, 0, 600 }, { 3000, 3600, 0, 600 }, { 0, 400, 4000, 4400 } }; static constexpr uint32_t SPOT = 0x01E10000u, REGION = 0x01E20000u; static bool s_cage;
bool tm_cage_on() { return s_cage; } int tm_cage_zone(float b[4], float*) { if (b && s_cage) memcpy(b, BOX[s_zone], 16); return s_cage ? s_zone : -1; }
uint32_t tm_cage_places_point(uint32_t k) { return SPOT + 0x40 * ((uint32_t)s_zone * 18 + k); }
static P3 spot(uint32_t p) { return point(p); } static ppu_context cpu; static int bad, points, s_refuses = -1; static const char* s_case = "";
static void w32(uint32_t a, uint32_t v) { vm_write32(a, v); }
static uint32_t V(uint32_t i) { return 0x01C00000u + i * 0x8000u; } static uint32_t A(uint32_t i) { return 0x01D00000u + i * 0x9000u; }
static void check(bool ok, const char* what, double a = 0, double b = 0) { points++; if (!ok) { bad++; printf("BAD  %s: %s (%g, %g)\n", s_case, what, a, b); } }
static void set_prey(void* p) { ppu_context* c = (ppu_context*)p; const uint32_t v = (uint32_t)c->gpr[4]; vm_write8((uint32_t)c->gpr[3] + A_PREY, v ? vm_read8(v + V_NUMBER) : 255); }
static void set_does(void* p) { ppu_context* c = (ppu_context*)p; const uint32_t ai = (uint32_t)c->gpr[3], now = vm_read32(ai + A_DOES); if (now == FLEES || (s_refuses >= 0 && ai == A(s_refuses))) return; w32(ai + A_DOES, (uint32_t)c->gpr[4]); }
static void must_do(void* p) { ppu_context* c = (ppu_context*)p; w32((uint32_t)c->gpr[3] + A_DOES, (uint32_t)c->gpr[4]); }
static void set_target(void* p) { ppu_context* c = (ppu_context*)p; w32((uint32_t)c->gpr[3] + A_TARGET, (uint32_t)c->gpr[4]); }
static void point_of(void* p) { ppu_context* c = (ppu_context*)p; c->gpr[3] = REGION + 0x40 * (uint32_t)c->gpr[4]; }
static void set_region(void* p) { ppu_context* c = (ppu_context*)p; const uint32_t ai = (uint32_t)c->gpr[4], r = (uint32_t)c->gpr[5]; check(!vm_read8(BOSS + B_MARKS + r), "a region twice", r); vm_write8(BOSS + B_MARKS + r, 1); w32(ai + A_REGION, r); w32(ai + A_TARGET, REGION + 0x40 * r); }
static void nothing(void*) {}
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a)
{
    switch (a) { case SET_PREY: return set_prey; case SET_DOES: return set_does; case MUST_DO: return must_do; case SET_TARGET: return set_target; case NEXT_WAY: return nothing; case POINT_OF: return point_of; case SET_REGION: return set_region; }
    printf("BAD  nobody at %08X\n", a); bad++; return nothing;
}
extern "C" void ppu_register_function(uint64_t, void (*)(ppu_context*)) {}

static int s_most; static uint32_t s_people; static void put(uint32_t i, float x, float y) { wf(V(i) + 0x7040, x); wf(V(i) + 0x7044, y); }
static bool man(int i) { return s_people >> i & 1u; } static uint32_t D(int i) { return vm_read32(A(i) + A_DOES); } static int prey(int i) { return vm_read8(A(i) + A_PREY); }
/* most: places; people: a bit for each place with a person, the others are the computer's. A new level; everybody 100 ft apart on a line */
static void match(const char* name, int mode, int most, uint32_t people, uint32_t watch, bool cage = false)
{
    static uint32_t level = 0x01E00000u; s_case = name; s_watch = watch; s_most = most; s_people = people; s_cage = cage; s_zone = 0; s_refuses = -1; level += 0x100; w32(LEVEL, level); w32(CLIENT, 6); vm_write8(MOST, (uint8_t)(most + 1)); vm_write8(MODE, (uint8_t)mode); const double dt = 1 / 60.0; uint64_t u; memcpy(&u, &dt, 8); vm_write64(STEP, u);
    w32(REGIONS, 20); for (uint32_t r = 0; r < 32; r++) { wf(REGION + 0x40 * r, 150.f * r); wf(REGION + 0x40 * r + 4, 300); } for (int z = 0; z < 3; z++) for (int k = 0; k < 18; k++) { const uint32_t p = SPOT + 0x40 * (z * 18 + k); wf(p, BOX[z][0] + 60 + (k % 6) * (BOX[z][1] - BOX[z][0] - 120) / 5); wf(p + 4, BOX[z][2] + 60 + (k / 6) * (BOX[z][3] - BOX[z][2] - 120) / 2); }
    uint32_t bots_ = 0, n_people = 0; for (uint32_t i = 0; i < PLACES; i++) { const uint32_t v = V(i), n = v + 0x7000; const bool in = (int)i < most; w32(VEHICLES + 4 * i, in ? v : 0); w32(v + V_NODE, n); put(i, 100.f * i, 0); vm_write8(v + V_NUMBER, (uint8_t)i); w32(v + V_LOADED, 4); w32(v + V_ON_MAP, 0x40000000u); w32(v + 0x41F0u, driver_of(i)); w32(driver_of(i) + D_PLACE, i); wf(v + V_STANDS, 0);
        vm_write8(player(i) + P_VEHICLE, (uint8_t)i); w32(player(i) + P_SIDE, i & 1u); w32(driver_of(i) + C_WHO, !in ? 0 : man((int)i) ? 1 : 2); for (uint32_t k = 0; k < 0x9000; k += 4) w32(A(i) + k, 0); w32(A(i), v); w32(A(i) + A_DOES, cage ? DRIVES_IN : GATHERS); vm_write8(A(i) + A_PREY, 255); if (in && !man((int)i)) w32(LIST + 4 * bots_++, A(i)); n_people += in && man((int)i); }
    w32(BOSS + B_BOTS, bots_); w32(BOSS + B_PEOPLE, n_people); w32(BOSS + B_LOOKED, 0);
}
static void think() { wf(BOSS + B_CLOCK, 9); for (int i = 0; i < s_most; i++) if (!man(i)) { cpu.gpr[1] = 0x01F00000u; tm_bots_direct(&cpu, A(i)); check((uint32_t)cpu.gpr[1] == 0x01F00000u, "the stack"); tm_bots_thought(A(i)); } }
static void run(double s) { for (int k = 0; k < (int)(s * 60); k++) think(); }
static int attack(int side_ = -1) { int n = 0; for (int i = 0; i < s_most; i++) n += !man(i) && D(i) == ATTACKS && (side_ < 0 || (i & 1) == side_); return n; }

/* 400 points with roads by chance (some one way): the way a bot gets is the shortest, against the slow and simple reckoning; and it is where the title looks for it */
static void roads()
{
    s_case = "roads"; constexpr uint32_t T = 0x01E40000u; constexpr int N = 400; std::vector<std::vector<int>> in(N), out(N); for (uint32_t k = 0; k < N * 0x40u; k += 4) w32(T + k, 0);
    for (int i = 0; i < N; i++) { wf(T + 64 * i, (float)rnd(3000)); wf(T + 64 * i + 4, (float)rnd(3000)); vm_write8(T + 64 * i + 0x1D, (uint8_t)(6 + rnd(20))); vm_write16(T + 64 * i + 0x14, rnd(9) ? 0 : 4); }
    const auto road = [&](int a, int b) { if (a != b && out[a].size() < 5 && in[b].size() < 5) { vm_write16(T + 64 * a + 0x20 + 2 * (uint32_t)out[a].size(), (uint16_t)b); vm_write16(T + 64 * b + 0x30 + 2 * (uint32_t)in[b].size(), (uint16_t)a); out[a].push_back(b); in[b].push_back(a); vm_write8(T + 64 * a + 0x1F, (uint8_t)out[a].size()); vm_write8(T + 64 * b + 0x1E, (uint8_t)in[b].size()); } };
    for (int i = 0; i < 700; i++) { const int a = (int)rnd(N), b = (int)rnd(N); road(a, b); if (rnd(4)) road(b, a); }
    w32(POINTS + 4, T); w32(POINTS + 0xD0, N); s_roads.read(); check(s_roads.points == N, "all points"); const uint32_t w = A(3) + A_WAY;
    for (int to : { 0, 17, 399 }) {
        std::vector<float> d(N, 1e9f); d[to] = 0; for (bool more = true; more;) { more = false; for (int a = 0; a < N; a++) for (int b : out[a]) if (d[b] + s_roads.leg(a, b) < d[a] - .01f) { d[a] = d[b] + s_roads.leg(a, b); more = true; } }
        s_roads.give(A(3), to); int there_ = 0; for (int i = 0; i < N; i++) { const float f = vm_f32(w + 0x20 + 4 * i); if (i == to) continue; if (d[i] > 1e8f) { check(f < 0 && vm_read16(w + 0x4820 + 2 * i) == 0xFFFF, "no way", i, f); continue; } check(std::fabs(f - d[i]) < 1, "the shortest", f, d[i]); int k = i, n = 0; float drove = 0; while (k != to && n++ < N) { const int j = (int16_t)vm_read16(w + 0x4820 + 2 * k); if (j < 0) break; drove += s_roads.leg(k, j); k = j; } check(k == to && std::fabs(drove - d[i]) < 1, "and it leads there", drove, d[i]); there_++; }
        check(there_ > 200, "most have a way", there_); check(vm_read32(w) == T + 64 * to && vm_read32(w + 4) == T + 64 * to && vm_read8(w + 0x7834) == 1 && !vm_read8(w + 0x7835) && !vm_read8(w + 0x7838), "the title's search is over"); }
    /* the health he fetches (tm_bots_head.cpp): the nearest by road, never one that lies far above every road */
    for (int n = 0; n < 200; n++) {
        const int from = (int)rnd(N); w32(A(3) + A_NOW, T + 64 * (uint32_t)from); static float place[6][4]; bool roof[6]; for (int k = 0; k < 6; k++) { const P3 q = point(T + 64 * rnd(N)); roof[k] = rnd(3) == 0; place[k][0] = (float)q.x + 20; place[k][1] = (float)q.y; place[k][2] = (float)q.z + (roof[k] ? 5000.f : 4.f); } uint32_t by = 0; float far_ = 1e9f; const int k = tm_bots_by_road({ A(3), V(3), 3 }, place, 6, 0, &far_, &by); s_roads.search(from, false);
        float least = 1e9f; for (int j = 0; j < 6; j++) if (!roof[j]) { int i0 = 0; double d0 = 1e30; for (int i = 0; i < N; i++) if (const double l = len(s_roads.n[i].p - P3{ place[j][0], place[j][1], place[j][2] }); l < d0) { d0 = l; i0 = i; } if (s_roads.far_[i0] >= 0) least = std::min(least, s_roads.far_[i0]); } check(least > 1e8f ? k < 0 : k >= 0 && !roof[k] && s_roads.far_[s_roads.number(by)] <= least + 25, "the nearest health by road", k, least); if (k >= 0) { uint32_t other = by; far_ = 1e9f; if (tm_bots_by_road({ A(3), V(3), 3 }, &place[k], 1, by, &far_, &other) == 0) check(other != by && len(point(other) - P3{ place[k][0], place[k][1], place[k][2] }) < 186, "and from another side", other, by); } }
    LARGE_INTEGER a, b, f; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); for (int i = 0; i < 1000; i++) s_roads.give(A(3), i % N); QueryPerformanceCounter(&b); printf("   a way costs %.3f ms\n", (b.QuadPart - a.QuadPart) * 1000.0 / f.QuadPart / 1000); w32(POINTS + 4, 0); w32(POINTS + 0xD0, 0); s_roads.read();
}

int main()
{
    vm_base = (uint8_t*)VirtualAlloc(nullptr, 0x80000000ull, MEM_RESERVE, PAGE_NOACCESS); if (!vm_base) return 3;
    VirtualAlloc(vm_base, 0x02000000u, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(vm_base + 0x7F400000u, 0x400000u, MEM_COMMIT, PAGE_READWRITE);
    roads();
    match("one person, five bots", 0, 6, 1, 0); think(); check(attack() == 2, "two attack from the first picture on", attack()); check(D(1) == ATTACKS && D(2) == ATTACKS, "the nearest two"); check(!vm_read32(BOSS + B_CLOCK), "the title's own orders stay away"); run(30); check(attack() == 2, "still two", attack()); for (int i = 1; i < 6; i++) check(prey(i) == 0, "he is everybody's prey", i, prey(i));
        w32(A(1) + A_DOES, FLEES); think(); check(attack() == 2 && D(3) == ATTACKS, "one flees: the next one attacks in the next picture", attack()); w32(V(2) + V_ON_MAP, 0xC0000000u); think(); check(D(4) == ATTACKS, "one is dead: the next one", D(4));
    match("a guest takes over", 0, 6, 2, 0); run(1); check(attack() == 2 && prey(0) == 1, "the person sits at place 1", attack(), prey(0));
    match("three people at 0, 9 and 17, fifteen bots", 0, 18, 0x20201, 0); run(12); { int of[18] = {}; bool ok = true; for (int i = 0; i < 18; i++) if (!man(i)) { ok &= prey(i) == 0 || prey(i) == 9 || prey(i) == 17; if (D(i) == ATTACKS) of[prey(i) % 18]++; } check(ok, "only people are prey"); check(attack() == 9 && of[0] == 3 && of[9] == 3 && of[17] == 3, "three for each", of[0], of[17]); }
    match("he watches, the other drives", 0, 15, 3, 1); run(12); { bool ok = true; for (int i = 2; i < 15; i++) ok &= prey(i) == 1; check(ok && attack() == 2, "nobody is after who watches", attack()); }
    match("nobody drives", 0, 15, 1, 1); run(6); check(attack() == 0 && vm_read32(BOSS + B_CLOCK), "that is tm_watch_bots.cpp's");
    match("he stands for more than ten seconds", 0, 8, 1, 0); run(1); wf(V(0) + V_STANDS, 30); w32(BOSS + B_HIT_LEAST, A(7)); w32(BOSS + B_HIT_MOST, A(1)); run(25); check(D(7) == ATTACKS && D(1) != ATTACKS, "they take turns", D(7), D(1));
    match("an attacker stands far away", 0, 6, 1, 0); for (int i = 1; i < 6; i++) put(i, 1000.0f + 200 * i, 0); put(0, 0, 0); run(6); check(D(1) == ATTACKS && D(2) == ATTACKS, "the nearest two", D(1), D(2)); wf(V(1) + V_STANDS, 8); run(6); check(D(1) != ATTACKS && D(3) == ATTACKS && attack() == 2, "he does not get there: another one", D(1), D(3)); put(1, 100, 0); run(6); check(D(1) == ATTACKS, "near he may stand", D(1));
    match("ambush", 0, 6, 1, 0); for (int i = 1; i < 6; i++) { wf(A(i) + A_SKILL, .5f); wf(A(i) + A_ARMS, .8f); wf(A(i) + A_TO_PREY, 500); } run(2); { int n = 0; for (int i = 1; i < 6; i++) n += D(i) == AMBUSH; check(n >= 1 && attack() == 2, "one waits for him", n, attack()); }
    for (int mode : { 3, 4, 5 }) { match("teams: a person with bots against bots", mode, 10, 1, 0); run(12); bool ok = true; for (int i = 1; i < 10; i++) ok &= prey(i) != 255 && (prey(i) & 1) != (i & 1); check(ok, "never his own side"); check(attack(1) == 2, "two after the person", attack(1)); check(attack(0) == 2, "and his side fights, too", attack(0));
        for (int i = 1; i < 10; i += 2) check(prey(i) == 0, "the person first", i, prey(i)); }
    match("teams: two people of one side", 3, 12, 5, 0); run(12); check(attack(1) == 6, "all six after them", attack(1)); check(attack(0) == 3, "three of theirs", attack(0));
    match("more than four people", 0, 18, 0xFFu, 0); run(1); for (int i = 8; i < 18; i++) for (int k = 0; k < CLOCKS; k++) w32(A(i) + A_CLOCKS + 4 * k, 0x100u * i + k); for (int i = 8; i < 18; i++) tm_bots_thought(A(i)); { w32(BOSS + B_LOOKED, 2); for (int k = 0; k < 4; k++) w32(A(10) + A_CLOCKS + 4 * k, 0xDEAD); think(); bool ok = true; for (int k = 0; k < CLOCKS; k++) ok &= vm_read32(A(10) + A_CLOCKS + 4 * k) == 0x100u * 10 + k; check(ok, "his clocks are his again"); }
    match("the ring: five inside with the person", 0, 6, 1, 0, true); for (int i = 0; i < 6; i++) put(i, 100.f + 80 * i, 300); run(1); check(attack() == 2, "they attack", attack()); for (int i = 1; i < 6; i++) { check(D(i) != DRIVES_IN && !tm_bots_drives_in(A(i)), "nobody is told to stand", i, D(i)); const uint32_t t = vm_read32(A(i) + A_TARGET); if (D(i) == GATHERS) check(t && outside(spot(t)) <= 0, "who gathers stays inside", i); }
        for (int k = 0; k < 40; k++) { for (int i = 1; i < 6; i++) if (D(i) == GATHERS) w32(A(i) + A_NOW, vm_read32(A(i) + A_TARGET)); think(); for (int i = 1; i < 6; i++) if (D(i) == GATHERS) { const uint32_t t = vm_read32(A(i) + A_TARGET); check(t != vm_read32(A(i) + A_NOW) && outside(spot(t)) <= 0, "there: to the next place, inside", i); } }
        for (int i = 1; i < 6; i++) if (D(i) == GATHERS) { w32(A(i) + A_TARGET, REGION + 0x40 * 19); think(); check(outside(spot(vm_read32(A(i) + A_TARGET))) <= 0, "the title sent him out of the ring: back"); }
        w32(A(5) + A_DOES, FLEES); s_zone = 1; think(); think(); think(); for (int i = 1; i < 6; i++) { check(D(i) == DRIVES_IN && tm_bots_drives_in(A(i)), "it moves: all drive in within three pictures, also who fled", i, D(i)); const uint32_t t = vm_read32(A(i) + A_TARGET); check(t && outside(spot(t)) <= 0, "to a place inside"); for (int j = 1; j < i; j++) check(t != vm_read32(A(j) + A_TARGET), "each to his own"); }
        { const uint32_t t = vm_read32(A(2) + A_TARGET); w32(A(2) + A_TARGET, SPOT + 0x40 * 40); think(); check(vm_read32(A(2) + A_TARGET) == t, "he keeps his way, whatever the title says"); }
        put(3, 3100, 300); think(); check(D(3) != DRIVES_IN && attack() == 0, "inside, but the person is not: he does not drive out after him", D(3)); put(0, 3300, 300); think(); think(); check(D(3) == ATTACKS && prey(3) == 0, "now he is", D(3)); put(3, 2990, 300); run(1); check(D(3) == ATTACKS, "10 ft over the line for a second is nothing"); run(2); check(D(3) == DRIVES_IN, "longer is: back in", D(3)); put(3, 3100, 300); run(.1); check(D(3) == ATTACKS, "and on", D(3));
        put(3, 2800, 300); think(); check(D(3) == DRIVES_IN, "200 ft: at once");
        { uint32_t t = 0; const uint32_t pad = 0x01E60000u; w32(A(4) + A_PAD, pad); wf(pad + P_BACK, 0); wf(pad + P_GAS, 1); wf(pad + P_TURBO, 1); int k = 0; for (; k < 30; k++) { const P3 p = at(V(4)); put(4, (float)p.x + (k % 2 ? 30 : -30), (float)p.y); run(.1); } k = 0; t = vm_read32(A(4) + A_TARGET); wf(pad + P_BACK, 0); wf(pad + P_GAS, 1); wf(pad + P_TURBO, 1); for (; k < 200; k++) { run(.05); tm_bots_thought(A(4)); if (vm_f32(pad + P_BACK) > 0) break; } check(k > 20 && k < 60 && vm_f32(pad + P_GAS) == 0 && vm_f32(pad + P_TURBO) == 0, "he hangs on something: back a little", k); check(vm_read32(A(4) + A_TARGET) == t, "still to his place");
          run(2); wf(pad + P_BACK, 0); tm_bots_thought(A(4)); check(vm_f32(pad + P_BACK) == 0, "not for long"); run(3); check(vm_read32(A(4) + A_TARGET) != t, "it did not help: another place");
          for (k = 0; k < 40; k++) { const P3 p = at(V(4)); put(4, (float)p.x + 10, (float)p.y); run(.1); wf(pad + P_BACK, 0); tm_bots_thought(A(4)); } check(vm_f32(pad + P_BACK) == 0, "he drives: nothing of the kind"); }
    /* A CHALLENGE and the story are the title's own: not one byte of the game is written there, whatever the room before has left behind (SEEN 12-30: the player left the ring while a bot backed up on his way in, and that bot's gas was taken in every picture of the next CHALLENGE) */
    for (int after_ = 0; after_ < 4; after_++) {
        static const char* const NAME[4] = { "a CHALLENGE after the ring", "a CHALLENGE after the ring, at once and at the same address", "the story after the ring", "the special level after the ring" };
        match(NAME[after_], 0, 6, 1, 0, true); const auto pad = [](int i) { return 0x01E60000u + 0x100u * (uint32_t)i; }; for (int i = 0; i < 6; i++) { put(i, 100.f + 80 * i, 300); w32(A(i) + A_PAD, pad(i)); wf(pad(i) + P_BACK, 0); } run(1); s_zone = 1; put(5, 3100, 300) /* one is inside */; int k = 0; for (; k < 600 && !(vm_f32(pad(4) + P_BACK) > 0); k++) think(); check(k < 600, "a bot backs up when the player leaves", k);
        s_cage = false; if (after_ != 1) w32(LEVEL, vm_read32(LEVEL) + 0x80); if (after_ < 2) w32(CLIENT, 0); else if (after_ == 2) vm_write8(MODE, 7); else w32(SPECIAL_LEVEL, 8); for (int i = 1; i < 6; i++) { w32(A(i) + A_DOES, i < 3 ? ATTACKS : GATHERS); wf(pad(i) + P_GAS, 1); wf(pad(i) + P_TURBO, 1); wf(pad(i) + P_BACK, 0); } wf(BOSS + B_CLOCK, 9);
        static std::vector<uint8_t> low, high; low.assign(vm_base + 0x10000u, vm_base + 0x02000000u); high.assign(vm_base + 0x7F400000u, vm_base + 0x7F800000u); int changed = 0; for (k = 0; k < 300; k++) { think(); for (int i = 1; i < 6; i++) changed += vm_f32(pad(i) + P_GAS) != 1 || vm_f32(pad(i) + P_TURBO) != 1 || vm_f32(pad(i) + P_BACK) != 0; if (changed) break; }
        check(!changed, "his gas is his", changed, k); check(!memcmp(low.data(), vm_base + 0x10000u, low.size()) && !memcmp(high.data(), vm_base + 0x7F400000u, high.size()), "not one byte of the game is ours"); for (int i = 1; i < 6; i++) check(tm_bots_drives_in(A(i)), "nor whether he drives in", i); w32(SPECIAL_LEVEL, 0); }
    match("a room again: the ring", 0, 6, 1, 0, true); for (int i = 0; i < 6; i++) put(i, 100.f + 80 * i, 300); run(1); check(attack() == 2, "as before", attack()); s_zone = 1; think(); think(); think(); for (int i = 1; i < 6; i++) check(D(i) == DRIVES_IN && tm_bots_drives_in(A(i)), "and they drive in", i, D(i));
    printf("%s  director_test: %d points, %d wrong\n", bad ? "WRONG" : "ALL RIGHT", points, bad); return bad ? 1 : 0;
}
