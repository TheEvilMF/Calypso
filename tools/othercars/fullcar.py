# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The full model of a car (cars/) in the form in which the game loads the cars of everybody else (rcars/): near the camera the model its owner sees, far away the light one of the disc.
  python -I fullcar.py <folder of cars/<name>> <folder of rcars/<name>> <folder for the result>        (unpacked archives; the engine gives such a car a larger place in memory: src/tm_fullcars.cpp)
What is done: the whole tree of cars/ becomes the first level of detail; behind it stands the light body of rcars/ with the big body picture of cars/ in it (so paint and designs land on both alike).
The disc's light body is larger than the car, a trick so that it is seen on a television, and it jumps to that size at 200 and at 500 ft. Here it begins with the size of the car, and grows on in steps of
six parts in a hundred, each blended in by the game. The far shield (switch 67) comes along: only rcars/ has it. A car whose light parts hang on joints (Sweet Tooth, the tanker, the helicopter) stays full at every distance."""
import sys, os, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ngp, ngp_build as B
from ngp import Ref, FormatError
MAIN, VIDEO = 0x700000, 0x280000                     # the places src/tm_fullcars.cpp makes for them
EXTRA = 24000                                        # what the game puts there besides the files (memory.md: 20.7 to 22.5 KB)
NEAR, NEAR_COARSE, STEP, MOST = 400., 900., 1.06, 1.6

def kid(k): return k['child'] if k is not None and k.kind == 'lod' else k
def under(n):
    st, out = [n], []
    while st:
        x = st.pop()
        if x is None: continue
        out.append(x); st += [kid(k) for k in reversed(x.get('kids') or [])]
    return out
def tris(n): return sum(x['mesh']['nidx'] // 3 for x in under(n) if x['t'] == 6)
def the_car(c): return max((e for e in c.head['entries'] if 900 <= e['id'] < 971), key=tris)
def broken(e): return next(n for n in under(e) if n['t'] == 0xd and n['id'] == 70)      # its first child is the whole car, the second the wreck
def body_picture(c, size):
    """The picture the game mixes the paint into: the most used one of that size that is colour (unit 0)."""
    n = {}
    for m in c.all('mesh'):
        for t, L in (B.pictures(m['material']) if m['material'] is not None else {}).items():
            if t['w'] == size and t['h'] == size and t['data'] is not None and not isinstance(t['data'], Ref) and all(u == 0 for _, u in L): n[t] = n.get(t, 0) + m['nidx'] // 3
    if not n: raise FormatError('no body picture of %d' % size)
    return sorted(n, key=lambda t: (t['data'].area != 'vram', t['data'].at))[0] if size == 1024 else max(n, key=n.get)
def points(e, top, pic):
    """box of what carries the body picture below a node, the car at rest"""
    inside = {id(x) for x in under(top)}; lo, hi = [1e9] * 3, [-1e9] * 3
    for x in B.instances(e, (), True):
        n = x['node']
        if id(n) not in inside or not x['shown'] or not x['bits'] & 1 or n['mesh']['material'] is None or pic not in B.pictures(n['mesh']['material']): continue
        M = x['matrix']
        for p in B.mesh_data(n['mesh'])['pos']:
            for k in range(3): v = p[0] * M[k] + p[1] * M[4 + k] + p[2] * M[8 + k] + M[12 + k]; lo[k] = min(lo[k], v); hi[k] = max(hi[k], v)
    if os.environ.get('BOX'): print('box', [round(v, 2) for v in lo + hi])
    return lo, hi
def far_levels(R, e):
    """(level of detail node of the light car, its far children) or None"""
    for n in under(broken(e)['kids'][0]):
        if n['t'] == 1 and any(x['t'] == 3 for x in under(kid(n['kids'][0]))):
            far = [kid(k) for k in n['kids'][1:]]
            return (n, far) if far and not any(x['t'] in (3, 5) for f in far for x in under(f)) else None
        if n['t'] == 3: return None

def make(cars, rcars, out, say=print):
    C, R = ngp.load(cars), ngp.load(rcars); B.remember(C); B.remember(R); e, r = the_car(C), the_car(R); L = far_levels(R, r); d = broken(e); text = []
    if e['id'] != r['id']: raise FormatError('two different cars')
    pc = body_picture(C, 1024)
    if L:
        lod, far = L; pr = body_picture(R, 512); dr = broken(r)
        near = NEAR if tris(far[0]) > 1200 else NEAR_COARSE
        memo = {pr: pc}
        a, b = points(e, d['kids'][0], pc), points(r, far[0], pr); last = points(r, far[-1], pr)
        s = [(a[1][k] - a[0][k]) / (b[1][k] - b[0][k]) for k in range(3)]; most = min(MOST, max(1., sum((last[1][k] - last[0][k]) / (a[1][k] - a[0][k]) for k in range(3)) / 3))
        same = {id(k) for k in ()}
        def copy(top):      # nodes anew each time (a node has one place for its state), what they show only once
            m = dict(memo); n = B.graft(C, top, m); memo.update({k: v for k, v in m.items() if k == 'own' or k.kind not in ('node', 'lod')})
            for (q, i), x in R._start[r].items():
                if q in m and q in under_set and q['t'] != 3: C._start[e][(m[q], i)] = x
            return n
        under_set = set(under(broken(r)['kids'][0]))
        shadow = lambda top: [x for x in under(top) if x['t'] == 7 and not x['cls'] & 1 and tris(x)]
        kids = d['kids'][0]['kids'] if d['kids'][0]['t'] == 9 else [d['kids'][0]]
        out_ = [k for k in kids if k['t'] == 7 and not k['cls'] & 1]; in_ = [k for k in kids if k not in out_]
        inner = {id(x) for k in in_ for x in under(k)}; hull = lambda L: sum(tris(x) for x in L if x['cls'] & 2)      # the hull that throws the shadow: does it stay when the near model goes?
        lost = hull([x for x in shadow(e) if id(x) in inner]) > 2 * hull([x for x in shadow(e) if id(x) not in inner]); mine = [x for x in shadow(dr['kids'][0]) if x['cls'] & 2 and not any(x in under(kid(k)) for k in lod['kids'])]
        g, at, levels = 1., near, [(0., near, in_[0] if len(in_) == 1 else B.group(C, in_))]
        while True:
            end = g * STEP > most; S = [v * g for v in s]; at += 100.
            move = [(a[0][k] + a[1][k]) / 2 - S[k] * (b[0][k] + b[1][k]) / 2 for k in (0, 1)] + [a[0][2] - S[2] * b[0][2]]
            n = B.node(C, 0x11, [copy(far[0])], scale=(*S, 0.), move=(*move, 0.))
            if lost and mine: n = B.group(C, [n] + [copy(x) for x in mine])
            levels.append((0., 10000. if end else at, n)); g *= STEP
            if end: break
        top = [B.lod(C, levels, lod['centre'])] + out_
        guard = [x for x in (dr['kids'][0]['kids'] if dr['kids'][0]['t'] == 9 else []) for x in [x] if any(q['t'] == 0xb and q['id'] == 67 for q in under(x)) and lod not in under(x)]
        if not guard:      # one group deeper
            guard = [x for y in under(dr['kids'][0]) if y['t'] == 9 and lod in y['kids'] for x in y['kids'] if any(q['t'] == 0xb and q['id'] == 67 for q in under(x)) and lod not in under(x)]
        for x in guard[:1]:
            n = copy(x); first = next(q for q in under(n) if q['t'] == 1); first['kids'][0].f['far'] = near; top.append(n)
        set_kid = d['kids']; set_kid[0] = B.group(C, top)
        rad = max(math.dist(e['sphere'][:3], (a[i >> 0 & 1][0] * 1., a[i >> 1 & 1][1], a[i >> 2 & 1][2])) for i in range(8)) * most
        e.f['sphere'] = tuple(e['sphere'][:3]) + (max(e['sphere'][3], r['sphere'][3], rad),)
        text.append('light body from %g ft, %d levels up to x%.2f (disc x%.2f at 200 ft), size x %s, shadow %s, far shield %s' % (near, len(levels) - 1, most, 1 / (s[0] * s[1] * s[2]) ** (1 / 3), ' '.join('%.3f' % v for v in s), 'from rcars' if lost and mine else 'NONE far away' if lost else 'as it was', 'yes' if guard else 'NO'))
    else: text.append('full at every distance')
    B.finish(C); C.build(); place(C, pc); main, video = sizes(C)
    if main > MAIN:      # the largest pictures besides body colour and body relief by half, until it fits
        for t in sorted((t for t in C.all('texture') if t['w'] >= 1024 and t is not pc and t['data'] is not None and not isinstance(t['data'], Ref)), key=lambda t: used(C, t)):
            B.swap(C, {t: B.smaller(C, t)}); B.finish(C); C.build(); place(C, pc); main, video = sizes(C); text.append('one 1024 picture (%d triangles) by half' % used(C, t))
            if main <= MAIN: break
    B.hkx(C); bad = B.lint(C)
    if main > MAIN or video > VIDEO: bad.append('too large: main %d of %d, video %d of %d' % (main, MAIN, video, VIDEO))
    C.save(out); say('%-9s main %.2f of %.2f MB, video %.2f of %.2f; %s%s' % (os.path.basename(os.path.normpath(cars)).split('_', 1)[-1], main / 1048576, MAIN / 1048576, video / 1048576, VIDEO / 1048576, '; '.join(text), ''.join('\n   ! ' + t for t in bad)))
    return C, bad
def used(c, t): return sum(m['nidx'] // 3 for m in c.all('mesh') if m['material'] is not None and t in B.pictures(m['material']))
def sizes(c):
    o = c.build(); hk = len(c.mem.get('hkx', b'')); return sum(-(-n // 128) * 128 for n in (len(o['ngp']), hk)) + max(x['inst'] for x in c.head['entries']) + EXTRA, len(o['vram']) + 256
def place(c, first):
    """Which part of the pictures and corners lies in the video place (small) and which in the main one (after a build): the body picture first, then the corners, then the other pictures, large ones before small ones."""
    M = [b for a in ('ngp', 'vram') for b in c.order[a] if b.kind == 'texdata' or b.kind == 'vertex' and not b['position']]; S = set(M); at = 0x100 + sum(len(b.data) + 127 & ~127 for b in c.order['vram'] if b not in S)
    M.sort(key=lambda b: (b is not first['data'], b.kind != 'vertex', -len(b['raw'])))
    for b in M:
        n = len(b['raw']) + 127 & ~127; area = 'vram' if at + n <= VIDEO - 256 else 'ngp'; at += n if area == 'vram' else 0
        if b.kind == 'vertex': b.f['joined'] = False
        if area != b.area: c.order[b.area].remove(b); b.area = area; B.insert(c, b)
    for a in ('ngp', 'vram'):
        for b in c.order[a]: b.gap = 0 if b.kind in ('texdata', 'vertex') else b.gap
        for p, b in zip(c.order[a], c.order[a][1:]):
            if b.kind == 'vertex' and b.f['joined'] and p.kind != 'vertex': b.f['joined'] = False
if __name__ == '__main__': make(*sys.argv[1:4])
