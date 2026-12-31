// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - the ways from player to player (np_path.h has the packets)
 *
 * The life of a path. Somebody needs it (the title sends, the list looks at it, or the server says that the other one does):
 *   ask     LAN_MEET to the server, three times 1.5 s apart, until it answers with a meeting: a fresh secret and where the other may be found
 *   knock   a ping to every address at 0, 50, 100, 200, 300 ms and then every 200 ms for 6 s. Both sides do it, so each router sees its own
 *           player speak first and lets the other one in. An address a sealed packet comes from is one more to try, though only for as long as they come from there.
 *   up      a pong came back: both directions work. The quickest way is used. The host of the room is one more way to everybody else, only
 *           taken while no direct one works.
 *   worry   a ping stays unanswered, or a player who sends all the time falls silent: every way is tried four times a second, the first to answer is it
 *   quiet   3 s without an answer: knock everywhere again, a new meeting; the title's packets still go the last way that worked
 * Not up after 4 s: "no way" is what others are told, but as long as somebody needs the path it goes on trying, more and more seldom.
 * A new meeting does not disturb a path that works: its packets go under the old secret until the new one has carried a ping there and back.
 */
#include "np_path.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

enum { PING = 1, PONG = 2, DATA = 3, FORWARD = 4, FORWARDED = 5, BYE = 6, SIDE = 7, AGAIN = 0x80 };
#define MAGIC    0xCA
#define TRYING   0x80000000u                       /* numbers of pings to addresses being tried */
#define MS(n)    ((uint64_t)(n) * 1000u)
#define S(n)     ((uint64_t)(n) * 1000000u)
#define WAIT_N   32                                /* the title's packets that wait for a way, and for how long */
#define WAIT_T   S(2)
#define TWICE    MS(20)                            /* the second copy goes this much later */
#define LONE     8                                 /* the first packets to somebody who got none for 8 s go twice: a join begins with a few single ones. (Two in one room are
                                                    * never silent for so long: all streams of a match start at once, and on a line that is nearly full a few KB more begin an avalanche.) */
#define LONE_SEC 2048                              /* bytes a second for that at most, to all players together */
#define KNOCKS   33                                /* rounds of pings: 6 s */
#define DONE     255

static uint8_t* p16(uint8_t* p, uint32_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; return p + 2; }
static uint8_t* p32(uint8_t* p, uint32_t v) { return p16(p16(p, v >> 16), v & 0xFFFFu); }
static uint32_t g16(const uint8_t* p) { return (uint32_t)p[0] << 8 | p[1]; }
static uint32_t g32(const uint8_t* p) { return g16(p) << 16 | g16(p + 2); }
static uint64_t least(uint64_t a, uint64_t b) { return a < b ? a : b; }
static uint64_t most(uint64_t a, uint64_t b) { return a > b ? a : b; }

#define ROTL(x, b) ((x) << (b) | (x) >> (64 - (b)))
#define ROUND (v0 += v1, v1 = ROTL(v1, 13), v1 ^= v0, v0 = ROTL(v0, 32), v2 += v3, v3 = ROTL(v3, 16), v3 ^= v2, \
               v0 += v3, v3 = ROTL(v3, 21), v3 ^= v0, v2 += v1, v1 = ROTL(v1, 17), v1 ^= v2, v2 = ROTL(v2, 32))
uint64_t np_sip(uint64_t k0, uint64_t k1, const uint8_t* b, uint32_t n)
{
    uint64_t v0 = k0 ^ 0x736F6D6570736575ull, v1 = k1 ^ 0x646F72616E646F6Dull, v2 = k0 ^ 0x6C7967656E657261ull, v3 = k1 ^ 0x7465646279746573ull, m;
    for (uint32_t i = n / 8; i; i--, b += 8) { memcpy(&m, b, 8); v3 ^= m; ROUND; ROUND; v0 ^= m; }
    m = 0; memcpy(&m, b, n & 7); m |= (uint64_t)n << 56; v3 ^= m; ROUND; ROUND; v0 ^= m;
    v2 ^= 0xFF; ROUND; ROUND; ROUND; ROUND; return v0 ^ v1 ^ v2 ^ v3;
}

/* ---- words for the log ------------------------------------------------------------------------------------------------ */

static const char* const KIND[] = { "own network", "router door", "IPv6", "public", "found", "the host" };
/* Logs get shown around: an address out there loses its second half unless PS3_NET_LOG=1. */
static const char* text(const np_net* n, const np_addr* a, char* t, size_t cap)
{
    const uint8_t* i = a->ip; const int home = i[0] == 10 || i[0] == 127 || (i[0] == 192 && i[1] == 168) || (i[0] == 172 && (i[1] & 0xF0) == 16) || (i[0] == 169 && i[1] == 254);
    if (!a->fam) snprintf(t, cap, "10.77.%u.%u", i[0], i[1]);
    else if (a->fam == 6 && n->talk) snprintf(t, cap, "[%x:%x:%x:%x:%x:%x:%x:%x]:%u", g16(i), g16(i + 2), g16(i + 4), g16(i + 6), g16(i + 8), g16(i + 10), g16(i + 12), g16(i + 14), a->port);
    else if (a->fam == 6) snprintf(t, cap, "[%x:%x:*]:%u", g16(i), g16(i + 2), a->port);
    else if (home || n->talk) snprintf(t, cap, "%u.%u.%u.%u:%u", i[0], i[1], i[2], i[3], a->port);
    else snprintf(t, cap, "%u.%u.*.*:%u", i[0], i[1], a->port);
    return t;
}
static int used(const np_path* p, uint64_t now);
static void say(np_net* n, const np_path* p, const char* f, ...)
{
    if (p && !n->talk && !used(p, n->now)) {      /* anybody can meet us, as often as he likes: about people we have nothing to do with 30 lines at once and then one every 2 s, or they fill the disk */
        if (n->now >= n->few_at + S(60)) { n->few = 30; n->few_at = n->now; } else while (n->now >= n->few_at + S(2)) { n->few_at += S(2); if (n->few < 30) n->few++; }
        if (!n->few) { n->unsaid++; return; }
        n->few--; if (n->unsaid) { char u[80]; snprintf(u, sizeof u, "(%u lines about others left out)", n->unsaid); n->unsaid = 0; if (n->say) n->say(n->user, u); } }
    char t[640]; int k = p ? snprintf(t, sizeof t, "10.77.%u.%u ", p->ip >> 8, p->ip & 255) : 0;
    va_list v; va_start(v, f); vsnprintf(t + k, sizeof t - (size_t)k, f, v); va_end(v);
    if (n->say) n->say(n->user, t);
}

/* ---- small things ------------------------------------------------------------------------------------------------------ */

static np_path* find(np_net* n, uint16_t ip) { if (ip) for (int i = 0; i < n->np; i++) if (n->ip[i] == ip) return &n->p[i]; return NULL; }
static uint64_t clock_in(np_net* n, uint64_t now) { if (now > n->now) n->now = now; return n->now; }       /* threads read the clock before they wait for the lock */
static void wake(np_net* n, uint64_t t) { if (t < n->due) n->due = t; }

/* The title or the list needs it. (theirs: only the other side does.) */
static int used(const np_path* p, uint64_t now) { return now < p->use + S(5) || now < p->look + S(5); }
/* The meeting the title's packets go under: the newest that has a way. */
static int active(const np_path* p) { for (int i = 0; i < NP_MEETS; i++) if (p->m[i].live && p->m[i].best >= 0) return i; return -1; }
static uint32_t low(const np_way* w) { uint32_t v = 0; for (uint32_t i = 0; i < w->n && i < 12; i++) if (!i || w->rtt[i] < v) v = w->rtt[i]; return v; }
/* A ping that has not been answered for this long is lost. */
static uint64_t patience(const np_way* w) { return MS(500) + (w->n ? (uint64_t)low(w) * 3 / 2 : MS(300)); }
static int through_host(const np_path* p) { const int a = active(p); return a >= 0 && p->m[a].w[p->m[a].best].kind == NP_HOST; }

static np_buf* take(np_net* n) { if (!n->free_first) return NULL; np_buf* b = &n->buf[n->free_first - 1]; n->free_first = b->next; b->next = 0; return b; }
static uint16_t number(const np_net* n, const np_buf* b) { return (uint16_t)(b - n->buf + 1); }
static void give(np_net* n, np_buf* b) { b->next = n->free_first; n->free_first = number(n, b); }
static np_buf* waiting(np_net* n, np_path* p) { np_buf* b = &n->buf[p->wait_first - 1]; p->wait_first = b->next; if (!--p->nwait) p->wait_first = p->wait_last = 0; return b; }

static void bye(np_net* n, np_path* p);
static void leave(np_net* n, np_path* p)
{
    while (p->nwait) give(n, waiting(n, p));
    if (p->up) n->nup--;
    memset(p, 0, sizeof *p); n->ip[p - n->p] = 0;
    while (n->np && !n->ip[n->np - 1]) n->np--;
}
static uint64_t need(const np_path* p) { return most(p->use, most(p->look, p->theirs)); }
static np_path* make(np_net* n, uint64_t now, uint16_t ip)
{
    int at = -1; for (int i = 0; i < n->np && at < 0; i++) if (!n->ip[i]) at = i;
    if (at < 0 && n->np < NP_PATHS) at = n->np++;
    if (at < 0) {      /* full: the one nobody has needed for the longest time goes */
        uint64_t old = NP_NEVER; for (int i = 0; i < n->np; i++) if (!used(&n->p[i], now) && need(&n->p[i]) < old) { old = need(&n->p[i]); at = i; }
        if (at < 0) return NULL;
        bye(n, &n->p[at]); leave(n, &n->p[at]); if (n->np <= at) n->np = at + 1; }
    np_path* p = &n->p[at]; memset(p, 0, sizeof *p); p->ip = n->ip[at] = ip; p->made = p->since = p->round_at = now; p->asks = 3; p->hsec = (uint32_t)(now / S(1)); return p;
}

/* ---- sending ----------------------------------------------------------------------------------------------------------- */

static void seal(const np_meet* m, uint8_t* b, uint32_t len, int kind, uint32_t nr)
{
    b[0] = MAGIC; b[1] = (uint8_t)kind; p16(b + 2, m->me); p32(b + 4, nr); memset(b + 8, 0, 8);
    const uint64_t t = np_sip(m->k0, m->k1, b, len); memcpy(b + 8, &t, 8);
}
static void out(np_net* n, const np_addr* to, const void* b, uint32_t len) { n->tx += len; n->tx_sec += len; n->txp++; n->out(n->user, to, b, len); }
/* A sealed packet for p to one of his addresses. Through the host: wrapped, on the way we have to him. */
static void emit(np_net* n, const np_path* p, const np_addr* to, const uint8_t* b, uint32_t len)
{
    if (to->fam) { out(n, to, b, len); return; }
    np_path* h = find(n, (uint16_t)g16(to->ip)); const int a = h && h != p ? active(h) : -1; uint8_t w[NP_WIRE_MAX]; if (a < 0 || len > sizeof w - NP_HEAD - 2) return;
    np_meet* m = &h->m[a]; p16(w + NP_HEAD, p->ip); memcpy(w + NP_HEAD + 2, b, len); seal(m, w, NP_HEAD + 2 + len, FORWARD, ++m->out[0]);
    if (m->w[m->best].a.fam) out(n, &m->w[m->best].a, w, NP_HEAD + 2 + len);
}
static void ping(np_net* n, uint64_t now, np_path* p, np_meet* m, int i)
{
    np_way* w = &m->w[i]; uint8_t b[NP_HEAD + 10];
    if (w->wait && now - w->wait > patience(w)) w->streak = 0;
    if (!w->wait) w->wait = now;
    w->pinged = now; w->sent[w->ns++ % 32] = (uint32_t)now; if (w->owed) w->owed--;
    p32(b + 16, (uint32_t)now + w->salt); b[20] = (uint8_t)(i | w->gen << 4); b[21] = (uint8_t)used(p, now); p16(b + 22, m->top[0]); p16(b + 24, m->got);
    seal(m, b, sizeof b, PING, i == m->best ? ++m->out[0] : TRYING | ++m->out[1]); emit(n, p, &w->a, b, sizeof b);
}
/* An address that only stands on his packets can be anybody's: whoever has the secret writes there what he likes. It is answered, three packets at most for one, and not knocked at before something has come back from it. */
static int knocks(const np_way* w) { return w->kind != NP_LEARNED || w->n || w->sure || w->owed; }
static void ping_all(np_net* n, uint64_t now, np_path* p, np_meet* m, int but) { for (int i = 0; i < m->nw; i++) if (m->w[i].on && i != but && knocks(&m->w[i])) ping(n, now, p, m, i); }

static void bye(np_net* n, np_path* p)
{
    const int a = active(p); if (a < 0) return;
    np_meet* m = &p->m[a]; uint8_t b[NP_HEAD]; seal(m, b, sizeof b, BYE, ++m->out[0]); emit(n, p, &m->w[m->best].a, b, sizeof b);
}

/* The title's packet in b behind the space for the head. */
static void data(np_net* n, uint64_t now, np_path* p, uint8_t* b, uint32_t len)
{
    np_meet* m = &p->m[active(p)]; const np_addr* to = &m->w[m->best].a; const uint32_t nr = ++m->out[0];
    seal(m, b, len, DATA, nr); emit(n, p, to, b, len);
    int again = n->dup_force < 0 ? p->dup && !n->trial : n->dup_force;
    if (p->lone) { p->lone--; if (!again && n->dup_force < 0 && !n->trial && n->lone_sec < LONE_SEC) { again = 1; n->lone_sec += len; } }
    if (!again) return;
    np_buf* c = take(n); if (!c) return;
    memcpy(c->b, b, len); seal(m, c->b, len, DATA | AGAIN, nr); c->t = now + TWICE; c->to = *to; c->ip = p->ip; c->len = len;
    if (n->rep_last) n->buf[n->rep_last - 1].next = number(n, c); else n->rep_first = number(n, c);
    n->rep_last = number(n, c); wake(n, c->t);
}

/* ---- ways -------------------------------------------------------------------------------------------------------------- */

static int way_of(const np_meet* m, const np_addr* a) { for (int i = 0; i < m->nw; i++) if (m->w[i].on && !memcmp(&m->w[i].a, a, sizeof *a)) return i; return -1; }
static int add_way(const np_net* n, np_meet* m, uint64_t now, int kind, const np_addr* a)
{
    int i = way_of(m, a); if (i >= 0) { if (kind < m->w[i].kind) m->w[i].kind = (uint8_t)kind; return i; }
    for (i = 0; i < m->nw && m->w[i].on; i++) {}
    if (i == NP_WAYS) {      /* full: one that was only found, has never answered and was not heard for the longest time */
        i = -1; for (int k = 0; k < NP_WAYS; k++) if (k != m->best && m->w[k].kind == NP_LEARNED && !m->w[k].n && (i < 0 || m->w[k].heard < m->w[i].heard)) i = k;
        if (i < 0) return -1; }
    if (i == m->nw) m->nw++;
    np_way* w = &m->w[i]; const uint8_t gen = (uint8_t)((w->gen + 1) & 15); memset(w, 0, sizeof *w); w->a = *a; w->kind = (uint8_t)kind; w->on = 1; w->gen = gen; w->born = now;
    w->salt = (uint32_t)np_sip(n->key[0] ^ m->k0, n->key[1] ^ m->k1, (const uint8_t*)a, sizeof *a); return i;
}
/* From the start: under the newest meeting, and under the one that worked last (the other side may not have heard of the newest). */
static void knock(np_net* n, uint64_t now, np_path* p) { for (int i = 0, a = active(p); i < NP_MEETS; i++) if (p->m[i].live && (!i || i == a)) { p->m[i].knock = 0; p->m[i].knock_at = now; } wake(n, now); }
static void quiet(np_net* n, uint64_t now, np_path* p)
{
    n->nup--; p->up = p->fail = p->settled = 0; p->since = p->round_at = p->was_up = now; p->rounds = 0; p->asks = 3; knock(n, now, p);
}
/* The host is a way to everybody but himself. */
static void host_way(np_net* n, uint64_t now, np_path* p)
{
    const int want = n->host && n->me && n->host != n->me && p->ip != n->host; int lost = 0; np_addr t; memset(&t, 0, sizeof t); p16(t.ip, n->host);
    for (int k = 0; k < NP_MEETS; k++) { np_meet* m = &p->m[k]; if (!m->live) continue;
        for (int i = 0; i < m->nw; i++) if (m->w[i].on && m->w[i].kind == NP_HOST && (!want || memcmp(&m->w[i].a, &t, sizeof t))) { m->w[i].on = 0; if (m->best == i) { m->best = -1; lost = 1; } }
        if (want) add_way(n, m, now, NP_HOST, &t); }
    if (p->up && lost) { say(n, p, "the way through the host is gone"); quiet(n, now, p); }
    else if (!p->up && want) knock(n, now, p);
}

static uint32_t extra(int kind) { return kind == NP_HOST ? 10000000u : kind == NP_LAN ? 0 : 3000u; }
/* A way has just answered: is it the one to use from now on? */
static int better(const np_meet* m, int i, uint64_t now)
{
    const np_way *w = &m->w[i], *b = m->best >= 0 ? &m->w[m->best] : NULL; if (!b) return 1;
    if (w == b) return 0;
    if (b->wait && now - b->wait > patience(b)) return 1;                       /* the one in use does not answer */
    if (w->kind == NP_LEARNED && b->heard < w->born + MS(30) && w->born > m->up + S(2)) return 1;      /* he turned up here and is gone from there: his router gave him another address */
    const uint32_t x = low(w) + extra(w->kind), o = low(b) + extra(b->kind);
    if (now < m->up + S(2)) return x + 1000 < o;                                 /* the first look round */
    return w->streak >= 3 && x + (b->kind == NP_HOST ? 0 : o / 5 > 10000 ? o / 5 : 10000) < o;
}

/* ---- how good it is ---------------------------------------------------------------------------------------------------- */

/* The middle one of the last 10 s and how far the others are from it, both in us. */
static int measure(const np_way* w, uint64_t now, uint32_t* rtt, uint32_t* jitter)
{
    uint32_t v[12], n = 0; const uint32_t ms = (uint32_t)(now / 1000), all = w->n < 12 ? w->n : 12;
    for (uint32_t k = 0; k < all; k++) {      /* newest first; three at least */
        const uint32_t i = (w->n - 1 - k) % 12; if (k >= 3 && ms - w->at[i] > 10000) break;
        uint32_t j = n++; for (; j && v[j - 1] > w->rtt[i]; j--) v[j] = v[j - 1]; v[j] = w->rtt[i]; }
    if (!n) return 0;
    const uint32_t mid = n & 1 ? v[n / 2] : v[n / 2 - 1] / 2 + v[n / 2] / 2; uint64_t d = 0; for (uint32_t i = 0; i < n; i++) d += v[i] > mid ? v[i] - mid : mid - v[i];
    *rtt = mid; *jitter = (uint32_t)(d / n); return 1;
}
/* The totals of the last s seconds: in expected, in got, out expected, out got. */
static void window(const np_path* p, uint32_t s, uint32_t d[4])
{
    uint32_t z[4] = { 0, 0, 0, 0 }; if (s < p->hn) memcpy(z, &p->h[(p->hsec - s) % 64], sizeof z);
    d[0] = p->in_e - z[0]; d[1] = p->in_g - z[1]; d[2] = p->out_e - z[2]; d[3] = p->out_g - z[3];
}
/* Per 10,000. One lost packet among a few says nothing yet. */
static uint32_t rate(uint32_t expected, uint32_t got) { uint32_t l = expected > got ? expected - got : 0; if (l && expected < 50) l--; return expected ? (uint32_t)((uint64_t)l * 10000 / expected) : 0; }
static void losses(const np_path* p, uint32_t* in, uint32_t* out_)
{
    uint32_t d[4], e[4]; window(p, 10, d); window(p, 60, e); *in = d[0] >= 100 ? rate(d[0], d[1]) : rate(e[0], e[1]); *out_ = d[2] >= 100 ? rate(d[2], d[3]) : rate(e[2], e[3]);
}
static int bars(uint32_t rtt, uint32_t jitter, uint32_t loss)
{
    int b = rtt <= 50000 ? 5 : rtt <= 90000 ? 4 : rtt <= 140000 ? 3 : rtt <= 200000 ? 2 : 1;
    b -= loss >= 600 || jitter >= 50000 ? 2 : loss >= 200 || jitter >= 20000 ? 1 : 0; return b < 1 ? 1 : b;
}
static void rate_path(np_path* p, uint64_t now)
{
    const int a = active(p); uint32_t r, j, i, o; if (a < 0 || !measure(&p->m[a].w[p->m[a].best], now, &r, &j)) return;
    losses(p, &i, &o); const uint32_t l = i > o ? i : o; int b = bars(r, j, l);
    if (p->bars && b > p->bars) { const int c = bars(r + r / 16 + 1000, j + j / 4, l + l / 4); b = c > p->bars ? c : p->bars; }      /* up again only when it is clear: no flicker at a limit */
    p->bars = (uint8_t)b;
}
/* Once a second: remember the totals. */
static void second(np_path* p, uint64_t now)
{
    const uint32_t s = (uint32_t)(now / S(1)); uint32_t gap = s - p->hsec; if (!gap) return;
    if (gap > 64) gap = 64;
    for (uint32_t k = gap; k--;) { const uint32_t t[4] = { p->in_e, p->in_g, p->out_e, p->out_g }; memcpy(&p->h[(s - k) % 64], t, sizeof t); if (p->hn < 64) p->hn++; }
    p->hsec = s; if (p->up) rate_path(p, now);
}
/* What we sent and what got lost, in the second that began k + 1 seconds ago. */
static void in_second(const np_path* p, uint32_t k, float* e, float* l)
{
    if (k + 1 >= p->hn) return;
    const uint32_t a = (p->hsec - k) % 64, b = (a + 63) % 64, s = p->h[a].out_e - p->h[b].out_e; *e += (float)s; *l += (float)(int32_t)(s - (p->h[a].out_g - p->h[b].out_g));
}
/* The seconds from `from` to `to` ago, on one path or (one = NULL) on all together, but for one. */
static np_loss over(const np_net* n, const np_path* one, const np_path* but, uint32_t from, uint32_t to)
{
    np_loss r = { 0, 0, 0, 0 };
    for (uint32_t k = from; k < to; k++) {
        float e = 0, l = 0; if (one) in_second(one, k, &e, &l); else for (int i = 0; i < n->np; i++) if (n->ip[i] && n->p[i].up && &n->p[i] != but) in_second(&n->p[i], k, &e, &l);
        if (e > 0) { r.e += e; r.l += l; r.n++; r.q += l * l / e; } }
    return r;
}
/* The same when the trial began. */
static np_loss at_start(const np_net* n, const np_path* one, const np_path* but)
{
    np_loss r = { 0, 0, 3, 0 }; if (one) return one->was;
    for (int i = 0; i < n->np; i++) if (n->ip[i] && n->p[i].up && &n->p[i] != but) { r.e += n->p[i].was.e; r.l += n->p[i].was.l; }
    return r;
}
static float share(np_loss a) { return a.e > 0 && a.l > 0 ? a.l / a.e : 0; }
static void keep(np_loss* a, np_loss b) { const float k = 59 / 60.0f; a->e = a->e * k + b.e; a->l = a->l * k + b.l; a->n = a->n * k + b.n; a->q = a->q * k + b.q; }
/* Chance comes in two sorts: that of the single packet, and that of the second, for a line with holes loses many at once, or none. This is how much one second
 * differs from the next (the variance of the share that is lost): what we have seen, and with that five seconds of a line that has a few holes. */
static float holes(np_loss a) { const float u = share(a), v = a.e > 0 ? (a.q / a.e - u * u) * a.n : 0; return ((v > 0 ? v : 0) + 5 * 0.004f) / ((a.n > 1 ? a.n - 1 : 0) + 5); }
/* Is more lost in b than in a, z times more than chance would have it? */
static int worse(np_loss a, np_loss b, np_loss usual, float z)
{
    if (a.e < 1 || b.e < 1) return 0;
    const float r = (a.l + b.l > 0 ? a.l + b.l : 0) / (a.e + b.e), d = share(b) - share(a), packet = r * (1 - r) * (1 / a.e + 1 / b.e), second_ = holes(usual) * (1 / a.n + 1 / b.n);
    return d > 0 && d * d >= z * z * (packet > second_ ? packet : second_);
}
#define TRY  4.0f                                  /* so sure we have to be for a trial (every second is another chance to be wrong) */
#define SURE 3.5f                                  /* and at its end */
/* Is far more lost than usual? What is usual is known after eight seconds; until then nothing is. */
static int odd(np_loss usual, np_loss last, float times) { return share(last) > 0.15f && share(last) > (usual.n < 8 ? 0 : times * share(usual)); }
static int gain(np_loss was, np_loss is) { return is.e >= 20 && share(was) >= 0.1f && share(is) * 2 < share(was); }
/* Every packet twice while a line loses some: from the first lost one on if we send little, else when it is no chance (two of 100, four of fewer), until
 * hardly any was lost for a minute. That can make things worse: a line that is full, his or ours, and if it is ours then those suffer whose packets come
 * last, not those who send twice. So when far more is lost than usual, on one path or on all together (that shows sooner), nobody sends twice for 5 s, and
 * then it is clear. Nobody is better off: the line is bad, not full, and that is what is usual from now on. One is: his line is full, he stays at once.
 * Two are, or all the others together, or one is again within a minute: ours is full, everybody does. For a minute, then for four, then for sixteen. */
static void verdict(np_net* n, uint64_t now)
{
    const uint32_t s = (uint32_t)((now - n->trial + MS(500)) / S(1)); if (s < 3) return;      /* so long we still hear of packets from before */
    if (s < 5) {      /* clearly no better: no need to wait for the end */
        const np_path* p = n->who && n->ip[n->who - 1] && n->p[n->who - 1].up ? &n->p[n->who - 1] : NULL; const np_loss is = over(n, p, NULL, 0, s - 2); if (is.e < 20) return;
        const float r = share(is), d = r - share(at_start(n, p, NULL)) / 2, packet = r * (1 - r) / is.e, second_ = holes(p ? p->usual : n->usual) / is.n; if (d <= 0 || d * d < 6 * (packet > second_ ? packet : second_)) return; }
    np_path* w = NULL; float most_ = 0; int sure = 0, some = 0; char t[64] = ""; const int told = over(n, NULL, NULL, 0, 4).e >= 20;      /* the match can end in the middle of a trial: then we know nothing */
    if (s >= 5) for (int i = 0; i < n->np; i++) {
        np_path* p = &n->p[i]; if (!n->ip[i] || !p->up) continue; const np_loss is = over(n, p, NULL, 0, 4); if (!gain(p->was, is)) continue;
        const float g = share(p->was) - share(is); if (g > most_) { most_ = g; w = p; } sure += worse(is, p->was, p->usual, SURE); some += worse(is, p->was, p->usual, 1.5f); }
    if (w) snprintf(t, sizeof t, "10.77.%u.%u: %.1f %% lost, %.1f %% before", w->ip >> 8, w->ip & 255, 100 * (double)share(over(n, w, NULL, 0, 4)), 100 * (double)share(w->was));
    const np_loss was = at_start(n, NULL, w), is = over(n, NULL, w, 0, 4); const int rest = w && gain(was, is);      /* w gains most: do the others, too? */
    if ((sure && (some > 1 || now < n->his)) || (rest && (worse(is, was, n->usual, SURE) || now < n->doubt))) {
        n->doubt = n->his = 0; n->dup_ban = now + (S(60) << 2 * n->dup_try); if (n->dup_try < 2) n->dup_try++; for (int i = 0; i < n->np; i++) n->p[i].dup = 0;
        say(n, NULL, "better with every packet once (%s): our line is full, once for all", t); }
    else if (rest) { n->doubt = now + S(60); say(n, NULL, "better with every packet once (%s), but that can be chance: twice again", t); }
    else if (w) for (int i = 0; i < n->np; i++) {
        np_path* p = &n->p[i]; if (!n->ip[i] || !p->up) continue; const np_loss x = over(n, p, NULL, 0, 4); if (!gain(p->was, x)) continue;
        const int full = worse(x, p->was, p->usual, SURE) || now < p->doubt; p->doubt = full ? 0 : now + S(60);
        if (full) { p->dup = 0; n->his = now + S(60); p->dup_ban = now + (S(60) << 2 * p->dup_try); if (p->dup_try < 2) p->dup_try++; }
        say(n, p, "better with every packet once (%.1f %% lost, %.1f %% before)%s", 100 * (double)share(x), 100 * (double)share(p->was), full ? ": his line is full" : ", but that can be chance: twice again"); }
    else say(n, NULL, told ? "no better with every packet once: the line is bad, not full. Twice again" : "nothing was sent meanwhile: twice again");
    /* we have just seen what this line loses */
    const uint32_t len = w ? 4 : 10; if (told) n->usual = over(n, NULL, NULL, 0, len); n->odd = 0; n->trial = 0; n->dup_since = now;
    for (int i = 0; i < n->np; i++) { np_path* p = &n->p[i]; p->odd = 0; if (p->dup) p->dup_at = now; if (n->ip[i] && p->up && over(n, p, NULL, 0, 4).e >= 20) p->usual = over(n, p, NULL, 0, len); }
}
static void twice(np_net* n, uint64_t now)
{
    uint32_t d[4]; int on = 0; np_path* bad = NULL;
    for (int i = 0; i < n->np; i++) {
        np_path* p = &n->p[i]; if (!n->ip[i] || !p->up) continue;
        window(p, 10, d); const uint32_t lost = d[2] > d[3] ? d[2] - d[3] : 0; p->loss = d[2] ? (uint32_t)((uint64_t)lost * 10000 / d[2]) : 0; if (n->trial) continue;
        if (!p->dup && p->loss > 50 && (lost > 3 || (lost > 1 && d[2] >= 100) || (n->a_sec < 32768 && now > p->since + S(4))) && now >= p->dup_ban && now >= n->dup_ban && now < p->sent + S(5)) { p->dup = 1; p->dup_at = now; if (!n->dup_since) n->dup_since = now; say(n, p, "%u of %u packets lost on the way there: every packet goes twice now", lost, d[2]); }
        else if (p->dup && now >= p->dup_at + S(60)) { window(p, 60, d); if ((uint64_t)(d[2] > d[3] ? d[2] - d[3] : 0) * 500 < d[2]) { p->dup = p->dup_try = 0; say(n, p, "hardly anything lost for a minute: every packet once"); } }
        on += p->dup; }
    if (n->trial) { verdict(n, now); return; }
    if (!on) n->dup_since = 0;
    const np_loss all = over(n, NULL, NULL, 0, 3); if (!on || !odd(n->usual, all, 1.25f)) keep(&n->usual, over(n, NULL, NULL, 3, 4));
    n->odd = on && all.e >= 30 && now >= n->dup_since + S(2) && odd(n->usual, all, 2.5f) ? (uint8_t)(n->odd + 1) : 0;
    for (int i = 0; i < n->np; i++) {
        np_path* p = &n->p[i]; if (!n->ip[i] || !p->up) continue; const np_loss l = over(n, p, NULL, 0, 5); if (!on || !odd(p->usual, l, 1.25f)) keep(&p->usual, over(n, p, NULL, 5, 6));
        p->odd = on && l.e >= 30 && now >= n->dup_since + S(4) && odd(p->usual, l, 2.5f) ? (uint8_t)(p->odd + 1) : 0; if (p->odd && (worse(p->usual, l, p->usual, TRY) || p->odd >= (share(l) > 0.3f ? 4 : 8))) bad = p; }
    const int full = n->odd && (worse(n->usual, all, n->usual, TRY) || n->odd >= (share(all) > 0.25f ? 2 : 5)); if (!full && !bad) return;
    n->trial = now; n->who = full ? 0 : (uint16_t)(bad - n->p + 1); for (int i = 0; i < n->np; i++) if (n->ip[i] && n->p[i].up) n->p[i].was = over(n, &n->p[i], NULL, 0, full ? 3 : 5);
    say(n, full ? NULL : bad, "%.1f %% lost since packets go twice: is a line full? Every packet once for 5 s", 100 * (double)share(full ? all : bad->was));
}
static void numbers(const np_path* p, uint64_t now, char* t, size_t cap)
{
    const int a = active(p); uint32_t r = 0, j = 0, i, o; if (a >= 0) measure(&p->m[a].w[p->m[a].best], now, &r, &j);
    losses(p, &i, &o); snprintf(t, cap, "%u.%u ms +-%u.%u, lost %u.%u %% here %u.%u %% there", r / 1000, r / 100 % 10, j / 1000, j / 100 % 10, i / 100, i / 10 % 10, o / 100, o / 10 % 10);
}

/* ---- what comes in ------------------------------------------------------------------------------------------------------ */

static void answered(np_net* n, uint64_t now, np_path* p, int k, int i, uint32_t rtt)
{
    np_meet* m = &p->m[k]; np_way* w = &m->w[i]; char t[64]; w->rtt[w->n % 12] = rtt; w->at[w->n % 12] = (uint32_t)(now / 1000); if (++w->n >= 0xFFFFFFF0u) w->n -= 12 * 1000;
    w->wait = 0; if (w->streak < 200) w->streak++;
    const int was = m->best; const uint8_t kind = was >= 0 ? m->w[was].kind : 0;
    if (was < 0 || !p->up || better(m, i, now)) m->best = (int8_t)i;
    if (was < 0) {      /* the meeting works: the ones before it are over in 10 s */
        m->up = now; for (int o = k + 1; o < NP_MEETS; o++) if (p->m[o].live) { if (p->up && p->m[o].best >= 0 && p->m[o].until == NP_NEVER) say(n, p, "the new meeting works after %u ms", (unsigned)((now - m->born) / 1000)); p->m[o].until = least(p->m[o].until, now + S(10)); p->m[o].knock = DONE; } }
    if (!p->up) {
        m->up = now; p->up = 1; n->nup++; if (now < p->was_up + S(120) && p->was_up) say(n, p, "is back after %u ms: %s %s, %u.%u ms", (unsigned)((now - p->since) / 1000), KIND[w->kind], text(n, &w->a, t, sizeof t), rtt / 1000, rtt / 100 % 10);
        else say(n, p, "up after %u ms: %s %s, %u.%u ms", (unsigned)((now - p->since) / 1000), KIND[w->kind], text(n, &w->a, t, sizeof t), rtt / 1000, rtt / 100 % 10);
        p->fail = 0; p->asks = 3; p->alt_at = now + S(10); p->settled = 0; p->rounds = 0; if (!p->was_up) { p->hn = 0; p->hsec = (uint32_t)(now / S(1)); }
        while (p->nwait) { np_buf* b = waiting(n, p); if (now < b->t + WAIT_T) data(n, now, p, b->b, b->len); else p->dropped++; give(n, b); } }
    else if (m->best != was && was >= 0 && k == active(p)) {
        p->moved++; if (p->settled || n->talk || (kind == NP_HOST) != (w->kind == NP_HOST)) say(n, p, "goes another way now: %s %s, %u.%u ms (before: %s)", KIND[w->kind], text(n, &w->a, t, sizeof t), rtt / 1000, rtt / 100 % 10, KIND[kind]); }
    if (k == active(p) && i == m->best) p->anew = 0;
    if (!through_host(p)) p->round_at = NP_NEVER; else if (p->round_at == NP_NEVER || p->round_at > now + S(300)) { p->round_at = now + (kind != NP_HOST && was >= 0 ? S(2) : S(10)); p->rounds = 0; }      /* only the host carries it: look for a way without him */
    if (w->n < 12) rate_path(p, now);
    wake(n, now);
}
/* The other side's totals: what of ours it expected and got. An older report than the last one is of no use. */
static void report(np_path* p, np_meet* m, uint32_t e, uint32_t g)
{
    const int de = (int16_t)(uint16_t)(e - m->rep_e), dg = (int16_t)(uint16_t)(g - m->rep_g); if (de < 0 || dg < 0) return;
    p->out_e += (uint32_t)de; p->out_g += (uint32_t)dg; m->rep_e = (uint16_t)e; m->rep_g = (uint16_t)g;
}
/* Seen this number before? Counts it. */
static int again(np_path* p, np_meet* m, uint32_t nr, int first)
{
    const int s = nr >= TRYING; const uint32_t v = nr & ~TRYING, d = v - m->top[s]; if (!v) return 1;
    if (v > m->top[s]) {
        if (d >= 1024) { memset(m->seen[s], 0, sizeof m->seen[s]); if (!s) memset(m->first, 0, sizeof m->first); }
        else for (uint32_t i = m->top[s] + 1; i != v + 1; i++) { m->seen[s][i / 32 % 32] &= ~(1u << i % 32); if (!s) m->first[i / 32 % 32] &= ~(1u << i % 32); }
        m->top[s] = v; if (!s) p->in_e += d; }
    else if (m->top[s] - v >= 1024) return 1;
    uint32_t *w = &m->seen[s][v / 32 % 32], *f = &m->first[v / 32 % 32]; const uint32_t bit = 1u << v % 32;
    if (!s && first && !(*f & bit)) { *f |= bit; m->got++; p->in_g++; }
    if (*w & bit) return 1;
    *w |= bit; return 0;
}
static void pong(np_net* n, np_path* p, np_meet* m, const np_addr* to, const uint8_t* b)
{
    uint8_t a[NP_HEAD + 5 + 4 + 1 + 16 + 2]; memcpy(a + 16, b + 16, 5); p16(p16(a + 21, m->top[0]), m->got); a[25] = to->fam;
    const uint32_t l = to->fam == 6 ? 16 : to->fam ? 4 : 0; memcpy(a + 26, to->ip, l); p16(a + 26 + l, to->port);
    const int main = m->best >= 0 && !memcmp(to, &m->w[m->best].a, sizeof *to); seal(m, a, 28 + l, PONG, main ? ++m->out[0] : TRYING | ++m->out[1]); emit(n, p, to, a, 28 + l);
}
int np_net_packet(np_net* n, uint64_t now, const np_addr* from, uint8_t* b, uint32_t len, np_got* got)
{
    uint64_t tag; int k; now = clock_in(n, now); if (from->fam) { n->rx += len; n->rxp++; }
    if (len < NP_HEAD || len > NP_WIRE_MAX || b[0] != MAGIC) return 0;
    np_path* p = find(n, (uint16_t)g16(b + 2)); if (!p) return 0;
    memcpy(&tag, b + 8, 8); memset(b + 8, 0, 8);
    for (k = 0; k < NP_MEETS; k++) if (p->m[k].live && now < p->m[k].until && np_sip(p->m[k].k0, p->m[k].k1, b, len) == tag) break;
    if (k == NP_MEETS) { p->bad++; return 0; }
    np_meet* m = &p->m[k]; const int kind = b[1] & 0x7F; if (again(p, m, g32(b + 4), !(b[1] & AGAIN))) return 0;
    /* He is there, and this is where he is. */
    p->heard = now; int i = way_of(m, from), fresh = 0; char t[64];
    if (i < 0 && (i = add_way(n, m, now, from->fam ? NP_LEARNED : NP_HOST, from)) >= 0) { fresh = 1; if (p->up && k == active(p) && from->fam) p->shake = most(p->shake, now + S(1)); if (n->talk) say(n, p, "is also at %s", text(n, from, t, sizeof t)); }
    if (i >= 0) { m->w[i].heard = now; m->w[i].owed = 2; }
    if (fresh && kind != BYE) ping(n, now, p, m, i);            /* does it work in the other direction, too? */
    switch (kind) {
    case PING:
        if (len < NP_HEAD + 10) return 0;
        report(p, m, g16(b + 22), g16(b + 24)); if (b[21] & 1) p->theirs = now;
        pong(n, p, m, from, b);
        if (i >= 0 && (!p->up || !m->w[i].n) && now >= m->w[i].pinged + MS(40)) ping(n, now, p, m, i);      /* the hole in his router is open this very moment */
        wake(n, now); return 0;
    case PONG: {
        if (len < NP_HEAD + 12) return 0;
        report(p, m, g16(b + 21), g16(b + 23)); const int w = b[20] & 15; const np_way* o = &m->w[w]; const uint32_t at = g32(b + 16) - o->salt, rtt = (uint32_t)now - at;
        int ours = 0; for (int j = 0; j < 32; j++) ours |= o->sent[j] == at;      /* he has really got it, there: or he could say that he is where somebody else is, and everything for him would go there */
        if (w < m->nw && o->on && o->gen == b[20] >> 4 && ours && rtt < 10000000u) answered(n, now, p, k, w, rtt);
        if (!m->told && b[25] == 4 && len >= NP_HEAD + 16) { m->told = 1; np_addr a; memset(&a, 0, sizeof a); a.fam = 4; memcpy(a.ip, b + 26, 4); a.port = (uint16_t)g16(b + 30); if (n->talk) say(n, p, "sees us at %s", text(n, &a, t, sizeof t));
            if (n->seen.fam && !n->strict && !memcmp(a.ip, n->seen.ip, 4) && a.port != n->seen.port) {
                n->strict = 1; say(n, NULL, "our router shows us at port %u to the server and at %u to others: with players whose router is strict, too, it only works through the host (or a door in the router)", n->seen.port, a.port); } }
        return 0; }
    case DATA:
        if (len < NP_HEAD + 8 || len > NP_HEAD + 8 + NP_DATA_MAX) return 0;
        p->use = p->data = now; got->from = p->ip; for (int j = 0; j < 4; j++) got->port[j] = (uint16_t)g16(b + 16 + 2 * j); got->data = b + 24; got->len = len - 24; return 1;
    case SIDE: if (len < NP_HEAD + NP_SIDE_LEAST || len > NP_HEAD + NP_DATA_MAX) return 0; got->from = p->ip; got->data = b + NP_HEAD; got->len = len - NP_HEAD; return 2;
    case FORWARD: {      /* we are the host: on to the other one, under his secret */
        if (len < NP_HEAD + 2 + NP_HEAD || !from->fam || !n->host || n->host != n->me) return 0;
        np_path* f = find(n, (uint16_t)g16(b + 16)); const int a = f && f != p && f->up ? active(f) : -1; if (a < 0) return 0;
        np_meet* o = &f->m[a]; if (!o->w[o->best].a.fam) return 0;
        p->theirs = f->theirs = now; p16(b + 16, p->ip); seal(o, b, len, FORWARDED, ++o->out[0]); out(n, &o->w[o->best].a, b, len); return 0; }
    case FORWARDED: {
        if (len < NP_HEAD + 2 + NP_HEAD || !from->fam || g16(b + 16) != g16(b + 20) || g16(b + 16) == p->ip) return 0;
        np_addr a; memset(&a, 0, sizeof a); p16(a.ip, p->ip); p->theirs = now; return np_net_packet(n, now, &a, b + 18, len - 18, got); }      /* sealed by the one who wrote it, whoever hands it over */
    case BYE:
        m->live = 0; m->best = -1;
        if (k && p->m[0].live) { if (p->up && active(p) < 0) { say(n, p, "ended the old meeting, the new one does not work yet"); quiet(n, now, p); } return 0; }      /* he has started again: the newer meeting counts */
        say(n, p, "says goodbye"); if (!used(p, now)) { leave(n, p); return 0; }
        for (int j = 0; j < NP_MEETS; j++) { p->m[j].live = 0; p->m[j].best = -1; }
        if (p->up) { p->up = 0; n->nup--; }
        while (p->nwait) give(n, waiting(n, p));
        p->fail = 1; p->asks = 3; p->since = now; p->round_at = now + S(3); p->rounds = 0; p->was_up = 0; wake(n, now); return 0;
    }
    return 0;
}

/* ---- the server's word -------------------------------------------------------------------------------------------------- */

void np_net_meet(np_net* n, uint64_t now, uint16_t ip, const uint8_t secret[16], int asked, const np_cand* c, int nc)
{
    now = clock_in(n, now); np_path* p = find(n, ip); if (!ip || ip == n->me || (!p && !(p = make(n, now, ip)))) return;
    uint64_t k0, k1; memcpy(&k0, secret, 8); memcpy(&k1, secret + 8, 8); p->theirs = now;      /* also when it is said that we asked: the server repeats a meeting when an address of the other one changes, and he may still want it */
    np_meet* m = NULL; for (int i = 0; i < NP_MEETS; i++) if (p->m[i].live && p->m[i].k0 == k0 && p->m[i].k1 == k1) m = &p->m[i];      /* the same meeting again: maybe with more addresses */
    if (!m) {
        /* behind the new one: the one that works (or worked last), then the newest of the others */
        const int a = active(p); int k = 0, from[NP_MEETS]; np_addr last; int last_kind = -1; memset(&last, 0, sizeof last);
        if (a >= 0) { from[k++] = a; last = p->m[a].w[p->m[a].best].a; last_kind = p->m[a].w[p->m[a].best].kind; }
        for (int i = 0; i < NP_MEETS; i++) if (i != a && p->m[i].live) from[k++] = i;
        for (int i = 0; i < NP_MEETS - 1; i++) if (i < k) n->old[i] = p->m[from[i]]; else n->old[i].live = 0;
        for (int i = 1; i < NP_MEETS; i++) if (n->old[i - 1].live) { p->m[i] = n->old[i - 1]; if (i > 1 || a < 0) p->m[i].knock = DONE; } else { p->m[i].live = 0; p->m[i].best = -1; }
        m = &p->m[0]; memset(m, 0, sizeof *m); m->k0 = k0; m->k1 = k1; m->live = 1; m->best = -1; m->me = n->me; m->born = now; m->until = NP_NEVER;
        if (last_kind >= 0 && last.fam) m->w[add_way(n, m, now, last_kind == NP_LAN || last_kind == NP_V6 ? last_kind : NP_LEARNED, &last)].sure = 1; }
    int open = 0; char t[400]; size_t l = 0; t[0] = 0;
    for (int i = 0; i < nc; i++) {
        if (!c[i].a.port || (c[i].a.fam == 4 && (!c[i].a.ip[0] || c[i].a.ip[0] >= 224))) continue;
        char x[64]; add_way(n, m, now, c[i].kind, &c[i].a); open |= c[i].kind == NP_SEEN || c[i].kind == NP_DOOR; if (l < sizeof t - 90) l += (size_t)snprintf(t + l, sizeof t - l, ", %s %s", KIND[c[i].kind <= NP_SEEN ? c[i].kind : NP_LEARNED], text(n, &c[i].a, x, sizeof x)); }
    m->knock = 0; m->knock_at = now; host_way(n, now, p);
    p->asks = open || p->more ? 3 : 2; p->more = !open; p->ask_at = now + MS(1500); p->round_at = most(p->round_at, now + S(7));      /* the server has not heard his UDP socket yet: ask once more */
    if (!p->up || n->talk || asked) say(n, p, "%s%s%s", asked ? "can be reached at" : "wants to reach us, is at", t[0] ? t + 1 : " no address the server knows", p->up ? " (a new meeting; what works goes on)" : "");
    wake(n, now);
}
void np_net_nobody(np_net* n, uint64_t now, uint16_t ip)
{
    now = clock_in(n, now); np_path* p = find(n, ip); if (!p || p->up) return;      /* up: he has lost the server, not us */
    if (!p->fail) say(n, p, "is not there (the server knows nobody with this address)");
    p->fail = 1; p->asks = 3; p->round_at = now + (p->was_up && now < p->was_up + S(60) ? S(3) : S(5) << (p->rounds < 3 ? p->rounds : 3)); wake(n, now);
}

/* ---- the rest of the port's word ----------------------------------------------------------------------------------------- */

void np_net_init(np_net* n)
{
    memset(n, 0, sizeof *n); n->dup_force = -1; n->due = NP_NEVER; for (int i = 0; i < NP_BUFS; i++) n->buf[i].next = (uint16_t)(i + 2 > NP_BUFS ? 0 : i + 2);
    n->free_first = 1;
}
void np_net_me(np_net* n, uint64_t now, uint16_t ip)
{
    now = clock_in(n, now); if (n->me == ip) return;
    if (n->me && n->np) say(n, NULL, "our address is 10.77.%u.%u now, was 10.77.%u.%u: running connections keep the old one", ip >> 8, ip & 255, n->me >> 8, n->me & 255);
    const int hosting = n->host && n->host == n->me; n->me = ip; if (hosting) n->host = ip;
    for (int i = 0; i < n->np; i++) if (n->ip[i] == ip) leave(n, &n->p[i]);
}
void np_net_online(np_net* n, uint64_t now, int on)
{
    now = clock_in(n, now); n->online = (uint8_t)on; if (on) wake(n, now);
}
void np_net_host(np_net* n, uint64_t now, uint16_t ip)
{
    now = clock_in(n, now); if (n->host == ip) return;
    n->host = ip; if (ip) say(n, NULL, ip == n->me ? "we are the host" : "the host is 10.77.%u.%u", ip >> 8, ip & 255); else say(n, NULL, "no host");
    for (int i = 0; i < n->np; i++) if (n->ip[i]) host_way(n, now, &n->p[i]);
    wake(n, now);
}
int np_net_send(np_net* n, uint64_t now, uint16_t to, const uint16_t port[4], const void* d, uint32_t len)
{
    now = clock_in(n, now); if (!to || to == n->me || len > NP_DATA_MAX) return 0;
    np_path* p = find(n, to); if (!p) { if (!(p = make(n, now, to))) return 0; p->use = now; wake(n, now); }
    if (!used(p, now)) wake(n, now);                 /* it was idle: measure it again from now on */
    if (now > p->sent + S(8)) p->lone = LONE;
    p->use = p->sent = now; const int a = active(p);
    if (a >= 0) { uint8_t b[NP_HEAD + 8 + NP_DATA_MAX]; for (int i = 0; i < 4; i++) p16(b + NP_HEAD + 2 * i, port[i]); memcpy(b + NP_HEAD + 8, d, len); data(n, now, p, b, NP_HEAD + 8 + len); return 1; }
    np_buf* b = p->nwait < WAIT_N ? take(n) : NULL; if (!b) { if (!p->nwait) { p->dropped++; return 0; } b = waiting(n, p); b->next = 0; p->dropped++; }      /* the oldest makes room */
    for (int i = 0; i < 4; i++) p16(b->b + NP_HEAD + 2 * i, port[i]);
    memcpy(b->b + NP_HEAD + 8, d, len); b->len = NP_HEAD + 8 + len; b->t = now; b->next = 0;
    if (p->nwait++) n->buf[p->wait_last - 1].next = number(n, b); else p->wait_first = number(n, b);
    p->wait_last = number(n, b); return 1;
}
/* Beside the title's packets: does not keep the connection alive, does not count as traffic (twice()) nor, if it gets lost, as loss. */
int np_net_side(np_net* n, uint64_t now, uint16_t to, const void* d, uint32_t len)
{
    now = clock_in(n, now); np_path* p = find(n, to); const int a = p ? active(p) : -1; if (a < 0 || len < NP_SIDE_LEAST || len > NP_DATA_MAX) return 0;
    np_meet* m = &p->m[a]; uint8_t b[NP_HEAD + NP_DATA_MAX]; memcpy(b + NP_HEAD, d, len); const uint32_t tx = n->tx_sec;
    seal(m, b, NP_HEAD + len, SIDE, TRYING | ++m->out[1]); emit(n, p, &m->w[m->best].a, b, NP_HEAD + len); n->tx_sec = tx; return 1;
}
void np_net_look(np_net* n, uint64_t now, uint16_t ip)
{
    now = clock_in(n, now); if (!ip || ip == n->me) return;
    np_path* p = find(n, ip); if (!p && !(p = make(n, now, ip))) return;
    if (!used(p, now)) wake(n, now);
    p->look = now;
}
int np_net_quality(np_net* n, uint64_t now, uint16_t ip, np_quality* q)
{
    now = clock_in(n, now); memset(q, 0, sizeof *q); q->bars = q->rtt_us = q->jitter_us = -1; if (ip && ip == n->me) { q->state = 2; q->bars = 5; q->rtt_us = q->jitter_us = 0; return 1; }
    const np_path* p = find(n, ip); if (!p) return 0;
    q->state = p->up ? through_host(p) ? 3 : 2 : p->fail ? 4 : 1; q->bars = p->up ? p->bars : p->fail ? 0 : -1; if (!p->up) return 1;
    const int a = active(p); uint32_t r, j, i, o; if (a >= 0 && measure(&p->m[a].w[p->m[a].best], now, &r, &j)) { q->rtt_us = (int)r; q->jitter_us = (int)j; }
    losses(p, &i, &o); q->loss_pm = (int)((i > o ? i : o) + 5) / 10; return 1;
}
void np_net_shake(np_net* n, uint64_t now, int fresh)
{
    now = clock_in(n, now);
    for (int i = 0; i < n->np; i++) { np_path* p = &n->p[i]; if (!n->ip[i]) continue;
        if (p->up) p->shake = now + S(2); else { knock(n, now, p); if (fresh && used(p, now) && p->asks >= 3) { p->rounds = 0; p->round_at = now; } } }
    wake(n, now);
}
void np_net_bye(np_net* n, uint64_t now)
{
    now = clock_in(n, now);
    for (int k = 0; k < 2; k++) for (int i = 0; i < n->np; i++) if (n->ip[i]) bye(n, &n->p[i]);      /* twice: it may get lost */
    for (int i = 0; i < n->np; i++) if (n->ip[i]) { leave(n, &n->p[i]); i = -1; }
    n->np = 0;
}

/* ---- time ----------------------------------------------------------------------------------------------------------------- */

static uint64_t tick_up(np_net* n, uint64_t now, np_path* p)
{
    const int a = active(p); if (a < 0) { quiet(n, now, p); return now; }
    np_meet* m = &p->m[a]; np_way* w = &m->w[m->best]; const int in_use = used(p, now); uint64_t due = NP_NEVER; char t[120], x[64];
    if (w->wait && now - w->wait > S(3)) {
        numbers(p, now, t, sizeof t); say(n, p, "has not answered for 3 s (%s %s; %s): knocking again", KIND[w->kind], text(n, &w->a, x, sizeof x), t); quiet(n, now, p); return now; }
    if (w->wait) due = w->wait + S(3) + 1;
    if (m->knock == DONE) {
        const int silent = p->sent + S(1) > now && p->data + S(3) > now && now - p->heard > MS(700);      /* he sends all the time, and suddenly nothing */
        const int worry = silent || now < p->shake || (w->wait && now - w->wait > patience(w));
        const uint64_t every = worry ? MS(250) : in_use ? S(1) : S(10);
        if (now >= w->pinged + every) { ping(n, now, p, m, m->best); if (worry) ping_all(n, now, p, m, m->best); }
        due = least(due, w->pinged + every);
        if (!worry) { if (w->wait) due = least(due, w->wait + patience(w) + 1); if (p->sent + S(1) > now && p->data + S(3) > now) due = least(due, most(p->heard + MS(700) + 1, now + MS(10))); }
        if (in_use && !worry && now >= p->alt_at) {      /* are the others still there, has one become quicker? */
            const int by_host = w->kind == NP_HOST;
            for (int i = 0; i < m->nw; i++) if (i != m->best && m->w[i].on && m->w[i].kind != NP_HOST && (m->w[i].n || (by_host && now / S(1) % 5 == 0 && knocks(&m->w[i])))) ping(n, now, p, m, i);
            p->alt_at = now + (by_host ? S(1) : S(10)); }
        if (in_use && !worry) due = least(due, p->alt_at); }
    if (!p->settled && now >= m->up + S(2)) {
        p->settled = 1; numbers(p, now, t, sizeof t); say(n, p, "%s: %s %s, %s, %d bars", w->kind == NP_HOST ? "only through the host" : "direct", KIND[w->kind], text(n, &w->a, x, sizeof x), t, p->bars); }
    if (!p->settled) due = least(due, m->up + S(2));
    return due;
}
/* The host has the others to carry as well: once the way through him works he is not knocked at any more but asked once a second, like any way in use. */
static int carries(const np_path* p, const np_way* w, uint64_t now) { return p->up && w->kind == NP_HOST && w->n > 2 && now < w->pinged + S(1) && !(w->wait && now - w->wait > patience(w)); }
static uint64_t tick(np_net* n, uint64_t now, np_path* p)
{
    uint64_t due; const uint64_t end = need(p) + (p->up ? S(60) : S(10));
    if (now >= end) {
        bye(n, p); if (p->up || n->talk) say(n, p, "is not needed any more"); leave(n, p); return NP_NEVER; }
    while (p->nwait && n->buf[p->wait_first - 1].t + WAIT_T <= now) { give(n, waiting(n, p)); p->dropped++; }
    second(p, now); due = least(end, p->up ? ((uint64_t)p->hsec + 1) * S(1) : NP_NEVER);
    for (int i = 1; i < NP_MEETS; i++) if (p->m[i].live) { if (now >= p->m[i].until) { p->m[i].live = 0; p->m[i].best = -1; } else due = least(due, p->m[i].until); }

    /* a new round of asking: nothing works, or only the way through the host does */
    const int in_use = used(p, now), a = active(p); const np_way* w = p->up && a >= 0 ? &p->m[a].w[p->m[a].best] : NULL;
    const int trouble = w && ((w->wait && now - w->wait > MS(1500)) || (p->sent + S(1) > now && p->data + S(3) > now && now - p->heard > MS(1500)));
    if (trouble && !p->anew) { p->anew = 1; p->asks = 3; p->round_at = now; }      /* not waiting for the 3 s to be over: his address may be another one now */
    if (in_use && (!p->up || trouble || through_host(p))) {
        if (now >= p->round_at && p->asks >= 3) { p->asks = p->more = 0; p->ask_at = now; p->round_at = now + (trouble ? S(7) : p->up ? S(60) << (p->rounds < 3 ? p->rounds : 2) : p->was_up && now < p->was_up + S(60) ? S(7) : S(8) << (p->rounds < 3 ? p->rounds : 3)); if (p->rounds < 9) p->rounds++; }
        if (p->asks < 3 && n->online && now >= p->ask_at) { n->ask(n->user, p->ip); p->asks++; p->ask_at = now + MS(1500); }
        if (p->asks < 3) { if (n->online) due = least(due, p->ask_at); } else due = least(due, p->round_at); }
    if (!p->up && !p->fail) {
        if (now >= p->since + S(4)) {
            int w = 0, h = 0; for (int i = 0; i < p->m[0].nw && p->m[0].live; i++) { w += p->m[0].w[i].on; h += p->m[0].w[i].on && p->m[0].w[i].heard; }
            p->fail = 1; if (p->bad) say(n, p, "%u packets under a secret we do not have", p->bad); say(n, p, !n->online ? "no way to him: the server is away" : !p->m[0].live ? "no way to him: the server has not brought us together" : "no way to him: %d addresses knocked at, %s", w, h ? "his packets come in, ours do not get there" : "nothing came back"); }
        else due = least(due, p->since + S(4)); }

    for (int i = 0; i < NP_MEETS; i++) {
        np_meet* m = &p->m[i]; if (!m->live || m->knock == DONE) continue;
        if (p->up && (m->best >= 0 && m->w[m->best].kind != NP_HOST ? now >= m->up + S(1) : m->knock >= KNOCKS)) { m->knock = DONE; continue; }
        if (now >= m->knock_at) {
            if (m->knock < KNOCKS) { for (int k = 0; k < m->nw; k++) if (m->w[k].on && knocks(&m->w[k]) && !carries(p, &m->w[k], now)) ping(n, now, p, m, k); m->knock_at = now + (m->knock < 2 ? MS(50) : m->knock < 4 ? MS(100) : MS(200)); m->knock++; }
            else { if (in_use) ping_all(n, now, p, m, -1); m->knock_at = now + S(1); } }
        due = least(due, m->knock_at); }
    if (p->up) due = least(due, tick_up(n, now, p));
    return due;
}
void np_net_tick(np_net* n, uint64_t now)
{
    now = clock_in(n, now); if (n->due <= now && n->tick_at && now - n->due > n->late) n->late = (uint32_t)least(now - n->due, 0xFFFFFFFFu);
    n->tick_at = now; n->due = NP_NEVER;
    while (n->rep_first && n->buf[n->rep_first - 1].t <= now) {
        np_buf* b = &n->buf[n->rep_first - 1]; if (!(n->rep_first = b->next)) n->rep_last = 0;
        const np_path* p = find(n, b->ip); if (p) emit(n, p, &b->to, b->b, b->len); give(n, b); }
    uint64_t due = n->rep_first ? n->buf[n->rep_first - 1].t : NP_NEVER;
    for (int i = 0; i < n->np; i++) if (n->ip[i]) due = least(due, tick(n, now, &n->p[i]));
    if (n->nup && now >= n->sec_at) { n->a_sec = n->tx_sec > n->a_sec - n->a_sec / 8 ? n->tx_sec : n->a_sec - n->a_sec / 8; n->tx_sec = n->lone_sec = 0; twice(n, now); n->sec_at = (now / S(1) + 1) * S(1); }
    if (now >= n->sum_at) {      /* every 30 s one line about all that is in use */
        char t[600], x[120]; size_t l = 0; int k = 0;
        for (int i = 0; i < n->np; i++) { const np_path* p = &n->p[i]; if (!n->ip[i] || !p->up || now >= p->use + S(5)) continue;
            numbers(p, now, x, sizeof x); k++; if (l < sizeof t - 170) l += (size_t)snprintf(t + l, sizeof t - l, " | %u.%u %s%s%s", p->ip >> 8, p->ip & 255, x, p->dup ? ", twice" : "", through_host(p) ? ", through the host" : ""); }
        if (k && n->sum_at) say(n, NULL, "%d players, out %u in %u packets, %u and %u KB/s, timers up to %u.%u ms late%s", k, n->txp, n->rxp, n->tx / 30 / 1024, n->rx / 30 / 1024, n->late / 1000, n->late / 100 % 10, t);
        n->tx = n->rx = n->txp = n->rxp = n->late = 0; n->sum_at = now + S(30); }
    if (n->nup) due = least(due, least(n->sum_at, n->sec_at));
    n->due = most(least(n->due, due), now + 300);      /* whatever happens: never round and round without a pause */
}
