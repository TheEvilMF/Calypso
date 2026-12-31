// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * player - Twisted Metal's side of a match without the game: it uses np_vlan.h as the title does (through sysNet.c in the build
 * player_sys.exe) and measures what arrives. run_scenarios.py starts it, the environment says where it lives (PS3_NET_LAN, PS3_NET_VIA...).
 *
 *   player N host | join H | look | idle      N, H: numbers of players, from 1
 *   player N ... --log FILE                    every packet that came, for the comparison with the simulator's trace
 *
 * host   says what a title says about its game when it is asked, takes who wants in, tells all who is there twice a second
 * join   looks for games as the title does (a broadcast), every 0.5 s until H's is among them, joins him, then plays with everybody he names
 * look   asks as well, and looks at everybody who answers (np_vlan_look); the game itself asks only once: idle, and the order "ask"
 * In a match every player sends to every other one 15.6 times a second, port 10029: the host 400-820 bytes, the others 80-220.
 *
 * Orders from the standard input, one a line; it ends with its input.
 *   add N ip     play with N at this address, no lobby needed        drop N      no more
 *   look N ip    look at this address, blind N: no more               host N      N is the host now (after the old one left)
 *   ask          empty the list, ask once by broadcast, look at everybody who answers: the game's list when it opens, and its REFRESH
 *   win K        packets from here on count for window K (0 = none)   pause | go  send nothing at all for a while
 *   rate R       so many packets a second to each: the game sends more the more frames it makes, 15.6 at 60, 30 at 120, 60 at 240
 *   side K L     with each packet of the match K more of L bytes (np_vlan_side): the program's own, as the designs of the cars. 0 0: none
 *   talk L MS    one of L bytes every MS ms to everybody, whatever the match does: a voice (voice_chat.c). 0 0: he is silent
 *   bell         from here on measure what Windows itself needs to wake a thread that waits for a packet: the PC's part of the delay ("wake")
 *   stat         one line: {"n":..}                                   end | leave the result and the end; leave: tells the others
 * Times are milliseconds of the clock all programs share (QueryPerformanceCounter; Python's time.perf_counter() * 1000).
 */
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <mmsystem.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../libs/network/np_vlan.h"

enum { PORT = 10029, MAX_N = 1200, WINS = 16, HIST = 400 };

#pragma pack(push, 1)
typedef struct { char magic[4]; uint8_t kind, win; uint16_t from, to, flags; uint32_t no; int64_t sent, first; uint32_t epoch, sum; uint16_t len; } head_t;
typedef struct { uint16_t n; uint8_t ip[4]; } who_t;
#pragma pack(pop)

typedef struct { uint32_t sent, nowhere, got, twice, late; double gap; float* d; uint32_t nd, cap; } win_t;
typedef struct { float t; int state, bars, rtt, jitter, loss; } hist_t;
typedef struct {
    uint8_t ip[4]; int member, look; double listed;
    double known, first_out, first_in, first_ms, up, bars, no;      /* when: told of him, first packet to him, first from him, how long that one took; quality said up, bars, no way */
    uint32_t no_out, top, epoch, restarts, total; uint8_t* seen; double last_in, reborn;
    uint32_t side_no, side_out, side_refused, side_got, side_twice; uint8_t* side_seen;
    win_t* w[WINS]; hist_t* h; int nh; np_vlan_quality_t q;
} peer_t;

static peer_t* s_p[MAX_N];
static int s_side, s_side_len; static volatile int s_talk, s_talk_ms; static int s_me, s_hosting, s_want, s_looking, s_ask, s_in, s_boss, s_pause, s_quit, s_leave; static volatile int s_mute;
static volatile LONG s_win;
static double s_tick = 1000 / 15.625, s_stall /* how late Windows woke us at worst: this PC is busy, and what is measured then says little */, s_ms, s_start, s_joined, s_looked; static uint32_t s_epoch;
static double s_win_from[WINS];
static uint32_t s_bad, s_wrong, s_strange;       /* damaged; for somebody else; from somebody else than it says */
static SRWLOCK s_lock = SRWLOCK_INIT; static HANDLE s_wake;
static FILE* s_log; static struct { uint16_t from; uint32_t no; int64_t sent, got; } *s_rec; static uint32_t s_nrec, s_crec;
static struct { char kind; int n; uint8_t ip[4]; } s_todo[256]; static int s_ntodo;

static SOCKET s_bell; static float* s_wakes; static volatile LONG s_nwake; enum { WAKES = 100000 };

static int64_t ticks(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
static double now(void) { return (double)ticks() * s_ms; }
/* Waits for the event or for so long, to half a millisecond. */
static void nap(double ms, HANDLE wake)
{
    static __declspec(thread) HANDLE h; if (!h) h = CreateWaitableTimerExW(NULL, NULL, 2 /* high resolution */, TIMER_ALL_ACCESS);
    LARGE_INTEGER d; d.QuadPart = ms > 0 ? -(LONGLONG)(ms * 1e4) : 0; SetWaitableTimer(h, &d, 0, NULL, NULL, FALSE);
    const HANDLE both[2] = { h, wake }; WaitForMultipleObjects(wake ? 2 : 1, both, FALSE, INFINITE);
}
static uint32_t sum_of(const uint8_t* b, uint32_t n) { uint32_t s = 2166136261u; for (uint32_t i = 0; i < n; i++) s = (s ^ b[i]) * 16777619u; return s; }
static uint32_t rnd(void) { static uint32_t x; if (!x) x = s_epoch | 1; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }

static peer_t* peer(int n) { if (n < 1 || n >= MAX_N) return NULL; if (!s_p[n]) { s_p[n] = (peer_t*)calloc(1, sizeof(peer_t)); s_p[n]->q.bars = -1; } return s_p[n]; }
static win_t* win(peer_t* p, int k) { if (!p->w[k]) p->w[k] = (win_t*)calloc(1, sizeof(win_t)); return p->w[k]; }

/* ---- the network, as the title sees it ---- */
static void on_packet(const uint8_t ip[4], const uint16_t from[2], const uint16_t to[2], const void* data, uint32_t len);
#ifdef WITH_SYSNET
void     sys_start(void (*fn)(const uint8_t ip[4], const uint16_t from[2], const uint16_t to[2], const void* data, uint32_t len));     /* stubs.c */
int      sys_send(const uint8_t ip[4], uint16_t port, const void* data, uint32_t len);
#endif
static int net_send(const uint8_t ip[4], const void* b, uint32_t len)
{
#ifdef WITH_SYSNET
    return sys_send(ip, PORT, b, len);
#else
    static const uint16_t port[2] = { PORT, 0 }; return np_vlan_send(ip, port, port, b, len);
#endif
}

static int out(const uint8_t ip[4], char kind, int to, uint32_t no, int64_t first, int w, const void* more, uint32_t len);
static DWORD WINAPI talks(LPVOID unused)      /* a thread of its own, as the microphone has one */
{
    (void)unused; for (;;) {
        if (!s_talk) { Sleep(20); continue; }
        Sleep((DWORD)s_talk_ms); for (int n = 1; n < MAX_N; n++) {
            AcquireSRWLockExclusive(&s_lock); peer_t* p = s_p[n]; if (!p || !p->member) { ReleaseSRWLockExclusive(&s_lock); continue; } uint8_t ip[4]; memcpy(ip, p->ip, 4); const uint32_t no = ++p->side_no; ReleaseSRWLockExclusive(&s_lock);
            const int went = out(ip, 'X', n, no, 0, 0, NULL, (uint32_t)s_talk); AcquireSRWLockExclusive(&s_lock); if (went) p->side_out++; else p->side_refused++; ReleaseSRWLockExclusive(&s_lock); } }
}
static int out(const uint8_t ip[4], char kind, int to, uint32_t no, int64_t first, int w, const void* more, uint32_t len)
{
    uint8_t b[2048]; head_t* h = (head_t*)b; memset(h, 0, sizeof *h);
    memcpy(h->magic, "NTq1", 4); h->kind = (uint8_t)kind; h->win = (uint8_t)w; h->from = (uint16_t)s_me; h->to = (uint16_t)to; h->no = no; h->first = first; h->epoch = s_epoch;
    if (more) { memcpy(b + sizeof *h, more, len); len += sizeof *h; }
    else for (uint32_t i = sizeof *h, x = no * 2654435761u; i < len; i++) { x = x * 1103515245u + 12345u; b[i] = (uint8_t)(x >> 16); }
    if (len < sizeof *h) len = sizeof *h;
    h->len = (uint16_t)len; h->sent = ticks(); h->sum = sum_of(b, len);
    return kind == 'X' ? np_vlan_side(ip, b, len) : net_send(ip, b, len);
}
/* The title's own two packets about games, as np_vlan.c and the server expect them (our notes 2.1; lengths lowest byte first): the search, 160 bytes; what a host
 * answers, 300 bytes, with a head_t of ours where the title says what its game is like. It is the same every time, as the title's is while nothing changes. */
static void search(void) { static const uint8_t all[4] = { 255, 255, 255, 255 }, b[160] = { 0xC3, 0x81, 156, 0, 0, 0x19 }; net_send(all, b, sizeof b); }
static void my_game(const uint8_t ip[4])
{
    uint8_t b[300] = { 0xC3, 0x81, 296 & 255, 296 >> 8, 0, 0x1A, 294 & 255, 294 >> 8, 1, 0x80, 160 }; np_vlan_ip(b + 112, 0); b[172] = 2; b[173] = 0x80; b[174] = 124;
    head_t* h = (head_t*)(b + 176); memcpy(h->magic, "NTq1", 4); h->kind = 'H'; h->from = (uint16_t)s_me; h->epoch = s_epoch; h->len = 124; h->sum = sum_of(b + 176, 124); net_send(ip, b, sizeof b);
}

static void member(int n, const uint8_t ip[4], int on)
{
    peer_t* p = peer(n); if (!p || n == s_me) return;
    if (on && (!p->member || memcmp(p->ip, ip, 4))) { memcpy(p->ip, ip, 4); p->member = 1; p->known = now(); p->no_out = 0; p->first_out = 0; p->up = p->bars = p->no = 0; }
    if (!on) p->member = 0;
}
static void set_host(int n) { uint8_t me[4]; np_vlan_ip(me, 0); s_boss = n; np_vlan_set_host(n == s_me ? me : n && s_p[n] ? s_p[n]->ip : NULL); }
static void todo(char kind, int n, const uint8_t ip[4]) { if (s_ntodo < 256) { s_todo[s_ntodo].kind = kind; s_todo[s_ntodo].n = n; memcpy(s_todo[s_ntodo].ip, ip, 4); s_ntodo++; } SetEvent(s_wake); }

static void game_packet(peer_t* p, const head_t* h, double t)
{
    if (h->epoch != p->epoch) { if (p->epoch) p->restarts++; p->epoch = h->epoch; p->reborn = t; p->top = 0; p->first_in = 0; free(p->seen); p->seen = NULL; }
    if (!p->seen) p->seen = (uint8_t*)calloc(1, 32768);
    if (h->no >= 262144) return;
    win_t* w = win(p, h->win < WINS ? h->win : 0);
    if (p->seen[h->no >> 3] >> (h->no & 7) & 1) { w->twice++; return; }
    p->seen[h->no >> 3] |= (uint8_t)(1 << (h->no & 7));
    if (!p->first_in) { p->first_in = t; p->first_ms = t - (double)h->first * s_ms; p->last_in = t; }
    if (h->no < p->top) w->late++; else p->top = h->no;
    w->got++; p->total++;
    if (w->nd == w->cap) { w->cap = w->cap ? w->cap * 2 : 256; w->d = (float*)realloc(w->d, w->cap * sizeof(float)); }
    w->d[w->nd++] = (float)(t - (double)h->sent * s_ms);
    { const int k = (int)s_win; const double from = p->last_in > s_win_from[k] ? p->last_in : s_win_from[k]; win_t* r = win(p, k); if (t - from > r->gap) r->gap = t - from; }       /* silences count for the window we are in */
    p->last_in = t;
}
/* The program's own packets, on the network's thread. */
static void on_side(const uint8_t ip[4], const void* data, uint32_t len)
{
    static uint8_t b[2048]; head_t* h = (head_t*)b; AcquireSRWLockExclusive(&s_lock); if (len < sizeof *h || len > sizeof b) { s_bad++; goto out; }
    memcpy(b, data, len); const uint32_t sum = h->sum; h->sum = 0; peer_t* p = peer(h->from);
    if (memcmp(h->magic, "NTq1", 4) || h->kind != 'X' || h->len != len || sum_of(b, len) != sum || h->no >= 262144 || !p) { s_bad++; goto out; }
    if (h->to != s_me) { s_wrong++; goto out; }
    if (memcmp(p->ip, ip, 4)) { s_strange++; goto out; }
    if (!p->side_seen) p->side_seen = (uint8_t*)calloc(1, 32768);
    if (p->side_seen[h->no >> 3] >> (h->no & 7) & 1) p->side_twice++; else p->side_got++;
    p->side_seen[h->no >> 3] |= (uint8_t)(1 << (h->no & 7));
out:
    ReleaseSRWLockExclusive(&s_lock);
}
/* On the network's thread. */
static void on_packet(const uint8_t ip[4], const uint16_t from[2], const uint16_t to[2], const void* data, uint32_t len)
{
    const int64_t tk = ticks(); const double t = (double)tk * s_ms; static __declspec(thread) uint8_t b[2048]; head_t* h = (head_t*)b;
    AcquireSRWLockExclusive(&s_lock);
    if (len < sizeof *h || len > sizeof b || from[0] != PORT || to[0] != PORT) { s_bad++; goto out; }
    memcpy(b, data, len);
    if (b[0] == 0xC3 && b[1] == 0x81 && !b[4]) {      /* about games: somebody looks for one, or what a host says about his */
        if (b[5] == 0x19 && len == 160) { if (s_hosting && !s_mute) todo('H', 0, ip); goto out; }
        if (b[5] != 0x1A || len != 300 || memcmp(b + 112, ip, 4)) { s_bad++; goto out; } len = 124; memmove(b, b + 176, len); }
    const uint32_t sum = h->sum; h->sum = 0;
    if (memcmp(h->magic, "NTq1", 4) || h->len != len || sum_of(b, len) != sum || !h->from || h->from >= MAX_N) { s_bad++; goto out; }
    if (h->to && h->to != s_me) { s_wrong++; goto out; }
    peer_t* p = peer(h->from);
    switch (h->kind) {
    case 'H': if (s_looking && !p->look) { memcpy(p->ip, ip, 4); p->look = 1; p->known = t; }
              if (s_want == h->from && !s_boss) { memcpy(p->ip, ip, 4); s_boss = h->from; todo('S', h->from, ip); } break;
    case 'J': if (s_hosting) { member(h->from, ip, 1); todo('R', 0, ip); } break;
    case 'R': if (s_want && h->from == s_boss) {
                  const who_t* l = (const who_t*)(b + sizeof *h); for (uint32_t i = 0; i < (len - sizeof *h) / sizeof *l; i++) if (l[i].n == s_me) s_in = 1; else { member(l[i].n, l[i].ip, 1); if (peer(l[i].n)) peer(l[i].n)->listed = t; }
                  for (int n = 1; n < MAX_N; n++) if (s_p[n] && s_p[n]->member && s_p[n]->listed != t && t - s_p[n]->known > 2000) s_p[n]->member = 0;       /* the host's list is the truth */
                  if (s_in && !s_joined) s_joined = t; } break;
    case 'G': if (memcmp(p->ip, ip, 4) && p->member) s_strange += h->epoch == p->epoch && t - p->reborn > 10000; else if (!p->member) memcpy(p->ip, ip, 4);      /* a program that started again has another address: the host says so in a moment */
              if (s_log && h->no) { if (s_nrec == s_crec) { s_crec = s_crec ? s_crec * 2 : 4096; s_rec = realloc(s_rec, s_crec * sizeof *s_rec); } s_rec[s_nrec].from = h->from; s_rec[s_nrec].no = h->no; s_rec[s_nrec].sent = h->sent; s_rec[s_nrec++].got = tk; }
              game_packet(p, h, t); break;
    case 'L': p->member = 0; break;
    case 'X': s_bad++; break;                   /* not for the title */
    }
out:
    ReleaseSRWLockExclusive(&s_lock);
}

/* ---- what is known of the connections ---- */
static DWORD WINAPI watch(LPVOID u)
{
    (void)u;
    for (;; nap(5, NULL)) for (int n = 1; n < MAX_N; n++) {
        peer_t* p = s_p[n]; if (!p || !(p->member || p->look)) continue;
        if (p->look) np_vlan_look(p->ip);
        np_vlan_quality_t q; memset(&q, 0, sizeof q); if (!np_vlan_quality(p->ip, &q)) continue;
        const double t = now(); AcquireSRWLockExclusive(&s_lock);
        if (!p->up && (q.state == 2 || q.state == 3)) p->up = t;
        if (!p->bars && q.bars > 0) p->bars = t;
        if (q.state == 4 && p->q.state != 4) p->no = t;
        if ((q.state != p->q.state || q.bars != p->q.bars || !p->nh) && p->nh < HIST) { if (!p->h) p->h = (hist_t*)malloc(HIST * sizeof(hist_t)); p->h[p->nh++] = (hist_t){ (float)(t - s_start), q.state, q.bars, q.rtt_ms, q.jitter_ms, q.loss_pm }; }
        p->q = q; ReleaseSRWLockExclusive(&s_lock);
    }
}

/* As urgent as the network's own thread (np_vlan.c): if Windows lets this one wait, that one waited too, and what was measured says nothing. */
static double s_held;
static DWORD WINAPI pulse(LPVOID u)
{
    (void)u; SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL); for (;;) { const double t = now(); nap(10, NULL); const double late = now() - t - 10; if (late > s_held) s_held = late; }
}
/* A thread as the title's, of normal priority, waits in recv; another one sends it the time. No code of ours in between. */
static DWORD WINAPI wakes(LPVOID u)
{
    (void)u; int64_t at; for (;;) if (recv(s_bell, (char*)&at, sizeof at, 0) == sizeof at && s_nwake < WAKES) { s_wakes[s_nwake] = (float)((double)(ticks() - at) * s_ms); InterlockedIncrement(&s_nwake); }
}
static DWORD WINAPI rings(LPVOID u)
{
    (void)u; struct sockaddr_in a; int l = sizeof a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); s_bell = socket(AF_INET, SOCK_DGRAM, 0); s_wakes = (float*)malloc(WAKES * sizeof(float));
    if (bind(s_bell, (struct sockaddr*)&a, l) || getsockname(s_bell, (struct sockaddr*)&a, &l) || connect(s_bell, (struct sockaddr*)&a, l)) return 1;
    CloseHandle(CreateThread(NULL, 0, wakes, NULL, 0, NULL)); SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    for (;; nap(7, NULL)) { const int64_t t = ticks(); send(s_bell, (const char*)&t, sizeof t, 0); }
}

/* ---- saying it ---- */
typedef struct { char* b; size_t n, cap; } text_t;
static void put(text_t* t, const char* f, ...)
{
    va_list a; va_start(a, f); if (t->cap - t->n < 4096) { t->cap = t->cap * 2 + 65536; t->b = (char*)realloc(t->b, t->cap); }
    t->n += (size_t)vsnprintf(t->b + t->n, t->cap - t->n, f, a); va_end(a);
}
static int by_size(const void* a, const void* b) { const float x = *(const float*)a, y = *(const float*)b; return (x > y) - (x < y); }
static double cpu_ms(void) { FILETIME c, e, k, u; GetProcessTimes(GetCurrentProcess(), &c, &e, &k, &u); return ((double)k.dwLowDateTime + (double)u.dwLowDateTime + 4294967296.0 * ((double)k.dwHighDateTime + (double)u.dwHighDateTime)) / 1e4; }
static void say(int full)
{
    text_t t = { 0 }; uint8_t ip[4]; np_vlan_ip(ip, 0); AcquireSRWLockExclusive(&s_lock);
    put(&t, "{\"n\":%d,\"ip\":\"%u.%u.%u.%u\",\"state\":%d,\"in\":%d,\"joined\":%.1f,\"looked\":%.1f,\"start\":%.1f,\"now\":%.1f,\"cpu\":%.0f,\"stall\":%.1f,\"bad\":%u,\"wrong\":%u,\"strange\":%u,\"p\":{", s_me, ip[0], ip[1], ip[2], ip[3], np_vlan_state(), s_in, s_joined, s_looked, s_start, now(), cpu_ms(), s_held > s_stall ? s_held : s_stall, s_bad, s_wrong, s_strange);
    for (int n = 1, k = 0; n < MAX_N; n++) {
        peer_t* p = s_p[n]; if (!p || (!p->known && !p->total)) continue;
        put(&t, "%s\"%d\":{\"ip\":\"%u.%u.%u.%u\",\"member\":%d,\"total\":%u,\"q\":[%d,%d,%d,%d,%d],\"known\":%.1f,\"first_out\":%.1f,\"first_in\":%.1f,\"first_ms\":%.2f,\"up\":%.1f,\"bars\":%.1f,\"no\":%.1f,\"last_in\":%.1f", k++ ? "," : "", n, p->ip[0], p->ip[1], p->ip[2], p->ip[3], p->member, p->total,
            p->q.state, p->q.bars, p->q.rtt_ms, p->q.jitter_ms, p->q.loss_pm, p->known, p->first_out, p->first_in, p->first_ms, p->up, p->bars, p->no, p->last_in);
        if (full) {
            put(&t, ",\"side\":[%u,%u,%u,%u],\"restarts\":%u,\"hist\":[", p->side_out, p->side_refused, p->side_got, p->side_twice, p->restarts); for (int i = 0; i < p->nh; i++) put(&t, "%s[%.0f,%d,%d,%d,%d,%d]", i ? "," : "", p->h[i].t, p->h[i].state, p->h[i].bars, p->h[i].rtt, p->h[i].jitter, p->h[i].loss);
            put(&t, "],\"w\":{");
            for (int i = 0, c = 0; i < WINS; i++) { win_t* w = p->w[i]; if (!w) continue;
                double s = 0; for (uint32_t j = 0; j < w->nd; j++) s += w->d[j]; if (w->nd) qsort(w->d, w->nd, sizeof(float), by_size);
#define Q(x) (w->nd ? w->d[(uint32_t)((w->nd - 1) * (x))] : 0.f)
                put(&t, "%s\"%d\":{\"sent\":%u,\"nowhere\":%u,\"got\":%u,\"twice\":%u,\"late\":%u,\"gap\":%.1f,\"min\":%.3f,\"avg\":%.3f,\"p50\":%.3f,\"p95\":%.3f,\"p99\":%.3f,\"max\":%.3f}", c++ ? "," : "", i, w->sent, w->nowhere, w->got, w->twice, w->late, w->gap, Q(0), w->nd ? s / w->nd : 0, Q(.5), Q(.95), Q(.99), Q(1)); }
            put(&t, "}"); }
        put(&t, "}");
    }
    put(&t, "}"); if (full && s_nwake) { const uint32_t n = (uint32_t)s_nwake; double s = 0; for (uint32_t i = 0; i < n; i++) s += s_wakes[i]; qsort(s_wakes, n, sizeof(float), by_size); put(&t, ",\"wake\":[%.3f,%.3f,%.3f]", s / n, s_wakes[(uint32_t)((n - 1) * .99)], s_wakes[n - 1]); }
    put(&t, "}\n"); ReleaseSRWLockExclusive(&s_lock); fwrite(t.b, 1, t.n, stdout); fflush(stdout); free(t.b);
}

static int address(const char* s, uint8_t ip[4]) { unsigned a, b, c, d; if (sscanf(s, "%u.%u.%u.%u", &a, &b, &c, &d) != 4) return 0; ip[0] = (uint8_t)a; ip[1] = (uint8_t)b; ip[2] = (uint8_t)c; ip[3] = (uint8_t)d; return 1; }
static DWORD WINAPI orders(LPVOID u)
{
    (void)u; char l[256];
    while (fgets(l, sizeof l, stdin)) {
        char c[32] = "", a[64] = ""; int n = 0, k = 0; uint8_t ip[4] = { 0 }; if (sscanf(l, "%31s", c) != 1) continue;
        if (!strcmp(c, "stat")) { say(0); continue; }
        AcquireSRWLockExclusive(&s_lock); int host = 0, out_ = 0;
        if (!strcmp(c, "win") && sscanf(l, "%*s %d", &n) == 1 && n >= 0 && n < WINS) {
            for (int i = 1; i < MAX_N; i++) if (s_p[i] && s_p[i]->first_in && s_p[i]->member) { const double t = now(), from = s_p[i]->last_in > s_win_from[s_win] ? s_p[i]->last_in : s_win_from[s_win]; win_t* w = win(s_p[i], (int)s_win); if (t - from > w->gap) w->gap = t - from; }     /* the silence that is not over yet */
            s_win_from[n] = now(); InterlockedExchange(&s_win, n); }
        else if (!strcmp(c, "add") && sscanf(l, "%*s %d %63s", &n, a) == 2 && address(a, ip)) { member(n, ip, 1); SetEvent(s_wake); }
        else if (!strcmp(c, "drop") && sscanf(l, "%*s %d", &n) == 1) member(n, ip, 0);
        else if (!strcmp(c, "look") && sscanf(l, "%*s %d %63s", &n, a) == 2 && address(a, ip)) { peer_t* p = peer(n); if (p) { memcpy(p->ip, ip, 4); p->look = 1; p->known = now(); } }
        else if (!strcmp(c, "ask")) { for (int i = 1; i < MAX_N; i++) if (s_p[i]) { peer_t* p = s_p[i]; p->look = 0; p->known = p->up = p->bars = p->no = 0; } s_looking = s_ask = 1; }
        else if (!strcmp(c, "blind") && sscanf(l, "%*s %d", &n) == 1) { if (peer(n)) peer(n)->look = 0; }
        else if (!strcmp(c, "host") && sscanf(l, "%*s %d", &n) == 1) host = n;
        else if (!strcmp(c, "mute") && sscanf(l, "%*s %d", &n) == 1) s_mute = n;      /* the match loads: the title does not say what its room is like */
        else if (!strcmp(c, "out")) { for (int i = 1; i < MAX_N; i++) if (s_p[i]) s_p[i]->member = 0; s_hosting = s_want = s_in = s_mute = 0; out_ = 1; }      /* left the room, the program goes on */
        else if (!strcmp(c, "pause")) s_pause = 1;
        else if (!strcmp(c, "go")) s_pause = 0;
        else if (!strcmp(c, "side") && sscanf(l, "%*s %d %d", &n, &s_side_len) == 2) s_side = n;
        else if (!strcmp(c, "talk") && sscanf(l, "%*s %d %d", &n, &k) == 2) { s_talk_ms = k; s_talk = n; }
        else if (!strcmp(c, "bell")) CloseHandle(CreateThread(NULL, 0, rings, NULL, 0, NULL));
        else if (!strcmp(c, "rate") && atof(l + 4) >= 1) s_tick = 1000 / atof(l + 4);
        else if (!strcmp(c, "end")) s_quit = 1;
        else if (!strcmp(c, "leave")) s_leave = s_quit = 1;
        else fprintf(stderr, "[player] what? %s", l);
        if (host) { s_hosting = host == s_me; if (!s_hosting) s_want = host; s_in = 1; }
        ReleaseSRWLockExclusive(&s_lock); if (host) set_host(host); if (out_) set_host(0); SetEvent(s_wake);
    }
    _exit(0);       /* whoever started us is gone */
}

static void answer(void)
{
    for (;;) {
        AcquireSRWLockExclusive(&s_lock); if (!s_ntodo) { ReleaseSRWLockExclusive(&s_lock); return; }
        const char kind = s_todo[0].kind; const int n = s_todo[0].n; uint8_t ip[4]; memcpy(ip, s_todo[0].ip, 4); memmove(s_todo, s_todo + 1, (size_t)--s_ntodo * sizeof s_todo[0]);
        who_t l[64]; uint32_t c = 0; uint8_t to[64][4];
        if (kind == 'R') { np_vlan_ip(l[0].ip, 0); l[0].n = (uint16_t)s_me; c = 1; for (int i = 1; i < MAX_N && c < 64; i++) if (s_p[i] && s_p[i]->member) { l[c].n = (uint16_t)i; memcpy(l[c++].ip, s_p[i]->ip, 4); } }
        for (uint32_t i = 1; i < c; i++) memcpy(to[i], l[i].ip, 4);
        ReleaseSRWLockExclusive(&s_lock);
        if (kind == 'H') my_game(ip);
        if (kind == 'S') { set_host(n); out(ip, 'J', n, 0, 0, 0, NULL, 100); }
        for (uint32_t i = 1; i < c; i++) out(to[i], 'R', l[i].n, 0, 0, 0, l, c * sizeof l[0]);
    }
}

int main(int argc, char** argv)
{
    LARGE_INTEGER f; QueryPerformanceFrequency(&f); s_ms = 1000.0 / (double)f.QuadPart; s_start = now(); s_epoch = (uint32_t)(ticks() * 2654435761u) | 1;
    const char* role = argc > 2 ? argv[2] : ""; s_me = argc > 1 ? atoi(argv[1]) : 0; if (s_me < 1 || s_me >= MAX_N || !*role) { fprintf(stderr, "player N host | join H | look | idle [--log FILE]\n"); return 2; }
    s_hosting = !strcmp(role, "host"); const int always = s_looking = !strcmp(role, "look"); if (!strcmp(role, "join") && argc > 3) s_want = atoi(argv[3]);
    const char* log = NULL; for (int i = 3; i + 1 < argc; i++) if (!strcmp(argv[i], "--log")) { log = argv[i + 1]; s_log = fopen(log, "w"); }
    s_wake = CreateEventW(NULL, FALSE, FALSE, NULL); timeBeginPeriod(1);       /* as the game does (boot_main.cpp) */
#ifdef WITH_SYSNET
    sys_start(on_packet);
#else
    np_vlan_handlers(on_packet);
#endif
    np_vlan_side_to(NP_VLAN_SHARE, on_side);
    if (!np_vlan_on()) { fprintf(stderr, "PS3_NET_LAN is not set\n"); return 2; }
    CloseHandle(CreateThread(NULL, 0, orders, NULL, 0, NULL));
    while (np_vlan_state() != NP_VLAN_JOINED && !s_quit) nap(5, NULL);
    if (s_hosting) { s_in = 1; search(); set_host(s_me); }       /* the title has looked for games before it makes one: its list and CREATE GAME are one page */
    CloseHandle(CreateThread(NULL, 0, watch, NULL, 0, NULL)); CloseHandle(CreateThread(NULL, 0, pulse, NULL, 0, NULL)); CloseHandle(CreateThread(NULL, 0, talks, NULL, 0, NULL));
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    double next = now() + rnd() % 64, half = now();
    while (!s_quit) {
        const int early = now() < next; nap(next - now(), s_wake); double t = now(); if (early && t - next > s_stall) s_stall = t - next;
        answer(); t = now(); if (t < next) continue;
        next = t - next > 500 ? t + s_tick : next + s_tick;
        if (s_ask) { s_ask = 0; s_looked = t; search(); }
        const int w = (int)s_win;
        if (!s_pause) for (int n = 1; n < MAX_N; n++) {
            AcquireSRWLockExclusive(&s_lock); peer_t* p = s_p[n]; if (!p || !p->member) { ReleaseSRWLockExclusive(&s_lock); continue; }
            uint8_t ip[4]; memcpy(ip, p->ip, 4); if (!p->first_out) p->first_out = now(); const uint32_t no = ++p->no_out; const int64_t first = (int64_t)(p->first_out / s_ms); win(p, w)->sent++;
            ReleaseSRWLockExclusive(&s_lock);
            if (!out(ip, 'G', n, no, first, w, NULL, s_hosting ? 400 + rnd() % 421 : 80 + rnd() % 141)) { AcquireSRWLockExclusive(&s_lock); win(p, w)->nowhere++; ReleaseSRWLockExclusive(&s_lock); }
            for (int k = 0; k < s_side; k++) { const int went = out(ip, 'X', n, ++p->side_no, 0, 0, NULL, (uint32_t)s_side_len); AcquireSRWLockExclusive(&s_lock); if (went) p->side_out++; else p->side_refused++; ReleaseSRWLockExclusive(&s_lock); }
        }
        if (t < half) continue;
        half = t + 500; if (s_pause) continue;
        if (always || (s_want && !s_boss)) { if (!s_looked) s_looked = t; search(); }
        else if (s_want && s_boss && !s_in && s_p[s_boss]) out(s_p[s_boss]->ip, 'J', s_boss, 0, 0, 0, NULL, 100);
        if (s_hosting) { static const uint8_t none[4]; AcquireSRWLockExclusive(&s_lock); todo('R', 0, none); ReleaseSRWLockExclusive(&s_lock); }
    }
    if (s_leave) for (int n = 1; n < MAX_N; n++) if (s_p[n] && s_p[n]->member) out(s_p[n]->ip, 'L', n, 0, 0, 0, NULL, 60);
    say(1);
    if (s_log) { AcquireSRWLockExclusive(&s_lock); for (uint32_t i = 0; i < s_nrec; i++) fprintf(s_log, "%u %d %u %lld %lld\n", s_rec[i].from, s_me, s_rec[i].no, (long long)s_rec[i].sent, (long long)s_rec[i].got); fclose(s_log); ReleaseSRWLockExclusive(&s_lock); }
    np_vlan_stop(); fflush(stdout); _exit(0);
}
