// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! A small BC7 packer (mode 6 only: one line through the 16 colours, 16 steps, alpha included), the same as the paint engine's bake.js.
//! Made for this one use: speed before the last half decibel. No unsafe code.

/// Bytes of a square picture with all its mips.
pub fn bytes(w: usize) -> usize { let (mut n, mut k) = (0, w); loop { n += k.div_ceil(4).pow(2) * 16; if k == 1 { return n; } k /= 2; } }

/// Packs a square picture and all its mips (each the average of 2x2), one after the other.
pub fn with_mips(mut px: Vec<[u8; 4]>, mut w: usize, out: &mut Vec<u8>) {
    assert!(w.is_power_of_two() && px.len() == w * w);
    loop {
        level(&px, w, out);
        if w == 1 { return; }
        let h = w / 2;
        let mut half = vec![[0u8; 4]; h * h];
        for (o, rows) in half.chunks_exact_mut(h).zip(px.chunks_exact(2 * w)) {
            let (a, b) = rows.split_at(w);
            for ((o, a), b) in o.iter_mut().zip(a.chunks_exact(2)).zip(b.chunks_exact(2)) { for k in 0..4 { o[k] = ((a[0][k] as u16 + a[1][k] as u16 + b[0][k] as u16 + b[1][k] as u16 + 2) >> 2) as u8; } }
        }
        px = half; w = h;
    }
}
fn level(px: &[[u8; 4]], w: usize, out: &mut Vec<u8>) {
    if w < 4 {                                               // 2x2 and 1x1: repeat the last texel
        let mut b = [[0u8; 4]; 16];
        for (i, o) in b.iter_mut().enumerate() { *o = px[(i / 4).min(w - 1) * w + (i % 4).min(w - 1)]; }
        out.extend(block(&b)); return;
    }
    for rows in px.chunks_exact(4 * w) {
        let (a, r) = rows.split_at(w); let (b, r) = r.split_at(w); let (c, d) = r.split_at(w);
        for (((a, b), c), d) in a.chunks_exact(4).zip(b.chunks_exact(4)).zip(c.chunks_exact(4)).zip(d.chunks_exact(4)) {
            let mut p = [[0u8; 4]; 16];
            p[..4].copy_from_slice(a); p[4..8].copy_from_slice(b); p[8..12].copy_from_slice(c); p[12..].copy_from_slice(d);
            out.extend(block(&p));
        }
    }
}

const WEIGHT: [f32; 16] = [0., 4., 9., 13., 17., 21., 26., 30., 34., 38., 43., 47., 51., 55., 60., 64.];
type V = [f32; 4];
#[inline(always)] fn dot(a: &V, b: &V) -> f32 { a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] }

/// An end of the line: 7 bits per channel and one bit for all four.
#[inline(always)]
fn quant(e: &V) -> ([u8; 4], u8, V) {
    let (mut best, mut r) = (f32::MAX, ([0; 4], 0, [0.; 4]));
    for p in 0..2u8 {
        let q = e.map(|v| ((v - p as f32) * 0.5 + 0.5).clamp(0., 127.) as u8);
        let v = q.map(|q| (q * 2 + p) as f32);
        let d = [v[0] - e[0], v[1] - e[1], v[2] - e[2], v[3] - e[3]];
        let s = dot(&d, &d);
        if s < best { best = s; r = (q, p, v); }
    }
    r
}

pub fn block(px: &[[u8; 4]; 16]) -> [u8; 16] {
    let p: [V; 16] = px.map(|c| c.map(|v| v as f32));
    let mut mean = [0f32; 4];
    for c in &p { for k in 0..4 { mean[k] += c[k]; } }
    for m in &mut mean { *m /= 16.; }
    let mut cov = [[0f32; 4]; 4];
    for c in &p { let d = [c[0] - mean[0], c[1] - mean[1], c[2] - mean[2], c[3] - mean[3]]; for i in 0..4 { for j in 0..4 { cov[i][j] += d[i] * d[j]; } } }
    let mut ax = [cov[0][0], cov[1][1], cov[2][2], cov[3][3]];
    if ax[0] + ax[1] + ax[2] + ax[3] < 0.5 { ax = [0.; 4]; }
    for _ in 0..5 {
        let n = [dot(&cov[0], &ax), dot(&cov[1], &ax), dot(&cov[2], &ax), dot(&cov[3], &ax)];
        let m = n.iter().fold(1e-6f32, |m, v| m.max(v.abs()));
        ax = n.map(|v| v / m);
    }
    let l = dot(&ax, &ax).sqrt();
    if l > 1e-3 { ax = ax.map(|v| v / l); }
    let (mut lo, mut hi) = (0f32, 0f32);
    for c in &p { let t = dot(&[c[0] - mean[0], c[1] - mean[1], c[2] - mean[2], c[3] - mean[3]], &ax); lo = lo.min(t); hi = hi.max(t); }
    let mut e: [V; 2] = [std::array::from_fn(|k| (mean[k] + ax[k] * lo).clamp(0., 255.)), std::array::from_fn(|k| (mean[k] + ax[k] * hi).clamp(0., 255.))];
    let (mut best, mut keep) = (f32::MAX, ([0u8; 4], [0u8; 4], 0u8, 0u8, [0u8; 16]));
    for _ in 0..2 {
        let ((q0, p0, v0), (q1, p1, v1)) = (quant(&e[0]), quant(&e[1]));
        let d = [v1[0] - v0[0], v1[1] - v0[1], v1[2] - v0[2], v1[3] - v0[3]];
        let dd = 15. / dot(&d, &d).max(1e-6);
        let (mut err, mut aa, mut ab, mut bb, mut sa, mut sb, mut ix) = (0f32, 0f32, 0f32, 0f32, [0f32; 4], [0f32; 4], [0u8; 16]);
        for (c, ix) in p.iter().zip(&mut ix) {
            let k = (dot(&[c[0] - v0[0], c[1] - v0[1], c[2] - v0[2], c[3] - v0[3]], &d) * dd + 0.5).clamp(0., 15.) as u8;
            *ix = k;
            let w = WEIGHT[k as usize & 15] / 64.;
            let u = 1. - w;
            for j in 0..4 { let g = u * v0[j] + w * v1[j] - c[j]; err += g * g; sa[j] += u * c[j]; sb[j] += w * c[j]; }
            aa += u * u; ab += u * w; bb += w * w;
        }
        if err < best { best = err; keep = (q0, q1, p0, p1, ix); }
        let det = aa * bb - ab * ab;
        if det.abs() < 1e-4 || best < 16. { break; }
        let iv = 1. / det;                                   // second round: the two ends that fit these steps best
        e = [std::array::from_fn(|k| ((bb * sa[k] - ab * sb[k]) * iv).clamp(0., 255.)), std::array::from_fn(|k| ((aa * sb[k] - ab * sa[k]) * iv).clamp(0., 255.))];
    }
    let (mut a, mut z, mut pa, mut pz, mut ix) = keep;
    if ix[0] > 7 { std::mem::swap(&mut a, &mut z); std::mem::swap(&mut pa, &mut pz); for i in &mut ix { *i = 15 - *i; } }        // the first step has 3 bits only
    let mut o = 64u128; let mut at = 7;
    for k in 0..4 { o |= (a[k] as u128) << at; o |= (z[k] as u128) << (at + 7); at += 14; }
    o |= (pa as u128) << 63 | (pz as u128) << 64 | (ix[0] as u128) << 65;
    for (i, k) in ix.iter().enumerate().skip(1) { o |= (*k as u128) << (64 + 4 * i); }
    o.to_le_bytes()
}
