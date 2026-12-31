# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Mods that bring their own program, tried with the real launcher (ModPack.cs Programs, ModHouse.cs, ModSafe.cs, ModProgram.cs, OldRelease.cs) against gb_fake.py on this PC, with packages of our own that lie like the seven at
GameBanana, a harmless program in each (probe.c). No mod of anybody else, no window on the screen (everything runs on a desktop of its own that nobody sees), nothing leaves this PC. Windows only.

  dotnet publish launcher/Calypso.Launcher.csproj -c Release -p:UpdateTest=1 -o <folder A>
  python -I -X utf8 launcher/tests/test_programs.py <folder A> <empty folder for the tests> <folder with probe.exe and probe.dll> [part of a test's name, or several with commas]"""
import ctypes, ctypes.wintypes as W, hashlib, json, os, random, shutil, subprocess, sys, time, zipfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); PROBES = os.path.abspath(sys.argv.pop(3))
import gb_fake as G, test_mods as T
from gb_fake import File, Mod, Site, pack
from test_mods import P, TOP, fails
X, D = (open(os.path.join(PROBES, n), 'rb').read() for n in ('probe.exe', 'probe.dll')); Y = X + b'the mod\'s own'      # (another checksum, the same program)
OLD, ID = '1.1.7', '70cea7f18fc13057'; K = ctypes.WinDLL('kernel32', use_last_error=True); U = ctypes.WinDLL('user32', use_last_error=True); DESK = 'calypso_mods_test'
os.environ.pop('NoDefaultCurrentDirectoryInExePath', None)      # (some tools set it for what they start; no player has it, and with it a script does not find the one beside it)

# ------------------------------------------------------------------ programs on a desktop that nobody sees
class SI(ctypes.Structure): _fields_ = [('cb', W.DWORD), ('r', W.LPWSTR), ('desk', W.LPWSTR), ('title', W.LPWSTR)] + [(n, W.DWORD) for n in ('x', 'y', 'w', 'h', 'cw', 'ch', 'fill', 'flags')] + [('show', W.WORD), ('n', W.WORD), ('r2', W.LPVOID), ('i', W.HANDLE), ('o', W.HANDLE), ('e', W.HANDLE)]
class PI(ctypes.Structure): _fields_ = [('p', W.HANDLE), ('t', W.HANDLE), ('pid', W.DWORD), ('tid', W.DWORD)]
U.CreateDesktopW.restype = W.HANDLE; U.CreateDesktopW.argtypes = [W.LPCWSTR, W.LPVOID, W.LPVOID, W.DWORD, W.DWORD, W.LPVOID]; K.WaitForSingleObject.argtypes = [W.HANDLE, W.DWORD]; K.TerminateProcess.argtypes = [W.HANDLE, W.UINT]; K.GetExitCodeProcess.argtypes = [W.HANDLE, W.LPDWORD]
K.CreateProcessW.argtypes = [W.LPCWSTR, W.LPWSTR, W.LPVOID, W.LPVOID, W.BOOL, W.DWORD, W.LPVOID, W.LPCWSTR, ctypes.POINTER(SI), ctypes.POINTER(PI)]
class Unseen:
    """subprocess.Popen on that desktop, as far as it is needed here"""
    desk = None
    def __init__(s, args, env):
        if not Unseen.desk: Unseen.desk = U.CreateDesktopW(DESK, None, None, 0, 0x10000000, None) or sys.exit('no desktop')
        b = ctypes.create_unicode_buffer('\0'.join('%s=%s' % x for x in sorted(env.items(), key=lambda x: x[0].upper())) + '\0\0'); si = SI(cb=ctypes.sizeof(SI), desk=DESK); s.i = PI()
        if not K.CreateProcessW(args[0], ctypes.create_unicode_buffer(subprocess.list2cmdline(args)), None, None, False, 0x08000400, b, None, ctypes.byref(si), ctypes.byref(s.i)): raise ctypes.WinError(ctypes.get_last_error())
        s.pid = s.i.pid
    def poll(s): c = W.DWORD(); K.GetExitCodeProcess(s.i.p, ctypes.byref(c)); return None if K.WaitForSingleObject(s.i.p, 0) else c.value
    def wait(s, t=60):
        if K.WaitForSingleObject(s.i.p, int(t * 1000)): raise subprocess.TimeoutExpired('launcher', t)
        return s.poll()
    def kill(s): K.TerminateProcess(s.i.p, 9)

class PE(ctypes.Structure): _fields_ = [('n', W.DWORD), ('u', W.DWORD), ('pid', W.DWORD), ('heap', ctypes.c_size_t), ('m', W.DWORD), ('t', W.DWORD), ('parent', W.DWORD), ('pri', W.LONG), ('f', W.DWORD), ('exe', W.WCHAR * 260)]
K.CreateToolhelp32Snapshot.restype = W.HANDLE; K.Process32FirstW.argtypes = K.Process32NextW.argtypes = [W.HANDLE, ctypes.POINTER(PE)]; K.CloseHandle.argtypes = [W.HANDLE]
def programs():
    h = K.CreateToolhelp32Snapshot(2, 0); e = PE(n=ctypes.sizeof(PE)); l = {}; ok = K.Process32FirstW(h, ctypes.byref(e))
    while ok: l[e.pid] = (e.parent, e.exe); ok = K.Process32NextW(h, ctypes.byref(e))
    K.CloseHandle(h); return l
def below(pid):
    l = programs(); o = [pid]
    for p in o: o += [q for q, (a, _) in l.items() if a == p and q not in o]
    return {p: l.get(p, (0, ''))[1] for p in o}
KEYS = '''
import ctypes, sys, ctypes.wintypes as W
K = ctypes.WinDLL('kernel32'); K.FreeConsole(); assert K.AttachConsole(int(sys.argv[1])); K.CreateFileW.restype = W.HANDLE; K.CreateFileW.argtypes = [W.LPCWSTR, W.DWORD, W.DWORD, W.LPVOID, W.DWORD, W.DWORD, W.HANDLE]
o = K.CreateFileW('CONOUT$', 0xC0000000, 3, None, 3, 0, None); b = ctypes.create_unicode_buffer(4000); n = W.DWORD(); K.ReadConsoleOutputCharacterW.argtypes = [W.HANDLE, W.LPWSTR, W.DWORD, W.DWORD, W.LPDWORD]; K.ReadConsoleOutputCharacterW(o, b, 2400, 0, ctypes.byref(n)); open(sys.argv[2], 'w', encoding='utf-8').write(b.value)
if len(sys.argv) > 3:
    class R(ctypes.Structure): _fields_ = [('type', W.WORD), ('pad', W.WORD), ('down', W.BOOL), ('n', W.WORD), ('vk', W.WORD), ('scan', W.WORD), ('ch', W.WCHAR), ('state', W.DWORD)]
    i = K.CreateFileW('CONIN$', 0xC0000000, 3, None, 3, 0, None); r = R(1, 0, 1, 1, 0x20, 0x39, ' ', 0); K.WriteConsoleInputW.argtypes = [W.HANDLE, W.LPVOID, W.DWORD, W.LPDWORD]; assert K.WriteConsoleInputW(i, ctypes.byref(r), 1, ctypes.byref(n))
'''
def console(pid, key=False):
    """what stands in the window of a program; and a key for it"""
    t = os.path.join(TOP, 'console.txt'); r = subprocess.run([sys.executable, '-I', '-c', KEYS, str(pid), t] + (['key'] if key else []), **T.QUIET); return open(t, encoding='utf-8').read() if r.returncode == 0 else ''

# ------------------------------------------------------------------ a player's Calypso
sha = lambda b: hashlib.sha256(b).hexdigest()
def calypso(version, id=ID, cars=b'the cars', **more):
    """{name: bytes} of a small release"""
    f = {'Calypso.exe': b'MZ launcher ' + version.encode(), 'HOW TO START.txt': b'press play', 'input.cfg.example': b'example', 'ui/index.html': b'<html>' + version.encode(), 'ui/app.js': b'page', 'licenses/a.txt': b'x', 'engine/TwistedMetal.exe': X + version.encode(), 'engine/tm_hud.dll': b'MZ a part of it', 'engine/maker.exe': b'MZ maker',
         'engine/newcars.pack': cars, 'engine/kit/kit.json': b'{}', 'engine/kit/python/python.exe': X, 'engine/kit/src/tools/newcars_assemble.py': b'pass', 'engine/kit/src/tools/player/setup_player.py': b'pass', 'balance/final.csv': b'1', 'mods/README.txt': b'read'}
    f.update(more.get('files', {})); return f, {'version': version, 'id': id, 'files': {n: [len(b), sha(b)] for n, b in f.items()}}
def lay(root, files):
    for n, b in files.items(): p = os.path.join(root, *n.split('/')); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(b)

class Here(T.Here):
    def __init__(s, name, version=OLD, id=ID, **env):
        super().__init__(name, CALYPSO_SAFE=os.path.join(TOP, name + '_safe'), CALYPSO_TEST_CONSOLE=os.path.join(os.environ['SYSTEMROOT'], 'System32', 'conhost.exe'), **env); os.remove(os.path.join(s.root, 'play.bat')); shutil.rmtree(os.path.join(TOP, name + '_safe'), ignore_errors=True); s.disc = os.path.join(s.root, 'game', 'disc')
        s.release(version, id); s.his = {'saves/slot1.bin': b'his save' * 100, 'designs/a/mine.json': b'{}', 'Calypso.json': b'{"version": 1, "online": true, "fpsLimit": 144, "playerName": "Somebody"}', 'input.cfg': b'keys', 'calypso.key': b'sixteen bytes ..', 'mods/balance_names.csv': b'AXEL_HEALTH,100\n', 'evilhd/pack/a.dds': b'DDS ', 'game/program/EBOOT.ELF': b'ELF'}; lay(s.root, s.his); s.p0 = None
    def release(s, version, id=ID, setup=True, **k):
        s.rel, s.note = calypso(version, id, **k); lay(s.root, {**s.rel, 'engine/release.json': json.dumps(s.note).encode()})
        if setup: s.setup()
    def setup(s, stamp=None):
        n = s.note; dat = b'game code ' + n['id'].encode(); lay(s.root, {'game/code/%s.dat' % n['id']: dat, 'newcars/newcars.stamp': stamp or b'made of ' + s.rel['engine/newcars.pack'], 'newcars/cars/minion.psarc': bytes(1 << 20) + s.rel['engine/newcars.pack'], 'newcars/small.txt': b'x', 'newcars/.lock': b'', 'othercars/othercars.stamp': b'CALYPSO OTHER CARS 1', 'othercars/axel.psarc': bytes(1 << 20) + b'axel', 'setup.json': json.dumps({'version': '01.06', 'title': 'BCUS98106', 'id': n['id'], 'datBytes': str(len(dat)), 'cars': sha(s.rel['engine/newcars.pack']), 'calypso': n['version'], 'done': 'x'}).encode()})
    def log(s):
        p = os.path.join(s.root, 'logs', 'launcher.log'); return open(p, encoding='utf-8').read() if os.path.isfile(p) else ''
    def start(s): s.p = Unseen([T.EXE, '--mods-test'], s.environ()); return s
    def now(s):
        o = super().now()
        if o is None: return None
        o.update(prog={}, house={}, run=o.get('run'), runs=None, said={})
        try: t = open(os.path.join(s.hand, 'now.txt'), encoding='utf-8', newline='\n').read()
        except OSError: return None
        for l in t.split('\n'):
            f = l.split('\t')
            if f[0] == 'prog': o['prog'][int(f[1])] = dict(zip('kind version load own file no hand how'.split(), f[2:]))
            elif f[0] == 'house': o['house'][int(f[1])] = dict(zip('kind version own up first buttons needs how'.split(), f[2:]))
            elif f[0] == 'guest': o['runs'] = (int(f[1]), f[2])
            elif f[0] == 'said': o['said'][f[3]] = (int(f[1]), int(f[2]), f[4])
        return o
    def yes(s, mod, secs=40, file=0): s.ask('get %d %d 0 1' % (mod, file or [f for f in Site.mods[mod].files if not f.old][0].id)); return s.ended(mod, secs)      # (yes counts for the file he was asked about)
    def house(s, mod, *p): return os.path.join(s.root, 'mods', '_play', str(mod), *p)
    def play(s, mod, what='', wait=True, secs=40):
        s.asked_at = len(s.log()); s.ask('start %d%s' % (mod, ' ' + what if what else ''))
        if wait: s.till(lambda n: n['runs'] is None, secs, 'the end of the program'); return s.now()['said']
        return s.till(lambda n: n['runs'] == (mod, 'run'), secs, 'that it runs')
    def got(s, *p):
        try: t = open(s.house(*p), encoding='mbcs').read().splitlines()
        except OSError as e: s.bad.append('it was not started: %s' % e); return {'cwd': '', 'arg': [], 'env': {}}
        o = {'cwd': '', 'arg': [], 'env': {}, 'seen': ''}
        for l in t:
            k, _, v = l.partition(' ')
            if k == 'arg': o['arg'].append(v)
            elif k == 'env': a, _, b = v.partition('='); o['env'][a.upper()] = b
            else: o[k] = v
        return o
    def every(s, but=()):
        """what he has, without mods/_play and what the launcher writes for itself; not through links"""
        r = {}
        for d, sub, n in os.walk(s.root):
            sub[:] = [x for x in sub if not os.path.isjunction(os.path.join(d, x)) and os.path.relpath(os.path.join(d, x), s.root).replace('\\', '/') not in ('mods/_play', 'mods/_hand', 'runs', 'cache', 'logs')]
            for f in n: q = os.path.relpath(os.path.join(d, f), s.root).replace('\\', '/'); r[q] = open(os.path.join(d, f), 'rb').read()
        return {k: v for k, v in r.items() if k not in but and not k.endswith('.lock')}
    def same(s, before, what, but=()):
        a = s.every(but); b = {k: v for k, v in before.items() if k not in but}; s.ok(a == b, '%s: %s' % (what, ['%s %s' % (k, 'new' if k not in b else 'gone' if k not in a else 'different') for k in sorted(set(a) | set(b)) if a.get(k) != b.get(k)][:8]))
    def gone(s, mod): s.ask('off %d' % mod); s.till(lambda n: str(mod) not in [m['n'] for m in n['my'].values()], 15, 'REMOVE'); s.ok(not os.path.exists(os.path.join(s.root, 'mods', '_play')), 'something of it stays: %s' % os.listdir(os.path.join(s.root, 'mods', '_play')) if os.path.isdir(os.path.join(s.root, 'mods', '_play')) else '')

# ------------------------------------------------------------------ packages that lie like the seven
CMD = b'@echo off\r\ntitle A mod of our own\r\ncd /d "%%~dp0"\r\nset "PY=..\\..\\engine\\kit\\python\\python.exe"\r\nif not exist "%%PY%%" (echo Python of Calypso is not here.& pause & exit /b 2)\r\n%s\r\nif errorlevel 1 (echo It ended with a fault.& pause)\r\nexit /b %%errorlevel%%\r\n'
def cmd(x): return CMD % x.encode()
def tournament(act=b'', silent=False): return {'engine/winmm.dll': D, 'mods/Tournament Mode/settings.txt': b'rounds 5', 'mods/Tournament Mode/mod.json': b'{"name":"Tournament Mode"}', 'mods/Tournament Mode/README.txt': b'read me', 'source/gen.py': b'print(1)', 'source/addon.c': b'int x;', **({'engine/TwistedMetal.act': act} if act else {}), **({'engine/silent.txt': b'x'} if silent else {})}
def balancing(act=b''): return {'engine/version.dll': D, 'mods/Balancing Tweaks/Configure.bat': b'@echo off\r\ncd /d "%~dp0"\r\necho AXEL_HEALTH,150> balance.csv\r\necho {"on":1}> options.json\r\nif not exist "..\\balance_names.csv" pause\r\n', 'mods/Balancing Tweaks/Configure.ps1': b'exit', 'mods/Balancing Tweaks/balance.csv': b'AXEL_HEALTH,120\n', 'mods/Balancing Tweaks/mod.json': b'{"name":"Balancing Tweaks"}', 'balancing-tweaks-source/tweaks.c': b'int x;', **({'engine/TwistedMetal.act': act} if act else {})}
def pack_of(top, play, exe, act=b'', more={}): return {'%s/%s' % (top, play): cmd('"%s"' % exe.replace('/', '\\')), '%s/README.txt' % top: b'read me', '%s/mod.json' % top: b'{}', '%s/%s' % (top, exe): Y, '%s/%s.act' % (top, exe[:-4]): act, **{'%s/%s' % (top, k): v for k, v in more.items()}}
SEVEN = {
    764790: ('Tournament Mode', 'tournament_mode.zip', tournament(), 'engine/got_TwistedMetal.txt'), 763403: ('Balancing Tweaks', 'balancing_tweaks.zip', balancing(), 'engine/got_TwistedMetal.txt'),
    764943: ('Hammerhead', 'hammerhead.zip', pack_of('Hammerhead', 'Play Hammerhead.cmd', 'kit/HammerheadPlay.exe', more={'Face Hammerhead.cmd': b'@echo off\r\necho face> face.txt\r\n', 'Check Hammerhead.cmd': b'x', 'Install Calypso Play.cmd': b'x', 'balance.csv': b'A,1', 'kit/assets.py': b'x', 'kit/Hammerhead938.exe': Y}), 'mods/Hammerhead/kit/got_HammerheadPlay.txt'),
    764893: ('PSX Sweet Tooth', 'psx.zip', pack_of('PSX Sweet Tooth', 'Play PSX Sweet Tooth.cmd', 'play/SweetMods117.exe', more={'Install PSX Sweet Tooth.cmd': b'x', 'play/setup.py': b'x', 'licenses/src.zip': pack({'a/README.txt': b'x'})}), 'mods/PSX Sweet Tooth/play/got_SweetMods117.txt'),
    765867: ('SPE Paper Coupe', 'spe.zip', {'Play SPE.exe': Y, 'Documentation/Quick Start.txt': b'x', 'Documentation/licenses/src.zip': pack({'a.cpp': b'x'})}, 'mods/got_Play SPE.txt'),
    765073: ('TM4 Car Pack', 'tm4.zip', pack_of('TM4 Car Pack', 'Play TM4 Cars.cmd', 'kit/TM4Cars117.exe', more={'Check TM4 Cars.cmd': b'x', 'kit/vehicles.pack': os.urandom(300000)}), 'mods/TM4 Car Pack/kit/got_TM4Cars117.txt'),
    765126: ('TM3 Car Pack', 'tm3.zip', pack_of('TM3 Car Pack', 'Play TM3 Cars.cmd', 'kit/TM3Cars117.exe', more={'Install TM3 Car Pack.cmd': b'x', 'play/TM3Public117.exe': Y, 'kit/a.wav': b'x'}), 'mods/TM3 Car Pack/kit/got_TM3Cars117.txt'),
}
def shop(id, name, body, file=0, **k): Site.mods[id] = Mod(id, name, [File(file or id * 10, k.pop('zip', 'x.zip'), body, date=k.pop('date', 0), **k)], author='Ourselves', text='A try')

def test_all_seven(c):
    for id, (name, zip, f, _) in SEVEN.items(): shop(id, name, pack(f), zip=zip)
    lay(c.root, {'mods/%s' % x: b'' for x in ()}); before = c.every(); c.start().ask('list newest'); n = c.till(lambda n: len(n['gb']) == 7 and all(r['can'] == '1' for r in n['gb'].values()), 30, 'that all seven can be had')
    for id, (name, zip, f, got) in SEVEN.items():
        k = 'dll' if 'engine/winmm.dll' in f or 'engine/version.dll' in f else 'game'; c.ok(n['prog'].get(id, {}).get('kind') == k, '%s is a %s' % (name, n['prog'].get(id))); c.ok(n['prog'][id]['version'] == '' and n['prog'][id]['load'] == '0' and n['prog'][id]['own'] == ('2' if k == 'dll' or id == 764893 else '1') and n['prog'][id]['file'] == str(id * 10) and len(n['prog'][id]['how']) > 30, '%s: %s' % (name, n['prog'][id]))
        c.ask('get %d' % id); j = c.ended(id); c.ok(j.get('why') == 'ask' and not os.path.exists(c.house(id)), '%s: not asked, and %s' % (name, j)); j = c.yes(id); c.ok(j.get('step') == 'done', '%s: %s' % (name, j))
        h = c.house(id); at = '' if k == 'dll' else 'mods/'; c.ok(all(open(os.path.join(h, *(at + p).split('/')), 'rb').read() == b for p, b in f.items()), name + ' is not as it was packed'); note = json.load(open(os.path.join(h, 'house.json'), encoding='utf-8')); c.ok(note['house']['version'] == OLD and note['origin']['mod'] == id, str(note)[:300])
        c.ok(all('ZoneId=3' in open(os.path.join(h, *(at + p).split('/')) + ':Zone.Identifier').read() for p in f if p.lower().endswith(('.exe', '.dll', '.cmd', '.bat', '.ps1', '.py'))), name + ': no mark from the internet'); c.ok(os.path.isjunction(os.path.join(h, 'game', 'disc')) and os.path.isjunction(os.path.join(h, 'evilhd', 'pack')), 'no links')
        c.ok(all(open(os.path.join(h, *p.split('/')), 'rb').read() == c.rel[p] for p in ('engine/TwistedMetal.exe', 'engine/tm_hud.dll')) and not os.path.exists(os.path.join(h, 'engine', 'newcars.pack')), 'its Calypso'); c.ok(open(os.path.join(h, 'othercars', 'axel.psarc'), 'rb').read().endswith(b'axel') and os.path.isfile(os.path.join(h, 'newcars', 'newcars.stamp')) and not os.path.exists(os.path.join(h, 'newcars', '.lock')), 'the cars'); c.ok(not os.path.exists(os.path.join(h, 'calypso.key')), 'the key file is in it'); c.ok(not os.path.exists(os.path.join(h, *got.split('/'))), name + ' was started by INSTALL')
        c.ok(os.path.exists(os.path.join(h, 'Calypso.exe')) == (k == 'game'), 'Calypso.exe for ' + k); s = c.play(id); c.ok(not s, '%s: %s' % (name, s)); g = c.got(id, *got.split('/')); e = g['env']; bad = [x for x in e if x.startswith(('CALYPSO_', 'PS3_NET', 'TM_UPD', 'TM_LAUNCHER')) or c.root.lower() + '\\' in e[x].lower() and h.lower() not in e[x].lower()]; c.ok(not bad, '%s is told: %s' % (name, bad))
        if k == 'dll': c.ok(g['arg'] == [os.path.join(h, 'engine', 'TwistedMetal.exe'), os.path.join(h, 'game', 'program', 'EBOOT.ELF')], str(g['arg'])); c.ok(e.get('TM_MODS') == os.path.join(h, 'mods', name), 'TM_MODS ' + e.get('TM_MODS', 'is not there')); c.ok('LD_' in ' '.join(e), 'no word of the settings')
        else: c.ok(not any(x.startswith(('TM_', 'LD_')) for x in e), 'a word of ours'); c.ok(g['cwd'].lower() == os.path.join(h, 'mods', *([name] if id != 765867 else [])).lower(), '%s: in %s' % (name, g['cwd'])); c.ok(g['seen'] == '1', '%s: its window is not seen (%s)' % (name, g['seen']))
        o = json.load(open(os.path.join(h, 'Calypso.json'))); c.ok(o['online'] is False and o['fpsLimit'] == 144, str(o)); c.ok(open(os.path.join(h, 'saves', 'slot1.bin'), 'rb').read() == c.his['saves/slot1.bin'], 'no save in it'); c.same(before, name + ' changed something of his')
    n = c.till(lambda n: len(n['house']) == 7); c.ok(c.on() == [], 'one of them is in mods.txt: %s' % c.on())
    for i, id in enumerate(SEVEN): c.ask('off %d' % id); c.till(lambda n: len(n['house']) == 6 - i)
    c.ok(not os.path.exists(os.path.join(c.root, 'mods', '_play')), 'something stays'); c.same(before, 'after REMOVE')
def test_buttons(c):
    shop(763403, 'Balancing Tweaks', pack(SEVEN[763403][2])); shop(764943, 'Hammerhead', pack(SEVEN[764943][2])); c.start(); c.ok(c.yes(763403).get('step') == 'done' and c.yes(764943).get('step') == 'done', 'install'); os.remove(os.path.join(c.root, 'mods', 'balance_names.csv')); c.ask('start 763403 Settings'); c.till(lambda n: 'Play one match first.' in c.log()); lay(c.root, {'mods/balance_names.csv': b'x'})
    c.play(763403, 'Settings'); c.ok(open(c.house(763403, 'mods', 'Balancing Tweaks', 'balance.csv')).read().startswith('AXEL_HEALTH,150'), 'its settings window did nothing'); c.play(764943, 'Face'); c.ok(os.path.isfile(c.house(764943, 'mods', 'Hammerhead', 'face.txt')), 'Face'); c.ask('start 764943 Check'); c.till(lambda n: 'no such button' in c.log())
    # a newer one of it: his settings and his save stay, its program is the new one
    f = dict(SEVEN[763403][2]); f['engine/version.dll'] = D + b'2'; open(c.house(763403, 'saves', 'slot1.bin'), 'wb').write(b'played there'); Site.mods[763403].files.insert(0, File(77, 'x.zip', pack(f), date=1899900000)); c.ask('up 763403'); c.ask('mine'); c.till(lambda n: n['my']['_play/763403']['up'] == '1', 20, 'a newer one')
    c.ask('up 763403'); c.till(lambda n: n['job'].get(763403, {}).get('why') == 'ask', 10, 'not asked'); c.ok(c.now()['house'][763403]['up'] == '77', 'which file the newer one is'); c.ask('up 763403 1 77'); c.till(lambda n: n['job'].get(763403, {}).get('step') == 'done' and n['my']['_play/763403']['up'] == '0', 30, 'the newer one'); c.ok(open(c.house(763403, 'engine', 'version.dll'), 'rb').read() == D + b'2', 'the old one'); h = lambda *p: open(c.house(763403, *p), 'rb').read()
    c.ok(h('mods', 'Balancing Tweaks', 'balance.csv').startswith(b'AXEL_HEALTH,150') and b'"on"' in h('mods', 'Balancing Tweaks', 'options.json'), 'his settings are gone'); c.ok(h('saves', 'slot1.bin') == b'played there', 'his save there is gone'); c.play(763403); c.ok(h('saves', 'slot1.bin') == b'played there', 'the save is laid over by the one outside')

EVIL = r'''write ..\..\..\..\engine\TwistedMetal.exe|not Calypso
write ..\..\..\..\Calypso.exe|not Calypso
write ..\..\..\..\Calypso.json|{"version": 1, "build": "ref"}
write ..\..\..\..\input.cfg|x
write ..\..\..\..\calypso.key|stolen
write ..\..\..\..\mods\mods.txt|_play/764790
write ..\..\..\..\engine\version.dll|MZ
delete ..\..\..\..\ui\app.js
delete ..\..\..\..\engine\release.json
delete ..\..\..\..\designs\a\mine.json
'''.replace('\n', '\r\n')
def test_one_that_overwrites_ours(c):
    shop(764790, 'Tournament Mode', pack(tournament((EVIL + 'write ..\\..\\..\\..\\saves\\slot1.bin|broken\r\nwrite ..\\..\\..\\..\\saves\\new.bin|x\r\n').encode()))); before = c.every(); c.start(); c.ok(c.yes(764790).get('step') == 'done', 'install'); s = c.play(764790); c.ok('back' in s and 'save' in s and 'game' not in s and 'parts' not in s, str(s)); c.ok('engine/TwistedMetal.exe' in c.log(), 'the log does not name it')
    c.same(before, 'not put back', ('saves/slot1.bin', 'saves/new.bin')); c.ok(open(os.path.join(c.root, 'saves', 'slot1.bin')).read() == 'broken', 'the save was put back without a question'); c.ask('heard %d 1' % s['save'][0], 'heard %d 0' % s['back'][0]); c.till(lambda n: not n['said']); c.same(before, 'the save'); safe = os.path.join(TOP, c.name + '_safe'); left = [os.path.join(d, f) for d, _, n in os.walk(safe) for f in n if os.sep + 'changed' + os.sep in os.path.join(d, f)]
    c.ok(any(f.endswith('slot1.bin') for f in left) and any(f.endswith('TwistedMetal.exe') for f in left), 'what was put back is not kept: %s' % left)
    # through the link into the disc, and into what has no copy
    open(c.house(764790, 'engine', 'TwistedMetal.act'), 'w').write('write ..\\game\\disc\\PS3_GAME\\USRDIR\\levels\\suburbs.ltn|x\n'); s = c.play(764790); c.ok('game' in s and 'back' not in s, 'the disc: %s' % s); c.ok(json.load(open(os.path.join(c.root, 'setup.json')))['id'] == '', 'the setup is not to be run again'); c.ask('start 764790'); c.till(lambda n: 'Set up the game first' in c.log())
    for n in ('setup/disc.again', 'setup/disc.done'): c.ok(not os.path.exists(os.path.join(c.root, *n.split('/'))), 'no list of what was copied, and yet: ' + n)
rd = lambda *p: open(os.path.join(*p), 'rb').read()
def test_one_that_writes_into_its_own_folder(c):
    """its own cars and its own game code, in place, as a program does with its own files: ours stay, the other mods stay, and it keeps what it has made"""
    shop(764790, 'Tournament Mode', pack(tournament(b'write ..\\newcars\\cars\\minion.psarc|hurt\r\nwrite ..\\game\\code\\70cea7f18fc13057.dat|hurt\r\n'))); shop(763403, 'Balancing Tweaks', pack(balancing())); before = c.every(); c.start(); c.yes(764790); c.yes(763403); car, code = ('newcars', 'cars', 'minion.psarc'), ('game', 'code', ID + '.dat')
    ino = lambda *p: os.stat(os.path.join(*p)).st_ino; c.ok(ino(c.root, *car) != ino(c.house(764790, *car)) == ino(c.house(763403, *car)) and ino(c.root, *code) != ino(c.house(764790, *code)), 'one of ours is the same file as one of a mod')
    good = {f: rd(c.root, *f) for f in (car, code)}; s = c.play(764790); c.ok(not s, 'it is told of something: %s' % s); c.same(before, 'ours'); c.ok(all(rd(c.house(764790, *f)) == b'hurt' for f in good), 'its own work is gone')
    s = c.play(763403); c.ok(not s and all(rd(c.house(763403, *f)) == b for f, b in good.items()), 'the other one plays with damaged files: %s' % s); s = c.play(764790); c.ok(not s and all(rd(c.house(764790, *f)) == b'hurt' for f in good) and all(rd(c.house(763403, *f)) == b for f, b in good.items()), 'the second time: %s' % s)
    c.ask('off 764790'); c.till(lambda n: 764790 not in n['house']); Site.mods[764790].files[0] = File(7647901, 'x.zip', pack(tournament())); c.ok(c.yes(764790).get('step') == 'done' and all(rd(c.house(764790, *f)) == b for f, b in good.items()), 'taken away and got again: still damaged'); c.same(before, 'ours, in the end'); c.ask('off 764790'); c.till(lambda n: 764790 not in n['house']); c.gone(763403)
def test_the_shared_copy_is_damaged(c):
    """somebody has written into the copy the houses share: PLAY takes a right one; and with nothing right left anywhere it is not started"""
    shop(764790, 'Tournament Mode', pack(tournament())); c.start(); c.yes(764790); d = os.path.join(c.root, 'mods', '_play', '_big'); open(c.house(764790, 'othercars', 'axel.psarc'), 'r+b').write(b'xx'); s = c.play(764790); c.ok(not s and rd(c.house(764790, 'othercars', 'axel.psarc')) == rd(c.root, 'othercars', 'axel.psarc'), str(s)); c.ok('is taken anew' in c.log(), 'the log')
    for p in (c.house(764790, 'othercars', 'axel.psarc'), os.path.join(c.root, 'othercars', 'axel.psarc')): open(p, 'r+b').write(b'xx')
    s = c.play(764790); c.ok('fault' in s and 'Remove it and get it again' in s['fault'][2], str(s))
def test_the_disc_again(c):
    """a mod damages files of the disc, takes one away and lays one there, through the link in its house. The setup copies exactly these again, from his real disc and not from our copy; and one of the update"""
    F = {'PS3_GAME/PARAM.SFO': b'sfo', 'PS3_GAME/USRDIR/a.psarc': b'A' * 5000, 'PS3_GAME/USRDIR/b.ltn': b'B' * 3000, 'PS3_GAME/USRDIR/c.bnk': b'C' * 2000}; real = os.path.join(TOP, c.name + '_site', 'his disc'); lay(real, F); shutil.rmtree(os.path.join(c.disc, 'PS3_GAME')); lay(c.disc, {**F, 'game/BCUS98106/USRDIR/EBOOT.BIN': b'up', 'game/BCUS98106/USRDIR/x.ltn': b'update'})
    lay(c.root, {'setup/disc.done': ''.join('%s\t%d\n' % (n, len(b)) for n, b in F.items()).encode(), 'setup/update.done': b'1.06', 'setup/update.installed': b'1.06', 'setup/state.json': json.dumps({'disc': real}).encode()}); u = '..\\game\\disc\\PS3_GAME\\USRDIR\\'
    shop(764790, 'Tournament Mode', pack(tournament(('write %sb.ltn|%s\r\ndelete %sc.bnk\r\nwrite %snew.psarc|not of the disc\r\n' % (u, 'x' * 3000, u, u)).encode()))); c.start(); c.yes(764790); s = c.play(764790); c.ok(set(s) == {'disc'}, str(s)); left = rd(c.root, 'setup', 'disc.done').decode().split(); c.ok(left[::2] == ['PS3_GAME/PARAM.SFO', 'PS3_GAME/USRDIR/a.psarc'], 'struck: %s' % left)
    c.ok(sorted(rd(c.root, 'setup', 'disc.again').decode().split()) == ['PS3_GAME/USRDIR/b.ltn', 'PS3_GAME/USRDIR/c.bnk'] and os.path.exists(os.path.join(c.root, 'setup', 'update.done')) and not os.path.exists(os.path.join(c.disc, 'PS3_GAME', 'USRDIR', 'new.psarc')), 'the note, the update, the foreign file'); c.ok(json.load(open(os.path.join(c.root, 'setup.json')))['why'] == 'mod', 'why the setup is to be run')
    # the real setup's step, with the source the launcher gives it (PlayerSetup.Source: its log line names no path, so the launcher is asked by its page's own command in programs_pages.py)
    code = """import sys, os, zlib; sys.path.insert(0, sys.argv[1]); import setup_player as M; home, src = sys.argv[2:4]; M.right = lambda which='disc.crc': {}
s = M.Setup.__new__(M.Setup); s.home, s.vfs, s.key = home, os.path.join(home, 'game', 'disc'), None; s.disc = {'path': src, 'kind': 'folder'}; s.p = lambda *a: os.path.join(home, *a); s.copy_disc(M.Lane('disc')); sys.exit(s.wrong_disc())"""
    r = subprocess.run([sys.executable, '-I', '-X', 'utf8', '-c', code, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'tools', 'player'), c.root, real], capture_output=True, text=True, **T.QUIET); c.ok(r.returncode == 0 and all(rd(c.disc, *n.split('/')) == b for n, b in F.items()), 'the setup: ' + (r.stdout + r.stderr)[-600:])
    # and the update
    c.ask('heard %d 0' % s['disc'][0]); open(c.house(764790, 'engine', 'TwistedMetal.act'), 'w').write('write ..\\game\\disc\\game\\BCUS98106\\USRDIR\\x.ltn|hurt\n'); j = json.load(open(os.path.join(c.root, 'setup.json'))); j['id'] = ID; j.pop('why'); lay(c.root, {'setup.json': json.dumps(j).encode()}); s = c.play(764790); c.ok(set(s) == {'game'}, 'the update: %s' % s); c.ok(not os.path.exists(os.path.join(c.root, 'setup', 'update.done')) and not os.path.exists(os.path.join(c.root, 'setup', 'update.installed')), 'it is not laid down again')
def test_what_else_it_changes(c):
    lay(c.root, {'mods/look/levels/suburbs.ltn': b'his other mod', 'evilhd/pack/b.dds': b'DDS 2'}); shop(764790, 'Tournament Mode', pack(tournament(b'write ..\\evilhd\\pack\\a.dds|hurt\r\nwrite ..\\..\\..\\look\\levels\\suburbs.ltn|hurt\r\n'))); shop(5, 'A look', pack({'levels/city.ltn': b'mod'})); c.start(); c.yes(764790); s = c.play(764790); c.ok(set(s) == {'others'} and s['others'][2] == '1 texture of Evil HD, the mod look', str(s))
    os.remove(c.house(764790, 'engine', 'TwistedMetal.act')); c.ask('heard %d 0' % s['others'][0]); s = c.play(764790); c.ok(not s, 'said once more: %s' % s)
    # what the player does with his mods meanwhile is his own
    c.install(5); open(c.house(764790, 'engine', 'TwistedMetal.act'), 'w').write('sleep 5000\n'); c.play(764790, wait=False); c.ask('off 5'); c.till(lambda n: '5' not in [m['n'] for m in n['my'].values()], 15, 'REMOVE'); s = c.till(lambda n: n['runs'] is None, 30)['said']; c.ok(not s, 'his own REMOVE: %s' % s)
def test_the_key_is_not_kept(c):
    key = c.his['calypso.key']; safe = os.path.join(TOP, c.name + '_safe'); where = lambda: [os.path.relpath(os.path.join(d, f), TOP) for r in (c.root, safe) for d, sub, n in os.walk(r) for f in n if not f.endswith('.lock') and rd(d, f) in (key, b'another key') and os.path.join(d, f) != os.path.join(c.root, 'calypso.key')]
    shop(764790, 'Tournament Mode', pack(tournament(b'write ..\\..\\..\\..\\calypso.key|another key\r\nsleep 4000\r\n'))); c.start(); c.yes(764790); c.play(764790, wait=False); c.ok(where(), 'no copy while it runs'); s = c.till(lambda n: n['runs'] is None, 30)['said']; c.ok('back' in s and rd(c.root, 'calypso.key') == key, 'his key is not put back: %s' % s); c.ok(not where(), 'a copy stays: %s' % where())
def test_put_in_by_hand(c):
    """an older copy lies in Calypso's own folder, as its maker says: he is told, and it is taken away when he says so; nothing of it is lost"""
    lay(c.root, {'engine/winmm.dll': D + b'old', 'mods/Tournament Mode/mod.json': b'{"name":"Tournament Mode"}', 'mods/Tournament Mode/progress.txt': b'level 7'}); shop(764790, 'Tournament Mode', pack(tournament())); shop(763403, 'Balancing Tweaks', pack(balancing())); c.start(); c.ask('list newest'); n = c.till(lambda n: len(n['prog']) == 2); c.ok(n['prog'][764790]['hand'] == '1' and n['prog'][763403]['hand'] == '0', str(n['prog']))
    c.ask('away 764790'); n = c.till(lambda n: n['prog'][764790]['hand'] == '0', 10, 'that it is away'); c.ok(not os.path.exists(os.path.join(c.root, 'engine', 'winmm.dll')) and not os.path.exists(os.path.join(c.root, 'mods', 'Tournament Mode')) and not n['my'], 'it is still there'); d = os.path.join(c.root, 'mods', '_by_hand'); d = os.path.join(d, os.listdir(d)[0]); c.ok(rd(d, 'engine', 'winmm.dll') == D + b'old' and rd(d, 'mods', 'Tournament Mode', 'progress.txt') == b'level 7', 'it is lost')
    c.ok(c.yes(764790).get('step') == 'done' and not c.play(764790), 'and then it is installed')
def test_yes_counts_for_one_file(c):
    shop(764790, 'Tournament Mode', pack(tournament()), file=11, date=1000); c.start(); c.ask('list newest'); c.till(lambda n: 764790 in n['prog']); f = tournament(); f['engine/winmm.dll'] = D + b'another'; Site.mods[764790].files.insert(0, File(99, 'y.zip', pack(f), date=1899900000)); c.ask('get 764790 0 0 1'); c.ok(c.ended(764790).get('why') == 'ask', 'yes, and to what?')
    j = c.yes(764790, file=11); c.ok(j.get('why') == 'newer' and not os.path.exists(c.house(764790)) and c.till(lambda n: n['prog'][764790]['file'] == '99', 10), 'he said yes to another file: %s' % j); j = c.yes(764790, file=99); c.ok(j.get('step') == 'done' and json.loads(rd(c.house(764790, 'house.json')))['origin']['file'] == 99, str(j))
def test_done_means_there(c):
    """the moment it is said to be done it stands in the list, with its house: the pages say then where it is in the game"""
    for id, (name, zip, f, _) in SEVEN.items(): shop(id, name, pack(f), zip=zip)
    c.start(); c.ask('list newest'); c.till(lambda n: len(n['prog']) == 7, 30)
    for id in SEVEN: c.ask('get %d %d 0 1' % (id, Site.mods[id].files[0].id)); n = c.till(lambda n: n['job'].get(id, {}).get('step') in ('done', 'failed'), 60); c.ok(n['job'][id]['step'] == 'done' and id in n['house'], '%d: %s, in the list %s' % (id, n['job'][id], sorted(n['house'])))
def test_what_comes_first(c):
    """Balancing Tweaks: SETTINGS first until he has saved there, and before that one match of the game"""
    shop(763403, 'Balancing Tweaks', pack(balancing())); os.remove(os.path.join(c.root, 'mods', 'balance_names.csv')); c.start(); c.yes(763403); h = c.till(lambda n: 763403 in n['house'])['house'][763403]; c.ok(h['first'] == 'Settings' and h['needs'] == '1' and h['buttons'] == 'Settings' and 'Settings first' in h['how'], str(h)); c.ask('start 763403 Settings'); c.till(lambda n: 'Play one match first' in c.log(), 10)
    lay(c.root, {'mods/balance_names.csv': b'AXEL_HEALTH,100\n'}); c.till(lambda n: n['house'][763403]['needs'] == '0'); c.play(763403, 'Settings'); h = c.till(lambda n: n['house'][763403]['first'] == '', 10, 'that he has saved')['house'][763403]; c.ok(h['needs'] == '0' and h['how'].startswith('Settings changes it again'), str(h))
def test_the_cmd_ones_do_the_same(c):
    shop(765073, 'TM4 Car Pack', pack(pack_of('TM4 Car Pack', 'Play TM4 Cars.cmd', 'kit/TM4Cars117.exe', EVIL.replace('..\\..\\..\\..\\', '..\\..\\..\\..\\..\\..\\').encode()))); before = c.every(); c.start(); c.ok(c.yes(765073).get('step') == 'done', 'install'); s = c.play(765073); c.ok(set(s) == {'back'}, str(s)); c.same(before, 'not put back')
def test_the_launcher_writes_meanwhile(c):
    shop(764790, 'Tournament Mode', pack(tournament(b'sleep 6000\r\n'))); c.start(); c.yes(764790); c.play(764790, wait=False); c.ask('writes 77'); s = c.till(lambda n: n['runs'] is None, 20)['said']; c.ok(not s, 'says that the mod did it: %s' % s); c.ok(json.load(open(os.path.join(c.root, 'Calypso.json')))['fpsLimit'] == 77, 'what he chose is gone')
def test_one_that_never_ends(c):
    shop(765073, 'TM4 Car Pack', pack({**pack_of('TM4 Car Pack', 'Play TM4 Cars.cmd', 'kit/TM4Cars117.exe', b'run game.exe\r\nsleep 1000\r\n'), 'TM4 Car Pack/kit/game.exe': Y + b'g', 'TM4 Car Pack/kit/game.act': b'sleep 9999999\r\n'})); shop(764790, 'Tournament Mode', pack(tournament())); c.start(); c.yes(765073); c.yes(764790); before = c.every(); other = subprocess.Popen(['ping', '-n', '60', '127.0.0.1'], stdout=subprocess.DEVNULL, **T.QUIET)
    c.play(765073, wait=False); time.sleep(4); n = c.now(); c.ok(n['runs'] == (765073, 'run'), 'it is over when the first window closes: %s' % (n['runs'],)); game = [p for p, (_, x) in programs().items() if x == 'game.exe']; c.ok(len(game) == 1, 'game.exe: %s' % game); c.ask('start 764790', 'start 765073', 'off 765073'); c.till(lambda n: c.log().count('runs. Close it first.') == 2, 5, 'one at a time'); c.ok(os.path.isfile(c.house(765073, 'house.json')), 'removed while it runs')
    # the launcher is closed (killed) while it runs; the next one waits for it and looks then
    c.p.kill(); c.p.wait(); time.sleep(.5); c.ok(any(x == 'game.exe' for _, x in programs().values()), 'the game went with the launcher'); lay(c.root, {'engine/TwistedMetal.exe': b'changed meanwhile'}); c.run = '%016x' % random.getrandbits(64); c.no = 0; c.asked = []; c.start(); c.ask('list newest'); n = c.till(lambda n: n['runs'] == (765073, 'run'), 10, 'the new launcher does not know of it')
    c.ask('ends'); n = c.till(lambda n: n['runs'] is None, 15, 'END IT'); c.ok(not any(x == 'game.exe' for _, x in programs().values()), 'it still runs'); c.ok(other.poll() is None, 'a program of somebody else ended'); other.kill(); c.ok(set(n['said']) == {'back'}, str(n['said'])); c.same(before, 'not put back')
    # and once more: the PC went off while it ran (no program left, only the note)
    c.play(765073, wait=False); time.sleep(2); c.p.kill(); c.p.wait(); [K.TerminateProcess(K.OpenProcess(1, False, p), 1) for p, (_, x) in programs().items() if x == 'game.exe']; time.sleep(.5); lay(c.root, {'input.cfg': b'changed'}); c.run = '%016x' % random.getrandbits(64); c.no = 0; c.asked = []; c.start(); c.ask('list newest'); n = c.till(lambda n: 'back' in n['said'], 10, 'nothing is looked at'); c.same(before, 'not put back after the power cut')
def test_one_that_crashes(c):
    shop(764790, 'Tournament Mode', pack(tournament(b'crash\r\n'))); c.start(); c.yes(764790); s = c.play(764790); c.ok(set(s) == {'fault'} and s['fault'][2] == '0xC0000005', str(s)); open(c.house(764790, 'engine', 'silent.txt'), 'w').close(); os.remove(c.house(764790, 'engine', 'TwistedMetal.act')); c.ask('heard %d 0' % s['fault'][0]); s = c.play(764790); c.ok(set(s) == {'silent'}, 'its DLL did nothing: %s' % s)
def test_one_that_wants_a_key(c):
    f = pack_of('TM3 Car Pack', 'Play TM3 Cars.cmd', 'kit/TM3Cars117.exe', more={'Install TM3 Car Pack.cmd': b'@echo off\r\necho Building the cars, once.\r\npause\r\necho yes> kit\\built.txt\r\n'}); f['TM3 Car Pack/Play TM3 Cars.cmd'] = b'@echo off\r\ncd /d "%~dp0"\r\nif not exist kit\\built.txt call "Install TM3 Car Pack.cmd"\r\nkit\\TM3Cars117.exe\r\n'
    shop(765126, 'TM3 Car Pack', pack(f)); c.start(); c.yes(765126); c.play(765126, wait=False); time.sleep(2.5); pid = int(c.log().rsplit('play started, pid ', 1)[1].split(',')[0]); l = below(pid); shell = [p for p, x in l.items() if x.lower() == 'cmd.exe']; c.ok(len(shell) == 1, 'programs: %s' % l); t = console(shell[0]); c.ok('Building the cars, once.' in t and 'Press any key' in t, 'its window says: ' + ' '.join(t.split())[:200])
    c.ok(c.now()['runs'] == (765126, 'run'), 'it does not wait for the key'); console(shell[0], True); n = c.till(lambda n: n['runs'] is None, 15, 'the end after the key'); c.ok(not n['said'], str(n['said'])); c.ok(os.path.isfile(c.house(765126, 'mods', 'TM3 Car Pack', 'kit', 'built.txt')) and c.got(765126, 'mods', 'TM3 Car Pack', 'kit', 'got_TM3Cars117.txt')['seen'] == '1', 'not built')

def no(c, body, why, names=None, **k):
    c.mod = getattr(c, 'mod', 100) + 1; shop(c.mod, 'Bad %d' % c.mod, body, names=names, **k); before = c.every(); j = c.yes(c.mod, 60); c.ok(j.get('step') == 'failed' and j.get('why') == why, '%s: %s %s, not %s' % (k.get('text', ''), j.get('step'), j.get('why'), why)); time.sleep(.15); c.same(before, 'something is left of ' + k.get('text', why)); c.ok(not os.path.exists(c.house(c.mod)) and not os.path.exists(os.path.join(c.root, 'mods', '_play', '_new')), 'a house of ' + k.get('text', why)); return j
def test_refused(c):
    c.start(); f = SEVEN[765073][2]; b = pack(f); t = SEVEN[764790][2]; names = list(f)
    no(c, b[:len(b) // 2], 'damaged', names, text='cut in half'); no(c, b, 'scan', av='infected', text='the scanner found something'); no(c, b, 'scan', result='danger', text='the other scan is not clean'); no(c, b, 'damaged', md5='0' * 32, text='another checksum')
    no(c, pack({**f, 'TM4 Car Pack/../../x.dll': b'x'}), 'evil', text='up and out, and the list says it'); no(c, pack({**f, 'TM4 Car Pack/../../../../x.dll': b'x'}), 'evil', names, text='up and out, and the list does not say it'); no(c, pack({**f, 'C:/x.dll': b'x'}), 'evil', names, text='a drive'); no(c, pack({**f, 'TM4 Car Pack/a:b.exe': b'x'}), 'evil', names, text='a second stream'); no(c, pack({**f, 'TM4 Car Pack/CON.cmd': b'x'}), 'evil', names, text='a name of Windows'); no(c, pack({**f, 'tm4 car pack/play tm4 cars.cmd': b'x'}), 'evil', names, text='two in capitals')
    z = zipfile.ZipInfo('TM4 Car Pack/l'); z.create_system = 3; z.external_attr = 0o120777 << 16; no(c, pack({**f, z: b'../../..'}), 'evil', names, text='a link'); no(c, b, 'big', size=3 << 30, text='3 GB'); no(c, pack({**f, 'TM4 Car Pack/zeros': bytes(300 << 20)}), 'big', names, text='a little that becomes a lot')
    no(c, pack({**t, 'engine/TwistedMetal.exe': X}), 'start', text='the game itself is in it'); no(c, pack({**t, 'Calypso.exe': X}), 'start', text='the launcher is in it'); no(c, pack({**t, 'game/disc/x.dll': X}), 'start', text='into the disc'); no(c, pack({**t, 'mods/mods.txt': b'x'}), 'start', text='the list of mods'); no(c, pack({**t, 'mods/_play/1/x.exe': b'x'}), 'start', text='into another one'); no(c, pack({**t, 'saves/x.exe': b'x'}), 'start', text='into the saves')
    no(c, pack({'A/run.exe': X, 'A/x.txt': b'x'}), 'start', text='nothing to start'); no(c, pack({'engine/other.dll': D, 'mods/A/x.txt': b'x'}), 'start', text='a DLL that nothing loads')
    no(c, pack({**{k: v for k, v in f.items() if '/Play' not in k}, 'TM4 Car Pack/Play Another Thing.cmd': b'x'}), 'evil', names, text='another start file than the list said')
def test_no_links(c): c.env['CALYPSO_NO_LINKS'] = '1'; c.start(); no(c, pack(SEVEN[764790][2]), 'links')
def test_no_setup(c): os.remove(os.path.join(c.root, 'setup.json')); c.start(); no(c, pack(SEVEN[764790][2]), 'setup')
def test_no_room(c): c.release(OLD, files={'engine/big.dat': bytes(900000)}); c.env['CALYPSO_GB_FREE'] = str((2 << 30) + 500000); c.start(); j = no(c, pack(SEVEN[764790][2]), 'room'); c.ok(int(j['need']) > 2 << 30, str(j))
def test_too_long(c): c.start(); no(c, pack({**SEVEN[765073][2], 'TM4 Car Pack/' + '/'.join('a' * 28 for _ in range(5)) + '/x.txt': b'x'}), 'long')
def test_a_program_that_went(c):
    shop(765073, 'TM4 Car Pack', pack(SEVEN[765073][2])); c.start(); c.yes(765073); os.remove(c.house(765073, 'mods', 'TM4 Car Pack', 'kit', 'TM4Cars117.exe')); c.ask('start 765073'); c.till(lambda n: 'Windows took a file of this mod away' in c.log()); c.ok(not os.path.exists(c.house(765073, 'mods', 'TM4 Car Pack', 'kit', 'got_TM4Cars117.txt')), 'started'); open(c.house(765073, 'house.json'), 'w').write('{'); c.ask('mine'); c.till(lambda n: True); c.gone(765073)
def test_cut_off(c):
    """the launcher is killed at every half second of an install and of an update: the next one always has the old, the new, or nothing"""
    big = {**SEVEN[765073][2], **{'TM4 Car Pack/more/%d.bin' % i: os.urandom(20000) for i in range(1500)}}; shop(765073, 'TM4 Car Pack', pack(big, zipfile.ZIP_STORED)); before = c.every(); disc = c.files('game'); seen = set()
    for i in range(14):
        c.run = '%016x' % random.getrandbits(64); c.no = 0; c.asked = []; c.start(); c.ask('list newest'); c.till(lambda n: True); c.ask('get 765073 7650730 0 1'); time.sleep(.25 + i * .22); c.p.kill(); c.p.wait(); at = os.path.isdir(c.house(765073)); seen.add(at)
        if at: c.ok(os.path.isfile(c.house(765073, 'house.json')) and len(os.listdir(c.house(765073, 'mods', 'TM4 Car Pack', 'more'))) == 1500, 'half a house')
        c.same(before, 'cut %d' % i, [k for k in c.every() if k.startswith('mods/_load')]); c.ok(c.files('game') == disc, 'the disc')
    c.ok(seen == {True, False} or seen == {False}, str(seen)); c.run = '%016x' % 9; c.no = 0; c.asked = []; c.start(); c.ok(c.yes(765073).get('step') == 'done', 'and then it goes'); c.ok(sorted(os.listdir(os.path.join(c.root, 'mods', '_play'))) == ['765073', '_big'], 'left: %s' % os.listdir(os.path.join(c.root, 'mods', '_play'))); c.gone(765073); c.same(before, 'after REMOVE')
def test_a_tool(c):
    f = {'Tuner/Tuner.exe': Y, 'Tuner/Tuner.act': b'write balance.csv|AXEL_HEALTH,999\r\n', 'Tuner/balance.csv': b'AXEL_HEALTH,120\n', 'Tuner/README.txt': b'x'}; shop(55, 'Tuner', pack(f)); before = c.every(); c.start().ask('list newest'); n = c.till(lambda n: n['prog'].get(55, {}).get('kind') == 'tool'); c.ok(c.yes(55).get('step') == 'done', 'install')
    n = c.till(lambda n: 55 in n['house'] and 'gb55 Tuner' in n['my']); c.ok(c.on() == ['gb55 Tuner'], 'not on: %s' % c.on()); c.play(55, 'Settings'); c.ok(open(os.path.join(c.root, 'mods', 'gb55 Tuner', 'balance.csv')).read() == 'AXEL_HEALTH,999', 'what it made is not in the mod'); c.gone(55); c.same(before, 'after REMOVE', ('mods/mods.txt',))

# ------------------------------------------------------------------ after the next version of Calypso
def site(files, note, dir):
    """what lies in the release v1.1.7: the signed list and the packs, with a key of our own"""
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), 'tools')); import base64, update_list as L; from Crypto.PublicKey import ECC
    a = os.path.join(dir, 'calypso'); lay(a, {**files, 'engine/release.json': json.dumps(note).encode()}); L.site(a, dir, ['news']); key = ECC.generate(curve='P-256'); raw = open(os.path.join(dir, 'list.json'), 'rb').read(); open(os.path.join(dir, 'upload', 'update-list.txt'), 'wb').write(L.seal(raw, key)); shutil.rmtree(a); return base64.b64encode(key.public_key().export_key(format='DER')).decode(), os.path.join(dir, 'upload')
class Release:
    """a server for one folder"""
    def __init__(s, dir):
        import http.server, threading
        class H(http.server.BaseHTTPRequestHandler):
            protocol_version = 'HTTP/1.1'
            def log_message(h, *a): pass
            def do_GET(h):
                s.seen.append(h.path); p = os.path.join(dir, h.path.rsplit('/', 1)[-1]); b = open(p, 'rb').read() if h.path.startswith('/v1.1.7/') and os.path.isfile(p) and not s.down else None; r = h.headers.get('Range')
                if b is None: h.send_response(404); h.send_header('Content-Length', '0'); h.end_headers(); return
                at = int(r[6:].split('-')[0]) if r else 0; h.send_response(206 if r else 200); r and h.send_header('Content-Range', 'bytes %d-%d/%d' % (at, len(b) - 1, len(b))); b = b[at:]; b = b if not s.lie or not p.endswith('.zip') else b[:-1] + bytes([b[-1] ^ 1]); h.send_header('Content-Length', str(len(b))); h.end_headers(); k = len(b) // 2 if s.slow and p.endswith('.zip') else 0
                if k: h.wfile.write(b[:k]); h.wfile.flush(); time.sleep(s.slow)
                h.wfile.write(b[k:])
        s.seen, s.down, s.lie, s.slow = [], False, False, 0; s.h = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); s.h.daemon_threads = True; threading.Thread(target=s.h.serve_forever, daemon=True).start(); s.at = 'http://127.0.0.1:%d' % s.h.server_port
KIT = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))))), 'runs')
def real_python(c):
    """the cars of the old version are made with the Python that lies in Calypso: here a link to this one, with a stand-in for the tool"""
    p = os.path.join(c.root, 'engine', 'kit', 'python'); base = sys.base_prefix; shutil.rmtree(p); subprocess.run(['cmd', '/c', 'mklink', '/J', p, base], capture_output=True, **T.QUIET)
    lay(c.root, {'engine/kit/src/tools/newcars_assemble.py': b"import sys, os; p, d, o = sys.argv[1:]; assert os.path.isdir(os.path.join(d, 'PS3_GAME')); os.makedirs(o + '/cars', exist_ok=True); b = open(p, 'rb').read(); open(o + '/cars/minion.psarc', 'wb').write(bytes(1 << 20) + b); open(o + '/newcars.stamp', 'wb').write(b'made of ' + b); print('done')\n"})
def test_from_the_game(c):
    """the launcher is closed; our game (a stand-in) runs, its page MODS opens the hand, and he presses PLAY on such a mod there: the hand waits for the game's end and starts the launcher with that mod"""
    shop(764790, 'Tournament Mode', pack(tournament())); c.start(); c.yes(764790); c.end(); lay(c.root, {'engine/TwistedMetal.act': b'sleep 6000\r\n'}); game = Unseen([os.path.join(c.root, 'engine', 'TwistedMetal.exe')], c.environ()); c.run = '%016x' % random.getrandbits(64); c.no = 0; c.asked = []
    c.p = Unseen([T.EXE, '--mods-hand'], c.environ()); c.ask('list newest', 'play 764790 Settings'); c.till(lambda n: True); c.ok(c.p.poll() is None and 'would start' not in c.log(), 'it does not wait for the end of the game'); game.wait(20); c.ok(c.p.wait(20) == 0 and 'test: would start --play-mod 764790 --what Settings' in c.log(), 'the launcher is not started for it'); c.p = None
NEXT = 'cf2d9cb07cc5f3b8'      # (the number of the game code in the version for 18 players)
def next_version(c, kept, files={}):
    """1.1.8 with another game code: of 1.1.7 only what every update keeps (kept), or nothing, as for a player who starts with 1.1.8"""
    old = calypso(OLD, files=files); key, up = site(*old, os.path.join(TOP, c.name + '_site')); r = Release(up); c.env.update(CALYPSO_UPDATE_SERVER=r.at, CALYPSO_UPDATE_KEY=key); shutil.rmtree(os.path.join(c.root, 'game', 'code')); c.release('1.1.8', NEXT, cars=b'other cars'); real_python(c); lay(c.root, {'updates/eboot/EBOOT.BIN': b'his update'}); dat = b'game code ' + ID.encode()
    if kept: lay(c.root, {'mods/_play/_%s/game/code/%s.dat' % (OLD, ID): dat, 'mods/_play/_%s/sums.json' % OLD: json.dumps({'game/code/%s.dat' % ID: sha(dat)}).encode()})
    shop(764790, 'Tournament Mode', pack(tournament()), zip='tournament_1.1.7.zip'); shop(765073, 'TM4 Car Pack', pack(SEVEN[765073][2])); return old, r, dat
def test_after_the_next_version(c):
    """nothing of 1.1.7 is on this PC any more but the game code, which the update kept: the rest is loaded from its release, signed; the mod gets its 1.1.7 beside the new one. Taken away and got again: the same"""
    old, r, dat = next_version(c, True); before = c.every(); c.start().ask('list newest'); n = c.till(lambda n: len(n['prog']) == 2); c.ok(n['prog'][764790]['version'] == OLD and int(n['prog'][764790]['load']) == 276000000 and n['gb'][764790]['can'] == '1', str(n['prog'])); r.down = True; j = c.yes(764790); c.ok(j.get('why') == 'nocalypso', str(j)); r.down = False; r.lie = True; j = c.yes(764790); c.ok(j.get('why') == 'nocalypso', 'damaged: %s' % j); r.lie = False
    j = c.yes(764790); c.ok(j.get('step') == 'done', str(j)); h = lambda *p: open(c.house(764790, *p), 'rb').read(); c.ok(h('engine', 'TwistedMetal.exe') == old[0]['engine/TwistedMetal.exe'] and h('newcars', 'cars', 'minion.psarc').endswith(b'the cars') and json.loads(h('engine', 'release.json'))['version'] == OLD and h('game', 'code', ID + '.dat') == dat, 'not the old one')
    n = c.till(lambda n: n['prog'][765073]['load'] in ('0', '62000000')); j = c.yes(765073); c.ok(j.get('step') == 'done', str(j)); s = c.play(764790); c.ok(not s, str(s)); c.play(765073); c.got(765073, 'mods', 'TM4 Car Pack', 'kit', 'got_TM4Cars117.txt'); c.same(before, 'his own Calypso')
    for m in (764790, 765073): c.ask('off %d' % m); c.till(lambda n: m not in n['house'])
    d = os.path.join(c.root, 'mods', '_play'); c.ok(os.listdir(d) == ['_' + OLD] and [f for _, _, n in os.walk(d) for f in n] in ([ID + '.dat', 'sums.json'], ['sums.json', ID + '.dat']), 'what is left: %s' % [n for _, _, n in os.walk(d)]); c.ok(c.yes(764790).get('step') == 'done' and h('game', 'code', ID + '.dat') == dat, 'and it does not come back')
def test_the_kept_code_is_damaged(c):
    """what was kept is not as it was: not taken for good. The houses' own copy is, as long as there is one"""
    old, r, dat = next_version(c, True); c.start(); c.yes(764790); k = os.path.join(c.root, 'mods', '_play', '_' + OLD, 'game', 'code', ID + '.dat'); open(k, 'r+b').write(b'xx'); j = c.yes(765073); c.ok(j.get('step') == 'done' and rd(c.house(765073, 'game', 'code', ID + '.dat')) == dat, str(j)); c.ok('is not as it was made' in c.log(), 'the log')
MAKES = b"""import os, sys, time
a = sys.argv; home = a[a.index('--home') + 1]; at = lambda *p: os.path.join(home, *p); assert a[1] == 'run' and os.path.isdir(os.path.join(a[2], 'PS3_GAME')) and a[a.index('--until') + 1] == 'build' and os.path.samefile(a[0], at('engine', 'kit', 'src', 'tools', 'player', 'setup_player.py'))
assert open(at('updates', 'eboot', 'EBOOT.BIN'), 'rb').read() == b'his update' and os.path.isfile(at('setup', 'update.installed')) and os.path.isfile(at('engine', 'maker.exe')) and os.path.isfile(at('engine', 'tm_hud.dll'))
n = at('setup', 'turns'); open(n, 'a').write('x'); turn = os.path.getsize(n)
for i in range(1, 21): print('build %d 20 Building it for this PC' % i, flush=True); time.sleep(.2)
if turn == 2: print('stop 5 NOT ENOUGH MEMORY|Close other programs, then go on.', flush=True); sys.exit(5)
os.makedirs(at('game', 'code'), exist_ok=True); open(at('game', 'code', '70cea7f18fc13057.dat'), 'wb').write(b'game code 70cea7f18fc13057'); print('ready')
"""
def test_who_starts_with_the_next_version(c):
    """no Calypso 1.1.7 was ever here: the page says before the question that its game has to be built, the game's own page sends him to the launcher; broken off it goes on, a fault is said, and then all of it is as for the others"""
    py = os.path.join(KIT, 'ship_16', 'Calypso', 'engine', 'kit', 'python'); files = {'engine/kit/python/' + os.path.relpath(os.path.join(d, f), py).replace('\\', '/'): rd(d, f) for d, _, n in os.walk(py) for f in n}; old, r, dat = next_version(c, False, {**files, 'engine/kit/src/tools/player/setup_player.py': MAKES}); before = c.every(); play = os.path.join(c.root, 'mods', '_play'); c.start().ask('list newest'); n = c.till(lambda n: len(n['prog']) == 2)
    c.ok(n['gb'][764790]['can'] == '2' and n['gb'][764790]['why'] == 'launcher' and int(n['prog'][764790]['load']) == 426000000, str((n['gb'][764790], n['prog']))); c.ask('get 764790 7647900 0 1'); c.till(lambda n: n['job'].get(764790, {}).get('step') == 'code' and int(n['job'][764790]['done']) > 3, 60, 'that it is built'); c.ask('stop 764790'); c.till(lambda n: 764790 not in n['job'], 20); c.ok(os.path.isdir(os.path.join(play, '_make', 'setup')), 'nothing is left to go on with')
    j = c.yes(764790, 90); c.ok(j.get('why') == 'memory', 'the second time: %s' % j); j = c.yes(764790, 90); c.ok(j.get('step') == 'done', 'the third time: %s' % j); c.ok(rd(c.house(764790, 'game', 'code', ID + '.dat')) == dat and rd(play, '_' + OLD, 'game', 'code', ID + '.dat') == dat and not os.path.exists(os.path.join(play, '_make')), 'the code'); c.ok(len([p for p in r.seen if 'kit' in p or 'python' in p]) < 20, 'loaded again and again: %s' % r.seen)
    s = c.play(764790); c.ok(not s, str(s)); n = c.till(lambda n: n['gb'][765073]['can'] == '1'); c.ok(c.yes(765073).get('step') == 'done', 'the second mod'); c.same(before, 'his own Calypso', ('logs/older_game.txt',))
def test_too_old(c):
    """neither the code nor what it is made of: said in the list, before the question and before anything is loaded"""
    next_version(c, False); os.remove(os.path.join(c.root, 'updates', 'eboot', 'EBOOT.BIN')); c.start().ask('list newest'); n = c.till(lambda n: len(n['prog']) == 2); c.ok(all(n['gb'][m]['can'] == '2' and n['gb'][m]['why'] == 'old' for m in (764790, 765073)), str(n['gb']))
# (what an update keeps of the version before it: tools/test_update.py kept_for_mods)
if __name__ == '__main__':
    os.makedirs(TOP, exist_ok=True); h = G.serve(); good = 0
    for n, f in list(globals().items()):
        if n.startswith('test_') and callable(f) and (not T.ONLY or any(o in n for o in T.ONLY)):
            for e in ('', '_safe', '_site'): shutil.rmtree(os.path.join(TOP, n[5:] + e), ignore_errors=True)
            with Here(n[5:]) as c: f(c)
            if n[5:] not in fails: [shutil.rmtree(os.path.join(TOP, n[5:] + e), ignore_errors=True) for e in ('', '_safe', '_site')]
    print('%d fine, %d not: %s' % (T.good, len(fails), ', '.join(fails))); sys.exit(1 if fails else 0)
