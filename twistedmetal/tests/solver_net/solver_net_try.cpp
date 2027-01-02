// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* By hand, in twistedmetal: clang++ -std=c++20 -O2 -w -mavx2 -mfma -mbmi -mbmi2 -mlzcnt -mmovbe -fms-runtime-lib=static -I src -I src/recomp -I ../ps3recomp/include -I ../ps3recomp/runtime tests/solver_net/solver_net_try.cpp -o net_try.exe
 * TM_SOLVER_BREAK=-1 (by the list), with TM_SOLVER_NET=-250 (by the registers): 12 of 12 end, 12 by the net. TM_SOLVER_SLOW=3: 12 of 12 end, 0 by the net. Windows and Wine (01-02). */
/* the net of tm_solver.cpp without the game: one thread goes over lists that are broken on purpose, as 00C83940 does */
#include "../../src/tm_solver.cpp"
#include <map>
extern "C" { uint8_t* vm_base; const tm_gameface* const g_tm_gameface = nullptr; uintptr_t tm_game_code_lo = 0, tm_game_code_hi = 0; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*) = nullptr; }
static std::map<uint64_t, void*> fns;
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { return (tm_ppu_fn)fns[a]; }
extern "C" void ppu_register_function(uint64_t a, tm_solver_fn f) { fns[a] = (void*)f; }
extern "C" { uint32_t ppu_vm_size{}; }
extern "C" { int      vm_inline_ok{}; }
extern "C" { uint32_t ppu_hle_inject_base{}; }
extern "C" { int      vm_inline_st_ok{}; }
extern "C" { uint32_t             g_null_sweep_hi{}; }
extern "C" { uint32_t             g_barrier_sync_watch{}; }
extern "C" { const unsigned char* g_spu_coh_bits{}; }
#undef vm_read8
#undef vm_read16
#undef vm_read32
#undef vm_write8
#undef vm_write32
extern "C" {
uint8_t vm_read8(uint64_t a) { return vm_base[(uint32_t)a]; } uint16_t vm_read16(uint64_t a) { uint16_t v; memcpy(&v, vm_base + (uint32_t)a, 2); return __builtin_bswap16(v); } uint32_t vm_read32(uint64_t a) { uint32_t v; memcpy(&v, vm_base + (uint32_t)a, 4); return __builtin_bswap32(v); }
void vm_write8(uint64_t a, uint8_t v) { vm_base[(uint32_t)a] = v; } void vm_write32(uint64_t a, uint32_t v) { v = __builtin_bswap32(v); memcpy(vm_base + (uint32_t)a, &v, 4); } }
constexpr uint32_t JOB = 0x10001000, H = 0x10002000, LIST = 0x10010000, WORK = 0x10020000;
__declspec(noinline) void back(void*) { uint32_t p = LIST; for (;;) { volatile uint8_t* q = vm_base + p + 3; uint32_t k; for (;;) { asm volatile("" : : "r"(q)); k = *q; if (k < 32 && SIZES[k]) break; } if (!k) return; p += SIZES[k]; } }
int main()
{
    setvbuf(stderr, nullptr, _IONBF, 0); vm_base = (uint8_t*)VirtualAlloc(nullptr, 1ull << 32, MEM_RESERVE, PAGE_READWRITE); VirtualAlloc(vm_base + 0x10000000, 0x200000, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(vm_base, 0x2000000, MEM_COMMIT, PAGE_READWRITE);
    fns[HANDLER] = (void*)back; tm_solver_install(); ppu_context* c = (ppu_context*)calloc(1, sizeof *c); int n = 0; double most = 0, all = 0;
    for (int i = 0; i < 12; i++) { memset(vm_base + LIST, 0, 0x10000); uint32_t p = LIST; for (int k = 0; k < 6; k++) { vm_write8(p + 3, 1); vm_write32(p + 4, 0x00010002); p += 16; for (int j = 0; j < 3; j++) { vm_write8(p + 3, 5); p += 48; } }
        vm_write8(JOB, 6); vm_write32(JOB + 0x10, H); vm_write32(JOB + 0x30, 1000); vm_write32(H + 0x3C, LIST); vm_write32(H + 0x40, WORK); vm_write32(H + 0x54, 9 << 16); c->gpr[4] = JOB;
        const uint64_t t = ms(); tm_solver_step(1); ((tm_ppu_fn)fns[HANDLER])(c); tm_solver_step(0); const double s = (ms() - t) / 1000.; all += s; if (s > most) most = s; n++; }
    fprintf(stderr, "RESULT: %d of 12 steps ended, %u by the net, longest %.2f s, all %.2f s\n", n, s_freed, most, all); _exit(0);
}
