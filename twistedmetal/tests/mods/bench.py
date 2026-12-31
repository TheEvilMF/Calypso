# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Pictures of the page MODS in all its states, and its presses, with the real launcher behind it and made-up mods (gb_fake.py). No game, no window, nothing leaves this PC.
  python -I -X utf8 bench.py <mods_bench.exe> <the test launcher, Calypso.exe of a -p:UpdateTest=1 build> <launcher/tests> <an empty folder> [names of runs, commas] [1280x720] [ps|xbox|keys]"""
import json, os, random, shutil, subprocess, sys, time, zipfile
BENCH, EXE, TESTS, TOP = [os.path.abspath(a) for a in sys.argv[1:5]]; ONLY = sys.argv[5].split(',') if len(sys.argv) > 5 and sys.argv[5] else []; SIZE = (sys.argv[6] if len(sys.argv) > 6 else '1280x720').split('x'); KIND = {'keys': '0', 'xbox': '1', 'ps': '2'}[sys.argv[7] if len(sys.argv) > 7 else 'ps']
sys.path.insert(0, TESTS); import gb_fake as G; from gb_fake import Site
from PIL import Image
GAME = ['levels/suburbs.psarc', 'mplevels/suburbs.psarc', 'levels/suburbs.ltn', 'cars/axel/axl_prot.rtt', 'globals/rt/textures/sky_suburbs.rtt', 'audio/levels/suburbs.bnk', 'chars/suburbs_ai.psarc']
QUIET = {'creationflags': 0x08000000}; bad = 0

def run(name, script, mode='', big=1, slow=0, hand=True, mods=None, env={}, before=None, keep=None):
    global bad
    if ONLY and name not in ONLY: return
    root = keep or os.path.join(TOP, name); pics = os.path.join(TOP, 'pics')
    if not keep:
        shutil.rmtree(root, True)
        for g in GAME: p = os.path.join(root, 'game', 'disc', 'PS3_GAME', 'USRDIR', *g.split('/')); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, 'wb').write(b'the game')
        open(os.path.join(root, 'play.bat'), 'w').close(); os.makedirs(os.path.join(root, 'mods', '_hand'))
    os.makedirs(pics, exist_ok=True); Site.mods, Site.mode, Site.slow, Site.seen, Site.bad = (G.show(big) if mods is None else mods), mode, slow, [], []
    if before: before(root)
    e = {**os.environ, 'CALYPSO_ROOT': root, 'CALYPSO_GB_SERVER': Site.at, 'CALYPSO_GB_PACE': '20', 'CALYPSO_GB_PATIENCE': '2500', **env}; h = subprocess.Popen([EXE, '--mods-test'], env=e, **QUIET) if hand else None
    s = os.path.join(root, 'script.txt'); open(s, 'w').write(script); game = BENCH
    if 'TM_LAUNCHER' in env: game = os.path.join(root, 'twistedmetal', 'build-rust', 'twistedmetal.exe'); os.makedirs(os.path.dirname(game)); shutil.copy(BENCH, game)      # (the hand stays as long as the game runs)
    r = subprocess.run([game, root, s, pics, *SIZE, KIND], env=e, capture_output=True, text=True, **QUIET)
    if h: open(os.path.join(root, 'mods', '_hand', 'stop'), 'w').close(); h.wait(20); os.remove(os.path.join(root, 'mods', '_hand', 'stop'))
    for f in os.listdir(pics):
        if f.endswith('.bmp'): p = os.path.join(pics, f); Image.open(p).convert('RGB').save('%s_%sx%s_%s.png' % (p[:-4], *SIZE, ['keys', 'xbox', 'ps'][int(KIND)])); os.remove(p)
    print('%-16s %s' % (name, 'ok' if not r.returncode else 'WRONG'), '|', r.stdout.strip().replace('\n', ' | '), flush=True); bad += r.returncode != 0
    if r.returncode: print(r.stderr[-1500:])
    return root

server = G.serve(0)
# from the newest on: Neon Sky (900105, flashing lights), Longer Fights (900104, two in one file), Clean Dashboard Signs (900103), Rust Belt (900102), Night Over Sunsprings (900101); then three that cannot be used
NEON, FIGHTS, SIGNS, RUST, NIGHT = '', 'down ', 'down down ', 'down down down ', 'down down down down '
run('list', 'show until gb~900108~2 wait 900 pic list worst ' + NIGHT + 'pic list_down down down wait 200 pic cannot down pic cannot_program x wait 300 pic cannot_opened worst')
run('install', 'show until gb~900101~1 wait 500 ' + NIGHT + 'x wait 1500 pic loading worst until gb~900101~1~~2 pic installed worst x wait 300 pic off x r1 wait 400 pic mine o pic restart x wait 100 pic restarting quit?', big=12, slow=.02)
run('stop', 'show until gb~900101~1 wait 500 ' + NIGHT + 'x until job~900101~load wait 400 x wait 600 pic stopped o gone', big=30, slow=.05)
run('later', 'show until gb~900101~1 wait 500 ' + NIGHT + 'x until job~900101~load o gone wait 9000', big=8, slow=.01)
run('which', 'show until gb~900104~1 wait 300 ' + FIGHTS + 'x pic which_one down x until job~900104~done wait 300 pic which_done')
run('flashing', 'show until gb~900105~1 wait 300 pic flash x pic flashing o x left x until job~900105~done')
run('search', 'show until gb~900104~1 sq pic search type rust pic search_typed key 13 until words_rust wait 500 pic search_found sq type rustxyz key 13 until words_rustxyz wait 500 pic search_nothing tri wait 900 tri wait 900 pic liked')
run('mine', 'show until gb~900102~1 wait 300 ' + RUST + 'x down x until job~900101~done wait 300 pic same r1 wait 400 pic mine_two down pic mine_second tri wait 400 pic mine_first sq pic remove left x wait 500 pic removed up up x wait 500 pic all_off o pic all_off_back o wait 200 o o gone', big=1)
run('update', 'show until gb~900102~1 wait 300 ' + RUST + 'x until job~900102~done wait 300 pic x', mods=None)
run('noanswer', 'show wait 9000 pic no_internet', mode='down')
run('nobody', 'show wait 3500 pic nobody x wait 300 o gone', hand=False)
run('by_itself', 'show until gb~900102~1 wait 300 ' + RUST + 'x until job~900102~done wait 300 pic by_itself', hand=False, env={'TM_LAUNCHER': EXE})      # no launcher is open: the game starts the hand
def spoilt():      # 120 mods whose pictures are cut, changed or lie about their size
    r = random.Random(7); l = {}; good = G.picture(3, 'PICTURE')
    for i in range(120):
        b = bytearray(good); k = i % 4
        if k == 0: b = b[:r.randrange(3, len(b))]
        elif k == 1:
            for _ in range(r.randrange(1, 60)): b[r.randrange(3, len(b))] = r.randrange(256)
        elif k == 2: at = b.find(b'\xff\xc0'); b[at + 5:at + 9] = bytes(r.randrange(256) for _ in range(4))
        else: b = bytearray(b'\x89PNG\r\n\x1a\n' + os.urandom(r.randrange(1, 9000)))
        l[1000 + i] = G.Mod(1000 + i, 'Mod %d' % i, [G.File(5000 + i, 'x.zip', G.pack({'files/levels/suburbs.psarc': b'PSAR'}))], picture=bytes(b), date=9000 - i)
    return l
run('spoilt_pictures', 'show wait 2500 ' + 'down wait 90 ' * 119 + 'wait 1500 pic spoilt_pictures', mods=spoilt() if not ONLY or 'spoilt_pictures' in ONLY else None)
print('%d wrong' % bad if bad else 'all as it should be'); sys.exit(bad)
