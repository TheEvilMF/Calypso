#!/usr/bin/env python3
# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The list of the game's pipelines that the program carries (twistedmetal/data/shaders.cpl, rsx_prepare.h): what the menus and the matches are going to draw, so
that it can be made before they do. Nothing of the game is in it: hashes of its shader programs, what a draw adds to them, render states.

  shader_list.py info <list>                     what is in it
  shader_list.py add  <list> <store> [...]       what was met while playing and is not in the list yet goes into its first part. A store is the shaders.store of a PC
                                                 that has played (without mods), in the folder RSX_SHADER_CACHE_DIR names
  shader_list.py painted <list>                  a car that wears a player's own design is painted by the title's car program with that design's finish in it (livery_form.h): a twin of
                                                 every pipeline of these two programs that is not in the list yet
  shader_list.py faded <list>                    what comes and goes as a grid of points (ld_fade_mask, a mark on the pixel program) and what is cut at a plane (ld_user_clip, the smoke
                                                 of the main menu): a twin of every pipeline that can be asked for this way, in the second part (until one is there the thing is drawn whole)
  shader_list.py all <list> [<store> ...]        add, painted, faded in this order: the one line after a drive or a join
  shader_list.py drop <list> <hash> [...]        away with every pipeline of these programs (16 hex digits, as TM_PREPARE=1 names programs that the game does not have)

After a change: build, run the game once with TM_PREPARE=1 (it says whether every program of the list was found and every pipeline could be made), commit the list.
The program works with any list and with none: what is missing is made when it is drawn, and noted in the player's store for his next start.
"""
import os, struct, sys

HEAD, V, P, S, L = struct.Struct('<4s5I'), 24, 120, 40, struct.Struct('<4H')      # ld_list_head, ld_vs_recipe, ld_ps_recipe, ld_pso_state, ld_list_link
BOUNDS, FIRST, FRONT = 1, 2, 4
MASK, PRIME, SEED = (1 << 64) - 1, 1099511628211, 1469598103934665603


def load(path):
    """a set of pipelines: (vertex recipe, pixel recipe, state, depth bounds) -> flags, and the vertex recipes of programs with branches"""
    b = open(path, 'rb').read(); magic, nv, np, ns, nl, slow = HEAD.unpack_from(b)
    if magic != b'CPL2' or len(b) != HEAD.size + nv * V + np * P + ns * S + nl * L.size: sys.exit(path + ': not a list')
    def cut(at, n, size): return [b[at + i * size:at + (i + 1) * size] for i in range(n)], at + n * size
    v, at = cut(HEAD.size, nv, V); p, at = cut(at, np, P); s, at = cut(at, ns, S); d = {}
    for i in range(nl):
        a, c, e, f = L.unpack_from(b, at + i * L.size); k = (v[a], p[c], s[e], f & BOUNDS); d[k] = d.get(k, 0) | f
    return d, set(v[:slow])


def save(path, d, slow):
    """in a fixed order: the same pipelines always give the same file. It is the order they are made in: the first part, what fades of the things in it, what nobody has seen yet"""
    def late(k): return 0 if d[k] & (FIRST | FRONT) else 1 if k[1][22] & 2 and d.get((k[0], k[1][:22] + bytes((k[1][22] & ~2,)) + k[1][23:], k[2], k[3]), 0) & (FIRST | FRONT) else 2 + (k[1][22] >> 1 & 1)
    v = sorted({k[0] for k in d}, key=lambda x: (x not in slow, x)); p = sorted({k[1] for k in d}); s = sorted({k[2] for k in d})
    if max(len(v), len(p)) > 0x3000 or len(s) > 0x8000: sys.exit('more than the program takes')
    iv, ip, js = ({x: i for i, x in enumerate(y)} for y in (v, p, s)); links = [l[2:] for l in sorted(((-(f & (FIRST | FRONT)), late(k), iv[k[0]], ip[k[1]], js[k[2]], f) for k, f in d.items()), key=lambda l: (l[0], l[1], l[3], l[2], l[4], l[5]))]
    b = HEAD.pack(b'CPL2', len(v), len(p), len(s), len(links), sum(x in slow for x in v)) + b''.join(v) + b''.join(p) + b''.join(s) + b''.join(L.pack(*l) for l in links)
    with open(path + '.new', 'wb') as f: f.write(b)
    os.replace(path + '.new', path); return b


def records(path, kind):
    """the records of one kind in a store (rsx_store.h); a record with a wrong checksum does not count"""
    table = []
    for i in range(256):
        c = i
        for _ in range(8): c = c >> 1 ^ (0x82F63B78 if c & 1 else 0)
        table.append(c)
    def crc(data, c):
        for x in data: c = table[(c ^ x) & 255] ^ c >> 8
        return c
    b = open(path, 'rb').read(); at = b.find(b'STRC', 16)
    while 0 <= at <= len(b) - 24:
        _, k, key, n, check = struct.unpack_from('<IIQII', b, at); data = b[at + 24:at + 24 + n]
        if k != kind: at = b.find(b'STRC', at + (24 + n + 7 & ~7) if len(data) == n else at + 1); continue
        good = len(data) == n and crc(data, crc(struct.pack('<QQ', k << 32 | n, key), 0xFFFFFFFF)) == check
        if good: yield data
        at = b.find(b'STRC', at + (24 + n + 7 & ~7) if good else at + 1)


PAINT = {0xE647CB168846B441: (4, 8), 0x6ADAC0DFB71E0329: (8, 0)}      # the title's program for the cars' paint in a match, in the menus -> ld_ps_recipe.acc, which units are cubes


def painted(d):
    """only what the renderer takes for it too (ld_livery_fits): sRGB in units 0, 2, 3, nothing else special about a unit"""
    new = 0
    for (v, p, s, b), f in list(d.items()):
        form, cube = PAINT.get(struct.unpack_from('<Q', p)[0], (0, -1))
        if not form or struct.unpack_from('<4H', p, 12) != (cube, 0, 0, 0) or p[22] or p[24:28] != bytes((7, 0, 7, 7)) or any(p[28:]): continue
        k = (v, p[:22] + bytes((form,)) + p[23:], s, b)
        if k not in d: d[k] = f & ~FRONT; new += 1
    print('%d pipelines for cars with a design' % new)


SMOKE = 0x2CCBB230D3B96A9C      # the pixel program of the soft smoke, the only thing the title cuts at a plane


def faded(d):
    """No other setting reaches the title's pipelines: resolution, upscaler, HDR, smoothing and blur are passes of our own (ld_own_shader, rsx_upscale.c), a split screen asks for the same ones.
    The title gives the pixel mask to a thing, so every pass of that thing carries it: depth (shadow maps too), material, what is glued on it. Not to a light's volume or a mark on the screen."""
    new = cut = 0
    for (v, p, s, b), f in list(d.items()):
        if s[36] or v[19]: continue                                   # lines and points; squeezed on a wide view (marks on the screen), or cut already
        if struct.unpack_from('<Q', p)[0] == SMOKE:
            k = (v[:19] + b'\x02' + v[20:], p, s, b)
            if k not in d: d[k] = f; cut += 1
            continue
        targets, half, mask, depth = s[34], s[35] == 10, s[9], s[20]
        if not depth or p[22] & 3 or (b and targets == 1 and mask): continue      # no depth test; a light's own part, or faded already; a light's volume
        if half and not f & (FIRST | FRONT): continue                 # see-through things: those that were ever drawn (the other ones are guesses already)
        k = (v, p[:22] + bytes((p[22] | 2,)) + p[23:], s, b)
        if k not in d: d[k] = f & BOUNDS; new += 1
    print('%d pipelines for things that fade, %d for what is cut at a plane' % (new, cut))


def info(d, slow, b):
    n = lambda f: sum(bool(x & f) for x in d.values())
    print('%d pipelines: %d in the first part (%d of them for the first pictures), %d in the second; %d vertex shaders (%d with branches), %d pixel shaders, %d states; %d bytes'
          % (len(d), n(FIRST | FRONT), n(FRONT), len(d) - n(FIRST | FRONT), len({k[0] for k in d}), len(slow), len({k[1] for k in d}), len({k[2] for k in d}), len(b)))


def main(a):
    if len(a) < 2 or a[0] not in ('info', 'add', 'painted', 'faded', 'all', 'drop'): sys.exit(__doc__)
    d, slow = load(a[1])
    if a[0] in ('add', 'all'):
        for path in a[2:]:
            new = seen = 0
            for e in records(path, ord('E')):      # ld_list_extra
                if len(e) != V + P + S + 8: continue
                k = (e[:V], e[V:V + P], e[V + P:V + P + S], struct.unpack_from('<I', e, V + P + S)[0] & BOUNDS); seen += 1
                if not d.get(k, 0) & FIRST: d[k] = d.get(k, 0) | k[3] | FIRST; new += 1
                if struct.unpack_from('<I', k[0], 12)[0] or struct.unpack_from('<I', k[0], 8)[0]: slow.add(k[0])      # loaded to another place, or with branch bits: it has branches
            print('%s: %d met while playing, %d new' % (path, seen, new))
    if a[0] in ('painted', 'all'): painted(d)
    if a[0] in ('faded', 'all'): faded(d)
    if a[0] == 'drop':
        gone = {struct.pack('<Q', int(x, 16)) for x in a[2:]}; k = [x for x in d if x[0][:8] in gone or x[1][:8] in gone]; print('%d pipelines dropped' % len(k))
        for x in k: del d[x]
    info(d, slow & {k[0] for k in d}, save(a[1], d, slow) if a[0] != 'info' else open(a[1], 'rb').read())


if __name__ == '__main__': main(sys.argv[1:])
