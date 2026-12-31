# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""PlayStation .psarc archives (zlib): psarc.py list <file.psarc> [filter]
                                        psarc.py get <file.psarc> <out dir> <substring> [...]
For reading the game's own files (launcher art): output is the player's game data, keep it out of the repo."""
import os, struct, sys, zlib


def open_psarc(path):
    f = open(path, 'rb')
    h = f.read(32)
    magic, ver, comp, toc_len, ent_size, n, block, flags = struct.unpack('>4sI4sIIIII', h)
    assert magic == b'PSAR', 'not a psarc'
    toc = f.read(toc_len - 32)
    ents = []
    for i in range(n):
        e = toc[i * ent_size:(i + 1) * ent_size]
        blk = struct.unpack('>I', e[16:20])[0]
        size = int.from_bytes(e[20:25], 'big'); off = int.from_bytes(e[25:30], 'big')
        ents.append((blk, size, off))
    nbytes = 2 if block <= 65536 else (3 if block <= 16777216 else 4)
    zs_raw = toc[n * ent_size:]
    zsizes = [int.from_bytes(zs_raw[i:i + nbytes], 'big') for i in range(0, len(zs_raw) - nbytes + 1, nbytes)]
    def read(i):
        blk, size, off = ents[i]
        out = bytearray(); f.seek(off)
        while len(out) < size:
            z = zsizes[blk]; blk += 1
            raw = f.read(z if z else block)
            if z and raw[:2] in (b'\x78\xda', b'\x78\x9c', b'\x78\x01', b'\x78\x5e'):
                out += zlib.decompress(raw)
            else:
                out += raw
        return bytes(out[:size])
    names = [''] + read(0).decode('utf-8', 'replace').split('\n')
    return names, ents, read


def main():
    cmd, path = sys.argv[1], sys.argv[2]
    names, ents, read = open_psarc(path)
    if cmd == 'list':
        flt = sys.argv[3].lower() if len(sys.argv) > 3 else ''
        for i in range(1, len(ents)):
            if flt in names[i].lower(): print('%10d  %s' % (ents[i][1], names[i]))
    elif cmd == 'get':
        out = sys.argv[3]; os.makedirs(out, exist_ok=True)
        for i in range(1, len(ents)):
            if any(s.lower() in names[i].lower() for s in sys.argv[4:]):
                p = os.path.join(out, names[i].replace('/', '_').lstrip('_'))
                open(p, 'wb').write(read(i)); print('got', names[i], ents[i][1])


if __name__ == '__main__':
    main()
