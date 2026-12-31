// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* fuzz: one np_share among strangers who send rubbish, half-right and changed packets, while the room changes under it. Built with the address and undefined-behaviour sanitizers. */
#include "../../libs/network/np_share.c"
#include "../../libs/network/np_path.h"      /* NP_SIDE_LEAST: what np_net_side lets out */
#include <stdio.h>
#include <time.h>
static uint64_t R = 1; static uint32_t rnd(uint32_t n) { R ^= R << 13; R ^= R >> 7; R ^= R << 17; return n ? (uint32_t)(R >> 13) % n : 0; }
static np_share s; static uint8_t mine[4][300000]; static ns_file mf[4], his[8][4]; static uint8_t last[64][1100]; static uint32_t lastn[64]; static int lp; static long nout, ngot, nbad, nheard, ngave;
static uint8_t* theirs[8][4], * given[4];      /* given: a copy of mine[i], comes and goes */
static void name16(void* u, const uint8_t* d, uint32_t n, uint8_t o[16]) { (void)u; uint64_t a = 1469598103934665603ull, b = n; for (uint32_t i = 0; i < n; i++) { a = (a ^ d[i]) * 1099511628211ull; b = (b + d[i]) * 6364136223846793005ull + 1; } memcpy(o, &a, 8); memcpy(o + 8, &b, 8); }
static void out(void* u, uint16_t to, const void* b, uint32_t len) { (void)u; if (!to || len < NP_SIDE_LEAST || len > NS_WIRE_MAX) { printf("BAD OUT %u\n", len); abort(); } nout++; if (((const uint8_t*)b)[0] == 4) ngave++; lp = (lp + 1) & 63; memcpy(last[lp], b, len); lastn[lp] = len; }
static int way(void* u, uint16_t ip) { (void)u; return (ip * 7 + (int)(R >> 60)) % 9 ? 1 : (int)(R >> 61 & 1) * 2; }
static const uint8_t* have(void* u, const uint8_t n[16], uint32_t* size) { (void)u; for (int i = 0; i < 4; i++) if (!memcmp(mf[i].name, n, 16)) { *size = mf[i].size; return given[i]; } return 0; }
static void heard(void* u, uint16_t from, const ns_file* f, int n) { (void)u; nheard++; for (int i = 0; i < n; i++) if (rnd(4)) np_share_get(&s, from, &f[i], (int)rnd(2)); }
static void got(void* u, uint16_t from, const ns_file* f, uint8_t* d) { (void)u; (void)from; volatile uint8_t x = d[f->size - 1]; (void)x; ngot++; free(d); }
static void bad(void* u, uint16_t from, const ns_file* f) { (void)u; (void)from; (void)f; nbad++; }
/* what must always be true: an overrun inside the structure is seen here, not by the sanitizer */
static void check(void) {
    int act = 0;
    for (int i = 0; i < NS_PEERS; i++) { const ns_peer* p = &s.p[i]; if (p->n > NS_HAVES || p->on > 2 || p->fine > 1 || p->pieces > NS_PIECES || p->size > NS_FILE_MAX || p->given > NS_GIVE_MAX + NS_PIECE || p->top > p->no || (p->on && (!p->d || p->pieces != (p->size + NS_PIECE - 1) / NS_PIECE || p->at >= p->pieces))) { printf("BROKEN peer %d\n", i); abort(); }
        if (p->on) for (uint32_t k = 0; k < NS_PIECES; k++) if (p->num[k] > p->no || (k >= p->pieces && p->num[k])) { printf("BROKEN num %u of %u\n", k, p->pieces); abort(); } }
    for (int i = 0; i < NS_JOBS; i++) { const ns_job* j = &s.j[i]; act += j->state == 2; if (j->state > 2 || (j->state == 2 && !j->d) || j->f.size > NS_FILE_MAX) { printf("BROKEN job\n"); abort(); } if (j->d) { uint32_t left = 0, n = (j->f.size + NS_PIECE - 1) / NS_PIECE; for (uint32_t k = 0; k < NS_PIECES; k++) if (BIT(j->miss, k)) { left++; if (k >= n) { printf("BROKEN miss\n"); abort(); } } if (left != j->left || !left) { printf("BROKEN left\n"); abort(); } } }
    for (int i = 0; i < NS_JOBS; i++) for (int k = 0; k < i; k++) if (s.j[i].state && s.j[k].state && !memcmp(s.j[i].f.name, s.j[k].f.name, 16) && s.j[i].f.size == s.j[k].f.size && s.j[i].f.what == s.j[k].f.what) { printf("BROKEN: twice\n"); abort(); }
    if (act > NS_ACTIVE) { printf("BROKEN too many\n"); abort(); }
}
int main(int argc, char** argv) {
    setvbuf(stdout, 0, _IONBF, 0);
    long rounds = argc > 1 ? atol(argv[1]) : 1000000; R = (argc > 2 ? strtoull(argv[2], 0, 10) : 1) * 0x9E3779B97F4A7C15ull | 1; uint64_t now = 200000000ull; clock_t c0 = clock();
    static const uint32_t sz[4] = { 1, 1025, 40000, 300000 };
    for (int i = 0; i < 4; i++) { mf[i].what = (uint16_t)(900 + i); mf[i].size = sz[i]; for (uint32_t k = 0; k < sz[i]; k++) mine[i][k] = (uint8_t)rnd(256); name16(0, mine[i], sz[i], mf[i].name); given[i] = memcpy(malloc(sz[i]), mine[i], sz[i]); }
    for (int p = 0; p < 8; p++) for (int i = 0; i < 4; i++) { uint32_t n = 1 + rnd(6000); theirs[p][i] = malloc(n); for (uint32_t k = 0; k < n; k++) theirs[p][i][k] = (uint8_t)rnd(256); his[p][i].size = n; his[p][i].what = 910; name16(0, theirs[p][i], n, his[p][i].name); if (!rnd(6)) his[p][i].name[0] ^= 1; }
    s.out = out; s.way = way; s.have = have; s.name = name16; s.heard = heard; s.got = got; s.bad = bad; np_share_init(&s, 1); np_share_mine(&s, mf, 4);
    uint16_t room[40]; int nr = 5; for (int i = 0; i < 40; i++) room[i] = (uint16_t)(1 + i); np_share_room(&s, now, room, nr, 1);
    for (long r = 0; r < rounds; r++) {
        now += rnd(8) ? rnd(3000) : rnd(400000);
        uint8_t b[1200]; uint32_t n = 0; uint16_t from = (uint16_t)(1 + rnd(9)); int p = (from - 1) & 7;
        switch (rnd(10)) {
        case 0: n = rnd(1100); for (uint32_t i = 0; i < n; i++) b[i] = (uint8_t)rnd(256); if (n) b[0] = (uint8_t)rnd(7); break;
        case 1: { uint8_t* o = b; *o++ = 1; *o++ = (uint8_t)(rnd(3) ? s.p[rnd(8)].serial : rnd(256)); *o++ = (uint8_t)(rnd(2) ? s.serial : rnd(256)); uint32_t k = rnd(6); *o++ = (uint8_t)k; for (uint32_t i = 0; i < k; i++) { const ns_file* f = &his[p][rnd(4)]; o = p16(o, f->what); o = p32(o, rnd(8) ? f->size : (uint32_t)R); memcpy(o, f->name, 16); o += 16; } n = (uint32_t)(o - b); break; }
        case 2: case 3: case 4: { ns_job* j = &s.j[rnd(NS_JOBS)]; for (int t = 0; t < 40 && j->state != 2; t++) j = &s.j[rnd(8)]; if (j->state != 2) break; from = j->from; int q = 0, k = -1; for (int a = 0; a < 8; a++) for (int c = 0; c < 4; c++) if (!memcmp(his[a][c].name, j->f.name, 16)) q = a, k = c; if (k < 0) break;     /* the right piece, most of the time */
            uint32_t pc = (j->f.size + 1023) / 1024, i = rnd(pc), len = j->f.size - i * 1024 < 1024 ? j->f.size - i * 1024 : 1024; if (i * 1024 + len > his[q][k].size) break; b[0] = 4; p16(b + 1, j->job); p16(b + 3, rnd(50) ? i : rnd(65536)); p32(b + 5, rnd(20) ? j->top + 1 : (uint32_t)R); p32(b + 9, rnd(20) ? (uint32_t)now - 30000 : (uint32_t)R); memcpy(b + 13, theirs[q][k] + i * 1024, len); n = 13 + len; if (!rnd(60)) n -= rnd(n); break; }
        case 5: case 6: { const ns_file* f = &mf[rnd(4)]; uint8_t* o = b; *o++ = 3; o = p16(o, rnd(6)); memcpy(o, f->name, 16); if (!rnd(30)) o[3] ^= 1; o += 16; o = p32(o, rnd(3) ? 0 : rnd(20)); o = p32(o, rnd(3) ? 0 : (uint32_t)R); o = p16(o, rnd(3) ? rnd(200) : rnd(65536)); uint32_t m = ((f->size + 1023) / 1024 + 7) / 8; if (!rnd(20)) m = rnd(140); *o++ = (uint8_t)m; for (uint32_t i = 0; i < m; i++) *o++ = (uint8_t)rnd(256); n = (uint32_t)(o - b); break; }
        case 7: { int k = (int)rnd(64); n = lastn[k]; if (n) memcpy(b, last[k], n); for (uint32_t i = rnd(4); i && n; i--) b[rnd(n < 40 ? n : 40)] = (uint8_t)rnd(256); break; }
        case 8: b[0] = 5; p16(b + 1, rnd(3) ? s.j[rnd(8)].job : rnd(65536)); b[3] = (uint8_t)(rnd(3)); b[4] = b[5] = 0; n = 6; break;
        case 9: switch (rnd(60)) { case 0: nr = 1 + (int)rnd(40); np_share_room(&s, now, room, nr, (uint16_t)(1 + rnd(5))); break; case 1: np_share_mine(&s, mf, (int)rnd(5)); break; case 2: np_share_quiet(&s, (int)rnd(2)); break; case 3: np_share_drop(&s, &his[p][rnd(4)]); break; case 4: case 5: { const int i = (int)rnd(4); np_share_forget(&s, mf[i].name); free(given[i]); given[i] = memcpy(malloc(mf[i].size), mine[i], mf[i].size); break; } default:; } break; }
        if (n && !rnd(12)) n = rnd(n + 1); else if (n && n < 1100 && !rnd(20)) { uint32_t e = 1 + rnd(90); for (uint32_t i = 0; i < e; i++) b[n + i] = (uint8_t)rnd(256); n += e; }          /* cut short, or something behind it */
        if (n) { uint8_t* x = malloc(n); memcpy(x, b, n); np_share_packet(&s, now, from, x, n); free(x); }          /* a copy of its exact length: a read past the end is seen */
        if (rnd(3) == 0 || now >= s.due) np_share_tick(&s, now);
        check();
    }
    printf("%ld packets and events, %.0f s: sent %ld (pieces %ld), offers heard %ld, files complete %ld, wrong content %ld\n", rounds, (double)(clock() - c0) / CLOCKS_PER_SEC, nout, ngave, nheard, ngot, nbad);
    return 0;
}
