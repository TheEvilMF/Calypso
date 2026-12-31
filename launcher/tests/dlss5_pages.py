# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The switch DLSS 5 on the page Evil HD, under DLSS: every state of it, what goes into the folder wrapper, what the settings file becomes, and what the game would be started with (--dry-run). No window on the screen, nothing is started.
The player's file is a stand-in made here: a few letters under its name. The real one is never used.
  python -I -X utf8 dlss5_pages.py <folder of a -p:UpdateTest=1 build> <an empty folder> [folder for the pictures]"""
import hashlib, json, os, shutil, subprocess, sys
PUB, TOP = [os.path.abspath(a) for a in sys.argv[1:3]]; PICS = os.path.abspath(sys.argv[3]) if len(sys.argv) > 3 else os.path.join(TOP, 'pics'); EXE = os.path.join(PUB, 'Calypso.exe'); bad = 0; os.makedirs(PICS, exist_ok=True)
SUM = lambda t: hashlib.sha256(t.encode()).hexdigest()
INI = '[INPUT]\nKeyOverlay=122,0,0,1\n'
def put(root, *at):
    d = os.path.join(root, *at); os.makedirs(d, exist_ok=True); open(os.path.join(d, 'nvngx_dlssnr.dll'), 'w').write('a stand-in, not the real file')
OURS = {'ReShade64.dll': 'ours, new', 'renodx-dlss5.addon64': 'the add-on, new', 'ReShade.ini': INI}
def root_of(name, settings, file=None, parts=True, laid=None, gone=None, short=(), bent=()):
    # gone: what a virus scanner took out of engine\\wrapper (or shortened: short); engine\\release.json names all three all the same, as in a player's folder
    root = os.path.join(TOP, name); shutil.rmtree(root, True); b = os.path.join(root, 'twistedmetal', 'build-rust'); os.makedirs(b); os.makedirs(os.path.join(root, 'cache', 'upscaler')); open(os.path.join(root, 'play.bat'), 'w').close(); open(os.path.join(b, 'twistedmetal.exe'), 'w').close(); open(os.path.join(b, 'nvngx_dlss.dll'), 'w').close()
    if parts:
        e = os.path.join(root, 'engine', 'wrapper'); os.makedirs(e)
        for n, t in OURS.items():
            if n not in (gone or ()): open(os.path.join(e, n), 'w', newline='').write(t[:3] if n in short else t.upper() if n in bent else t)
        if gone is not None: json.dump({'version': '1.1.8', 'files': {'engine/wrapper/' + n: [len(t), SUM(t)] for n, t in OURS.items()}}, open(os.path.join(root, 'engine', 'release.json'), 'w'))
    if file is not None: put(root, *file)
    if laid:
        d = os.path.join(root, 'wrapper'); os.makedirs(d, exist_ok=True)
        for n, t in laid.items(): open(os.path.join(d, n), 'w', newline='').write(t)
    if settings is not None: json.dump({'version': 1, 'firstStart': False, **settings}, open(os.path.join(root, 'Calypso.json'), 'w'))
    return root
def told(name, good, more=''):
    global bad; print('%-7s %s%s' % ('ok' if good else 'WRONG', name, '' if good else '   ' + str(more)), flush=True); bad += not good
def page(name, js, settings, card='NVIDIA GeForce RTX 4070 SUPER', pic=True, after=None, **more):
    root = root_of(name, settings, **more); shot = os.path.join(root, 'shot')
    script = '''(async () => { const tick = ms => new Promise(g => setTimeout(g, ms)); const until = async f => { for (let i = 0; i < 200; i++) { try { const r = f(); if (r) return r; } catch { } await tick(40); } throw new Error("never: " + f); };
      const go = async r => { location.hash = "#" + r; await until(() => S.route === r); await tick(250); }; const row = l => [...document.querySelectorAll("#setPanel .row")].find(e => { const x = e.querySelector(".l"); return x && x.textContent.trim().startsWith(l); });
      const card = n => { S.state.pc = { ...(S.state.pc || {}), card: { name: n } }; render(); }; const side = () => document.querySelector("#sideBody").textContent, all = () => document.querySelector("#setPanel").textContent; const pick = i => { S.sel[S.route] = i; S.zone = "rows"; document.body.classList.add("kb"); render(); };
      try { await until(() => S.state && S.settings); await tick(300); const was = Bridge.call; card(%s); const r = await (async () => { %s })(); window.__shotResult = r === true ? "ok" : "WRONG: " + r; } catch (e) { window.__shotResult = "WRONG: " + e.message; } })()''' % (json.dumps(card), js)
    r = subprocess.run([EXE, '--shot', shot], env={**os.environ, 'CALYPSO_ROOT': root, 'CALYPSO_NO_PLAY': '1', 'CALYPSO_SHOT_ROUTES': 'evilhd', 'CALYPSO_SHOT_DELAY': '4000', 'CALYPSO_SHOT_SIZE': '1600x1000', 'CALYPSO_SHOT_JS': script}, capture_output=True, text=True, creationflags=0x08000000, timeout=120)
    try: said = open(os.path.join(shot, 'shot-result.txt'), encoding='utf-8').read()
    except OSError: said = 'NO PICTURE: %s %s' % (r.returncode, r.stderr[-300:])
    if pic and os.path.exists(os.path.join(shot, 'evilhd.png')): shutil.copy(os.path.join(shot, 'evilhd.png'), os.path.join(PICS, 'launcher_%s.png' % name))
    try: now = json.load(open(os.path.join(root, 'Calypso.json'), encoding='utf-8'))
    except OSError: now = {}
    told(name, said == 'ok' and all(now.get(k) == v for k, v in (after or {}).items()), (said, {k: now.get(k) for k in after or {}}))
    return root
HERE = 'await go("evilhd"); const rows = () => [...document.querySelectorAll("#setPanel .row")]; const at = rows().indexOf(row("DLSS 5")); if (at < 0 || !rows()[at - 1].textContent.startsWith("DLSS")) return "DLSS 5 does not stand under DLSS"; const key = k => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true })); '
is_ = lambda root, n: open(os.path.join(root, 'wrapper', n), newline='').read() if os.path.exists(os.path.join(root, 'wrapper', n)) else None
W = ('wrapper',)
r = page('d5_missing', HERE + 'pick(at); if (S.settings.dlss5 !== false) return "not off"; key("ArrowRight"); await tick(900); if (S.settings.dlss5) return "it went on"; pick(at); return all().includes("nvngx_dlssnr.dll is missing. Put it into Calypso\u2019s folder wrapper.") && row("DLSS 5 file").textContent.includes("missing") && side().includes("changed file");', {}, after={'dlss5': None})
told('... and nothing was made', not os.path.exists(os.path.join(r, 'wrapper')))
r = page('d5_found', HERE + 'pick(at); return row("DLSS 5 file").textContent.includes("found") && !all().includes("nvngx_dlssnr.dll is missing") && /Off/.test(row("DLSS 5").textContent);', {}, file=W)
r = page('d5_on', HERE + 'pick(at); key("ArrowRight"); await until(() => S.settings.dlss5 && S.settings.dlss); await tick(900); pick(at); return /On/.test(row("DLSS 5").textContent) && /On/.test(row("DLSS").textContent) && !all().includes("nvngx_dlssnr.dll is missing");', {}, file=W, after={'dlss': True, 'dlss5': True})
told('... our parts are in wrapper now, his file is as it was', is_(r, 'ReShade64.dll') == 'ours, new' and is_(r, 'renodx-dlss5.addon64') == 'the add-on, new' and is_(r, 'ReShade.ini') == INI and is_(r, 'nvngx_dlssnr.dll') == 'a stand-in, not the real file', os.listdir(os.path.join(r, 'wrapper')))
page('d5_dlss_off', HERE + 'pick(rows().indexOf(row("DLSS"))); key("ArrowRight"); await until(() => !S.settings.dlss); await until(() => !S.settings.dlss5); await tick(500); return true;', {'dlss': True, 'dlss5': True}, file=W, pic=False, after={'dlss': False, 'dlss5': False})
page('d5_wrong_folder', HERE + 'pick(rows().indexOf(row("DLSS 5 file"))); return row("DLSS 5 file").textContent.includes("in the wrong folder") && all().includes("is in the wrong folder (Calypso\u2019s folder engine). Move it into the folder wrapper.");', {}, file=('engine',))
page('d5_main_folder', HERE + 'return all().includes("(Calypso\u2019s main folder)");', {}, file=(), pic=False)
page('d5_on_file_gone', HERE + 'pick(at); if (!all().includes("Until then the game starts without it.")) return "no sentence"; key("ArrowRight"); await until(() => !S.settings.dlss5); return true;', {'dlss': True, 'dlss5': True}, pic=False, after={'dlss': True, 'dlss5': False})
page('d5_amd', HERE + 'key("x"); pick(at); return row("DLSS 5").textContent.includes("not on this PC");', {}, card='AMD Radeon RX 7800 XT', file=W)
page('d5_never_there', 'await go("evilhd"); return !!row("DLSS") && !row("DLSS 5") && [...document.querySelectorAll("[data-ships=dlss5]")].every(e => e.hidden);', {}, parts=False)
page('d5_credits', 'await go("credits"); const l = [...document.querySelectorAll("[data-ships=dlss5]")]; const ok = l.length === 2 && l.every(e => !e.hidden); await go("evilhd"); return ok;', {}, pic=False)
ON = HERE + 'pick(at); key("ArrowRight"); await until(() => S.settings.dlss5); await tick(900); return true;'
old = 'ours, old\n'; his = '[INPUT]\nKeyOverlay=36,0,0,0\n'
r = page('d5_update', ON, {}, file=W, pic=False, laid={'ReShade64.dll': 'ours, old', 'renodx-dlss5.addon64': 'an add-on he put there himself', 'ReShade.ini': his, 'calypso.txt': 'x\r\n' + SUM('ours, old') + ' ReShade64.dll\r\n'})
told('... after an update: ours is the new one, his settings and his own add-on stay', is_(r, 'ReShade64.dll') == 'ours, new' and is_(r, 'renodx-dlss5.addon64') == 'an add-on he put there himself' and is_(r, 'ReShade.ini') == his and is_(r, 'nvngx_dlssnr.dll') == 'a stand-in, not the real file')
r = page('d5_other_reshade', HERE + 'pick(at); return all().includes("The ReShade64.dll in the folder wrapper is not Calypso\u2019s.");', {}, file=W, laid={'ReShade64.dll': 'another one'})
told('... and it stays', is_(r, 'ReShade64.dll') == 'another one')
def env_of(name, settings, *args, **more):
    root = root_of('dry_' + name, settings, **more); r = subprocess.run([EXE, '--dry-run', '--env', *args], env={**os.environ, 'CALYPSO_ROOT': root}, capture_output=True, text=True, creationflags=0x08000000, timeout=60); return dict(l.split('=', 1) for l in r.stdout.split('\n') if '=' in l)
e = env_of('off', {}, file=W); told('start: off gives nothing', 'TM_DLSS5' not in e and 'LD_DLSS' not in e, e)
e = env_of('on', {'dlss': True, 'dlss5': True}, file=W); told('start: on', e.get('TM_DLSS5') == '1' and e.get('LD_DLSS') == '1', e)
e = env_of('alone', {'dlss': False, 'dlss5': True}, file=W); told('start: not without DLSS', 'TM_DLSS5' not in e and 'LD_DLSS' not in e, e)
e = env_of('careful', {'dlss': True, 'dlss5': True}, '--careful', file=W); told('start: the careful way without it', 'TM_DLSS5' not in e, e)
# a virus scanner took parts of ours: Calypso starts, the switch rests and says why, the game starts without DLSS 5
R, A = 'ReShade64.dll', 'renodx-dlss5.addon64'; GONE = HERE + 'pick(at); const t = %s; if (!all().includes(t)) return "no sentence"; key("ArrowRight"); await tick(900); if (S.settings.dlss5) return "it went on"; pick(at); return true;'
one = lambda n: json.dumps(n + ' is gone or damaged. A virus scanner may have taken it away. Start Calypso-Setup.exe once more')
page('d5_gone_reshade', GONE % one(R), {}, file=W, gone=[R]); page('d5_gone_addon', GONE % one(A), {}, file=W, gone=[A]); page('d5_gone_all', GONE % json.dumps('3 files of DLSS 5 are gone or damaged.'), {}, file=W, gone=list(OURS), pic=False)
page('d5_gone_short', GONE % one(A), {}, file=W, gone=[], short=(A,), pic=False); page('d5_gone_none', HERE + 'return !all().includes("gone or damaged");', {}, file=W, gone=[], pic=False)
page('d5_gone_while_on', HERE + 'pick(at); if (!all().includes("gone or damaged") || !all().includes("Until then the game starts without it.")) return "no sentence"; return true;', {'dlss': True, 'dlss5': True}, file=W, gone=[R, A], after={'dlss': True, 'dlss5': True})
page('d5_gone_but_laid', HERE + 'pick(at); return !all().includes("gone or damaged") && !all().includes("is not Calypso");', {'dlss': True, 'dlss5': True}, file=W, gone=list(OURS), pic=False, laid=OURS)
page('d5_gone_old_laid', HERE + 'pick(at); return all().includes("ReShade64.dll is gone or damaged");', {}, file=W, gone=[R], pic=False, laid={R: 'ours, old', 'calypso.txt': 'x\r\n' + SUM('ours, old') + ' ' + R + '\r\n'})
r = page('d5_damaged', ON, {}, file=W, pic=False, gone=[], bent=(R,), laid={**OURS, 'calypso.txt': 'x\r\n' + SUM(OURS[R]) + ' ' + R + '\r\n'}); told('... the good one in wrapper is not exchanged for it', is_(r, R) == OURS[R], is_(r, R))
both = {'dlss': True, 'dlss5': True}
e = env_of('gone_addon', both, file=W, gone=[A]); told('start: without the add-on not at all', 'TM_DLSS5' not in e and e.get('LD_DLSS') == '1', e)
e = env_of('gone_reshade', both, file=W, gone=[R]); told('start: without ReShade64.dll it is asked for, the game says what is missing', e.get('TM_DLSS5') == '1', e)
e = env_of('gone_laid', both, file=W, gone=list(OURS), laid=OURS); told('start: gone from engine, still in wrapper: on', e.get('TM_DLSS5') == '1', e)
# a player's folder (engine\\release.json, no play.bat): the look before the first page (FirstLook.cs)
def first(name, lost=(), short=()):
    root = os.path.join(TOP, 'first_' + name); shutil.rmtree(root, True); files = {'engine/wrapper/' + n: t for n, t in OURS.items()} | {'engine/TwistedMetal.exe': 'the game', 'engine/calypso_at3.dll': 'a part it needs'}
    for n, t in files.items():
        p = os.path.join(root, *n.split('/')); os.makedirs(os.path.dirname(p), exist_ok=True)
        if n not in lost: open(p, 'w', newline='').write(t[:3] if n in short else t)
    json.dump({'version': '1.1.8', 'id': '7afb424d31b9260d', 'files': {n: [len(t), SUM(t)] for n, t in files.items()}}, open(os.path.join(root, 'engine', 'release.json'), 'w'))
    r = subprocess.run([EXE, '--shot', os.path.join(root, 'shot')], env={**os.environ, 'CALYPSO_ROOT': root, 'CALYPSO_NO_PLAY': '1', 'CALYPSO_SHOT_ROUTES': 'home', 'CALYPSO_UPDATE_SERVER': 'http://127.0.0.1:9/', 'CALYPSO_SHOT_SIZE': '1600x1000'}, capture_output=True, text=True, creationflags=0x08000000, timeout=120); return r.returncode, r.stderr.strip()[:200], root
FIVE = ['engine/wrapper/' + n for n in OURS]
c, s, _ = first('whole'); told('first look: all there, it opens', c == 0, (c, s))
for n in FIVE: c, s, _ = first('no_' + n.split('/')[-1], [n]); told('first look: without %s it opens' % n, c == 0, (c, s))
c, s, r = first('no_five', FIVE); told('first look: without all three it opens', c == 0, (c, s)); c, s, _ = first('short_five', short=FIVE); told('first look: all three damaged, it opens', c == 0, (c, s))
c, s, _ = first('no_game', ['engine/TwistedMetal.exe']); told('first look: a part of the game gone: it still stops and says so', c == 4 and 'TwistedMetal.exe is gone or damaged' in s, (c, s))
c, s, _ = first('no_both', ['engine/calypso_at3.dll'] + FIVE); told('... and names that one, not the ones of DLSS 5', c == 4 and s.startswith('PARTS OF CALYPSO ARE MISSING. calypso_at3.dll is gone'), (c, s))
print('%d wrong' % bad); sys.exit(1 if bad else 0)
