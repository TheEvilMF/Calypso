// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! One PC, one name; and who was thrown out of a room.

use super::*;
use crate::names::*;

/// What names a PC, short: a letter for the kind (b board, g Windows, l Linux, k key) and a number. "b1 g1 k1"
fn pc(s: &str) -> Vec<Print> { s.split_whitespace().map(|w| (" bglk".find(&w[..1]).unwrap() as u8, [w[1..].parse().unwrap(); 16])).collect() }
pub fn hello_of(name: &str, version: &str, p: &[Print]) -> Vec<u8> {
    let o = p.iter().fold(Out(hello(TITLE, name, version)).u8(p.len() as u8), |o, p| o.raw(&p.1));
    p.iter().fold(o.u8(2), |o, p| o.u8(p.0)).0
}

/// What NAME_SAYS says: code, was it to be taken, name.
type Says = (u8, u8, String);
impl Table {
    /// With a game of today: what the server calls him (None: he needs a name).
    fn new_game(&mut self, says: &str, from: &str, p: &str) -> Result<(P, Option<String>), No> {
        let (id, ack) = self.p.hello(self.now, ip(from), &mut In(&hello_of(says, "1.1.8", &pc(p))), Some("1.1.8"))?;
        assert_eq!(ack.0.len(), 30 + self.p.reports.on() as usize);
        let (is, name) = (ack.0[13], text(&ack.0[14..30]));
        let p = self.join((id, In(&ack.0[8..]).u32().unwrap()), Ipv4Addr::UNSPECIFIED, None);
        Ok((p, match is { 1 => Some(name), 2 => { assert_eq!(name, ""); None } _ => panic!("names are off") }))
    }
    fn ask(&mut self, p: P, name: &str, take: u8) -> Option<Says> {
        assert_eq!(self.p.request(self.now, p.id, NAME_ASK, &mut In(&Out::default().u8(take).name(name).0)), Ok(None));
        if take == 1 && self.p.out.is_empty() { self.p.tick(self.now); }
        self.said(p)
    }
    fn said(&mut self, p: P) -> Option<Says> {
        let o = self.out();
        let mut l = o.iter().filter_map(|d| match d { Do::Tell(id, f) if *id == p.id && f[0] == NAME_SAYS => { assert_eq!(f.len(), 21); Some((f[3], f[4], text(&f[5..]))) } _ => None });
        let r = l.next();
        assert!(l.next().is_none());
        r
    }
    /// Comes, takes this name and stays.
    pub fn named(&mut self, name: &str, from: &str, p: &str) -> P {
        let (x, had) = self.new_game("Driver1234", from, p).unwrap();
        assert_eq!(had, None);
        assert_eq!(self.ask(x, name, 1), Some((YOURS, 1, name.into())));
        x
    }
    /// Who is he? He leaves again at once.
    fn is(&mut self, p: &str) -> Option<String> { let (x, n) = self.new_game("Whoever", "99.9.9.9", p).unwrap(); self.p.gone(self.now, x.id); self.out(); n }
    fn leaves(&mut self, p: P) { self.p.gone(self.now, p.id).unwrap(); }
    /// Those the server puts out, as the sockets would do it.
    fn put_out(&mut self) -> Vec<Id> {
        let l: Vec<Id> = self.out().iter().filter_map(|d| if let Do::Close(id, _) = d { Some(*id) } else { None }).collect();
        for id in &l { self.p.gone(self.now, *id); }
        l
    }
    pub fn a_second(&mut self) -> Vec<Id> { self.pass(1.1); self.p.tick(self.now); self.put_out() }
}
fn with_names(what: &str) -> (Bans, Table) {
    let b = Bans::new(what);
    b.names("on 1000");
    let mut t = b.table();
    t.p.tick(t.now);
    assert!(t.p.names.on());
    (b, t)
}

#[test]
fn sha() {
    let h = |b: &[u8]| crate::sha::hex(&crate::sha::sha256(&[b]));
    assert_eq!(h(b""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    assert_eq!(h(b"abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    assert_eq!(h(b"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"), "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    assert_eq!(h(&[b'a'; 1_000_000]), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
    for n in 0..200 { let b = vec![7u8; n]; assert_eq!(crate::sha::sha256(&[&b[..n / 3], &b[n / 3..]]), crate::sha::sha256(&[&b])); }
    assert_eq!((crate::sha::unhex::<2>("0aFf"), crate::sha::unhex::<2>("+aff"), crate::sha::unhex::<2>("0aff0")), (Some([10, 255]), None, None));
}

#[test]
fn what_a_name_is() {
    for n in ["Axel", "Axel_77", "a-1b", "A23456789012345"] { assert!(fits(n), "{n}"); }
    for n in ["", "Ax", "a_-", "a_-b", "1abc", "_abc", "Axel 77", "A234567890123456", "\u{c4}xel", "Ax\u{0435}l"] { assert!(!fits(n), "{n}"); }
    for l in [&["Bill", "BiII", "B1ll", "b_i_l_l", "BILL", "bi-1l"][..], &["Bob", "B0b", "b_0B"]] { for a in l { assert_eq!(shape(a), shape(l[0])); } }
    assert!(shape("Boss5") != shape("BossS") && shape("Axel8") != shape("AxelB"));
}

#[test]
fn a_name_for_ever() {
    let (b, mut t) = with_names("forever");
    // a stranger: he is connected, but he is in no list, gets none and meets nobody
    let (a, had) = t.new_game("Driver1234", "5.5.5.5", "b1 g1 k1").unwrap();
    assert_eq!(had, None);
    let c = t.named("Mortimer", "6.6.6.6", "b2 g2 k2");
    t.room(a, &[1; 300]);
    assert_eq!((t.look(c), t.look(a), t.meet(a, c.ip), t.meet(c, a.ip)), (Some(vec![]), None, vec![], vec![]));
    assert!(t.p.here().contains(&format!("here {NOBODY} ")) && t.p.here().contains("here Mortimer "));
    // he asks
    for (n, code) in [("Axel", FREE), ("Mortimer", TAKEN), ("mORTIMER", TAKEN), ("M0rt1mer", TOO_CLOSE), ("M-o-rtimer", TOO_CLOSE), ("Ax", NO_NAME), ("", NO_NAME), ("1axel", NO_NAME), ("Ca1yps0", NOT_FOR_PLAYERS), ("ADMIN", NOT_FOR_PLAYERS), ("Mortimer2", FREE)] {
        t.pass(0.3);
        assert_eq!(t.ask(a, n, 0), Some((code, 0, n.into())), "{n}");
    }
    assert!(!b.text("names").contains("Axel"));
    // and takes it: it is on the disk before he hears of it. The list he asked for before comes by itself, and his room is in the others'
    let w = Out::default().u8(1).name("Axel").0;
    assert_eq!((t.p.request(t.now, a.id, NAME_ASK, &mut In(&w)), t.out()), (Ok(None), vec![]));
    t.room(c, &[2; 300]);
    t.p.tick(t.now);
    assert!(b.text("names").contains("\nname Axel ") && b.text("names").ends_with("end 2\n"));
    let o = t.out();
    let [Do::Tell(x, f), Do::Tell(y, g)] = &o[..] else { panic!("{o:?}") };
    assert_eq!((*x, *y, &f[..5], text(&f[5..]).as_str(), rooms(g).1[0].0), (a.id, a.id, &[NAME_SAYS, 0, 18, YOURS, 1][..], "Axel", c.ip));
    t.pass(1.0);
    assert_eq!(t.look(c).unwrap()[0].0, a.ip);
    // each hears what the other one is called
    let (x, y) = t.meeting(a, c);
    assert_eq!((x.name, y.name), ("Mortimer".into(), "Axel".into()));
    // never another one
    assert_eq!((t.ask(a, "Better", 1), t.ask(a, "Better", 0), t.ask(a, "axel", 0)), (Some((HAS_ONE, 1, "Axel".into())), Some((HAS_ONE, 0, "Axel".into())), Some((YOURS, 0, "Axel".into()))));
    // whatever he calls himself, from wherever he comes; also after a restart
    t.leaves(a);
    assert_eq!(t.new_game("Mortimer", "7.7.7.7", "b1 g1 k1").unwrap().1, Some("Axel".into()));
    let mut u = b.table();
    u.p.tick(u.now);
    assert_eq!((u.is("b1 g1 k1"), u.is("b2 g2 k2"), u.is("b3 g3 k3")), (Some("Axel".into()), Some("Mortimer".into()), None));
    // what opens a name is not on the disk
    for f in std::fs::read_dir(&b.0).unwrap().flatten() { let s = std::fs::read(f.path()).unwrap(); for x in [1u8, 2] { assert!(!s.windows(16).any(|w| w == [x; 16]) && !String::from_utf8_lossy(&s).contains(&format!("{x:02x}").repeat(16))); } }
}

/// Every line of the plan's two tables.
#[test]
fn whose_pc() {
    let (_b, mut t) = with_names("whose");
    let axel = |t: &mut Table, p: &str| t.is(p).as_deref() == Some("Axel");
    let a = t.named("Axel", "5.5.5.5", "b1 g1 k1");
    t.leaves(a);
    // both new
    for p in ["b2 g2 k2", "b2 k1", "g2 k1", "k1", "l1", "", "b2 g2 k1"] { assert_eq!(t.is(p), None, "{p}"); }
    // a copied Windows in another PC: only with the folder
    assert_eq!(t.is("b2 g1 k2"), None);
    // the board cannot be read any more
    assert!(axel(&mut t, "g1 k9") && axel(&mut t, "b1"));
    // a new Windows (and Calypso's folder went with the old one), then a new board, then Windows anew again: always he
    assert!(axel(&mut t, "b1 g3 k3") && axel(&mut t, "b4 g3 k3") && axel(&mut t, "b4 g5 k5") && axel(&mut t, "b1 g6 k6"));
    // Linux: the machine-id does it, whatever Wine has made up anew
    let l = t.named("Linus", "5.5.5.6", "b7 g7 l7 k7");
    t.leaves(l);
    assert_eq!((t.is("g8 l7 k8"), t.is("b8 l7"), t.is("g9 l9 k9")), (Some("Linus".into()), Some("Linus".into()), None));
    // a PC that says nothing but the key in its folder
    let k = t.named("Keyes", "5.5.5.7", "k20");
    t.leaves(k);
    assert_eq!((t.is("k20"), t.is("b21 g21 k20"), t.is("k21")), (Some("Keyes".into()), None, None));
    // a friend with the folder does not get it, and one who says nothing gets nothing
    let (n, _) = t.new_game("Nothing", "5.5.5.8", "").unwrap();
    assert_eq!(t.ask(n, "Nothing", 1), Some((CANNOT, 1, "Nothing".into())));
    // not more than eight of a kind, the oldest go
    for i in 30..45 { assert!(axel(&mut t, &format!("b1 g{i} k{i}"))); }
    assert!(axel(&mut t, "g44") && axel(&mut t, "g37") && t.is("g36").is_none() && axel(&mut t, "b1"));
}

#[test]
fn two_at_once() {
    let (b, mut t) = with_names("at-once");
    let a = t.named("Axel", "5.5.5.5", "b1 g1 k1");
    // he himself again, while the old connection still looks alive
    assert_eq!(t.new_game("Axel", "8.8.8.8", "b1 g1 k1").unwrap().1, Some("Axel".into()));
    // a Windows that was copied with the folder: another PC, and he is there
    let no = |t: &mut Table, p: &str| t.new_game("Axel", "9.9.9.9", p).map(|_| ());
    assert_eq!(no(&mut t, "b2 g1 k1"), Err(No(E_ELSEWHERE, Out(field(b"Axel", 16)))));
    // two boards with the same number: that one does not count any more, and the newcomer is a stranger. Then both have a name
    let (c, had) = t.new_game("Axel", "9.9.9.9", "b1 g2 k2").unwrap();
    assert_eq!((had, t.put_out()), (None, vec![]));
    assert_eq!(t.ask(c, "Mortimer", 1), Some((YOURS, 1, "Mortimer".into())));
    assert!(b.text("names").contains(" B:") && t.p.get(a.id).is_some());
    let mut u = b.table();
    u.p.tick(u.now);
    for t in [&mut t, &mut u] { assert_eq!((t.is("b1 g1 k1"), t.is("b1 g2 k2"), t.is("b1 g3 k3"), t.is("b1 g1 k9")), (Some("Axel".into()), Some("Mortimer".into()), None, Some("Axel".into()))); }
    // the other way round: he with the same board came while Axel was away, so he was taken for him. When both are there the name is his who had it first
    let (b, mut t) = with_names("at-once-2");
    let a = t.named("Axel", "5.5.5.5", "b1 g1 k1");
    t.leaves(a);
    let (c, had) = t.new_game("Other", "9.9.9.9", "b1 g2 k2").unwrap();
    assert_eq!(had, Some("Axel".into()));
    let (a, had) = t.new_game("Axel", "5.5.5.5", "b1 g1 k1").unwrap();
    assert_eq!((had, t.put_out()), (Some("Axel".into()), vec![c.id]));
    t.leaves(a);
    assert_eq!((t.is("b1 g2 k2"), t.is("b1 g1 k1"), b.text("names").contains("k2")), (None, Some("Axel".into()), false));
}

#[test]
fn first_come() {
    let (b, mut t) = with_names("first");
    let mut l: Vec<P> = vec![];
    for i in 1..=4 { l.push(t.new_game("Driver", &format!("5.5.5.{i}"), &format!("b{i} g{i}")).unwrap().0); }
    // the same PC on another connection
    l.push(t.new_game("Driver", "5.5.5.1", "b1 g1").unwrap().0);
    for (p, n) in l.iter().zip(["Bill", "B1ll", "bill", "Bob", "Bobby"]) { assert_eq!(t.p.request(t.now, p.id, NAME_ASK, &mut In(&Out::default().u8(1).name(n).0)), Ok(None)); }
    // who leaves before it is written down does not get it
    t.leaves(l[3]);
    t.p.tick(t.now);
    let o = t.out();
    let says: Vec<_> = o.iter().map(|d| if let Do::Tell(id, f) = d { (l.iter().position(|p| p.id == *id).unwrap(), f[3], text(&f[5..])) } else { panic!() }).collect();
    assert_eq!(says, [(0, YOURS, "Bill".into()), (1, TOO_CLOSE, "B1ll".into()), (2, TAKEN, "bill".into()), (4, YOURS, "Bill".into())]);
    assert!(b.text("names").ends_with("end 1\n") && t.p.get(l[4].id).unwrap().name == "Bill");
    // asking as fast as he can: five at once, five a second
    assert_eq!((0..50).filter(|_| t.ask(l[1], "Anybody", 0).is_some()).count(), 4);
    t.pass(1.0);
    assert_eq!((0..50).filter(|_| t.ask(l[1], "Anybody", 0).is_some()).count(), 5);
}

#[test]
fn how_many_new_ones() {
    let b = Bans::new("how-many");
    b.names("# words\r\n on \r\n");
    let mut t = b.table();
    t.p.tick(t.now);
    let mut k = 0;
    let mut takes = |t: &mut Table, from: &str| { k += 1; let (p, _) = t.new_game("Driver", from, &format!("g{k}")).unwrap(); let asked = t.ask(p, &format!("Name{k}"), 0).unwrap().0; let r = t.ask(p, &format!("Name{k}"), 1).unwrap().0; assert_eq!(asked == TOO_MANY, r == TOO_MANY); t.leaves(p); r };
    assert_eq!((0..6).map(|_| takes(&mut t, "5.5.5.5")).collect::<Vec<_>>(), [YOURS, YOURS, YOURS, YOURS, TOO_MANY, TOO_MANY]);
    assert_eq!(takes(&mut t, "5.5.5.6"), YOURS);
    t.pass(5.9 * 3600.0);
    assert_eq!(takes(&mut t, "5.5.5.5"), TOO_MANY);
    t.pass(0.2 * 3600.0);
    assert_eq!((takes(&mut t, "5.5.5.5"), takes(&mut t, "5.5.5.5")), (YOURS, TOO_MANY));
    // IPv6: twice as many for all of a /48
    assert_eq!((0..12).filter(|i| takes(&mut t, &format!("2a01:cb00:1:{i}::1")) == YOURS).count(), 8);
    // more for the first days, without a restart
    b.names("on 8");
    assert_eq!(t.a_second(), vec![]);
    assert_eq!((0..6).filter(|_| takes(&mut t, "5.5.5.5") == YOURS).count(), 4);
    // and by hand for one house, by its address or by somebody who is there
    b.names("on 4");
    let (p, _) = t.new_game("Driver", "2a01:cb00:9:9::1", "g1").unwrap();
    std::fs::write(b.0.join("names_orders"), "5 more 5.5.5.5 3\n6 more name1 20\n7 more Nobody 3\n8 more 5.5.5.5 x\n9 more 5.5.5.7 3").unwrap();
    assert_eq!(t.a_second(), vec![]);
    t.leaves(p);
    assert_eq!((0..9).filter(|_| takes(&mut t, "5.5.5.5") == YOURS).count(), 0); // eight are used up, four are allowed: three more do not help him yet
    std::fs::write(b.0.join("names_orders"), "5 more 5.5.5.5 3\n10 more 5.5.5.5 3\n").unwrap();
    t.a_second();
    assert_eq!((0..9).filter(|_| takes(&mut t, "5.5.5.5") == YOURS).count(), 2);
    assert_eq!((0..40).filter(|_| takes(&mut t, "2a01:cb00:9:9::2") == YOURS).count(), 24);
    // nonsense changes nothing
    for s in ["", "yes", "on many", "on 0", "off 3"] { b.names(s); t.a_second(); assert!(t.p.names.on(), "{s}"); }
}

#[test]
fn old_games_beside_it() {
    let (_b, mut t) = with_names("old");
    let a = t.named("Axel", "5.5.5.5", "b1 g1 k1");
    // the switch was thrown while the old version is still the one that plays: it goes on as it always did
    let old = |t: &mut Table, name: &str, version: &str, wanted: Option<&str>, more: &[u8]| t.p.hello(t.now, ip("6.6.6.6"), &mut In(&[&hello(TITLE, name, version)[..], more].concat()), wanted).map(|(id, ack)| { assert_eq!(ack.0.len(), 13); id });
    let pcs = [&[2u8][..], &[1; 16], &[2; 16]].concat();
    for (n, no) in [("Mortimer", None), ("AXEL", Some(E_NAME_TAKEN)), ("Axe1", Some(E_NAME_TAKEN)), ("Calypso", None)] { assert_eq!(old(&mut t, n, "1.1.7", Some("1.1.7"), &pcs).err().map(|n| n.0), no, "{n}"); }
    let m = old(&mut t, "Mortimer", "1.1.7", None, &[]).unwrap();
    let m = t.join((m, 0), Ipv4Addr::UNSPECIFIED, None);
    assert!(t.look(m).is_some() && t.p.request(t.now, m.id, NAME_ASK, &mut In(&Out::default().u8(1).name("Other").0)) == Ok(None));
    // as soon as the new version is wanted there are no old ones, and nobody gets around it by saying nothing about names
    assert_eq!(old(&mut t, "Mortimer", "1.1.7", Some("1.1.8"), &pcs), Err(No(E_VERSION, Out::default().blob(b"1.1.8"))));
    for v in ["1.1.8", "1.2.0", "2.0.0", "", "1.1", "1.1.7x"] { for more in [&[][..], &pcs, &[1, 2], &[1u8, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2]] { assert_eq!(old(&mut t, "Mortimer", v, Some(v), more).err().map(|n| n.0), Some(E_VERSION), "{v}"); } }
    assert!(t.p.get(a.id).is_some());
}

/// As long as nobody has switched names on, everything is as it was: the same frames, byte for byte, to the games of today; and the new ones hear that there are none.
#[test]
fn names_are_off() {
    for s in [None, Some("off")] {
        let b = Bans::new("off");
        if let Some(s) = s { b.names(s); }
        let mut t = b.table();
        t.p.tick(t.now);
        let mut hi = |b: &[u8]| t.p.hello(t.now, ip("5.5.5.5"), &mut In(b), None).unwrap();
        assert_eq!(hi(&Out(hello(TITLE, "Axel", "1.1.7")).u8(1).raw(&[1; 16]).0).1 .0.len(), 13);
        let (id, ack) = hi(&hello_of("Mortimer", "", &pc("b1 g1 k1")));
        assert_eq!((ack.0.len(), ack.0[13], &ack.0[14..]), (30, 0, &[0; 16][..]));
        let (a, m) = (t.player("Calypso", "6.6.6.6"), t.join((id, 0), Ipv4Addr::UNSPECIFIED, None));
        assert_eq!((t.meeting(a, m).0.name, t.look(m)), (String::new(), Some(vec![])));
        assert_eq!(t.ask(m, "Other", 1), Some((CANNOT, 1, "Other".into())));
        assert_eq!(t.p.hello(t.now, ip("7.7.7.7"), &mut In(&hello_of("Mortimer", "", &pc("b1 g1 k1"))), None).map(|_| ()), Err(E_NAME_TAKEN.into()));
        for f in ["names", "names.salt"] { assert!(!b.0.join(f).exists()); }
    }
}

#[test]
fn on_and_off() {
    let b = Bans::new("on-off");
    let mut t = b.table();
    t.p.tick(t.now);
    let old = t.player("Axel", "5.5.5.5");
    let new = |t: &mut Table| t.p.hello(t.now, ip("6.6.6.6"), &mut In(&hello_of("Mortimer", "1.1.8", &pc("b1 g1 k1"))), None).unwrap();
    let id = new(&mut t).0;
    // only who knows about names has to come again
    b.names("on");
    assert_eq!(t.a_second(), vec![id]);
    let (id, ack) = new(&mut t);
    assert_eq!((ack.0[13], t.p.get(old.id).is_some()), (2, true));
    let m = t.join((id, 0), Ipv4Addr::UNSPECIFIED, None);
    assert_eq!(t.ask(m, "Mortimer", 1).unwrap().0, YOURS);
    // a file that is gone changes nothing
    std::fs::remove_file(b.0.join("etc_names")).unwrap();
    assert_eq!(t.a_second(), vec![]);
    b.names("off");
    assert_eq!(t.a_second(), vec![id]);
    assert_eq!(new(&mut t).1 .0[13], 0);
    b.names("on");
    t.a_second();
    let (_, ack) = new(&mut t);
    assert_eq!((ack.0[13], text(&ack.0[14..])), (1, "Mortimer".into()));
}

/// The power fails at every step of writing: whoever heard that a name is his has it afterwards, and there is always a whole register.
#[test]
fn a_power_failure() {
    for (first, at) in [(false, 1), (false, 2), (false, 3), (false, 4), (false, 5), (true, 1), (true, 2), (true, 3), (true, 4), (true, 5)] {
        let (b, mut t) = with_names("power");
        if !first { let a = t.named("Axel", "5.5.5.5", "b1 g1 k1"); t.leaves(a); let c = t.named("Calyx", "5.5.5.5", "b3 g3 k3"); t.leaves(c); }
        let (m, _) = t.new_game("Driver", "6.6.6.6", "b2 g2 k2").unwrap();
        t.p.names.fails_at = at;
        // here he hears that it did not work; there the PC is off, and he hears nothing
        assert_eq!(t.ask(m, "Mortimer", 1), Some((CANNOT, 1, "Mortimer".into())));
        let mut u = b.table();
        u.p.tick(u.now);
        assert!(u.p.names.on(), "{first} {at}");
        assert_eq!((u.is("b1 g1 k1"), u.is("b3 g3 k3")), if first { (None, None) } else { (Some("Axel".into()), Some("Calyx".into())) }, "{first} {at}");
        // he has the name or he does not, never half
        let his = u.is("b2 g2 k2");
        assert_eq!(his.is_some(), at == 5);
        let (m2, _) = u.new_game("Driver", "6.6.6.6", "b2 g2 k2").unwrap();
        assert_eq!(u.ask(m2, "Mortimer", 1).unwrap().0, YOURS);
        // the server that lived on: the disc is there again, and he gets it. It did not cost his house one of its names
        t.p.names.fails_at = 0;
        assert_eq!(t.ask(m, "Mortimer", 1).unwrap().0, YOURS);
        assert_eq!(b.table().p.names.len(), 0);
        let mut u = b.table();
        u.p.tick(u.now);
        assert_eq!((u.is("b2 g2 k2"), u.is("b1 g1 k1").is_some()), (Some("Mortimer".into()), !first));
    }
    // the very first start: the power fails before there is a salt
    for at in 1..=5 {
        let b = Bans::new("power-first");
        b.names("on");
        let mut t = b.table();
        t.p.names.fails_at = at;
        t.p.tick(t.now);
        assert!(!t.p.names.on());
        let mut u = b.table();
        u.p.tick(u.now);
        assert!(u.p.names.on(), "{at}: {:?}", b.text("names"));
        let a = u.named("Axel", "5.5.5.5", "b1");
        u.leaves(a);
        assert_eq!(u.is("b1"), Some("Axel".into()));
    }
}

#[test]
fn a_damaged_register() {
    let (b, mut t) = with_names("damaged");
    for (i, n) in ["Axel", "Mortimer", "Grimm"].iter().enumerate() { let p = t.named(n, "5.5.5.5", &format!("b{0} g{0} k{0}", i + 1)); t.leaves(p); }
    let (names, before, salt) = (b.text("names"), b.text("names.1"), b.text("names.salt"));
    assert!(names.ends_with("end 3\n") && before.ends_with("end 2\n") && salt.len() == 65);
    let day = std::fs::read_dir(&b.0).unwrap().flatten().map(|f| f.file_name().into_string().unwrap()).find(|f| f.starts_with("names.day")).unwrap();
    let put = |f: &str, s: Option<&str>| match s { Some(s) => std::fs::write(b.0.join(f), s).unwrap(), None => { let _ = std::fs::remove_file(b.0.join(f)); } };
    let start = || { let mut u = b.table(); u.p.tick(u.now); u };
    // cut off anywhere, empty, gone, rubbish in it: the one before
    let cut: Vec<String> = (0..names.len()).step_by(7).chain([names.len() - 1]).map(|n| names[..n].to_string()).chain([names.replace("name Axel ", "name Axel  "), names.replace("name Axel", "name Mortimer"), names.replace("end 3", "end 2"), names.replace("b:", "x:"), names.clone() + "x\n", names.replace("order 0", "order")]).collect();
    for bad in cut.iter().map(|s| Some(&s[..])).chain([None]) {
        put("names", bad); put("names.1", Some(&before));
        let mut u = start();
        assert!(u.p.names.on(), "{bad:?}");
        assert_eq!((u.is("b1 g1 k1"), u.is("b2 g2 k2"), u.is("b3 g3 k3")), (Some("Axel".into()), Some("Mortimer".into()), None), "{bad:?}");
        // it is whole again, and the broken one did not push the good one out
        u.pass(1.0); u.p.tick(u.now);
        assert_eq!((b.text("names"), b.text("names.1")), (before.clone(), before.clone()));
        if let Some(s) = bad { assert_eq!(b.text("names.bad"), s); }
    }
    // both gone or broken: the newest copy of a day
    for bad in [Some("nonsense"), None] {
        put("names", bad); put("names.1", bad); put(&day, Some(&before)); put("names.day3", Some(&names)); put("names.day4x", Some("x"));
        assert_eq!(start().is("b2 g2 k2"), Some("Mortimer".into()));
    }
    // nothing can be read, or the salt is gone or another one: no new names, never an empty register; everybody plays with the name he sends, and nothing is written
    let line = "NAMES ARE OFF, THE REGISTER CANNOT BE USED";
    let closed = |why: &str| {
        let before = b.text("names");
        let mut u = start();
        let (id, ack) = u.p.hello(u.now, ip("5.5.5.5"), &mut In(&hello_of("Axel", "1.1.8", &pc("b1 g1 k1"))), None).unwrap();
        assert_eq!((ack.0[13], u.p.names.on()), (0, false));
        let a = u.join((id, 0), Ipv4Addr::UNSPECIFIED, None);
        assert_eq!((u.ask(a, "Other", 1).unwrap().0, u.look(a)), (CANNOT, Some(vec![])));
        for _ in 0..200 { u.a_second(); }
        assert_eq!(b.text("names"), before);
        assert!(crate::log::SAID.lock().unwrap().iter().any(|l| l.starts_with(line) && l.contains(why)), "{why}");
        u
    };
    put(&day, Some("x")); put("names.day3", Some("x")); put("names", Some("x"));
    closed("neither names nor a copy of it can be read");
    for f in [&day[..], "names.day3", "names", "names.1"] { put(f, None); }
    closed("names is gone");
    put("names", Some(&names)); put("names.salt", None);
    closed("names.salt is gone");
    put("names.salt", Some("abc"));
    closed("names.salt is not one");
    put("names.salt", Some(&"ab".repeat(32)));
    let mut u = closed("names.salt is not the one");
    // somebody puts it in order: within a minute names are on again, and everybody is asked who he is
    put("names.salt", Some(&salt));
    let mut out = vec![];
    for _ in 0..60 { out.extend(u.a_second()); }
    assert_eq!((u.p.names.on(), out.len(), u.is("b3 g3 k3")), (true, 1, Some("Grimm".into())));
}

#[test]
fn a_copy_for_each_day() {
    let (b, mut t) = with_names("days");
    let days = || { let mut l: Vec<u64> = std::fs::read_dir(&b.0).unwrap().flatten().filter_map(|f| f.file_name().to_str().unwrap().strip_prefix("names.day").and_then(|d| d.parse().ok())).collect(); l.sort(); l };
    for i in 0..40u8 {
        for k in 0..2 { let p = t.named(&format!("Name{i}x{k}"), "5.5.5.5", &format!("b{}", 100 + 2 * i + k)); t.leaves(p); }
        t.pass(86400.0);
    }
    let l = days();
    assert!(l.len() == 30 && l.windows(2).all(|w| w[1] == w[0] + 1), "{l:?}");
    // how it was before that day's first name
    assert_eq!((b.text(&format!("names.day{}", l[29])).lines().last(), b.text(&format!("names.day{}", l[0])).lines().last()), (Some("end 78"), Some("end 20")));
}

#[test]
fn it_cannot_be_written() {
    let (b, mut t) = with_names("not-written");
    let a = t.named("Axel", "5.5.5.5", "b1 g1 k1");
    let gone = b.0.with_extension("gone");
    let _ = std::fs::remove_dir_all(&gone);
    std::fs::rename(&b.0, &gone).unwrap();
    // who has one plays on, and is known; nobody gets a new one
    assert!(t.look(a).is_some());
    t.leaves(a);
    assert_eq!(t.is("b1 g1 k1"), Some("Axel".into()));
    let (m, _) = t.new_game("Driver", "6.6.6.6", "b2 g2").unwrap();
    for _ in 0..20 { assert_eq!(t.ask(m, "Mortimer", 1), Some((CANNOT, 1, "Mortimer".into()))); t.pass(0.5); }
    assert!(crate::log::SAID.lock().unwrap().iter().any(|l| l.starts_with("THE REGISTER OF NAMES CANNOT BE WRITTEN")));
    std::fs::rename(&gone, &b.0).unwrap();
    assert_eq!(t.ask(m, "Mortimer", 1).unwrap().0, YOURS);
}

#[test]
fn by_hand() {
    let (b, mut t) = with_names("by-hand");
    let order = |s: &str| std::fs::write(b.0.join("names_orders"), s).unwrap();
    let a = t.named("Axel", "5.5.5.5", "b1 g1 k1");
    let m = t.named("Mortimer", "6.6.6.6", "b2 g2 k2");
    let g = t.named("Grimm", "7.7.7.7", "b3 g3 k3");
    // Axel has a new PC and is called Mortimer there for the moment
    order("100 move AXEL mortimer\n");
    let mut out = t.a_second();
    out.sort();
    let mut want = vec![a.id, m.id];
    want.sort();
    assert_eq!(out, want);
    assert_eq!((t.is("b2 g2 k2"), t.is("b1 g1 k1"), t.p.get(g.id).is_some()), (Some("Axel".into()), None, true));
    assert!(b.text("names").contains("\norder 100\nend 2\n"));
    // each order once, also after a restart; nonsense and half a line do nothing
    let again = t.named("Mortimer", "6.6.6.6", "b9 g9 k9");
    order("100 move AXEL mortimer\nabc free Axel\n101 free\n102 free Nobody\n103 kill Axel\n\n104 move Axel Axel\n105 free Grimm");
    assert_eq!(t.a_second(), vec![]);
    let mut u = b.table();
    u.p.tick(u.now);
    assert_eq!((u.is("b9 g9 k9"), u.is("b3 g3 k3")), (Some("Mortimer".into()), Some("Grimm".into())));
    order("105 free Grimm\n");
    assert_eq!(t.a_second(), vec![g.id]);
    assert_eq!((t.is("b3 g3 k3"), t.p.names.may("Grimm")), (None, FREE));
    // nobody gets away from a ban
    b.list("Mortimer\n");
    t.a_second();
    while t.p.banned.look(t.now) { for id in t.p.unwanted(t.now) { t.p.gone(t.now, id); } t.pass(1.1); }
    assert!(t.p.get(again.id).is_none());
    order("106 free Mortimer\n107 move Mortimer Axel\n108 move Axel Mortimer\n");
    t.a_second();
    assert_eq!((t.p.names.may("Mortimer"), t.is("b2 g2 k2")), (TAKEN, Some("Axel".into())));
    // a board whose number many have: somebody else was taken for him. He is not any more
    assert_eq!(t.is("b2 g77 k77"), Some("Axel".into()));
    order("109 board Axel\n");
    t.a_second();
    assert_eq!((t.is("b2 g77 k77"), t.is("b2 g2 k2")), (None, Some("Axel".into())));
}

#[test]
fn bans_and_names() {
    let (b, mut t) = with_names("bans");
    b.list("# nobody\n");
    t.round();
    let comes = |t: &mut Table, says: &str, from: &str, p: &str| t.new_game(says, from, p).map(|(p, n)| { t.leaves(p); n }).map_err(|n| n.0);
    let a = t.named("Axel", "5.5.5.5", "b1 g1 k1");
    t.leaves(a);
    // by the name he has, whatever he calls himself. The key in the folder is not taken for his PC: he gave that folder to a friend
    b.list("axel forever rude\nRudeWord\n");
    t.round();
    assert_eq!(comes(&mut t, "Other", "5.5.5.9", "b1 g1 k1"), Err(E_BANNED));
    assert_eq!(comes(&mut t, "Friend", "6.6.6.6", "b2 g2 k1"), Ok(None));
    assert_eq!(comes(&mut t, "Friend", "7.7.7.7", "b9 g1 k9"), Err(E_BANNED));
    assert!(!b.text("known").contains(&"01".repeat(16)) || !b.text("known").contains("-new-"));
    // nobody takes a name that is on the list; a stranger who still calls himself that is that one
    let (f, _) = t.new_game("Friend", "6.6.6.6", "b2 g2 k1").unwrap();
    assert_eq!((t.ask(f, "rudeword", 0), t.ask(f, "rudeword", 1)), (Some((NOT_FOR_PLAYERS, 0, "rudeword".into())), Some((NOT_FOR_PLAYERS, 1, "rudeword".into()))));
    assert_eq!(comes(&mut t, "RudeWord", "8.8.8.8", "b5 g5 k5"), Err(E_BANNED));
    // he is put out while he plays, and his house as well
    assert_eq!(t.ask(f, "Friend", 1).unwrap().0, YOURS);
    b.list("axel\nRudeWord\nFriend\n");
    assert_eq!(t.round(), 1);
    assert_eq!((comes(&mut t, "Any", "6.6.6.6", "b6 g6 k6"), comes(&mut t, "Any", "4.4.4.4", "b2 g2 k1")), (Err(E_BANNED), Err(E_BANNED)));
    // the list of who is on can be read by the window for the bans
    let (x, _) = t.new_game("Any", "4.4.4.5", "b7 g7 k7").unwrap();
    assert!(t.p.here().lines().all(|l| l.split(' ').count() == 4 && l.starts_with(&format!("here {NOBODY} "))) && t.p.here().lines().count() == 1);
    t.leaves(x);
}

/// 5000 names: how long does a change take?
#[test]
fn a_big_register() {
    let (b, mut t) = with_names("big");
    let mut r = Random::open().unwrap();
    let from: Vec<IpAddr> = (0..5000).map(|i| ip(&format!("20.{}.{}.1", i / 250, i % 250))).collect();
    let all: Vec<Vec<Print>> = (0..5000).map(|_| (1..=4).map(|k| (k, r.bytes())).collect()).collect();
    for (i, p) in all.iter().enumerate() { t.p.names.ask_for(i as u32 + 1, &format!("Name{i}"), p, from[i]); }
    let begun = Instant::now();
    assert!(t.p.names.tick(t.now, 1_767_200_000).iter().all(|o| o.1 == YOURS));
    println!("5000 names at once: {:?}, {} KB", begun.elapsed(), b.text("names").len() / 1024);
    let mut l: Vec<Duration> = (0..200).map(|i| {
        t.p.names.ask_for(9999, &format!("More{i}"), &[(1, r.bytes()), (2, r.bytes())], from[i]);
        let begun = Instant::now();
        assert_eq!(t.p.names.tick(t.now, 1_767_200_000)[0].1, YOURS);
        begun.elapsed()
    }).collect();
    l.sort();
    println!("one more: {:?} in the middle, {:?} for 95 of 100, {:?} at worst", l[100], l[190], l[199]);
    let begun = Instant::now();
    for p in &all { assert!(t.p.names.who(p).is_some()); }
    println!("who is it, 5000 times: {:?}", begun.elapsed());
    let begun = Instant::now();
    let mut u = b.table();
    u.p.tick(u.now);
    println!("read at the start: {:?}", begun.elapsed());
    assert!(u.p.names.len() == 5200 && l[100] < Duration::from_millis(20), "{:?}", l[100]);
}

// ---- thrown out of a room ------------------------------------------------------------------------------------------

impl Table {
    fn door(&mut self, p: P, number: u8, out: &[Ipv4Addr]) {
        let b = out.iter().fold(Out::default().raw(&[number; 16]).u8(out.len() as u8), |o, a| o.ip((*a).into()));
        assert_eq!((self.p.request(self.now, p.id, LOBBY_DOOR, &mut In(&b.0)), self.out()), (Ok(None), vec![]));
    }
    /// Does he have this host's room in his list, and does the server bring the two together, whoever of them asks?
    fn sees(&mut self, p: P, host: P) -> bool {
        self.pass(1.5);
        let what = self.p.said_by(host.id);
        self.room(host, &what);
        let listed = self.look(p).unwrap().iter().any(|r| r.0 == host.ip);
        for (a, b) in [(p, host), (host, p)] {
            let o = self.meet(a, b.ip);
            self.pass(1.5);
            if listed { told(&o, a, b); } else { assert_eq!(o, [Do::Tell(a.id, [&[LAN_NOBODY, 0, 4][..], &b.ip.octets()].concat())]); }
        }
        listed
    }
}
/// A game of 1.1.7 or later, without names.
fn plain(t: &mut Table, name: &str, from: &str, p: &str) -> P { let (id, ack) = t.p.hello(t.now, ip(from), &mut In(&hello_of(name, "", &pc(p))), None).unwrap(); let k = In(&ack.0[8..]).u32().unwrap(); t.join((id, k), Ipv4Addr::UNSPECIFIED, None) }

#[test]
fn thrown_out() {
    for names in [false, true] {
        let b = Bans::new("thrown");
        b.names(if names { "on 100" } else { "off" });
        let mut t = b.table();
        t.p.tick(t.now);
        let new = |t: &mut Table, name: &str, from: &str, p: &str| if names { let (x, had) = t.new_game(name, from, p).unwrap(); if had.is_none() { assert_eq!(t.ask(x, name, 1).unwrap().0, YOURS); } x } else { plain(t, name, from, p) };
        let host = new(&mut t, "Host", "1.1.1.1", "b1 g1 k1");
        let (bad, bro, c) = (new(&mut t, "Bad", "5.5.5.5", "b2 g2 k2"), new(&mut t, "Brother", "5.5.5.5", "b3 g3 k2"), new(&mut t, "Third", "6.6.6.6", "b4 g4 k4"));
        // the mark of a room with a password is a byte of what the host says: it goes through as it is
        let mut what = [0u8; 300];
        (what[298], what[299]) = (4, 1);
        t.room(host, &what);
        t.door(host, 7, &[]);
        assert_eq!(t.look(c).unwrap()[0].1[299], 1);
        assert!(t.sees(bad, host) && t.sees(bro, host) && t.sees(c, host));
        // a guest cannot do it for the host, nor say that the number is his; nobody without a room; and a frame that is cut off is refused
        t.door(c, 7, &[bro.ip]);
        t.room(c, &what);
        t.door(c, 7, &[bro.ip]);
        t.room(c, &[]);
        for bad in [&[7u8; 15][..], &[7; 16], &[&[7u8; 16][..], &[2, 10, 77, 1, 1]].concat()] { assert_eq!(t.p.request(t.now, host.id, LOBBY_DOOR, &mut In(bad)), Err(E_BAD_REQUEST)); }
        assert!(t.sees(bro, host));
        t.room(host, &what);
        t.door(host, 7, &[bad.ip, host.ip, "10.77.200.200".parse().unwrap()]);
        assert!(!t.sees(bad, host));
        t.room(host, &what);
        assert!(t.sees(bro, host) && t.sees(c, host) && t.look(host).is_some());
        // he comes back with another name, from elsewhere: the same PC
        t.leaves(bad);
        t.pass(1.0);
        t.room(host, &what);
        let bad = new(&mut t, "Angel", "7.7.7.7", "b2 g2 k2");
        assert!(!t.sees(bad, host));
        // the address he had goes to somebody else one day, and the host still says it with all the others
        t.pass(601.0);
        t.p.tick(t.now);
        t.room(host, &what);
        t.door(host, 7, &[bad.ip]);
        // the host leaves, and the next one has the room: the same number. A minute long it is remembered for him
        t.leaves(host);
        t.pass(20.0);
        t.p.tick(t.now);
        t.room(bad, &what);
        t.door(bad, 7, &[c.ip]); // not him
        t.room(bad, &[]);
        t.room(c, &what);
        t.door(c, 7, &[]);
        assert!(!t.sees(bad, c) && t.sees(bro, c));
        // the connection of the host breaks: his room is still his
        t.room(c, &what);
        t.door(c, 7, &[]);
        // the room is gone, and a while later all that was known about it
        t.room(c, &[]);
        let left = t.p.remembered();
        t.pass(61.0);
        t.p.tick(t.now);
        assert_eq!(left - t.p.remembered(), 1);
        t.room(c, &what);
        t.door(c, 7, &[]);
        assert!(t.sees(bad, c));
    }
}

/// Addresses go from hand to hand, and a list does not grow for ever.
#[test]
fn many_thrown_out() {
    let mut t = Table::new();
    let host = plain(&mut t, "Host", "1.1.1.1", "b1");
    t.room(host, &[1; 300]);
    let a = plain(&mut t, "Axel", "5.5.5.5", "b2");
    t.door(host, 7, &[a.ip]);
    t.leaves(a);
    t.pass(5.0);
    t.room(host, &[1; 300]);
    t.door(host, 7, &[a.ip]);
    let h = t.p.hello(t.now, ip("5.5.5.5"), &mut In(&hello_of("Brother", "", &pc("b3"))), None).unwrap();
    let c = t.join((h.0, 0), a.ip, None);
    assert_eq!(c.ip, a.ip);
    t.door(host, 7, &[a.ip]);
    assert!(t.sees(c, host));
    // a PC that says nothing about itself: the name
    let d = t.player("Silent", "6.6.6.6");
    t.room(host, &[1; 300]);
    t.door(host, 7, &[a.ip, d.ip]);
    assert!(!t.sees(d, host));
    for i in 0..200 { let p = plain(&mut t, &format!("p{i}x"), &format!("20.0.{i}.1"), &format!("g{i}")); t.room(host, &[1; 300]); t.door(host, 7, &[p.ip]); t.leaves(p); }
    for i in 0..1100u32 {
        let p = plain(&mut t, "Other", "9.9.9.9", "b200");
        t.room(p, &[1; 300]);
        let b = Out::default().u32(i).raw(&[9; 12]).u8(1).ip(host.ip.into());
        assert_eq!(t.p.request(t.now, p.id, LOBBY_DOOR, &mut In(&b.0)), Ok(None));
        t.leaves(p);
    }
    assert!(t.p.remembered() <= 1024 + 1400);
    t.pass(700.0);
    t.p.tick(t.now);
    assert_eq!(t.p.remembered(), 0);
}
