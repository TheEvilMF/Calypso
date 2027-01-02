#!/usr/bin/env python3
"""Makes the Evil HD pack (the game's textures redrawn at 2x to 4x) on this PC, from the player's own files.

    python tools/setup_evilhd.py [--no-download]                                        ours: the whole pack in one go (tools\\setup.ps1)
    python setup_evilhd.py --home <folder> --tool <evilhd.exe> --esrgan <exe> --talk    a player's: Calypso.exe starts it (launcher\\Services\\EvilHdMaker.cs)

1. Real-ESRGAN (the upscaler, BSD licence): kept if there and right, else its official release from GitHub, checked against the SHA-256 of
   the release file before anything is taken out of it. A player has it in the package: there nothing is fetched, only checked;
2. evilhd_from_files.py: every texture the game files hold, written to evilhd\\make\\src, archive by archive, and what each is for (uses.txt);
3. evilhd.exe makes them in blocks of 40 (a few seconds each) -> evilhd\\pack (Real-ESRGAN 4x, then recipe3.h: colours first, the normal maps
   after them, because their new fine relief comes out of the finished colours);
   the upscaler's 4x pictures of one block take up to 0.5 GB, and are gone before the next one.
**It may be ended at any moment** (the game starts, the PC goes off): what is made is made, and it goes on with the block it was in. It ends
by itself when its input closes (--talk), and everything it started with it. A pack made by an older recipe (evilhd\\pack\\recipe.txt) is made
anew in evilhd\\pack_new, stays in use until that is complete, and is then replaced. recipe.txt is written when all of it is made: then the
launcher switches Evil HD on. Uses the graphics card (Vulkan); Calypso plays without it.
The few textures the game builds while it runs (car paint) are still made after the game that first shows them.

What it prints with --talk:
  scan <done> <of>                 reads the game's files
  make <parts of 1000> <seconds>   how far, and how long it still takes (-1: not known yet)
  ready <textures>                 all of it is made (end code 0)
  (end code 6: another one works in this folder already)
  slow <seconds>                   it would take more than three hours: asks first (end code 5; --yes goes on)
  stop <code> <HEADLINE>|<sentence>     and it ends with that code: 1 our own fault, 3 this PC's graphics card, 4 no room, 7 parts of Calypso are missing
"""
import argparse
import ctypes
import hashlib
import os
import shutil
import subprocess
import sys
import threading
import time
import urllib.request
import zipfile
import zlib

ESRGAN_URL = ('https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/'
              'realesrgan-ncnn-vulkan-20220424-windows.zip')
ESRGAN_SHA256 = 'abc02804e17982a3be33675e4d471e91ea374e65b70167abc09e31acb412802d'
ESRGAN_SIZE = 45474481
# what we take out of it, with the check sum of each (a virus scanner or a broken unzip may have changed the player's)
ESRGAN_FILES = {'realesrgan-ncnn-vulkan.exe': '07e49f7cbb4ede01ae4dd4c399d3a7e5846e3d2085c3128eff881e55cb7b1a0c',
                'vcomp140.dll': '8f72ef2e483465444b2059fc6744d6cb22cd8d8a27f6fa56befd2a42dcd0f78b',
                'models/realesrgan-x4plus.bin': '713ee713b0353afaa27976f0563a64a5043bd70b9bd8936c2e26e25ebcdbcddf',
                'models/realesrgan-x4plus.param': '35330ececcea33b6c397a72548e788d5d53becee4734c50b7fada36e89f10a86'}
BLOCK = 40                    # textures at a time, and not more than BLOCK_PX of their pixels
BLOCK_PX = 12 << 20
RECIPE = '3'                  # how evilhd.cpp makes a texture; 2 = the original's colours kept (1 let the upscaler shift them), 3 = recipe3.h: normal maps too,
                              # 4x for what is 512 and smaller, one picture for a texture near and far (alias.txt). EvilHdMaker.cs has the number too
ROOM_ALL = 11 << 30           # 8.4 GB of pack, the originals still waiting, one block (EvilHdMaker.cs says the same number)
ROOM_BLOCK = 3 << 29          # 1.5 GB: with less than that nothing is begun, the player's drive is not filled to the brim
SLOW = 3 * 3600
NOWIN = 0x08000000

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
talk = False


class Stop(Exception):
    def __init__(s, code, head, text):
        super().__init__(head)
        s.code, s.head, s.text = code, head, text


MISSING = Stop(7, 'PARTS OF CALYPSO ARE MISSING', 'Unzip Calypso again over this folder. Your game and your saves are safe.')


def say(msg):                                  # for people: our own setup's window, the player's log
    print('evilhd: ' + msg, file=sys.stderr if talk else sys.stdout, flush=True)


def tell(line):                                # for the launcher
    if talk:
        print(line, flush=True)


# ---------------------------------------------------------------- the tools
def right(path, sha):
    try:
        with open(path, 'rb') as f:
            return hashlib.sha256(f.read()).hexdigest() == sha
    except OSError:
        return False


def wine():
    """Linux: Wine has a vcomp140.dll of its own, and Microsoft's is not in that package (tools/linux/make_player.py: MICROSOFT)"""
    try:
        return hasattr(ctypes.WinDLL('ntdll'), 'wine_get_version')
    except (AttributeError, OSError):
        return False


def ensure_esrgan(dest, download):
    exe = os.path.join(dest, 'realesrgan-ncnn-vulkan.exe')
    have = lambda f: os.path.exists(os.path.join(dest, *f.split('/')))
    if all(right(os.path.join(dest, *f.split('/')), h) or f == 'vcomp140.dll' and not have(f) and wine() for f, h in ESRGAN_FILES.items()):
        return exe
    if talk:
        raise MISSING
    if not download:
        raise SystemExit('evilhd: Real-ESRGAN is not in ' + dest + ', or not as it was published (and downloads are off)')
    os.makedirs(dest, exist_ok=True)
    zpath = os.path.join(dest, 'realesrgan.zip.part')
    say('getting Real-ESRGAN (43 MB, from its GitHub release) ...')
    h = hashlib.sha256()
    with urllib.request.urlopen(ESRGAN_URL, timeout=60) as r, open(zpath, 'wb') as f:
        got = 0
        while True:
            b = r.read(1 << 20)
            if not b:
                break
            f.write(b)
            h.update(b)
            got += len(b)
    if got != ESRGAN_SIZE or h.hexdigest() != ESRGAN_SHA256:
        os.remove(zpath)
        raise SystemExit('evilhd: the Real-ESRGAN download is not the expected file (size or SHA-256 differ)')
    with zipfile.ZipFile(zpath) as z:
        for name in ESRGAN_FILES:
            out = os.path.join(dest, *name.split('/'))
            os.makedirs(os.path.dirname(out), exist_ok=True)
            with z.open(name) as src, open(out, 'wb') as dst:
                dst.write(src.read())
    os.remove(zpath)
    say('Real-ESRGAN: ready (checked)')
    return exe


def ensure_tool():
    src = os.path.join(HERE, 'evilhd', 'evilhd.cpp')
    exe = os.path.join(HERE, 'evilhd', 'evilhd.exe')
    man = os.path.join(ROOT, 'twistedmetal', 'src', 'calypso_utf8.manifest')      # as all our programs: paths are UTF-8
    if not os.path.isfile(man):
        man = os.path.join(ROOT, '..', 'twistedmetal', 'src', 'calypso_utf8.manifest')
    if os.path.exists(exe) and os.path.getmtime(exe) >= max(os.path.getmtime(os.path.join(HERE, 'evilhd', f)) for f in ('evilhd.cpp', 'recipe3.h', 'bc7_enc.h', 'dxup.h')) and b'activeCodePage' in open(exe, 'rb').read():
        return exe
    say('building the Evil HD tool ...')
    obj = os.path.join(ROOT, 'runs', 'evilhd_build')
    os.makedirs(obj, exist_ok=True)
    env = os.path.join(HERE, 'env.bat')
    line = (f'call "{env}" >nul 2>&1 & clang-cl /nologo /O2 /EHsc /std:c++17 /W1 -mavx2 -mfma "{src}" '
            f'/Fo:"{os.path.join(obj, "evilhd.obj")}" /Fe:"{exe}" /link /MANIFEST:EMBED "/MANIFESTINPUT:{man}"')
    # one string: a list would have its quotes escaped for a C program, which cmd does not undo
    r = subprocess.run(f'cmd /d /s /c "{line}"', capture_output=True, text=True)
    if r.returncode != 0 or not os.path.exists(exe):
        sys.stdout.write(r.stdout[-2000:] + r.stderr[-2000:])
        raise SystemExit('evilhd: the Evil HD tool did not build')
    return exe


# ---------------------------------------------------------------- beside other work
def quietly():
    """what we start ends with us, however we end; everything else on this PC goes first; no sleep in the middle of it"""
    from ctypes import wintypes as W

    class B(ctypes.Structure):
        _fields_ = [('a', ctypes.c_int64 * 2), ('flags', W.DWORD), ('b', ctypes.c_size_t * 2), ('c', W.DWORD), ('d', ctypes.c_size_t), ('e', W.DWORD * 2)]

    class X(ctypes.Structure):
        _fields_ = [('basic', B), ('io', ctypes.c_uint64 * 6), ('m', ctypes.c_size_t * 4)]
    k32 = ctypes.WinDLL('kernel32', use_last_error=True)
    k32.CreateJobObjectW.restype = k32.GetCurrentProcess.restype = W.HANDLE
    j, x, me = W.HANDLE(k32.CreateJobObjectW(None, None)), X(), W.HANDLE(k32.GetCurrentProcess())
    x.basic.flags = 0x2000
    if not (k32.SetInformationJobObject(j, 9, ctypes.byref(x), ctypes.sizeof(x)) and k32.AssignProcessToJobObject(j, me)):
        say('no job object: %d' % ctypes.get_last_error())
    k32.SetPriorityClass(me, 0x40)                       # idle, and so is all we start; the same for the drive: the game's files are read (several GB) when nobody else reads
    ctypes.WinDLL('ntdll').NtSetInformationProcess(me, 33, ctypes.byref(W.ULONG(1)), 4)
    k32.SetThreadExecutionState(0x80000001)

    def listen():
        for _ in iter(sys.stdin.readline, ''):
            pass
        os._exit(0)                                      # Calypso is gone, or wants the graphics card for the game: the job takes the rest along
    threading.Thread(target=listen, daemon=True).start()
    return j


def free_memory():
    class M(ctypes.Structure):
        _fields_ = [('n', ctypes.c_uint32), ('load', ctypes.c_uint32), ('q', ctypes.c_uint64 * 7)]
    m = M(ctypes.sizeof(M))
    return m.q[1] if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(m)) else 4 << 30


def alone(at):
    """one at a time in this folder, also when two people are logged on: the lock goes with the process, however it ends"""
    import msvcrt
    f = open(os.path.join(at, 'make.lock'), 'ab')
    try:
        msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
    except OSError:
        say('another one is at work in ' + at)
        raise SystemExit(6)
    return f


# ---------------------------------------------------------------- the pack
def pixels(name):                                        # <content hash>_<w>x<h>[.dds]
    w, h = name[:-4].split('_')[1].split('x') if name.endswith('.dds') else name.split('_')[1].split('x')
    return int(w) * int(h)


def dds_in(d):
    return {f for f in os.listdir(d) if f.endswith('.dds') and '_' in f} if os.path.isdir(d) else set()


def lines_of(path):
    try:
        with open(path, encoding='latin1') as f:
            return {l.strip() for l in f if l.strip()}
    except OSError:
        return set()


def whole(path):
    """a picture of the pack is as long as its head says (a power cut leaves empty or short ones)"""
    try:
        with open(path, 'rb') as f:
            h = f.read(148)
            n = f.seek(0, 2)
    except OSError:
        return False
    if len(h) < 148 or h[:4] != b'DDS ' or h[84:88] != b'DX10':
        return False
    y, x = (int.from_bytes(h[k:k + 4], 'little') for k in (12, 16))
    need = 148
    while True:
        need += max(1, (x + 3) // 4) * max(1, (y + 3) // 4) * 16
        if x <= 1 and y <= 1:
            return n == need
        x, y = max(1, x // 2), max(1, y // 2)


def whole_original(path):
    """an original is as long as its head says, and its picture is the one that was written (a power cut leaves empty ones, or nothing but zeros in the right length)"""
    try:
        with open(path, 'rb') as f:
            b = f.read()
    except OSError:
        return False
    if len(b) < 128 or b[:4] != b'DDS ':
        return False
    h, w, crc = (int.from_bytes(b[k:k + 4], 'little') for k in (12, 16, 32))
    n = max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * (8 if b[84:88] == b'DXT1' else 16)
    return len(b) >= 128 + n and (not crc or zlib.crc32(b[128:128 + n]) == crc)       # (what a game showed has no check sum)


def recipe_of(d):
    return ''.join(lines_of(os.path.join(d, 'recipe.txt')))


def settle(new, final):
    """what an exchange of the two packs has left when it was cut off: a complete new pack goes in place, the old one goes away"""
    if recipe_of(new) == RECIPE and recipe_of(final) != RECIPE:
        say('the new pack is complete, only the exchange was cut off')
        if os.path.isdir(final):
            swap_in(new, final)
        else:
            os.rename(new, final)
    if recipe_of(final) == RECIPE:
        for d in (new, final + '_old'):
            if os.path.isdir(d):
                shutil.rmtree(d, ignore_errors=True)


def swap_in(pack, final):
    """The new pack takes the old one's place. Textures only the old one has (car paint seen in play, whose
    originals are not in the game files) move over as they are; not the small ones that alias.txt gives the full one's picture."""
    kept, not_these = 0, {l.split()[0] for l in lines_of(os.path.join(pack, 'alias.txt'))} | lines_of(os.path.join(pack, 'skip.txt'))
    for f in os.listdir(final):
        if f.endswith('.dds') and f[:-4] not in not_these and not os.path.exists(os.path.join(pack, f)):
            os.replace(os.path.join(final, f), os.path.join(pack, f))
            kept += 1
    write(os.path.join(pack, 'recipe.txt'), RECIPE + '\n')
    away = final + '_old'
    if os.path.isdir(away):
        shutil.rmtree(away)
    os.rename(final, away)          # fails, with nothing lost, while a game has the pack open
    os.rename(pack, final)
    shutil.rmtree(away, ignore_errors=True)
    say(f'the new pack is in place ({kept} textures kept from the old one)')


def write(path, text):
    with open(path + '.new', 'w') as f:
        f.write(text)
        f.flush()
        os.fsync(f.fileno())
    os.replace(path + '.new', path)


def room(at):
    """free bytes of the drive (CALYPSO_FREE_MB: a made-up number, for tests)"""
    made = os.environ.get('CALYPSO_FREE_MB', '')
    return int(made) << 20 if made.isdigit() else shutil.disk_usage(at).free


def gb(n):
    return '%d GB' % -(-n // (1 << 30)) if n > 1 << 30 else '1 GB'


def no_room(at, need):
    return Stop(4, 'NOT ENOUGH ROOM FOR EVIL HD', 'It needs %s more on drive %s. There are %d GB. Make some room: it goes on by itself.' % (gb(need), os.path.splitdrive(at)[0], room(at) >> 30))


class Maker:
    def __init__(s, a):
        s.a, s.ev = a, os.path.join(a.home, 'evilhd')
        s.final, s.new, s.make = (os.path.join(s.ev, n) for n in ('pack', 'new', 'make'))
        s.src, s.block, s.work = (os.path.join(s.make, n) for n in ('src', 'block', 'work'))
        s.keys, s.all, s.badfile, s.uses = (os.path.join(s.make, n) for n in ('found.txt', 'all.txt', 'bad.txt', 'uses.txt'))
        s.tile, s.note = 256, os.path.join(s.final, 'recipe.txt')

    def recipe(s):
        return recipe_of(s.final)

    def run(s, *cmd):
        r = subprocess.run(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace', creationflags=NOWIN)
        return r.returncode, r.stdout

    def go(s):
        os.makedirs(s.ev, exist_ok=True)
        s.only = alone(s.ev)
        settle(os.path.join(s.ev, 'pack_new'), s.final)
        for d in (s.final, s.new):
            os.makedirs(d, exist_ok=True)
        made = dds_in(s.final)
        if talk and s.recipe() == RECIPE and not dds_in(s.new):
            tell('ready %d' % len(made))
            return
        old = bool(made) and (s.recipe() or ('' if talk or os.path.isdir(s.make) else '1')) not in ('', RECIPE)
        s.pack = os.path.join(s.ev, 'pack_new') if old else s.final
        if old:
            say('the pack is from an older version of Evil HD: making it anew (the old one stays in use until then)')
            os.makedirs(s.pack, exist_ok=True)                                      # (its skip.txt stays behind: normal maps are in there)
        for d in (s.src, s.block):
            os.makedirs(d, exist_ok=True)
        for f in os.listdir(s.block):                      # the block it was in when it was ended
            os.replace(os.path.join(s.block, f), os.path.join(s.src, f))
        for f in os.listdir(s.pack):                       # begun when it was ended
            if f.endswith('.tmp'):
                os.remove(os.path.join(s.pack, f))
        for f in dds_in(s.pack):
            if not whole(os.path.join(s.pack, f)):
                say('damaged, made anew: ' + f)
                os.remove(os.path.join(s.pack, f))
        s.esrgan = ensure_esrgan(os.path.dirname(s.a.esrgan) if s.a.esrgan else os.path.join(HERE, 'realesrgan'), not (talk or s.a.no_download))
        s.tool = s.a.tool or ensure_tool()
        if not os.path.isfile(s.tool):
            raise MISSING
        if not os.path.isfile(s.all):
            have = sum(os.path.getsize(os.path.join(s.pack, f)) for f in dds_in(s.pack))
            if room(s.ev) < max(ROOM_ALL - have, ROOM_BLOCK):
                raise no_room(s.ev, max(ROOM_ALL - have, ROOM_BLOCK))
        s.card()
        for again in range(3):
            s.scan()
            if not s.bake():
                break
            if again == 2:
                raise Stop(1, 'EVIL HD STOPPED', 'What is written to this drive arrives damaged. Look the drive over with Windows, then open Calypso again.')
        if old:
            swap_in(s.pack, s.final)
        else:
            write(s.note, RECIPE + '\n')
        shutil.rmtree(s.make, ignore_errors=True)
        n = dds_in(s.final)
        say('done: %d textures in the pack, %.1f GB' % (len(n), sum(os.path.getsize(os.path.join(s.final, f)) for f in n) / 2**30))
        tell('ready %d' % len(n))

    def card(s):
        """one small picture through the upscaler: no Vulkan, no card, an old driver show here and not after the reading"""
        code, out = s.run(s.tool, 'try', s.esrgan, s.work)
        if code == 1 and room(s.ev) < ROOM_BLOCK:
            raise no_room(s.ev, ROOM_ALL)
        if code:
            say('the upscaler does not run here (%d): %s' % (code, out[-600:].strip()))
            raise Stop(3, 'EVIL HD CANNOT BE MADE HERE', 'The program that enlarges the textures stopped in the driver of your graphics card, and the second way, with Direct3D, did not work either. Another driver may help. The game plays without Evil HD.')
        say(out.strip()[-600:] or 'the upscaler runs')

    def scan(s):
        if os.path.isfile(s.all) and os.path.isfile(s.uses):
            want = lines_of(s.all)
            gone = want - {f[:-4] for f in dds_in(s.src) | dds_in(s.pack)} - lines_of(os.path.join(s.pack, 'skip.txt')) - lines_of(s.badfile)
            if not gone:
                return
            say('%d originals are gone: reading the game files again' % len(gone))
            for f in (s.all, s.keys):
                if os.path.exists(f):
                    os.remove(f)
        say('finding the textures in the game files ...')
        cmd = [sys.executable, '-I', '-X', 'utf8', os.path.join(HERE, 'evilhd_from_files.py'), s.src, '--pack', s.pack, '--keep', s.keys, '--uses', s.uses, '--most', '2' if 0 < s.a.card < 7000 else '4',
               '--usrdir', os.path.join(s.a.home, 'game', 'disc', 'PS3_GAME', 'USRDIR'), '--patch', os.path.join(s.a.home, 'game', 'disc', 'game', 'BCUS98106', 'USRDIR')]
        if talk:                                           # beside other work, and on PCs with little memory: four at a time take 1.3 GB; half of what is free stays free
            cmd += ['--jobs', str(max(1, min(4, (os.cpu_count() or 2) // 3, free_memory() // (700 << 20))))]
        p = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace', creationflags=NOWIN)
        tail = []
        for l in p.stdout:
            tail = tail[-30:] + [l]
            w = l.split()
            if len(w) > 1 and w[1] == 'archives' and '/' in w[0]:
                tell('scan ' + w[0].replace('/', ' '))
            elif 'different textures' in l or 'unreadable' in l:
                say(l.strip())
        if p.wait():
            say(''.join(tail)[-2000:])
            if room(s.ev) < ROOM_BLOCK:
                raise no_room(s.ev, ROOM_ALL)
            raise Stop(1, 'EVIL HD STOPPED', 'The textures could not be read from the game files. Restart the PC and open Calypso again: it goes on from there.')
        import json
        found = set()
        with open(s.keys, encoding='utf-8') as f:
            for l in f:
                found.update(json.loads(l)['k'])
        alias = os.path.join(s.make, 'alias.txt')
        found -= {l.split()[0] for l in lines_of(alias)}
        shutil.copy(alias, os.path.join(s.pack, 'alias.txt'))
        write(s.all, '\n'.join(sorted(found)) + '\n')

    def bake(s):
        fromfiles, waiting = lines_of(s.all), {f: s.src for f in dds_in(s.src)}
        waiting.update({f: s.new for f in dds_in(s.new) if f not in waiting})      # what a game showed meanwhile (car paint)
        bad = lines_of(s.badfile)
        have = {f[:-4] for f in dds_in(s.pack)} | lines_of(os.path.join(s.pack, 'skip.txt')) | bad
        uses = {l.split()[1]: l[:2] for l in lines_of(s.uses)}                    # (evilhd_from_files.py, write_uses)

        def use(f):
            return uses.get(f.replace('.dds', ''), 'C4' if pixels(f) >= 512 * 512 else 'U2')      # not in the files: car paint (evilhd.cpp says the same)

        def work(f):                                      # pixels for the upscaler: a normal map is two pictures
            return pixels(f) * (2 if use(f)[0] == 'N' else 1)

        def bytes_of(f):                                  # in the pack: a byte for each new texel, and a third more for the smaller levels
            return pixels(f) * int(use(f)[1]) ** 2 * 4 // 3
        total = sum(work(k) for k in fromfiles | {f[:-4] for f in waiting})
        done = sum(work(k) for k in have if k in fromfiles or k + '.dds' in waiting)
        for f in [f for f in waiting if f[:-4] in have]:                           # made, but its original was not cleared yet
            os.remove(os.path.join(waiting.pop(f), f))
        todo, tries, lost = sorted(waiting, key=lambda f: (use(f)[0] == 'N', f)), {}, set()        # the colours first: a normal map's fine relief comes out of them
        todo_b = sum(bytes_of(f) for f in todo)
        if todo:
            say('making %d textures on the graphics card ...' % len(todo))
        first, ratefile = True, os.path.join(s.make, 'rate.txt')                    # (what this graphics card made in a second the last time)
        rate = float(''.join(lines_of(ratefile)) or 0)
        t0, px0, n0, last = time.monotonic(), 0, 0, 0
        while todo:
            if first and room(s.ev) < todo_b + ROOM_BLOCK:
                raise no_room(s.ev, todo_b + ROOM_BLOCK)
            if room(s.ev) < ROOM_BLOCK:
                raise no_room(s.ev, todo_b + ROOM_BLOCK)
            if n0 >= 50 and px0:
                rate = px0 / (time.monotonic() - t0)
                write(ratefile, '%.0f\n' % max(rate, 1))
            left = int((total - done) / rate) if rate else -1
            tell('make %d %d' % (min(999, 1000 * done // max(1, total)), left))
            if n0 >= 50 and left > SLOW and talk and not s.a.yes:
                tell('slow %d' % left)
                raise SystemExit(5)
            first, part, px = False, [], 0
            while todo and len(part) < BLOCK and (not part or px + work(todo[0]) <= BLOCK_PX):
                px += work(todo[0])
                part.append(todo.pop(0))
            for f in [f for f in part if not whole_original(os.path.join(waiting[f], f))]:      # the power went out while they were written: read once more, never "left as it is"
                os.remove(os.path.join(waiting[f], f))
                part.remove(f)
                lost.add(f)
                todo_b -= bytes_of(f)
            if not part:
                continue
            for f in part:
                os.replace(os.path.join(waiting[f], f), os.path.join(s.block, f))
            cmd = [s.tool, 'bake', s.block, s.pack, '--esrgan', s.esrgan, '--work', s.work, '--clean', '1', '--tile', str(s.tile), '--uses', s.uses, '--originals', s.src] + (['--quiet', '1'] if talk else [])
            code, out = s.run(*cmd)
            rest = os.listdir(s.block)                       # not made: once more, later
            for f in rest:
                os.replace(os.path.join(s.block, f), os.path.join(s.src, f))
                waiting[f] = s.src
            if code not in (0, 1) or (rest and len(rest) == len(part)):
                say('a block failed (%d): %s' % (code, out[-600:].strip()))
            if rest and room(s.ev) < ROOM_BLOCK // 3:
                raise no_room(s.ev, todo_b + ROOM_BLOCK)
            if code not in (0, 1):                           # the upscaler ended early: the card's memory, or its driver was reset
                if s.tile == 64:
                    raise Stop(3, 'THE GRAPHICS CARD STOPPED', 'It could not go on with Evil HD: too little free memory, or its driver was reset. Close other programs and open Calypso again: it goes on from there.')
                s.tile //= 2
                todo = part + todo
                continue
            for f in rest:
                tries[f] = tries.get(f, 0) + 1
                if tries[f] < 2:
                    todo.append(f)
                else:                                        # twice: it stays as it is on the disc
                    say('left as it is: ' + f)
                    bad.add(f[:-4])
                    write(s.badfile, '\n'.join(sorted(bad)) + '\n')
                    os.remove(os.path.join(s.src, f))
                    done += work(f)
                    todo_b -= bytes_of(f)
            if len(bad) > 20 + len(fromfiles) // 50:
                os.remove(s.badfile)                     # (the next start tries all of them again)
                raise Stop(1, 'EVIL HD STOPPED', 'Too many textures could not be made. Restart the PC and open Calypso again.')
            ok = [f for f in part if f not in rest]
            px, todo_b = sum(work(f) for f in ok), todo_b - sum(bytes_of(f) for f in ok)
            done, px0, n0 = done + px, px0 + px, n0 + len(ok)
            if time.monotonic() - last > 60:
                last = time.monotonic()
                say('  %d %%, %d textures waiting' % (100 * done // max(1, total), len(todo)))
        if any(f[:-4] in fromfiles for f in lost):
            say('%d originals were damaged: reading the game files again' % len(lost))
            for f in (s.all, s.keys):
                if os.path.exists(f):
                    os.remove(f)
            return True
        return False


def main():
    global talk
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--no-download', action='store_true', help='use tools\\realesrgan as it is; fetch nothing')
    ap.add_argument('--home', default=ROOT)
    ap.add_argument('--tool')
    ap.add_argument('--esrgan')
    ap.add_argument('--talk', action='store_true')
    ap.add_argument('--yes', action='store_true', help='also when it takes hours')
    ap.add_argument('--card', type=int, default=0, help='MB of the graphics card: with less than 8 GB nothing gets four times as wide (the pack: 1.1 GB on the card for the biggest level, else 0.6)')
    a = ap.parse_args()
    a.home = os.path.abspath(a.home)
    talk = a.talk
    job = quietly() if talk else None
    try:
        Maker(a).go()
        return 0
    except Stop as e:
        tell('stop %d %s|%s' % (e.code, e.head, e.text))
        say('%s. %s' % (e.head, e.text))
        return e.code
    except OSError as e:
        say('%s: %s' % (type(e).__name__, e))
        if e.errno == 28:
            e = no_room(a.home, ROOM_BLOCK)
        else:
            e = Stop(1, 'EVIL HD STOPPED', 'A file could not be written or read. A virus scanner may be in the way. Open Calypso again: it goes on from there.')
        tell('stop %d %s|%s' % (e.code, e.head, e.text))
        return e.code
    finally:
        del job


if __name__ == '__main__':
    sys.exit(main())
