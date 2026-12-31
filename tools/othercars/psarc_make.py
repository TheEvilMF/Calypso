# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Builds .psarc archives the way the tools of Twisted Metal (2012) did, so that the game's own loader accepts them.

  psarc_make.py build <folder> <out.psarc> [--as NAME] [--time FILETIME-hex] [--keep-contents] [--v13]
        every file of the folder (flat, no sub folders) goes in; contents.dat is made here (the loader reads the member
        list from it, not from the manifest). --as NAME: files called <x>.<ext> are stored as NAME.<ext>.
  psarc_make.py add <in.psarc> <out.psarc> <file>... [--as NAME]
        the same archive with these files put in (in place of members of the same name, else behind the others, contents.dat
        brought up to date). The other members are copied packed as they are: quick, also for ui.psarc.
  psarc_make.py rebuild <in.psarc> [<out.psarc>]    unpack in memory, build again, compare every byte with the original
  psarc_make.py unpack <in.psarc> <folder>          members as files (contents.dat too), file times from contents.dat
  psarc_make.py list <in.psarc>                     members, sizes, contents.dat
  psarc_make.py fit <in.psarc|folder> [cars|rcars]  does it fit into the memory of a car slot
  psarc_make.py prove <in.psarc> ...                rebuild for many, one line each

Format (measured on every archive of the disc and of the update, see our notes):
  32 byte header, big endian: 'PSAR', version 1.4 (0x00010004), 'zlib', length of header + tables, 30 (entry size),
      number of entries, 65536 (block size), 0 (flags: names relative, case sensitive)
  entries of 30 bytes: MD5 of the name (entry 0, the manifest: zeros), first block u32, size u40, file offset u40
  block sizes u16 each, 0 = 65536 bytes stored; then the data, in the order of the entries, nothing between
  manifest: the other names joined by '\n', no newline at the end
  each block is its own zlib stream: zlib, level 9, window 15, memLevel 8; stored raw when that is not smaller
  order of the members: contents.dat first, then in the order of contents.dat (most by name, a few cars not: no matter)
contents.dat: 44 bytes per member (all but itself): name[20], extension[8], u32 0, u32 LE size, u64 LE FILETIME
"""
import hashlib, os, struct, sys, zlib

BLOCK = 65536
SLOT = {'cars': (0x333333, 0x700000), 'rcars': (0x119999, 0x280000)}     # main, video: the numbers of FUN 0x1DC014
FIXED = 23200     # what the running car takes in the main slot besides its files and its instance (seen: 20,680 .. 22,450)


# ---- reading
class Packed:
    """a member as it stands in an archive: its size and its blocks, still compressed"""
    def __init__(self, size, blocks):
        self.size, self.blocks = size, blocks

    def data(self):
        out, left = [], self.size
        for r in self.blocks:
            want = min(BLOCK, left)
            if len(r) != want or (r[:2] == b'\x78\xda' and _inflates(r, want)):
                r = zlib.decompress(r)
            if len(r) != want:
                raise SystemExit('a block of %d instead of %d bytes' % (len(r), want))
            out.append(r)
            left -= want
        if left:
            raise SystemExit('%d bytes are missing' % left)
        return b''.join(out)


def read_packed(path):
    """-> (version, [(name, Packed)] in archive order without the manifest)"""
    f = open(path, 'rb')
    magic, ver, comp, toc, es, n, bs, flags = struct.unpack('>4sI4sIIIII', f.read(32))
    if magic != b'PSAR' or comp != b'zlib' or es != 30 or bs != BLOCK:
        raise SystemExit('%s: not a zlib psarc with 30 byte entries and blocks of 64 KB' % path)
    t = f.read(toc - 32)
    zt = struct.unpack('>%dH' % ((len(t) - 30 * n) // 2), t[30 * n:])
    out = []
    for i in range(n):
        e = t[30 * i:30 * i + 30]
        k, size, off = int.from_bytes(e[16:20], 'big'), int.from_bytes(e[20:25], 'big'), int.from_bytes(e[25:30], 'big')
        f.seek(off)
        out.append((e[:16], Packed(size, [f.read(z or bs) for z in zt[k:k + (size + bs - 1) // bs]])))
    names = out[0][1].data().decode('latin1').split('\n')
    if len(names) != n - 1:
        raise SystemExit('%s: %d names for %d entries' % (path, len(names), n - 1))
    for nm, (h, _) in zip(names, out[1:]):
        if hashlib.md5(nm.encode('latin1')).digest() != h:
            raise SystemExit('%s: name hash of %s differs' % (path, nm))
    return ver, [(nm, d) for nm, (_, d) in zip(names, out[1:])]


def read(path):
    """-> (version, [(name, bytes)] in archive order without the manifest)"""
    ver, mem = read_packed(path)
    return ver, [(n, d.data()) for n, d in mem]


def _inflates(r, want):
    try:
        return len(zlib.decompress(r)) == want
    except zlib.error:
        return False


# ---- writing
def squeeze(d):
    c = zlib.compressobj(9, zlib.DEFLATED, 15, 8)
    z = c.compress(d) + c.flush()
    return z if len(z) < len(d) else d


def build(members, ver=0x00010004):
    """members: [(name, bytes or Packed)] in the wanted order -> the archive"""
    man = '\n'.join(n for n, _ in members).encode('latin1')
    ents, sizes, data = [], [], []
    todo = [(bytes(16), man)] + [(hashlib.md5(n.encode('latin1')).digest(), d) for n, d in members]
    todo = [(h, d if isinstance(d, Packed) else Packed(len(d), [squeeze(d[o:o + BLOCK]) for o in range(0, len(d), BLOCK)]))
            for h, d in todo]
    toc = 32 + 30 * len(todo) + 2 * sum(len(d.blocks) for _, d in todo)
    off = toc
    for h, d in todo:
        ents.append(h + len(sizes).to_bytes(4, 'big') + d.size.to_bytes(5, 'big') + off.to_bytes(5, 'big'))
        for z in d.blocks:
            sizes.append(len(z) & 0xFFFF)                               # 65536 -> 0
            data.append(z)
            off += len(z)
    head = struct.pack('>4sI4sIIIII', b'PSAR', ver, b'zlib', toc, 30, len(ents), BLOCK, 0)
    return b''.join([head] + ents + [struct.pack('>%dH' % len(sizes), *sizes)] + data)


def add(path, files):
    """files: [(name, bytes, filetime)] -> (version, members) of the archive with these put in"""
    ver, mem = read_packed(path)
    if not mem or mem[0][0] != 'contents.dat':
        raise SystemExit('%s does not begin with contents.dat' % path)
    recs = [[n, size, t] for n, _, size, t in parse_contents(mem[0][1].data())]
    mem = dict(mem[1:])
    for n, d, t in files:
        old = [r for r in recs if r[0].lower() == n.lower()]
        if old:
            n = old[0][0]                                               # the spelling of the archive
            old[0][1:] = [len(d), t]
        else:
            recs.append([n, len(d), t])
        mem[n] = d
    return ver, [('contents.dat', contents(recs))] + list(mem.items())


def contents(files):
    """files: [(name.ext, size, filetime)] -> contents.dat"""
    out = b''
    for fn, size, ft in files:
        stem, _, ext = fn.rpartition('.')
        if not stem:
            stem, ext = fn, ''
        s, e = stem.encode('latin1'), ext.encode('latin1')
        if len(s) > 19 or len(e) > 7:
            raise SystemExit('%s: at most 19 letters for the name and 7 for the extension' % fn)
        out += s.ljust(20, b'\0') + e.ljust(8, b'\0') + struct.pack('<IIQ', 0, size, ft)
    return out


def parse_contents(d):
    r = []
    for i in range(0, len(d), 44):
        e = d[i:i + 44]
        stem, ext = (x.split(b'\0')[0].decode('latin1') for x in (e[:20], e[20:28]))
        r.append(((stem + '.' + ext if ext else stem),) + struct.unpack('<IIQ', e[28:44]))
    return r


def filetime(ns):
    return ns // 100 + 116444736000000000


def from_folder(folder, as_name=None, when=None, keep=False):
    fl = []
    for fn in os.listdir(folder):
        p = os.path.join(folder, fn)
        if not os.path.isfile(p) or fn == 'contents.dat':
            continue
        st, dot, ext = fn.rpartition('.')
        if not dot:
            raise SystemExit('%s has no extension' % fn)
        fl.append(((as_name or st) + '.' + ext, open(p, 'rb').read(), when or filetime(os.stat(p).st_mtime_ns)))
    if len({n for n, _, _ in fl}) != len(fl):
        raise SystemExit('two files with the same name in the archive')
    fl.sort(key=lambda x: x[0].lower())
    if keep:
        c = open(os.path.join(folder, 'contents.dat'), 'rb').read()
        order = [r[0] for r in parse_contents(c)]
        fl.sort(key=lambda x: order.index(x[0]))
    else:
        c = contents([(n, len(d), t) for n, d, t in fl])
    return [('contents.dat', c)] + [(n, d) for n, d, _ in fl]


# ---- checks
def check(members):
    """what the game's loader (0x36C714) and Chunk::init (0x3B4718) want; -> list of complaints"""
    bad, d = [], dict(members)
    if 'contents.dat' not in d:
        return ['no contents.dat: the loader gives up']
    if len(d['contents.dat']) % 44:
        bad.append('contents.dat is not a multiple of 44 bytes')
    for n, ptr, size, _ in parse_contents(d['contents.dat']):
        if n not in d:
            bad.append('contents.dat names %s, which is not in the archive' % n)
        elif len(d[n]) != size:
            bad.append('contents.dat says %d bytes for %s, it has %d' % (size, n, len(d[n])))
        if ptr:
            bad.append('contents.dat: pointer field of %s is not 0' % n)
    if not any(n.endswith('.ngp') for n in d):
        bad.append('no .ngp')
    return bad


def instance_size(ngp):
    """bytes the game takes once more for the running copy of the car: u16 at +0x22 of the export with the car's number"""
    best = 0
    t = 0xC + struct.unpack_from('>i', ngp, 0xC)[0]
    for i in range(struct.unpack_from('>I', ngp, t)[0]):
        q = t + 4 + 4 * i
        q += struct.unpack_from('>i', ngp, q)[0]
        num = struct.unpack_from('>H', ngp, q + 4)[0]
        if ngp[q] == 4 and num >= 900 and num != 971:
            best = max(best, struct.unpack_from('>H', ngp, q + 0x22)[0])
    return best


def fit(members, kind):
    """main: list head, files (each at a multiple of 128), running copy, FIXED (all measured in the snapshot runs/snap1/s.2)"""
    m, v = SLOT[kind]
    main = 4 + 0x1C + len(dict(members).get('contents.dat', b''))
    vram, inst = 4, 0
    for n, b in members:
        x = n.rsplit('.', 1)[-1]
        if n == 'contents.dat' or x in ('ptr', 'dram', 'pgm'):
            continue
        if x == 'vram':
            vram = (vram + 127 & -128) + len(b)
        else:
            main = (main + 127 & -128) + len(b)
        if x == 'ngp':
            inst = max(inst, instance_size(b))
    main += inst + FIXED
    vram += 128
    ok = main <= m and vram <= v
    return ok, '%-5s main %8d of %d (%5.1f %%, %8d left), video %8d of %d (%5.1f %%, %8d left)  %s' % (
        kind, main, m, 100 * main / m, m - main, vram, v, 100 * vram / v, v - vram, 'fits' if ok else 'TOO BIG')


def compare(path, out=None):
    ver, mem = read(path)
    new, old = build(mem, ver), open(path, 'rb').read()
    if out:
        open(out, 'wb').write(new)
    if new == old:
        return True, 'same, all %d bytes' % len(old)
    at = next((i for i in range(min(len(new), len(old))) if new[i] != old[i]), min(len(new), len(old)))
    return False, 'differs: %d / %d bytes, first at 0x%X' % (len(new), len(old), at)


def main(a):
    if len(a) < 2:
        raise SystemExit(__doc__)
    opt = {}
    pos = []
    i = 1
    while i < len(a):
        if a[i] in ('--as', '--time'):
            opt[a[i]] = a[i + 1]
            i += 2
        elif a[i].startswith('--'):
            opt[a[i]] = True
            i += 1
        else:
            pos.append(a[i])
            i += 1
    if a[0] == 'build':
        mem = from_folder(pos[0], opt.get('--as'), int(opt['--time'], 16) if '--time' in opt else None, '--keep-contents' in opt)
        bad = check(mem)
        if bad:
            raise SystemExit('\n'.join(bad))
        d = build(mem, 0x00010003 if '--v13' in opt else 0x00010004)
        open(pos[1], 'wb').write(d)
        print('%s: %d bytes, %d members' % (pos[1], len(d), len(mem)))
        for k in SLOT:
            print('  ' + fit(mem, k)[1])
    elif a[0] == 'add':
        fl = []
        for p in pos[2:]:
            st, dot, ext = os.path.basename(p).rpartition('.')
            fl.append(((opt.get('--as') or st) + '.' + ext, open(p, 'rb').read(),
                       int(opt['--time'], 16) if '--time' in opt else filetime(os.stat(p).st_mtime_ns)))
        ver, mem = add(pos[0], fl)
        d = build(mem, ver)
        open(pos[1], 'wb').write(d)
        print('%s: %d bytes, %d members' % (pos[1], len(d), len(mem)))
    elif a[0] == 'rebuild':
        ok, s = compare(pos[0], pos[1] if len(pos) > 1 else None)
        print(pos[0], s)
        return 0 if ok else 1
    elif a[0] == 'prove':
        bad = 0
        for p in pos:
            ok, s = compare(p)
            c = check(read(p)[1])
            bad += not ok
            print('%-60s %s%s' % (p[-60:], s, '' if not c else '   ' + '; '.join(c)), flush=True)
        print('%d archives, %d differ' % (len(pos), bad))
        return 1 if bad else 0
    elif a[0] == 'unpack':
        os.makedirs(pos[1], exist_ok=True)
        ver, mem = read(pos[0])
        times = {n: t for n, _, _, t in parse_contents(dict(mem)['contents.dat'])}
        for n, d in mem:
            p = os.path.join(pos[1], os.path.basename(n))
            open(p, 'wb').write(d)
            if n in times:
                u = (times[n] - 116444736000000000) * 100
                os.utime(p, ns=(u, u))
        print('%d members to %s' % (len(mem), pos[1]))
    elif a[0] == 'list':
        ver, mem = read(pos[0])
        print('%s version 0x%08X' % (pos[0], ver))
        for n, d in mem:
            print('  %10d  %s' % (len(d), n))
        for r in parse_contents(dict(mem)['contents.dat']):
            print('  contents.dat: %-24s %d %10d %016X' % r)
        for s in check(mem):
            print('  ' + s)
    elif a[0] == 'fit':
        mem = from_folder(pos[0]) if os.path.isdir(pos[0]) else read(pos[0])[1]
        for k in ([pos[1]] if len(pos) > 1 else SLOT):
            print(fit(mem, k)[1])
    else:
        raise SystemExit(__doc__)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
