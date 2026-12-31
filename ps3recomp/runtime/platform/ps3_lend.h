// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* ps3_lend.h: what a thread does that waits for a lock whose holder has lost its processor.
 *
 * Windows' locks in user mode, and ours, know nothing of priorities. When every processor is busy and a thread is put off
 * its own while it holds a lock, whoever needs that lock waits until the holder gets a processor again: tens to hundreds of
 * milliseconds, a thread of the sound (the highest priority there is) as well. Measured on two full processors with the
 * lock-line lock (2026-12-23): of the sound's blocks 1 in 100 waited for more than 22 ms, the longest for 721; the sound has
 * about 80 in reserve. So the one who waits lends the holder its place, and takes it back once it has the lock:
 *
 *     ps3_lend l = { 0 };
 *     ps3_lend_begin(&l, <thread id of the holder>);      as often as you like while it waits
 *     ... have the lock ...
 *     ps3_lend_end(&l);
 * and the holder, right after it let go and woke the others:
 *     ps3_lend_back();
 * for as long as it runs at the lent priority, the one that waits may be queued behind it on the same processor (seen: 17 ms).
 *
 * Only a thread of the sound lends (its priority is over THREAD_PRIORITY_HIGHEST), or one that holds a lent one itself: a thread of
 * the game that waits for another one of the game has nothing to give that would help. And nobody waits here for anybody: until
 * 12-23 04:00 a word let one thread at a time into ps3_lend_begin, threads of the game as well, and one that lost its processor in
 * there kept the sound from lending for as long as it was away (seen: 5 to 36 ms, our notes).
 *
 * It costs three calls into Windows, and only after a wait of some 100 us: a lock that is held for a microsecond never gets
 * here. ps3_cs_enter() and ps3_cs_leave() are a CRITICAL_SECTION's with all of that. PS3_LEND=0: nobody lends (to compare).
 *
 * Do not wait with SwitchToThread() or Sleep(0) on such a thread: on a full processor both hand it to a thread of any
 * priority, 0.35 ms on average and up to 5 ms each time (lab bench, Windows 11 26300). WaitOnAddress with a wake is right:
 * the one that is woken goes ahead of everybody with a lower priority at once.
 *
 * ps3_waited() keeps the longest waits for the sound's log line and its trace (cellAudio.c). A header only: every user has
 * its own copy of the code, the state is one for the program. Off Windows the hosts' own primitives do this or nobody asks. */
#ifndef PS3_LEND_H
#define PS3_LEND_H
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdlib.h>
#pragma comment(lib, "synchronization.lib")
#ifdef __cplusplus
extern "C" {
#endif

typedef struct { HANDLE thread; DWORD tid; int own, at; } ps3_lend;                 /* all 0: nothing is lent */
typedef struct { volatile LONG tid; volatile LONG own; } ps3_lent;                   /* a thread at a lent priority (-1: being written), and its own one */
enum { PS3_LENT = 16 };
__declspec(selectany) ps3_lent g_ps3_lent[PS3_LENT] = { { 0, 0 } };
__declspec(selectany) volatile LONG g_ps3_lend_on = -1, g_ps3_lend_now = 0;      /* now: how many are lent */

/* Waits of more than a millisecond of threads with the highest priority: the longest for each lock (whoever reports it sets
 * us to 0), and the last ones. */
enum { PS3_WAIT_LINE, PS3_WAIT_EVENTS, PS3_WAIT_AUDIO, PS3_WAITS };
#define PS3_WAIT_NAMES { "a lock line", "the events", "the sound's ports" }
typedef struct { volatile LONG us; volatile DWORD holder; WCHAR who[24]; } ps3_wait_worst;
typedef struct { LONG what, us; DWORD holder; } ps3_wait_rec;
enum { PS3_WAIT_LOG = 64 };
__declspec(selectany) ps3_wait_worst g_ps3_waits[PS3_WAITS] = { { 0, 0, { 0 } } };
__declspec(selectany) ps3_wait_rec g_ps3_wait_log[PS3_WAIT_LOG] = { { 0, 0, 0 } };
__declspec(selectany) volatile LONG g_ps3_waits_n = 0;

static __inline ps3_lent* ps3_lent_me(void)
{
    if (g_ps3_lend_now) for (int i = 0; i < PS3_LENT; i++) if ((DWORD)g_ps3_lent[i].tid == GetCurrentThreadId()) return &g_ps3_lent[i];
    return NULL;
}
/* The calling thread's own priority, also while another one lends it a higher: for code that changes it for a while and puts
 * it back. GetThreadPriority() would give the lent one, and the thread kept it for good. */
static __inline int ps3_own_priority(void) { const ps3_lent* const e = ps3_lent_me(); return e ? (int)e->own : GetThreadPriority(GetCurrentThread()); }
static __inline void ps3_lend_back(void)      /* what the holder does when it has let go */
{
    const ps3_lent* const e = ps3_lent_me(); int own;
    if (!e) return;
    own = (int)e->own; MemoryBarrier();      /* the entry may be another thread's by now, with that one's priority in it: read first, then looked whose it is */
    if ((DWORD)e->tid == GetCurrentThreadId() && GetThreadPriority(GetCurrentThread()) == THREAD_PRIORITY_TIME_CRITICAL) SetThreadPriority(GetCurrentThread(), own);
}

static __inline void ps3_lend_end(ps3_lend* l)
{
    if (!l->thread) return;
    if (GetThreadPriority(l->thread) == THREAD_PRIORITY_TIME_CRITICAL) SetThreadPriority(l->thread, l->own);      /* else it has gone back itself */
    InterlockedExchange(&g_ps3_lent[l->at].tid, 0); InterlockedDecrement(&g_ps3_lend_now);
    CloseHandle(l->thread); l->thread = NULL;
}

static __declspec(noinline) void ps3_lend_begin(ps3_lend* l, DWORD holder)
{
    HANDLE h; const int mine = GetThreadPriority(GetCurrentThread());
    if (l->thread && l->tid == holder) {                                             /* it may have let go, gone back and taken the lock again since */
        const int own = GetThreadPriority(l->thread);
        if (own != THREAD_PRIORITY_ERROR_RETURN && own < mine) { l->own = own; g_ps3_lent[l->at].own = own; SetThreadPriority(l->thread, THREAD_PRIORITY_TIME_CRITICAL); }
        return;
    }
    ps3_lend_end(l);                                                                 /* the lock has gone on to another thread */
    if (!holder || holder == GetCurrentThreadId()) return;
    if (g_ps3_lend_on < 0) { const char* e = getenv("PS3_LEND"); g_ps3_lend_on = !(e && e[0] == '0'); }
    if (!g_ps3_lend_on || mine <= THREAD_PRIORITY_HIGHEST) return;
    h = OpenThread(THREAD_QUERY_LIMITED_INFORMATION | THREAD_SET_LIMITED_INFORMATION, FALSE, holder);
    if (h) {
        /* Two at once for the same holder: either the second one sees the lent priority and leaves it at that, or both have read the holder's own
         * one and both put that back; whoever still waits then lends again at its next look. */
        const int own = GetThreadPriority(h); int at = PS3_LENT;
        if (own != THREAD_PRIORITY_ERROR_RETURN && own < mine) for (at = 0; at < PS3_LENT && InterlockedCompareExchange(&g_ps3_lent[at].tid, -1, 0) != 0; at++) { }
        if (at < PS3_LENT) {
            g_ps3_lent[at].own = own; InterlockedIncrement(&g_ps3_lend_now); InterlockedExchange(&g_ps3_lent[at].tid, (LONG)holder);
            if (SetThreadPriority(h, THREAD_PRIORITY_TIME_CRITICAL)) { l->thread = h; l->tid = holder; l->own = own; l->at = at; return; }
            InterlockedExchange(&g_ps3_lent[at].tid, 0); InterlockedDecrement(&g_ps3_lend_now);
        }
        CloseHandle(h);
    }
}

static __inline LONGLONG ps3_wait_clock(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
static __declspec(noinline) void ps3_waited(int what, DWORD holder, LONGLONG since)
{
    LARGE_INTEGER f; LONG us; ps3_wait_worst* const w = &g_ps3_waits[what]; ps3_wait_rec r;
    QueryPerformanceFrequency(&f); us = (LONG)((ps3_wait_clock() - since) * 1000000 / f.QuadPart);
    if (us < 1000 || GetThreadPriority(GetCurrentThread()) <= THREAD_PRIORITY_HIGHEST) return;      /* the sound's: 15, and 14 by MMCSS */
    if (us > w->us) {
        HANDLE h = holder ? OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, holder) : NULL; PWSTR name = NULL;
        w->us = us; w->holder = holder; w->who[0] = 0;
        if (h) { if (SUCCEEDED(GetThreadDescription(h, &name)) && name) { lstrcpynW(w->who, name, 24); LocalFree(name); } CloseHandle(h); }
    }
    r.what = what; r.us = us; r.holder = holder;
    g_ps3_wait_log[(DWORD)g_ps3_waits_n % PS3_WAIT_LOG] = r; InterlockedIncrement(&g_ps3_waits_n);      /* two at once: one is lost, it is a log */
}

/* A lock that is held for a fraction of a microsecond and never while its holder waits for anything: one word, 0 or the thread that
 * has it. The holder can lose its processor in there all the same, and whoever spins on the word then keeps one busy, a thread of the
 * sound one that the holder could have had. So after some 20 us a thread of the sound lends and sleeps, the others go out of the way. */
static __declspec(noinline) void ps3_short_wait(volatile LONG* w, LONG me)
{
    ps3_lend l = { NULL, 0, 0, 0 }; int ahead = -1; LONG has; unsigned n = 0;
    while ((has = *w) != 0 || InterlockedCompareExchange(w, me, 0)) {
        if (!has || ++n < 768) { YieldProcessor(); continue; }
        if (ahead < 0) ahead = GetThreadPriority(GetCurrentThread()) > THREAD_PRIORITY_HIGHEST;
        if (ahead) { ps3_lend_begin(&l, (DWORD)has); WaitOnAddress((volatile void*)w, &has, sizeof has, 1); }
        else if (n < 832) SwitchToThread();
        else Sleep(1);
    }
    ps3_lend_end(&l);
}
static __inline void ps3_short_enter(volatile LONG* w) { const LONG me = (LONG)GetCurrentThreadId(); if (InterlockedCompareExchange(w, me, 0)) ps3_short_wait(w, me); }
static __inline void ps3_short_leave(volatile LONG* w) { InterlockedExchange(w, 0); if (g_ps3_lend_now) ps3_lend_back(); }

__declspec(selectany) volatile LONG g_ps3_cs_sleep = 0, g_ps3_cs_seq = 0;      /* threads of the sound asleep before one of these locks; how often one was let go meanwhile */
static __declspec(noinline) void ps3_cs_wait(CRITICAL_SECTION* cs, int what)
{
    ps3_lend l = { NULL, 0, 0, 0 }; LONGLONG since = 0; DWORD holder = 0, now;
    for (int i = 0; i < 64; i++) { for (int k = 0; k < 32; k++) YieldProcessor(); if (TryEnterCriticalSection(cs)) return; if (!i) since = ps3_wait_clock(); }
    if (GetThreadPriority(GetCurrentThread()) <= THREAD_PRIORITY_HIGHEST) { EnterCriticalSection(cs); return; }
    /* Not asleep inside EnterCriticalSection: the lock goes to whoever comes by, so the next holder can be another thread, and that one would have to do without. */
    InterlockedIncrement(&g_ps3_cs_sleep);
    for (;;) {
        LONG seq = g_ps3_cs_seq; MemoryBarrier();
        if (TryEnterCriticalSection(cs)) break;
        if ((now = (DWORD)(ULONG_PTR)cs->OwningThread) != 0) { holder = now; ps3_lend_begin(&l, holder); }
        WaitOnAddress(&g_ps3_cs_seq, &seq, sizeof seq, 1);
    }
    InterlockedDecrement(&g_ps3_cs_sleep);
    ps3_lend_end(&l);
    ps3_waited(what, holder, since);
}
static __inline void ps3_cs_enter(CRITICAL_SECTION* cs, int what) { if (!TryEnterCriticalSection(cs)) ps3_cs_wait(cs, what); }
static __inline void ps3_cs_leave(CRITICAL_SECTION* cs) 
{
    LeaveCriticalSection(cs);
    if (g_ps3_cs_sleep) { InterlockedIncrement(&g_ps3_cs_seq); WakeByAddressAll((void*)&g_ps3_cs_seq); }
    if (g_ps3_lend_now) ps3_lend_back();
}

#ifdef __cplusplus
}
#endif
#endif
#endif
