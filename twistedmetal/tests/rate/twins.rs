// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! The rules of tmrs/crates/ppu_rt/src/rate.rs for rate_test.cpp, which holds them against tm_rate.h.
#![allow(dead_code)]
#[repr(C)]
#[derive(Clone, Copy)]
pub union PpuVr {
    pub b: [u8; 16],
    pub h: [u16; 8],
    pub w: [u32; 4],
    pub d: [u64; 2],
    pub f: [f32; 4],
}
extern "C" { fn pow(x: f64, y: f64) -> f64; }      // (as in ppu_rt/src/lib.rs)
#[path = "../../../tmrs/crates/ppu_rt/src/rate.rs"]
mod rate;

macro_rules! out {
    ($($n:ident = $f:ident($($a:ident: $t:ty),*) $(-> $r:ty)?;)*) => { $(#[no_mangle] pub unsafe extern "C" fn $n($($a: $t),*) $(-> $r)? { rate::$f($($a),*) })* };
}
#[allow(unused_unsafe)]
mod twins {
    use super::*;
    out! {
        rs_part = tm_rate_part(x: f64) -> f64; rs_over = tm_rate_over(x: f64) -> f64; rs_keep = tm_rate_keep(x: f64) -> f64; rs_mix = tm_rate_mix(x: f64) -> f64;
        rs_last = tm_rate_last(x: f64) -> f64; rs_span = tm_rate_span(x: f64) -> f64; rs_since = tm_rate_since(x: f64) -> f64;
        rs_tick_f = tm_rate_tick_f(a: f64, b: f64) -> f64; rs_pick = tm_rate_pick(a: f64, b: f64) -> f64; rs_run = tm_rate_run(a: f64, b: f64) -> f64;
        rs_rest = tm_rate_rest(a: f64, b: f64) -> f64; rs_halfway = tm_rate_halfway(a: f64, b: f64) -> f64;
        rs_count = tm_rate_count(n: u64) -> u64; rs_room = tm_rate_room(n: u64) -> u64; rs_number = tm_rate_number(n: u64) -> u64; rs_undo = tm_rate_undo(r: u64, n: u64) -> u64; rs_tick_r = tm_rate_tick_r(a: u64, b: u64) -> u64; rs_least = tm_rate_least(n: u64, least: u64) -> u64;
        rs_when = tm_rate_when(is: u64, that: u64, a: f64, b: f64) -> f64;
        rs_on = tm_rate_on() -> i32; rs_tick = tm_rate_tick() -> i32;
        rs_vpart = vmx_rate_part(d: *mut PpuVr, s: *const PpuVr); rs_vover = vmx_rate_over(d: *mut PpuVr, s: *const PpuVr); rs_vkeep = vmx_rate_keep(d: *mut PpuVr, s: *const PpuVr);
        rs_vmix = vmx_rate_mix(d: *mut PpuVr, s: *const PpuVr); rs_vlost = vmx_rate_lost(d: *mut PpuVr, x: f64);
    }
}
