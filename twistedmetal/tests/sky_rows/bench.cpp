// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* TIME OF DAY and WEATHER on GAME SETUP (src/tm_sky_rows.cpp, the real file) over a picture of the title's memory: rows.py */
#include <cstdarg>
#include <map>
#include "../../src/tm_sky_rows.cpp"
#include "../../src/tm_sky.h"
#define OUT extern "C" __declspec(dllexport)
extern "C" {
uint64_t (*bench_read)(uint32_t, int); void (*bench_write)(uint32_t, int, uint64_t);
static uint32_t (*s_call)(uint32_t, uint64_t*, double*); PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
static std::map<uint32_t, void (*)(ppu_context*)> s_ours;
void ppu_register_function(uint64_t a, void (*fn)(ppu_context*)) { s_ours[(uint32_t)a] = fn; }
}
/* the title's functions somebody keeps a pointer to need one of their own each */
static uint32_t s_which[64]; static int s_kinds; template <int I> static void through(void* c) { ppu_context* p = (ppu_context*)c; p->gpr[3] = s_call(s_which[I], p->gpr, p->fpr); }
template <int... I> static tm_ppu_fn pick(int i, std::integer_sequence<int, I...>) { static const tm_ppu_fn all[] = { through<I>... }; return all[i]; }
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { int i = 0; while (i < s_kinds && s_which[i] != a) i++; if (i == s_kinds) s_which[s_kinds++] = a; return pick(i, std::make_integer_sequence<int, 64>{}); }
static uint8_t s_row; uint8_t tm_sky_row() { return s_row; } void tm_sky_row(uint8_t b) { s_row = tm_sky_known(b) ? b : 0; }
const char* tm_sky_hour_word(int h) { static const char* w[] = { "AS MADE", "DAY", "NIGHT" }; return w[h]; }
const char* tm_sky_kind_word(int k) { static const char* w[] = { "AS MADE", "CLEAR", "RAIN", "FOG", "SNOW" }; return w[k]; }
const char* tm_sky_words(uint8_t b, char* o, size_t cap) { const int h = tm_sky_hour(b), k = tm_sky_kind(b); snprintf(o, cap, "%s%s%s", h ? tm_sky_hour_word(h) : "", h && k ? ", " : "", k ? tm_sky_kind_word(k) : ""); return o; }
uint32_t tm_text_own(const char16_t* t) { static uint32_t at = 0xD0800000u; const uint32_t a = at; do { vm_write16(at, (uint16_t)*t); at += 2; } while (*t++); return a; }
OUT void bench_set(void* r, void* w, void* c) { bench_read = (decltype(bench_read))r; bench_write = (decltype(bench_write))w; s_call = (decltype(s_call))c; tm_sky_rows_lines(15); }
/* As in the game's fast code: only what a function is called with is true in the registers, all others hold something old. */
static ppu_context regs(uint32_t lr, uint32_t sp) { ppu_context c{}; for (uint64_t& g : c.gpr) g = 0xBAD00BADu; c.lr = lr; c.gpr[1] = sp; return c; }
OUT uint32_t bench_more(uint32_t lr, uint32_t mgr, uint32_t sp) { ppu_context c = regs(lr, sp); c.gpr[3] = mgr; return tm_sky_rows_more(&c); }
OUT void bench_build(uint32_t lr, uint32_t sp) { ppu_context c = regs(lr, sp); tm_sky_rows_build(&c); }
OUT int bench_has(uint32_t a) { return s_ours.count(a) != 0; }
OUT uint32_t bench_run(uint32_t a, uint32_t sp, uint32_t r3, uint32_t r4, uint32_t lr) { ppu_context c = regs(lr, sp); c.gpr[3] = r3; c.gpr[4] = r4; s_ours[a](&c); return (uint32_t)c.gpr[3]; }
static_assert(tm_sky_heard(0x52) == 0x22 && tm_sky_heard(0x50) == 0x20 && tm_sky_heard(0x42) == 0x42 && !tm_sky_known(0x52) && !tm_sky_known(0x62) && TM_SKY_VALUES[TM_SKY_KIND_ROW] == 5);      /* STORM, 5, is gone: from whoever says it, it is RAIN */
OUT int bench_row() { return s_row; } OUT void bench_choice(int b) { tm_sky_row((uint8_t)b); }
OUT void bench_words(uint32_t at, uint32_t name, int b, int most) { tm_sky_behind(at, name, (uint8_t)b, most); }
