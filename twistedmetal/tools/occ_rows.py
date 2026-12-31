#!/usr/bin/env python3
# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Puts the calls of src/spu_native/tm_occ_rows.h in front of the pixel loops of the occlusion jobs' regions (src/spu_gen/job_*).

CMakeLists.txt runs it at every configure; a file that has the calls already stays as it is. A loop that does not look
as expected is left alone, and said so: the job then runs as before.

    python tools/occ_rows.py [<twistedmetal folder>]
"""
import os, re, sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
JOBS = {'job_56170BA0CB0F6E31': (('00E70', '01578', '01A40'), 'draw'),
        'job_6BA1F6CD43D6005F': (('00800',), 'test'), 'job_FD1877A6E25051E0': (('00800',), 'test')}
INCLUDE = '#include "../../spu_native/tm_occ_rows.h"\n'
# what the loop must say for our registers to be its own
LOOKS = {'draw': (r'spr_st\(ls, s6, r3\)', r'spr_fa\((?:r9, r12|r12, r9)\)', r'spr_frest\(r9\)', r'spr_ai\(r7, -1\)', r'spr_fma\(r14, t\d+, r13\)', r'spr_shufb\(t\d+, t\d+, r8\)',
                  r'r3 = t\d+;', r's6 = t\d+;', r'r9 = t\d+;', r'r11 = t\d+;'),
         'test': (r'spr_fa\(r8, r11\)', r'spr_frest\(r8\)', r'spr_clgth\(r10, r4\)', r'spr_or\(r15, t\d+\)', r'spr_fma\(r13, t\d+, r12\)', r'spr_shufb\(t\d+, t\d+, r14\)',
                  r'r4 = t\d+;', r's6 = t\d+;', r'r8 = t\d+;', r'r10 = t\d+;', r'r15 = t\d+;')}


def call(kind, loop):
    if kind == 'draw':
        left, less = 'spr_w0(r7)', 'r7 = _mm_sub_epi32(r7, _mm_set1_epi32((int)tm_n));'
        what = 'tm_occ_draw(ls, &s6, %s, &r3, &r9, r12, r14, r13, r8)'
    else:
        whole = re.search(r'spr_ai\(r9, -1\)', loop)
        if not whole and not re.search(r'\(s9 \+ 0xFFFFFFFFu\)', loop):
            return None
        left, less = ('spr_w0(r9)', 'r9 = _mm_sub_epi32(r9, _mm_set1_epi32((int)tm_n));') if whole else ('s9', 's9 -= tm_n;')
        what = 'tm_occ_test(ls, &s6, %s, &r4, &r10, &r15, &r8, r11, r13, r12, r14)'
    return ('#ifdef TM_OCC_ROWS   /* native rows: tools/occ_rows.py */\n    { const uint32_t tm_n = ' + what % left + '; ' + less + ' }\n#endif\n')


def patch(src, addrs, kind):
    done, bad = 0, []
    for a in addrs:
        head = f'\nL_{a}: SPR_BLOCK(0x{a});\n'
        i = src.find(head)
        j = src.find(f'goto L_{a};', i) if i >= 0 else -1
        loop = src[i:j] if j > 0 else ''
        if src[:i + 1].endswith('#endif\n') and 'native rows' in src[max(0, i - 400):i + 1]:
            continue
        text = call(kind, loop) if loop and src.count(f'goto L_{a};') == 1 and loop.count('\nL_') == 1 and all(re.search(p, loop) for p in LOOKS[kind]) else None
        if not text:
            bad.append(a)
            continue
        src = src[:i + 1] + text + src[i + 1:]
        done += 1
    if done and INCLUDE not in src:
        k = src.find('#include "spu_region.h"\n')
        src = src[:k] + INCLUDE + src[k:]
    return src, done, bad


def main():
    for job, (addrs, kind) in JOBS.items():
        f = os.path.join(ROOT, 'src', 'spu_gen', job, 'spu_regions.c')
        if not os.path.exists(f):
            continue
        old = open(f, encoding='utf-8', errors='surrogateescape', newline='').read()
        src, done, bad = patch(old.replace('\r\n', '\n'), addrs, kind)
        if bad:
            print(f'{job}: the loop at {", ".join(bad)} looks different, left as it is')
        if done:
            open(f, 'w', encoding='utf-8', errors='surrogateescape', newline='').write(src)
            print(f'{job}: {done} pixel loop(s) with native rows')


if __name__ == '__main__':
    main()
