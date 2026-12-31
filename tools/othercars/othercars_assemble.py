# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Makes the full cars the others are shown as (fullcar.py) on the player's PC, from his own disc and, for the new cars, from newcars\\.

  python -I othercars_assemble.py <disc> <newcars> <out> [--check] [--jobs n]      e.g.  game\\disc  newcars  othercars
  python -I othercars_assemble.py --root <folder> [--check]                        the same three places below <folder>

Behind newcars_assemble.py. Makes only what is missing or was made from other files or by another version of this program; about 5 seconds of one core a car, at most four at a time, 2 minutes with one.
othercars.stamp goes away first and comes last; the program takes only what stands in it (twistedmetal/src/tm_fullcars.cpp). Whatever happens the game starts: a car that is not there looks as on the console.
Output: `cars <done> <total> <name>` for the bar; every other line is a sentence for the player. Ends with 0 all there | 1 some could not be made (or, with --check, something is to be made) | 2 the game's files are missing | 4 no room | 6 no writing."""
import argparse, errno, glob, hashlib, json, os, shutil, sys, tempfile, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
CARS = 'darkside crimson bullet tankcar sweet towtruck cab muscle suv roadboat classic esport ambu commvan hearse axel heli'.split()
HOMES = ('game/BCUS98106/USRDIR', 'PS3_GAME/USRDIR'); STAMP, LIST = 'othercars.stamp', 'othercars.json'

def print_of(paths):
    """number of what a car is made from: our own program and the two archives (length and the first and last 64 KB: the setup has checked the whole)"""
    h = hashlib.sha256()
    for p in sorted(glob.glob(os.path.join(os.path.dirname(os.path.abspath(__file__)), '*.py'))): h.update(open(p, 'rb').read().replace(b'\r\n', b'\n'))
    for p in paths:
        with open(p, 'rb') as f: n = os.path.getsize(p); h.update(str(n).encode() + f.read(65536)); f.seek(max(0, n - 65536)); h.update(f.read())
    return h.hexdigest()

def one(name, near, far, out):
    """-> (name, length, what went wrong)"""
    import psarc_make as P, fullcar
    tmp = tempfile.mkdtemp(prefix='make_', dir=out)
    try:
        for k, p in (('cars', near), ('rcars', far)):
            d = os.path.join(tmp, k + '_' + name); os.mkdir(d)
            for n, b in P.read(p)[1]: open(os.path.join(d, os.path.basename(n)), 'wb').write(b)
        bad = fullcar.make(os.path.join(tmp, 'cars_' + name), os.path.join(tmp, 'rcars_' + name), os.path.join(tmp, 'full'), lambda t: None)[1]
        if bad: return name, 0, bad[0]
        def light(d): z = zlib.compress(d, 3); return z if len(z) < len(d) else d      # read once a match, packed once: quick rather than small
        P.squeeze = light; mem = P.from_folder(os.path.join(tmp, 'full'), None, None, True); bad = P.check(mem)
        if bad: return name, 0, bad[0]
        b = P.build(mem); t = os.path.join(out, name + '.part')
        with open(t, 'wb') as f: f.write(b); f.flush(); os.fsync(f.fileno())
        os.replace(t, os.path.join(out, name + '.psarc')); return name, len(b), ''
    except OSError as e: return name, 0, e
    except Exception as e: return name, 0, '%s: %s' % (type(e).__name__, e)
    finally: shutil.rmtree(tmp, ignore_errors=True)

def ours(new):
    """the new cars there are: those in newcars.stamp, whatever their number"""
    try: L = open(os.path.join(new, 'newcars.stamp'), encoding='utf-8').read().split('\n')[1:]
    except (OSError, ValueError): return []
    return list(dict.fromkeys(l.split(' ')[0] for l in L if l.count(' ') > 3 and l.split(' ')[0].isalnum()))

def find(disc, new):
    L = {}
    for c in CARS:
        p = [next((q for h in HOMES for q in [os.path.join(disc, h, k, c + '.psarc')] if os.path.isfile(q)), None) for k in ('cars', 'rcars')]
        if all(p): L[c] = p
    for c in ours(new):
        p = [os.path.join(new, c, k, c + '.psarc') for k in ('cars', 'rcars')]
        if all(map(os.path.isfile, p)): L[c] = p
    return L

def main():
    for s in (sys.stdout, sys.stderr): s.reconfigure(encoding='utf-8', errors='replace')
    a = argparse.ArgumentParser(); a.add_argument('places', nargs='*'); a.add_argument('--root'); a.add_argument('--check', action='store_true'); a.add_argument('--jobs', type=int, default=0); a = a.parse_args()
    if a.root: r = os.path.abspath(a.root.strip('"')); a.places = [os.path.join(r, 'game', 'disc'), os.path.join(r, 'newcars'), os.path.join(r, 'othercars')]
    if len(a.places) != 3: print(__doc__); return 1
    disc, new, out = map(os.path.abspath, a.places); L = find(disc, new); still = 'The game starts all the same; the others\' cars look as on the console.'
    if not any(c in L for c in CARS): print('The cars of your copy of the game are missing. Run the setup again with your disc image. ' + still); return 2
    want = {c: print_of(p) for c, p in L.items()}; done = {}
    try: done = json.load(open(os.path.join(out, LIST), encoding='utf-8'))
    except (OSError, ValueError): pass
    size = lambda c: os.path.getsize(os.path.join(out, c + '.psarc')) if os.path.isfile(os.path.join(out, c + '.psarc')) else -1
    done = {c: v for c, v in done.items() if c in want and v[0] == want[c] and v[1] == size(c)}; todo = [c for c in L if c not in done]
    text = lambda: 'CALYPSO OTHER CARS 1\n' + ''.join('%s.psarc %d\n' % (c, done[c][1]) for c in L if c in done) + 'END %d\n' % len(done)
    def stamp_right():
        try: return open(os.path.join(out, STAMP), encoding='utf-8').read() == text()
        except OSError: return False
    if a.check: return 1 if todo or not stamp_right() else 0
    if not todo and stamp_right(): return 0
    wrong = 0
    try:
        os.makedirs(out, exist_ok=True); p = os.path.join(out, STAMP)
        if os.path.exists(p): os.remove(p)
        for d in glob.glob(os.path.join(out, 'make_*')): shutil.rmtree(d, ignore_errors=True)
        jobs = a.jobs or max(1, min(4, (os.cpu_count() or 2) // 2)); n = 0
        def take(r):
            nonlocal wrong, n
            name, length, why = r; n += 1; print('cars %d %d %s' % (n, len(todo), name), flush=True)
            if length: done[name] = [want[name], length]; return
            if isinstance(why, OSError) and why.errno in (errno.ENOSPC, errno.EACCES, errno.EPERM): raise why
            wrong += 1; print('%s could not be made (%s): the others\' %s looks as on the console.' % (name, why, name))
        if jobs == 1 or len(todo) == 1:
            for c in todo: take(one(c, *L[c], out))
        else:
            from concurrent.futures import ProcessPoolExecutor, as_completed
            with ProcessPoolExecutor(jobs) as pool:
                for f in as_completed([pool.submit(one, c, *L[c], out) for c in todo]): take(f.result())
        for name, t in ((LIST, json.dumps(done)), (STAMP, text())):
            q = os.path.join(out, name); open(q + '.part', 'w', encoding='utf-8', newline='\n').write(t); os.replace(q + '.part', q)
    except OSError as e:
        if e.errno == errno.ENOSPC or getattr(e, 'winerror', 0) in (39, 112): print('The drive is full. Make room and run the setup again. ' + still); return 4
        print('Windows does not let us write here (%s). Close the game if it runs, then run the setup again. %s' % (e.strerror, still)); return 6
    except KeyboardInterrupt: print('Stopped. Run the setup again to finish the others\' cars. ' + still); return 1
    return 1 if wrong else 0


if __name__ == '__main__': sys.exit(main())
