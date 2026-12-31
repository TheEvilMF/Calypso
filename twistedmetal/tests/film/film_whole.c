// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* A film's picture is always whole: the decoder's thread writes one picture after another into the title's one texture (vdec_hle.cpp ->
 * rsx_film_picture), the drawing thread takes that texture over at any moment (rsx_live_draw.c, decode_guest_texture_profiled). Both
 * with the real rsx_film.h; every picture is one number, so a mixed one is seen at once.
 *   film_whole.exe [seconds] [pictures a second] [frames a second]      0 = as fast as it goes. LD_FILM_WHOLE=0: the old way, which tears
 * clang-cl /O2 /I ..\..\..\ps3recomp\libs\video film_whole.c winmm.lib */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
typedef uint8_t u8; typedef uint32_t u32; typedef uint64_t u64;
u8* vm_base;
#include "rsx_film.h"
enum { W = 1280, H = 720, LEN = W * H * 4, EA = 0x10000 + 0x880 };      /* not on a page's edge, like the title's */
static volatile LONG g_end, g_shown = 0; static int g_whole; static double g_us;
static double now(void) { LARGE_INTEGER t; QueryPerformanceCounter(&t); return (double)t.QuadPart * g_us; }
static void until(double t) { while (now() < t) if (t - now() > 2000) Sleep(1); else SwitchToThread(); }
static double g_put_max, g_put_sum; static u32 g_put_n;
static DWORD WINAPI decoder(LPVOID rate)
{
    u32* const own = malloc(LEN); double at = now(); const double step = *(double*)rate > 0 ? 1e6 / *(double*)rate : 0;
    for (u32 pic = 1; !g_end; pic++) {
        u32* const to = g_whole ? own : (u32*)(vm_base + EA);
        for (int y = 0; y < H; y++) { for (int x = 0; x < W; x++) to[y * W + x] = pic; if (y % 16 == 0) for (volatile int k = 0; k < 20000; k++) { } }      /* 2 to 4 ms, as the real one */
        const double t = now(); if (g_whole) rsx_film_picture(EA, (const u8*)own, LEN); const double d = now() - t;
        g_put_sum += d; g_put_n++; if (d > g_put_max) g_put_max = d;
        InterlockedExchange(&g_shown, (LONG)pic);
        if (step) until(at += step);
    }
    free(own); return 0;
}
int main(int n, char** a)
{
    const double secs = n > 1 ? atof(a[1]) : 5; double film = n > 2 ? atof(a[2]) : 24; const double fps = n > 3 ? atof(a[3]) : 165;
    LARGE_INTEGER f; QueryPerformanceFrequency(&f); g_us = 1e6 / (double)f.QuadPart; g_whole = film_on();
    vm_base = VirtualAlloc(NULL, 16 << 20, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE); u32* const got = malloc(LEN);
    timeBeginPeriod(1);
    HANDLE th = CreateThread(NULL, 0, decoder, &film, 0, NULL); while (!g_shown) Sleep(1);
    u32 frames = 0, torn = 0, back = 0, late = 0, last = 0, seen = 0; double enter_max = 0, at = now(); const double end = at + secs * 1e6;
    while (now() < end) {
        const u32 before = (u32)g_shown; const u8* src = vm_base + EA; const double t = now();
        const int held = rsx_film_enter(src, LEN); const double d = now() - t; if (d > enter_max) enter_max = d;
        src = rsx_film_src(src); memcpy(got, src, LEN);
        if (held) rsx_film_leave();
        u32 bad = 0; for (u32 i = 1; i < LEN / 4; i++) bad |= got[i] ^ got[0];
        torn += bad != 0; if (!bad) { back += got[0] < last; late += got[0] < before; seen += got[0] != last; last = got[0]; }
        frames++; if (fps > 0) until(at += 1e6 / fps);
    }
    g_end = 1; WaitForSingleObject(th, INFINITE);
    printf("%s: %u pictures handed over, %u frames, TORN %u, back in time %u, older than the last finished one %u, different pictures seen %u, taken in the middle of the writing %u\n"
           "  the drawing thread waited at most %.0f us; handing over took %.0f us, at most %.0f\n",
           g_whole ? "whole" : "OLD WAY", g_put_n, frames, torn, back, late, seen, g_film_during, enter_max, g_put_sum / g_put_n, g_put_max);
    return torn || back || late;
}
