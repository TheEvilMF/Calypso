// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * np_path.c in a made-up network: routers of every kind, delay, loss, a server that brings players together, players who come, go, move and start
 * again. The time is made up, too: minutes take milliseconds, and every run is the same. From ps3recomp:
 *   clang-cl /nologo /O2 /std:c17 /D_CRT_SECURE_NO_WARNINGS /Fe:test_np_path.exe libs/network/tests/test_np_path.c
 *   test_np_path.exe [-v] [name of a test] [seed]        -v: every line the paths would write into the log
 */
#include "../np_path.c"
#include <stdlib.h>

/* ---- the world ---- */

enum { OPEN, ADDR, PORT, SYM };                  /* what a router lets in: everybody / who we have written to / ... from exactly there / that, and every receiver sees another port of ours */
static const char* const TYPE[] = { "open", "address", "port", "symmetric" };
enum { MAXP = 80, FLOWS = 6000 };
typedef struct { uint32_t lan, rem; uint16_t port, rport, ext; uint64_t last; } flow_t;
typedef struct { int kind, hair; uint32_t ip; uint64_t delay, jitter; double lose_out, lose_in, kbs; int cut; uint64_t busy, cut_end; uint16_t next; uint64_t hold; flow_t* f; int nf; } house_t;
typedef struct { uint32_t sent, got, twice, wrong, nowhere; uint64_t since, first_sent, first_got, last, gap, sum, worst; uint8_t* seen; uint32_t no, epoch; } pair_t;
typedef struct { np_net* n; int house, on, asleep, probed, meets; uint64_t tcp; uint32_t lan; uint16_t port, ip, seen, door; uint64_t skew, late, wake; uint32_t epoch, answers; } player_t;
enum { E_PACKET, E_MEET, E_PEER, E_NOBODY, E_PROBE, E_SEND, E_AGAIN };
typedef struct { uint64_t t, no; int what, a, b, asked, nc; uint32_t from; uint16_t fport; uint32_t len, epoch; uint8_t* d; uint8_t secret[16]; np_cand c[4]; } ev_t;

static house_t H[MAXP]; static player_t P[MAXP]; static int nh, np; static pair_t* T[MAXP][MAXP]; static uint64_t period[MAXP][MAXP]; static uint32_t size_of[MAXP][MAXP];
static ev_t* heap; static int nev, cev; static uint64_t W, evno; static int server_on, server_late[MAXP]; static uint64_t met[MAXP][MAXP]; static uint64_t server_delay;
static int verbose, failed, checks; static uint64_t rng; static uint32_t npack, nagain, ncarried, stranger, stranger_b, leaks; static const char* test; static int tap; static uint8_t* taken[4096]; static uint32_t taken_len[4096], ntaken; static int taken_to[4096];
static uint32_t say_n; static char said[64][200]; static uint32_t side_no, side_got[2], side_bad; static uint8_t side_seen[1 << 13]; static int side_lost;      /* t_side */

static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 7; rng ^= rng << 17; return (uint32_t)(rng >> 16); }
static double frac(void) { return (double)rnd() / 4294967296.0; }
static uint64_t upto(uint64_t v) { return v ? (uint64_t)(frac() * (double)v) : 0; }
static void check(int ok, const char* f, ...) { checks++; if (ok) return; failed++; va_list v; va_start(v, f); printf("  FAIL %s (%.3f s): ", test, (double)(W % S(100000)) / 1e6); vprintf(f, v); printf("\n"); va_end(v); }

static ev_t* push(uint64_t t, int what)
{
    if (nev == cev) { cev = cev ? cev * 2 : 4096; heap = realloc(heap, (size_t)cev * sizeof *heap); }
    ev_t e; memset(&e, 0, sizeof e); e.t = t; e.no = evno++; e.what = what; int i = nev++; while (i && (heap[(i - 1) / 2].t > t)) { heap[i] = heap[(i - 1) / 2]; i = (i - 1) / 2; } heap[i] = e; return &heap[i];
}
static int before(const ev_t* a, const ev_t* b) { return a->t < b->t || (a->t == b->t && a->no < b->no); }
static ev_t pop(void)
{
    const ev_t r = heap[0], l = heap[--nev]; int i = 0; for (;;) { int c = 2 * i + 1; if (c >= nev) break; if (c + 1 < nev && before(&heap[c + 1], &heap[c])) c++; if (!before(&heap[c], &l)) break; heap[i] = heap[c]; i = c; } if (nev) heap[i] = l; return r;
}

/* ---- routers ---- */

static int alive(const house_t* h, const flow_t* f) { return f->ext && W < f->last + h->hold; }
static uint16_t nat_out(house_t* h, uint32_t lan, uint16_t port, uint32_t rem, uint16_t rport)
{
    uint16_t ext = 0; int spare = -1;
    for (int i = 0; i < h->nf; i++) { flow_t* f = &h->f[i]; if (!alive(h, f)) { spare = i; f->ext = 0; continue; } if (f->lan != lan || f->port != port) continue; if (f->rem == rem && f->rport == rport) { f->last = W; return f->ext; } if (h->kind != SYM) ext = f->ext; }
    if (!ext) { int again = 1; ext = h->kind == SYM ? 0 : port; while (again) { if (!ext) ext = (uint16_t)(20000 + (h->next += (uint16_t)(1 + rnd() % 7)) % 20000); again = 0; for (int i = 0; i < h->nf; i++) if (alive(h, &h->f[i]) && h->f[i].ext == ext && (h->f[i].lan != lan || h->f[i].port != port || h->kind == SYM)) { again = 1; ext = 0; break; } } }
    if (spare < 0) { if (h->nf == FLOWS) { printf("too many flows\n"); exit(3); } spare = h->nf++; }
    h->f[spare] = (flow_t){ lan, rem, port, rport, ext, W }; return ext;
}
static int nat_in(house_t* h, uint16_t ext, uint32_t rem, uint16_t rport, uint32_t* lan, uint16_t* port)
{
    for (int i = 0; i < np; i++) if (&H[P[i].house] == h && P[i].door == ext && ext) { *lan = P[i].lan; *port = P[i].port; return 1; }      /* a door */
    for (int i = 0; i < h->nf; i++) { const flow_t* f = &h->f[i]; if (alive(h, f) && f->ext == ext && (h->kind == OPEN || (f->rem == rem && (h->kind == ADDR || f->rport == rport)))) { *lan = f->lan; *port = f->port; return 1; } }
    return 0;
}
static int home(uint32_t ip) { return ip >> 24 == 192 || ip >> 24 == 127; }
static np_addr v4(uint32_t ip, uint16_t port) { np_addr a; memset(&a, 0, sizeof a); a.fam = 4; p32(a.ip, ip); a.port = port; return a; }
#define SERVER 0x05050505u

/* ---- what np_path.c calls ---- */

static void net_out(void* u, const np_addr* to, const void* b, uint32_t len)
{
    const int i = (int)(intptr_t)u; player_t* p = &P[i]; house_t* h = &H[p->house]; const uint32_t ip = g32(to->ip); npack++; nagain += ((const uint8_t*)b)[1] >> 7; ncarried += len > NP_HEAD + 3 && (((const uint8_t*)b)[1] & 0x7F) == FORWARDED && (((const uint8_t*)b)[NP_HEAD + 3] & 0x7F) <= PONG;      /* pings and pongs the host passes on */
    check(to->fam == 4 && to->port && len >= 16 && len <= NP_WIRE_MAX && *(const uint8_t*)b == 0xCA, "a bad datagram: family %d, port %d, %u bytes", to->fam, to->port, len);
    if (home(ip)) {
        for (int k = 0; k < np; k++) if (P[k].house == p->house && P[k].lan == ip && P[k].port == to->port) { ev_t* e = push(W + 150 + upto(100), E_PACKET); e->a = k; e->b = i; e->from = p->lan; e->fport = p->port; e->len = len; e->d = malloc(len); memcpy(e->d, b, len); e->epoch = P[k].epoch; return; }
        leaks++; return; }
    if (ip == SERVER || ip == 0x09090909u) { if (ip != SERVER) { stranger++; stranger_b += len + 28; } return; }
    if (h->cut || (side_lost && (((const uint8_t*)b)[1] & 0x7F) == SIDE)) return;
    const uint16_t ext = nat_out(h, p->lan, p->port, ip, to->port); if (p->door) (void)ext;
    uint64_t t = W; if (h->kbs > 0) { if (h->busy < W) h->busy = W; if (h->busy > W + MS(150)) return; h->busy += (uint64_t)((len + 28) / h->kbs * 1000.0); t = h->busy; }      /* a line with a limit and a queue of 150 ms */
    if (frac() < h->lose_out) return;
    for (int k = 0; k < nh; k++) if (H[k].ip == ip) {
        if (k == p->house && !h->hair) return;
        ev_t* e = push(t + h->delay + upto(h->jitter) + (k == p->house ? 1000 : H[k].delay + upto(H[k].jitter)), E_PACKET); e->a = -1 - k; e->b = i; e->from = h->ip; e->fport = p->door && h->kind != SYM ? p->door : ext; e->asked = to->port; e->len = len; e->d = malloc(len); memcpy(e->d, b, len); return; }
}
static void net_ask(void* u, uint16_t ip)
{
    const int i = (int)(intptr_t)u; if (H[P[i].house].cut) return;
    ev_t* e = push(W + H[P[i].house].delay + server_delay, E_MEET); e->a = i; e->b = ip; e = push(W, E_PROBE); e->a = i;
}
static void net_say(void* u, const char* l)
{
    const int i = (int)(intptr_t)u; if (verbose) printf("    %9.3f  %d: %s\n", (double)(W % S(100000)) / 1e6, i, l);
    snprintf(said[say_n++ % 64], sizeof said[0], "%d: %s", i, l); check(strlen(l) < 638, "a line too long");
}
static int heard_say(const char* s) { for (int i = 0; i < 64; i++) if (strstr(said[i], s)) return 1; return 0; }

/* ---- players ---- */

static uint64_t now_of(const player_t* p) { return W + p->skew; }
static void begin(int i)
{
    player_t* p = &P[i]; if (!p->n) p->n = malloc(sizeof(np_net)); np_net_init(p->n); p->n->user = (void*)(intptr_t)i; p->n->out = net_out; p->n->ask = net_ask; p->n->say = net_say; p->n->talk = verbose > 1;
    p->n->key[0] = (uint64_t)rnd() << 32 | rnd(); p->n->key[1] = (uint64_t)rnd() << 32 | rnd(); p->epoch++; p->on = 1; p->asleep = 0; p->skew = S(1000) + ((uint64_t)rnd() << 8); p->port = (uint16_t)(40000 + rnd() % 20000); p->seen = 0; np_net_me(p->n, now_of(p), p->ip); np_net_online(p->n, now_of(p), server_on);
    for (int k = 0; k < np; k++) if (T[k][i]) { T[k][i]->epoch = p->epoch; }
    ev_t* e = push(W, E_PROBE); e->a = i; e->asked = 1; e->epoch = p->epoch;
}
static int add(int house) { const int i = np++; memset(&P[i], 0, sizeof P[i]); P[i].house = house; P[i].lan = 0xC0A80100u + 10 + (uint32_t)i % 200; P[i].ip = (uint16_t)(0x0102 + i * 3); P[i].late = 300; begin(i); return i; }
static int router(int kind, uint64_t delay_ms) { house_t* h = &H[nh]; free(h->f); memset(h, 0, sizeof *h); h->f = calloc(FLOWS, sizeof(flow_t)); h->kind = kind; h->ip = 0x51020300u + (uint32_t)nh + 1; h->delay = MS(delay_ms); h->hold = S(30); h->next = (uint16_t)(rnd() % 9000); return nh++; }
static int lone(int kind, uint64_t delay_ms) { return add(router(kind, delay_ms)); }
static void world(const char* name)
{
    for (int i = 0; i < nev; i++) free(heap[i].d);
    for (int i = 0; i < MAXP; i++) { if (P[i].n) { free(P[i].n); P[i].n = NULL; } for (int k = 0; k < MAXP; k++) { if (T[i][k]) { free(T[i][k]->seen); free(T[i][k]); T[i][k] = NULL; } period[i][k] = 0; met[i][k] = 0; } server_late[i] = 0; }
    nev = nh = np = 0; server_on = 1; server_delay = MS(5); stranger = stranger_b = leaks = npack = nagain = ncarried = 0; W = S(100000); test = name; say_n = 0; memset(said, 0, sizeof said); tap = 0; for (uint32_t i = 0; i < ntaken; i++) free(taken[i]); ntaken = 0;
}
static pair_t* pair(int a, int b) { if (!T[a][b]) { T[a][b] = calloc(1, sizeof(pair_t)); T[a][b]->seen = calloc(1, 1 << 17); T[a][b]->epoch = P[b].epoch; } return T[a][b]; }
static void talk(int a, int b, double hz, uint32_t size) { pair(a, b); const int was = period[a][b] != 0; period[a][b] = hz > 0 ? (uint64_t)(1e6 / hz) : 0; size_of[a][b] = size; if (!was && hz > 0) { ev_t* e = push(W + upto(2000), E_SEND); e->a = a; e->b = b; } }
static void both(int a, int b) { talk(a, b, 15.6, 500); talk(b, a, 15.6, 150); }
static void server(int on) { server_on = on; for (int i = 0; i < np; i++) if (P[i].on && !P[i].asleep) np_net_online(P[i].n, now_of(&P[i]), on && !H[P[i].house].cut); }
static void line(int house, int on) { H[house].cut = !on; for (int i = 0; i < np; i++) if (P[i].on && P[i].house == house) np_net_online(P[i].n, now_of(&P[i]), on && server_on); }
static void mark(void) { for (int a = 0; a < np; a++) for (int b = 0; b < np; b++) if (T[a][b]) { pair_t* t = T[a][b]; t->sent = t->got = t->twice = t->wrong = t->nowhere = 0; t->gap = t->sum = t->worst = 0; t->first_sent = t->first_got = 0; t->last = t->since = W; } }
static uint32_t npair_got(int a, int b) { return T[a][b]->got; }

static void sane(int i)
{
    const np_net* n = P[i].n; uint32_t c = 0; int up = 0; static uint8_t seen[NP_BUFS + 1]; memset(seen, 0, sizeof seen);
    for (uint32_t k = n->free_first; k; k = n->buf[k - 1].next) { if (seen[k]++) { check(0, "a buffer is twice in a list"); return; } c++; }
    for (uint32_t k = n->rep_first; k; k = n->buf[k - 1].next) { if (seen[k]++) { check(0, "a buffer is twice in a list"); return; } c++; if (n->buf[k - 1].next) check(n->buf[k - 1].t <= n->buf[n->buf[k - 1].next - 1].t, "second copies out of order"); }
    for (int j = 0; j < n->np; j++) { const np_path* p = &n->p[j]; if (!n->ip[j]) { check(!p->ip && !p->nwait, "a free path is not empty"); continue; } int w = 0; for (uint32_t k = p->wait_first; k; k = n->buf[k - 1].next) { if (seen[k]++) { check(0, "a buffer is twice in a list"); return; } c++; w++; }
        check(w == p->nwait && p->ip == n->ip[j], "path %d: %d packets wait, it says %d", j, w, p->nwait); up += p->up; if (p->up) check(active(p) >= 0, "up without a way"); }
    check(c == NP_BUFS, "%u buffers of %d", c, NP_BUFS); check(up == n->nup, "%d paths up, it says %d", up, n->nup);
}

/* Not the title's: number u32 | who u8 | bytes made of the number. */
static void side(int i, const np_got* g)
{
    const uint8_t* d = g->data; const uint32_t no = g->len >= 6 ? g32(d) : 0; int ok = g->len >= 6 && no < sizeof side_seen * 8 && g->from == P[d[4]].ip && d[4] != i; for (uint32_t k = 5; ok && k < g->len; k++) ok = d[k] == (uint8_t)(no * 5 + k);
    if (!ok || side_seen[no >> 3] >> (no & 7) & 1) { side_bad++; return; }
    side_seen[no >> 3] |= (uint8_t)(1 << (no & 7)); side_got[i]++;
}
static int side_send(int a, int b, uint32_t len) { uint8_t d[4096]; const uint32_t no = side_no++; p32(d, no); d[4] = (uint8_t)a; for (uint32_t k = 5; k < len; k++) d[k] = (uint8_t)(no * 5 + k); return np_net_side(P[a].n, now_of(&P[a]), P[b].ip, d, len); }
static void deliver(int i, const np_got* g)
{
    int a = -1; for (int k = 0; k < np; k++) if (P[k].ip == g->from) a = k;
    check(a >= 0 && g->len >= 24, "a packet from nobody"); if (a < 0 || g->len < 24) return;
    pair_t* t = pair(a, i); const uint8_t* d = g->data; const uint32_t no = g32(d + 8); uint64_t at; memcpy(&at, d + 12, 8);
    int ok = (int)g32(d) == a && (int)g32(d + 4) == i && g->port[0] == 10029 && g->port[3] == 4444; for (uint32_t k = 24; k < g->len; k++) ok &= d[k] == (uint8_t)(no * 7 + k);
    if (!ok) { t->wrong++; check(0, "a damaged or misled packet, %d to %d", a, i); return; }
    if (no >= 1u << 20) return;
    if (t->seen[no >> 3] >> (no & 7) & 1) { t->twice++; check(0, "packet %u from %d to %d came twice", no, a, i); return; }
    t->seen[no >> 3] |= (uint8_t)(1 << (no & 7)); if (at >= t->since) { t->got++; if (!t->first_got) t->first_got = W; }
    if (t->last && W - t->last > t->gap) t->gap = W - t->last; t->last = W; t->sum += W - at; if (W - at > t->worst) t->worst = W - at;
}

/* The server: who asks gets brought together with the other one (S6-S8 of our notes). */
static int cands(int of, int to, np_cand* c)
{
    int n = 0; const player_t* p = &P[of]; const house_t* h = &H[p->house];
    if (H[P[to].house].ip == h->ip) { c[n].kind = NP_LAN; c[n++].a = v4(p->lan, p->port); }
    if (p->door) { c[n].kind = NP_DOOR; c[n++].a = v4(h->ip, p->door); }
    if (p->seen) { c[n].kind = NP_SEEN; c[n++].a = v4(h->ip, p->seen); }
    return n;
}
static void bring(int a, int b, int asked_a)
{
    uint8_t s[16]; for (int k = 0; k < 4; k++) p32(s + 4 * k, rnd()); met[a][b] = met[b][a] = W;
    for (int k = 0; k < 2; k++) { const int to = k ? b : a, of = k ? a : b; const uint64_t t = most(W + server_delay + H[P[to].house].delay + MS(server_late[to]), P[to].tcp); P[to].tcp = t; ev_t* e = push(t, E_PEER); e->a = to; e->b = P[of].ip; e->asked = k ? 0 : asked_a; memcpy(e->secret, s, 16); e->nc = cands(of, to, e->c); e->epoch = P[to].epoch; }
}
static void run_event(ev_t* e)
{
    player_t* p = e->a >= 0 ? &P[e->a] : NULL; np_got g;
    switch (e->what) {
    case E_PACKET: {
        int i = e->a; if (i < 0) { house_t* h = &H[-1 - i]; uint32_t lan; uint16_t port; if (h->cut || frac() < h->lose_in || !nat_in(h, (uint16_t)e->asked, e->from, e->fport, &lan, &port)) break; for (i = 0; i < np; i++) if (P[i].house == -1 - e->a && P[i].lan == lan && P[i].port == port) break; if (i == np) break; }
        p = &P[i]; if (!p->on || p->asleep) break;
        if (tap && ntaken < 4096) { taken[ntaken] = malloc(e->len); memcpy(taken[ntaken], e->d, e->len); taken_len[ntaken] = e->len; taken_to[ntaken++] = i; }
        const np_addr f = v4(e->from, e->fport); const int r = np_net_packet(p->n, now_of(p), &f, e->d, e->len, &g); if (r == 1) deliver(i, &g); else if (r == 2) side(i, &g); break; }
    case E_PROBE:
        if (e->asked && e->epoch != p->epoch) break;      /* an older life of his */
        if (p->on && !p->asleep && !H[p->house].cut && server_on) { p->seen = nat_out(&H[p->house], p->lan, p->port, SERVER, 1); if (p->door && H[p->house].kind != SYM) p->seen = p->door; p->n->seen = v4(H[p->house].ip, p->seen); for (int b = 0; b < np; b++) if (b != e->a && met[e->a][b] && W < met[e->a][b] + S(8) && p->probed != p->seen + 1) bring(e->a, b, 0); p->probed = p->seen + 1; }
        if (e->asked) { ev_t* x = push(W + S(5), E_PROBE); x->a = e->a; x->asked = 1; x->epoch = e->epoch; } break;
    case E_MEET: {
        if (!server_on || !p->on) break;
        p->meets++; int b = -1; for (int k = 0; k < np; k++) if (P[k].ip == e->b && P[k].on && !P[k].asleep && !H[P[k].house].cut) b = k;
        if (b < 0) { p->tcp = most(p->tcp, W + server_delay + H[p->house].delay); ev_t* x = push(p->tcp, E_NOBODY); x->a = e->a; x->b = e->b; break; }
        if (!met[e->a][b] || W >= met[e->a][b] + MS(1200)) bring(e->a, b, 1);
        break; }
    case E_PEER: if (p->on && !p->asleep && server_on && !H[p->house].cut && e->epoch == p->epoch) np_net_meet(p->n, now_of(p), (uint16_t)e->b, e->secret, e->asked, e->c, e->nc); break;
    case E_NOBODY: if (p->on && !p->asleep) np_net_nobody(p->n, now_of(p), (uint16_t)e->b); break;
    case E_SEND: {
        if (!period[e->a][e->b]) break;
        const int a = e->a, b = e->b; if (p->on && !p->asleep) {
            pair_t* t = pair(a, b); static const uint16_t port[4] = { 10029, 0, 10029, 4444 }; uint8_t d[2048]; const uint32_t n = size_of[a][b], no = ++t->no; p32(d, (uint32_t)a); p32(d + 4, (uint32_t)b); p32(d + 8, no); memcpy(d + 12, &W, 8); for (uint32_t k = 20; k < n; k++) d[k] = (uint8_t)(no * 7 + k);
            if (!t->first_sent) t->first_sent = W; t->sent++; if (!np_net_send(p->n, now_of(p), P[b].ip, port, d, n)) t->nowhere++; }
        ev_t* x = push(W + period[a][b], E_SEND); x->a = a; x->b = b; break; }
    }
    free(e->d);
}
static void run(uint64_t us)
{
    const uint64_t end = W + us; static uint32_t count;
    for (;;) {
        uint64_t t = end; int who = -1;
        for (int i = 0; i < np; i++) if (P[i].on && !P[i].asleep) { player_t* p = &P[i]; const uint64_t due = p->n->due == NP_NEVER ? NP_NEVER : most(W, p->n->due - p->skew); if (due == NP_NEVER) { p->wake = 0; continue; } if (!p->wake || p->wake > due + p->late || p->wake < W) p->wake = due + upto(p->late); if (p->wake < t) { t = p->wake; who = i; } }
        if (nev && heap[0].t < t) { W = heap[0].t > W ? heap[0].t : W; ev_t e = pop(); run_event(&e); continue; }
        W = t; if (who < 0) return;
        P[who].wake = 0; np_net_tick(P[who].n, now_of(&P[who])); check(P[who].n->due > now_of(&P[who]), "a clock that never rests"); if (++count % 64 == 0) sane(who);
    }
}
static np_quality q(int a, int b) { np_quality r; np_net_quality(P[a].n, now_of(&P[a]), P[b].ip, &r); return r; }
/* How long until the first packet of a to b was there, in ms. */
static double first(int a, int b) { const pair_t* t = T[a][b]; return t && t->first_got ? (double)(t->first_got - t->first_sent) / 1000 : 1e9; }
static int lost(int a, int b) { return (int)T[a][b]->sent - (int)T[a][b]->got; }
static double avg(int a, int b) { return T[a][b]->got ? (double)T[a][b]->sum / T[a][b]->got / 1000 : 0; }
static double gap(int a, int b) { const pair_t* t = T[a][b]; const uint64_t g = W - t->last > t->gap ? W - t->last : t->gap; return (double)g / 1000; }
static void done(const char* f, ...) { for (int i = 0; i < np; i++) if (P[i].on) sane(i); va_list v; va_start(v, f); printf("%-12s ", test); vprintf(f, v); printf("\n"); va_end(v); }

/* ---- the tests ---- */

static void t_seal(void)
{
    world("seal"); uint8_t k[16], b[64]; for (int i = 0; i < 16; i++) k[i] = (uint8_t)i; for (int i = 0; i < 64; i++) b[i] = (uint8_t)i; uint64_t k0, k1; memcpy(&k0, k, 8); memcpy(&k1, k + 8, 8);
    static const uint8_t v0[8] = { 0x31, 0x0e, 0x0e, 0xdd, 0x47, 0xdb, 0x6f, 0x72 }, v1[8] = { 0xfd, 0x67, 0xdc, 0x93, 0xc5, 0x39, 0xf8, 0x74 }, v15[8] = { 0xe5, 0x45, 0xbe, 0x49, 0x61, 0xca, 0x29, 0xa1 };
    uint64_t t = np_sip(k0, k1, b, 0); check(!memcmp(&t, v0, 8), "SipHash of nothing"); t = np_sip(k0, k1, b, 1); check(!memcmp(&t, v1, 8), "SipHash of 1 byte"); t = np_sip(k0, k1, b, 15); check(!memcmp(&t, v15, 8), "SipHash of 15 bytes");
    done("SipHash-2-4 as in the paper (0, 1 and 15 bytes)");
}
/* Every kind of router against every other one, without anybody to help. */
static void t_types(void)
{
    static const int works[4][4] = { { 1, 1, 1, 1 }, { 1, 1, 1, 1 }, { 1, 1, 1, 0 }, { 1, 1, 0, 0 } }; double worst = 0; int n = 0;
    for (int a = OPEN; a <= SYM; a++) for (int b = OPEN; b <= SYM; b++) for (int k = 0; k < 6; k++) {
        world("types"); const int x = lone(a, 15), y = lone(b, 25); run(MS(700) + upto(S(4))); talk(x, y, 15.6, 500); if (k & 1) talk(y, x, 15.6, 150);
        run(S(6)); n++; const np_quality r = q(x, y);
        if (works[a][b]) {
            check(first(x, y) < 260, "%s to %s: the first packet took %.0f ms", TYPE[a], TYPE[b], first(x, y)); if (first(x, y) > worst) worst = first(x, y);
            check(lost(x, y) <= 1 && r.state == 2 && r.bars == 4 && r.rtt_us >= 80000 && r.rtt_us < 82000, "%s to %s: %d lost, state %d, %d bars, %d us", TYPE[a], TYPE[b], lost(x, y), r.state, r.bars, r.rtt_us); }
        else check(r.state == 4 && r.bars == 0 && !npair_got(x, y), "%s to %s: state %d, %d bars, %u packets came", TYPE[a], TYPE[b], r.state, r.bars, npair_got(x, y)); }
    done("%d pairs of routers behave as theory says, 80 ms round trip; the first packet is there after at most %.0f ms", n, worst);
}
/* No way is said within 4 s and a bit. */
static void t_noway(void)
{
    world("no way"); const int a = lone(SYM, 20), b = lone(PORT, 20); run(S(1)); double at = 0; talk(a, b, 15.6, 300);
    for (int i = 0; i < 100 && !at; i++) { run(MS(50)); if (q(a, b).state == 4) at = (i + 1) * 50; }
    check(at >= 3900 && at <= 4300, "said after %.0f ms", at); run(S(120)); const int m = P[a].meets; check(m >= 4 && m < 40, "%d questions in 2 minutes", m); check(heard_say("our router shows us at port") == 0, "a verdict without evidence");
    const uint32_t was = npack; talk(a, b, 0, 0); run(S(30)); const uint32_t n2 = npack; run(S(60)); check(npack == n2, "%u packets long after nobody wants it any more", npack - n2); check(P[a].n->np == 0 && P[b].n->np == 0, "paths left: %d, %d", P[a].n->np, P[b].n->np);
    done("said after %.0f ms; %d questions to the server and %u packets in 2 minutes of trying; silence when nobody wants it", at, m, was);
}
static void t_host(void)
{
    static const int ka[] = { SYM, SYM, PORT }, kb[] = { SYM, PORT, SYM }; double worst = 0, g = 0;
    for (int k = 0; k < 3; k++) {
        world("host"); const int h = lone(OPEN, 10), a = lone(ka[k], 15), b = lone(kb[k], 25); run(S(2)); for (int i = 0; i < 3; i++) np_net_host(P[i].n, now_of(&P[i]), P[h].ip);
        both(h, a); both(h, b); run(S(2)); both(a, b); run(S(30)); np_quality r = q(a, b); check(r.state == 3 && r.bars == 3 && r.rtt_us > 119000 && r.rtt_us < 123000, "%s and %s through the host: state %d, %d bars, %d us", TYPE[ka[k]], TYPE[kb[k]], r.state, r.bars, r.rtt_us);
        check(first(a, b) < 400 && first(b, a) < 400, "the first packets took %.0f and %.0f ms", first(a, b), first(b, a)); worst = most((uint64_t)worst, (uint64_t)first(a, b)); check(lost(a, b) <= 1 && lost(b, a) <= 1, "%d and %d lost", lost(a, b), lost(b, a));
        /* the host leaves, another one takes over whom both can reach */
        const int h2 = lone(OPEN, 12); run(S(1)); both(h2, a); both(h2, b); run(S(3)); mark();
        for (int i = 0; i < 3; i++) { period[h][i] = 0; period[i][h] = 0; } np_net_bye(P[h].n, now_of(&P[h])); P[h].on = 0; run(MS(100)); for (int i = 1; i < 4; i++) np_net_host(P[i].n, now_of(&P[i]), P[h2].ip);
        run(S(5)); check(gap(a, b) < 500 && gap(b, a) < 500, "a new host: silent for %.0f and %.0f ms", gap(a, b), gap(b, a)); if (gap(a, b) > g) g = gap(a, b); r = q(a, b); check(r.state == 3, "a new host: state %d", r.state);
        check(!heard_say("round trip"), "?"); }
    done("two strict routers through the host: first packet after at most %.0f ms; the host leaves and another takes over: silent for %.0f ms", worst, g);
}
/* A room in which nobody reaches anybody but the host: what of his line goes into finding that out, at the start and with every new meeting. */
static void t_carry(void)
{
    enum { G = 11 }; world("carry"); lone(OPEN, 10); for (int i = 0; i < G; i++) lone(SYM, 12 + 3 * (uint64_t)i); run(S(2)); for (int i = 0; i < np; i++) { np_net_host(P[i].n, now_of(&P[i]), P[0].ip); if (i) both(0, i); } run(S(2));
    for (int i = 1; i < np; i++) for (int k = 1; k < np; k++) if (i != k) talk(i, k, 15.6, 100); const double sides = G * (G - 1); ncarried = 0; run(S(1)); const uint32_t s1 = ncarried; run(S(7)); const uint32_t s8 = ncarried; uint32_t worst = 0; mark();
    for (int s = 0; s < 120; s++) { ncarried = 0; run(S(1)); if (ncarried > worst) worst = ncarried; }
    int l = 0, three = 0; for (int i = 1; i < np; i++) for (int k = 1; k < np; k++) if (i != k) { l += lost(i, k) > 1; three += q(i, k).state == 3; } check(three == G * (G - 1) && !l, "%d of %d ways go through the host, %d lose something", three, G * (G - 1), l);
    check(s1 < sides * 12 && s8 - s1 < sides * 7 * 3 && worst < sides * 12, "each side of a pair costs the host %.1f pings and pongs in the first second, %.1f a second in the next seven, later %.1f in the worst second", s1 / sides, (s8 - s1) / sides / 7, worst / sides);
    done("%d players who only reach the host: he carries %u pings and pongs in the first second, %u a second in the next seven, later %u in the worst one", G, s1, (s8 - s1) / 7, worst);
}
/* The direct way comes back: from the host to it. */
static void t_direct(void)
{
    world("back"); const int h = lone(OPEN, 10), a = lone(PORT, 15), b = lone(PORT, 15); run(S(2)); for (int i = 0; i < 3; i++) np_net_host(P[i].n, now_of(&P[i]), P[h].ip); both(h, a); both(h, b); both(a, b); run(S(5)); check(q(a, b).state == 2, "not direct at first"); mark();
    /* a's router forgets b, and b's a: both sides' doors are shut (they stay open to the host and the server) */
    for (int k = 0; k < 2; k++) for (int i = 0; i < H[k + 1].nf; i++) if (H[k + 1].f[i].rem == H[2 - k].ip) H[k + 1].f[i].ext = 0;
    run(S(10)); const double g = gap(a, b); check(g < 200, "silent for %.0f ms", g); check(q(a, b).state == 2, "state %d", q(a, b).state);
    /* the line between the two is broken for 20 s, the one to the host is not */
    mark(); const uint32_t keep = H[2].ip; H[2].ip = 0x66666666u; run(S(1)); H[2].ip = keep; done("a router that forgets: silent for %.0f ms", g);
}
static void t_lan(void)
{
    world("house"); const int h = router(PORT, 20), a = add(h), b = add(h), c = lone(PORT, 20); H[h].hair = 1; run(S(1)); both(a, b); both(a, c); both(b, c); run(S(5)); const np_quality r = q(a, b);
    check(r.state == 2 && r.bars == 5 && r.rtt_us < 1000 && first(a, b) < 120, "state %d, %d bars, %d us, first packet %.0f ms", r.state, r.bars, r.rtt_us, first(a, b)); check(leaks == 0, "%u packets to private addresses of others", leaks); check(avg(a, b) < 1.0, "%.1f ms", avg(a, b)); check(q(b, c).state == 2, "the two of one house and one outside");
    done("two in one house use their own network (%.2f ms), one outside reaches both", r.rtt_us / 1000.0);
}
static void t_loss(void)
{
    world("loss"); const int a = lone(PORT, 10), b = lone(ADDR, 10); run(S(1)); both(a, b); run(S(20)); check(!P[a].n->p[0].dup && !P[b].n->p[0].dup, "twice without a reason"); H[0].lose_out = 0.05; run(S(6)); mark(); double said = 0; for (int i = 0; i < 60; i++) { run(S(1)); if (i >= 10) said += q(a, b).loss_pm / 50.0; } const double l5 = 100.0 * lost(a, b) / T[a][b]->sent; const np_quality r = q(a, b); const uint32_t dup = P[a].n->p[0].dup, back = P[b].n->p[0].dup;
    check(dup && !back, "sent twice: %u there, %u back", dup, back); check(l5 < 1.3, "%.2f %% lost of 5 %%", l5); check(said > 20 && said < 85 && r.bars >= 3, "it says %.0f per thousand, %d bars", said, r.bars); check(gap(a, b) < 300, "silent for %.0f ms", gap(a, b));
    H[0].lose_out = 0; double off = 0; for (int i = 0; i < 90 && !off; i++) { run(S(1)); if (!P[a].n->p[0].dup) off = i + 1; } check(off >= 40 && off < 75, "once again after %.0f s", off); mark(); run(S(10)); check(lost(a, b) <= 1, "%d lost afterwards", lost(a, b)); const np_quality z = q(a, b); check(z.bars == 5 && z.loss_pm == 0, "%d bars afterwards", z.bars);
    /* 30 % both ways: ugly, but it stays */
    H[0].lose_out = H[1].lose_out = 0.3; run(S(5)); mark(); run(S(120)); const double l30 = 100.0 * lost(a, b) / T[a][b]->sent; const np_quality w = q(a, b); check(w.bars == 3, "%d bars", w.bars); check(l30 < 13, "%.1f %% lost of 30 %%", l30);
    /* 1 %: rare, but it is to be noticed soon, and not forgotten in every quiet moment */
    world("loss"); int x[20]; for (int i = 0; i < 20; i++) x[i] = lone(PORT, 10); run(S(1)); for (int i = 0; i < 20; i += 2) both(x[i], x[i + 1]); for (int i = 0; i < 20; i++) H[P[x[i]].house].lose_out = 0.01; run(S(10)); mark(); run(S(120));
    uint32_t s1 = 0, l1 = 0; for (int i = 0; i < 20; i++) { s1 += T[x[i]][x[i ^ 1]]->sent; l1 += lost(x[i], x[i ^ 1]); } check(l1 * 1000 < s1 * 2, "%u of %u lost of 1 %%", l1, s1);
    done("5 %% lost become %.2f %%, once again %.0f s after the line is good; 30 %% become %.1f %%, silent for at most %.0f ms; 1 %% become %.2f %%", l5, off, l30, gap(a, b), 100.0 * l1 / s1);
}
/* A lobby answers a search with one packet, on a way that has just been made: it must not be missing in the list because a line lost that one. In a match nothing goes twice without a reason. */
static void t_single(void)
{
    uint32_t n = 0, miss = 0; for (int k = 0; k < 40; k++) {
        world("one packet"); for (int i = 0; i <= 40; i++) { const int h = P[lone(i & 1 ? PORT : ADDR, 5 + rnd() % 40)].house; H[h].lose_in = H[h].lose_out = 0.03; } run(S(1));
        for (int i = 1; i <= 40; i++) talk(i, 0, 1, 324); run(MS(200)); for (int i = 1; i <= 40; i++) period[i][0] = 0; run(S(3)); for (int i = 1; i <= 40; i++) { n += T[i][0]->sent; miss += (uint32_t)lost(i, 0); } }
    check(n == 1600 && miss <= 16, "%u of %u single packets lost", miss, n);
    world("one packet"); const int a = lone(PORT, 10), b = lone(PORT, 10); run(S(1)); talk(a, b, 15.6, 100); talk(b, a, 15.6, 100); run(S(5)); const uint32_t first_ = nagain; run(S(60)); check(first_ == 2 * LONE && nagain == first_, "%u second copies at the start, %u later", first_, nagain - first_);
    talk(a, b, 0, 0); run(S(7)); talk(a, b, 15.6, 100); run(S(3)); check(nagain == first_, "%u after a pause of 7 s", nagain - first_); talk(a, b, 0, 0); run(S(9)); talk(a, b, 15.6, 100); run(S(3)); check(nagain == first_ + LONE, "%u after one of 9 s", nagain - first_);
    world("one packet"); int o[30]; const int h = lone(PORT, 10); for (int i = 0; i < 30; i++) o[i] = lone(PORT, 10); run(S(1)); for (int i = 0; i < 30; i++) talk(h, o[i], 15.6, 500); run(S(3)); check(nagain >= 4 && nagain <= 12, "%u second copies to 30 at once", nagain);
    done("lines that lose 3 %% each way: %u of %u single packets missing (sent once it would be 6 of 100); in a match on a good line %u go twice at the start, none after that", miss, n, first_);
}
/* A line that is too thin for everything twice: more of the same is no medicine. */
static void t_thin(void)
{
    world("thin line"); const int a = lone(PORT, 20); int o[8]; for (int i = 0; i < 7; i++) o[i] = lone(ADDR, 20); run(S(1)); H[0].kbs = 85; for (int i = 0; i < 7; i++) { talk(a, o[i], 7.8, 200); talk(o[i], a, 7.8, 100); } run(S(12));
    for (int i = 0; i < 7; i++) { talk(a, o[i], 0.5, 24); talk(o[i], a, 0.5, 24); } run(S(4)); for (int i = 0; i < 7; i++) { talk(a, o[i], 0, 0); talk(o[i], a, 0, 0); } run(S(2) + MS(10) + upto(S(1))); mark();      /* the room; loading; then all streams at once */
    for (int i = 0; i < 7; i++) { talk(a, o[i], 15.6, 600); talk(o[i], a, 15.6, 150); } run(S(10)); uint32_t s1 = 0, g1 = 0; for (int i = 0; i < 7; i++) { s1 += T[a][o[i]]->sent; g1 += T[a][o[i]]->got; } const double l1 = 100.0 * (s1 - g1) / s1; check(l1 < 2, "%.1f %% lost at the start of the match", l1);
    H[0].lose_out = 0.02; mark(); run(S(200)); uint32_t s0 = 0, g0 = 0; for (int i = 0; i < 7; i++) { s0 += T[a][o[i]]->sent; g0 += T[a][o[i]]->got; } check(s0 - g0 < s0 / 10, "%.1f %% lost while it finds out", 100.0 * (s0 - g0) / s0); int on = 0; for (int i = 0; i < 7; i++) on += P[a].n->p[i].dup; mark(); run(S(40)); uint32_t s = 0, g = 0; for (int i = 0; i < 7; i++) { s += T[a][o[i]]->sent; g += T[a][o[i]]->got; } const double l = 100.0 * (s - g) / s; check(l < 4, "%.1f %% lost", l);
    done("a line that carries 85 KB/s and has to carry 72 (144 with everything twice): %.1f %% lost at the start of the match; when it gets 2 %% bad: %.1f %% while it finds out, %.1f %% then (%d of 7 twice)", l1, 100.0 * (s0 - g0) / s0, l, on);
}
/* Whose fault is the loss? A line that only loses packets must not be taken for a full one: nothing would go twice any more where it helps most. And a full one has to be found out soon. */
static double hole_ms, hole_part;
static void holes_run(int house, uint64_t us)      /* the line is gone for a moment (40 ms on average) again and again, for everybody at once, as in a bad WLAN */
{
    const uint64_t end = W + us; while (W < end) { H[house].lose_out = H[house].lose_out > 0 ? 0 : 1; const double m = H[house].lose_out > 0 ? hole_ms : hole_ms * (1 - hole_part) / hole_part; double len = 0; for (int i = 0; i < 4; i++) len += frac() * m / 2; const uint64_t us_ = 1000 + (uint64_t)(len * 1000); run(us_ < end - W ? us_ : end - W); }
}
static void t_fault(void)
{
    static const struct { double lose, hole, kbs; int others; double missing, once_least, once_most; } L[] = { { 0.08, 0, 0, 2, 1.1, 0, 6 }, { 0.12, 0, 0, 8, 2.4, 0, 10 }, { 0.08, 40, 0, 8, 6, 0, 8 }, { 0.02, 0, 1.3, 3, 4.4, 76, 100 }, { 0.02, 0, 1.1, 7, 3.7, 90, 100 } };
    char t[600] = ""; for (int l = 0; l < 5; l++) {
        uint32_t s = 0, g = 0, all = 0, once = 0; for (int k = 0; k < 20; k++) {
            world("whose fault"); const int a = lone(PORT, 20), h = P[a].house; int o[8]; for (int i = 0; i < L[l].others; i++) o[i] = lone(ADDR, 20);
            hole_ms = L[l].hole; hole_part = L[l].lose; H[h].lose_out = hole_ms > 0 ? 0 : L[l].lose; run(S(1)); H[h].kbs = L[l].kbs * L[l].others * (15.6 * 0.252 + 0.06);      /* times what everything once needs */
            for (int i = 0; i < L[l].others; i++) { talk(a, o[i], 15.6, 200); talk(o[i], a, 15.6, 150); } run(MS(500)); mark();
            for (int sec = 0; sec < 120; sec++) { if (hole_ms > 0) holes_run(h, S(1)); else run(S(1)); for (int i = 0; i < L[l].others; i++) { all++; once += !P[a].n->p[i].dup || P[a].n->trial; } }
            for (int i = 0; i < L[l].others; i++) { s += T[a][o[i]]->sent; g += T[a][o[i]]->got; } }
        const double missing = 100.0 * (s - g) / s, one = 100.0 * once / all; check(missing < L[l].missing && one >= L[l].once_least && one <= L[l].once_most, "line %d: %.2f %% missing, %.1f %% of the time once", l, missing, one);
        const size_t e = strlen(t); snprintf(t + e, sizeof t - e, "%s%.0f %%%s, %d others: %.2f %% missing, once for %.0f %% of the time", l ? "; " : "", 100 * L[l].lose, L[l].hole > 0 ? " in holes" : L[l].kbs > 0 ? " and full" : "", L[l].others, missing, one); }
    /* the match ends in the middle of a trial: that says nothing about the line, and the next match has to find out as soon */
    double worst = 0; for (int k = 0; k < 10; k++) {
        world("whose fault"); const int a = lone(PORT, 20); int o[3]; for (int i = 0; i < 3; i++) o[i] = lone(ADDR, 20); H[P[a].house].lose_out = 0.02; run(S(1)); H[P[a].house].kbs = 1.2 * 3 * (15.6 * 0.252 + 0.06);
        for (int m = 0; m < 2; m++) {
            for (int i = 0; i < 3; i++) { talk(a, o[i], 15.6, 200); talk(o[i], a, 15.6, 150); }
            double after = 0; while (!P[a].n->trial && after < 60) { run(MS(100)); if (now_of(&P[a]) >= P[a].n->dup_ban) after += 0.1; } check(after < 20, "match %d: no trial within %.0f s", m, after); if (m && after > worst) worst = after;
            run(m ? S(1) : MS(500) + upto(S(3))); for (int i = 0; i < 3; i++) period[a][o[i]] = period[o[i]][a] = 0; run(S(40)); } }
    const size_t e = strlen(t); snprintf(t + e, sizeof t - e, "; the match over in the middle of a trial, the next one begins another within %.0f s", worst);
    done("%s", t);
}
/* Meeting again while everything works, the news reaching one of them a second later: not one packet may get lost. */
static void t_again(void)
{
    world("meet again"); const int a = lone(PORT, 20), b = lone(PORT, 20); run(S(1)); both(a, b); run(S(3)); mark(); for (int i = 0; i < 20; i++) { server_late[a] = i & 1 ? 900 : 0; server_late[b] = i & 2 ? 700 : 0; bring(a, b, 0); run(MS(300) + upto(S(4))); } server_late[a] = server_late[b] = 0; run(S(15)); talk(a, b, 0, 0); talk(b, a, 0, 0); run(MS(500));
    check(!lost(a, b) && !lost(b, a), "%d and %d lost", lost(a, b), lost(b, a)); int live = 0; for (int i = 0; i < NP_MEETS; i++) live += P[a].n->p[0].m[i].live; check(live == 1, "%d meetings alive", live); check(P[a].n->nup == 1, "not up"); done("20 new meetings during a match, some of the news 0.9 s late: %u packets, none lost", T[a][b]->got + T[b][a]->got);
}
static void t_glare(void)
{
    world("at once"); double worst = 0; for (int k = 0; k < 40; k++) { world("at once"); const int a = lone(PORT, 10 + rnd() % 60), b = lone(PORT, 10 + rnd() % 60); run(S(1)); talk(a, b, 15.6, 400); run(upto(MS(60))); talk(b, a, 15.6, 150); run(S(3)); check(lost(a, b) <= 3 && lost(b, a) <= 3 && q(a, b).state == 2, "%d and %d lost", lost(a, b), lost(b, a)); if (first(a, b) > worst) worst = first(a, b); check(P[a].meets + P[b].meets <= 2, "%d questions", P[a].meets + P[b].meets); }
    done("both ask at the same time, 40 times: the first packet after at most %.0f ms", worst);
}
/* He starts his program again and has the same address. */
static void t_restart(void)
{
    double worst = 0; for (int k = 0; k < 20; k++) { world("restart"); const int a = lone(rnd() % 3, 20), b = lone(rnd() % 3, 20); run(S(1)); both(a, b); run(S(4) + upto(S(3))); if (k & 1) np_net_bye(P[b].n, now_of(&P[b])); P[b].on = 0; period[b][a] = 0; run(k & 2 ? MS(300) : S(1) + upto(S(8))); begin(b); run(MS(500)); mark(); talk(b, a, 15.6, 150); run(S(6));
        check(first(b, a) < 400, "the first packet of the new one took %.0f ms (goodbye %d)", first(b, a), k & 1); if (first(b, a) > worst) worst = first(b, a); const pair_t* t = T[a][b]; const double back = (double)(t->first_got - t->first_sent) / 1000; check(back < 400, "ours to him %.0f ms", back); check(q(a, b).state == 2 && q(b, a).state == 2, "states %d, %d", q(a, b).state, q(b, a).state); }
    done("20 times one of them starts again, with and without a goodbye: his first packet is there after at most %.0f ms", worst);
}
/* The server goes away in the middle of a match, then a line breaks, too. */
static void t_server(void)
{
    world("no server"); const int h = lone(ADDR, 10), a = lone(PORT, 20), b = lone(PORT, 30); run(S(1)); for (int i = 0; i < 3; i++) np_net_host(P[i].n, now_of(&P[i]), P[h].ip); both(h, a); both(h, b); both(a, b); run(S(5)); server(0); mark(); run(S(600)); check(lost(a, b) <= 1 && lost(b, h) <= 1 && gap(a, b) < 120, "%d and %d lost, silent for %.0f ms", lost(a, b), lost(b, h), gap(a, b));
    double worst = 0; for (int k = 1; k < 8; k++) { line(1, 0); run(S(k)); line(1, 1); mark(); run(S(6)); const double g = (double)(T[a][b]->first_got - T[a][b]->first_sent) / 1000, g2 = (double)(T[h][a]->first_got - T[h][a]->first_sent) / 1000; check(g < 700 && g2 < 700 && T[a][b]->first_got, "line broken for %d s: back after %.0f and %.0f ms", k, g, g2); if (g > worst) worst = g; if (g2 > worst) worst = g2; }
    /* somebody new cannot come in now, but does at once when the server is back */
    const int c = lone(OPEN, 10); talk(c, a, 15.6, 100); run(S(20)); check(q(c, a).state == 4, "state %d without a server", q(c, a).state); server(1); mark(); run(S(5)); check(first(c, a) < 400, "after %.0f ms", first(c, a));
    done("10 minutes without the server: nothing lost; a line broken for 1-7 s is back after at most %.0f ms; newcomers come in as soon as the server is back", worst);
}
/* Another address for one of them in the middle of a match: a router that was restarted, another network. */
static void t_moved(void)
{
    double worst[2] = { 0, 0 };
    for (int k = 0; k < 16; k++) { world("moved"); const int strict = k & 1; const int h = lone(OPEN, 10), a = lone(PORT, 20), b = lone(strict ? PORT : OPEN, 20); (void)h; run(S(1)); both(a, b); run(S(4) + upto(S(5))); mark();
        H[1].ip += 0x100; memset(H[1].f, 0, FLOWS * sizeof(flow_t)); H[1].nf = 0; if (k & 2) { np_net_shake(P[a].n, now_of(&P[a]), 1); ev_t* e = push(W, E_PROBE); e->a = a; } run(S(12)); const double g = gap(b, a) > gap(a, b) ? gap(b, a) : gap(a, b);
        check(g < (strict ? 2700 : 900), "%s router on the other side, %s: silent for %.0f ms", strict ? "a strict" : "an open", k & 2 ? "noticed" : "not noticed", g); if (g > worst[strict]) worst[strict] = g; check(q(a, b).state == 2, "state %d", q(a, b).state); }
    done("another address in a match: silent for at most %.0f ms with an open router on the other side, %.0f ms with a strict one", worst[0], worst[1]);
}
static void t_moved_host(void)
{
    world("moved, host"); const int h = lone(OPEN, 10), a = lone(PORT, 20), b = lone(PORT, 20); run(S(1)); for (int i = 0; i < 3; i++) np_net_host(P[i].n, now_of(&P[i]), P[h].ip); both(h, a); both(h, b); both(a, b); run(S(5)); mark(); H[1].ip += 0x100; memset(H[1].f, 0, FLOWS * sizeof(flow_t)); H[1].nf = 0; run(S(15)); const double g = gap(b, a) > gap(a, b) ? gap(b, a) : gap(a, b);
    check(g < 2100, "silent for %.0f ms", g); check(q(a, b).state == 2, "state %d", q(a, b).state); done("the same with a host in between: %.0f ms, then direct again", g);
}
/* The PC sleeps for minutes. */
static void t_sleep(void)
{
    double worst = 0; for (int k = 0; k < 6; k++) { world("sleep"); const int a = lone(PORT, 20), b = lone(PORT, 20); run(S(1)); both(a, b); run(S(4)); P[a].asleep = 1; run(k == 0 ? S(2) : k == 1 ? S(5) : S(20) + upto(S(300))); P[a].asleep = 0; np_net_online(P[a].n, now_of(&P[a]), 1); np_net_shake(P[a].n, now_of(&P[a]), 1); ev_t* e = push(W, E_PROBE); e->a = a; mark(); run(S(6)); const double g = (double)(T[b][a]->first_got - T[b][a]->first_sent) / 1000; check(T[b][a]->first_got && g < 700 && first(a, b) < 700, "back after %.0f ms", g); if (g > worst) worst = g; }
    done("a PC that slept for 2 s to 5 minutes is back after at most %.0f ms", worst);
}
static void t_wrap(void)
{
    for (int k = 0; k < 4; k++) { world("wrap"); const int a = lone(PORT, 20), b = lone(PORT, 20); P[a].skew = (0x100000000ull << k) * 60 - W - S(5); P[b].skew = (1ull << 32) * 50 * 1000 - W - S(3) - MS(k * 700); np_net_init(P[a].n); np_net_init(P[b].n); for (int i = 0; i < 2; i++) { P[i].n->user = (void*)(intptr_t)i; P[i].n->out = net_out; P[i].n->ask = net_ask; P[i].n->say = net_say; np_net_me(P[i].n, now_of(&P[i]), P[i].ip); np_net_online(P[i].n, now_of(&P[i]), 1); }
        run(S(1)); both(a, b); run(S(12)); const np_quality r = q(a, b), s = q(b, a); check(lost(a, b) <= 1 && lost(b, a) <= 1 && r.rtt_us > 79000 && r.rtt_us < 82000 && s.rtt_us < 82000 && gap(a, b) < 200, "%d and %d lost, %d and %d us", lost(a, b), lost(b, a), r.rtt_us, s.rtt_us); }
    /* the numbers of the packets: 16 bits of the totals run over */
    world("wrap"); const int a = lone(PORT, 5), b = lone(PORT, 5); run(S(1)); talk(a, b, 900, 60); talk(b, a, 900, 60); run(S(1)); mark(); run(S(200)); talk(a, b, 0, 0); run(MS(100)); check(!lost(a, b) && q(a, b).loss_pm == 0 && !P[a].n->p[0].dup, "after %u packets: %d lost, it says %d per thousand", T[a][b]->sent, lost(a, b), q(a, b).loss_pm); done("the 32 bit microseconds and the 16 bit totals run over in the middle of a match: nothing happens (%u packets)", T[a][b]->got);
}
static void t_end(void)
{
    world("end"); const int a = lone(PORT, 20), b = lone(PORT, 20), c = lone(PORT, 20); run(S(1)); both(a, b); both(a, c); run(S(10)); talk(a, b, 0, 0); talk(b, a, 0, 0); run(S(20)); check(P[a].n->nup == 2, "closed too early"); const uint32_t n1 = npack; period[a][c] = period[c][a] = 0; run(S(20)); check(npack - n1 < 60, "%u packets in 20 s without a match", npack - n1);
    run(S(60)); check(!P[a].n->np && !P[b].n->np && !P[c].n->np, "paths left: %d %d %d", P[a].n->np, P[b].n->np, P[c].n->np); const uint32_t n = npack; run(S(100)); check(npack == n, "%u packets later", npack - n);
    both(a, b); run(S(4)); np_net_bye(P[b].n, now_of(&P[b])); P[b].on = 0; period[b][a] = 0; run(MS(200)); check(q(a, b).state == 4 && q(a, b).bars == 0, "he said goodbye: state %d", q(a, b).state); run(S(3)); period[a][b] = 0; run(S(12)); check(!P[a].n->np, "left over"); done("paths nobody needs are gone after a minute, then there is silence; who says goodbye is gone at once");
}
/* The program's own packets beside the title's (SIDE): they arrive, once, and are never noticed: not as loss, not as traffic, not as a reason to keep a connection. */
static void t_side(void)
{
    world("side"); side_no = side_got[0] = side_got[1] = side_bad = 0; side_lost = 0; memset(side_seen, 0, sizeof side_seen); const int a = lone(PORT, 20), b = lone(PORT, 20); run(S(1)); uint32_t n = npack;
    check(!side_send(a, b, 100) && npack == n && !P[a].n->np, "without a connection: it made one, or sent"); both(a, b); run(S(8)); mark(); const uint32_t busy = P[a].n->a_sec; const np_quality r0 = q(a, b); side_no = 0; tap = 1; ntaken = 0;
    for (int i = 0; i < 2000; i++) { check(side_send(a, b, 6 + (uint32_t)i % 1195), "it did not go out"); if (i % 4 == 0) check(side_send(b, a, 30), "it did not go out"); run(MS(10)); } run(MS(200)); tap = 0;      /* 100 a second, 60 KB/s, 20 s */
    check(side_got[1] == 2000 && side_got[0] == 500 && !side_bad, "%u of 2000 and %u of 500 came, %u wrong", side_got[1], side_got[0], side_bad); check(!lost(a, b) && !lost(b, a) && T[a][b]->got > 300, "the title's packets: %d and %d lost", lost(a, b), lost(b, a)); check(P[a].n->a_sec < busy + busy / 4, "they count as traffic: %u bytes a second, %u before", P[a].n->a_sec, busy);
    uint32_t again = 0; np_got g; uint8_t d[NP_WIRE_MAX]; const np_addr x = v4(0x09090909u, 666); for (uint32_t i = 0; i < ntaken; i++) if ((taken[i][1] & 0x7F) == SIDE) { memcpy(d, taken[i], taken_len[i]); check(!np_net_packet(P[taken_to[i]].n, now_of(&P[taken_to[i]]), &x, d, taken_len[i], &g), "a repeated one came in"); memcpy(d, taken[i], taken_len[i]); d[NP_HEAD + i % (taken_len[i] - NP_HEAD)] ^= 1; check(!np_net_packet(P[taken_to[i]].n, now_of(&P[taken_to[i]]), &x, d, taken_len[i], &g), "a changed one came in"); again++; } check(again > 1000, "only %u were overheard", again);
    side_lost = 1; for (int i = 0; i < 2000; i++) { side_send(a, b, 600); run(MS(10)); } side_lost = 0; const np_quality r = q(a, b); check(!r.loss_pm && r.bars == r0.bars && !P[a].n->p[0].dup && !P[b].n->p[0].dup, "all of them lost: it says %d per thousand, %d bars (%d before), twice: %d", r.loss_pm, r.bars, r0.bars, P[a].n->p[0].dup);
    check(!side_send(a, b, 5) && !side_send(a, b, NP_DATA_MAX + 1) && side_send(a, b, 6) && side_send(a, b, NP_DATA_MAX), "sizes");
    talk(a, b, 0, 0); talk(b, a, 0, 0); int s = 0; for (; s < 200 && P[a].n->np; s++) for (int i = 0; i < 10; i++) { side_send(a, b, 200); side_send(b, a, 200); run(MS(100)); } check(s > 30 && s < 120 && !P[b].n->np, "a connection that only they use lives for %d s", s); check(!side_send(a, b, 100), "sent without a connection");
    world("side"); side_no = side_got[0] = side_got[1] = side_bad = 0; memset(side_seen, 0, sizeof side_seen); const int y = lone(SYM, 15), z = lone(SYM, 25), h = lone(OPEN, 10); run(S(2)); for (int i = 0; i < 3; i++) np_net_host(P[i].n, now_of(&P[i]), P[h].ip); both(h, y); both(h, z); run(S(2)); both(y, z); run(S(8)); for (int i = 0; i < 200; i++) { side_send(y, z, 1100); run(MS(20)); } run(MS(200)); check(q(y, z).state == 3 && side_got[z] == 200 && !side_bad, "through the host: state %d, %u of 200, %u wrong", q(y, z).state, side_got[z], side_bad);
    done("2500 of the program's own packets beside a match: all there, once; %u overheard ones do nothing; 2000 lost ones are no loss; a connection without the title's packets ends after %d s all the same; 200 through the host", again, s);
}
/* The list of lobbies: how soon and how right the bars are. */
static void t_bars(void)
{
    static const int rtt[] = { 16, 44, 56, 84, 96, 134, 146, 194, 210, 400 }, want[] = { 5, 5, 4, 4, 3, 3, 2, 2, 1, 1 }; double worst = 0;
    for (int k = 0; k < 10; k++) { world("bars"); const int a = lone(PORT, (uint64_t)rtt[k] / 4), b = lone(PORT, (uint64_t)rtt[k] / 4); run(S(1)); int at = -1; for (int t = 0; t < 1000; t++) { np_net_look(P[a].n, now_of(&P[a]), P[b].ip); if (at < 0 && q(a, b).bars > 0) at = t * 5; run(MS(5)); } const np_quality r = q(a, b); check(r.bars == want[k] && r.state == 2 && r.loss_pm == 0, "%d ms: %d bars, %d ms, loss %d", rtt[k], r.bars, r.rtt_us / 1000, r.loss_pm); check(at >= 0 && at < 60 + rtt[k] * 2, "%d ms: known after %d ms", rtt[k], at); if (at > worst) worst = at; }
    world("bars"); const int a = lone(PORT, 10); for (int i = 0; i < 60; i++) lone(i & 1 ? PORT : ADDR, 8 + (uint64_t)i); run(S(1)); int all = -1; for (int t = 0; t < 400; t++) { int k = 0; for (int i = 1; i <= 60; i++) { np_net_look(P[a].n, now_of(&P[a]), P[i].ip); k += q(a, i).bars > 0; } if (k == 60 && all < 0) all = t * 10; run(MS(10)); } check(all >= 0 && all < 700, "60 lobbies known after %d ms", all);
    done("bars right for 10 lines from 16 to 400 ms, the slowest known after %.0f ms; 60 lobbies at once after %d ms", worst, all);
}
/* Somebody who has overheard everything and somebody who sends rubbish. */
static void t_stranger(void)
{
    world("strangers"); const int a = lone(OPEN, 20), b = lone(OPEN, 20); tap = 1; run(S(1)); both(a, b); run(S(5)); mark(); const uint32_t n = ntaken; np_got g; uint8_t d[NP_WIRE_MAX]; const np_addr x = v4(0x09090909u, 666); check(n > 100, "nothing overheard");
    for (uint32_t i = 0; i < n; i++) { memcpy(d, taken[i], taken_len[i]); check(!np_net_packet(P[taken_to[i]].n, now_of(&P[taken_to[i]]), &x, d, taken_len[i], &g), "a repeated packet reached the title"); if (!(i % 7)) { memcpy(d, taken[i], taken_len[i]); d[rnd() % taken_len[i]] ^= (uint8_t)(1 + rnd() % 255); check(!np_net_packet(P[taken_to[i]].n, now_of(&P[taken_to[i]]), &x, d, taken_len[i], &g), "a changed packet reached the title"); }
        memcpy(d, taken[i], taken_len[i]); np_net_packet(P[!taken_to[i]].n, now_of(&P[!taken_to[i]]), &x, d, taken_len[i], &g); }      /* thrown back at who sent it */
    for (int i = 0; i < 20000; i++) { const uint32_t l = rnd() % 200; for (uint32_t k = 0; k < l; k++) d[k] = (uint8_t)rnd(); if (l > 3) { d[0] = 0xCA; d[1] = (uint8_t)(rnd() % 8); p16(d + 2, P[i & 1].ip); } check(!np_net_packet(P[!(i & 1)].n, now_of(&P[!(i & 1)]), &x, d, l, &g), "rubbish reached the title"); }
    check(!stranger, "%u answers to a stranger", stranger); run(S(5)); check(!stranger && q(a, b).state == 2 && lost(a, b) <= 1 && gap(a, b) < 120, "%u answers, state %d, %d lost", stranger, q(a, b).state, lost(a, b)); done("%u overheard packets sent again, changed or thrown back, 20000 of rubbish: no answer, no effect", n);
}
/* He has a meeting with a and writes somebody else's address onto his packets: who has nothing to do with it gets no more than three small ones for each of them, and never what is meant for him. */
static void t_forged(void)
{
    world("forged"); const int a = lone(OPEN, 20); run(S(1)); np_meet his; memset(&his, 0, sizeof his); his.me = 0x0909; his.k0 = (uint64_t)rnd() << 32 | rnd(); his.k1 = (uint64_t)rnd() << 32 | rnd(); np_net* n = P[a].n; np_got g; uint8_t d[64], s[16]; memcpy(s, &his.k0, 8); memcpy(s + 8, &his.k1, 8);
    /* one ping each from 13 places, and then he waits and sees; 40 meetings one after the other */
    uint32_t sent = 0; for (int k = 0; k < 40; k++) { p32(s, rnd()); memcpy(&his.k0, s, 8); np_net_meet(n, now_of(&P[a]), his.me, s, 0, NULL, 0); run(MS(10)); for (int i = 0; i < 13; i++) { const np_addr x = v4(0x09090909u, (uint16_t)(666 + i)); memset(d, 0, sizeof d); d[21] = 1; seal(&his, d, 26, PING, (uint32_t)i + 1); np_net_packet(n, now_of(&P[a]), &x, d, 26, &g); sent++; } run(S(7)); }
    check(stranger <= 3 * sent, "%u packets with somebody else's address on them, and %u go there", sent, stranger); const uint32_t pings = stranger; run(S(100)); check(!n->np, "%d paths left", n->np);
    /* "I have got your ping": he has not, but what is in it can be guessed (a's clock he knows from pings that did reach him). Then the title talks to him */
    stranger = stranger_b = 0; p32(s, rnd()); memcpy(&his.k0, s, 8); np_net_meet(n, now_of(&P[a]), his.me, s, 0, NULL, 0); const np_addr x = v4(0x09090909u, 666); memset(d, 0, sizeof d); d[21] = 1; seal(&his, d, 26, PING, 1); np_net_packet(n, now_of(&P[a]), &x, d, 26, &g); run(MS(50)); uint32_t nr = 1;
    static const uint16_t port[4] = { 10029, 0, 10029, 4444 }; uint8_t big[1200] = { 0 }; for (int i = 0; i < 20000; i++) { memset(d, 0, sizeof d); p32(d + 16, i < 256 ? (uint32_t)now_of(&P[a]) - 1000 : rnd()); d[20] = (uint8_t)i; d[25] = 4; seal(&his, d, 32, PONG, ++nr); np_net_packet(n, now_of(&P[a]), &x, d, 32, &g); if (i % 8 == 0) np_net_send(n, now_of(&P[a]), his.me, port, big, sizeof big); if (i % 100 == 0) run(MS(100)); }
    np_quality z; np_net_quality(n, now_of(&P[a]), his.me, &z); check(z.state != 2 && stranger_b < 200 * 200, "he says that he is somewhere else: state %d, %u bytes go there", z.state, stranger_b); done("%u packets with a third person's address: %u small ones go there; 20000 answers to pings he never got: %u bytes", sent, pings, stranger_b);
}
/* One of the players himself sends nonsense, with the right seal on it. Nobody minds but him. (Build with /fsanitize=address: every packet has a piece of memory just its size.) */
static void t_insider(void)
{
    world("insider"); const int h = lone(OPEN, 10), a = lone(PORT, 10), b = lone(SYM, 10), c = lone(SYM, 10); run(S(1)); for (int i = 0; i < 4; i++) np_net_host(P[i].n, now_of(&P[i]), P[h].ip); for (int i = 0; i < 4; i++) for (int k = 0; k < 4; k++) if (i != k) talk(i, k, 15.6, 150); run(S(5)); check(q(b, c).state == 3 && q(a, c).state == 3 && q(h, c).state == 2, "states %d %d %d", q(b, c).state, q(a, c).state, q(h, c).state); talk(c, h, 0, 0); talk(c, a, 0, 0); talk(c, b, 0, 0); run(MS(300)); mark(); uint32_t took = 0, beside = 0, n = 0, again_ = 0, in[8] = { 0 };
    for (int i = 0; i < 60000; i++) {
        const int to = rnd() % 3; np_net* t = P[to].n; np_path* p = find(P[c].n, P[to].ip), * o = find(t, P[c].ip); const int k = p && o && o->up ? active(p) : -1; if (k < 0) { again_++; bring(c, to, 1); talk(c, to, 15.6, 100); run(MS(150)); talk(c, to, 0, 0); continue; } np_meet* m = &p->m[k];
        const uint32_t l = 16 + (rnd() % 3 ? rnd() % 40 : rnd() % (NP_WIRE_MAX - 16)); uint8_t* d = malloc(l); for (uint32_t x = 16; x < l; x++) d[x] = (uint8_t)(rnd() % 4 ? rnd() : 0); int kind = 1 + rnd() % 7; if (rnd() % 20 == 0) kind = rnd() % 128; if (rnd() % 4 == 0) kind |= 0x80;
        if ((kind & 0x7F) == 4 && l >= 18) p16(d + 16, P[rnd() % 4].ip);                                                             /* to pass on */
        if ((kind & 0x7F) == 5 && l >= 34) { const uint16_t who = P[rnd() % 4].ip; p16(d + 16, who); d[18] = 0xCA; d[19] = (uint8_t)(1 + rnd() % 7); p16(d + 20, who); if (rnd() & 1) { const uint16_t me = m->me; m->me = who; seal(m, d + 18, l - 18, 1 + rnd() % 7, rnd()); m->me = me; } }      /* "from the host", in somebody else's name */
        if ((kind & 0x7F) == 6 && rnd() % 50) kind = 2;                                                                              /* a goodbye only now and then */
        const uint32_t dice = rnd() % 4000; uint32_t nr = m->out[0] += 1 + (dice % 7 == 0 ? rnd() % 3 : 0) + (dice % 997 == 0 ? rnd() % 1100 : 0); if (dice % 20 == 1) nr -= rnd() % 1200; else if (dice % 20 == 2) nr = 0x80000000u | (m->out[1] += 1 + rnd() % 2); else if (dice < 3) nr = rnd(); seal(m, d, l, kind, nr);      /* old numbers, those of tries, rarely a wild one: that ends the meeting */
        np_addr f = p->m[k].w[p->m[k].best].a.fam ? v4(H[P[c].house].ip, (uint16_t)(1024 + rnd() % 3)) : v4(H[P[h].house].ip, P[h].port); np_got g; const uint32_t e = m->live ? o->in_g : 0; const int r = np_net_packet(t, now_of(&P[to]), &f, d, l, &g); n++; if (o->in_g != e) in[(kind & 0x7F) < 8 ? kind & 0x7F : 0]++;
        if (r) { took += r == 1; beside += r == 2; check(r <= 2 && g.from == P[c].ip && g.data >= d && g.data + g.len <= d + l && g.len <= NP_DATA_MAX, "a packet of %u bytes, from %u", g.len, g.from); } np_quality z; np_net_quality(t, now_of(&P[to]), P[c].ip, &z); check(z.bars >= -1 && z.bars <= 5 && z.loss_pm >= 0 && z.loss_pm <= 1000 && z.state >= 0 && z.state <= 4, "bars %d, %d lost, state %d", z.bars, z.loss_pm, z.state); free(d); if (i % 200 == 0) { run(MS(50)); sane(to); } }
    run(S(2)); for (int i = 0; i < 3; i++) for (int k = 0; k < 3; k++) if (i != k) check(!lost(i, k) || (lost(i, k) <= 4 && W - T[i][k]->last < MS(300)), "%d to %d: %d of %u lost, silent for %.0f ms", i, k, lost(i, k), T[i][k]->sent, gap(i, k)); check(q(a, b).state >= 2 && q(h, a).state == 2, "states %d %d", q(a, b).state, q(h, a).state);
    done("a player sends %u packets of nonsense under the right seal, %u are taken in (kinds 1-7: %u %u %u %u %u %u %u; %u reach the title, %u the program), %u new meetings: the others play on", n, in[0] + in[1] + in[2] + in[3] + in[4] + in[5] + in[6] + in[7], in[1], in[2], in[3], in[4], in[5], in[6], in[7], took, beside, again_);
}
static void t_full(void)
{
    world("full"); const int a = lone(OPEN, 10), b = lone(OPEN, 10), c = lone(OPEN, 10); run(S(1)); both(a, b); both(a, c); run(S(2)); mark(); np_got g; (void)g; static const uint16_t port[4] = { 10029, 0, 10029, 0 }; uint8_t d[100] = { 0 };
    for (int i = 0; i < 3000; i++) { const uint16_t ip = (uint16_t)(5000 + i); if (i & 1) np_net_look(P[a].n, now_of(&P[a]), ip); else for (int k = 0; k < 40; k++) np_net_send(P[a].n, now_of(&P[a]), ip, port, d, 100); if (i % 3 == 0) run(MS(20)); } sane(a); run(S(1)); check(q(a, b).state == 2 && lost(a, b) <= 2 && gap(a, b) < 120, "the match suffered: %d lost, silent for %.0f ms", lost(a, b), gap(a, b)); run(S(100)); check(P[a].n->np <= 2, "%d paths left", P[a].n->np); done("3000 addresses nobody has: the match goes on, nothing is left");
}
/* A room: 16 players, routers of every kind, bad lines among them, everybody with everybody. */
static void t_room(void)
{
    world("room"); lone(OPEN, 12); for (int i = 1; i < 16; i++) { const int k = lone(rnd() % 4, 8 + rnd() % 50); H[k].jitter = MS(rnd() % 6); if (i % 5 == 0) H[k].lose_out = H[k].lose_in = 0.01; } run(S(2)); for (int i = 0; i < np; i++) { np_net_host(P[i].n, now_of(&P[i]), P[0].ip); if (i) both(0, i); } run(S(1)); for (int i = 1; i < np; i++) for (int k = 1; k < np; k++) if (i != k) talk(i, k, 15.6, 100 + rnd() % 120); run(S(5)); mark(); npack = 0; run(S(60));
    int direct = 0, host = 0, bad = 0; double worst = 0, wl = 0; for (int i = 0; i < np; i++) for (int k = 0; k < np; k++) if (i != k) { const np_quality r = q(i, k); direct += r.state == 2; host += r.state == 3; const double l = 100.0 * lost(i, k) / T[i][k]->sent; if (l > wl) wl = l; bad += l > 1.0; if (gap(i, k) > worst) worst = gap(i, k); } check(direct + host == np * (np - 1), "%d ways of %d", direct + host, np * (np - 1)); check(bad == 0, "%d pairs lose more than 1 %% (worst %.1f %%)", bad, wl); check(worst < 500, "silent for %.0f ms", worst);
    done("16 players, 60 s: %d ways direct, %d through the host; worst pair loses %.2f %%, longest silence %.0f ms, %u packets a second for each", direct, host, wl, worst, npack / 60 / 16);
}
/* Everything that can happen, at random, for hours. After a minute of peace everything has to work again. */
static void t_chaos(uint64_t seed)
{
    char name[32]; double worst = 0; uint32_t delivered = 0, missing = 0; int events = 0;
    for (int round = 0; round < 40; round++) {
        rng = seed * 7919 + (uint64_t)round * 104729 + 1; for (int i = 0; i < 8; i++) rnd(); snprintf(name, sizeof name, "chaos %d", round); world(name); lone(OPEN, 5 + rnd() % 30); const int n = 3 + (int)(rnd() % 6); for (int i = 1; i < n; i++) { if (rnd() % 5 == 0 && i > 1) { H[P[i - 1].house].hair = (int)(rnd() & 1); add(P[i - 1].house); } else H[lone(rnd() % 4, 5 + rnd() % 60) >= 0 ? nh - 1 : 0].jitter = MS(rnd() % 20); P[i].late = rnd() % 3 ? 300 : MS(3); }
        run(S(1)); int host = 0; for (int i = 0; i < np; i++) { np_net_host(P[i].n, now_of(&P[i]), P[0].ip); for (int k = 0; k < np; k++) if (i != k) talk(i, k, 15.6, i ? 100 : 500); }
        for (int e = 0; e < 60; e++) { events++; const int i = (int)(rnd() % (uint32_t)np), h = P[i].house;
            switch (rnd() % 11) {
            case 0: line(h, 0); run(upto(S(12))); line(h, 1); break;
            case 1: H[h].lose_out = frac() * 0.3; H[h].lose_in = frac() * 0.3; break;
            case 2: H[h].lose_out = H[h].lose_in = 0; break;
            case 3: server(!server_on); break;
            case 4: H[h].ip += 0x100; memset(H[h].f, 0, FLOWS * sizeof(flow_t)); H[h].nf = 0; if (rnd() & 1) for (int k = 0; k < np; k++) if (P[k].house == h && P[k].on) np_net_shake(P[k].n, now_of(&P[k]), 1); break;
            case 5: if (!P[i].on) break; if (rnd() & 1) np_net_bye(P[i].n, now_of(&P[i])); P[i].on = 0; run(upto(S(5))); begin(i); np_net_host(P[i].n, now_of(&P[i]), P[host].ip); break;
            case 6: P[i].asleep = 1; run(upto(S(30))); P[i].asleep = 0; np_net_online(P[i].n, now_of(&P[i]), server_on && !H[h].cut); np_net_shake(P[i].n, now_of(&P[i]), 1); break;
            case 7: { const int k = (int)(rnd() % (uint32_t)np); if (k != i && server_on) { server_late[i] = (int)(rnd() % 1500); bring(i, k, (int)(rnd() & 1)); } break; }
            case 8: for (int k = 0; k < np; k++) if (k != i) { period[i][k] = period[k][i] = 0; } run(upto(S(80))); for (int k = 0; k < np; k++) if (k != i) talk(i, k, 15.6, 120), talk(k, i, 15.6, 120); break;
            case 9: H[h].delay = MS(3 + rnd() % 90); break;
            case 10: H[h].kbs = rnd() & 1 ? 0 : 20 + rnd() % 100; break; }
            run(upto(S(6))); for (int k = 0; k < np; k++) sane(k); }
        for (int i = 0; i < nh; i++) { H[i].lose_in = H[i].lose_out = 0; H[i].kbs = 0; line(i, 1); } server(1); for (int i = 0; i < np; i++) { server_late[i] = 0; if (!P[i].on) begin(i); np_net_host(P[i].n, now_of(&P[i]), P[0].ip); } run(S(75)); mark(); run(S(10));
        static double quiet_[MAXP][MAXP]; for (int i = 0; i < np; i++) for (int k = 0; k < np; k++) if (i != k) { quiet_[i][k] = gap(i, k); period[i][k] = 0; } run(S(1));      /* what is still on its way is not lost */
        for (int i = 0; i < np; i++) for (int k = 0; k < np; k++) if (i != k) { check(lost(i, k) <= 1, "%d (%s) to %d (%s): %d of %u lost, state %d, silent for %.0f ms", i, TYPE[H[P[i].house].kind], k, TYPE[H[P[k].house].kind], lost(i, k), T[i][k]->sent, q(i, k).state, quiet_[i][k]); if (quiet_[i][k] > worst) worst = quiet_[i][k]; missing += (uint32_t)lost(i, k); delivered += T[i][k]->got; } }
    test = "chaos"; done("40 rooms, %d mishaps at random; a minute after the last one everybody reaches everybody (%u packets, %u lost, longest silence %.0f ms)", events, delivered, missing, worst);
}

int main(int argc, char** argv)
{
    const char* only = NULL; uint64_t seed = 1; for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "-v")) verbose++; else if (argv[i][0] >= '0' && argv[i][0] <= '9') seed = strtoull(argv[i], NULL, 10); else only = argv[i];
    static const struct { const char* name; void (*fn)(void); } all[] = { { "seal", t_seal }, { "types", t_types }, { "noway", t_noway }, { "host", t_host }, { "carry", t_carry }, { "back", t_direct }, { "house", t_lan }, { "loss", t_loss }, { "single", t_single }, { "thin", t_thin }, { "fault", t_fault }, { "insider", t_insider }, { "again", t_again }, { "glare", t_glare }, { "restart", t_restart },
        { "server", t_server }, { "moved", t_moved }, { "movedhost", t_moved_host }, { "sleep", t_sleep }, { "wrap", t_wrap }, { "end", t_end }, { "side", t_side }, { "bars", t_bars }, { "strangers", t_stranger }, { "forged", t_forged }, { "full", t_full }, { "room", t_room } };
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (!only || !strcmp(only, all[i].name)) { rng = seed * 1000003 + i; for (int k = 0; k < 8; k++) rnd(); all[i].fn(); }
    if (!only || !strcmp(only, "chaos")) t_chaos(seed);
    printf("%d checks, %d failed\n", checks, failed); return failed != 0;
}
