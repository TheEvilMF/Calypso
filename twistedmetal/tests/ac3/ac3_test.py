# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The films' sound decoder (src/tm_ac3.cpp) without the game: python -I tests/ac3/ac3_test.py <folder with the films>   (some minutes)

1. every sound track of every film: ours against Windows' own decoder: the same level in every channel (0.05 dB), the difference far
   below the sound (the standard lets every decoder make its own noise in empty places). Without a decoder of Windows: ours alone.
2. broken frames, most with their check sums put right, with the address and undefined behaviour checkers of clang on.
"""
import concurrent.futures
import mmap
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.normpath(f'{HERE}/../../src')
CLANG = shutil.which('clang++') or r'C:\Program Files\LLVM\bin\clang++.exe'
bad = 0


def say(ok, what):
    global bad
    bad += not ok
    print('ok  ' if ok else 'BAD ', what, flush=True)


def tracks(path):
    """The sound chunks of an AVI: {number: bytes}."""
    out = {}
    with open(path, 'rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as m:
        todo = [(12, len(m))]
        while todo:
            at, end = todo.pop()
            while at + 8 <= end:
                name, size = m[at:at + 4], struct.unpack('<I', m[at + 4:at + 8])[0]
                if name in (b'LIST', b'RIFF'):
                    todo.append((at + 8 + size + (size & 1), end))
                    at, end = at + 12, min(end, at + 8 + size)
                    continue
                if name[2:] == b'wb':
                    out.setdefault(int(name[:2]), bytearray()).extend(m[at + 8:at + 8 + size])
                at += 8 + size + (size & 1)
    return out


def main(films):
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as t:
        common = [CLANG, '-std=c++20', '-w', '-D_CRT_SECURE_NO_WARNINGS', f'{HERE}/ac3_test.cpp', f'{SRC}/tm_ac3.cpp', f'{SRC}/vdec_mf.cpp', '-lmfplat', '-lmfuuid', '-lole32', '-lstrmiids']
        for name, flags in ('fast', ['-O2', '-mavx2']), ('checked', ['-O1', '-g', '-fsanitize=address,undefined', '-fno-sanitize-recover=undefined']):
            r = subprocess.run([*common, *flags, '-o', f'{t}/{name}.exe'], capture_output=True, text=True)
            if r.returncode:
                print(r.stderr[-3000:])
                return 2
        lib = subprocess.run([CLANG, '-print-resource-dir'], capture_output=True, text=True).stdout.strip()
        env = {**os.environ, 'PATH': f'{lib}/lib/windows;{os.environ["PATH"]}'}
        raws = []
        for film in sorted(os.listdir(films)):
            if film.lower().endswith('.avi'):
                for n, b in sorted(tracks(f'{films}/{film}').items()):
                    raws.append(f'{t}/{film[:-4]}_{n}.ac3')
                    open(raws[-1], 'wb').write(b)

        def compare(p):
            return subprocess.run([f'{t}/fast.exe', 'compare', p, '20000'], capture_output=True, text=True).stdout.strip()
        with concurrent.futures.ThreadPoolExecutor(4) as ex:
            for p, line in zip(raws, ex.map(compare, raws)):
                m = re.search(r'bad=(\d+).*worst=(\S+) close=(\S+)', line)
                say(bool(m) and m[1] == '0' and float(m[2]) < 0.05, f'{os.path.basename(p)}: {line}')

        def broken(i):
            return subprocess.run([f'{t}/checked.exe', 'break', raws[i % len(raws)], '6000', str(i * 7919 + 1)], capture_output=True, text=True, env=env)
        with concurrent.futures.ThreadPoolExecutor(6) as ex:
            for i, r in enumerate(ex.map(broken, range(24))):
                say(r.returncode == 0 and 'notfinite=0' in r.stdout, f'broken frames, {os.path.basename(raws[i % len(raws)])}: {r.stdout.strip()} {r.stderr[:1500]}')
    print('all right' if not bad else f'{bad} wrong')
    return bad != 0


sys.exit(main(sys.argv[1]))
