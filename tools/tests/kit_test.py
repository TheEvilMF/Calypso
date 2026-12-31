# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The player's kit (engine/kit of a package) against our own tree: his game code has to come out as ours, and nothing is built anew on his PC without a reason.

  python -I -X utf8 tools/tests/kit_test.py [<package>\\Calypso] [--tree <the whole tree>]
With a finished package its kit is looked at, too. Without one: only the parts of tools/make_release.py that make it. Some seconds, writes only into a temporary folder."""
import argparse, json, os, shutil, sys, tempfile
OWN = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); ap = argparse.ArgumentParser(); ap.add_argument('package', nargs='?'); ap.add_argument('--tree', default=OWN, help='the whole tree, when this one is only the scripts'); A = ap.parse_args(); HERE, PKG = os.path.abspath(A.tree), A.package
sys.path.insert(0, os.path.join(OWN, 'tools')); top = tempfile.mkdtemp(prefix='kit_test_'); bad = []
import ipra
src = open(os.path.join(OWN, 'tools', 'make_release.py'), encoding='utf-8').read().rstrip(); end = 'sys.exit(main())'; assert src.endswith(end); sys.argv = ['make_release.py', '--out', top, '--tree', HERE]; g = {'__file__': os.path.join(OWN, 'tools', 'make_release.py'), '__name__': 'make_release'}
exec(compile(src[:-len(end)], 'make_release.py', 'exec'), g)
def ok(yes, what): print(('OK    ' if yes else 'FAILS ') + what); None if yes else bad.append(what)
HEADS = 'ps3recomp/runtime/spu', 'ps3recomp/runtime/ppu', 'ps3recomp/runtime/platform', 'ps3recomp/include', 'twistedmetal/src/spu_native', 'tools/player/inc'      # as make_release.py takes them along
def heads(end, change=''):
    shutil.rmtree(g['SRC'], ignore_errors=True)
    for h in HEADS:
        for d, _, names in os.walk(os.path.join(HERE, *h.split('/'))):
            for f in names:
                if not (f.endswith('.h') or h.endswith('inc')) or '/tests' in d.replace('\\', '/'): continue
                p = os.path.join(d, f); q = os.path.join(g['SRC'], os.path.relpath(p, HERE)); os.makedirs(os.path.dirname(q), exist_ok=True)
                with open(p, 'rb') as i, open(q, 'wb') as o: o.write(i.read().replace(b'\r\n', b'\n').replace(b'\n', end) + (b'/* */' if f == change else b''))
    g['tidy'](); return g['headers']()
try:
    # ---- the functions our code calls by name
    ours = ipra.c_names(HERE); ok(len(ours) > 300 and 'func_0025773C' in ours, 'our tree names %d of the game\'s functions' % len(ours))
    g['own_calls'](); ok(ipra.c_names(g['SRC']) == ours, 'a kit with nothing but the list knows the same')
    # ---- the game code that lies in our tree was made for these names: a call written into our C++ afterwards may read a result that the code no longer keeps
    made = os.path.join(HERE, 'tmrs', 'recomp', 'ipra.pkl')
    if os.path.isfile(made):
        import lift2rs, pickle
        with open(made, 'rb') as f: d = pickle.load(f)
        there = {p for v in d['groups'].values() for p in v}; late = sorted(f for f in ours & there if f not in d['groups'] or d['LO'].get(lift2rs.rf(f), 0) & ipra.ABI_RET != ipra.ABI_RET)
        ok(not late, "our tree's game code was made for all %d of them that it has" % len(ours & there) if not late else "our C++ names functions the game code in the tree was not made for: %s. Run lift2rs.py again and build (a name in a comment only: take it out)" % ' '.join(late))
    # ---- line ends, and what is a change
    a, b = heads(b'\r\n'), heads(b'\n'); ok(a == b, 'CRLF or LF: the same stamp'); [ok(heads(b'\n', x) != a, 'one more letter in %s: another stamp' % x) for x in ('ppu_ops.h', 'tm_occ_rows.h')]
    ok(a in g['SAME'].values(), 'the headers are those of 1.1.7: what a player has built with them stays good' if a in g['SAME'].values() else 'the headers are not those of 1.1.7 any more: every player builds all of it anew (right, if one of them was changed on purpose)')
    # ---- how much room the setup wants: 2 GB for the building, and the files that are not copied yet
    sys.path[:0] = [os.path.join(OWN, 'tools', 'player'), os.path.join(HERE, 'tools', 'player')]; import setup_player as P
    P.right = dict; P.say = lambda *a, **k: None; P.Folder = lambda p: type('Disc', (), {'files': {'PS3_GAME/a': 5, 'PS3_GAME/b': 9 * 10 ** 9}}); os.environ['CALYPSO_FREE_MB'] = '1500'
    def said(done):
        x = P.Setup.__new__(P.Setup); x.home = os.path.join(top, 'home'); x.disc = {'kind': 'folder', 'path': top}; x.p = lambda *a: os.path.join(x.home, *a); x.vfs = x.p('game', 'disc'); os.makedirs(x.p('setup'), exist_ok=True)
        with open(x.p('setup', 'disc.done'), 'w') as f: f.write(''.join('%s\t%d\n' % (n, z) for n, z in P.Folder('').files.items() if n in done))
        was, P.size = P.size, lambda p: next((z for n, z in P.Folder('').files.items() if n in done and p.replace('\\', '/').endswith(n)), -1)
        try: x.copy_disc(P.Lane('disc')); return ''
        except P.Stop as e: return ' '.join(str(v) for v in (*e.args, *vars(e).values()))
        finally: P.size = was
    new, again = said(()), said(('PS3_GAME/a', 'PS3_GAME/b')); ok('needs 11.1 GB' in new, 'no room for a new copy of the game: ' + new); ok('needs 2.1 GB' in again, 'no room after an update, where nothing is copied: ' + again)
    if PKG:
        kit = os.path.join(PKG, 'engine', 'kit'); his = ipra.c_names(os.path.join(kit, 'src')); ok(his == ours, 'the package: its kit names %d, our tree %d' % (len(his), len(ours)))
        with open(os.path.join(kit, 'kit.json'), encoding='utf-8') as f: ok(a in json.load(f)['tools'], "the package: kit.json has the headers' stamp")
finally: shutil.rmtree(top, ignore_errors=True)
print('%d wrong' % len(bad)); sys.exit(1 if bad else 0)
