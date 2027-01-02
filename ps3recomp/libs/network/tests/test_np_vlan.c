// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * np_vlan.c with real sockets, threads and clocks. This program is everything around it as well: the server (also an odd one) and three other players, who
 * are np_path.c driven by hand. All of it on 127.0.0.1 and ::1: no router, no other PC, no question from Windows' firewall.
 *
 *   in ps3recomp:  clang-cl /nologo /O2 /std:c17 /D_CRT_SECURE_NO_WARNINGS /I include libs/network/tests/test_np_vlan.c libs/network/np_path.c libs/network/np_pcid.c
 *   test_np_vlan.exe [-v]          everything, each test in a process of its own (np_vlan.c starts once per process); about 2 minutes
 *   test_np_vlan.exe [-v] name     one of them: basics forged name names door files reports honors ground rooms side twice gone odd wrong taken ban rubbish threads six only6 net6 frozen
 */
#define _CRT_RAND_S
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#include <ctype.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
/* Nothing leaves this PC, whatever addresses a test makes up. */
static volatile LONG kept_in;
static int inside_only(SOCKET s, const char* b, int n, int f, const struct sockaddr* a, int l)
{
    static const uint8_t one[16] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 }; const int in = a->sa_family == AF_INET ? ((const uint8_t*)&((const struct sockaddr_in*)a)->sin_addr)[0] == 127 : !memcmp(&((const struct sockaddr_in6*)a)->sin6_addr, one, 16);
    if (!in) { InterlockedIncrement(&kept_in); return n; } return sendto(s, b, n, f, a, l);
}
#define sendto inside_only
/* The PC's network cards: the real ones, or a made-up list ("a.b.c.d" and what is with it: g = has a router, d = switched off). */
static const char* cards; static ULONG WINAPI made_up(ULONG fam, ULONG flags, void* no, IP_ADAPTER_ADDRESSES* p, ULONG* len)
{
    if (!cards) return GetAdaptersAddresses(fam, flags, no, p, len);
    static struct { IP_ADAPTER_ADDRESSES a; IP_ADAPTER_UNICAST_ADDRESS u; IP_ADAPTER_GATEWAY_ADDRESS g; struct sockaddr_in ip; } c[16]; int n = 0; memset(c, 0, sizeof c);
    for (const char* s = cards; *s && n < 16; n++) { unsigned i[4]; int k = 0; if (sscanf(s, "%u.%u.%u.%u%n", &i[0], &i[1], &i[2], &i[3], &k) != 4) break; s += k; c[n].a.OperStatus = IfOperStatusUp; c[n].a.IfType = IF_TYPE_ETHERNET_CSMACD; if (*s == 'g') { c[n].a.FirstGatewayAddress = &c[n].g; s++; } if (*s == 'd') { c[n].a.OperStatus = IfOperStatusDown; s++; } while (*s == ' ') s++;
        c[n].ip.sin_family = AF_INET; for (int b = 0; b < 4; b++) ((uint8_t*)&c[n].ip.sin_addr)[b] = (uint8_t)i[b]; c[n].u.Address.lpSockaddr = (struct sockaddr*)&c[n].ip; c[n].a.FirstUnicastAddress = &c[n].u; if (n) c[n - 1].a.Next = &c[n].a; }
    if (!n) return ERROR_NO_DATA; if (*len < sizeof c) { *len = sizeof c; return ERROR_BUFFER_OVERFLOW; } *p = c[0].a; return NO_ERROR;
}
#define GetAdaptersAddresses made_up
#include "../np_vlan.c"
#include <tlhelp32.h>
#include <mmsystem.h>
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "winmm.lib")

static int fails, checks, talk; static CRITICAL_SECTION L;      /* over everything here */
#define check(c, ...) do { checks++; if (!(c)) { fails++; printf("  FAILED (line %d): ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static double ms(void) { return (double)clock_us() / 1000.0; }
#define until(c, t) do { const double t0_ = ms(); while (!(c) && ms() - t0_ < (t)) Sleep(1); } while (0)

/* ---- what np_vlan.c wants from others ---- */
static const char* version = "test 1"; static int doors, doors_shut;
const char* psnr_client_version(void) { return version; }
void np_portmap_start(uint16_t port, np_portmap_fn fn) { (void)port; (void)fn; doors++; }
void np_portmap_stop(void) { doors_shut++; }
void ps3_at_leave(void (*fn)(void)) { (void)fn; }

/* ---- the server ---- */
static struct {
    SOCKET l, c, u, u6; uint16_t port; int run;
    int refuse, dumb, slow, deaf, no4, left /* E_BANNED: seconds */, pcs /* how many numbers of his PC came, -1: nonsense */; const char* wants; uint8_t in[32768]; int n;                       /* refuse: a code; dumb: takes connections and says nothing (2: hangs up, 3: talks about something else); slow: byte by byte; deaf: answers no probes; no4: nothing that comes over IPv4 */
    int conns, hellos, joins, selfs, meets, beats, probes, casts, proved[2], unproved[2], old; double at_conn[64]; char name[17], title[13], version[64];
    uint32_t user, token, old_user, old_token; uint8_t wish[4], ip[4], self[256]; int self_n;
    int sets, looks, snap /* the connection breaks before the next list */, set_n; double set_at; uint8_t set[ROOM + 8], page[3][4096]; int page_n[3]; int names /* what HELLO_ACK says about them, -1: a server without */, asks, takes, doors_, door_n, files, files_n, wants_reports, reports, report_n, report_bad, honors /* 0: a server that knows none */, h_asks, h_len; uint8_t h_ask[17], h[4096]; char is[17]; uint8_t ask[17], door[300], say[300], kinds[4];      /* LOBBY_SET: how many, the last one; LOBBY_LIST: how many, and what it answers */ np_addr game, game6; uint16_t met[64];
} V;
typedef struct { np_net* n; SOCKET s, s6; uint16_t ip, port; double lose; int asks; uint16_t ask; uint32_t rnd, sent[4], got[4], twice[4], bad; uint8_t seen[4][8192]; double first, said, rest /* the longest time this program itself was silent */; uint32_t lost; } other_t;
static other_t O[3];
static struct { uint32_t num; double t; } dat[60000]; static int ndat; static struct { double late; } second[60000]; static int nsecond;      /* when O[0] got the first copy of a number, how much later the second */

/* The server's rule for names (server/src/players.rs, name_ok). */
static int name_ok(const char* n) { const size_t l = strlen(n); if (l < 3 || l > 16 || !isalpha((unsigned char)*n)) return 0; for (; *n; n++) if (!((*n >= '0' && *n <= '9') || (*n >= 'A' && *n <= 'Z') || (*n >= 'a' && *n <= 'z') || *n == '-' || *n == '_')) return 0; return 1; }
static void to_game(const void* b, int n) { if (V.c == INVALID_SOCKET) return; if (!V.slow) { send(V.c, b, n, 0); return; } for (int i = 0; i < n; i++) { send(V.c, (const char*)b + i, 1, 0); Sleep(1); } }
static void frame_out(uint8_t type, int req, const void* b, int n) { uint8_t f[4200]; f[0] = type; uint8_t* p = p16(f + 1, (uint32_t)n + (req ? 4u : 0u)); if (req) p = p32(p, type); memcpy(p, b, (size_t)n); to_game(f, (int)(p - f) + n); }
static other_t* who(uint32_t ip) { for (int i = 0; i < 3; i++) if (O[i].n && O[i].ip == ip) return &O[i]; return NULL; }
/* The game under test and one of ours are brought together. */
static void meet(other_t* o, int game_asked)
{
    uint8_t b[64] = { 10, 77, (uint8_t)(o->ip >> 8), (uint8_t)o->ip }, * p = b + 22; for (int i = 0; i < 16; i++) b[4 + i] = (uint8_t)dice(); b[20] = (uint8_t)game_asked; b[21] = 1; np_cand c[2]; int n = 0; memset(c, 0, sizeof c);
    if (o->s6 != INVALID_SOCKET) { *p++ = 2; memset(p, 0, 16); p[15] = 1; p += 16; } else { *p++ = 3; const uint8_t a[4] = { 127, 0, 0, 1 }; memcpy(p, a, 4); p += 4; } p = p16(p, o->port);
    if (o->s6 != INVALID_SOCKET ? V.game6.fam : V.game.fam) { c[n].kind = o->s6 != INVALID_SOCKET ? 2 : 3; c[n++].a = o->s6 != INVALID_SOCKET ? V.game6 : V.game; }
    if (V.names > 0) { memset(p, 0, 16); snprintf((char*)p, 16, "Player_%d", (int)(o - O) + 1); p += 16; }
    np_net_meet(o->n, clock_us(), (uint16_t)g16(V.ip + 2), b + 4, !game_asked, c, n); frame_out(LAN_PEER, 0, b, (int)(p - b));
}
static void hang_up(void) { if (V.c != INVALID_SOCKET) { closesocket(V.c); V.c = INVALID_SOCKET; } V.n = 0; }
static void frame_in(uint8_t t, const uint8_t* b, int n)
{
    if (t == HEARTBEAT) { V.beats++; return; }
    if (n < 4) { check(0, "frame %02x with %d bytes", t, n); return; } b += 4; n -= 4;
    if (t == HELLO) {
        V.hellos++; if (V.dumb == 2) { hang_up(); return; } if (V.dumb == 3) { frame_out(0x55, 1, b, 12); return; } if (V.dumb) return;
        snprintf(V.title, sizeof V.title, "%.12s", b); snprintf(V.name, sizeof V.name, "%.16s", b + 12); snprintf(V.version, sizeof V.version, "%.*s", (int)g16(b + 30), b + 32);
        { const int at = 32 + (int)g16(b + 30); V.pcs = n > at && n == at + 2 + 17 * b[at] && b[at + 1 + 16 * b[at]] == 2 ? b[at] : -1; if (V.pcs > 0) memcpy(V.kinds, b + at + 2 + 16 * V.pcs, (size_t)V.pcs); }
        if (!name_ok(V.name)) { uint8_t e[4]; p32(e, 1); frame_out(REFUSED, 1, e, 4); hang_up(); return; }
        uint8_t r[80]; if (V.refuse == E_ELSEWHERE) { p32(r, E_ELSEWHERE); memcpy(r + 4, V.is, 16); frame_out(REFUSED, 1, r, 20); hang_up(); return; } if (V.refuse == E_BANNED) { const int l = (int)strlen(V.wants); p16(p32(p32(r, E_BANNED), (uint32_t)V.left), (uint32_t)l); memcpy(r + 10, V.wants, (size_t)l); frame_out(REFUSED, 1, r, 10 + l); hang_up(); return; }
        if (V.refuse) { const int l = V.wants ? (int)strlen(V.wants) : 0; p16(p32(r, (uint32_t)V.refuse), (uint32_t)l); if (l) memcpy(r + 6, V.wants, (size_t)l); frame_out(REFUSED, 1, r, V.wants ? 6 + l : 4); hang_up(); return; }
        V.user = 1000u + (uint32_t)V.hellos; V.token = dice(); p32(r, V.user); memset(r + 4, 0, 4); p32(r + 8, V.token); r[12] = 0; r[13] = (uint8_t)V.names; memcpy(r + 14, V.is, 16); r[30] = 1; frame_out(HELLO_ACK, 1, r, V.names < 0 ? 13 : V.wants_reports ? 31 : 30); }
    if (t == JOIN_LAN) { V.joins++; memcpy(V.wish, b, 4); V.old_user = n >= 12 ? g32(b + 4) : 0; V.old_token = n >= 12 ? g32(b + 8) : 0; const uint8_t ip[4] = { 10, 77, 3, 4 }; memcpy(V.ip, V.wish[0] == 10 ? V.wish : ip, 4); frame_out(LAN_JOINED, 1, V.ip, 4); }
    if (t == LAN_SELF) { V.selfs++; memcpy(V.self, b, (size_t)(n < 256 ? n : 256)); V.self_n = n; }
    if (t == LOBBY_SET) { V.sets++; V.set_at = ms(); V.set_n = n; memcpy(V.set, b, (size_t)(n <= ROOM ? n : ROOM)); }
    if (t == NAME_ASK) { V.asks++; memcpy(V.ask, b, 17); uint8_t r[18]; r[0] = b[0] ? 1 : !memcmp(b + 1, "Taken", 6) ? 2 : 0; memcpy(r + 1, b, 17); if (n != 17) r[0] = 99; if (b[0]) { V.takes++; V.names = 1; memcpy(V.is, b + 1, 16); } frame_out(NAME_SAYS, 0, r, 18); }
    if (t == LOBBY_DOOR) { V.doors_++; V.door_n = n; memcpy(V.door, b, (size_t)(n < 300 ? n : 300)); }
    if (t == FILES_SAY) { V.files++; V.files_n = n; memcpy(V.say, b, (size_t)(n < 300 ? n : 300)); }
    if (t == HONOR_ASK) { V.h_asks++; if (n == 17) memcpy(V.h_ask, b, 17); else V.h_ask[0] = 99; if (V.honors) frame_out(HONORS, 0, V.h, V.h_len); else { uint8_t f[11]; f[0] = REFUSED; p32(p32(p16(f + 1, 8), g32(b - 4)), 1); to_game(f, 11); } }
    if (t == MATCH_REPORT) { V.reports++; V.report_n = n; for (int i = 0; i < n; i++) V.report_bad += b[i] != (uint8_t)('a' + (i + n) % 26); }
    if (t == LOBBY_LIST) { V.looks++; if (V.snap) { V.snap = 0; hang_up(); return; } for (int i = 0; i < 3; i++) if (V.page_n[i]) frame_out(LOBBIES, 0, V.page[i], V.page_n[i]); }
    if (t == LAN_MEET) { const uint16_t ip = (uint16_t)g16(b + 2); if (V.meets < 64) V.met[V.meets] = ip; V.meets++; other_t* o = who(ip); if (o) meet(o, 1); else frame_out(LAN_NOBODY, 0, b, 4); }
}
static void probe_in(SOCKET s, const uint8_t* b, int n, const struct sockaddr* a, int al)
{
    np_addr f; memset(&f, 0, sizeof f); if (a->sa_family == AF_INET) { f.fam = 4; memcpy(f.ip, &((const struct sockaddr_in*)a)->sin_addr, 4); f.port = ntohs(((const struct sockaddr_in*)a)->sin_port); } else { f.fam = 6; memcpy(f.ip, &((const struct sockaddr_in6*)a)->sin6_addr, 16); f.port = ntohs(((const struct sockaddr_in6*)a)->sin6_port); }
    if (n < 17 || memcmp(b, "PSNR", 4)) return;
    if (b[4] != 1) { V.casts++; return; }
    if (g32(b + 5) != V.user || g32(b + 9) != V.token) return;      /* a login that is over */
    V.probes++; if (V.deaf) return; if (f.fam == 4) V.game = f; else V.game6 = f;
    const uint32_t word = (V.user * 2654435761u ^ (uint32_t)f.fam * 77777u) | 1, says = g32(b + 13); if (says == word) V.proved[f.fam == 6]++; else V.unproved[f.fam == 6]++;
    uint8_t r[32] = "PSNR\x81"; const int l = f.fam == 4 ? 4 : 16; memcpy(r + 5, f.ip, (size_t)l); p32(p32(p16(r + 5 + l, f.port), word), V.token); sendto(s, (const char*)r, 7 + l + (V.old || !says ? 0 : 8), 0, a, al);
}

/* ---- the other players ---- */
/* The title's packets here: from u8 (0 = the game under test, 1-3 ours) | number u16 | the rest by the rule below */
static uint32_t make(uint8_t* b, int from, uint32_t num, uint32_t len) { b[0] = (uint8_t)from; p16(b + 1, num); for (uint32_t i = 3; i < len; i++) b[i] = (uint8_t)(i * 7 + num * 13 + (uint32_t)from * 31); return len; }
static int whole(const uint8_t* b, uint32_t len) { for (uint32_t i = 3; i < len; i++) if (b[i] != (uint8_t)(i * 7 + g16(b + 1) * 13 + b[0] * 31u)) return 0; return len >= 3 && b[0] < 4; }
static void o_out(void* u, const np_addr* to, const void* b, uint32_t len)
{
    other_t* o = u; if (to->fam == 4) { struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; memcpy(&a.sin_addr, to->ip, 4); a.sin_port = htons(to->port); sendto(o->s, b, (int)len, 0, (struct sockaddr*)&a, sizeof a); }
    if (to->fam == 6 && o->s6 != INVALID_SOCKET) { struct sockaddr_in6 a; memset(&a, 0, sizeof a); a.sin6_family = AF_INET6; memcpy(&a.sin6_addr, to->ip, 16); a.sin6_port = htons(to->port); sendto(o->s6, b, (int)len, 0, (struct sockaddr*)&a, sizeof a); }
}
static void o_ask(void* u, uint16_t ip) { other_t* o = u; o->asks = 1; o->ask = ip; }
static void o_say(void* u, const char* l) { if (talk) printf("    [other %d] %s\n", (int)((other_t*)u - O) + 1, l); }
static void side_in(int at, const uint8_t* b, uint32_t len);
static void o_in(other_t* o, SOCKET s)
{
    static uint8_t b[65536]; struct sockaddr_storage a; int al = sizeof a; const int n = recvfrom(s, (char*)b, sizeof b, 0, (struct sockaddr*)&a, &al); if (n < 16 || b[0] != 0xCA) return;
    np_addr f; memset(&f, 0, sizeof f); if (a.ss_family == AF_INET) { f.fam = 4; memcpy(f.ip, &((struct sockaddr_in*)&a)->sin_addr, 4); f.port = ntohs(((struct sockaddr_in*)&a)->sin_port); } else { f.fam = 6; memcpy(f.ip, &((struct sockaddr_in6*)&a)->sin6_addr, 16); f.port = ntohs(((struct sockaddr_in6*)&a)->sin6_port); }
    if (o == O && (b[1] & 0x7F) == 3) {
        const uint32_t num = g32(b + 4); const double t = ms(); if (!(b[1] & 0x80)) { if (ndat < 60000) { dat[ndat].num = num; dat[ndat++].t = t; } }
        else for (int i = ndat - 1, k = 0; i >= 0 && k < 400; i--, k++) if (dat[i].num == num) { if (nsecond < 60000) second[nsecond++].late = t - dat[i].t; break; } }
    if (o->lose > 0 && (b[1] & 0x7F) == 3 && (dice() % 10000) < o->lose * 10000) { o->lost++; return; }
    np_got g; const int his = np_net_packet(o->n, clock_us(), &f, b, (uint32_t)n, &g); if (his == 2) side_in(0, g.data, g.len); if (his != 1) return;
    if (!whole(g.data, g.len) || g.data[0] || g.port[0] != 10029 || g.port[1] != 1 || g.port[2] != 10030 || g.port[3] != 2) { o->bad++; return; }
    const uint32_t i = g16(g.data + 1) & 8191; if (o->seen[0][i]) o->twice[0]++; else { o->seen[0][i] = 1; o->got[0]++; if (!o->first) o->first = ms(); }
}
static DWORD WINAPI around(LPVOID u)
{
    (void)u; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); timeBeginPeriod(1);
    for (;;) {
        fd_set r; FD_ZERO(&r); EnterCriticalSection(&L); if (!V.run) { LeaveCriticalSection(&L); return 0; }
        const SOCKET s[4] = { V.l, V.c, V.u, V.u6 }; for (int i = 0; i < 4; i++) if (s[i] != INVALID_SOCKET) FD_SET(s[i], &r);
        for (int i = 0; i < 3; i++) if (O[i].n) { FD_SET(O[i].s, &r); if (O[i].s6 != INVALID_SOCKET) FD_SET(O[i].s6, &r); }
        LeaveCriticalSection(&L); struct timeval t = { 0, 500 }; const int k = r.fd_count ? select(0, &r, NULL, NULL, &t) : (Sleep(1), 0); EnterCriticalSection(&L);
        if (k > 0) {
            for (int i = 0; i < 3; i++) if (O[i].n) { if (FD_ISSET(O[i].s, &r)) o_in(&O[i], O[i].s); if (O[i].s6 != INVALID_SOCKET && FD_ISSET(O[i].s6, &r)) o_in(&O[i], O[i].s6); }
            for (int i = 2; i < 4; i++) if (s[i] != INVALID_SOCKET && FD_ISSET(s[i], &r)) { uint8_t b[2048]; struct sockaddr_storage a; int al = sizeof a; const int n = recvfrom(s[i], (char*)b, sizeof b, 0, (struct sockaddr*)&a, &al); if (n > 0 && !(i == 2 && V.no4)) probe_in(s[i], b, n, (struct sockaddr*)&a, al); }
            if (V.c != INVALID_SOCKET && V.c == s[1] && FD_ISSET(V.c, &r)) {
                const int n = recv(V.c, (char*)V.in + V.n, (int)sizeof V.in - V.n, 0); if (n <= 0) hang_up(); else { V.n += n; for (int l; V.n >= 3 && V.n >= 3 + (l = (int)g16(V.in + 1));) { static uint8_t f[65536]; const uint8_t ty = V.in[0]; memcpy(f, V.in + 3, (size_t)l); memmove(V.in, V.in + 3 + l, (size_t)(V.n -= 3 + l)); frame_in(ty, f, l); if (V.c == INVALID_SOCKET) break; } } }
            if (V.l != INVALID_SOCKET && V.l == s[0] && FD_ISSET(V.l, &r)) { const SOCKET c = accept(V.l, NULL, NULL); if (c != INVALID_SOCKET) { hang_up(); V.c = c; BOOL on = 1; setsockopt(c, IPPROTO_TCP, TCP_NODELAY, (char*)&on, sizeof on); if (V.conns < 64) V.at_conn[V.conns] = ms(); V.conns++; } } }
        for (int i = 0; i < 3; i++) if (O[i].n) { if (O[i].n->due <= clock_us()) np_net_tick(O[i].n, clock_us()); if (O[i].asks) { O[i].asks = 0; if (O[i].ask == g16(V.ip + 2) && V.c != INVALID_SOCKET) meet(&O[i], 0); } }
        LeaveCriticalSection(&L);
    }
}
static SOCKET sock(int fam, int type, uint16_t* port)
{
    SOCKET s = socket(fam, type, 0); struct sockaddr_in a; struct sockaddr_in6 b; memset(&a, 0, sizeof a); memset(&b, 0, sizeof b); a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons(*port); b.sin6_family = AF_INET6; b.sin6_addr.s6_addr[15] = 1; b.sin6_port = htons(*port);
    if (bind(s, fam == AF_INET ? (struct sockaddr*)&a : (struct sockaddr*)&b, fam == AF_INET ? sizeof a : sizeof b)) { closesocket(s); return INVALID_SOCKET; }
    if (type == SOCK_STREAM) listen(s, 8); else { DWORD n; BOOL no = 0; WSAIoctl(s, _WSAIOW(IOC_VENDOR, 12), &no, sizeof no, NULL, 0, &n, NULL, NULL); int big = 1 << 22; setsockopt(s, SOL_SOCKET, SO_RCVBUF, (char*)&big, sizeof big); }
    int l = sizeof b; struct sockaddr_storage x; l = sizeof x; getsockname(s, (struct sockaddr*)&x, &l); *port = ntohs(((struct sockaddr_in*)&x)->sin_port); return s;
}
/* The server's door is open or shut; the same port again. */
static void server(int open)
{
    EnterCriticalSection(&L);
    if (open && V.l == INVALID_SOCKET) { V.l = sock(AF_INET, SOCK_STREAM, &V.port); check(V.l != INVALID_SOCKET, "no port for the server"); }
    if (!open && V.l != INVALID_SOCKET) { closesocket(V.l); V.l = INVALID_SOCKET; hang_up(); }
    LeaveCriticalSection(&L);
}

/* ---- the title ---- */
static struct { uint32_t got, twice, bad; uint8_t seen[8192]; double last, gap; } T[4]; static volatile LONG inside, crowd;
static const uint16_t FROM[2] = { 10029, 1 }, TO[2] = { 10030, 2 };
/* What a title with SCE-RT asks and answers. */
static void low(uint8_t* p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static uint32_t search_(uint8_t* b, int k) { memset(b, k, 160); memcpy(b, "\xC3\x81\x9C\x00\x00\x19", 6); return 160; }
static uint32_t room_(uint8_t* b, int k, uint32_t n) { memset(b, k, n); memcpy(b, "\xC3\x81\x00\x00\x00\x1A\x00\x00\x01\x80\xA0\x00", 12); low(b + 2, n - 4); low(b + 6, n - 6); if (n > 176) { memcpy(b + 172, "\x02\x80", 2); low(b + 174, n - 176); } return n; }
static struct { int asked, n, silent; struct { uint8_t ip[4], b[ROOM]; uint32_t len; } r[64]; uint8_t own[ROOM]; uint32_t own_n; } R;
static void rooms_in(const uint8_t ip[4], const uint16_t from[2], const uint16_t to[2], const uint8_t* b, uint32_t len)
{
    if (find(b, len) == SEARCH) {
        R.asked++; check(!memcmp(ip, ASKER, 4) && len == 160 && b[159] == 7 && !memcmp(from, FROM, 4) && !memcmp(to, TO, 4), "asked by %u.%u, %u bytes, port %u", ip[2], ip[3], len, to[0]);
        if (R.own_n && !R.silent) check(np_vlan_send(ip, to, from, R.own, R.own_n) == 1, "the answer is not taken"); return; }
    check(!memcmp(from, TO, 4) && !memcmp(to, FROM, 4) && len <= ROOM, "a room from port %u to %u, %u bytes", from[0], to[0], len); if (R.n < 64) { memcpy(R.r[R.n].ip, ip, 4); memcpy(R.r[R.n].b, b, len); R.r[R.n].len = len; } R.n++;
}
static void title_in(const uint8_t ip[4], const uint16_t from[2], const uint16_t to[2], const void* data, uint32_t len)
{
    if (InterlockedIncrement(&inside) > 1) crowd = 1;
    const uint8_t* b = data; if (find(b, len)) { rooms_in(ip, from, to, b, len); InterlockedDecrement(&inside); return; }
    const int i = len >= 3 && b[0] < 4 ? b[0] : 0; if (!whole(b, len) || !i || g16(ip + 2) != O[i - 1].ip || from[0] != 10029 || from[1] != 1 || to[0] != 10030 || to[1] != 2) { T[0].bad++; InterlockedDecrement(&inside); return; }
    const uint32_t k = g16(b + 1) & 8191; const double t = ms(); if (T[i].seen[k]) T[i].twice++; else { T[i].seen[k] = 1; T[i].got++; if (T[i].last && t - T[i].last > T[i].gap) T[i].gap = t - T[i].last; T[i].last = t; }
    InterlockedDecrement(&inside);
}
static uint8_t* ip_of(int i) { static uint8_t a[4][4]; a[i][0] = 10; a[i][1] = 77; a[i][2] = (uint8_t)(O[i - 1].ip >> 8); a[i][3] = (uint8_t)O[i - 1].ip; return a[i]; }
static uint16_t next[4];
static int say_to(int i, uint32_t len) { uint8_t b[NP_DATA_MAX]; make(b, 0, next[i]++, len); return np_vlan_send(ip_of(i), FROM, TO, b, len); }      /* the game to O[i - 1] */
static void hear_from(int i, uint32_t len) { uint8_t b[NP_DATA_MAX]; const uint16_t p[4] = { 10029, 1, 10030, 2 }; EnterCriticalSection(&L); other_t* o = &O[i - 1]; make(b, i, o->sent[0]++, len); np_net_send(o->n, clock_us(), (uint16_t)g16(V.ip + 2), p, b, len); const double t = ms(); if (o->said && t - o->said > o->rest) o->rest = t - o->said; o->said = t; LeaveCriticalSection(&L); }
static void talk_for(double t, int who_, double every) { for (double e = ms(), end = e + t; e < end; e += every) { for (int i = 1; i <= 3; i++) if (who_ >> i & 1) { say_to(i, 60 + next[i] % 700); hear_from(i, 60 + O[i - 1].sent[0] % 200); } while (ms() < e + every) Sleep(1); } }
static int lost_to(int i) { return (int)next[i] - (int)O[i - 1].got[0]; }
static int lost_from(int i) { return (int)O[i - 1].sent[0] - (int)T[i].got; }
static void settle(int who_) { for (const double e = ms() + 500; ms() < e; Sleep(1)) { int l = 0; for (int i = 1; i <= 3; i++) if (who_ >> i & 1) l |= lost_to(i) | lost_from(i); if (!l) return; } }      /* on a busy PC the last ones are still on their way */
static np_vlan_quality_t q(int i) { np_vlan_quality_t r; np_vlan_quality(ip_of(i), &r); return r; }
static DWORD handles(void) { DWORD n = 0; GetProcessHandleCount(GetCurrentProcess(), &n); return n; }

/* The world: the server's sockets (open or not yet), `n` other players; the game's settings. six: 1 = IPv6, too, 2 = the server has nothing else, 3 = it has both, but only IPv6 gets there. The game starts with np_vlan_on(). */
static void world(int n, int open, int six)
{
    WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); InitializeCriticalSection(&L); V.no4 = six == 3; V.names = -1; V.l = V.c = V.u = V.u6 = INVALID_SOCKET; V.run = 1;
    for (int i = 0; i < 200 && V.u == INVALID_SOCKET; i++) { V.port = (uint16_t)(20000 + dice() % 20000); V.l = sock(six > 1 ? AF_INET6 : AF_INET, SOCK_STREAM, &V.port); if (V.l == INVALID_SOCKET) continue; V.u = sock(AF_INET, SOCK_DGRAM, &V.port); if (six && V.u != INVALID_SOCKET) { V.u6 = sock(AF_INET6, SOCK_DGRAM, &V.port); if (V.u6 == INVALID_SOCKET) { closesocket(V.u); V.u = INVALID_SOCKET; } } if (V.u == INVALID_SOCKET && V.l != INVALID_SOCKET) { closesocket(V.l); V.l = INVALID_SOCKET; } } check(V.u != INVALID_SOCKET && V.l != INVALID_SOCKET, "no port for the server");
    if (!open) { closesocket(V.l); V.l = INVALID_SOCKET; }
    for (int i = 0; i < n; i++) { other_t* o = &O[i]; o->ip = (uint16_t)(0x0510 + i); o->s = sock(AF_INET, SOCK_DGRAM, &o->port); o->s6 = INVALID_SOCKET; if (six) { o->port = 0; o->s6 = sock(AF_INET6, SOCK_DGRAM, &o->port); } o->n = calloc(1, sizeof *o->n); np_net_init(o->n); o->n->user = o; o->n->out = o_out; o->n->ask = o_ask; o->n->say = o_say; o->n->talk = 1; np_net_me(o->n, clock_us(), o->ip); np_net_online(o->n, clock_us(), 1); }
    char t[64]; snprintf(t, sizeof t, "PS3_NET_LAN=%s:%u", six == 2 ? "::1" : six ? "localhost" : "127.0.0.1", V.port); _putenv(t); _putenv("PS3_NET_BIND=127.0.0.1"); _putenv(six ? "PS3_NET_V6=1" : "PS3_NET_V6="); _putenv("PS3_TITLE_ID=TEST00001"); _putenv("PS3_NP_ONLINE_ID=Axel"); _putenv(talk ? "PS3_NET_LOG=1" : "PS3_NET_LOG=");
    np_vlan_handlers(title_in); CloseHandle(CreateThread(NULL, 0, around, NULL, 0, NULL));
}
static void play(int n) { world(n, 1, 0); np_vlan_on(); until(np_vlan_state() == NP_VLAN_JOINED && V.game.fam, 3000); check(np_vlan_state() == NP_VLAN_JOINED && V.game.fam, "not on the server"); }

/* ---- the tests ---- */

static void t_basics(void)
{
    uint8_t ip[4], b[NP_DATA_MAX + 8] = { 0 }; np_vlan_quality_t r; world(2, 0, 0); np_vlan_ip(ip, 0); check(ip[2] == 254 && ip[3] == 1, "address before the start"); check(!np_vlan_send(ip, FROM, TO, b, 10) && !np_vlan_quality(ip, &r) && r.bars == -1, "sent before the start"); np_vlan_look(ip); np_vlan_set_host(ip);
    double t = ms(); check(np_vlan_on() == 1 && ms() - t < 500, "start: %.0f ms", ms() - t); check(np_vlan_state() == NP_VLAN_CONNECTING, "state %d at the start", np_vlan_state());
    t = ms(); np_vlan_ip(ip, 8000); check(ip[0] == 10 && ip[1] == 77 && ip[2] == 254 && ip[3] == 1 && np_vlan_state() == NP_VLAN_NO_SERVER && ms() - t < 6000, "without a server: %u.%u.%u.%u, state %d after %.0f ms", ip[0], ip[1], ip[2], ip[3], np_vlan_state(), ms() - t); check(!np_vlan_send(ip_of(1), FROM, TO, b, 10), "sent without a server");
    server(1); t = ms(); until(np_vlan_state() == NP_VLAN_JOINED, 8000); const double back = ms() - t; check(np_vlan_state() == NP_VLAN_JOINED && back < 6500, "state %d %.0f ms after the server came", np_vlan_state(), back);
    np_vlan_ip(ip, 0); check(ip[2] == 3 && ip[3] == 4, "address %u.%u", ip[2], ip[3]); check(!strcmp(V.name, "Axel") && !strcmp(V.title, "TEST00001") && !strcmp(V.version, "test 1"), "hello from \"%s\" with \"%s\", \"%s\"", V.name, V.title, V.version); check(!V.old_user && !V.wish[0], "a ticket at the first time"); check(!doors, "asked the router for a server in this PC");
    until(V.game.fam && V.selfs && s_np.seen.fam, 1000); check(V.game.fam == 4 && V.game.port == s_here && s_np.seen.port == s_here, "UDP port %u, seen as %u", s_here, s_np.seen.port);
    /* what it takes and what not */
    const uint8_t all[4] = { 255, 255, 255, 255 }, far_[4] = { 8, 8, 8, 8 }, up[4] = { 239, 255, 255, 250 }, nobody[4] = { 10, 77, 9, 9 };
    check(!np_vlan_send(ip_of(1), FROM, TO, b, NP_DATA_MAX + 1), "too long"); check(np_vlan_send(all, FROM, TO, b, 6) == 1 && np_vlan_send(all, FROM, TO, b, 1200) == 1, "a broadcast that means nothing"); check(!np_vlan_send(far_, FROM, TO, b, 10), "to the internet"); check(!np_vlan_send(up, FROM, TO, b, 10), "multicast"); check(!np_vlan_send(ip, FROM, TO, b, 10), "to itself");
    /* the first packet, there and back */
    t = ms(); check(say_to(1, 100) == 1, "not taken"); until(O[0].got[0] == 1, 2000); const double first = O[0].first - t; check(O[0].got[0] == 1 && first < 200, "first packet after %.1f ms", first); hear_from(1, NP_DATA_MAX); until(T[1].got == 1, 1000); check(T[1].got == 1, "no answer"); check(say_to(1, NP_DATA_MAX) == 1 && say_to(1, 3) == 1, "largest and smallest"); until(O[0].got[0] == 3, 1000); check(O[0].got[0] == 3, "largest and smallest: %u", O[0].got[0]);
    /* the other one asks first; many at once before the way is there */
    for (int i = 0; i < 20; i++) hear_from(2, 200); until(T[2].got == 20, 2000); check(T[2].got == 20 && q(2).state == 2, "%u of 20, state %d", T[2].got, q(2).state);
    np_vlan_send(nobody, FROM, TO, b, 10); until((np_vlan_quality(nobody, &r), r.state == 4), 1000); check(r.state == 4 && r.bars == 0, "an address nobody has: state %d, %d bars", r.state, r.bars); talk_for(1500, 6, 15); Sleep(50);
    settle(6); check(q(1).state == 2 && q(1).bars == 5 && q(1).rtt_ms <= 2 && !q(1).loss_pm, "state %d, %d bars, %d ms, %d lost", q(1).state, q(1).bars, q(1).rtt_ms, q(1).loss_pm); check(!lost_to(1) && !lost_to(2) && !lost_from(1) && !lost_from(2) && !T[1].twice && !O[0].twice[0] && !T[0].bad && !O[0].bad && !O[1].bad, "lost %d %d %d %d, twice %u %u, bad %u %u %u", lost_to(1), lost_to(2), lost_from(1), lost_from(2), T[1].twice, O[0].twice[0], T[0].bad, O[0].bad, O[1].bad);
    /* a door in the router */
    const uint8_t out_[4] = { 9, 9, 9, 9 }, none[4] = { 0 }, inner[4] = { 192, 168, 1, 1 }; int k = V.selfs; door(out_, 1234); until(V.selfs > k, 500); check(V.selfs == k + 1 && V.self[1] == 1 && !memcmp(V.self + 2, out_, 4) && g16(V.self + 6) == 1234, "a door: %d reports, kind %u", V.selfs - k, V.self[1]);
    k = V.selfs; door(none, 1235); until(V.selfs > k, 500); check(V.self[1] == 1 && V.self[2] == 127 && g16(V.self + 6) == 1235, "a door whose address the router does not know"); k = V.selfs; door(inner, 1236); until(V.selfs > k, 500); check(V.selfs == k + 1 && V.self[1] == 0, "a door that leads nowhere: kind %u", V.self[1]);
    Sleep(300); k = V.selfs; const int pr = V.probes; ground(NULL, NULL, MibAddInstance); Sleep(700); check(V.selfs == k && V.conns == 1 && V.probes > pr, "Windows says \"addresses\" and nothing is new: %d reports, %d connections, %d probes", V.selfs - k, V.conns, V.probes - pr);
    check(V.proved[0] > 1 && V.unproved[0] == 1, "%d probes with the server's word, %d without", V.proved[0], V.unproved[0]);      /* it comes back at once, and with every probe after that */
    /* the end */
    t = ms(); np_vlan_stop(); check(ms() - t < 100 && doors_shut == 1, "stop: %.0f ms", ms() - t); until(!O[0].n->nup && !O[1].n->nup, 200); check(!O[0].n->nup && !O[1].n->nup, "they do not know that we left"); check(!say_to(1, 10), "sent after the end"); np_vlan_stop(); check(!crowd, "two calls of the title at once");
    printf("  on the server %.1f s after it came up; the first packet to somebody new arrives after %.1f ms\n", back / 1000, first);
}
/* Somebody who knows where we are writes the server's address onto his datagrams: "I see you at 9.9.1.1", "at 9.9.1.2", ... We would connect anew each time, until the server lets nobody in from here, and write a line for each. An older server's answers count, as long as it has not said a word. */
static void t_forged(void)
{
    play(1); say_to(1, 100); until(q(1).state == 2, 2000); Sleep(300); const np_addr was = s_np.seen; const int c = V.conns, se = V.selfs; struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons(s_here);
    for (int i = 0; i < 3000; i++) { uint8_t r[32] = "PSNR\x81"; r[5] = r[6] = 9; p32(p32(p16(p16(r + 7, (uint32_t)i + 257), 5000), dice()), dice()); sendto(V.u, (const char*)r, i % 3 ? i % 3 == 1 ? 19 : 11 : 15, 0, (struct sockaddr*)&a, sizeof a); if (i % 10 == 0) Sleep(1); }
    Sleep(1500); check(!memcmp(&was, &s_np.seen, sizeof was) && V.conns == c && V.selfs == se, "forged answers: we are at port %u, was %u; %d new connections, %d reports", s_np.seen.port, was.port, V.conns - c, V.selfs - se); check(np_vlan_state() == NP_VLAN_JOINED && q(1).state == 2, "states %d %d", np_vlan_state(), q(1).state);
    V.old = 1; InterlockedExchange(&s_again, 1); SetEvent(s_ctl); until(V.conns > c && np_vlan_state() == NP_VLAN_JOINED, 9000); s_heard[0] = 0; until(s_heard[0], 6000); check(s_heard[0] && s_np.seen.port == s_here, "an older server's answer means nothing to us"); printf("  3000 answers with a forged sender: no effect\n");
}
/* Whatever he calls himself, the server takes it. */
static void t_name(void)
{
    static const char* const N[][2] = { { "Axel", "Axel" }, { "x-Y_9", "x-Y_9" }, { "007Bond", "P007Bond" }, { "_x_", "P_x_" }, { "-1-", "P-1-" }, { "Sweet Tooth", "SweetTooth" }, { "J\xC3\xBCrgen", "Jrgen" }, { "abcdefghijklmnopqrst", "abcdefghijklmnop" }, { "1234567890123456", "P123456789012345" }, { "Jo", "Player" }, { "9", "Player" }, { "", "Player" }, { "\xE2\x98\xA0", "Player" }, { "<b>", "Player" } }; const int c = (int)(sizeof N / sizeof *N);
    for (int i = 0; i < c; i++) { char n[17]; memset(n, 'x', sizeof n); fit(n, N[i][0]); check(!strcmp(n, N[i][1]) && name_ok(n), "\"%s\" becomes \"%s\"", N[i][0], n); }
    int bad = 0; for (int i = 0; i < 200000; i++) { char r[41], n[17]; const int l = (int)(dice() % 41u); for (int k = 0; k < l; k++) r[k] = (char)(i & 1 ? 1 + dice() % 255u : 33 + dice() % 94u); r[l < 40 ? l : 40] = 0; memset(n, 'x', sizeof n); fit(n, r); if (!name_ok(n)) { bad++; if (bad < 4) printf("  \"%s\" becomes \"%s\"\n", r, n); } } check(!bad, "%d names the server would refuse", bad);
    world(1, 1, 0); _putenv("PS3_NP_ONLINE_ID=007Bond"); np_vlan_on(); until(np_vlan_state() != NP_VLAN_CONNECTING, 3000); check(np_vlan_state() == NP_VLAN_JOINED && !strcmp(V.name, "P007Bond") && V.hellos == 1, "state %d as \"%s\" after %d tries", np_vlan_state(), V.name, V.hellos); say_to(1, 50); until(O[0].got[0] == 1, 1000); check(O[0].got[0] == 1, "nothing arrives"); printf("  %d names by hand, 200000 at random: all as the server wants them\n", c);
}
/* What it tells about the PC's own addresses, and when. */
static const char* told(void) { static char t[400]; size_t l = 0; t[0] = 0; for (int i = 0, at = 1; i < V.self[0] && at + 7 <= V.self_n; i++) { l += (size_t)snprintf(t + l, sizeof t - l, "%s%u:%u.%u.%u.%u", i ? " " : "", V.self[at], V.self[at + 1], V.self[at + 2], V.self[at + 3], V.self[at + 4]); check(g16(V.self + at + 5) == s_here, "port"); at += 7; } return t; }
static void t_ground(void)
{
    static const struct { const char* cards, * want; } NET[] = {
        { "192.168.1.5g 172.20.0.1 10.0.0.9gd 8.8.4.4g 10.1.1.1g", "0:192.168.1.5 0:10.1.1.1 0:172.20.0.1 0:127.0.0.1" },      /* those with a router first; switched off or public: not told */
        { "10.0.0.1 10.0.0.2 10.0.0.3g 10.0.0.4 10.0.0.5 10.0.0.6 10.0.0.7g 10.0.0.8", "0:10.0.0.3 0:10.0.0.7 0:10.0.0.1 0:10.0.0.2 0:10.0.0.4 0:127.0.0.1" }, { "192.168.43.7g", "0:192.168.43.7 0:127.0.0.1" }, { "", "0:127.0.0.1" } };
    cards = ""; play(1); until(V.selfs, 500); check(V.selfs == 1 && !strcmp(told(), "0:127.0.0.1"), "without any network card: %s", told()); say_to(1, 60); until(q(1).state == 2, 1000); double worst = 0;
    for (int i = 0; i < 4; i++) {
        const int n = V.selfs; cards = NET[i].cards; const double t = ms(); for (int k = 0; k < 10; k++) { ground(NULL, NULL, MibAddInstance); talk_for(16, 2, 16); } while (V.selfs == n && ms() - t < 2000) talk_for(16, 2, 16); const double d = ms() - t; if (d > worst) worst = d; talk_for(700, 2, 16); check(V.selfs == n + 1 && d < 900, "%d reports after %.0f ms", V.selfs - n, d); check(!strcmp(told(), NET[i].want), "network %d: \"%s\" instead of \"%s\"", i, told(), NET[i].want); }
    Sleep(50); settle(2); check(V.conns == 1, "%d connections", V.conns); check(!lost_to(1) && !lost_from(1) && q(1).state == 2, "lost %d %d", lost_to(1), lost_from(1)); printf("  no card at all, then four other networks: told once each, after %.0f ms at most (Windows announces each ten times); the match loses nothing\n", worst);
}
/* The list of rooms: ours in it, the others' out of it. */
static void in_page(int i, uint32_t ip, const uint8_t* b, uint32_t n) { uint8_t* p = V.page[i] + V.page_n[i]; if (!V.page_n[i]) p++; p32(p, ip); p16(p + 4, n); memcpy(p + 6, b, n); V.page_n[i] = (int)(p + 6 + n - V.page[i]); }
static int is_there(int i, uint32_t ip, int k, uint32_t n) { uint8_t b[ROOM]; if (i >= R.n || i >= 64 || R.r[i].len != n) return 0; room_(b, k, n); p32(b + 112, ip); return g32(R.r[i].ip) == ip && !memcmp(R.r[i].b, b, n); }
static void t_rooms(void)
{
    const uint8_t all[4] = { 255, 255, 255, 255 }, net_[4] = { 10, 77, 3, 255 }; uint8_t b[ROOM + 8], me[4]; const uint32_t IP = 10u << 24 | 77u << 16 | 0x0800u;
    /* thirteen rooms fill a frame; then the smallest and the largest between some that are none: another network, a length inside that does not fit, a search, half an answer; the last ends too early */
    world(1, 0, 0); for (int i = 0; i < 13; i++) in_page(0, IP + (uint32_t)i, b, room_(b, i + 1, 300)); check(V.page_n[0] == 1 + 13 * 306, "%d bytes", V.page_n[0]);
    in_page(1, IP + (1u << 16), b, room_(b, 20, 300)); in_page(1, IP + 20, b, room_(b, 21, 177)); room_(b, 22, 300); b[174]++; in_page(1, IP + 22, b, 300); in_page(1, IP + 23, b, search_(b, 9)); in_page(1, IP + 24, b, room_(b, 24, 176)); in_page(1, IP + 25, b, 0); in_page(1, IP + 21, b, room_(b, 26, ROOM));
    in_page(2, IP + 30, b, room_(b, 30, 300)); in_page(2, IP + 31, b, room_(b, 31, 300)); V.page_n[2] -= 5; V.page[2][0] = 1;
    /* the title looks for rooms before there is a server: it gets the list as soon as there is one */
    #define LISTED(x) np_vlan_listed((const uint8_t[4]) { 10, 77, (uint8_t)((IP + (x)) >> 8), (uint8_t)(IP + (x)) })
    np_vlan_on(); check(np_vlan_send(all, FROM, TO, b, search_(b, 7)) == 1, "a search is not taken"); Sleep(300); check(LISTED(0) == -1, "a list before there is a server"); server(1); until(np_vlan_lists(), 8000); check(V.looks == 1 && np_vlan_lists() == 1 && R.n == 16, "%d questions, %u lists, %d rooms", V.looks, np_vlan_lists(), R.n);
    for (int i = 0; i < 13; i++) check(is_there(i, IP + (uint32_t)i, i + 1, 300), "room %d", i); check(is_there(13, IP + 20, 21, 177) && is_there(14, IP + 21, 26, ROOM) && is_there(15, IP + 30, 30, 300), "the rooms behind");
    check(LISTED(0) == 1 && LISTED(12) == 1 && LISTED(21) == 1 && LISTED(30) == 1 && !LISTED(13) && !LISTED(22) && !LISTED(31) && np_vlan_listed((const uint8_t[4]) { 192, 168, 0, 1 }) == -1, "whose room is in the list");
    /* one list for each search, at most one a second, and the last search is never forgotten */
    Sleep(1100); R.n = 0; double t = ms(); np_vlan_send(net_, FROM, TO, b, search_(b, 7)); until(np_vlan_lists() == 2, 500); const double fast = ms() - t; check(np_vlan_lists() == 2 && R.n == 16, "%u lists, %d rooms", np_vlan_lists(), R.n); for (int i = 0; i < 12 && ms() - t < 800; i++) { np_vlan_send(all, FROM, TO, b, search_(b, 7)); Sleep(40); } until(np_vlan_lists() == 3, 1000); check(np_vlan_lists() == 3 && ms() - t > 990 && ms() - t < 1500, "%u lists after %.0f ms", np_vlan_lists(), ms() - t); Sleep(1300); check(V.looks == 3, "%d questions", V.looks);
    V.page_n[0] = 1 + 12 * 306; np_vlan_send(all, FROM, TO, b, search_(b, 7)); until(np_vlan_lists() == 4, 500); check(LISTED(11) == 1 && !LISTED(12) && LISTED(30) == 1, "a room that is gone: %d", LISTED(12)); V.page_n[0] = 1 + 13 * 306;
    /* a program that never says who the host is: its title is asked all the same, and its room is at the server as long as it answers */
    check(R.asked && !V.sets, "no room: asked %d times, told %d", R.asked, V.sets); R.own_n = room_(R.own, 50, 300); until(V.sets, 1500); check(V.sets == 1 && V.set_n == 300, "a room nobody spoke of: %d times, %d bytes", V.sets, V.set_n);
    R.silent = 1; t = ms(); until(!V.set_n, 7000); check(V.sets == 2 && !V.set_n && ms() - t > 3900 && ms() - t < 5300, "its title is silent: %d times, %d bytes after %.0f ms", V.sets, V.set_n, ms() - t); R.silent = 0;
    /* one that does say it: nobody asks the title before it has a room; then it is at the server at once */
    np_vlan_set_host(NULL); Sleep(50); R.asked = 0; Sleep(1200); check(!R.asked && V.sets == 2, "asked %d times, told %d", R.asked, V.sets); V.sets = 0; np_vlan_ip(me, 0); t = ms(); np_vlan_set_host(me); until(V.sets, 500); const double up = V.set_at - t; check(V.sets == 1 && V.set_n == 300 && !memcmp(V.set, R.own, 300) && up < 50, "%d rooms, %d bytes, after %.0f ms", V.sets, V.set_n, up);
    t = V.set_at; until(V.sets == 2, 6000); check(V.set_at - t > 4950 && V.set_at - t < 5300 && R.asked >= 5 && R.asked <= 7, "again after %.0f ms, the title was asked %d times", V.set_at - t, R.asked);      /* nothing new: every 5 s */
    t = V.set_at; R.own[299]++; until(V.sets == 3, 3000); check(V.set_at - t > 1950 && V.set_at - t < 2300 && V.set[299] == 51, "something new after %.0f ms", V.set_at - t);
    t = V.set_at; R.silent = 1; R.own[299]++; until(V.sets == 4, 6000); check(V.set_n == 300 && V.set[299] == 51, "while it loads: %d bytes", V.set_n); R.silent = 0;
    /* the server is gone for a moment; the room is closed; somebody else is the host */
    int n = V.sets; EnterCriticalSection(&L); hang_up(); LeaveCriticalSection(&L); until(V.sets > n, 3000); check(V.sets == n + 1 && V.set_n == 300 && V.joins == 2, "after a break: %d rooms, %d bytes, %d joins", V.sets - n, V.set_n, V.joins); check(LISTED(12) == -1 && LISTED(11) == 1, "the server has just come back: %d", LISTED(12)); double back = ms(); until(V.set[299] == 52, 3000);
    /* it breaks when the list opens, and between the question and the answer: the list comes with the new login */
    double late = 0; V.page_n[0] = 1 + 12 * 306; for (int k = 0; k < 6; k++) {
        const uint32_t l = np_vlan_lists(); const int j = V.joins, was = V.looks; EnterCriticalSection(&L); if (k & 1) V.snap = 1; else hang_up(); LeaveCriticalSection(&L); if (!(k & 1)) until(!s_np.online, 1000); R.n = 0; np_vlan_send(all, FROM, TO, b, search_(b, 7)); t = ms();
        until(np_vlan_lists() > l, 4000); back = ms(); if (back - t > late) late = back - t; Sleep(1200); check(np_vlan_lists() == l + 1 && R.n == 15 && V.joins == j + 1 && V.looks == was + 1 + (k & 1), "a break: %u lists, %d rooms, %d logins, %d questions", np_vlan_lists() - l, R.n, V.joins - j, V.looks - was); }
    n = V.sets; t = ms(); np_vlan_set_host(NULL); until(V.sets > n, 500); check(V.sets == n + 1 && !V.set_n && V.set_at - t < 50, "closed: %d bytes after %.0f ms", V.set_n, V.set_at - t); n = R.asked; Sleep(1200); check(R.asked == n && !s_room.len, "a closed room: asked %d times", R.asked - n);
    np_vlan_set_host(me); until(V.set_n == 300, 1500); check(V.set_n == 300, "open again"); np_vlan_set_host(ip_of(1)); until(!V.set_n, 500); check(!V.set_n, "somebody else is the host");
    np_vlan_set_host(me); until(V.set_n == 300, 1500); n = V.sets; EnterCriticalSection(&L); hang_up(); LeaveCriticalSection(&L); until(!s_np.online, 1000); np_vlan_set_host(NULL); until(V.sets > n, 3000); back = ms(); check(V.sets == n + 1 && !V.set_n, "closed while there was no connection: %d times, %d bytes", V.sets - n, V.set_n);
    while (ms() - back < 7000) Sleep(10); check(LISTED(12) == -1, "8 s are not over"); while (ms() - back < 8300) Sleep(10); check(!LISTED(12) && LISTED(11) == 1, "8 s after the server came back: %d", LISTED(12));
    /* a player who is no server says he knows rooms, or asks for ours: the title does not hear it; what else he says it does */
    say_to(1, 60); until(q(1).state == 2 && O[0].got[0], 1000); R.n = 0; n = R.asked; const uint16_t p[4] = { 10029, 1, 10030, 2 }; EnterCriticalSection(&L); np_net_send(O[0].n, clock_us(), (uint16_t)g16(V.ip + 2), p, b, room_(b, 60, 300)); np_net_send(O[0].n, clock_us(), (uint16_t)g16(V.ip + 2), p, b, search_(b, 60)); LeaveCriticalSection(&L); hear_from(1, 100); until(T[1].got, 500); Sleep(20); check(T[1].got == 1 && !R.n && R.asked == n, "%u packets, %d rooms, asked %d times", T[1].got, R.n, R.asked - n);
    /* nothing gets out over UDP, a room cannot be reached; then it does: the next search finds that out, and he is tried again at once */
    const uint8_t far_[4] = { 10, 77, 8, 5 }; np_vlan_quality_t f; EnterCriticalSection(&L); V.deaf = 1; LeaveCriticalSection(&L); t = ms(); while (ms() - t < 12600) { np_vlan_look(far_); Sleep(200); } check(np_vlan_quality(far_, &f) && f.state == 4, "a way to somebody who is not there: %d", f.state);
    n = V.meets; EnterCriticalSection(&L); V.deaf = 0; LeaveCriticalSection(&L); Sleep(300); check(V.meets == n, "asked again before anything has changed"); t = ms(); np_vlan_send(all, FROM, TO, b, search_(b, 7)); until(V.meets > n, 1000); const double again = ms() - t; check(V.meets == n + 1 && again < 60, "%d questions after %.0f ms", V.meets - n, again);
    Sleep(100); check(!V.casts && !T[0].bad && !crowd, "%d broadcasts, %u strange packets", V.casts, T[0].bad); printf("  a list %.0f ms after the search, our room at the server %.0f ms after it is there; when the connection breaks at that moment, the list %.0f ms later at most\n", fast, up, late);
}
/* The program's own packets beside the title's. */
static struct { uint32_t got, twice, bad; uint8_t seen[4096]; } side[2];      /* what arrived at O[0]; at the game */
static uint32_t side_make(uint8_t* b, uint32_t no, uint32_t len) { p32(b, no); for (uint32_t k = 4; k < len; k++) b[k] = (uint8_t)(no * 5 + k); return len; }
static void side_in(int at, const uint8_t* b, uint32_t len) { const uint32_t no = len < 6 ? 9999 : g32(b); int ok = no < 4096 && len == 6 + no * 7 % 1195; for (uint32_t k = 4; ok && k < len; k++) ok = b[k] == (uint8_t)(no * 5 + k); if (!ok) side[at].bad++; else if (side[at].seen[no]++) side[at].twice++; else side[at].got++; }
static void side_here(const uint8_t ip[4], const void* d, uint32_t len) { if (InterlockedIncrement(&inside) > 1) crowd = 1; if (g16(ip + 2) != O[0].ip || ip[0] != 10 || ip[1] != 77) side[1].bad++; else side_in(1, d, len); InterlockedDecrement(&inside); }
static int side_from(uint32_t no) { uint8_t b[1300]; const uint32_t l = side_make(b, no, 6 + no * 7 % 1195); EnterCriticalSection(&L); const int r = np_net_side(O[0].n, clock_us(), (uint16_t)g16(V.ip + 2), b, l); LeaveCriticalSection(&L); return r; }
static void t_side(void)
{
    play(1); uint8_t b[1300]; const uint8_t me[4] = { 10, 77, 3, 4 }, nobody[4] = { 10, 77, 9, 9 }, out_[4] = { 8, 8, 8, 8 }, all[4] = { 255, 255, 255, 255 }; side_make(b, 1, 1300); const int m = V.meets; check(!np_vlan_side(ip_of(1), b, 100) && !np_vlan_quality(ip_of(1), &(np_vlan_quality_t){ 0 }) && V.meets == m, "without a connection");
    say_to(1, 60); until(q(1).state == 2 && O[0].n->nup, 1000); for (uint32_t i = 0; i < 20; i++) side_from(4000 + i); Sleep(50); check(!side[1].got && !side[1].bad && !T[0].bad, "nobody wants them, and somebody got one"); np_vlan_side_to(NP_VLAN_SHARE, side_here); int no_ = 0;
    for (uint32_t i = 0; i < 3000; i++) { no_ += !np_vlan_side(ip_of(1), b, side_make(b, i, 6 + i * 7 % 1195)); no_ += !side_from(i); if (i % 10 == 9) talk_for(8, 2, 8); } Sleep(50); until(side[0].got + side[1].got == 6000, 500); settle(2); check(!no_, "%d did not go out", no_);
    for (int i = 0; i < 2; i++) check(side[i].got == 3000 && !side[i].twice && !side[i].bad, "%s: %u of 3000, %u twice, %u wrong", i ? "here" : "there", side[i].got, side[i].twice, side[i].bad); check(!lost_to(1) && !lost_from(1) && !T[0].bad && !O[0].bad && !crowd && !q(1).loss_pm && q(1).bars == 5, "the title's: lost %d and %d, bad %u and %u, %d per thousand", lost_to(1), lost_from(1), T[0].bad, O[0].bad, q(1).loss_pm);
    check(!np_vlan_side(ip_of(1), b, 5) && !np_vlan_side(ip_of(1), b, 1201) && !np_vlan_side(nobody, b, 100) && !np_vlan_side(me, b, 100) && !np_vlan_side(out_, b, 100) && !np_vlan_side(all, b, 100), "too short, too long, to nobody, to itself, to the internet or to all"); np_vlan_side_to(NP_VLAN_SHARE, NULL); side_from(4050); Sleep(30); check(side[1].got == 3000 && !side[1].bad, "after the handler has gone"); np_vlan_stop(); check(!np_vlan_side(ip_of(1), b, 100), "after the end");
    printf("  3000 of the program's own packets each way, 6 to 1200 bytes, beside %u of the title's: all there, once\n", (unsigned)(next[1] + O[0].sent[0]));
}
/* Each letter has a handler of its own; the door is for the title's packets only. */
static struct { int n; uint8_t from[4], b[64]; uint32_t len; } heard[5];
static void letter_in(int k, const uint8_t ip[4], const void* d, uint32_t len) { memcpy(heard[k].from, ip, 4); memcpy(heard[k].b, d, len < 64 ? len : 64); heard[k].len = len; heard[k].n++; }
static void in_share(const uint8_t ip[4], const void* d, uint32_t len) { letter_in(0, ip, d, len); }
static void in_voice(const uint8_t ip[4], const void* d, uint32_t len) { letter_in(1, ip, d, len); }
static void in_door(const uint8_t ip[4], const void* d, uint32_t len) { letter_in(2, ip, d, len); }
static void in_join(const uint8_t ip[4], const void* d, uint32_t len) { letter_in(3, ip, d, len); }
static void in_watch(const uint8_t ip[4], const void* d, uint32_t len) { letter_in(4, ip, d, len); }
static void letter_from(uint8_t letter) { uint8_t b[24]; memset(np_side_head(b, letter, 3, 9, 0x01020304u), letter, 16); EnterCriticalSection(&L); np_net_side(O[0].n, clock_us(), (uint16_t)g16(V.ip + 2), b, sizeof b); LeaveCriticalSection(&L); }
static uint32_t heard_now(int i) { const uint32_t was = T[i].got; for (int k = 0; k < 5; k++) { hear_from(i, 60); Sleep(2); } for (const double t = ms(); T[i].got < was + 5 && ms() - t < 150;) Sleep(1); return T[i].got - was; }
static void t_door(void)
{
    static const uint8_t LETTERS[6] = { 1, 'V', 'D', 'J', 'W', 'X' }; static const int GOES[6] = { 0, 1, 2, 3, 4, 0 };
    play(2); say_to(1, 60); say_to(2, 60); until(q(1).state == 2 && q(2).state == 2 && O[0].n->nup && O[1].n->nup, 2000); for (int k = 0; k < 6; k++) letter_from(LETTERS[k]); Sleep(50); for (int k = 0; k < 5; k++) check(!heard[k].n, "letter %d without a handler", k);
    np_vlan_side_to(1, in_share); np_vlan_side_to('V', in_voice); np_vlan_side_to('D', in_door); np_vlan_side_to('J', in_join); np_vlan_side_to('W', in_watch);
    for (int k = 0; k < 6; k++) { const int g = GOES[k], was = heard[g].n; letter_from(LETTERS[k]); until(heard[g].n > was, 500); int all = 0; for (int i = 0; i < 5; i++) all += heard[i].n; check(heard[g].n == was + 1 && all == k + 1 && heard[g].len == 24 && heard[g].b[0] == LETTERS[k] && heard[g].b[1] == NP_SIDE_VERSION && heard[g].b[2] == 3 && heard[g].b[3] == 9 && np_side_ask(heard[g].b) == 0x01020304u && !memcmp(heard[g].from, ip_of(1), 4), "letter %02X", LETTERS[k]); }
    np_vlan_side_to('D', NULL); { const int was = heard[2].n; letter_from('D'); Sleep(40); check(heard[2].n == was, "after the handler has gone"); } np_vlan_side_to('D', in_door);
    const uint16_t one = O[0].ip, two = O[1].ip, both[2] = { one, two }; check(heard_now(1) == 5 && heard_now(2) == 5, "an open door");
    np_vlan_door(1, NULL, 0, NULL, 0); check(!heard_now(1) && !heard_now(2), "a locked room"); { const int was = heard[2].n; letter_from('D'); until(heard[2].n > was, 500); check(heard[2].n == was + 1, "the door's own packets behind a shut door"); }
    { const uint32_t was = O[0].got[0]; say_to(1, 60); until(O[0].got[0] > was, 500); check(O[0].got[0] == was + 1 && q(1).state == 2, "what we send, and the line itself"); }
    np_vlan_door(1, &one, 1, NULL, 0); check(heard_now(1) == 5 && !heard_now(2), "one was let in"); np_vlan_door(1, both, 2, &one, 1); check(!heard_now(1) && heard_now(2) == 5, "thrown out, and he knows the word"); np_vlan_door(0, NULL, 0, &two, 1); check(heard_now(1) == 5 && !heard_now(2), "thrown out of an open room");
    np_vlan_door(0, NULL, 0, NULL, 0); np_vlan_line(1, NULL, 0); check(!heard_now(1) && !heard_now(2), "a line"); np_vlan_line(1, &two, 1); check(!heard_now(1) && heard_now(2) == 5, "his turn"); np_vlan_door(1, NULL, 0, NULL, 0); check(!heard_now(2), "his turn, and not let in"); np_vlan_door(0, NULL, 0, NULL, 0); np_vlan_line(0, NULL, 0); check(heard_now(1) == 5 && heard_now(2) == 5, "open again");
    /* the room's number behind each LOBBY_SET, whom we have thrown out at once */
    uint8_t me[4], number[16]; np_vlan_ip(me, 0); for (int i = 0; i < 16; i++) number[i] = (uint8_t)(i * 9 + 1); R.own_n = room_(R.own, 20, 300); uint8_t b[ROOM]; const uint8_t all[4] = { 255, 255, 255, 255 }; np_vlan_set_host(me); np_vlan_send(all, FROM, TO, b, search_(b, 7)); until(V.set_n == 300, 2500); Sleep(100); check(V.set_n == 300 && !V.doors_, "a room without a number: %d bytes, %d doors", V.set_n, V.doors_);
    double t = ms(); np_vlan_kick(number, NULL, 0); until(V.doors_, 1000); check(V.doors_ == 1 && V.door_n == 17 && !memcmp(V.door, number, 16) && !V.door[16] && ms() - t < 100, "the number: %d times, %d bytes", V.doors_, V.door_n);
    const uint8_t out[2][4] = { { 10, 77, 5, 16 }, { 10, 77, 5, 17 } }; np_vlan_kick(number, out, 2); until(V.doors_ == 2, 1000); check(V.doors_ == 2 && V.door_n == 25 && V.door[16] == 2 && !memcmp(V.door + 17, out, 8), "thrown out: %d times, %d bytes", V.doors_, V.door_n);
    int n = V.sets, d = V.doors_; until(V.sets > n && V.doors_ > d, 6000); check(V.sets == n + 1 && V.doors_ == d + 1 && V.door_n == 25, "all of it again with the room: %d and %d", V.sets - n, V.doors_ - d);
    np_vlan_kick(NULL, NULL, 0); d = V.doors_; n = V.sets; until(V.sets > n, 6000); Sleep(50); check(V.doors_ == d, "a room without a number again"); check(!T[0].bad && !crowd, "strange packets"); printf("  letters, a shut door, a line, the room's number\n");
}
/* What the server says about names, and what we ask it. */
static void t_names(void)
{
    char a[17]; int take = 5; world(2, 1, 0); np_vlan_on(); until(np_vlan_state() == NP_VLAN_JOINED && V.game.fam, 3000); check(np_vlan_name(a) == NP_NAME_OFF && !*a && !strcmp(np_own_name(), "Axel"), "a server without names: %d", np_vlan_name(NULL)); if (V.pcs > 0) check(V.kinds[0] >= 1 && V.kinds[0] <= 3, "kind %d", V.kinds[0]);
    say_to(1, 60); until(q(1).state == 2, 2000); check(!np_vlan_name_of(ip_of(1), a) && !*a, "a name nobody gave");
    EnterCriticalSection(&L); V.names = 2; hang_up(); LeaveCriticalSection(&L); until(np_vlan_name(NULL) == NP_NAME_NEEDED, 4000); check(np_vlan_name(a) == NP_NAME_NEEDED && !*a && !strcmp(np_own_name(), "Axel"), "he needs one: %d", np_vlan_name(NULL)); until(s_state == NP_VLAN_JOINED, 2000); check(np_vlan_name_says(a, &take) == -1, "an answer to nothing");
    int code = -1; np_vlan_name_ask("Taken", 0); until((code = np_vlan_name_says(a, &take)) >= 0, 1000); check(code == 2 && !strcmp(a, "Taken") && !take && V.asks == 1 && np_vlan_name(NULL) == NP_NAME_NEEDED, "taken: %d %s", code, a); check(np_vlan_name_says(a, &take) == -1, "the same answer twice");
    np_vlan_name_ask("Sixteen_letters_", 0); until((code = np_vlan_name_says(a, &take)) >= 0, 1000); check(!code && !strcmp(a, "Sixteen_letters_"), "free: %d %s", code, a); np_vlan_name_ask("Axel_77", 1); until((code = np_vlan_name_says(a, &take)) >= 0, 1000); check(code == 1 && take == 1 && V.takes == 1 && np_vlan_name(a) == NP_NAME_HAS && !strcmp(a, "Axel_77") && !strcmp(np_own_name(), "Axel_77"), "his: %d %s", code, a);
    say_to(2, 60); until(q(2).state == 2, 2000); check(np_vlan_name_of(ip_of(2), a) && !strcmp(a, "Player_2"), "the other one is %s", a); const char* const kept = np_own_name(); EnterCriticalSection(&L); hang_up(); LeaveCriticalSection(&L); until(V.joins == 3 && s_state == NP_VLAN_JOINED, 4000); check(np_vlan_name(a) == NP_NAME_HAS && !strcmp(a, "Axel_77") && kept == np_own_name() && np_vlan_name_of(ip_of(2), a), "after a break");
    EnterCriticalSection(&L); V.refuse = E_ELSEWHERE; hang_up(); LeaveCriticalSection(&L); np_vlan_stop(); until(s_state == NP_VLAN_ELSEWHERE, 4000); check(s_state == NP_VLAN_ELSEWHERE && !strcmp(V.name, "Axel") && np_vlan_name(a) == NP_NAME_HAS, "elsewhere: %d, \"%s\"", (int)s_state, V.name); const int h = V.hellos; Sleep(3000); check(V.hellos == h, "asked again at once"); V.refuse = 0; until(s_state == NP_VLAN_JOINED, 9000); check(s_state == NP_VLAN_JOINED, "and back: %d", (int)s_state); printf("  names: off, needed, taken, his, the other one's, elsewhere\n");
}
/* Who has an aura and a name in colors. A list of n, each `size` bytes; what goes wrong with it: cut = so many bytes less. */
static void honors_make(int form, int n, int size, int cut)
{
    uint8_t* p = V.h; *p++ = (uint8_t)form; p = p32(p, 7); *p++ = (uint8_t)n; *p++ = (uint8_t)size;
    for (int i = 0; i < n && p + size < V.h + sizeof V.h; i++) { memset(p, 0xEE, (size_t)size); memset(p, 0, 16); snprintf((char*)p, 16, i == 2 ? "No name" : i == 3 ? "A2" : "Player_%d", i); if (size >= 44) { p[16] = (uint8_t)(i & 1); p[17] = (uint8_t)i; p[18] = (uint8_t)(i % 7); memset(p + 19, i, 9); memset(p + 28, 0, 16); p[28 + i % 16] = 1; } p += size; }
    V.h_len = (int)(p - V.h) - cut;
}
static void honors_out(int form, int n, int size, int cut) { EnterCriticalSection(&L); honors_make(form, n, size, cut); frame_out(HONORS, 0, V.h, V.h_len); LeaveCriticalSection(&L); }
static int honors_come(uint32_t was) { until(np_vlan_honors_seq() != was, 400); return np_vlan_honors_seq() != was; }
static void t_honors(void)
{
    np_honor_t h[NP_HONORS_MOST]; uint32_t seq = 9; uint8_t off[16] = { 0, 4 }; world(1, 1, 0); check(np_vlan_honors(h, 80, &seq) == -1 && !seq, "before there is a server"); np_vlan_aura_off(off); np_vlan_on();
    until(V.h_asks, 3000); check(V.h_asks == 1 && V.h_ask[0] == 1 && !memcmp(V.h_ask + 1, off, 16), "asked %d times, form %d", V.h_asks, V.h_ask[0]); off[3] = 1; Sleep(100); np_vlan_aura_off(off); Sleep(300); check(V.h_asks == 1 && V.hellos == 1 && np_vlan_honors(h, 80, &seq) == -1 && !seq && np_vlan_state() == NP_VLAN_JOINED, "a server that knows none: asked %d times", V.h_asks);
    /* it becomes a newer one */
    EnterCriticalSection(&L); V.honors = 1; honors_make(1, 2, 44, 0); hang_up(); LeaveCriticalSection(&L); check(honors_come(0) || honors_come(0) || honors_come(0) || honors_come(0), "no list"); int n = np_vlan_honors(h, 80, &seq); check(n == 2 && seq == np_vlan_honors_seq() && !strcmp(h[1].name, "Player_1") && !h[0].aura && h[1].aura == 1 && !h[0].effect && h[1].effect == 1 && h[0].speed == 3 && h[1].speed == 1 && h[1].rgb[2][2] == 1 && h[1].off[1] == 1 && !h[1].off[0], "a list of %d", n);
    check(V.h_asks == 2 && !memcmp(V.h_ask + 1, off, 16), "asked with what he said while nobody listened"); np_vlan_aura_off(off); Sleep(100); check(V.h_asks == 2, "said the same twice"); off[0] = 7; np_vlan_aura_off(off); until(V.h_asks == 3, 500); Sleep(50); check(V.h_asks == 3 && V.h_ask[1] == 7 && seq == np_vlan_honors_seq(), "the same list is no news");
    /* what is not ours to read changes nothing */
    honors_out(2, 5, 44, 0); honors_out(1, 5, 43, 0); honors_out(1, 5, 44, 1); honors_out(1, 81, 44, 0); honors_out(1, 5, 44, 5 * 44 + 1); { EnterCriticalSection(&L); uint8_t none = 1; frame_out(HONORS, 0, &none, 0); LeaveCriticalSection(&L); } Sleep(200); check(seq == np_vlan_honors_seq() && np_vlan_state() == NP_VLAN_JOINED && V.hellos == 2, "rubbish was believed");
    /* longer entries of a later server, two that are no names, effects and speeds it does not know; the longest one of today */
    honors_out(1, 16, 50, 0); check(honors_come(seq), "no longer entries"); n = np_vlan_honors(h, 80, &seq); check(n == 14 && !strcmp(h[2].name, "Player_4") && h[10].effect == 12 && h[11].effect == 1 && h[13].effect == 1 && h[3].speed == 5 && h[4].speed == 3 && h[5].speed == 3 && h[13].rgb[0][0] == 15, "%d of 16", n); check(np_vlan_honors(h, 3, NULL) == 3, "three are enough");
    honors_out(1, 80, 44, 0); check(honors_come(seq), "not the longest"); n = np_vlan_honors(h, 80, &seq); check(n == 78 && !strcmp(h[77].name, "Player_79"), "%d of 80", n);
    /* the line breaks: what it was stays, and is asked anew */
    EnterCriticalSection(&L); hang_up(); LeaveCriticalSection(&L); Sleep(100); check(np_vlan_honors(h, 80, NULL) == 78, "gone with the line"); until(V.h_asks == 4, 4000); Sleep(100); check(V.h_asks == 4 && seq == np_vlan_honors_seq(), "back: asked %d times", V.h_asks);
    honors_out(1, 0, 44, 0); check(honors_come(seq) && np_vlan_honors(h, 80, &seq) == 0, "nobody has one any more"); honors_out(1, 2, 44, 0); check(honors_come(seq), "no list"); np_vlan_honors(h, 80, &seq);
    /* the server is an older one again; he is banned */
    EnterCriticalSection(&L); V.honors = 0; hang_up(); LeaveCriticalSection(&L); until(V.h_asks == 5, 4000); check(honors_come(seq) && np_vlan_honors(h, 80, &seq) == 0, "an older server"); EnterCriticalSection(&L); V.honors = 1; honors_make(1, 2, 44, 0); hang_up(); LeaveCriticalSection(&L); until(V.h_asks == 6, 4000); check(honors_come(seq), "no list"); np_vlan_honors(h, 80, &seq);
    EnterCriticalSection(&L); V.refuse = E_BANNED; V.wants = "cheats"; hang_up(); LeaveCriticalSection(&L); until(np_vlan_state() == NP_VLAN_BANNED, 4000); check(honors_come(seq) && np_vlan_honors(h, 80, NULL) == 0, "banned, and still dressed up");
}
/* The server asks for our files. */
static volatile LONG looked; static void my_files(np_files_t* f) { InterlockedIncrement(&looked); for (int i = 0; i < 8; i++) f->state[i] = (uint8_t)(i & 3); for (int k = 0; k < 5; k++) memset(f->sum[k], 0x10 + k, 32); }
static volatile LONG held; static DWORD WINAPI holds(LPVOID no) { (void)no; AcquireSRWLockExclusive(&s_lock); held = 1; Sleep(400); ReleaseSRWLockExclusive(&s_lock); return 0; }
static void t_files(void)
{
    uint32_t kinds = 7; uint8_t ask[17] = { 1 }; for (int i = 0; i < 16; i++) ask[1 + i] = (uint8_t)(200 + i); play(1); np_vlan_files_again(); Sleep(100); check(!np_vlan_files(&kinds) && !kinds && !V.files, "nobody has asked");
    #define SAY_(p, n) do { EnterCriticalSection(&L); frame_out(FILES_ASK, 0, p, n); LeaveCriticalSection(&L); } while (0)
    SAY_(ask, 17); until(np_vlan_files(NULL) == 3, 500); Sleep(50); check(np_vlan_files(NULL) == 3 && !V.files, "asked, and nobody answers for us"); np_vlan_files_handler(my_files); np_vlan_files_again(); until(V.files, 500); check(V.files == 1 && V.files_n == 201 && V.say[0] == 1 && V.say[1 + 3] == 3 && V.say[1 + 8] == 0x10 && V.say[1 + 8 + 159] == 0x14 && looked == 1, "%d answers of %d bytes", V.files, V.files_n);
    uint8_t p[15 + 24 + 168], h[32]; memcpy(p, "CALYPSO FILES 1", 15); memcpy(p + 15, ask + 1, 16); p32(p32(p + 31, V.user), V.token); memcpy(p + 39, V.say + 1, 168); BCRYPT_ALG_HANDLE sha; BCryptOpenAlgorithmProvider(&sha, BCRYPT_SHA256_ALGORITHM, NULL, 0); BCryptHash(sha, NULL, 0, p, sizeof p, h, 32); check(!memcmp(h, V.say + 169, 32), "the proof");
    { HANDLE h_ = CreateThread(NULL, 0, holds, NULL, 0, NULL); until(held, 1000); const double t0 = ms(); uint32_t k = 9; const int is = np_vlan_files(&k); np_vlan_files_again(); const int st = np_vlan_state(); const double took = ms() - t0; WaitForSingleObject(h_, 2000); CloseHandle(h_);
        check(is == 3 && !k && st == NP_VLAN_JOINED && took < 100, "the thread that looks at the files waited %.0f ms for the network's lock", took); until(V.files == 2, 500); V.files = 1; }      /* it runs with the lowest priority, in matches too: were it in the lock, everybody's packets could wait for it */
    const uint8_t bad[4] = { 3, 0, 5, 1 }, unread[4] = { 3, 0, 8, 2 }, good[1] = { 2 }; SAY_(bad, 4); until(np_vlan_files(NULL) == 1, 500); check(np_vlan_files(&kinds) == 1 && kinds == 5, "changed: %u", kinds); SAY_(unread, 4); until(np_vlan_files(NULL) == 2, 500); check(np_vlan_files(&kinds) == 2 && kinds == 8, "not checked: %u", kinds); SAY_(good, 1); until(!np_vlan_files(NULL), 500); check(!np_vlan_files(&kinds) && !kinds, "good");
    ask[1] = 9; SAY_(ask, 17); until(V.files == 2, 500); check(V.files == 2 && !np_vlan_files(NULL) && memcmp(h, V.say + 169, 32), "asked again: he stays in"); SAY_(bad, 4); until(np_vlan_files(NULL) == 1, 500); EnterCriticalSection(&L); hang_up(); LeaveCriticalSection(&L); until(V.joins == 2 && s_state == NP_VLAN_JOINED, 4000); check(!np_vlan_files(&kinds) && !kinds, "a new connection knows nothing"); np_vlan_files_again(); Sleep(100); check(V.files == 2, "said without a question"); SAY_(good, 0); SAY_(bad, 3); SAY_(ask, 5); Sleep(50); check(np_vlan_files(NULL) == 0 && s_state == NP_VLAN_JOINED, "cut frames"); printf("  files: asked, proved, judged, asked again\n");
}
/* What the game saw of the others in a match: only to a server that asks for it, the whole text, and not lost with the line. */
static void tell_of(int n) { static char b[NP_REPORT_MAX + 1]; for (int i = 0; i < n; i++) b[i] = (char)('a' + (i + n) % 26); np_vlan_report(b, (uint32_t)n); }
static void t_reports(void)
{
    world(1, 1, 0); V.names = 0; np_vlan_on(); until(np_vlan_state() == NP_VLAN_JOINED && V.game.fam, 3000); check(!np_vlan_reports(), "nobody has asked"); tell_of(100); Sleep(100); check(!s_ntold, "kept for a server that does not want it");
    EnterCriticalSection(&L); V.wants_reports = 1; hang_up(); LeaveCriticalSection(&L); until(V.joins == 2 && s_state == NP_VLAN_JOINED, 4000); check(np_vlan_reports(), "it wants them"); tell_of(NP_REPORT_MAX + 1); check(!s_ntold, "too long"); const double t0 = ms();
    for (int i = 0; i < 6; i++) tell_of(NP_REPORT_MAX - i); check(s_ntold == 4, "%d kept", s_ntold); EnterCriticalSection(&L); hang_up(); LeaveCriticalSection(&L); until(V.joins == 3 && s_state == NP_VLAN_JOINED, 4000); until(V.reports == 4, 24000);
    check(V.reports == 4 && !V.report_bad && V.report_n == NP_REPORT_MAX - 5 && !s_ntold, "%d of 4 reports in %.1f s, the last of %d bytes, %d bytes wrong", V.reports, (ms() - t0) / 1000, V.report_n, V.report_bad); check(V.joins == 3 && s_state == NP_VLAN_JOINED, "the line broke");
    EnterCriticalSection(&L); V.wants_reports = 0; hang_up(); LeaveCriticalSection(&L); tell_of(50); until(V.joins == 4 && s_state == NP_VLAN_JOINED, 4000); check(!np_vlan_reports(), "it does not want them any more"); until(!s_ntold, 22000); check(!s_ntold && V.reports == 4, "sent without being asked");
}
static DWORD WINAPI busy(LPVOID stop) { volatile double x = 1; while (!*(volatile LONG*)stop) x *= 1.0000001; return 0; }
static int up_(const void* a, const void* b) { const double x = *(const double*)a, y = *(const double*)b; return (x > y) - (x < y); }
static void t_twice(void)
{
    play(1); say_to(1, 60); until(q(1).state == 2, 1000); talk_for(3000, 2, 64); check(nsecond == 8, "%d second copies on a good line (np_path.c, LONE: the first 8, then none)", nsecond); double p99[2], worst[2], mean[2]; int n[2];
    EnterCriticalSection(&L); O[0].lose = 0.05; LeaveCriticalSection(&L); talk_for(12000, 2, 16); check(s_np.p[0].dup, "5 %% get lost and every packet still goes once"); static LONG stop; const int cores = (int)GetActiveProcessorCount(ALL_PROCESSOR_GROUPS); HANDLE h[256];
    for (int k = 0; k < 2; k++) {      /* a quiet PC, then one with a program on every core */
        if (k) for (int i = 0; i < cores && i < 256; i++) h[i] = CreateThread(NULL, 0, busy, &stop, 0, NULL);
        EnterCriticalSection(&L); nsecond = 0; LeaveCriticalSection(&L); talk_for(10000, 2, 16); EnterCriticalSection(&L); double s = 0; for (int i = 0; i < nsecond; i++) s += second[i].late; qsort(second, (size_t)nsecond, sizeof second[0], up_); n[k] = nsecond; mean[k] = nsecond ? s / nsecond : 0; p99[k] = nsecond ? second[nsecond * 99 / 100].late : 0; worst[k] = nsecond ? second[nsecond - 1].late : 0; const double least_ = nsecond ? second[0].late : 0; LeaveCriticalSection(&L);
        check(n[k] > 550 && mean[k] > 19.5 && mean[k] < 21.5 && p99[k] < 24, "%d second copies, %.2f ms later on average, 99 %% within %.2f, least %.2f, most %.2f", n[k], mean[k], p99[k], least_, worst[k]); }
    stop = 1; WaitForMultipleObjects((DWORD)(cores < 64 ? cores : 64), h, TRUE, 3000); const int l = lost_to(1); check(!T[1].twice && !O[0].twice[0] && !lost_from(1), "twice %u %u", T[1].twice, O[0].twice[0]); printf("  %u of %u datagrams thrown away, %d of %u packets missing in the end\n  the second copy follows after %.2f ms (99 %% within %.2f, worst %.2f), with all %d cores busy after %.2f (99 %% within %.2f, worst %.2f)\n", O[0].lost, (unsigned)ndat, l, next[1], mean[0], p99[0], worst[0], cores, mean[1], p99[1], worst[1]);
}
/* The connection to the server breaks again and again while two play. */
static void t_gone(void)
{
    play(2); talk_for(1000, 6, 16); const DWORD h0 = handles(); double worst = 0, told_ = 0; int n = V.conns;
    for (int k = 0; k < 40; k++) {
        const uint32_t user = V.user, token = V.token; const int j = V.joins, s = V.selfs; EnterCriticalSection(&L); hang_up(); LeaveCriticalSection(&L); const double t = ms(); Sleep(5); check(np_vlan_state() == NP_VLAN_JOINED, "the match sees that the server is gone"); while (V.joins == j && ms() - t < 3000) talk_for(16, 6, 16);
        const double d = ms() - t; if (d > worst) worst = d; check(V.joins == j + 1 && d < 1000, "back after %.0f ms", d); check(V.old_user == user && V.old_token == token && V.wish[2] == 3 && V.wish[3] == 4, "ticket %u, wish %u.%u", V.old_user, V.wish[2], V.wish[3]); const double t3 = ms(); while (V.selfs == s && ms() - t3 < 3000) talk_for(16, 6, 16); check(V.selfs > s, "nothing said about itself"); if (ms() - t3 > told_) told_ = ms() - t3; talk_for(100, 6, 16); }
    const DWORD h1 = handles(); check(h1 <= h0 + 3, "%lu handles, then %lu", h0, h1); check(V.conns == n + 40, "%d connections", V.conns - n);
    /* away for longer: still a match. Then one that hangs in the middle of a frame, one that says nothing at all */
    server(0); talk_for(6000, 6, 16); check(np_vlan_state() == NP_VLAN_JOINED, "state %d", np_vlan_state()); server(1); int j = V.joins; double t = ms(); while (V.joins == j && ms() - t < 9000) talk_for(16, 6, 16); const double back = ms() - t; check(V.joins == j + 1 && back < 6500, "back after %.0f ms", back);
    talk_for(200, 6, 16); Sleep(60); settle(6); check(!lost_to(1) && !lost_to(2) && !lost_from(1) && !lost_from(2), "lost %d %d %d %d", lost_to(1), lost_to(2), lost_from(1), lost_from(2)); check(T[1].gap < O[0].rest + 40 && T[2].gap < O[1].rest + 40, "silent for %.0f and %.0f ms, this program itself for %.0f and %.0f", T[1].gap, T[2].gap, O[0].rest, O[1].rest);
    printf("  40 breaks, back after at most %.0f ms, its addresses told %.0f ms later at most; %u packets to and from two players meanwhile, none lost, longest gap %.0f ms (sent every 16, %.0f at the most); after 6 s without a server back in %.1f s; %lu handles before, %lu after\n", worst, told_, (unsigned)(next[1] + next[2] + O[0].sent[0] + O[1].sent[0]), T[1].gap > T[2].gap ? T[1].gap : T[2].gap, O[0].rest > O[1].rest ? O[0].rest : O[1].rest, back / 1000, h0, h1);
}
/* A server that sends nonsense. */
static void t_ban(void)
{
    char why[641], little[5]; uint32_t left = 9; uint8_t pc[4][16], kind_[4]; const int npc = np_pcid(pc, kind_, 1); check(!np_vlan_ban(why, sizeof why, &left) && !*why && !left, "kept out before anything");
    world(1, 1, 0); V.refuse = E_BANNED; V.left = 3; V.wants = "Che\xC3\xA4ting\nagain"; np_vlan_on(); until(np_vlan_state() == NP_VLAN_BANNED, 3000); const double t = ms();
    check(np_vlan_state() == NP_VLAN_BANNED && np_vlan_ban(why, sizeof why, &left) && !strcmp(why, "Che\xC3\xA4ting again") && left >= 2 && left <= 3, "state %d, %u s, \"%s\"", np_vlan_state(), left, why); check(V.pcs == npc, "%d numbers came, there are %d", V.pcs, npc);
    np_vlan_ban(little, sizeof little, NULL); check(!strcmp(little, "Che"), "cut to \"%s\"", little); V.refuse = 0; ground(NULL, NULL, 0); Sleep(1500); check(V.hellos == 1, "%d tries before the time is over", V.hellos);
    until(np_vlan_state() == NP_VLAN_JOINED, 5000); check(np_vlan_state() == NP_VLAN_JOINED && ms() - t > 2000 && !np_vlan_ban(why, sizeof why, &left) && !*why, "state %d after %.0f ms", np_vlan_state(), ms() - t);
    until(V.game.fam, 3000); say_to(1, 60); until(q(1).state == 2 && O[0].n->nup, 1000); settle(2);
    V.refuse = E_BANNED; V.left = 0; V.wants = ""; EnterCriticalSection(&L); hang_up(); LeaveCriticalSection(&L); talk_for(2500, 2, 16); const int h = V.hellos;
    check(np_vlan_state() == NP_VLAN_JOINED && np_vlan_ban(why, sizeof why, &left) && !*why && !left, "in a match, for good: state %d, %u s, \"%s\"", np_vlan_state(), left, why); Sleep(50); settle(2); check(!lost_to(1) && !lost_from(1), "lost %d %d", lost_to(1), lost_from(1)); talk_for(3000, 2, 16); check(V.hellos == h, "%d tries more", V.hellos - h);
}
static void t_odd(void)
{
    world(1, 1, 0); V.slow = 1; np_vlan_on(); until(np_vlan_state() == NP_VLAN_JOINED, 3000); check(np_vlan_state() == NP_VLAN_JOINED, "a slow server"); say_to(1, 50); until(O[0].got[0] == 1, 2000); check(O[0].got[0] == 1, "a slow meeting"); V.slow = 0; int n = V.conns;
    /* frames nobody knows, empty ones, some that end too early or promise too much: nothing happens */
    EnterCriticalSection(&L); uint8_t b[1024]; for (int i = 0; i < 1024; i++) b[i] = (uint8_t)dice(); frame_out(0xEE, 0, b, 700); frame_out(0x00, 0, b, 0); frame_out(LAN_PEER, 0, b, 0); frame_out(LAN_NOBODY, 0, b, 3);
    for (int i = 0; i < 400; i++) { uint8_t p[300] = { 10, 77, 5, 0x10 }; for (int k = 4; k < 300; k++) p[k] = (uint8_t)dice(); p[0] = i % 7 ? 10 : (uint8_t)dice(); p[20] = i % 5 < 2; if (i % 3) p[3] = (uint8_t)dice(); if (i % 5 == 0) p[21] = 255; if (i % 4 == 0) for (int k = 22; k < 300; k += 7) p[k] = (uint8_t)(i % 8 ? 3 : 1); const int l = (int)(dice() % 300u); if (p[0] == 10 && p[2] == 5 && p[3] == 0x10 && l >= 22) p[3] = 0x77; if (l < 278) frame_out(i % 2 ? LAN_PEER : LAN_NOBODY, 0, p, l); if (i % 20 == 19) { LeaveCriticalSection(&L); Sleep(2); EnterCriticalSection(&L); } } LeaveCriticalSection(&L);
    np_vlan_send((const uint8_t*)"\xFF\xFF\xFF\xFF", FROM, TO, b, search_(b, 7)); Sleep(20); const uint32_t lists = np_vlan_lists(); EnterCriticalSection(&L); for (int i = 0; i < 600; i++) { uint8_t p[2048]; uint32_t l = 1; p[0] = (uint8_t)(i & 1); for (int k = 0; k < 3; k++) { p32(p + l, 10u << 24 | 77u << 16 | (uint32_t)i); const uint32_t m = i % 3 ? 300 : dice() % 600; p16(p + l + 4, m); if (m >= 12 && m <= ROOM) room_(p + l + 6, k, m); for (int j = i % 4; j > 0; j--) p[l + dice() % (6 + m)] = (uint8_t)dice(); l += 6 + m; } frame_out(LOBBIES, 0, p, i % 5 ? (int)l : (int)(dice() % l)); if (i % 20 == 19) { LeaveCriticalSection(&L); Sleep(2); EnterCriticalSection(&L); } } LeaveCriticalSection(&L);
    talk_for(2500, 2, 16); check(np_vlan_lists() - lists > 200 && R.n > 300, "%u lists, %d rooms", np_vlan_lists() - lists, R.n); check(V.conns == n && np_vlan_state() == NP_VLAN_JOINED, "%d new connections", V.conns - n); settle(2); check(!lost_to(1) && !lost_from(1), "lost %d %d", lost_to(1), lost_from(1));
    /* a frame longer than any: the connection is made anew */
    EnterCriticalSection(&L); { uint8_t h[3] = { LAN_PEER, 0xFF, 0xFF }; to_game(h, 3); for (int i = 0; i < 8; i++) to_game(b, 1024); } LeaveCriticalSection(&L); until(V.conns > n && V.joins >= 2, 3000); check(V.conns == n + 1, "a frame of 65535 bytes: %d new connections", V.conns - n); talk_for(300, 2, 16);
    /* one that takes the connection and says nothing: we wait 10 s and try again */
    V.dumb = 1; EnterCriticalSection(&L); hang_up(); LeaveCriticalSection(&L); n = V.conns; const double t = ms(); while (V.conns < n + 2 && ms() - t < 20000) talk_for(100, 2, 20); const double d = V.conns >= n + 2 ? V.at_conn[n + 1] - V.at_conn[n] : 0; check(d > 9000 && d < 16500, "next try after %.0f ms", d);
    static const char* const WHY[4] = { "", "it takes the connection and then says nothing", "it closes the connection without a word", "somebody is there, but does not answer as our server does" };      /* and the log says which of them it is */
    check(s_why && !strcmp(s_why, WHY[1]), "silent: \"%s\"", s_why ? s_why : ""); for (int k = 2; k < 4; k++) { V.dumb = k; EnterCriticalSection(&L); hang_up(); LeaveCriticalSection(&L); const double t1 = ms(); while ((!s_why || strcmp(s_why, WHY[k])) && ms() - t1 < 9000) talk_for(50, 2, 20); check(s_why && !strcmp(s_why, WHY[k]), "%s: \"%s\"", WHY[k], s_why ? s_why : ""); }
    V.dumb = 0; EnterCriticalSection(&L); hang_up(); LeaveCriticalSection(&L);
    n = V.joins; const double t2 = ms(); while (V.joins == n && ms() - t2 < 9000) talk_for(100, 2, 20); check(V.joins == n + 1, "not back"); talk_for(300, 2, 16); Sleep(50); settle(2); check(!lost_to(1) && !lost_from(1), "lost %d %d", lost_to(1), lost_from(1)); check(!T[0].bad, "%u strange packets", T[0].bad); printf("  400 broken frames changed nothing (%ld datagrams to made-up addresses kept in); a silent server is left after %.1f s; %u packets meanwhile, none lost\n", kept_in, d / 1000, (unsigned)(next[1] + O[0].sent[0]));
}
static void t_wrong(void)
{
    world(1, 1, 0); V.refuse = E_VERSION; V.wants = "calypso 9.9"; np_vlan_on(); uint8_t ip[4]; double t = ms(); np_vlan_ip(ip, 5000); check(np_vlan_state() == NP_VLAN_WRONG_VERSION && ms() - t < 1000 && ip[2] == 254, "state %d after %.0f ms", np_vlan_state(), ms() - t); Sleep(3000); check(V.conns == 1, "%d tries with the wrong version", V.conns);
}
/* Refused for some other reason; the name is taken; the server gets a new version during a match. */
static void t_taken(void)
{
    world(1, 1, 0); V.refuse = 3; np_vlan_on(); until(np_vlan_state() == NP_VLAN_NO_SERVER, 1000); check(np_vlan_state() == NP_VLAN_NO_SERVER, "refused: state %d", np_vlan_state()); V.refuse = E_NAME_TAKEN; until(V.hellos >= 3, 6000); V.refuse = 0; until(np_vlan_state() == NP_VLAN_JOINED, 6000); check(np_vlan_state() == NP_VLAN_JOINED && strlen(V.name) >= 7 && !strncmp(V.name, "Axel", 4), "as \"%s\", state %d", V.name, np_vlan_state()); char as[17]; memcpy(as, V.name, 17);
    say_to(1, 50); until(O[0].got[0] == 1, 1000); int n = V.joins; EnterCriticalSection(&L); hang_up(); LeaveCriticalSection(&L); until(V.joins > n, 2000); check(!strcmp(V.name, "Axel"), "as \"%s\" the next time", V.name);
    V.refuse = E_VERSION; EnterCriticalSection(&L); hang_up(); LeaveCriticalSection(&L); talk_for(2000, 2, 16); check(np_vlan_state() == NP_VLAN_JOINED, "another version in the middle of a match: state %d", np_vlan_state()); Sleep(50); settle(2); check(!lost_to(1) && !lost_from(1), "lost %d %d", lost_to(1), lost_from(1));
    EnterCriticalSection(&L); np_net_bye(O[0].n, clock_us()); LeaveCriticalSection(&L); until(np_vlan_state() == NP_VLAN_WRONG_VERSION, 1000); check(np_vlan_state() == NP_VLAN_WRONG_VERSION, "and after it: state %d", np_vlan_state()); printf("  taken: he came as \"%s\"\n", as);
}
static void t_rubbish(void)
{
    play(1); talk_for(500, 2, 16); struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); a.sin_port = htons(s_here); static uint8_t b[65507]; for (int i = 0; i < 65507; i++) b[i] = (uint8_t)dice(); uint16_t p = 0; const SOCKET s = sock(AF_INET, SOCK_DGRAM, &p); int n = 0; const uint32_t txp = s_np.txp;
    for (int k = 0; k < 300; k++) {
        for (int i = 0; i < 100; i++, n++) { const uint32_t l = dice() % 40 == 0 ? dice() % 65508 : dice() % 90; uint8_t* x = b + (l < 60000 ? dice() % 5000 : 0); uint8_t old[24]; memcpy(old, x, 24); switch (dice() % 6) { case 0: x[0] = 0xCA; x[1] = (uint8_t)(dice() % 8 | (dice() & 0x80)); x[2] = 5; x[3] = 0x10; break; case 1: memcpy(x, "PSNR", 4); x[4] = (uint8_t)(dice() % 3 ? 4 : 0x81); x[5] = 10; x[6] = 77; break; case 2: x[0] = 0xCA; break; default: break; } sendto(s, (char*)x, (int)l, 0, (struct sockaddr*)&a, sizeof a); memcpy(x, old, 24); }
        talk_for(8, k % 2 ? 2 : 0, 8); }
    talk_for(300, 2, 16); Sleep(100); settle(2); check(!lost_to(1) && !lost_from(1) && !T[0].bad && !R.n, "lost %d %d, strange %u, rooms %d", lost_to(1), lost_from(1), T[0].bad, R.n); check(q(1).state == 2 && q(1).bars == 5, "state %d, %d bars", q(1).state, q(1).bars); char c[8]; u_long nb = 1; ioctlsocket(s, FIONBIO, &nb); check(recvfrom(s, c, 8, 0, NULL, NULL) < 0, "an answer to rubbish"); (void)txp; printf("  %d datagrams of rubbish: no answer, no loss\n", n);
}
/* Four threads of the title send to three players while those send as well, and a fifth looks at the quality all the time. */
static volatile LONG go_, dice_n[4] /* the next number for each */; static int each = 1500;
static DWORD WINAPI sender(LPVOID u)
{
    const int me = (int)(intptr_t)u; uint8_t b[NP_DATA_MAX]; while (!go_) Sleep(0);
    for (int i = 0; i < each; i++) { for (int o = 1; o <= 3; o++) { const uint32_t num = (uint32_t)InterlockedIncrement(&dice_n[o]) - 1, len = make(b, 0, num, 40 + (num * 37 + (uint32_t)me) % 900); while (!np_vlan_send(ip_of(o), FROM, TO, b, len)) Sleep(1); } if (i % 4 == me) Sleep(1); }
    return 0;
}
static DWORD WINAPI looker(LPVOID u) { (void)u; while (go_ < 2) { np_vlan_quality_t r; for (int i = 1; i <= 3; i++) { np_vlan_quality(ip_of(i), &r); np_vlan_look(ip_of(i)); } uint8_t ip[4]; np_vlan_ip(ip, 0); np_vlan_state(); np_vlan_set_host(ip_of(1 + (int)(GetTickCount() / 50 % 3))); } return 0; }
static void t_threads(void)
{
    play(3); for (int i = 1; i <= 3; i++) { say_to(i, 60); until(q(i).state == 2 && O[i - 1].got[0] && O[i - 1].n->nup, 1000); dice_n[i] = 1; }      /* both ways first: 32 packets can wait for one, and these here come faster than any title's */
    HANDLE h[4]; for (int i = 0; i < 4; i++) h[i] = CreateThread(NULL, 0, sender, (void*)(intptr_t)i, 0, NULL); const HANDLE l = CreateThread(NULL, 0, looker, NULL, 0, NULL); const double t = ms(); go_ = 1; int k = 0; for (; WaitForMultipleObjects(4, h, TRUE, 0) == WAIT_TIMEOUT && k < 8000; k++) { for (int i = 1; i <= 3; i++) hear_from(i, 100); if (k % 4 == 0) Sleep(1); } check(WaitForMultipleObjects(4, h, TRUE, 60000) != WAIT_TIMEOUT, "they do not come to an end"); const double d = ms() - t; go_ = 2; WaitForSingleObject(l, 1000); Sleep(200); int bad = 0, lost = 0, twice_ = 0, back = 0;
    for (int i = 1; i <= 3; i++) { bad += (int)O[i - 1].bad; lost += 1 + 4 * each - (int)O[i - 1].got[0]; twice_ += (int)O[i - 1].twice[0] + (int)T[i].twice; back += lost_from(i); } check(!bad && !T[0].bad && !twice_ && !crowd, "bad %d %u, twice %d, the title called twice at once: %ld", bad, T[0].bad, twice_, crowd); check(lost <= 12 * each / 500 && back <= 3 * k / 500, "lost %d of %d, %d of %d", lost, 12 * each, back, 3 * k); printf("  %d packets out from 4 threads, %d in, in %.1f s: %d and %d missing, none twice\n", 12 * each, 3 * k, d / 1000, lost, back);
}
static void t_six(void)
{
    world(2, 1, 1); if (V.u6 == INVALID_SOCKET) { printf("  no IPv6 on this PC: left out\n"); return; } np_vlan_on(); until(np_vlan_state() == NP_VLAN_JOINED && V.game6.fam, 4000); check(np_vlan_state() == NP_VLAN_JOINED && V.game.fam == 4 && V.game6.fam == 6 && V.game6.port == V.game.port, "state %d, seen %u and %u", np_vlan_state(), V.game.fam, V.game6.fam);
    until(V.selfs >= 2, 1000); int six_ = 0; for (int i = 0, at = 1; i < V.self[0]; i++) { six_ |= V.self[at] == 2 && V.self[at + 16] == 1 && g16(V.self + at + 17) == s_here; at += V.self[at] == 2 ? 19 : 7; } check(six_, "it does not say that it has IPv6"); say_to(1, 100); hear_from(2, 100); until(q(1).state == 2 && q(2).state == 2, 2000); talk_for(2000, 6, 16); Sleep(50); settle(6); const np_meet* m = &s_np.p[0].m[0]; check(q(1).state == 2 && m->live && m->best >= 0 && m->w[m->best].a.fam == 6, "state %d", q(1).state); check(!lost_to(1) && !lost_from(1) && !lost_to(2) && !lost_from(2), "lost %d %d %d %d", lost_to(1), lost_from(1), lost_to(2), lost_from(2)); printf("  %u packets over IPv6, none lost\n", (unsigned)(next[1] + next[2] + O[0].sent[0] + O[1].sent[0]));
}
/* A server that is only there over IPv6, because it has nothing else or because the network has not: login, the list of rooms, connection. */
static void over6(int how)
{
    world(1, 1, how); if (V.l == INVALID_SOCKET || V.u6 == INVALID_SOCKET) { printf("  no IPv6 on this PC: left out\n"); return; } np_vlan_on(); until(np_vlan_state() == NP_VLAN_JOINED && V.game6.fam, 4000); check(np_vlan_state() == NP_VLAN_JOINED && !V.game.fam && V.game6.fam == 6, "state %d, seen %u and %u", np_vlan_state(), V.game.fam, V.game6.fam);
    uint8_t b[ROOM]; const uint8_t all[4] = { 255, 255, 255, 255 }; in_page(0, 10u << 24 | 77u << 16 | 2048u, b, room_(b, 5, 300)); V.page[0][0] = 1; check(np_vlan_send(all, FROM, TO, b, search_(b, 7)) == 1, "not taken"); until(np_vlan_lists(), 1000); check(np_vlan_lists() == 1 && is_there(0, 10u << 24 | 77u << 16 | 2048u, 5, 300) && !V.casts, "%u lists, %d rooms", np_vlan_lists(), R.n); say_to(1, 100); until(q(1).state == 2, 2000); talk_for(1000, 2, 16); Sleep(50); settle(2); check(q(1).state == 2 && !lost_to(1) && !lost_from(1), "state %d, lost %d %d", q(1).state, lost_to(1), lost_from(1)); printf("  no IPv4 to the server: on it, the list of rooms, %u packets with another player\n", (unsigned)(next[1] + O[0].sent[0]));
}
static void t_only6(void) { over6(2); }
static void t_net6(void) { over6(3); }
/* Both threads of np_vlan.c stand still for 12 s, as when the PC sleeps. */
static void t_frozen(void)
{
#ifdef __has_feature
#if __has_feature(address_sanitizer)
    printf("  left out: under the address checker nobody can tell our threads by where they began\n"); return;
#endif
#endif
    play(1); talk_for(1000, 2, 16); const DWORD me = GetCurrentThreadId(), pid = GetCurrentProcessId(); const int n = V.conns; HANDLE h[64]; int k = 0; const HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 e = { sizeof e }; 
    typedef LONG (WINAPI *q_t)(HANDLE, int, PVOID, ULONG, PULONG); const q_t ask = (q_t)(void*)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationThread");      /* where a thread began */
    for (BOOL m = Thread32First(s, &e); m; m = Thread32Next(s, &e)) if (e.th32OwnerProcessID == pid && e.th32ThreadID != me && k < 64) { const HANDLE t = OpenThread(THREAD_ALL_ACCESS, FALSE, e.th32ThreadID); PVOID at = NULL; if (t && ask && !ask(t, 9, &at, sizeof at, NULL) && (at == (PVOID)net || at == (PVOID)keep)) h[k++] = t; else if (t) CloseHandle(t); } CloseHandle(s);
    check(k == 2, "%d threads found", k); for (int i = 0; i < k; i++) SuspendThread(h[i]); Sleep(12000); for (int i = 0; i < k; i++) ResumeThread(h[i]); const double t = ms(); const uint32_t got = T[1].got; while (T[1].got == got && ms() - t < 5000) { hear_from(1, 60); Sleep(5); } const double back = ms() - t; check(back < 1500, "hears again after %.0f ms", back); until(V.conns > n && V.joins > 1, 3000); check(V.conns == n + 1, "%d new connections to the server", V.conns - n); const uint32_t g0 = O[0].got[0]; talk_for(1500, 2, 16); Sleep(50); check(O[0].got[0] - g0 > 85, "%u packets", O[0].got[0] - g0); printf("  12 s frozen: he is heard again %.0f ms later, the server connected anew\n", back);
}

static const struct { const char* name; void (*f)(void); } TESTS[] = { { "basics", t_basics }, { "forged", t_forged }, { "name", t_name }, { "names", t_names }, { "door", t_door }, { "files", t_files }, { "reports", t_reports }, { "honors", t_honors }, { "ground", t_ground }, { "rooms", t_rooms }, { "side", t_side }, { "twice", t_twice }, { "gone", t_gone }, { "odd", t_odd }, { "ban", t_ban }, { "wrong", t_wrong }, { "taken", t_taken }, { "rubbish", t_rubbish }, { "threads", t_threads }, { "six", t_six }, { "only6", t_only6 }, { "net6", t_net6 }, { "frozen", t_frozen } };
int main(int argc, char** argv)
{
    int i = 1; if (i < argc && !strcmp(argv[i], "-v")) { talk = 1; i++; } setvbuf(stdout, NULL, _IONBF, 0);
    if (i < argc) { for (int k = 0; k < (int)(sizeof TESTS / sizeof *TESTS); k++) if (!strcmp(TESTS[k].name, argv[i])) { TESTS[k].f(); printf("  %d checks, %d failed\n", checks, fails); fflush(stdout); exit(fails > 99 ? 99 : fails); } printf("no test %s\n", argv[i]); return 100; }
    int bad = 0; for (int k = 0; k < (int)(sizeof TESTS / sizeof *TESTS); k++) {
        char exe[MAX_PATH], c[MAX_PATH + 64]; GetModuleFileNameA(NULL, exe, sizeof exe); snprintf(c, sizeof c, "\"%s\" %s%s", exe, talk ? "-v " : "", TESTS[k].name); STARTUPINFOA s = { sizeof s }; PROCESS_INFORMATION p; printf("%s\n", TESTS[k].name); if (!CreateProcessA(NULL, c, NULL, NULL, TRUE, 0, NULL, NULL, &s, &p)) { bad++; continue; }
        DWORD r = 1; if (WaitForSingleObject(p.hProcess, 180000)) { printf("  FAILED: it hangs\n"); TerminateProcess(p.hProcess, 1); } else GetExitCodeProcess(p.hProcess, &r); if (r) { bad++; printf("  exit code %lu\n", r); } CloseHandle(p.hProcess); CloseHandle(p.hThread); }
    printf("%d of %d tests failed\n", bad, (int)(sizeof TESTS / sizeof *TESTS)); return bad;
}
