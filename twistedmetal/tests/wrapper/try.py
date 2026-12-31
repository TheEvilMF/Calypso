# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Every way tm_wrapper.cpp can go, with a stand-in for ReShade64.dll (standin.c) and a few letters in place of the player's file. Needs cl.exe (a Visual Studio prompt's environment).
  python -I -X utf8 try.py <empty folder>"""
import hashlib, os, shutil, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__)); TOP = os.path.abspath(sys.argv[1]); os.makedirs(TOP, exist_ok=True); bad = 0
def cl(*a):
    r = subprocess.run(['cl', '/nologo', '/O2', '/MT', '/EHsc', *a], cwd=TOP, capture_output=True, text=True)
    if r.returncode: sys.exit(r.stdout[-3000:])
cl('/LD', os.path.join(HERE, 'standin.c'), '/Fe:ReShade64.dll'); SRC = os.path.join(HERE, '..', '..', 'src')
cl('/std:c++20', '/utf-8', os.path.join(HERE, 'try.cpp'), os.path.join(SRC, 'tm_wrapper.cpp'), os.path.join(HERE, 'sha.cpp'), '/Fe:try.exe', '/link', 'bcrypt.lib', 'user32.lib')
DLL = open(os.path.join(TOP, 'ReShade64.dll'), 'rb').read(); SUM = hashlib.sha256(DLL).hexdigest()
def go(name, want, on='1', his='wrapper', dll=DLL, listed=None, ini='[A]\nx=1\n', player=False, packed=True, after=None):
    global bad; d = os.path.join(TOP, 'run'); shutil.rmtree(d, True); e, w = os.path.join(d, 'engine'), os.path.join(d, 'wrapper'); os.makedirs(os.path.join(e, 'wrapper')); os.makedirs(w); shutil.copy(os.path.join(TOP, 'try.exe'), e)
    if packed: open(os.path.join(e, 'wrapper', 'ReShade64.dll'), 'wb').write(DLL)
    if his is not None: open(os.path.join(d, his, 'nvngx_dlssnr.dll'), 'w').write('a stand-in')
    if dll: open(os.path.join(w, 'ReShade64.dll'), 'wb').write(dll)
    if ini: open(os.path.join(w, 'ReShade.ini'), 'w').write(ini)
    if listed: open(os.path.join(e, 'release.json'), 'w').write('{"version":"1","files":{\n"engine/a.dll": [\n1,\n"%s"\n],\n"engine/wrapper/ReShade64.dll": [\n%d,\n"%s"\n]}}' % ('0' * 64, len(DLL), listed))
    env = {k: v for k, v in os.environ.items() if k not in ('TM_DLSS5', 'RESHADE_BASE_PATH_OVERRIDE', 'ROOT')}
    if on is not None: env['TM_DLSS5'] = on
    r = subprocess.run([os.path.join(e, 'try.exe')] + (['player'] if player else []), cwd=d, env=env, capture_output=True, text=True); said = r.stdout + r.stderr
    s = os.path.join(w, 'standin.txt'); s = open(s).read() if os.path.exists(s) else ''; good = r.returncode == 0 and all(x in said for x in want) and ('loaded 1' in said) == bool(s) and (not s or 'settings in ' + w + '\\' in s) and 'left 0' in said and len(r.stderr.splitlines()) <= 2 and (not after or after(w))
    print('%-6s %s%s' % ('ok' if good else 'WRONG', name, '' if good else '\n' + said + s)); bad += not good
go('off: nothing is loaded, not a word', ["loaded 0", "why ''", 'offered 1'], on=None); go('off by 0', ['loaded 0', "why ''"], on='0')
go('on, everything there', ['loaded 1', 'on 1', 'DLSS 5 is on'], listed=SUM, player=True)
go("on in a build of our own without a list", ['loaded 1', 'not compared'])
go('his file is missing', ['loaded 0', 'file 1', 'nvngx_dlssnr.dll is not in the folder wrapper'], his=None, listed=SUM, player=True)
go('his file lies beside the program', ['loaded 0', "file 2 at 'engine'"], his='engine'); go('.. in engine\\wrapper', ['loaded 0', "file 2 at 'engine\\wrapper'"], his='engine/wrapper'); go('.. in the main folder', ['loaded 0', "file 2 at ''"], his='.')
go('ReShade64.dll is another one', ['loaded 0', 'is not the one of engine'], dll=DLL + b'x', listed=SUM, player=True)
go("a player's program without the line in its list", ['loaded 0', 'is not in engine'], player=True)
go('ReShade64.dll is missing', ['loaded 0', 'ReShade64.dll is missing'], dll=None); go('ReShade.ini is missing', ['loaded 0', 'ReShade.ini is missing'], ini=None)
go('no program at all under its name', ['loaded 0', 'Windows did not load'], dll=b'not a program')
go('switched off in its own menu: on again, the rest stays', ['loaded 1', 'on again'], ini='[A]\nx=1\n[RenoDX.DLSS5]\nNeuralUplift=0\nNRIntensity=0.5\n', after=lambda w: open(os.path.join(w, 'ReShade.ini')).read() == '[A]\nx=1\n[RenoDX.DLSS5]\nNeuralUplift=1\nNRIntensity=0.5\n')
go('a package without it', ['offered 0', 'loaded 0'], on=None, dll=None, packed=False, his=None)
print('%d wrong' % bad); sys.exit(1 if bad else 0)
