// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
//! Support runtime for the Rust-lifted PowerPC (PPU) code of Twisted Metal.
//!
//! This is the Rust counterpart of the helper code the C lifter emits at the
//! top of every translation unit (`ppu_recomp.h`, the rotate/FP helpers and
//! `ppu_vmx.h`).  Every helper here is a bit-exact port of its C original and
//! is checked against it by the differential test in `tools/shapetest`.
#![allow(non_camel_case_types, non_snake_case, non_upper_case_globals)]
#![allow(clippy::all)]
// Without Rust's standard library: on a player's PC the game's code is compiled with nothing but core (tools/maker), and a data file that the program loads
// has no use for the rest. core::f64::math is the one unstable thing here (RUSTC_BOOTSTRAP in tmrs/.cargo/config.toml).
#![cfg_attr(not(test), no_std)]
#![allow(internal_features)]
#![feature(core_float_math)]

use core::f64::math as fm;
use core::sync::atomic::{fence, Ordering};

pub mod rate;
pub use rate::*;
pub mod vmx;
pub use vmx::*;

/// Who takes care of denormals and NaN in the game's arithmetic. Taking a step back is this number and a build of the game's code.
///   0: this code looks at every vector result, and at every scalar one for a NaN: the console's bits in every case.
///   1: the processor writes a denormal result as zero (MXCSR, flush to zero), so nothing looks for one. Scalars too, where the console keeps them.
///   2: and nothing looks for a NaN: it stays a NaN, but its sign and payload are the PC's (a new one has the sign bit set).
/// The game's threads switch the processor over when the last row of function_table says so (tools/lift2rs.py writes this number there; ppu_loader.cpp:
/// ppu_float_mode). Only results are flushed, never operands: the game copies structures word by word through float registers, and an operand that
/// counts as zero would turn a small whole number into 0. For the way back into memory see ppu_stfs.
pub const HOST_FLOATS: u32 = if cfg!(target_arch = "x86_64") { 2 } else { 0 };

/// 128-bit VMX/AltiVec register. Holds raw big-endian guest bytes.
#[repr(C, align(16))]
#[derive(Clone, Copy)]
pub union PpuVr {
    pub b: [u8; 16],
    pub h: [u16; 8],
    pub w: [u32; 4],
    pub d: [u64; 2],
    pub f: [f32; 4],
}

/// A vector register on its way through a processor register (tools/ipra.py, ARGS and RET).
#[cfg(target_arch = "x86_64")]
pub type V128 = core::arch::x86_64::__m128i;
#[cfg(target_arch = "x86_64")]
#[inline(always)]
pub fn v_in(x: V128) -> PpuVr {
    unsafe { core::mem::transmute::<V128, PpuVr>(x) }
}
#[cfg(target_arch = "x86_64")]
#[inline(always)]
pub fn v_out(x: PpuVr) -> V128 {
    unsafe { core::mem::transmute::<PpuVr, V128>(x) }
}
#[cfg(target_arch = "x86_64")]
#[inline(always)]
pub fn v_zero() -> V128 {
    v_out(PpuVr { d: [0; 2] })
}

/// Guest PPU thread context. Field order and types match
/// `runtime/ppu/ppu_context.h` of ps3recomp exactly.
#[repr(C)]
pub struct PpuContext {
    pub gpr: [u64; 32],
    pub fpr: [f64; 32],
    pub vr: [PpuVr; 32],
    pub cr: u32,
    pub lr: u64,
    pub ctr: u64,
    pub xer: u32,
    pub fpscr: u32,
    pub vscr: u32,
    pub cia: u64,
    pub thread_id: u64,
    pub reserve_addr: u64,
    pub reserve_value: u64,
    pub reserve_valid: i32,
    pub vrsave: u32,
}

const _: () = {
    assert!(core::mem::size_of::<PpuVr>() == 16);
    assert!(core::mem::size_of::<PpuContext>() == 1104);
    assert!(core::mem::offset_of!(PpuContext, vr) == 512);
    assert!(core::mem::offset_of!(PpuContext, cr) == 1024);
    assert!(core::mem::offset_of!(PpuContext, lr) == 1032);
    assert!(core::mem::offset_of!(PpuContext, xer) == 1048);
    assert!(core::mem::offset_of!(PpuContext, cia) == 1064);
    assert!(core::mem::offset_of!(PpuContext, vrsave) == 1100);
};

/// A lifted guest function. Returns 0, or the address of the lifted function
/// control tail-jumps to (the caller keeps calling until it gets 0). This is
/// the register-passed form of the C lifter's `g_trampoline_fn` slot.
pub type GuestFn = unsafe extern "C" fn(*mut PpuContext) -> usize;
/// The C-visible form of a lifted function (what the runtime's function table
/// and the HLE layer call).
pub type CFn = unsafe extern "C" fn(*mut PpuContext);

/// Call a lifted function and run its chain of tail jumps to completion.
#[inline(always)]
pub unsafe fn call(f: GuestFn, ctx: *mut PpuContext) {
    let mut t = f(ctx);
    while t != 0 {
        let g: GuestFn = core::mem::transmute::<usize, GuestFn>(t);
        t = g(ctx);
    }
}

/// A function's entry for calls through pointers: the calling convention of the functions among themselves.
pub type SvFn = unsafe extern "sysv64" fn(*mut PpuContext);

/// Entry-table record, layout of the C `func_entry`.
#[repr(C)]
pub struct FuncEntry {
    pub addr: u64,
    pub func: Option<CFn>,
    pub name: *const u8,
}
unsafe impl Sync for FuncEntry {}

// ---------------------------------------------------------------------------
// Runtime imports (ps3recomp, C).
// ---------------------------------------------------------------------------
extern "C" {
    pub static mut vm_base: *mut u8;

    #[link_name = "vm_write8"]
    fn c_vm_write8(addr: u64, val: u8);
    #[link_name = "vm_write16"]
    fn c_vm_write16(addr: u64, val: u16);
    #[link_name = "vm_write32"]
    fn c_vm_write32(addr: u64, val: u32);
    #[link_name = "vm_write64"]
    fn c_vm_write64(addr: u64, val: u64);

    pub fn ppu_stwcx32(addr: u64, expected: u32, val: u32) -> i32;
    pub fn ppu_stdcx64(addr: u64, expected: u64, val: u64) -> i32;
    pub fn ppu_timebase_now() -> u64;
    pub fn lv2_syscall(ctx: *mut PpuContext);
    pub fn ps3_indirect_call(ctx: *mut PpuContext);
    pub fn ps3_indirect_call_to(ctx: *mut PpuContext, target: u32);
    pub fn ps3_hle_call(nid: u32, ctx: *mut PpuContext);
    /// Says that code was reached that nothing should reach (twistedmetal/src/tm_gamefile.cpp).
    fn ppu_dead_end(ctx: *mut PpuContext);
    fn exp2f(x: f32) -> f32;
    fn pow(x: f64, y: f64) -> f64;
    /// Guest address / 4 -> the function there, for the first 16 MB (ppu_loader.cpp): 0 = none, the top bit set = a
    /// `SvFn`, else a `CFn`.
    static mut g_ppu_icall_tab: *const usize;
}

#[inline(always)]
pub unsafe fn vm_base_ptr() -> *mut u8 {
    (&raw const vm_base).read()
}

// ---------------------------------------------------------------------------
// Guest loads and stores.
//
// The harness reserves all four gigabytes a guest address can name (plus 64 KB), so every address
// is valid and a load is a load: no range check, no alignment check, nothing to look up. Loads used
// to make an exception for one word, the graphics REF register (reading it published a fence): no
// code of this title reads it (PS3_REFPOLL_LOG, 2026-12-21: boot, menus, loading, a match), and the
// 60 Hz ticker publishes the fences anyway.
//
// A store has one question to ask: must somebody else hear of it? The answer is one byte for each
// 128-byte line, in a table that lies directly below guest memory (`LINE_FLAGS` bytes; the C side
// is vm_line_flags_init in ppu_loader.cpp). Flagged lines: those an SPU has reserved (the store
// must break the reservation), the null page (dropped and reported), 0xE0000000 and up (SPU
// registers), the graphics PUT word, and every line while a store diagnostic is armed. Those go
// to the C function; everything else is stored in place.
//
// The accesses are volatile: the title's threads wait for each other by reading a word in a loop,
// and such a read must happen every time. The address may be odd (PowerPC allows it), hence the
// packed wrapper: the compiler must not conclude that an address is aligned from the access.
// ---------------------------------------------------------------------------
pub const LINE_FLAGS: usize = 0x0200_0000;

#[derive(Clone, Copy)]
pub struct Mm {
    pub vb: *mut u8,
}
#[inline(always)]
pub unsafe fn mm_take() -> Mm {
    Mm { vb: (&raw const vm_base).read() }
}
#[repr(C, packed)]
struct Un<T>(T);

#[inline(always)]
unsafe fn ld<T: Copy>(m: &Mm, a: u64) -> T {
    (m.vb.add(a as u32 as usize) as *const Un<T>).read_volatile().0
}
#[inline(always)]
unsafe fn st<T: Copy>(m: &Mm, a: u64, v: T) {
    // Not through the packed wrapper: a volatile write of a structure goes by way of a copy on the stack (written there, read
    // back, then stored; seen in the machine code, 2026-12-21), two more memory accesses for every store of the game. x86 stores
    // a word at any address with the same instruction; 16 bytes only ever go to a multiple of 16 (stvx clears the low bits).
    (m.vb.add(a as u32 as usize) as *mut T).write_volatile(v)
}
/// The line of `a` is flagged: the store belongs to the C function.
#[inline(always)]
unsafe fn flagged(m: &Mm, a: u64) -> bool {
    m.vb.wrapping_sub(LINE_FLAGS).wrapping_add((a as u32 >> 7) as usize).read_volatile() != 0
}

#[cold]
#[inline(never)]
unsafe fn wr8_slow(a: u64, v: u8) {
    c_vm_write8(a, v)
}
#[cold]
#[inline(never)]
unsafe fn wr16_slow(a: u64, v: u16) {
    c_vm_write16(a, v)
}
#[cold]
#[inline(never)]
unsafe fn wr32_slow(a: u64, v: u32) {
    c_vm_write32(a, v)
}
#[cold]
#[inline(never)]
unsafe fn wr64_slow(a: u64, v: u64) {
    c_vm_write64(a, v)
}

#[inline(always)]
pub unsafe fn vm_read8(m: &Mm, a: u64) -> u8 {
    ld::<u8>(m, a)
}
#[inline(always)]
pub unsafe fn vm_read16(m: &Mm, a: u64) -> u16 {
    ld::<u16>(m, a).swap_bytes()
}
#[inline(always)]
pub unsafe fn vm_read32(m: &Mm, a: u64) -> u32 {
    ld::<u32>(m, a).swap_bytes()
}
#[inline(always)]
pub unsafe fn vm_read64(m: &Mm, a: u64) -> u64 {
    ld::<u64>(m, a).swap_bytes()
}
#[inline(always)]
pub unsafe fn vm_write8(m: &Mm, a: u64, v: u8) {
    if flagged(m, a) {
        return wr8_slow(a, v);
    }
    st(m, a, v)
}
#[inline(always)]
pub unsafe fn vm_write16(m: &Mm, a: u64, v: u16) {
    if flagged(m, a) {
        return wr16_slow(a, v);
    }
    st(m, a, v.swap_bytes())
}
#[inline(always)]
pub unsafe fn vm_write32(m: &Mm, a: u64, v: u32) {
    if flagged(m, a) {
        return wr32_slow(a, v);
    }
    st(m, a, v.swap_bytes())
}
#[inline(always)]
pub unsafe fn vm_write64(m: &Mm, a: u64, v: u64) {
    if flagged(m, a) {
        return wr64_slow(a, v);
    }
    st(m, a, v.swap_bytes())
}

// Raw (guest byte order) accesses: VM_RAW_LD / VM_RAW_ST and the 16-byte forms.
#[inline(always)]
pub unsafe fn vm_raw_ld32(m: &Mm, a: u64) -> u32 {
    ld(m, a)
}
#[inline(always)]
pub unsafe fn vm_raw_ld64(m: &Mm, a: u64) -> u64 {
    ld(m, a)
}
#[inline(always)]
pub unsafe fn vm_raw_ld16w(m: &Mm, a: u64) -> u16 {
    ld(m, a)
}
#[inline(always)]
pub unsafe fn vm_raw_ld8(m: &Mm, a: u64) -> u8 {
    ld(m, a)
}
#[inline(always)]
pub unsafe fn vm_raw_st32(m: &Mm, a: u64, v: u32) {
    st(m, a, v)
}
#[inline(always)]
pub unsafe fn vm_raw_st64(m: &Mm, a: u64, v: u64) {
    st(m, a, v)
}
#[inline(always)]
pub unsafe fn vm_raw_st16w(m: &Mm, a: u64, v: u16) {
    st(m, a, v)
}
#[inline(always)]
pub unsafe fn vm_raw_st8(m: &Mm, a: u64, v: u8) {
    st(m, a, v)
}
/// lvx: 16 raw bytes, quadword-aligned address. In two halves: the title passes vectors by value as
/// two doublewords, writes them out and reads them back whole, and the processor hands stores on to
/// a load only when one store holds all of it. Written as the two instructions: left to the
/// compiler, the halves lived (and were spilled) separately and met somewhere later.
#[inline(always)]
pub unsafe fn vm_raw_ld16(m: &Mm, dst: *mut u8, a: u64) {
    use core::arch::x86_64::*;
    let x: __m128i;
    core::arch::asm!("vmovq {x}, qword ptr [{b} + {i}]", "vmovhps {x}, {x}, qword ptr [{b} + {i} + 8]",
        x = out(xmm_reg) x, b = in(reg) m.vb, i = in(reg) a as u32 as u64, options(readonly, nostack, preserves_flags));
    _mm_storeu_si128(dst as *mut __m128i, x);
}
/// stvx: one store (a load of either half of it is handed on).
#[inline(always)]
pub unsafe fn vm_raw_st16(m: &Mm, a: u64, src: *const u8) {
    #[cfg(target_arch = "x86_64")]
    {
        use core::arch::x86_64::*;
        st::<__m128i>(m, a, _mm_loadu_si128(src as *const __m128i));
    }
    #[cfg(not(target_arch = "x86_64"))]
    {
        st::<u64>(m, a, (src as *const u64).read_unaligned());
        st::<u64>(m, a.wrapping_add(8), (src.add(8) as *const u64).read_unaligned());
    }
}

/// C `memcpy` as the lifted statements use it (small fixed sizes, type punning).
#[inline(always)]
pub unsafe fn memcpy(dst: *mut u8, src: *const u8, n: usize) {
    core::ptr::copy(src, dst, n)
}
#[inline(always)]
pub unsafe fn memset(dst: *mut u8, v: i32, n: usize) {
    core::ptr::write_bytes(dst, v as u8, n)
}

#[inline(always)]
pub fn fence_acquire() {
    fence(Ordering::Acquire)
}
#[inline(always)]
pub fn fence_release() {
    fence(Ordering::Release)
}
#[inline(always)]
pub fn fence_acq_rel() {
    fence(Ordering::AcqRel)
}
#[inline(always)]
pub fn fence_seq_cst() {
    fence(Ordering::SeqCst)
}

// ---------------------------------------------------------------------------
// Float -> int conversion per Book I 4.6.7.
// ---------------------------------------------------------------------------
// The host's own conversion gives i64::MIN for a NaN and for anything a 64-bit integer cannot
// hold; every other answer is the PowerPC's. The rest (`*_exact`) is the rule book.
#[inline(always)]
fn host_f2i64(v: f64, rn: i32) -> i64 {
    #[cfg(target_arch = "x86_64")]
    unsafe {
        use core::arch::x86_64::*;
        if rn != 0 { _mm_cvtsd_si64(_mm_set_sd(v)) } else { _mm_cvttsd_si64(_mm_set_sd(v)) }
    }
    #[cfg(not(target_arch = "x86_64"))]
    {
        let r = if rn != 0 { fm::round_ties_even(v) } else { fm::trunc(v) };
        if r >= -9223372036854775808.0 && r < 9223372036854775808.0 { r as i64 } else { i64::MIN }
    }
}
#[inline(always)]
pub fn ppu_f2i32(v: f64, rn: i32) -> u32 {
    let i = host_f2i64(v, rn);
    if i as i32 as i64 == i {
        return i as i32 as u32;
    }
    ppu_f2i32_exact(v, rn)
}
#[inline(always)]
pub fn ppu_f2i64(v: f64, rn: i32) -> u64 {
    let i = host_f2i64(v, rn);
    if i != i64::MIN {
        return i as u64;
    }
    ppu_f2i64_exact(v, rn)
}
#[cold]
#[inline(never)]
pub fn ppu_f2i32_exact(v: f64, rn: i32) -> u32 {
    if v != v {
        return 0x8000_0000;
    }
    let r = if rn != 0 { fm::round_ties_even(v) } else { fm::trunc(v) };
    if r >= 2147483647.0 {
        return 0x7FFF_FFFF;
    }
    if r <= -2147483648.0 {
        return 0x8000_0000;
    }
    (r as i32) as u32
}
#[cold]
#[inline(never)]
pub fn ppu_f2i64_exact(v: f64, rn: i32) -> u64 {
    if v != v {
        return 0x8000_0000_0000_0000;
    }
    let r = if rn != 0 { fm::round_ties_even(v) } else { fm::trunc(v) };
    if r >= 9223372036854775807.0 {
        return 0x7FFF_FFFF_FFFF_FFFF;
    }
    if r <= -9223372036854775808.0 {
        return 0x8000_0000_0000_0000;
    }
    (r as i64) as u64
}

// ---------------------------------------------------------------------------
// PPC FP NaN semantics (Book I 4.6.5.2).
// ---------------------------------------------------------------------------
#[inline(always)]
pub fn ppu_fp_quiet(x: f64) -> f64 {
    f64::from_bits(x.to_bits() | 0x0008_0000_0000_0000)
}
#[inline(always)]
pub fn ppu_fp_default_qnan() -> f64 {
    f64::from_bits(0x7FF8_0000_0000_0000)
}
// A NaN operand always gives a NaN result, so one look at the result decides whether any of this
// matters. (Checking the operands as well cost each addition three compares.) The single-precision
// forms (`...s`) round in the same step: with the check on the rounded value nothing stands between
// the operation and the rounding, and the compiler uses the host's single-precision instruction
// where both operands are singles.
#[inline(always)]
fn fp_nan(a: f64, b: f64) -> f64 {
    if a != a {
        ppu_fp_quiet(a)
    } else if b != b {
        ppu_fp_quiet(b)
    } else {
        ppu_fp_default_qnan()
    }
}
#[inline(always)]
pub fn ppu_fp_bin(a: f64, b: f64, r: f64) -> f64 {
    if HOST_FLOATS < 2 && r != r {
        return fp_nan(a, b);
    }
    r
}
#[inline(always)]
fn fp_bins(a: f64, b: f64, r: f32) -> f64 {
    (if HOST_FLOATS < 2 && r != r { fp_nan(a, b) as f32 } else { r }) as f64
}
#[inline(always)]
pub fn ppu_fadd(a: f64, b: f64) -> f64 {
    ppu_fp_bin(a, b, a + b)
}
#[inline(always)]
pub fn ppu_fsub(a: f64, b: f64) -> f64 {
    ppu_fp_bin(a, b, a - b)
}
#[inline(always)]
pub fn ppu_fmul(a: f64, b: f64) -> f64 {
    ppu_fp_bin(a, b, a * b)
}
#[inline(always)]
pub fn ppu_fdiv(a: f64, b: f64) -> f64 {
    ppu_fp_bin(a, b, a / b)
}
#[inline(always)]
pub fn ppu_fadds(a: f64, b: f64) -> f64 {
    fp_bins(a, b, (a + b) as f32)
}
#[inline(always)]
pub fn ppu_fsubs(a: f64, b: f64) -> f64 {
    fp_bins(a, b, (a - b) as f32)
}
#[inline(always)]
pub fn ppu_fmuls(a: f64, b: f64) -> f64 {
    fp_bins(a, b, (a * b) as f32)
}
#[inline(always)]
pub fn ppu_fdivs(a: f64, b: f64) -> f64 {
    fp_bins(a, b, (a / b) as f32)
}
#[inline(always)]
fn fp_nan3(a: f64, b: f64, c: f64) -> f64 {
    if a != a {
        ppu_fp_quiet(a)
    } else {
        fp_nan(b, c)
    }
}
/// FRT = (neg_res ? - : +)([FRA*FRC] + (neg_b ? -FRB : FRB)), fused.
#[inline(always)]
pub fn ppu_fmadd_core(a: f64, c: f64, b: f64, neg_b: i32, neg_res: i32) -> f64 {
    let r = fm::mul_add(a, c, if neg_b != 0 { -b } else { b });
    if HOST_FLOATS < 2 && r != r {
        return fp_nan3(a, b, c);
    }
    if neg_res != 0 { -r } else { r }
}
/// The same, rounded to single.
#[inline(always)]
pub fn ppu_fmadds_core(a: f64, c: f64, b: f64, neg_b: i32, neg_res: i32) -> f64 {
    let r = fm::mul_add(a, c, if neg_b != 0 { -b } else { b }) as f32;
    (if HOST_FLOATS < 2 && r != r {
        fp_nan3(a, b, c) as f32
    } else if neg_res != 0 {
        -r
    } else {
        r
    }) as f64
}
#[inline(always)]
pub fn ppu_fp_single(r: f64) -> f64 {
    (r as f32) as f64
}
/// stfs: the register rounded to single, as a word. Under flush to zero the host's rounding gives 0 for everything below the smallest normal single,
/// also for a whole number on its way through a float register (0x2A is 5.9e-44): those take their bits from an integer conversion, which rounds the same.
#[inline(always)]
pub fn ppu_stfs(d: f64) -> u32 {
    let t = (d as f32).to_bits();
    if HOST_FLOATS != 0 && t << 1 == 0 && d.to_bits() << 1 != 0 {
        return stfs_small(d);
    }
    t
}
#[cold]
#[inline(never)]
fn stfs_small(d: f64) -> u32 {
    // times 2^149: how many of the smallest singles it is
    let n = ppu_f2i32(fabs(d) * f64::from_bits((1023 + 149) << 52), 1);
    ((d.to_bits() >> 32) as u32 & 0x8000_0000) | n
}
/// Rounding a NaN on the host quiets it and drops the low payload bits, as frsp does.
#[inline(always)]
pub fn ppu_frsp(b: f64) -> f64 {
    (b as f32) as f64
}

// FPSCR (Book I 4.2.2).
#[inline(always)]
pub fn ppu_fpscr_sum(mut f: u32) -> u32 {
    f &= !0x6000_0000u32;
    if f & 0x01F8_0700 != 0 {
        f |= 0x2000_0000;
    }
    if (f >> 22) & f & 0xF8 != 0 {
        f |= 0x4000_0000;
    }
    f
}
#[inline(always)]
pub unsafe fn ppu_mtfsb(ctx: *mut PpuContext, bt: i32, set: i32) {
    let m: u32 = 0x8000_0000u32.wrapping_shr(bt as u32);
    if bt == 1 || bt == 2 {
        return;
    }
    if set != 0 {
        if (*ctx).fpscr & m == 0 && (m & 0x1FF8_0700) != 0 {
            (*ctx).fpscr |= 0x8000_0000;
        }
        (*ctx).fpscr |= m;
    } else {
        (*ctx).fpscr &= !m;
    }
    (*ctx).fpscr = ppu_fpscr_sum((*ctx).fpscr);
}
#[inline(always)]
pub unsafe fn ppu_mtfsf(ctx: *mut PpuContext, flm: u32, v: u32) {
    let mut m: u32 = 0;
    let mut i = 0u32;
    while i < 8 {
        if flm & (0x80u32 >> i) != 0 {
            m |= 0xF000_0000u32 >> (4 * i);
        }
        i += 1;
    }
    (*ctx).fpscr = ppu_fpscr_sum(((*ctx).fpscr & !m) | (v & m));
}
#[inline(always)]
pub unsafe fn ppu_mcrfs(ctx: *mut PpuContext, bfa: i32) -> u32 {
    let sh: u32 = (28i32.wrapping_sub(4i32.wrapping_mul(bfa))) as u32;
    let field = ((*ctx).fpscr.wrapping_shr(sh)) & 0xF;
    (*ctx).fpscr = ppu_fpscr_sum((*ctx).fpscr & !(0x9FF8_0700u32 & (0xFu32.wrapping_shl(sh))));
    field
}

// ---------------------------------------------------------------------------
// AltiVec lane load/store with per-lane byte swap.
// ---------------------------------------------------------------------------
#[inline(always)]
pub fn ppu_vbswap32(x: u32) -> u32 {
    x.swap_bytes()
}
#[inline(always)]
pub unsafe fn ppu_vldf4(v: *const u8, o: *mut f32) {
    for i in 0..4 {
        let b = (v.add(i * 4) as *const u32).read_unaligned().swap_bytes();
        o.add(i).write(f32::from_bits(b));
    }
}
#[inline(always)]
pub unsafe fn ppu_vstf4(v: *mut u8, inp: *const f32) {
    for i in 0..4 {
        let b = inp.add(i).read().to_bits().swap_bytes();
        (v.add(i * 4) as *mut u32).write_unaligned(b);
    }
}
#[inline(always)]
pub unsafe fn ppu_vldu4(v: *const u8, o: *mut u32) {
    for i in 0..4 {
        o.add(i).write((v.add(i * 4) as *const u32).read_unaligned().swap_bytes());
    }
}
#[inline(always)]
pub unsafe fn ppu_vstu4(v: *mut u8, inp: *const u32) {
    for i in 0..4 {
        (v.add(i * 4) as *mut u32).write_unaligned(inp.add(i).read().swap_bytes());
    }
}

// ---------------------------------------------------------------------------
// Integer helpers.
// ---------------------------------------------------------------------------
#[inline(always)]
pub fn ppc_mulhd(a: i64, b: i64) -> i64 {
    (((a as i128) * (b as i128)) >> 64) as i64
}
#[inline(always)]
pub fn ppc_mulhdu(a: u64, b: u64) -> u64 {
    (((a as u128) * (b as u128)) >> 64) as u64
}
#[inline(always)]
pub fn clz32(x: u32) -> i32 {
    x.leading_zeros() as i32
}
#[inline(always)]
pub fn clz64(x: u64) -> i32 {
    x.leading_zeros() as i32
}

#[inline(always)]
pub fn ppc_rlw64(rs: u64, sh: i32, mb: i32, me: i32, ra: u64, insert: i32) -> u64 {
    let w = rs as u32;
    let rw = w.rotate_left((sh & 31) as u32);
    let r = ((rw as u64) << 32) | rw as u64;
    let x = (mb + 32) as u32;
    let y = (me + 32) as u32;
    let m: u64 = if x <= y {
        (!0u64).wrapping_shr(x) & (!0u64).wrapping_shl(63u32.wrapping_sub(y))
    } else {
        (!0u64).wrapping_shr(x) | (!0u64).wrapping_shl(63u32.wrapping_sub(y))
    };
    if insert != 0 {
        (r & m) | (ra & !m)
    } else {
        r & m
    }
}
#[inline(always)]
fn mask32(mb: i32, me: i32) -> u32 {
    if mb <= me {
        (u32::MAX.wrapping_shr(mb as u32)) & (u32::MAX.wrapping_shl((31 - me) as u32))
    } else {
        (u32::MAX.wrapping_shr(mb as u32)) | (u32::MAX.wrapping_shl((31 - me) as u32))
    }
}
#[inline(always)]
pub fn ppc_rlwinm(rs: u32, sh: i32, mb: i32, me: i32) -> u32 {
    rs.rotate_left((sh & 31) as u32) & mask32(mb, me)
}
#[inline(always)]
pub fn ppc_rlwimi(ra: u32, rs: u32, sh: i32, mb: i32, me: i32) -> u32 {
    let mask = mask32(mb, me);
    (rs.rotate_left((sh & 31) as u32) & mask) | (ra & !mask)
}
#[inline(always)]
pub fn ppc_rotl64(v: u64, n: i32) -> u64 {
    v.rotate_left((n & 63) as u32)
}
#[inline(always)]
pub fn ppc_mask64(mb: i32, me: i32) -> u64 {
    if mb <= me {
        let mut mask = if mb == 0 { !0u64 } else { (!0u64).wrapping_shr(mb as u32) };
        mask &= if me == 63 { !0u64 } else { (!0u64).wrapping_shl((63 - me) as u32) };
        mask
    } else {
        (!0u64).wrapping_shr(mb as u32) | (!0u64).wrapping_shl((63 - me) as u32)
    }
}
#[inline(always)]
pub fn ppc_rldicl(rs: u64, sh: i32, mb: i32) -> u64 {
    ppc_rotl64(rs, sh) & ppc_mask64(mb, 63)
}
#[inline(always)]
pub fn ppc_rldicr(rs: u64, sh: i32, me: i32) -> u64 {
    ppc_rotl64(rs, sh) & ppc_mask64(0, me)
}
#[inline(always)]
pub fn ppc_rldic(rs: u64, sh: i32, mb: i32) -> u64 {
    let me = 63 - sh;
    ppc_rotl64(rs, sh) & ppc_mask64(mb, me)
}
#[inline(always)]
pub fn ppc_rldimi(ra: u64, rs: u64, sh: i32, mb: i32) -> u64 {
    let me = 63 - sh;
    let mask = ppc_mask64(mb, me);
    (ppc_rotl64(rs, sh) & mask) | (ra & !mask)
}
#[inline(always)]
pub unsafe fn ppc_sraw(xer: *mut u32, rs: i32, n: i32) -> i64 {
    let sh = n & 0x3F;
    let so: u32 = if sh == 0 {
        0
    } else if sh >= 32 {
        rs as u32
    } else {
        (rs as u32) & ((1u32 << sh) - 1)
    };
    let ca: u32 = if rs < 0 && so != 0 { 1 } else { 0 };
    *xer = (*xer & !(1u32 << 29)) | (ca << 29);
    (if sh >= 32 { rs >> 31 } else { rs >> sh }) as i64
}
#[inline(always)]
pub unsafe fn ppc_srad(xer: *mut u32, rs: i64, n: i32) -> i64 {
    let sh = n & 0x7F;
    let so: u64 = if sh == 0 {
        0
    } else if sh >= 64 {
        rs as u64
    } else {
        (rs as u64) & ((1u64 << sh) - 1)
    };
    let ca: u32 = if rs < 0 && so != 0 { 1 } else { 0 };
    *xer = (*xer & !(1u32 << 29)) | (ca << 29);
    if sh >= 64 {
        rs >> 63
    } else {
        rs >> sh
    }
}

#[inline(always)]
pub fn sqrt(x: f64) -> f64 {
    fm::sqrt(x)
}
#[inline(always)]
pub fn fabs(x: f64) -> f64 {
    x.abs()
}

// ---------------------------------------------------------------------------
// Forms used by the code tools/ipra.py writes: the carry bit in a variable of its own, and the
// default of a jump table (or the way on after a call that never returns).
// ---------------------------------------------------------------------------
#[inline(always)]
pub unsafe fn ppc_sraw_ca(ca: *mut u32, rs: i32, n: i32) -> i64 {
    let mut xer = 0u32;
    let r = ppc_sraw(&mut xer, rs, n);
    *ca = xer >> 29;
    r
}
#[inline(always)]
pub unsafe fn ppc_srad_ca(ca: *mut u32, rs: i64, n: i32) -> i64 {
    let mut xer = 0u32;
    let r = ppc_srad(&mut xer, rs, n);
    *ca = xer >> 29;
    r
}
/// Never reached in a correct run. The program reports it (the first few times) and the function returns.
#[cold]
#[inline(never)]
pub unsafe extern "C" fn switch_fallback(ctx: *mut PpuContext) -> usize {
    ppu_dead_end(ctx);
    0
}

/// A call through a pointer (bctrl): the target is in ctr.
#[inline(always)]
pub unsafe fn icall(ctx: *mut PpuContext) {
    let i = ((*ctx).ctr as u32).rotate_right(2) as usize; // (an address that is no multiple of 4 is out of range)
    if i < 0x0100_0000 >> 2 {
        let f = *(&raw const g_ppu_icall_tab).read().add(i);
        if (f as isize) < 0 {
            core::mem::transmute::<usize, SvFn>(f & (usize::MAX >> 1))(ctx);
            return;
        }
        if f != 0 {
            core::mem::transmute::<usize, CFn>(f)(ctx);
            return;
        }
    }
    ps3_indirect_call(ctx);
}
