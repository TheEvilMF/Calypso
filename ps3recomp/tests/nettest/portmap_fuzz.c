// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * np_portmap.c against a router that says anything at all. libFuzzer plays the network and the clock: the whole module runs (search, open, keep, close), every packet and
 * every pause comes out of the input, no real socket is opened. Checked besides what the sanitizers see:
 *   nobody but the router is talked to (and the UPnP group, by the search) | our questions keep their form, whatever the router said before
 *   every socket is closed again | everything ends: a bounded number of calls and of (made-up) seconds | what is reported is a port
 *
 *   clang-cl /O1 /MT /std:c17 -fsanitize=address,undefined,fuzzer -fno-sanitize-recover=undefined portmap_fuzz.c /Fe:portmap_fuzz.exe
 *   python portmap_seeds.py corpus ; portmap_fuzz.exe corpus -dict=corpus.dict -max_len=20000 -max_total_time=600
 *   with -DTALK it prints the conversation of an input: portmap_fuzz.exe corpus/upnp
 *
 * Input: how many rounds of the module's life | then for every question to the router one answer: how it comes (see HOW) | length (2) | the bytes; between two rounds one byte: what happens meanwhile.
 */
#define _CRT_SECURE_NO_WARNINGS
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <windows.h>
#include <bcrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static const uint8_t* D; static size_t N, I;
static ULONGLONG T; static unsigned long calls; static int rounds, open_sockets, err, way;
enum { NONE = 1, PIECES = 2, STAYS = 4, NOBODY = 8, STRANGER = 16, LATE = 32, SECONDS = 64, MORE = 128 };     /* HOW: no answer | in small pieces | does not hang up | nobody is there | from another device | 300 ms | 3 s later | the same again without an end (UDP: another packet behind it) */
static struct { int used, stream, asked, how; const uint8_t* b; int n, at; ULONGLONG when; } S[64];
static const uint8_t GW[4] = { 192, 168, 0, 1 }, ME[4] = { 192, 168, 0, 66 };

#ifdef TALK
#define SHOW(...) fprintf(stderr, __VA_ARGS__)
#else
#define SHOW(...) ((void)0)
#endif

static void die(const char* what) { fprintf(stderr, "\n== %s ==\n", what); abort(); }
static void count(void) { if (++calls > 2000000) die("never ends"); }
static int by(void) { return I < N ? D[I++] : -1; }
static void answer(SOCKET s)                                             /* the next one in the input is for the question that was just asked */
{
    const int how = by(), h = by(), l = by(); S[s].how = l < 0 ? NONE : how; S[s].n = l < 0 ? 0 : h << 8 | l; if ((size_t)S[s].n > N - I) S[s].n = (int)(N - I);
    S[s].b = D + I; I += (size_t)S[s].n; S[s].at = 0; S[s].asked = 1; S[s].when = T + (S[s].how & LATE ? 300 : 0) + (S[s].how & SECONDS ? 3000 : 0);
    SHOW("%8llu    %s how %02X, %d bytes %.*s\n", T, l < 0 ? "(end of input)" : "->", (unsigned)S[s].how, S[s].n, S[s].stream && S[s].n ? (int)strcspn((const char*)S[s].b, "\r\n") : 0, S[s].n ? (const char*)S[s].b : "");
}
static int has(SOCKET s)                                                 /* something to read, an error, or the end */
{
    if (!S[s].asked || T < S[s].when || (S[s].how & NONE)) return 0;
    return S[s].stream ? S[s].at < S[s].n || !(S[s].how & STAYS) || (S[s].how & MORE) : S[s].at == 0;
}

static ULONGLONG fz_now(void) { count(); return T; }
static DWORD fz_wait(HANDLE h, DWORD ms) { (void)h; count(); T += ms; return WAIT_TIMEOUT; }                 /* only ever asked whether to stop */
static DWORD fz_waits(DWORD n, const HANDLE* h, BOOL all, DWORD ms)
{
    (void)n; (void)h; (void)all; count(); if (rounds-- <= 0) return WAIT_OBJECT_0;
    const int c = by(); T += c < 0 || !(c & 1) ? 700000 : ms; if ((c & 0xF0) == 0x50) way ^= 1;               /* ten minutes later; now and then in another network */
    SHOW("%8llu == next round%s%s\n", T, (c & 0xF0) == 0x50 ? ", another network" : "", c >= 0 && (c & 14) == 14 ? ", asked to look" : "");
    return c >= 0 && (c & 14) == 14 ? WAIT_OBJECT_0 + 1 : WAIT_TIMEOUT;
}
static SOCKET fz_socket(int af, int kind, int proto)
{
    (void)af; (void)proto; count();
    for (int i = 1; i < 64; i++) if (!S[i].used) { memset(&S[i], 0, sizeof S[i]); S[i].used = 1; S[i].stream = kind == SOCK_STREAM; open_sockets++; return (SOCKET)i; }
    die("sockets are left open"); return INVALID_SOCKET;
}
static void live(SOCKET s) { if (s >= 64 || !S[s].used) die("a closed socket was used"); }
static int fz_close(SOCKET s) { live(s); S[s].used = 0; open_sockets--; return 0; }
static int fz_bind(SOCKET s, const struct sockaddr* a, int l) { (void)a; (void)l; live(s); return 0; }
static int fz_ioctl(SOCKET s, long c, u_long* v) { (void)c; (void)v; live(s); return 0; }
static int fz_opt(SOCKET s, int a, int b, const char* v, int l) { (void)a; (void)b; (void)v; (void)l; live(s); return 0; }
static void only_router(const struct sockaddr* a, int group)
{
    const struct sockaddr_in* i = (const struct sockaddr_in*)(const void*)a; const uint8_t* p = (const uint8_t*)&i->sin_addr;
    if (memcmp(p, GW, 3) || (p[3] != 1 && p[3] != 2)) if (!group || memcmp(p, "\xEF\xFF\xFF\xFA", 4) || i->sin_port != htons(1900)) die("somebody else was talked to");
    if (!i->sin_port) die("port 0");
}
static int fz_connect(SOCKET s, const struct sockaddr* a, int l)
{
    (void)l; count(); live(s); only_router(a, 0); if (!S[s].stream) return 0;
    answer(s); err = WSAEWOULDBLOCK; return -1;
}
static int fz_sendto(SOCKET s, const char* b, int n, int f, const struct sockaddr* a, int l)
{
    (void)f; (void)l; count(); live(s); only_router(a, 1); if (n < 60 || n > 250 || b[n - 1] != '\n') die("a strange search");
    if (((const uint8_t*)&((const struct sockaddr_in*)(const void*)a)->sin_addr)[0] != 239 && strstr(b, "GatewayDevice:1") && !has(s)) { SHOW("%8llu search\n", T); answer(s); }      /* one answer for every round of the search */
    return n;
}
static unsigned g32_(const uint8_t* p) { return (unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3]; }
static int fz_send(SOCKET s, const char* b, int n, int f)
{
    (void)f; count(); live(s); if (!S[s].stream) { if (n != 2 && n != 12 && n != 60) die("a strange packet"); SHOW("%8llu 5351: %s, %u s\n", T, n == 60 ? "PCP" : n == 12 ? "NAT-PMP door" : "NAT-PMP address", n == 60 ? g32_((const uint8_t*)b + 4) : n == 12 ? g32_((const uint8_t*)b + 8) : 0); answer(s); return n; }
    /* a proper question: "GET /... HTTP/1.1", header lines without anything odd, one empty line, a text of the length it says */
    const char *e = b + n, *z = NULL; for (const char* p = b; p + 4 <= e; p++) if (!memcmp(p, "\r\n\r\n", 4)) { z = p + 4; break; }
    if (!z || (strncmp(b, "GET /", 5) && strncmp(b, "POST /", 6))) die("not a question");
    { const char* w = strstr(b, "SOAPAction"); w = w ? strchr(w, '#') : NULL; SHOW("%8llu    asked: %.*s %.*s\n", T, (int)strcspn(b, "\r"), b, w ? (int)strcspn(w, "\"") : 0, w ? w : ""); (void)w; }
    int lines = 0, spaces = 0; for (const char* p = b; p < z; p++) { if (*p == '\n') lines++; else if (*p != '\r' && (*p < ' ' || *p > '~')) die("odd letters in our question"); if (!lines && *p == ' ') spaces++; }
    const int post = *b == 'P'; if (spaces != 2 || lines != (post ? 8 : 5)) die("the router wrote into our question");
    if (post) { const char* c = strstr(b, "\nContent-Length: "); if (!c || atoi(c + 17) != (int)(e - z)) die("a wrong length"); if (strncmp(e - 15, "</s:Envelope>\r\n", 15)) die("a text that is not whole"); }
    else if (z != e) die("more than a question");
    return n;
}
static int fz_select(int x, fd_set* r, fd_set* w, fd_set* e, const struct timeval* t)
{
    (void)x; count();
    if (w) { const SOCKET s = w->fd_array[0]; live(s); if (T < S[s].when) { T += 20; FD_ZERO(w); FD_ZERO(e); return 0; } if (S[s].how & NOBODY) { T += 2000; FD_ZERO(w); return 1; } FD_ZERO(e); return 1; }      /* connected, or not */
    u_int k = 0; for (u_int i = 0; i < r->fd_count; i++) { live(r->fd_array[i]); if (has(r->fd_array[i])) r->fd_array[k++] = r->fd_array[i]; }
    r->fd_count = k; if (!k) T += (ULONGLONG)t->tv_usec / 1000 * 10; return (int)k;                          /* (ten waits in one: the clock costs nothing, the calls do) */
}
static int come_in(SOCKET s, char* b, int cap)
{
    count(); live(s); if (cap <= 0) die("no room to read into"); if (!has(s)) { err = WSAEWOULDBLOCK; return -1; }
    int n = S[s].n - S[s].at; if (!S[s].stream) { S[s].at = 1; if (S[s].how & NOBODY) { err = WSAECONNRESET; return -1; } if (n > cap) { err = WSAEMSGSIZE; return -1; } memcpy(b, S[s].b, (size_t)n); if (S[s].how & MORE) answer(s); return n; }
    if (!n && (S[s].how & MORE)) { S[s].at = 0; n = S[s].n; }
    if (n > cap) n = cap; if ((S[s].how & (PIECES | MORE)) == PIECES && n > 1 + S[s].at % 7) n = 1 + S[s].at % 7;
    memcpy(b, S[s].b + S[s].at, (size_t)n); S[s].at += n; return n;                                           /* 0 = it hung up */
}
static int fz_recv(SOCKET s, char* b, int cap, int f) { (void)f; return come_in(s, b, cap); }
static int fz_recvfrom(SOCKET s, char* b, int cap, int f, struct sockaddr* a, int* l)
{
    (void)f; (void)l; struct sockaddr_in i; memset(&i, 0, sizeof i); i.sin_family = AF_INET; memcpy(&i.sin_addr, GW, 4); i.sin_port = htons(1900); live(s);
    if (way) ((uint8_t*)&i.sin_addr)[3] = 2;
    if (S[s].how & STRANGER) ((uint8_t*)&i.sin_addr)[3] = 99;
    memcpy(a, &i, sizeof i); return come_in(s, b, cap);
}
static int fz_error(void) { return err; }
static LONG fz_random(void* a, UCHAR* b, ULONG n, ULONG f) { (void)a; (void)f; static uint8_t k; for (ULONG i = 0; i < n; i++) b[i] = n == 12 ? 0x41 : k++; return 0; }
static DWORD fz_route(NET_LUID* a, NET_IFINDEX b, const SOCKADDR_INET* c, const SOCKADDR_INET* to, ULONG o, MIB_IPFORWARD_ROW2* r, SOCKADDR_INET* me)
{
    (void)a; (void)b; (void)c; (void)to; (void)o; count(); memset(r, 0, sizeof *r); memset(me, 0, sizeof *me); r->NextHop.si_family = AF_INET; memcpy(&r->NextHop.Ipv4.sin_addr, GW, 4); memcpy(&me->Ipv4.sin_addr, ME, 4);
    if (way) ((uint8_t*)&r->NextHop.Ipv4.sin_addr)[3] = 2;
    return 0;
}
static DWORD fz_table(void* t, DWORD* n, BOOL o, ULONG f, UDP_TABLE_CLASS c, ULONG r) { (void)n; (void)o; (void)f; (void)c; (void)r; if (t) ((MIB_UDPTABLE*)t)->dwNumEntries = 0; return 0; }
static char* fz_env(const char* n) { (void)n; return NULL; }
static int fz_print(FILE* f, const char* m, ...) { (void)f; (void)m; return 0; }

#define GetTickCount64 fz_now
#define WaitForSingleObject fz_wait
#define WaitForMultipleObjects fz_waits
#define socket fz_socket
#define closesocket fz_close
#define bind fz_bind
#define ioctlsocket fz_ioctl
#define setsockopt fz_opt
#define connect fz_connect
#define sendto fz_sendto
#define send fz_send
#define select fz_select
#define recv fz_recv
#define recvfrom fz_recvfrom
#define WSAGetLastError fz_error
#define BCryptGenRandom fz_random
#define GetBestRoute2 fz_route
#define GetExtendedUdpTable fz_table
#define getenv fz_env
#define fprintf fz_print
#undef FD_ISSET
static int fz_isset(SOCKET s, const fd_set* f) { for (u_int i = 0; i < f->fd_count; i++) if (f->fd_array[i] == s) return 1; return 0; }
#define FD_ISSET(s, f) fz_isset(s, f)
#include "../../libs/network/np_portmap.c"
#undef fprintf

static void door(const uint8_t ip[4], uint16_t port) { SHOW("%8llu ** door %u.%u.%u.%u:%u\n", T, ip[0], ip[1], ip[2], ip[3], port); if (!port || (ip[0] && !usable(ip))) die("a strange door was reported"); }

int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size);
int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
    D = data; N = size; I = 0; T = 1000; calls = 0; open_sockets = 0; err = 0; way = 0; memset(S, 0, sizeof S);
    const int c = by(); rounds = c < 0 ? 0 : c & 7;
    door_t* d = (door_t*)calloc(1, sizeof *d); if (!d) return 0; d->port = 45000; d->fn = door; d->limit = NEVER; d->refs = 1; d->stop = CreateEventW(NULL, TRUE, FALSE, NULL); d->look = CreateEventW(NULL, FALSE, FALSE, NULL); memset(d->nonce, 0x41, 12);
    run(d);
    if (open_sockets) die("a socket was left open");
    if (T > 1000 + 8ull * (700000 + 200000)) die("took too long");
    return 0;
}
