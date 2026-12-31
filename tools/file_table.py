# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The sums of the disc's and the update's files that decide how the game plays: twistedmetal/src/tm_files_table.h, for the check of the files (tm_files.cpp) and for tools/server_files.py.

  python -I -X utf8 tools/file_table.py <game folder: PS3_GAME and game/BCUS98106 in it> --out <tm_files_table.h>
  python -I -X utf8 tools/file_table.py --sum <tm_files_table.h>        prints the `data` value of the server's list

A row is {u64 name, u32 size, u8 sum[16]}. name: the first 8 bytes, little endian, of the SHA-256 of the path (as in tools/player/disc.crc; no name of the game's stands in the header). sum: the first 16 bytes of the
SHA-256 of the file. Two halves, each in the order of the numbers `name`: files of the disc, 'PS3_GAME/USRDIR/...', then files of the update, 'USRDIR/...' (below game/BCUS98106).
data = SHA-256 over the 16 bytes of every row, in the order of the rows.
A file is taken only when its size and its CRC are the ones in disc.crc / update.crc: a changed copy makes no table. In it is what `wanted` says: car skins, sounds and films are not."""
import argparse, hashlib, os, re, struct, sys, zlib
HERE = os.path.dirname(os.path.abspath(__file__)); ROW = re.compile(r'^\s*\{ 0x([0-9a-f]{16})ull, (\d+)u, \{ ((?:0x[0-9a-f]{2}, ){15}0x[0-9a-f]{2}) \} \},', re.M)
PSARC = ('cars', 'rcars', 'mplevels', 'chars', 'globals', 'ui'); ALL = ('pts', 'tea'); LTN = ('levels', 'mplevels', 'ui')

def name_no(p): return struct.unpack('<Q', hashlib.sha256(p.encode()).digest()[:8])[0]
def wanted(p):
    """p: below USRDIR, with /"""
    top, _, rest = p.partition('/')
    return bool(rest) and (top in ALL or top in PSARC and p.endswith('.psarc') or top in LTN and p.endswith('.ltn') or p == 'globals/texshare.stt')

def half(folder, before, crc):
    """[(name, size, sum, path)] of the files below <folder>, whose paths begin with <before>"""
    with open(os.path.join(HERE, 'player', crc), 'rb') as f: know = {n: (s, c) for n, s, c in struct.iter_unpack('<QQI', f.read())}
    rows = []; usr = os.path.join(folder, *before.split('/'))
    if not os.path.isdir(usr): sys.exit('file_table: no folder ' + usr)
    for d, _, names in os.walk(usr):
        for f in names:
            p = os.path.join(d, f); r = os.path.relpath(p, usr).replace('\\', '/')
            if not wanted(r): continue
            n = name_no(before + '/' + r); h = hashlib.sha256(); c = size = 0
            with open(p, 'rb') as o:
                while b := o.read(1 << 20): h.update(b); c = zlib.crc32(b, c); size += len(b)
            if know.get(n) != (size, c): sys.exit('file_table: %s is not as in tools/player/%s: this copy of the game makes no table' % (p, crc))
            rows.append((n, size, h.digest()[:16], r))
    rows.sort()
    if len({x[0] for x in rows}) != len(rows): sys.exit('file_table: two names with one number')
    return rows

def read(path):
    """(rows of the disc, rows of the update) of a header: [(name, size, sum)]"""
    t = open(path, encoding='utf-8').read(); rows = [(int(a, 16), int(b), bytes(int(x, 16) for x in c.split(', '))) for a, b, c in ROW.findall(t)]
    said = {k: int(v) for k, v in re.findall(r'constexpr unsigned TM_FILES_(DISC|UPDATE) = (\d+);', t)}
    if len(said) != 2 or not rows or len(rows) != said['DISC'] + said['UPDATE'] or t.count('ull,') != len(rows): sys.exit('file_table: %s is no whole table' % path)
    return rows[:said['DISC']], rows[said['DISC']:]

def data_sum(path): return hashlib.sha256(b''.join(r[2] for h in read(path) for r in h)).hexdigest()

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); ap.add_argument('game', nargs='?'); ap.add_argument('--out'); ap.add_argument('--sum'); a = ap.parse_args()
    if a.sum: print(data_sum(a.sum)); return 0
    if not a.game or not a.out: ap.error('the game folder and --out')
    disc = half(a.game, 'PS3_GAME/USRDIR', 'disc.crc'); update = half(os.path.join(a.game, 'game', 'BCUS98106'), 'USRDIR', 'update.crc')
    line = lambda r: '    { 0x%016xull, %du, { %s } },\n' % (r[0], r[1], ', '.join('0x%02x' % b for b in r[2]))
    s = ('/* made by tools/file_table.py, not by hand: size and sum of the files that decide how the game plays, first those of the disc (PS3_GAME/USRDIR/...), then those of the update (USRDIR/...), each in the order of `name`.\n'
         '   name: the first 8 bytes, little endian, of the SHA-256 of the path. sum: the first 16 bytes of the SHA-256 of the file. */\n#pragma once\n#include <cstdint>\nstruct TmFileRow { uint64_t name; uint32_t size; uint8_t sum[16]; };\n'
         'constexpr unsigned TM_FILES_DISC = %d;\nconstexpr unsigned TM_FILES_UPDATE = %d;\nconstexpr TmFileRow TM_FILES_TABLE[TM_FILES_DISC + TM_FILES_UPDATE] = {\n' % (len(disc), len(update)) + ''.join(map(line, disc)) + ''.join(map(line, update)) + '};\n')
    with open(a.out + '.new', 'w', encoding='utf-8', newline='\r\n') as f: f.write(s)
    if any(x[:3] != y for h, g in zip((disc, update), read(a.out + '.new')) for x, y in zip(h, g)): sys.exit('file_table: what was written is not what was meant')
    os.replace(a.out + '.new', a.out); n = disc + update
    print('file_table: %d files (%d of the disc, %d of the update), %.0f MB, %d bytes in the program' % (len(n), len(disc), len(update), sum(r[1] for r in n) / 1e6, len(n) * 32)); print('data ' + data_sum(a.out)); return 0

if __name__ == '__main__': sys.exit(main())
