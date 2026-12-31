# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The landing pad of the five sound programs, without the game: python -I tests/landing/landing_test.py [folder with spu_gen] [folder with the .elf] [folder for the objects]   (three minutes)

Builds landing_test.c with each program's lifted code and the runtime of this tree and runs it with the pad, without it, and with
SPU_LANDING_DROP. Without the pad an assertion has to stay for ever (that is the fault); with it every job has to come back clean.
"""
import collections
import concurrent.futures
import contextlib
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TITLE = os.path.normpath(f'{HERE}/../..')
RT = os.path.normpath(f'{TITLE}/../ps3recomp/runtime')
GEN = sys.argv[1] if len(sys.argv) > 1 else f'{TITLE}/src/spu_gen'
ELF = sys.argv[2] if len(sys.argv) > 2 else f'{TITLE}/meta/spu'
KEEP = sys.argv[3] if len(sys.argv) > 3 else None       # a folder that exists: the programs' objects are used again
IMAGES = {7: '0006_at_00E48E80', 8: '0007_at_00E5DB80', 9: '0008_at_00E7F500', 10: '0009_at_00E9CA80', 11: '0010_at_00EB7100'}
CLANG = shutil.which('clang') or r'C:\Program Files\LLVM\bin\clang.exe'
FLAGS = ['-std=gnu17', '-O1', '-w', '-mavx2', '-mfma', '-D_CRT_SECURE_NO_WARNINGS', f'-I{RT}/../include', f'-I{RT}/spu', f'-I{RT}/platform']
STUB = '''#include "spu_context.h"
int tm_audio_regions_on(const char* img, unsigned addr) { (void)img; (void)addr; return 1; }
volatile uint32_t g_barrier_sync_watch; uint32_t g_spu_image_ls_start[256], g_spu_image_span[256], g_spu_image_src_ea[256], g_ydkj_last_taskset_ea;
int spurs_ef_set_from_spu(uint32_t a, uint32_t b) { (void)a; (void)b; return 0; }
unsigned short ps3_backtrace(unsigned long skip, unsigned long count, void** frames, unsigned long* hash) { (void)skip; (void)count; (void)frames; (void)hash; return 0; }
'''
bad = 0


def say(ok, what):
    global bad
    bad += not ok
    print('ok  ' if ok else 'BAD ', what, flush=True)


def assertion(path):
    """The function with a `stopd` that most places call."""
    b = open(path, 'rb').read()
    be = lambda o: int.from_bytes(b[o:o + 4], 'big')
    calls, stops = collections.Counter(), []
    for k in range(0, be(be(0x1C) + 0x10), 4):
        w, pc = be(0x80 + k), 0x4000 + k
        if w >> 23 == 0x66:
            i = w >> 7 & 0xFFFF
            calls[pc + (i - ((i & 0x8000) << 1)) * 4 & 0x3FFFF] += 1
        if w >> 21 == 0x140:
            stops.append(pc)
    return max((max((c for c in calls if c <= s), default=0) for s in stops), key=lambda f: calls[f])


def main():
    env = {**os.environ, 'PATH': r'C:\Program Files\LLVM\bin;' + os.environ['PATH']}
    with contextlib.nullcontext(KEEP) if KEEP else tempfile.TemporaryDirectory() as t:
        open(f'{t}/stub.c', 'w').write(STUB)
        jobs = [(f'{RT}/spu/{u}.c', u, []) for u in ('spu_channels', 'spu_drain', 'spu_lockstep', 'spu_coherency', 'spu_workload', 'spurs_policy', 'spurs_job',
                                                     'spu_tsp_weak', 'spu_vm_pagemap', 'spurs_policy_blob_weak', 'spu_interp')]
        jobs += [(f'{RT}/platform/win32_compat.c', 'win32', []), (f'{HERE}/landing_test.c', 'test', []), (f'{t}/stub.c', 'stub', []),
                 (f'{RT}/spu/tests/test_runtime_stubs.c', 'rt', [f'-I{t}'])]
        open(f'{t}/spu_recomp.h', 'w').write('#include "spu_context.h"\n')
        registry = open(f'{TITLE}/src/gen/spu_workloads.c').read()
        for n, name in IMAGES.items():
            d = f'{GEN}/spu_{name}'
            jobs += [(f'{d}/spu_recomp.c', f'code{n}', [])] + ([(f'{d}/spu_regions.c', f'regions{n}', ['-frounding-math'])] if os.path.exists(f'{d}/spu_regions.c') else [])
        # the table of the five programs, as the script wrote it (without the other images)
        keep = [l for l in registry.splitlines() if not re.search(r'^ +spu_begin_image\((?!0\)|7\)|8\)|9\)|10\)|11\))|_img\(0x\w+, \w+, (?!7,|8,|9,|10,|11,)', l)]
        keep = [l for l in keep if not (l.startswith('extern void spu_00') and not any(n in l for n in IMAGES.values()))]
        open(f'{t}/registry.c', 'w').write('\n'.join(keep))
        jobs.append((f'{t}/registry.c', 'registry', []))

        def cc(j):
            o = f'{t}/{j[1]}.o'
            if KEEP and os.path.exists(o) and j[1].startswith(('code', 'regions')) and os.path.getmtime(o) > os.path.getmtime(j[0]):
                return None
            r = subprocess.run([CLANG, *FLAGS, *j[2], '-c', j[0], '-o', f'{t}/{j[1]}.o'], env=env, capture_output=True, text=True)
            return r.returncode and f'{j[0]}: {r.stderr[-1500:]}'
        with concurrent.futures.ThreadPoolExecutor(6) as ex:
            wrong = [e for e in ex.map(cc, jobs) if e]
        if not wrong:
            r = subprocess.run([CLANG, *[f'{t}/{j[1]}.o' for j in jobs], '-o', f'{t}/landing.exe'], env=env, capture_output=True, text=True)
            wrong = [r.stderr[-3000:]] if r.returncode else []
        if wrong:
            print('\n'.join(wrong))
            return 2

        def run(n, what, count, **e):
            p = f'{ELF}/spu_{IMAGES[n]}.elf'
            r = subprocess.run([f'{t}/landing.exe', str(n), p, hex(assertion(p)), what, str(count)], env={**env, **e}, cwd=t, capture_output=True, text=True, errors='replace', timeout=60)
            m = re.search(r'RESULT done=(\d+) jobs=(\d+) wrong=(\d+) texts=(\d+) ended=(\d+) pc=(\w+) us=(\S+)', r.stdout)
            return (dict(zip(('done', 'jobs', 'wrong', 'texts', 'ended'), map(int, m.groups()[:5]))) if m else {}, r.stdout.strip()[-300:], r.stderr)
        for n, name in IMAGES.items():
            print(f'image {n}, {name}')
            for what in 'crt', 'deep', 'halt', 'refused':
                x, line, err = run(n, what, 300)
                say(x.get('done') == 1 and x.get('jobs') == 300 and not x.get('wrong') and '[spu-landing]' in err, f'{what}: {line}')
            x, line, _ = run(n, 'finish', 300)
            say(x.get('done') == 1 and x.get('jobs') == 300 and not x.get('wrong'), f'no assertion: {line}')
            x, line, err = run(n, 'finish', 300, SPU_LANDING_DROP='3')
            say(x.get('done') == 1 and x.get('jobs') == 300 and not x.get('wrong'), f'every third dropped: {line} ({err.count("SPU_LANDING_DROP")} drops in the log)')
            x, line, _ = run(n, 'deep', 300, SPU_LANDING='0')
            say(x.get('jobs') == 0, f'without the pad an assertion stays for ever: {line}')
    print('all right' if not bad else f'{bad} wrong')
    return bad != 0


sys.exit(main())
