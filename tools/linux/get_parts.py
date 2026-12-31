# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Loads what parts.json names into a folder outside the project's sources, looks at size and SHA-256, unpacks it. Run under Linux (Wine's archive has links in it). It loads nothing before a "yes" is typed.

  python3 -I tools/linux/get_parts.py <folder>             asks, loads, unpacks into <folder>/{wine,dxvk,vkd3d,window} and <folder>/runtime-x86_64
  python3 -I tools/linux/get_parts.py <folder> --unpack    loads nothing: the files lie in <folder>/files already"""
import hashlib, json, os, shutil, subprocess, sys, tarfile, urllib.request, zipfile
HERE = os.path.dirname(os.path.abspath(__file__)); TAR = '/mnt/c/Windows/System32/tar.exe'

def sha(p):
    with open(p, 'rb') as f: return hashlib.file_digest(f, 'sha256').hexdigest()

def unpack(f, to):
    shutil.rmtree(to, ignore_errors=True); t = to + '.new'; shutil.rmtree(t, ignore_errors=True); os.makedirs(t)
    if f.endswith('.zip'):
        with zipfile.ZipFile(f) as z:
            for i in z.infolist():
                p = z.extract(i, t)
                if i.external_attr >> 16 & 0o111 and os.path.isfile(p): os.chmod(p, 0o755)      # (zipfile forgets which ones are programs)
    elif f.endswith('.zst'):      # Python knows it from 3.14 on
        if shutil.which('zstd'): d = f[:-4]; subprocess.run(['zstd', '-dqf', f, '-o', d], check=True); open_tar(d, t); os.remove(d)
        elif os.path.exists(TAR):      # WSL: Windows' own tar can
            w = lambda p: subprocess.run(['wslpath', '-w', p], capture_output=True, text=True, check=True).stdout.strip(); subprocess.run([TAR, '-xf', w(f), '-C', w(t)], check=True)
        else: sys.exit('get_parts: this needs zstd for ' + os.path.basename(f))
    else: open_tar(f, t)
    inside = os.listdir(t); at = os.path.join(t, inside[0]) if len(inside) == 1 and os.path.isdir(os.path.join(t, inside[0])) else t
    os.rename(at, to); shutil.rmtree(t, ignore_errors=True)

def open_tar(f, to):
    with tarfile.open(f) as z: z.extractall(to, filter='tar')

def main():
    if len(sys.argv) < 2: sys.exit(__doc__)
    to = os.path.abspath(sys.argv[1]); files = os.path.join(to, 'files'); os.makedirs(files, exist_ok=True); parts = json.load(open(os.path.join(HERE, 'parts.json'), encoding='utf-8'))['parts']
    right = lambda p: os.path.isfile(f := os.path.join(files, p['name'])) and os.path.getsize(f) == p['bytes'] and sha(f) == p['sha256']
    need = [p for p in parts if not right(p)]
    if need:
        for p in need: print('%8.1f MB  %s\n             %s' % (p['bytes'] / 1e6, p['name'], p['url']))
        if '--unpack' in sys.argv: sys.exit('get_parts: these are missing, or not the ones that parts.json names')
        if input('%.0f MB. Load them? Type yes: ' % (sum(p['bytes'] for p in need) / 1e6)) != 'yes': sys.exit('get_parts: nothing loaded')
        for p in need:
            f = os.path.join(files, p['name'])
            with urllib.request.urlopen(p['url']) as r, open(f + '.new', 'wb') as o: shutil.copyfileobj(r, o, 1 << 20)
            os.replace(f + '.new', f)
            if not right(p): os.remove(f); sys.exit('get_parts: ' + p['name'] + ' is not the file that parts.json names')
    for p in parts:
        f, at = os.path.join(files, p['name']), os.path.join(to, p['as'])
        if '.' in p['name']: unpack(f, at)
        else: shutil.copyfile(f, at)
        print('ok  ' + p['as'])

if __name__ == '__main__': main()
