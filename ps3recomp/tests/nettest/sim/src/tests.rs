// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! The simulator against what the RFCs say of routers, with plain sockets.
use crate::sim::*;
use std::io::{Read, Write};
use std::net::*;
use std::sync::atomic::{AtomicU32, Ordering};
use std::sync::Arc;
use std::time::{Duration, Instant};

fn msec(v: u64) -> Duration { Duration::from_millis(v) }

/// How many TCP connections the server has seen end.
static OVER: AtomicU32 = AtomicU32::new(0);
/// A server that tells everybody how he looks from there, for TCP and UDP (there with what he put behind his question).
fn server(s: &Arc<Sim>) -> SocketAddr {
    let (t, a, u) = loop { let t = TcpListener::bind("127.0.0.1:0").unwrap(); let a = t.local_addr().unwrap(); if let Ok(u) = UdpSocket::bind(a) { break (t, a, u); } };
    std::thread::spawn(move || { let mut b = [0u8; 2000]; loop { if let Ok((n, SocketAddr::V4(f))) = u.recv_from(&mut b) { let mut o = f.ip().octets().to_vec(); o.extend(f.port().to_be_bytes()); o.extend(&b[n.min(5)..n]); let _ = u.send_to(&o, f); } } });
    std::thread::spawn(move || for mut c in t.incoming().flatten() { std::thread::spawn(move || { let me = c.peer_addr().unwrap().ip().to_string(); let mut b = [0u8; 100]; while let Ok(n) = c.read(&mut b) { if n == 0 || c.write_all(me.as_bytes()).is_err() { break; } } OVER.fetch_add(1, Ordering::SeqCst); }); });
    s.command(&format!("server {a}")).unwrap();
    a
}
struct Pc { u: UdpSocket, via: SocketAddr, tcp: SocketAddr, server: SocketAddr }
impl Pc {
    fn new(s: &Arc<Sim>, server: SocketAddr, house: &str) -> Self {
        let a = s.command(&format!("house {house}")).unwrap();
        let w: Vec<&str> = a.split(' ').collect();
        let u = UdpSocket::bind("127.0.0.1:0").unwrap();
        u.set_read_timeout(Some(msec(5))).unwrap();
        Self { u, via: w[1].parse().unwrap(), tcp: w[3].parse().unwrap(), server }
    }
    fn send(&self, to: SocketAddr, what: &[u8]) {
        let SocketAddr::V4(a) = to else { panic!() };
        let mut b = a.ip().octets().to_vec();
        b.extend(a.port().to_be_bytes());
        b.extend(what);
        self.u.send_to(&b, self.via).unwrap();
    }
    /// From another PC. What the server says is for `seen`: on a busy PC its answers can be late.
    fn get(&self) -> Option<(SocketAddr, Vec<u8>)> { self.any().filter(|x| x.0 != self.server) }
    fn any(&self) -> Option<(SocketAddr, Vec<u8>)> {
        let mut b = [0u8; 2100];
        let n = self.u.recv(&mut b).ok()?;
        Some((SocketAddr::from(([b[0], b[1], b[2], b[3]], u16::from_be_bytes([b[4], b[5]]))), b[6..n].to_vec()))
    }
    fn get_in(&self, t: Duration) -> Option<(SocketAddr, Vec<u8>)> { let t0 = Instant::now(); while t0.elapsed() < t { if let Some(x) = self.get() { return Some(x); } } None }
    /// How the server sees this PC.
    fn seen(&self) -> SocketAddr {
        static N: AtomicU32 = AtomicU32::new(0);
        for _ in 0..20 {
            let (n, t) = (N.fetch_add(1, Ordering::SeqCst).to_be_bytes(), Instant::now());
            self.send(self.server, &[&b"PSNR\x01"[..], &n].concat());
            while t.elapsed() < msec(300) { if let Some((_, b)) = self.any().filter(|(f, b)| *f == self.server && b[6..] == n) { return SocketAddr::from(([b[0], b[1], b[2], b[3]], u16::from_be_bytes([b[4], b[5]]))); } }
        }
        panic!("the server does not answer")
    }
    fn port(&self) -> u16 { self.u.local_addr().unwrap().port() }
}

/// Both knock at every address they know of the other, and at those knocks come from. True: both got an answer.
fn meet(a: Pc, b: Pc, a_door: Option<SocketAddr>, b_door: Option<SocketAddr>) -> bool {
    let (sa, sb) = (a.seen(), b.seen());
    let side = |me: Pc, mut to: Vec<SocketAddr>| std::thread::spawn(move || {
        let (t0, mut next, mut up) = (Instant::now(), Duration::ZERO, false);
        while t0.elapsed() < msec(1200) {
            if t0.elapsed() >= next { next += msec(100); for x in &to { me.send(*x, &[&[0xCA, b'?'][..], &[0; 20]].concat()); } }
            let Some((from, what)) = me.get() else { continue };
            if !to.contains(&from) { to.push(from); }
            if what[1] == b'?' { me.send(from, &[&[0xCA, b'!'][..], &[0; 20]].concat()); } else { up = true; }
        }
        up
    });
    let list = |x: SocketAddr, d: Option<SocketAddr>| { let mut v = vec![x]; v.extend(d); v };
    let (x, y) = (side(a, list(sb, b_door)), side(b, list(sa, a_door)));
    let (x, y) = (x.join().unwrap(), y.join().unwrap());
    x && y
}

#[test]
fn who_reaches_whom() {
    let s = Sim::new();
    let srv = server(&s);
    let kinds = ["open", "full", "addr", "port", "sym", "full door=same", "addr door=same", "port door=same", "sym door=same", "sym door=+7", "sym door=same doorin=1", "port door=+7 doorin=1", "port ports=random", "port ports=random door=same"];
    let mut all = vec![];
    let mut n = 0;
    for (i, x) in kinds.iter().enumerate() {
        for y in &kinds[i..] {
            n += 2;
            let (a, b) = (Pc::new(&s, srv, &format!("{} {x}", n - 1)), Pc::new(&s, srv, &format!("{n} {y}")));
            let door = |p: &Pc, k: &str, n: u16| k.contains("door").then(|| SocketAddr::from(([127, 0, 1 + ((n - 1) / 250) as u8, 1 + ((n - 1) % 250) as u8], p.port() + if k.contains('+') { 7 } else { 0 })));
            let (da, db) = (door(&a, x, n - 1), door(&b, y, n));
            // RFC 5128 / 4787: two strict routers, one of them symmetric, need a door on one side
            let strict = |k: &str| k.starts_with("port") || k.starts_with("sym");
            let good = x.contains("door") || y.contains("door") || !(strict(x) && strict(y) && (x.starts_with("sym") || y.starts_with("sym")));
            all.push((x, y, good, std::thread::spawn(move || meet(a, b, da, db))));
        }
    }
    let wrong: Vec<String> = all.into_iter().filter_map(|(x, y, good, t)| { let r = t.join().unwrap(); (r != good).then(|| format!("{x} / {y}: {r}")) }).collect();
    assert!(wrong.is_empty(), "{wrong:#?}");
    s.end();
}

/// Windows' own firewall makes every PC as strict as the strictest router; a door does not help a symmetric one on the other side.
#[test]
fn behind_windows_firewall() {
    let s = Sim::new();
    let srv = server(&s);
    let kinds = ["open", "full", "addr", "port", "sym", "port door=same", "sym door=same"];
    let mut all = vec![];
    let mut n = 0;
    for (i, x) in kinds.iter().enumerate() {
        for y in &kinds[i..] {
            n += 2;
            let (a, b) = (Pc::new(&s, srv, &format!("{} {x} wall=1", n - 1)), Pc::new(&s, srv, &format!("{n} {y} wall=1")));
            let door = |p: &Pc, k: &str, n: u16| k.contains("door").then(|| SocketAddr::from(([127, 0, 1, n as u8], p.port())));
            let (da, db) = (door(&a, x, n - 1), door(&b, y, n));
            all.push((x, y, *x != "sym" && *y != "sym", std::thread::spawn(move || meet(a, b, da, db))));
        }
    }
    let wrong: Vec<String> = all.into_iter().filter_map(|(x, y, good, t)| { let r = t.join().unwrap(); (r != good).then(|| format!("{x} / {y}: {r}")) }).collect();
    assert!(wrong.is_empty(), "{wrong:#?}");
    s.end();
}

#[test]
fn delays_and_order() {
    let s = Sim::new();
    let srv = server(&s);
    let trip = |a: &str, b: &str, n: usize, gap: u64| {
        let (a, b) = (Pc::new(&s, srv, a), Pc::new(&s, srv, b));
        let (sa, sb) = (a.seen(), b.seen());
        b.send(sa, &[0xCA; 30]);
        std::thread::sleep(msec(30));
        let t0 = Instant::now();
        let h = std::thread::spawn(move || { let mut v: Vec<(u32, f64)> = vec![]; while let Some((f, w)) = b.get_in(msec(500)) { assert_eq!(f, sa); v.push((u32::from_le_bytes(w[1..5].try_into().unwrap()), (t0.elapsed().as_nanos() as f64 - f64::from_le_bytes(w[5..13].try_into().unwrap())) / 1e6)); } v });
        for i in 0..n as u32 { let mut m = vec![0xCA]; m.extend(i.to_le_bytes()); m.extend((t0.elapsed().as_nanos() as f64).to_le_bytes()); m.extend([0; 300]); a.send(sb, &m); std::thread::sleep(msec(gap)); }
        h.join().unwrap()
    };
    let say = |what: &str, v: &[(u32, f64)]| { let mut d: Vec<f64> = v.iter().map(|x| x.1).collect(); d.sort_by(|a, b| a.total_cmp(b)); let (lo, mid, hi) = (d[0], d[d.len() / 2], d[d.len() - 1]); println!("{what}: {} packets, {lo:.3} / {mid:.3} / {hi:.3} ms", v.len()); (lo, mid, hi) };
    // the clocks of the threads and Windows' loopback are in these numbers: about 0.1 ms
    let (_, mid, _) = say("no delay", &trip("1 full", "2 full", 300, 2));
    assert!(mid < 0.5);
    let v = trip("3 full delay=20", "4 port delay=30", 300, 3);
    let (lo, mid, _) = say("20 + 30 ms", &v);
    assert!(v.len() == 300 && lo >= 49.7 && (49.9..50.5).contains(&mid));         // a quarter early at most (clock())
    let v = trip("5 full delay=10 jitter=10", "6 full", 300, 3);
    let (lo, mid, _) = say("10 ms, jitter 10", &v);
    assert!(v.len() == 300 && lo >= 9.7 && mid > 18.0 && v.windows(2).all(|w| w[0].0 < w[1].0), "jitter does not change the order");
    let v = trip("7 full reorder=10 late=20", "8 full", 300, 3);
    let turned = v.windows(2).filter(|w| w[0].0 > w[1].0).count();
    println!("reorder: {turned} of {}", v.len());
    assert!(v.len() == 300 && (15..50).contains(&turned));
    // 1000 kbit/s: 354 bytes take 2.8 ms; at 100 ms of queue the rest is thrown away
    let v = trip("9 full kbit=1000 queue=100", "10 full", 100, 0);
    say("1 Mbit/s", &v);
    assert!((30..70).contains(&v.len()) && v.last().unwrap().1 > 60.0, "{}", v.len());
    let v = trip("11 full dup=30 corrupt=10", "12 full", 300, 1);
    println!("30 % twice: {}", v.len());
    assert!((350..440).contains(&v.len()));
    s.end();
}

#[test]
fn losses() {
    let s = Sim::new();
    let srv = server(&s);
    let all = [("1 full up=3", 3.0), ("2 full down=8", 8.0), ("3 full up=8 burst=40", 8.0), ("4 full down=10 burst=50", 10.0)].map(|(line, up)| { let s = s.clone(); std::thread::spawn(move || {
        let n: u16 = line.split(' ').next().unwrap().parse().unwrap();
        let (a, b) = (Pc::new(&s, srv, &format!("{n} full")), Pc::new(&s, srv, &format!("{} full", n + 100)));
        let (a, b) = if line.contains("down") { (b, a) } else { (a, b) };
        let (sa, sb) = (a.seen(), b.seen());
        b.send(sa, &[0xCA; 30]);
        s.command(&format!("house {line}")).unwrap();
        let h = std::thread::spawn(move || { let mut v = vec![false; 20000]; while let Some((_, w)) = b.get_in(msec(600)) { v[u32::from_le_bytes(w[1..5].try_into().unwrap()) as usize] = true; } v });
        let t0 = Instant::now();
        for i in 0..20000u32 { let mut m = vec![0xCA]; m.extend(i.to_le_bytes()); m.extend([0; 20]); a.send(sb, &m); while t0.elapsed() < Duration::from_micros(i as u64 * 1500) { std::thread::yield_now(); } }
        let v = h.join().unwrap();
        let lost = v.iter().filter(|x| !**x).count() as f64 / 200.0;
        let holes = v.windows(2).filter(|w| w[0] && !w[1]).count().max(1);
        println!("{line}: {lost:.2} % lost in {holes} holes of {:.1} ms", lost * 200.0 * 1.5 / holes as f64);
        assert!((lost - up).abs() < up * if line.contains("burst") { 0.7 } else { 0.25 }, "{lost}");
    }) });
    for t in all { t.join().unwrap(); }
    s.end();
}

#[test]
fn inside_and_forgetting() {
    let s = Sim::new();
    let srv = server(&s);
    let (a, b, c) = (Pc::new(&s, srv, "1 port timeout=1 ports=random"), Pc::new(&s, srv, "1"), Pc::new(&s, srv, "2 full"));
    let (sa, sb) = (a.seen(), b.seen());         // the simulator knows a PC from the first thing it sends
    // two in one house: at an address inside, whatever it is called; never from another house
    for ip in ["192.168.7.7", "127.0.0.1", "10.0.0.3", "127.0.1.1"] {
        let to: SocketAddr = format!("{ip}:{}", b.port()).parse().unwrap();
        a.send(to, b"\xCAhello");
        c.send(to, b"\xCAhello");
        let (f, w) = b.get_in(msec(2000)).unwrap();
        assert_eq!((f.ip(), f.port(), &w[..]), (to.ip(), a.port(), &b"\xCAhello"[..]));
        assert!(b.get_in(msec(30)).is_none());
    }
    // no hairpin: the address outside is no use inside, until the router can do it
    assert!(sa.port() != a.port() && sa.ip().to_string() == "127.0.1.1");
    a.send(sb, b"\xCAhello");
    assert!(b.get_in(msec(50)).is_none());
    s.command("house 1 hairpin=1").unwrap();
    b.send(sa, b"\xCAx");
    a.send(sb, b"\xCAhello");
    assert_eq!(b.get_in(msec(2000)).unwrap().0, sa);
    while a.get().is_some() {}
    // an entry dies when the PC sends nothing for a while; afterwards there is a new port
    let sc = c.seen();
    a.send(sc, b"\xCAone");
    let (f, _) = c.get_in(msec(2000)).unwrap();
    c.send(f, b"\xCAtwo");
    assert_eq!(a.get_in(msec(2000)).unwrap().0, sc);
    std::thread::sleep(msec(1100));
    c.send(f, b"\xCAthree");
    assert!(a.get_in(msec(50)).is_none());
    a.send(sc, b"\xCAfour");
    assert_ne!(c.get_in(msec(2000)).unwrap().0, f);
    // cut, back, new port, gone
    s.command("house 1 timeout=30").unwrap();
    a.send(sc, b"\xCA1");
    let f = c.get_in(msec(2000)).unwrap().0;
    s.command("cut 1 200").unwrap();
    a.send(sc, b"\xCA2");
    assert!(c.get_in(msec(50)).is_none());
    std::thread::sleep(msec(200));
    a.send(sc, b"\xCA3");
    assert_eq!(c.get_in(msec(2000)).unwrap(), (f, b"\xCA3".to_vec()));
    s.command("newport 1").unwrap();
    a.send(sc, b"\xCA4");
    assert_ne!(c.get_in(msec(2000)).unwrap().0, f);
    assert_eq!(s.command("newip 1").unwrap(), "address 127.0.21.1");
    a.send(sc, b"\xCA5");
    assert_eq!(c.get_in(msec(2000)).unwrap().0.ip().to_string(), "127.0.21.1");
    assert_eq!(a.seen().ip().to_string(), "127.0.21.1");
    s.command("gone 2").unwrap();
    a.send(sc, b"\xCA6");
    assert!(c.get_in(msec(50)).is_none());
    println!("{}", s.command("stat").unwrap());
    s.end();
}

/// Two homes behind one provider's router: they meet at its address outside if it can do that, and nowhere else. And what an attacker sends.
/// A router that starts anew has the door again, at once and with the port it had, whoever sends the first packet.
#[test]
fn a_door_keeps_its_port() {
    let s = Sim::new();
    let server = server(&s);
    let a = Pc::new(&s, server, "1 sym door=same");
    let door = SocketAddr::from(([127, 0, 1, 1], a.port()));
    let ports: Vec<bool> = (0..12).map(|i| { std::thread::sleep(msec(i * 45)); s.command("newport 1").unwrap(); a.seen() == door }).collect();
    assert_eq!(ports, [true; 12]);
    // and with a new address the port is the same, too
    s.command("newip 1").unwrap();
    assert_eq!(a.seen(), SocketAddr::from(([127, 0, 21, 1], a.port())));
    s.end();
}

#[test]
fn apart_and_attacked() {
    let s = Sim::new();
    let srv = server(&s);
    let (a, b, c) = (Pc::new(&s, srv, "1 full ports=random apart=1"), Pc::new(&s, srv, "1"), Pc::new(&s, srv, "2 full"));
    let (sa, sb) = (a.seen(), b.seen());
    c.seen();
    let mut p = vec![0xCA, 1, 0, 5];                                     // kind, sender, number, seal
    p.extend(1000u32.to_be_bytes());
    p.extend([7; 8]);
    p.extend(b"body");
    for to in [format!("192.168.7.7:{}", b.port()), format!("127.0.1.1:{}", b.port()), sb.to_string()] {
        a.send(to.parse().unwrap(), &p);
        assert!(b.get_in(msec(50)).is_none(), "{to}");
    }
    s.command("house 1 hairpin=1").unwrap();
    a.send(sb, &p);
    assert_eq!(b.get_in(msec(2000)).unwrap(), (sa, p.clone()));
    s.command("record 1").unwrap();
    c.send(sa, &p);
    assert_eq!(a.get_in(msec(2000)).unwrap().1, p);
    s.command("attack 1 300").unwrap();
    let (mut same, mut forged, mut rubbish) = (0, 0, 0);
    while let Some((from, x)) = a.get_in(msec(50)) {
        assert_eq!(from.to_string(), "127.9.9.9:666");
        if x == p { same += 1 } else if x.len() == p.len() && x[..4] == p[..4] && x[8..] == p[8..] { forged += 1 } else { rubbish += 1 }
    }
    assert_eq!((same, forged, rubbish), (100, 100, 100));
    s.end();
}

#[test]
fn the_connection_to_the_server() {
    let s = Sim::new();
    let srv = server(&s);
    let a = Pc::new(&s, srv, "9 port delay=40");
    s.command(&format!("server {srv} delay=10")).unwrap();
    let mut c = TcpStream::connect(a.tcp).unwrap();
    c.set_nodelay(true).unwrap();
    let mut b = [0u8; 50];
    let mut ask = |c: &mut TcpStream| { let t = Instant::now(); c.write_all(b"?").unwrap(); let n = c.read(&mut b).unwrap(); (String::from_utf8_lossy(&b[..n]).into_owned(), t.elapsed().as_millis()) };
    let (who, t) = ask(&mut c);
    println!("first answer after {t} ms");
    assert!(who == "127.0.1.9" && (198..400).contains(&t), "{who} {t}");        // the upper limits leave room for a busy PC
    let (_, t) = ask(&mut c);
    assert!((99..250).contains(&t), "{t}");
    s.command("cut 9 500").unwrap();
    let (_, t) = ask(&mut c);
    println!("over a cut of 500 ms: {t} ms");
    assert!((700..1000).contains(&t), "{t}");
    // another address outside: the player hears of it when he next says something, the server not at all
    let who = |c: &mut TcpStream| { let mut b = [0u8; 50]; let n = c.read(&mut b).unwrap_or(0); String::from_utf8_lossy(&b[..n]).into_owned() };
    s.command("newip 9").unwrap();
    let t = Instant::now();
    c.write_all(b"?").unwrap();
    assert_eq!(who(&mut c), "");
    assert!((45..250).contains(&t.elapsed().as_millis()), "{:?}", t.elapsed());
    let mut c = TcpStream::connect(a.tcp).unwrap();
    c.write_all(b"?").unwrap();
    assert_eq!(who(&mut c), "127.0.21.9");
    // a line that stays dead: he gives up after 12 s; until it is back nobody gets through
    s.command("gone 9").unwrap();
    let t = Instant::now();
    c.write_all(b"?").unwrap();
    assert_eq!(who(&mut c), "");
    println!("over a dead line: gave up after {:.1} s", t.elapsed().as_secs_f64());
    assert!((11.9..14.0).contains(&t.elapsed().as_secs_f64()));
    let mut c = TcpStream::connect(a.tcp).unwrap();
    c.write_all(b"?").unwrap();
    c.set_read_timeout(Some(msec(400))).unwrap();
    assert_eq!(who(&mut c), "");
    drop(TcpStream::connect(a.tcp).unwrap());        // one who gave up before that
    std::thread::sleep(msec(100));
    s.command("back 9").unwrap();
    c.set_read_timeout(Some(msec(1500))).unwrap();          // his Windows knocks again 1 s after the first time
    assert_eq!(who(&mut c), "127.0.21.9");
    assert_eq!(OVER.load(Ordering::SeqCst), 0, "the server has heard of no end");
    drop(c);
    std::thread::sleep(msec(300));
    assert_eq!(OVER.load(Ordering::SeqCst), 1, "this one ended properly");
    s.end();
}
