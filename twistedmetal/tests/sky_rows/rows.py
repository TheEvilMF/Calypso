# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""rows.py <folder of the repository's lab> <picture of the memory of the main menu, runs/snap1/s.1> [folder for bench.dll]: the title's own code builds GAME SETUP for one, two and four players anew, with src/tm_sky_rows.cpp
where the program has its hooks (tm_pc_options.cpp 005F10B0, tm_newcars_menu.cpp 0035AE68, the page's five functions); then the cursor walks, values change, ACCEPT, DEFAULT, BACK. The film is not there: what the page tells it is written down."""
import sys, os, subprocess, shutil, struct, ctypes as C
HERE = os.path.dirname(os.path.abspath(__file__)); LAB, SNAP = sys.argv[1], sys.argv[2]; TO = sys.argv[3] if len(sys.argv) > 3 else HERE; sys.path[:0] = [LAB + '/cars/tools']
from tables_ppc import *
if not os.path.exists(TO + '/bench.dll') or max(os.path.getmtime(p) for p in (HERE + '/bench.cpp', HERE + '/../../src/tm_sky_rows.cpp', HERE + '/../../src/tm_sky_rows.h')) > os.path.getmtime(TO + '/bench.dll'):
    env = dict(l.split('=', 1) for l in subprocess.run(f'"{LAB}/../tools/env.bat" >nul && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in l)
    r = subprocess.run([shutil.which('clang-cl', path=env.get('PATH') or env['Path']), '/nologo', '/LD', '/EHsc', '/std:c++20', '/O1', '/D_CRT_SECURE_NO_WARNINGS', '/DNOMINMAX', '-Wno-everything', f'/I{HERE}/../pointer', f'/I{HERE}/../../../ps3recomp/libs/video', f'{HERE}/bench.cpp', f'/Fo{TO}/bench.obj', f'/Fe{TO}/bench.dll'], capture_output=True, text=True, env=env)
    if r.returncode: print(r.stdout[-3000:], r.stderr[-2000:]); sys.exit(1)
m = Mem(SNAP); d = C.CDLL(TO + '/bench.dll'); pressed, bad = [None], 0
class Skip(dict):      # a function of the console's own libraries: 0
    def get(s, a): h = dict.get(s, a); return (lambda c: 0) if h is None and e32(a) == 0x39800000 else h
skip = Skip()
def cpu(sp): c = CPU(m); c.skip = skip; c.max = 6000000; c.reset(); c.g[1] = sp; c.lr = 0xDEAD0000; c.pc = 0; return c
def title(fn, g, f):      # one of the title's functions, called from a hook
    c = cpu(g[1]); c.g[3:9] = [g[i] for i in range(3, 9)]; c.f[1], c.f[2] = f[1], f[2]
    if fn in skip and not d.bench_has(fn): r = skip[fn](c); return (r or 0) & M32
    c.run(fn); return c.g[3] & M32
RD = C.CFUNCTYPE(C.c_uint64, C.c_uint32, C.c_int)(lambda a, n: int.from_bytes(m.rd(a, n), 'big')); WR = C.CFUNCTYPE(None, C.c_uint32, C.c_int, C.c_uint64)(lambda a, n, v: m.wr(a, (v & ((1 << 8 * n) - 1)).to_bytes(n, 'big')))
CA = C.CFUNCTYPE(C.c_uint32, C.c_uint32, C.POINTER(C.c_uint64), C.POINTER(C.c_double))(title); d.bench_set(RD, WR, CA)
for f in (d.bench_more, d.bench_run): f.restype = C.c_uint32
def right(what, ok):
    global bad; bad += not ok; print('  %s %s' % ('ok   ' if ok else 'WRONG', what))
# ---- the film: what is told to it ----
film, rows, texts, hidden = {}, {}, {}, {}; s = lambda a: m.cstr(a, 120); w = lambda a: m.wstr(a, 160)
FILM, FT = 0xD0060000, 0xD0060100
for k in range(0, 0x100, 4): m.w32(FT + k, FT + 0x200 + k * 2); m.w32(FT + 0x200 + k * 2, 0x0F000000 + 16 * k); m.w32(FT + 0x204 + k * 2, TOC); skip[0x0F000000 + 16 * k] = lambda c: 0
m.w32(FILM, FT)
def at(c): film.setdefault(s(c.g[4] & M32), [0, 0, 0])[:2] = [c.f[1], c.f[2]]; return 0
def seen(c): film.setdefault(s(c.g[4] & M32), [0, 0, 0])[2] = c.g[5] & 1; return 0
skip[0x5E4FC0], skip[0x5E2E80] = at, seen
skip[0x5E4540] = lambda c: (hidden.__setitem__(c.g[4] & 255, not c.g[5] & 1), 0)[1]
skip[0x5E43FC] = lambda c: (rows.__setitem__(c.g[4] & 255, (w(c.g[5] & M32), w(c.g[6] & M32))), 0)[1]; skip[0x5E3E94] = skip[0x5E43FC]
skip[0x5DE72C] = lambda c: (texts.__setitem__(s(c.g[4] & M32), w(c.g[5] & M32)), 0)[1]
for a in (0x5E34A4, 0x5E2474, 0x5E3D20, 0x5E5868, 0x5E30CC, 0x5DEBC8, 0x5E15C0, 0x5E19D4, 0x5E1CA8, 0x5E49D8, 0x5EEFAC, 0x993E24, 0x606170, 0x62BB54, 0x5E5CF8, 0x5E5EF8, 0x65F298, 0x62372C, 0x5DDBDC): skip[a] = lambda c: 0
at_heap = [0xD1000000]
def heap(c):
    n, al = c.g[4] & M32, max(16, c.g[5] & M32); a = at_heap[0] + al - 1 & ~(al - 1); at_heap[0] = a + n; m.wr(a, bytes(n)); return a
skip[0x4ED728] = heap; skip[0xC1D82C] = lambda c: 0      # copies the title makes at ACCEPT
skip[0x5CDC68] = lambda c: int(pressed[0] == (c.g[4] & M32)); skip[0x5CDE34] = skip[0x5CDD50] = lambda c: 0
went = []; skip[0x5CC630] = lambda c: (went.append(c.g[4] & M32), 0)[1]
# ---- the hooks ----
def hook_list(c):      # tm_pc_options.cpp
    more = d.bench_more((c.pc + 4) & M32, c.g[3] & M32, (c.g[1] - 0x800) & ~15 & M32); q = cpu(c.g[1] - 0x400); q.g[3:9] = c.g[3:9]; q.g[4] += more; del skip[0x5F10B0]; q.run(0x5F10B0); skip[0x5F10B0] = hook_list; return q.g[3]
SITES = {0x3EDF68: 0, 0x3F2CC8: 1, 0x3F93B8: 2}
def hook_text(c):      # tm_newcars_menu.cpp
    if c.pc + 4 in SITES and not c.g[4] & M32: d.bench_build(c.pc + 4, (c.g[1] - 0x800) & ~15 & M32)
    del skip[0x35AE68]; q = cpu(c.g[1] - 0x400); q.g[3:9] = c.g[3:9]; q.run(0x35AE68); skip[0x35AE68] = hook_text; return q.g[3]
skip[0x5F10B0], skip[0x35AE68] = hook_list, hook_text
skip[0x9B32E0] = lambda c: d.bench_run(0x9B32E0, (c.g[1] - 0x800) & ~15 & M32, c.g[3] & M32, c.g[4] & M32, 0) if d.bench_has(0x9B32E0) else None      # each page's first own function
UI = m.u32(0xF52408); FONT = None
def run(fn, *g):
    if d.bench_has(fn): return d.bench_run(fn, 0xD007F000, *(list(g) + [0, 0])[:2], 0)
    c = cpu(0xD007F000)
    for i, v in enumerate(g): c.g[3 + i] = v
    try: c.run(fn)
    except Stop: print('        at %X, from %X' % (c.pc, c.lr)); raise
    return c.g[3] & M32
PAGES = (('ONE PLAYER', 0x3EDFE4, 0x3B64, 0x244, 0x1F4, 8, 2, 0xF5264C, (0x3EEEB0, 0x3EE0B0, 0x3EF350, 0x3EF420, 0x3EF490), 0x3B60),
         ('TWO PLAYERS', 0x3F2D44, 0x3B68, 0x400, 0x2F4, 17, 1, 0xF52654, (0x3F49B0, 0x3F30B0, 0x3F4F9C, 0x3F5108, 0x3F5178), 0x3AC4),
         ('THREE AND FOUR PLAYERS', 0x3F9430, 0x3B6C, 0x400, 0x314, 21, 1, 0xF526F0, (0x3FB428, 0x3FA058, 0x3FC118, 0x3FC2E0, 0x3FC350), 0x3AC0))
for name, new, slot, size, L, n, after, shown, fn, fresh in PAGES:
    print(name); page = at_heap[0]; at_heap[0] += size + 15 & ~15; m.wr(page, bytes(size)); old = m.u32(UI + slot); film.clear(); rows.clear(); texts.clear(); hidden.clear(); d.bench_choice(0)
    # what the title hands over: the menus' book, a store, the letters' colours (it is in the old page's parts nowhere: any table will do)
    m.w32(0xD0062000, 0); run(new, page, m.u32(old + 0xC), 0x46000000, 0x14E6624); m.w32(UI + slot, page); lst = m.u32(page + L)
    count = m.u8(lst + 0x20); right('%d rows, the title had %d' % (count, m.u8(m.u32(old + L) + 0x20)), count == n + 2)
    order = [0]; nxt, prv = m.u32(lst + 0x3C), m.u32(lst + 0x40)
    while m.u8(nxt + order[-1]) and len(order) < 40: order.append(m.u8(nxt + order[-1]))
    want = list(range(after + 1)) + [n, n + 1] + list(range(after + 1, n)); right('DOWN goes %s' % order, order == want); right('UP goes the same way back', all(m.u8(prv + want[(i + 1) % len(want)]) == v for i, v in enumerate(want)))
    m.w32(page + 0x58, FILM); m.w32(page + 0x10, m.u32(page + 0x10)); run(fn[1], page, m.u32(UI + fresh)); right('entered anew: AS MADE', d.bench_row() == 0)
    def frame(b=None): pressed[0] = b; run(fn[0], page); pressed[0] = None
    def look():
        room = []
        for i in range(count):
            f = film.get('line%d' % i)
            if f and f[2] and not hidden.get(i, True): room.append((f[1], i))
        return [i for y, i in sorted(room)], [y for y, i in sorted(room)]
    frame(); frame(); got, ys = look(); most = m.u32(shown)
    for i in got: print('        %-22s %s' % rows.get(i, ('?', '?')) + '   at %g, %g' % tuple(film['line%d' % i][:2]))
    right('the rows stand in this order: %s' % got, got == [i for i in want if i in got] and got[:after + 3] == want[:after + 3]); right('one under the other, no gap, no two at one place, %d of at most %d' % (len(got), most), len(set(ys)) == len(ys) <= most and len({round(b - a, 2) for a, b in zip(ys, ys[1:])}) == 1)
    right('the last one stands over the words of the buttons, at %g' % ys[-1], ys[-1] <= 580.01)
    put = lambda i: m.w8(lst + 0x30, i); box = [m.u32(m.u32(m.u32(lst + 0x1C) + 4 * (n + r)) + 0x1C) for r in (0, 1)]
    for i in want:
        put(i); frame(); got, _ = look(); usable = not run(0x5CE198, run(0x5D8C24, lst + 4, i), 4) & 255
        under = [k for k in want if k not in got and film.get('line%d' % k, [0, 0, 0])[2] and not run(0x5CE198, run(0x5D8C24, lst + 4, k), 4) & 255]
        if under: right('the cursor on %d, and the mouse would find %s, which are scrolled away' % (i, under), False)
        if usable and i not in got: right('the cursor on %d, and it is not seen: %s' % (i, got), False)
    right('the cursor walks through all rows and is always seen; at the end: %s, arrow up %d, down %d' % (got[-3:], film['arrow_up'][2], film['arrow_down'][2]), film['arrow_up'][2] == (len([i for i in want if not run(0x5CE198, run(0x5D8C24, lst + 4, i), 4) & 255]) > most))
    kind = m.u32(m.u32(run(0x5D8C24, lst + 4, 0) + 0x18) + 4) - 4 if L == 0x314 else 0; longest = []      # for three and four: every GAME TYPE, how many rows, and the last one's place
    for g in range(m.u8(kind + 0x20) if kind else 0):
        put(0); m.w8(kind + 0x30, g); frame(); frame(); got, ys = look(); longest.append((rows[0][1], len(got), ys[-1])); put(want[-1]); frame(); frame()
    if kind: right('GAME TYPE, rows, the last one at: %s' % longest, max(y for *_, y in longest) <= 610); m.w8(kind + 0x30, 0); put(0); frame()
    put(n); frame(); print('        hint: ' + repr(texts.get(m.cstr({0x1F4: 0xCC93B4, 0x2F4: 0xCC94F8, 0x314: 0xCC964C}[L]))))
    put(n + 1); frame(); print('        hint: ' + repr(texts.get(m.cstr({0x1F4: 0xCC93B4, 0x2F4: 0xCC94F8, 0x314: 0xCC964C}[L]))))
    put(0); frame(); print('        hint of the first row: ' + repr(texts.get(m.cstr({0x1F4: 0xCC93B4, 0x2F4: 0xCC94F8, 0x314: 0xCC964C}[L]))[:70]))
    def boxes(): o = m.u32(m.u32(lst + 0x1C) + 4 * n), m.u32(m.u32(lst + 0x1C) + 4 * (n + 1)); return [m.u32(m.u32(q + 0x18) + 4) - 4 for q in o]
    B = boxes(); right('the values are lists of 3 and 5: %d, %d' % tuple(m.u8(b + 0x20) for b in B), [m.u8(b + 0x20) for b in B] == [3, 5]); seen_ = []
    for h in range(3):
        m.w8(B[0] + 0x30, h); frame(); seen_.append(rows[n][1])
    for k in range(5): m.w8(B[1] + 0x30, k); frame(); seen_.append(rows[n + 1][1])
    right('the values: %s' % ' '.join(seen_), seen_ == ['AS MADE', 'DAY', 'NIGHT', 'AS MADE', 'CLEAR', 'RAIN', 'FOG', 'SNOW'])
    m.w8(B[0] + 0x30, 2); m.w8(B[1] + 0x30, 3); frame(); right('nothing is chosen before ACCEPT', d.bench_row() == 0)
    try: run(fn[2], page, 0)
    except Exception as e: print('        ACCEPT breaks off in the title:', e)
    right('ACCEPT: night, fog (%02X)' % d.bench_row(), d.bench_row() == 0x32); run(fn[1], page, 0x12345678); frame(); right('back from the match: %s, %s' % (rows[n][1], rows[n + 1][1]), (rows[n][1], rows[n + 1][1]) == ('NIGHT', 'FOG') and d.bench_row() == 0x32)
    try: run(fn[4], page, 0)
    except Exception as e: print('        DEFAULT breaks off in the title:', e)
    frame(); right('DEFAULT: %s, %s' % (rows[n][1], rows[n + 1][1]), (rows[n][1], rows[n + 1][1]) == ('AS MADE', 'AS MADE') and d.bench_row() == 0)
    d.bench_choice(0x21); run(fn[1], page, m.u32(UI + fresh)); right('entered anew: AS MADE again', d.bench_row() == 0)
print('ALL RIGHT' if not bad else 'WRONG: %d' % bad); sys.exit(bool(bad))
