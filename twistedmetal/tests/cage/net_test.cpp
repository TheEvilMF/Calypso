// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ELECTRIC CAGE on three PCs without the game: src/tm_cage.cpp three times, each with a memory of its own, their packets through a line with delay and loss. a hosts, b guest from the start, c comes after three minutes; then a leaves and b is
 * the host. tests\cage\bench.bat runs it last. */
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <atomic>
#include <algorithm>
#include <string>
#include <vector>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "ppu_recomp.h"
static int64_t g_time = 5000000; static int64_t tm_cage_test_clock() { return g_time / 1000; }
#define TM_CAGE_TEST_CLOCK tm_cage_test_clock
[[noreturn]] static void stray(const char* what, uint64_t a) { printf("BAD  %s at %llX\n", what, (unsigned long long)a); exit(2); }
extern "C" {
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = 0x7F800000u, ppu_hle_inject_base = 0xD0000000u; uint32_t g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
uint8_t  (vm_read8)(uint64_t a)  { stray("read", a); }  uint16_t (vm_read16)(uint64_t a) { stray("read", a); }  uint32_t (vm_read32)(uint64_t a) { stray("read", a); }  uint64_t (vm_read64)(uint64_t a) { stray("read", a); }
void (vm_write8)(uint64_t a, uint8_t)   { stray("write", a); }  void (vm_write16)(uint64_t a, uint16_t) { stray("write", a); }  void (vm_write32)(uint64_t a, uint32_t) { stray("write", a); }  void (vm_write64)(uint64_t a, uint64_t) { stray("write", a); }
uint64_t ppu_timebase_now(void) { return 1; } void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
}
#include "../../../ps3recomp/libs/network/np_vlan.h"
#include "../../src/tm_cage.h"
#include "../../src/tm_cage_places.h"
#include "../../src/tm_cage_clock.h"
#include "../../src/tm_guest.h"
#include "../../src/tm_online.h"
#include "../../src/tm_pointer.h"
#include "../../src/tm_test_env.h"
#include "../../src/tm_watch.h"
#include "../../src/tm_watch_in.h"
extern const tm_gameface* const g_tm_gameface = nullptr;
namespace A {
#include "../../src/tm_cage.cpp"
}
namespace B {
#include "../../src/tm_cage.cpp"
}
namespace C {
#include "../../src/tm_cage.cpp"
}
using namespace tm_watch_in;
static constexpr uint32_t MEMORY = 0x02000000u, STACK = 0x01F00000u, FAR_AT = 0x7F400000u, FAR_SIZE = 0x400000u, LEVEL_AT = 0x01E00000u;
struct Packet { int64_t at; int from, to; std::vector<uint8_t> data; };
struct Pc { uint8_t* memory; std::map<uint32_t, tm_ppu_fn> table; np_vlan_side_fn hear; int rate; int64_t next; bool in; double lost = 0; int moved = 0, back = 0, last = -1; std::vector<std::pair<int64_t, int>> steps; } pc[3];
static int me, s_host, bad, points; static std::vector<Packet> line; static ppu_context cpu; static bool s_dead_line; static uint32_t s_seed = 12345; static uint32_t dice() { return s_seed = s_seed * 1664525u + 1013904223u, s_seed >> 8; }
static void on(int i) { me = i; vm_base = pc[i].memory; }
static void wf(uint32_t a, float f) { union { float f; uint32_t u; } x; x.f = f; vm_write32(a, x.u); } static void w32(uint32_t a, uint32_t v) { vm_write32(a, v); }
static void point(bool ok, const char* what, double got = 0) { points++; if (!ok) { bad++; printf("BAD  %s (%.3f)\n", what, got); } }
bool tm_net_own(void) { return me == s_host; } bool tm_net_host(uint8_t ip[4]) { const uint8_t h[4] = { 10, 77, 0, (uint8_t)(s_host + 1) }; memcpy(ip, h, 4); return true; }
bool tm_match_menu(void) { return false; } bool tm_watching(void) { return false; } bool tm_watch_view(void) { return false; } bool tm_watches(uint32_t) { return false; } namespace tm_watch_in { int followed() { return -1; } int way() { return 0; } int my_place() { return me; } }
bool tm_cage_map(uint32_t l) { return l == 4 || l == 7; } bool tm_cage_seen(float, float, float) { return false; } void tm_cage_places_hook() {} void tm_cage_places_tick(ppu_context*) {} bool tm_cage_places_put(ppu_context*, uint32_t) { return true; }
extern "C" { int np_vlan_side(const uint8_t* ip, const void* d, uint32_t n) { if (s_dead_line || dice() % 100 < 2) return 1; line.push_back({ g_time + 60000 + (int64_t)(dice() % 30000), me, ip[3] - 1, std::vector<uint8_t>((const uint8_t*)d, (const uint8_t*)d + n) }); return 1; } void np_vlan_side_to(uint8_t, np_vlan_side_fn f) { pc[me].hear = f; }
int np_vlan_quality(const uint8_t*, np_vlan_quality_t* q) { q->rtt_ms = 150; return 1; } }
static void nothing(void*) {} static void level(void*) { w32(LEVEL, LEVEL_AT); w32(LEVEL_AT + 0x1D20, 100); w32(0x01609104, LEVEL_AT); vm_write8(LEVEL_AT + 0x231C, vm_read32(STATE) == 9); }
static void picture0(void*) { if (me == 0) A::tm_cage_updated(); else if (me == 1) B::tm_cage_updated(); else C::tm_cage_updated(); if (vm_read8(0x016519EC) & 8) point(false, "the bit in the gap"); }
static void loss(void* p) { ppu_context* const c = (ppu_context*)p; const uint32_t v = (uint32_t)c->gpr[3]; pc[me].lost += c->fpr[1]; point((int)c->gpr[7] == me, "each PC only its own people", (double)c->gpr[7]); wf(v + V_HEALTH, vm_f32(v + V_HEALTH) - (float)c->fpr[1]); } static void voice(void* p) { if ((uint32_t)((ppu_context*)p)->gpr[4] == 0x153) pc[me].moved++; }
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { const auto i = pc[me].table.find(a); return i == pc[me].table.end() ? nothing : i->second; }
extern "C" void ppu_register_function(uint64_t a, void (*fn)(ppu_context*)) { pc[me].table[(uint32_t)a] = (tm_ppu_fn)fn; }
static void call(uint32_t at, uint32_t a = 0, uint32_t b = 0) { cpu.gpr[1] = STACK; cpu.gpr[3] = a; cpu.gpr[4] = b; ppu_lookup_function(at)(&cpu); }
static bool s_out[3]; static int zone(int i, float* left = nullptr, float* box = nullptr) { on(i); return i == 0 ? A::tm_cage_zone(box, left) : i == 1 ? B::tm_cage_zone(box, left) : C::tm_cage_zone(box, left); }
static int step(int i) { return i == 0 ? A::s_clock.step : i == 1 ? B::s_clock.step : C::s_clock.step; }
static void put(int i, float x, float y) { const int was = me; on(i); wf(0x01C07040u + 0x8000u * i, x); wf(0x01C07044u + 0x8000u * i, y); on(was); }
static void picture(int i)
{
    float b[4]; if (s_out[i]) put(i, 9000, 9000); else if (zone(i, nullptr, b) >= 0) put(i, (b[0] + b[1]) / 2, (b[2] + b[3]) / 2);
    on(i); if (i == 0) A::tm_cage_frame(&cpu); else if (i == 1) B::tm_cage_frame(&cpu); else C::tm_cage_frame(&cpu);
    if (vm_read32(LEVEL)) { call(0x002C5EF0, LEVEL_AT); call(0x0010E840, 0, 0); const int s = step(i); if (s < pc[i].last) pc[i].back++; if (s != pc[i].last) pc[i].steps.push_back({ g_time, s }); pc[i].last = s; }
}
static void run(double seconds) { for (const int64_t end = g_time + (int64_t)(seconds * 1e6); g_time < end; g_time += 1000) { for (size_t k = 0; k < line.size();) if (line[k].at <= g_time) { const Packet p = line[k]; line.erase(line.begin() + (ptrdiff_t)k); if (pc[p.to].in && pc[p.to].hear) { const uint8_t ip[4] = { 10, 77, 0, (uint8_t)(p.from + 1) }; on(p.to); pc[p.to].hear(ip, p.data.data(), (uint32_t)p.data.size()); } } else k++;
    for (int i = 0; i < 3; i++) if (pc[i].in && g_time >= pc[i].next) { pc[i].next = g_time + 1000000 / pc[i].rate; picture(i); } } }
static void table_of(int people) { for (int i = 0; i < 3; i++) { on(i); w32(0x0156CF30, (uint32_t)i); for (uint32_t c = 0; c < TM_PLACES; c++) w32(CLIENTS + c * 0xE8, ~0u); for (int c = 0; c < 3; c++) if (people >> c & 1) { w32(CLIENTS + c * 0xE8, (uint32_t)c); snprintf((char*)vm_base + CLIENTS + c * 0xE8 + 0x10, 16, "10.77.0.%d", c + 1); } } }
static void prepare(int i, uint32_t map, uint32_t number)
{
    on(i); static const short T[8][4] = { { 730, 1760, -1035, -106 }, { -1380, -460, 390, 1310 }, { 525, 1050, -50, 1180 }, { -680, 285, -900, -550 }, { -905, 560, -2774, -2120 }, { -983, -535, -650, 400 }, { -400, 755, 648, 1127 }, { -585, 800, 2318, 3085 } };
    for (int a = 0; a < 8; a++) for (int k = 0; k < 4; k++) { wf(0x00F41010 + 16 * a + 4 * k, T[a][k]); wf(0x00F40F70 + 16 * a + 4 * k, T[a][k]); } w32(CLIENT, 6); w32(STATE, 5); vm_write8(MODE, 0); vm_write8(0x016519D7, (uint8_t)map); w32(0x0121B620, map); w32(0x01651A1C, number); vm_write8(0x016519EC, 0x8B); w32(0x00F37F54, ~0u); vm_write8(0x00F3C4CA, 1);
    for (int p = 0; p < 3; p++) { const uint32_t P = player(p), C = driver_of(p), V = 0x01C00000u + 0x8000u * p; w32(P + P_CAR, C); vm_write8(P + P_VEHICLE, (uint8_t)p); w32(P + P_STATE, 12); w32(C + C_WHO, p == i ? 0x11 : 0x21); w32(C + 0x951C, (uint32_t)p); w32(0x012BB0F0 + 4 * p, V); w32(V + V_NODE, V + 0x7000); w32(V + V_LOADED, 4); w32(V + 0x4CE0, 0x40000000u); vm_write8(V + 0x94, 1); wf(V + V_HEALTH, 5000); wf(V + V_MOST, 5000); } w32(ME, player(i)); vm_write8(player(i) + 0x174, 0);
}
static void load(int i) { on(i); call(0x002C766C, LEVEL_AT); call(0x002C7FC8, LEVEL_AT); } static void fight(int i) { on(i); w32(STATE, 9); if (vm_read32(LEVEL)) vm_write8(LEVEL_AT + 0x231C, 1); }
static bool same(double seconds, const char* what) { double worst = 0; bool ok = true; for (int64_t end = g_time + (int64_t)(seconds * 1e6); g_time < end;) { run(0.5); float l[3] = {}; int z[3]; for (int i = 0; i < 3; i++) z[i] = pc[i].in ? zone(i, &l[i]) : -2; for (int i = 0; i < 3; i++) for (int k = i + 1; k < 3; k++) if (pc[i].in && pc[k].in) { if (z[i] == z[k]) worst = std::max(worst, (double)fabs(l[i] - l[k])); else if (std::min(l[i], l[k]) > .4 && std::max(l[i], l[k]) < 29) ok = false; } } printf("   %s: apart by %.0f ms at most\n", what, worst * 1000); point(ok, "all in the same area"); return ok && worst < .4; }

int main()
{
    for (Pc& p : pc) { p.memory = (uint8_t*)VirtualAlloc(nullptr, 0x7F800000u, MEM_RESERVE, PAGE_NOACCESS); VirtualAlloc(p.memory, MEMORY, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(p.memory + FAR_AT, FAR_SIZE, MEM_COMMIT, PAGE_READWRITE); } freopen("NUL", "w", stderr);
    const int rates[3] = { 60, 144, 240 };
    for (uint32_t map : { 4u, 7u }) {
        line.clear(); s_host = 0; for (int i = 0; i < 3; i++) { Pc& p = pc[i]; memset(p.memory, 0, MEMORY); memset(p.memory + FAR_AT, 0, FAR_SIZE); if (map == 4u) { p.table = { { 0x002C766Cu, level }, { 0x002C7FC8u, nothing }, { 0x002C5EF0u, picture0 }, { 0x0010E840u, nothing }, { 0x001BADD8u, loss }, { 0x00623B88u, voice } }; } p.rate = rates[i]; p.next = 0; p.in = false; p.lost = 0; p.moved = p.back = 0; p.last = -1; p.steps.clear(); prepare(i, map, 0xC0FFEE00u + map); }
        table_of(3); pc[0].in = pc[1].in = true; run(1); load(0); run(3.7); if (map == 7u) { on(1); w32(0x01651A1C, 0xBAD0BAD0u); }      /* the rules with the room's number came too late */ load(1);      /* the guest's disc is slower */ run(9); fight(0); run(0.12); fight(1); run(8);
        point(zone(0) == 0 && zone(1) == 0, "both in the first area"); point(B::s_clock.number == A::s_clock.number, "the host's number"); point(same(170, "host and guest, 170 s"), "host and guest side by side"); point(!pc[0].back && !pc[1].back, "no step back"); point(pc[0].moved == step(0) && pc[1].moved == step(1), "a move is said once", pc[1].moved);
        table_of(7); prepare(2, map, 0xC0FFEE00u + map); on(2); w32(STATE, 9); pc[2].in = true; run(1); load(2); fight(2); run(4); point(zone(2) == zone(0) && zone(2) >= 0, "the late one knows the area after 4 s", zone(2)); point(same(240, "three PCs, 240 s"), "three side by side"); point(!pc[2].back, "the late one: no step back");
        s_out[0] = s_out[1] = true; run(0.05); const double a0 = pc[0].lost, b0 = pc[1].lost; { const int s = step(1); for (int n = 0; step(1) == s && n < 1000; n++) run(0.1); } run(28.5); point(pc[0].lost - a0 < 1000 && pc[1].lost - b0 < 1000, "30 s of grace, anew with a move"); const double a1 = pc[0].lost, b1 = pc[1].lost; run(6.5); point(fabs(pc[1].lost - b1 - 5 * 12) < 8 && fabs(pc[0].lost - a1 - (pc[1].lost - b1)) < 3, "the same loss at 60 and 144 pictures", pc[1].lost - b1); point(!pc[2].lost, "who is inside loses nothing (c)", pc[2].lost);
        s_out[0] = s_out[1] = false; /* the host's machine is off; b is the host, and the room's number is drawn anew by him when he is back there only */
        const int before = step(1); pc[0].in = false; s_host = 1; table_of(6); point(same(200, "after the host has left, 200 s"), "the two that stay"); point(step(1) > before + 2 && !pc[1].back && !pc[2].back, "the ring goes on", step(1) - before);
        s_dead_line = true; point(same(120, "no word gets through, 120 s"), "nobody hears anybody: the same all the same"); s_dead_line = false;
        for (int i = 1; i < 3; i++) { on(i); w32(LEVEL, 0); w32(STATE, 2); w32(CLIENT, 3); } run(1); on(1); point(!B::s_run && !C::s_run, "over");
    }
    printf("net_test: %d points, %d bad\n%s\n", points, bad, bad ? "NOT RIGHT" : "ALL RIGHT"); return bad != 0;
}
