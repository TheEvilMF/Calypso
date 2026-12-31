// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! A ready coat of pearl or colour shift paint on a car, made on the player's PC from the car's own two paint files, without the launcher: what the paint shop gets with this paint on the whole car
//! and nothing else (blank() in p.js: base paint + "the car's own dents and rust" at .2). Result: a design file like any other, one sheet for both sides, 1024 wide as the car's own pictures are.
//! The game mixes its own paint as  out = P (1 - W) + colour W,  W = A - P  (A = _colr, P = _prot; DXT5 behind 128 bytes). The same W tells here where paint is. The sums are those of setOriginal (engine.js), ORIG_FS (shaders.js) and
//! netexport.js, step by step, so that a coat and the same paint out of the launcher cannot be told apart.
use crate::{jpeg, stored, write, MAX_FILE};
const W: usize = 1024;
const N: usize = W * W;
/// The colours: straight on, half way, at the edge. Pearl: paint, pearl, pearl.
pub struct Paint { pub pearl: bool, pub colour: [[u8; 3]; 3] }

/// Blocks of DXT5 -> r, g, b, a of 0..=255
fn dxt5(d: &[u8]) -> Vec<[u8; 4]> {
    let mut o = vec![[0u8; 4]; N];
    for (i, b) in d.chunks_exact(16).take(N / 16).enumerate() {
        let (a0, a1) = (b[0] as u32, b[1] as u32);
        let a: [u8; 8] = std::array::from_fn(|k| { let k = k as u32; (match k { 0 => a0, 1 => a1, _ if a0 > a1 => ((8 - k) * a0 + (k - 1) * a1 + 3) / 7, 6 => 0, 7 => 255, _ => ((6 - k) * a0 + (k - 1) * a1 + 2) / 5 }) as u8 });
        let ai = b[2..8].iter().rev().fold(0u64, |v, &x| v << 8 | x as u64);
        let c = [b[8] as u32 | (b[9] as u32) << 8, b[10] as u32 | (b[11] as u32) << 8].map(|v| { let (r, g, b) = (v >> 11, v >> 5 & 63, v & 31); [r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2] });
        let ci = u32::from_le_bytes([b[12], b[13], b[14], b[15]]);
        for t in 0..16 {
            let k = ci >> (2 * t) & 3; let rgb: [u8; 3] = std::array::from_fn(|n| (match k { 0 => c[0][n], 1 => c[1][n], 2 => (2 * c[0][n] + c[1][n] + 1) / 3, _ => (c[0][n] + 2 * c[1][n] + 1) / 3 }) as u8);
            o[(i / (W / 4) * 4 + t / 4) * W + i % (W / 4) * 4 + t % 4] = [rgb[0], rgb[1], rgb[2], a[(ai >> (3 * t) & 7) as usize]];
        }
    }
    o
}
fn step(a: f32, b: f32, x: f32) -> f32 { let x = ((x - a) / (b - a)).clamp(0.0, 1.0); x * x * (3.0 - 2.0 * x) }
/// The largest (or smallest) of the 17 around each texel, along x; the picture comes out turned, so twice does both ways
fn along(a: &[f32], pick: fn(f32, f32) -> f32) -> Vec<f32> {
    const R: usize = 8; let mut o = vec![0.0; N]; let mut e = [0f32; W + 2 * R];
    for (y, r) in a.chunks_exact(W).enumerate() {
        e[R..R + W].copy_from_slice(r); e[..R].fill(r[0]); e[R + W..].fill(r[W - 1]);
        let mut b = [0f32; W]; b.copy_from_slice(&e[..W]); for k in 1..=2 * R { for (b, &v) in b.iter_mut().zip(&e[k..k + W]) { *b = pick(*b, v); } }
        for (x, v) in b.iter().enumerate() { o[x * W + y] = *v; }
    }
    o
}
/// Between the texels of a square picture of `n`, at a place of the large one
fn at(a: &[[f32; 2]], n: usize, x: usize, y: usize) -> [f32; 2] {
    let k = n as f32 / W as f32; let p = [x, y].map(|v| ((v as f32 + 0.5) * k - 0.5).clamp(0.0, (n - 1) as f32)); let i = p.map(|v| v as usize); let t = [p[0] - i[0] as f32, p[1] - i[1] as f32]; let j = i.map(|v| (v + 1).min(n - 1));
    std::array::from_fn(|c| (a[i[1] * n + i[0]][c] * (1.0 - t[0]) + a[i[1] * n + j[0]][c] * t[0]) * (1.0 - t[1]) + (a[j[1] * n + i[0]][c] * (1.0 - t[0]) + a[j[1] * n + j[0]][c] * t[0]) * t[1])
}

/// Half the width: enough for all but the roughness, which says whose texel it is
fn half(v: &[u8]) -> Vec<u8> { (0..N / 4).map(|i| { let q = i / (W / 2) * 2 * W + i % (W / 2) * 2; ((v[q] as u32 + v[q + 1] as u32 + v[q + W] as u32 + v[q + W + 1] as u32 + 2) / 4) as u8 }).collect() }

/// `colr`, `prot`: the two files as they lie on the disc. None: they are not what is expected.
pub fn coat(colr: &[u8], prot: &[u8], vehicle: u16, p: &Paint) -> Option<Vec<u8>> {
    let body = |d: &[u8]| (d.get(8..12) == Some(&[4, 0, 4, 0])).then(|| d.get(128..128 + N).map(dxt5)).flatten();
    let (a, b) = (body(colr)?, body(prot)?);
    let part = |i: usize| -> [f32; 3] { std::array::from_fn(|k| (a[i][k] as f32 - b[i][k] as f32).max(0.0) / 255.0) };
    // where paint is: m = inside the closed painted area; g = how light it is there, small holes (rust, scratches) filled from around them
    let d: Vec<f32> = (0..N).map(|i| part(i).iter().sum::<f32>() / 3.0).collect();
    let m0: Vec<f32> = d.iter().map(|&d| step(0.22, 0.40, d)).collect();
    let clean: Vec<f32> = (0..N).map(|i| m0[i] * step(0.10, 0.05, (b[i][0] as f32 + b[i][1] as f32 + b[i][2] as f32) / 765.0)).collect();
    let m = along(&along(&along(&along(&m0, f32::max), f32::max), f32::min), f32::min);
    let mut fill = vec![[0f32; 2]; N]; let (mut lv, mut n, mut g) = ((0..N).map(|i| { let k = clean[i] + 1e-5; [d[i] * k, k] }).collect::<Vec<_>>(), W, 1.0f32);
    for _ in 1..8 {
        let h = n / 2; lv = (0..h * h).map(|i| { let q = i / h * 2 * n + i % h * 2; std::array::from_fn(|c| (lv[q][c] + lv[q + 1][c] + lv[q + n][c] + lv[q + n + 1][c]) / 4.0) }).collect(); n = h;
        for (i, f) in fill.iter_mut().enumerate() { let s = at(&lv, n, i % W, i / W); f[0] += s[0] * g; f[1] += s[1] * g; }
        g *= 0.1;
    }
    let mut own = vec![[0f32; 2]; N];                                       // m softened, g
    for i in 0..N {
        let (x, y) = (i % W, i / W); let mut s = 0.0; for q in [y.saturating_sub(1), y, (y + 1).min(W - 1)] { for p in [x.saturating_sub(1), x, (x + 1).min(W - 1)] { s += m[q * W + p]; } }
        let f = (fill[i][0] / fill[i][1].max(1e-6)).max(d[i]); own[i] = [s / 9.0, f + (d[i] - f) * clean[i]];
    }
    // the lightest paint counts as clean paint in full light
    let (mut hist, mut all) = ([0u32; 256], 0u32); for o in &own { if o[0] > 250.5 / 255.0 { hist[(o[1] * 255.0 + 0.5).min(255.0) as usize] += 1; all += 1; } }
    let (mut k, mut sum) = (255usize, 0u32); while k > 0 { sum += hist[k]; if sum as f32 >= all as f32 * 0.12 { break; } k -= 1; }
    let white = (k as f32 / 255.0).max(0.4);

    // as it is seen: the file's numbers count twice as bright in the game (`stored`)
    let mut seen = [0u8; 256]; for v in (0..=255u8).rev() { seen[stored(v) as usize] = v; } let top = stored(255) as usize; for v in top..256 { seen[v] = 255; } for v in 1..256 { if seen[v] == 0 { seen[v] = seen[v - 1]; } }
    const GLITTER: f32 = 0.35; let amount = if p.pearl { 0.8 } else { 1.0 };
    let fin = [if p.pearl { 0.20 + 0.28 * GLITTER } else { 0.16 + 0.34 * GLITTER }, if p.pearl { 0.18 } else { 0.82 }, 1.0, 0.53 + 0.47 * amount];      // filmFinish in film.js
    const CLOSED: f32 = 0.8;                                                // so much of the specks is painted over
    let mut rgb = vec![0u8; 3 * N]; let mut wire = [(); 5].map(|_| vec![0u8; N]);
    for i in 0..N {
        let sh = (own[i][1] / white).min(1.0); let w = part(i).map(|w| { let w = (w / white).min(1.0); w + (sh - w) * own[i][0] * CLOSED });
        for k in 0..3 { rgb[3 * i + k] = (p.colour[0][k] as f32 * w[k] + seen[b[i][k] as usize] as f32 * (1.0 - own[i][0] * CLOSED) * (1.0 - w[k]) + 0.5) as u8; }
        let k = (1.0 - (w[0] + w[1] + w[2]) / 3.0 / sh.max(0.35)).clamp(0.0, 1.0);      // the car's own rust, metal, plastic
        let [r, me, co, ef] = [fin[0] + (1.0 - fin[0]) * k, fin[1] * (1.0 - k), fin[2] * (1.0 - k), fin[3] + (0.502 - fin[3]) * k];
        let q = (1.0 - k).max(0.004); let rr = ((r - k) / q).min(1.0); let gl = ((1.0 - rr).powi(2) * 0.85 + (0.35 * co + 0.25 * me * (1.0 - rr)) / q).clamp(0.02, 1.0) * (1.0 - k) + a[i][3] as f32 / 255.0 * k;
        for (o, v) in wire.iter_mut().zip([if r >= 0.988 { 255.0 } else { (r * 229.5).min(229.0) }, me * 255.0, co * 255.0, ef * 255.0, gl.min(1.0) * 255.0]) { o[i] = (v + 0.5) as u8; }
    }
    let mut look = [128, 77, 175, 128, 0, 0, 0, 0, 46, 1, 0, 0, 0, 0, 0, 0]; look[10..13].copy_from_slice(&p.colour[1]); look[13..].copy_from_slice(&p.colour[2]);
    for q in [92u32, 85, 75, 60, 40] {
        let c = jpeg::write(&rgb, W, W, 3, q); let f: Vec<Vec<u8>> = wire.iter().enumerate().map(|(k, v)| if k == 0 { jpeg::write(v, W, W, 1, q * 9 / 10) } else { jpeg::write(&half(v), W / 2, W / 2, 1, q * 9 / 10) }).collect();
        let mut planes = vec![(1u8, 0u8, 10u8, &c[..])]; planes.extend(f.iter().enumerate().map(|(k, v)| (k as u8 + 2, 0, if k == 0 { 10 } else { 9 }, &v[..])));
        let file = write(vehicle, 1, &look, &planes); if file.len() <= MAX_FILE { return Some(file); }
    }
    None
}

#[test]
fn paint_goes_where_the_game_paints() {
    // left half: white paint over nothing (A = 255, P = 0), right half: the car's own dark green (A = P)
    let file = |a: [u8; 2]| { let mut d = vec![0u8; 128]; d[8] = 4; d[10] = 4; for i in 0..N / 16 { let c = if i % (W / 4) < W / 8 { a[0] } else { a[1] }; d.extend([200, 200, 0, 0, 0, 0, 0, 0, c, c, c, c, 0, 0, 0, 0]); } d };
    let (a, b) = (file([0xFF, 0x42]), file([0, 0x42])); let p = Paint { pearl: false, colour: [[91, 23, 166], [10, 143, 140], [232, 163, 33]] };
    let f = coat(&a, &b, 901, &p).unwrap(); let g = crate::open(&f).unwrap(); assert!(g.sheets == 1 && g.look[9..] == [1, 10, 143, 140, 232, 163, 33]);
    let c = jpeg::read(g.colour.data, W, W, 3).unwrap(); let at = |x: usize| { let i = (W / 2 * W + x) * 3; [c[i], c[i + 1], c[i + 2]] };
    assert!(at(200).iter().zip([91u8, 23, 166]).all(|(a, b)| a.abs_diff(b) < 6), "{:?}", at(200)); assert!(at(800).iter().zip([66u8, 73, 16]).all(|(a, b)| stored(*a).abs_diff(b) < 5), "{:?}", at(800));
    let r = jpeg::read(g.finish[0].unwrap().data, W, W, 1).unwrap(); assert!(r[W / 2 * W + 200] < 100 && r[W / 2 * W + 800] > 238);      // his paint | left to the game
    assert!(crate::textures(&g).is_ok()); assert!(coat(&a[..5000], &b, 901, &p).is_none()); let mut z = a.clone(); z[8] = 2; assert!(coat(&z, &b, 901, &p).is_none());
}
