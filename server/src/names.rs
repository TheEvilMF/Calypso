// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! Names for ever: one PC, one name. The first time somebody goes online he picks one; from then on the server knows his PC and says what he is called, whatever his game says.
//!
//! The PC is known by what its game says of it (np_pcid.c): up to four numbers, each of one kind (`Print`). Those numbers are what opens a name, so they are never on the disk: only a hash of each, made with
//! a salt of this server. In the folder `keep`:
//! * `names`      the register: a line for each name, since when it is taken, the hashes; the last line says how many there are, so that half a file is noticed. Written anew as a whole when something changes;
//! * `names.1`    the one before it; `names.day12345` how it was before the first change of that day, for the last 30 days there was one;
//! * `names.salt` without it nobody is known any more.
//! Nobody hears "it is yours" before his name is safely on the disk. A register that cannot be read is never replaced by an empty one: then names are off until somebody has looked after it (`closed`).
//!
//! Nothing here is on before the file `file` says so: "on", or "on 8" for so many new names at once out of one house (`AT_ONCE`). It is looked at every second, like the orders in the file beside it
//! (deploy/names.sh). No sockets and no clock in here.

use crate::banned::Pc;
use crate::log::log;
use crate::players::{houses, Id};
use crate::sha::{hex, sha256, unhex};
use crate::sys::Random;
use std::collections::HashMap;
use std::fs;
use std::io::{self, Write};
use std::net::IpAddr;
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

/// Kind and number. The kinds: 1 the board, 2 Windows' MachineGuid, 3 Linux' machine-id, 4 the key in Calypso's folder.
pub type Print = (u8, Pc);
pub const BOARD: u8 = 1;
pub const WINDOWS: u8 = 2;
pub const LINUX: u8 = 3;
pub const KEY: u8 = 4;
const LETTERS: [char; 4] = ['b', 'g', 'l', 'k'];

/// What somebody without a name is called. No player can have it: a name begins with a letter.
pub const NOBODY: &str = "-new-";

// What NAME_SAYS says.
pub const FREE: u8 = 0;
pub const YOURS: u8 = 1;
pub const TAKEN: u8 = 2;
pub const TOO_CLOSE: u8 = 3;
pub const NO_NAME: u8 = 4;
pub const NOT_FOR_PLAYERS: u8 = 5;
pub const TOO_MANY: u8 = 6;
pub const CANNOT: u8 = 7;
pub const HAS_ONE: u8 = 8;

/// Nobody can be called that, or like it.
const KEPT: [&str; 6] = ["calypso", "admin", "administrator", "moderator", "server", "system"];
/// So many new names at once out of one house (`houses`), then one more every so many seconds: or somebody's own program could take all the good ones.
const AT_ONCE: f64 = 4.0;
const ONE_MORE: f64 = 6.0 * 3600.0;
const HOUSES: usize = 4096;
/// Of each kind of number so many of one PC, the oldest go; so many days with a copy.
const MARKS: usize = 8;
const DAYS: usize = 30;
const HEAD: &str = "calypso names 1 ";

/// The bool: a board's number that is in many PCs. It says nothing about whose PC it is.
#[derive(Clone, Debug, PartialEq)]
struct Rec { name: String, since: u64, prints: Vec<(u8, Pc, bool)> }
struct Wish { id: Id, name: String, prints: Vec<Print>, from: IpAddr }

#[derive(Default)]
pub struct Names {
    pub file: Option<PathBuf>,
    pub keep: Option<PathBuf>,
    read: Option<Instant>,
    says: String,                           // the file
    wanted: bool,
    most: f64,
    salt: [u8; 32],
    all: Vec<Rec>,
    by_shape: HashMap<String, usize>,
    by_print: HashMap<(u8, Pc), usize>,
    done: u64,                              // the last order that was carried out
    wait: Vec<Wish>,
    used: HashMap<(IpAddr, u32), (f64, Instant)>,       // new names of a house; less than nothing: it may have more
    dirty: bool,
    tried: Option<Instant>,                 // when it could not be written
    loaded: Option<Instant>,                // when it was read, or could not be
    closed: Option<String>,
    trouble: Option<(Instant, String)>,     // what the log was told last, and when
    /// The power fails before this step of writing (tests).
    #[cfg(test)]
    pub fails_at: u32,
}

/// 3 to 15 of A-Z a-z 0-9 - _, a letter first, at least three letters or digits.
pub fn fits(n: &str) -> bool {
    let b = n.as_bytes();
    (3..=15).contains(&b.len()) && b[0].is_ascii_alphabetic() && b.iter().all(|c| c.is_ascii_alphanumeric() || matches!(c, b'-' | b'_')) && b.iter().filter(|c| c.is_ascii_alphanumeric()).count() >= 3
}
/// What is left of a name when one looks at it from afar: two names with the same shape cannot both be there (Bill, BiII, B1ll, b_i_l_l).
pub fn shape(n: &str) -> String { n.chars().filter(|c| !matches!(c, '-' | '_')).map(|c| match c.to_ascii_lowercase() { '0' => 'o', '1' | 'i' => 'l', c => c }).collect() }

/// Do two who say this of their PCs sit at the same one? As far as both say the same kinds of things.
pub fn same_pc(a: &[Print], b: &[Print]) -> bool {
    let of = |l: &[Print], k: u8| l.iter().find(|p| p.0 == k).map(|p| p.1);
    let same = |k: u8| Some(of(a, k)? == of(b, k)?);
    match (same(BOARD), same(WINDOWS), same(LINUX)) {
        (_, _, Some(l)) => l,
        (Some(b), Some(w), _) => b && w,
        (Some(x), None, _) | (None, Some(x), _) => x,
        _ => same(KEY) == Some(true),
    }
}
/// The same number on both boards, and two Windows: two PCs whose boards have no number of their own.
pub fn twins(a: &[Print], b: &[Print]) -> bool {
    let both = |k: u8| a.iter().find(|p| p.0 == k).zip(b.iter().find(|p| p.0 == k)).map(|(a, b)| a.1 == b.1);
    both(BOARD) == Some(true) && both(WINDOWS) == Some(false) && both(LINUX) != Some(true)
}

impl Names {
    /// Does everybody need a name of his own?
    pub fn on(&self) -> bool { self.wanted && self.closed.is_none() }
    pub fn len(&self) -> usize { self.all.len() }
    pub fn name(&self, i: usize) -> &str { &self.all[i].name }
    pub fn since(&self, i: usize) -> u64 { self.all[i].since }

    /// Looks at the file. True: names are on now and were not, or the other way round.
    pub fn look(&mut self, now: Instant, wall: u64, random: &mut Random) -> bool {
        let Some(f) = &self.file else { return false };
        if self.read.is_some_and(|t| now.saturating_duration_since(t) < Duration::from_secs(1)) { return false; }
        self.read = Some(now);
        let was = self.on();
        // gone or empty for a moment, while somebody writes it: what it said before still counts
        if let Some(s) = fs::read_to_string(f).ok().and_then(|s| s.lines().map(|l| l.trim_matches(|c: char| c.is_whitespace() || c == '\u{feff}')).find(|l| !l.is_empty() && !l.starts_with('#')).map(str::to_string)) {
            if s != self.says {
                let w: Vec<&str> = s.split_whitespace().collect();
                let most = w.get(1).map_or(Some(AT_ONCE), |n| n.parse().ok().filter(|n| (1..=1000).contains(n)).map(|n: u32| n as f64));
                match (w[0], most, w.len()) {
                    ("on", Some(m), ..=2) => (self.wanted, self.most) = (true, m),
                    ("off", _, 1) => self.wanted = false,
                    _ => log(&format!("the file about names says \"{}\", and not \"on\", \"on 8\" or \"off\": nothing changes", s.escape_debug())),
                }
                self.says = s;
                if self.wanted && !was { self.load(wall, random); self.loaded = Some(now); }
                if self.on() { log(&format!("names are on: {} so far, {} new ones at once from one house", self.all.len(), self.most)); }
                if was && !self.wanted {
                    if self.dirty { if let Err(e) = self.save(wall) { log(&format!("names cannot be written: {e}")); } }
                    log("names are off: everybody is called what his game says");
                }
                if let Some(why) = self.closed.clone().filter(|_| self.wanted) { self.say(now, format!("NAMES ARE OFF, THE REGISTER CANNOT BE USED: {why}")); }
            }
        }
        // somebody may have put the register in order again
        if self.wanted && self.closed.is_some() && self.loaded.is_none_or(|t| now.saturating_duration_since(t) >= Duration::from_secs(60)) {
            self.loaded = Some(now);
            self.load(wall, random);
            match self.closed.clone() {
                Some(why) => self.say(now, format!("NAMES ARE OFF, THE REGISTER CANNOT BE USED: {why}")),
                None => log(&format!("the register of names can be read again: {} names", self.all.len())),
            }
        }
        was != self.on()
    }
    /// A line about trouble that stays: again only after ten minutes.
    fn say(&mut self, now: Instant, s: String) {
        if self.trouble.as_ref().is_some_and(|(t, o)| *o == s && now.saturating_duration_since(*t) < Duration::from_secs(600)) { return; }
        log(&s);
        self.trouble = Some((now, s));
    }

    // ---- whose name, and may it be -----------------------------------------------------------------------------------

    fn hash(&self, p: &Print) -> (u8, Pc) {
        let mut h = [0; 16];
        h.copy_from_slice(&sha256(&[&self.salt, &[p.0], &p.1])[..16]);
        (p.0, h)
    }
    /// Whose PC is this?
    pub fn who(&self, prints: &[Print]) -> Option<usize> {
        let mine: Vec<(u8, Pc)> = prints.iter().map(|p| self.hash(p)).collect();
        // a board's number that is in many PCs is as good as none
        let off = |m: &(u8, Pc)| self.by_print.get(m).is_some_and(|&i| self.all[i].prints.iter().any(|p| p.2 && (p.0, p.1) == *m));
        let known = |k: u8| mine.iter().filter(|m| m.0 == k && !off(m)).find_map(|m| self.by_print.get(m)).copied();
        if let Some(i) = known(BOARD).or_else(|| known(LINUX)) { return Some(i); }
        let his = |i: usize, k: u8| self.all[i].prints.iter().filter(move |p| p.0 == k && !p.2);
        let has_key = |i: usize| mine.iter().any(|m| m.0 == KEY && his(i, KEY).any(|p| p.1 == m.1));
        if let Some(i) = known(WINDOWS) {
            // Windows' number is copied with a Windows: when the boards are two, the folder must be the same as well
            let boards = mine.iter().any(|m| m.0 == BOARD && !off(m)) && his(i, BOARD).next().is_some();
            return (!boards || has_key(i)).then_some(i);
        }
        // people give Calypso's folder to their friends: the key in it counts by itself only where neither has anything else
        known(KEY).filter(|&i| mine.iter().all(|m| m.0 == KEY) && self.all[i].prints.iter().all(|p| p.0 == KEY))
    }
    /// Another number on the PC of somebody who is known: a new Windows, a new board. One that is somebody else's stays with him.
    pub fn learn(&mut self, i: usize, prints: &[Print]) {
        for p in prints {
            let h = self.hash(p);
            if self.by_print.contains_key(&h) { continue; }
            let l = &mut self.all[i].prints;
            if l.iter().filter(|p| p.0 == h.0).count() >= MARKS { if let Some(k) = l.iter().position(|p| p.0 == h.0) { let o = l.remove(k); self.by_print.remove(&(o.0, o.1)); } }
            l.push((h.0, h.1, false));
            self.by_print.insert(h, i);
            self.dirty = true;
        }
    }
    /// Two PCs with the same number on their boards are here at once under this name. From now on that number says nothing. The name is his whose Windows was there first; what is known of the other one is taken
    /// out of it, so that he is asked for a name of his own. True: it is the newcomer's.
    pub fn parted(&mut self, i: usize, here: &[Print], newcomer: &[Print]) -> bool {
        let place = |l: &[Print]| l.iter().filter(|p| p.0 == WINDOWS).filter_map(|p| { let h = self.hash(p); self.all[i].prints.iter().position(|q| (q.0, q.1) == h) }).min().unwrap_or(usize::MAX);
        let his = place(newcomer) < place(here);
        let (stays, goes) = if his { (newcomer, here) } else { (here, newcomer) };
        let gone: Vec<(u8, Pc)> = goes.iter().filter(|p| p.0 != BOARD && !stays.contains(p)).map(|p| self.hash(p)).collect();
        self.all[i].prints.retain(|p| !gone.contains(&(p.0, p.1)));
        for p in &mut self.all[i].prints { p.2 |= p.0 == BOARD; }
        log(&format!("the board of {} has the number of another PC, too: it does not count any more", self.all[i].name));
        self.index();
        self.dirty = true;
        his
    }

    /// Could somebody have this name? (One of the codes above. Not in here: whether his house may have another one, `left`.)
    pub fn may(&self, name: &str) -> u8 {
        let s = shape(name);
        if !fits(name) { NO_NAME }
        else if KEPT.iter().any(|k| shape(k) == s) { NOT_FOR_PLAYERS }
        else { self.by_shape.get(&s).map_or(FREE, |&i| if self.all[i].name.eq_ignore_ascii_case(name) { TAKEN } else { TOO_CLOSE }) }
    }
    fn used(&self, now: Instant, h: &(IpAddr, u32)) -> f64 { self.used.get(h).map_or(0.0, |(u, t)| if *u > 0.0 { (u - now.saturating_duration_since(*t).as_secs_f64() / ONE_MORE).max(0.0) } else { *u }) }
    /// May this house have one more new name now?
    pub fn left(&self, now: Instant, from: IpAddr) -> bool { houses(from).all(|(h, n)| self.used(now, &h) + n <= self.most + 1e-9) }
    fn use_up(&mut self, now: Instant, from: IpAddr, much: f64) {
        for (h, n) in houses(from) {
            let u = self.used(now, &h) + n * much;
            if self.used.len() >= HOUSES && !self.used.contains_key(&h) {
                let least = self.used.keys().filter(|k| self.used(now, k) >= 0.0).min_by(|a, b| self.used(now, a).total_cmp(&self.used(now, b))).copied();
                if let Some(k) = least { self.used.remove(&k); }
            }
            self.used.insert(h, (u, now));
        }
    }

    /// He wants it for good. The answer comes out of `tick`: when it is on the disk.
    pub fn ask_for(&mut self, id: Id, name: &str, prints: &[Print], from: IpAddr) { self.forget(id); self.wait.push(Wish { id, name: name.into(), prints: prints.to_vec(), from }); }
    /// He is gone: then he does not get it.
    pub fn forget(&mut self, id: Id) { self.wait.retain(|w| w.id != id); }

    /// Now and then: all who wait are answered, the first in the line first; whatever is new is written down.
    pub fn tick(&mut self, now: Instant, wall: u64) -> Vec<(Id, u8, String)> {
        let (before, mut out, mut from) = (self.all.len(), vec![], vec![]);
        for w in std::mem::take(&mut self.wait) {
            let code = if !self.on() || w.prints.is_empty() { CANNOT } else if let Some(i) = self.who(&w.prints) {
                // the same PC, on another connection
                out.push((w.id, if i >= before { YOURS } else { HAS_ONE }, self.all[i].name.clone()));
                continue;
            } else { match self.may(&w.name) { FREE if !self.left(now, w.from) => TOO_MANY, c => c } };
            if code == FREE {
                self.all.push(Rec { name: w.name.clone(), since: wall, prints: vec![] });
                self.by_shape.insert(shape(&w.name), self.all.len() - 1);
                self.learn(self.all.len() - 1, &w.prints);
                self.use_up(now, w.from, 1.0);
                from.push(w.from);
            }
            out.push((w.id, if code == FREE { YOURS } else { code }, w.name));
        }
        let new = self.all.len() > before;
        if new || self.dirty && self.on() && self.tried.is_none_or(|t| now.saturating_duration_since(t) >= Duration::from_secs(10)) {
            match self.save(wall) {
                Ok(()) => (self.dirty, self.tried) = (false, None),
                Err(e) => {
                    // nobody has a name that is not on the disk
                    self.tried = Some(now);
                    self.all.truncate(before);
                    self.index();
                    for o in &mut out { if o.1 == YOURS { o.1 = CANNOT; } }
                    for a in from { self.use_up(now, a, -1.0); }
                    self.say(now, format!("THE REGISTER OF NAMES CANNOT BE WRITTEN, SO NOBODY GETS A NEW ONE: {e}"));
                }
            }
        }
        if self.used.len() > HOUSES / 2 { let gone: Vec<_> = self.used.keys().filter(|k| self.used(now, k) == 0.0).copied().collect(); for k in gone { self.used.remove(&k); } }
        out
    }

    // ---- by hand (deploy/names.sh) -----------------------------------------------------------------------------------

    /// The orders nobody has carried out yet: NUMBER and the words behind it, one line each. The numbers only go up.
    pub fn orders(&mut self) -> Vec<Vec<String>> {
        let Some(s) = self.file.as_ref().filter(|_| self.on()).and_then(|f| fs::read(f.with_file_name("names_orders")).ok()) else { return vec![] };
        let mut l = vec![];
        for x in String::from_utf8_lossy(&s).split_inclusive('\n').filter(|l| l.ends_with('\n')) {
            let mut w = x.split_whitespace();
            let Some(n) = w.next().and_then(|n| n.parse::<u64>().ok()).filter(|n| *n > self.done) else { continue };
            (self.done, self.dirty) = (n, true);
            l.push(w.map(str::to_string).collect());
        }
        l
    }
    pub fn find(&self, name: &str) -> Option<usize> { self.all.iter().position(|r| r.name.eq_ignore_ascii_case(name)) }
    /// The same for many at once; a name that is only like it is none.
    pub fn called(&self, name: &str) -> Option<&str> { self.by_shape.get(&shape(name)).map(|i| self.all[*i].name.as_str()).filter(|n| n.eq_ignore_ascii_case(name)) }
    /// The name is free, and its PC a stranger.
    pub fn free(&mut self, i: usize) { self.all.remove(i); self.index(); self.dirty = true; }
    /// The PC that is called `from` is called `to` from now on, and the PC that was a stranger; `from` is free.
    pub fn hand_over(&mut self, to: usize, from: usize) { self.all[to].prints = std::mem::take(&mut self.all[from].prints); self.free(from); }
    /// His board's number is in many PCs. What was learnt later may have come from one of those: only what he had first stays.
    pub fn board(&mut self, i: usize) {
        let mut had = [false; 256];
        self.all[i].prints.retain(|p| p.0 == BOARD || !std::mem::replace(&mut had[p.0 as usize], true));
        for p in &mut self.all[i].prints { p.2 |= p.0 == BOARD; }
        self.index();
        self.dirty = true;
    }
    /// So many more new names for this house.
    pub fn more(&mut self, now: Instant, from: IpAddr, n: u32) { self.use_up(now, from, -(n as f64)); }

    // ---- the folder --------------------------------------------------------------------------------------------------

    fn index(&mut self) {
        self.by_shape = self.all.iter().enumerate().map(|(i, r)| (shape(&r.name), i)).collect();
        self.by_print = self.all.iter().enumerate().flat_map(|(i, r)| r.prints.iter().map(move |p| ((p.0, p.1), i))).collect();
    }
    /// The beginning of the first line: with which salt these hashes were made.
    fn head(salt: &[u8; 32]) -> String { format!("{HEAD}{}", hex(&sha256(&[b"calypso names salt", salt])[..4])) }
    fn text(&self) -> String {
        let mut s = Self::head(&self.salt) + "\n";
        for r in &self.all {
            s += &format!("name {} {}", r.name, r.since);
            for (k, p, off) in &r.prints { let c = LETTERS[*k as usize - 1]; s += &format!(" {}:{}", if *off { c.to_ascii_uppercase() } else { c }, hex(p)); }
            s.push('\n');
        }
        s + &format!("order {}\nend {}\n", self.done, self.all.len())
    }
    /// What the first line says, the names, the last order. None: this is not a whole register.
    fn parse(s: &str) -> Option<(String, Vec<Rec>, u64)> {
        let mut l = s.lines();
        let head = l.next().filter(|h| h.starts_with(HEAD))?.to_string();
        let (mut all, mut done, mut shapes): (Vec<Rec>, _, _) = (vec![], None, std::collections::HashSet::new());
        while let Some(x) = l.next() {
            let w: Vec<&str> = x.split(' ').collect();
            match w[..] {
                ["name", name, since, ref prints @ ..] if fits(name) && done.is_none() => {
                    let one = |p: &&str| { let (c, h) = p.split_once(':')?; let c = c.parse::<char>().ok()?; Some((LETTERS.iter().position(|l| *l == c.to_ascii_lowercase())? as u8 + 1, unhex(h)?, c.is_ascii_uppercase())) };
                    if !shapes.insert(shape(name)) { return None; }
                    all.push(Rec { name: name.into(), since: since.parse().ok()?, prints: prints.iter().map(one).collect::<Option<_>>()? });
                }
                ["order", n] if done.is_none() => done = Some(n.parse().ok()?),
                ["end", n] => return (n.parse() == Ok(all.len()) && s.ends_with('\n') && l.next().is_none()).then_some((head, all, done?)),
                _ => return None,
            }
        }
        None
    }
    /// `names.day12345`, the newest first.
    fn days(dir: &Path) -> Vec<(u64, PathBuf)> {
        let mut l: Vec<_> = fs::read_dir(dir).into_iter().flatten().flatten().filter_map(|e| Some((e.file_name().to_str()?.strip_prefix("names.day")?.parse().ok()?, e.path()))).collect();
        l.sort_by(|a, b| b.cmp(a));
        l
    }

    fn load(&mut self, wall: u64, random: &mut Random) {
        (self.all, self.done, self.dirty) = (vec![], 0, false);
        self.closed = self.read_all(wall, random).err();
        self.index();
    }
    fn read_all(&mut self, wall: u64, random: &mut Random) -> Result<(), String> {
        let dir = self.keep.clone().ok_or("there is no folder for it (--keep)")?;
        let (first, salt) = (dir.join("names"), dir.join("names.salt"));
        let files: Vec<PathBuf> = [first.clone(), dir.join("names.1")].into_iter().chain(Self::days(&dir).into_iter().map(|d| d.1)).collect();
        let there: Vec<&PathBuf> = files.iter().filter(|f| f.symlink_metadata().is_ok()).collect();
        let old = there.iter().find_map(|f| Some((*f, Self::parse(&fs::read_to_string(f).ok()?)?)));
        let mine = match fs::read_to_string(&salt) {
            Ok(s) => Some(unhex(s.trim()).ok_or("names.salt is not one: 64 hexadecimal digits")?),
            Err(e) if e.kind() == io::ErrorKind::NotFound => None,
            Err(e) => return Err(format!("names.salt: {e}")),
        };
        match (old, mine) {
            (None, _) if !there.is_empty() => return Err("neither names nor a copy of it can be read".into()),
            (None, Some(_)) => return Err("names is gone, and there is no copy of it".into()),
            (Some((_, (_, all, _))), None) if !all.is_empty() => return Err("names.salt is gone".into()),
            (Some((f, (head, all, done))), Some(salt)) => {
                if head != Self::head(&salt) { return Err("names.salt is not the one these names were made with".into()); }
                (self.salt, self.all, self.done) = (salt, all, done);
                if *f != first {
                    log(&format!("names could not be read, so this is how it was before: {}", f.file_name().unwrap_or_default().to_string_lossy()));
                    // the broken one is kept to look at, and does not push out a good one
                    if first.exists() { fs::rename(&first, dir.join("names.bad")).map_err(|e| format!("names: {e}"))?; }
                    self.dirty = true;
                }
            }
            // the very first time: the register goes first, so that a salt without one always means that one is gone
            (_, None) => {
                self.salt = random.bytes();
                self.save(wall).and_then(|()| self.write("names.salt", &(hex(&self.salt) + "\n"))).map_err(|e| format!("{}: {e}", dir.display()))?;
                log("a new register of names");
            }
        }
        Ok(())
    }

    #[cfg(test)]
    fn step(&self, n: u32) -> io::Result<()> { if self.fails_at == n { Err(io::Error::other("the power failed")) } else { Ok(()) } }
    #[cfg(not(test))]
    fn step(&self, _: u32) -> io::Result<()> { Ok(()) }

    /// Onto the disk before it has its name, and the name before we go on.
    fn write(&self, name: &str, text: &str) -> io::Result<()> {
        let dir = self.keep.as_deref().ok_or(io::ErrorKind::NotFound)?;
        let new = dir.join(format!("{name}.new"));
        let mut o = fs::OpenOptions::new();
        o.write(true).create(true).truncate(true);
        #[cfg(unix)]
        std::os::unix::fs::OpenOptionsExt::mode(&mut o, 0o600);
        let mut f = o.open(&new)?;
        self.step(1)?;
        f.write_all(&text.as_bytes()[..text.len() / 2])?;
        self.step(2)?;
        f.write_all(&text.as_bytes()[text.len() / 2..])?;
        f.sync_all()?;
        drop(f);
        self.step(3)?;
        if name == "names" && dir.join("names").exists() { fs::rename(dir.join("names"), dir.join("names.1"))?; }
        self.step(4)?;
        fs::rename(&new, dir.join(name))?;
        #[cfg(unix)]
        fs::File::open(dir)?.sync_all()?;
        self.step(5)
    }
    fn save(&self, wall: u64) -> io::Result<()> {
        // how it was before the first change of this day. If that does not work the names are written all the same
        if let Some(dir) = &self.keep {
            let (day, days, had) = (wall / 86400, Self::days(dir), dir.join("names"));
            if had.exists() && days.first().is_none_or(|d| d.0 < day) {
                let new = dir.join("names.day.new");
                let copy = fs::copy(&had, &new).and_then(|_| fs::File::options().write(true).open(&new)?.sync_all()).and_then(|()| fs::rename(&new, dir.join(format!("names.day{day}"))));
                match copy { Ok(()) => for (_, f) in days.iter().skip(DAYS - 1) { let _ = fs::remove_file(f); }, Err(e) => log(&format!("no copy of names for today: {e}")) }
            }
        }
        self.write("names", &self.text())
    }
}
