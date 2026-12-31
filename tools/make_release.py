"""What a player downloads: puts it together from a built tree, looks through it, and packs it.

  python -I -X utf8 tools/make_release.py --tree <built tree> --out <folder> [--test] [--zip] [--launcher <publish folder>] [--cars <newcars.pack>] [--setup] [--site <folder> --news "..." [--news "..."]]

--tree   a tree whose C side was built with TM_GAME_FILE=1 in the environment (tools/pgo_c.bat): twistedmetal/build-rust/engine/{TwistedMetal.exe, game.dat, needs.txt}. Default: the folder above tools/.
--out    a new folder; gets Calypso\\ (and Calypso-<version>.zip with --zip)
--setup  Calypso-Setup.exe as well: the same zip in one file for a double click (tools/make_setup.py)
--site   the same version for the players' own update (launcher/Services/Updater.cs): upload/ and list.json; tools/update_list.py signs it. With --setup the setup lies in upload/, too
--wrapper   DLSS 5: our own builds of ReShade and of RenoDX's add-on, and their start settings, out of the tree's folder wrapper\\ into engine\\wrapper\\ (the launcher puts them into wrapper\\, Services/Wrapper.cs). Only the files of
         wrapper\\ours.json go along; what else lies there is left out and named. NVIDIA's nvngx_dlssnr.dll is in no package: every player brings his own
--dlss   NVIDIA's part goes along (engine\\nvngx_dlss.dll, byte for byte as published) with its two license texts. Without it the game and the launcher have no switch DLSS, and no word of NVIDIA stands on the start
         picture. What its LICENSE.txt asks of a release (7: the mark on the start picture, a sample of it and NVIDIA's written word before; supplement 4: tell NVIDIA) is the owner's, not this script's
--test   uncommitted changes are allowed; "-test" stands in the version

Nothing of the game is in it: no game file, no translated code. game.dat of the tree is only read for its id. The program stops when a file it needs is missing and when it finds something in the
package that must not be there (`look_through`). It uploads nothing.

engine\\kit is what setup_player.py works with: Python, the Rust compiler's library, clang, our translator. Step 5 and 6 of the design (translator and SPU programs in Rust) make Python and clang go away."""
import argparse, ast, glob, hashlib, json, os, re, shutil, subprocess, sys, zipfile
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from update_list import private
ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); ap.add_argument('--tree', default=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); ap.add_argument('--out', required=True)
ap.add_argument('--test', action='store_true'); ap.add_argument('--zip', action='store_true'); ap.add_argument('--setup', action='store_true'); ap.add_argument('--dlss', action='store_true'); ap.add_argument('--wrapper', action='store_true'); ap.add_argument('--dotnet', default=r'D:\src\tools\dotnet\dotnet.exe'); ap.add_argument('--launcher'); ap.add_argument('--llvm', default=r'C:\Program Files\LLVM'); ap.add_argument('--sdk', default=os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'sdk'), help='the makers\' folders of DLSS, FSR and XeSS (licence texts)'); ap.add_argument('--cars', help='the pack of the added cars; default: lab/cars/ship/newcars.pack of the project folder'); ap.add_argument('--main', help='the project folder: Real-ESRGAN, the new cars\' pack'); ap.add_argument('--site', help='for the players\' own update: upload/ and list.json go here (tools/update_list.py signs it)'); ap.add_argument('--news', action='append', help='what is new, one or two lines, for --site'); a = ap.parse_args()
T = os.path.abspath(a.tree); OUT = os.path.abspath(a.out); C = os.path.join(OUT, 'Calypso'); ENG = os.path.join(C, 'engine'); KIT = os.path.join(ENG, 'kit'); SRC = os.path.join(KIT, 'src'); MAIN = a.main or (T if os.path.isdir(os.path.join(T, 'lab')) else os.path.abspath(os.path.join(T, '..', '..', '..')))
t = lambda *p: os.path.join(T, *'/'.join(p).split('/')); origin = {}
# kit.json's word for our headers as 1.1.3 to 1.1.7 went out, whose files had mixed line ends: the parts a player has built with them are still good, and half of the game's code need not be built again on his PC
SAME = {'6c9d34c0ad6b48639ef0b9c9afe423c2': 'dec70b1529e6b4e1451747e95777fd1d'}
CLANG = '-DTM_EBOOT_V0106=1 -DTM_TITLE_BCUS98106=1 -DTM_US_ADDRESS_HOOKS=0 -mavx2 -mfma -mbmi -mbmi2 -mlzcnt -mmovbe /clang:-ffp-contract=off /O2 /Ob2 /DNDEBUG /std:c17 -MD'.split()      # as twistedmetal/CMakeLists.txt and tools/pgo_c.bat


# DLSS, FSR and XeSS (ps3recomp/libs/video/rsx_upscale_lib.h): byte for byte as published, beside the program; CMake has put them beside the built one. With each its maker's terms.
UPSCALE = {'nvngx_dlss.dll': {'NVIDIA-DLSS.txt': 'dlss-310.9.16/LICENSE.txt', 'NVIDIA-DLSS-third-party.txt': None}, 'amd_fidelityfx_loader_dx12.dll': {'AMD-FSR.md': 'fsr-sdk-2.4.0-bin/license.md'},
           'amd_fidelityfx_upscaler_dx12.dll': {'AMD-FSR-third-party.md': 'fsr-sdk-2.4.0/3rdpartynotice.md'}, 'libxess.dll': {'Intel-XeSS.txt': 'xess-3.0.2/sdk/LICENSE.txt', 'Intel-XeSS-third-party.txt': 'xess-3.0.2/sdk/third-party-programs.txt'}}
PUBLISHED = {'nvngx_dlss.dll': 'd00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e'}      # 310.9.16, signed by NVIDIA

def upscalers(b, eng, lic):
    for dll, texts in UPSCALE.items():
        if dll.startswith('nvngx') and not a.dlss: continue
        put(os.path.join(b, dll), os.path.join(eng, dll))
        if dll in PUBLISHED and sha(os.path.join(eng, dll)) != PUBLISHED[dll]: sys.exit('make_release: %s is not the published one' % dll)
        for name, src in texts.items(): put(os.path.join(a.sdk, src) if src else t('tools/licenses/DLSS-third-party.txt'), os.path.join(lic, name))

# DLSS 5 (twistedmetal/src/tm_wrapper.h). In engine/ and not in wrapper/: a Calypso up to 1.1.7 takes no update whose list names a folder it does not know (launcher/Services/UpdateList.cs, Ours).
WRAPPER = ('ReShade64.dll', 'renodx-dlss5.addon64'); WRAPPER_TEXTS = ('ReShade.txt', 'ReShade-third-party.txt', 'RenoDX.txt', 'RenoDX-third-party.txt')
def wrapper(eng, lic):
    w = t('wrapper'); names = sorted(os.path.relpath(os.path.join(d, f), w).replace('\\', '/') for d, _, n in os.walk(w) for f in n); known = set(WRAPPER) | {'ReShade.ini', 'ours.json'}
    for n in names:
        if n not in known: print('make_release: wrapper/%s is not one of our files: it does not go along' % n)
    if not a.wrapper: return
    if not a.dlss: sys.exit('make_release: --wrapper needs --dlss: DLSS 5 works only with DLSS')
    want = json.load(open(os.path.join(w, 'ours.json'), encoding='utf-8')) if 'ours.json' in names else {}
    if sorted(want) != sorted(WRAPPER): sys.exit('make_release: wrapper/ours.json has to name exactly %s: tools/wrapper_take.py writes it' % ', '.join(WRAPPER))
    for n in WRAPPER + ('ReShade.ini',): put(os.path.join(w, n), os.path.join(eng, 'wrapper', n))
    for n in WRAPPER:
        if sha(os.path.join(eng, 'wrapper', n)) != want[n]: sys.exit('make_release: wrapper/%s is not the one of wrapper/ours.json' % n)
    for n in WRAPPER_TEXTS: put(t('tools/licenses/' + n), os.path.join(lic, n))

def licences(lic, py, lib, rs):
    """the terms of everything in the package that others made. Who brings a part in adds its text here and its line to launcher/ui/credits.js."""
    here = lambda n: t('tools/licenses/' + n); at3 = t('ps3recomp/third_party/at3_standalone'); nuget = os.path.join(os.environ.get('NUGET_PACKAGES') or os.path.join(os.path.expanduser('~'), '.nuget', 'packages')); docs = os.path.join(rs, 'share', 'doc', 'rust')
    newest = lambda p: max(glob.glob(os.path.join(nuget, p, '*')), key=lambda d: [int(x) for x in re.findall(r'\d+', os.path.basename(d))], default='')
    net, web = newest('microsoft.netcore.app.runtime.win-x64'), newest('microsoft.web.webview2'); crypto = sorted(glob.glob(os.path.join(lib, 'pycryptodome-*.dist-info')))
    ours = t('tools/source_page/LICENSE'); ours = ours if os.path.isfile(ours) else t('LICENSE')      # (on the source page it lies on top)
    for name, src in {'Calypso.txt': ours, 'ps3recomp.txt': t('ps3recomp/LICENSE'), 'SMAA.txt': t('ps3recomp/third_party/smaa/LICENSE.txt'), 'MIT-parts.txt': here('MIT-parts.txt'), 'Real-ESRGAN.txt': here('Real-ESRGAN.txt'), 'Visual-Cpp.txt': here('Visual-Cpp.txt'), 'Fonts-OFL.txt': t('launcher/ui/paint/fonts/OFL.txt'),
                      'ATRAC3-decoder.txt': here('ATRAC3-decoder.txt'), 'ATRAC3-LGPL-2.1.txt': os.path.join(at3, 'COPYING.LGPLv2.1'), 'Python.txt': os.path.join(py, 'LICENSE.txt'), 'PyCryptodome.txt': os.path.join(crypto[-1] if crypto else lib, 'licenses', 'LICENSE.rst'),
                      'Rust-library.html': os.path.join(docs, 'COPYRIGHT-library.html'), 'Rust.html': os.path.join(docs, 'COPYRIGHT.html'), 'LLVM-Apache-2.0.txt': os.path.join(docs, 'licenses', 'Apache-2.0.txt'), 'LLVM-exception.txt': os.path.join(docs, 'licenses', 'LLVM-exception.txt'),
                      'dotNET.txt': os.path.join(net, 'LICENSE.TXT'), 'dotNET-third-party.txt': os.path.join(net, 'THIRD-PARTY-NOTICES.TXT'), 'WebView2.txt': os.path.join(web, 'LICENSE.txt'), 'WebView2-third-party.txt': os.path.join(web, 'NOTICE.txt')}.items(): put(src, os.path.join(lic, name))
    with zipfile.ZipFile(os.path.join(lic, 'ATRAC3-decoder-source.zip'), 'w', zipfile.ZIP_DEFLATED) as z:
        for d, _, names in os.walk(at3):
            for f in sorted(names): z.write(os.path.join(d, f), 'at3_standalone/' + os.path.relpath(os.path.join(d, f), at3))

# the order of ALL LICENSES.txt, and what each text is for: the names of the page CREDITS
TITLES = {'Calypso.txt': 'Calypso itself', 'ps3recomp.txt': 'ps3recomp', 'MIT-parts.txt': 'FidelityFX Super Resolution 1, NVAPI, envytools, stb, twistedmetal', 'SMAA.txt': 'SMAA', 'Real-ESRGAN.txt': 'Real-ESRGAN, ncnn', 'NVIDIA-DLSS.txt': 'NVIDIA DLSS', 'NVIDIA-DLSS-third-party.txt': 'NVIDIA DLSS: parts of others in it',
          'ReShade.txt': 'ReShade', 'ReShade-third-party.txt': 'ReShade: parts of others in it', 'RenoDX.txt': 'RenoDX and its add-on DLSS 5', 'RenoDX-third-party.txt': 'RenoDX: parts of others in it',
          'AMD-FSR.md': 'AMD FSR', 'AMD-FSR-third-party.md': 'AMD FSR: parts of others in it', 'Intel-XeSS.txt': 'Intel XeSS', 'Intel-XeSS-third-party.txt': 'Intel XeSS: parts of others in it', 'ATRAC3-decoder.txt': 'ATRAC3 decoder', 'ATRAC3-LGPL-2.1.txt': 'ATRAC3 decoder: its license', 'Fonts-OFL.txt': 'Five fonts',
          'Python.txt': 'Python', 'PyCryptodome.txt': 'PyCryptodome', 'LLVM-Apache-2.0.txt': 'LLVM, and Rust', 'LLVM-exception.txt': 'LLVM: the exceptions', 'dotNET.txt': '.NET', 'dotNET-third-party.txt': '.NET: parts of others in it', 'WebView2.txt': 'WebView2', 'WebView2-third-party.txt': 'WebView2: parts of others in it', 'Visual-Cpp.txt': 'Visual C++'}

def one_file(lic):
    """all of them in one text the page CREDITS opens (Bridge.cs, Licenses). A text without a title stops the package: whoever adds one names it."""
    def line(b):      # (a maker's text may mix both ways to write a (c) sign)
        try: return b.decode('utf-8-sig')
        except UnicodeDecodeError: return b.decode('cp1252', 'replace')
    have = {f for f in os.listdir(lic) if f.endswith(('.txt', '.md'))}; free = {n for x in UPSCALE.values() for n in x} | (set() if a.wrapper else set(WRAPPER_TEXTS)); no = sorted((have ^ set(TITLES)) - (free - have))      # (a package may go out without one of the three makers' files)
    if no: sys.exit('make_release: ALL LICENSES.txt and the folder do not agree: ' + ', '.join(no))
    out = ['LICENSES', '', 'The terms of Calypso itself come first. Calypso contains parts that others made: their terms follow, one after the other.', 'The terms of Rust and of its library are too long for this file: Rust.html and Rust-library.html, in the same folder.', ''] + ['  ' + n for f, n in TITLES.items() if f in have]
    for f, title in TITLES.items():
        if f in have: out += ['', '=' * 100, title, '(' + f + ')', '=' * 100, '', '\n'.join(line(l) for l in open(os.path.join(lic, f), 'rb').read().splitlines()).strip()]
    with open(os.path.join(lic, 'ALL LICENSES.txt'), 'w', encoding='utf-8-sig', newline='\r\n') as o: o.write('\n'.join(out) + '\n')

def put(src, to):
    if not os.path.isfile(src): sys.exit('make_release: missing: ' + src)
    os.makedirs(os.path.dirname(to), exist_ok=True); shutil.copyfile(src, to); origin[os.path.relpath(to, C).replace('\\', '/')] = src

def tree(src, to, want=lambda r: True):
    n = 0
    for d, sub, names in os.walk(src):
        sub[:] = [x for x in sub if x != '__pycache__']
        for f in names:
            r = os.path.relpath(os.path.join(d, f), src).replace('\\', '/')
            if want(r): put(os.path.join(d, f), os.path.join(to, *r.split('/'))); n += 1
    if not n: sys.exit('make_release: nothing to take from ' + src)

def sha(p):
    with open(p, 'rb') as f: return hashlib.file_digest(f, 'sha256').hexdigest()

def scripts():
    """the scripts the setup runs, and every script of ours one of them imports or starts"""
    dirs = [t('tools'), t('tools/othercars'), t('twistedmetal/tools'), t('ps3recomp/tools')]; have = {}
    for d in dirs:
        for f in glob.glob(os.path.join(d, '*.py')): have.setdefault(os.path.basename(f)[:-3], []).append(f)
    todo = 'setup_game setup_spu setup_updates newcars_assemble othercars_assemble lift2rs ipra regions_jobs audio_regions seed_gaps post_lift decrypt_self elf_parser find_functions ppu_loader ppu_lifter spu_lifter wrap_spu_elf build_spu_workloads pkg_extract'.split(); done = set()
    while todo:
        m = todo.pop()
        if m in done: continue
        done.add(m)
        for f in have[m]:
            s = open(f, encoding='utf-8').read(); names = set(re.findall(r"['\"/\\](\w+)\.py['\"]", s))
            for n in ast.walk(ast.parse(s)):
                if isinstance(n, ast.Import): names |= {x.name for x in n.names}
                elif isinstance(n, ast.ImportFrom) and n.module: names.add(n.module)
            todo += [n for n in names if n in have and n not in done and not n.startswith('test_')]
    return sorted(f for m in done for f in have[m])

def one(*roots, no=None):
    """what stands in these folders of the kit, as one word. A line end is no difference: git gives one tree CRLF and the next one LF, and that alone is no reason to build anything anew on a player's PC"""
    h = hashlib.sha256()
    for r in roots:
        for p in sorted(os.path.join(d, f) for d, _, n in os.walk(r) for f in n):
            if no and p.startswith(no): continue
            with open(p, 'rb') as f: h.update((os.path.relpath(p, KIT) + hashlib.sha256(f.read().replace(b'\r\n', b'\n')).hexdigest()).encode())
    return h.hexdigest()[:32]

def headers(): h = one(os.path.join(SRC, 'ps3recomp', 'runtime'), os.path.join(SRC, 'ps3recomp', 'include'), os.path.join(SRC, 'tools', 'player', 'inc'), os.path.join(SRC, 'twistedmetal', 'src', 'spu_native')); return SAME.get(h, h)      # (the last one: three of the sound chip's programs take tm_occ_rows.h from there)

def own_calls():
    """The kit has no source of ours, and tools/ipra.py reads there which of the game's functions our code calls by name: for these it keeps what they give back where our code looks for it. So the names go along as a list
    (missing until 1.1.7: ten functions came out otherwise on the player's PC than in our own program). Looked at afterwards: both ways must know the same names."""
    sys.path.insert(0, t('tools')); import ipra
    names = sorted(ipra.c_names(T)); p = os.path.join(SRC, *ipra.OWN_CALLS.split('/')); os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'w', encoding='ascii', newline='\n') as f: f.write('\n'.join(names) + '\n')
    if not names or ipra.c_names(SRC) != set(names): sys.exit('make_release: the kit does not know the functions our code calls by name')

def evil_hd(ev):
    """what makes the Evil HD pack on the player's PC (launcher/Services/EvilHdMaker.cs starts it): the two scripts and evilhd.exe, always of this tree's source. They lie beside the program, not in the kit:
    what is in the kit's tools/ belongs to kit.json's `texts`, and a changed line there means that the game is translated anew."""
    sys.path.insert(0, t('tools')); import setup_evilhd
    for f in ('setup_evilhd.py', 'evilhd_from_files.py'): put(t('tools', f), os.path.join(ENG, 'evilhd', f))
    put(setup_evilhd.ensure_tool(), os.path.join(ENG, 'evilhd', 'evilhd.exe'))
    for f, h in setup_evilhd.ESRGAN_FILES.items():
        if not os.path.isfile(os.path.join(ev, *f.split('/'))) or sha(os.path.join(ev, *f.split('/'))) != h: sys.exit('make_release: Real-ESRGAN is not as it was published: ' + f)

def tidy():
    """comments in the scripts, headers and pages point to our own notes, which a player does not have (lab/...): the package does not name them"""
    for top in (SRC, os.path.join(C, 'ui')):
        for d, _, names in os.walk(top):
            for f in names:
                if not f.endswith(('.py', '.h', '.txt', '.js', '.css', '.html', '.rs')): continue
                p = os.path.join(d, f); b = open(p, 'rb').read(); n = re.sub(rb'\blab[/\\\\](?!cars[/\\\\]ship\b)[a-z](?:[\w./\\\\-]|\*(?!/))*(?:\w|\*(?!/))', b'our notes', b)
                if n != b: open(p, 'wb').write(n)

def look_through():
    """what must not be in the package"""
    bad = []; me = [os.environ.get('USERNAME', ''), os.environ.get('COMPUTERNAME', ''), os.path.basename(MAIN) + '\\lab', os.path.basename(MAIN) + '/lab']; names = os.path.join(MAIN, 'lab', 'release_names.txt')
    if os.path.isfile(names): me += open(names, encoding='utf-8').read().split('\n')
    me = [w for w in me if len(w) > 3]; words = [(w, y, re.compile(x)) for w in me for y, x in ((w.lower().encode(), rb'(?<![a-z])' + re.escape(w.lower().encode()) + rb'(?![a-z])'), (w.lower().encode('utf-16-le'), rb'(?<![a-z]\0)' + re.escape(w.lower().encode('utf-16-le')) + rb'(?![a-z]\0)'))]
    places = re.compile(rb'[a-z]:[/\\\\]{1,2}users[/\\\\]|[a-z]:[/\\\\]{1,2}src[/\\\\]'); others = ('engine/kit/python/', 'engine/kit/rust/', 'engine/kit/clang/') + tuple('engine/' + d for d in UPSCALE)                    # files of others, byte for byte as published
    hint = [b':' + s + n for n in (b'users', b'src') for s in (b'/', b'\\', b'//', b'\\\\', b'/\\', b'\\/')] + [os.path.basename(MAIN).lower().encode()]      # (the plain look first: a search with rules takes minutes in the pack of the cars)
    for n in private(os.path.relpath(os.path.join(d, f), C) for d, _, names in os.walk(C) for f in names): bad.append(n.replace('\\', '/') + ': belongs to one PC (a key, settings, saves): it goes to nobody')
    for d, _, names in os.walk(C):
        for f in names:
            p = os.path.join(d, f); r = os.path.relpath(p, C).replace('\\', '/')
            if re.search(r'(?i)(^|/)(REPORT_|PLAN_|README|EBOOT)|\.(pdb|map|iso|pkg|psarc|self|sprx|elf|bin|dat|xvag|avi|cfg)$', r) and not r.startswith(others) and '/realesrgan/models/' not in r and r != 'mods/README.txt': bad.append(r + ': such a file is not for players')
            if re.search(r'(?i)(nvngx_dlssg|framegeneration|libxess_fg|libxell|sl\.\w+\.dll)', r): bad.append(r + ': makes frames up, never in Calypso')
            if re.search(r'(?i)nvngx_dlssnr', r): bad.append(r + ': the file every player brings himself, never in Calypso')
            if r.startswith(others): continue
            b = open(p, 'rb').read(); low = b.lower()
            for w, y, x in words:
                if y in low and x.search(low): bad.append(r + ': names a person or a place of ours (word %d of the list)' % (me.index(w) + 1))
            for x in (low, low[0::2], low[1::2]):      # (the second and third: text of 16 bits)
                m = places.search(x) if any(h in x for h in hint) else None
                if m: bad.append(r + ': a folder of this PC: ' + re.sub(r'[^\x20-\x7e]', '.', x[max(0, m.start() - 20):m.end() + 40].decode('latin-1')))
            if b[:8] == b'CALYPSO1' or b[:4] in (b'SCE\0', b'PSAR'): bad.append(r + ': a file of the game')
            if r.startswith('engine/kit/src/') and re.search(rb'func_[0-9A-F]{8}\(ppu_context\s*\*\s*ctx\)\s*\{', b) and not r.endswith('.py') and not r.endswith('.h'): bad.append(r + ': translated code of the game')
    return sorted(set(bad))


def main():
    if os.path.isdir(C): sys.exit('make_release: %s is there already' % C)
    v = re.search(r'TM_VERSION "([^"]+)"', open(t('twistedmetal/src/tm_version.h')).read())[1]
    for r in ('', 'ps3recomp', 'twistedmetal'):
        # (diff, not status: status calls a file changed that only lies here with other line ends. tmrs/Cargo.lock: cargo writes the translated crates into it, they are not in git)
        dirty = [f for f in subprocess.run(['git', '-C', t(r) if r else T, 'diff', '--name-only', 'HEAD'], capture_output=True, text=True).stdout.split('\n') if f.strip() and f != 'tmrs/Cargo.lock']
        if dirty and not a.test: sys.exit('make_release: uncommitted changes in %s (--test goes on): %s' % (r or T, ', '.join(dirty[:8])))
    v += '-test' if a.test else ''; b = t('twistedmetal/build-rust'); mk = t('tmrs/tools/maker/target/release/maker.exe')
    said = subprocess.run([mk, 'verify', os.path.join(b, 'engine', 'game.dat')], capture_output=True, text=True); m = re.search(r'id (\S+),', said.stdout)
    if said.returncode or not m: sys.exit('make_release: no engine in this tree: build it with TM_GAME_FILE=1 in the environment. ' + said.stderr)
    gid = m[1]; exe = os.path.join(b, 'engine', 'TwistedMetal.exe')
    if gid.encode() not in open(exe, 'rb').read(): sys.exit('make_release: TwistedMetal.exe and game.dat do not belong together')
    # a build without TM_GAME_FILE leaves the engine of an older build where it is: it would go to the players without a word
    age = os.path.getmtime; lib = t('tmrs/target/release/tm_ppu.lib')
    if age(exe) < age(os.path.join(b, 'twistedmetal.exe')) - 600 or (os.path.isfile(lib) and age(os.path.join(b, 'engine', 'game.dat')) < age(lib)): sys.exit('make_release: engine/ is older than twistedmetal.exe or the game\'s code: build the tree once more with TM_GAME_FILE=1 in the environment')
    # ---- the engine
    put(exe, os.path.join(ENG, 'TwistedMetal.exe')); put(mk, os.path.join(ENG, 'maker.exe')); put(os.path.abspath(a.cars) if a.cars else os.path.join(MAIN, 'lab', 'cars', 'ship', 'newcars.pack'), os.path.join(ENG, 'newcars.pack'))
    for f in ('calypso_designs.dll', 'calypso_at3.dll'): put(os.path.join(b, 'engine', f), os.path.join(ENG, f))       # paint jobs of other players; the sound's decoder (LGPL, therefore a file of its own)
    if os.path.isfile(os.path.join(b, 'calypso_pc.exe')): put(os.path.join(b, 'calypso_pc.exe'), os.path.join(ENG, 'calypso_pc.exe'))
    crt = sorted(glob.glob(r'C:\Program Files*\Microsoft Visual Studio\*\*\VC\Redist\MSVC\14*\x64\Microsoft.VC*.CRT'), key=lambda p: [int(x) for x in re.search(r'MSVC\\([\d.]+)', p)[1].split('.')])
    if not crt: sys.exit('make_release: the C++ DLLs of Visual Studio are not on this PC')
    need = {m.decode().lower() for f in glob.glob(os.path.join(ENG, '*.exe')) + glob.glob(os.path.join(ENG, 'calypso_*.dll')) for m in re.findall(rb'(?i)(?<![\w.])((?:msvcp|vcruntime|concrt)140\w*\.dll)(?=\0)', open(f, 'rb').read())}      # what our programs really ask for: a PC without Visual C++ has none of it
    for f in sorted(need | {'vcruntime140.dll'}): put(os.path.join(crt[-1], f), os.path.join(ENG, f))
    ev = os.path.join(MAIN, 'tools', 'realesrgan'); evil_hd(ev); tree(ev, os.path.join(ENG, 'evilhd', 'realesrgan'), lambda r: r.endswith(('.exe', '.dll')) or r.startswith('models/'))
    for f in glob.glob(os.path.join(ENG, '*.exe')) + glob.glob(os.path.join(ENG, 'evilhd', '*.exe')) + glob.glob(os.path.join(a.launcher or t('launcher/publish'), 'Calypso.exe')):      # a player called Юрий or 太郎: every program of ours takes paths as UTF-8 (twistedmetal/src/calypso_utf8.manifest)
        if b'activeCodePage' not in open(f, 'rb').read(): sys.exit('make_release: %s has no UTF-8 manifest: it opens nothing in a folder with foreign letters' % os.path.basename(f))
    # ---- the kit: our own part
    for f in scripts(): put(f, os.path.join(SRC, *os.path.relpath(f, T).replace('\\', '/').split('/')))
    put(t('tools/audio_hot.txt'), os.path.join(SRC, 'tools', 'audio_hot.txt')); [put(t('twistedmetal/tools/' + n), os.path.join(SRC, 'twistedmetal', 'tools', n)) for n in ('rate_places.txt', 'eighteen.txt')]; tree(t('tools/player'), os.path.join(SRC, 'tools', 'player')); tree(t('twistedmetal/data'), os.path.join(SRC, 'twistedmetal', 'data')); tree(t('tmrs/crates/ppu_rt/src'), os.path.join(SRC, 'tmrs', 'crates', 'ppu_rt', 'src'))
    for d in ('twistedmetal/src', 'ps3recomp/runtime/spu', 'ps3recomp/runtime/ppu', 'ps3recomp/runtime/platform', 'ps3recomp/include'): tree(t(d), os.path.join(SRC, *d.split('/')), lambda r: r.endswith('.h') and not re.match(r'(recomp|gen|spu_gen|compat)/', r) and '/tests/' not in '/' + r)
    own_calls()
    own = os.path.join(KIT, 'own'); put(t('tmrs/pgo-data/short_merged.profdata'), os.path.join(own, 'game.profdata')); put(os.path.join(b, 'engine', 'needs.txt'), os.path.join(own, 'needs.txt')); put(os.path.join(b, 'tm_spu_jobs.c'), os.path.join(own, 'tm_spu_jobs.c'))
    # ---- the kit: tools of others
    py = sys.base_prefix; no = re.compile(r'(?i)^(Lib/(test|idlelib|tkinter|turtledemo|ensurepip|site-packages|venv|lib2to3|pydoc_data|unittest)/|Doc|include|libs|Scripts|tcl|Tools|share|NEWS|DLLs/(_tkinter|tcl|tk|_test|_ctypes_test|sqlite3|_sqlite3|libcrypto|libssl|_ssl|py))')
    tree(py, os.path.join(KIT, 'python'), lambda r: not no.match(r) and r.lower() != 'pythonw.exe' and not r.endswith(('.pyc', '.chm', '.pdb')))
    lib = os.path.join(os.path.dirname(os.path.dirname(sys.executable)), 'Lib', 'site-packages') if sys.prefix != sys.base_prefix else os.path.join(py, 'Lib', 'site-packages')
    tree(os.path.join(lib, 'Crypto'), os.path.join(KIT, 'python', 'Lib', 'site-packages', 'Crypto'), lambda r: 'SelfTest/' not in r and not r.endswith('.pyi'))
    rs = subprocess.run(['rustc', '--print', 'sysroot'], capture_output=True, text=True, cwd=T).stdout.strip(); tree(os.path.join(rs, 'bin'), os.path.join(KIT, 'rust', 'bin'), lambda r: re.match(r'rustc_driver-\w+\.dll$', r)); tl = 'lib/rustlib/x86_64-pc-windows-msvc/lib'
    tree(os.path.join(rs, *tl.split('/')), os.path.join(KIT, 'rust', *tl.split('/')), lambda r: re.match(r'lib(core|compiler_builtins|rustc_std_workspace_core)-\w+\.(rlib|rmeta)$', r))
    put(os.path.join(a.llvm, 'bin', 'clang-cl.exe'), os.path.join(KIT, 'clang', 'clang-cl.exe')); inc = glob.glob(os.path.join(a.llvm, 'lib', 'clang', '*', 'include'))[-1]; tree(inc, os.path.join(KIT, 'clang', 'include'), lambda r: '/' not in r and not re.match(r'(arm|riscv|altivec|vecintrin|hexagon|hvx|opencl|hlsl|cuda|amdgpu|nvptx|gpu|wasm|msa|lsx|lasx|lasx|s390|htm|velintrin|sifive|andes|spirv|openacc|bfin|ppc|cet\.|arm64)', r))
    # ---- Calypso itself, licences, the first page
    la = a.launcher or t('launcher/publish')
    if os.path.isfile(os.path.join(la, 'Calypso.exe')) and 'Calypso (update test)'.encode('utf-16-le') in open(os.path.join(la, 'Calypso.exe'), 'rb').read(): sys.exit('make_release: this launcher is the one of tools/test_update.py')
    if os.path.isfile(os.path.join(la, 'Calypso.exe')): put(os.path.join(la, 'Calypso.exe'), os.path.join(C, 'Calypso.exe')); tree(os.path.join(la, 'ui'), os.path.join(C, 'ui'))
    elif not a.test: sys.exit('make_release: no launcher in %s (dotnet publish)' % la)
    if os.path.isfile(t('input.cfg.example')): put(t('input.cfg.example'), os.path.join(C, 'input.cfg.example'))
    put(t('mods/README.txt'), os.path.join(C, 'mods', 'README.txt'))      # the page MODS points to it
    lic = os.path.join(C, 'licenses'); licences(lic, py, lib, rs); upscalers(b, ENG, lic); wrapper(ENG, lic); one_file(lic)
    put(t('tools/player/HOW TO START.txt'), os.path.join(C, 'HOW TO START.txt')); os.remove(os.path.join(SRC, 'tools', 'player', 'HOW TO START.txt'))
    tidy()
    # ---- what belongs together: other texts = translated anew, other tools = compiled anew, other id = another game file
    json.dump({'version': v, 'id': gid, 'clang': CLANG, 'texts': one(os.path.join(SRC, 'tools'), os.path.join(SRC, 'twistedmetal', 'tools'), os.path.join(SRC, 'twistedmetal', 'data'), os.path.join(SRC, 'ps3recomp', 'tools'), no=os.path.join(SRC, 'tools', 'player') + os.sep),      # (not the setup's own script: a better one is no reason to translate the game again)
               'tools': sha(os.path.join(own, 'game.profdata'))[:8] + headers() + sha(glob.glob(os.path.join(KIT, 'rust', 'bin', '*.dll'))[0])[:8] + sha(os.path.join(KIT, 'clang', 'clang-cl.exe'))[:8]}, open(os.path.join(KIT, 'kit.json'), 'w'), indent=1)
    files = {os.path.relpath(os.path.join(d, f), C).replace('\\', '/'): os.path.join(d, f) for d, _, n in os.walk(C) for f in n}
    json.dump({'version': v, 'id': gid, 'files': {r: [os.path.getsize(p), sha(p)] for r, p in sorted(files.items())}}, open(os.path.join(ENG, 'release.json'), 'w'), indent=0)
    size = {}
    for r, p in files.items(): k = '/'.join(r.split('/')[:3]) if r.startswith('engine/kit') else '/'.join(r.split('/')[:2]) if r.startswith('engine/') else r.split('/')[0]; size[k] = size.get(k, 0) + os.path.getsize(p)
    for k, n in sorted(size.items(), key=lambda x: -x[1]): print('%9.1f MB  %s' % (n / 1e6, k))
    print('%9.1f MB  together, version %s, game file %s' % (sum(size.values()) / 1e6, v, gid)); bad = look_through()
    for l in bad: print('NOT FOR PLAYERS  ' + l)
    fine = not (bad and not a.test); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    z = os.path.join(OUT, 'Calypso-%s.zip' % v)
    def zipped():
        with zipfile.ZipFile(z, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as o:
            for d, _, n in os.walk(C):
                for f in sorted(n): p = os.path.join(d, f); o.write(p, os.path.relpath(p, OUT))
    with ThreadPoolExecutor(1) as x:      # the setup's zip beside the packs of the update: both only read the package, and each of them takes minutes
        job = x.submit(zipped) if (a.zip or a.setup) and fine else None
        if a.site and fine: import update_list; update_list.site(C, os.path.abspath(a.site), a.news)
        if job: job.result()
    if job:
        print('%s: %.1f MB, SHA-256 %s' % (z, os.path.getsize(z) / 1e6, sha(z)))
        if a.setup: import make_setup; exe = make_setup.setup(OUT, OUT, z, a.dotnet)
        if not a.zip: os.remove(z)
    if a.site and a.setup and fine: shutil.copyfile(exe, os.path.join(os.path.abspath(a.site), 'upload', 'Calypso-Setup.exe'))
    return 1 if bad else 0


sys.exit(main())
