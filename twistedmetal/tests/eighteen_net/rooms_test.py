# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Do the rooms of the tables that moved for 18 people meet, or meet memory that another file of ours takes? python -I tests/eighteen_net/rooms_test.py
rooms.txt: from, to (with the rows of 18 people), where it was (0: nowhere, new), name. Looked at: no two rooms meet, all lie in 7F400000..7F7FFFFF, the last four bits are the old ones (vectors); every address of that block in
src/ and in tools/eighteen.txt lies in a room; every other address of ours in src/ (71000000..7FDFFFFF) lies outside of the block. Ends with 1 when something is wrong. A new table: a line in rooms.txt, before it is built."""
import glob, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__)); T = os.path.normpath(HERE + '/../..'); LOW, HIGH = 0x7F400000, 0x7F800000; bad = []
rooms = sorted((int(l[:8], 16), int(l[9:17], 16), int(l[18:26], 16), l[27:].strip()) for l in open(HERE + '/rooms.txt', encoding='utf-8') if l.strip())
for (a, b, _, n), (c, d, _, m) in zip(rooms, rooms[1:]):
    if b > c: bad.append(f'{n} ({a:08X}..{b:08X}) and {m} ({c:08X}..{d:08X}) meet')
for a, b, o, n in rooms:
    if not LOW <= a < b <= HIGH: bad.append(f'{n}: {a:08X}..{b:08X} is not in the block')
    if o and (a ^ o) & 15 and '(bytes' not in n: bad.append(f'{n}: {o:08X} -> {a:08X}, the last four bits differ')
inside = lambda x: any(a <= x < b for a, b, _, _ in rooms); seen = 0
for f in sorted(glob.glob(glob.escape(T) + '/src/*.cpp') + glob.glob(glob.escape(T) + '/src/*.h')):
    s = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), open(f, encoding='utf-8', errors='replace').read(), flags=re.S)
    for i, l in enumerate(s.split('\n'), 1):
        for m in re.finditer(r'\b0x(7F[0-9A-Fa-f]{6})u\b', re.sub(r'//.*', '', l)):
            x = int(m.group(1), 16)
            if LOW <= x < HIGH and x != 0x7F7FFFFF: seen += 1; inside(x) or bad.append(f'{os.path.basename(f)}:{i}: {x:08X} lies in no room of rooms.txt')
moved = {}
for l in open(T + '/tools/eighteen.txt', encoding='utf-8'):
    p = l.rstrip('\n').split('\t')
    if len(p) > 2 and p[1] == 'shift': moved.setdefault(int(p[2], 16), p[0])
known = {(a - o) & 0xFFFFFFFF for a, _, o, _ in rooms if o}
for d, a in sorted(moved.items()):
    if abs(d) >= 0x1000000 and not {d & 0xFFFFFFFF, -d & 0xFFFFFFFF} & known: bad.append(f'eighteen.txt, {a}: moved by {d:X}, no room of rooms.txt is that far from its old place')
print('\n'.join(bad)); print(f'{len(rooms)} rooms, {seen} addresses in src, {len(moved)} distances, {len(bad)} wrong'); sys.exit(1 if bad else 0)
