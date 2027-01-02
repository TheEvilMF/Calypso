// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! The sockets: one thread, one loop. It waits for whatever comes first, reads what is there, lets `Players` decide and sends what comes of it. Nothing in here ever waits for one single player.

use crate::log::log;
use crate::players::{house, houses, Do, Id, Line, Players, PER_HOUSE};
use crate::shelf::CLOSED;
use crate::showcase::{Door, Guest};
use crate::sys::{self, Bucket, PollFd, IN, OUT};
use crate::wire::*;
use std::collections::hash_map::RandomState;
use std::collections::HashMap;
use std::hash::BuildHasher;
use std::io::{self, ErrorKind, Read, Write};
use std::net::{IpAddr, Ipv4Addr, Ipv6Addr, Shutdown, SocketAddr, TcpListener, TcpStream, UdpSocket};
use std::path::PathBuf;
use std::time::{Duration, Instant};

/// How long a new connection has to say who it is, how long a player may be silent (he says something every 5 s), how long he may leave unread what is for him.
/// And how many connections may be there that have not said who they are: when more come, who has waited longest makes room (in a flood of 4000 a second everybody still has half a second to say it).
pub struct Limits { pub hello: Duration, pub silent: Duration, pub unread: Duration, pub waiting: usize }
const LIMITS: Limits = Limits { hello: Duration::from_secs(8), silent: Duration::from_secs(45), unread: Duration::from_secs(20), waiting: 2048 };
/// So many bytes are kept for one who does not read: 320 may want to meet him at once (`Player::asked`), and each LAN_PEER has at most 200 bytes. That much must fit, or the crowd would put him out.
const MAX_OUT: usize = 80 * 1024;
/// So many datagrams are read in one go. The system keeps only some hundred of them: when somebody floods us with rubbish, reading must not stop for even a millisecond,
/// or the players' ones are lost with it. A flood is when more than `FLOOD` come in one round (2000 players who do what they should: one or two).
const GULP: usize = 4096;
const FLOOD: usize = 32;
const TICK: Duration = Duration::from_millis(500);

/// Where somebody is, for the log: enough to see that it is always the same one, too little to find him.
fn about(a: IpAddr) -> String {
    match a { IpAddr::V4(a) => { let [a, b, c, _] = a.octets(); format!("{a}.{b}.{c}.*") } IpAddr::V6(a) => { let s = a.segments(); format!("{:x}:{:x}:{:x}:*", s[0], s[1], s[2]) } }
}

/// The version players must have: a fixed one, or what stands in a file. The file is looked at again every second: a new release needs no restart here.
#[derive(Default, Clone)]
pub struct Version { pub fixed: Option<String>, pub file: Option<PathBuf>, read: Option<(Instant, String)> }
impl Version {
    fn look(file: &PathBuf) -> Option<String> { Some(std::fs::read_to_string(file).ok()?.lines().next()?.trim_matches(|c: char| c.is_whitespace() || c == '\u{feff}').to_string()).filter(|v| !v.is_empty()) }
    pub fn wanted(&mut self, now: Instant) -> Option<&str> {
        let Some(f) = &self.file else { return self.fixed.as_deref() };
        if self.read.as_ref().is_none_or(|(t, _)| now.saturating_duration_since(*t) >= Duration::from_secs(1)) {
            // gone or empty for a moment, while somebody writes it: what it said before still counts
            let old = self.read.take().map(|r| r.1);
            let new = Self::look(f).or_else(|| old.clone()).unwrap_or_default();
            if old.is_some_and(|o| o != new) { log(&format!("version {new} is wanted from now on")); }
            self.read = Some((now, new));
        }
        self.read.as_ref().map(|r| r.1.as_str())
    }
}

struct Conn {
    s: TcpStream,
    nr: u64,                    // in the order they came
    from: IpAddr,
    who: Option<Id>,            // none before he said hello
    heard: Instant,             // his last whole frame, or when he came
    inb: Vec<u8>,               // the beginning of a frame
    out: Vec<u8>,               // what his socket did not take yet
    moved: Instant,             // when it last took something
    frames: Bucket,
}

/// New connections: so many at once and a second per house (`houses`). Houses share a door now and then, which costs less than remembering them all.
pub struct Doors { all: Vec<Bucket>, keys: RandomState }
impl Doors {
    pub fn new(now: Instant) -> Self { Self { all: vec![Bucket::new(now, 48.0, 2.0); 4096], keys: RandomState::new() } }
    pub fn open(&mut self, now: Instant, from: IpAddr) -> bool {
        let doors: Vec<(usize, f64)> = houses(from).map(|(h, n)| (self.keys.hash_one(h) as usize % self.all.len(), n)).collect();
        // who is not let in takes nothing: a flood at one door would shut the others
        let ok = doors.iter().all(|&(i, n)| { self.all[i].fill(now); self.all[i].left >= n });
        if ok { for (i, n) in doors { self.all[i].left -= n; } }
        ok
    }
}

pub struct Net {
    tcp: Vec<TcpListener>,
    udp: Vec<UdpSocket>,
    conns: Vec<Option<Conn>>,
    free: Vec<usize>,
    of: HashMap<Id, usize>,
    pub players: Players,
    version: Version,
    pub limits: Limits,
    burst: usize,               // datagrams read in this round
    doors: Doors,
    full: Option<Instant>,      // no more sockets to be had until then
    busy: Option<usize>,        // whose frames are being read
    came: u64,                  // connections so far
    polled: Instant,
    shown: Instant,
    ticked: Instant,
    told: (Instant, String),
    grumbles: (Bucket, u32),
    door: Option<Door>,         // to the Showcase
    guest: Option<Guest>,       // somebody on his way through it
}

impl Net {
    /// Listens on the addresses given, or on all there are.
    pub fn open(port: u16, bind: &[IpAddr], version: Version) -> io::Result<Self> {
        let now = Instant::now();
        let mut n = Self {
            tcp: vec![], udp: vec![], conns: vec![], free: vec![], of: HashMap::new(), players: Players::new(now)?, version, limits: LIMITS, burst: 0,
            doors: Doors::new(now), full: None, busy: None, came: 0, polled: now, shown: now, ticked: now, told: (now, String::new()), grumbles: (Bucket::new(now, 20.0, 0.5), 0), door: None, guest: None,
        };
        for a in bind { n.listen(*a, port)?; }
        if bind.is_empty() {
            // an IPv6 socket takes IPv4 as well on most Linux systems, only IPv6 on Windows; there may also be no IPv6 at all
            match n.listen(Ipv6Addr::UNSPECIFIED.into(), port) {
                Ok(only6) => if only6 { n.listen(Ipv4Addr::UNSPECIFIED.into(), port)?; },
                Err(e) if e.kind() == ErrorKind::AddrInUse => return Err(e),
                Err(_) => { n.tcp.clear(); n.udp.clear(); n.listen(Ipv4Addr::UNSPECIFIED.into(), port)?; }
            }
        }
        Ok(n)
    }
    /// The file with the names of those who are kept out, and the folder for what is known of them: nobody comes in before both were read.
    pub fn ban(&mut self, file: Option<PathBuf>, keep: Option<PathBuf>) { let b = &mut self.players.banned; (b.file, b.keep) = (file, keep); b.look(Instant::now()); }
    /// The file that says whether everybody needs a name of his own (names.rs), and the folder for the register. Beside both of them is what is needed for honors.rs.
    pub fn names(&mut self, file: Option<PathBuf>, keep: Option<PathBuf>) { let h = &mut self.players.honors; (h.orders, h.keep) = (file.as_ref().map(|f| f.with_file_name("honors_orders")), keep.clone()); let n = &mut self.players.names; (n.file, n.keep) = (file, keep); self.players.tick(Instant::now()); }
    /// The file with what the games' files should be (files.rs).
    pub fn files(&mut self, file: Option<PathBuf>) { self.players.files.file = file; self.players.tick(Instant::now()); }
    /// The file that says whether the games are to send what they saw in a match (reports.rs), and the folder for it.
    pub fn reports(&mut self, file: Option<PathBuf>, keep: Option<PathBuf>) { let r = &mut self.players.reports; (r.file, r.keep) = (file, keep); self.players.tick(Instant::now()); }
    /// The file that opens and closes the Showcase (showcase.rs), and the folder it is in. If that does not work there is none, and everything else goes on.
    pub fn showcase(&mut self, file: Option<PathBuf>, keep: Option<PathBuf>) {
        let (Some(file), Some(keep)) = (file, keep) else { return };
        match Door::new(file, keep) { Ok(d) => self.door = Some(d), Err(e) => log(&format!("there is no showcase: {e}")) }
    }
    fn listen(&mut self, a: IpAddr, port: u16) -> io::Result<bool> {
        let (t, u) = (TcpListener::bind((a, port))?, UdpSocket::bind((a, port))?);
        t.set_nonblocking(true)?;
        u.set_nonblocking(true)?;
        sys::buffers(&t, 16 * 1024, 16 * 1024);
        sys::buffers(&u, 1 << 20, 4 << 20);         // Linux gives less if net.core.rmem_max says so
        #[allow(deprecated)]        // it cannot be set any more, but asked for
        let only6 = a.is_ipv6() && t.only_v6()?;
        self.tcp.push(t);
        self.udp.push(u);
        Ok(only6)
    }

    pub fn run(mut self) -> ! {
        loop {
            // a mistake in here must not put everybody out: what caused it is read and gone, the rest goes on. Only whoever it was about waits for an answer that will not come: he had better come again
            if std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| self.step())).is_err() {
                log("a mistake in the server, see the lines before");
                if let Some(i) = self.busy.take() { self.close(Instant::now(), i, "was put out because of it"); }
            }
        }
    }

    pub fn step(&mut self) {
        let flooded = std::mem::take(&mut self.burst) > FLOOD;
        // with many connections asking for all of them costs more than what comes in: a little later there is more of it
        if self.of.len() > 256 && !flooded { if let Some(d) = Duration::from_millis(2).checked_sub(self.polled.elapsed()) { std::thread::sleep(d); } }
        self.polled = Instant::now();
        let shut = self.full.is_some_and(|t| self.polled < t);
        let mut fds: Vec<PollFd> = self.udp.iter().map(|u| PollFd::new(u, IN)).chain(self.tcp.iter().map(|t| PollFd::new(t, if shut { 0 } else { IN }))).collect();
        let first = fds.len();
        let list: Vec<usize> = (0..self.conns.len()).filter(|&i| self.conns[i].is_some()).collect();
        fds.extend(list.iter().filter_map(|&i| self.conns[i].as_ref()).map(|c| PollFd::new(&c.s, if c.out.is_empty() { IN } else { IN | OUT })));
        let ms = if shut { 50 } else { TICK.as_millis() as i32 };
        sys::poll(&mut fds, ms);
        let now = Instant::now();
        for k in 0..self.udp.len() { if fds[k].revents != 0 { self.datagrams(now, k); } }
        for (f, &i) in fds[first..].iter().zip(&list) {
            if f.revents & OUT != 0 { self.flush(now, i); }
            if f.revents & !OUT != 0 { self.busy = Some(i); self.read(now, i); self.busy = None; }
        }
        if now.saturating_duration_since(self.ticked) >= TICK { self.tick(now); }
        // last, because a new connection may get the place of one that ended above
        for k in 0..self.tcp.len() { if fds[self.udp.len() + k].revents != 0 { self.accept(now, k); } }
    }

    fn tick(&mut self, now: Instant) {
        self.ticked = now;
        self.players.tick(now);
        if self.players.banned.look(now) { if let Some(d) = &mut self.door { d.look(now, &mut self.players.banned); } for id in self.players.unwanted(now) { if let Some(&i) = self.of.get(&id) { self.close(now, i, "is put out"); } } }
        if now.saturating_duration_since(self.shown) >= Duration::from_secs(2) { self.shown = now; let l = self.players.here(); self.players.banned.tell(l); }
        self.carry_out(now);
        for i in 0..self.conns.len() {
            let Some(c) = &self.conns[i] else { continue };
            let quiet = now.saturating_duration_since(c.heard);
            if c.who.is_none() && quiet > self.limits.hello { self.close(now, i, "did not say hello"); }
            else if c.who.is_some() && quiet > self.limits.silent { self.close(now, i, "fell silent"); }
            else if !c.out.is_empty() && now.saturating_duration_since(c.moved) > self.limits.unread { self.close(now, i, "does not read"); }
        }
        if now.saturating_duration_since(self.told.0) >= Duration::from_secs(600) {
            let c = &self.players.count;
            let s = format!("{} here (at most {}), {} came so far, {} meetings, {} lobby lists, {} refused, {} strange datagrams", self.players.len(), c.most, c.joined, c.meetings, c.lists, c.refused, c.odd);
            if s != self.told.1 { log(&s); }
            for s in self.players.files_say() { log(&s); }
            self.told = (now, s);
        }
    }

    /// A line anybody could cause as often as he likes: only so many of them.
    fn grumble(&mut self, now: Instant, s: &str) {
        self.players.count.refused += 1;
        if !self.grumbles.0.take(now, 1.0) { self.grumbles.1 += 1; return; }
        let more = std::mem::take(&mut self.grumbles.1);
        if more > 0 { log(&format!("({more} refusals not written down)")); }
        log(s);
    }

    // ---- connections -------------------------------------------------------------------------------------------------

    fn accept(&mut self, now: Instant, k: usize) {
        for _ in 0..256 {
            match self.tcp[k].accept() {
                Ok((s, a)) => self.arrive(now, s, a),
                Err(e) if e.kind() == ErrorKind::WouldBlock => return,
                Err(e) if matches!(e.kind(), ErrorKind::ConnectionAborted | ErrorKind::ConnectionReset | ErrorKind::Interrupted) => {}
                Err(e) => {
                    self.grumble(now, &format!("cannot take a connection: {e}"));
                    // no more sockets: somebody who has not said who he is makes room; if all have, the others wait outside for a moment
                    match self.longest() { Some(i) => self.close(now, i, "waited longest"), None => { self.full = Some(now + Duration::from_millis(200)); return; } }
                }
            }
        }
    }
    /// Who has been here longest without saying who he is.
    fn longest(&self) -> Option<usize> {
        let l = self.conns.iter().enumerate().filter_map(|(i, c)| c.as_ref().filter(|c| c.who.is_none()).map(|c| (c.nr, i)));
        l.min().map(|(_, i)| i)
    }

    fn arrive(&mut self, now: Instant, s: TcpStream, a: SocketAddr) {
        let from = a.ip().to_canonical();
        let home = house(from);
        let (mut same, mut waiting) = (0, 0);
        for c in self.conns.iter().flatten() { same += (house(c.from) == home) as usize; waiting += c.who.is_none() as usize; }
        if !self.doors.open(now, from) || same >= PER_HOUSE + 8 { return self.grumble(now, &format!("too many connections from {}", about(from))); }
        if waiting >= self.limits.waiting { if let Some(i) = self.longest() { self.close(now, i, "waited longest"); } }
        if s.set_nonblocking(true).is_err() { return; }
        let _ = s.set_nodelay(true);
        self.came += 1;
        let c = Conn { s, nr: self.came, from, who: None, heard: now, inb: vec![], out: vec![], moved: now, frames: Bucket::new(now, 400.0, 50.0) };
        match self.free.pop() { Some(i) => self.conns[i] = Some(c), None => self.conns.push(Some(c)) }
    }

    fn close(&mut self, now: Instant, i: usize, why: &str) {
        let Some(c) = self.conns[i].take() else { return };
        self.free.push(i);
        let _ = c.s.shutdown(Shutdown::Both);
        let Some(id) = c.who else { return };
        self.of.remove(&id);
        if let Some(p) = self.players.gone(now, id) { if p.lan.is_some() { log(&format!("{} {why} ({} here)", p.name, self.players.len())); } }
    }

    fn read(&mut self, now: Instant, i: usize) {
        let mut b = [0u8; 4096];
        let Some(c) = &mut self.conns[i] else { return };
        let n = match c.s.read(&mut b) {
            Ok(0) => return self.close(now, i, "left"),
            Ok(n) => n,
            Err(e) if matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::Interrupted) => return,
            Err(_) => return self.close(now, i, "was cut off"),
        };
        let mut all = std::mem::take(&mut c.inb);
        all.extend(&b[..n]);
        let mut at = 0;
        while self.conns[i].is_some() {
            match cut(&all[at..]) {
                Ok(Some((kind, body, n))) => { self.frame(now, i, kind, body); at += n; }
                Ok(None) => break,
                Err(()) => return self.close(now, i, "does not speak our language"),
            }
        }
        if let Some(c) = &mut self.conns[i] { c.inb = all[at..].to_vec(); }
        if let (Some(mut g), Some(d)) = (self.guest.take(), &mut self.door) { g.inb = all[at..].to_vec(); d.enter(g); }
    }

    fn frame(&mut self, now: Instant, i: usize, kind: u8, body: &[u8]) {
        let Some(c) = &mut self.conns[i] else { return };
        let mut b = In(body);
        let Some(req) = b.u32() else { return self.close(now, i, "does not speak our language") };
        let Some(id) = c.who else {
            let r = if kind == HELLO { self.players.hello(now, c.from, &mut b, self.version.wanted(now)) } else { Err(E_NO_HELLO.into()) };
            return match r {
                Ok((id, ack)) => { (c.who, c.heard) = (Some(id), now); self.of.insert(id, i); self.put(now, i, &reply(HELLO_ACK, req, &ack)); self.carry_out(now); }
                Err(no) if no.0 == E_BANNED => {        // banned.rs says it once: his game tries again and again
                    self.players.count.refused += 1;
                    self.put(now, i, &refusal(req, &no));
                    self.close(now, i, "refused");
                }
                Err(no) => {
                    let why = match no.0 { E_VERSION => "another version", E_NAME_TAKEN => "the name is taken", E_ELSEWHERE => "his name is playing on another PC", E_LIMIT => "no room", _ => "not our protocol" };
                    let name: String = In(body).take(32).map_or(String::new(), |b| b[16..].iter().take_while(|&&c| c != 0).flat_map(|c| c.escape_ascii()).map(char::from).collect());
                    self.grumble(now, &format!("refused {name}: {why}"));
                    self.put(now, i, &refusal(req, &no));
                    self.close(now, i, "refused");
                }
            };
        };
        if !c.frames.take(now, 1.0) { return self.close(now, i, "talks too much"); }
        c.heard = now;
        if kind == SHOW_OPEN { return self.to_showcase(now, i, id, req, b.u8() == Some(1)); }
        if kind == HEARTBEAT || kind == LOBBY_LIST && !c.out.is_empty() { return; }      // the last list is still on its way to him: he asks again in 3 s
        let new = self.players.get(id).is_some_and(|p| p.lan.is_none());        // he may ask for his address as often as he likes, but he comes only once
        let r = self.players.request(now, id, kind, &mut b);
        self.carry_out(now);
        match r {
            Ok(Some((k, o))) => {
                if k == LAN_JOINED && new { if let Some((p, ip)) = self.players.get(id).and_then(|p| Some((p, p.lan?))) { log(&format!("{} came, {ip} ({} here)", p.name, self.players.len())); } }
                self.put(now, i, &reply(k, req, &o));
            }
            Ok(None) => {}
            Err(code) => self.put(now, i, &refusal(req, &code.into())),
        }
    }

    /// He is let through the door, or hears why not. He is no player any more then: nobody in here counts him, and his place is free.
    fn to_showcase(&mut self, now: Instant, i: usize, id: Id, req: u32, asked: bool) {
        let Some(from) = self.conns[i].as_ref().map(|c| c.from) else { return };
        if !asked || self.players.get(id).is_none_or(|p| p.lan.is_some()) { return self.put(now, i, &refusal(req, &E_BAD_REQUEST.into())); }
        if let Some(why) = self.door.as_mut().map_or(Some(CLOSED), |d| d.no(from)) { return self.put(now, i, &refusal(req, &No(why, Out::default().u32(0)))); }
        let (Some(c), Some((name, pcs))) = (self.conns[i].take(), self.players.visitor(now, id)) else { return };
        self.free.push(i);
        self.of.remove(&id);
        self.guest = Some(Guest { s: c.s, from, name, pcs, req, inb: vec![], out: c.out });
    }

    /// Bytes for him: into his socket, and what does not fit is kept until he has read some of it.
    fn put(&mut self, now: Instant, i: usize, b: &[u8]) {
        let Some(c) = &mut self.conns[i] else { return };
        if c.out.is_empty() { c.moved = now; }
        c.out.extend(b);
        self.flush(now, i);
        if self.conns[i].as_ref().is_some_and(|c| c.out.len() > MAX_OUT) { self.close(now, i, "does not read"); }
    }
    fn flush(&mut self, now: Instant, i: usize) {
        let Some(c) = &mut self.conns[i] else { return };
        match c.s.write(&c.out) {
            Ok(n) => { c.out.drain(..n); if n > 0 { c.moved = now; } if c.out.is_empty() { c.out = vec![]; } }
            Err(e) if matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::Interrupted) => {}
            Err(_) => self.close(now, i, "was cut off"),
        }
    }

    pub fn carry_out(&mut self, now: Instant) {
        for s in std::mem::take(&mut self.players.grumbles) { self.grumble(now, &s); }
        for d in std::mem::take(&mut self.players.out) {
            match d {
                Do::Tell(id, f) => if let Some(&i) = self.of.get(&id) { self.put(now, i, &f); },
                Do::Drop(id) => if let Some(&i) = self.of.get(&id) { self.close(now, i, "is back on another connection"); },
                Do::Close(id, why) => if let Some(&i) = self.of.get(&id) { self.close(now, i, why); },
                Do::Send(l, b) => { let _ = self.udp[l.via as usize].send_to(&b, l.at); }
            }
        }
    }

    /// Bytes kept because he does not read.
    #[cfg(test)]
    pub fn unread_by(&self, id: Id) -> usize { self.of.get(&id).and_then(|&i| self.conns[i].as_ref()).map_or(0, |c| c.out.len()) }

    // ---- datagrams ---------------------------------------------------------------------------------------------------

    fn datagrams(&mut self, now: Instant, k: usize) {
        let mut b = [0u8; 1024];        // longer ones are cut off or an error, and no use in either case
        for _ in 0..GULP {
            match self.udp[k].recv_from(&mut b) {
                Ok((n, at)) => { self.burst += 1; self.players.datagram(now, Line { via: k as u8, at }, &b[..n]); self.carry_out(now); }
                Err(e) if e.kind() == ErrorKind::WouldBlock => return,
                Err(_) => {}            // Windows tells here that somebody we sent to is gone
            }
        }
    }
}
