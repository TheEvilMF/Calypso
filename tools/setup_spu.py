# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""First-time setup: the game's SPU programs, from the decrypted 1.06 program (twistedmetal/input/EBOOT.ELF).

    python -I tools/setup_spu.py [--root <project folder>] [-j N]

  1. cuts the 40 SPU programs out of EBOOT.ELF by twistedmetal/data/spu_programs_0106.json (offset, size, SHA-1):
     11 embedded SPU ELF images -> meta/spu/<name>.elf; 28 job-queue programs and the audio mixer's policy module ->
     meta/jobs/spujob_<fp>_<size>.bin, wrapped as ELFs in meta/jobelf (jobs run at LS 0, the policy module at 0xA00);
  2. translates each into src/spu_gen/<name> (ps3recomp spu_lifter.py, merged chunks). The entry points the
     translator does not find by itself -- code reached through pointers, collected while the game ran -- come from
     twistedmetal/data/spu_entries.json and are added in a second pass;
  3. compiles the job programs and the audio mixer as regions (tools/regions_jobs.py, tools/audio_regions.py);
  4. writes the SPU workload table, twistedmetal/src/gen/spu_workloads.c.
Exit 0 when every program is in place.
"""
import argparse
import concurrent.futures as cf
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys


def run(cmd, cwd=None, env=None):
    r = subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, text=True, encoding='utf-8', errors='replace')
    if r.returncode != 0:
        raise SystemExit(f'setup_spu: {" ".join(os.path.basename(c) for c in cmd[:5])} failed:\n{(r.stdout + r.stderr)[-3000:]}')
    return r.stdout


def entries_in(src, name):
    if not os.path.isfile(src):
        return set()
    txt = open(src, encoding='utf-8', errors='replace').read()
    return set(re.findall(r'^void ' + re.escape(name) + r'_spu_func_([0-9A-F]{8})\(', txt, re.M))


def lift(py, lifter, elf, name, out, want):
    """Translate one program; a second pass adds the entry points the first one did not find."""
    base = [py, '-I', '-X', 'utf8', lifter, elf, '--auto-functions', elf, '--symbol-prefix', name + '_', '--merge-chunks', '-o', out]
    run(base)
    missing = sorted(set(want) - entries_in(os.path.join(out, 'spu_recomp.c'), name))
    if missing:
        shutil.rmtree(out)
        run(base + ['--extra-funcs', ','.join('0x' + m for m in missing)])
    got = entries_in(os.path.join(out, 'spu_recomp.c'), name)
    still = set(want) - got
    return name, len(got), len(missing), len(still)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--root', default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    ap.add_argument('-j', type=int, default=max(1, (os.cpu_count() or 4) - 2))
    a = ap.parse_args()
    tm = os.path.join(a.root, 'twistedmetal')
    tools = os.path.join(a.root, 'ps3recomp', 'tools')
    py = sys.executable
    table = json.load(open(os.path.join(tm, 'data', 'spu_programs_0106.json')))['programs']
    want = json.load(open(os.path.join(tm, 'data', 'spu_entries.json')))
    elf = open(os.path.join(tm, 'input', 'EBOOT.ELF'), 'rb').read()
    for d in ('meta/spu', 'meta/jobs', 'meta/jobelf', 'src/spu_gen', 'src/gen'):
        os.makedirs(os.path.join(tm, d), exist_ok=True)

    print(f'setup_spu: {len(table)} SPU programs from input/EBOOT.ELF')
    elfs = {}
    for p in table:
        b = elf[p['offset']:p['offset'] + p['size']]
        if hashlib.sha1(b).hexdigest() != p['sha1']:
            raise SystemExit(f'setup_spu: {p["name"]} is not where it should be in EBOOT.ELF (is this the 1.06 program?)')
        if p['kind'] == 'image':
            path = os.path.join(tm, 'meta', 'spu', p['name'] + '.elf')
            open(path, 'wb').write(b)
        else:
            raw = os.path.join(tm, 'meta', 'jobs', p['dump'])
            open(raw, 'wb').write(b)
            path = os.path.join(tm, 'meta', 'jobelf', p['name'] + '.elf')
            base = '0xA00' if p['kind'] == 'pm' else '0x0'
            run([py, '-I', '-X', 'utf8', os.path.join(tools, 'wrap_spu_elf.py'), raw, '--entry', base, '--base', base, '--out', path])
        elfs[p['name']] = path

    print(f'  translating ({a.j} at a time) ...', flush=True)
    lifter = os.path.join(tools, 'spu_lifter.py')
    gen = os.path.join(tm, 'src', 'spu_gen')
    jobs = []
    with cf.ThreadPoolExecutor(a.j) as ex:
        for name, path in elfs.items():
            out = os.path.join(gen, name)
            if os.path.isdir(out):
                shutil.rmtree(out)
            jobs.append(ex.submit(lift, py, lifter, path, name, out, want.get(name, [])))
        bad = []
        for f in cf.as_completed(jobs):
            name, got, added, still = f.result()
            if still:
                bad.append(f'{name}: {still} entry points could not be added')
        if bad:
            raise SystemExit('setup_spu: ' + '; '.join(bad))
    print(f'  {len(elfs)} programs translated, {sum(len(v) for v in want.values())} entry points')

    print('  regions (job programs, audio mixer) ...', flush=True)
    run([py, '-I', '-X', 'utf8', os.path.join(a.root, 'tools', 'regions_jobs.py')])
    run([py, '-I', '-X', 'utf8', os.path.join(a.root, 'tools', 'audio_regions.py')])
    run([py, '-I', '-X', 'utf8', os.path.join(tools, 'build_spu_workloads.py'), '--images', os.path.join(tm, 'meta', 'spu'),
         '--lifted', gen, '--out', os.path.join(tm, 'src', 'gen', 'spu_workloads.c'),
         '--register-fn', 'tm_spu_register_all', '--title', 'twistedmetal'])
    print('setup_spu: done')
    return 0


if __name__ == '__main__':
    sys.exit(main())
