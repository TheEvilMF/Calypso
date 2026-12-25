"""The signed list of a version, which every player's Calypso asks for (launcher/Services/Updater.cs), and what has to lie beside it: the files of a release on GitHub.

  python -I -X utf8 tools/update_list.py newkey <file outside the project>      once: makes the key and prints the line for Paths.UpdateKey. It asks for a password.
  python -I -X utf8 tools/make_release.py ... --site <folder> --news "..." --news "..."      writes upload/update-*.zip and list.json (not signed yet)
  python -I -X utf8 tools/update_list.py sign <site folder> --key <key file>     looks through it, asks for the password, writes upload/update-list.txt
  python -I -X utf8 tools/update_list.py check <site folder>                     is it signed with the key that the launcher knows, is every file there?

What goes to the players: everything in upload/, into ONE release that is published when all of it is there. The launcher asks for .../releases/latest/download/update-list.txt. list.json stays here.
The Linux Calypso has a list of its own, update-list-linux.txt (tools/linux/make_player.py --site), signed and looked through in the same way; both lists and all packs go into the same release.
Nothing here uploads anything. GitHub knows no folders and at most 1000 files for each release, so the files travel in packs (zip files, one for each large file, one for each kind of small ones). A pack's
name has its content's checksum in it: what has not changed keeps its name, and a name never means two things. The list has the checksum of every pack and of every file.
The key: without it nobody can send the players a program, with it anybody can. It belongs on a stick or in a password safe, never in the project folder, never on the server.
Lost: a new launcher has to be downloaded by hand once. The list: launcher/Services/UpdateList.cs."""
import argparse, base64, getpass, hashlib, json, os, re, shutil, sys, time, zipfile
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

def sha(p):
    with open(p, 'rb') as f: return hashlib.file_digest(f, 'sha256').hexdigest()

def write(p, b):
    with open(p + '.new', 'wb') as f: f.write(b); f.flush(); os.fsync(f.fileno())
    os.replace(p + '.new', p)

LARGE = 1000000; LIST = 'update-list.txt'
LINUX = 'engine/linux/calypso'      # the launcher of the Linux package, in the place of Calypso.exe (UpdateList.Launcher)
def list_of(l): return 'update-list-linux.txt' if l['product'] == 'Calypso-Linux' else LIST
def pack_of(n, size):
    """which pack a file travels in: what changes together lies together, and what is large lies alone"""
    if size >= LARGE: return re.sub(r'[^a-z0-9]+', '-', n.rsplit('/', 1)[-1].lower().rsplit('.', 1)[0])[:40].strip('-')
    for top, name in (('engine/kit/python/', 'kit-python'), ('engine/kit/clang/', 'kit-tools'), ('engine/kit/rust/', 'kit-tools'), ('engine/kit/', 'kit-source'), ('licenses/', 'licenses')):
        if n.startswith(top): return name
    if n.startswith('ui/'): return 'pages' if n.endswith(('.js', '.css', '.html')) else 'pictures'
    return 'engine' if n.startswith('engine/') and n.endswith(('.exe', '.dll')) else 'small'

def packs(calypso, files, up):
    """upload/update-<kind>-<checksum>.zip; {name: [bytes, sha256, [sha256 of each file in it]]}. The same files make the same pack."""
    kinds = {}; done = {}; seen = set()
    for n, (size, h) in sorted(files.items()):
        if h not in seen: seen.add(h); kinds.setdefault(pack_of(n, size), []).append((h, n))
    for kind, inside in kinds.items():
        t = os.path.join(up, 'new.tmp')
        with zipfile.ZipFile(t, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
            for h, n in sorted(inside):
                i = zipfile.ZipInfo(h); i.compress_type = zipfile.ZIP_DEFLATED; i._compresslevel = 9
                with open(os.path.join(calypso, *n.split('/')), 'rb') as f, z.open(i, 'w', force_zip64=files[n][0] >= 2 << 30) as o: shutil.copyfileobj(f, o, 1 << 20)
        s = sha(t); name = 'update-%s-%s.zip' % (kind, s[:16]); os.replace(t, os.path.join(up, name)); done[name] = [os.path.getsize(os.path.join(up, name)), s, [h for h, _ in sorted(inside)]]
    return done

def site(calypso, out, news):
    """upload/ and list.json of the release in the folder `calypso`"""
    news = [n.strip() for n in news or []]; r = json.load(open(os.path.join(calypso, 'engine', 'release.json'), encoding='utf-8')); files = {}
    if not 1 <= len(news) <= 2 or any(not 0 < len(n) <= 90 for n in news): sys.exit('update_list: one or two lines of news, at most 90 letters each (--news)')
    up = os.path.join(out, 'upload'); os.makedirs(up, exist_ok=True)
    product = 'Calypso-Linux' if os.path.isfile(os.path.join(calypso, *LINUX.split('/'))) else 'Calypso'; name = list_of({'product': product})
    if os.path.isfile(os.path.join(up, name)): os.replace(os.path.join(up, name), os.path.join(out, 'last-list.txt'))      # (an old list beside new packs must not be uploaded by mistake)
    for f in os.listdir(up):
        if re.match(r'update-.*\.zip\Z', f): os.remove(os.path.join(up, f))
    for d, _, names in os.walk(calypso):
        for f in names:
            p = os.path.join(d, f); n = os.path.relpath(p, calypso).replace('\\', '/')
            if not ours(n): sys.exit('update_list: an update may not touch %s (UpdateList.Ours and ours() here)' % n)
            files[n] = [os.path.getsize(p), sha(p)]
    if len({n.lower() for n in files}) != len(files): sys.exit('update_list: two files with the same name')
    had = packs(calypso, files, up)
    write(os.path.join(out, 'list.json'), json.dumps({'product': product, 'version': r['version'], 'id': r['id'], 'date': time.strftime('%Y-%m-%d'), 'news': news, 'packs': had, 'files': dict(sorted(files.items()))}, indent=0).encode())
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

def sign(s, key, pub):
    raw = open(os.path.join(s, 'list.json'), 'rb').read(); l = json.loads(raw); v = number(l['version']); new = os.path.join(s, 'upload', list_of(l)); last = [p for p in (new, os.path.join(s, 'last-list.txt')) if os.path.isfile(p)]
    if v is None: sys.exit('update_list: %s is a test, not a version for players' % l['version'])
    if pub != public(key): sys.exit('update_list: the launcher knows another key (Paths.UpdateKey): nobody could take this update')
    if bad := [p for p in l['files'] if not ours(p)] + missing(s, l): sys.exit('update_list: missing or not as in the list: ' + ', '.join(bad[:5]))
    h = l['files']['engine/release.json'][1]
    with zipfile.ZipFile(os.path.join(s, 'upload', next(p for p, x in l['packs'].items() if h in x[2]))) as z: r = json.loads(z.read(h))
    if r['version'] != l['version']: sys.exit('update_list: list and release name different versions')
    if any(v <= number(opened(open(p, 'rb').read(), pub)['version']) for p in last): sys.exit('update_list: %s is not newer than the last one signed here. Raise TM_VERSION (twistedmetal/src/tm_version.h) and <Version> of the launcher.' % l['version'])
    write(new, seal(raw, key)); print('update_list: %s is signed. Everything in %s goes into one release' % (l['version'], os.path.dirname(new)))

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
        try: key = ECC.import_key(open(a.key).read(), passphrase=getpass.getpass('The password of the key: '))
        except ValueError: sys.exit('update_list: the password is not right, or this is no key')
        return sign(a.at, key, known())
    name = list_of(json.load(open(os.path.join(a.at, 'list.json'), encoding='utf-8'))) if os.path.isfile(os.path.join(a.at, 'list.json')) else LIST
    try: l = opened(open(os.path.join(a.at, 'upload', name), 'rb').read(), known())
    except ValueError as e: sys.exit('update_list: not signed with the key of the launcher (%s)' % e)
    bad = missing(a.at, l); print('update_list: %s, signed, %d files%s' % (l['version'], len(l['files']), '' if not bad else ', MISSING OR DAMAGED: ' + ', '.join(bad[:10]))); return 1 if bad else 0

if __name__ == '__main__': sys.exit(main())
