// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ELECTRIC CAGE without the game: src/tm_cage.cpp itself on a made-up memory, a match from the room to the room, at 60, 120 and 240 pictures a second. The title's functions are stand-ins that write down who called them.
 * tests\cage\bench.bat runs it after the clock's bench. */
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <map>
#include <string>
#include <vector>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "ppu_recomp.h"
static int64_t g_time = 5000000; static int64_t tm_cage_test_clock() { return g_time / 1000; }      /* microseconds -> ms */
#define TM_CAGE_TEST_CLOCK tm_cage_test_clock
[[noreturn]] static void stray(const char* what, uint64_t a) { printf("BAD  %s at %llX\n", what, (unsigned long long)a); exit(2); }
extern "C" {
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = 0x7F800000u, ppu_hle_inject_base = 0xD0000000u; uint32_t g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
uint8_t  (vm_read8)(uint64_t a)  { stray("read", a); }  uint16_t (vm_read16)(uint64_t a) { stray("read", a); }  uint32_t (vm_read32)(uint64_t a) { stray("read", a); }  uint64_t (vm_read64)(uint64_t a) { stray("read", a); }
void (vm_write8)(uint64_t a, uint8_t)   { stray("write", a); }  void (vm_write16)(uint64_t a, uint16_t) { stray("write", a); }  void (vm_write32)(uint64_t a, uint32_t) { stray("write", a); }  void (vm_write64)(uint64_t a, uint64_t) { stray("write", a); }
uint64_t ppu_timebase_now(void) { return 1; }
}
#include "../../src/tm_cage.cpp"

static bool s_host = true, s_watcher; static int s_followed = -1, s_way = 0; static ppu_context cpu; static int bad, points; static std::string who_is_it; static np_vlan_side_fn s_hear; static int s_sent;
bool tm_net_own(void) { return s_host; } bool tm_net_host(uint8_t ip[4]) { static const uint8_t h[4] = { 10, 77, 0, 1 }; memcpy(ip, h, 4); return true; }
bool tm_watching(void) { return s_watcher; } bool tm_watch_view(void) { return s_watcher; } bool tm_watches(uint32_t p) { return s_watcher && !p; }
static bool s_menu; bool tm_match_menu(void) { return s_menu; }
namespace tm_watch_in { int followed() { return s_followed; } int way() { return s_way; } int my_place() { return 0; } }
#include "../../src/tm_gamefile.h"
extern const tm_gameface* const g_tm_gameface = nullptr; static int s_put_back; static bool s_to_area; static std::vector<double> s_put_at; static double s_at; static bool s_looked_at; bool tm_cage_seen(float, float, float) { return s_looked_at; } void tm_cage_places_hook() {} void tm_cage_places_tick(ppu_context*) {} bool tm_cage_places_put(ppu_context*, uint32_t i) { s_put_back++; s_put_at.push_back(s_at); float b[4] = { 0, 0, 1500, 1500 }; if (s_to_area) tm_cage_zone(b, nullptr); wf(vehicle(i) + 0x7040, (b[0] + b[1]) / 2); wf(vehicle(i) + 0x7044, (b[2] + b[3]) / 2); return true; }
extern "C" { int np_vlan_side(const uint8_t*, const void*, uint32_t) { s_sent++; return 1; } void np_vlan_side_to(uint8_t, np_vlan_side_fn f) { s_hear = f; } int np_vlan_quality(const uint8_t*, np_vlan_quality_t*) { return 0; } }

static constexpr uint32_t MEMORY = 0x02000000u, STACK = 0x01F00000u, FAR_AT = 0x7F400000u, FAR_SIZE = 0x400000u, LEVEL_AT = 0x01E00000u, VOICE_LINES = 0;
static std::map<uint32_t, tm_ppu_fn> table; static std::map<uint32_t, int> calls; static std::vector<std::pair<double, uint32_t>> voices; static double s_lost[TM_DRIVERS]; static bool s_walls, s_red; static uint32_t s_wall_event; static int s_gap_bad;
static void w32(uint32_t a, uint32_t v) { vm_write32(a, v); } static uint32_t P(uint32_t i) { return player(i); } static uint32_t C(uint32_t i) { return driver_of(i); } static uint32_t V(uint32_t i) { return 0x01C00000u + i * 0x8000u; }
static void point(bool ok, const char* what, double got = 0) { points++; if (!ok) { bad++; printf("BAD  %s: %s (%.3f)\n", who_is_it.c_str(), what, got); } }
template <uint32_t AT> static void stand_in(void* p)
{
    ppu_context* const c = (ppu_context*)p; calls[AT]++; const uint32_t a = (uint32_t)c->gpr[3], b = (uint32_t)c->gpr[4]; uint64_t r = 0; const bool cage_bit = vm_read8(0x016519EC) >> 3 & 1;
    switch (AT) { default: break;
    case 0x002C766C: point(cage_bit == s_red, "the bit while the level is made", cage_bit); w32(LEVEL, LEVEL_AT); w32(LEVEL_AT + 0x1D20, 0); w32(0x01609104, LEVEL_AT); vm_write8(LEVEL_AT + 0x231C, 0); break;
    case 0x002C7FC8: point(cage_bit == s_red, "the bit when it is loaded", cage_bit); break;
    case 0x002C5EF0: if (vm_read32(STATE) < 10 && cage_bit != s_red) s_gap_bad++; tm_cage_updated(); if (vm_read8(0x016519EC) >> 3 & 1) s_gap_bad++; w32(LEVEL_AT + 0x1D20, vm_read32(LEVEL_AT + 0x1D20) + 1); if (vm_read32(STATE) == 9 && s_wall_event == 99) { w32(STATE, 10); vm_write8(0x01651A54, vm_read8(0x016519EC)); s_wall_event = 0; } break;
    case 0x0010E840: if (cage_bit && s_red && vm_read32(STATE) == 9) s_gap_bad++; break;
    case 0x00181A78: s_walls = true; s_wall_event = vm_read32(0x00F37F54); point(vm_read8(0x00F3C4CA) == 1, "the wall without a HUD"); calls[(uint32_t)c->gpr[5] == GREEN ? 1 : (uint32_t)c->gpr[5] == RED ? 2 : 3]++; break;
    case 0x00623B88: voices.push_back({ s_at, b }); break;
    case 0x001BADD8: { const uint32_t i = (uint32_t)c->gpr[7]; const float f = (float)c->fpr[1]; s_lost[i] += f; const float h = vm_f32(a + V_HEALTH) - f; wf(a + V_HEALTH, h < 0 ? 0 : h); point((int64_t)c->gpr[5] == -2 && c->gpr[6] == a && c->gpr[8] == i, "whose loss"); break; }
    case 0x0025773C: r = s_host; break;
    case 0x0017F8C0: if (look(0).lives) { const uint32_t n = vm_read32(RING + 0x60) + 0xF; vm_write8(n, look(0).in ? vm_read8(n) & 0x7F : vm_read8(n) | 0x80); }      /* the gauge; with a dead driver the title leaves it as it is */
        if (!look(0).in && s_man[0].used >= grace() && look(0).lives) { vm_write8(0x00FBB108, 3); wf(0x0190AE20, 1); } else if (look(0).lives && vm_read8(0x00FBB108)) { vm_write8(0x00FBB108, 0); wf(0x0190AE20, 0); } break;      /* the red picture */
    case 0x000DDB10: vm_write8(a + 0x34, 0); break;
    case 0x005460B0: r = 7; break;
    case 0x005429BC: r = LEVEL_AT + 0x8000; break;
    case 0x000678F0: wf(vm_read32(a + V_NODE) + 0x40, 0); wf(vm_read32(a + V_NODE) + 0x44, 1500); break;
    }
    c->gpr[3] = r;
}
template <uint32_t... AT> static void stand_ins() { ((table[AT] = stand_in<AT>), ...); }
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { const auto i = table.find(a); if (i == table.end()) { printf("BAD  nobody at %08X\n", a); bad++; return nullptr; } return i->second; }
extern "C" void ppu_register_function(uint64_t a, void (*fn)(ppu_context*)) { table[(uint32_t)a] = (tm_ppu_fn)fn; }
static void call(uint32_t at, uint32_t a = 0, uint32_t b = 0) { cpu.gpr[1] = STACK; cpu.gpr[3] = a; cpu.gpr[4] = b; table[at](&cpu); drain(&cpu); point((uint32_t)cpu.gpr[1] == STACK, "the stack"); }
static void put(uint32_t i, float x, float y) { wf(V(i) + 0x7040, x); wf(V(i) + 0x7044, y); }
static void car(uint32_t i, bool there) { w32(V(i) + 0x4CE0, there ? 0x40000000u : 0); if (there) wf(V(i) + V_HEALTH, 150); }
static void who(uint32_t i, uint32_t w) { w32(P(i) + P_CAR, C(i)); vm_write8(P(i) + P_VEHICLE, (uint8_t)i); w32(P(i) + P_STATE, 12); w32(C(i) + C_WHO, w); w32(C(i) + 0x951C, i); w32(0x012BB0F0 + 4 * i, V(i)); w32(V(i) + V_NODE, V(i) + 0x7000); w32(V(i) + V_LOADED, 4); w32(V(i) + 0x41F0, C(i)); vm_write8(V(i) + 0x94, 1); wf(V(i) + V_MOST, 150); w32(V(i), V(i) + 0x7800); w32(V(i) + 0x7964, V(i) + 0x7A00); w32(V(i) + 0x7A00, 0x00001000); car(i, true); }
static int s_rate = 60;
static void pictures(double seconds) { for (int n = (int)(seconds * s_rate + 0.5); n > 0; n--) { g_time += 1000000 / s_rate; s_at += 1.0 / s_rate; tm_cage_frame(&cpu); if (vm_read32(LEVEL)) { call(0x002C5EF0, LEVEL_AT); call(0x0010E840, 0, 0); } } }
static int said(uint32_t line) { int n = 0; for (auto& v : voices) n += v.second == line; return n; }
static double when(uint32_t line) { for (auto& v : voices) if (v.second == line) return v.first; return -1; }
static void setup() {
    memset(vm_base, 0, MEMORY); memset(vm_base + FAR_AT, 0, FAR_SIZE); static const short M[10][4] = { { -137, 292, 940, 2317 }, { -95, 889, -901, 172 }, { -167, 461, 1504, 2334 }, { -2600, -1584, 1668, 3032 }, { -386, 704, -1985, -803 }, { -2600, -1584, -2857, -1245 }, { -596, 128, -840, 5 }, { -96, 335, 956, 2268 }, { -1393, -1065, -195, 629 }, { -591, -365, -2078, -707 } };
    for (int a = 0; a < 10; a++) { for (int k = 0; k < 4; k++) { wf(0x00F40F70 + 16 * a + 4 * k, M[a][k]); if (a < 8) wf(0x00F41010 + 16 * a + 4 * k, M[a][k] + 5); } wf(0x00F421A0 + 0x28 * 4 + 4 * a, 100.f + a); wf(0x00F421A0 + 0x28 * 7 + 4 * a, 200.f + a); }
    w32(0x00F37F54, ~0u); vm_write8(0x00F3C4CA, 1); w32(ME, P(0)); vm_write8(P(0) + 0x174, 0); w32(RING + 0x94, 1); for (uint32_t i = 0; i < TM_DRIVERS; i++) w32(0x012BB0F0 + 4 * i, 0);
    for (uint32_t i = 0; i < 4; i++) w32(RING + 0x58 + 4 * i, LEVEL_AT + 0x9000 + 0x100 * i); for (uint32_t c = 0; c < TM_PLACES; c++) w32(CLIENTS + c * 0xE8, ~0u); w32(CLIENTS + 0xE8, 1); strcpy((char*)vm_base + CLIENTS + 0xE8 + 0x10, "10.77.0.2");
}
static void start(uint32_t map, uint32_t number, bool late = false) { vm_write8(0x016519D7, (uint8_t)map); w32(0x0121B620, map); w32(0x01651A1C, number); if (!late) w32(STATE, 5); w32(CLIENT, 6); s_red = tm_cage_on() && tm_cage_map(map); call(0x002C766C, LEVEL_AT); who(0, 0x11); who(1, 0x21); who(2, 0x12); vm_write8(P(0) + 0x174, 0); for (uint32_t i : { 0u, 1u, 2u }) put(i, 0, 1500); call(0x002C7FC8, LEVEL_AT); if (!late) { pictures(8); w32(STATE, 8); pictures(3); w32(STATE, 9); } vm_write8(LEVEL_AT + 0x231C, 1); }
/* 17 computer drivers behind the ring, 20 moves a map: they drive the shortest way in at `speed` ft a second (0: stuck where they are; looked: people look at all of them). Who is inside 25 s behind each move, and how many are set down within one second: only who is stuck, never one who drives. */
static void company(uint32_t map, float speed, bool looked_at = false)
{
    s_looked_at = looked_at; bool early = false;
    s_to_area = true; s_red = true; vm_write8(0x016519EC, 0x8B); pictures(.1); start(map, 0x4711 + map); put(0, 0, 1500); for (uint32_t i = 2; i < 18; i++) { who(i, 0x12); put(i, (float)i, 1500); } who(1, 0x12); put(1, 30, 1500);
    s_put_at.clear(); int step = s_clock.step; double moved = -1; bool looked = true; int least = 99, far_out = 0;
    for (int n = 0; s_clock.step < 20 && n < 1300 * s_rate; n++) {
        const size_t had = s_put_at.size(); pictures(1.0 / s_rate); early |= s_put_at.size() > had && moved >= 0 && s_at - moved < 6.9; float b[4]; tm_cage_zone(b, nullptr); if (s_clock.step != step) { point(looked, "the area stood for 25 s"); step = s_clock.step; moved = s_at; looked = false; }
        for (uint32_t i = 1; i < 18; i++) { const float x = vm_f32(V(i) + 0x7040), y = vm_f32(V(i) + 0x7044), tx = std::clamp(x, b[0] + 40, b[1] - 40) - x, ty = std::clamp(y, b[2] + 40, b[3] - 40) - y, d = std::sqrt(tx * tx + ty * ty); if (d > 5 && speed) put(i, x + tx / d * speed / s_rate, y + ty / d * speed / s_rate); }
        if (!looked && s_at - moved >= 25) { looked = true; int in = 0; for (uint32_t i = 1; i < 18; i++) { const Seen s = look(i); if (s.in) in++; else if (feet_outside(s) > 300) far_out++; } least = std::min(least, in); }
    }
    int most = 0; double shortest = 99; for (size_t i = 0; i < s_put_at.size(); i++) { int n = 0; for (size_t j = i; j < s_put_at.size() && s_put_at[j] < s_put_at[i] + 1; j++) n++; most = std::max(most, n); if (i) shortest = std::min(shortest, s_put_at[i] - s_put_at[i - 1]); }
    printf("   map %u, bots at %3.0f ft/s, 20 moves: at least %d of 17 inside 25 s behind a move, %d set down in all, most in one second %d, shortest gap %.2f s\n", map, speed, least, (int)s_put_at.size(), most, shortest);
    if (speed) point(s_put_at.empty(), "who drives is left to drive", (double)s_put_at.size()); else if (!looked_at) point(!far_out && least >= 16, "25 s behind a move who was stuck is inside", least); if (!looked_at) point(!early, "nobody is set down before he has stood for seven seconds"); else point(least < 13, "who is looked at waits longer", least); s_looked_at = false; point(most <= 2 && shortest > .79, "one behind the other", shortest);
    s_to_area = false; for (uint32_t i = 3; i < 18; i++) w32(C(i) + C_WHO, 0); w32(LEVEL, 0); w32(STATE, 2); w32(CLIENT, 3); vm_write8(0x016519EC, 0x83); pictures(.5);
}
static void leave() { w32(LEVEL, 0); w32(STATE, 2); w32(CLIENT, 3); pictures(0.5); }

int main()
{
    vm_base = (uint8_t*)VirtualAlloc(nullptr, 0x7F800000u, MEM_RESERVE, PAGE_NOACCESS); VirtualAlloc(vm_base, MEMORY, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(vm_base + FAR_AT, FAR_SIZE, MEM_COMMIT, PAGE_READWRITE); _putenv("TM_CAGE=1"); freopen("NUL", "w", stderr);
    for (int rate : { 60, 120, 240 }) {
        s_rate = rate; who_is_it = std::to_string(rate) + " a second"; voices.clear(); for (double& l : s_lost) l = 0; s_gap_bad = 0; s_sent = 0; s_host = true; s_watcher = false; table.clear(); calls.clear(); s_put_back = 0;
        stand_ins<0x002C766C, 0x002C7FC8, 0x002C5EF0, 0x0010E840, 0x00181A78, 0x00623B88, 0x001BADD8, 0x0025773C, 0x005460B0, 0x005429BC, 0x000678F0, 0x00678790, 0x00678928, 0x00628878, 0x00605734, 0x0017F8C0, 0x000DDB10, 0x00001000>(); setup();
        hook(CREATED, s_created, created); hook(STARTED, s_started, started); hook(PICTURE, s_picture, picture); hook(VIEW, s_view, view);      /* tm_cage_frame does it once only */
        static bool first = true; if (first) { first = false; auto keep = table; tm_cage_frame(&cpu); table = keep; s_created = stand_in<0x002C766C>; s_started = stand_in<0x002C7FC8>; s_picture = stand_in<0x002C5EF0>; s_view = stand_in<0x0010E840>; }
        w32(CLIENT, 3); w32(STATE, 2); vm_write8(0x016519D7, 4); vm_write8(0x016519EC, 0x83); pictures(0.1); point(tm_cage_on() && vm_read8(0x016519EC) == 0x8B && vm_read8(0x01653B7C) == 1, "TM_CAGE makes a cage of the room", vm_read8(0x016519EC));

        /* a match: 20 s inside, then outside until dead, then a new life */
        _putenv("TM_CAGE_STAYS=70"); s_clock.whole = 70000; start(4, 0x1234567); point(tm_cage_zone(nullptr, nullptr) == 0, "the first area", tm_cage_zone(nullptr, nullptr)); s_at = 0; pictures(20); point(!s_lost[0] && voices.empty(), "inside nothing is lost or said", s_lost[0]); point(s_walls && s_wall_event == 2 && vm_read32(0x00F37F54) == ~0u, "the wall has the map's height", s_wall_event); point(calls[1] && !calls[2] && !calls[3], "a green wall");
        float left = 0, box[4]; const int64_t length = s_clock.length(0); tm_cage_zone(box, &left); point(fabs(left - (length / 1000.0 - 20)) < .1, "seconds left", left); point(box[0] == -137 && box[3] == 2317 && vm_f32(0x0120ADF0) == -137 && vm_f32(0x0120AE08) == 100, "the box");
        calls[1] = 0; put(0, 5000, 5000); put(1, 5000, 5000); put(2, 5000, 5000); const double out = s_at; pictures(11.5); point(!s_put_back, "a bot who stands has 12 s"); pictures(2); point(s_put_back == 1, "then it is put back", s_put_back); pictures(16); point(calls[2] && !calls[1], "a red wall outside"); point(!s_lost[0] && said(0x15F) == 1, "grace begins once", said(0x15F)); pictures(1);
        point(!said(0x15E) && said(0x15D) == 1 && said(0x15C) == 1 && fabs(when(0x15D) - out - 20) < .1 && fabs(when(0x15C) - out - 25) < .1, "10 and 5 seconds", when(0x15C) - out); point(said(0x15B) == 1, "the grace is over", said(0x15B)); const double before = s_lost[0]; pictures(10); point(vm_read8(0x00FBB108) == 3, "a red picture"); const auto gauge = [] { return vm_read8(vm_read32(RING + 0x60) + 0xF) >> 7 & 1; }; point(gauge(), "a gauge outside"); point(fabs(s_lost[0] - before - 120) < 1.3, "12 a second", s_lost[0] - before); point(!s_lost[1] && !s_lost[2], "nobody else loses anything here", s_lost[1]);
        { int n = 0; for (; n < 20 * s_rate && look(0).lives; n++) pictures(1.0 / s_rate); pictures(1.0 / s_rate); point(!gauge(), "the gauge goes with the driver, a picture later at most"); pictures(20 - (n + 1.0) / s_rate); } point(s_lost[0] > 149 && s_lost[0] < 151, "dead once", s_lost[0]); point(calls[0x001BADD8] > 100, "in small pieces"); pictures(200);
        point(said(MOVED) >= 3 && said(MOVED) == s_clock.step, "each move is said once", said(MOVED)); point(said(SOON) == s_clock.step || said(SOON) == s_clock.step + 1, "each move is announced", said(SOON)); const auto next = [] { for (const int n = s_clock.step; s_clock.step == n;) pictures(1.0 / s_rate); };
        car(0, false); pictures(4); point(!vm_read8(0x00FBB108) && !vm_read32(0x0190AE20), "no red picture when dead"); next(); car(0, true); const int g = said(0x15F); pictures(20); point(s_lost[0] < 151 && said(0x15F) == g + 1, "a new life has a grace of its own", s_lost[0]); { float used = s_man[0].used; point(fabs(used - 20) < .2, "its clock", used); point(fabs(vm_f32(0x0120B5F4) - 20) < .2, "and the title's gauge", vm_f32(0x0120B5F4)); }
        { const float used = s_man[0].used; point(gauge(), "a gauge for the new life"); s_menu = true; pictures(1.0 / s_rate); const int h = calls[0x0017F8C0]; pictures(3); point(!gauge() && calls[0x0017F8C0] == h, "with the menu open nothing of the ring is drawn"); point(fabs(s_man[0].used - used - 3) < .1, "and his time outside goes on", s_man[0].used - used); s_menu = false; pictures(.1); point(gauge() && calls[0x0017F8C0] > h, "it is back behind the menu"); }

        { pictures(5); wf(V(0) + V_HEALTH, 100000); next(); point(s_man[0].used < .1, "another area: the grace begins anew", s_man[0].used); const double l = s_lost[0]; pictures(29); point(s_lost[0] == l, "and 29 s cost nothing", s_lost[0] - l); pictures(3); point(s_lost[0] > l + 20 && s_lost[0] < l + 28, "then they do", s_lost[0] - l); }
        /* the host's rules say something else in the middle; the end */
        vm_write8(0x016519EC, 0x83); pictures(1); point(vm_read8(0x016519EC) == 0x8B && tm_cage_on(), "the match keeps its type", vm_read8(0x016519EC)); const int step = s_clock.step; s_wall_event = 99; pictures(0.02); s_wall_event = 99; call(0x002C5EF0, LEVEL_AT); point(vm_read32(STATE) == 10, "the match ends"); point(vm_read8(0x01651A54) >> 3 & 1, "the title's copy of the rules has the bit", vm_read8(0x01651A54));
        pictures(0.1); point(vm_read8(0x016519EC) == 0x83, "then the room's rules hold again", vm_read8(0x016519EC)); point(tm_cage_on(), "the results are still those of a cage"); vm_write8(0x016519EC, 0x8B); pictures(60); point(s_clock.step == step, "the ring stands during the results", s_clock.step - step); point(vm_read8(0x016519EC) == 0x8B, "and nobody touches the rules"); vm_write8(0x016519EC, 0x83);
        _putenv("TM_CAGE_STAYS="); s_clock.whole = 0; _putenv("TM_CAGE=1"); s_host = false; leave(); point(!tm_cage_on() && !vm_read8(LEVEL), "a Death Match in the same room: no cage left", tm_cage_on()); s_red = false; start(4, 5); const int w = calls[0x00181A78]; pictures(30); point(calls[0x00181A78] == w && !(vm_read8(0x016519EC) & 8), "no wall there"); leave();
        point(s_sent > 100, "the host has told it", s_sent);

        /* a guest who comes later, on Thrills: nothing until the host's word is there. His host watches the same. */
        vm_write8(0x016519EC, 0x8B); pictures(0.1); point(tm_cage_on(), "a guest's room follows the rules"); w32(STATE, 9); voices.clear(); for (double& l : s_lost) l = 0; s_walls = false; start(7, 0x777, true); put(0, 9000, 9000); pictures(1); point(tm_cage_zone(nullptr, nullptr) == -1 && !s_walls && voices.empty(), "late: no wall before the first word");
        uint8_t b[NP_SIDE_HEAD + 8] = {}; const uint8_t ip[4] = { 10, 77, 0, 1 }, other[4] = { 10, 77, 0, 9 }; uint8_t* const p = np_side_head(b, NP_VLAN_CAGE, NP_C_CLOCK, 1, 0x777); p[1] = 3; p[2] = 0xD0; p[3] = 0x90;      /* 250 s */ heard(other, b, sizeof b); pictures(0.1); point(tm_cage_zone(nullptr, nullptr) == -1, "a stranger's word is nothing"); np_side_head(b, NP_VLAN_CAGE, NP_C_CLOCK, 1, 0x778); heard(ip, b, sizeof b); pictures(0.1); point(tm_cage_zone(nullptr, nullptr) == -1, "nor that of another match"); np_side_head(b, NP_VLAN_CAGE, NP_C_CLOCK, 1, 0x777); heard(ip, b, sizeof b); pictures(9);
        int64_t t = s_clock.time(tm_cage_test_clock()); point(llabs(t - 259000) < 100, "the host's clock", (double)t); { int k = 0; int64_t sum = 0; while (sum + s_clock.length(k) <= t) sum += s_clock.length(k++); point(s_clock.step == k && tm_cage_zone(nullptr, nullptr) == k % 20 % 8, "his area", s_clock.step - k); } point(s_walls && s_wall_event == 8, "Thrills' wall", s_wall_event);
        /* he watches */
        s_watcher = true; s_followed = 1; put(1, 9000, 9000); pictures(0.1); calls[1] = calls[2] = 0; const int h = calls[0x0017F8C0]; pictures(200); point(calls[2] && !calls[1] && !s_lost[0], "who watches loses nothing and sees his wall", s_lost[0]); point(calls[0x0017F8C0] == h, "and has no HUD of it"); s_way = FREE; calls[2] = 0; pictures(1); point(calls[1] && !calls[2], "a free camera: green"); s_watcher = false; s_way = 0;
        point(!s_gap_bad, "the bit is there and away where it must be", s_gap_bad); vm_write8(0x016519EC, 0x83); leave(); s_host = true;
        if (rate == 60) for (uint32_t map : { 4u, 7u }) { company(map, 0); company(map, 0, true); company(map, 120); }
    }
    printf("ring_test: %d points, %d bad\n%s\n", points, bad, bad ? "NOT RIGHT" : "ALL RIGHT"); return bad != 0;
}
