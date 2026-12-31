# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""A room's door without the game: the key and the host's answers (door_test.cpp), then three PCs with a line that loses packets between them (room_test.cpp, about a minute and a half).   python -I -X utf8 tests/door/door_test.py <empty folder to work in> [folder with another state of tm_door.cpp and tm_door_word.cpp: does the test see its faults?]"""
import os, shutil, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); TM = os.path.dirname(os.path.dirname(HERE)); ROOT = os.path.dirname(TM); W = os.path.abspath(sys.argv[1]); os.makedirs(W, exist_ok=True); bat = os.path.join(W, 'build.bat')
I = ' '.join('/I"%s"' % p for p in (os.path.join(TM, 'src'), os.path.join(TM, 'src', 'recomp'), os.path.join(ROOT, 'ps3recomp', 'runtime', 'ppu'), os.path.join(ROOT, 'ps3recomp', 'libs', 'network'), HERE)); C = 'clang-cl /nologo /O2 /EHsc /std:c++20 /MD -mavx2 -mfma /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS -Wno-everything ' + I
f = lambda *p: '"%s"' % os.path.join(*p); SRC = sys.argv[2] if len(sys.argv) > 2 else os.path.join(TM, 'src'); word = f(SRC, 'tm_door_word.cpp')
open(bat, 'w').write('\n'.join(['@call %s >nul 2>&1' % f(ROOT, 'tools', 'env.bat'), '@cd /d "%s"' % W, '@%s %s %s /Fe:door_test.exe || exit /b 1' % (C, f(HERE, 'door_test.cpp'), word), '@%s /LD %s %s %s /Fe:pc_a.dll user32.lib || exit /b 1' % (C, f(HERE, 'room_pc.cpp'), 'door_in.cpp', word), '@%s %s /Fe:room_test.exe || exit /b 1' % (C, f(HERE, 'room_test.cpp')), '']))
open(os.path.join(W, 'door_in.cpp'), 'w').write('#include "tm_door_word.h"\nbool bench_key(const std::string&, const TmRoomId&, TmRoomKey&);\n#define tm_door_key bench_key\n#include "%s"\n' % os.path.join(SRC, 'tm_door.cpp').replace(os.sep, '/'))
r = subprocess.run(['cmd', '/c', bat], capture_output=True, text=True)
if r.returncode: sys.exit(r.stdout + r.stderr)
for n in 'bc': shutil.copyfile(os.path.join(W, 'pc_a.dll'), os.path.join(W, 'pc_%s.dll' % n))
bad = [subprocess.run([os.path.join(W, x)], cwd=W).returncode for x in ('door_test.exe', 'room_test.exe')]; sys.exit(any(bad))
