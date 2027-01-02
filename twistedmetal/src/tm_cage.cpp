// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ELECTRIC CAGE online, the ring itself (plan: our notes). BCUS98106 1.06.
 *
 * The title has all of it for two events of its story: a rectangle of electric walls that jumps from area to area, and who is outside of it loses health when his grace is used up. Its online half was begun and left: the switch for it
 * travels with the rules (bit 3 of u8[016519EC]) and starts wall, radar, pickups and the computer drivers' minds, but only the host moves the ring, nobody is told where it is, and a guest is never hurt. So the title's object (RING) is
 * kept and its two routines (001809A0, 00180308) are not used online: what they do is done here, the same way on every PC.
 *
 *   WHERE   comes out of the room's number and a clock (tm_cage_clock.h). The host says every two seconds how long the ring has run ('C', np_vlan.h); a lost word is no matter.
 *   WHO     each PC counts for the people who play at it. 30 s of grace, anew with each life and each time the cage moves to another area (the owner, 2027-01-01), then 12 points a second (the story has 150 s and 5.6), by the title's own routine for a loss: a death and nobody's kill.
 *   BOTS    are not hurt, as in the story. Behind a move of the ring all of them drive in by themselves (tm_bots_director.cpp). The PC that drives them (the session's master, not always the room's host) puts only those in who are really stuck: 12 s on the same spot (they back out of what holds them two or three times in that),
 *           or outside for 50 s; one every .8 s, and 12 s later still where a person looks at him.
 *   WALL    drawn here in front of the title's last word before a view (0010E840), with this map's height and not that of the player's own story, and for somebody who hid his HUD, too.
 *
 * The bit is taken away for a moment in each picture, between the title's movement of the cars (0010B2D4) and the end of its own work on the match (002C5EF0): there it would run its own ring. Whether the room is a cage is asked with
 * tm_cage_on(), never with the bit. Until a match is decided the bit is what it began with, whatever the host's rules say in between; from then on it is the room's again: the host may be back there and choose something else while others
 * still look at the results.
 *
 * Tests, our own builds only (tm_test_env.h; the same for all copies):
 *   TM_CAGE=1           every Death Match this copy hosts on Metro Square or Thrills and Spills is a cage, without the page
 *   TM_CAGE_LOG=1       a line a second: area, seconds left, who is outside
 *   TM_CAGE_STAYS=<s>   every area stays so long          TM_CAGE_GRACE=<s>   grace of a life
 */
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include "../../ps3recomp/libs/network/np_vlan.h"
#include "tm_cage.h"
#include "tm_cage_clock.h"
#include "tm_cage_places.h"
#include "tm_guest.h"
#include "tm_online.h"
#include "tm_pointer.h"
#include "tm_test_env.h"
#include "tm_watch.h"
#include "tm_watch_in.h"
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

using namespace tm_watch_in;
namespace {
constexpr float GRACE = 30 /* seconds of a life, and anew when the cage moves (the owner, 2027-01-01; 150 before) */, LOSS = 0.4f /* each 1/30 s; the story has 0.1875, 00F40F60 */, BOT_STUCK = 12 /* s he has not got .. */, BOT_STEP = 60 /* .. so many ft away */, BOT_LONG = 50 /* s outside */, BOT_SEEN = 12 /* s more while a person looks at him */, BOT_GAP = 0.8f /* s between two */;
constexpr uint32_t RING = 0x0120ADE0u, R_BOX = 0x10u, R_MIDDLE = 0x20u, R_ARROWS = 0x58u, R_GAUGE = 0x90u, R_HUM = 0xD0u, R_COLOUR = 0x7A0u, R_RUNS = 0x7A9u, R_FLOOR = 0x7ACu, R_LEFT = 0x7B0u, R_AREA = 0x7C0u, R_STEP = 0x7C8u, R_SQUARE = 0x7CCu, R_USED = 0x814u,
    AREAS4 = 0x00F40F70u, AREAS7 = 0x00F41010u, FLOORS = 0x00F421A0u, BITS = 0x016519ECu, BITS_LAST = 0x01651A54u /* the title's copy of the rules at the end of a match */, RULE_MAP = 0x016519D7u, VARIATION = 0x01651A0Eu, ROOM_NUMBER = 0x01651A1Cu, TELL_ROOM = 0x01653B7Cu, MAP = 0x0121B620u, NUMBER = 0x0156CF30u,
    SCRIPT = 0x01609104u /* the online match's object */, S_ACTIVE = 0x231Cu, S_PICTURES = 0x1D20u, PAUSED = 0x017DFD98u /* and +2 */, HUD_ON = 0x00F3C4CAu, NO_HUD = 0x1D1Eu, EVENT = 0x00F37F54u /* s32: the event of the story, below 0: the player's own */, VOICE = 0x0192DC3Cu, ALARM = 0x0191AC74u, CLIENT_SIZE = 0xE8u;
constexpr uint32_t V_SAFE = 0x4D4Cu, V_KIND = 0x94u, V_GONE = 0x96u, D_PLACE = 0x951Cu, P_VIEW = 0x174u, P_CAMERA = 0x175u, P_FLAGS = 0x17Bu, N_AT = 0x40u;
constexpr uint32_t GRACE_IS = 0x00F40F64u /* f32, 150: the title's own grace, for its two events of the story */;
constexpr uint32_t CREATED = 0x002C766Cu, STARTED = 0x002C7FC8u, PICTURE = 0x002C5EF0u, VIEW = 0x0010E840u;
constexpr uint32_t GREEN = 0x00C000FFu, RED = 0xC00000FFu, TINT = 0x00FBB0D4u, TINT_IS = 0x34u, TINT_SIZE = 0x24A0u /* of a camera */, EDGE = 0x0190AE20u /* 3 f32 a view */;
enum { MOVED = 0x153, SOON = 0x154, GRACE_OVER = 0x15B, FIVE = 0x15C, TEN = 0x15D, THIRTY = 0x15E, GRACE_BEGINS = 0x15F, FIRST_WARNING = 0x161, NEAR_DEATH = 0x162, WARNING = 0x163 };

std::atomic<bool> s_on{ false }; bool s_room, s_run, s_put, s_ended, s_away /* the bit, for the moment */, s_had; uint32_t s_level; CageClock s_clock;
struct Man { float used = 0, owed = 0, out = 0 /* a bot's seconds outside */, still = 0, x = 0, y = 0 /* .. on the same spot */, was_in = 0, was_out = 0; bool warned = false; } s_man[PLACES]; float s_quiet = 100; int s_said_soon = -1; double s_cost; uint64_t s_pictures;
struct Word { uint8_t ip[4]; uint32_t number, ms; int64_t at; bool host; } s_word; bool s_news; int64_t s_other; std::mutex s_ear;

#ifdef TM_CAGE_TEST_CLOCK      /* tests/cage/ring_test.cpp */
int64_t now_ms() { return TM_CAGE_TEST_CLOCK(); }
#else
int64_t now_ms() { static const auto t0 = std::chrono::steady_clock::now(); return 1000 + std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count(); }
#endif
double seconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void wf(uint32_t a, float f) { union { float f; uint32_t u; } x; x.f = f; vm_write32(a, x.u); }
bool ptr(uint32_t p) { return p >= 0x10000u && p < 0xC0000000u; }
bool online() { return (int32_t)vm_read32(CLIENT) > 0; }
bool bit() { return vm_read8(BITS) >> 3 & 1u; }
void bit(bool on) { const uint8_t v = vm_read8(BITS), w = on ? v | 8u : v & ~8u; if (v != w) vm_write8(BITS, w); }
float number(const char* e, float own) { const float v = e ? (float)atof(e) : 0; return v > 0 ? v : own; }
float grace() { static const float g = number(tm_test_env("TM_CAGE_GRACE"), GRACE); return g; }
void log(const char* text) { fprintf(stderr, "[cage] %s\n", text); fflush(stderr); }

/* ---- the host's word ---- */
void heard(const uint8_t ip[4], const void* data, uint32_t len)      /* the network's thread */
{
    const uint8_t* const b = (const uint8_t*)data; if (len < NP_SIDE_HEAD + 8u || b[1] != NP_SIDE_VERSION || b[2] != NP_C_CLOCK) return;
    const uint8_t* const p = b + NP_SIDE_HEAD; const uint32_t ms = (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; if (ms > 86400000u) return; np_vlan_quality_t q; const int way = np_vlan_quality(ip, &q) && q.rtt_ms > 0 && q.rtt_ms < 2000 ? q.rtt_ms / 2 : 0;
    std::lock_guard<std::mutex> hold(s_ear); memcpy(s_word.ip, ip, 4); s_word.number = np_side_ask(b); s_word.ms = ms + (uint32_t)way; s_word.host = b[3] & 1u; s_word.at = now_ms(); s_news = true;
}
bool other(const Word& w)      /* the host of the match that runs here has had another number for four seconds: the room's rules did not reach this PC in time. His areas count */
{
    uint8_t h[4]; if (!w.host || !s_clock.runs || w.number == s_clock.number || tm_net_own() || !tm_net_host(h) || memcmp(h, w.ip, 4)) return false; if (!s_other) s_other = w.at; if (w.at - s_other < 3500) return false;
    s_other = 0; s_clock.load(w.number, s_clock.map, false); s_clock.begin(w.at); s_said_soon = -1; log("the host's room has another number than this PC knew: his is taken"); return true;
}
void listen()
{
    Word w; { std::lock_guard<std::mutex> hold(s_ear); if (!s_news) return; w = s_word; if (w.number != s_clock.number && now_ms() - w.at < 8000 && !other(w)) return; s_news = false; }      /* of a match this PC has not loaded yet: it stays for a moment */
    uint8_t h[4]; if (!(w.host ? !tm_net_own() && tm_net_host(h) && !memcmp(h, w.ip, 4) : tm_net_own() && !s_clock.knows)) return;
    if (w.number != s_clock.number) return; s_other = 0;
    const bool knew = s_clock.knows; const int64_t was = s_clock.zero; s_clock.word(w.ms, w.at); if (!knew || s_clock.zero != was) { char t[120]; snprintf(t, sizeof t, "the %s says %.1f s%s", w.host ? "host" : "others", w.ms / 1000.0, knew ? "" : ": now this PC knows it"); if (knew) snprintf(t + strlen(t), 40, ", this PC was %+lld ms off", (long long)(s_clock.zero - was)); log(t); }
}
void tell(int64_t now)
{
    uint8_t b[NP_SIDE_HEAD + 8] = {}, ip[4], h[4] = {}; const bool own = tm_net_own(); if (!own && !tm_net_host(h)) return; uint8_t* const p = np_side_head(b, NP_VLAN_CAGE, NP_C_CLOCK, own, s_clock.number); const uint32_t ms = (uint32_t)s_clock.time(now); for (int k = 0; k < 4; k++) p[k] = (uint8_t)(ms >> (24 - 8 * k)); p[4] = (uint8_t)s_clock.step;
    if (!own) { np_vlan_side(h, b, sizeof b); return; }
    for (uint32_t c = 0; c < PEOPLE; c++) { const uint32_t row = CLIENTS + c * CLIENT_SIZE; if (c == vm_read32(NUMBER) || (int32_t)vm_read32(row) < 0) continue; char s[17]; for (uint32_t k = 0; k < 16; k++) s[k] = (char)vm_read8(row + 0x10u + k); s[16] = 0;
        unsigned n[4]; char more; if (sscanf(s, "%3u.%3u.%3u.%3u%c", &n[0], &n[1], &n[2], &n[3], &more) != 4 || n[0] != 10 || n[1] != 77 || n[2] > 255 || n[3] > 255) continue; for (int k = 0; k < 4; k++) ip[k] = (uint8_t)n[k]; np_vlan_side(ip, b, sizeof b); }
}

/* ---- the title's object: wall, radar and HUD read it ---- */
uint32_t row(int area) { return (s_clock.map == 4 ? AREAS4 : AREAS7) + 16u * (uint32_t)area; }
void fill(int64_t now)
{
    const int a = s_clock.area(); vm_write8(RING + R_RUNS, a >= 0); if (a < 0) return;
    const uint32_t at = row(a); const float x0 = vm_f32(at), x1 = vm_f32(at + 4), y0 = vm_f32(at + 8), y1 = vm_f32(at + 12); const uint32_t floor = vm_read32(FLOORS + 0x28u * (uint32_t)s_clock.map + 4u * (uint32_t)a);
    vm_write32(RING, row(0)); for (uint32_t i = 0; i < 16; i += 4) vm_write32(RING + R_BOX + i, vm_read32(at + i)); wf(RING + R_MIDDLE, (x0 + x1) / 2); wf(RING + R_MIDDLE + 4, (y0 + y1) / 2); vm_write32(RING + R_MIDDLE + 8, floor); vm_write32(RING + R_MIDDLE + 12, 0); vm_write32(RING + R_FLOOR, floor);
    wf(RING + R_LEFT, (float)s_clock.left(now)); wf(RING + R_LEFT + 4, s_clock.stays / 1000.0f); vm_write32(RING + R_AREA, (uint32_t)a); vm_write32(RING + R_STEP, (uint32_t)(s_clock.step % 20)); vm_write32(RING + R_SQUARE, 1);
    for (uint32_t i = 0; i < PLACES; i++) wf(RING + R_USED + 4 * i, std::min(s_man[i].used, grace()));      /* the title has two of them and other data behind; nobody reads those colours. Its gauge and its seconds count against GRACE_IS: hud() */
}
bool inside(float x, float y) { const int a = s_clock.area(); if (a < 0) return true; const uint32_t at = row(a); return x >= vm_f32(at) && x <= vm_f32(at + 4) && y >= vm_f32(at + 8) && y <= vm_f32(at + 12); }
struct Seen { uint32_t v = 0, node = 0; bool lives = false, in = true; };
Seen look(uint32_t place)
{
    Seen s; const uint32_t v = vehicle(place), n = v ? vm_read32(v + V_NODE) : 0; if (!ptr(n)) return s; s.v = v; s.node = n; s.lives = on_map(place) && !(vm_read32(v + V_ON_MAP) >> 31) && vm_read8(v + V_GONE) != 1 && vm_f32(v + V_HEALTH) > 0; s.in = inside(vm_f32(n + N_AT), vm_f32(n + N_AT + 4)); return s;
}
/* The people who play at this PC: place and view (below 0: none). */
bool person(uint32_t k, uint32_t& place, int& view)
{
    const uint32_t p = vm_read32(ME + 4 * k), d = ptr(p) ? vm_read32(p + P_CAR) : 0; if (!ptr(d)) return false; const uint32_t w = vm_read32(d + C_WHO); view = (int8_t)vm_read8(p + P_VIEW); place = vm_read32(d + D_PLACE); return (w & 0x10u) && (w & 1u) && !(w & 2u) && view >= 0 && place < PLACES && !tm_watches(place);
}
uint32_t colour(int view)
{
    uint32_t place; int v; for (uint32_t k = 0; k < 4; k++) if (person(k, place, v) && v == view) return look(place).in ? GREEN : RED;
    const int f = tm_watch_view() && way() != FREE ? followed() : -1; return f >= 0 && !look((uint32_t)f).in ? RED : GREEN;      /* who watches: that of the one he looks at */
}
void hide_gauge(uint32_t view) { if (const uint32_t n = view < 2 ? vm_read32(RING + R_ARROWS + 8 + 4 * view) : 0; ptr(n)) vm_write8(n + 0xF, vm_read8(n + 0xF) & 0x7F); }
void hide_arrows() { for (uint32_t i = 0; i < 16; i += 4) if (const uint32_t n = vm_read32(RING + R_ARROWS + i); ptr(n)) vm_write8(n + 0xF, vm_read8(n + 0xF) & 0x7F); }

/* ---- a level begins, a level is over ---- */
void begin(uint32_t map, const char* when)
{
    const bool cage = s_room && online() && vm_read8(MODE) == 0 && tm_cage_map(map) && !vm_read8(VARIATION); const uint32_t n = vm_read32(ROOM_NUMBER); if (s_run == cage && (!cage || (s_clock.number == n && s_clock.map == (int)map))) return;
    s_run = cage; s_ended = false; if (!cage) { if (s_room && online()) log("this match has no areas (another type, map or part of a map): no ring"); return; }
    s_clock.whole = (int32_t)(number(tm_test_env("TM_CAGE_STAYS"), 0) * 1000); s_clock.load(n, (int)map, vm_read32(STATE) < 9u); for (Man& m : s_man) m = Man(); s_quiet = 100; s_said_soon = -1; s_other = 0; s_cost = 0; s_pictures = 0; listen();
    char t[160]; snprintf(t, sizeof t, "map %u, number %08X, %s (%s)%s, areas stay %.1f %.1f %.1f %.1f s ..", map, n, s_clock.first ? "from the beginning" : "joined late", when, s_clock.knows ? ", the ring is known" : "", s_clock.length(0) / 1000.0, s_clock.length(1) / 1000.0, s_clock.length(2) / 1000.0, s_clock.length(3) / 1000.0); log(t);
}
void finish()
{
    if (s_run) { char t[200]; snprintf(t, sizeof t, "over after %.0f s, %d moves; %.4f ms a picture", s_clock.time(now_ms()) / 1000.0, s_clock.step, s_pictures ? s_cost * 1000 / (double)s_pictures : 0); log(t);
        for (uint32_t i = 0; i < PLACES; i++) if (const Man& m = s_man[i]; m.was_in + m.was_out > 1) { snprintf(t, sizeof t, "place %u%s: %.0f s inside, %.0f s outside", i, vm_read32(driver_of(i) + C_WHO) & 2u ? " (bot)" : "", m.was_in, m.was_out); log(t); } }
    if (!s_ended) bit(s_room); s_run = s_ended = false; s_level = 0;
}
bool holds() { return s_level && !s_ended; }
void hold_bit()      /* once a frame, before the title reads anything */
{
    const uint32_t l = vm_read32(LEVEL); if (s_level && l != s_level && (ptr(l) || !l)) finish();
    if (vm_read8(MODE) == 7) { s_room = false; s_on = false; s_put = bit(); return; }      /* the story's own cage */
    if (!holds()) { s_room = bit(); s_on = s_level ? s_run : s_room; return; }
    if (vm_read32(STATE) >= 10u) { if (bit() == s_put) bit(s_room); s_ended = true; if (s_run) { hide_arrows(); log("the match is decided: the ring stands"); } return; }
    if (bit() != s_put) s_room = bit(); bit(s_run); s_put = s_run; s_on = s_run;
}

/* ---- the picture of a match ---- */
tm_ppu_fn s_created, s_started, s_picture, s_view;
void created(ppu_context* ctx)      /* the match's object is made: LEVEL is set in here */
{
    if (online()) { hold_bit(); if (s_level) finish(); begin(vm_read8(RULE_MAP), "level"); bit(s_run); s_put = s_run; s_on = s_run; s_level = 1; }
    else if (vm_read8(MODE) != 7) bit(false);      /* CHALLENGE against the computer has none: a room's rules may have left it */
    s_created(ctx); drain(ctx); if (s_level) s_level = vm_read32(LEVEL);
}
void started(ppu_context* ctx)      /* the level is loaded: with the bit the title makes its arrows and clears its object here */
{
    if (s_level) { begin(vm_read32(MAP), "start"); bit(s_run); s_put = s_run; s_on = s_run; }
    s_started(ctx); drain(ctx); if (s_run) { hide_arrows(); fill(now_ms()); }
}
void calm(ppu_context* ctx, uint32_t k)      /* the red of a picture outside without grace: the title takes it away when he is back inside, never when he has died or the match is over */
{
    const uint32_t p = vm_read32(ME + 4 * k); if (!ptr(p)) return; const uint32_t t = TINT + TINT_SIZE * vm_read8(p + P_CAMERA); const int v = (int8_t)vm_read8(p + P_VIEW); if (v < 0 || v > 3 || vm_read8(p + P_CAMERA) > 3 || vm_read8(t + TINT_IS) != 3) return;
    Frame f(ctx); f.call(0x000DDB10u, t); for (uint32_t i = 0; i < 12; i += 4) wf(EDGE + 12u * (uint32_t)v + i, 0);
}
void say(Frame& f, uint32_t line) { f.call(0x00623B88u, VOICE, line); }      /* the announcer, unless he speaks */
void people(ppu_context* ctx, float dt)
{
    bool begins = false, alarm = false; s_quiet += dt;
    for (uint32_t k = 0; k < 4; k++) {
        uint32_t place; int view; if (!person(k, place, view)) continue; Man& m = s_man[place]; const Seen s = look(place);
        if (!s.lives) { m.used = m.owed = 0; m.warned = false; calm(ctx, k); continue; }      /* the next life has a grace of its own */
        Frame f(ctx); if (k < 2) if (const uint32_t g = RING + R_GAUGE + 0x14u * k; vm_read32(g + 4)) { f.c->fpr[1] = m.used / grace(); f.call(0x00678790u, g); f.call(0x00678928u, g, 0); }
        if (s.in) { m.warned = false; m.owed = 0; continue; }
        const float before = grace() - m.used, left = before - dt; m.used = std::min(m.used + dt, grace()); if (!m.warned) { m.warned = true; if (left > 0 && !begins) { begins = true; say(f, GRACE_BEGINS); } }
        const auto passes = [&](float at) { return before > at && left <= at; }; if (passes(0)) { say(f, GRACE_OVER); fprintf(stderr, "[cage] place %u: the grace is over, health %.1f\n", place, vm_f32(s.v + V_HEALTH)); fflush(stderr); } else if (passes(5)) say(f, FIVE); else if (passes(10)) say(f, TEN); else if (passes(30)) say(f, THIRTY);
        const bool spared = vm_f32(s.v + V_SAFE) > 0, held = vm_read8(player(place) + P_FLAGS) >> 5 & 1u; if (left > 0) { if (left <= 10 && !spared && !held) say(f, FIRST_WARNING); continue; }
        if (spared) continue; if (!alarm) { alarm = true; f.call(0x00628878u, ALARM, 0, 1, 3); } if (held) continue;
        m.owed += dt * 30 * LOSS; if (m.owed < LOSS) continue; const float points = LOSS * (float)(int)(m.owed / LOSS); m.owed -= points; const uint32_t v = s.v;
        { Frame g(ctx); ppu_context* const c = g.c; c->fpr[1] = points; c->gpr[9] = 0; c->gpr[10] = 0; c->gpr[3] = v; c->gpr[4] = 0; c->gpr[5] = (uint64_t)(int64_t)-2; c->gpr[6] = v; c->gpr[7] = place; c->gpr[8] = place; g.run(0x001BADD8u); }
        const float h = vm_f32(v + V_HEALTH); if (h <= 0) { fprintf(stderr, "[cage] place %u died outside\n", place); fflush(stderr); continue; }
        if (h < 0.1f * vm_f32(v + V_MOST) && s_quiet >= 5) { say(f, NEAR_DEATH); s_quiet = 0; } else if (s_quiet >= 10) { say(f, WARNING); s_quiet = 0; } }
}
float feet_outside(const Seen& s) { const int a = s_clock.area(); if (a < 0) return 0; const uint32_t at = row(a); const float x = vm_f32(s.node + N_AT), y = vm_f32(s.node + N_AT + 4), w = std::max({ vm_f32(at) - x, x - vm_f32(at + 4), 0.0f }), h = std::max({ vm_f32(at + 8) - y, y - vm_f32(at + 12), 0.0f }); return std::sqrt(w * w + h * h); }
bool too_late(const Seen& s, Man& m, float dt)
{
    const float x = vm_f32(s.node + N_AT), y = vm_f32(s.node + N_AT + 4); if (m.still <= 0 || std::hypot(x - m.x, y - m.y) > BOT_STEP) { m.x = x; m.y = y; m.still = 0; } m.still += dt; const float over = std::max(m.still - BOT_STUCK, m.out - BOT_LONG);
    return over >= BOT_SEEN || (over >= 0 && !tm_cage_seen(x, y, vm_f32(s.node + N_AT + 8)));
}
void bots(ppu_context* ctx, float dt)
{
    static float gap; gap += dt; int next = -1; float most = -1;
    static float shown; shown += dt; static const bool all = tm_test_env("TM_CAGE_LOG") != nullptr; const bool write = all && shown >= 1; if (write) shown = 0; char t[400]; int n = 0;
    for (uint32_t i = 0; i < PLACES; i++) {
        Man& m = s_man[i]; const uint32_t who = vm_read32(driver_of(i) + C_WHO); if (tm_watches(i) || !(who & 3u)) { m.out = 0; continue; } const Seen s = look(i); if (!s.lives) { m.out = 0; continue; } (s.in ? m.was_in : m.was_out) += dt;
        if (write && !s.in && n < 340) n += snprintf(t + n, sizeof t - (size_t)n, " %u%s:%.0f", i, who & 2u ? "b" : "", who & 2u ? m.out : m.used);
        if (s.in || !(who & 2u)) { m.out = m.still = 0; continue; } m.out += dt; if (vm_read8(s.v + V_KIND) != 1) continue;      /* a helicopter's routines are not a car's: with it the title calls address 0 here */
        const float feet = feet_outside(s); if (too_late(s, m, dt) && feet > most) { most = feet; next = (int)i; } }
    if (next >= 0 && gap >= BOT_GAP) { Frame f(ctx); if (f.call(0x0025773Cu) & 0xFFu) {      /* else another PC drives them */
        Man& m = s_man[next]; gap = 0; const bool put = tm_cage_places_put(ctx, (uint32_t)next); fprintf(stderr, "[cage] bot %d was outside for %.1f s, on the same spot for %.1f, %.0f ft away: %s\n", next, m.out, m.still, most, put ? "back inside" : "no place for it"); fflush(stderr); m.out = m.still = 0; } }
    if (write) { t[n] = 0; fprintf(stderr, "[cage] %.1f s, step %d, area %d, %.1f s left, wall %08X, health %.1f, outside:%s\n", s_clock.time(now_ms()) / 1000.0, s_clock.step, s_clock.area(), s_clock.left(now_ms()), vm_read32(RING + R_COLOUR), my_place() >= 0 && look((uint32_t)my_place()).v ? vm_f32(look((uint32_t)my_place()).v + V_HEALTH) : 0.0f, n ? t : " nobody"); fflush(stderr); }
}
void hud(ppu_context* ctx)      /* the title's: OUT OF CAGE, GRACE PERIOD, RING ACTIVE, the arrow, the red edge. It asks for the car of each player and has colours and arrows for two views only */
{
    int n = 0; bool all = true; for (uint32_t k = 0; k < 4; k++) { uint32_t place; int view; const uint32_t p = vm_read32(ME + 4 * k); if (!ptr(p)) continue; if (person(k, place, view)) { n++; all &= view < 2 && look(place).v != 0; } else if ((int8_t)vm_read8(p + P_VIEW) >= 0 && ptr(vm_read32(p + P_CAR)) && (vm_read32(vm_read32(p + P_CAR) + C_WHO) & 0x13u) == 0x11u) all = false; }
    if (n && all) { const uint32_t his = vm_read32(GRACE_IS); wf(GRACE_IS, grace()); { Frame f(ctx); f.call(0x0017F8C0u, RING); } vm_write32(GRACE_IS, his); /* "Grace Period 99" stood there with 20 s left */ } else hide_arrows();
    for (uint32_t k = 0; k < 4; k++) { uint32_t place; int view; if (person(k, place, view) && !look(place).lives) hide_gauge((uint32_t)view); }      /* he has just blown up: the title leaves the gauge where the camera was, and it lay on the list of all drivers that opens then, falling as the camera rose */
    for (int v = 0; v < 2; v++) vm_write32(RING + R_COLOUR + 4u * (uint32_t)v, colour(v));
}
void picture(ppu_context* ctx)
{
    s_picture(ctx); drain(ctx); if (s_away) { s_away = false; if (s_run && !s_ended && vm_read32(STATE) >= 10u) vm_write8(BITS_LAST, vm_read8(BITS_LAST) | 8u);      /* the copy of the rules was made just now, without the bit */
        bit(s_had); } if (s_level && s_run && vm_read32(STATE) >= 10u) for (uint32_t k = 0; k < 4; k++) calm(ctx, k);
    if (!holds() || !s_run) return; const double began = seconds();
    const uint32_t l = vm_read32(LEVEL), state = vm_read32(STATE); const int64_t now = now_ms(); static int64_t was; const float dt = std::clamp((float)(now - was) / 1000.0f, 0.0f, 0.25f); was = now; if (l != s_level) return;
    listen(); const bool active = state == 9u && vm_read8(l + S_ACTIVE); if (active) s_clock.begin(now); if (state >= 10u) return;
    const CageClock::What w = s_clock.tick(now); fill(now);
    if (static int step; step != s_clock.step) { step = s_clock.step; for (Man& m : s_man) { m.used = m.owed = 0; m.warned = false; } for (uint32_t k = 0; k < 4; k++) calm(ctx, k); }      /* another area: nobody pays for the way to it */
    if (w != CageClock::NOTHING) { for (Man& m : s_man) m.out = 0; fprintf(stderr, "[cage] %.1f s: step %d, area %d for %.1f s%s\n", s_clock.time(now) / 1000.0, s_clock.step, s_clock.area(), s_clock.stays / 1000.0, w == CageClock::SET ? " (the clock was wrong)" : ""); fflush(stderr); }
    tm_cage_places_tick(ctx); if (s_clock.due(now, tm_net_own(), w != CageClock::NOTHING)) tell(now);
    if (!active || s_clock.area() < 0 || (int32_t)vm_read32(l + S_PICTURES) <= 30) { hide_arrows(); return; }
    { Frame f(ctx); f.call(0x00605734u, RING + R_HUM); if (w == CageClock::MOVED) say(f, MOVED); else if (s_said_soon != s_clock.step && s_clock.left(now) <= 7 && s_clock.stays > 7000) { s_said_soon = s_clock.step; if (s_clock.left(now) > 6) say(f, SOON); } }
    people(ctx, dt); bots(ctx, dt); fill(now); if (tm_match_menu() /* online the match goes on behind it */ || vm_read8(l + NO_HUD) || !vm_read8(HUD_ON)) { hide_arrows(); for (int v = 0; v < 2; v++) vm_write32(RING + R_COLOUR + 4u * (uint32_t)v, colour(v)); } else hud(ctx);
    s_cost += seconds() - began; s_pictures++;
}
void view(ppu_context* ctx)      /* (?, view): the wall, then the title's own last words without its wall */
{
    if (!s_run) { s_view(ctx); return; }
    const uint32_t script = vm_read32(SCRIPT), n = (uint32_t)ctx->gpr[4]; if (ptr(script) && vm_read8(script + S_ACTIVE) && vm_read32(STATE) > 8u && s_clock.area() >= 0) {
        const uint32_t event = vm_read32(EVENT); const uint8_t shown = vm_read8(HUD_ON); vm_write32(EVENT, s_clock.map == 7 ? 8u : 2u); vm_write8(HUD_ON, 1);      /* 200 ft in areas 4 and 7 of Thrills and Spills, which lie on hills, 60 ft elsewhere */
        { Frame f(ctx); f.call(0x00181A78u, RING, RING + R_BOX, colour((int)n)); } vm_write32(EVENT, event); vm_write8(HUD_ON, shown); }
    const bool was = bit(); bit(false); s_view(ctx); drain(ctx); bit(was);
}
void hook(uint32_t at, tm_ppu_fn& old, void (*ours)(ppu_context*)) { old = ppu_lookup_function(at); if (old) ppu_register_function(at, ours); else fprintf(stderr, "[cage] no function 0x%08X\n", at); }
}   // namespace

bool tm_cage_on() { return s_on.load(std::memory_order_relaxed); }
void tm_cage_set(bool on) { s_room = on; if (!s_level) s_on = on; if (!holds()) bit(on); }
bool tm_cage_map(uint32_t level) { return level == 4 || level == 7; }
int tm_cage_zone(float box[4], float* left)
{
    const int a = s_run ? s_clock.area() : -1; if (box) for (uint32_t i = 0; i < 4; i++) box[i] = a < 0 ? 0 : vm_f32(row(a) + 4 * i); if (left) *left = a < 0 ? 0 : (float)s_clock.left(now_ms()); return a;
}
int tm_cage_next() { return s_run ? s_clock.next() : -1; }

void tm_cage_updated() { if (s_level && !s_away) { s_had = bit(); s_away = true; bit(false); } }      /* hle_extra.cpp: the cars, pickups and bots have moved (0010B2D4). What comes now is the title's ring; picture() gives the bit back */
void tm_cage_frame(ppu_context*)      /* hle_extra.cpp: once a frame, in menus too */
{
    static bool done; if (!done) { done = true; tm_cage_places_hook(); np_vlan_side_to(NP_VLAN_CAGE, heard); hook(CREATED, s_created, created); hook(STARTED, s_started, started); hook(PICTURE, s_picture, picture); hook(VIEW, s_view, view); }
    hold_bit(); static const bool test = tm_test_env("TM_CAGE") && atoi(tm_test_env("TM_CAGE"));
    if (test && !s_level && !s_room && online() && tm_net_own() && vm_read32(STATE) == 2u && vm_read8(MODE) == 0 && tm_cage_map(vm_read8(RULE_MAP))) { tm_cage_set(true); vm_write8(VARIATION, 0); vm_write8(TELL_ROOM, 1); log("test: this room is a cage now"); }
}
