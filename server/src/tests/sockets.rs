// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! Players made of plain sockets against a server on this PC. Every house has an address 127.x.y.z of its own.

use super::*;
use crate::check::{check, read};
use crate::net::{Limits, Net, Version};
use std::collections::VecDeque;
use std::io::{self, Read, Write};
use std::net::{TcpListener, TcpStream, UdpSocket};
use std::sync::atomic::{AtomicBool, Ordering::Relaxed};
use std::sync::Arc;
use std::thread::{sleep, spawn, JoinHandle};

const MS: fn(u64) -> Duration = Duration::from_millis;
pub const HOME: Ipv4Addr = Ipv4Addr::LOCALHOST;

/// A port that is free for both on this address.
fn port(a: IpAddr) -> u16 {
    loop {
        let t = TcpListener::bind((a, 0)).unwrap();
        let p = t.local_addr().unwrap().port();
        if UdpSocket::bind((a, p)).is_ok() { return p; }
    }
}
/// A server on this address. It puts nobody out for being slow (that may be this PC), unless a test is about just that.
pub fn open(a: IpAddr, version: Version) -> (Net, u16) {
    let (mut n, p) = loop { let p = port(a); if let Ok(n) = Net::open(p, &[a], version.clone()) { break (n, p); } };
    n.limits = Limits { hello: MS(60_000), silent: MS(60_000), unread: MS(60_000), ..n.limits };
    (n, p)
}
/// One with names on, and an exe that has to be right.
pub fn serve_names(b: &Bans, exe: [u8; 32]) -> u16 {
    std::fs::write(b.0.join("files"), papers::list(&["version 1.1.8".into(), "must exe".into(), format!("exe {}", crate::sha::hex(&exe))])).unwrap();
    let mut v = Version::default();
    v.fixed = Some("1.1.8".into());
    let (mut n, p) = open(HOME.into(), v);
    n.names(Some(b.0.join("etc_names")), Some(b.0.clone()));
    n.files(Some(b.0.join("files")));
    spawn(move || n.run());
    p
}
pub fn serve() -> u16 { let (n, p) = open(HOME.into(), Version::default()); spawn(move || n.run()); p }
fn has_v6() -> bool { let ok = UdpSocket::bind("[::1]:0").is_ok(); if !ok { println!("no IPv6 on this machine: left out"); } ok }

/// How many ms a thread of ours has to wait for its turn at worst: on a busy PC that says whose fault it is when something is late. Several, because the system lets one of them wait and others not.
pub struct Watch(Arc<AtomicBool>, Vec<JoinHandle<u128>>);
impl Watch {
    pub fn new() -> Self {
        let on = Arc::new(AtomicBool::new(true));
        let one = |_| { let o = on.clone(); spawn(move || { let mut late = 0; while o.load(Relaxed) { let t = Instant::now(); sleep(MS(10)); late = late.max(t.elapsed().as_millis() - 10); } late }) };
        let l = (0..8).map(one).collect();
        Self(on, l)
    }
    pub fn late(self) -> u128 { self.0.store(false, Relaxed); self.1.into_iter().map(|h| h.join().unwrap()).max().unwrap() }
}
/// For tests with real time in them. If one fails while threads had to wait for their turn, that proves nothing: once more, everything so many times slower. If they had not, it is a fault.
fn timed(test: impl Fn(u32) + std::panic::RefUnwindSafe) {
    for slow in [1, 4, 16] {
        let w = Watch::new();
        let r = std::panic::catch_unwind(|| test(slow));
        let late = w.late();
        match r {
            Ok(()) => return,
            Err(e) if slow == 16 || late < 50 => std::panic::resume_unwind(e),
            Err(_) => println!("this PC is busy, a thread waited {late} ms for its turn: once more, {} times slower", slow * 4),
        }
    }
}

/// A connection from an address of our choice (the standard library cannot bind before it connects).
pub fn dial(from: Ipv4Addr, port: u16) -> io::Result<TcpStream> {
    #[repr(C)]
    struct Addr { family: u16, port: [u8; 2], ip: [u8; 4], zero: [u8; 8] }
    let at = |ip: Ipv4Addr, port: u16| Addr { family: 2, port: port.to_be_bytes(), ip: ip.octets(), zero: [0; 8] };
    #[cfg(unix)]
    {
        use std::os::fd::FromRawFd;
        extern "C" { fn socket(a: i32, b: i32, c: i32) -> i32; fn bind(s: i32, a: *const Addr, n: u32) -> i32; fn connect(s: i32, a: *const Addr, n: u32) -> i32; }
        unsafe {
            let s = socket(2, 1, 0);
            if s < 0 { return Err(io::Error::last_os_error()); }
            let t = TcpStream::from_raw_fd(s);
            if bind(s, &at(from, 0), 16) != 0 || connect(s, &at(HOME, port), 16) != 0 { return Err(io::Error::last_os_error()); }
            Ok(t)
        }
    }
    #[cfg(windows)]
    {
        use std::os::windows::io::FromRawSocket;
        #[link(name = "ws2_32")]
        extern "system" { fn socket(a: i32, b: i32, c: i32) -> usize; fn bind(s: usize, a: *const Addr, n: i32) -> i32; fn connect(s: usize, a: *const Addr, n: i32) -> i32; }
        unsafe {
            let s = socket(2, 1, 0);
            if s == usize::MAX { return Err(io::Error::last_os_error()); }
            let t = TcpStream::from_raw_socket(s as u64);
            if bind(s, &at(from, 0), 16) != 0 || connect(s, &at(HOME, port), 16) != 0 { return Err(io::Error::last_os_error()); }
            Ok(t)
        }
    }
}

pub struct Guest { pub s: TcpStream, pub u: UdpSocket, req: u32, id: u32, token: u32, ip: Ipv4Addr, later: VecDeque<(u8, Vec<u8>)> }
impl Guest {
    /// Hello, a UDP socket in the same house, its probe and an address.
    pub fn new(name: &str, from: Ipv4Addr, port: u16) -> Self {
        let mut g = Self::come(name, dial(from, port).unwrap(), UdpSocket::bind((from, 0)).unwrap(), (HOME, port).into());
        g.join([0; 4], None);
        g.probe();
        g
    }
    /// With a game that knows about names, on this PC. What the server calls him.
    pub fn with_pc(pc: &[(u8, [u8; 16])], from: Ipv4Addr, port: u16) -> (Self, String) {
        let (mut g, ack) = Self::hi(&names::hello_of("Driver1234", "1.1.8", pc), dial(from, port).unwrap(), UdpSocket::bind((from, 0)).unwrap(), (HOME, port).into());
        assert!(ack.len() == 30 && matches!(ack[13], 1 | 2), "{ack:?}");
        g.join([0; 4], None);
        g.probe();
        (g, text(&ack[14..]))
    }
    /// The answer to somebody who asks what his files are.
    pub fn files(&mut self, number: &[u8], exe: [u8; 32]) {
        let mut b = [0u8; 168];
        b[8..40].copy_from_slice(&exe);
        let proof = crate::sha::sha256(&[b"CALYPSO FILES 1", number, &self.id.to_be_bytes(), &self.token.to_be_bytes(), &b]);
        self.say(FILES_SAY, &Out::default().u8(1).raw(&b).raw(&proof).0);
    }
    fn come(name: &str, s: TcpStream, u: UdpSocket, server: SocketAddr) -> Self {
        let (g, ack) = Self::hi(&hello(TITLE, name, ""), s, u, server);
        assert_eq!(ack.len(), 13);
        g
    }
    fn hi(hello: &[u8], s: TcpStream, u: UdpSocket, server: SocketAddr) -> (Self, Vec<u8>) {
        s.set_read_timeout(Some(MS(30_000))).unwrap();
        u.set_read_timeout(Some(MS(30_000))).unwrap();
        u.connect(server).unwrap();
        let mut g = Self { s, u, req: 0, id: 0, token: 0, ip: Ipv4Addr::UNSPECIFIED, later: VecDeque::new() };
        let (k, ack) = g.call(HELLO, hello);
        assert_eq!(k, HELLO_ACK);
        let mut b = In(&ack);
        (g.id, _, g.token) = (b.u32().unwrap(), b.u32().unwrap(), b.u32().unwrap());
        (g, ack)
    }
    pub fn say(&mut self, kind: u8, body: &[u8]) { self.req += 1; self.s.write_all(&reply(kind, self.req, &Out(body.to_vec()))).unwrap(); }
    /// A request and its answer; what the server says unasked in between is put aside.
    fn call(&mut self, kind: u8, body: &[u8]) -> (u8, Vec<u8>) {
        self.say(kind, body);
        loop {
            let (k, b) = read(&mut self.s).unwrap();
            if k & 0xF0 == 0xA0 { self.later.push_back((k, b)); continue; }
            let mut i = In(&b);
            assert_eq!(i.u32(), Some(self.req));
            return (k, i.0.to_vec());
        }
    }
    fn next(&mut self) -> (u8, Vec<u8>) { self.later.pop_front().unwrap_or_else(|| read(&mut self.s).unwrap()) }
    fn peer(&mut self) -> Peer { let (k, b) = self.next(); assert_eq!(k, LAN_PEER); peer(&b) }
    fn join(&mut self, wish: [u8; 4], ticket: Option<(u32, u32)>) {
        let b = Out::default().raw(&wish);
        let (k, a) = self.call(JOIN_LAN, &match ticket { Some((i, t)) => b.u32(i).u32(t), None => b }.0);
        assert_eq!((k, a.len()), (LAN_JOINED, 4));
        self.ip = In(&a).ip4().unwrap();
    }
    pub fn send(&self, kind: u8, rest: &[u8]) { let _ = self.u.send(&Out::default().raw(MAGIC).u8(kind).u32(self.id).u32(self.token).raw(rest).0); }
    pub fn hear(&self) -> Option<Vec<u8>> { let mut b = [0; 2048]; self.u.recv(&mut b).ok().map(|n| b[..n].to_vec()) }
    fn probe(&self) {
        self.send(PROBE, &[0; 4]);
        let me = self.u.local_addr().unwrap();
        assert_eq!(self.hear().unwrap(), Out::default().raw(b"PSNR\x81").ip(me.ip()).u16(me.port()).0);
    }
    /// The server still answers him: so it is there, and it has read everything he said before.
    fn alive(&mut self) { let (k, b) = self.call(0x7F, &[]); assert_eq!((k, b), (REFUSED, E_BAD_REQUEST.to_be_bytes().to_vec())); }
}
/// Nothing more to read but the end.
pub fn ended(s: &mut TcpStream) -> bool {
    let mut b = [0; 4096];
    loop { match s.read(&mut b) { Ok(0) => return true, Ok(_) => {}, Err(e) => return !matches!(e.kind(), io::ErrorKind::WouldBlock | io::ErrorKind::TimedOut) } }
}

#[test]
fn two_houses() { timed(|_| {
    let p = serve();
    let (mut a, mut b, mut c) = (Guest::new("Axel", [127, 0, 1, 1].into(), p), Guest::new("Mortimer", [127, 0, 1, 2].into(), p), Guest::new("Calypso", [127, 0, 1, 1].into(), p));
    a.say(HEARTBEAT, &[]);
    let (ua, uc) = (a.u.local_addr().unwrap(), c.u.local_addr().unwrap());
    // a says: my own network, my door, and somebody else's address
    a.say(LAN_SELF, &Out::default().u8(4).u8(0).raw(&[192, 168, 1, 5]).u16(41000).u8(0).raw(&[127, 0, 1, 1]).u16(41000).u8(1).raw(&[127, 0, 1, 1]).u16(41001).u8(1).raw(&[127, 0, 1, 2]).u16(53).0);
    a.alive();
    // b in another house wants to meet him, then c in his own
    b.say(LAN_MEET, &a.ip.octets());
    let (x, y) = (b.peer(), a.peer());
    assert_eq!((x.ip, x.asked, &x.ways[..]), (a.ip, 1, &[(1, ip("127.0.1.1"), 41001), (3, ua.ip(), ua.port())][..]));
    assert_eq!((y.ip, y.asked, y.secret, y.ways.len()), (b.ip, 0, x.secret, 1));
    c.say(LAN_MEET, &a.ip.octets());
    let (x, y) = (c.peer(), a.peer());
    assert_eq!((kinds(&x), &y.ways[..]), (vec![0, 0, 1, 3], &[(3, uc.ip(), uc.port())][..]));
    // nobody there
    b.say(LAN_MEET, &[10, 77, 253, 254]);
    assert_eq!(b.next(), (LAN_NOBODY, vec![10, 77, 253, 254]));
    // a has a room: the others find it in their list, he himself does not; nobody hears of it unasked
    let what: Vec<u8> = (0..300).map(|i| i as u8).collect();
    a.say(LOBBY_SET, &what);
    a.alive();
    let list = |g: &mut Guest| { g.say(LOBBY_LIST, &[]); let (k, b) = g.next(); rooms(&frame(k, &b)) };
    assert_eq!((list(&mut a), list(&mut b), list(&mut c)), ((true, vec![]), (true, vec![(a.ip, what.clone())]), (true, vec![(a.ip, what)])));
    a.say(LOBBY_SET, &[]);
    a.alive();
    assert_eq!(list(&mut b), (true, vec![]));
    // neither do the game's packets go through here, nor its broadcasts
    for to in [[255; 4], [10, 77, 255, 255], b.ip.octets()] { a.send(4, &[&to[..], b"12345678bang"].concat()); }
    for g in [&a, &b, &c] { g.u.set_read_timeout(Some(MS(200))).unwrap(); assert_eq!(g.hear(), None); }
    // an older client's requests and half ones are refused, and he stays
    for (k, body) in [(0x10, &[1u8, 2][..]), (JOIN_LAN, &[10, 77]), (LAN_SELF, &[3, 0]), (LAN_MEET, &[10]), (LOBBY_SET, &[0; 477]), (0x46, &[]), (HELLO, &[0; 40])] { assert_eq!(a.call(k, body), (REFUSED, E_BAD_REQUEST.to_be_bytes().to_vec()), "{k:#x}"); }
}) }

/// A datagram from another address than the connection's: he is told what it looks like from here, and it counts when he has said the word that went there.
#[test]
fn another_way_out() {
    let p = serve();
    let (mut a, mut b) = (Guest::come("Axel", dial([127, 0, 1, 1].into(), p).unwrap(), UdpSocket::bind("127.0.1.7:0").unwrap(), (HOME, p).into()), Guest::new("Mortimer", [127, 0, 1, 2].into(), p));
    a.join([0; 4], None);
    let at = a.u.local_addr().unwrap();
    let head = Out::default().raw(b"PSNR\x81").ip(at.ip()).u16(at.port()).0;
    a.probe();                                      // as an older game does it
    a.send(PROBE, &[255; 4]);
    let word = a.hear().unwrap();
    assert!(word.len() == 19 && word.starts_with(&head) && word[11..15] != [0; 4] && word[15..] == a.token.to_be_bytes(), "{word:?}");
    a.alive();
    b.say(LAN_MEET, &a.ip.octets());
    assert_eq!((b.peer().ways, a.peer().ways.len()), (vec![], 1));
    a.send(PROBE, &word[11..15]);
    assert_eq!(a.hear().unwrap(), word);
    assert_eq!((b.peer().ways, a.peer().ways.len()), (vec![(3, at.ip(), at.port())], 1));       // they have just met: b hears of it without asking
}

/// A line for everybody who comes, not for every time he asks for the address he already has.
#[test]
fn comes_once() {
    let mut a = Guest::new("Logan", [127, 0, 1, 1].into(), serve());
    let had = a.ip;
    for _ in 0..100 { a.join([0; 4], None); assert_eq!(a.ip, had); }
    let l: Vec<String> = crate::log::SAID.lock().unwrap().iter().filter(|l| l.starts_with("Logan ")).cloned().collect();
    assert_eq!(l, [format!("Logan came, {had} (1 here)")]);
}

#[test]
fn back_after_a_break() {
    let p = serve();
    let (a, mut b) = (Guest::new("Axel", [127, 0, 1, 1].into(), p), Guest::new("Mortimer", [127, 0, 1, 2].into(), p));
    let (old, ticket) = (a.ip, (a.id, a.token));
    // his line breaks and his router gets another address; the server does not know yet: his name is taken, his place is not
    let mut s = a.s.try_clone().unwrap();
    let mut a = Guest::come("Axel77", dial([127, 0, 1, 9].into(), p).unwrap(), UdpSocket::bind("127.0.1.9:0").unwrap(), (HOME, p).into());
    a.join(old.octets(), Some(ticket));
    assert_eq!(a.ip, old);
    assert!(ended(&mut s));
    a.probe();
    b.say(LAN_MEET, &old.octets());
    assert_eq!(b.peer().ways[0].1, ip("127.0.1.9"));
    // he goes, and a stranger does not get his address
    drop(a);
    sleep(MS(100));
    let mut c = Guest::come("Calypso", dial([127, 0, 1, 3].into(), p).unwrap(), UdpSocket::bind("127.0.1.3:0").unwrap(), (HOME, p).into());
    c.join(old.octets(), None);
    assert_ne!(c.ip, old);
    let mut a = Guest::come("Axel", dial([127, 0, 1, 9].into(), p).unwrap(), UdpSocket::bind("127.0.1.9:0").unwrap(), (HOME, p).into());
    a.join(old.octets(), None);
    assert_eq!(a.ip, old);
}

#[test]
fn over_ipv6() { timed(|_| {
    if !has_v6() { return; }
    let (n, p) = open(ip("::1"), Version::default());
    spawn(move || n.run());
    let at: SocketAddr = (ip("::1"), p).into();
    let guest = |name: &str| { let mut g = Guest::come(name, TcpStream::connect(at).unwrap(), UdpSocket::bind("[::1]:0").unwrap(), at); g.join([0; 4], None); g.probe(); g };
    let (mut a, mut b) = (guest("Axel"), guest("Mortimer"));
    let port = a.u.local_addr().unwrap().port();
    a.say(LAN_SELF, &Out::default().u8(2).u8(2).ip(ip("::1")).u16(port).u8(2).ip(ip("2a01:cb00:1:2::7")).u16(port).0);
    a.alive();
    b.say(LAN_MEET, &a.ip.octets());
    assert_eq!((b.peer().ways, a.peer().ways), (vec![(2, ip("::1"), port)], vec![]));
    let s = check("::1", p, None).unwrap();
    assert!(s.contains("UDP too (you are [::1]:") && s.contains("any version"), "{s}");
}) }

/// Everything there is, with one socket or two: only where no firewall asks the user about it.
#[cfg(unix)]
#[test]
fn on_all_addresses() {
    let p = port(ip("0.0.0.0"));
    let n = Net::open(p, &[], Version::default()).unwrap();
    assert!(Net::open(p, &[], Version::default()).is_err());
    spawn(move || n.run());
    let (mut a, mut b) = (Guest::new("Axel", [127, 0, 1, 1].into(), p), Guest::new("Mortimer", [127, 0, 1, 1].into(), p));
    if has_v6() {
        let at: SocketAddr = (ip("::1"), p).into();
        let mut c = Guest::come("Calypso", TcpStream::connect(at).unwrap(), UdpSocket::bind("[::1]:0").unwrap(), at);
        c.join([0; 4], None);
        c.probe();
        // an IPv4 player finds his room
        c.say(LOBBY_SET, b"come in");
        c.alive();
        a.say(LOBBY_LIST, &[]);
        assert_eq!(a.next().1[1..], Out::default().ip(c.ip.into()).blob(b"come in").0);
    }
    // IPv4 stays IPv4 to them, whatever the socket makes of it
    a.say(LAN_SELF, &Out::default().u8(1).u8(1).raw(&[127, 0, 1, 1]).u16(9).0);
    a.alive();
    b.say(LAN_MEET, &a.ip.octets());
    assert_eq!(b.peer().ways, vec![(1, ip("127.0.1.1"), 9), (3, ip("127.0.1.1"), a.u.local_addr().unwrap().port())]);
}

#[test]
fn the_banned() { timed(|_| {
    let file = std::env::temp_dir().join(format!("calypso-server-banned-{}", std::process::id()));
    std::fs::write(&file, "\u{feff}# nobody yet\r\n").unwrap();
    let (mut n, p) = open(HOME.into(), Version::default());
    n.ban(Some(file.clone()), None);
    spawn(move || n.run());
    let come = |from: [u8; 4], name: &str| {
        let mut s = dial(from.into(), p).unwrap(); s.set_read_timeout(Some(MS(30_000))).unwrap();
        s.write_all(&reply(HELLO, 9, &Out(hello(TITLE, name, "")))).unwrap();
        let r = read(&mut s).unwrap();
        if r.0 == REFUSED { assert_eq!(r.1, Out::default().u32(9).u32(E_BANNED).u32(0).blob(b"rude, twice").0); assert!(ended(&mut s)); }
        (r.0 == HELLO_ACK, s)
    };
    let here = |s: &mut TcpStream| { s.write_all(&reply(0x7F, 5, &Out::default())).is_ok() && read(s).is_ok() };
    let (him, brother, other) = ([127, 0, 0, 2], [127, 0, 0, 2], [127, 0, 0, 3]);
    let ((a, mut s), (b, mut t), (c, mut u)) = (come(him, "BadGuy"), come(brother, "Brother"), come(other, "BadGuy2"));
    assert!(a && b && c && here(&mut s) && here(&mut t) && here(&mut u));
    // he is put out while he plays, with his house, whatever the name's letters; somebody else with nearly his name stays
    std::fs::write(&file, "# who and why\r\n  BADGUY   forever rude, twice\r\nn\u{e9} a name\r\n").unwrap();
    sleep(MS(2500));
    assert!(ended(&mut s) && ended(&mut t) && here(&mut u));
    // he does not come back: not with his name, not with another one, not with his name from elsewhere; and there his house is known, too
    let elsewhere = [127, 0, 0, 4];
    assert!(come(elsewhere, "Friend").0);
    for (from, name) in [(him, "BadGuy"), (him, "GoodGuy"), (elsewhere, "badguy"), (elsewhere, "Friend")] { assert!(!come(from, name).0, "{name}"); }
    assert!(come(other, "Axel").0);
    // an empty file, or none: somebody is writing it
    std::fs::write(&file, "").unwrap(); sleep(MS(1300)); assert!(!come(him, "GoodGuy").0);
    std::fs::remove_file(&file).unwrap(); sleep(MS(1300)); assert!(!come(him, "BadGuy").0);
    // off the list: he and his house may come again
    std::fs::write(&file, "# nobody\n").unwrap(); sleep(MS(1300));
    assert!(come(him, "GoodGuy").0 && come(him, "BadGuy").0 && here(&mut u));
    std::fs::remove_file(&file).unwrap();
}) }

#[test]
fn a_name_and_good_files() { timed(|_| {
    let b = Bans::new("line");
    b.names("on");
    let exe = [7; 32];
    let p = serve_names(&b, exe);
    let pc = |n: u8| [(1u8, [n; 16]), (2, [n + 100; 16])];
    // the address comes first, then the question: a game that waits for its address takes the next frame for it
    let (mut a, had) = Guest::with_pc(&pc(1), [127, 0, 1, 1].into(), p);
    assert!(had.is_empty() && a.later.is_empty());
    let (k, f) = a.next();
    assert_eq!((k, f[0], f.len()), (FILES_ASK, 1, 17));
    a.say(LOBBY_LIST, &[]);
    a.files(&f[1..], exe);
    assert_eq!(a.next(), (FILES_ASK, vec![2]));
    // good files, but no name yet: he takes one, and gets the list he asked for
    a.say(NAME_ASK, &Out::default().u8(0).name("Axel_77").0);
    assert_eq!(a.next(), (NAME_SAYS, Out::default().u8(0).u8(0).name("Axel_77").0));
    a.say(NAME_ASK, &Out::default().u8(1).name("Axel_77").0);
    assert_eq!((a.next(), a.next()), ((NAME_SAYS, Out::default().u8(1).u8(1).name("Axel_77").0), (LOBBIES, vec![1])));
    // somebody else, with a changed exe: he hears it, and gets no list
    let (mut c, _) = Guest::with_pc(&pc(2), [127, 0, 1, 2].into(), p);
    let (_, f) = c.next();
    c.files(&f[1..], [8; 32]);
    assert_eq!(c.next(), (FILES_ASK, vec![3, 0, 1, 1]));
    c.say(LOBBY_LIST, &[]);
    c.alive();
    assert!(c.later.is_empty());
    // the name is playing on another PC: a Windows that was copied with its folder
    let mut s = dial([127, 0, 1, 3].into(), p).unwrap();
    s.write_all(&reply(HELLO, 9, &Out(names::hello_of("Any", "1.1.8", &[(1, [1; 16]), (3, [9; 16])])))).unwrap();
    assert_eq!(read(&mut s).unwrap().0, HELLO_ACK);
    let mut s = dial([127, 0, 1, 3].into(), p).unwrap();
    s.write_all(&reply(HELLO, 9, &Out(names::hello_of("Any", "1.1.8", &[(2, [102; 16]), (3, [9; 16])])))).unwrap();
    assert_eq!((read(&mut s).unwrap(), ended(&mut s)), ((REFUSED, Out::default().u32(9).u32(E_ELSEWHERE).name("Axel_77").0), true));
    // the box asks its own server whether it is well
    assert!(check("127.0.0.1", p, Some("1.1.8".into())).unwrap().ends_with("version 1.1.8"));
    // names off: whoever knows about them has to come again, and hears that there are none
    b.names("off");
    assert!(ended(&mut a.s));
    let mut s = dial([127, 0, 1, 1].into(), p).unwrap();
    s.write_all(&reply(HELLO, 9, &Out(names::hello_of("Any", "1.1.8", &pc(1))))).unwrap();
    assert_eq!(read(&mut s).unwrap().1[4 + 13..], [0; 17]);
}) }

#[test]
fn the_right_version() { timed(|_| {
    let file = std::env::temp_dir().join(format!("calypso-server-version-{}", std::process::id()));
    std::fs::write(&file, "\u{feff}1.2.0\r\nanything else\r\n").unwrap();
    let mut v = Version::default();
    v.file = Some(file.clone());
    let (n, p) = open(HOME.into(), v);
    spawn(move || n.run());
    let say = |v: &str| { let mut s = TcpStream::connect((HOME, p)).unwrap(); s.write_all(&reply(HELLO, 9, &Out(hello(TITLE, "Axel", v)))).unwrap(); let r = read(&mut s).unwrap(); if r.0 == REFUSED { assert!(ended(&mut s)); } r };
    let no = |v: &str| (REFUSED, Out::default().u32(9).u32(E_VERSION).blob(v.as_bytes()).0);
    assert_eq!((say("1.1.0"), say("")), (no("1.2.0"), no("1.2.0")));
    assert_eq!(say("1.2.0").0, HELLO_ACK);
    assert!(check("127.0.0.1", p, Some("0.9".into())).unwrap().ends_with("version 1.2.0")); // asks for it and says so
    // a new release: no restart. An empty file in between changes nothing, neither does one that is gone
    for (text, wanted) in [("1.3.0\n", "1.3.0"), ("", "1.3.0"), ("  \n1.4.0", "1.3.0")] {
        std::fs::write(&file, text).unwrap();
        sleep(MS(1100));
        assert_eq!((say("1.2.0"), say(wanted).0), (no(wanted), HELLO_ACK), "{text:?}");
    }
    std::fs::remove_file(&file).unwrap();
    sleep(MS(1100));
    assert_eq!((say("1.2.0"), say("1.3.0").0), (no("1.3.0"), HELLO_ACK));
}) }

#[test]
fn half_open_and_slow() { timed(|slow| {
    let ms = move |n| MS(n) * slow;
    let (mut n, p) = open(HOME.into(), Version::default());
    n.limits = Limits { hello: ms(1500), silent: ms(3000), unread: ms(1000), waiting: 100 };
    spawn(move || n.run());
    let t = Instant::now();
    // says nothing; begins a hello; says one byte every 100 ms; says hello and then nothing more
    let wait = |mut s: TcpStream| spawn(move || { s.set_read_timeout(Some(ms(9000))).unwrap(); assert!(ended(&mut s)); t.elapsed() });
    let silent = wait(dial([127, 0, 2, 1].into(), p).unwrap());
    let mut s = dial([127, 0, 2, 2].into(), p).unwrap();
    s.write_all(&[HELLO, 0]).unwrap();
    let begun = wait(s);
    let mut s = dial([127, 0, 2, 3].into(), p).unwrap();
    let drips = wait(s.try_clone().unwrap());
    spawn(move || for b in [HELLO, 3, 0].into_iter().chain([7; 900]) { if s.write_all(&[b]).is_err() { break; } sleep(ms(100)); });
    let g = Guest::new("Silent", [127, 0, 2, 4].into(), p);
    let mute = wait(g.s.try_clone().unwrap());
    // one who speaks slowly but speaks: a heartbeat in single bytes
    let mut g2 = Guest::new("Slow", [127, 0, 2, 5].into(), p);
    for _ in 0..4 { for b in [HEARTBEAT, 0, 4, 0, 0, 0, 0] { g2.s.write_all(&[b]).unwrap(); sleep(ms(130)); } }
    g2.alive();
    for (what, h, from, to) in [("silent", silent, 1400, 3000), ("begun", begun, 1400, 3000), ("drips", drips, 1400, 3000), ("mute", mute, 2900, 4500)] {
        let d = h.join().unwrap();
        assert!((ms(from)..ms(to)).contains(&d), "{what}: {d:?}");
    }
    let mut a = Guest::new("Axel", [127, 0, 2, 6].into(), p);
    a.say(LAN_MEET, &g.ip.octets());
    assert_eq!(a.next().0, LAN_NOBODY);
}) }

#[test]
fn who_does_not_read() { timed(|slow| {
    let (mut n, p) = open(HOME.into(), Version::default());
    n.limits.unread = MS(600) * slow;
    let ((tx, rx), (go, start)) = (std::sync::mpsc::channel(), std::sync::mpsc::channel());
    let h = spawn(move || {
        let (a, b, mut c) = (Guest::new("Deaf", [127, 0, 2, 1].into(), p), Guest::new("Deafer", [127, 0, 2, 2].into(), p), Guest::new("Axel", [127, 0, 2, 3].into(), p));
        tx.send([a.id, b.id, c.id]).unwrap();
        let (mut got, late): (usize, usize) = (0, start.recv().unwrap());
        while got < late + 2_000_000 { got += c.next().1.len() + 3; }
        (a, b, c)
    });
    let [a, b, c] = loop { n.step(); if let Ok(i) = rx.try_recv() { break i; } };
    let say = |n: &mut Net, id| { n.players.out.push(Do::Tell(id, frame(LAN_NOBODY, &[7; 997]))); n.carry_out(Instant::now()); };
    // a little stays unread: after a while he is put out. (The systems between the two may still take some of it a moment later: then the time begins anew, and if they took it all, a little more.)
    let (mut t, mut left) = (Instant::now(), 0);
    while n.players.get(a).is_some() {
        if n.unread_by(a) == 0 { say(&mut n, a); } else { n.step(); }
        if n.unread_by(a) != left && n.players.get(a).is_some() { (t, left) = (Instant::now(), n.unread_by(a)); }
    }
    let put_out = t.elapsed();
    // too much of it: at once, and no more than so much is ever kept
    let mut most = 0;
    while n.players.get(b).is_some() { say(&mut n, b); most = most.max(n.unread_by(b)); }
    // whoever begins to read late gets all of it, although nothing more is said to him
    let mut said = 0;
    while n.unread_by(c) < 30_000 { say(&mut n, c); said += 1000; }
    go.send(said).unwrap();
    let t = Instant::now();
    while n.unread_by(c) > 0 { n.step(); assert!(t.elapsed() < MS(10_000) * slow); }
    // and so does whoever listens all the time, even if he needs a moment
    for _ in 0..2000 { say(&mut n, c); while n.unread_by(c) > 16_000 { n.step(); } }
    let t = Instant::now();
    while !h.is_finished() { n.step(); assert!(t.elapsed() < MS(20_000) * slow); }
    let (mut a, mut b, _c) = h.join().unwrap();
    println!("put out after {put_out:?}, and with {most} bytes");
    assert!((MS(600) * slow..MS(1800) * slow).contains(&put_out) && (76_000..=80 * 1024).contains(&most) && ended(&mut a.s) && ended(&mut b.s) && n.players.len() == 1);
}) }

#[test]
fn floods() {
    let (p, t) = (serve(), Instant::now());
    let mut a = Guest::new("Axel", [127, 0, 1, 1].into(), p);
    // one address opens as many connections as it can and says nothing
    let many: Vec<TcpStream> = (0..200).filter_map(|_| dial([127, 0, 3, 3].into(), p).ok()).collect();
    for _ in 0..2 { a.alive(); } // now it has seen them all: it takes new ones after everything else
    sleep(MS(50));
    let open = many.iter().filter(|s| { s.set_nonblocking(true).unwrap(); (&mut &**s).read(&mut [0; 9]).is_err_and(|e| e.kind() == io::ErrorKind::WouldBlock) }).count();
    assert!((30..=40).contains(&open), "{open} of {} are open", many.len());
    // when they are gone he gets no further for a while: two a second
    drop(many);
    for _ in 0..2 { a.alive(); }
    let knock = |_: &i32| { let mut s = dial([127, 0, 3, 3].into(), p).unwrap(); s.set_read_timeout(Some(MS(30_000))).unwrap(); s.write_all(&reply(HELLO, 1, &Out(hello(TITLE, "Mortimer", "")))).is_ok() && read(&mut s).is_ok() };
    let inside = (0..60).filter(knock).count();
    assert!((inside as f64) < 3.0 + 2.0 * t.elapsed().as_secs_f64(), "{inside} of 60 after {:?}", t.elapsed());
    a.alive();
    // rubbish and too much from many addresses, over TCP and UDP
    let mut r = Random::open().unwrap();
    let u = UdpSocket::bind("127.0.4.4:0").unwrap();
    u.connect((HOME, p)).unwrap();
    for i in 0..300u32 {
        let mut s = dial(Ipv4Addr::new(127, 0, 5, i as u8), p).unwrap();
        let x: [u8; 700] = r.bytes();
        let _ = match i % 6 {
            0 => s.write_all(&x),
            1 => s.write_all(&[&[HELLO, 0, 200][..], &x[..200]].concat()),
            2 => s.write_all(&[255; 700]),
            3 => s.write_all(&[HELLO, 0, 0]),
            4 => s.write_all(b"GET / HTTP/1.1\r\nHost: x\r\n\r\n"),
            _ => s.write_all(&reply(HEARTBEAT, 1, &Out::default())),
        };
        for n in [0, 3, 12, 13, 17, 700] { let _ = u.send(&x[..n]); }
        let _ = u.send(&[&b"PSNR"[..], &x[..n_of(i)]].concat());
    }
    a.alive();
    // a player who talks without end is put out, the others stay
    let mut b = Guest::new("Talker", [127, 0, 1, 2].into(), p);
    let beats = reply(HEARTBEAT, 1, &Out::default()).repeat(200);
    for _ in 0..50 { if b.s.write_all(&beats).is_err() { break; } }
    assert!(ended(&mut b.s));
    let mut c = Guest::new("Long", [127, 0, 1, 3].into(), p);
    c.s.write_all(&[HEARTBEAT, 4, 1]).unwrap(); // announces 1025 bytes
    assert!(ended(&mut c.s));
    a.alive();
    a.probe();
}
fn n_of(i: u32) -> usize { i as usize % 60 }

/// More strangers than there is room for, each from another address: who has waited longest goes, and a player gets in.
#[test]
fn a_crowd_at_the_door() {
    let (mut n, p) = open(HOME.into(), Version::default());
    n.limits.waiting = 50;
    // all are there before the server looks for the first time: it finds them in one go
    let mut many: Vec<TcpStream> = (1..=70).map(|i| dial([127, 0, 6, i].into(), p).unwrap()).collect();
    spawn(move || n.run());
    let mut a = Guest::new("Axel", [127, 0, 1, 1].into(), p);
    a.alive();
    for s in &many { s.set_read_timeout(Some(MS(20))).unwrap(); }
    let gone: Vec<bool> = many.iter_mut().map(ended).collect();
    assert_eq!(gone, [vec![true; 21], vec![false; 49]].concat());
}

/// A mistake in the server costs nobody his connection but the one it was about, and he can come back.
#[test]
fn a_mistake() {
    let p = serve();
    let (mut a, mut b) = (Guest::new("Axel", [127, 0, 1, 1].into(), p), Guest::new("Mortimer", [127, 0, 1, 2].into(), p));
    b.say(0x7E, &[]);
    assert!(ended(&mut b.s));
    a.alive();
    a.probe();
    let mut b = Guest::new("Mortimer", [127, 0, 1, 2].into(), p);
    b.say(LAN_MEET, &a.ip.octets());
    assert_eq!((b.peer().ip, a.peer().ip), (a.ip, b.ip));
}

#[test]
fn checks() { timed(|_| {
    let p = serve();
    let s = check(&format!("127.0.0.1:{p}"), 1, None).unwrap();
    assert!(s.starts_with(&format!("127.0.0.1:{p} answers: TCP ")) && s.contains("UDP too (you are 127.0.0.1:"), "{s}");
    assert!(check("127.0.0.1", port(HOME.into()), None).unwrap_err().contains("TCP"));
    // TCP alone is not enough
    let t = TcpListener::bind("127.0.0.1:0").unwrap();
    let q = t.local_addr().unwrap().port();
    spawn(move || { let (mut s, _) = t.accept().unwrap(); read(&mut s).unwrap(); s.write_all(&reply(HELLO_ACK, 1, &Out::default().u32(1).u32(2).u32(3).u8(0))).unwrap(); });
    assert!(check("127.0.0.1", q, None).unwrap_err().contains("UDP does not"));
}) }
