/*
 * ps3recomp - buffered host stdout/stderr, flushed on a timer and on the way out
 * (see ps3_stdio.h for why)
 *
 * Win32-shaped on purpose: on Windows this is the real API, elsewhere it is
 * win32_compat.h, whose SetUnhandledExceptionFilter is called from the same
 * SIGSEGV/SIGBUS/SIGILL/SIGFPE dispatcher as the runtime's vectored handlers.
 * A fault one of those handlers resolves (demand commit, the guard pages) never
 * reaches the filter, so the crash flush runs only for a real crash.
 *
 * Atomics are the __atomic builtins, as in win32_compat.h and milestone.c.
 */
#include "ps3_stdio.h"
#include "win32_compat.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#define PS3_STDIO_BUF_BYTES        (64u * 1024u)
#define PS3_STDIO_FLUSH_MS_DEFAULT 50u
#define PS3_STDIO_FLUSH_MS_MAX     10000u
#define PS3_STDIO_CRASH_WAIT_MS    1000u

static char s_out_buf[PS3_STDIO_BUF_BYTES];
static char s_err_buf[PS3_STDIO_BUF_BYTES];

static int      s_init_done;            /* first ps3_stdio_init() call wins */
static int      s_buffered;             /* the flush thread is running */
static int      s_stop;                 /* exit has begun: the thread stops flushing */
static unsigned s_flush_ms = PS3_STDIO_FLUSH_MS_DEFAULT;
static HANDLE   s_wake;                 /* auto-reset: a crash flush wakes the thread early */
static long     s_flush_req;            /* crash flushes asked for */
static long     s_flush_done;           /* value of s_flush_req the last flush covered */

static LPTOP_LEVEL_EXCEPTION_FILTER s_prev_filter;
static void (*s_prev_abort)(int);

#ifdef _WIN32
/* The pipes (see ps3_stdio.h): fd 1 and 2 lead into memory, and a thread each carries the bytes on
 * to where the output really goes. */
#define PS3_STDIO_PIPE_BYTES (1u << 20)
typedef struct { int fd, real, rd; HANDLE th; } ps3_stdio_pipe;
static ps3_stdio_pipe s_pipe[2] = { { 1, -1, -1, NULL }, { 2, -1, -1, NULL } };

static DWORD WINAPI ps3_stdio_pump(LPVOID arg)
{
    ps3_stdio_pipe* p = (ps3_stdio_pipe*)arg;
    const HANDLE in = (HANDLE)_get_osfhandle(p->rd), out = (HANDLE)_get_osfhandle(p->real);
    static char buf[2][PS3_STDIO_BUF_BYTES];
    char* b = buf[p->fd - 1];
    DWORD n = 0;
    while (ReadFile(in, b, PS3_STDIO_BUF_BYTES, &n, NULL))          /* fails once the writing end is closed and all is read */
        for (DWORD off = 0, w = 0; off < n; off += w)
            if (!WriteFile(out, b + off, n - off, &w, NULL) || !w) break;      /* nobody listens: go on emptying the pipe */
    return 0;
}

static void ps3_stdio_pipes(void)
{
    const char* e = getenv("PS3_STDIO_PIPE");
    if (e && e[0] == '0') return;
    for (int i = 0; i < 2; i++) {
        ps3_stdio_pipe* p = &s_pipe[i];
        int f[2];
        if (_get_osfhandle(p->fd) < 0 || _pipe(f, PS3_STDIO_PIPE_BYTES, _O_BINARY | _O_NOINHERIT)) continue;
        const int mode = _setmode(p->fd, _O_TEXT);                             /* text stays text: this end translates */
        if (mode != -1) _setmode(p->fd, mode);
        const int real = _dup(p->fd);
        if (real < 0) { _close(f[0]); _close(f[1]); continue; }
        p->real = real; p->rd = f[0];
        if (_dup2(f[1], p->fd)) { _close(real); _close(f[0]); _close(f[1]); p->real = -1; continue; }
        if (mode != -1) _setmode(p->fd, mode);
        _close(f[1]);                                                          /* fd is the only writing end left */
        p->th = CreateThread(NULL, 0, ps3_stdio_pump, p, 0, NULL);
        if (!p->th) { _dup2(real, p->fd); _close(real); _close(f[0]); p->real = -1; }
    }
}

/* On the way out, after a flush: the streams lead to the file again (that closes the writing ends)
 * and what is still in the pipes gets there first, at most `ms` later. */
static void ps3_stdio_drain(unsigned ms)
{
    for (int i = 0; i < 2; i++) {
        ps3_stdio_pipe* p = &s_pipe[i];
        if (p->real < 0) continue;
        _dup2(p->real, p->fd);
        WaitForSingleObject(p->th, ms);
        p->real = -1;
    }
}
#else
static void ps3_stdio_pipes(void) {}
static void ps3_stdio_drain(unsigned ms) { (void)ms; }
#endif

static DWORD WINAPI ps3_stdio_flusher(LPVOID arg)
{
    (void)arg;
    for (;;) {
        WaitForSingleObject(s_wake, s_flush_ms);
        if (__atomic_load_n(&s_stop, __ATOMIC_ACQUIRE)) return 0;
        long want = __atomic_load_n(&s_flush_req, __ATOMIC_ACQUIRE);
        fflush(stdout);
        fflush(stderr);
        if (want) ps3_stdio_drain(PS3_STDIO_CRASH_WAIT_MS / 2);     /* a crash: past the pipes too, from here on straight to the file */
        __atomic_store_n(&s_flush_done, want, __ATOMIC_RELEASE);
    }
}

void ps3_stdio_flush(void)
{
    fflush(stdout);
    fflush(stderr);
}

void ps3_stdio_flush_crash(void)
{
    if (!__atomic_load_n(&s_buffered, __ATOMIC_ACQUIRE)) return;   /* nothing buffered */
    if (__atomic_load_n(&s_stop, __ATOMIC_ACQUIRE)) return;        /* exit is flushing */
    long want = __atomic_add_fetch(&s_flush_req, 1, __ATOMIC_ACQ_REL);
    SetEvent(s_wake);
    for (unsigned waited = 0; waited < PS3_STDIO_CRASH_WAIT_MS; waited += 5) {
        if (__atomic_load_n(&s_flush_done, __ATOMIC_ACQUIRE) >= want) return;
        Sleep(5);
    }
}

static void (*s_leave_fn[32])(void);
static volatile long s_leave_n, s_leave_done;
static void ps3_leave_run(void)
{
    if (__atomic_exchange_n(&s_leave_done, 1, __ATOMIC_ACQ_REL)) return;
    for (long i = s_leave_n < 32 ? s_leave_n : 32; i-- > 0; ) if (s_leave_fn[i]) s_leave_fn[i]();
}
void ps3_at_leave(void (*fn)(void))
{
    const long i = __atomic_fetch_add(&s_leave_n, 1, __ATOMIC_ACQ_REL);
    if (i < 32) s_leave_fn[i] = fn; else atexit(fn);
    if (!i) atexit(ps3_leave_run);
}
void ps3_host_leave(int code)
{
    ps3_leave_run();
    fflush(NULL);
    ExitProcess((UINT)code);
}

static void ps3_stdio_at_exit(void)
{
    __atomic_store_n(&s_stop, 1, __ATOMIC_RELEASE);
    ps3_stdio_flush();
    ps3_stdio_drain(2000u);
}

/* abort(): flush, then whatever was installed before. Returning lets abort()
 * end the process as it would have. */
static void ps3_stdio_on_abort(int sig)
{
    ps3_stdio_flush_crash();
    if (s_prev_abort && s_prev_abort != SIG_DFL && s_prev_abort != SIG_IGN)
        s_prev_abort(sig);
}

/* A crash: flush what the run printed before it, let the previous filter
 * report, then flush its report too (unless it resolved the exception). */
static LONG WINAPI ps3_stdio_on_crash(EXCEPTION_POINTERS* ep)
{
    ps3_stdio_flush_crash();
    LONG r = s_prev_filter ? s_prev_filter(ep) : EXCEPTION_CONTINUE_SEARCH;
    if (r != EXCEPTION_CONTINUE_EXECUTION) ps3_stdio_flush_crash();
    return r;
}

static unsigned ps3_stdio_env_ms(const char* name, unsigned def)
{
    const char* s = getenv(name);
    if (!s || !*s) return def;
    char* end = NULL;
    unsigned long v = strtoul(s, &end, 10);
    if (*end || v < 1 || v > PS3_STDIO_FLUSH_MS_MAX) {
        fprintf(stderr, "[stdio] %s=%s ignored (1..%u), using %u\n",
                name, s, PS3_STDIO_FLUSH_MS_MAX, def);
        return def;
    }
    return (unsigned)v;
}

void ps3_stdio_init(void)
{
    if (__atomic_exchange_n(&s_init_done, 1, __ATOMIC_ACQ_REL)) return;

    const char* unbuf = getenv("PS3_STDIO_UNBUFFERED");
    if (unbuf && unbuf[0] == '1') {
        setvbuf(stdout, NULL, _IONBF, 0);
        return;
    }

    s_flush_ms = ps3_stdio_env_ms("PS3_STDIO_FLUSH_MS", PS3_STDIO_FLUSH_MS_DEFAULT);
    s_wake = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (!s_wake) { setvbuf(stdout, NULL, _IONBF, 0); return; }

    /* setvbuf on a stream that has been written to: flush first, which is
     * what the C libraries this builds against need to switch modes cleanly
     * (the old _IONBF call here relied on the same). */
    fflush(stdout);
    fflush(stderr);
    ps3_stdio_pipes();
    setvbuf(stdout, s_out_buf, _IOFBF, sizeof s_out_buf);
    setvbuf(stderr, s_err_buf, _IOFBF, sizeof s_err_buf);

    HANDLE t = CreateThread(NULL, 0, ps3_stdio_flusher, NULL, 0, NULL);
    if (!t) {
        setvbuf(stdout, NULL, _IONBF, 0);
        setvbuf(stderr, NULL, _IONBF, 0);
        fprintf(stderr, "[stdio] flush thread failed to start; stdout/stderr unbuffered\n");
        return;
    }
    CloseHandle(t);
    __atomic_store_n(&s_buffered, 1, __ATOMIC_RELEASE);

    ps3_at_leave(ps3_stdio_at_exit);
    void (*prev)(int) = signal(SIGABRT, ps3_stdio_on_abort);
    s_prev_abort = (prev == SIG_ERR) ? NULL : prev;
    s_prev_filter = SetUnhandledExceptionFilter(ps3_stdio_on_crash);

    fprintf(stderr, "[stdio] stdout/stderr buffered (%u KB each), flushed every %u ms"
                    " (PS3_STDIO_UNBUFFERED=1: unbuffered)\n",
            PS3_STDIO_BUF_BYTES / 1024u, s_flush_ms);
}
