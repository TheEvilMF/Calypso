// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - a door in the player's router (np_portmap.h)
 *
 * One thread: finds the way to the internet and the router on it (GetBestRoute2: with several adapters, VPNs and virtual switches the routing table is the
 * one that knows), has the router open the door, looks after it, closes it at the end. All are asked at the same time, the first that opens the door has it:
 *   PCP (RFC 6887), NAT-PMP (RFC 6886)   UDP port 5351 of the router, one packet each way
 *   UPnP (IGD:1, IGD:2)                  a search (UDP 1900), the router's description (HTTP), calls to its WANIPConnection or WANPPPConnection (SOAP over HTTP)
 * Nobody but the router is talked to, whatever its answers say (the host in its URLs is never looked at; only the search also goes to the UPnP group, and
 * only the router's answer to it counts). An answer comes from the network and can be anything: every length is checked, every wait ends.
 */
#include "np_portmap.h"
#ifdef _WIN32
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
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "iphlpapi.lib")
#pragma comment(lib, "bcrypt.lib")

#ifndef LOOK_MS                                /* the tests are in more of a hurry */
#define LOOK_MS  5000                          /* is it still the same way to the internet? */
#define CHECK_MS 600000                        /* is the door still there, and the address outside the same? (renewed at half time besides) */
#define CALM_MS  30000                         /* after a change that is none (the network was away for a moment): not again before this */
#define AGAIN_MS 15000, 60000, 300000, 900000  /* no door: when to try again */
#define LEASE    7200u                         /* seconds we ask for */
#endif
#define CAP    65536                           /* no router has more to say than this */
#define NAME   "Calypso"
#define NEVER  (~0ull)

enum { PCP = 1, PMP = 2, UPNP = 4 };
enum { NOTHING, ADDRESS, OPEN, CLOSED, PCP_NO, PMP_NO };                 /* what a packet from port 5351 says */
typedef struct { uint16_t port; char path[256]; } place_t;              /* where on the router */
typedef struct { uint8_t gw[4], me[4]; uint16_t pmp, ssdp; } way_t;     /* the router, our address towards it, its ports */
typedef struct { int n, head, at, tail, out, status, chunks; int64_t want; } http_t;    /* an answer that is coming in, see http_more */
typedef struct { char type[96], url[256]; place_t ctl; int good; uint8_t ip[4]; } service_t;    /* good: 4 = it has an address of the internet, 3 = another one, 2 = none that it says, 1 = it only fails, 0 = nobody there */
typedef struct {
    HANDLE stop, look, thread; DWORD tid; volatile LONG refs;
    uint16_t port; np_portmap_fn fn;
    way_t way; ULONGLONG limit; int closing;                             /* limit: no wait goes beyond it; closing: `stop` no longer interrupts */
    int how, asked, why;                                                 /* who has the door; whom we asked for one (it may be open although no answer came); why not */
    uint8_t out[4]; uint16_t out_port; uint32_t life; ULONGLONG since;   /* the door: outside, granted for so many seconds, when */
    uint8_t told[6];
    uint8_t nonce[12], pmp_ip[4]; int known;                             /* PCP: these doors are ours. NAT-PMP: the address outside, asked for first */
    place_t ctl; char type[96]; uint16_t up_port; int forever, looks, swept;    /* UPnP: the service; the port asked for; only doors without an end; it can say what is open; old ones are gone */
    char* body; int len; char in[CAP + 1];
} door_t;

static ULONGLONG now(void) { return GetTickCount64(); }
static uint8_t* p16(uint8_t* p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; return p + 2; }
static uint8_t* p32(uint8_t* p, uint32_t v) { return p16(p16(p, v >> 16), v & 0xFFFFu); }
static uint16_t g16(const uint8_t* p) { return (uint16_t)(p[0] << 8 | p[1]); }
static uint32_t g32(const uint8_t* p) { return (uint32_t)g16(p) << 16 | g16(p + 2); }
static uint16_t some_port(void) { uint8_t r[2] = { 0 }; BCryptGenRandom(NULL, r, 2, BCRYPT_USE_SYSTEM_PREFERRED_RNG); return (uint16_t)(40000 + g16(r) % 20000); }

static int usable(const uint8_t a[4]) { return a[0] && a[0] != 127 && a[0] < 224; }
static int internet(const uint8_t a[4])        /* an address of the internet, not one inside a house or a provider */
{
    return usable(a) && a[0] != 10 && !(a[0] == 100 && (a[1] & 0xC0) == 64) && !(a[0] == 169 && a[1] == 254) && !(a[0] == 172 && (a[1] & 0xF0) == 16)
        && !(a[0] == 192 && (a[1] == 168 || (a[1] == 0 && a[2] == 0))) && !(a[0] == 198 && (a[1] & 0xFE) == 18);
}
static int quad(const char* s, uint8_t a[4])   /* "1.2.3.4" and nothing else */
{
    for (int i = 0; i < 4; i++, s++) {
        int v = 0, k = 0; for (; k < 3 && *s >= '0' && *s <= '9'; k++) v = v * 10 + *s++ - '0';
        if (!k || v > 255 || *s != (i < 3 ? '.' : 0)) return 0;
        a[i] = (uint8_t)v; }
    return 1;
}

/* The way to the internet. 0 = there is none, or no router on it that translates addresses. */
static int way_out(way_t* w)
{
    memset(w, 0, sizeof *w); w->pmp = 5351; w->ssdp = 1900;
    SOCKADDR_INET to, me; MIB_IPFORWARD_ROW2 r; memset(&to, 0, sizeof to); to.Ipv4.sin_family = AF_INET;
    memcpy(&to.Ipv4.sin_addr, "\xC6\x29\x00\x04", 4);                    /* any address far out: nothing goes there, only the routing table is asked */
    const char* e = getenv("PS3_NET_ROUTER"); const int test = e && *e;
    if (test) {
        char t[64]; snprintf(t, sizeof t, "%s", e); char* c = strchr(t, ':');
        if (c) { *c++ = 0; w->pmp = (uint16_t)atoi(c); if ((c = strchr(c, ':')) != NULL) w->ssdp = (uint16_t)atoi(c + 1); }
        if (!quad(t, w->gw)) return 0;
        memcpy(&to.Ipv4.sin_addr, w->gw, 4);
    } else if ((e = getenv("PS3_NET_VIA")) != NULL && *e) return 0;
    if (GetBestRoute2(NULL, 0, NULL, &to, 0, &r, &me)) return 0;
    memcpy(w->me, &me.Ipv4.sin_addr, 4);
    if (test) { if ((e = getenv("PS3_NET_BIND")) != NULL && *e) quad(e, w->me); return 1; }
    memcpy(w->gw, &r.NextHop.Ipv4.sin_addr, 4);
    return r.NextHop.si_family == AF_INET && usable(w->gw) && !internet(w->me);      /* no next hop: a VPN or a modem; an address of the internet: there is nothing to open */
}

/* ---- waiting: every wait ends with its time, with d->limit, or when we are to stop ---- */
static int over(const door_t* d, ULONGLONG until) { const ULONGLONG t = now(); return t >= until || t >= d->limit || (!d->closing && !WaitForSingleObject(d->stop, 0)); }
static int ready(const door_t* d, SOCKET s, int out, ULONGLONG until)    /* to be read (written) without waiting */
{
    while (!over(d, until)) {
        fd_set f, bad; const struct timeval v = { 0, 20000 }; FD_ZERO(&f); FD_SET(s, &f); bad = f;
        const int n = select(0, out ? NULL : &f, out ? &f : NULL, out ? &bad : NULL, &v);
        if (n) return n > 0 && FD_ISSET(s, &f);
    }
    return 0;
}
static struct sockaddr_in at(const uint8_t ip[4], uint16_t port)
{
    struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; memcpy(&a.sin_addr, ip, 4); a.sin_port = htons(port); return a;
}
static SOCKET from_here(const door_t* d, int kind)                       /* a socket at our address towards the router: the right adapter, whatever else there is */
{
    const SOCKET s = socket(AF_INET, kind, 0); const struct sockaddr_in me = at(d->way.me, 0); u_long nb = 1;
    if (s != INVALID_SOCKET && (bind(s, (const struct sockaddr*)&me, sizeof me) || ioctlsocket(s, FIONBIO, &nb))) { closesocket(s); return INVALID_SOCKET; }
    return s;
}

/* ---- PCP and NAT-PMP ---- */
static SOCKET to_5351(const door_t* d)
{
    const SOCKET s = from_here(d, SOCK_DGRAM); const struct sockaddr_in a = at(d->way.gw, d->way.pmp);
    if (s != INVALID_SOCKET && connect(s, (const struct sockaddr*)&a, sizeof a)) { closesocket(s); return INVALID_SOCKET; }      /* from now on only the router is heard */
    return s;
}
/* Asks for the door for `life` seconds, 0 = close it. NAT-PMP: for the address outside first, and once it is known for the door. */
static void ask(door_t* d, SOCKET s, int how, uint32_t life)
{
    uint8_t q[60] = { 0 }; int n = 2; const uint32_t wish = !life ? 0 : d->out_port ? d->out_port : d->port;
    if (how == PCP) {                                                    /* version | MAP | - | seconds | our address | nonce | UDP | port | port outside | address outside */
        q[0] = 2; q[1] = 1; p32(q + 4, life); q[18] = q[19] = 0xFF; memcpy(q + 20, d->way.me, 4);
        memcpy(q + 24, d->nonce, 12); q[36] = 17; p16(p16(q + 40, d->port), wish); q[54] = q[55] = 0xFF; n = 60;
    } else if (d->known) { q[1] = 1; p32(p16(p16(q + 4, d->port), wish), life); n = 12; }            /* 0 | UDP | - | port | port outside | seconds */
    if (n > 2 && life) d->asked |= how;
    send(s, (const char*)q, n, 0);
}
static int says(door_t* d, const uint8_t* b, int n)
{
    static const uint8_t V4[12] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF };
    if (n < 4 || !(b[1] & 0x80)) return NOTHING;
    if (b[0]) {                                                          /* PCP */
        if (n < 24 || b[1] != 0x81 || (n >= 60 && (memcmp(b + 24, d->nonce, 12) || b[36] != 17 || g16(b + 40) != d->port))) return NOTHING;
        if (b[3] || b[0] != 2 || n < 60) { d->why = b[3]; return PCP_NO; }
        if (!g32(b + 4)) return CLOSED;
        if (!g16(b + 42) || memcmp(b + 44, V4, 12)) return PCP_NO;       /* outside must be IPv4 */
        memcpy(d->out, b + 56, 4); if (!usable(d->out)) memset(d->out, 0, 4);      /* nonsense: as if it did not say one */
        d->how = PCP; d->out_port = g16(b + 42); d->life = g32(b + 4); d->since = now(); return OPEN;
    }
    const int no = g16(b + 2);                                           /* NAT-PMP. 1 = "what version is that": its answer to a PCP question */
    if (no) { if (no != 1) d->why = no; return no == 1 ? PCP_NO : PMP_NO; }
    if (b[1] == 128 && n >= 12) { if (!usable(b + 8)) return PMP_NO; memcpy(d->pmp_ip, b + 8, 4); d->known = 1; return ADDRESS; }
    if (b[1] != 129 || n < 16 || g16(b + 8) != d->port) return NOTHING;
    if (!g32(b + 12)) return CLOSED;
    if (!g16(b + 10)) return PMP_NO;
    d->how = PMP; memcpy(d->out, d->pmp_ip, 4); d->out_port = g16(b + 10); d->life = g32(b + 12); d->since = now(); return OPEN;
}
/* Has the door opened (again) or closed by the one who has it. 1 = done. Asked again while no answer comes. */
static int talk(door_t* d, int how, uint32_t life, int ms)
{
    const SOCKET s = to_5351(d); if (s == INVALID_SOCKET) return 0;
    const ULONGLONG until = now() + (ULONGLONG)ms; ULONGLONG next = 0; int step = 250, done = 0;
    d->known = !life;                                                    /* to close it the address does not matter */
    for (int go = 1; go && !done && !over(d, until);) {
        if (now() >= next) { ask(d, s, how, life); next = now() + (ULONGLONG)step; step *= 2; }
        if (!ready(d, s, 0, next < until ? next : until)) continue;
        uint8_t b[1200]; const int n = recv(s, (char*)b, sizeof b, 0);
        if (n < 0) { const int e = WSAGetLastError(); go = e == WSAEWOULDBLOCK || e == WSAEMSGSIZE; continue; }      /* else: nobody is there (any more) */
        switch (says(d, b, n)) {
        case ADDRESS: if (life) ask(d, s, how, life); break;
        case OPEN:    done = life != 0; break;
        case CLOSED:  done = !life; go = 0; break;
        case PCP_NO:  go = how != PCP; break;
        case PMP_NO:  go = how != PMP; break;
        default: break; }
    }
    closesocket(s); return done;
}

/* ---- HTTP: small and suspicious ---- */
static int hex(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
/* Looks at what has come in so far: b[0..n), a 0 behind it. The text is moved together at b[head..out). 1 = that was all. */
static int http_more(http_t* h, char* b)
{
    while (!h->head) {
        int e = 0; for (int i = h->at; !e && i + 1 < h->n; i++) if (b[i] == '\n') e = b[i + 1] == '\n' ? i + 2 : b[i + 1] == '\r' && i + 2 < h->n && b[i + 2] == '\n' ? i + 3 : 0;
        if (!e) { h->at = h->n > 3 ? h->n - 3 : 0; return h->n > 16384; }                           /* nobody's header is that long */
        const char* c = (const char*)memchr(b, ' ', (size_t)e); if (!c || _strnicmp(b, "HTTP/", 5)) return 1;
        const int st = (int)strtol(c, NULL, 10); if (st < 100 || st > 999) return 1;
        if (st < 200) { memmove(b, b + e, (size_t)(h->n - e) + 1); h->n -= e; h->at = 0; continue; }                /* 100 Continue: the answer comes behind it */
        for (char *l = b, *z; l < b + e; l = z + 1) {
            z = (char*)memchr(l, '\n', (size_t)(b + e - l));                                       /* there is one: the header ends with it */
            if (!_strnicmp(l, "content-length:", 15)) { const long long v = strtoll(l + 15, NULL, 10); if (v >= 0) h->want = v; }
            else if (!_strnicmp(l, "transfer-encoding:", 18)) for (char* k = l + 18; k + 7 <= z; k++) if (!_strnicmp(k, "chunked", 7)) h->chunks = 1; }
        h->status = st; h->head = h->at = h->out = e;
    }
    if (!h->chunks) { const int all = h->want >= 0 && h->n - h->head >= h->want; h->out = all ? h->head + (int)h->want : h->n; return all; }
    for (;;) {                                                           /* <size in hex>[;...]\r\n<text>\r\n */
        int i = h->at, size = 0, k = 0; while (i < h->n && (b[i] == '\r' || b[i] == '\n')) i++;
        h->at = i; for (int v; k < 7 && i < h->n && (v = hex(b[i])) >= 0; i++, k++) size = size * 16 + v;
        const char* z = (const char*)memchr(b + i, '\n', (size_t)(h->n - i)); if (!z) return h->n - i > 256;      /* nor is a line like that */
        if (!k || !size) return 1;                                       /* the last one, or no chunk at all */
        i = (int)(z - b) + 1;
        if (h->n - i < size) { h->tail = i; return 0; }
        memmove(b + h->out, b + i, (size_t)size); h->out += size; h->at = i + size; h->tail = 0;
    }
}
/* One question to the router and its answer: the status (200 ...), 0 = no proper answer. The text is in d->body, d->len long, a 0 behind it. An answer that
 * was cut off counts as far as it came: whoever reads it looks for what he needs. */
static int http(door_t* d, uint16_t port, const char* q, int qn, int ms)
{
    const ULONGLONG t = now(), until = t + (ULONGLONG)ms; const SOCKET s = from_here(d, SOCK_STREAM); const struct sockaddr_in a = at(d->way.gw, port);
    http_t h; memset(&h, 0, sizeof h); h.want = -1; d->body = d->in; d->len = 0; d->in[0] = 0;
    if (s == INVALID_SOCKET) return 0;
    int ok = (!connect(s, (const struct sockaddr*)&a, sizeof a) || WSAGetLastError() == WSAEWOULDBLOCK) && ready(d, s, 1, t + 2500 < until ? t + 2500 : until);
    for (int i = 0; ok && i < qn;) { const int k = send(s, q + i, qn - i, 0); if (k > 0) i += k; else ok = k < 0 && WSAGetLastError() == WSAEWOULDBLOCK && ready(d, s, 1, until); }
    while (ok && h.n < CAP) {
        const ULONGLONG calm = h.status && !h.chunks && h.want < 0 ? now() + 1000 : until;            /* it did not say how much is coming, and not every router hangs up: a second of silence is the end */
        if (!ready(d, s, 0, calm < until ? calm : until)) break;
        const int k = recv(s, d->in + h.n, CAP - h.n, 0); if (k < 0 && WSAGetLastError() == WSAEWOULDBLOCK) continue;
        if (k <= 0) break;                                               /* closed: one of the ways to end an answer */
        d->in[h.n += k] = 0; if (http_more(&h, d->in)) break; }
    closesocket(s);
    if (!h.status) return 0;
    if (h.tail) { memmove(d->in + h.out, d->in + h.tail, (size_t)(h.n - h.tail)); h.out += h.n - h.tail; }
    d->in[h.out] = 0; d->body = d->in + h.head; d->len = h.out - h.head; return h.status;
}

/* ---- as much XML as it takes ---- */
static const char* tag(const char* p, const char* e, const char* name)   /* behind the next <name ...> or <x:name ...> in p..e; NULL = there is none */
{
    const ptrdiff_t l = (ptrdiff_t)strlen(name);
    while (p < e && (p = (const char*)memchr(p, '<', (size_t)(e - p))) != NULL) {
        const char* q = ++p; while (q < e && q - p < 40 && *q != ':' && *q != '>' && *q != '<' && *q != ' ') q++;
        q = q < e && *q == ':' ? q + 1 : p;
        if (e - q > l && !_strnicmp(q, name, (size_t)l) && q[l] && strchr("> /\t\r\n", q[l])) { q = (const char*)memchr(q + l, '>', (size_t)(e - q - l)); return q ? q + 1 : NULL; }
    }
    return NULL;
}
/* The text of the first <name> in p..e, without the spaces around it. 0 = none, cut off, or longer than anything we look for. */
static int text_of(const char* p, const char* e, const char* name, char* out, int cap)
{
    static const char* const ENT[] = { "&amp;&", "&lt;<", "&gt;>", "&quot;\"", "&apos;'" };
    int n = 0; if ((p = tag(p, e, name)) == NULL) return 0;
    while (p < e && (unsigned char)*p <= ' ') p++;
    for (; p < e && *p != '<' && n < cap; n++) {
        out[n] = *p++;
        for (int i = 0; out[n] == '&' && i < 5; i++) { const int l = (int)strlen(ENT[i]) - 1; if (e - p >= l - 1 && !memcmp(p - 1, ENT[i], (size_t)l)) { out[n] = ENT[i][l]; p += l - 1; break; } }
    }
    if (p >= e || n >= cap) return 0;
    while (n && (unsigned char)out[n - 1] <= ' ') n--;
    out[n] = 0; return 1;
}
/* A URL of the router: its port and path (the host is not looked at: it is always the router). A relative one belongs to `base`. 0 = no good. */
static int place(const char* u, const place_t* base, place_t* p)
{
    int port = 80, dir = 0; for (const char* c = u; *c; c++) if (*c <= ' ' || *c > '~') return 0;    /* it goes into the first line of a question */
    if (!_strnicmp(u, "http://", 7)) {
        u += 7; if (*u == '[') u += strcspn(u, "]"); u += strcspn(u, ":/?");
        if (*u == ':') for (port = 0, u++; *u >= '0' && *u <= '9' && port < 65536; u++) port = port * 10 + *u - '0';
        if (port < 1 || port > 65535 || (*u && *u != '/' && *u != '?')) return 0;
    } else if (!base || strstr(u, "://")) return 0;
    else { port = base->port; if (*u != '/') for (int i = 0; base->path[i] && base->path[i] != '?'; i++) if (base->path[i] == '/') dir = i; }
    p->port = (uint16_t)port; const int n = snprintf(p->path, sizeof p->path, "%.*s%s%s", dir, dir ? base->path : "", *u == '/' ? "" : "/", u);
    return n > 0 && n < (int)sizeof p->path;
}
static int same_place(const place_t* a, const place_t* b) { return a->port == b->port && !strcmp(a->path, b->path); }

/* ---- UPnP ---- */
static void search_upnp(const door_t* d, SOCKET s, int round)
{
    static const char* const WHAT[] = { "schemas-upnp-org:device:InternetGatewayDevice:1", "schemas-upnp-org:device:InternetGatewayDevice:2",
                                        "schemas-upnp-org:service:WANIPConnection:1", "schemas-upnp-org:service:WANPPPConnection:1", "upnp:rootdevice" };
    const struct sockaddr_in gw = at(d->way.gw, d->way.ssdp), all = at((const uint8_t*)"\xEF\xFF\xFF\xFA", d->way.ssdp);     /* 239.255.255.250; the router alone too: not every switch lets the group through */
    for (int i = 0; i < (round ? 5 : 2); i++) {
        char q[256]; const int n = snprintf(q, sizeof q, "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: %s%s\r\n\r\n", i < 4 ? "urn:" : "", WHAT[i]);
        sendto(s, q, n, 0, (const struct sockaddr*)&gw, sizeof gw); sendto(s, q, n, 0, (const struct sockaddr*)&all, sizeof all); }
}
static int location(char* b, place_t* p)                                 /* where the description is, out of an answer to the search */
{
    if (_strnicmp(b, "HTTP/1.", 7) || strncmp(b + strcspn(b, " \r\n"), " 200", 4)) return 0;
    for (char* l = b; l; l = strchr(l, '\n'), l = l ? l + 1 : NULL)
        if (!_strnicmp(l, "location:", 9)) { l += 9; l += strspn(l, " \t"); l[strcspn(l, " \t\r\n")] = 0; return place(l, NULL, p); }
    return 0;
}
/* "Host:" and what else every question has. Without the port if it is 80: some routers know themselves only like that. */
static int head(const door_t* d, char* q, int cap, const char* method, const place_t* p)
{
    const uint8_t* g = d->way.gw; char port[8] = ""; if (p->port != 80) snprintf(port, sizeof port, ":%u", p->port);
    return snprintf(q, (size_t)cap, "%s %s HTTP/1.1\r\nHost: %u.%u.%u.%u%s\r\nUser-Agent: Windows/10.0, UPnP/1.1, " NAME "/1.0\r\nConnection: close\r\n", method, p->path, g[0], g[1], g[2], g[3], port);
}
/* One call to the router's service. 0 = done, its answer is in d->body; a UPnP error (718 ...); -1 = no answer; -500 ... = refused and no reason given. */
static int call(door_t* d, const char* what, const char* args)
{
    char b[1024], q[2048], no[16]; const int bn = snprintf(b, sizeof b, "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:%s xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>\r\n", what, d->type, args, what);
    int n = head(d, q, sizeof q, "POST", &d->ctl); if (bn >= (int)sizeof b || n >= (int)sizeof q) return -1;
    n += snprintf(q + n, sizeof q - (size_t)n, "Content-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"%s#%s\"\r\nContent-Length: %d\r\n\r\n%s", d->type, what, bn, b);     /* in one piece: some routers read only once */
    if (n >= (int)sizeof q) return -1;
    const int st = http(d, d->ctl.port, q, n, 5000);
    if (st && text_of(d->body, d->body + d->len, "errorCode", no, sizeof no) && atoi(no) > 0) return atoi(no);
    return !st ? -1 : st / 100 == 2 ? 0 : -st;
}
static int get(const door_t* d, const char* name, char* out, int cap) { return text_of(d->body, d->body + d->len, name, out, cap); }

static int address(door_t* d, uint8_t ip[4])                             /* the address outside; all 0 = it does not say one */
{
    char t[32]; const int r = call(d, "GetExternalIPAddress", ""); if (r || !get(d, "NewExternalIPAddress", t, sizeof t) || !quad(t, ip) || !usable(ip)) memset(ip, 0, 4);
    return r;
}
static int add(door_t* d, uint16_t outside, uint32_t life)
{
    char a[640]; const uint8_t* m = d->way.me; d->up_port = outside; d->asked |= UPNP;
    snprintf(a, sizeof a, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%u</NewExternalPort><NewProtocol>UDP</NewProtocol><NewInternalPort>%u</NewInternalPort><NewInternalClient>%u.%u.%u.%u</NewInternalClient>"
        "<NewEnabled>1</NewEnabled><NewPortMappingDescription>" NAME "</NewPortMappingDescription><NewLeaseDuration>%u</NewLeaseDuration>", outside, d->port, m[0], m[1], m[2], m[3], life);
    return call(d, "AddPortMapping", a);
}
static int of_door(door_t* d, const char* what, uint16_t outside)
{
    char a[160]; snprintf(a, sizeof a, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%u</NewExternalPort><NewProtocol>UDP</NewProtocol>", outside); return call(d, what, a);
}
enum { UNKNOWN, OURS, THEIRS, GONE };
static int whose(door_t* d, uint16_t outside)                            /* where a door leads */
{
    char who[32], port[16]; uint8_t a[4]; const int r = of_door(d, "GetSpecificPortMappingEntry", outside); if (r == 714) return GONE;
    if (r || !get(d, "NewInternalClient", who, sizeof who) || !quad(who, a) || !get(d, "NewInternalPort", port, sizeof port)) return UNKNOWN;      /* some say the name of the PC */
    return !memcmp(a, d->way.me, 4) && atoi(port) == d->port ? OURS : THEIRS;
}
/* Has the chosen service open the door. Routers differ in what they refuse and in how they say it: if the reason is not clear, the same again, then without
 * an end (some know no other doors), then the same two elsewhere outside. */
static int open_upnp(door_t* d)
{
    uint16_t out = d->out_port ? d->out_port : d->port; uint32_t life = d->forever ? 0 : LEASE; int odd = 0, taken = 0, again = 0, moved = 0; const int had = d->how == UPNP;
    while (!over(d, NEVER)) {
        int r = add(d, out, life), w = UNKNOWN;
        if (!r) {
            w = whose(d, out); if (w == THEIRS) r = 718;                 /* "done", but it is somebody else's */
            else { d->how = UPNP; d->out_port = out; d->life = life; d->forever = !life; d->looks = w == OURS; d->since = now(); return 1; } }
        if (r > 0 && !(had && out == d->out_port)) d->asked &= ~UPNP;    /* a clear no: nothing to close */
        d->why = r;
        if (r == 718 || r == 729) {                                      /* taken. By ourselves: this router renews nothing, it has to be closed first */
            if (w != THEIRS && !again && whose(d, out) == OURS) { again = 1; of_door(d, "DeletePortMapping", out); continue; }
            if (++taken > 6) return 0;
            out = some_port(); continue; }
        if (r == 606 || r == 401 || r == 728) return 0;                  /* not allowed; does not know that; no more doors */
        if ((r == 725 || r == 402) && life) { life = 0; d->forever = r == 725; continue; }
        if (!odd++) { WaitForSingleObject(d->stop, 200); continue; }
        if (r == -1) return 0;                                           /* it does not answer: the door may be open, so no second one elsewhere */
        if (life) { life = 0; continue; }
        if (moved++) return 0;
        out = some_port(); life = d->forever ? 0 : LEASE;
    }
    return 0;
}
/* The router's description: its services that connect to the internet, asked how good they are. A router can have several (telephone, television, one that is
 * not in use): the right one has an address of the internet. */
static int services(door_t* d, const place_t* desc, service_t s[8])
{
    int n = 0, best = 0; char base[256] = "", q[1024]; place_t from[3]; uint8_t ip[4];
    int k = head(d, q, sizeof q, "GET", desc); if (k + 2 >= (int)sizeof q) return 0;
    memcpy(q + k, "\r\n", 3); k = http(d, desc->port, q, k + 2, 5000);
    const char *b = d->body, *e = b + d->len; if (k / 100 != 2) return 0;
    if (!text_of(b, e, "URLBase", base, sizeof base) || !place(base, NULL, &from[0])) from[0] = *desc;      /* where its relative URLs begin; often wrong, so the description's own place is tried too */
    from[1] = *desc; from[2] = *desc; from[2].path[0] = 0;
    for (const char* p = b; n < 8 && (p = tag(p, e, "service")) != NULL;) {
        const char* z = tag(p, e, "service"); service_t* v = &s[n]; if (!z) z = e;
        if (!text_of(p, z, "serviceType", v->type, sizeof v->type) || !text_of(p, z, "controlURL", v->url, sizeof v->url) || !v->url[0]) continue;
        if (!strstr(v->type, ":WANIPConnection:") && !strstr(v->type, ":WANPPPConnection:")) continue;
        if (!v->type[strspn(v->type, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:._-")]) { v->good = 0; n++; } }      /* it goes into our questions */
    for (int i = 0; i < n && best < 4; i++) for (int j = 0; j < 3 && s[i].good < 2; j++) {
        place_t c; if (!place(s[i].url, &from[j], &c) || (j && same_place(&c, &d->ctl))) continue;
        d->ctl = c; memcpy(d->type, s[i].type, sizeof d->type); const int r = address(d, ip), good = r == -500 ? 1 : r < 0 ? 0 : internet(ip) ? 4 : usable(ip) ? 3 : 2;
        if (good > s[i].good) { s[i].ctl = c; s[i].good = good; memcpy(s[i].ip, ip, 4); }
        if (good > best) best = good; }
    return n;
}
static int upnp(door_t* d, const place_t* desc)                          /* 1 = the door is open */
{
    service_t s[8]; d->limit = now() + 20000; const int n = services(d, desc, s);
    for (int g = 4; g && d->how != UPNP; g--) for (int i = 0; i < n && d->how != UPNP && !over(d, NEVER); i++) if (s[i].good == g) {
        d->ctl = s[i].ctl; memcpy(d->type, s[i].type, sizeof d->type); if (open_upnp(d)) memcpy(d->out, s[i].ip, 4); }
    d->limit = NEVER; return d->how == UPNP;
}
static int in_use(uint16_t port)                                         /* has a program on this PC this UDP port? (trying to bind it would make Windows ask the player about his firewall) */
{
    DWORD n = 0; GetExtendedUdpTable(NULL, &n, FALSE, AF_INET, UDP_TABLE_BASIC, 0); n += 4096; int yes = 1;
    MIB_UDPTABLE* t = (MIB_UDPTABLE*)malloc(n);
    if (t && !GetExtendedUdpTable(t, &n, FALSE, AF_INET, UDP_TABLE_BASIC, 0)) { yes = 0; for (DWORD i = 0; i < t->dwNumEntries; i++) yes |= ntohs((uint16_t)t->table[i].dwLocalPort) == port; }
    free(t); return yes;
}
/* Doors of earlier runs that were never closed (a crash; some routers do not know an end): by our name, to this PC, and nobody here uses the port any more. */
static void sweep(door_t* d)
{
    uint16_t old[32]; int n = 0; d->limit = now() + 6000;
    for (int i = 0; i < 100 && n < 32; i++) {
        char a[80], t[64]; uint8_t who[4]; snprintf(a, sizeof a, "<NewPortMappingIndex>%d</NewPortMappingIndex>", i); if (call(d, "GetGenericPortMappingEntry", a)) break;
        if (!get(d, "NewPortMappingDescription", t, sizeof t) || strcmp(t, NAME) || !get(d, "NewProtocol", t, sizeof t) || strcmp(t, "UDP")) continue;
        if (!get(d, "NewInternalClient", t, sizeof t) || !quad(t, who) || memcmp(who, d->way.me, 4)) continue;
        const int in = get(d, "NewInternalPort", t, sizeof t) ? atoi(t) : 0, out = get(d, "NewExternalPort", t, sizeof t) ? atoi(t) : 0;
        if (in < 1 || in > 65535 || out < 1 || out > 65535 || in == d->port || out == d->out_port) continue;
        if (!in_use((uint16_t)in)) old[n++] = (uint16_t)out; }
    for (int i = 0; i < n; i++) of_door(d, "DeletePortMapping", old[i]);
    if (n) fprintf(stderr, "[door] closed %d old door%s of ours\n", n, n > 1 ? "s" : "");
    d->limit = NEVER;
}

/* ---- the door's life ---- */
static int search(door_t* d)                                             /* 1 = the door is open */
{
    static const int ASK[] = { 0, 250, 750, 1750, 3750, 1 << 30 }, SEEK[] = { 0, 1000, 2500, 1 << 30 };
    const SOCKET p = to_5351(d), u = from_here(d, SOCK_DGRAM); int pcp = p != INVALID_SOCKET, pmp = pcp, asks = 0, seeks = 0, found = 0, tried = 0, ttl = 2; place_t where[8];
    if (u != INVALID_SOCKET) { setsockopt(u, IPPROTO_IP, IP_MULTICAST_IF, (const char*)d->way.me, 4); setsockopt(u, IPPROTO_IP, IP_MULTICAST_TTL, (const char*)&ttl, sizeof ttl); }
    const ULONGLONG t0 = now(); d->known = 0; d->why = 0;
    while (!d->how && !over(d, t0 + (tried < found ? 40000 : 5000))) {
        const int t = (int)(now() - t0);
        if (t >= ASK[asks]) { if (pcp) ask(d, p, PCP, LEASE); if (pmp && (asks || !pcp)) ask(d, p, PMP, LEASE); asks++; }      /* while PCP may still answer, NAT-PMP is only asked for the address: that opens nothing */
        if (t >= SEEK[seeks]) { if (u != INVALID_SOCKET) search_upnp(d, u, seeks); seeks++; }
        if (tried < found && (t >= 500 || !(pcp || pmp))) { if (upnp(d, &where[tried++])) break; continue; }      /* the short way first: it takes a few ms if there is one */
        fd_set f; const struct timeval v = { 0, 20000 }; FD_ZERO(&f); if (p != INVALID_SOCKET && (pcp || pmp)) FD_SET(p, &f); if (u != INVALID_SOCKET) FD_SET(u, &f);
        if (!f.fd_count) { WaitForSingleObject(d->stop, 20); if (!pcp && !pmp) break; continue; }
        if (select(0, &f, NULL, NULL, &v) <= 0) continue;
        char b[1500];
        if (p != INVALID_SOCKET && FD_ISSET(p, &f)) {
            const int n = recv(p, b, sizeof b, 0), e = n < 0 ? WSAGetLastError() : 0;
            if (e && e != WSAEWOULDBLOCK && e != WSAEMSGSIZE) pcp = pmp = 0;                         /* nobody is there */
            else if (n > 0) switch (says(d, (const uint8_t*)b, n)) {
            case ADDRESS: pcp = 0; if (pmp) ask(d, p, PMP, LEASE); break;                            /* PCP was asked first and had nothing to say */
            case PCP_NO:  if (pcp && pmp) ask(d, p, PMP, LEASE); pcp = 0; d->asked &= ~PCP; break;
            case PMP_NO:  pmp = 0; d->asked &= ~PMP; break;
            default: break; } }
        for (int k = 0; u != INVALID_SOCKET && k < 32; k++) {
            struct sockaddr_in a; int l = sizeof a; const int n = recvfrom(u, b, sizeof b - 1, 0, (struct sockaddr*)&a, &l); if (n < 0) { if (WSAGetLastError() == WSAEWOULDBLOCK) break; continue; }
            if (found == 8 || memcmp(&a.sin_addr, d->way.gw, 4)) continue;                           /* other things in the house answer too */
            b[n] = 0; if (!location(b, &where[found])) continue;
            int i = 0; while (!same_place(&where[i], &where[found])) i++; found += i == found; }
    }
    if (p != INVALID_SOCKET) closesocket(p);
    if (u != INVALID_SOCKET) closesocket(u);
    return d->how != 0;
}
static int keep(door_t* d)                                               /* 0 = it is lost, or its keeper is */
{
    if (d->how != UPNP) return talk(d, d->how, LEASE, 2500);
    uint8_t ip[4]; const int r = address(d, ip); if (r < 0 && r != -500) return 0;
    if (!r) memcpy(d->out, ip, 4);
    return (d->life && now() - d->since >= d->life * 500ull) || (d->looks && whose(d, d->out_port) >= THEIRS) ? open_upnp(d) : 1;
}
/* Closes what we opened, or may have opened: an answer that never came can still mean an open door. */
static void shut(door_t* d, int ms)
{
    const int all = d->asked, how = d->how; d->closing = 1; d->limit = now() + (ULONGLONG)ms;
    if (all & UPNP) of_door(d, "DeletePortMapping", d->up_port);
    for (int w = PCP; w <= PMP; w++) if (all & w) {
        if (how == w) { talk(d, w, 0, ms); continue; }
        const SOCKET s = to_5351(d); if (s != INVALID_SOCKET) { d->known = 1; ask(d, s, w, 0); closesocket(s); } }                  /* it never answered: said once, for good manners */
    d->asked = d->how = 0; d->out_port = 0; d->closing = 0; d->limit = NEVER;
}
static void tell(door_t* d)
{
    static const char* const HOW[] = { "", "PCP", "NAT-PMP", "", "UPnP" };
    uint8_t t[6]; memcpy(t, d->out, 4); p16(t + 4, d->out_port); if (!memcmp(t, d->told, 6) || over(d, NEVER)) return;
    memcpy(d->told, t, 6); fprintf(stderr, "[door] the router opened port %u for us (%s)%s\n", d->out_port, HOW[d->how], usable(d->out) && !internet(d->out) ? ", but it is behind another router" : "");     /* its address does not belong in a log */
    if (d->fn) d->fn(d->out, d->out_port);
}
static void let_go(door_t* d) { if (!InterlockedDecrement(&d->refs)) { CloseHandle(d->stop); CloseHandle(d->look); free(d); } }

static DWORD WINAPI run(LPVOID arg)
{
    static const DWORD AGAIN[4] = { AGAIN_MS };
    door_t* d = (door_t*)arg; const HANDLE h[2] = { d->stop, d->look }; WSADATA wd; WSAStartup(MAKEWORD(2, 2), &wd);
    ULONGLONG due = 0, last = 0, seen = now(); int fails = 0, away = 0;
    for (;;) {
        way_t w; const int have = way_out(&w); const DWORD slept = (DWORD)(now() - seen);
        if (have && memcmp(&w, &d->way, sizeof w)) {                     /* another network, another router or another address of ours */
            if (d->asked) shut(d, 1000);
            memset(d->told, 0, sizeof d->told); d->way = w; d->forever = d->swept = fails = 0; due = 0;
        } else if (have && (away || slept > LOOK_MS + 20000)) { fails = 0; if (due > last + CALM_MS) due = last + CALM_MS; }     /* the network was away, or the PC asleep: maybe the router was too */
        away = !have;
        if (have && now() >= due) {
            last = now();
            if (d->how && !keep(d)) d->how = 0;
            if (d->how || search(d)) {
                tell(d); fails = 0;
                if (d->how == UPNP && !d->swept) { d->swept = 1; sweep(d); }
                const ULONGLONG half = d->life ? d->life * 500ull : CHECK_MS; due = now() + (half > CHECK_MS ? CHECK_MS : half < 5000 ? 5000 : half);
            } else {
                if (!fails && !over(d, NEVER)) { if (d->why) fprintf(stderr, "[door] the router opens no port for us (error %d)\n", d->why); else fprintf(stderr, "[door] no answer from a router that opens ports\n"); }
                memset(d->told, 0, sizeof d->told); due = now() + AGAIN[fails < 3 ? fails : 3]; fails++; }
        }
        seen = now();
        const DWORD k = WaitForMultipleObjects(2, h, FALSE, LOOK_MS); if (k == WAIT_OBJECT_0) break;
        if (k == WAIT_OBJECT_0 + 1) { fails = 0; if (due > last + CALM_MS) due = last + CALM_MS; }
    }
    shut(d, 1200); WSACleanup(); let_go(d);
    return 0;
}

static SRWLOCK s_lock = SRWLOCK_INIT; static door_t* s_door; static int s_over;
static void end(void)                                                    /* s_lock is held */
{
    door_t* d = s_door; if (!d) return;
    s_door = NULL; SetEvent(d->stop); if (GetCurrentThreadId() != d->tid) WaitForSingleObject(d->thread, 1450);      /* it needs 1.2 s at most, unless fn does not come back; then it closes the door later, on its own */
    CloseHandle(d->thread); let_go(d);
}
void np_portmap_stop(void) { AcquireSRWLockExclusive(&s_lock); end(); ReleaseSRWLockExclusive(&s_lock); }
static void at_exit(void) { AcquireSRWLockExclusive(&s_lock); s_over = 1; end(); ReleaseSRWLockExclusive(&s_lock); }      /* the game leaves with exit(): the door does not stay open, and no thread that still runs opens it again */
void np_portmap_start(uint16_t port, np_portmap_fn fn)
{
    static int hooked; if (!port) return;
    AcquireSRWLockExclusive(&s_lock);
    if (s_door && s_door->port == port && s_door->fn == fn) SetEvent(s_door->look);
    else if (!s_over) {
        end(); door_t* d = (door_t*)calloc(1, sizeof *d);
        if (d) {
            d->port = port; d->fn = fn; d->limit = NEVER; d->refs = 2; BCryptGenRandom(NULL, d->nonce, sizeof d->nonce, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
            d->stop = CreateEventW(NULL, TRUE, FALSE, NULL); d->look = CreateEventW(NULL, FALSE, FALSE, NULL);
            d->thread = d->stop && d->look ? CreateThread(NULL, 256 << 10, run, d, STACK_SIZE_PARAM_IS_A_RESERVATION, &d->tid) : NULL;
            if (d->thread) { s_door = d; if (!hooked++) { extern void ps3_at_leave(void (*)(void)); ps3_at_leave(at_exit); } }
            else { if (d->stop) CloseHandle(d->stop); if (d->look) CloseHandle(d->look); free(d); } } }
    ReleaseSRWLockExclusive(&s_lock);
}
#else
void np_portmap_start(uint16_t port, np_portmap_fn fn) { (void)port; (void)fn; }
void np_portmap_stop(void) {}
#endif
