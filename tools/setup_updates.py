# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""First-time setup, step 1: the official Twisted Metal (BCUS98106) updates 1.01 to 1.06.

    python -I tools/setup_updates.py [--root <project folder>] [--offline]

Every player runs the game updated to 1.06 (the only version the port builds). This step does what the console's
update did, from Sony's own servers:
  1. downloads the five update packages (about 158 MB in all; each is checked by size and SHA-1 and kept in
     updates\\pkg, so a second run downloads nothing),
  2. unpacks them (ps3recomp\\tools\\pkg_extract.py) into updates\\extract\\v01xx,
  3. merges them over the disc as the console's patch folder, game\\disc\\game\\BCUS98106 (every file of every
     update, the newest version winning; the game reads it through its own patch overlay, FIOS),
  4. leaves the 1.06 program, USRDIR\\EBOOT.BIN, in updates\\eboot\\EBOOT.BIN for the next step (setup.ps1 decrypts it).
--offline: use the packages already in updates\\pkg (no network). Exit 0 when everything is in place.
Nothing here is shipped with the port: the packages come from Sony to the player's own machine.
"""
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import urllib.request

BASE = 'http://b0.ww.np.dl.playstation.net/tppkg/np/BCUS98106/BCUS98106_T16/ebd8fef698a5b1e4/'
# (version, file, size, sha1) as Sony serves them (BCUS98106-ver.xml lists the same packages)
PACKAGES = [
    ('0101', 'UP9000-BCUS98106_00-TWISTEDMETAL0101-A0101-V0101-PE.pkg', 87218192, 'a112b1a61d7a3d7b948f2606811dee3ef3969243'),
    ('0102', 'UP9000-BCUS98106_00-TWISTEDMETAL0102-A0102-V0100-PE.pkg', 16464752, 'c85725974852937142f315e709557d9f754b87d7'),
    ('0104', 'UP9000-BCUS98106_00-TWISTEDMETAL0104-A0104-V0100-PE.pkg', 24379904, 'f3039f895150dd059750711f74586873a12c2721'),
    ('0105', 'UP9000-BCUS98106_00-TWISTEDMETAL0105-A0105-V0100-PE.pkg', 17679360, 'e9212b72ec1da099970ac3ce983ad70d491671ea'),
    ('0106', 'UP9000-BCUS98106_00-TWISTEDMETAL0106-A0106-V0101-PE.pkg', 19434944, '9cb193726a7dfccfa2786b7055d8b43075538ce4'),
]
SKIP_IN_OVERLAY = {'USRDIR/EBOOT.BIN'}   # the program: decrypted and translated, not read by the game as a file


def sha1_of(path):
    h = hashlib.sha1()
    with open(path, 'rb') as f:
        for chunk in iter(lambda: f.read(1 << 20), b''):
            h.update(chunk)
    return h.hexdigest()


def have(path, size, sha1):
    return os.path.isfile(path) and os.path.getsize(path) == size and sha1_of(path) == sha1


def download(url, dst, size, sha1):
    part = dst + '.part'
    print(f'  downloading {os.path.basename(dst)} ({size / 1048576:.1f} MB) from Sony ...', flush=True)
    req = urllib.request.Request(url, headers={'User-Agent': 'Mozilla/5.0 (PlayStation 3)'})
    with urllib.request.urlopen(req, timeout=60) as r, open(part, 'wb') as f:
        got, step = 0, size // 10 or 1
        while True:
            b = r.read(1 << 20)
            if not b:
                break
            f.write(b)
            got += len(b)
            if got // step != (got - len(b)) // step:
                print(f'    {100 * got // size}%', flush=True)
    if os.path.getsize(part) != size or sha1_of(part) != sha1:
        os.remove(part)
        raise SystemExit(f'setup_updates: {os.path.basename(dst)} did not arrive intact (size or SHA-1 differ)')
    os.replace(part, dst)


def files_under(d):
    out = {}
    for dp, _, fn in os.walk(d):
        for name in fn:
            p = os.path.join(dp, name)
            out[os.path.relpath(p, d).replace('\\', '/')] = p
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--root', default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    ap.add_argument('--offline', action='store_true', help='use the packages already in updates\\pkg')
    ap.add_argument('--code', help='where ps3recomp\\tools is, when not in --root (a player\'s PC: tools/player/setup_player.py)')
    a = ap.parse_args()
    root = a.root
    pkg_dir, ext_dir = os.path.join(root, 'updates', 'pkg'), os.path.join(root, 'updates', 'extract')
    overlay = os.path.join(root, 'game', 'disc', 'game', 'BCUS98106')
    eboot_dir = os.path.join(root, 'updates', 'eboot')
    pkg_extract = os.path.join(a.code or root, 'ps3recomp', 'tools', 'pkg_extract.py')
    for d in (pkg_dir, ext_dir, eboot_dir):
        os.makedirs(d, exist_ok=True)

    print('setup_updates: the official updates 1.01-1.06')
    for ver, name, size, sha1 in PACKAGES:
        dst = os.path.join(pkg_dir, name)
        if have(dst, size, sha1):
            print(f'  {ver}: {name} (already here, checked)')
            continue
        if a.offline:
            raise SystemExit(f'setup_updates: {name} is missing or damaged and --offline was given')
        download(BASE + name, dst, size, sha1)

    for ver, name, size, sha1 in PACKAGES:
        out = os.path.join(ext_dir, 'v' + ver)
        stamp = os.path.join(out, '.extracted')
        if os.path.isfile(stamp) and open(stamp).read().strip() == sha1:
            print(f'  {ver}: unpacked already')
            continue
        if os.path.isdir(out):
            shutil.rmtree(out)
        print(f'  {ver}: unpacking ...', flush=True)
        r = subprocess.run([sys.executable, '-I', '-X', 'utf8', pkg_extract, os.path.join(pkg_dir, name), out], capture_output=True, text=True, encoding='utf-8', errors='replace')
        if r.returncode != 0:
            raise SystemExit(f'setup_updates: unpacking {name} failed:\n{r.stdout[-2000:]}\n{r.stderr[-2000:]}')
        # pkg_extract keeps the package's own tree; the update's files sit under the package's top folder when it has one
        tops = [e for e in os.listdir(out) if not e.startswith('.')]
        if len(tops) == 1 and os.path.isdir(os.path.join(out, tops[0])) and not os.path.isdir(os.path.join(out, 'USRDIR')):
            inner = os.path.join(out, tops[0])
            for e in os.listdir(inner):
                shutil.move(os.path.join(inner, e), os.path.join(out, e))
            os.rmdir(inner)
        if not os.path.isfile(os.path.join(out, 'USRDIR', 'EBOOT.BIN')):
            raise SystemExit(f'setup_updates: {name} unpacked without USRDIR\\EBOOT.BIN')
        with open(stamp, 'w') as f:
            f.write(sha1)

    newest = {}
    for ver, *_ in PACKAGES:
        for rel, p in files_under(os.path.join(ext_dir, 'v' + ver)).items():
            if not rel.startswith('.'):
                newest[rel] = (ver, p)
    os.makedirs(overlay, exist_ok=True)
    copied = 0
    for rel, (ver, p) in sorted(newest.items()):
        if rel in SKIP_IN_OVERLAY:
            continue
        dst = os.path.join(overlay, rel.replace('/', os.sep))
        if os.path.isfile(dst) and os.path.getsize(dst) == os.path.getsize(p) and sha1_of(dst) == sha1_of(p):
            continue
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        shutil.copyfile(p, dst)
        copied += 1
    in_overlay = sum(1 for r in newest if r not in SKIP_IN_OVERLAY)
    print(f'  patch folder game\\disc\\game\\BCUS98106: {in_overlay} files ({copied} written now)')

    src = newest['USRDIR/EBOOT.BIN'][1]
    shutil.copyfile(src, os.path.join(eboot_dir, 'EBOOT.BIN'))
    with open(os.path.join(eboot_dir, 'source.json'), 'w') as f:
        json.dump({'version': newest['USRDIR/EBOOT.BIN'][0], 'from': os.path.relpath(src, root),
                   'sha1': sha1_of(src)}, f, indent=1)
    print(f'  the 1.06 program: updates\\eboot\\EBOOT.BIN (from {newest["USRDIR/EBOOT.BIN"][0]})')
    print('setup_updates: done')
    return 0


if __name__ == '__main__':
    sys.exit(main())
