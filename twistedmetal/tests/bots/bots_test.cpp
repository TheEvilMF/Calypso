// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Rooms and matches with bots on the title's own functions, without the game: see bots_test.py. */
#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "recomp/ppu_recomp.h"
static constexpr uint32_t MEMORY = 0x02000000u, STACK = 0x01F00000u, FAR_AT = 0x7F400000u, FAR_SIZE = 0x400000u;      /* FAR: the tables that moved for 18 cars (src/tm_eighteen.h) */
[[noreturn]] static void stray(const char* what, uint64_t a) { printf("BAD  %s at %llX\n", what, (unsigned long long)a); exit(2); }
extern "C" {
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = 0x7F800000u, ppu_hle_inject_base = 0xD0000000u;
uint32_t g_barrier_sync_watch, g_null_sweep_hi; const unsigned char* g_spu_coh_bits; PPU_THREAD_LOCAL void (*g_trampoline_fn)(void*);
uint8_t  (vm_read8)(uint64_t a)  { stray("read", a); }
uint16_t (vm_read16)(uint64_t a) { stray("read", a); }
uint32_t (vm_read32)(uint64_t a) { stray("read", a); }
uint64_t (vm_read64)(uint64_t a) { stray("read", a); }
void (vm_write8)(uint64_t a, uint8_t)   { stray("write", a); }
void (vm_write16)(uint64_t a, uint16_t) { stray("write", a); }
void (vm_write32)(uint64_t a, uint32_t) { stray("write", a); }
void (vm_write64)(uint64_t a, uint64_t) { stray("write", a); }
void ps3_indirect_call(ppu_context* c);
uint64_t ppu_timebase_now(void) { static uint64_t t = 1; return t = t * 1103515245 + 12345; }
}
static void stand_in(uint32_t at, ppu_context* c);
void tm_score_bot(ppu_context*); void tm_score_bot_list(ppu_context*); void tm_score_bot_lives(ppu_context*); void tm_bots_frame(ppu_context*, uint32_t); void tm_bot_car(ppu_context*);
#include "ours.inc"
uint32_t tm_newcars_n = 0; uint32_t tm_newcar_type(uint32_t) { return 0; }
const TmNewCar* tm_newcar(uint32_t) { return nullptr; }
bool tm_newcar_there(uint32_t) { return false; }
int tm_balance_room() { return 0; }
bool tm_watches(uint32_t) { return false; } void tm_watch_page(ppu_context*, uint32_t) {} void tm_room_name(ppu_context*, uint32_t) {} int tm_watch_alone(void) { return -1; } void tm_watch_bots(ppu_context*, uint32_t) {} void tm_watch_bots_cage(ppu_context*, uint32_t) {} void tm_door_head(ppu_context*, uint32_t) {} bool tm_newcar_may(uint32_t) { return true; }
#include "teams.inc"      /* the lists of the teams with more than 16 rows, out of src/tm_eighteen_pages.cpp */
void tm_e18_side_2A970C(ppu_context*) {} void tm_e18_side_2A97E0(ppu_context*) {}      /* nobody only watches here */
void tm_balance_host(int) {}
void tm_e18_test_fire(ppu_context*, uint32_t) {}
void tm_bots_direct(ppu_context*, uint32_t) {} void tm_bots_thought(uint32_t) {} bool tm_bots_drives_in(uint32_t) { return true; } void tm_bots_head_before(ppu_context*, uint32_t) {} void tm_bots_head_after(ppu_context*, uint32_t) {}      /* tests/bots/director_test.cpp, head_test.cpp */
bool tm_cage_on() { return false; } int tm_cage_zone(float*, float*) { return -1; } uint32_t tm_cage_word(int) { return 0; }      /* no ELECTRIC CAGE here */
void tm_cage_page_built(uint32_t) {} void tm_cage_page_before(ppu_context*, uint32_t) {} void tm_cage_page_as_dm(uint32_t) {} void tm_cage_page_back(ppu_context*, uint32_t) {} bool tm_cage_page_chosen(uint32_t) { return false; }
void tm_cage_page_filled(ppu_context*, uint32_t, uint32_t) {} void tm_cage_page_taken(ppu_context*, uint32_t, bool) {} void tm_cage_page_head(uint32_t) {} void tm_cage_page_host() {}
bool tm_sky_rows_room() { return false; } uint32_t tm_sky_label(int) { return 0; } uint32_t tm_sky_value(int, int) { return 0; } uint32_t tm_sky_hint(int) { return 0; } uint8_t tm_sky_room() { return 0; } void tm_sky_host(uint8_t) {} void tm_sky_behind(uint32_t, uint32_t, uint8_t, int) {}      /* no weather here */
bool tm_lock_room() { return false; } void tm_lock_host(bool) {} uint32_t tm_lock_word(int) { return 0; } void tm_lock_head(ppu_context*, uint32_t) {}      /* tm_lock.cpp: tests/lock */

static constexpr uint32_t CARS_AT = 0x01C00000u, V_SIZE = 0x8000u, AI_AT = 0x01D00000u, AI_SIZE = 0x9000u, ROOM_OBJECT = 0x01E00000u, SCORES = 0x015FB624u, SHARED = 0x01608280u;
static ppu_context cpu; static bool host, over; static std::vector<uint8_t> image; static int bad, points, s_many; static uint32_t seats = 15;      /* places for drivers in the room that is played: 15 as ever, or 18 */ static std::string who_is_it;
static uint32_t r32(uint32_t a) { return vm_read32(a); }
static void w32(uint32_t a, uint32_t v) { vm_write32(a, v); }
static void wf(uint32_t a, float f) { uint32_t w; memcpy(&w, &f, 4); vm_write32(a, w); }
static uint32_t P(uint32_t i) { return PLAYERS + i * P_SIZE; }
static uint32_t C(uint32_t i) { return CAR + i * C_SIZE; }
static uint32_t V(uint32_t i) { return CARS_AT + i * V_SIZE; }
extern "C" void ps3_indirect_call(ppu_context* c) { const auto f = ppu_lookup_function((uint32_t)c->ctr); f(c); }
static void stand_in(uint32_t at, ppu_context* c)
{
    const uint32_t i = ((uint32_t)c->gpr[3] - PLAYERS) / P_SIZE; uint64_t r = 0;
    if (at == 0x25773C || at == 0x2543E8) r = host;
    else if (at == 0x2A5D90 && (uint32_t)c->gpr[4] == 10) over = true, w32(STATE, 10);
    else if (at == 0x2B897C || at == 0x2B8784) r = i < TM_DRIVERS && r32(0x012BB0F0 + 4 * i) ? V(i) : 0;
    c->gpr[3] = r;
}
static uint32_t call(void (*fn)(ppu_context*), uint32_t a = 0, uint32_t b = 0, uint32_t d = 0, uint32_t e = 0) { cpu.gpr[1] = STACK; cpu.gpr[3] = a; cpu.gpr[4] = b; cpu.gpr[5] = d; cpu.gpr[6] = e; fn(&cpu); drain(&cpu); return (uint32_t)cpu.gpr[3]; }
static void point(bool ok, const char* what, int got = 0) { points++; if (!ok) { bad++; printf("BAD  %s: %s (%d)\n", who_is_it.c_str(), what, got); } }

static void person(uint32_t i, uint32_t side) { vm_write8(OWNER + i, (uint8_t)i); w32(P(i) + 0x4C, i); w32(P(i) + P_SIDE, side); w32(P(i) + P_STATE, 5); w32(P(i) + P_CAR, C(i)); w32(C(i) + C_WHO, i ? 0x21 : 0x11); w32(C(i) + 0x951C, i); }
static void car(uint32_t i) { w32(0x012BB0F0 + 4 * i, V(i)); w32(V(i) + 8, V(i) + 0x7000); w32(V(i) + 0x8C, 4); w32(V(i) + 0x4CE0, 0x40000000); w32(V(i) + 0x68, 905); w32(V(i) + 0x41F0, C(i)); vm_write8(V(i) + 0x4F54, (uint8_t)i); wf(V(i) + 0x7040, 10.f * i); }
static void frame(int n = 1) { static uint32_t clock; while (n--) { tm_bots_frame(&cpu, 2); if (r32(STATE) == 9) { float t; clock = r32(0x016519E8); memcpy(&t, &clock, 4); wf(0x016519E8, t + 1 / 30.f); call(func_002C40F0, ROOM_OBJECT); } else if (r32(STATE) == 2) call(func_002A92C4, SHARED); } }
struct Count { int people, bots; };
static Count count(uint32_t side, bool alive = false) { Count n = {}; for (uint32_t i = 0; i < seats; i++) if (r32(P(i) + P_STATE) && r32(P(i) + P_SIDE) == side) { const uint32_t d = driver(i); if (alive && d & 4) continue; n.people += d & 1; n.bots += (d & 3) == 2; } return n; }
static void out(uint32_t i) { w32(C(i) + C_WHO, driver(i) | 4); w32(0x012BB0F0 + 4 * i, 0); }
static void bot(uint32_t i) { cpu.gpr[1] = STACK; cpu.gpr[26] = i; cpu.gpr[28] = P(i); tm_bot_car(&cpu); w32(P(i) + P_CAR, C(i)); w32(P(i) + P_STATE, 12); w32(C(i) + C_WHO, 0x12); w32(C(i) + 0x951C, i); w32(P(i) + 0x4C, i); car(i); }

/* Who is in the match (on this side; 2: any), the bots first: when no person is left the title ends it, with bots or without (0x2C44DC). */
static std::vector<uint32_t> there(uint32_t side) { std::vector<uint32_t> of; for (uint32_t who : { 2u, 1u }) for (uint32_t i = 0; i < seats; i++) if (driver(i) & who && r32(P(i) + P_STATE) == 12 && (side > 1 || r32(P(i) + P_SIDE) == side)) of.push_back(i); return of; }

/* A room from its start to the match. sides: what the people chose, one figure each; 2 = nothing yet. */
static void match(int mode, const char* chosen, int bots)
{
    static const char* const NAME[] = { "DEATHMATCH", "LAST MAN STANDING", "HUNTED", "TEAM DEATHMATCH", "TEAM LAST MAN STANDING", "TEAM HUNTED", "NUKE" };
    who_is_it = std::string(NAME[mode]) + ", people " + chosen + ", " + std::to_string(bots) + " bots, " + std::to_string(seats) + " places";
    memcpy(vm_base, image.data(), image.size()); memset(vm_base + image.size(), 0, MEMORY - image.size()); memset(vm_base + FAR_AT, 0, FAR_SIZE); cpu = {}; cpu.gpr[1] = STACK; cpu.gpr[2] = 0xF31AC0; host = true; over = false;
    const uint32_t people = (uint32_t)strlen(chosen);
    for (uint32_t i = 0; i < TM_DRIVERS; i++) { vm_write8(OWNER + i, 0xFF); w32(P(i) + 0x4C, ~0u); w32(P(i) + P_SIDE, 2); vm_write8(P(i) + 0x168, (uint8_t)i); w32(P(i) + 8, i); w32(P(i) + P_CAR, C(i)); w32(C(i) + 0x951C, i); w32(P(i), ROOM_OBJECT + 0x4000); }
    w32(ROOM_OBJECT + 0x4000 + 0xC, ROOM_OBJECT + 0x4100); w32(ROOM_OBJECT + 0x4100, 0x2B8CA0);      /* a player's own function "you are on that side" */
    w32(CLIENT, 0); tm_bots_frame(&cpu, 2);
    w32(CLIENT, 6); w32(TYPE, 2); w32(STATE, 2); vm_write8(MODE, (uint8_t)mode); vm_write8(MOST, (uint8_t)(seats + 1)); w32(ME, P(0)); w32(0x01653A9C, seats > 16 ? seats : 16); w32(0x17DFE68, ROOM_OBJECT + 0x4200); w32(0xF52C18, ROOM_OBJECT + 0x5000); vm_write8(0x016519DA, 3);
    for (uint32_t i = 0; i < people; i++) person(i, chosen[i] - '0');
   
    frame(40);
    s_many = mode == 6 ? 0 : bots;
}
static void start()
{
    set_last_bot(last_place(s_many)); for (uint32_t i = 0; i < TM_DRIVERS; i++) if (!person_at(i)) w32(P(i) + 0x4C, ~0u), w32(C(i) + C_WHO, 0x22), w32(P(i) + P_STATE, 0), w32(0x012BB0F0 + 4 * i, 0);
    w32(STATE, 5); w32(LEVEL, ROOM_OBJECT); vm_write8(ROOM_OBJECT + 0x231C, 1); frame();
    for (uint32_t i = 0; i < seats; i++) if (person_at(i)) w32(P(i) + P_STATE, 12), car(i);
    const uint32_t last = (uint32_t)last_bot(); for (uint32_t i = 0; i <= last && i < (uint32_t)places() && last; i++) if (!person_at(i)) bot(i);
    w32(STATE, 9); wf(0x016519E8, 0); frame();
}
static void even(const char* when, bool can = true)
{
    const Count a = count(0), b = count(1), none = count(2); const int d = a.people + a.bots - b.people - b.bots;
    point(none.bots + none.people == 0, when, none.bots + none.people); if (can) point(d >= -1 && d <= 1, (std::string(when) + ", sides even").c_str(), d);
}
/* What the title itself says about the sides, against what is there. */
static void counted(int mode)
{
    for (uint32_t s = 0; s < 2; s++) { const Count c = count(s, true); const int n = (int)call(func_002C93E4, PLAYERS - 0x80, s); point(n == c.people + c.bots, "so many of a side are left", n); }
    if (mode != 4) return;
    for (uint32_t i = 0; i < TM_DRIVERS; i++) w32(SCORES + i * 0x54 + 0xC, 2);      /* everybody has two lives */
    w32(TM_AT_SIDES_BEST + 8u, 0); call(func_00298094, SCORES);
    for (uint32_t s = 0; s < 2; s++) { const Count all = count(s), c = count(s, true); const int n = (int)r32(SHARED + 0x10DC + 4 * s), left = (int)r32(SHARED + 0x10D4 + 4 * s); point(n == all.people + all.bots, "so many a side has (0x298094)", n); point(left == c.people + c.bots, "so many of them have lives (0x298094)", left); }
}
static void hunted(int mode)
{
    if (mode == 2) { vm_write8(0x01609100u, 0xFF); call(func_002B0F20, SHARED, 255, 255, 2); point(vm_read8(0x01609100u) < seats, "somebody is hunted", vm_read8(0x01609100u)); }
    if (mode == 5) for (uint32_t s = 0; s < 2; s++) { vm_write8(0x01609100u + s, 0xFF); call(func_002B0F20, SHARED, 255, 255, s); const uint32_t h = vm_read8(0x01609100u + s); point(h < seats && r32(P(h) + P_SIDE) == s, "each side has its hunted", (int)h); }
}
static void hunters()      /* every bot is sent after every place; nobody goes after a mate, and there is somebody else */
{
#ifdef AI_HUNTS
    for (uint32_t i = 0; i < seats; i++) if (driver(i) & 2 && !(driver(i) & 4) && r32(P(i) + P_STATE) == 12) for (uint32_t t = 0; t < seats; t++) if (person_at(t) && !(driver(t) & 4)) {
        const uint32_t ai = AI_AT + i * AI_SIZE; w32(ai, V(i)); vm_write8(ai + 0x7EA4, (uint8_t)t); call(func_005129C0, ai); const uint32_t g = vm_read8(ai + 0x7EA4);
        const bool sides = vm_read8(MODE) >= 3; point(!sides ? g == t : g == 255 || (r32(P(g) + P_SIDE) != r32(P(i) + P_SIDE) && !(driver(g) & 4)), "a bot goes after his mate", (int)g); }
#else
    point(vm_read8(MODE) < 3 || !(vm_read8(AIS) >> 4), "bots go after their mates");
#endif
}

/* ---- who wins a match of lives ---- */
static constexpr uint32_t RECORDS = 0x015FE5A8u, DEATHS = TM_E18_DOORS ? 0x7F453C98u : 0x01602238u, KILLS = TM_E18_DOORS ? 0x7F454054u : 0x016025F4u;      /* the two sums stand behind the rows: tools/eighteen.txt */
static void kills(uint32_t i, uint8_t n) { vm_write8(KILLS + i * 0x14, n); }
static void deaths(uint32_t i, uint8_t n) { vm_write8(DEATHS + i * 0x14, n); }
static int lives_left(uint32_t i) { return vm_read8(0x016519DA) + 1 - vm_read8(DEATHS + i * 0x14); }
static void goes(uint32_t i)      /* his last life is over: as 0x2C7184 does it */
{
    uint8_t left = 0; for (uint32_t k = 0; k < TM_DRIVERS; k++) left += k != i && r32(P(k) + P_STATE) == 12 && !vm_read8(RECORDS + k * 0x3BC + 0x211);
    deaths(i, vm_read8(0x016519DA) + 1); vm_write8(RECORDS + i * 0x3BC + 0x211, left); out(i);
}
static void saved() { for (uint32_t i = 0; i < TM_DRIVERS; i++) { const bool in = r32(P(i) + P_STATE) == 12; vm_write8(TM_AT_THERE + i, in); for (uint32_t k = 0; k < 20; k++) vm_write8(TM_AT_NAMES + 20 * i + k, in ? vm_read8(P(i) + P_NAME + k) : 0); } }      /* 0x29C4D4 */
static int winner() { return (int)call(func_00298B74, SCORES); }
static uint32_t rnd() { static uint32_t x = 2463534242u; x ^= x << 13; x ^= x >> 17; return x ^= x << 5; }
static uint32_t listed(uint32_t k, uint32_t at = 0x9C8) { return r32(SCORES + at + 4 * k); }
static int side_points(uint32_t s) { return (int)call(func_00298A58, SCORES, s); }
static void time_is_up() { vm_write16(0x016519DE, 1); wf(0x016519E8, 61); frame(2); }

/* people: how many; again: how often one comes back. Everybody goes in a drawn order until the last person has gone. */
static void lives(int mode, const char* people, int bots, uint8_t again, bool person_wins = false)
{
    match(mode, people, bots); vm_write8(0x016519DA, again); start(); frame(12 * 30); const uint32_t n = (uint32_t)strlen(people);
    std::vector<uint32_t> all, went; for (uint32_t i = 0; i < n + bots; i++) all.push_back(i), kills(i, (uint8_t)(rnd() % 3)), deaths(i, (uint8_t)(rnd() % (again + 1)));
    for (size_t k = all.size(); k-- > 1;) std::swap(all[k], all[rnd() % (k + 1)]);
    if (person_wins) { all.erase(std::find(all.begin(), all.end(), 0u)); all.push_back(0); }
    uint32_t here = n; for (size_t k = 0; k + 1 < all.size() && here; k++) {
        if (mode == 4) { const Count a = count(0, true), b = count(1, true); if (!(a.people + a.bots) || !(b.people + b.bots)) break; }
        point(!over, "over while a person and another car are left", (int)k); goes(all[k]); went.push_back(all[k]); here -= all[k] < n; frame(2); }
    point(over, "not over when the last person is out", (int)here); saved(); std::string names[TM_DRIVERS]; for (uint32_t i = 0; i < seats; i++) names[i] = (const char*)vm_base + P(i) + P_NAME;
    std::vector<uint32_t> left; for (uint32_t i : all) if (std::find(went.begin(), went.end(), i) == went.end()) left.push_back(i);
    std::sort(left.begin(), left.end(), [&](uint32_t a, uint32_t b) { const int x = lives_left(a), y = lives_left(b), v = vm_read8(KILLS + a * 0x14), w = vm_read8(KILLS + b * 0x14); return x != y ? x > y : here ? false : v != w ? v > w : a < b; });
    if (mode == 1) {
        point(winner() == (int)left[0], here ? "the person who is left wins" : "the best bot wins", winner()); point(listed(0) == left[0], "the winner stands first", (int)listed(0));
        for (size_t k = 0; k < went.size(); k++) { const uint32_t i = went[went.size() - 1 - k]; point(listed((uint32_t)(left.size() + k)) == i, "who went later stands higher", (int)i); point(call(func_00299250, SCORES, i) == left.size() + k, "the place for the voice", (int)i); }
        for (size_t k = 0; k < left.size(); k++) point(listed((uint32_t)k) == left[k], "who is left in his order", (int)k);
        w32(STATE, 2); w32(LEVEL, 0); for (uint32_t i = 0; i < seats; i++) if (!person_at(i)) { w32(P(i) + P_STATE, 0); w32(C(i) + C_WHO, 0x22); for (uint32_t k = 0; k < 20; k++) vm_write8(P(i) + P_NAME + k, 0); }      /* back in the room */
        frame(40); point(winner() == (int)left[0], "in the room it is the same winner", winner()); point(names[left[0]] == (const char*)vm_base + P(left[0]) + P_NAME, "in the room he has his name");
    } else {
        int sum[2] = {}, cars[2] = {}; for (uint32_t i : left) sum[r32(P(i) + P_SIDE)] += lives_left(i), cars[r32(P(i) + P_SIDE)]++;
        const int a = side_points(0), b = side_points(1); const uint32_t s = sum[0] != sum[1] ? sum[1] > sum[0] : cars[0] != cars[1] ? cars[1] > cars[0] : r32(P(left[0]) + P_SIDE);
        point(a != b && (b > a) == (s == 1), "the better side wins", a - b); point(sum[0] != sum[1] || here ? a == sum[0] && b == sum[1] : true, "a side has the lives of its cars", a);
        for (uint32_t t = 0; t < 2; t++) { uint32_t k = 0; const auto row = [&](uint32_t n) { return listed(n, 0x948 + t * 0x40); }; while (k < 16 && row(k) < seats) k++; std::vector<uint32_t> of; for (size_t j = went.size(); j--;) if (r32(P(went[j]) + P_SIDE) == t) of.push_back(went[j]); for (size_t j = 0; j < of.size(); j++) point(row(k - (uint32_t)of.size() + (uint32_t)j) == of[j], "a side's list: who went later stands higher", (int)of[j]); }
    }
}
static void time_over(int mode, const char* people, int bots)      /* with as many lives each: a tie, as the title has it */
{
    match(mode, people, bots); start(); frame(12 * 30); for (uint32_t i = 0; i < strlen(people) + bots; i++) kills(i, (uint8_t)i); time_is_up(); saved(); point(over, "not over when the time is");
    if (mode == 1) point(winner() == -1, "a tie when the time is over stays one", winner()); else if ((strlen(people) + bots) % 2 == 0) point(side_points(0) == side_points(1), "a tie of the sides when the time is over stays one");
}
static void people_only(int mode, const char* people)      /* nothing of ours: the title's own functions leave the same */
{
#ifdef WINNER
    match(mode, people, 0); start(); frame(12 * 30); const uint32_t n = (uint32_t)strlen(people); for (uint32_t i = 0; i < n; i++) kills(i, (uint8_t)(rnd() % 3)), deaths(i, (uint8_t)(rnd() % 4)); if (mode == 1 || mode == 4) for (uint32_t i = 1; i < n; i++) goes(i); frame(2); if (mode == 6) call(func_002988A0, SCORES), over = true; else if (!over) time_is_up(); saved();
    point(over, "people alone: not over"); const int w = winner(); point(w == (int)call(func_00298B74_lifted, SCORES), "people alone: another winner", w); const std::vector<uint8_t> ours(vm_base + SCORES, vm_base + SCORES + 0xB00);
    point(!s_lives.on, "people alone: something of ours"); if (mode == 1) point(w == 0, "the one who is left wins", w);
    call(func_0029677C, SCORES); if (mode >= 3) { call(func_00298094_lifted, SCORES); call(func_00297DB8_lifted, SCORES); } else { call(func_002971E0, SCORES); call(func_00296530_lifted, SCORES); }
    if (seats < 17 || mode < 3) /* the title's own list of the first side would run over the second with 18 */ point(!memcmp(ours.data(), vm_base + SCORES, ours.size()), "people alone: other points or another order");
#endif
}
static void last_one_leaves(int mode, const char* people, int bots)
{
    match(mode, people, bots); start(); frame(12 * 30); const uint32_t n = (uint32_t)strlen(people);
    for (uint32_t i = n; i--;) { point(!over, "over while people are here", (int)i); vm_write8(OWNER + i, 0xFF); if (mode == 6) w32(P(i) + P_STATE, 0), w32(C(i) + C_WHO, 0x22), w32(P(i) + 0x4C, ~0u); else w32(C(i) + C_WHO, 0x12), w32(P(i) + P_SIDE, 2); frame(3); }
    point(over, "not over when the last person has left");
}

int main(int argc, char** argv)
{
    vm_base = (uint8_t*)VirtualAlloc(nullptr, 0x7F800000u, MEM_RESERVE, PAGE_NOACCESS); VirtualAlloc(vm_base, MEMORY, MEM_COMMIT, PAGE_READWRITE); VirtualAlloc(vm_base + FAR_AT, FAR_SIZE, MEM_COMMIT, PAGE_READWRITE); image.resize(0x1A00000); FILE* f = fopen(argv[1], "rb"); if (!f || fread(image.data(), 1, image.size(), f) != image.size()) return 2; fclose(f); freopen("NUL", "w", stderr);
    for (uint32_t room : { 15u, TM_DRIVERS }) for (int mode : { 0, 1, 2, 3, 4, 5, 6 }) {
        if (room == 16u) break; seats = room; const bool more = seats > 15;
        const bool teams = mode >= 3 && mode <= 5; const int was = bad, had = points;
        for (int bots : more ? std::vector<int>{ 3, 14, 15, 16, 17 } : std::vector<int>{ 1, 3, 7, 14 }) for (const char* people : { "2", "0", "1", "00", "11", "01", "10", "0001", "111" }) {
            if ((int)strlen(people) + bots > (int)seats) continue;
            match(mode, people, bots); start(); const int b = mode == 6 ? 0 : bots;
            for (uint32_t i = 0; people[i]; i++) point(!teams || people[i] == '2' || r32(P(i) + P_SIDE) == (uint32_t)people[i] - '0', "a person keeps the side he chose", (int)i);
            if (mode == 6) { point(!last_bot(), "no bots here"); continue; }
            int n[2] = {}; for (const char* p = people; *p; p++) if (*p < '2') n[*p - '0']++; const int gap = n[0] > n[1] ? n[0] - n[1] : n[1] - n[0];
            if (teams) even("at the start", gap <= b + 1), counted(mode); hunted(mode); hunters();
            frame(31 * 30); point(!over, "over by itself after thirty seconds");
            if (teams) { counted(mode);
                if (mode == 4) {      /* one side loses its last car: over; before: not */
                    for (uint32_t s = 0; s < 2; s++) { match(mode, people, bots); start(); frame(12 * 30); const std::vector<uint32_t> of = there(s);
                        for (size_t k = 0; k < of.size(); k++) { point(!over, "over while the side still has somebody", (int)k); out(of[k]); frame(2); if (!count(0, true).people && !count(1, true).people) break; counted(mode); }
                        point(over, "not over when a side or all people are out", (int)s); } } }
            if (mode == 1) { match(mode, people, bots); start(); frame(12 * 30); const std::vector<uint32_t> of = there(2); for (size_t k = 0; k + 1 < of.size(); k++) { point(!over, "over with more than one left", (int)k); out(of[k]); frame(2); } point(over, "not over with one left"); }
            /* somebody comes late and gets a bot's place (it is his from the next frame on) */
            match(mode, people, bots); start(); uint32_t at = 0; while (at < seats && person_at(at)) at++;
            if (at < seats && driver(at) & 2) { vm_write8(OWNER + at, (uint8_t)at); w32(P(at) + 0x4C, at); w32(C(at) + C_WHO, 0x21); call(func_002A92C4, SHARED); frame(200); if (teams) even("after a late one", gap <= b), counted(mode); hunted(mode); hunters(); point(!over, "over after a late one");
                /* the PC that drives the bots told of the bot's car once more after the place was his: as long as he loads his own is not there, then it is as his own records say */
                { const uint32_t f = DATA + at * D_SIZE + D_FLAGS, st = r32(P(at) + P_STATE); for (uint32_t x : { 7u, 8u, 10u, 11u }) { w32(P(at) + P_STATE, x); vm_write8(f, 0x5C); frame(1); point(vm_read8(f) == 0x1C, "the bot's car is taken for the player's", (int)x); }
                  w32(P(at) + P_STATE, 12); vm_write8(f, 0x50); frame(1); point(vm_read8(f) == 0x50, "his own car is not there"); vm_write8(f, 0); w32(P(at) + P_STATE, st); }
                /* .. and leaves again; the bot that takes his place has no side of his own */
                vm_write8(OWNER + at, 0xFF); w32(P(at) + 0x4C, ~0u); w32(C(at) + C_WHO, 0x12); w32(P(at) + P_SIDE, 2); frame(200); if (teams) even("after he has left", gap <= b + 1), counted(mode); hunted(mode); hunters(); point(!over, "over after he has left"); }
            /* a person of two changes his side in the room, after a match with bots there */
            if (strlen(people) == 2) { w32(STATE, 2); w32(LEVEL, 0); for (uint32_t i = 2; i < seats; i++) w32(P(i) + P_STATE, 0); frame(20); w32(P(1) + P_SIDE, r32(P(1) + P_SIDE) ^ 1); const uint32_t s1 = r32(P(1) + P_SIDE); frame(20); start(); point(!teams || r32(P(1) + P_SIDE) == s1, "he keeps his new side"); if (teams) even("after he has changed his side", b > 1 || r32(P(0) + P_SIDE) != s1), counted(mode); hunted(mode); }
        }
        for (const char* people : { "2", "0", "00", "01", "10", "011" }) {
            if (mode == 1 || (mode == 4 && *people != '2')) for (int bots : more ? std::vector<int>{ 13, 15, 16, 17 } : std::vector<int>{ 1, 2, 3, 6, 7 }) for (uint8_t again : { 0, 0, 1, 3 }) for (int k = 0; k < 6 && (int)strlen(people) + bots <= (int)seats; k++) { lives(mode, people, bots, again); if (mode == 1) lives(mode, people, bots, again, true); }
            if (mode == 1 || (mode == 4 && *people != '2')) for (int bots : more ? std::vector<int>{ 13, 15 } : std::vector<int>{ 1, 2, 3, 6, 7 }) time_over(mode, people, bots);
            if (people[1] && strcmp(people, "00")) people_only(mode, people);
            for (int bots : more ? std::vector<int>{ 3, 15 } : std::vector<int>{ 1, 3, 7 }) last_one_leaves(mode, people, bots); }
        printf("%s  %u places  %-24s %d of %d points right\n", bad == was ? "ok  " : "BAD ", seats, who_is_it.substr(0, who_is_it.find(',')).c_str(), points - had - (bad - was), points - had);
    }
    return bad != 0;
}
#include "lifted.inc"      /* last: its own words for memory hold for lifted code only */
extern "C" void ppu_register_function(uint64_t, void (*)(ppu_context*)) {}
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { for (const auto& t : TABLE) if (t.at == a) return (tm_ppu_fn)t.fn; static void (*none)(void*) = [](void* c) { ((ppu_context*)c)->gpr[3] = 0; }; return none; }
