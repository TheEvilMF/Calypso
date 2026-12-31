# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""room.py <folder of the repository's lab> <picture of the memory of the main menu, runs/snap1/s.1> [folder for room.dll]: the page GAME ROOM out of the title's own code, with src/tm_bots.cpp, src/tm_cage_page.cpp and
src/tm_cage_words.cpp where the program has its hooks: CREATE GAME (INITIAL GAME TYPE), SETTINGS with ELECTRIC CAGE back and forth, the maps, TIME OF DAY and WEATHER, ACCEPT, the head. The film is not there: what the page tells it is written down."""
import sys, os, subprocess, shutil, ctypes as C
HERE = os.path.dirname(os.path.abspath(__file__)); LAB, SNAP = sys.argv[1], sys.argv[2]; TO = sys.argv[3] if len(sys.argv) > 3 else HERE; sys.path[:0] = [LAB + '/cars/tools']
from tables_ppc import *
T = HERE + '/../..'; SRC = [HERE + '/room.cpp', HERE + '/bench.cpp', T + '/src/tm_cage_page.cpp', T + '/src/tm_cage_words.cpp', T + '/src/tm_lock.cpp']; ALSO = [T + '/src/' + n for n in ('tm_bots.cpp', 'tm_sky_rows.cpp', 'tm_sky_rows.h', 'tm_cage_page.h', 'tm_lock.h')]
if not os.path.exists(TO + '/room.dll') or max(map(os.path.getmtime, SRC + ALSO)) > os.path.getmtime(TO + '/room.dll'):
    env = dict(l.split('=', 1) for l in subprocess.run(f'"{LAB}/../tools/env.bat" >nul && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in l)
    r = subprocess.run([shutil.which('clang-cl', path=env.get('PATH') or env['Path']), '/nologo', '/LD', '/EHsc', '/std:c++20', '/O1', '/D_CRT_SECURE_NO_WARNINGS', '/DNOMINMAX', '-Wno-everything', f'/I{HERE}/../pointer', f'/I{T}/src', f'/I{T}/../ps3recomp/libs/video', *SRC, f'/Fo{TO}/', f'/Fe{TO}/room.dll'], capture_output=True, text=True, env=env)
    if r.returncode: print(r.stdout[-3000:], r.stderr[-2000:]); sys.exit(1)
m = Mem(SNAP); d = C.CDLL(TO + '/room.dll'); bad = 0; stopped = []
class Skip(dict):      # a function of the console's own libraries: 0
    def get(s, a): h = dict.get(s, a); return (lambda c: 0) if h is None and e32(a) == 0x39800000 else h
skip = Skip()
def cpu(sp): c = CPU(m); c.skip = skip; c.max = 4000000; c.reset(); c.g[1] = sp; c.lr = 0xDEAD0000; c.pc = 0; return c
def go(c, fn):
    try: c.run(fn)
    except Stop as e: stopped.append('%X: %s' % (fn, e))
    return c.g[3] & M32
def title(fn, g, f):      # one of the title's functions, called from a hook
    c = cpu(g[1]); c.g[3:9] = [g[i] for i in range(3, 9)]; c.f[1], c.f[2] = f[1], f[2]
    if fn in skip and not d.bench_has(fn): return (skip[fn](c) or 0) & M32
    return go(c, fn)
RD = C.CFUNCTYPE(C.c_uint64, C.c_uint32, C.c_int)(lambda a, n: int.from_bytes(m.rd(a, n), 'big')); WR = C.CFUNCTYPE(None, C.c_uint32, C.c_int, C.c_uint64)(lambda a, n, v: m.wr(a, (v & ((1 << 8 * n) - 1)).to_bytes(n, 'big')))
CA = C.CFUNCTYPE(C.c_uint32, C.c_uint32, C.POINTER(C.c_uint64), C.POINTER(C.c_double))(title); d.bench_set(RD, WR, CA); d.room_set(); d.bench_run.restype = C.c_uint32
def right(what, ok):
    global bad; bad += not ok; print('  %s %s' % ('ok   ' if ok else 'WRONG', what))
s = lambda a: m.cstr(a, 120); w = lambda a: m.wstr(a, 200)
lines, texts = {}, {}
skip[0x5E4494] = lambda c: (lines.__setitem__((s(c.g[7] & M32), c.g[4] & 255), (w(c.g[5] & M32), w(c.g[6] & M32))), 0)[1]; skip[0x5E41F8] = skip[0x5E4494]
skip[0x5DEBC8] = lambda c: (texts.__setitem__(s(c.g[4] & M32) + '.' + s(c.g[5] & M32), w(c.g[6] & M32)), 0)[1]
skip[0x5DE72C] = lambda c: (texts.__setitem__(s(c.g[4] & M32), w(c.g[5] & M32)), 0)[1]; skip[0x5E1874] = skip[0x5DEBC8]
FILM, FT = 0xD0060000, 0xD0060100
for k in range(0, 0x100, 4): m.w32(FT + k, FT + 0x200 + k * 2); m.w32(FT + 0x200 + k * 2, 0x0F000000 + 16 * k); m.w32(FT + 0x204 + k * 2, TOC); skip[0x0F000000 + 16 * k] = lambda c: 0
m.w32(FILM, FT)
for a in (0x5E34A4, 0x5E2474, 0x5E3D20, 0x5E5868, 0x5E30CC, 0x5E15C0, 0x5E19D4, 0x5E1CA8, 0x5E49D8, 0x5EEFAC, 0x993E24, 0x606170, 0x62BB54, 0x5E5CF8, 0x5E5EF8, 0x65F298, 0x62372C, 0x5DDBDC, 0x5E4FC0, 0x5E2E80, 0x5E4540, 0x5E2FAC, 0x5E112C, 0x5E1B38, 0x5E5AF8, 0x425A34, 0x5E4624, 0x5E46D0, 0x5E51CC): skip[a] = lambda c: 0
at_heap = [0xD1000000]
def heap(c):
    n, al = c.g[4] & M32, max(16, c.g[5] & M32); a = at_heap[0] + al - 1 & ~(al - 1); at_heap[0] = a + n; m.wr(a, bytes(n)); return a
skip[0x4ED728] = heap; skip[0x5CDC68] = skip[0x5CDE34] = skip[0x5CDD50] = lambda c: 0; skip[0x5C2770] = lambda c: (c.f.__setitem__(1, 0.0), 0)[1]; skip[0x5C2718] = skip[0x5C2770]
skip[0x2543E8] = lambda c: 1; skip[0x25773C] = lambda c: 1; skip[0x2545D4] = lambda c: 0      # the host, and a room without the console's own service
def hook_list(c):      # tm_pc_options.cpp
    q = cpu(c.g[1] - 0x400); q.g[3:9] = c.g[3:9]
    if q.g[4] == 47: q.g[4] = 53
    del skip[0x5F10B0]; go(q, 0x5F10B0); skip[0x5F10B0] = hook_list; return q.g[3]
skip[0x5F10B0] = hook_list; d.room_text.restype = C.c_uint32
def hook_text(c):      # tm_newcars_menu.cpp
    if s(c.g[3] & M32) == 'trans' and (t := d.room_text(c.pc + 4, c.g[4] & M32)): return t
    del skip[0x35AE68]; q = cpu(c.g[1] - 0x400); q.g[3:9] = c.g[3:9]; go(q, 0x35AE68); skip[0x35AE68] = hook_text; return q.g[3]
skip[0x35AE68] = hook_text
for a in (0x433E50, 0x4478FC, 0x43B900, 0x44D0A4, 0x44F87C, 0x4488EC, 0x43D908): skip[a] = lambda c, a=a: d.bench_run(a, (c.g[1] - 0x1000) & ~15 & M32, c.g[3] & M32, c.g[4] & M32, c.pc + 4)
UI = m.u32(0xF52408)
def run(fn, *g):
    c = cpu(0xD007F000)
    for i, v in enumerate(g): c.g[3 + i] = v
    if fn in skip: return skip[fn](c)
    return go(c, fn)
size = 0x2FA4; page = at_heap[0]; at_heap[0] += size + 15 & ~15; old = m.u32(UI + 0x3A88); m.wr(page, bytes(size))
m.w32(0x156CF08, 1); m.w32(0x156CF08 + 0, 1)
run(0x4367B0, page, m.u32(old + 0xC), 0x46000000, 0x14E6624); m.w32(UI + 0x3A88, page); m.w32(page + 0x58, FILM); lst = m.u32(page + 0x23C)
P = '_pane_unrankedSettings'; box = lambda o: m.u32(page + o); val = lambda o: m.u8(box(o) + 0x30); line = lambda i: lines.get((P, i))
item = lambda l, i: run(0x5D8C24, l + 4, i); off = lambda l, i: bool(run(0x5CE198, item(l, i), 4) & 255); choose = lambda o, v: run(0x5F1DB8, box(o), v)
print('the page is built; the title broke off in: %s' % (stopped or 'nothing')); stopped.clear()
right('SETTINGS has %d rows (the title: %d)' % (m.u8(lst + 0x20), m.u8(m.u32(old + 0x23C) + 0x20)), m.u8(lst + 0x20) == 53)
right('the last ones: %s' % [line(i) for i in range(47, 53)], [line(i)[0] for i in range(49, 53)] == ['BALANCE', 'TIME OF DAY', 'WEATHER', 'LOCK VEHICLE & SIDEARM'])
name = lambda b, i: w(m.u32(m.u32(m.u32(b + 0x1C) + 4 * i) + 0x24))
for what, o in (('INITIAL GAME TYPE', 0x380), ('GAME TYPE', 0x488)): b = box(o); v = [(name(b, i), 'off' if off(b, i) else '') for i in range(m.u8(b + 0x20))]; right('%s: %s' % (what, ', '.join(n + (' (%s)' % f if f else '') for n, f in v)), v[7] == ('ELECTRIC CAGE', ''))
def frame():
    run(0x4494F0, page); run(0x44F87C, page); run(0x439FD0, page); run(0x43D908, page)
m.w32(page + 0xE4, 2)      # SETTINGS is the page's part that is seen; 0: CREATE GAME
def maps(): b = box(0x528); return [name(b, i) for i in range(m.u8(b + 0x20)) if not off(b, i)]
def say(what): print('        %-28s %s | map %s | variation %s%s | room: type %d map %d cage %d' % (what, (line(0) or ('', '?'))[1], name(box(0x528), val(0x528)), name(box(0x530), val(0x530)), ' (row off)' if off(lst, 0x15) else '', m.u8(0x16519D5), m.u8(0x16519D7), d.room_cage()))
print('SETTINGS'); m.w8(0x16519D5, 0); m.w8(0x16519D7, 2); m.w8(0x1651A0E, 0); run(0x43B900, page); frame(); frame(); before = maps(); say('as it was'); print('        broke off in: %s' % (stopped or 'nothing')); stopped.clear(); first = (line(0), val(0x528), off(lst, 0x15))
m.w8(lst + 0x30, 0); choose(0x488, 7); frame(); frame(); say('GAME TYPE to the left'); right('it says ELECTRIC CAGE', (line(0) or ('', ''))[1] == 'ELECTRIC CAGE'); right('the maps: %s' % maps(), len(maps()) == 2 and val(0x528) in (4, 7)); right('MAP VARIATION is not there', off(lst, 0x15))
right('nothing is sent before ACCEPT', d.room_cage() == 0); choose(0x528, 7); frame(); say('the other map'); right('it stays', val(0x528) == 7 and val(0x488) == 7)
print('        hint: %r' % texts.get(P + '.hint_long'))
choose(0x488, 0); frame(); frame(); say('back to DEATH MATCH'); right('all maps again, MAP VARIATION is back', maps() == before and not off(lst, 0x15))
choose(0x488, 7); frame(); frame(); run(0x44D0A4, page); say('ACCEPT with the cage'); right('the room has a cage on map %d; type on the wire 0' % m.u8(0x16519D7), d.room_cage() == 1 and m.u8(0x16519D5) == 0 and m.u8(0x16519D7) in (4, 7) and m.u8(0x1651A0E) == 0)
frame(); print('        head: %s' % {k: v for k, v in texts.items() if k.startswith('_gameRoom.') and k.split('.')[1] in ('typeTxt', 'levelTxt')})
run(0x43B900, page); frame(); frame(); say('SETTINGS opened again'); right('ELECTRIC CAGE stands there', val(0x488) == 7 and line(0)[1] == 'ELECTRIC CAGE')
def turn(by):      # as the buttons do it: they are asked right behind the page's look at the rows (seen in the running game: the row could not be turned away from ELECTRIC CAGE)
    run(0x4494F0, page); choose(0x488, (val(0x488) + by) % 8); run(0x44F87C, page); run(0x439FD0, page); run(0x43D908, page); frame(); frame(); return line(0)[1]
for by, to in ((1, 'DEATH MATCH'), (-1, 'NUKE')):
    got = turn(by); say('one step ' + ('right' if by > 0 else 'left')); right('%s, all maps, hint %r' % (got, (texts.get(P + '.hint_long') or '')[:40]), got == to and maps() == before and 'Electric' not in (texts.get(P + '.hint_long') or '')); got = turn(-by); right('and back: %s' % got, got == 'ELECTRIC CAGE' and val(0x488) == 7 and len(maps()) == 2)
print('PAST ELECTRIC CAGE WITHOUT APPLY')
for was, by, on, to in ((1, -1, -1, 'NUKE'), (1, 1, 1, 'DEATH MATCH'), (7, 1, 1, 'DEATH MATCH'), (1, -1, 1, 'DEATH MATCH'), (7, -1, 1, 'DEATH MATCH'), (4, -1, 1, 'DEATH MATCH'), (4, 1, -1, 'NUKE')):      # NUKE has no parts: the title itself lets go of it there
    choose(0x488, 6 if by > 0 else 0); frame(); frame(); choose(0x528, was); frame(); frame(); can = [i for i in range(1, 8) if not off(box(0x530), i)]; part = can[-1] if can and by < 0 else 0; choose(0x530, part); frame(); frame(); have = (val(0x528), val(0x530))
    got = turn(by); say('map %d, part %d: %s' % (*have, got)); right('ELECTRIC CAGE has a map of its own', got == 'ELECTRIC CAGE' and val(0x528) in (4, 7) and val(0x530) == 0); choose(0x528, 7 if val(0x528) == 4 else 4); frame()
    got = turn(on); say('and on: %s' % got); right('%s with the map (and its part) from before' % got, got == to and val(0x528) == have[0] and val(0x530) == (0 if by > 0 or on < 0 else have[1])); frame(); frame(); right('it stays', val(0x528) == have[0])
run(0x43B900, page); frame(); frame(); choose(0x488, 7); frame(); frame(); run(0x44D0A4, page); at = val(0x528); frame(); turn(1); right('after APPLY the map is the one of the cage: %s' % name(box(0x528), val(0x528)), val(0x528) == at); choose(0x488, 7); frame(); run(0x44D0A4, page); run(0x43B900, page); frame()
print('TIME OF DAY AND WEATHER'); B = [m.u32(m.u32(item(lst, 50 + r) + 0x18) + 4) - 4 for r in (0, 1)]
for r in (0, 1):
    got = []
    for i in range(m.u8(B[r] + 0x20)): run(0x5F1DB8, B[r], i); frame(); got.append(line(50 + r)[1])
    right('%s: %s' % (line(50 + r)[0], ', '.join(got)), got == (['AS MADE', 'DAY', 'NIGHT'], ['AS MADE', 'CLEAR', 'RAIN', 'FOG', 'SNOW'])[r])
    m.w8(lst + 0x30, 50 + r); frame(); right('its hint: %r' % texts.get(P + '.hint_long'), (texts.get(P + '.hint_long') or '').startswith(('Time of Day', 'Weather')[r]))
run(0x5F1DB8, B[0], 2); run(0x5F1DB8, B[1], 2); right('nothing is sent before ACCEPT', d.room_sky() == 0); run(0x44D0A4, page); right('ACCEPT: night, rain (%02X), the cage stays (%d)' % (d.room_sky(), d.room_cage()), d.room_sky() == 0x22 and d.room_cage() == 1)
frame(); frame(); print('        head: %r' % {k: v for k, v in texts.items() if k.startswith('_gameRoom.') and k.split('.')[1] in ('typeTxt', 'levelTxt')})
d.room_put(1, 0x24 << 1 & 0x71 | 0x41); run(0x43B900, page); frame(); right('the room has another choice (as for a new host): %s, %s' % (line(50)[1], line(51)[1]), (line(50)[1], line(51)[1]) == ('DAY', 'SNOW'))
d.room_put(1, 0); run(0x43B900, page); frame(); frame(); print('        head, as made: %r' % {k: v for k, v in texts.items() if k.startswith('_gameRoom.') and k.split('.')[1] in ('typeTxt', 'levelTxt')})
choose(0x488, 3); frame(); run(0x44D0A4, page); say('ACCEPT with another type'); right('no cage any more, type 3', d.room_cage() == 0 and m.u8(0x16519D5) == 3)
print('WHERE THE ROWS STAND')      # the title's own 0x0044F338, with the number of rows of our game file (tools/post_lift.py), and place_rows behind it
film, hid = {}, {}; cl = lambda n: film.setdefault(n, [0, 0, 0]); num = lambda n: int(n[4:])
old_skip = {a: skip.pop(a) for a in (0x5E2FAC, 0x5E51A8, 0x5E463C) if a in skip}
skip[0x5E2FAC] = lambda c: (cl(s(c.g[5] & M32)).__setitem__(2, c.g[6] & 255), 0)[1]; skip[0x5E463C] = lambda c: (hid.__setitem__(c.g[4] & 255, not c.g[5] & 255), 0)[1]
def xy(c): q = cl(s(c.g[4] & M32)); q[0], q[1] = c.f[1], c.f[2]; right('the line %s is asked for in %r' % (s(c.g[4] & M32), s(c.g[7] & M32)), False) if s(c.g[7] & M32) != s(page + 0x128) else None; return 0
skip[0x5E51A8] = xy
for a, r in ((0x44F3D4, 26), (0x43B0F8, 30)): m.w32(a, 0x38000032 | r << 21)
m.w32(page + 0x164, 1); m.w32(0x17C7510, 0); m.w32(0x17C7514, 9); most = m.u32(0xF52888); ours = len(sys.argv) < 5      # a fourth word: without our part, as it was
def look(at):
    m.w8(lst + 0x30, at); run(0x44F338, page)
    if ours: d.room_place(page, 0xD007C000)
    seen = sorted((f[1], num(n)) for n, f in film.items() if n.startswith('line') and f[2] and not hid.get(num(n), True)); return [i for y, i in seen], [y for y, i in seen]
use = [i for i in range(53) if not off(lst, i)]; wrong = []
for way in (use, use[::-1], [0, 52, 0, 50, 49, 48, 52, 47, 4, 51]):
    for at in way:
        got, ys = look(at); k = use.index(got[0]) if got else 0; under = [i for i in use if i not in got and film.get('line%d' % i, [0, 0, 0])[2] and i >= 50]
        if at not in got or got != use[k:k + most] or ys != [175.0 + 37 * j for j in range(len(ys))] or film['arrow_up'][2] != (k > 0) or film['arrow_down'][2] != (k + most < len(use)) or under or not 0 <= (m.u32(0x17C7510) ^ 1 << 31) - (1 << 31) <= len(use) - most: wrong.append((at, got, film['arrow_up'][2], film['arrow_down'][2], under))
right('the cursor walks through %d rows, down, up and in leaps, is always seen, %d rows one under the other, the arrows are right%s' % (len(use), most, ''.join('\n        the cursor on %d: %s, arrows %d %d, under the mouse %s' % q for q in wrong[:6])), not wrong)
got, _ = look(52); print('        at the end: %s' % ', '.join((line(i) or ('?', ''))[0] for i in got)); look(0); m.w32(page + 0x164, 0)
for a in (0x5E2FAC, 0x5E51A8, 0x5E463C): del skip[a]
skip.update(old_skip)
print('LOCK VEHICLE & SIDEARM'); K = m.u32(m.u32(item(lst, 52) + 0x18) + 4) - 4; m.w32(0x15F8208, 1); m.w32(0x156CF24, 3); LW, TI = '_gameRoom.lockWords', '_pane_carsel.Title'; title_was = texts.get(TI)
right('off at first: %s' % (line(52),), line(52) == ('LOCK VEHICLE & SIDEARM', 'OFF') and d.room_lock() == 0); frame(); right('and nothing is said: %r, %r' % (texts.get(LW), texts.get(TI)), not texts.get(LW) and texts.get(TI) == title_was)
run(0x5F1DB8, K, 1); frame(); right('turned: %s' % line(52)[1], line(52)[1] == 'ON'); m.w8(lst + 0x30, 52); frame(); right('its hint: %r' % texts.get(P + '.hint_long'), (texts.get(P + '.hint_long') or '').startswith('Lock Vehicle')); right('nothing is sent before ACCEPT', d.room_lock() == 0)
run(0x44D0A4, page); frame(); right('ACCEPT: the room has it; beside the tabs %r, over the vehicles %r' % (texts.get(LW), texts.get(TI)), d.room_lock() == 1 and texts.get(LW) == 'VEHICLE & SIDEARM LOCK' and texts.get(TI) == 'PICK ONE FOR THE WHOLE MATCH')
run(0x5F1DB8, K, 0); run(0x43B900, page); frame(); right('SETTINGS opened again: %s' % line(52)[1], line(52)[1] == 'ON'); run(0x5F1DB8, K, 0); run(0x44D0A4, page); frame(); right('off again: %r, %r' % (texts.get(LW), texts.get(TI)), d.room_lock() == 0 and texts.get(LW) == '' and texts.get(TI) == title_was)
print('CREATE GAME'); m.w32(page + 0xE4, 0); create = lambda: (run(0x43D408, page), run(0x44F87C, page), run(0x439FD0, page), run(0x43D908, page), lines.get(('_pane_roomSettings', 4), ('', '?'))[1])[-1]
d.room_put(0, 0); choose(0x380, 7); got = create(); say('INITIAL GAME TYPE'); right('the line says %s' % got, got == 'ELECTRIC CAGE'); right('ELECTRIC CAGE: the room that is made has it, map %d' % m.u8(0x16519D7), d.room_cage() == 1 and m.u8(0x16519D7) in (4, 7) and m.u8(0x16519D5) == 0)
frame(); print('        head: %r' % {k: v for k, v in texts.items() if k.startswith('_gameRoom.') and k.split('.')[1] in ('typeTxt', 'levelTxt')})
for g in range(7): choose(0x380, g); got = create(); right('the line says %s, the head %s: type %d, no cage' % (got, texts.get('_gameRoom.typeTxt'), m.u8(0x16519D5)), d.room_cage() == 0 and m.u8(0x16519D5) == g and got == name(box(0x380), g))
print('THE MAP\'S NAME WITH THE WEATHER, head and list')
for i in range(21):
    a = run(0x13EDE4, i); got = []
    for most in (126, 133): d.bench_words(0xD0070000, a, 0x22, most); got.append(w(0xD0070000))
    d.bench_words(0xD0070000, a, 0, 126); right('%-26s %s' % (w(a), ' | '.join(g.replace('\n', ' / ') for g in got)), w(0xD0070000) == w(a) and all(g.endswith('\nNight, Rain') and len(g) > 15 for g in got))
print('        broke off in: %s' % (stopped or 'nothing')); print('ALL RIGHT' if not bad else 'WRONG: %d' % bad); sys.exit(bool(bad))
