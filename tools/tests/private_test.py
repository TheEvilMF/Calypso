# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""What one PC has made for itself (calypso.key: the number a player's name hangs on; keys, settings, saves) never gets into a package: the four places that look, each with such a file put in.

  python -I -X utf8 tools/tests/private_test.py        makes and deletes a folder in %TEMP%, a second"""
import contextlib, io, json, os, shutil, subprocess, sys, tempfile
T = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); sys.path[:0] = [os.path.join(T, 'tools'), os.path.join(T, 'tools', 'linux')]
import update_list as U
bad = 0; top = tempfile.mkdtemp(prefix='calypso_private_')
def good(yes, what):
    global bad; print(('ok        ' if yes else 'NOT GOOD  ') + what); bad += not yes
def put(p, b=b'0123456789abcdef'): os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(b)
def said(f, *a):
    try: f(*a); return ''
    except SystemExit as e: return str(e.code)
try:
    yes = ['calypso.key', 'engine/calypso.key', 'engine\\kit\\Calypso.KEY', 'ui/calypso.key.bak', 'calypso_key.pem', 'Calypso.json', 'Calypso.json.good', 'input.cfg', 'setup.json', 'saves/slot1.bin', 'newcars/newcars.stamp', 'engine/update_key.txt']
    no = ['Calypso.exe', 'input.cfg.example', 'engine/newcars.pack', 'engine/evilhd/evilhd.exe', 'engine/release.json', 'engine/kit/kit.json', 'engine/kit/python/Lib/keyword.py', 'ui/keys.js', 'mods/README.txt', 'engine/calypso_designs.dll', 'engine/kit/src/ps3recomp/include/keys.h']
    good([n for n in yes if not U.private([n])] == [] and U.private(no) == [], 'private(): %d names it has to know, %d it has to let through' % (len(yes), len(no)))
    # ---- a package with the file in it, and the same one without
    for name, extra in (('with', 'engine/calypso.key'), ('root', 'calypso.key'), ('without', None)):
        c = os.path.join(top, name, 'Calypso'); put(c + '/Calypso.exe'); put(c + '/engine/TwistedMetal.exe', b'MZ'); files = {n: [os.path.getsize(os.path.join(c, n)), U.sha(os.path.join(c, n))] for n in ('Calypso.exe', 'engine/TwistedMetal.exe')}
        put(c + '/engine/release.json', json.dumps({'version': '9.9.9', 'id': '0' * 16, 'files': files}).encode())
        if extra: put(c + '/' + extra)
        # the packs of an update, Windows and Linux
        with contextlib.redirect_stdout(io.StringIO()): s = said(U.site, c, os.path.join(top, name, 'site'), ['a line'])
        good(('belongs to one PC' in s) == bool(extra), 'update_list.site, %s: %s' % (extra or 'nothing of the kind', s.replace(top, '..') or 'made'))
        # the Windows package
        argv, sys.argv = sys.argv, ['make_release.py', '--tree', T, '--out', os.path.join(top, name)]; src = open(os.path.join(T, 'tools', 'make_release.py'), encoding='utf-8').read(); end = 'sys.exit(main())'; g = {'__file__': os.path.join(T, 'tools', 'make_release.py'), '__name__': 'x'}
        assert src.rstrip().endswith(end); exec(compile(src.rstrip()[:-len(end)], 'make_release.py', 'exec'), g); sys.argv = argv; l = [x for x in g['look_through']() if 'belongs to one PC' in x]
        good(bool(l) == bool(extra), 'make_release.look_through, %s: %s' % (extra or 'nothing of the kind', l or 'nothing said'))
        # the look before the packing
        if os.path.isfile(os.path.join(T, 'tools', 'release_check.py')):      # (not on the source page)
          r = subprocess.run([sys.executable, '-I', '-X', 'utf8', os.path.join(T, 'tools', 'release_check.py'), '--package', c], capture_output=True, text=True, encoding='utf-8'); l = [x for x in r.stdout.split('\n') if 'this must not go out' in x]
          good(bool(l) == bool(extra) and ('no calypso.key' in r.stdout) != bool(extra), 'release_check --package, %s: %s' % (extra or 'nothing of the kind', l or 'nothing said'))
        # the Linux package
        r = subprocess.run([sys.executable, '-I', '-X', 'utf8', os.path.join(T, 'tools', 'linux', 'make_player.py'), c, os.path.join(top, name, 'Calypso-Linux')], capture_output=True, text=True)      # (without a launcher: it stops there when nothing private is found)
        good(('belongs to one PC' in r.stderr) == bool(extra) and r.returncode, 'make_player, %s: %s' % (extra or 'nothing of the kind', r.stderr.strip().split('\n')[-1].replace(top, '..')[:120]))
    # the AppImage: the lines of make_appimage.sh themselves
    bash = shutil.which('bash') if os.name != 'nt' else next((p for p in (r'C:\Program Files\Git\bin\bash.exe', r'C:\Program Files\Git\usr\bin\bash.exe') if os.path.isfile(p)), None)
    if not bash: print('not tried: make_appimage.sh (no bash here)')
    else:
        l = open(os.path.join(T, 'tools', 'linux', 'make_appimage.sh'), encoding='utf-8').read().split('\n'); i = next(k for k, x in enumerate(l) if x.startswith('own=$(')); part = 'set -e\ndir=$1; lib=$dir/usr/lib/calypso\n' + '\n'.join(l[i:i + 2]) + '\necho goes on\n'
        for name in ('with', 'root', 'without'):
            d = os.path.join(top, name, 'AppDir'); shutil.copytree(os.path.join(top, name, 'Calypso'), d + '/usr/lib/calypso/player'); r = subprocess.run([bash, '-c', part, 'x', d.replace('\\', '/')], capture_output=True, text=True)
            good((r.returncode == 1 and 'not for players' in r.stdout) if name != 'without' else r.returncode == 0 and 'goes on' in r.stdout, 'make_appimage.sh, %s: %s' % (name, r.stdout.strip().replace(top.replace('\\', '/'), '..')[:120]))
finally: shutil.rmtree(top)
print('ALL AS IT SHOULD BE' if not bad else '%d NOT GOOD' % bad); sys.exit(bad != 0)
