// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The page after a death with LOCK VEHICLE & SIDEARM: src/tm_lock.cpp, the real file, over a picture of the title's memory in a match and the title's own code: page.py */
#include <map>
#include <utility>
static long long s_clock = 1000; static long long page_clock() { return s_clock; }
#define TM_LOCK_TEST_CLOCK page_clock
#include "../../src/tm_lock.cpp"
#include "../../src/tm_gamefile.h"
#define OUT extern "C" __declspec(dllexport)
extern const tm_gameface* const g_tm_gameface = nullptr; bool tm_net_own() { return true; }
extern "C" {
uint64_t (*bench_read)(uint32_t, int); void (*bench_write)(uint32_t, int, uint64_t); static uint32_t (*s_call)(uint32_t, uint64_t*, double*); PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
static std::map<uint32_t, void (*)(ppu_context*)> s_ours; void ppu_register_function(uint64_t a, void (*fn)(ppu_context*)) { s_ours[(uint32_t)a] = fn; }
}
static uint32_t s_which[64]; static int s_kinds; template <int I> static void through(void* c) { ppu_context* p = (ppu_context*)c; p->gpr[3] = s_call(s_which[I], p->gpr, p->fpr); }
template <int... I> static tm_ppu_fn pick(int i, std::integer_sequence<int, I...>) { static const tm_ppu_fn all[] = { through<I>... }; return all[i]; }
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { int i = 0; while (i < s_kinds && s_which[i] != a) i++; if (i == s_kinds) s_which[s_kinds++] = a; return pick(i, std::make_integer_sequence<int, 64>{}); }
uint32_t tm_text_own(const char16_t* t) { static uint32_t at = 0xD0800000u; const uint32_t a = at; do { vm_write16(at, (uint16_t)*t); at += 2; } while (*t++); at = (at + 3u) & ~3u; return a; }
OUT void bench_set(void* r, void* w, void* c) { bench_read = (decltype(bench_read))r; bench_write = (decltype(bench_write))w; s_call = (decltype(s_call))c; _putenv_s("PS3_GAMEDATA_ROOT", ""); }
OUT int bench_has(uint32_t a) { return s_ours.count(a) != 0; }
OUT uint32_t bench_run(uint32_t a, uint32_t sp, uint32_t r3, uint32_t lr) { ppu_context c{}; for (uint64_t& g : c.gpr) g = 0xBAD00BADu; c.lr = lr; c.gpr[1] = sp; c.gpr[3] = r3; s_ours[a](&c); return (uint32_t)c.gpr[3]; }
OUT void page_frame(int ms, int want) { s_clock += ms; if (want >= 0) tm_lock_host(want != 0); ppu_context c{}; tm_lock_frame(&c); }
OUT int page_locked() { return s_page[0].locked; } OUT int page_kept() { return s_kept[0].lived ? (int)(s_kept[0].car * 16u + s_kept[0].gun) : 0; }
