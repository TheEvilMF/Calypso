// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! What goes over the line. TCP: `type u8 | length u16 | request u32 | body`, big-endian; what the server says unasked (types 0xA0-0xAF) has no request number. UDP: `"PSNR" | kind u8 | ...`.

use std::net::{IpAddr, Ipv4Addr, Ipv6Addr};

pub const HELLO: u8 = 0x01;
pub const HEARTBEAT: u8 = 0x02;
pub const JOIN_LAN: u8 = 0x40;
pub const LAN_SELF: u8 = 0x42;
pub const LAN_MEET: u8 = 0x43;
pub const LOBBY_SET: u8 = 0x44;
pub const LOBBY_LIST: u8 = 0x45;
/// take u8 (0: could I have it, 1: it shall be mine) | name [16]
pub const NAME_ASK: u8 = 0x46;
/// The number of his room [16] | how many u8 | the addresses [4] of those he has thrown out of it. Behind every LOBBY_SET.
pub const LOBBY_DOOR: u8 = 0x47;
/// 1 u8 | state u8 x 8 | sum [32] x 5 | proof [32]: SHA-256 of "CALYPSO FILES 1", the number he was asked with, his user and token, states and sums
pub const FILES_SAY: u8 = 0x48;
/// What his game saw of the others in the match that has just ended (reports.rs): text, at most `MAX_REPORT` bytes. No answer. Only when HELLO_ACK said that it is wanted.
pub const MATCH_REPORT: u8 = 0x49;
/// 1 u8: he wants to see the Showcase. If he may, his connection belongs to showcase.rs from here on, which has its own frames (0x50.., 0xB0..). Not from a game that has an address already.
pub const SHOW_OPEN: u8 = 0x4A;
/// 1 u8 | off [16]: who has an aura or a name in colors (honors.rs)? And a bit for each vehicle on which he wears no aura. Answered with HONORS, now and whenever it changes
pub const HONOR_ASK: u8 = 0x4B;
pub const HELLO_ACK: u8 = 0x81;
pub const REFUSED: u8 = 0x8F;
pub const LAN_JOINED: u8 = 0x97;
pub const SHOW_WELCOME: u8 = 0x98;
pub const LAN_PEER: u8 = 0xA9;
pub const LAN_NOBODY: u8 = 0xAA;
pub const LOBBIES: u8 = 0xAB;
/// Both unasked, like the four before, and never before LAN_JOINED (a game that waits for that takes the next frame for it).
/// code u8 (names.rs) | take u8 | name [16]
pub const NAME_SAYS: u8 = 0xAC;
/// 1 | number [16]: say what your files are.   2: they are good.   3 | kinds u16 | why u8: they are not (1 changed, 2 could not be checked)
pub const FILES_ASK: u8 = 0xAD;
/// 1 u8 | number u32 | how many u8 (to 80) | size of one u8 (44) | each: name [16] | aura u8 | effect u8 | speed u8 | colors [9] | off [16]. Only to who has sent HONOR_ASK
pub const HONORS: u8 = 0xAE;

pub const MAGIC: &[u8; 4] = b"PSNR";
pub const PROBE: u8 = 0x01;
pub const PROBE_ACK: u8 = 0x81;

pub const E_BAD_REQUEST: u32 = 1;
pub const E_LIMIT: u32 = 6;
pub const E_NO_HELLO: u32 = 7;
pub const E_NAME_TAKEN: u32 = 8;
/// Another version of the game than the server's; behind the code comes the wanted one (length u16, text).
pub const E_VERSION: u32 = 10;
/// He is kept out (banned.rs); behind the code comes for how many seconds yet (u32, 0: for good) and why (length u16, text). To the games before 1.1.5 it is a refusal like any other: they say that the server
/// cannot be reached.
pub const E_BANNED: u32 = 11;
/// His name is playing on another PC; behind the code it stands (16 bytes).
pub const E_ELSEWHERE: u32 = 12;

/// No frame of ours has a longer body: who sends one does not speak our language.
pub const MAX_BODY: usize = 1024;
/// But this one, without its request number.
pub const MAX_REPORT: usize = 8192;

#[derive(Default, Clone, Debug, PartialEq)]
pub struct Out(pub Vec<u8>);
impl Out {
    pub fn u8(mut self, v: u8) -> Self { self.0.push(v); self }
    pub fn u16(mut self, v: u16) -> Self { self.0.extend(v.to_be_bytes()); self }
    pub fn u32(mut self, v: u32) -> Self { self.0.extend(v.to_be_bytes()); self }
    pub fn raw(mut self, v: &[u8]) -> Self { self.0.extend(v); self }
    pub fn blob(self, v: &[u8]) -> Self { let v = &v[..v.len().min(65535)]; self.u16(v.len() as u16).raw(v) }
    /// A text in a field of 16 bytes.
    pub fn name(self, s: &str) -> Self { let mut f = [0; 16]; for (f, c) in f.iter_mut().zip(s.bytes()) { *f = c; } self.raw(&f) }
    pub fn ip(self, a: IpAddr) -> Self { match a { IpAddr::V4(a) => self.raw(&a.octets()), IpAddr::V6(a) => self.raw(&a.octets()) } }
}

/// Fields taken off the front; None where the bytes end too soon.
pub struct In<'a>(pub &'a [u8]);
impl<'a> In<'a> {
    pub fn take(&mut self, n: usize) -> Option<&'a [u8]> {
        let (a, b) = self.0.split_at_checked(n)?;
        self.0 = b;
        Some(a)
    }
    pub fn array<const N: usize>(&mut self) -> Option<[u8; N]> { self.take(N)?.try_into().ok() }
    pub fn u8(&mut self) -> Option<u8> { Some(self.array::<1>()?[0]) }
    pub fn u16(&mut self) -> Option<u16> { self.array().map(u16::from_be_bytes) }
    pub fn u32(&mut self) -> Option<u32> { self.array().map(u32::from_be_bytes) }
    pub fn ip4(&mut self) -> Option<Ipv4Addr> { self.array::<4>().map(Ipv4Addr::from) }
    pub fn ip6(&mut self) -> Option<Ipv6Addr> { self.array::<16>().map(Ipv6Addr::from) }
    pub fn blob(&mut self) -> Option<&'a [u8]> { let n = self.u16()?; self.take(n as usize) }
    /// A text field of n bytes, up to the first zero.
    pub fn text(&mut self, n: usize) -> Option<&'a [u8]> { let b = self.take(n)?; Some(b.split(|&c| c == 0).next().unwrap_or(b)) }
}

pub fn frame(kind: u8, body: &[u8]) -> Vec<u8> { Out::default().u8(kind).blob(body).0 }
pub fn reply(kind: u8, req: u32, body: &Out) -> Vec<u8> { frame(kind, &Out::default().u32(req).raw(&body.0).0) }

/// Why somebody is refused, and what he is told besides the number.
#[derive(Debug, PartialEq)]
pub struct No(pub u32, pub Out);
impl From<u32> for No { fn from(code: u32) -> Self { No(code, Out::default()) } }
pub fn refusal(req: u32, no: &No) -> Vec<u8> { reply(REFUSED, req, &Out::default().u32(no.0).raw(&no.1 .0)) }

/// The first whole frame of what has come in so far: type, body, its length in all. None: some of it is still on the way. Err: longer than any of ours.
pub fn cut(b: &[u8]) -> Result<Option<(u8, &[u8], usize)>, ()> {
    let mut i = In(b);
    let (Some(kind), Some(n)) = (i.u8(), i.u16()) else { return Ok(None) };
    if n as usize > if kind == MATCH_REPORT { 4 + MAX_REPORT } else { MAX_BODY } { return Err(()); }
    Ok(i.take(n as usize).map(|body| (kind, body, 3 + n as usize)))
}
