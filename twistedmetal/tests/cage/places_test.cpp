// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ELECTRIC CAGE, the places without the game: src/tm_cage_places.cpp itself on a made-up memory with the disc's own driving points. The title's functions are stand-ins that do what the decompiled ones do with the table: make the three lists (0053F1D0), turn a number
 * into a point (005429BC), set a car down (00066E68). A match of 18 cars, ten rings, hundreds of deaths, one who comes late, one who does not hear of the ring until later.      places_test.exe <folder with times.pts and park.pts> */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <random>
#include <string>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#define POINTS WINDOWS_POINTS
#include <windows.h>
#undef POINTS
#undef NEAR
#undef near
#undef FAR
#undef far
#include "ppu_recomp.h"
[[noreturn]] static void stray(const char* what, uint64_t a) { printf("BAD  %s at %llX\n", what, (unsigned long long)a); exit(2); }
extern "C" {
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = 0x7F800000u, ppu_hle_inject_base = 0xD0000000u; uint32_t g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
uint8_t  (vm_read8)(uint64_t a)  { stray("read", a); }  uint16_t (vm_read16)(uint64_t a) { stray("read", a); }  uint32_t (vm_read32)(uint64_t a) { stray("read", a); }  uint64_t (vm_read64)(uint64_t a) { stray("read", a); }
void (vm_write8)(uint64_t a, uint8_t)   { stray("write", a); }  void (vm_write16)(uint64_t a, uint16_t) { stray("write", a); }  void (vm_write32)(uint64_t a, uint32_t) { stray("write", a); }  void (vm_write64)(uint64_t a, uint64_t) { stray("write", a); }
uint64_t ppu_timebase_now(void) { return 1; }
}
#include "../../src/tm_cage_places.cpp"
#include "../../src/tm_gamefile.h"
extern const tm_gameface* const g_tm_gameface = nullptr;
static int bad, points, s_zone = 0, s_level = 4; static bool s_on = true; static ppu_context cpu; static std::string round_; static std::mt19937 rnd(5); static bool s_mine_all = true;
static const float BOX4[10][4] = { {-137,292,940,2317},{-95,889,-901,172},{-167,461,1504,2334},{-2600,-1584,1668,3032},{-386,704,-1985,-803},{-2600,-1584,-2857,-1245},{-596,128,-840,5},{-96,335,956,2268},{-1393,-1065,-195,629},{-591,-365,-2078,-707} },
                   BOX7[8][4] = { {730,1760,-1035,-106},{-1380,-460,390,1310},{525,1050,-50,1180},{-680,285,-900,-550},{-905,560,-2774,-2120},{-983,-535,-650,400},{-400,755,648,1127},{-585,800,2318,3085} };      /* 00F40F70, 00F41010 */
bool tm_cage_on() { return s_on; } bool tm_watches(uint32_t p) { return p == 18; }
int tm_cage_zone(float box[4], float* left) { if (left) *left = 30; if (s_zone < 0) { if (box) memset(box, 0, 16); return -1; } if (box) memcpy(box, s_level == 4 ? BOX4[s_zone] : BOX7[s_zone], 16); return s_zone; }
static std::map<uint32_t, tm_ppu_fn> table; static int s_set, s_brains;
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { return table.count(a) ? table[a] : nullptr; }
extern "C" void ppu_register_function(uint64_t a, void (*f)(ppu_context*)) { table[(uint32_t)a] = (tm_ppu_fn)f; }
static void point(bool ok, const char* what, double got = 0) { points++; if (!ok && bad++ < 30) printf("BAD  %s: %s (%.2f)\n", round_.c_str(), what, got); }

static constexpr uint32_t MEMORY = 0x02000000u, STACK = 0x01F00000u, VT = 0x01E00000u, OPD = 0x01E01000u, FAR_AT = 0x7F400000u; static uint32_t V(uint32_t i) { return 0x01C00000u + i * 0x10000u; } static uint32_t N(uint32_t i) { return 0x01D80000u + i * 0x100u; }
static void lists_made(void* p) { ppu_context* const c = (ppu_context*)p; const uint32_t o = (uint32_t)c->gpr[3]; int n[3] = {}; for (uint32_t i = 0; i < vm_read32(o + T_COUNT); i++) { const uint32_t q = at(i); vm_write16(q + 0x10, (uint16_t)i); const int k = vm_read8(q + 0x12) - 1; if (k >= 0 && k < 3 && n[k] < (int)HOLDS[k]) vm_write32(o + LIST[k] + 4 * n[k]++, i); } for (int k = 0; k < 3; k++) vm_write32(o + COUNT[k], (uint32_t)n[k]); }
void func_005460B0_lifted(ppu_context*) { point(false, "the title's own choice was asked"); } void func_005462B0_lifted(ppu_context* c) { const uint32_t i = (uint32_t)c->gpr[4]; c->gpr[3] = (i + 0x4Bu) % vm_read32(POINTS + (vm_read32(driver_of(i) + C_WHO) & 2u ? COUNT[1] : COUNT[0])); }
static void set_down(void* p) { ppu_context* const c = (ppu_context*)p; const uint32_t v = (uint32_t)c->gpr[3], q = (uint32_t)c->gpr[4], n = vm_read32(v + V_NODE); s_set++; for (uint32_t k = 0; k < 12; k += 4) vm_write32(n + N_AT + k, vm_read32(q + k)); vm_write32(v + V_ON_MAP, 0x40000000u); wf(v + V_HEALTH, 100); point(vm_read16(q + 0x20) < vm_read32(POINTS + T_COUNT) && vm_read8(q + 0x1F) >= 1, "a place without a way: the car would look anywhere"); }
static void brain(void* p) { s_brains++; ppu_context* const c = (ppu_context*)p; table[SET_CAR](c); } static void nothing(void*) {} static void yes(void* p) { ((ppu_context*)p)->gpr[3] = s_mine_all; }
static uint32_t to_point(uint32_t i) { const uint32_t n = vm_read32(player(i) + NUMBER_OF); return at(vm_read32(POINTS + LIST[vm_read32(driver_of(i) + C_WHO) & 2u ? 1 : 0] + 4 * n)); }      /* 005429BC */
static uint32_t call(uint32_t f, uint32_t a, uint32_t b = 0, uint32_t c = 0) { cpu.gpr[3] = a; cpu.gpr[4] = b; cpu.gpr[5] = c; if (f == 0x005460B0u) func_005460B0(&cpu); else if (f == 0x005462B0u) func_005462B0(&cpu); else table[f](&cpu); return (uint32_t)cpu.gpr[3]; }
static float X(uint32_t i) { return vm_f32(N(i) + N_AT); } static float Y(uint32_t i) { return vm_f32(N(i) + N_AT + 4); } static float Z(uint32_t i) { return vm_f32(N(i) + N_AT + 8); }
static float nearest(uint32_t i) { float d = 1e9f; for (uint32_t k = 0; k < 18; k++) if (k != i && on_map(k)) d = std::fmin(d, std::sqrt((X(i) - X(k)) * (X(i) - X(k)) + (Y(i) - Y(k)) * (Y(i) - Y(k)) + (Z(i) - Z(k)) * (Z(i) - Z(k)))); return d; }
static void inside(uint32_t i, const char* what) { float b[4]; if (tm_cage_zone(b, nullptr) < 0) return; const bool in = X(i) > b[0] + 25 && X(i) < b[1] - 25 && Y(i) > b[2] + 25 && Y(i) < b[3] - 25; point(in, what, X(i)); }
static void down(uint32_t i, const char* what) { call(SET_CAR, V(i), to_point(i)); inside(i, what); const float d = nearest(i); point(d > 25, "set down in another car", d); }
static void die(uint32_t i) { vm_write32(V(i) + V_ON_MAP, 0); wf(V(i) + V_HEALTH, 0); }
static void choose_one(uint32_t i, uint32_t now) { vm_write32(player(i) + NUMBER_OF, call(0x005460B0u, POINTS, i, vm_read32(player(i) + NUMBER_OF))); vm_write32(player(i) + STAMP_OF, now); }

int main(int argc, char** argv)
{
    vm_base = (uint8_t*)VirtualAlloc(nullptr, 0x80000000ull, MEM_RESERVE, PAGE_READWRITE); VirtualAlloc(vm_base, MEMORY, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(vm_base + FAR_AT, 0x400000u, MEM_COMMIT, PAGE_READWRITE); cpu.gpr[1] = STACK;
    table[LOADED] = lists_made; table[SET_CAR] = set_down; table[SET_FLYER] = set_down; table[0x000678F0u] = brain; table[0x0025773Cu] = yes; table[0x00994C7Cu] = nothing; tm_cage_places_hook();
    for (int level : { 4, 7 }) for (int late = 0; late < 2; late++) {
        s_level = level; s_on = true; s_zone = late ? -1 : 0; char name[300]; snprintf(name, sizeof name, "%s/%s.pts", argc > 1 ? argv[1] : ".", level == 4 ? "times" : "park"); FILE* const f = fopen(name, "rb"); if (!f) { printf("no %s\n", name); return 2; } const uint32_t T = POINTS + 0x1F80u;
        memset(vm_base + POINTS, 0, 0x25000); uint32_t n = (uint32_t)fread(vm_base + T, 64, 1536, f); fclose(f); for (uint32_t i = 0; i < n; i++) if (vm_read16(T + 64 * i + 0x10) == 0xFFFF) { n = i; break; }      /* the title counts up to the end mark (0016F478) .. */
        for (uint32_t i = 0; i < n; i++) { vm_write8(T + 64 * i + 0x1E, 0); for (uint32_t k = 0; k < 5; k++) vm_write16(T + 64 * i + 0x30 + 2 * k, 0); } for (uint32_t i = 0; i < n; i++) for (uint32_t k = 0; k < vm_read8(T + 64 * i + 0x1F); k++) { const uint32_t to = T + 64 * vm_read16(T + 64 * i + 0x20 + 2 * k), h = vm_read8(to + 0x1E); if (h < 5) { vm_write8(to + 0x1E, (uint8_t)(h + 1)); vm_write16(to + 0x30 + 2 * h, (uint16_t)i); } }      /* .. and makes the lists of who leads to a point itself */
        vm_write32(POINTS + T_TABLE, T); vm_write32(POINTS + T_COUNT, n); vm_write32(CLIENT, 6); vm_write32(STATE, 9); vm_write8(MOST, 19); round_ = std::string(level == 4 ? "Metro Square" : "Thrills and Spills") + (late ? ", late" : "");
        const std::string before((const char*)vm_base + T, n * 64); call(LOADED, POINTS); point(ours() && vm_read32(POINTS + T_COUNT) == s_map->own + s_map->points, "the table is not ours"); if (!s_map) return 1;
        for (uint32_t i = 0; i < n; i++) for (uint32_t k = 0; k < 64; k++) if (k < 0x20 || k >= 0x3A) point(vm_read8(T + i * 64 + k) == (uint8_t)before[i * 64 + k] || k == 0x10 || k == 0x11, "a point of the title was changed beyond its ways", i);      /* only the names of the neighbours change */
        for (uint32_t i = n; i < vm_read32(POINTS + T_COUNT); i++) for (uint32_t k = 0; k < 2; k++) { const uint32_t to = vm_read16(at(i) + 0x20 + 2 * k); int back = 0; for (uint32_t j = 0; j < vm_read8(at(to) + 0x1Eu); j++) back += vm_read16(at(to) + 0x30 + 2 * j) == i; for (uint32_t j = 0; j < vm_read8(at(to) + 0x1Fu); j++) back += vm_read16(at(to) + 0x20 + 2 * j) == i; point(back == 2, "a way of ours goes one way only", i); }
        uint32_t now = 100000; vm_write32(NET_CLOCK, now); for (uint32_t i = 0; i < 18; i++) { vm_write32(driver_of(i) + C_WHO, i < 2 ? 0x11 : i < 5 ? 1 : 2); vm_write8(player(i) + P_VEHICLE, (uint8_t)i); vm_write32(VEHICLES + 4 * i, V(i)); vm_write32(V(i), VT); vm_write32(V(i) + V_NODE, N(i)); vm_write32(V(i) + V_LOADED, 4); vm_write8(V(i) + V_KIND, 1); vm_write8(V(i) + V_ASKS, 1); vm_write8(OWNER + i, i < 5 ? 0 : 0xFF); vm_write32(player(i) + STAMP_OF, 0); die(i); }
        vm_write32(NUMBER, 0); vm_write32(VT + 0x164, OPD); vm_write32(OPD, 0x00994C7Cu); vm_write32(VT + 0x1A4, OPD + 8); vm_write32(OPD + 8, SET_CAR);
        uint32_t used = 0; for (uint32_t i = 0; i < 18; i++) { const uint32_t k = call(0x005462B0u, POINTS, i); vm_write32(player(i) + NUMBER_OF, k); point(k < 18 && !(used >> k & 1u), "two begin with one number", k); used |= 1u << k; } for (uint32_t i = 0; i < 18; i++) down(i, "begins outside");
        if (late) { s_zone = 3; const int was = s_set; tm_cage_places_tick(&cpu); point(s_set - was == 5, "who came late was not put inside, or somebody else was", s_set - was); for (uint32_t i = 0; i < 5; i++) { inside(i, "came late, still outside"); const float d = nearest(i); point(d > 25, "came late into another car", d); } for (uint32_t i = 5; i < 18; i++) { die(i); choose_one(i, now); down(i, "a bot comes back outside"); } }
        int deaths = 0; for (int ring = 0; ring < 30; ring++) { s_zone = (s_zone + 1 + (int)(rnd() % 3)) % (int)s_map->areas; if (ring % 2) tm_cage_places_tick(&cpu);      /* every second time a car is set down before this picture's tick */
            round_ = "ring " + std::to_string(ring) + " area " + std::to_string(s_zone) + " level " + std::to_string(level); for (int wave = 0; wave < 3; wave++) { now += 6000; vm_write32(NET_CLOCK, now);
                uint32_t who[5]; const int many = 1 + (int)(rnd() % 5); for (int k = 0; k < many; k++) { bool new_; do { who[k] = rnd() % 18; new_ = true; for (int j = 0; j < k; j++) new_ &= who[j] != who[k]; } while (!new_); die(who[k]); }
                for (int k = 0; k < many; k++) { vm_write32(NET_CLOCK, now + (uint32_t)k); choose_one(who[k], now + (uint32_t)k); deaths++; } if (wave == 1 && many > 1) { s_zone = (s_zone + 1) % (int)s_map->areas; }      /* the ring moves between the number and the car */
                for (uint32_t i = 0; i < 18; i++) if (on_map(i) && rnd() % 3 == 0) { const uint32_t q = at(s_map->place[s_zone][rnd() % 18]); bool free_ = true; for (uint32_t k = 0; k < 18; k++) if (k != i && on_map(k) && std::hypot(X(k) - vm_f32(q), Y(k) - vm_f32(q + 4)) < 30) free_ = false; if (free_) for (uint32_t k = 0; k < 12; k += 4) vm_write32(N(i) + N_AT + k, vm_read32(q + k)); }      /* others drive onto places */
                vm_write32(NET_CLOCK, now + 500); for (int k = 0; k < many; k++) down(who[k], "comes back outside"); }
            const uint32_t b = 5 + rnd() % 13; wf(N(b) + N_AT, 5000); const int was = s_brains; point(tm_cage_places_put(&cpu, b) && s_brains == was + 1, "a bot was not put back"); inside(b, "a bot put back is outside"); }
        for (uint32_t i = 0; i < 18; i++) point(!vm_read8(V(i) + V_ASKS), "the title would still look for a place itself", i); for (uint32_t i = 0; i < vm_read32(POINTS + T_COUNT); i++) if (i >= n) point(!(vm_read16(at(i) + MARKS) & 2u), "a mark is left", i);
        printf("%-28s %u + %u points, %d deaths, %d times a car was set down\n", level == 4 ? "Metro Square" : "Thrills and Spills", n, s_map->points, deaths, s_set);
        s_on = false; call(0x005462B0u, POINTS, 0); point(!s_map && vm_read32(POINTS + COUNT[0]) != 18, "no cage: the title's lists are not back"); }
    s_on = true; vm_write32(POINTS + T_COUNT, 300); call(LOADED, POINTS); point(!s_map && vm_read32(POINTS + T_COUNT) == 300, "a strange map was touched");
    printf(bad ? "\n%d of %d WRONG\n" : "\nALL RIGHT, %d questions\n", bad ? bad : points, points); return bad != 0;
}
