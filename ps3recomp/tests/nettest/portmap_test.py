# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Tests np_portmap.c against routers that are not there (fake_router.py), on loopback only: PS3_NET_ROUTER is always set, no real router is touched.

    .venv/Scripts/python.exe -X utf8 ps3recomp/tests/nettest/portmap_test.py [words of the names to run] [--out folder for the programs] [--one (one at a time)] [--log]

Builds portmap_test.c twice: as it is, and "fast" (looks after the door every 1.5 s instead of 10 minutes, leases of 12 s), then runs every case below with its own router.
A case says what the router does and who has to open the door; every case also checks: the reported address and port are what the router has open, it is one door, asked for with
proper questions, only at the router's own address; np_portmap_stop closes it, in 1.5 s at most, and leaves no thread behind."""
import concurrent.futures, os, queue, subprocess, sys, tempfile, threading, time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from fake_router import OUTSIDE, Router

ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
OUT = sys.argv[sys.argv.index("--out") + 1] if "--out" in sys.argv else os.path.join(tempfile.gettempdir(), "calypso_portmap")
FAST = "-DLOOK_MS=200 -DCHECK_MS=1500 -DCALM_MS=500 -DAGAIN_MS=400,800,1200,1600 -DLEASE=12u"
UP = dict(port5351=False)                     # a router that knows only UPnP


def build():
    os.makedirs(OUT, exist_ok=True)
    src, bat = os.path.join(HERE, "portmap_test.c"), os.path.join(OUT, "b.bat")
    with open(bat, "w") as f:
        f.write(f'@echo off\ncall "{ROOT}\\tools\\env.bat"\ncd /d "{OUT}"\n'
                f'clang-cl /nologo /O1 /MT /std:c17 /W4 "{src}" /Fe:normal.exe /Fo:normal.obj || exit /b 1\n'
                f'clang-cl /nologo /O1 /MT /std:c17 /W4 {FAST} "{src}" /Fe:fast.exe /Fo:fast.obj || exit /b 1\n')
    r = subprocess.run(["cmd", "/c", bat], capture_output=True, text=True)
    text = "\n".join(x for x in (r.stdout + r.stderr).splitlines() if "vswhere" not in x and "operable program" not in x)
    if r.returncode or "warning" in text:
        print(text)
    if r.returncode:
        sys.exit("does not build")


class Pc:
    """the program with np_portmap.c in it"""
    def __init__(self, exe, env):
        e = {k: v for k, v in os.environ.items() if not k.startswith("PS3_")}
        e.update(env)
        self.p = subprocess.Popen([os.path.join(OUT, exe + ".exe")], stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=e, bufsize=1)
        self.q, self.doors, self.err, self.t0 = queue.Queue(), [], [], time.monotonic()
        threading.Thread(target=self.read, args=(self.p.stdout, self.q.put), daemon=True).start()
        threading.Thread(target=self.read, args=(self.p.stderr, self.err.append), daemon=True).start()
        self.first = self.wait("ready")

    def read(self, f, to):
        for x in f:
            to(x.rstrip("\n"))

    def say(self, x):
        self.p.stdin.write(x + "\n")
        self.p.stdin.flush()

    def wait(self, word, t=10):
        """the next line that begins with word (its other words), None = it did not come; doors on the way are kept in self.doors"""
        end = time.monotonic() + t
        while True:
            try:
                x = self.q.get(timeout=max(0.001, end - time.monotonic())).split()
            except queue.Empty:
                return None
            if x[0] == "door":
                self.doors.append((x[1], int(x[2]), time.monotonic()))
            if x[0] == word:
                return x[1:]

    def do(self, x, word, t=10):
        self.say(x)
        return self.wait(word, t)

    def end(self):
        try:
            self.p.stdin.close()
        except OSError:
            pass
        try:
            self.p.wait(5)
        except subprocess.TimeoutExpired:
            self.p.kill()
            return False
        return True


class Fail(Exception):
    pass


def check(ok, text):
    if not ok:
        raise Fail(text)


def until(fn, t=5):
    end = time.monotonic() + t
    while time.monotonic() < end:
        x = fn()
        if x:
            return x
        time.sleep(.02)
    return fn()


def polite(r, lost=False):
    """nothing the router was asked was wrong in form, and nobody else was asked"""
    bad = [x for x in r.log if "BAD" in str(x[2]) or "bad" in str(x[2]) or "pieces" in str(x[2]) or (x[1] == "cut" and x[2]) or (x[1] == "lost" and not lost)]
    check(not bad, f"badly asked: {bad[:2]}")
    check(not r.trap, "somebody who is not the router was talked to")


def stop(pc, r, most=1500, left=0):
    s = pc.do("stop", "stopped", 5)
    check(s, "np_portmap_stop does not come back")
    check(float(s[0]) <= most, f"np_portmap_stop took {s[0]} ms")
    check(int(s[2]) <= int(pc.first[1]), f"threads: {pc.first[1]} before, {s[2]} after")
    n = len(pc.doors)
    check(until(lambda: len(r.ours()) <= left, 6), f"still open after the stop: {r.ours()}")
    check(not pc.wait("door", .3) and len(pc.doors) == n, "a door was reported after the stop")
    return float(s[0])


def simple(who, most, port=0, ip=OUTSIDE, exe="normal", lost=False, env=None, more=None, **o):
    """who has to open the door (None: nobody can), in how many seconds; port: how far from the one asked for, None = any other"""
    def test(r, p, mk):
        r = mk(**o)
        pc = Pc(exe, {**r.env, **(env or {})})
        try:
            t = time.monotonic()
            s = pc.do(f"start {p}", "started")
            check(s and float(s[0]) < 50, f"np_portmap_start took {s} ms")
            x = pc.wait("door", most)
            took = time.monotonic() - t
            if not who:
                check(not x, f"a door was reported: {x}")
                check(not r.ours(), f"a door is open: {r.ours()}")
                ms = stop(pc, r)
                polite(r, lost)
                return f"no door, as it should be; stop {ms:.0f} ms"
            check(x, f"no door after {most} s; asked: {r.log[-6:]} {pc.err}")
            have = r.ours()
            check(len(have) == 1, f"doors: {have}")
            out, d = next(iter(have.items()))
            check(d.how in who.split("|") and d.port == p, f"opened {d}")
            check(x == [ip, str(out)], f"reported {x}, open is {out}")
            check(out != p if port is None else out == p + port, f"port outside {out}, inside {p}")
            check(d.how != "upnp" or d.desc == "Calypso", d.desc)
            if more:
                more(r, pc, p)
            time.sleep(.3)
            ms = stop(pc, r)
            polite(r, lost)
            check(len(pc.doors) == 1 or more, f"reported more than once: {pc.doors}")
            return f"{took:5.2f} s, stop {ms:.0f} ms"
        finally:
            check(pc.end(), "the program does not end")
    return test


# ---- cases that are more than one door ----
def looked_after(how, seconds=15, exe="fast", **o):
    """the door stays open all the time, is reported once, and is asked for again in time"""
    def test(r, p, mk):
        r = mk(**o)
        pc = Pc(exe, r.env)
        try:
            check(pc.do(f"start {p}", "started") and pc.wait("door", 6), f"no door: {r.log[-5:]}")
            t, gone = time.monotonic(), 0
            while time.monotonic() - t < seconds:
                gone = gone + 1 if not r.ours() else 0
                check(gone < 4, f"the door closed after {time.monotonic() - t:.1f} s; {r.log[-4:]}")
                time.sleep(.05)
            check(next(iter(r.ours().values())).how == how, str(r.ours()))
            n = len(r.asked({"pcp": "pcp", "pmp": "pmp", "upnp": "AddPortMapping"}[how]))
            check(not pc.wait("door", .1) and len(pc.doors) == 1, f"reported again: {pc.doors}")
            ms = stop(pc, r)
            polite(r)
            return f"open for {seconds} s, asked for {n} times; stop {ms:.0f} ms"
        finally:
            pc.end()
    return test


def reboot(how, **o):
    """the router forgets everything, later it has another address"""
    def test(r, p, mk):
        r = mk(**o)
        pc = Pc("fast", r.env)
        try:
            check(pc.do(f"start {p}", "started") and pc.wait("door", 6), "no door")
            time.sleep(1)
            r.reboot()
            t = time.monotonic()
            check(until(r.ours, 6), f"not opened again: {r.log[-5:]}")
            back = time.monotonic() - t
            check(not pc.wait("door", .5), "nothing changed outside, but it was reported")
            r.reboot("203.0.113.9")
            x = pc.wait("door", 6)
            check(x == ["203.0.113.9", str(p)], f"the new address was not reported: {x} {r.log[-5:]}")
            check(until(r.ours, 3), "not open")
            ms = stop(pc, r)
            polite(r)
            return f"open again after {back:.1f} s, new address reported; stop {ms:.0f} ms"
        finally:
            pc.end()
    return test


def away(how, **o):
    """the router is off for a while (nothing answers), then comes back, for UPnP with another HTTP port as MiniUPnPd does"""
    def test(r, p, mk):
        r = mk(**o)
        pc = Pc("fast", r.env)
        try:
            check(pc.do(f"start {p}", "started") and pc.wait("door", 6), "no door")
            r.close()
            r.doors.clear()
            time.sleep(8)
            check(not pc.wait("door", .1), "a door without a router")
            r.http_port += 5
            r.up()
            check(until(r.ours, 12), f"not back: {r.log[-5:]} {pc.err}")
            x = pc.wait("door", 1)                                          # nothing is said if it was only found to be gone and there it is again
            check(x in (None, [OUTSIDE, str(p)]) and list(r.ours()) == [p], f"{x} {r.ours()}")
            ms = stop(pc, r)
            polite(r)
            return f"back; stop {ms:.0f} ms"
        finally:
            pc.end()
    return test


def moved(r, p, mk):
    """another network: the old door is closed, the new router opens one; then a network without a router, then the first again"""
    a, b = mk(**UP), mk(pmp="silent")
    pc = Pc("fast", a.env)
    try:
        check(pc.do(f"start {p}", "started") and pc.wait("door", 6), "no door at the first")
        pc.do("set PS3_NET_ROUTER=" + b.env["PS3_NET_ROUTER"], "ok")
        check(pc.wait("door", 6) and b.ours(), "no door at the second")
        check(until(lambda: not a.ours(), 2), "the first one is still open")
        pc.do("set PS3_NET_ROUTER=0", "ok")
        time.sleep(1)
        check(not pc.wait("door", .2), "a door without a network")
        n = len(b.log)
        pc.do("set PS3_NET_ROUTER=" + a.env["PS3_NET_ROUTER"], "ok")
        check(pc.wait("door", 6) and a.ours(), "no door back at the first")
        check(until(lambda: not b.ours(), 2), "the second one is still open")
        check(len(b.log) <= n + 3, f"the second was still asked: {b.log[n:]}")
        ms = stop(pc, a)
        polite(a), polite(b)
        return f"doors followed; stop {ms:.0f} ms"
    finally:
        pc.end()


def blink(r, p, mk):
    """the network is away for a moment and is the same again (the router was restarted): the door is looked after at once, not in ten minutes"""
    r = mk(**UP)
    pc = Pc("normal", r.env)                                                # looks every 5 s, checks every 10 min
    try:
        check(pc.do(f"start {p}", "started") and pc.wait("door", 6), "no door")
        pc.do("set PS3_NET_ROUTER=0", "ok")
        time.sleep(6)
        r.reboot()
        pc.do("set PS3_NET_ROUTER=" + r.env["PS3_NET_ROUTER"], "ok")
        t = time.monotonic()
        check(until(r.ours, 40), "not opened again")
        took = time.monotonic() - t
        ms = stop(pc, r)
        return f"open again after {took:.0f} s; stop {ms:.0f} ms"
    finally:
        pc.end()


def poked(r, p, mk):
    """np_portmap_start again: a look at the door now"""
    r = mk(**UP)
    pc = Pc("fast", r.env)
    try:
        check(pc.do(f"start {p}", "started") and pc.wait("door", 6), "no door")
        time.sleep(.7)
        n = len(r.log)
        t = time.monotonic()
        check(pc.do(f"start {p}", "started"), "")
        check(until(lambda: len(r.log) > n, .5), "not looked")
        took = time.monotonic() - t
        s = pc.do(f"start {p + 5000}", "started")                           # another port: the old door goes, another comes
        check(pc.wait("door", 6), "no door for the other port")
        check(list(r.ours()) == [p + 5000], f"{r.ours()}")
        ms = stop(pc, r)
        polite(r)
        return f"looked after {took * 1000:.0f} ms; another port: {float(s[0]):.0f} ms; stop {ms:.0f} ms"
    finally:
        pc.end()


def taken_over(r, p, mk):
    """later somebody else has our port in the router: another one, and it is reported"""
    r = mk(**UP)
    pc = Pc("fast", r.env)
    try:
        check(pc.do(f"start {p}", "started") and pc.wait("door", 6), "no door")
        with r.lock:
            r.doors[p].client, r.doors[p].how, r.doors[p].life = "127.0.66.6", "old", 0
        x = pc.wait("door", 6)
        check(x and x[0] == OUTSIDE and int(x[1]) != p and list(r.ours()) == [int(x[1])], f"{x} {r.doors}")
        ms = stop(pc, r)
        check(p in r.doors, "it closed somebody else's door")
        polite(r)
        return f"another port; stop {ms:.0f} ms"
    finally:
        pc.end()


def neighbours(**o):
    """two PCs in one house want the same port"""
    def test(r, p, mk):
        r = mk(**o)
        a, b = Pc("normal", {**r.env, "PS3_NET_BIND": "127.0.1.1"}), Pc("normal", {**r.env, "PS3_NET_BIND": "127.0.1.2"})
        try:
            a.do(f"start {p}", "started"), b.do(f"start {p}", "started")
            x, y = a.wait("door", 6), b.wait("door", 6)
            check(x and y and x[1] != y[1] and str(p) in (x[1], y[1]), f"{x} {y}")
            have = r.ours()
            check(have[int(x[1])].client == "127.0.1.1" and have[int(y[1])].client == "127.0.1.2" and len(have) == 2, f"{have}")
            stop(a, r, left=1)
            check(list(r.ours()) == [int(y[1])], f"{r.ours()}")
            stop(b, r)
            polite(r)
            return f"{x[1]} and {y[1]}"
        finally:
            a.end(), b.end()
    return test


def leaving(**o):
    """exit() with the door open"""
    def test(r, p, mk):
        r = mk(**o)
        pc = Pc("normal", r.env)
        try:
            check(pc.do(f"start {p}", "started") and pc.wait("door", 6), "no door")
            t = time.monotonic()
            pc.say("exit")
            pc.p.wait(5)
            took = time.monotonic() - t
            check(took < 1.8, f"exit took {took:.1f} s")
            check(until(lambda: not r.ours(), 3), f"still open: {r.ours()}")
            return f"closed, exit took {took * 1000:.0f} ms"
        finally:
            pc.end()
    return test


def stopped_early(after, **o):
    """np_portmap_stop while something is under way; whatever the router still does then, no door may stay"""
    def test(r, p, mk):
        r = mk(**o)
        pc = Pc("normal", r.env)
        try:
            check(pc.do(f"start {p}", "started"), "")
            if isinstance(after, str):
                check(until(lambda: r.asked(after) or (after == "conn" and r.conns), 8), f"never came to {after}: {r.log}")
            else:
                time.sleep(after)
            s = pc.do("stop", "stopped", 5)
            check(s and float(s[0]) <= 1500, f"np_portmap_stop: {s}")
            check(int(s[2]) <= int(pc.first[1]), f"threads: {pc.first[1]} before, {s[2]} after")
            late = max(o.get("slow", 0), o.get("pcp", 0) if isinstance(o.get("pcp"), float) else 0)
            time.sleep(late * 4 + 1)                                        # until it has done everything it was asked
            check(not r.ours(), f"still open: {r.ours()} {r.log[-4:]}")
            return f"stop {float(s[0]):.0f} ms"
        finally:
            pc.end()
    return test


def hanging(**o):
    """the callback does not come back for 3 s: the stop waits no longer than it says, nothing breaks, and the thread closes the door later on its own"""
    def test(r, p, mk):
        r = mk(**o)
        pc = Pc("normal", r.env)
        try:
            check(pc.do("block 3000", "ok") is not None, "")
            check(pc.do(f"start {p}", "started") and pc.wait("door", 3) and r.ours(), "no door")
            s = pc.do("stop", "stopped", 5)
            check(s and 1300 <= float(s[0]) <= 1500, f"np_portmap_stop took {s} ms")
            check(until(lambda: not r.ours(), 4), f"still open: {r.ours()}")
            check(until(lambda: int(pc.do("count", "count")[1]) <= int(pc.first[1]), 2), "its thread does not end")
            polite(r)
            return f"stop {float(s[0]):.0f} ms, the door closed after it"
        finally:
            check(pc.end(), "the program does not end")
    return test


def storm(n, **o):
    """start and stop, start and stop: no thread, no handle and no door stays"""
    def test(r, p, mk):
        r = mk(**o)
        pc = Pc("normal", r.env)
        try:
            check(pc.do(f"storm 3 {p}", "storm", 60), "")
            a = pc.do("count", "count")
            s = pc.do(f"storm {n} {p}", "storm", 300)
            check(s, "hangs")
            b = pc.do("count", "count")
            check(float(s[0]) <= 1500, f"the longest stop took {s[0]} ms")
            check(int(b[1]) <= max(int(a[1]), int(pc.first[1])) and int(b[3]) <= int(a[3]) + 2, f"before {a}, after {b}")
            time.sleep(1)
            check(not r.ours(), f"still open: {r.ours()}")
            polite(r)
            return f"{n} times, longest stop {s[0]} ms, threads {b[1]}, handles {a[3]} -> {b[3]}"
        finally:
            pc.end()
    return test


def nobody(r, p, mk):
    """no router answers at all: quiet, tries again, stops at once"""
    pc = Pc("fast", {"PS3_NET_ROUTER": "127.0.44.44:9:9"})
    try:
        pc.do(f"start {p}", "started")
        check(not pc.wait("door", 9), "a door out of nothing")
        s = pc.do("stop", "stopped", 5)
        check(s and float(s[0]) <= 200, f"stop: {s}")
        check(1 <= len(pc.err) <= 2, f"says too much: {pc.err}")
        return f"stop {float(s[0]):.0f} ms, said: {pc.err}"
    finally:
        pc.end()


def told_no(env):
    def test(r, p, mk):
        r = mk()
        pc = Pc("normal", env)
        try:
            check(pc.do("route", "route") == ["none"], "it would ask a router")
            pc.do(f"start {p}", "started")
            check(not pc.wait("door", 1.5) and not r.log and not pc.err, f"{r.log} {pc.err}")
            s = pc.do("stop", "stopped", 5)
            check(float(s[0]) < 100, str(s))
            return "nothing is asked"
        finally:
            pc.end()
    return test


def routing(r, p, mk):
    """without PS3_NET_ROUTER the routing table decides; compared with what Windows says (nothing is sent)"""
    ps = ("$r = Get-NetRoute -DestinationPrefix 0.0.0.0/0 -EA SilentlyContinue | sort { $_.RouteMetric + $_.InterfaceMetric } | select -First 1; if ($r) { "
          "$r.NextHop + ' ' + (Get-NetIPAddress -AddressFamily IPv4 -InterfaceIndex $r.ifIndex | select -First 1).IPAddress }")
    want = subprocess.run(["powershell", "-NoProfile", "-Command", ps], capture_output=True, text=True).stdout.split()
    pc = Pc("normal", {})
    try:
        have = pc.do("route", "route")
        check(have == want or (not want and have == ["none"]), f"{have}, Windows says {want}")
        return f"the router and our address are those Windows names ({'there is one' if want else 'none'})"
    finally:
        pc.end()


TV = [("WANIPConnection:1", "/ctl/tel", "10.40.1.2"), ("WANIPConnection:1", "/ctl/tv", "100.72.0.9"), ("WANPPPConnection:1", "/ctl/off", ""), ("WANPPPConnection:1", "/ctl/net", None)]
CASES = {
    # PCP and NAT-PMP
    "pcp": simple("pcp", 1),
    "pcp, another port": simple("pcp", 1, port=7, move=7),
    "pcp, late": simple("pcp", 2, pcp=.35),
    "pcp, hears every third packet": simple("pcp|pmp", 4, pcp="deaf"),
    "pcp refuses, nat-pmp opens": simple("pmp", 1, pcp=2),
    "pcp knows only another version": simple("pmp", 1, pcp="v1"),
    "nat-pmp, says so": simple("pmp", 1, pcp="version"),
    "nat-pmp, silent to pcp": simple("pmp", 1.5, pcp="silent"),
    "nat-pmp, another port": simple("pmp", 1.5, port=9, pcp="silent", move=9),
    "pcp answers garbage": simple("pmp", 2, pcp="garbage"),
    "pcp answers somebody else": simple("pmp", 2, pcp="nonce"),
    "pcp gives an ipv6 address": simple("pmp", 2, pcp="ipv6"),
    "bound to the address of a house": simple("pcp", 1, env={"PS3_NET_BIND": "127.0.1.23"}),
    # from there to UPnP
    "upnp, 5351 closed": simple("upnp", 1.5, **UP),
    "upnp, 5351 silent": simple("upnp", 2.5, pcp="silent", pmp="silent"),
    "upnp, both others refuse": simple("upnp", 1.5, pcp=2, pmp=2),
    "upnp, nat-pmp has no address": simple("upnp", 2.5, pcp="silent", pmp="zero"),
    "upnp, garbage from 5351": simple("upnp", 2.5, pcp="garbage", pmp="garbage"),
    # the search
    "search: only asked directly": simple("upnp", 1.5, ssdp="alone", **UP),
    "search: only by the group": simple("upnp", 1.5, ssdp="group", **UP),
    "search: names another host": simple("upnp", 1.5, ssdp="foreign", **UP),
    "search: somebody else answers": simple(None, 6, ssdp="stranger", **UP),
    "search: odd letters and line ends": simple("upnp", 1.5, ssdp="lf", **UP),
    "search: other descriptions first": simple("upnp", 2, ssdp="many", **UP),
    "search: late": simple("upnp", 4, ssdp="late", **UP),
    "search: garbage": simple(None, 6, ssdp="garbage", **UP),
    "search: silent": simple(None, 6, ssdp="silent", **UP),
    # the description
    "igd 2": simple("upnp", 1.5, kinds=[("WANIPConnection:2", "/ctl/IPConn", None)], **UP),
    "igd 2 as MiniUPnPd 2.0 is": simple("upnp", 1.5, ssdp=.3, kinds=[("WANIPConnection:2", "/ctl/IPConn", None), ("WANIPConnection:1", "/ctl/IPConn", None)], **UP),      # so a real one described itself (2026-12-22)
    "ppp": simple("upnp", 1.5, kinds=[("WANPPPConnection:1", "/ctl/PPPConn", None)], **UP),
    "two connections, one in use": simple("upnp", 1.5, kinds=[("WANIPConnection:1", "/ctl/a", ""), ("WANPPPConnection:1", "/ctl/b", None)], **UP),
    "telephone, television, internet": simple("upnp", 2, kinds=TV, **UP),
    "behind another router": simple("upnp", 1.5, ip="192.168.7.2", ext="192.168.7.2", **UP),
    "urlbase right": simple("upnp", 1.5, urlbase="http://127.0.3.1:{http}/", **UP),
    "urlbase empty": simple("upnp", 1.5, urlbase="", **UP),
    "urlbase another host": simple("upnp", 1.5, urlbase="http://10.11.12.13:{http}", **UP),
    "urlbase a dead port": simple("upnp", 5, urlbase="http://127.0.3.1:9/", **UP),
    "urlbase another folder": simple("upnp", 1.5, lost=True, urlbase="http://127.0.3.1:{http}/wrong/", ctl="relative", **UP),
    "urlbase nonsense": simple("upnp", 1.5, urlbase="ht!tp:/ /::", **UP),
    "control url whole": simple("upnp", 1.5, ctl="full", **UP),
    "control url without a slash": simple("upnp", 1.5, ctl="relative", **UP),
    "control url with &": simple("upnp", 1.5, ctl="amp", kinds=[("WANIPConnection:1", "/upnp?a=1&b=2", None)], **UP),
    "a long description": simple("upnp", 1.5, pad=2500, **UP),
    # how the answers are sent
    **{f"description {m}": simple("upnp", 2, desc=m, **UP) for m in ("close", "chunked", "tiny", "100", "biglen", "neglen", "lf", "hugechunk")},
    "description in drops": simple("upnp", 4, desc="drip", **UP),
    "description, connection stays open": simple("upnp", 2.5, desc="open", **UP),
    **{f"description {m}": simple(None, 8, desc=m, **UP) for m in ("garbage", "endless", "endlesshead", "never", "reset", "half", "badchunk")},
    **{f"answers {m}": simple("upnp", 2, soap=m, **UP) for m in ("close", "chunked", "tiny", "100", "biglen", "neglen", "lf", "hugechunk")},
    "answers in drops": simple("upnp", 5, soap="drip", **UP),
    **{f"answers {m}": simple(None, 8, soap=m, **UP) for m in ("garbage", "never", "reset")},
    "answers, connection stays open": simple("upnp", 5, soap="open", **UP),
    "answers after a second": simple("upnp", 6, slow=1.0, **UP),
    "one connection at a time": simple("upnp", 2, serial=True, **UP),
    # what the router says to the wish
    "the port is taken": simple("upnp", 1.5, port=None, taken=1, **UP),
    "three ports are taken": simple("upnp", 2, port=None, taken=3, **UP),
    "all ports are taken": simple(None, 5, taken=10 ** 9, **UP),
    "somebody else has the port": simple("upnp", 1.5, port=None, old=[("P", "127.0.55.5", 1000, "somebody")], **UP),
    "says yes, gives it to another": simple("upnp", 2, port=None, steal=1, **UP),
    "only doors without an end": simple("upnp", 1.5, forever=True, **UP),
    "a lease: bare error 500": simple("upnp", 2.5, lease500=True, **UP),
    "a lease: invalid args": simple("upnp", 1.5, lease402=True, **UP),
    "fails once": simple("upnp", 2.5, flaky=1, **UP),
    "fails twice": simple("upnp", 2.5, flaky=2, **UP),
    "fails three times": simple("upnp", 3, port=None, flaky=3, **UP),
    "not allowed": simple(None, 3, refuse=606, **UP),
    "action failed": simple(None, 5, refuse=501, **UP),
    "no more doors": simple(None, 3, full=True, **UP),
    "does not show its doors": simple("upnp", 1.5, nolook=True, **UP),
    "denies its doors": simple("upnp", 1.5, lielook=True, **UP),
    "says names, not addresses": simple("upnp", 1.5, names=True, **UP),
    "does not say its address": simple("upnp", 1.5, ip="0.0.0.0", noip=True, **UP),
    "does it, but does not say so": simple("upnp", 12, mute=1, **UP),
    # the life of a door
    "keep: pcp": looked_after("pcp", life=12),
    "keep: nat-pmp": looked_after("pmp", pcp="silent", life=12),
    "keep: half time (as it is)": looked_after("pcp", 20, "normal", life=12),
    "keep: upnp": looked_after("upnp", **UP),
    "keep: upnp, renews nothing": looked_after("upnp", norenew=True, **UP),
    "keep: upnp, without an end": looked_after("upnp", 6, forever=True, **UP),
    "keep: upnp, denies its doors": looked_after("upnp", 9, lielook=True, **UP),
    "reboot: pcp": reboot("pcp"),
    "reboot: nat-pmp": reboot("pmp", pcp="version"),
    "reboot: upnp": reboot("upnp", **UP),
    "off and on: pcp": away("pcp"),
    "off and on: upnp": away("upnp", **UP),
    "another network": moved,
    "the network blinks": blink,
    "asked to look": poked,
    "somebody else takes the port": taken_over,
    "two pcs, one port: upnp": neighbours(**UP),
    "two pcs, one port: pcp": neighbours(),
    "two pcs, one port: nat-pmp": neighbours(pcp="version"),
    # the end
    "exit: pcp": leaving(),
    "exit: upnp": leaving(**UP),
    "stop at once": stopped_early(0),
    "stop at once, upnp": stopped_early(.03, **UP),
    "stop: 5351 silent": stopped_early(.3, pcp="silent", pmp="silent"),
    "stop: pcp answers after a second": stopped_early(.2, pcp=1.0),
    "stop: description never comes": stopped_early("get", desc="never", **UP),
    "stop: endless answer": stopped_early("get", desc="endless", **UP),
    "stop: while it opens (1 s)": stopped_early("GetExternalIPAddress", slow=1.0, **UP),
    "stop: while it opens (3 s)": stopped_early("GetExternalIPAddress", slow=3.0, **UP),
    "stop: one connection at a time": stopped_early("GetExternalIPAddress", slow=1.0, serial=True, **UP),
    "stop: the callback hangs, pcp": hanging(),
    "stop: the callback hangs, upnp": hanging(**UP),
    "storm: pcp": storm(60),
    "storm: nat-pmp": storm(40, pcp="silent"),
    "storm: upnp": storm(60, **UP),
    "storm: upnp, slow": storm(20, slow=.3, **UP),
    "nobody there": nobody,
    "PS3_NET_VIA alone": told_no({"PS3_NET_VIA": "127.0.0.1:9"}),
    "PS3_NET_ROUTER=0": told_no({"PS3_NET_ROUTER": "0"}),
    "the routing table": routing,
}


def old_doors(r, pc, p):
    """doors of earlier runs go away; those of others, and those in use on this PC, stay"""
    check(until(lambda: 50001 not in r.doors and 50002 not in r.doors, 3), f"old doors stay: {r.doors}")
    check(sorted(k for k, v in r.doors.items() if v.how == "old") == [50003, 50004, 50005, 50006], f"{r.doors}")


def with_old(r, p, mk):
    import socket
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)                    # another copy of the game, running
    s.bind(("127.0.0.1", 0))                                                # (never 0.0.0.0 in a test: Windows would ask the user about his firewall)
    me = "127.0.0.1"
    old = [(50001, me, 39001, "Calypso"), (50003, me, 39003, "Something"), (50004, "127.0.55.5", 39004, "Calypso"), (50002, me, 39002, "Calypso"), (50005, me, s.getsockname()[1], "Calypso"), (50006, me, 39006, "calypso 2")]
    try:
        return simple("upnp", 1.5, more=old_doors, old=old, **UP)(r, p, mk)
    finally:
        s.close()


CASES["old doors of ours"] = with_old


def main():
    words = [x for i, x in enumerate(sys.argv[1:], 1) if not x.startswith("--") and sys.argv[i - 1] != "--out"]
    build()
    names = [n for n in CASES if not words or any(w in n for w in words)]
    t0, bad = time.monotonic(), 0

    def one(i):
        n, made = names[i], []

        def mk(**o):
            ip, port = f"127.0.3.{1 + i}", 20000 + 20 * i + 10 * len(made)
            for k, v in list(o.items()):
                if k == "urlbase" and v:
                    o[k] = v.replace("127.0.3.1", ip).replace("{http}", str(port + 2))
                if k == "old":
                    o[k] = [(40001 + i if d[0] == "P" else d[0], *d[1:]) for d in v]
            made.append(Router(ip, port, **o))
            return made[-1]
        t = time.monotonic()
        try:
            return n, True, CASES[n](None, 40001 + i, mk) or "", time.monotonic() - t, made
        except Fail as e:
            return n, False, str(e), time.monotonic() - t, made
        except Exception as e:
            return n, False, f"{type(e).__name__}: {e}", time.monotonic() - t, made
        finally:
            for r in made:
                r.close()
    with concurrent.futures.ThreadPoolExecutor(1 if "--one" in sys.argv else 12) as ex:
        for n, ok, text, took, made in ex.map(one, range(len(names))):
            bad += not ok
            print(f"{'ok  ' if ok else 'FAIL'} {n:38} {text}", flush=True)
            if "--log" in sys.argv:
                for r in made:
                    for x in r.log:
                        print("      ", *x)
    print(f"{len(names) - bad} of {len(names)} passed in {time.monotonic() - t0:.0f} s")
    return bad


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
