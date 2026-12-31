// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! The linker: objects in, one data file out (gamefile.rs). It takes what can be reached from the names the engine asks for, leaves out the rest, and orders the
//! code as Microsoft's and LLVM's linkers do: often used, normal, hardly ever used (the compiler sorts by the profile: .text$hot, .text, .text$unlikely).
use crate::coff::*;
use crate::gamefile::GameFile;
use std::collections::HashMap;

const NONE: u32 = u32::MAX;
#[derive(Clone, Copy, PartialEq, Eq, Hash)]
struct At { obj: u32, sec: u32 }

pub struct Out { pub file: GameFile, pub live: usize, pub hot: usize }

/// `roots`: names the engine asks for; one that is nowhere is an error. `_lifted` functions (the originals of what our code replaces) are always offered.
pub fn link(objs: &[Obj], roots: &[String], id: &str) -> Result<Out, String> {
    let defs = names(objs);
    let mut want: Vec<String> = defs.keys().filter(|n| n.starts_with("?func_") && n.ends_with("_lifted@@YAXPEAUppu_context@@@Z")).map(|n| n.to_string()).collect();
    want.extend(roots.iter().cloned()); want.sort(); want.dedup();
    if let Some(n) = want.iter().find(|n| !defs.contains_key(n.as_str())) { return Err(format!("the engine asks for {n}, and the game's code does not have it")); }

    // where a symbol leads: a section and a place in it, a number without a place, or a name from outside
    enum To<'a> { Place(At, u32), Number(u32), Outside(&'a str) }
    let mut leader: HashMap<&str, At> = HashMap::new();            // of each repeated section (COMDAT) the first copy that is reached
    fn to<'a>(objs: &'a [Obj<'a>], defs: &HashMap<&str, (u32, u32)>, mut o: u32, mut i: u32) -> To<'a> {
        for _ in 0..8 {
            let s = objs[o as usize].syms[i as usize].unwrap();
            if s.sec > 0 { return To::Place(At { obj: o, sec: s.sec as u32 - 1 }, s.value); }
            if s.sec < 0 { return To::Number(s.value); }
            match defs.get(s.name) { Some(&d) if d != (o, i) => (o, i) = d, _ if s.class == 105 => i = s.weak, _ => return To::Outside(s.name) }
        }
        To::Outside("?")
    }

    // 1. what is needed
    let mut place: Vec<Vec<u32>> = objs.iter().map(|o| vec![NONE; o.secs.len()]).collect();     // NONE: not needed; else its number in `live`
    let mut live: Vec<At> = Vec::new(); let mut todo: Vec<At> = Vec::new();
    // unwind entries belong to the function they describe
    let mut unwind: HashMap<At, Vec<(At, u32)>> = HashMap::new();
    for (k, o) in objs.iter().enumerate() {
        for (n, s) in o.secs.iter().enumerate() {
            if !s.name.starts_with(".pdata") { continue; }
            for r in s.relocs() { if r.at % 12 == 0 { if let To::Place(a, _) = to(objs, &defs, k as u32, r.sym) { unwind.entry(a).or_default().push((At { obj: k as u32, sec: n as u32 }, r.at)); } } }
        }
    }
    let mut entries: Vec<(At, u32)> = Vec::new();
    macro_rules! reach { ($a:expr) => {{ let mut a: At = $a; let s = &objs[a.obj as usize].secs[a.sec as usize];
        if let Some(y) = s.key { a = *leader.entry(objs[a.obj as usize].syms[y as usize].unwrap().name).or_insert(a); }
        let p = &mut place[a.obj as usize][a.sec as usize]; if *p == NONE { *p = 0; todo.push(a); } }} }
    for n in &want { let (o, i) = defs[n.as_str()]; if let To::Place(a, _) = to(objs, &defs, o, i) { reach!(a); } else { return Err(format!("{n} has no place")); } }
    let mut head = 0;
    while head < todo.len() {
        let a = todo[head]; head += 1; live.push(a);
        for r in objs[a.obj as usize].secs[a.sec as usize].relocs() { if let To::Place(t, _) = to(objs, &defs, a.obj, r.sym) { reach!(t); } }
        for &(p, at) in unwind.get(&a).map_or(&[][..], |v| v) {
            entries.push((p, at));
            for r in objs[p.obj as usize].secs[p.sec as usize].relocs() { if r.at == at + 8 { if let To::Place(t, _) = to(objs, &defs, p.obj, r.sym) { reach!(t); } } }
        }
    }

    // 2. order and places; the compiler left notes on who calls whom how often (only where there is a speed profile)
    let mut calls: Vec<(At, At, u64)> = Vec::new();
    for (k, o) in objs.iter().enumerate() {
        for s in &o.secs {
            if s.name != ".llvm.call-graph-profile" { continue; }
            for e in s.raw.chunks_exact(16) {
                let mut end = [None; 2];
                for j in 0..2 { let i = u32at(e, 4 * j); if o.syms.get(i as usize).map_or(false, |y| y.is_some()) { if let To::Place(a, _) = to(objs, &defs, k as u32, i) {
                    let a = match objs[a.obj as usize].secs[a.sec as usize].key { Some(y) => *leader.get(objs[a.obj as usize].syms[y as usize].unwrap().name).unwrap_or(&a), None => a };
                    if place[a.obj as usize][a.sec as usize] != NONE { end[j] = Some(a); } } } }
                if let [Some(a), Some(b)] = end { calls.push((a, b, u64at(e, 8))); }
            }
        }
    }
    let chain = call_order(&calls, &|a| objs[a.obj as usize].secs[a.sec as usize].size as u64);
    let part = |s: &Sec| if s.flags & CODE != 0 { 0 } else if s.flags & WRITE != 0 { 3 } else { 1 };
    let rank = |s: &Sec| -> u32 { match s.name.split_once('$') { Some((_, "hot")) => 0, Some((_, "unlikely")) => 2, Some((_, "startup")) => 3, _ => 1 } };
    live.sort_by_key(|a| { let s = &objs[a.obj as usize].secs[a.sec as usize]; (part(s), if s.flags & UNINIT != 0 { 9 } else { rank(s) }, chain.get(a).copied().unwrap_or(0), a.obj, a.sec) });
    let mut img: [Vec<u8>; 4] = Default::default(); let mut off = vec![0u32; live.len()]; let mut bss = 0usize; let mut hot = 0;
    for (k, a) in live.iter().enumerate() {
        let s = &objs[a.obj as usize].secs[a.sec as usize]; let t = part(s); let al = 1usize << (((s.flags >> 20) & 15).max(1) - 1);
        place[a.obj as usize][a.sec as usize] = k as u32;
        if s.flags & UNINIT != 0 { if bss == 0 { bss = img[3].len(); } bss = (bss + al - 1) & !(al - 1); off[k] = bss as u32; bss += s.size as usize; continue; }
        let b = &mut img[t]; let n = (b.len() + al - 1) & !(al - 1); b.resize(n, if t == 0 { 0xcc } else { 0 }); off[k] = n as u32; b.extend_from_slice(s.raw);
        if t == 0 && rank(s) == 0 { hot = b.len(); }
    }
    img[2] = vec![0; 12 * entries.len()];
    let mut rva = [0u32; 4]; let mut at = 4096usize; let size3 = bss.max(img[3].len());
    for t in 0..4 { rva[t] = at as u32; at = (at + if t == 3 { size3 } else { img[t].len() } + 4095) & !4095; }
    let image = at as u32;
    let whereis = |a: At| -> u32 {
        let mut a = a; let s = &objs[a.obj as usize].secs[a.sec as usize]; if let Some(y) = s.key { a = leader[objs[a.obj as usize].syms[y as usize].unwrap().name]; }
        let k = place[a.obj as usize][a.sec as usize]; debug_assert!(k != NONE); let s = &objs[a.obj as usize].secs[a.sec as usize]; rva[part(s)] + off[k as usize]
    };

    // 3. addresses
    let mut fix = Vec::new(); let mut outside: HashMap<&str, (Vec<u32>, Vec<u32>)> = HashMap::new();
    for (k, a) in live.iter().enumerate() {
        let o = &objs[a.obj as usize]; let s = &o.secs[a.sec as usize]; if s.flags & UNINIT != 0 { continue; }
        let t = part(s); let base = rva[t]; let b = &mut img[t];
        for r in s.relocs() {
            let q = (off[k] + r.at) as usize; let here = base + q as u32;
            let (v, out) = match to(objs, &defs, a.obj, r.sym) { To::Place(x, n) => (whereis(x).wrapping_add(n), None), To::Number(n) => (n, None), To::Outside(n) => (0, Some(n)) };
            match r.kind {
                1 => { let x = u64at(b, q).wrapping_add(v as u64); b[q..q + 8].copy_from_slice(&x.to_le_bytes()); match out { Some(n) => outside.entry(n).or_default().1.push(here), None => fix.push(here) } }
                3 if out.is_none() => { let x = u32at(b, q).wrapping_add(v); b[q..q + 4].copy_from_slice(&x.to_le_bytes()); }
                4..=9 => { let x = u32at(b, q).wrapping_add(v).wrapping_sub(here + r.kind as u32); b[q..q + 4].copy_from_slice(&x.to_le_bytes()); if let Some(n) = out { outside.entry(n).or_default().0.push(here); } }
                x => return Err(format!("{}: {} has an address of kind {x} ({})", o.name, s.name, out.or(o.syms[r.sym as usize].map(|y| y.name)).unwrap_or("?"))),
            }
        }
    }
    let mut pd: Vec<[u32; 3]> = Vec::with_capacity(entries.len());
    for &(p, at) in &entries {
        let s = &objs[p.obj as usize].secs[p.sec as usize]; let mut e = [0u32; 3];
        for j in 0..3 { e[j] = u32at(s.raw, at as usize + 4 * j); }
        for r in s.relocs() { if r.at >= at && r.at < at + 12 { if let To::Place(x, n) = to(objs, &defs, p.obj, r.sym) { let w = whereis(x); let j = ((r.at - at) / 4) as usize; e[j] = e[j].wrapping_add(w + n); } } }
        pd.push(e);
    }
    pd.sort(); pd.dedup(); img[2] = pd.iter().flatten().flat_map(|x| x.to_le_bytes()).collect();

    // 4. names: what is offered, what is needed, and which function lies where (crash reports)
    let mut progs: Vec<String> = Vec::new(); let mut names: Vec<(u32, u32)> = Vec::new();
    for (k, o) in objs.iter().enumerate() {
        for y in o.syms.iter().flatten() {
            if y.sec <= 0 || !matches!(y.class, 2 | 3) { continue; }
            let p = place[k][y.sec as usize - 1]; let s = &o.secs[y.sec as usize - 1]; if p == NONE || s.flags & CODE == 0 || live.get(p as usize) != Some(&At { obj: k as u32, sec: y.sec as u32 - 1 }) { continue; }
            if let Some(n) = number(y.name, &mut progs) { names.push((rva[0] + off[p as usize] + y.value, n)); }
        }
    }
    names.sort(); names.dedup_by_key(|x| x.0);
    let mut imports: Vec<(String, Vec<u32>, Vec<u32>)> = outside.into_iter().map(|(n, (a, b))| (n.to_string(), a, b)).collect(); imports.sort();
    let mut exports = Vec::new();
    for n in &want { let (o, i) = defs[n.as_str()]; if let To::Place(a, v) = to(objs, &defs, o, i) { exports.push((whereis(a) + v, n.clone())); } }
    fix.sort();
    let sizes = [img[0].len(), img[1].len(), img[2].len(), size3]; let mut parts = Vec::new();
    for (t, b) in img.into_iter().enumerate() { parts.push((rva[t], sizes[t] as u32, b)); }
    let pdata = (rva[2], sizes[2] as u32);
    Ok(Out { live: live.len(), hot, file: GameFile { id: id.into(), image, exports, imports, progs, fix, names, pdata, parts } })
}

/// Callers beside those they call most (Call-Chain Clustering, as LLVM's linker orders a program that was built with a speed profile): each section's number, from 1.
fn call_order(calls: &[(At, At, u64)], size: &dyn Fn(At) -> u64) -> HashMap<At, u32> {
    struct C { next: usize, prev: usize, size: u64, weight: u64, first: u64, best: Option<(usize, u64)> }
    let dense = |c: &C| if c.size == 0 { 0.0 } else { c.weight as f64 / c.size as f64 };
    let (mut num, mut secs, mut cs): (HashMap<At, usize>, Vec<At>, Vec<C>) = Default::default();
    let mut sum: Vec<(At, At, u64)> = Vec::new(); let mut at: HashMap<(At, At), usize> = HashMap::new();
    for &(a, b, w) in calls { match at.entry((a, b)) { std::collections::hash_map::Entry::Occupied(e) => sum[*e.get()].2 += w, std::collections::hash_map::Entry::Vacant(e) => { e.insert(sum.len()); sum.push((a, b, w)); } } }
    for &(a, b, w) in &sum {
        let mut node = |x: At| *num.entry(x).or_insert_with(|| { let i = cs.len(); secs.push(x); cs.push(C { next: i, prev: i, size: size(x), weight: 0, first: 0, best: None }); i });
        let (f, t) = (node(a), node(b)); cs[t].weight += w;
        if f != t && cs[t].best.map_or(true, |x| x.1 < w) { cs[t].best = Some((f, w)); }
    }
    for c in &mut cs { c.first = c.weight; }
    let mut sorted: Vec<usize> = (0..cs.len()).collect(); sorted.sort_by(|&a, &b| dense(&cs[b]).total_cmp(&dense(&cs[a])));
    let mut lead: Vec<usize> = (0..cs.len()).collect();
    for l in sorted {
        let Some((from, w)) = cs[l].best else { continue }; if w * 10 <= cs[l].first { continue; }
        let mut p = from; while lead[p] != p { lead[p] = lead[lead[p]]; p = lead[p]; }
        if p == l || cs[l].size + cs[p].size > 1 << 20 { continue; }
        if (cs[p].weight + cs[l].weight) as f64 / ((cs[p].size + cs[l].size) as f64) < dense(&cs[p]) / 8.0 { continue; }
        lead[l] = p;
        let (tail1, tail2) = (cs[p].prev, cs[l].prev); cs[p].prev = tail2; cs[tail2].next = p; cs[l].prev = tail1; cs[tail1].next = l;
        cs[p].size += cs[l].size; cs[p].weight += cs[l].weight; cs[l].size = 0; cs[l].weight = 0;
    }
    let mut left: Vec<usize> = (0..cs.len()).filter(|&i| lead[i] == i).collect(); left.sort_by(|&a, &b| dense(&cs[b]).total_cmp(&dense(&cs[a])));
    let mut order = HashMap::new(); let mut n = 0;
    for l in left { let mut i = l; loop { n += 1; order.insert(secs[i], n); i = cs[i].next; if i == l { break; } } }
    order
}

/// A function's number for crash reports (gamefile::name_of), from its name in the object.
fn number(n: &str, progs: &mut Vec<String>) -> Option<u32> {
    let hex = |s: &str| -> Option<u32> { if s.len() >= 8 { u32::from_str_radix(&s[..8], 16).ok() } else { None } };
    if let Some(r) = n.strip_prefix("?func_") { return Some(hex(r)? | if r[8..].starts_with("_lifted") { 3 << 28 } else { 0 }); }
    if let Some(r) = n.strip_prefix("func_") { return hex(r); }
    if let Some(r) = n.strip_prefix("rf_") { return Some(hex(r)? | 1 << 28); }
    if let Some(r) = n.strip_prefix("sv_") { return Some(hex(r)? | 2 << 28); }
    // an SPU program's function: <program>_spu_func_<address>, <program>_region_<address>...
    for (i, _) in n.match_indices('_') {
        let r = &n[i..]; let a = r.strip_prefix("_spu_func_").or_else(|| r.strip_prefix("_region_")); let Some(a) = a else { continue };
        let k = a.find(|c: char| c.is_ascii_hexdigit() && !c.is_ascii_lowercase()).unwrap_or(0); let e = a[k..].find(|c: char| !c.is_ascii_hexdigit()).map_or(a.len(), |x| k + x);
        let v = u32::from_str_radix(&a[k..e], 16).ok()?; let p = &n[..i];
        let j = progs.iter().position(|x| x == p).unwrap_or_else(|| { progs.push(p.to_string()); progs.len() - 1 });
        return Some(1 << 31 | (j as u32) << 20 | v & 0xfffff);
    }
    None
}
