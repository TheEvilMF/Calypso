# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The messages of a session with 18 drivers, without the game: python -I tests/eighteen_net/eighteen_net_test.py [--recomp FOLDER] [--elf FILE]
Needs a lift with the groups of tools/eighteen.txt in it (src/recomp). eighteen_net_test.cpp says what is looked at; src/tm_eighteen_net.cpp is compiled as it is."""
import argparse, glob, json, os, re, shutil, struct, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TITLE = os.path.normpath(f'{HERE}/../..')
p = argparse.ArgumentParser()
p.add_argument('--recomp', default=f'{TITLE}/src/recomp')
p.add_argument('--elf', default=f'{TITLE}/input/EBOOT.ELF')
p.add_argument('--env', default=os.path.normpath(f'{TITLE}/../tools/env.bat'))
p.add_argument('--keep', default='')
a = p.parse_args()

with open(a.elf, 'rb') as f:
    elf = f.read()
off, count = struct.unpack('>Q', elf[32:40])[0], struct.unpack('>H', elf[56:58])[0]
image = [(va, elf[at:at + size]) for kind, _, at, va, _, size, _, _ in (struct.unpack('>IIQQQQQQ', elf[off + 56 * i:off + 56 * i + 56]) for i in range(count)) if kind == 1 and size and va + size < 0x02000000]


def word(x):
    return next(struct.unpack_from('>I', b, x - va)[0] for va, b in image if va <= x < va + len(b))


READERS = [word(0x00F11898 + 8 * c) for c in range(0xA0)]      # the title's table of handlers, by message
with open(f'{HERE}/writers.txt') as f:
    WRITERS = [(int(x[0]), int(x[1], 16), x[2]) for x in (line.split() for line in f) if x]
REAL = sorted({*READERS, *(w[1] for w in WRITERS), 0x25D2CC, 0x25C794, 0x258DD4, 0x261700, 0x26187C, 0x29C140, 0x269568, 0x2B72E0, 0x25C6C8, 0x25C39C, 0x29C4D4})
WANTED = set(REAL)
body, prelude = {}, None
nobody, callers = set(), 0      # 00269568 (message 82, frozen or free): the number its callers give for nobody
for name in sorted(glob.glob(f'{glob.escape(a.recomp)}/ppu_recomp_*.cpp')):
    with open(name, encoding='latin-1') as f:
        s = f.read()
    prelude = prelude or s[:s.index('\nvoid func_') + 1].replace('#include "ppu_recomp.h"', '')
    for m in re.finditer(r'func_00269568\(ctx\);', s):
        callers += 1
        near = s[s.rindex('\nvoid func_', 0, m.start()):m.start()].splitlines()[-60:]
        for r in (9, 10):
            w = [x for x in near if re.search(r'ctx->gpr\[%d\] = ' % r, x)]
            nobody |= {int(y[1], 0) for x in w[-2:] if (y := re.search(r'= \(int64_t\)\(int32_t\)\((0x[0-9A-Fa-f]+|\d+)\);', x))}
    for m in re.finditer(r'\nvoid func_([0-9A-F]{8})(_lifted)?\(ppu_context\* ctx\) \{', s):
        if int(m[1], 16) in WANTED:
            body[m[1] + (m[2] or '')] = s[m.start():s.index('\n}', m.start()) + 2]
with open(f'{TITLE}/src/tm_eighteen_net.cpp', encoding='utf-8') as f:
    ours = set(re.findall(r'^DOOR\(([0-9A-F]{8})\)', src := f.read(), re.M)) | {y for x in re.findall(r'^TEAM_MESSAGE\((\w+), (\w+)', src, re.M) for y in x}
missing = [f'{x:08X}' for x in REAL if f'{x:08X}' not in body and f'{x:08X}_lifted' not in body]
if missing or [x for x in ours if x + '_lifted' not in body]:
    sys.exit(f'the lift is not as expected: missing {missing}; ours without a door: {sorted(x for x in ours if x + "_lifted" not in body)}')
others = {x[:8] for x in body if x.endswith('_lifted')} - ours      # doors of other parts of the port: straight through
text = '\n'.join(body.values())
called = {y for y in re.findall(r'func_([0-9A-F]{8})\b', text)} - {x[:8] for x in body} - ours
hooks = set(re.findall(r'\bvoid (tm_\w+)\(ppu_context\*\);', text)) - set(re.findall(r'void (tm_\w+)\(', src))
inc = [prelude, 'static void stub(uint32_t a, ppu_context* c);', *(f'void func_{x}(ppu_context* ctx);' for x in sorted({*body, *ours})), *(f'static void func_{x}(ppu_context* c) {{ stub(0x{x}u, c); }}' for x in sorted(called)),
       *(f'void func_{x}_lifted(ppu_context* ctx); void func_{x}(ppu_context* c) {{ func_{x}_lifted(c); }}' for x in sorted(others)),
       *(f'void {x}(ppu_context*) {{}}' for x in sorted(hooks)), text]
inc.append('static const struct { uint32_t a; void (*f)(ppu_context*); } REALS[] = {' + ', '.join(f'{{ 0x{x[:8]}u, func_{x[:8]} }}' for x in sorted({y[:8] for y in body})) + ' };')
inc.append('static const struct { uint32_t code, a; int reliable; } WRITERS[] = {' + ', '.join(f'{{ {c}, 0x{w:08X}u, {int(k == "reliable")} }}' for c, w, k in WRITERS) + ' };')
with open(f'{HERE}/moved.txt') as f:
    inc.append('static const uint32_t MOVED[][2] = {' + ', '.join('{ 0x%su, 0x%su }' % tuple(x.split()) for x in f if x.strip()) + ' };')      # the title's tables that have moved
print(f'00269568: {callers} calls, for nobody they say {sorted(map(hex, nobody))}')
inc.append('static const std::vector<uint32_t> NOBODY_SAID = {' + ', '.join(f'0x{x:X}u' for x in sorted(nobody)) + ' };')
inc.append('static const uint32_t READERS[] = {' + ', '.join(f'0x{r:08X}u' for r in READERS) + ' };')
with open(f'{a.recomp}/ppu_recomp.h', encoding='latin-1') as f:
    head = f.read()
with tempfile.TemporaryDirectory() as d:
    d = a.keep or d
    os.makedirs(f'{d}/recomp', exist_ok=True)
    with open(f'{d}/recomp/ppu_recomp.h', 'w', encoding='latin-1') as f:
        f.write(head[:head.index('\nvoid func_') + 1])
    with open(f'{d}/lifted.inc', 'w', encoding='latin-1') as f:
        f.write('\n'.join(inc) + '\n')
    with open(f'{d}/image.bin', 'wb') as f:
        for va, b in image:
            f.write(struct.pack('<II', va, len(b)) + b)
    env = dict(x.split('=', 1) for x in subprocess.run(f'"{a.env}" && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in x)
    r = subprocess.run([shutil.which('clang-cl', path=env.get('PATH') or env['Path']), '/nologo', '/O1', '/EHa', '/std:c++20', '/MD', '-mavx2', '-mfma', '/D_CRT_SECURE_NO_WARNINGS', '/DNOMINMAX', '-Wno-everything', '/DTM_E18_DOORS=3', f'/I{d}', f'/I{d}/recomp',
                        f'/I{TITLE}/src', f'/I{TITLE}/../ps3recomp/runtime/ppu', f'/I{TITLE}/../ps3recomp/libs/video', f'{HERE}/eighteen_net_test.cpp', f'/Fo{d}/t.obj', f'/Fe{d}/t.exe'], cwd=d, env=env, capture_output=True, text=True)
    if r.returncode:
        sys.exit((r.stdout + r.stderr)[:7000])
    r = subprocess.run([f'{d}/t.exe', f'{d}/image.bin'], capture_output=True, text=True, timeout=900)
    print(r.stdout + r.stderr[-3000:])
    print('ALL AS IT SHOULD BE' if r.returncode == 0 else f'BAD ({r.returncode:#x})')
    sys.exit(r.returncode != 0)
