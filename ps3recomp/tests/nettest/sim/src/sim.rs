// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! Houses with a router and an internet line each, in one process.
//!
//! A player (PS3_NET_VIA) sends every datagram of his game socket to the port of his house here, with the address it was
//! meant for in front (ip [4] | port u16); what he gets has the address it came from in front. In between stand his
//! router, the two lines and the other router. Between houses nothing touches a real network. The server is a real
//! program: for each outside port that talks to it there is a real socket on the house's own address (127.0.1.n), so it
//! sees the houses as it would see real ones. Its TCP connection runs through here too (the house's `tcp` port), with the
//! same delay and the same cuts. When it breaks (a new address outside, a router that starts anew, a line dead for long), it
//! breaks for the player; the server hears nothing of it, as in real life.
use crate::win;
use std::collections::{BinaryHeap, HashMap, VecDeque};
use std::fmt::Write as _;
use std::io::{Read, Write};
use std::net::{Ipv4Addr, Shutdown, SocketAddr, SocketAddrV4, TcpListener, TcpStream, UdpSocket};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{mpsc, Arc, Mutex, MutexGuard, OnceLock};
use std::time::Duration;

/// An address and a port.
pub type Ep = (Ipv4Addr, u16);
const NOBODY: Ipv4Addr = Ipv4Addr::new(127, 9, 9, 9);          // the attacker's address
const FOR_EVER: i64 = i64::MAX / 4;
const GIVE_UP: f64 = 12000.0;                                   // ms without an answer after which the player's Windows ends a connection (TCP_MAXRT in np_vlan.c)

fn hz() -> i64 { static F: OnceLock<i64> = OnceLock::new(); *F.get_or_init(win::ticks_a_second) }
fn now() -> i64 { win::ticks() }
fn ms(v: f64) -> i64 { (v * hz() as f64 / 1000.0) as i64 }
fn run(f: impl FnOnce() + Send + 'static) { let _ = std::thread::Builder::new().stack_size(128 * 1024).spawn(f); }

pub struct Rng(pub u64);
impl Rng {
    fn next(&mut self) -> u64 { self.0 = self.0.wrapping_add(0x9E37_79B9_7F4A_7C15); let mut z = self.0; z = (z ^ (z >> 30)).wrapping_mul(0xBF58_476D_1CE4_E5B9); z = (z ^ (z >> 27)).wrapping_mul(0x94D0_49BB_1331_11EB); z ^ (z >> 31) }
    fn f(&mut self) -> f64 { (self.next() >> 11) as f64 / (1u64 << 53) as f64 }
    fn port(&mut self) -> u16 { 20000 + (self.next() % 29000) as u16 }      // below the ports Windows hands out by itself
}

#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Kind {
    Open,   // no router: everybody reaches the PC
    Full,   // one outside port for all; everybody may use it
    Addr,   // one outside port for all; only addresses the PC has sent to may use it
    Port,   // one outside port for all; only address and port the PC has sent to
    Sym,    // an outside port of its own for everybody the PC sends to, for him alone
}

/// An internet line. Times in clock ticks.
#[derive(Clone, Default)]
struct Line {
    delay: i64, jitter: i64,             // one way; the jitter adds between nothing and twice itself
    lose: [f64; 2], burst: i64,          // share lost on the way up and down; with `burst` it comes in bad times of that length on average
    reorder: f64, late: i64,             // share that is held back, by how much
    dup: f64, corrupt: f64,
    kbit: i64, queue: i64, free: i64,    // upload rate, how long its queue may get, until when it is busy
    bad: [(bool, i64); 2],
}
impl Line {
    fn lost(&mut self, dir: usize, t: i64, r: &mut Rng) -> bool {
        let p = self.lose[dir];
        if p <= 0.0 { return false; }
        if self.burst == 0 || p >= 1.0 { return r.f() < p; }
        let (bad, until) = &mut self.bad[dir];
        while t >= *until {
            if *until == 0 { *until = t; *bad = r.f() < p; } else { *bad = !*bad; }
            let mean = self.burst as f64 * if *bad { 1.0 } else { (1.0 - p) / p };
            *until += (-mean * (1.0 - r.f()).ln()).max(1.0) as i64;
        }
        *bad
    }
    fn trip(&self, r: &mut Rng) -> i64 { self.delay + (2.0 * self.jitter as f64 * r.f()) as i64 }
}

/// What the router remembers of one inside socket (a symmetric one: per destination).
struct Map { inside: SocketAddr, to: Option<Ep>, out: u16, used: i64, sent: HashMap<Ep, i64>, server_as: Ep, sock: Option<Arc<UdpSocket>>, open: Arc<AtomicBool> }
impl Drop for Map { fn drop(&mut self) { self.open.store(false, Ordering::Relaxed); } }

/// What came in through a door that works inwards only, as Linux keeps it (conntrack behind a DNAT rule): what the PC answers
/// goes out through the door again. If the PC has sent to that address before, the router already knows the pair by another
/// outside port; then it shows the PC a changed port, so that it can tell the two apart.
struct Flow { pc: SocketAddr, real: Ep, shown: Ep, used: i64 }

macro_rules! counts { ($($n:ident)*) => { #[allow(non_camel_case_types)] #[derive(Clone, Copy)] enum C { $($n),* } const NAMES: &[&str] = &[$(stringify!($n)),*]; } }
counts! { out got lost_up lost_down queue_full filtered walled nowhere stray dead probes to_server_other odd to_attacker inside hairpin }

struct House {
    ip: Ipv4Addr, kind: Kind,
    door: Option<i32>, door_in_only: bool,      // every PC of the house has a door: outside port = its own port + this
    same: bool, hairpin: bool, timeout: i64,
    apart: bool,                                // its PCs cannot see each other: many homes behind one provider's router, a guest network
    wall: bool, asked: HashMap<(SocketAddr, Ep), i64>,      // Windows' own firewall without a rule for the game: in comes only what answers something the PC has sent
    line: Line, dead: i64,                      // the line is dead until then
    via: Arc<UdpSocket>, via_port: u16, tcp_port: u16,
    maps: Vec<Map>, flows: Vec<Flow>, pcs: Vec<SocketAddr>,
    socks: HashMap<Ep, (Arc<UdpSocket>, Arc<AtomicBool>)>,      // the real sockets behind outside ports; true: some entry in `maps` uses it
    tcps: Vec<Arc<AtomicBool>>,                 // the connections to the server: true = lost, what comes from this side now is not known there any more
    n: [u64; NAMES.len()], largest: usize, recent: VecDeque<Vec<u8>>,
}
impl House {
    /// The router knows nothing any more of what went out and came in.
    fn forget(&mut self) { self.maps.clear(); self.flows.clear(); for t in self.tcps.drain(..) { t.store(true, Ordering::Relaxed); } }

    /// Windows' firewall on the PC `pc` lets in what comes from there. It forgets after 60 s.
    fn past_wall(&self, pc: SocketAddr, from: Ep, t: i64) -> bool { !self.wall || self.asked.get(&(pc, from)).is_some_and(|s| t - s <= 60 * hz()) }

    fn door_of(&self, pc: SocketAddr) -> Option<u16> { self.door.map(|d| (pc.port() as i32 + d) as u16) }

    /// The router's entry for what `inside` sends to `to`, made if there is none.
    fn map(&mut self, inside: SocketAddr, to: Ep, t: i64, r: &mut Rng) -> usize {
        // a door works both ways (RFC 6887, 11): what leaves from that port of the PC leaves from the door's port
        let door = self.door_of(inside).filter(|_| !self.door_in_only);
        let key = (self.kind == Kind::Sym && door.is_none()).then_some(to);
        let old = self.maps.iter().position(|m| m.inside == inside && m.to == key);
        if let Some(i) = old {
            if t - self.maps[i].used <= self.timeout { self.maps[i].used = t; return i; }
            self.maps.swap_remove(i);
        }
        let mut out = match (door, self.kind) { (Some(d), _) => d, (_, Kind::Open) => inside.port(), (_, Kind::Sym) => r.port(), _ if self.same => inside.port(), _ => r.port() };
        while self.maps.iter().any(|m| m.out == out) { out = r.port(); }
        self.maps.push(Map { inside, to: key, out, used: t, sent: HashMap::new(), server_as: to, sock: None, open: Arc::new(AtomicBool::new(true)) });
        self.maps.len() - 1
    }

    /// Who gets what arrives at the router from outside, and from whom it seems to come.
    fn lets_in(&mut self, from: Ep, port: u16, t: i64, r: &mut Rng) -> Option<(SocketAddr, Ep)> {
        if let Some(d) = self.door { if let Some(&pc) = self.pcs.iter().find(|p| p.port() as i32 + d == port as i32) {
            if !self.door_in_only { return Some((pc, from)); }
            let (maps, limit) = (&self.maps, self.timeout);
            self.flows.retain(|f| t - f.used <= limit);
            let i = self.flows.iter().position(|f| f.pc == pc && f.real == from).unwrap_or_else(|| {
                let known = maps.iter().any(|m| m.inside == pc && m.sent.get(&from).is_some_and(|s| t - s <= limit));
                self.flows.push(Flow { pc, real: from, shown: if known { (from.0, r.port()) } else { from }, used: t });
                self.flows.len() - 1
            });
            self.flows[i].used = t;
            return Some((pc, self.flows[i].shown));
        } }
        if self.kind == Kind::Open { return self.pcs.iter().find(|p| p.port() == port).map(|p| (*p, from)); }
        self.maps.iter().find(|m| m.out == port && t - m.used <= self.timeout && match self.kind {
            Kind::Addr => m.sent.iter().any(|(a, s)| a.0 == from.0 && t - s <= self.timeout),
            Kind::Port | Kind::Sym => m.sent.get(&from).is_some_and(|s| t - s <= self.timeout),
            _ => true,
        }).map(|m| (m.inside, from))
    }
}

enum What { Arrive { house: u16, from: Ep, to: Ep }, Server(Arc<UdpSocket>) }
struct Event { due: i64, n: u64, came: i64, what: What, b: Vec<u8> }
impl PartialEq for Event { fn eq(&self, o: &Self) -> bool { self.n == o.n } }
impl Eq for Event {}
impl PartialOrd for Event { fn partial_cmp(&self, o: &Self) -> Option<std::cmp::Ordering> { Some(self.cmp(o)) } }
impl Ord for Event { fn cmp(&self, o: &Self) -> std::cmp::Ordering { (o.due, o.n).cmp(&(self.due, self.n)) } }      // the heap gives the greatest first: the earliest

struct Out { sock: Arc<UdpSocket>, to: SocketAddr, b: Vec<u8>, skip: usize, came: i64 }

struct State {
    server: Ep, line: Line, dead: i64,          // the server's line; as a house it is number 0
    houses: HashMap<u16, House>, at: HashMap<Ipv4Addr, u16>,
    heap: BinaryHeap<Event>, n: u64,
    last: HashMap<(u16, u16), i64>, pairs: HashMap<(u16, u16), (u64, u64)>,
    r: Rng, base: u16, swept: i64, record: bool,
    stall: i64,                                 // the longest time our clock did not get the processor: the PC was busy, what is measured then says nothing
}
impl State {
    /// When a packet from house `a` gets to `b`: jitter does not turn the order around, `reorder` does.
    fn due(&mut self, a: u16, b: u16, mut t: i64) -> i64 {
        let (r, mut held) = (&mut self.r, 0);
        for l in [a, b] {
            let l = if l == 0 { &self.line } else { &self.houses[&l].line };
            t += l.trip(r);
            if l.reorder > 0.0 && r.f() < l.reorder { held += l.late; }
        }
        let last = self.last.entry((a, b)).or_insert(0);
        t = t.max(*last);
        if held == 0 { *last = t; }
        t + held
    }
}

pub struct Sim { st: Mutex<State>, trace: Mutex<Vec<[i64; 5]>>, tracing: AtomicBool, stop: AtomicBool }

/// The players' packets carry "NTq1", kind u8, window u8, from u16, to u16, flags u16, number u32 (little-endian): found again here for the trace.
fn mark(b: &[u8]) -> Option<[i64; 3]> {
    let i = b[..b.len().min(80)].windows(4).position(|w| w == b"NTq1")?;
    let g = |o: usize| b.get(i + o..i + o + 2).map(|x| u16::from_le_bytes([x[0], x[1]]) as i64);
    if b[i + 4] != b'G' { return None; }
    Some([g(6)?, g(8)?, g(12)? | g(14)? << 16])
}
fn private(a: Ipv4Addr) -> bool { a.is_private() || a.is_link_local() || a == Ipv4Addr::LOCALHOST }
fn v4(a: Ep) -> SocketAddr { SocketAddr::V4(SocketAddrV4::new(a.0, a.1)) }

impl Sim {
    pub fn new() -> Arc<Self> {
        win::setup();
        let st = State { server: (Ipv4Addr::LOCALHOST, 36100), line: Line::default(), dead: 0, houses: HashMap::new(), at: HashMap::new(), heap: BinaryHeap::new(), n: 0,
            last: HashMap::new(), pairs: HashMap::new(), r: Rng(1), base: 0, swept: 0, record: false, stall: 0 };
        let s = Arc::new(Self { st: Mutex::new(st), trace: Mutex::new(vec![]), tracing: AtomicBool::new(false), stop: AtomicBool::new(false) });
        let me = s.clone();
        run(move || me.clock());
        s
    }
    fn st(&self) -> MutexGuard<'_, State> { self.st.lock().unwrap_or_else(|e| e.into_inner()) }
    #[cfg(test)]
    pub fn end(&self) { self.stop.store(true, Ordering::Relaxed); }

    fn send(&self, x: Out) {
        if self.tracing.load(Ordering::Relaxed) {
            if let Some(m) = mark(&x.b) { let t = now(); self.trace.lock().unwrap().push([m[0], m[1], m[2], x.came, t]); }
        }
        let _ = x.sock.send_to(&x.b[x.skip..], x.to);
    }

    /// Now, or when it is due.
    fn at(&self, mut st: MutexGuard<State>, due: i64, came: i64, what: What, b: Vec<u8>) {
        st.n += 1;
        let e = Event { due, n: st.n, came, what, b };
        if due > came { st.heap.push(e); return; }
        let o = self.happens(&mut st, e);
        drop(st);
        if let Some(o) = o { self.send(o); }
    }

    fn happens(&self, st: &mut State, e: Event) -> Option<Out> {
        let (t, server) = (now(), st.server);
        let mut b = e.b;
        match e.what {
            What::Server(sock) => { if st.dead > t { return None; } Some(Out { sock, to: v4(server), b, skip: 6, came: e.came }) }
            What::Arrive { house, from, to } => {
                let h = st.houses.get_mut(&house)?;
                if h.dead > t { h.n[C::dead as usize] += 1; return None; }
                if h.line.lost(1, t, &mut st.r) { h.n[C::lost_down as usize] += 1; return None; }
                let Some((pc, mut shown)) = (if h.ip == to.0 { h.lets_in(from, to.1, t, &mut st.r) } else { None }) else { h.n[C::filtered as usize] += 1; return None };
                if from == server { shown = h.maps.iter().find(|m| m.out == to.1).map_or(from, |m| m.server_as); }
                if !h.past_wall(pc, shown, t) { h.n[C::walled as usize] += 1; return None; }
                h.n[C::got as usize] += 1;
                b[..4].copy_from_slice(&shown.0.octets());
                b[4..6].copy_from_slice(&shown.1.to_be_bytes());
                if st.record && from != server { if h.recent.len() >= 512 { h.recent.pop_front(); } h.recent.push_back(b.clone()); }
                Some(Out { sock: h.via.clone(), to: pc, b, skip: 0, came: e.came })
            }
        }
    }

    /// What a PC of house `n` sends: 6 bytes say where to.
    fn from_pc(self: &Arc<Self>, n: u16, pc: SocketAddr, mut b: Vec<u8>) {
        let t = now();
        let mut g = self.st();
        let st = &mut *g;
        let Some(h) = st.houses.get_mut(&n) else { return };
        if b.len() < 6 { return; }
        let mut to: Ep = (Ipv4Addr::new(b[0], b[1], b[2], b[3]), u16::from_be_bytes([b[4], b[5]]));
        if !h.pcs.contains(&pc) { h.pcs.push(pc); }
        h.n[C::out as usize] += 1;
        h.largest = h.largest.max(b.len() - 6);
        if h.wall { h.asked.insert((pc, to), t); }
        let as_named = to;
        let to_server = to == st.server || to == (Ipv4Addr::LOCALHOST, h.tcp_port);
        if to_server {
            to = st.server;
            let c = match b.get(6..11) { Some(b"PSNR\x01") => C::probes, _ => C::to_server_other };
            h.n[c as usize] += 1;
        } else if h.apart && private(to.0) {
            h.n[C::nowhere as usize] += 1;
            return;
        } else if private(to.0) || (!h.apart && to.0 == h.ip && h.pcs.iter().any(|p| p.port() == to.1)) {
            // inside the house: no router, no line
            let Some(other) = h.pcs.iter().find(|p| p.port() == to.1).copied() else { h.n[C::stray as usize] += 1; return };
            if !h.past_wall(other, (to.0, pc.port()), t) { h.n[C::walled as usize] += 1; return; }
            h.n[C::inside as usize] += 1;
            b[4..6].copy_from_slice(&pc.port().to_be_bytes());
            let o = Out { sock: h.via.clone(), to: other, b, skip: 0, came: t };
            let p = st.pairs.entry((n, n)).or_default();
            p.0 += 1;
            p.1 += o.b.len() as u64 - 6;
            drop(g);
            return self.send(o);
        } else {
            // the port 4 bytes of any packet between players start with 0xCA (SPEC.md)
            if b.get(6) != Some(&0xCA) || b.len() < 6 + 16 { h.n[C::odd as usize] += 1; }
            if to.0 == NOBODY { h.n[C::to_attacker as usize] += 1; return; }
        }
        if h.dead > t { h.n[C::dead as usize] += 1; return; }
        let answer = h.flows.iter_mut().find(|f| f.pc == pc && f.shown == to && t - f.used <= h.timeout);
        let (me, sock) = if let Some(f) = answer {
            f.used = t;
            to = f.real;
            ((h.ip, (pc.port() as i32 + h.door.unwrap_or(0)) as u16), None)
        } else {
            let i = h.map(pc, to, t, &mut st.r);
            h.maps[i].sent.insert(to, t);
            if to_server {
                h.maps[i].server_as = as_named;
                if h.maps[i].sock.is_none() && !self.outside(n, h, i, &mut st.r) { return; }
            }
            ((h.ip, h.maps[i].out), h.maps[i].sock.clone())
        };
        if to.0 == h.ip {
            if !h.hairpin { h.n[C::nowhere as usize] += 1; return; }
            h.n[C::hairpin as usize] += 1;
            return self.at(g, t, t, What::Arrive { house: n, from: me, to }, b);
        }
        let mut leaves = t;
        if h.line.kbit > 0 {
            leaves = leaves.max(h.line.free);
            if leaves - t > h.line.queue { h.n[C::queue_full as usize] += 1; return; }
            leaves += (b.len() as i64 - 6 + 46) * 8 * hz() / (h.line.kbit * 1000);      // 46: IP, UDP, Ethernet
            h.line.free = leaves;
        }
        if h.line.lost(0, t, &mut st.r) { h.n[C::lost_up as usize] += 1; return; }
        let (dup, corrupt) = (h.line.dup, h.line.corrupt);
        if to_server {
            if st.line.lost(1, t, &mut st.r) { return; }
            let due = st.due(n, 0, leaves);
            return self.at(g, due, t, What::Server(sock.unwrap()), b);
        }
        let Some(&other) = st.at.get(&to.0) else { h.n[C::nowhere as usize] += 1; return };
        let p = st.pairs.entry((n, other)).or_default();
        p.0 += 1;
        p.1 += b.len() as u64 - 6;
        if corrupt > 0.0 && b.len() > 6 && st.r.f() < corrupt { let i = 6 + st.r.next() as usize % (b.len() - 6); b[i] ^= 1 << (st.r.next() % 8); }
        let due = st.due(n, other, leaves);
        if dup > 0.0 && st.r.f() < dup {
            let again = due + ms(20.0 * st.r.f());
            st.n += 1;
            let e = Event { due: again, n: st.n, came: t, what: What::Arrive { house: other, from: me, to }, b: b.clone() };
            st.heap.push(e);
        }
        self.at(g, due, t, What::Arrive { house: other, from: me, to }, b);
    }

    /// The real socket for an outside port, through which the server sees the house.
    fn outside(self: &Arc<Self>, n: u16, h: &mut House, i: usize, r: &mut Rng) -> bool {
        for _ in 0..50 {
            let at = (h.ip, h.maps[i].out);
            if let Some((s, open)) = h.socks.get(&at) {      // the router has forgotten the port and hands it out again: a door has always the same
                open.store(true, Ordering::Relaxed);
                h.maps[i].sock = Some(s.clone());
                h.maps[i].open = open.clone();
                return true;
            }
            let Ok(s) = UdpSocket::bind(at) else {
                eprintln!("[natsim] house {n}: {}:{} is taken, another port", at.0, at.1);
                h.maps[i].out = r.port();
                continue;
            };
            win::tune(&s);
            let _ = s.set_read_timeout(Some(Duration::from_millis(400)));
            let (s, open, me) = (Arc::new(s), h.maps[i].open.clone(), self.clone());
            h.maps[i].sock = Some(s.clone());
            h.socks.insert(at, (s.clone(), open.clone()));
            run(move || {
                win::thread_priority(2);
                let mut b = vec![0u8; 65536];
                while !me.stop.load(Ordering::Relaxed) {
                    if let Ok((k, SocketAddr::V4(from))) = s.recv_from(&mut b[6..]) { me.from_server(n, at, *from.ip(), from.port(), b[..k + 6].to_vec()); }
                    if open.load(Ordering::Relaxed) { continue; }
                    // nobody uses it now, no packet waits for it (this thread and the table have it), and nobody can take it while we hold the lock
                    let mut st = me.st();
                    if open.load(Ordering::Relaxed) || Arc::strong_count(&s) > 2 { continue; }
                    if let Some(h) = st.houses.get_mut(&n) { h.socks.remove(&at); }
                    drop(s);
                    return;
                }
            });
            return true;
        }
        false
    }

    fn from_server(&self, n: u16, to: Ep, from: Ipv4Addr, port: u16, b: Vec<u8>) {
        let t = now();
        let mut st = self.st();
        if port != st.server.1 || !from.is_loopback() || st.dead > t { return; }
        { let s = &mut *st; if s.line.lost(0, t, &mut s.r) { return; } }
        let (due, server) = (st.due(0, n, t), st.server);
        self.at(st, due, t, What::Arrive { house: n, from: server, to }, b);
    }

    /// Sends what is due. The timer is right to about half a millisecond; so what is due in the next quarter goes at once, and the delays are right on average. (Spinning would be more exact, but takes a whole
    /// processor away from the players, before everything else on this PC.)
    fn clock(&self) {
        win::thread_priority(15);
        let (mut before, nap) = (now(), win::Nap::new());
        while !self.stop.load(Ordering::Relaxed) {
            let t = now();
            let gap = t - std::mem::replace(&mut before, t);
            let mut go = vec![];
            let next = {
                let mut st = self.st();
                st.stall = st.stall.max(gap);
                while st.heap.peek().is_some_and(|e| e.due <= t + ms(0.25)) { let e = st.heap.pop().unwrap(); if let Some(o) = self.happens(&mut st, e) { go.push(o); } }
                if t - st.swept > hz() {
                    st.swept = t;
                    for h in st.houses.values_mut() { let limit = h.timeout; h.maps.retain(|m| t - m.used <= limit); for m in &mut h.maps { m.sent.retain(|_, s| t - *s <= limit); } h.asked.retain(|_, s| t - *s <= 60 * hz()); }
                }
                st.heap.peek().map_or(t + hz(), |e| e.due)
            };
            for o in go { self.send(o); }
            let left = (next - now()) as f64 * 1000.0 / hz() as f64;
            if left > 0.25 { nap.nap((left - 0.2).min(1.0)); }                                      // 1 ms at most: something may have come that goes out sooner
        }
    }

    // ---- the connection to the server ------------------------------------------------------------------------------

    fn is_dead(&self, n: u16) -> bool { let (t, st) = (now(), self.st()); st.dead > t || st.houses.get(&n).is_none_or(|h| h.dead > t) }

    fn carry(self: Arc<Self>, n: u16, mut c: TcpStream) {
        let _ = c.set_nodelay(true);
        // over a dead line nobody gets there: Windows knocks again after 1, 3, 7, 15 s, unless the program gives up before
        let (mut said, t0, mut again) = (vec![], now(), 0.0);
        let _ = c.set_nonblocking(true);
        while !self.stop.load(Ordering::Relaxed) {
            if now() - t0 >= ms(again) { if !self.is_dead(n) { break; } again = again * 2.0 + 1000.0; }
            let mut b = [0u8; 2048];
            match c.read(&mut b) { Ok(0) => return, Ok(k) => said.extend(&b[..k]), Err(e) if e.kind() == std::io::ErrorKind::WouldBlock => std::thread::sleep(Duration::from_millis(20)), Err(_) => return }
        }
        let _ = c.set_nonblocking(false);
        let (ip, server, trip) = { let st = self.st(); let Some(h) = st.houses.get(&n) else { return }; (h.ip, st.server, h.line.delay + st.line.delay) };
        let Ok(s) = win::connect_from(ip, server) else { return };                      // no server there: the connection ends
        let _ = s.set_nodelay(true);
        let lost = Arc::new(AtomicBool::new(false));
        { let mut st = self.st(); let Some(h) = st.houses.get_mut(&n) else { return }; h.tcps.retain(|t| Arc::strong_count(t) > 1); h.tcps.push(lost.clone()); }
        let (Ok(c2), Ok(s2)) = (c.try_clone(), s.try_clone()) else { return };
        let (a, b, l, first) = (self.clone(), self.clone(), lost.clone(), now() + 3 * trip);             // the connection itself takes a trip there and back, then the first bytes go
        run(move || a.pump(n, c, s, l, true, first, said));
        run(move || b.pump(n, s2, c2, lost, false, 0, vec![]));
    }
    /// One direction; `up`: from the player to the server.
    fn pump(self: Arc<Self>, n: u16, mut from: TcpStream, mut to: TcpStream, lost: Arc<AtomicBool>, up: bool, mut last: i64, said: Vec<u8>) {
        let (tx, rx) = mpsc::channel::<(i64, Vec<u8>)>();
        if !said.is_empty() { let _ = tx.send((last, said)); }
        let (me, broken, player) = (self.clone(), lost.clone(), if up { from.try_clone() } else { to.try_clone() });
        let end = move || { if let Ok(p) = &player { let _ = p.shutdown(Shutdown::Both); } };
        run(move || {
            for (mut due, b) in rx {
                let mut since = None;
                loop {      // not before its time, and not while a line is dead: TCP sends it again a moment after that
                    let t = now();
                    if me.is_dead(n) {
                        due = due.max(t + ms(200.0));
                        if up && t - *since.get_or_insert(t) > ms(GIVE_UP) { broken.store(true, Ordering::Relaxed); return end(); }
                    } else if t >= due { break; }
                    if me.stop.load(Ordering::Relaxed) { return; }
                    std::thread::sleep(Duration::from_nanos(((due - t).clamp(ms(0.2), ms(5.0)) as f64 * 1e9 / hz() as f64) as u64));
                }
                if broken.load(Ordering::Relaxed) { if up { end(); } return; }          // "no such connection here", says the server's PC
                if b.is_empty() || to.write_all(&b).is_err() { break; }
            }
            if !broken.load(Ordering::Relaxed) { let _ = to.shutdown(Shutdown::Both); }
        });
        let mut b = [0u8; 16384];
        loop {
            let k = from.read(&mut b).unwrap_or(0);
            let trip = { let mut g = self.st(); let st = &mut *g; st.houses.get(&n).map_or(0, |h| h.line.trip(&mut st.r)) + st.line.trip(&mut st.r) };
            last = last.max(now() + trip);
            // a lost connection stays open on the server's side: it says what it wants, nobody hears it, and it finds out in its own time
            if k == 0 || (tx.send((last, b[..k].to_vec())).is_err() && !lost.load(Ordering::Relaxed)) { let _ = tx.send((last, vec![])); return; }
        }
    }

    // ---- commands --------------------------------------------------------------------------------------------------

    pub fn command(self: &Arc<Self>, line: &str) -> Result<String, String> {
        let w: Vec<&str> = line.split_whitespace().collect();
        let num = |i: usize| -> Result<u16, String> { w.get(i).and_then(|x| x.parse().ok()).ok_or_else(|| format!("which house? {line}")) };
        let time = |i: usize| w.get(i).and_then(|x| x.parse::<f64>().ok());
        match w[..] {
            ["server", at, ref more @ ..] => {
                let a: SocketAddrV4 = at.parse().map_err(|_| format!("not an address: {at}"))?;
                let mut st = self.st();
                st.server = (*a.ip(), a.port());
                let mut l = st.line.clone();
                for k in more { if !line_key(&mut l, k)? { return Err(format!("unknown: {k}")); } }
                st.line = l;
                Ok(String::new())
            }
            ["base", p] => { self.st().base = p.parse().map_err(|_| "a port")?; Ok(String::new()) }
            ["seed", s] => { self.st().r = Rng(s.parse().map_err(|_| "a number")?); Ok(String::new()) }
            ["house", _, ref more @ ..] => self.house(num(1)?, more),
            // the line of a house (0: of the server) is dead for a while, for ever, not any more
            ["cut", _, _] | ["gone", _] | ["back", _] => {
                let (n, t) = (num(1)?, now());
                let until = match w[0] { "cut" => t + ms(time(2).ok_or("how many ms?")?), "gone" => FOR_EVER, _ => 0 };
                let mut st = self.st();
                if n == 0 { st.dead = until; } else { st.houses.get_mut(&n).ok_or("no such house")?.dead = until; }
                Ok(String::new())
            }
            // the router forgets everything it knew, and does not hand out the same ports again
            ["newport", _] => { let mut st = self.st(); let h = st.houses.get_mut(&num(1)?).ok_or("no such house")?; h.forget(); h.same = false; Ok(String::new()) }
            // the provider gives the house another address
            ["newip", _] => {
                let n = num(1)?;
                let mut st = self.st();
                let h = st.houses.get_mut(&n).ok_or("no such house")?;
                let o = h.ip.octets();
                let (old, ip) = (h.ip, Ipv4Addr::new(127, 0, o[2] + 20, o[3]));
                h.ip = ip;
                h.forget();
                st.at.remove(&old);
                st.at.insert(ip, n);
                Ok(format!("address {ip}"))
            }
            // somebody who knows the address of a player sends packets he has overheard, the same with another number, and rubbish
            ["record", v] => { self.st().record = v == "1"; Ok(String::new()) }
            ["attack", _, count] => {
                let count: usize = count.parse().map_err(|_| "how many?")?;
                let mut g = self.st();
                let st = &mut *g;
                let h = st.houses.get_mut(&num(1)?).ok_or("no such house")?;
                let (sock, pcs, old) = (h.via.clone(), h.pcs.clone(), h.recent.iter().cloned().collect::<Vec<_>>());
                let mut go = vec![];
                for i in 0..count {
                    let mut b = if i % 3 < 2 && !old.is_empty() { old[st.r.next() as usize % old.len()].clone() } else {
                        let mut b: Vec<u8> = (0..6 + st.r.next() as usize % 200).map(|_| st.r.next() as u8).collect();
                        if b.len() > 7 && i % 2 == 1 { b[6] = 0xCA; b[7] %= 8; }
                        b
                    };
                    if i % 3 == 1 && b.len() >= 22 && b[6] == 0xCA {      // kind u8 | sender u16 | number u32 behind the magic: a number not seen yet
                        let no = u32::from_be_bytes([b[10], b[11], b[12], b[13]]).wrapping_add(200 + st.r.next() as u32 % 500);
                        b[10..14].copy_from_slice(&no.to_be_bytes());
                    }
                    b[..4].copy_from_slice(&NOBODY.octets());
                    b[4..6].copy_from_slice(&666u16.to_be_bytes());
                    go.push(b);
                }
                drop(g);
                for b in &go { for p in &pcs { let _ = sock.send_to(b, p); } }
                Ok(format!("{} of them overheard, half of these with a new number", if old.is_empty() { 0 } else { count * 2 / 3 }))
            }
            ["trace", "on"] => { self.trace.lock().unwrap().clear(); self.tracing.store(true, Ordering::Relaxed); Ok(String::new()) }
            // from, to, number, when it came, when it went on (clock ticks)
            ["trace", ..] => {
                self.tracing.store(false, Ordering::Relaxed);
                let t = std::mem::take(&mut *self.trace.lock().unwrap());
                let text: String = t.iter().map(|x| format!("{} {} {} {} {}\n", x[0], x[1], x[2], x[3], x[4])).collect();
                let file = line.trim_start()[5..].trim();
                std::fs::write(file, text).map_err(|e| format!("{file}: {e}"))?;
                Ok(format!("{} packets", t.len()))
            }
            ["stat"] => Ok(self.stat()),
            ["reset"] => { let mut st = self.st(); st.pairs.clear(); st.stall = 0; for h in st.houses.values_mut() { h.n = [0; NAMES.len()]; h.largest = 0; } Ok(String::new()) }
            _ => Err(format!("unknown command: {line}")),
        }
    }

    fn house(self: &Arc<Self>, n: u16, more: &[&str]) -> Result<String, String> {
        if n == 0 || n > 5000 { return Err("houses have numbers from 1 to 5000".into()); }
        let mut st = self.st();
        if !st.houses.contains_key(&n) {
            let on = |p: u16| (Ipv4Addr::LOCALHOST, if p == 0 { 0 } else { p + n });
            let via = UdpSocket::bind(on(st.base)).map_err(|e| format!("via port: {e}"))?;
            let tcp = TcpListener::bind(on(st.base)).map_err(|e| format!("tcp port: {e}"))?;
            win::tune(&via);
            let _ = via.set_read_timeout(Some(Duration::from_millis(400)));
            let ip = Ipv4Addr::new(127, 0, 1 + ((n - 1) / 250) as u8, 1 + ((n - 1) % 250) as u8);
            let (via, via_port, tcp_port) = (Arc::new(via), 0, tcp.local_addr().unwrap().port());
            let mut h = House { ip, kind: Kind::Port, door: None, door_in_only: false, same: true, hairpin: false, timeout: ms(30000.0), apart: false, wall: false, asked: HashMap::new(), line: Line { late: ms(80.0), queue: ms(200.0), ..Default::default() }, dead: 0,
                via: via.clone(), via_port, tcp_port, maps: vec![], flows: vec![], pcs: vec![], socks: HashMap::new(), tcps: vec![], n: [0; NAMES.len()], largest: 0, recent: VecDeque::new() };
            h.via_port = via.local_addr().unwrap().port();
            st.at.insert(ip, n);
            st.houses.insert(n, h);
            let (me, me2) = (self.clone(), self.clone());
            run(move || {
                win::thread_priority(2);
                let mut b = vec![0u8; 65536];
                while !me.stop.load(Ordering::Relaxed) { if let Ok((k, a)) = via.recv_from(&mut b) { me.from_pc(n, a, b[..k].to_vec()); } }
            });
            run(move || for c in tcp.incoming().flatten() { if me2.stop.load(Ordering::Relaxed) { return; } let me = me2.clone(); run(move || me.carry(n, c)); });
        }
        let h = st.houses.get_mut(&n).unwrap();
        let flag = |v: &str| v == "1";
        for k in more {
            match k.split_once('=') {
                None => h.kind = match *k { "open" => Kind::Open, "full" => Kind::Full, "addr" => Kind::Addr, "port" => Kind::Port, "sym" => Kind::Sym, _ => return Err(format!("unknown kind of router: {k}")) },
                Some(("door", "no")) => h.door = None,
                Some(("door", "same")) => h.door = Some(0),
                Some(("door", v)) => h.door = Some(v.parse().map_err(|_| format!("door=no, same or +n, not {v}"))?),
                Some(("doorin", v)) => h.door_in_only = flag(v),
                Some(("ports", v)) => h.same = v == "same",
                Some(("hairpin", v)) => h.hairpin = flag(v),
                Some(("wall", v)) => h.wall = flag(v),
                Some(("apart", v)) => h.apart = flag(v),
                Some(("timeout", v)) => h.timeout = ms(1000.0 * v.parse::<f64>().map_err(|_| "timeout=seconds")?),
                Some(_) => if !line_key(&mut h.line, k)? { return Err(format!("unknown: {k}")); },
            }
        }
        Ok(format!("via 127.0.0.1:{} tcp 127.0.0.1:{} address {}", h.via_port, h.tcp_port, h.ip))
    }

    fn stat(&self) -> String {
        let st = self.st();
        let mut s = format!("{{\"stall\":{:.1},\"houses\":{{", st.stall as f64 * 1000.0 / hz() as f64);
        let mut all: Vec<_> = st.houses.iter().collect();
        all.sort_by_key(|(n, _)| **n);
        for (i, (n, h)) in all.iter().enumerate() {
            let _ = write!(s, "{}\"{n}\":{{\"largest\":{},\"maps\":{}", if i > 0 { "," } else { "" }, h.largest, h.maps.len());
            for (k, v) in NAMES.iter().zip(h.n) { if v > 0 { let _ = write!(s, ",\"{k}\":{v}"); } }
            s.push('}');
        }
        s += "},\"pairs\":[";
        let mut p: Vec<_> = st.pairs.iter().collect();
        p.sort();
        s += &p.iter().map(|((a, b), (n, l))| format!("[{a},{b},{n},{l}]")).collect::<Vec<_>>().join(",");
        s + "]}"
    }
}

/// `delay=20` and so on: ms, and per cent.
fn line_key(l: &mut Line, k: &str) -> Result<bool, String> {
    let (k, v) = k.split_once('=').ok_or_else(|| format!("unknown: {k}"))?;
    let v: f64 = v.trim_end_matches('%').parse().map_err(|_| format!("{k}={v}: not a number"))?;
    match k {
        "delay" => l.delay = ms(v), "jitter" => l.jitter = ms(v),
        "loss" => l.lose = [v / 100.0; 2], "up" => l.lose[0] = v / 100.0, "down" => l.lose[1] = v / 100.0,
        "burst" => { l.burst = ms(v); l.bad = Default::default(); }
        "reorder" => l.reorder = v / 100.0, "late" => l.late = ms(v),
        "dup" => l.dup = v / 100.0, "corrupt" => l.corrupt = v / 100.0,
        "kbit" => { l.kbit = v as i64; l.free = 0; } "queue" => l.queue = ms(v),
        _ => return Ok(false),
    }
    Ok(true)
}
