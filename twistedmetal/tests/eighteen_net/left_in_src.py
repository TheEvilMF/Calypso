# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Does a file of ours still name a table that has moved for 18 people? python -I tests/eighteen_net/left_in_src.py [another folder twistedmetal]
Every number of src (and of the runtime beside it) that lies in one of old_tables.txt (from, to), also as a sum "0x015FB624u + 0x5A0"; allowed only in src/tm_eighteen.h, where both addresses stand. Colours and masks
(00FFxxxx, 0100xxxx, 0101xxxx) are not looked at: they fall into the block of the cars' records, whose first rows begin below them. Ends with 1 when it finds something."""
import glob, os, re, sys
HERE = os.path.dirname(os.path.abspath(__file__)); T = os.path.normpath(sys.argv[1] if len(sys.argv) > 1 else HERE + '/../..'); R = os.path.normpath(T + '/../ps3recomp')
old = [tuple(int(x, 16) for x in l.split()[:2]) for l in open(HERE + '/old_tables.txt') if l.strip()]
files = [f for d in (T + '/src', R + '/libs', R + '/runtime') for e in ('c', 'cpp', 'h', 'inc') for f in glob.glob(f'{glob.escape(d)}/**/*.{e}', recursive=True) if not re.search(r'[\\/](recomp|gen|spu_gen|tests)[\\/]', f) and not f.endswith(('tm_eighteen.h', '_hlsl.h', '_mesh.h', 'tm_files_table.h', 'stb_image.h', 'stb_image_write.h'))]
found = 0
for f in sorted(files):
    s = re.sub(r'/\*.*?\*/', lambda m: re.sub(r'[^\n]', ' ', m.group(0)), open(f, encoding='utf-8', errors='replace').read(), flags=re.S)
    for i, l in enumerate(s.split('\n'), 1):
        l = re.sub(r'//.*', '', l)
        for m in re.finditer(r'\b0x([0-9A-Fa-f]{7,8})u?\b(?:\s*\+\s*(0x[0-9A-Fa-f]+|\d+)u?\b(?!\s*\*))?', l):
            a = int(m.group(1), 16); sums = {a, a + int(m.group(2) or '0', 0)}
            for x in sums:
                if 0xFF0000 <= x <= 0x101FFFF: continue
                if any(lo <= x < hi for lo, hi in old): found += 1; print(f'{os.path.relpath(f, T)}:{i}: {x:08X}: {l[max(0, m.start() - 40):m.end() + 40].strip()}')
print(f'{len(files)} files, {len(old)} old tables, {found} left'); sys.exit(1 if found else 0)
