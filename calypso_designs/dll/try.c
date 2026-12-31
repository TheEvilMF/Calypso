// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* try.exe <calypso_designs.dll> <file.cdz>: as tm_designs.cpp will use it, and what a damaged file does */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include "calypso_designs.h"
static double ms(void) { LARGE_INTEGER t, f; QueryPerformanceCounter(&t); QueryPerformanceFrequency(&f); return 1000.0 * t.QuadPart / f.QuadPart; }
int main(int c, char** v)
{
    HMODULE m = LoadLibraryA(v[1]); if (!m) { printf("no dll\n"); return 1; }
    cdz_check_fn check = (cdz_check_fn)GetProcAddress(m, "cdz_check"); cdz_pictures_fn pics = (cdz_pictures_fn)GetProcAddress(m, "cdz_pictures"); cdz_free_fn done = (cdz_free_fn)GetProcAddress(m, "cdz_free");
    FILE* f = fopen(v[2], "rb"); fseek(f, 0, SEEK_END); uint32_t n = (uint32_t)ftell(f); rewind(f); uint8_t* d = malloc(n); fread(d, 1, n, f); fclose(f);
    uint16_t veh = 0; uint8_t id[16]; double t = ms(); int r = check(d, n, &veh, id); printf("check %d: vehicle %u, id %02x%02x%02x%02x, %.1f ms\n", r, veh, id[0], id[1], id[2], id[3], ms() - t);
    for (int half = 0; half < 2; half++) { cdz_pics p; t = ms(); r = pics(d, n, half, &p); double e = ms() - t; if (!r) { printf("not read\n"); return 1; } uint32_t s = 0; for (uint32_t i = 0; i < p.colour_len; i += 97) s = s * 31 + p.colour[i]; printf("pictures %d: %u + %u, %u + %u bytes, sum %08x, %.0f ms\n", r, p.w, p.fw, p.colour_len, p.finish_len, s, e); done(&p); }
    d[n / 2] ^= 0xFF; r = check(d, n, &veh, id); cdz_pics p; int q = pics(d, n, 0, &p); printf("one byte changed: check %d (id %02x%02x...), pictures %d\n", r, id[0], id[1], q); if (q) done(&p);
    d[7] = 9; printf("broken head: %d %d, empty: %d, null: %d\n", check(d, n, &veh, id), pics(d, n, 0, &p), check(d, 0, &veh, id), check(0, 5, &veh, id));
    return 0;
}
