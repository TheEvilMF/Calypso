// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! Who is here, which address everybody has, who meets whom and what the one may know of the other. No sockets and no clock in here: what came in goes in together with the time, what is to be done
//! about it comes out (`out`), so that the tests can play an hour in a moment.

use crate::banned::{Banned, Pc};
use crate::files::{self, Files, Say};
use crate::honors::Honors;
use crate::log::log;
use crate::names::{self, Names, Print};
use crate::reports::{Reports, Sender};
use crate::sha::sha256;
use crate::sys::{Bucket, Random};
use crate::wire::*;
use std::collections::hash_map::RandomState;
use std::collections::HashMap;
use std::hash::BuildHasher;
use std::net::{IpAddr, Ipv4Addr, SocketAddr};
use std::time::{Duration, Instant};

pub const MAX_PLAYERS: usize = 2000;
/// Behind one public address (`houses`).
pub const PER_HOUSE: usize = 32;
/// The players' network is 10.77.0.0/16.
const NET: [u8; 2] = [10, 77];
/// So long an address waits for its player after his connection ended: his match may still be running, and whoever got the address would get his packets.
const KEEP: Duration = Duration::from_secs(600);
const MAX_KEPT: usize = 4096;
/// Two who were brought together so recently are not brought together again: they both asked at the same time.
const AGAIN: Duration = Duration::from_millis(1200);
/// So long after a meeting the two still look for each other, and a new way to one of them is worth another meeting.
const LATE: Duration = Duration::from_secs(8);
const MAX_MET: usize = 256;
/// Who asks for addresses nobody has goes through them all, to find out who is there and where. For so many different ones a house may ask at once, and for so many a second; then it meets nobody any more, or a
/// household could have the public addresses of all the players in two minutes. (An honest game asks for somebody who has just gone; again and again, which costs nothing.)
const VAIN: (f64, f64) = (256.0, 0.2);
/// How often others may ask for one player. When more than half of it is gone, whoever has just met him and asks again takes it from his house, which has so much for that at once and a second: or one household could
/// keep everybody else from meeting him. (Whoever asks for the first time does not: everybody who opens the list asks for every host in it.)
const ASKED: (f64, f64) = (320.0, 40.0);
const CROWD: (f64, f64) = (64.0, 4.0);
/// An endpoint nobody probed from for so long is gone: his router may have given the port to somebody else.
const FRESH: Duration = Duration::from_secs(60);
const MAX_WAYS: usize = 8;

/// A room is forgotten when its host has said nothing about it for so long: he repeats it every 5 s, also while his game loads. With his connection it goes at once.
const STALE: Duration = Duration::from_secs(12);
/// What a host says about his room is his game's own answer to a search (300 bytes). Nobody looks into it here.
const MAX_ROOM: usize = 476;
/// So many rooms are in one list, the oldest first, and so many bytes of it in one frame: a game takes frames of up to 4096 bytes, the head included. All of it stays below what `net` keeps for one who does not read.
const MAX_LIST: usize = 128;
/// All lists together, in bytes at once and a second. Whoever finds nothing left gets no list and asks again in 3 s. (300 people who look all the time at 128 rooms: 4 MB/s.)
const PIPE: (f64, f64) = (2e7, 1e7);
const PAGE: usize = 4000;
/// The rooms people were thrown out of, and how many of one room: they stay out as long as it is there, and so long after (its host leaves and another one takes over, or his line broke).
const MAX_SHUT: usize = 1024;
const MAX_THROWN: usize = 64;
const SHUT: Duration = Duration::from_secs(60);

/// The first version of the game that knows about names, and says of each number what it is.
const NAMES_FROM: [u32; 3] = [1, 1, 8];

/// His files (files.rs): whoever does not answer for so long is one whose files cannot be checked; and so long after the first question he plays all the same.
const NO_ANSWER: Duration = Duration::from_secs(60);
const PATIENCE: Duration = Duration::from_secs(600);
/// He is asked again after so many seconds, and up to so many more.
const ASK_AGAIN: (u64, u32) = (480, 421);

/// A player, for as long as his connection lasts. Random, so that together with the token nobody can guess what he signs his datagrams with.
pub type Id = u32;
/// Title and version. Only players of the same game see each other: after a new release those who still play the old one stay among themselves.
type Game = ([u8; 12], Vec<u8>);

/// The way a datagram came: the socket, and the sender as that socket shows him. An answer goes back the same way.
#[derive(Clone, Copy, PartialEq, Debug)]
pub struct Line { pub via: u8, pub at: SocketAddr }

#[derive(Clone, PartialEq, Debug)]
pub enum Do {
    Tell(Id, Vec<u8>),
    /// He is back on another connection: this one is over.
    Drop(Id),
    /// His connection is over for this reason; he comes back by himself.
    Close(Id, &'static str),
    Send(Line, Vec<u8>),
}

/// An address others may reach a player at. Kinds: 0 in his own network, 1 a door his router opened, 2 IPv6, 3 his UDP socket as we see it.
#[derive(Clone, Copy, PartialEq, Debug)]
struct Way { kind: u8, ip: IpAddr, port: u16 }

#[derive(Clone, Copy)]
struct Seen { ip: IpAddr, port: u16, when: Instant }

struct Met { who: Id, when: Instant, asked: bool }

/// The room a player is the host of: what he says about it, since when there is one, when he last said it; its number, which the people in it know and nobody else.
struct Room { what: Vec<u8>, since: Instant, when: Instant, number: Option<[u8; 16]> }

/// Somebody who was thrown out of a room: with names it is his name (that is his PC), without them his PC; if it says nothing, what he called himself. Never his house: he may have a brother.
struct Thrown { name: String, named: bool, pcs: Vec<Pc> }
impl Thrown {
    fn is(&self, p: &Player) -> bool { if self.named && p.named || self.pcs.is_empty() { self.name.eq_ignore_ascii_case(&p.name) } else { p.pcs.iter().any(|x| self.pcs.contains(x)) } }
}
/// All of them, by the number of the room. `done`: addresses that were looked up already; an address goes from hand to hand.
struct Shut { out: Vec<Thrown>, done: Vec<Ipv4Addr>, when: Instant }

/// What he was asked about his files and what he said. `open`: he may play with others.
struct Paper { number: [u8; 16], first: Option<Instant>, asked: Instant, next: Instant, answered: bool, say: Option<Say>, told: Option<Verdict>, open: bool, said: bool }
#[derive(Clone, Copy, PartialEq)]
enum Verdict { Open, Wait, Shut(u16, u8) }

struct Kept { id: Id, token: u32, from: IpAddr, until: Instant }

/// What a house has left of `VAIN` and `CROWD`.
struct House { vain: Bucket, crowd: Bucket }

pub struct Player {
    pub name: String,                               // the one the server knows him by, or what he calls himself, or `NOBODY`
    named: bool,                                    // it is his for ever (names.rs)
    speaks: bool,                                   // his game knows about names
    prints: Vec<Print>,                             // what his PC says it is, with the kinds: only `names` looks at it
    game: Game,
    token: u32,
    from: IpAddr,                                   // of his control connection
    pcs: Vec<Pc>,                                   // what his PC says it is: nobody else's business, only `banned` looks at it
    came: u64,
    pub lan: Option<Ipv4Addr>,                      // his address in the players' network
    seen4: Option<Seen>, seen6: Option<Seen>,       // his game's UDP socket from outside, by his probes; only addresses that are his (`probe`)
    says: Vec<Way>,                                 // how he can be reached by his own account
    news: Option<Instant>,                          // when there was last a way to him that had not been there before
    met: Vec<Met>,
    vain: Vec<Ipv4Addr>,                            // the last ones he asked for and was told that nobody has them
    asks: Bucket, asked: Bucket, probes: Bucket, looks: Bucket, words: Bucket,
    room: Option<Room>,
    paper: Paper,
    waits: bool,                                    // for the list, until he may have it
    honors: Option<[u8; 16]>,                       // he has asked who has an aura; on which vehicles he wears none
    honors_at: Option<Instant>,                     // when that counted last
}

#[derive(Default)]
pub struct Count { pub most: usize, pub joined: u64, pub meetings: u64, pub lists: u64, pub refused: u64, pub odd: u64 }

pub struct Players {
    pub out: Vec<Do>,
    pub count: Count,
    pub banned: Banned,
    pub names: Names,
    pub honors: Honors,
    pub files: Files,
    pub reports: Reports,
    /// For the log, and anybody could cause them as often as he likes.
    pub grumbles: Vec<String>,
    shut: HashMap<[u8; 16], Shut>,
    random: Random,
    players: HashMap<Id, Player>,
    at: HashMap<Ipv4Addr, Id>,
    kept: HashMap<Ipv4Addr, Kept>,
    homes: HashMap<(IpAddr, u32), House>,           // those that have not everything left
    pipe: Bucket,
    words: RandomState,                             // what `probe` sends to an address
}

fn since(now: Instant, t: Instant) -> Duration { now.saturating_duration_since(t) }
fn some<T>(v: Option<T>) -> Result<T, u32> { v.ok_or(E_BAD_REQUEST) }
/// The front of an IPv6 address; an IPv4 address as it is.
fn front(a: IpAddr, bits: u32) -> IpAddr { match a { IpAddr::V4(_) => a, IpAddr::V6(v) => IpAddr::V6((u128::from(v) & !0 << (128 - bits)).into()) } }
/// Everybody behind one router: the same public IPv4 address, or the same /64 of IPv6.
pub fn house(a: IpAddr) -> IpAddr { front(a, 64) }
/// Where a limit per house counts, and how much of it one of anything takes: in his house, and for IPv6 also in the /48, twice as large there. It can be one person's, with 65,536 houses in it.
pub fn houses(a: IpAddr) -> impl Iterator<Item = ((IpAddr, u32), f64)> { [(64, 1.0), (48, 0.5)].into_iter().take(1 + a.is_ipv6() as usize).map(move |(bits, n)| ((front(a, bits), bits), n)) }
/// An address a player can have: not the network's own ones (.0, .255), its router (.1) or the one a game has before it is given one (10.77.254.1).
fn usable(a: Ipv4Addr) -> bool { let o = a.octets(); o[..2] == NET && (1..=253).contains(&o[2]) && (2..=254).contains(&o[3]) }
fn printable(b: &[u8]) -> bool { b.iter().all(|c| c.is_ascii_alphanumeric() || matches!(c, b'-' | b'_')) }
/// PSN's rule for online IDs: 3 to 16 letters, digits, '-' and '_', a letter first.
pub fn name_ok(b: &[u8]) -> bool { (3..=16).contains(&b.len()) && b[0].is_ascii_alphabetic() && printable(b) }
/// Is this version of the game from before there were names? What is not three numbers is none.
fn before_names(version: &[u8]) -> bool {
    let v: Option<Vec<u32>> = std::str::from_utf8(version).ok().and_then(|v| v.split('.').map(|n| n.parse().ok()).collect());
    v.is_some_and(|v| v.len() == 3 && v[..] < NAMES_FROM[..])
}

impl Player {
    fn public4(&self) -> Option<IpAddr> { if self.from.is_ipv4() { Some(self.from) } else { self.seen4.map(|s| s.ip) } }
    fn public6(&self) -> Option<IpAddr> { if self.from.is_ipv6() { Some(self.from) } else { self.seen6.map(|s| s.ip) }.map(house) }
    fn same_house(&self, o: &Player) -> bool {
        match (self.public4(), o.public4()) { (Some(a), Some(b)) => a == b, _ => self.public6().is_some() && self.public6() == o.public6() }
    }

    /// How others may try to reach him: what he said, as far as it is true, and his UDP socket as we see it. Somebody who names an address that is not his would send the others' knocking there.
    /// `home`: for somebody in the same house. Only he is told addresses in there, they are nobody else's business.
    fn ways(&self, now: Instant, home: bool) -> Vec<Way> {
        let fresh = |s: &Seen| since(now, s.when) < FRESH;
        let (four, six) = (self.seen4.filter(fresh), self.seen6.filter(fresh));
        let true_one = |w: &&Way| match (w.kind, w.ip) {
            (0, IpAddr::V4(a)) => home && (a.is_private() || a.is_link_local() || a.is_loopback() && self.from.is_loopback()),
            (1, IpAddr::V4(_)) => w.ip == self.from || four.is_some_and(|s| s.ip == w.ip),
            (2, IpAddr::V6(a)) => six.is_some_and(|s| s.ip == w.ip) && (a.segments()[0] & 0xE000 == 0x2000 || a.is_loopback()),
            _ => false,
        };
        let mut l: Vec<Way> = self.says.iter().filter(true_one).copied().collect();
        // one door and one IPv6 address: his game has no more of them, and every one more is something the others knock at
        for k in [1, 2] { let mut n = 0; l.retain(|w| w.kind != k || { n += 1; n == 1 }); }
        l.extend(four.map(|s| Way { kind: 3, ip: s.ip, port: s.port }));
        l
    }
}

impl Players {
    pub fn new(now: Instant) -> std::io::Result<Self> {
        Ok(Self {
            out: vec![], count: Count::default(), banned: Banned::default(), names: Names::default(), honors: Honors::default(), files: Files::default(), reports: Reports::default(), grumbles: vec![], shut: HashMap::new(), random: Random::open()?, players: HashMap::new(), at: HashMap::new(), kept: HashMap::new(), homes: HashMap::new(),
            pipe: Bucket::new(now, PIPE.0, PIPE.1), words: RandomState::new(),
        })
    }
    pub fn len(&self) -> usize { self.players.len() }
    pub fn get(&self, id: Id) -> Option<&Player> { self.players.get(&id) }
    /// He is no player but somebody who looks at the Showcase: his name, if it is his for ever, and what his PC says it is.
    pub fn visitor(&mut self, now: Instant, id: Id) -> Option<(Option<String>, Vec<Pc>)> { self.gone(now, id).map(|p| (p.named.then_some(p.name), p.pcs)) }
    /// What is kept of people who are not here any more.
    #[cfg(test)]
    pub fn remembered(&self) -> usize { self.kept.len() + self.homes.len() + self.shut.len() }

    /// title [12] | name [16] | port u16 (not used any more) | version: length u16, text | his PC (from 1.1.5 on): how many u8, each [16] | from 1.1.8 on: 2 u8, the kind of each u8
    ///    ->   user u32 | public IPv4 address [4] | token u32 | 0 u8 | to a game from 1.1.8 on: names u8 (0 off, 1 he has one, 2 he needs one) | his name [16] | 1 u8: match reports are wanted (nothing: they are not)
    pub fn hello(&mut self, now: Instant, from: IpAddr, b: &mut In, version: Option<&str>) -> Result<(Id, Out), No> {
        let (t, name, _) = (some(b.text(12))?, some(b.text(16))?, some(b.u16())?);
        if !name_ok(name) || t.is_empty() || !printable(t) { return Err(E_BAD_REQUEST.into()); }
        let has = b.blob().unwrap_or_default();
        let n = b.u8().unwrap_or(0).min(4) as usize;
        let all: Vec<Pc> = (0..n).map_while(|_| b.array()).collect();
        let kinds = if all.len() == n && b.u8() == Some(2) { b.take(n) } else { None };
        // the key in Calypso's folder (kind 4) goes to a friend with the folder: a ban does not
        let pcs: Vec<Pc> = all.iter().enumerate().filter(|(i, p)| **p != [0; 16] && kinds.is_none_or(|k| (1..=3).contains(&k[*i]))).map(|(_, p)| *p).collect();
        let mut prints: Vec<Print> = vec![];
        for (k, p) in kinds.unwrap_or_default().iter().zip(&all) { if (names::BOARD..=names::KEY).contains(k) && *p != [0; 16] && prints.iter().all(|x| x.0 != *k) { prints.push((*k, *p)); } }
        let mut name = String::from_utf8_lossy(name).into_owned();
        let says = name.clone();
        // what he calls himself counts for nothing when there are names. (Not for whoever only looks whether we are here: check.rs)
        let (on, speaks) = (self.names.on() && t != b"CHECK", kinds.is_some());
        let mut who = if on && speaks { self.names.who(&prints) } else { None };
        if on && speaks { name = who.map_or(names::NOBODY, |i| self.names.name(i)).into(); }
        // before the version: what a banned player comes with is to be known even if he has an old game. A stranger who still has a banned name in his settings is that one
        let known = if name == names::NOBODY && self.banned.listed(&says) { &says } else { &name };
        if let Some((left, why)) = self.banned.is(now, known, from, &pcs) { return Err(No(E_BANNED, Out::default().u32(left).blob(why.as_bytes()))); }
        // with names an old game is only let in as long as it is the one that is wanted: whoever says that he has a new one has to say who he is
        let wrong = |v: &str| Err(No(E_VERSION, Out::default().blob(v.as_bytes())));
        if let Some(v) = version.filter(|v| v.as_bytes() != has) { return wrong(v); }
        if on && !speaks && !before_names(has) { return wrong(version.unwrap_or_default()); }
        let mut game: Game = ([0; 12], has.to_vec());
        game.0[..t.len()].copy_from_slice(t);
        if let Some(i) = who {
            if let Some((id, here)) = self.players.iter().find(|(_, p)| p.named && p.name == name && !names::same_pc(&p.prints, &prints)).map(|(id, p)| (*id, p.prints.clone())) {
                if !names::twins(&here, &prints) { return Err(No(E_ELSEWHERE, Out::default().name(&name))); }
                if self.names.parted(i, &here, &prints) { self.out.push(Do::Close(id, "has the number of somebody else's board")); } else { who = None; name = names::NOBODY.into(); }
            }
        } else if name != names::NOBODY {
            // the same name in the same house may be him again, or his brother with a copy of his settings: both can be here (`join` finds out)
            if self.players.values().any(|p| p.game == game && p.name.eq_ignore_ascii_case(&name) && house(p.from) != house(from)) { return Err(E_NAME_TAKEN.into()); }
            // an old game beside those that have names
            if on && t != b"CHECK" && [names::TAKEN, names::TOO_CLOSE].contains(&self.names.may(&name)) { return Err(E_NAME_TAKEN.into()); }
        }
        let full = |((a, bits), n): ((IpAddr, u32), f64)| self.players.values().filter(|p| front(p.from, bits) == a).count() as f64 * n >= PER_HOUSE as f64;
        if self.players.len() >= MAX_PLAYERS || houses(from).any(full) { return Err(E_LIMIT.into()); }
        let (mut id, token) = (0, self.random.u32());
        while id == 0 || self.players.contains_key(&id) { id = self.random.u32(); }
        if name != names::NOBODY { self.banned.came(now, &name, from, &pcs); }
        if let Some(i) = who { self.names.learn(i, &prints); }
        let b = |most, rate| Bucket::new(now, most, rate);
        let paper = Paper { number: [0; 16], first: None, asked: now, next: now, answered: false, say: None, told: None, open: self.files.must(&game.1) == 0, said: false };
        // a game from before 1.1.8 hears what it always heard
        let more = if !speaks { Out::default() } else { Out::default().u8(if !on { 0 } else if who.is_some() { 1 } else { 2 }).name(if who.is_some() { &name } else { "" }) };
        let more = if speaks && self.reports.on() { more.u8(1) } else { more };
        self.players.insert(id, Player {
            name, named: who.is_some(), speaks, prints, game, token, from, pcs, came: self.banned.wall(now), lan: None, seen4: None, seen6: None, says: vec![], news: None, met: vec![], vain: vec![],
            asks: b(160.0, 20.0), asked: b(ASKED.0, ASKED.1), probes: b(16.0, 5.0), looks: b(4.0, 1.0), words: b(5.0, 5.0), room: None, paper, waits: false, honors: None, honors_at: None,
        });
        self.count.most = self.count.most.max(self.players.len());
        let four = match from { IpAddr::V4(a) => a, _ => Ipv4Addr::UNSPECIFIED };
        Ok((id, Out::default().u32(id).ip(four.into()).u32(token).u8(0).raw(&more.0)))
    }

    /// Something a player asks for on his connection.
    pub fn request(&mut self, now: Instant, me: Id, kind: u8, b: &mut In) -> Result<Option<(u8, Out)>, u32> {
        match kind {
            // the address he would like [4] | who he was on the connection that broke: user u32, token u32 (or nothing)
            JOIN_LAN => {
                let wish = some(b.ip4())?;
                let ticket = b.u32().zip(b.u32());
                let ip = self.join(now, me, wish, ticket)?;
                Ok(Some((LAN_JOINED, Out::default().ip(ip.into()))))
            }
            // how many u8 | each: kind u8, address [4 or 16], port u16
            LAN_SELF => {
                let mut says = vec![];
                for _ in 0..some(b.u8())?.min(MAX_WAYS as u8) {
                    let kind = some(b.u8())?;
                    let ip = match kind { 0 | 1 => some(b.ip4())?.into(), 2 => some(b.ip6())?.into(), _ => return Err(E_BAD_REQUEST) };
                    let w = Way { kind, ip, port: some(b.u16())? };
                    if w.port != 0 && !says.contains(&w) { says.push(w); }
                }
                self.change(now, me, |p| p.says = says);
                Ok(None)
            }
            LAN_MEET => { let ip = some(b.ip4())?; self.meet(now, me, ip); Ok(None) }
            // his game's answer to somebody who looks for rooms; nothing: he has none any more
            LOBBY_SET => {
                let what = b.0;
                if what.len() > MAX_ROOM { return Err(E_BAD_REQUEST); }
                if let Some(p) = self.players.get_mut(&me).filter(|p| p.lan.is_some()) {
                    let (since, number) = p.room.as_ref().map_or((now, None), |r| (r.since, r.number));
                    p.room = (!what.is_empty()).then(|| Room { what: what.to_vec(), since, when: now, number });
                }
                Ok(None)
            }
            LOBBY_DOOR => {
                let number = some(b.array())?;
                let out: Vec<Ipv4Addr> = some((0..some(b.u8())?).map(|_| b.ip4()).collect())?;
                self.door(now, me, number, &out);
                Ok(None)
            }
            NAME_ASK => { let (take, name) = (some(b.u8())?, some(b.array())?); self.name(now, me, take == 1, name); Ok(None) }
            FILES_SAY => { let (form, say, proof) = (some(b.u8())?, some(b.array())?, some(b.array())?); if form != 1 { return Err(E_BAD_REQUEST); } self.answer(now, me, &say, &proof)?; Ok(None) }
            LOBBY_LIST => { self.rooms(now, me); Ok(None) }
            HONOR_ASK => {
                let (form, off) = (some(b.u8())?, some(b.array())?);
                let p = self.players.get_mut(&me).filter(|p| p.lan.is_some() && form == 1 && b.0.is_empty()).ok_or(E_BAD_REQUEST)?;
                if p.honors.replace(off).is_none() { self.out.push(Do::Tell(me, self.honors.list())); }
                Ok(None)
            }
            MATCH_REPORT => { self.report(now, me, b.0); Ok(None) }
            #[cfg(test)]
            0x7E => panic!("asked for by a test"),
            _ => Err(E_BAD_REQUEST),
        }
    }

    /// Gives him an address: the one he had before, if it is still his, else a free one. A random one: after a restart of the server a newcomer must not get what somebody in a running match still has.
    fn join(&mut self, now: Instant, me: Id, wish: Ipv4Addr, ticket: Option<(Id, u32)>) -> Result<Ipv4Addr, u32> {
        let p = self.players.get(&me).ok_or(E_NO_HELLO)?;
        if let Some(ip) = p.lan { return Ok(ip); }
        let home = house(p.from);
        let old = self.at.get(&wish).copied();
        let his = usable(wish) && match old.and_then(|o| Some((o, self.players.get(&o)?))) {
            // still taken: by himself, from a connection we have not noticed the end of?
            Some((id, o)) => ticket == Some((id, o.token)) || home == house(o.from) && o.game == p.game && p.name != names::NOBODY && o.name.eq_ignore_ascii_case(&p.name),
            None => self.kept.get(&wish).is_none_or(|k| k.until <= now || ticket == Some((k.id, k.token)) || home == house(k.from)),
        };
        let ip = if his { wish } else {
            let free = |a: &Ipv4Addr| usable(*a) && !self.at.contains_key(a) && self.kept.get(a).is_none_or(|k| k.until <= now);
            (0..500).map(|_| { let [c, d] = self.random.bytes(); Ipv4Addr::new(NET[0], NET[1], c, d) }).find(free).ok_or(E_LIMIT)?
        };
        // his connection was made anew: his room stays in the list
        let room = old.filter(|_| his).and_then(|o| { self.out.push(Do::Drop(o)); self.remove(o)?.room });
        self.kept.remove(&ip);
        self.at.insert(ip, me);
        if let Some(p) = self.players.get_mut(&me) { (p.lan, p.room) = (Some(ip), room); }
        self.count.joined += 1;
        Ok(ip)
    }

    /// Who is here, for `Banned::tell`.
    pub fn here(&self) -> String {
        // how many people are in his room: the only thing in what a host says that is looked at here (Twisted Metal's answer to a search, 300 bytes)
        let people = |r: &Room| if r.what.len() == 300 { r.what[298].clamp(1, 18) } else { 1 };
        let mut l: Vec<String> = self.players.values().filter(|p| p.lan.is_some()).map(|p| format!("here {} {} {}\n", p.name, p.came, p.room.as_ref().map_or("-".into(), |r| people(r).to_string()))).collect();
        l.sort();
        let mut w: Vec<String> = self.players.values().filter(|p| p.lan.is_some() && p.named && self.honors.wears(&p.name)).map(|p| format!("wears {}\n", p.name)).collect();
        w.sort();
        l.concat() + &w.concat()
    }

    /// Who of those that are here is kept out by now. It may find a house or a PC whose others it has passed already: then `Banned::look` asks for another round.
    pub fn unwanted(&mut self, now: Instant) -> Vec<Id> {
        self.players.iter().filter(|(_, p)| self.banned.is(now, &p.name, p.from, &p.pcs).is_some()).map(|(id, _)| *id).collect()
    }

    fn remove(&mut self, id: Id) -> Option<Player> {
        let p = self.players.remove(&id)?;
        self.names.forget(id);
        if let Some(ip) = p.lan { self.at.remove(&ip); }
        Some(p)
    }

    /// His connection ended. Nobody is told: his match goes on without us.
    pub fn gone(&mut self, now: Instant, id: Id) -> Option<Player> {
        let p = self.remove(id)?;
        if let Some(ip) = p.lan {
            if self.kept.len() >= MAX_KEPT { if let Some(k) = self.kept.iter().min_by_key(|(_, k)| k.until).map(|(k, _)| *k) { self.kept.remove(&k); } }
            self.kept.insert(ip, Kept { id, token: p.token, from: p.from, until: now + KEEP });
        }
        Some(p)
    }

    // ---- meetings ----------------------------------------------------------------------------------------------------

    /// "Bring me together with this player": both are told how to reach the other, and a secret that nobody else knows.
    fn meet(&mut self, now: Instant, me: Id, ip: Ipv4Addr) {
        let other = self.at.get(&ip).copied().filter(|&o| o != me && self.players.get(&o).map(|q| &q.game) == self.players.get(&me).map(|p| &p.game));
        let Some(p) = self.players.get(&me).filter(|p| self.may(p)) else { return };
        // somebody who may not play yet: he asks again, and meanwhile hears nothing. Thrown out of the other one's room: there is nobody
        if let Some(q) = other.and_then(|o| self.players.get(&o)) {
            if !self.may(q) { return; }
            if !self.may_meet(p, q) { return self.out.push(Do::Tell(me, frame(LAN_NOBODY, &ip.octets()))); }
        }
        let Some(p) = self.players.get_mut(&me) else { return };
        if p.lan.is_none() || !p.asks.take(now, 1.0) { return; }
        let from = p.from;
        let Some(other) = other else {
            let new = !p.vain.contains(&ip);
            if !self.house_has(now, from, |h| &mut h.vain, new) { return; }
            if let Some(p) = self.players.get_mut(&me).filter(|_| new) {
                if p.vain.len() >= MAX_MET { p.vain.remove(0); }
                p.vain.push(ip);
            }
            return self.out.push(Do::Tell(me, frame(LAN_NOBODY, &ip.octets())));
        };
        let told = p.met.iter().find(|m| m.who == other).map(|m| m.when);
        let mine = p.news;
        if !self.house_has(now, from, |h| &mut h.vain, false) { return; }
        let Some(q) = self.players.get_mut(&other) else { return };
        // both have just heard all there is to say
        if told.is_some_and(|t| since(now, t) < AGAIN && mine.is_none_or(|n| n <= t) && q.news.is_none_or(|n| n <= t)) { return; }
        if self.asked(now, from, other, told.is_some_and(|t| since(now, t) < LATE)) { self.introduce(now, me, other); }
    }

    /// Has his house (`houses`) something left of it? `take`: then it has one less now.
    fn house_has(&mut self, now: Instant, from: IpAddr, of: fn(&mut House) -> &mut Bucket, take: bool) -> bool {
        let ok = houses(from).all(|(h, n)| self.homes.get_mut(&h).is_none_or(|h| { let b = of(h); b.fill(now); b.left >= n }));
        if ok && take {
            for (h, n) in houses(from) {
                if self.homes.len() >= MAX_KEPT && !self.homes.contains_key(&h) {
                    if let Some(k) = self.homes.iter().max_by(|a, b| (a.1.vain.left + a.1.crowd.left).total_cmp(&(b.1.vain.left + b.1.crowd.left))).map(|(k, _)| *k) { self.homes.remove(&k); }
                }
                of(self.homes.entry(h).or_insert_with(|| House { vain: Bucket::new(now, VAIN.0, VAIN.1), crowd: Bucket::new(now, CROWD.0, CROWD.1) })).left -= n;
            }
        }
        ok
    }

    /// Somebody from there wants to meet him (`again`: they have just met): is there a meeting left for that?
    fn asked(&mut self, now: Instant, from: IpAddr, who: Id, again: bool) -> bool {
        let Some(q) = self.players.get_mut(&who) else { return false };
        q.asked.fill(now);
        let crowd = again && q.asked.left < ASKED.0 / 2.0;
        (!crowd || self.house_has(now, from, |h| &mut h.crowd, true)) && self.players.get_mut(&who).is_some_and(|q| q.asked.take(now, 1.0))
    }

    /// address [4] of the other | secret [16] | who asked u8 (1: you) | how many ways u8 | each: kind u8, address [4 or 16], port u16 | when there are names: his [16]
    fn introduce(&mut self, now: Instant, a: Id, b: Id) {
        let (Some(p), Some(q)) = (self.players.get(&a), self.players.get(&b)) else { return };
        let (Some(ip), Some(iq)) = (p.lan, q.lan) else { return };
        let (home, secret) = (p.same_house(q), self.random.bytes::<16>());
        let about = |o: &Player, ip: Ipv4Addr, asked: u8| {
            let l = o.ways(now, home);
            let head = Out::default().ip(ip.into()).raw(&secret).u8(asked).u8(l.len() as u8);
            let l = l.iter().fold(head, |o, w| o.u8(w.kind).ip(w.ip).u16(w.port));
            frame(LAN_PEER, &if self.names.on() { l.name(&o.name) } else { l }.0)
        };
        let (to_a, to_b) = (about(q, iq, 1), about(p, ip, 0));
        self.out.extend([Do::Tell(a, to_a), Do::Tell(b, to_b)]);
        self.reports.meet(now, &p.name, &q.name);
        for (x, who, asked) in [(a, b, true), (b, a, false)] {
            let Some(p) = self.players.get_mut(&x) else { continue };
            p.met.retain(|m| m.who != who && since(now, m.when) < LATE);
            if p.met.len() >= MAX_MET { p.met.remove(0); }
            p.met.push(Met { who, when: now, asked });
        }
        self.count.meetings += 1;
    }

    /// Something about how he can be reached changes. If that opens a way whoever he met a moment ago has not heard of, they meet again.
    fn change(&mut self, now: Instant, me: Id, f: impl FnOnce(&mut Player)) {
        let Some(p) = self.players.get_mut(&me) else { return };
        let before = p.ways(now, true);
        f(p);
        let new: Vec<Way> = p.ways(now, true).into_iter().filter(|w| !before.contains(w)).collect();
        if new.is_empty() { return; }
        p.news = Some(now);
        let met: Vec<(Id, bool)> = p.met.iter().filter(|m| since(now, m.when) < LATE).map(|m| (m.who, m.asked)).collect();
        for (who, asked) in met {
            let (Some(p), Some(q)) = (self.players.get(&me), self.players.get(&who)) else { continue };
            if new.iter().all(|w| w.kind == 0) && !p.same_house(q) || !self.may_meet(p, q) { continue; }
            let Some(from) = self.players.get_mut(&me).and_then(|p| p.asks.take(now, 1.0).then_some(p.from)) else { return };
            if !self.asked(now, from, who, true) { continue; }
            if asked { self.introduce(now, me, who) } else { self.introduce(now, who, me) }
        }
    }

    // ---- who may play with others ------------------------------------------------------------------------------------

    /// He has a name, if everybody needs one, and his files are good. Whoever may not is connected all the same (every game is, from its start on), but he meets nobody, and is in no list and gets none.
    fn may(&self, p: &Player) -> bool { (p.named || !p.speaks || !self.names.on()) && p.paper.open }
    #[cfg(test)]
    pub fn said_by(&self, id: Id) -> Vec<u8> { self.players[&id].room.as_ref().unwrap().what.clone() }
    #[cfg(test)]
    pub fn plays(&self, id: Id) -> bool { self.players.get(&id).is_some_and(|p| self.may(p)) }
    /// Both may, and neither was thrown out of the other one's room.
    fn may_meet(&self, a: &Player, b: &Player) -> bool { self.may(a) && self.may(b) && !self.thrown(a, b) && !self.thrown(b, a) }
    fn thrown(&self, host: &Player, p: &Player) -> bool { host.room.as_ref().and_then(|r| self.shut.get(&r.number?)).is_some_and(|s| s.out.iter().any(|t| t.is(p))) }

    /// The host says which number his room has, and whom he has thrown out. When he leaves, the next one says the same number: then the room is his, with all who may not come back.
    fn door(&mut self, now: Instant, me: Id, number: [u8; 16], out: &[Ipv4Addr]) {
        let theirs = |(i, p): (&Id, &Player)| *i != me && p.room.as_ref().is_some_and(|r| r.number == Some(number) && since(now, r.when) < STALE);
        if self.players.iter().any(theirs) { return; }
        let Some(p) = self.players.get(&me).filter(|p| p.lan.is_some() && p.room.is_some()) else { return };
        if self.shut.get(&number).is_some_and(|s| s.out.iter().any(|t| t.is(p))) { return; }
        if let Some(r) = self.players.get_mut(&me).and_then(|p| p.room.as_mut()) { r.number = Some(number); }
        if !self.shut.contains_key(&number) {
            if out.is_empty() { return; }
            if self.shut.len() >= MAX_SHUT { if let Some(k) = self.shut.iter().min_by_key(|(_, s)| s.when).map(|(k, _)| *k) { self.shut.remove(&k); } }
            self.shut.insert(number, Shut { out: vec![], done: vec![], when: now });
        }
        let Some(s) = self.shut.get_mut(&number) else { return };
        s.when = now;
        for ip in out {
            if s.done.contains(ip) { continue; }
            let Some(q) = self.at.get(ip).filter(|q| **q != me).and_then(|q| self.players.get(q)) else { continue };
            if s.done.len() >= 4 * MAX_THROWN { s.done.remove(0); }
            s.done.push(*ip);
            if s.out.iter().any(|t| t.is(q)) { continue; }
            if s.out.len() >= MAX_THROWN { s.out.remove(0); }
            s.out.push(Thrown { name: q.name.clone(), named: q.named, pcs: q.pcs.clone() });
        }
    }

    /// He asks for a name, or takes it. Who takes one hears of it when it is written down (`tick`).
    fn name(&mut self, now: Instant, me: Id, take: bool, field: [u8; 16]) {
        let Some(p) = self.players.get_mut(&me).filter(|p| p.lan.is_some()) else { return };
        if !p.words.take(now, 1.0) { return; }
        let text = String::from_utf8_lossy(field.split(|c| *c == 0).next().unwrap_or(&field)).into_owned();
        let (mut code, mut says) = (names::CANNOT, field);
        if p.named {
            code = if p.name.eq_ignore_ascii_case(&text) { names::YOURS } else { names::HAS_ONE };
            says = In(&Out::default().name(&p.name).0).array().unwrap_or(field);
        } else if self.names.on() && p.prints.is_empty() {
            self.grumbles.push(format!("{} wants a name, but his PC says nothing about itself: he cannot have one", p.name));
        } else if self.names.on() {
            code = self.names.may(&text);
            if code == names::FREE && self.banned.listed(&text) { code = names::NOT_FOR_PLAYERS; }
            if code == names::FREE && !self.names.left(now, p.from) { code = names::TOO_MANY; }
            if code == names::FREE && take { return self.names.ask_for(me, &text, &p.prints, p.from); }
        }
        self.out.push(Do::Tell(me, frame(NAME_SAYS, &Out::default().u8(code).u8(take as u8).raw(&says).0)));
    }

    /// Who waited for a name has one now, or hears why not.
    fn names(&mut self, now: Instant) {
        let wall = self.banned.wall(now);
        if self.names.look(now, wall, &mut self.random) {
            // whoever has a game that knows about names has to say anew who he is. His match goes on meanwhile
            self.out.extend(self.players.iter().filter(|(_, p)| p.speaks).map(|(id, _)| Do::Close(*id, if self.names.on() { "has to say who he is" } else { "goes on without names" })));
            return;
        }
        for o in self.names.orders() {
            let w: Vec<&str> = o.iter().map(String::as_str).collect();
            match self.order(now, &w) {
                Err(e) => log(&format!("names: {}: {e}", w.join(" ").escape_debug())),
                Ok((s, about)) => {
                    log(&format!("names: {s}"));
                    // whoever is here under such a name comes back and hears what he is called now
                    self.out.extend(self.players.iter().filter(|(_, p)| p.named && about.contains(&p.name)).map(|(id, _)| Do::Close(*id, "has to say who he is")));
                }
            }
        }
        for (id, code, name) in self.names.tick(now, wall) {
            let Some(p) = self.players.get_mut(&id) else { continue };
            if [names::YOURS, names::HAS_ONE].contains(&code) {
                (p.name, p.named) = (name.clone(), true);
                self.banned.came(now, &name, p.from, &p.pcs);
                if code == names::YOURS { log(&format!("{name} is a new name ({} names)", self.names.len())); }
            }
            self.out.push(Do::Tell(id, frame(NAME_SAYS, &Out::default().u8(code).u8(1).name(&name).0)));
            self.now_he_may(now, id);
        }
    }
    /// The list he asked for when he could not have it yet.
    fn now_he_may(&mut self, now: Instant, id: Id) {
        if self.players.get(&id).is_some_and(|p| p.waits && self.may(p)) { if let Some(p) = self.players.get_mut(&id) { p.waits = false; } self.rooms(now, id); }
    }

    /// By hand (deploy/names.sh): VERB NAME [MORE]. What was done, and whom it is about.
    fn order(&mut self, now: Instant, w: &[&str]) -> Result<(String, Vec<String>), String> {
        // the names that are to change must be there, and nobody gets away from a ban by it
        let find = |s: &Self, n: &str| if s.banned.listed(n) { Err(format!("{n} is banned")) } else { s.names.find(n).map(|i| (i, s.names.name(i).to_string())).ok_or(format!("nobody is called {n}")) };
        match w[..] {
            ["free", n] => { let (i, n) = find(self, n)?; self.names.free(i); self.honors.freed(&n); Ok((format!("{n} is free, and his PC a stranger"), vec![n])) }
            ["move", to, from] => {
                let ((i, to), (k, from)) = (find(self, to)?, find(self, from)?);
                if i == k { return Err("that is one and the same".into()); }
                self.names.hand_over(i, k);
                self.honors.moved(&to, &from);
                Ok((format!("the PC of {from} is {to} from now on, and {from} is free"), vec![to, from]))
            }
            ["board", n] => { let (i, n) = find(self, n)?; self.names.board(i); Ok((format!("the number of {n}'s board does not count any more"), vec![n])) }
            ["more", at, n] => {
                let n: u32 = n.parse().ok().filter(|n| (1..=1000).contains(n)).ok_or("how many? 1 to 1000")?;
                let from = match at.parse::<IpAddr>() { Ok(a) => a.to_canonical(), Err(_) => self.players.values().find(|p| p.name.eq_ignore_ascii_case(at)).map(|p| p.from).ok_or(format!("{at} is not here, so nobody knows his house"))? };
                self.names.more(now, from, n);
                Ok((format!("{n} more new names for the house of {at}"), vec![]))
            }
            _ => Err("not understood".into()),
        }
    }

    /// Who has an aura and a name in colors: what was ordered by hand, what the wearers say of their vehicles, and the news for all who have asked.
    fn honors(&mut self, now: Instant) {
        let (wall, on) = (self.banned.wall(now), self.names.on());
        let (names, banned) = (&self.names, &self.banned);
        let find = |n: &str| names.called(n).map(str::to_string);
        self.honors.look(wall, on, &find, &|n| banned.listed(n));
        if self.honors.len() > 0 { for p in self.players.values_mut().filter(|p| p.named) { if let Some(off) = p.honors { self.honors.off(now, &p.name, &off, &mut p.honors_at); } } }
        self.honors.store(now, wall);
        if let Some(f) = self.honors.news(now, on, &find) { self.out.extend(self.players.iter().filter(|(_, p)| p.honors.is_some()).map(|(id, _)| Do::Tell(*id, f.clone()))); }
    }

    /// What his game saw in the match that is over.
    fn report(&mut self, now: Instant, me: Id, text: &[u8]) {
        let wall = self.banned.wall(now);
        let Some(p) = self.players.get(&me).filter(|p| p.lan.is_some() && self.may(p)) else { return };
        let old = |i: usize| self.names.since(i) + 86400 <= wall;
        let by = Sender {
            name: p.name.clone(), solid: p.named && self.names.find(&p.name).is_some_and(old), pcs: p.pcs.clone(),
            homes: [p.public4(), p.public6(), Some(p.from)].into_iter().flatten().map(|a| front(a, 48)).collect(),
            changed: p.paper.say.as_ref().is_some_and(|s| self.files.changed(&p.game.1, s)),
        };
        // the name of a room: the first text in Twisted Metal's answer to a search
        let players = &self.players;
        let room = |n: &str| {
            let w = &players.values().find(|q| q.name.eq_ignore_ascii_case(n))?.room.as_ref()?.what;
            let s: String = w.get(176..240).filter(|_| w.len() == 300)?.iter().take_while(|c| **c != 0).map(|c| if (0x20..0x7F).contains(c) { *c as char } else { '?' }).take(32).collect();
            Some(s.trim().to_string()).filter(|s| !s.is_empty())
        };
        self.reports.take(now, wall, by, p.from, text, room);
    }

    // ---- his files ---------------------------------------------------------------------------------------------------

    /// What he says about his files. The proof shows that it is his answer, and to the last question.
    fn answer(&mut self, now: Instant, me: Id, say: &[u8; files::SAY], proof: &[u8; 32]) -> Result<(), u32> {
        let p = self.players.get_mut(&me).ok_or(E_NO_HELLO)?;
        if p.paper.first.is_none() || *proof != sha256(&[b"CALYPSO FILES 1", &p.paper.number, &me.to_be_bytes(), &p.token.to_be_bytes(), say]) { return Err(E_BAD_REQUEST); }
        (p.paper.say, p.paper.answered) = (Some(Say::read(say)), true);
        if self.look_at(now, me, true) { self.look_at_all(now); }
        Ok(())
    }
    fn look_at_all(&mut self, now: Instant) { let all: Vec<Id> = self.players.keys().copied().collect(); for id in all { self.look_at(now, id, false); } }

    /// May he play with others, by what is known of his files at this moment? He hears of it when it changes. `new`: he has just answered. True: everybody is to be looked at again (files.rs, `count`).
    fn look_at(&mut self, now: Instant, id: Id, new: bool) -> bool {
        let Some(p) = self.players.get(&id) else { return false };
        let (v, must) = (&p.game.1, self.files.must(&p.game.1));
        let patient = p.paper.first.is_none_or(|t| since(now, t) < PATIENCE);
        // since the last question; if he has never said a word, since the first
        let late = !p.paper.answered && p.paper.first.is_some_and(|t| since(now, if p.paper.say.is_some() { p.paper.asked } else { t }) >= NO_ANSWER);
        let is = match &p.paper.say {
            _ if must == 0 => Verdict::Open,
            Some(s) if !late => match self.files.judge(v, s) { (0, 0) => Verdict::Open, (0, _) if patient => Verdict::Open, (0, open) => Verdict::Shut(open, 2), (bad, _) => Verdict::Shut(bad, 1) },
            None if !late => Verdict::Wait,
            _ if patient => Verdict::Open,
            _ => Verdict::Shut(must, 2),
        };
        let other = p.paper.told != Some(is);
        // the first word only when there was an answer, or none for long: until then his game shows that he is being looked at
        let tell = other && is != Verdict::Wait && (p.paper.answered || late || p.paper.told.is_some());
        let shut = if let Verdict::Shut(k, _) = is { k } else { 0 };
        let grumble = if let (Verdict::Shut(k, why), false) = (is, p.paper.said) { Some(format!("{} is not let in: {}", p.name, Files::why(p.paper.say.as_ref(), k, why == 2))) } else { None };
        let (v, home) = (v.clone(), front(p.from, 48));
        let Some(p) = self.players.get_mut(&id) else { return false };
        p.paper.open = is == Verdict::Open;
        if tell {
            p.paper.told = Some(is);
            let o = match is { Verdict::Shut(k, why) => Out::default().u8(3).u16(k).u8(why), _ => Out::default().u8(2) };
            self.out.push(Do::Tell(id, frame(FILES_ASK, &o.0)));
        }
        if let Some(s) = grumble { p.paper.said = true; self.grumbles.push(s); }
        self.now_he_may(now, id);
        (new || tell) && must != 0 && self.files.count(now, &v, home, shut)
    }

    /// Whoever has an address and was not asked yet, or long ago, is asked what his files are. (Not together with his address: his game takes the next frame for that.)
    fn papers(&mut self, now: Instant) {
        self.files.look(now);
        for (id, p) in &mut self.players {
            if p.lan.is_none() || now < p.paper.next || !self.files.asks(&p.game.1) { continue; }
            let wait = ASK_AGAIN.0 + (self.random.u32() % ASK_AGAIN.1) as u64;
            (p.paper.number, p.paper.asked, p.paper.next, p.paper.answered) = (self.random.bytes(), now, now + Duration::from_secs(wait), false);
            p.paper.first.get_or_insert(now);
            self.out.push(Do::Tell(*id, frame(FILES_ASK, &Out::default().u8(1).raw(&p.paper.number).0)));
        }
        let all: Vec<Id> = self.players.keys().copied().collect();
        if all.into_iter().fold(false, |again, id| self.look_at(now, id, false) || again) { self.look_at_all(now); }
    }
    /// For the log.
    pub fn files_say(&self) -> Vec<String> { self.files.sums(&self.players.values().filter_map(|p| Some((&p.game.1[..], p.paper.say.as_ref()?))).collect::<Vec<_>>()) }

    // ---- rooms -------------------------------------------------------------------------------------------------------

    /// All rooms but his own, in one frame or several: last u8 (1: that was all of them) | each: its host's address [4] | what he says about it: length u16, bytes.
    /// The hosts never hear of it, and a list costs them nothing.
    fn rooms(&mut self, now: Instant, me: Id) {
        if self.players.get(&me).is_some_and(|p| !self.may(p)) { if let Some(p) = self.players.get_mut(&me) { p.waits = true; } return; }
        let Some(p) = self.players.get_mut(&me) else { return };
        self.pipe.fill(now);
        if p.lan.is_none() || self.pipe.left <= 0.0 || !p.looks.take(now, 1.0) { return; }
        let Some(p) = self.players.get(&me) else { return };
        let of = |(&i, q): (&Id, &'_ Player)| -> Option<(Instant, Ipv4Addr, Id, IpAddr)> { let r = q.room.as_ref()?; (i != me && q.game == p.game && since(now, r.when) < STALE && self.may(q) && !self.thrown(q, p)).then_some((r.since, q.lan?, i, front(q.from, 48))) };
        let mut l: Vec<_> = self.players.iter().filter_map(of).collect();
        l.sort_unstable();
        // first one room of every house, then the second of every house that has one, and so on: whoever has a few addresses cannot fill the list with his own
        let mut n: HashMap<IpAddr, usize> = HashMap::new();
        let mut l: Vec<_> = l.into_iter().map(|(t, ip, id, from)| { let k = n.entry(from).or_default(); *k += 1; (*k, t, ip, id) }).collect();
        l.sort_unstable();
        let mut pages = vec![Out::default().u8(0)];
        for (_, _, ip, id) in l.into_iter().take(MAX_LIST) {
            let Some(what) = self.players.get(&id).and_then(|q| q.room.as_ref()).map(|r| &r.what) else { continue };
            if pages.last().is_none_or(|o| o.0.len() + 6 + what.len() > PAGE) { pages.push(Out::default().u8(0)); }
            if let Some(o) = pages.last_mut() { *o = std::mem::take(o).ip(ip.into()).blob(what); }
        }
        if let Some(o) = pages.last_mut() { o.0[0] = 1; }
        self.pipe.left -= pages.iter().map(|o| o.0.len() as f64).sum::<f64>();
        self.out.extend(pages.iter().map(|o| Do::Tell(me, frame(LOBBIES, &o.0))));
        self.count.lists += 1;
    }

    // ---- datagrams ---------------------------------------------------------------------------------------------------

    /// "PSNR" | kind u8 | user u32 | token u32 | what came with the last answer u32
    pub fn datagram(&mut self, now: Instant, line: Line, p: &[u8]) {
        let mut b = In(p);
        let head = b.take(4) == Some(&MAGIC[..]);
        let (Some(kind), Some(id), Some(token)) = (b.u8(), b.u32(), b.u32()) else { self.count.odd += 1; return };
        if !head || !self.players.get(&id).is_some_and(|p| p.token == token) { self.count.odd += 1; return; }
        match kind {
            PROBE => self.probe(now, id, line, b.u32().unwrap_or(0)),
            _ => self.count.odd += 1,
        }
    }

    /// He shows us his game's UDP socket. The answer is how it looks from here: "PSNR" 0x81 | address [4 or 16] | port u16 | a word u32, for him and this address | his token u32: that it is really us who
    /// say that (the last two not if he says 0: an older game).
    /// Anybody can write any sender onto a datagram, and everybody he meets knocks at the address we tell them: 160 meetings at once, and somebody who has nothing to do with it had tens of thousands of
    /// datagrams. So an address counts when he is connected from there, or when he says the word: then he has got the answer that went there.
    fn probe(&mut self, now: Instant, me: Id, line: Line, says: u32) {
        let Some(p) = self.players.get_mut(&me) else { return };
        if !p.probes.take(now, 1.0) { return; }
        let s = Seen { ip: line.at.ip().to_canonical(), port: line.at.port(), when: now };
        let (word, token) = (self.words.hash_one((me, s.ip)) as u32 | 1, p.token);
        if s.ip == p.from || says == word { self.change(now, me, |p| if s.ip.is_ipv4() { p.seen4 = Some(s) } else { p.seen6 = Some(s) }); }
        let o = Out::default().raw(MAGIC).u8(PROBE_ACK).ip(s.ip).u16(s.port);
        self.out.push(Do::Send(line, if says == 0 { o } else { o.u32(word).u32(token) }.0));
    }

    /// Now and then.
    pub fn tick(&mut self, now: Instant) {
        self.kept.retain(|_, k| k.until > now);
        self.homes.retain(|_, h| { h.vain.fill(now); h.crowd.fill(now); h.vain.left < VAIN.0 || h.crowd.left < CROWD.0 });
        self.shut.retain(|_, s| since(now, s.when) < SHUT);
        self.names(now);
        self.honors(now);
        self.papers(now);
        let wall = self.banned.wall(now);
        self.reports.tick(now, wall, &self.names);
    }
}
