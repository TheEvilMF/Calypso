// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* 18 drivers in one online match: the messages of the title's session that had room for 16.
 *
 * Everybody in a room runs the same program, so a message may look as we like. Its place in the packet comes from 0025D2CC (what may get lost, cursor NET + 63544) or 0025C794 (what may not, + 63548), a reader
 * goes on by itself (+ 6354C). The title's counts are longer already (tools/post_lift.py, group e18net: 16 -> 18 places, 17 -> 19 places and PCs, "nobody" is 18 and no longer 16; a place in four bits got a fifth
 * one). Here is what a longer count cannot do:
 *   05        who sits where: written new. 19 bytes, (PC + 1) << 3 | (player at that PC + 1)
 *   29        who hurt whom: written new. 18 x 4 bits. The table behind it has rows of 32
 *   74        two places and a point: written new. A byte for each place
 *   0A        a player in the room: the two masks of PCs (whom he hears, whose pictures he takes) have 32 bits
 *   0B        the rules: the teams of places 16 and 17, the number of the last bot and the time of day with the weather (tm_sky.cpp) behind the old message
 *   0D 0E 0F 26 35 36 3F 43    points by opponent, 16 to a list with other lists behind it: opponents 16 and 17 behind the old message
 *   2D        the teams the host has made: 16 and 17 in the free bits of the first word
 *   62        a guest asks the host for a captive: the title's reader writes that where the table was before it moved
 *   63        what 18 did to a captive: 16 and 17 go to their cars at once
 *   46        a kill or a point: 12 bytes, the kind in a word of its own, so that the second place has five bits
 * A room of 16 or fewer: the same bytes mean the same things, places 16 and 17 are empty.
 * The tables: our notes (by place and by PC), e18/tools/e18map.py (scores). Addresses: 1.06. The bench: tests/eighteen_net. */
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "tm_guest.h"
#include "tm_eighteen.h"
#include "tm_sky.h"
#include "tm_lock.h"

#if TM_E18_DOORS
#define DOOR(a) void func_##a##_lifted(ppu_context* ctx); void func_##a(ppu_context* ctx)

namespace {
constexpr uint32_t DRIVERS = TM_DRIVERS, PLACES = TM_PLACES, WAS = 16u;
constexpr uint32_t PLAYERS = 0x01695380u, P_ROW = 0x200u, P_STATE = 0x4Cu, P_TEAM = 0x50u;
constexpr uint32_t WORLD = 0x01608280u, NET = 0x0156F380u, MODE = 0x016519D5u /* kind of game */, REPLAY = 0x01653AA0u;
constexpr uint32_t UDP = 0x63544u, RELIABLE = 0x63548u, READ = 0x6354Cu, DEAF = 0x64414u /* NET: what comes now is not for this match */, LATE = 0x62EB5u;
constexpr uint32_t SENT_UDP = 0x7F4022CCu, SENT_RELIABLE = 0x7F4022CDu, TURN = 0x7F4020D0u;        /* were NET + 20CC, 20CD, 1ED0 */
constexpr uint32_t CLIENTS = TM_AT_CLIENTS, C_ROW = 0xE8u, OWNER = TM_AT_OWNER, SEAT = 0x7F606C88u, READY = 0x7F602409u, TEAMS = 0x7F606C14u, HURT = 0x7F6063DCu, H_ROW = 0x20u, SAID_74 = 0x7F606135u, PAIRS = 0x7F608630u;
/* Scores: two sets, 18 rows each, then what the teams took and gave. The lists by opponent (0x14 each) lie in blocks of their own. */
constexpr uint32_t SCORES = 0x015FE5A8u, SET = 0x4338u, S_ROW = 0x3BCu, BY = 0xC8u, BY_ROW = 0x14u, PEOPLE_BY = 0x7F430008u, TEAM = 0x7F440008u, TEAM_BY = 0x7F450008u, SUMS = SCORES + 0x8670u;

uint32_t player(uint32_t p) { return PLAYERS + P_ROW * p; }
uint32_t by_player(uint32_t set, uint32_t p, uint32_t q) { return PEOPLE_BY + SET * set + S_ROW * p + BY + BY_ROW * q; }
uint32_t by_team(uint32_t set, uint32_t t, uint32_t q) { return TEAM_BY + SET * set + S_ROW * (WAS + t) + BY + BY_ROW * q; }
uint32_t of_player(uint32_t record, uint32_t q) { return record - SCORES + PEOPLE_BY + BY + BY_ROW * q; }
uint32_t of_team(uint32_t record, uint32_t q) { return record - TEAM + TEAM_BY + BY + BY_ROW * q; }
float real(uint32_t at) { const uint32_t v = vm_read32(at); float f; memcpy(&f, &v, 4); return f; }
void real(uint32_t at, float f) { uint32_t v; memcpy(&v, &f, 4); vm_write32(at, v); }

/* The old message, and `more` bytes behind it. The title asks for room for the old one only (0025D2CC); s_more says there how much comes on top, or a full list would run into the next one. */
uint32_t s_more;
template <class F> void longer(ppu_context* ctx, void (*lifted)(ppu_context*), uint32_t cursor, uint32_t old, uint32_t more, F fill)
{
    const uint32_t c = (uint32_t)ctx->gpr[3] + cursor, was = vm_read32(c); s_more = more; lifted(ctx); drain(ctx); s_more = 0; if (vm_read32(c) == was) return;      /* nothing was written */
    const uint32_t at = vm_read32(c) - old;      /* not was: the list may have gone out before it (0025D2CC) */
    for (uint32_t i = 0; i < more; i += 4) vm_write32(at + old + i, 0);
    fill(at, at + old); vm_write32(c, at + old + more);
}
template <class F> void read_longer(ppu_context* ctx, void (*lifted)(ppu_context*), uint32_t old, uint32_t more, F take)
{
    const uint32_t c = (uint32_t)ctx->gpr[3] + READ, at = vm_read32(c); lifted(ctx); drain(ctx); take(at, at + old); vm_write32(c, at + old + more);
}

/* points {f32, u8 +8, u8 +9, u8 +A, 8 x u8 +C}: the first three kinds in 8 bytes, the others as they are */
void put_points(uint32_t at, uint32_t e) { vm_write32(at, vm_read32(e)); for (uint32_t i = 0; i < 3; i++) vm_write8(at + 4 + i, vm_read8(e + 8 + i)); }
void take_points(uint32_t at, uint32_t e) { vm_write32(e, vm_read32(at)); for (uint32_t i = 0; i < 3; i++) vm_write8(e + 8 + i, vm_read8(at + 4 + i)); }
void put_small(uint32_t at, uint32_t e) { for (uint32_t i = 0; i < 8; i++) vm_write8(at + i, vm_read8(e + 0xC + i)); }
void take_small(uint32_t at, uint32_t e) { for (uint32_t i = 0; i < 8; i++) vm_write8(e + 0xC + i, vm_read8(at + i)); }
void put_short(uint32_t at, uint32_t e) { vm_write16(at, (uint16_t)(int64_t)(real(e) + 1e-05f)); for (uint32_t i = 0; i < 3; i++) vm_write8(at + 2 + i, vm_read8(e + 8 + i)); }
void take_short(uint32_t at, uint32_t e) { real(e, (float)vm_read16(at)); for (uint32_t i = 0; i < 3; i++) vm_write8(e + 8 + i, vm_read8(at + 2 + i)); }

/* 26 and 43: two rows with every message, the players' in turn or the teams' */
template <class F> void two_rows(uint32_t set, bool teams, uint32_t turn, uint32_t at, F one)
{
    for (uint32_t k = 0; k < 2; k++) for (uint32_t q = WAS; q < DRIVERS; q++, at += 8) one(at, teams ? by_team(set, k, q) : by_player(set, (turn + k) % DRIVERS, q));
}
/* the numbers a team has against a team: what this player's changed by comes on top */
uint32_t sums(uint32_t p, uint32_t q) { return SUMS + 0x48u * vm_read32(player(p) + P_TEAM) + BY_ROW * vm_read32(player(q) + P_TEAM); }
bool sums_kept(ppu_context* ctx) { const uint32_t m = vm_read8(MODE); if (m < 3 || m > 8) return false; Frame f(ctx); return f.call(0x0025773Cu) != 0; }

/* The room's MAX. PLAYERS and one: never more than TM_ROOM, whoever says it. */
void room_most() { constexpr uint32_t MOST = 0x016519DBu; if (vm_read8(MOST) <= TM_ROOM + 1u) return; static int said; if (said++ < 4) { fprintf(stderr, "[18] a room for %u: it is for %u now\n", vm_read8(MOST) - 1u, TM_ROOM); fflush(stderr); } vm_write8(MOST, (uint8_t)(TM_ROOM + 1u)); }

void sign(uint64_t& r) { if ((int64_t)r < -1) r += 32; }      /* five bits with a sign: 16, 17 and 18 are places, only 31 is -1 */
}   // namespace

void tm_e18_sign_277BA8(ppu_context* c) { sign(c->gpr[4]); }
void tm_e18_sign_277BC4(ppu_context* c) { sign(c->gpr[4]); }
void tm_e18_sign_277BE0(ppu_context* c) { sign(c->gpr[4]); }
void tm_e18_sign_277BFC(ppu_context* c) { sign(c->gpr[4]); }
void tm_e18_sign_27F164(ppu_context* c) { sign(c->gpr[3]); }
void tm_e18_sign_27F17C(ppu_context* c) { sign(c->gpr[3]); }
void tm_e18_sign_2866D8(ppu_context* c) { sign(c->gpr[28]); }
void tm_e18_sign_286AA0(ppu_context* c) { sign(c->gpr[4]); }
void tm_e18_sign_286AB4(ppu_context* c) { sign(c->gpr[4]); }
void tm_e18_sign_286B38(ppu_context* c) { sign(c->gpr[6]); }

/* 46: the kind behind the message */
void tm_e18_46_kind(ppu_context* c) { vm_write32((uint32_t)c->gpr[5] + 8, (uint32_t)c->gpr[30] & 0x1Fu); }
void tm_e18_46_kind_7(ppu_context* c) { vm_write32((uint32_t)c->gpr[5] + 8, 7u); }
void tm_e18_46_read_kind(ppu_context* c) { c->gpr[4] = vm_read32((uint32_t)c->gpr[29] + 8) & 0x1Fu; }

/* 62: a guest has touched a captive (nuke: a person of the other side) and asks the host for him. Its reader 00286834 writes {1, who} for him, two bytes a captive, at NET + 62FE8; that table has moved, and the host looks only at the new
 * place (002682E0): nobody but the host could take anybody, since 1.1.8. The reader puts the number into the low bits of NET instead of adding it, so the list of moved tables has no line for it (tools/eighteen.txt).
 * It is called through the title's table of readers, so it gets its new place here and the game code stays as it is. */
extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
namespace {
void (*s_asks)(ppu_context*);
void asks_for_captive(ppu_context* ctx)
{
    constexpr uint32_t BEFORE = NET + 0x62FE8u, NOW = 0x7F608218u, CAPTIVES = 8u;
    s_asks(ctx); drain(ctx);
    for (uint32_t at = 0; at < 2u * CAPTIVES; at += 2u) if (vm_read8(BEFORE + at)) { vm_write8(NOW + at + 1u, vm_read8(BEFORE + at + 1u)); vm_write8(NOW + at, 1); vm_write16(BEFORE + at, 0); }
}
void hook_captive() { if (!s_asks && (s_asks = (void (*)(ppu_context*))ppu_lookup_function(0x00286834u))) ppu_register_function(0x00286834u, asks_for_captive); }
}

DOOR(00258DD4)      /* the lengths of all messages: tm_net_check.cpp walks a packet with them */
{
    hook_captive(); func_00258DD4_lifted(ctx); drain(ctx); static const uint16_t NEW[][2] = { { 0x0A, 0x20 }, { 0x0B, 0x78 }, { 0x0D, 0x90 }, { 0x0E, 0x60 }, { 0x0F, 0x60 }, { 0x26, 0x10C }, { 0x29, 0x10 }, { 0x35, 0x94 }, { 0x36, 0x94 }, { 0x3F, 0x94 },
        { 0x43, 0x124 }, { 0x46, 0xC }, { 0x63, 0x1C }, { 0x74, 0xC }, { 0x7C, 0x18 }, { 0x7E, 8 } };
    for (const auto& n : NEW) vm_write32(0x0156F100u + 4u * n[0], n[1]);
    for (uint32_t p = 17; p < 32; p++) { vm_write8(OWNER + p, 0xFF); vm_write8(SEAT + p, 0xFF); }      /* nobody at the new places from the start on; later on the title's own loops do it (2487FC, 24BBC4, 2A72F0, 479144, 486458) */
}

#if TM_E18_DOORS >= 3      /* the game code of 12-29 (1) and (2) has not got these two doors */
/* Is there room in the list of this tick, for what may get lost? It takes 558 bytes, and what did not fit was gone: with 16 bots at one PC 4 of their cars' places a minute and 40 small messages (1.1.7 with 13 bots:
 * some in a match). Now the full list goes to everybody the way the title does it (00265760), and a new one begins: two packets in that tick. All 122 who ask read the cursor afterwards. Not for the two kinds the
 * title puts in while it is sending, for one PC alone: 64 a piece of a picture, 5F voice. */
DOOR(0025D2CC)
{
    constexpr uint32_t START = 0x64060u, SIZE = 0x6405Cu, KIND = 0x63540u, HOW = 0x6406Cu, FULL = 0x558u, HANDLE = 0x0156CF34u, TO = 0x7F605930u /* by PC: he gets something now */, NUMBER = 0x7F605960u /* by PC, u16: of the next packet */, DONE = 0x7F40200Cu /* the end is written */;
    const uint32_t net = (uint32_t)ctx->gpr[3], add = (uint32_t)ctx->gpr[4] + s_more, what = (uint32_t)ctx->gpr[5], start = vm_read32(net + START), used = vm_read32(net + UDP) - start;
    if (used + add >= FULL && add + 8u < FULL && used > 8u && used < FULL && what != 0x64u && what != 0x5Fu && vm_read32(HANDLE)) {
        Frame f(ctx); const uint32_t kind = vm_read32(net + KIND), m = f.local(0), said = f.local(0x60); vm_write32(net + KIND, 0); vm_write8(DONE, 0);      /* after a tick with a picture or with messages that must arrive the title leaves it at 1 */
        for (uint32_t i = 0; i < PLACES; i++) if (vm_read8(TO + i)) {
            const uint32_t n = vm_read16(NUMBER + 2 * i); f.call(0x0025C6C8u, net, n); f.call(0x0025C39Cu, net); vm_write8(DONE, 1); vm_write16(NUMBER + 2 * i, (uint16_t)(n >= 0x3FFFu ? 0 : n + 1));
            for (uint32_t k = 0; k < 0xA0u; k += 4) vm_write32(m + k, 0);
            vm_write32(m, vm_read32(HANDLE)); vm_write8(m + 4, 0x80); vm_write32(m + 8, vm_read32(net + HOW)); vm_write32(m + 0xCu, i); vm_write32(m + 0x38u, vm_read32(net + SIZE)); vm_write32(m + 0x48u, start); f.call(0x007230B0u, m, said); }
        vm_write8(DONE, 0); vm_write32(net + KIND, kind); vm_write32(net + UDP, start + 8u);
        static uint32_t times; if (++times <= 3 || times % 1000 == 0) { fprintf(stderr, "[18] a tick's list was full: it went out in two packets (%u times so far)\n", times); fflush(stderr); }
    }
    ctx->gpr[4] = add; s_more = 0; func_0025D2CC_lifted(ctx);
}

DOOR(0029C4D4)      /* the match is over: the host keeps the points of everybody (the second set), and the page RESULTS is made from that. It copies whole records; the lists by opponent are no longer inside them */
{
    bool host; { Frame f(ctx); host = f.call(0x0025773Cu) != 0; }
    if (host) for (uint32_t i = 0; i < BY_ROW * DRIVERS; i += 4) { for (uint32_t p = 0; p < DRIVERS; p++) vm_write32(by_player(1, p, 0) + i, vm_read32(by_player(0, p, 0) + i)); for (uint32_t t = 0; t < 2; t++) vm_write32(by_team(1, t, 0) + i, vm_read32(by_team(0, t, 0) + i)); }
    func_0029C4D4_lifted(ctx);
}
#endif

DOOR(0029C140)      /* the sums team against team: it clears 16 rows where there are 2, and so the lists behind them too: who was at a place, his name, his team. They have moved */
{
    func_0029C140_lifted(ctx); drain(ctx); for (uint32_t i = 0; i < 32; i++) { for (uint32_t k = 0; k < 0x14; k += 4) vm_write32(TM_AT_NAMES + 0x14u * i + k, 0); for (uint32_t k = 0; k < 16; k += 4) vm_write32(0x7F405308u + 16u * i + k, 0); vm_write8(TM_AT_THERE + i, 0); vm_write32(0x7F405608u + 4 * i, 0); }
}

DOOR(0025F4D4)      /* 05 (net) */
{
    const uint32_t net = (uint32_t)ctx->gpr[3]; uint32_t there; { Frame f(ctx); there = f.call(0x0025D2CCu, net, 0x14u, 0x05u); } ctx->gpr[3] = there != 0; if (!there) return;
    const uint32_t at = vm_read32(net + UDP); for (uint32_t p = 0; p < PLACES; p++) vm_write8(at + 1 + p, (uint8_t)(((int8_t)vm_read8(OWNER + p) + 1) << 3 | (((int8_t)vm_read8(SEAT + p) + 1) & 7)));
    vm_write8(SENT_UDP, 1); vm_write32(net + UDP, at + 0x14u);
}
DOOR(00273BA8)
{
    const uint32_t net = (uint32_t)ctx->gpr[3], at = vm_read32(net + READ); vm_write32(net + READ, at + 0x14u); if (vm_read8(net + LATE)) return;      /* older than what is known */
    Frame f(ctx); if (f.call(0x002543E8u)) return;      /* only the host says this */
    for (uint32_t p = 0; p < PLACES; p++) {
        const uint32_t b = vm_read8(at + 1 + p); const int pc = (int)(b >> 3) - 1, seat = (int)(b & 7u) - 1; const bool taken = pc >= 0 && seat >= 0;
        const int8_t was = (int8_t)vm_read8(OWNER + p), sat = (int8_t)vm_read8(SEAT + p);
        const bool known = pc >= 0 && pc < (int)PLACES && (int32_t)vm_read32(CLIENTS + C_ROW * (uint32_t)pc) >= 0;
        if (taken && known && ((int32_t)vm_read32(player(p) + P_STATE) == -1 || was < 0)) { f.call(0x002AFB24u, WORLD, (uint32_t)pc, p, (uint32_t)seat); if (!seat) vm_write8(READY + (uint32_t)pc, 0); }
        else if (!taken && was >= 0 && sat >= 1) f.call(0x002AB654u, WORLD, p, (uint32_t)(int32_t)was);
        vm_write8(OWNER + p, (uint8_t)(int8_t)pc); vm_write8(SEAT + p, (uint8_t)(int8_t)seat);
    }
}

DOOR(0025C99C)      /* 0B (net, to whom) */
{
    room_most(); longer(ctx, func_0025C99C_lifted, RELIABLE, 0x74u, 4u, [](uint32_t old, uint32_t at) {
        for (uint32_t p = 0; p < DRIVERS; p++) { const uint8_t team = (uint8_t)vm_read32(player(p) + P_TEAM); vm_write8(TEAMS + p, team); vm_write8(p < WAS ? old + 0x2Cu + p : at + p - WAS, team); }      /* (the message is the rules as they lie in memory, but the teams have moved) */
        vm_write8(at + 2, vm_read8(TM_AT_LAST_BOT)); vm_write8(at + 3, tm_sky_record() | tm_lock_record()); });
}
DOOR(002754C8)
{
    read_longer(ctx, func_002754C8_lifted, 0x74u, 4u, [ctx](uint32_t old, uint32_t at) {
        for (uint32_t p = 0; p < DRIVERS; p++) vm_write8(TEAMS + p, p < WAS ? vm_read8(old + 0x2Cu + p) : vm_read8(at + p - WAS));
        room_most(); vm_write8(TM_AT_LAST_BOT, vm_read8(at + 2)); tm_sky_record(vm_read8(at + 3) & 0xF3u); tm_lock_record(vm_read8(at + 3));
        if (vm_read8(old + 1) & 0x10u) for (uint32_t p = WAS; p < DRIVERS; p++) { Frame f(ctx); f.call(vm_read32(vm_read32(vm_read32(player(p)) + 0xCu)), player(p), vm_read8(at + p - WAS)); } });      /* from the host: every place gets its team */
}

DOOR(0026CDCC)      /* 29 (net, whose) */
{
    const uint32_t net = (uint32_t)ctx->gpr[3], who = (uint32_t)ctx->gpr[4]; uint32_t there; { Frame f(ctx); there = f.call(0x0025C794u, net, 0x10u, 0x29u); } ctx->gpr[3] = there != 0; if (!there) return;
    const uint32_t at = vm_read32(net + RELIABLE); uint32_t w[3] = {}; for (uint32_t q = 0; q < DRIVERS; q++) w[q / 8] |= (vm_read8(HURT + H_ROW * who + q) & 15u) << (28 - 4 * (q % 8));
    vm_write8(at + 1, (uint8_t)who); for (uint32_t i = 0; i < 3; i++) vm_write32(at + 4 + 4 * i, w[i]);
    vm_write8(SENT_RELIABLE, 1); vm_write32(net + RELIABLE, at + 0x10u);
}
DOOR(0027AEB0)
{
    const uint32_t net = (uint32_t)ctx->gpr[3], at = vm_read32(net + READ), who = vm_read8(at + 1); vm_write32(net + READ, at + 0x10u); if (who >= DRIVERS) return;
    for (uint32_t q = 0; q < DRIVERS; q++) vm_write8(HURT + H_ROW * who + q, vm_read32(at + 4 + q / 8 * 4) >> (28 - 4 * (q % 8)) & 15u);
    Frame f(ctx); f.call(0x002A2584u, SCORES, who);
}

DOOR(0026E8C0)      /* 74 (net, a place, a place, a point) */
{
    const uint32_t net = (uint32_t)ctx->gpr[3], a = (uint32_t)ctx->gpr[4] & 0xFFu, b = (uint32_t)ctx->gpr[5] & 0xFFu, point = (uint32_t)ctx->gpr[6]; ctx->gpr[3] = 0; if (vm_read8(SAID_74 + a)) return;
    { Frame f(ctx); if (!f.call(0x0025D2CCu, net, 0xCu, 0x74u)) return; }
    const uint32_t at = vm_read32(net + UDP); vm_write8(at + 1, (uint8_t)a); vm_write8(at + 2, (uint8_t)b); for (uint32_t i = 0; i < 3; i++) vm_write16(at + 4 + 2 * i, (uint16_t)(int32_t)(real(point + 4 * i) * 4.0f)); vm_write16(at + 0xAu, 0);
    vm_write8(SAID_74 + a, 1); vm_write32(net + UDP, at + 0xCu); ctx->gpr[3] = 1;
}
DOOR(00287AE0)
{
    const uint32_t net = (uint32_t)ctx->gpr[3], at = vm_read32(net + READ), a = vm_read8(at + 1), b = vm_read8(at + 2); vm_write32(net + READ, at + 0xCu); if (vm_read8(net + DEAF) || a >= PLACES || b >= PLACES) return;
    Frame f(ctx); const uint32_t first = f.call(0x002B8784u, player(b)), second = f.call(0x002B8784u, player(a)); if (!first || !second) return;
    const uint32_t row = PAIRS + 0x20u * b; vm_write32(row, first); vm_write32(row + 4, second); for (uint32_t i = 0; i < 3; i++) real(row + 0x10u + 4 * i, (float)(int16_t)vm_read16(at + 4 + 2 * i) * 0.25f); vm_write32(row + 0x1Cu, 0);
}

DOOR(0025D7B8)      /* 26 (net, the players' and not the teams') */
{
    const bool teams = !(uint8_t)ctx->gpr[4]; const uint32_t turn = vm_read32(TURN); longer(ctx, func_0025D7B8_lifted, UDP, 0xECu, 0x20u, [=](uint32_t, uint32_t at) { two_rows(1, teams, turn, at, put_points); });
}
DOOR(0027A6CC)
{
    read_longer(ctx, func_0027A6CC_lifted, 0xECu, 0x20u, [](uint32_t old, uint32_t at) { const uint32_t b = vm_read8(old + 1); for (uint32_t set = 0; set < 2; set++) two_rows(set, !(b & 1u), b >> 1, at, take_points); });
}
DOOR(0025DA1C)      /* 43, the same */
{
    const bool teams = !(uint8_t)ctx->gpr[4]; const uint32_t turn = vm_read32(TURN); longer(ctx, func_0025DA1C_lifted, UDP, 0x104u, 0x20u, [=](uint32_t, uint32_t at) { two_rows(1, teams, turn, at, put_small); });
}
DOOR(0027F18C)
{
    read_longer(ctx, func_0027F18C_lifted, 0x104u, 0x20u, [](uint32_t old, uint32_t at) { const uint32_t b = vm_read8(old + 1); for (uint32_t set = 0; set < 2; set++) two_rows(set, !(b & 1u), b >> 1, at, take_small); });
}

DOOR(00261700)      /* 0D (net, whose, his record) */
{
    const uint32_t record = (uint32_t)ctx->gpr[5]; longer(ctx, func_00261700_lifted, UDP, 0x80u, 0x10u, [=](uint32_t, uint32_t at) { for (uint32_t q = WAS; q < DRIVERS; q++, at += 8) put_points(at, of_player(record, q)); });
}
DOOR(0027585C)
{
    read_longer(ctx, func_0027585C_lifted, 0x80u, 0x10u, [ctx](uint32_t old, uint32_t at) {
        const uint32_t p = vm_read16(old + 2) >> 11; if (vm_read8(REPLAY) || p >= DRIVERS) return; const bool kept = sums_kept(ctx);
        for (uint32_t q = WAS; q < DRIVERS; q++, at += 8) { const uint32_t e = by_player(0, p, q);
            if (kept) { const uint32_t s = sums(p, q); const float now = real(at), was = real(e); if (now != was) real(s, real(s) + (now - was)); for (uint32_t i = 0; i < 3; i++) vm_write8(s + 8 + i, (uint8_t)(vm_read8(s + 8 + i) + vm_read8(at + 4 + i) - vm_read8(e + 8 + i))); }
            take_points(at, e); } });
}
DOOR(0026187C)      /* 35 (net, whose, his record) */
{
    const uint32_t record = (uint32_t)ctx->gpr[5]; longer(ctx, func_0026187C_lifted, UDP, 0x84u, 0x10u, [=](uint32_t, uint32_t at) { for (uint32_t q = WAS; q < DRIVERS; q++, at += 8) put_small(at, of_player(record, q)); });
}
DOOR(0027BFB8)
{
    read_longer(ctx, func_0027BFB8_lifted, 0x84u, 0x10u, [ctx](uint32_t old, uint32_t at) {
        const uint32_t p = vm_read8(old + 1); if (vm_read8(REPLAY) || p >= DRIVERS) return; const bool kept = sums_kept(ctx);
        for (uint32_t q = WAS; q < DRIVERS; q++, at += 8) { const uint32_t e = by_player(0, p, q);
            if (kept) { const uint32_t s = sums(p, q); for (uint32_t i = 0; i < 8; i++) vm_write8(s + 0xCu + i, (uint8_t)(vm_read8(s + 0xCu + i) + vm_read8(at + i) - vm_read8(e + 0xCu + i))); }
            take_small(at, e); } });
}

/* What a team took and gave (net, its record): 0E and 0F, the smaller numbers 36 and 3F */
#define TEAM_MESSAGE(writer, reader, old, more, put, take, size, team) \
    DOOR(writer) { const uint32_t record = (uint32_t)ctx->gpr[4]; longer(ctx, func_##writer##_lifted, UDP, old, more, [=](uint32_t, uint32_t at) { for (uint32_t q = WAS; q < DRIVERS; q++, at += size) put(at, of_team(record, q)); }); } \
    DOOR(reader) { read_longer(ctx, func_##reader##_lifted, old, more, [](uint32_t, uint32_t at) { if (!vm_read8(REPLAY)) for (uint32_t q = WAS; q < DRIVERS; q++, at += size) take(at, by_team(0, team, q)); }); }
TEAM_MESSAGE(00262410, 00275BC4, 0x54u, 0xCu, put_short, take_short, 6, 0)
TEAM_MESSAGE(002627A8, 00275CAC, 0x54u, 0xCu, put_short, take_short, 6, 1)
TEAM_MESSAGE(002622F0, 0027C430, 0x84u, 0x10u, put_small, take_small, 8, 0)
TEAM_MESSAGE(0026268C, 0027EA18, 0x84u, 0x10u, put_small, take_small, 8, 1)

DOOR(0026D150)      /* 2D (net): the teams the host has made, three bits each. 16 and 17 in the six bits that were free in the first word */
{
    const uint32_t c = (uint32_t)ctx->gpr[3] + UDP, at = vm_read32(c); func_0026D150_lifted(ctx); drain(ctx); if (vm_read32(c) != at + 8) return;
    uint32_t w = vm_read32(at) & ~0x00FC0000u; for (uint32_t p = WAS; p < DRIVERS; p++) w |= ((int32_t)vm_read32(player(p) + P_STATE) == -1 ? 2u : vm_read32(player(p) + P_TEAM) & 7u) << (21 - 3 * (p - WAS)); vm_write32(at, w);
}
DOOR(0027B3F4)
{
    const uint32_t w = vm_read32(vm_read32((uint32_t)ctx->gpr[3] + READ)); func_0027B3F4_lifted(ctx); drain(ctx);
    for (uint32_t p = WAS; p < DRIVERS; p++) { Frame f(ctx); f.call(vm_read32(vm_read32(vm_read32(player(p)) + 0xCu)), player(p), w >> (21 - 3 * (p - WAS)) & 7u); }
}
DOOR(002B72E0)      /* the host makes two even teams. The title's lists hold 16 people and lie on its stack: with 17 or 18 the same in our own */
{
    const uint32_t world = (uint32_t)ctx->gpr[3], mode = vm_read8(MODE); struct Man { uint32_t place; float skill; uint32_t team; bool kept; } m[DRIVERS]; uint32_t n = 0;
    if (!vm_read8(world + 0x49DF0u)) for (uint32_t p = 0; p < DRIVERS; p++) { Frame f(ctx); if ((int32_t)f.call(0x002B8140u, player(p)) >= 0 && f.call(0x002B8DE8u, player(p))) m[n++] = { p, real(player(p) + 0x10Cu), 2u, false }; }
    bool host; { Frame f(ctx); host = f.call(0x002543E8u) != 0; }
    if (n <= WAS || !host || mode < 3 || mode > 8 || !(vm_read8(0x016519EDu) & 2u)) { ctx->gpr[3] = world; func_002B72E0_lifted(ctx); return; }
    vm_write8(world + 0x49DF0u, 1); uint32_t in[2] = {};
    std::stable_sort(m, m + n, [](const Man& a, const Man& b) { return a.skill > b.skill; });
    for (uint32_t i = 0, next = 0; i < n; i++) if (!m[i].kept) for (uint32_t k = 0; k < n; k++) if (k != i && vm_read32(player(m[i].place) + 8) == vm_read32(player(m[k].place) + 8)) {      /* two who came together stay together */
        m[i].kept = m[k].kept = true; m[i].team = m[k].team = next; in[next] += 2; next ^= 1u; break; }
    for (uint32_t i = 0; i < n; i++) if (m[i].team == 2) { m[i].team = in[1] < in[0]; in[m[i].team]++; }
    for (uint32_t pass = 0; pass < 10; pass++) {
        float sum[2] = {}; for (uint32_t i = 0; i < n; i++) sum[m[i].team] += m[i].skill;
        const uint32_t strong = sum[1] > sum[0]; const float over = sum[strong] - sum[strong ^ 1u]; bool changed = false;
        for (uint32_t i = 0; i + 1 < n && !changed && over > 0; i++) for (uint32_t k = 1; k < n && !changed; k++) if (m[i].team != m[k].team && !m[i].kept && !m[k].kept) {
            const float d = m[i].team == strong ? m[i].skill - m[k].skill : m[k].skill - m[i].skill; if (d > 0 && d < over * 2.0f) { m[i].team ^= 1u; m[k].team ^= 1u; changed = true; } }
        if (!changed) break;
    }
    for (uint32_t i = 0; i < n; i++) { const uint32_t p = m[i].place; if (p < WAS) vm_write32(0x01652030u + 4 * p, m[i].team); Frame f(ctx); f.call(vm_read32(vm_read32(vm_read32(player(p)) + 0xCu)), player(p), m[i].team); }
    Frame f(ctx); f.call(0x0026D150u, NET);
}

DOOR(002869F0)      /* 63: a captive. The title keeps the 16 for 002597F0, which gives them to the cars and does nothing else with them */
{
    const uint32_t net = (uint32_t)ctx->gpr[3]; read_longer(ctx, func_002869F0_lifted, 0x18u, 4u, [=](uint32_t, uint32_t at) {
        if (!vm_read8(net + DEAF)) for (uint32_t p = WAS; p < DRIVERS; p++) { uint32_t car; { Frame f(ctx); car = f.call(0x002B8784u, player(p)); } if (car) vm_write32(car + 0x4204u, (uint32_t)(int32_t)(int8_t)vm_read8(at + p - WAS)); } });
}
#endif
