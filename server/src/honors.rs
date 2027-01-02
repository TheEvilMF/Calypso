// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! Who wears a ghost aura, and whose name burns, freezes or drips in the lobbies. An honor belongs to a name of the register (names.rs), and a name belongs to a PC; only what stands here counts, no game
//! can say it of itself. Given and taken by hand (deploy/honors.sh, the page "Aura and names" of Calypso Bans): orders in the file `honors_orders` beside the one that switches names on.
//!
//! In the folder `keep`:
//! * `honors`     text: a line for each name, what came of the last 16 orders, the last order's number, how many names there are. Written anew as a whole when something changes;
//! * `honors.1`   the one before it; `honors.day12345` how it was before the first change of that day, for the last 30 days there was one; `honors.broken` one that could not be read.
//! Without any of them nobody has an honor and everything else goes on: then the orders that still stand in the file are carried out once more.
//!
//! Who has asked (HONOR_ASK) gets the whole list at once, and again when something of it is another, at most once a second. Names are off: an empty list, and the file stays as it is.

use crate::log::log;
use crate::names::fits;
use crate::wire::{frame, Out, HONORS};
use std::collections::VecDeque;
use std::fs;
use std::io::{self, Write};
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

/// So many names can have one: all of them go out in one frame, and a game takes 4096 bytes at once.
pub const MOST: usize = 80;
const ENTRY: u8 = 44;
/// Between two lists for everybody; between two changes of one player's `off`.
const PAUSE: Duration = Duration::from_secs(1);
const OFF_PAUSE: Duration = Duration::from_secs(2);
const SAID: usize = 16;
const DAYS: usize = 30;
const HEAD: &str = "calypso honors 1";

type Color = [u8; 3];
/// The word in an order, how many colors it uses, the usual ones. The same table: tools/ban_app/NamesFx.cs, ps3recomp/libs/video/rsx_names_params.h (our notes compares them).
pub const EFFECTS: [(&str, u8, [u32; 3]); 13] = [
    ("off", 0, [0, 0, 0]),
    ("plain", 1, [0xFF5A1E, 0xFF5A1E, 0xFF5A1E]),
    ("two-colors", 2, [0xFF2D55, 0x28B4FF, 0x28B4FF]),
    ("rainbow", 0, [0xFFFFFF, 0xFFFFFF, 0xFFFFFF]),
    ("fire", 3, [0xFFF0A0, 0xFF8A10, 0xD01800]),
    ("ice", 3, [0xF4FCFF, 0x7FD4FF, 0x2A7CFF]),
    ("gold", 3, [0xFFF6C8, 0xF2B01E, 0x8A4E08]),
    ("toxic", 3, [0xD8FF5A, 0x5ADC14, 0x1E7A10]),
    ("electric", 3, [0xFFFFFF, 0x66C8FF, 0x7A3CFF]),
    ("ghost", 3, [0xE4FFF0, 0x7FE8B4, 0x1E8C5A]),
    ("blood", 3, [0xFF9A88, 0xE00A18, 0x7A0008]),
    ("pulse", 2, [0xFF2D55, 0xFFD0DA, 0xFF2D55]),
    ("chrome", 3, [0xFFFFFF, 0x9FB4C8, 0x28323E]),
];
fn rgb(c: u32) -> Color { let [_, r, g, b] = c.to_be_bytes(); [r, g, b] }
fn color(s: &str) -> Option<Color> { (s.len() == 6 && s.bytes().all(|c| c.is_ascii_hexdigit())).then(|| u32::from_str_radix(s, 16).ok().map(rgb)).flatten() }

#[derive(Clone, Debug, PartialEq)]
pub struct Honor {
    pub name: String,
    pub aura: u8,
    pub effect: u8,
    pub speed: u8,
    pub rgb: [Color; 3],
    /// Since when (seconds since 1970) he has anything; anew when he is given an aura.
    pub since: u64,
    /// On which vehicles he wears none, as his own game said last; not in the file.
    off: [u8; 16],
}
impl Honor {
    fn of(name: &str, since: u64) -> Self { Self { name: name.into(), aura: 0, effect: 0, speed: 3, rgb: [[0; 3]; 3], since, off: [0; 16] } }
}

#[derive(Default)]
pub struct Honors {
    pub orders: Option<PathBuf>,
    pub keep: Option<PathBuf>,
    loaded: bool,
    all: Vec<Honor>,
    done: u64,                              // the last order that was carried out
    said: VecDeque<(u64, String)>,          // what came of the last ones: "ok", "no ..."
    dirty: bool,
    broken: bool,                           // what is under the name `honors` cannot be read: a copy of it first
    tried: Option<Instant>,                 // when it could not be written
    sent: Vec<u8>,                          // the list as it went out last, without its number
    number: u32,
    when: Option<Instant>,
}

/// Is that word, in the file of orders, about a name of the register? What it is called there.
type Find<'a> = &'a dyn Fn(&str) -> Option<String>;

impl Honors {
    pub fn find(&self, name: &str) -> Option<&Honor> { self.all.iter().find(|h| h.name.eq_ignore_ascii_case(name)) }
    pub fn len(&self) -> usize { self.all.len() }

    /// He is connected under this name and wears his aura on one vehicle at least.
    pub fn wears(&self, name: &str) -> bool { self.find(name).is_some_and(|h| h.aura != 0 && h.off != [0xFF; 16]) }

    /// On which vehicles he wears none. False: too soon after the last time, ask again.
    pub fn off(&mut self, now: Instant, name: &str, off: &[u8; 16], last: &mut Option<Instant>) -> bool {
        let Some(h) = self.all.iter_mut().find(|h| h.name == name && h.off != *off) else { return true };
        if last.is_some_and(|t| now.saturating_duration_since(t) < OFF_PAUSE) { return false; }
        (h.off, *last) = (*off, Some(now));
        true
    }

    // ---- by hand -----------------------------------------------------------------------------------------------------

    /// The orders nobody has carried out yet: NUMBER and the words behind it, one line each. The numbers only go up. Names off: they are refused, and that is said, too.
    pub fn look(&mut self, wall: u64, on: bool, find: Find, banned: &dyn Fn(&str) -> bool) {
        if !self.loaded { self.loaded = true; if self.orders.is_some() { self.load(); } }
        let Some(s) = self.orders.as_ref().and_then(|f| fs::read(f).ok()) else { return };
        for x in String::from_utf8_lossy(&s).split_inclusive('\n').filter(|l| l.ends_with('\n')) {
            let w: Vec<&str> = x.split_whitespace().collect();
            let Some(n) = w.first().and_then(|n| n.parse::<u64>().ok()).filter(|n| *n > self.done) else { continue };
            let r = if on { self.order(wall, &w[1..], find, banned) } else { Err("names are off on this server".into()) };
            log(&format!("honors: {}{}", w[1..].join(" ").escape_debug(), match &r { Ok(s) => format!(": {s}"), Err(e) => format!(": no, {e}") }));
            (self.done, self.dirty) = (n, true);
            self.said.push_back((n, r.map_or_else(|e| format!("no {e}"), |_| "ok".into())));
            while self.said.len() > SAID { self.said.pop_front(); }
        }
    }
    fn order(&mut self, wall: u64, w: &[&str], find: Find, banned: &dyn Fn(&str) -> bool) -> Result<String, String> {
        let (verb, name, what, more) = match w { [verb @ ("aura" | "name"), name, what, more @ ..] => (*verb, *name, *what, more), _ => return Err("not understood".into()) };
        if !fits(name) { return Err("that is no name".into()); }
        // taking away always works, also from a name nobody has any more
        let taken = what == "off";
        let there = self.all.iter().position(|h| h.name.eq_ignore_ascii_case(name));
        let called = match find(name) { Some(n) => n, None if taken && there.is_some() => self.all[there.unwrap_or(0)].name.clone(), None => return Err(format!("nobody is called {name}")) };
        if !taken && banned(&called) { return Err(format!("{called} is banned")); }
        let mut h = there.map_or_else(|| Honor::of(&called, wall), |i| self.all[i].clone());
        h.name = called.clone();
        let says = if verb == "aura" {
            if !more.is_empty() { return Err("not understood".into()); }
            let kind = match what { "off" => 0, "on" => 1, n => n.parse().ok().filter(|n| (1..=9).contains(n)).ok_or("there is no such aura")? };
            if h.aura == 0 && kind != 0 { h.since = wall; }
            h.aura = kind;
            if kind == 0 { format!("{called} has no aura any more") } else { format!("{called} has the aura {kind}") }
        } else {
            let e = EFFECTS.iter().position(|e| e.0 == what).ok_or("there is no such effect")?;
            if more.len() > 4 || e == 0 && !more.is_empty() { return Err("not understood".into()); }
            h.effect = e as u8;
            h.speed = match more.first() { None => 3, Some(s) => s.parse().ok().filter(|s| (1..=5).contains(s)).ok_or("the speed is a number from 1 to 5")? };
            h.rgb = EFFECTS[e].2.map(rgb);
            for (c, s) in h.rgb.iter_mut().zip(more.iter().skip(1)) { *c = color(s).ok_or("a color is six digits, like FF8A10")?; }
            if e == 0 { format!("the name {called} is as plain as the others") } else { format!("the name {called} is {what} now") }
        };
        let left = h.aura != 0 || h.effect != 0;
        match (there, left) {
            (Some(i), true) => self.all[i] = h,
            (Some(i), false) => { self.all.remove(i); }
            (None, false) => {}
            (None, true) if self.all.len() >= MOST => return Err(format!("there are {MOST} already")),
            (None, true) => self.all.push(h),
        }
        Ok(says)
    }
    /// names.sh free: the name is nobody's any more, and what it had goes with it.
    pub fn freed(&mut self, name: &str) {
        let n = self.all.len();
        self.all.retain(|h| !h.name.eq_ignore_ascii_case(name));
        if self.all.len() != n { self.dirty = true; log(&format!("honors: {name} is free, so what he had is gone")); }
    }
    /// names.sh move: the PC that was `from` is `to` now. `to` keeps what he has; if he has nothing, he gets what `from` had.
    pub fn moved(&mut self, to: &str, from: &str) {
        let Some(i) = self.all.iter().position(|h| h.name.eq_ignore_ascii_case(from)) else { return };
        let had = self.all.remove(i);
        self.dirty = true;
        if self.find(to).is_none() { self.all.push(Honor { name: to.into(), ..had }); log(&format!("honors: {to} has now what {from} had")); } else { log(&format!("honors: {to} keeps his own, and what {from} had is gone")); }
    }

    // ---- to the games ------------------------------------------------------------------------------------------------

    /// The list as it stands, for whoever asks.
    pub fn list(&self) -> Vec<u8> { let none = [0, ENTRY]; frame(HONORS, &Out::default().u8(1).u32(self.number).raw(if self.sent.is_empty() { &none } else { &self.sent }).0) }
    /// Another list than the last one: for all who have asked. `known`: does the register know this name (only those go out)?
    pub fn news(&mut self, now: Instant, on: bool, known: Find) -> Option<Vec<u8>> {
        if self.when.is_some_and(|t| now.saturating_duration_since(t) < PAUSE) { return None; }
        let l: Vec<&Honor> = self.all.iter().filter(|h| on && known(&h.name).is_some_and(|n| n == h.name)).take(MOST).collect();
        let o = l.iter().fold(Out::default().u8(l.len() as u8).u8(ENTRY), |o, h| o.name(&h.name).u8(h.aura).u8(h.effect).u8(h.speed).raw(h.rgb.as_flattened()).raw(&h.off));
        if o.0 == self.sent { return None; }
        (self.sent, self.number, self.when) = (o.0, self.number.wrapping_add(1), Some(now));
        Some(self.list())
    }

    // ---- the folder --------------------------------------------------------------------------------------------------

    /// What is new goes onto the disk. It does not work: it counts all the same, and the next try is in ten seconds.
    pub fn store(&mut self, now: Instant, wall: u64) {
        if !self.dirty || self.keep.is_none() || self.tried.is_some_and(|t| now.saturating_duration_since(t) < Duration::from_secs(10)) { return; }
        match self.save(wall) {
            Ok(()) => (self.dirty, self.broken, self.tried) = (false, false, None),
            Err(e) => { self.tried = Some(now); log(&format!("THE HONORS CANNOT BE WRITTEN: {e}")); }
        }
    }
    fn text(&self) -> String {
        let hex = |c: &Color| format!("{:02X}{:02X}{:02X}", c[0], c[1], c[2]);
        let mut s = format!("{HEAD}\n");
        for h in &self.all { s += &format!("honor {} {} {} {} {} {} {} {}\n", h.name, h.aura, h.effect, h.speed, hex(&h.rgb[0]), hex(&h.rgb[1]), hex(&h.rgb[2]), h.since); }
        for (n, r) in &self.said { s += &format!("said {n} {r}\n"); }
        s + &format!("order {}\nend {}\n", self.done, self.all.len())
    }
    /// None: this is not a whole one.
    #[allow(clippy::type_complexity)]
    fn parse(s: &str) -> Option<(Vec<Honor>, VecDeque<(u64, String)>, u64)> {
        let mut l = s.lines();
        l.next().filter(|h| *h == HEAD)?;
        let (mut all, mut said, mut done): (Vec<Honor>, _, _) = (vec![], VecDeque::new(), None);
        while let Some(x) = l.next() {
            let w: Vec<&str> = x.split(' ').collect();
            match w[..] {
                ["honor", name, aura, effect, speed, a, b, c, since] if fits(name) && done.is_none() && all.len() < MOST && !all.iter().any(|h| h.name.eq_ignore_ascii_case(name)) => all.push(Honor {
                    name: name.into(), aura: aura.parse().ok()?, effect: effect.parse().ok().filter(|e| (*e as usize) < EFFECTS.len())?, speed: speed.parse().ok().filter(|s| (1..=5).contains(s))?,
                    rgb: [color(a)?, color(b)?, color(c)?], since: since.parse().ok()?, off: [0; 16],
                }),
                ["said", n, ..] if done.is_none() => said.push_back((n.parse().ok()?, x.splitn(3, ' ').nth(2)?.to_string())),
                ["order", n] if done.is_none() => done = Some(n.parse().ok()?),
                ["end", n] => return (n.parse() == Ok(all.len()) && s.ends_with('\n') && l.next().is_none()).then_some((all, said, done?)),
                _ => return None,
            }
        }
        None
    }
    /// `honors.day12345`, the newest first.
    fn days(dir: &Path) -> Vec<(u64, PathBuf)> {
        let mut l: Vec<_> = fs::read_dir(dir).into_iter().flatten().flatten().filter_map(|e| Some((e.file_name().to_str()?.strip_prefix("honors.day")?.parse().ok()?, e.path()))).collect();
        l.sort_by(|a, b| b.cmp(a));
        l
    }
    fn load(&mut self) {
        let Some(dir) = self.keep.clone() else { return };
        let first = dir.join("honors");
        let files = [first.clone(), dir.join("honors.1")].into_iter().chain(Self::days(&dir).into_iter().map(|d| d.1));
        for f in files {
            let Ok(b) = fs::read(&f) else { continue };
            match Self::parse(&String::from_utf8_lossy(&b)) {
                Some((all, said, done)) => {
                    (self.all, self.said, self.done) = (all, said, done);
                    if f != first { log(&format!("honors could not be read, so this is how it was before: {}", f.file_name().unwrap_or_default().to_string_lossy())); self.dirty = true; }
                    return log(&format!("honors: {} names have some", self.all.len()));
                }
                None => { log(&format!("{} is not whole", f.display())); self.broken |= f == first; }
            }
        }
        // none yet: an empty one, so that honors.sh sees that this server knows of them
        self.dirty = true;
    }
    /// Onto the disk before it has its name. There is a whole `honors` at every moment.
    fn save(&self, wall: u64) -> io::Result<()> {
        let dir = self.keep.as_deref().ok_or(io::ErrorKind::NotFound)?;
        let (had, new, day) = (dir.join("honors"), dir.join("honors.new"), wall / 86400);
        let copy = |to: String| { let n = dir.join("honors.copy"); fs::copy(&had, &n).and_then(|_| fs::rename(&n, dir.join(to))) };
        if had.exists() {
            if self.broken { copy("honors.broken".into())?; } else {
                let days = Self::days(dir);
                if days.first().is_none_or(|d| d.0 < day) { copy(format!("honors.day{day}"))?; for (_, f) in days.iter().skip(DAYS - 1) { let _ = fs::remove_file(f); } }
                copy("honors.1".into())?;
            }
        }
        let mut f = fs::File::create(&new)?;
        f.write_all(self.text().as_bytes())?;
        f.sync_all()?;
        drop(f);
        fs::rename(&new, &had)?;
        #[cfg(unix)]
        fs::File::open(dir)?.sync_all()?;
        Ok(())
    }
}
