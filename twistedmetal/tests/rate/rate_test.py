# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The frame rate without the game: python -I tests/rate/rate_test.py [--cost] [--part NAME] [--only WORD] [--jobs N]   (half a minute; needs a lift, post_lift.py may have run or not;
   --part store: only this function of rate_test.cpp; --only: no other mistakes than those that name WORD (a pattern), one after the other)

1. rate_test.cpp: every rule at 45 to 300 and at changing pictures a second against the same thing at 30, shots in a minute, the
   game's own clock, smoothing and task list with the rules in them; at 30 to the bit as without; C++ and Rust the same bits.
2. The same again with one mistake each: it has to be noticed.
3. rate_places.py stops at a list or at code that does not fit.
"""
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TITLE = os.path.normpath(f'{HERE}/../..')
sys.path.insert(0, f'{TITLE}/tools')
import post_lift  # noqa: E402
import rate_places  # noqa: E402

LIST = dict(post_lift.TITLES['BCUS98106_0106']['rate'])
BODIES = 0x4EF048, 0x63F9C0, 0x63F8F0, 0x63F940, 0x4EEAC8, 0x4EEB5C, 0x4EED30, 0x4EE954, 0x5C09C0, 0x5C0BF0, \
    0x3CB698, 0x3CB440, 0x3CB170, 0x3CAF10, 0x3CABFC, 0x3CAB78, 0x3CBA14, \
    0xFF4A8, 0x100CE8, 0x2E1128, 0xD07DC, 0xD5440     # (from 3CB698: the store of near textures; from FF4A8: what runs at an event)
OURS = 0x5C09C0, 0x5C0BF0               # tm_rate.cpp has the game's name, and the game's own function is called _lifted
BOTH = 0x4EF048, 0x63F9C0               # these are held against the original
PIECES = {'burst': (0x2FCE80, [(0x2FD2F4, 0x2FD420)]), 'burst_of_others': (0x2FCE80, [(0x2FD504, 0x2FD570), (0x2FD644, 0x2FD650)]),
          'coffin_step': (0xFE848, [(0xFEAF8, 0xFEB3C)]), 'contact': (0xD1610, [(0, 0xD16A4)]), 'mark': (0xAF470, [(0xB0160, 0xB0180), (0xB004C, 0xB0080), (0xB00D4, 0xB00DC)]),
          'mark_in_story': (0xAF470, [(0xB0054, 0xB0080), (0xB00D4, 0xB00DC)]), 'pit': (0x10A270, [(0x10ADF8, 0x10AEB8)]), 'beam': (0x10A270, [(0x10ACD8, 0x10ACF8)]),
          'rocket': (0x2D8AE8, [(0x2D8F14, 0x2D9050)]), 'rotor': (0x11C1C0, [(0x11C2E4, 0)])}      # from label to label (0: from the start, to the end); what leaves them returns
bad = 0


def say(ok, what):
    global bad
    bad += not ok
    print('ok  ' if ok else 'BAD ', what)


def lifted():
    """{address: (body, line end)} and what stands before the first body in a lifted file; the head of ppu_recomp.h."""
    out, prelude = {}, None
    for name in sorted(os.listdir(f'{TITLE}/src/recomp')):
        if not re.fullmatch(r'ppu_recomp_\d+\.cpp', name):
            continue
        with open(f'{TITLE}/src/recomp/{name}', encoding='latin-1', newline='') as f:
            s = f.read()
        prelude = prelude or s[:s.index('\nvoid func_') + 1].replace('#include "ppu_recomp.h"', '')
        eol = '\r\n' if '\r\n' in s else '\n'
        for a in {*BODIES, *(a for a, _ in PIECES.values())}:
            for name in (f'\nvoid func_{a:08X}(ppu_context* ctx) {{', f'\nvoid func_{a:08X}_lifted(ppu_context* ctx) {{'):
                i = s.find(name) + len(name)
                if i >= len(name):
                    head = f'void func_{a:08X}{"_lifted" * (a in OURS)}(ppu_context* ctx) {{'
                    out[a] = head + s[i:s.index(f'{eol}}}', i)], eol
    with open(f'{TITLE}/src/recomp/ppu_recomp.h', encoding='latin-1') as f:
        h = f.read()
    return out, prelude, h[:h.index('\nvoid func_') + 1]


def put(text, edits):
    for i, n, new in sorted(edits, reverse=True):
        text = text[:i] + new + text[i + n:]
    return text


def parts(places):
    """What rate_test.cpp includes: ppu_recomp.h cut short, and lifted.inc."""
    bodies, prelude, head = lifted(); none = rate_places.Places(**LIST); none.at = {}
    inc = [prelude, *(f'void func_{a:08X}(ppu_context* ctx);' for a in BODIES),
           'static void func_00962F4C(ppu_context* ctx) { memcpy(vm_base + (uint32_t)ctx->gpr[3], vm_base + (uint32_t)ctx->gpr[4], ctx->gpr[5]); }',
           *(f'static void func_{a:08X}(ppu_context*) {{}}' for a in (0x5BDF90, 0x5BED70, 0x5BFAF8, 0x684CBC, 0x684F14, 0x684BC4, 0x6873CC, 0x684D18, 0x4ED728, 0x7905EC, 0x785818, 0x36E0E0, 0x36D520, 0x9953B8, 0x5CA024, 0x5CA050, 0x5CA288, 0x5CA384, 0x5CB12C, 0x5CB0E0, 0x5C8F28, 0xFECF8, 0x115A60, 0x115A74, 0x1E12B0, 0x1F9610, 0x100A70, 0x2E0A30, 0xD4E80, 0x5C8730, 0xA218A0)),
           'static void func_00768738(ppu_context* ctx) { ctx->fpr[1] = (float)pow(ctx->fpr[1], ctx->fpr[2]); }      // the game\'s powf']
    for a, (text, eol) in bodies.items():
        old = put(text, none.body(a, text, eol)[0]); new = put(old, places.body(a, old, eol)[0])
        for name, ranges in ((n, r) for n, (f, r) in PIECES.items() if f == a):
            cut = f'return;{eol}'.join((new + eol)[new.index(f'loc_{x:08X}:') if x else new.index('PPU_MM_SNAP') + 11:new.index(f'loc_{y:08X}:') if y else None] for x, y in ranges)
            inc.append(f'static int fired[2]; static void func_002FBCD0(ppu_context* ctx) {{ fired[(uint32_t)ctx->gpr[4] != 0x27]++; }}' if name == 'burst' else '')
            inc.append(f'static void {name}(ppu_context* ctx) {{\nPPU_MM_SNAP\n' + re.sub(r'goto (\w+);', lambda m: m[0] if f'{m[1]}:' in cut else 'return;', cut) + '\n}')
        if a not in BODIES:
            continue
        inc.append(new + eol + '}')
        if a in BOTH:
            inc.append(old.replace(f'func_{a:08X}', f'old_{a:08X}', 1) + eol + '}')
    return head + '\n#include "../tm_rate.h"\n', '\n'.join(inc).replace('\r', '') + '\n', bodies


# (file, what stands there, what stands there now, what that is, how often it stands there if not once)
MISTAKES = [
    ('tm_rate.h', 'x : (double)(float)(x * k)', 'x : x', 'steps stay per picture'),
    ('tm_rate.h', '(double)(float)(x / k)', '(double)(float)(x * k)', 'a step of one picture gets smaller, not larger'),
    ('tm_rate.h', '(double)(float)pow(x, k)', '(double)(float)(1 - (1 - x) * k)', 'what is kept goes in a straight line'),
    ('tm_rate.h', '(1.0 - pow(1.0 - x, k))', '(x * k)', 'a share goes in a straight line'),
    ('tm_rate.h', '!(x > 0.0 && x < 1.0)', '!(x > 0.0 && x < 0.5)', 'large shares stay per picture'),
    ('tm_rate.h', 'n <= 1 || n > 100000 ? n :', 'n > 100000 ? n :', 'the next picture is no longer the next'),
    ('tm_rate.h', '((double)n / k + 0.5)', '(n + 0.5)', 'pictures to wait stay pictures'),
    ('tm_rate.h', '(uint64_t)((double)n * k)', 'n', '4 MB of textures are moved in every picture'),
    ('tm_rate.h', '(uint32_t)n - TM_RATE_GET(uint32_t, behind)', '(uint32_t)n', 'the number of the picture stays'),
    ('tm_rate.h', 'return tm_rate_tick() ? r : r - n;', 'return r;', 'additions stay per picture'),
    ('tm_rate.h', 'return tm_rate_tick() ? a : b; }\nstatic inline double', 'return a; }\nstatic inline double', 'a choice stays per picture (register)'),
    ('tm_rate.h', 'tm_rate_tick_f(double a, double b) { return tm_rate_tick() ? a : b; }', 'tm_rate_tick_f(double a, double b) { return a; }', 'a choice stays per picture (number)'),
    ('tm_rate.h', 'tm_rate_pick(double a, double b) { return tm_rate_on() ? b : a; }', 'tm_rate_pick(double a, double b) { return a; }', 'short pictures get the ticks of long ones'),
    ('tm_rate.h', 'return TM_RATE_GET(uint32_t, uneven) ? b : a;', 'return tm_rate_on() ? b : a;', 'the first long picture behind short ones is smoothed with them'),
    ('tm_rate.h', 'sum + step * (k - 1.0)', 'sum', 'a fall goes by a whole step in every picture'),
    ('tm_rate.h', '(double)(float)(x * q)', 'x', 'the angle of the last picture is taken as it was'),
    ('tm_rate.h', 't > k ? t : k', 't > 1.0 ? t : 1.0', 'a whole tick in every picture'),
    ('tm_rate.h', 't > k ? t : k', 't', 'slow motion slower than at 30'),
    ('tm_rate.h', 'return s > 0.0 ? s : seconds;', 'return seconds;', 'the time since the last picture, not since the last run'),
    ('tm_rate.h', 'TM_RATE_GET(double, half)', '0.5', 'half of the way in every picture'),
    ('tm_rate.h', '(float)(1.0 - x)); }', '(float)x); }', 'the other share is the same share'),
    ('tm_rate.h', 'i < 4; i++) tm_rate_set_lane(d, i, (float)tm_rate_mix', 'i < 1; i++) tm_rate_set_lane(d, i, (float)tm_rate_mix', 'one part of a vector'),
    ('tm_rate.cpp', 'WHOLE = 0.97', 'WHOLE = 1.0001', 'a limit of 30 is not the original'),
    ('tm_rate.cpp', '!(limit >= 10 && limit <= 30.5)', 'true', 'a limit of 30 does not switch the rules off'),
    ('tm_rate.cpp', 'seconds = std::min(seconds, LONGEST);', '', 'a long picture moves everything on at once'),
    ('tm_rate.cpp', 'passed = raw - tm_rate_now.behind;', 'passed = raw;', 'the number of the picture jumps when the rules go off'),
    ('tm_rate.cpp', 'passed += k;', 'passed += 1;', 'every picture begins a new 1/30 s'),
    ('tm_rate.cpp', 'put(tm_rate_now.since, sum);', 'put(tm_rate_now.since, seconds);', 'the time since the last run is that of one picture'),
    ('tm_rate.cpp', 'k / before', 'before / k', 'the last picture the wrong way round'),
    ('tm_rate.cpp', 'r += floor(ms / k) * k;', 'r += ms;', "the clock of milliseconds runs faster than the console's"),
    ('tm_rate.cpp', 'r -= n; return', 'r = 0; return', 'the rest of a millisecond is lost in every picture'),
    ('tm_rate.cpp', 'static double rest[2]; double& r = rest[which & 1];', 'static double rest[2]; double& r = rest[0];', 'the two clocks share their rest'),
    ('tm_rate.cpp', 'ceil(seconds * 29.97 / scale - 0.001) * picture', 'seconds', 'guns shoot faster than at 30'),
    ('tm_rate.cpp', '? n + left : n;', '? n : n;', 'what a shot came too late is lost'),
    ('tm_rate.cpp', 'left > -tm_rate_now.k * picture - 1e-6', 'true', 'a time that ran out long ago is taken off'),
    ('tm_rate.cpp', 'if (!(scale > 0.01)) scale = 1;', 'scale = 1;', 'shots in slow motion'),
    ('tm_rate.cpp', 'as_float(old) - now)) : at', '1)) : at', 'moments: what a shot came too late is lost'),
    ('tm_rate.cpp', 'time > 0.002 && time < 60', 'true', 'a moment that is now moves'),
    ('tm_rate.cpp', 'return wait <= 2 ||', 'return wait <= 1000 ||', 'tasks wait for pictures'),
    ('tm_rate.cpp', '(due & 0x7FFFFFFFu) / 16.0 ?', '0 ?', 'tasks do not wait'),
    ('tm_rate.cpp', 'cellGcm_flips_queued() + 1', 'cellGcm_flips_queued() - 1', 'files are read too early'),
    ('tm_rate.cpp', 'files_waited++ < 60', 'true', 'a queue that stands still is waited for for good'),
    ('tm_rate.cpp', '(files_always || rules())', 'rules()', 'files are read too early at 30'),
    ('tm_rate.cpp', 'if (!(up > 20))', 'if (true)', 'a jump is held by every picture near the ground'),
    ('tm_rate.cpp', 'l->left -= part;', '', 'the same: what is left of it does not get less'),
    ('tm_rate.cpp', 'tm_rate_lane(normal, 2) < 0 ? -speed : speed', 'speed', "the ground's normal the other way round"),
    ('tm_rate.cpp', 't->until = begin + 1; return share;', 't->until = begin; return share;', 'the fast share of the steering lasts one picture'),
    ('tm_rate.cpp', 'std::min((t->until - begin) / k, 1.0);', 't->until > begin ? 1.0 : 0.0;', 'the same, up to the end of a picture'),
    ('tm_rate.cpp', 'if (passed < h->next - 1e-6) return 0;', '', 'a thrown car slams in every step of the physics'),
    ('tm_rate.cpp', 'if (passed == h->last) return speed;', '', 'of the touches of one picture only the first is heard'),
    ('tm_rate.cpp', '(passed < h->next + 1 ? h->next : passed) + 1', 'passed + 1', 'a thrown car slams too seldom: what a slam came too late is lost'),
    ('tm_rate.cpp', '[who](const Heard& x) { return x.who == who; }', '[who](const Heard&) { return true; }', 'two thrown cars take the slams from each other'),
    ('tm_rate.cpp', '    drive(body, pictures, v, middle);', '', 'one long picture sends the roller coaster off at 2,000 feet a second'),
    ('tm_rate.cpp', 'sum = sum * fade + went[j] * much;', 'sum = 0;', 'a part of the level stays behind its place'),
    ('tm_rate.cpp', 'sqrt(size) > most ? most / sqrt(size) : 1', '1', 'a jump of a part of the level counts as speed'),
    ('tm_rate.cpp', 'share = k * (1 + 2 * k) / 3', 'share = k * (1 + 2 * k) / 4', 'a part of the level at 30 is not the original'),
    ('tm_rate.cpp', 'b->gone = passed - b->up;', 'b->gone = 0;', 'a second tap long after the first is turbo'),
    ('tm_rate.cpp', 'b->held = passed - b->down;', 'b->held = 0;', 'letting go for a moment is turbo'),
    ('tm_rate.cpp', 'if (!rules() || !b || i > 24', 'if (true', 'no thumb is fast enough for turbo'),
    ('tm_rate.cpp', 'if (!rules() || !b || i > 24', 'if (!tm_rate_on() || !b || i > 24', 'the same while a changing rate comes by 30'),
    ('lifted.inc', '        ctx->fpr[4] = tm_rate_pick(ctx->fpr[4], 0.0);', '', 'place 4EF12C is missing'),
    ('lifted.inc', '        ctx->fpr[3] = tm_rate_sum(ctx->fpr[6], ctx->fpr[2]);', '', 'place 4EF15C is missing'),
    ('lifted.inc', '        if (!tm_rate_tick()) goto loc_002FD40C;', '', 'place 2FD308 is missing'),
    ('lifted.inc', '        if (!tm_rate_tick()) goto rate_002FD384;', '', 'place 2FD384 is missing'),
    ('lifted.inc', '        if (!tm_rate_tick()) return;', '', 'place 2FD508 is missing'),
    ('lifted.inc', '        ctx->fpr[27] = tm_rate_span(ctx->fpr[27]);', '', 'place 63FA24 is missing'),
    ('lifted.inc', '        if (tm_rate_on()) goto loc_0063FA34;', '', 'place 63FA2C is missing'),
    ('lifted.inc', '        ctx->gpr[3] = tm_rate_later(ctx->gpr[3], ctx->gpr[29]);', '', 'place 4EEE1C is missing'),
    ('lifted.inc', '        ctx->gpr[26] = tm_rate_least(ctx->gpr[26], 1);', '', 'near textures: place 3CB2E4 is missing, those that are drawn lose their room'),
    ('lifted.inc', '        ctx->gpr[7] = tm_rate_files_wait(ctx->gpr[7]);', '', 'near textures: place 3CB98C is missing, files are read over what the chip still copies'),
    ('lifted.inc', '        ctx->fpr[1] = tm_rate_over(ctx->fpr[1]);', '', "the coffin's way: place FEB34 is missing"),
    ('lifted.inc', 'vm_read32(ctx->gpr[31] + 0x78); float ftmp; memcpy(&ftmp, &tmp, 4); ctx->fpr[1] = ftmp; }', 'vm_read32(ctx->gpr[31] + 0x78); float ftmp; memcpy(&ftmp, &tmp, 4); ctx->fpr[1] = tm_rate_part(ftmp); }', "the coffin's way: FF580 and FF7D4 take a part of each step again", 2),
    ('lifted.inc', '        ctx->gpr[3] = tm_rate_undo(ctx->gpr[3], 1);', '', "the coffin's way: place 100DB8 is missing"),
    ('lifted.inc', '        tm_rate_path(ctx->gpr[29], ctx->gpr[31]);', '', "the coffin's way: place 100E34 is missing"),
    ('lifted.inc', '        ctx->fpr[2] = tm_rate_part(ctx->fpr[2]);', '', "the coffin's look: place 2E12D0 is missing"),
    ('tm_rate.cpp', 'part(now - tm_rate_now.k, 0x30', 'part(now, 0x30', 'the coffin does not know where it was'),
    ('tm_rate.cpp', 'turns &= size > .95;', '', 'the coffin is squeezed while it turns over'),
    ('lifted.inc', '        ctx->gpr[5] = tm_rate_undo(ctx->gpr[5], 1);', '', 'a jammed semi: place D0818 is missing'),
    ('lifted.inc', '        vm_write32(ctx->gpr[3] + 0x1B6C, ctx->gpr[5]);', '        if (tm_rate_tick()) vm_write32(ctx->gpr[3] + 0x1B6C, ctx->gpr[5]);', 'a jammed semi: D1688 waits for its 1/30 s again'),
    ('lifted.inc', '        ctx->fpr[1] = tm_rate_halfway(ctx->fpr[1], ctx->fpr[1]);', '', "a leader's mark: place B00D4 is missing", 2),
    ('tm_rate.h', '(uint32_t)is == (uint32_t)that ? a : b', 'b', "a leader's mark in the story"),
    ('lifted.inc', 'ctx->lr = 0x0010AE2C; func_001BADD8(ctx);', 'if (tm_rate_tick()) func_001BADD8(ctx);', 'the pit: 10AE28 waits for its 1/30 s again'),
    ('lifted.inc', '        if (!tm_rate_tick()) goto rate_0010ACF0;', '', 'a beam: place 10ACF0 is missing'),
    ('lifted.inc', '        ctx->fpr[3] = tm_rate_part(ctx->fpr[3]);\n        ctx->fpr[2] = ppu_fp_single(ppu_fadd(', '        ctx->fpr[2] = ppu_fp_single(ppu_fadd(', 'a camera of the script turns by its speed per picture: place D55A4 is missing'),
    ('lifted.inc', '        ctx->fpr[3] = tm_rate_part(ctx->fpr[3]);\n        ctx->fpr[2] = ppu_fp_single(ppu_fsub(', '        ctx->fpr[2] = ppu_fp_single(ppu_fsub(', 'the same the other way: place D5594 is missing'),
    ('lifted.inc', '        ctx->fpr[1] = tm_rate_tick_f(ctx->fpr[1], 0.0);', '', 'a ridden rat rocket: place 2D8F64 is missing'),
    ('tm_rate.h', 'tm_rate_on() && (uint32_t)n < (uint32_t)least ? least : n', 'n', 'near textures: one drawn in the last picture has no age'),
    ('tm_rate.cpp', '    return list;', '    return count;', 'near textures: their number falls below nothing'),
]


# What stands behind something else and holds as well when that is missing: this must NOT be noticed. (file, what stands there, nothing, what that is)
NETS = [
    ('lifted.inc', '        ctx->gpr[26] = tm_rate_least(ctx->gpr[26], 1);', '', 'near textures: near_store() alone, without place 3CB2E4'),
]


def programs(places, work):
    head, inc, bodies = parts(places)
    env = dict(x.split('=', 1) for x in subprocess.run(f'"{TITLE}/../tools/env.bat" && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in x)
    def compiler(name, *args, **more):
        return subprocess.run([shutil.which(name, path=env.get('PATH') or env['Path']), *args], env=env, capture_output=True, text=True, **more)

    with open(LIST['elf'], 'rb') as f:
        elf = f.read()
    image = bytearray(0x1A00000)                            # the program as it lies in memory
    for i in range(int.from_bytes(elf[0x36:0x38], 'big') and int.from_bytes(elf[0x38:0x3A], 'big')):
        h = elf[int.from_bytes(elf[0x20:0x28], 'big') + i * 0x38:][:0x38]; off, va, _, size = (int.from_bytes(h[k:k + 8], 'big') for k in (8, 16, 24, 32))
        if h[3] == 1 and va + size <= len(image):
            image[va:va + size] = elf[off:off + size]
    with open(f'{work}/image.bin', 'wb') as f:
        f.write(image)
    r = compiler('rustc', '--edition', '2021', '--crate-type', 'staticlib', '-O', '-Ctarget-cpu=x86-64-v3', '-Cpanic=abort', f'{HERE}/twins.rs', '-o', f'{work}/twins.lib')
    say(not r.returncode, 'the Rust rules compile' + r.stderr[-1500:] * bool(r.returncode)); twins = not r.returncode

    def program(n, mistake, *args, net=False):
        d = f'{work}/{n}'; os.makedirs(f'{d}/recomp'); there = {'recomp/ppu_recomp.h': head, 'lifted.inc': inc}
        for name in ('tm_rate.h', 'tm_rate.cpp'):
            with open(f'{TITLE}/src/{name}', encoding='utf-8') as f:
                there[name] = f.read()
        if mistake:
            if there[mistake[0]].count(mistake[1]) != (mistake[4] if len(mistake) > 4 else 1):
                return None, f'{mistake[1]!r} stands {there[mistake[0]].count(mistake[1])} times in {mistake[0]}'
            there[mistake[0]] = there[mistake[0]].replace(mistake[1], mistake[2])
        for name, text in there.items():
            with open(f'{d}/{name}', 'w', encoding='latin-1' if name in ('lifted.inc', 'recomp/ppu_recomp.h') else 'utf-8') as f:
                f.write(text)
        # (a mistake must be seen by what it does to the game, not because the Rust rules do not have it)
        twin, libs = (['/DTWINS'], [f'{work}/twins.lib', 'ntdll.lib', 'userenv.lib', 'ws2_32.lib', 'dbghelp.lib']) if twins and not mistake else ([], [])
        r = compiler('clang-cl', '/nologo', '/O1' if mistake else '/O2', '/EHsc', '/std:c++20', '/MD', '-mavx2', '-mfma', '/clang:-ffp-contract=off', '/D_CRT_SECURE_NO_WARNINGS', '/DNOMINMAX', '-Wno-everything', f'/I{d}', f'/I{d}/recomp',
                     f'/I{TITLE}/src', f'/I{TITLE}/../ps3recomp/runtime/ppu', f'{HERE}/rate_test.cpp', f'/Fo{d}/t.obj', f'/Fe{d}/t.exe', *twin, '/link', *libs, cwd=d)
        if r.returncode:
            return None, (r.stdout + r.stderr)[:3000]
        r = subprocess.run([f'{d}/t.exe', f'{work}/image.bin', *(args or part)], capture_output=True, text=True, timeout=300, env={**os.environ, 'TM_NEAR_TEX_AGE': str(int(net or not mistake))})
        return r.returncode, r.stdout

    part = [sys.argv[sys.argv.index('--part') + 1]] if '--part' in sys.argv else []
    code, out = program('good', None, *(['cost'] if '--cost' in sys.argv else []))
    print(out.rstrip()); say(code == 0, 'rules, clock, smoothing, tasks, shots')
    if code == 0:
        only = sys.argv[sys.argv.index('--only') + 1] if '--only' in sys.argv else ''; mistakes, nets = ([m for m in x if re.search(only, ' '.join(m[:4]))] for x in (MISTAKES, NETS))
        with concurrent.futures.ThreadPoolExecutor(int(sys.argv[sys.argv.index('--jobs') + 1]) if '--jobs' in sys.argv else 1 if only else 4) as pool:
            for m, (code, out) in zip(mistakes, pool.map(lambda i: program(i, mistakes[i]), range(len(mistakes)))):
                say(code not in (0, None), f'noticed: {m[3]}' + (f'   ({out})' if code is None else ''))
        code, out = program('rules', ('tm_rate.h', '#pragma once', '#pragma once', ''), *part); say(code == 0, 'the same without near_store()' + f'\n{out}' * (code != 0))
        for i, m in enumerate(nets):
            code, out = program(f'net{i}', m, net=True); say(code == 0, f'holds: {m[3]}' + f'\n{out}' * (code != 0))
    return bodies


def tool(bodies, work):
    """The list and the code it goes into: what does not fit has to stop post_lift.py."""
    def of(*lines):
        with open(f'{work}/list.txt', 'w') as f:
            f.write('\n'.join(lines))
        return rate_places.Places(**{**LIST, 'path': f'{work}/list.txt'})
    for what, lines in {
            'another old word': ['66BF1C C3A4B7CD ~f29'], 'one place twice': ['66BF1C C3A4B7CC ~f29', '66BF1C C3A4B7CC ~f29'], 'another register': ['66BF1C C3A4B7CC ~f28'],
            'a number, not a register': ['2D5E28 C0440000 *r2'], 'step on another call': ['10D970 484B4C5D step'], 'tick on a load': ['2D5E28 C0440000 tick'], 'moment on a load': ['2D5E28 C0440000 moment'],
            'taken on a call': ['10D970 484B4C5D taken'], 'wait on a call': ['10D970 484B4C5D wait'], 'wait on a branch without a condition': ['2FD410 4BFFFF30 wait'],
            'tick on a sum of two others': ['2F76B4 EC23082A tick'], 'tick behind the instruction': ['2D5E28 C0440000 after f2 = part(f2) & tick'], 'outside the program': ['F2000000 00000000 *f1'], 'no such rule': ['2D5E28 C0440000 +f2'], 'half a line': ['2D5E28 *f2']}.items():
        no = of(*lines).bad; say(len(no) == 1, f'the list is refused: {what}   ({", ".join(no)})')
    good = of('66BF1C C3A4B7CC ~f29', '10D970 484B4C5D tick', '2D5E28 C0440000 *f2 ; text', '137418 7CC63814 tick', '2FD308 41810104 wait', '30AB7C 4BFFDCED before r3 = tick_r(r3, 0) & tick'); say(not good.bad, f'and a good one is not {good.bad}')
    text, eol = bodies[0x63F9C0]; lines = text.split(eol); places = rate_places.Places(**LIST)
    k = next(i for i, s in enumerate(lines) if 'ppu_fmul(ctx->fpr[5], ctx->fpr[6])' in s)
    for what, new in {'a line is missing': lines[:k] + lines[k + 1:], 'a line stands twice': lines[:k + 1] + lines[k:], 'another register in a line': [s.replace('fpr[6]', 'fpr[7]') if i == k else s for i, s in enumerate(lines)],
                      'two lines the other way round': lines[:k] + [lines[k + 1], lines[k]] + lines[k + 2:], 'a line nobody knows': lines[:k] + ['        ctx->fpr[1] = tm_other(ctx->fpr[1]);'] + lines[k:]}.items():
        try:
            places.body(0x63F9C0, eol.join(new), eol); say(False, f'the code is refused: {what}')
        except rate_places.Odd:
            say(True, f'the code is refused: {what}')


if __name__ == '__main__':
    p = rate_places.Places(**LIST); say(not p.bad, f'{p.name}: {len(p.at)} places fit the program {p.bad[:5] or ""}')
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as w:
        tool(programs(p, w), w)
    print('all right' if not bad else f'{bad} BAD'); sys.exit(bad != 0)
