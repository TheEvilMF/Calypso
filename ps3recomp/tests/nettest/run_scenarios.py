# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Online play, tried out on one PC: the real server, the real client code in headless players, simulated routers and lines.

  python run_scenarios.py [name ...]      the scenarios whose names begin so (none: all)
    --list            what there is                      --build          build everything first (build.bat)
    --times N         each scenario N times (for the rare failures)
    --loose           this PC is busy: limits on our own delay are five times wider
    --busy            own_delay with every processor of this PC at work, as in a match on a slow PC
    --hold "full" "sym delay=30" ...   no scenario: server, simulator and these houses for copies of the game started by hand, until this program is
                      ended (two hours at most). Prints what each copy needs in its environment; takes orders for the simulator on its input
    --out DIR         logs and results.json (runs/nettest)
    --server EXE, --player EXE, --player-sys EXE, --ref EXE, --sim EXE       other programs than those in build/

Every check prints one line, PASS or FAIL, with what was measured and what was allowed. The simulator notices when this PC did not let
it run for a while; a scenario that failed at such a moment is tried again, twice at most (AGAIN). Exit code: how many checks failed.
"""
import _winapi, argparse, ctypes, ctypes.wintypes as wt, json, msvcrt, os, random, shutil, socket, statistics, subprocess, sys, tempfile, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
BUILD = os.path.join(HERE, 'build')
A = None                    # the command line
RESULTS = []                # (scenario, check, ok, what)
STALL = [0.0, 0.0]          # for how many ms this PC let the simulator, and a player, wait for the processor at worst: a failure then may be the PC's, not ours
SAID = []                   # what the simulator complained about: then it did not do what the scenario asked for


def now():
    """Milliseconds of the clock the players use as well (QueryPerformanceCounter)."""
    return time.perf_counter() * 1000


def children_die_with_us():
    """A job object: whatever happens to this program, no server, simulator or player stays behind."""
    k = ctypes.WinDLL('kernel32', use_last_error=True)
    class Basic(ctypes.Structure): _fields_ = [('a', ctypes.c_int64), ('b', ctypes.c_int64), ('flags', wt.DWORD), ('c', ctypes.c_size_t), ('d', ctypes.c_size_t), ('e', wt.DWORD), ('f', ctypes.c_size_t), ('g', wt.DWORD), ('h', wt.DWORD)]
    class Limits(ctypes.Structure): _fields_ = [('basic', Basic), ('io', ctypes.c_uint64 * 6), ('m', ctypes.c_size_t * 4)]
    k.CreateJobObjectW.restype = wt.HANDLE; k.GetCurrentProcess.restype = wt.HANDLE
    k.SetInformationJobObject.argtypes = [wt.HANDLE, ctypes.c_int, ctypes.c_void_p, wt.DWORD]; k.AssignProcessToJobObject.argtypes = [wt.HANDLE, wt.HANDLE]
    job = k.CreateJobObjectW(None, None); l = Limits(); l.basic.flags = 0x2000      # KILL_ON_JOB_CLOSE
    if not (k.SetInformationJobObject(job, 9, ctypes.byref(l), ctypes.sizeof(l)) and k.AssignProcessToJobObject(job, k.GetCurrentProcess())): print('no job object: programs may stay behind if this one is killed')
    return job


class Program:
    """A program we talk to by lines."""
    def __init__(self, args, log, env=None):
        # What it says goes to the disk by way of a megabyte of memory, as in the game (ps3_stdio.c): the network's thread writes these lines itself, and a disk can stand still for seconds
        self.log = open(log, 'ab', buffering=0); r, w = _winapi.CreatePipe(None, 1 << 20); self.err = open(msvcrt.open_osfhandle(r, os.O_RDONLY), 'rb', buffering=0); w = msvcrt.open_osfhandle(w, 0)
        self.p = subprocess.Popen(args, stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=w, env={**os.environ, **(env or {})}, creationflags=0x08000000); os.close(w)     # CREATE_NO_WINDOW
        self.lines, self.more, self.said = [], threading.Condition(), 0
        threading.Thread(target=self.read, daemon=True).start(); self.pump = threading.Thread(target=self.write, daemon=True); self.pump.start()
    def write(self):
        while b := self.err.read(1 << 16): self.log.write(b)
        self.err.close()
    def read(self):
        for l in self.p.stdout:
            l = l.decode('utf-8', 'replace').rstrip('\r\n')
            with self.more:
                self.lines.append(l); self.more.notify_all()
        with self.more: self.lines.append(None); self.more.notify_all()
    def say(self, line):
        try: self.p.stdin.write(line.encode() + b'\n'); self.p.stdin.flush(); return True
        except OSError: return False
    def next(self, timeout=10, want=lambda l: True):
        """The next line that is wanted; the others go to the log. None: the program has ended, or took too long."""
        end = time.time() + timeout
        with self.more:
            while True:
                while self.lines:
                    if self.lines[0] is None: return None
                    l = self.lines.pop(0)
                    if want(l): return l
                    if not self.log.closed: self.log.write(l.encode() + b'\n')
                left = end - time.time()
                if left <= 0 or not self.more.wait(left): return None
    def kill(self):
        if self.p.poll() is None: self.p.kill()
        self.p.wait(); self.pump.join(10); self.log.close()


class Player(Program):
    def __init__(self, w, n, house, role, exe=None, title='NETTEST_1', name=None, env=None, log=None):
        self.n, self.house, self.role, self.result = n, house, role, None
        self.args = dict(w=w, n=n, house=house, role=role, exe=exe, title=title, name=name, env=env, log=log)
        h = w.houses[house]
        e = {'PS3_NET_ONLINE': '1', 'PS3_NET_LAN': h['tcp'], 'PS3_NET_VIA': h['via'], 'PS3_NET_BIND': h['ip'], 'PS3_TITLE_ID': title, 'PS3_NP_ONLINE_ID': name or f'Player{n}', 'NETTEST_VERSION': 'test 1', 'PS3_NET_DOOR': '1'}
        if h['door'] is not None: e['NETTEST_DOOR'] = f"{h['ip']}{h['door']:+d}"
        e.update(env or {})
        super().__init__([exe or A.player, str(n), *role.split(), *(['--log', log] if log else [])], os.path.join(w.dir, f'p{n}.txt'), e)
        self.started = now()
    def stat(self, order='stat', timeout=15):
        if not self.say(order): return None
        l = self.next(timeout, lambda l: l.startswith('{')); r = json.loads(l) if l else None
        if r: STALL[1] = max(STALL[1], r.get('stall', 0))
        return r
    def end(self, order='end'):
        self.result = self.stat(order)
        try: self.p.wait(5)
        except subprocess.TimeoutExpired: pass
        self.kill(); return self.result


class World:
    """One server, one internet, players in houses."""
    def __init__(self, name, server='delay=15', seed=1, bind=('127.0.0.1',), version='test 1'):
        self.name, self.failed, self.bind, self.version = name, 0, bind, version
        self.dir = os.path.join(A.out, name); os.makedirs(self.dir, exist_ok=True)
        for f in os.listdir(self.dir): os.remove(os.path.join(self.dir, f))
        self.houses, self.p, self.gone = {}, {}, []
        self.sim = Program([A.sim], os.path.join(self.dir, 'sim.txt'))
        while True:                                                                 # a port that is free for TCP and UDP
            t = socket.socket(); t.bind(('127.0.0.1', 0)); self.port = t.getsockname()[1]
            u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            try: u.bind(('127.0.0.1', self.port)); break
            except OSError: pass
            finally: t.close(); u.close()
        self.srv = None; self.serve()
        self.cmd(f'seed {seed}'); self.cmd(f'server 127.0.0.1:{self.port} {server}')
        self.server_delay = float(dict(k.split('=') for k in server.split()).get('delay', 0)) if server else 0
    def __enter__(self): return self
    def __exit__(self, *a):
        try: STALL[0] = max(STALL[0], json.loads(self.cmd('stat')).get('stall', 0))
        except (RuntimeError, ValueError): pass
        for p in self.p.values(): p.kill()
        self.srv and self.srv.kill(); self.sim.kill()
    def serve(self):
        self.srv = Program([*([sys.executable, '-I'] if A.server.endswith('.py') else []), A.server, '--port', str(self.port), *(x for b in self.bind for x in ('--bind', b)), *(['--version', self.version] if self.version else [])], os.path.join(self.dir, 'server.txt'))
        for _ in range(100):
            try: socket.create_connection(('127.0.0.1', self.port), 1).close(); return
            except OSError: time.sleep(0.05)
        raise SystemExit('the server does not start: ' + os.path.join(self.dir, 'server.txt'))
    def cmd(self, line):
        self.sim.say(line); a = self.sim.next(10, lambda l: l.startswith(('ok', 'err')))
        if not a or not a.startswith('ok'): raise RuntimeError(f'natsim: {line} -> {a}')
        return a[3:]
    def house(self, n, what='port'):
        """what: kind of router and line as in the simulator (main.rs)."""
        a = self.cmd(f'house {n} {what}').split(); h = self.houses.setdefault(n, {'door': None, 'delay': 0.0, 'kind': 'port'})
        h.update(via=a[1], tcp=a[3], ip=a[5], kind=next((k for k in what.split() if '=' not in k), h['kind']))
        for k, v in (x.split('=') for x in what.split() if '=' in x):
            if k == 'door': h['door'] = None if v == 'no' else 0 if v == 'same' else int(v)
            elif k in ('delay', 'jitter'): h[k] = float(v)
            else: h[k] = v
        return h
    def player(self, n, role='idle', house=None, **k):
        self.p[n] = Player(self, n, house or n, role, **k); return self.p[n]
    def kill(self, n): self.p[n].kill(); self.gone.append(self.p.pop(n))
    def trip(self, a, b):
        """One way from player a to b, without our own part."""
        x, y = self.p[a].house, self.p[b].house
        return 0.0 if x == y else sum(self.houses[h]['delay'] + self.houses[h].get('jitter', 0) for h in (x, y))
    def stats(self, who=None): return {n: s for n in (who or list(self.p)) if (s := self.p[n].stat())}
    def wait(self, what, seconds, who=None, every=0.1):
        """Until every stat() is as wanted: what(n, stat). Gives the last stats; .ok says whether it was in time."""
        end = time.time() + seconds
        while True:
            s = Stats(self.stats(who)); s.ok = len(s) == len(who or self.p) and all(what(n, x) for n, x in s.items())
            if s.ok or time.time() > end: return s
            time.sleep(every)
    def joined(self, who=None, seconds=8):
        s = self.wait(lambda n, x: x['state'] == 1 and x['ip'] != '10.77.254.1', seconds, who); self.check(f'{len(s)} players on the server', s.ok, 'all' if s.ok else {n: x['state'] for n, x in s.items() if x['state'] != 1}); return s
    def mesh(self, who=None, seconds=10, quiet=False):
        """Everybody of `who` hears everybody else of it."""
        who = sorted(who or self.p); t = now()
        s = self.wait(lambda n, x: all(x['p'].get(str(m), {}).get('first_in') for m in who if m != n), seconds, who)
        deaf = [(m, n) for n in who for m in who if m != n and not s.get(n, {'p': {}})['p'].get(str(m), {}).get('first_in')]
        if not quiet: self.check(f'all {len(who)} hear each other', s.ok, f'after {(now() - t) / 1000:.1f} s' if s.ok else f'not from -> to: {deaf[:12]}')
        return s
    def all(self, order, who=None):
        for n in who or list(self.p): self.p[n].say(order)
    def window(self, k, seconds, who=None):
        self.all(f'win {k}', who); time.sleep(seconds); self.all('win 0', who)
    def end(self):
        """Results of all; what is still on its way gets there first."""
        time.sleep(1.0)
        ts = [threading.Thread(target=p.end) for p in self.p.values()]
        for t in ts: t.start()
        for t in ts: t.join()
        self.r = {n: p.result for n, p in self.p.items() if p.result}
        with open(os.path.join(self.dir, 'players.json'), 'w') as f: json.dump(self.r, f)
        self.check('all players lived to the end', len(self.r) == len(self.p), f'{len(self.r)} of {len(self.p)}')
        wrong = {k: sum(r[k] for r in self.r.values()) for k in ('bad', 'wrong', 'strange')}
        self.check('nothing damaged, nothing for or from somebody else', not any(wrong.values()), wrong)
        self.net = json.loads(self.cmd('stat')); time.sleep(0.1)
        with open(os.path.join(self.dir, 'sim.txt'), encoding='utf-8', errors='replace') as f: SAID.extend(l.strip() for l in f if l.startswith('[natsim]'))
        t = {k: sum(h.get(k, 0) for h in self.net['houses'].values()) for k in ('to_server_other', 'odd', 'stray', 'to_attacker')}
        self.check('only probes to the server over UDP, no private address outside its house', not any(t.values()), t)
        return self.r
    def bare(self):
        """What this PC needed to wake a bare thread that waits for a packet as the title's does (player.c, "bell"): on average, 99 % of the time, at worst. Under 2 ms at worst: it is quiet."""
        b = [r['wake'] for r in self.r.values() if r.get('wake')]; return (statistics.mean(x[0] for x in b), max(x[1] for x in b), max(x[2] for x in b)) if b else (0, 0, 0)
    def pair(self, a, b, k):
        """What of a's packets of window k reached b."""
        s = self.r[a]['p'].get(str(b), {}).get('w', {}).get(str(k), {}); g = self.r[b]['p'].get(str(a), {}).get('w', {}).get(str(k), {})
        return dict(sent=s.get('sent', 0), nowhere=s.get('nowhere', 0), **{x: g.get(x, 0) for x in ('got', 'twice', 'late', 'gap', 'min', 'avg', 'p50', 'p95', 'p99', 'max')})
    def pairs(self, k, who=None):
        who = sorted(who or self.r); return {(a, b): self.pair(a, b, k) for a in who for b in who if a != b and a in self.r and b in self.r}
    def whole(self, k, who=None, loss=0.0, gap=200, what='', twice=True):
        """Nothing lost (or at most so many per cent), nothing twice, no silence longer than `gap` ms."""
        p = self.pairs(k, who); sent = sum(x['sent'] for x in p.values()); lost = sent - sum(x['got'] for x in p.values())
        if not sent: return self.check(f'{what}packets sent', False, 'none')
        pc = 100.0 * lost / sent; worst = max(p.items(), key=lambda x: x[1]['sent'] - x[1]['got']); g = max(p.items(), key=lambda x: x[1]['gap'])
        self.check(f'{what}lost at most {loss:g} %', pc <= loss, f'{lost} of {sent} = {pc:.2f} %' + (f', worst {worst[0][0]} -> {worst[0][1]}: {worst[1]["sent"] - worst[1]["got"]} of {worst[1]["sent"]}' if lost else ''))
        if twice: self.check(f'{what}nothing arrives twice', not sum(x['twice'] for x in p.values()), sum(x['twice'] for x in p.values()))
        if gap: self.check(f'{what}no silence over {gap} ms', g[1]['gap'] <= gap, f"longest {g[1]['gap']:.0f} ms, {g[0][0]} -> {g[0][1]}")
        return p
    def sides(self, lost=0.0):
        """The program's own packets (np_vlan_side, order "side"): each arrives once and whole, or not at all; end() has looked for damaged ones."""
        out, no, got, twice = (sum(x['side'][i] for r in self.r.values() for x in r['p'].values()) for i in range(4)); pc = 100 * (out - got) / max(1, out)
        self.check(f"the program's own packets beside the match: at most {lost:g} % lost, none twice, none refused", out > 0 and pc <= lost and not twice and not no, f'{out - got} of {out} = {pc:.2f} % lost, {twice} twice, {no} refused')
    def check(self, what, ok, detail=''):
        print(f"  {'PASS' if ok else 'FAIL'}  {what}: {detail}", flush=True); RESULTS.append((self.name, what, bool(ok), str(detail))); self.failed += not ok; return bool(ok)
    def note(self, what, detail): print(f'        {what}: {detail}', flush=True); RESULTS.append((self.name, what, None, str(detail)))


class Stats(dict): ok = False


SCENARIOS = {}
def scenario(f): SCENARIOS[f.__name__] = f; return f


# ---- what can be reached how ------------------------------------------------------------------------------------------

def meet_all(w, todo, wanted, more=''):
    """Every pair (kind, kind) of `todo` in two houses of its own. Gives (kind, kind, wanted, ok, what happened), delays to the first packet, times until "no way" was known."""
    table, first, nos, n = [], [], [], 0
    for i in range(0, len(todo), 14):
        batch = []
        for a, b in todo[i:i + 14]:
            n += 2; batch.append((n - 1, n, a, b))
            for m, k in ((n - 1, a), (n, b)): w.house(m, f'{k} delay=20 {more}'); w.player(m, 'idle', title=f'PAIR{n}')
        who = [m for x in batch for m in x[:2]]; s = w.wait(lambda _, x: x['state'] == 1, 10, who)
        if not s.ok: w.check('all on the server', False, {m: x['state'] for m, x in s.items() if x['state'] != 1})
        time.sleep(0.5)                                                            # the doors open
        for a, b, _, _ in batch:
            if a in s and b in s: w.p[a].say(f'add {b} {s[b]["ip"]}'); w.p[b].say(f'add {a} {s[a]["ip"]}')
        time.sleep(6.0); w.window(1, 2.0, who); w.all('pause', who); time.sleep(0.5)
        s = w.stats(who)                                                               # before the first of them says goodbye
        for a, b, ka, kb in batch:
            ra, rb = w.p[a].end() or {'p': {}}, w.p[b].end() or {'p': {}}; pa, pb = ra['p'].get(str(b), {}), rb['p'].get(str(a), {})
            want = wanted(ka, kb); st = tuple(s.get(x, {'p': {}})['p'].get(str(y), {}).get('q', [0])[0] for x, y in ((a, b), (b, a))); f = max(pa.get('first_ms', 0), pb.get('first_ms', 0)) if pa.get('first_in') and pb.get('first_in') else None
            count = lambda x, what: sum(x.get('w', {}).get(k, {}).get(what, 0) for k in '01'); got = [count(x, 'got') for x in (pa, pb)]; sent = [count(x, 'sent') for x in (pb, pa)]      # from the very first packet on
            no = [x['no'] - x['known'] for x in (pa, pb) if x.get('no')]
            if want: ok = st == (2, 2) and f is not None and f <= 1000 and got == sent; first.append(f or 1e9); what = f'first packet after {f:.0f} ms' if f else f'no packet, states {st}'; what += '' if got == sent else f', lost {sum(sent) - sum(got)} of {sum(sent)}'; what += '' if st == (2, 2) else f', states {st}'
            else: ok = st == (4, 4) and not any(got) and len(no) == 2 and max(no) <= 4500; nos += no; what = f'"no way" known after {max(no):.0f} ms' if no else f'nobody says so, states {st}'
            table.append((ka, kb, want, ok, what))
            if not ok: w.check(f'{ka} / {kb} ' + ('meet directly' if want else 'cannot meet'), False, what)
            w.p.pop(a); w.p.pop(b)
    good = [x for x in first if x < 1e9]
    w.check('pairs that must meet directly do, within 1 s, and lose nothing from the first packet on', all(t[3] for t in table if t[2]), f'{sum(t[3] for t in table if t[2])} of {sum(t[2] for t in table)}, first packet after {statistics.median(good):.0f} ms in the middle, {max(good):.0f} at worst' if good else 'none')
    w.check('pairs that cannot meet know it within 4.5 s', all(t[3] for t in table if not t[2]), f'{sum(t[3] for t in table if not t[2])} of {sum(not t[2] for t in table)}' + (f', after {max(nos):.0f} ms at worst' if nos else ''))
    with open(os.path.join(w.dir, 'pairs.txt'), 'w') as f: f.writelines(f"{'ok  ' if t[3] else 'BAD '}{t[0]:28} {t[1]:28} {'direct' if t[2] else 'no way':8} {t[4]}\n" for t in table)
    net = json.loads(w.cmd('stat')); t = {k: sum(h.get(k, 0) for h in net['houses'].values()) for k in ('to_server_other', 'odd', 'stray')}
    w.check('only probes to the server over UDP, no private address outside its house', not any(t.values()), t)


def strict(k): return k.split()[0] in ('port', 'sym')
def direct(a, b):
    """What the books say of two routers: one that lets only known partners in and one with a new port for everybody need a door."""
    return 'door' in a or 'door' in b or not (strict(a) and strict(b) and (a.startswith('sym') or b.startswith('sym')))
KINDS = ['open', 'full', 'addr', 'port', 'sym', 'full door=same', 'addr door=same', 'port door=same', 'sym door=same']
EXTRA = [('port ports=random', 'port ports=random'), ('port ports=random', 'port'), ('port ports=random', 'sym door=same'), ('sym door=+7', 'sym'), ('sym door=+7', 'port ports=random'), ('sym', 'port ports=random'),
         ('sym door=same doorin=1', 'port'), ('sym door=same doorin=1', 'sym'), ('port door=+7 doorin=1', 'sym')]


@scenario
def pairs():
    """All pairs of router kinds: together directly where the books say so, a clear and quick no elsewhere."""
    with World('pairs', server='delay=30') as w: meet_all(w, [(a, b) for i, a in enumerate(KINDS) for b in KINDS[i:]] + EXTRA, direct)


@scenario
def windows_firewall():
    """The same with Windows' own firewall closed on every PC (nobody has said "allow" for the game): a door does not help a symmetric router then."""
    loose = lambda k: not k.startswith('sym') or 'door' in k; kinds = ['open', 'full', 'port', 'sym', 'port door=same', 'sym door=same']
    with World('windows_firewall', server='delay=30') as w: meet_all(w, [(a, b) for i, a in enumerate(kinds) for b in kinds[i:]], lambda a, b: loose(a) and loose(b), 'wall=1')


@scenario
def late_door():
    """A door the router opens only seconds later still brings two together who had no other way."""
    with World('late_door', server='delay=30') as w:
        w.house(1, 'port delay=20 door=+9 doorin=1'); w.house(2, 'sym delay=20'); w.player(1, env={'NETTEST_DOOR_MS': '3500'}); w.player(2); s = w.joined()      # +9: nobody finds this door by knocking where he is anyway
        w.p[1].say(f'add 2 {s[2]["ip"]}'); w.p[2].say(f'add 1 {s[1]["ip"]}'); x = w.mesh(seconds=12, quiet=True); t = max((v['first_in'] for y in x.values() for v in y['p'].values()), default=0) - w.p[1].started
        w.check('together within 3 s of the door (which opens after 3.5 s)', x.ok and 3500 < t < 6500, f'{t / 1000:.1f} s after the start' if x.ok else 'never'); time.sleep(1); w.window(1, 2); w.end(); w.whole(1)


@scenario
def through_host():
    """Two who cannot reach each other play through the host; one who cannot reach the host is told so."""
    for i, (h, x, y) in enumerate([('full', 'port', 'sym'), ('open', 'sym', 'sym'), ('port door=same', 'sym', 'sym'), ('addr', 'port', 'sym'), ('sym door=same', 'sym', 'port ports=random')]):
        with World('through_host' + str(i + 1), server='delay=20') as w:
            print(f'    host {h}, others {x} and {y}'); w.house(1, f'{h} delay=15'); w.house(2, f'{x} delay=20'); w.house(3, f'{y} delay=30'); w.house(4, 'port delay=10')
            w.player(1, 'host'); w.player(2, 'join 1'); w.player(3, 'join 1'); w.player(4, 'join 1'); w.joined(); w.mesh(); time.sleep(1); w.window(1, 6); s = w.stats(); w.end()
            via = lambda a, b: s[a]['p'][str(b)]['q'][0]
            w.check('2 and 3 play through the host', (via(2, 3), via(3, 2)) == (3, 3), f'states {via(2, 3)}, {via(3, 2)}'); w.check('all others directly', all(via(a, b) == 2 for a in s for b in s if a != b and {a, b} != {2, 3} and direct(w_kind(w, a), w_kind(w, b))), {f'{a}-{b}': via(a, b) for a in s for b in s if a < b})
            p = w.whole(1); d = [p[2, 3]['avg'], p[3, 2]['avg']]; w.check('the way through the host costs the way to him and on, nothing more', all(80 <= v <= 80 + own(2) for v in d), ', '.join(f'{v:.2f}' for v in d) + ' ms, line 80.00')
            q = [s[2]['p']['3']['q'], s[3]['p']['2']['q']]; w.check('and is shown as what it is: 160 ms there and back, 2 bars', all(abs(x[2] - 160) <= 5 and x[1] == 2 for x in q), [x[1:3] for x in q])
    with World('host_out_of_reach', server='delay=20') as w:
        w.house(1, 'sym delay=20'); w.house(2, 'port delay=20'); w.house(3, 'full delay=20'); w.player(1, 'host'); w.player(2, 'look'); w.player(3, 'look'); s = w.joined()
        for n in (2, 3): w.p[n].say(f'look 1 {s[1]["ip"]}')
        s = w.wait(lambda n, x: x['p'].get('1', {}).get('no' if n == 2 else 'bars'), 8); a, b = s[2]['p']['1'], s[3]['p']['1']
        w.check('a host nobody lets in: "no way" within 4.5 s', a['q'][0] == 4 and a['q'][1] == 0 and a['no'] - a['known'] < 4500, f"state {a['q'][0]}, bars {a['q'][1]}, after {a['no'] - a['known']:.0f} ms"); w.check('for the one with a better router it has bars', b['q'][0] == 2 and b['bars'] - b['known'] < 1500, f"state {b['q'][0]}, bars {b['q'][1]}, after {b['bars'] - b['known']:.0f} ms"); w.end()


def traffic(w):
    """What each house has sent to others so far: packets, bits on the line (28 bytes of IP and UDP each)."""
    r = {'t': now()}
    for a, b, n, size in json.loads(w.cmd('stat'))['pairs']:
        if a != b: x = r.get(a, (0, 0)); r[a] = (x[0] + n, x[1] + (size + 28 * n) * 8)
    return r
@scenario
def no_udp():
    """A network that lets no UDP out (some hotels and companies): the player gets on the server and reaches nobody, and is told so. When it works, it works without a new start."""
    with World('no_udp') as w:
        w.house(1, 'port delay=15'); w.house(2, 'port delay=15 loss=100'); w.player(1, 'host'); w.player(2); s = w.joined(); w.p[2].say(f'look 1 {s[1]["ip"]}'); w.p[1].say(f'look 2 {s[2]["ip"]}')
        x = w.wait(lambda n, x: x['p'].get(str(3 - n), {}).get('no'), 8); q = [x[n]['p'][str(3 - n)] for n in (1, 2)]; w.check('"no way" within 4.5 s, for both', x.ok and all(v['q'][:2] == [4, 0] and v['no'] - v['known'] <= 4500 for v in q), ', '.join(f"state {v['q'][0]}, bars {v['q'][1]}, after {v['no'] - v['known']:.0f} ms" for v in q))
        # the list comes over TCP and is there at once; for the bars the server has to know our address, and the client knocks there every 5 s only: so it knocks when it wants to meet somebody, too
        w.p[1].say('blind 2'); time.sleep(12); w.house(2, 'loss=0'); time.sleep(0.2); w.p[2].say('ask'); time.sleep(0.1); x = w.wait(lambda n, x: x['p'].get('1', {}).get('bars'), 10, [2], every=0.05)[2]; v = x['p'].get('1', {}); took = v['bars'] - x['looked'] if v.get('bars') else 1e9
        w.check('UDP works again, REFRESH at once: the lobby is there with its bars within 1.5 s', took <= 1500, f'{took / 1000:.1f} s, bars {v["q"][1]}' if v.get('bars') else 'never'); w.end()


@scenario
def ipv6():
    """Two players who can only reach each other over IPv6: the real server and the real client agree on it. (On ::1, without routers: the simulator knows only IPv4.)"""
    try:
        with socket.socket(socket.AF_INET6) as x: x.bind(('::1', 0))
    except OSError: print('    this PC has no IPv6'); return
    if A.server.endswith('.py'): print('    the reference server knows no IPv6'); return
    with World('ipv6', bind=('127.0.0.1', '::1')) as w:
        way = {'PS3_NET_LAN': f'localhost:{w.port}', 'PS3_NET_VIA': '', 'PS3_NET_BIND': '127.0.0.1', 'PS3_NET_V6': '1', 'NETTEST_ONLY6': '1'}; w.house(1); w.house(2); w.player(1, 'host', env=way); w.player(2, 'join 1', env=way); w.joined(); w.mesh(); time.sleep(3); w.window(1, 4); s = w.stats(); w.end(); w.whole(1)
        said = [l for n in (1, 2) for l in open(os.path.join(w.dir, f'p{n}.txt'), encoding='utf-8', errors='replace') if 'direct: IPv6' in l]; w.check('directly, over IPv6', s[1]['p']['2']['q'][:2] == [2, 5] and s[2]['p']['1']['q'][:2] == [2, 5] and len(said) == 2, f"{s[1]['p']['2']['q']}, {s[2]['p']['1']['q']}, said by {len(said)} of 2")


def w_kind(w, n): h = w.houses[w.p[n].house]; return h['kind'] + (' door' if h['door'] is not None else '')
def own(ms): return ms * (5 if A.loose else 1)        # a limit on what our own code may add


ROOM = ['port door=same', 'port', 'port', 'full', 'port door=same', 'sym', 'addr', 'port', 'port door=same', 'port ports=random', 'sym door=same', 'open', 'port', 'sym', 'full', 'port door=same']
@scenario
def sixteen():
    """A full room: 16 players in 16 houses with all sorts of routers and distances."""
    kinds = ROOM; r = random.Random(5)
    with World('sixteen', server='delay=25') as w:
        for i, k in enumerate(kinds): w.house(i + 1, f'{k} delay={r.randint(5, 45)}')
        w.player(1, 'host'); w.joined([1])
        for i in range(2, 17): w.player(i, 'join 1'); time.sleep(0.15)
        w.mesh(seconds=20); time.sleep(2); w.all('bell', [1]); used, up, long = {}, {}, {1: 20, 2: 8}
        for k, rate in ((1, 15.625), (2, 60)):                # the game sends more the more frames it makes: what it sends at 60 and at 240 of them
            w.all(f'rate {rate}'); time.sleep(1); t = now(); c = {n: s['cpu'] for n, s in w.stats().items()}; a = traffic(w); w.window(k, long[k]); b = traffic(w); s = w.stats()
            used[k] = {n: (s[n]['cpu'] - c[n]) / (now() - t) * 100 for n in s}; up[k] = {n: [(y - x) / ((b['t'] - a['t']) / 1000) for x, y in zip(a.get(n, (0, 0)), b[n])] for n in s}
        w.end(); kind = {n: w_kind(w, n) for n in s}; far = lambda a, b: not direct(kind[a], kind[b]); wrong = [(a, b, s[a]['p'][str(b)]['q'][0]) for a in s for b in s if a != b and s[a]['p'][str(b)]['q'][0] != (3 if far(a, b) else 2)]
        w.check('who can, plays directly; the others through the host', not wrong, f"{sum(not far(a, b) for a in s for b in s if a < b)} pairs directly, {sum(far(a, b) for a in s for b in s if a < b)} through the host" if not wrong else wrong[:10])
        for k, say in ((1, ''), (2, 'at 240 frames a second: ')):
            p = w.whole(k, what=say); extra = {k: v['avg'] - (w.trip(k[0], 1) + w.trip(1, k[1]) if far(*k) else w.trip(*k)) for k, v in p.items()}
            w.check(f'{say}our part of the delay under {own(1):g} ms on average', max(extra.values()) < own(1), f'average {statistics.mean(extra.values()):.2f} ms, worst pair {max(extra.values()):.2f}'); some = 'max' if w.bare()[2] < 2 else 'p99'
            worst = max(v[some] - v['min'] for v in p.values()); w.check(f'{say}delay steady within {own(5):g} ms' + ('' if some == 'max' else ' (99 % of the packets of each pair: this PC is busy)'), worst < own(5), f"{worst:.1f} ms after the fastest of a pair; the last one of all {max(v['max'] - v['min'] for v in p.values()):.1f}")
            game = sum(x['sent'] for (a, _), x in p.items() if a == 1) / long[k]; passed = sum(x['sent'] for (a, b), x in p.items() if far(a, b)) / long[k]; more = up[k][1][0] - game - passed
            # a ping and a pong a second for each path, two messages of player.c to each. In the first window those who cannot reach each other still try: not through the host, that way works
            w.check(f'{say}hardly more on the line than the game sends', more <= 160, f'the host: {game:.0f} packets a second of the game, {passed:.0f} passed on for others, {more:.0f} of ours')
            w.note(f'{say}way up', f'host {up[k][1][1] / 1e6:.2f} Mbit/s, the others {statistics.mean(v[1] for n, v in up[k].items() if n > 1) / 1e6:.2f} on average'); w.note(f'{say}processor', f'host {used[k][1]:.1f} % of one core, others {statistics.mean(v for n, v in used[k].items() if n > 1):.1f} %')
        h = w.net['houses']; w.note('largest datagram', f"{max(x['largest'] for x in h.values())} bytes; to the server in all: {sum(x.get('probes', 0) for x in h.values())} probes")


@scenario
def evening():
    """A full room as it is on an ordinary evening: jitter, a little loss here and there, home lines of 3 to 40 Mbit/s up. What the game gets of it."""
    r = random.Random(11)
    with World('evening', server='delay=20 jitter=1') as w:
        for i, k in enumerate(ROOM): w.house(i + 1, f"{k} delay={r.randint(4, 40)} jitter={r.choice([0, 1, 1, 2, 4, 8])} loss={r.choice([0, 0, 0, 0.1, 0.3, 1])} burst={r.choice([0, 0, 30])} kbit={r.choice([3000, 5000, 10000, 20000, 40000])}")
        w.player(1, 'host'); w.joined([1])
        for i in range(2, 17): w.player(i, 'join 1'); time.sleep(0.15)
        w.mesh(seconds=20); time.sleep(5); w.window(1, 45); s = w.stats(); w.end(); p = w.whole(1, loss=0.5, gap=450); v = sorted(p.values(), key=lambda x: x['avg'])
        q = [s[a]['p'][str(b)]['q'] for a in s for b in s if a != b]; w.note('one way', f"{statistics.mean(x['avg'] for x in v):.0f} ms on average, the slowest pair {v[-1]['avg']:.0f}; bars " + ', '.join(f'{b}: {sum(x[1] == b for x in q)}' for b in (5, 4, 3, 2, 1)))
        w.note('pairs with more than 1 % lost', sum(x['sent'] - x['got'] > x['sent'] * .01 for x in p.values()))


@scenario
def voices():
    """Eight in a room, two of them behind strict routers, home lines of 2 to 20 Mbit/s up; nobody talks, two talk, all talk at once (voice_chat.c: 3 frames of 20 ms in a packet, some 100 bytes, to everybody). Does the match feel it?"""
    kinds = ['port door=same', 'port', 'sym', 'full', 'port', 'sym', 'addr', 'port']; r = random.Random(3)
    with World('voices', server='delay=20') as w:
        for i, k in enumerate(kinds): w.house(i + 1, f"{k} delay={r.randint(5, 40)} jitter={r.choice([0, 1, 2, 4])} kbit={r.choice([2000, 5000, 10000, 20000]) if i else 5000}")
        w.player(1, 'host'); w.joined([1])
        for i in range(2, 9): w.player(i, 'join 1'); time.sleep(0.15)
        w.mesh(seconds=20); time.sleep(3); w.all('rate 30'); time.sleep(1); up = {}
        for k, who in ((1, []), (2, [3, 5]), (3, list(range(1, 9)))):
            if who: w.all('talk 100 60', who)
            time.sleep(0.5); a = traffic(w); w.window(k, 15); b = traffic(w); up[k] = {n: (b[n][1] - a[n][1]) / ((b['t'] - a['t']) / 1000) / 1000 for n in range(1, 9)}
            if who: w.all('talk 0 0', who); time.sleep(0.5)
        w.end(); w.sides(0.05); base = w.pairs(1); say = {1: 'nobody talks: ', 2: 'two talk: ', 3: 'all talk at once: '}
        for k in (1, 2, 3): p = w.whole(k, loss=0.02, what=say[k]); w.note(say[k] + 'kbit/s up', 'host %.0f, the others %.0f to %.0f' % (up[k][1], min(up[k][n] for n in range(2, 9)), max(up[k][n] for n in range(2, 9))))
        for k in (2, 3):
            p = w.pairs(k); more = [p[x]['avg'] - base[x]['avg'] for x in p]; late = [p[x]['p99'] - base[x]['p99'] for x in p]; w.check(f"{say[k]}the match's packets come as before", max(more) < own(k - 1) and max(late) < own(5 * (k - 1)), f'{statistics.mean(more):+.2f} ms on average, the worst pair {max(more):+.2f}; 99 % of the packets: {max(late):+.1f}')


@scenario
def delays():
    """Round trips of 20, 80, 150 and 250 ms with jitter: what is measured, how many bars, what our code adds."""
    cases = [(20, 1, 5), (80, 3, 4), (150, 5, 2), (250, 8, 1), (120, 0, 3), (60, 14, None)]      # round trip, jitter (one way each), bars
    with World('delays') as w:
        for i, (rtt, j, _) in enumerate(cases):
            a = 2 * i + 1; w.house(a, f'port delay={rtt / 4 - j / 2} jitter={j / 2}'); w.house(a + 1, f'full delay={rtt / 4 - j / 2} jitter={j / 2}'); w.player(a, 'host', title=f'D{i}'); w.player(a + 1, f'join {a}', title=f'D{i}')
        w.joined(); s = w.wait(lambda n, x: len(x['p']) and all(v['first_in'] for v in x['p'].values()), 10); w.check('all pairs play', s.ok); time.sleep(3); w.window(1, 20); s = w.stats(); w.end()
        for i, (rtt, j, bars) in enumerate(cases):
            a = 2 * i + 1; p = w.pairs(1, [a, a + 1]); q = [s[a]['p'][str(a + 1)]['q'], s[a + 1]['p'][str(a)]['q']]; mid = rtt / 2; d = [x['avg'] for x in p.values()]; top = max(x['max'] for x in p.values()); lost = sum(x['sent'] - x['got'] for x in p.values())
            w.check(f'{rtt} ms, jitter {j}: one way as the line, plus {own(1):g} ms', all(mid - 1 <= v <= mid + max(1, j * .3) + own(1) for v in d) and top <= mid + j + own(5) and not lost, f"{d[0]:.2f} / {d[1]:.2f} ms, slowest {top:.1f}, lost {lost}")
            w.check(f'{rtt} ms, jitter {j}: shown as such', all(abs(x[2] - rtt) <= 4 + j for x in q) and (bars is None or all(x[1] == bars for x in q)), f'round trip {q[0][2]} / {q[1][2]}, jitter {q[0][3]} / {q[1][3]}, bars {q[0][1]} / {q[1][1]}' + (f' (wanted {bars})' if bars else ''))


@scenario
def losses():
    """Lines that lose 1, 3 and 8 per cent, single packets and in bursts of 40 ms: what is left of it for the game."""
    cases = [('loses 1 %', 'up=1'), ('loses 3 %', 'up=3'), ('loses 8 %', 'up=8'), ('1 % in bursts', 'up=1 burst=40'), ('3 % in bursts', 'up=3 burst=40'), ('8 % in bursts', 'up=8 burst=40'), ('no loss', '')]; per = 4
    with World('losses') as w:
        n = 0; of = {}
        for i, (name, line) in enumerate(cases):
            for _ in range(per): n += 2; of.setdefault(i, []).append((n - 1, n)); w.house(n - 1, 'port delay=20'); w.house(n, f'full delay=20 {line}'); w.player(n - 1, 'host', title=f'L{n}'); w.player(n, f'join {n - 1}', title=f'L{n}')
        w.joined(seconds=15); s = w.wait(lambda _, x: len(x['p']) and all(v['first_in'] for v in x['p'].values()), 15, every=0.5); w.check('all pairs play', s.ok); w.window(1, 10); before = json.loads(w.cmd('stat'))['houses']; w.window(2, 40); after = json.loads(w.cmd('stat'))['houses']; s = w.stats(); w.end()
        for i, (name, line) in enumerate(cases):
            r = []; count = lambda k: sum(after[str(b)].get(k, 0) - before[str(b)].get(k, 0) for _, b in of[i]); real = 100 * count('lost_up') / count('out')      # what the line really lost: with bursts that is far from the number it was told
            limit = 0 if not line else .8 * real + .3 if 'burst' in line else .2 * real + .1          # the second copy goes 20 ms later: it saves most of the single losses, a third of those in holes of 40 ms
            for k in (1, 2): p = [w.pair(b, a, k) for a, b in of[i]]; sent = sum(x['sent'] for x in p); r.append((100 * (sent - sum(x['got'] for x in p)) / max(1, sent), sent, max(x['gap'] for x in p)))      # player b's line loses on its way up
            q = [s[b]['p'][str(a)]['q'] for a, b in of[i]]; w.check(f'{name}: at most {limit:.2f} % left after the first seconds', r[1][0] <= limit, f"{r[1][0]:.2f} % of {r[1][1]}, the line lost {real:.2f} % (first 10 s: {r[0][0]:.2f} %), longest silence {r[1][2]:.0f} ms, shown: loss {sum(x[4] for x in q) / len(q) / 10:.1f} %, bars {[x[1] for x in q]}")
        w.check('nothing arrives twice', not sum(x['twice'] for a, b in sum(of.values(), []) for x in (w.pair(a, b, 2), w.pair(b, a, 2), w.pair(a, b, 1), w.pair(b, a, 1))), 'also with everything sent twice'); w.note('the other direction, whose line loses nothing', f"{sum(w.pair(a, b, 2)['sent'] - w.pair(a, b, 2)['got'] for a, b in sum(of.values(), []))} packets lost")


@scenario
def bad_line():
    """A line that repeats, reorders and damages packets: the game gets each one once and whole, or not at all."""
    with World('bad_line') as w:
        w.house(1, 'port delay=20 dup=10 corrupt=2'); w.house(2, 'full delay=20 reorder=5 late=90'); w.house(3, 'port delay=10'); w.player(1, 'host'); w.player(2, 'join 1'); w.player(3, 'join 1'); w.joined(); w.mesh(); time.sleep(12); w.window(1, 20); w.all('side 2 1100'); w.window(2, 10); w.all('side 0 0'); w.end(); w.sides(4); w.whole(2, loss=0.5, gap=300, what='beside those: '); p = w.whole(1, loss=0.3, gap=300); w.note('packets out of order', {f'{a}->{b}': x['late'] for (a, b), x in p.items()})


@scenario
def slow_host():
    """A host whose line can send 1000 kbit/s with 12 players (it needs about 850): nothing breaks, and the bars say something is wrong if it is."""
    with World('slow_host') as w:
        w.house(1, 'port door=same delay=15 kbit=1000 queue=150')
        for i in range(2, 13): w.house(i, 'port delay=15 kbit=10000')
        w.player(1, 'host'); w.joined([1])
        for i in range(2, 13): w.player(i, 'join 1'); time.sleep(0.1)
        w.mesh(seconds=20); w.window(2, 10); w.window(1, 15); s = w.stats(); w.end(); rest = list(range(2, 13)); w.whole(1, rest, what='between the others: '); p = [w.pair(1, b, 2) for b in rest]; w.note('the first 10 s', f"{100 * (1 - sum(x['got'] for x in p) / max(1, sum(x['sent'] for x in p))):.1f} % of what the host sends is lost"); p = [w.pair(1, b, 1) for b in rest]; sent = sum(x['sent'] for x in p); lost = 100 * (sent - sum(x['got'] for x in p)) / sent
        w.check('what the host sends still arrives', lost < 1, f"{lost:.2f} % lost, delay {statistics.mean(x['avg'] for x in p):.0f} ms on average (line 30), {max(x['max'] for x in p):.0f} at worst; bars {[s[b]['p']['1']['q'][1] for b in rest]}")


@scenario
def bad_player():
    """One of eight has a weak line: 5 % lost in bursts, 250 kbit/s up, enough for his packets once (180) but not twice. The others do not notice; he gets what the line can carry, and the bars show it."""
    with World('bad_player') as w:
        for i, k in enumerate(('port door=same', 'port', 'full', 'port', 'sym', 'addr', 'port', 'sym')): w.house(i + 1, f'{k} delay=45 loss=5 burst=60 jitter=20 kbit=250' if i == 3 else f'{k} delay={8 + i}')      # nobody near a limit of the bars
        w.player(1, 'host'); w.joined([1])
        for i in range(2, 9): w.player(i, 'join 1')
        w.mesh(seconds=20); time.sleep(12); w.window(1, 20); s = w.stats(); w.end(); rest = [n for n in s if n != 4]; kind = {n: w_kind(w, n) for n in s}; p = w.whole(1, rest, what='the others: ')
        more = {k: v['avg'] - (w.trip(*k) if direct(kind[k[0]], kind[k[1]]) else w.trip(k[0], 1) + w.trip(1, k[1])) for k, v in p.items()}; w.check(f'the others: our part of the delay under {own(1):g} ms', max(more.values()) < own(1), f'average {statistics.mean(more.values()):.2f} ms, worst pair {max(more.values()):.2f}')
        q = {(a, b): s[a]['p'][str(b)]['q'][1] for a in s for b in s if a != b}; bad = [v for k, v in q.items() if 4 in k]; good = [v for k, v in q.items() if 4 not in k]; w.check('one or two bars between him and each of them, three and more among themselves', max(bad) <= 2 and min(good) >= 3, f'{sorted(bad)}, {sorted(good)}')
        v = [w.pair(4, n, 1) for n in rest]; lost = 100 * (1 - sum(x['got'] for x in v) / sum(x['sent'] for x in v)); w.check('what he sends gets there as far as his line allows', lost <= 12, f"{lost:.1f} % lost (the line loses 5), {statistics.mean(x['avg'] for x in v):.0f} ms on average (line {statistics.mean(w.trip(4, n) for n in rest):.0f})")


# ---- when something breaks ---------------------------------------------------------------------------------------------

def four(w, kinds=('port door=same', 'port', 'full', 'port')):
    for i, k in enumerate(kinds): w.house(i + 1, f'{k} delay={10 + 5 * i}')
    w.player(1, 'host')
    for i in range(2, len(kinds) + 1): w.player(i, 'join 1')
    s = w.joined(); w.mesh(); time.sleep(1.5); return s


@scenario
def server_dies():
    """The server is killed in the middle of a match and comes back 12 s later; and once it is only out of reach."""
    for how in ('killed', 'unreachable'):
        with World('server_' + how, server='delay=15') as w:
            print(f'    the server is {how}'); before = four(w); w.window(1, 3)
            if how == 'killed': w.srv.kill()
            else: w.cmd('cut 0 25000')
            w.all('win 2'); time.sleep(12 if how == 'killed' else 25); mid = w.stats(); w.all('win 0'); w.check('the match does not see "no server"', all(x['state'] == 1 for x in mid.values()), {n: x['state'] for n, x in mid.items()})
            if how == 'killed': w.serve()
            t = now(); w.house(5, 'full delay=12'); w.player(5, 'join 1'); w.window(3, 8); s = w.mesh(seconds=15, quiet=True); took = max(v['first_in'] for n, x in s.items() for m, v in x['p'].items() if 5 in (n, int(m))) - t if s.ok else 1e9      # he can only be brought together with those who are back on the server
            w.check('a newcomer has everybody within 10 s of its return', took <= 10000, f'{took / 1000:.1f} s' if s.ok else {n: list(x['p']) for n, x in s.items()}); w.window(4, 4); after = w.stats(); w.end()
            w.check('everybody has the address he had', all(after[n]['ip'] == before[n]['ip'] for n in before), {n: (before[n]['ip'], after[n]['ip']) for n in before if after[n]['ip'] != before[n]['ip']} or 'yes')
            for k, what in ((1, 'before: '), (2, 'without the server: '), (3, 'when it comes back: ')): w.whole(k, [1, 2, 3, 4], what=what)
            w.whole(4, what='with a newcomer: ')


@scenario
def line_dead():
    """A player's line is dead for 50 s, longer than the server waits for him, and comes back with another address. The others go on; his game is told; then he is there again by himself."""
    with World('line_dead') as w:
        was = four(w)[2]['ip']; rest = [1, 3, 4]; w.window(1, 2); w.all('win 2', rest); t = now(); w.cmd('gone 2')
        x = w.wait(lambda n, x: x['p']['2']['q'][0] == 4, 12, rest); w.check('the others know within 8 s that he is gone', x.ok and now() - t < 8000, f'after {(now() - t) / 1000:.1f} s' if x.ok else {n: y['p']['2']['q'] for n, y in x.items()})
        time.sleep(max(0, 35 - (now() - t) / 1000)); x = w.stats([2])[2]; w.check('his own game knows that it is alone', x['state'] == 3 and all(v['q'][0] == 4 for v in x['p'].values()), f"state {x['state']}, players {[v['q'][0] for v in x['p'].values()]}")
        time.sleep(max(0, 50 - (now() - t) / 1000)); w.all('win 0', rest); w.cmd('newip 2'); w.cmd('back 2'); back = asked = now(); w.p[2].say('ask')
        x = w.wait(lambda n, x: all(v['last_in'] > back for m, v in x['p'].items() if 2 in (n, int(m))), 25, every=0.05); w.check('all hear him again within 10 s of the end', x.ok and now() - back < 10000, f'{(now() - back) / 1000:.1f} s' if x.ok else {n: {m: round(v['last_in'] - back) for m, v in y['p'].items()} for n, y in x.items()})
        x = w.wait(lambda n, x: x['p']['1']['known'] > asked, 8, [2])[2]['p']['1']['known']; w.check('REFRESH while he is not on the server again yet: the lobby is in the list within 5.5 s all the same', asked < x < asked + 5500, f'after {(x - asked) / 1000:.1f} s' if x else 'never')
        w.house(5, 'port delay=12'); w.player(5, 'join 1'); w.mesh(seconds=10); time.sleep(2); w.window(3, 5); is_ = w.stats([2])[2]; w.check('he is on the server with the address he had', is_['state'] == 1 and is_['ip'] == was, f"{was} then, {is_['ip']} now"); w.end()
        w.whole(2, rest, what='the others meanwhile: '); w.whole(3, what='afterwards: ')


@scenario
def late_server():
    """The game starts while there is no server, or no internet at all: it says so, and is there by itself as soon as the server is."""
    with World('late_server') as w:
        w.srv.kill(); w.house(1, 'full delay=15'); w.house(2, 'port delay=15'); w.house(3, 'port delay=15'); w.cmd('gone 3'); w.player(1); w.player(2, env={'PS3_NET_LAN': f'127.0.0.1:{w.port}'}); w.player(3)      # 1: there is something that ends the connection at once, 2: nobody listens, 3: silence
        x = w.wait(lambda n, x: x['state'] == 3, 14); w.check('all are told "no server"', x.ok, {n: y['state'] for n, y in x.items()}); time.sleep(4); t = now(); w.cmd('back 3'); w.serve(); s = w.joined(seconds=20); w.check('on the server within 10 s', now() - t < 10000, f'{(now() - t) / 1000:.1f} s')
        for a in s:
            for b in s:
                if a != b: w.p[a].say(f'add {b} {s[b]["ip"]}')
        w.mesh(); time.sleep(1); w.window(1, 3); w.end(); w.whole(1)


@scenario
def restart():
    """A player's game crashes; he starts it again and is back in the match."""
    with World('restart') as w:
        s = four(w); w.window(1, 2); w.kill(3); w.all('win 2'); time.sleep(2.0); t = now(); w.player(3, 'join 1'); x = w.wait(lambda n, x: x['state'] == 1 and x['in'] and all(x['p'].get(str(m), {}).get('last_in', 0) > t for m in w.p if m != n), 15); took = now() - t
        w.check('back within 3 s of the program\'s start', x.ok and took < 3000, f'{took / 1000:.1f} s; address {s[3]["ip"]} then, {x.get(3, {}).get("ip")} now'); w.all('win 0'); time.sleep(1); w.window(3, 4); w.end(); w.whole(2, [1, 2, 4], what='the others meanwhile: '); w.whole(3, what='afterwards: ')


@scenario
def host_leaves():
    """The host leaves, once properly and once by a crash; another one is host then. Direct ways do not notice; those through the host move to the new one."""
    for how in ('leave', 'crash'):
        with World('host_' + how) as w:
            print(f"    the host's game {'ends' if how == 'leave' else 'crashes'}"); four(w, ('port door=same', 'full', 'port', 'sym', 'addr')); s = w.stats(); w.check('3 and 4 play through the host', s[3]['p']['4']['q'][0] == 3, s[3]['p']['4']['q']); w.all('win 1', [2, 3, 4, 5])
            if how == 'leave': w.p[1].say('leave'); time.sleep(0.3); w.kill(1)
            else: w.kill(1)
            time.sleep(1.5); t = now(); rest = [2, 3, 4, 5]
            for n in rest: w.p[n].say('drop 1'); w.p[n].say('host 2')
            x = w.wait(lambda n, x: n not in (3, 4) or x['p'][str(7 - n)]['last_in'] > now() - 150 and x['p'][str(7 - n)]['last_in'] > t, 10, rest); w.check('3 and 4 hear each other again through 2, within 1 s', x.ok and now() - t < 1000, f'{now() - t:.0f} ms after the new host was named'); w.all('win 0'); time.sleep(1); w.window(2, 4); s = w.stats(); w.check('now through the new host', s[3]['p']['4']['q'][0] == 3, s[3]['p']['4']['q']); w.end()
            p = w.pairs(1, rest); d = {k: v for k, v in p.items() if set(k) != {3, 4}}; w.check('direct ways lost nothing', all(v['sent'] == v['got'] for v in d.values()) and max(v['gap'] for v in d.values()) < 200, f"{sum(v['sent'] - v['got'] for v in d.values())} lost, longest silence {max(v['gap'] for v in d.values()):.0f} ms"); w.whole(2, rest, what='with the new host: ')


@scenario
def room_life():
    """A room from its first minute to its last, as the title's host says it (tm_online.cpp, who_hosts): listed before, while and after every match, and two guests who cannot reach each other hear each other through the host all the time."""
    with World('room_life', server='delay=20') as w:
        for n, k in ((1, 'full delay=15'), (2, 'port delay=20'), (3, 'sym delay=30'), (4, 'full delay=10'), (9, 'open delay=10')): w.house(n, k)
        w.player(9); w.player(1); w.joined()
        def rooms(): w.p[9].say('ask'); time.sleep(1.2); return sorted(int(k) for k, v in w.p[9].stat()['p'].items() if v['known'])
        def listed(want, when, seconds=6):
            t = now()
            while (r := rooms()) != want and now() - t < seconds * 1000: pass
            w.check(f'{when}: the list has {want or "no room"}', r == want, f'{r}, {(now() - t) / 1000:.1f} s')
        def stays(want, when, seconds):
            t = now(); bad = []
            while now() - t < seconds * 1000: r = rooms(); bad += [r] if r != want else []
            w.check(f'{when}: listed all the time', not bad, f'{seconds} s, wrong answers {bad}')
        def through(a, b, by, when, k): s = w.stats([a, b]); w.check(f'{when}: {a} and {b} through {by}', (s[a]['p'][str(b)]['q'][0], s[b]['p'][str(a)]['q'][0]) == (3, 3), (s[a]['p'][str(b)]['q'], s[b]['p'][str(a)]['q'])); w.window(k, 3)
        listed([], 'nobody has made a room'); w.p[1].say('host 1'); w.p[1].say('ask'); listed([1], 'player 1 has made one')
        w.player(2, 'join 1'); w.player(3, 'join 1'); w.mesh([1, 2, 3]); time.sleep(1); through(2, 3, 1, 'in the room', 1)
        for k in (1, 2):
            w.p[1].say('mute 1'); stays([1], f'match {k} loads, the host\'s title is silent', 15); w.p[1].say('mute 0'); through(2, 3, 1, f'match {k}', 2 * k)
            if k == 1: w.player(4, 'join 1'); w.mesh([1, 2, 3, 4]); w.check('player 4 comes during the match', True)
            stays([1], f'back in the room after match {k}', 12); through(2, 3, 1, f'in the room after match {k}', 2 * k + 1)
        time.sleep(0.5); w.p[1].say('out')                       # the last packets of the window are still under way
        for n in (2, 3, 4): w.p[n].say('drop 1'); w.p[n].say('host 4')
        listed([4], 'the host has left, player 4 is host now'); w.wait(lambda n, x: x['p'][str(5 - n)]['last_in'] > now() - 150, 5, [2, 3]); time.sleep(1); through(2, 3, 4, 'in his room', 6); stays([4], 'the new host\'s room', 10)
        for n in (2, 3, 4): w.p[n].say('out')
        listed([], 'all have left'); w.p[2].say('host 2'); listed([2], 'player 2 makes a new one'); w.p[2].say('out'); listed([], 'and leaves it')
        w.end()
        for k, who, what in ((1, (1, 2, 3), 'the room'), (2, (1, 2, 3), 'match 1'), (3, (1, 2, 3, 4), 'the room again'), (4, (1, 2, 3, 4), 'match 2'), (5, (1, 2, 3, 4), 'the room after it'), (6, (2, 3, 4), 'with the new host')): w.whole(k, who, what=what + ': ')


@scenario
def line_cut():
    """A player's line is dead for 1, 3 and 6 s; his router starts anew with other ports; his address changes. (The game gives a player up after 7.5 s.)"""
    for name, order, off, limit in (('1 s', 'cut 2 1000', 1000, 1000), ('3 s', 'cut 2 3000', 3000, 1000), ('6 s', 'cut 2 6000', 6000, 1000), ('new ports', 'newport 2', 0, 2000), ('new address', 'newip 2', 0, 4000)):
        with World('line_' + name.replace(' ', '_')) as w:
            print(f'    {name}'); was = four(w)[2]['ip']; w.window(1, 2); w.all('win 2'); t = now(); w.cmd(order); back = t + off; rest = [n for n in w.p if n != 2]
            x = w.wait(lambda n, x: (n == 2 and all(x['p'][str(m)]['last_in'] > back for m in rest)) or (n != 2 and x['p']['2']['last_in'] > back), off / 1000 + 12, every=0.02); took = max([v['last_in'] for n in rest for m, v in x[n]['p'].items() if m == '2'] + [v['last_in'] for v in x[2]['p'].values()]) - back if x.ok else 1e9
            w.check(f'{name}: all hear him again within {limit} ms', x.ok and took <= limit, f'{took:.0f} ms' if x.ok else {n: {m: round(v['last_in'] - back) for m, v in y['p'].items()} for n, y in x.items()})
            if not off: w.house(5, 'port delay=12'); w.player(5, 'join 1'); w.mesh(seconds=10)      # the server has no way to him until he notices: his old connection still stands there
            time.sleep(3); w.all('win 0'); time.sleep(.5); w.window(3, 5); is_ = w.stats([2])[2]['ip']; w.check('he has the address he had', is_ == was, f'{was} then, {is_} now'); w.end(); w.whole(2, rest, what='the others meanwhile: '); w.whole(3, what='afterwards: ')


CHAOS = [0]
@scenario
def chaos():
    """Ten players, and for 90 s something breaks every two seconds: lines, routers, addresses, games, the server. When it is over, everybody has everybody again, as if nothing had been."""
    CHAOS[0] += 1; seed = CHAOS[0] * 101; r = random.Random(seed); kinds = ['port door=same', 'port', 'full', 'port', 'sym', 'addr', 'port ports=random', 'port door=same', 'sym door=same', 'port']; count = len(kinds)
    with World('chaos', seed=seed) as w:
        for i, k in enumerate(kinds): w.house(i + 1, f'{k} delay={r.randint(5, 40)}')
        w.player(1, 'host'); w.joined([1])
        for i in range(2, count + 1): w.player(i, 'join 1')
        w.mesh(seconds=20); w.all('win 1'); end = time.time() + 90; did = {}; lossy = set(); print(f'        seed {seed}: ', end='')
        while time.time() < end:
            n = r.randint(1, count); what = r.choice(['cut', 'cut', 'cut', 'newport', 'newip', 'lossy', 'lossy', 'crash', 'server', 'server cut']); did[what] = did.get(what, 0) + 1; print(f'{what} {n}' if 'server' not in what else what, end=', ', flush=True)
            if what == 'cut': w.cmd(f'cut {n} {r.randint(200, 5000)}')
            elif what in ('newport', 'newip'): a = w.cmd(f'{what} {n}'); w.houses[n].update(ip=a.split()[-1]) if a else None
            elif what == 'lossy': w.cmd(f'house {n} loss={r.randint(2, 15)} burst={r.choice([0, 40, 120])}'); lossy.add(n)
            elif what == 'crash' and n > 1: w.kill(n); time.sleep(r.random() * 3); w.player(n, 'join 1')
            elif what == 'server': w.srv.kill(); time.sleep(r.random() * 3); w.serve()
            elif what == 'server cut': w.cmd(f'cut 0 {r.randint(500, 8000)}')
            time.sleep(r.random() * 4)
        print('over'); w.note('what happened', did)
        for n in lossy: w.cmd(f'house {n} loss=0 burst=0')
        t = now(); x = w.wait(lambda n, x: x['state'] == 1 and all(x['p'].get(str(m), {}).get('last_in', 0) > now() - 400 and x['p'][str(m)]['last_in'] > t for m in w.p if m != n), 30, every=0.25)
        w.check('everybody hears everybody within 15 s of the end', x.ok and now() - t < 15000, f'{(now() - t) / 1000:.1f} s' if x.ok else {n: [m for m in w.p if m != n and y['p'].get(str(m), {}).get('last_in', 0) < now() - 1500] for n, y in x.items()}); time.sleep(25); w.window(2, 8); s = w.stats(); kind = {n: w_kind(w, n) for n in s}; w.end()
        p = w.pairs(1); w.check('nothing arrived twice all the time', not sum(v['twice'] for v in p.values()), f"{sum(v['got'] for v in p.values())} packets"); w.whole(2, what='afterwards: ')
        wrong = {(a, b): s[a]['p'][str(b)]['q'][:3] for a in s for b in s if a != b and s[a]['p'][str(b)]['q'][0] != (2 if direct(kind[a], kind[b]) else 3)}; w.check('afterwards: who can, plays directly; the others through the host', not wrong, 'all' if not wrong else dict(list(wrong.items())[:8]))


@scenario
def pause():
    """Nobody sends anything for 25, 50 and 80 s (a loading screen, a menu): the way is still there, or there again before a packet is lost. And two hosts wait that long, alone. Routers here forget after 30 s."""
    waits = (25, 50, 80)
    with World('pause') as w:
        for i, _ in enumerate(waits):
            a = 2 * i + 1; w.house(a, 'port delay=20 timeout=30'); w.house(a + 1, 'port delay=20 timeout=30'); w.player(a, 'host', title=f'P{i}'); w.player(a + 1, f'join {a}', title=f'P{i}')
        for n in (7, 8): w.house(n, 'port delay=20 timeout=30'); w.player(n, 'host', title='ALONE')
        pairs = [1, 2, 3, 4, 5, 6]; w.joined(); s = w.wait(lambda n, x: len(x['p']) and all(v['first_in'] for v in x['p'].values()), 10, pairs); w.check('all pairs play', s.ok); w.all('pause', pairs); t = time.time()
        for i, wait in enumerate(waits):
            who = [2 * i + 1, 2 * i + 2]; time.sleep(max(0, t + wait - time.time())); w.all('win 1', who); w.p[who[0]].say('go'); time.sleep(1); w.p[who[1]].say('go'); time.sleep(2); w.all('win 0', who)      # one is ready first: the other's router must let him in by itself
            if i == 1: w.cmd('newport 8')       # nobody but the server can notice that
        w.house(9, 'port delay=10'); w.player(9, title='ALONE'); w.wait(lambda n, x: x['state'] == 1, 8, [9]); time.sleep(1); w.p[9].say('ask'); time.sleep(0.1); x = w.wait(lambda n, x: all(x['p'].get(h, {}).get('bars') for h in '78'), 5, [9], every=0.05)[9]
        took = {h: x['p'][h]['bars'] - x['looked'] for h in '78' if x['p'].get(h, {}).get('bars')}; w.check('two hosts alone for 80 s, one with other ports since: in the list with their bars within 1.5 s', len(took) == 2 and max(took.values()) <= 1500, {h: f'{v:.0f} ms' for h, v in took.items()} or 'neither')
        w.end()
        for i, wait in enumerate(waits): who = [2 * i + 1, 2 * i + 2]; p = w.whole(1, who, what=f'after {wait} s: ', gap=0); w.check(f'after {wait} s: the first packet waits at most {60 if wait < 60 else 500} ms', max(v['max'] for v in p.values()) <= (60 if wait < 60 else 500), f"slowest {max(v['max'] for v in p.values()):.0f} ms, line 40")


@scenario
def strangers():
    """Somebody who knows the players' addresses sends rubbish and packets he has overheard: no answer, no effect."""
    with World('strangers') as w:
        four(w, ('port door=same', 'full', 'port')); w.cmd('record 1'); w.all('win 1'); time.sleep(3)
        for i in range(20): a = w.cmd(f'attack {1 + i % 3} 200'); time.sleep(0.2)
        w.note('attack', f'20 times 200 packets, {a}'); w.all('win 0'); w.end(); w.whole(1)


@scenario
def interop():
    """np_vlan.c and a second implementation of the same protocol (ref/) in one match: they agree on what is on the wire."""
    if not os.path.exists(A.ref): print('    ref_player.exe is not built'); return
    with World('interop') as w:
        kinds = ['port door=same', 'port', 'sym', 'full', 'port', 'sym']
        for i, k in enumerate(kinds): w.house(i + 1, f'{k} delay={10 + 5 * i}')
        w.player(1, 'host')
        for i in range(2, 7): w.player(i, 'join 1', exe=A.ref if i in (2, 3, 4) else None)
        w.joined(); w.mesh(); time.sleep(2); w.window(1, 8); s = w.stats(); w.all('side 2 1100'); w.window(2, 5); w.all('side 0 0'); w.end(); w.whole(1); w.sides(); w.whole(2, what='beside those: '); kind = {n: w_kind(w, n) for n in s}
        w.check('who can, plays directly; the others through the host', all(s[a]['p'][str(b)]['q'][0] == (2 if direct(kind[a], kind[b]) else 3) for a in s for b in s if a != b), {f'{a}-{b}': (s[a]['p'][str(b)]['q'][0], s[b]['p'][str(a)]['q'][0]) for a in s for b in s if a < b})


@scenario
def version():
    """Another version than the server's gets in nowhere and knows why."""
    with World('version') as w:
        w.house(1); w.player(1, env={'NETTEST_VERSION': 'test 0'}); s = w.wait(lambda n, x: x['state'] == 2, 5); w.check('state "wrong version"', s.ok, s.get(1, {}).get('state')); w.p[1].kill()


# ---- the list of lobbies -------------------------------------------------------------------------------------------------

@scenario
def one_house():
    """Two players in one house (its router cannot send them back to themselves), a third elsewhere."""
    with World('one_house') as w:
        w.house(1, 'port ports=random delay=20'); w.house(2, 'full delay=20'); w.player(1, 'host', house=1); w.player(2, 'join 1', house=1); w.player(3, 'join 1', house=2); w.joined(); w.mesh(); time.sleep(1); w.window(1, 5); s = w.stats(); w.end(); p = w.whole(1)
        w.check('the two in the house play inside it', p[1, 2]['avg'] < own(1) and p[2, 1]['avg'] < own(1) and s[1]['p']['2']['q'][2] <= 2, f"{p[1, 2]['avg']:.2f} / {p[2, 1]['avg']:.2f} ms, bars {s[1]['p']['2']['q'][1]}"); w.check('both reach the third directly', all(s[n]['p']['3']['q'][0] == 2 for n in (1, 2)), [s[n]['p']['3']['q'] for n in (1, 2)])


@scenario
def one_address():
    """Two players with one address outside who cannot see each other (homes behind one provider's router, a guest network): over that router if it can, else through the host."""
    for hairpin in (1, 0):
        with World(f'one_address{hairpin}') as w:
            print(f"    the router {'can' if hairpin else 'cannot'} send to its own address"); w.house(1, f'full ports=random delay=20 apart=1 hairpin={hairpin}'); w.house(2, 'port door=same delay=20'); w.player(1, 'host', house=2); w.player(2, 'join 1', house=1); w.player(3, 'join 1', house=1)
            w.joined(); w.mesh(); time.sleep(1); w.window(1, 5); s = w.stats(); w.end(); w.whole(1); w.check('directly' if hairpin else 'through the host', all(s[a]['p'][str(b)]['q'][0] == (2 if hairpin else 3) for a, b in ((2, 3), (3, 2))), [s[2]['p']['3']['q'], s[3]['p']['2']['q']])


HOSTS = ['port door=same', 'port', 'full', 'port door=same', 'addr', 'port', 'open', 'port ports=random', 'sym door=same', 'port']
@scenario
def search():
    """The game asks once when its list opens (and once for REFRESH), and the server answers for all hosts: is each of 60 lobbies in the list then, on good lines and on lines that lose packets?"""
    count = 60
    for loss, turns in ((0, 2), (1, 5), (3, 5)):
        with World(f'search{loss}', server='delay=40') as w:
            r = random.Random(7); first, again, slow = [], [], []; print(f'    every line loses {loss} % each way')
            for i in range(1, count + 1): w.house(i, f'{HOSTS[i % len(HOSTS)]} delay={r.choice([5, 12, 25, 40, 60, 85, 110])} loss={loss}'); w.player(i, 'host')
            w.joined(seconds=20)
            for me in range(count + 1, count + 1 + turns):
                w.house(me, f'port delay=10 loss={loss}'); w.player(me); w.wait(lambda n, x: x['state'] == 1, 10, [me]); time.sleep(1.5)
                for got in (first, again): w.p[me].say('ask'); time.sleep(0.2); s = w.wait(lambda n, x: len(x['p']) == count, 3, [me])[me]; got.append(len(s['p'])); slow += [v['known'] - s['looked'] for v in s['p'].values()]
                w.p[me].end(); w.p.pop(me)
            w.end()
            for got, what in ((first, 'the first look'), (again, 'REFRESH')): w.check(f'{what}: no lobby is missing', sum(got) == count * turns, f'{got} of {count}')
            most = 2 if loss else 1; w.check(f'an answer takes at most {most} s', max(slow) <= most * 1000, f'half of them {statistics.median(slow) / 1000:.2f} s, the last {max(slow) / 1000:.2f}')


@scenario
def sixty():
    """60 lobbies on screen at once: how long until every one has its bars, and are they right?"""
    r = random.Random(7); kinds = HOSTS; count = 60; expect = {}
    with World('sixty', server='delay=40') as w:
        for i in range(1, count + 1):
            d = r.choice([5, 12, 25, 40, 60, 85, 110]); w.house(i, f'{kinds[i % len(kinds)]} delay={d}'); expect[i] = 2 * (d + 10)
        w.house(count + 1, 'port delay=10'); w.house(count + 2, 'sym delay=10')
        for i in range(1, count + 1): w.player(i, 'host')
        w.joined(seconds=20); time.sleep(1)
        for me in (count + 1, count + 2):
            strictly = me == count + 2; reach = [i for i in range(1, count + 1) if direct(w_kind(w, i), 'sym' if strictly else 'port')]; w.player(me, 'look'); print(f"    looked at from a {'symmetric' if strictly else 'normal'} router: {len(reach)} of {count} can be reached")
            s = w.wait(lambda n, x: all(x['p'].get(str(i), {}).get('bars') for i in reach), 12, [me], every=0.25)[me]; done = {i: s['p'][str(i)]['bars'] - s['looked'] for i in reach if s['p'].get(str(i), {}).get('bars')}
            w.check('all lobbies that can be reached have bars within 3 s', len(done) == len(reach) and max(done.values()) <= 3000, f"{len(done)} of {len(reach)}, half of them after {statistics.median(done.values()) / 1000:.2f} s, the last after {max(done.values()) / 1000:.2f} s" if done else 'none')
            rest = [i for i in range(1, count + 1) if i not in reach]; time.sleep(4)
            s = w.wait(lambda n, x: all(x['p'].get(str(i), {}).get('no') for i in rest), 4, [me], every=0.25)[me]; no = [s['p'][str(i)]['no'] - s['p'][str(i)]['known'] for i in rest if s['p'].get(str(i), {}).get('no')]
            if rest: w.check('the others are in the list as well, "no way" for each within 4.5 s', len(no) == len(rest) and max(no) <= 4500, f"{len(no)} of {len(rest)}, the last after {max(no) / 1000:.2f} s" if no else 'none')
            bars = lambda ms: 5 if ms <= 50 else 4 if ms <= 90 else 3 if ms <= 140 else 2 if ms <= 200 else 1; near = lambda i, q: abs(q[2] - expect[i]) <= 6 and (q[1] == bars(expect[i]) or q[1] in (bars(expect[i] - 6), bars(expect[i] + 6)))
            wrong = {i: (expect[i], s['p'][str(i)]['q'][:3]) for i in reach if str(i) in s['p'] and not near(i, s['p'][str(i)]['q'])}; w.check('the bars are right', not wrong, f'{len(reach) - len(wrong)} of {len(reach)}' + (f': (ms, [state, bars, ms]) {dict(list(wrong.items())[:6])}' if wrong else ''))
            w.p[me].end(); w.p.pop(me)
        w.end()


# ---- our own part ----------------------------------------------------------------------------------------------------------

@scenario
def own_delay():
    """What our code adds to the way of a packet: from the title's send to the title's receive, without the simulator's part."""
    load = [subprocess.Popen([sys.executable, '-I', '-S', '-c', 'while True: pass'], creationflags=0x08000000) for _ in range(os.cpu_count() if A.busy else 0)]      # of the same priority as the game
    try: own_delay_of_all()
    finally:
        for x in load: x.kill()
def own_delay_of_all():
    for name, exe, count in (('np_vlan.c, 2 players', A.player, 2), ('with sysNet.c, 2 players', A.player_sys, 2), ('with sysNet.c, 8 players', A.player_sys, 8)):
        if not os.path.exists(exe): print(f'    {exe} is not built'); continue
        with World('own_delay' + str(count) + ('s' if exe == A.player_sys else '')) as w:
            print('    ' + name)
            for i in range(1, count + 1): w.house(i, 'full'); w.player(i, 'host' if i == 1 else 'join 1', exe=exe, log=os.path.join(w.dir, f'log{i}.txt'))
            w.joined(); w.mesh(); time.sleep(2); w.all('bell'); w.cmd('trace on'); time.sleep(20 if count == 2 else 12); w.cmd('trace ' + os.path.join(w.dir, 'trace.txt')); w.end(); hz = 1e4                          # ticks a ms
            sim = {}
            for l in open(os.path.join(w.dir, 'trace.txt')): a, b, n, i, o = map(int, l.split()); sim.setdefault((a, b, n), (i, o))
            out, into, both = [], [], []
            for i in range(1, count + 1):
                for l in open(os.path.join(w.dir, f'log{i}.txt')):
                    a, b, n, s, g = map(int, l.split()); x = sim.get((a, b, n))
                    if x: out.append((x[0] - s) / hz); into.append((g - x[1]) / hz); both.append(out[-1] + into[-1])
            line = lambda v: (lambda v: f'{statistics.mean(v):.3f} ms on average, 99 % under {v[int(len(v) * .99)]:.3f}, worst {v[-1]:.3f}')(sorted(v)); w.note(f'{len(both)} packets, sending', line(out)); w.note('receiving', line(into))
            # with sysNet.c the title's thread is part of what we measure; without it our own thread takes the packet, which goes before all others
            bare = w.bare(); w.note('Windows alone, to wake a thread like the title\'s', '%.3f ms on average, 99 %% under %.3f, worst %.3f' % bare)
            if bare[2] < 2: w.check(f'{name}: under {own(1):g} ms on average, {own(3):g} at worst', statistics.mean(both) < own(1) and max(both) < own(3), line(both))
            else: more = bare if exe == A.player_sys else (0, 0); w.check(f'{name}: under {own(1):g} ms on average, 95 % under {own(3):g}, on top of what Windows needs (this PC is busy: single late ones say nothing)', statistics.mean(both) < own(1) + more[0] and sorted(both)[int(len(both) * .95)] < own(3) + more[1], f'95 % under {sorted(both)[int(len(both) * .95)]:.3f}, ' + line(both))


def hold():
    """For the game itself. PS3_NET_DOOR=0 to be quite sure: with PS3_NET_VIA the real np_portmap.c leaves the router alone by itself."""
    job = children_die_with_us()
    with World('hold', version=None) as w:
        for i, k in enumerate(A.hold, 1): h = w.house(i, k); print(f"house {i} ({k}): PS3_NET_ONLINE=1 PS3_NET_LAN={h['tcp']} PS3_NET_VIA={h['via']} PS3_NET_BIND={h['ip']} PS3_NET_DOOR=0", flush=True)
        print(f'server at 127.0.0.1:{w.port}, logs in {w.dir}', flush=True); end = time.time() + 7200
        for l in sys.stdin:
            if l.strip() == 'end': return 0
            try: print('ok', w.cmd(l.strip()), flush=True)
            except RuntimeError as e: print(e, flush=True)
        while time.time() < end: time.sleep(1)      # no input (any more): until somebody ends us
    return 0


def main():
    global A
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter); a.add_argument('names', nargs='*'); a.add_argument('--list', action='store_true'); a.add_argument('--build', action='store_true'); a.add_argument('--loose', action='store_true'); a.add_argument('--busy', action='store_true'); a.add_argument('--hold', nargs='+'); a.add_argument('--times', type=int, default=1)
    a.add_argument('--out', default=os.path.join(ROOT, 'runs', 'nettest')); a.add_argument('--sim', default=os.path.join(BUILD, 'sim', 'release', 'natsim.exe')); a.add_argument('--server', default=os.path.join(BUILD, 'server', 'release', 'calypso-server.exe'))
    a.add_argument('--ref', default=os.path.join(BUILD, 'ref_player.exe'))
    a.add_argument('--player', default=os.path.join(BUILD, 'player.exe')); a.add_argument('--player-sys', default=os.path.join(BUILD, 'player_sys.exe')); A = a.parse_args()
    for k in ('out', 'sim', 'server', 'player', 'player_sys', 'ref'): setattr(A, k, os.path.abspath(getattr(A, k)))
    if A.list:
        for n, f in SCENARIOS.items(): print(f'{n:14} {f.__doc__}')
        return 0
    if A.build and subprocess.call(['cmd', '/c', os.path.join(HERE, 'build.bat')]): return 1
    newest = lambda at, end: max(os.path.getmtime(os.path.join(at, f)) for f in os.listdir(at) if f.endswith(end))
    for x, at, end in ((A.player, os.path.join(HERE, '..', '..', 'libs', 'network'), ('np_vlan.c', 'np_path.c', '.h')), (A.server, os.path.join(ROOT, 'server', 'src'), '.rs')):
        if x.startswith(BUILD + os.sep) and os.path.exists(x) and newest(at, end) > os.path.getmtime(x): print(f'{os.path.basename(x)} is older than its source: build.bat makes it anew')
    base, k = A.out, 1
    while True:                                               # a second copy at the same time gets a folder of its own
        os.makedirs(A.out, exist_ok=True); lock = open(os.path.join(A.out, 'lock'), 'w')
        try: msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1); break
        except OSError: lock.close(); k += 1; A.out = f'{base}_{k}'
    if k > 1: print(f'another copy is running: this one writes to {A.out}, and delays may be longer than they are')
    own_copy = tempfile.mkdtemp(prefix='nettest_')            # copies: a build during the run neither fails nor changes what is being tested
    for k in ('sim', 'server', 'player', 'player_sys', 'ref'):
        x = getattr(A, k)
        if x.endswith('.exe') and os.path.exists(x): setattr(A, k, shutil.copy2(x, os.path.join(own_copy, k + '.exe')))
    try: return hold() if A.hold else run()
    finally: shutil.rmtree(own_copy, ignore_errors=True)


def run():
    job = children_die_with_us(); names = [n for n in SCENARIOS if not A.names or any(n.startswith(x) for x in A.names)]; t0 = time.time()
    for x in A.names:
        if not any(n.startswith(x) for n in SCENARIOS): print(f'no scenario {x}'); return 1
    for turn in range(A.times):
        for n in names:
            print(f'{n}: {SCENARIOS[n].__doc__}', flush=True); t = time.time()
            for attempt in range(3):
                first = len(RESULTS); STALL[:] = 0.0, 0.0; SAID.clear()
                try: SCENARIOS[n]()
                except Exception as e:
                    import traceback; traceback.print_exc(); RESULTS.append((n, 'ran to its end', False, repr(e))); print(f'  FAIL  ran to its end: {e!r}')
                why = f'this PC stood still for {STALL[0]:.0f} ms meanwhile' if STALL[0] >= 20 else f'this PC let a player wait for {STALL[1]:.0f} ms' if STALL[1] >= 100 else SAID[0] if SAID else ''
                if attempt == 2 or not why or all(r[2] is not False for r in RESULTS[first:]): break
                print(f'  AGAIN  {why}, so that proves nothing', flush=True); CHAOS[0] -= n == 'chaos'      # the same mishaps once more
                RESULTS[first:] = [(s, c, None, ('failed, disturbed: ' if o is False else '') + d) for s, c, o, d in RESULTS[first:]]
            print(f'        ({time.time() - t:.0f} s; this PC let the simulator wait for {STALL[0]:.1f} ms at worst, a player for {STALL[1]:.1f})', flush=True)
    bad = [r for r in RESULTS if r[2] is False]; os.makedirs(A.out, exist_ok=True)
    with open(os.path.join(A.out, 'results.json'), 'w', encoding='utf-8') as f: json.dump({'when': time.strftime('%Y-%m-%d %H:%M:%S'), 'seconds': round(time.time() - t0), 'results': [dict(scenario=s, check=c, ok=o, detail=d) for s, c, o, d in RESULTS]}, f, indent=1)
    print(f"\n{sum(r[2] is True for r in RESULTS)} checks passed, {len(bad)} failed ({time.time() - t0:.0f} s)")
    for s, c, _, d in bad: print(f'  FAIL  {s}: {c}: {d}')
    return min(len(bad), 100)


if __name__ == '__main__': sys.exit(main())
