#!/usr/bin/env python3
"""Evil HD, made at setup: every texture the game can draw, taken from the player's own game files.

    python tools/evilhd_from_files.py <out dir> [--pack <pack dir>] [--usrdir <dir>] [--patch <dir>]

The game's archives (.psarc) hold each model or level as a .ngp (resources) next to a .vram (the picture
data the game copies to video memory as it is) and, for levels, a .dram (data kept in main memory). The .ngp describes every texture with the PS3's own texture
record -- format, mip count, width, height, offset into the .vram -- so the textures can be listed without
running the game. Each one is named the way the renderer names it (rsx_live_draw.c: texture_content_hash
over the texture's bytes, then _<w>x<h>), and the ones the renderer would capture (LD_TEX_DUMP: DXT1/3/5,
2D, 64 texels a side or more) are written as <key>.dds level 0 -- the input of `evilhd bake`, which makes
the 2x pack. Checked: names made here equal the names the renderer gave the same textures in play.

The update (game\\disc\\game\\BCUS98106\\USRDIR) wins over the disc for an archive both have, as in the game.
Textures already in the pack, or ruled out there (skip.txt: normal maps), are not written again.
--keep <file>: what is found is written there archive by archive ({"a": name, "n": size, "k": [textures]}); started again
with the same file, it goes on with the archives that are missing in it.
Nothing leaves the PC; the files written are the player's own game data and stay out of the repository.
"""
import argparse
import json
import os
import re
import struct
import sys
import time
import zlib
from concurrent.futures import ProcessPoolExecutor, as_completed

M64 = (1 << 64) - 1
FNV_P = 1099511628211
BLOCK = {0x86: 8, 0x87: 16, 0x88: 16}                    # DXT1, DXT3, DXT5 (format & 0x9F)
TEXEL = {0x81: 1, 0x82: 2, 0x83: 2, 0x84: 2, 0x8B: 2, 0x85: 4, 0x8E: 4, 0x8C: 8}
POW2 = {1 << k for k in range(13)}


def content_hash(b):
    """rsx_live_draw.c texture_content_hash: FNV-1a over 64-bit words, sampled above 2 MB."""
    span = len(b)
    h = 1469598103934665603
    if span > 2097152:
        mv = memoryview(b)
        block = 0
        while block + 1024 <= span:
            at = block + ((block >> 10) * 200) % 960 // 8 * 8
            for w in mv[at:at + 64].cast('Q'):
                h = ((h ^ w) * FNV_P) & M64
            block += 1024
        k = span - 64
        while k + 8 <= span:
            h = ((h ^ int.from_bytes(b[k:k + 8], 'little')) * FNV_P) & M64
            k += 8
        return h
    n8 = span // 8 * 8
    for w in memoryview(b)[:n8].cast('Q'):
        h = ((h ^ w) * FNV_P) & M64
    for i in range(n8, span):
        h = ((h ^ b[i]) * FNV_P) & M64
    return h


def span_of(fmt, mips, w, h, cube, pitch):
    """rsx_live_draw.c texture_source_span for a 2D texture: all its mip levels (and faces)."""
    base, linear = fmt & 0x9F, fmt & 0x20
    bs, ts = BLOCK.get(base, 0), TEXEL.get(base, 0)
    if not bs and not ts:
        return 0
    n = 1 if linear else min(mips or 1, 14)
    if cube and bs:
        n, d = 1, min(w, h) // 4
        while d > 1:
            n, d = n + 1, d >> 1
        if mips and n > mips:
            n = mips
    mw, mh, s = w, h, 0
    for m in range(n):
        if bs:
            s += ((mw + 3) // 4) * bs * ((mh + 3) // 4)
        else:
            s += (pitch if (m == 0 and linear and pitch) else mw * ts) * mh
        if mw == 1 and mh == 1:
            break
        mw, mh = max(1, mw >> 1), max(1, mh >> 1)
    return s * 6 if cube else s


def texture_records(ngp):
    """The PS3 texture records (CellGcmTexture, 24 bytes, big-endian) in a .ngp."""
    for i in range(0, len(ngp) - 24, 4):
        fmt, mip, dim, cube, remap, w, h, dep, loc, pad, pitch, off = struct.unpack_from('>BBBBIHHHBBII', ngp, i)
        if dim == 2 and cube in (0, 1) and 1 <= mip <= 13 and dep in (0, 1) and loc in (0, 1) and pad == 0 \
                and w in POW2 and h in POW2 and (fmt & 0x9F) in BLOCK:
            yield i, fmt, mip, cube, w, h, loc, pitch, off


# ---- what a texture is for: the materials of a .ngp (our notes, 6). Header +10: relative pointer to {u16 programs, u16 materials,
# pointer to the programs, pointer to each material}; a material {u16 mask, 0, pointer to each of 7 passes}; a pass {pointer to its program, 3 x u16, 0,
# u16 size, u16 place of its data, 8 bytes a parameter {u16 register, u8 0 = a picture, u8 0 = in this pass, u16 place}}; a picture's data {pointer to
# its texture record, 0, u32 sampler}: 01C44727 = read as a colour, 00044727 = read as numbers (normal maps, masks).
SRGB = 0x00F00000


def materials(ngp):
    """for each material: [(place of the texture record, read as a colour)] of the pass that draws it in a match"""
    def u16(o): return struct.unpack_from('>H', ngp, o)[0]

    def ptr(o):
        v = struct.unpack_from('>i', ngp, o)[0]
        return o + v if v and 0 < o + v <= len(ngp) - 24 else 0
    table = ptr(0x10) if len(ngp) > 0x40 else 0
    if not table:
        return
    for i in range(u16(table + 2)):
        m = ptr(table + 8 + 4 * i) if table + 12 + 4 * i <= len(ngp) else 0
        if not m or m + 32 > len(ngp):
            continue
        passes = {k: ptr(m + 4 + 4 * k) for k in range(7) if u16(m) >> k & 1}
        p = passes.get(3) or passes.get(0) or passes.get(4)
        if not p:
            continue
        data, pics = p + u16(p + 14), []
        for q in range(p + 16, min(data, len(ngp) - 8), 8):
            reg, number, instance, at = struct.unpack_from('>HBBH', ngp, q)
            if not number and not instance and data + at + 12 <= len(ngp):
                t = ptr(data + at)
                if t:
                    pics.append((t, bool(struct.unpack_from('>I', ngp, data + at + 8)[0] & SRGB)))
        yield pics


def shared_records(ptr):
    """places of the words in the .ngp that point into globals/texshare.stt (pictures all cars have together): the last list of the .ptr"""
    if len(ptr) < 24:
        return set()
    share, ptb, vram, ngp = struct.unpack_from('>4I', ptr, 4)
    n = ngp + vram + ptb
    return set(struct.unpack_from('>%dI' % share, ptr, 24 + 4 * n)) if 24 + 4 * (n + share) <= len(ptr) else set()


def psarc_members(path, wanted):
    """{name: bytes} for the members of a PSARC v1.4 archive whose names end in one of `wanted`."""
    out = {}
    with open(path, 'rb') as f:
        magic, ver, comp, toclen, entsz, nfiles, blocksz, flags = struct.unpack('>4sI4sIIIII', f.read(32))
        if magic != b'PSAR' or comp != b'zlib':
            return out
        ents = []
        for _ in range(nfiles):
            e = f.read(entsz)
            ents.append((struct.unpack('>I', e[16:20])[0], int.from_bytes(e[20:25], 'big'), int.from_bytes(e[25:30], 'big')))
        nb = (toclen - 32 - entsz * nfiles) // 2
        blocks = struct.unpack('>%dH' % nb, f.read(nb * 2))

        def read(ent):
            first, usize, offset = ent
            f.seek(offset)
            data, bi = bytearray(), first
            while len(data) < usize:
                z = blocks[bi] or blocksz              # 0 = a full block stored raw
                chunk = f.read(z)
                if blocks[bi] and chunk[:1] == b'\x78':
                    try:
                        chunk = zlib.decompress(chunk)
                    except zlib.error:
                        pass
                data += chunk
                bi += 1
            return bytes(data[:usize])

        names = read(ents[0]).decode('latin1').split('\n')
        for n, ent in zip(names, ents[1:]):
            if n.lower().endswith(wanted):
                out[n] = read(ent)
    return out


def dds_level0(fmt, w, h, data):
    bf = fmt & 0x9F
    hdr = [0] * 31
    hdr[0], hdr[1], hdr[2], hdr[3], hdr[4] = 124, 0x1007 | 0x80000, h, w, len(data)
    hdr[7] = zlib.crc32(data)                               # of the picture, in a field nobody uses: setup_evilhd.py sees an original that a power cut has spoiled
    hdr[18], hdr[19] = 32, 4
    fcc = b'DXT1' if bf == 0x86 else b'DXT3' if bf == 0x87 else b'DXT5'
    raw = bytearray(b'DDS ' + struct.pack('<31I', *hdr))
    raw[4 + 80:4 + 84] = fcc
    raw[4 + 104:4 + 108] = struct.pack('<I', 0x1000)
    return bytes(raw) + data


def streamed_textures(ptb, ngp, vram, dram):
    """Textures a level streams in (the .ptb table): the full-size top level waits in the .dram, the smaller
    levels sit in the .vram as a texture of their own. In play the game puts them together -- top level,
    then the smaller ones -- and the renderer names the result; so is it put together here.
    Table: 'nptb', version, stamp, count, then 48-byte entries: the small record's place in the .ngp, the
    full-size record's place (its offset is filled in when it streams), 2 x 0, the top level's size, the
    small chain's size, the top level's offset in the .dram."""
    if len(ptb) < 16 or ptb[:4] != b'nptb':
        return
    count = struct.unpack_from('>I', ptb, 12)[0]
    for k in range(count):
        at = 16 + 48 * k
        if at + 48 > len(ptb):
            break
        small_rec, full_rec, _, _, top_size, rest_size, dram_off = struct.unpack_from('>7I', ptb, at)
        if full_rec + 24 > len(ngp) or small_rec + 24 > len(ngp):
            continue
        fmt, mip, dim, cube, remap, w, h, dep, loc, pad, pitch, off = struct.unpack_from('>BBBBIHHHBBII', ngp, full_rec)
        soff = struct.unpack_from('>I', ngp, small_rec + 20)[0]
        if dim != 2 or (fmt & 0x9F) not in BLOCK or w not in POW2 or h not in POW2:
            continue
        if span_of(fmt, mip, w, h, cube, pitch) != top_size + rest_size:
            continue                                    # not the layout seen in play: leave it to play capture
        if dram_off + top_size > len(dram) or soff + rest_size > len(vram):
            continue
        yield fmt, cube, w, h, dram[dram_off:dram_off + top_size] + vram[soff:soff + rest_size], small_rec, full_rec, rest_size


def put_file(dst, data):
    """under another name first: the reading may be ended at any moment"""
    tmp = '%s.%d.part' % (dst, os.getpid())
    with open(tmp, 'wb') as f:
        f.write(data)
    for k in range(20):
        try:
            os.replace(tmp, dst)
            return
        except PermissionError:                             # two archives hold the same texture and write it in the same moment, or a virus scanner looks at it
            if os.path.exists(dst):
                os.remove(tmp)
                return
            time.sleep(0.05 * (k + 1))
    os.replace(tmp, dst)


def one_archive(job):
    path, out_dir, known, share_file = job
    n_tex = n_new = 0
    keys, uses, small = [], [], {}
    try:
        mem = psarc_members(path, ('.ngp', '.vram', '.dram', '.ptb', '.ptr'))
    except OSError as e:
        if e.errno == 28:                                   # the drive is full: not the archive's fault
            raise
        return path, 0, 0, [], str(e), [], {}
    except Exception as e:                                  # a damaged archive: report it, go on
        return path, 0, 0, [], str(e), [], {}

    def put(fmt, w, h, data):
        nonlocal n_tex, n_new
        key = '%016X_%dx%d' % (content_hash(data), w, h)
        n_tex += 1
        keys.append(key)
        if key in known:
            return key
        known.add(key)
        dst = os.path.join(out_dir, key + '.dds')
        if os.path.exists(dst):
            return key
        lv0 = ((w + 3) // 4) * ((h + 3) // 4) * BLOCK[fmt & 0x9F]
        put_file(dst, dds_level0(fmt, w, h, data[:lv0]))
        n_new += 1
        return key

    for name, ngp in mem.items():
        if not name.lower().endswith('.ngp'):
            continue
        stem = name[:-4]
        vram = mem.get(stem + '.vram', b'')     # loaded into video memory (location 0)
        dram = mem.get(stem + '.dram', ngp)     # the full size of what is streamed (the .ptb's place); a record's own place in main memory (location 1) is one in the .ngp
        # A streamed texture lies there twice: half the size in the .vram, for what is far away, and in full. Only the full one is made; the small one gets
        # the same picture (alias.txt). The records of both lead to the full one's name.
        named, halves = {}, set()
        for fmt, cube, w, h, data, small_rec, full_rec, rest in streamed_textures(mem.get(stem + '.ptb', b''), ngp, vram, dram):
            if not cube and w >= 64 and h >= 64:
                named[small_rec] = named[full_rec] = put(fmt, w, h, data)
                sw, sh = struct.unpack_from('>HH', ngp, small_rec + 8)
                small['%016X_%dx%d' % (content_hash(data[len(data) - rest:]), sw, sh)] = named[full_rec]
                halves.add((sw, sh, struct.unpack_from('>I', ngp, small_rec + 20)[0]))
        shared = shared_records(mem.get(stem + '.ptr', b''))
        for at, fmt, mip, cube, w, h, loc, pitch, off in texture_records(ngp):
            if cube or w < 64 or h < 64 or at in named or (loc == 0 and (w, h, off) in halves):
                continue                                    # the renderer captures 2D DXT of 64+ only
            src = vram if loc == 0 else ngp
            if at + 20 in shared:
                with open(share_file, 'rb') as f:
                    src = f.read()
            elif not off:
                continue                                    # a second record of a texture, its place not filled in: nothing draws with it (what lies at 0 is no picture)
            sp = span_of(fmt, mip, w, h, cube, pitch)
            if not sp or off + sp > len(src):
                continue
            named[at] = put(fmt, w, h, src[off:off + sp])
        for pics in materials(ngp):
            uses.append([[named[t], srgb] for t, srgb in pics if t in named])
    return path, n_tex, n_new, keys, None, [u for u in uses if u], small


def loose_texture(path):
    """A texture file of its own: .rtt (the game's: 128-byte header -- format at 4, width and height at 8,
    mip count at 14 -- then every level) or .dds (DXT1/3/5 with its levels). None if not a 2D DXT texture."""
    b = open(path, 'rb').read()
    if len(b) < 128:
        return None
    if path.lower().endswith('.rtt'):
        fmt = 0x80 | b[4]
        w, h, dep = struct.unpack_from('>HHH', b, 8)
        mip, dim = b[14], b[15]
        if dim != 2 or dep > 1:
            return None
    else:
        if b[:4] != b'DDS ' or b[84:88] not in (b'DXT1', b'DXT3', b'DXT5'):
            return None
        h, w = struct.unpack_from('<II', b, 12)
        mip = max(1, struct.unpack_from('<I', b, 28)[0])
        fmt = {b'DXT1': 0x86, b'DXT3': 0x87, b'DXT5': 0x88}[b[84:88]]
        if struct.unpack_from('<I', b, 112)[0] & 0x200:  # a cube map
            return None
    if (fmt & 0x9F) not in BLOCK or w not in POW2 or h not in POW2 or w < 64 or h < 64:
        return None
    sp = span_of(fmt, mip, w, h, 0, 0)
    if not sp or 128 + sp > len(b):
        return None
    return fmt, w, h, b[128:128 + sp]


# Files that are no drawings: skies and smoke (the upscaler cuts shapes with hard edges out of soft clouds and tears them), a lamp's light, tables of numbers, noise.
# They are listed as pictures a material reads as numbers: the original's, texel for texel, only finer in between.
SOFT = re.compile(r'sky_|cloud|puff|dust|splash|flash|blast_edges|headlight|spectrum|explo_|depth|noise|videolines|_nm\b|bump|skid')


def loose_files(job):
    paths, out_dir, known, _ = job
    keys, n_new, soft = [], 0, []
    for p in paths:
        try:
            t = loose_texture(p)
        except OSError:
            t = None
        if not t:
            continue
        fmt, w, h, data = t
        key = '%016X_%dx%d' % (content_hash(data), w, h)
        keys.append(key)
        if SOFT.search(os.path.basename(p).lower()):
            soft.append([[key, False]])
        if key in known:
            continue
        known.add(key)
        dst = os.path.join(out_dir, key + '.dds')
        if not os.path.exists(dst):
            lv0 = ((w + 3) // 4) * ((h + 3) // 4) * BLOCK[fmt & 0x9F]
            put_file(dst, dds_level0(fmt, w, h, data[:lv0]))
            n_new += 1
    return 'loose texture files', len(keys), n_new, keys, None, soft, {}


CLOSE = ("cars", "rcars", "chars")                         # what stands right before the camera: in the garage, in a match, in a film


def write_uses(path, every, uses, small, close, most):
    """uses.txt, a line a texture: "C4 <colour picture> <normal maps it is drawn with>", "N4 <picture read as numbers> <colour pictures>", "M2 <the
    same, never beside a colour picture>" (which of the N are normal maps evilhd.exe sees itself), "U2 <no material has it: HUD, menus>"; N2c, N4c: of a car or a driver; the number is how many times as wide it gets:
    4 for the small ones (256), on cars and drivers to 512, 2 for the rest (four times all of the levels' 512s would be 8 GB more, and a card of
    8 GB would be full with it). most = 2: never 4 (a card with less than 8 GB). alias.txt: "<small> <full>"."""
    def times(k):
        side = max(map(int, k.split('_')[1].split('x')))
        return 4 if most >= 4 and (side <= 256 or (side <= 512 and k in close)) else 2
    def full(k):
        for _ in range(4):
            k = small.get(k, k)
        return k
    colour, beside = set(), {}
    for m in uses:
        colour.update(full(k) for k, srgb in m if srgb)
    for m in uses:
        m = {full(k) for k, _ in m}
        for n in m - colour:
            c = beside.setdefault(n, {})
            for k in m & colour:
                c[k] = c.get(k, 0) + 1
    back = {}
    for n, c in beside.items():
        for k, n_times in c.items():
            back.setdefault(k, {})[n] = n_times

    def often(c, n):
        return ' '.join(k for k, _ in sorted(c.items(), key=lambda x: (-x[1], x[0]))[:n])
    close = {full(k) for k in close}
    lines = ['C%d %s %s' % (times(k), k, often(back.get(k, {}), 6)) for k in sorted(colour)]
    lines += ['%s%d%s %s %s' % ('N' if c else 'M', times(k) if c else 2, 'c' if c and k in close else '', k, often(c, 8)) for k, c in sorted(beside.items())]
    lines += ['U2 ' + k for k in sorted(every - colour - set(beside) - set(small))]
    put_file(path, ('\n'.join(l.strip() for l in lines) + '\n').encode())
    put_file(os.path.join(os.path.dirname(path), 'alias.txt'), ''.join('%s %s\n' % (k, full(k)) for k in sorted(small)).encode())


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    root = os.path.dirname(here)
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('out')
    ap.add_argument('--pack', default=os.path.join(root, 'evilhd', 'pack'))
    ap.add_argument('--usrdir', default=os.path.join(root, 'game', 'disc', 'PS3_GAME', 'USRDIR'))
    ap.add_argument('--patch', default=os.path.join(root, 'game', 'disc', 'game', 'BCUS98106', 'USRDIR'))
    ap.add_argument('--jobs', type=int, default=max(1, (os.cpu_count() or 2) - 1))
    ap.add_argument('--keep')
    ap.add_argument('--uses', help='where to write what each texture is for (evilhd bake --uses), and alias.txt beside it')
    ap.add_argument('--most', type=int, default=4, help='2: no texture more than twice as wide')
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)

    arcs, loose = {}, {}
    for base in (a.usrdir, a.patch):                         # the update wins for a file both have
        if not os.path.isdir(base):
            continue
        for dp, _, fs in os.walk(base):
            for fn in fs:
                low = fn.lower()
                p = os.path.join(dp, fn)
                if low.endswith('.psarc'):
                    arcs[os.path.relpath(p, base).lower()] = p
                elif low.endswith(('.rtt', '.dds')):
                    loose[os.path.relpath(p, base).lower()] = p
    if not arcs:
        sys.exit('evilhd_from_files: no game archives under ' + a.usrdir)

    def near(name):
        return os.path.basename(os.path.dirname(name.replace('\\', '/'))) in CLOSE

    known = set()
    if os.path.isdir(a.pack):
        known |= {f[:-4] for f in os.listdir(a.pack) if f.endswith('.dds')}
        sk = os.path.join(a.pack, 'skip.txt')
        if os.path.exists(sk):
            known |= {l.strip() for l in open(sk, encoding='latin1') if l.strip()}

    print(f'evilhd_from_files: {len(arcs)} archives, {len(known)} textures already in the pack', flush=True)
    total = new = 0
    allkeys, uses, small, close = set(), [], {}, set()
    order = sorted(arcs.values(), key=lambda p: -os.path.getsize(p))   # biggest first: they set the finish time
    lp = sorted(loose.values())
    groups = [lp[k::8] for k in range(8)]                    # the loose files, in 8 shares
    jobs = {(os.path.relpath(p, a.usrdir), os.path.getsize(p)): (one_archive, p) for p in order}
    jobs.update({('loose %d' % k, len(g)): (loose_files, g) for k, g in enumerate(groups) if g})
    count = len(jobs)
    if a.keep and os.path.exists(a.keep):
        good = []
        for l in open(a.keep, encoding='utf-8'):
            try:
                o = json.loads(l)
            except ValueError:                              # the line being written when it was ended
                continue
            if 'u' in o and jobs.pop((o['a'], o['n']), None):
                good.append(l.rstrip('\n') + '\n')
                total += len(o['k'])
                allkeys.update(o['k'])
                uses += o['u']
                small.update(o['s'])
                close.update(o['k'] if near(o['a']) else ())
        with open(a.keep + '.new', 'w', encoding='utf-8') as f:
            f.writelines(good)
        os.replace(a.keep + '.new', a.keep)
    if jobs:
        with ProcessPoolExecutor(min(a.jobs, len(jobs))) as ex:
            futs = {ex.submit(f, (p, a.out, set(known), os.path.join(a.usrdir, 'globals', 'texshare.stt'))): name for name, (f, p) in jobs.items()}
            for i, fu in enumerate(as_completed(futs), count - len(jobs) + 1):
                path, n_tex, n_new, keys, err, use, half = fu.result()
                if err:
                    print(f'  {os.path.basename(path)}: unreadable ({err})', flush=True)
                total += n_tex
                new += n_new
                allkeys.update(keys)
                uses += use
                small.update(half)
                close.update(keys if near(futs[fu][0]) else ())
                if a.keep:
                    with open(a.keep, 'a', encoding='utf-8') as f:
                        f.write(json.dumps({'a': futs[fu][0], 'n': futs[fu][1], 'k': keys, 'u': use, 's': half}) + '\n')
                if a.keep or i % 20 == 0 or i == count:
                    print(f'  {i}/{count} archives and file groups', flush=True)
    if a.uses:
        write_uses(a.uses, allkeys, uses, small, close, a.most)
    for k in small:                                         # (one archive may have as its only picture what is another one's small one)
        allkeys.discard(k)
        if os.path.exists(os.path.join(a.out, k + '.dds')):
            os.remove(os.path.join(a.out, k + '.dds'))
    # two archives can hold the same texture; the per-process sets cannot see each other, so count files
    written = sum(1 for f in os.listdir(a.out) if f.endswith('.dds'))
    print(f'evilhd_from_files: {len(allkeys)} different textures in the game files, '
          f'{len(allkeys - known)} not in the pack yet; {written} to bake in {a.out}', flush=True)


if __name__ == '__main__':
    main()
