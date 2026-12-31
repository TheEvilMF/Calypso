#!/usr/bin/env python3
# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Reads the UDF 2.50 file system of a PS3 disc image (metadata partition included) and the region table of sector 0.
No decryption: works on a decrypted image, or as far as the plain regions go on an encrypted one. Read only.

    python -I udfmap.py <iso> [list|check <extracted PS3 root>|regions|vds]
"""
import os, struct, sys, hashlib

SEC = 2048


class Img:
    def __init__(self, path):
        self.f = open(path, 'rb'); self.size = os.path.getsize(path)

    def rd(self, lba, n=SEC):
        self.f.seek(lba * SEC); return self.f.read(n)


def regions(img):
    s = img.rd(0); n = struct.unpack('>I', s[:4])[0]
    b = struct.unpack(f'>{2*n}I', s[8:8 + 8 * n]); out = []
    for i in range(2 * n - 1):
        a, e, enc = (b[i] + 1, b[i + 1] - 1, True) if i % 2 else (b[i], b[i + 1], False)
        if e >= a: out.append((a, e, enc))
    return out


def tag(d):
    return struct.unpack('<H', d[:2])[0]


def dstr(b):          # OSTA compressed unicode without the length byte at the end
    if not b: return ''
    return b[1:].decode('utf-16-be') if b[0] == 16 else b[1:].decode('latin1')


class Udf:
    def __init__(self, img):
        self.i = img
        a = img.rd(256)
        assert tag(a) == 2, 'no anchor volume descriptor at sector 256'
        ln, lba = struct.unpack('<II', a[16:24])
        self.vds = (lba, ln); self.part = {}; self.lvd = None; self.names = {}
        for k in range(ln // SEC):
            d = img.rd(lba + k); t = tag(d)
            if t == 1: self.names['pvd'] = d
            if t == 5:
                num = struct.unpack('<H', d[22:24])[0]; st, n = struct.unpack('<II', d[188:196]); self.part[num] = (st, n)
            if t == 6: self.lvd = d
            if t == 8: break
        d = self.lvd
        self.volid = dstr(d[84:84 + max(0, d[84 + 127])] if d[84 + 127] else b'')
        self.bs = struct.unpack('<I', d[212:216])[0]
        ml, mn = struct.unpack('<II', d[264:272]); o = 440; self.maps = []
        for _ in range(mn):
            typ, l = d[o], d[o + 1]; m = d[o:o + l]; o += l
            if typ == 1:
                self.maps.append(('phys', struct.unpack('<H', m[4:6])[0]))
            else:
                ident = m[5:28].rstrip(b'\0').decode('latin1')
                pn = struct.unpack('<H', m[38:40])[0]
                mf, mm, bm = struct.unpack('<III', m[40:52])
                self.maps.append(('meta', pn, mf, mm, bm, ident))
        self.meta = None
        for m in self.maps:
            if m[0] == 'meta':
                st = self.part[m[1]][0]
                fe = img.rd(st + m[2]); self.metaicb = st + m[2]; self.metamirror = st + m[3]
                self.meta = [(st + l, n) for l, n, _ in self.allocs(fe, m[1])[1]]
        self.fsd = struct.unpack('<II H', d[248:258])   # length, lbn, partition ref

    def phys(self, ref, lbn):
        m = self.maps[ref]
        if m[0] == 'phys': return self.part[m[1]][0] + lbn
        off = lbn
        for st, n in self.meta:
            k = (n + SEC - 1) // SEC
            if off < k: return st + off
            off -= k
        raise ValueError('outside the metadata file')

    def allocs(self, fe, ref):
        t = tag(fe); assert t in (261, 266), f'not a file entry (tag {t})'
        fl = struct.unpack('<H', fe[34:36])[0] & 7
        size = struct.unpack('<Q', fe[56:64])[0]
        if t == 261: le, la = struct.unpack('<II', fe[168:176]); o = 176 + le
        else: le, la = struct.unpack('<II', fe[208:216]); o = 216 + le
        ad = fe[o:o + la]; out = []
        if fl == 3: return size, [], ad
        st = 8 if fl == 0 else 16
        for k in range(0, len(ad) - st + 1, st):
            if fl == 0: n, l = struct.unpack('<II', ad[k:k + 8]); r = ref
            else: n, l, r = struct.unpack('<IIH', ad[k:k + 10])
            typ, n = n >> 30, n & 0x3FFFFFFF
            if n == 0: break
            assert typ != 3, 'allocation extent chains are not handled'
            out.append((l, n, r))
        return size, out, None

    def read_file(self, fe, ref):
        r = self.allocs(fe, ref)
        if len(r) == 3 and r[2] is not None: return r[2][:r[0]]
        size, ex = r[0], r[1]
        return b''.join(self.i.rd(self.phys(rr, l), n) for l, n, rr in ex)[:size]

    def walk(self):
        n, l, r = self.fsd
        d = self.i.rd(self.phys(r, l)); assert tag(d) == 256
        rn, rl, rr = struct.unpack('<IIH', d[400:410])
        yield from self._dir(self.phys(rr, rl), rr, '')

    def _dir(self, icb, ref, pre):
        fe = self.i.rd(icb); data = self.read_file(fe, ref); o = 0
        while o + 38 <= len(data):
            assert tag(data[o:]) == 257
            ch = data[o + 18]; lfi = data[o + 19]
            n, l, r = struct.unpack('<IIH', data[o + 20:o + 30]); liu = struct.unpack('<H', data[o + 36:o + 38])[0]
            name = dstr(data[o + 38 + liu:o + 38 + liu + lfi]); step = (38 + liu + lfi + 3) & ~3; o += step
            if ch & 8 or ch & 4: continue
            q = self.phys(r, l); sub = self.i.rd(q)
            if ch & 2:
                yield (pre + name + '/', q, 0, [], True); yield from self._dir(q, r, pre + name + '/')
            else:
                a = self.allocs(sub, r); size = a[0]
                yield (pre + name, q, size, [(self.phys(rr, ll), nn) for ll, nn, rr in a[1]], False)


def where(regs, a, b):
    s = set()
    for x, y, enc in regs:
        if a <= y and b >= x: s.add('E' if enc else 'P')
    return ''.join(sorted(s)) or '?'


def main():
    img = Img(sys.argv[1]); cmd = sys.argv[2] if len(sys.argv) > 2 else 'list'
    regs = regions(img)
    if cmd == 'regions':
        for a, b, e in regs: print(f'{"encrypted" if e else "plain    "} {a:#9x}..{b:#9x}  {(b-a+1)*SEC:>14,} bytes')
        return
    u = Udf(img)
    if cmd == 'vds':
        print('VDS at', u.vds, 'partitions', {k: (hex(v[0]), v[1]) for k, v in u.part.items()}, 'maps', u.maps, 'block', u.bs, 'volume', repr(u.volid))
        print('metadata file entry at', hex(u.metaicb), where(regs, u.metaicb, u.metaicb), 'mirror', hex(u.metamirror), where(regs, u.metamirror, u.metamirror))
        for st, n in u.meta: print('  metadata extent', hex(st), n, 'bytes', where(regs, st, st + n // SEC - 1))
        return
    if cmd == 'list':
        for p, icb, size, ex, isdir in u.walk():
            w = 'dir' if isdir else ','.join(where(regs, l, l + (n + SEC - 1) // SEC - 1) for l, n in ex)
            print(f'{ex[0][0] if ex else 0:>8} {size:>12} {len(ex):>3} {where(regs, icb, icb)} {w:<6} {p}')
        return
    if cmd == 'check':
        root = sys.argv[3]; bad = 0; n = 0; tot = 0; want = set()
        for p, icb, size, ex, isdir in u.walk():
            if isdir: continue
            want.add(p.lower()); q = os.path.join(root, *p.split('/')); n += 1; tot += size
            if not os.path.isfile(q): print('missing on disk:', p); bad += 1; continue
            if os.path.getsize(q) != size: print('size differs:', p, size, os.path.getsize(q)); bad += 1
        print(n, 'files,', tot, 'bytes in the image;', bad, 'differences')


if __name__ == '__main__':
    main()
