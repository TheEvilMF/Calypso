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
