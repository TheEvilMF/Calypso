// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Joining a room. BCUS98106 1.06. People who join at the same time waited for each other, and for those who had given up meanwhile: "Unable to join" (2026-12-28, measured 2026-12-29).
 *
 * The title's library lets somebody in when he is connected to EVERYBODY on the host's list, other newcomers included, and a place on that list outlives the person: one who left before there was a
 * connection to him stayed there for good. Here:
 *   a newcomer waits only for those who came before him (0x00703B34); those who come later wait for him, as they do for everybody in the room;
 *   "he is gone" from the host counts always (0x00704080);
 *   the end of a connection that belongs to nobody ends that one, not the whole join (0x007039B0);
 *   the host drops a newcomer who has gone silent after 7.5 s, not after 20 (tm_join_silence), after 3 s when his program says nothing any more (host_line), and at once when the players' network has no way to him;
 *   and the first of those on the way when he gets nowhere for 6 s while somebody waits behind him (stuck).
 * All of these functions are reached through a table (ppu_register_function). They run on the library's thread, with its lock.
 */
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <random>
#include <string>
#include <vector>
#include <windows.h>
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "np_vlan.h"
#include "tm_join.h"
#include "tm_online.h"
#include "tm_door.h"
#include "tm_patience.h"
#include "tm_watch.h"
#include "tm_test_env.h"
void tm_notice(const char* text);      /* tm_notice.cpp */
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));

namespace {
constexpr uint32_t STEP = 0x80u /* the page's: 1 to 3 while it joins */, NOW = 0x00F52C30u, SEATS = TM_AT_PLACES_OF /* s8 [number][controller]: his place */, CLIENTS = TM_AT_CLIENTS, CLIENT = 0xE8u, C_WATCHES = 0xE6u;
/* The library's session: its list of people, how many places it has, the numbers of the host and of this player (0xFFFF: none), whether everybody is connected to everybody. */
constexpr uint32_t S_LIST = 4u, S_MANY = 0x10u, S_HOST = 0x16u, S_OWN = 0x18u, S_SKIP = 0x8Cu, S_ALL = 0x90u, NOBODY = 0xFFFFu;
/* One of the list. State: 0 free, 1 and 2 a connection is being made (1: to the host), 3 it stands, 4 it stands and he is the host, 5 it has ended, 6 the host is asked whether he is still there, 7 this player, waiting, 8 this player, in, 9 this player, host.
 * His addresses: E_TO + A_SIZE * i. E_ORDER: counts up at the host, whoever came first has the lower one. */
constexpr uint32_t ENTRY = 0x270u, E_LINK = 4u /* 6: it stands */, E_TO = 0x38u, E_TOS = 0x1A0u, E_TOLD = 0x1A4u /* our own addresses are on the way to him */, E_CONN = 0x1DCu, E_UP = 0x1E0u /* it stands */, E_ORDER = 0x1FCu;
constexpr uint32_t A_SIZE = 0x28u, A_PORT = 8u, A_ANSWER = 0x14u, A_TRIES = 0x1Cu, A_SINCE = 0x20u /* the last knock: seconds */;
constexpr uint32_t C_IP = 8u, C_VARIES = 0x60u, C_TAKES = 0x64u /* measured; 0: nothing yet */, C_AGAIN = 0x6Cu /* us until it repeats itself (twice that the first time) */, C_AGAIN_0 = 0x10Cu /* its start value */;      /* a connection's; its first word: 0xC being made, 0x1B it stands */
constexpr uint32_t MOST = 32u;
int64_t ms() { using namespace std::chrono; return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count(); }

uint32_t s_session;      /* the one there is; 0: none (also read by runs\w29_lib.ps1, by its name) */
void (*s_stands)(ppu_context*), (*s_waits)(ppu_context*), (*s_told)(ppu_context*), (*s_ended)(ppu_context*), (*s_left)(ppu_context*), (*s_update)(ppu_context*), (*s_lines)(ppu_context*);

/* What the log says about each of them, taken when the list is whole. */
struct Row { uint32_t state, link, conn, ip, tries, answers, told, tos, order; };
std::mutex s_lock; Row s_rows[MOST]; uint32_t s_nrows; uint16_t s_own = NOBODY, s_its_host = NOBODY; uint32_t s_skip;

/* Our own tests (tm_test_env.h): TM_JOIN_OLD=1 none of the repairs; TM_JOIN_QUIET=ms instead of 7500; so many ms after this player got his number (TM_JOIN_DIE=ms) the program is ended, or with TM_JOIN_MUTE=1 its library stands still (2: only its upper half)
 * while the players' network goes on. TM_JOIN_TEST names a file that is read once a second and says the same without TM_JOIN_, so that one run can try both ways. */
struct Test { bool on = false, old = false; int fast = 2; uint32_t quiet = 7500; int die = -1, mute = 0, many = 8; } s_test; bool s_mute;
void test_word(const char* t)
{
    const auto n = [t](const char* w, int none) { const char* p = strstr(t, w); return p ? atoi(p + strlen(w)) : none; };
    Test n_ = {}; n_.on = true; n_.old = n("OLD=", 0) != 0; n_.fast = n_.old ? 0 : n("FAST=", 2); n_.quiet = (uint32_t)n("QUIET=", 7500); n_.die = n("DIE=", -1); n_.mute = n("MUTE=", 0); n_.many = n("MANY=", 8);
    if (n_.old != s_test.old || n_.fast != s_test.fast || n_.quiet != s_test.quiet || n_.die != s_test.die || n_.mute != s_test.mute || n_.many != s_test.many) { fprintf(stderr, "[join] TEST: %s\n", t); fflush(stderr); }
    s_test = n_; if (!n_.mute) s_mute = false;
}
void test_look()
{
    static const char* file, *one[4]; static int64_t next; static bool first = true;
    if (first) { first = false; file = tm_test_env("TM_JOIN_TEST"); std::string all; for (const char* w : { "OLD", "FAST", "QUIET", "DIE", "MUTE", "MANY" }) if (const char* v = tm_test_env((std::string("TM_JOIN_") + w).c_str())) all += std::string(w) + "=" + v + " "; if (!all.empty()) test_word(all.c_str()); }
    if (!file || ms() < next) return;
    next = ms() + 1000; char t[200] = ""; if (FILE* f = fopen(file, "rb")) { const size_t n = fread(t, 1, sizeof t - 1, f); t[n] = 0; fclose(f); t[strcspn(t, "\r\n")] = 0; } test_word(t);
}
void test_end(uint32_t own)      /* what happens to people who are in the middle of it */
{
    static uint32_t was = NOBODY; static int64_t since; if (own != was) { was = own; since = ms(); }
    if (own == NOBODY || s_mute || (s_test.die < 0 && !s_test.mute) || ms() < since + (s_test.die < 0 ? 100 : s_test.die)) return;
    if (s_test.mute) { s_mute = true; fprintf(stderr, "[join] TEST: the library stands still now\n"); fflush(stderr); return; }
    fprintf(stderr, "[join] TEST: this program ends now\n"); fflush(stderr); TerminateProcess(GetCurrentProcess(), 9);
}

/* The list, if this is a session of the players' network. all: everybody is connected to everybody; a guest knows that when he has his number. */
struct List { uint32_t s, at, many, own, host; bool all; uint32_t operator[](uint32_t i) const { return at + ENTRY * i; } bool is_host() const { return own != NOBODY && own == host; } };
bool list_of(uint32_t s, List& l)
{
    if (!s || !np_vlan_on()) return false;
    l = { s, vm_read32(s + S_LIST), vm_read16(s + S_MANY), vm_read16(s + S_OWN), vm_read16(s + S_HOST), vm_read32(s + S_ALL) == 1u };
    return l.at && l.many && l.many <= MOST && (l.own == NOBODY || l.own < l.many);
}
uint32_t state(uint32_t e) { return vm_read32(e); }
bool pending(uint32_t st) { return st == 1u || st == 2u || st == 5u || st == 6u; }      /* a join waits for one in this state */
bool later(uint32_t e, uint32_t mine) { const uint32_t n = vm_read16(e + E_ORDER); return n && mine && (int16_t)(uint16_t)(n - mine) > 0; }
void clear(ppu_context* ctx, uint32_t s, uint32_t e) { Frame f(ctx); f.call(0x006FC670u, s, e); }      /* only without a connection: that one would be left over, and its end would belong to nobody */
uint32_t ip_of(uint32_t e) { const uint32_t c = vm_read32(e + E_CONN); return c ? vm_read32(c + C_IP) : vm_read32(e + E_TOS) ? vm_read32(e + E_TO) : 0; }
int way_to(uint32_t ip) { const uint8_t b[4] = { (uint8_t)(ip >> 24), (uint8_t)(ip >> 16), (uint8_t)(ip >> 8), (uint8_t)ip }; np_vlan_quality_t q; return ip >> 16 == 0x0A4Du && np_vlan_quality(b, &q) ? q.state : 0; }

std::vector<uint32_t> s_drop;      /* with s_lock: addresses whose half made connections end (the line, below) */
/* We are the host, and the players' network has no way to somebody whose connection is only half made: the library knocks for 10 s yet. Given up the way the library does it (0x00706BC0), one at a time. */
void half_made(ppu_context* ctx, const List& l)
{
    static struct { uint32_t ip; int64_t since; int was; } h[MOST]; static int64_t next; const int64_t t = ms();
    std::vector<uint32_t> drop; { std::lock_guard<std::mutex> g(s_lock); drop.swap(s_drop); }
    for (const uint32_t d : drop) for (uint32_t i = 0; i < l.many; i++) if ((state(l[i]) == 1u || state(l[i]) == 2u) && ip_of(l[i]) == d) { Frame f(ctx); f.call(0x006FADCCu, l.s, i, 2u, 0); break; }
    if (t < next) return; next = t + 100;
    for (uint32_t i = 0; i < l.many; i++) {
        const uint32_t st = state(l[i]), ip = st == 1u || st == 2u ? ip_of(l[i]) : 0; auto& a = h[i]; if (!ip) { a = {}; continue; } if (ip != a.ip) a = { ip, 0, 0 };
        const int way = way_to(ip); if (way != 4) { a.since = 0; if (way > a.was) a.was = way; continue; }
        if (!a.since) a.since = t; if (t < a.since + (a.was >= 2 ? 1000 : 3000)) continue;
        fprintf(stderr, "[join] host: no way to number %u, who was not here yet\n", i); fflush(stderr); a = {}; Frame f(ctx); f.call(0x006FADCCu, l.s, i, 2u, 0); return; }
}
/* The library's waits while a connection is made, most of the time it takes. It knocks every 500 ms, the first time after 500. And the first messages of both sides meet one that is not ready for them yet: they are dropped, and come again after 2 x 500 ms,
 * or 6 times the way there and back once that is measured, at each of the four steps (seen in the packets, 2026-12-29). For the first 1.5 s it knocks every 100 ms here (these do not count among the 21 after which it gives up), and until the connection stands the first repeat
 * comes after 2 x 200 ms. A packet that comes twice is dropped by its number. */
void hurry(const List& l)
{
    static struct { int64_t first, last[9]; } h[MOST]; const int64_t t = ms();
    for (uint32_t i = 0; i < l.many; i++) {
        const uint32_t e = l[i], st = state(e), tos = st == 1u || st == 2u ? vm_read32(e + E_TOS) : 0; auto& a = h[i]; if (!tos || vm_read32(e + E_UP)) { a = {}; continue; }
        if (!a.first) a.first = t;
        for (uint32_t k = 0; k < tos && k < 9u && t < a.first + 1500; k++) {
            const uint32_t x = e + E_TO + A_SIZE * k, n = vm_read32(x + A_TRIES); if (vm_read32(x + A_ANSWER) || !vm_read32(x + A_PORT) || t < a.last[k] + 100) continue;
            a.last[k] = t; vm_write32(x + A_SINCE, vm_read32(x + A_SINCE) - 1u); if (n) vm_write32(x + A_TRIES, n - 1u); }
        const uint32_t c = vm_read32(e + E_CONN); if (!c || vm_read32(c) - 0xCu >= 0xFu) continue;
        if (s_test.fast > 1 ? vm_read32(c + C_AGAIN) > 200000u : vm_read32(c) == 0xCu && vm_read32(c + C_AGAIN) == 500000u && !vm_read32(c + C_VARIES) && !vm_read32(c + C_TAKES)) vm_write32(c + C_AGAIN, 200000u);
        if (vm_read32(c + C_AGAIN_0) == 500000u) vm_write32(c + C_AGAIN_0, 200000u); }
}
void take_rows(const List& l)
{
    std::lock_guard<std::mutex> g(s_lock); s_nrows = l.many; s_own = (uint16_t)l.own; s_its_host = (uint16_t)l.host; s_skip = vm_read32(l.s + S_SKIP);
    for (uint32_t i = 0; i < l.many; i++) {
        const uint32_t e = l[i]; Row& r = s_rows[i]; r = { state(e), vm_read32(e + E_LINK), vm_read32(e + E_CONN) }; r.order = vm_read16(e + E_ORDER); if (r.state) r.ip = ip_of(e); if (r.state != 1u && r.state != 2u && r.state != 5u) continue;
        r.told = vm_read32(e + E_TOLD); r.tos = vm_read32(e + E_TOS); r.tries = r.tos ? ~0u : 0;
        for (uint32_t k = 0; k < r.tos && k < 9u; k++) { const uint32_t a = e + E_TO + A_SIZE * k; r.answers |= vm_read32(a + A_ANSWER); const uint32_t n = vm_read32(a + A_TRIES); if (n < r.tries) r.tries = n; } }
}

/* 0x00703B34, once in each update of the library: this player gets in when nobody on the list is in the way. State 0 it passes over (0x00703C50): that is what those who come after him look like meanwhile. They look so to the title, too,
 * which is told in here that he is in, and it is the truth: they are not. */
void waits(ppu_context* ctx)
{
    const uint32_t s = (uint32_t)ctx->gpr[3]; List l; test_look(); if (!list_of(s, l)) { s_waits(ctx); return; }
    s_session = s; if (s_test.on) test_end(l.own == l.host ? NOBODY : l.own);
    if (s_test.old || !l.all) { s_waits(ctx); drain(ctx); if (list_of(s, l)) take_rows(l); return; }
    if (l.is_host()) half_made(ctx, l);
    struct { uint32_t e, was; } hidden[MOST]; uint32_t n = 0;
    if (l.own != NOBODY && state(l[l.own]) == 7u) {
        const uint32_t mine = vm_read16(l[l.own] + E_ORDER);
        for (uint32_t i = 0; i < l.many; i++) { const uint32_t e = l[i], st = state(e); if (i != l.own && i != l.host && pending(st) && later(e, mine)) { hidden[n++] = { e, st }; vm_write32(e, 0); } } }
    s_waits(ctx); drain(ctx);
    List now; if (!list_of(s, now) || now.at != l.at) return;      /* the title has ended it meanwhile */
    for (uint32_t i = 0; i < n; i++) if (!state(hidden[i].e)) vm_write32(hidden[i].e, hidden[i].was);
    if (n && now.own != NOBODY && state(now[now.own]) == 8u)      /* he is in, and nobody asks the host any more about those whose connection had ended: an end that was theirs is theirs still */
        for (uint32_t i = 0; i < n; i++) if ((hidden[i].was == 5u || hidden[i].was == 6u) && !vm_read32(hidden[i].e + E_CONN)) clear(ctx, s, hidden[i].e);
    take_rows(now);
}
/* 0x00704080, a message for the library itself: r4 from whom, r5 what. 3 from the host: number X with this E_ORDER is gone. It ends the connection to him, and did nothing where there was none yet. */
void told(ppu_context* ctx)
{
    const uint32_t s = (uint32_t)ctx->gpr[3], from = (uint32_t)ctx->gpr[4] & 0xFFFFu, kind = (uint32_t)ctx->gpr[5], at = (uint32_t)ctx->gpr[6], size = (uint32_t)ctx->gpr[7]; List l; uint32_t who = NOBODY, order = 0;
    if (kind == 3u && !s_test.old && list_of(s, l) && l.all && from == l.host && from != l.own) { Frame f(ctx); if (!f.call(0x007080E8u, at, at + size, 2u, f.local(0), f.local(0x10u))) { who = vm_read16(f.local(2u)); order = vm_read16(f.local(4u)); } }
    s_told(ctx); drain(ctx); if (who == NOBODY || !list_of(s, l) || who >= l.many || who == l.own) return;
    const uint32_t e = l[who]; if (vm_read16(e + E_ORDER) != order || vm_read32(e + E_CONN) || !pending(state(e))) return;
    clear(ctx, s, e); fprintf(stderr, "[join] number %u is gone, says the host\n", who); fflush(stderr);
}
/* An entry's connection has ended (0x007031A4: r4 his number, r5 why: 1 told to, 2 silent or never there, 3 he hung up). Only a line in the log: the host tells the others by itself (S_SKIP is 1). */
void say_left(uint32_t s, uint32_t who, uint32_t why)
{
    List l; if (!list_of(s, l) || who >= l.many || !state(l[who]) || l.own == NOBODY) return;
    fprintf(stderr, "[join] %snumber %u gone (reason %u, he was in state %u, we in %u)%s\n", l.is_host() ? "host: " : "", who, why, state(l[who]), state(l[l.own]), l.is_host() ? ", the others are told" : ""); fflush(stderr);
}
void left(ppu_context* ctx) { say_left((uint32_t)ctx->gpr[3], (uint32_t)ctx->gpr[4] & 0xFFFFu, (uint32_t)ctx->gpr[5]); s_left(ctx); }
/* 0x007039B0, a connection has ended (r4). One that belongs to nobody on the list (he had been taken off it) threw a whole join away. */
void ended(ppu_context* ctx)
{
    const uint32_t s = (uint32_t)ctx->gpr[3], c = (uint32_t)ctx->gpr[4]; List l; if (!list_of(s, l) || !l.all) { s_ended(ctx); return; }
    uint32_t who = 0; while (who < l.many && vm_read32(l[who] + E_CONN) != c) who++;
    if (who < l.many) { say_left(s, who, (uint32_t)ctx->gpr[5]); s_ended(ctx); return; }
    if (l.own == NOBODY || state(l[l.own]) != 7u || l.host == NOBODY) { s_ended(ctx); return; }      /* the library itself ends only this one when he is in */
    fprintf(stderr, "[join] a connection of nobody on the list has ended%s\n", s_test.old ? ": the join is lost" : ""); fflush(stderr); if (s_test.old) { s_ended(ctx); return; }
    { Frame f(ctx); f.call(0x00745EDCu, vm_read32(s), c); } ctx->gpr[3] = 0;
}
void stands(ppu_context* ctx) { s_session = (uint32_t)ctx->gpr[3]; s_stands(ctx); }      /* 0x00700E94: the connection to one of them stands */
void update(ppu_context* ctx)      /* 0x007018F0, the library's update of the list, about 30 times a second. A guest who has no number yet does not come by 0x00703B34 */
{
    test_look(); if (s_mute) { ctx->gpr[3] = 0; return; }
    const uint32_t s = (uint32_t)ctx->gpr[3]; List l; if (list_of(s, l)) { s_session = s; if (s_test.fast) hurry(l); if (!l.all) take_rows(l); } s_update(ctx);
}
/* 0x00743E68, in a test only: the half below it, the connections. */
void lines(ppu_context* ctx) { if (s_mute && s_test.mute == 1) { ctx->gpr[3] = 0; return; } s_lines(ctx); }

/* We are the host, and he is on the list, but in no place of the room yet. A number of the list is the title's number, too ("client index" in its own log). */
bool newcomer(uint32_t c)
{
    List l; if (!list_of(s_session, l) || !l.all || !l.is_host()) return false;
    for (uint32_t i = 0; i < l.many && i < TM_PLACES; i++) if (vm_read32(l[i] + E_CONN) == c) return i != l.own && (int8_t)vm_read8(SEATS + 4u * i) < 0 && !tm_watches_pc(i) && !vm_read8(CLIENTS + CLIENT * i + C_WATCHES);
    return false;
}

/* ---- The line in front of a room ('J', np_vlan.h). Whoever presses JOIN asks the host first; the host lets in some at a time and tells the others which number they are. Nothing depends on it: a host who says nothing for 3 s is joined without a line. ---- */
constexpr uint32_t ROOM_MAX = 0x01653B79u, DOES = 0x016084C0u /* 2: the room, 9: a match runs (tm_online.cpp) */, OWNER = TM_AT_OWNER /* a place's player: the number of his PC, negative: nobody or the computer */, TARGET_IP = 0x0156CFD8u, BOX = 0x84u, WORDS = 0x8Cu /* the box's text, 0x100 letters of 16 bits */;
struct Word { uint32_t from, ask; uint8_t kind, arg, n; };
std::mutex s_ear; std::vector<Word> s_heard;
uint32_t many_at_once() { return s_test.old ? 0u : (uint32_t)s_test.many; }      /* 0: no line */
void heard(const uint8_t ip[4], const void* data, uint32_t len)
{
    const uint8_t* b = (const uint8_t*)data; if (len < NP_SIDE_HEAD || b[1] != NP_SIDE_VERSION || b[2] < NP_J_WANT || b[2] > NP_J_LEAVE) return;
    std::lock_guard<std::mutex> g(s_ear); if (s_heard.size() < 128) s_heard.push_back({ (uint32_t)ip[0] << 24 | (uint32_t)ip[1] << 16 | (uint32_t)ip[2] << 8 | ip[3], np_side_ask(b), b[2], b[3], (uint8_t)(len > NP_SIDE_HEAD ? b[NP_SIDE_HEAD] : 0) });
}
void say(uint32_t ip, uint8_t kind, uint8_t arg, uint32_t ask, uint32_t n)
{
    uint8_t b[NP_SIDE_HEAD + 4] = {}; const uint8_t to[4] = { (uint8_t)(ip >> 24), (uint8_t)(ip >> 16), (uint8_t)(ip >> 8), (uint8_t)ip }; *np_side_head(b, NP_VLAN_JOIN, kind, arg, ask) = (uint8_t)n; np_vlan_side(to, b, kind == NP_J_ANSWER ? sizeof b : NP_SIDE_HEAD);
}
/* The host's side: who has asked, in this order. in: he has his place. He is kept a minute after his last word, so that a late word of his does not look like a new try. */
struct Comer { uint32_t ip, ask; int64_t first, last, called; bool watch, come, in, asked, old; TmPatience quiet /* since his last word */; };
std::vector<Comer> s_comers;
bool has_place(uint32_t i) { return i < TM_PLACES && ((int8_t)vm_read8(SEATS + 4u * i) >= 0 || tm_watches_pc(i) || vm_read8(CLIENTS + CLIENT * i + C_WATCHES)); }
bool seated(const Row* r, uint32_t many, uint32_t ip) { for (uint32_t i = 0; i < many && i < TM_PLACES; i++) if (r[i].state == 3u && r[i].ip == ip) return has_place(i); return false; }
/* What the host still has of somebody who tries again, or who has gone back, ends. false: there is nothing (any more). */
bool end_old(const Row* r, uint32_t many, uint32_t ip, bool say_so)
{
    bool any = false;
    for (uint32_t i = 0; i < many; i++) if (r[i].ip == ip && r[i].state - 1u < 6u) {
        any = true; if (r[i].state == 3u && r[i].conn && vm_read32(r[i].conn) == 0x1Bu) vm_write32(r[i].conn + 0x54u, 1u); else if (r[i].state < 3u) { std::lock_guard<std::mutex> g(s_lock); s_drop.push_back(ip); }
        if (say_so) { fprintf(stderr, "[join] host: number %u is an old try of somebody who has left or comes anew: it ends\n", i); fflush(stderr); } }
    return any;
}
/* Everybody waits for those who came before him. The first of them waits for nobody but the room: his connection to us stands, places are being given (no match is loading here), and he has none after 6 s: something is wrong on his side, and if
 * somebody waits behind him, he ends. Before the 10.5 s after which that one would ask us about him (tm_join_silence, below). */
void stuck(const Row* r, uint32_t many)
{
    static uint32_t who; static TmPatience stands; const int64_t t = ms(); const uint32_t now = vm_read32(DOES); uint32_t first = NOBODY, n = 0;
    for (uint32_t i = 0; i < many && i < TM_PLACES; i++) if (r[i].state - 1u < 3u && !has_place(i)) { n++; if (first == NOBODY || (int16_t)(uint16_t)(r[i].order - r[first].order) < 0) first = i; }
    if (first == NOBODY || r[first].state != 3u || !r[first].conn || (now != 2u && now != 9u)) { who = 0; return; }
    if (who != r[first].conn) { who = r[first].conn; stands.begin(t); return; }
    if (stands.look(t) < 6000 || n < 2u || vm_read32(who) != 0x1Bu) return;
    fprintf(stderr, "[join] host: number %u has got no place in 6 s and others wait for him: he ends\n", first); fflush(stderr); vm_write32(who + 0x54u, 1u); who = 0;
}
void host_line(const std::vector<Word>& words, const Row* r, uint32_t many)
{
    const int64_t t = ms();
    for (const Word& w : words) {
        size_t k = 0; while (k < s_comers.size() && s_comers[k].ip != w.from) k++;
        if (w.kind == NP_J_LEAVE) { if (k < s_comers.size() && s_comers[k].ask == w.ask && s_comers[k].last) { if (!seated(r, many, w.from)) end_old(r, many, w.from, true); s_comers[k].last = 0; s_comers[k].come = false; } continue; }
        if (w.kind != NP_J_WANT) continue;
        if (const int no = tm_door_says(w.from)) { say(w.from, NP_J_ANSWER, NP_J_OUT, w.ask, (uint32_t)no); continue; }      /* the door comes first. Each of his asks keeps it open for him */
        if (k == s_comers.size()) { if (k >= 64u) continue; s_comers.push_back({ w.from }); }
        const bool known = s_comers[k].first != 0, called = (w.arg & 2u) != 0;
        if (Comer& c = s_comers[k]; !known || c.ask != w.ask) {      /* what is still here of him is of an older try and ends; but one whom we do not know and who has been called is in the middle of this one: then it is our list that got lost */
            c = { w.from, w.ask, t, t }; if (known || !called) c.old = end_old(r, many, w.from, true); else { c.come = true; c.called = t; } }
        else if (!c.last) continue;      /* a word of his that was under way when he left */
        s_comers[k].last = t; s_comers[k].quiet.begin(t); s_comers[k].watch = false /* nobody comes in beyond the room's places: who watches has one of them (seat 16 is not built) */; s_comers[k].asked = true; }
    const uint32_t seats = vm_read8(ROOM_MAX) ? vm_read8(ROOM_MAX) - 1u : 0; uint32_t people = 0; for (uint32_t i = 0; i < seats && i < TM_DRIVERS; i++) people += (int8_t)vm_read8(OWNER + i) >= 0;      /* the last place is the truck's */
    int free = (int)seats - (int)people; uint32_t coming = 0, n = 0;
    for (auto it = s_comers.begin(); it != s_comers.end();) {
        if (t > it->last + 60000 && t > it->first + 60000) { it = s_comers.erase(it); continue; }
        if (it->old) it->old = t < it->first + 2000 && end_old(r, many, it->ip, false); it->in = !it->old && seated(r, many, it->ip); if (it->come && it->quiet.look(t) > 3000) { it->come = false; if (!it->in && end_old(r, many, it->ip, false)) { fprintf(stderr, "[join] host: one on the way has said nothing for 3 s: he ends\n"); fflush(stderr); } }      /* he says something until he is in (mine) */
        if (it->come && !it->in && t > it->called + 40000) { it->come = false; it->last = 0; }      /* his title has given up after 30 s, he looks at its box */
        if (it->come && !it->in) { coming++; if (!it->watch) free--; } ++it; }
    std::stable_sort(s_comers.begin(), s_comers.end(), [](const Comer& a, const Comer& b) { return a.first < b.first; });
    static std::string was; std::string line;
    for (Comer& c : s_comers) {
        if (t > c.last + 3000 || c.old) continue;      /* called as long as his old try is there, his new one would be taken for it, and nobody would answer him */
        if (!c.come && !c.in && coming < many_at_once() && (c.watch || free > 0)) { c.come = true; c.called = t; coming++; if (!c.watch) free--; }
        const bool full = !c.come && !c.in && !c.watch && people >= seats; if (!c.come && !c.in && !full) n++;
        if (c.asked) say(c.ip, NP_J_ANSWER, c.come || c.in ? NP_J_COME : full ? NP_J_FULL : NP_J_WAIT, c.ask, n); c.asked = false; }
    line = std::to_string(coming) + " called, " + std::to_string(n) + " in line"; if (line != was) { was = line; if (!s_comers.empty()) { fprintf(stderr, "[join] host: %s\n", line.c_str()); fflush(stderr); } }
}
/* The side of the one who wants in. */
constexpr int64_t GONE = 1200, AWAY = 1500;      /* ms (tm_patience.h): his box has not been drawn, he has given up; this player is not the host of a room, his line is no more. One frame says nothing: a new page, a loaded map, a host who is not known for a moment */
struct { bool on, over; uint32_t ip, ask, last; TmPatience gone /* since the box was drawn last */; bool called; int64_t begun, sent, looked, heard; int what, n, leaves; std::string words; uint16_t first[0x100]; } s_mine;
void words(uint32_t page, const std::string& second)      /* under the title's own line in the box */
{
    if (second == s_mine.words) return; if (s_mine.words.empty()) for (uint32_t i = 0; i < 0x100u; i++) s_mine.first[i] = vm_read16(page + WORDS + 2u * i);
    s_mine.words = second; uint32_t i = 0; while (i < 0xC0u && s_mine.first[i]) { vm_write16(page + WORDS + 2u * i, s_mine.first[i]); i++; }
    if (!second.empty()) { vm_write16(page + WORDS + 2u * i++, '\n'); for (const char ch : second) if (i < 0xFFu) vm_write16(page + WORDS + 2u * i++, (uint8_t)ch); } vm_write16(page + WORDS + 2u * i, 0);
    const uint32_t box = vm_read32(page + BOX), clip = box ? vm_read32(box + 0xC4u) : 0, field = clip ? vm_read32(clip + 0x10u) : 0; if (field) { vm_write32(field + 0x34u, 0); vm_write8(field + 0x48u, 1); }      /* it is drawn anew (0x005FB6D0) */
}
void mine(const std::vector<Word>& heard_, bool in)      /* once a frame */
{
    auto& g = s_mine; const int64_t t = ms(); if (!g.on) return;
    static const bool cheat = tm_test_env("TM_DOOR_CHEAT") != nullptr;      /* test: a changed program that does not care what the host says */
    for (Word w : heard_) if (w.kind == NP_J_ANSWER && w.from == g.ip && w.ask == g.ask) { if (cheat && w.arg == NP_J_OUT) w.arg = NP_J_COME; if (w.arg != g.what || w.n != g.n) { fprintf(stderr, "[join] the host says: %s%s\n", w.arg == NP_J_COME ? "come" : w.arg == NP_J_FULL ? "full" : w.arg == NP_J_WAIT ? "wait, number " : "no", w.arg == NP_J_WAIT ? std::to_string(w.n).c_str() : ""); fflush(stderr); } g.what = w.arg; g.n = w.n; g.heard = t; g.called |= w.arg == NP_J_COME; }
    if (in) { g.on = false; return; }
    if (g.gone.look(t) > GONE || g.over) { if (t >= g.sent + 70) { g.sent = t; say(g.ip, NP_J_LEAVE, 0, g.ask, 0); if (++g.leaves >= 3) g.on = false; } return; }      /* the box is gone, and he is not in */
    if (t >= g.sent + 300) { g.sent = t; say(g.ip, NP_J_WANT, g.called ? 2 : 0, g.ask, 0); }
}
}   // namespace

/* What a join waits for, one line a second: number:state/link, and for those who are not there yet how often their address was knocked at, whether it answered, whether they know ours, how many of theirs we know, and the players' network's way to them. */
void tm_join_log(uint32_t was, uint32_t page)
{
    static uint32_t begun, said; const uint32_t step = vm_read32(page + STEP), now = vm_read32(NOW); if (was == 1u) { begun = now; said = 0; s_session = 0; std::lock_guard<std::mutex> g(s_lock); s_nrows = 0; s_own = s_its_host = NOBODY; }
    if (was - 1u > 2u || (step == was && now - begun < said * 1000u)) return;
    said = (now - begun) / 1000u + 1u; char t[1200] = ""; size_t n = 0; Row r[MOST]; uint32_t many; int own, host;
    { std::lock_guard<std::mutex> g(s_lock); many = s_nrows; memcpy(r, s_rows, sizeof r); own = (int16_t)s_own; host = (int16_t)s_its_host; }
    for (uint32_t i = 0; i < many && n < sizeof t - 60; i++) if (r[i].state) { n += snprintf(t + n, sizeof t - n, " %u:%u/%u", i, r[i].state, r[i].link); if (r[i].state == 1u || r[i].state == 2u || r[i].state == 5u) n += snprintf(t + n, sizeof t - n, "(tries %u%s, %s, %u addresses, way %d)", r[i].tries, r[i].answers ? " answered" : "", r[i].told ? "knows us" : "not told", r[i].tos, way_to(r[i].ip)); }
    fprintf(stderr, "[join] %.1f s, step %d -> %d, state %d, we are %d, host %d, place %d; who:%s\n", (now - begun) / 1000.0, (int)was, (int)step, (int)vm_read32(0x0156CF44u), own, host, (int8_t)vm_read8(SEATS + (vm_read32(0x0156CF30u) & 31u) * 4u), t); fflush(stderr);
}
void tm_join_hook(void)
{
    const auto put = [](uint32_t a, void (*&was)(ppu_context*), void (*fn)(ppu_context*)) { was = (void (*)(ppu_context*))ppu_lookup_function(a); if (was) ppu_register_function(a, fn); else { fprintf(stderr, "[join] the library is not where it was (%08X)\n", a); fflush(stderr); } };
    put(0x00700E94u, s_stands, stands); put(0x00703B34u, s_waits, waits); put(0x00704080u, s_told, told); put(0x007039B0u, s_ended, ended); put(0x007031A4u, s_left, left); put(0x007018F0u, s_update, update); np_vlan_side_to(NP_VLAN_JOIN, heard);
    if (tm_test_env("TM_JOIN_MUTE") || tm_test_env("TM_JOIN_TEST")) put(0x00743E68u, s_lines, lines);
}
/* The host's list in one line, when it changes. */
void tm_join_frame(ppu_context*, uint32_t type)
{
    static char was[600]; static int64_t next; const int64_t now = ms(); std::vector<Word> words; { std::lock_guard<std::mutex> g(s_ear); words.swap(s_heard); } if (type != 1u) { s_mine.on = false; return; }
    { const bool room = (int32_t)vm_read32(0x0156CF24u) >= 3; mine(words, room && (int8_t)vm_read8(SEATS + (vm_read32(0x0156CF30u) & 31u) * 4u) >= 0);
        static TmPatience away; static std::vector<Word> later;      /* what came in while he was no host for a moment */
        if (!room || !tm_net_own() || !many_at_once()) { if (away.look(now) > AWAY) { s_comers.clear(); later.clear(); } else for (const Word& w : words) if (w.kind != NP_J_ANSWER && later.size() < 128) later.push_back(w); }
        else { away.begin(now); words.insert(words.begin(), later.begin(), later.end()); later.clear(); Row r[MOST]; uint32_t many; { std::lock_guard<std::mutex> g(s_lock); many = s_nrows; memcpy(r, s_rows, sizeof r); } host_line(words, r, many); if (!s_test.old) stuck(r, many); } }
    if (now < next) return; next = now + 250;
    char t[600] = ""; size_t n = 0; uint32_t in = 0, coming = 0; Row r[MOST]; uint32_t many, own, host, skip; { std::lock_guard<std::mutex> g(s_lock); many = s_nrows; memcpy(r, s_rows, sizeof r); own = s_own; host = s_its_host; skip = s_skip; }
    if (own == NOBODY || own != host || (int32_t)vm_read32(0x0156CF24u) < 3) { was[0] = 0; return; }
    for (uint32_t i = 0; i < many; i++) if (r[i].state) { if (i == own || (r[i].state == 3u && i < TM_PLACES && (int8_t)vm_read8(SEATS + 4u * i) >= 0)) { in++; continue; } coming++; if (n < sizeof t - 20) n += snprintf(t + n, sizeof t - n, " %u:%u/%u", i, r[i].state, r[i].link); }
    char all[600]; snprintf(all, sizeof all, "%u in, %u on the way%s%.500s", in, coming, coming ? ":" : "", t); if (!strcmp(all, was)) return;
    if (!was[0]) fprintf(stderr, "[join] host: the library tells the others itself who is gone: %s\n", skip ? "yes" : "NO"); memcpy(was, all, sizeof was); fprintf(stderr, "[join] host: %s\n", all); fflush(stderr);
}
/* He has a place, and the box would close now. The page GAME ROOM looks once, when it is made, at what the host has said about the room (0x016084C0: 2 people sit in it, 9 a match runs); with nothing said yet it becomes the page
 * on which a new room is made, for good: ROOM SETTINGS and QUIT, no car to choose, and he stays behind when the match begins. The host's word comes 0 to 1 s after the place, the page 0.4 s after it (2026-12-29: 1 join of 45 on
 * one PC; a slow line loses more often). So the box stays until the word is here; after 10 s the title goes on as it always did. */
static bool no_word_yet(uint32_t step)
{
    constexpr uint32_t ROOM_STATE = 0x016084C0u; static TmPatience wait; static bool said; const int64_t t = ms();
    if (step != 3u || (int32_t)vm_read32(0x0156CF24u) < 3 || (int8_t)vm_read8(SEATS + (vm_read32(0x0156CF30u) & 31u) * 4u) < 0) { wait.begin(t); said = false; return false; }
    const bool none = !vm_read32(ROOM_STATE); const int64_t for_ = wait.look(t); if (none && for_ < 10000) { said = true; return true; }
    if (said) { said = false; fprintf(stderr, "[join] a place, but the host's word about the room %s %.2f s\n", none ? "did not come in" : "came only after", for_ / 1000.0); fflush(stderr); } return false;
}
bool tm_join_box(ppu_context*, uint32_t page, uint32_t step)
{
    if (no_word_yet(step)) return true;
    auto& g = s_mine; const int64_t t = ms(); const uint32_t was = g.last; g.last = step; if (step - 1u > 2u) { g.over = true; return false; }
    if (step == 1u && (was != 1u || !g.on || g.gone.sum > GONE || g.ip != vm_read32(TARGET_IP))) { if (!many_at_once()) return false; static std::mt19937 dice(std::random_device{}()); uint32_t ask = dice(); g = {}; g.on = true; g.last = 1u; g.ip = vm_read32(TARGET_IP); g.ask = ask ? ask : 1u; g.begun = t; g.what = 0; }
    if (!g.on) return false; g.gone.begin(t); const uint8_t ip[4] = { (uint8_t)(g.ip >> 24), (uint8_t)(g.ip >> 16), (uint8_t)(g.ip >> 8), (uint8_t)g.ip }; if (t >= g.looked + 1000) { g.looked = t; np_vlan_look(ip); }
    if (step != 1u) {
        uint32_t there = 0, all = 0; if (step == 2u) { std::lock_guard<std::mutex> l(s_lock); for (uint32_t i = 0; i < s_nrows; i++) if (s_rows[i].state && s_rows[i].state < 7u) { all++; there += s_rows[i].state == 3u || s_rows[i].state == 4u; } if (s_own == NOBODY) all = 0; }
        if (step == 2u) words(page, all > 1u ? std::to_string(there) + " OF " + std::to_string(all) + " PLAYERS CONNECTED" : ""); return false; }
    const bool none = way_to(g.ip) == 4, silent = t > (g.heard ? g.heard : g.begun) + (g.heard ? 5000 : 3000);
    if (g.what == NP_J_COME || none || silent) { if (g.what != NP_J_COME) { fprintf(stderr, "[join] %s: without the line\n", none ? "no way to the host" : "the host says nothing"); fflush(stderr); } words(page, ""); return false; }
    if (g.what == NP_J_OUT) { const bool kicked = g.n == 1; g.on = false; words(page, ""); vm_write32(page + STEP, (uint32_t)-1); tm_notice(kicked ? "The host kicked you.\n\nPick another game." : "This room has a password.\n\nTry to join it again."); return false; }      /* back to the list, as BACK does it (func_0047D818) */
    if (g.what == NP_J_FULL) { g.on = false; words(page, ""); vm_write8(0x01220AC9u, 1); vm_write32(page + STEP, 2u); return true; }      /* the title's own box GAME FULL (func_0047D818) */
    if (g.what == NP_J_WAIT) words(page, "YOU ARE NUMBER " + std::to_string(g.n) + " IN LINE"); return true;
}
bool tm_join_newcomer(uint32_t connection) { return !s_test.old && newcomer(connection); }
/* The title's: a guest 30 s, a host 7.5 s, which throws out whoever's PC loads a map for that long: 20 s for all. But a newcomer has nothing to load, and everybody who comes after him waits for him: as long as he has no place, the host keeps to the title's 7.5 s.
 * That has to stay under the 10.5 s after which a guest who gets no answer from him asks the host about him: "still there" throws the asker out. A guest's own limit does not matter for that, he waits for nobody whose connection stands. */
uint32_t tm_join_silence(uint32_t connection) { return tm_join_newcomer(connection) ? s_test.quiet : 20000; }
