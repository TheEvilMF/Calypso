# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The flame thrower of Crimson Fury, Kamikaze and the limousine without the game (12-30: above 65 pictures a second it went out for up to 0.9 of every 1.5 s).    python -I -X utf8 tests/flame/flame.py [another tm_rate.cpp] [-- fps feet]
Its functions are cut out of src/recomp; prints damage a second and reach for 30 to 500 pictures a second, against 30 = the console."""
import os, re, shutil, subprocess, sys, tempfile
H = os.path.dirname(os.path.abspath(__file__)); T = os.path.normpath(H + '/../..'); sys.path.insert(0, T + '/tools')
import post_lift
ELF = dict(post_lift.TITLES['BCUS98106_0106']['rate'])['elf']; A = sys.argv[1:]; more = A[A.index('--') + 1:] if '--' in A else []; A = A[:A.index('--')] if '--' in A else A; RATE = A[0] if A else T + '/src/tm_rate.cpp'
NEED = ['00575C58', '00575E50', '00577AC8', '00577C38', '00577E48', '00577FB0', '00578458', '0063E738', '0063E810', '0063EDB8', '0068F368', '0068F518', '0068F658', '00695668', '00696040']
body, pre = {}, None
for n in sorted(os.listdir(T + '/src/recomp')):
    if not re.fullmatch(r'ppu_recomp_\d+\.cpp', n): continue
    s = open(f'{T}/src/recomp/{n}', encoding='latin-1', newline='').read().replace('\r\n', '\n'); pre = pre or s[:s.index('\nvoid func_') + 1].replace('#include "ppu_recomp.h"', '')
    for a in NEED:
        i = s.find(f'\nvoid func_{a}(ppu_context* ctx) {{')
        if i >= 0: body[a] = 'static ' + s[i + 1:s.index('\n}', i) + 3]
h = open(T + '/src/recomp/ppu_recomp.h', encoding='latin-1').read(); h = h[:h.index('\nvoid func_') + 1] + '\n#include "../tm_rate.h"\n'
D = tempfile.mkdtemp(prefix='flame_'); os.makedirs(D + '/recomp'); open(D + '/recomp/ppu_recomp.h', 'w', encoding='latin-1').write(h); open(D + '/lifted.inc', 'w', encoding='latin-1').write(pre + ''.join(f'static void func_{a}(ppu_context* ctx);\n' for a in body) + ''.join(body.values())); shutil.copy(RATE, D + '/tm_rate.cpp'); shutil.copy(T + '/src/tm_rate.h', D)
elf = open(ELF, 'rb').read(); image = bytearray(0x1A00000); I = lambda b: int.from_bytes(b, 'big')
for i in range(I(elf[0x38:0x3A])):
    p = elf[I(elf[0x20:0x28]) + i * I(elf[0x36:0x38]):][:0x38]; off, va, _, size = (I(p[k:k + 8]) for k in (8, 16, 24, 32))
    if I(p[:4]) == 1 and va + size <= len(image): image[va:va + size] = elf[off:off + size]
open(D + '/image.bin', 'wb').write(image); env = os.path.normpath(T + '/../tools/env.bat')
open(D + '/b.bat', 'w').write(f'@call "{env}" >nul\n@clang-cl /nologo /O2 /EHsc /std:c++20 /MD -mavx2 -mfma /clang:-ffp-contract=off /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX -Wno-everything "/I{D}" "/I{D}/recomp" "/I{T}/src" "/I{T}/../ps3recomp/runtime/ppu" "{H}/flame.cpp" "/Fo{D}\\t.obj" "/Fe{D}\\t.exe"\n')
r = subprocess.run(['cmd', '/c', D + '\\b.bat'], capture_output=True, text=True)
if not os.path.exists(D + '/t.exe'): print((r.stdout + r.stderr)[:4000]); sys.exit(2)
r = subprocess.run([D + '/t.exe', D + '/image.bin', *more], capture_output=True, text=True); print(r.stdout, r.stderr[-500:]); shutil.rmtree(D, ignore_errors=True); sys.exit(r.returncode)
