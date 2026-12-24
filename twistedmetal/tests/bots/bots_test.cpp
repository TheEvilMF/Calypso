/* Rooms and matches with bots on the title's own functions, without the game: see bots_test.py. */
#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "recomp/ppu_recomp.h"
static constexpr uint32_t MEMORY = 0x02000000u, STACK = 0x01F00000u;
[[noreturn]] static void stray(const char* what, uint64_t a) { printf("BAD  %s at %llX\n", what, (unsigned long long)a); exit(2); }
extern "C" {
uint8_t* vm_base; int vm_inline_ok = 1, vm_inline_st_ok = 1; uint32_t ppu_vm_size = MEMORY, ppu_hle_inject_base = 0xD0000000u;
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
const TmNewCar* tm_newcar(uint32_t) { return nullptr; }
bool tm_newcar_there(uint32_t) { return false; }
int tm_balance_room() { return 0; }
void tm_balance_host(int) {}

static constexpr uint32_t CARS_AT = 0x01C00000u, V_SIZE = 0x8000u, AI_AT = 0x01D00000u, AI_SIZE = 0x9000u, ROOM_OBJECT = 0x01E00000u, SCORES = 0x015FB624u, SHARED = 0x01608280u;
static ppu_context cpu; static bool host, over; static std::vector<uint8_t> image; static int bad, points, s_many; static std::string who_is_it;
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
    if (at == 0x25773C) r = host;
    else if (at == 0x2A5D90 && (uint32_t)c->gpr[4] == 10) over = true, w32(STATE, 10);
    else if (at == 0x2B897C || at == 0x2B8784) r = i < 16 && r32(0x012BB0F0 + 4 * i) ? V(i) : 0;
    c->gpr[3] = r;
}
static uint32_t call(void (*fn)(ppu_context*), uint32_t a = 0, uint32_t b = 0, uint32_t d = 0, uint32_t e = 0) { cpu.gpr[1] = STACK; cpu.gpr[3] = a; cpu.gpr[4] = b; cpu.gpr[5] = d; cpu.gpr[6] = e; fn(&cpu); drain(&cpu); return (uint32_t)cpu.gpr[3]; }
static void point(bool ok, const char* what, int got = 0) { points++; if (!ok) { bad++; printf("BAD  %s: %s (%d)\n", who_is_it.c_str(), what, got); } }

static void person(uint32_t i, uint32_t side) { vm_write8(OWNER + i, (uint8_t)i); w32(P(i) + 0x4C, i); w32(P(i) + P_SIDE, side); w32(P(i) + P_STATE, 5); w32(P(i) + P_CAR, C(i)); w32(C(i) + C_WHO, i ? 0x21 : 0x11); w32(C(i) + 0x951C, i); }
static void car(uint32_t i) { w32(0x012BB0F0 + 4 * i, V(i)); w32(V(i) + 8, V(i) + 0x7000); w32(V(i) + 0x8C, 4); w32(V(i) + 0x4CE0, 0x40000000); w32(V(i) + 0x68, 905); w32(V(i) + 0x41F0, C(i)); vm_write8(V(i) + 0x4F54, (uint8_t)i); wf(V(i) + 0x7040, 10.f * i); }
static void frame(int n = 1) { static uint32_t clock; while (n--) { tm_bots_frame(&cpu, 2); if (r32(STATE) == 9) { float t; clock = r32(0x016519E8); memcpy(&t, &clock, 4); wf(0x016519E8, t + 1 / 30.f); call(func_002C40F0, ROOM_OBJECT); } else if (r32(STATE) == 2) call(func_002A92C4, SHARED); } }
struct Count { int people, bots; };
static Count count(uint32_t side, bool alive = false) { Count n = {}; for (uint32_t i = 0; i < 15; i++) if (r32(P(i) + P_STATE) && r32(P(i) + P_SIDE) == side) { const uint32_t d = driver(i); if (alive && d & 4) continue; n.people += d & 1; n.bots += (d & 3) == 2; } return n; }
static void out(uint32_t i) { w32(C(i) + C_WHO, driver(i) | 4); w32(0x012BB0F0 + 4 * i, 0); }
static void bot(uint32_t i) { cpu.gpr[1] = STACK; cpu.gpr[26] = i; cpu.gpr[28] = P(i); tm_bot_car(&cpu); w32(P(i) + P_CAR, C(i)); w32(P(i) + P_STATE, 12); w32(C(i) + C_WHO, 0x12); w32(C(i) + 0x951C, i); w32(P(i) + 0x4C, i); car(i); }

/* Who is in the match (on this side; 2: any), the bots first: when no person is left the title ends it, with bots or without (0x2C44DC). */
static std::vector<uint32_t> there(uint32_t side) { std::vector<uint32_t> of; for (uint32_t who : { 2u, 1u }) for (uint32_t i = 0; i < 15; i++) if (driver(i) & who && r32(P(i) + P_STATE) == 12 && (side > 1 || r32(P(i) + P_SIDE) == side)) of.push_back(i); return of; }

/* A room from its start to the match. sides: what the people chose, one figure each; 2 = nothing yet. */
static void match(int mode, const char* chosen, int bots)
{
    static const char* const NAME[] = { "DEATHMATCH", "LAST MAN STANDING", "HUNTED", "TEAM DEATHMATCH", "TEAM LAST MAN STANDING", "TEAM HUNTED", "NUKE" };
    who_is_it = std::string(NAME[mode]) + ", people " + chosen + ", " + std::to_string(bots) + " bots";
    memcpy(vm_base, image.data(), image.size()); memset(vm_base + image.size(), 0, MEMORY - image.size()); cpu = {}; cpu.gpr[1] = STACK; cpu.gpr[2] = 0xF31AC0; host = true; over = false;
    const uint32_t people = (uint32_t)strlen(chosen);
    for (uint32_t i = 0; i < 16; i++) { vm_write8(OWNER + i, 0xFF); w32(P(i) + 0x4C, ~0u); w32(P(i) + P_SIDE, 2); vm_write8(P(i) + 0x168, (uint8_t)i); w32(P(i) + 8, i); w32(P(i) + P_CAR, C(i)); w32(C(i) + 0x951C, i); w32(P(i), ROOM_OBJECT + 0x4000); }
    w32(ROOM_OBJECT + 0x4000 + 0xC, ROOM_OBJECT + 0x4100); w32(ROOM_OBJECT + 0x4100, 0x2B8CA0);      /* a player's own function "you are on that side" */
    w32(CLIENT, 0); tm_bots_frame(&cpu, 2);
    w32(CLIENT, 6); w32(TYPE, 2); w32(STATE, 2); vm_write8(MODE, (uint8_t)mode); vm_write8(MOST, 16); w32(ME, P(0)); w32(0x01653A9C, 16); w32(0x17DFE68, ROOM_OBJECT + 0x4200); w32(0xF52C18, ROOM_OBJECT + 0x5000); vm_write8(0x016519DA, 3);
    for (uint32_t i = 0; i < people; i++) person(i, chosen[i] - '0');
   
    frame(40);
    s_many = mode == 6 ? 0 : bots;
}
static void start()
{
    vm_write8(AIS, (uint8_t)((vm_read8(AIS) & 15) | last_place(s_many) << 4)); for (uint32_t i = 0; i < 16; i++) if (!person_at(i)) w32(P(i) + 0x4C, ~0u), w32(C(i) + C_WHO, 0x22), w32(P(i) + P_STATE, 0), w32(0x012BB0F0 + 4 * i, 0);
    w32(STATE, 5); w32(LEVEL, ROOM_OBJECT); vm_write8(ROOM_OBJECT + 0x231C, 1); frame();
    for (uint32_t i = 0; i < 15; i++) if (person_at(i)) w32(P(i) + P_STATE, 12), car(i);
    const uint32_t last = vm_read8(AIS) >> 4; for (uint32_t i = 0; i <= last && i < (uint32_t)places() && last; i++) if (!person_at(i)) bot(i);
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
    for (uint32_t i = 0; i < 16; i++) w32(SCORES + i * 0x54 + 0xC, 2);      /* everybody has two lives */
    w32(SCORES + 0x74C, 0); call(func_00298094, SCORES);
    for (uint32_t s = 0; s < 2; s++) { const Count all = count(s), c = count(s, true); const int n = (int)r32(SHARED + 0x10DC + 4 * s), left = (int)r32(SHARED + 0x10D4 + 4 * s); point(n == all.people + all.bots, "so many a side has (0x298094)", n); point(left == c.people + c.bots, "so many of them have lives (0x298094)", left); }
}
static void hunted(int mode)
{
    if (mode == 2) { vm_write8(0x01609100u, 0xFF); call(func_002B0F20, SHARED, 255, 255, 2); point(vm_read8(0x01609100u) < 15, "somebody is hunted", vm_read8(0x01609100u)); }
    if (mode == 5) for (uint32_t s = 0; s < 2; s++) { vm_write8(0x01609100u + s, 0xFF); call(func_002B0F20, SHARED, 255, 255, s); const uint32_t h = vm_read8(0x01609100u + s); point(h < 15 && r32(P(h) + P_SIDE) == s, "each side has its hunted", (int)h); }
}
static void hunters()      /* every bot is sent after every place; nobody goes after a mate, and there is somebody else */
{
#ifdef AI_HUNTS
    for (uint32_t i = 0; i < 15; i++) if (driver(i) & 2 && !(driver(i) & 4) && r32(P(i) + P_STATE) == 12) for (uint32_t t = 0; t < 15; t++) if (person_at(t) && !(driver(t) & 4)) {
        const uint32_t ai = AI_AT + i * AI_SIZE; w32(ai, V(i)); vm_write8(ai + 0x7EA4, (uint8_t)t); call(func_005129C0, ai); const uint32_t g = vm_read8(ai + 0x7EA4);
        const bool sides = vm_read8(MODE) >= 3; point(!sides ? g == t : g == 255 || (r32(P(g) + P_SIDE) != r32(P(i) + P_SIDE) && !(driver(g) & 4)), "a bot goes after his mate", (int)g); }
#else
    point(vm_read8(MODE) < 3 || !(vm_read8(AIS) >> 4), "bots go after their mates");
#endif
}

/* ---- who wins a match of lives ---- */
static constexpr uint32_t RECORDS = 0x015FE5A8u;
static void kills(uint32_t i, uint8_t n) { vm_write8(RECORDS + i * 0x14 + 0x404C, n); }
static void deaths(uint32_t i, uint8_t n) { vm_write8(RECORDS + i * 0x14 + 0x3C90, n); }
static int lives_left(uint32_t i) { return vm_read8(0x016519DA) + 1 - vm_read8(RECORDS + i * 0x14 + 0x3C90); }
static void goes(uint32_t i)      /* his last life is over: as 0x2C7184 does it */
{
    uint8_t left = 0; for (uint32_t k = 0; k < 16; k++) left += k != i && r32(P(k) + P_STATE) == 12 && !vm_read8(RECORDS + k * 0x3BC + 0x211);
    deaths(i, vm_read8(0x016519DA) + 1); vm_write8(RECORDS + i * 0x3BC + 0x211, left); out(i);
}
static void saved() { for (uint32_t i = 0; i < 16; i++) { const bool in = r32(P(i) + P_STATE) == 12; vm_write8(0x01606F78 + i, in); for (uint32_t k = 0; k < 20; k++) vm_write8(0x01606D38 + 20 * i + k, in ? vm_read8(P(i) + P_NAME + k) : 0); } }      /* 0x29C4D4 */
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
    point(over, "not over when the last person is out", (int)here); saved(); std::string names[16]; for (uint32_t i = 0; i < 15; i++) names[i] = (const char*)vm_base + P(i) + P_NAME;
    std::vector<uint32_t> left; for (uint32_t i : all) if (std::find(went.begin(), went.end(), i) == went.end()) left.push_back(i);
    std::sort(left.begin(), left.end(), [&](uint32_t a, uint32_t b) { const int x = lives_left(a), y = lives_left(b), v = vm_read8(RECORDS + a * 0x14 + 0x404C), w = vm_read8(RECORDS + b * 0x14 + 0x404C); return x != y ? x > y : here ? false : v != w ? v > w : a < b; });
    if (mode == 1) {
        point(winner() == (int)left[0], here ? "the person who is left wins" : "the best bot wins", winner()); point(listed(0) == left[0], "the winner stands first", (int)listed(0));
        for (size_t k = 0; k < went.size(); k++) { const uint32_t i = went[went.size() - 1 - k]; point(listed((uint32_t)(left.size() + k)) == i, "who went later stands higher", (int)i); point(call(func_00299250, SCORES, i) == left.size() + k, "the place for the voice", (int)i); }
        for (size_t k = 0; k < left.size(); k++) point(listed((uint32_t)k) == left[k], "who is left in his order", (int)k);
        w32(STATE, 2); w32(LEVEL, 0); for (uint32_t i = 0; i < 15; i++) if (!person_at(i)) { w32(P(i) + P_STATE, 0); w32(C(i) + C_WHO, 0x22); for (uint32_t k = 0; k < 20; k++) vm_write8(P(i) + P_NAME + k, 0); }      /* back in the room */
        frame(40); point(winner() == (int)left[0], "in the room it is the same winner", winner()); point(names[left[0]] == (const char*)vm_base + P(left[0]) + P_NAME, "in the room he has his name");
    } else {
        int sum[2] = {}, cars[2] = {}; for (uint32_t i : left) sum[r32(P(i) + P_SIDE)] += lives_left(i), cars[r32(P(i) + P_SIDE)]++;
        const int a = side_points(0), b = side_points(1); const uint32_t s = sum[0] != sum[1] ? sum[1] > sum[0] : cars[0] != cars[1] ? cars[1] > cars[0] : r32(P(left[0]) + P_SIDE);
        point(a != b && (b > a) == (s == 1), "the better side wins", a - b); point(sum[0] != sum[1] || here ? a == sum[0] && b == sum[1] : true, "a side has the lives of its cars", a);
        for (uint32_t t = 0; t < 2; t++) { uint32_t k = 0; while (k < 16 && listed(k, 0x948 + t * 0x40) < 16) k++; std::vector<uint32_t> of; for (size_t j = went.size(); j--;) if (r32(P(went[j]) + P_SIDE) == t) of.push_back(went[j]); for (size_t j = 0; j < of.size(); j++) point(listed(k - (uint32_t)of.size() + (uint32_t)j, 0x948 + t * 0x40) == of[j], "a side's list: who went later stands higher", (int)of[j]); }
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
    point(!memcmp(ours.data(), vm_base + SCORES, ours.size()), "people alone: other points or another order");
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
    vm_base = (uint8_t*)calloc(MEMORY, 1); image.resize(0x1A00000); FILE* f = fopen(argv[1], "rb"); if (!f || fread(image.data(), 1, image.size(), f) != image.size()) return 2; fclose(f); freopen("NUL", "w", stderr);
    for (int mode : { 0, 1, 2, 3, 4, 5, 6 }) {
        const bool teams = mode >= 3 && mode <= 5; const int was = bad, had = points;
        for (int bots : { 1, 3, 7, 14 }) for (const char* people : { "2", "0", "1", "00", "11", "01", "10", "0001", "111" }) {
            if ((int)strlen(people) + bots > 15) continue;
            match(mode, people, bots); start(); const int b = mode == 6 ? 0 : bots;
            for (uint32_t i = 0; people[i]; i++) point(!teams || people[i] == '2' || r32(P(i) + P_SIDE) == (uint32_t)people[i] - '0', "a person keeps the side he chose", (int)i);
            if (mode == 6) { point(!(vm_read8(AIS) >> 4), "no bots here"); continue; }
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
            match(mode, people, bots); start(); uint32_t at = 0; while (at < 15 && person_at(at)) at++;
            if (at < 15 && driver(at) & 2) { vm_write8(OWNER + at, (uint8_t)at); w32(P(at) + 0x4C, at); w32(C(at) + C_WHO, 0x21); call(func_002A92C4, SHARED); frame(200); if (teams) even("after a late one", gap <= b), counted(mode); hunted(mode); hunters(); point(!over, "over after a late one");
                /* .. and leaves again; the bot that takes his place has no side of his own */
                vm_write8(OWNER + at, 0xFF); w32(P(at) + 0x4C, ~0u); w32(C(at) + C_WHO, 0x12); w32(P(at) + P_SIDE, 2); frame(200); if (teams) even("after he has left", gap <= b + 1), counted(mode); hunted(mode); hunters(); point(!over, "over after he has left"); }
            /* a person of two changes his side in the room, after a match with bots there */
            if (strlen(people) == 2) { w32(STATE, 2); w32(LEVEL, 0); for (uint32_t i = 2; i < 15; i++) w32(P(i) + P_STATE, 0); frame(20); w32(P(1) + P_SIDE, r32(P(1) + P_SIDE) ^ 1); const uint32_t s1 = r32(P(1) + P_SIDE); frame(20); start(); point(!teams || r32(P(1) + P_SIDE) == s1, "he keeps his new side"); if (teams) even("after he has changed his side", b > 1 || r32(P(0) + P_SIDE) != s1), counted(mode); hunted(mode); }
        }
        for (const char* people : { "2", "0", "00", "01", "10", "011" }) {
            if (mode == 1 || (mode == 4 && *people != '2')) for (int bots : { 1, 2, 3, 6, 7 }) for (uint8_t again : { 0, 0, 1, 3 }) for (int k = 0; k < 6; k++) { lives(mode, people, bots, again); if (mode == 1) lives(mode, people, bots, again, true); }
            if (mode == 1 || (mode == 4 && *people != '2')) for (int bots : { 1, 2, 3, 6, 7 }) time_over(mode, people, bots);
            if (people[1] && strcmp(people, "00")) people_only(mode, people);
            for (int bots : { 1, 3, 7 }) last_one_leaves(mode, people, bots); }
        printf("%s  %-24s %d of %d points right\n", bad == was ? "ok  " : "BAD ", who_is_it.substr(0, who_is_it.find(',')).c_str(), points - had - (bad - was), points - had);
    }
    return bad != 0;
}
#include "lifted.inc"      /* last: its own words for memory hold for lifted code only */
extern "C" tm_ppu_fn ppu_lookup_function(uint32_t a) { for (const auto& t : TABLE) if (t.at == a) return (tm_ppu_fn)t.fn; static void (*none)(void*) = [](void* c) { ((ppu_context*)c)->gpr[3] = 0; }; return none; }
