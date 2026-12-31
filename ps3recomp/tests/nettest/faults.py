# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Would the rig notice? Plants a mistake into a copy of the client or of the server (never into the real files), builds the copy and runs the
scenario that has to find it. All of them: about 50 minutes.

  python faults.py [name ...]      those whose names begin so (none: all)          --list      --check: do all lines still fit the code?

noticed       that check failed, as it has to
MISSED        it passed: the rig is blind there
NOT PLANTED   the code has changed: correct the lines here
"""
import json, os, shutil, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..')); NET = os.path.abspath(os.path.join(HERE, '..', '..', 'libs', 'network')); SERVER = os.path.join(ROOT, 'server')
BUILD = os.path.join(HERE, 'build', 'faults'); OUT = os.path.join(ROOT, 'runs', 'nettest_faults')
P, V, S = 'np_path.c', 'np_vlan.c', 'players.rs'
AT_ONCE = [(P, 'if (trouble && !p->anew)', 'if (0)'), (V, 'np_net_shake(&s_np, now, 1); if (moved && !k)', 'if (0)')]
FOUND = (P, '(i = add_way(m, now, from->fam ? NP_LEARNED : NP_HOST, from)) >= 0', '(i = from->fam ? -1 : add_way(m, now, NP_HOST, from)) >= 0')

# name: scenario, how the check begins that has to fail, [(file, what is there, what is put there)]
FAULTS = {
    'seal_not_checked':        ('strangers', 'only probes', [(P, 'np_sip(p->m[k].k0, p->m[k].k1, b, len) == tag', '1')]),
    'answers_strangers':       ('strangers', 'only probes', [(P, 'if (k == NP_MEETS) { p->bad++; return 0; }', 'if (k == NP_MEETS) { p->bad++; out(n, from, b, 40); return 0; }')]),
    'repeats_get_through':     ('bad_line', 'nothing arrives twice', [(P, 'if (*w & bit) return 1;', 'if (0) return 1;')]),
    'only_known_addresses':    ('pairs', 'pairs that must meet', [FOUND]),
    'first_packets_lost':      ('pairs', 'pairs that must meet', [(P, 'if (now < b->t + WAIT_T) data(n, now, p, b->b, b->len);', 'if (0) {}')]),
    'tells_private_addresses': ('pairs', 'only probes', [(S, '(0, IpAddr::V4(a)) => home && (', '(0, IpAddr::V4(a)) => (home || true) && (')]),
    'late_door_kept_secret':   ('late_door', 'together within', [(V, 'InterlockedExchange(&s_self, 1); x.ctl = 1; if (s_door.fam', 'if (s_door.fam')]),
    'host_passes_nothing_on':  ('through_host', '2 and 3 play through', [(P, 'if (!o->w[o->best].a.fam) return 0;', 'return 0;')]),
    'slow_no':                 ('no_udp', '"no way" within', [(P, 'if (now >= p->since + S(4)) {', 'if (now >= p->since + S(8)) {')]),
    'gives_up_probing':        ('no_udp', 'UDP works again', [(V, 'else { s_quick[k] = 2; s_probe[k] = now + S(5); }', 'else s_probe[k] = NP_NEVER;')]),
    'forgotten_by_routers':    ('pause', 'two hosts alone', [(V, 's_heard[k] = now; s_probe[k] = now + S(5);', 's_heard[k] = now; s_probe[k] = now + S(3600);')]),
    'ipv6_misread':            ('ipv6', 'all 2 hear', [(V, 'const int six = *p == 2, l = six ? 16 : 4;', 'const int six = *p == 2, l = 4;')]),
    'too_many_pings':          ('sixteen', 'hardly more', [(P, 'const uint64_t every = worry ? MS(250) : in_use ? S(1) : S(10);', 'const uint64_t every = worry ? MS(250) : in_use ? MS(100) : S(10);')]),
    'bars_wrong':              ('delays', '80 ms', [(P, 'rtt <= 90000 ? 4', 'rtt <= 70000 ? 4')]),
    'nothing_goes_twice':      ('losses', 'loses', [(P, 'int again = n->dup_force < 0 ? p->dup && !n->trial : n->dup_force;', 'int again = 0;')]),
    'fills_a_full_line':       ('slow_host', 'what the host sends', [(P, 'if (!full && !bad) return;', 'return;')]),
    'fills_a_weak_line':       ('bad_player', 'what he sends', [(P, 'if (!full && !bad) return;', 'return;')]),
    'buffers_run_out':         ('losses', 'loses', [(P, 'if (p) emit(n, p, &b->to, b->b, b->len); give(n, b); }', 'if (p) emit(n, p, &b->to, b->b, b->len); }')]),
    'gives_up_with_server':    ('server_dies', 'the match does not see', [(V, 'np_net_online(&s_np, clock_us(), 0);', 'np_net_online(&s_np, clock_us(), 0); np_net_bye(&s_np, clock_us());')]),
    'one_try_for_the_server':  ('late_server', '3 players on the server', [(V, 'const int r = stay(name); if (r == UPDATE) return 0;', 'const int r = stay(name); if (r == UPDATE || r == WAIT) return 0;')]),
    'says_not_who_he_was':     ('line_cut', 'he has the address', [(V, 'old_user ? 12 : 4', '4')]),
    'forgets_who_he_was':      ('line_dead', 'he is on the server with', [(S, 'ticket == Some((id, o.token)) ||', ''), (S, 'ticket == Some((k.id, k.token)) ||', '')]),
    'new_ports_not_noticed':   ('line_cut', 'new ports: all hear', [*AT_ONCE, FOUND, (P, 'secret + 8, 8); p->theirs = now;', 'secret + 8, 8); p->theirs = now; if (p->up) return;')]),
    'new_host_not_used':       ('host_leaves', '3 and 4 hear', [(P, 'for (int i = 0; i < n->np; i++) if (n->ip[i]) host_way(n, now, &n->p[i]);', '')]),
    'door_shuts_in_a_pause':   ('pause', 'after 50 s', [(P, 'const uint64_t every = worry ? MS(250) : in_use ? S(1) : S(10);', 'const uint64_t every = worry ? MS(250) : in_use ? S(1) : S(70);')]),
    'other_numbers':           ('interop', 'all 6 hear', [(P, '#define TRYING   0x80000000u', '#define TRYING   0x00000000u')]),
    'any_version':             ('version', 'state "wrong', [(S, 'version.filter(|v| v.as_bytes() != has)', 'version.filter(|_| false)')]),
    'search_does_not_wait':    ('line_dead', 'REFRESH', [(V, 'InterlockedCompareExchange(&s_want, 1, 2);', 's_want = 0;')]),
    'host_speaks_once':        ('pause', 'two hosts alone', [(V, '(own.len && tick >= r->said + 5000)', '(own.len && tick >= r->said + 3600000)')]),
    'knocks_at_the_host':      ('sixteen', 'hardly more', [(P, 'if (m->w[k].on && !carries(p, &m->w[k], now)) ping(', 'if (m->w[k].on) ping(')]),
    'own_packets_twice':       ('bad_line', "the program's own", [(P, 'if (*w & bit) return 1;', 'if (*w & bit) return !s;')]),
    'own_packets_to_title':    ('interop', 'nothing damaged', [(V, 'if (his == 2) { if (side)', 'if (his == 2 && !side) { if (side)')]),
    'own_house_unknown':       ('one_house', 'all 3 hear', [(V, 'for (int i = 0; i < n; i++) { *p = 0;', 'for (int i = 0; i < 0; i++) { *p = 0;')]),
    'waits_a_moment':          ('own_delay', 'np_vlan.c, 2', [(V, 'if (b[0] == 0xCA) {', 'if (b[0] == 0xCA) { Sleep(1);')]),
}


def plant(d, files, changes):
    for f, a, b in changes:
        p = files[f]; s = open(p, encoding='utf-8').read().replace('\r\n', '\n')
        if s.count(a) != 1: return f'{s.count(a)} times in {f}: {a}'
        open(p, 'w', encoding='utf-8', newline='\n').write(s.replace(a, b))
    return ''


def build(name, changes):
    """The program with the mistake in it, and what went wrong if there is none."""
    d = os.path.join(BUILD, name); shutil.rmtree(d, ignore_errors=True); os.makedirs(d)
    if any(f == S for f, _, _ in changes):
        shutil.copytree(SERVER, os.path.join(d, 'server'), ignore=lambda at, names: [n for n in names if os.path.samefile(at, SERVER) and n not in ('src', 'Cargo.toml', 'Cargo.lock')])
        bad = plant(d, {S: os.path.join(d, 'server', 'src', S)}, changes)
        if bad: return None, 'NOT PLANTED ' + bad
        r = subprocess.run(['cargo', 'build', '--release', '--manifest-path', os.path.join(d, 'server', 'Cargo.toml'), '--target-dir', os.path.join(d, 't')], capture_output=True, text=True); exe = os.path.join(d, 't', 'release', 'calypso-server.exe')
    else:
        files = {f: shutil.copy(os.path.join(NET, f), d) for f in (P, V)}; bad = plant(d, files, changes); exe = os.path.join(d, 'player.exe'); bat = os.path.join(d, 'b.bat')
        if bad: return None, 'NOT PLANTED ' + bad
        with open(bat, 'w') as f: f.write(f'@echo off\ncall "{ROOT}\\tools\\env.bat" >nul 2>nul\ncd /d "{HERE}"\nclang-cl /nologo /O2 /std:c17 /MD /w -msse4.1 -mavx2 -fno-strict-aliasing /D_CRT_SECURE_NO_WARNINGS /D_WINSOCK_DEPRECATED_NO_WARNINGS /I"{NET}" /Fo"{d}\\\\" /Fe"{exe}" player.c stubs.c "{files[V]}" "{files[P]}" /link ws2_32.lib winmm.lib iphlpapi.lib bcrypt.lib advapi32.lib\n')
        r = subprocess.run(['cmd', '/c', bat], capture_output=True, text=True)
    return (exe, '') if r.returncode == 0 and os.path.exists(exe) else (None, 'NOT BUILT ' + (r.stdout + r.stderr)[-900:])


def fits():
    """Without building anything: is each line there, once?"""
    code = {f: open(p, encoding='utf-8').read().replace('\r\n', '\n') for f, p in ((P, os.path.join(NET, P)), (V, os.path.join(NET, V)), (S, os.path.join(SERVER, 'src', S)))}; bad = 0
    for name, (_, _, changes) in FAULTS.items():
        for f, a, _ in changes:
            if code[f].count(a) != 1: print(f'{name}: {code[f].count(a)} times in {f}: {a}'); bad += 1
    print(f'{len(FAULTS)} faults, {bad} lines do not fit'); return bad


def main():
    if '--check' in sys.argv: return fits()
    if '--list' in sys.argv:
        for n, (sc, check, changes) in FAULTS.items(): print(f'{n:24} {sc:13} "{check}"')
        return 0
    want = [a for a in sys.argv[1:] if not a.startswith('-')]; left = 0; t0 = time.time()
    for name, (scenario, check, changes) in FAULTS.items():
        if want and not any(name.startswith(w) for w in want): continue
        exe, why = build(name, changes)
        if not exe: print(f'{why}   ({name})', flush=True); left += 1; continue
        out = os.path.join(OUT, name); shutil.rmtree(out, ignore_errors=True)
        r = subprocess.run([sys.executable, '-I', '-X', 'utf8', os.path.join(HERE, 'run_scenarios.py'), scenario, '--out', out, '--server' if exe.endswith('calypso-server.exe') else '--player', exe, '--player-sys', 'none'], capture_output=True, text=True, encoding='utf-8')
        try: failed = [x for x in json.load(open(os.path.join(out, 'results.json'), encoding='utf-8'))['results'] if x['ok'] is False]
        except (OSError, ValueError): print(f'NO RESULT   {name}: {(r.stdout + r.stderr)[-400:]}', flush=True); left += 1; continue
        hit = [x for x in failed if x['check'].startswith(check)]; left += not hit
        print(f"{'noticed' if hit else 'MISSED '}   {name} by {scenario}: " + (f"{hit[0]['check']}: {hit[0]['detail']}"[:210] if hit else f"{len(failed)} other checks failed: {[x['check'] for x in failed[:4]]}"), flush=True)
    print(f'{left} not noticed ({time.time() - t0:.0f} s)'); return left


if __name__ == '__main__': sys.exit(main())
