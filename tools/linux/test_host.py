# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The Linux launcher's page server and its command line, tried without a window. Runs under Linux:
  python3 -I tools/linux/test_host.py <AppDir of make_appimage.sh> <empty folder for the tests>
A folder that acts as the player's home is made there; a small script stands in for Wine. Nothing leaves this PC."""
import http.client, json, os, shutil, signal, socket, subprocess, sys, time
APP, TOP = map(os.path.abspath, sys.argv[1:3]); os.makedirs(TOP, exist_ok=True); bad = n = 0
if os.listdir(TOP): sys.exit('test_host: not empty: ' + TOP)
def ok(yes, what):
    global bad, n; n += 1
    if not yes: bad += 1
    print(('ok     ' if yes else 'FAILS  ') + what)
rt = TOP + '/runtime'; home = TOP + '/home dir'; root = home + '/.local/share/calypso'; os.makedirs(rt + '/wine/bin'); os.makedirs(home)      # (a home with a space in it)
for f, t in (('wine', '#!/bin/sh\necho "$@" >> "%s/wine.log"\n[ "$1" = wineboot ] && sleep 1 && mkdir -p "$WINEPREFIX/drive_c/windows/system32" "$WINEPREFIX/dosdevices" && ln -s / "$WINEPREFIX/dosdevices/z:"\ncase "$*" in *"it answers"*) [ -e "%s/dead" ] || echo "it answers";; esac\ncase "$1" in *TwistedMetal.exe) sleep 5; exit 5;; esac\nexit 0\n' % (TOP, TOP)), ('wineserver', '#!/bin/sh\nexit 0\n')):
    open(rt + '/wine/bin/' + f, 'w').write(t); os.chmod(rt + '/wine/bin/' + f, 0o755)
env = {k: v for k, v in os.environ.items() if k not in ('DISPLAY', 'WAYLAND_DISPLAY', 'XDG_DATA_HOME', 'XDG_CACHE_HOME', 'APPDIR', 'APPIMAGE')}
env.update(HOME=home, CALYPSO_NO_WINDOW='1', CALYPSO_RUNTIME=rt, CALYPSO_AS_ROOT='1', XDG_RUNTIME_DIR=TOP, HTTPS_PROXY='http://127.0.0.1:9', PATH='/usr/bin:/bin')
def start(*a, **k): return subprocess.Popen([APP + '/AppRun', *a], env={**env, **k}, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, start_new_session=True)      # (a session of its own, as a desktop starts it)
def until(f, s=30.0):
    t = time.time()
    while time.time() - t < s:
        if f(): return True
        time.sleep(.1)
    return False
def log(): p = root + '/logs/launcher.log'; return open(p).read() if os.path.isfile(p) else ''

r = subprocess.run([APP + '/AppRun', '--check'], env=env, capture_output=True, text=True); ok('processor' in r.stdout and 'Wine' in r.stdout, '--check says something'); ok(not os.path.exists(root + '/engine'), '--check unpacks nothing')
p = start(); url = p.stdout.readline().strip(); ok(url.startswith('http://127.0.0.1:'), 'starts, an address: ' + url[:24]); host = url.split('/')[2]; port = int(host.split(':')[1]); key = '/' + url.split('/', 3)[3]
def ask(path, method='GET', body=None, **h):
    c = http.client.HTTPConnection('127.0.0.1', port, timeout=20); h = {k.replace('_', '-'): v for k, v in h.items()}; c.putrequest(method, path, skip_host='Host' in h)
    for k, v in h.items(): c.putheader(k, v)
    if body is not None: c.putheader('Content-Length', str(len(body)))
    c.endheaders(body); r = c.getresponse(); return r, r.read()
lists = [json.load(open(d + '/engine/release.json')) for d in (root, APP + '/usr/lib/calypso/player')]; ok(lists[0] == lists[1], 'unpacked, the same list'); ok(all(os.path.getsize(os.path.join(root, f)) == w[0] for f, w in lists[0]['files'].items()), 'every file has its size')
ok(ask('/index.html')[0].status == 403, 'no page without the key'); ok(ask('/open?k=' + 'a' * 32)[0].status == 403, 'no page with a wrong key'); ok(ask(key, Host='evil.example:%d' % port)[0].status in (400, 403, 404), 'no page under another name (DNS rebinding)')
r, _ = ask(key); cookie = (r.getheader('Set-Cookie') or '').split(';')[0]; ok(r.status == 302 and 'HttpOnly' in r.getheader('Set-Cookie') and 'SameSite=Strict' in r.getheader('Set-Cookie'), 'the key opens it'); ok(ask(key)[0].status == 403, 'the key is good once'); C = {'Cookie': cookie}
r, b = ask('/index.html', **C); ok(r.status == 200 and b.find(b'calypso-page.js') < b.find(b'app.js'), 'the page, ours first'); ok(b'disc.calypso' not in b, 'its rules name this PC')
r, b = ask('/app.js', **C); ok(r.status == 200 and b'https://disc.calypso' not in b, 'app.js'); ok(ask('/index.html', Origin='http://evil.example', **C)[0].status == 403, 'another page may not ask'); ok(ask('/again', 'POST', b'x')[0].status == 403, 'a stranger cannot open the window')
for x in ('/../engine/release.json', '/%2e%2e/engine/release.json', '/..%2fengine%2frelease.json', '/paint/../../engine/release.json', '//etc/passwd', '/disc/../engine/release.json'): r, b = ask(x, **C); ok(b'"files"' not in b and b'root:' not in b, 'not out of the folder: ' + x)
r, b = ask('/img/calypso_logo.png', **C); whole = b; ok(r.status == 200 and b[:4] == b'\x89PNG', 'a picture'); r, b = ask('/img/calypso_logo.png', Range='bytes=10-19', **C); ok(r.status == 206 and b == whole[10:20] and r.getheader('Content-Range') == 'bytes 10-19/%d' % len(whole), 'a part of it'); ok(ask('/img/calypso_logo.png', Range='bytes=99999999-', **C)[0].status == 416, 'a part after its end'); r, b = ask('/img/calypso_logo.png', 'HEAD', **C); ok(r.status == 200 and not b, 'only its head')
a = 'playlist_' + '0' * 22; os.makedirs(root + '/music', exist_ok=True); open(root + '/music/' + a + '.jpg', 'wb').write(b'\xff\xd8\xffpicture'); r, b = ask('/disc/lists/' + a, **C); ok(r.status == 200 and b == b'\xff\xd8\xffpicture', 'the picture of a playlist'); ok(ask('/disc/lists/../lists.txt', **C)[0].status == 404, 'nothing else of that folder')
ok(ask('/mem/1', 'POST', b'x', **C)[0].status == 404, 'nothing was asked for'); ok(ask('/index.html', 'POST', b'', **C)[0].status == 405, 'no writing')
s = socket.create_connection(('127.0.0.1', port)); s.close(); others = [i[4][0] for i in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET)]
for a in {x for x in others if not x.startswith('127.')}:
    try: socket.create_connection((a, port), timeout=2).close(); ok(False, 'reachable from outside: ' + a)
    except OSError: ok(True, 'not reachable under ' + a)
q = start(); ok(q.wait(30) == 0 and 'a second start' in log(), 'a second start goes to the first one')
os.remove(root + '/ui/app.js'); q = start('--repair'); q.wait(30); ok(not os.path.exists(root + '/ui/app.js'), 'nothing is repaired under an open Calypso')
p.send_signal(signal.SIGTERM); p.wait(20); q = subprocess.run([APP + '/usr/lib/calypso/player/engine/linux/calypso', '--repair'], env={**env, 'CALYPSO_ROOT': root, 'CALYPSO_CARRIED': APP + '/usr/lib/calypso'}, capture_output=True, text=True); ok(q.returncode == 0 and os.path.exists(root + '/ui/app.js'), '--repair brings a lost file back')
j = json.load(open(root + '/engine/release.json')); j['version'] = '0.0.1'; j['files']['engine/of the old one.txt'] = [1, 'a' * 64]; open(root + '/engine/of the old one.txt', 'w').write('x'); open(root + '/ui/his own.txt', 'w').write('x'); json.dump(j, open(root + '/engine/release.json', 'w'))
q = start(); q.stdout.readline(); ok(json.load(open(root + '/engine/release.json')) == lists[1], 'a newer AppImage brings its files'); ok(not os.path.exists(root + '/engine/of the old one.txt') and os.path.exists(root + '/ui/his own.txt'), 'what only the old one had is gone, his own is not')
q.send_signal(signal.SIGTERM); q.wait(20); j['version'] = '9.9.9'; json.dump(j, open(root + '/engine/release.json', 'w')); q = subprocess.run([APP + '/usr/lib/calypso/player/engine/linux/calypso', '--seed'], env={**env, 'CALYPSO_ROOT': root, 'CALYPSO_CARRIED': APP + '/usr/lib/calypso'}); ok(json.load(open(root + '/engine/release.json'))['version'] == '9.9.9', 'an older AppImage leaves the updated files alone')
r = subprocess.run([APP + '/AppRun', '--menu'], env=env, capture_output=True, text=True); f = home + '/.local/share/applications/calypso.desktop'; ok(os.path.isfile(f) and 'Exec="' + APP in open(f).read(), '--menu'); subprocess.run([APP + '/AppRun', '--no-menu'], env=env); ok(not os.path.exists(f), '--no-menu')

# ---- a start that was cut off, two starts at once, a home that cannot be written to
W = root + '/wine'; mark = W + '/calypso.txt'; run = lambda *a, **k: subprocess.run([APP + '/AppRun', *a], env={**env, **k}, capture_output=True, text=True, timeout=120)
def end(p): p.send_signal(signal.SIGTERM); p.wait(20)
subprocess.run([APP + '/usr/lib/calypso/player/engine/linux/calypso', '--repair'], env={**env, 'CALYPSO_ROOT': root, 'CALYPSO_CARRIED': APP + '/usr/lib/calypso'})      # (the tests above have spoiled files)
os.makedirs(TOP + '/precious'); open(TOP + '/precious/his.txt', 'w').write('his'); shutil.rmtree(W, ignore_errors=True)
for d in (W, W + '.new'): os.makedirs(d + '/dosdevices'); os.makedirs(d + '/drive_c/users/he'); os.symlink(TOP + '/precious', d + '/dosdevices/z:'); os.symlink(TOP + '/precious', d + '/drive_c/users/he/Documents'); open(d + '/half', 'w').write('x')
r = run('--check'); ok('was not finished' in r.stdout, '--check names a Windows folder that was not finished')
q = start(); ok(until(lambda: os.path.exists(mark)), 'the next start makes it'); ok(not os.path.exists(W + '/half') and not os.path.exists(W + '.new'), 'from nothing, not out of the half one'); ok(open(TOP + '/precious/his.txt').read() == 'his', 'what the links in it lead to is still there')
r = run('--check'); ok('a program runs in it' in r.stdout, '--check: a program runs in it'); r = run('--repair'); ok(r.returncode == 1 and 'Calypso is open' in r.stderr and os.path.exists(mark), '--repair under an open Calypso says why not'); end(q)
open(TOP + '/dead', 'w').close(); r = run('--check'); ok('no program runs in it' in r.stdout and r.returncode, '--check: no program runs in it'); os.remove(mark); q = start(); ok(until(lambda: 'its folder was not made' in log()) and not os.path.exists(mark), 'a folder in which nothing runs is not marked as finished'); end(q); os.remove(TOP + '/dead')
q = start(); until(lambda: os.path.exists(W + '.new'), 20); q.kill(); q.wait(); ok(not os.path.exists(mark), 'killed while it is made: not finished'); q = start(); ok(until(lambda: os.path.exists(mark)), 'the start after that makes it')
open(W + '/old', 'w').close(); end(q); r = subprocess.run([APP + '/usr/lib/calypso/player/engine/linux/calypso', '--repair'], env={**env, 'CALYPSO_ROOT': root, 'CALYPSO_CARRIED': APP + '/usr/lib/calypso'}); ok(r.returncode == 0 and not os.path.exists(W), '--repair takes it away, the next start makes it anew')
for turn in range(3):
    h = TOP + '/two%d' % turn; os.makedirs(h); ps = [start(HOME=h) for _ in range(3)]; until(lambda: sum(p.poll() is None for p in ps) == 1, 60); time.sleep(1); left = [p for p in ps if p.poll() is None]; out = [p.communicate()[1] for p in ps if p.poll() is not None]; at = h + '/.local/share/calypso'
    ok(len(left) == 1 and all(p.returncode == 0 for p in ps if p not in left) and not any(out), 'three starts at once on an empty home: one stays, the others end quietly %s' % [o[:200] for o in out]); ok(all(os.path.isfile(at + '/' + f) and os.path.getsize(at + '/' + f) == w[0] for f, w in lists[1]['files'].items()), 'and every file is whole'); until(lambda: os.path.exists(at + '/wine/calypso.txt')); ok(open(at + '/logs/launcher.log').read().count('making its folder') == 1, 'its Windows folder is made once'); [end(p) for p in left]
    shutil.rmtree(h)
q = start(); url = q.stdout.readline().strip(); port = int(url.split('/')[2].split(':')[1]); pid = q.pid; rss = lambda: int(next(l for l in open('/proc/%d/status' % pid) if l.startswith('VmRSS')).split()[1]) // 1024; was = rss(); s = socket.create_connection(('127.0.0.1', port)); s.sendall(('POST /again HTTP/1.1\r\nHost: 127.0.0.1:%d\r\nContent-Length: 300000000\r\n\r\n' % port).encode())
try:
    for _ in range(300): s.sendall(bytes(1000000))
except OSError: pass
ok(rss() - was < 60, 'a request of 300 MB without the key is not kept: %d MB more' % (rss() - was)); s.close(); ok(oct(os.stat(root + '/launcher.open').st_mode)[-3:] == '600', 'only he can read how to ask the open one'); end(q)
if os.getuid():
    h = TOP + '/shut'; os.makedirs(h); os.chmod(h, 0o555); r = run(HOME=h); ok(r.returncode == 1 and 'Calypso cannot write in' in r.stderr and 'Exception' not in r.stderr, 'a home that cannot be written to: a sentence, no crash'); r = subprocess.run(['env', '-u', 'HOME', APP + '/AppRun'], env=env, capture_output=True, text=True); ok(r.returncode == 1 and 'Calypso cannot write in' in r.stderr and 'Exception' not in r.stderr, 'no HOME: the same')

# ---- the entry in the desktop's menu
def exec_of(line):
    """what a desktop reads: first the backslashes of every line, then the rules of Exec"""
    o, i = '', 0
    while i < len(line):
        if line[i] == '\\': o += {'s': ' ', 'n': '\n', 't': '\t', 'r': '\r', '\\': '\\'}[line[i + 1]]; i += 2
        else: o += line[i]; i += 1
    words, i = [], 0
    while i < len(o):
        if o[i] == ' ': i += 1; continue
        w = ''
        if o[i] == '"':
            i += 1
            while o[i] != '"':
                if o[i] == '\\': i += 1
                w += o[i]; i += 1
            i += 1
        else:
            while i < len(o) and o[i] != ' ': w += o[i]; i += 1
        words.append(w.replace('%%', '%'))
    return words
for name in ('My Games (new) & more', "it's $HOME `id`", 'a"b%c|d', 'back\\slash', '$`"\\%'):
    p = TOP + '/' + name + '/Calypso.AppImage'; run('--menu', APPIMAGE=p); l = [x[5:] for x in open(f).read().split('\n') if x.startswith('Exec=')]; ok(len(l) == 1 and exec_of(l[0]) == [p], 'the menu finds it in the folder ' + name)
run('--menu', APPIMAGE=p, APPIMAGE_EXTRACT_AND_RUN='1'); ok(exec_of([x[5:] for x in open(f).read().split('\n') if x.startswith('Exec=')][0]) == ['env', 'APPIMAGE_EXTRACT_AND_RUN=1', p], 'without FUSE the menu starts it without FUSE, too')
print('%d of %d' % (n - bad, n)); sys.exit(1 if bad else 0)
