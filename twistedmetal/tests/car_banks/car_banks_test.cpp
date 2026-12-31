// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The sound banks of 18 cars (src/tm_eighteen_cars.cpp, 0061D8D8 and 006118F0), without the game: matches made by chance, people who leave and come. The title's side is written here after its code.
 * python -I tests/car_banks/car_banks_test.py */
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>
#include "../../src/tm_eighteen_cars.cpp"
#include "../../src/tm_gamefile.h"
extern const tm_gameface* const g_tm_gameface = nullptr;      /* our own program: the switches of the tests work (tm_test_env.h) */
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = 0x80000000u, ppu_hle_inject_base = 0xD0000000u;
uint32_t g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
#define RW(n, swap) uint##n##_t (vm_read##n)(uint64_t a) { uint##n##_t v; memcpy(&v, vm_base + (uint32_t)a, sizeof v); return swap(v); } void (vm_write##n)(uint64_t a, uint##n##_t v) { v = swap(v); memcpy(vm_base + (uint32_t)a, &v, sizeof v); }
extern "C" { RW(8, uint8_t) RW(16, _byteswap_ushort) RW(32, _byteswap_ulong) RW(64, _byteswap_uint64) }
static bool watching; bool tm_watching(void) { return watching; }
static uint32_t bank(uint32_t i) { return BANKS + BANK_ROW * i; }
static void give_back(uint32_t i) { for (uint32_t k = 0; k < BANK_ROW; k += 4) if (k != B_NAME && k != B_KIND) vm_write32(bank(i) + k, 0); }
static bool is_open(uint32_t i) { return vm_read32(bank(i)) || vm_read32(bank(i) + B_FILE); }
static void paper(uint32_t at, uint32_t i) { vm_write32(at, i); vm_write32(at + 4, 0x00CFB104u); vm_write8(at + 0x15, (uint8_t)i); vm_write32(at + 0x18, 0x00CFB104u); vm_write8(at + 0x29, (uint8_t)i); }
tm_ppu_fn ppu_lookup_function(uint32_t a)
{
    if (a == 0x006193C8u) return (tm_ppu_fn)+[](ppu_context* c) { c->gpr[3] = vm_read32((uint32_t)c->gpr[3]) != 0; };
    if (a == 0x00618790u) return (tm_ppu_fn)+[](ppu_context* c) { paper((uint32_t)c->gpr[3], (uint32_t)c->gpr[4]); };
    printf("no function %08X\n", a); exit(2);
}
void func_0061D8D8_lifted(ppu_context* c)
{
    const uint32_t name = (uint32_t)c->gpr[4], b = (uint32_t)c->gpr[5] & 0xFFu, one = (uint32_t)c->gpr[6] & 0xFFu;
    for (uint32_t i = 11; i <= 26; i++) if (!is_open(i)) { vm_write32(bank(i) + B_KIND, b ? one ? 2u : 4u : 3u); vm_write32(bank(i) + B_NAME, name); vm_write32(bank(i) + B_FILE, 1); const uint32_t p = BANKS + 0x28A8u + BANK_ROW * i; paper(p, i); c->gpr[3] = p; return; }
    c->gpr[3] = 0;
}
void func_006118F0_lifted(ppu_context* c) { const uint32_t s = (uint32_t)c->gpr[3]; if (const uint32_t p = vm_read32(s + 4u)) { give_back(vm_read32(p)); vm_write32(s + 4u, 0); } }
#define NOT_HERE(a) void func_##a##_lifted(ppu_context*) {}
NOT_HERE(0029C1E8) NOT_HERE(0013E5AC) NOT_HERE(001DA830) NOT_HERE(001DA884) NOT_HERE(001DAC18)

static uint32_t rnd() { static uint64_t x = 88172645463325252ull; x ^= x << 13; x ^= x >> 7; x ^= x << 17; return (uint32_t)(x >> 16); }
static uint32_t car_at(uint32_t p) { return 0x30000000u + 0x8000u * p; }
static ppu_context ctx; static int bad, borrowed, matches, arrivals, shared_small;
struct There { bool is, mine; int what; }; static There there[18];
static void arrive(uint32_t p, int what, bool mine)
{
    const uint32_t c = car_at(p); char n[16]; snprintf(n, sizeof n, "car%d", what); memcpy(vm_base + c + NAME_OF, n, sizeof n); vm_write32(c + TYPE_OF, 900u + what); vm_write32(c + SOUND_OF + S_PAPER, 0);
    vm_write32(TM_AT_CARS_SEATS + 0x9550u * p + 0x8E94u, mine ? 0x11u : 2u); ctx.gpr[1] = 0x20010000u; ctx.gpr[3] = BANKS; ctx.gpr[4] = c + NAME_OF; ctx.gpr[5] = mine; ctx.gpr[6] = 1; ctx.gpr[14] = 0x1234; func_0061D8D8(&ctx);
    if (ctx.gpr[14] != 0x1234 || ctx.gpr[1] != 0x20010000u) { bad++; printf("registers\n"); } vm_write32(c + SOUND_OF + S_PAPER, (uint32_t)ctx.gpr[3]); there[p] = { true, mine, what }; arrivals++;
}
static void leave(uint32_t p) { ctx.gpr[1] = 0x20010000u; ctx.gpr[3] = car_at(p) + SOUND_OF; func_006118F0(&ctx); there[p].is = false; vm_write32(TM_AT_CARS_SEATS + 0x9550u * p + 0x8E94u, 0); }
static void look(uint32_t cars, const char* when)
{
    std::set<uint32_t> papers, banks; std::set<int> kinds; uint32_t n = 0, others = 0; for (const There& t : there) if (t.is) { n++; kinds.insert(t.what); }
    for (uint32_t p = 0; p < 18; p++) if (there[p].is) {
        const uint32_t w = vm_read32(car_at(p) + SOUND_OF + S_PAPER), i = w ? vm_read32(w) : 0; const auto wrong = [&](const char* s) { if (bad++ < 12) printf("%s, %u cars, place %u%s car%d bank %u: %s\n", when, cars, p, there[p].mine ? " (mine)" : "", there[p].what, i, s); };
        if (!w) { wrong("no bank"); continue; } if (i < 11 || i > 26 || !is_open(i)) { wrong("a bank that is not open"); continue; } if (!papers.insert(w).second) wrong("a paper of two cars"); if (!banks.insert(i).second) others++;
        if (vm_read32(bank(i) + B_KIND) != (there[p].mine ? 2u : 3u)) wrong("the other kind of file"); char n[16]; snprintf(n, sizeof n, "car%d", there[p].what);
        if (strcmp(n, (const char*)vm_base + vm_read32(bank(i) + B_NAME))) { borrowed++; if (kinds.size() < 16 && cars <= 18 && !strcmp(when, "start")) wrong("another car's engine at the start, and fewer than 16 kinds drive"); }
        if (there[p].mine) for (uint32_t q = 0; q < 18; q++) if (q != p && there[q].is && vm_read32(car_at(q) + SOUND_OF + S_PAPER) && vm_read32(vm_read32(car_at(q) + SOUND_OF + S_PAPER)) == i) wrong("my bank is somebody else's too");
    }
    if (cars <= 16 && others) { shared_small++; if (bad++ < 12) printf("%s: %u cars and %u share\n", when, cars, others); }
    uint32_t open = 0; for (uint32_t i = 11; i <= 26; i++) open += is_open(i); if (open != banks.size()) { if (bad++ < 12) printf("%s: %u banks are open, %zu in use\n", when, open, banks.size()); }
}
int main()
{
    vm_base = (uint8_t*)VirtualAlloc(nullptr, 0x100000000ull, MEM_RESERVE, PAGE_READWRITE); for (const auto& r : { std::pair<uint32_t, uint32_t>{ 0x01600000u, 0x400000u }, { 0x20000000u, 0x20000u }, { 0x30000000u, 0x100000u }, { 0x7F400000u, 0x400000u } }) VirtualAlloc(vm_base + r.first, r.second, MEM_COMMIT, PAGE_READWRITE);
    for (int m = 0; m < 20000; m++, matches++) {
        const uint32_t cars = 1 + rnd() % 18, kinds = 3 + rnd() % 22, me = rnd() % 5 ? rnd() % cars : 99; watching = me == 99; const bool online = rnd() % 2; vm_write8(MOST, online ? (uint8_t)(cars + 1u) : 0);
        for (uint32_t p = 0; p < cars; p++) vm_write32(TM_AT_CARS_SEATS + 0x9550u * p + 0x8E94u, 2u);      /* who drives is known before the cars are made */
        const uint32_t from = rnd() % cars; for (uint32_t k = 0; k < cars; k++) { const uint32_t p = (from + k) % cars; arrive(p, (int)(rnd() % kinds), p == me); } look(cars, "start");
        for (int k = rnd() % 12; k-- > 0;) { const uint32_t p = rnd() % cars; if (there[p].is) leave(p); else arrive(p, (int)(rnd() % kinds), p == me); look(cars, "later"); }
        if (rnd() % 3) for (uint32_t p = 0; p < 18; p++) { if (there[p].is) leave(p); }
        else { for (uint32_t i = 11; i <= 26; i++) give_back(i); for (uint32_t p = 0; p < 18; p++) { there[p].is = false; vm_write32(TM_AT_CARS_SEATS + 0x9550u * p + 0x8E94u, 0); } }      /* 00622614: all banks at once, the cars' sounds are not told */
        for (uint32_t i = 11; i <= 26; i++) if (is_open(i)) { if (bad++ < 12) printf("bank %u is open after the match\n", i); }
    }
    printf("%d matches, %d cars came, %d looks at a borrowed engine, %d faults\n%s\n", matches, arrivals, borrowed, bad, bad ? "NOT AS IT SHOULD BE" : "ALL AS IT SHOULD BE"); return bad != 0;
}
