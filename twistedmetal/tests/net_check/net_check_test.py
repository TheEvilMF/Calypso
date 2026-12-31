# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Packets of other players without the game: python -I tests/net_check/net_check_test.py [--recomp FOLDER] [--elf FILE]   (needs a lift, src/recomp, and the title's EBOOT.ELF)
net_check_test.cpp says what is looked at. It runs twice: with the check, all has to be right; without it (TM_NET_CHECK=0) the same packets have to break the title's code."""
import argparse
import glob
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TITLE = os.path.normpath(f'{HERE}/../..')
p = argparse.ArgumentParser()
p.add_argument('--recomp', default=f'{TITLE}/src/recomp')
p.add_argument('--elf', default=f'{TITLE}/input/EBOOT.ELF')
p.add_argument('--env', default=os.path.normpath(f'{TITLE}/../tools/env.bat'))
a = p.parse_args()
REAL = '0025C078 0025C144 0025BD48 0021E7F4 0072BDB0 0072BE1C 0072BF74 0072BD60 00739F5C 00739868 007395EC 00739350 007393D8 00728334 00258DD4'.split()
STUB = '0025BD24 0021C1B8 009953B8 002A4CEC 00734190 007236A0'.split()

body, prelude = {}, None
for name in sorted(glob.glob(f'{glob.escape(a.recomp)}/ppu_recomp_*.cpp')):
    with open(name, encoding='latin-1') as f:
        s = re.sub(r'\b(func_[0-9A-F]{8})_lifted\b', r'\1', f.read())      # one with a door of ours in front (18 places): the title's own is looked at here
    prelude = prelude or s[:s.index('\nvoid func_') + 1].replace('#include "ppu_recomp.h"', '')
    for x in REAL:
        i = s.find(f'\nvoid func_{x}(ppu_context* ctx) {{')
        if i >= 0:
            body[x] = s[i:s.index('\n}', i) + 2]
missing = [x for x in REAL if x not in body]
used = {y for t in body.values() for y in re.findall(r'func_([0-9A-F]{8})', t)} - set(REAL) - set(STUB) - {'00962F4C'}
if missing or used:
    sys.exit(f'the lift is not as expected: missing {missing}, more needed {sorted(used)}')
inc = [prelude, *(f'void func_{x}(ppu_context* ctx);' for x in REAL), *(f'static void func_{x}(ppu_context* ctx) {{ ctx->gpr[3] = 0; }}' for x in STUB),
       'static void func_00962F4C(ppu_context* ctx) { memcpy(vm_base + (uint32_t)ctx->gpr[3], vm_base + (uint32_t)ctx->gpr[4], ctx->gpr[5]); }', *body.values()]
with open(f'{a.recomp}/ppu_recomp.h', encoding='latin-1') as f:
    head = f.read()
with open(a.elf, 'rb') as f:
    elf = f.read()
off, count = struct.unpack('>Q', elf[32:40])[0], struct.unpack('>H', elf[56:58])[0]
with tempfile.TemporaryDirectory() as d:
    os.mkdir(f'{d}/recomp')
    with open(f'{d}/recomp/ppu_recomp.h', 'w', encoding='latin-1') as f:
        f.write(head[:head.index('\nvoid func_') + 1])
    with open(f'{d}/lifted.inc', 'w', encoding='latin-1') as f:
        f.write('\n'.join(inc) + '\n')
    with open(f'{d}/image.bin', 'wb') as f:
        for i in range(count):
            kind, _, at, va, _, size, _, _ = struct.unpack('>IIQQQQQQ', elf[off + 56 * i:off + 56 * i + 56])
            if kind == 1 and size and va + size < 0x02000000:
                f.write(struct.pack('<II', va, size) + elf[at:at + size])
    env = dict(x.split('=', 1) for x in subprocess.run(f'"{a.env}" && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in x)
    r = subprocess.run([shutil.which('clang-cl', path=env.get('PATH') or env['Path']), '/nologo', '/O2', '/EHsc', '/std:c++20', '/MD', '-mavx2', '-mfma', '/D_CRT_SECURE_NO_WARNINGS', '/DNOMINMAX', '-Wno-everything', f'/I{d}', f'/I{d}/recomp',
                        f'/I{TITLE}/src', f'/I{TITLE}/../ps3recomp/runtime/ppu', f'{HERE}/net_check_test.cpp', f'/Fo{d}/t.obj', f'/Fe{d}/t.exe'], cwd=d, env=env, capture_output=True, text=True)
    if r.returncode:
        sys.exit((r.stdout + r.stderr)[-6000:])
    r = subprocess.run([f'{d}/t.exe', f'{d}/image.bin'], capture_output=True, text=True, timeout=300)
    print(r.stdout + r.stderr, f'({r.returncode:#x})')
    off_ = subprocess.run([f'{d}/t.exe', f'{d}/image.bin'], capture_output=True, text=True, timeout=300, env={**os.environ, 'TM_NET_CHECK': '0'})
    print('without the check:', (off_.stdout.strip().splitlines() or [''])[-1], f'({off_.returncode:#x})')
    good = r.returncode == 0 and off_.returncode != 0
    print('ALL AS IT SHOULD BE' if good else 'BAD')
    sys.exit(not good)
