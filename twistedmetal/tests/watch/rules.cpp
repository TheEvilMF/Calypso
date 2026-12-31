// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* What a spectator reads, by rule and not by eye: which number decides a match, who has won (the real tm_watch_words.cpp), and where the names over the cars stand (tags_stand of tm_watch_look.h). rules.exe: one line for each rule, 0 when all hold. sim.bat builds it. */
#define NOMINMAX
#include "../../src/tm_watch_look.h"
#include "../../src/tm_newcars.h"
#include "../../src/tm_watch.h"
#include "../../src/tm_watch_in.h"
#include <map>
#include <random>
using namespace tm_watch_look;
extern "C" { int cellPad_prompt_kind(void) { return 1; } int cellPad_keyboard_player(int) { return 0; } int cellPad_port_kind(uint32_t) { return 1; } int cellPad_key_for(uint16_t, int) { return 0; } const char* cellPad_key_name(int) { return "?"; }
PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*); int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size, g_null_sweep_hi, g_barrier_sync_watch, ppu_hle_inject_base = 0xFFF00000u; const unsigned char* g_spu_coh_bits; }
uint8_t* vm_base; static int s_bad; static void rule(const char* what, bool holds) { printf("%s  %s\n", holds ? "ok  " : "BAD ", what); s_bad += !holds; }
#undef vm_read32
#undef vm_write32
extern "C" { uint32_t vm_read32(uint64_t a) { uint32_t v; memcpy(&v, vm_base + (uint32_t)a, 4); return _byteswap_ulong(v); } void vm_write32(uint64_t a, uint32_t v) { v = _byteswap_ulong(v); memcpy(vm_base + (uint32_t)a, &v, 4); } }
static bool s_watches; bool tm_watching(void) { return s_watches; } static std::map<uint32_t, std::u16string> s_text; void tm_text_add(const char* set, uint32_t id, const char16_t* t) { if (!strcmp(set, "trans")) s_text[id] = t; }
static uint32_t s_asks, s_got; static void page(void* c) { s_got = tm_watch_words(s_asks); (void)c; } static void (*s_hook)(ppu_context*); extern "C" tm_ppu_fn ppu_lookup_function(uint32_t) { return page; } extern "C" void ppu_register_function(uint64_t, void (*fn)(ppu_context*)) { s_hook = fn; }
static std::u16string says(uint32_t id, int one, int two, uint32_t* rgba = nullptr) { constexpr uint32_t PAGE = 0x20000000u; vm_write32(tm_watch_in::SIDES, (uint32_t)one); vm_write32(tm_watch_in::SIDES + 0x54u, (uint32_t)two); vm_write32(PAGE + 0x1A0u, 0x12345678u); s_asks = id; static ppu_context c; c.gpr[3] = PAGE; s_hook(&c); if (rgba) *rgba = vm_read32(PAGE + 0x1A0u); return s_got == id ? u"(the title's)" : s_text[s_got]; }
int main()
{
    vm_base = (uint8_t*)VirtualAlloc(nullptr, 0x100000000ull, MEM_RESERVE, PAGE_READWRITE); VirtualAlloc(vm_base + 0x20000000u, 0x1000, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(vm_base + (tm_watch_in::SIDES & ~0xFFFu), 0x2000, MEM_COMMIT, PAGE_READWRITE);
    /* the number that decides */
    const auto is = [](int mode, int rules, const wchar_t* w, bool pool = false) { return !wcscmp(counts_word(counts(mode, rules, pool)), w); };
    rule("deathmatch, alone and in teams: DOG EAT DOG kills, NET DOG net kills, CARNAGE damage, NET CARNAGE net damage", is(0, 0, L"KILLS") && is(3, 0, L"KILLS") && is(0, 1, L"NET KILLS") && is(3, 1, L"NET KILLS") && is(0, 2, L"DAMAGE") && is(3, 2, L"DAMAGE") && is(0, 3, L"NET DAMAGE") && is(3, 3, L"NET DAMAGE"));
    rule("last man, alone and in teams: lives; with a pool of the side his kills; hunted: points; whatever the scoring rules say", is(1, 2, L"LIVES") && is(4, 0, L"LIVES") && is(4, 2, L"KILLS", true) && is(2, 2, L"POINTS") && is(5, 0, L"POINTS") && is(6, 12, L"KILLS"));
    /* who has won */
    tm_watch_words_hook(); uint32_t rgba = 0; s_watches = false; rule("a driver reads the title's own words, in its colour", says(0x4A52u, 0, 2, &rgba) == u"(the title's)" && rgba == 0x12345678u); s_watches = true;
    rule("who watches: OPPOSING TEAM WINS! (2 to 0) is TEAM 2 WINS! when team 2 has more, in blue", says(0x4A52u, 0, 2, &rgba) == u"TEAM 2 WINS! (%d to %d)" && rgba == 0x5AB4F0FFu); rule("... and TEAM 1 WINS! when team 1 has, in red", says(0x4A52u, 7, 2, &rgba) == u"TEAM 1 WINS! (%d to %d)" && rgba == 0xFF3232FFu);
    rule("YOUR TEAM WINS! goes by the points, too, not by the side the title takes him for", says(0x4A50u, 0, 2) == u"TEAM 2 WINS! (%d to %d)" && says(0x4A53u, 3, 1) == u"TEAM 1 WINS!" && says(0x4A54u, -4, -1) == u"TEAM 2 WINS!" && says(0x515u, 1, 0) == u"TEAM 1 WINS!");
    rule("with the mercy rule", says(0x4A4Fu, 5, 1) == u"TEAM 1 WINS! (%d to %d) Mercy Rule." && says(0x4A51u, 1, 5) == u"TEAM 2 WINS! (%d to %d) Mercy Rule."); rule("a tie, and any other text, stays the title's", says(0x4A52u, 2, 2) == u"(the title's)" && says(0x4A39u, 0, 2, &rgba) == u"(the title's)" && says(0x2BAu, 0, 2) == u"(the title's)" && rgba == 0x12345678u);
    /* the names over the cars */
    const float k = 1.5f; TagBox at[18]; const auto apart = [&](const Tag* t, int n) { for (int i = 0; i < n; i++) for (int j = 0; j < i; j++) if (t[i].a > 0 && t[j].a > 0 && at[i].x0 < at[j].x1 && at[i].x1 > at[j].x0 && at[i].y0 < at[j].y1 && at[i].y1 > at[j].y0) return false; return true; };
    const auto own = [&](const Tag* t, int n) { for (int i = 0; i < n; i++) if (t[i].a > 0 && (std::fabs((at[i].x0 + at[i].x1) / 2 - t[i].x) > 0.01f || at[i].y1 > t[i].y + 0.01f || t[i].y - at[i].y1 > (TAG_UP + 10) * k)) return false; return true; };
    { Tag t[2] = { { 3, 300, 900, 500, .85f, 1, 90 }, { 7, 40, 910, 505, 1.1f, 1, 80 } }; tags_stand(t, 2, at, k); rule("two cars behind each other: the near one has his name at its place, the far one's stands over it", t[0].place == 7 && at[0].y1 == 505 && t[0].a == 1 && t[1].a == 1 && at[1].y1 < at[0].y0 && apart(t, 2)); }
    { Tag t[6]; for (int i = 0; i < 6; i++) t[i] = { (uint32_t)i, 200.0f - 10 * i, 900, 500, 1, 1, 90 }; tags_stand(t, 6, at, k); int shown = 0; for (const Tag& g : t) shown += g.a > 0; rule("six cars on one heap: the nearest two are named, no tower of names over them", shown == 2 && t[0].place == 5 && t[1].place == 4 && t[0].a > 0 && t[1].a > 0); }
    rule("a car outside the picture has no name, at any edge; one inside has it whole", !tag_seen(1.03f, 0) && !tag_seen(-1.03f, .5f) && !tag_seen(0, 1.05f) && !tag_seen(.2f, -1.3f) && tag_seen(.97f, .5f) == 1 && tag_seen(-.5f, -.9f) == 1);
    { std::mt19937 r(7); std::uniform_real_distribution<float> u(0, 1); bool good = true, first = true; int shown = 0, all = 0; for (int n = 0; n < 20000; n++) { Tag t[18]; const int m = 2 + (int)(u(r) * 16.9f); const float w = 200 + 1700 * u(r); for (int i = 0; i < m; i++) t[i] = { (uint32_t)i, 10 + 800 * u(r), 960 + (u(r) - .5f) * w, 540 + (u(r) - .5f) * w * .3f, .76f + .34f * u(r), 1, 40 + 200 * u(r) }; tags_stand(t, m, at, k); good &= apart(t, m) && own(t, m); first &= t[0].a == 1 && at[0].y1 == t[0].y; for (int i = 0; i < m; i++) { all++; shown += t[i].a > 0; } }
        rule("20,000 pictures of up to 18 cars: no name over another, each at most a name's height over its own car", good); rule("... and the nearest car always has his, at its place", first); printf("      (%d of %d names shown)\n", shown, all); }
    printf("%s\n", s_bad ? "NOT ALL HOLD" : "all hold"); return s_bad;
}
