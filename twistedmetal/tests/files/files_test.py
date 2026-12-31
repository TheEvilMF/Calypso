# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The check of the game's files without the game: its thread, for which nobody may wait (tell_test.cpp), a small made-up game folder with everything that can happen to it, then the real files of this PC against tools/file_table.py and tools/server_files.py.
  python -I -X utf8 tests/files/files_test.py <empty folder to work in> [--game <root: PS3_GAME and game/BCUS98106> --elf EBOOT.ELF --cars <newcars> --tools <tools with server_files.py, file_table.py>]"""
import argparse, ctypes, hashlib, os, re, shutil, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); TM = os.path.dirname(os.path.dirname(HERE)); ap = argparse.ArgumentParser(); ap.add_argument('work')
for o in ('--game', '--elf', '--cars', '--tools'): ap.add_argument(o)
a = ap.parse_args(); W = os.path.abspath(a.work); os.makedirs(W, exist_ok=True); bad = 0; sha = lambda b: hashlib.sha256(b).digest(); K = ctypes.WinDLL('kernel32', use_last_error=True); K.CreateFileW.restype = ctypes.c_void_p; K.CloseHandle.argtypes = [ctypes.c_void_p]

def ok(what, good, seen=''):
    global bad; bad += not good; print('%-4s %s%s' % ('ok' if good else 'BAD', what, '' if good else '   seen: %s' % (seen,)))
def build(name, small):
    bat = os.path.join(W, 'build.bat'); I = lambda p: '/I"%s"' % p; src = os.path.join(TM, 'src'); R = os.path.join(os.path.dirname(TM), 'ps3recomp'); safe = next(os.path.join(d, f) for d, _, l in os.walk(os.path.join(R, 'libs')) for f in l if f == 'ps3_write_safely.c')
    open(bat, 'w').write('@call "%s" >nul 2>&1\n@cd /d "%s"\n@clang-cl /nologo /O2 /EHsc /std:c++20 /D_CRT_SECURE_NO_WARNINGS %s %s %s %s /c "%s" "%s"\n@clang-cl /nologo /O2 /D_CRT_SECURE_NO_WARNINGS %s /c "%s"\n@clang-cl /nologo files_test.obj tm_files_sums.obj ps3_write_safely.obj /Fe:%s.exe\n'
        % (os.path.join(os.path.dirname(TM), 'tools', 'env.bat'), W, '/DTM_FILES_SMALL' if small else '', I(W), I(src), I(os.path.join(R, 'include')), os.path.join(HERE, 'files_test.cpp'), os.path.join(src, 'tm_files_sums.cpp'), I(os.path.join(R, 'include')), safe, name))
    r = subprocess.run(['cmd', '/c', bat], capture_output=True, text=True); x = os.path.join(W, name + '.exe')
    if r.returncode or not os.path.isfile(x): sys.exit(r.stdout + r.stderr)
    return x
def run(x, *args):
    r = subprocess.run([x, os.path.join(W, 'kept', 'files.txt'), *args], capture_output=True, text=True, encoding='utf-8'); l = r.stdout.split('\n')
    if r.returncode: sys.exit('%s: %s' % (args, r))
    w = l[0].split(); return int(w[1]), w[2], int(w[3]), int(w[4]), [q[8:] for q in l if q.startswith('changed ')]

# ---- the thread
bat = os.path.join(W, 'tell.bat'); R = os.path.join(os.path.dirname(TM), 'ps3recomp'); I = ' '.join('/I"%s"' % p for p in (os.path.join(TM, 'src'), os.path.join(R, 'include'), os.path.join(R, 'libs', 'network')))
open(bat, 'w').write('@call "%s" >nul 2>&1\n@cd /d "%s"\n@clang-cl /nologo /O2 /EHsc /std:c++20 /D_CRT_SECURE_NO_WARNINGS -Wno-everything %s "%s" bcrypt.lib user32.lib /Fe:tell_test.exe\n' % (os.path.join(os.path.dirname(TM), 'tools', 'env.bat'), W, I, os.path.join(HERE, 'tell_test.cpp')))
r = subprocess.run(['cmd', '/c', bat], capture_output=True, text=True); r.returncode and sys.exit(r.stdout + r.stderr); r = subprocess.run([os.path.join(W, 'tell_test.exe')], cwd=W, capture_output=True, text=True); print(r.stdout.strip()); bad += r.returncode != 0

# ---- the small folder
G = os.path.join(W, 'g\u00e4me'); shutil.rmtree(G, ignore_errors=True); shutil.rmtree(os.path.join(W, 'kept'), ignore_errors=True); odd = os.path.join(W, 'disc.odd')
if os.path.isfile(odd): os.remove(odd)
D = {'PS3_GAME/USRDIR/' + n: n.encode() * 1000 for n in ('cars/a.psarc', 'mplevels/deep/b.psarc', 'mplevels/b.ltn', 'pts/x.pts', 'globals/texshare.stt')}; U = {'USRDIR/' + n: n.encode() * 900 for n in ('pts/x.pts', 'ui/u.psarc')}; no = lambda n: int.from_bytes(sha(n.encode())[:8], 'little')
where = lambda n: os.path.join(G, *(('' if n.startswith('PS3') else 'game/BCUS98106/') + n).split('/'))
def put(n, b): os.makedirs(os.path.dirname(where(n)), exist_ok=True); open(where(n), 'wb').write(b)
rows = [[(no(n), len(b), sha(b)[:16]) for n, b in h.items()] for h in (D, U)]; [r.sort() for r in rows]; right = sha(b''.join(r[2] for h in rows for r in h)).hex()
open(os.path.join(W, 'small_table.h'), 'w').write('#pragma once\n#include <cstdint>\nstruct TmFileRow { uint64_t name; uint32_t size; uint8_t sum[16]; };\nconstexpr unsigned TM_FILES_DISC = %d;\nconstexpr unsigned TM_FILES_UPDATE = %d;\nconstexpr TmFileRow TM_FILES_TABLE[] = {\n%s};\n' % (len(D), len(U), ''.join('{ 0x%016xull, %du, { %s } },\n' % (n, z, ', '.join(map(str, s))) for h in rows for n, z, s in h)))
for n, b in (D | U).items(): put(n, b)
x = build('small', True); data = lambda: run(x, 'data', G, odd)
r = data(); ok('whole: the right sum, all read', r[:4] == (0, right, 7, 7), r)
r = data(); ok('again: nothing is read', r[:4] == (0, right, 7, 0), r)
A = 'PS3_GAME/USRDIR/cars/a.psarc'; b = bytearray(D[A]); b[5] ^= 1; put(A, b); r = data(); ok('one byte: another sum, one file read, its name', r[0] == 0 and r[1] != right and r[3] == 1 and r[4] == [A], r)
t = os.stat(where(A)); put(A, D[A]); os.utime(where(A), ns=(t.st_atime_ns, t.st_mtime_ns)); r = data(); ok('put back with the old time: read again, right', r[:2] == (0, right) and r[3] == 1, r)
t = os.stat(where(A)); put(A, b); os.utime(where(A), ns=(t.st_atime_ns, t.st_mtime_ns)); r = data(); ok('changed with the old time and length: seen', r[1] != right and r[4] == [A], r)
open(odd, 'w', newline='\n').write(A); r = data(); ok('odd since the setup: state 4', r[0] == 4, r)
u = 'USRDIR/ui/u.psarc'; put(u, b'other'); r = data(); ok('odd and another one of the update: no excuse', r[0] == 0 and r[1] != right and len(r[4]) == 2, r); put(u, U[u]); put(A, D[A]); os.remove(odd)
put('USRDIR/cars/A.PSARC', b'mine'); r = data(); ok('a file laid into the update folder: state 5', r[0] == 5 and r[4] == ['game/BCUS98106/USRDIR/cars/A.PSARC'], r); os.remove(where('USRDIR/cars/A.PSARC'))
put('PS3_GAME/USRDIR/cars/new.psarc', b'x'); put('USRDIR/cars/a.rtt', b'x'); r = data(); ok('one more on the disc side, a skin in the update: nothing', r[:2] == (0, right), r)
os.remove(where(A)); r = data(); ok('a missing one: state 5', r[0] == 5 and len(r[4]) == 1 and r[4][0].startswith('missing'), r); put(A, D[A]); data()
put(A, b); h = K.CreateFileW(where(A), 0x80000000, 0, None, 3, 0, None); r = data(); ok('held by another program: state 2', r[0] == 2, r); K.CloseHandle(h); put(A, D[A]); r = data(); ok('.. and free again: right', r[:2] == (0, right), r)
h = K.CreateFileW(where(A), 0x80000000, 0, None, 3, 0, None); r = data(); ok('held, but known: right, nothing read', r[:4] == (0, right, 7, 0), r); K.CloseHandle(h)
f = os.path.join(W, 'kept', 'files.txt'); s = open(f, 'rb').read()
for what, c in (('cut', s[:len(s) // 2]), ('empty', b''), ('without END', s[:s.rindex(b'END')]), ('a letter in a sum', s.replace(b' ' + sha(D[A]).hex().encode(), b' zz' + sha(D[A]).hex().encode()[2:]))): open(f, 'wb').write(c); r = data(); ok('files.txt %s: all read again, right' % what, r[:4] == (0, right, 7, 7), r)
C = os.path.join(W, 'newcars'); shutil.rmtree(C, ignore_errors=True); F = [('one', 'cars/one.psarc', b'1' * 3000000), ('two', 'ui/two.psarc', b'2' * 10)]
for c, p, b in F: q = os.path.join(C, c, *p.split('/')); os.makedirs(os.path.dirname(q), exist_ok=True); open(q, 'wb').write(b)
stamp = lambda n=2, s='0000ABCD': open(os.path.join(C, 'newcars.stamp'), 'w', newline='\n').write('CALYPSO NEW CARS 1 %s\n' % s + ''.join('%s %d 0 0 %s\n' % (c, len(b), p) for c, p, b in F) + 'END %d\n' % n); stamp(); want = sha(b''.join(sha(b) for _, _, b in F)).hex(); cars = lambda: run(x, 'cars', C, 'ABCD')
r = cars(); ok('cars: right', r[:3] == (0, want, 2), r); stamp(2, '00001234'); r = cars(); ok('cars of another version: none', r[0] == 1, r); stamp(3); r = cars(); ok('stamp not whole: none', r[0] == 1, r); stamp()
open(os.path.join(C, 'two', 'ui', 'two.psarc'), 'wb').write(b'2' * 9 + b'3'); r = cars(); ok('a changed car: another sum', r[0] == 0 and r[1] != want, r); os.remove(os.path.join(C, 'two', 'ui', 'two.psarc')); r = cars(); ok('a missing car: state 5', r[0] == 5, r)
r = run(x, 'cars', os.path.join(W, 'nowhere'), 'ABCD'); ok('no cars: none', r[0] == 1, r); r = run(x, 'program', os.path.join(C, 'newcars.stamp')); ok('no program: changed', r[0] in (2, 5), r)

# ---- this PC's own files
if a.game:
    y = build('real', False); sys.path.insert(0, a.tools); import file_table, server_files; shutil.rmtree(os.path.join(W, 'kept'), ignore_errors=True)
    want = file_table.data_sum(os.path.join(TM, 'src', 'tm_files_table.h')); t = time.time(); r = run(y, 'data', a.game, odd); t1 = time.time(); q = run(y, 'data', a.game, odd); ok('data: %d files as tools/file_table.py says, %.1f s; again %.2f s' % (r[2], t1 - t, time.time() - t1), r[:2] == (0, want) == q[:2] and q[3] == 0, (r, want))
    want = server_files.program(a.elf); r = run(y, 'program', a.elf); ok('program: as tools/server_files.py says, %s' % want[:8], r[:2] == (0, want), r)
    set_ = re.search(r'0x([0-9A-F]{8})u', open(os.path.join(TM, 'src', 'tm_newcars_set.h')).read()).group(1); L = [l.split(' ', 4) for l in open(os.path.join(a.cars, 'newcars.stamp')).read().split('\n')[1:] if l.count(' ') >= 4]
    want = sha(b''.join(sha(open(os.path.join(a.cars, l[0], *l[4].split('/')), 'rb').read()) for l in L)).hex(); r = run(y, 'cars', a.cars, set_); ok('cars: %d files, %s' % (r[2], want[:8]), r[:2] == (0, want), r)
print('%d BAD' % bad if bad else 'all good'); sys.exit(bad != 0)
