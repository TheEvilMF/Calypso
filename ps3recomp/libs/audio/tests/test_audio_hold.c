// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * cellAudio's reader (libs/audio/audio_ring.h) against a title's audio driver that is late, on a simulated clock.
 *
 * The driver is Twisted Metal's, step by step: a periodic timer of 5333 us puts events into a queue of four; at each
 * event the driver looks at the read index and hands the blocks up to there to its mixer, once the mixer is done with
 * the round before (asked every ms); the mixer writes them into the ring one after the other. The device is a WASAPI
 * one: a queue of 60 ms, 10 ms taken at a time.
 *
 *   away      driver, timer or mixer without a processor for 20 to 150 ms: what is heard is the title's sound without a
 *             block lost, interrupted for no longer than the ring and the queue do not cover, and as far behind the
 *             title afterwards as before.
 *   gone      a driver that stops for good: the reader lets go after its limit, and the held block is not heard then.
 *   left out  a block the title passes over is not waited for.
 *   shallow   a writer that stays just ahead of the reader is never held, nor is one that has cleared the whole ring once.
 *   filler    no step in the sound at either end of a gap; nothing changed without one.
 *
 * "test_audio_hold table" prints what one such absence costs with this reader, with the one before it (waits up to 40 ms,
 * then takes what is there) and on the console (takes a block every 5.333 ms).
 */
#include "../audio_ring.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(cond, ...) do { if (!(cond)) { fprintf(stderr, "FAIL %s:%d: %s: ", __FILE__, __LINE__, #cond); \
    fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); return false; } } while (0)

enum { NBLOCK = 8, FRAMES = 256, QUEUE = 2880, PULL = 480, EVENTS = 4, STEP_US = 10 };
typedef enum { READER_HOLD, READER_WAIT, READER_CONSOLE } reader_kind;
typedef enum { AWAY_DRIVER, AWAY_TIMER, AWAY_MIXER, AWAY_ALL } away_who;

typedef struct {
    double silence;      /* ms without the title's sound, between its first and its last block */
    double longest;
    double before, after;/* ms from the driver to the speakers */
    int    lost;         /* blocks that were made and not heard */
    double let_go;       /* ms after the start of the absence; 0: never */
    int    heard_late;   /* blocks heard after the reader let go and before the title came back */
} result;

/* `who` gets no processor for `away` ms, 2 s into the sound (away < 0: it never comes back). */
static result play(reader_kind kind, away_who who, double away, double block_ms)
{
    result res = { 0 };
    int ring[NBLOCK] = { 0 };                     /* the block's number; 0: not written */
    static double made[4096];
    long long rd = 0; int number = 0, w = -1;
    int events = 0; double tick_at = 0;
    int waiting = 1, n = 0, slot[NBLOCK]; double submit_at = 0;
    int mix_n = 0, mix_i = 0, mix_slot[NBLOCK]; double mix_at = 0;
    unsigned in = 0, out = 0;                     /* frames into and out of the device's queue */
    static int fifo[1 << 16];                     /* what was queued, block by block */
    double nap_until = 0, wait_from = -1;
    audio_ring_state state = { 0 };
    int last = 0, prev_heard = 0, sounded = 0;
    double quiet = 0; int n_before = 0, n_after = 0;
    const double t0 = 2000, t1 = away < 0 ? 1e18 : t0 + away;

    for (long long us = 0; us < 6000000; us += STEP_US) {
        const double t = us / 1000.0;
        const bool gone = t >= t0 && t < t1;
        #define AWAY(x) (gone && (who == (x) || who == AWAY_ALL))
        if (t >= tick_at && !AWAY(AWAY_TIMER)) { if (events < EVENTS) events++; tick_at = tick_at + 5.333 > t ? tick_at + 5.333 : t + 5.333; }
        /* the mixer: a block every block_ms */
        if (mix_i < mix_n) {
            if (AWAY(AWAY_MIXER)) mix_at += STEP_US / 1000.0;
            else if (t >= mix_at) { ring[mix_slot[mix_i]] = ++number; mix_at += block_ms; mix_i++; }
        }
        if (!AWAY(AWAY_DRIVER)) {
            if (waiting && events) {
                events--;
                const int r = (int)(rd % NBLOCK);
                if (w < 0) w = (r + 7) % NBLOCK;
                n = (r - w + NBLOCK) % NBLOCK;
                for (int i = 0; i < n; i++) { slot[i] = w; w = (w + 1) % NBLOCK; }
                if (n) { waiting = 0; submit_at = t; }
            }
            if (!waiting && t >= submit_at) {
                if (mix_i < mix_n) submit_at = t + 1.0;
                else {
                    mix_n = n; mix_i = 0; memcpy(mix_slot, slot, sizeof slot); mix_at = t + 0.1 + block_ms; waiting = 1;
                    for (int i = 0; i < n; i++) if (number + 1 + i < 4096) made[number + 1 + i] = t;
                }
            }
        }
        /* the device */
        if (us % 10000 == 0 && us) {
            for (int k = 0; k < PULL; k += 32) {          /* heard in pieces of 2/3 ms */
                const int id = out < in ? fifo[(out / FRAMES) & 0xFFFF] : 0; const double at = t + k / 48.0;
                if (out < in) out += 32;
                if (id > 0) {
                    if (id != prev_heard) {
                        if (prev_heard && id != prev_heard + 1) res.lost += id - prev_heard - 1;
                        if (at > 1000 && at < t0) { res.before += at - made[id]; n_before++; }
                        if (at > 4000) { res.after += at - made[id]; n_after++; }
                        prev_heard = id;
                        if (res.let_go && away < 0) res.heard_late++;
                    }
                    if (sounded && away >= 0) { res.silence += quiet; if (quiet > res.longest) res.longest = quiet; }
                    sounded = 1; quiet = 0;
                } else quiet += 32 / 48.0;
            }
            if (nap_until > t && kind != READER_CONSOLE && in - out + FRAMES <= QUEUE && wait_from < 0) nap_until = t;   /* the device's event */
        }
        /* the reader */
        while (t >= nap_until) {
            const unsigned queued = in - out;
            const int at = (int)(rd % NBLOCK);
            int id;
            if (kind == READER_CONSOLE) {
                if (queued + FRAMES > QUEUE) { nap_until = t + 0.05; break; }
                id = ring[at]; ring[at] = 0; rd++;
                nap_until = nap_until + 5.3333;
            } else {
                if (queued + FRAMES > QUEUE) { nap_until = t + 10; break; }
                bool take = true, mute = false;
                audio_ring_view v = { 0, false };
                if (kind == READER_HOLD) {
                    while (v.ahead < NBLOCK && ring[(at + v.ahead) % NBLOCK]) v.ahead++;
                    for (uint32_t k = v.ahead + 1; k < NBLOCK; k++) v.left_out |= ring[(at + k) % NBLOCK] != 0;
                    const audio_ring_action a = audio_ring_decide(&state, v, (uint64_t)(us * 1000), 1000000000ull);
                    if (a == AUDIO_RING_HOLD) {
                        if (queued >= PULL + 96u) { wait_from = t; nap_until = t + 1.05; break; }
                        take = false;
                    }
                    if (a == AUDIO_RING_LET_GO) { mute = true; res.let_go = t - t0; }
                } else {
                    const bool late = last && !ring[at];
                    if (late && wait_from < 0) wait_from = t;
                    if (late && t - wait_from < 40 && queued / 48.0 >= 6) { nap_until = t + 1.05; break; }
                }
                wait_from = -1;
                if (take) { id = mute ? 0 : ring[at]; ring[at] = 0; rd++; last = id != 0; audio_ring_taken(&state, v.ahead, NBLOCK); } else id = 0;
            }
            fifo[(in / FRAMES) & 0xFFFF] = id; in += FRAMES;
            if (kind == READER_CONSOLE) break;
        }
        #undef AWAY
    }
    if (n_before) res.before /= n_before;
    if (n_after) res.after /= n_after;
    return res;
}

static bool test_away(void)
{
    static const double ms[] = { 5, 20, 45, 60, 80, 100, 150 };
    for (int who = AWAY_DRIVER; who <= AWAY_ALL; who++)
        for (unsigned k = 0; k < sizeof ms / sizeof *ms; k++)
            for (double block = 1.5; block < 5; block += 1.5) {
                const result r = play(READER_HOLD, (away_who)who, ms[k], block);
                const double covered = 5 * 5.333 + 40;       /* of the ring and the queue at their worst moment */
                CHECK(r.lost == 0, "who %d, away %.0f ms, %.1f ms a block: %d blocks lost", who, ms[k], block, r.lost);
                CHECK(r.silence <= fmax(0, ms[k] - covered) + 6, "who %d, away %.0f ms, %.1f ms a block: %.1f ms of silence", who, ms[k], block, r.silence);
                CHECK(fabs(r.after - r.before) < 3, "who %d, away %.0f ms, %.1f ms a block: %.1f ms behind, %.1f before", who, ms[k], block, r.after, r.before);
                CHECK(!r.let_go, "let go after %.0f ms", r.let_go);
            }
    return true;
}

static bool test_gone(void)
{
    const result r = play(READER_HOLD, AWAY_DRIVER, -1, 2);
    CHECK(r.let_go > 1000 && r.let_go < 1200, "after %.0f ms", r.let_go);
    CHECK(r.heard_late == 0, "%d blocks heard after that", r.heard_late);
    return true;
}

static bool test_ring(void)
{
    enum { B = FRAMES * 8 * 4 };
    static unsigned char ring[NBLOCK][B];
    audio_ring_clear(ring, sizeof ring);
    for (int i = 0; i < FRAMES * 8; i++) { float f; unsigned char s[4]; for (int k = 0; k < 4; k++) s[k] = ring[3][i * 4 + 3 - k]; memcpy(&f, s, 4); CHECK(f == 0.0f, "word %d", i); }
    audio_ring_view v = audio_ring_look(ring, B, NBLOCK, 6);
    CHECK(v.ahead == 0 && !v.left_out, "a consumed ring: %u ahead", v.ahead);
    memset(ring[6], 0, B); memset(ring[7], 0, B); memset(ring[0], 0, B);                 /* silence is something written */
    v = audio_ring_look(ring, B, NBLOCK, 6);
    CHECK(v.ahead == 3 && !v.left_out, "three silent blocks: %u ahead", v.ahead);
    memset(ring[1], 0, B - 128);                                                         /* its last line is on the way */
    CHECK(audio_ring_look(ring, B, NBLOCK, 6).ahead == 3, "a block without its last line");
    memset(ring[2], 0, B);
    v = audio_ring_look(ring, B, NBLOCK, 6);
    CHECK(v.ahead == 3 && v.left_out, "a block passed over");

    /* A film's mixer: the block that is read next, or it is not there yet. Every hundredth time it clears the ring. */
    audio_ring_state s = { 0 };
    for (int i = 0, clear = 0; i < 2000; i++) {
        if (i % 100 == 0) clear = NBLOCK;
        const audio_ring_view w = { clear ? (uint32_t)clear-- : (uint32_t)i % 2u, false };
        CHECK(audio_ring_decide(&s, w, (uint64_t)i * 1000000ull, 1000000000ull) == AUDIO_RING_TAKE, "shallow, step %d", i);
        audio_ring_taken(&s, w.ahead, NBLOCK);
    }
    /* A ring kept filled for a round: its last block stays, unless the title passed one over. */
    for (uint32_t i = 0; i < NBLOCK; i++) { CHECK(!s.deep, "deep after %u blocks", i); audio_ring_taken(&s, 8u - i % 3u, NBLOCK); }
    CHECK(audio_ring_decide(&s, (audio_ring_view){ 2, false }, 0, 1000) == AUDIO_RING_TAKE, "two blocks");
    CHECK(audio_ring_decide(&s, (audio_ring_view){ 1, false }, 1, 1000) == AUDIO_RING_HOLD, "the last block");
    CHECK(audio_ring_decide(&s, (audio_ring_view){ 1, true }, 2, 1000) == AUDIO_RING_TAKE, "the last before one passed over");
    CHECK(audio_ring_decide(&s, (audio_ring_view){ 1, false }, 3, 1000) == AUDIO_RING_HOLD, "the last block again");
    CHECK(audio_ring_decide(&s, (audio_ring_view){ 1, false }, 1003, 1000) == AUDIO_RING_LET_GO, "held for its limit");
    CHECK(audio_ring_decide(&s, (audio_ring_view){ 0, false }, 1004, 1000) == AUDIO_RING_TAKE, "let go");
    return true;
}

static bool test_filler(void)
{
    static audio_conceal c; float b[FRAMES * 2], was = 0; float step = 0;
    for (int n = 0, t = 0; n < 40; n++) {
        const bool fill = n >= 20 && n < 20 + 7;             /* 37 ms */
        if (fill) audio_conceal_fill(&c, b, FRAMES);
        else {
            float o[FRAMES * 2];
            for (int i = 0; i < FRAMES; i++, t++) o[i * 2] = o[i * 2 + 1] = (float)sin(t * 0.05);
            memcpy(b, o, sizeof b);
            audio_conceal_block(&c, b, FRAMES);
            CHECK(n == 27 || !memcmp(b, o, sizeof b), "block %d changed", n);
        }
        for (int i = 0; i < FRAMES; i++) { const float d = (float)fabs(b[i * 2] - was); if (d > step) step = d; was = b[i * 2]; }
    }
    CHECK(step < 0.08f, "a step of %.3f in a sine that moves 0.05 at most", step);
    return true;
}

static void table(void)
{
    static const char* const WHO[] = { "driver", "timer", "mixer", "all three" };
    static const double ms[] = { 5, 20, 45, 60, 80, 100, 120, 150 };
    printf("ms of silence for one absence          "); for (unsigned k = 0; k < 8; k++) printf("%7.0f", ms[k]); puts("  ms");
    for (double block = 2; block < 5; block += 2)
        for (int who = 0; who < 4; who++)
            for (int kind = READER_CONSOLE; kind >= READER_HOLD; kind--) {
                printf("%.0f ms a block, %-9s away, %-8s:", block, WHO[who], kind == READER_CONSOLE ? "console" : kind == READER_WAIT ? "before" : "now");
                double b = 0, a = 0;
                for (unsigned k = 0; k < 8; k++) { const result r = play((reader_kind)kind, (away_who)who, ms[k], block); printf("%7.0f", r.silence); b = r.before; a = fmax(a, r.after); }
                printf("   behind the title %.0f ms, afterwards at most %.0f\n", b, a);
            }
}

int main(int argc, char** argv)
{
    if (argc > 1 && !strcmp(argv[1], "table")) { table(); return 0; }
    if (!test_ring() || !test_filler() || !test_gone() || !test_away()) return 1;
    puts("audio hold: ring, filler, a driver that stops, 84 absences: passed");
    return 0;
}
