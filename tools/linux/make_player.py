"""The Linux package out of the Windows one (tools/make_release.py): the same game, pages, setup and textures; the launcher for Linux in the place of Calypso.exe, its own first page and licences, its own release.json.

  dotnet publish launcher/Linux/Calypso.Linux.csproj -c Release
  python -I -X utf8 tools/linux/make_player.py <runs/ship_N/Calypso> <new folder>/Calypso-Linux [--launcher FILE] [--site <folder> --news "..." --news "..." [--oldest-appimage 1.1.3]]
  then, under Linux:  tools/linux/make_appimage.sh

--site: the signed list of the Linux Calypso (update-list-linux.txt) and its packs, as tools/update_list.py makes the Windows one. Both lists go into the SAME release; a pack that both need has the same name and the
same content. The folder may be the Windows one (tools/make_release.py --site): this half adds its own files and touches none of the other. One tools/update_list.py sign signs both.
--oldest-appimage: Wine and Electron lie in the AppImage, and no update of the player's folder renews them. When one of them has a repair that everybody needs, name the first version whose AppImage has it: who starts an older
one is told on the first page to load the new file. Once named, it is named in every later list, too."""
import argparse, json, os, re, shutil, sys
HERE = os.path.dirname(os.path.abspath(__file__)); T = os.path.dirname(os.path.dirname(HERE)); sys.path.insert(0, os.path.join(T, 'tools'))
import update_list as U
sys.path.insert(0, os.path.join(HERE, 'film')); import build as FILM
sys.path.insert(0, HERE); import bundle
NOT_HERE = ('Calypso.exe', 'licenses/WebView2.txt', 'licenses/WebView2-third-party.txt', 'licenses/ALL LICENSES.txt', 'licenses/Visual-Cpp.txt', 'engine/release.json')
NVIDIA = ('engine/nvngx_dlss.dll', 'licenses/NVIDIA-DLSS.txt', 'licenses/NVIDIA-DLSS-third-party.txt')      # DLSS is only in the Windows package: Wine has nothing that could run it, and the launcher for Linux has no switch for it
WRAPPER = ('ReShade.txt', 'ReShade-third-party.txt', 'RenoDX.txt', 'RenoDX-third-party.txt')      # DLSS 5 (engine/wrapper/) stands on DLSS: only for Windows, too
MICROSOFT = ('msvcp140', 'vcruntime140', 'vcomp140', 'concrt140')      # Microsoft's runtime may not be passed on to run elsewhere (tools/licenses/Visual-Cpp.txt); Wine brings its own

def look_through(exe):
    """the launcher, unpacked: is it the players' one, and does it name nobody and no place of ours?"""
    main_ = re.split(r'(?i)[\\/]lab[\\/]', T)[0]; names = os.path.join(main_, 'lab', 'release_names.txt'); me = [os.environ.get('USERNAME', ''), os.environ.get('COMPUTERNAME', '')]
    if os.path.isfile(names): me += open(names, encoding='utf-8').read().split('\n')
    # the one word of the list that belongs in there: the address of the online server, which the launcher joins (Paths.cs)
    server = re.search(r'OnlineServer = "([^"]+)"', open(os.path.join(T, 'launcher', 'Services', 'Paths.cs'), encoding='utf-8').read())[1]
    places = re.compile(rb'[a-z]:[/\\]{1,2}(?:users|src)[/\\]|/root/|/home/[a-z]'); seen = False
    for n, b in bundle.files(exe):
        if n not in ('', 'calypso.dll'): continue      # the others are .NET's, as published
        if n: seen = True
        for w in ('CALYPSO_UPDATE_HEADLESS', 'CALYPSO_UPDATE_SERVER', 'CALYPSO_UPDATE_KEY'):
            if bundle.finds(b, w): sys.exit('make_player: this launcher is the one of the update test (%s): it takes address and key from outside' % w)
        if not n: continue
        for x in (b.lower(), b.lower()[0::2], b.lower()[1::2]):
            for w in me:
                if len(w) > 3 and w != server and re.search(rb'(?<![a-z])' + re.escape(w.lower().encode()) + rb'(?![a-z])', x): sys.exit('make_player: the launcher names a person or a place of ours (word %d of the list)' % (me.index(w) + 1))
            if m := places.search(x): sys.exit('make_player: a folder of this PC in the launcher: ' + ascii(x[max(0, m.start() - 20):m.end() + 40]))
    if not seen: sys.exit('make_player: calypso.dll is not in the launcher')

def licences(old, out):
    """one text of all of them, for the page CREDITS: the one of the Windows package (make_release.py, one_file) without the parts that are not in this one, and with ours"""
    line = '=' * 100; p = old.lstrip('\ufeff').replace('\r\n', '\n').split('\n' + line + '\n'); head, rest = p[0], [(p[i], p[i + 1]) for i in range(1, len(p) - 1, 2)]; gone = ('(WebView2.txt)', '(WebView2-third-party.txt)', '(Visual-Cpp.txt)'); nvidia = ('(NVIDIA-DLSS.txt)', '(NVIDIA-DLSS-third-party.txt)') + tuple('(%s)' % f for f in WRAPPER)
    if len(p) % 2 != 1 or not all(any(t.endswith(g) for t, _ in rest) for g in gone): sys.exit('make_player: ALL LICENSES.txt is not as make_release.py writes it')
    gone += nvidia      # (these only when the Windows package has them)
    not_here = [t.split('\n')[0] for t, _ in rest if t.endswith(gone)]; head = '\n'.join(l for l in head.split('\n') if l.strip() not in not_here); rest = [x for x in rest if not x[0].endswith(gone)]
    mine = [('Linux: what the AppImage carries', 'Linux-parts.txt'), ('Wine', 'Wine.txt'), ('Wine: the libraries of others in it', 'Wine-parts.txt'), ('DXVK', 'DXVK.txt'), ('vkd3d-proton', 'vkd3d-proton.txt'), ('AppImage runtime', 'AppImage-runtime.txt'), ('GNU Lesser General Public License 2.1', 'LGPL-2.1.txt')]
    if set(os.listdir(os.path.join(HERE, 'licenses'))) | {'Linux-parts.txt'} != {f for _, f in mine}: sys.exit('make_player: tools/linux/licenses and the list here do not agree')
    new = []
    for t, f in mine: s = os.path.join(HERE, f) if f == 'Linux-parts.txt' else os.path.join(HERE, 'licenses', f); shutil.copyfile(s, os.path.join(out, 'licenses', f)); new.append((t + '\n(' + f + ')', '\n' + open(s, encoding='utf-8').read().strip() + '\n'))
    open(os.path.join(out, 'licenses', 'ALL LICENSES.txt'), 'w', encoding='utf-8', newline='\n').write(head.rstrip() + '\n' + ''.join('  ' + t + '\n' for t, _ in mine) + ''.join('\n' + line + '\n' + t + '\n' + line + '\n' + b for t, b in rest + new))

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); ap.add_argument('package'); ap.add_argument('out'); ap.add_argument('--launcher', default=os.path.join(T, 'launcher', 'publish-linux', 'calypso')); ap.add_argument('--ui', help='another ui folder (tests)'); ap.add_argument('--site'); ap.add_argument('--news', action='append'); ap.add_argument('--oldest-appimage')
    a = ap.parse_args(); src, out = os.path.abspath(a.package), os.path.abspath(a.out); r = json.load(open(os.path.join(src, 'engine', 'release.json'), encoding='utf-8'))
    if os.path.exists(out) and os.listdir(out): sys.exit('make_player: not empty: ' + out)
    if bad := U.private(os.path.relpath(os.path.join(d, f), src) for d, _, names in os.walk(src) for f in names): sys.exit('make_player: belongs to one PC and goes to nobody: ' + ', '.join(bad))
    if open(a.launcher, 'rb').read(4) != b'\x7fELF': sys.exit('make_player: not a Linux program: ' + a.launcher)
    look_through(a.launcher)
    FILM.build()      # beside its source, for make_appimage.sh: it goes into the AppImage, not into the player's folder
    def put(s, n, same=False):      # same: a file of the Windows package, which stays as it is: one more name for it instead of 800 MB written once more
        p = os.path.join(out, *n.split('/')); os.makedirs(os.path.dirname(p), exist_ok=True)
        if os.path.exists(p): os.remove(p)      # (never write INTO one: it could be the Windows package's own)
        try: os.link(s, p) if same else shutil.copyfile(s, p)
        except OSError:
            if not same: raise
            shutil.copyfile(s, p)      # another drive
    for n in r['files']:
        if n not in NOT_HERE + NVIDIA + tuple('licenses/' + f for f in WRAPPER) and not n.startswith('engine/wrapper/') and not n.rsplit('/', 1)[-1].lower().startswith(MICROSOFT) and not (a.ui and n.startswith('ui/')): put(os.path.join(src, *n.split('/')), n, same=not n.startswith(('licenses/', 'ui/')))      # (the licences are written anew below)
    if a.ui:
        for d, _, names in os.walk(a.ui):
            for f in names: p = os.path.join(d, f); put(p, 'ui/' + os.path.relpath(p, a.ui).replace('\\', '/'))
    put(a.launcher, U.LINUX); put(os.path.join(HERE, 'sitecustomize.py'), 'engine/kit/python/Lib/site-packages/sitecustomize.py'); put(os.path.join(HERE, 'HOW TO START.txt'), 'HOW TO START.txt'); put(os.path.join(HERE, '70-calypso-controllers.rules'), 'engine/linux/70-calypso-controllers.rules')
    licences(open(os.path.join(src, 'licenses', 'ALL LICENSES.txt'), encoding='utf-8').read(), out)
    files = {}
    for d, _, names in os.walk(out):
        for f in names: p = os.path.join(d, f); files[os.path.relpath(p, out).replace('\\', '/')] = [os.path.getsize(p), U.sha(p)]
    if bad := [n for n in files if 'nvngx' in n.lower() or 'nvidia' in n.lower() or 'dlss5' in n.lower() or 'wrapper/' in n.lower()]: sys.exit('make_player: DLSS and DLSS 5 are not for Linux: ' + ', '.join(bad))
    if bad := U.private(files): sys.exit('make_player: belongs to one PC and goes to nobody: ' + ', '.join(bad))
    if bad := [n for n in files if not U.ours(n)]: sys.exit('make_player: an update may not touch: ' + ', '.join(bad[:5]))
    lower = {}
    for n in files:      # Linux tells Large and small apart, Windows does not: two that differ only there would be one file there and two here
        if lower.setdefault(n.lower(), n) != n: sys.exit('make_player: %s and %s' % (n, lower[n.lower()]))
    json.dump({'version': r['version'], 'id': r['id'], 'files': dict(sorted(files.items()))}, open(os.path.join(out, 'engine', 'release.json'), 'w', newline='\n'), indent=0)
    print('%.1f MB, %d files, version %s: %s' % (sum(x[0] for x in files.values()) / 1e6, len(files), r['version'], out))
    if a.site: U.site(out, os.path.abspath(a.site), a.news, a.oldest_appimage)

if __name__ == '__main__': main()
