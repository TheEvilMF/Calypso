# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Pictures of the launcher's page MODS in all its states and its presses, with made-up mods (gb_fake.py). No window on the screen, nothing leaves this PC.
  python -I -X utf8 mods_pages.py <folder of a -p:UpdateTest=1 build> <an empty folder> <the player's game\\disc, only read> [names of states, commas] [1600x1000]"""
import os, shutil, subprocess, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import gb_fake as G; from gb_fake import Site
PUB, TOP, DISC = [os.path.abspath(a) for a in sys.argv[1:4]]; ONLY = sys.argv[4].split(',') if len(sys.argv) > 4 and sys.argv[4] else []; SIZE = sys.argv[5] if len(sys.argv) > 5 else '1600x1000'; bad = 0
# in the page: until(what) waits for it; the last words of each script are what must be true in the end
TOOLS = '''const until = async (f, ms = 9000) => { const t = performance.now(); for (;;) { let r; try { r = f(); } catch (e) { r = null; } if (r) return r; if (performance.now() - t > ms) throw new Error("never: " + f); await new Promise(g => setTimeout(g, 40)); } };
const has = (sel, text) => () => [...document.querySelectorAll(sel)].find(e => e.offsetParent !== null && e.textContent.includes(text)), row = name => has("#mList .row.mod", name), btn = name => has("#mSide .btn", name), box = name => has("#askBtns .btn", name), tick = ms => new Promise(g => setTimeout(g, ms));
const key = k => dispatchEvent(new KeyboardEvent("keydown", { key: k, keyCode: k.length === 1 ? k.toUpperCase().charCodeAt(0) : 0, bubbles: true, cancelable: true })); const put = async name => { (await until(row(name))).click(); (await until(btn("Install"))).click(); };
'''
def state(name, js, mode='', slow=0, big=1, before=None, env={}):
    global bad
    if ONLY and name not in ONLY: return
    root = os.path.join(TOP, name); shot = os.path.join(TOP, 'pics'); os.makedirs(shot, exist_ok=True)
    if os.path.isdir(os.path.join(root, 'game', 'disc')): os.rmdir(os.path.join(root, 'game', 'disc'))      # (a link: only the link goes)
    shutil.rmtree(root, True); os.makedirs(os.path.join(root, 'game')); os.makedirs(os.path.join(root, 'mods')); open(os.path.join(root, 'play.bat'), 'w').close(); subprocess.run(['cmd', '/c', 'mklink', '/J', os.path.join(root, 'game', 'disc'), DISC], capture_output=True)
    Site.mods, Site.mode, Site.slow, Site.seen, Site.bad = G.show(big), mode, slow, [], []
    if before: before(root)
    e = {**os.environ, 'CALYPSO_ROOT': root, 'CALYPSO_GB_SERVER': Site.at, 'CALYPSO_GB_PACE': '20', 'CALYPSO_GB_PATIENCE': '2500', 'CALYPSO_NO_PLAY': '1', 'CALYPSO_SHOT_ROUTES': 'mods', 'CALYPSO_SHOT_DELAY': '9000', 'CALYPSO_SHOT_SIZE': SIZE,
         'CALYPSO_SHOT_JS': '(async () => { %s try { location.hash = "#mods"; await until(() => S.route === "mods" && document.querySelector("#mList")); await tick(300); const r = await (async () => { %s })(); window.__shotResult = r ? "ok" : "WRONG: " + r; } catch (e) { window.__shotResult = "WRONG: " + e.message; } })()' % (TOOLS, js), **env}
    r = subprocess.run([os.path.join(PUB, 'Calypso.exe'), '--shot', os.path.join(root, 'shot')], env=e, capture_output=True, text=True, creationflags=0x08000000, timeout=120)
    try: said = open(os.path.join(root, 'shot', 'shot-result.txt'), encoding='utf-8').read(); shutil.copy(os.path.join(root, 'shot', 'mods.png'), os.path.join(shot, '%s_%s.png' % (name, SIZE)))
    except OSError: said = 'NO PICTURE: %s %s' % (r.returncode, r.stderr[-300:])
    print('%-14s %s%s' % (name, said, '  odd requests: %s' % Site.bad if Site.bad else ''), flush=True); bad += said != 'ok'
    os.rmdir(os.path.join(root, 'game', 'disc'))
server = G.serve(0)
state('list', 'await until(row("Neon Sky")); await until(row("Rust Belt")); await tick(900); return document.querySelectorAll("#mList .row.mod").length > 4;')
state('cannot', 'const r = [...await until(() => { const q = document.querySelectorAll("#mList .row.mod.no"); return q.length > 1 && q; })]; r[0].click(); await tick(600); return document.querySelector("#mSide .warn") && has("#mSide .btn", "Open its page")();')
state('keys', 'await until(row("Neon Sky")); for (let i = 0; i < 4; i++) { key("ArrowDown"); await tick(60); } await until(btn("Install")); key("Enter"); await until(row("On")); return document.querySelector("#mList .row.sel").textContent.includes("On");')
state('loading', 'await put("Night Over Sunsprings"); await until(has("#mList .jb", "Loading")); await tick(2500); return btn("Stop")();', big=30, slow=.1)
state('stopped', 'await put("Night Over Sunsprings"); await until(has("#mList .jb", "Loading")); (await until(btn("Stop"))).click(); await until(btn("Install")); return !has("#mList .jb", "")();', big=30, slow=.1)
state('installed', 'await put("Night Over Sunsprings"); await until(row("On")); return btn("Turn off")() && btn("Remove")();')
state('flashing', '(await until(row("Neon Sky"))).click(); (await until(btn("Install"))).click(); await until(box("Install")); return document.querySelector("#ask.on") && document.querySelector("#askBtns .focus").textContent === "Back";')
state('flashing_yes', '(await until(row("Neon Sky"))).click(); (await until(btn("Install"))).click(); (await until(box("Install"))).click(); await until(has("#mList .row.mod .on", "On")); return true;')
state('which', '(await until(row("Longer Fights"))).click(); (await until(btn("Install"))).click(); await until(box("Back")); return document.querySelectorAll("#askBtns .btn").length === 3;')
state('which_done', '(await until(row("Longer Fights"))).click(); (await until(btn("Install"))).click(); await until(box("Back")); document.querySelectorAll("#askBtns .btn")[1].click(); await until(has("#mList .row.mod .on", "On")); return true;')
state('found', 'const f = document.querySelector("#mFind"); f.value = "rust"; f.dispatchEvent(new KeyboardEvent("keydown", { key: "Enter" })); await until(() => document.querySelectorAll("#mList .row.mod").length === 1); return row("Rust Belt")();')
state('nothing', 'const f = document.querySelector("#mFind"); f.value = "zzzz"; f.dispatchEvent(new KeyboardEvent("keydown", { key: "Enter" })); await until(has("#mList .mid", "Nothing found")); return true;')
state('liked', 'await until(row("Neon Sky")); key("r"); await until(() => document.querySelector("#mList .row.mod").textContent.includes("Night Over Sunsprings")); return document.querySelector("#mTools .on").textContent === "Most liked";')
TWO = 'await put("Night Over Sunsprings"); await until(btn("Turn off")); await put("Rust Belt"); await until(btn("Turn off")); key("e"); await until(has("#mList .row.line", "All off")); '
state('mine', TWO + 'await tick(300); return document.querySelectorAll("#mList .row.mod").length === 2 && has("#mSide .warn", "Same files as")() && document.querySelector("#mCount").textContent === "2";')
state('first', TWO + '(await until(row("Night"))).click(); (await until(btn("Put first"))).click(); await until(() => document.querySelector("#mList .row.mod").textContent.includes("Night")); return true;')
state('remove', TWO + '(await until(row("Rust Belt"))).click(); (await until(btn("Remove"))).click(); await until(box("Remove")); return true;')
state('removed', TWO + '(await until(row("Rust Belt"))).click(); (await until(btn("Remove"))).click(); (await until(box("Remove"))).click(); await until(() => document.querySelectorAll("#mList .row.mod").length === 1); return true;')
state('all_off', TWO + '(await until(has("#mList .row.line", "All off"))).click(); await until(has("#mList .row.line", "Turn them on again")); return !document.querySelector("#mList .row.mod .on");')
state('back_on', TWO + '(await until(has("#mList .row.line", "All off"))).click(); (await until(has("#mList .row.line", "Turn them on again"))).click(); await until(() => document.querySelectorAll("#mList .row.mod .on").length === 2); return true;')
state('empty', 'await until(row("Neon Sky")); key("e"); await until(has("#mList .none", "No mods yet")); return true;')
def own(root):
    d = os.path.join(root, 'mods', 'His Own Paint', 'textures'); os.makedirs(d); open(os.path.join(root, 'mods', 'His Own Paint', 'mod.json'), 'w').write('{"name":"<b>His</b> Own & Paint","author":"\\"><img src=x onerror=alert(1)>","version":"1","description":"<script>window.bad=1</script>A folder of his own."}')
state('his_own', 'await until(row("Neon Sky")); key("e"); (await until(row("Own"))).click(); await tick(300); return !window.bad && !document.querySelector("#s-mods img, #s-mods script, #mList .l b b") && !btn("Remove")() && btn("Turn on")();', before=own)
state('no_answer', 'await until(has("#mList .mid", "does not answer"), 20000); return document.querySelector("#mList [data-again]");', mode='down')
state('ps_signs', 'await until(row("Neon Sky")); setDevice("pad", "ps"); document.body.classList.add("kb"); renderLegend(); return document.querySelector("#legend").textContent.includes("R2");')
state('xbox_signs', 'await until(row("Neon Sky")); setDevice("pad", "xbox"); document.body.classList.add("kb"); renderLegend(); return document.querySelector("#legend").textContent.includes("RT");')
SAY = 'const set = await until(() => S.state); set.game.built = set.game.eboot = true; let asked = 0; const was = Bridge.call; Bridge.call = (c, a) => c === "play" ? (asked++, Promise.resolve({ stopped: true })) : c === "state" ? Promise.resolve(S.state) : was(c, a); const say = d => window.chrome.webview.dispatchEvent(Object.assign(new Event("message"), { data: d })); '
state('trouble', 'await put("Rust Belt"); await until(btn("Turn off")); ' + SAY + 'say({ event: "gameExited", code: 5, pid: 77, trouble: { head: "Twisted Metal stopped at the start", text: "It ended before its first picture.", late: false, careful: false, can: true, deed: "", mods: true } }); await until(() => S.route === "trouble"); return has("#s-trouble .btn", "Start without mods")();')
state('trouble_off', 'await put("Rust Belt"); await until(btn("Turn off")); ' + SAY + 'say({ event: "gameExited", code: 5, pid: 77, trouble: { head: "Twisted Metal stopped at the start", text: "It ended before its first picture.", late: false, careful: false, can: true, deed: "", mods: true } }); (await until(has("#s-trouble .btn", "Start without mods"))).click(); await until(() => S.route === "home" && Mods.on() === 0); await until(() => asked === 1); return true;')
state('again', SAY + 'S.state.update = null; say({ event: "again" }); await until(() => asked === 1); return S.route === "home";')
def link(mod, file=0):      # as GameBanana's own button leaves it (ModLink.cs)
    def put(root): os.makedirs(os.path.join(root, 'mods', '_hand')); open(os.path.join(root, 'mods', '_hand', 'link.txt'), 'w').write('%s %s' % (mod, file))
    return put
state('link', 'await until(box("Install")); return document.querySelector("#askHead").textContent === "Install Rust Belt?" && document.querySelector("#askBtns .focus").textContent === "Back" && row("Rust Belt")().classList.contains("sel");', before=link(900102))
state('link_yes', '(await until(box("Install"))).click(); await until(btn("Turn off")); return row("On")().textContent.includes("Rust Belt");', before=link(900102))
state('link_not_ours', 'await until(has("#toast.on", "not there for this game")); return !document.querySelector("#ask.on");', before=link(12345))
state('link_program', 'await until(has("#toast.on", "Only in a Calypso that was installed")); return !document.querySelector("#ask.on");', before=link(900107))
state('link_odd', 'await until(row("Neon Sky")); await tick(1500); return !document.querySelector("#ask.on") && !document.querySelector("#toast.on");', before=link('900102 7', '; x'))
def line(arg):      # what the command line takes: the note, or nothing. (No window: the test build only looks for an update that is not there.)
    root = os.path.join(TOP, 'line'); note = os.path.join(root, 'mods', '_hand', 'link.txt'); shutil.rmtree(root, True); os.makedirs(os.path.join(root, 'mods')); open(os.path.join(root, 'play.bat'), 'w').close()
    subprocess.run([os.path.join(PUB, 'Calypso.exe'), arg], env={**os.environ, 'CALYPSO_ROOT': root, 'CALYPSO_UPDATE_HEADLESS': 'nothing'}, creationflags=0x08000000, timeout=30, capture_output=True); return open(note).read() if os.path.exists(note) else None
if not ONLY or 'line' in ONLY:
    L = 'calypso-tm:https://gamebanana.com/mmdl/1958077,Mod,764893'; got = [line(L)] + [line(x) for x in (L + '\n', L + ',x', 'calypso-tm:https://gamebanana.com.evil.example/mmdl/1,Mod,2', 'calypso-tm:http://gamebanana.com/mmdl/1,Mod,2', L.replace('764893', '7648931234'), L.replace('1958077', '../1'), 'calypso-tm:--play', L.replace('764893', '0'), L + ' --play')]
    ok = got == ['764893 1958077'] + [None] * 9; print('line          ', 'ok' if ok else 'WRONG: %s' % got); bad += not ok
sys.exit(1 if bad else 0)
