"""The signed list of a version, which every player's Calypso asks for (launcher/Services/Updater.cs), and what has to lie beside it: the files of a release on GitHub.

  python -I -X utf8 tools/update_list.py newkey <file outside the project>      once: makes the key and prints the line for Paths.UpdateKey. It asks for a password.
  python -I -X utf8 tools/make_release.py ... --site <folder> --news "..." --news "..."      writes upload/update-*.zip and list.json (not signed yet)
  python -I -X utf8 tools/update_list.py sign <site folder> --key <key file>     looks through it, asks for the password once, writes upload/update-list.txt, and upload/update-list-linux.txt when the folder has a Linux half
  python -I -X utf8 tools/update_list.py check <site folder>                     is it signed with the key that the launcher knows, is every file there?

What goes to the players: everything in upload/, into ONE release that is published when all of it is there. The launcher asks for .../releases/latest/download/update-list.txt. list.json stays here.
The Linux Calypso has a list of its own, update-list-linux.txt (tools/linux/make_player.py --site), in the SAME site folder: list-linux.json beside list.json, one upload/ for both.
One `sign` signs both or none of them, and only when both are of the same version; `check` checks both, and that the AppImage lies there, too. A pack that both need is the same file. Neither half touches the other's files.
Nothing here uploads anything. GitHub knows no folders and at most 1000 files for each release, so the files travel in packs (zip files, one for each large file, one for each kind of small ones). A pack's
name has its content's checksum in it: what has not changed keeps its name, and a name never means two things. The list has the checksum of every pack and of every file.
The key: without it nobody can send the players a program, with it anybody can. It belongs on a stick or in a password safe, never in the project folder, never on the server.
Lost: a new launcher has to be downloaded by hand once. The list: launcher/Services/UpdateList.cs."""
import argparse, base64, getpass, hashlib, json, os, re, shutil, sys, time, zipfile
from concurrent.futures import ThreadPoolExecutor
from Crypto.Hash import SHA256
from Crypto.PublicKey import ECC
from Crypto.Signature import DSS
MARK = 'CALYPSO-UPDATE-1'; HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); PATHS = os.path.join(HERE, 'launcher', 'Services', 'Paths.cs')
NAME = re.compile(r'[A-Za-z0-9_+@()~,=. \-]+(/[A-Za-z0-9_+@()~,=. \-]+)*\Z'); DEVICE = re.compile(r'(?i)(con|prn|aux|nul|com\d|lpt\d|conin\$|conout\$)(\.|\Z)')

def number(v):
    m = re.match(r'(\d{1,4})\.(\d{1,4})\.(\d{1,4})\Z', v or ''); return tuple(map(int, m.groups())) if m else None

def ours(p):
    """UpdateList.Ours, the same rules: what an update may touch"""
    parts = p.split('/')
    if not p or len(p) > 200 or not NAME.match(p) or any(n[-1] in '. ' or n[0] == ' ' or DEVICE.match(n) for n in parts): return False
    return parts[0] in ('engine', 'ui', 'licenses', 'balance') or p == 'mods/README.txt' if len(parts) > 1 else p == 'Calypso.exe' or p.endswith(('.txt', '.example'))

PRIVATE = re.compile(r'(?i)(^|/)(calypso[._-]?key\b[^/]*|[^/]*\.(pem|key|pfx|p12)|calypso\.json[^/]*|(setup|house)\.json|input\.cfg|update_key[^/]*)$|^(saves|designs|last_match|game|newcars|othercars|evilhd|cache)/')
def private(names):
    """what one PC has made for itself: the number a player's name hangs on (calypso.key), keys, settings, saves, designs. Never in a package, a pack or the AppImage, wherever it lies in there; every tool that puts one together asks this."""
    return sorted(n for n in names if PRIVATE.search(n.replace('\\', '/')))

def sha(p):
    with open(p, 'rb') as f: return hashlib.file_digest(f, 'sha256').hexdigest()

def write(p, b):
    with open(p + '.new', 'wb') as f: f.write(b); f.flush(); os.fsync(f.fileno())
    os.replace(p + '.new', p)

LARGE = 1000000; LIST = 'update-list.txt'
LINUX = 'engine/linux/calypso'      # the launcher of the Linux package, in the place of Calypso.exe (UpdateList.Launcher)
PRODUCTS = {'Calypso': ('list.json', LIST, 'last-list.txt'), 'Calypso-Linux': ('list-linux.json', 'update-list-linux.txt', 'last-list-linux.txt')}      # not signed, signed, the one signed before
APPIMAGE = 'Calypso-x86_64.AppImage'      # its name in a release: the same in every one, so that a link to the newest stays right (as with Calypso-Setup.exe)
def pack_of(n, size):
    """which pack a file travels in: what changes together lies together, and what is large lies alone"""
    if size >= LARGE: return re.sub(r'[^a-z0-9]+', '-', n.rsplit('/', 1)[-1].lower().rsplit('.', 1)[0])[:40].strip('-')
    for top, name in (('engine/kit/python/', 'kit-python'), ('engine/kit/clang/', 'kit-tools'), ('engine/kit/rust/', 'kit-tools'), ('engine/kit/', 'kit-source'), ('licenses/', 'licenses')):
        if n.startswith(top): return name
    if n.startswith('ui/'): return 'pages' if n.endswith(('.js', '.css', '.html')) else 'pictures'
    return 'engine' if n.startswith('engine/') and n.endswith(('.exe', '.dll')) else 'small'

def packs(calypso, files, up):
    """upload/update-<kind>-<checksum>.zip; {name: [bytes, sha256, [sha256 of each file in it]]}. The same files make the same pack. Four are made at a time (packing is most of the work of a release)."""
    kinds = {}; seen = set()
    for n, (size, h) in sorted(files.items()):
        if h not in seen: seen.add(h); kinds.setdefault(pack_of(n, size), []).append((h, n))
    def one(kind, inside):
        t = os.path.join(up, 'new-%s.tmp' % kind)
        with zipfile.ZipFile(t, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for h, n in sorted(inside):
                i = zipfile.ZipInfo(h); i.compress_type = zipfile.ZIP_DEFLATED; i._compresslevel = 9
                with open(os.path.join(calypso, *n.split('/')), 'rb') as f, z.open(i, 'w', force_zip64=files[n][0] >= 2 << 30) as o: shutil.copyfileobj(f, o, 1 << 20)
        s = sha(t); name = 'update-%s-%s.zip' % (kind, s[:16]); p = os.path.join(up, name)
        if os.path.isfile(p) and sha(p) == s: os.remove(t)      # the other half has made it: it stays as it is
        else: os.replace(t, p)
        return name, [os.path.getsize(os.path.join(up, name)), s, [h for h, _ in sorted(inside)]]
    with ThreadPoolExecutor(4) as x: return dict(x.map(lambda k: one(*k), kinds.items()))

def site(calypso, out, news, appimage=None):
    """upload/ and list.json of the release in the folder `calypso`. appimage (Linux): the oldest AppImage that is still good; who has an older one is told to load a new one"""
    if appimage and number(appimage) is None: sys.exit('update_list: no version: ' + appimage)
    news = [n.strip() for n in news or []]; r = json.load(open(os.path.join(calypso, 'engine', 'release.json'), encoding='utf-8')); files = {}
    if not 1 <= len(news) <= 2 or any(not 0 < len(n) <= 90 for n in news): sys.exit('update_list: one or two lines of news, at most 90 letters each (--news)')
    up = os.path.join(out, 'upload'); os.makedirs(up, exist_ok=True)
    product = 'Calypso-Linux' if os.path.isfile(os.path.join(calypso, *LINUX.split('/'))) else 'Calypso'; plain, name, last = PRODUCTS[product]
    if os.path.isfile(os.path.join(up, name)): os.replace(os.path.join(up, name), os.path.join(out, last))      # (an old list beside new packs must not be uploaded by mistake)
    others = {p for k, (o, _, _) in PRODUCTS.items() if k != product and os.path.isfile(os.path.join(out, o)) for p in json.load(open(os.path.join(out, o), encoding='utf-8'))['packs']}
    for f in os.listdir(up):
        if re.match(r'update-.*\.zip\Z', f) and f not in others: os.remove(os.path.join(up, f))
    for d, _, names in os.walk(calypso):
        for f in names:
            p = os.path.join(d, f); n = os.path.relpath(p, calypso).replace('\\', '/')
            if private([n]): sys.exit('update_list: %s belongs to one PC and goes to nobody' % n)
            if not ours(n): sys.exit('update_list: an update may not touch %s (UpdateList.Ours and ours() here)' % n)
            files[n] = [os.path.getsize(p), sha(p)]
    if len({n.lower() for n in files}) != len(files): sys.exit('update_list: two files with the same name')
    had = packs(calypso, files, up)
    write(os.path.join(out, plain), json.dumps({'product': product, 'version': r['version'], 'id': r['id'], 'date': time.strftime('%Y-%m-%d'), 'news': news, **({'appimage': appimage} if appimage else {}), 'packs': had, 'files': dict(sorted(files.items()))}, indent=0).encode())
    print('update_list: %s, %d files in %d packs, %.1f MB in %s. Not signed yet: tools/update_list.py sign' % (r['version'], len(files), len(had), sum(x[0] for x in had.values()) / 1e6, up))

def seal(raw, key): return (MARK + ' ' + base64.b64encode(DSS.new(key, 'deterministic-rfc6979').sign(SHA256.new((MARK + '\n').encode() + raw))).decode() + '\n').encode() + raw

def opened(b, pub):
    """the list in b, or an exception"""
    head, raw = b.split(b'\n', 1); mark, sig = head.decode().split(' ')
    if mark != MARK: raise ValueError('no list')
    DSS.new(ECC.import_key(base64.b64decode(pub)), 'fips-186-3').verify(SHA256.new((MARK + '\n').encode() + raw), base64.b64decode(sig)); return json.loads(raw)

def public(key): return base64.b64encode(key.public_key().export_key(format='DER')).decode()
def known(): return re.search(r'UpdateKey = "([^"]*)"', open(PATHS, encoding='utf-8').read())[1]

def missing(s, l):
    bad = [p for p, (n, h, _) in l['packs'].items() if not os.path.isfile(f := os.path.join(s, 'upload', p)) or os.path.getsize(f) != n or sha(f) != h]; inside = {h for x in l['packs'].values() for h in x[2]}
    return bad + [p for p, (_, h) in l['files'].items() if h not in inside]

def halves(s):
    """[(raw, list, where the signed one goes, the ones signed before)] of what lies in the site folder: Windows, Linux or both"""
    have = []
    for product, (plain, name, last) in PRODUCTS.items():
        if not os.path.isfile(p := os.path.join(s, plain)): continue
        raw = open(p, 'rb').read(); l = json.loads(raw)
        if l['product'] != product: sys.exit('update_list: %s is of %s' % (plain, l['product']))
        have.append((raw, l, os.path.join(s, 'upload', name), [q for q in (os.path.join(s, 'upload', name), os.path.join(s, last)) if os.path.isfile(q)]))
    if not have: sys.exit('update_list: no list.json in ' + s)
    if len({l['version'] for _, l, _, _ in have}) > 1: sys.exit('update_list: Windows is %s and Linux is %s here: both go into one release, make the older half anew' % tuple(l['version'] for _, l, _, _ in have))
    return have

def sign(s, key, pub):
    """both halves are looked through before the first is written"""
    have = halves(s)
    if pub != public(key): sys.exit('update_list: the launcher knows another key (Paths.UpdateKey): nobody could take this update')
    signed = {n for raw, _, n, _ in have if os.path.isfile(n) and open(n, 'rb').read() == seal(raw, key)}      # (the half that was signed before the other one came: it stays)
    for raw, l, new, last in have:
        if new in signed: last = []
        v = number(l['version'])
        if v is None: sys.exit('update_list: %s is a test, not a version for players' % l['version'])
        if 'appimage' in l and number(l['appimage']) > v: sys.exit('update_list: an AppImage of %s does not exist yet: this is %s' % (l['appimage'], l['version']))
        if bad := [p for p in l['files'] if not ours(p)] + missing(s, l): sys.exit('update_list: %s: missing or not as in the list: %s' % (l['product'], ', '.join(bad[:5])))
        h = l['files']['engine/release.json'][1]
        with zipfile.ZipFile(os.path.join(s, 'upload', next(p for p, x in l['packs'].items() if h in x[2]))) as z: r = json.loads(z.read(h))
        if r['version'] != l['version']: sys.exit('update_list: list and release name different versions')
        if any(v <= number(opened(open(p, 'rb').read(), pub)['version']) for p in last): sys.exit('update_list: %s is not newer than the last one signed here. Raise TM_VERSION (twistedmetal/src/tm_version.h) and <Version> of the launchers.' % l['version'])
    for raw, l, new, _ in have:
        if new not in signed: write(new, seal(raw, key))
        print('update_list: %s %s is signed: %s' % (l['product'], l['version'], os.path.basename(new)))
    print('update_list: everything in %s goes into one release' % os.path.join(s, 'upload'))
    if len(have) == 1: print('update_list: ONLY %s is in this folder. A release without the other half leaves its players without this update.' % have[0][1]['product'])

def check(s, pub):
    """is every half signed as it stands, is every file there? 0: yes"""
    bad = 0
    for raw, l, new, _ in halves(s):
        if not os.path.isfile(new): print('update_list: %s %s: NOT SIGNED YET' % (l['product'], l['version'])); bad = 1; continue
        try: signed = opened(open(new, 'rb').read(), pub)
        except ValueError as e: print('update_list: %s: not signed with the key of the launcher (%s)' % (l['product'], e)); bad = 1; continue
        lost = missing(s, signed) + ([] if signed == l else ['the signed list is another one than %s' % PRODUCTS[l['product']][0]])
        if l['product'] == 'Calypso-Linux' and not os.path.isfile(os.path.join(s, 'upload', APPIMAGE)): lost.append(APPIMAGE)
        print('update_list: %s %s, signed, %d files%s' % (l['product'], signed['version'], len(signed['files']), '' if not lost else ', MISSING OR DAMAGED: ' + ', '.join(lost[:10]))); bad |= bool(lost)
    return bad

def newkey(path):
    path = os.path.abspath(path); top = HERE
    for d in (HERE, os.path.dirname(HERE)):
        if os.path.isdir(os.path.join(d, 'lab')): top = d
    project = re.split(r'(?i)[\\/]lab[\\/]', top)[0]
    if os.path.normcase(path).startswith(os.path.normcase(project) + os.sep): sys.exit('update_list: not in the project folder: a stick, or the folder of your password safe')
    if os.path.exists(path): sys.exit('update_list: %s is there already' % path)
    a = getpass.getpass('A password for the key (12 letters or more): ')
    if len(a) < 12: sys.exit('update_list: too short')
    if a != getpass.getpass('Once more: '): sys.exit('update_list: not the same')
    key = ECC.generate(curve='P-256')
    with open(path, 'x') as f: f.write(key.export_key(format='PEM', passphrase=a, use_pkcs8=True, protection='PBKDF2WithHMAC-SHA512AndAES256-CBC', prot_params={'iteration_count': 600000}))
    print('The key: %s. Keep a second copy somewhere else.\nInto launcher/Services/Paths.cs:\n    public const string UpdateKey = "%s";' % (path, public(key)))

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); ap.add_argument('do', choices=('newkey', 'sign', 'check')); ap.add_argument('at'); ap.add_argument('--key'); a = ap.parse_args()
    if a.do == 'newkey': return newkey(a.at)
    if a.do == 'sign':
        if not a.key: sys.exit('update_list: --key <key file>')
        halves(a.at)      # (what is wrong with the folder is said before the password is asked for)
        try: key = ECC.import_key(open(a.key).read(), passphrase=getpass.getpass('The password of the key: '))
        except ValueError: sys.exit('update_list: the password is not right, or this is no key')
        return sign(a.at, key, known())
    return check(a.at, known())

if __name__ == '__main__': sys.exit(main())
