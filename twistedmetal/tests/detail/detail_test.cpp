// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* FAR DETAIL without the game: src/tm_detail.cpp itself on a made-up memory. A car as the added ones are built (body with three models: near 200, far 500, last 10000 ft; four wheels as nodes of their own, one child each, 200 ft; the far models
 * have wheels in them), one as the title's are (all in one node), and a small thing of a level. Driven away from the eye and back, with room in the picture and with a full one, by the picture, the extra pictures and the shadows.
 * And a level: a prop with three models of its own (275, 675, 1200 ft, as in Suburbs, Stadium, Canals) with small things beside it that end at 275 ft and belong to the same level.
 * Right: near body <=> wheels, at every distance; the small things of the level come and go as if that prop were not there; a far body never has the wheels twice. ORIGINAL: the title's routines are asked, not ours.   tests\detail\bench.bat [folder] [other tm_detail.cpp] */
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
#ifndef TM_DETAIL_SOURCE
#define TM_DETAIL_SOURCE "../../src/tm_detail.cpp"
#endif
#include TM_DETAIL_SOURCE
static ppu_context cpu; static std::map<uint32_t, tm_ppu_fn> table; static int bad, points;
extern "C" void ppu_register_function(uint64_t a, void (*fn)(ppu_context*)) { table[(uint32_t)a] = (tm_ppu_fn)fn; }
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { const auto i = table.find(a); return i == table.end() ? nullptr : i->second; }
/* 3C0818, 3BFEF0, 3C0618, 3C0A2C as far as it matters here: the first child whose end is farther away than the distance times the root of [LOD] */
static void title(void* q)
{
    ppu_context* const c = (ppu_context*)q; const uint32_t n = (uint32_t)c->gpr[3], kids = vm_read8(n + 1); const float d = sqrtf(distance2(n) * rf(LOD)); uint64_t r = 0;
    for (uint32_t i = 0; i < kids; i++) { const uint32_t q = rel(n + 0x18 + 4 * i); if (d < rf(q + 4)) { r = rel(q + 12); break; } } c->gpr[3] = r;
}
static void nothing(void*) {}
static uint32_t s_at = 0x01A00000u;
static void rel_to(uint32_t a, uint32_t to) { vm_write32(a, to ? to - a : 0); }
static uint32_t lod(std::initializer_list<float> ends)      /* a node with these models; each is a mesh that is always in memory */
{
    const uint32_t n = s_at; s_at += 0x100; vm_write8(n, 1); vm_write8(n + 1, (uint8_t)ends.size()); uint32_t i = 0;
    for (float e : ends) { const uint32_t q = s_at, m = q + 0x40, mesh = q + 0x80; s_at += 0x100; rel_to(n + 0x18 + 4 * i++, q); wf(q, 0); wf(q + 4, e); vm_write32(q + 8, 0); vm_write8(m, 6); rel_to(q + 12, m); rel_to(m + 8, mesh); wf(m + 0x1C, 9); }
    return n;
}
static int drawn(uint32_t record, uint32_t n)      /* which model: 0.., -1 none */
{
    cpu.gpr[1] = 0x01F00000u; cpu.gpr[3] = n; table.at(vm_read32(record))(&cpu); const uint32_t r = (uint32_t)cpu.gpr[3]; if (!r) return -1;
    for (int i = 0; i < vm_read8(n + 1); i++) if (rel(rel(n + 0x18 + 4 * i) + 12) == r) return i; return -2;
}
int main()
{
    vm_base = (uint8_t*)VirtualAlloc(nullptr, 0x100000000ull, MEM_RESERVE, PAGE_READWRITE); for (uint32_t a : { 0x00F00000u, 0x01000000u, 0x01700000u, 0x01900000u, 0x01A00000u, 0x01E00000u }) VirtualAlloc(vm_base + a, 0x200000, MEM_COMMIT, PAGE_READWRITE);
    constexpr uint32_t REC[4] = { 0x00F14BE0u, 0x00F14BD0u, 0x00F14BD8u, 0x00F14BE8u }, AT[4] = { 0x003C0818u, 0x003BFEF0u, 0x003C0618u, 0x003C0A2Cu }; const char* const NAME[4] = { "picture", "picture (inner)", "extra picture", "shadow" };
    for (int i = 0; i < 4; i++) table[AT[i]] = title, vm_write32(REC[i], AT[i]); table[VIEW] = nothing; wf(LOD, 1); vm_write32(DRAWER, MAIN); vm_write8(MATRIX, 0); for (int i = 0; i < 4; i++) wf(MATRICES + 20 * i, 1); for (int i = 0; i < 4; i++) wf(SIZES + 4 * i, 1);
    const uint32_t body = lod({ 200, 500, 10000 }), wheels[4] = { lod({ 200 }), lod({ 200 }), lod({ 200 }), lod({ 200 }) }, his = lod({ 215, 420, 10000 }), thing = lod({ 200 }), prop = lod({ 275, 675, 1200 }), beside = lod({ 275 }); constexpr uint32_t CARS[2] = { 0x01B10000u, 0x01B20000u }, LEVEL = 0x01B30000u, TOWN = 0x01B40000u, ALONE = 0x01B50000u;
    tm_detail_install();
    for (int mode = 0; mode < 3; mode++) {      /* ORIGINAL | FULL | FULL and the picture gets full while the car is drawn */
        tm_detail_set(mode != 0); vm_write32(MAIN + 4, 0); for (int i = 0; i < 1200; i++) table.at(VIEW)(&cpu); int lost[4] = {}, twice[4] = {}, tied[4] = {}, off = 0; float from[4] = {}, to[4] = {}, far_thing = 0, far_body = 0;
        for (int way = 0; way < 2; way++) for (int s = 0; s < 1500; s++) {
            const float d = 5 + 2.f * (float)(way ? 1499 - s : s); wf(EYE + 4, -d);
            for (int r = 0; r < 4; r++) for (int two = 0; two < 2; two++) {      /* two of them, the other one 90 ft nearer */
                wf(EYE + 4, two ? -d + 90 : -d); const float at = two ? fabsf(d - 90) : d; vm_write32(WHO, CARS[two]); vm_write32(MAIN + 4, 100); const int b = drawn(REC[r], body); if (mode == 2) vm_write32(MAIN + 4, 3000); if (!b && at > far_body) far_body = at;
                for (uint32_t w : wheels) { const int k = drawn(REC[r], w); points++; if (!b && k) { lost[r]++; if (!from[r] || at < from[r]) from[r] = at; if (at > to[r]) to[r] = at; } if (b && !k) twice[r]++; if (!mode && k != (at < 200 ? 0 : -1)) off++; }
                if (!mode && b != (at < 200 ? 0 : at < 500 ? 1 : 2)) off++; }
            wf(EYE + 4, -d); for (int r = 0; r < 4; r++) { vm_write32(MAIN + 4, 100); vm_write32(WHO, TOWN); drawn(REC[r], prop); if (mode == 2) vm_write32(MAIN + 4, 3000); const int with = drawn(REC[r], beside); vm_write32(WHO, ALONE); points++; if (with != drawn(REC[r], beside)) tied[r]++; }
            vm_write32(MAIN + 4, 100); vm_write32(WHO, LEVEL); if (!drawn(REC[0], thing) && d > far_thing) far_thing = d; vm_write32(WHO, CARS[0] + 0x100); if (const int b = drawn(REC[0], his); !mode && b != (d < 215 ? 0 : d < 420 ? 1 : 2)) off++; }
        printf("%s: near body up to %.0f ft, a small thing of the level up to %.0f ft\n", mode == 0 ? "ORIGINAL" : mode == 1 ? "FULL" : "FULL, the picture is full behind the body", far_body, far_thing);
        for (int r = 0; r < 4; r++) { if (lost[r]) printf("BAD  %s: near body WITHOUT wheels %d times, from %.0f to %.0f ft\n", NAME[r], lost[r], from[r], to[r]); if (twice[r]) printf("BAD  %s: wheels beside a far body, which has its own, %d times\n", NAME[r], twice[r]); if (tied[r]) printf("BAD  %s: small things of the level hang on a prop beside them %d times\n", NAME[r], tied[r]); bad += lost[r] + twice[r] + tied[r]; }
        if (!mode) { for (int i = 0; i < 4; i++) if (vm_read32(REC[i]) != AT[i]) off++; if (off) printf("BAD  ORIGINAL is not the title's: %d\n", off); bad += off; } }
    printf("%d points, %s\n", points, bad ? "WRONG" : "all right"); return bad != 0;
}
