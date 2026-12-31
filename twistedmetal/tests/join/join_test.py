# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Joining a room without the game: who gives up whom, and when (join_test.cpp: the line in front of the room; lost_test.cpp: the host's connections). The clock is made up, it takes a moment.
  python -I -X utf8 tests/join/join_test.py <empty folder to work in> [folder with another state of tm_join.cpp and tm_online.cpp: does the test see its faults?]"""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); TM = os.path.dirname(os.path.dirname(HERE)); ROOT = os.path.dirname(TM); W = os.path.abspath(sys.argv[1]); os.makedirs(W, exist_ok=True); bat = os.path.join(W, 'build.bat'); R = os.path.join(ROOT, 'ps3recomp')
I = ' '.join('/I"%s"' % p for p in [os.path.abspath(p) for p in sys.argv[2:3]] + [HERE, os.path.join(TM, 'src'), os.path.join(TM, 'src', 'recomp'), os.path.join(R, 'runtime', 'ppu'), os.path.join(R, 'libs', 'network'), os.path.join(R, 'include')])
open(bat, 'w').write('\n'.join(['@call "%s" >nul 2>&1' % os.path.join(ROOT, 'tools', 'env.bat'), '@cd /d "%s"' % W] + ['@clang-cl /nologo /O2 /EHsc /std:c++20 /MD -mavx2 -mfma /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS -Wno-everything %s "%s" user32.lib /Fe:%s.exe || exit /b 1' % (I, os.path.join(HERE, n + '.cpp'), n) for n in ('join_test', 'lost_test')] + ['']))
r = subprocess.run(['cmd', '/c', bat], capture_output=True, text=True)
if r.returncode: sys.exit(r.stdout + r.stderr)
bad = [subprocess.run([os.path.join(W, x + '.exe')], cwd=W, stderr=subprocess.DEVNULL).returncode for x in ('join_test', 'lost_test')]; sys.exit(any(bad))
