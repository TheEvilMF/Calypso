// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* LOCK VEHICLE & SIDEARM without the game: src/tm_lock.cpp itself on a made-up memory. One PC is played from the room over lives, rounds and matches, as host, as guest, as a late comer and after a change of host, at 60, 120 and 240
 * pictures a second. The title's part (the page after a death 0046D05C, 0046D920, 0046E348, 0046E948; the match 002C766C, 002C5EF0) is written after what its code does. The player presses wildly all the time.
 * OFF is compared picture for picture with the title without our hooks. tests\lock\bench.bat */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "ppu_recomp.h"
static double g_time = 5000; static int64_t lock_clock() { return (int64_t)g_time; }      /* ms */
#define TM_LOCK_TEST_CLOCK lock_clock
[[noreturn]] static void stray(const char* what, uint64_t a) { printf("BAD  %s at %llX\n", what, (unsigned long long)a); exit(2); }
extern "C" {
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = 0x7F800000u, ppu_hle_inject_base = 0xD0000000u; uint32_t g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
uint8_t  (vm_read8)(uint64_t a)  { stray("read", a); }  uint16_t (vm_read16)(uint64_t a) { stray("read", a); }  uint32_t (vm_read32)(uint64_t a) { stray("read", a); }  uint64_t (vm_read64)(uint64_t a) { stray("read", a); }
void (vm_write8)(uint64_t a, uint8_t)   { stray("write", a); }  void (vm_write16)(uint64_t a, uint16_t) { stray("write", a); }  void (vm_write32)(uint64_t a, uint32_t) { stray("write", a); }  void (vm_write64)(uint64_t a, uint64_t) { stray("write", a); }
uint64_t ppu_timebase_now(void) { return 1; }
}
#ifndef TM_LOCK_SOURCE      /* another state of it, to see that this bench finds what it is for */
#define TM_LOCK_SOURCE "../../src/tm_lock.cpp"
#endif
#include TM_LOCK_SOURCE
#include "../../src/tm_gamefile.h"
extern const tm_gameface* const g_tm_gameface = nullptr;
static bool s_host = true; bool tm_net_own() { return s_host; } uint32_t tm_text_own(const char16_t* t) { static uint32_t at = 0x01B00000u; const uint32_t a = at; do { vm_write16(at, (uint16_t)*t); at += 2; } while (*t++); at = at + 3 & ~3u; return a; }

static constexpr uint32_t MEMORY = 0x02000000u, STACK = 0x01F00000u, LEVEL_AT = 0x01E00000u, PAGES_AT = 0x01D00000u, DRIVERS_AT = 0x01C00000u, TABLE_FN = 0x01A00000u, WAIT_S = 5;
static ppu_context cpu; static int bad, points, sounds; static std::string who; static std::map<uint32_t, tm_ppu_fn> table, title; static double dt = 1000.0 / 60; static std::string s_root;
static uint32_t U(uint32_t a) { return vm_read32(a); } static void W(uint32_t a, uint32_t v) { vm_write32(a, v); } static float F(uint32_t a) { const uint32_t v = U(a); float f; memcpy(&f, &v, 4); return f; } static void WF(uint32_t a, float f) { uint32_t v; memcpy(&v, &f, 4); W(a, v); }
static void point(bool ok, const char* what, double got = 0) { points++; if (!ok) { bad++; printf("BAD  %s: %s (%.2f)\n", who.c_str(), what, got); } }
static uint32_t P(uint32_t i) { return PLAYERS + P_ROW * i; } static uint32_t page_at(uint32_t pad) { return PAGES_AT + 0x1000u * pad; }
static uint32_t player_of(uint32_t page) { return U(PERSONS + 4 * ((page - PAGES_AT) / 0x1000u)); }
static int s_only_one = 0; static bool s_taken; static bool s_respawned[4];      /* the car that exists once; somebody else has it */
static bool flag_of(uint32_t it, uint32_t b) { return vm_read16(it + 2) & b; }
static uint32_t row_item(uint32_t group, uint32_t i) { return group + 0x100u + 0x20u * i; }
static void call(uint32_t at, uint32_t a = 0, uint32_t b = 0, uint32_t c = 0) { cpu.gpr[1] = STACK; cpu.gpr[3] = a; cpu.gpr[4] = b; cpu.gpr[5] = c; const auto i = table.find(at); if (i == table.end()) stray("call", at); i->second(&cpu); drain(&cpu); point((uint32_t)cpu.gpr[1] == STACK, "the stack"); }

/* ---- the title ---- */
static void set_flag(uint32_t it, uint32_t b, bool on) { uint16_t v = vm_read16(it + 2); vm_write16(it + 2, (uint16_t)(on ? v | b : v & ~b)); }
static void select(uint32_t page)      /* 0046E348 */
{
    const uint32_t p = player_of(page); if (vm_read8(page + 0x13E) != vm_read8(U(page + A_GUNS) + 0x30)) vm_write8(p + P_GUN, (vm_read8(p + P_GUN) & 0xF0) | (vm_read8(U(page + A_GUNS) + 0x30) & 15));
    if (!vm_read8(page + 0x13F) || vm_read8(page + A_CHOSEN) || !(vm_read8(page + A_MAY) || vm_read8(page + 0x133))) return;
    vm_write8(page + A_CHOSEN, 1); const uint32_t row = vm_read8(U(page + A_CARS) + 0x30), car = row + 900; if (U(p + P_WANTS) != car) { cpu.gpr[3] = p; cpu.gpr[4] = car; cpu.gpr[5] = 0x1111111122222222ull; cpu.gpr[6] = 0x3333333344444400ull | row; const uint64_t sp = cpu.gpr[1]; cpu.gpr[1] = STACK - 0x1000; table[0x002B8214](&cpu); cpu.gpr[1] = sp; WF(page + 0x124, WAIT_S); }
    vm_write8(page + A_RUNS, 1); W(page + A_ROW, row);
}
template <uint32_t AT> static void stand_in(void* q)
{
    ppu_context* const c = (ppu_context*)q; const uint32_t a = (uint32_t)c->gpr[3], b = (uint32_t)c->gpr[4], d = (uint32_t)c->gpr[5]; uint64_t r = a;
    switch (AT) { default: break;
    case 0x005D8C24: r = row_item(a, b); break;
    case 0x005CE164: set_flag(a, b, d); break;
    case 0x005CE504: case 0x005D900C: break;
    case 0x005F1DB8: vm_write8(a + 0x30, (uint8_t)b); break;
    case 0x002B30FC: r = (int)b == s_only_one; break;
    case 0x002B8214: { W(a + 0x128, (uint32_t)(c->gpr[5] >> 32)); W(a + 0x12C, (uint32_t)c->gpr[5]); W(a + 0x130, (uint32_t)(c->gpr[6] >> 32)); W(a + 0x134, (uint32_t)c->gpr[6]); W(a + P_WANTS, b); break; }
    case TABLE_FN + 0x60: r = (a - PAGES_AT) / 0x1000u; break;
    case TABLE_FN + 0x20: sounds++; break;
    case 0x002C766C: for (uint32_t i = 0; i < 18; i++) if (vm_read8(P(i) + P_PAD) < 4 && U(P(i) + P_WANTS)) { W(P(i) + P_HAS, U(P(i) + P_WANTS)); W(P(i) + P_DRIVER, DRIVERS_AT + 0xA000u * i); W(DRIVERS_AT + 0xA000u * i + 8, 0x01B80000u); W(P(i) + P_STATE, 12); } W(LEVEL, LEVEL_AT); break;
    case 0x002C5EF0: for (uint32_t i = 0; i < 18; i++) if (vm_read32(STATE) == 9 && U(P(i) + P_STATE) > 8 && U(P(i) + P_WANTS) != U(P(i) + P_HAS)) W(P(i) + P_HAS, U(P(i) + P_WANTS)); break;      /* it loads */
    case 0x0046D05C: {
        const uint32_t page = a, p = player_of(page); vm_write8(page + A_MAY, 1); WF(page + 0x12C, 12); vm_write8(page + A_RUNS, 1); WF(page + 0x124, WAIT_S); vm_write8(page + 0x133, 0); vm_write8(page + 0x13F, 1); vm_write8(page + A_CHOSEN, 0); W(page + A_INPUT, 0x77);
        const uint32_t row = U(p + P_WANTS) - 900; vm_write8(U(page + A_CARS) + 0x30, (uint8_t)row); W(page + A_ROW, row); if (s_taken && (int)row + 900 == s_only_one) { W(page + A_ROW, 14); vm_write8(U(page + A_CARS) + 0x30, 14); vm_write8(page + A_CHOSEN, 0); }
        vm_write8(page + 0x13E, vm_read8(p + P_GUN) & 15); vm_write8(U(page + A_GUNS) + 0x30, vm_read8(p + P_GUN) & 15); set_flag(row_item(U(page + A_ROWS) + 4, 0), 4, false); set_flag(row_item(U(page + A_ROWS) + 4, 1), 4, false); break; }
    case 0x0046D920: {      /* without its choice of a place on the map */
        const uint32_t page = a, p = player_of(page), cars = U(page + A_CARS); if (vm_read8(page + A_RUNS)) { if (F(page + 0x124) <= 0.5f && vm_read8(cars + 0x30) != U(page + A_ROW)) vm_write8(cars + 0x30, (uint8_t)U(page + A_ROW));
            float s = F(page + 0x124) - (float)(dt / 1000); if (s < 0) s = 0; WF(page + 0x124, s);
            if (s <= 0) { if (U(p + P_WANTS) == vm_read8(cars + 0x30) + 900u) { vm_write8(page + A_RUNS, 0); s_respawned[vm_read8(p + P_PAD)] = true; } else { vm_write8(page + 0x133, 1); vm_write8(page + 0x13F, 1); select(page); } } }
        else { float s = F(page + 0x12C) - (float)(dt / 1000); WF(page + 0x12C, s < 0 ? 0 : s); if (s < 0) { vm_write8(cars + 0x30, 10); select(page); } } break; }
    case 0x0046E948: if (vm_read8(a + A_RUNS) && !vm_read8(a + A_CHOSEN) && vm_read8(a + A_MAY) && F(a + 0x124) > 0.5f) vm_write8(a + A_RUNS, 0); break;
    }
    c->gpr[3] = r;
}
template <uint32_t... AT> static void stand_ins() { ((title[AT] = stand_in<AT>), ...); }
static bool s_bare;      /* the title without us */
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { const auto i = table.find(a); if (i == table.end()) { printf("BAD  nobody at %08X\n", a); bad++; return nullptr; } return i->second; }
extern "C" void ppu_register_function(uint64_t a, void (*fn)(ppu_context*)) { table[(uint32_t)a] = (tm_ppu_fn)fn; }

/* ---- the player and his PC ---- */
static uint32_t s_dice = 1; static uint32_t dice(uint32_t n) { s_dice = s_dice * 1103515245u + 12345u; return (s_dice >> 16) % n; }
static void press(uint32_t page)      /* keys, stick and mouse: what they reach is the page's own functions and its lists. A list takes keys only while the page takes input (+4) and the row is not locked */
{
    if (dice(4) == 0 && vm_read8(page + A_RUNS)) call(0x0046E948, page);
    if (U(page + A_INPUT) && !vm_read8(page + A_RUNS)) { if (dice(3) == 0 && !flag_of(row_item(U(page + A_ROWS) + 4, 0), 4)) vm_write8(U(page + A_CARS) + 0x30, (uint8_t)dice(25)); if (dice(3) == 0 && !flag_of(row_item(U(page + A_ROWS) + 4, 1), 4)) vm_write8(U(page + A_GUNS) + 0x30, (uint8_t)dice(6)); }
    if (U(page + A_INPUT) && dice(20) == 0) { const uint32_t sp = (uint32_t)cpu.gpr[1]; select(page); cpu.gpr[1] = sp; }
}
static void frame() { g_time += dt; if (!s_bare) tm_lock_frame(&cpu); }
static void sit(uint32_t place, uint32_t pad, uint32_t car, uint32_t gun) { W(PERSONS + 4 * pad, P(place)); vm_write8(P(place) + P_PAD, (uint8_t)pad); vm_write8(P(place) + P_GUN, (uint8_t)gun); W(P(place) + P_WANTS, car); W(P(place) + P_STATE, 2); W(P(place) + P_HAS, 0); W(P(place) + P_DRIVER, 0); for (uint32_t i = 0; i < 4; i++) W(P(place) + P_LOOK + 4 * i, car * 16 + i); }
static uint32_t me(uint32_t pad = 0) { return U(PERSONS + 4 * pad); } static uint32_t car(uint32_t pad = 0) { return U(me(pad) + P_HAS); } static uint32_t gun(uint32_t pad = 0) { return vm_read8(me(pad) + P_GUN) & 15; }
static void room() { W(NET_STATE, 1); W(NET_TYPE, 1); W(CLIENT, s_host ? 3 : 6); W(STATE, 2); W(LEVEL, 0); vm_write8(MODE, 0); for (int i = 0; i < 20; i++) frame(); }
static void leave() { W(CLIENT, 0); W(NET_TYPE, 0); W(STATE, 0); W(LEVEL, 0); W(NUMBER, dice(65536) * 65536 + dice(65536)); for (int i = 0; i < 20; i++) frame(); }
static uint32_t s_made; static void start() { W(STATE, 8); frame(); call(0x002C766C, 0x01601000); s_made = car(); W(STATE, 9); for (int i = 0; i < 30; i++) { frame(); call(0x002C5EF0, LEVEL_AT); } }
static void finish() { W(STATE, 10); for (int i = 0; i < 30; i++) { frame(); call(0x002C5EF0, LEVEL_AT); } W(STATE, 12); frame(); W(LEVEL, 0); frame(); W(STATE, 2); for (int i = 0; i < 20; i++) frame(); }
static double die(uint32_t pad = 0, bool wild = true, std::vector<uint32_t>* trace = nullptr)      /* seconds until he drives again */
{
    const uint32_t p = me(pad), page = page_at(pad), d = U(p + P_DRIVER); W(d + 8, 0); s_respawned[pad] = false; call(0x0046D05C, page); double t = 0;
    while (!s_respawned[pad] && t < 60) { frame(); if (wild) press(page); call(0x0046D920, page); call(0x002C5EF0, LEVEL_AT); t += dt / 1000; if (trace) for (uint32_t a : { p + P_WANTS, p + P_HAS, p + P_GUN, page + A_RUNS, page + 0x130, page + 0x124, page + A_INPUT, U(page + A_CARS) + 0x30, U(page + A_GUNS) + 0x30, p + P_LOOK, p + 0x134, U(page + A_CAR_WORDS) + 0x24, TELL, NUMBER }) trace->push_back(U(a & ~3u)); }
    W(d + 8, 0x01B80000u); for (int i = 0; i < 5; i++) { frame(); call(0x002C5EF0, LEVEL_AT); } return t;
}
static void forget() { s_past.clear(); for (auto& k : s_kept) k = {}; for (auto& a : s_page) a = {}; s_on = s_room = s_said = false; s_wish = -1; }
static void begin(const char* name) { who = std::string(name) + ", " + std::to_string((int)(1000 / dt + 0.5)) + " a second"; forget(); s_only_one = 0; s_taken = false; for (uint32_t a = PLAYERS; a < PLAYERS + P_ROW * 18; a += 4) W(a, 0); for (uint32_t i = 0; i < 18; i++) vm_write8(P(i) + P_PAD, 0xFF); for (uint32_t i = 0; i < 4; i++) W(PERSONS + 4 * i, 0); vm_write8(MODE, 0); for (uint32_t i = 0; i < 25; i++) vm_write8(0x01609142 + i, 16); leave(); }
static bool shows(uint32_t pad, uint32_t c, uint32_t g) { const uint32_t a = page_at(pad); return vm_read8(U(a + A_CARS) + 0x30) + 900u == c && vm_read8(U(a + A_GUNS) + 0x30) == g; }
static void lives(uint32_t pad, uint32_t c, uint32_t g, int n) { for (int i = 0; i < n; i++) { const double t = die(pad); point(car(pad) == c, "his vehicle after a death", car(pad)); point(gun(pad) == g, "his sidearm after a death", gun(pad)); point(t < WAIT_S + 0.1 && t > WAIT_S - 0.1, "back when the countdown is over", t); point(shows(pad, c, g), "the page shows both"); point(U(U(page_at(pad) + A_CAR_WORDS) + 0x24) == own_words(0) && U(U(page_at(pad) + A_GUN_WORDS) + 0x24) == own_words(1), "the page says LOCKED"); } }

static void all()
{
    begin("host, lives, rounds, matches"); s_host = true; sit(3, 0, 905, 2); room(); vm_write8(AGAIN, 0); tm_lock_host(true); point(tm_lock_room(), "the page shows the choice"); frame(); point(tm_lock_record() == TM_LOCK_BIT && vm_read8(AGAIN) == 1, "it goes to the others");
    start(); point(car() == 905, "the first pick"); lives(0, 905, 2, 4); const uint32_t n1 = U(NUMBER);
    call(0x002C766C, 0x01601000); lives(0, 905, 2, 2);      /* a new round */
    W(me() + P_WANTS, 911); frame(); call(0x002C5EF0, LEVEL_AT); point(car() == 905 && U(me() + P_WANTS) == 905, "another vehicle in his record is put back", car()); vm_write8(me() + P_GUN, 5); call(0x002C5EF0, LEVEL_AT); point(gun() == 2, "another sidearm too", gun());
    tm_lock_host(false); frame(); lives(0, 905, 2, 1); point(tm_lock_record() == TM_LOCK_BIT, "a new choice waits for the room"); s_wish = -1;
    vm_write8(AGAIN, 0); finish(); point(U(NUMBER) != n1 && vm_read8(AGAIN) == 1, "a new number for the next match"); sit(3, 0, 911, 4); start(); point(car() == 911 && gun() == 4, "the next match: free pick", car()); lives(0, 911, 4, 3);
    finish(); tm_lock_host(false); frame(); point(!tm_lock_record(), "turned off in the room"); sit(3, 0, 900, 1); start(); int other = 0; for (int i = 0; i < 6; i++) { die(); other += car() != 900; } point(other > 0, "off: he can change again"); finish();

    begin("guest, late, away and back"); s_host = false; sit(5, 0, 902, 1); room(); tm_lock_record(TM_LOCK_BIT | 0x22); frame(); point(tm_lock_room(), "he sees it before he picks"); W(NUMBER, 0xABCD0001); start(); point(car() == 902, "the late comer has what he picked"); lives(0, 902, 1, 2);
    leave(); point(!tm_lock_room() && !tm_lock_record(), "nothing of it is left outside"); sit(9, 0, 917, 3); room(); tm_lock_record(TM_LOCK_BIT); W(NUMBER, 0xABCD0001); start(); point(car() == 902 && gun() == 1, "back in the same match: the first pick", car()); point(s_made == 902, "and the match is made with it at once", s_made); point(U(me() + P_LOOK) == 902 * 16, "with its look"); lives(0, 902, 1, 2);
    leave(); for (auto& k : s_kept) k = {}; s_past.clear(); load(); sit(2, 0, 903, 0); room(); tm_lock_record(TM_LOCK_BIT); W(NUMBER, 0xABCD0001); start(); point(car() == 902 && gun() == 1, "also after a new start of the program", car());
    leave(); sit(2, 0, 903, 0); room(); tm_lock_record(TM_LOCK_BIT); W(NUMBER, 0xABCD0002); start(); point(car() == 903 && gun() == 0, "another match: free pick", car()); lives(0, 903, 0, 1);

    begin("other locked rooms in between"); const auto enter = [](uint32_t number, uint32_t c, uint32_t g) { s_host = false; sit(4, 0, c, g); room(); tm_lock_record(TM_LOCK_BIT); W(NUMBER, number); start(); };
    enter(0x66660001, 905, 2); lives(0, 905, 2, 1); leave(); s_host = true; sit(0, 0, 901, 1); room(); tm_lock_host(true); frame(); W(NUMBER, 0x66660002); start(); point(car() == 901, "his own room: free pick", car()); lives(0, 901, 1, 1); leave();
    enter(0x66660001, 911, 4); point(car() == 905 && gun() == 2 && s_made == 905, "back in the first match after another locked one", car()); lives(0, 905, 2, 1); leave();
    for (uint32_t i = 0; i < 40; i++) { enter(0x66670000 + i, 900 + i % 25, i % 6); point(car() == 900 + i % 25 && gun() == i % 6, "each of forty others: free pick", car()); leave(); }
    for (int again = 0; again < 2; again++) { enter(0x66660001, 912, 3); point(car() == 905 && gun() == 2, again ? "and after a new start of the program" : "after forty others", car()); leave(); enter(0x66670007, 912, 3); point(car() == 907 && gun() == 1, "one of the forty, too", car()); leave(); for (auto& k : s_kept) k = {}; s_past.clear(); load(); }
    { const size_t n = s_past.size(); for (Past& o : s_past) o.at -= 90000; const Past keep = s_past.back(); for (auto& k : s_kept) k = {}; s_kept[0] = keep.k; save(0); s_past.clear(); load(); point(n == 42 && s_past.size() == 1, "what is older than a day is forgotten", (double)s_past.size()); }

    begin("the host leaves"); s_host = false; sit(1, 0, 908, 2); room(); tm_lock_record(TM_LOCK_BIT); W(NUMBER, 0x77770001); start(); lives(0, 908, 2, 1); s_host = true; W(CLIENT, 6); frame(); lives(0, 908, 2, 2); point(tm_lock_record() == TM_LOCK_BIT, "the new host says it to who comes"); point(U(NUMBER) == 0x77770001, "the number stays while they play");
    finish(); point(U(NUMBER) != 0x77770001 && tm_lock_room(), "the new host draws the number"); sit(1, 0, 906, 5); start(); point(car() == 906, "free pick", car()); lives(0, 906, 5, 1); finish();

    begin("turned on while a match runs"); s_host = false; sit(1, 0, 908, 2); room(); start(); tm_lock_record(TM_LOCK_BIT); frame(); { int o = 0; for (int i = 0; i < 6; i++) { die(); o += car() != 908; } point(o > 0, "the running match stays as it began"); }

    begin("a vehicle there is once"); s_host = false; s_only_one = 909; sit(4, 0, 909, 2); room(); tm_lock_record(TM_LOCK_BIT); W(NUMBER, 0x55550001); start(); lives(0, 909, 2, 2); s_taken = true; { const double t = die(0, false); point(t < 20, "he is not left waiting", t); point(car() == 914, "the title gives him another", car()); } s_taken = false; { const uint32_t c = car(), g = gun(); lives(0, c, g, 2); }

    /* he comes back into his match with another pick: 909 has a limit, by the title's count of who has it */
    const auto up = [](uint32_t place) { W(P(place) + P_STATE, 0); W(P(place) + P_WANTS, 0); };      /* his place is empty; the title's pointer to it stays */
    const auto holds = [](uint32_t place, uint32_t c, uint32_t side) { W(P(place) + P_WANTS, c); W(P(place) + P_HAS, c); W(P(place) + 0x50, side); W(P(place) + P_STATE, c ? 12 : 0); };
    const auto once = [&](const char* name, int most, uint8_t mode, std::vector<std::pair<uint32_t, uint32_t>> others, bool his) {
        begin(name); s_host = false; s_only_one = 909; vm_write8(0x01609142 + 9, (uint8_t)most); const auto go = [&](uint32_t place, uint32_t c, uint32_t g) { sit(place, 0, c, g); room(); vm_write8(MODE, mode); tm_lock_record(TM_LOCK_BIT); W(NUMBER, 0x55550002); start(); };
        go(4, 909, 2); lives(0, 909, 2, 1); up(4); leave(); for (uint32_t i = 0; i < others.size(); i++) holds(10 + i, others[i].first, others[i].second); go(6, 901, 3);
        point(car() == (his ? 909u : 901u) && s_made == car(), his ? "his vehicle is free: he has it again" : "somebody else has it: his new pick", car()); point(gun() == 2, "his first sidearm either way", gun()); lives(0, his ? 909 : 901, 2, 1); up(6); leave();
        for (uint32_t i = 0; i < others.size(); i++) holds(10 + i, 0, 0); go(5, 905, 1); point(car() == (his ? 909u : 901u) && gun() == 2, "and that is what he keeps", car()); };
    once("a limit, free", 1, 0, {}, true); once("a limit, others have other ones", 1, 0, { { 905, 0 }, { 910, 0 } }, true); once("a limit, taken", 1, 0, { { 909, 0 } }, false);
    once("two may have it, one has", 2, 0, { { 909, 0 } }, true); once("two may have it, two have", 2, 0, { { 909, 0 }, { 909, 0 } }, false); once("teams, the other side has one", 1, 4, { { 909, 1 } }, true); once("teams, his side has one", 1, 4, { { 909, 0 } }, false);

    /* the old host is gone before he could draw a number: the new one does it, whenever he becomes it, once */
    for (const int wait : { 0, 1, 100, 1000 }) { begin("the old host goes in the room"); s_host = false; sit(1, 0, 908, 2); room(); tm_lock_record(TM_LOCK_BIT); W(NUMBER, 0x77770001); start(); lives(0, 908, 2, 1); finish(); for (int i = 0; i < wait; i++) frame(); point(U(NUMBER) == 0x77770001, "a guest draws nothing");
        s_host = true; W(CLIENT, 6); vm_write8(AGAIN, 0); for (int i = 0; i < 5; i++) frame(); const uint32_t n = U(NUMBER); point(n != 0x77770001 && vm_read8(AGAIN) == 1 && tm_lock_room(), "the new host draws the number"); for (int i = 0; i < 300; i++) frame(); point(U(NUMBER) == n, "once");
        sit(1, 0, 906, 5); start(); point(car() == 906 && gun() == 5, "free pick", car()); lives(0, 906, 5, 1); point(U(NUMBER) == n, "not while they play"); }
    begin("the old host has drawn, then he goes"); s_host = false; sit(1, 0, 908, 2); room(); tm_lock_record(TM_LOCK_BIT); W(NUMBER, 0x77770001); start(); lives(0, 908, 2, 1); finish(); W(NUMBER, 0x77770002); for (int i = 0; i < 10; i++) frame(); s_host = true; W(CLIENT, 6); for (int i = 0; i < 100; i++) frame(); point(U(NUMBER) == 0x77770002, "one number is enough: others may play with it already", U(NUMBER)); sit(1, 0, 906, 5); start(); point(car() == 906, "free pick", car()); finish();
    begin("host of a room in which he has not played"); s_host = false; sit(1, 0, 908, 2); room(); tm_lock_record(TM_LOCK_BIT); W(NUMBER, 0x77770005); for (int i = 0; i < 10; i++) frame(); s_host = true; W(CLIENT, 6); for (int i = 0; i < 100; i++) frame(); point(U(NUMBER) == 0x77770005, "the match of the others keeps its number", U(NUMBER));

    begin("the title insists"); s_host = false; sit(4, 0, 901, 3); room(); tm_lock_record(TM_LOCK_BIT); start(); for (int i = 0; i < 40; i++) { W(me() + P_WANTS, 912); frame(); call(0x002C5EF0, LEVEL_AT); } point(car() == 912, "nobody hangs between two vehicles", car()); lives(0, 912, 3, 1);

    begin("two at one PC, and one who watches"); s_host = false; sit(6, 0, 904, 1); sit(7, 1, 913, 4); room(); tm_lock_record(TM_LOCK_BIT); start(); lives(1, 913, 4, 2); lives(0, 904, 1, 2); leave(); sit(6, 0, 904, 0x81); room(); tm_lock_record(TM_LOCK_BIT); start(); W(me() + P_WANTS, 910); frame(); call(0x002C5EF0, LEVEL_AT); point(U(me() + P_WANTS) == 910, "who watches is let alone");
    W(P(12) + P_WANTS, 907); W(P(12) + P_STATE, 12); W(P(12) + P_HAS, 906); frame(); call(0x002C5EF0, LEVEL_AT); point(U(P(12) + P_WANTS) == 907, "other people's records too");

    /* another controller: what is kept goes with him, once, and from nobody who sits there */
    const auto in = [](uint32_t number) { s_host = false; room(); tm_lock_record(TM_LOCK_BIT); W(NUMBER, number); start(); };
    begin("another controller"); sit(4, 0, 905, 2); in(0x88880001); lives(0, 905, 2, 1); up(4); leave(); sit(5, 1, 901, 3); in(0x88880001); point(car(1) == 905 && gun(1) == 2, "back on the second one: his first pick", car(1)); lives(1, 905, 2, 2); up(5); leave();
    sit(6, 3, 902, 4); in(0x88880001); point(car(3) == 905 && gun(3) == 2, "on the fourth", car(3)); up(6); leave(); for (auto& k : s_kept) k = {}; s_past.clear(); load(); sit(6, 0, 903, 0); in(0x88880001); point(car() == 905 && gun() == 2, "on the first again, after a new start of the program", car());
    up(6); leave(); sit(6, 2, 903, 0); in(0x88880002); point(car(2) == 903 && gun(2) == 0, "another match: free pick", car(2)); lives(2, 903, 0, 1); W(PERSONS, 0); up(6); leave(); sit(4, 0, 912, 1); sit(5, 1, 911, 4); in(0x88880001); point(car() == 905 && gun() == 2, "two now: who has his old place", car()); point(car(1) == 911 && gun(1) == 4, "the second one is new: free pick", car(1)); lives(1, 911, 4, 1); lives(0, 905, 2, 1);
    begin("two at one PC, other controllers"); sit(4, 0, 905, 2); sit(5, 1, 907, 3); in(0x88880003); lives(0, 905, 2, 1); lives(1, 907, 3, 1); up(4); up(5); leave(); sit(4, 1, 901, 0); sit(5, 0, 902, 1); in(0x88880003); point(car(0) == 905 && gun(0) == 2 && car(1) == 907 && gun(1) == 3, "both controllers have their own", car(0)); up(4); up(5); leave();
    sit(4, 2, 901, 0); sit(5, 3, 902, 1); in(0x88880003); point(car(2) == 905 && gun(2) == 2 && car(3) == 907 && gun(3) == 3, "on two others: each one of the two, none twice", car(3)); up(4); up(5); leave(); W(PERSONS + 12, 0); sit(4, 2, 901, 0); sit(5, 0, 902, 1); in(0x88880003); point(car(2) == 905 && car(0) == 907, "one stays, one moves", car(0)); up(4); up(5); leave();
    begin("who watches sits there, too"); sit(4, 0, 905, 2); in(0x88880004); lives(0, 905, 2, 1); up(4); leave(); sit(4, 0, 905, 0x82); sit(5, 1, 901, 3); in(0x88880004); point(car(1) == 901 && gun(1) == 3, "nothing is taken from him", car(1));

    /* one of the two files is gone */
    for (int i = 0; i < 3; i++) { begin("a file is deleted"); sit(4, 0, 905, 2); in(0x99990001 + i); lives(0, 905, 2, 1); up(4); leave(); if (i != 1) remove((s_root + "/lock.txt").c_str()); if (i) remove((s_root + "/dev_hdd0/home/00000001/lock.txt").c_str()); for (auto& k : s_kept) k = {}; s_past.clear(); load(); sit(4, 0, 901, 3); in(0x99990001 + i);
        point(i == 2 ? car() == 901 : car() == 905 && gun() == 2, i == 2 ? "both: it can not know" : i ? "the one beside the saves" : "lock.txt", car()); }

    begin("keys on the locked page"); s_host = false; sit(6, 0, 904, 1); room(); tm_lock_record(TM_LOCK_BIT); start(); { const uint32_t page = page_at(0), d = U(me() + P_DRIVER); W(d + 8, 0); s_respawned[0] = false; call(0x0046D05C, page); sounds = 0; for (int k = 0; k < 3; k++) { for (double t = 0; t < 400; t += dt) { frame(); call(0x0046E948, page); call(0x0046D920, page); } for (double t = 0; t < 300; t += dt) { frame(); call(0x0046D920, page); } } point(sounds == 2, "one sound for each press, however long, and none for what he held as he died", sounds); }

    /* OFF: what the title does, picture for picture */
    begin("off"); std::vector<uint32_t> with, without; for (int k = 0; k < 2; k++) { s_bare = k; auto ours = table; if (k) table = title; auto& t = k ? without : with; s_dice = 77; begin("off"); s_dice = 77; s_host = true; sit(3, 0, 905, 2); room(); W(NUMBER, 0x12340000); start(); for (int i = 0; i < 8; i++) die(0, true, &t); finish(); t.push_back(U(NUMBER)); if (k) table = ours; } s_bare = false;
    point(with == without && with.size() > 1000, "off: the same as the title without us", (double)with.size());
}

int main(int n, char** v)
{
    vm_base = (uint8_t*)VirtualAlloc(nullptr, MEMORY, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); if (!vm_base) return 2; s_root = std::string(n > 1 ? v[1] : ".") + "/lock_test_saves"; for (const char* d : { "", "/dev_hdd0", "/dev_hdd0/home", "/dev_hdd0/home/00000001" }) CreateDirectoryA((s_root + d).c_str(), nullptr); _putenv_s("PS3_GAMEDATA_ROOT", s_root.c_str()); (void)!freopen("NUL", "w", stderr);
    stand_ins<0x005D8C24, 0x005CE164, 0x005CE504, 0x005D900C, 0x005F1DB8, 0x002B30FC, 0x002B8214, TABLE_FN + 0x60, TABLE_FN + 0x20, 0x002C766C, 0x002C5EF0, 0x0046D05C, 0x0046D920, 0x0046E948>(); table = title;
    W(PAGE + 0x60, 0x01A10000); W(0x01A10000, TABLE_FN + 0x60); W(SOUND, 0x01A20000); W(0x01A20000, 0x01A20100); W(0x01A20120, 0x01A20200); W(0x01A20200, TABLE_FN + 0x20);
    for (uint32_t i = 0; i < 4; i++) { const uint32_t a = page_at(i), at = a + 0x200; W(a, PAGE); uint32_t k = 0; for (uint32_t o : { A_ITEMS, A_BOX, A_ROWS, A_CAR_WORDS, A_CARS, A_GUN_WORDS, A_GUNS, A_KEYS }) W(a + o, 0x01D10000u + i * 0x10000u + 0x1000u * k++); (void)at; for (uint32_t o : { A_CAR_WORDS, A_GUN_WORDS }) W(U(a + o) + 0x24, 0x01A30000); }
    for (double f : { 60.0, 120.0, 240.0 }) { dt = 1000 / f; all(); }
    printf("%d points, %s\n", points, bad ? "WRONG" : "ALL RIGHT"); return bad ? 1 : 0;
}
