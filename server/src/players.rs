//! Who is here, which address everybody has, who meets whom and what the one may know of the other. No sockets and no clock in here: what came in goes in together with the time, what is to be done
//! about it comes out (`out`), so that the tests can play an hour in a moment.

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
    Send(Line, Vec<u8>),
}

/// An address others may reach a player at. Kinds: 0 in his own network, 1 a door his router opened, 2 IPv6, 3 his UDP socket as we see it.
#[derive(Clone, Copy, PartialEq, Debug)]
struct Way { kind: u8, ip: IpAddr, port: u16 }

#[derive(Clone, Copy)]
struct Seen { ip: IpAddr, port: u16, when: Instant }

struct Met { who: Id, when: Instant, asked: bool }

/// The room a player is the host of: what he says about it, since when there is one, when he last said it.
struct Room { what: Vec<u8>, since: Instant, when: Instant }

struct Kept { id: Id, token: u32, from: IpAddr, until: Instant }

/// What a house has left of `VAIN` and `CROWD`.
struct House { vain: Bucket, crowd: Bucket }

pub struct Player {
    pub name: String,
    game: Game,
    token: u32,
    from: IpAddr,                                   // of his control connection
    pub lan: Option<Ipv4Addr>,                      // his address in the players' network
    seen4: Option<Seen>, seen6: Option<Seen>,       // his game's UDP socket from outside, by his probes; only addresses that are his (`probe`)
    says: Vec<Way>,                                 // how he can be reached by his own account
    news: Option<Instant>,                          // when there was last a way to him that had not been there before
    met: Vec<Met>,
    vain: Vec<Ipv4Addr>,                            // the last ones he asked for and was told that nobody has them
    asks: Bucket, asked: Bucket, probes: Bucket, looks: Bucket,
    room: Option<Room>,
}

#[derive(Default)]
pub struct Count { pub most: usize, pub joined: u64, pub meetings: u64, pub lists: u64, pub refused: u64, pub odd: u64 }

pub struct Players {
    pub out: Vec<Do>,
    pub count: Count,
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
fn name_ok(b: &[u8]) -> bool { (3..=16).contains(&b.len()) && b[0].is_ascii_alphabetic() && printable(b) }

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
            out: vec![], count: Count::default(), random: Random::open()?, players: HashMap::new(), at: HashMap::new(), kept: HashMap::new(), homes: HashMap::new(),
            pipe: Bucket::new(now, PIPE.0, PIPE.1), words: RandomState::new(),
        })
    }
    pub fn len(&self) -> usize { self.players.len() }
    pub fn get(&self, id: Id) -> Option<&Player> { self.players.get(&id) }
    /// What is kept of people who are not here any more.
    #[cfg(test)]
    pub fn remembered(&self) -> usize { self.kept.len() + self.homes.len() }

    /// title [12] | name [16] | port u16 (not used any more) | version: length u16, text   ->   user u32 | public IPv4 address [4] | token u32 | 0 u8
    pub fn hello(&mut self, now: Instant, from: IpAddr, b: &mut In, version: Option<&str>) -> Result<(Id, Out), No> {
        let (t, name, _) = (some(b.text(12))?, some(b.text(16))?, some(b.u16())?);
        if !name_ok(name) || t.is_empty() || !printable(t) { return Err(E_BAD_REQUEST.into()); }
        let has = b.blob().unwrap_or_default();
        if let Some(v) = version.filter(|v| v.as_bytes() != has) { return Err(No(E_VERSION, Out::default().blob(v.as_bytes()))); }
        let mut game: Game = ([0; 12], has.to_vec());
        game.0[..t.len()].copy_from_slice(t);
        let name = String::from_utf8_lossy(name).into_owned();
        // the same name in the same house may be him again, or his brother with a copy of his settings: both can be here (`join` finds out)
        if self.players.values().any(|p| p.game == game && p.name.eq_ignore_ascii_case(&name) && house(p.from) != house(from)) { return Err(E_NAME_TAKEN.into()); }
        let full = |((a, bits), n): ((IpAddr, u32), f64)| self.players.values().filter(|p| front(p.from, bits) == a).count() as f64 * n >= PER_HOUSE as f64;
        if self.players.len() >= MAX_PLAYERS || houses(from).any(full) { return Err(E_LIMIT.into()); }
        let (mut id, token) = (0, self.random.u32());
        while id == 0 || self.players.contains_key(&id) { id = self.random.u32(); }
        let b = |most, rate| Bucket::new(now, most, rate);
        self.players.insert(id, Player {
            name, game, token, from, lan: None, seen4: None, seen6: None, says: vec![], news: None, met: vec![], vain: vec![],
            asks: b(160.0, 20.0), asked: b(ASKED.0, ASKED.1), probes: b(16.0, 5.0), looks: b(4.0, 1.0), room: None,
        });
        self.count.most = self.count.most.max(self.players.len());
        let four = match from { IpAddr::V4(a) => a, _ => Ipv4Addr::UNSPECIFIED };
        Ok((id, Out::default().u32(id).ip(four.into()).u32(token).u8(0)))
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
                    let since = p.room.as_ref().map_or(now, |r| r.since);
                    p.room = (!what.is_empty()).then(|| Room { what: what.to_vec(), since, when: now });
                }
                Ok(None)
            }
            LOBBY_LIST => { self.rooms(now, me); Ok(None) }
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
            Some((id, o)) => ticket == Some((id, o.token)) || home == house(o.from) && o.game == p.game && o.name.eq_ignore_ascii_case(&p.name),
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

    fn remove(&mut self, id: Id) -> Option<Player> {
        let p = self.players.remove(&id)?;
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

    /// address [4] of the other | secret [16] | who asked u8 (1: you) | how many ways u8 | each: kind u8, address [4 or 16], port u16
    fn introduce(&mut self, now: Instant, a: Id, b: Id) {
        let (Some(p), Some(q)) = (self.players.get(&a), self.players.get(&b)) else { return };
        let (Some(ip), Some(iq)) = (p.lan, q.lan) else { return };
        let (home, secret) = (p.same_house(q), self.random.bytes::<16>());
        let about = |o: &Player, ip: Ipv4Addr, asked: u8| {
            let l = o.ways(now, home);
            let head = Out::default().ip(ip.into()).raw(&secret).u8(asked).u8(l.len() as u8);
            frame(LAN_PEER, &l.iter().fold(head, |o, w| o.u8(w.kind).ip(w.ip).u16(w.port)).0)
        };
        let (to_a, to_b) = (about(q, iq, 1), about(p, ip, 0));
        self.out.extend([Do::Tell(a, to_a), Do::Tell(b, to_b)]);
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
            if new.iter().all(|w| w.kind == 0) && !p.same_house(q) { continue; }
            let Some(from) = self.players.get_mut(&me).and_then(|p| p.asks.take(now, 1.0).then_some(p.from)) else { return };
            if !self.asked(now, from, who, true) { continue; }
            if asked { self.introduce(now, me, who) } else { self.introduce(now, who, me) }
        }
    }

    // ---- rooms -------------------------------------------------------------------------------------------------------

    /// All rooms but his own, in one frame or several: last u8 (1: that was all of them) | each: its host's address [4] | what he says about it: length u16, bytes.
    /// The hosts never hear of it, and a list costs them nothing.
    fn rooms(&mut self, now: Instant, me: Id) {
        let Some(p) = self.players.get_mut(&me) else { return };
        self.pipe.fill(now);
        if p.lan.is_none() || self.pipe.left <= 0.0 || !p.looks.take(now, 1.0) { return; }
        let Some(p) = self.players.get(&me) else { return };
        let of = |(&i, q): (&Id, &'_ Player)| -> Option<(Instant, Ipv4Addr, Id, IpAddr)> { let r = q.room.as_ref()?; (i != me && q.game == p.game && since(now, r.when) < STALE).then_some((r.since, q.lan?, i, front(q.from, 48))) };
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
    }
}
