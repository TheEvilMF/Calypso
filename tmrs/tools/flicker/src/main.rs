// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! Flicker finder for gapless frame bursts (LD_FRAME_BURST dumps, binary PPM).
//!   flicker analyze <dir> [prefix]          per-frame outlier report
//!   flicker png <in.ppm> <out.png> [div]    convert (optionally shrink by div)
//!   flicker strip <out.png> <x> <y> <w> <h> <ppm>...   same crop of several frames, side by side
use std::fs;
use std::io::Write;

struct Img { w: usize, h: usize, px: Vec<u8> }

fn read_ppm(path: &str) -> Img {
    let d = fs::read(path).unwrap_or_else(|e| panic!("{path}: {e}"));
    let mut pos = 0usize;
    let mut tok = |d: &[u8]| -> String {
        while d[pos].is_ascii_whitespace() { pos += 1; }
        let s = pos;
        while !d[pos].is_ascii_whitespace() { pos += 1; }
        String::from_utf8_lossy(&d[s..pos]).into_owned()
    };
    assert_eq!(tok(&d), "P6");
    let w: usize = tok(&d).parse().unwrap();
    let h: usize = tok(&d).parse().unwrap();
    let _max = tok(&d);
    pos += 1;
    Img { w, h, px: d[pos..pos + w * h * 3].to_vec() }
}

fn crc32(data: &[u8], mut c: u32) -> u32 {
    for &b in data { c ^= b as u32; for _ in 0..8 { c = if c & 1 != 0 { 0xEDB88320 ^ (c >> 1) } else { c >> 1 }; } }
    c
}
fn write_png(path: &str, w: usize, h: usize, rgb: &[u8]) {
    let mut raw = Vec::with_capacity((w * 3 + 1) * h);
    for y in 0..h { raw.push(0); raw.extend_from_slice(&rgb[y * w * 3..(y + 1) * w * 3]); }
    let mut z = vec![0x78u8, 0x01];
    let mut i = 0;
    while i < raw.len() {
        let n = (raw.len() - i).min(65535);
        z.push(if i + n == raw.len() { 1 } else { 0 });
        z.extend_from_slice(&(n as u16).to_le_bytes());
        z.extend_from_slice(&(!(n as u16)).to_le_bytes());
        z.extend_from_slice(&raw[i..i + n]);
        i += n;
    }
    let (mut a, mut b) = (1u32, 0u32);
    for &v in &raw { a = (a + v as u32) % 65521; b = (b + a) % 65521; }
    z.extend_from_slice(&((b << 16) | a).to_be_bytes());
    let mut f = fs::File::create(path).unwrap();
    f.write_all(&[0x89, b'P', b'N', b'G', 13, 10, 26, 10]).unwrap();
    let mut chunk = |f: &mut fs::File, ty: &[u8; 4], body: &[u8]| {
        f.write_all(&(body.len() as u32).to_be_bytes()).unwrap();
        f.write_all(ty).unwrap(); f.write_all(body).unwrap();
        let c = crc32(body, crc32(ty, 0xFFFFFFFF)) ^ 0xFFFFFFFF;
        f.write_all(&c.to_be_bytes()).unwrap();
    };
    let mut ihdr = Vec::new();
    ihdr.extend_from_slice(&(w as u32).to_be_bytes()); ihdr.extend_from_slice(&(h as u32).to_be_bytes());
    ihdr.extend_from_slice(&[8, 2, 0, 0, 0]);
    chunk(&mut f, b"IHDR", &ihdr); chunk(&mut f, b"IDAT", &z); chunk(&mut f, b"IEND", &[]);
}

const T: usize = 16;
fn tiles(im: &Img) -> (usize, usize, Vec<[f32; 3]>) {
    let (tw, th) = (im.w / T, im.h / T);
    let mut out = vec![[0f32; 3]; tw * th];
    for ty in 0..th { for tx in 0..tw {
        let mut s = [0u32; 3];
        for y in 0..T { let row = ((ty * T + y) * im.w + tx * T) * 3;
            for x in 0..T { for c in 0..3 { s[c] += im.px[row + x * 3 + c] as u32; } } }
        for c in 0..3 { out[ty * tw + tx][c] = s[c] as f32 / (T * T) as f32; }
    } }
    (tw, th, out)
}
fn dist(a: &[f32; 3], b: &[f32; 3]) -> f32 { (a[0] - b[0]).abs().max((a[1] - b[1]).abs()).max((a[2] - b[2]).abs()) }

fn main() {
    let a: Vec<String> = std::env::args().collect();
    match a.get(1).map(|s| s.as_str()) {
        Some("png") => {
            let im = read_ppm(&a[2]);
            let div: usize = a.get(4).map(|s| s.parse().unwrap()).unwrap_or(1);
            let (w, h) = (im.w / div, im.h / div);
            let mut o = vec![0u8; w * h * 3];
            for y in 0..h { for x in 0..w { for c in 0..3 {
                let mut s = 0u32;
                for dy in 0..div { for dx in 0..div { s += im.px[((y * div + dy) * im.w + x * div + dx) * 3 + c] as u32; } }
                o[(y * w + x) * 3 + c] = (s / (div * div) as u32) as u8;
            } } }
            write_png(&a[3], w, h, &o);
        }
        Some("strip") => {
            let (x0, y0, w, h): (usize, usize, usize, usize) = (a[3].parse().unwrap(), a[4].parse().unwrap(), a[5].parse().unwrap(), a[6].parse().unwrap());
            let files = &a[7..];
            let gap = 4;
            let tw = files.len() * (w + gap);
            let mut o = vec![255u8; tw * h * 3];
            for (i, f) in files.iter().enumerate() {
                let im = read_ppm(f);
                for y in 0..h { for x in 0..w {
                    let (sx, sy) = ((x0 + x).min(im.w - 1), (y0 + y).min(im.h - 1));
                    let d = (y * tw + i * (w + gap) + x) * 3;
                    o[d..d + 3].copy_from_slice(&im.px[(sy * im.w + sx) * 3..(sy * im.w + sx) * 3 + 3]);
                } }
            }
            write_png(&a[2], tw, h, &o);
        }
        Some("analyze") => {
            let dir = &a[2];
            let prefix = a.get(3).cloned().unwrap_or_default();
            let thr: f32 = a.get(4).map(|s| s.parse().unwrap()).unwrap_or(14.0);
            let mut names: Vec<String> = fs::read_dir(dir).unwrap().filter_map(|e| e.ok()).map(|e| e.file_name().to_string_lossy().into_owned())
                .filter(|n| n.ends_with(".ppm") && n.starts_with(&prefix)).collect();
            names.sort();
            let mut tl = Vec::new(); let (mut tw, mut th) = (0, 0); let (mut iw, mut ih) = (0, 0);
            let mut means = Vec::new(); let mut dups = Vec::new();
            let mut prev: Option<Vec<u8>> = None;
            let mut kept: Vec<String> = Vec::new(); let mut ndup_all = 0usize; let nall = names.len();
            for n in &names {
                let im = read_ppm(&format!("{dir}/{n}"));
                iw = im.w; ih = im.h;
                let (w, h, t) = tiles(&im); tw = w; th = h;
                means.push(t.iter().map(|p| (p[0] * 77.0 + p[1] * 150.0 + p[2] * 29.0) / 256.0).sum::<f32>() / t.len() as f32);
                let dup = prev.as_ref().map(|p| *p == im.px).unwrap_or(false);
                prev = Some(im.px);
                if dup { ndup_all += 1; means.pop(); continue; }   // a repeated present: not a new picture
                dups.push(false);
                kept.push(n.clone());
                tl.push(t);
            }
            let names = kept;
            println!("{} frames {}x{}, tiles {}x{} of {} px, outlier threshold {}", names.len(), iw, ih, tw, th, T, thr);
            let mut heat = vec![0u32; tw * th];
            let mut rows = Vec::new();
            for n in 1..names.len().saturating_sub(1) {
                let (mut cnt, mut mx) = (0u32, 0f32);
                let (mut bx0, mut by0, mut bx1, mut by1) = (usize::MAX, usize::MAX, 0usize, 0usize);
                for i in 0..tw * th {
                    let s = dist(&tl[n][i], &tl[n - 1][i]).min(dist(&tl[n][i], &tl[n + 1][i])) - dist(&tl[n - 1][i], &tl[n + 1][i]);
                    if s > thr { cnt += 1; heat[i] += 1; mx = mx.max(s);
                        let (x, y) = (i % tw, i / tw);
                        bx0 = bx0.min(x); by0 = by0.min(y); bx1 = bx1.max(x); by1 = by1.max(y); }
                }
                rows.push((n, cnt, mx, bx0, by0, bx1, by1));
            }
            println!("{nall} presents, {ndup_all} of them repeat the previous picture exactly; {} distinct pictures analysed", names.len());
            println!("frame  file                      brightness  outlier-tiles  max-jump  area(px)");
            for &(n, cnt, mx, bx0, by0, bx1, by1) in &rows {
                let area = if cnt > 0 { format!("x {}..{} y {}..{}", bx0 * T, (bx1 + 1) * T, by0 * T, (by1 + 1) * T) } else { String::new() };
                println!("{:5}  {:24}  {:9.1}  {:12}  {:8.0}  {}{}", n, names[n], means[n], cnt, mx, area, if dups[n] { "  DUP" } else { "" });
            }
            let total: u32 = rows.iter().map(|r| r.1).sum();
            let bad = rows.iter().filter(|r| r.1 >= 4).count();
            println!("frames with >=4 outlier tiles: {bad} of {}; outlier tile-events in all: {total}", rows.len());
            let mut hot: Vec<(u32, usize)> = heat.iter().cloned().zip(0..).filter(|h| h.0 > 0).collect();
            hot.sort_by(|a, b| b.0.cmp(&a.0));
            print!("most frequent outlier tiles (x,y px: frames):");
            for (c, i) in hot.iter().take(16) { print!(" ({},{}):{}", (i % tw) * T, (i / tw) * T, c); }
            println!();
        }
        _ => eprintln!("usage: flicker analyze <dir> [prefix] [threshold] | png <in.ppm> <out.png> [div] | strip <out.png> x y w h <ppm>..."),
    }
}
