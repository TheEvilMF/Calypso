# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""reach.py <folder for the program> [folder with the older src]: whom do the specials of the added cars reach, without the game? The real text out of src/ on made-up cars with the boxes of the real ones: a small car, Mr. Slam, Darkside, Dark Tooth, Minion.
1. Thumper's Scorcher (thm_flies, thm_under, thm_lands themselves): he falls on every place of a car and beside it, turned eight ways, at 30 to 165 pictures a second, with another car beside.   2. The eight reaches that are measured to a car's middle.
With an older src: the same questions to it, too, and for every car that is not high or very long the answers must be the same to the bit."""
import os, re, shutil, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); T = H + '/../../'; TO = sys.argv[1]; OLD = sys.argv[2] if len(sys.argv) > 2 else None; NAMES = ['now'] + (['old'] if OLD else [])
env = dict(l.split('=', 1) for l in subprocess.run(f'"{T}/../tools/env.bat" >nul && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in l)
# the eight questions: file, what stands before the condition, what behind it, the text of the function it becomes
ASKS = [('special', r'on_wheels\(v\) && ', r'\) burn\(f, v, yj\)', 'pool', 'struct { V3 at; } q{ at }; return ', ''),
        ('special', r's\.ngot >= 8 \|\| ', r' \|\| std::fabs\(r\.z\) > 16', 'spin', 'const V3 r = place(v) - at; const float h = std::sqrt(r.x * r.x + r.y * r.y) + .01f; struct { float reach; } w{ 28 }; return !(', ')'),
        ('special', r's\.ngot >= 8 \|\| ', r' \|\| std::fabs\(r\.z\) > 16', 'cyclone', 'const V3 r = place(v) - at; const float h = std::sqrt(r.x * r.x + r.y * r.y) + .01f; struct { float reach; } w{ 15 }; return !(', ')'),
        ('special', r'if \(!enemy\(s\.veh, v\) \|\| (?=len\(place\(v\) - s\.devil)', r' \|\| s\.ngot >= 8', 'devil', 'struct { V3 devil; } s{ at }; return !(', ')'),
        ('dragula', r'if \(!his && \(', r' \|\| hangs\(v\)', 'skull', 'const V3 r = place(v) - at; const float l = len(r); return !(', ')'),
        ('slam', r'V3 r = place\(v\) - at; if \(', r' \|\| std::fabs\(r\.z\) > 9', 'slam', 'const float reach = 14; V3 r = place(v) - at; return !(', ')'),
        ('minion_special', r'k\.roof : MARK_HIGH; if \(', r' \|\| r\.z < -5', 'mark', 'const V3 r = place(v) - at; const float l = len(flat(r)); return !(', ')'),
        ('thumper', r'std::hypot\(q\.x, q\.y\); if \(', r' \|\| l - 4\.5f > w\.front', 'fire', 'struct { float reach; } r{ 22 }; const V3 q = place(v) - at; const float l = std::hypot(q.x, q.y); return !(', ')')]
def part(src):
    s = {n: open(src + '/tm_newcars_' + n + e, encoding='utf-8').read() for n, e in (('special', '.cpp'), ('slam', '.inc'), ('dragula', '.inc'), ('minion_special', '.inc'), ('thumper', '.inc'))}
    cut = lambda n, a, b: s[n][s[n].index(a):s[n].index(b, s[n].index(a))]
    o = '\n'.join(l for l in s['slam'].splitlines() if l.startswith(('struct Pose {', 'Pose pose_of(', 'Pose into('))) + '\n' + cut('slam', 'struct Hull {', 'bool too_heavy(') + '\n'.join(l for l in s['slam'].splitlines() if l.startswith('float lowest(')) + '\n'
    if 'float half_of(' not in o: o += re.search(r'float half_of\([^\n]*\n', s['minion_special']).group(0)
    t = s['thumper']; o += 'constexpr float MARK_WIDE = %s, SKULL_REACH = %s, POOL_SIZE = %s, DEVIL_REACH = %s;\n' % tuple(re.search(k + r' = ([\d.]+)', s[n]).group(1) for n, k in (('minion_special', 'MARK_WIDE'), ('special', 'SKULL_REACH'), ('special', 'POOL_SIZE'), ('special', 'DEVIL_REACH')))
    o += cut('thumper', 'constexpr float THM_TYRE', '/* The rings') + cut('thumper', 'struct ThmRing', 'struct ThmView') + cut('thumper', 'struct Thm {', 'struct ThmWave') + 'Thm& thm_of(const Special&) { return s_thm[0]; }\n' + cut('thumper', 'bool thm_good(', '\n') + '\n' + cut('thumper', 'float thm_left(', '\n') + '\n'
    o += (cut('thumper', '/* On the roof of a high car', 'void thm_leap(Game') if '/* On the roof of a high car' in t else cut('thumper', 'uint32_t thm_under(', 'void thm_leap(Game'))
    for n, a, b, name, before, behind in ASKS: m = re.findall('(?:' + a + ')([^;]*?)' + b, s[n]); assert len(m) == 1, (src, name, m); o += 'bool %s(uint32_t v, V3 at) { %s%s%s; }\n' % (name, before, m[0], behind)
    return o
for n, src in zip(NAMES, [T + 'src', OLD]): open(TO + '/reach_' + n + '.h', 'w', encoding='utf-8').write('namespace ' + n + ' {\n' + part(src) + '#include "reach_flight.h"\n}\n')
exe = TO + '/reach.exe'; r = subprocess.run([shutil.which('clang-cl', path=env.get('PATH') or env['Path']), '/nologo', '/EHsc', '/std:c++20', '/O2', '-Wno-everything', '/I' + TO, '/I' + H, '/I' + T + 'src', '/Fo' + TO + '/', '/Fe' + exe] + (['/DOLD'] if OLD else []) + [H + '/reach.cpp'], capture_output=True, text=True, env=env)
if r.returncode: print(r.stdout[-6000:], r.stderr[-2000:]); sys.exit(1)
r = subprocess.run([exe], capture_output=True, text=True); print(r.stdout); print('ALL RIGHT' if not r.returncode else 'WRONG'); sys.exit(r.returncode)
