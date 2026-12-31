// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! What is in the Showcase, and the folder `keep/showcase` it lies in. No sockets and no clock in here.
//!
//! Five text files, a line for everything that ever happened, the newest last. They are read once, at the start; from then on what is written into them and what is known here is changed by the same line
//! (`line`), so a restart finds exactly what was there before. They can be put right with any editor while the server is stopped: a line that nobody understands is passed over and said in the log.
//! ```text
//! paints    paint ID TIME CREATOR CAR open|closed BENEATH LENGTHS(picture small paint) SHA256-OF-THE-PAINT-FILE TITLE
//!           open ID   closed ID   gone ID TIME maker|us       (us: this paint file never comes in again)
//! votes     vote ID NAME STARS TIME                           (his last one counts)
//! loads     load ID NAME TIME
//! notes     note CID ID TIME NAME TEXT      gone CID TIME maker|creator|us      next CID
//! reports   report ID CID TIME NAME         kept ID CID TIME (settled)          done NUMBER (the last order from deploy/show.sh)        CID 0: the paint job itself
//! ```
//! `pics/12.jpg`, `12s.jpg`, `12.cdz`: picture, small picture and paint of number 12. They are whole and on the disk before there is a line about them, and the line is on the disk before anybody hears "it is
//! there". Whatever a power cut leaves half done is a file without a line or a last line without an end: both go at the next start. TIME: seconds since 1970. No address of anybody is in here.
//!
//! None of them grows for ever: when most of a file is about what is over (`due`), it is written anew with what is true now (`draft`, `swap`), also while the server runs; how it was stays beside it (`votes.1`).
//! They are read a line at a time, and what is known of them may only take so much memory (`HELD`): the matches live in the same container.

use crate::log::log;
use crate::sha::{hex, unhex};
use crate::wire::Out;
use std::collections::{BTreeMap, HashMap, HashSet, VecDeque};
use std::fs;
use std::io::{self, BufRead, Write};
use std::path::{Path, PathBuf};

/// Of one player: paint jobs in all and within a day, seconds between two comments, comments within a day.
pub const PAINTS: usize = 30;
pub const PAINTS_A_DAY: usize = 10;
pub const NOTE_EVERY: u64 = 20;
pub const NOTES_A_DAY: usize = 60;
const DAY: u64 = 86400;
/// All pictures and paint files together.
pub const ROOM: u64 = 8 << 30;
/// And so much of the disk stays free, whatever else is on it.
pub const LEFT: u64 = 2 << 30;
pub const TITLE: usize = 24;
pub const NOTE: usize = 200;
/// Bytes that all this may take in memory, as `held` counts them: above the first nobody can add anything, and with more than the second it does not open. The container has 256 MB, and the matches are in it.
pub const HELD: usize = 96 << 20;
const TOO_MUCH: usize = 128 << 20;
/// No line of ours is as long as this.
const LONG: usize = 4096;
/// A file is not worth being written anew before it has so many lines that say nothing any more.
const SPARE: usize = 1000;
/// "Top rated": as if everybody's paint job had these votes already. So one single vote of 5 stars does not lead.
const BEFORE: (f64, f64) = (5.0, 2.5);
/// So many lines are in `review`.
const REVIEW: usize = 300;

// Why something is not done (wire: `REFUSED`), and for how many seconds it is not.
pub type Not = (u32, u32);
pub const CLOSED: u32 = 100;
pub const FULL: u32 = 101;
pub const NO_NAME: u32 = 102;
pub const GONE: u32 = 103;
pub const NOT_OPEN: u32 = 104;
pub const SAME: u32 = 105;
pub const TAKEN_OUT: u32 = 106;
pub const ENOUGH: u32 = 107;
pub const TODAY: u32 = 108;
pub const WAIT: u32 = 109;
pub const NOTES_TODAY: u32 = 110;
pub const OWN: u32 = 111;
pub const WORDS: u32 = 112;
pub const PICTURE: u32 = 113;
pub const PAINT: u32 = 114;
pub const NO_ROOM: u32 = 115;
pub const TROUBLE: u32 = 116;
pub const ALREADY: u32 = 117;
pub const TOO_FAST: u32 = 118;
pub const NOT_HIS: u32 = 119;

/// The text files.
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Book { Paints, Votes, Loads, Notes, Reports }
pub const BOOKS: [(Book, &str); 5] = [(Book::Paints, "paints"), (Book::Votes, "votes"), (Book::Loads, "loads"), (Book::Notes, "notes"), (Book::Reports, "reports")];
impl Book { pub fn name(self) -> &'static str { BOOKS[self as usize].1 } }

type Who = u32;
/// Bytes of one who has reported something.
const TOLD: usize = 12;
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum State { Here, ByMaker, ByUs }
pub struct Paint {
    pub id: u32, pub when: u64, pub by: Who, pub car: u16, pub open: bool, pub beneath: [u8; 10], pub size: [u32; 3], pub sha: [u8; 32], pub title: Box<str>, pub state: State,
    lost: bool,                         // one of its files is not there
    votes: Vec<(Who, u8, u32)>, sum: u32,
    loads: Vec<(Who, u32)>,             // in the order of the names, for a quick look
    notes: Vec<u32>,
    told: Vec<(Who, u32)>, reports: u32, // who has ever reported it; how many of them since it was settled
}
pub struct Note { pub paint: u32, pub when: u64, pub by: Who, text: Box<str>, told: Vec<(Who, u32)>, reports: u32 }
impl Paint {
    pub fn here(&self) -> bool { self.state == State::Here && !self.lost }
    fn stars(&self) -> u16 { if self.votes.is_empty() { 0 } else { ((200 * self.sum as u64 / self.votes.len() as u64 + 1) / 2) as u16 } }
    fn weight(&self) -> f64 { if self.votes.is_empty() { 0.0 } else { (self.sum as f64 + BEFORE.0 * BEFORE.1) / (self.votes.len() as f64 + BEFORE.0) } }
}

#[derive(Default)]
pub struct Shelf {
    names: Vec<Box<str>>, by_name: HashMap<String, Who>,
    paints: Vec<Paint>,                 // in the order of their numbers
    by_sha: HashMap<[u8; 32], usize>,
    notes: BTreeMap<u32, Note>,
    said: HashMap<Who, VecDeque<u64>>,  // when somebody wrote his comments of the last day
    pub next_paint: u32,
    pub next_note: u32,
    pub done: u64,
    pub bytes: u64,
    lines: [usize; 5],                  // in each of the text files
    odd: [usize; 5],                    // and so many of them nobody understands: a file with some is left as it is
    texts: usize,                       // bytes of the comments, and of who has reported them
    /// Something the owner's window shows is another one now.
    pub news: bool,
}

pub fn pics(dir: &Path) -> PathBuf { dir.join("pics") }
/// The three files of a paint job: picture, small picture, paint.
pub fn files(dir: &Path, id: u32) -> [PathBuf; 3] { [format!("{id}.jpg"), format!("{id}s.jpg"), format!("{id}.cdz")].map(|f| pics(dir).join(f)) }

impl Shelf {
    fn who(&mut self, name: &str) -> Who {
        let low = name.to_ascii_lowercase();
        if let Some(w) = self.by_name.get(&low) { return *w; }
        self.names.push(name.into());
        self.by_name.insert(low, self.names.len() as Who - 1);
        self.names.len() as Who - 1
    }
    /// The number this player has in here, whether he did anything yet or not.
    pub fn player(&mut self, name: &str) -> Who { self.who(name) }
    pub fn name(&self, w: Who) -> &str { &self.names[w as usize] }
    fn at(&self, id: u32) -> Option<usize> { self.paints.binary_search_by_key(&id, |p| p.id).ok() }
    pub fn get(&self, id: u32) -> Option<&Paint> { self.at(id).map(|i| &self.paints[i]).filter(|p| p.here()) }
    /// Is or was there one with this number, that we have not taken out ourselves?
    pub fn knows(&self, id: u32) -> bool { self.at(id).is_some_and(|i| self.paints[i].state != State::ByUs) }
    pub fn note(&self, cid: u32) -> Option<&Note> { self.notes.get(&cid) }
    pub fn count(&self) -> usize { self.paints.iter().filter(|p| p.here()).count() }

    /// Something that happened: from a file at the start, or just written into one. False: not a line of ours.
    pub fn line(&mut self, book: Book, l: &str) -> bool {
        self.lines[book as usize] += 1;
        let known = self.take(book, l).is_some();
        if !known { self.odd[book as usize] += 1; }
        known
    }
    fn take(&mut self, book: Book, l: &str) -> Option<()> {
        let l = l.trim_end_matches('\r');
        if l.is_empty() || l.starts_with('#') { return Some(()); }
        self.news = true;
        let (word, rest) = l.split_once(' ')?;
        let w: Vec<&str> = rest.split(' ').collect();
        let named = |n: &str| crate::players::name_ok(n.as_bytes());
        match (book, word, &w[..]) {
            (Book::Paints, "paint", _) => {
                let w: Vec<&str> = rest.splitn(11, ' ').collect();
                let [id, when, by, car, open, beneath, a, b, c, sha, title] = w[..] else { return None };
                let (id, when, car, beneath, sha): (u32, u64, u16, [u8; 10], [u8; 32]) = (id.parse().ok()?, when.parse().ok()?, car.parse().ok()?, unhex(beneath)?, unhex(sha)?);
                let size = [a.parse().ok()?, b.parse().ok()?, c.parse().ok()?];
                if id == 0 || id == u32::MAX || !named(by) || !matches!(open, "open" | "closed") || title.is_empty() || self.at(id).is_some() { return None; }
                let p = Paint { id, when, by: self.who(by), car, open: open == "open", beneath, size, sha, title: title.into(), state: State::Here, lost: false, votes: vec![], sum: 0, loads: vec![], notes: vec![], told: vec![], reports: 0 };
                self.bytes += size.iter().map(|s| *s as u64).sum::<u64>();
                self.next_paint = self.next_paint.max(id + 1);
                let i = self.paints.partition_point(|p| p.id < id);
                self.paints.insert(i, p);
                if i + 1 == self.paints.len() { self.by_sha.insert(sha, i); } else { self.by_sha = self.paints.iter().enumerate().map(|(i, p)| (p.sha, i)).collect(); }
            }
            (Book::Paints, "open" | "closed", [id]) => { let i = self.at(id.parse().ok()?)?; self.paints[i].open = word == "open"; }
            (Book::Paints, "gone", [id, when, by]) => {
                let (i, _) = (self.at(id.parse().ok()?)?, when.parse::<u64>().ok()?);
                let state = match *by { "maker" => State::ByMaker, "us" => State::ByUs, _ => return None };
                let p = &mut self.paints[i];
                if p.state == State::Here { self.bytes -= p.size.iter().map(|s| *s as u64).sum::<u64>(); }
                (p.state, p.votes, p.sum, p.loads, p.told, p.reports) = (state, vec![], 0, vec![], vec![], 0);
                p.votes.shrink_to_fit();
                for n in std::mem::take(&mut p.notes) { self.drop_note(n); }
            }
            (Book::Votes, "vote", [id, by, stars, when]) => {
                let (id, stars, when) = (id.parse().ok()?, stars.parse::<u8>().ok().filter(|s| (1..=5).contains(s))?, when.parse::<u64>().ok()? as u32);
                if !named(by) { return None; }
                let by = self.who(by);
                let Some(p) = self.one(id) else { return Some(()) };
                p.sum += stars as u32;
                match p.votes.iter_mut().find(|v| v.0 == by) { Some(v) => { p.sum -= v.1 as u32; (v.1, v.2) = (stars, when); } None => p.votes.push((by, stars, when)) }
            }
            (Book::Loads, "load", [id, by, when]) => {
                let (id, when) = (id.parse().ok()?, when.parse::<u64>().ok()? as u32);
                if !named(by) { return None; }
                let by = self.who(by);
                let Some(p) = self.one(id) else { return Some(()) };
                if let Err(i) = p.loads.binary_search_by_key(&by, |l| l.0) { p.loads.insert(i, (by, when)); }
            }
            (Book::Notes, "note", _) => {
                let w: Vec<&str> = rest.splitn(5, ' ').collect();
                let [cid, id, when, by, text] = w[..] else { return None };
                let (cid, id, when): (u32, u32, u64) = (cid.parse().ok()?, id.parse().ok()?, when.parse().ok()?);
                if cid == 0 || cid == u32::MAX || !named(by) || text.is_empty() || self.notes.contains_key(&cid) { return None; }
                self.next_note = self.next_note.max(cid + 1);
                let by = self.who(by);
                let l = self.said.entry(by).or_default();
                l.push_back(when);
                while l.len() > NOTES_A_DAY { l.pop_front(); }
                let Some(p) = self.one(id) else { return Some(()) };
                p.notes.push(cid);
                self.texts += text.len();
                self.notes.insert(cid, Note { paint: id, when, by, text: text.into(), told: vec![], reports: 0 });
            }
            (Book::Notes, "gone", [cid, when, "maker" | "creator" | "us"]) => {
                let (cid, _) = (cid.parse().ok()?, when.parse::<u64>().ok()?);
                if let Some(n) = self.drop_note(cid) { if let Some(p) = self.one(n.paint) { p.notes.retain(|c| *c != cid); } }
            }
            (Book::Notes, "next", [cid]) => self.next_note = self.next_note.max(cid.parse().ok()?),
            (Book::Reports, "report", [id, cid, when, by]) => {
                let (id, cid, when): (u32, u32, u32) = (id.parse().ok()?, cid.parse().ok()?, when.parse::<u64>().ok()? as u32);
                if !named(by) { return None; }
                let by = self.who(by);
                if let Some((told, n)) = self.told(id, cid) { if told.iter().all(|t| t.0 != by) { told.push((by, when)); *n += 1; if cid != 0 { self.texts += TOLD; } } }
            }
            (Book::Reports, "kept", [id, cid, when]) => {
                let (id, cid, _) = (id.parse().ok()?, cid.parse().ok()?, when.parse::<u64>().ok()?);
                if let Some((_, n)) = self.told(id, cid) { *n = 0; }
            }
            (Book::Reports, "done", [n]) => self.done = self.done.max(n.parse().ok()?),
            _ => return None,
        }
        Some(())
    }
    fn drop_note(&mut self, cid: u32) -> Option<Note> {
        let n = self.notes.remove(&cid)?;
        self.texts -= n.text.len() + n.told.len() * TOLD;
        Some(n)
    }
    /// About so many bytes of memory all this takes.
    pub fn held(&self) -> usize {
        let of = |p: &Paint| 500 + (p.votes.len() * 12 + p.loads.len() * 8 + p.told.len() * 8 + p.notes.len() * 4) * 3 / 2;
        self.names.len() * 150 + self.notes.len() * 170 + self.texts + self.paints.iter().map(of).sum::<usize>()
    }
    /// Is there room for one more of anything?
    pub fn may_add(&self) -> Result<(), Not> { if self.held() < HELD { Ok(()) } else { Err((NO_ROOM, 0)) } }
    fn one(&mut self, id: u32) -> Option<&mut Paint> { self.at(id).map(|i| &mut self.paints[i]).filter(|p| p.state == State::Here) }
    fn told(&mut self, id: u32, cid: u32) -> Option<(&mut Vec<(Who, u32)>, &mut u32)> {
        if cid != 0 { return self.notes.get_mut(&cid).filter(|n| n.paint == id).map(|n| (&mut n.told, &mut n.reports)); }
        self.one(id).map(|p| (&mut p.told, &mut p.reports))
    }

    // ---- may he ------------------------------------------------------------------------------------------------------

    /// How many paint jobs he has, and how many more he may share today.
    pub fn has(&self, me: Option<Who>, t: u64) -> (usize, usize) {
        let n = self.paints.iter().filter(|p| p.state == State::Here && Some(p.by) == me).count();
        (n, PAINTS_A_DAY.saturating_sub(self.today(me, t).0).min(PAINTS.saturating_sub(n)))
    }
    /// How many he shared within a day (those that are gone again count, too), and in how many seconds the first of them is older than that.
    fn today(&self, me: Option<Who>, t: u64) -> (usize, u32) {
        let l = || self.paints.iter().filter(|p| Some(p.by) == me && p.when + DAY > t).map(|p| p.when);
        (l().count(), l().min().map_or(0, |w| (w + DAY).saturating_sub(t).clamp(1, DAY) as u32))
    }
    pub fn may_share(&self, me: Who, sha: &[u8; 32], size: u64, t: u64) -> Result<(), Not> {
        match self.by_sha.get(sha).map(|i| &self.paints[*i]) {
            Some(p) if p.state == State::ByUs => return Err((TAKEN_OUT, 0)),
            // his own that he took out himself he may put in again; whoever fetched it from him may not
            Some(p) if p.state == State::Here || p.by != me => return Err((SAME, 0)),
            _ => {}
        }
        if self.has(Some(me), t).0 >= PAINTS { return Err((ENOUGH, 0)); }
        let (n, wait) = self.today(Some(me), t);
        if n >= PAINTS_A_DAY { return Err((TODAY, wait)); }
        if self.bytes + size > ROOM { return Err((NO_ROOM, 0)); }
        Ok(())
    }
    pub fn may_say(&self, me: Who, t: u64) -> Result<(), Not> {
        let Some(l) = self.said.get(&me) else { return Ok(()) };
        if let Some(w) = l.back().filter(|w| **w + NOTE_EVERY > t) { return Err((WAIT, (w + NOTE_EVERY - t).min(NOTE_EVERY) as u32)); }
        let today = l.iter().filter(|w| **w + DAY > t);
        if today.clone().count() >= NOTES_A_DAY { return Err((NOTES_TODAY, today.min().map_or(1, |w| (w + DAY - t).min(DAY) as u32))); }
        Ok(())
    }
    /// May he take this comment out, and as who?
    pub fn may_unsay(&self, me: Who, cid: u32) -> Result<&'static str, Not> {
        let n = self.notes.get(&cid).ok_or((GONE, 0))?;
        if n.by == me { Ok("maker") } else if self.get(n.paint).is_some_and(|p| p.by == me) { Ok("creator") } else { Err((NOT_HIS, 0)) }
    }
    pub fn may_report(&self, me: Who, id: u32, cid: u32) -> Result<(), Not> {
        let p = self.get(id).ok_or((GONE, 0))?;
        let (by, told) = if cid == 0 { (p.by, &p.told) } else { let n = self.notes.get(&cid).filter(|n| n.paint == id).ok_or((GONE, 0))?; (n.by, &n.told) };
        if by == me { return Err((OWN, 0)); }
        if told.iter().any(|t| t.0 == me) { return Err((ALREADY, 0)); }
        Ok(())
    }
    pub fn vote(&self, me: Who, id: u32) -> Option<u8> { self.get(id)?.votes.iter().find(|v| v.0 == me).map(|v| v.1) }
    /// Has this download been counted already? (The creator's own never is.)
    pub fn counted(&self, me: Who, id: u32) -> bool { self.get(id).is_none_or(|p| p.by == me || p.loads.binary_search_by_key(&me, |l| l.0).is_ok()) }

    // ---- what is seen ------------------------------------------------------------------------------------------------

    pub fn paint(&self, p: &Paint, me: Option<Who>) -> Vec<u8> {
        let mine = me == Some(p.by);
        let told = me.is_some_and(|m| p.told.iter().any(|t| t.0 == m));
        let stars = me.and_then(|m| p.votes.iter().find(|v| v.0 == m)).map_or(0, |v| v.1);
        Out::default().u32(p.id).u32(p.when as u32).u16(p.car).u16(p.stars()).u32(p.votes.len() as u32).u32(p.loads.len() as u32).u32(p.notes.len() as u32).u8(p.open as u8 | (mine as u8) << 1 | (told as u8) << 2).u8(stars)
            .name(self.name(p.by)).raw(&p.beneath).blob(p.title.as_bytes()).0
    }
    /// 0 newest, 1 top rated, 2 most downloaded, 3 his own. How many there are of them, and the paint jobs from `skip` on.
    pub fn list(&self, order: u8, car: u16, skip: usize, many: usize, me: Option<Who>) -> (usize, Vec<&Paint>) {
        let mut l: Vec<&Paint> = self.paints.iter().rev().filter(|p| p.here() && (car == 0 || p.car == car) && (order != 3 || Some(p.by) == me)).collect();
        match order { 1 => l.sort_by(|a, b| b.weight().total_cmp(&a.weight())), 2 => l.sort_by_key(|p| std::cmp::Reverse(p.loads.len())), _ => {} }      // the same: the newer one first
        (l.len(), l.into_iter().skip(skip).take(many).collect())
    }
    fn seen(&self, cid: u32, me: Option<Who>) -> Vec<u8> {
        let n = &self.notes[&cid];
        let (mine, told) = (me == Some(n.by), me.is_some_and(|m| n.told.iter().any(|t| t.0 == m)));
        let may = mine || me.is_some() && self.at(n.paint).map(|i| self.paints[i].by) == me;
        Out::default().u32(cid).u32(n.when as u32).u8(mine as u8 | (may as u8) << 1 | (told as u8) << 2).name(self.name(n.by)).blob(n.text.as_bytes()).0
    }
    /// The comments under it that are older than `before` (0: from the newest), or only the one with the number `one`.
    pub fn notes_of(&self, p: &Paint, before: u32, many: usize, one: Option<u32>, me: Option<Who>) -> Out {
        let l: Vec<u32> = match one { Some(c) => vec![c], None => p.notes.iter().rev().filter(|c| before == 0 || **c < before).take(many).copied().collect() };
        l.iter().fold(Out::default().u32(p.notes.len() as u32).u8(l.len() as u8), |o, c| o.raw(&self.seen(*c, me)))
    }
    /// For the owner's window (lab: showcase_owner.md): everything that was reported, then the newest paint jobs.
    pub fn review(&self, on: bool) -> String {
        let text = |s: &str| hex(s.as_bytes());
        let mut l: Vec<String> = vec![];
        let noted: HashSet<u32> = self.notes.values().filter(|n| n.reports > 0).map(|n| n.paint).collect();
        let line = |p: &Paint| format!("paint {} {} {} {} {} {} {} {} {} {} {} pics/{}.jpg", p.id, p.car, p.when, p.stars(), p.votes.len(), p.loads.len(), p.open as u8, p.reports, p.notes.len(), self.name(p.by), text(&p.title), p.id);
        let first = |p: &&Paint| p.reports > 0 || noted.contains(&p.id);
        l.extend(self.paints.iter().rev().filter(|p| p.here()).filter(first).map(line));
        l.extend(self.notes.iter().rev().filter(|(_, n)| n.reports > 0).map(|(c, n)| format!("note {} {c} {} {} {} {}", n.paint, n.when, n.reports, self.name(n.by), text(&n.text))));
        let more = REVIEW.saturating_sub(l.len());
        l.extend(self.paints.iter().rev().filter(|p| p.here() && !first(p)).take(more).map(line));
        let reported = self.paints.iter().filter(|p| p.here() && p.reports > 0).count() + self.notes.values().filter(|n| n.reports > 0).count();
        format!("showcase {} {} {reported} {}\n{}end {}\n", if on { "on" } else { "off" }, self.count(), self.done, l.iter().fold(String::new(), |s, l| s + l + "\n"), l.len())
    }

    // ---- the folder --------------------------------------------------------------------------------------------------

    /// Everything that is known now, in as few lines as it takes; how many they are.
    fn text(&self, book: Book, to: &mut dyn Write) -> io::Result<usize> {
        let mut s = Count(to, 0);
        writeln!(s, "# calypso showcase 1: {} (what the lines mean: server/src/shelf.rs)", book.name())?;
        let told = |s: &mut Count, id: u32, cid: u32, l: &[(Who, u32)], open: u32| -> io::Result<()> {
            for (i, (w, t)) in l.iter().enumerate() {
                if i > 0 && i == l.len() - open as usize { writeln!(s, "kept {id} {cid} {t}")?; }
                writeln!(s, "report {id} {cid} {t} {}", self.name(*w))?;
            }
            if open == 0 && !l.is_empty() { writeln!(s, "kept {id} {cid} {}", l[l.len() - 1].1)?; }
            Ok(())
        };
        for p in &self.paints {
            match book {
                Book::Paints => {
                    writeln!(s, "{}", self.paint_line(p))?;
                    if p.state != State::Here { writeln!(s, "gone {} {} {}", p.id, p.when, if p.state == State::ByUs { "us" } else { "maker" })?; }
                }
                Book::Votes => for (w, n, t) in &p.votes { writeln!(s, "vote {} {} {n} {t}", p.id, self.name(*w))?; },
                Book::Loads => for (w, t) in &p.loads { writeln!(s, "load {} {} {t}", p.id, self.name(*w))?; },
                Book::Reports => told(&mut s, p.id, 0, &p.told, p.reports)?,
                Book::Notes => {}
            }
        }
        for (c, n) in &self.notes {
            match book { Book::Notes => { writeln!(s, "note {c} {} {} {} {}", n.paint, n.when, self.name(n.by), n.text)?; } Book::Reports => told(&mut s, n.paint, *c, &n.told, n.reports)?, _ => {} }
        }
        if book == Book::Notes { writeln!(s, "next {}", self.next_note)?; }
        if book == Book::Reports { writeln!(s, "done {}", self.done)?; }
        Ok(s.1)
    }
    /// At least so many lines of a file still say something.
    fn living(&self, book: Book) -> usize {
        match book {
            Book::Paints => self.paints.iter().map(|p| 1 + (p.state != State::Here) as usize).sum(),
            Book::Votes => self.paints.iter().map(|p| p.votes.len()).sum(),
            Book::Loads => self.paints.iter().map(|p| p.loads.len()).sum(),
            Book::Notes => self.notes.len(),
            Book::Reports => self.paints.iter().map(|p| p.told.len()).sum::<usize>() + self.notes.values().map(|n| n.told.len()).sum::<usize>(),
        }
    }
    /// Is most of this file about what is over?
    pub fn due(&self, book: Book) -> bool {
        let n = self.lines[book as usize];
        self.odd[book as usize] == 0 && n > SPARE && n > 2 * self.living(book) + SPARE
    }
    /// What is known now, beside the file, for `swap`. Only while everything that is known is in the file, too, and nothing else (no line under way). How many lines there are in both: see `swapped`.
    pub fn draft(&self, dir: &Path, book: Book) -> io::Result<(usize, usize)> {
        let new = dir.join(format!("{}.new", book.name()));
        let r = (|| { let mut o = io::BufWriter::new(fs::File::create(&new)?); let n = self.text(book, &mut o)?; o.flush()?; Ok((self.lines[book as usize], n)) })();
        if r.is_err() { let _ = fs::remove_file(&new); }
        r
    }
    /// The file is the new one now; lines may have come behind it since.
    pub fn swapped(&mut self, book: Book, (was, n): (usize, usize)) { let l = &mut self.lines[book as usize]; *l = *l - was + n; }
    fn paint_line(&self, p: &Paint) -> String {
        format!("paint {} {} {} {} {} {} {} {} {} {} {}", p.id, p.when, self.name(p.by), p.car, if p.open { "open" } else { "closed" }, hex(&p.beneath), p.size[0], p.size[1], p.size[2], hex(&p.sha), p.title)
    }

    /// Reads the folder, or makes it. Err: something is there that cannot be read; then nothing in it is touched. If the whole server has died over it twice, there is no third time: the matches go on without it.
    pub fn open(dir: &Path) -> Result<Self, String> {
        let mark = dir.join("opening");
        let died = fs::read_to_string(&mark).map_or(0, |s| s.trim().parse::<u32>().unwrap_or(0));
        if died >= 2 { return Err("the server ended twice while it was reading it. Look at the files in it, then delete the file `opening` in there".into()); }
        if dir.exists() { let _ = fs::write(&mark, format!("{}\n", died + 1)); }
        let r = Self::read(dir);
        let _ = fs::remove_file(&mark);
        r
    }
    fn read(dir: &Path) -> Result<Self, String> {
        let mut s = Self { next_paint: 1, next_note: 1, ..Self::default() };
        fs::create_dir_all(pics(dir)).map_err(|e| format!("{}: {e}", dir.display()))?;
        let there: HashSet<String> = fs::read_dir(pics(dir)).and_then(|l| l.map(|e| Ok(e?.file_name().to_string_lossy().into_owned())).collect::<io::Result<_>>()).map_err(|e| format!("pics: {e}"))?;
        let mut read = vec![];
        for (b, name) in BOOKS {
            match fs::File::open(dir.join(name)).and_then(|f| Ok((f.metadata()?.len(), f))) {
                Ok(f) => read.push((b, Some(f))),
                Err(e) if e.kind() == io::ErrorKind::NotFound => read.push((b, None)),
                Err(e) => return Err(format!("{name}: {e}")),
            }
        }
        if read[0].1.as_ref().is_none_or(|f| f.0 == 0) && there.iter().any(|f| !f.ends_with(".new")) { return Err("there are pictures, but the file paints is gone or empty".into()); }
        for (b, f) in read {
            if let Some((_, f)) = f {
                let first = s.read_book(dir, b, f)?;
                if s.odd[b as usize] > 0 { log(&format!("showcase: {} lines of {} are not understood, the first is line {first}", s.odd[b as usize], b.name())); }
                if !s.due(b) { continue; }
            }
            let n = s.draft(dir, b).and_then(|n| { swap(dir, b)?; Ok(n) }).map_err(|e| format!("{}: {e}", b.name()))?;
            s.swapped(b, n);
        }
        s.news = true;
        let mut lost = 0;
        for p in s.paints.iter_mut().filter(|p| p.state == State::Here) {
            p.lost = !files(dir, p.id).iter().all(|f| f.file_name().is_some_and(|f| there.contains(&*f.to_string_lossy())));
            if p.lost { lost += 1; log(&format!("showcase: a file of paint job {} is not there, so nobody sees it", p.id)); }
        }
        // what a power cut left: files that were never finished, or whose line was never written, or that should be gone
        let mut left = 0;
        for f in &there {
            let id = f.split(['.', 's']).next().and_then(|n| n.parse::<u32>().ok());
            let over = f.ends_with(".new") || id.is_some_and(|i| i >= s.next_paint || s.at(i).is_some_and(|i| s.paints[i].state != State::Here));
            if over { left += fs::remove_file(pics(dir).join(f)).is_ok() as usize; }
        }
        log(&format!("showcase: {} paint jobs, {} comments, {} MB{}{}", s.count(), s.notes.len(), s.bytes >> 20, if lost > 0 { format!(", {lost} WITHOUT THEIR FILES") } else { String::new() }, if left > 0 { format!(", {left} leftover files deleted") } else { String::new() }));
        Ok(s)
    }
    /// A line at a time, however large the file is. The number of the first one nobody understands.
    fn read_book(&mut self, dir: &Path, b: Book, f: fs::File) -> Result<usize, String> {
        let bad = |e: io::Error| format!("{}: {e}", b.name());
        let (mut from, mut l, mut at, mut first, mut n) = (io::BufReader::with_capacity(1 << 16, f), vec![], 0u64, 0, 0);
        loop {
            l.clear();
            let mut got = io::Read::take(&mut from, LONG as u64).read_until(b'\n', &mut l).map_err(bad)? as u64;
            if got == 0 { return Ok(first); }
            let long = got == LONG as u64 && l.last() != Some(&b'\n');
            // the rest of a line that is none of ours
            let mut end = !long;
            while !end {
                let (k, e) = { let c = from.fill_buf().map_err(bad)?; match c.iter().position(|c| *c == b'\n') { Some(i) => (i + 1, true), None => (c.len(), c.is_empty()) } };
                from.consume(k);
                got += k as u64;
                if e && k > 0 { l.push(b'\n'); }
                end = e;
            }
            if l.last() != Some(&b'\n') {
                // the power went while this line was written: nobody was told that it is there
                log(&format!("showcase: the last line of {} has no end and does not count; it is in {0}.cut", b.name()));
                let _ = fs::File::open(dir.join(b.name())).and_then(|mut f| { io::Seek::seek(&mut f, io::SeekFrom::Start(at))?; io::copy(&mut f, &mut fs::File::create(dir.join(format!("{}.cut", b.name())))?) });
                fs::File::options().write(true).open(dir.join(b.name())).and_then(|f| { f.set_len(at)?; f.sync_all() }).map_err(bad)?;
                return Ok(first);
            }
            at += got;
            n += 1;
            let t = String::from_utf8_lossy(&l[..l.len() - 1]);
            if !self.line(b, if long { "?" } else { &t }) && first == 0 { first = n; }
            if n % 4096 == 0 && self.held() > TOO_MUCH { return Err(format!("{}: there is more in it than the memory of this server allows", b.name())); }
        }
    }
}

/// Counts the lines that go through it.
struct Count<'a>(&'a mut dyn Write, usize);
impl Write for Count<'_> {
    fn write(&mut self, b: &[u8]) -> io::Result<usize> { let n = self.0.write(b)?; self.1 += b[..n].iter().filter(|c| **c == b'\n').count(); Ok(n) }
    fn flush(&mut self) -> io::Result<()> { self.0.flush() }
}

/// Onto the disk, and only then under its name.
pub fn write_file(f: &Path, d: &[u8]) -> io::Result<()> {
    let new = f.with_file_name(format!("{}.new", f.file_name().unwrap_or_default().to_string_lossy()));
    let r = (|| { let mut o = fs::File::create(&new)?; o.write_all(d)?; o.sync_all()?; drop(o); fs::rename(&new, f) })();
    if r.is_err() { let _ = fs::remove_file(&new); }
    r
}
/// The names in a folder are on the disk, too. (Windows, where only the tests run, has no such thing.)
pub fn settle(_dir: &Path) -> io::Result<()> {
    #[cfg(unix)]
    fs::File::open(_dir)?.sync_all()?;
    Ok(())
}
/// The draft of a text file takes its place; how it was before stays beside it. Whenever the power goes, one of the two is there as a whole under the name, and both say the same.
pub fn swap(dir: &Path, book: Book) -> io::Result<()> {
    let (f, new, old) = (dir.join(book.name()), dir.join(format!("{}.new", book.name())), dir.join(format!("{}.1", book.name())));
    let r = (|| {
        fs::File::options().write(true).open(&new)?.sync_all()?;
        if f.exists() {
            let _ = fs::remove_file(&old);
            // a second name for the same file: takes no room, also on a full disk
            if fs::hard_link(&f, &old).is_err() { fs::copy(&f, &old)?; }
        }
        fs::rename(&new, &f)
    })();
    if r.is_err() { let _ = fs::remove_file(&new); }
    r?;
    settle(dir)
}
/// Lines behind the others. If they do not get onto the disk as a whole, nothing of them stays.
pub fn append(dir: &Path, book: Book, t: &str) -> io::Result<()> {
    let mut f = fs::File::options().append(true).open(dir.join(book.name()))?;
    let was = f.metadata()?.len();
    let r = f.write_all(t.as_bytes()).and_then(|()| f.sync_data());
    if r.is_err() { fs::File::options().write(true).open(dir.join(book.name()))?.set_len(was)?; }
    r
}
