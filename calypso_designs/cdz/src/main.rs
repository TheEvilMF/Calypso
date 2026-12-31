// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! cdz read <in.jpg> [raw rgba] [out.ppm] [grey]     reads a picture, says how long it takes, compares with the browser's reading
//! cdz make <out.cdz> <vehicle> <sheets> <colour.jpg> [2=<jpg or value>] [3=..] [4=..] [5=..] [6=..]     puts a design together
//! cdz tex <in.cdz> [out]                            what the game does with it: open, read, pack for the graphics card; writes out.colour and out.finish
//! cdz coat <colr.rtt> <prot.rtt> <vehicle> <out.cdz> <pearl 0 1> <rrggbb> <rrggbb> <rrggbb>     a ready coat as the game makes it (coat.rs)
//! cdz fuzz <rounds> <seed> <file.jpg or file.cdz>...      breaks good files in every way and reads them; any panic is reported and ends it
use std::time::Instant;

struct Rng(u64);
impl Rng { fn next(&mut self) -> u64 { self.0 ^= self.0 << 13; self.0 ^= self.0 >> 7; self.0 ^= self.0 << 17; self.0 } fn below(&mut self, n: usize) -> usize { (self.next() >> 11) as usize % n.max(1) } }

/// The size and number of components a JPEG says it has.
fn says(d: &[u8]) -> Option<(usize, usize, usize)> {
    let mut p = 2;
    while p + 10 < d.len() { let l = (d[p + 2] as usize) << 8 | d[p + 3] as usize; if matches!(d[p + 1], 0xC0..=0xC2) { return Some(((d[p + 7] as usize) << 8 | d[p + 8] as usize, (d[p + 5] as usize) << 8 | d[p + 6] as usize, d[p + 9] as usize)); } p += 2 + l; }
    None
}

fn main() {
    let a: Vec<String> = std::env::args().collect();
    match a.get(1).map(|s| s.as_str()) {
        Some("read") => {
            let d = cdz::jpeg::strip(&std::fs::read(&a[2]).unwrap()).expect("not a JPEG");
            let (w, h, mut n) = says(&d).unwrap_or((8, 8, 3));
            if a.last().unwrap() == "grey" { n = 1; }
            let mut best = f64::MAX; let mut r = Err(cdz::jpeg::Bad::Size);
            for _ in 0..8 { let t = Instant::now(); r = cdz::jpeg::read(&d, w, h, n); best = best.min(t.elapsed().as_secs_f64() * 1e3); }
            match r {
                Ok(px) => {
                    print!("{} {}x{}x{} {} bytes: {:.1} ms", a[2].rsplit(['/', '\\']).next().unwrap(), w, h, n, d.len(), best);
                    if let Some(raw) = a.get(3).filter(|r| r.as_str() != "grey") {                                   // the browser's own reading, RGBA
                        let q = std::fs::read(raw).unwrap(); let (mut e, mut max) = (0f64, 0i32);
                        for (x, y) in px.chunks_exact(n).zip(q.chunks_exact(4)) { for k in 0..3 { let v = (x[if n == 3 { k } else { 0 }] as i32 - y[k] as i32).abs(); e += (v * v) as f64; max = max.max(v); } }
                        print!("   against the browser's reading: PSNR {:.1}, largest difference {}", 10.0 * (255.0 * 255.0 * 3.0 * (w * h) as f64 / e.max(1e-9)).log10(), max);
                    }
                    println!();
                    if let Some(o) = a.get(4).filter(|r| r.as_str() != "grey") { let mut f = format!("P{}\n{} {}\n255\n", if n == 3 { 6 } else { 5 }, w, h).into_bytes(); f.extend(px); std::fs::write(o, f).unwrap(); }
                }
                Err(e) => println!("{}: refused: {:?}", a[2], e),
            }
        }
        Some("make") => {
            let (vehicle, sheets) = (a[3].parse().unwrap(), a[4].parse::<u8>().unwrap());
            let jpg = |f: &str| { let d = cdz::jpeg::strip(&std::fs::read(f).unwrap()).expect("not a JPEG"); let (w, h, _) = says(&d).unwrap(); assert!(h == w * sheets as usize, "{f}: {w}x{h}"); (w.trailing_zeros() as u8, d) };
            let mut l = vec![(1u8, 0u8, jpg(&a[5]))];
            for x in &a[6..] { let (k, v) = x.split_once('=').unwrap(); l.push(match v.parse::<u8>() { Ok(v) => (k.parse().unwrap(), v, (0, vec![])), Err(_) => (k.parse().unwrap(), 0, jpg(v)) }); }
            let d = cdz::write(vehicle, sheets, &[128, 0, 175, 128, 0, 0, 0, 0, 46, 0, 0, 0, 0, 0, 0, 0], &l.iter().map(|p| (p.0, p.1, p.2.0, &p.2.1[..])).collect::<Vec<_>>());
            cdz::open(&d).expect("refused by the reader");
            println!("{}: {} bytes, {}", a[2], d.len(), cdz::id(&d).iter().map(|b| format!("{b:02x}")).collect::<String>());
            std::fs::write(&a[2], d).unwrap();
        }
        Some("tex") => {
            let d = std::fs::read(&a[2]).unwrap();
            let t = Instant::now(); let id = cdz::id(&d); let g = match cdz::open(&d) { Ok(g) => g, Err(e) => { println!("refused: {e:?}"); std::process::exit(1) } }; let t_open = t.elapsed();
            let (mut best, mut r) = (f64::MAX, None);
            for _ in 0..3 { let t = Instant::now(); r = Some(cdz::textures(&g).expect("refused")); best = best.min(t.elapsed().as_secs_f64() * 1e3); }
            let mut read = f64::MAX; for _ in 0..3 { let t = Instant::now(); let _ = cdz::jpeg::read(g.colour.data, g.colour.w, g.colour.w * g.sheets, 3); for p in g.finish.iter().flatten() { let _ = cdz::jpeg::read(p.data, p.w, p.w * g.sheets, 1); } read = read.min(t.elapsed().as_secs_f64() * 1e3); }
            let r = r.unwrap();
            println!("{} {}: {} bytes, vehicle {}, {} sheets, colour {}, finish {} {:?} {:?}: name and check {:.2} ms, pictures {:.0} ms, all {:.0} ms -> {} + {} bytes for the card", a[2].rsplit(['/', '\\']).next().unwrap(), &id.iter().map(|b| format!("{b:02x}")).collect::<String>()[..8],
                d.len(), g.vehicle, g.sheets, g.colour.w, r.fw, g.finish.map(|p| p.map_or(0, |p| p.data.len())), g.look, t_open.as_secs_f64() * 1e3, read, best, r.colour.len(), r.finish.len());
            // roughness 1 = "leave it to the game": did every texel stay on its side? (the exporter's own plane, 1024)
            if let Ok(w) = std::fs::read(a[2].replace(".cdz", ".rough")) {
                let p = g.finish[0].unwrap(); let v = cdz::jpeg::read(p.data, p.w, p.w * g.sheets, 1).unwrap(); let k = 1024 / p.w; let (mut n, mut wrong) = (0, [0usize; 2]);
                for y in 0..p.w * g.sheets { for x in 0..p.w { let own = (0..k * k).filter(|i| w[(y * k + i / k) * 1024 + x * k + i % k] == 255).count(); if own == 0 { n += 1; wrong[0] += (v[y * p.w + x] >= 238) as usize; } else if own == k * k { n += 1; wrong[1] += (v[y * p.w + x] < 238) as usize; } } }
                println!("   of {n} texels that lie wholly on one side: {} design texels read as the game's, {} the game's read as design", wrong[0], wrong[1]);
            }
            if let Some(o) = a.get(3) { std::fs::write(format!("{o}.colour"), r.colour).unwrap(); std::fs::write(format!("{o}.finish"), r.finish).unwrap(); }
        }
        Some("coat") => {
            let (c, p) = (std::fs::read(&a[2]).unwrap(), std::fs::read(&a[3]).unwrap()); let hex = |s: &str| { let v = u32::from_str_radix(s, 16).unwrap(); [(v >> 16) as u8, (v >> 8) as u8, v as u8] };
            let t = Instant::now(); let d = cdz::coat::coat(&c, &p, a[4].parse().unwrap(), &cdz::coat::Paint { pearl: a[6] == "1", colour: [hex(&a[7]), hex(&a[8]), hex(&a[9])] }).expect("not a car's paint files"); let ms = t.elapsed().as_secs_f64() * 1e3;
            let g = cdz::open(&d).expect("refused by the reader"); println!("{}: {} bytes (colour {}, finish {:?}) in {ms:.0} ms", a[5], d.len(), g.colour.data.len(), g.finish.map(|p| p.map_or(0, |p| p.data.len()))); std::fs::write(&a[5], &d).unwrap();
        }
        Some("fuzz") => {
            let rounds: u64 = a[2].parse().unwrap(); let seed: u64 = a[3].parse().unwrap();
            let files: Vec<Vec<u8>> = a[4..].iter().map(|f| { let d = std::fs::read(f).unwrap(); if d.starts_with(b"CDZ1") { d } else { cdz::jpeg::strip(&d).unwrap() } }).collect();
            let threads = std::thread::available_parallelism().map_or(4, |n| (n.get() / 2).max(1)) as u64;
            std::panic::set_hook(Box::new(|i| eprintln!("PANIC {i}")));
            let t = Instant::now();
            let sum: Vec<(u64, u64, f64, u64)> = std::thread::scope(|s| (0..threads).map(|n| { let files = &files; s.spawn(move || fuzz(files, rounds / threads, seed * 1000 + n + 1)) }).collect::<Vec<_>>().into_iter().map(|h| h.join().unwrap()).collect());
            println!("{} broken files in {:.0} s: {} read as pictures, {} refused, {} panics, slowest {:.1} ms", sum.iter().map(|s| s.0 + s.1 + s.3).sum::<u64>(), t.elapsed().as_secs_f64(),
                sum.iter().map(|s| s.0).sum::<u64>(), sum.iter().map(|s| s.1).sum::<u64>(), sum.iter().map(|s| s.3).sum::<u64>(), sum.iter().map(|s| s.2).fold(0.0, f64::max));
        }
        _ => eprintln!("cdz read | make | tex | coat | fuzz"),
    }
}

fn fuzz(files: &[Vec<u8>], rounds: u64, seed: u64) -> (u64, u64, f64, u64) {
    let mut r = Rng(seed.wrapping_mul(0x9E3779B97F4A7C15) | 1);
    let (mut ok, mut no, mut slow, mut bad) = (0, 0, 0f64, 0);
    for _ in 0..rounds {
        let f = &files[r.below(files.len())];
        let whole = f.starts_with(b"CDZ1");
        let (w, h, mut n) = if whole { (0, 0, 3) } else { says(f).unwrap() };
        if r.below(4) == 0 { n = 1; }
        let mut d = f.clone();
        let head = d.len().min(700);
        let deep = r.below(64) == 0;
        for _ in 0..1 + r.below(6) {
            let l = d.len(); if l < 4 { break; }
            let at = if r.below(3) > 0 { r.below(head.min(l)) } else { r.below(l) };
            match r.below(9) {
                0 => d[at] ^= 1 << r.below(8),
                1 => d[at] = r.next() as u8,
                2 => d[at] = [0u8, 0xFF, 0x7F, 0x80, 1, 0xFE][r.below(6)],
                3 => d.truncate(at.max(1)),
                4 => { let n = 1 + r.below(40); let e = (at + n).min(l); d.drain(at..e); }
                5 => { let n = 1 + r.below(40); let v: Vec<u8> = (0..n).map(|_| r.next() as u8).collect(); d.splice(at..at, v); }
                6 => { let b = r.below(l); let n = (1 + r.below(200)).min(l - at.max(b)); let c = d[b..b + n].to_vec(); d[at..at + n].copy_from_slice(&c); }
                7 => { let n = (1 + r.below(64)).min(l - at); for x in &mut d[at..at + n] { *x = r.next() as u8; } }
                _ => { let n = (1 + r.below(2000)).min(l - at); for x in &mut d[at..at + n] { *x = 0xFF; } }
            }
        }
        let t = Instant::now();
        let res = std::panic::catch_unwind(|| if whole { match cdz::open(&d) {
            Ok(g) if deep => cdz::textures(&g).is_ok(),
            Ok(g) => cdz::jpeg::read(g.colour.data, g.colour.w, g.colour.w * g.sheets, 3).is_ok() && g.finish.iter().flatten().all(|p| cdz::jpeg::read(p.data, p.w, p.w * g.sheets, 1).is_ok()) && g.film.iter().flatten().all(|p| cdz::jpeg::read(p.data, p.w, p.w * g.sheets, 3).is_ok()),
            Err(_) => false } } else { cdz::jpeg::read(&d, w, h, n).is_ok() });
        let mut ms = t.elapsed().as_secs_f64() * 1e3;
        // slow because of the file, or because the PC was busy? The best of five tells
        if ms > 2.0 && !whole { for _ in 0..5 { let t = Instant::now(); let _ = std::panic::catch_unwind(|| cdz::jpeg::read(&d, w, h, n).is_ok()); ms = ms.min(t.elapsed().as_secs_f64() * 1e3); } slow = slow.max(ms); } else if !whole { slow = slow.max(ms); }
        match res { Ok(true) => ok += 1, Ok(false) => no += 1, Err(_) => { bad += 1; let p = format!("crash_{seed}_{bad}.bin"); let _ = std::fs::write(&p, &d); eprintln!("written to {p}"); if bad > 3 { break; } } }
    }
    (ok, no, slow, bad)
}
