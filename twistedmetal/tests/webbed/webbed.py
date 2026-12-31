# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""White Widow's web on Minion, without the game (12-30: her loops stood as white frames in the air beside his turret).    python -I -X utf8 tests/webbed/webbed.py [another tm_newcars_widow.inc]
The functions are cut out of the source; all other cars must have their loops to the bit as before; Minion's lie on his finished model (a tool of ours), measured every quarter foot."""
import os, subprocess, sys, tempfile
import numpy as np
H = os.path.dirname(os.path.abspath(__file__)); SRC = sys.argv[1] if len(sys.argv) > 1 else H + '/../../src/tm_newcars_widow.inc'; R = os.path.dirname(os.path.dirname(subprocess.run(['git', '-C', H, 'rev-parse', '--path-format=absolute', '--git-common-dir'], capture_output=True, text=True).stdout.strip())) + '/'      # the project folder, also from a second working tree
t = open(SRC, encoding='utf8').read().replace('\r\n', '\n'); g = open(H + '/../../src/tm_newcars_minion.inc', encoding='utf8').read().replace('\r\n', '\n')
def cut(s, a, b): i = s.index(a); return s[i:s.index(b, i)]
hat = open(H + '/../../src/tm_newcars_hatch.h', encoding='utf8').read().replace('\r\n', '\n')
now = '\n'.join(l for l in hat.split('\n') if l.startswith(('constexpr float MINION_BIG', 'constexpr float mn_height('))) + '\n' + next(l for l in g.split('\n') if l.startswith('constexpr V3 mn_big(')) + '\n' + cut(t, 'bool wwd_deck(', 'void wwd_dies(') + cut(t, 'struct WwdLoop', 'void wwd_coat(')
D = tempfile.mkdtemp(prefix='webbed_'); open(D + '/webbed_now.h', 'w', encoding='utf8').write(now)
bat = os.path.normpath(H + '/../../../tools/env.bat'); exe = D + '/webbed.exe'
open(D + '/b.bat', 'w').write('@call "%s" >nul\n@clang-cl /nologo /std:c++20 /EHsc /O1 -Wno-everything "-I%s" "%s" "/Fe%s" "/Fo%s\\webbed.obj"\n' % (bat, D, os.path.normpath(H + '/webbed.cpp'), exe, D))
r = subprocess.run(['cmd', '/c', D + '\\b.bat'], capture_output=True, text=True)
if r.returncode: print(r.stdout, r.stderr); sys.exit(2)
r = subprocess.run([exe], capture_output=True, text=True); print(r.stderr.strip()); bad = r.returncode
sys.path.insert(0, R + 'a tool of ours'); from minion_size import grown_shapes
Z = np.load(R + 'a tool of ours'); G = grown_shapes({k: Z[k] for k in Z.files})
def dense(n, step=.2):
    t = G[n + ':pos'][G[n + ':tri'].reshape(-1, 3)]; e = np.stack([t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]], 1); m = np.ceil(np.linalg.norm(e, axis=2).max(1) / step).astype(int).clip(1, 120); out = []
    for k in np.unique(m):
        q = t[m == k]; u, v = np.meshgrid(np.arange(k + 1) / k, np.arange(k + 1) / k); w = u + v <= 1.0001; u, v = u[w], v[w]; out.append((q[:, None, 0] + (q[:, 1] - q[:, 0])[:, None] * u[None, :, None] + (q[:, 2] - q[:, 0])[:, None] * v[None, :, None]).reshape(-1, 3))
    return np.concatenate(out)
P = np.concatenate([dense(n) for n in ('hull/paint', 'hull/steel', 'hull/steel_p', 'hull/mesh', 'turret/paint', 'turret/steel', 'hatch/paint', 'hatch/steel')]); C = .25; top = np.full((100, 220), -99.); ix = ((P[:, 0] + 12.5) / C).astype(int); iy = ((P[:, 1] + 27.5) / C).astype(int); np.maximum.at(top, (ix, iy), P[:, 2])
at = lambda q: top[((q[:, 0] + 12.5) / C).astype(int).clip(0, 99), ((q[:, 1] + 27.5) / C).astype(int).clip(0, 219)]
L = np.array([[float(x) for x in l.split()[1:]] for l in r.stdout.split('\n') if l.startswith('L')]); S = np.array([[float(x) for x in l.split()[1:]] for l in r.stdout.split('\n') if l.startswith('P')]); u = np.linspace(0, 1, 33)[:, None]; parts = int(L[:, 1].max() + 1) // 3
for loop, name in enumerate(('behind the exhausts', 'over the turret', 'before the turret')):
    rows = L[L[:, 1] // parts == loop]; air, deep, tops = [], [], []
    for l in rows:
        q = l[2:5] * (1 - u) + l[5:8] * u; q[:, 2] -= l[8] * 4 * u[:, 0] * (1 - u[:, 0]); d = q[:, 2] - at(q); part = int(l[1]) % parts
        if part == parts // 2: tops.append(d); air.append(d.max()); deep.append(d.min())
        elif part in (parts // 2 - 1, parts // 2 + 1): i = np.abs(q[:, 0]) < 10; deep.append(d[i].min() if i.any() else 0); air.append(0 if loop == 1 else d[i].max() if i.any() else 0)
    share = np.mean(np.concatenate(tops) > 1); w = share > .05 or min(deep) < -.8; bad |= w; print('%-20s highest over what lies under it %5.2f ft, deepest in it %5.2f ft, more than 1 ft in the air %3.0f %%  %s' % (name, max(air), min(deep), 100 * share, 'WRONG' if w else 'right'))
d = S[:, 2] - at(S); print('spots of silk and sparks: highest over him %.2f ft, more than 1 ft in the air %.0f %%' % (d[d < 50].max(), 100 * np.mean((d > 1) & (d < 50))))
print('WRONG' if bad else 'all right'); sys.exit(bool(bad))
