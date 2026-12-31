// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! Are a player's game files the ones we gave out? His game says what they are (tm_files.cpp), and here is what they should be: a file, looked at every second, made by tools/server_files.py:
//!
//! ```text
//! CALYPSO FILES 1
//! version 1.1.8
//! must exe program cars switches
//! exe <64 hex>
//! exe <64 hex> inside        a build of our own: the game's code is in it
//! program <64 hex>           as many lines of each kind as there are good ones
//! END 6                      so many lines before this one
//! ```
//! What a kind under `must` says decides whether he plays with others; the other kinds are only counted. A version without a block is asked nothing. A file that is empty, gone, cut off or has a line nobody
//! understands changes nothing: a slip of ours must not lock anybody out. For the same reason a kind under `must` without a value is only counted, and one that would shut out many (`BRAKE`) becomes one.
//!
//! It is no wall. The sources are open: whoever builds his own game can let it say what he likes.

use crate::log::log;
use crate::sha::{hex, unhex};
use std::collections::{BTreeMap, HashMap};
use std::net::IpAddr;
use std::path::PathBuf;
use std::time::{Duration, Instant};

/// Bit k of every set of kinds is KINDS[k]. The first five come with a sum.
pub const KINDS: [&str; 8] = ["exe", "code", "program", "cars", "data", "memory", "switches", "extra"];
const SUMS: usize = 5;
const EXE: usize = 0;
const CODE: usize = 1;
const CARS: usize = 3;
const DATA: usize = 4;

/// Behind the number of the form in FILES_SAY: 8 states, 5 sums.
pub const SAY: usize = 8 + 32 * SUMS;
/// States: 0 here is the sum, 1 there is none and that is fine (the code is in the exe; no new cars), 2 cannot be read, 3 still looking, 4 odd since the setup (an odd disc), 5 changed.
#[derive(Clone, Debug, PartialEq)]
pub struct Say { state: [u8; 8], sum: [[u8; 32]; SUMS] }
impl Say {
    pub fn read(b: &[u8; SAY]) -> Self {
        let mut s = Self { state: [0; 8], sum: [[0; 32]; SUMS] };
        s.state.copy_from_slice(&b[..8]);
        for (k, sum) in s.sum.iter_mut().enumerate() { sum.copy_from_slice(&b[8 + 32 * k..][..32]); }
        s
    }
}

/// Shut out by this kind: at least so many houses within the last hour, and more than a third of all that answered. Then it is our mistake, not theirs.
const BRAKE: usize = 5;
const HOUR: Duration = Duration::from_secs(3600);

/// What is right for one version. `off`: kinds that are only counted because of the brake.
#[derive(Default, Clone, Debug, PartialEq)]
struct Right { must: u16, off: u16, sums: [Vec<[u8; 32]>; SUMS], inside: Vec<[u8; 32]> }
impl Right {
    /// The kinds that decide.
    fn must(&self) -> u16 { self.must & self.known() }
    /// The kinds something can be said about.
    fn known(&self) -> u16 { let none: u16 = (0..SUMS).filter(|&k| self.sums[k].is_empty()).map(|k| 1 << k).sum(); !none & !self.off }
    /// Kinds that are changed, kinds nobody knows about yet; of all there are.
    fn look(&self, s: &Say) -> (u16, u16) {
        let (mut bad, mut open) = (0, 0);
        for k in 0..KINDS.len() {
            let ok = match s.state[k] {
                0 => k >= SUMS || self.sums[k].contains(&s.sum[k]),
                1 => k == CARS || k == CODE && s.state[EXE] == 0 && self.inside.contains(&s.sum[EXE]),
                4 => k == DATA,
                5 => false,
                _ => { open |= 1 << k; true }
            };
            if !ok { bad |= 1 << k; }
        }
        (bad, open)
    }
}

#[derive(Default)]
pub struct Files {
    pub file: Option<PathBuf>,
    read: Option<Instant>,
    says: String,
    bad: String,                                        // what was in it when nobody understood it
    right: HashMap<String, Right>,
    houses: HashMap<(String, IpAddr), (Instant, u16)>,  // who answered, when last, and what shuts him out
}

fn names(kinds: u16) -> String { (0..KINDS.len()).filter(|k| kinds >> k & 1 == 1).map(|k| KINDS[k]).collect::<Vec<_>>().join(" ") }

fn parse(s: &str) -> Result<HashMap<String, Right>, String> {
    let l: Vec<&str> = s.trim_start_matches('\u{feff}').lines().collect();
    let last = l.iter().rposition(|l| !l.trim().is_empty()).unwrap_or(0);
    if l.first().map(|l| l.trim()) != Some("CALYPSO FILES 1") { return Err("the first line is not CALYPSO FILES 1".into()); }
    // with itself or without: both have been written
    let end: Vec<&str> = l[last].split_whitespace().collect();
    if end[..1] != ["END"] || end.len() != 2 || ![last, last + 1].iter().any(|n| end[1] == n.to_string()) { return Err(format!("the last line is not END {last}")); }
    let (mut all, mut of): (HashMap<String, Right>, Option<String>) = (HashMap::new(), None);
    for (i, line) in l[..last].iter().enumerate().skip(1) {
        let w: Vec<&str> = line.split_whitespace().take_while(|w| !w.starts_with('#')).collect();
        let no = || format!("line {} is not understood", i + 1);
        match w[..] {
            [] => continue,
            ["version", v] => { if all.insert(v.into(), Right::default()).is_some() { return Err(format!("version {v} is there twice")); } of = Some(v.into()); continue; }
            _ => {}
        }
        let r = of.as_ref().and_then(|v| all.get_mut(v)).ok_or_else(no)?;
        match w[..] {
            ["must", ref kinds @ ..] => for k in kinds { r.must |= 1 << KINDS.iter().position(|n| n == k).ok_or_else(no)?; },
            [kind, sum, ref more @ ..] => {
                let k = KINDS[..SUMS].iter().position(|n| *n == kind).ok_or_else(no)?;
                let sum = unhex(sum).ok_or_else(no)?;
                match more { [] => {} ["inside"] if k == EXE => r.inside.push(sum), _ => return Err(no()) }
                r.sums[k].push(sum);
            }
            _ => return Err(no()),
        }
    }
    Ok(all)
}

impl Files {
    /// Looks at the file. True: something else counts now.
    pub fn look(&mut self, now: Instant) -> bool {
        let Some(f) = &self.file else { return false };
        if self.read.is_some_and(|t| now.saturating_duration_since(t) < Duration::from_secs(1)) { return false; }
        self.read = Some(now);
        self.houses.retain(|_, h| now.saturating_duration_since(h.0) < HOUR);
        let Some(s) = std::fs::read(f).ok().map(|b| String::from_utf8_lossy(&b).into_owned()).filter(|s| !s.trim().is_empty() && *s != self.says) else { return false };
        match parse(&s) {
            Err(e) => { if s != self.bad { log(&format!("the file about game files: {e}. What it said before still counts")); self.bad = s; } false }
            Ok(l) => {
                (self.right, self.says, self.bad) = (l, s, String::new());
                self.houses.clear();
                let mut l: Vec<_> = self.right.iter().collect();
                l.sort_by_key(|x| x.0);
                for (v, r) in &l {
                    let none = r.must & !r.must();
                    log(&format!("game files of {v}: {} must be right{}", if r.must() == 0 { "nothing".into() } else { names(r.must()) }, if none == 0 { String::new() } else { format!("; THERE IS NO VALUE FOR {}, so that is only counted", names(none).to_uppercase()) }));
                }
                if l.is_empty() { log("game files: no version is asked"); }
                true
            }
        }
    }
    /// Is somebody with this version asked at all?
    pub fn asks(&self, version: &[u8]) -> bool { self.of(version).is_some() }
    /// The kinds that decide for this version.
    pub fn must(&self, version: &[u8]) -> u16 { self.of(version).map_or(0, Right::must) }
    fn of(&self, version: &[u8]) -> Option<&Right> { self.right.get(std::str::from_utf8(version).ok()?) }

    /// Of the kinds that decide: which of his are changed, which are not known yet.
    pub fn judge(&self, version: &[u8], s: &Say) -> (u16, u16) { self.of(version).map_or((0, 0), |r| { let (bad, open) = r.look(s); (bad & r.must(), open & r.must()) }) }

    /// Is any of his files changed, whether it decides or not? (Strange programs beside the game, `extra`, are no change of it.)
    pub fn changed(&self, version: &[u8], s: &Say) -> bool { self.of(version).is_some_and(|r| r.look(s).0 & r.known() & !(1 << (KINDS.len() - 1)) != 0) }

    /// What came of somebody's answer: these kinds shut him out (or none). True: they shut out so many that one of them only counts from now on, so everybody is to be looked at again.
    pub fn count(&mut self, now: Instant, version: &[u8], house: IpAddr, shut: u16) -> bool {
        let Ok(v) = std::str::from_utf8(version) else { return false };
        self.houses.insert((v.into(), house), (now, shut));
        if shut == 0 { return false; }
        let of: Vec<u16> = self.houses.iter().filter(|(k, h)| k.0 == v && now.saturating_duration_since(h.0) < HOUR).map(|(_, h)| h.1).collect();
        let many = |k: &usize| { let n = of.iter().filter(|b| **b >> k & 1 == 1).count(); shut >> k & 1 == 1 && n >= BRAKE && 3 * n > of.len() };
        let off: u16 = (0..KINDS.len()).filter(many).map(|k| 1 << k).sum();
        let Some(r) = self.right.get_mut(v).filter(|r| off & !r.off != 0) else { return false };
        log(&format!("GAME FILES OF {v}: TOO MANY PLAYERS WOULD BE SHUT OUT BY {}. THAT IS ONLY COUNTED FROM NOW ON, UNTIL THE FILE IS CHANGED", names(off & !r.off).to_uppercase()));
        r.off |= off;
        true
    }

    /// For the log: how many are good, and what else is around.
    pub fn sums(&self, all: &[(&[u8], &Say)]) -> Vec<String> {
        let mut v: Vec<_> = self.right.iter().collect();
        v.sort_by_key(|x| x.0);
        let few = |s: &[u8; 32]| hex(&s[..4]);
        v.into_iter().filter_map(|(v, r)| {
            let l: Vec<(&Say, (u16, u16))> = all.iter().filter(|(x, _)| *x == v.as_bytes()).map(|(_, s)| (*s, r.look(s))).collect();
            if l.is_empty() { return None; }
            let good = l.iter().filter(|(_, (bad, _))| bad & r.must() == 0).count();
            let mut t = format!("game files of {v}: {} answered, {good} good", l.len());
            for k in 0..KINDS.len() {
                let bad = l.iter().filter(|x| x.1 .0 >> k & 1 == 1);
                let (n, must) = (bad.clone().count(), r.must() >> k & 1 == 1);
                if n == 0 { continue; }
                let mut other: BTreeMap<String, usize> = BTreeMap::new();
                for (s, _) in bad { *other.entry(if k < SUMS && s.state[k] == 0 { few(&s.sum[k]) } else { "changed".into() }).or_default() += 1; }
                let mut other: Vec<_> = other.into_iter().collect();
                other.sort_by(|a, b| b.1.cmp(&a.1));
                let more = other.len().saturating_sub(4);
                let o: Vec<String> = other.iter().take(4).map(|(s, n)| if *n > 1 { format!("{s} x{n}") } else { s.clone() }).collect();
                t += &format!("; {} {}: {n} others ({}{})", if must { "shut out by" } else { "only counted," }, KINDS[k], o.join(", "), if more > 0 { format!(" and {more} more") } else { String::new() });
            }
            Some(t)
        }).collect()
    }
    /// For the log: what he was shut out for.
    pub fn why(s: Option<&Say>, kinds: u16, unknown: bool) -> String {
        let one = |k: usize| match s { Some(s) if !unknown && k < SUMS && s.state[k] == 0 => format!("{} {}", KINDS[k], hex(&s.sum[k][..4])), _ => KINDS[k].to_string() };
        format!("{} {}", if unknown { "not checked" } else { "changed" }, (0..KINDS.len()).filter(|k| kinds >> k & 1 == 1).map(one).collect::<Vec<_>>().join(", "))
    }
}
