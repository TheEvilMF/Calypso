# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""A real calypso-server on this PC only, with names and the Showcase on and two made-up players, Alfa and Bravo (PS3_NET_PC as in show_fake.py), and then a test against it.
  python -I -X utf8 real_server.py <calypso-server(.exe)> <a new folder> <the test's command, with AT where the address goes ...>"""
import sys, os, socket, struct, subprocess, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); from show_fake import pc, blob, field
EXE, TOP = (os.path.abspath(a) for a in sys.argv[1:3]); os.makedirs(os.path.join(TOP, 'keep')); f = {n: os.path.join(TOP, n) for n in ('version', 'names', 'showcase')}
for n, w in (('version', '1.1.8'), ('names', 'on 8'), ('showcase', 'on')): open(f[n], 'w').write(w + '\n')
s = socket.socket(); s.bind(('127.0.0.1', 0)); port = s.getsockname()[1]; s.close(); log = open(os.path.join(TOP, 'log.txt'), 'w')
p = subprocess.Popen([EXE, '--port', str(port), '--bind', '127.0.0.1', '--version-file', f['version'], '--names-file', f['names'], '--showcase-file', f['showcase'], '--keep', os.path.join(TOP, 'keep')], stdout=log, stderr=log, creationflags=0x08000000 if os.name == 'nt' else 0)
def call(name):
    for _ in range(50):
        try: c = socket.create_connection(('127.0.0.1', port), 5); break
        except OSError: time.sleep(.1)
    def read(n):
        b = b''
        while len(b) < n: x = c.recv(n - len(b)); assert x, 'closed'; b += x
        return b
    def frame(): k, n = struct.unpack('>BH', read(3)); return k, read(n)
    put = lambda k, r, b: c.sendall(struct.pack('>BHI', k, 4 + len(b), r) + b); pr = pc('board-%s:guid-%s:-:key-%s' % (name, name, name))
    put(1, 1, field('PS3RECOMP', 12) + field(name) + struct.pack('>H', 0) + blob(b'1.1.8') + bytes([len(pr)]) + b''.join(x for _, x in pr) + b'\2' + bytes(k for k, _ in pr)); assert frame()[0] == 0x81
    put(0x40, 2, bytes(4)); put(0x46, 3, b'\1' + field(name))
    while True:
        k, b = frame()
        if k == 0xAC: print('%s: the server says %d' % (name, b[0])); break
        if k == 0x8F: print('refused', b.hex())
    c.close()
try:
    for n in ('Alfa', 'Bravo'): call(n)
    r = subprocess.run([a.replace('AT', '127.0.0.1:%d' % port) if a == 'AT' else a for a in sys.argv[3:]]).returncode
finally: p.terminate(); p.wait(); log.close()
print('the server\'s log:\n' + open(os.path.join(TOP, 'log.txt')).read()[-1500:]); sys.exit(r)
