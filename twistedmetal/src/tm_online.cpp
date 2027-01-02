// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * Online play: the title's LAN mode over the players' network (ps3recomp/libs/network/np_vlan.h, server/). 1.06.
 *
 * Sony's servers for the title's own online mode are gone. With PS3_NET_LAN set the title still tries to sign in when it
 * starts; its answer is "cancelled" (cellNetCtl.c), and that it says nothing about it is arranged here.
 */
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <chrono>
#include <mutex>
#include <string>
#include <thread>
#include "ppu_recomp.h"
#include "tm_addr.h"
#include "tm_eighteen.h"
#include "tm_guest.h"
#include "tm_honors.h"
#include "np_vlan.h"
#include "tm_voice.h"
#include "tm_online.h"
#include "tm_files.h"
#include "tm_door.h"
#include "tm_join.h"
#include "tm_name.h"
#include "tm_patience.h"

extern "C" int ps3_host_quitting(void);      /* the window is closed (cellSysutil.c) */
void tm_notice(const char* text);        /* tm_pc_options_ui.cpp */
void tm_notice_frame(void);

extern "C" void ps3_hle_register_ctx(uint32_t nid, const char* name, void (*fn)(ppu_context*));

/* cellL10n's two conversions of a string (source, its length, destination, its length; both lengths in units, in and out): the
 * names of players and games are typed in UTF-16 and sent in UTF-8. Up to the end of the string or of the room. */
static void ucs2_to_utf8(ppu_context* ctx)
{
    const uint32_t s = (uint32_t)ctx->gpr[3], sn = (uint32_t)ctx->gpr[4], d = (uint32_t)ctx->gpr[5], dn = (uint32_t)ctx->gpr[6];
    const uint32_t have = sn ? vm_read32(sn) : 0, room = dn ? vm_read32(dn) : 0; uint32_t i = 0, o = 0; uint64_t r = 0;
    for (; s && i < have; i++) {
        const uint32_t c = vm_read16(s + 2 * i); if (!c) break;
        const uint32_t n = c < 0x80 ? 1 : c < 0x800 ? 2 : 3; if (o + n > room) { r = 3; break; }      /* DSTExhausted */
        if (d) { if (n == 1) vm_write8(d + o, (uint8_t)c);
            else if (n == 2) { vm_write8(d + o, (uint8_t)(0xC0 | c >> 6)); vm_write8(d + o + 1, (uint8_t)(0x80 | (c & 63))); }
            else { vm_write8(d + o, (uint8_t)(0xE0 | c >> 12)); vm_write8(d + o + 1, (uint8_t)(0x80 | (c >> 6 & 63))); vm_write8(d + o + 2, (uint8_t)(0x80 | (c & 63))); } }
        o += n; }
    if (d && o < room) vm_write8(d + o, 0);
    if (sn) vm_write32(sn, i); if (dn) vm_write32(dn, o); ctx->gpr[3] = r;
}
static void utf8_to_ucs2(ppu_context* ctx)
{
    const uint32_t s = (uint32_t)ctx->gpr[3], sn = (uint32_t)ctx->gpr[4], d = (uint32_t)ctx->gpr[5], dn = (uint32_t)ctx->gpr[6];
    const uint32_t have = sn ? vm_read32(sn) : 0, room = dn ? vm_read32(dn) : 0; uint32_t i = 0, o = 0; uint64_t r = 0;
    while (s && i < have) {
        const uint32_t b = vm_read8(s + i); if (!b) break;
        const uint32_t n = b < 0x80 ? 1 : (b & 0xE0) == 0xC0 ? 2 : (b & 0xF0) == 0xE0 ? 3 : 0; if (!n || i + n > have) { r = n ? 2 : 1; break; }      /* SRCIllegal, 2: cut off */
        if (o >= room) { r = 3; break; }
        uint32_t c = n == 1 ? b : b & (n == 2 ? 31u : 15u); for (uint32_t k = 1; k < n; k++) c = c << 6 | (vm_read8(s + i + k) & 63u);
        if (d) vm_write16(d + 2 * o, (uint16_t)c); o++; i += n; }
    if (d && o < room) vm_write16(d + 2 * o, 0);
    if (sn) vm_write32(sn, i); if (dn) vm_write32(dn, o); ctx->gpr[3] = r;
}
/* Other players' vehicles above 125 frames a second. The title moves them towards what their owners send (00060C20, 0018AE50 and
 * 001219A0, one per kind of vehicle) and turns their gunners (00167438, 00167650) only in frames of at least 8 ms: on the console
 * that means "not while paused". At 165 frames a second it meant never: the others drove on with their last input, hundreds of
 * units from where they were (2026-12-22, runs\\ln9: up to 1100; both at 60: 0.4). The vehicles' step takes any frame time, so for
 * it the limit is 0.5 ms. The gunners' has 60 a second written into it: it runs that often. */
static const uint32_t SHORT[5] = { 0x00060B40u, 0x0018AD80u, 0x001218C4u, 0x00167420u, 0x00167638u };
static void short_frames()
{
    int n = 0; for (uint32_t a : SHORT) if (vm_read32(a) == 0x3C03126Fu) { vm_write32(a, 0x3A03126Fu); n++; }
    if (n != 5) fprintf(stderr, "[online] frame time limits: %d of 5 where expected\n", n);
}
static float rf(uint32_t a) { const uint32_t u = vm_read32(a); float f; memcpy(&f, &u, 4); return f; }
static bool gunner_turn(uint32_t player)
{
    static float left[32]; player &= 31u;
    const uint32_t game = vm_read32(0x00F5A498u); const int n = game ? (int)vm_read32(game + 0x254u) : 1;
    const float dt = rf(0x017DFD88u) * rf(0x017DFD94u), step = (float)std::max(1, std::min(n, 4)) / 60.0f;
    if (!(dt < step * 0.99f)) { left[player] = 0; return true; }
    if ((left[player] += dt) >= step) { left[player] = std::min(left[player] - step, step); return true; }
    const uint32_t f = 0x0156F380u + player * 480u + 0x1D0u; const uint8_t b = vm_read8(f);      /* what it does in every frame: the first packet is taken */
    if (player < TM_DRIVERS && (b >> 5 & 3) == 1) vm_write8(f, (uint8_t)((b & ~0x60) | 0x40));
    return false;
}
void func_00167438_lifted(ppu_context* ctx); void func_00167650_lifted(ppu_context* ctx);
void func_00167438(ppu_context* ctx) { if (gunner_turn((uint32_t)ctx->gpr[4])) func_00167438_lifted(ctx); }
void func_00167650(ppu_context* ctx) { if (gunner_turn((uint32_t)ctx->gpr[4])) func_00167650_lifted(ctx); }

void tm_net_check_install();      /* tm_net_check.cpp */
void tm_online_register() { short_frames(); tm_net_check_install(); ps3_hle_register_ctx(0x2AD091C6u, "UCS2stoUTF8s", ucs2_to_utf8); ps3_hle_register_ctx(0xFDBF6AC5u, "UTF8stoUCS2s", utf8_to_ucs2); }

static int64_t ms() { using namespace std::chrono; return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count(); }

/* THE STATE OF THE TITLE'S CONNECTION, u32[0x0156CF24]. Who writes it (all writers, 1.06) and what the real game showed (runs/j10_paint: host a, guest b; j13_bots; j10_list):
 *   -1  0x002547E0, 0x002A7D88            before the title's network is up; the cable is out
 *    0  0x002550CC, 0x00256460            network up; a connection has ended (NetDisconnectCallback): in no room. Also 0x004585E0 (the host has thrown him out) and every way in that fails
 *    1  0x002553C8 (a room is made), 0x002556C0 (somebody joins)      on the way in
 *    2  0x00254604, 0x00256114            on the way out (NetDisconnect), until the callback
 *    3  0x00255F38 (NetConnectCallback), 0x00256C18 (NetLeave is done)      IN THE GAME ROOM: before a match, while it loads, and again after it
 *    4  0x002565A8 (NetJoin)              on the way from the room into the match, some frames
 *    5  0x00256C18                        out of the match and back into the room, within one call
 *    6  0x0025672C (NetJoinCallback)      IN THE MATCH
 * A room's life is therefore 1 3 | 4 6 (5) 3 | 4 6 (5) 3 | 2 0. "In a room" is 3 AND MORE (the title asks it that way too, 0x002A4CEC), never 6 alone. What the room does is
 * u32[0x016084C0]: 2 people sit in the room, 3 the host has started and the clock runs, 4 to 8 it loads, 9 the match runs, 10 to 12 it is over. */

/* The room is called like its host, in the list, in the room and wherever else the title says it: all of them have it from these 64 bytes, which every player's PC has for itself. When the host
 * leaves and another player takes over, his name goes there, also in place of one that somebody typed. A room this player makes or joins keeps the name it has. */
constexpr uint32_t ROOM_NAME = 0x0156CF5Eu, ROOM_NAME_SIZE = 0x40u;
static int s_room_host = -1; static bool s_room_new, s_page_new;      /* his number, -1: in no room; the name of the new one is not there yet; the page has not been told */
static uint32_t player_name(uint32_t c, char out[24])      /* the first player of the PC with this number: his length, 0: not known yet */
{
    constexpr uint32_t PLAYERS = 0x01695380u, PLAYER = 0x200u, OWNER = TM_AT_OWNER /* s8 for each place */, SEATS = TM_AT_PLACES_OF /* s8 [number][controller]: his place */;
    const uint32_t seat = vm_read8(SEATS + 4u * c); uint32_t n = 0;
    for (uint32_t i = 0; i <= TM_DRIVERS && !n; i++) {
        const uint32_t p = i ? i - 1u : seat, e = PLAYERS + PLAYER * p; if (p >= TM_DRIVERS || vm_read8(OWNER + p) != c || vm_read32(e + 8u) != c) continue;
        uint8_t s[21]; bool word = false; for (uint32_t k = 0; k < 20u; k++) s[k] = vm_read8(e + 0xCu + k); s[20] = 0;
        for (uint32_t k = 0; s[k];) {      /* it came from his PC: whole letters only, nothing that is no letter */
            const uint32_t b = s[k], l = b < 0x80u ? 1u : b >= 0xC2u && b < 0xE0u ? 2u : (b & 0xF0u) == 0xE0u ? 3u : 0u; uint32_t have = 1; while (have < l && (s[k + have] & 0xC0u) == 0x80u) have++;
            if (l && have == l && b >= 32u && b != 127u && !(b == 0xC2u && s[k + 1u] < 0xA0u)) { memcpy(out + n, s + k, l); n += l; word |= b != ' '; }
            k += have; }
        if (!word) n = 0; }
    return n;
}
static void room_host(uint32_t session, uint32_t host, bool own)
{
    static uint32_t in; static bool mine; if (s_room_host < 0 || session != in) { in = session; s_room_host = (int)host; mine = own; s_room_new = s_page_new = false; return; }
    /* Whoever joins is his own host for the library's first moments (runs/f_room_dry_1_b: "this player", then the real one). A host who is still there hands his room to nobody: from this player to another is no change. */
    if ((int)host != s_room_host) { s_room_host = (int)host; s_room_new |= !mine; mine = own; }
    char name[24]; const uint32_t n = s_room_new ? player_name(host, name) : 0; if (!n) return;      /* asked again */
    for (uint32_t i = 0; i < ROOM_NAME_SIZE; i++) vm_write8(ROOM_NAME + i, i < n ? (uint8_t)name[i] : 0);
    s_room_new = false; s_page_new = true; fprintf(stderr, "[online] a new host: the room is called %.*s\n", (int)n, name); fflush(stderr);
}
void tm_room_name(ppu_context* ctx, uint32_t page)      /* tm_bots.cpp, the page GAME ROOM, once a frame: it takes the name when it is entered (0x0044BA70) and shows its own copy in every frame (0x00451970) */
{
    if (!s_page_new || (int32_t)vm_read32(0x0156CF24u) < 3) return;
    s_page_new = false; Frame f(ctx); f.call(0x0035AF20u, page + 0x1A12u, 0x50u, ROOM_NAME);
}

/* Who the host of the room is, in the room and in the match, also after a change of host. Two players who cannot reach each other send through him, and a room is in the server's list while
 * its host says it is his. It is the host of the library's connection (0x0072373C, NetGetHost), who answers searches (0x00727B80) and is there as long as the room is. The number at
 * 0x0156CF3C is the match's session master: nobody, and an old number, whenever no match runs. */
static uint8_t s_host[4]; static bool s_own;      /* nobody: 0.0.0.0; it is this player */
static void who_hosts(ppu_context* ctx, uint32_t type)
{
    constexpr uint32_t STATE = 0x0156CF24u, ME = 0x0156CF30u, SESSION = 0x0156CF34u, ROW = TM_AT_CLIENTS /* a number's record: the number, negative: nobody; +0x10 his address as text */, ASKED = 0x0156CFD8u /* the host this player joined */;
    static int32_t was; static int beat; const int32_t at = type == 1u ? (int32_t)vm_read32(STATE) : 0;
    if (at == 2 && !s_own) { was = at; return; }      /* on the way out: the last words of this player may have to go through him */
    uint8_t ip[4] = {}; bool own = false; if (at < 3) s_room_host = -1;
    if (at >= 3) {
        if (at == was && ++beat % 8) return;      /* it takes the library's lock */
        const uint32_t session = vm_read32(SESSION); uint32_t host = 256; if (session) { Frame f(ctx); vm_write32(f.local(0), 256); if (!f.call(0x0072373Cu, session, f.local(0))) host = vm_read32(f.local(0)); }
        if (host >= TM_PLACES) return;      /* no host for a moment: the next one comes; asked again in the next frame if this was the first time */
        was = at; room_host(session, host, host == vm_read32(ME));
        if (host == vm_read32(ME)) { np_vlan_ip(ip, 0); own = true; }
        else {
            const uint32_t row = ROW + host * 0xE8u; char s[17]; for (uint32_t k = 0; k < 16; k++) s[k] = (char)vm_read8(row + 0x10u + k); s[16] = 0; unsigned n[4]; char more;
            const bool good = vm_read32(row) == host && sscanf(s, "%3u.%3u.%3u.%3u%c", &n[0], &n[1], &n[2], &n[3], &more) == 4 && n[0] == 10 && n[1] == 77 && n[2] < 256 && n[3] < 256;
            for (uint32_t k = 0; k < 4; k++) ip[k] = good ? (uint8_t)n[k] : vm_read8(ASKED + k); } }
    else was = at;
    s_own = own; if (memcmp(ip, s_host, 4)) { memcpy(s_host, ip, 4); np_vlan_set_host(ip[0] ? ip : nullptr); fprintf(stderr, "[online] the host: %u.%u.%u.%u%s\n", ip[0], ip[1], ip[2], ip[3], s_own ? ", this player" : ""); fflush(stderr); }
}
bool tm_net_host(uint8_t ip[4]) { memcpy(ip, s_host, 4); return s_host[0] != 0; }      /* for others who want to know (tm_designs.cpp); the thread of tm_online_frame only */
bool tm_net_own() { return s_own; }

/* Players who are gone. The title's library keeps a connection for 30 s of silence, a host's for 7.5 s, which also throws out whoever's PC loads for that
 * long: 20 s for all who have a place (tm_join_silence). Who does not answer the network's own pings either (or said goodbye: his program is closed) goes at once. A guest judges the host
 * only; about the others the host decides. */
static std::mutex s_lock; static struct { uint32_t at; int64_t since; int was; uint32_t silence; TmPatience stood; bool in; } s_line[32];      /* the library's connections: since when there is no way to him, how the way was before, how long he may be silent, how long it has stood, he has (or had) a place in the room */
/* How long this one may be silent from now on. Whoever has had a place keeps the long time, also in a moment in which the title gives the places anew. With the lock. */
static uint32_t silence_of(uint32_t c, bool& in) { if (!in) in = !tm_join_newcomer(c); return in ? 20000u : tm_join_silence(c); }
void func_00740238_lifted(ppu_context* ctx);
void func_00740238(ppu_context* ctx)      /* one stands: its limits in ms, silence (r4) and how often to say something (r5) */
{
    if (np_vlan_on()) {
        const uint32_t c = (uint32_t)ctx->gpr[3]; std::lock_guard<std::mutex> g(s_lock); int k = -1; bool in = false;
        for (int i = 31; i >= 0; i--) if (s_line[i].at == c || (!s_line[i].at && (k < 0 || s_line[k].at != c))) k = i;
        if (k >= 0 && s_line[k].at != c) s_line[k] = { c, 0, 0, 0, { ms() }, false };      /* one that stood already keeps what is known: each time somebody leaves, the host's library sets the limits of all the others again (0x007037DC) */
        const uint32_t silence = silence_of(c, k >= 0 ? s_line[k].in : in); if (k >= 0) s_line[k].silence = silence;
        ctx->gpr[4] = silence; ctx->gpr[5] = 2000; }
    func_00740238_lifted(ctx);
}
uint32_t tm_net_name(uint32_t c, char out[24]) { return player_name(c, out); }
bool tm_net_end(const uint8_t ip[4])
{
    std::lock_guard<std::mutex> g(s_lock); bool any = false;
    for (auto& l : s_line) if (l.at && vm_read32(l.at) == 0x1Bu) { uint8_t his[4]; for (uint32_t k = 0; k < 4; k++) his[k] = vm_read8(l.at + 8u + k); if (!memcmp(his, ip, 4)) { vm_write32(l.at + 0x54u, 1); l.at = 0; any = true; } }
    return any;
}
static void lost_players(uint32_t type)
{
    static int64_t next; const int64_t t = ms(); if (t < next) return; next = t + 100;
    std::lock_guard<std::mutex> g(s_lock);
    for (auto& l : s_line) {
        if (!l.at) continue; if (type != 1u || vm_read32(l.at) != 0x1Bu /* it stands */) { l.at = 0; continue; }
        uint8_t ip[4]; for (uint32_t k = 0; k < 4; k++) ip[k] = vm_read8(l.at + 8u + k);
        if (const uint32_t silence = silence_of(l.at, l.in); silence != l.silence) { l.silence = silence; vm_write32(l.at + 0x54u, silence); fprintf(stderr, "[join] %u.%u.%u.%u may be silent for %.1f s now\n", ip[0], ip[1], ip[2], ip[3], silence / 1000.0); fflush(stderr); }
        if (l.stood.look(t) > 35000 && !l.in) { vm_write32(l.at + 0x54u, 1); l.at = 0; fprintf(stderr, "[online] %u.%u.%u.%u has got no place in 35 s: out\n", ip[0], ip[1], ip[2], ip[3]); fflush(stderr); continue; }      /* his own title has given up after 30. Not by the clock: while our title loads, nobody gets a place */
        np_vlan_quality_t q; const int way = np_vlan_quality(ip, &q) ? q.state : 0; if (way != 4) { l.since = 0; l.was = l.in || way > l.was ? way : l.was; continue; }
        if (!l.since) l.since = t;
        if ((l.was < 2 && t < l.since + 3000) || (!s_own && memcmp(ip, s_host, 4))) continue;      /* 2, 3: it was up a moment ago, he said goodbye. For somebody without a place it is enough that it ever was: the others wait for him */
        vm_write32(l.at + 0x54u, 1); l.at = 0; fprintf(stderr, "[online] %u.%u.%u.%u is gone\n", ip[0], ip[1], ip[2], ip[3]); fflush(stderr); }      /* its limit: the library drops him in its next update as if he had been silent for too long */
}

/* Three places where the title's library believes what another player's packet says about lengths: what a host says about his game, and what somebody says who looks for games, go onto its
 * stack (room for 312 bytes, its own have 300 at most); a piece of a long message goes to where the piece says. These run right before the copying: r3 where to, r5 how many. */
void tm_answer_fits(ppu_context* ctx) { if ((uint32_t)ctx->gpr[5] > 300u) ctx->gpr[5] = 300; }      /* 0x007254C0 */
void tm_search_fits(ppu_context* ctx) { if ((uint32_t)ctx->gpr[5] > 300u) ctx->gpr[5] = 300; }      /* 0x0072617C */
void tm_piece_fits(ppu_context* ctx)      /* 0x0073A690; r29: the whole message, its length at +0xC */
{
    const uint32_t at = vm_read32((uint32_t)ctx->gpr[1] + 0x94u), all = vm_read32((uint32_t)ctx->gpr[29] + 0xCu); if (at > all || (uint32_t)ctx->gpr[5] > all - at) ctx->gpr[5] = 0;
}

static int64_t s_visit;      /* the player has come to a page of online play and has not been told what is wrong; 0: nothing to say */
static bool s_told, s_first; /* said since the network started; the list has not been open since: its start and the list that opens after it are one visit */
/* The server keeps this player out: why and for how long yet. false: it does not. */
bool tm_ban_notice()
{
    char why[641]; uint32_t left; if (!np_vlan_ban(why, sizeof why, &left)) return false;
    std::string t = "You are banned from online play."; size_t n = 0, k = 0; while (why[n] && k <= 200) k += (why[++n] & 0xC0) != 0x80;      /* so many letters leave room for the last line, however wide they are */
    if (*why) t += "\n\nReason: " + (why[n] ? std::string(why, n) + "..." : std::string(why));
    const uint32_t unit = left > 86400u ? 86400u : left > 3600u ? 3600u : 60u, many = left / unit + (left % unit != 0);
    t += left ? "\n\nTime left: " + std::to_string(many) + (unit == 86400u ? " day" : unit == 3600u ? " hour" : " minute") + (many == 1u ? "" : "s") : std::string("\n\nThis ban does not end.");
    tm_notice(t.c_str()); return true;
}
/* Out of the room, for one who has no business there (banned: with players who are connected already he could go on from match to match). It is what YES on the page QUIT does (0x0044E598), also from the
 * page RESULTS, where everybody stands after a match; the title goes back to the list of games by itself. false: neither page is up yet. */
bool leave_room(ppu_context* ctx, const char* why)
{
    const uint32_t ui = vm_read32(0x00F52408u), g = vm_read32(0x00F52404u); if (!ui || !g) return false;
    const uint32_t n = vm_read32(g + 0x12Cu + 0x2A10u), top = n && n < 10u ? vm_read32(g + 0x12Cu + 0x10u + 4u * n) : 0, room = vm_read32(ui + 0x3A88u);
    if (!top || !room || (top != room && top != vm_read32(ui + 0x3B0Cu))) return false;
    Frame f(ctx); f.call(0x0044C35Cu, room); f.call(0x005D435Cu, vm_read32(room + 0x1F8u), 0); f.call(0x005DE46Cu, room); vm_write8(room + 0x1EE6u, 1);
    fprintf(stderr, "[online] %s: this player leaves the room\n", why); fflush(stderr); return true;
}
/* The server keeps him from the others. He is told at each visit, and once when it happens while he is on these pages, and does not stay in a room: not in a match or on the way there, that one goes on. */
struct Kept { bool told, out; };
static void kept_out(ppu_context* ctx, uint32_t type, Kept& k, bool is, bool (*notice)(), const char* why)
{
    if (!is) { k = {}; return; } if (type != 1u) return;
    const int32_t at = (int32_t)vm_read32(0x0156CF24u); const bool page = at < 3 || (at == 3 && vm_read32(0x016084C0u) <= 2u);
    if ((s_visit || (page && !k.told)) && notice()) { k.told = s_told = true; s_visit = 0; }
    if (at < 3) k.out = false; else if (page && !k.out) k.out = leave_room(ctx, why);
}
void tm_online_visit() { const bool said = s_first && s_told; s_first = false; if (!said) s_visit = ms(); }

void tm_bots_frame(ppu_context* ctx, uint32_t type);      /* tm_bots.cpp */
#include "tm_balance.h"
#include "tm_designs.h"
#include "tm_designs_on.h"
extern "C" void rsx_live_draw_front_end(int there);
void tm_online_frame(ppu_context* ctx)
{
    const bool menus = vm_read32(0x00F52408u) != 0; rsx_live_draw_front_end(menus);      /* the menus with their cars: Evil HD gives those no stones and the full motion blur (Axel's tyres) */
    tm_notice_frame();      /* before the test: a notice can come up offline too */
    tm_files_frame(menus); tm_honors_frame(ctx, menus);
    using Clock = std::chrono::steady_clock; const bool paint = tm_designs_on(); const auto t0 = Clock::now(); if (paint) tm_designs_own_frame(ctx); const auto own = Clock::now() - t0;      /* the player's own paint jobs: offline, too */
    if (!np_vlan_on()) { tm_balance_frame(0, false); return; }
    constexpr uint32_t TYPE = 0x0156CF08u, STATE = 0x015F8208u, SPEAKS = 0x01220AC5u;     /* 1 LAN, 2 internet; NetInit's state; it shows its errors */
    const uint32_t type = vm_read32(STATE) ? vm_read32(TYPE) : 0u;      /* the title never puts TYPE back: with its network shut down (state 0) the player is offline */
    static uint32_t was; if (type != was) { was = type; s_visit = type == 1u ? ms() : 0; s_told = false; s_first = true; }
    /* This order is meant: who may not play goes before anybody asks who the host is, the door knows the host, the line knows whom the door lets in, a connection is ended by both, and the names are those of who is left. */
    tm_bots_frame(ctx, type);
    static Kept ban, changed; const bool banned = np_vlan_ban(nullptr, 0, nullptr); const int files = banned ? 0 : np_vlan_files(nullptr);
    kept_out(ctx, type, ban, banned, tm_ban_notice, "banned"); kept_out(ctx, type, changed, files == 1 || files == 2, tm_files_notice, files == 2 ? "files not checked" : "changed files");
    who_hosts(ctx, type); tm_balance_frame(type, s_own); tm_door_frame(ctx, type); tm_join_frame(ctx, type); lost_players(type); tm_name_frame(ctx, type); tm_voice_frame(type);
    static bool bye; if (!bye && ps3_host_quitting()) { bye = true; std::thread(np_vlan_stop).detach(); }      /* the title plays on for up to 3 s: the others need not wait for it */
    static bool quiet;
    if (type == 2u) { if (vm_read8(SPEAKS)) { vm_write8(SPEAKS, 0); quiet = true; } }
    else if (quiet) { vm_write8(SPEAKS, 1); quiet = false; }
    if (paint) { const auto t = Clock::now(); tm_designs_frame(ctx, type);      /* other players' paint jobs: behind who_hosts, it asks for the host (tm_net_host) */
      static double sum, most; static int n; const double ms = std::chrono::duration<double, std::milli>(own + (Clock::now() - t)).count(); sum += ms; most = std::max(most, ms);
      if (++n == 3600) { if (type == 1u) fprintf(stderr, "[design] paint jobs: %.4f ms of a frame, at most %.3f\n", sum / n, most); sum = most = 0; n = 0; } }

    /* online play does not work: say why, at each visit */
    if (s_visit && !tm_name_page_up()) {
        const int state = np_vlan_state(); const char* say = nullptr; char name[17]; std::string other;
        if (state == NP_VLAN_WRONG_VERSION) say = getenv("TM_UPDATES") ? "You need the newest version of Calypso to play online.\n\nClose the game and start Calypso: it updates itself." : "You need the newest version of Calypso to play online.\n\nGet it, then start the game again.";      /* TM_UPDATES: the launcher has an address for updates (GameLauncher.cs) */
        else if (state == NP_VLAN_OFF) say = "Mods are for playing offline.\n\nTurn yours off on Calypso's Mods page to play online.";
        else if (state == NP_VLAN_NOT_YET) say = "Online play is not open yet.\n\nIt comes with an update of Calypso. Playing alone and in split screen works.";
        else if (state == NP_VLAN_ELSEWHERE) { np_vlan_name(name); other = std::string(*name ? name : "Your name") + " is playing on another PC right now.\n\nOnly one at a time."; say = other.c_str(); }
        else if (state == NP_VLAN_NO_SERVER || (state == NP_VLAN_CONNECTING && ms() > s_visit + 10000)) say = "The online server cannot be reached.\n\nCheck your internet connection and try again.";
        if (say) { tm_notice(say); s_told = true; } if (say || state == NP_VLAN_JOINED) s_visit = 0; }
}
