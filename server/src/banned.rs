// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! Who is kept out. The list is a file, one line for each: NAME, until when (seconds since 1970, or "forever"), why. It is looked at again every second, so nothing is restarted for it (deploy/README.md,
//! "Keep somebody out"). His game tells him why and for how long.
//!
//! There are no accounts, and a name is changed in a moment. So what a banned name comes with is kept out as well, whatever name is on it next time:
//! * his PC, for good. The game says what it is (np_pcid.c): up to four numbers of 16 bytes that mean nothing to anybody else;
//! * his house (the public address), until `STAY` after he was last seen there: public addresses go from hand to hand.
//! A PC that only came from such a house may be his with a new name, or his brother's: it is kept out as long as the house, wherever it comes from, but its other houses are not.
//!
//! In the folder `keep` lie `known` (the above, so that a restart forgets nothing; nobody but the banned is in it) and `status` (who is here, for deploy/bans.sh).

use crate::log::log;
use crate::players::{house, name_ok};
use crate::sha::{hex, unhex};
use std::collections::HashMap;
use std::fmt::Write;
use std::net::IpAddr;
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

pub type Pc = [u8; 16];
const STAY: u64 = 7 * 86400;
/// So many PCs and houses of one name; the oldest go. Whoever makes up a new PC every time throws out only his own.
const MARKS: usize = 64;
/// Of so many who were here it is remembered (only in memory) where they came from: whoever is banned when he has left already is known all the same.
const SEEN: usize = 20_000;
const TRIES: usize = 100;
/// The longest reason. In UTF-8 it fits into a frame in any case.
const WHY: usize = 160;

#[derive(Clone, Copy, PartialEq, Eq, Hash, Debug)]
enum Mark { House(IpAddr), Pc(Pc) }
/// What stands behind a name on the list. `until`: seconds since 1970.
#[derive(Clone, PartialEq, Debug)]
struct Ban { until: Option<u64>, why: String }
/// `sure`: he came with a banned name, or on a PC that did.
struct Known { name: String, last: u64, sure: bool }
struct Seen { marks: Vec<Mark>, when: u64 }
/// Somebody with another name who was kept out: is he one of the banned?
struct Try { name: String, of: String, when: u64, pc: bool }

#[derive(Default)]
pub struct Banned {
    pub file: Option<PathBuf>,
    pub keep: Option<PathBuf>,
    clock: Option<(Instant, u64)>,
    read: Option<(Instant, String)>,        // when, and what it said
    names: HashMap<String, Ban>,            // in small letters
    ends: Option<u64>,                      // when the next of them is over
    marks: HashMap<Mark, Known>,
    seen: HashMap<String, Seen>,
    tries: Vec<Try>,
    new: bool,                              // a PC or a house more
    dirty: bool,
    saved: Option<Instant>,
    status: String,
}

/// In one go, or not at all: whoever reads it never gets half of it.
pub fn write(dir: &Path, name: &str, s: &str) {
    let (a, b) = (dir.join(format!("{name}.new")), dir.join(name));
    if let Err(e) = std::fs::write(&a, s).and_then(|()| std::fs::rename(&a, &b)) { log(&format!("{} cannot be written: {e}", b.display())); }
}
/// A line of the list. None: there is nobody in it.
fn line(l: &str) -> Option<(&str, Ban)> {
    let l = l.trim_matches(|c: char| c.is_whitespace() || c == '\u{feff}');
    let (name, more) = l.split_once(char::is_whitespace).unwrap_or((l, ""));
    if name.is_empty() || name.starts_with('#') { return None; }
    let more = more.trim_start();
    let more = if more.starts_with('#') { "" } else { more };      // for whoever looks after the server, not for him
    let (first, rest) = more.split_once(' ').unwrap_or((more, ""));
    let (until, why) = match first.parse() { Ok(t) => (Some(t), rest), Err(_) if first == "forever" => (None, rest), Err(_) => (None, more) };
    Some((name, Ban { until, why: why.trim().chars().filter(|c| !c.is_control()).take(WHY).collect() }))
}

impl Banned {
    /// Seconds since 1970, by the clock of whoever calls (the tests have one of their own).
    pub fn wall(&mut self, now: Instant) -> u64 {
        let c = self.clock.get_or_insert_with(|| (now, SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_secs())));
        c.1 + now.saturating_duration_since(c.0).as_secs()
    }

    /// Looks at the file. True: there is something more on the list, so those who are here have to be looked at.
    pub fn look(&mut self, now: Instant) -> bool {
        let Some(f) = self.file.clone() else { return false };
        let new = std::mem::take(&mut self.new);
        if self.read.as_ref().is_some_and(|(t, _)| now.saturating_duration_since(*t) < Duration::from_secs(1)) { return new; }
        let first = self.read.is_none();
        if first { self.load(); }
        let old = self.read.take().map_or(String::new(), |r| r.1);
        // gone or empty for a moment, while somebody writes it: what it said before still counts. Whoever takes the last name out leaves a line with # in it
        let text = match std::fs::read(f) {
            Ok(b) if !b.is_empty() || first => String::from_utf8_lossy(&b).into_owned(),
            Ok(_) => old.clone(),
            Err(e) => { if first { log(&format!("the list of the banned cannot be read, so nobody is kept out: {e}")); } old.clone() }
        };
        let t = self.wall(now);
        let other = text != old || self.ends.is_some_and(|e| t >= e);
        if other { self.list(&text, t); }
        self.read = Some((now, text));
        if self.dirty && self.saved.is_none_or(|t| now.saturating_duration_since(t) >= Duration::from_secs(5)) { self.save(now); }
        other || new
    }
    fn list(&mut self, text: &str, t: u64) {
        let had = std::mem::take(&mut self.names);
        for (n, b) in text.lines().filter_map(line) {
            if !name_ok(n.as_bytes()) { log(&format!("the list of the banned: \"{}\" cannot be a player's name", n.escape_debug())); }
            else if b.until.is_none_or(|u| u > t) { self.names.insert(n.to_ascii_lowercase(), b); }
        }
        self.ends = self.names.values().filter_map(|b| b.until).min();
        log(&format!("{} on the list of the banned", self.names.len()));
        // who is off the list is let in, and so are his house and his PC
        let names = &self.names;
        // but what is known of him is remembered like that of everybody else, in case it was a slip
        for (m, k) in self.marks.iter().filter(|(_, k)| k.sure && !names.contains_key(&k.name)) {
            let s = self.seen.entry(k.name.clone()).or_insert(Seen { marks: vec![], when: 0 });
            s.marks.push(*m); s.when = s.when.max(k.last);
        }
        self.marks.retain(|_, k| names.contains_key(&k.name));
        self.tries.retain(|t| names.contains_key(&t.of) && !names.contains_key(&t.name.to_ascii_lowercase()));
        self.dirty = true;
        let more: Vec<String> = self.names.keys().filter(|n| !had.contains_key(*n)).cloned().collect();
        for n in more { if let Some(s) = self.seen.remove(&n) { for m in s.marks { self.learn(m, &n, s.when, true); } } }
    }

    fn learn(&mut self, m: Mark, name: &str, when: u64, sure: bool) {
        let end = |n: &str| self.names.get(n).map_or(0, |b| b.until.unwrap_or(u64::MAX));
        let longer = |k: &Known| end(name) > end(&k.name);
        if let Some(k) = self.marks.get(&m) {
            // whoever is banned for good must not get his PC free with the name of somebody whose ban is over tomorrow
            let of = if !k.sure || longer(k) { name.to_string() } else { k.name.clone() };
            // an unsure one stays as it is, so it ends some day. For an hour more or less nothing has to be written
            if sure && (!k.sure || k.name != of || when > k.last + 3600) { let last = when.max(k.last); self.marks.insert(m, Known { name: of, last, sure }); self.dirty = true; }
            return;
        }
        let l = || self.marks.iter().filter(|(_, k)| k.name == name);
        if l().count() >= MARKS { if let Some(o) = l().min_by_key(|(_, k)| (k.sure, k.last)).map(|(o, _)| *o) { self.marks.remove(&o); } }
        self.marks.insert(m, Known { name: name.into(), last: when, sure });
        (self.new, self.dirty) = (true, true);
    }

    /// Is this name on the list?
    pub fn listed(&self, name: &str) -> bool { self.names.contains_key(&name.to_ascii_lowercase()) }

    /// Is he kept out? What he comes with is known from now on. Some: for how many seconds yet (0: for good), and why.
    pub fn is(&mut self, now: Instant, name: &str, from: IpAddr, pcs: &[Pc]) -> Option<(u32, String)> {
        let (low, t) = (name.to_ascii_lowercase(), self.wall(now));
        let home = Mark::House(house(from));
        let counts = |m: &Mark| self.marks.get(m).filter(|k| k.sure && matches!(m, Mark::Pc(_)) || t < k.last + STAY);
        let pc = pcs.iter().filter_map(|p| counts(&Mark::Pc(*p))).max_by_key(|k| k.sure);
        let (of, sure, by_pc) = if self.names.is_empty() { (None, false, false) }
            else if self.names.contains_key(&low) { (Some(low.clone()), true, false) }
            else if let Some(k) = pc { (Some(k.name.clone()), k.sure, true) }
            else { (counts(&home).map(|k| k.name.clone()), false, false) };
        let marks = pcs.iter().map(|p| Mark::Pc(*p));
        let of = of?;
        let says = self.names.get(&of).map_or((0, String::new()), |b| (b.until.map_or(0, |u| u.saturating_sub(t).clamp(1, u32::MAX as u64) as u32), b.why.clone()));
        let first = !self.marks.contains_key(&home);
        for m in marks { self.learn(m, &of, t, sure); }
        if sure { self.learn(home, &of, t, true); }
        let by_pc = by_pc && sure;      // else the PC is only known from that house
        if low == of { if first { log(&format!("{name} is banned and kept out")); } return Some(says); }
        match self.tries.iter_mut().find(|t| t.name == name && t.of == of) {
            Some(y) => { self.dirty |= t > y.when + 3600 || by_pc && !y.pc; (y.when, y.pc) = (t, y.pc || by_pc); }
            None => {
                log(&format!("{name} is kept out: {} of {of}, who is banned", if by_pc { "on the PC" } else { "from the house" }));
                if self.tries.len() >= TRIES { self.tries.remove(0); }
                self.tries.push(Try { name: name.into(), of, when: t, pc: by_pc });
                self.dirty = true;
            }
        }
        Some(says)
    }

    /// He was let in: what he came with is remembered, in case he is banned one day.
    pub fn came(&mut self, now: Instant, name: &str, from: IpAddr, pcs: &[Pc]) {
        let (low, when) = (name.to_ascii_lowercase(), self.wall(now));
        if self.seen.len() >= SEEN && !self.seen.contains_key(&low) { if let Some(k) = self.seen.iter().min_by_key(|(_, s)| s.when).map(|(k, _)| k.clone()) { self.seen.remove(&k); } }
        self.seen.insert(low, Seen { marks: pcs.iter().map(|p| Mark::Pc(*p)).chain([Mark::House(house(from))]).collect(), when });
    }

    // ---- the folder ----------------------------------------------------------------------------------------------------

    fn save(&mut self, now: Instant) {
        let t = self.wall(now);
        (self.dirty, self.saved) = (false, Some(now));
        let Some(dir) = &self.keep else { return };
        self.marks.retain(|m, k| k.sure && matches!(m, Mark::Pc(_)) || t < k.last + STAY);
        let mut s = String::new();
        for (m, k) in &self.marks {
            let _ = match m { Mark::House(a) => write!(s, "house {a}"), Mark::Pc(p) => write!(s, "pc {}", hex(p)) };
            let _ = writeln!(s, " {} {} {}", k.name, k.last, k.sure as u8);
        }
        for t in &self.tries { let _ = writeln!(s, "try {} {} {} {}", t.name, t.of, t.when, t.pc as u8); }
        write(dir, "known", &s);
    }
    fn load(&mut self) {
        let Some(s) = self.keep.as_ref().and_then(|d| std::fs::read_to_string(d.join("known")).ok()) else { return };
        for l in s.lines() {
            let w: Vec<&str> = l.split(' ').collect();
            let [kind, what, name, last, sure] = w[..] else { continue };
            let (Ok(last), sure) = (last.parse(), sure == "1") else { continue };
            let m = match kind {
                "house" => what.parse().ok().map(Mark::House),
                "pc" => unhex(what).map(Mark::Pc),
                "try" => { self.tries.push(Try { name: what.into(), of: name.into(), when: last, pc: sure }); None }
                _ => None,
            };
            if let Some(m) = m { self.marks.insert(m, Known { name: name.into(), last, sure }); }
        }
    }
    /// For whoever looks after the server: `here` are lines about those who are on. Written only if something is another.
    pub fn tell(&mut self, here: String) {
        let Some(dir) = &self.keep else { return };
        let s = self.tries.iter().fold(here, |mut s, t| { let _ = writeln!(s, "try {} {} {} {}", t.name, t.of, t.when, if t.pc { "pc" } else { "house" }); s });
        if s != self.status { write(dir, "status", &s); self.status = s; }
    }
}
