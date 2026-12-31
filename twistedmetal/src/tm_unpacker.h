// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* tm_unpacker.h: where the game's archives are unpacked. Part of boot_main.cpp; a file of its own so that a test can have it too.
 *
 * The game's archives are unpacked on a thread of their own, one block of 64 KB after the other (0.4 ms each); whoever asks waits for it
 * (hle_extra.cpp). Mostly that is a "fios mediathread", and the same one reads the songs and the announcer.
 *
 * The thread runs below normal priority: while a match loads it has work for half a second without a pause, and whatever Windows has queued
 * on the same processor does not run in that time. But on a PC that is busy enough a thread down there gets no processor at all: 2.0 to
 * 2.6 s (2026-12-23), the picture and, 0.6 s later, the song stood still with it. So the lv2 timer's thread, which goes before all others,
 * looks every 5 ms: when no block has got done for as long, the unpacker works at the highest priority there is, for 5 ms at a time.
 * TM_UNPACKER=0: on the thread that asks, as until then; 1: this, but nobody helps it. */
namespace {
struct Unpack { Unpack* next; int (*fn)(unsigned); unsigned arg; int result; volatile LONG done; };
Unpack* volatile s_unpack_in; HANDLE s_unpacker; volatile LONG s_unpack_busy, s_unpack_n; volatile LONGLONG s_unpack_up;      /* being worked on; how many are done; helped since, 0: not */
thread_local bool t_unpacker;
int tm_unpacker_mode(void) { static const int m = [] { const char* e = getenv("TM_UNPACKER"); return e ? atoi(e) : 2; }(); return m; }
LONGLONG tm_clock(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
LONGLONG tm_clock_5ms(void) { static const LONGLONG v = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return f.QuadPart / 200; }(); return v; }
DWORD WINAPI tm_unpacker(void*)
{
    const HANDLE me = GetCurrentThread(); const int low = THREAD_PRIORITY_BELOW_NORMAL;
    SetThreadDescription(me, L"unpacker"); t_unpacker = true;      /* its priority was set by whoever made it: help may have come before this line */
    for (LONGLONG worked = 0;;) {
        Unpack* none = nullptr;
        for (int i = 0; i < 2000 && !s_unpack_in; i++) YieldProcessor();      /* the next one mostly comes at once: faster than being woken, and in nobody's way */
        while (!s_unpack_in) WaitOnAddress(&s_unpack_in, &none, sizeof none, INFINITE);
        InterlockedExchange(&s_unpack_busy, 1);
        Unpack* l = (Unpack*)InterlockedExchangePointer((PVOID volatile*)&s_unpack_in, nullptr); Unpack* q = nullptr;
        while (l) { Unpack* const n = l->next; l->next = q; q = l; l = n; }      /* the oldest first */
        while (q) {
            Unpack* const n = q->next; LONGLONG t = tm_clock();
            q->result = q->fn(q->arg);
            InterlockedIncrement(&s_unpack_n); InterlockedExchange(&q->done, 1); WakeByAddressAll((PVOID)&q->done);      /* its owner may be gone already: only the address counts */
            if (const LONGLONG up = s_unpack_up) { if (t < up) t = up; if ((worked += tm_clock() - t) >= tm_clock_5ms()) { worked = 0; s_unpack_up = 0; } }
            if (!s_unpack_up && GetThreadPriority(me) != low) SetThreadPriority(me, low);
            q = n;
        }
        InterlockedExchange(&s_unpack_busy, 0);
    }
}
}
extern "C" int tm_is_unpacker(void) { return t_unpacker; }
static HANDLE tm_unpacker_start(void)      /* asleep until its priority is right: made at normal priority it would first have to get a processor to set it */
{
    const HANDLE h = CreateThread(nullptr, 1u << 20, tm_unpacker, nullptr, CREATE_SUSPENDED, nullptr);
    if (h) { SetThreadPriority(h, THREAD_PRIORITY_BELOW_NORMAL); s_unpacker = h; ResumeThread(h); }
    return h;
}
extern "C" int tm_unpack(int (*fn)(unsigned), unsigned arg)
{
    static const bool ready = tm_unpacker_mode() && tm_unpacker_start();
    if (!ready || t_unpacker) return fn(arg);
    Unpack u = { nullptr, fn, arg, 0, 0 }; LONG no = 0;
    do u.next = s_unpack_in; while (InterlockedCompareExchangePointer((PVOID volatile*)&s_unpack_in, &u, u.next) != u.next);
    WakeByAddressSingle((PVOID)&s_unpack_in);
    while (!u.done) WaitOnAddress(&u.done, &no, sizeof no, INFINITE);
    return u.result;
}
extern "C" void tm_unpack_look(void)
{
    static LONGLONG since; static LONG last, helps;
    if (!s_unpack_in && !s_unpack_busy) { since = 0; return; }
    const LONGLONG t = tm_clock(); const LONG n = s_unpack_n;
    if (!since || n != last) { since = t; last = n; return; }
    if (t - since < tm_clock_5ms() || tm_unpacker_mode() < 2) return;
    /* Again each time, for as long as nothing gets done: it may have been putting itself back at the very moment it was helped. */
    const bool more = s_unpack_up != 0; s_unpack_up = t; SetThreadPriority(s_unpacker, THREAD_PRIORITY_TIME_CRITICAL);
    if (more) return;
    if (++helps == 1 || helps == 10 || helps == 100 || helps == 1000 || helps == 10000) fprintf(stderr, "[edge] an archive block had no processor for %.0f ms and was given one (%ld so far)\n", (double)(t - since) * 5.0 / (double)tm_clock_5ms(), helps);
}
