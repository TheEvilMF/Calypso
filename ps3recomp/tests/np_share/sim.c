// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* sim: rooms of players on simulated lines; the match's own packets and np_share beside each other. What does the match feel of the files? */
#include "../../libs/network/np_share.c"
#include "../../libs/network/np_path.h"      /* NP_SIDE_LEAST: what np_net_side lets out */
#include <stdio.h>
#include <math.h>
#define N 16
#ifndef SIZE
#define SIZE 600000            /* a design; +-30 % */
#endif
#ifndef TICK
#define TICK 0.064             /* the match sends every so many seconds: 60 fps 0.064, 120 fps 0.033, 165 fps 0.0242 */
#endif
#define HEADS_GAME 52          /* our head, ports, UDP, IP */
#define HEADS_SHARE 44
typedef struct { double t; int type, a, b, len, share; double sent; uint8_t* d; } ev;
static ev* heap; static int hn, hc;
static void push(ev e) { if (hn == hc) heap = realloc(heap, (size_t)(hc = hc ? hc * 2 : 4096) * sizeof *heap); int i = hn++; while (i && heap[(i - 1) / 2].t > e.t) { heap[i] = heap[(i - 1) / 2]; i = (i - 1) / 2; } heap[i] = e; }
static ev pop(void) { ev r = heap[0], e = heap[--hn]; int i = 0; for (;;) { int c = 2 * i + 1; if (c >= hn) break; if (c + 1 < hn && heap[c + 1].t < heap[c].t) c++; if (heap[c].t >= e.t) break; heap[i] = heap[c]; i = c; } heap[i] = e; return r; }
static uint64_t R; static double rnd(void) { R ^= R << 13; R ^= R >> 7; R ^= R << 17; return (double)(R >> 11) / 9007199254740992.0; }

typedef struct { const char* name; int n, match; double up[N], down[N], buf, loss, jitter, len; uint32_t file; int late, blocked, liar /* player 2 says he has the files of 1, 4, 5, 6 too and gives none; 2: with a false size */; double far /* s more on every way */, cut_at, cut_len, start_at, back /* player 2 was away, is back with another design and an empty memory; nobody has noticed */; double nobody /* everybody switches the others' files off then: nobody may go on sending */; } scene;
static scene S; static double now, upfree[N], downfree[N], lat[N][N], tick_at[N], off[N];
static np_share* sh; static uint8_t* file[N]; static ns_file fi[N]; static double done[N][N]; static int ndone, nbad, joined[N];
static int after; static float* ex[2]; static int nex, cex; static int* exwho; static long gsent, glost; static double sharebytes, wantbytes;

static void name16(void* u, const uint8_t* d, uint32_t n, uint8_t o[16]) { (void)u; uint64_t a = 1469598103934665603ull, b = 88172645463325252ull; for (uint32_t i = 0; i < n; i++) { a = (a ^ d[i]) * 1099511628211ull; b = (b + d[i]) * 6364136223846793005ull + 1; } memcpy(o, &a, 8); memcpy(o + 8, &b, 8); }
static void wire(int i, int j, int len, int share, const void* b) {
    double by = len + (share ? HEADS_SHARE : HEADS_GAME); if (!share) gsent++; else { sharebytes += by; if (((const uint8_t*)b)[0] == 3) wantbytes += by; if (((const uint8_t*)b)[0] == 4 && S.nobody > 0 && now > S.nobody) after++; }
    double q = upfree[i] > now ? upfree[i] - now : 0;
    int cut = S.cut_len > 0 && i == 1 && now >= S.cut_at && now < S.cut_at + S.cut_len;
    if (q > S.buf || rnd() < S.loss || cut) { if (!share) glost++; if (q > S.buf || cut) return; upfree[i] = now + q + by / S.up[i]; return; }
    upfree[i] = now + q + by / S.up[i];
    ev e = { upfree[i] + lat[i][j] - log(1 - rnd()) * S.jitter, 1, i, j, len, share, now, 0 }; if (share) { e.d = malloc((size_t)len); memcpy(e.d, b, (size_t)len); } push(e);
}
static uint64_t clk(int i) { return (uint64_t)((now * (1 + (i - 4) * 1e-5) + off[i]) * 1e6); }          /* everybody's clock starts elsewhere and runs a little wrong */
static int who[N];
static void s_out(void* u, uint16_t to, const void* b, uint32_t len) { if (len < NP_SIDE_LEAST || len > NP_DATA_MAX) { nbad++; return; } wire(*(int*)u, to - 1, (int)len, 1, b); }
static int s_way(void* u, uint16_t ip) { int i = *(int*)u, j = ip - 1; if (S.blocked && ((i == 2 && j == 3) || (i == 3 && j == 2))) return 2; return joined[i] && joined[j]; }
static uint8_t* cache[N][N];
static const uint8_t* s_have(void* u, const uint8_t n[16], uint32_t* size) { int i = *(int*)u; if (S.liar && i == 1 && memcmp(fi[1].name, n, 16)) return 0; for (int k = 0; k < S.n; k++) if (!memcmp(fi[k].name, n, 16) && (k == i || cache[i][k])) { *size = fi[k].size; return k == i ? file[k] : cache[i][k]; } return 0; }
static void s_heard(void* u, uint16_t from, const ns_file* f, int n) { int i = *(int*)u; if (S.nobody > 0 && now >= S.nobody) return;
    for (int q = 0; q < NS_JOBS; q++) { ns_job* j = &sh[i].j[q]; int in = 0; for (int k = 0; k < n; k++) in |= !memcmp(&j->f, &f[k], sizeof *f); if (j->state && j->owner == from && !in) { ns_file x = j->f; np_share_drop(&sh[i], &x); } }          /* he offers it no more */
    for (int k = 0; k < n; k++) { int has = 0; for (int q = 0; q < S.n; q++) has |= !memcmp(fi[q].name, f[k].name, 16) && (q == i || cache[i][q]); if (!has) np_share_get(&sh[i], from, &f[k], 0); } }
static void s_got(void* u, uint16_t from, const ns_file* f, uint8_t* d) { (void)from; int i = *(int*)u; for (int k = 0; k < S.n; k++) if (!memcmp(fi[k].name, f->name, 16)) { if (memcmp(d, file[k], f->size)) nbad++; if (cache[i][k]) { nbad++; free(d); return; } cache[i][k] = d; done[i][k] = now; ndone++; for (int q = 0; q < NS_JOBS; q++) if (sh[i].j[q].state && !memcmp(sh[i].j[q].f.name, fi[k].name, 16)) np_share_drop(&sh[i], &sh[i].j[q].f); return; } nbad++; free(d); }
static void s_bad(void* u, uint16_t from, const ns_file* f) { (void)u; (void)from; (void)f; nbad++; }
static void again(int i) { double t = (double)sh[i].due * 1e-6; double real = (t - off[i]) / (1 + (i - 4) * 1e-5); if (real < now + 0.0005) real = now + 0.0005; real += rnd() * 0.0012; if (tick_at[i] > now && tick_at[i] <= real) return; tick_at[i] = real; ev e = { real, 4, i, 0, 0, 0, 0, 0 }; push(e); }
static int cmpf(const void* a, const void* b) { float x = *(const float*)a, y = *(const float*)b; return x < y ? -1 : x > y; }

typedef struct { double p50, p99, p999, max, worst99, lossp, tmed, tmax; int done, bad; double share, want, res; } res;
static res run(int with, uint64_t seed) {
    R = seed * 0x9E3779B97F4A7C15ull | 1; now = 0; hn = 0; nex = 0; ndone = nbad = after = 0; gsent = glost = 0; sharebytes = wantbytes = 0;
    memset(upfree, 0, sizeof upfree); memset(downfree, 0, sizeof downfree); memset(done, 0, sizeof done); memset(tick_at, 0, sizeof tick_at);
    for (int i = 0; i < N; i++) { off[i] = 200 + rnd() * 8000; who[i] = i; joined[i] = !(S.late && i == S.n - 1); }
    for (int i = 0; i < N; i++) for (int j = i; j < N; j++) lat[i][j] = lat[j][i] = 0.008 + rnd() * 0.042 + S.far;
    sh = realloc(sh, N * sizeof *sh);
    uint16_t room[N]; for (int i = 0; i < S.n; i++) room[i] = (uint16_t)(i + 1);
    for (int i = 0; i < S.n; i++) { memset(&sh[i], 0, sizeof sh[i]); sh[i].user = &who[i]; sh[i].out = s_out; sh[i].way = s_way; sh[i].have = s_have; sh[i].name = name16; sh[i].heard = s_heard; sh[i].got = s_got; sh[i].bad = s_bad; np_share_init(&sh[i], (uint16_t)(i + 1)); np_share_quiet(&sh[i], S.match);
        uint32_t sz = (uint32_t)(S.file * (0.7 + 0.6 * rnd())); file[i] = realloc(file[i], sz); for (uint32_t k = 0; k < sz; k++) file[i][k] = (uint8_t)(R = R * 6364136223846793005ull + 1442695040888963407ull, R >> 56); fi[i].what = 910; fi[i].size = sz; name16(0, file[i], sz, fi[i].name);
        for (int k = 0; k < N; k++) { free(cache[i][k]); cache[i][k] = 0; }
        if (R == 0) R = 1;
        push((ev){ rnd() * TICK, 3, i, 0, 0, 0, 0, 0 }); }
    if (with) for (int i = 0; i < S.n; i++) push((ev){ 1 + rnd(), 5, i, 0, 0, 0, 0, 0 });
    if (S.late) push((ev){ 20, 6, S.n - 1, 0, 0, 0, 0, 0 });
    if (S.back > 0) push((ev){ S.back, 8, 1, 0, 0, 0, 0, 0 });
    if (S.start_at > 0) push((ev){ S.start_at, 7, 0, 0, 0, 0, 0, 0 });
    if (S.nobody > 0 && with) push((ev){ S.nobody, 9, 0, 0, 0, 0, 0, 0 });
    int want_n = S.n * (S.n - 1) - (S.liar ? S.n - 1 : 0);          /* the liar's own design is not in his list */
    while (hn) { ev e = pop(); now = e.t; if (now > S.len) { free(e.d); continue; }
        if (e.type == 3) { if (S.match || 1) for (int j = 0; j < S.n; j++) if (j != e.a && joined[e.a] && joined[j]) wire(e.a, j, S.match ? (e.a == 0 ? 400 + (int)(rnd() * 420) : 80 + (int)(rnd() * 140)) : 90, 0, 0); push((ev){ now + TICK, 3, e.a, 0, 0, 0, 0, 0 }); }
        else if (e.type == 1) { double by = e.len + (e.share ? HEADS_SHARE : HEADS_GAME), q = downfree[e.b] > now ? downfree[e.b] - now : 0; if (q > S.buf) { if (!e.share) glost++; free(e.d); continue; } downfree[e.b] = now + q + by / S.down[e.b]; e.t = downfree[e.b]; e.type = 2; push(e); }
        else if (e.type == 2) { if (e.share) { np_share_packet(&sh[e.b], clk(e.b), (uint16_t)(e.a + 1), e.d, (uint32_t)e.len); free(e.d); again(e.b); }
            else if (now > 1) { if (nex == cex) { cex = cex ? cex * 2 : 1 << 16; ex[0] = realloc(ex[0], (size_t)cex * 4); exwho = realloc(exwho, (size_t)cex * 4); } exwho[nex] = e.a * N + e.b; ex[0][nex++] = (float)((now - e.sent - lat[e.a][e.b]) * 1000); } }
        else if (e.type == 4) { if (tick_at[e.a] == e.t) { tick_at[e.a] = 0; np_share_tick(&sh[e.a], clk(e.a)); again(e.a); } }
        else if (e.type == 5) { np_share_room(&sh[e.a], clk(e.a), room, S.n, 1); ns_file m[4] = { fi[e.a] }; int nm = 1; if (S.liar && e.a == 1) { m[0] = fi[0]; m[1] = fi[3]; m[2] = fi[4]; m[3] = fi[5]; nm = 4; if (S.liar == 2) for (int k = 0; k < 4; k++) m[k].size -= 5000; } np_share_mine(&sh[e.a], m, nm); again(e.a); }
        else if (e.type == 6) joined[e.a] = 1;
        else if (e.type == 9) for (int i = 0; i < S.n; i++) { for (int q = 0; q < NS_JOBS; q++) if (sh[i].j[q].state) { const ns_file x = sh[i].j[q].f; np_share_drop(&sh[i], &x); } again(i); }
        else if (e.type == 8) { ns_file was = fi[1]; for (uint32_t k = 0; k < fi[1].size; k++) file[1][k] ^= 0x5A;
            for (int i = 0; i < S.n; i++) { if (cache[i][1]) { np_share_forget(&sh[i], was.name); free(cache[i][1]); cache[i][1] = 0; done[i][1] = 0; ndone--; } if (cache[1][i]) { free(cache[1][i]); cache[1][i] = 0; done[1][i] = 0; ndone--; } }
            np_share_init(&sh[1], 2); np_share_quiet(&sh[1], S.match); name16(0, file[1], fi[1].size, fi[1].name); np_share_room(&sh[1], clk(1), room, S.n, 1); np_share_mine(&sh[1], &fi[1], 1); again(1); }
        else if (e.type == 7) for (int i = 0; i < S.n; i++) { np_share_quiet(&sh[i], 1); again(i); } }
    res r = { 0 }; r.done = ndone; r.bad = nbad;
    /* the worst pair's 99 % */
    float* one = malloc((size_t)nex * 4 + 4); for (int w = 0; w < N * N; w++) { int m = 0; for (int i = 0; i < nex; i++) if (exwho[i] == w) one[m++] = ex[0][i]; if (m < 50) continue; qsort(one, (size_t)m, 4, cmpf); double v = one[(int)(m * 0.99)]; if (v > r.worst99) r.worst99 = v; } free(one);
    qsort(ex[0], (size_t)nex, 4, cmpf); r.p50 = ex[0][nex / 2]; r.p99 = ex[0][(int)(nex * 0.99)]; r.p999 = ex[0][(int)(nex * 0.999)]; r.max = ex[0][nex - 1]; r.lossp = 100.0 * glost / gsent;
    float d[N * N]; int m = 0; for (int i = 0; i < S.n; i++) for (int k = 0; k < S.n; k++) if (done[i][k] > 0) d[m++] = (float)(done[i][k] - 1.5); if (m) { qsort(d, (size_t)m, 4, cmpf); r.tmed = d[m / 2]; r.tmax = d[m - 1]; }
    double sent = 0, re = 0; for (int i = 0; i < S.n; i++) sent += sh[i].sent, re += sh[i].resent; r.share = sharebytes / 1e6; r.want = 100 * wantbytes / (sharebytes + 1); r.res = 100 * re / (sent + 1);
    if (S.nobody > 0) { if (after > S.n * (double)lim[S.match].all * 0.06 / NS_PIECE) r.bad += 1000; }          /* the word is on its way for 60 ms at most, until then everybody may send as fast as he may */
    else if (ndone != want_n && with) r.bad += 1000;
    return r;
}
#define M(x) ((x) * 125000.0)          /* Mbit/s */
static scene mk(const char* name, int n, int match, double up, double down, double len) { scene s; memset(&s, 0, sizeof s); s.name = name; s.n = n; s.match = match; for (int i = 0; i < N; i++) s.up[i] = M(up), s.down[i] = M(down); s.buf = 0.25; s.jitter = 0.0005; s.len = len; s.file = SIZE; return s; }
/* sim [hard] [part of a name]: hard = the hard rooms at 12 different times, the worst of them. Ends with 1 if a file is missing or damaged anywhere */
int main(int argc, char** argv) {
    scene L[30]; int n = 0, wrong = 0; const char* only = argc > 2 ? argv[2] : "";
    L[n++] = mk("8 in the lobby, 20/100 Mbit", 8, 0, 20, 100, 60);
    L[n] = mk("8 in the lobby, one with 1 Mbit up", 8, 0, 20, 100, 120); L[n++].up[3] = M(1);
    L[n++] = mk("16 in the lobby, 10/50", 16, 0, 10, 50, 120);
    L[n++] = mk("8 in a match, 20/100", 8, 1, 20, 100, 120);
    L[n] = mk("8 in a match, host 3 Mbit up", 8, 1, 20, 100, 180); L[n++].up[0] = M(3);
    L[n] = mk("8 in a match, host 1.5 Mbit up", 8, 1, 20, 100, 240); L[n++].up[0] = M(1.5);
    L[n] = mk("8 in a match, one player 1 Mbit up", 8, 1, 20, 100, 240); L[n++].up[3] = M(1);
    L[n] = mk("8 in a match, one player 0.6 up, 1 s buffer", 8, 1, 20, 100, 420); L[n].buf = 1; L[n++].up[3] = M(0.6);
    L[n] = mk("8 in a match, one player 4 Mbit down", 8, 1, 20, 100, 240); L[n++].down[5] = M(4);
    L[n] = mk("8 in a match, one 1 Mbit up, 25 ms buffer", 8, 1, 20, 100, 300); L[n].buf = 0.025; L[n++].up[3] = M(1);
    L[n] = mk("8 in a match, host 2 Mbit up, 25 ms buffer", 8, 1, 20, 100, 300); L[n].buf = 0.025; L[n++].up[0] = M(2);
    L[n] = mk("8 in a match, 2 % loss, 5 ms jitter", 8, 1, 20, 100, 180); L[n].loss = 0.02; L[n++].jitter = 0.005;
    L[n] = mk("8 in a match, 150 ms there and back, 3 % loss", 8, 1, 20, 100, 240); L[n].far = 0.046; L[n].loss = 0.03; L[n++].jitter = 0.004;
    L[n] = mk("8 in a match, all on WLAN: 10 ms jitter, 1 %", 8, 1, 20, 100, 240); L[n].loss = 0.01; L[n++].jitter = 0.010;
    L[n] = mk("8 in a match, bad WLAN: 25 ms jitter, 3 %", 8, 1, 10, 50, 300); L[n].loss = 0.03; L[n++].jitter = 0.025;
    L[n++] = mk("16 in a match, 20/100", 16, 1, 20, 100, 240);
    L[n] = mk("16 in a match, mixed 2-30 Mbit up", 16, 1, 20, 60, 300); for (int i = 0; i < N; i++) L[n].up[i] = M(i ? 2 + (i * 7 % 15) * 2.0 : 12); n++;
    L[n] = mk("8 in a match, one joins 18 s later", 8, 1, 20, 100, 120); L[n++].late = 1;
    L[n] = mk("8 in a match, 3 and 4 only through the host", 8, 1, 20, 100, 180); L[n++].blocked = 1;
    L[n] = mk("8 in a match, player 2's line dead for 8 s", 8, 1, 20, 100, 180); L[n].cut_at = 8; L[n++].cut_len = 8;
    L[n] = mk("16, the match begins after 5 s in the lobby", 16, 0, 10, 50, 200); L[n++].start_at = 6.5;
    L[n] = mk("8 in the lobby, 2 is back with another one", 8, 0, 20, 100, 60); L[n++].back = 6;
    L[n] = mk("8 in a match, 2 is back with another one", 8, 1, 20, 100, 120); L[n++].back = 25;
    L[n] = mk("8 in the lobby, 2 says he has others' files", 8, 0, 20, 100, 90); L[n++].liar = 1;
    L[n] = mk("the same, with false sizes", 8, 0, 20, 100, 90); L[n++].liar = 2;
    L[n] = mk("8 in a match, 2 says he has others' files", 8, 1, 20, 100, 180); L[n++].liar = 1;
    L[n] = mk("8 in the lobby, all switch to NOBODY", 8, 0, 20, 100, 20); L[n++].nobody = 3;
    L[n] = mk("8 in a match, all switch to NOBODY", 8, 1, 20, 100, 40); L[n++].nobody = 12;
    if (argc > 1 && !strcmp(argv[1], "hard")) {
                for (int i = 0; i < n; i++) { S = L[i]; if (!S.match || S.late || S.blocked || S.liar || S.back > 0 || S.nobody > 0 || S.cut_len > 0 || !strstr(S.name, only)) continue; double w0 = 0, w1 = 0, q0 = 0, q1 = 0, tm = 0, l0 = 0, l1 = 0; int all = 1, bad = 0;
            for (int k = 1; k <= 12; k++) { res a = run(0, (uint64_t)k * 131), b = run(1, (uint64_t)k * 131); if (a.worst99 > w0) w0 = a.worst99; if (b.worst99 > w1) w1 = b.worst99; if (a.p999 > q0) q0 = a.p999; if (b.p999 > q1) q1 = b.p999; if (b.tmax > tm) tm = b.tmax; if (a.lossp > l0) l0 = a.lossp; if (b.lossp > l1) l1 = b.lossp; all &= b.done == S.n * (S.n - 1); bad += b.bad % 1000; } wrong |= !all || bad;
            printf("%-46s| %s%s | all after %5.1f s | 99.9 %%: %5.1f -> %5.1f ms | worst pair 99 %%: %5.1f -> %6.1f ms | lost %.2f -> %.2f %%\n", S.name, all ? "all arrived" : "NOT ALL", bad ? " BAD" : "", tm, q0, q1, w0, w1, l0, l1); fflush(stdout); }
        return wrong; }
    printf("%-46s| %-9s| %-20s| %-46s| %-13s| %s\n", "", "files", "s until shown", "ms the match packets wait more than at best", "lost %", "");
    printf("%-46s| %-9s| %-20s| %-46s| %-13s| %s\n", "room", "arrived", "half / all", "50 / 99 / 99.9 % / worst pair 99 %: without -> with", "w/o -> with", "MB sent in all, WANT %, again %");
    for (int i = 0; i < n; i++) { S = L[i]; if (!strstr(S.name, only)) continue; res a = run(0, 77), b = run(1, 77); char t1[80], t2[80], t3[40];
        sprintf(t1, "%5.1f / %5.1f", b.tmed, b.tmax); sprintf(t2, "%.1f %.1f %.1f %.1f -> %.1f %.1f %.1f %.1f", a.p50, a.p99, a.p999, a.worst99, b.p50, b.p99, b.p999, b.worst99); sprintf(t3, "%.2f -> %.2f", a.lossp, b.lossp);
        printf("%-46s| %3d/%-3d%s | %-20s| %-52s| %-13s| %.1f, %.1f, %.1f", S.name, b.done, S.n * (S.n - 1) - (S.liar ? S.n - 1 : 0), b.bad % 1000 ? "!" : " ", t1, t2, t3, b.share, b.want, b.res); if (S.nobody > 0) printf(", %d pieces sent after it%s", after, b.bad ? " TOO MANY" : ""); puts(""); fflush(stdout); wrong |= b.bad != 0; }          /* bad: damaged, or not all there */
    return wrong;
}
