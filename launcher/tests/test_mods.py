"""The mods of others: fetching, judging, unpacking, taking away, tried with the real launcher (ModPack.cs, GameBanana.cs, ModShop.cs, ModsHand.cs) against
gb_fake.py on this PC. No window, no mod of anybody else, nothing leaves this PC.

  dotnet publish launcher/Calypso.Launcher.csproj -c Release -p:UpdateTest=1 -o <folder A>      the launcher that can be led to 127.0.0.1; never for players
  python -I -X utf8 launcher/tests/test_mods.py <folder A> <empty folder for the tests> [part of a test's name, or several with commas]"""
import io, json, os, random, shutil, struct, subprocess, sys, time, zipfile, zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gb_fake as G
from gb_fake import File, Mod, Site, pack
LINUX = os.name != 'nt'; EXE = os.path.join(os.path.abspath(sys.argv[1]), 'calypso' if LINUX else 'Calypso.exe'); TOP = os.path.abspath(sys.argv[2]); ONLY = sys.argv[3].split(',') if len(sys.argv) > 3 else []
QUIET = {} if LINUX else {'creationflags': 0x08000000}
GAME = ['levels/suburbs.psarc', 'mplevels/suburbs.psarc', 'levels/suburbs.ltn', 'cars/axel/axl_prot.rtt', 'cars/axel.psarc', 'chars/suburbs_ai.psarc', 'globals/rt/textures/sky_suburbs.rtt', 'audio/levels/suburbs.bnk', 'ui/gfx/ui_i56b.dds', 'tea/suburbs.tvm3', 'movies/intro.avi']
P = b'PSAR' + bytes(range(256)) * 40
fails, good = [], 0

class Here:
    """a Calypso with a small made-up game, and its hand"""
    def __init__(s, name, **env):
        s.name, s.root = name, os.path.join(TOP, name); s.bad = []; s.env = env; s.no = 0; s.p = None; s.run = '%016x' % random.getrandbits(64); s.asked = []
        for g in GAME: p = os.path.join(s.root, 'game', 'disc', 'PS3_GAME', 'USRDIR', *g.split('/')); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(b'the game')
        open(os.path.join(s.root, 'play.bat'), 'w').close(); s.hand = os.path.join(s.root, 'mods', '_hand'); os.makedirs(s.hand); Site.mods, Site.mode, Site.slow, Site.seen, Site.bad = {}, '', 0, [], []
    def environ(s): return {**os.environ, 'CALYPSO_ROOT': s.root, 'CALYPSO_GB_SERVER': Site.at, 'CALYPSO_GB_PACE': '20', 'CALYPSO_GB_PATIENCE': '3000', **s.env}
    def start(s): s.p = subprocess.Popen([EXE, '--mods-test'], env=s.environ(), **QUIET); return s
    def ask(s, *what):
        for w in what: s.no += 1; s.asked.append('%d %s' % (s.no, w))
        p = os.path.join(s.hand, 'do.txt'); open(p + '.new', 'w', encoding='utf-8', newline='\n').write('calypso 1\nrun %s\non 1\n' % s.run + ''.join(a + '\n' for a in s.asked[-20:]))
        for _ in range(100):
            try: os.replace(p + '.new', p); return
            except PermissionError: time.sleep(.02)
    def now(s):
        try: t = open(os.path.join(s.hand, 'now.txt'), encoding='utf-8', newline='\n').read()
        except OSError: return None
        o = {'gb': {}, 'my': {}, 'job': {}, 'way': [], 'order': [], 'mine': []}
        for l in t.split('\n')[:-1]:
            f = l.split('\t')
            if len(f) == 1: k, _, v = l.partition(' '); o[k] = v
            elif f[0] == 'gb': o['gb'][int(f[1])] = dict(zip('can why have likes size flash pic files textures balance name author version licence same text'.split(), f[2:])); o['order'].append(int(f[1]))
            elif f[0] == 'my': o['my'][f[12]] = dict(zip('n on up upsize ours taken gone pic files textures balance id name author version licence same text'.split(), f[1:])); o['mine'].append(f[12])
            elif f[0] == 'job': o['job'][int(f[1])] = dict(zip('step why done total need name'.split(), f[2:]))
            elif f[0] == 'way': o['way'].append(dict(zip('mod file no size name version text'.split(), f[1:])))
        return o
    def till(s, f, secs=20, what=''):
        t = time.time(); n = None
        while time.time() - t < secs:
            n = s.now()
            try:
                if n and n.get('run') == s.run and int(n['done']) >= s.no and f(n): return n
            except (KeyError, ValueError, IndexError): pass
            time.sleep(.05)
        s.bad.append('waited %d s for nothing: %s; now %s' % (secs, what, str(n)[:900])); return n or {}
    def ended(s, mod, secs=30): return s.till(lambda n: mod in n['job'] and n['job'][mod]['step'] in ('done', 'failed'), secs, 'the end of %d' % mod).get('job', {}).get(mod, {})
    def install(s, mod, *more, secs=30): s.ask('get %d' % mod if not more else 'get %d %d %d' % (mod, *more)); return s.ended(mod, secs)
    def files(s, sub='mods'):
        r = {}
        for d, _, n in os.walk(os.path.join(s.root, sub)):
            for f in n:
                p = os.path.relpath(os.path.join(d, f), s.root).replace('\\', '/')
                if not p.startswith('mods/_hand/'): r[p] = open(os.path.join(d, f), 'rb').read()
        return r
    def on(s):
        try: return [l for l in open(os.path.join(s.root, 'mods', 'mods.txt'), encoding='utf-8').read().split('\n') if l and l[0] != '#']
        except OSError: return []
    def log(s):
        p = os.path.join(s.root, 'runs', 'launcher.log'); return open(p, encoding='utf-8').read() if os.path.isfile(p) else ''
    def ok(s, yes, what):
        if not yes: s.bad.append(what)
    def end(s):
        if s.p: open(os.path.join(s.hand, 'stop'), 'w').close(); s.p.wait(20); s.p = None; os.remove(os.path.join(s.hand, 'stop'))
    def __enter__(s): return s
    def __exit__(s, t, e, tb):
        global good
        if t and t is not KeyboardInterrupt: s.bad.append('%s: %s (line %d)' % (t.__name__, e, tb.tb_next.tb_lineno if tb.tb_next else tb.tb_lineno))
        try: s.end()
        except subprocess.TimeoutExpired: s.p.kill(); s.bad.append('did not end')
        if Site.bad: s.bad.append('a request says more than it should: %s' % Site.bad[:3])
        if 'unhandled' in s.log() or 'NullReference' in s.log(): s.bad.append('an error of ours in the log')
        print(('OK    ' if not s.bad else 'FAILS ') + s.name + ''.join('\n        ' + b for b in s.bad), flush=True); good += not s.bad
        if s.bad: fails.append(s.name); print('\n'.join('        | ' + l[:300] for l in s.log().splitlines()[-25:]))
        return t is not KeyboardInterrupt

def deep(n, b): return pack({n: b})
MAP = {'My map/files/levels/suburbs.psarc': P, 'My map/files/mplevels/suburbs.psarc': P, 'My map/mod.json': b'{"name":"My map","description":"x"}', 'My map/README.txt': b'hello', 'My map/source.blend': b'x'}

# M1: the names in the nine archives GameBanana had on 2026-12-29 (shortened, every kind of file is in them). Seven bring their own program: here, in a folder with play.bat, none is to be had ("player"); in a player's Calypso test_programs.py tries them
REAL = {
    764765: ('yes', ['suburbsNightime-twisted-metal2012/files/' + x for x in ['globals/rt/textures/reflectionmaps/suburbs_r.rtt', 'globals/rt/textures/sky_suburbs.rtt', 'levels/suburbs.ltn', 'levels/suburbs.psarc', 'mplevels/suburbs.ltn', 'mplevels/suburbs.psarc']] + ['suburbsNightime-twisted-metal2012/mod.json']),
    764891: ('yes', ['suburbs 0.2/files/' + x for x in ['audio/levels/suburbs.bnk', 'chars/suburbs_ai.psarc', 'globals/rt/localization/french.loc', 'globals/rt/textures/sky_suburbs.rtt', 'levels/suburbs.ltn', 'levels/suburbs.psarc', 'levels/suburbsnam.rtt', 'mplevels/suburbs.psarc', 'pts/suburbs.fpt', 'pts/suburbs.pkp', 'pts/suburbs.pts', 'pts/suburbs.rpp', 'tea/suburbs.tvm3']] + ['suburbs 0.2/mod.json', 'suburbs 0.2/preview.png']),
    763403: ('player', ['balancing-tweaks-source/tweaks.c', 'engine/version.dll', 'mods/Balancing Tweaks/Configure.bat', 'mods/Balancing Tweaks/Configure.ps1', 'mods/Balancing Tweaks/README.txt', 'mods/Balancing Tweaks/balance.csv', 'mods/Balancing Tweaks/mod.json']),
    764790: ('player', ['engine/winmm.dll', 'mods/Tournament Mode/LICENSE.txt', 'mods/Tournament Mode/README.txt', 'mods/Tournament Mode/mod.json', 'mods/Tournament Mode/settings.txt', 'source/gen.py', 'source/winmm.def']),
    764943: ('player', ['Hammerhead/Check Hammerhead.cmd', 'Hammerhead/Play Hammerhead.cmd', 'Hammerhead/README.txt', 'Hammerhead/balance.csv', 'Hammerhead/kit/Hammerhead938.exe', 'Hammerhead/kit/assets.py']),
    764893: ('player', ['PSX Sweet Tooth/Install PSX Sweet Tooth.cmd', 'PSX Sweet Tooth/Play PSX Sweet Tooth.cmd', 'PSX Sweet Tooth/README.txt', 'PSX Sweet Tooth/licenses/ATRAC3-decoder-source.zip/at3_standalone/README.txt', 'PSX Sweet Tooth/play/SweetMods117.exe']),
    765126: ('player', ['TM3 Car Pack/Install TM3 Car Pack.cmd', 'TM3 Car Pack/Play TM3 Cars.cmd', 'TM3 Car Pack/kit/BeatWave.wav', 'TM3 Car Pack/kit/TM3Cars117.exe', 'TM3 Car Pack/licenses/ATRAC3-decoder-source.zip/at3_standalone/README.txt']),
    765073: ('player', ['TM4 Car Pack/Play TM4 Cars.cmd', 'TM4 Car Pack/kit/TM4Cars117.exe', 'TM4 Car Pack/kit/prepare.py', 'TM4 Car Pack/kit/vehicles.pack']),
    765867: ('player', ['Documentation/Quick Start.txt', 'Documentation/licenses/ATRAC3-decoder-source.zip/at3_standalone/atrac.cpp', 'Play SPE.exe']),
}
if LINUX: REAL = {n: ('windows' if w == 'player' else w, l) for n, (w, l) in REAL.items()}      # (programs for Windows, not tried there)
def test_nine_real_lists(c):
    Site.mods = {i: Mod(i, 'Mod %d' % i, [File(i + 1000000, 'x.zip', b'x', names=n)]) for i, (_, n) in REAL.items()}; c.start().ask('list newest')
    n = c.till(lambda n: len(n['gb']) == 9 and all(r['can'] != '0' for r in n['gb'].values()))
    for i, (want, _) in REAL.items(): r = n['gb'][i]; c.ok((r['can'] == '1' and want == 'yes') or r['why'] == want, '%d: %s %s, not %s' % (i, r['can'], r['why'], want))
    c.ok({n['order'][0], n['order'][1]} == {764765, 764891}, 'the two that can be used do not come first'); c.ok(n['gb'][764765]['files'] == '6' and n['gb'][764891]['files'] == '13', 'wrong number of files')

KINDS = {
    'mods in mods/': (['mods/A/files/levels/suburbs.psarc'], 'yes', 1), 'behind USRDIR': (['BCUS/USRDIR/levels/suburbs.psarc', 'BCUS/USRDIR/EBOOT.BIN'], 'yes', 1), 'loose folders': (['cars/axel/axl_prot.rtt', 'readme.txt'], 'yes', 1), 'folders of the game with nothing it has': (['cars/other/thing.rtt'], 'unknown', 0),
    'one file with one place': (['axel.psarc'], 'yes', 1), 'one file with two places': (['suburbs.psarc'], 'place', 0), 'textures anywhere': (['Pack v2/hud/0123456789ABCDEF_256x256.png', 'Pack v2/x/0123456789ABCDE0_256x256.dds'], 'yes', 2), 'textures inside files': (['M/files/globals/rt/textures/sky_suburbs.rtt'], 'yes', 1),
    'a pkg': (['x.pkg'], 'ps3', 0), 'a patch': (['patch.yml'], 'ps3', 0), 'a save': (['BCUS98106SAVE/PARAM.SFO', 'BCUS98106SAVE/X.DAT'], 'ps3', 0), 'an archive in it': (['a.zip/files/levels/suburbs.psarc'], 'unknown', 0), 'pictures only': (['a.jpg'], 'unknown', 0), 'nothing': ([], 'damaged', 0),
    'the console\u2019s modules': (['M/files/prx/x.sprx'], 'start', 0), 'a save folder': (['M/files/savedata/icon.png'], 'unknown', 0), 'a script for Linux': (['M/files/levels/suburbs.psarc', 'run.sh'], 'start', 0), 'capitals': (['M/FILES/Levels/Suburbs.PSARC', 'M/TEXTURES/0123456789abcdef_2x2.DDS'], 'yes', 2),
    'up and out': (['M/files/../../x.psarc', 'M/files/levels/suburbs.psarc'], 'evil', 0), 'a drive': (['C:/x.rtt', 'M/files/levels/suburbs.psarc'], 'evil', 0), 'from the top': (['/etc/x', 'M/files/levels/suburbs.psarc'], 'evil', 0), 'backward strokes': (['M\\files\\levels\\suburbs.psarc'], 'yes', 1), 'backward and out': (['M\\files\\..\\..\\x.rtt'], 'evil', 0),
    'a name of Windows\u2019 own': (['M/files/levels/CON.psarc'], 'evil', 0), 'a dot at the end': (['M/files/cars/axel./axl_prot.rtt'], 'evil', 0), 'two in capitals': (['M/files/levels/a.psarc', 'M/files/levels/A.psarc'], 'evil', 0), 'signs the game cannot open': (['M/files/levels/s\u00fcburbs.psarc'], 'evil', 0), 'a readme with such signs': (['M/files/levels/suburbs.psarc', 'M/L\u00e9eme.txt'], 'yes', 1),
    'a very long name': (['M/files/levels/' + 'a' * 200 + '.psarc'], 'evil', 0), 'too many files': (['M/files/levels/%d.psarc' % i for i in range(20001)], 'big', 0), 'too many names': (['x/%d' % i for i in range(100001)], 'big', 0),
}
def test_kinds(c):
    Site.mods = {i: Mod(i, k, [File(i + 1000, 'x.zip', b'x', names=n)], date=1798000000 + i) for i, (k, (n, _, _)) in enumerate(KINDS.items(), 1)}; c.start().ask('list newest'); c.till(lambda n: len(n['gb']) >= 15); c.ask('more'); c.till(lambda n: len(n['gb']) >= 30); c.ask('more')
    n = c.till(lambda n: len(n['gb']) == len(KINDS) and all(r['can'] != '0' for r in n['gb'].values()), 60)
    for i, (k, (_, want, count)) in enumerate(KINDS.items(), 1):
        r = n['gb'][i]; c.ok(r['can'] == '1' and want == 'yes' or r['why'] == want, '%s: %s %s, not %s' % (k, r['can'], r['why'], want)); c.ok(want != 'yes' or int(r['files']) + int(r['textures']) == count, '%s: %s files, %s textures' % (k, r['files'], r['textures']))

def test_install_and_all_after_it(c):
    a, b = pack(MAP), pack({'files/levels/suburbs.psarc': P[::-1]}); Site.mods = {7: Mod(7, "Suburbs: <b>'Port'</b> \u202e(TM Black)", [File(70, 'a.zip', a, version='0.2')], picture=b'\xff\xd8\xff' + bytes(100), author='Ji'), 8: Mod(8, 'Other', [File(80, 'b.zip', b)])}
    c.start().ask('list newest'); n = c.till(lambda n: all(r['can'] == '1' for r in n['gb'].values()) and n['gb'][7]['pic'] == '1'); c.ok(os.path.isfile(os.path.join(c.hand, 'pic_7')), 'no picture'); c.ok(n['gb'][7]['name'] == "Suburbs: <b>'Port'</b> (TM Black)", 'its name is ' + n['gb'][7]['name'])
    j = c.install(7); c.ok(j.get('step') == 'done', 'not installed: %s' % j); f = c.files(); home = 'mods/gb7 Suburbs b Port b TM Black/'
    c.ok(set(f) == {home + x for x in ('files/levels/suburbs.psarc', 'files/mplevels/suburbs.psarc', 'mod.json', 'README.txt', 'preview.jpg', 'gamebanana.json')} | {'mods/mods.txt'}, 'other files than expected: %s' % sorted(f)); c.ok(f.get(home + 'files/levels/suburbs.psarc') == P, 'its map is different')
    o = json.loads(f[home + 'gamebanana.json']); import hashlib; c.ok(o['mod'] == 7 and o['file'] == 70 and o['sha256'] == hashlib.sha256(a).hexdigest() and o['page'] == 'https://gamebanana.com/mods/7', 'gamebanana.json: %s' % o)
    n = c.till(lambda n: n['gb'][7]['have'] == '2' and 'Other' in n['gb'][8]['name'] and n['gb'][8]['same']); c.ok(n['gb'][8]['same'].startswith('Suburbs'), 'says nothing of the same files')
    c.ok(c.install(8).get('step') == 'done', 'the second'); c.ok([x[:3] for x in c.on()] == ['gb8', 'gb7'], 'the last does not win: %s' % c.on())
    c.ask('top 7'); c.till(lambda n: n['mine'][0].startswith('gb7')); c.ok([x[:3] for x in c.on()] == ['gb7', 'gb8'], 'not on top')
    c.ask('set 7 0'); c.till(lambda n: n['gb'][7]['have'] == '1'); c.ok([x[:3] for x in c.on()] == ['gb8'], 'not off'); c.ask('set 7 1'); c.till(lambda n: n['gb'][7]['have'] == '2')
    c.ask('alloff'); n = c.till(lambda n: n['back'] == '2'); c.ok(c.on() == [], 'not all off'); c.ask('backon'); c.till(lambda n: n['back'] == '0' and n['gb'][7]['have'] == '2'); c.ok([x[:3] for x in c.on()] == ['gb7', 'gb8'], 'not on again as they were: %s' % c.on())
    c.ask('off 7'); c.till(lambda n: n['gb'][7]['have'] == '0'); c.ok(not any('gb7' in x for x in c.files()), 'something of it stays'); c.ok([x[:3] for x in c.on()] == ['gb8'], 'still in mods.txt')
    os.makedirs(os.path.join(c.root, 'mods', 'His own', 'files', 'cars')); open(os.path.join(c.root, 'mods', 'His own', 'files', 'cars', 'x.rtt'), 'w').close(); c.ask('alloff'); n = c.till(lambda n: 'His own' in n['my']); c.ask('off ' + n['my']['His own']['n']); time.sleep(.6); c.ok('mods/His own/files/cars/x.rtt' in c.files(), 'took away a folder of his own')

def refuse(c, body, why, **k):
    """one bad archive behind a good list of names: the archive itself is what counts"""
    c.mod = getattr(c, 'mod', 20) + 1; Site.mods[c.mod] = Mod(c.mod, 'Bad %d' % c.mod, [File(c.mod * 100, 'x.zip', body, names=['M/files/levels/suburbs.psarc'], **k)]); before = set(c.files()); j = c.install(c.mod, secs=60)
    c.ok(j.get('step') == 'failed' and j.get('why') == why, '%s: %s %s, not %s' % (k.get('text') or why, j.get('step'), j.get('why'), why)); time.sleep(.2); c.ok(set(c.files()) == before, 'something stays of %s: %s' % (why, sorted(set(c.files()) - before))); return j
def test_bad_archives(c):
    c.start(); good_ = {'M/files/levels/suburbs.psarc': P}; link = zipfile.ZipInfo('M/files/levels/l.psarc'); link.create_system = 3; link.external_attr = 0o120777 << 16
    outside = os.path.join(TOP, 'out.rtt')
    refuse(c, pack({**good_, 'M/files/../../../../out.rtt': b'x'}), 'evil', text='up and out'); refuse(c, pack({**good_, '../out.rtt': b'x'}), 'evil', text='out'); refuse(c, pack({**good_, outside.replace('\\', '/'): b'x'}), 'evil', text='a drive'); refuse(c, pack({**good_, '/out.rtt': b'x'}), 'evil', text='from the top')
    refuse(c, pack({**good_, link: b'../../../../x'}), 'evil', text='a link'); refuse(c, pack({**good_, 'M/files/levels/con.psarc': b'x'}), 'evil', text='con'); refuse(c, pack({**good_, 'M/files/levels/Suburbs.psarc': b'x'}), 'evil', text='two spellings')
    refuse(c, pack({**good_, 'M/x.exe': b'x'}), 'evil', text='a program that the list did not name'); refuse(c, pack({'M/files/levels/suburbs.psarc': b'MZ' + P}), 'program', text='MZ named psarc'); refuse(c, pack({'M/files/levels/suburbs.psarc': b'\x7fELF' + P}), 'program', text='ELF'); refuse(c, pack({'M/files/levels/suburbs.psarc': b'#!/bin/sh\n'}), 'program', text='#!')
    b = pack(good_); refuse(c, b[:len(b) // 2], 'damaged', text='cut in half'); refuse(c, b'', 'big', text='empty', size=0) if False else None; refuse(c, bytes(5000), 'damaged', text='no zip')
    i = b.find(P[:40]) if P[:40] in b else 60; refuse(c, b[:i + 30] + bytes([b[i + 30] ^ 0x55]) + b[i + 31:], 'damaged', text='one bit of a file is wrong')
    refuse(c, pack({'M/files/levels/%d.psarc' % n: b'x' for n in range(20001)}), 'big', text='20001 files'); refuse(c, pack({'a.zip': b, 'x.txt': b'x'}), 'unknown', text='only an archive in it')
    # 1 MB that becomes 1 GB, once as it says and once as it lies
    m = io.BytesIO()
    with zipfile.ZipFile(m, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        i = zipfile.ZipInfo('M/files/levels/suburbs.psarc'); i.compress_type = zipfile.ZIP_DEFLATED
        with z.open(i, 'w', force_zip64=True) as f: [f.write(bytes(1 << 20)) for _ in range(1000)]
    refuse(c, m.getvalue(), 'big', text='1 MB that becomes 1 GB')
    d = zlib.compressobj(9, zlib.DEFLATED, -15); raw = d.compress(bytes(300 << 20)) + d.flush(); n = b'M/files/levels/suburbs.psarc'; crc = zlib.crc32(bytes(1000))
    lie = struct.pack('<IHHHHHIIIHH', 0x04034b50, 20, 0, 8, 0, 0, crc, len(raw), 1000, len(n), 0) + n + raw; cd = struct.pack('<IHHHHHHIIIHHHHHII', 0x02014b50, 20, 20, 0, 8, 0, 0, crc, len(raw), 1000, len(n), 0, 0, 0, 0, 0, 0) + n
    lie += cd + struct.pack('<IHHHHIIH', 0x06054b50, 0, 0, 1, 1, len(cd), len(lie), 0); Site.mods[90] = Mod(90, 'Liar', [File(9000, 'x.zip', lie, names=['M/files/levels/suburbs.psarc'])]); j = c.install(90); left = sum(len(v) for v in c.files().values()); c.ok(left < 100000, 'more came out than it says: %d' % left)
    c.ok(not os.path.exists(outside), 'a file outside'); c.ok(not os.path.exists(os.path.join(c.root, 'mods', '_load')), '_load stays')
def test_a_locked_archive(c):      # bit 0 of the flags: with a password
    b = bytearray(pack({'M/files/levels/suburbs.psarc': P})); b[6] |= 1; i = bytes(b).rfind(b'PK\x01\x02'); b[i + 8] |= 1; c.start(); refuse(c, bytes(b), 'locked')

def test_wrong_downloads(c):
    b = pack(MAP); c.start(); refuse(c, b, 'damaged', md5='0' * 32, text='another checksum'); refuse(c, b + b'x', 'damaged', size=len(b), text='longer than it says'); refuse(c, b, 'checking', st='pending', text='not looked at by the scanner'); refuse(c, b, 'scan', av='infected', text='the scanner found something'); refuse(c, b, 'scan', result='file_warnings', text='it warns')
    refuse(c, b, 'big', size=3 << 30, text='3 GB'); refuse(c, b, 'empty', old=True, text='only old files')
    Site.mods[49] = Mod(49, 'Short', [File(490, 'x.zip', b[:-7], size=len(b), names=['M/files/levels/suburbs.psarc'])]); c.ok(c.install(49).get('why') == 'noanswer' and 'mods/_load/490.part' in c.files(), 'shorter than it says: what is loaded does not wait for the next try')
    Site.mods[50] = Mod(50, 'Gone', [File(500, 'x.zip', b)]); c.ask('list newest'); c.till(lambda n: 50 in n['gb'] and n['gb'][50]['can'] == '1'); del Site.mods[50]; c.ok(c.install(50).get('why') == 'gone', 'it is gone, and it does not say so'); c.ok(not c.files(), 'left: %s' % sorted(c.files()))
def test_line_breaks_off_and_goes_on(c):
    b = pack({**MAP, 'My map/files/levels/big.psarc': os.urandom(3 << 20)}); Site.mods = {7: Mod(7, 'A', [File(70, 'a.zip', b, mode='cutonce')])}; c.start(); c.ok(c.install(7).get('step') == 'done', 'not through'); c.ok(sum('/mods/70/' in p for _, p in Site.seen) == 2, 'not twice')
def test_led_elsewhere(c):
    b = pack(MAP); c.start(); hop = Site.at + 'dl/%d'
    for to in ('http://gamebanana.com/x', 'https://example.com/x', 'https://gamebanana.com.example.com/x', 'https://user@gamebanana.com/x', 'https://gamebanana.com:8443/x', 'http://127.0.0.2:%s' % Site.at.split(':')[2], 'http://localhost:1/x', 'file:///C:/Windows/win.ini', 'ftp://gamebanana.com/x'):
        c.mod = getattr(c, 'mod', 20) + 1; Site.mods[c.mod] = Mod(c.mod, 'Led %d' % c.mod, [File(c.mod * 100, 'x.zip', b, to=to)]); j = c.install(c.mod); c.ok(j.get('why') == 'noanswer', '%s: %s' % (to, j)); 
    c.ok(c.log().count('refused to go to') == 9, 'refused %d times' % c.log().count('refused to go to')); Site.mods = {60: Mod(60, 'Round', [File(6000, 'x.zip', b, to=hop % 6000)])}; c.ok(c.install(60).get('why') == 'noanswer', 'goes round and round'); c.ok('led on too often' in c.log(), 'does not say so'); c.ok(not any(f.endswith('.psarc') for f in c.files()), 'a file is here')
def test_ratings(c):
    b = pack(MAP); say = {1: ('show', None, True), 2: ('warn', None, False), 3: ('hide', None, False), 4: ('', None, False), 5: ('show', {'nu': 'Nudity'}, False), 6: ('show', {'pn': 'Partial Nudity'}, False), 7: ('show', {'cp': 'Crude or Profane', 'bg': 'Blood and Gore', 'iv': 'Intense Violence'}, True), 8: ('show', {'ps': 'Flashing Lights & Patterns'}, True), 9: ('show', {'zz': 'Something New'}, False), 10: ('show', {'sa': 'Skimpy Attire', 'bg': 'Blood and Gore'}, False)}
    Site.mods = {i: Mod(i, 'Mod %d' % i, [File(i + 100, 'x.zip', b)], visible=v, ratings=r) for i, (v, r, _) in say.items()}; Site.mods[11] = Mod(11, 'Mod 11', [File(111, 'x.zip', b)], withheld=True); Site.mods[12] = Mod(12, 'Mod 12', [File(112, 'x.zip', b)], game=5); want = {i for i, x in say.items() if x[2]}
    seen = set(); c.start().ask('list newest'); t = time.time()
    while time.time() - t < 4: seen |= set((c.now() or {'gb': {}})['gb']); time.sleep(.05)
    n = c.till(lambda n: set(n['gb']) == want, 5, 'only those that may be shown'); c.ok(not seen & {2, 3, 4, 5, 6, 9, 10}, 'one of them was there for a moment: %s' % seen); c.ok(n['gb'][8]['flash'] == '1' and n['gb'][7]['flash'] == '0', 'flashing'); c.ask('find Mod'); c.till(lambda n: set(n['gb']) == want)
    for i in (2, 5, 9, 11, 12): c.ok(c.install(i).get('why') == 'gone', '%d can be installed' % i)
def test_search_and_order(c):
    b = pack(MAP); Site.mods = {i: Mod(i, ['Night map', 'Day map', 'Car & Truck 100%'][i % 3] + ' %d' % i, [File(i + 100, 'x.zip', b)], likes=i * 7 % 40) for i in range(1, 38)}; c.start().ask('list newest'); n = c.till(lambda n: len(n['order']) == 15 and n['view'].split()[2] == '1'); c.ok(n['order'][0] == 37, 'not the newest first')
    c.ask('more'); c.till(lambda n: len(n['order']) == 30); c.ask('more'); c.till(lambda n: len(n['order']) == 37 and n['view'].endswith(' 0')); c.ask('list liked'); n = c.till(lambda n: n['view'].startswith('liked') and len(n['order']) == 15 and all(r['can'] == '1' for r in n['gb'].values())); l = [int(n['gb'][i]['likes']) for i in n['order']]; c.ok(l == sorted(l, reverse=True), 'not by likes: %s' % l)
    c.ask('find Car & Truck 100%'); n = c.till(lambda n: n['view'].startswith('find') and len(n['order']) == 12); c.ok(n['words'] == 'Car & Truck 100%', n['words']); c.ask('find nothing like this'); c.till(lambda n: n['view'] == 'find 0 0' and not n['order'])
def test_which_one(c):
    b = pack({'Hard/balance.csv': b'A,1\n', 'Easy/balance.csv': b'A,2\n'}); a = pack({'files/cars/axel.psarc': P}); Site.mods = {7: Mod(7, 'Two', [File(70, 'two.zip', b), File(69, 'one.zip', a, text='the car'), File(68, 'old.zip', a, old=True)])}; c.start().ask('list newest'); n = c.till(lambda n: len(n['way']) == 3)
    c.ok([(w['file'], w['no'], w['name']) for w in n['way']] == [('70', '0', 'Easy'), ('70', '1', 'Hard'), ('69', '0', 'one.zip')], str(n['way'])); c.ok(c.install(7, 70, 1).get('step') == 'done', 'no'); c.ok(c.files().get('mods/gb7 Two/balance.csv') == b'A,1\n', 'the wrong one')
    Site.mods[7].files.insert(0, File(75, 'two_new.zip', pack({'Hard/balance.csv': b'A,3\n', 'Easy/balance.csv': b'A,4\n'}))); c.ask('mine'); c.till(lambda n: any(m['up'] == '1' for m in n['my'].values())); c.ask('set 7 0', 'up 7'); c.till(lambda n: all(m['up'] == '0' for m in n['my'].values()) and n['job'].get(7, {}).get('step') == 'done'); c.ok(c.files().get('mods/gb7 Two/balance.csv') == b'A,3\n', 'not the newer one of the same'); c.ok(c.on() == [], 'an update turned it on')
def test_stop_and_queue(c):
    big = os.urandom(6 << 20); f = lambda i: File(i * 10, 'x.zip', pack({'files/cars/axel.psarc': big}), mode='slow'); Site.mods = {i: Mod(i, 'M%d' % i, [f(i)]) for i in (1, 2, 3)}; c.start().ask('get 1', 'get 2', 'get 3'); c.till(lambda n: n['job'][1]['step'] == 'load' and int(n['job'][1]['done']) > 200000 and n['job'][3]['step'] == 'wait')
    c.ask('stop 1', 'stop 3'); c.till(lambda n: 1 not in n['job'], 5, 'stop'); c.ok(c.ended(2, 60).get('step') == 'done', 'the second'); n = c.till(lambda n: 3 not in n['job']); c.ok({x.split('/')[1] for x in c.files()} == {'mods.txt', 'gb2 M2'}, 'left: %s' % sorted(c.files()))
def test_stop_and_get_again(c):
    """after a stop the same one and another can be had at once: stopped at the start, in the middle, while the line is dead, at the end, twice; no half file stays"""
    big = os.urandom(6 << 20); f = lambda i, **k: File(i * 10, 'x.zip', pack({'files/cars/axel.psarc': big}), **k); Site.mods = {i: Mod(i, 'M%d' % i, [f(i, mode='slow')]) for i in (1, 2)}; Site.mods[3] = Mod(3, 'M3', [f(3, mode='stall')]); Site.mods[4] = Mod(4, 'M4', [f(4)]); c.start(); load = os.path.join(c.root, 'mods', '_load')
    at = lambda n, i: n['job'].get(i, {}).get('step') in ('load', 'again') and int(n['job'][i]['done']) > 0
    def clean(what): t = time.time(); [time.sleep(.05) for _ in iter(lambda: os.path.exists(load) and time.time() - t < 5, False)]; c.ok(not os.path.exists(load), what + ': a half file stays: %s' % sorted(c.files()))
    c.ask('get 1', 'stop 1'); c.till(lambda n: 1 not in n['job'], 2, 'gone at once'); clean('at the very start')
    c.ask('get 1'); c.till(lambda n: at(n, 1)); c.ask('stop 1', 'stop 1'); c.till(lambda n: 1 not in n['job'], 2, 'gone'); clean('in the middle, two presses')
    c.ask('get 1'); c.till(lambda n: at(n, 1)); c.ask('stop 1', 'get 1'); c.till(lambda n: at(n, 1), 5, 'the same one in the same moment'); c.ask('stop 1', 'get 2'); c.till(lambda n: 1 not in n['job'] and at(n, 2), 5, 'another in the same moment'); c.ask('stop 2'); clean('one after the other')
    c.ask('get 3'); c.till(lambda n: at(n, 3)); time.sleep(4); c.ask('stop 3', 'get 4'); c.ok(c.ended(4, 10).get('step') == 'done', 'after a dead line'); clean('a dead line')
    Site.mods[1].files[0].mode = Site.mods[2].files[0].mode = ''
    for i in range(12):      # the end of a load, a little later each time
        c.ask('off 1'); c.ask('get 1'); time.sleep(.02 * i); c.ask('stop 1'); c.till(lambda n: n['job'].get(1, {}).get('step', 'done') == 'done', 3, 'stopped, or there'); clean('end %d' % i)
    c.ask('off 1', 'get 1', 'get 2'); c.ok(c.ended(1).get('step') == 'done' and c.ended(2).get('step') == 'done', 'at last'); c.ok({x.split('/')[1] for x in c.files()} == {'mods.txt', 'gb1 M1', 'gb2 M2', 'gb4 M4'}, 'left: %s' % sorted(c.files()))
def test_line_breaks_often(c):
    """a line that breaks six times but brings something every time is not given up"""
    b = pack({'files/cars/axel.psarc': os.urandom(9 << 20)}, zipfile.ZIP_STORED); f = File(70, 'a.zip', b); Site.mods = {7: Mod(7, 'A', [f])}; was = Site.file
    def file(s, f):
        r = s.headers.get('Range'); at = int(r[6:].split('-')[0]) if r else 0; s.send_response(206 if r else 200); r and s.send_header('Content-Range', 'bytes %d-%d/%d' % (at, len(b) - 1, len(b))); s.send_header('Content-Length', str(len(b) - at)); s.end_headers(); s.wfile.write(b[at:at + 1400000]); s.close_connection = True
    Site.file = file
    try: c.start(); c.ok(c.install(7, secs=40).get('step') == 'done', 'given up')
    finally: Site.file = was
def test_in_pieces(c):
    """a large one comes in four pieces over four lines; GameBanana gives none, gives only one line, breaks one, or he stops it: it is whole all the same"""
    d = os.urandom(20 << 20); b = pack({'files/cars/axel.psarc': d}, zipfile.ZIP_STORED); c.start(); part = lambda: [x for x in c.files() if '_load' in x]
    for i, (mode, fmode, lines) in enumerate([('', '', 4), ('norange', '', 1), ('onlyone', 'slow', 4), ('nomiddle', '', 4), ('', 'cutpiece', 5), ('', 'slow', 4)]):
        Site.mode, Site.seen = mode, []; Site.mods = {7: Mod(7, 'A', [File(70 + i, 'a.zip', b, mode=fmode)])}; j = c.install(7); c.ok(j.get('step') == 'done', '%s%s: %s' % (mode, fmode, j)); c.ok(c.files().get('mods/gb7 A/files/cars/axel.psarc') == d, mode + fmode + ': not the same'); c.ok(not part(), 'left: %s' % part())
        got, dl = (sum(p.startswith(w) for _, p in Site.seen) for w in ('/mods/', '/dl/')); c.ok(got >= lines and (mode or fmode == 'cutpiece' or got == lines and dl == 1), '%s%s: %d lines, asked %d times' % (mode, fmode, got, dl)); c.ask('off 7'); c.till(lambda n: not n['my'])
    Site.mods = {8: Mod(8, 'B', [File(80, 'b.zip', b, mode='slow')])}; c.ask('get 8'); n = c.till(lambda n: int(n['job'][8]['done']) > 9 << 20); c.ask('stop 8', 'get 8'); c.ok(c.ended(8).get('step') == 'done', 'after a stop'); c.ok(c.files().get('mods/gb8 B/files/cars/axel.psarc') == d, 'after a stop: not the same'); c.ask('off 8')
    f = File(90, 'c.zip', b, mode='slow'); Site.mods = {9: Mod(9, 'C', [f])}; c.ask('get 9'); c.till(lambda n: int(n['job'][9]['done']) > 9 << 20); c.p.kill(); c.p.wait(); f.mode = ''; Site.seen = []; c.run = '%016x' % 6; c.no = 0; c.asked = []; c.start(); c.ok(len(part()) == 4, 'cut off: %s' % part()); c.ok(c.install(9).get('step') == 'done' and c.files().get('mods/gb9 C/files/cars/axel.psarc') == d, 'goes on after it was cut off'); c.ok('4 lines' in c.log() and 'MB/s' in c.log(), 'the log does not say how fast')
def test_no_answer(c):
    b = pack(MAP); Site.mods = {7: Mod(7, 'A', [File(70, 'a.zip', b)])}; Site.mode = 'down'; c.start().ask('list newest'); n = c.till(lambda n: n['say'] == 'noanswer' and n['view'].split()[1] == '0'); c.ok(not n['gb'], 'a list from nowhere')
    for m in ('html', 'other'): Site.mode = m; c.ask('list newest'); c.till(lambda n: n['say'] == 'noanswer' and n['view'].split()[1] == '0')
    Site.mode = 'late'; t = time.time(); c.ask('list liked'); c.till(lambda n: n['view'].startswith('liked') and n['say'] == 'noanswer', 8, 'late'); c.ok(time.time() - t < 6, 'waits too long'); Site.mode = ''; c.ask('list newest'); c.till(lambda n: 7 in n['gb'] and n['gb'][7]['can'] == '1' and n['say'] == 'ok')
    Site.mode = 'down'; j = c.install(7); c.ok(j.get('why') == 'noanswer', str(j)); Site.mode = ''; c.ok(c.install(7).get('step') == 'done', 'and then not at all')
def test_no_room(c):
    c.env['CALYPSO_GB_FREE'] = '2147483000'; Site.mods = {7: Mod(7, 'A', [File(70, 'a.zip', pack(MAP))])}; j = c.start().install(7); c.ok(j.get('why') == 'room' and int(j['need']) > 2147483000, str(j)); c.ok(not any('.psarc' in x for x in c.files()), 'something is there')
def test_killed_in_between(c):
    Site.mods = {7: Mod(7, 'A', [File(70, 'a.zip', pack({'files/cars/axel.psarc': os.urandom(9 << 20)}), mode='slow')]), 8: Mod(8, 'B', [File(80, 'a.zip', pack(MAP))])}; c.start().ask('get 7'); c.till(lambda n: int(n['job'][7]['done']) > 300000); c.p.kill(); c.p.wait(); c.ok(not any(x.startswith('mods/gb') for x in c.files()), 'half a mod')
    os.makedirs(os.path.join(c.root, 'mods', '_load', 'mod', 'files')); c.run = '%016x' % 5; c.no = 0; c.asked = []; c.start(); c.ok(c.install(8).get('step') == 'done', 'the next one'); c.ok(not os.path.exists(os.path.join(c.root, 'mods', '_load')), '_load stays'); c.ok(set(c.till(lambda n: len(n['my']) == 1)['my']) == {'gb8 B'}, 'more than one')
def test_his_own_zips(c):
    m = os.path.join(c.root, 'mods'); Z = {'map.zip': MAP, 'tool.zip': {'engine/winmm.dll': b'MZ', 'mods/T/balance.csv': b'A,1'}, 'two.zip': {'A/balance.csv': b'A,1', 'B/balance.csv': b'A,1'}, 'out.zip': {'../x.rtt': b'x', 'files/levels/x.rtt': b'x'}, 'odd.zip': {'a.jpg': b'x'}, 'flat.zip': {'cars/axel/axl_prot.rtt': b'x'}}
    for n, f in Z.items(): open(os.path.join(m, n), 'wb').write(pack(f))
    open(os.path.join(m, 'cut.zip'), 'wb').write(pack(MAP)[:300]); time.sleep(2.2); r = subprocess.run([EXE, '--mods'], env=c.environ(), capture_output=True, **QUIET); said = r.stderr.decode('utf-8', 'replace'); f = set(c.files())
    c.ok({x.split('/')[1] for x in f if x.count('/') > 1} == {'map', 'flat', '_zips'}, sorted({x.split('/')[1] for x in f if x.count('/') > 1})); c.ok('mods/flat/files/cars/axel/axl_prot.rtt' in f, 'flat'); [c.ok(w in said, 'does not say: ' + w + '\n' + said) for w in ('tool.zip has a program in it. Get it in Mods', 'two.zip has 2 mods in it', 'out.zip cannot be used: a file in it has a name', 'odd.zip has nothing in it', 'cut.zip cannot be read.')]
def png(w, h, data=None):
    k = lambda t, b: struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b)); return b'\x89PNG\r\n\x1a\n' + k(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + k(b'IDAT', zlib.compress(data if data is not None else b''.join(b'\x04' + os.urandom(w * 4) for _ in range(h)))) + k(b'IEND', b'')
def test_broken_pictures(c):
    """200 PNGs that are cut, changed or lie about their size, and 5 that are right: these are made into textures, the others only cost a line in the log"""
    r = random.Random(12); f = {}; name = lambda i: 'M/textures/%016X_16x16.png' % i
    for i in range(200):
        b = bytearray(png(16, 16)); k = i % 5
        if k == 0: b = b[:r.randrange(1, len(b))]
        elif k == 1:
            for _ in range(r.randrange(1, 9)): b[r.randrange(8, len(b))] = r.randrange(256)
        elif k == 2: b[r.randrange(16, 33)] ^= 1 << r.randrange(8)
        elif k == 3: b = bytearray(png(*r.choice([(8192, 8192), (60000, 60000), (1, 0), (0x7FFFFFFF, 2), (4096, 3)]), data=b'\0' * 100))
        else: b = bytearray(os.urandom(r.randrange(1, 4000)))
        if b[:2] in (b'MZ', b'#!'): b[0] = 1
        f[name(i)] = bytes(b)
    for i in range(200, 205): f[name(i)] = png(16, 16)
    Site.mods = {7: Mod(7, 'Pictures', [File(70, 'x.zip', pack(f))], picture=os.urandom(3000))}; j = c.start().install(7, secs=60); c.ok(j.get('step') == 'done', str(j)); made = [x for x in c.files() if x.endswith('.dds')]; c.ok(sum(1 for x in made if int(x.split('/')[-1][:16], 16) >= 200) == 5, 'the right ones are not made: %d' % len(made))
    c.ok('OutOfMemory' not in c.log(), 'took all the memory'); c.ask('list newest'); n = c.till(lambda n: 7 in n['gb'] and n['gb'][7]['can'] == '1'); c.ok(n['gb'][7]['pic'] == '0', 'took a picture that is none')
def test_pace(c):
    c.env['CALYPSO_GB_PACE'] = '1000'; b = pack(MAP); Site.mods = {i: Mod(i, 'M%d' % i, [File(i + 10, 'x.zip', b)], picture=b'\xff\xd8\xff' + bytes(9)) for i in range(1, 5)}; c.start().ask('list newest'); c.till(lambda n: len(n['gb']) == 4 and all(r['can'] == '1' for r in n['gb'].values()), 30); t = [x for x, p in Site.seen if not p.startswith('/img')]; c.ok(len(t) == 9, '%d requests' % len(t)); c.ok(min(b - a for a, b in zip(t, t[1:])) > .93, 'too quick')
    n = len(Site.seen); c.ask('list liked'); c.till(lambda n: n['view'].startswith('liked') and len(n['gb']) == 4 and all(r['can'] == '1' for r in n['gb'].values())); c.ok(len(Site.seen) - n == 1, 'asks again for what it knows: %d' % (len(Site.seen) - n)); c.ok(not any(w in p.lower() for _, p in Site.seen for w in ('user', 'version=', 'id=')), 'too much in an address')
def test_strange_orders(c):
    c.start(); c.ask('list newest'); c.till(lambda n: True); n0 = set(c.files()); c.ask('off 999', 'set 5 1', 'get ../../x', 'open -1', 'page 0', 'wat 1', 'find ' + 'x' * 60, 'stop', 'up 0', 'top 4'); n = c.till(lambda n: True); c.ok(set(c.files()) == n0 | {x for x in c.files() if 'mods.txt' in x}, 'made files: %s' % c.files())
    p = os.path.join(c.hand, 'do.txt')
    for t in (b'', b'\xff\xfe\x00', b'calypso 2\nrun 1\non 1\n', b'calypso 1\nrun zz\non 1\n1 get 1\n', b'calypso 1\nrun 0123456789abcdef\non 1\n99999999999 get 1\n', b'x' * 20000): open(p, 'wb').write(t); time.sleep(.35); c.ok(c.p.poll() is None, 'dead of %r' % t[:30])
    c.ask('list newest'); c.till(lambda n: True)
def test_again(c): c.start(); c.ask('list newest'); c.till(lambda n: True); c.ask('again'); c.till(lambda n: True); c.end(); c.ok('hand ends, again True' in c.log(), 'forgot it')

if __name__ == '__main__':
    os.makedirs(TOP, exist_ok=True); h = G.serve()
    for n, f in list(globals().items()):
        if n.startswith('test_') and (not ONLY or any(o in n for o in ONLY)):
            d = os.path.join(TOP, n[5:]); shutil.rmtree(d, ignore_errors=True)
            with Here(n[5:]) as c: f(c)
            if n[5:] not in fails: shutil.rmtree(d, ignore_errors=True)
    print('%d fine, %d not: %s' % (good, len(fails), ', '.join(fails))); sys.exit(1 if fails else 0)
