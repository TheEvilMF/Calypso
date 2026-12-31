// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! The game's code as a data file, `<id>.dat` ("CALYPSO1"). The engine's side is twistedmetal/src/tm_gamefile.cpp: both must know the same layout.
//!
//! head (192 bytes), all numbers 32 bits little-endian:
//!    0 "CALYPSO1"    8 checksum over everything behind it (sha256 of the sha256 of each 4 MB)    40 id, 24 characters
//!   64 bytes of memory    68, 72 names it offers: how many, bytes    76, 80 names it needs: how many, bytes    84 addresses inside itself
//!   88, 92 places for the engine's addresses: 4 bytes relative, 8 bytes    96 functions' names    100, 104 SPU programs' names: how many, bytes
//!  108, 112 unwind table: place, bytes    116 four parts (code, constants, unwind data, data), each: place, bytes in memory, bytes in the file
//!  164 how far the parts lie behind their place in memory: the byte for place p is at p + this in the file. So the file is read in one piece to where it runs.
//! then: offered (place, name\0) | needed (relative places, 8-byte places, name\0) | programs (name\0) | fill to 4 | addresses inside itself | relative places |
//! 8-byte places | functions' names (place, number) | fill to 4096 | the parts, each from a place that is a multiple of 4096.
//! A relative place already holds everything but the engine's address: the loader adds (address - base) to it.
use crate::coff::{cstr, u32at};
use crate::win::sha256_wide;

pub const HEAD: usize = 192;
pub const MAGIC: &[u8; 8] = b"CALYPSO1";

#[derive(Default)]
pub struct GameFile {
    pub id: String, pub image: u32, pub exports: Vec<(u32, String)>, /** relative places, 8-byte places */ pub imports: Vec<(String, Vec<u32>, Vec<u32>)>,
    pub progs: Vec<String>, pub fix: Vec<u32>, pub names: Vec<(u32, u32)>, pub pdata: (u32, u32), /** place, bytes in memory, bytes */ pub parts: Vec<(u32, u32, Vec<u8>)>,
}

/// What a function's number says: a PPU function (`form`: 0 func_, 1 rf_, 2 sv_, 3 func_.._lifted, 4 a piece of one) or one of an SPU program.
pub fn name_of(n: u32, progs: &[String]) -> String {
    if n == u32::MAX { return "?".into(); }
    if n >> 31 != 0 { return format!("{}:{:05X}", progs.get((n >> 20 & 0x7ff) as usize).map_or("?", |s| s), n & 0xfffff); }
    let a = n & 0x0fff_ffff; match n >> 28 { 1 => format!("rf_{a:08X}"), 2 => format!("sv_{a:08X}"), 3 => format!("func_{a:08X}_lifted"), _ => format!("func_{a:08X}") }
}

impl GameFile {
    pub fn bytes(&self) -> Vec<u8> {
        let mut o = vec![0u8; HEAD]; o[..8].copy_from_slice(MAGIC);
        let id = self.id.as_bytes(); assert!(id.len() < 24); o[40..40 + id.len()].copy_from_slice(id);
        fn put(o: &mut [u8], at: usize, v: usize) { o[at..at + 4].copy_from_slice(&(v as u32).to_le_bytes()); }
        let word = |o: &mut Vec<u8>, v: u32| o.extend_from_slice(&v.to_le_bytes());
        let a = o.len(); for (r, n) in &self.exports { word(&mut o, *r); o.extend_from_slice(n.as_bytes()); o.push(0); }
        let b = o.len(); for (n, x, y) in &self.imports { word(&mut o, x.len() as u32); word(&mut o, y.len() as u32); o.extend_from_slice(n.as_bytes()); o.push(0); }
        let c = o.len(); for n in &self.progs { o.extend_from_slice(n.as_bytes()); o.push(0); }
        let d = o.len(); while o.len() % 4 != 0 { o.push(0); }
        for f in &self.fix { word(&mut o, *f); }
        for i in &self.imports { for r in &i.1 { word(&mut o, *r); } }
        for i in &self.imports { for r in &i.2 { word(&mut o, *r); } }
        for (r, n) in &self.names { word(&mut o, *r); word(&mut o, *n); }
        let (n32, n64) = self.imports.iter().fold((0, 0), |s, i| (s.0 + i.1.len(), s.1 + i.2.len()));
        for (at, v) in [(64, self.image as usize), (68, self.exports.len()), (72, b - a), (76, self.imports.len()), (80, c - b), (84, self.fix.len()), (88, n32), (92, n64), (96, self.names.len()),
            (100, self.progs.len()), (104, d - c), (108, self.pdata.0 as usize), (112, self.pdata.1 as usize)] { put(&mut o, at, v); }
        for (i, p) in self.parts.iter().enumerate() { put(&mut o, 116 + 12 * i, p.0 as usize); put(&mut o, 120 + 12 * i, p.1 as usize); put(&mut o, 124 + 12 * i, p.2.len()); }
        while o.len() % 4096 != 0 { o.push(0); }
        let skip = o.len() - self.parts[0].0 as usize; put(&mut o, 164, skip);
        for p in &self.parts { if !p.2.is_empty() { o.resize(p.0 as usize + skip, 0); o.extend_from_slice(&p.2); } }
        let h = sha256_wide(&o[40..]); o[8..40].copy_from_slice(&h); o
    }

    /// Reads and tests a file: checksum, sizes, every place inside its part. The text says what is wrong.
    pub fn read(d: &[u8]) -> Result<GameFile, String> {
        if d.len() < HEAD || &d[..8] != MAGIC { return Err("is no game file".into()); }
        if sha256_wide(&d[40..]) != d[8..40] { return Err("is damaged (checksum)".into()); }
        let w = |at: usize| u32at(d, at) as usize; let bad = || "does not fit together".to_string();
        let mut g = GameFile { id: cstr(&d[..64], 40).to_string(), image: w(64) as u32, pdata: (w(108) as u32, w(112) as u32), ..Default::default() };
        let mut q = HEAD;
        for _ in 0..w(68) { let n = cstr(d, q + 4).to_string(); let l = n.len(); g.exports.push((u32at(d, q), n)); q += 5 + l; }
        let mut counts = Vec::new();
        for _ in 0..w(76) { let n = cstr(d, q + 8).to_string(); let l = n.len(); counts.push((w(q), w(q + 4))); g.imports.push((n, vec![], vec![])); q += 9 + l; }
        for _ in 0..w(100) { let n = cstr(d, q).to_string(); q += n.len() + 1; g.progs.push(n); }
        if q != HEAD + w(72) + w(80) + w(104) { return Err(bad()); }
        q = (q + 3) & !3;
        let mut list = |n: usize| -> Result<Vec<u32>, String> { let v = d.get(q..q + 4 * n).ok_or_else(bad)?; q += 4 * n; Ok(v.chunks_exact(4).map(|b| u32at(b, 0)).collect()) };
        g.fix = list(w(84))?; for (i, c) in counts.iter().enumerate() { g.imports[i].1 = list(c.0)?; } for (i, c) in counts.iter().enumerate() { g.imports[i].2 = list(c.1)?; }
        let n = list(2 * w(96))?; g.names = n.chunks_exact(2).map(|x| (x[0], x[1])).collect();
        let skip = w(164); let mut last = 4096; if skip % 4096 != 0 || q > skip + 4096 { return Err(bad()); }
        for i in 0..4 { let (r, v, n) = (w(116 + 12 * i), w(120 + 12 * i), w(124 + 12 * i)); let b = d.get(r + skip..r + skip + n).ok_or_else(bad)?; if n > 0 { q = r + skip + n; }
            if n > v || r < last || r + v > g.image as usize || r % 4096 != 0 { return Err(bad()); } last = r + v; g.parts.push((r as u32, v as u32, b.to_vec())); }
        if q != d.len() { return Err(bad()); }
        let inside = |r: u32, n: u32| g.parts.iter().any(|p| r >= p.0 && (r + n) as usize <= p.0 as usize + p.2.len());
        let code = &g.parts[0];
        if g.fix.iter().any(|&r| !inside(r, 8)) || g.imports.iter().any(|i| i.1.iter().any(|&r| !inside(r, 4)) || i.2.iter().any(|&r| !inside(r, 8))) || g.exports.iter().any(|e| e.0 >= g.image) { return Err(bad()); }
        if g.names.windows(2).any(|x| x[0].0 > x[1].0) || g.names.iter().any(|x| x.0 >= code.0 + code.1) { return Err(bad()); }
        let p = &g.parts[2]; if g.pdata.0 != p.0 || g.pdata.1 as usize != p.2.len() || g.pdata.1 % 12 != 0 { return Err(bad()); }
        let mut last = 0; for e in p.2.chunks_exact(12) { let (b, x, u) = (u32at(e, 0), u32at(e, 4), u32at(e, 8)); if b < last || x <= b || x > code.0 + code.1 || !inside(u, 4) { return Err(bad()); } last = b; }
        Ok(g)
    }

    /// The part's bytes at a place in memory.
    pub fn at(&self, r: u32, n: usize) -> Option<&[u8]> { let p = self.parts.iter().find(|p| r >= p.0 && r < p.0 + p.1)?; p.2.get((r - p.0) as usize..(r - p.0) as usize + n) }
}
