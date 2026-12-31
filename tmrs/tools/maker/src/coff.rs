// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! COFF object files and archives (.lib, .rlib), read in place.
use std::collections::HashMap;

pub fn u16at(d: &[u8], o: usize) -> u16 { u16::from_le_bytes(d[o..o + 2].try_into().unwrap()) }
pub fn u32at(d: &[u8], o: usize) -> u32 { u32::from_le_bytes(d[o..o + 4].try_into().unwrap()) }
pub fn u64at(d: &[u8], o: usize) -> u64 { u64::from_le_bytes(d[o..o + 8].try_into().unwrap()) }
pub fn cstr(d: &[u8], o: usize) -> &str { let e = d[o..].iter().position(|&b| b == 0).map_or(d.len(), |n| o + n); std::str::from_utf8(&d[o..e]).unwrap_or("?") }

pub const CODE: u32 = 0x20;
pub const UNINIT: u32 = 0x80;
pub const COMDAT: u32 = 0x1000;
pub const WRITE: u32 = 0x8000_0000;

pub struct Sec<'a> { pub name: &'a str, pub flags: u32, pub size: u32, pub raw: &'a [u8], relocs: &'a [u8], pub key: Option<u32>, pub with: Option<u32> }
#[derive(Clone, Copy)]
pub struct Sym<'a> { pub name: &'a str, pub value: u32, /** 1.. a section of this object, 0 elsewhere, below 0 no place */ pub sec: i32, pub class: u8, pub weak: u32 }
pub struct Obj<'a> { pub name: String, pub secs: Vec<Sec<'a>>, pub syms: Vec<Option<Sym<'a>>> }
#[derive(Clone, Copy)]
pub struct Reloc { pub at: u32, pub sym: u32, pub kind: u16 }

impl<'a> Sec<'a> {
    pub fn relocs(&self) -> impl Iterator<Item = Reloc> + 'a { self.relocs.chunks_exact(10).map(|r| Reloc { at: u32at(r, 0), sym: u32at(r, 4), kind: u16at(r, 8) }) }
}

/// `d` as an object file; None when it is something else (an import stub, a metadata file).
pub fn object<'a>(name: String, d: &'a [u8]) -> Option<Obj<'a>> {
    if d.len() < 20 { return None; }
    // the usual form, and the one for more than 65,279 sections (/bigobj)
    let big = u16at(d, 0) == 0 && u16at(d, 2) == 0xffff && d.len() > 56 && u16at(d, 4) >= 2;
    let (nsec, symp, nsym, sect, ent) = if big {
        if u16at(d, 6) != 0x8664 { return None; }
        (u32at(d, 44) as usize, u32at(d, 48) as usize, u32at(d, 52) as usize, 56, 20)
    } else {
        if u16at(d, 0) != 0x8664 { return None; }
        (u16at(d, 2) as usize, u32at(d, 8) as usize, u32at(d, 12) as usize, 20 + u16at(d, 16) as usize, 18)
    };
    let strs = symp + ent * nsym;
    let name8 = |o: usize| -> &'a str { let r = &d[o..o + 8]; std::str::from_utf8(&r[..r.iter().position(|&b| b == 0).unwrap_or(8)]).unwrap_or("?") };
    let mut secs = Vec::with_capacity(nsec);
    for i in 0..nsec {
        let h = sect + 40 * i;
        let n = name8(h); let n = if let Some(k) = n.strip_prefix('/') { cstr(d, strs + k.parse::<usize>().ok()?) } else { n };
        let (size, rawp, mut relp, mut nrel, flags) = (u32at(d, h + 16), u32at(d, h + 20) as usize, u32at(d, h + 24) as usize, u16at(d, h + 32) as usize, u32at(d, h + 36));
        if flags & 0x0100_0000 != 0 && nrel == 0xffff { nrel = u32at(d, relp) as usize - 1; relp += 10; }
        let raw = if flags & UNINIT != 0 || rawp == 0 { &d[0..0] } else { &d[rawp..rawp + size as usize] };
        secs.push(Sec { name: n, flags, size, raw, relocs: &d[relp..relp + 10 * nrel], key: None, with: None });
    }
    let mut syms = Vec::with_capacity(nsym); let mut i = 0;
    let mut led = vec![false; nsec + 1];
    while i < nsym {
        let o = symp + ent * i;
        let n = if u32at(d, o) == 0 { cstr(d, strs + u32at(d, o + 4) as usize) } else { name8(o) };
        let (value, sec, class, naux) = if big { (u32at(d, o + 8), u32at(d, o + 12) as i32, d[o + 18], d[o + 19] as usize) }
            else { let s = u16at(d, o + 12); (u32at(d, o + 8), if s < 0xff00 { s as i32 } else { s as i16 as i32 }, d[o + 16], d[o + 17] as usize) };
        let mut s = Sym { name: n, value, sec, class, weak: 0 };
        if naux > 0 {
            let a = o + ent;
            if class == 105 { s.weak = u32at(d, a); }
            // the section's own symbol: how copies of it are treated (5 = lives and dies with another section)
            if class == 3 && sec > 0 && value == 0 && secs[sec as usize - 1].flags & COMDAT != 0 && d[a + 14] == 5 {
                secs[sec as usize - 1].with = Some(u16at(d, a + 12) as u32 | if big { (u16at(d, a + 16) as u32) << 16 } else { 0 });
            }
        }
        if class == 2 && sec > 0 && secs[sec as usize - 1].flags & COMDAT != 0 && !led[sec as usize] { led[sec as usize] = true; secs[sec as usize - 1].key = Some(i as u32); }
        syms.push(Some(s)); for _ in 0..naux { syms.push(None); }
        i += 1 + naux;
    }
    Some(Obj { name, secs, syms })
}

/// The members of an archive: name and bytes.
pub fn archive<'a>(d: &'a [u8]) -> Option<Vec<(String, &'a [u8])>> {
    if !d.starts_with(b"!<arch>\n") { return None; }
    let (mut q, mut long, mut out) = (8, &d[0..0], Vec::new());
    while q + 60 <= d.len() {
        let n = std::str::from_utf8(&d[q..q + 16]).ok()?.trim_end(); let size: usize = std::str::from_utf8(&d[q + 48..q + 58]).ok()?.trim().parse().ok()?;
        let b = &d[q + 60..q + 60 + size]; q += 60 + size + (size & 1);
        if n == "//" { long = b; continue; }
        if n == "/" { continue; }
        let n = if let Some(k) = n.strip_prefix('/') { let k: usize = k.parse().ok()?; let e = long[k..].iter().position(|&c| c == 0 || c == b'\n').map_or(long.len(), |x| k + x); String::from_utf8_lossy(&long[k..e]).into_owned() } else { n.to_string() };
        out.push((n.trim_end_matches('/').replace('\\', "/").rsplit('/').next().unwrap().to_string(), b));
    }
    Some(out)
}

/// Every object in a list of files; archives are opened, `keep` chooses their members by name.
pub fn objects<'a>(files: &'a [(String, Vec<u8>)], keep: &dyn Fn(&str) -> bool) -> Vec<Obj<'a>> {
    let mut v = Vec::new();
    for (n, d) in files {
        match archive(d) {
            Some(m) => for (mn, b) in m { if keep(&mn) { if let Some(o) = object(mn, b) { v.push(o); } } },
            None => match object(n.clone(), d) { Some(o) => v.push(o), None => crate::end(7, &format!("{n} is no object file")) },
        }
    }
    v
}

/// Where a name is defined: the object and the symbol's number. The first copy counts, as with every linker.
pub fn names<'o>(objs: &'o [Obj<'o>]) -> HashMap<&'o str, (u32, u32)> {
    let mut m = HashMap::new();
    for (k, o) in objs.iter().enumerate() {
        for (i, s) in o.syms.iter().enumerate() {
            let Some(s) = s else { continue };
            if s.class == 2 && (s.sec > 0 || s.sec == 0 && s.value != 0 || s.sec == -1) { m.entry(s.name).or_insert((k as u32, i as u32)); }
        }
    }
    m
}
