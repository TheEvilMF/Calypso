// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! The frame rate: what the places of `twistedmetal/tools/rate_places.txt` call. The same functions stand in
//! `twistedmetal/src/tm_rate.h`, where they are explained; `twistedmetal/tests/rate` holds the two against each other.
use crate::PpuVr;
use core::sync::atomic::{AtomicU32, AtomicU64, Ordering::Relaxed};

/// `tm_rate_state` of tm_rate.h: doubles as their bits, for relaxed loads.
#[repr(C)]
pub struct Rate {
    k: AtomicU64,
    ratio: AtomicU64,
    half: AtomicU64,
    since: AtomicU64,
    tick: AtomicU32,
    behind: AtomicU32,
    uneven: AtomicU32,
}

extern "C" {
    static tm_rate_now: Rate;
    pub fn tm_rate_clock(seconds: f64, places: u32) -> f64;
    pub fn tm_rate_sum(old: f64, step: f64) -> f64;
    pub fn tm_rate_ms(ms: f64, cut: u32, which: u32) -> u32;
    pub fn tm_rate_moment(at: f64, old: u32) -> f64;
    pub fn tm_rate_again(seconds: f64, old: u32) -> f64;
    pub fn tm_rate_later(due: u64, now: u32) -> u64;
    fn tm_rate_is_due(due: u32) -> u32;
    pub fn tm_rate_turn(share: f64, wish: f64, car: u32) -> f64;
    pub fn tm_rate_blow(speed: f64, enough: f64, who: u32) -> f64;
    pub fn tm_rate_path(path: u32, shot: u32);
    pub fn tm_rate_files();
    pub fn tm_rate_files_wait(state: u32) -> u32;
    pub fn tm_rate_listed(count: u64, list: u32) -> u64;
    pub fn tm_rate_ground(x: f64, car: u32, up: f64, normal: *const PpuVr) -> f64;
}

#[inline(always)]
fn get(x: &AtomicU64) -> f64 { f64::from_bits(x.load(Relaxed)) }
#[inline(always)]
fn k() -> f64 { unsafe { get(&tm_rate_now.k) } }
#[inline(always)]
fn single(x: f64) -> f64 { x as f32 as f64 }
// The two with a power in them: one body for all the places that use them.
#[inline(always)]
fn pow(x: f64, k: f64) -> f64 { unsafe { crate::pow(x, k) } }
#[inline(never)]
fn kept(x: f64, k: f64) -> f64 { if x > 0.0 { single(pow(x, k)) } else { x } }
#[inline(never)]
fn mixed(x: f64, k: f64) -> f64 { if x > 0.0 && x < 1.0 { single(1.0 - pow(1.0 - x, k)) } else { x } }

#[inline(always)]
pub fn tm_rate_on() -> i32 { (k() != 1.0) as i32 }
#[inline(always)]
pub fn tm_rate_tick() -> i32 { unsafe { tm_rate_now.tick.load(Relaxed) as i32 } }
#[inline(always)]
pub fn tm_rate_part(x: f64) -> f64 { let k = k(); if k == 1.0 { x } else { single(x * k) } }
#[inline(always)]
pub fn tm_rate_over(x: f64) -> f64 { let k = k(); if k == 1.0 { x } else { single(x / k) } }
#[inline(always)]
pub fn tm_rate_keep(x: f64) -> f64 { let k = k(); if k == 1.0 { x } else { kept(x, k) } }
#[inline(always)]
pub fn tm_rate_mix(x: f64) -> f64 { let k = k(); if k == 1.0 { x } else { mixed(x, k) } }
#[inline(always)]
pub fn tm_rate_count(n: u64) -> u64 { let k = k(); if k == 1.0 || n <= 1 || n > 100000 { n } else { (n as f64 / k + 0.5) as u64 } }
#[inline(always)]
pub fn tm_rate_room(n: u64) -> u64 { let k = k(); if k == 1.0 { n } else { (n as f64 * k) as u64 } }
#[inline(always)]
pub fn tm_rate_least(n: u64, least: u64) -> u64 { if tm_rate_on() != 0 && (n as u32) < least as u32 { least } else { n } }
#[inline(always)]
pub fn tm_rate_number(n: u64) -> u64 { (n as u32).wrapping_sub(unsafe { tm_rate_now.behind.load(Relaxed) }) as u64 }
#[inline(always)]
pub fn tm_rate_undo(r: u64, n: u64) -> u64 { if tm_rate_tick() != 0 { r } else { r.wrapping_sub(n) } }
#[inline(always)]
pub fn tm_rate_tick_r(a: u64, b: u64) -> u64 { if tm_rate_tick() != 0 { a } else { b } }
#[inline(always)]
pub fn tm_rate_tick_f(a: f64, b: f64) -> f64 { if tm_rate_tick() != 0 { a } else { b } }
#[inline(always)]
pub fn tm_rate_pick(a: f64, b: f64) -> f64 { if tm_rate_on() != 0 { b } else { a } }
#[inline(always)]
pub fn tm_rate_run(a: f64, b: f64) -> f64 { if unsafe { tm_rate_now.uneven.load(Relaxed) } != 0 { b } else { a } }
#[inline(always)]
pub fn tm_rate_rest(sum: f64, step: f64) -> f64 { let k = k(); if k == 1.0 { sum } else { single(sum + step * (k - 1.0)) } }
#[inline(always)]
pub fn tm_rate_last(x: f64) -> f64 { let q = unsafe { get(&tm_rate_now.ratio) }; if q == 1.0 { x } else { single(x * q) } }
#[inline(always)]
pub fn tm_rate_span(t: f64) -> f64 { let k = k(); if k == 1.0 || t > k { t } else { k } }
#[inline(always)]
pub fn tm_rate_due(due: u64) -> u64 { if due as u32 >> 31 != 0 { unsafe { tm_rate_is_due(due as u32) as u64 } } else { due } }
#[inline(always)]
pub fn tm_rate_since(seconds: f64) -> f64 { let s = unsafe { get(&tm_rate_now.since) }; if s > 0.0 { s } else { seconds } }
#[inline(always)]
pub fn tm_rate_halfway(sum: f64, wanted: f64) -> f64 {
    let old = sum - wanted;
    if tm_rate_on() != 0 { single(2.0 * (old + (wanted - old) * unsafe { get(&tm_rate_now.half) })) } else { sum }
}
#[inline(always)]
pub fn tm_rate_when(is: u64, that: u64, a: f64, b: f64) -> f64 { if is as u32 == that as u32 { a } else { b } }

/// All four parts of a vector register (guest order, big-endian). Most of these registers hold one share four times.
#[inline(always)]
unsafe fn lanes(d: *mut PpuVr, s: *const PpuVr, f: fn(f64, f64) -> f64) {
    let (k, s) = (k(), *s);
    if k == 1.0 { *d = s; return; }
    let one = |w: u32| (f(f32::from_bits(w.swap_bytes()) as f64, k) as f32).to_bits().swap_bytes();
    let x = one(s.w[0]);
    *d = PpuVr { w: if s.d[0] == s.d[1] && s.w[0] == s.w[1] { [x; 4] } else { [x, one(s.w[1]), one(s.w[2]), one(s.w[3])] } };
}
#[inline(always)]
pub unsafe fn vmx_rate_part(d: *mut PpuVr, s: *const PpuVr) { lanes(d, s, |x, k| x * k) }
#[inline(always)]
pub unsafe fn vmx_rate_over(d: *mut PpuVr, s: *const PpuVr) { lanes(d, s, |x, k| x / k) }
#[inline(always)]
pub unsafe fn vmx_rate_keep(d: *mut PpuVr, s: *const PpuVr) { lanes(d, s, kept) }
#[inline(always)]
pub unsafe fn vmx_rate_mix(d: *mut PpuVr, s: *const PpuVr) { lanes(d, s, mixed) }
#[inline(always)]
pub unsafe fn vmx_rate_lost(d: *mut PpuVr, x: f64) {
    if tm_rate_on() != 0 { *d = PpuVr { w: [((1.0 - x) as f32).to_bits().swap_bytes(); 4] } }
}
