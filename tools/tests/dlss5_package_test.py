"""tools/release_check.py says so when a Windows package with DLSS comes without DLSS 5 (engine/wrapper), and in the eight other cases.

  python -I -X utf8 tools/tests/dlss5_package_test.py        two runs of the check, about a minute; makes and deletes a folder in %TEMP%; needs the two builds in the tree's folder wrapper (tools/wrapper_take.py)"""
import os, shutil, subprocess, sys, tempfile
T = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); W = os.path.join(T, 'wrapper'); PARTS = ('ReShade64.dll', 'renodx-dlss5.addon64', 'ReShade.ini')
if not os.path.isfile(os.path.join(T, 'tools', 'release_check.py')): sys.exit('not tried: tools/release_check.py is not here (it is not on the source page)')
if not all(os.path.isfile(os.path.join(W, f)) for f in PARTS): sys.exit('not tried: the two builds are not in ' + W)
TERMS = '(ReShade.txt) (ReShade-third-party.txt) (RenoDX.txt) (RenoDX-third-party.txt) (NVIDIA-DLSS.txt) (NVIDIA-DLSS-third-party.txt)'
CASES = [      # what it is, for Windows, the parts, a byte more at the add-on, one more file, --no-dlss5, what the check has to say about it
    ('as it goes out', True, PARTS, False, None, False, 'ok       %s: DLSS 5 has come along'),
    ('made without -Wrapper', True, (), False, None, False, 'MISSING  %s: no engine/wrapper'),
    ('another add-on', True, PARTS, True, None, False, 'MISSING  %s: not the one of wrapper/ours.json: renodx-dlss5.addon64'),
    ("NVIDIA's file for it beside ours", True, PARTS, False, 'nvngx_dlssnr.dll', False, 'MISSING  %s: in engine/wrapper there is'),
    ('the start settings are gone', True, PARTS[:2], False, None, False, 'MISSING  %s: in engine/wrapper there is'),
    ('the Linux package with a part of it', False, PARTS[:1], False, None, False, 'MISSING  %s: must not have engine/wrapper'),
    ('the Linux package', False, (), False, None, False, 'ok       %s: nothing of NVIDIA in it, and no DLSS 5'),
    ('without DLSS 5, and that is meant', True, (), False, None, True, 'ok       %s: without DLSS 5, as it is meant'),
    ('with it although it must not', True, PARTS, False, None, True, 'MISSING  %s: engine/wrapper is in it, and --no-dlss5')]
top = tempfile.mkdtemp(prefix='calypso_five_'); bad = 0; five = ('DLSS 5', 'engine/wrapper', 'ours.json', 'ReShade')
try:
    for meant in False, True:
        L = [('package%d' % k, c) for k, c in enumerate(CASES) if c[5] == meant]
        for n, (what, windows, parts, bent, more, _, want) in L:
            c = os.path.join(top, n); os.makedirs(os.path.join(c, 'licenses')); os.makedirs(os.path.join(c, 'engine', 'wrapper') if parts else os.path.join(c, 'engine'))
            open(os.path.join(c, 'licenses', 'ALL LICENSES.txt'), 'w').write(TERMS); open(os.path.join(c, 'Calypso.exe' if windows else 'Calypso'), 'wb').write(b'MZ')
            for f in parts: shutil.copyfile(os.path.join(W, f), os.path.join(c, 'engine', 'wrapper', f))
            if bent: open(os.path.join(c, 'engine', 'wrapper', PARTS[1]), 'ab').write(b'!')
            if more: open(os.path.join(c, 'engine', 'wrapper', more), 'wb').write(b'MZ')
        r = subprocess.run([sys.executable, '-I', '-X', 'utf8', os.path.join(T, 'tools', 'release_check.py'), '--pack', os.path.join(top, 'no pack'), *(x for n, _ in L for x in ('--package', os.path.join(top, n))), *(['--no-dlss5'] if meant else [])], capture_output=True, text=True, encoding='utf-8')
        if 'WHAT BELONGS TO ONE PC' not in r.stdout or r.returncode != 1: print('NOT GOOD  the check did not come to its end, or found nothing\n', r.stdout[-600:], r.stderr[-900:]); bad += 1
        for n, (what, _, _, _, _, _, want) in L:
            l = [x for x in r.stdout.split('\n') if x[9:].startswith(n + ': ') and any(w in x for w in five)]; miss = [x for x in l if x.startswith('MISSING')]
            right = any(x.startswith(want % n) for x in l) and bool(miss) == want.startswith('MISSING'); bad += not right; print(('ok        ' if right else 'NOT GOOD  ') + '%s: %s' % (what, ' | '.join(miss) or 'nothing missing'))
finally: shutil.rmtree(top)
print('ALL AS IT SHOULD BE' if not bad else '%d NOT GOOD' % bad); sys.exit(bad != 0)
