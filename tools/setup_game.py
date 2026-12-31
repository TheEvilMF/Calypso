# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""First-time setup: the game's program, version 1.06, decrypted and translated (after tools/setup_updates.py).

    python -I tools/setup_game.py [--root <project folder>] [-j N]

  1. decrypts updates/eboot/EBOOT.BIN (the 1.06 program from the official update) into twistedmetal/input/EBOOT.ELF
     (twistedmetal/tools/decrypt_self.py, its keys built in) and checks it is the program this port is built for;
  2. analyses it into twistedmetal/meta (imports, functions, loader tables), adds the function entries the analysis
     cannot see (twistedmetal/data/lift_entries_0106.txt) and translates it into C++ (twistedmetal/src/recomp,
     ps3recomp ppu_lifter.py); checks that no call goes into code that was not translated;
  3. applies the port's hooks (twistedmetal/tools/post_lift.py) and writes the Rust game code (tmrs/recomp,
     tools/lift2rs.py with the whole-program register analysis, tools/ipra.py).
Exit 0 when everything is in place. The build itself is tools/build_rust.bat.
"""
import argparse
import glob
import hashlib
import os
import shutil
import struct
import subprocess
import sys

# the loaded part of the 1.06 program (ELF header, program headers and their segments): what every decryption of
# UP9000-BCUS98106_00-TWISTEDMETAL0106's EBOOT.BIN must give
PROGRAM_SHA1 = '4d52f96866f0ad211447c5d41cc7700688ea49e4'
CODE_END = '0xC8E89C'
TOC = '0xF31AC0'


def program_sha1(path):
    d = open(path, 'rb').read()
    h = hashlib.sha1(d[:0x40])
    phoff = struct.unpack('>Q', d[0x20:0x28])[0]
    phsz, phnum = struct.unpack('>HH', d[0x36:0x3A])
    for i in range(phnum):
        ph = d[phoff + i * phsz:phoff + i * phsz + 56]
        _, _, off, _, _, fsz, _, _ = struct.unpack('>IIQQQQQQ', ph)
        h.update(ph)
        h.update(d[off:off + fsz])
    return h.hexdigest()


def run(cmd, cwd, out=None):
    print('  ' + ' '.join(os.path.basename(c) if os.sep in c or '/' in c else c for c in cmd[:5]) + ' ...', flush=True)
    with open(out, 'w') if out else open(os.devnull, 'w') as so:
        r = subprocess.run(cmd, cwd=cwd, stdout=so if out else subprocess.PIPE, stderr=subprocess.PIPE, text=True, encoding='utf-8', errors='replace')
    if r.returncode != 0:
        raise SystemExit(f'setup_game: {os.path.basename(cmd[4])} failed:\n{((r.stdout or "") + r.stderr)[-3000:]}')
    return r.stdout or ''


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--root', default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    ap.add_argument('-j', type=int, default=max(1, (os.cpu_count() or 4) - 2))
    a = ap.parse_args()
    root = a.root
    tm = os.path.join(root, 'twistedmetal')
    P = os.path.join(root, 'ps3recomp', 'tools')
    py = sys.executable
    elf = os.path.join(tm, 'input', 'EBOOT.ELF')
    meta = os.path.join(tm, 'meta')
    os.makedirs(os.path.dirname(elf), exist_ok=True)
    os.makedirs(meta, exist_ok=True)

    print('setup_game: the 1.06 program')
    if not (os.path.isfile(elf) and program_sha1(elf) == PROGRAM_SHA1):
        run([py, '-I', '-X', 'utf8', os.path.join(tm, 'tools', 'decrypt_self.py'), os.path.join(root, 'updates', 'eboot', 'EBOOT.BIN'),
             '-o', elf], cwd=tm)
        if program_sha1(elf) != PROGRAM_SHA1:
            raise SystemExit('setup_game: the decrypted program is not the 1.06 one this port is built for')
    print('  input/EBOOT.ELF: the 1.06 program (checked)')

    run([py, '-I', '-X', 'utf8', os.path.join(P, 'elf_parser.py'), elf, '--imports'], cwd=tm, out=os.path.join(meta, 'imports.json'))
    run([py, '-I', '-X', 'utf8', os.path.join(P, 'find_functions.py'), elf, '--output', os.path.join(meta, 'functions.json')], cwd=tm)
    run([py, '-I', '-X', 'utf8', os.path.join(P, 'ppu_loader.py'), elf, '-o', meta + os.sep], cwd=tm)
    run([py, '-I', '-X', 'utf8', os.path.join(tm, 'tools', 'seed_gaps.py'), '--functions', os.path.join(meta, 'functions.json'),
         '--out', os.path.join(meta, 'functions.seeded.json'), '--code-hi', CODE_END,
         '--targets', os.path.join(tm, 'data', 'lift_entries_0106.txt')], cwd=tm)

    recomp = os.path.join(tm, 'src', 'recomp')
    if os.path.isdir(recomp):
        shutil.rmtree(recomp)
    run([py, '-I', '-X', 'utf8', os.path.join(P, 'ppu_lifter.py'), elf, '--functions', os.path.join(meta, 'functions.seeded.json'),
         '--hle-stubs', os.path.join(meta, 'EBOOT.imports.json'), '--code-end', CODE_END, '--toc', TOC,
         '--output', recomp, '-j', str(a.j)], cwd=tm, out=os.path.join(meta, 'lift.log'))
    dropped = sum(open(f, encoding='utf-8', errors='replace').read().count('bl -> non-code')
                  for f in glob.glob(os.path.join(glob.escape(recomp), '*.cpp')))
    if dropped:
        raise SystemExit(f'setup_game: {dropped} calls go into code that was not translated')
    print('  translated; every call lands in translated code')

    run([py, '-I', '-X', 'utf8', os.path.join(tm, 'tools', 'post_lift.py')], cwd=tm, out=os.path.join(meta, 'post_lift.log'))
    rs = os.path.join(root, 'tmrs', 'recomp')
    if os.path.isdir(rs):
        shutil.rmtree(rs)
    run([py, '-I', '-X', 'utf8', os.path.join(root, 'tools', 'lift2rs.py'), '--src', recomp, '--out', rs, '--cxx-names',
         '--ipra', '--elf', elf, '-j', str(a.j)],
        cwd=root, out=os.path.join(meta, 'lift2rs.log'))
    print('setup_game: done')
    return 0


if __name__ == '__main__':
    sys.exit(main())
