// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! The Showcase: the players' paint jobs with pictures, stars, downloads and comments, for the page in the launcher. What goes over the line: lab showcase_wire.md; what is kept: shelf.rs; what is let in: looks.rs.
//!
//! None of it happens in the loop that serves the matches (net.rs). That one only knows a `Door`: whoever has said who he is and asks for the Showcase is handed through it, his connection and all, and
//! belongs to the threads in here from then on. There are two, whatever happens: one talks to all visitors and never waits for any of them, the other one writes to the disk. Both give way to the matches.
//! A mistake in here ends neither the server nor the Showcase. What all this may take is limited: visitors, files under way, bytes a second, memory (a container of 256 MB).
//!
//! Closed until the file `--showcase-file` says "on"; it is looked at every second, like the orders in the file beside it (deploy/show.sh).

use crate::banned::{Banned, Pc};
use crate::log::log;
use crate::looks;
use crate::players::house;
use crate::sha::{hex, sha256};
use crate::shelf::{self, Book, Not, Shelf};
use crate::sys::{self, Bucket, PollFd, IN, OUT};
use crate::wire::*;
use std::collections::{HashMap, HashSet, VecDeque};
use std::fs;
use std::io::{ErrorKind, Read, Write};
use std::net::{IpAddr, Shutdown, TcpStream};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{channel, Receiver, RecvTimeoutError, Sender, TryRecvError};
use std::sync::{Arc, Weak};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

const LIST: u8 = 0x50;
const ONE: u8 = 0x51;
const GET: u8 = 0x52;
const SHARE: u8 = 0x53;
const PART: u8 = 0x54;
const RATE: u8 = 0x55;
const SWITCH: u8 = 0x56;
const DELETE: u8 = 0x57;
const NOTES: u8 = 0x58;
const SAY: u8 = 0x59;
const UNSAY: u8 = 0x5A;
const REPORT: u8 = 0x5B;
const LISTED: u8 = 0xB0;
const PAINT: u8 = 0xB1;
const PIECE: u8 = 0xB2;
const GO: u8 = 0xB3;
const SHARED: u8 = 0xB4;
const DONE: u8 = 0xB5;
const NOTED: u8 = 0xB6;

/// Visitors at once, in all and from one house.
pub const VISITORS: usize = 300;
pub const FROM_ONE: usize = 12;
/// Bytes of a file in one frame.
const BIT: usize = 32 * 1024;
/// All files together, bytes at once and a second: the players' datagrams go over the same line.
const PIPE: (f64, f64) = (1e7, 1e7);
/// Files somebody has asked for and not got yet; paint jobs that are coming in at the same time (each is up to 1.4 MB in memory), and how long one may take, or stand still.
const ASKED: usize = 64;
const COMING: usize = 16;
const SLOW: Duration = Duration::from_secs(300);
const STILL: Duration = Duration::from_secs(20);
/// More than this is not kept for one who does not read: until then his next questions wait.
const UNREAD: usize = 64 * 1024;
const PATIENCE: Duration = Duration::from_secs(30);
const SILENT: Duration = Duration::from_secs(120);
/// Questions at once and a second; a list counts as four. Whoever is faster waits a moment.
const QUESTIONS: (f64, f64) = (200.0, 40.0);
/// Votes, switches and reports of one player, however often he comes in anew and from wherever: at once, a second, and within a day. They all leave a line on the disk.
const CHANGES: (f64, f64) = (30.0, 0.2);
pub const CHANGES_A_DAY: u32 = 300;
const DAY: Duration = Duration::from_secs(86400);

/// Somebody who comes through the door.
pub struct Guest { pub s: TcpStream, pub from: IpAddr, pub name: Option<String>, pub pcs: Vec<Pc>, pub req: u32, pub inb: Vec<u8>, pub out: Vec<u8> }
enum Msg { In(Guest, u64, Arc<()>), Banned(u64, u32, String) }
struct Known { nr: u64, name: String, from: IpAddr, pcs: Vec<Pc>, here: Weak<()> }

/// What the loop of the matches has of the Showcase. Nothing in here waits.
pub struct Door { to: Sender<Msg>, open: Arc<AtomicBool>, inside: Vec<Known>, nr: u64 }
impl Door {
    /// `keep`: the folder of the server; what is shown lies in `showcase` in there.
    pub fn new(file: PathBuf, keep: PathBuf) -> std::io::Result<Self> {
        let (to, from) = channel();
        let open = Arc::new(AtomicBool::new(false));
        let show = Show::new(file, keep.join("showcase"), from, open.clone())?;
        std::thread::Builder::new().name("showcase".into()).spawn(move || show.run())?;
        Ok(Self { to, open, inside: vec![], nr: 0 })
    }
    /// May he come in? Some: why not.
    pub fn no(&mut self, from: IpAddr) -> Option<u32> {
        if !self.open.load(Ordering::Relaxed) { return Some(shelf::CLOSED); }
        self.inside.retain(|k| k.here.strong_count() > 0);
        let home = house(from);
        (self.inside.len() >= VISITORS || self.inside.iter().filter(|k| house(k.from) == home).count() >= FROM_ONE).then_some(shelf::FULL)
    }
    pub fn enter(&mut self, g: Guest) {
        self.nr += 1;
        let here = Arc::new(());
        self.inside.push(Known { nr: self.nr, name: g.name.clone().unwrap_or_else(|| crate::names::NOBODY.into()), from: g.from, pcs: g.pcs.clone(), here: Arc::downgrade(&here) });
        if self.to.send(Msg::In(g, self.nr, here)).is_err() { self.open.store(false, Ordering::Relaxed); }      // the thread is gone, and with it the guest: closed
    }
    /// The list of the banned is another one: is somebody in there on it?
    pub fn look(&mut self, now: Instant, banned: &mut Banned) {
        for k in self.inside.iter().filter(|k| k.here.strong_count() > 0) {
            if let Some((left, why)) = banned.is(now, &k.name, k.from, &k.pcs) { let _ = self.to.send(Msg::Banned(k.nr, left, why)); }
        }
    }
}

/// A file on its way to him.
struct Send { req: u32, id: u32, what: u8, at: u32, whole: u32, file: Option<fs::File> }
/// A paint job on its way in.
struct Up { req: u32, open: bool, car: u16, beneath: [u8; 10], size: [usize; 3], sha: [u8; 32], title: String, data: Vec<u8>, since: Instant, moved: Instant }
struct Visitor {
    s: TcpStream, nr: u64, me: Option<u32>, name: String, _here: Arc<()>,
    inb: Vec<u8>, out: Vec<u8>, gone: usize,        // so much of `out` is sent
    heard: Instant, moved: Instant,
    questions: Bucket,
    files: VecDeque<Send>, up: Option<Up>,
    writes: bool,                                   // something of his is being written: his next question waits for it
    last: Option<Instant>,                          // he hears why, and then it is over
}
impl Visitor {
    fn unread(&self) -> usize { self.out.len() - self.gone }
    fn put(&mut self, now: Instant, b: &[u8]) {
        if self.unread() == 0 { self.moved = now; }
        // while there is always some of it left, what is sent would stay in here for ever
        if self.gone >= BIT { self.out.drain(..self.gone); self.gone = 0; }
        self.out.extend(b);
    }
    fn may_ask(&mut self, now: Instant) -> bool { self.questions.fill(now); !self.writes && self.last.is_none() && self.unread() < UNREAD && self.files.len() < ASKED && self.questions.left >= 0.0 }
}

/// How much one player has changed lately.
pub struct Pace { few: Bucket, since: Instant, today: u32 }
impl Pace {
    pub fn new(now: Instant) -> Self { Self { few: Bucket::new(now, CHANGES.0, CHANGES.1), since: now, today: 0 } }
    /// Once more? Err: in how many seconds.
    pub fn take(&mut self, now: Instant) -> Result<(), Not> {
        let day = now.saturating_duration_since(self.since);
        if day >= DAY { (self.since, self.today) = (now, 0); }
        if self.today >= CHANGES_A_DAY { return Err((shelf::TOO_FAST, (DAY - day).as_secs() as u32 + 1)); }
        if !self.few.take(now, 1.0) { return Err((shelf::TOO_FAST, 5)); }
        self.today += 1;
        Ok(())
    }
    fn over(&self, now: Instant) -> bool { now.saturating_duration_since(self.since) >= DAY }
}

/// What the second thread does, and what is to be done when it is on the disk (or is not).
enum Work { Lines(Book, String), Share { id: u32, line: String, big: usize, small: usize, car: u16, sha: [u8; 32], data: Vec<u8> }, Delete(u32), Review(String), Anew(Book) }
type Then = Box<dyn FnOnce(&mut Show, Instant, Result<(), u32>) + std::marker::Send>;
struct Job { work: Work, then: Option<Then> }

struct Show {
    file: PathBuf, dir: PathBuf,
    from: Receiver<Msg>,
    open: Arc<AtomicBool>,
    on: bool,
    shelf: Option<Shelf>,
    tried: Option<Instant>,                         // when the folder could not be read
    all: Vec<Option<Visitor>>,
    disk: Sender<Job>, done: Receiver<(Then, Result<(), u32>)>, jobs: usize,
    coming: HashMap<[u8; 32], u32>,                 // paint files that are on their way in, and whose
    orders: u64,                                    // the last one that was given to the disk
    ordered: bool,
    pipe: Bucket, turn: usize,
    paces: HashMap<u32, Pace>,
    due: Option<Book>, renewing: bool, failed: Option<Instant>,      // a text file that is to be written anew; it is under way; when that did not work
    looked: Option<Instant>, reviewed: Option<Instant>, told: String,
    busy: Option<usize>,
    over: bool,                                     // the server itself has ended (tests)
}

fn wall() -> u64 { SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs()) }
fn no(n: Not) -> No { No(n.0, Out::default().u32(n.1)) }

impl Show {
    fn new(file: PathBuf, dir: PathBuf, from: Receiver<Msg>, open: Arc<AtomicBool>) -> std::io::Result<Self> {
        let ((disk, work), (say, done), now) = (channel(), channel(), Instant::now());
        let d = dir.clone();
        std::thread::Builder::new().name("showcase-disk".into()).spawn(move || write_all(&d, &work, &say))?;
        Ok(Self {
            file, dir, from, open, on: false, shelf: None, tried: None, all: vec![], disk, done, jobs: 0, coming: HashMap::new(), orders: 0, ordered: false, pipe: Bucket::new(now, PIPE.0, PIPE.1), turn: 0, paces: HashMap::new(), due: None, renewing: false, failed: None,
            looked: None, reviewed: None, told: String::new(), busy: None, over: false,
        })
    }
    fn run(mut self) {
        sys::give_way();
        while !self.over {
            if catch_unwind(AssertUnwindSafe(|| self.step())).is_err() {
                log("a mistake in the Showcase, see the lines before");
                if let Some(i) = self.busy.take() { self.leave(i); }
                std::thread::sleep(Duration::from_millis(50));
            }
        }
    }

    fn step(&mut self) {
        let mut now = Instant::now();
        let any = self.all.iter().any(Option::is_some);
        if !any && self.jobs == 0 {
            match self.from.recv_timeout(Duration::from_millis(250)) { Ok(m) => { now = Instant::now(); self.hear(now, m); } Err(RecvTimeoutError::Timeout) => now = Instant::now(), Err(_) => self.over = true }
        }
        loop { match self.from.try_recv() { Ok(m) => self.hear(now, m), Err(TryRecvError::Empty) => break, Err(_) => { self.over = true; break; } } }
        while let Ok((then, r)) = self.done.try_recv() { self.jobs -= 1; then(self, now, r); }
        if self.looked.is_none_or(|t| now.saturating_duration_since(t) >= Duration::from_secs(1)) { self.looked = Some(now); self.look(now); self.sweep(now); self.grown(now); }
        self.anew(now);
        self.review(now);
        for i in 0..self.all.len() { self.busy = Some(i); self.answer(now, i); }
        self.busy = None;
        let waits = self.due.is_none() && self.fill(now);
        // everybody at once: who has said something, who can take more
        let list: Vec<usize> = (0..self.all.len()).filter(|&i| self.all[i].is_some()).collect();
        let mut fds: Vec<PollFd> = vec![];
        for &i in &list { if let Some(v) = &mut self.all[i] { let ear = if v.may_ask(now) { IN } else { 0 }; fds.push(PollFd::new(&v.s, ear | if v.unread() > 0 { OUT } else { 0 })); } }
        if list.is_empty() { if self.jobs > 0 { std::thread::sleep(Duration::from_millis(1)); } return; }
        sys::poll(&mut fds, if self.jobs > 0 { 1 } else if waits { 5 } else { 20 });
        let now = Instant::now();
        for (f, &i) in fds.iter().zip(&list) {
            if f.revents & OUT != 0 { self.flush(now, i); }
            if f.revents & !OUT != 0 { self.busy = Some(i); self.read(now, i); self.busy = None; }
        }
    }

    // ---- who is in here ----------------------------------------------------------------------------------------------

    fn hear(&mut self, now: Instant, m: Msg) {
        match m {
            Msg::In(g, nr, here) => {
                sys::wide(&g.s);
                let Some(shelf) = self.shelf.as_mut().filter(|_| self.on) else { return };
                let me = g.name.as_deref().map(|n| shelf.player(n));
                let (has, left) = shelf.has(me, wall());
                let name = g.name.unwrap_or_default();
                let hello = Out::default().u8(1).u8(me.is_some() as u8).name(&name).u16(has as u16).u16(shelf::PAINTS as u16).u8(if me.is_some() { left as u8 } else { 0 });
                let mut v = Visitor { s: g.s, nr, me, name, _here: here, inb: g.inb, out: g.out, gone: 0, heard: now, moved: now, questions: Bucket::new(now, QUESTIONS.0, QUESTIONS.1), files: VecDeque::new(), up: None, writes: false, last: None };
                v.put(now, &reply(SHOW_WELCOME, g.req, &hello));
                let i = self.all.iter().position(Option::is_none).unwrap_or_else(|| { self.all.push(None); self.all.len() - 1 });
                self.all[i] = Some(v);
                self.flush(now, i);
            }
            Msg::Banned(nr, left, why) => {
                let no = No(E_BANNED, Out::default().u32(left).blob(why.as_bytes()));
                if let Some(i) = self.find(nr) { log(&format!("{} is put out of the showcase", self.all[i].as_ref().map_or("", |v| &v.name))); self.end(now, i, &no); }
            }
        }
    }
    fn find(&self, nr: u64) -> Option<usize> { self.all.iter().position(|v| v.as_ref().is_some_and(|v| v.nr == nr)) }
    /// He hears why, and that is the last thing he hears.
    fn end(&mut self, now: Instant, i: usize, why: &No) {
        self.drop_up(i);
        if let Some(v) = &mut self.all[i] { v.files.clear(); v.put(now, &refusal(0, why)); v.last = Some(now); }
        self.flush(now, i);
    }
    fn leave(&mut self, i: usize) { self.drop_up(i); if let Some(v) = self.all[i].take() { let _ = v.s.shutdown(Shutdown::Both); } }
    fn drop_up(&mut self, i: usize) { if let Some(u) = self.all[i].as_mut().and_then(|v| v.up.take()) { self.coming.remove(&u.sha); } }

    fn sweep(&mut self, now: Instant) {
        let over = |t: Instant, d: Duration| now.saturating_duration_since(t) > d;
        for i in 0..self.all.len() {
            let Some(v) = &self.all[i] else { continue };
            let done = v.unread() == 0 && v.files.is_empty() && !v.writes;
            if v.unread() > 0 && over(v.moved, PATIENCE) || done && v.up.is_none() && over(v.heard, SILENT) || v.last.is_some_and(|t| done || over(t, Duration::from_secs(5))) { self.leave(i); }
            else if v.up.as_ref().is_some_and(|u| over(u.moved, STILL) || over(u.since, SLOW)) { let req = v.up.as_ref().map_or(0, |u| u.req); self.drop_up(i); self.refuse(now, i, req, (shelf::TROUBLE, 0)); }
        }
    }

    // ---- the line ----------------------------------------------------------------------------------------------------

    fn read(&mut self, now: Instant, i: usize) {
        let mut b = [0u8; 65536];
        let Some(v) = &mut self.all[i] else { return };
        match v.s.read(&mut b) {
            Ok(0) => self.leave(i),
            Ok(n) => { v.inb.extend(&b[..n]); self.answer(now, i); }
            Err(e) if matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::Interrupted) => {}
            Err(_) => self.leave(i),
        }
    }
    fn flush(&mut self, now: Instant, i: usize) {
        let Some(v) = &mut self.all[i] else { return };
        if v.unread() > 0 {
            match v.s.write(&v.out[v.gone..]) {
                Ok(n) => { v.gone += n; if n > 0 { v.moved = now; } if v.unread() == 0 { v.gone = 0; if v.out.capacity() > BIT { v.out = vec![]; } else { v.out.clear(); } } }
                Err(e) if matches!(e.kind(), ErrorKind::WouldBlock | ErrorKind::Interrupted) => {}
                Err(_) => self.leave(i),
            }
        }
    }
    fn send(&mut self, now: Instant, i: usize, kind: u8, req: u32, body: &Out) { if let Some(v) = &mut self.all[i] { v.put(now, &reply(kind, req, body)); } self.flush(now, i); }
    fn refuse(&mut self, now: Instant, i: usize, req: u32, why: Not) { if let Some(v) = &mut self.all[i] { v.put(now, &refusal(req, &no(why))); } self.flush(now, i); }

    /// Whatever he has asked and may ask by now.
    fn answer(&mut self, now: Instant, i: usize) {
        if self.due.is_some() { return; }       // a moment only: `anew`
        let Some(v) = &mut self.all[i] else { return };
        if v.inb.len() < 3 { return; }
        let (all, mut at) = (std::mem::take(&mut v.inb), 0);
        while let Some(v) = &mut self.all[i] {
            if !v.may_ask(now) { break; }
            let rest = &all[at..];
            let mut h = In(rest);
            let (Some(kind), Some(n)) = (h.u8(), h.u16()) else { break };
            if n < 4 || n as usize > if kind == PART { 8 + BIT } else { MAX_BODY } { return self.leave(i); }
            let Some(body) = h.take(n as usize) else { break };
            at += 3 + n as usize;
            v.heard = now;
            let mut b = In(body);
            let req = b.u32().unwrap_or(0);
            if kind == PART { self.part(now, i, req, &mut b); continue; }
            if kind == HEARTBEAT { continue; }
            v.questions.left -= if kind == LIST { 4.0 } else { 1.0 };
            match self.ask(now, i, req, kind, &mut b) {
                Ok(Some((kind, o))) => self.send(now, i, kind, req, &o),
                Ok(None) => {}
                Err(why) => self.refuse(now, i, req, why),
            }
        }
        if let Some(v) = &mut self.all[i] { v.inb = if at == 0 { all } else { all[at..].to_vec() }; }
    }

    /// More of the files that were asked for, to everybody in turn. True: somebody waits only because all together may not have more in this moment.
    fn fill(&mut self, now: Instant) -> bool {
        let n = self.all.len();
        self.turn += 1;
        let mut waits = false;
        for k in 0..n {
            let i = (k + self.turn) % n;
            self.busy = Some(i);
            let Some(v) = self.all[i].as_mut().filter(|v| v.last.is_none() && v.unread() < BIT / 2 && !v.files.is_empty()) else { continue };
            self.pipe.fill(now);
            if self.pipe.left < BIT as f64 { waits = true; continue; }
            let Some(f) = v.files.front_mut() else { continue };
            let mut b = vec![0u8; BIT.min((f.whole - f.at) as usize)];
            let path = &shelf::files(&self.dir, f.id)[f.what as usize - 1];
            let read = (|| { let s = match &mut f.file { Some(s) => s, None => { let s = fs::File::open(path)?; if s.metadata()?.len() != f.whole as u64 { return Err(std::io::Error::other("another length than when it came")); } f.file.insert(s) } }; s.read_exact(&mut b) })();
            let (req, id, what) = (f.req, f.id, f.what);
            if let Err(e) = read {
                if self.shelf.as_ref().is_some_and(|s| s.get(id).is_some()) { log(&format!("showcase: {}: {e}", path.display())); }
                v.files.pop_front();
                self.refuse(now, i, req, (shelf::GONE, 0));
                continue;
            }
            self.pipe.left -= b.len() as f64;
            let o = Out::default().u32(id).u8(what).u32(f.whole).u32(f.at).raw(&b);
            f.at += b.len() as u32;
            let whole = f.at == f.whole;
            if whole { v.files.pop_front(); }
            let me = v.me;
            self.send(now, i, PIECE, req, &o);
            if whole && what == 3 { if let Some(me) = me { self.count(me, id); } }
        }
        self.busy = None;
        waits
    }
    /// One more download, once a player.
    fn count(&mut self, me: u32, id: u32) {
        let Some(s) = self.shelf.as_mut().filter(|s| !s.counted(me, id) && s.may_add().is_ok()) else { return };
        let l = format!("load {id} {} {}", s.name(me), wall());
        s.line(Book::Loads, &l);
        self.give(Work::Lines(Book::Loads, l), |_, _, _| {});
    }

    // ---- questions ---------------------------------------------------------------------------------------------------

    fn ask(&mut self, now: Instant, i: usize, req: u32, kind: u8, b: &mut In) -> Result<Option<(u8, Out)>, Not> {
        const BAD: Not = (E_BAD_REQUEST, 0);
        const LOST: Not = (shelf::GONE, 0);
        let (Some(s), Some(v)) = (self.shelf.as_mut(), self.all[i].as_mut()) else { return Err((shelf::CLOSED, 0)) };
        let (me, t) = (v.me, wall());
        if req == 0 { return Err(BAD); }
        // looking
        match kind {
            LIST => {
                let (order, car, skip, many) = (b.u8().filter(|o| *o <= 3).ok_or(BAD)?, b.u16().ok_or(BAD)?, b.u32().ok_or(BAD)?, b.u8().filter(|n| (1..=48).contains(n)).ok_or(BAD)?);
                let (all, l) = s.list(order, car, skip as usize, many as usize, me);
                return Ok(Some((LISTED, l.iter().fold(Out::default().u32(all as u32).u8(l.len() as u8), |o, p| o.raw(&s.paint(p, me))))));
            }
            NOTES => {
                let (id, before, many) = (b.u32().ok_or(BAD)?, b.u32().ok_or(BAD)?, b.u8().filter(|n| (1..=50).contains(n)).ok_or(BAD)?);
                return Ok(Some((NOTED, s.notes_of(s.get(id).ok_or(LOST)?, before, many as usize, None, me))));
            }
            ONE => { let p = s.get(b.u32().ok_or(BAD)?).ok_or(LOST)?; return Ok(Some((PAINT, Out(s.paint(p, me))))); }
            GET => {
                let (id, what) = (b.u32().ok_or(BAD)?, b.u8().filter(|w| (1..=3).contains(w)).ok_or(BAD)?);
                let p = s.get(id).ok_or(LOST)?;
                if what == 3 { let me = me.ok_or((shelf::NO_NAME, 0))?; if !p.open && p.by != me { return Err((shelf::NOT_OPEN, 0)); } }
                v.files.push_back(Send { req, id, what, at: 0, whole: p.size[what as usize - 1], file: None });
                return Ok(None);
            }
            SHARE | RATE | SWITCH | DELETE | SAY | UNSAY | REPORT => {}
            #[cfg(test)]
            0x5F => panic!("asked for by a test"),
            _ => return Err(BAD),
        }
        // everything else leaves something behind
        let me = me.ok_or((shelf::NO_NAME, 0))?;
        let name = s.name(me).to_string();
        let paces = &mut self.paces;
        let mut change = || paces.entry(me).or_insert_with(|| Pace::new(now)).take(now);
        let nr = v.nr;
        if matches!(kind, SHARE | RATE | SAY | REPORT) { s.may_add()?; }
        match kind {
            SHARE => {
                let (open, car, beneath, a, c, d, sha, title) = (|| Some((b.u8()?, b.u16()?, b.array::<10>()?, b.u32()?, b.u32()?, b.u32()?, b.array::<32>()?, b.blob()?)))().ok_or(BAD)?;
                if open > 1 || beneath[3] > 11 || !(900..=1027).contains(&car) || v.up.is_some() { return Err(BAD); }
                let size = [a as usize, c as usize, d as usize];
                if size[0] < 4 || size[0] > looks::MOST_BIG || size[1] < 4 || size[1] > looks::MOST_SMALL { return Err((shelf::PICTURE, 0)); }
                if size[2] < 36 || size[2] > looks::MOST_PAINT { return Err((shelf::PAINT, 0)); }
                let title = looks::tidy(title, shelf::TITLE).ok_or((shelf::WORDS, 0))?;
                s.may_share(me, &sha, size.iter().sum::<usize>() as u64, t)?;
                if self.coming.contains_key(&sha) { return Err((shelf::SAME, 0)); }
                if self.coming.len() >= COMING || self.coming.values().any(|w| *w == me) { return Err((shelf::TOO_FAST, 10)); }
                self.coming.insert(sha, me);
                v.up = Some(Up { req, open: open == 1, car, beneath, size, sha, title, data: Vec::with_capacity(size.iter().sum()), since: now, moved: now });
                return Ok(Some((GO, Out::default())));
            }
            RATE => {
                let (id, stars) = (b.u32().ok_or(BAD)?, b.u8().filter(|s| (1..=5).contains(s)).ok_or(BAD)?);
                let p = s.get(id).ok_or(LOST)?;
                if p.by == me { return Err((shelf::OWN, 0)); }
                if s.vote(me, id) == Some(stars) { return Ok(Some((PAINT, Out(s.paint(p, Some(me)))))); }
                change()?;
                self.change(i, nr, req, Book::Votes, format!("vote {id} {name} {stars} {t}"), move |s| s.get(id).map(|p| (PAINT, Out(s.paint(p, Some(me))))));
            }
            SWITCH => {
                let (id, open) = (b.u32().ok_or(BAD)?, b.u8().filter(|o| *o <= 1).ok_or(BAD)? == 1);
                let p = s.get(id).ok_or(LOST)?;
                if p.by != me { return Err((shelf::NOT_HIS, 0)); }
                if p.open == open { return Ok(Some((PAINT, Out(s.paint(p, Some(me)))))); }
                change()?;
                self.change(i, nr, req, Book::Paints, format!("{} {id}", if open { "open" } else { "closed" }), move |s| s.get(id).map(|p| (PAINT, Out(s.paint(p, Some(me))))));
            }
            DELETE => {
                let id = b.u32().ok_or(BAD)?;
                if s.get(id).ok_or(LOST)?.by != me { return Err((shelf::NOT_HIS, 0)); }
                self.change(i, nr, req, Book::Paints, format!("gone {id} {t} maker"), |_| Some((DONE, Out::default())));
            }
            SAY => {
                let (id, text) = (b.u32().ok_or(BAD)?, b.blob().ok_or(BAD)?);
                s.get(id).ok_or(LOST)?;
                let text = looks::tidy(text, shelf::NOTE).ok_or((shelf::WORDS, 0))?;
                s.may_say(me, t)?;
                let cid = s.next_note;
                s.next_note += 1;
                self.change(i, nr, req, Book::Notes, format!("note {cid} {id} {t} {name} {text}"), move |s| { let p = s.get(id)?; s.note(cid)?; Some((NOTED, s.notes_of(p, 0, 1, Some(cid), Some(me)))) });
            }
            UNSAY => {
                let cid = b.u32().ok_or(BAD)?;
                let by = s.may_unsay(me, cid)?;
                self.change(i, nr, req, Book::Notes, format!("gone {cid} {t} {by}"), |_| Some((DONE, Out::default())));
            }
            REPORT => {
                let (id, cid) = (b.u32().ok_or(BAD)?, b.u32().ok_or(BAD)?);
                s.may_report(me, id, cid)?;
                change()?;
                self.change(i, nr, req, Book::Reports, format!("report {id} {cid} {t} {name}"), |_| Some((DONE, Out::default())));
            }
            _ => return Err(BAD),
        }
        Ok(None)
    }

    /// Something for the disk; `then` when it is there.
    fn give(&mut self, work: Work, then: impl FnOnce(&mut Show, Instant, Result<(), u32>) + std::marker::Send + 'static) {
        self.jobs += 1;
        // the thread that writes never ends (`write_all`); if it does, everybody who waits for it hears that it did not work
        if let Err(e) = self.disk.send(Job { work, then: Some(Box::new(then)) }) { self.jobs -= 1; if let Some(then) = e.0.then { then(self, Instant::now(), Err(shelf::TROUBLE)); } }
    }
    /// A line of his. When it is on the disk it counts, and he hears what came of it.
    fn change(&mut self, i: usize, nr: u64, req: u32, book: Book, line: String, say: impl FnOnce(&Shelf) -> Option<(u8, Out)> + std::marker::Send + 'static) {
        if let Some(v) = &mut self.all[i] { v.writes = true; }
        let l = line.clone();
        self.give(Work::Lines(book, line), move |show, now, r| {
            if r.is_ok() { show.wrote(book, &l); }
            let Some(i) = show.find(nr) else { return };
            if let Some(v) = &mut show.all[i] { v.writes = false; }
            match (r, show.shelf.as_ref().and_then(say)) { (Ok(()), Some((kind, o))) => show.send(now, i, kind, req, &o), (Ok(()), None) => show.refuse(now, i, req, (shelf::GONE, 0)), (Err(c), _) => show.refuse(now, i, req, (c, 0)) }
        });
    }

    /// Once a second: is there a text file that is mostly about what is over?
    fn grown(&mut self, now: Instant) {
        self.paces.retain(|_, p| !p.over(now));
        if self.renewing || self.failed.is_some_and(|t| now.saturating_duration_since(t) < Duration::from_secs(600)) { return; }
        if let Some(s) = self.shelf.as_ref().filter(|_| self.due.is_none()) { self.due = shelf::BOOKS.iter().map(|b| b.0).find(|b| s.due(*b)); }
    }
    /// Then it is written anew, as soon as every line that was given to the disk is there: only then what is known here and what is in the file is the same. Until then nobody gets an answer (it takes as long
    /// as the disk does for one line), so no new ones come. Lines from now on go to the disk after it.
    fn anew(&mut self, now: Instant) {
        let (Some(book), Some(s), 0) = (self.due, self.shelf.as_ref(), self.jobs) else { return };
        self.due = None;
        match s.draft(&self.dir, book) {
            Ok(n) => {
                self.renewing = true;
                self.give(Work::Anew(book), move |show, now, r| {
                    show.renewing = false;
                    if r.is_err() { show.failed = Some(now); return; }
                    if let Some(s) = &mut show.shelf { s.swapped(book, n); }
                    log(&format!("showcase: {} is written anew, {} lines instead of {}", book.name(), n.1, n.0));
                });
            }
            Err(e) => { log(&format!("THE SHOWCASE CANNOT WRITE {} ANEW: {e}", book.name())); self.failed = Some(now); }
        }
    }

    /// This line is on the disk now. False: it is about something that is not there.
    fn wrote(&mut self, book: Book, line: &str) -> bool {
        let known = self.shelf.as_mut().is_some_and(|s| s.line(book, line));
        // the files go when it is written that they are gone, never before
        let gone = line.strip_prefix("gone ").filter(|_| book == Book::Paints).and_then(|l| l.split(' ').next()?.parse().ok());
        if let Some(id) = gone { self.give(Work::Delete(id), |_, _, _| {}); }
        known
    }

    /// A piece of his paint job.
    fn part(&mut self, now: Instant, i: usize, req: u32, b: &mut In) {
        let Some(v) = &mut self.all[i] else { return };
        let Some(u) = v.up.as_mut().filter(|u| u.req == req) else { return };       // of one that was refused: some of it was on the way already
        let (at, whole) = (b.u32(), u.size.iter().sum::<usize>());
        if at != Some(u.data.len() as u32) || b.0.is_empty() || u.data.len() + b.0.len() > whole { self.drop_up(i); return self.refuse(now, i, req, (E_BAD_REQUEST, 0)); }
        u.data.extend(b.0);
        u.moved = now;
        if u.data.len() < whole { return; }
        let Some(u) = v.up.take() else { return };
        let (Some(s), Some(me), nr) = (&mut self.shelf, v.me, v.nr) else { return };
        let t = wall();
        // it took a while: is it still allowed?
        if let Err(why) = s.may_share(me, &u.sha, whole as u64, t) { self.coming.remove(&u.sha); return self.refuse(now, i, req, why); }
        let id = s.next_paint;
        s.next_paint += 1;
        let line = format!("paint {id} {t} {} {} {} {} {} {} {} {} {}", s.name(me), u.car, if u.open { "open" } else { "closed" }, hex(&u.beneath), u.size[0], u.size[1], u.size[2], hex(&u.sha), u.title);
        v.writes = true;
        let (l, sha) = (line.clone(), u.sha);
        self.give(Work::Share { id, line, big: u.size[0], small: u.size[1], car: u.car, sha, data: u.data }, move |show, now, r| {
            show.coming.remove(&sha);
            if r.is_ok() { if let Some(s) = &mut show.shelf { s.line(Book::Paints, &l); log(&format!("showcase: {} shared number {id}", s.name(me))); } }
            let Some(i) = show.find(nr) else { return };
            if let Some(v) = &mut show.all[i] { v.writes = false; }
            match (r, show.shelf.as_ref().and_then(|s| s.get(id).map(|p| Out(s.paint(p, Some(me)))))) { (Ok(()), Some(o)) => show.send(now, i, SHARED, req, &o), (Ok(()), None) => show.refuse(now, i, req, (shelf::GONE, 0)), (Err(c), _) => show.refuse(now, i, req, (c, 0)) }
        });
    }

    // ---- the owner's side --------------------------------------------------------------------------------------------

    /// The file that opens and closes it, and the orders beside it.
    fn look(&mut self, now: Instant) {
        let was = self.on;
        match fs::read_to_string(&self.file) {
            Ok(s) => match s.lines().map(|l| l.trim_matches(|c: char| c.is_whitespace() || c == '\u{feff}')).find(|l| !l.is_empty() && !l.starts_with('#')) { Some("on") => self.on = true, Some("off") => self.on = false, _ => {} },
            Err(e) if e.kind() == ErrorKind::NotFound => self.on = false,
            Err(_) => {}
        }
        if self.shelf.is_none() && (self.on || self.dir.exists()) && self.tried.is_none_or(|t| now.saturating_duration_since(t) >= Duration::from_secs(60)) {
            match Shelf::open(&self.dir) {
                Ok(s) => { (self.orders, self.tried) = (s.done, None); self.shelf = Some(s); }
                Err(e) => { self.tried = Some(now); log(&format!("THE SHOWCASE STAYS CLOSED, ITS FOLDER CANNOT BE USED: {e}")); }
            }
        }
        let open = self.on && self.shelf.is_some();
        if open != self.open.swap(open, Ordering::Relaxed) {
            log(if open { "the showcase is open" } else { "the showcase is closed" });
            if !open { for i in 0..self.all.len() { if self.all[i].is_some() { self.end(now, i, &no((shelf::CLOSED, 0))); } } }
        }
        if was != self.on { self.ordered = true; }
        self.carry_out();
    }
    fn carry_out(&mut self) {
        let Some(s) = &mut self.shelf else { return };
        let Ok(l) = fs::read(self.file.with_file_name("showcase_orders")) else { return };
        let (mut orders, t) = (vec![], wall());
        for x in String::from_utf8_lossy(&l).split_inclusive('\n').filter(|l| l.ends_with('\n')) {
            let w: Vec<&str> = x.split_whitespace().collect();
            let Some(n) = w.first().and_then(|n| n.parse::<u64>().ok()).filter(|n| *n > self.orders) else { continue };
            self.orders = n;
            let id = |k: usize| w.get(k).and_then(|n| n.parse::<u32>().ok());
            let line = match (w.get(1).copied(), id(2), id(3), w.len()) {
                (Some("remove"), Some(id), None, 3) => Some((Book::Paints, format!("gone {id} {t} us"))),
                (Some("removenote"), Some(id), Some(cid), 4) if s.note(cid).is_none_or(|n| n.paint == id) => Some((Book::Notes, format!("gone {cid} {t} us"))),
                (Some("keep"), Some(id), None, 3) => Some((Book::Reports, format!("kept {id} 0 {t}"))),
                (Some("keepnote"), Some(id), Some(cid), 4) => Some((Book::Reports, format!("kept {id} {cid} {t}"))),
                _ => None,
            };
            if line.is_none() { log(&format!("showcase: an order nobody understands: {}", x.trim().escape_debug())); }
            // what is not there is as good as done
            orders.push((n, line.filter(|_| id(2).is_some_and(|i| s.knows(i)))));
        }
        for (n, line) in orders {
            if let Some((book, l)) = line {
                let line = l.clone();
                self.give(Work::Lines(book, l), move |show, _, r| {
                    log(&format!("showcase, by hand: {line}{}", if r.is_err() { ": COULD NOT BE WRITTEN" } else { "" }));
                    if r.is_ok() { show.wrote(book, &line); }
                });
            }
            let done = format!("done {n}");
            self.give(Work::Lines(Book::Reports, done.clone()), move |show, _, r| { if let Some(s) = show.shelf.as_mut().filter(|_| r.is_ok()) { s.line(Book::Reports, &done); } show.ordered = true; });
        }
    }
    fn review(&mut self, now: Instant) {
        if !self.ordered && self.reviewed.is_some_and(|t| now.saturating_duration_since(t) < Duration::from_secs(5)) { return; }
        let Some(s) = self.shelf.as_mut().filter(|s| s.news || self.ordered || self.reviewed.is_none()) else { return };
        (s.news, self.ordered, self.reviewed) = (false, false, Some(now));
        let t = s.review(self.on);
        if t != self.told { self.told = t.clone(); self.give(Work::Review(t), |show, _, r| if r.is_err() { show.told.clear(); }); }
    }
}

// ---- the thread that writes ------------------------------------------------------------------------------------------

/// Takes all there is to do, writes it down, waits for the disk once for all of it, and says so. A mistake in it costs what it was about and nothing else.
fn write_all(dir: &Path, work: &Receiver<Job>, say: &Sender<(Then, Result<(), u32>)>) {
    sys::give_way();
    while let Ok(first) = work.recv() {
        let jobs: Vec<Job> = std::iter::once(first).chain(work.try_iter().take(63)).collect();
        let mut done: Vec<(Option<Then>, Result<(), u32>, Option<(Book, u32)>)> = vec![];
        let mut lines: HashMap<&'static str, (Book, String)> = HashMap::new();
        for j in jobs {
            let (r, book) = catch_unwind(AssertUnwindSafe(|| match j.work {
                Work::Lines(b, l) => { let t = &mut lines.entry(b.name()).or_insert_with(|| (b, String::new())).1; t.push_str(&l); t.push('\n'); (Ok(()), Some((b, 0))) }
                Work::Share { id, line, big, small, car, sha, data } => match bring_in(dir, id, big, small, car, &sha, &data) {
                    Ok(()) => { let t = &mut lines.entry(Book::Paints.name()).or_insert_with(|| (Book::Paints, String::new())).1; t.push_str(&line); t.push('\n'); (Ok(()), Some((Book::Paints, id))) }
                    Err(c) => (Err(c), None),
                },
                Work::Delete(id) => { for f in shelf::files(dir, id) { let _ = fs::remove_file(f); } (Ok(()), None) }
                // nothing for this file is in `lines` yet: `anew` waits for that
                Work::Anew(b) => (shelf::swap(dir, b).map_err(|e| { log(&format!("THE SHOWCASE CANNOT WRITE {} ANEW: {e}", b.name())); shelf::TROUBLE }), None),
                Work::Review(t) => (shelf::write_file(&dir.join("review"), t.as_bytes()).map_err(|_| shelf::TROUBLE), None),
            })).unwrap_or_else(|_| { log("a mistake in the Showcase's writing, see the lines before"); (Err(shelf::TROUBLE), None) });
            done.push((j.then, r, book));
        }
        let mut bad: HashSet<&'static str> = HashSet::new();
        for (b, t) in lines.values() { if let Err(e) = shelf::append(dir, *b, t) { log(&format!("THE SHOWCASE CANNOT WRITE {}: {e}", b.name())); bad.insert(b.name()); } }
        for (then, r, book) in done {
            let r = match book { Some((b, id)) if bad.contains(b.name()) => { if id != 0 { for f in shelf::files(dir, id) { let _ = fs::remove_file(f); } } Err(shelf::TROUBLE) } _ => r };
            if let Some(then) = then { if say.send((then, r)).is_err() { return; } }
        }
    }
}
/// The three files of a new paint job, looked at and written; all of them or none.
fn bring_in(dir: &Path, id: u32, big: usize, small: usize, car: u16, sha: &[u8; 32], d: &[u8]) -> Result<(), u32> {
    let (a, rest) = d.split_at(big);
    let (b, c) = rest.split_at(small);
    if !looks::jpeg(a, looks::BIG, false) || !looks::jpeg(b, looks::SMALL, false) { return Err(shelf::PICTURE); }
    if sha256(&[c]) != *sha || !looks::cdz(c, car) { return Err(shelf::PAINT); }
    // the register of names lies on the same disk: it must never be the Showcase that leaves no room for it
    if sys::free(dir).is_some_and(|n| n < shelf::LEFT) { log("THE SHOWCASE TAKES NOTHING MORE: the disk is nearly full"); return Err(shelf::NO_ROOM); }
    let to = shelf::files(dir, id);
    let r = to.iter().zip([a, b, c]).try_for_each(|(f, d)| shelf::write_file(f, d)).and_then(|()| shelf::settle(&shelf::pics(dir)));
    r.map_err(|e| {
        log(&format!("THE SHOWCASE CANNOT KEEP A PAINT JOB: {e}"));
        for f in &to { let _ = fs::remove_file(f); }
        if e.kind() == ErrorKind::StorageFull { shelf::NO_ROOM } else { shelf::TROUBLE }
    })
}
