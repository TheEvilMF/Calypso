// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The middle wheels of Dark Tooth and Minion, and how high the rear view thinks an added car is, without the game: src/tm_newcars_loader.cpp and roof() of src/tm_look.cpp themselves on a made-up memory.   tests\five_repairs\bench.bat */
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef near
#undef far
#include "ppu_recomp.h"
[[noreturn]] static void stray(const char* what, uint64_t a) { printf("BAD  %s at %llX\n", what, (unsigned long long)a); exit(2); }
extern "C" {
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = 0x7F800000u, ppu_hle_inject_base = 0xD0000000u; uint32_t g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
uint8_t  (vm_read8)(uint64_t a)  { stray("read", a); }  uint16_t (vm_read16)(uint64_t a) { stray("read", a); }  uint32_t (vm_read32)(uint64_t a) { stray("read", a); }  uint64_t (vm_read64)(uint64_t a) { stray("read", a); }
void (vm_write8)(uint64_t a, uint8_t)   { stray("write", a); }  void (vm_write16)(uint64_t a, uint16_t) { stray("write", a); }  void (vm_write32)(uint64_t a, uint32_t) { stray("write", a); }  void (vm_write64)(uint64_t a, uint64_t) { stray("write", a); }
uint64_t ppu_timebase_now(void) { return 1; }
}
#include "../../src/tm_newcars_loader.cpp"
#include "../../src/tm_gamefile.h"
extern const tm_gameface* const g_tm_gameface = nullptr;
static ppu_context cpu; static std::map<uint32_t, tm_ppu_fn> table; static int bad, points; static TmNewCar his; static uint32_t added;
extern "C" void ppu_register_function(uint64_t a, void (*fn)(ppu_context*)) { table[(uint32_t)a] = (tm_ppu_fn)fn; }
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { const auto i = table.find(a); return i == table.end() ? nullptr : i->second; }
const TmNewCar* tm_newcar_of(uint32_t v) { return v && v == added ? &his : nullptr; }
namespace look {
#include "roof.h"      /* cut out of src/tm_look.cpp by the bench */
}
namespace names {      /* what the cut out function needs of tm_newcars_special.cpp */
enum { CRAZY8, YELLOW, TWISTER, DRAGULA, SLAM, MINION, DARKTOOTH }; struct V3 { float x, y, z; }; struct { uint32_t of, held; float boom, over; V3 at; } s_skulls[1]; bool s_holding;
uint32_t rd(uint32_t a) { return vm_read32(a); } float rf(uint32_t a) { return tm_float(a); } uint32_t body(uint32_t v) { return rd(v + 8); } V3 place(uint32_t v) { const uint32_t a = body(v) + 0x40; return { rf(a), rf(a + 4), rf(a + 8) }; } template <class T> void each_car(T fn) { fn(0x01A00000u); fn(0x01A60000u); }
#include "name_up.h"
}
static void point(bool ok, const char* what, double is, double want) { points++; if (!ok) { bad++; printf("BAD  %s: %.3f, right is %.3f\n", what, is, want); } }
int main()
{
    vm_base = (uint8_t*)VirtualAlloc(nullptr, 0x100000000ull, MEM_RESERVE, PAGE_READWRITE); for (uint32_t a : { 0x00F00000u, 0x01A00000u, 0x01C00000u, 0x01E00000u }) VirtualAlloc(vm_base + a, 0x200000, MEM_COMMIT, PAGE_READWRITE);
    constexpr uint32_t V = 0x01A00000u, A = 0x01A10000u, SKEL = 0x01A20000u, BODY = 0x01A30000u, SHAPE = 0x01A40000u; static int into_pose; cpu.gpr[1] = 0x01F00000u;
    table[0x0067CB30u] = [](void* q) { auto* c = (ppu_context*)q; c->gpr[3] = c->gpr[4] == 41 || c->gpr[4] == 42 ? c->gpr[4] - 36 : ~0ull; }; table[0x0067CC68u] = [](void* q) { auto* c = (ppu_context*)q; c->gpr[3] = 0x01A50000u + 0x100u * (uint32_t)c->gpr[4]; };
    table[0x006790B4u] = [](void* q) { auto* c = (ppu_context*)q; vm_write32((uint32_t)c->gpr[3] + 4u, (uint32_t)c->gpr[4]); }; table[0x00676ED4u] = [](void*) { into_pose++; };
    his.files = true; added = V; vm_write32(V + V_ANIMATOR, A); vm_write32(A + 8u, SKEL); vm_write32(V + V_STATE, 4);
    const auto wheel = [&](int i) { return V + 0x59F0u + 0x330u + 0x160u * (uint32_t)i; }; const auto stands = [&](int side) { return tm_float(A + 0x7B8u + 0x10u * (uint32_t)side + 8u); };
    /* As long as nobody asks for them, they stand: place 0 of the clip, whatever the others do */
    tm_float(wheel(0), .2f); tm_float(wheel(1), .8f); tm_float(wheel(2), .7f); tm_float(wheel(3), .1f); printf("not asked for (Dark Tooth before): left %.2f, right %.2f, clips in the pose %d\n", stands(0), stands(1), into_pose); point(!vm_read32(A + 0x7B8u + 4u), "nothing is played", 1, 0);
    for (int i = 0; i < 2000; i++) {
        float p[4]; for (int k = 0; k < 4; k++) p[k] = .5f + .5f * sinf(.013f * (float)i * (float)(k + 1) + (float)k), tm_float(wheel(k), p[k]);
        tm_newcar_middle(&cpu, V, .691f); for (int s = 0; s < 2; s++) { const float want = p[2 * s] + (p[2 * s + 1] - p[2 * s]) * .691f; point(fabsf(stands(s) - want) < 1e-5f, "Dark Tooth's middle wheel", stands(s), want); }
        tm_newcar_middle(&cpu, V); for (int s = 0; s < 2; s++) { const float want = .5f * (p[2 * s] + p[2 * s + 1]); point(stands(s) == want, "Minion's middle wheel, to the bit", stands(s), want); } }
    point(into_pose == 2, "each clip goes into the pose once", into_pose, 2);
    /* The hard shape of Dark Tooth: from -1.55 to 13.25 ft (numbers.json, hull); the row of Death Warrant says 4.7 */
    const auto wr = [](uint32_t a, float x) { uint32_t u; memcpy(&u, &x, 4); vm_write32(a, u); }; look::s_w.car = V; vm_write32(V + look::V_TYPE, 910); vm_write32(V + look::V_BODY, BODY); vm_write32(BODY + 0x10u, SHAPE); vm_write32(SHAPE, look::CONVEX); wr(SHAPE + 0x28u, 7.4f); wr(SHAPE + 0x38u, 5.85f); wr(look::OVER_ROOF + 0xA0u, 4.7f);
    static TmNewCarEntry entry{}; his.entry = &entry; entry.special = TM_SPECIAL_DARKTOOTH; const double r = look::roof(); entry.special = TM_SPECIAL_MINION; const double tank = look::roof(); point(fabs(tank - 15.8) < .01, "Minion's roof, twice his size: his plates 5.9 ft over the place on the small one, the road at -3.5", tank, 15.8); added = 0; const double lender = look::roof(); printf("roof for the rear view: Dark Tooth %.2f ft, Death Warrant himself %.2f ft\n", r, lender); point(fabs(r - 13.75) < .01, "Dark Tooth's roof", r, 13.75); point(fabs(lender - 4.7) < .01, "Death Warrant's roof", lender, 4.7);
    /* The names: Dark Tooth and, 5 ft beside him, Death Warrant himself */
    added = V; constexpr uint32_t OTHER = 0x01A60000u; vm_write32(OTHER + 0x68u, 910); vm_write32(V + 8u, 0x01A70000u); vm_write32(OTHER + 8u, 0x01A70100u); wr(0x01A70040u, 100); wr(0x01A70044u, -50); wr(0x01A70048u, 7); wr(0x01A70140u, 105); wr(0x01A70144u, -50); wr(0x01A70148u, 7);
    const struct { TmNewCarSpecial kind; float top; const char* name; } WHO[] = { { TM_SPECIAL_DARKTOOTH, 21.4f, "Dark Tooth's name" }, { TM_SPECIAL_MINION, 18.9f, "Minion's name" }, { TM_SPECIAL_SLAM, 8.5f, "Mr. Slam's name" }, { TM_SPECIAL_PIZZA, 4.7f, "Pizza Boy's name" } };
    for (const auto& w : WHO) { entry.special = w.kind; const float is = 4.7f + names::tm_newcars_name_up(100, -50, 11.7f); point(fabsf(is - w.top) < .01f, w.name, is, w.top); }
    entry.special = TM_SPECIAL_DARKTOOTH; float up = names::tm_newcars_name_up(105, -50, 11.7f); point(up == 0, "Death Warrant's name beside him", up, 0); up = names::tm_newcars_name_up(100, -50, 9); point(up == 0, "another mark on Dark Tooth", up, 0);
    printf("%d points, %s\n", points, bad ? "WRONG" : "all right"); return bad != 0;
}
