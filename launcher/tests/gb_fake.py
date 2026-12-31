"""A stand-in for GameBanana on this PC, for launcher/tests/test_mods.py and for pictures of the pages: the same addresses and the same form of answer
(apiv11, read on 2026-12-29), with mods and archives we make ourselves. Only a launcher built with -p:UpdateTest=1 can be led here (CALYPSO_GB_SERVER).

  python -I -X utf8 launcher/tests/gb_fake.py <port> [slow]        serves the mods of show() until it is ended; slow: an archive takes half a minute"""
import hashlib, http.server, io, json, sys, threading, time, urllib.parse, zipfile, zlib

GAME = 26812

class File:
    def __init__(s, id, name, body, old=False, result='ok', av='clean', st='done', md5=None, size=None, names=None, version='', text='', date=0, to=None, mode='', real=None):
        s.id, s.name, s.body, s.old, s.result, s.av, s.version, s.text, s.date, s.to, s.mode = id, name, body, old, result, av, version, text, date or 1798000000 + id, to, mode
        s.open = 0; s.st = st; s.md5 = md5 or hashlib.md5(body).hexdigest(); s.size = size or len(body); s.names = names if names is not None else names_of(body)
    def node(s):
        return {'_idRow': s.id, '_sFile': s.name, '_nFilesize': s.size, '_tsDateAdded': s.date, '_nDownloadCount': 1, '_sDownloadUrl': 'https://gamebanana.com/dl/%d' % s.id, '_sMd5Checksum': s.md5,
                '_sAnalysisState': s.st, '_sAnalysisResult': s.result, '_sAvState': s.st, '_sAvResult': s.av, '_bIsArchived': s.old, '_bHasContents': True, '_sVersion': s.version, '_sDescription': s.text}

class Mod:
    def __init__(s, id, name, files, author='Somebody', likes=0, text='', html='', ratings=None, visible='show', picture=None, date=0, licence='MIT', game=GAME, withheld=False, warned=None):
        s.id, s.name, s.files, s.author, s.likes, s.text, s.html, s.ratings, s.visible, s.picture, s.licence, s.game, s.withheld = id, name, files, author, likes, text, html, ratings, visible, picture, licence, game, withheld
        s.date = date or 1798000000 + id % 1000000; s.warned = bool(ratings) if warned is None else warned
    def media(s): return {'_aImages': [{'_sType': 'screenshot', '_sBaseUrl': Site.at + 'img', '_sFile': '%d.jpg' % s.id, '_sFile220': '220-90_%d.jpg' % s.id, '_sFile530': '530-90_%d.jpg' % s.id}]} if s.picture else {}
    def short(s):
        o = {'_idRow': s.id, '_sModelName': 'Mod', '_sName': s.name, '_sProfileUrl': 'https://gamebanana.com/mods/%d' % s.id, '_tsDateAdded': s.date, '_tsDateModified': s.date, '_bHasFiles': True, '_aPreviewMedia': s.media(), '_aSubmitter': {'_idRow': 1, '_sName': s.author},
             '_sVersion': '', '_bIsObsolete': False, '_sInitialVisibility': s.visible, '_bHasContentRatings': s.warned, '_nViewCount': 5}
        if s.likes: o['_nLikeCount'] = s.likes
        return o
    def full(s):
        return {**s.short(), '_nStatus': '0', '_bIsPrivate': False, '_bIsTrashed': False, '_bIsWithheld': s.withheld, '_tsDateUpdated': None, '_nLikeCount': s.likes, '_sDescription': s.text or None, '_sText': s.html, '_sLicense': s.licence, '_aContentRatings': s.ratings,
                '_aFiles': [f.node() for f in s.files], '_aGame': {'_idRow': s.game, '_sName': 'Twisted Metal (2012)'}}

def names_of(body):
    try:
        with zipfile.ZipFile(io.BytesIO(body)) as z:
            o = []
            for n in z.namelist():
                if n.lower().endswith('.zip'):
                    try: o += [n + '/' + x for x in zipfile.ZipFile(io.BytesIO(z.read(n))).namelist()]; continue
                    except Exception: pass
                o.append(n)
            return o
    except Exception: return ['?']

def pack(files, how=zipfile.ZIP_DEFLATED):
    """{name: bytes} -> a zip"""
    m = io.BytesIO()
    with zipfile.ZipFile(m, 'w', how) as z:
        for n, b in files.items(): z.writestr(n if isinstance(n, zipfile.ZipInfo) else zipfile.ZipInfo(n, (2026, 12, 29, 12, 0, 0)), b, how)
    return m.getvalue()

class Site(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'; mods = {}; seen = []; at = ''; mode = ''; bad = []; slow = 0; count = threading.Lock()
    def log_message(s, *a): pass
    def say(s, code, body=b'', kind='application/json', **h):
        s.send_response(code); [s.send_header(k.replace('_', '-'), v) for k, v in {**h, 'Content-Type': kind, 'Content-Length': str(len(body))}.items()]; s.end_headers()
        try: s.wfile.write(body)
        except OSError: pass
    def do_GET(s):
        C = Site; u = urllib.parse.urlsplit(s.path); q = dict(urllib.parse.parse_qsl(u.query)); p = u.path; C.seen.append((time.time(), s.path))
        ua = s.headers.get('User-Agent'); extra = {k.lower() for k in s.headers} - {'host', 'user-agent', 'range', 'accept-encoding', 'connection'}
        if ua != 'Calypso' or extra: C.bad.append((s.path, ua, sorted(extra)))
        if C.mode == 'down': s.close_connection = True; return
        if C.mode == 'late': time.sleep(20)
        if C.mode == 'html': return s.say(200, b'<html>Please wait</html>', 'text/html')
        if C.mode == 'other': return s.say(200, b'{"_aRecords": {"0": 1}, "x": []}')
        if p == '/apiv11/Mod/Index':
            if q.get('_aFilters[Generic_Game]') != str(GAME): return s.say(400)
            l = [m for m in C.mods.values() if m.game == GAME]; w = q.get('_aFilters[Generic_Name]', ''); w = w.split(',', 1)[1].lower() if ',' in w else ''; l = [m for m in l if w in m.name.lower()]
            l.sort(key=lambda m: (m.likes if q.get('_sSort') == 'Generic_MostLiked' else 0, m.date), reverse=True); n = int(q.get('_nPerpage', 15)); i = (int(q.get('_nPage', 1)) - 1) * n
            return s.say(200, json.dumps({'_aMetadata': {'_nRecordCount': len(l), '_bIsComplete': i + n >= len(l), '_nPerpage': n}, '_aRecords': [m.short() for m in l[i:i + n]]}).encode())
        w = p.strip('/').split('/')
        if len(w) == 4 and w[1] == 'Mod' and w[3] == 'ProfilePage': m = C.mods.get(int(w[2])); return s.say(200, json.dumps(m.full()).encode()) if m else s.say(404, b'{}')
        f = next((f for m in C.mods.values() for f in m.files if str(f.id) in (w[2:3] if w[0] == 'apiv11' else w[1:2])), None)
        if len(w) == 4 and w[1] == 'File' and w[3] == 'RawFileList': return s.say(200, '\n'.join(f.names).encode(), 'text/plain') if f else s.say(404)
        if w[0] == 'img': m = C.mods.get(int(w[1].split('_')[-1].split('.')[0])); return s.say(200, m.picture, 'image/jpeg') if m and m.picture else s.say(404)
        if w[0] == 'dl' and f: return s.say(302, Location=f.to or C.at + 'mods/%d/%s' % (f.id, urllib.parse.quote(f.name)))
        if w[0] == 'mods' and f:
            s.mine = 0
            try: return s.file(f)
            finally:
                with Site.count: f.open -= s.mine
        s.say(404)
    def file(s, f):
        b, r, at = f.body, s.headers.get('Range'), 0; stop = len(b)
        if f.mode == 'cutonce' and not r: f.mode = 'cut2'
        elif f.mode == 'cut2': f.mode = ''
        if r and (Site.mode == 'nomiddle' and int(r[6:].split('-')[0]) or Site.mode == 'onlyone' and f.open): return s.say(429)      # (nothing from the middle; or one line at a time and no more)
        if r and Site.mode != 'norange': at, to = r[6:].split('-'); at = int(at); stop = int(to) + 1 if to else len(b); s.send_response(206); s.send_header('Content-Range', 'bytes %d-%d/%d' % (at, stop - 1, len(b)))
        else: s.send_response(200)
        s.send_header('Content-Length', str(stop - at)); s.end_headers(); cut = len(b) // 2 if f.mode in ('cut2', 'cut') and not r or f.mode == 'cut' else stop
        if f.mode == 'cutpiece' and at > len(b) // 2: f.mode = ''; cut = at + (1 << 20)
        with Site.count: f.open += 1; s.mine = 1
        try:
            while at < cut:
                n = min(cut, at + (1 << 16)); s.wfile.write(b[at:n]); at = n
                if Site.slow or f.mode == 'slow': time.sleep(Site.slow or .05)
                if f.mode == 'stall': time.sleep(60)
        except OSError: pass
        if at < stop: s.close_connection = True

class Server(http.server.ThreadingHTTPServer):
    daemon_threads = True; allow_reuse_address = False
    def handle_error(s, *a): pass                # (a launcher that ends leaves its lines open)
def serve(port=0):
    h = Server(('127.0.0.1', port), Site); Site.at = 'http://127.0.0.1:%d/' % h.server_port; threading.Thread(target=h.serve_forever, daemon=True).start(); return h

def picture(seed, words, w=530, h=298):
    """a picture of our own making (needs PIL; without it none)"""
    try: from PIL import Image, ImageDraw, ImageFont, ImageFilter
    except ImportError: return None
    import random; r = random.Random(seed); base = [(70, 20, 14), (30, 44, 60), (74, 58, 22), (40, 28, 56), (24, 56, 40), (84, 34, 10)][seed % 6]
    i = Image.new('RGB', (w, h), base); d = ImageDraw.Draw(i)
    for k in range(60): x, y, z = r.randrange(-60, w), r.randrange(h // 3, h), r.randrange(20, 120); c = tuple(max(0, min(255, v + r.randrange(-24, 60))) for v in base); d.rectangle((x, y, x + z, h), fill=c)
    d.ellipse((w * .62, 24, w * .62 + 70, 94), fill=tuple(min(255, v * 3) for v in base)); i = i.filter(ImageFilter.GaussianBlur(1.4)); d = ImageDraw.Draw(i)
    try: f = ImageFont.truetype('C:/Windows/Fonts/impact.ttf', 40)
    except OSError: f = None
    d.text((22, h - 62), words, fill=(238, 226, 206), font=f); m = io.BytesIO(); i.save(m, 'JPEG', quality=86); return m.getvalue()

def show(big=1):
    """The mods for pictures and for a try by hand: names and pictures are made up."""
    import os
    game = lambda *n, s=20000: {k: b'PSAR' + os.urandom(s) for k in n}
    def one(id, name, files, **k): return Mod(id, name, files, picture=picture(id, name.upper()[:22]), **k)
    l = [
        one(900101, 'Night Over Sunsprings', [File(910101, 'night_over_sunsprings.zip', pack({**{'Night/files/' + k: v for k, v in game('levels/suburbs.psarc', 'mplevels/suburbs.psarc', 'levels/suburbs.ltn', 'globals/rt/textures/sky_suburbs.rtt', s=1500000 * big).items()}, 'Night/mod.json': b'{"name":"Night"}'}, zipfile.ZIP_STORED), version='1.1')], author='LampLighter', likes=41,
            text='Sunsprings after dark', html='The whole map at night.<br><br>Street lamps, a new sky and a moon over the mall. Works in split screen, too.<br>Made with the game\u2019s own files.', licence='<a href="http://creativecommons.org/licenses/by-nc-nd/4.0/">x</a>'),
        one(900102, 'Rust Belt', [File(910102, 'rustbelt.zip', pack({'files/' + k: v for k, v in game('levels/suburbs.psarc', 'mplevels/suburbs.psarc', s=700000).items()}, zipfile.ZIP_STORED), version='0.4')], author='Gearhead77', likes=18, text='Old factories in place of the suburbs. Still being worked on.'),
        one(900103, 'Clean Dashboard Signs', [File(910103, 'signs.zip', pack({'textures/%016X_256x256.dds' % n: b'DDS ' + bytes(3000) for n in range(40)}))], author='pixelcrumb', likes=27, text='Forty signs of the screen drawn anew, sharp at 4K.'),
        one(900104, 'Longer Fights', [File(910104, 'longer_fights.zip', pack({'Hard/balance.csv': b'AXEL_INITIAL_HEALTH,400\n', 'Very hard/balance.csv': b'AXEL_INITIAL_HEALTH,900\n'}), text='Two strengths: pick one')], author='MercTuner', likes=9, text='Everybody has more health.'),
        one(900105, 'Neon Sky', [File(910105, 'neon.zip', pack({'files/' + k: v for k, v in game('globals/rt/textures/sky_suburbs.rtt').items()}))], author='volt', likes=33, ratings={'ps': 'Flashing Lights & Patterns'}, text='A sky that burns in every colour.'),
        one(900106, 'Truck Pack', [File(910106, 'truckpack.zip', pack({'Truck Pack/Play Trucks.exe': b'MZ', 'Truck Pack/README.txt': b'x'}))], author='BigWheels', likes=52, text='Six trucks. Comes with a program of its own.'),
        one(900107, 'Trainer', [File(910107, 'trainer.zip', pack({'engine/version.dll': b'MZ'}))], author='nobody', likes=3, text='Endless weapons.'),
        one(900108, 'Console Patch', [File(910108, 'patch.zip', pack({'patch.yml': b'x'}))], author='ps3dev', likes=6, text='For an emulator.'),
    ]
    return {m.id: m for m in l}

if __name__ == '__main__':
    Site.mods = show(8 if 'slow' in sys.argv else 1); Site.slow = .06 if 'slow' in sys.argv else 0; h = serve(int(sys.argv[1])); print(Site.at, len(Site.mods), 'mods', flush=True)
    try:
        while True: time.sleep(1)
    except KeyboardInterrupt: pass
