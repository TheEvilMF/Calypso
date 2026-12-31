# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The game's code on a player's PC is damaged: what the launcher says after such a game (Services/StartTrouble.cs), how it is built again (PlayerSetup.Rebuild: what goes, what must stay, when nothing may be touched),
and the page with the button (ui/trouble.js, ui/install.js). A made-up Calypso with a stand-in for the setup; no window, no game, nothing leaves this PC.
  python -I -X utf8 launcher/tests/test_badcode.py <folder of a -p:UpdateTest=1 build> <an empty folder> <engine/kit/python of a player's Calypso, only read>"""
import html, json, os, re, shutil, subprocess, sys
PUB, TOP, PY = [os.path.abspath(a) for a in sys.argv[1:4]]; H = os.path.dirname(os.path.abspath(__file__)); UI = os.path.join(H, '..', 'ui'); ID = '0123456789abcdef'; K1, K2 = 'a' * 32, '0f' * 16; bad = []
def check(what, ok, more=''):
    print('%s  %s' % ('ok   ' if ok else 'WRONG', what) + ('' if ok else '  ' + str(more)), flush=True); ok or bad.append(what)
STUB = """import json, os, sys
home = os.getcwd(); p = lambda *a: os.path.join(home, *a); U = p('setup', 'units')
seen = {'args': sys.argv[1:], 'dat': os.path.exists(p('game', 'code', '%s.dat')), 'parts': sorted(os.path.relpath(os.path.join(d, f), U) for d, _, n in os.walk(U) for f in n)}
open(p('seen.json'), 'w').write(json.dumps(seen)); print('build 50 100 Building it for this PC. Part 1 of 2', flush=True)
if os.path.exists(p('stub_stops')): print('stop 1 THE SETUP STOPPED|One part.', flush=True); sys.exit(1)
open(p('game', 'code', '%s.dat'), 'wb').write(b'new code'); open(p('setup.json'), 'w').write(json.dumps({'id': '%s', 'datBytes': '8'})); print('ready', flush=True)
""" % (ID, ID, ID)
SAFE = {'saves/save.bin': b's', 'Calypso.json': b'{}', 'designs/mine.png': b'p', 'evilhd/pack/x.dds': b'd', 'setup/units/%s/his.txt' % K1: b'h', 'setup/units/other/libz-u.rlib': b'z', 'setup/units/%s.txt' % K1: b't', 'game/disc/PS3_GAME/USRDIR/a.psarc': b'abc',
        'game/disc/PS3_GAME/USRDIR/empty.txt': b'', 'game/program/EBOOT.ELF': b'e', 'setup/disc.done': b'PS3_GAME/USRDIR/a.psarc\t3\nPS3_GAME/USRDIR/empty.txt\t0\n'}
CODE = {'game/code/%s.dat' % ID: b'bad code', 'setup/units/%s/libppu_rt-u.rlib' % K1: b'1', 'setup/units/%s/job_1_spu_recomp.obj' % K2: b'2', 'setup/units/again': b'1'}
def calypso(name, err='', extra={}, without=()):
    root = os.path.join(TOP, name); link = os.path.join(root, 'engine', 'kit', 'python')
    if os.path.isdir(link): os.rmdir(link)                                # (a link: only the link goes)
    shutil.rmtree(root, True)
    for n, b in {**SAFE, **CODE, 'engine/release.json': json.dumps({'id': ID, 'files': {}}).encode(), 'engine/maker.exe': b'x', 'engine/kit/src/tools/player/setup_player.py': STUB.encode(), 'setup/state.json': json.dumps({'disc': 'X:\\gone\\disc.iso'}).encode(),
                 'setup.json': json.dumps({'id': ID, 'datBytes': '8', 'done': 'x'}).encode(), 'logs/err.txt': err.encode(), 'logs/out.txt': b'', **extra}.items():
        if n in without: continue
        f = os.path.join(root, *n.split('/')); os.makedirs(os.path.dirname(f), exist_ok=True); open(f, 'wb').write(b)
    subprocess.run(['cmd', '/c', 'mklink', '/J', link, PY], capture_output=True); return root
def ask(root, ends='', again=False, env={}):
    e = {**os.environ, 'CALYPSO_ROOT': root, 'CALYPSO_UPDATE_HEADLESS': 'code', 'CALYPSO_TEST_ENDS': ends, 'CALYPSO_TEST_REBUILD': '1' if again else '', **env}
    r = subprocess.run([os.path.join(PUB, 'Calypso.exe')], env=e, capture_output=True, timeout=60, creationflags=0x08000000); log = open(next(f for f in (os.path.join(root, *n) for n in (('logs', 'launcher.log'), ('runs', 'launcher.log'), ('runs', 'play', 'launcher.log'))) if os.path.isfile(f)), encoding='utf-8-sig').read()
    return r.returncode, {m[1]: m[2].strip() for m in re.finditer(r'test: (0x\w+|rebuild|after) (.*)', log)}, log
there = lambda root, names: [n for n in names if not os.path.isfile(os.path.join(root, *n.split('/')))]
whole = lambda root, names: [n for n, b in names.items() if not os.path.isfile(os.path.join(root, *n.split('/'))) or open(os.path.join(root, *n.split('/')), 'rb').read() != b]

# ---- what it says
SAID = "[gamefile] x.dat: is damaged (checksum)\n[start] THE GAME'S CODE IS MISSING OR DAMAGED: Open Calypso: it puts this right. If it does not,\ndelete the folder \"game\\code\" and open Calypso again.\n"
UPS = "[calypso] x\n[present] window \n[rsx] backend init OK\n[start]  900 ms: the game's picture\n"
_, a, _ = ask(calypso('said', SAID), '0x00000007'); damaged = json.loads(a['0x00000007']); check('damaged file, exit 7: the button', damaged['deed'] == 'code' and not damaged['can'] and not damaged['mods'] and 'build it again' in damaged['text'], damaged)
_, a, _ = ask(calypso('crash', UPS), '0xC000001D,0xC0000005,0xC0000374,0x00000003,0x00000007'); crash = json.loads(a['0xC000001D']); check('illegal instruction: the button, and the sentence about memory', crash['deed'] == 'code' and 'most likely' in crash['text'] and 'memory' in crash['text'], crash)
check('no other crash has it', all(json.loads(a[c])['deed'] != 'code' for c in a if c != '0xC000001D') and len(a) == 5, a)
_, a, _ = ask(calypso('starts', '[calypso] x\n'), '0xC000001D'); check('the same while it starts', json.loads(a['0xC000001D'])['deed'] == 'code', a)
_, a, _ = ask(calypso('other', "[start] THE GAME'S CODE IS FOR ANOTHER CALYPSO: Open Calypso.\n"), '0x00000007'); check('another sentence of the game stays as it was', json.loads(a['0x00000007'])['deed'] == '', a)
_, a, _ = ask(calypso('ours', SAID, {'play.bat': b'', 'runs/play/err.txt': SAID.encode()}), '0x00000007,0xC000001D'); check('our own folder: no button', all(json.loads(x)['deed'] == '' for x in a.values()), a)

# ---- building it again
root = calypso('again'); rc, a, log = ask(root, again=True); seen = json.load(open(os.path.join(root, 'seen.json'))); after = json.loads(a['after'])
check('it runs and ends ready', rc == 0 and a['rebuild'].startswith('runs') and after['done'] and not after['code'], (rc, a, log[-900:]))
check('the file and its parts are gone before the setup begins, nothing else', not seen['dat'] and seen['parts'] == sorted([K1 + '\\his.txt', K1 + '.txt', 'other\\libz-u.rlib']), seen)
check('the setup reads the copy of the disc', seen['args'] == ['run', os.path.join(root, 'game', 'disc')], seen); check('everything of his stays', not whole(root, SAFE), whole(root, SAFE))
root = calypso('stops', extra={'stub_stops': b''}); rc, a, _ = ask(root, again=True); after = json.loads(a['after']); check('stopped on the way: Calypso knows what it was about', not after['done'] and after['code'] and after['stop']['head'] == 'THE SETUP STOPPED', after)
root = calypso('nostate', without=('setup/state.json',)); rc, a, _ = ask(root, again=True); check('nobody knows where his disc was: the copy is enough', rc == 0 and json.loads(a['after'])['done'], a)

# ---- when nothing may be touched
def refused(name, words, env={}, hold=None, **k):
    root = calypso(name, **k); f = open(os.path.join(root, *hold.split('/')), 'rb') if hold else None; before = {**{n: b for n, b in {**SAFE, **CODE}.items() if n not in k.get('without', ())}, 'setup.json': open(os.path.join(root, 'setup.json'), 'rb').read()}
    rc, a, _ = ask(root, again=True, env=env); f and f.close(); check('%s: refused, nothing changed' % name, rc == 1 and words in a['rebuild'] and not whole(root, before) and not os.path.exists(os.path.join(root, 'seen.json')), (rc, a, whole(root, before)))
refused('a file of the disc is gone', 'copy are missing', without=('game/disc/PS3_GAME/USRDIR/a.psarc',)); refused('the whole disc is gone', 'copy are missing', without=('game/disc/PS3_GAME/USRDIR/a.psarc', 'game/disc/PS3_GAME/USRDIR/empty.txt'))
refused('no list of the disc', 'copy are missing', without=('setup/disc.done',)); refused('the drive is full', '2 GB', env={'CALYPSO_FREE_MB': '500'}); refused('the code is held', 'Another program holds', hold='game/code/%s.dat' % ID)
refused('a part is held', 'Another program holds', hold='setup/units/%s/job_1_spu_recomp.obj' % K2); refused('no maker', 'Parts of Calypso', without=('engine/maker.exe',))

# ---- the page, in Edge without a window
def page(name, js, picture=None):
    d = os.path.join(TOP, 'page_' + name); shutil.rmtree(d, True); shutil.copytree(UI, d); x = open(os.path.join(d, 'index.html'), encoding='utf-8').read(); x = re.sub(r'<meta http-equiv="Content-Security-Policy"[^>]*>', '', x).replace('</head>', '<script src="t.js" defer></script></head>'); open(os.path.join(d, 'index.html'), 'w', encoding='utf-8').write(x)
    open(os.path.join(d, 't.js'), 'w', encoding='utf-8').write("""{ const D = %s, C = %s, asked = []; let refuse = '', setup = { player: true, running: false, done: true, lanes: {}, left: -1, disc: 'D:\\\\disc.iso', here: true };
const real = Fake.answer; Fake.answer = function (cmd, a) { asked.push(cmd); if (cmd === 'install.rebuild') { if (refuse) throw new Error(refuse); setup = { ...setup, running: true, done: false, code: true, lanes: { build: { done: 1, total: 4, text: 'Reading' } } }; return setup; } if (cmd === 'setup.status') return setup;
  const r = real.call(Fake, cmd, a); if (cmd === 'state') { r.setup = setup; r.game.built = setup.done; } return r; };
const tick = ms => new Promise(g => setTimeout(g, ms)), until = async f => { for (let i = 0; i < 150; i++) { let r; try { r = f(); } catch (e) { r = null; } if (r) return r; await tick(40); } throw new Error('never: ' + f); };
const words = () => [...document.querySelectorAll('#s-' + S.route + ' [data-i]')].map(b => b.dataset.i), button = i => document.querySelector('#s-' + S.route + ' [data-i="' + i + '"]'), text = () => document.querySelector('#s-' + S.route).textContent;
(async () => { let r; try { await until(() => S.state && S.state.setup && S.state.setup.player && document.querySelector('#s-trouble') && document.querySelector('#s-install')); r = await (async () => { %s })(); } catch (e) { r = 'WRONG ' + e.message; } if (!%s) document.body.innerHTML = '<pre id="answer">' + JSON.stringify(r).replace(/&/g, '&amp;').replace(/</g, '&lt;') + '</pre>'; })(); }""" % (json.dumps(damaged), json.dumps(crash), js, json.dumps(bool(picture))))
    edge = next(p for p in (r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe', r'C:\Program Files\Microsoft\Edge\Application\msedge.exe') if os.path.isfile(p))
    t = subprocess.run([edge, '--headless', '--disable-gpu', '--no-first-run', '--allow-file-access-from-files', '--virtual-time-budget=9000', '--window-size=1600,1000', '--user-data-dir=' + os.path.join(TOP, 'edge'), *(['--screenshot=' + picture] if picture else ['--dump-dom']), 'file:///' + os.path.join(d, 'index.html').replace('\\', '/')], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, timeout=60).stdout.decode('utf-8', 'replace')
    m = re.search(r'<pre id="answer">(.*?)</pre>', t, re.S); return json.loads(html.unescape(m[1])) if m else t[-300:]
SHOW = 'gameExited(7, 5, %s); await until(() => S.route === "trouble" && button("code")); '
r = page('press', SHOW % 'D' + 'const w = words(); button("code").click(); await until(() => S.route === "install" && document.querySelector("#s-install .lanes")); return [w, asked.filter(c => c === "install.rebuild").length, Trouble.is, needsSetup()];'); check('page: the button is first, the setup page follows', r == [['code', 'again', 'report', 'logs'], 1, None, True], r)
r = page('crash', SHOW % 'C' + 'return words();'); check('page: after the crash', r == ['code', 'careful', 'again', 'report', 'logs'], r)
r = page('refused', SHOW % 'C' + 'refuse = "The drive."; button("code").click(); await until(() => Ask.open); return [S.route, words()[0], document.querySelector("#askText").textContent, needsSetup()];'); check('page: refused, it says why and stays', r == ['trouble', 'code', 'The drive.', False], r)
r = page('stopped', 'setup = { ...setup, done: false, code: true, again: true }; await refreshState(); go("setup"); await until(() => S.route === "install" && button("again")); return [text(), words()];'); check('page: stopped on the way', 'Build it again' in r[0] and r[1] == ['again'], r)
page('picture_damaged', SHOW % 'D', os.path.join(TOP, 'damaged.png')); page('picture_crash', SHOW % 'C', os.path.join(TOP, 'crash.png'))
for n in os.listdir(TOP):
    if os.path.isdir(os.path.join(TOP, n, 'engine', 'kit', 'python')): os.rmdir(os.path.join(TOP, n, 'engine', 'kit', 'python'))
print('%d wrong' % len(bad)); sys.exit(bool(bad))
