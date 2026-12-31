// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * A packet of another player is looked through before the title works on it. BCUS98106 1.06.
 *
 * THE TITLE'S PACKETS. One is a row of messages: u32 code << 24 | .. and what follows it. The first is 0x01 (the packet's length in words, its number, the sender's clock), the last 0x00.
 * 0x0025BD48 takes the code of each, 0 to 255, as the place in its table of handlers (NET + 0x64464, 8 bytes each) and calls what stands there; the handler goes on to the next message
 * itself. The table has 0x00 to 0x9F; what stands behind it belongs to somebody else. Four of the 160 handlers are empty (0x00284BD4, 0x0028779C, 0x00289934, 0x0028A3F4): they go on to
 * nothing, and the title would call them for ever. Nobody sends such codes; a player with a changed program can: he holds the room's key like everybody else.
 * What our transport carries (np_vlan.c) is under the title's own encryption, so the first place where a message can be read is here: the two functions the title gives to its library for
 * received messages, 0x0025C078 (what may get lost) and 0x0025C144 (what may not). Both are reached through pointers only: they are taken over at the start, the game's code stays as it is.
 *
 * THE RULE. The packet is walked with the title's own sizes (u32[0x0156F100 + 4 * code], and the three that say their length themselves, as 0x0025D2CC has them) up to its 0x00. A code without
 * a handler, a message that goes on behind the end of what came, or no 0x00: the whole packet is left out, as the title leaves out one that does not begin with 0x01. What we send ourselves
 * goes in the title's own messages (0x0B the room's settings, 0x16 shots, 0x29 and 0x2B a car and its look, 0x5B the specials of the new cars) and passes; paint jobs travel beside them (np_share.h).
 *
 * The title's parties (0x0021E7F4, a third function of the same kind with a table for 0x00 to 0x0F) need Sony's servers: without a party there is no message of one.
 *
 * TM_NET_CHECK=0: off. The bench: tests/net_check.
 */
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include "ppu_recomp.h"
#include "tm_eighteen.h"
#include "tm_guest.h"

extern "C" void ppu_register_function(uint64_t addr, void (*fn)(ppu_context*));
extern "C" void (*g_ps3_nowhere)(ppu_context*);

namespace {
constexpr uint32_t NET = 0x0156F380u, HANDLERS = NET + 0x64464u, SIZES = 0x0156F100u, CODES = 0xA0u, LISTED = 402u /* 0x0160867A to 0x0160880C: the title writes the codes of a packet down */;
constexpr uint32_t VOICE = 0x40Cu /* a slot of 0x418 bytes with 12 in front, the sender's and the receiver's */, LIBRARY = 0x00F2AC14u, PARTY = 0x0162B394u;
enum { GOOD, NO_HANDLER, TOO_LONG };

thread_local uint32_t s_came;      /* the length of what the library is working on: a kind, a number, the packet; 0: not known */

/* An entry of the title's table that leads to no function would be called for ever (0025BD48). Looked up once, and again when it is another one. */
bool handler_there(uint32_t code)
{
    static uint32_t good[CODES]; const uint32_t entry = vm_read32(HANDLERS + 8 * code); if (entry && entry == good[code]) return true;
    if (!entry || (entry & 3u) || entry >= 0x02000000u || !ppu_lookup_function(vm_read32(entry))) return false;
    good[code] = entry; return true;
}

int walk(uint32_t at, uint32_t left, uint32_t& code)
{
    for (uint32_t n = 0; n < LISTED && left >= 4; n++) {
        code = vm_read8(at); if (!code) return GOOD;
        if (code >= CODES || code == 0x56u || code == 0x71u || code == 0x86u || code == 0x91u || !handler_there(code)) return NO_HANDLER;
        uint32_t size = vm_read32(SIZES + 4 * code);
        if (code == 0x04u) size = ((vm_read8(at + 1) & 7u) * 5 + 0x25u) & ~3u;
        else if (code == 0x3Du) size = (vm_read8(at + 2) * 5u + 0x25u) & ~3u;
        else if (code == 0x5Fu) { const uint32_t voice = vm_read16(at + 2); if (voice > VOICE) return TOO_LONG; size = (voice + 8) & ~3u; }
        if (!size || size > left) return TOO_LONG;
        at += size; left -= size; }
    return TOO_LONG;
}

/* How many bytes of the packet are really there. The library copies what came, without its first two bytes, to a place of its own; a long one that came in pieces has a record (0x34 bytes: +0xC its length, +0x30 where). */
uint32_t length(uint32_t at)
{
    const uint32_t lib = vm_read32(LIBRARY); if (s_came > 2 && lib && at == vm_read32(lib + 0x28u)) return s_came - 2;
    if (const uint32_t whole = lib ? vm_read32(lib + 0x20u) : 0) for (uint32_t i = 0; i < 256; i++) if (vm_read32(whole + 0x34u * i) && vm_read32(whole + 0x34u * i + 0x30u) == at) return vm_read32(whole + 0x34u * i + 0xCu);
    return vm_read32(at) >> 12 & 0x7FCu;      /* what it says itself */
}

void left_out(int why, uint32_t code, int client)
{
    using namespace std::chrono; static uint32_t many; static steady_clock::time_point next; many++; const auto now = steady_clock::now(); if (now < next) return; next = now + minutes(1);
    const int place = client >= 0 && client < (int)TM_PLACES ? (int8_t)vm_read8(TM_AT_PLACES_OF + 4u * (uint32_t)client) : -1;
    fprintf(stderr, "[online] a packet of the player at place %d (number %d) is left out: its message %02X %s; %u so far\n", place, client, code, why == NO_HANDLER ? "does not exist" : "goes on behind the end", many); fflush(stderr);
}

tm_ppu_fn s_packet[2], s_party, s_in[3];
}
void (*tm_net_seen)(int client, uint32_t at, uint32_t len);      /* tm_report.cpp looks at the good ones that can get lost, too */
namespace {
template <int K> void packet(ppu_context* ctx)      /* r5 the sender's number, r6 the packet; back: how much was used */
{
    const uint32_t at = (uint32_t)ctx->gpr[6]; uint32_t code = 0; const int client = (int)ctx->gpr[5];
    if (at && client != 256 && vm_read8(at) == 1u) {
        const uint32_t n = length(at); if (const int why = walk(at, n, code)) { left_out(why, code, client); ctx->gpr[3] = 0; return; }
        if (K == 0 && tm_net_seen) tm_net_seen(client, at, n); }
    s_packet[K](ctx);
}
/* THE LAST NET. 0025BD48 takes the next code from where the handler left the cursor, and only the handler of 00 ends its loop. When the cursor is somewhere else than the walk above says, a code behind the table is
 * rubbish and would be called for ever: on every PC that got the packet, at the same moment. Then the packet is over. (ps3recomp, runtime/ppu/ppu_loader.cpp: what a call to nowhere does.) */
void nowhere(ppu_context* ctx)
{
    if ((uint32_t)ctx->lr != 0x0025BFD4u) return;
    const uint32_t many = vm_read32(0x0160880Cu), at = vm_read32(NET + 0x6354Cu); vm_write8(NET + 0x62EB4u, 0);
    static int said; if (said++ >= 20) return; char row[200]; int n = 0; row[0] = 0;
    for (uint32_t i = many > 40u ? many - 40u : 0u; i < many && i < LISTED && n < 190; i++) n += snprintf(row + n, sizeof row - (size_t)n, " %02X", vm_read8(0x0160867Au + i));
    fprintf(stderr, "[online] a packet came apart at 0x%08X (%08X): its messages were%s; the rest is left out\n", at, vm_read32(at), row); fflush(stderr);
}
void party(ppu_context* ctx) { if (vm_read32(PARTY + 0x25Cu)) s_party(ctx); else ctx->gpr[3] = 0; }      /* the party's connection */
template <int K, int LENGTH> void came(ppu_context* ctx) { const uint32_t was = s_came; s_came = (uint32_t)ctx->gpr[LENGTH]; s_in[K](ctx); drain(ctx); s_came = was; }      /* the library's three ways in: r3.. what and from whom */
}   // namespace

void tm_net_check_install()
{
    g_ps3_nowhere = nowhere; if (const char* e = getenv("TM_NET_CHECK"); e && *e == '0') return;
    const struct { uint32_t at; tm_ppu_fn* was; void (*ours)(ppu_context*); } T[] = { { 0x0025C078u, &s_packet[0], packet<0> }, { 0x0025C144u, &s_packet[1], packet<1> }, { 0x0021E7F4u, &s_party, party },
        { 0x0072BDB0u, &s_in[0], came<0, 8> }, { 0x0072BE1Cu, &s_in[1], came<1, 5> }, { 0x0072BF74u, &s_in[2], came<2, 6> } };
    int n = 0; for (const auto& t : T) if ((*t.was = ppu_lookup_function(t.at))) { ppu_register_function(t.at, t.ours); n++; }
    if (n != 6) fprintf(stderr, "[online] the check of packets: %d of 6 places where expected\n", n);
}
