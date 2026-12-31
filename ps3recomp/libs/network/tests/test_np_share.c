// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * np_share.c with players who play foul. The time is made up, every run is the same. From ps3recomp:
 *   clang-cl /nologo /O2 /std:c17 /D_CRT_SECURE_NO_WARNINGS /Fe:test_np_share.exe libs/network/tests/test_np_share.c
 */
#include "../np_share.c"
#include "../np_path.h"      /* NP_SIDE_LEAST, NP_DATA_MAX: what np_net_side lets out */
#include <stdarg.h>
#include <stdio.h>

enum { N = 4 };
typedef struct { uint64_t t; uint16_t from, to; uint32_t len; uint8_t b[NS_WIRE_MAX]; } mail_t;
static np_share S_[N + 1]; static mail_t box[4096]; static uint32_t first_, last_; static uint64_t now_, bytes[N + 1], pieces[N + 1]; static uint8_t file[N + 1][400000]; static ns_file F[N + 1]; static int failed, checks, got_[N + 1], bad_[N + 1];
static void (*foul)(const mail_t* m);                                                     /* what player 1 does with his mail instead */

static void check(int ok, const char* f, ...) { checks++; if (ok) return; failed++; va_list v; va_start(v, f); printf("  FAIL (%.1f s): ", (double)now_ / 1e6); vprintf(f, v); printf("\n"); va_end(v); }
static void name_of(void* u, const uint8_t* d, uint32_t size, uint8_t name[16]) { (void)u; uint64_t a = 0xCBF29CE484222325ull, b = size; for (uint32_t i = 0; i < size; i++) a = (a ^ d[i]) * 0x100000001B3ull, b = b * 31 + d[i]; memcpy(name, &a, 8); memcpy(name + 8, &b, 8); }
static void post(void* u, uint16_t to, const void* b, uint32_t len) { if (len < NP_SIDE_LEAST || len > NP_DATA_MAX) { static int said; if (!said++) check(0, "a packet of kind %d with %u bytes: np_net_side drops it", ((const uint8_t*)b)[0], len); return; } mail_t* m = &box[last_++ % 4096]; if (last_ - first_ > 4096) { printf("too much mail\n"); exit(3); } m->t = now_ + 20000; m->from = (uint16_t)(intptr_t)u; m->to = to; m->len = len; memcpy(m->b, b, len); bytes[m->from] += len; pieces[m->from] += m->b[0] == 4; }
static int way(void* u, uint16_t ip) { (void)u; (void)ip; return 1; }
static const uint8_t* have(void* u, const uint8_t name[16], uint32_t* size) { (void)u; for (int i = 1; i <= N; i++) if (!memcmp(F[i].name, name, 16)) { *size = F[i].size; return file[i]; } return NULL; }
static int offers[N + 1][N + 1]; static uint16_t offer1[N + 1][N + 1];      /* [who][from whom]: how many designs, the first one's car */
static void heard(void* u, uint16_t from, const ns_file* f, int n) { offers[(intptr_t)u][from] = n; offer1[(intptr_t)u][from] = n ? f[0].what : 0; for (int i = 0; i < n; i++) np_share_get(&S_[(intptr_t)u], from, &f[i], 0); }
static void got(void* u, uint16_t from, const ns_file* f, uint8_t* d) { (void)from; (void)f; got_[(intptr_t)u]++; free(d); }
static void bad(void* u, uint16_t from, const ns_file* f) { (void)from; (void)f; bad_[(intptr_t)u]++; }
static void world(void)
{
    uint16_t ip[N]; for (int i = 0; i < N; i++) ip[i] = (uint16_t)(i + 1);
    first_ = last_ = 0; now_ = 200 * SEC; foul = NULL; memset(bytes, 0, sizeof bytes); memset(pieces, 0, sizeof pieces); memset(got_, 0, sizeof got_); memset(bad_, 0, sizeof bad_);
    for (int i = 1; i <= N; i++) { np_share* s = &S_[i]; memset(s, 0, sizeof *s); s->user = (void*)(intptr_t)i; s->out = post; s->way = way; s->have = have; s->name = name_of; s->heard = heard; s->got = got; s->bad = bad; np_share_init(s, (uint16_t)i);
        F[i].what = (uint16_t)i; F[i].size = 300000 + (uint32_t)i; for (uint32_t k = 0; k < F[i].size; k++) file[i][k] = (uint8_t)(k * 7 + (k >> 9) + (uint32_t)i); name_of(NULL, file[i], F[i].size, F[i].name); np_share_room(s, now_, ip, N, 2); }
}
static void run(uint64_t us, void (*every)(void))
{
    const uint64_t end = now_ + us;
    for (; now_ < end; now_ += 1000) {
        for (; first_ != last_ && box[first_ % 4096].t <= now_; first_++) { const mail_t* m = &box[first_ % 4096]; if (foul && m->to == 1) foul(m); else np_share_packet(&S_[m->to], now_, m->from, m->b, m->len); }
        for (int i = foul ? 2 : 1; i <= N; i++) if (S_[i].due <= now_) np_share_tick(&S_[i], now_);
        if (every) every(); }
}

/* He asks for the same file for ever: everything is missing, and everything has come. */
static uint32_t top_, came_; static uint64_t ask_at;
static void takes(const mail_t* m) { if (m->b[0] == 4) { top_ = g32(m->b + 5); came_++; } if (m->b[0] == 5) top_ = came_ = 0; }
static void asks(void)
{
    if (now_ < ask_at) return; ask_at = now_ + 200000; uint8_t b[30 + 128] = { 3 }; const uint32_t n = ((F[2].size + NS_PIECE - 1) / NS_PIECE + 7) / 8;
    p16(b + 1, 7); memcpy(b + 3, F[2].name, 16); p32(b + 19, top_); p32(b + 23, came_); p16(b + 27, 0); b[29] = (uint8_t)n; memset(b + 30, 255, n); np_share_packet(&S_[2], now_, 1, b, 30 + n);
}
static void t_glutton(void)
{
    world(); foul = takes; np_share_mine(&S_[2], &F[2], 1); run(590 * SEC, asks);
    const double mb = (double)pieces[2] * NS_PIECE / (1 << 20); check(mb < 18, "%.0f MB of one file of 0.3 MB in ten minutes", mb); check(got_[3] == 1 && got_[4] == 1, "the others did not get it: %d %d", got_[3], got_[4]);
    const uint64_t was = pieces[2]; run(20 * SEC, asks); check(pieces[2] > was, "nothing any more after ten minutes"); printf("  one who never has enough: %.1f MB in ten minutes, then he may again; the others got theirs\n", mb);
}
/* He says that he has all the files, and sends a piece now and then: always the same one, or a new one. */
static uint16_t job_; static uint32_t no_; static int fresh; static uint64_t send_at; static uint8_t wants_[16];
static void drips(const mail_t* m) { if (m->b[0] == 1) { uint8_t a[6] = { 2, m->b[1] }; post((void*)1, m->from, a, 6); } if (m->b[0] == 3 && m->b[29] && m->from == 3) { if (job_ != g16(m->b + 1)) no_ = 0; job_ = (uint16_t)g16(m->b + 1); memcpy(wants_, m->b + 3, 16); } }
static void sends(void)
{
    if (now_ < send_at || !job_) return; send_at = now_ + 3 * SEC; int f = 0; for (int i = 1; i <= N; i++) if (!memcmp(F[i].name, wants_, 16)) f = i;
    if (!f) return; uint8_t b[13 + NS_PIECE] = { 4 }; const uint32_t k = fresh ? no_ % 200 : 0; p16(b + 1, job_); p16(b + 3, k); p32(b + 5, ++no_); p32(b + 9, (uint32_t)now_); memcpy(b + 13, file[f] + k * NS_PIECE, NS_PIECE); post((void*)1, 3, b, sizeof b);
}
static void t_dripper(void)
{
    for (fresh = 0; fresh < 2; fresh++) {
        world(); foul = drips; job_ = 0; no_ = 0; send_at = 0; np_share_mine(&S_[4], &F[4], 1); uint8_t b[4 + 22] = { 1, 5, 0, 1 }; p16(b + 4, F[4].what); p32(b + 6, F[4].size); memcpy(b + 10, F[4].name, 16); np_share_packet(&S_[3], now_, 1, b, sizeof b);      /* he is the first to offer it */
        const uint64_t t = now_; for (int i = 0; i < 600 && !got_[3]; i++) run(SEC, sends); check(got_[3] == 1 && now_ - t < 100 * SEC, "%s: the file is there after %.0f s: %d", fresh ? "new pieces" : "the same piece", (double)(now_ - t) / 1e6, got_[3]); printf("  one who gives a piece every 3 s (%s): another one gives the file, it is there after %.0f s\n", fresh ? "new ones" : "always the same", (double)(now_ - t) / 1e6); }
}
/* Everybody has one and wants those of the others. */
static void t_all(void)
{
    world(); for (int i = 1; i <= N; i++) np_share_mine(&S_[i], &F[i], 1); run(30 * SEC, NULL); for (int i = 1; i <= N; i++) check(got_[i] == N - 1 && !bad_[i], "%d has %d files, %d bad ones", i, got_[i], bad_[i]); printf("  four players, a file each: everybody has them all\n");
}
/* He puts a design on, takes it off, puts another one on, two, takes both off: everybody knows each time, also when nobody else has one, and he who comes later. */
static void t_off(void)
{
    world(); memset(offers, 0, sizeof offers); const ns_file two[2] = { F[1], F[2] };
    static const struct { int first, n; const char* says; } step[] = { { 0, 1, "on" }, { 0, 0, "off" }, { 1, 1, "another one" }, { 1, 0, "off again" }, { 0, 2, "two" }, { 0, 1, "one of the two" }, { 0, 0, "all off" } };
    for (int k = 0; k < 7; k++) { np_share_mine(&S_[1], two + step[k].first, step[k].n); run(3 * SEC, NULL);
        for (int i = 2; i <= N; i++) check(offers[i][1] == step[k].n && (!step[k].n || offer1[i][1] == two[step[k].first].what), "%s: player %d knows of %d", step[k].says, i, offers[i][1]);
        const uint64_t was = bytes[1]; if (!step[k].n) { run(5 * SEC, NULL); check(bytes[1] == was, "%s: he goes on saying it, %u bytes in 5 s", step[k].says, (unsigned)(bytes[1] - was)); } }
    /* somebody falls out of the room and comes back while he wears one; he takes it off meanwhile */
    np_share_mine(&S_[1], &F[1], 1); run(3 * SEC, NULL); check(offers[3][1] == 1, "before he goes: %d", offers[3][1]); np_share_mine(&S_[1], NULL, 0);
    uint16_t ip[N]; for (int i = 0; i < N; i++) ip[i] = (uint16_t)(i + 1); np_share_room(&S_[3], now_, NULL, 0, 0); np_share_init(&S_[3], 3); np_share_room(&S_[3], now_, ip, N, 2); run(3 * SEC, NULL); check(offers[3][1] == 0, "back again: %d", offers[3][1]);
    printf("  a design put on, changed, taken off: everybody hears of it\n");
}
int main(void) { t_all(); t_off(); t_glutton(); t_dripper(); printf("  %d checks, %d failed\n", checks, failed); return failed != 0; }
