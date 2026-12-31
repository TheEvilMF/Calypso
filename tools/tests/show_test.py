# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The launcher's side of the Showcase (launcher/Services/Show*.cs, Showcase.cs), without its window, against a server on this PC.
  python -I -X utf8 tools/tests/show_test.py <showtest(.exe)> <a new folder> <a folder designs with one that was put on> [prints.exe]        against show_fake.py
  python -I -X utf8 tools/tests/show_test.py <showtest(.exe)> <a new folder> <the same> --server 127.0.0.1:PORT      against a real calypso-server with names and the Showcase on: the players must have been named there before
Nothing leaves this PC. The prints of this PC are compared, never shown."""
import sys, os, io, json, subprocess, time, threading, queue, random, shutil
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'show_test'))
from show_fake import Fake, pc
try: from PIL import Image
except ImportError: Image = None      # then SHOW_PICS names a folder with big.jpg, small.jpg, wide.jpg of an earlier run
EXE, TOP, FROM = (os.path.abspath(a) for a in sys.argv[1:4]); REAL = sys.argv[5] if len(sys.argv) > 5 and sys.argv[4] == '--server' else None; PRINTS = os.path.abspath(sys.argv[4]) if len(sys.argv) == 5 else None
WINE = [os.environ['SHOW_WINE']] if os.environ.get('SHOW_WINE') else []      # Linux: the wine the game runs with, WINEPREFIX = CALYPSO_PREFIX = its folder. It alone knows print 1, so the launcher leaves that out
bad, good = [], 0
def ok(x, what):
    global good
    if x: good += 1
    else: bad.append(what); print('WRONG:', what, flush=True)
os.makedirs(TOP); open(os.path.join(TOP, 'play.bat'), 'w').close(); open(os.path.join(TOP, 'calypso.key'), 'wb').write(random.randbytes(16)); HOME = os.path.join(TOP, 'designs'); shutil.copytree(FROM, HOME, ignore=shutil.ignore_patterns('coats', 'pictures', 'showcase', '*.undo')); LIST = os.path.join(HOME, 'designs')
# his design, as if it were for the Reaper, a car of the disc; the disc is made up. Another number in its look makes it a new file each time
l = open(LIST).read().split('\n'); w = next(x for x in l if x[:1].isdigit()).split(' '); ID, ONE = w[1:3]; CDZ = os.path.join(HOME, ID + '.cdz'); w[3] = '902'; open(LIST, 'w', newline='\n').write('\n'.join(l[:2] + [' '.join(w)]) + '\n'); d = bytearray(open(CDZ, 'rb').read()); d[4:6] = (902).to_bytes(2, 'little'); d[8:16] = random.randbytes(8); t = os.stat(CDZ).st_mtime; open(CDZ, 'wb').write(d); os.utime(CDZ, (t, t))
c = os.path.join(TOP, 'game', 'disc', 'PS3_GAME', 'USRDIR', 'cars'); os.makedirs(c); open(os.path.join(c, 'bullet.psarc'), 'w').close(); os.remove(os.path.join(HOME, 'chosen')) if os.path.exists(os.path.join(HOME, 'chosen')) else 0
def jpg(name, w, h, q=80, seed=1, exif=False):
    if not Image: return shutil.copy(os.path.join(os.environ['SHOW_PICS'], name), TOP)
    im = Image.effect_noise((w // 8, h // 8), 60).resize((w, h)).convert('RGB'); p = os.path.join(TOP, name); im.save(p, 'JPEG', quality=q); return p
BIG, SMALL, WIDE = jpg('big.jpg', 1280, 720), jpg('small.jpg', 480, 270), jpg('wide.jpg', 1920, 1080)
class Hand:
    def __init__(s):
        s.p = subprocess.Popen([EXE], env={**os.environ, 'CALYPSO_ROOT': TOP, 'CALYPSO_DESIGNS': ''}, stdin=subprocess.PIPE, stdout=subprocess.PIPE, creationflags=0x08000000 if os.name == 'nt' else 0); s.q = queue.Queue(); s.events = []; threading.Thread(target=s.read, daemon=True).start()
    def read(s):
        for l in s.p.stdout:
            j = json.loads(l); (s.events.append(j) if 'event' in j else s.q.put(j))
    def __call__(s, cmd, **a): s.p.stdin.write((json.dumps({'cmd': cmd, **a}) + '\n').encode()); s.p.stdin.flush(); return s.q.get(timeout=90)
    def get(s, cmd, **a):
        r = s(cmd, **a); ok(r['ok'], '%s %s: %s' % (cmd, a, r.get('error'))); return r.get('result') or {}
    def no(s, words, cmd, **a): r = s(cmd, **a); ok(not r['ok'] and words in r.get('error', ''), '%s %s should say "%s": %s' % (cmd, a, words, r)); return r
    def till(s, f, secs=10):
        t = time.time()
        while time.time() - t < secs:
            r = s('state')['result']
            if f(r): return r
            time.sleep(.05)
        ok(False, 'waited for a state in vain: %s' % r); return r
h = Hand(); fake = None if REAL else Fake(); AT = REAL or '127.0.0.1:%d' % fake.port
PCS = {n: 'board-%s:guid-%s:-:key-%s' % (n, n, n) for n in ('Alfa', 'Bravo', 'Nobody')}
if fake:
    for n in ('Alfa', 'Bravo'):
        for p in pc(PCS[n]): fake.names[p] = n
def who(n): h('who', name='Driver1234', pc=PCS[n], server=AT)

if PRINTS:
    for test, made in ((0, 'one:two:-:four'), (1, 'one:two:-:four'), (1, '-:two:machine id:-'), (1, '')):
        env = {**os.environ, 'PS3_NET_PC': made}; h('who', name='x', pc=made, server=''); game = subprocess.run([*WINE, PRINTS, ('Z:' if WINE else '') + os.path.join(TOP, 'calypso.key'), str(test)], env=env, capture_output=True, text=True).stdout.split(); mine = h('prints', test=bool(test))['result']
        ok(game and (game == mine or WINE and set(mine) < set(game) and (made and test or [p[0] for p in mine] == ['2', '3', '4'])), 'the prints of this PC are not the game\'s (kinds %s, the game %s)' % ([p[0] for p in mine], [p[0] for p in game])); print('prints: kinds', ''.join(p[0] for p in game), 'of the game, the launcher\'s', ''.join(p[0] for p in mine), 'all the same:', set(mine) <= set(game))

who('Nobody'); r = h.get('open'); ok(r['open'] == 'asking', 'open does not come at once'); s = h.till(lambda r: r['open'] == 'open'); ok(not s['write'] and 'ONLINE' in s['why'], 'no name, may not write')
h.get('list', sort='new'); h.no('name first', 'share', design=ONE, title='X', open=1, jpeg=BIG, small=SMALL); ok(h.get('list', sort='mine')['total'] == 0, 'nobody has one of his own')
who('Alfa'); h.get('open'); h.get('list', sort='mine'); s = h('state')['result']; ok(s['name'] == 'Alfa' and s['write'], 'Alfa is known: %s' % s)
if fake: ok(fake.last['version'] == b'1.1.8' and [k for k, _ in fake.last['prints']] == [1, 2, 4], 'the greeting')
h.no('title first', 'share', design=ONE, title='  \u200b ', open=1, jpeg=BIG, small=SMALL); h.no('24 letters', 'share', design=ONE, title='A' * 25, open=1, jpeg=BIG, small=SMALL); h.no('picture did not', 'share', design=ONE, title='A', open=1, jpeg=WIDE, small=SMALL); h.no('picture did not', 'share', design=ONE, title='A', open=1, jpeg=BIG, small=BIG); h.no('not on this PC', 'share', design='0' * 32, title='A', open=1, jpeg=BIG, small=SMALL)
h.events.clear(); i = h.get('share', design=ONE, title='Bl\u00f6od <b>& Rust\u202e', open=1, jpeg=BIG, small=SMALL).get('item', {}); n = i.get('id', '1'); ok(i.get('title') == 'Bl\u00f6od <b>& Rust' and i.get('mine') and i.get('by') == 'Alfa' and i.get('canWear') and i.get('car'), 'shared: %s' % i); ok(any(e['event'] == 'showBusy' and e['done'] == 100 for e in h.events), 'showBusy')
h.no('already', 'share', design=ONE, title='Again', open=1, jpeg=BIG, small=SMALL); h.no('Not on your own', 'rate', id=n, stars=5); ok(h.get('picture', file=n + '.jpg') == 'image/jpeg %d' % os.path.getsize(BIG), 'the picture'); ok(h('state')['result']['have'] == 1, 'have')
i = h.get('allow', id=n, on=0).get('item', {}); ok(i.get('canWear') is False, 'switched off')
who('Bravo'); h.get('open'); l = h.get('list', sort='new'); ok(l.get('total') == 1 and l['items'][0]['id'] == n and not l['items'][0]['mine'] and l['next'] is None, 'the list: %s' % l)
h.no('himself', 'wear', id=n); h.no('not yours', 'delete', id=n); h.no('not yours', 'allow', id=n, on=1); i = h.get('rate', id=n, stars=4).get('item', {}); ok(i.get('stars') == 4 and i.get('votes') == 1 and i.get('myStars') == 4, 'rated: %s' % i); i = h.get('rate', id=n, stars=2).get('item', {}); ok(i.get('stars') == 2 and i.get('votes') == 1, 'the vote changed')
h.no('empty', 'comment', id=n, text=' \n '); h.no('200 letters', 'comment', id=n, text='x' * 201); c = h.get('comment', id=n, text='Nice\none! <script>alert(1)</script> http://x.y'); ok(len(c.get('comments', [])) == 1 and c['comments'][0]['text'].startswith('Nice one!') and c['comments'][0]['mine'] and c['comments'][0]['canDelete'] and c['item']['comments'] == 1, 'a comment: %s' % c); h.no('Not so fast', 'comment', id=n, text='Again')
cid = c['comments'][0]['id']; h.get('report', id=n); h.get('report', id=n)
who('Alfa'); h.get('open'); h.get('allow', id=n, on=1); c = h.get('item', id=n); ok(c['comments'][0]['canDelete'] and not c['comments'][0]['mine'] and c['item']['comments'] == 1, 'the creator may delete a comment'); h.get('report', id=n, comment=cid); c = h.get('uncomment', id=n, comment=cid); ok(c.get('comments') == [] and c['item']['comments'] == 0, 'deleted: %s' % c)
who('Bravo'); h.get('open'); h.events.clear(); w = h.get('wear', id=n); ok(w.get('number', 0) > 0 and w['item']['downloads'] == 1 and w['item']['worn'] == w['number'], 'worn: %s' % w); w = h.get('wear', id=n); ok(w['item']['downloads'] == 1, 'counted once'); ok(any(e['event'] == 'showBusy' and e['what'] == 'wear' for e in h.events), 'showBusy, wear')
for x in ('0', '-1', '1/../../x', '99999999999', '../calypso.key', '01', ''): ok(h('picture', file=x + '.jpg')['result'] is None, 'a picture called ' + x); h.no('gone', 'item', id=x)
h.no('gone', 'item', id='77777')
who('Alfa'); h.get('open'); h.get('delete', id=n); ok(h.get('list', sort='mine').get('total') == 0, 'deleted'); h.get('delete', id=n) if fake else 0; h.no('gone', 'rate', id=n, stars=3); ok(not os.path.exists(os.path.join(TOP, 'cache', 'showcase', os.listdir(os.path.join(TOP, 'cache', 'showcase'))[0], n + '.jpg')), 'its picture is gone here, too')

if fake:
    del fake.names[pc(PCS['Alfa'])[0]], fake.names[pc(PCS['Alfa'])[1]], fake.names[pc(PCS['Alfa'])[3 - 1]]; who('Alfa'); h.get('open'); h.get('list', sort='mine'); ok(not h('state')['result']['write'], 'nobody again')
    for p in pc(PCS['Alfa']): fake.names[p] = 'Alfa'
    time.sleep(5.2); h.get('open'); h.till(lambda r: r['write'] and r['name'] == 'Alfa'); print('a name picked while the page is open: known')
    fake.mode = 'talk'; B, S, Z = (open(x, 'rb').read() for x in (BIG, SMALL, CDZ)); first = fake.next
    for k in range(60): fake.put('Bravo', 929 if k % 2 else 902, b'Number %d' % k, 1, bytes(10), [B, S, Z])
    seen, f = [], 0
    while f is not None: l = h.get('list', sort='new', **({'from': f})); seen += [x['id'] for x in l['items']]; f = l['next']
    ok(len(seen) == 60 == len(set(seen)) and l['total'] == 60, 'three parts of a list'); ok(h.get('list', sort='down', type=929)['total'] == 30, 'by car')
    for k in range(65): h.get('comment', id=str(first), text='Number %d' % k)
    c = h.get('item', id=str(first)); got = [x['text'] for x in c['comments']]; f = c['next']
    while f: c = h.get('comments', id=str(first), **{'from': int(f)}); got += [x['text'] for x in c['comments']]; f = c['next']
    ok(got == ['Number %d' % k for k in range(64, -1, -1)], 'all comments, newest first: %d' % len(got))
    fake.slow = .1; t = time.time(); r = h('pictures', n=first + 59); ok(r['result'] == 60, 'sixty pictures at once: %s' % r); fake.slow = 0; print('60 small pictures, the server taking 0.1 s for each: %.1f s' % (time.time() - t)); k = len(fake.seen); h('pictures', n=first + 59); ok(fake.seen[k:].count(0x52) <= first - 1, 'they come out of the cache the second time')
    fake.mode = 'notjpeg'; ok(h('picture', file='%d.jpg' % first)['result'] is None, 'something else than a picture'); fake.mode = 'badpieces'; ok(h('picture', file='%d.jpg' % (first + 1))['result'] is None, 'pieces in the wrong place'); h.no('does not answer', 'wear', id=str(first)); fake.mode = ''
    k = fake.hellos; fake.drop(); time.sleep(.3); h.get('list', sort='top'); ok(fake.hellos == k + 1 and h('state')['result']['open'] == 'open', 'a line that has ended is made anew'); fake.drop(100); s = h.till(lambda r: r['open'] == 'closed'); ok('closed right now' in s['note'], 'closed during the visit')
    h.till(lambda r: r['open'] == 'open', 20); print('tried again by itself: open')
    for m, words in (('closed', 'closed right now'), ('old', 'closed right now'), ('garbage', 'closed right now'), ('full', 'packed'), ('version', 'newest Calypso'), ('banned', 'Reason: Being mean. Time left: 2 hours.'), ('silent', 'closed right now')):
        fake.mode = m; who('Alfa'); t = time.time(); h.get('open'); s = h.till(lambda r: r['open'] == 'closed' and words in (r['note'] or ''), 15); r = h.no(words, 'list', sort='new', type=901); ok(r['ms'] < 200, '%s: the question waits %d ms' % (m, r['ms'])); print('%s: %.1f s, "%s"' % (m, time.time() - t, s['note']))
    fake.mode = ''; h('who', name='A', pc=PCS['Alfa'], server='127.0.0.1:1'); h.get('open'); h.till(lambda r: r['open'] == 'closed'); h('who', name='A', pc='', server='192.0.2.1'); k = h('open'); s = h.till(lambda r: r['open'] == 'closed', 1); ok(s['open'] == 'closed', 'a run for tests asks no server outside of this PC')
h.p.stdin.close(); h.p.wait(20)
left = [f for d, _, x in os.walk(TOP) for f in x if f.endswith('.tmp')]; ok(not left, 'half files: %s' % left); ok('902 2\n' in open(os.path.join(HOME, 'chosen')).read(), 'the car wears it')
print('%d right, %d wrong' % (good, len(bad))); sys.exit(bool(bad))
