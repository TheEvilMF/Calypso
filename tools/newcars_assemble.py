"""Puts the three new cars together on the player's PC: our own pieces (part of the download) and what is the game's, taken from his own disc.

  python -I newcars_assemble.py <set> <disc> <out> [--check]       e.g.  engine\\newcars.pack  game\\disc  newcars
  python -I newcars_assemble.py --root <folder> [--check]          the same three places below <folder> (a tree of the project: the set from lab/cars/ship)

  <set>   newcars.pack, or the folder it was made of              <disc>  holds PS3_GAME\\USRDIR and, over it, game\\BCUS98106\\USRDIR (1.06)
  <out>   gets <car>\\<path below USRDIR> for every file and newcars.stamp
  --check only looks, changes nothing: 0 = all there and right, 1 = something is to be made
It makes what is missing or not right; what is right is not touched. It can be ended at any moment and called again, also just to repair. No internet, nothing but Python; one second of one processor core, 3 to 5 seconds with the writing, 100 MB of memory.

Output: `cars <done> <total> <name>` for the bar, four a second at most; every other line is a sentence for the player.
Ends with 0 all cars are there | 1 some could not be made | 2 the game's own files are missing or damaged | 4 no room | 5 no memory | 6 Windows does not let us write, a file is in use | 7 our own part is damaged.
Whatever happens the game starts: a car that is not complete is not in newcars.stamp, and the program shows only what stands there.

How. For every finished file fill.json says: so many bytes of ours, then so many from this place on the disc, and so on; and the SHA-256 of the whole. Nothing is packed anew here, so
every PC gets the same bytes whatever its zlib does: blocks of an archive that hold bytes of the disc lie in it unpacked, the others come packed as they are.
Order: newcars.stamp goes away first; each file is written as <name>.part, read back, compared, renamed; newcars.stamp comes last. It carries the number of the set, which is built into the program too."""
import argparse, errno, hashlib, json, os, shutil, stat, struct, sys, time, zipfile, zlib
FORM = 1; STAMP = 'newcars.stamp'; BLOCK = 65536
HOMES = ('game/BCUS98106/USRDIR', 'PS3_GAME/USRDIR')                    # the update first, then the disc
AGAIN = 'Unpack the Calypso download once more over this folder.'


class Wrong(Exception):
    """something is not as it should be: a sentence for the player, how the program ends, and whether to go on with the next car"""
    def __init__(s, text, code=1, stop=False): super().__init__(text); s.text, s.code, s.stop = text, code, stop


def sha(b): return hashlib.sha256(b).hexdigest()
def show(p): return p.replace('/', '\\')


# ---- our part
class Set:
    """newcars.pack (a .zip whose files are stored as they are) or the same files in a folder"""
    def __init__(s, place):
        s.place = place
        try: s.zip = zipfile.ZipFile(place) if os.path.isfile(place) else None
        except (OSError, zipfile.BadZipFile): raise Wrong('Our part of the new cars is damaged (%s). %s' % (os.path.basename(place), AGAIN), 7) from None
        if not s.zip and not os.path.isdir(place): raise Wrong('Our part of the new cars is missing (%s). The game runs without it, with its own sixteen cars. %s' % (os.path.basename(place), AGAIN), 7)

    def read(s, name):
        if s.zip: return s.zip.read(name)
        with open(os.path.join(s.place, name), 'rb') as f: return f.read()

    def load(s):
        """-> (number of the set, [car]); car = fill.json, or {'car', 'name', 'wrong'}"""
        try: d = json.loads(s.read('set.json')); form, number, L = d['form'], d['set'], [(c['car'], c['name'], c['fill']) for c in d['cars']]; int(number, 16)
        except (ValueError, KeyError, TypeError, OSError, zipfile.BadZipFile): raise Wrong('Our part of the new cars is damaged. ' + AGAIN, 7) from None
        if form != FORM: raise Wrong('Our part of the new cars belongs to another version of Calypso. ' + AGAIN, 7)
        cars = []
        for car, name, want in L:
            try:
                b = s.read(car + '/fill.json')
                if sha(b) != want: raise ValueError
                c = json.loads(b)
            except (OSError, ValueError, KeyError, zipfile.BadZipFile): c = dict(car=car, name=name, files=[], wrong='our part of it is damaged. ' + AGAIN)
            cars.append(c)
        return number, cars


# ---- the disc
def member(path, name, first, length):
    """so many bytes from this place of a member of an archive of the game, unpacked the way the game does it; first stands at a block"""
    with open(path, 'rb') as f:
        h = f.read(32)
        if len(h) < 32 or h[:4] != b'PSAR': raise ValueError('no archive')
        toc, entry, n, block = struct.unpack('>4I', h[12:28])
        if entry != 30 or block != BLOCK or toc > 1 << 26 or toc < 32 + 30 * n: raise ValueError('unknown kind of archive')
        t = f.read(toc - 32); key = hashlib.md5(name.encode('latin1')).digest(); i = next((i for i in range(n) if t[30 * i:30 * i + 16] == key), None)
        if i is None or len(t) != toc - 32: raise ValueError('not in it')
        e = t[30 * i:30 * i + 30]; k, left, at = int.from_bytes(e[16:20], 'big'), int.from_bytes(e[20:25], 'big'), int.from_bytes(e[25:30], 'big'); out = []; k = 30 * n + 2 * k; here = 0
        while left > 0 and here < first + length:
            z = int.from_bytes(t[k:k + 2], 'big') or BLOCK; want = min(BLOCK, left); k += 2; at += z; here += want
            if here <= first: left -= want; continue
            f.seek(at - z); r = f.read(z)
            if len(r) != z: raise ValueError('cut short')
            if z != want: r = zlib.decompress(r)
            if len(r) != want: raise ValueError('damaged')
            out.append(r); left -= want
        return b''.join(out)


class Disc:
    """the player's copy of the game: gives the pieces fill.json asks for, each checked once"""
    def __init__(s, homes): s.homes, s.have = homes, {}

    def get(s, d):
        name = d.get('archive') or d['file']; key = (name, d.get('member'), d['at'], d['length'])
        if key not in s.have:
            seen = False
            for h in s.homes:
                p = os.path.join(h, name)
                if not os.path.isfile(p): continue
                seen = True
                try:
                    if 'archive' in d: b = member(p, d['member'], d['at'], d['length'])
                    else:
                        with open(p, 'rb') as f: f.seek(d['at']); b = f.read(d['length'])
                except (ValueError, OSError, zlib.error, struct.error): continue
                if len(b) == d['length'] and sha(b) == d['sha256']: s.have[key] = b; break
            else: raise Wrong('%s of your copy of the game is %s. Run the setup again with your disc image.' % (show(name), 'damaged, or not from the disc BCUS98106' if seen else 'missing'), 2)
        return s.have[key]


def filled(own, fill, disc):
    """the finished file: our bytes and the disc's in turn; fill = [[bytes of ours first, number in disc, offset there, length], ..], disc = {number: (where its piece begins, piece)}"""
    out, at = [], 0
    for skip, k, off, n in fill:
        out.append(own[at:at + skip]); at += skip; o, b = disc[k]; b = b[off - o:off - o + n] if off >= o else b''
        if len(b) != n: raise ValueError('hole outside of the source')
        out.append(b)
    out.append(own[at:]); return b''.join(out)


# ---- the finished files
def stamp(number, cars): L = ['%s %d %d %d %s' % (c['car'], f['length'], f['main'], f['video'], f['path']) for c in cars for f in c['files']]; return ('CALYPSO NEW CARS %d %s\n' % (FORM, number) + ''.join(x + '\n' for x in L) + 'END %d\n' % len(L)).encode('ascii')


def right(p, f):
    try:
        if os.stat(p).st_size != f['length']: return False
        with open(p, 'rb') as h: return sha(h.read()) == f['sha256']
    except OSError: return False


def patient(act, *a):
    """a virus scanner holds new files for a moment: try for two seconds"""
    for i in range(10):
        try: return act(*a)
        except PermissionError:
            if i == 9: raise
            time.sleep(.2)


def gone(p):
    try: os.chmod(p, stat.S_IWRITE | stat.S_IREAD)
    except OSError: pass
    try: patient(os.remove, p)
    except FileNotFoundError: pass


def write(p, b):
    """all or nothing: under another name, onto the drive, read back, renamed"""
    os.makedirs(os.path.dirname(p), exist_ok=True); t = p + '.part'
    if os.path.exists(t): gone(t)
    with open(t, 'xb') as f: f.write(b); f.flush(); os.fsync(f.fileno())
    with open(t, 'rb') as f: same = f.read() == b
    if not same: gone(t); raise Wrong('The drive did not keep what was written (%s). It may be failing.' % os.path.basename(p), 1, True)
    if os.path.exists(p): os.chmod(p, stat.S_IWRITE | stat.S_IREAD)
    patient(os.replace, t, p)


class Lock:
    """only one at a time; Windows opens it by itself when the program ends in whatever way"""
    def __init__(s, out):
        s.f = open(os.path.join(out, '.lock'), 'a+b')
        try: import msvcrt; s.f.seek(0); msvcrt.locking(s.f.fileno(), msvcrt.LK_NBLCK, 1)
        except ImportError: pass
        except OSError: s.f.close(); raise Wrong('The new cars are being made already by another window. Wait until it is done.', 1, True) from None


class Bar:
    def __init__(s, total): s.total, s.done, s.last, s.name = max(total, 1), 0, -9, ''; s.line()
    def line(s): print(('cars %d %d %s' % (s.done, s.total, s.name)).rstrip(), flush=True); s.last = time.monotonic()
    def add(s, n):
        s.done += n
        if time.monotonic() - s.last > .25: s.line()
    def end(s): s.done, s.name = s.total, ''; s.line()


def names(cars): return ', '.join(c['name'] for c in cars)


def run(ours, homes, out, only_look):
    number, cars = ours.load(); at = lambda c, f: os.path.join(out, c['car'], f['path']); sp = os.path.join(out, STAMP); found = b''; code = 0
    try:
        with open(sp, 'rb') as f: found = f.read()
    except OSError: pass
    size = lambda f: f['length'] >> 10; bar = Bar(sum(size(f) + size(f) // 10 for c in cars for f in c['files']))      # to look at a file is a tenth of the work of making it
    for c in cars:
        c['todo'] = []; bar.name = c['name']
        for f in c['files']:
            if not right(at(c, f), f): c['todo'].append(f)
            else: bar.add(size(f))                                       # nothing to make
            bar.add(size(f) // 10)
    for c in cars:                                                        # our part of a car is damaged, but the car was finished with this same set: it stays
        if 'wrong' in c and found.startswith(b'CALYPSO NEW CARS %d %s\n' % (FORM, number.encode())):
            L = [x.split(' ', 4) for x in found.decode('ascii', 'replace').splitlines() if x.startswith(c['car'] + ' ')]
            try: ok = bool(L) and all(os.stat(os.path.join(out, c['car'], x[4])).st_size == int(x[1]) for x in L)
            except (OSError, ValueError, IndexError): ok = False
            if ok: c['files'] = [dict(path=x[4], length=int(x[1]), main=int(x[2]), video=int(x[3])) for x in L]; print('%s: %s The car itself is complete and stays.' % (c['name'], c.pop('wrong')))
    good = lambda: [c for c in cars if 'wrong' not in c and not c['todo']]; whole = lambda: len(good()) == len(cars)
    if whole() and found == stamp(number, cars): bar.end(); print('The new cars are ready: %s.' % names(cars)); return code
    if only_look:
        for c in cars:
            if 'wrong' in c: print('%s is not there: %s' % (c['name'], c['wrong']))
            elif c['todo']: print('%s is not there yet: %d of %d files are missing or not right.' % (c['name'], len(c['todo']), len(c['files'])))
        if whole(): print('The new cars are there, but newcars.stamp is missing or of another version.')
        return 1
    if found: gone(sp)                                                    # from here on the game shows its own sixteen cars, until the new stamp is there
    for p in [sp] + [at(c, f) for c in cars for f in c['files']]:
        if os.path.exists(p + '.part'): gone(p + '.part')                   # of a run that was stopped
    need = sum(f['length'] for c in cars for f in c['todo']); free = shutil.disk_usage(out).free
    if need + (20 << 20) > free: raise Wrong('There is not enough room on the drive: the new cars need %d MB, %d MB are free.' % ((need >> 20) + 21, free >> 20), 4, True)
    disc = Disc(homes)
    for c in cars:
        if 'wrong' in c: code = 7; print('%s cannot be made: %s' % (c['name'], c['wrong']), flush=True); continue
        if not c['todo']: continue
        bar.name = c['name']
        try:
            try: own = ours.read(c['car'] + '/own.bin')
            except (OSError, KeyError, zipfile.BadZipFile): own = b''
            if len(own) != c['own']['length'] or sha(own) != c['own']['sha256']: raise Wrong('our part of it is damaged. ' + AGAIN, 7)
            for f in list(c['todo']):
                o, z, n = f['own']; src = {k: (c['disc'][k]['at'], disc.get(c['disc'][k])) for k in sorted({x[1] for x in f['fill']})}
                try: b = filled(zlib.decompress(own[o:o + z]), f['fill'], src)
                except (ValueError, zlib.error): b = b''
                if len(b) != f['length'] or sha(b) != f['sha256']: raise Wrong('its pieces do not fit together (%s). %s' % (show(f['path']), AGAIN), 7)
                write(at(c, f), b); c['todo'].remove(f); bar.add(size(f))
        except Wrong as e:
            if e.stop: raise
            c['wrong'] = e.text; code = code or e.code; print('%s cannot be made: %s' % (c['name'], e.text), flush=True)
    if good(): write(sp, stamp(number, good()))
    if whole(): bar.end(); print('The new cars are ready: %s.' % names(cars)); return code
    print(('The new cars that are ready: %s. ' % names(good()) if good() else 'The new cars are not there. ') + 'The game starts all the same.'); return code or 1


def main():
    for s in (sys.stdout, sys.stderr): s.reconfigure(encoding='utf-8', errors='replace')
    a = argparse.ArgumentParser(description='Puts the new cars together from our part and the player\'s own disc.'); a.add_argument('places', nargs='*', metavar='<set> <disc> <out>'); a.add_argument('--root'); a.add_argument('--check', action='store_true'); a = a.parse_args()
    if len(a.places) == 3: ours, disc, out = map(os.path.abspath, a.places)
    elif a.places or not a.root: print(__doc__); return 1
    else:
        root = os.path.abspath(a.root.strip('"')); disc, out = os.path.join(root, 'game', 'disc'), os.path.join(root, 'newcars')
        L = [os.path.join(root, x) for x in ('engine/newcars.pack', 'lab/cars/ship', '../../cars/ship')]; ours = next((p for p in L if os.path.exists(p)), L[0])
    homes = [os.path.join(disc, h) for h in HOMES]; still = 'The game starts all the same, with its own cars.'
    try:
        if a.check: return run(Set(ours), homes, out, True)
        s = Set(ours); os.makedirs(out, exist_ok=True); lock = Lock(out)
        try: return run(s, homes, out, False)
        finally: lock.f.close()
    except Wrong as e: print(e.text); return e.code
    except MemoryError: print('Not enough memory to make the new cars. Close other programs and run the setup again. ' + still); return 5
    except OSError as e:
        f = str(e.filename or '').removesuffix('.part'); what = ' (%s)' % show(os.path.relpath(f, os.path.dirname(out))) if f.startswith(out) else ''
        if e.errno == errno.ENOSPC or getattr(e, 'winerror', 0) in (39, 112): print('The drive is full. Make room and run the setup again. ' + still); return 4
        if isinstance(e, PermissionError): print('Windows does not let us write here%s. Close the game if it runs. If that is not it, a virus scanner may hold the file, or the folder needs a place of your own, for example D:\\Games. %s' % (what, still)); return 6
        print('The new cars could not be written%s: %s. %s' % (what, e.strerror or type(e).__name__, still)); return 6
    except KeyboardInterrupt: print('Stopped. Run the setup again to finish the new cars. ' + still); return 1


if __name__ == '__main__': sys.exit(main())
