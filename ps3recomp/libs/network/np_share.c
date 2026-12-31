// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ps3recomp - files from player to player (np_share.h) */
#include "np_share.h"
#include <stdlib.h>
#include <string.h>

#define MS 1000ull
#define SEC 1000000ull
#define WANT_EVERY (200 * MS)
#define NS_LEAST   6            /* the short ones, zeros behind: with the head 22 bytes, the least a packet between players has */

static uint16_t g16(const uint8_t* b) { return (uint16_t)(b[0] << 8 | b[1]); }
static uint32_t g32(const uint8_t* b) { return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }
static uint8_t* p16(uint8_t* b, uint32_t v) { b[0] = (uint8_t)(v >> 8); b[1] = (uint8_t)v; return b + 2; }
static uint8_t* p32(uint8_t* b, uint32_t v) { b[0] = (uint8_t)(v >> 24); b[1] = (uint8_t)(v >> 16); b[2] = (uint8_t)(v >> 8); b[3] = (uint8_t)v; return b + 4; }
/* The list of what somebody offers: an empty one is as long as the short packets, or it would never go out and he who takes his only design off keeps it with all the others */
static uint32_t list_size(int n) { return n ? 4u + (uint32_t)n * 22u : NS_LEAST; }
#define BIT(m, i) ((m)[(i) >> 3] >> ((i) & 7) & 1)

static ns_peer* peer(np_share* s, uint16_t ip) { for (int i = 0; ip && i < NS_PEERS; i++) if (s->p[i].ip == ip) return &s->p[i]; return 0; }
/* the whole offer, not the name alone: who says something wrong about a file does not stand in the way of him who has it */
static ns_job*  job_of(np_share* s, const ns_file* f) { for (int i = 0; i < NS_JOBS; i++) { const ns_file* g = &s->j[i].f; if (s->j[i].state && g->what == f->what && g->size == f->size && !memcmp(g->name, f->name, 16)) return &s->j[i]; } return 0; }
static void     job_end(ns_job* j) { free(j->d); memset(j, 0, sizeof *j); }

void np_share_init(np_share* s, uint16_t me) { s->me = me; s->serial = 1; s->jobs = 1; s->n = 0; memset(s->p, 0, sizeof s->p); memset(s->j, 0, sizeof s->j); s->now = s->free_at = s->calm_at = s->line_at = s->line_cut = 0; s->due = 0; s->line = s->went = 0; s->fast = 1; }

void np_share_mine(np_share* s, const ns_file* f, int n) {
    if (n > NS_HAVES) n = NS_HAVES;
    if (n == s->n && (!n || !memcmp(s->f, f, (size_t)n * sizeof *f))) return;
    memset(s->f, 0, sizeof s->f);
    if (n) memcpy(s->f, f, (size_t)n * sizeof *f);
    s->n = (uint8_t)n;
    if (!++s->serial) s->serial = 1;                                    /* 0 = has heard nothing yet */
    for (int i = 0; i < NS_PEERS; i++) s->p[i].tell_at = 0, s->p[i].tells = 0;
    s->due = 0;
}
void np_share_quiet(np_share* s, int on) { s->quiet = (uint8_t)on; s->due = 0; }

void np_share_room(np_share* s, uint64_t now, const uint16_t* ip, int n, uint16_t host) {
    s->host = host;
    for (int i = 0; i < NS_PEERS; i++) { int k = 0; while (k < n && ip[k] != s->p[i].ip) k++; if (s->p[i].ip && k == n) memset(&s->p[i], 0, sizeof s->p[i]); }
    for (int k = 0; k < n; k++) if (ip[k] && ip[k] != s->me && !peer(s, ip[k])) for (int i = 0; i < NS_PEERS; i++) if (!s->p[i].ip) { s->p[i].ip = ip[k]; s->p[i].tell_at = now; break; }
    for (int i = 0; i < NS_JOBS; i++) if (s->j[i].state && !peer(s, s->j[i].owner)) job_end(&s->j[i]);
    s->due = 0;
}

int np_share_get(np_share* s, uint16_t from, const ns_file* f, int first) {
    const ns_job* was = job_of(s, f); int i = was ? (int)(was - s->j) : 0;
    if (!was) {
        if (!f->size || f->size > NS_FILE_MAX || !peer(s, from)) return 0;
        while (i < NS_JOBS && s->j[i].state) i++;
        if (i == NS_JOBS) return 0;
        s->j[i].f = *f; s->j[i].owner = from; s->j[i].state = 1;
    }
    if (first && s->j[i].state == 1) {                                  /* before all that wait */
        int k = 0; while (k < i && s->j[k].state == 2) k++;
        const ns_job j = s->j[i]; memmove(&s->j[k + 1], &s->j[k], (size_t)(i - k) * sizeof j); s->j[k] = j;
    }
    s->due = 0;
    return 1;
}
void np_share_forget(np_share* s, const uint8_t name[16]) { for (int i = 0; i < NS_PEERS; i++) if (s->p[i].on && !memcmp(s->p[i].name, name, 16)) s->p[i].on = 0; }

/* ---- fetching ---- */
static int lists(const ns_peer* p, const uint8_t name[16], uint32_t size) { for (int k = 0; p->ip && k < p->n; k++) if ((!size || p->f[k].size == size) && !memcmp(p->f[k].name, name, 16)) return 1; return 0; }
/* From whom: the owner, others who offer the same file, the host (he has fetched it too). After every failure the next one: who only says that he has it stops nobody. */
static uint16_t giver(np_share* s, const ns_job* j) {
    uint16_t c[NS_PEERS + 2]; int n = 0;
    if (s->way(s->user, j->owner) == 1) c[n++] = j->owner;
    for (int i = 0; i < NS_PEERS; i++) { const ns_peer* p = &s->p[i]; if (p->ip && p->ip != j->owner && (p->ip == s->host || lists(p, j->f.name, j->f.size)) && s->way(s->user, p->ip) == 1) c[n++] = p->ip; }
    return n ? c[j->tries % n] : 0;
}
static void want(np_share* s, ns_job* j, int done) {
    uint8_t b[1 + 2 + 16 + 4 + 4 + 2 + 1 + NS_PIECES / 8], *o = b; *o++ = 3;
    o = p16(o, j->job); memcpy(o, j->f.name, 16); o += 16; o = p32(o, j->top); o = p32(o, j->got);
    int64_t late = j->low == INT64_MAX ? INT64_MAX : j->low - (j->base[0] < j->base[1] ? j->base[0] : j->base[1]);
    o = p16(o, (uint32_t)(late < 0 ? 0 : late / 100 > 65535 ? 65535 : late / 100));                    /* 65535: nothing came */
    uint32_t n = done ? 0 : ((j->f.size + NS_PIECE - 1) / NS_PIECE + 7) / 8;
    *o++ = (uint8_t)n; memcpy(o, j->miss, n); o += n;
    s->out(s->user, j->from, b, (uint32_t)(o - b));
    j->low = INT64_MAX;
}
/* Who is sending it just now hears it at once: without that he goes on for a second and a half, up to 1.2 MB in a room of 8. */
void np_share_drop(np_share* s, const ns_file* f) { ns_job* j = job_of(s, f); if (!j) return; if (j->state == 2) want(s, j, 1); job_end(j); }
static void fetch(np_share* s, uint64_t now) {
    int on = 0;
    for (int i = 0; i < NS_JOBS; i++) on += s->j[i].state == 2;
    for (int i = 0; i < NS_JOBS; i++) { ns_job* j = &s->j[i];
        if (j->state == 1 && on < NS_ACTIVE && now >= j->again) {
            uint16_t from = giver(s, j);
            for (int k = 0; from && k < NS_JOBS; k++) if (s->j[k].state == 2 && s->j[k].from == from) from = 0;
            if (!from) continue;
            if (!j->d) { j->d = malloc(j->f.size); if (!j->d) continue; uint32_t n = (j->f.size + NS_PIECE - 1) / NS_PIECE; j->left = n; for (uint32_t k = 0; k < n; k++) j->miss[k >> 3] |= (uint8_t)(1 << (k & 7)); }
            j->state = 2; j->from = from; j->job = s->jobs++; j->top = j->got = 0; j->low = j->base[0] = j->base[1] = INT64_MAX; j->base_at = now; j->ask = now; j->heard = j->began = now; on++;
        }
        if (j->state != 2) continue;
        const int long_ = now - j->began > 60 * SEC;                    /* somebody else's turn: or one who gives a piece now and then keeps it from us for ever. What has come stays */
        if (long_) want(s, j, 1);
        if (long_ || now - j->heard > 4 * SEC || s->way(s->user, j->from) != 1) { j->state = 1; j->again = now + (j->tries < 5 ? 1 : 10) * SEC; if (j->tries < 250) j->tries++; continue; }
        if (now >= j->ask) { want(s, j, 0); j->ask = now + WANT_EVERY; }
        if (j->ask < s->due) s->due = j->ask;
    }
}
static void piece(np_share* s, uint64_t now, uint16_t from, const uint8_t* b, uint32_t len) {
    if (len < 13) return;
    ns_job* j = 0; for (int i = 0; i < NS_JOBS; i++) if (s->j[i].state == 2 && s->j[i].from == from && s->j[i].job == g16(b + 1)) j = &s->j[i];
    if (!j) return;
    uint32_t k = g16(b + 3), no = g32(b + 5), at = k * NS_PIECE;
    if (at >= j->f.size || len - 13 != (j->f.size - at < NS_PIECE ? j->f.size - at : NS_PIECE)) return;
    int64_t t = (int64_t)(int32_t)((uint32_t)now - g32(b + 9));                       /* their clock is not ours: only the changes count */
    if (now - j->base_at > 15 * SEC) { j->base[1] = j->base[0]; j->base[0] = INT64_MAX; j->base_at = now; }
    if (t < j->base[0]) j->base[0] = t;
    if (t < j->low) j->low = t;
    if ((int32_t)(no - j->top) > 0) j->top = no;
    j->got++; j->heard = now;
    if (!BIT(j->miss, k)) return;
    memcpy(j->d + at, b + 13, len - 13); j->miss[k >> 3] &= (uint8_t)~(1 << (k & 7)); s->fetched++;
    if (--j->left) return;
    uint8_t n[16]; s->name(s->user, j->d, j->f.size, n);
    want(s, j, 1);
    ns_file f = j->f; uint8_t* d = j->d; int good = !memcmp(n, f.name, 16);
    j->d = 0; job_end(j); s->due = 0;
    if (good) s->got(s->user, from, &f, d); else { free(d); s->bad(s->user, from, &f); }
}

/* ---- giving ---- */
/* The most for everybody together and for one player (bytes/s), how much waiting in the line we may cause (0.1 ms), how we begin. [1]: in a match */
#ifndef NS_ALL
#define NS_ALL 128000
#define NS_LATE 100
#endif
static const struct { uint32_t all, one, late, start; } lim[2] = { { 1000000, 500000, 300, 96000 }, { NS_ALL, NS_ALL / 2, NS_LATE, 32000 } };
#define RATE_MIN 4000

static int may_give(np_share* s, const uint8_t name[16]) {
    for (int i = 0; i < s->n; i++) if (!memcmp(s->f[i].name, name, 16)) return 1;
    if (s->host == s->me) for (int i = 0; i < NS_PEERS; i++) if (lists(&s->p[i], name, 0)) return 1;
    return 0;
}
static void no(np_share* s, uint16_t to, uint16_t job, int why) { uint8_t b[NS_LEAST] = { 5 }; p16(b + 1, job); b[3] = (uint8_t)why; s->out(s->user, to, b, sizeof b); }

static void wanted(np_share* s, uint64_t now, ns_peer* p, const uint8_t* b, uint32_t len) {
    if (len < 30 || len != 30u + b[29]) return;
    uint16_t job = g16(b + 1); uint32_t top = g32(b + 19), got = g32(b + 23), late = g16(b + 27), n = b[29];
    if (!n) { if (p->on && p->job == job) p->on = 0, s->due = 0; return; }
    if (!p->since || now - p->since > 600 * SEC) p->since = now, p->given = 0;
    if (p->given >= NS_GIVE_MAX + NS_FILE_MAX) { p->on = 0; s->due = 0; no(s, p->ip, job, 1); return; }      /* in the middle of a file, too: he can say for ever that all of it is missing */
    if (!p->on || p->job != job) {
        uint32_t size = 0; const uint8_t* d = may_give(s, b + 3) && p->given < NS_GIVE_MAX ? s->have(s->user, b + 3, &size) : 0;
        if (!d || !size || size > NS_FILE_MAX) { no(s, p->ip, job, 1); return; }
        memcpy(p->name, b + 3, 16); memset(p->num, 0, sizeof p->num);
        p->on = 1; p->job = job; p->d = d; p->size = size; p->pieces = (uint16_t)((size + NS_PIECE - 1) / NS_PIECE); p->at = 0; p->no = p->top = p->got = 0; p->rate = lim[s->quiet].one; p->fine = 1; p->first = p->last = p->due = p->said = now; p->late = 65535; p->cut = 0;
    }
    if (n != (p->pieces + 7u) / 8 || top > p->no) return;
    memcpy(p->miss, b + 30, n); p->asked = now; s->due = 0;
    /* first in line? else he may ask again in a second */
    int before = 0; for (int i = 0; i < NS_PEERS; i++) before += s->p[i].on && &s->p[i] != p && (s->p[i].first < p->first || (s->p[i].first == p->first && s->p[i].ip < p->ip));
    if (before >= NS_GIVES) { p->on = 2; if (now >= p->no_at) no(s, p->ip, job, 2), p->no_at = now + SEC / 2; return; }
    if (p->on == 2) { p->on = 1; p->due = now; }
    /* How fast: up while the line is empty, down when packets begin to wait in it or get lost. Judged by 8 pieces, or what comes in a second: one or two say nothing on a line that jitters (WLAN).
     * Much too late: 3 will do. */
    if (late < p->late) p->late = (uint16_t)late;
    if (top <= p->top || p->late == 65535) return;
    uint32_t dt = top - p->top, dg = got - p->got, lost = dg < dt ? dt - dg : 0, T = lim[s->quiet].late;
    if (dt < 8 && now - p->said < SEC && (dt < 3 || p->late <= 2 * T)) return;
    late = p->late; p->late = 65535; p->top = top; p->got = got;
#ifdef NS_FIXED                                                           /* for the simulation: what it would be without looking at the line */
    p->rate = lim[s->quiet].one; s->line = lim[s->quiet].all; return;
#endif
    int lossy = lost > 1 && lost * 25 > dt; uint32_t over = late <= T ? 0 : late - T > T ? T : late - T;
    p->fine = !lossy && !over; p->said = now;
    uint32_t used = now - s->line_at > 100 * MS ? (uint32_t)(s->went * SEC / (now - s->line_at)) : s->line;
    if (p->fine) {
        p->rate += lim[s->quiet].one / 16;
        if (now - s->line_at > 300 * MS) { if (used > s->line / 10 * 7) s->line += s->fast ? s->line / 2 : lim[s->quiet].all / 64; s->line_at = now; s->went = 0; }
    } else if (now - p->cut > 400 * MS || over) {
        p->rate -= over ? p->rate / 2 * over / T : p->rate * 3 / 10; p->cut = now;
        /* his line or ours? Ours, unless somebody else is just now getting everything in time */
        int ours = 1; for (int i = 0; i < NS_PEERS; i++) { ns_peer* q = &s->p[i]; if (q != p && q->ip && q->on == 1 && q->fine && now - q->said < 500 * MS) ours = 0; }
        if (ours && now - s->line_cut > 400 * MS) {
            uint32_t u = used < s->line ? used : s->line; s->line = u - (over ? u / 2 * over / T : u * 3 / 10); s->fast = 0; s->line_cut = s->line_at = now; s->went = 0;
            if (over) s->free_at = now + (late > 3000 ? 3000 : late) * 100ull;          /* let what waits in it run out first */
        }
    }
    if (p->rate < RATE_MIN) p->rate = RATE_MIN;
    if (p->rate > lim[s->quiet].one) p->rate = lim[s->quiet].one;
    if (s->line < 2 * RATE_MIN) s->line = 2 * RATE_MIN;
    if (s->line > lim[s->quiet].all) s->line = lim[s->quiet].all;
}
/* The next piece to send: never sent, or sent before something that has arrived. After half a second of silence: all that is missing. */
static int next_piece(ns_peer* p, uint64_t now) {
    for (int again = 0; again < 2; again++) {
        for (uint32_t i = 0; i < p->pieces; i++) { uint32_t k = (p->at + i) % p->pieces; if (BIT(p->miss, k) && (!p->num[k] || p->num[k] + 3 <= p->top)) return (int)k; }
        if (now - p->last < 500 * MS) return -1;
        memset(p->num, 0, sizeof p->num);
    }
    return -1;
}
static void give(np_share* s, uint64_t now) {
    if (!s->line) s->line = lim[s->quiet].start, s->line_at = now;
    if (now >= s->calm_at + 10 * SEC) s->calm_at = now;                    /* every 10 s nothing for 0.3 s: the line runs empty and everybody sees how fast it can be */
    if (now < s->calm_at + 300 * MS && s->calm_at > 10 * SEC && s->sent) { uint64_t t = s->calm_at + 300 * MS; int any = 0; for (int i = 0; i < NS_PEERS; i++) any |= s->p[i].on; if (any) { if (t < s->due) s->due = t; return; } }
    for (;;) {
        ns_peer* p = 0;
        for (int i = 0; i < NS_PEERS; i++) { ns_peer* q = &s->p[i]; if (!q->ip || !q->on) continue; if (now - q->asked > 1500 * MS) { q->on = 0; continue; } if (q->on == 1 && (!p || q->due < p->due)) p = q; }
        if (!p) return;
        uint64_t t = p->due > s->free_at ? p->due : s->free_at;
        if (t > now) { if (t < s->due) s->due = t; return; }
        int k = s->way(s->user, p->ip) == 1 ? next_piece(p, now) : -1;
        if (k < 0) { p->due = now + 20 * MS; continue; }
        uint32_t at = (uint32_t)k * NS_PIECE, n = p->size - at < NS_PIECE ? p->size - at : NS_PIECE, one = p->rate < lim[s->quiet].one ? p->rate : lim[s->quiet].one, all = s->line < lim[s->quiet].all ? s->line : lim[s->quiet].all;
        uint8_t b[NS_WIRE_MAX]; b[0] = 4; p16(b + 1, p->job); p16(b + 3, (uint32_t)k); p32(b + 5, ++p->no); p32(b + 9, (uint32_t)now); memcpy(b + 13, p->d + at, n);
        s->out(s->user, p->ip, b, 13 + n);
        s->sent++; s->resent += p->num[k] != 0; p->num[k] = p->no; p->at = (uint16_t)((k + 1) % p->pieces); p->last = now; p->given += n; s->went += n + 60;
        /* evenly, never a burst: what was missed while we slept is not made up for */
        p->due = (p->due + 30 * MS > now ? p->due : now) + (n + 60) * SEC / one;
        s->free_at = (s->free_at + 30 * MS > now ? s->free_at : now) + (n + 60) * SEC / all;
    }
}

/* ---- both ---- */
void np_share_packet(np_share* s, uint64_t now, uint16_t from, const uint8_t* b, uint32_t len) {
    ns_peer* p = peer(s, from);
    if (!p || !len) return;
    s->now = now;
    if (b[0] == 1 && len >= 4 && b[3] <= NS_HAVES && len == list_size(b[3]) && b[1]) {
        uint8_t a[NS_LEAST] = { 2, b[1] }; s->out(s->user, from, a, sizeof a);
        if (p->told != b[2]) p->told = b[2], s->due = 0;                /* he was away and has forgotten our list: he gets it again */
        ns_file f[NS_HAVES]; int n = 0; memset(f, 0, sizeof f);
        for (int i = 0; i < b[3]; i++) { const uint8_t* e = b + 4 + i * 22; const uint32_t size = g32(e + 2); if (!size || size > NS_FILE_MAX) continue; f[n].what = g16(e); f[n].size = size; memcpy(f[n++].name, e + 6, 16); }
        if (b[1] == p->serial && n == p->n && !memcmp(f, p->f, sizeof f)) return;          /* the serial alone says nothing: who was away counts from the start again */
        p->serial = b[1]; p->n = (uint8_t)n; memcpy(p->f, f, sizeof f);
        s->heard(s->user, from, p->f, p->n);
    } else if (b[0] == 2 && len == NS_LEAST) p->told = b[1];
    else if (b[0] == 3) wanted(s, now, p, b, len);
    else if (b[0] == 4) piece(s, now, from, b, len);
    else if (b[0] == 5 && len == NS_LEAST) for (int i = 0; i < NS_JOBS; i++) { ns_job* j = &s->j[i]; if (j->state != 2 || j->from != from || j->job != g16(b + 1)) continue;
        if (b[3] == 2) { j->ask = now + SEC; j->heard = now; } else { j->state = 1; j->again = now + 2 * SEC; if (j->tries < 250) j->tries++; } }
}
void np_share_tick(np_share* s, uint64_t now) {
    s->now = now; s->due = now + SEC;
    for (int i = 0; i < NS_PEERS; i++) { ns_peer* p = &s->p[i];
        if (!p->ip || p->told == s->serial) continue;                   /* an empty list is said too: the others learn from it what we have heard from them */
        if (now >= p->tell_at && s->way(s->user, p->ip)) { uint8_t b[4 + NS_HAVES * 22] = { 0 }, *o = b; *o++ = 1; *o++ = s->serial; *o++ = p->serial; *o++ = s->n; for (int k = 0; k < s->n; k++) { o = p16(o, s->f[k].what); o = p32(o, s->f[k].size); memcpy(o, s->f[k].name, 16); o += 16; } s->out(s->user, p->ip, b, list_size(s->n)); p->tell_at = now + (p->tells < 10 ? 1 : 10) * SEC; if (p->tells < 250) p->tells++; }
        if (p->tell_at > now && p->tell_at < s->due) s->due = p->tell_at;
    }
    fetch(s, now); give(s, now);
}
