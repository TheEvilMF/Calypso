#!/usr/bin/env python3
"""sys_lwcond_t layout and waits in the context-style HLE (runtime/ppu/ppu_sysprx.cpp).

sys_lwcond_t is 8 bytes: +0x00 u32 lwmutex EA, +0x04 u32 lwcond queue id (the
same layout libs/system/sysPrxForUser.h declares as sys_lwcond_t_hle). Builds
the real sys_lwcond_create, the waiters' lists, the signals and sys_lwcond_wait
(pulled verbatim out of ppu_sysprx.cpp) into a small host program over stubbed
guest memory, creates an lwcond, and checks:
  - +0x00 holds the lwmutex EA, +0x04 a nonzero id;
  - nothing is written past the 8-byte structure;
  - sys_lwcond_wait finds the lwmutex the lwcond was created with;
  - a wait nobody signals ends with ETIMEDOUT after the guest's own time, and a
    signal nobody waited for is lost;
  - one signal wakes one of three waiters, signal_all the other two, at normal
    priority (waits for ever) and at the sound's (looks for itself every 10 ms).
Windows only (the waits are events).
"""
import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def extract(src, name):
    m = re.search(r'static void %s\(ppu_context\* ctx\)\s*\{' % name, src)
    assert m, name + ' not found'
    i, depth = m.end(), 1
    while depth:
        depth += {'{': 1, '}': -1}.get(src[i], 0)
        i += 1
    return src[m.start():i]


def between(src, first, last):
    """From the line that starts with `first` to the end of the function whose head is `last`."""
    i = src.index('\n' + first) + 1
    return src[i:src.index(last)] + extract(src, last.split('(')[0].split()[-1])


HARNESS = r'''
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>
static uint8_t mem[0x10000];
static void vm_write32(uint32_t a, uint32_t v) { for (int i = 0; i < 4; i++) mem[a + i] = (uint8_t)(v >> (24 - 8 * i)); }
static uint32_t vm_read32(uint32_t a) { return (uint32_t)mem[a] << 24 | mem[a + 1] << 16 | mem[a + 2] << 8 | mem[a + 3]; }
struct ppu_context { uint64_t gpr[32]; uint32_t thread_id; };
/* The lwmutex side: which one was asked for, and a host mutex in its place. */
#define LWM_OWNER 0x00
#define LWM_RECUR 0x04
static uint32_t s_asked = 0xFFFFFFFFu;
struct LwmSlot { std::mutex m; };
static LwmSlot s_mutex;
static struct LwmSlot* lwm_slot(uint32_t lwmutex) { s_asked = lwmutex; return &s_mutex; }
static void lwm_release(struct LwmSlot* s) { s->m.unlock(); }
static int lwm_acquire(struct LwmSlot* s, uint64_t) { s->m.lock(); return 1; }
static void ppu_thread_note_block(uint64_t) {}
static void short_enter(volatile long* w) { while (_InterlockedExchange(w, 1)) YieldProcessor(); }
static void short_leave(volatile long* w) { _InterlockedExchange(w, 0); }
static long long lwm_now_us(void) { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return (long long)((double)t.QuadPart * 1e6 / (double)f.QuadPart); }
static HANDLE lwm_thread_event(void) { static thread_local HANDLE h = CreateEventW(nullptr, FALSE, FALSE, nullptr); return h; }
%s
%s
static uint64_t wait_for(uint32_t lwc, uint64_t us)
{
    ppu_context c = {}; c.gpr[3] = lwc; c.gpr[4] = us; c.thread_id = 1;
    std::lock_guard<std::mutex> held(s_mutex.m);
    sys_lwcond_wait(&c); return c.gpr[3];
}
static void signal(uint32_t lwc, bool all) { ppu_context c = {}; c.gpr[3] = lwc; std::lock_guard<std::mutex> held(s_mutex.m); if (all) sys_lwcond_signal_all(&c); else sys_lwcond_signal(&c); }
int main() {
    const uint32_t LWC = 0x1000, MTX = 0x2468;
    memset(mem, 0xAA, sizeof mem);
    ppu_context c = {};
    c.gpr[3] = LWC; c.gpr[4] = MTX; c.gpr[5] = 0x3000;
    sys_lwcond_create(&c);
    int fails = 0;
    uint32_t w0 = vm_read32(LWC), w4 = vm_read32(LWC + 4);
    int ok = w0 == MTX && w4 != 0 && w4 != 0xAAAAAAAAu && c.gpr[3] == 0;
    printf("[%%s] create: +0x00 = 0x%%08X (lwmutex 0x%%08X), +0x04 = 0x%%08X (queue id)\n",
           ok ? "PASS" : "FAIL", w0, MTX, w4);
    fails += !ok;
    int guard = 1;
    for (int i = 8; i < 16; i++) guard &= mem[LWC + i] == 0xAA;
    printf("[%%s] create: nothing written past the 8-byte sys_lwcond_t\n", guard ? "PASS" : "FAIL");
    fails += !guard;
    signal(LWC, false);      /* nobody waits: lost */
    long long t0 = lwm_now_us(); uint64_t r = wait_for(LWC, 30000); long long took = lwm_now_us() - t0;
    ok = s_asked == MTX;
    printf("[%%s] wait: uses lwmutex 0x%%08X\n", ok ? "PASS" : "FAIL", s_asked);
    fails += !ok;
    ok = (uint32_t)r == 0x8001000Bu && took >= 29000 && took < 2000000;
    printf("[%%s] wait: nobody signals it: 0x%%08X after %%.1f ms (ETIMEDOUT after 30)\n", ok ? "PASS" : "FAIL", (uint32_t)r, took / 1000.0);
    fails += !ok;
    for (int prio : { THREAD_PRIORITY_NORMAL, THREAD_PRIORITY_TIME_CRITICAL }) {
        volatile long back = 0, wrong = 0; std::vector<std::thread> t;
        for (int i = 0; i < 3; i++) t.emplace_back([&] { SetThreadPriority(GetCurrentThread(), prio); if (wait_for(LWC, 0)) InterlockedIncrement(&wrong); InterlockedIncrement(&back); });
        const auto count = [&](long n) { for (int i = 0; i < 2000 && back < n; i++) Sleep(1); Sleep(40); return back; };
        for (int i = 0; i < 2000; i++) { int n = 0; { std::lock_guard<std::mutex> held(s_mutex.m); for (LwcWaiter* w = lwc_slot(LWC)->head; w; w = w->next) n++; } if (n == 3) break; Sleep(1); }
        signal(LWC, false); const long one = count(1);
        signal(LWC, true); const long three = count(3);
        for (auto& x : t) x.join();
        ok = one == 1 && three == 3 && !wrong;
        printf("[%%s] priority %%d: one signal wakes %%ld of 3, signal_all makes it %%ld, %%ld with a wrong answer\n", ok ? "PASS" : "FAIL", prio, one, three, wrong);
        fails += !ok;
    }
    return fails ? 1 : 0;
}
'''


def main():
    if os.name != 'nt':
        print('SKIP: Windows only')
        return
    cxx = os.environ.get('CXX') or shutil.which('c++') or shutil.which('g++') or shutil.which('clang++')
    if not cxx:
        print('SKIP: no C++ compiler')
        return
    src = (ROOT / 'runtime/ppu/ppu_sysprx.cpp').read_text(encoding='utf-8')
    code = HARNESS % (extract(src, 'sys_lwcond_create'), between(src, 'struct LwcWaiter {', 'static void sys_lwcond_wait(ppu_context* ctx)'))
    with tempfile.TemporaryDirectory() as tmp:
        c = Path(tmp) / 't.cpp'
        exe = Path(tmp) / 't.exe'
        c.write_text(code, encoding='utf-8')
        r = subprocess.run([cxx, '-std=c++17', '-O1', '-w', str(c), '-o', str(exe)], capture_output=True, text=True)
        if r.returncode:
            print(r.stderr[-2000:])
            raise SystemExit('FAIL: harness did not compile')
        r = subprocess.run([str(exe)], capture_output=True, text=True)
        print(r.stdout, end='')
        if r.returncode:
            raise SystemExit('FAIL: sys_lwcond_t layout')
    print('PASS: sys_lwcond_t is +0x00 lwmutex EA, +0x04 queue id; its waits')


if __name__ == '__main__':
    main()
