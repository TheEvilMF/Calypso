// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ELECTRIC CAGE without the game: whom each computer driver is after. src/tm_watch_bots.cpp itself (tm_watch_bots_cage) on a made-up memory, 0x004F25D8 as the title has it. tests\cage\bench.bat runs it. */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "ppu_recomp.h"
[[noreturn]] static void stray(const char* what, uint64_t a) { printf("BAD  %s at %llX\n", what, (unsigned long long)a); exit(2); }
extern "C" {
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = 0x7F800000u, ppu_hle_inject_base = 0xD0000000u; uint32_t g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
uint8_t  (vm_read8)(uint64_t a)  { stray("read", a); }  uint16_t (vm_read16)(uint64_t a) { stray("read", a); }  uint32_t (vm_read32)(uint64_t a) { stray("read", a); }  uint64_t (vm_read64)(uint64_t a) { stray("read", a); }
void (vm_write8)(uint64_t a, uint8_t)   { stray("write", a); }  void (vm_write16)(uint64_t a, uint16_t) { stray("write", a); }  void (vm_write32)(uint64_t a, uint32_t) { stray("write", a); }  void (vm_write64)(uint64_t a, uint64_t) { stray("write", a); }
uint64_t ppu_timebase_now(void) { return 1; }
}
#include "../../src/tm_watch_bots.cpp"
static uint32_t s_watch; bool tm_watches(uint32_t p) { return s_watch >> p & 1u; } int tm_watch_alone(void) { return -1; }
static ppu_context cpu; static int bad, points, s_set; static const char* s_case = "";
static void w32(uint32_t a, uint32_t v) { vm_write32(a, v); } static void wf(uint32_t a, float f) { uint32_t u; memcpy(&u, &f, 4); vm_write32(a, u); }
static uint32_t V(uint32_t i) { return 0x01C00000u + i * 0x8000u; } static uint32_t A(uint32_t i) { return 0x01D00000u + i * 0x9000u; }
static void point(bool ok, const char* what, int a = 0, int b = 0) { points++; if (!ok) { bad++; printf("BAD  %s: %s (%d, %d)\n", s_case, what, a, b); } }
static void set_prey(void* p) { ppu_context* const c = (ppu_context*)p; const uint32_t ai = (uint32_t)c->gpr[3], v = (uint32_t)c->gpr[4]; s_set++; const bool no = !v || vm_read8(v + V_NUMBER) >= TM_DRIVERS; vm_write8(ai + AI_PREY, no ? 255 : vm_read8(v + V_NUMBER)); w32(ai + 0x7C60, no ? 0 : v); }
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { if (a == SET_PREY) return (tm_ppu_fn)set_prey; printf("BAD  nobody at %08X\n", a); bad++; return nullptr; }
extern "C" void ppu_register_function(uint64_t, void (*)(ppu_context*)) {}
extern "C" const char* tm_test_env_stub(const char*) { return nullptr; }

/* people: a bit for each place with a person, everybody else is the computer. A new level, everybody on the map, on a line 100 ft apart */
static void match(const char* name, int most, uint32_t people, uint32_t watch)
{
    static uint32_t level = 0x01E00000u; s_case = name; s_watch = watch; level += 0x100; w32(LEVEL, level); vm_write8(MOST, (uint8_t)(most + 1)); vm_write8(MODE, 0); const double dt = 1 / 60.0; uint64_t u; memcpy(&u, &dt, 8); vm_write64(STEP, u);
    for (uint32_t i = 0; i < PLACES; i++) { const uint32_t v = V(i), n = v + 0x7000; w32(VEHICLES + 4 * i, v); w32(v + V_NODE, n); wf(n + 0x40, 100.0f * i); wf(n + 0x44, 0); wf(n + 0x48, 0); vm_write8(v + V_NUMBER, (uint8_t)i); w32(v + V_LOADED, 4); w32(v + V_ON_MAP, 0x40000000u);
        vm_write8(player(i) + P_VEHICLE, (uint8_t)i); w32(driver_of(i) + C_WHO, people >> i & 1u ? 1 : 2); w32(A(i), v); w32(A(i) + AI_DOES, 7); vm_write8(A(i) + AI_PREY, 0); }
}
static void run(double s, int most, uint32_t people) { for (int k = 0; k < (int)(s * 60); k++) for (int i = 0; i < most; i++) if (!(people >> i & 1u)) { cpu.gpr[1] = 0x01F00000u; tm_watch_bots_cage(&cpu, A(i)); points++; if ((uint32_t)cpu.gpr[1] != 0x01F00000u) bad++; } }
static int prey_of(int i) { return vm_read8(A(i) + AI_PREY); }
static int after(int who, int most, uint32_t people) { int n = 0; for (int i = 0; i < most; i++) if (!(people >> i & 1u)) n += prey_of(i) == who; return n; }

int main()
{
    vm_base = (uint8_t*)VirtualAlloc(nullptr, 0x80000000ull, MEM_RESERVE, PAGE_NOACCESS); if (!vm_base) return 3;
    VirtualAlloc(vm_base, 0x02000000u, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(vm_base + 0x7F400000u, 0x400000u, MEM_COMMIT, PAGE_READWRITE);
    match("one person at place 0, 17 bots", 18, 1, 0); run(20, 18, 1); point(after(0, 18, 1) == 17, "all are after him, as in the title", after(0, 18, 1));
    match("the host only watches, one person at place 1", 15, 3, 1); run(20, 15, 3); point(after(1, 15, 3) == 13, "all are after the one who drives", after(1, 15, 3), prey_of(5));
    match("place 0 is empty of people, persons at 4 and 9", 15, 0x210, 0); run(20, 15, 0x210); { const int a = after(4, 15, 0x210), b = after(9, 15, 0x210); point(a + b == 13, "everybody is after a person", a, b); point(a >= 4 && b >= 4, "both have hunters", a, b); }
    match("four people", 18, 0xF, 0); run(30, 18, 0xF); { int least = 99, all = 0; for (int i = 0; i < 4; i++) { const int n = after(i, 18, 0xF); least = n < least ? n : least; all += n; } point(all == 14, "everybody is after a person", all); point(least >= 2, "nobody is forgotten", least); }
    match("persons at 0 and 17", 18, 0x20001, 0); run(20, 18, 0x20001); { const int a = after(0, 18, 0x20001), b = after(17, 18, 0x20001); point(a + b == 16 && a >= 5 && b >= 5, "place 17 is prey like every other", a, b); }
    match("he dies and comes back", 15, 3, 0); run(20, 15, 3); w32(V(1) + V_ON_MAP, 0); run(1, 15, 3); point(after(0, 15, 3) == 13, "while he is in pieces all are after the other one", after(0, 15, 3)); w32(V(1) + V_ON_MAP, 0x40000000u); run(20, 15, 3); point(after(1, 15, 3) >= 3, "later some are after him again", after(1, 15, 3));
    match("everybody who drives is in pieces", 15, 3, 0); run(5, 15, 3); w32(V(0) + V_ON_MAP, 0); w32(V(1) + V_ON_MAP, 0); run(2, 15, 3); { bool ok = true; for (int i = 2; i < 15; i++) ok &= prey_of(i) == 0 || prey_of(i) == 1; point(ok, "they stay as they were, no bot is after a bot"); }
    match("only bots, somebody watches", 15, 1, 1); run(20, 15, 1); { bool ok = true; int most = 0; for (int i = 1; i < 15; i++) { ok &= prey_of(i) != 255 && prey_of(i) != i && prey_of(i) != 0; const int n = after(prey_of(i), 15, 1); most = n > most ? n : most; } point(ok, "each has another bot"); point(most <= 4, "not all the same one", most); }
    match("another state than 7", 15, 1, 0); w32(A(3) + AI_DOES, 13); vm_write8(A(3) + AI_PREY, 77); run(5, 15, 1); point(prey_of(3) == 77, "is left alone", prey_of(3));
    match("nothing changes", 15, 1, 0); run(5, 15, 1); s_set = 0; run(20, 15, 1); point(s_set == 0, "the title's function is not called for nothing", s_set);
    printf("%s  prey_test: %d points, %d wrong\n", bad ? "WRONG" : "ALL RIGHT", points, bad); return bad ? 1 : 0;
}
