# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The sides of the bots without the game: python -I tests/bots/bots_test.py [--lift FOLDER] [--source tm_bots.cpp]   (half a minute; needs a lift)

bots_test.cpp plays rooms and matches on the title's own functions (who gets which side, how many of a side are left, is it over, the lives of a side, who is hunted, who wins and in which order), cut out of the
lifted code, with src/tm_bots.cpp around them as in the program. What they call besides is a stand-in that returns 0 or what bots_test.cpp says.
--lift: a lift of another tree (src/recomp); --source: another tm_bots.cpp, to see the same points fail with it."""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TITLE = os.path.normpath(f'{HERE}/../..')
sys.path.insert(0, f'{TITLE}/tools')
import post_lift  # noqa: E402

REAL = 0x2C93E4, 0x2C40F0, 0x2B8F58, 0x2B8E00, 0x2B8DE8, 0x2B8E6C, 0x2B8E24, 0x2B8DC4, 0x2B8140, 0x2B8D20, 0x2A4CEC, 0x0D9D90, 0x0D9D48, 0x0D446C, 0x298094, 0x298020, \
    0x2A92C4, 0x2A9064, 0x2B8CA0, 0x295E1C, 0x2B0430, 0x2B0788, 0x2B0BE0, 0x2B0F20, 0x2C3968, \
    0x296530, 0x29677C, 0x2971E0, 0x297DB8, 0x2988A0, 0x298A58, 0x298B74, 0x299250, 0x29C1E8, 0x2A2AF8, 0x2A2E98, 0x2A2EE4, 0x2A30E4, 0x2A3198, 0x2A31A0, 0x2A3254, 0x2A3650, 0x2A36A4, 0x2A36D8, 0x2A37E0, 0x2A3A24, 0x2A3CD0, 0x2B27D4      # points, order, winner
a = argparse.ArgumentParser(); a.add_argument('--lift', default=f'{TITLE}/src/recomp'); a.add_argument('--source', default=f'{TITLE}/src/tm_bots.cpp'); a = a.parse_args()
with open(a.source, encoding='utf8') as f:
    ours = f.read()
ours = ('#define AI_HUNTS\n' if 'func_005129C0' in ours else '') + ('#define WINNER\n' if 'func_00298B74' in ours else '') + ours
hooked = {int(x, 16) for x in re.findall(r'^void func_([0-9A-F]{8})\(ppu_context', ours, re.M)}
lifted = {int(x, 16) for x in re.findall(r'^void func_([0-9A-F]{8})_lifted\(ppu_context', ours, re.M)}
calls = {int(k, 16): v for k, v in post_lift.TITLES['BCUS98106_0106']['before_call'].items() if v.startswith('tm_score_bot')}
bodies, prelude = {}, None
for name in sorted(os.listdir(a.lift)):
    if re.fullmatch(r'ppu_recomp_\d+\.cpp', name):
        with open(f'{a.lift}/{name}', encoding='latin-1') as f:
            s = f.read()
        prelude = prelude or s[:s.index('\nvoid func_') + 1].replace('#include "ppu_recomp.h"', '')
        for x in REAL:
            for end in '', '_lifted':
                i = s.find(f'\nvoid func_{x:08X}{end}(ppu_context* ctx) {{')
                if i >= 0:
                    bodies[x] = s[s.index('{', i):s.index('\n}', i) + 2]
assert len(bodies) == len(REAL), [hex(x) for x in REAL if x not in bodies]
text = ''
for x, b in bodies.items():
    for at, fn in calls.items():        # what post_lift.py puts there; it may have run on this lift or not
        b = re.sub(rf'(ctx->lr = 0x{at:08X};)(?! *{fn})', rf'\1 {fn}(ctx);', b)
    text += f'void func_{x:08X}{"_lifted" * (x in hooked)}(ppu_context* ctx) {b}\n'
have = set(REAL)
for x in sorted({int(m, 16) for m in re.findall(r'\bfunc_([0-9A-F]{8})\(ctx\)', text)} - have - hooked):
    text += f'void func_{x:08X}(ppu_context* ctx) {{ stand_in(0x{x:X}, ctx); }}\n'
for x in sorted((lifted | hooked) - have):
    text += f'void func_{x:08X}_lifted(ppu_context* ctx) {{ stand_in(0x{x:X}, ctx); }}\n'
names = sorted({int(m, 16) for m in re.findall(r'^void func_([0-9A-F]{8})\(', text, re.M)} | hooked)
with open(f'{a.lift}/ppu_recomp.h', encoding='latin-1') as f:
    h = f.read()
head = h[:h.index('\nvoid func_') + 1] + ''.join(f'void func_{x:08X}(ppu_context* ctx);\n' for x in sorted(set(names) | {0x25773C, 0x2543E8, 0x25799C}))
if 'void func_002543E8(ppu' not in text:
    text += 'void func_002543E8(ppu_context* ctx) { stand_in(0x2543E8, ctx); }\n'
if 'void func_0025773C(ppu' not in text:
    text += 'void func_0025773C(ppu_context* ctx) { stand_in(0x25773C, ctx); }\n'
table = 'static const struct { uint32_t at; void (*fn)(ppu_context*); } TABLE[] = {' + ', '.join(f'{{0x{x:X}, func_{x:08X}}}' for x in names) + '};\n'
with open(next(p for p in (f'{TITLE}/input/EBOOT.ELF', f'{a.lift}/../../input/EBOOT.ELF') if os.path.exists(p)), 'rb') as f:
    elf = f.read()
image = bytearray(0x1A00000)            # the program as it lies in memory
for i in range(int.from_bytes(elf[0x38:0x3A], 'big')):
    p = elf[int.from_bytes(elf[0x20:0x28], 'big') + i * 0x38:][:0x38]; off, va, _, size = (int.from_bytes(p[k:k + 8], 'big') for k in (8, 16, 24, 32))
    if p[3] == 1 and va + size <= len(image):
        image[va:va + size] = elf[off:off + size]
with open(f'{TITLE}/src/tm_eighteen_pages.cpp', encoding='utf8') as f:        # the lists of the teams in a match with more than 16 cars
    s = f.read()
i = s.index('namespace { constexpr uint32_t TEAM_LISTS'); teams = 'namespace t18 {\n' + '\n'.join(re.findall(r'^constexpr uint32_t (?:DRIVERS|PLAYERS|MAX_PLAYERS|ROOM) = .*$', s, re.M)) + '\n' + s[i:s.index('\n}', i) + 2] + '\n}\nbool tm_eighteen_teams(ppu_context* ctx) { return t18::tm_eighteen_teams(ctx); }\n'
with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
    os.mkdir(f'{d}/recomp')
    for name, s in (('recomp/ppu_recomp.h', head), ('lifted.inc', prelude + text + table), ('ours.inc', ours), ('teams.inc', teams)):
        with open(f'{d}/{name}', 'w', encoding='utf8') as f:
            f.write(s)
    with open(f'{d}/image.bin', 'wb') as f:
        f.write(image)
    env = dict(x.split('=', 1) for x in subprocess.run(f'"{TITLE}/../tools/env.bat" >nul 2>nul && set' if os.path.exists(f'{TITLE}/../tools/env.bat') else 'set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in x)
    r = subprocess.run([shutil.which('clang-cl', path=env.get('PATH') or env['Path']), '/nologo', '/O1', '/EHsc', '/std:c++20', '/MD', '-mavx2', '-mfma', '/clang:-ffp-contract=off', '/D_CRT_SECURE_NO_WARNINGS', '/DNOMINMAX', '-Wno-everything', f'/I{d}', f'/I{d}/recomp',
                        f'/I{TITLE}/src', f'/I{TITLE}/../ps3recomp/runtime/ppu', f'/I{TITLE}/../ps3recomp/libs/video', f'/I{a.lift}/../../../ps3recomp/runtime/ppu', f'{HERE}/bots_test.cpp', f'/Fo{d}/t.obj', f'/Fe{d}/t.exe'], capture_output=True, text=True, cwd=d, env=env)
    if r.returncode:
        sys.exit((r.stdout + r.stderr)[-6000:])
    r = subprocess.run([f'{d}/t.exe', f'{d}/image.bin'], capture_output=True, text=True, timeout=300)
print(r.stdout, end=''); print(r.stderr[-1500:] if r.returncode not in (0, 1) else '', end=''); sys.exit(r.returncode)
