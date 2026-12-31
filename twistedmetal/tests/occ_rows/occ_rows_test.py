#!/usr/bin/env python3
# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The native rows (src/spu_native/tm_occ_rows.h) against the loops of the occlusion jobs themselves: every register and the picture.
Cuts the five loops out of src/spu_gen/job_*, builds each once with the calls and once without, and feeds both the same rows, ordinary and wild.

    python tests/occ_rows/occ_rows_test.py [folder for the program]      (clang-cl on the path or in tools/env.bat)
"""
import os, re, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); TM = os.path.dirname(os.path.dirname(HERE)); ROOT = os.path.dirname(TM)
sys.path.insert(0, os.path.join(TM, 'tools')); sys.argv, args = sys.argv[:1], sys.argv[1:]
import occ_rows
fns, names = [], []
for job, (addrs, kind) in occ_rows.JOBS.items():
    src = open(os.path.join(TM, 'src', 'spu_gen', job, 'spu_regions.c'), encoding='utf-8', newline='').read().replace('\r\n', '\n')
    for a in addrs:
        i = src.find(f'\nL_{a}: SPR_BLOCK'); j = src.find('  }\n', src.find(f'goto L_{a};', i)) + 4
        loop = src[i:j]
        for native in (0, 1):
            regs = sorted({int(m) for m in re.findall(r'\br(\d+)\b', loop)})
            s9 = 's9' in loop; fn = f'f{len(names)}'; names.append(f'{job} {a} {kind}')
            call = occ_rows.call(kind, loop) if native else ''
            fns.append(f'static __attribute__((noinline)) void {fn}(uint8_t* ls, V* g, uint32_t s6, uint32_t* at)\n{{\n    V ' + ', '.join(f'r{r} = g[{r}]' for r in regs) + ';\n'
                       + ('    uint32_t s9 = spr_w0(g[9]);\n' if s9 else '') + call + loop + ''.join(f'    g[{r}] = r{r};\n' for r in regs) + ('    g[9] = spr_splat(s9);\n' if s9 else '') + '    *at = s6;\n}\n')
main = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../../src/spu_native/tm_occ_rows.h"
#ifndef TM_OCC_ROWS
#error no native rows
#endif
static uint32_t s_rows, s_try; int tm_occ_rows_on(void) { s_rows++; return 1; }
int tm_ab_phase(void) { return 1; }
%s
typedef void (*fn_t)(uint8_t*, V*, uint32_t, uint32_t*);
static const fn_t F[] = { %s }; static const char* N[] = { %s };
static uint8_t A[0x40000], B[0x40000];
static uint32_t seed = 7; static uint32_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static float rf(float lo, float hi) { return lo + (hi - lo) * (float)(rnd() & 0xFFFFFF) / 16777215.0f; }
int main(void)
{
    const uint32_t old = _mm_getcsr(); long bad = 0;
    for (int k = 0; k < (int)(sizeof F / sizeof *F); k += 2) {
        const int draw = strstr(N[k], "draw") != 0; long rows = 0, b0 = bad; s_rows = 0;
        for (int t = 0; t < 100000; t++) {
            V g[128], h[128]; for (int i = 0; i < 128; i++) g[i] = _mm_set_epi32((int)rnd(), (int)rnd(), (int)rnd(), (int)rnd());
            const int n = 1 + (int)(rnd() %% 60); const int wild = rnd() %% 8 == 0;
            const float w0 = rnd() & 1 ? rf(.05f, 5.f) : rf(1.f, 4000.f), w9 = rnd() & 1 ? rf(.05f, 5.f) : rf(1.f, 4000.f), s = (w9 - w0) / (8.f * (float)n), b = rf(.9f, 1.05f), a = -b * rf(.05f, 1.f);
            V w = spr_i(_mm_setr_ps(w0, w0 + s, w0 + 2 * s, w0 + 3 * s)), st = spr_i(_mm_set1_ps(4 * s)), va = spr_i(_mm_set1_ps(a)), vb = spr_i(_mm_set1_ps(b));
            if (wild) { const uint32_t c = rnd(); V x = _mm_set_epi32((int)rnd(), (int)rnd(), (int)rnd(), (int)rnd()); const int e = (int)(rnd() %% 100) - 50;
                if (c & 1) w = x; if (c & 2) st = _mm_xor_si128(x, _mm_set1_epi32((int)rnd())); if (c & 4) va = _mm_shuffle_epi32(x, 0x39); if (c & 8) vb = _mm_shuffle_epi32(x, 0x4E);
                if (c & 16) { const __m128 m = _mm_castsi128_ps(_mm_set1_epi32((127 + e) << 23)); w = spr_i(_mm_mul_ps(spr_f(w), m)); st = spr_i(_mm_mul_ps(spr_f(st), m)); if (c & 32) va = spr_i(_mm_mul_ps(spr_f(va), m)); } }
            const uint32_t at = 0x3000u + 16u * (rnd() %% 64u); const int off = (int)(rnd() %% 9) - 6;
            for (int i = -8; i < 8 * n + 24; i++) { float d = (a / (w0 + s * (float)i) + b) * 65536.f; int v = rnd() %% 5 == 0 ? (int)(rnd() & 0xFFFF) : (int)d + off - (int)(rnd() %% 24); if (!draw && t %% 3) v = (int)d - 40; v = v < 0 ? 0 : v > 65535 ? 65535 : v;
                A[at + 2 * i] = (uint8_t)(v >> 8); A[at + 2 * i + 1] = (uint8_t)v; }
            memcpy(B + 0x2000, A + 0x2000, 0x4000);
            const V mask = _mm_setr_epi32(0x00010405, 0x08090C0D, 0x10111415, 0x18191C1D), cnt = _mm_setr_epi32(n + 1, (int)rnd(), (int)rnd(), (int)rnd());
            if (draw) { g[9] = w; g[12] = st; g[14] = va; g[13] = vb; g[8] = mask; g[7] = cnt; g[3] = g[11] = spr_ld(A, at); }
            else { g[8] = w; g[11] = st; g[13] = va; g[12] = vb; g[14] = mask; g[9] = cnt; if (rnd() & 3) { g[4] = spr_splat(~0u); g[10] = g[15] = spr_splat(0); } }
            memcpy(h, g, sizeof h); uint32_t x = 0, y = 0;
            spr_csr(SPR_CSR_RZ); F[k](A, g, at, &x); spr_csr(SPR_CSR_RZ); F[k + 1](B, h, at, &y); spr_csr(old);
            rows++; if (x != y || memcmp(g, h, sizeof g) || memcmp(A + 0x2000, B + 0x2000, 0x4000)) { if (bad++ - b0 < 3) { printf("row %%ld of %%s: different (n %%d, wild %%d):", rows, N[k], n, wild); for (int i = 0; i < 128; i++) if (memcmp(g + i, h + i, 16)) printf(" r%%d", i); printf("\n"); } }
        }
        double best[2] = { 1e9, 1e9 }; V g0[128]; for (int i = 0; i < 128; i++) g0[i] = spr_splat(0);
        const V w = spr_i(_mm_setr_ps(20.f, 20.1f, 20.2f, 20.3f)), st = spr_i(_mm_set1_ps(.4f)), va = spr_i(_mm_set1_ps(-.5f)), vb = spr_i(_mm_set1_ps(1.f)), mask = _mm_setr_epi32(0x00010405, 0x08090C0D, 0x10111415, 0x18191C1D);
        if (draw) { g0[9] = w; g0[12] = st; g0[14] = va; g0[13] = vb; g0[8] = mask; g0[7] = spr_splat(48); } else { g0[8] = w; g0[11] = st; g0[13] = va; g0[12] = vb; g0[14] = mask; g0[9] = spr_splat(48); g0[4] = spr_splat(~0u); }
        const long native = s_rows;
        for (int rep = 0; rep < 60; rep++) for (int q = 0; q < 2; q++) { spr_csr(SPR_CSR_RZ); struct timespec c, d; timespec_get(&c, TIME_UTC);
            for (uint32_t i = 0; i < 896; i++) { V g[128]; memcpy(g, g0, sizeof g); uint32_t x; F[k + q](A, g, 0x4000u + 768u * (i %% 224u), &x); }
            timespec_get(&d, TIME_UTC); spr_csr(old); const double v = ((double)(d.tv_sec - c.tv_sec) * 1e9 + (double)(d.tv_nsec - c.tv_nsec)) / (896. * 47.); if (v < best[q]) best[q] = v; }
        printf("%%s: %%ld rows, %%ld by the native code, %%ld different; a round %%.1f -> %%.1f ns\n", N[k], rows, native, bad - b0, best[0], best[1]);
    }
    printf(bad ? "BAD\n" : "OK\n"); return bad != 0;
}
''' % ('\n'.join(fns), ', '.join(f'f{i}' for i in range(len(names))), ', '.join(f'"{n}"' for n in names))
out = args[0] if args else tempfile.mkdtemp(); os.makedirs(out, exist_ok=True)
c = os.path.join(out, 'occ_rows_test.c'); open(c, 'w', newline='\n').write(main.replace('../../src', TM.replace('\\', '/') + '/src'))
bat = os.path.join(out, 'mk.bat')
open(bat, 'w', newline='\r\n').write(f'@echo off\ncall "{ROOT}\\tools\\env.bat" 2>nul\nclang-cl /nologo -w /O2 /std:c17 -march=haswell /clang:-ffp-contract=off -fno-strict-aliasing -I "{ROOT}\\ps3recomp\\include" -I "{ROOT}\\ps3recomp\\runtime\\spu" "{c}" /Fe"{out}\\occ_rows_test.exe" /Fo"{out}\\occ_rows_test.obj"\n'.replace('/', '\\').replace('\\nologo', '/nologo').replace('\\O2', '/O2').replace('\\std', '/std').replace('\\clang:', '/clang:').replace('\\Fe', '/Fe').replace('\\Fo', '/Fo'))
r = subprocess.run(['cmd', '/c', bat], capture_output=True, text=True); print(((r.stdout or '') + (r.stderr or ''))[-3000:])
sys.exit(subprocess.run([os.path.join(out, 'occ_rows_test.exe')]).returncode if r.returncode == 0 else 1)
