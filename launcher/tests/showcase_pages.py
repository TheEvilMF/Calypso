# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Pictures of the launcher's page SHOWCASE in all its states, and its presses, with a made-up Showcase (showcase_fake.js). Edge without a window, nothing leaves this PC.
  python -I -X utf8 showcase_pages.py <folder with p00.jpg .. p39.jpg and s00.jpg ..> <folder for the pictures> <folder with drive.py and shot.py (our notes)> <folder with the disc's art or -> [names of states, commas] [1600x1000[@scale]]"""
import base64, http.server, json, os, shutil, subprocess, sys, tempfile, threading, time, urllib.request
A = sys.argv[1:]; PICS, OUT, TOOLS, ART = A[:4]; ONLY = A[4].split(',') if len(A) > 4 and A[4] else []; SIZE = A[5] if len(A) > 5 else '1600x1000'; sys.argv = ['shot.py']; sys.path.insert(0, TOOLS); import drive
UI = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'ui')); HERE = os.path.dirname(os.path.abspath(__file__)); os.makedirs(OUT, exist_ok=True); bad = 0
TYPES = {'.js': 'text/javascript', '.css': 'text/css', '.html': 'text/html; charset=utf-8', '.png': 'image/png', '.jpg': 'image/jpeg', '.woff2': 'font/woff2', '.ttf': 'font/ttf'}
class H(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(s, *a): pass
    def do_GET(s):
        p = [x for x in s.path.split('?')[0].split('/') if x not in ('', '.', '..')] or ['index.html']; f = os.path.join(PICS, p[1]) if p[0] == 'pics' else os.path.join(PICS, 's%02d.jpg' % (int(p[2][0], 16) * 7 % 40)) if p[:2] == ['disc', 'designs'] else os.path.join(ART, p[-1]) if p[:2] == ['disc', 'art'] else os.path.join(HERE, p[1]) if p[0] == 'tests' else os.path.join(UI, *p)
        ok = os.path.isfile(f); b = open(f, 'rb').read() if ok else b''
        if p == ['index.html']: b = b.replace(b'<script src="options_picture.js"', b'<script src="tests/showcase_fake.js"></script><script src="options_picture.js"').replace(b'https://disc.calypso file:', b"'self' https://disc.calypso file:")
        s.send_response(200 if ok else 404); s.send_header('Content-Type', TYPES.get(os.path.splitext(f)[1], 'application/octet-stream')); s.send_header('Content-Length', str(len(b))); s.end_headers(); s.wfile.write(b)
class Server(http.server.ThreadingHTTPServer):
    request_queue_size = 256
    def handle_error(s, *a): pass      # (a page that is left drops its lines)
# in the page: until(what) waits for it; the last words of each script are what must be true in the end
TOOLS_JS = '''const until = async (f, ms = 6000) => { const t = performance.now(); for (;;) { let r; try { r = f(); } catch (e) { r = null; } if (r) return r; if (performance.now() - t > ms) throw new Error("never: " + f); await new Promise(g => setTimeout(g, 30)); } };
const q = s => document.querySelector("#s-showcase " + s), has = (sel, text) => () => [...document.querySelectorAll(sel)].find(e => e.offsetParent !== null && e.textContent.includes(text)), tick = ms => new Promise(g => setTimeout(g, ms)), cards = () => document.querySelectorAll("#s-showcase .wall .pj-s");
const key = k => dispatchEvent(new KeyboardEvent("keydown", { key: k, keyCode: k.length === 1 ? k.toUpperCase().charCodeAt(0) : 0, bubbles: true, cancelable: true })), open = async (n = 0) => { (await until(() => cards()[n])).click(); await until(() => q(".one.on") && q(".cm, .talks .none:not(:empty)")); await tick(350); }; const box = name => has("#askBtns .btn", name);
'''
srv = Server(('127.0.0.1', 0), H); threading.Thread(target=srv.serve_forever, daemon=True).start(); prof = tempfile.mkdtemp(prefix='showcase_'); edge = next(p for p in (r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe', r'C:\Program Files\Microsoft\Edge\Application\msedge.exe') if os.path.exists(p))
proc = subprocess.Popen([edge, '--headless=new', '--user-data-dir=' + prof, '--remote-debugging-port=0', '--remote-debugging-address=127.0.0.1', '--remote-allow-origins=*', '--no-first-run', '--no-default-browser-check', '--disable-extensions', '--mute-audio', 'about:blank'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
f = os.path.join(prof, 'DevToolsActivePort')
while not os.path.exists(f) or not open(f).read().strip(): time.sleep(.1)
S = drive.Socket(next(x for x in json.load(urllib.request.urlopen('http://127.0.0.1:%s/json/list' % open(f).read().split()[0])) if x['type'] == 'page')['webSocketDebuggerUrl'])
for d in ('Page', 'Runtime', 'Log'): S.call(d + '.enable')
wh, _, k = SIZE.partition('@'); w, h = map(int, wh.split('x')); S.call('Emulation.setDeviceMetricsOverride', width=w, height=h, deviceScaleFactor=float(k or 1), mobile=False); S.call('Emulation.setFocusEmulationEnabled', enabled=True); no = [0]
def state(name, js, show='open', route='showcase'):
    global bad
    if ONLY and name not in ONLY: return
    no[0] += 1; S.call('Page.navigate', url='http://127.0.0.1:%d/index.html?n=%d&show=%s&disc=/disc/#%s' % (srv.server_address[1], no[0], show, route)); time.sleep(.5)
    r = S.call('Runtime.evaluate', expression='(async () => { %s try { await until(() => typeof S !== "undefined" && S.state && document.querySelector("#s-showcase .wall")); await tick(200); const r = await (async () => { %s })(); return r ? "ok" : "WRONG: " + r; } catch (e) { return "WRONG: " + e.message; } })()' % (TOOLS_JS, js), awaitPromise=True, returnByValue=True)
    said = r['result'].get('value') or str(r)[:400]; time.sleep(.45); open(os.path.join(OUT, '%s_%s.png' % (name, SIZE.replace('@', 'x'))), 'wb').write(base64.b64decode(S.call('Page.captureScreenshot', format='png')['data'])); print('%-14s %s' % (name, said), flush=True); bad += said != 'ok'
try:
    state('wall', 'await until(() => cards().length >= 12); await tick(900); return cards()[0].classList.contains("first") && !document.querySelector("#s-showcase .ttl b");')
    state('wall_down', 'await until(() => cards().length >= 12); for (let i = 0; i < 9; i++) { key("ArrowDown"); await tick(150); } await tick(500); return cards().length > 20;')
    state('wall_end', 'await until(() => cards().length >= 12); for (let i = 0; i < 40 && !q(".invite"); i++) { q(".wall").scrollTop = 1e6; await tick(120); } q(".wall").scrollTop = 1e6; await tick(700); return cards().length === 40;')
    state('top', 'await until(() => cards().length >= 12); key("e"); await tick(900); return q(".mtabs .on").textContent === "Top rated";')
    state('mine', 'await until(() => cards().length >= 12); key("q"); await tick(900); return cards().length === 2 && !q(".first");')
    state('one', 'await open(0); await until(() => q(".cm")); return q(".tk").textContent === "400 comments" && !q(".cm img");')
    state('one_400', 'await open(0); for (let i = 0; i < 60; i++) { q(".talks").scrollTop = 1e7; await tick(50); } return document.querySelectorAll(".cm").length === 400;')
    state('one_long', 'location.hash = "#showcase"; await until(() => cards().length >= 12); for (let i = 0; i < 9 && cards().length < 26; i++) { q(".wall").scrollTop = 1e6; await tick(150); } await open(25); return true;')
    state('one_noload', 'await open(4); return has("#s-showcase .only", "Look only")() && !q(".wear");')
    state('one_mine', 'await open(5); return q(".flip.on") && !q(".five");')
    state('one_novotes', 'await open(3); return has("#s-showcase .none", "Nobody has said")();')
    state('one_have', 'await open(6); await until(has("#s-showcase .wear", "On your car")); return true;')
    state('one_again', 'await open(1); await until(has("#s-showcase .wear", "again")); return document.querySelectorAll(".st.lit").length === 4;')
    state('wearing', 'window.fakeStep = 400; await open(0); q(".wear").click(); await until(has("#s-showcase .wear", "Fetching it 30%")); return true;')
    state('worn', 'await open(0); q(".wear").click(); await until(has("#s-showcase .wear", "On your car")); return document.querySelector("#toast").textContent.includes("is on your Sweet Tooth");')
    state('rated', 'await open(0); document.querySelectorAll(".st")[3].click(); await until(() => document.querySelectorAll(".st.lit").length === 4); return true;')
    state('keys', 'await until(() => cards().length >= 12); await tick(600); key("ArrowRight"); await tick(80); key("Enter"); await until(() => q(".cm")); await tick(300); key("ArrowRight"); await tick(100); key("ArrowRight"); await tick(100); return q(".focus");')
    state('typing', 'await open(1); key("x"); const t = q("textarea"); t.value = "Best paint on the lot. Where did you get that red?"; t.dispatchEvent(new Event("input")); await tick(200); return document.activeElement === t;')
    state('said', 'await open(1); const t = q("textarea"); t.value = "Best paint on the lot."; t.dispatchEvent(new Event("input")); q(".send").click(); await until(has("#s-showcase .cm", "Best paint on the lot.")); return t.value === "";')
    state('unsay', 'await open(1); (await until(() => [...document.querySelectorAll(".cd .lk")].find(b => b.textContent === "Delete"))).click(); await until(box("Delete it")); return true;')
    state('report', 'await open(1); q(".low").click(); (await until(box("Report it"))).click(); await until(has("#s-showcase .low", "Reported")); return true;')
    state('takedown', 'await open(5); (await until(has("#s-showcase .btn", "Take it down"))).click(); (await until(box("Take it down"))).click(); await until(() => !q(".one.on")); return document.querySelector("#toast").textContent.includes("out of the Showcase");')
    state('whole', 'await open(1); q(".shot-l").click(); await tick(300); return q(".one.whole");')
    state('cars', 'await until(() => cards().length >= 12); q(".which").click(); await until(() => q(".ct")); return document.querySelectorAll(".ct").length === 29;')
    state('one_car', 'await until(() => cards().length >= 12); q(".which").click(); (await until(has("#s-showcase .ct", "Crimson Fury"))).click(); await until(() => cards().length === 2); await tick(500); return q(".which.on");')
    state('no_such', 'await until(() => cards().length >= 12); q(".which").click(); (await until(has("#s-showcase .ct", "White Widow"))).click(); await until(has("#s-showcase .say h3", "No White Widow here yet")); return true;')
    state('share', 'await until(() => cards().length >= 12); q(".share").click(); await until(() => document.querySelectorAll(".dt").length === 5); await tick(400); return true;')
    SHOP = 'const did = []; paintRead = Promise.resolve(); window.PaintShop = { enter: async () => ({ P: null, tool: async t => did.push("tool " + t), open: async id => did.push("open") }), leave() { }, key: () => false, pad() { } }; const pick = async () => { await until(() => S.route === "showcase" && cards().length >= 12); q(".share").click(); (await until(() => document.querySelector(".dt"))).click(); }; const want = "tool ,open,tool post"; '      # a paint shop that has been open before answers at once: before the page has changed
    state('to_shop', SHOP + 'for (let i = 0; i < 2; i++) { did.length = 0; await pick(); await until(() => did.length === 3); if (S.route !== "paint" || did.join() !== want) return did.join(); location.hash = i ? "#showcase" : "#home"; await tick(200); location.hash = "#showcase"; } return true;')
    state('to_shop_left', SHOP + 'await pick(); location.hash = "#home"; await tick(700); return S.route === "home" && !did.length;')
    state('to_shop_never', SHOP + 'window.go = r => history.replaceState(null, "", "#" + r); await pick(); await until(() => document.querySelector("#toast").textContent.includes("The Paint Shop did not open"), 8000); return !did.length;')
    state('share_none', 'await until(() => cards().length >= 12); q(".share").click(); await until(has("#s-showcase .pk h3", "Paint one first")); return true;', 'nodesign')
    state('noname', 'await until(() => cards().length >= 12); await tick(500); q(".share").click(); await until(has("#toast.on", "You have no name yet")); return q(".foot.warn");', 'noname')
    state('noname_one', 'await open(0); return q(".write.hidden") && q(".whynot").textContent.includes("no name");', 'noname')
    state('banned', 'await open(2); document.querySelectorAll(".st")[4].click(); await until(has("#toast.on", "banned")); return !document.querySelector(".st.lit");', 'banned')
    state('empty', 'await until(has("#s-showcase .say h3", "The walls are empty")); return true;', 'empty')
    state('few', 'await until(() => cards().length === 2); await tick(600); return q(".invite");', 'few')
    state('mine_none', 'await until(() => cards().length >= 12); key("q"); await until(has("#s-showcase .say h3", "Nothing of yours")); return true;', 'mine0')
    state('asking', 'await tick(700); return q(".grid.wait");', 'asking')
    state('closed', 'await until(() => q(".shutter")); return has("#s-showcase .say h3", "Closed right now")();', 'closed')
    state('reopened', 'await until(() => q(".shutter")); fake.set("open"); await until(() => cards().length >= 12); await tick(600); return !q(".shutter");', 'closed')
    state('broken', 'await until(has("#s-showcase .say h3", "That did not work")); return true;', 'broken')
    state('nopics', 'await until(() => cards().length >= 12); await tick(800); return q(".pic.no");', 'nopics')
    state('nopics_one', 'await open(0); await until(() => q(".shot-l.no")); return true;', 'nopics')
    state('ps_signs', 'await until(() => cards().length >= 12); setDevice("pad", "ps"); document.body.classList.add("kb"); await tick(600); input("right"); input("ok"); await until(() => q(".cm")); for (let i = 0; i < 4; i++) input("down"); await tick(400); return document.querySelector("#legend").textContent.includes("R2") && q(".one .focus");')
    state('home', 'return has("#homeMenu .item", "Showcase")();', 'open', 'home')
    state('leaves', 'await open(0); location.hash = "#mods"; await until(() => S.route === "mods"); await tick(200); return window.sent.some(m => m.cmd === "show.leave") && !document.querySelector("#s-showcase .one.on");')
finally: subprocess.run(['taskkill', '/PID', str(proc.pid), '/T', '/F'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(.3); shutil.rmtree(prof, ignore_errors=True); srv.shutdown()
print('%d wrong' % bad); sys.exit(1 if bad else 0)
