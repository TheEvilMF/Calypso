# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
# Which PS3 disc is this image, is all of it there, and is it locked?   python -I -X utf8 disc_id.py <image.iso or image.iso.0> [32 letters of a key]
# Reads only. The rule for the setup (DESIGN.md, B1 and B3); disc_test.py beside it makes small images of every kind and checks the answers.
#   1. The FILE SYSTEM and PS3_GAME/PARAM.SFO say what it is. Sector 1 ("PlayStation3" + product code) and sector 0 (table of the open regions) are there on a dump, not on an image an
#      ordinary program made from a folder: they only add something, they never decide. No table = nothing on it can be unlocked.
#   2. Locked is decided by the CONTENTS: several known files, each begins with a public mark of its format. One that can be read = not locked (4 to 8 bytes do not fit by chance). A program
#      that is unlocked already (ELF instead of SCE) counts as readable. Files that are not on this disc do not count, so a disc without LIC.DAT is no special case.
#   3. A key fits when the same files begin with their marks after unlocking: two of them, or the only one there is.
import os, struct, sys, time
S = 2048
KNOWN = (('PS3_GAME/USRDIR/EBOOT.BIN', (b'SCE\0', b'\x7fELF')), ('PS3_GAME/LICDIR/LIC.DAT', (b'PS3LICDA',)), ('PS3_GAME/USRDIR/ui/ui.psarc', (b'PSAR',)), ('PS3_GAME/USRDIR/cars/ambu.psarc', (b'PSAR',)),
         ('PS3_GAME/USRDIR/levels/desboss2.psarc', (b'PSAR',)), ('PS3_GAME/USRDIR/movies/c1.avi', (b'RIFF',)), ('PS3_GAME/USRDIR/movies/unlock.avi', (b'RIFF',)),
         ('PS3_GAME/USRDIR/audio/streams/music/airbourne_raise_the_flag_mc2.xvag', (b'XVAG',)))

class Image:                                      # one file, or its parts x.iso.0 x.iso.1 ... read as one
    def __init__(s, p):
        ps = [p]
        if p[-2:] == '.0': ps = [p]; [ps.append(p[:-1] + str(i)) for i in range(1, 100) if os.path.isfile(p[:-1] + str(i)) and len(ps) == i]
        s.parts = [(open(x, 'rb'), os.path.getsize(x)) for x in ps]; s.size = sum(n for _, n in s.parts)
    def rd(s, lba, n=S):
        at, out = lba * S, b''
        for f, size in s.parts:
            if n and at < size: f.seek(at); b = f.read(min(n, size - at)); out += b; n -= len(b); at += len(b)
            at -= size
            if at < 0: break
        return out

def iso_files(im):
    """name -> (sector, bytes) from ISO9660, by the Joliet names when they are there. None: no such file system."""
    pick = None
    for k in range(16, 32):
        d = im.rd(k)
        if d[1:6] != b'CD001' or d[0] == 255: break
        if d[0] == 1 and not pick: pick = (d, 'latin1')
        if d[0] == 2 and d[88:91] in (b'%/@', b'%/C', b'%/E'): pick = (d, 'utf-16-be')
    if not pick: return None, None
    d, enc = pick; out, todo = {}, [('', *struct.unpack('<I', d[158:162]), *struct.unpack('<I', d[166:170]))]; seen = set()
    while todo:
        pre, lba, size = todo.pop()
        if lba in seen: continue
        seen.add(lba); b = im.rd(lba, size); i = 0
        while i < len(b):
            l = b[i]
            if l == 0: i = (i // S + 1) * S; continue
            e = b[i:i + l]; i += l; raw = e[33:33 + e[32]]
            if raw in (b'\0', b'\1'): continue
            n = pre + raw.decode(enc, 'replace').split(';')[0].rstrip('.'); a, z = struct.unpack('<I', e[2:6])[0], struct.unpack('<I', e[10:14])[0]
            if e[25] & 2: todo.append((n + '/', a, z))
            else: out[n] = (a, z)
    return out, 'Joliet' if enc != 'latin1' else 'ISO9660'

def files(im, path):
    f, how = iso_files(im)
    if f is None or not any(n.upper().startswith('PS3_GAME/') for n in f):     # UDF only (some programs), or the plain list is a stub that says "you need UDF"
        try:
            sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import udfmap; u = udfmap.Udf(im); g = {p: (ex[0][0] if ex else 0, size) for p, _, size, ex, isdir in u.walk() if not isdir}
            if g: return g, 'UDF'
        except Exception: pass
    return f or {}, how

def sfo(d):
    out = {}
    if d[:4] != b'\0PSF': return out
    kt, dt, cnt = struct.unpack('<III', d[8:20])
    for i in range(cnt):
        ko, fmt, ln, _, do = struct.unpack('<HHIII', d[20 + i * 16:36 + i * 16]); k = d[kt + ko:d.index(b'\0', kt + ko)].decode()
        if k in ('TITLE', 'TITLE_ID', 'VERSION', 'APP_VER', 'CATEGORY'): out[k] = d[dt + do:dt + do + ln].rstrip(b'\0').decode('utf8', 'replace')
    return out

def table(im):                                    # the open regions, or none when sector 0 is not such a table
    s0 = im.rd(0); n = struct.unpack('>I', s0[:4])[0]
    if not 1 <= n <= 127: return []
    r = [struct.unpack('>II', s0[8 + i * 8:16 + i * 8]) for i in range(n)]
    return r if r[0][0] == 0 and all(a <= b for a, b in r) and all(r[i][1] < r[i + 1][0] for i in range(n - 1)) else []

def unlock(key, lba, b):
    from Crypto.Cipher import AES
    return AES.new(key, AES.MODE_CBC, bytes(12) + struct.pack('>I', lba)).decrypt(b)

def main(p, key=None):
    t = time.perf_counter(); im = Image(p); out = {}; fs, how = files(im, p); up = {n.upper(): v for n, v in fs.items()}
    out['file system'], out['files'] = how, len(fs); s1 = im.rd(1)
    if s1[:12] == b'PlayStation3': out['product code'] = s1[16:32].decode('ascii', 'replace').strip()
    if not any(n.startswith('PS3_GAME/') for n in up): return {**out, 'answer': 'not a PS3 game' if 'product code' not in out else 'a PS3 disc without PS3_GAME'}
    e = up.get('PS3_GAME/PARAM.SFO')
    if e: out.update(sfo(im.rd(e[0], e[1])))
    end = max((a * S + z for a, z in fs.values() if z), default=0); out['needs bytes'], out['has bytes'], out['complete'] = end, im.size, im.size >= end
    out['open regions'] = plain = table(im); closed = lambda a: bool(plain) and not any(x <= a <= y for x, y in plain)
    have = [(n, up[n.upper()][0], m) for n, m in KNOWN if n.upper() in up and up[n.upper()][1] and (up[n.upper()][0] + 1) * S <= im.size]
    begins = lambda b, m: any(b.startswith(x) for x in m)
    ok = [begins(im.rd(a), m) for n, a, m in have]; out['known files on it'], out['of them readable now'] = len(have), sum(ok)
    if have and not any(ok):
        shut = [(a, m) for n, a, m in have if closed(a)]; out['locked'] = 'yes' if shut else 'yes, and no key can help: it was made from files that were still locked'
        if key and shut:
            fit = sum(begins(unlock(key, a, im.rd(a)), m) for a, m in shut); out['the key fits'] = fit >= min(2, len(shut)); out['opened by it'] = f'{fit} of {len(shut)}'
    else: out['locked'] = 'no' if have else 'not known: none of the known files is on it'
    out['ms'] = round((time.perf_counter() - t) * 1000, 1)
    return out

if __name__ == '__main__':
    if len(sys.argv) not in (2, 3) or not os.path.isfile(sys.argv[1]): sys.exit('usage: disc_id.py <disc image, .iso> [key, 32 letters]   (says which PS3 disc it is, also when it is locked; reads only)')
    for k, v in main(sys.argv[1], bytes.fromhex(sys.argv[2]) if len(sys.argv) > 2 else None).items(): print(f'{k:24} {v}')
