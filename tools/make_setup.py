# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Calypso-Setup.exe: one file with everything in it, for a player's double click (tools/setupexe/: the program; App.cs has its switches). tools/make_release.py --setup calls it.

  python -I -X utf8 tools/make_setup.py --package <folder that holds Calypso\\> --out <folder> [--zip <Calypso-x.y.z.zip of the same package>] [--dotnet <dotnet.exe>]

The program is C# for the .NET Framework 4.8 that every Windows 10 and 11 has: 2 MB, built with the compiler of the .NET SDK that builds the launcher, against Windows' own libraries. On it hangs the
package as a zip and then 64 bytes: the lengths and a SHA-256 of everything before. The same program without a package is Uninstall.exe; the setup writes it into Calypso's folder.
Not signed (that costs money and a name): Windows shows its blue box, MORE INFO, RUN ANYWAY, as it does for Calypso.exe out of a zip. It uploads nothing."""
import argparse, glob, hashlib, json, os, re, shutil, struct, subprocess, sys, tempfile, zipfile
HERE = os.path.dirname(os.path.abspath(__file__)); TOP = os.path.dirname(HERE); MARK = b'CALYPSO-SETUP-1\n'

def compiler(dotnet):
    dotnet = dotnet if dotnet and os.path.isfile(dotnet) else shutil.which('dotnet') or sys.exit('make_setup: no dotnet (--dotnet)')
    c = glob.glob(os.path.join(os.path.dirname(os.path.realpath(dotnet)), 'sdk', '*', 'Roslyn', 'bincore', 'csc.dll')); return [dotnet, 'exec', max(c, key=lambda p: [int(x) for x in re.findall(r'\d+', p.split('sdk')[-1])[:3]])] if c else sys.exit('make_setup: no compiler beside ' + dotnet)

def program(version, out, dotnet=None):
    """the setup without a package"""
    src = os.path.join(HERE, 'setupexe'); ui = os.path.join(TOP, 'launcher', 'ui', 'img'); fw = os.path.join(os.environ['SYSTEMROOT'], 'Microsoft.NET', 'Framework64', 'v4.0.30319'); number = re.match(r'\d+\.\d+\.\d+', version)[0] + '.0'
    with tempfile.TemporaryDirectory() as t:
        with open(os.path.join(t, 'Version.cs'), 'w', encoding='utf-8') as f: f.write('using System.Reflection;\n' + ''.join('[assembly: %s("%s")]\n' % x for x in (('AssemblyTitle', 'Calypso Setup'), ('AssemblyProduct', 'Calypso'), ('AssemblyDescription', 'Puts Calypso on this PC: Twisted Metal (2012), made from your own disc'), ('AssemblyCompany', 'Calypso'), ('AssemblyVersion', number), ('AssemblyFileVersion', number), ('AssemblyInformationalVersion', version))))
        libs = [os.path.join(fw, n + '.dll') for n in ('mscorlib', 'System', 'System.Core', 'System.Xaml', 'System.Xml', 'System.IO.Compression', 'System.Web.Extensions')] + [os.path.join(fw, 'WPF', n + '.dll') for n in ('WindowsBase', 'PresentationCore', 'PresentationFramework')]
        parts = {'Window.xaml': os.path.join(src, 'Window.xaml'), 'hero.png': os.path.join(ui, 'calypso_hero.png'), 'face.png': os.path.join(ui, 'calypso_face.png'), 'word.png': os.path.join(ui, 'calypso_word.png')}
        a = ['/noconfig', '/nostdlib+', '/nologo', '/target:winexe', '/platform:x64', '/optimize+', '/debug-', '/deterministic+', '/utf8output', '/langversion:latest', '/pathmap:%s=setup' % src, '/out:' + out, '/win32icon:' + os.path.join(TOP, 'launcher', 'calypso.ico'), '/win32manifest:' + os.path.join(src, 'app.manifest')]
        a += ['/r:' + l for l in libs] + ['/resource:%s,%s' % (p, n) for n, p in parts.items()] + sorted(glob.glob(os.path.join(src, '*.cs'))) + [os.path.join(t, 'Version.cs')]
        rsp = os.path.join(t, 'setup.rsp'); open(rsp, 'w', encoding='utf-8').write('\n'.join(x if x.startswith(('/noconfig',)) else '"%s"' % x for x in a if x != '/noconfig'))
        r = subprocess.run(compiler(dotnet) + ['/noconfig', '@' + rsp], capture_output=True, text=True, encoding='utf-8')
        if r.returncode or not os.path.isfile(out): sys.exit('make_setup: the setup was not built:\n' + r.stdout + r.stderr)
        if r.stdout.strip(): print(r.stdout.strip())
    b = open(out, 'rb').read().lower()
    for w in ('users\\', os.path.basename(os.environ.get('USERPROFILE', '')) or 'users\\'):      # (a folder or a name of this PC has no business in it)
        if len(w) > 3 and any(re.search(rb'(?<![a-z])' + re.escape(x) + rb'(?![a-z])', b) for x in (w.lower().encode(), w.lower().encode('utf-16-le'))): sys.exit('make_setup: a name or a folder of this PC is in the setup: ' + w)

def hang(exe, zip_, to):
    """program + package + the last 64 bytes. zip_ None: the uninstaller"""
    h = hashlib.sha256(); n = []
    with open(to + '.new', 'wb') as o:
        for p in (exe, zip_):
            n.append(0)
            if p:
                with open(p, 'rb') as f:
                    while b := f.read(1 << 22): h.update(b); o.write(b); n[-1] += len(b)
        o.write(MARK + struct.pack('<qq', *n) + h.digest())
    os.replace(to + '.new', to)

def setup(package, out, zip_=None, dotnet=None):
    v = json.load(open(os.path.join(package, 'Calypso', 'engine', 'release.json'), encoding='utf-8'))['version']; os.makedirs(out, exist_ok=True); to = os.path.join(out, 'Calypso-Setup.exe')
    with tempfile.TemporaryDirectory(dir=out) as t:
        program(v, os.path.join(t, 'setup.exe'), dotnet)
        if not zip_:
            zip_ = os.path.join(t, 'c.zip')
            with zipfile.ZipFile(zip_, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as o:
                for d, _, n in os.walk(os.path.join(package, 'Calypso')):
                    for f in sorted(n): p = os.path.join(d, f); o.write(p, os.path.relpath(p, package))
        hang(os.path.join(t, 'setup.exe'), zip_, to)
    if os.path.getsize(to) >= 2 << 30: sys.exit('make_setup: over 2 GB: GitHub does not take it')
    with open(to, 'rb') as f: print('%s: %s, %.1f MB, SHA-256 %s' % (to, v, os.path.getsize(to) / 1e6, hashlib.file_digest(f, 'sha256').hexdigest()))
    return to

if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); ap.add_argument('--package', required=True); ap.add_argument('--out', required=True); ap.add_argument('--zip'); ap.add_argument('--dotnet', default='dotnet'); a = ap.parse_args()
    setup(os.path.abspath(a.package), os.path.abspath(a.out), a.zip and os.path.abspath(a.zip), a.dotnet)
