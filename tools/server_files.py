# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""What the server has to know of a version's files (server/deploy/etc/files, option --files-file of calypso-server): the right sums of our program, the game's program, the new cars and the data.

  python -I -X utf8 tools/server_files.py <site folder> --version 1.1.8 --program twistedmetal/input/EBOOT.ELF --pack <release>/engine/newcars.pack --table twistedmetal/src/tm_files_table.h
         [--code FILE] [--own EXE]... [--must "exe program cars switches"] [--trial] --out FILE

exe       from the signed lists upload/update-list.txt and update-list-linux.txt, both signatures checked with the key of the launcher. --own: a program of our own that plays on the live server; its code is inside, the line says so.
program   the loaded part of the game's 1.06 program: ELF header, then each program header and its bytes; only from the right one (setup_game.PROGRAM_SHA1).
cars      SHA-256 over the 32-byte sums of the finished files of newcars.pack, in the order of newcars.stamp; only from the pack that is in the signed list.
data      tools/file_table.py --sum.
code      the sum in the head of game/code/<id>.dat, of one that was made the player's way (setup_player.py out of the finished package; the project's own game.dat is another one), or a text file with the 64 digits.
--must    the kinds that keep a player from the others when they are not right. Without it none does: the server only watches and counts. A kind without a value here is never put under must.
--trial   before the signing: reads list.json and list-linux.json instead; the output begins with NOT SIGNED, and no server takes it.
Nothing here signs or uploads anything."""
import argparse, hashlib, json, os, re, struct, sys, zipfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import file_table, setup_game, update_list as U
KINDS = ('exe', 'code', 'program', 'cars', 'data', 'memory', 'switches', 'extra'); EXE = 'engine/TwistedMetal.exe'; PACK = 'engine/newcars.pack'; HEX = re.compile(r'[0-9a-f]{64}\Z')

def stop(s): sys.exit('server_files: ' + s)

def lists(site, version, trial):
    """the lists of Windows and Linux, signed or (trial) not"""
    out = []
    for product, (plain, name, _) in U.PRODUCTS.items():
        p = os.path.join(site, plain) if trial else os.path.join(site, 'upload', name)
        if not os.path.isfile(p): stop('no %s: both halves of the release are needed' % p)
        b = open(p, 'rb').read()
        try: l = json.loads(b) if trial else U.opened(b, U.known())
        except ValueError as e: stop('%s is not signed with the key of the launcher, or damaged (%s)' % (p, e))
        if l['product'] != product or l['version'] != version: stop('%s is of %s %s, not of %s %s' % (p, l['product'], l['version'], product, version))
        out.append(l)
    return out

def of_all(ls, n):
    try: return list(dict.fromkeys(l['files'][n][1] for l in ls))
    except KeyError: stop('a list has no ' + n)

def program(p):
    if not os.path.isfile(p) or setup_game.program_sha1(p) != setup_game.PROGRAM_SHA1: stop('%s is not the program of update 1.06' % p)
    d = open(p, 'rb').read(); h = hashlib.sha256(d[:0x40]); at, = struct.unpack('>Q', d[0x20:0x28]); size, n = struct.unpack('>HH', d[0x36:0x3A])
    for i in range(n): ph = d[at + i * size:at + i * size + 56]; off, = struct.unpack('>Q', ph[8:16]); length, = struct.unpack('>Q', ph[32:40]); h.update(ph); h.update(d[off:off + length])
    return h.hexdigest()

def cars(p, right):
    if not os.path.isfile(p) or U.sha(p) not in right: stop('%s is not the pack of this release' % p)
    h = hashlib.sha256(); n = 0
    with zipfile.ZipFile(p) as z:
        for c in json.loads(z.read('set.json'))['cars']:
            b = z.read(c['car'] + '/fill.json'); files = json.loads(b)['files']
            if hashlib.sha256(b).hexdigest() != c['fill'] or len(files) != c['files']: stop('%s: %s/fill.json is another one than in set.json' % (p, c['car']))
            for f in files: h.update(bytes.fromhex(f['sha256'])); n += 1
    print('server_files: %d files of the new cars' % n); return h.hexdigest()

def code(p):
    b = open(p, 'rb').read(200)
    if b[:8] == b'CALYPSO1': return b[8:40].hex()
    s = b.decode('ascii', 'replace').strip().lower()
    if not HEX.match(s): stop('%s is no code file and no sum' % p)
    return s

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); ap.add_argument('site')
    for o in ('--version', '--program', '--pack', '--table', '--out'): ap.add_argument(o, required=True)
    ap.add_argument('--code'); ap.add_argument('--own', action='append', default=[]); ap.add_argument('--must', default=''); ap.add_argument('--trial', action='store_true'); a = ap.parse_args()
    if U.number(a.version.removesuffix('-test') if a.trial else a.version) is None: stop('no version: ' + a.version)
    must = a.must.replace(',', ' ').split()
    if bad := [k for k in must if k not in KINDS]: stop('no such kind: ' + ' '.join(bad))
    if 'extra' in must: stop('extra is only ever watched: overlays and drivers bring files of their own')
    ls = lists(a.site, a.version, a.trial); L = ['version ' + a.version, None] + ['exe ' + x for x in of_all(ls, EXE)]
    for p in a.own:
        if 'exe ' + (x := U.sha(p)) not in L and (y := 'exe %s inside' % x) not in L: L.append(y)
    L.append('program ' + program(a.program))
    if a.code: L.append('code ' + code(a.code))
    L += ['cars ' + cars(a.pack, of_all(ls, PACK)), 'data ' + file_table.data_sum(a.table)]
    have = {x.split()[0] for x in L if x} | {'memory', 'switches'}
    if lost := [k for k in must if k not in have]: stop('no value for %s: it cannot be under must' % ' '.join(lost))
    L[1] = ' '.join(['must'] + [k for k in KINDS if k in must]); L.insert(0, 'CALYPSO FILES 1'); L.append('END %d' % len(L))
    if os.path.normcase(os.path.abspath(a.out)).startswith(os.path.normcase(os.path.abspath(a.site)) + os.sep): stop('--out is not for the site folder: what lies there goes to the players')
    U.write(a.out, ''.join(x + '\n' for x in (['NOT SIGNED'] if a.trial else []) + L).encode('ascii'))
    print('server_files: %s%s, %d values, must: %s%s' % (a.version, ' (NOT SIGNED: a trial, no server takes it)' if a.trial else '', len(L) - 4, ' '.join(must) or 'nothing (it only watches)', '' if a.code else '; no value for code: it is only watched')); return 0

if __name__ == '__main__': sys.exit(main())
