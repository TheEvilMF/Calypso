// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! A strict reader for baseline JPEG, for pictures that come from strangers.
//!
//! It reads exactly what a browser's `canvas.toBlob('image/jpeg')` and Windows' own encoder write: SOF0, 8 bit, one or three
//! components, one scan, chroma 1x1, 2x1 or 2x2, after `strip`. Everything else is refused, before anything is allocated: the
//! caller says which size he expects. No unsafe code, no recursion, no allocation that depends on a number in the file.

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Bad { Short, Marker, Kind, Size, Table, Scan, Code, End }
type R<T> = Result<T, Bad>;

const ZZ: [u8; 64] = [
    0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63,
];

const FAST: usize = 9;
/// A Huffman table: codes up to 9 bits by one look, longer ones by length.
struct Huff { fast: [u16; 1 << FAST], max: [i32; 18], off: [i32; 17], sym: [u8; 256], n: usize }
impl Huff {
    /// 16 counts, then the symbols. Returns how many bytes it took.
    fn read(d: &[u8]) -> R<(Self, usize)> {
        let cnt = d.get(..16).ok_or(Bad::Short)?;
        let n: usize = cnt.iter().map(|&c| c as usize).sum();
        if n == 0 || n > 256 { return Err(Bad::Table); }
        let s = d.get(16..16 + n).ok_or(Bad::Short)?;
        let mut h = Huff { fast: [0; 1 << FAST], max: [-1; 18], off: [0; 17], sym: [0; 256], n };
        for (a, b) in h.sym.iter_mut().zip(s) { *a = *b; }
        let (mut code, mut k) = (0i32, 0i32);
        for len in 1..=16usize {
            let c = cnt[len - 1] as i32;
            if code + c > 1 << len { return Err(Bad::Table); }           // more codes than there is room for
            h.off[len] = k - code;
            for i in 0..c {
                if len <= FAST {
                    let first = ((code + i) as usize) << (FAST - len);
                    let v = (len as u16) << 8 | h.sym[(k + i) as usize & 255] as u16;
                    for e in h.fast.iter_mut().skip(first).take(1 << (FAST - len)) { *e = v; }
                }
            }
            code += c; k += c;
            h.max[len] = if c > 0 { code - 1 } else { -1 };
            code <<= 1;
        }
        Ok((h, 16 + n))
    }
}

/// The bits of the scan. Behind the end come zeros, and `over` counts them: a cut file is noticed, not read past.
struct Bits<'a> { d: &'a [u8], at: usize, acc: u64, n: u32, over: u32 }
impl Bits<'_> {
    #[inline(always)]
    fn fill(&mut self) {
        while self.n <= 48 {
            let b = match self.d.get(self.at) {
                Some(&0xFF) => match self.d.get(self.at + 1) {
                    Some(0) => { self.at += 2; 0xFF }
                    _ => { self.over += 1; 0 }                          // a marker (or the end): the scan is over here
                },
                Some(&b) => { self.at += 1; b }
                None => { self.over += 1; 0 }
            };
            self.acc = self.acc << 8 | b as u64;
            self.n += 8;
        }
    }
    /// The next `k` bits (1..=16), `fill` was called before.
    #[inline(always)]
    fn take(&mut self, k: u32) -> i32 { self.n -= k; (self.acc >> self.n & ((1u64 << k) - 1)) as i32 }
    #[inline(always)]
    fn sym(&mut self, h: &Huff) -> R<u8> {
        let p = (self.acc >> (self.n - 16) & 0xFFFF) as i32;
        let f = h.fast[(p >> (16 - FAST)) as usize & ((1 << FAST) - 1)];
        if f != 0 { self.n -= (f >> 8) as u32; return Ok(f as u8); }
        for len in FAST + 1..=16 {
            let c = p >> (16 - len);
            if c <= h.max[len] {
                self.n -= len as u32;
                let i = (c + h.off[len]) as usize;
                return if i < h.n { Ok(h.sym[i & 255]) } else { Err(Bad::Code) };
            }
        }
        Err(Bad::Code)
    }
    /// A signed number of `k` bits, as JPEG writes them.
    #[inline(always)]
    fn num(&mut self, k: u32) -> i32 { if k == 0 { return 0; } let v = self.take(k); if v < 1 << (k - 1) { v - (1 << k) + 1 } else { v } }
}

/// The most a number may be before each half of the transform: a real picture stays under a third of it, and 178,219 times
/// this (the sum of all factors in `one`) still fits an i32.
const LIM: i32 = 11000;
/// The inverse DCT (Loeffler, Ligtenberg, Moschytz; the integer one everybody uses), 8 x 8 into `out` at `o`.
#[inline(always)]
fn idct(b: &[i32; 64], out: &mut [u8], o: usize, stride: usize) {
    #[inline(always)]
    fn one(s: [i32; 8], up: i32) -> [i32; 8] {
        let (p2, p3) = (s[2], s[6]);
        let p1 = (p2 + p3) * 4433;
        let (t2, t3) = (p1 - p3 * 15137, p1 + p2 * 6270);
        let (t0, t1) = ((s[0] + s[4]) << 13, (s[0] - s[4]) << 13);
        let (x0, x3, x1, x2) = (t0 + t3 + up, t0 - t3 + up, t1 + t2 + up, t1 - t2 + up);
        let (t0, t1, t2, t3) = (s[7], s[5], s[3], s[1]);
        let (p3, p4, p1, p2) = (t0 + t2, t1 + t3, t0 + t3, t1 + t2);
        let p5 = (p3 + p4) * 9633;
        let (p1, p2, p3, p4) = (p5 - p1 * 7373, p5 - p2 * 20995, -p3 * 16069, -p4 * 3196);
        let (t0, t1, t2, t3) = (t0 * 2446, t1 * 16819, t2 * 25172, t3 * 12299);
        let (t3, t2, t1, t0) = (t3 + p1 + p4, t2 + p2 + p3, t1 + p2 + p4, t0 + p1 + p3);
        [x0 + t3, x1 + t2, x2 + t1, x3 + t0, x3 - t0, x2 - t1, x1 - t2, x0 - t3]
    }
    let mut v = [0i32; 64];
    let mut b = *b;
    for e in b.iter_mut() { *e = (*e).clamp(-LIM, LIM); }
    for i in 0..8 {
        if b[8 + i] | b[16 + i] | b[24 + i] | b[32 + i] | b[40 + i] | b[48 + i] | b[56 + i] == 0 {
            let d = (b[i] << 2).clamp(-LIM, LIM);
            for k in 0..8 { v[k * 8 + i] = d; }
        } else {
            let r = one([b[i], b[8 + i], b[16 + i], b[24 + i], b[32 + i], b[40 + i], b[48 + i], b[56 + i]], 1 << 10);
            for k in 0..8 { v[k * 8 + i] = (r[k] >> 11).clamp(-LIM, LIM); }
        }
    }
    for (y, r) in v.chunks_exact(8).enumerate() {
        let r = one([r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]], (1 << 17) + (128 << 18));
        if let Some(q) = out.get_mut(o + y * stride..o + y * stride + 8) { for k in 0..8 { q[k] = (r[k] >> 18).clamp(0, 255) as u8; } }
    }
}

#[derive(Clone, Copy, Default)]
struct Comp { id: u8, h: usize, v: usize, q: usize, dc: usize, ac: usize, pred: i32, w: usize }

/// The file without its extra segments (names of programs, colour profiles, places and dates from cameras): what `read` takes.
/// For our own files, before they are given away.
pub fn strip(d: &[u8]) -> Option<Vec<u8>> {
    let mut o = d.get(..2)?.to_vec();
    let mut p = 2;
    loop {
        let (m, len) = (*d.get(p + 1)?, (*d.get(p + 2)? as usize) << 8 | *d.get(p + 3)? as usize);
        let s = d.get(p..p + 2 + len)?;
        if !matches!(m, 0xE0..=0xEF | 0xFE) { o.extend_from_slice(s); }
        p += 2 + len;
        if m == 0xDA { o.extend_from_slice(d.get(p..)?); return Some(o); }
    }
}

/// `d` as `w` x `h` pixels of `n` bytes each (1 = grey, 3 = RGB). The picture must have exactly that size. A grey one may be
/// stored in colour (a browser writes nothing else): then only the brightness counts.
pub fn read(d: &[u8], w: usize, h: usize, n: usize) -> R<Vec<u8>> {
    if !(8..=4096).contains(&w) || !(8..=4096).contains(&h) || (n != 1 && n != 3) { return Err(Bad::Size); }
    let u16at = |p: usize| -> R<usize> { Ok((*d.get(p).ok_or(Bad::Short)? as usize) << 8 | *d.get(p + 1).ok_or(Bad::Short)? as usize) };
    if u16at(0)? != 0xFFD8 { return Err(Bad::Marker); }
    let mut p = 2usize;
    let mut qt = [[0u16; 64]; 4];
    let mut have_q = [false; 4];
    let mut ht: [Option<Box<Huff>>; 8] = Default::default();             // 0-3 DC, 4-7 AC
    let mut comp = [Comp::default(); 3];
    let (mut frame, mut nc) = (false, 0usize);
    let mut restart = 0usize;
    // the tables; a real file has about ten, so a hundred is a bad joke
    for _ in 0..100 {
        let m = u16at(p)?;
        if m >> 8 != 0xFF { return Err(Bad::Marker); }
        let m = m as u8;
        let len = u16at(p + 2)?;
        if len < 2 { return Err(Bad::Marker); }
        let s = d.get(p + 4..p + 2 + len).ok_or(Bad::Short)?;
        p += 2 + len;
        match m {
            0xDB => {
                let mut s = s;
                while let Some((&pt, r)) = s.split_first() {
                    if pt > 3 { return Err(Bad::Table); }                 // 8 bit tables only
                    let t = r.get(..64).ok_or(Bad::Short)?;
                    for (i, &v) in t.iter().enumerate() { if v == 0 { return Err(Bad::Table); } qt[pt as usize][ZZ[i] as usize] = v as u16; }
                    have_q[pt as usize] = true;
                    s = &r[64..];
                }
            }
            0xC4 => {
                let mut s = s;
                while let Some((&tc, r)) = s.split_first() {
                    if tc & 0xEC != 0 { return Err(Bad::Table); }
                    let (t, used) = Huff::read(r)?;
                    ht[(tc >> 4) as usize * 4 + (tc & 3) as usize] = Some(Box::new(t));
                    s = r.get(used..).ok_or(Bad::Short)?;
                }
            }
            0xC0 => {
                if frame || s.len() < 6 || s[0] != 8 || !(s[5] as usize == n || n == 1 && s[5] == 3) || s.len() != 6 + 3 * s[5] as usize { return Err(Bad::Kind); }
                nc = s[5] as usize;
                if (s[1] as usize) << 8 | s[2] as usize != h || (s[3] as usize) << 8 | s[4] as usize != w { return Err(Bad::Size); }
                for (i, c) in s[6..].chunks_exact(3).enumerate() {
                    comp[i] = Comp { id: c[0], h: (c[1] >> 4) as usize, v: (c[1] & 15) as usize, q: c[2] as usize, ..Default::default() };
                    if comp[i].q > 3 || comp[..i].iter().any(|o| o.id == c[0]) { return Err(Bad::Kind); }
                }
                if nc == 1 { comp[0].h = 1; comp[0].v = 1; }               // means nothing with one component
                else if !matches!((comp[0].h, comp[0].v), (1, 1) | (2, 1) | (2, 2)) || comp[1..].iter().any(|c| c.h != 1 || c.v != 1) { return Err(Bad::Kind); }
                frame = true;
            }
            0xDD => { if s.len() != 2 { return Err(Bad::Marker); } restart = (s[0] as usize) << 8 | s[1] as usize; }
            0xDA => {
                if !frame || s.len() != 4 + 2 * nc || s[0] as usize != nc || s[1 + 2 * nc..] != [0, 63, 0] { return Err(Bad::Scan); }
                for (i, c) in s[1..1 + 2 * nc].chunks_exact(2).enumerate() {
                    if comp[i].id != c[0] || c[1] & 0xCC != 0 { return Err(Bad::Scan); }
                    comp[i].dc = (c[1] >> 4) as usize; comp[i].ac = 4 + (c[1] & 3) as usize;
                }
                return scan(d.get(p..).ok_or(Bad::Short)?, w, h, n, nc, &qt, &have_q, &ht, comp, restart);
            }
            _ => return Err(Bad::Kind),                                    // progressive, arithmetic, 12 bit ...; also APPn and COM: `strip` takes them out
        }
    }
    Err(Bad::Marker)
}

#[allow(clippy::too_many_arguments)]
fn scan(d: &[u8], w: usize, h: usize, n: usize, nc: usize, qt: &[[u16; 64]; 4], have_q: &[bool; 4], ht: &[Option<Box<Huff>>; 8], mut comp: [Comp; 3], restart: usize) -> R<Vec<u8>> {
    let (hs, vs) = (comp[0].h, comp[0].v);
    let (mx, my) = (w.div_ceil(8 * hs), h.div_ceil(8 * vs));
    // a block costs at least two codes of one bit: a file too short for its size is not worth starting
    if d.len() * 8 < mx * my * (if nc == 1 { 1 } else { hs * vs + 2 }) * 2 { return Err(Bad::Short); }
    let mut plane: Vec<Vec<u8>> = Vec::with_capacity(n);
    for c in comp.iter_mut().take(n) { c.w = mx * 8 * c.h; plane.push(vec![0u8; c.w * my * 8 * c.v]); }
    let mut tab: Vec<(&[u16; 64], &Huff, &Huff)> = Vec::with_capacity(nc);
    for c in comp.iter().take(nc) {
        if !have_q[c.q] { return Err(Bad::Table); }
        tab.push((&qt[c.q], ht[c.dc & 7].as_deref().ok_or(Bad::Table)?, ht[c.ac & 7].as_deref().ok_or(Bad::Table)?));
    }
    let mut b = Bits { d, at: 0, acc: 0, n: 0, over: 0 };
    let (mut left, mut rst) = (restart, 0u8);
    for y in 0..my {
        for x in 0..mx {
            if restart != 0 && left == 0 {
                // the marker, then everything starts again
                b.acc = 0; b.n = 0; b.over = 0;
                if b.d.get(b.at..b.at + 2) != Some(&[0xFF, 0xD0 + rst]) { return Err(Bad::Scan); }
                b.at += 2; rst = (rst + 1) & 7; left = restart;
                for c in comp.iter_mut() { c.pred = 0; }
            }
            left = left.wrapping_sub(1);
            for i in 0..nc {
                let (q, dc, ac) = tab[i];
                for v in 0..comp[i].v {
                    for u in 0..comp[i].h {
                        let mut k = [0i32; 64];
                        b.fill();
                        let s = b.sym(dc)? as u32;
                        if s > 11 { return Err(Bad::Code); }
                        comp[i].pred += b.num(s);
                        if !(-2048..=2047).contains(&comp[i].pred) { return Err(Bad::Code); }
                        k[0] = comp[i].pred * q[0] as i32;
                        let mut z = 1usize;
                        while z < 64 {
                            b.fill();
                            let rs = b.sym(ac)?;
                            let (r, s) = ((rs >> 4) as usize, (rs & 15) as u32);
                            if s == 0 { if r != 15 { break; } z += 16; if z > 63 { return Err(Bad::Code); } continue; }
                            if s > 10 { return Err(Bad::Code); }
                            z += r;
                            if z > 63 { return Err(Bad::Code); }
                            let at = ZZ[z] as usize & 63;
                            k[at] = b.num(s) * q[at] as i32;
                            z += 1;
                        }
                        if b.over > 7 { return Err(Bad::Short); }           // more than what is looked at in advance
                        if i >= n { continue; }                             // colour of a grey plane
                        let c = &comp[i];
                        idct(&k, &mut plane[i], (y * c.v + v) * 8 * c.w + (x * c.h + u) * 8, c.w);
                    }
                }
            }
        }
    }
    // the end mark, and nothing behind it
    if d.get(b.at..) != Some(&[0xFF, 0xD9]) { return Err(Bad::End); }
    if n == 1 {
        let mut o = Vec::with_capacity(w * h);
        for r in plane[0].chunks_exact(comp[0].w).take(h) { o.extend_from_slice(&r[..w]); }
        return Ok(o);
    }
    Ok(colour(&plane, &comp, w, h, hs, vs))
}

/// YCbCr with small chroma to RGB; the chroma between its samples is mixed 3:1, as libjpeg does.
fn colour(plane: &[Vec<u8>], comp: &[Comp; 3], w: usize, h: usize, hs: usize, vs: usize) -> Vec<u8> {
    let mut o = vec![0u8; w * h * 3];
    let (cw, chh) = (w.div_ceil(hs), h.div_ceil(vs));
    let mut line = [vec![0i32; w + 2], vec![0i32; w + 2]];
    for (y, out) in o.chunks_exact_mut(w * 3).enumerate() {
        for c in 0..2 {
            let (pl, pw) = (&plane[1 + c], comp[1 + c].w);
            let cy = y / vs;
            let near = &pl[cy * pw..cy * pw + cw];
            let l = &mut line[c];
            if vs == 2 {
                let fy = if y & 1 == 0 { cy.saturating_sub(1) } else { (cy + 1).min(chh - 1) };
                let far = &pl[fy * pw..fy * pw + cw];
                let mix = |i: usize| near[i] as i32 * 3 + far[i] as i32;
                for i in 0..cw {
                    let (a, m, b) = (mix(i.saturating_sub(1)), mix(i), mix((i + 1).min(cw - 1)));
                    l[2 * i] = (m * 3 + a + 8) >> 4;
                    l[2 * i + 1] = (m * 3 + b + 7) >> 4;
                }
            } else if hs == 2 {
                for i in 0..cw {
                    let (a, m, b) = (near[i.saturating_sub(1)] as i32, near[i] as i32, near[(i + 1).min(cw - 1)] as i32);
                    l[2 * i] = (m * 3 + a + 1) >> 2;
                    l[2 * i + 1] = (m * 3 + b + 2) >> 2;
                }
            } else { for i in 0..cw { l[i] = near[i] as i32; } }
        }
        let ly = &plane[0][y * comp[0].w..y * comp[0].w + w];
        let (cb, cr) = (&line[0][..w], &line[1][..w]);
        for (((q, &l), &u), &v) in out.chunks_exact_mut(3).zip(ly).zip(cb).zip(cr) {
            let (l, u, v) = ((l as i32) << 16, u - 128, v - 128);
            q[0] = ((l + 91881 * v + 32768) >> 16).clamp(0, 255) as u8;
            q[1] = ((l - 22554 * u - 46802 * v + 32768) >> 16).clamp(0, 255) as u8;
            q[2] = ((l + 116130 * u + 32768) >> 16).clamp(0, 255) as u8;
        }
    }
    o
}

/// A plain baseline JPEG as `read` takes it: one scan, the tables of the standard's annex K, chroma 2x2 for colour. `px`: `w` x `h` (both a multiple of 16) of `n` bytes, 1 = grey, 3 = RGB; `q`: 1..=100 as everybody counts it.
/// For the paint jobs the game makes by itself (coat.rs); the launcher's come out of its browser.
pub fn write(px: &[u8], w: usize, h: usize, n: usize, q: u32) -> Vec<u8> {
    assert!(w % 16 == 0 && h % 16 == 0 && w < 65536 && h < 65536 && (n == 1 || n == 3) && px.len() == w * h * n);
    const LUMA: [u8; 64] = [16, 11, 10, 16, 24, 40, 51, 61, 12, 12, 14, 19, 26, 58, 60, 55, 14, 13, 16, 24, 40, 57, 69, 56, 14, 17, 22, 29, 51, 87, 80, 62, 18, 22, 37, 56, 68, 109, 103, 77, 24, 35, 55, 64, 81, 104, 113, 92, 49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99];
    const CHROMA: [u8; 64] = [17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99, 99, 99, 47, 66, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99];
    const DC: [[u8; 16]; 2] = [[0, 1, 5, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0], [0, 3, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0]];
    const AC: [[u8; 16]; 2] = [[0, 2, 1, 3, 3, 2, 4, 3, 5, 5, 4, 4, 0, 0, 1, 0x7d], [0, 2, 1, 2, 4, 4, 3, 4, 7, 5, 4, 4, 0, 1, 2, 0x77]];
    const AC_L: [u8; 162] = [0x01, 0x02, 0x03, 0x00, 0x04, 0x11, 0x05, 0x12, 0x21, 0x31, 0x41, 0x06, 0x13, 0x51, 0x61, 0x07, 0x22, 0x71, 0x14, 0x32, 0x81, 0x91, 0xa1, 0x08, 0x23, 0x42, 0xb1, 0xc1, 0x15, 0x52, 0xd1, 0xf0, 0x24, 0x33, 0x62, 0x72, 0x82, 0x09, 0x0a, 0x16, 0x17, 0x18, 0x19, 0x1a, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe1, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf1, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa];
    const AC_C: [u8; 162] = [0x00, 0x01, 0x02, 0x03, 0x11, 0x04, 0x05, 0x21, 0x31, 0x06, 0x12, 0x41, 0x51, 0x07, 0x61, 0x71, 0x13, 0x22, 0x32, 0x81, 0x08, 0x14, 0x42, 0x91, 0xa1, 0xb1, 0xc1, 0x09, 0x23, 0x33, 0x52, 0xf0, 0x15, 0x62, 0x72, 0xd1, 0x0a, 0x16, 0x24, 0x34, 0xe1, 0x25, 0xf1, 0x17, 0x18, 0x19, 0x1a, 0x26, 0x27, 0x28, 0x29, 0x2a, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3a, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5a, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6a, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7a, 0x82, 0x83, 0x84, 0x85, 0x86, 0x87, 0x88, 0x89, 0x8a, 0x92, 0x93, 0x94, 0x95, 0x96, 0x97, 0x98, 0x99, 0x9a, 0xa2, 0xa3, 0xa4, 0xa5, 0xa6, 0xa7, 0xa8, 0xa9, 0xaa, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xb9, 0xba, 0xc2, 0xc3, 0xc4, 0xc5, 0xc6, 0xc7, 0xc8, 0xc9, 0xca, 0xd2, 0xd3, 0xd4, 0xd5, 0xd6, 0xd7, 0xd8, 0xd9, 0xda, 0xe2, 0xe3, 0xe4, 0xe5, 0xe6, 0xe7, 0xe8, 0xe9, 0xea, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf8, 0xf9, 0xfa];
    const DC_S: [u8; 12] = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11];
    let scale = if q < 50 { 5000 / q.max(1) } else { 200 - 2 * q.min(100) };
    let table = |t: &[u8; 64]| -> [u8; 64] { std::array::from_fn(|i| ((t[i] as u32 * scale + 50) / 100).clamp(1, 255) as u8) };
    let qt = [table(&LUMA), table(&CHROMA)];
    fn codes(count: &[u8; 16], sym: &[u8]) -> [(u16, u8); 256] {
        let (mut t, mut code, mut k) = ([(0, 0); 256], 0u16, 0);
        for (len, &c) in count.iter().enumerate() { for _ in 0..c { t[sym[k] as usize] = (code, len as u8 + 1); code += 1; k += 1; } code <<= 1; }
        t
    }
    let ht = [(codes(&DC[0], &DC_S), codes(&AC[0], &AC_L)), (codes(&DC[1], &DC_S), codes(&AC[1], &AC_C))];
    let mut o = vec![0xFF, 0xD8];
    let mut put = |m: u8, parts: &[&[u8]]| { let len = 2 + parts.iter().map(|p| p.len()).sum::<usize>(); o.extend([0xFF, m, (len >> 8) as u8, len as u8]); for p in parts { o.extend_from_slice(p); } };
    let tables = if n == 3 { 2 } else { 1 };
    for (i, t) in qt.iter().take(tables).enumerate() { let z: Vec<u8> = ZZ.iter().map(|&k| t[k as usize]).collect(); put(0xDB, &[&[i as u8], &z]); }
    let mut f = vec![8, (h >> 8) as u8, h as u8, (w >> 8) as u8, w as u8, n as u8];
    if n == 3 { f.extend([1, 0x22, 0, 2, 0x11, 1, 3, 0x11, 1]); } else { f.extend([1, 0x11, 0]); }
    put(0xC0, &[&f]);
    for i in 0..tables { put(0xC4, &[&[i as u8], &DC[i], &DC_S]); put(0xC4, &[&[0x10 | i as u8], &AC[i], if i == 0 { &AC_L } else { &AC_C }]); }
    if n == 3 { put(0xDA, &[&[3, 1, 0, 2, 0x11, 3, 0x11, 0, 63, 0]]); } else { put(0xDA, &[&[1, 1, 0, 0, 63, 0]]); }

    // the planes: brightness, then the two chroma ones at half the size
    let luma: Vec<f32> = if n == 1 { px.iter().map(|&v| v as f32 - 128.0).collect() } else { px.chunks_exact(3).map(|c| 0.299 * c[0] as f32 + 0.587 * c[1] as f32 + 0.114 * c[2] as f32 - 128.0).collect() };
    let mut chroma = [Vec::new(), Vec::new()];
    if n == 3 { for (p, f) in chroma.iter_mut().zip([[-0.168736f32, -0.331264, 0.5], [0.5, -0.418688, -0.081312]]) {
        p.reserve(w * h / 4);
        for y in 0..h / 2 { for x in 0..w / 2 { let mut s = 0.0; for (dx, dy) in [(0, 0), (1, 0), (0, 1), (1, 1)] { let i = ((2 * y + dy) * w + 2 * x + dx) * 3; for k in 0..3 { s += f[k] * px[i + k] as f32; } } p.push(s / 4.0); } }
    } }
    let wave: [[f32; 8]; 8] = std::array::from_fn(|u| std::array::from_fn(|x| ((2 * x + 1) as f32 * u as f32 * std::f32::consts::PI / 16.0).cos() * if u == 0 { 0.125f32.sqrt() } else { 0.5 }));
    let (mut acc, mut bits) = (0u64, 0u32); let mut scan = Vec::with_capacity(w * h / 4);
    let mut emit = |v: u32, len: u32| { acc = acc << len | v as u64; bits += len; while bits >= 8 { bits -= 8; let b = (acc >> bits) as u8; scan.push(b); if b == 0xFF { scan.push(0); } } };
    let mut pred = [0i32; 3];
    let mut block = |p: &[f32], pw: usize, x: usize, y: usize, c: usize| {
        let (t, (dc, ac)) = (&qt[(c > 0) as usize], &ht[(c > 0) as usize]);
        let mut a = [[0f32; 8]; 8]; let mut z = [0i32; 64];
        for (r, line) in a.iter_mut().enumerate() { let s = &p[(y + r) * pw + x..][..8]; for (u, v) in line.iter_mut().enumerate() { *v = (0..8).map(|i| s[i] * wave[u][i]).sum(); } }
        for v in 0..8 { for u in 0..8 { let s: f32 = (0..8).map(|i| a[i][u] * wave[v][i]).sum(); z[v * 8 + u] = (s / t[v * 8 + u] as f32).round() as i32; } }
        let size = |v: i32| 32 - v.unsigned_abs().leading_zeros();
        let low = |v: i32, s: u32| (if v < 0 { v + (1 << s) - 1 } else { v }) as u32;
        let d = z[0] - pred[c]; pred[c] = z[0]; let s = size(d); let (code, len) = dc[s as usize]; emit(code as u32, len as u32); if s > 0 { emit(low(d, s), s); }
        let mut run = 0;
        for &k in &ZZ[1..] {
            let v = z[k as usize].clamp(-1023, 1023); if v == 0 { run += 1; continue; }
            while run > 15 { let (code, len) = ac[0xF0]; emit(code as u32, len as u32); run -= 16; }
            let s = size(v); let (code, len) = ac[(run << 4) as usize | s as usize]; emit(code as u32, len as u32); emit(low(v, s), s); run = 0;
        }
        if run > 0 { let (code, len) = ac[0]; emit(code as u32, len as u32); }
    };
    if n == 1 { for y in (0..h).step_by(8) { for x in (0..w).step_by(8) { block(&luma, w, x, y, 0); } } }
    else { for y in (0..h).step_by(16) { for x in (0..w).step_by(16) { for (dx, dy) in [(0, 0), (8, 0), (0, 8), (8, 8)] { block(&luma, w, x + dx, y + dy, 0); } for c in 0..2 { block(&chroma[c], w / 2, x / 2, y / 2, c + 1); } } } }
    emit(0x7F, 7);                                                     // the last byte is filled with ones; what is left over is none
    o.extend(scan); o.extend([0xFF, 0xD9]); o
}

#[test]
fn write_and_read() {
    let (w, h) = (64usize, 32usize);
    let px: Vec<u8> = (0..w * h).flat_map(|i| { let (x, y) = (i % w, i / w); [(x * 4) as u8, (y * 8) as u8, 255 - (x * 2 + y) as u8] }).collect();
    let psnr = |a: &[u8], b: &[u8]| 10.0 * (255.0 * 255.0 * a.len() as f64 / a.iter().zip(b).map(|(a, b)| (*a as f64 - *b as f64).powi(2)).sum::<f64>().max(1e-9)).log10();
    let d = write(&px, w, h, 3, 90); let r = read(&d, w, h, 3).unwrap(); assert!(psnr(&px, &r) > 36.0, "{}", psnr(&px, &r));
    let g: Vec<u8> = px.chunks_exact(3).map(|c| c[0] ^ (c[1] >> 3)).collect(); let d = write(&g, w, h, 1, 95); let r = read(&d, w, h, 1).unwrap(); assert!(psnr(&g, &r) > 38.0, "{}", psnr(&g, &r));
    let flat = vec![255u8; w * h]; assert!(read(&write(&flat, w, h, 1, 80), w, h, 1).unwrap() == flat);
    let mut s = 1u32; let noise: Vec<u8> = (0..w * h * 3).map(|_| { s = s.wrapping_mul(1664525).wrapping_add(1013904223); if s >> 31 > 0 { 255 } else { 0 } }).collect(); assert!(psnr(&noise, &read(&write(&noise, w, h, 3, 100), w, h, 3).unwrap()) > 5.0);      // the worst there is
}
