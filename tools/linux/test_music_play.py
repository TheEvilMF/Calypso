# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""PLAY pressed in the real Linux launcher, with a stand-in for Wine that runs a stand-in for the game: does the launcher hand over the player's music by itself, and does he get his volume back when the game dies or the window is closed?
  dbus-run-session -- python3 -I tools/linux/test_music_play.py <the launcher "calypso"> <the folder launcher/ui> <empty folder for the tests>"""
import base64, http.client, json, os, shutil, socket, struct, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__)); EXE, UI, TOP = map(os.path.abspath, sys.argv[1:4]); os.makedirs(TOP, exist_ok=True); bad = n = 0
if os.listdir(TOP) or 'DBUS_SESSION_BUS_ADDRESS' not in os.environ: sys.exit('test_music_play: an empty folder and a bus of its own, please')
def ok(yes, what):
    global bad, n; n += 1
    if not yes: bad += 1
    print(('ok     ' if yes else 'FAILS  ') + what, flush=True)
def until(f, s=8.0):
    t = time.time()
    while time.time() - t < s:
        if f(): return True
        time.sleep(.05)
    return False
def text(f):
    try: return open(f, encoding='utf-8').read()
    except OSError: return ''
R, W = TOP + '/root', TOP + '/runtime'
def put(f, t='x', mode=0o644): os.makedirs(os.path.dirname(f), exist_ok=True); open(f, 'w').write(t); os.chmod(f, mode)
for f in ('play.bat', 'twistedmetal/build-rust/twistedmetal.exe', 'twistedmetal/build-rust/calypso_pc.exe', 'twistedmetal/input/EBOOT.ELF', 'game/disc/PS3_GAME/USRDIR/x'): put(R + '/' + f)
put(TOP + '/game.py', '''import os, time
D = %r; os.makedirs(D, exist_ok=True); T = %r; t = time.time(); seen = set()
while time.time() - t < 7:
    if time.time() - t > 1 and not os.path.exists(D + '/do.txt'): open(D + '/do.new', 'w').write('calypso 1\\nrun 00000000000000%%02x\\non 1\\nloud 50\\n1 play\\n' %% (os.getpid() %% 256)); os.replace(D + '/do.new', D + '/do.txt')
    try: seen |= {l for l in open(D + '/now.txt').read().split('\\n') if l[:5] in ('title', 'plays')}
    except OSError: pass
    time.sleep(.1)
open(T, 'a').write(' '.join(sorted(seen)) + '\\n'); os._exit(5)
''' % (R + '/cache/music', TOP + '/game.txt'))
put(W + '/wine/bin/wine', '#!/bin/sh\n[ "$1" = wineboot ] && mkdir -p "$WINEPREFIX/drive_c/windows/system32"\ncase "$*" in *"it answers"*) echo "it answers";; esac\ncase "$1" in *twistedmetal.exe) exec /usr/bin/python3 -I %s/game.py;; esac\nexit 0\n' % TOP, 0o755); put(W + '/wine/bin/wineserver', '#!/bin/sh\nexit 0\n', 0o755)
env = {k: v for k, v in os.environ.items() if k not in ('DISPLAY', 'WAYLAND_DISPLAY', 'PULSE_SERVER')}; env.update(HOME=TOP, CALYPSO_ROOT=R, CALYPSO_RUNTIME=W, CALYPSO_NO_WINDOW='1', HTTPS_PROXY='http://127.0.0.1:9', PATH='/usr/bin:/bin', XDG_RUNTIME_DIR=TOP)
if not os.path.exists(os.path.dirname(EXE) + '/ui/index.html'): shutil.copytree(UI, R + '/launcher/ui')
p = subprocess.Popen([sys.executable, '-I', HERE + '/test_player.py', 'spotify', TOP + '/player.log', 'Spotify', 'spotify'], stdin=subprocess.PIPE, text=True, env=env); until(lambda: 'there' in text(TOP + '/player.log')); said = lambda: [l.split(' ', 1)[1] for l in text(TOP + '/player.log').splitlines()]
L = subprocess.Popen([EXE], env=env, stdout=subprocess.PIPE, text=True); url = L.stdout.readline().strip(); ok(url.startswith('http://127.0.0.1:'), 'the launcher is open'); host = url.split('/')[2]
def ask(path, **h): c = http.client.HTTPConnection(host, timeout=20); c.request('GET', path, headers=h); r = c.getresponse(); return r, r.read()
C = ask('/' + url.split('/', 3)[3])[0].getheader('Set-Cookie').split(';')[0]; js = ask('/options_music.js', Cookie=C)[1].decode(); ok('New on Linux' in js and 'Not on Linux yet' not in js and 'Only you hear it' in js, 'its page says what is so')
s = socket.create_connection((host.split(':')[0], int(host.split(':')[1]))); s.sendall(('GET /ws HTTP/1.1\r\nHost: %s\r\nOrigin: http://%s\r\nCookie: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: %s\r\n\r\n' % (host, host, C, base64.b64encode(b'0' * 16).decode())).encode()); ok(b' 101 ' in s.recv(4096).split(b'\r\n')[0], 'the page has its line')
def tell(cmd, **a): b = json.dumps({'id': 1, 'cmd': cmd, 'args': a}).encode(); s.sendall(struct.pack('>BBH', 0x81, 0x80 | 126, len(b)) + b'\0\0\0\0' + b)
def log(): return text(R + '/runs/launcher.log')
def play(): c = log().count('play: started'); tell('play'); return until(lambda: log().count('play: started') > c, 40)
if not play(): print(log()); sys.exit('PLAY did not work')
ok(until(lambda: 'Play' in said(), 6), 'PLAY: the game wants music, the player plays'); ok(until(lambda: said()[-1] == 'Set Volume 0.400'), 'at half its volume'); ok(until(lambda: 'game ended' in log(), 15), 'the game dies without a word'); ok(until(lambda: said()[-1] == 'Set Volume 0.800', 4), 'he gets his volume back: ' + said()[-1]); ok('title First Song' in text(TOP + '/game.txt') and 'plays 1' in text(TOP + '/game.txt'), 'what the game read: ' + text(TOP + '/game.txt').strip()); ok(until(lambda: os.listdir(R + '/cache/music') in ([], ['do.txt']), 3), 'nothing of it is left lying there: %s' % os.listdir(R + '/cache/music'))
time.sleep(1); ok(play(), 'once more'); ok(until(lambda: said()[-1] == 'Set Volume 0.400'), 'quieter again'); tell('window.close'); time.sleep(1); ok(L.poll() is None, 'the window is closed, the launcher stays'); ok(L.wait(20) == 0 and said()[-1] == 'Set Volume 0.800', 'the game is over: the volume is back, then the launcher goes: ' + said()[-1])
p.stdin.close(); p.kill(); [print('       ' + l) for l in log().splitlines() if 'music' in l or 'play' in l or 'game' in l or 'window' in l]; print('%d of %d' % (n - bad, n)); sys.exit(1 if bad else 0)
