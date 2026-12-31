# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""calypso_film.dll (film.h) with the clang-cl that builds the game, and Wine's mark in it. Runs on Windows; make_player.py calls it.   python -I build.py [clang-cl.exe]"""
import os, shutil, struct, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); MARK = b'Wine builtin DLL'
def build(clang=None):
    clang = clang or shutil.which('clang-cl') or r'C:\Program Files\LLVM\bin\clang-cl.exe'; out = os.path.join(HERE, 'calypso_film.dll')
    # no C runtime (Microsoft's may not go along), no date and no path in it
    subprocess.run([clang, '--target=x86_64-pc-windows-msvc', '/nologo', '/O2', '/GS-', '/W4', '/Zl', 'film_dll.c', '/Fecalypso_film.dll', '/link', '/DLL', '/NODEFAULTLIB', '/ENTRY:DllMain', '/Brepro', '/OPT:REF', 'kernel32.lib'], cwd=HERE, check=True)
    for x in ('film_dll.obj', 'calypso_film.lib', 'calypso_film.exp'):
        if os.path.exists(os.path.join(HERE, x)): os.remove(os.path.join(HERE, x))
    b = bytearray(open(out, 'rb').read()); pe = struct.unpack_from('<I', b, 60)[0]
    if pe < 64 + 32: sys.exit('film: no room for the mark')
    b[64:96] = MARK.ljust(32, b'\0'); open(out, 'wb').write(b); return out
if __name__ == '__main__': p = build(*sys.argv[1:2]); print(p, os.path.getsize(p))
