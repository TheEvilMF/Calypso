# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Evil HD in the background, attacked: ended at any moment, two at once, a power cut that spoils files, an exchange of packs that was cut off, an older pack, a full drive, refused. No graphics card, no window, no
file of the game: a small made-up game, and a stand-in for the upscaler.

  python -I -X utf8 tools/test_evilhd.py <empty folder> <evilhd.exe> <stand-in for realesrgan-ncnn-vulkan.exe> <folder models> [<test launcher, see test_update.py>] [scripts=<folder with other scripts>]"""
import ctypes, glob, hashlib, importlib.util, json, os, random, re, shutil, struct, subprocess, sys, time
TOP, TOOL, FAKE, MODELS = map(os.path.abspath, sys.argv[1:5]); more = [a for a in sys.argv[5:] if '=' not in a]; PUB = os.path.abspath(more[0]) if more else ''
SRC = next((os.path.abspath(a[8:]) for a in sys.argv[5:] if a.startswith('scripts=')), os.path.dirname(os.path.abspath(__file__))); PY = getattr(sys, '_base_executable', sys.executable); bad = []; NOWIN = 0x08000000


def archive(path, files):
    names = '\n'.join(files).encode(); all_ = [names] + list(files.values()); blocks, ents, body = [], [], b''; first = 0
    for b in all_: ents.append((first, len(b), len(body))); part = [b[i:i + 65536] for i in range(0, len(b), 65536)]; blocks += [len(x) % 65536 for x in part]; first += len(part); body += b
    toc = 32 + 30 * len(all_) + 2 * len(blocks); os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f: f.write(struct.pack('>4sI4sIIIII', b'PSAR', 0x10004, b'zlib', toc, 30, len(all_), 65536, 0) + b''.join(bytes(16) + struct.pack('>I', a) + n.to_bytes(5, 'big') + (o + toc).to_bytes(5, 'big') for a, n, o in ents) + struct.pack('>%dH' % len(blocks), *blocks) + body)


def home(name, count=90):
    """a player's Calypso that is set up, as far as Evil HD looks at it"""
    h = os.path.join(TOP, name); e = os.path.join(h, 'engine', 'evilhd'); r = random.Random(1); os.makedirs(os.path.join(e, 'realesrgan', 'models'))
    for k in range(3):
        ngp, vram = b'', bytes(128)                        # (nothing lies at 0 in the game's either)
        for i in range(count // 3): w = r.choice((64, 64, 128, 256)); ngp += struct.pack('>BBBBIHHHBBII', 0x86, 1, 2, 0, 0xAAE4, w, w, 1, 0, 0, 0, len(vram)); c = r.randrange(65536) | 0x400; vram += b''.join(struct.pack('<HHI', c, (c + r.randrange(3)) & 65535, r.randrange(1 << 32)) for _ in range(w * w // 16))
        archive(os.path.join(h, 'game', 'disc', 'PS3_GAME', 'USRDIR', 'a%d.psarc' % k), {'m%d.ngp' % k: ngp, 'm%d.vram' % k: vram})
    shutil.copy(TOOL, os.path.join(e, 'evilhd.exe')); shutil.copy(FAKE, os.path.join(e, 'realesrgan', 'realesrgan-ncnn-vulkan.exe')); real = os.path.dirname(MODELS)
    for f in ('vcomp140.dll', 'models/realesrgan-x4plus.bin', 'models/realesrgan-x4plus.param'): shutil.copy(os.path.join(real, *f.split('/')), os.path.join(e, 'realesrgan', *f.split('/')))
    s = open(os.path.join(SRC, 'setup_evilhd.py'), encoding='utf-8').read(); s = re.sub(r"(\{'realesrgan-ncnn-vulkan.exe': ')[0-9a-f]{64}", lambda m: m[1] + hashlib.sha256(open(FAKE, 'rb').read()).hexdigest(), s)
    open(os.path.join(e, 'setup_evilhd.py'), 'w', encoding='utf-8').write(s); shutil.copy(os.path.join(SRC, 'evilhd_from_files.py'), e); return h


def start(h, **env):
    e = os.path.join(h, 'engine', 'evilhd'); return subprocess.Popen([PY, '-I', '-X', 'utf8', os.path.join(e, 'setup_evilhd.py'), '--home', h, '--tool', os.path.join(e, 'evilhd.exe'), '--esrgan', os.path.join(e, 'realesrgan', 'realesrgan-ncnn-vulkan.exe'), '--talk'],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', creationflags=NOWIN, env={**os.environ, **env})
def through(h, **env): p = start(h, **env); out = p.stdout.read(); return p.wait(), out
def ls(h, *d): p = os.path.join(h, 'evilhd', *d); return sorted(os.listdir(p)) if os.path.isdir(p) else []
def dds(h, *d): return [f for f in ls(h, *d) if f.endswith('.dds')]
def running(h):
    """the processes whose program lies in this folder, and Python with a script of it"""
    o = subprocess.run(['powershell', '-NoProfile', '-Command', "Get-CimInstance Win32_Process | Where-Object { $_.ProcessId -ne $PID -and \"$($_.CommandLine)$($_.ExecutablePath)\" -like '*%s*' } | ForEach-Object { \"$($_.ProcessId) $($_.Name)\" }" % h.replace("'", "''")], capture_output=True, text=True, creationflags=NOWIN).stdout; return o.split('\n')[:-1]
def free(q):
    """nobody runs this program"""
    try: open(q, 'r+b').close(); return True
    except OSError: return False
def ok(yes, what): print(('   ok   ' if yes else '   FAILS ') + what, flush=True); yes or bad.append(what)
spec = importlib.util.spec_from_file_location('setup_evilhd', os.path.join(SRC, 'setup_evilhd.py')); E = importlib.util.module_from_spec(spec); spec.loader.exec_module(E); os.makedirs(TOP, exist_ok=True)
if os.listdir(TOP): sys.exit('not empty: ' + TOP)


print('all of it'); h = home('all'); rc, out = through(h); ALL = dds(h, 'pack'); known = lambda h: len(dds(h, 'pack')) + len(E.lines_of(os.path.join(h, 'evilhd', 'pack', 'skip.txt'))); ok(rc == 0 and known(h) == 87 and all(E.whole(os.path.join(h, 'evilhd', 'pack', f)) for f in ALL), '%d textures and %d of one colour, code %d' % (len(ALL), known(h) - len(ALL), rc)); ok(not [f for f in ls(h) if f not in ('pack', 'new', 'make.lock')], 'nothing else is left: %s' % ls(h))
if rc: print(out[-1500:])

print('ended again and again'); h = home('ended'); n = 0; worst = 0; r = random.Random(3); kinds = set()
while n < 60:
    p = start(h, FAKE_MS='60', FAKE_MB='600'); n += 1
    try: p.wait(r.uniform(.3, 7)); break
    except subprocess.TimeoutExpired: pass
    kinds |= {x.split(' ', 1)[1] for x in running(h)} if n < 6 else set(); t = time.perf_counter(); p.stdin.close(); p.wait(); left = [1]
    while left and time.perf_counter() - t < 5: left = [q for q in glob.glob(os.path.join(h, 'engine', 'evilhd', '**', '*.exe'), recursive=True) if not free(q)]
    worst = max(worst, time.perf_counter() - t); half = [f for f in dds(h, 'pack') if not E.whole(os.path.join(h, 'evilhd', 'pack', f))]
    if half: ok(False, 'half a texture in the pack: %s' % half[:3])
ok(dds(h, 'pack') == ALL, 'ended %d times, %d textures in the end' % (n - 1, len(dds(h, 'pack')))) ; ok(worst < 3, 'at the longest %.0f ms until nothing of it ran any more (seen at work: %s); the launcher does not wait for that, it ends them itself, see below' % (worst * 1000, ', '.join(sorted(kinds)))); ok(not running(h), 'nothing is left running'); ok(not [f for f in ls(h, 'pack') if not f.endswith('.dds') and f not in ('recipe.txt', 'skip.txt', 'alias.txt')], 'no scraps in the pack: %s' % [f for f in ls(h, 'pack') if not f.endswith('.dds')])

print('two at once'); h = home('two'); a = start(h, FAKE_MS='200'); time.sleep(3); b = start(h); time.sleep(2); ok(b.poll() == 6 and a.poll() is None, 'the second one steps back (code %s)' % b.poll())
for x in (a, b): x.stdin.close(); x.wait()

print('a power cut spoils the originals'); h = home('cut'); p = start(h, FAKE_MS='500')
while len(dds(h, 'make', 'src')) < 45 or not os.path.isfile(os.path.join(h, 'evilhd', 'make', 'all.txt')): time.sleep(.05)
p.stdin.close(); p.wait(); time.sleep(.5); src = dds(h, 'make', 'src')
for i, f in enumerate(src[::4]):
    q = os.path.join(h, 'evilhd', 'make', 'src', f); b = open(q, 'rb').read(); open(q, 'wb').write((b'', bytes(len(b)), b[:len(b) // 2], b[:300] + bytes(len(b) - 300))[i % 4])      # empty, zeros, half of it, only its first sector
rc, out = through(h); rc, out = through(h) if rc else (rc, out); ok(rc == 0 and dds(h, 'pack') == ALL, '%d spoiled; %d of %d textures in the end, code %d' % (len(src[::4]), len(dds(h, 'pack')), len(ALL), rc)); one = os.path.join(TOP, 'all', 'evilhd', 'pack'); ok(all(open(os.path.join(h, 'evilhd', 'pack', f), 'rb').read() == open(os.path.join(one, f), 'rb').read() for f in dds(h, 'pack')), 'each of them right')

for name, now in (('between the two names', 0), ('while the old one was cleared away', 1), ('and the launcher has made an empty folder', 2)):
    print('the exchange of two packs is cut off ' + name); h = home('swap%d' % now); ev = os.path.join(h, 'evilhd'); shutil.copytree(one, os.path.join(ev, 'pack_new' if now != 1 else 'pack')); shutil.copytree(one, os.path.join(ev, 'pack_old')); os.remove(os.path.join(ev, 'pack_old', 'recipe.txt'))
    if now == 2: os.makedirs(os.path.join(ev, 'pack'))
    t = time.time(); rc, out = through(h, FAKE_MS='300'); ok(rc == 0 and dds(h, 'pack') == ALL and 'make ' not in out, 'the new one is in place and nothing is made twice (%.0f s)' % (time.time() - t)); ok(ls(h) in (['make.lock', 'new', 'pack'], ['make.lock', 'pack']), 'the old one has gone: %s' % ls(h))

print('a pack of the recipe before'); h = home('older'); old = os.path.join(h, 'evilhd', 'pack'); os.makedirs(old); paint, small = '0123456789ABCDEF_256x256.dds', 'FEDCBA9876543210_128x128.dds'; w = lambda n, t: open(os.path.join(old, n), 'w').write(t)
for f in (paint, small, ALL[0], ALL[1]): shutil.copy(os.path.join(one, ALL[0]), os.path.join(old, f))
w('recipe.txt', str(int(E.RECIPE) - 1) + '\n'); w('skip.txt', ALL[2][:-4] + '\n'); rc, out = through(h); ok(rc == 0 and dds(h, 'pack') == sorted(ALL + [paint, small]) and E.recipe_of(old) == E.RECIPE, 'made anew, with what was left out before; car paint seen in play stays, code %d' % rc)
new = os.path.join(h, 'evilhd', 'pack_new'); shutil.copytree(one, new); open(os.path.join(new, 'alias.txt'), 'w').write('%s %s\n' % (small[:-4], ALL[0][:-4])); w('recipe.txt', str(int(E.RECIPE) - 1) + '\n'); keep, E.say = E.say, lambda m: None; E.swap_in(new, old); E.say = keep; ok(dds(h, 'pack') == sorted(ALL + [paint]), 'what gets the picture of another one (alias.txt) does not stay')
cs = os.path.join(SRC, '..', 'launcher', 'Services', 'EvilHdMaker.cs'); t = open(cs, encoding='utf-8').read() if os.path.isfile(cs) else ''; ok(not t or ('Recipe = "%s"' % E.RECIPE in t and 'Room = %dL << 30' % (E.ROOM_ALL >> 30) in t), 'the launcher knows the same recipe and the same room')

print('the drive is full in the middle'); h = home('full'); M = E.Maker(type('A', (), {'home': h, 'tool': os.path.join(h, 'engine', 'evilhd', 'evilhd.exe'), 'esrgan': os.path.join(h, 'engine', 'evilhd', 'realesrgan', 'realesrgan-ncnn-vulkan.exe'), 'talk': True, 'yes': True, 'no_download': True, 'card': 0})()); E.talk = True; E.ESRGAN_FILES['realesrgan-ncnn-vulkan.exe'] = hashlib.sha256(open(FAKE, 'rb').read()).hexdigest(); real_room = E.room
def tight(at): return 100 << 20 if dds(h, 'pack') else 100 << 30
E.room = tight; sys.stdout, keep = open(os.devnull, 'w'), sys.stdout
try: M.go(); code = 0
except E.Stop as e: code = e.code
sys.stdout = keep; E.room = real_room; ok(code == 4, 'it stops and says so (%s), %d textures so far' % (code, len(dds(h, 'pack')))); getattr(M, 'only', open(os.devnull)).close(); rc, out = through(h); ok(rc == 0 and dds(h, 'pack') == ALL, 'and goes on when there is room')

print('beside other work'); h = home('quiet'); p = start(h, FAKE_MS='3000'); exe = os.path.join(h, 'engine', 'evilhd', 'realesrgan', 'realesrgan-ncnn-vulkan.exe'); t = time.time(); seen = {}
at = []
while time.time() - t < 30 and not any('realesrgan' in x for x in at): at = running(h)
k, nt = ctypes.windll.kernel32, ctypes.windll.ntdll; k.OpenProcess.restype = ctypes.c_void_p
for x in at:
    pid, name = x.split(' ', 1); H = ctypes.c_void_p(k.OpenProcess(0x1000, False, int(pid))); io = ctypes.c_uint32(9); nt.NtQueryInformationProcess(H, 33, ctypes.byref(io), 4, None); seen[name] = (k.GetPriorityClass(H), io.value); k.CloseHandle(H)
p.stdin.close(); p.wait(); ok(len(seen) >= 3 and all(v == (0x40, 1) for v in seen.values()), 'the processor and the drive are for others first (64, 1): %s' % seen)

if PUB:
    print('in the launcher: for a game, and refused'); h = home('launcher'); shutil.copytree(PUB, h, dirs_exist_ok=True); subprocess.run(['cmd', '/c', 'mkdir', os.path.join(h, 'engine', 'kit'), '&', 'mklink', '/J', os.path.join(h, 'engine', 'kit', 'python'), os.path.dirname(PY)], capture_output=True, creationflags=NOWIN)
    for n, t in {'engine/release.json': '{"version":"1.1.0","id":"G1","files":{}}', 'setup.json': '{"id":"G1"}', 'game/code/G1.dat': 'x', 'game/program/EBOOT.ELF': 'x', 'evilhd/pack/his own.dds': 'his', 'evilhd/my notes.txt': 'his'}.items(): q = os.path.join(h, *n.split('/')); os.makedirs(os.path.dirname(q), exist_ok=True); open(q, 'w').write(t)
    os.utime(os.path.join(h, 'evilhd', 'pack', 'his own.dds'), (1e9, 1e9)); env = {**os.environ, 'CALYPSO_UPDATE_HEADLESS': 'evil', 'CALYPSO_CARD_MB': '8000', 'CALYPSO_BATTERY': '0', 'FAKE_MS': '300', 'FAKE_MB': '600'}; env.pop('CALYPSO_ROOT', None); rc = subprocess.run([os.path.join(h, 'Calypso.exe')], env=env, cwd=h, timeout=240).returncode
    log = open(os.path.join(h, 'logs', 'launcher.log'), encoding='utf-8').read(); m = re.search(r'ended for a game after (\d+) ms, still there: (\w+)', log); ok(rc == 0 and m and int(m[1]) < 1000 and m[2] == 'False', 'ends for a game in %s ms, goes on afterwards' % (m and m[1])); ok('test: held: True' in log, 'waits for the game'); ok('room for an update: True' in log and 'held for the update: True' in log, 'and for an update')
    ok(ls(h) == ['make.lock', 'make.txt', 'my notes.txt', 'new', 'pack'] and ls(h, 'pack') == ['his own.dds'], 'refused: everything of it has gone, what is his stays: %s %s' % (ls(h), ls(h, 'pack')[:4])); os.rmdir(os.path.join(h, 'engine', 'kit', 'python'))
    if rc or bad: print('\n'.join('        | ' + l for l in log.splitlines()[-25:]))
print('%d things are wrong%s' % (len(bad), ''.join('\n  ' + b for b in bad))); sys.exit(1 if bad else 0)
