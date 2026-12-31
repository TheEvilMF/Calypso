// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! maker: makes the game's code on this PC. The launcher starts it, hidden; see our notes 2.1 for how helpers talk:
//! lines `<phase> <done> <total> [text]` on stdout, end codes 0 all, 1 some could not be made, 2 the game's files are not complete, 3 this PC cannot,
//! 4 no room, 5 no memory, 6 a file was taken away or blocked, 7 our own parts do not fit together.
mod coff;
mod face;
mod gamefile;
mod link;
mod rustc;
mod win;

pub fn end(code: i32, why: &str) -> ! { eprintln!("maker: {why}"); std::process::exit(code) }
pub fn read(p: &str) -> Vec<u8> { std::fs::read(p).unwrap_or_else(|e| end(6, &format!("{p}: {e}"))) }

/// A list of files: names, and `@file` for a file with one name a line (Windows' command lines are short).
pub fn list(a: &[String]) -> Vec<String> {
    a.iter().flat_map(|x| match x.strip_prefix('@') { Some(f) => String::from_utf8_lossy(&read(f)).lines().map(|l| l.trim().trim_matches('"').to_string()).filter(|l| !l.is_empty()).collect(), None => vec![x.clone()] }).collect()
}

fn main() {
    if rustc::wanted() { rustc::run() }
    let a: Vec<String> = std::env::args().skip(1).collect();
    match a.first().map(|s| s.as_str()) {
        Some("link") => cmd_link(&a[1..]),
        Some("verify") => cmd_verify(&a[1..]),
        Some("needs") => face::cmd_needs(&a[1..]),
        Some("face") => face::cmd_face(&a[1..]),
        _ => end(7, "link <out.dat> [--id text] [--roots file] <objects, archives, @list>... | verify <file.dat> [id] | needs <out.txt> <engine's objects> -- <the game's> | face <file.dat> <out.c>"),
    }
}

/// The members of cargo's archive that are game code; std, and what belongs to the engine (tm_native), stay out.
pub fn game_member(n: &str) -> bool { (n.starts_with("ppu_") && n.as_bytes().get(4).map_or(false, |c| c.is_ascii_digit())) || ["tm_ppu-", "ppu_rt-", "core-", "compiler_builtins-"].iter().any(|p| n.starts_with(p)) }

fn cmd_link(a: &[String]) {
    let t = std::time::Instant::now(); let (mut id, mut roots, mut files, mut out) = (String::new(), Vec::new(), Vec::new(), String::new()); let mut i = 0;
    while i < a.len() { match a[i].as_str() { "--id" => { id = a[i + 1].clone(); i += 1 } "--roots" => { roots = list(&[format!("@{}", a[i + 1])]); i += 1 } x if out.is_empty() => out = x.into(), x => files.push(x.to_string()) } i += 1; }
    let data: Vec<(String, Vec<u8>)> = list(&files).into_iter().map(|f| { let d = read(&f); (f, d) }).collect();
    let objs = coff::objects(&data, &game_member); let n: usize = objs.iter().map(|o| o.secs.len()).sum(); let t1 = t.elapsed();
    let mut r = link::link(&objs, &roots, "").unwrap_or_else(|e| end(7, &e)); let g = &mut r.file;
    // without a given id the file's own content is it
    if id.is_empty() { id = win::hex(&win::sha256_wide(&g.bytes()[64..]))[..16].to_string(); } g.id = id;
    let b = g.bytes(); std::fs::write(&out, &b).unwrap_or_else(|e| end(4, &format!("{out}: {e}")));
    let mb = |n: usize| n as f64 / 1e6;
    println!("{out}: id {}, {:.1} MB in {:.1} s (reading {:.1}); {} objects, {} of {n} sections; code {:.1} (often used {:.1}), constants {:.1}, unwind {:.2}, data {:.2} MB; {} names offered, {} needed at {} places, {} addresses inside, {} functions of {} programs named",
        g.id, mb(b.len()), t.elapsed().as_secs_f64(), t1.as_secs_f64(), objs.len(), r.live, mb(g.parts[0].2.len()), mb(r.hot), mb(g.parts[1].2.len()), mb(g.parts[2].2.len()), mb(g.parts[3].1 as usize),
        g.exports.len(), g.imports.len(), g.imports.iter().map(|i| i.1.len() + i.2.len()).sum::<usize>(), g.fix.len(), g.names.len(), g.progs.len());
    for (n, x, y) in &g.imports { println!("  {n} {} {}", x.len(), y.len()); }
}

fn cmd_verify(a: &[String]) {
    let g = gamefile::GameFile::read(&read(&a[0])).unwrap_or_else(|e| end(1, &format!("{} {e}", a[0])));
    if let Some(id) = a.get(1).filter(|x| !x.starts_with("--")) { if *id != g.id { end(1, &format!("{} is {} and not {id}", a[0], g.id)) } }
    // every row of the function table leads into the code or to a name of the engine
    let find = |n: &str| g.exports.iter().find(|e| e.1 == n).map(|e| e.0);
    let (Some(t), Some(c)) = (find("function_table"), find("function_table_count")) else { end(1, "no function table") };
    let n = g.at(c, 8).map_or(0, |b| coff::u64at(b, 0)) as u32; let code = g.parts[0].0..g.parts[0].0 + g.parts[0].1; let mut away = 0;
    let engine: std::collections::HashSet<u32> = g.imports.iter().flat_map(|i| i.2.iter().copied()).collect();
    for i in 0..n { let at = t + 24 * i; let Some(row) = g.at(at, 24) else { end(1, "the function table is cut off") };
        if engine.contains(&(at + 8)) { away += 1; } else if !code.contains(&(coff::u64at(row, 8) as u32)) { end(1, &format!("function {:08X} leads nowhere", coff::u64at(row, 0))) } }
    println!("{}: id {}, {n} functions, {away} of them in the engine; {} SPU programs", a[0], g.id, g.progs.len());
    if std::env::args().any(|x| x == "--names") { for (r, k) in &g.names { println!("{r:08x} {}", gamefile::name_of(*k, &g.progs)); } }
}
