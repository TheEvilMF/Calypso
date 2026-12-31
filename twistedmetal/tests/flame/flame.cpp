// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The flame thrower without the game (flame.py builds and runs this): the title's own functions of the flame (575C58 lights it, 578458 moves it on), cut out of src/recomp, a wall in its way for what its ray may hit,
 * and in front of every picture what tm_rate.cpp does. The damage is dealt as 2DE3B8 does it with the rule 2DE610 tick: a portion for every 1/30 s that finds the mark "hit". */
#include <chrono>
#include <cstring>
#include <functional>
#include <random>
#include <string>
#include <vector>
#include "recomp/ppu_recomp.h"
#include "tm_rate.cpp"
extern "C" const tm_gameface* const g_tm_gameface = nullptr;      /* no player's program: the switches for tests work */
static constexpr uint32_t MEMORY = 0x02000000u, STACK = 0x01F00000u, POOL = 0x0196C690u, HANDLE = 0x01E01000u, WAY = 0x01E02000u;
static double limit; static float wall;
[[noreturn]] static void stray(const char* what, uint64_t a) { printf("BAD  %s at %llX\n", what, (unsigned long long)a); exit(2); }
extern "C" {
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = MEMORY, ppu_hle_inject_base = 0xD0000000u;
uint32_t g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
#define AT(a, n) ((uint64_t)(a) + n > MEMORY ? (stray("memory", a), vm_base) : vm_base + (a))
uint8_t  (vm_read8)(uint64_t a)  { return *AT(a, 1); } uint16_t (vm_read16)(uint64_t a) { uint16_t v; memcpy(&v, AT(a, 2), 2); return _byteswap_ushort(v); } uint32_t (vm_read32)(uint64_t a) { uint32_t v; memcpy(&v, AT(a, 4), 4); return _byteswap_ulong(v); } uint64_t (vm_read64)(uint64_t a) { uint64_t v; memcpy(&v, AT(a, 8), 8); return _byteswap_uint64(v); }
void (vm_write8)(uint64_t a, uint8_t v) { *AT(a, 1) = v; } void (vm_write16)(uint64_t a, uint16_t v) { v = _byteswap_ushort(v); memcpy(AT(a, 2), &v, 2); } void (vm_write32)(uint64_t a, uint32_t v) { v = _byteswap_ulong(v); memcpy(AT(a, 4), &v, 4); } void (vm_write64)(uint64_t a, uint64_t v) { v = _byteswap_uint64(v); memcpy(AT(a, 8), &v, 8); }
int tm_ab_phase(void) { return 1; } double rsx_live_draw_fps_limit(void) { return limit; } int cellPad_key_down(int) { return 0; } uint32_t cellGcm_flips_queued(void) { return 0; } uint32_t cellGcm_flips_reached(void) { return 0; } uint64_t ppu_timebase_now(void) { return 12345; } void ps3_indirect_call(ppu_context*) { stray("call", 0); }
}
void tm_moves_look(uint32_t, uint32_t) {} bool tm_moves_twice(uint32_t, uint32_t) { return false; }
static float rf(uint32_t a) { return as_float(vm_read32(a)); }
static void wf(uint32_t a, float f) { uint32_t w; memcpy(&w, &f, 4); vm_write32(a, w); }
static void func_0068F658(ppu_context* c);
static void func_00690C70(ppu_context* c) { c->gpr[3] = 0; }      /* smoke, sparks: none, they are for the eye only */
static void func_006918D0(ppu_context*) {} static void func_00694390(ppu_context* c) { vm_write32(c->gpr[3], 0); } static void func_00690830(ppu_context*) {} static void func_006954C0(ppu_context*) {} static void func_00695140(ppu_context*) {} static void func_00696180(ppu_context*) {} static void func_0069577C(ppu_context*) {} static void func_005C9048(ppu_context*) {} static void func_00576210(ppu_context*) {} static void func_005772C8(ppu_context*) {} static void func_00576940(ppu_context*) {}
static void func_00691BE8(ppu_context* c) { ppu_context s = *c; s.gpr[1] -= 0x400; s.fpr[1] = 1; s.gpr[3] = POOL + 0x1230; s.gpr[4] = c->gpr[5]; func_0068F658(&s); c->gpr[3] = POOL; }      /* the fire itself, its curves out of the title's table */
static void func_00641970(ppu_context* c)      /* the ray: a wall across the way */
{
    const float a = (float)tm_rate_lane(&c->vr[2], 1), b = (float)tm_rate_lane(&c->vr[3], 1); const uint32_t r = (uint32_t)c->gpr[7]; for (uint32_t i = 0; i < 0x40; i += 4) vm_write32(r + i, 0);
    if (wall > 0 && std::max(a, b) >= wall && std::min(a, b) <= wall) { vm_write8(r, 1); vm_write16(r + 0x12, 77); wf(r + 0x24, wall); wf(r + 0x34, -1); }
}
#include "lifted.inc"
#undef vm_read8
#undef vm_read16
#undef vm_read32
#undef vm_read64
#undef vm_write8
#undef vm_write16
#undef vm_write32
#undef vm_write64
void func_00BC4400_lifted(ppu_context*) {} void func_005C09C0_lifted(ppu_context*) {} void func_005C0BF0_lifted(ppu_context*) {}
static ppu_context cpu; static std::vector<uint8_t> image;
struct Burnt { double damage, first, far_most, far_least, corns, shown; };
static Burnt burn(const std::vector<double>& fps, double with_limit, float at, double seconds, double comes = 0)
{
    memcpy(vm_base, image.data(), image.size()); memset(vm_base + image.size(), 0, MEMORY - image.size()); static const tm_rate_state first = { 1.0, 1.0, 0.5, 0.0, 1u, 0u, 0u };
    limit = with_limit; tm_rate_now = first; passed = 0; cpu = {}; cpu.gpr[1] = STACK; wall = at; for (uint32_t i = 0; i < 4; i++) wf(WAY + 20 * i, 1);
    const float range = rf(0x00F49704u); cpu.fpr[1] = range; cpu.fpr[2] = 1; cpu.gpr[3] = HANDLE; cpu.gpr[4] = WAY; cpu.gpr[5] = cpu.gpr[6] = 0; func_00575C58(&cpu); const uint32_t f = vm_read32(HANDLE);
    Burnt b{ 0, -1, 0, 1e9, 0, 0 }; double t = 0; int n = 0, late = 0;
    for (size_t i = 0; t < seconds - 1e-9; i++) {
        const double dt = 1 / fps[i % fps.size()]; t += dt; tm_rate_clock(dt, 0); vm_write32(PICTURE, vm_read32(PICTURE) + 1); wall = t > comes ? at : 0;
        if (vm_read8(f + 0x40) && tm_rate_tick()) { b.damage += 1; if (b.first < 0) b.first = t - comes; }
        cpu.gpr[1] = STACK; cpu.fpr[1] = (float)std::min(dt, 1. / 20); cpu.gpr[3] = cpu.gpr[4] = f; func_00578458(&cpu);
        const uint32_t q = vm_read32(f + 0x84); const int c = vm_read8(q + 0x1665); const double end = rf(q + 4); b.corns = std::max(b.corns, (double)c); b.far_most = std::max(b.far_most, end); if (t > 1.7) { b.far_least = std::min(b.far_least, end); late++; }
        if (getenv("FLAME_LOG")) printf("%d %.4f hit %d corns %d far %.2f (r %.2f) near %.2f\n", n, t, vm_read8(f + 0x40), c, end, rf(q + 0x2C), c > 1 ? rf(q + 0x30 * (c - 2) + 4) : 0.f); n++;
    }
    b.damage *= .46 / (seconds - comes); return b;
}
int main(int argc, char** argv)
{
    vm_base = (uint8_t*)calloc(MEMORY + 64, 1); FILE* i = fopen(argv[1], "rb"); image.resize(0x1A00000); if (!i || fread(image.data(), 1, image.size(), i) != image.size()) return 2; fclose(i); memcpy(vm_base, image.data(), image.size());
    if (argc > 3) { burn({ atof(argv[2]) }, atof(argv[2]) == 30 ? 30 : 0, (float)atof(argv[3]), 5); return 0; }
    struct Rate { const char* name; std::vector<double> fps; double limit; }; const Rate rates[] = { { "30", { 30 }, 30 }, { "45", { 45 }, 0 }, { "60", { 60 }, 0 }, { "90", { 90 }, 0 }, { "120", { 120 }, 0 }, { "165", { 165 }, 0 }, { "240", { 240 }, 0 }, { "300", { 300 }, 0 }, { "500", { 500 }, 0 }, { "60..240", { 60, 200, 97, 240, 130 }, 0 } };
    const float range = rf(0x00F49704u); printf("range %.1f ft, %.2f s; damage a second for a car so many feet away, first damage after; nobody: far end (behind 1.7 s) least .. most, corns\n", range, rf(0x00F49714u)); const float D[] = { 10, 40, 80, 120, 160, 200, 240, 280, 320, 360, 390 };
    printf("%8s", "fps"); for (float d : D) if (d < range) printf(" %6.0f     ", d); printf(" nobody\n");
    for (const Rate& r : rates) { printf("%8s", r.name); for (float d : D) if (d < range) { const Burnt b = burn(r.fps, r.limit, d, 5); printf(" %5.1f %4.2fs", b.damage, b.first); } const Burnt b = burn(r.fps, r.limit, 0, 5); printf("  %.0f .. %.0f, %.0f\n", b.far_least, b.far_most, b.corns); }
    printf("the flame burns already for so many seconds when the car comes into it, 40 ft away: damage a second in the first second\n%8s", "fps"); const double C[] = { .3, .6, .8, 1., 1.2, 1.4, 1.6, 2., 2.4, 3. }; for (double c : C) printf(" %6.1f     ", c); printf("\n");
    for (const Rate& r : rates) { printf("%8s", r.name); for (double c : C) { const Burnt b = burn(r.fps, r.limit, 40, c + 1, c); printf(" %5.1f %4.2fs", b.damage, b.first); } printf("\n"); }
    return 0;
}
