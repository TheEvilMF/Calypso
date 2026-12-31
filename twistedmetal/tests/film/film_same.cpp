// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Do two decoders give the same pictures? Decodes one film of the disc with the game's own vdec_mf.cpp and writes a number for every picture; run it on Windows (Media Foundation) and under
 * Wine (calypso_film.dll) and compare the two files. H.264 is exact: every picture has to be the same, bit for bit.
 *   film_same.exe <film.pam or .avi> <out.txt> [picture to keep] [its .pgm]
 * clang-cl /std:c++20 /O2 /EHsc film_same.cpp ..\..\src\vdec_mf.cpp ..\..\src\tm_ac3.cpp */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern "C" { int tm_vdec_open(int, int, int); void tm_vdec_close(int); int tm_vdec_feed(int, const uint8_t*, uint32_t, int64_t); int tm_vdec_peek(int, const uint8_t**, int*, int*, int64_t*); void tm_vdec_pop(int); }
int main(int n, char** a)
{
    if (n < 3) return 2;
    FILE* f = fopen(a[1], "rb"); if (!f) { printf("no film\n"); return 2; }
    _fseeki64(f, 0, SEEK_END); const long long len = _ftelli64(f); _fseeki64(f, 0, SEEK_SET); uint8_t* const b = (uint8_t*)malloc((size_t)len); if (!b || fread(b, 1, (size_t)len, f) != (size_t)len) return 2; fclose(f);
    long long i = 0; while (i + 4 < len && memcmp(b + i, "movi", 4)) i++; i += 4;
    FILE* o = fopen(a[2], "w"); const int keep = n > 4 ? atoi(a[3]) : 0; const int open = tm_vdec_open(0, 1280, 720); int fed = 0, got = 0; double in = 0; LARGE_INTEGER q, t0, t1; QueryPerformanceFrequency(&q);
    while (i + 8 < len) {
        uint32_t z; memcpy(&z, b + i + 4, 4);
        if (!memcmp(b + i, "LIST", 4)) { i += 12; continue; }
        if (b[i + 2] == 'd' && (b[i + 3] == 'c' || b[i + 3] == 'b') && z && i + 8 + z <= len) {
            QueryPerformanceCounter(&t0); tm_vdec_feed(0, b + i + 8, z, fed++); QueryPerformanceCounter(&t1); in += (double)(t1.QuadPart - t0.QuadPart) * 1000.0 / (double)q.QuadPart;
            const uint8_t* p; int w, h; int64_t pts;
            while (tm_vdec_peek(0, &p, &w, &h, &pts)) {
                uint64_t x = 1469598103934665603ull; for (int k = 0; k < w * h * 3 / 2; k++) x = (x ^ p[k]) * 1099511628211ull;
                fprintf(o, "%d %dx%d %016llx\n", ++got, w, h, (unsigned long long)x);
                if (got == keep) { FILE* g = fopen(a[4], "wb"); if (g) { fprintf(g, "P5 %d %d 255\n", w, h); fwrite(p, 1, (size_t)w * h, g); fclose(g); } }
                fprintf(o, "  given with unit %lld\n", (long long)pts); tm_vdec_pop(0);
            }
        }
        i += 8 + (long long)z + (z & 1);
    }
    fclose(o); tm_vdec_close(0); printf("%s: %d units in, %d pictures out, %.2f ms a unit\n", open ? "decoder" : "BLACK", fed, got, in / (fed ? fed : 1)); return !open;
}
