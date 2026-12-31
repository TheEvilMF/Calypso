// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! VMX (AltiVec) helpers: bit-exact ports of ps3recomp's `runtime/ppu/ppu_vmx.h`
//! for the instructions this title's lifted code uses. Vector registers hold raw
//! big-endian guest bytes; every helper computes into a temporary first, so the
//! destination may alias any source.
use crate::{Mm, PpuVr};
use core::f32::math as fm;

const VMX_SAT: u32 = 0x0000_0001;
const VMX_NJ: u32 = 0x0001_0000;

#[inline(always)]
unsafe fn h(v: *const u8, i: usize) -> u16 { u16::from_be_bytes([*v.add(2 * i), *v.add(2 * i + 1)]) }
#[inline(always)]
unsafe fn w(v: *const u8, i: usize) -> u32 { (v.add(4 * i) as *const u32).read_unaligned().swap_bytes() }
#[inline(always)]
fn sh(r: &mut [u8; 16], i: usize, x: u16) { r[2 * i..2 * i + 2].copy_from_slice(&x.to_be_bytes()); }
#[inline(always)]
fn sw(r: &mut [u8; 16], i: usize, x: u32) { r[4 * i..4 * i + 4].copy_from_slice(&x.to_be_bytes()); }
#[inline(always)]
unsafe fn out(d: *mut PpuVr, r: &[u8; 16]) { core::ptr::copy_nonoverlapping(r.as_ptr(), d as *mut u8, 16); }

#[inline(always)]
unsafe fn sat_s(x: i64, lo: i64, hi: i64, vscr: *mut u32) -> i32 {
    if x < lo { *vscr |= VMX_SAT; return lo as i32; }
    if x > hi { *vscr |= VMX_SAT; return hi as i32; }
    x as i32
}
#[inline(always)]
unsafe fn sat_u(x: i64, hi: i64, vscr: *mut u32) -> u32 {
    if x < 0 { *vscr |= VMX_SAT; return 0; }
    if x > hi { *vscr |= VMX_SAT; return hi as u32; }
    x as u32
}
#[inline(always)]
fn flush(x: u32, vscr: u32) -> u32 { if (vscr & VMX_NJ) != 0 && (x & 0x7F80_0000) == 0 { x & 0x8000_0000 } else { x } }
#[inline(always)]
fn isnan(x: u32) -> bool { (x & 0x7FFF_FFFF) > 0x7F80_0000 }
#[inline(always)]
fn fix(r: u32) -> u32 { if isnan(r) { 0x7FC0_0000 } else { r } }
#[inline(always)]
fn vnan2(r: u32, a: u32, b: u32) -> u32 {
    if isnan(a) { return a | 0x7FC0_0000; }
    if isnan(b) { return b | 0x7FC0_0000; }
    fix(r)
}
#[inline(always)]
fn vnan1(r: u32, b: u32) -> u32 { if isnan(b) { b | 0x7FC0_0000 } else { fix(r) } }
#[inline(always)]
fn f(u: u32) -> f32 { f32::from_bits(u) }
#[inline(always)]
fn u(x: f32) -> u32 { x.to_bits() }

macro_rules! bin_w { ($name:ident, |$x:ident, $y:ident| $e:expr) => {
    #[inline(always)]
    pub unsafe fn $name(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) {
        let (a, b) = (a as *const u8, b as *const u8); let mut r = [0u8; 16];
        for i in 0..4 { let $x = w(a, i) as u64; let $y = w(b, i) as u64; sw(&mut r, i, ($e) as u32); }
        out(d, &r);
    } } }
macro_rules! bin_h { ($name:ident, |$x:ident, $y:ident| $e:expr) => {
    #[inline(always)]
    pub unsafe fn $name(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) {
        let (a, b) = (a as *const u8, b as *const u8); let mut r = [0u8; 16];
        for i in 0..8 { let $x = h(a, i) as u64; let $y = h(b, i) as u64; sh(&mut r, i, ($e) as u16); }
        out(d, &r);
    } } }
bin_w!(vmx_vrlw, |x, y| (x << (y & 31)) | (x >> ((32 - (y & 31)) & 31)));
bin_h!(vmx_vslh, |x, y| x << (y & 15));
bin_w!(vmx_vslw, |x, y| x << (y & 31));
bin_h!(vmx_vsrh, |x, y| x >> (y & 15));
bin_w!(vmx_vsrw, |x, y| x >> (y & 31));
bin_w!(vmx_vsraw, |x, y| ((x as u32 as i32) >> (y & 31)) as u32);

#[inline(always)]
pub unsafe fn vmx_vadduhs(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, vscr: *mut u32) {
    let (a, b) = (a as *const u8, b as *const u8); let mut r = [0u8; 16];
    for i in 0..8 { sh(&mut r, i, sat_u(h(a, i) as i64 + h(b, i) as i64, 0xFFFF, vscr) as u16); }
    out(d, &r);
}
#[inline(always)]
pub unsafe fn vmx_vadduws(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, vscr: *mut u32) {
    let (a, b) = (a as *const u8, b as *const u8); let mut r = [0u8; 16];
    for i in 0..4 { sw(&mut r, i, sat_u(w(a, i) as i64 + w(b, i) as i64, 0xFFFF_FFFF, vscr)); }
    out(d, &r);
}
#[inline(always)]
pub unsafe fn vmx_vsubuws(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, vscr: *mut u32) {
    let (a, b) = (a as *const u8, b as *const u8); let mut r = [0u8; 16];
    for i in 0..4 { sw(&mut r, i, sat_u(w(a, i) as i64 - w(b, i) as i64, 0xFFFF_FFFF, vscr)); }
    out(d, &r);
}
#[inline(always)]
pub unsafe fn vmx_vsumsws(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, vscr: *mut u32) {
    let (a, b) = (a as *const u8, b as *const u8); let mut r = [0u8; 16];
    let mut s: i64 = w(b, 3) as i32 as i64;
    for i in 0..4 { s += w(a, i) as i32 as i64; }
    sw(&mut r, 3, sat_s(s, i32::MIN as i64, i32::MAX as i64, vscr) as u32);
    out(d, &r);
}
#[inline(always)]
pub unsafe fn vmx_vpkuwum(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, _vscr: *mut u32) {
    let (a, b) = (a as *const u8, b as *const u8); let mut r = [0u8; 16];
    for i in 0..4 { sh(&mut r, i, w(a, i) as u16); }
    for i in 0..4 { sh(&mut r, 4 + i, w(b, i) as u16); }
    out(d, &r);
}

#[inline(always)]
fn maxf(x: f32, y: f32) -> f32 {
    if x != x || y != y { return x + y; }
    if x == 0.0 && y == 0.0 { return if x.is_sign_negative() { y } else { x }; }
    if x > y { x } else { y }
}
#[inline(always)]
fn minf(x: f32, y: f32) -> f32 {
    if x != x || y != y { return x + y; }
    if x == 0.0 && y == 0.0 { return if x.is_sign_negative() { x } else { y }; }
    if x < y { x } else { y }
}
macro_rules! fbin { ($name:ident, $flush_in:expr, |$x:ident, $y:ident| $e:expr) => {
    #[inline(always)]
    pub unsafe fn $name(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, vscr: u32) {
        let (a, b) = (a as *const u8, b as *const u8); let mut r = [0u8; 16];
        for i in 0..4 {
            let (mut xb, mut yb) = (w(a, i), w(b, i));
            if $flush_in { xb = flush(xb, vscr); yb = flush(yb, vscr); }
            let ($x, $y) = (f(xb), f(yb));
            let z = u($e);
            sw(&mut r, i, flush(vnan2(z, xb, yb), vscr));
        }
        out(d, &r);
    } } }
fbin!(vmx_vaddfp_exact, true, |x, y| x + y);
fbin!(vmx_vsubfp_exact, true, |x, y| x - y);
fbin!(vmx_vmaxfp_exact, false, |x, y| maxf(x, y));
fbin!(vmx_vminfp_exact, false, |x, y| minf(x, y));

// ---------------------------------------------------------------------------
// The host's own instructions for the float operations.
//
// A register holds the guest's bytes, so an operation reverses the bytes of each lane on the way
// in and on the way out. In a chain of operations (a matrix, a dot product) those reversals meet
// and cancel, provided nothing stands between them: so the choice between the host's result and
// the exact helper's is made on host lanes, and the exact helpers take and give host lanes too.
//
// One look at the result decides:
//  - a NaN among the operands always gives a NaN, and the PowerPC's NaN is not the host's;
//  - a denormal result is a zero there (non-Java mode, in which the title runs).
// Both go to the exact lane-by-lane helper. A denormal *operand* counts as a zero on the console;
// here it is used as the number it is (below 1.2e-38). It shows only in a result that is itself next
// to nothing, or behind a factor of 1e30 and more, and the check cost more than the operation. The estimates look at the
// operand too: there a denormal and a zero are far apart (a huge number, infinity).
// With HOST_FLOATS (lib.rs) the look goes: at 1 the processor writes a denormal result as zero by
// itself, at 2 a NaN may be the host's. What is left then is the estimates' look at the operand.
// ---------------------------------------------------------------------------
#[cfg(target_arch = "x86_64")]
mod sse {
    use super::*;
    use core::arch::x86_64::*;
    /// big-endian words -> host lanes
    #[inline(always)]
    pub unsafe fn load(p: *const PpuVr) -> __m128 { _mm_castsi128_ps(swap(_mm_loadu_si128(p as *const __m128i))) }
    #[inline(always)]
    pub unsafe fn store(p: *mut PpuVr, v: __m128) { _mm_storeu_si128(p as *mut __m128i, swap(_mm_castps_si128(v))); }
    #[inline(always)]
    pub unsafe fn swap(v: __m128i) -> __m128i {
        _mm_shuffle_epi8(v, _mm_set_epi8(12, 13, 14, 15, 8, 9, 10, 11, 4, 5, 6, 7, 0, 1, 2, 3))
    }
    /// All ones in the lanes that hold a denormal. (x << 1) - 1 is below 0x00FFFFFF for a denormal
    /// only: zero wraps to all ones, everything else is larger.
    #[inline(always)]
    pub unsafe fn den(x: __m128) -> __m128 {
        let i = _mm_castps_si128(x);
        let u = _mm_add_epi32(_mm_add_epi32(i, i), _mm_set1_epi32(-1));
        _mm_castsi128_ps(_mm_cmpeq_epi32(_mm_min_epu32(u, _mm_set1_epi32(0x00FF_FFFE)), u))
    }
    #[inline(always)]
    pub unsafe fn any(m: __m128) -> bool { _mm_movemask_ps(m) != 0 }
    /// a NaN or a denormal in any lane
    #[inline(always)]
    pub unsafe fn odd(r: __m128) -> bool {
        match crate::HOST_FLOATS { 0 => any(_mm_or_ps(_mm_cmpunord_ps(r, r), den(r))), 1 => any(_mm_cmpunord_ps(r, r)), _ => false }
    }
    /// the same for the greater / the smaller of two, which a NaN operand does not always reach
    #[inline(always)]
    pub unsafe fn odd2(x: __m128, y: __m128, r: __m128) -> bool {
        match crate::HOST_FLOATS { 0 => any(_mm_or_ps(_mm_cmpunord_ps(x, y), den(r))), 1 => any(_mm_cmpunord_ps(x, y)), _ => false }
    }
    /// a NaN among the two: their sum, which is one
    #[inline(always)]
    pub unsafe fn nan2(x: __m128, y: __m128, r: __m128) -> __m128 {
        if crate::HOST_FLOATS < 2 { r } else { _mm_blendv_ps(r, _mm_add_ps(x, y), _mm_cmpunord_ps(x, y)) }
    }

    // The exact rules (the `*_exact` functions, bit for bit: tests below) for all four lanes at once. Out of
    // line and by value: a call that took the registers' addresses kept every vector register of the calling
    // function in memory (its locals could not become values).
    #[inline(always)]
    unsafe fn bits(x: u32) -> __m128 { _mm_castsi128_ps(_mm_set1_epi32(x as i32)) }
    /// the bits a denormal loses: all but the sign in non-Java mode, else none
    #[inline(always)]
    unsafe fn lost(vscr: u32) -> __m128 { bits(if (vscr & VMX_NJ) != 0 { 0x7FFF_FFFF } else { 0 }) }
    #[inline(always)]
    unsafe fn fl(x: __m128, n: __m128) -> __m128 {
        let small = _mm_cmpeq_epi32(_mm_and_si128(_mm_castps_si128(x), _mm_set1_epi32(0x7F80_0000)), _mm_setzero_si128());
        _mm_andnot_ps(_mm_and_ps(_mm_castsi128_ps(small), n), x)
    }
    /// a NaN the operation made
    #[inline(always)]
    unsafe fn made(r: __m128) -> __m128 { _mm_blendv_ps(r, bits(0x7FC0_0000), _mm_cmpunord_ps(r, r)) }
    /// a NaN operand, made quiet, is the result
    #[inline(always)]
    unsafe fn given(r: __m128, a: __m128) -> __m128 { _mm_blendv_ps(r, _mm_or_ps(a, bits(0x7FC0_0000)), _mm_cmpunord_ps(a, a)) }
    macro_rules! exact { ($name:ident, ($($a:ident),+), $flush_in:expr, |$n:ident| $e:expr) => {
        #[cold]
        #[inline(never)]
        pub unsafe fn $name($($a: __m128),+, vscr: u32) -> __m128 {
            let $n = lost(vscr);
            $(let $a = if $flush_in { fl($a, $n) } else { $a };)+
            fl($e, $n)
        } } }
    exact!(add_x, (a, b), true, |n| given(given(made(_mm_add_ps(a, b)), b), a));
    exact!(sub_x, (a, b), true, |n| given(given(made(_mm_sub_ps(a, b)), b), a));
    exact!(max_x, (a, b), false, |n| given(given(_mm_and_ps(_mm_max_ps(a, b), _mm_max_ps(b, a)), b), a));
    exact!(min_x, (a, b), false, |n| given(given(_mm_or_ps(_mm_min_ps(a, b), _mm_min_ps(b, a)), b), a));
    exact!(madd_x, (a, b, c), true, |n| made(_mm_fmadd_ps(a, c, b)));
    exact!(nmsub_x, (a, b, c), true, |n| made(_mm_xor_ps(_mm_fmsub_ps(a, c, b), bits(0x8000_0000))));
    exact!(re_x, (a), true, |n| given(made(_mm_div_ps(_mm_set1_ps(1.0), a)), a));
    exact!(rsqrte_x, (a), true, |n| given(made(_mm_div_ps(_mm_set1_ps(1.0), _mm_sqrt_ps(a))), a));
}
#[cfg(target_arch = "x86_64")]
use core::arch::x86_64::*;

#[inline(always)]
pub unsafe fn vmx_vaddfp(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, vscr: u32) {
    let (x, y) = (sse::load(a), sse::load(b));
    let r = _mm_add_ps(x, y);
    sse::store(d, if sse::odd(r) { sse::add_x(x, y, vscr) } else { r });
}
#[inline(always)]
pub unsafe fn vmx_vsubfp(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, vscr: u32) {
    let (x, y) = (sse::load(a), sse::load(b));
    let r = _mm_sub_ps(x, y);
    sse::store(d, if sse::odd(r) { sse::sub_x(x, y, vscr) } else { r });
}
/// a*c + b, one rounding, as the PowerPC's.
#[inline(always)]
pub unsafe fn vmx_vmaddfp(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, c: *const PpuVr, vscr: u32) {
    let (x, y, z) = (sse::load(a), sse::load(b), sse::load(c));
    let r = _mm_fmadd_ps(x, z, y);
    sse::store(d, if sse::odd(r) { sse::madd_x(x, y, z, vscr) } else { r });
}
/// -(a*c - b): the sign of a zero is that of the negated difference.
#[inline(always)]
pub unsafe fn vmx_vnmsubfp(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, c: *const PpuVr, vscr: u32) {
    let (x, y, z) = (sse::load(a), sse::load(b), sse::load(c));
    let r = _mm_xor_ps(_mm_fmsub_ps(x, z, y), _mm_set1_ps(-0.0));
    sse::store(d, if sse::odd(r) { sse::nmsub_x(x, y, z, vscr) } else { r });
}
/// The host's maximum gives its second operand for two zeros and for a NaN. Both orders, and the
/// common bits of the two: +0 if either zero is positive, the maximum itself otherwise.
#[inline(always)]
pub unsafe fn vmx_vmaxfp(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, vscr: u32) {
    let (x, y) = (sse::load(a), sse::load(b));
    let r = sse::nan2(x, y, _mm_and_ps(_mm_max_ps(x, y), _mm_max_ps(y, x)));
    sse::store(d, if sse::odd2(x, y, r) { sse::max_x(x, y, vscr) } else { r });
}
#[inline(always)]
pub unsafe fn vmx_vminfp(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, vscr: u32) {
    let (x, y) = (sse::load(a), sse::load(b));
    let r = sse::nan2(x, y, _mm_or_ps(_mm_min_ps(x, y), _mm_min_ps(y, x)));
    sse::store(d, if sse::odd2(x, y, r) { sse::min_x(x, y, vscr) } else { r });
}
#[inline(always)]
pub unsafe fn vmx_vrefp(d: *mut PpuVr, b: *const PpuVr, vscr: u32) {
    let x = sse::load(b);
    let r = _mm_div_ps(_mm_set1_ps(1.0), x);
    sse::store(d, if sse::odd(r) || sse::any(sse::den(x)) { sse::re_x(x, vscr) } else { r });
}
#[inline(always)]
pub unsafe fn vmx_vrsqrtefp(d: *mut PpuVr, b: *const PpuVr, vscr: u32) {
    let x = sse::load(b);
    let r = _mm_div_ps(_mm_set1_ps(1.0), _mm_sqrt_ps(x));
    sse::store(d, if sse::odd(r) || sse::any(sse::den(x)) { sse::rsqrte_x(x, vscr) } else { r });
}

/// Fused multiply-add, bit-identical to fmaf (see ppu_vmx.h: vmx_fmaf).
#[inline(always)]
fn fmaf(x: f32, z: f32, y: f32) -> f32 {
    let s = (x as f64) * (z as f64) + (y as f64);
    let ub = s.to_bits();
    let e = ((ub >> 52) as u32) & 0x7FF;
    if (ub & 0x1FFF_FFFF) != 0x1000_0000 && e.wrapping_sub(1023 - 126) < 254 { return s as f32; }
    fm::mul_add(x, z, y)
}
#[inline(always)]
pub unsafe fn vmx_vmaddfp_exact(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, c: *const PpuVr, vscr: u32) {
    let (a, b, c) = (a as *const u8, b as *const u8, c as *const u8); let mut r = [0u8; 16];
    for i in 0..4 {
        let (x, y, z) = (f(flush(w(a, i), vscr)), f(flush(w(b, i), vscr)), f(flush(w(c, i), vscr)));
        sw(&mut r, i, flush(fix(u(fmaf(x, z, y))), vscr));
    }
    out(d, &r);
}
#[inline(always)]
pub unsafe fn vmx_vnmsubfp_exact(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, c: *const PpuVr, vscr: u32) {
    let (a, b, c) = (a as *const u8, b as *const u8, c as *const u8); let mut r = [0u8; 16];
    for i in 0..4 {
        let (x, y, z) = (f(flush(w(a, i), vscr)), f(flush(w(b, i), vscr)), f(flush(w(c, i), vscr)));
        sw(&mut r, i, flush(fix(u(-fmaf(x, z, -y))), vscr));
    }
    out(d, &r);
}
macro_rules! fun { ($name:ident, $flush_in:expr, $nanmode:expr, |$f:ident| $e:expr) => {
    #[inline(always)]
    pub unsafe fn $name(d: *mut PpuVr, b: *const PpuVr, vscr: u32) {
        let b = b as *const u8; let mut r = [0u8; 16];
        for i in 0..4 {
            let mut y = w(b, i);
            if $flush_in { y = flush(y, vscr); }
            let $f = f(y);
            let z = u($e);
            sw(&mut r, i, if $nanmode == 2 { flush(vnan1(z, y), vscr) } else { fix(z) });
        }
        out(d, &r);
    } } }
fun!(vmx_vrefp_exact, true, 2, |x| 1.0f32 / x);
fun!(vmx_vrsqrtefp_exact, true, 2, |x| 1.0f32 / fm::sqrt(x));
fun!(vmx_vexptefp, false, 1, |x| crate::exp2f(x));
fun!(vmx_vrfin, false, 2, |x| fm::round_ties_even(x));
fun!(vmx_vrfim, true, 2, |x| fm::floor(x));

#[inline(always)]
fn pow2(e: i32) -> f32 { f(((127 + e) as u32) << 23) }
#[inline(always)]
pub unsafe fn vmx_vcfux(d: *mut PpuVr, b: *const PpuVr, uimm: u32) {
    let b = b as *const u8; let mut r = [0u8; 16];
    let s = pow2(-((uimm & 31) as i32));
    for i in 0..4 { sw(&mut r, i, u(w(b, i) as f32 * s)); }
    out(d, &r);
}
/// The host's conversion of four integers rounds as the scalar one does.
#[inline(always)]
pub unsafe fn vmx_vcfsx(d: *mut PpuVr, b: *const PpuVr, uimm: u32) {
    let i = _mm_castps_si128(sse::load(b));
    sse::store(d, _mm_mul_ps(_mm_cvtepi32_ps(i), _mm_set1_ps(pow2(-((uimm & 31) as i32)))));
}
#[inline(always)]
pub unsafe fn vmx_vcfsx_ref(d: *mut PpuVr, b: *const PpuVr, uimm: u32) {
    let b = b as *const u8; let mut r = [0u8; 16];
    let s = pow2(-((uimm & 31) as i32));
    for i in 0..4 { sw(&mut r, i, u(w(b, i) as i32 as f32 * s)); }
    out(d, &r);
}
/// The host gives 0x80000000 for a NaN and for anything out of range: those go to the exact form.
#[inline(always)]
pub unsafe fn vmx_vctsxs(d: *mut PpuVr, b: *const PpuVr, uimm: u32, vscr: *mut u32) {
    let x = _mm_mul_ps(sse::load(b), _mm_set1_ps(pow2((uimm & 31) as i32)));
    let i = _mm_cvttps_epi32(x);
    if sse::any(_mm_castsi128_ps(_mm_cmpeq_epi32(i, _mm_set1_epi32(i32::MIN)))) {
        *d = vctsxs_x(*b, uimm, vscr);
        return;
    }
    sse::store(d, _mm_castsi128_ps(i));
}
#[cold]
#[inline(never)]
unsafe fn vctsxs_x(b: PpuVr, uimm: u32, vscr: *mut u32) -> PpuVr {
    let mut r: PpuVr = core::mem::zeroed();
    vmx_vctsxs_exact(&mut r, &b, uimm, vscr);
    r
}
#[inline(always)]
pub unsafe fn vmx_vctsxs_exact(d: *mut PpuVr, b: *const PpuVr, uimm: u32, vscr: *mut u32) {
    let b = b as *const u8; let mut r = [0u8; 16];
    for i in 0..4 {
        let x = f(w(b, i)) * pow2((uimm & 31) as i32);
        let v: i32 = if x != x { 0 }
            else if x < -2147483648.0f32 { *vscr |= VMX_SAT; i32::MIN }
            else if x >= 2147483648.0f32 { *vscr |= VMX_SAT; i32::MAX }
            else { x as i32 };
        sw(&mut r, i, v as u32);
    }
    out(d, &r);
}
#[inline(always)]
pub unsafe fn vmx_vctuxs(d: *mut PpuVr, b: *const PpuVr, uimm: u32, vscr: *mut u32) {
    let b = b as *const u8; let mut r = [0u8; 16];
    for i in 0..4 {
        let x = f(w(b, i)) * pow2((uimm & 31) as i32);
        let v: u32 = if x != x { 0 }
            else if x < 0.0f32 { *vscr |= VMX_SAT; 0 }
            else if x >= 4294967296.0f32 { *vscr |= VMX_SAT; 0xFFFF_FFFF }
            else { x as u32 };
        sw(&mut r, i, v);
    }
    out(d, &r);
}

macro_rules! cmp_w { ($name:ident, |$x:ident, $y:ident| $t:expr) => {
    #[inline(always)]
    pub unsafe fn $name(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) -> u32 {
        let (a, b) = (a as *const u8, b as *const u8); let mut r = [0u8; 16];
        let (mut all, mut none) = (true, true);
        for i in 0..4 { let $x = w(a, i); let $y = w(b, i); let t: bool = $t;
            all &= t; none &= !t; sw(&mut r, i, if t { !0 } else { 0 }); }
        out(d, &r);
        ((all as u32) << 3) | ((none as u32) << 1)
    } } }
cmp_w!(vmx_vcmpequw_ref, |x, y| x == y);
cmp_w!(vmx_vcmpgtuw, |x, y| x > y);
cmp_w!(vmx_vcmpgtsw_ref, |x, y| (x as i32) > (y as i32));
cmp_w!(vmx_vcmpeqfp_ref, |x, y| f(x) == f(y));
cmp_w!(vmx_vcmpgefp_ref, |x, y| f(x) >= f(y));
cmp_w!(vmx_vcmpgtfp_ref, |x, y| f(x) > f(y));
/// A mask reads the same in either byte order: it is stored as it is. The value: CR6 (8 = every
/// lane true, 2 = none).
#[inline(always)]
unsafe fn mask_out(d: *mut PpuVr, m: __m128) -> u32 {
    _mm_storeu_si128(d as *mut __m128i, _mm_castps_si128(m));
    let k = _mm_movemask_ps(m);
    ((k == 15) as u32) << 3 | ((k == 0) as u32) << 1
}
#[inline(always)]
pub unsafe fn vmx_vcmpequw(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) -> u32 {
    let (a, b) = (_mm_loadu_si128(a as *const __m128i), _mm_loadu_si128(b as *const __m128i));   // equal in one byte order, equal in both
    mask_out(d, _mm_castsi128_ps(_mm_cmpeq_epi32(a, b)))
}
#[inline(always)]
pub unsafe fn vmx_vcmpgtsw(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) -> u32 {
    mask_out(d, _mm_castsi128_ps(_mm_cmpgt_epi32(_mm_castps_si128(sse::load(a)), _mm_castps_si128(sse::load(b)))))
}
#[inline(always)]
pub unsafe fn vmx_vcmpeqfp(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) -> u32 { mask_out(d, _mm_cmpeq_ps(sse::load(a), sse::load(b))) }
#[inline(always)]
pub unsafe fn vmx_vcmpgefp(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) -> u32 { mask_out(d, _mm_cmpge_ps(sse::load(a), sse::load(b))) }
#[inline(always)]
pub unsafe fn vmx_vcmpgtfp(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) -> u32 { mask_out(d, _mm_cmpgt_ps(sse::load(a), sse::load(b))) }
#[inline(always)]
pub unsafe fn vmx_vcmpgtuh(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) -> u32 {
    let (a, b) = (a as *const u8, b as *const u8); let mut r = [0u8; 16];
    let (mut all, mut none) = (true, true);
    for i in 0..8 { let t = h(a, i) > h(b, i); all &= t; none &= !t; sh(&mut r, i, if t { !0 } else { 0 }); }
    out(d, &r);
    ((all as u32) << 3) | ((none as u32) << 1)
}

// ---------------------------------------------------------------------------
// vperm, lvlx, lvrx. The lifter writes these out as loops over the sixteen bytes (tools/lift2rs.py
// turns the loops into calls of these). As loops they compiled to about 130 instructions each, a
// byte at a time through the stack, and kept every vector register they touched in memory; the
// game has 31,879 vperm and 8,479 lvlx/lvrx sites, its vector maths is made of them. A vector
// register holds the guest's sixteen bytes in the guest's order, so one byte shuffle does it.
// ---------------------------------------------------------------------------
/// Byte i of d = byte (c[i] & 31) of the 32 bytes a:b.
#[inline(always)]
pub unsafe fn vmx_vperm_ref(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, c: *const PpuVr) {
    let (a, b, c) = (a as *const u8, b as *const u8, c as *const u8);
    let mut tmp = [0u8; 16];
    for i in 0..16 {
        let sel = (*c.add(i) & 31) as usize;
        tmp[i] = if sel < 16 { *a.add(sel) } else { *b.add(sel - 16) };
    }
    out(d, &tmp);
}
#[inline(always)]
pub unsafe fn vmx_vperm(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, c: *const PpuVr) {
    #[cfg(all(target_arch = "x86_64", target_feature = "sse4.1"))]
    {
        use core::arch::x86_64::*;
        let va = _mm_loadu_si128(a as *const __m128i);
        let vb = _mm_loadu_si128(b as *const __m128i);
        let vc = _mm_loadu_si128(c as *const __m128i);
        let idx = _mm_and_si128(vc, _mm_set1_epi8(0x0F));
        // bit 4 of a selector (which operand) moved to bit 7, where the blend looks
        let r = _mm_blendv_epi8(_mm_shuffle_epi8(va, idx), _mm_shuffle_epi8(vb, idx), _mm_slli_epi16(vc, 3));
        _mm_storeu_si128(d as *mut __m128i, r);
    }
    #[cfg(not(all(target_arch = "x86_64", target_feature = "sse4.1")))]
    vmx_vperm_ref(d, a, b, c);
}
// ---------------------------------------------------------------------------
// The moves. The lifter writes them out over words, doublewords and byte arrays; mixed like that,
// a register that is a local variable falls into pieces. As whole-register operations it stays one
// value (tools/lift2rs.py turns the written-out forms into calls of these).
// ---------------------------------------------------------------------------
#[inline(always)]
unsafe fn vl(p: *const PpuVr) -> __m128i { _mm_loadu_si128(p as *const __m128i) }
#[inline(always)]
unsafe fn vs(p: *mut PpuVr, v: __m128i) { _mm_storeu_si128(p as *mut __m128i, v) }
#[inline(always)]
pub unsafe fn vmx_vspltw(d: *mut PpuVr, b: *const PpuVr, i: u32) {
    let b = vl(b);
    vs(d, match i { 0 => _mm_shuffle_epi32::<0x00>(b), 1 => _mm_shuffle_epi32::<0x55>(b), 2 => _mm_shuffle_epi32::<0xAA>(b), _ => _mm_shuffle_epi32::<0xFF>(b) })
}
/// Every word = `x`.
#[inline(always)]
pub unsafe fn vmx_vspltisw(d: *mut PpuVr, x: i32) { vs(d, _mm_set1_epi32(x.swap_bytes())) }
/// The sixteen bytes from byte `n` of a:b.
#[inline(always)]
pub unsafe fn vmx_vsldoi(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, n: u32) {
    let (a, b) = (vl(a), vl(b));
    macro_rules! pick { ($($k:literal)*) => { match n { $($k => _mm_alignr_epi8::<$k>(b, a),)* _ => b } } }
    vs(d, pick!(0 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15))
}
#[inline(always)]
pub unsafe fn vmx_vmrghw(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) { vs(d, _mm_unpacklo_epi32(vl(a), vl(b))) }
#[inline(always)]
pub unsafe fn vmx_vmrglw(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) { vs(d, _mm_unpackhi_epi32(vl(a), vl(b))) }
#[inline(always)]
pub unsafe fn vmx_vand(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) { vs(d, _mm_and_si128(vl(a), vl(b))) }
#[inline(always)]
pub unsafe fn vmx_vandc(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) { vs(d, _mm_andnot_si128(vl(b), vl(a))) }
#[inline(always)]
pub unsafe fn vmx_vor(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) { vs(d, _mm_or_si128(vl(a), vl(b))) }
#[inline(always)]
pub unsafe fn vmx_vxor(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) { vs(d, _mm_xor_si128(vl(a), vl(b))) }
#[inline(always)]
pub unsafe fn vmx_vnor(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr) { vs(d, _mm_xor_si128(_mm_or_si128(vl(a), vl(b)), _mm_set1_epi32(-1))) }
/// The bits of b where c is one, of a where it is zero.
#[inline(always)]
pub unsafe fn vmx_vsel(d: *mut PpuVr, a: *const PpuVr, b: *const PpuVr, c: *const PpuVr) {
    let c = vl(c);
    vs(d, _mm_or_si128(_mm_andnot_si128(c, vl(a)), _mm_and_si128(vl(b), c)))
}
const fn lvlx_table() -> [[u8; 16]; 16] {
    let mut t = [[0x80u8; 16]; 16];
    let mut sh = 0;
    while sh < 16 { let mut i = 0; while i < 16 { if sh + i < 16 { t[sh][i] = (sh + i) as u8; } i += 1; } sh += 1; }
    t
}
const fn lvrx_table() -> [[u8; 16]; 16] {
    let mut t = [[0x80u8; 16]; 16];
    let mut sh = 0;
    while sh < 16 { let mut i = 0; while i < 16 { if i >= 16 - sh { t[sh][i] = (i - (16 - sh)) as u8; } i += 1; } sh += 1; }
    t
}
/// For byte i of the result, which byte of the aligned sixteen that hold the address; 0x80 = zero.
pub static LVLX_IDX: [[u8; 16]; 16] = lvlx_table();
pub static LVRX_IDX: [[u8; 16]; 16] = lvrx_table();
/// The sixteen bytes `blk` picked by a row of one of the tables.
#[inline(always)]
pub unsafe fn vmx_pick(d: *mut PpuVr, blk: &[u8; 16], idx: &[u8; 16]) {
    #[cfg(all(target_arch = "x86_64", target_feature = "ssse3"))]
    {
        use core::arch::x86_64::*;
        let r = _mm_shuffle_epi8(_mm_loadu_si128(blk.as_ptr() as *const __m128i), _mm_loadu_si128(idx.as_ptr() as *const __m128i));
        _mm_storeu_si128(d as *mut __m128i, r);
    }
    #[cfg(not(all(target_arch = "x86_64", target_feature = "ssse3")))]
    {
        let mut tmp = [0u8; 16];
        for i in 0..16 { if idx[i] < 16 { tmp[i] = blk[idx[i] as usize]; } }
        out(d, &tmp);
    }
}
/// lvlx: the bytes from `ea` to the end of its aligned sixteen, then zeros.
#[inline(always)]
pub unsafe fn vmx_lvlx(m: &Mm, d: *mut PpuVr, ea: u64) {
    let mut blk = [0u8; 16];
    crate::vm_raw_ld16(m, blk.as_mut_ptr(), ea & !15u64);
    vmx_pick(d, &blk, &LVLX_IDX[(ea & 15) as usize]);
}
/// lvrx: zeros, then the bytes from the start of `ea`'s aligned sixteen up to `ea`. An aligned
/// address reads nothing (it may be the first byte of a page that is not there).
#[inline(always)]
pub unsafe fn vmx_lvrx(m: &Mm, d: *mut PpuVr, ea: u64) {
    let sh = (ea & 15) as usize;
    let mut blk = [0u8; 16];
    if sh != 0 { crate::vm_raw_ld16(m, blk.as_mut_ptr(), ea & !15u64); }
    vmx_pick(d, &blk, &LVRX_IDX[sh]);
}

#[cfg(test)]
mod tests {
    use super::*;
    fn rng(s: &mut u64) -> u64 { *s ^= *s << 13; *s ^= *s >> 7; *s ^= *s << 17; *s }
    /// a float bit pattern: mostly ordinary values, with zeros, denormals, infinities, NaNs and
    /// near-cancelling / midpoint-prone values mixed in
    fn pat(s: &mut u64) -> u32 {
        let r = rng(s);
        match r & 31 {
            0 => 0, 1 => 0x8000_0000, 2 => 0x7F80_0000, 3 => 0xFF80_0000, 4 => 0x7FC0_0000 | (r >> 40) as u32 & 0x3F_FFFF,
            5 => (r >> 32) as u32 & 0x007F_FFFF,                         // denormal
            6 => 0x7F7F_FFFF, 7 => 0x0080_0000, 8 => 0x3F80_0000, 9 => 0xBF80_0000,
            10 | 11 => ((r >> 32) as u32 & 0x807F_FFFF) | ((120 + ((r >> 8) & 15) as u32) << 23),   // near 1
            12 => (r >> 32) as u32 & 0xFFFF_F000,                        // few mantissa bits
            _ => (r >> 32) as u32,
        }
    }
    fn vr(w: [u32; 4]) -> PpuVr {
        let mut v: PpuVr = unsafe { core::mem::zeroed() };
        let p = &mut v as *mut PpuVr as *mut u8;
        for i in 0..4 { unsafe { core::ptr::copy_nonoverlapping(w[i].to_be_bytes().as_ptr(), p.add(4 * i), 4); } }
        v
    }
    fn bytes(v: &PpuVr) -> [u8; 16] { let mut b = [0u8; 16]; unsafe { core::ptr::copy_nonoverlapping(v as *const PpuVr as *const u8, b.as_mut_ptr(), 16); } b }
    #[test]
    fn byte_shuffles_match_loops() {
        let mut s = 0x0F1E_2D3C_4B5A_6978u64;
        for _ in 0..2_000_000u32 {
            let a = vr([rng(&mut s) as u32, rng(&mut s) as u32, rng(&mut s) as u32, rng(&mut s) as u32]);
            let b = vr([rng(&mut s) as u32, rng(&mut s) as u32, rng(&mut s) as u32, rng(&mut s) as u32]);
            let c = vr([rng(&mut s) as u32, rng(&mut s) as u32, rng(&mut s) as u32, rng(&mut s) as u32]);
            unsafe {
                let (mut f, mut e): (PpuVr, PpuVr) = (core::mem::zeroed(), core::mem::zeroed());
                vmx_vperm(&mut f, &a, &b, &c); vmx_vperm_ref(&mut e, &a, &b, &c);
                assert_eq!(bytes(&f), bytes(&e), "vperm {:?} {:?} {:?}", bytes(&a), bytes(&b), bytes(&c));
                // in place, as the game uses it (the destination is often an operand)
                let mut g = a; vmx_vperm(&mut g, &g, &b, &c);
                assert_eq!(bytes(&g), bytes(&e));
                let mut g = c; vmx_vperm(&mut g, &a, &b, &g);
                assert_eq!(bytes(&g), bytes(&e));
                let blk = bytes(&a);
                for sh in 0..16usize {
                    let (mut l, mut r) = ([0u8; 16], [0u8; 16]);
                    for i in 0..16usize {
                        l[i] = if sh + i < 16 { blk[sh + i] } else { 0 };
                        r[i] = if i >= 16 - sh { blk[i - (16 - sh)] } else { 0 };
                    }
                    vmx_pick(&mut f, &blk, &LVLX_IDX[sh]); assert_eq!(bytes(&f), l, "lvlx {}", sh);
                    vmx_pick(&mut f, &blk, &LVRX_IDX[sh]); assert_eq!(bytes(&f), r, "lvrx {}", sh);
                }
            }
        }
    }
    fn is_den(x: u32) -> bool { x & 0x7F80_0000 == 0 && x & 0x7F_FFFF != 0 }
    fn lanes(v: &PpuVr) -> [u32; 4] { let b = bytes(v); core::array::from_fn(|i| u32::from_be_bytes([b[4 * i], b[4 * i + 1], b[4 * i + 2], b[4 * i + 3]])) }
    /// The mode the game's threads run in with this HOST_FLOATS (a thread for each test).
    fn mode() { if crate::HOST_FLOATS != 0 { unsafe { #[allow(deprecated)] _mm_setcsr(_mm_getcsr() | 0x8000) } } }
    /// the sign and payload of a NaN count only while this code sees to them
    fn nan_free(x: u32) -> u32 { if crate::HOST_FLOATS > 1 && isnan(x) { 0x7FC0_0000 } else { x } }
    #[test]
    fn exact_rules_four_at_once() {
        mode();
        let mut s = 0x9E37_79B9_7F4A_7C15u64;
        for i in 0..6_000_000u32 {
            let mut v = || vr([pat(&mut s), pat(&mut s), pat(&mut s), pat(&mut s)]);
            let (a, b, c, vscr) = (v(), v(), v(), if i & 3 != 0 { VMX_NJ } else { 0 });
            // in Java mode a denormal result stays one: not under flush to zero
            if crate::HOST_FLOATS != 0 && vscr == 0 { continue; }
            macro_rules! t { ($x:ident, $e:ident, $($o:ident),+) => { unsafe {
                let mut e: PpuVr = core::mem::zeroed(); let mut g = e;
                $e(&mut e, $(&$o),+, vscr); sse::store(&mut g, sse::$x($(sse::load(&$o)),+, vscr));
                assert_eq!(lanes(&g), lanes(&e), "{} {:x?} {:x?} {:x?} {:x}", stringify!($x), lanes(&a), lanes(&b), lanes(&c), vscr); } } }
            t!(add_x, vmx_vaddfp_exact, a, b); t!(sub_x, vmx_vsubfp_exact, a, b); t!(max_x, vmx_vmaxfp_exact, a, b); t!(min_x, vmx_vminfp_exact, a, b);
            t!(madd_x, vmx_vmaddfp_exact, a, b, c); t!(nmsub_x, vmx_vnmsubfp_exact, a, b, c); t!(re_x, vmx_vrefp_exact, a); t!(rsqrte_x, vmx_vrsqrtefp_exact, a);
        }
    }
    /// stfs under the game's mode against the host's rounding without it; small whole numbers above all.
    #[test]
    fn stfs_keeps_small_words() {
        let mut s = 0xD1B5_4A32_D192_ED03u64;
        let ck = |d: f64| { let d = core::hint::black_box(d); (d, core::hint::black_box((d as f32).to_bits())) };      // (before mode)
        let words = (0..70_000u32).chain((0..23).map(|k| 1 << k)).chain([0x007F_FFFF, 0x0080_0000, 0x8000_0001, 0x807F_FFFF, 0x8000_0000]);
        let mut v: Vec<(f64, u32)> = words.map(|n| ck(f32::from_bits(n) as f64)).collect();
        for _ in 0..4_000_000 { let r = rng(&mut s); v.push(ck(f64::from_bits((r & 0x800F_FFFF_FFFF_FFFF) | (860 + (r >> 52 & 63)) << 52))); }
        mode();
        for (d, want) in v { assert_eq!(crate::ppu_stfs(core::hint::black_box(d)), want, "{:016x}", d.to_bits()); }
    }
    /// Same bits in every lane, but for the lanes with a denormal operand: those may hold what the
    /// host's operation gives for the operand as it is (`ieee`).
    fn same(what: &str, fast: &PpuVr, exact: &PpuVr, ops: &[&PpuVr], ieee: impl Fn(&[f32]) -> f32) {
        let (g, e) = (lanes(fast), lanes(exact));
        for i in 0..4 {
            let o: Vec<u32> = ops.iter().map(|v| lanes(v)[i]).collect();
            if nan_free(g[i]) == nan_free(e[i]) { continue; }
            let alt = u(ieee(&o.iter().map(|&x| f(x)).collect::<Vec<_>>()));
            assert!(o.iter().any(|&x| is_den(x)) && nan_free(g[i]) == nan_free(alt), "{} lane {}: {:08x?} -> {:08x}, exact {:08x}", what, i, o, g[i], e[i]);
        }
    }
    #[test]
    fn fast_paths_match_exact() {
        mode();
        let mut s = 0x1234_5678_9ABC_DEF1u64;
        let (mut f_, mut e_): (PpuVr, PpuVr) = unsafe { (core::mem::zeroed(), core::mem::zeroed()) };
        for _ in 0..6_000_000u32 {
            let a = vr([pat(&mut s), pat(&mut s), pat(&mut s), pat(&mut s)]);
            let b = vr([pat(&mut s), pat(&mut s), pat(&mut s), pat(&mut s)]);
            let c = vr([pat(&mut s), pat(&mut s), pat(&mut s), pat(&mut s)]);
            let (fst, ex, v) = (&mut f_, &mut e_, VMX_NJ);
            unsafe {
                vmx_vaddfp(fst, &a, &b, v); vmx_vaddfp_exact(ex, &a, &b, v); same("vaddfp", fst, ex, &[&a, &b], |o| o[0] + o[1]);
                vmx_vsubfp(fst, &a, &b, v); vmx_vsubfp_exact(ex, &a, &b, v); same("vsubfp", fst, ex, &[&a, &b], |o| o[0] - o[1]);
                vmx_vmaddfp(fst, &a, &b, &c, v); vmx_vmaddfp_exact(ex, &a, &b, &c, v); same("vmaddfp", fst, ex, &[&a, &b, &c], |o| o[0].mul_add(o[2], o[1]));
                vmx_vnmsubfp(fst, &a, &b, &c, v); vmx_vnmsubfp_exact(ex, &a, &b, &c, v); same("vnmsubfp", fst, ex, &[&a, &b, &c], |o| -(o[0].mul_add(o[2], -o[1])));
                vmx_vmaxfp(fst, &a, &b, v); vmx_vmaxfp_exact(ex, &a, &b, v); same("vmaxfp", fst, ex, &[&a, &b], |o| o[0].max(o[1]));
                vmx_vminfp(fst, &a, &b, v); vmx_vminfp_exact(ex, &a, &b, v); same("vminfp", fst, ex, &[&a, &b], |o| o[0].min(o[1]));
                vmx_vrefp(fst, &a, v); vmx_vrefp_exact(ex, &a, v); same("vrefp", fst, ex, &[&a], |_| 0.0);
                vmx_vrsqrtefp(fst, &a, v); vmx_vrsqrtefp_exact(ex, &a, v); same("vrsqrtefp", fst, ex, &[&a], |_| 0.0);
                macro_rules! cmp { ($f:ident, $r:ident) => {
                    let (p, q) = ($f(fst, &a, &b), $r(ex, &a, &b)); assert_eq!((p, lanes(fst)), (q, lanes(ex)), "{} {:x?} {:x?}", stringify!($f), lanes(&a), lanes(&b));
                    let (p, q) = ($f(fst, &a, &a), $r(ex, &a, &a)); assert_eq!((p, lanes(fst)), (q, lanes(ex)), "{} {:x?} twice", stringify!($f), lanes(&a)); } }
                cmp!(vmx_vcmpequw, vmx_vcmpequw_ref); cmp!(vmx_vcmpgtsw, vmx_vcmpgtsw_ref);
                cmp!(vmx_vcmpeqfp, vmx_vcmpeqfp_ref); cmp!(vmx_vcmpgefp, vmx_vcmpgefp_ref); cmp!(vmx_vcmpgtfp, vmx_vcmpgtfp_ref);
                let n = (rng(&mut s) & 31) as u32;
                vmx_vcfsx(fst, &a, n); vmx_vcfsx_ref(ex, &a, n); assert_eq!(lanes(fst), lanes(ex), "vcfsx {:x?} {}", lanes(&a), n);
                let (mut v1, mut v2) = (v, v);
                vmx_vctsxs(fst, &a, n, &mut v1); vmx_vctsxs_exact(ex, &a, n, &mut v2); assert_eq!((v1, lanes(fst)), (v2, lanes(ex)), "vctsxs {:x?} {}", lanes(&a), n);
            }
        }
    }
    #[test]
    fn moves() {
        let mut s = 0x0123_4567_89AB_CDEFu64;
        for _ in 0..200_000u32 {
            let [a, b, c] = [0; 3].map(|_| vr([rng(&mut s) as u32, rng(&mut s) as u32, rng(&mut s) as u32, rng(&mut s) as u32]));
            let (x, y, z) = (lanes(&a), lanes(&b), lanes(&c));
            let mut d: PpuVr = unsafe { core::mem::zeroed() };
            let ab: Vec<u8> = [bytes(&a), bytes(&b)].concat();
            unsafe {
                for i in 0..4 { vmx_vspltw(&mut d, &a, i); assert_eq!(lanes(&d), [x[i as usize]; 4]); }
                for i in 0..16usize { vmx_vsldoi(&mut d, &a, &b, i as u32); assert_eq!(bytes(&d)[..], ab[i..i + 16]); }
                for i in -16..16 { vmx_vspltisw(&mut d, i); assert_eq!(lanes(&d), [i as u32; 4]); }
                vmx_vmrghw(&mut d, &a, &b); assert_eq!(lanes(&d), [x[0], y[0], x[1], y[1]]);
                vmx_vmrglw(&mut d, &a, &b); assert_eq!(lanes(&d), [x[2], y[2], x[3], y[3]]);
                vmx_vand(&mut d, &a, &b); assert_eq!(lanes(&d), core::array::from_fn(|i| x[i] & y[i]));
                vmx_vandc(&mut d, &a, &b); assert_eq!(lanes(&d), core::array::from_fn(|i| x[i] & !y[i]));
                vmx_vor(&mut d, &a, &b); assert_eq!(lanes(&d), core::array::from_fn(|i| x[i] | y[i]));
                vmx_vxor(&mut d, &a, &b); assert_eq!(lanes(&d), core::array::from_fn(|i| x[i] ^ y[i]));
                vmx_vnor(&mut d, &a, &b); assert_eq!(lanes(&d), core::array::from_fn(|i| !(x[i] | y[i])));
                vmx_vsel(&mut d, &a, &b, &c); assert_eq!(lanes(&d), core::array::from_fn(|i| (x[i] & !z[i]) | (y[i] & z[i])));
            }
        }
    }
    /// The scalar helpers against the forms they replaced (checks on the operands, two steps).
    #[test]
    fn scalars() {
        use crate::*;
        fn bin(a: f64, b: f64, r: f64) -> f64 {
            if a != a { return ppu_fp_quiet(a); } if b != b { return ppu_fp_quiet(b); } if r != r { return ppu_fp_default_qnan(); } r }
        fn madd(a: f64, c: f64, b: f64, nb: i32, nr: i32) -> f64 {
            if a != a { return ppu_fp_quiet(a); } if b != b { return ppu_fp_quiet(b); } if c != c { return ppu_fp_quiet(c); }
            let r = a.mul_add(c, if nb != 0 { -b } else { b }); if r != r { return ppu_fp_default_qnan(); } if nr != 0 { -r } else { r } }
        fn frsp(b: f64) -> f64 { if b != b { return f64::from_bits(ppu_fp_quiet(b).to_bits() & !((1u64 << 29) - 1)); } (b as f32) as f64 }
        fn d(s: &mut u64) -> f64 {
            let k = rng(s);
            match k & 7 {
                0..=4 => f32::from_bits(core::hint::black_box(pat(s))) as f64,             // a single, as the title's mostly are
                5 => f64::from_bits(rng(s)),
                6 => (rng(s) as i64 >> (k >> 8 & 63)) as f64 + if k & 0x40 != 0 { 0.5 } else { 0.0 },
                _ => [f64::INFINITY, f64::NEG_INFINITY, f64::NAN, -0.0, 9.3e18, -9.223372036854775808e18, 2147483647.5, -2147483648.5][(k >> 8 & 7) as usize],
            }
        }
        let mut s = 0xFEDC_BA98_7654_3211u64;
        for _ in 0..12_000_000u32 {
            let (a, b, c) = (d(&mut s), d(&mut s), d(&mut s));
            macro_rules! eq { ($n:expr, $x:expr, $y:expr) => { let (x, y) = ($x, $y); assert!(x.to_bits() == y.to_bits() || HOST_FLOATS > 1 && x != x && y != y, "{}: {:x} {:x} {:x} -> {:x}, was {:x}", $n, a.to_bits(), b.to_bits(), c.to_bits(), x.to_bits(), y.to_bits()); } }
            eq!("fadd", ppu_fadd(a, b), bin(a, b, a + b)); eq!("fsub", ppu_fsub(a, b), bin(a, b, a - b));
            eq!("fmul", ppu_fmul(a, b), bin(a, b, a * b)); eq!("fdiv", ppu_fdiv(a, b), bin(a, b, a / b));
            eq!("fadds", ppu_fadds(a, b), ppu_fp_single(bin(a, b, a + b))); eq!("fsubs", ppu_fsubs(a, b), ppu_fp_single(bin(a, b, a - b)));
            eq!("fmuls", ppu_fmuls(a, b), ppu_fp_single(bin(a, b, a * b))); eq!("fdivs", ppu_fdivs(a, b), ppu_fp_single(bin(a, b, a / b)));
            for (nb, nr) in [(0, 0), (1, 0), (0, 1), (1, 1)] {
                eq!("fmadd", ppu_fmadd_core(a, c, b, nb, nr), madd(a, c, b, nb, nr));
                eq!("fmadds", ppu_fmadds_core(a, c, b, nb, nr), ppu_fp_single(madd(a, c, b, nb, nr)));
            }
            eq!("frsp", ppu_frsp(a), frsp(a));
            for rn in 0..2 {
                assert_eq!(ppu_f2i32(a, rn), ppu_f2i32_exact(a, rn), "f2i32 {:x} {}", a.to_bits(), rn);
                assert_eq!(ppu_f2i64(a, rn), ppu_f2i64_exact(a, rn), "f2i64 {:x} {}", a.to_bits(), rn);
            }
        }
    }
}
