# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""A router that is not there: PCP, NAT-PMP and UPnP IGD on a loopback address, with the oddities of real ones. For portmap_test.py.

    r = Router("127.0.3.1", 20001, pcp="silent", taken=3)     # what it does differently: see Router.__init__
    r.env      -> what np_portmap.c has to be told: PS3_NET_ROUTER=...
    r.doors    -> what is open: {port outside: Door}
    r.log      -> what it was asked: [(seconds since the start, what, details)]
    r.reboot() / r.close()

It listens on 127.x addresses only; nothing here can reach a real router. By hand, to look at it with other programs:  python fake_router.py 127.0.3.1 20001
"""
import random, re, socket, struct, sys, threading, time

OUTSIDE = "93.184.216.34"        # an address of the internet, because the module looks for one; nobody ever talks to it
GROUP = "239.255.255.250"
ERR = {401: "Invalid Action", 402: "Invalid Args", 501: "Action Failed", 606: "Action not authorized", 713: "SpecifiedArrayIndexInvalid", 714: "NoSuchEntryInArray",
       718: "ConflictInMappingEntry", 725: "OnlyPermanentLeasesSupported", 728: "NoPortMapsAvailable"}


class Door:
    def __init__(self, client, port, life, how, desc="", nonce=b""):
        self.client, self.port, self.life, self.how, self.desc, self.nonce, self.born = client, port, life, how, desc, nonce, time.monotonic()

    def __repr__(self):
        return f"<{self.how} {self.client}:{self.port} {self.life}s '{self.desc}'>"


class Router:
    def __init__(self, ip, port, **o):
        """port: the first of ten it may use. What it does (default: PCP, NAT-PMP and UPnP all work as in the books):
        port5351=False           nobody listens there (Windows is told so at once)
        pcp=     "ok", a number (that error), "silent", "version" (knows only NAT-PMP and says so as it should), "v1", "garbage", "nonce" (answers for somebody else), "ipv6",
                 "deaf" (hears only every third packet), a float = answers so many seconds late
        pmp=     "ok", a number, "silent", "zero" (its own address is 0.0.0.0), "garbage"
        life=    the longest lease it grants
        move=    n: PCP and NAT-PMP give n more than the port asked for (it is taken)
        ssdp=    "ok", "silent", "alone" (only when asked directly), "group" (only by the group), "foreign" (its LOCATION names another host), "stranger" (somebody else in the
                 house answers), "lf" (line ends without CR, odd letters), "many" (other descriptions first), "late" (1.9 s), a float = seconds, "garbage"
        kinds=   [(service type, control path, address outside or "")]
        urlbase= what stands in <URLBase>; None = not there
        ctl=     how the control URL is written: "path", "full" (http://...), "relative" (no slash)
        desc=, soap=  how the two kinds of HTTP answers are sent, see send_answer
        and in the calls: taken=n (the first n ports asked for are taken), forever (only leases without an end), lease500 (a lease: error 500 and no reason), lease402,
        serial (one connection at a time, the others wait), flaky=n (the first n AddPortMapping fail with a bare 500), norenew (718 also for one's own door), refuse=number, steal (says yes and leaves the door with another PC),
        nolook (no GetSpecificPortMappingEntry), lielook (always says 714), names (the client's name instead of its address), slow=seconds, noip, full, mute=n (does it, but
        says nothing, n times), old=[(port outside, client, port, name)] doors that are there already"""
        self.ip, self.o, self.t0, self.lock, self.stop = ip, o, time.monotonic(), threading.RLock(), False
        self.ext, self.doors, self.log, self.socks, self.conns, self.trap = o.get("ext", OUTSIDE), {}, [], [], 0, []
        self.pmp_port, self.ssdp_port, self.http_port = port, port + 1, port + 2
        self.env = {"PS3_NET_ROUTER": f"{ip}:{self.pmp_port}:{self.ssdp_port}"}
        self.kinds = o.get("kinds", [("WANIPConnection:1", "/ctl/IPConn", None)])
        self.n_add = self.n_mute = self.n_pkt = 0
        for out, client, inside, name in o.get("old", []):
            self.doors[out] = Door(client, inside, 0, "old", name)
        self.up()

    # ---- the sockets ----
    def up(self):
        self.stop = False
        if self.o.get("port5351", True):
            self.serve_udp(self.udp(self.pmp_port), self.on_5351)
        if self.o.get("upnp", True):
            how = self.o.get("ssdp", "ok")
            s = self.udp(self.ssdp_port)
            if how != "group":
                self.serve_udp(s, lambda q, a: self.on_search(q, a, s))
            g = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)          # the UPnP group, on loopback only
            g.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            g.bind(("127.0.0.1", self.ssdp_port))
            g.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP, socket.inet_aton(GROUP) + socket.inet_aton("127.0.0.1"))
            self.socks.append(g)
            if how != "alone":
                self.serve_udp(g, lambda q, a: self.on_search(q, a, s))
            self.serve_tcp(self.ip, self.http_port, self.on_http)
            if how in ("foreign", "stranger"):                            # nobody may ever come here
                self.serve_tcp("127.0.9.9", self.http_port, lambda c, a: (self.trap.append(a), c.close()))

    def udp(self, port, ip=None):
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.bind((ip or self.ip, port))
        self.socks.append(s)
        return s

    def serve_udp(self, s, fn):
        def loop():
            while not self.stop:
                try:
                    q, a = s.recvfrom(2048)
                except ConnectionResetError:
                    continue                                              # Windows: an earlier answer found nobody
                except OSError:
                    return
                try:
                    r = fn(q, a)
                    if r:
                        s.sendto(r, a)
                except OSError:
                    pass
        threading.Thread(target=loop, daemon=True).start()

    def serve_tcp(self, ip, port, fn):
        s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        s.bind((ip, port))
        s.listen(16)
        self.socks.append(s)

        def loop():
            while not self.stop:
                try:
                    c, a = s.accept()
                except OSError:
                    return
                if self.o.get("serial"):
                    self.guard(fn, c, a)
                else:
                    threading.Thread(target=self.guard, args=(fn, c, a), daemon=True).start()
        threading.Thread(target=loop, daemon=True).start()

    def guard(self, fn, c, a):
        with self.lock:
            self.conns += 1
        try:
            fn(c, a)
        except OSError:
            pass
        finally:
            c.close()
            with self.lock:
                self.conns -= 1

    def close(self):
        self.stop = True
        for s in self.socks:
            s.close()
        self.socks = []

    def reboot(self, ext=None):
        with self.lock:
            self.doors.clear()
            self.t0 = time.monotonic()
            self.ext = ext or self.ext

    def note(self, what, detail=""):
        with self.lock:
            self.log.append((round(time.monotonic() - self.t0, 3), what, detail))

    def asked(self, what):
        with self.lock:
            return [x for x in self.log if x[1] == what]

    def ours(self):
        """what our program has open now (leases that ran out are gone)"""
        with self.lock:
            t = time.monotonic()
            for k in [k for k, v in self.doors.items() if v.life and t - v.born > v.life]:
                del self.doors[k]
            return {k: v for k, v in self.doors.items() if v.how != "old"}

    # ---- PCP and NAT-PMP ----
    def on_5351(self, q, a):
        self.n_pkt += 1
        epoch = int(time.monotonic() - self.t0)
        if len(q) >= 2 and q[0] == 0:
            return self.on_pmp(q, a, epoch)
        how = self.o.get("pcp", "ok")
        self.note("pcp", f"life {struct.unpack('>I', q[4:8])[0]}" if len(q) >= 8 else "short")
        if how == "silent":
            return None
        if how == "deaf" and self.n_pkt % 3:
            return None
        if how == "version":
            return struct.pack(">BBHI", 0, 128 | q[1] & 127, 1, epoch)
        if how == "v1":
            return struct.pack(">BBBBII", 1, 0x81, 0, 1, 0, epoch) + bytes(12)
        if how == "garbage":
            return random.randbytes(random.choice([1, 3, 4, 8, 12, 16, 23, 24, 59, 60, 1100, 1400]))
        if len(q) != 60 or q[1] != 1:
            return None
        life, client, nonce, proto = struct.unpack(">I", q[4:8])[0], q[8:24], q[24:36], q[36]
        inside, wish = struct.unpack(">HH", q[40:44])
        result, out, ip = 0, wish, b"\0" * 10 + b"\xff\xff" + socket.inet_aton(self.ext)
        if client != b"\0" * 10 + b"\xff\xff" + socket.inet_aton(a[0]):
            result = 12
        elif proto != 17 or q[2:4] != b"\0\0" or q[37:40] != b"\0\0\0":
            result = 3
        elif isinstance(how, int) and not isinstance(how, bool):
            result = how
        if isinstance(how, float):
            time.sleep(how)
        if not result:
            with self.lock:
                have = [k for k, v in self.doors.items() if v.client == a[0] and v.port == inside]
                if have and self.doors[have[0]].how == "pcp" and self.doors[have[0]].nonce != nonce:
                    result = 2
                elif not life:
                    for k in have:
                        del self.doors[k]
                    out, ip = 0, b"\0" * 10 + b"\xff\xff" + b"\0" * 4
                else:
                    life = min(life, self.o.get("life", 7200))
                    out = have[0] if have else (wish or inside) + self.o.get("move", 0)
                    while out in self.doors and out not in have:
                        out = random.randrange(40000, 60000)
                    self.doors[out] = Door(a[0], inside, life, "pcp", nonce=nonce)
        if how == "nonce":
            nonce = random.randbytes(12)
        if how == "ipv6":
            ip = socket.inet_pton(socket.AF_INET6, "2001:db8::7")
        return struct.pack(">BBBBII", 2, 0x81, 0, result, 30 if result else life, epoch) + bytes(12) + nonce + bytes([proto, 0, 0, 0]) + struct.pack(">HH", inside, out) + ip

    def on_pmp(self, q, a, epoch):
        how = self.o.get("pmp", "ok")
        op = q[1]
        self.note("pmp", "address" if op == 0 else f"door life {struct.unpack('>I', q[8:12])[0]}" if len(q) == 12 else "short")
        if how == "silent":
            return None
        if how == "garbage":
            return b"\0" + random.randbytes(random.choice([0, 1, 3, 7, 11, 15, 40]))
        if isinstance(how, int):
            return struct.pack(">BBHI", 0, 128 + op, how, epoch) + bytes(4 if op == 0 else 8)
        if op == 0:
            return struct.pack(">BBHI", 0, 128, 0, epoch) + (bytes(4) if how == "zero" else socket.inet_aton(self.ext))
        if op != 1 or len(q) != 12:
            return struct.pack(">BBHI", 0, 128 + op, 5, epoch)
        inside, wish, life = struct.unpack(">HHI", q[4:12])
        with self.lock:
            have = [k for k, v in self.doors.items() if v.client == a[0] and v.port == inside]
            if not life:
                for k in have:
                    del self.doors[k]
                return struct.pack(">BBHIHHI", 0, 129, 0, epoch, inside, 0, 0)
            life = min(life, self.o.get("life", 7200))
            out = have[0] if have else (wish or inside) + self.o.get("move", 0)
            while out in self.doors and out not in have:
                out = random.randrange(40000, 60000)
            self.doors[out] = Door(a[0], inside, life, "pmp")
        return struct.pack(">BBHIHHI", 0, 129, 0, epoch, inside, out, life)

    # ---- the UPnP search ----
    def on_search(self, q, a, s):
        how = self.o.get("ssdp", "ok")
        t = q.decode("latin1")
        st = re.search(r"(?mi)^ST:[ \t]*(\S+)", t)
        good = t.startswith("M-SEARCH * HTTP/1.1\r\n") and t.endswith("\r\n\r\n") and re.search(r'(?mi)^MAN: "ssdp:discover"\r$', t) and re.search(r"(?mi)^HOST: 239\.255\.255\.250:1900\r$", t) and re.search(r"(?mi)^MX: \d", t)
        self.note("search", st.group(1) if st and good else "BAD " + t)
        if how == "silent" or not st:
            return
        known = ["upnp:rootdevice", "urn:schemas-upnp-org:device:InternetGatewayDevice:1"] + ["urn:schemas-upnp-org:service:" + k[0] for k in self.kinds]
        if any(k[0].endswith(":2") for k in self.kinds):
            known.append("urn:schemas-upnp-org:device:InternetGatewayDevice:2")
        if st.group(1) not in known:
            return
        host, where = self.ip, ["/rootDesc.xml"]
        if how in ("foreign", "stranger"):
            host = "127.0.9.9"
        if how == "many":
            where = ["/media.xml", "/nothing.xml", "/rootDesc.xml"]
        if how == "late" or isinstance(how, float):
            time.sleep(1.9 if how == "late" else how)
        for w in where:
            url = f"http://{host}:{self.http_port}{w}"
            r = f"HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=120\r\nST: {st.group(1)}\r\nUSN: uuid:fake::{st.group(1)}\r\nEXT:\r\nSERVER: Fake/1.0 UPnP/1.1 MiniUPnPd/2.1\r\nLOCATION: {url}\r\n\r\n"
            if how == "lf":
                r = f"HTTP/1.0 200 OK\nst: {st.group(1)}\nLocation:\t {url}  \nX-Odd\n\n"
            if how == "garbage":
                r = random.choice(["LOCATION: " + url, "HTTP/1.1 200 OK\r\nLOCATION:\r\n\r\n", "HTTP/1.1 200 OK\r\nLOCATION: gopher://x/\r\n\r\n", "HTTP/1.1 200 OK\r\nLOCATION: http://[\r\n\r\n",
                                   "HTTP/1.1 200 OK\r\nLOCATION: http://h:99999/\r\n\r\n", "HTTP/1.1 200 OK\r\nLOCATION: http://h/" + "a" * 900 + "\r\n\r\n", "", "\0" * 40,
                                   random.randbytes(300).decode("latin1"), "HTTP/1.1 404 No\r\nLOCATION: " + url + "\r\n\r\n"])
            if how == "stranger":
                x = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)      # somebody else in the house says "I am the router"
                x.bind(("127.0.9.9", 0))
                x.sendto(r.encode("latin1"), a)
                x.close()
            else:
                s.sendto(r.encode("latin1"), a)

    # ---- HTTP ----
    def on_http(self, c, a):
        c.settimeout(10)
        q, pieces = b"", 0
        while b"\r\n\r\n" not in q:
            x = c.recv(65536)
            if not x:
                self.note("cut", q[:80])
                return
            q += x
            pieces += 1
        head, body = q.split(b"\r\n\r\n", 1)
        lines = head.decode("latin1").split("\r\n")
        h = {k.lower(): v.strip() for k, v in (x.split(":", 1) for x in lines[1:])}
        want = int(h.get("content-length", 0))
        while len(body) < want:
            x = c.recv(65536)
            if not x:
                return
            body += x
            pieces += 1
        verb, path, version = lines[0].split(" ")
        bad = [] if version == "HTTP/1.1" and h.get("host") == f"{self.ip}:{self.http_port}" and h.get("connection", "").lower() == "close" else ["bad head " + repr(head)]
        if pieces > 1:
            bad.append("in pieces")
        if verb == "GET":
            self.note("get", path + "".join(" " + b for b in bad))
            if path == "/media.xml":
                self.send_answer(c, "length", 200, "<root><device><serviceList><service><serviceType>urn:schemas-upnp-org:service:ContentDirectory:1</serviceType><controlURL>/m</controlURL></service></serviceList></device></root>")
            elif path.split("?")[0] != "/rootDesc.xml":
                self.send_answer(c, "length", 404, "<html>no</html>")
            else:
                self.send_answer(c, self.o.get("desc", "length"), 200, self.description())
            return
        action = h.get("soapaction", "").strip('"')
        urn, _, what = action.partition("#")
        text = body.decode("latin1")
        kind = next((k for k in self.kinds if self.ctl_path(k) == path), None)
        if len(body) != want or f'xmlns:u="{urn}"' not in text or f"<u:{what} " not in text or 'text/xml; charset="utf-8"' != h.get("content-type"):
            bad.append("bad body " + repr(q))
        if not kind or urn != "urn:schemas-upnp-org:service:" + kind[0]:
            self.note("lost", path)
            self.send_answer(c, "length", 404, "<html>Not Found</html>")
            return
        if self.o.get("slow"):
            time.sleep(self.o["slow"])
        args = dict(re.findall(r"<(New\w+)>([^<]*)</", text))
        with self.lock:
            r = self.do(kind, what, args, a[0])
        self.note(what, " ".join(f"{k[3:]}={v}" for k, v in args.items()) + f" -> {r if isinstance(r, int) else 'ok'}" + "".join(" " + b for b in bad))
        if what == "AddPortMapping" and self.n_mute < self.o.get("mute", 0):
            self.n_mute += 1
            return                                                        # did it, says nothing
        if isinstance(r, int) and r < 100:                                # a bare 500
            self.send_answer(c, self.o.get("soap", "length"), 500, "<html><body>Internal Server Error</body></html>")
        elif isinstance(r, int):
            self.send_answer(c, self.o.get("soap", "length"), 500, '<?xml version="1.0"?>\r\n<s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/" s:encodingStyle="http://schemas.xmlsoap.org/soap/encoding/"><s:Body><s:Fault>'
                             f'<faultcode>s:Client</faultcode><faultstring>UPnPError</faultstring><detail><UPnPError xmlns="urn:schemas-upnp-org:control-1-0"><errorCode>{r}</errorCode><errorDescription>{ERR.get(r, "?")}</errorDescription></UPnPError></detail></s:Fault></s:Body></s:Envelope>')
        else:
            self.send_answer(c, self.o.get("soap", "length"), 200, '<?xml version="1.0"?>\r\n<s:Envelope xmlns:s="http://schemas.xmlsoap.org/soap/envelope/" s:encodingStyle="http://schemas.xmlsoap.org/soap/encoding/"><s:Body>'
                             f'<u:{what}Response xmlns:u="{urn}">{r}</u:{what}Response></s:Body></s:Envelope>\r\n')

    def send_answer(self, c, mode, status, text):
        """mode: length | close | chunked | tiny (chunks of one to three letters) | drip (a few bytes at a time) | 100 (100 Continue first) | open (no length, stays open) |
        biglen | neglen | lf | garbage | endless | endlesshead | never | reset | half (cut in the middle) | badchunk | hugechunk"""
        b = text.encode("utf-8")
        line = f"HTTP/1.1 {status} {'OK' if status == 200 else 'Internal Server Error'}\r\n"
        kind = 'Content-Type: text/xml; charset="utf-8"\r\nServer: Fake/1.0 UPnP/1.1\r\n'
        plain = (line + kind + f"Content-Length: {len(b)}\r\nConnection: close\r\nEXT:\r\n\r\n").encode() + b
        if mode == "length":
            c.sendall(plain)
        elif mode == "close":
            c.sendall((line + kind + "\r\n").encode() + b)
        elif mode in ("chunked", "tiny", "badchunk", "hugechunk"):
            c.sendall((line + kind + "Transfer-Encoding: Chunked\r\n\r\n").encode())
            i = 0
            while i < len(b):
                n = random.randint(1, 3) if mode == "tiny" else random.randint(100, 900)
                x = b[i:i + n]
                if mode == "badchunk" and i > 300:
                    c.sendall(b"zz\r\n" + x)
                    return
                if mode == "hugechunk":
                    c.sendall(b"FFFFFF\r\n" + b)                           # says 16 MB, sends what there is and hangs up
                    return
                c.sendall((f"{len(x):X}" if random.random() < .5 else f"0{len(x):x};name=value").encode() + b"\r\n" + x + b"\r\n")
                i += n
            c.sendall(b"0\r\nX-Trailer: 1\r\n\r\n")
            c.settimeout(3)
            c.recv(1)                                                     # stays open: the client has to notice the end by itself
        elif mode == "drip":
            for i in range(0, len(plain), 40):
                c.sendall(plain[i:i + 40])
                time.sleep(.02)
        elif mode == "100":
            c.sendall(b"HTTP/1.1 100 Continue\r\n\r\n")
            time.sleep(.05)
            c.sendall(plain)
        elif mode == "open":
            c.sendall((line + kind + "\r\n").encode() + b)
            c.settimeout(10)
            c.recv(1)
        elif mode == "biglen":
            c.sendall((line + f"Content-Length: {len(b) + 777}\r\n\r\n").encode() + b)
        elif mode == "neglen":
            c.sendall((line + "Content-Length: -5\r\nContent-Length: 99999999999999999999\r\n\r\n").encode() + b)
        elif mode == "lf":
            c.sendall(f"HTTP/1.0 {status} OK\ncontent-length:{len(b)}\n\n".encode() + b)
        elif mode == "garbage":
            c.sendall(random.randbytes(random.randint(1, 5000)))
        elif mode in ("endless", "endlesshead"):
            c.sendall(line.encode() + (b"\r\n" if mode == "endless" else b""))
            t = time.monotonic()
            while time.monotonic() - t < 20 and not self.stop:
                c.sendall(b"X-Header: <service><serviceType>\r\n" * 100 if mode == "endlesshead" else b"<service><serviceType>" * 100)
        elif mode == "never":
            c.settimeout(20)
            c.recv(1)
        elif mode == "reset":
            c.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("hh", 1, 0))
        elif mode == "half":
            c.sendall(plain[:len(plain) - len(b) // 2])
        else:
            raise ValueError(mode)

    # ---- UPnP IGD ----
    def ctl_path(self, kind):
        return kind[1] if kind[1].startswith("/") else "/" + kind[1]

    def description(self):
        o, how = self.o, self.o.get("ctl", "path")
        base = f"\n<URLBase>{o['urlbase']}</URLBase>" if o.get("urlbase") is not None else ""

        def service(kind, i):
            url = {"path": self.ctl_path(kind), "full": f"http://{self.ip}:{self.http_port}{self.ctl_path(kind)}", "relative": self.ctl_path(kind)[1:], "amp": self.ctl_path(kind).replace("&", "&amp;")}[how]
            return f"""<service>
<serviceType>urn:schemas-upnp-org:service:{kind[0]}</serviceType>
<serviceId>urn:upnp-org:serviceId:WANConn{i}</serviceId>
<controlURL>{url}</controlURL><eventSubURL>/evt/{i}</eventSubURL><SCPDURL>/WAN{i}.xml</SCPDURL>
</service>"""
        conn = "".join(f"""<device><deviceType>urn:schemas-upnp-org:device:WANConnectionDevice:1</deviceType><friendlyName>WANConnectionDevice{i}</friendlyName>
<serviceList>{service(k, i)}</serviceList></device>""" for i, k in enumerate(self.kinds))
        return f"""<?xml version="1.0"?>
<root xmlns="urn:schemas-upnp-org:device-1-0"><specVersion><major>1</major><minor>0</minor></specVersion>{base}
<device><deviceType>urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType><friendlyName>Fake router &amp; co</friendlyName><manufacturer>Nobody</manufacturer>
<UDN>uuid:fake</UDN>
<serviceList><service><serviceType>urn:schemas-upnp-org:service:Layer3Forwarding:1</serviceType><serviceId>urn:upnp-org:serviceId:Layer3Forwarding1</serviceId><controlURL>/ctl/L3F</controlURL><eventSubURL>/evt/L3F</eventSubURL><SCPDURL>/L3F.xml</SCPDURL></service></serviceList>
<deviceList><device><deviceType>urn:schemas-upnp-org:device:WANDevice:1</deviceType><friendlyName>WANDevice</friendlyName>
<serviceList><service><serviceType>urn:schemas-upnp-org:service:WANCommonInterfaceConfig:1</serviceType><serviceId>urn:upnp-org:serviceId:WANCommonIFC1</serviceId><controlURL>/ctl/CmnIfCfg</controlURL><eventSubURL>/evt/CmnIfCfg</eventSubURL><SCPDURL>/WANCfg.xml</SCPDURL></service></serviceList>
<deviceList>{conn}</deviceList></device></deviceList><presentationURL>http://{self.ip}/</presentationURL></device></root>
""" + "<!-- padding -->\n" * o.get("pad", 0)

    def do(self, kind, what, x, client):
        """a call; its answer's text, or an error number (below 100: a bare 500)"""
        o = self.o
        self.ours()
        if what == "GetExternalIPAddress":
            ip = self.ext if kind[2] is None else kind[2]
            return "" if o.get("noip") else f"<NewExternalIPAddress>{ip}</NewExternalIPAddress>"
        if what == "GetGenericPortMappingEntry":
            i = int(x["NewPortMappingIndex"])
            if i >= len(self.doors):
                return 713
            k = list(self.doors)[i]
            return self.entry(k, True)
        out = int(x["NewExternalPort"]) if x.get("NewExternalPort", "").isdigit() else -1
        if x.get("NewProtocol") != "UDP" or x.get("NewRemoteHost") != "" or not 0 < out < 65536:
            return 402
        have = self.doors.get(out)
        if what == "GetSpecificPortMappingEntry":
            if o.get("nolook"):
                return 401
            return 714 if not have or o.get("lielook") else self.entry(out, False)
        if what == "DeletePortMapping":
            if not have or have.client != client:
                return 714
            del self.doors[out]
            return ""
        if what != "AddPortMapping":
            return 401
        self.n_add += 1
        life = int(x["NewLeaseDuration"])
        if list(x) != ["NewRemoteHost", "NewExternalPort", "NewProtocol", "NewInternalPort", "NewInternalClient", "NewEnabled", "NewPortMappingDescription", "NewLeaseDuration"] or x["NewEnabled"] != "1":
            return 402
        if self.n_add <= o.get("flaky", 0):
            return 1
        if o.get("refuse"):
            return o["refuse"]
        if x["NewInternalClient"] != client:
            return 606
        if o.get("full"):
            return 728
        if life and o.get("lease500"):
            return 1
        if life and o.get("lease402"):
            return 402
        if life and o.get("forever"):
            return 725
        if o.get("steal") and self.n_add <= o["steal"]:
            self.doors[out] = Door("127.0.77.7", 1234, 0, "old", "somebody")
            return ""
        if self.n_add <= o.get("taken", 0) or (have and (have.client != client or have.port != int(x["NewInternalPort"]) or o.get("norenew"))):
            return 718
        if kind[2] == "" and not o.get("noip"):
            return 501                                                    # this connection is not in use
        self.doors[out] = Door(client, int(x["NewInternalPort"]), life, "upnp", x["NewPortMappingDescription"])
        return ""

    def entry(self, out, whole):
        d = self.doors[out]
        who = "DESKTOP-FAKE" if self.o.get("names") else d.client
        return ((f"<NewRemoteHost></NewRemoteHost><NewExternalPort>{out}</NewExternalPort><NewProtocol>UDP</NewProtocol>" if whole else "") +
                f"<NewInternalPort>{d.port}</NewInternalPort><NewInternalClient>{who}</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>{d.desc}</NewPortMappingDescription><NewLeaseDuration>{d.life}</NewLeaseDuration>")


if __name__ == "__main__":
    r = Router(sys.argv[1] if len(sys.argv) > 1 else "127.0.3.1", int(sys.argv[2]) if len(sys.argv) > 2 else 20001)
    print("PS3_NET_ROUTER=" + r.env["PS3_NET_ROUTER"])
    n = 0
    while True:
        time.sleep(.2)
        for x in r.log[n:]:
            print(*x, flush=True)
            n += 1
