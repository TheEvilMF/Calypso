// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - the players' network (np_vlan.h): the sockets, the threads and the server around np_path.c, which knows the ways from player to player
 *
 * To the server over TCP, frames and the hello as psnr's (psnr/psnr.h): type u8 | length u16 | request number u32 | body, big-endian. What the server
 * sends unasked has no request number.
 *   HELLO 0x01      psnr's, and behind the version what names this PC: count u8 | each [16] | 2 u8 | the kind of each u8 (np_pcid.h)
 *                   -> HELLO_ACK 0x81: user u32 | [4] | token u32 | u8 | names u8 (0 off, 1 he has one, 2 he needs one) | his name [16] | reports u8 (1: it wants MATCH_REPORT)      (a server without names ends before them)
 *                   REFUSED 0x8F with 11: he is kept out: seconds yet u32 (0: for good) | why: length u16, text; with 12: his name [16] plays on another PC
 *   JOIN_LAN 0x40   the address wished for [4] | user u32, token u32 of the connection that broke, if there was one     -> LAN_JOINED 0x97: the address [4]
 *   LAN_SELF 0x42   how others may reach us: count u8 | { kind u8 | address 4 or 16 | port u16 }      kinds: 0 own network, 1 a door in the router, 2 IPv6
 *   LAN_MEET 0x43   address [4]: bring us together
 *   LAN_PEER 0xA9   <- address [4] | secret [16] | we asked u8 | count u8 | addresses as above, and kind 3 = as the server sees him | his name [16], if the server has names
 *   LAN_NOBODY 0xAA <- address [4]: nobody has it
 *   LOBBY_SET 0x44  what our title answers to somebody who looks for rooms (see `rooms`), when it changes and every 5 s; empty: we are not the host of one
 *   LOBBY_LIST 0x45 nothing: which rooms are there
 *   LOBBIES 0xAB    <- last u8 (1: that was all of them) | each room: its host's address [4] | what he says about it: length u16, bytes.   At most 4000 bytes a frame
 *   LOBBY_DOOR 0x47 our room's number [16] | count u8 | addresses [4] of those we have thrown out      behind every LOBBY_SET, and when there is one more
 *   NAME_ASK 0x46   take u8 (0 only ask, 1 take it) | name [16]     NAME_SAYS 0xAC <- code u8 (np_vlan_name_says) | take u8 | name [16]
 *   FILES_ASK 0xAD  <- 1 | number [16]: say your files;  2: they are good;  3 | kinds u16 | why u8 (1 changed, 2 could not be checked)
 *   FILES_SAY 0x48  1 | state u8 x 8 | sum [32] x 5 | proof [32]: SHA-256 of "CALYPSO FILES 1" | number | user u32 | token u32 | states and sums
 *   MATCH_REPORT 0x49  what this game saw of the others in the match that is over, as text (np_vlan_report), at most 8192 bytes. No answer. Only to a server whose HELLO_ACK has asked for it: another one ends the connection
 *   HONOR_ASK 0x4B  1 | off [16]: who has an aura or a name in colors? And on which vehicles I wear none (a bit each)      <- HONORS, now and whenever it changes; REFUSED: this server has none
 *   HONORS 0xAE     <- 1 | number of this table u32 | n u8 (to 80) | size u8 (44, or more one day) | n times: name [16] | aura u8 | effect u8 | speed u8 | colors [9] | off [16]
 * To the server over UDP, from the same port the players use:
 *   "PSNR" 0x01 user token word u32      how it finds us, every 5 s     <- "PSNR" 0x81 | our address as it sees it [4] or [16] | port | word u32, for the next time (see word()) | our token
 *
 * Two threads: one for the UDP sockets and everything that has to happen on time (within half a millisecond), one for the server. s_lock protects np_path.c
 * and what is marked so below; it is held for thinking only: datagrams and lines for the log go into the holder's box_t and leave after it.
 */
#include "np_vlan.h"
#include "np_path.h"
#include "np_pcid.h"
#include "np_portmap.h"
#include "np_psnr.h"
#ifdef _WIN32
#define _CRT_RAND_S                                /* rand_s: the system's random numbers */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#include <bcrypt.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "bcrypt.lib")

enum { HELLO = 0x01, HEARTBEAT = 0x02, JOIN_LAN = 0x40, LAN_SELF = 0x42, LAN_MEET = 0x43, LOBBY_SET = 0x44, LOBBY_LIST = 0x45, NAME_ASK = 0x46, LOBBY_DOOR = 0x47, FILES_SAY = 0x48, MATCH_REPORT = 0x49, HONOR_ASK = 0x4B, HELLO_ACK = 0x81, REFUSED = 0x8F, LAN_JOINED = 0x97, LAN_PEER = 0xA9, LAN_NOBODY = 0xAA, LOBBIES = 0xAB, NAME_SAYS = 0xAC, FILES_ASK = 0xAD, HONORS = 0xAE };
enum { E_NAME_TAKEN = 8, E_VERSION = 10, E_BANNED = 11, E_ELSEWHERE = 12 };
#define MS(n) ((uint64_t)(n) * 1000u)
#define S(n)  ((uint64_t)(n) * 1000000u)

static char s_name[256]; static uint16_t s_port = 36100;                         /* the server */
static SOCKET s_udp = INVALID_SOCKET, s_udp6 = INVALID_SOCKET; static uint16_t s_here;      /* both on this port */
static struct sockaddr_in s_via; static uint32_t s_bind;                          /* tests; 0 = not set */
static volatile LONG s_state = NP_VLAN_CONNECTING, s_have_ip /* the four bytes of our address, 0 = none yet */, s_up, s_over, s_started, s_told /* the program says who the host is */; static int s_off, s_doors = 1, s_six = 1;
static np_vlan_packet_fn volatile s_packet; static np_vlan_side_fn volatile s_side[7]; static np_vlan_files_fn volatile s_files_fn;
static HANDLE s_wake, s_ctl;                                                      /* for the network's thread, for the server's */
static volatile LONG s_ground, s_again, s_self;                                   /* for the server's: the PC's addresses changed; connect anew; there is something new for LAN_SELF */

/* under s_lock */
typedef struct { np_addr to; uint32_t at, len; } letter_t;
typedef struct { letter_t* d; uint8_t* b; char* say; uint32_t nd, cd, nb, cb, ns, cs; int wake, ctl; } box_t;
#define BOX(x, st, packets, bytes, words) st letter_t x##_d[packets]; st uint8_t x##_b[bytes]; st char x##_s[words]; box_t x = { x##_d, x##_b, x##_s, 0, packets, 0, bytes, 0, words, 0, 0 }
static SRWLOCK s_lock = SRWLOCK_INIT; static box_t* s_box;
static np_net s_np; static uint64_t s_sleep;                                     /* until when the network's thread sleeps */
static np_addr s_server, s_server6, s_seen6, s_door; static uint32_t s_user, s_token;
static uint64_t s_probe[2], s_heard[2]; static uint8_t s_quick[2];                 /* v4, v6: when the next probe goes out; the last answer; how many more come fast if no answer does */
static uint32_t s_word[2] = { ~0u, ~0u }; static uint64_t s_worded[2];           /* what came with the server's last answer (all ones: nothing yet), and when we last said something new at once */
static uint16_t s_ask[256]; static int s_nask;
enum { ROOM = 476 /* the library says 300 bytes at most about a room; what a title does with more is not known */, LISTED = 128 }; typedef struct { uint8_t b[ROOM]; uint32_t len; uint16_t from[2], to[2]; uint64_t at; } find_t;
static find_t s_search, s_room;                                                  /* the title's last search for rooms; what it says about its own */
static uint16_t s_there[2][LISTED]; static int s_nthere[2]; static uint64_t s_trust;   /* whose rooms were in the last whole list and in the one that is coming in; from when on a room that is not in a list is really gone (NP_NEVER: there was no list yet) */
static struct { char why[641]; ULONGLONG until; /* ms, 0: for good */ } s_ban;    /* while s_state is NP_VLAN_BANNED */
static struct { uint16_t in[32], out[64], turn[32]; int nin, nout, nturn, locked, line; } s_gate;      /* np_vlan_door, np_vlan_line */
static struct { uint8_t room[16], out[64][4]; int known, n, news; } s_kicked;      /* np_vlan_kick */
static struct { int is /* NP_NAME_... */; char own[17], ask[17], says[17]; int take, code /* -1: heard already */, says_take; struct { uint16_t ip; char name[17]; } of[256]; int nof; } s_names = { .code = -1 };
static struct { uint8_t number[16]; int asked; } s_files; static volatile LONG s_files_is;      /* np_vlan_files: what it answers | kinds << 8, both in one value: a thread of the lowest priority reads it, and must never wait for the lock or hold it */
static volatile LONG s_reports;                                                 /* the server wants to know what the games saw of each other */
static struct { char* text; uint32_t len; ULONGLONG at; } s_told_of[4]; static int s_ntold;      /* what it has not been told yet, the oldest first; under the lock */
static volatile LONG s_name_due, s_files_due, s_honor_due;                                    /* for the server's thread: there is something to say */
static struct { np_honor_t of[NP_HONORS_MOST]; int n; uint8_t off[16]; } s_honors; static volatile LONG s_honors_seq; static int s_honor_none;      /* np_vlan_honors; 0: none yet; this connection's server knows nothing of it (only its thread) */
static const char* volatile s_own_name;                                          /* np_own_name; never written again once it is here */
static volatile LONG s_want, s_lists;                                            /* the title looks for rooms: 1 not asked yet, 2 asked; how many whole lists it has been given */

static uint8_t* p16(uint8_t* p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; return p + 2; }
static uint8_t* p32(uint8_t* p, uint32_t v) { return p16(p16(p, v >> 16), v & 0xFFFFu); }
static uint32_t g16(const uint8_t* p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint32_t g32(const uint8_t* p) { return g16(p) << 16 | g16(p + 2); }
/* Microseconds, never backwards, from 100 s on. */
static uint64_t clock_us(void)
{
    static LARGE_INTEGER f; LARGE_INTEGER t; if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t); return S(100) + (uint64_t)(t.QuadPart / f.QuadPart) * 1000000u + (uint64_t)(t.QuadPart % f.QuadPart) * 1000000u / (uint64_t)f.QuadPart;
}
static uint32_t dice(void) { static uint64_t x; if (!x) x = (clock_us() * 0x9E3779B97F4A7C15ull ^ (uint64_t)GetCurrentProcessId() << 32) | 1; x ^= x << 13; x ^= x >> 7; x ^= x << 17; return (uint32_t)(x >> 24); }
static int is_private(const uint8_t* i) { return i[0] == 10 || i[0] == 127 || (i[0] == 192 && i[1] == 168) || (i[0] == 172 && (i[1] & 0xF0) == 16) || (i[0] == 169 && i[1] == 254); }
/* Logs get shown around: our own address out there only by halves, too. */
static const char* seen_text(const np_addr* a, char* t, size_t cap)
{
    const uint8_t* i = a->ip; if (a->fam == 6) snprintf(t, cap, "[%x:%x:*]:%u", g16(i), g16(i + 2), a->port);
    else if (s_np.talk || is_private(i)) snprintf(t, cap, "%u.%u.%u.%u:%u", i[0], i[1], i[2], i[3], a->port); else snprintf(t, cap, "%u.%u.*.*:%u", i[0], i[1], a->port);
    return t;
}

/* ---- the lock and what leaves after it ---------------------------------------------------------------------------------- */

static void datagram_out(const np_addr* to, const uint8_t* b, uint32_t len)
{
    if (s_via.sin_port) {      /* a test: the made-up network gets everything, with where it should go in front */
        uint8_t h[6]; DWORD n; if (to->fam != 4) return; memcpy(h, to->ip, 4); p16(h + 4, to->port);
        WSABUF v[2] = { { 6, (char*)h }, { len, (char*)b } }; WSASendTo(s_udp, v, 2, &n, 0, (const struct sockaddr*)&s_via, sizeof s_via, NULL, NULL); return; }
    if (to->fam == 6) { struct sockaddr_in6 a; memset(&a, 0, sizeof a); a.sin6_family = AF_INET6; memcpy(&a.sin6_addr, to->ip, 16); a.sin6_port = htons(to->port); if (s_udp6 != INVALID_SOCKET) sendto(s_udp6, (const char*)b, (int)len, 0, (const struct sockaddr*)&a, sizeof a); }
    else { struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; memcpy(&a.sin_addr, to->ip, 4); a.sin_port = htons(to->port); sendto(s_udp, (const char*)b, (int)len, 0, (const struct sockaddr*)&a, sizeof a); }
}
static void mail(box_t* x)
{
    for (uint32_t i = 0; i < x->nd; i++) datagram_out(&x->d[i].to, x->b + x->d[i].at, x->d[i].len);
    if (x->ns) fwrite(x->say, 1, x->ns, stderr);
    x->nd = x->nb = x->ns = 0;
}
static void net_out(void* u, const np_addr* to, const void* b, uint32_t len)
{
    (void)u; box_t* x = s_box; if (x->nd == x->cd || x->nb + len > x->cb) mail(x);      /* full (many knocks at once): they go now, lock or not */
    if (len > x->cb) return;
    x->d[x->nd].to = *to; x->d[x->nd].at = x->nb; x->d[x->nd++].len = len; memcpy(x->b + x->nb, b, len); x->nb += len;
}
static void net_say(void* u, const char* line)
{
    (void)u; box_t* x = s_box; const uint32_t n = (uint32_t)strlen(line) + 9; if (x->ns + n > x->cs) mail(x);
    if (n < x->cs) x->ns += (uint32_t)snprintf(x->say + x->ns, x->cs - x->ns, "[vlan] %s\n", line);
}
static void say(const char* f, ...) { char t[512]; va_list v; va_start(v, f); vsnprintf(t, sizeof t, f, v); va_end(v); net_say(NULL, t); }      /* with the lock */
static void at_once(uint64_t now) { for (int k = 0; k < 2; k++) if (now > s_heard[k] + S(1) && s_probe[k] > now + MS(250) && s_probe[k] != NP_NEVER) { s_quick[k] = 4; s_probe[k] = now; } }      /* the server must know where we are at this moment */
static void net_ask(void* u, uint16_t ip)
{
    (void)u; for (int i = 0; i < s_nask; i++) if (s_ask[i] == ip) return;
    if (s_nask < 256) s_ask[s_nask++] = ip;
    s_box->ctl = 1; at_once(s_np.now);
}
static void hold(box_t* x) { AcquireSRWLockExclusive(&s_lock); s_box = x; }
static uint64_t next_due(void)
{
    uint64_t d = s_np.due; if (!s_np.online) return d;
    for (int k = 0; k < 2; k++) if (s_probe[k] < d) d = s_probe[k];
    return d;
}
static void let_go(box_t* x)
{
    if (next_due() < s_sleep) { s_sleep = 0; x->wake = 1; }
    InterlockedExchange(&s_up, s_np.nup); s_box = NULL; ReleaseSRWLockExclusive(&s_lock); mail(x);
    if (x->wake) SetEvent(s_wake);
    if (x->ctl) SetEvent(s_ctl);
    x->wake = x->ctl = 0;
}

/* ---- rooms ---------------------------------------------------------------------------------------------------------------- */

/* How a title with Sony's SCE-RT library looks for rooms in its LAN, and is answered: C3 81 | how many bytes follow (these lengths: lowest byte first) | 0, 19 a search, 1A an answer | ...
 * An answer goes on: length | 01 80 A0 00, what the library says about the room [160], at 100 in it the host's IPv4 address | 02 80, length, what the title says about it. */
enum { SEARCH = 0x19, ANSWER = 0x1A, ITS_IP = 112 };
static int find(const uint8_t* b, uint32_t n) { return n > 8 && b[0] == 0xC3 && b[1] == 0x81 && !b[4] && (b[5] == SEARCH || b[5] == ANSWER) ? b[5] : 0; }
static int is_room(const uint8_t* b, uint32_t n)
{
    #define IS(at, v) (b[at] == ((v) & 255) && b[(at) + 1] == (v) >> 8)
    return n > 176 && n <= ROOM && find(b, n) == ANSWER && IS(2, n - 4) && IS(6, n - 6) && IS(8, 0x8001u) && IS(10, 160u) && IS(172, 0x8002u) && IS(174, n - 176);
    #undef IS
}
/* Our own title is asked for its room by somebody who does not exist (the server gives nobody this address), and its answer is what goes into the server's list. */
static const uint8_t ASKER[4] = { 10, 77, 255, 254 };
/* LOBBIES: each room is an answer to the title's last search, as if it came from the host himself. */
static void lobbies(const uint8_t* b, uint32_t len)
{
    find_t q; uint16_t ips[LISTED]; int k = 0; BOX(x, , 1, 64, 600); hold(&x); q = s_search; let_go(&x); const np_vlan_packet_fn to_title = s_packet; if (!len || !q.len || !to_title) return;
    for (uint32_t at = 1, n; at + 6 <= len && at + 6 + (n = g16(b + at + 4)) <= len; at += 6 + n) {
        uint8_t d[ROOM]; const uint8_t* ip = b + at; if (ip[0] != 10 || ip[1] != 77 || !is_room(ip + 6, n)) continue;
        memcpy(d, ip + 6, n); memcpy(d + ITS_IP, ip, 4); if (k < LISTED) ips[k++] = (uint16_t)g16(ip + 2); to_title(ip, q.to, q.from, d, n); }
    hold(&x); for (int i = 0; i < k && s_nthere[1] < LISTED; i++) s_there[1][s_nthere[1]++] = ips[i];
    if (b[0]) { memcpy(s_there[0], s_there[1], sizeof s_there[0]); s_nthere[0] = s_nthere[1]; s_nthere[1] = 0; if (s_trust == NP_NEVER) s_trust = 0; } let_go(&x);
    if (b[0]) { InterlockedCompareExchange(&s_want, 0, 2); InterlockedIncrement(&s_lists); }
}
uint32_t np_vlan_lists(void) { return (uint32_t)s_lists; }
int np_vlan_listed(const uint8_t ip[4])
{
    if (s_state != NP_VLAN_JOINED || !ip || ip[0] != 10 || ip[1] != 77) return -1;
    BOX(x, , 1, 64, 600); hold(&x); const uint16_t a = (uint16_t)g16(ip + 2); int r = s_trust == NP_NEVER ? -1 : 0; for (int i = 0; i < s_nthere[0] && !r; i++) r = s_there[0][i] == a; if (!r && clock_us() < s_trust) r = -1; let_go(&x); return r;
}

/* ---- the network's thread ------------------------------------------------------------------------------------------------- */

/* The server says how it sees us. */
static void seen(uint64_t now, const np_addr* a)
{
    char t[80]; const int k = a->fam == 6; np_addr* was = k ? &s_seen6 : &s_np.seen; const int dead = now > s_heard[0] + S(12) && now > s_heard[1] + S(12); s_quick[k] = 0; s_heard[k] = now; s_probe[k] = now + S(5);
    if (dead) np_net_shake(&s_np, now, 1);      /* nothing got through for a while, now it does: who was given up is tried again at once */
    if (!memcmp(was, a, sizeof *a)) return;
    const int moved = was->fam && memcmp(was->ip, a->ip, 16), again = was->fam != 0; *was = *a; InterlockedExchange(&s_self, 1); s_box->ctl = 1;
    say("the server sees us at %s%s", seen_text(a, t, sizeof t), !again ? "" : moved ? ": another address than before" : ": another port than before");
    if (!again) return;
    np_net_shake(&s_np, now, 1); if (moved && !k) InterlockedExchange(&s_again, 1);      /* the old connection to the server hangs on the old address */
}
/* Anybody can write our address onto a datagram, so the server sends a word there: that we are there counts only when it hears it from us. When it is a new one, at once. (An older server sends none, and none is asked for with 0.) */
static void word(uint64_t now, int k, uint32_t w)
{
    if (w == s_word[k]) return;
    s_word[k] = w; if (now > s_worded[k] + S(1)) { s_worded[k] = s_probe[k] = now; s_quick[k] = 3; }
}
static void probe(uint64_t now, int k)
{
    const np_addr* to = k ? &s_server6 : &s_server; uint8_t b[17] = "PSNR\x01"; if (!to->fam || (k && s_udp6 == INVALID_SOCKET)) { s_probe[k] = NP_NEVER; return; }
    p32(p32(p32(b + 5, s_user), s_token), s_word[k]); net_out(NULL, to, b, sizeof b);
    if (s_quick[k]) { s_quick[k]--; s_probe[k] = now + MS(250); } else { s_quick[k] = 2; s_probe[k] = now + S(5); }
}
/* Which handler a packet of the program's own goes to. */
static int side_of(uint8_t letter) { return letter == NP_VLAN_VOICE ? 1 : letter == NP_VLAN_DOOR ? 2 : letter == NP_VLAN_JOIN ? 3 : letter == NP_VLAN_WATCH ? 4 : letter == NP_VLAN_REPORT ? 5 : letter == NP_VLAN_CAGE ? 6 : 0; }
/* Does our title not hear him (np_vlan_door, np_vlan_line)? 0: it does; 1 he was thrown out, 2 he was not let in, 3 it is not his turn. With the lock. */
static int among(const uint16_t* l, int n, uint16_t a) { for (int i = 0; i < n; i++) if (l[i] == a) return 1; return 0; }
static int door_shut(uint16_t a) { return among(s_gate.out, s_gate.nout, a) ? 1 : s_gate.locked && !among(s_gate.in, s_gate.nin, a) ? 2 : s_gate.line && !among(s_gate.turn, s_gate.nturn, a) ? 3 : 0; }
static void datagram_in(box_t* x, const np_addr* from, uint8_t* b, uint32_t len)
{
    const np_vlan_packet_fn to_title = s_packet; if (len < 11) return;
    if (b[0] == 0xCA) {
        np_got g; hold(x); const int his = np_net_packet(&s_np, clock_us(), from, b, len, &g), shut = his == 1 && door_shut(g.from); let_go(x); if (!his || shut) return;
        const uint8_t ip[4] = { 10, 77, (uint8_t)(g.from >> 8), (uint8_t)g.from }; const np_vlan_side_fn side = s_side[g.len ? side_of(*(const uint8_t*)g.data) : 0];
        if (his == 2) { if (side) side(ip, g.data, g.len); } else if (to_title && !find(g.data, g.len)) to_title(ip, g.port, g.port + 2, g.data, g.len);
        return; }
    if (memcmp(b, "PSNR", 4)) return;
    hold(x); const int server = !memcmp(from, &s_server, sizeof *from) || (from->fam == 6 && !memcmp(from, &s_server6, sizeof *from));
    const uint32_t l = from->fam == 6 ? 16 : 4;
    /* Whoever knows where we are can write the server's address onto a datagram, but not our token into it. (An older server says neither word nor token; one that has said a word is none.) */
    if (server && b[4] == 0x81 && (len == 7 + l ? s_word[from->fam == 6] == ~0u : len == 15 + l && g32(b + 11 + l) == s_token)) { np_addr a; memset(&a, 0, sizeof a); a.fam = from->fam; memcpy(a.ip, b + 5, l); a.port = (uint16_t)g16(b + 5 + l); const uint64_t now = clock_us(); seen(now, &a); if (len > 7 + l) word(now, from->fam == 6, g32(b + 7 + l)); }
    let_go(x);
}
/* One datagram; 0 = there is none. */
static int take(box_t* x, SOCKET s)
{
    static uint8_t b[65536 + 6]; struct sockaddr_storage a; int l = sizeof a; np_addr f; memset(&f, 0, sizeof f);
    const int n = recvfrom(s, (char*)b, 65536, 0, (struct sockaddr*)&a, &l); if (n < 0) return WSAGetLastError() != WSAEWOULDBLOCK;       /* one that is too long, a rejected one: the next */
    if (a.ss_family == AF_INET6) { const struct sockaddr_in6* p = (const struct sockaddr_in6*)&a; f.fam = 6; memcpy(f.ip, &p->sin6_addr, 16); f.port = ntohs(p->sin6_port); }
    else { const struct sockaddr_in* p = (const struct sockaddr_in*)&a; f.fam = 4; memcpy(f.ip, &p->sin_addr, 4); f.port = ntohs(p->sin_port); }
    if (!s_via.sin_port) { datagram_in(x, &f, b, (uint32_t)n); return 1; }
    if (n < 6 || memcmp(f.ip, &s_via.sin_addr, 4) || f.port != ntohs(s_via.sin_port)) return 1;
    memcpy(f.ip, b, 4); f.port = (uint16_t)g16(b + 4); datagram_in(x, &f, b + 6, (uint32_t)n - 6); return 1;
}
static DWORD WINAPI net(LPVOID unused)
{
    (void)unused; BOX(x, static, 256, 1 << 17, 8192); SOCKET s[2] = { s_udp, s_udp6 }; const HANDLE in = CreateEventW(NULL, FALSE, FALSE, NULL);
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, 2 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION */, TIMER_ALL_ACCESS); if (!timer) timer = CreateWaitableTimerW(NULL, FALSE, NULL);
    for (int k = 0; k < 2; k++) if (s[k] != INVALID_SOCKET) WSAEventSelect(s[k], in, FD_READ);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);      /* a packet of the match, a few microseconds of work */
    THREAD_POWER_THROTTLING_STATE full = { THREAD_POWER_THROTTLING_CURRENT_VERSION, THREAD_POWER_THROTTLING_EXECUTION_SPEED, 0 }; SetThreadInformation(GetCurrentThread(), ThreadPowerThrottling, &full, sizeof full);
    for (ULONGLONG was = GetTickCount64();;) {
        for (int k = 0; k < 2; k++) for (int i = 0; s[k] != INVALID_SOCKET && i < 128 && take(&x, s[k]); i++) {}      /* the rest after a look at the clock; Windows signals again */
        hold(&x); const uint64_t now = clock_us(); const ULONGLONG t = GetTickCount64();
        if (t - was > 10000) { say("the PC slept for %u s", (unsigned)((t - was) / 1000)); np_net_shake(&s_np, now, 1); for (int k = 0; k < 2; k++) { s_probe[k] = now; s_quick[k] = 20; } InterlockedExchange(&s_again, 1); x.ctl = 1; }
        was = t;
        if (s_np.online) for (int k = 0; k < 2; k++) if (s_probe[k] <= now) probe(now, k);
        if (s_np.due <= now) np_net_tick(&s_np, now);
        uint64_t due = next_due(); if (due > now + S(5)) due = now + S(5);      /* never longer: so it shows when the PC slept */
        s_sleep = due; let_go(&x);
        const uint64_t at = clock_us(); LARGE_INTEGER d; d.QuadPart = due > at ? -(LONGLONG)((due - at) * 10) : 0; SetWaitableTimer(timer, &d, 0, NULL, NULL, FALSE);
        const HANDLE h[3] = { in, timer, s_wake }; WaitForMultipleObjects(3, h, FALSE, INFINITE);
    }
}

/* ---- the server's thread --------------------------------------------------------------------------------------------------- */

/* The addresses this PC has in its own networks, those of networks with a router first. */
static int own_addresses(uint8_t a[][4], int cap)
{
    int n = 0; ULONG l = 32768; IP_ADAPTER_ADDRESSES* p = NULL; ULONG e = ERROR_BUFFER_OVERFLOW;
    for (int i = 0; i < 4 && e == ERROR_BUFFER_OVERFLOW; i++) { free(p); if (!(p = (IP_ADAPTER_ADDRESSES*)malloc(l))) return 0; e = GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER | GAA_FLAG_INCLUDE_GATEWAYS, NULL, p, &l); }
    if (e == NO_ERROR) for (int gate = 1; gate >= 0; gate--) for (const IP_ADAPTER_ADDRESSES* i = p; i; i = i->Next) {
        if (i->OperStatus != IfOperStatusUp || i->IfType == IF_TYPE_SOFTWARE_LOOPBACK || (i->FirstGatewayAddress != NULL) != gate) continue;
        for (const IP_ADAPTER_UNICAST_ADDRESS* u = i->FirstUnicastAddress; u && n < cap; u = u->Next) { const uint8_t* ip = (const uint8_t*)&((const struct sockaddr_in*)u->Address.lpSockaddr)->sin_addr; if (u->Address.lpSockaddr->sa_family == AF_INET && is_private(ip)) memcpy(a[n++], ip, 4); } }
    free(p); return n;
}
static void WINAPI ground(PVOID c, PMIB_UNICASTIPADDRESS_ROW r, MIB_NOTIFICATION_TYPE t) { (void)c; (void)r; (void)t; InterlockedExchange(&s_ground, 1); SetEvent(s_ctl); }
/* The router has opened a door. */
static void door(const uint8_t ip[4], uint16_t port)
{
    BOX(x, , 4, 4096, 2048); hold(&x); const np_addr was = s_door; const int unknown = !ip[0], no_use = !unknown && !s_via.sin_port && (is_private(ip) || (ip[0] == 100 && (ip[1] & 0xC0) == 64));
    memset(&s_door, 0, sizeof s_door);
    if (no_use) say("the router opened port %u, but it is behind another router (%u.%u.x.x): that does not lead out", port, ip[0], ip[1]);
    else { s_door.fam = 4; memcpy(s_door.ip, ip, 4); s_door.port = port; say("the router has a door for us: port %u", port); }
    InterlockedExchange(&s_self, 1); x.ctl = 1; if (s_door.fam && memcmp(&was, &s_door, sizeof was)) np_net_shake(&s_np, clock_us(), 1);      /* whom we could not reach comes in there: meet again (LAN_SELF goes first) */
    let_go(&x);
}
/* The body of LAN_SELF. */
static uint32_t about_us(uint8_t* b, const struct sockaddr_in* line)
{
    uint8_t a[6][4]; int n = own_addresses(a, 6); uint8_t* p = b + 1; b[0] = 0;
    if (line->sin_family == AF_INET && ((const uint8_t*)&line->sin_addr)[0] == 127) { if (n == 6) n--; memcpy(a[n++], &line->sin_addr, 4); }      /* players and server on one PC */
    BOX(x, , 1, 64, 600); hold(&x);
    if (s_door.fam && (s_door.ip[0] || s_np.seen.fam)) { *p = 1; memcpy(p + 1, s_door.ip[0] ? s_door.ip : s_np.seen.ip, 4); p = p16(p + 5, s_door.port); b[0]++; }
    if (s_seen6.fam) { *p = 2; memcpy(p + 1, s_seen6.ip, 16); p = p16(p + 17, s_seen6.port); b[0]++; }
    let_go(&x);
    for (int i = 0; i < n; i++) { *p = 0; memcpy(p + 1, a[i], 4); p = p16(p + 5, s_here); b[0]++; }
    return (uint32_t)(p - b);
}
/* ---- names, and what the program's files are: said between LAN_JOINED and the end of the connection ---- */

/* A name in 16 bytes; 0: it is none (the rule for names: fit() below). */
static int name_in(char to[17], const uint8_t* b)
{
    int n = 0; for (; n < 16 && b[n]; n++) { const int c = b[n]; if (!((c | 32) >= 'a' && (c | 32) <= 'z') && !(c >= '0' && c <= '9') && c != '-' && c != '_') break; to[n] = (char)c; }
    const int ok = n && (n == 16 || !b[n]); if (!ok) n = 0;
    memset(to + n, 0, (size_t)(17 - n)); return ok;
}
/* What he is called from now on; "": nothing the server knows. Whoever has asked np_own_name before keeps a good text. With the lock. */
static void named(int is, const char* name)
{
    static char kept[8][17]; static int k; s_names.is = is; if (is != NP_NAME_HAS) { memset(s_names.own, 0, sizeof s_names.own); s_own_name = NULL; return; }
    if (s_own_name && !strcmp(s_own_name, name)) return;
    memcpy(s_names.own, name, 17); k = (k + 1) & 7; memcpy(kept[k], name, 17); s_own_name = kept[k];
}
/* Behind HELLO_ACK's 13 bytes. A server without names says nothing there. */
static void names_are(const uint8_t* b, uint32_t n)
{
    char name[17]; InterlockedExchange(&s_reports, n >= 31 && b[30] == 1); BOX(x, , 1, 64, 600); hold(&x); const int is = n < 30 ? 0 : b[13];
    if (is == 1 && name_in(name, b + 14)) named(NP_NAME_HAS, name); else named(is == 2 ? NP_NAME_NEEDED : NP_NAME_OFF, "");
    let_go(&x);
}
static void name_says(const uint8_t* b, uint32_t len)
{
    char name[17]; if (len < 18) return;
    const int ok = name_in(name, b + 2); BOX(x, , 1, 64, 600); hold(&x); s_names.code = b[0]; s_names.says_take = b[1]; memcpy(s_names.says, name, 17);
    if (ok && (b[0] == 1 || b[0] == 8)) named(NP_NAME_HAS, name);
    let_go(&x);
}
/* The name of somebody we are brought together with. With the lock. */
static void name_of(uint16_t ip, const uint8_t* b)
{
    char name[17]; if (!name_in(name, b)) return;
    int i = 0; while (i < s_names.nof && s_names.of[i].ip != ip) i++;
    if (i == s_names.nof) { if (i == 256) { memmove(s_names.of, s_names.of + 1, sizeof s_names.of - sizeof s_names.of[0]); i = 255; } else s_names.nof++; }      /* the oldest one goes */
    s_names.of[i].ip = ip; memcpy(s_names.of[i].name, name, 17);
}
static void files_ask(const uint8_t* b, uint32_t len)
{
    if (b[0] == 3 && len < 4) return;
    BOX(x, , 1, 64, 600); hold(&x);
    if (b[0] == 1 && len >= 17) { memcpy(s_files.number, b + 1, 16); if (!s_files.asked) InterlockedExchange(&s_files_is, 3); s_files.asked = 1; InterlockedExchange(&s_files_due, 1); x.ctl = 1; }
    if (b[0] == 2) InterlockedExchange(&s_files_is, 0);
    if (b[0] == 3) InterlockedExchange(&s_files_is, (LONG)(g16(b + 1) << 8 | (b[3] == 2 ? 2u : 1u)));
    let_go(&x);
    if (b[0] == 3) fprintf(stderr, "[vlan] the server does not let us play with others: our files are %s (kinds %02X)\n", b[3] == 2 ? "not checked" : "changed", (unsigned)g16(b + 1));
}

/* Who has an aura and a name in colors. What is not ours to read (another form, a length that does not fit) changes nothing; a name that is none goes alone. */
static void honors_are(const np_honor_t* of, int n)
{
    BOX(x, , 1, 64, 600); hold(&x);
    const int news = !s_honors_seq || n != s_honors.n || memcmp(of, s_honors.of, (size_t)n * sizeof *of); if (news) { memcpy(s_honors.of, of, (size_t)n * sizeof *of); s_honors.n = n; InterlockedIncrement(&s_honors_seq); }
    let_go(&x);
    if (news) fprintf(stderr, "[vlan] honors: %d\n", n);
}
static void honors(const uint8_t* b, uint32_t len)
{
    np_honor_t of[NP_HONORS_MOST]; int k = 0; memset(of, 0, sizeof of);
    if (len < 7 || b[0] != 1 || b[5] > NP_HONORS_MOST || b[6] < 44 || len < 7u + (uint32_t)b[5] * b[6]) return;
    for (int i = 0; i < b[5]; i++) {
        const uint8_t* e = b + 7 + i * b[6]; np_honor_t* h = of + k; if (!name_in(h->name, e) || !h->name[2]) { memset(h->name, 0, sizeof h->name); continue; }
        h->aura = e[16]; h->effect = e[17] > 12 ? 1 : e[17]; h->speed = !e[18] || e[18] > 5 ? 3 : e[18]; memcpy(h->rgb, e + 19, 9); memcpy(h->off, e + 28, 16); k++; }
    honors_are(of, k);
}

/* What the server says unasked, and its list. */
static void pushed(uint8_t type, const uint8_t* b, uint32_t len)
{
    if (type == LOBBIES && !s_over) { lobbies(b, len); return; }
    if (type == NAME_SAYS || type == FILES_ASK) { if (s_over || !len) return; if (type == NAME_SAYS) name_says(b, len); else files_ask(b, len); return; }      /* these begin with no address */
    if (type == HONORS) { if (!s_over) honors(b, len); return; }
    if (type == REFUSED && len >= 4 && g32(b) == HONOR_ASK) { if (!s_honor_none) fprintf(stderr, "[vlan] this server knows no honors\n"); s_honor_none = 1; if (s_honors_seq) honors_are(s_honors.of, 0); return; }
    if (len < 4 || b[0] != 10 || b[1] != 77 || s_over) return;
    const uint16_t ip = (uint16_t)g16(b + 2); BOX(x, , 4, 9000, 2048);
    if (type == LAN_NOBODY) { hold(&x); np_net_nobody(&s_np, clock_us(), ip); let_go(&x); }
    if (type != LAN_PEER || len < 22) return;
    np_cand c[12]; int n = 0; memset(c, 0, sizeof c); const uint8_t* p = b + 22, * end = b + len;
    int whole = 1; for (int i = b[21]; i; i--) {
        const int six = p < end && *p == 2, l = six ? 16 : 4; if (end - p < 3 + l) { whole = 0; break; }
        if (n < 12 && *p <= NP_SEEN && (!six || s_udp6 != INVALID_SOCKET)) { c[n].kind = *p; c[n].a.fam = six ? 6 : 4; memcpy(c[n].a.ip, p + 1, (size_t)l); c[n++].a.port = (uint16_t)g16(p + 1 + l); }
        p += 3 + l; }
    hold(&x); np_net_meet(&s_np, clock_us(), ip, b + 4, b[20] != 0, c, n); if (whole && end - p == 16) name_of(ip, p); let_go(&x); SecureZeroMemory((void*)(uintptr_t)(b + 4), 16);
}

static int all_out(SOCKET s, const uint8_t* b, int n) { while (n > 0) { const int k = send(s, (const char*)b, n, 0); if (k <= 0) return 0; b += k; n -= k; } return 1; }
static int all_in(SOCKET s, uint8_t* b, int n) { while (n > 0) { const int k = recv(s, (char*)b, n, 0); if (!k) WSASetLastError(0); if (k <= 0) return 0; b += k; n -= k; } return 1; }
/* A question and its answer, while the connection is new: the type (0 = it is gone or silent, WSAGetLastError() says which, 0 = closed), the body behind the request number. */
static uint8_t call(SOCKET s, uint8_t type, const uint8_t* body, uint32_t len, uint8_t* b, uint32_t cap, uint32_t* n)
{
    uint8_t f[512]; if (len > sizeof f - 7) return 0;
    f[0] = type; p32(p16(f + 1, len + 4), type); memcpy(f + 7, body, len);
    if (!all_out(s, f, (int)len + 7) || !all_in(s, f, 3)) return 0;
    *n = g16(f + 1); if (*n < 4 || *n > cap || !all_in(s, b, (int)*n)) return 0;
    *n -= 4; memmove(b, b + 4, *n); return f[0];
}
static int s_err;      /* why not */
static SOCKET to_server(const np_addr* to)
{
    struct sockaddr_storage a; memset(&a, 0, sizeof a); int l; const SOCKET s = socket(to->fam == 6 ? AF_INET6 : AF_INET, SOCK_STREAM, 0); if (s == INVALID_SOCKET) { s_err = WSAGetLastError(); return s; }
    if (to->fam == 6) { struct sockaddr_in6* p = (struct sockaddr_in6*)&a; p->sin6_family = AF_INET6; memcpy(&p->sin6_addr, to->ip, 16); p->sin6_port = htons(to->port); l = sizeof *p; }
    else { struct sockaddr_in* p = (struct sockaddr_in*)&a, m; if (s_bind) { memset(&m, 0, sizeof m); m.sin_family = AF_INET; m.sin_addr.s_addr = s_bind; bind(s, (struct sockaddr*)&m, sizeof m); } p->sin_family = AF_INET; memcpy(&p->sin_addr, to->ip, 4); p->sin_port = htons(to->port); l = sizeof *p; }
    u_long nb = 1; ioctlsocket(s, FIONBIO, &nb); connect(s, (struct sockaddr*)&a, l);
    WSAPOLLFD p = { s, POLLOUT, 0 }; int e = 0, el = sizeof e, al = sizeof a; const int k = WSAPoll(&p, 1, 5000);
    if (k <= 0) e = k ? WSAGetLastError() : WSAETIMEDOUT; else if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&e, &el) || (!e && getpeername(s, (struct sockaddr*)&a, &al))) e = WSAGetLastError();
    if (e) { s_err = e; closesocket(s); return INVALID_SOCKET; }
    nb = 0; ioctlsocket(s, FIONBIO, &nb); BOOL on = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&on, sizeof on);
    DWORD ms = 10000; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&ms, sizeof ms); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&ms, sizeof ms);
    DWORD give_up = 12; setsockopt(s, IPPROTO_TCP, TCP_MAXRT, (const char*)&give_up, sizeof give_up);      /* seconds without an acknowledgement: a dead line shows with the next heartbeat */
    return s;
}
/* What goes to the server later on; a full buffer is a dead line. */
typedef struct { SOCKET s; uint32_t in, out; uint8_t i[4096], o[20480]; } line_t;      /* o: a report of 8 KB, and still room for all the rest while it goes out */
static int put_as(line_t* l, uint8_t type, uint32_t request, const uint8_t* body, uint32_t len)
{
    if (l->out + len + 7 > sizeof l->o) return 0;
    uint8_t* p = l->o + l->out; p[0] = type; p32(p16(p + 1, len + 4), request); memcpy(p + 7, body, len); l->out += len + 7; return 1;
}
static int put(line_t* l, uint8_t type, const uint8_t* body, uint32_t len) { return put_as(l, type, 0, body, len); }
static int push(line_t* l)
{
    while (l->out) { const int k = send(l->s, (const char*)l->o, (int)l->out, 0); if (k < 0) return WSAGetLastError() == WSAEWOULDBLOCK; memmove(l->o, l->o + k, l->out -= (uint32_t)k); }
    return 1;
}
static int pull(line_t* l)
{
    for (;;) {
        const int k = recv(l->s, (char*)l->i + l->in, (int)(sizeof l->i - l->in), 0); if (k < 0) return WSAGetLastError() == WSAEWOULDBLOCK;
        if (!k) { WSASetLastError(0); return 0; }
        l->in += (uint32_t)k; uint32_t at = 0;
        for (uint32_t n; l->in - at >= 3 && l->in - at >= 3 + (n = g16(l->i + at + 1)); at += 3 + n) pushed(l->i[at], l->i + at + 3, n);
        memmove(l->i, l->i + at, l->in -= at); if (l->in == sizeof l->i) { WSASetLastError(WSAEMSGSIZE); return 0; } }
}

/* Our room and the others'. Everything here at most so often: our title is asked once a second, what it says goes on at once if there was no room before, else after 2 s if it is
 * something new, and every 5 s in any case; the list once a second. While its match loads the title does not answer: what it said last counts for 90 s. A program that never says who
 * the host is: its title is asked all the same, like everybody in a LAN (who has no room is silent), and its word counts for 4 s. Returns when to come again, 0 = the line takes nothing. */
typedef struct { find_t told; ULONGLONG asked, said, listed; } rooms_t;
static ULONGLONG rooms(line_t* l, rooms_t* r, ULONGLONG tick)
{
    find_t q, own; const np_vlan_packet_fn to_title = s_packet; BOX(x, , 1, 64, 600); hold(&x);
    const int told = s_told, host = !told || (s_np.host && s_np.host == s_np.me); if (!host || clock_us() - s_room.at > S(told ? 90 : 4)) s_room.len = 0;
    uint8_t d[17 + 64 * 4]; const uint32_t dn = s_kicked.known ? 17u + 4u * (uint32_t)s_kicked.n : 0; const int one_more = s_kicked.news; memcpy(d, s_kicked.room, 16); d[16] = (uint8_t)s_kicked.n; memcpy(d + 17, s_kicked.out, sizeof s_kicked.out); s_kicked.news = 0;
    q = s_search; own = s_room; let_go(&x); ULONGLONG next = tick + 5000; int says = 0;
    #define AGAIN(t) do { if ((t) < next) next = (t); } while (0)
    if (host && q.len && to_title) { if (tick >= r->asked + 1000) { r->asked = tick; to_title(ASKER, q.from, q.to, q.b, q.len); } AGAIN(r->asked + 1000); }
    const int news = own.len != r->told.len || memcmp(own.b, r->told.b, own.len);
    if ((news && (!own.len || !r->told.len || tick >= r->said + 2000)) || (own.len && tick >= r->said + 5000)) { if (!put(l, LOBBY_SET, own.b, own.len)) return 0; r->told = own; r->said = tick; says = 1; }
    else if (news) AGAIN(r->said + 2000);
    if (dn && r->told.len && (says || one_more) && !put(l, LOBBY_DOOR, d, dn)) return 0;
    if (own.len) AGAIN(r->said + 5000);
    if (s_want == 1 && tick < r->listed + 1000) AGAIN(r->listed + 1000);
    else if (InterlockedCompareExchange(&s_want, 2, 1) == 1) { r->listed = tick; if (!put(l, LOBBY_LIST, own.b, 0)) return 0; }
    #undef AGAIN
    return next;
}

/* Where the server is. Without an answer from the name service: where it was. */
static int look_up(void)
{
    struct addrinfo hint, * r = NULL; np_addr a[2]; memset(a, 0, sizeof a); memset(&hint, 0, sizeof hint); hint.ai_family = AF_UNSPEC; hint.ai_socktype = SOCK_STREAM;
    if (!getaddrinfo(s_name, NULL, &hint, &r)) {
        for (const struct addrinfo* i = r; i; i = i->ai_next) {
            if (i->ai_family == AF_INET && !a[0].fam) { a[0].fam = 4; memcpy(a[0].ip, &((const struct sockaddr_in*)i->ai_addr)->sin_addr, 4); a[0].port = s_port; }
            if (i->ai_family == AF_INET6 && !a[1].fam && s_udp6 != INVALID_SOCKET) { a[1].fam = 6; memcpy(a[1].ip, &((const struct sockaddr_in6*)i->ai_addr)->sin6_addr, 16); a[1].port = s_port; } }
        freeaddrinfo(r); BOX(x, , 1, 64, 600); hold(&x); if (a[0].fam || a[1].fam) { s_server = a[0]; s_server6 = a[1]; } let_go(&x); }
    return s_server.fam || s_server6.fam;
}
enum { WAIT = 0, BROKE = 1, UPDATE = -1, NAME = -2, BANNED = -3, ELSEWHERE = -4 };
/* No server: said once for each reason, not with every try. */
static const char* s_why;
static int no_server(const char* why, int e)
{
    if (why != s_why) { fprintf(stderr, "[vlan] no server at %s:%u: %s%s%.0d. Trying again until there is one\n", s_name, s_port, why, e ? ", error " : "", e); s_why = why; }
    InterlockedExchange(&s_state, NP_VLAN_NO_SERVER); return WAIT;
}
/* As much of a foreign text as there is room for, on one line and with no letter cut in two. */
static void text_of(char* to, uint32_t size, const uint8_t* b, uint32_t len)
{
    uint32_t n = 0; while (n < len && n + 1 < size && b[n]) n++;
    if (n < len && b[n]) while (n && (b[n] & 0xC0) == 0x80) n--;
    for (uint32_t i = 0; i < n; i++) to[i] = b[i] < 32 || b[i] == 127 ? ' ' : (char)b[i];
    to[n] = 0;
}
/* The server keeps him out: seconds yet u32 (0: for good) | why: length u16, text. */
static int banned(const uint8_t* b, uint32_t n)
{
    const uint32_t left = n >= 4 ? g32(b) : 0; uint32_t l = n >= 6 ? g16(b + 4) : 0; if (n < 6) n = 6;
    if (l > n - 6) l = n - 6;
    BOX(x, , 1, 64, 600); hold(&x); text_of(s_ban.why, sizeof s_ban.why, b + 6, l); s_ban.until = left ? GetTickCount64() + (ULONGLONG)left * 1000 : 0; let_go(&x);
    if (InterlockedExchange(&s_state, NP_VLAN_BANNED) != NP_VLAN_BANNED) { if (left) fprintf(stderr, "[vlan] the server keeps this player out for %u s yet\n", left); else fprintf(stderr, "[vlan] the server keeps this player out for good\n"); }
    if (s_honors_seq) honors_are(s_honors.of, 0);
    s_why = NULL; return BANNED;
}
static uint8_t s_pc[4][16], s_pc_kind[4]; static int s_npc;      /* what names this PC: only this thread and the server know it (np_pcid.h) */
/* Another PC plays under his name. */
static int elsewhere(const uint8_t* b, uint32_t n)
{
    char name[17] = ""; if (n >= 16 && name_in(name, b)) { BOX(x, , 1, 64, 600); hold(&x); named(NP_NAME_HAS, name); let_go(&x); }
    if (InterlockedExchange(&s_state, NP_VLAN_ELSEWHERE) != NP_VLAN_ELSEWHERE) fprintf(stderr, "[vlan] this player's name is playing on another PC\n");
    s_why = NULL; return ELSEWHERE;
}
/* Is it free, or: it shall be mine. 0: the line takes nothing any more. */
static int name_ask(line_t* l)
{
    uint8_t b[17]; BOX(x, , 1, 64, 600); hold(&x); b[0] = (uint8_t)s_names.take; memcpy(b + 1, s_names.ask, 16); let_go(&x); return put(l, NAME_ASK, b, sizeof b);
}
/* Who has an aura and a name in colors? The request's number is the word's own, so that the "no" of a server without any is known for what it is. */
static int honor_ask(line_t* l)
{
    uint8_t b[17]; if (s_honor_none) return 1;
    BOX(x, , 1, 64, 600); hold(&x); b[0] = 1; memcpy(b + 1, s_honors.off, 16); let_go(&x); return put_as(l, HONOR_ASK, HONOR_ASK, b, sizeof b);
}
/* What our files are, with a proof that this answer belongs to this question and this connection. */
static int files_say(line_t* l, uint32_t user, uint32_t token)
{
    static const char HEAD[] = "CALYPSO FILES 1"; enum { H = sizeof HEAD - 1, SAY = sizeof(np_files_t) }; _Static_assert(SAY == 168, "states and sums, without gaps");
    const np_vlan_files_fn fn = s_files_fn; uint8_t p[H + 24 + SAY], b[1 + SAY + 32]; np_files_t f; memset(&f, 0, sizeof f);
    BOX(x, , 1, 64, 600); hold(&x); const int asked = s_files.asked; memcpy(p + H, s_files.number, 16); let_go(&x); if (!fn || !asked) return 1;
    fn(&f); memcpy(p, HEAD, H); p32(p32(p + H + 16, user), token); memcpy(p + H + 24, &f, SAY); b[0] = 1; memcpy(b + 1, &f, SAY);
    BCRYPT_ALG_HANDLE sha = NULL; if (BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA256_ALGORITHM, NULL, 0) < 0) return 1;
    const int ok = BCryptHash(sha, NULL, 0, p, sizeof p, b + 1 + SAY, 32) >= 0; BCryptCloseAlgorithmProvider(sha, 0); return !ok || put(l, FILES_SAY, b, sizeof b);
}
/* The report of a match whose time has come. Back: when to look again, 0: there is none; ~0: the line takes nothing any more. */
static ULONGLONG report(line_t* l, ULONGLONG tick)
{
    char* text = NULL; uint32_t len = 0; ULONGLONG next = 0; BOX(x, , 1, 64, 600); hold(&x);
    if (s_ntold && s_told_of[0].at <= tick && !l->out) { text = s_told_of[0].text; len = s_told_of[0].len; s_ntold--; memmove(s_told_of, s_told_of + 1, (size_t)s_ntold * sizeof *s_told_of); }
    if (s_ntold) next = s_told_of[0].at > tick ? s_told_of[0].at : tick + 500;
    let_go(&x); if (!text) return next;
    const int ok = !s_reports || put(l, MATCH_REPORT, (const uint8_t*)text, len); free(text); return ok ? next : ~0ull;
}
/* One time on the server, until the connection breaks. */
static int stay(const char* name)
{
    uint8_t b[1100]; uint32_t n; const char* v = psnr_client_version(); size_t vl = v ? strlen(v) : 0; if (vl > 200) vl = 200;
    static ULONGLONG lost; static uint32_t old_user, old_token; BOX(x, , 4, 4096, 2048);
    if (!look_up()) return no_server("the name is not found (no internet?)", 0);
    InterlockedExchange(&s_again, 0); SOCKET s = s_server.fam ? to_server(&s_server) : INVALID_SOCKET; if (s == INVALID_SOCKET && s_server6.fam) s = to_server(&s_server6);
    if (s == INVALID_SOCKET) return no_server(s_err == WSAECONNREFUSED ? "nobody listens there" : s_err == WSAETIMEDOUT ? "no answer" : "no connection", s_err);
    /* title [12] | name [16] | port | version | the PC: how many u8, each [16] | 2 | the kind of each u8 */
    memset(b, 0, 28); { const char* t = getenv("PS3_TITLE_ID"); if (!t || !*t) t = "PS3RECOMP"; memcpy(b, t, strnlen(t, 12)); } memcpy(b + 12, name, strnlen(name, 16));
    p16(p16(b + 28, 0), (uint32_t)vl); if (vl) memcpy(b + 32, v, vl);
    b[32 + vl] = (uint8_t)s_npc; memcpy(b + 33 + vl, s_pc, (size_t)s_npc * 16); { uint8_t* k = b + 33 + vl + 16 * s_npc; k[0] = 2; memcpy(k + 1, s_pc_kind, (size_t)s_npc); }
    uint8_t t = call(s, HELLO, b, 34 + (uint32_t)vl + 17 * (uint32_t)s_npc, b, sizeof b, &n);
    if (t == REFUSED && n >= 4) {
        const uint32_t why = g32(b), l = n >= 6 ? g16(b + 4) : 0; closesocket(s);
        if (why == E_VERSION || why == E_NAME_TAKEN) fprintf(stderr, "[vlan] the server refused us: %s (%u)%s%.*s\n", why == E_VERSION ? "another version" : "the name is taken", why, l && l + 6 <= n ? ", it wants " : "", l && l + 6 <= n && l < 64 ? (int)l : 0, b + 6);
        if (why == E_VERSION) { InterlockedExchange(&s_state, NP_VLAN_WRONG_VERSION); return UPDATE; }
        if (why == E_NAME_TAKEN) return NAME;
        if (why == E_BANNED) return banned(b + 4, n - 4);
        if (why == E_ELSEWHERE) return elsewhere(b + 4, n - 4);
        return no_server("it refused us", (int)why); }
    if (t != HELLO_ACK || n < 12) {
        const int e = t ? 0 : WSAGetLastError(); closesocket(s);
        return no_server(t ? "somebody is there, but does not answer as our server does" : e == WSAETIMEDOUT ? "it takes the connection and then says nothing" : e ? "the connection broke before it answered" : "it closes the connection without a word", e == WSAETIMEDOUT ? 0 : e); }
    const uint32_t user = g32(b), token = g32(b + 8); names_are(b, n);
    const LONG was = s_have_ip; memcpy(b, &was, 4); p32(p32(b + 4, old_user), old_token);
    if (call(s, JOIN_LAN, b, old_user ? 12 : 4, b, sizeof b, &n) != LAN_JOINED || n < 4) { closesocket(s); return no_server("it gave us no address", 0); }
    struct sockaddr_in me; int ml = sizeof me; memset(&me, 0, sizeof me); getsockname(s, (struct sockaddr*)&me, &ml);
    hold(&x); memset(&s_np.seen, 0, sizeof s_np.seen); memset(&s_seen6, 0, sizeof s_seen6); let_go(&x);      /* perhaps another network by now */
    line_t l; l.s = s; l.in = l.out = 0; uint8_t us[1 + 8 * 19]; uint32_t nus = about_us(us, &me); put(&l, LAN_SELF, us, nus); push(&l);

    hold(&x); const uint64_t now = clock_us(); s_user = old_user = user; s_token = old_token = token; LONG ip; memcpy(&ip, b, 4); np_net_me(&s_np, now, (uint16_t)g16(b + 2)); np_net_online(&s_np, now, 1);
    s_files.asked = 0; InterlockedExchange(&s_files_is, 0); InterlockedExchange(&s_files_due, 0); InterlockedExchange(&s_name_due, 0);      /* what the old line was asked, and what it was to ask, is over */
    s_honor_none = 0; InterlockedExchange(&s_honor_due, 1);
    s_nask = 0; for (int k = 0; k < 2; k++) { s_probe[k] = now; s_quick[k] = 40; s_word[k] = ~0u; }
    InterlockedCompareExchange(&s_want, 1, 2);      /* the old line took the answer with it */
    s_nthere[1] = 0; if (!was) s_trust = NP_NEVER; else if (s_trust != NP_NEVER) s_trust = now + S(8);      /* the server is back: the hosts come back to it one after the other */
    if (lost) say("the server is back after %u s", (unsigned)((GetTickCount64() - lost) / 1000));
    say("%s is %u.%u.%u.%u on %s:%u, UDP port %u%s", name, b[0], b[1], b[2], b[3], s_name, s_port, s_here, s_udp6 != INVALID_SOCKET ? " (IPv6, too)" : ""); let_go(&x);
    InterlockedExchange(&s_have_ip, ip); InterlockedExchange(&s_state, NP_VLAN_JOINED); lost = 0; s_why = NULL;
    if (s_doors && (s_via.sin_port || (s_server.fam ? !is_private(s_server.ip) : 1))) np_portmap_start(s_here, door);      /* again: it looks whether the door is still open */

    const HANDLE in = CreateEventW(NULL, FALSE, FALSE, NULL); WSAEventSelect(s, in, FD_READ | FD_WRITE | FD_CLOSE); ULONGLONG beat = GetTickCount64() + 5000, look = 0, room = 0, rep = 0; int e = 0; const char* why = NULL; rooms_t r; memset(&r, 0, sizeof r);
    r.told.len = was != 0;      /* after a break the server can still have the room we had: if there is none any more it has to hear that */
    while (!why) {
        ULONGLONG tick = GetTickCount64(), at = look && look < beat ? look : beat; if (room < at) at = room; if (rep && rep < at) at = rep; const HANDLE h[2] = { in, s_ctl }; WaitForMultipleObjects(2, h, FALSE, at > tick ? (DWORD)(at - tick) : 0);
        tick = GetTickCount64();
        if (!pull(&l)) { e = WSAGetLastError(); why = e ? "is broken" : "was closed by the server"; break; }
        if (InterlockedExchange(&s_ground, 0)) look = tick + 300;      /* Windows says it several times: wait until it is quiet */
        const int moved = look && tick >= look; if (moved) { look = 0; hold(&x); for (int i = 0; i < 2; i++) { s_probe[i] = clock_us(); s_quick[i] = 20; } let_go(&x); }      /* another network can have given us the same address: the server sees it */
        if (InterlockedExchange(&s_self, 0) || moved) {
            uint8_t now_us[sizeof us]; const uint32_t k = about_us(now_us, &me); if (k != nus || memcmp(us, now_us, k)) {
                memcpy(us, now_us, nus = k); if (!put(&l, LAN_SELF, us, nus)) why = "takes nothing any more";
                if (moved) { uint8_t a[16][4]; const int c = own_addresses(a, 16); const uint8_t* my = (const uint8_t*)&me.sin_addr; int here = me.sin_family != AF_INET || my[0] == 127 || !is_private(my); for (int i = 0; i < c; i++) here |= !memcmp(a[i], &me.sin_addr, 4);
                    hold(&x); say("this PC has other addresses than before"); np_net_shake(&s_np, clock_us(), 1); let_go(&x);
                    if (!here) why = "came from an address this PC has no more"; } } }
        uint16_t ask[256]; hold(&x); const int na = s_nask; memcpy(ask, s_ask, (size_t)na * 2); s_nask = 0; let_go(&x);
        for (int i = 0; i < na; i++) { const uint8_t a[4] = { 10, 77, (uint8_t)(ask[i] >> 8), (uint8_t)ask[i] }; if (!put(&l, LAN_MEET, a, 4)) why = "takes nothing any more"; }
        if (!(room = rooms(&l, &r, tick))) why = "takes nothing any more";
        if ((InterlockedExchange(&s_name_due, 0) && !name_ask(&l)) || (InterlockedExchange(&s_files_due, 0) && !files_say(&l, user, token)) || (InterlockedExchange(&s_honor_due, 0) && !honor_ask(&l))) why = "takes nothing any more";
        if ((rep = report(&l, tick)) == ~0ull) why = "takes nothing any more";
        if (tick >= beat) { beat = tick + 5000; if (!put(&l, HEARTBEAT, b, 0)) why = "takes nothing any more"; }
        if (!push(&l)) { e = WSAGetLastError(); why = "is broken"; }
        if (InterlockedExchange(&s_again, 0)) why = "has to be made anew"; }
    closesocket(s); CloseHandle(in); lost = GetTickCount64(); InterlockedExchange(&s_state, NP_VLAN_CONNECTING);
    hold(&x); np_net_online(&s_np, clock_us(), 0); say("the connection to the server %s%s%.0d; %d to players go on", why, e ? ", error " : "", e, s_np.nup); let_go(&x); return BROKE;
}
/* The name the server takes from us: its rule is PSN's, 3 to 16 letters, digits, '-' and '_', a letter first. One it refuses would be "no server" for ever. */
static void fit(char name[17], const char* id)
{
    size_t n = 0; for (; *id && n < 16; id++) {
        const int c = (unsigned char)*id, letter = (c | 32) >= 'a' && (c | 32) <= 'z'; if (!letter && !(c >= '0' && c <= '9') && c != '-' && c != '_') continue;
        if (!n && !letter) name[n++] = 'P'; name[n++] = (char)c; }
    name[n] = 0; if (n < 3) memcpy(name, "Player", 7);
}
static DWORD WINAPI keep(LPVOID unused)
{
    (void)unused; const char* id = getenv("PS3_NP_ONLINE_ID"); char mine[17] = "", name[17]; fit(mine, id ? id : ""); memcpy(name, mine, sizeof name);      /* never the name of the Windows account */
    if (id && *id && strcmp(id, mine)) fprintf(stderr, "[vlan] on the server \"%.40s\" is called %s: 3 to 16 letters, digits, - and _, a letter first\n", id, mine);
    s_npc = np_pcid(s_pc, s_pc_kind, !strncmp(s_name, "127.", 4));
    HANDLE h; NotifyUnicastIpAddressChange(AF_UNSPEC, ground, NULL, FALSE, &h);
    for (int names = 0, tries = 0;;) {
        const int r = stay(name); if (r == UPDATE) return 0;
        if (r == BANNED) {      /* another network changes nothing: every 30 s, and when his time is over */
            const ULONGLONG now = GetTickCount64(), end = s_ban.until; Sleep((end && end < now + 30000 ? end > now + 1000 ? (DWORD)(end - now) : 1000 : 30000) + dice() % 1000); tries = 0; continue; }
        if (r == ELSEWHERE) { Sleep(10000 + dice() % 1000); tries = 0; continue; }      /* until he stops there */
        if (r == NAME) {      /* somebody else has the name: with a number behind it */
            const size_t l = strlen(name) > 12 ? 12 : strlen(name); snprintf(name + l, sizeof name - l, "%u", 100u + dice() % 900u); if (++names % 8) continue; }
        if (r == BROKE) memcpy(name, mine, sizeof name);
        tries = r == BROKE ? 0 : tries + 1; const DWORD ms = (tries == 0 ? 300 : tries < 3 ? 1000 : 4000) + dice() % (tries ? 2000 : 400);      /* not all players at the same moment when the server starts again */
        const ULONGLONG until = GetTickCount64() + ms; for (ULONGLONG t; (t = GetTickCount64()) < until;) { WaitForSingleObject(s_ctl, (DWORD)(until - t)); if (tries && (s_ground || s_again)) { InterlockedExchange(&s_ground, 0); InterlockedExchange(&s_again, 0); Sleep(300); break; } }      /* another network: at once */
    }
}

/* ---- the port's word ------------------------------------------------------------------------------------------------------- */

static int listen_on(int fam, uint16_t port, SOCKET* s)
{
    if ((*s = socket(fam, SOCK_DGRAM, 0)) == INVALID_SOCKET) return 0;
    struct sockaddr_in6 a6; struct sockaddr_in a; memset(&a6, 0, sizeof a6); memset(&a, 0, sizeof a); a6.sin6_family = AF_INET6; a.sin_family = AF_INET; a6.sin6_port = a.sin_port = htons(port);
    if (s_via.sin_port || s_bind) { a6.sin6_addr.s6_addr[15] = 1; a.sin_addr.s_addr = s_via.sin_port ? htonl(INADDR_LOOPBACK) : s_bind; }      /* a test stays inside the PC: no question from Windows' firewall */
    BOOL on = 1; setsockopt(*s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&on, sizeof on); if (fam == AF_INET6) { DWORD only = 1; setsockopt(*s, IPPROTO_IPV6, IPV6_V6ONLY, (const char*)&only, sizeof only); }
    if (bind(*s, fam == AF_INET6 ? (struct sockaddr*)&a6 : (struct sockaddr*)&a, fam == AF_INET6 ? sizeof a6 : sizeof a)) { closesocket(*s); *s = INVALID_SOCKET; return 0; }
    int big = 1 << 20; setsockopt(*s, SOL_SOCKET, SO_RCVBUF, (const char*)&big, sizeof big); setsockopt(*s, SOL_SOCKET, SO_SNDBUF, (const char*)&big, sizeof big);
    DWORD n; BOOL no = 0; WSAIoctl(*s, _WSAIOW(IOC_VENDOR, 12) /* SIO_UDP_CONNRESET */, &no, sizeof no, NULL, 0, &n, NULL, NULL); return 1;       /* a closed port elsewhere is no error here */
}
static int start(const char* server)
{
    snprintf(s_name, sizeof s_name, "%s", server); char* c = strrchr(s_name, ':'); if (c) { *c = 0; const int v = atoi(c + 1); if (v > 0 && v < 65536) s_port = (uint16_t)v; }
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); const char* e = getenv("PS3_NET_BIND"); if (e && *e) inet_pton(AF_INET, e, &s_bind);
    e = getenv("PS3_NET_VIA"); if (e && *e) { char t[64]; snprintf(t, sizeof t, "%s", e); char* p = strrchr(t, ':'); if (p) *p = 0; if (!p || inet_pton(AF_INET, t, &s_via.sin_addr) != 1 || !atoi(p + 1)) { fprintf(stderr, "[vlan] PS3_NET_VIA is no address:port\n"); return 0; } s_via.sin_family = AF_INET; s_via.sin_port = htons((uint16_t)atoi(p + 1)); }
    e = getenv("PS3_NET_DOOR"); if (e && *e == '0') s_doors = 0;
    e = getenv("PS3_NET_V6"); s_six = e && *e ? *e != '0' : !s_bind; if (s_via.sin_port) s_six = 0;
    np_net_init(&s_np); for (int i = 0; i < 4; i++) { unsigned r = 0; rand_s(&r); s_np.key[i / 2] = s_np.key[i / 2] << 32 | r; }
    s_np.out = net_out; s_np.ask = net_ask; s_np.say = net_say; e = getenv("PS3_NET_DUP"); if (e && *e) s_np.dup_force = *e != '0'; e = getenv("PS3_NET_LOG"); s_np.talk = e && *e && *e != '0';
    for (int i = 0; i < 60 && s_udp == INVALID_SOCKET; i++) {      /* the same port in the router and here, so a random high one; some of them belong to Windows */
        s_here = (uint16_t)(40000 + dice() % 20000); if (!listen_on(AF_INET, s_here, &s_udp)) continue;
        if (s_six && !listen_on(AF_INET6, s_here, &s_udp6) && i < 40 && WSAGetLastError() != WSAEAFNOSUPPORT) { closesocket(s_udp); s_udp = INVALID_SOCKET; } }
    if (s_udp == INVALID_SOCKET && !listen_on(AF_INET, 0, &s_udp)) { fprintf(stderr, "[vlan] no UDP port to be had: error %d\n", WSAGetLastError()); return 0; }
    struct sockaddr_in a; int l = sizeof a; getsockname(s_udp, (struct sockaddr*)&a, &l); s_here = ntohs(a.sin_port);
    s_wake = CreateEventW(NULL, FALSE, FALSE, NULL); s_ctl = CreateEventW(NULL, FALSE, FALSE, NULL); InterlockedExchange(&s_started, 1); { extern void ps3_at_leave(void (*)(void)); ps3_at_leave(np_vlan_stop); }
    HANDLE h = CreateThread(NULL, 0, net, NULL, 0, NULL); if (h) CloseHandle(h);
    h = CreateThread(NULL, 0, keep, NULL, 0, NULL); if (h) CloseHandle(h); return 1;
}
void np_vlan_keep_off(void) { s_off = 1; InterlockedExchange(&s_state, NP_VLAN_OFF); }
int np_vlan_on(void)
{
    static INIT_ONCE once = INIT_ONCE_STATIC_INIT; static int on; BOOL pending;
    if (InitOnceBeginInitialize(&once, 0, &pending, NULL) && pending) {
        const char* e = getenv("PS3_NET_LAN");
        if (e && !strcmp(e, "none")) { on = 1; if (!s_off) InterlockedExchange(&s_state, NP_VLAN_NOT_YET); fprintf(stderr, "[vlan] no server yet: online play says so\n"); }
        else if (e && *e && s_off) { on = 1; fprintf(stderr, "[vlan] kept off by the program\n"); } else if (e && *e) on = start(e);
        InitOnceComplete(&once, 0, NULL); }
    return on;
}
/* While players are connected nothing about the server matters to the title: not that it is away, nor that it wants a newer version by now. */
int np_vlan_state(void) { const LONG s = s_state; return s != NP_VLAN_OFF && s != NP_VLAN_NOT_YET && s_up ? NP_VLAN_JOINED : (int)s; }
int np_vlan_ban(char* why, uint32_t size, uint32_t* left)
{
    if (why && size) *why = 0;
    if (left) *left = 0;
    if (s_state != NP_VLAN_BANNED) return 0;
    if (!why && !left) return 1;
    const ULONGLONG now = GetTickCount64(); BOX(x, , 1, 64, 600); hold(&x);
    if (why && size) text_of(why, size, (const uint8_t*)s_ban.why, (uint32_t)strlen(s_ban.why));
    if (left && s_ban.until) *left = s_ban.until > now ? (uint32_t)((s_ban.until - now + 999) / 1000) : 1;
    let_go(&x); return 1;
}
void np_vlan_ip(uint8_t ip[4], int wait_ms)
{
    static const uint8_t none[4] = { 10, 77, 254, 1 };
    for (const ULONGLONG t = GetTickCount64(); !s_have_ip && s_state == NP_VLAN_CONNECTING && GetTickCount64() - t < (ULONGLONG)wait_ms;) Sleep(10);
    const LONG a = s_have_ip; memcpy(ip, a ? (const void*)&a : none, 4);
}
void np_vlan_handlers(np_vlan_packet_fn packet) { s_packet = packet; }
void np_vlan_stop(void)
{
    if (!s_started || InterlockedExchange(&s_over, 1)) return;
    BOX(x, , 32, 4096, 2048); hold(&x); np_net_bye(&s_np, clock_us()); let_go(&x); np_portmap_stop();
}

/* To everybody: a search for rooms is answered from the server's list, now or when there is a server again. Whatever else a title tells everybody goes nowhere. */
static int cry(const uint16_t from[2], const uint16_t to[2], const void* data, uint32_t len)
{
    if (find(data, len) != SEARCH || len > ROOM) return 1;
    BOX(x, , 1, 64, 600); hold(&x); s_search.len = len; memcpy(s_search.b, data, len); memcpy(s_search.from, from, 4); memcpy(s_search.to, to, 4); InterlockedExchange(&s_want, 1); x.ctl = 1; at_once(clock_us()); let_go(&x); return 1;
}
/* What our title says about its room. */
static int answer(const void* data, uint32_t len)
{
    BOX(x, , 1, 64, 600); if (!is_room(data, len)) return 1;
    hold(&x); x.ctl = s_room.len != len || memcmp(s_room.b, data, len); s_room.len = len; memcpy(s_room.b, data, len); s_room.at = clock_us(); let_go(&x); return 1;
}
int np_vlan_send(const uint8_t ip[4], const uint16_t from[2], const uint16_t to[2], const void* data, uint32_t len)
{
    if (!s_started || s_over || len > NP_DATA_MAX) return 0;
    if ((ip[0] & ip[1] & ip[2] & ip[3]) == 255 || (ip[0] == 10 && ip[1] == 77 && ip[3] == 255)) return cry(from, to, data, len);
    if (!s_have_ip || ip[0] != 10 || ip[1] != 77) return 0;      /* the title looks for a router (239.255.255.250), an address of the real network */
    if (!memcmp(ip, ASKER, 4)) return answer(data, len);
    const uint16_t port[4] = { from[0], from[1], to[0], to[1] }; BOX(x, , 2, NP_WIRE_MAX + 64, 1024);
    hold(&x); const int r = np_net_send(&s_np, clock_us(), (uint16_t)g16(ip + 2), port, data, len); let_go(&x); return r;
}
void np_vlan_side_to(uint8_t letter, np_vlan_side_fn fn) { s_side[side_of(letter)] = fn; }
static int up_to(int n, int most) { return n < 0 ? 0 : n > most ? most : n; }
void np_vlan_door(int locked, const uint16_t* in, int n, const uint16_t* out, int m)
{
    n = up_to(n, 32); m = up_to(m, 64); BOX(x, , 1, 64, 600); hold(&x); s_gate.locked = locked != 0; s_gate.nin = n; s_gate.nout = m; if (n) memcpy(s_gate.in, in, (size_t)n * 2); if (m) memcpy(s_gate.out, out, (size_t)m * 2); let_go(&x);
}
void np_vlan_line(int on, const uint16_t* in, int n)
{
    n = up_to(n, 32); BOX(x, , 1, 64, 600); hold(&x); s_gate.line = on != 0; s_gate.nturn = n; if (n) memcpy(s_gate.turn, in, (size_t)n * 2); let_go(&x);
}
void np_vlan_kick(const uint8_t room[16], const uint8_t (*out)[4], int n)
{
    n = room ? up_to(n, 64) : 0; if (!s_started || s_over) return;
    BOX(x, , 1, 64, 600); hold(&x); s_kicked.known = room != NULL; s_kicked.n = n; if (room) memcpy(s_kicked.room, room, 16); if (n) memcpy(s_kicked.out, out, (size_t)n * 4); s_kicked.news = x.ctl = room != NULL; let_go(&x);
}
int np_vlan_name(char out[17]) { BOX(x, , 1, 64, 600); hold(&x); const int is = s_names.is; if (out) memcpy(out, s_names.own, 17); let_go(&x); return is; }
void np_vlan_name_ask(const char* name, int take)
{
    if (s_state != NP_VLAN_JOINED || !name) return;
    BOX(x, , 1, 64, 600); hold(&x); memset(s_names.ask, 0, sizeof s_names.ask); memcpy(s_names.ask, name, strnlen(name, 16)); s_names.take = take != 0; s_names.code = -1; InterlockedExchange(&s_name_due, 1); x.ctl = 1; let_go(&x);
}
int np_vlan_name_says(char name[17], int* take)
{
    BOX(x, , 1, 64, 600); hold(&x); const int code = s_names.code; if (name) memcpy(name, s_names.says, 17); if (take) *take = s_names.says_take; s_names.code = -1; let_go(&x); return code;
}
int np_vlan_name_of(const uint8_t ip[4], char out[17])
{
    out[0] = 0; if (!ip || ip[0] != 10 || ip[1] != 77) return 0;
    const uint16_t a = (uint16_t)g16(ip + 2); int r = 0; BOX(x, , 1, 64, 600); hold(&x); for (int i = 0; i < s_names.nof && !r; i++) if (s_names.of[i].ip == a) { memcpy(out, s_names.of[i].name, 17); r = 1; } let_go(&x); return r;
}
const char* np_own_name(void) { const char* n = s_own_name; if (!n) n = getenv("PS3_NP_ONLINE_ID"); return n ? n : ""; }
int np_vlan_honors(np_honor_t* out, int most, uint32_t* seq)
{
    BOX(x, , 1, 64, 600); hold(&x); const LONG is = s_honors_seq; const int n = s_honors.n < most ? s_honors.n : most < 0 ? 0 : most; if (out && n) memcpy(out, s_honors.of, (size_t)n * sizeof *out); let_go(&x);
    if (seq) *seq = (uint32_t)is;
    return is ? n : -1;
}
uint32_t np_vlan_honors_seq(void) { return (uint32_t)s_honors_seq; }
void np_vlan_aura_off(const uint8_t off[16])
{
    BOX(x, , 1, 64, 600); hold(&x); if (memcmp(s_honors.off, off, 16)) { memcpy(s_honors.off, off, 16); InterlockedExchange(&s_honor_due, 1); x.ctl = s_started != 0; } let_go(&x);
}
void np_vlan_files_handler(np_vlan_files_fn fn) { s_files_fn = fn; }
void np_vlan_files_again(void) { if (!s_started || s_over) return; InterlockedExchange(&s_files_due, 1); SetEvent(s_ctl); }
int np_vlan_reports(void) { return s_reports && !s_over; }
void np_vlan_report(const char* text, uint32_t len)
{
    unsigned chance = 0; char* t = text && len && len <= NP_REPORT_MAX && s_started && !s_over && s_reports ? malloc(len) : NULL; if (!t) return;
    memcpy(t, text, len); rand_s(&chance); BOX(x, , 1, 64, 600); hold(&x);
    if (s_ntold == 4) { free(s_told_of[0].text); s_ntold = 3; memmove(s_told_of, s_told_of + 1, 3 * sizeof *s_told_of); }
    ULONGLONG at = GetTickCount64() + chance % 20000u; if (s_ntold && s_told_of[s_ntold - 1].at > at) at = s_told_of[s_ntold - 1].at; s_told_of[s_ntold].text = t; s_told_of[s_ntold].len = len; s_told_of[s_ntold++].at = at; x.ctl = 1; let_go(&x);
}
int np_vlan_files(uint32_t* kinds) { const uint32_t v = (uint32_t)s_files_is; if (kinds) *kinds = v >> 8; return (int)(v & 255u); }
int np_vlan_side(const uint8_t ip[4], const void* data, uint32_t len)
{
    if (!s_have_ip || s_over || ip[0] != 10 || ip[1] != 77 || len > 1200) return 0;
    BOX(x, , 1, NP_WIRE_MAX + 64, 600); hold(&x); const int r = np_net_side(&s_np, clock_us(), (uint16_t)g16(ip + 2), data, len); let_go(&x); return r;
}
void np_vlan_look(const uint8_t ip[4])
{
    if (!s_have_ip || s_over || !ip || ip[0] != 10 || ip[1] != 77) return;
    BOX(x, , 1, 64, 600); hold(&x); np_net_look(&s_np, clock_us(), (uint16_t)g16(ip + 2)); let_go(&x);
}
void np_vlan_set_host(const uint8_t ip[4])
{
    if (!s_started || s_over) return;
    InterlockedExchange(&s_told, 1); BOX(x, , 4, 4096, 2048); hold(&x); const uint16_t was = s_np.host; np_net_host(&s_np, clock_us(), ip && ip[0] == 10 && ip[1] == 77 ? (uint16_t)g16(ip + 2) : 0); x.ctl |= s_np.host != was; let_go(&x);
}
int np_vlan_quality(const uint8_t ip[4], np_vlan_quality_t* q)
{
    np_quality r; int known = 0; memset(q, 0, sizeof *q); q->bars = q->rtt_ms = q->jitter_ms = -1; if (!s_have_ip || ip[0] != 10 || ip[1] != 77) return 0;
    BOX(x, , 1, 64, 600); hold(&x); known = np_net_quality(&s_np, clock_us(), (uint16_t)g16(ip + 2), &r); let_go(&x);
    if (known) { q->state = r.state; q->bars = r.bars; q->rtt_ms = r.rtt_us < 0 ? -1 : (r.rtt_us + 500) / 1000; q->jitter_ms = r.jitter_us < 0 ? -1 : (r.jitter_us + 500) / 1000; q->loss_pm = r.loss_pm; }
    return known;
}
#else
void np_vlan_keep_off(void) {}
int  np_vlan_on(void) { return 0; }
int  np_vlan_state(void) { return NP_VLAN_NO_SERVER; }
int  np_vlan_ban(char* why, uint32_t size, uint32_t* left) { if (why && size) *why = 0; if (left) *left = 0; return 0; }
void np_vlan_ip(uint8_t ip[4], int wait_ms) { (void)wait_ms; ip[0] = 10; ip[1] = 77; ip[2] = 254; ip[3] = 1; }
void np_vlan_stop(void) {}
void np_vlan_handlers(np_vlan_packet_fn packet) { (void)packet; }
int  np_vlan_send(const uint8_t ip[4], const uint16_t from[2], const uint16_t to[2], const void* data, uint32_t len) { (void)ip; (void)from; (void)to; (void)data; (void)len; return 0; }
int  np_vlan_quality(const uint8_t ip[4], np_vlan_quality_t* q) { (void)ip; q->state = 0; q->bars = q->rtt_ms = q->jitter_ms = -1; q->loss_pm = 0; return 0; }
void np_vlan_look(const uint8_t ip[4]) { (void)ip; }
int  np_vlan_side(const uint8_t ip[4], const void* data, uint32_t len) { (void)ip; (void)data; (void)len; return 0; }
void np_vlan_side_to(uint8_t letter, np_vlan_side_fn fn) { (void)letter; (void)fn; }
void np_vlan_door(int locked, const uint16_t* in, int n, const uint16_t* out, int m) { (void)locked; (void)in; (void)n; (void)out; (void)m; }
void np_vlan_line(int on, const uint16_t* in, int n) { (void)on; (void)in; (void)n; }
void np_vlan_kick(const uint8_t room[16], const uint8_t (*out)[4], int n) { (void)room; (void)out; (void)n; }
int  np_vlan_name(char out[17]) { if (out) out[0] = 0; return NP_NAME_UNKNOWN; }
void np_vlan_name_ask(const char* name, int take) { (void)name; (void)take; }
int  np_vlan_name_says(char name[17], int* take) { if (name) name[0] = 0; if (take) *take = 0; return -1; }
int  np_vlan_name_of(const uint8_t ip[4], char out[17]) { (void)ip; out[0] = 0; return 0; }
const char* np_own_name(void) { return ""; }
int  np_vlan_honors(np_honor_t* out, int most, uint32_t* seq) { (void)out; (void)most; if (seq) *seq = 0; return -1; }
uint32_t np_vlan_honors_seq(void) { return 0; }
void np_vlan_aura_off(const uint8_t off[16]) { (void)off; }
void np_vlan_files_handler(np_vlan_files_fn fn) { (void)fn; }
void np_vlan_files_again(void) {}
int  np_vlan_reports(void) { return 0; }
void np_vlan_report(const char* text, uint32_t len) { (void)text; (void)len; }
int  np_vlan_files(uint32_t* kinds) { if (kinds) *kinds = 0; return 0; }
void np_vlan_set_host(const uint8_t ip[4]) { (void)ip; }
uint32_t np_vlan_lists(void) { return 0; }
int  np_vlan_listed(const uint8_t ip[4]) { (void)ip; return -1; }
#endif
