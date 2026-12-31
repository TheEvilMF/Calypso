# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The page MODS inside the game for mods that bring their own program: the question, PLAY, REMOVE, in pictures and presses, with the real launcher behind it. Packages and program are our own (launcher/tests/test_programs.py). No game, no window; nothing leaves this PC.
  python -I -X utf8 bench_programs.py <mods_bench.exe> <launcher/tests> <folder of a -p:UpdateTest=1 build> <an empty folder> <folder with probe.exe and probe.dll> [names, commas] [1280x720] [ps|xbox|keys]"""
import os, shutil, subprocess, sys
BENCH, TESTS = [os.path.abspath(a) for a in sys.argv[1:3]]; more = sys.argv[6:]; ONLY = [n for n in more[0].split(',') if n] if more else []; SIZE = (more[1] if len(more) > 1 else '1280x720').split('x'); KIND = {'keys': '0', 'xbox': '1', 'ps': '2'}[more[2] if len(more) > 2 else 'xbox']
sys.argv = [sys.argv[0], *sys.argv[3:6]]; sys.path.insert(0, TESTS); import gb_fake as G, test_programs as P
from gb_fake import File, Mod, Site, pack
try: from PIL import Image
except ImportError: Image = None      # (the pictures stay .bmp)
bad = 0; PICS = os.path.join(P.TOP, 'pics'); os.makedirs(PICS, exist_ok=True)

def offer():
    Site.mods = {900101: G.show(1)[900101]}
    for i, (id, (title, zip, f, _)) in enumerate(P.SEVEN.items()): Site.mods[id] = Mod(id, title, [File(id * 10, zip, pack(f), version='1.0', date=1798300000 - i * 1000)], author='Maker %d' % (i + 1), likes=90 - i * 7, text='A package of our own for the test.', picture=G.picture(i + 1, title.upper()[:22]))
def run(name, script, before=None, after=None, version=P.OLD):
    """a player's Calypso, the launcher's hand, the page with that script"""
    global bad
    if ONLY and name not in ONLY: return
    [shutil.rmtree(os.path.join(P.TOP, name + e), True) for e in ('', '_safe')]; c = P.Here(name, version); offer()
    if before: before(c)
    c.start(); s = os.path.join(c.root, 'script.txt'); open(s, 'w').write(script); r = subprocess.run([BENCH, c.root, s, PICS, *SIZE, KIND], env=c.environ(), capture_output=True, text=True, creationflags=0x08000000, timeout=200); c.end(); wrong = r.returncode != 0
    if after and not wrong:
        try: after(c)
        except AssertionError as x: print('  after:', x); wrong = True
    for f in os.listdir(PICS):
        if Image and f.endswith('.bmp'): p = os.path.join(PICS, f); Image.open(p).convert('RGB').save(p[:-4] + '_%sx%s.png' % tuple(SIZE)); os.remove(p)
    print('%-14s %s' % (name, 'WRONG' if wrong else 'ok'), '|', r.stdout.strip().replace('\n', ' | '), flush=True); bad += wrong
    if wrong: print(r.stderr[-1200:], '\n'.join(c.log().splitlines()[-10:]))
def check(yes, what): assert yes, what
T = 764790; TO = 'down ' * (1 + sorted(P.SEVEN, reverse=True).index(T))      # the sky first, then the seven by their numbers
G.serve(0)
run('question', 'show until gb~%d~1 wait 900 pic program_list %swait 300 pic program_row x wait 200 pic program_question worst x wait 700 o gone' % (T, TO), after=lambda c: check(not os.path.exists(c.house(T)), 'BACK is chosen first, and a house is there'))
run('install', 'show until gb~%d~1 wait 900 %sx wait 300 left x until job~%d~done wait 700 pic program_installed x wait 300 pic program_later r1 wait 500 pic program_mine sq wait 300 pic program_remove left x until gb~%d~1~~0 wait 400 pic program_removed o gone' % (T, TO, T, T), after=lambda c: check(not os.path.exists(c.house(T)), 'the house is still there'))
run('play', 'show until gb~%d~1 wait 900 %sx wait 300 left x until job~%d~done wait 700 x wait 300 x wait 300 pic program_play x wait 200 pic program_goes quit?' % (T, TO, T), after=lambda c: check('the game goes for %d' % T in c.log() and 'next %d' % T in c.log(), 'the launcher was not told'))
run('at_once', 'show until gb~%d~1 wait 900 %sx wait 300 left x until job~%d~done wait 700 left x quit?' % (T, TO, T), after=lambda c: check('the game goes for %d' % T in c.log(), 'PLAY in the box that says it is installed'))
at = lambda n: 'down ' * (1 + sorted(P.SEVEN, reverse=True).index(n))
get = lambda n: 'show until gb~%d~1 wait 900 %sx wait 300 left x until job~%d~done wait 700 ' % (n, at(n), n)
names = lambda c: P.lay(c.root, {'mods/balance_names.csv': b'AXEL_HEALTH,100\n'})
run('settings', get(763403) + 'pic program_settings_box x r1 wait 500 pic program_settings x wait 300 pic program_settings_goes x quit?', before=names, after=lambda c: check('the game goes for 763403 Settings' in c.log(), 'which button'))
run('settings_play', get(763403) + 'x r1 wait 500 tri wait 300 x quit?', before=names, after=lambda c: check('the game goes for 763403' in c.log() and 'for 763403 Settings' not in c.log(), 'PLAY is on the other button as long as SETTINGS comes first'))
run('needs', get(763403) + 'pic program_needs x wait 300 pic program_needs_said o gone', before=lambda c: [os.remove(p) for p in [os.path.join(c.root, 'mods', 'balance_names.csv')] if os.path.exists(p)], after=lambda c: check('the game goes' not in c.log(), 'it goes without that'))
run('face', get(764943) + 'x r1 wait 500 pic program_face tri wait 300 x quit?', after=lambda c: check('the game goes for 764943 Face' in c.log(), 'Face'))
def renewed(c): c.start(); c.yes(763403); f = dict(P.SEVEN[763403][2]); f['engine/version.dll'] = P.D + b'2'; Site.mods[763403].files.insert(0, File(77, 'x.zip', pack(f), date=1899900000)); c.end(); names(c)
run('update', 'show until gb~ wait 900 r1 until my~763403~0~1 wait 700 pic program_update tri wait 300 pic program_update_question left x until job~763403~done wait 500 o', before=renewed, after=lambda c: check(open(c.house(763403, 'engine', 'version.dll'), 'rb').read() == P.D + b'2', 'the old one'))
run('by_hand', 'show until gb~%d~1 wait 900 %swait 400 pic program_by_hand x wait 300 pic program_by_hand_question o o gone' % (T, TO), before=lambda c: P.lay(c.root, {'engine/winmm.dll': P.D + b'old', 'mods/Tournament Mode/mod.json': b'{"name":"Tournament Mode"}'}))
def built(c): P.next_version(c, False); offer()
run('launcher', 'show until gb~%d~2~launcher wait 900 %swait 400 pic program_launcher x wait 300 o gone' % (T, TO), before=built, after=lambda c: check('page' not in c.log(), 'a page was opened'))
def no(c): os.remove(os.path.join(c.root, 'setup.json'))
run('cannot', 'show until gb~%d~2 wait 900 %spic program_cannot o gone' % (T, TO), before=no)
def flashing(c): Site.mods[765073].ratings, Site.mods[765073].warned = {'ps': 'Flashing Lights & Patterns'}, True
run('longest', 'show until prog~765073 wait 900 down down down wait 400 pic program_long_panel x wait 300 pic program_longest o wait 200 o gone', before=flashing, version='1.1.8')
print('%d wrong' % bad if bad else 'all as it should be'); sys.exit(bad)
