// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Match reports: the game's half. BCUS98106 1.06.
 *
 * In an online match every PC sees the cars of all the others: what they say about themselves in each packet (tm_net_check.cpp hands every packet on that is in order), and what this PC's own picture shows. tm_report_core.cpp
 * reckons with it what the title's own numbers do not allow, and here is where it gets these numbers from, and what becomes of its text: it goes to the server once, after the match, and only when the server has asked for
 * reports at the beginning of the connection (np_vlan_report). The server lays the reports of all PCs of the match beside each other; whoever looks after it sees what several people have seen, and decides. Nothing here
 * throws anybody out, tells a player anything, or changes anything in the game.
 *
 * WHICH MATCH. The host draws a number at the start of each match and tells it to everybody every 3 s, with the seconds the match has run (np_vlan.h, 'R'); so late joiners know it, too, and a new host goes on with it.
 * Without a number there is no report.
 *
 * What it costs: a few reads five times a second and a look at each packet, under 0.01 ms a frame with 18 cars (the log says it at the end of each match).
 *
 * Tests, our own builds only (tm_test_env.h):
 *   TM_REPORT=1             watch without a server that asks, and write the text into the log
 *   TM_REPORT_FILE=<file>   and into this file
 *   TM_CHEAT_TEST=god|stone|turbo|ammo|freeze|rate|speed      this player's own car cheats: health full in every picture, the title's switch for no damage, and so on. The others' PCs have to find it
 *   TM_CHEAT_TEST=@<file>   the word stands in this file, which is looked at every second; an empty one: honest
 */
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include "../../ps3recomp/libs/network/np_vlan.h"
#include "tm_door_word.h"      /* tm_door_random: the system's random numbers */
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "tm_newcars.h"
#include "tm_online.h"
#include "tm_report.h"
#include "tm_report_core.h"
#include "tm_test_env.h"
#include "tm_watch.h"
#include "tm_watch_in.h"

extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
extern void (*tm_net_seen)(int client, uint32_t at, uint32_t len);      /* tm_net_check.cpp: every packet that can get lost and is in order, before the title works on it */

using namespace tm_watch_in; using namespace tm_report;
namespace {
constexpr uint32_t TYPE = 0x0156CF08u /* 1: our rooms */, NUMBER = 0x0156CF30u /* this PC's */, CLIENT_SIZE = 0xE8u, SESSION = 0x0156CF4Cu /* the clock of this session, ms, new in every frame (0x00257380): the same one that stands in each packet (0x0025C6C8). Its copy at 0x01571264 stays 0 in our rooms */, SIZES = 0x0156F100u /* of the messages */,
    WAITS = 0x016C64F0u /* f32 per weapon type: seconds between two shots */, OPTIONS = 0x016519ECu /* bit 4 one weapon for all, bit 5 weapons without end */, HARD = 0x00F3EEB4u /* f32: how much of a hit counts */,
    ITEMS = 0x011FC464u /* what lies there, 0x20 each; +4 its kind */, ROWS = 0x015FB624u /* the results: 0x54 a place, +0xC points, +0x10 kills, +0x12 deaths */, HANDLING = 0x00F3AE08u /* 0x40 a car: +4 miles an hour, +8 times that with turbo */,
    TURBO_USE = 0x00F4793Cu /* f32 a car: a full tank lasts 35 s divided by it */, MAP_NOW = 0x016519D7u, LEVEL_NOW = 0x0121B620u /* 5: the arena, with a place that gives 10 health a second to whoever stands within 20 ft (0x0011A990, 0x002C2C78) */, SHOTS = 0x012C4250u /* +0x14 the first that is under way; +0x5548 + 12 each: the next one; +0x7340 + 0xCF0 each: +0x3CC whose, +0x8CC how old, +0xCB2 its type */, HIT = 0x001C2E50u /* a car is hit: r3 it, r4 +0 points, +8 whose, +0x52 his place */;
constexpr uint32_t V_ROW = 0x6Cu, V_SEAT = 0x41F0u, S_PLACE = 0x951Cu, P_TYPE = 0x124u /* the car he has chosen, as message 0x04 says it */; enum { TALON = 924 };
typedef std::chrono::steady_clock Clock;
double secs() { static const Clock::time_point t0 = Clock::now(); return std::chrono::duration<double>(Clock::now() - t0).count(); }
bool ptr(uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }
const char* test(const char* n) { return tm_test_env(n); }

std::mutex s_lock;               /* over the core: packets may come on another thread than the pictures */
Core s_core; World s_world;
std::atomic<bool> s_on;          /* a match is watched */
double s_began, s_first /* the second of the match at which this PC came in */, s_look, s_tell, s_spent; uint64_t s_frames; bool s_known; uint8_t s_id[8]; std::string s_mine; uint32_t s_mode, s_map; int s_host_is = -1;
struct Said { uint8_t ip[4], id[8]; uint32_t seconds; double at; }; std::mutex s_ear; Said s_said; bool s_heard;

void heard(const uint8_t ip[4], const void* data, uint32_t len)      /* the network's thread */
{
    const uint8_t* const b = (const uint8_t*)data; if (len < NP_SIDE_HEAD + 12u || b[1] != NP_SIDE_VERSION || b[2] != NP_R_MATCH) return;
    const uint8_t* const p = b + NP_SIDE_HEAD; const double t = secs(); std::lock_guard<std::mutex> hold(s_ear); memcpy(s_said.ip, ip, 4); memcpy(s_said.id, p, 8); s_said.seconds = (uint32_t)p[8] << 24 | (uint32_t)p[9] << 16 | (uint32_t)p[10] << 8 | p[11]; s_said.at = t; s_heard = true;
}
bool address(uint32_t client, uint8_t ip[4])
{
    const uint32_t row = CLIENTS + client * CLIENT_SIZE; if (client >= PEOPLE || (int32_t)vm_read32(row) < 0) return false;
    char s[17]; for (uint32_t k = 0; k < 16; k++) s[k] = (char)vm_read8(row + 0x10u + k); s[16] = 0; unsigned n[4]; char more; if (sscanf(s, "%3u.%3u.%3u.%3u%c", &n[0], &n[1], &n[2], &n[3], &more) != 4 || n[0] != 10 || n[1] != 77 || n[2] > 255 || n[3] > 255) return false;
    for (int k = 0; k < 4; k++) ip[k] = (uint8_t)n[k]; return true;
}
bool room() { return vm_read32(TYPE) == 1u && vm_read32(CLIENT) == 6u; }
bool drives() { const uint32_t l = vm_read32(LEVEL); return room() && vm_read32(STATE) == 9u && ptr(l) && vm_read32(l + 0x1C6Cu) == 2u; }

float slow(uint32_t car) { switch (car) { case 904: case 905: case 908: case 909: return 0.5f; case 912: case 913: case 917: case 918: case 919: case 921: return 0.75f; } return 1; }      /* the program's own factor on what turbo costs these */
void results() { for (uint32_t i = 0; i < PLACES; i++) { Place& p = s_world.at[i]; const uint32_t r = ROWS + 0x54u * i; p.score = (int32_t)vm_read32(r + 0xCu); p.kills = vm_read16(r + 0x10u); p.deaths = vm_read16(r + 0x12u); } }
void look(bool whole)      /* what the title's tables say now. whole: what stays as it is during a match, too */
{
    World& w = s_world; const uint32_t mode = vm_read8(MODE), own = vm_read32(NUMBER); w.runs = true; w.client = (int)own; w.me = my_place(); w.host = s_host_is; w.teams = mode >= 3u && mode <= 8u; w.few_shots = !(vm_read8(OPTIONS) & 0x30u); const float hard = vm_f32(HARD); w.full_hits = hard >= 0.5f && hard < 100; w.heals = vm_read32(LEVEL_NOW) == 5u; s_mode = mode; s_map = vm_read8(MAP_NOW);
    if (whole) {
        for (uint32_t i = 0; i < 0xA0u; i++) { const uint32_t n = vm_read32(SIZES + 4 * i); w.size[i] = n < 0x600u ? (uint16_t)n : 0; }
        for (uint32_t i = 0; i < 128u; i++) w.interval[i] = vm_f32(WAITS + 4 * i);
        for (uint32_t i = 0; i < 256u; i++) switch (vm_read32(ITEMS + 0x20u * i + 4u)) { case 1: case 2: case 4: case 5: case 6: case 0xB: case 0xD: case 0xE: case 0xF: case 0x11: w.item[i] = WEAPON; break; case 7: w.item[i] = FUEL; break; case 8: case 0xC: w.item[i] = HEALTH; break; default: w.item[i] = NOTHING; } }
    for (uint32_t i = 0; i < PLACES; i++) {
        Place& p = w.at[i]; const int c = (int8_t)vm_read8(OWNER + i); const uint32_t who = vm_read32(driver_of(i) + C_WHO), v = vehicle(i); if (c != p.client) p.name[0] = 0;
        p.client = c; p.kind = c >= 0 ? tm_watches(i) ? WATCHER : PERSON : v && (who & 3u) == 2u ? BOT : NOBODY; p.side = w.teams ? (uint8_t)(vm_read32(player(i) + P_SIDE) & 255u) : 2; p.car = (uint16_t)vm_read32(player(i) + P_TYPE); p.flies = p.car == TALON; p.safe = v && (tm_newcar_ghost(v) || vm_read8(v + 0x95u) == 2u || vm_read8(v + 0x96u) == 1u) /* where the title's own routine for a hit goes home at once, 0x001C2E50 */; p.whole = p.top = p.fast = p.tank = 0; p.there = false;
        if (v && vm_read32(v + V_LOADED) == 4u) {
            if (const uint32_t n = vm_read32(v + V_NODE); ptr(n)) { const float x = vm_f32(n + 0x40u), y = vm_f32(n + 0x44u); if (std::fabs(x) < 1e5f && std::fabs(y) < 1e5f) p.there = true, p.x = x, p.y = y; }
            const uint32_t body = vm_read32(v + V_TYPE); p.flies |= body == TALON; const float most = vm_f32(v + V_MOST); if (most > 1 && most < 5000 && p.car != 909 && p.car != 911 && body != 909 && body != 911) p.whole = most;      /* Juggernaut and the semi have parts with health of their own */
            const uint32_t row = vm_read32(v + V_ROW), h = HANDLING + 0x40u * row, u = TURBO_USE + 4u * row; const TmNewCar* const ours = tm_newcar_of(v);      /* the rows of an added car lie far away (0xE2F3AE08 ..): they are there from the moment he is made, and only for the cars this program knows does it know the speed */
            if (ours ? ours->k < tm_newcars_n : row < 25u) { const float mph = vm_f32(h + 4), more = vm_f32(h + 8), use = vm_f32(u) * slow(p.car); if (mph > 40 && mph < 400 && more >= 1 && more < 3) p.top = mph * 1.46667f, p.fast = p.top * more; if (use > 0.1f && use < 4) p.tank = 35 / use; } }
        uint8_t ip[4]; char n[17]; if (whole || p.kind != PERSON || (uint32_t)c == own) { np_vlan_quality_t q; p.line = p.kind != PERSON || (uint32_t)c == own || (address((uint32_t)c, ip) && np_vlan_quality(ip, &q) && q.loss_pm < 100 && q.rtt_ms >= 0 && q.rtt_ms < 600); }
        if (p.kind == PERSON && (!p.name[0] || whole) && (uint32_t)c != own) { char t[24]; if (address((uint32_t)c, ip) && np_vlan_name_of(ip, n)) memcpy(p.name, n, 17); else if (!p.name[0]) if (const uint32_t k = tm_net_name((uint32_t)c, t); k && k < 24) memcpy(p.name, t, k), p.name[k] = 0; } }      /* the server's name for him goes before the one he shows */
    results();
}

int host() { uint8_t h[4], ip[4]; if (tm_net_own()) return (int)vm_read32(NUMBER); if (tm_net_host(h)) for (uint32_t c = 0; c < PEOPLE; c++) if (address(c, ip) && !memcmp(h, ip, 4)) return (int)c; return -1; }

/* ---- the number of the match ---- */
void number(double now)
{
    Said s; bool any; { std::lock_guard<std::mutex> hold(s_ear); any = s_heard; s = s_said; s_heard = false; }
    uint8_t h[4]; if (any && !s_known && s.at >= s_began && tm_net_host(h) && !memcmp(h, s.ip, 4)) { s_known = true; memcpy(s_id, s.id, 8); const double before = s.seconds - (s.at - s_began); s_first = before > 5 ? before : 0; }
    if (!tm_net_own() || now < s_tell) return;
    if (!s_known) { uint8_t r[8]; s_known = true; tm_door_random(r, sizeof r); memcpy(s_id, r, 8); }
    s_tell = now + 3; uint8_t b[NP_SIDE_HEAD + 12] = {}, ip[4]; uint8_t* const p = np_side_head(b, NP_VLAN_REPORT, NP_R_MATCH, 0, 0); memcpy(p, s_id, 8); const uint32_t t = (uint32_t)(s_first + now - s_began); for (int k = 0; k < 4; k++) p[8 + k] = (uint8_t)(t >> (24 - 8 * k));
    for (uint32_t c = 0; c < PEOPLE; c++) if (c != vm_read32(NUMBER) && address(c, ip)) np_vlan_side(ip, b, sizeof b);
}

/* ---- begin and end ---- */
bool wanted() { static const bool t = test("TM_REPORT") && atoi(test("TM_REPORT")); return t || np_vlan_reports(); }
void end(const char* how)
{
    if (!s_on.exchange(false)) return;
    std::lock_guard<std::mutex> hold(s_lock); const double now = secs(), t = now - s_began; char id[17]; for (int k = 0; k < 8; k++) snprintf(id + 2 * k, 3, "%02x", s_id[k]);
    int people = 0; for (const Place& p : s_world.at) people += p.kind == PERSON; const std::string text = s_core.text(id, (int)s_mode, (int)s_map, t, s_first, how, s_mine.c_str()); const bool other = text.find(" person ") != std::string::npos;
    const std::string lines = test("TM_REPORT") ? ", " + std::to_string(s_core.found()) + " lines about what nobody can do" : std::string();      /* a player's log does not say it: nobody is told anything about anybody */
    fprintf(stderr, "[report] the match is over (%s) after %.0f s, %d people, %zu bytes%s%s; %.4f ms a frame\n", how, t, people, text.size(), lines.c_str(), !s_known ? ", no number of the match" : !other ? ", nobody else was there" : t < 20 ? ", too short" : "", s_frames ? s_spent * 1000 / (double)s_frames : 0); fflush(stderr);
    if (test("TM_REPORT")) { fprintf(stderr, "%s%s", text.c_str(), s_core.nearest().c_str()); fflush(stderr); } if (const char* f = test("TM_REPORT_FILE")) if (FILE* o = fopen(f, "wb")) { fwrite(text.data(), 1, text.size(), o); fclose(o); }
    if (s_known && other && t >= 20) np_vlan_report(text.data(), (uint32_t)text.size());
}
void begin(double now)
{
    std::lock_guard<std::mutex> hold(s_lock); s_began = now; s_first = 0; s_look = now + 0.2; s_tell = now; s_spent = 0; s_frames = 0; s_known = false; s_world = World(); look(true); s_core.begin(now); s_core.world(s_world, now); s_on = true;
}

/* ---- what comes in ---- */
void seen(int client, uint32_t at, uint32_t len)
{
    if (!s_on || len > 0x600u) return; const double t = secs(); std::lock_guard<std::mutex> hold(s_lock); s_core.packet(client, vm_base + at, len, t); s_spent += secs() - t;
}
int place_of(uint32_t car) { const uint32_t s = ptr(car) && vm_read16(car + 4u) == 2u ? vm_read32(car + V_SEAT) : 0, p = ptr(s) ? vm_read32(s + S_PLACE) : PLACES; return p < PLACES && vehicle(p) == car ? (int)p : -1; }
void taxis(double now)      /* once a frame: which of Junkyard Dog's laid-down taxis lie here that did not in the last one. What this PC's own cars fire comes in no packet (sent in 0x0026BC70, nobody sends it back) */
{
    enum { MANY = 640 }; static float old[MANY]; static bool was[MANY]; bool is[MANY] = {}; uint32_t i = vm_read32(SHOTS + 0x14u);
    for (int n = 0; i < MANY && n < MANY; n++, i = vm_read32(SHOTS + 0x5548u + 12u * i)) {
        const uint32_t s = SHOTS + 0x7340u + 0xCF0u * i; const int type = vm_read8(s + 0xCB2u); if (type != 0x38 && type != 0x39) continue;
        const float age = vm_f32(s + 0x8CCu); is[i] = true; if (!was[i] || age < old[i]) s_core.laid(place_of(vm_read32(s + 0x3CCu)), type, now); old[i] = age; }
    memcpy(was, is, sizeof was);
}
void (*s_hit)(ppu_context*);
void hit(ppu_context* ctx)      /* on every PC, for each shot that meets a car in its own picture; only the PC the car belongs to takes the points off */
{
    if (!s_on) { s_hit(ctx); return; }
    const uint32_t v = (uint32_t)ctx->gpr[3], e = (uint32_t)ctx->gpr[4];
    const int whom = place_of(v), by = ptr(e) ? place_of(vm_read32(e + 8u)) : -1; const float points = by >= 0 ? vm_f32(e) : 0; s_hit(ctx);
    if (whom >= 0 && by >= 0 && whom != by && points > 0) { const double t = secs(); std::lock_guard<std::mutex> hold(s_lock); s_core.hit(whom, by, points, t); }
}

/* ---- a test: this player's own car does what nobody can do ---- */
void cheat(ppu_context* ctx)
{
    static const std::string word = [] { const char* e = test("TM_CHEAT_TEST"); return std::string(e ? e : ""); }(); static std::string how = word[0] == '@' ? "" : word;
    if (word[0] == '@') { static double next; if (const double t = secs(); t >= next) { next = t + 1; char b[32] = {}; if (FILE* f = fopen(word.c_str() + 1, "rb")) { b[fread(b, 1, 31, f)] = 0; fclose(f); b[strcspn(b, " \r\n")] = 0; if (how != b) { how = b; fprintf(stderr, "[report] TEST: from now on: %s\n", b[0] ? b : "honest"); fflush(stderr); } } } }
    if ((how.empty() && word[0] != '@') || !drives()) return;
    const int me = my_place(); const uint32_t v = me >= 0 ? vehicle((uint32_t)me) : 0, p = me >= 0 ? player((uint32_t)me) : 0; static bool said; if (!v || !on_map((uint32_t)me) || is_out((uint32_t)me)) return;
    if (!said) { said = true; fprintf(stderr, "[report] TEST: this player cheats: %s\n", how.c_str()); fflush(stderr); }
    const auto wf = [](uint32_t a, float f) { union { uint32_t u; float f; } x; x.f = f; vm_write32(a, x.u); };
    if (how == "god" && vm_f32(v + V_HEALTH) > 0) vm_write32(v + V_HEALTH, vm_read32(v + V_MOST));
    static bool stone; if (how == "stone") stone = true, vm_write8(p + 0x17Bu, vm_read8(p + 0x17Bu) | 4u); else if (stone) stone = false, vm_write8(p + 0x17Bu, vm_read8(p + 0x17Bu) & ~4u);
    if (how == "turbo") wf(v + 0x4D70u, 1);
    if (how == "freeze") wf(v + 0x4D40u, 1);
    if (how == "ammo" || how == "rate") { Frame f(ctx); for (const uint32_t type : { 8u, 9u, 10u, 11u, 12u }) if (const uint32_t l = f.call(0x0032E5B4u, v + 0x168u, type); ptr(l) && (int32_t)vm_read32(l + 0x11Cu) < 5) vm_write32(l + 0x11Cu, 5); }
    if (how == "rate") vm_write32(v + 0x3BC4u, 0);
    /* 415: above the limit of every car (385 at most) by so much that a bend does not hide it, below the 421 at which the title clips */
    if (how == "speed") if (const uint32_t body = vm_read32(v + 0x5A48u); ptr(body)) { const uint32_t a = (body + 0x1B0u) & ~15u; const float x = vm_f32(a), y = vm_f32(a + 4), l = std::sqrt(x * x + y * y); if (l > 60 && l < 415) { const float k = std::min(1.04f, 415 / l); wf(a, x * k); wf(a + 4, y * k); } }
}
}   // namespace

void tm_report_hook(void)
{
    np_vlan_side_to(NP_VLAN_REPORT, heard); tm_net_seen = seen; s_hit = (void (*)(ppu_context*))ppu_lookup_function(HIT); if (s_hit) ppu_register_function(HIT, hit);
}
void tm_report_world(const char* next) { (void)next; end("left"); }
void tm_report_over(void)
{
    if (!s_on) return; { std::lock_guard<std::mutex> hold(s_lock); results(); s_world.runs = true; s_core.world(s_world, secs()); } end("over");
}
void tm_report_frame(ppu_context* ctx)
{
    static const bool tests = test("TM_CHEAT_TEST") != nullptr; if (tests) cheat(ctx);
    if (!s_on) { static bool was; const bool is = drives(); if (is && !was && wanted() && np_vlan_on()) { const char* n = np_own_name(); s_mine = n ? n : ""; begin(secs()); } was = is; return; }      /* only from the beginning of it: not after its results */
    if (vm_read32(TYPE) != 1u || (int32_t)vm_read32(CLIENT) < 3) { end("left"); return; }      /* out of the room */
    const double now = secs(); const bool runs = drives();
    if (runs) { number(now); s_host_is = host(); }
    { std::lock_guard<std::mutex> hold(s_lock); static int more; if (now >= s_look) { s_look = now + 0.2; if (runs) { look(!(++more % 25)); s_core.world(s_world, now); } else { World w = s_world; w.runs = false; s_core.world(w, now); } } if (runs) { taxis(now); s_core.frame(now, vm_read32(SESSION)); }
      static double told; if (now >= told) { told = now + 5; const std::string n = s_core.news(); if (!n.empty() && test("TM_REPORT")) { fprintf(stderr, "[report] %s\n", n.c_str()); fflush(stderr); } } }
    s_spent += secs() - now; s_frames++;
}
