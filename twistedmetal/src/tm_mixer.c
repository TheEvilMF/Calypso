// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* tm_mixer.c: the title's sound mixer on several threads (12-23).
 *
 * The mixer is a list of jobs for a SPURS job manager (policy module B3523C4B17650EF8): two blocks of 5.33 ms in each list, and in each block
 *   one job of effects | the voices, up to four in a job | effects, the buses, the end mix.
 * One SPU did all of it on the console and one thread did it here, and with all weapons at once that thread needed 5.6 to 9.2 ms for a block. The
 * voices are two thirds to three quarters of the work.
 *
 * So the voices' jobs of a block go to up to four threads, whoever is free takes the next one; the thread that always ran the mixer does its share of
 * them, and everything else, in the old order. The jobs themselves are the title's own code, run by the title's own job manager, one at a time, from a
 * list with one entry (run).
 *
 * Whoever does it: what a job writes goes into a log of its own (Log), not into the title's memory, and the buses a voices' job adds to (one main bus,
 * three sends) are sums of its own, empty at first. Only the first thread puts logs into the title's memory, in the order of the list (take). So
 *   - the same samples come out whoever did which job at what time. (Against the old way they differ by the rounding of a sum in another order: -120 dB.)
 *   - a job that read something which a job before it in the list has written meanwhile is seen (clash) and done again in its turn. None did so far.
 *   - nobody waits for a helper that Windows keeps off its processor: when a job takes three times as long as that helper's jobs do, the first thread does
 *     it itself. What the helper still does goes nowhere, and its job ends at its next transfer.
 *   - a job that dies (an assertion, a refused transfer, the manager itself running into data) takes nothing with it: its log is thrown away, its thread
 *     gets a fresh local store and job manager, and the job is done again. That goes for the effects as well. (A dropped job never gives its DMA tags back; after five of them the
 *     manager found none left and ran wild over its local store, and the sound was gone for the rest of the run: map 7, 12-22 and 12-23.)
 * Every list begins with fresh local stores anyway: whatever is broken in one lasts for 10 ms. A job that never ends is stopped (watch). And a job whose
 * sums are far louder than voices can be has worked with a broken program or broken numbers (loudest): it is done again as if it had died, and never gets
 * into a bus, because from there it would go round in the effects for the rest of the match.
 * The next block's voices begin as soon as the last block's are in memory, while the first thread is still at that block's effects.
 * The bench: our notes.
 *
 * TM_MIX_THREADS=<1..4>: threads in all; 1 = the old way; not set: by the number of processors (tm_mixer_start). =ab: the old way in TM_AB's setting 0.
 * TM_MIX_AHEAD=0: a block's voices wait until the last block is through.
 * TM_MIX_CHECK=<n>: a test: in every n-th list each voices' job is done a second time in its turn, on the first thread alone, and both logs are compared.
 * [mixer] lines: how long the mix of a block took, for every minute of sound and at the end of each match, and what was not as usual in it. */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <immintrin.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "spu_context.h"
#include "spu_coherency.h"
#include "spu_ea_map.h"
#include "tm_addr.h"
#pragma comment(lib, "synchronization.lib")

extern uint8_t* vm_base;
extern SPU_THREAD_LOCAL volatile unsigned g_spurs_pm_polls;
extern void (*g_spurs_pm_thread_hook)(void);
void audio_chain_join(void* thread);
int tm_ab_phase(void);
typedef void (*pm_entry)(spu_context*);
#ifndef MIX_WRITES
#define MIX_WRITES(ea, size)                         /* the bench looks at what is about to be written */
#endif

#define VOICE_CODE  (0x00E8F580u + TM_SPU_SHIFT)     /* the program with the voices' jobs (spu_0008_at_00E7F500) and its two entries for them */
#define VOICE_IN    0x0001D010u
#define STREAM_IN   0x0001D2A0u
#define OWN_EA      0xBFFE0000u                      /* guest memory of our own, at the end of the mapper's range: a list header and a list for each thread */
#define OWN_ROOM    0x00010000u
enum { LANES = 4, JOBS = 1024 /* 120 in the fullest battle; the title's list has room for 2560: what is behind these the title's own manager does */, BLOCKS = 16, BUSES = 24, BUS_ROOM = 0x2000 };
enum { ROOM = 4 << 20, GETS = 192, PUTS = 96, NOLOG = ROOM / 128 };      /* the logs of a thread's jobs in one block: 24 KB each */

typedef struct { uint32_t ea, room; } Bus;
typedef struct { int first, n, nbus; Bus bus[BUSES]; } Block;            /* the voices of one block */
typedef struct { uint32_t ea, size; } Span;
typedef struct { uint32_t ea, size, at; } Put;
/* What a job of the voices did. bad: why it is of no use. since: how much the first thread had written when the job began (wrote). */
typedef struct { const char* bad; int nget, nput, since; float loud; uint32_t sum[BUSES], from[BUSES], end[BUSES]; Span get[GETS]; Put put[PUTS]; } Log;
typedef struct { pm_entry fn; int image; const uint8_t* pm; uint32_t size, wid, ea, spu; uint64_t data; } Pm;
typedef struct {
    spu_ea_map map; int id; uint32_t hdr, list, code_ea, code_size; int code_in;      /* code_in: the program of the next job is still in this thread's local store */
    Log* log; uint8_t* room; uint32_t used; Block blk; Pm pm;                          /* log: of the job it is at; none: the job writes straight into guest memory (the first thread only, a job too big for a log) */
    volatile double since;                                                             /* when the job it is at began; 0: none */
    int at; uint64_t mine; volatile double usual; volatile LONG seq;                   /* a helper: its job, how that looks in s_state while it is still his, how long his jobs take, the list he is woken for */
    volatile DWORD tid; volatile LONG stopped;                                         /* its thread; what the watchman says about the job it is at: 1: it never ends, 2: it takes too long */
} Lane;

/* A job of the list as everybody sees it: the number of the list | where its log is (in 128 bytes) | whose | what. One store changes all of it, and a word of
 * an older list never fits: whoever comes late takes nothing and brings nothing. */
enum { FREE = 1, WORK = 2, DONE = 3, TAKEN = 4 };
#define STATE(gen, what, lane, at) ((uint64_t)(gen) << 32 | (uint32_t)(at) << 8 | (uint32_t)(lane) << 4 | (uint32_t)(what))
#define LAST 0x10000u                                /* s_go: number of the list | LAST: no more blocks after these | how many blocks may be begun */

static Pm s_pm; static Lane s_lane[LANES]; static uint64_t s_job[JOBS]; static Block s_blk[BLOCKS]; static uint8_t s_head[128]; static int s_nblk, s_njob;
static volatile uint64_t s_state[JOBS], s_go; static uint32_t s_gen; static int s_want, s_threads, s_mode, s_ahead = 1, s_started, s_check; static volatile LONG s_report, s_short;      /* s_short: for so many lists more there is little patience with a job that does not end */
enum { SECOND = 94 };                                /* lists */
static const char s_died[] = "it died", s_hung[] = "it never ended", s_loud[] = "it is louder than voices can be";
/* what was not as usual since the last minute line; the first thread counts */
static struct { int lists, old, held, endless, died, lost, clash, odd, redone, loud, straight; float loudest; double old_ms, held_ms; long long twice, twice_words, twice_state, twice_other, twice_bus; } s_c;

static inline uint32_t rd32(uint32_t ea) { return _byteswap_ulong(*(const uint32_t*)(vm_base + ea)); }
static inline uint16_t rd16(const uint8_t* p) { return (uint16_t)(p[0] << 8 | p[1]); }
static double now_ms(void) { static double k; LARGE_INTEGER t; if (k == 0) { LARGE_INTEGER f; QueryPerformanceFrequency(&f); k = 1e3 / (double)f.QuadPart; } QueryPerformanceCounter(&t); return (double)t.QuadPart * k; }
static int swap64(volatile uint64_t* at, uint64_t to, uint64_t from) { return (uint64_t)InterlockedCompareExchange64((volatile LONG64*)at, (LONG64)to, (LONG64)from) == from; }

/* ---- what the first thread has written since the voices of this block could begin: a job that has read any of it must be done again ---- */
enum { WBITS = 1 << 17, WROTE = 4096 };
static struct { uint64_t bit[WBITS / 64]; Span at[WROTE]; int n; } s_w;
static void wrote(uint32_t ea, uint32_t size)
{
    if (!size) return;
    if (s_w.n < WROTE) s_w.at[s_w.n] = (Span){ ea, size };
    s_w.n++;
    for (uint32_t a = ea >> 7, z = (ea + size - 1) >> 7; a <= z; a++) s_w.bit[(a & (WBITS - 1)) >> 6] |= 1ull << (a & 63);
}
static int clash(const Log* g)
{
    const int n = s_w.n < WROTE ? s_w.n : WROTE;
    for (int i = 0; i < g->nget; i++) {
        const Span r = g->get[i]; uint64_t hit = 0;
        for (uint32_t a = r.ea >> 7, z = (r.ea + r.size - 1) >> 7; a <= z; a++) hit |= s_w.bit[(a & (WBITS - 1)) >> 6] >> (a & 63) & 1;
        if (!hit) continue;
        if (s_w.n > WROTE) return 1;
        for (int k = g->since; k < n; k++) if (s_w.at[k].ea < r.ea + r.size && r.ea < s_w.at[k].ea + s_w.at[k].size) return 1;
    }
    return 0;
}

/* ---- the DMA of a thread's jobs ---- */
static uint8_t* log_room(Lane* l, Log* g, uint32_t size, uint32_t* at)
{
    const uint32_t from = (l->used + 63) & ~63u; if (from + size > ROOM) { g->bad = "more than its log can hold"; return NULL; }
    *at = from; l->used = from + size; return l->room + from;
}
static int lane_dma(spu_ea_map* m, uint8_t* ls, uint32_t lsa, uint32_t ea, uint32_t size, int put)
{
    Lane* l = (Lane*)m; Log* g = l->log;
    if (ea - OWN_EA < OWN_ROOM) return 0;                                                                         /* the manager's own header and list */
    if (l->id && s_state[l->at] != l->mine) spu_landing_leave();                                                  /* the first thread has done this job: it ends here */
    if (l->code_in && !put && ea - l->code_ea < l->code_size && lsa - 0x4000u == ea - l->code_ea) return 1;      /* the manager loads the program for every list anew */
    if (!g) { if (put) wrote(ea, size); return 0; }
    if (!size || size > 0x4000u || (size >= 16 && (size & 15)) || ((lsa ^ ea) & 15) || (put && ea < 0x10000u)) return 0;      /* no transfer the MFC does: refused there as always, and with it the job */
    for (int i = 0; i < l->blk.nbus; i++) {
        const uint32_t bus = l->blk.bus[i].ea, room = l->blk.bus[i].room, d = ea - bus;
        if (d >= room) { if (ea < bus && ea + size > bus) { g->bad = "a transfer across a bus"; return put; } continue; }
        if (d + size > room) { g->bad = "a transfer past a bus"; return put; }
        const uint32_t end = g->end[i];
        if (!put) { const uint32_t have = d >= end ? 0 : end - d < size ? end - d : size; if (have) memcpy(ls + lsa, l->room + g->sum[i] + d, have); memset(ls + lsa + have, 0, size - have); return 1; }
        if (!end) { if (!log_room(l, g, room, &g->sum[i])) return 1; g->from[i] = d; memset(l->room + g->sum[i], 0, d); }
        uint8_t* p = l->room + g->sum[i]; if (end && end < d) memset(p + end, 0, d - end);
        memcpy(p + d, ls + lsa, size); if (end < d + size) g->end[i] = d + size; if (d < g->from[i]) g->from[i] = d;
        return 1;
    }
    if (put) {
        if (g->nput == PUTS) { g->bad = "more than its log can hold"; return 1; }
        Put* p = &g->put[g->nput]; uint8_t* to = log_room(l, g, size, &p->at); if (!to) return 1;
        p->ea = ea; p->size = size; g->nput++; memcpy(to, ls + lsa, size); return 1;
    }
    for (int i = g->nput - 1; i >= 0; i--) {      /* what it reads back of its own (one job of the effects does that): the last word on it is in the log */
        const Put* p = &g->put[i]; const uint32_t d = ea - p->ea; if (p->ea >= ea + size || ea >= p->ea + p->size) continue;
        if (d < p->size && d + size <= p->size) { memcpy(ls + lsa, l->room + p->at + d, size); return 1; }
        g->bad = "it reads back a part of what it has written"; return 0;
    }
    if (g->nget == GETS) g->bad = "more than its log can hold"; else g->get[g->nget++] = (Span){ ea, size };
    return 0;
}

/* ---- one job, by the title's job manager ---- */
static void renew(Lane* l) { spurs_policy_renew(l->hdr, l->pm.wid, l->pm.spu); l->code_ea = 0; }                       /* after a job that died */
static void wash(Lane* l) { spurs_policy_wash(l->hdr, l->pm.wid, l->pm.spu, 0x4000); l->code_ea = 0; }              /* before each list; the programs of the jobs (LS 0x4000 on) are loaded anew */
static int run(Lane* l, uint64_t entry)      /* 1: it went through to its end */
{
    uint8_t* h = vm_base + l->hdr; const uint32_t d = (uint32_t)_byteswap_uint64(entry), code = rd32(d + 12u), size = (rd32(d + 8u) >> 24) * 0x400u;
    l->code_in = l->code_ea == code && l->code_size == size; l->code_ea = code; l->code_size = size;
    for (int k = 0; k < 2; k++) { memset(h + 0x40 + 16 * k, 0, 4); memset(h + 0x44 + 16 * k, 0xFF, 12); }
    *(uint64_t*)(vm_base + l->list) = entry;
    const unsigned landed = g_spu_landed; g_spu_ea_map = &l->map; g_spurs_policy_key = l->hdr; l->stopped = 0; if (!l->id) { l->tid = GetCurrentThreadId(); l->since = now_ms(); }
    const int r = spu_run_policy_module(l->pm.fn, l->pm.image, l->pm.pm, l->pm.size, l->hdr, l->pm.wid, l->pm.ea, l->pm.spu);
    g_spu_ea_map = NULL; g_spurs_policy_key = 0; if (!l->id) l->since = 0;
    const uint8_t* row = h + 0x40 + 16 * (h[11] & 1);
    if (!r && landed == g_spu_landed && rd16(row) == 1 && rd16(row + 4) == 0xFFFF) return 1;
    renew(l); return 0;
}
static const __m256i s_rev = { 0x0405060700010203ll, 0x0C0D0E0F08090A0Bll, 0x0405060700010203ll, 0x0C0D0E0F08090A0Bll };      /* big-endian words */
static const float TOO_LOUD = 256;      /* 48 dB over full scale; the loudest job of a match has less than 1 */
static float loudest(Lane* l, Log* g)      /* of its sums; what is no number at all counts as very loud (SPU numbers go beyond the PC's: those look like that here) */
{
    __m256i top = _mm256_setzero_si256(); const __m256i sign = _mm256_set1_epi32(0x7FFFFFFF);
    for (int i = 0; i < l->blk.nbus; i++) if (g->end[i]) {
        uint8_t* p = l->room + g->sum[i]; memset(p + g->end[i], 0, (0u - g->end[i]) & 31u);
        for (uint32_t o = g->from[i] & ~31u; o < g->end[i]; o += 32) top = _mm256_max_epi32(top, _mm256_and_si256(_mm256_shuffle_epi8(_mm256_load_si256((const __m256i*)(p + o)), s_rev), sign));
    }
    uint32_t v[8], m = 0; _mm256_storeu_si256((__m256i*)v, top); for (int i = 0; i < 8; i++) if (v[i] > m) m = v[i];
    if (m >= 0x7F800000u) return 3e38f; float f; memcpy(&f, &m, 4); return f;
}
static Log* work(Lane* l, uint64_t entry, int since)      /* a job of the voices into a log; NULL: no room for one */
{
    const uint32_t at = (l->used + 127) & ~127u; if (at + sizeof(Log) > ROOM) return NULL;
    Log* g = (Log*)(l->room + at); l->used = at + sizeof(Log); g->bad = NULL; g->nget = g->nput = 0; g->since = since; memset(g->end, 0, sizeof g->end);
    l->log = g; const int ok = run(l, entry); l->log = NULL; g->loud = ok ? loudest(l, g) : 0;
    if (!ok) g->bad = l->stopped == 1 ? s_hung : s_died; else if (g->loud > TOO_LOUD) { g->bad = s_loud; renew(l); }
    return g;
}
static uint32_t log_at(const Lane* l, const Log* g) { return g ? (uint32_t)((const uint8_t*)g - l->room) / 128u : NOLOG; }

/* ---- the first thread puts a job's log into guest memory ---- */
static void add_bus(uint8_t* to, const uint8_t* p, uint32_t from, uint32_t end)      /* both begin at a line of 64 or 128 bytes */
{
    for (uint32_t o = from & ~31u; o < end; o += 32) {
        const __m256 x = _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_load_si256((const __m256i*)(to + o)), s_rev)), y = _mm256_castsi256_ps(_mm256_shuffle_epi8(_mm256_load_si256((const __m256i*)(p + o)), s_rev));
        _mm256_store_si256((__m256i*)(to + o), _mm256_shuffle_epi8(_mm256_castps_si256(_mm256_add_ps(x, y)), s_rev));
    }
}
static void take(const Lane* l, const Log* g, const Block* b)
{
    for (int i = 0; i < g->nput; i++) { const Put* p = &g->put[i]; MIX_WRITES(p->ea, p->size); wrote(p->ea, p->size); spu_host_put(l->room + p->at, p->ea, p->size); }
    const unsigned csr = _mm_getcsr(); _mm_setcsr(csr | 0x8040);
    for (int i = 0; i < b->nbus; i++) if (g->end[i]) { MIX_WRITES(b->bus[i].ea + (g->from[i] & ~31u), g->end[i] - (g->from[i] & ~31u)); add_bus(vm_base + b->bus[i].ea, l->room + g->sum[i], g->from[i], g->end[i]); }
    _mm_setcsr(csr);
}
static int failed(const Log* g)      /* of no use, but perhaps the next time */
{
    if (!g || !g->bad) return 0;
    if (g->bad == s_died) s_c.died++; else if (g->bad == s_hung) s_c.endless++; else if (g->bad == s_loud) s_c.loud++; else return 0;
    return 1;
}
/* A job in its turn, on the first thread: everything before it is in memory. b: the block of its voices; none: any other job. All of it or nothing: a job
 * that dies in the middle has not written a word, and can be done again. hung: how often it has been tried and never ended. From the second time on there is
 * less patience with it, and after the third it is left out (voices are silent for this block then, and go on from the same place). If it is the numbers it
 * works with, it does so in every list to come: for a second there is little patience with all jobs, and with this one a single time is enough. */
static uint64_t s_hangs[8]; static int s_nhangs;
static void alone(uint64_t entry, const Block* b, int hung)
{
    static const Block none; Lane* l = &s_lane[0]; Log* g = NULL; if (!b) { b = &none; l->blk.nbus = 0; l->used = 0; }
    for (int k = 0; k < 5; k++) {
        if (hung) {
            for (int i = 0; i < 8 && i < s_nhangs; i++) if (s_hangs[i] == entry) { s_short = SECOND; s_c.lost++; return; }
            if (!s_short) s_short = 1;
        }
        g = work(l, entry, s_w.n); if (!failed(g)) break;
        if (g->bad == s_hung && ++hung > 2) { s_hangs[s_nhangs++ & 7] = entry; s_short = SECOND; }
    }
    if (g && !g->bad) { take(l, g, b); return; }
    if (g && (g->bad == s_died || g->bad == s_hung || g->bad == s_loud)) { s_c.lost++; return; }
    static int said; if (g && said++ < 8) fprintf(stderr, "[mixer] a job straight into memory: %s\n", g->bad);
    s_c.straight++; if (!run(l, entry)) { s_c.died++; s_c.lost++; }
}
static void twice(int i, const Lane* w, const Log* g)      /* TM_MIX_CHECK: is this log what the job writes in its turn? */
{
    const Lane* l = &s_lane[0]; const Log* o = work(&s_lane[0], s_job[i], s_w.n); int bad = 0; if (!o || o->bad) return;
    s_c.twice++;
    if (o->nput != g->nput) bad = 1;
    for (int k = 0; !bad && k < g->nput; k++) { const Put* p = &g->put[k], *q = &o->put[k]; if (p->ea != q->ea || p->size != q->size) { bad = 1; break; }
        /* A voice's state: 0x500 bytes that the job has read whole and gives back whole. All else are samples, and behind the valid ones lies what the local store had left. */
        int state = 0; for (int s = 0; p->size == 0x500 && s < g->nget; s++) state |= g->get[s].ea == p->ea && g->get[s].size == 0x500;
        for (uint32_t z = 0; z + 4 <= p->size; z += 4) { s_c.twice_words++; if (memcmp(w->room + p->at + z, l->room + q->at + z, 4)) { if (state) s_c.twice_state++; else s_c.twice_other++; } } }
    for (int k = 0; k < l->blk.nbus; k++) { if (o->end[k] != g->end[k]) { bad = 1; continue; } for (uint32_t z = g->end[k] ? g->from[k] : 0; z + 4 <= g->end[k]; z += 4) { s_c.twice_words++; if (memcmp(w->room + g->sum[k] + z, l->room + o->sum[k] + z, 4)) s_c.twice_bus++; } }
    static int said; if (bad && said++ < 20) fprintf(stderr, "[mixer] check: job %d wrote to other places the second time (%d and %d transfers)\n", i, g->nput, o->nput);
    if (bad) s_c.twice_state++;
}

/* ---- the voices of a block ---- */
/* A job that never ends by itself: a broken local store, and it waits for something that does not come. While the first thread is in it there is no new sound, and
 * some 85 ms of sound are there. A thread of its own looks for that and does nothing else. (Until 12-23 04:00 helper 1 looked at the first thread, but only
 * between two lists, and in the middle of a list he waited for the first thread's next block: whatever hung in a list's first block was never stopped, and
 * the sound was gone for good. Bench: ENDLESS.)
 * What counts is how long the thread has had a processor: a job needs 0.1 to 0.5 ms of one (in the first lists of all up to 16, while Windows fetches the
 * program's pages), and one that has had 15 turns in a circle. A thread that Windows keeps waiting has had none, its job is only late and is left alone. (By
 * the clock alone a full PC loses healthy jobs: bench, 25 in 100 lists.) Or the job is asleep before an empty channel: none of them does that. And if it is
 * neither, it is stopped all the same in the end, but done again as one that died. */
enum { OLD = 4, MUCH = 15, MUCH_AGAIN = 5, MUCH_SHORT = 3, EVER = 40 };      /* ms: how old a job is when it is looked at (1 when there is little patience: alone); how much more of a processor it may have, the first time, the next time, and in a second like that; the end of all patience */
static int s_stops_said = 8;
/* What Windows says about a thread that gets nowhere: whether it has no processor, or what it waits for (its state and its reason to wait, as in the kernel's
 * KTHREAD_STATE and KWAIT_REASON). A page that has to come from the disk first takes 45 to 90 ms at times, and looks like a job that hangs. */
static const char* stands_at(HANDLE thread, char* x, size_t room)
{
    typedef LONG (NTAPI *ask_fn)(HANDLE, int, void*, ULONG, ULONG*); static ask_fn ask; if (!ask) ask = (ask_fn)(void*)GetProcAddress(GetModuleHandleA("ntdll.dll"), "NtQueryInformationThread");
    struct { LONGLONG kernel, user, made; ULONG since; void* start, * id[2]; LONG priority, base; ULONG switches, state, reason, none; } s; ULONG got = 0;      /* SYSTEM_THREAD_INFORMATION */
    if (!ask || !thread || ask(thread, 40 /* ThreadSystemThreadInformation */, &s, sizeof s, &got) < 0) return "Windows does not say what it is at";
    const char* t = s.state == 2 ? "it has a processor" : s.state != 5 ? "it has no processor" : s.reason == 2 || s.reason == 9 ? "it waits for a page from the disk" : s.reason == 1 || s.reason == 8 || s.reason == 18 ? "it waits for memory"
        : s.reason == 28 || s.reason == 27 || s.reason == 34 || s.reason == 35 ? "it waits for a lock in Windows" : s.reason == 4 || s.reason == 11 ? "it sleeps" : s.reason == 6 || s.reason == 13 || s.reason == 37 ? "it waits for something of the program's" : "it waits";
    snprintf(x, room, "%s (%lu, %lu)", t, s.state, s.reason); return x;
}
static double both_clocks(ULONG64* c) { double t; ULONG64 z; do { *c = __rdtsc(); t = now_ms(); z = __rdtsc(); } while (z - *c > 20000); return t; }      /* read at the same moment: not while the processor was gone in between */
static DWORD WINAPI watch(LPVOID p)
{
    struct { double since, from; ULONG64 had; int asleep; } saw[LANES] = { { 0 } }; int ms = 10; (void)p;
    SetThreadDescription(GetCurrentThread(), L"mixer watch"); audio_chain_join(NULL);
    HANDLE timer = CreateWaitableTimerExW(NULL, NULL, 2 /* CREATE_WAITABLE_TIMER_HIGH_RESOLUTION: a Sleep is 16 ms when Windows takes no note of the program's window */, TIMER_ALL_ACCESS);
    ULONG64 c0, c1; const double t0 = both_clocks(&c0); double a_ms = 0;      /* cycles in a millisecond, as Windows counts a thread's */
    for (;;) {
        LARGE_INTEGER due; due.QuadPart = -10000ll * ms; if (timer && SetWaitableTimer(timer, &due, 0, NULL, NULL, FALSE)) WaitForSingleObject(timer, INFINITE); else Sleep((DWORD)ms);
        if (a_ms == 0) { const double t1 = both_clocks(&c1); a_ms = (double)(c1 - c0) / (t1 - t0); }
        ms = s_short ? 1 : 5;
        for (int i = 0; i < s_threads; i++) {
            Lane* l = &s_lane[i]; const double since = l->since, t = now_ms(); const int hurry = s_short;
            if (since == 0 || t - since < (hurry ? 1 : OLD)) continue;
            ULONG64 had = 0; HANDLE h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, l->tid); if (h) { QueryThreadCycleTime(h, &had); CloseHandle(h); }
            ms = 1; if (saw[i].since != since) { saw[i].since = since; saw[i].from = t; saw[i].had = had; saw[i].asleep = 1; continue; }
            if (!spurs_policy_waits(l->hdr, s_pm.wid, s_pm.spu)) saw[i].asleep = 0;
            const double much = had > saw[i].had ? (double)(had - saw[i].had) / a_ms : 0, most = hurry > 1 ? MUCH_SHORT : hurry ? MUCH_AGAIN : MUCH; const int hung = much >= most || (saw[i].asleep && t - saw[i].from >= most);
            if (!hung && t - saw[i].from < EVER) continue;
            if (s_stops_said-- > 0) {
                char x[80]; h = OpenThread(THREAD_QUERY_INFORMATION, FALSE, l->tid); const char* at = stands_at(h, x, sizeof x); if (h) CloseHandle(h);
                fprintf(stderr, "[mixer] job %08X of thread %d has been running for %.0f ms (%.1f of them on a processor since it was looked at%s; %s): it is stopped\n", rd32(l->list + 4u), i, t - since, much, saw[i].asleep ? ", asleep" : "", at);
            }
            InterlockedExchange(&l->stopped, hung ? 1 : 2); spurs_policy_stop(l->hdr, s_pm.wid, s_pm.spu); saw[i].since = 0;
        }
    }
}
static int by_helper(int i)      /* everything else is taken. 1: the helper has done job i; 0: he takes too long over it, it is the first thread's now */
{
    const uint64_t s = s_state[i]; const Lane* h = &s_lane[s >> 4 & 3]; if ((s & 7) != WORK) return 1;
    for (unsigned spin = 1; ; spin++) {
        if (s_state[i] != s) return 1;
        _mm_pause(); if (spin & 63) continue;
        double lim = 3 * h->usual; if (lim < 0.4) lim = 0.4; if (lim > 2) lim = 2;
        const double t = now_ms(), w = t - h->since;
        if (w > lim || w < 0) { if (!swap64(&s_state[i], STATE(s_gen, TAKEN, 0, 0), s)) return 1; s_c.held++; if (w > s_c.held_ms) s_c.held_ms = w; return 0; }
        if (!(spin & 1023)) SwitchToThread();                   /* he may be waiting for this very processor */
    }
}
static void voices(int blk)      /* the first thread: its share of them, and all of them into memory */
{
    const Block* b = &s_blk[blk]; Lane* l = &s_lane[0]; int next = 0; const uint32_t gen = s_gen; l->blk = *b; l->used = 0;
    for (int a = 0; a < b->n; ) {
        const int i = b->first + a; const uint64_t s = s_state[i]; _ReadWriteBarrier();
        if ((s & 7) == DONE) {
            const Lane* w = &s_lane[s >> 4 & 3]; const uint32_t at = (uint32_t)s >> 8; const Log* g = at < NOLOG ? (const Log*)(w->room + at * 128u) : NULL;
            const int c = g && !g->bad && clash(g); if (c) s_c.clash++;
            if (!g || g->bad || c) { s_c.redone++; const int bad = failed(g); alone(s_job[i], b, bad && g->bad == s_hung); }
            else { if (g->loud > s_c.loudest) s_c.loudest = g->loud; if (s_check && s_c.lists % s_check == 0) twice(i, w, g); take(w, g, b); }
            a++; continue;
        }
        while (next < b->n && !(s_state[b->first + next] == STATE(gen, FREE, 0, 0) && swap64(&s_state[b->first + next], STATE(gen, WORK, 0, 0), STATE(gen, FREE, 0, 0)))) next++;
        if (next < b->n) { const int k = b->first + next++; const Log* g = work(l, s_job[k], s_w.n); s_state[k] = STATE(gen, DONE, 0, log_at(l, g)); }
        else if (!by_helper(i)) { alone(s_job[i], b, 0); a++; }
    }
}
static int may_begin(uint32_t gen, int blk)      /* a helper before block blk; 0: nothing more in this list */
{
    for (;;) {
        uint64_t v = s_go; if ((uint32_t)(v >> 32) != gen) return 0;
        if ((int)(v & 0xFFFFu) > blk) return 1;
        if (v & LAST) return 0;
        WaitOnAddress(&s_go, &v, sizeof v, 1);      /* asleep at once: the first thread has the effects to do before it needs this block (turning round 2000 times first took 4 % of the mix, bench) */
    }
}
static DWORD WINAPI helper(LPVOID p)
{
    Lane* l = (Lane*)p; LONG seen = 0; SetThreadDescription(GetCurrentThread(), L"mixer voices");
    { ULONG g = 256 * 1024; SetThreadStackGuarantee(&g); } audio_chain_join(NULL); l->tid = GetCurrentThreadId();
    for (;;) {
        while (l->seq == seen) WaitOnAddress(&l->seq, &seen, sizeof seen, INFINITE);
        seen = l->seq; const uint32_t gen = (uint32_t)seen; _ReadWriteBarrier();
        if (g_spurs_pm_thread_hook) g_spurs_pm_thread_hook();
        /* What the first thread has written about the list counts only when the list's number is still the same after it was read. */
        l->pm = s_pm; uint8_t* o = vm_base + l->hdr; memcpy(o, s_head, 128); for (int k = 0; k < 2; k++) *(uint32_t*)(o + 0x30 + 4 * k) = _byteswap_ulong(l->list);
        _ReadWriteBarrier(); if ((uint32_t)(s_go >> 32) != gen) continue;
        wash(l);
        for (int blk = 0; may_begin(gen, blk); blk++) {
            l->blk = s_blk[blk]; _ReadWriteBarrier(); if ((uint32_t)(s_go >> 32) != gen) break;
            l->used = 0;      /* the logs of the block before are in memory, all of them */
            for (int k = 0; k < l->blk.n; k++) {
                const int i = l->blk.first + k; if (s_state[i] != STATE(gen, FREE, 0, 0)) continue;
                const uint64_t entry = s_job[i]; const double t0 = now_ms(); l->since = t0; l->at = i; l->mine = STATE(gen, WORK, l->id, 0);
                if (!swap64(&s_state[i], l->mine, STATE(gen, FREE, 0, 0))) { l->since = 0; continue; }
                const Log* g = work(l, entry, 0);
                if (swap64(&s_state[i], STATE(gen, DONE, l->id, log_at(l, g)), l->mine)) l->usual += (now_ms() - t0 - l->usual) / 8;
                l->since = 0;
            }
        }
    }
}

/* ---- voices that belong together ----
 * A song is two voices, its front and its rear half. The title turns voices on right after it has given this mixer the next blocks, while their list is being
 * worked on: when the job of the one voice has read it before that and the job of the other one after, the one begins with this block and the other with the next,
 * and the rear half plays 256 samples behind the front until the song begins anew. It sounds hollow. (Seen in 4 of about 120 starts, 12-22 and 12-23, always
 * by exactly one block.) So when a song has been started, the thread that turns the voices on and the lists take turns, for three rounds. Each waits for the
 * other for some milliseconds at most and then goes on all the same. TM_SONG_TOGETHER=0: as it was. */
enum { NOBODY, LIST, VOICES };
static volatile LONG s_turn, s_starting, s_wait_for;      /* whose turn it is; calls on their way that may start a song; how often the voices are to wait for their turn */
static int my_turn(LONG me, int ms)      /* 0: it goes on without */
{
    const double until = now_ms() + ms; LONG who;
    while ((who = InterlockedCompareExchange(&s_turn, me, NOBODY)) != NOBODY) {
        const double left = until - now_ms(); if (left <= 0) return 0;
        WaitOnAddress(&s_turn, &who, sizeof who, (DWORD)left + 1);
    }
    return 1;
}
static void turn_over(void) { InterlockedExchange(&s_turn, NOBODY); WakeByAddressSingle((void*)&s_turn); }
void tm_song_starts(int voices)      /* the thread that reads the songs: -1: it is about to look whether one can start; else it is through, and has asked for so many voices */
{
    if (voices < 0) { InterlockedIncrement(&s_starting); return; }
    if (voices > 1) InterlockedExchange(&s_wait_for, 6);
    if (!InterlockedDecrement(&s_starting)) WakeByAddressAll((void*)&s_starting);
}
void tm_voices_turn(int begins)      /* the thread that turns voices on, before it does so for a block and after */
{
    static int mine; static double t0; static int all = -1, said; LONG n;
    if (!begins) {
        if (mine) turn_over();
        mine = 0; return;
    }
    if (!s_starting && s_wait_for <= 0) return;
    for (t0 = now_ms(); (n = s_starting) != 0 && now_ms() - t0 < 2; ) WaitOnAddress(&s_starting, &n, sizeof n, 1);      /* not between the two */
    if (s_wait_for <= 0) return;
    n = InterlockedDecrement(&s_wait_for); mine = my_turn(VOICES, 20);
    if (all < 0) { const char* e = getenv("TM_SONG_LOG"); all = e && atoi(e); }
    if (n == 5 && (all || !mine || said < 3)) { if (all || said++ < 20) fprintf(stderr, "[song] its voices are turned on together, %s the list of %.1f ms\n", mine ? "after" : "BUT IN THE MIDDLE OF", now_ms() - t0); }
}

/* ---- the list ---- */
static int take_buses(Block* b, uint32_t d)      /* the buses that job d adds to; 0: not the job it was taken for */
{
    /* w: how much the manager gets for the job, in 16 bytes (upper 14 bits), and with 4000 it is a list of voices, 8 bytes each: 3 voices have the room
     * of 4; one voice alone stands there itself (0x200 bytes). (Until 12-23 02:10 only 2 and 4 voices were taken for what they are: every list whose
     * last job had 1 or 3, more than half of a match, went the old way.) */
    const uint32_t w = rd32(d + 0x18u), at = rd32(d + 0x1Cu), n = rd32(d + 0x74u), room = w >> 18 << 4; uint32_t e = at;
    if (!n || n > 16) return 0;
    if ((w & 0xC400u) == 0xC400u) { if (room != ((8u * n + 15u) & ~15u)) return 0; } else if ((w & 0xC400u) != 0x8400u || n != 1 || room != 0x200u) return 0;
    for (uint32_t i = 0; i < n; i++) {
        if (w & 0x4000u) { if (rd32(at + 8u * i) != 0x200u) return 0; e = rd32(at + 8u * i + 4u); }
        static const uint8_t where[4] = { 0x18, 0x20, 0x28, 0x30 };
        for (int k = 0; k < 4; k++) {
            const uint32_t to = rd32(e + where[k]); int j = 0; if (!to) continue;
            if (to & 127) return 0;
            while (j < b->nbus && b->bus[j].ea != to) j++;
            if (j == b->nbus) { if (j == BUSES) return 0; b->bus[b->nbus++] = (Bus){ to, BUS_ROOM }; }
        }
    }
    return 1;
}
static uint8_t* list_row(uint32_t* list) { const uint8_t* h = vm_base + (uint32_t)s_pm.data; const int on = h[11] & 1; *list = rd32((uint32_t)s_pm.data + 0x30u + 4u * on); return (uint8_t*)h + 0x40 + 16 * on; }
/* What the title's driver reads (0x0094E5D8): a list is through when the number of jobs taken and the job each SPU is at (FFFF: none) have all passed its
 * end. All of it changes in one store: a number of jobs before its "at" would be a list that is through before its last job has begun. */
static void say_row(uint8_t* row, uint32_t taken, uint32_t at)
{
    const uint64_t v = (uint64_t)taken << 48 | (uint64_t)taken << 32 | (uint64_t)at << 16 | 0xFFFFu;
    spu_lockline_lock(); *(volatile uint64_t*)row = _byteswap_uint64(v); spu_coh_notify_write((uint32_t)s_pm.data); spu_lockline_unlock();
}
static void say_time(double ms, int blocks)
{
    static float t[12000]; static int n; static double sum;      /* a block's time, a minute of sound */
    for (int i = 0; i < blocks && n < 12000; i++) { t[n++] = (float)(ms / blocks); sum += ms / blocks; }
    if (n < 11250 && !(s_report && n >= 188)) return;
    InterlockedExchange(&s_report, 0); int c[8] = { 0 }; static const float lim[8] = { 1, 1.5f, 2, 2.5f, 3, 4, 5.33f, 1e9f }; float top = 0;
    for (int i = 0; i < n; i++) { for (int k = 0; k < 8; k++) if (t[i] <= lim[k]) { c[k]++; break; } if (t[i] > top) top = t[i]; }
    int half = n / 2, most = n - n / 100, k = 0, s = 0; float h = 0, m = 0;
    for (; k < 8; k++) { s += c[k]; if (!h && s >= half) h = lim[k]; if (!m && s >= most) { m = lim[k]; break; } }
    char x[1024]; int o = 0; x[0] = 0;
#define SAY(on, ...) do { if ((on) && o < (int)sizeof x - 1) { const int k_ = snprintf(x + o, sizeof x - (size_t)o, __VA_ARGS__); if (k_ > 0) o += k_; } } while (0)      /* too long a line is cut, no more */
    SAY(s_c.old, "; %d lists THE OLD WAY, the longest %.1f ms", s_c.old, s_c.old_ms);
    SAY(s_c.held, "; %d jobs taken from a helper that was held up (%.1f ms at most)", s_c.held, s_c.held_ms);
    SAY(s_c.endless, "; %d jobs never ended and were stopped", s_c.endless);
    SAY(s_c.died || s_c.loud, "; %d jobs died, %d were far too loud", s_c.died, s_c.loud);
    SAY(s_c.died || s_c.loud || s_c.endless, "; %d of them are missing", s_c.lost);
    SAY(s_c.clash, "; %d jobs needed what another one had just written", s_c.clash);
    SAY(s_c.odd, "; %d jobs of the voices looked different and were done in their turn", s_c.odd);
    SAY(s_c.straight, "; %d jobs straight into memory", s_c.straight);
    SAY(s_check, "; check: the loudest job %.3f; %lld jobs twice, of %lld words %lld of a voice's state, %lld of a bus, %lld behind the samples differ", s_c.loudest, s_c.twice, s_c.twice_words, s_c.twice_state, s_c.twice_bus, s_c.twice_other);
#undef SAY
    char span[32]; if (n >= 11250) snprintf(span, sizeof span, "a minute"); else snprintf(span, sizeof span, "%d s", n * 16 / 3000);
    fprintf(stderr, "[mixer] %s of sound: %.2f ms a block (5.33 are there), half of them under %.1f, 99 in 100 under %.1f, the longest %.1f; %d threads%s\n", span, sum / n, h, m > 1e8f ? top : m, top, s_mode == 2 ? -s_threads : s_threads, x);
    n = 0; sum = 0; memset(&s_c, 0, sizeof s_c);
}

void tm_mixer_report(void) { InterlockedExchange(&s_report, 1); }      /* a match, the menus or a film begins: one line about what was before */

/* From here on no helper takes a job of the last list, and none believes what he reads about it: the list can be written over. */
static void close_list(void)
{
    if (!++s_gen) s_gen = 1;
    InterlockedExchange64((volatile LONG64*)&s_go, (LONG64)((uint64_t)s_gen << 32));
    for (int i = 0; i < s_njob; i++) s_state[i] = (uint64_t)s_gen << 32;
    s_njob = 0; MemoryBarrier();
}
static void go(int blocks)      /* so many blocks of the list may be begun */
{
    const uint32_t v = blocks >= s_nblk ? LAST | (uint32_t)s_nblk : (uint32_t)blocks;
    InterlockedExchange64((volatile LONG64*)&s_go, (LONG64)((uint64_t)s_gen << 32 | v)); if (s_want) WakeByAddressAll((void*)&s_go);
}
static void old_way(const char* what, uint32_t a, uint32_t b)      /* this list, by the title's manager alone */
{
    static int said; if (said++ < 8) fprintf(stderr, "[mixer] %s (%08X %08X): this list the old way\n", what, a, b);
    const double t0 = now_ms();      /* when a job ends all of it, the next run goes on behind that job, with a fresh manager */
    for (int k = 0; k < 4 && spu_run_policy_module(s_pm.fn, s_pm.image, s_pm.pm, s_pm.size, s_pm.data, s_pm.wid, s_pm.ea, s_pm.spu) != 0; k++) s_c.died++;
    const double ms = now_ms() - t0; s_c.old++; if (ms > s_c.old_ms) s_c.old_ms = ms;
}

static int lists(pm_entry fn, int image, const uint8_t* pm, uint32_t size, uint64_t data, uint32_t wid, uint32_t spurs_ea, uint32_t spu)
{
    int total = 0; Lane* me = &s_lane[0];
    if (s_pm.fn != fn || s_pm.pm != pm || s_pm.data != data || s_pm.size != size || s_pm.wid != wid || s_pm.ea != spurs_ea) {      /* another mixer: a helper must not read half of it */
        close_list(); s_pm = (Pm){ fn, image, pm, size, wid, spurs_ea, spu, data };
    }
    for (;;) {
        close_list();
        uint32_t list, w = 0; uint8_t* row = list_row(&list), *h = vm_base + (uint32_t)data; const int from = rd16(row + 2); int n = 0, nv = 0, in = 0;
        if (!list || from >= JOBS) break;
        /* the list as it stands: runs of voices are the blocks */
        for (s_nblk = 0; n < JOBS - from; n++) {
            const uint32_t at = list + 8u * (uint32_t)(from + n); w = rd32(at); if (w != 0x00A00001u) break;
            const uint32_t d = rd32(at + 4u), to = rd32(d + 0x70u); s_job[n] = *(const uint64_t*)(vm_base + at);
            if (rd32(d + 12u) != VOICE_CODE || (to != VOICE_IN && to != STREAM_IN)) { in = 0; continue; }
            if (!in) { if (s_nblk == BLOCKS) continue; Block* b = &s_blk[s_nblk]; b->first = n; b->n = b->nbus = 0; }
            if (!take_buses(&s_blk[in ? s_nblk - 1 : s_nblk], d)) {      /* it is done in its turn, as the effects are */
                static int said; if (said++ < 8) fprintf(stderr, "[mixer] a job of the voices that looks different (%08X %08X, %u voices): the first thread does it alone\n", d, rd32(d + 0x18u), rd32(d + 0x74u));
                s_c.odd++; in = 0; continue; }
            if (!in) { s_nblk++; in = 1; }
            s_blk[s_nblk - 1].n++; nv++;
        }
        if (w != 0x00A00001u && (w & 0xFFFFu) != 0) { old_way("something else in the list", list, w); g_spurs_pm_polls += (unsigned)total; return 1; }      /* a word that is no job: the title's manager knows what to do with it */
        if (!n) break;
        for (int g = 0; g < s_nblk; g++) for (int i = 0; i < s_blk[g].nbus; i++) for (int k = 0; k < s_blk[g].nbus; k++) {      /* buses that lie closer together */
            const uint32_t gap = s_blk[g].bus[k].ea - s_blk[g].bus[i].ea; if (gap && gap < s_blk[g].bus[i].room) s_blk[g].bus[i].room = gap; }
        const double t0 = now_ms(); s_c.lists++;
        if (s_short && !--s_short) s_nhangs = 0;
        memcpy(s_head, h, 128); me->pm = s_pm; wash(me); { uint8_t* o = vm_base + me->hdr; memcpy(o, h, 128); for (int k = 0; k < 2; k++) *(uint32_t*)(o + 0x30 + 4 * k) = _byteswap_ulong(me->list); }
        memset(s_w.bit, 0, sizeof s_w.bit); s_w.n = 0;
        s_njob = n; for (int g = 0; g < s_nblk; g++) for (int i = 0; i < s_blk[g].n; i++) s_state[s_blk[g].first + i] = STATE(s_gen, FREE, 0, 0);
        const int want = nv >= 10 ? 3 : nv >= 6 ? 2 : nv >= 4 ? 1 : 0; s_want = want < s_threads - 1 ? want : s_threads - 1;
        go(s_ahead ? 1 : 0); for (int i = 1; i <= s_want; i++) { InterlockedExchange(&s_lane[i].seq, (LONG)s_gen); WakeByAddressSingle((void*)&s_lane[i].seq); }
        for (int i = 0, g = 0; i < n; ) {
            if (g < s_nblk && s_blk[g].first == i) {
                say_row(row, (uint32_t)(from + i + s_blk[g].n), (uint32_t)(from + i)); if (!s_ahead) go(g + 1);
                voices(g); i += s_blk[g].n; g++;
                memset(s_w.bit, 0, sizeof s_w.bit); s_w.n = 0; if (s_ahead) go(g + 1);      /* the voices of the next block can begin: what is written from now on, they may have missed */
            } else { say_row(row, (uint32_t)(from + i + 1), (uint32_t)(from + i)); alone(s_job[i], NULL, 0); i++; }
        }
        say_row(row, (uint32_t)(from + n), 0xFFFFu);
        total += n; if (s_nblk) say_time(now_ms() - t0, s_nblk);
    }
    if (!total) return 0;                                /* nothing to do: the title's manager looks for itself */
    g_spurs_pm_polls = (unsigned)total;
    return 1;
}
int tm_mixer_run(pm_entry fn, int image, const uint8_t* pm, uint32_t size, uint64_t data, uint32_t wid, uint32_t spurs_ea, uint32_t spu)
{
    if (!s_mode || spu || (s_mode == 2 && !tm_ab_phase())) return 0;
    const int turn = my_turn(LIST, 2), r = lists(fn, image, pm, size, data, wid, spurs_ea, spu); if (turn) turn_over();
    return r;
}

void tm_mixer_state(void)     /* for the bench: where it stands */
{
    fprintf(stderr, "[mixer] list %u, go %llX, want %d, %d blocks:", s_gen, (unsigned long long)s_go, s_want, s_nblk);
    for (int g = 0; g < s_nblk; g++) { fprintf(stderr, " [%d+%d", s_blk[g].first, s_blk[g].n); for (int i = 0; i < s_blk[g].n; i++) fprintf(stderr, " %llX", (unsigned long long)(s_state[s_blk[g].first + i] & 0xFF)); fprintf(stderr, "]"); }
    fprintf(stderr, "\n");
}

int tm_mixer_start(void)      /* 1: tm_mixer_run is to be used */
{
    if (s_started) return s_mode != 0; s_started = 1;
    const char* e = getenv("TM_MIX_THREADS"); const DWORD cpus = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS);
    /* Four slow processors that four busy threads want as well, 85 voices a block, 99 in 100 blocks under: 1 thread (the old way) 6.2 ms, 2 threads 4.8, 3 and 4 threads 3.0 to 4.2 (bench). A full battle has
     * twice the voices. All together they use the same time of the processors, whatever their number. */
    const int own = cpus >= 6 ? 4 : cpus >= 4 ? 3 : 2;
    s_threads = e && e[0] >= '0' && e[0] <= '9' ? atoi(e) : own; if (s_threads > LANES) s_threads = LANES; if (s_threads < 1) s_threads = 1;
    s_mode = s_threads < 2 ? 0 : e && e[0] == 'a' ? 2 : 1; { const char* a = getenv("TM_MIX_AHEAD"), * c = getenv("TM_MIX_CHECK"); s_ahead = !a || atoi(a); s_check = c ? atoi(c) : 0; }
    if (s_mode && !VirtualAlloc(vm_base + OWN_EA, OWN_ROOM, MEM_COMMIT, PAGE_READWRITE)) s_mode = 0;
    for (int i = 0; s_mode && i < LANES; i++) {
        Lane* l = &s_lane[i]; l->map.transfer = lane_dma; l->id = i; l->hdr = OWN_EA + 0x400u * i; l->list = l->hdr + 0x200u; l->usual = 0.3;
        if (i >= s_threads) continue;
        l->room = (uint8_t*)VirtualAlloc(NULL, ROOM, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);      /* memory once it is touched: some 500 KB */
        HANDLE t = !l->room ? NULL : i ? CreateThread(NULL, 256u << 20, helper, l, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL) : INVALID_HANDLE_VALUE;
        if (t && i) CloseHandle(t); else if (!t) { s_threads = i; if (i < 2) s_mode = 0; break; }
    }
    if (s_mode) { HANDLE t = CreateThread(NULL, 1 << 20, watch, NULL, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL); if (t) CloseHandle(t); }
    fprintf(stderr, "[mixer] the voices on %d threads%s (TM_MIX_THREADS=1: the old way)\n", s_mode ? s_threads : 1, s_mode == 2 ? " in setting 1" : "");
    return s_mode != 0;
}
#endif
