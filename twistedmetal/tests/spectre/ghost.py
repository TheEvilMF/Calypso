# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""ghost.py [folder for the program] [old.inc]: how Spectre's ghost car hunts (src/tm_newcars_spectre.inc, spe_drives, the real text) without the game: people who stand, flee, swerve, go round and stand behind him, at 30 to 240 pictures a
second, on level road, hills and steps; the hit is the one of spe_tick. old.inc: the same questions to an older file. Numbers: hits of tries, seconds from the button to the hit."""
import os, re, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); T = H + '/../../'; TO = sys.argv[1] if len(sys.argv) > 1 else H; FILES = sys.argv[2:3] + [T + 'src/tm_newcars_spectre.inc']
env = dict(l.split('=', 1) for l in subprocess.run(f'"{T}/../tools/env.bat" >nul && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in l); import shutil
bad = 0
for i, f in enumerate(FILES):
    s = open(f, encoding='utf-8').read(); cut = lambda a, b: s[s.index(a):s.index(b, s.index(a))]
    leaves = re.search(r'\n( *(?:const uint32_t e = [^\n]*?)?g\.v = [^\n]*?;)', cut('void spe_comes(', 'spe_dressed')).group(1); leaves = leaves.split('const uint32_t m')[0]
    part = cut('constexpr float SPE_REACH', '/* His own parts') + 'constexpr V3 SPE_HALF{ 3.96f, 8.72f, 2.36f };\n' + cut('struct SpeGhost {', 'struct SpeTrack') + 'struct Spe { SpeGhost g; };\n' + cut('void spe_drives(', '/* In his car') + \
           'void leaves(Game& f, Special& s, SpeGhost& g, uint32_t me, V3 y) { (void)f; (void)s; ' + leaves + ' }\n'
    open(TO + '/part.h', 'w', encoding='utf-8').write(part); exe = TO + '/ghost%d.exe' % i
    r = subprocess.run([shutil.which('clang-cl', path=env.get('PATH') or env['Path']), '/nologo', '/EHsc', '/std:c++20', '/O2', '-Wno-everything', '/I' + TO, '/Fo' + TO + '/', '/Fe' + exe, H + '/ghost.cpp'], capture_output=True, text=True, env=env)
    if r.returncode: print(r.stdout[-3000:], r.stderr[-1000:]); sys.exit(1)
    print('==', os.path.basename(f), '(old)' if i < len(FILES) - 1 else ''); r = subprocess.run([exe], capture_output=True, text=True); print(r.stdout); bad = r.returncode
print('ALL RIGHT' if not bad else 'WRONG'); sys.exit(bad)
