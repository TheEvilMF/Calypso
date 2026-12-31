# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The switch DLSS: the pages Evil HD and Graphics in all its states, what the settings file becomes, and what the game would be started with (--dry-run). No window on the screen, nothing is started.
  python -I -X utf8 dlss_pages.py <folder of a -p:UpdateTest=1 build> <an empty folder> [folder for the pictures]"""
import json, os, shutil, subprocess, sys
PUB, TOP = [os.path.abspath(a) for a in sys.argv[1:3]]; PICS = os.path.abspath(sys.argv[3]) if len(sys.argv) > 3 else os.path.join(TOP, 'pics'); EXE = os.path.join(PUB, 'Calypso.exe'); bad = 0; os.makedirs(PICS, exist_ok=True)
def root_of(name, settings, dll=True, listed=False, status=None):
    root = os.path.join(TOP, name); shutil.rmtree(root, True); b = os.path.join(root, 'twistedmetal', 'build-rust'); os.makedirs(b); os.makedirs(os.path.join(root, 'cache', 'upscaler')); open(os.path.join(root, 'play.bat'), 'w').close(); open(os.path.join(b, 'twistedmetal.exe'), 'w').close()
    open(os.path.join(b, 'amd_fidelityfx_upscaler_dx12.dll'), 'w').close()      # (stand-ins: the launcher only looks whether they are there)
    if dll: open(os.path.join(b, 'nvngx_dlss.dll'), 'w').close()
    if listed: open(os.path.join(b, 'release.json'), 'w').write('{"files":{"engine/nvngx_dlss.dll":[1,"x"]}}')
    if status: open(os.path.join(root, 'cache', 'upscaler', 'status.txt'), 'w').write(status)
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
HERE = 'await go("evilhd"); const rows = [...document.querySelectorAll("#setPanel .row")]; const at = rows.indexOf(row("DLSS")); if (at !== rows.indexOf(row("Evil HD")) + 1) return "DLSS does not stand under Evil HD"; '
page('off', HERE + 'pick(at); if (S.settings.dlss !== false) return "not off"; return side().includes("may report to NVIDIA") && /Off/.test(row("DLSS").textContent) && !/not on this PC/.test(all());', {})
page('on', HERE + 'pick(at); row("DLSS").querySelector(".arr:last-of-type, [data-d=\\"1\\"]")?.click(); if (!S.settings.dlss) { dispatchEvent(new KeyboardEvent("keydown", { key: "ArrowRight", bubbles: true })); } await until(() => S.settings.dlss); await tick(900); return S.settings.evilHd === false && /On/.test(row("DLSS").textContent);', {'evilHd': False}, after={'dlss': True, 'evilHd': False})
page('graphics_on', 'await go("graphics"); const u = row("Upscaling"), a = row("Anti-aliasing"); pick([...document.querySelectorAll("#setPanel .row")].indexOf(u)); return u.classList.contains("dim") && a.classList.contains("dim") && u.textContent.includes("DLSS does this") && a.textContent.includes("DLSS does this") && side().includes("page Evil HD") && !row("DLSS");', {'dlss': True, 'scale': 3, 'evilHd': True})
page('graphics_off', 'await go("graphics"); const u = row("Upscaling"), a = row("Anti-aliasing"); return !u.classList.contains("dim") && !a.classList.contains("dim") && !row("DLSS") && !UPSCALERS.some(x => x[0] === "dlss");', {'scale': 3})
page('old_setting', HERE + 'pick(at); return S.settings.dlss === true && S.settings.upscaler === "off";', {'upscaler': 'dlss', 'upscaleQuality': 'quality'})
page('amd', HERE + 'pick(at); return row("DLSS").textContent.includes("not on this PC") && side().includes("DLSS needs an NVIDIA GeForce RTX card.");', {}, card='AMD Radeon RX 7800 XT')
page('amd_on', HERE + 'if (!all().includes("DLSS needs an NVIDIA GeForce RTX card.")) return "no sentence"; await go("graphics"); const free = !row("Anti-aliasing").classList.contains("dim"); await go("evilhd"); return free;', {'dlss': True}, card='AMD Radeon RX 7800 XT')
page('driver', HERE + 'return all().includes("DLSS needs a newer NVIDIA driver.");', {'dlss': True}, status='dlss=no Needs a newer NVIDIA driver.\n')
page('file_gone', HERE + 'pick(at); return side().includes("The DLSS file is missing.");', {}, dll=False, listed=True)
page('never_there', 'await go("evilhd"); return !row("DLSS") && [...document.querySelectorAll("[data-ships=dlss]")].every(e => e.hidden);', {}, dll=False)
def env_of(name, settings, *args, **more):
    root = root_of('dry_' + name, settings, **more); r = subprocess.run([EXE, '--dry-run', '--env', *args], env={**os.environ, 'CALYPSO_ROOT': root}, capture_output=True, text=True, creationflags=0x08000000, timeout=60); return dict(l.split('=', 1) for l in r.stdout.split('\n') if '=' in l)
e = env_of('off', {}); told('start: off gives nothing', 'LD_DLSS' not in e and 'LD_UPSCALER' not in e and e.get('LD_SCALE') == '2', e)
e = env_of('on', {'dlss': True, 'scale': 3}); told('start: on', e.get('LD_DLSS') == '1' and 'LD_UPSCALER' not in e and 'LD_EVIL_HD' not in e, e)
e = env_of('old', {'upscaler': 'dlss', 'upscaleQuality': 'quality'}); told('start: the old setting counts as on', e.get('LD_DLSS') == '1' and 'LD_UPSCALER' not in e, e)
e = env_of('both', {'dlss': True, 'upscaler': 'fsr', 'upscaleQuality': 'quality'}); told('start: on with FSR chosen, both are given', e.get('LD_DLSS') == '1' and e.get('LD_UPSCALER') == 'fsr' and e.get('LD_UPSCALE_QUALITY') == 'quality', e)
e = env_of('careful', {'dlss': True, 'upscaler': 'fsr'}, '--careful'); told('start: the careful way without it', 'LD_DLSS' not in e and 'LD_UPSCALER' not in e, e)
e = env_of('said_no', {'dlss': False, 'upscaler': 'dlss'}); told('start: switched off after the old setting', 'LD_DLSS' not in e and 'LD_UPSCALER' not in e, e)
print('%d wrong' % bad); sys.exit(1 if bad else 0)
