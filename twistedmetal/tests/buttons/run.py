# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The pages CHANGE BUTTONS and CHANGE KEYS without the game: what a change writes into input.cfg in all three control layouts, and pictures of both pages.
  python tests/buttons/run.py [folder for the pictures]      (needs clang-cl: tools/env.bat of the tree)"""
import os, re, subprocess, sys, tempfile
H = os.path.dirname(os.path.abspath(__file__)); T = os.path.dirname(os.path.dirname(H)); P = os.path.join(os.path.dirname(T), 'ps3recomp'); out = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else tempfile.mkdtemp(prefix='buttons_')
os.makedirs(out, exist_ok=True); s = open(T + '/src/tm_mouse.cpp', encoding='utf-8').read()
open(out + '/act.inc', 'w', encoding='utf-8').write(re.search(r'^constexpr uint32_t LS_UP = .*?^    \{ LS_DOWN \| L3 \| R3.*?\};', s, re.S | re.M).group(0) + '\n')
open(out + '/rule.inc', 'w', encoding='utf-8').write(re.search(r'^struct Seat \{.*?$', s, re.M).group(0) + '\n' + re.search(r'^unsigned long long action\(.*?^\}', s, re.S | re.M).group(0) + '\n')      # what a job on a button presses: the game's own rule
C = ' '.join('"%s\\libs\\input\\%s.c"' % (P, n) for n in ('cellPad', 'pad_hid', 'pad_ps', 'pad_sim', 'pad_more')) + ' "%s\\src\\tm_gameface_none.c"' % T
bat = r'''@echo off
call "%s\..\tools\env.bat" >nul 2>nul
cd /d "%s"
clang-cl /nologo /c /O2 -Wno-everything /D_CRT_SECURE_NO_WARNINGS /I"%s\include" /I"%s\runtime" %s || exit /b 2
clang-cl /nologo /O1 /std:c++20 /EHsc /MT -msse4.1 -mavx2 -Wno-everything /D_CRT_SECURE_NO_WARNINGS /I. /I"%s\src" /I"%s\src\recomp" /I"%s\include" /I"%s\runtime\ppu" /I"%s\runtime" "%s\page_test.cpp" "%s\src\tm_page_draw.cpp" cellPad.obj pad_hid.obj pad_ps.obj pad_sim.obj pad_more.obj tm_gameface_none.obj /Fe:page_test.exe user32.lib gdi32.lib ole32.lib d2d1.lib dwrite.lib windowscodecs.lib setupapi.lib hid.lib winmm.lib /link /FORCE:UNRESOLVED >link.txt 2>&1
.\page_test.exe
''' % (T, out, P, P, C, T, T, P, P, P, H, T)
open(out + '/b.bat', 'w').write(bat); r = subprocess.run(['cmd', '/c', out + '\\b.bat'], stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout.decode('utf-8', 'replace')
print('\n'.join(l for l in r.splitlines() if not l.startswith(('[cellPad]', '[pc-options]')))); print('pictures:', out)
