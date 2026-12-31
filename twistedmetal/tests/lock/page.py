# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""page.py <folder of the repository's lab> <picture of the memory in a match, runs/snap1/s.2> [folder for page.dll]: the page after a death (class 00D06910) with LOCK VEHICLE & SIDEARM: the title's own code opens it, counts and brings the
player back, src/tm_lock.cpp has its hooks where the program has them. First without the lock, then with it, the keys held in every picture. What the console and the rest of the match would do is left out."""
import sys, os, subprocess, shutil, struct, ctypes as C
HERE = os.path.dirname(os.path.abspath(__file__)); LAB, SNAP = sys.argv[1], sys.argv[2]; TO = sys.argv[3] if len(sys.argv) > 3 else HERE; sys.path[:0] = [LAB + '/cars/tools']
from tables_ppc import *
T = HERE + '/../..'; SRC = [HERE + '/page.cpp', T + '/src/tm_lock.cpp']
if not os.path.exists(TO + '/page.dll') or max(map(os.path.getmtime, SRC)) > os.path.getmtime(TO + '/page.dll'):
    env = dict(l.split('=', 1) for l in subprocess.run(f'"{LAB}/../tools/env.bat" >nul && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in l)
    r = subprocess.run([shutil.which('clang-cl', path=env.get('PATH') or env['Path']), '/nologo', '/LD', '/EHsc', '/std:c++20', '/O1', '/D_CRT_SECURE_NO_WARNINGS', '/DNOMINMAX', '-Wno-everything', f'/I{HERE}/../pointer', f'/I{T}/src', SRC[0], f'/Fo{TO}/', f'/Fe{TO}/page.dll'], env=env, capture_output=True, text=True)
    if r.returncode: print(r.stdout[-3000:], r.stderr[-2000:]); sys.exit(1)
m = Mem(SNAP); d = C.CDLL(TO + '/page.dll'); bad = 0; stopped = []; d.bench_run.restype = C.c_uint32
skip = {}
def cpu(sp): c = CPU(m); c.skip = skip; c.max = 3000000; c.reset(); c.g[1] = sp; c.lr = 0xDEAD0000; c.pc = 0; return c
def go(c, fn):
    try: c.run(fn)
    except Stop as e: stopped.append('%X: %s' % (fn, e))
    return c.g[3] & M32
def title(fn, g, f):
    c = cpu(g[1]); c.g[3:9] = [g[i] for i in range(3, 9)]; c.f[1], c.f[2] = f[1], f[2]
    if fn in skip and not d.bench_has(fn): return (skip[fn](c) or 0) & M32
    if fn in (0x2C766C, 0x2C5EF0): return 0      # the match itself
    return go(c, fn)
RD = C.CFUNCTYPE(C.c_uint64, C.c_uint32, C.c_int)(lambda a, n: int.from_bytes(m.rd(a, n), 'big')); WR = C.CFUNCTYPE(None, C.c_uint32, C.c_int, C.c_uint64)(lambda a, n, v: m.wr(a, (v & ((1 << 8 * n) - 1)).to_bytes(n, 'big')))
CA = C.CFUNCTYPE(C.c_uint32, C.c_uint32, C.POINTER(C.c_uint64), C.POINTER(C.c_double))(title); d.bench_set(RD, WR, CA)
def right(what, ok):
    global bad; bad += not ok; print('  %s %s' % ('ok   ' if ok else 'WRONG', what))
s8 = lambda a: m.u8(a) - (m.u8(a) >> 7 << 8); wf = lambda a, v: m.wr(a, struct.pack('>f', v)); rf = lambda a: struct.unpack('>f', m.rd(a, 4))[0]
page, P = m.u32(m.u32(0xF52C18) + 0x3980) if m.u32(0xF52C18) else m.u32(m.u32(0xF52D94) + 0x393C), m.u32(0x1695300); TABLE = m.u32(page); print('page %08X of class %08X, his record %08X: vehicle %d (has %d), sidearm %d, state %d' % (page, TABLE, P, m.u32(P + 0x124), m.u32(P + 0x138), m.u8(P + 0x17C) & 15, m.u32(P + 0x170)))
code = lambda o: m.u32(m.u32(TABLE + o)); print('its functions:', ' '.join('+%X %08X' % (o, code(o)) for o in (0, 0xC, 0x1C, 0x20, 0x38)))
sounds = {}; S = m.u32(m.u32(0xF58BBC))
for o in range(0, 0x60, 4):
    if (f := m.u32(S + o)) and m.u32(f): skip.setdefault(m.u32(f), lambda c, o=o: (sounds.__setitem__(o, sounds.get(o, 0) + 1), 0)[1])
held = set()
def key(c): c.f[1] = 1.0 if c.g[4] & M32 in held else 0.0; return 0
skip[0x5C2770] = key; skip[0x5DDBDC] = lambda c: 0
for a in (0x993E24, 0x9953B8, 0x45D6F4, 0x5CC0BC, 0x26C1B8, 0x26CF3C, 0xD8D10, 0x19372C, 0x4B208, 0x4C6E78, 0x18E634, 0x271020, 0x425A34): skip[a] = lambda c: 0
skip[0x5460B0] = lambda c: c.g[5]; skip[0x2543E8] = lambda c: 1
def run(fn, r3=0):
    if d.bench_has(fn): return d.bench_run(fn, 0xD007F000, r3, 0)
    c = cpu(0xD007F000); c.g[3] = r3; return go(c, fn)
def hooks_inside():      # the update calls the page's function BACK through its table
    skip[0x46E948] = lambda c: d.bench_run(0x46E948, (c.g[1] - 0x1000) & ~15 & M32, c.g[3] & M32, 0)
row = lambda o: s8(m.u32(page + o) + 0x30); text = lambda o: m.wstr(m.u32(m.u32(page + o) + 0x24), 60); item = lambda g, i: go_item(g, i)
def go_item(g, i): c = cpu(0xD007F000); c.g[3], c.g[4] = g, i; return go(c, 0x5D8C24)
def off(it): c = cpu(0xD007F000); c.g[3], c.g[4] = it, 4; return bool(go(c, 0x5CE198) & 255)
def life(fps, hold, keys=(), after=None):
    """one death: seconds until the title gives him his car; the keys are down for <hold> seconds of every half second"""
    held.clear(); wf(0x17DFD88, 1.0 / fps); wf(0x17DFD94, 1.0); wf(0x17DFD80 + 0x60, 0.0); m.w8(P + 0x17B, m.u8(P + 0x17B) & 0x7F); run(0x46D05C, page); n = 0; seen = None
    while n < 40 * fps and not m.u8(P + 0x17B) & 0x80:
        n += 1; d.page_frame(int(1000 / fps), -1); held.clear(); held.update(keys if n / fps % 0.5 < hold else ()); run(0x46D920, page); seen = seen or (n > 3 and dict(car=row(0xF0) + 900, gun=row(0x11C), says=(text(0xA8), text(0xE4), text(0x110)), rows=[off(go_item(m.u32(page + 0xDC) + 4, i)) for i in (0, 1)] + [off(go_item(m.u32(page + 0x80), 12))], arrows=[off(go_item(m.u32(page + o), i)) for o in (0xE0, 0x10C) for i in (2, 3)], input=m.u32(page + 4), counts=m.u8(page + 0x128), left=round(rf(page + 0x124), 2)))
        if after: after(n)
    return n / fps, seen
m.w8(0x16519D5, 0); m.w8(0x16519D6, 0); m.w8(0x1651A11, 5); m.w32(0x15F8208, 1); m.w32(0x156CF08, 1); m.w32(0x156CF24, 3); m.w32(0x16084C0, 2); m.w32(0x1651A1C, 0x1234)
CAR, GUN = m.u32(P + 0x124), m.u8(P + 0x17C) & 15; KEYS = (0x1000, 0x8000, 0x80, 0x20, 0x10, 0x40)
d.page_frame(16, 0); d.page_frame(16, 0); hooks_inside()
print('WITHOUT THE LOCK'); m.w32(0x16084C0, 9); run(0x2C766C); run(0x2C5EF0); t, a = life(60, 0); print('        ', t, a); right('back after %.2f s, nothing locked' % t, 4.9 < t < 5.2 and a['input'] and not any(a['rows'] + a['arrows'])); before = a['says']
print('        broke off in: %s' % (stopped or 'nothing')); stopped.clear()
def picks(n):      # left on the stick a few times, then cross
    if n in (30, 34, 38): m.w8(m.u32(page + 0xF0) + 0x30, (row(0xF0) + 1) % 9)
    if n == 60: run(0x46E348, page)
t, a = life(60, 0, after=lambda n: (held.update(KEYS[:1]) if n == 20 else None, run(0x46E948, page) if n == 20 else None, picks(n))); print('         he opens the choice and takes another: %.2f s, vehicle %d' % (t, m.u32(P + 0x124))); right('the title lets him change', m.u32(P + 0x124) != CAR)
m.w32(P + 0x124, CAR); stopped.clear()
print('WITH THE LOCK'); m.w32(0x16084C0, 2); d.page_frame(16, 1); d.page_frame(16, -1); m.w32(0x16084C0, 9); m.w32(P + 0x138, CAR); m.w32(P + 0x170, 12); run(0x2C766C); run(0x2C5EF0); right('kept: vehicle %d, sidearm %d' % divmod(d.page_kept(), 16), d.page_kept() == CAR * 16 + GUN)
for fps in (60, 120, 240):
    for hold in (0, 0.1, 1):
        sounds.clear(); t, a = life(fps, hold, KEYS); right('%d a second, keys %s: back after %.2f s; page %s; sounds %s' % (fps, ('not touched', 'pressed twice a second', 'held since before the page')[(hold > 0) + (hold > 0.5)], t, a, {hex(k): v for k, v in sounds.items() if k != 0x2C}),
            4.9 < t < 5.2 and a['car'] == CAR and a['gun'] == GUN and m.u32(P + 0x124) == CAR and m.u8(P + 0x17C) & 15 == GUN and not any(a['rows']) and all(a['arrows']) and a['input'] == 0 and a['counts'] == 1 and a['says'][1:] == ('VEHICLE LOCKED', 'SIDEARM LOCKED') and sounds.get(0x20, 0) in ((9, 10) if hold == 0.1 else (0,)))
sounds.clear(); t, a = life(60, 1, KEYS, after=lambda n: run(0x46E348, page) if n % 5 == 0 else None); right('START and cross in every way: back after %.2f s, vehicle %d' % (t, m.u32(P + 0x124)), 4.9 < t < 5.2 and m.u32(P + 0x124) == CAR)
other = CAR + 1 if CAR < 905 else CAR - 1; t, a = life(60, 0, after=lambda n: (m.w32(P + 0x124, other), m.w8(m.u32(page + 0xF0) + 0x30, 3), m.w8(P + 0x17C, m.u8(P + 0x17C) & 0xF0 | 5)) if n in (50, 200, 280) else None); right('something else writes into his record and the lists: back after %.2f s, vehicle %d, sidearm %d' % (t, m.u32(P + 0x124), m.u8(P + 0x17C) & 15), 4.9 < t < 5.2 and m.u32(P + 0x124) == CAR and m.u8(P + 0x17C) & 15 == GUN)
print('        broke off in: %s' % (stopped or 'nothing')); stopped.clear()
print('THE NEXT MATCH WITHOUT IT'); m.w32(0x16084C0, 2); d.page_frame(16, 0); d.page_frame(16, -1); m.w32(0x16084C0, 9); run(0x2C766C); run(0x2C5EF0); t, a = life(60, 0); right('the page is as it was: %s' % (a,), a['says'] == before and not any(a['rows'] + a['arrows']) and a['input'] and 4.9 < t < 5.2)
print('        broke off in: %s' % (stopped or 'nothing')); print('ALL RIGHT' if not bad else 'WRONG: %d' % bad); sys.exit(bool(bad))
