// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! The engine's side of the game file, made while WE build the engine (twistedmetal/CMakeLists.txt, TM_GAME_FILE). Nobody keeps names by hand:
//! `needs` finds what the engine calls in the game's code, and stops our build when something of the engine that runs before main() would call into it;
//! `face` writes the C file with one door per function (a jump through a slot that the loader fills) and with the engine's own names the file asks for.
use crate::{coff, coff::*, end, gamefile::GameFile, list, read};
use std::collections::{HashMap, HashSet};

fn load(files: &[String]) -> Vec<(String, Vec<u8>)> { list(files).into_iter().map(|f| { let d = read(&f); (f, d) }).collect() }

/// needs <out.txt> <engine's objects and archives> -- <the game's>
pub fn cmd_needs(a: &[String]) {
    let cut = a.iter().position(|x| x == "--").unwrap_or_else(|| end(7, "needs: no --"));
    let (e, g) = (load(&a[1..cut]), load(&a[cut + 1..]));
    let (eng, game) = (coff::objects(&e, &|_| true), coff::objects(&g, &crate::game_member)); let (have, his) = (coff::names(&eng), coff::names(&game));
    let mut want: HashSet<&str> = HashSet::new();
    for o in &eng { for y in o.syms.iter().flatten() { if y.sec == 0 && y.class == 2 && y.value == 0 && !have.contains_key(y.name) && his.contains_key(y.name) { want.insert(y.name); } } }
    // what runs before main(): the places in .CRT$XC* lead to it. Everything named there is followed, whether called or only mentioned
    let mut todo: Vec<(u32, u32)> = Vec::new(); let mut from: HashMap<(u32, u32), Option<(u32, u32)>> = HashMap::new(); let mut bad = Vec::new();
    for (k, o) in eng.iter().enumerate() { for (n, s) in o.secs.iter().enumerate() { if s.name.starts_with(".CRT$X") { todo.push((k as u32, n as u32)); from.insert((k as u32, n as u32), None); } } }
    while let Some(x) = todo.pop() {
        let o = &eng[x.0 as usize];
        for r in o.secs[x.1 as usize].relocs() {
            let Some(y) = o.syms[r.sym as usize] else { continue };
            let t = if y.sec > 0 { (x.0, y.sec as u32 - 1) } else if let Some(&(q, i)) = have.get(y.name) { (q, eng[q as usize].syms[i as usize].unwrap().sec as u32 - 1) } else {
                if want.contains(y.name) && !DATA.contains(&y.name) { let mut way = vec![y.name.to_string()]; let mut c = Some(x); while let Some(z) = c { way.push(format!("{} {}", eng[z.0 as usize].name, named(&eng, z))); c = from[&z]; } bad.push(way.join("\n    from ")); }
                continue };
            if t.1 != u32::MAX && !from.contains_key(&t) { from.insert(t, Some(x)); todo.push(t); }
        }
    }
    if !bad.is_empty() { end(7, &format!("code that runs before main() reaches the game's code, which is not there yet:\n  {}", bad.join("\n  "))) }
    let mut v: Vec<&str> = want.into_iter().collect(); v.sort(); write(&a[0], &(v.join("\n") + "\n")); println!("{}: the engine asks for {} names of the game's code; {} places that run before main() looked at", a[0], v.len(), from.len());
}
/// Tables of the file that the engine reads: handed in by the loader (ppu_set_function_table), so a pointer to the empty one is no call.
const DATA: [&str; 3] = ["function_table", "function_table_count", "function_table_sv"];
fn named<'a>(o: &[Obj<'a>], x: (u32, u32)) -> &'a str { o[x.0 as usize].syms.iter().flatten().find(|y| y.sec as u32 == x.1 + 1 && y.class == 2).map_or(o[x.0 as usize].secs[x.1 as usize].name, |y| y.name) }
fn write(p: &str, s: &str) { if std::fs::read_to_string(p).map_or(true, |x| x != s) { std::fs::write(p, s).unwrap_or_else(|e| end(4, &format!("{p}: {e}"))) } }

/// face <file.dat> <out.c>
pub fn cmd_face(a: &[String]) {
    let g = GameFile::read(&read(&a[0])).unwrap_or_else(|e| end(7, &format!("{} {e}", a[0]))); let code = g.parts[0].0..g.parts[0].0 + g.parts[0].1;
    let mut s = String::from("/* Written by `maker face` while the engine is built: the doors into the game file, and what the file gets from the engine (src/tm_gamefile.h). */\n#include \"tm_gamefile.h\"\n__asm__(\n\".intel_syntax noprefix\\n.text\\n\"\n");
    let doors: Vec<&str> = g.exports.iter().filter(|e| code.contains(&e.0)).map(|e| e.1.as_str()).collect(); let data: Vec<&str> = g.exports.iter().filter(|e| !code.contains(&e.0)).map(|e| e.1.as_str()).collect();
    for (i, n) in doors.iter().enumerate() { s += &format!("\".globl \\\"{n}\\\"\\n.p2align 4\\n\\\"{n}\\\":\\n jmp qword ptr [rip + tm_door_slot + {}]\\n\"\n", 8 * i); }
    // until the file is loaded each slot leads here: the number of the door, then the message
    s += "\".p2align 4\\ntm_door_early:\\n\"\n"; for i in 0..doors.len() { s += &format!("\"tm_door_early_{i}: mov ecx, {i}\\n jmp tm_door_closed\\n\"\n"); }
    s += "\".data\\n.p2align 3\\n.globl tm_door_slot\\ntm_door_slot:\\n\"\n"; for i in 0..doors.len() { s += &format!("\" .quad tm_door_early_{i}\\n\"\n"); }
    s += "\".section .rdata,\\\"dr\\\"\\n.p2align 3\\n\"\n"; for n in &data { s += &format!("\".globl \\\"{n}\\\"\\n\\\"{n}\\\":\\n .zero 32\\n\"\n"); }
    s += "\".globl tm_face_at\\ntm_face_at:\\n\"\n"; // Rust's own library is not in the engine: the one thing the game's code asks of it is to stop after a panic
    for i in &g.imports { s += &format!("\" .quad \\\"{}\\\"\\n\"\n", if i.0.starts_with("_R") { "tm_rust_panic" } else { &i.0 }); }
    s += "\".text\\n\");\nextern void* tm_door_slot[]; extern const void* const tm_face_at[];\nstatic const char* const doors[] = {\n"; for n in &doors { s += &format!("\"{n}\",\n"); }
    s += "};\nstatic const char* const outside[] = {\n"; for i in &g.imports { s += &format!("\"{}\",\n", i.0); }
    s += &format!("}};\nstatic const tm_gameface face = {{ \"{}\", {}, {}, doors, tm_door_slot, outside, tm_face_at }};\nconst tm_gameface* const g_tm_gameface = &face;\n", g.id, doors.len(), g.imports.len());
    write(&a[1], &s); println!("{}: id {}, {} doors, {} tables, {} names of the engine", a[1], g.id, doors.len(), data.len(), g.imports.len());
}
