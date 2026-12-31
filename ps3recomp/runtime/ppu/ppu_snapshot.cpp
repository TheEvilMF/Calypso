// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - a picture of guest memory, and the calls made right after it
 *
 * PPU_SNAP=<file>: when a file <file>.go appears, the title's main thread stops everything at its next call through a
 * pointer, writes guest memory (without video memory, without empty blocks) to <file>.<n>, and for PPU_SNAP_MS milliseconds
 * (default 3000) the first calls of every function that is reached through a pointer are kept with their registers and
 * the stack above them. A test program can then run the title's functions on real data without the title (Twisted Metal:
 * tools/difftest). The file holds the title's data: it is for this machine only, like a memory dump.
 *
 * Layout: snap_header; the memory blocks from 64 KB on; the block list (guest address >> 16, uint32); the calls.
 */
#ifdef _WIN32
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ppu_context.h"
#include "ppu_snapshot.h"

extern "C" uint8_t* vm_base;
extern "C" { volatile int g_ppu_snap = 0; }             /* 0 off, 1 waiting for <file>.go, 2 taking the picture, 3 keeping calls, 4 writing them */

#define N_TGT   (0x01000000u >> 2)
#define PER_TGT 4u
#define MAX_CALLS 65536u
static snap_call* s_calls; static volatile LONG s_n;
static uint8_t* s_seen; static uint32_t* s_last; static uint32_t* s_count;
static char s_file[600]; static DWORD s_main; static ULONGLONG s_end; static int s_shot; static HANDLE s_h; static snap_header s_head;

static struct SnapInit { SnapInit() {
    const char* e = getenv("PPU_SNAP"); if (!e || !*e) return;
    snprintf(s_file, sizeof s_file, "%s", e);
    s_calls = (snap_call*)VirtualAlloc(0, (SIZE_T)MAX_CALLS * sizeof(snap_call), MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    s_seen = (uint8_t*)calloc(N_TGT, 1); s_last = (uint32_t*)calloc(N_TGT, 4); s_count = (uint32_t*)calloc(N_TGT, 4);
    if (s_calls && s_seen && s_last && s_count) g_ppu_snap = 1;
} } s_init;

static void put(const void* p, DWORD n) { DWORD w; WriteFile(s_h, p, n, &w, 0); }

/* nothing in here may take a lock another thread can hold: they are all stopped */
static uint32_t write_blocks(uint32_t* list)
{
    static uint8_t buf[0x10000]; uint32_t n = 0;
    MEMORY_BASIC_INFORMATION m; memset(&m, 0, sizeof m);
    for (uint64_t a = 0x10000; a < 0xFFFF0000ull; a += 0x10000) {
        if (a >= 0xC0000000ull && a < 0xD0000000ull) continue;                   /* video memory */
        int any = 0;
        for (uint64_t p = a; p < a + 0x10000; ) {
            VirtualQuery(vm_base + p, &m, sizeof m);
            const uint64_t end0 = (uint64_t)((uint8_t*)m.BaseAddress - vm_base) + m.RegionSize, end = end0 < a + 0x10000 ? end0 : a + 0x10000;
            const int ok = m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD));
            if (ok) memcpy(buf + (p - a), vm_base + p, (size_t)(end - p)); else memset(buf + (p - a), 0, (size_t)(end - p));
            any |= ok;
            if (!ok && p == a && end0 > a + 0x10000) { a = (end0 & ~0xFFFFull) - 0x10000; any = 0; break; }      /* a long hole */
            p = end;
        }
        if (!any) continue;
        const uint64_t* q = (const uint64_t*)buf; uint32_t i = 0; while (i < 0x2000u && !q[i]) i++;
        if (i == 0x2000u) continue;                                              /* zeros: the reader makes them itself */
        put(buf, 0x10000); list[n++] = (uint32_t)(a >> 16);
    }
    return n;
}

static void take_picture(void)
{
    static HANDLE th[2048]; static uint32_t list[0x10000]; unsigned nt = 0;
    char name[640]; snprintf(name, sizeof name, "%s.%d", s_file, s_shot++);
    s_h = CreateFileA(name, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (s_h == INVALID_HANDLE_VALUE) { fprintf(stderr, "[snap] cannot write %s\n", name); g_ppu_snap = 1; return; }
    fprintf(stderr, "[snap] writing %s\n", name); fflush(stderr);
    memset(&s_head, 0, sizeof s_head); static uint8_t zero[0x10000]; put(zero, 0x10000);
    HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 t; t.dwSize = sizeof t;
    if (Thread32First(sn, &t)) do {
        if (t.th32OwnerProcessID == GetCurrentProcessId() && t.th32ThreadID != GetCurrentThreadId() && nt < 2048u) {
            HANDLE h = OpenThread(THREAD_SUSPEND_RESUME, FALSE, t.th32ThreadID); if (h) th[nt++] = h; }
        t.dwSize = sizeof t;
    } while (Thread32Next(sn, &t));
    CloseHandle(sn);
    for (unsigned i = 0; i < nt; i++) SuspendThread(th[i]);
    s_head.n_blocks = write_blocks(list);
    for (unsigned i = 0; i < nt; i++) { ResumeThread(th[i]); CloseHandle(th[i]); }
    put(list, s_head.n_blocks * 4u);
    s_n = 0; memset(s_seen, 0, N_TGT); memset(s_last, 0, N_TGT * 4u); memset(s_count, 0, N_TGT * 4u);
    const char* ms = getenv("PPU_SNAP_MS"); s_end = GetTickCount64() + (ms ? (unsigned)atoi(ms) : 3000u);
    g_ppu_snap = 3;
}

static void write_calls(void)
{
    Sleep(50);                                                                   /* a call another thread is just keeping */
    const uint32_t n = (uint32_t)s_n < MAX_CALLS ? (uint32_t)s_n : MAX_CALLS;
    for (uint32_t i = 0; i < n; i++) s_calls[i].count = s_count[s_calls[i].addr >> 2];
    for (uint32_t i = 0; i < n; i += 256u) put(s_calls + i, (n - i < 256u ? n - i : 256u) * (DWORD)sizeof(snap_call));
    memcpy(s_head.magic, "PPUSNAP1", 8); s_head.n_calls = n; s_head.call_size = sizeof(snap_call); s_head.ctx_size = sizeof(ppu_context);
    LARGE_INTEGER z; z.QuadPart = 0; SetFilePointerEx(s_h, z, 0, FILE_BEGIN); put(&s_head, sizeof s_head); CloseHandle(s_h);
    fprintf(stderr, "[snap] done: %u MB of memory, %u calls\n", s_head.n_blocks >> 4, n); fflush(stderr);
    g_ppu_snap = 1;
}

extern "C" void ppu_snap_call(ppu_context* ctx, uint32_t target)
{
    if (!s_main) s_main = GetCurrentThreadId();                                  /* the first call of all is the main thread's */
    if (g_ppu_snap == 1) {
        static unsigned k; static ULONGLONG next;
        if (GetCurrentThreadId() != s_main || (++k & 255u)) return;
        const ULONGLONG now = GetTickCount64(); if (now < next) return; next = now + 250u;
        char go[640]; snprintf(go, sizeof go, "%s.go", s_file);
        if (GetFileAttributesA(go) == INVALID_FILE_ATTRIBUTES) return;
        DeleteFileA(go); g_ppu_snap = 2; take_picture();
    }
    if (g_ppu_snap != 3) return;
    if (GetCurrentThreadId() == s_main && GetTickCount64() >= s_end) { g_ppu_snap = 4; write_calls(); return; }
    const uint32_t i = target >> 2; if ((target & 3u) || i >= N_TGT) return;
    s_count[i]++;
    const uint32_t key = (uint32_t)ctx->gpr[3] ^ (uint32_t)ctx->gpr[4] * 31u;
    if (s_seen[i] >= PER_TGT || (s_seen[i] && s_last[i] == key)) return;
    s_seen[i]++; s_last[i] = key;
    const LONG at = InterlockedIncrement(&s_n) - 1; if ((uint32_t)at >= MAX_CALLS) return;
    snap_call* r = &s_calls[at]; r->addr = target; r->ctx = *ctx;
    const uint32_t sp = (uint32_t)ctx->gpr[1] & ~15u; uint32_t len = SNAP_STACK;
    MEMORY_BASIC_INFORMATION m;
    while (len && (!VirtualQuery(vm_base + sp + len - 1u, &m, sizeof m) || m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)))) len -= 256u;
    r->n_stack = len; memcpy(r->stack, vm_base + sp, len);
}
#else
extern "C" { volatile int g_ppu_snap = 0; }
#endif
