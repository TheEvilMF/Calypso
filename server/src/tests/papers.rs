// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! Whose game files are changed: files.rs, and what comes of it in players.rs.

use super::*;
use crate::files::{Files, Say};
use crate::sha::{hex, sha256};

pub fn list(l: &[String]) -> String { let mut s = "CALYPSO FILES 1\n".to_string(); for x in l { s += &format!("{x}\n"); } s + &format!("END {}\n", l.len() + 1) }
/// A sum, by a number.
fn sum(n: u8) -> String { hex(&[n; 32]) }
/// What is right for 1.1.8: exe 1 (or 2 with the code inside), code 3, program 4, cars 5, data 6.
fn right(must: &str) -> String { list(&["version 1.1.8".into(), format!("must {must}"), format!("exe {}", sum(1)), format!("exe {} inside", sum(2)), format!("code {}", sum(3)), format!("program {}", sum(4)), format!("cars {}", sum(5)), format!("data {}", sum(6))]) }
/// States and sums; the sums by their numbers.
fn say(state: [u8; 8], sums: [u8; 5]) -> [u8; 168] { let mut b = [0; 168]; b[..8].copy_from_slice(&state); for (k, n) in sums.iter().enumerate() { b[8 + 32 * k..][..32].fill(*n); } b }
const GOOD: ([u8; 8], [u8; 5]) = ([0; 8], [1, 3, 4, 5, 6]);
const ALL: &str = "exe code program cars data memory switches extra";

struct Desk { b: Bans, t: Table }
/// What he is told: asked with a number, or 2, or 3 with kinds and why.
#[derive(Debug, PartialEq, Clone)]
enum Word { Ask([u8; 16]), Good, Bad(u16, u8) }
impl Desk {
    fn new(what: &str, text: &str) -> Self { let mut d = Self { b: Bans::new(what), t: Table::new() }; d.put(text); d.t.p.files.file = Some(d.b.0.join("files")); d.t.p.tick(d.t.now); d }
    fn put(&self, s: &str) { std::fs::write(self.b.0.join("files"), s).unwrap(); }
    fn comes(&mut self, name: &str, from: &str, version: &str) -> P {
        let (id, ack) = self.t.p.hello(self.t.now, ip(from), &mut In(&hello(TITLE, name, version)), None).unwrap();
        let p = self.t.join((id, In(&ack.0[8..]).u32().unwrap()), Ipv4Addr::UNSPECIFIED, None);
        assert_eq!(self.t.out(), vec![]); // not together with his address: his game would take it for that
        p
    }
    fn words(&mut self, p: P) -> Vec<Word> {
        self.t.out().iter().filter_map(|d| match d {
            Do::Tell(id, f) if *id == p.id && f[0] == FILES_ASK => Some(match f[3] { 1 => { assert_eq!(f.len(), 20); Word::Ask(f[4..].try_into().unwrap()) } 2 => { assert_eq!(f.len(), 4); Word::Good } _ => { assert_eq!((f[3], f.len()), (3, 7)); Word::Bad(u16::from_be_bytes([f[4], f[5]]), f[6]) } }),
            _ => None,
        }).collect()
    }
    fn tick(&mut self, s: f64, p: P) -> Vec<Word> { self.t.pass(s); self.t.p.tick(self.t.now); self.words(p) }
    fn number(&mut self, p: P) -> [u8; 16] { match &self.tick(0.5, p)[..] { [Word::Ask(n)] => *n, w => panic!("{w:?}") } }
    fn says(&mut self, p: P, number: &[u8; 16], (state, sums): ([u8; 8], [u8; 5])) -> Vec<Word> {
        let b = say(state, sums);
        let proof = sha256(&[b"CALYPSO FILES 1", number, &p.id.to_be_bytes(), &p.token.to_be_bytes(), &b]);
        assert_eq!(self.t.p.request(self.t.now, p.id, FILES_SAY, &mut In(&Out::default().u8(1).raw(&b).raw(&proof).0)), Ok(None));
        self.words(p)
    }
    /// Comes, is asked and answers.
    fn guest(&mut self, name: &str, from: &str, what: ([u8; 8], [u8; 5])) -> (P, [u8; 16], Vec<Word>) { let p = self.comes(name, from, "1.1.8"); let n = self.number(p); let w = self.says(p, &n, what); (p, n, w) }
    fn plays(&self, p: P) -> bool { self.t.p.plays(p.id) }
}

#[test]
fn every_state_of_every_kind() {
    let mut d = Desk::new("states", &right(ALL));
    let (shut, wait) = (|k: u16| vec![Word::Bad(1 << k, 1)], vec![Word::Good]);
    let mut i = 0;
    for k in 0..8u16 { for state in 0..8u8 {
        i += 1;
        let (mut s, mut sums) = GOOD;
        s[k as usize] = state;
        if state != 0 && k < 5 { sums[k as usize] = 0; }
        let want = match state { 0 => vec![Word::Good], 1 if k == 3 => vec![Word::Good], 4 if k == 4 => vec![Word::Good], 1 | 4 | 5 => shut(k), _ => wait.clone() };
        let (p, _, w) = d.guest(&format!("p{i}x"), &format!("20.0.{i}.1"), (s, sums));
        assert_eq!((w, d.plays(p)), (want.clone(), want == [Word::Good]), "kind {k} state {state}");
        d.t.p.gone(d.t.now, p.id);
    } }
    // another sum
    for k in 0..5 { let mut g = GOOD; g.1[k] = 99; assert_eq!(d.guest(&format!("q{k}x"), &format!("21.0.{k}.1"), g).2, [Word::Bad(1 << k, 1)]); }
    // a build of our own has its code inside, a player's has not
    let inside = |exe: u8| ([0, 1, 0, 0, 0, 0, 0, 0], [exe, 0, 4, 5, 6]);
    assert_eq!((d.guest("Ours", "22.0.0.1", inside(2)).2, d.guest("Theirs", "22.0.0.2", inside(1)).2), (vec![Word::Good], vec![Word::Bad(2, 1)]));
    // several at once
    assert_eq!(d.guest("Many", "22.0.0.3", ([5, 0, 0, 0, 0, 0, 5, 0], GOOD.1)).2, [Word::Bad(65, 1)]);
}

#[test]
fn nobody_before_he_is_let_in() {
    let mut d = Desk::new("gate", &right("exe program cars switches"));
    let (h, _, w) = d.guest("Host", "1.1.1.1", GOOD);
    assert_eq!(w, [Word::Good]);
    d.t.room(h, &[1; 300]);
    // he asks for the list before anybody has asked him anything, and has a room
    let a = d.comes("Axel", "5.5.5.5", "1.1.8");
    d.t.room(a, &[2; 300]);
    assert_eq!((d.t.look(a), d.t.look(h), d.t.meet(a, h.ip), d.t.meet(h, a.ip)), (None, Some(vec![]), vec![], vec![]));
    let n = d.number(a);
    assert_eq!((d.t.look(a), d.t.meet(h, a.ip)), (None, vec![]));
    // somebody else's answer, one to another question, half a one, another form
    let b = say(GOOD.0, GOOD.1);
    let proof = |n: &[u8; 16], id: Id, token: u32| sha256(&[b"CALYPSO FILES 1", n, &id.to_be_bytes(), &token.to_be_bytes(), &b]);
    for (form, p) in [(1, proof(&n, h.id, h.token)), (1, proof(&[0; 16], a.id, a.token)), (2, proof(&n, a.id, a.token)), (1, [0; 32])] { assert_eq!(d.t.p.request(d.t.now, a.id, FILES_SAY, &mut In(&Out::default().u8(form).raw(&b).raw(&p).0)), Err(E_BAD_REQUEST)); }
    assert_eq!(d.t.p.request(d.t.now, a.id, FILES_SAY, &mut In(&[1; 200])), Err(E_BAD_REQUEST));
    assert_eq!(d.t.look(a), None);
    // his answer: the list comes by itself, he is in the others', and they meet
    let whole = Out::default().u8(1).raw(&b).raw(&proof(&n, a.id, a.token)).0;
    assert_eq!((whole.len(), d.t.p.request(d.t.now, a.id, FILES_SAY, &mut In(&whole))), (201, Ok(None)));
    let o = d.t.out();
    let [Do::Tell(_, f), Do::Tell(_, g)] = &o[..] else { panic!("{o:?}") };
    assert_eq!((&f[..], rooms(g).1[0].0), (&[FILES_ASK, 0, 1, 2][..], h.ip));
    d.t.pass(1.0);
    assert_eq!(d.t.look(h).unwrap()[0].0, a.ip);
    d.t.meeting(a, h);
    // his files are changed while he plays: he is in no list any more, and he hears why; put right, he is in again
    d.t.pass(2.0);
    assert_eq!(d.says(a, &n, ([5, 0, 0, 0, 0, 0, 0, 0], GOOD.1)), [Word::Bad(1, 1)]);
    assert_eq!((d.t.look(h), d.t.look(a), d.t.meet(h, a.ip), d.t.meet(a, h.ip)), (Some(vec![]), None, vec![], vec![]));
    assert_eq!(d.says(a, &n, GOOD), [Word::Good]);
    // asked again after 8 to 15 minutes, each time with another number
    let (mut last, mut asked) = (n, vec![]);
    for s in 0..7200 { for w in d.tick(0.5, a) { if let Word::Ask(x) = w { assert_ne!(x, last); last = x; asked.push(s as f64 / 120.0); assert_eq!(d.says(a, &x, GOOD), []); } } if s % 9 == 0 { d.t.room(a, &[2; 300]); d.t.room(h, &[1; 300]); } }
    assert!((3..=7).contains(&asked.len()) && asked.windows(2).all(|w| (7.9..15.2).contains(&(w[1] - w[0]))), "{asked:?}");
    assert!(d.plays(a));
}

#[test]
fn who_is_not_asked() {
    // no file, another version, or nothing that must be right: everybody plays at once, and an old game is not even asked
    let mut d = Desk::new("not-asked", &right("exe"));
    let a = d.comes("Axel", "5.5.5.5", "1.1.7");
    assert!(d.t.look(a).is_some() && d.tick(600.0, a).is_empty() && d.t.look(a).is_some());
    let mut d = Desk::new("watch", &right(""));
    let a = d.comes("Axel", "5.5.5.5", "1.1.8");
    assert!(d.t.look(a).is_some());
    let n = d.number(a);
    assert!(d.t.look(a).is_some());
    assert_eq!((d.says(a, &n, ([5; 8], [9; 5])), d.plays(a)), (vec![Word::Good], true));
    let mut d = Desk::new("no-file", "");
    std::fs::remove_file(d.b.0.join("files")).unwrap();
    let a = d.comes("Axel", "5.5.5.5", "1.1.8");
    assert!(d.t.look(a).is_some() && d.tick(600.0, a).is_empty());
    // from watch to must, with players here: nothing is restarted, and back again
    let mut d = Desk::new("to-must", &right("exe"));
    let ((a, _, x), (c, _, y)) = (d.guest("Axel", "5.5.5.5", GOOD), d.guest("Mortimer", "6.6.6.6", ([0; 8], [1, 33, 4, 5, 6])));
    assert_eq!((x, y), (vec![Word::Good], vec![Word::Good]));
    assert_eq!(d.t.p.files_say(), ["game files of 1.1.8: 2 answered, 2 good; only counted, code: 1 others (21212121)"]);
    d.put(&right("exe code"));
    d.t.pass(1.1);
    d.t.p.tick(d.t.now);
    let o = d.t.out();
    assert_eq!(o, [Do::Tell(c.id, vec![FILES_ASK, 0, 4, 3, 0, 2, 1])]);
    assert!(d.plays(a) && !d.plays(c));
    assert_eq!(d.t.p.files_say(), ["game files of 1.1.8: 2 answered, 1 good; shut out by code: 1 others (21212121)"]);
    assert!(d.t.p.grumbles.contains(&"Mortimer is not let in: changed code 21212121".to_string()));
    d.put(&right(""));
    assert_eq!((d.tick(1.1, c), d.plays(c)), (vec![Word::Good], true));
}

#[test]
fn not_known_yet() {
    for state in [2, 3] {
        let mut d = Desk::new("not-yet", &right("exe data"));
        let (a, n, w) = d.guest("Axel", "5.5.5.5", ([0, 0, 0, 0, state, 0, 0, 0], GOOD.1));
        // ten minutes long he plays
        assert_eq!((w, d.plays(a)), (vec![Word::Good], true));
        let (mut n, mut left) = (n, 1200);
        while d.plays(a) { left -= 1; for w in d.tick(0.5, a) { match w { Word::Ask(x) => { n = x; d.says(a, &x, ([0, 0, 0, 0, state, 0, 0, 0], GOOD.1)); } w => assert_eq!(w, Word::Bad(16, 2)) } } }
        assert!((-3..=3).contains(&left), "{left}");
        // and as soon as it is known
        assert_eq!((d.says(a, &n, GOOD), d.plays(a)), (vec![Word::Good], true));
    }
    // no word at all: after a minute he plays, after ten he does not; and when he says something, he does
    let mut d = Desk::new("no-word", &right("exe data"));
    let a = d.comes("Axel", "5.5.5.5", "1.1.8");
    let (mut n, mut from, mut to) = (d.number(a), None, None);
    for s in 0..1400 {
        for w in d.tick(0.5, a) { match w { Word::Ask(x) => n = x, Word::Good => assert!(from.is_none()), Word::Bad(k, why) => assert_eq!((k, why, from.is_some()), (17, 2, true)) } }
        if d.plays(a) { from.get_or_insert(s / 2); } else if from.is_some() { to.get_or_insert(s / 2); }
    }
    // (the second question comes after 8 to 15 minutes: it does not shut him in again)
    assert!((58..=61).contains(&from.unwrap()) && (598..=602).contains(&to.unwrap()), "{from:?} {to:?}");
    assert_eq!((d.says(a, &n, GOOD), d.plays(a)), (vec![Word::Good], true));
}

#[test]
fn a_slip_in_the_file() {
    let good = right("exe program");
    let mut d = Desk::new("slip", &good);
    let (a, _, w) = d.guest("Axel", "5.5.5.5", ([0; 8], [1, 9, 4, 9, 9]));
    assert_eq!(w, [Word::Good]);
    // empty, gone, cut off, a wrong END, a line nobody understands: what it said before stays
    let l = |s: &str| good.replace(&format!("exe {}\n", sum(1)), s);
    let cut: Vec<String> = (0..good.len() - 1).step_by(11).map(|n| good[..n].to_string()).collect();
    for bad in cut.into_iter().chain(["", " \n", "x"].map(str::to_string)).chain([good.replace("END 9", "END 7"), good.replace("must exe", "must exes"), l("exe 12\n"), l(&format!("exe {}g\n", &sum(7)[..63])), l(&format!("exe {} outside\n", sum(7))), l(&format!("memory {}\n", sum(7))), l("version 1.1.8\n"), good.replace("CALYPSO FILES 1", "NOT SIGNED"), good.replace(" inside", "").replace("cars", "code inside")]) {
        d.put(&bad);
        assert_eq!((d.tick(1.1, a), d.plays(a), d.t.p.files.must(b"1.1.8")), (vec![], true, 5), "{bad:?}");
    }
    std::fs::remove_file(d.b.0.join("files")).unwrap();
    assert_eq!((d.tick(1.1, a), d.plays(a)), (vec![], true));
    // as Windows writes it, with remarks and empty lines, two versions, and END that counts itself
    d.put(&format!("\u{feff}CALYPSO FILES 1\r\nversion 1.1.7\r\n\r\nversion 1.1.8 # new\r\nmust program\r\nprogram {}\r\nEND 7\r\n\r\n", sum(8)));
    assert_eq!(d.tick(1.1, a), [Word::Bad(4, 1)]);
    assert!(d.t.p.files.asks(b"1.1.7") && !d.t.p.files.asks(b"1.1.9") && !d.t.p.files.asks(b"\xff"));
    // a kind that must be right, and nobody said what is right: it is only counted
    d.put(&list(&["version 1.1.8".into(), "must exe program memory".into(), format!("exe {}", sum(1))]));
    assert_eq!((d.tick(1.1, a), d.t.p.files.must(b"1.1.8")), (vec![Word::Good], 33));
    // that version is not in it any more
    d.put(&list(&["version 1.1.8".into(), "must program".into(), format!("program {}", sum(8))]));
    assert_eq!(d.tick(1.1, a), [Word::Bad(4, 1)]);
    d.put(&list(&["version 1.1.9".into()]));
    assert_eq!((d.tick(1.1, a), d.plays(a)), (vec![Word::Good], true));
}

/// Our own mistake must not lock everybody out; and nobody can use that alone.
#[test]
fn the_brake() {
    let mut d = Desk::new("brake", &right("exe program"));
    let bad = ([0; 8], [1, 3, 77, 5, 6]);
    // thirty who are good, and one person with a whole /48 and with four addresses
    for i in 0..30 { let (p, ..) = d.guest(&format!("g{i}x"), &format!("20.0.{i}.1"), GOOD); d.t.p.gone(d.t.now, p.id); }
    let (sly, ..) = d.guest("Sly", "2a01:cb00:1:1::1", bad);
    for i in 0..40 { let (p, _, w) = d.guest(&format!("s{i}x"), &format!("2a01:cb00:1:{i:x}::2"), bad); assert_eq!(w, [Word::Bad(4, 1)]); d.t.p.gone(d.t.now, p.id); }
    for i in 0..14 { let (p, _, w) = d.guest(&format!("t{i}x"), &format!("30.0.{i}.1"), bad); assert_eq!(w, [Word::Bad(4, 1)], "{i}"); d.t.p.gone(d.t.now, p.id); }
    assert!(!d.plays(sly));
    // now it is more than a third of all houses: everybody is let in at once, the exe still has to be right
    let (p, _, w) = d.guest("Last", "31.0.0.1", bad);
    assert!(matches!(w[..], [Word::Bad(4, 1), Word::Good]) && d.plays(sly) && d.plays(p), "{w:?}");
    assert_eq!(d.guest("Exe", "32.0.0.1", ([0; 8], [9, 3, 77, 5, 6])).2, [Word::Bad(1, 1)]);
    assert!(crate::log::SAID.lock().unwrap().iter().any(|l| l.starts_with("GAME FILES OF 1.1.8: TOO MANY PLAYERS WOULD BE SHUT OUT BY PROGRAM.")));
    // until the file is another one
    d.put(&(right("exe program") + "\n"));
    d.tick(1.1, sly);
    assert!(!d.plays(sly));
}

#[test]
fn reads_every_byte() {
    let b: [u8; 168] = std::array::from_fn(|i| i as u8);
    assert_ne!(Say::read(&b), Say::read(&[0; 168]));
    let f = Files::default();
    assert_eq!((f.judge(b"1.1.8", &Say::read(&b)), f.must(b""), f.asks(b"")), ((0, 0), 0, false));
}
