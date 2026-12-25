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
#include <thread>
#include "ppu_recomp.h"
#include "tm_addr.h"
#include "tm_guest.h"
#include "np_vlan.h"
#include "tm_voice.h"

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
    if (player < 16u && (b >> 5 & 3) == 1) vm_write8(f, (uint8_t)((b & ~0x60) | 0x40));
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

/* Who the host of the room is, in the room and in the match, also after a change of host. Two players who cannot reach each other send through him, and a room is in the server's list while
 * its host says it is his. It is the host of the library's connection (0x0072373C, NetGetHost), who answers searches (0x00727B80) and is there as long as the room is. The number at
 * 0x0156CF3C is the match's session master: nobody, and an old number, whenever no match runs. */
static uint8_t s_host[4]; static bool s_own;      /* nobody: 0.0.0.0; it is this player */
static void who_hosts(ppu_context* ctx, uint32_t type)
{
    constexpr uint32_t STATE = 0x0156CF24u, ME = 0x0156CF30u, SESSION = 0x0156CF34u, ROW = 0x01652B28u /* a number's record: the number, negative: nobody; +0x10 his address as text */, ASKED = 0x0156CFD8u /* the host this player joined */;
    static int32_t was; static int beat; const int32_t at = type == 1u ? (int32_t)vm_read32(STATE) : 0;
    if (at == 2 && !s_own) { was = at; return; }      /* on the way out: the last words of this player may have to go through him */
    uint8_t ip[4] = {}; bool own = false;
    if (at >= 3) {
        if (at == was && ++beat % 8) return;      /* it takes the library's lock */
        const uint32_t session = vm_read32(SESSION); uint32_t host = 256; if (session) { Frame f(ctx); vm_write32(f.local(0), 256); if (!f.call(0x0072373Cu, session, f.local(0))) host = vm_read32(f.local(0)); }
        if (host > 16u) return;      /* no host for a moment: the next one comes; asked again in the next frame if this was the first time */
        was = at;
        if (host == vm_read32(ME)) { np_vlan_ip(ip, 0); own = true; }
        else {
            const uint32_t row = ROW + host * 0xE8u; char s[17]; for (uint32_t k = 0; k < 16; k++) s[k] = (char)vm_read8(row + 0x10u + k); s[16] = 0; unsigned n[4]; char more;
            const bool good = vm_read32(row) == host && sscanf(s, "%3u.%3u.%3u.%3u%c", &n[0], &n[1], &n[2], &n[3], &more) == 4 && n[0] == 10 && n[1] == 77 && n[2] < 256 && n[3] < 256;
            for (uint32_t k = 0; k < 4; k++) ip[k] = good ? (uint8_t)n[k] : vm_read8(ASKED + k); } }
    else was = at;
    s_own = own; if (memcmp(ip, s_host, 4)) { memcpy(s_host, ip, 4); np_vlan_set_host(ip[0] ? ip : nullptr); fprintf(stderr, "[online] the host: %u.%u.%u.%u%s\n", ip[0], ip[1], ip[2], ip[3], s_own ? ", this player" : ""); fflush(stderr); }
}
bool tm_net_host(uint8_t ip[4]) { memcpy(ip, s_host, 4); return s_host[0] != 0; }      /* for others who want to know (tm_designs.cpp); the thread of tm_online_frame only */

/* Players who are gone. The title's library keeps a connection for 30 s of silence, a host's for 7.5 s, which also throws out whoever's PC loads for that
 * long: 20 s for all. Who does not answer the network's own pings either (or said goodbye: his program is closed) goes at once. A guest judges the host
 * only; about the others the host decides. */
static std::mutex s_lock; static struct { uint32_t at; int64_t since; int was; } s_line[32];      /* the library's connections: since when there is no way to him, how the way was before */
void func_00740238_lifted(ppu_context* ctx);
void func_00740238(ppu_context* ctx)      /* one stands: its limits in ms, silence (r4) and how often to say something (r5) */
{
    if (np_vlan_on()) {
        const uint32_t c = (uint32_t)ctx->gpr[3]; std::lock_guard<std::mutex> g(s_lock); int k = -1;
        for (int i = 31; i >= 0; i--) if (s_line[i].at == c || (!s_line[i].at && (k < 0 || s_line[k].at != c))) k = i;
        if (k >= 0) s_line[k] = { c, 0, 0 };
        ctx->gpr[4] = 20000; ctx->gpr[5] = 2000; }
    func_00740238_lifted(ctx);
}
static void lost_players(uint32_t type)
{
    static int64_t next; const int64_t t = ms(); if (t < next) return; next = t + 100;
    std::lock_guard<std::mutex> g(s_lock);
    for (auto& l : s_line) {
        if (!l.at) continue; if (type != 1u || vm_read32(l.at) != 0x1Bu /* it stands */) { l.at = 0; continue; }
        uint8_t ip[4]; for (uint32_t k = 0; k < 4; k++) ip[k] = vm_read8(l.at + 8u + k);
        np_vlan_quality_t q; const int way = np_vlan_quality(ip, &q) ? q.state : 0; if (way != 4) { l.since = 0; l.was = way; continue; }
        if (!l.since) l.since = t;
        if ((l.was < 2 && t < l.since + 3000) || (!s_own && memcmp(ip, s_host, 4))) continue;      /* 2, 3: it was up a moment ago, he said goodbye */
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
void tm_online_visit() { const bool said = s_first && s_told; s_first = false; if (!said) s_visit = ms(); }

void tm_bots_frame(ppu_context* ctx, uint32_t type);      /* tm_bots.cpp */
#include "tm_balance.h"
#include "tm_designs.h"
#include "tm_designs_on.h"
extern "C" void rsx_live_draw_front_end(int there);
void tm_online_frame(ppu_context* ctx)
{
    rsx_live_draw_front_end(vm_read32(0x00F52408u) != 0);      /* the menus with their cars: Evil HD gives those no stones and the full motion blur (Axel's tyres) */
    tm_notice_frame();      /* before the test: a notice can come up offline too */
    using Clock = std::chrono::steady_clock; const bool paint = tm_designs_on(); const auto t0 = Clock::now(); if (paint) tm_designs_own_frame(ctx); const auto own = Clock::now() - t0;      /* the player's own paint jobs: offline, too */
    if (!np_vlan_on()) { tm_balance_frame(0, false); return; }
    constexpr uint32_t TYPE = 0x0156CF08u, STATE = 0x015F8208u, SPEAKS = 0x01220AC5u;     /* 1 LAN, 2 internet; NetInit's state; it shows its errors */
    const uint32_t type = vm_read32(STATE) ? vm_read32(TYPE) : 0u;      /* the title never puts TYPE back: with its network shut down (state 0) the player is offline */
    tm_bots_frame(ctx, type); who_hosts(ctx, type); tm_balance_frame(type, s_own); lost_players(type); tm_voice_frame(type);
    static bool bye; if (!bye && ps3_host_quitting()) { bye = true; std::thread(np_vlan_stop).detach(); }      /* the title plays on for up to 3 s: the others need not wait for it */
    static bool quiet;
    if (type == 2u) { if (vm_read8(SPEAKS)) { vm_write8(SPEAKS, 0); quiet = true; } }
    else if (quiet) { vm_write8(SPEAKS, 1); quiet = false; }
    if (paint) { const auto t = Clock::now(); tm_designs_frame(ctx, type);      /* other players' paint jobs: behind who_hosts, it asks for the host (tm_net_host) */
      static double sum, most; static int n; const double ms = std::chrono::duration<double, std::milli>(own + (Clock::now() - t)).count(); sum += ms; most = std::max(most, ms);
      if (++n == 3600) { if (type == 1u) fprintf(stderr, "[design] paint jobs: %.4f ms of a frame, at most %.3f\n", sum / n, most); sum = most = 0; n = 0; } }

    /* online play does not work: say why, at each visit */
    static uint32_t was; if (type != was) { was = type; s_visit = type == 1u ? ms() : 0; s_told = false; s_first = true; }
    if (s_visit) {
        const int state = np_vlan_state(); const char* say = nullptr;
        if (state == NP_VLAN_WRONG_VERSION) say = getenv("TM_UPDATES") ? "You need the newest version of Calypso to play online.\n\nClose the game and start Calypso: it updates itself." : "You need the newest version of Calypso to play online.\n\nGet it, then start the game again.";      /* TM_UPDATES: the launcher has an address for updates (GameLauncher.cs) */
        else if (state == NP_VLAN_OFF) say = "Mods are for playing offline.\n\nTurn yours off on Calypso's Mods page to play online.";
        else if (state == NP_VLAN_NOT_YET) say = "Online play is not open yet.\n\nIt comes with an update of Calypso. Playing alone and in split screen works.";
        else if (state == NP_VLAN_NO_SERVER || (state == NP_VLAN_CONNECTING && ms() > s_visit + 10000)) say = "The online server cannot be reached.\n\nCheck your internet connection and try again.";
        if (say) { tm_notice(say); s_told = true; } if (say || state == NP_VLAN_JOINED) s_visit = 0; }
}
