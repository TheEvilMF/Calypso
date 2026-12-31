# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The Showcase through the real Linux launcher without a window (its page server on this PC), against show_fake.py: this script is the page. Under Linux:
  python3 -I -X utf8 linux_host.py <folder with calypso and ui/> <a new folder> <a folder designs with one that was put on> <folder with big.jpg and small.jpg of show_test.py>"""
import sys, os, json, socket, base64, struct, subprocess, time, shutil, http.client, random, signal
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from show_fake import Fake, pc
APP, TOP, FROM, PICS = (os.path.abspath(a) for a in sys.argv[1:5]); fake = Fake(); bad = 0
def ok(x, w):
    global bad
    print(('ok     ' if x else 'WRONG  ') + w); bad += not x
WORDS = 'board-Alfa:guid-Alfa:-:key-Alfa'
for p in pc(WORDS): fake.names[p] = 'Alfa'
os.makedirs(TOP + '/game/disc/PS3_GAME/USRDIR/cars'); os.makedirs(TOP + '/rt/wine/bin'); open(TOP + '/play.bat', 'w').close(); open(TOP + '/game/disc/PS3_GAME/USRDIR/cars/bullet.psarc', 'w').close(); h = TOP + '/designs'; shutil.copytree(FROM, h, ignore=shutil.ignore_patterns('coats', 'pictures', 'chosen', '*.undo'))
l = open(h + '/designs').read().split('\n'); w = next(x for x in l if x[:1].isdigit()).split(' '); w[3] = '902'; open(h + '/designs', 'w').write('\n'.join(l[:2] + [' '.join(w)]) + '\n'); z = h + '/' + w[1] + '.cdz'; d = bytearray(open(z, 'rb').read()); d[4:6] = (902).to_bytes(2, 'little'); t = os.stat(z).st_mtime; open(z, 'wb').write(d); os.utime(z, (t, t))
json.dump({'onlineServer': '127.0.0.1:%d' % fake.port, 'playerName': 'Driver1234', 'autoUpdates': False}, open(TOP + '/Calypso.json', 'w'))
for f in ('wine', 'wineserver'): open(TOP + '/rt/wine/bin/' + f, 'w').write('#!/bin/sh\nexit 0\n'); os.chmod(TOP + '/rt/wine/bin/' + f, 0o755)
env = {k: v for k, v in os.environ.items() if k not in ('DISPLAY', 'WAYLAND_DISPLAY')}; env.update(HOME=TOP, CALYPSO_ROOT=TOP, CALYPSO_NO_WINDOW='1', CALYPSO_NO_PLAY='1', CALYPSO_AS_ROOT='1', CALYPSO_RUNTIME=TOP + '/rt', XDG_RUNTIME_DIR=TOP, HTTPS_PROXY='http://127.0.0.1:9', PS3_NET_PC=WORDS)
p = subprocess.Popen([APP + '/calypso'], env=env, stdout=subprocess.PIPE, text=True, start_new_session=True); url = p.stdout.readline().strip(); port = int(url.split('/')[2].split(':')[1]); jar = {}
def ask(path, body=None):
    c = http.client.HTTPConnection('127.0.0.1', port, timeout=30); c.request('POST' if body is not None else 'GET', path, body, jar); r = c.getresponse(); return r, r.read()
r, _ = ask('/' + url.split('/', 3)[3]); jar['Cookie'] = r.getheader('Set-Cookie').split(';')[0]
s = socket.create_connection(('127.0.0.1', port)); s.sendall(('GET /ws HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nOrigin: http://127.0.0.1:%d\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\nCookie: %s\r\n\r\n' % (port, port, base64.b64encode(random.randbytes(16)).decode(), jar['Cookie'])).encode()); b = b''
while b'\r\n\r\n' not in b: b += s.recv(1)
ok(b' 101 ' in b, 'the line to the launcher'); s.settimeout(40); n = 0; events = []; shared = []
def read(k):
    b = b''
    while len(b) < k: x = s.recv(k - len(b)); assert x; b += x
    return b
def message():
    b = b''
    while True:
        a, l = read(2); l &= 127; l = struct.unpack('>H', read(2))[0] if l == 126 else struct.unpack('>Q', read(8))[0] if l == 127 else l; x = read(l)
        if a & 15 in (0, 1): b += x
        if a & 128 and a & 15 in (0, 1): return json.loads(b)
def call(cmd, **args):
    global n; n += 1; b = json.dumps({'id': n, 'cmd': cmd, 'args': args}).encode(); m = random.randbytes(4); s.sendall(b'\x81' + (bytes([128 | len(b)]) if len(b) < 126 else b'\xfe' + struct.pack('>H', len(b))) + m + bytes(c ^ m[i % 4] for i, c in enumerate(b)))
    while True:
        j = message()
        if j.get('id') == n: return j
        (shared if j.get('calypso') == 'shared' else events).append(j)
try:
    call('show.open')
    for _ in range(50):
        r = call('show.open')['result']
        if r['open'] != 'asking': break
        time.sleep(.1)
    ok(r['open'] == 'open' and r['name'] == 'Alfa' and r['write'], 'open, he is Alfa'); a, c = (open(os.path.join(PICS, f), 'rb').read() for f in ('big.jpg', 'small.jpg')); m = call('paint.buffer', bytes=len(a) + len(c))['result']['buffer']; ok(ask('/mem/%d' % m, a + c)[0].status == 200, 'the pictures go over')
    r = call('show.share', design=w[2], title='From Linux', canWear=True, buffer=m, parts=[['jpeg', 0, len(a)], ['small', len(a), len(c)]]); ok(r['ok'], 'shared: %s' % r.get('error')); i = r['result']['item']; ok(any(e.get('event') == 'showBusy' for e in events), 'showBusy')
    for u, x in ((i['picture'], a), (i['small'], c)): r, b = ask(u); ok(r.status == 200 and b == x and r.getheader('Content-Type') == 'image/jpeg', 'picture ' + u)
    ok(ask('/disc/show/99.jpg')[0].status == 404 and ask('/disc/show/../calypso.key')[0].status == 404, '404'); w = call('show.wear', id=i['id'], pads=[0]); ok(w['ok'] or 'Showcase' in w['error'] or 'creator' in w['error'], 'wear: %s' % (w.get('error') or w['result']['number'])); r = call('show.rate', id=i['id'], stars=5); ok(not r['ok'] and 'your own' in r['error'], 'a no is a sentence: ' + r['error'])
finally: p.send_signal(signal.SIGTERM); p.wait(20)
print('all right' if not bad else '%d WRONG' % bad); sys.exit(bool(bad))
