// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! What strangers put into the Showcase, before anybody else gets it: is a picture a picture and nothing else, is a paint file one (calypso_designs/cdz/src/lib.rs reads it in the game), are words only words.

/// The longest paint file, and the two pictures.
pub const MOST_PAINT: usize = 1 << 20;
pub const MOST_BIG: usize = 300 * 1024;
pub const MOST_SMALL: usize = 60 * 1024;
pub const BIG: (u32, u32) = (1280, 720);
pub const SMALL: (u32, u32) = (480, 270);

/// Where the picture data of a scan ends: at the next marker that is none of its own.
fn scan(d: &[u8], mut p: usize) -> Option<usize> {
    loop {
        p += d.get(p..)?.iter().position(|b| *b == 0xFF)?;
        match d.get(p + 1)? { 0 | 0xD0..=0xD7 => p += 2, _ => return Some(p) }
    }
}
/// A whole JPEG of this size, from its first byte to its last, with nothing in it but what a picture needs. `game`: as the game's own reader wants it (one scan, no head of a program that made it).
pub fn jpeg(d: &[u8], size: (u32, u32), game: bool) -> bool { walk(d, size, game).is_some() }
fn walk(d: &[u8], (w, h): (u32, u32), game: bool) -> Option<()> {
    if d.get(..2)? != [0xFF, 0xD8] { return None; }
    let (mut p, mut framed, mut scans) = (2, false, 0);
    loop {
        if *d.get(p)? != 0xFF { return None; }
        while *d.get(p)? == 0xFF { p += 1; }
        let m = d[p];
        p += 1;
        if m == 0xD9 { return (framed && scans > 0 && p == d.len()).then_some(()); }
        let n = u16::from_be_bytes([*d.get(p)?, *d.get(p + 1)?]) as usize;
        let b = d.get(p + 2..p + n)?;
        match m {
            0xC0 | 0xC1 | 0xC2 => {
                let ok = b.len() >= 6 && b[0] == 8 && [b[1], b[2], b[3], b[4]] == [(h >> 8) as u8, h as u8, (w >> 8) as u8, w as u8] && matches!(b[5], 1 | 3) && b.len() == 6 + 3 * b[5] as usize;
                if framed || !ok || game && m != 0xC0 { return None; }
                framed = true;
            }
            0xC4 | 0xDB | 0xDD => {}
            0xE0 | 0xE2 | 0xEE if !game => {}
            0xDA => {
                scans += 1;
                if !framed || scans > if game { 1 } else { 32 } { return None; }
                p = scan(d, p + n)?;
                continue;
            }
            _ => return None,
        }
        p += n;
    }
}

/// Is this the finished paint for this car? Every rule of the game's reader about head, planes and lengths.
pub fn cdz(d: &[u8], car: u16) -> bool { d.len() <= MOST_PAINT && planes(d, car).is_some() }
fn planes(d: &[u8], car: u16) -> Option<()> {
    let head = d.get(..24)?;
    let (sheets, n, look) = (head[6] as u32, head[7] as usize, &head[8..24]);
    let right = &head[..4] == b"CDZ1" && u16::from_le_bytes([head[4], head[5]]) == car && (900..=1027).contains(&car) && (1..=2).contains(&sheets) && (1..=8).contains(&n) && look[9] <= 2 && (look[9] != 0 || look[9..] == [0; 7]);
    if !right { return None; }
    let (mut at, mut last, mut film, mut wide) = (24 + 12 * n, 0, 0, false);
    for t in d.get(24..at)?.chunks_exact(12) {
        let (what, value, log2, len) = (t[0], t[1], t[2], u32::from_le_bytes([t[4], t[5], t[6], t[7]]) as usize);
        if what <= last || what > 8 || last == 0 && what != 1 || t[3] != 0 || t[8..] != [0; 4] || len > MOST_PAINT { return None; }
        last = what;
        if len == 0 { if log2 != 0 || what == 1 || what > 6 { return None; } continue; }
        if !(8..=11).contains(&log2) || value != 0 { return None; }
        let w = 1u32 << log2;
        if !jpeg(d.get(at..at + len)?, (w, w * sheets), true) { return None; }
        at += len;
        film += (what > 6) as u32;
        wide |= what > 1 && w > 1024;
    }
    (last > 0 && at == d.len() && if look[9] == 2 { film == 2 && !wide } else { film == 0 }).then_some(())
}

/// Nobody can see it, or it turns round what stands beside it.
fn unseen(c: char) -> bool {
    c.is_control() || matches!(c as u32, 0xAD | 0x34F | 0x61C | 0x115F | 0x1160 | 0x17B4 | 0x17B5 | 0x180B..=0x180F | 0x200B..=0x200F | 0x2028..=0x202E | 0x2060..=0x206F | 0x3164 | 0xE000..=0xF8FF | 0xFE00..=0xFE0E | 0xFEFF | 0xFFA0 | 0xFFF0..=0xFFFD | 0xE0000..)
}
/// A sign that sits on the letter before it.
fn on_top(c: char) -> bool { matches!(c as u32, 0x300..=0x36F | 0x483..=0x489 | 0x1AB0..=0x1AFF | 0x1DC0..=0x1DFF | 0x20D0..=0x20FF | 0xFE0F | 0xFE20..=0xFE2F) }
/// One line of at most so many letters: none of what nobody can see, at most two signs on one letter (or they cover the lines above), every gap a single space. None: nothing is left, or too much.
pub fn tidy(b: &[u8], most: usize) -> Option<String> {
    let s = std::str::from_utf8(b).ok()?;
    let (mut o, mut top) = (String::new(), 0);
    for c in s.chars() {
        if c.is_whitespace() { if !o.is_empty() && !o.ends_with(' ') { o.push(' '); } top = 9; continue; }
        if unseen(c) { continue; }
        if on_top(c) { top += 1; if top > 2 || o.is_empty() { continue; } } else { top = 0; }
        o.push(c);
    }
    let o = o.trim_end();
    (!o.is_empty() && o.chars().count() <= most).then(|| o.to_string())
}
