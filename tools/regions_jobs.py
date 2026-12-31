#!/usr/bin/env python3
# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Compile the lifted SPURS job programs a second time as SPU regions.

For every src/spu_gen/job_<fp> (and the embedded images named on the command
line) this runs ps3recomp's spu_regions.py -- whole SPU functions as C
functions with the registers in locals and host single-precision arithmetic --
writes spu_regions.c beside the lifted spu_recomp.c, and hooks each region into
the lifted function at the same address (the lifted code stays as the fallback;
PS3_SPU_REGIONS=0 turns the regions off at run time).

    python tools/regions_jobs.py            # all job_* images
"""
import glob, json, os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TM = os.path.join(ROOT, 'twistedmetal')
TOOL = os.path.join(ROOT, 'ps3recomp', 'tools', 'spu_regions.py')


# Entries the call scan cannot see (code reached through pointers), by job. 36DB is the busiest job of a
# match -- 6 workers at 20% each -- and all of that was in the lifted form of the code from 0xB2B8 on.
EXTRA_FUNCS = {
    'job_36DBDE8DC251D8C4': 'A750,ADA8,B2B8',
}


# Regions with a native version (twistedmetal/src/spu_native): the function asked first. It answers 1 (done),
# 0 (the region runs) or 2 (the region runs, then <name>_check looks at what it did).
NATIVE = {
    'job_36DBDE8DC251D8C4': {'0B2B8': 'tm_edge_cull'},
}


def apply_native(out, prefix, table):
    src = open(out, encoding='utf-8', errors='surrogateescape', newline='').read()
    n = 0
    for addr, fn in table.items():
        head = f"int {prefix}region_hook_{addr}(spu_context* ctx) {{"
        i = src.find(head)                                   # the AVX2 build's hook; the empty one comes after it
        j = src.find('}', src.find('return 1;', i)) if i >= 0 else -1
        if j < 0 or fn in src[i:j]:
            continue
        body = src[i + len(head):j]
        k = body.rfind('    return 1;')
        body = (f" int {fn}_hook(spu_context*); void {fn}_check(spu_context*);\n"
                f"    const int native = {fn}_hook(ctx); if (native == 1) return 1;" + body[:k] +
                f"    if (native == 2) {fn}_check(ctx);\n" + body[k:])
        src = src[:i] + head + body + src[j:]
        n += 1
    open(out, 'w', encoding='utf-8', errors='surrogateescape', newline='').write(src)
    return n


def apply_hooks(srcc, prefix, hooks):
    src = open(srcc, encoding='utf-8', errors='surrogateescape', newline='').read()
    nl = '\r\n' if '\r\n' in src[:4000] else '\n'
    n = 0
    for addr, fn in hooks:
        head = f"void {prefix}spu_func_{addr:08X}(spu_context* ctx) {{{nl}"
        call = f"        if ({fn}(ctx)) return;   /* region hook */{nl}"
        i = src.find(head)
        if i < 0 or src.startswith(call, i + len(head)):
            continue
        src = src[:i] + f"int {fn}(spu_context* ctx);{nl}" + head + call + src[i + len(head):]
        n += 1
    open(srcc, 'w', encoding='utf-8', errors='surrogateescape', newline='').write(src)
    return n


def main():
    total = 0
    # The job programs, and the audio mixer: its policy module and the five
    # ELFs it runs (spu_0006..spu_0010 of the EBOOT), which are DSP loops too.
    # TM_REGIONS_AUDIO=1 adds them. Off by default: with their regions hooked
    # the mixer stops (no sound, and the game waits on it before a match) --
    # not yet understood, so the job programs alone get regions.
    audio = os.environ.get('TM_REGIONS_AUDIO') == '1'
    dirs = sorted(glob.glob(os.path.join(glob.escape(TM), 'src', 'spu_gen', 'job_*')) +
                  (glob.glob(os.path.join(glob.escape(TM), 'src', 'spu_gen', 'pm_*')) if audio else []) +
                  [d for d in glob.glob(os.path.join(glob.escape(TM), 'src', 'spu_gen', 'spu_00*'))
                   if audio and os.path.basename(d)[:8] in ('spu_0006', 'spu_0007', 'spu_0008', 'spu_0009', 'spu_0010')])
    for d in dirs:
        name = os.path.basename(d)
        elf = os.path.join(TM, 'meta', 'spu' if name.startswith('spu_') else 'jobelf', name + '.elf')
        srcc = os.path.join(d, 'spu_recomp.c')
        if not (os.path.exists(elf) and os.path.exists(srcc)):
            print(name, 'skipped (no ELF or lifted source)')
            continue
        prefix = name + '_'
        out, rep = os.path.join(d, 'spu_regions.c'), os.path.join(d, 'spu_regions.json')
        # A dumped job binary is one blob (code, .rodata, .data, .bss): nothing in it
        # may be folded as a constant (see SPU_REGIONS_RO_END in spu_regions.py).
        env = dict(os.environ, SPU_REGIONS_RO_END='0')
        cmd = [sys.executable, '-X', 'utf8', TOOL, elf, '--symbol-prefix', prefix, '--output', out, '--report', rep]
        if name in EXTRA_FUNCS:
            cmd += ['--extra-funcs', EXTRA_FUNCS[name]]
        r = subprocess.run(cmd, capture_output=True, text=True, encoding='utf-8', errors='replace', env=env)
        if r.returncode != 0:
            print(name, 'FAILED:', (r.stderr or r.stdout).strip().splitlines()[-1][:200])
            continue
        if name in NATIVE:
            print(name, 'native versions hooked in:', apply_native(out, prefix, NATIVE[name]))
        src = open(srcc, encoding='utf-8', errors='surrogateescape').read()
        fns = json.load(open(rep))['functions']
        hooks = [(int(a, 16), f"{prefix}region_hook_{a}") for a in fns
                 if f"void {prefix}spu_func_{int(a, 16):08X}(spu_context* ctx) {{" in src]
        n = apply_hooks(srcc, prefix, hooks)
        total += len(hooks)
        print(f"{name}: {len(fns)} region functions, {len(hooks)} hooked ({n} new)")
    print('total hooked region functions:', total)
    subprocess.run([sys.executable, '-X', 'utf8', os.path.join(TM, 'tools', 'occ_rows.py'), TM])    # native rows in the occlusion jobs' pixel loops


if __name__ == '__main__':
    main()
