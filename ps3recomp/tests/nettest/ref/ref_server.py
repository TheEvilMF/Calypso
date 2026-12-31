# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The smallest server the rig can live with (SPEC.md, control connection): for trying the rig out without server/.
ref_server.py --port N [--version text]"""
import os, socket, struct, sys, threading, time
port = int(sys.argv[sys.argv.index('--port') + 1]); version = sys.argv[sys.argv.index('--version') + 1] if '--version' in sys.argv else None
udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); udp.bind(('127.0.0.1', port))
tcp = socket.socket(); tcp.bind(('127.0.0.1', port)); tcp.listen(200); lock = threading.RLock(); players = {}; last = [0]; met = {}
class P: pass
def frame(t, b): return struct.pack('>BH', t, len(b)) + b
def cands(of, to):
    r = [c for c in of.me if c[0] == 1 and c[1:5] == of.addr or c[0] == 0 and of.addr == to.addr]
    return r + ([b'\x03' + socket.inet_aton(of.udp[0]) + struct.pack('>H', of.udp[1])] if of.udp else [])
def serve(s, a):
    def get(n):
        b = b''
        while len(b) < n:
            x = s.recv(n - len(b))
            if not x: raise OSError
            b += x
        return b
    p = P(); p.s, p.addr, p.udp, p.ip, p.me, p.game, p.said = s, socket.inet_aton(a[0]), None, None, [], b'', 0; uid = None; s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    try:
        while True:
            t, n = struct.unpack('>BH', get(3)); b = get(n); req, b = b[:4], b[4:]
            with lock:
                if t == 1:
                    p.title = b[:12]
                    if version is not None and b[32:].decode() != version: s.sendall(frame(0x8F, req + struct.pack('>I', 10))); return
                    last[0] += 1; uid = last[0]; p.token = os.urandom(4); players[uid] = p; s.sendall(frame(0x81, req + struct.pack('>I', uid) + p.addr + p.token + b'\0'))
                elif t == 0x40:
                    free = lambda ip: all(x.ip != ip for x in players.values()); ip = b[:4]
                    while not (ip[:2] == b'\x0aM' and free(ip)): ip = b'\x0aM' + bytes(1 + x % 250 for x in os.urandom(2))      # 10.77.x.y
                    p.ip = ip; s.sendall(frame(0x97, req + ip))
                elif t == 0x42:
                    p.me, i = [], 1
                    for _ in range(b[0]): k = 19 if b[i] == 2 else 7; p.me.append(b[i:i + k]); i += k
                elif t == 0x44: p.game, p.said = b, time.time()
                elif t == 0x45:
                    o, all_ = b'\0', [x.ip + struct.pack('>H', len(x.game)) + x.game for x in players.values() if x is not p and x.ip and x.game and x.title == p.title and time.time() - x.said < 12][:128]
                    for g in all_:
                        if len(o) + len(g) > 4000: s.sendall(frame(0xAB, o)); o = b'\0'
                        o += g
                    s.sendall(frame(0xAB, b'\1' + o[1:]))
                elif t == 0x43:
                    q = next((x for x in players.values() if x.ip == b[:4] and x.title == p.title), None)
                    if not q: s.sendall(frame(0xAA, b[:4])); continue
                    pair = frozenset((p.ip, q.ip))
                    if time.time() - met.get(pair, 0) < 1.2: continue
                    met[pair] = time.time(); key = os.urandom(16)
                    for x, y, asked in ((p, q, 1), (q, p, 0)): c = cands(y, x); x.s.sendall(frame(0xA9, y.ip + key + bytes([asked, len(c)]) + b''.join(c)))
    except OSError: pass
    finally:
        with lock: players.pop(uid, None)
        s.close()
def packets():
    while True:
        try: b, a = udp.recvfrom(3000)
        except OSError: continue
        if len(b) < 13 or b[:4] != b'PSNR': continue
        with lock:
            p = players.get(struct.unpack('>I', b[5:9])[0])
            if not p or p.token != b[9:13]: continue
            if b[4] == 1: p.udp = a; udp.sendto(b'PSNR\x81' + socket.inet_aton(a[0]) + struct.pack('>H', a[1]), a)
threading.Thread(target=packets, daemon=True).start()
while True: s, a = tcp.accept(); threading.Thread(target=serve, args=(s, a), daemon=True).start()
