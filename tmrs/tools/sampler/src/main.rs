// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! Flat sampling profiler for a running process (Windows x64).
//!
//!   sampler <pid> <seconds> <file.map> [top_n]
//!
//! Every millisecond it suspends each thread of the target, reads its
//! instruction pointer and resumes it, then attributes the samples to symbols
//! of the linker map (the executable's own code) or to the module they fell in.
//! Threads that are waiting in the kernel show up under ntdll/win32u; what
//! matters is the share of the busy samples.
use std::collections::HashMap;
use std::ffi::c_void;

type Handle = *mut c_void;
#[repr(C)]
struct ThreadEntry32 { size: u32, usage: u32, thread_id: u32, owner_pid: u32, base_pri: i32, delta_pri: i32, flags: u32 }
#[repr(C)]
struct ModuleEntry32W { size: u32, module_id: u32, pid: u32, glbl: u32, proc: u32, base: *mut u8, base_size: u32, hmodule: Handle, name: [u16; 256], path: [u16; 260] }

#[link(name = "kernel32")]
extern "system" {
    fn CreateToolhelp32Snapshot(flags: u32, pid: u32) -> Handle;
    fn Thread32First(snap: Handle, e: *mut ThreadEntry32) -> i32;
    fn Thread32Next(snap: Handle, e: *mut ThreadEntry32) -> i32;
    fn Module32FirstW(snap: Handle, e: *mut ModuleEntry32W) -> i32;
    fn Module32NextW(snap: Handle, e: *mut ModuleEntry32W) -> i32;
    fn OpenThread(access: u32, inherit: i32, tid: u32) -> Handle;
    fn SuspendThread(h: Handle) -> u32;
    fn ResumeThread(h: Handle) -> u32;
    fn GetThreadContext(h: Handle, ctx: *mut u8) -> i32;
    fn CloseHandle(h: Handle) -> i32;
    fn OpenProcess(access: u32, inherit: i32, pid: u32) -> Handle;
    fn ReadProcessMemory(p: Handle, addr: u64, buf: *mut u8, n: usize, got: *mut usize) -> i32;
    fn Sleep(ms: u32);
    fn QueryPerformanceCounter(c: *mut i64) -> i32;
    fn QueryPerformanceFrequency(f: *mut i64) -> i32;
}

#[link(name = "winmm")]
extern "system" { fn timeBeginPeriod(ms: u32) -> u32; }

#[link(name = "dbghelp")]
extern "system" {
    fn SymInitialize(p: Handle, search: *const u8, invade: i32) -> i32;
    fn SymSetOptions(o: u32) -> u32;
    fn StackWalk64(machine: u32, p: Handle, t: Handle, frame: *mut u8, ctx: *mut u8,
                   read: *const c_void, fta: *const c_void, gmb: *const c_void, xlat: *const c_void) -> i32;
    fn SymFunctionTableAccess64(p: Handle, addr: u64) -> *mut c_void;
    fn SymGetModuleBase64(p: Handle, addr: u64) -> u64;
}

/// Real unwind of a suspended thread: the return addresses of the first `want`
/// frames that lie in the executable (so: which of our functions is blocked,
/// and who called it), whatever system DLL frames sit on top.
unsafe fn unwind(hproc: Handle, hthread: Handle, ctx: &mut CtxBuf, exe_lo: u64, exe_hi: u64, want: usize) -> Vec<u64> {
    let mut frame = [0u8; 512];
    let rip = u64::from_le_bytes(ctx.0[0xF8..0x100].try_into().unwrap());
    let rsp = u64::from_le_bytes(ctx.0[0x98..0xA0].try_into().unwrap());
    let rbp = u64::from_le_bytes(ctx.0[0xA0..0xA8].try_into().unwrap());
    frame[0..8].copy_from_slice(&rip.to_le_bytes());   frame[12..16].copy_from_slice(&3u32.to_le_bytes());
    frame[32..40].copy_from_slice(&rbp.to_le_bytes()); frame[44..48].copy_from_slice(&3u32.to_le_bytes());
    frame[48..56].copy_from_slice(&rsp.to_le_bytes()); frame[60..64].copy_from_slice(&3u32.to_le_bytes());
    let mut out = Vec::new();
    for _ in 0..(48 + want * 4) {
        if StackWalk64(0x8664, hproc, hthread, frame.as_mut_ptr(), ctx.0.as_mut_ptr(), std::ptr::null(),
                       SymFunctionTableAccess64 as *const c_void, SymGetModuleBase64 as *const c_void, std::ptr::null()) == 0 { break; }
        let pc = u64::from_le_bytes(frame[0..8].try_into().unwrap());
        if pc == 0 { break; }
        if pc >= exe_lo && pc < exe_hi { out.push(pc); if out.len() >= want { break; } }
    }
    out
}

const TH32CS_SNAPTHREAD: u32 = 4;
const TH32CS_SNAPMODULE: u32 = 8;
const THREAD_ACCESS: u32 = 0x0002 | 0x0008 | 0x0040; // SUSPEND_RESUME | GET_CONTEXT | QUERY_INFORMATION
const CONTEXT_CONTROL_AMD64: u32 = 0x0010_000B; // CONTEXT_FULL: the unwinder needs the integer registers

#[repr(C, align(16))]
struct CtxBuf([u8; 1232]);

fn threads_of(pid: u32) -> Vec<u32> {
    let mut v = Vec::new();
    unsafe {
        let snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        let mut e: ThreadEntry32 = std::mem::zeroed();
        e.size = std::mem::size_of::<ThreadEntry32>() as u32;
        if Thread32First(snap, &mut e) != 0 {
            loop {
                if e.owner_pid == pid { v.push(e.thread_id); }
                if Thread32Next(snap, &mut e) == 0 { break; }
            }
        }
        CloseHandle(snap);
    }
    v
}

fn modules_of(pid: u32) -> Vec<(u64, u64, String)> {
    let mut v = Vec::new();
    unsafe {
        let snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, pid);
        let mut e: ModuleEntry32W = std::mem::zeroed();
        e.size = std::mem::size_of::<ModuleEntry32W>() as u32;
        if Module32FirstW(snap, &mut e) != 0 {
            loop {
                let n = e.name.iter().position(|&c| c == 0).unwrap_or(256);
                v.push((e.base as u64, e.base_size as u64, String::from_utf16_lossy(&e.name[..n])));
                if Module32NextW(snap, &mut e) == 0 { break; }
            }
        }
        CloseHandle(snap);
    }
    v
}

/// (rva, name) sorted by rva, from an lld-link / link.exe map file.
fn load_map(path: &str) -> (u64, Vec<(u64, String)>) {
    let text = String::from_utf8_lossy(&std::fs::read(path).expect("map file")).into_owned();
    let mut pref: u64 = 0x1_4000_0000;
    let mut syms = Vec::new();
    for line in text.lines() {
        if let Some(p) = line.find("Preferred load address is ") {
            pref = u64::from_str_radix(line[p + 26..].trim(), 16).unwrap_or(pref);
            continue;
        }
        let mut it = line.split_whitespace();
        let (Some(a), Some(name), Some(addr)) = (it.next(), it.next(), it.next()) else { continue };
        if a.len() != 13 || a.as_bytes()[4] != b':' || !a.starts_with("0001:") { continue; }
        let Ok(va) = u64::from_str_radix(addr, 16) else { continue };
        if va < pref { continue; }
        syms.push((va - pref, name.to_string()));
    }
    syms.sort();
    (pref, syms)
}

fn main() {
    let a: Vec<String> = std::env::args().collect();
    if a.len() < 4 { eprintln!("usage: sampler <pid> <seconds> <file.map> [top_n]"); std::process::exit(2); }
    let pid: u32 = a[1].parse().unwrap();
    let secs: f64 = a[2].parse().unwrap();
    let top: usize = a.get(4).and_then(|s| s.parse().ok()).unwrap_or(40);
    let (_, syms) = load_map(&a[3]);
    let mods = modules_of(pid);
    let (exe_base, exe_size) = (mods[0].0, mods[0].1);
    let text_end = syms.last().map(|s| s.0 + 0x1000).unwrap_or(exe_size);
    let hproc = unsafe { OpenProcess(0x0010 | 0x0400, 0, pid) }; // VM_READ | QUERY_INFORMATION
    let deep = std::env::var("SAMPLER_UNWIND").map(|v| v != "0").unwrap_or(true);
    // SAMPLER_DEPTH=<n>: frames of ours kept per blocked sample (default 4).
    let depth: usize = std::env::var("SAMPLER_DEPTH").ok().and_then(|v| v.parse().ok()).unwrap_or(4);
    if deep { unsafe { SymSetOptions(0x4 | 0x200000); if SymInitialize(hproc, std::ptr::null(), 1) == 0 { eprintln!("SymInitialize failed: falling back to the stack scan"); } } }
    let mut chains: HashMap<Vec<u64>, u64> = HashMap::new();
    // For a thread sampled outside the executable (waiting in the kernel, or in
    // a system DLL): the first plausible return address into the executable
    // found on its stack, i.e. which of our code is doing the waiting.
    let mut waiters: HashMap<u64, u64> = HashMap::new();
    let mut tl: HashMap<u32, HashMap<(u64, u64), u64>> = HashMap::new(); // tid -> (rip-or-0, wait frame) -> n
    let mut rips: HashMap<u64, u64> = HashMap::new();
    let mut per_thread: HashMap<u32, (u64, u64)> = HashMap::new(); // tid -> (busy, total)
    // SAMPLER_RIPS=<file>: every sample's address inside the executable, as "tid rva count"
    // lines (tools/lineprof.py turns them into source lines through the PDB).
    let mut tid_rips: HashMap<(u32, u64), u64> = HashMap::new();
    // SAMPLER_INCL=<file>: inclusive time. Every sample is unwound in full and each function on
    // the stack is counted once: "tid samples function" lines, most first (what a subsystem
    // costs with everything it calls, which the flat list cannot say).
    let incl_path = std::env::var("SAMPLER_INCL").ok();
    // SAMPLER_TRACE=<file>: every sample on its own line, "ns tid rva kind" (kind b = running in the
    // executable, w = blocked, rva = the first return address into our code), ns on the clock
    // PS3_FTRACE uses (performance counter in ns), so samples can be put inside the frames of a
    // frame trace (tools/spikeprof.py: what the threads did in the long frames only).
    let trace_path = std::env::var("SAMPLER_TRACE").ok();
    let mut trace: Vec<(u64, u32, u64, u8)> = Vec::new();
    // SAMPLER_TRACE_STACK=1: with each traced sample running in the executable, its call stack too
    // (return addresses into the executable, innermost first, up to 32), as "s rva rva ..." on the
    // next line: which caller a long frame's time went to (tools/spikeprof.py --incl).
    let trace_stack = std::env::var("SAMPLER_TRACE_STACK").map(|v| v == "1").unwrap_or(false);
    let mut stacks: Vec<Vec<u64>> = Vec::new();
    let mut qpf: i64 = 1; unsafe { QueryPerformanceFrequency(&mut qpf); }
    let mut incl: HashMap<(u32, usize), u64> = HashMap::new();
    let mut incl_total: HashMap<u32, u64> = HashMap::new();
    unsafe { timeBeginPeriod(1); }
    // SAMPLER_WAIT=<file>: everything loaded, sampling starts when the file appears (the game writes it
    // when something it waits for is late: reading the map takes longer than most such waits last).
    if let Ok(f) = std::env::var("SAMPLER_WAIT") {
        let mut polls = 0u32;
        while !std::path::Path::new(&f).exists() {
            polls += 1;
            if polls % 256 == 0 && threads_of(pid).is_empty() { return; }      // the game has ended
            std::thread::sleep(std::time::Duration::from_millis(2));
        }
    }
    let t0 = std::time::Instant::now();
    let mut rounds = 0u64;
    // SAMPLER_ONLY=tid,tid: sample just these threads (a much higher rate).
    let only: Vec<u32> = std::env::var("SAMPLER_ONLY").ok().map(|v| v.split(',').filter_map(|x| x.trim().parse().ok()).collect()).unwrap_or_default();
    let per_n: usize = std::env::var("SAMPLER_PER").ok().and_then(|v| v.parse().ok()).unwrap_or(6);
    let mut tids = if only.is_empty() { threads_of(pid) } else { only.clone() };
    let mut handles: HashMap<u32, Handle> = HashMap::new();
    while t0.elapsed().as_secs_f64() < secs {
        if rounds % 500 == 0 && only.is_empty() { tids = threads_of(pid); }
        rounds += 1;
        for &tid in &tids {
            let h = *handles.entry(tid).or_insert_with(|| unsafe { OpenThread(THREAD_ACCESS, 0, tid) });
            if h.is_null() { continue; }
            unsafe {
                if SuspendThread(h) == u32::MAX { continue; }
                let mut c = CtxBuf([0; 1232]);
                c.0[0x30..0x34].copy_from_slice(&CONTEXT_CONTROL_AMD64.to_le_bytes());
                let ok = GetThreadContext(h, c.0.as_mut_ptr());
                if ok == 0 { ResumeThread(h); continue; }
                let rip = u64::from_le_bytes(c.0[0xF8..0x100].try_into().unwrap());
                let mut chain: Vec<u64> = Vec::new();
                if incl_path.is_some() {
                    let mut c3 = CtxBuf(c.0);
                    let full = unwind(hproc, h, &mut c3, exe_base, exe_base + exe_size, 160);
                    let mut seen: Vec<usize> = Vec::with_capacity(full.len() + 1);
                    let mut add = |va: u64| { let i = syms.partition_point(|s| s.0 <= va - exe_base); if i > 0 && !seen.contains(&i) { seen.push(i); } };
                    if rip >= exe_base && rip < exe_base + exe_size { add(rip); }
                    for &va in &full { add(va); }
                    for i in seen { *incl.entry((tid, i)).or_insert(0) += 1; }
                    *incl_total.entry(tid).or_insert(0) += 1;
                }
                let mut tstack: Vec<u64> = Vec::new();
                if trace_path.is_some() && trace_stack && rip >= exe_base && rip < exe_base + exe_size {
                    let mut c4 = CtxBuf(c.0);
                    tstack = unwind(hproc, h, &mut c4, exe_base, exe_base + exe_size, 32);
                }
                if deep && !(rip >= exe_base && rip < exe_base + exe_size) {
                    let mut c2 = CtxBuf(c.0);
                    chain = unwind(hproc, h, &mut c2, exe_base, exe_base + exe_size, depth);
                }
                ResumeThread(h);
                let mut now_ns = 0u64;
                if trace_path.is_some() { let mut q: i64 = 0; QueryPerformanceCounter(&mut q); now_ns = (q as f64 * 1e9 / qpf as f64) as u64; }
                if !chain.is_empty() { *chains.entry(chain.clone()).or_insert(0) += 1; }
                *rips.entry(rip).or_insert(0) += 1;
                let e = per_thread.entry(tid).or_insert((0, 0));
                e.1 += 1;
                if rip >= exe_base && rip < exe_base + exe_size { e.0 += 1; *tl.entry(tid).or_default().entry((rip, 0)).or_insert(0) += 1; *tid_rips.entry((tid, rip - exe_base)).or_insert(0) += 1;
                    if trace_path.is_some() { trace.push((now_ns, tid, rip - exe_base, b'b')); stacks.push(tstack.iter().map(|&v| v - exe_base).collect()); } }
                else {
                    let mut first = 1u64;
                    if !chain.is_empty() {
                        first = chain[0];
                        *waiters.entry(chain[0]).or_insert(0) += 1 << 32;
                        if chain.len() > 1 { *waiters.entry(chain[1]).or_insert(0) += 1; }
                    } else {
                    let rsp = u64::from_le_bytes(c.0[0x98..0xA0].try_into().unwrap());
                    let mut stk = [0u8; 8 * 400];
                    let mut got = 0usize;
                    if ReadProcessMemory(hproc, rsp, stk.as_mut_ptr(), stk.len(), &mut got) != 0 {
                        let mut found = 0u32;
                        for q in stk[..got].chunks_exact(8) {
                            let v = u64::from_le_bytes(q.try_into().unwrap());
                            if v >= exe_base + 0x1000 && v < exe_base + text_end {
                                // Two frames: the runtime primitive and its caller.
                                *waiters.entry(v).or_insert(0) += if found == 0 { 1 << 32 } else { 1 };
                                if found == 0 { first = v; }
                                found += 1;
                                if found == 2 { break; }
                            }
                        }
                    }
                    }
                    *tl.entry(tid).or_default().entry((0, first)).or_insert(0) += 1;
                    // a blocked sample is filed under the return address in our code, tagged
                    if first > 1 { *tid_rips.entry((tid, (first - exe_base) | (1u64 << 63))).or_insert(0) += 1; }
                    if trace_path.is_some() { trace.push((now_ns, tid, if first > 1 { first - exe_base } else { 0 }, b'w')); stacks.push(Vec::new()); }
                }
            }
        }
        unsafe { Sleep(1) };
    }
    if let Some(path) = &trace_path {
        let mut out = String::with_capacity(trace.len() * 32);
        for (i, &(ns, tid, rva, k)) in trace.iter().enumerate() {
            out.push_str(&format!("{} {} {:x} {}\n", ns, tid, rva, k as char));
            if trace_stack && !stacks[i].is_empty() {
                out.push('s');
                for v in &stacks[i] { out.push_str(&format!(" {:x}", v)); }
                out.push('\n');
            }
        }
        let _ = std::fs::write(path, out);
    }
    if let Ok(path) = std::env::var("SAMPLER_RIPS") {
        let mut out = String::new();
        for (&(tid, rva), &n) in &tid_rips {
            out.push_str(&format!("{} {:x} {} {}\n", tid, rva & !(1u64 << 63), n, if rva >> 63 != 0 { "w" } else { "b" }));
        }
        let _ = std::fs::write(&path, out);
    }
    if let Some(path) = &incl_path {
        let mut v: Vec<(&(u32, usize), &u64)> = incl.iter().collect();
        v.sort_by(|a, b| a.0 .0.cmp(&b.0 .0).then(b.1.cmp(a.1)));
        let mut out = String::new();
        for (&(tid, i), &n) in v {
            let tot = incl_total.get(&tid).copied().unwrap_or(1).max(1);
            if n * 400 < tot { continue; }                       // under 0.25% of the thread
            out.push_str(&format!("{} {:5.1}% {}\n", tid, 100.0 * n as f64 / tot as f64, syms[i - 1].1));
        }
        let _ = std::fs::write(path, out);
    }
    // Attribute.
    let mut by_sym: HashMap<String, u64> = HashMap::new();
    let mut total = 0u64;
    let mut in_exe = 0u64;
    for (&rip, &n) in &rips {
        total += n;
        let name = if rip >= exe_base && rip < exe_base + exe_size {
            in_exe += n;
            let rva = rip - exe_base;
            match syms.partition_point(|s| s.0 <= rva) {
                0 => "<exe:before first symbol>".to_string(),
                i => syms[i - 1].1.clone(),
            }
        } else {
            match mods.iter().find(|m| rip >= m.0 && rip < m.0 + m.1) {
                Some(m) => format!("[{}]", m.2),
                None => "[unknown module]".to_string(),
            }
        };
        *by_sym.entry(name).or_insert(0) += n;
    }
    let mut v: Vec<_> = by_sym.into_iter().collect();
    v.sort_by(|a, b| b.1.cmp(&a.1));
    println!("{} rounds over {:.1}s, {} thread-samples, {} in the executable's own code ({:.1} busy threads on average)",
             rounds, t0.elapsed().as_secs_f64(), total, in_exe, in_exe as f64 / rounds as f64);
    println!("{:>9} {:>7} {:>7}  symbol", "samples", "%all", "%exe");
    for (name, n) in v.iter().take(top) {
        let is_mod = name.starts_with('[');
        println!("{:>9} {:>6.2}% {:>7}  {}", n, 100.0 * *n as f64 / total as f64,
                 if is_mod { "".to_string() } else { format!("{:.2}%", 100.0 * *n as f64 / in_exe.max(1) as f64) }, name);
    }
    let sym_of = |va: u64| -> String {
        let rva = va - exe_base;
        match syms.partition_point(|s| s.0 <= rva) { 0 => "?".to_string(), i => syms[i - 1].1.clone() }
    };
    let mut w1: HashMap<String, u64> = HashMap::new();
    let mut w2: HashMap<String, u64> = HashMap::new();
    for (&va, &n) in &waiters {
        if n >> 32 != 0 { *w1.entry(sym_of(va)).or_insert(0) += n >> 32; }
        if n & 0xFFFF_FFFF != 0 { *w2.entry(sym_of(va)).or_insert(0) += n & 0xFFFF_FFFF; }
    }
    for (title, m) in [("waiting in (innermost frame of ours on the stack)", w1), ("called from (next frame)", w2)] {
        let mut w: Vec<_> = m.into_iter().collect();
        w.sort_by(|a, b| b.1.cmp(&a.1));
        println!("{}:", title);
        for (name, n) in w.iter().take(top.min(28)) { println!("{:>9} {:>6.2}%  {}", n, 100.0 * *n as f64 / total as f64, name); }
    }
    if !chains.is_empty() {
        let mut cv: Vec<_> = chains.iter().collect();
        cv.sort_by(|a, b| b.1.cmp(a.1));
        println!("blocked call chains (innermost of ours first), share of all thread-samples:");
        for (ch, n) in cv.iter().take(top.min(30)) {
            let names: Vec<String> = ch.iter().map(|&va| sym_of(va)).collect();
            println!("{:>9} {:>6.2}%  {}", n, 100.0 * **n as f64 / total as f64, names.join(" <- "));
        }
    }
    let want: Vec<u32> = a.iter().skip(5).filter_map(|x| x.parse().ok()).collect();
    let mut order: Vec<(u32, u64, u64)> = per_thread.iter().map(|(t, (b, n))| (*t, *b, *n)).collect();
    order.sort_by(|a, b| b.1.cmp(&a.1));
    println!("per thread (busy = running our code; wait = blocked, innermost frame of ours):");
    for (i, (tid, b, n)) in order.iter().enumerate() {
        if i >= 12 && !want.contains(tid) { continue; }
        let mut m: HashMap<String, u64> = HashMap::new();
        for (&(rip, w), &c) in tl.get(tid).into_iter().flatten() {
            let label = if rip != 0 { format!("busy {}", sym_of(rip)) } else if w > 1 { format!("wait {}", sym_of(w)) } else { "wait (no frame of ours)".to_string() };
            *m.entry(label).or_insert(0) += c;
        }
        let mut v: Vec<_> = m.into_iter().collect();
        v.sort_by(|a, b| b.1.cmp(&a.1));
        let parts: Vec<String> = v.iter().take(per_n).map(|(l, c)| format!("{:.1}% {}", 100.0 * *c as f64 / *n as f64, l)).collect();
        println!("  tid {:>6} busy {:>4.1}% | {}", tid, 100.0 * *b as f64 / *n as f64, parts.join(if per_n > 6 { "\n      " } else { " | " }));
    }
    let mut t: Vec<_> = per_thread.into_iter().filter(|(_, (b, _))| *b > 0).collect();
    t.sort_by(|a, b| b.1 .0.cmp(&a.1 .0));
    println!("busiest threads (share of their samples spent in the executable's code):");
    for (tid, (b, n)) in t.iter().take(14) { println!("   tid {:>6}  {:>5.1}%", tid, 100.0 * *b as f64 / *n as f64); }
}
