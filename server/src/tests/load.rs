// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! 2000 players at once, each from a house of his own: do all get in, do the lobby lists fill, how long does everything take? It needs most of the processor, so only on request:
//! `cargo test --release -- --ignored --nocapture`. The server is one in this process, or the one on 127.0.0.1:$CALYPSO_SERVER_PORT.

use super::sockets::{serve, serve_names, Guest, Watch};
use super::*;
use crate::sys::{poll, PollFd, IN as READ};
use std::io::{Read, Write};
use std::sync::{Arc, Barrier};
use std::thread::spawn;

const N: usize = 2000;
const CROWD: usize = 100; // players of one thread
const SECONDS: u64 = 20;
const HOSTS: usize = 200; // so many players have a room: one in ten
const ASKED: usize = 13; // so many of the rooms in his list a looker wants to know the connection to
const EXE: [u8; 32] = [7; 32];
fn pc(i: usize) -> Vec<(u8, [u8; 16])> { (1..=4).map(|k| (k, std::array::from_fn(|j| if j < 4 { (i as u32).to_be_bytes()[j] } else { k }))).collect() }

/// Milliseconds.
#[derive(Default)]
struct Tally { searches: usize, lists: Vec<f64>, listed: Vec<f64>, asked: usize, short: usize, alive: usize }
fn show(what: &str, l: &mut [f64], of: usize) -> f64 {
    l.sort_by(f64::total_cmp);
    let at = |q: f64| l.get((l.len() as f64 * q) as usize).copied().unwrap_or(f64::NAN);
    println!("{what}: {} of {of} ({:.2} %), after {:.1} ms in the middle, {:.1} for 99 of 100, {:.1} at worst", l.len(), 100.0 * l.len() as f64 / of as f64, at(0.5), at(0.99), l.last().unwrap_or(&f64::NAN));
    l.len() as f64 / of as f64
}

#[derive(Clone, Copy)]
enum Act { Beat, Look }

fn crowd(k: usize, port: u16, named: bool, together: Arc<Barrier>, zero: Instant) -> Tally {
    let ms = || zero.elapsed().as_secs_f64() * 1e3;
    let house = |i: usize| Ipv4Addr::new(127, 1 + (i / 250) as u8, 1 + (i % 250) as u8, 1);
    let mut all: Vec<Guest> = (k * CROWD..(k + 1) * CROWD).map(|i| if named { let (g, had) = Guest::with_pc(&pc(i), house(i), port); assert_eq!(had, format!("Name{i}")); g } else { Guest::new(&format!("p{i}x"), house(i), port) }).collect();
    for g in &all { g.s.set_nonblocking(true).unwrap(); g.u.set_nonblocking(true).unwrap(); }
    together.wait();
    let begin = ms() + 500.0;
    // who does what when: everybody beats and probes every 5 s, a host also says what his room is like; in each crowd somebody (no host) opens the list every 200 ms
    let mut plan: Vec<(f64, usize, Act)> = vec![];
    for j in 0..CROWD { for n in 0..SECONDS / 5 { plan.push(((n * 5000) as f64 + (k * CROWD + j) as f64 * 2.5, j, Act::Beat)); } }
    for n in 0..(SECONDS - 5) * 5 { plan.push((5200.0 + (n * 200 + k as u64 * 10) as f64, (n as usize * 11 + 3) % CROWD, Act::Look)); }
    let host = |j: usize| (k * CROWD + j) % (N / HOSTS) == 0;
    plan.sort_by(|a, b| a.0.total_cmp(&b.0));
    let mut t = Tally::default();
    let (mut next, mut looked, mut half, mut b) = (0, vec![(0.0, 0.0, 0); CROWD], vec![vec![]; CROWD], [0u8; 4096]);
    while ms() - begin < SECONDS as f64 * 1e3 + 1500.0 {
        while let Some(&(_, j, act)) = plan.get(next).filter(|p| begin + p.0 <= ms()) {
            next += 1;
            let g = &mut all[j];
            match act {
                Act::Beat => { g.say(HEARTBEAT, &[]); g.send(PROBE, &[0; 4]); if host(j) { g.say(LOBBY_SET, &[j as u8; 300]); } }
                Act::Look => if !host(j) { t.searches += 1; looked[j] = (ms(), 0.0, 0); g.say(LOBBY_LIST, &[]); }
            }
        }
        let mut fds: Vec<PollFd> = all.iter().flat_map(|g| [PollFd::new(&g.s, READ), PollFd::new(&g.u, READ)]).collect();
        poll(&mut fds, 5);
        for (j, g) in all.iter_mut().enumerate() {
            while fds[2 * j + 1].revents != 0 {
                if g.hear().is_none() { break; }
            }
            while fds[2 * j].revents != 0 {
                let Ok(n) = g.s.read(&mut b) else { break };
                if n == 0 { break; }
                half[j].extend(&b[..n]);
                while half[j].len() >= 3 {
                    let n = 3 + u16::from_be_bytes([half[j][1], half[j][2]]) as usize;
                    if half[j].len() < n { break; }
                    let f: Vec<u8> = half[j].drain(..n).collect();
                    if f[0] == LAN_PEER && peer(&f[3..]).asked == 1 { t.listed.push(ms() - looked[j].1); }
                    if f[0] == FILES_ASK && f[3] == 1 { g.files(&f[4..], EXE); }
                    if f[0] != LOBBIES { continue; }
                    let (last, l) = rooms(&f);
                    // he wants to know the connection to those in one of the frames: for that they have to meet. Each looker takes another one: 90 a second who see the list for the first time are more than one host may be asked for
                    let his = looked[j].2 == (k * CROWD + j) % (128 / ASKED) * ASKED;
                    looked[j].2 += l.len();
                    if his { looked[j].1 = ms(); for (ip, _) in l.iter().take(ASKED) { t.asked += 1; g.say(LAN_MEET, &ip.octets()); } }
                    if last { t.lists.push(ms() - looked[j].0); t.short += (looked[j].2 != 128) as usize; }
                }
            }
        }
    }
    for g in &mut all { g.s.set_nonblocking(false).unwrap(); if g.s.write_all(&reply(0x7F, 9, &Out::default())).is_ok() { t.alive += 1; } }
    t
}

#[test]
#[ignore = "takes half a minute and most of the processor"]
fn two_thousand() {
    evening(std::env::var("CALYPSO_SERVER_PORT").ok().and_then(|p| p.parse().ok()).unwrap_or_else(serve), false);
}
/// The same with names and files: 5000 names in the register, everybody is asked what his files are, and all the time somebody comes for the first time and takes a name.
#[test]
#[ignore = "takes half a minute and most of the processor"]
fn two_thousand_with_names() {
    let b = Bans::new("load");
    b.names("on 1000");
    let mut t = b.table();
    t.p.tick(t.now);
    for i in 0..5000 { t.p.names.ask_for(i as u32 + 1, &format!("Name{i}"), &pc(i), ip(&format!("20.{}.{}.1", i / 250, i % 250))); }
    assert!(t.p.names.tick(t.now, 1_767_200_000).iter().all(|o| o.1 == 1));
    let port = serve_names(&b, EXE);
    let newcomers = spawn(move || {
        std::thread::sleep(Duration::from_secs(3));
        let mut l: Vec<f64> = (0..200).map(|i| {
            let (mut g, had) = Guest::with_pc(&pc(10_000 + i), Ipv4Addr::new(127, 40, 1, 1 + (i % 50) as u8), port);
            assert_eq!(had, "");
            g.say(NAME_ASK, &Out::default().u8(1).name(&format!("New{i}")).0);
            let t = Instant::now();
            let mut b = [0u8; 21];
            loop { g.s.read_exact(&mut b[..3]).unwrap(); let n = u16::from_be_bytes([b[1], b[2]]) as usize; g.s.read_exact(&mut b[3..3 + n]).unwrap(); if b[0] == NAME_SAYS { break; } }
            assert_eq!((b[3], text(&b[5..])), (1, format!("New{i}")));
            t.elapsed().as_secs_f64() * 1e3
        }).collect();
        show("new names", &mut l, 200);
    });
    evening(port, true);        // 1900 of them: the server is full with 2000
    newcomers.join().unwrap();
    println!("the register has {} KB", b.text("names").len() / 1024);
}
fn evening(port: u16, named: bool) {
    let n = if named { N - CROWD } else { N };
    let (zero, together, w) = (Instant::now(), Arc::new(Barrier::new(n / CROWD + 1)), Watch::new());
    let threads: Vec<_> = (0..n / CROWD).map(|k| { let b = together.clone(); spawn(move || crowd(k, port, named, b, zero)) }).collect();
    together.wait();
    let here = zero.elapsed().as_secs_f64();
    println!("{n} players are in after {here:.1} s");
    let mut all = Tally::default();
    for t in threads {
        let t = t.join().unwrap();
        (all.searches, all.asked, all.short, all.alive) = (all.searches + t.searches, all.asked + t.asked, all.short + t.short, all.alive + t.alive);
        all.lists.extend(t.lists);
        all.listed.extend(t.listed);
    }
    let lists = show("whole lists", &mut all.lists, all.searches);
    let listed = show("meetings with the hosts in them", &mut all.listed, all.asked);
    println!("{} lists were not complete; {} of {n} are still there", all.short, all.alive);
    let late = w.late();
    println!("a thread of these players waited up to {late} ms for its turn");
    assert!(here < 20.0 && all.alive == n && all.short == 0 && lists > 0.99 && listed > 0.98, "{}", if late > 300 { "this PC had no time for it, so that says nothing: again when it is quiet" } else { "" });
}
