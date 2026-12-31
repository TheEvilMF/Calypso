# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""What is in a .NET program that is one file. Its assemblies are compressed (EnableCompressionInSingleFile), so a search in the file itself sees nothing of them: that search let the update test's launcher through.
  python -I tools/linux/bundle.py <launcher>        lists what is in it"""
import struct, sys, zlib
MARK = bytes.fromhex('8b1202b96a612038727b930214d7a03213f5b9e6efae3318ee3b2dce24b36aae')      # SHA-256 of ".net core bundle\n"; the eight bytes before it say where the list begins

def files(path):
    """[(name, content)] of every file in it, unpacked; the program itself, without them, is the first"""
    b = open(path, 'rb').read(); i = b.find(MARK)
    if i < 8: raise ValueError('no .NET program in one file: ' + path)
    at = struct.unpack_from('<q', b, i - 8)[0]
    if not 0 < at < len(b): raise ValueError('nothing is in this program: ' + path)
    def text():
        nonlocal at
        n = b[at]; at += 1
        if n & 0x80: n = n & 0x7F | b[at] << 7; at += 1
        at += n; return b[at - n:at].decode()
    major, _, count = struct.unpack_from('<IIi', b, at); at += 12; text()
    if major != 6: raise ValueError('bundle %d: this knows only 6' % major)
    at += 40; out = []; first = len(b)
    for _ in range(count):
        start, size, packed = struct.unpack_from('<qqq', b, at); at += 25; name = text(); d = b[start:start + (packed or size)]; first = min(first, start)
        if packed: d = zlib.decompress(d, -15)
        if len(d) != size: raise ValueError('not whole: ' + name)
        out.append((name, d))
    return [('', b[:first])] + out

def finds(data, word):
    """in one of the two ways .NET and C write text"""
    return word.encode() in data or word.encode('utf-16-le') in data

if __name__ == '__main__':
    for n, d in files(sys.argv[1]): print('%10d  %s' % (len(d), n or '(the program)'))
