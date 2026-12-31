# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The setup on a player's PC: from his disc to a game that is ready to play. Calypso.exe starts it, unseen, with the Python in engine\\kit.

  python -I -X utf8 setup_player.py look <disc image, folder or a file in it> [key]       one line of JSON: what it is (Setup.cs shows it)
  python -I -X utf8 setup_player.py run  <the same> [key]                                 the whole setup; what is done already is not done again
  --home <folder>   where the game goes (default: the folder above engine\\)       --until build|last|start   stops before the last steps, or before the game's first start (tests; also CALYPSO_SETUP_UNTIL)

What `run` prints (DESIGN.md 2.1), at most four lines a second for each lane:
  disc|update|build|last <done> <total> <text>        left <seconds>        note <text>        ready
  stop <code> <headline>|<sentence>                   and then it ends with that code: 1 our own fault, 2 the disc, 3 this PC, 4 no room, 5 no memory, 6 a file is blocked, 7 parts of Calypso are missing
What it reads: `pause`, `go`, `stop`. When the pipe closes (Calypso is gone) it ends, and Windows ends everything it started with it (a job object).

No step counts as done because its program ended with 0: `outcome` looks at what is really there afterwards (the disc's files, the update, the game's program, the game file, the cars, the sound decoder,
the shader store) and stops with one sentence and the name of the log. What the game can do without (the new cars, the others' cars) stops the setup once; when it fails again, the setup goes on and says so.

Everything is written under another name first and renamed when it is whole, so it may be ended at any moment, also by a power cut. Three lanes run at the same time (disc, update, build); the build
needs only the newest of Sony's packages, so it starts seconds after the button. The player's disc is only read, never linked, never changed.

Layout: engine\\kit\\{python, rust, clang, src, own, kit.json}; the player's files: game\\disc, game\\program\\EBOOT.ELF, game\\code\\<id>.dat, newcars\\, updates\\pkg, setup\\{state.json, disc.done, units\\, work\\}."""
import ctypes, errno, hashlib, json, os, shutil, struct, subprocess, sys, threading, time, urllib.error, urllib.request, zlib
from ctypes import wintypes as W
HERE = os.path.dirname(os.path.abspath(__file__)); SRC = os.path.dirname(os.path.dirname(HERE)); KIT = os.path.dirname(SRC); ENGINE = os.path.dirname(KIT)      # engine\kit\src\tools\player
sys.path[:0] = [HERE, os.path.dirname(HERE)]
MB = 1 << 20; S = 2048; NOWIN = 0x08000000
SKIP = ('PS3_UPDATE/',)                       # the console's own update: nothing for us
BUSY = (5, 32, 33, 303, 1224)                 # Windows: somebody holds the file for a moment
k32 = ctypes.WinDLL('kernel32', use_last_error=True)


def room(at): made = os.environ.get('CALYPSO_FREE_MB', ''); return int(made) * 1000000 if made.isdigit() else shutil.disk_usage(at).free      # (CALYPSO_FREE_MB: a made-up number, for tests)


class Stop(Exception):
    def __init__(s, code, head, text): super().__init__(head); s.code, s.head, s.text = code, head, text


def why(e):
    """what a fault of Windows means to the player"""
    if isinstance(e, Stop): return e
    n = getattr(e, 'winerror', None) or 0; f = os.path.basename(str(getattr(e, 'filename', '') or ''))
    if n in (112, 39) or getattr(e, 'errno', 0) == errno.ENOSPC: return Stop(4, 'THE DRIVE IS FULL', 'Make some room on it, then go on. Nothing is lost.')
    if n in (1455, 1450) or isinstance(e, MemoryError): return Stop(5, 'NOT ENOUGH MEMORY', 'Close other programs, then go on.')
    if n in (225, 226): return Stop(6, 'YOUR ANTIVIRUS TOOK A FILE AWAY', 'Open it, look at its history and choose Restore. File: ' + f)
    if n in BUSY: return Stop(6, 'A FILE IS IN USE', 'Another program holds it, or Windows protects the folder. Close it, then go on. File: ' + f)
    if n in (433, 1006, 1167, 55, 59, 64, 53, 67): return Stop(2, 'WHERE IS YOUR DISC?', 'The drive it lies on is gone. Plug it in again, then go on. What is done stays.')
    if n in (21, 23, 1117, 483): return Stop(2, 'THE DISC IMAGE HAS A BAD SPOT', 'This PC cannot read all of it. Copy the disc again, then show it here. What is done stays.')
    return None


# ---------------------------------------------------------------- telling Calypso, hearing Calypso
out_lock = threading.Lock(); last_said = {}; rests = [0.0, 0.0]; going = threading.Event(); going.set(); over = threading.Event(); fault = []

def clock(): return (rests[1] or time.monotonic()) - rests[0]                      # stands still while he has it paused

def say(line):
    with out_lock: sys.stdout.write(line.replace('\n', ' ') + '\n'); sys.stdout.flush()

def log(text): sys.stderr.write('%s %s\n' % (time.strftime('%H:%M:%S'), text)); sys.stderr.flush()

class Lane:
    """one of the bars: work done, work in all, and how fast it goes"""
    def __init__(s, name, total=1, guess=0): s.name, s.done, s.total, s.guess, s.t0, s.d0, s.text, s.over, s.lock, s.even = name, 0, total, guess, 0, 0, '', False, threading.Lock(), True
    def begin(s, total, done=0): s.total, s.done, s.d0, s.t0 = max(total, 1), done, done, clock(); s.show(True)
    def add(s, n, text=None):
        with s.lock: s.done = min(s.total, s.done + n)
        if text is not None: s.text = text
        s.show()
    def show(s, now=False):
        t = time.monotonic()
        if now or t - last_said.get(s.name, 0) >= .25: last_said[s.name] = t; say('%s %d %d %s' % (s.name, s.done, s.total, s.text))
    def end(s, text='Done'): s.done, s.text, s.over = s.total, text, True; s.show(True)
    def left(s):
        if s.over: return 0
        got, t = s.done - s.d0, clock() - s.t0 if s.t0 else 0
        return (s.total - s.done) * t / got if s.t0 and t > 8 and got > s.total * .01 and s.even else max(s.guess - t, 20 if s.even else 600)

def hear():
    for line in sys.stdin:
        w = line.strip()
        if w == 'pause' and going.is_set(): rests[1] = time.monotonic(); going.clear(); [suspend(p, True) for p in list(children)]
        elif w == 'go' and not going.is_set(): rests[0] += time.monotonic() - rests[1]; rests[1] = 0.0; [suspend(p, False) for p in list(children)]; going.set()
        elif w == 'stop': break
    os._exit(0)                                # the job object takes the rest along

def step():                                    # asked between two pieces of work
    going.wait()
    if over.is_set(): raise SystemExit


# ---------------------------------------------------------------- programs
children = set()

def suspend(p, on):
    nt = ctypes.WinDLL('ntdll')
    try: (nt.NtSuspendProcess if on else nt.NtResumeProcess)(W.HANDLE(int(p._handle)))
    except Exception: pass

def one_job():
    """whatever we start ends with us, however we end"""
    class B(ctypes.Structure): _fields_ = [('a', ctypes.c_int64 * 2), ('flags', W.DWORD), ('b', ctypes.c_size_t * 2), ('c', W.DWORD), ('d', ctypes.c_size_t), ('e', W.DWORD * 2)]
    class X(ctypes.Structure): _fields_ = [('basic', B), ('io', ctypes.c_uint64 * 6), ('m', ctypes.c_size_t * 4)]
    k32.CreateJobObjectW.restype = W.HANDLE; j = W.HANDLE(k32.CreateJobObjectW(None, None)); x = X(); x.basic.flags = 0x2000; k32.GetCurrentProcess.restype = W.HANDLE
    if not (k32.SetInformationJobObject(j, 9, ctypes.byref(x), ctypes.sizeof(x)) and k32.AssignProcessToJobObject(j, W.HANDLE(k32.GetCurrentProcess()))): log('no job object: %d' % ctypes.get_last_error())
    k32.SetPriorityClass(W.HANDLE(k32.GetCurrentProcess()), 0x4000)                  # below normal: the PC stays usable
    k32.SetErrorMode(0x8003)                                                        # a program of ours that does not start: our sentence, not a box of Windows'
    k32.SetThreadExecutionState(0x80000001)                                         # and does not go to sleep
    return j

def run(cmd, cwd=None, env=None, line=None):
    """-> (end code, the last of what it printed); `line` gets every line of stdout at once"""
    p = subprocess.Popen(cmd, cwd=cwd, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace', creationflags=NOWIN)
    children.add(p); tail = []
    if over.is_set(): p.kill()                       # another lane stopped the setup while this one started: say so now, not after minutes of work nobody needs
    try:
        for l in p.stdout:
            tail.append(l); del tail[:-60]
            if line: line(l.rstrip('\n'))
        rc = p.wait(); step(); return rc, ''.join(tail)
    finally: children.discard(p)

def free_memory():
    class M(ctypes.Structure): _fields_ = [('n', W.DWORD), ('load', W.DWORD)] + [(x, ctypes.c_uint64) for x in ('all', 'free', 'page', 'pagefree', 'v', 'vf', 'x')]
    m = M(); m.n = ctypes.sizeof(m); k32.GlobalMemoryStatusEx(ctypes.byref(m)); return min(m.free, m.pagefree)


# ---------------------------------------------------------------- files
def patient(f, *a):
    """rename, delete: a scanner or an indexer opens every new file for a moment"""
    t = time.monotonic(); wait = .1
    while True:
        try: return f(*a)
        except OSError as e:
            if getattr(e, 'winerror', 0) not in BUSY or time.monotonic() - t > 30: raise
            time.sleep(wait); wait = min(wait * 2, 5)

def to_disk(path):
    """what lies in this file is on the drive when this returns, not only on its way there. Held by a virus scanner just now: then it goes there by itself, as always (Setup.made looks before it is used)"""
    try:
        with open(path, 'r+b') as f: os.fsync(f.fileno())
    except OSError: pass

def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True); part = path + '.part'
    with open(part, 'wb') as f: f.write(data); f.flush(); os.fsync(f.fileno())
    patient(os.replace, part, path)

def sha(path, kind='sha256'):
    with open(path, 'rb') as f: return hashlib.file_digest(f, kind).hexdigest()

def size(path):
    try: return os.path.getsize(path)
    except OSError: return -1

def gone(path): shutil.rmtree(path, ignore_errors=True)


def tail(path, n=12):
    """the last lines of a log, for setup.txt: it is what he sends us"""
    try: return '\n'.join(open(path, encoding='utf-8', errors='replace').read().splitlines()[-n:])
    except OSError as e: return str(e)

def shaders_in(path):
    """how many of the game's compiled shaders the store holds (ps3recomp/libs/video/rsx_store.h: "CSTORE1", then {magic, kind, key u64, length, check} + data, filled up to 8). -1: there is no store"""
    try: b = open(path, 'rb').read()
    except OSError: return -1
    at, n = 16, 0
    if b[:7] != b'CSTORE1': return -1
    while at + 24 <= len(b):
        magic, kind, _, length, _ = struct.unpack_from('<IIQII', b, at)
        if magic != 0x43525453 or at + 24 + length > len(b): at += 8; continue
        n += kind in (0x56, 0x50) and length > 0; at += 24 + length + 7 & ~7                  # 'V', 'P'
    return n


# ---------------------------------------------------------------- the disc
class Folder:
    """an unpacked disc: PS3_GAME, the folder above it, or somewhere inside"""
    def __init__(s, p):
        p = os.path.abspath(p); at = p; s.top = None
        while True:                             # upwards, then down two levels
            if os.path.isfile(os.path.join(at, 'PS3_GAME', 'PARAM.SFO')): s.top = at; break
            up = os.path.dirname(at)
            if up == at: break
            at = up
        for d, sub, _ in os.walk(p):
            if s.top or d[len(p):].count(os.sep) > 2: sub.clear(); continue
            if os.path.isfile(os.path.join(d, 'PS3_GAME', 'PARAM.SFO')): s.top = d
        s.files = {}
        for d, _, names in os.walk(s.top) if s.top else []:
            for n in names: f = os.path.join(d, n); r = os.path.relpath(f, s.top).replace('\\', '/'); s.files.update({r: size(f)} if r.startswith('PS3_') else {})
    def read(s, name):
        with open(os.path.join(s.top, *name.split('/')), 'rb') as f:
            while b := f.read(4 * MB): yield b
    def head(s, name):
        with open(os.path.join(s.top, *name.split('/')), 'rb') as f: return f.read(S)

class Locked:
    """an image, open or locked. A sector lies between two open regions = it is locked; its number starts the chain, so every sector opens for itself."""
    def __init__(s, p, key=None):
        import disc_id
        s.id, s.path, s.key = disc_id, p, key; im = disc_id.Image(p); fs, _ = disc_id.files(im, p); s.at = {n: v for n, v in fs.items()}; s.files = {n: z for n, (a, z) in fs.items()}; s.plain = disc_id.table(im) if key else []
    def read(s, name):
        im = s.id.Image(s.path); a, z = s.at[name]
        while z > 0:
            n = min(4 * MB, z); full = (n + S - 1) // S * S; b = im.rd(a, full)
            if len(b) < n: raise Stop(2, 'THIS IMAGE IS NOT COMPLETE', 'Its end is missing. Copy the disc again.')
            if s.plain: b = s.open(a, b)
            yield b[:n]
            a += full // S; z -= n
        for f, _ in im.parts: f.close()
    def open(s, lba, b):
        n = len(b) // S; shut = [not any(x <= lba + i <= y for x, y in s.plain) for i in range(n)]
        if not any(shut): return b
        from Crypto.Cipher import AES
        b = b[:n * S]; m = bytearray(16 + len(b)); m[16:] = b; m = m[:len(b)]; nums = [struct.pack('>I', lba + i) for i in range(n)]      # what each block is mixed with: the locked block before it, or the sector's number
        for c in range(16): m[c::S] = bytes(n) if c < 12 else bytes(x[c - 12] for x in nums)
        o = (int.from_bytes(AES.new(s.key, AES.MODE_ECB).decrypt(b), 'little') ^ int.from_bytes(m, 'little')).to_bytes(len(b), 'little')
        return o if all(shut) else b''.join((o if shut[i] else b)[i * S:i * S + S] for i in range(n))

def right(which='disc.crc'):
    """disc.crc (update.crc: the installed update 1.06): size and checksum of every file as our disc has it, by a checksum of its name (no name of the game's stands in it). A disc that differs is said, not refused."""
    try: b = open(os.path.join(HERE, which), 'rb').read()
    except OSError: return {}
    return {n: (z, c) for n, z, c in struct.iter_unpack('<QQI', b)}

name_no = lambda n: int.from_bytes(hashlib.sha256(n.encode()).digest()[:8], 'little')

def installed_update(disc):
    """The update 1.06 as an emulator has it installed: {name: file}, every one of them as in our list, or None. Looked for beside the disc and in the folders above it: BCUS98106, game\\BCUS98106,
    dev_hdd0\\game\\BCUS98106, and where an RPCS3 found there says its dev_hdd0 is (config\\vfs.yml). Only read."""
    know = right('update.crc'); at = os.path.abspath(disc); tops = []
    if not know: return None
    for _ in range(6):
        tops.append(at); up = os.path.dirname(at)
        if up == at: break
        at = up
    for t in tops[:3]:                          # an emulator's folder that lies beside the disc
        try: tops += [e.path for e in os.scandir(t) if e.is_dir() and os.path.isfile(os.path.join(e.path, 'rpcs3.exe'))]
        except OSError: pass
    for t in list(tops):
        try: y = open(os.path.join(t, 'config', 'vfs.yml'), encoding='utf-8', errors='replace').read(20000)
        except OSError: continue
        v = dict(l.split(':', 1) for l in y.splitlines() if ':' in l); v = {k.strip().strip('"\'').strip('/$()'): x.strip().strip('"\'') for k, x in v.items()}
        hdd = v.get('dev_hdd0', '').replace('$(EmulatorDir)', (v.get('EmulatorDir') or t) + '/')
        if hdd: tops.append(os.path.dirname(os.path.abspath(hdd))); tops.append(os.path.abspath(hdd))
    for t in dict.fromkeys(tops):
        for sub in ((), ('game',), ('dev_hdd0', 'game')):
            d = os.path.join(t, *sub, 'BCUS98106'); have = {}
            if not os.path.isfile(os.path.join(d, 'USRDIR', 'EBOOT.BIN')) or not os.path.isfile(os.path.join(d, 'PARAM.SFO')): continue
            try:
                for a, _, n in os.walk(d):
                    for f in (os.path.join(a, x) for x in n):
                        r = os.path.relpath(f, d).replace('\\', '/'); want = know.get(name_no(r))
                        if want and size(f) == want[0]: have[r] = f
                if len(have) != len(know): log('an installed update that is not whole or not 1.06: %d of %d files' % (len(have), len(know))); continue
                return have
            except OSError as e: log('an installed update that cannot be read: %s' % e)

def write_right_update(path):
    """for us: makes update.crc from the five updates laid over each other"""
    out = []
    for a, _, n in os.walk(path):
        for f in (os.path.join(a, x) for x in n if not x.startswith('.')): b = open(f, 'rb').read(); out.append(struct.pack('<QQI', name_no(os.path.relpath(f, path).replace('\\', '/')), len(b), zlib.crc32(b)))
    open(os.path.join(HERE, 'update.crc'), 'wb').write(b''.join(sorted(out))); print('%d files' % len(out)); return 0

def write_right(path):
    """for us: makes disc.crc from a good image"""
    d = Locked(path); out = []
    for n in sorted(n for n in d.files if not n.startswith(SKIP)):
        c = 0
        for b in d.read(n): c = zlib.crc32(b, c)
        out.append(struct.pack('<QQI', name_no(n), d.files[n], c))
    open(os.path.join(HERE, 'disc.crc'), 'wb').write(b''.join(sorted(out))); print('%d files' % len(out)); return 0

def key_of(text, near):
    """32 letters, a .dkey file, or the one that lies beside the image. The key is never written down and never printed."""
    def clean(t):
        t = ''.join(c for c in t if c in '0123456789abcdefABCDEF'); return bytes.fromhex(t) if len(t) == 32 else None
    if text and os.path.isfile(text): return clean(open(text, encoding='latin1').read(200))
    if text: return clean(text)
    d = os.path.dirname(os.path.abspath(near)); stem = os.path.basename(near).split('.')[0].lower()
    if os.path.isdir(near): return None
    for n in sorted((n for n in os.listdir(d) if n.lower().endswith('.dkey') and size(os.path.join(d, n)) < 200), key=lambda n: not n.lower().startswith(stem)): return clean(open(os.path.join(d, n), encoding='latin1').read(200))

NO = lambda head, text: {'ok': False, 'head': head, 'text': text}

def look(path, key=None):
    """-> {ok, head, text, kind, bytes, files, needKey}"""
    import disc_id
    if not os.path.exists(path): return NO('WHERE IS YOUR DISC?', 'It is not there any more: ' + path)
    low = path.lower()
    if low.endswith(('.zip', '.7z', '.rar')): return NO('UNPACK IT FIRST', 'This file is packed. Unpack it, then show us what was inside.')
    if low.endswith(('.dkey', '.key', '.ird')): return NO('THAT IS THE KEY', 'Now show us the disc image itself.')
    if os.path.isdir(path) or not low.endswith(('.iso', '.iso.0')):
        f = Folder(path if os.path.isdir(path) else os.path.dirname(path))
        if not f.top: return NO('THIS IS NOT A PS3 GAME', 'Pick the disc image (.iso) or the folder with PS3_GAME in it.')
        inf = disc_id.sfo(f.head('PS3_GAME/PARAM.SFO')); have = [(n, m) for n, m in disc_id.KNOWN if n in f.files]; ok = [any(f.head(n).startswith(x) for x in m) for n, m in have]
        a = {'kind': 'folder', 'path': f.top, 'files': len(f.files), 'bytes': sum(z for n, z in f.files.items() if not n.startswith(SKIP))}
        if have and not any(ok): return NO('THESE FILES ARE STILL LOCKED', 'They were taken out of a locked disc image. Show us that image itself.')
    else:
        try: r = disc_id.main(path, key)
        except (struct.error, IndexError, ValueError): return NO('THIS IS NOT A PS3 GAME', 'Pick the disc image (.iso) or the folder with PS3_GAME in it.')
        if 'answer' in r: return NO('THIS IS NOT A PS3 GAME', 'Pick the disc image (.iso) or the folder with PS3_GAME in it.')
        if not r['complete']: return NO('THIS IMAGE IS NOT COMPLETE', 'It should have %.1f GB. This one has %.1f GB. Copy it again.' % (r['needs bytes'] / 1e9, r['has bytes'] / 1e9))
        inf = r; a = {'kind': 'image', 'path': os.path.abspath(path), 'files': r['files'], 'bytes': sum(z for n, z in Locked(path).files.items() if not n.startswith(SKIP))}
        if r['locked'] == 'yes': a['locked'] = True
        elif r['locked'].startswith('yes'): return NO('THESE FILES ARE STILL LOCKED', 'This image was made from files that were still locked. Copy the disc again.')
        if a.get('locked') and not r.get('the key fits'): a['needKey'] = True; a['keyWrong'] = key is not None
    t = inf.get('TITLE_ID', '')
    if t != 'BCUS98106':
        if t in ('BCES01010', 'BCAS20213', 'BCJS30085') or 'twisted metal' in inf.get('TITLE', '').lower(): return NO('THIS IS NOT THE AMERICAN DISC', 'It says %s. Calypso needs the American one: BCUS-98106 is printed on its box.' % (t or '?'))
        return NO('THIS IS ' + (inf.get('TITLE') or 'ANOTHER GAME').replace('\n', ' ').upper(), 'Calypso plays Twisted Metal (2012) only.')
    if 'PS3_GAME/USRDIR/ui/ui.psarc' not in (f.files if a['kind'] == 'folder' else Locked(path).files): return NO('FILES ARE MISSING', 'Not all of the disc is there. Copy the disc again.')
    return {'ok': True, 'head': 'THIS IS THE ONE', 'text': 'The American version, BCUS-98106.', **a}


# ---------------------------------------------------------------- the setup
class Setup:
    def __init__(s, home, disc, key):
        s.home, s.disc, s.key = home, disc, key; s.kit = json.load(open(os.path.join(KIT, 'kit.json'), encoding='utf-8')); p = lambda *a: os.path.join(home, *a)
        s.id = s.kit['id']; s.work, s.units, s.vfs, s.elf, s.dat = p('setup', 'work'), p('setup', 'units'), p('game', 'disc'), p('game', 'program', 'EBOOT.ELF'), p('game', 'code', s.id + '.dat'); s.p = p
        s.lanes = [Lane('disc', guess=240), Lane('update', guess=120), Lane('build', guess=900), Lane('last', guess=90)]; s.have_program = threading.Event(); s.quiet = threading.Lock()
        s.env = {k: v for k, v in os.environ.items() if k.upper() in ('SYSTEMROOT', 'SYSTEMDRIVE', 'WINDIR', 'COMSPEC', 'NUMBER_OF_PROCESSORS', 'PROCESSOR_ARCHITECTURE', 'LOCALAPPDATA', 'APPDATA', 'USERPROFILE', 'PROGRAMDATA')}
        t = p('setup', 'tmp'); os.makedirs(t, exist_ok=True); s.env.update(PATH=os.path.join(os.environ.get('SYSTEMROOT', r'C:\Windows'), 'System32'), TEMP=t, TMP=t, PYTHONUTF8='1', PYTHONDONTWRITEBYTECODE='1')

    def copy_disc(s, L):
        src = Folder(s.disc['path']) if s.disc['kind'] == 'folder' else Locked(s.disc['path'], s.key if s.disc.get('locked') else None); rec = s.p('setup', 'disc.done'); done = {}
        if os.path.isfile(rec):
            for l in open(rec, encoding='utf-8').read().split('\n')[:-1]:            # a last line without its end does not count
                if l.count('\t') == 1: n, z = l.split('\t'); done[n] = int(z)
        todo = [n for n in src.files if not n.startswith(SKIP)]; to = lambda n: os.path.join(s.vfs, *n.split('/')); all_ = sum(src.files[n] for n in todo)
        if len({n.lower() for n in todo}) != len(todo) or any('..' in n.split('/') or ':' in n for n in todo): raise Stop(2, 'THIS IS NOT THE DISC', 'Its list of files is damaged. Copy the disc again.')
        know = right(); strange = s.p('setup', 'disc.odd'); odd = set(open(strange, encoding='utf-8').read().split('\n')) if os.path.isfile(strange) else set()
        have = {n for n in todo if done.get(n) == src.files[n] == size(to(n)) and n not in odd}; odd = set(); L.text = 'Copying the game'; L.begin(all_, sum(src.files[n] for n in have))
        lost = know.keys() - {name_no(n) for n in todo}
        if len(lost) > 20: raise Stop(2, 'FILES ARE MISSING', '%d of %d files are not there. Copy the disc again.' % (len(lost), len(know)))
        rest = [n for n in todo if n not in have]; order = (lambda n: ('/movies/' in n, src.at[n][0])) if s.disc['kind'] == 'image' else (lambda n: ('/movies/' in n, n))
        need = sum(src.files[n] for n in rest) + 2 * 1024 * MB          # (after an update nothing is copied: then it is only what the building takes for a while)
        if room(s.home) < need: raise Stop(4, 'NOT ENOUGH ROOM', 'The game needs %.1f GB of free room now. This drive has %.1f GB. Make some room, then go on.' % (need / 1e9, room(s.home) / 1e9))
        with open(rec, 'a', encoding='utf-8') as r:
            if r.tell(): r.write('\n')
            for n in sorted(rest, key=order):
                f = to(n); os.makedirs(os.path.dirname(f), exist_ok=True)
                for again in (False, True):          # not as our disc has it: read once more
                    got = c = 0
                    with open(f + '.part', 'wb') as o:
                        for b in src.read(n): step(); o.write(b); got += len(b); c = zlib.crc32(b, c); L.add(0 if again else len(b))
                    if know.get(name_no(n), (got, c)) == (got, c): break
                else: odd.add(n); log('not as expected: ' + n); write(strange, '\n'.join(sorted(odd)).encode())
                if got != src.files[n]: raise Stop(2, 'FILES ARE NOT AS EXPECTED', 'Copy the disc again. File: ' + n)
                patient(os.replace, f + '.part', f); r.write('%s\t%d\n' % (n, got)); r.flush()
        if not odd and os.path.isfile(strange): patient(os.remove, strange)
        if odd: say('note %s of your disc %s not as expected. The game may still work.' % (('1 file', 'is') if len(odd) == 1 else ('%d files' % len(odd), 'are')))
        L.end('The disc is copied' + (', %d of its files not as expected' % len(odd) if odd else ''))

    # ---- Sony's update
    def get_update(s, L):
        import setup_updates as U
        base = os.environ.get('CALYPSO_UPDATE_BASE') or U.BASE; pk = sorted(U.PACKAGES, key=lambda x: x[0] != '0106'); d = s.p('updates', 'pkg'); os.makedirs(d, exist_ok=True); L.text = 'Getting the game\'s update from PlayStation'
        near = [os.path.dirname(s.disc['path']), os.path.join(os.path.expanduser('~'), 'Downloads')]
        if os.path.isfile(s.p('setup', 'update.done')) and s.have_code(): L.end('Version 1.06'); s.have_program.set(); return
        if s.take_installed(L): return
        L.begin(sum(x[2] for x in pk))
        for ver, name, z, h in pk:
            step(); f = os.path.join(d, name)
            if not U.have(f, z, h):
                for o in near:
                    if U.have(os.path.join(o, name), z, h): shutil.copyfile(os.path.join(o, name), f + '.part'); patient(os.replace, f + '.part', f); L.add(z); break
                else: s.fetch(base + name, f, z, h, L)
            else: L.add(z)
            if ver == '0106':
                t = s.p('updates', 'v0106'); gone(t); rc, said = s.tool('ps3recomp/tools/pkg_extract.py', f, t); e = [os.path.join(a, 'EBOOT.BIN') for a, _, n in os.walk(t) if 'EBOOT.BIN' in n]
                if rc or not e: log(said); raise Stop(1, 'THE SETUP STOPPED', 'The update could not be opened. Go on: it is tried again.')
                write(s.p('updates', 'eboot', 'EBOOT.BIN'), open(e[0], 'rb').read()); gone(t); s.have_program.set()
        L.end('Version 1.06')

    def take_installed(s, L):
        """the update as an emulator has it: no download, also when PlayStation offers it no more. One file that is not right: all of it from PlayStation"""
        mark = s.p('setup', 'update.installed'); boot = s.p('updates', 'eboot', 'EBOOT.BIN')
        if os.path.isfile(mark) and os.path.isfile(boot): L.end('Version 1.06'); s.have_program.set(); return True
        have = installed_update(s.disc['path'])
        if not have: return False
        know = right('update.crc'); all_ = sum(size(f) for f in have.values())
        if room(s.home) < all_ + 300 * MB: return False
        was = L.text; L.text = 'Taking the update of your emulator'; L.begin(all_)
        for r, f in have.items():
            step()
            try: b = open(f, 'rb').read()
            except OSError as e: b = b''; log('%s: %s' % (r, e))
            if (len(b), zlib.crc32(b)) != know[name_no(r)]: log('the installed update is damaged: ' + r); L.text = was; return False
            write(boot if r == 'USRDIR/EBOOT.BIN' else os.path.join(s.vfs, 'game', 'BCUS98106', *r.split('/')), b); L.add(len(b))
        write(mark, b'1.06'); L.end('Version 1.06'); s.have_program.set(); return True

    def nothing_else(s):
        """trouble with the internet stops the setup only when the disc is copied and the build is done or waits for the update as well"""
        return s.lanes[0].over and (s.lanes[2].over or not s.have_program.is_set())

    def fetch(s, url, f, z, h, L):
        part = f + '.part'; tries = 0; bad = 0
        while True:
            at = max(size(part), 0)
            if at > z: os.remove(part); at = 0
            L.add(at); got = at
            try:
                if at < z:
                    q = urllib.request.Request(url, headers={'User-Agent': 'Mozilla/5.0 (PlayStation 3)', **({'Range': 'bytes=%d-' % at} if at else {})}); o = urllib.request.build_opener(urllib.request.ProxyHandler({})) if tries % 2 else urllib.request
                    with (o.open if tries % 2 else o.urlopen)(q, timeout=15) as r:
                        if at and r.status != 206: L.add(-at); got = at = 0
                        with open(part, 'ab' if at else 'wb') as w:
                            while b := r.read(256 * 1024): step(); w.write(b); got += len(b); L.add(len(b)); tries = 0
                if got >= z:
                    if size(part) == z and sha(part, 'sha1') == h: patient(os.replace, part, f); say('note '); return
                    bad += 1; os.remove(part); L.add(-got); log('%s arrived damaged (%d)' % (os.path.basename(f), bad))
                    if bad >= 3: raise Stop(1, 'THE UPDATE ARRIVES DAMAGED', 'Something on the way changes it. Try another connection.')
                    continue
            except (OSError, urllib.error.URLError) as e:
                if isinstance(e, urllib.error.HTTPError) and e.code in (404, 410, 403):
                    while not s.nothing_else(): step(); time.sleep(.5)
                    raise Stop(1, 'THE UPDATE IS NO LONGER THERE', 'PlayStation does not offer it any more. If you have its five files (.pkg), or the folder BCUS98106 of an emulator that has the update, put them beside your disc image and go on.') from None
                if why(e): raise
                log('%s: %s' % (os.path.basename(f), e))
            L.add(-got); tries += 1
            if tries > 8 and s.nothing_else(): raise Stop(1, 'THE UPDATE IS STILL MISSING', 'The game needs its update from PlayStation (165 MB). Check your internet, then go on.')
            if tries > 1: say('note NO INTERNET. The rest goes on, the update is tried again by itself.')
            for _ in range(2 * (0, 5, 15, 30, 60)[min(tries, 4)]): step(); time.sleep(.5)

    def tool(s, script, *a, line=None): return run([sys.executable, '-I', '-X', 'utf8', os.path.join(s.work if os.path.isdir(os.path.join(s.work, 'tools')) else SRC, *script.split('/')), *a], cwd=s.home, env=s.env, line=line)

    # ---- the game's code
    def have_program_file(s):
        """the 1.06 program, whole: every other byte in it than Sony's is seen"""
        import setup_game as G
        try: return G.program_sha1(s.elf) == G.PROGRAM_SHA1
        except (OSError, struct.error, ValueError): return False

    def have_code(s): return s.have_program_file() and os.path.isfile(s.dat) and run([os.path.join(ENGINE, 'maker.exe'), 'verify', s.dat, s.id], env=s.env)[0] == 0

    def build(s, L):
        texts = os.path.join(s.work, 'texts.done'); T = 100; L.text = 'Reading the game\'s program'; L.even = False; L.begin(5 * T)        # the steps of the translation are not equally long: no speed is taken from them, and what comes after them takes about ten minutes (left)
        if s.have_code(): L.end('Built for this PC'); return
        while not s.have_program.wait(.5): step()
        step()
        if not (os.path.isfile(texts) and open(texts).read() == s.kit['texts']):
            gone(s.work); shutil.copytree(SRC, s.work); os.makedirs(os.path.join(s.work, 'updates', 'eboot'), exist_ok=True); shutil.copyfile(s.p('updates', 'eboot', 'EBOOT.BIN'), os.path.join(s.work, 'updates', 'eboot', 'EBOOT.BIN'))
            n = str(max(1, min((os.cpu_count() or 4) - 1, int(free_memory() / (900 * MB))))); L.text = 'Translating the game\'s program'
            for script, ticks in (('tools/setup_game.py', 9), ('tools/setup_spu.py', 4)):
                rc, said = s.tool(script, '--root', s.work, '-j', n, line=lambda l, k=T / ticks: (log(l), l.startswith('  ') and L.add(int(k * (.75 if ticks == 9 else .25)))))
                if rc: log(said); s.room(); raise Stop(5 if 'MemoryError' in said else 1, *(('NOT ENOUGH MEMORY', 'Close other programs, then go on.') if 'MemoryError' in said else ('THE SETUP STOPPED', 'The game\'s program could not be translated. Restart the PC and open Calypso again: it goes on from there.')))
                step()
            write(texts, s.kit['texts'].encode())
        write(s.elf, open(os.path.join(s.work, 'twistedmetal', 'input', 'EBOOT.ELF'), 'rb').read())
        if not s.have_program_file(): gone(s.work); raise Stop(1, 'THE SETUP STOPPED', 'The game\'s program could not be read out of the update. Go on: it is tried again. The log is logs\\setup.txt.')
        s.compile(L, T)

    def compile(s, L, T):
        maker = os.path.join(ENGINE, 'maker.exe'); own = os.path.join(KIT, 'own'); prof = os.path.join(own, 'game.profdata'); rs = os.path.join(s.work, 'tmrs', 'recomp'); tm = os.path.join(s.work, 'twistedmetal'); slash = lambda p: p.replace('\\', '/')
        renv = {**s.env, 'CALYPSO_MAKER': 'rustc', 'CALYPSO_RUSTC': os.path.join(KIT, 'rust'), 'RUST_MIN_STACK': '4294967296', 'RUSTC_BOOTSTRAP': 'ppu_rt'}; stamp = s.kit['tools']
        def crate(name, src, ext=()):              # -> a unit: name, the text it is made of, how
            files = sorted(os.path.join(d, f) for d, _, n in os.walk(os.path.dirname(src)) for f in n if f.endswith('.rs')); h = hashlib.sha256((stamp + name).encode())
            for f in files: h.update(open(f, 'rb').read())
            for e in ext: h.update(e['key'].encode())
            u = {'name': name, 'key': h.hexdigest()[:32], 'file': 'lib%s-u.rlib' % name, 'weight': sum(map(size, files))}
            u['cmd'] = lambda to: ([maker, '--crate-name', name, '--edition=2021', src, '--crate-type', 'lib', '--emit=link', '-Copt-level=3', '-Cpanic=abort', '-Cembed-bitcode=no', '-Cextra-filename=-u', '-Ctarget-cpu=x86-64-v3', '-Cprofile-use=' + prof, '-Awarnings', '--out-dir', to, *[x for e in ext for x in ('--extern', '%s=%s' % (e['name'], s.unit(e)))]], renv)
            return u
        def spu(f, fast, ready=False):
            name = '_'.join(slash(f).split('/')[-2:])[:-2]; h = hashlib.sha256((stamp + name + str(fast)).encode() + open(f, 'rb').read())
            for x in sorted(os.listdir(os.path.dirname(f))):
                if x.endswith('.h'): h.update(open(os.path.join(os.path.dirname(f), x), 'rb').read())
            u = {'name': name, 'key': h.hexdigest()[:32], 'file': name + '.obj', 'weight': size(f) * 2}; clang = os.path.join(KIT, 'clang'); deep = slash(s.work).count('/') + 1
            inc = [x for d in ('twistedmetal/src', 'ps3recomp/runtime/ppu', 'ps3recomp/runtime/spu', 'ps3recomp/include') for x in ('/I' + os.path.join(s.work, *d.split('/')),)]
            u['cmd'] = lambda to: ([os.path.join(clang, 'clang-cl.exe'), '/nologo', '/X', '-imsvc' + os.path.join(clang, 'include'), '-imsvc' + os.path.join(HERE, 'inc'), *s.kit['clang'], *inc, '-mllvm', '-static-func-strip-dirname-prefix=%d' % deep, '-fprofile-use=' + slash(prof), '-w',
                *(['/arch:AVX2'] if '/spu_gen/' in slash(f) else []), *(['-DSPU_FAST_FLOAT'] if fast else []), *(['-Dconstructor=used'] if 'spu_workloads' in f else []), '-c', '/Fo' + os.path.join(to, u['file']), '--', f], s.env)
            return u
        rt = crate('ppu_rt', os.path.join(s.work, 'tmrs', 'crates', 'ppu_rt', 'src', 'lib.rs')); ppu = [crate(n, os.path.join(rs, n, 'src', 'lib.rs'), [rt]) for n in sorted(os.listdir(rs)) if n.startswith('ppu_') and os.path.isdir(os.path.join(rs, n))]
        shutil.copyfile(os.path.join(own, 'tm_spu_jobs.c'), os.path.join(tm, 'src', 'gen', 'tm_spu_jobs.c')); gen = os.path.join(tm, 'src', 'spu_gen')
        spus = [spu(os.path.join(gen, d, f), d.startswith('job_')) for d in sorted(os.listdir(gen)) for f in ('spu_recomp.c', 'spu_regions.c') if os.path.isfile(os.path.join(gen, d, f))] + [spu(os.path.join(tm, 'src', 'gen', f), False) for f in ('spu_workloads.c', 'tm_spu_jobs.c')]
        everything = [rt] + ppu + spus; total = sum(u['weight'] for u in everything); ready = [u for u in everything if s.made(u)]; n = len(everything) + 1; count = [len(ready)]; L.guess = 600; L.even = True; L.begin(total * 5 // 4, total // 5 + sum(u['weight'] for u in ready))
        L.text = 'Building it for this PC. Part %d of %d' % (count[0], n); L.show(True); todo = sorted((u for u in ppu + spus if not s.made(u)), key=lambda u: u['weight']); again = []; most = [max(1, min(int(os.environ.get('CALYPSO_JOBS') or (os.cpu_count() or 4) - 1), len(todo) or 1))]; busy = [0]; cv = threading.Condition()
        def one(u):
            t = s.p('setup', 'tmp', u['name'] + '-' + str(os.getpid())); gone(t); os.makedirs(t); cmd, env = u['cmd'](t); rc, said = run(cmd, cwd=t, env=env); f = os.path.join(t, u['file'])
            if rc == 0 and size(f) > 0: to_disk(f); os.makedirs(os.path.dirname(s.unit(u)), exist_ok=True); patient(os.replace, f, s.unit(u)); gone(t); count[0] += 1; L.add(u['weight'], 'Building it for this PC. Part %d of %d' % (count[0], n)); return True
            log('%s: code %d\n%s' % (u['name'], rc, said[-1500:])); gone(t); s.room(); return False
        if not s.made(rt) and not one(rt): raise s.not_built()
        def work():
            try:
                while True:
                    step()
                    with cv:
                        while todo and busy[0] and (busy[0] >= most[0] or free_memory() < 1100 * MB): cv.wait(.5); step()
                        if not todo: return
                        u = todo.pop(); busy[0] += 1
                    try: ok = one(u)
                    finally:
                        with cv: busy[0] -= 1; cv.notify_all()
                    if not ok:
                        with cv: again.append(u); most[0] = max(1, most[0] // 2)
            except BaseException as e: s.failed(e)
        ts = [threading.Thread(target=work) for _ in range(most[0])]; [(t.start(), time.sleep(.15)) for t in ts]; [t.join() for t in ts]; step()
        for u in again:                             # once more, alone
            step()
            if not one(u) and not one(u): raise s.not_built()
        top = crate('tm_ppu', os.path.join(rs, 'tm_ppu', 'src', 'lib.rs'), [rt] + ppu)
        if not s.made(top) and not one(top): raise s.not_built()
        core = [os.path.join(d, f) for d, _, fs in os.walk(os.path.join(KIT, 'rust', 'lib')) for f in fs if f.startswith(('libcore-', 'libcompiler_builtins-')) and f.endswith('.rlib')]
        lst = s.p('setup', 'tmp', 'link.txt'); write(lst, '\n'.join([s.unit(u) for u in spus] + [s.unit(u) for u in [top, rt] + ppu] + core).encode()); os.makedirs(os.path.dirname(s.dat), exist_ok=True); L.text = 'Putting it together'; L.show(True)
        rc, said = run([maker, 'link', s.dat + '.part', '--id', s.id, '--roots', os.path.join(own, 'needs.txt'), '@' + lst], env=s.env); log(said[:600])
        if rc == 0: rc, said = run([maker, 'verify', s.dat + '.part', s.id], env=s.env); log(said[:300])
        if rc:                                      # the parts stay for the next try; when that fails too, one of them is damaged and all are made anew
            s.room(); bad = os.path.join(s.units, 'again')
            if os.path.isfile(bad): gone(s.units)
            else: write(bad, b'1')
            raise s.not_built()
        to_disk(s.dat + '.part'); patient(os.replace, s.dat + '.part', s.dat)
        if not s.have_code(): raise s.not_built()
        keep = {u['key'] for u in everything + [top]}
        for k in os.listdir(s.units):
            if k not in keep: gone(os.path.join(s.units, k))
        L.end('Built for this PC')

    def room(s):
        """a program of ours failed: was it the drive?"""
        if room(s.home) < 300 * MB: raise why(OSError(errno.ENOSPC, ''))

    def unit(s, u): return os.path.join(s.units, u['key'], u['file'])
    def made(s, u):
        """is this part there? A power cut can leave a file with its name and nothing in it, or only zeros (seen 2026-12-24: 6 of 47); taken for built, it would stop the setup for good"""
        try:
            with open(s.unit(u), 'rb') as f: return any(f.read(64))
        except OSError: return False
    def not_built(s): return Stop(1, 'THE SETUP STOPPED', 'One part of the game could not be built. Restart the PC and open Calypso again: it goes on from there.')

    # ---- what really came out of a step. Each says what is wrong, or None
    def wrong_disc(s):
        """every file that was copied is there, as long as it was, and the archives of the game are among them"""
        try: L = [l.split('\t') for l in open(s.p('setup', 'disc.done'), encoding='utf-8').read().split('\n') if l.count('\t') == 1]
        except OSError: return 'no list of what was copied'
        bad = [n for n, z in dict(L).items() if size(os.path.join(s.vfs, *n.split('/'))) != int(z)]
        return '%d files are not there, %s is one of them' % (len(bad), bad[0]) if bad else None if any(n.endswith('.psarc') for n, _ in L) else 'no archive of the game among %d files' % len(L)

    def wrong_update(s):
        """the installed update as in our list (update.crc, by names and sizes), but for its program, which is translated"""
        know = right('update.crc'); top = os.path.join(s.vfs, 'game', 'BCUS98106'); have = {name_no(os.path.relpath(os.path.join(d, f), top).replace('\\', '/')): size(os.path.join(d, f)) for d, _, n in os.walk(top) for f in n}
        bad = [n for n, (z, _) in know.items() if have.get(n) != z and n != name_no('USRDIR/EBOOT.BIN')]; return '%d of %d files of the update are not there' % (len(bad), len(know)) if bad or not have else None

    def wrong_cars(s, own):
        """the new cars (own), or everybody's cars for the others: the stamp is written last and names every file with its size; as many cars as there are to be"""
        import importlib; sys.path.append(os.path.join(SRC, 'tools', 'othercars')); O = importlib.import_module('othercars_assemble'); top = s.p('newcars' if own else 'othercars'); L = []
        try: L = open(os.path.join(top, 'newcars.stamp' if own else 'othercars.stamp'), encoding='utf-8').read().split('\n')
        except OSError: pass
        if len(L) < 2 or L[-2] != 'END %d' % (len(L) - 3): return 'no list of them, or half of one'
        there = [(l.split(' ', 4) if own else l.split(' ')) for l in L[1:-2]]; bad = [x[-1] if own else x[0] for x in there if size(os.path.join(top, *([x[0], *x[4].split('/')] if own else [x[0]]))) != int(x[1])]
        lack = s.pack_cars() - {x[0] for x in there} if own else set(O.CARS) - {x[0].removesuffix('.psarc') for x in there}; return 'not whole: ' + ', '.join(sorted(bad + list(lack))) if bad or lack else None

    def pack_cars(s):
        """the new cars this Calypso brings along: the names in its pack"""
        import zipfile
        try:
            with zipfile.ZipFile(os.path.join(ENGINE, 'newcars.pack')) as z: return {c['car'] for c in json.loads(z.read('set.json'))['cars']}
        except (OSError, ValueError, KeyError, zipfile.BadZipFile): return set()

    def pack_sum(s):
        """checksum of that pack as engine\\release.json gives it. It goes into setup.json: an update may bring other cars and leave the game's code as it is, and then only this tells the launcher that there is something to do (PlayerSetup.cs)"""
        try: return str(json.load(open(os.path.join(ENGINE, 'release.json'), encoding='utf-8'))['files']['engine/newcars.pack'][1])
        except (OSError, ValueError, KeyError, IndexError, TypeError): return ''

    def wrong_parts(s):
        """the sound decoder and the reader of other players' paint are DLLs beside the game: do they load, does the decoder open a stream?"""
        try:
            d = ctypes.CDLL(os.path.join(ENGINE, 'calypso_at3.dll')); d.at3p_open.restype = ctypes.c_void_p; d.at3p_close.argtypes = [ctypes.c_void_p]; n = ctypes.c_int(0); h = d.at3p_open(2, ctypes.byref(n))
            if not h: return 'calypso_at3.dll: no decoder'
            d.at3p_close(h); ctypes.CDLL(os.path.join(ENGINE, 'calypso_designs.dll'))
        except (OSError, AttributeError) as e: return str(e)

    def outcome(s, bad, code, head, text, note=None):
        """bad: what is wrong (None: nothing). `note`: the game can do without it, so only the first time is a stop"""
        mark = s.p('setup', 'without.txt'); before = open(mark, encoding='utf-8').read().split('\n') if os.path.isfile(mark) else []
        if not bad:
            if head in before: write(mark, '\n'.join(x for x in before if x != head).encode())
            return
        log('not as it must be: ' + bad)
        if note and head in before: say('note ' + note); return
        if note: write(mark, '\n'.join([*before, head]).encode())
        s.room(); raise Stop(code, head, text)

    AGAIN = 'Go on: it is made again. The log is logs\\setup.txt.'
    PARTS = (7, 'PARTS OF CALYPSO ARE MISSING', 'A program or the sound decoder of Calypso does not load. Unzip Calypso again over this folder: your game and your saves are safe. The log is logs\\setup.txt.')

    # ---- when all three are done
    def last(s, L):
        s.outcome(s.wrong_parts(), *s.PARTS); s.outcome(s.wrong_disc(), 2, 'FILES OF THE GAME ARE MISSING', 'Not all of the disc arrived in the folder game. Go on: what is missing is copied again. The log is logs\\setup.txt.')
        L.begin(100); L.text = 'Putting the update in place'; L.show(True); mark = s.p('setup', 'update.done')
        if not os.path.isfile(mark) and os.path.isfile(s.p('setup', 'update.installed')): write(mark, b'1.06')
        if not os.path.isfile(mark):
            rc, said = s.tool('tools/setup_updates.py', '--root', s.home, '--code', SRC, '--offline', line=log)
            if rc: log(said); s.room(); raise Stop(1, 'THE SETUP STOPPED', 'The update could not be put in place. Go on: it is tried again.')
            gone(s.p('updates', 'extract')); write(mark, b'1.06')
        bad = s.wrong_update()
        if bad: [os.remove(m) for m in (mark, s.p('setup', 'update.installed')) if os.path.isfile(m)]
        s.outcome(bad, 1, 'THE UPDATE IS NOT COMPLETE', 'Files of the update 1.06 are not where they belong. ' + s.AGAIN)
        L.add(15); step(); pack = os.path.join(ENGINE, 'newcars.pack')
        if os.path.isfile(pack):
            L.text = 'Adding the new cars'; L.show(True); rc, said = s.tool('tools/newcars_assemble.py', pack, s.vfs, s.p('newcars'), line=log)
            if rc: log(said[-600:])
            s.outcome(s.wrong_cars(True), 1, 'THE NEW CARS ARE NOT COMPLETE', 'One of them could not be made. Go on: it is tried once more, and without them if it must be. The log is logs\\setup.txt.', 'The new cars could not be added. The game plays without them.')
        L.text = 'Making the other players\' cars'; L.show(True); cars = [0]
        def car(l):                                 # `cars <done> <total> <name>`
            w = l.split(); log(l)
            if w[:1] == ['cars'] and len(w) > 2 and w[1].isdigit() and w[2].isdigit() and int(w[2]): n = 10 * int(w[1]) // int(w[2]); L.add(n - cars[0], 'Making the other players\' cars. %s of %s' % (w[1], w[2])); cars[0] = n
        rc, said = s.tool('tools/othercars/othercars_assemble.py', s.vfs, s.p('newcars'), s.p('othercars'), line=car)      # the full model for everybody's car, from the disc
        if rc: log(said[-600:])
        s.outcome(s.wrong_cars(False), 1, 'THE OTHER PLAYERS\' CARS ARE NOT COMPLETE', 'Some of them could not be made. Go on: it is tried once more, and without them if it must be. The log is logs\\setup.txt.', 'Some of the other players\' cars could not be made. They look as on the console.')
        L.add(10 - cars[0]); step(); exe = os.path.join(ENGINE, 'TwistedMetal.exe'); L.text = 'Preparing the shaders for your graphics card'; L.show(True)
        env = {**s.env, 'PS3_VFS_ROOT': s.vfs, 'RSX_SHADER_CACHE_DIR': s.p('cache', 'shaders'), 'LD_TM_GPUFX': '1', 'LD_SCALE': '2', 'RSX_LIVE_DRAW': '1', 'TM_NEWCARS_DIR': s.p('newcars'), 'ROOT': s.home + os.sep}; os.makedirs(env['RSX_SHADER_CACHE_DIR'], exist_ok=True); logs = s.p('logs'); os.makedirs(logs, exist_ok=True); at = [0, False]; me = {}
        def prep(l):
            w = l.split()
            if len(w) == 3 and w[0] == 'shaders' and w[2].isdigit() and int(w[2]): n = 60 * int(w[1]) // int(w[2]); L.add(n - at[0], 'Preparing the shaders. %s of %s' % (w[1], w[2])); at[0] = n
            elif w[:1] == ['ready']: at[1] = True; me['p'].terminate()               # the rest is made behind the game's menus
        p = me['p'] = subprocess.Popen([exe, s.elf], cwd=logs, env={**env, 'TM_PREPARE': '1'}, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=open(os.path.join(logs, 'prepare.txt'), 'wb'), text=True, encoding='utf-8', errors='replace', creationflags=NOWIN); children.add(p)
        for l in p.stdout: log(l.rstrip()); prep(l)
        rc = p.wait(); children.discard(p); step(); n = shaders_in(os.path.join(env['RSX_SHADER_CACHE_DIR'], 'shaders.store')); log('prepare: ended with %d, %s, %d shaders kept' % (rc, 'ready' if at[1] else 'not ready', n))
        if not at[1] or n < 500: log(tail(os.path.join(logs, 'prepare.txt')))
        if rc == 2 and not at[1] and os.path.isfile(s.p('setup', 'disc.done')): patient(os.remove, s.p('setup', 'disc.done'))      # they have the right length and are damaged: only then are they copied anew
        if not at[1] and rc in (2, 3, 4, 6, 7): raise {2: Stop(2, 'FILES OF THE GAME ARE DAMAGED', 'Show your disc again: Calypso copies them anew.'), 3: Stop(3, 'THIS GRAPHICS CARD CANNOT RUN THE GAME', 'It needs DirectX 12 and a driver of the last years. A newer driver may help.'), 4: why(OSError(errno.ENOSPC, '')),
            6: Stop(6, 'A FILE IS IN USE', 'The folder cache cannot be written in. Close other programs, then go on. The log is logs\\prepare.txt.'), 7: Stop(7, 'PARTS OF CALYPSO ARE MISSING', 'Unzip Calypso again over this folder. Your game and your saves are safe.')}[rc]
        s.outcome(None if at[1] and n >= 500 else 'the shader store', 1, 'THE SHADERS COULD NOT BE PREPARED', ('They were made, but they are not in the folder cache. Let your virus scanner allow the folder of Calypso, then go on.' if at[1] else
            'Your graphics card did not take them. Install its newest driver, restart the PC, then go on.' if rc == 1 else 'It broke off too early. Restart the PC, then go on. If it happens again, install the newest driver of your graphics card.') + ' The log is logs\\prepare.txt.')
        L.add(60 - at[0])
        s.outcome(None if s.have_code() else 'EBOOT.ELF or the game file', 1, 'THE GAME FILE IS DAMAGED', 'What was built for this PC is not whole any more. ' + s.AGAIN)
        if s.until == 'start': return
        L.text = 'Starting the game once, to be sure'; L.show(True); check = s.p('setup', 'check'); gone(check); os.makedirs(check)
        def too_long():
            for x in list(children): log('no picture after five minutes'); x.kill()
        up = []
        for turn in (1, 2):                          # once more by itself: a start can be cut off by something that is over a moment later
            clock = threading.Timer(300, too_long); clock.daemon = True; clock.start(); rc, said = run([exe, s.elf], cwd=logs, env={**env, 'TM_CHECK': '1', 'PS3_GAMEDATA_ROOT': check, 'TM_NO_MLAA': '1'}, line=lambda l: l.strip() == 'up' and up.append(1)); clock.cancel(); gone(check)
            write(os.path.join(logs, 'check.txt' if up or turn == 2 else 'check_1.txt'), said.encode('utf-8', 'replace')); log('start %d: %s, ended with 0x%08X' % (turn, 'its first pictures were there' if up else 'no picture', rc & 0xFFFFFFFF))
            if up: break
            os.makedirs(check, exist_ok=True)
        gone(check)
        if not up: said = [l for l in said.splitlines() if l.startswith('failed ')]; raise Stop(1, 'THE GAME DID NOT START', 'Everything is built, but the first start failed. ' + (said[-1][7:] if said else 'Go on: it is tried again. If it happens once more, restart the PC and install the newest driver of your graphics card. The log is logs\\check.txt.'))
        write(s.p('setup.json'), json.dumps({'version': '01.06', 'title': 'BCUS98106', 'id': s.id, 'datBytes': str(size(s.dat)), 'cars': s.pack_sum(), 'calypso': s.kit['version'], 'done': time.strftime('%Y-%m-%dT%H:%M:%S')}).encode()); gone(s.work); gone(s.p('setup', 'tmp')); L.end('Ready')

    def failed(s, e):
        with s.quiet:
            if not isinstance(e, SystemExit) and not fault:
                import traceback; log(''.join(traceback.format_exception(e))); fault.append(why(e) or Stop(1, 'THE SETUP STOPPED', 'Something went wrong. Restart the PC and open Calypso again: it goes on from there.'))
        over.set(); going.set()
        for p in list(children):
            try: p.kill()
            except OSError: pass

    def card(s):
        """asked before half an hour of work: can this PC show the game? Lines `name value` of TwistedMetal.exe (tm_prepare.cpp, pc_check); no answer is no trouble"""
        s.outcome(s.wrong_parts(), *s.PARTS)
        try: r = subprocess.run([os.path.join(ENGINE, 'TwistedMetal.exe')], env={**s.env, 'TM_PC_CHECK': '1'}, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding='utf-8', errors='replace', timeout=120, creationflags=NOWIN); said = r.stdout
        except subprocess.TimeoutExpired: return
        pc = dict(l.split(' ', 1) for l in said.splitlines() if ' ' in l); log('; '.join(said.splitlines()))
        if not pc: log('no answer about this PC, code 0x%08X' % (r.returncode & 0xFFFFFFFF))
        if not pc and r.returncode & 0xFFFFFFFF in (0xC0000135, 0xC0000139, 0xC000007B, 0xC0000142): s.outcome('TwistedMetal.exe does not start', *s.PARTS)      # a DLL it needs is missing or another one
        if pc.get('directx12') == 'no': raise Stop(3, 'THIS GRAPHICS CARD IS TOO OLD', 'The game needs DirectX 12. This PC has %s. A newer driver may help.' % pc.get('card', 'none'))

    def go(s, until):
        def lane(f, L):
            try: f(L)
            except BaseException as e: s.failed(e)
        A, B, C, D = s.lanes; ts = [threading.Thread(target=lane, args=x) for x in ((s.copy_disc, A), (s.get_update, B), (s.build, C)) if not (until == 'build' and x[1] is A)]; [t.start() for t in ts]; t0 = 0
        look = threading.Thread(target=lane, args=(lambda _: s.card(), None)); look.start()            # beside the rest: a scanner may look at a new program for half a minute
        while any(t.is_alive() for t in ts):
            time.sleep(.25)
            if going.is_set() and time.monotonic() - t0 > 2: t0 = time.monotonic(); say('left %d' % (max(x.left() for x in (A, B, C)) + D.guess))
        look.join(); s.until = until
        if not fault and until in (None, '', 'start'): lane(s.last, D)
        if fault: say('stop %d %s|%s' % (fault[0].code, fault[0].head, fault[0].text)); return fault[0].code
        say('ready'); return 0


def main(a):
    opt = {}
    for k in ('--home', '--until'):
        if k in a: i = a.index(k); opt[k] = a[i + 1]; del a[i:i + 2]
    if a[:1] == ['list'] and len(a) == 2: return write_right_update(a[1]) if os.path.isfile(os.path.join(a[1], 'USRDIR', 'EBOOT.BIN')) else write_right(a[1])
    if len(a) not in (2, 3) or a[0] not in ('look', 'run'): sys.exit(__doc__)
    key = key_of(a[2] if len(a) > 2 else '', a[1]); d = look(a[1], key)
    if len(a) > 2 and not key and d.get('locked'): d['keyWrong'] = True
    if a[0] == 'look': print(json.dumps(d)); return 0
    if not d['ok']: say('stop 2 %s|%s' % (d['head'], d['text'])); return 2
    if d.get('needKey'): say('stop 2 THIS DISC IMAGE IS LOCKED|Show Calypso its key once more.'); return 2
    until = opt.get('--until') or os.environ.get('CALYPSO_SETUP_UNTIL'); job = one_job(); threading.Thread(target=hear, daemon=True).start(); return Setup(os.path.abspath(opt.get('--home') or os.path.dirname(ENGINE)), d, key).go(until)


if __name__ == '__main__': rc = main(sys.argv[1:]); sys.stdout.flush(); os._exit(rc or 0)
