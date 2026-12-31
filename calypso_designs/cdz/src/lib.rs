// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! The file a paint job travels in between players, and how it is read. Safe code only: the files come from strangers.
//!
//! CDZ1, little-endian:
//!   0  "CDZ1"
//!   4  u16 the vehicle's type number (900..=1027)
//!   6  u8  sheets: 1 = one for both sides of the car, 2 = one per side (slice 0 above slice 1 in every picture)
//!   7  u8  number of planes n (1..=8)
//!   8  u8 [16] the look: 0 mirror strength (128 = 1), 1 the game's own dirt (255 = all), 2 flakes (x 4 = cells per sheet), 3 normal map (128 = 1),
//!        4-6 second colour of pearl, 7 is there one (255), 8 glow (255 = 1),
//!        9 pearl and colour shift paint with colours of the player's own: 0 none (then 10-15 are zero), 1 the same two colours everywhere, 2 in planes 7 and 8;
//!        10-12 its second, 13-15 its third colour
//!   24 n x 12 bytes, in the order of `what`, the colour first:
//!        u8  what: 1 colour, 2 roughness, 3 metal, 4 clear coat, 5 effect (the engine's finish channels), 6 gloss mask for the game's own shaders,
//!            7, 8 the second and third colour of pearl and colour shift paint: only when byte 9 of the look is 2, then both, always with a picture (colour, as plane 1),
//!            and then nothing of 2-8 is wider than 1024: these sheets are three times as many on the card
//!        u8  value: a plane without a picture has this value everywhere
//!        u8  log2 of the width (8..=11), 0 without a picture. The height is width x sheets.
//!        u8  0
//!        u32 length of the picture in bytes, 0 = none (not allowed for the colour)
//!        u32 0
//!   then the pictures (baseline JPEG), in this order, without gaps, to the end of the file.
//! Roughness: 255 = leave this texel to the game, else at most 229 = roughness x 0.9: the gap keeps the two apart whatever JPEG does.
//! A plane that is not there has the value of plain gloss paint; without a gloss mask it is worked out from the finish.
#![forbid(unsafe_code)]
pub mod bc7;
pub mod coat;
pub mod jpeg;
pub mod sha256;

pub const MAX_FILE: usize = 1 << 20;
pub const GLOSS: [u8; 5] = [96, 0, 255, 128, 0];         // roughness .42 (as on the wire), no metal, clear coat, no effect

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Bad { Size, Head, Plane, Vehicle, Picture(jpeg::Bad) }

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct Plane<'a> { pub w: usize, pub data: &'a [u8] }
#[derive(Debug, Clone)]
pub struct Design<'a> { pub vehicle: u16, pub sheets: usize, pub look: [u8; 16], pub colour: Plane<'a>, pub finish: [Option<Plane<'a>>; 5], pub value: [u8; 5], pub mask: bool, pub film: Option<[Plane<'a>; 2]> }

/// Everything about the file except the pictures themselves. Cheap: done when the file has arrived, before it is kept.
pub fn open(d: &[u8]) -> Result<Design<'_>, Bad> {
    if d.len() > MAX_FILE { return Err(Bad::Size); }
    let head: &[u8; 24] = d.get(..24).and_then(|h| h.try_into().ok()).ok_or(Bad::Size)?;
    if &head[..4] != b"CDZ1" { return Err(Bad::Head); }
    let vehicle = u16::from_le_bytes([head[4], head[5]]);
    let (sheets, n) = (head[6] as usize, head[7] as usize);
    if !(900..=1027).contains(&vehicle) { return Err(Bad::Vehicle); }
    let look: [u8; 16] = std::array::from_fn(|i| head[8 + i]);
    if !(1..=2).contains(&sheets) || !(1..=8).contains(&n) || look[9] > 2 || (look[9] == 0 && look[9..] != [0; 7]) { return Err(Bad::Head); }
    let (mut at, mut last) = (24 + 12 * n, 0u8);
    let (mut colour, mut finish, mut value, mut mask) = (None, [None; 5], GLOSS, false); let mut film = [None; 2];
    for t in d.get(24..at).ok_or(Bad::Size)?.chunks_exact(12) {
        let (what, val, lw) = (t[0], t[1], t[2]);
        let len = u32::from_le_bytes([t[4], t[5], t[6], t[7]]) as usize;
        if what <= last || what > 8 || t[3] != 0 || t[8..] != [0; 4] || len > MAX_FILE { return Err(Bad::Plane); }
        last = what; mask |= what == 6;
        if len == 0 { if lw != 0 || what == 1 || what > 6 { return Err(Bad::Plane); } value[what as usize - 2] = val; continue; }
        if !(8..=11).contains(&lw) || val != 0 { return Err(Bad::Plane); }
        let p = Plane { w: 1 << lw, data: d.get(at..at + len).ok_or(Bad::Size)? };
        at += len;
        if what == 1 { colour = Some(p); } else if what > 6 { film[what as usize - 7] = Some(p); } else { finish[what as usize - 2] = Some(p); }
    }
    if at != d.len() { return Err(Bad::Size); }
    let film = match (look[9], film) { (2, [Some(b), Some(c)]) if [b, c].iter().chain(finish.iter().flatten()).all(|p| p.w <= 1024) => Some([b, c]), (2, _) => return Err(Bad::Plane), (_, [None, None]) => None, _ => return Err(Bad::Plane) };
    Ok(Design { vehicle, sheets, look, colour: colour.ok_or(Bad::Plane)?, finish, value, mask, film })
}

/// What the renderer binds: the same two pictures the launcher's engine bakes for the player's own car (bake.js), BC7 with all mips, sheet after sheet.
/// Colour: rgb + gloss for the game's own shader; finish: roughness, metal, clear coat, effect; behind its sheets those of the second, then of the third colour, if the design has them.
pub struct Textures { pub w: usize, pub fw: usize, pub sheets: usize, pub fsheets: usize, pub colour: Vec<u8>, pub finish: Vec<u8> }

/// The file holds the colours as they are seen. The game shows what is in a car's picture twice as bright (linear light), so they are stored half as bright:
/// `stored()` of the launcher's engine (shaders.js).
pub fn stored(seen: u8) -> u8 {
    let v = seen as f64 / 255.0;
    let l = 0.5 * if v <= 0.04045 { v / 12.92 } else { ((v + 0.055) / 1.055).powf(2.4) };
    (255.0 * if l <= 0.0031308 { l * 12.92 } else { 1.055 * l.powf(1.0 / 2.4) - 0.055 } + 0.5) as u8
}

/// Reads the pictures and packs them for the graphics card. Slow (about half a second for one processor): never on a thread of the game.
pub fn textures(d: &Design) -> Result<Textures, Bad> {
    let (w, s) = (d.colour.w, d.sheets);
    let read = |p: &Plane, n| jpeg::read(p.data, p.w, p.w * s, n).map_err(Bad::Picture);
    let rgb = read(&d.colour, 3)?;
    let fw = d.finish[..4].iter().flatten().chain(d.film.iter().flatten()).map(|p| p.w).max().unwrap_or(4);
    let mut fin = vec![[d.value[0], d.value[1], d.value[2], d.value[3]]; fw * fw * s];
    for (k, p) in d.finish[..4].iter().enumerate() {
        if let Some(p) = p { let v = read(p, 1)?; for i in 0..s { sized(&v[i * p.w * p.w..(i + 1) * p.w * p.w], p.w, fw, |at, v| fin[i * fw * fw + at][k] = v); } }
    }
    for f in &mut fin { f[0] = if f[0] >= 238 { 255 } else { (f[0] as u32 * 10 / 9).min(250) as u8 }; }
    // the gloss mask: sent, or worked out from the finish (the formula of bake.js)
    let (gloss, gw) = match (&d.finish[4], d.mask) {
        (Some(p), _) => (read(p, 1)?, p.w),
        (None, true) => (vec![d.value[4]; 16 * s], 4),
        _ => (fin.iter().map(|f| { let [r, m, c, _] = f.map(|v| v as f32 / 255.0); (((1.0 - r) * (1.0 - r) * 0.85 + 0.35 * c + 0.25 * m * (1.0 - r)).clamp(0.02, 1.0) * 255.0 + 0.5) as u8 }).collect(), fw),
    };
    let half: [u8; 256] = std::array::from_fn(|v| stored(v as u8));
    let (mut colour, mut finish) = (Vec::with_capacity(bc7::bytes(w) * s), Vec::with_capacity(bc7::bytes(fw) * s));
    for i in 0..s {
        let mut px: Vec<[u8; 4]> = rgb[i * w * w * 3..(i + 1) * w * w * 3].chunks_exact(3).map(|c| [half[c[0] as usize], half[c[1] as usize], half[c[2] as usize], 0]).collect();
        sized(&gloss[i * gw * gw..(i + 1) * gw * gw], gw, w, |at, v| px[at][3] = v);
        bc7::with_mips(px, w, &mut colour);
        bc7::with_mips(fin[i * fw * fw..(i + 1) * fw * fw].to_vec(), fw, &mut finish);
    }
    for p in d.film.iter().flatten() {
        let v = read(p, 3)?;
        for i in 0..s {
            let mut px = vec![[0, 0, 0, 255]; fw * fw];
            for k in 0..3 { let one: Vec<u8> = v[i * p.w * p.w * 3..(i + 1) * p.w * p.w * 3].iter().skip(k).step_by(3).copied().collect(); sized(&one, p.w, fw, |at, v| px[at][k] = v); }
            bc7::with_mips(px, fw, &mut finish);
        }
    }
    Ok(Textures { w, fw, sheets: s, fsheets: if d.film.is_some() { 3 * s } else { s }, colour, finish })
}
/// A square picture of `n` at size `w` (not smaller), linear between the texels.
fn sized(a: &[u8], n: usize, w: usize, mut put: impl FnMut(usize, u8)) {
    for y in 0..w {
        let (y0, y1, ty) = between(y, w, n);
        let (p, q) = (&a[y0 * n..(y0 + 1) * n], &a[y1 * n..(y1 + 1) * n]);
        for x in 0..w {
            let (x0, x1, tx) = between(x, w, n);
            let v = (p[x0] as u32 * (256 - tx) + p[x1] as u32 * tx) * (256 - ty) + (q[x0] as u32 * (256 - tx) + q[x1] as u32 * tx) * ty;
            put(y * w + x, (v + 32768 >> 16) as u8);
        }
    }
}
/// The two texels of a row of `n` that lie around texel `i` of a row of `w`, and how far to the second (of 256).
fn between(i: usize, w: usize, n: usize) -> (usize, usize, u32) {
    let p = ((2 * i + 1) * n * 128 / w) as i64 - 128;                 // in 1/256 texels, centre to centre
    let q = p.max(0) as usize;
    ((q >> 8).min(n - 1), ((q >> 8) + 1).min(n - 1), (q & 255) as u32)
}

/// The name a design goes by everywhere: the first 16 bytes of the file's SHA-256.
pub fn id(d: &[u8]) -> [u8; 16] { let h = sha256::hash(d); let mut o = [0; 16]; o.copy_from_slice(&h[..16]); o }

/// Puts one together (coat.rs, tests; the launcher does the same in JavaScript). `log2` 0 = no picture, only `value`.
pub fn write(vehicle: u16, sheets: u8, look: &[u8; 16], planes: &[(u8, u8, u8, &[u8])]) -> Vec<u8> {
    let mut o = b"CDZ1".to_vec();
    o.extend(vehicle.to_le_bytes()); o.push(sheets); o.push(planes.len() as u8); o.extend(look);
    for &(what, value, log2, data) in planes { o.extend([what, value, log2, 0]); o.extend((data.len() as u32).to_le_bytes()); o.extend([0; 4]); }
    for p in planes { o.extend(p.3); }
    o
}

#[test]
fn film_planes() {
    let (mut look, p) = ([128u8, 0, 175, 128, 0, 0, 0, 0, 46, 0, 0, 0, 0, 0, 0, 0], [1u8, 2, 3]);
    let col = (1u8, 0u8, 10u8, &p[..]); let (b, c) = ((7u8, 0u8, 9u8, &p[..]), (8u8, 0u8, 9u8, &p[..]));
    let bad = |look: &[u8; 16], l: &[(u8, u8, u8, &[u8])]| open(&write(925, 2, look, l)).is_err();
    assert!(!bad(&look, &[col])); assert!(bad(&look, &[col, b, c]));                     // no such paint: no such planes
    look[12] = 7; assert!(bad(&look, &[col])); look[9] = 1;                              // colours without it
    assert!(open(&write(925, 2, &look, &[col])).unwrap().film.is_none()); assert!(bad(&look, &[col, b, c]));
    look[9] = 2; assert!(open(&write(925, 2, &look, &[col, (2, 0, 10, &p), b, c])).unwrap().film.is_some());
    assert!(bad(&look, &[col])); assert!(bad(&look, &[col, b])); assert!(bad(&look, &[col, c])); assert!(bad(&look, &[col, (7, 9, 0, &[]), c]));
    assert!(bad(&look, &[col, (7, 0, 11, &p), c])); assert!(bad(&look, &[col, (2, 0, 11, &p), b, c]));      // too big
    look[9] = 3; assert!(bad(&look, &[col, b, c]));
}
