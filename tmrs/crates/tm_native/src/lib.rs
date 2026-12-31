// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
// The scene-draw interpreter of EBOOT 1.06 (0x003BC248) in native Rust. Translated on 2026-12-21 from the 1.00 version
// (git history; tools/tm_native_106.py did it): interpreter code and handlers +0xC260, opcode table and plane set +0x10180,
// its bss state +0x2E100 -- all 29 table slots, KONST and the interpreter checked against both ELFs. Comments below may
// still name 1.00 addresses.
//! Native Rust for the title's scene-draw interpreter, guest func_003BC248.
//!
//! What it is (Ghidra decompile + the lifted code): every drawable object carries a small
//! byte-code program. func_003BC248(f1 lod, r3 object, r4 world matrix, r6 byte) copies the
//! matrix to slot 0 of a matrix stack at 0x017680C0 (0x40 a slot), puts the matrix' scale
//! (|row 0|) in 0x017688C0, tests the object's bounding sphere (object+0x10) against the view
//! planes at 0x01768B80 (which plane sets: the word at 0x00F51BF4), and when it is in view runs
//! the program. One opcode byte at pc picks a handler from the table at 0x00F51B80 (OPD
//! pointers); a handler takes pc in r3 and returns the next pc, 0 ending the block. The end of
//! a block pops the repeat stack at 0x01767CC0 (0x20 a frame, depth at 0x01768AC0); the state
//! the frames save is at 0x01768AD0..0x01768AEF.
//!
//! The lifted function stores and reloads ~40 guest registers around every opcode's indirect
//! call and finds the handler through a hash table. Here the loop and the small opcodes run in
//! host registers and the big handlers are called directly. Every guest load and store and
//! every vector operation is the one the lifted code does, with the same helpers in the same
//! order, so the results are bit-identical; TM_NATIVE_SCENE=2 (set-up and culling) and =3
//! (each native opcode) check that against the lifted code while the game runs.
#![allow(clippy::all, non_snake_case, unused_unsafe)]
use core::sync::atomic::{AtomicU32, Ordering};
use ppu_rt::*;

type V = PpuVr;
const Z: V = PpuVr { d: [0, 0] };

const DEPTH: u64 = 0x0176_8AC0; // repeat-stack depth
const FRAMES: u64 = 0x0176_7CC0; // repeat stack, 0x20 a frame
const S: u64 = 0x0176_8AD0; // interpreter state (a frame's worth)
const MAT: u64 = 0x0176_80C0; // matrix stack, 0x40 a slot
const SCALE: u64 = 0x0176_88C0; // matrix scale per slot, 0x10 a slot
const PLANES: u64 = 0x0176_8B80; // view plane sets, 0x80 a set
const LODFLAG: u64 = 0x0176_8B10;
const DRAWMASK: u64 = 0x0176_8E14;
const TABLE: u64 = 0x00F5_1B80; // opcode -> handler OPD
const PLANESET: u64 = 0x00F5_1BF4;
const KONST: u64 = 0x003B_C220; // the function's constants (vperm masks, 1.0, 0.5)
/// everything the small opcodes may write: frames, matrix stack, scales, depth, state, lod flag
const REG_LO: u64 = FRAMES;
const REG_N: usize = (LODFLAG + 0x10 - FRAMES) as usize;

extern "C" {
    #[link_name = "?func_003BC248_lifted@@YAXPEAUppu_context@@@Z"]
    fn func_003BC248_lifted(ctx: *mut PpuContext);
    #[link_name = "?func_003C0818@@YAXPEAUppu_context@@@Z"]
    fn func_003C0818(ctx: *mut PpuContext);
    #[link_name = "?func_003BFAB0@@YAXPEAUppu_context@@@Z"]
    fn func_003BFAB0(ctx: *mut PpuContext);
    #[link_name = "?func_003BF724@@YAXPEAUppu_context@@@Z"]
    fn func_003BF724(ctx: *mut PpuContext);
    #[link_name = "?func_003BD524@@YAXPEAUppu_context@@@Z"]
    fn func_003BD524(ctx: *mut PpuContext);
    #[link_name = "?func_003BF850@@YAXPEAUppu_context@@@Z"]
    fn func_003BF850(ctx: *mut PpuContext);
    #[link_name = "?func_003BE9D8@@YAXPEAUppu_context@@@Z"]
    fn func_003BE9D8(ctx: *mut PpuContext);
    #[link_name = "?func_003C1210@@YAXPEAUppu_context@@@Z"]
    fn func_003C1210(ctx: *mut PpuContext);
    #[link_name = "?func_003C0DE0@@YAXPEAUppu_context@@@Z"]
    fn func_003C0DE0(ctx: *mut PpuContext);
    #[link_name = "?func_003BFC48@@YAXPEAUppu_context@@@Z"]
    fn func_003BFC48(ctx: *mut PpuContext);
    #[link_name = "?func_003C0B80@@YAXPEAUppu_context@@@Z"]
    fn func_003C0B80(ctx: *mut PpuContext);
    #[link_name = "?func_003C1388@@YAXPEAUppu_context@@@Z"]
    fn func_003C1388(ctx: *mut PpuContext);
    #[link_name = "?func_003C1738@@YAXPEAUppu_context@@@Z"]
    fn func_003C1738(ctx: *mut PpuContext);
    #[link_name = "?func_003BD888@@YAXPEAUppu_context@@@Z"]
    fn func_003BD888(ctx: *mut PpuContext);
    #[link_name = "?func_003BDAF0@@YAXPEAUppu_context@@@Z"]
    fn func_003BDAF0(ctx: *mut PpuContext);
    #[link_name = "?func_003BE348@@YAXPEAUppu_context@@@Z"]
    fn func_003BE348(ctx: *mut PpuContext);
    #[link_name = "?func_003C0A2C@@YAXPEAUppu_context@@@Z"]
    fn func_003C0A2C(ctx: *mut PpuContext);
    #[link_name = "?func_003BFEF0@@YAXPEAUppu_context@@@Z"]
    fn func_003BFEF0(ctx: *mut PpuContext);
}

// --------------------------------------------------------------------------- guest access
#[inline(always)]
unsafe fn rd8(m: &Mm, a: u64) -> u64 { vm_read8(m, a) as u64 }
#[inline(always)]
unsafe fn rd16(m: &Mm, a: u64) -> u64 { vm_read16(m, a) as u64 }
#[inline(always)]
unsafe fn rd32(m: &Mm, a: u64) -> u64 { vm_read32(m, a) as u64 }
#[inline(always)]
unsafe fn wr8(m: &Mm, a: u64, v: u64) { vm_write8(m, a, v as u8) }
#[inline(always)]
unsafe fn wr32(m: &Mm, a: u64, v: u64) { vm_write32(m, a, v as u32) }
#[inline(always)]
unsafe fn wr64(m: &Mm, a: u64, v: u64) { vm_write64(m, a, v) }
#[inline(always)]
unsafe fn lvx(a: u64) -> V { let mut v = Z; vm_raw_ld16(&mm_take(), v.b.as_mut_ptr(), a & !0xF); v }
#[inline(always)]
unsafe fn stvx(a: u64, v: &V) { vm_raw_st16(&mm_take(), a & !0xF, v.b.as_ptr()) }
#[inline(always)]
unsafe fn lvlx(a: u64) -> V { let mut v = Z; vmx_lvlx(&mm_take(), &mut v, a); v }
#[inline(always)]
unsafe fn splat(v: &V, i: usize) -> V { let x = v.w[i]; PpuVr { w: [x, x, x, x] } }
/// vmaddfp as the lifted call vmx_vmaddfp(d, a, b, c) has it: a*c + b
#[inline(always)]
unsafe fn madd(a: &V, b: &V, c: &V, s: u32) -> V { let mut d = Z; vmx_vmaddfp(&mut d, a, b, c, s); d }
#[inline(always)]
unsafe fn nmsub(a: &V, b: &V, c: &V, s: u32) -> V { let mut d = Z; vmx_vnmsubfp(&mut d, a, b, c, s); d }
#[inline(always)]
unsafe fn add(a: &V, b: &V, s: u32) -> V { let mut d = Z; vmx_vaddfp(&mut d, a, b, s); d }
#[inline(always)]
unsafe fn sub(a: &V, b: &V, s: u32) -> V { let mut d = Z; vmx_vsubfp(&mut d, a, b, s); d }
#[inline(always)]
unsafe fn vmin(a: &V, b: &V, s: u32) -> V { let mut d = Z; vmx_vminfp(&mut d, a, b, s); d }
#[inline(always)]
unsafe fn perm(a: &V, b: &V, c: &V) -> V { let mut d = Z; vmx_vperm(&mut d, a, b, c); d }
#[inline(always)]
unsafe fn rsqrte(b: &V, s: u32) -> V { let mut d = Z; vmx_vrsqrtefp(&mut d, b, s); d }
#[inline(always)]
unsafe fn vand(a: &V, b: &V) -> V { PpuVr { d: [a.d[0] & b.d[0], a.d[1] & b.d[1]] } }
/// lfs + stfs the way the lifted statements do it (single -> double -> single)
#[inline(always)]
fn sfp(x: u64) -> u64 { ppu_stfs(f32::from_bits(x as u32) as f64) as u64 }
#[inline(always)]
fn lo32(x: u64) -> u64 { ppc_rldicl(x, 0, 32) }

// --------------------------------------------------------------------------- set-up + culling
/// func_003BC248 from its entry to the first opcode (0x3BC248..0x3BC53C): the matrix to slot 0,
/// its scale, the bounding sphere against the view planes, the state. The program's first pc,
/// or None when the object is not drawn (the function returns 0).
unsafe fn scene_setup_exact(m: &Mm, ctx: *mut PpuContext) -> Option<u64> {
    let s = (*ctx).vscr;
    let r3 = (*ctx).gpr[3];
    let mat = (*ctx).gpr[4];
    let r5 = (*ctx).gpr[6];
    let f1 = (*ctx).fpr[1];
    let r6 = rd16(m, r3.wrapping_add(0x20)) & rd32(m, DRAWMASK);
    if r6 as i32 == 0 {
        return None;
    }
    let v6 = Z;
    let mut v2 = lvx(mat);
    stvx(MAT, &v2);
    v2 = lvx(mat.wrapping_add(0x10));
    wr32(m, DEPTH, 0);
    stvx(MAT + 0x10, &v2);
    v2 = lvx(mat.wrapping_add(0x20));
    stvx(MAT + 0x20, &v2);
    v2 = lvx(mat.wrapping_add(0x30));
    stvx(MAT + 0x30, &v2);
    v2 = lvx(mat);
    v2 = madd(&v2, &v6, &v2, s);
    let mut v3 = lvx(KONST);
    let mut v4 = lvx(KONST + 0x10);
    v3 = perm(&v2, &v2, &v3);
    v4 = perm(&v2, &v2, &v4);
    v2 = add(&v2, &v3, s);
    v3 = lvlx(KONST + 0x20);
    let mut v5 = lvlx(KONST + 0x24);
    v3 = splat(&v3, 0);
    let mut r4 = rd32(m, PLANESET);
    v2 = add(&v2, &v4, s);
    v4 = splat(&v5, 0);
    v2 = splat(&v2, 0);
    v5 = rsqrte(&v2, s);
    let mut v7 = Z;
    vmx_vcmpgtfp(&mut v7, &v2, &v6);
    let mut v8 = madd(&v5, &v6, &v5, s);
    v4 = madd(&v5, &v6, &v4, s);
    v3 = nmsub(&v2, &v3, &v8, s);
    v3 = madd(&v3, &v5, &v4, s);
    v2 = madd(&v3, &v6, &v2, s);
    v2 = vand(&v2, &v7);
    stvx(SCALE, &v2);
    v3 = lvx(r3.wrapping_add(0x10));
    v4 = lvx(MAT);
    v5 = splat(&v3, 0);
    v7 = splat(&v3, 1);
    v8 = lvx(MAT + 0x10);
    let mut r6 = ppc_rlw64(r4, 28, 4, 31, 0, 0);
    v4 = madd(&v5, &v6, &v4, s);
    v5 = madd(&v7, &v6, &v8, s);
    v7 = splat(&v3, 2);
    v8 = lvx(MAT + 0x20);
    let v9 = lvx(MAT + 0x30);
    v3 = splat(&v3, 3);
    v2 = madd(&v3, &v6, &v2, s);
    v4 = madd(&v7, &v4, &v8, s);
    v5 = add(&v5, &v9, s);
    v5 = add(&v4, &v5, s);
    v3 = splat(&v5, 0);
    v4 = splat(&v5, 1);
    v5 = splat(&v5, 2);
    if r6 as i32 != 0 {
        let v6 = sub(&v6, &v2, s);
        loop {
            // the lowest plane set left
            let mut r26 = !(r6 | r6) & r6.wrapping_sub(1);
            r26 = if r26 as u32 != 0 { (r26 as u32).leading_zeros() as u64 } else { 32 };
            r26 = 0x20u64.wrapping_sub(r26);
            let p = lo32(ppc_rldicr(r26, 7, 56).wrapping_add(PLANES));
            let mut v7 = lvx(p + 0x20);
            let mut v8 = lvx(p + 0x30);
            let v9 = lvx(p + 0x60);
            let v10 = lvx(p + 0x70);
            v7 = madd(&v5, &v8, &v7, s);
            v8 = madd(&v5, &v10, &v9, s);
            let v9 = lvx(p + 0x10);
            let v10 = lvx(p + 0x50);
            let v11 = lvx(p);
            let v12 = lvx(p + 0x40);
            let big = r26 & 0x20 != 0;
            let sh = (r26 & 0x1F) as u32;
            let mut q25: u64 = if big { 0 } else { (0x11u32 << sh) as u64 };
            let q24: u64 = if big { 0 } else { (1u32 << sh) as u64 };
            q25 = !(q25 | q25);
            r6 ^= q24;
            r4 &= q25;
            v7 = madd(&v4, &v7, &v9, s);
            v8 = madd(&v4, &v8, &v10, s);
            v7 = madd(&v3, &v7, &v11, s);
            v8 = madd(&v3, &v8, &v12, s);
            v7 = vmin(&v7, &v8, s);
            let c1 = vmx_vcmpgtfp(&mut v8, &v2, &v7);
            let c2 = vmx_vcmpgefp(&mut v7, &v7, &v6);
            let a = ((c1 >> 1) & 1) ^ 1; // some lane: radius > distance
            let b = (c2 >> 3) & 1; // every lane: distance >= -radius
            let q = (b | ((a & b) << 4)) as u64;
            r4 |= if big { 0 } else { ((q as u32) << sh) as u64 };
            if r6 as i32 == 0 {
                break;
            }
        }
    }
    let vis = ppc_rlw64(r4, 0, 28, 31, 0, 0);
    wr32(m, S + 0x1C, r4);
    if vis as i32 == 0 {
        return None;
    }
    Some(setup_tail(m, r3, r5, f1))
}

/// the end of the set-up for an object in view: the state for its program, the first pc
unsafe fn setup_tail(m: &Mm, r3: u64, r5: u64, f1: f64) -> u64 {
    let f2 = f32::from_bits(rd32(m, KONST + 0x20) as u32) as f64;
    let r30: u64 = if f1 < f2 { 1 } else { 0 };
    let r8 = rd32(m, r3.wrapping_add(0xC));
    wr8(m, S + 0x10, r5);
    wr8(m, S + 0x11, 0);
    let r6 = r3.wrapping_add(0x2C);
    wr8(m, S + 0x12, 0);
    let r5 = r3.wrapping_add(0xC);
    wr8(m, S + 0x13, 0);
    let r9 = rd32(m, r3.wrapping_add(0x2C));
    wr8(m, LODFLAG, r30);
    let mut r4 = lo32(r9);
    wr32(m, S + 8, (f1 as f32).to_bits() as u64);
    let pc = lo32(r8.wrapping_add(r5));
    wr32(m, S + 0x18, 0);
    r4 = 0u64.wrapping_sub(r4);
    r4 = ppc_rldicl(r4, 1, 63);
    r4 = 0u64.wrapping_sub(r4);
    r4 &= r6;
    r4 = r9.wrapping_add(r4);
    wr32(m, S + 0x14, r4);
    pc
}

// --------------------------------------------------------------------------- small opcodes
/// a repeat frame: resume pc, repeats left, the state's lod factor and its second half
#[inline(always)]
unsafe fn push_frame(m: &Mm, resume: u64, count: u64) {
    let r10 = rd32(m, DEPTH);
    let r12 = ppc_rlw64(r10, 5, 0, 26, 0, 0);
    let f = lo32(FRAMES.wrapping_add(r12));
    wr32(m, DEPTH, r10.wrapping_add(1));
    let v2 = lvx(S + 0x10);
    stvx(f + 0x10, &v2);
    wr32(m, f, resume);
    wr32(m, f + 4, count);
    wr32(m, f + 8, sfp(rd32(m, S + 8)));
}
/// pc + rel32 at pc+off, or 0 when the byte at pc+1 (the repeat count) is 0
#[inline(always)]
unsafe fn next_if(m: &Mm, pc: u64, n: u64, off: u64) -> u64 {
    let mut r3 = 0u64.wrapping_sub(n);
    r3 = ppc_rldicl(r3, 1, 63);
    r3 = 0u64.wrapping_sub(r3);
    let r4 = rd32(m, pc.wrapping_add(off)).wrapping_add(pc.wrapping_add(off));
    lo32(r3 & r4)
}
/// 0x3BF564: repeat block, ORs the flag bit 2 of pc[2] into the state
unsafe fn op_3304(m: &Mm, pc: u64) -> u64 {
    let r4 = rd8(m, pc.wrapping_add(2));
    let r5 = rd8(m, pc.wrapping_add(1));
    let r7 = ppc_rlw64(r4, 0, 30, 30, 0, 0);
    let r8 = rd8(m, S + 0x12);
    wr8(m, S + 0x12, r8 | r7);
    if r5 > 1 {
        push_frame(m, pc.wrapping_add(0xC), r5.wrapping_sub(1));
    }
    next_if(m, pc, r5, 8)
}
/// 0x3BF4E0 / 0x3BF674 (the same code): repeat block
unsafe fn op_push10(m: &Mm, pc: u64) -> u64 {
    let r4 = rd8(m, pc.wrapping_add(1));
    if r4 > 1 {
        push_frame(m, pc.wrapping_add(0x10), r4.wrapping_sub(1));
    }
    next_if(m, pc, r4, 0xC)
}
/// 0x3BF5FC: branch through a 16-bit index into the object's byte table
unsafe fn op_339c(m: &Mm, pc: u64) -> u64 {
    let r5 = rd16(m, pc.wrapping_add(0xA));
    let mut r4 = lo32(rd32(m, S + 0x14).wrapping_add(r5));
    r4 = ppc_rlw64(rd8(m, r4), 2, 0, 29, 0, 0);
    let r3 = pc.wrapping_add(r4);
    let r4 = rd32(m, lo32(r3).wrapping_add(0xC));
    lo32(r4.wrapping_add(r3.wrapping_add(0xC)))
}
/// 0x3BF638: the same with a 32-bit index
unsafe fn op_33d8(m: &Mm, pc: u64) -> u64 {
    let r5 = rd32(m, pc.wrapping_add(8));
    let mut r4 = lo32(rd32(m, S + 0x14).wrapping_add(r5));
    r4 = ppc_rlw64(rd8(m, r4), 2, 0, 29, 0, 0);
    let r3 = pc.wrapping_add(r4);
    let r4 = rd32(m, lo32(r3).wrapping_add(0x10));
    lo32(r4.wrapping_add(r3.wrapping_add(0x10)))
}
/// 0x3BF6F8: move the byte-table base
unsafe fn op_3498(m: &Mm, pc: u64) -> u64 {
    let r6 = rd32(m, pc.wrapping_add(8));
    let r3 = lo32(rd32(m, pc.wrapping_add(0xC)).wrapping_add(pc.wrapping_add(0xC)));
    let r5 = rd32(m, S + 0x14);
    wr32(m, S + 0x14, r5.wrapping_add(r6));
    r3
}
/// 0x3C11A4: enter the block when the draw mask has one of its bits
unsafe fn op_4f44(m: &Mm, pc: u64) -> u64 {
    let r6 = rd16(m, pc.wrapping_add(0xC));
    let r4 = rd32(m, DRAWMASK);
    let r3 = rd32(m, pc.wrapping_add(8)).wrapping_add(pc.wrapping_add(8));
    let mut r4 = lo32(r6 & r4);
    r4 = 0u64.wrapping_sub(r4);
    r4 = ppc_rldicl(r4, 1, 63);
    r4 = 0u64.wrapping_sub(r4);
    lo32(r3 & r4)
}
/// 0x3BD73C: a sub-part's bounding sphere against the first plane set; 0 = skip the block
unsafe fn op_14dc_exact(m: &Mm, pc: u64, s: u32) -> u64 {
    let r4 = lo32(rd32(m, pc.wrapping_add(0xC)).wrapping_add(pc.wrapping_add(0xC)));
    if rd32(m, S + 0x1C) as i32 == 0 {
        return r4;
    }
    let r8 = rd8(m, S + 0x13);
    let mut v5 = Z;
    let v2 = lvx(pc.wrapping_add(0x10));
    let r5 = lo32(MAT.wrapping_add(ppc_rlw64(r8, 6, 0, 25, 0, 0)));
    let mut v3 = splat(&v2, 0);
    let mut v4 = splat(&v2, 1);
    let mut v6 = lvx(r5);
    let mut v7 = lvx(r5 + 0x10);
    v3 = madd(&v3, &v5, &v6, s);
    v4 = madd(&v4, &v5, &v7, s);
    v6 = splat(&v2, 2);
    v7 = lvx(r5 + 0x20);
    let r8 = ppc_rlw64(r8, 4, 0, 27, 0, 0);
    let mut v8 = lvx(r5 + 0x30);
    let mut v2 = splat(&v2, 3);
    v3 = madd(&v6, &v3, &v7, s);
    v4 = add(&v4, &v8, s);
    v6 = lvx(PLANES + 0x20);
    v7 = lvx(PLANES + 0x30);
    v8 = lvx(PLANES + 0x70);
    let mut v9 = lvx(r8.wrapping_add(SCALE));
    let mut v10 = lvx(PLANES + 0x60);
    v2 = madd(&v2, &v5, &v9, s);
    v3 = add(&v3, &v4, s);
    v4 = lvx(PLANES + 0x10);
    v9 = lvx(PLANES + 0x50);
    v5 = sub(&v5, &v2, s);
    let v11 = splat(&v3, 2);
    let v12 = splat(&v3, 1);
    v3 = splat(&v3, 0);
    v6 = madd(&v11, &v7, &v6, s);
    v7 = madd(&v11, &v8, &v10, s);
    v8 = lvx(PLANES);
    v10 = lvx(PLANES + 0x40);
    v4 = madd(&v12, &v6, &v4, s);
    v6 = madd(&v12, &v7, &v9, s);
    v4 = madd(&v3, &v4, &v8, s);
    v3 = madd(&v3, &v6, &v10, s);
    v3 = vmin(&v4, &v3, s);
    let c1 = vmx_vcmpgefp(&mut v4, &v3, &v5);
    let c2 = vmx_vcmpgtfp(&mut v2, &v2, &v3);
    let mut r5 = ((c1 >> 3) & 1) as i32 as i64 as u64;
    r5 = 0u64.wrapping_sub(r5);
    r5 = ppc_rldicl(r5, 1, 63);
    r5 = 0u64.wrapping_sub(r5);
    let r3 = lo32(r5 & r4);
    wr32(m, S + 0x1C, (((c2 >> 1) & 1) ^ 1) as u64);
    r3
}

/// 0x3BD524: a sub-object: its draw-mask bits, its bounding sphere under the current matrix
/// against every plane set still open (the plane bits in the state are updated), then its
/// byte table. 0 = not drawn.
unsafe fn op_12c4_exact(m: &Mm, pc: u64, s: u32) -> u64 {
    if (rd16(m, pc.wrapping_add(0x20)) & rd32(m, DRAWMASK)) as i32 == 0 {
        return 0;
    }
    let mut v2 = Z;
    let mut v3 = lvx(pc.wrapping_add(0x10));
    let r5 = rd8(m, S + 0x13);
    let mut v4 = splat(&v3, 0);
    let r6 = ppc_rlw64(r5, 6, 0, 25, 0, 0);
    let mut v5 = splat(&v3, 1);
    let mut v6 = splat(&v3, 2);
    let r5 = ppc_rlw64(r5, 4, 0, 27, 0, 0);
    v3 = splat(&v3, 3);
    let r4 = lo32(MAT.wrapping_add(r6));
    let mut v7 = lvx(r4);
    let mut v8 = lvx(r4 + 0x10);
    v4 = madd(&v4, &v2, &v7, s);
    v5 = madd(&v5, &v2, &v8, s);
    v7 = lvx(r4 + 0x20);
    v8 = lvx(r4 + 0x30);
    let mut r28 = rd32(m, S + 0x1C);
    let mut r29 = ppc_rlw64(r28, 28, 4, 31, 0, 0);
    let v9 = lvx(r5.wrapping_add(SCALE));
    v4 = madd(&v6, &v4, &v7, s);
    v5 = add(&v5, &v8, s);
    v6 = madd(&v3, &v2, &v9, s);
    v3 = add(&v4, &v5, s);
    v5 = splat(&v3, 0);
    v4 = splat(&v3, 1);
    v3 = splat(&v3, 2);
    if r29 as i32 != 0 {
        v2 = sub(&v2, &v6, s);
        loop {
            let mut r27 = !(r29 | r29) & r29.wrapping_sub(1);
            r27 = if r27 as u32 != 0 { (r27 as u32).leading_zeros() as u64 } else { 32 };
            r27 = 0x20u64.wrapping_sub(r27);
            let p = lo32(ppc_rldicr(r27, 7, 56).wrapping_add(PLANES));
            let big = r27 & 0x20 != 0;
            let sh = (r27 & 0x1F) as u32;
            let r25: u64 = if big { 0 } else { (1u32 << sh) as u64 };
            let mut v7 = lvx(p + 0x20);
            let mut v8 = lvx(p + 0x30);
            let v9 = lvx(p + 0x60);
            let v10 = lvx(p + 0x70);
            v7 = madd(&v3, &v8, &v7, s);
            v8 = madd(&v3, &v10, &v9, s);
            let v9 = lvx(p + 0x10);
            let v10 = lvx(p + 0x50);
            let v11 = lvx(p);
            let v12 = lvx(p + 0x40);
            let mut r26: u64 = if big { 0 } else { (0x11u32 << sh) as u64 };
            r29 ^= r25;
            r26 = !(r26 | r26);
            r28 &= r26;
            v7 = madd(&v4, &v7, &v9, s);
            v8 = madd(&v4, &v8, &v10, s);
            v7 = madd(&v5, &v7, &v11, s);
            v8 = madd(&v5, &v8, &v12, s);
            v7 = vmin(&v7, &v8, s);
            let c1 = vmx_vcmpgtfp(&mut v8, &v6, &v7);
            let c2 = vmx_vcmpgefp(&mut v7, &v7, &v2);
            let a = ((c1 >> 1) & 1) ^ 1;
            let b = (c2 >> 3) & 1;
            let q = (b | ((a & b) << 4)) as u64;
            r28 |= if big { 0 } else { ((q as u32) << sh) as u64 };
            if r29 as i32 == 0 {
                break;
            }
        }
    }
    let vis = ppc_rlw64(r28, 0, 28, 31, 0, 0);
    wr32(m, S + 0x1C, r28);
    if vis as i32 == 0 {
        return 0;
    }
    let r6 = rd32(m, pc.wrapping_add(0x2C));
    let r4 = pc.wrapping_add(0x2C);
    let r5 = pc.wrapping_add(0xC);
    let mut r7 = lo32(r6);
    let r3 = lo32(rd32(m, pc.wrapping_add(0xC)).wrapping_add(r5));
    r7 = 0u64.wrapping_sub(r7);
    r7 = ppc_rldicl(r7, 1, 63);
    r7 = 0u64.wrapping_sub(r7);
    wr32(m, S + 0x14, r6.wrapping_add(r7 & r4));
    r3
}
/// 0x3BFAB0: a child transform: the next matrix slot = current matrix with the translation
/// moved by the vector at pc+8 (unaligned), the scale carried over; then a repeat block
unsafe fn op_3850_exact(m: &Mm, pc: u64, s: u32) -> u64 {
    let r6 = rd8(m, pc.wrapping_add(1));
    if r6 as i64 == 0 {
        return 0;
    }
    let r8 = rd8(m, S + 0x13);
    let r9 = r8.wrapping_add(1);
    let r11 = MAT.wrapping_add(ppc_rlw64(r8, 6, 0, 25, 0, 0));
    let r10n = ppc_rlw64(r9, 6, 0, 25, 0, 0);
    let r8s = ppc_rlw64(r8, 4, 0, 27, 0, 0);
    wr8(m, S + 0x13, r9);
    let r5 = MAT.wrapping_add(r10n);
    let r12 = ppc_rlw64(r9, 4, 0, 27, 0, 0);
    let r10 = lo32(r11); // the current slot
    let r9 = lo32(r5); // the new slot
    let mut v2 = lvx(r8s.wrapping_add(SCALE));
    stvx(r12.wrapping_add(SCALE), &v2);
    v2 = lvx(r10);
    let r8 = pc.wrapping_add(8);
    let mut v3 = lvx(r10 + 0x10);
    let mut v4 = lvx(r10 + 0x20);
    stvx(r9, &v2);
    stvx(r9 + 0x10, &v3);
    stvx(r9 + 0x20, &v4);
    v2 = lvx(r8);
    v3 = lvx(pc.wrapping_add(0x18));
    let b = (r8 & 0xF) as u8;
    let mut sl = Z;
    for i in 0..16 {
        sl.b[i] = b.wrapping_add(i as u8);
    }
    v2 = perm(&v2, &v3, &sl);
    v4 = Z;
    v3 = lvx(r10);
    let mut v5 = lvx(r10 + 0x10);
    let v6 = splat(&v2, 0);
    let v7 = splat(&v2, 1);
    v2 = splat(&v2, 2);
    v3 = madd(&v3, &v4, &v6, s);
    v4 = madd(&v5, &v4, &v7, s);
    v5 = lvx(r10 + 0x20);
    let v6 = lvx(r10 + 0x30);
    v2 = madd(&v5, &v3, &v2, s);
    v3 = add(&v4, &v6, s);
    v2 = add(&v2, &v3, s);
    stvx(r9 + 0x30, &v2);
    let f = ppc_rlw64(rd8(m, pc.wrapping_add(2)), 0, 30, 30, 0, 0);
    let r7 = rd8(m, S + 0x12);
    wr8(m, S + 0x12, r7 | f);
    if r6 > 1 {
        push_frame(m, pc.wrapping_add(0x1C), r6.wrapping_sub(1));
    }
    lo32(rd32(m, pc.wrapping_add(0x18)).wrapping_add(pc.wrapping_add(0x18)))
}

#[inline(always)]
unsafe fn native_op(m: &Mm, ctx: *mut PpuContext, code: u32, pc: u64) -> Option<u64> {
    Some(match code {
        0x003B_D514 | 0x003B_D51C => 0,
        0x003B_F5FC => op_339c(m, pc),
        0x003B_F638 => op_33d8(m, pc),
        0x003B_F6F8 => op_3498(m, pc),
        0x003C_11A4 => op_4f44(m, pc),
        0x003B_F564 => op_3304(m, pc),
        0x003B_F4E0 | 0x003B_F674 => op_push10(m, pc),
        0x003B_D73C => op_14dc(m, pc, (*ctx).vscr),
        0x003B_D524 => op_12c4(m, pc, (*ctx).vscr),
        0x003B_FAB0 => op_3850(m, pc, (*ctx).vscr),
        _ => return None,
    })
}

/// the opcode's lifted handler, called the way the guest's bctrl at 0x3BC554 does
/// measurement: draw-mesh opcodes (0x3BE9D8) run, read and reset by hle_extra.cpp once a game frame
static DRAWMESH: AtomicU32 = AtomicU32::new(0);
#[no_mangle]
pub extern "C" fn tm_native_take_drawmesh_count() -> u32 { DRAWMESH.swap(0, Ordering::Relaxed) }

unsafe fn lifted_op(ctx: *mut PpuContext, code: u32, pc: u64) -> u64 {
    if code == 0x003B_E9D8 {
        DRAWMESH.store(DRAWMESH.load(Ordering::Relaxed).wrapping_add(1), Ordering::Relaxed);   // the game thread only: no lock needed
    }
    (*ctx).gpr[3] = pc;
    (*ctx).ctr = code as u64;
    (*ctx).lr = 0x003B_C558;
    match code {
        0x003B_E9D8 => func_003BE9D8(ctx),
        0x003C_0DE0 => func_003C0DE0(ctx),
        0x003C_0818 => func_003C0818(ctx),
        0x003B_FAB0 => func_003BFAB0(ctx),
        0x003B_F724 => func_003BF724(ctx),
        0x003B_D524 => func_003BD524(ctx),
        0x003B_F850 => func_003BF850(ctx),
        0x003C_1210 => func_003C1210(ctx),
        0x003B_FC48 => func_003BFC48(ctx),
        0x003C_0B80 => func_003C0B80(ctx),
        0x003C_1388 => func_003C1388(ctx),
        0x003C_1738 => func_003C1738(ctx),
        0x003B_D888 => func_003BD888(ctx),
        0x003B_DAF0 => func_003BDAF0(ctx),
        0x003B_E348 => func_003BE348(ctx),
        0x003C_0A2C => func_003C0A2C(ctx),
        0x003B_FEF0 => func_003BFEF0(ctx),
        _ => ps3_indirect_call(ctx),
    }
    (*ctx).gpr[3]
}

// --------------------------------------------------------------------------- run-time check
static CHECKS: AtomicU32 = AtomicU32::new(0);
static BAD: AtomicU32 = AtomicU32::new(0);

unsafe fn region_copy(dst: *mut u8) {
    core::ptr::copy_nonoverlapping(vm_base_ptr().add(REG_LO as usize), dst, REG_N);
}
unsafe fn region_restore(src: *const u8) {
    core::ptr::copy_nonoverlapping(src, vm_base_ptr().add(REG_LO as usize), REG_N);
}
unsafe fn region_diff(a: &[u8], b: &[u8]) -> Option<usize> {
    (0..REG_N).find(|&i| a[i] != b[i])
}
fn report(what: &str, code: u32, pc: u64, detail: String) {
    let n = BAD.fetch_add(1, Ordering::Relaxed);
    if n < 40 {
        eprintln!("[native-scene] MISMATCH {} code=0x{:08X} pc=0x{:08X}: {}", what, code, pc as u32, detail);
    }
}
fn tick() {
    let n = CHECKS.fetch_add(1, Ordering::Relaxed) + 1;
    if n % 200_000 == 0 {
        eprintln!("[native-scene] {} checks, {} mismatches", n, BAD.load(Ordering::Relaxed));
    }
}

/// TM_NATIVE_SCENE=3: every opcode the native code handles is run both ways from the same
/// guest state (the native result is kept aside, the state put back, the lifted handler run
/// for real) and the two compared: next pc and every byte the small opcodes may write.
unsafe fn op_checked(m: &Mm, ctx: *mut PpuContext, code: u32, pc: u64) -> u64 {
    let mut pre = vec![0u8; REG_N];
    region_copy(pre.as_mut_ptr());
    let Some(rn) = native_op(m, ctx, code, pc) else { return lifted_op(ctx, code, pc) };
    let mut post = vec![0u8; REG_N];
    region_copy(post.as_mut_ptr());
    region_restore(pre.as_ptr());
    let rl = lifted_op(ctx, code, pc);
    let mut now = vec![0u8; REG_N];
    region_copy(now.as_mut_ptr());
    if rn != rl {
        report("next pc", code, pc, format!("native 0x{:X} lifted 0x{:X}", rn, rl));
    } else if let Some(i) = region_diff(&post, &now) {
        report("state", code, pc, format!("byte 0x{:08X}: native {:02X} lifted {:02X}", REG_LO + i as u64, post[i], now[i]));
    }
    tick();
    rl
}

/// TM_NATIVE_SCENE=2: the native set-up and culling from the same guest state as the lifted
/// function, which then runs for real; compared: drawn or not, and for a culled object every
/// byte of the region (matrix slot 0, scale, plane bits, depth).
unsafe fn setup_checked(m: &Mm, ctx: *mut PpuContext) -> i32 {
    let mut pre = vec![0u8; REG_N];
    region_copy(pre.as_mut_ptr());
    let pc = scene_setup(m, ctx);
    let mut post = vec![0u8; REG_N];
    region_copy(post.as_mut_ptr());
    region_restore(pre.as_ptr());
    let obj = (*ctx).gpr[3];
    func_003BC248_lifted(ctx);
    let drawn = (*ctx).gpr[3] as u32 != 0;
    let mut now = vec![0u8; REG_N];
    region_copy(now.as_mut_ptr());
    if drawn != pc.is_some() {
        report("culling", 0x003B_C248, obj, format!("native {} lifted {}", pc.is_some(), drawn));
    } else if pc.is_none() {
        if let Some(i) = region_diff(&post, &now) {
            report("culled state", 0x003B_C248, obj, format!("byte 0x{:08X}: native {:02X} lifted {:02X}", REG_LO + i as u64, post[i], now[i]));
        }
    } else {
        let o = (SCALE - REG_LO) as usize;
        if post[o..o + 16] != now[o..o + 16] {
            report("scale", 0x003B_C248, obj, "slot 0 scale differs".to_string());
        }
    }
    tick();
    1
}

// --------------------------------------------------------------------------- entry
static DUMPED: AtomicU32 = AtomicU32::new(0);

unsafe fn dump_table(m: &Mm) {
    let mut s = String::from("[native-scene] opcode table:");
    for op in 0..32u64 {
        let opd = rd32(m, TABLE + op * 4);
        let code = if opd >= 0x10000 && opd < 0x1000_0000 { rd32(m, opd) } else { 0 };
        let native = native_op_known(code as u32);
        s.push_str(&format!(" {}={:X}{}", op, code, if native { "n" } else { "" }));
    }
    eprintln!("{}", s);
}
fn native_op_known(code: u32) -> bool {
    matches!(code, 0x003B_D514 | 0x003B_D51C | 0x003B_F5FC | 0x003B_F638 | 0x003B_F6F8 | 0x003C_11A4
        | 0x003B_F564 | 0x003B_F4E0 | 0x003B_F674 | 0x003B_D73C | 0x003B_D524 | 0x003B_FAB0)
}

/// func_003BC248, called by hle_extra.cpp's override. mode 1: native; 2: native set-up checked
/// against the lifted function (which does the work); 3: native, each native opcode checked.
/// Returns 1 when it did the call (r3 = the guest result), 0 to have the lifted function run.
#[no_mangle]
pub unsafe extern "C" fn tm_native_scene_draw(ctx: *mut PpuContext, mode: i32) -> i32 {
    let m = mm_take();
    if DUMPED.swap(1, Ordering::Relaxed) == 0 {
        dump_table(&m);
    }
    if mode == 2 {
        return setup_checked(&m, ctx);
    }
    let Some(mut pc) = scene_setup(&m, ctx) else {
        (*ctx).gpr[3] = 0;
        return 1;
    };
    let checked = mode == 3;
    // the lifted function's frame (stdu r1,-0xB0(r1); LR saved in the caller's frame): its
    // handlers build theirs below it, and stack walks still find the way back
    let r1 = (*ctx).gpr[1];
    let lr = (*ctx).lr;
    let fr = r1.wrapping_sub(0xB0);
    wr64(&m, fr, r1);
    wr64(&m, fr.wrapping_add(0xC0), lr);
    (*ctx).gpr[1] = fr;
    loop {
        loop {
            let op = rd8(&m, pc);
            let opd = rd32(&m, TABLE.wrapping_add(ppc_rlw64(op, 2, 0, 29, 0, 0)));
            let code = rd32(&m, opd) as u32;
            pc = if checked {
                op_checked(&m, ctx, code, pc)
            } else {
                match native_op(&m, ctx, code, pc) {
                    Some(n) => n,
                    None => lifted_op(ctx, code, pc),
                }
            };
            if pc as i32 == 0 {
                break;
            }
        }
        // end of a block: pop the repeat stack
        let r3 = rd32(&m, DEPTH);
        if r3 as i32 == 0 {
            break;
        }
        let r4 = r3.wrapping_sub(1);
        let f = lo32(ppc_rldicr(r4, 5, 58).wrapping_add(FRAMES));
        let mut v2 = lvx(f);
        stvx(S, &v2);
        v2 = lvx(f + 0x10);
        stvx(S + 0x10, &v2);
        let r6 = rd32(&m, f);
        let n = lo32(rd32(&m, r6).wrapping_add(r6));
        let mut r7 = rd32(&m, f + 4).wrapping_sub(1);
        wr32(&m, f + 4, r7);
        r7 = 0u64.wrapping_sub(r7);
        wr32(&m, DEPTH, r4.wrapping_add(ppc_rlw64(r7, 1, 31, 31, 0, 0)));
        wr32(&m, f, r6.wrapping_add(ppc_rlw64(r7, 3, 29, 29, 0, 0)));
        pc = n;
    }
    (*ctx).gpr[1] = r1;
    (*ctx).lr = lr;
    (*ctx).gpr[3] = 1;
    1
}

// --------------------------------------------------------------------------- fast vector maths
// The routines above call the AltiVec helpers one operation at a time: each one turns its
// operands from big-endian words to host lanes and back, checks them, and has an exact
// lane-by-lane path for denormals, Inf and NaN. Here a whole routine runs on host lanes with
// the plain SSE/FMA instruction per operation (what each helper does on its fast path) and ONE
// check at the end: every vector loaded from guest memory and every arithmetic result must be
// normal or zero. Then every helper would have taken its fast path, so the bits are the same;
// otherwise nothing has been written yet and the exact routine runs instead.
// TM_NATIVE_FAST=0 turns this off.
use core::arch::x86_64::*;

struct Fp {
    bad: __m128i,
}
#[inline(always)]
unsafe fn bsw(v: __m128i) -> __m128i {
    _mm_shuffle_epi8(v, _mm_set_epi8(12, 13, 14, 15, 8, 9, 10, 11, 4, 5, 6, 7, 0, 1, 2, 3))
}
/// lanes that are not normal and not zero (as ppu_rt's sse::odd)
#[inline(always)]
unsafe fn odd(x: __m128i) -> __m128i {
    let em = _mm_set1_epi32(0x7F80_0000);
    let e = _mm_and_si128(x, em);
    let zero = _mm_cmpeq_epi32(_mm_slli_epi32(x, 1), _mm_setzero_si128());
    _mm_or_si128(_mm_cmpeq_epi32(e, em), _mm_andnot_si128(zero, _mm_cmpeq_epi32(e, _mm_setzero_si128())))
}
#[inline(always)]
unsafe fn raw16(a: u64) -> __m128i {
    _mm_loadu_si128(vm_base_ptr().add((a & !0xF) as u32 as usize) as *const __m128i)
}
#[inline(always)]
unsafe fn put16(a: u64, be: __m128i) {
    _mm_storeu_si128(vm_base_ptr().add((a & !0xF) as u32 as usize) as *mut __m128i, be)
}
#[inline(always)]
unsafe fn sp0(v: __m128) -> __m128 { _mm_shuffle_ps::<0x00>(v, v) }
#[inline(always)]
unsafe fn sp1(v: __m128) -> __m128 { _mm_shuffle_ps::<0x55>(v, v) }
#[inline(always)]
unsafe fn sp2(v: __m128) -> __m128 { _mm_shuffle_ps::<0xAA>(v, v) }
#[inline(always)]
unsafe fn sp3(v: __m128) -> __m128 { _mm_shuffle_ps::<0xFF>(v, v) }
/// vcmpgtfp./vcmpgefp. CR6 field from a lane mask: 8 all true, 2 none
#[inline(always)]
unsafe fn cr6(mask: __m128) -> u32 {
    let b = _mm_movemask_ps(mask) as u32;
    (((b == 0xF) as u32) << 3) | (((b == 0) as u32) << 1)
}
impl Fp {
    #[inline(always)]
    unsafe fn new() -> Fp { Fp { bad: _mm_setzero_si128() } }
    #[inline(always)]
    unsafe fn chk(&mut self, r: __m128) -> __m128 {
        self.bad = _mm_or_si128(self.bad, odd(_mm_castps_si128(r)));
        r
    }
    /// lvx, as host lanes; the loaded lanes join the check
    #[inline(always)]
    unsafe fn ld(&mut self, a: u64) -> __m128 { self.chk(_mm_castsi128_ps(bsw(raw16(a)))) }
    /// vmaddfp as the lifted call has it: a*c + b
    #[inline(always)]
    unsafe fn madd(&mut self, a: __m128, b: __m128, c: __m128) -> __m128 { self.chk(_mm_fmadd_ps(a, c, b)) }
    /// vnmsubfp: -(a*c - b), the sign flipped after the fused a*c + (-b) (as the helper)
    #[inline(always)]
    unsafe fn nmsub(&mut self, a: __m128, b: __m128, c: __m128) -> __m128 {
        let sg = _mm_castsi128_ps(_mm_set1_epi32(0x8000_0000u32 as i32));
        let r = _mm_fmadd_ps(a, c, _mm_xor_ps(b, sg));
        self.chk(r);
        _mm_xor_ps(r, sg)
    }
    #[inline(always)]
    unsafe fn add(&mut self, a: __m128, b: __m128) -> __m128 { self.chk(_mm_add_ps(a, b)) }
    #[inline(always)]
    unsafe fn sub(&mut self, a: __m128, b: __m128) -> __m128 { self.chk(_mm_sub_ps(a, b)) }
    /// vrsqrtefp as the helper computes it: 1 / sqrt(x) in single precision
    #[inline(always)]
    unsafe fn rsqrte(&mut self, x: __m128) -> __m128 { self.chk(_mm_div_ps(_mm_set1_ps(1.0), _mm_sqrt_ps(x))) }
    #[inline(always)]
    unsafe fn ok(&self) -> bool { _mm_testz_si128(self.bad, self.bad) != 0 }
}
/// vminfp for inputs that are normal or zero: the smaller; of two zeros the negative one
#[inline(always)]
unsafe fn fmin(a: __m128, b: __m128) -> __m128 {
    let z = _mm_setzero_ps();
    let both0 = _mm_and_ps(_mm_cmpeq_ps(a, z), _mm_cmpeq_ps(b, z));
    _mm_blendv_ps(_mm_min_ps(a, b), _mm_or_ps(a, b), both0)
}

static FAST: AtomicU32 = AtomicU32::new(2); // 2 = not read yet
#[inline(always)]
fn fast_on() -> bool {
    let f = FAST.load(Ordering::Relaxed);
    if f != 2 {
        return f == 1;
    }
    let on = !matches!(std::env::var("TM_NATIVE_FAST").as_deref(), Ok("0"));
    // the set-up's constants: two word rotations, 1.0, 0.5 (checked once: the fast set-up
    // uses shuffles and these values directly)
    let k = unsafe { std::slice::from_raw_parts(vm_base_ptr().add(KONST as usize), 0x28) };
    let want: [u8; 40] = [4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 0, 1, 2, 3, 8, 9, 10, 11, 12, 13, 14, 15, 0, 1, 2, 3, 4, 5, 6, 7,
        0x3F, 0x80, 0, 0, 0x3F, 0, 0, 0];
    let on = on && k == want;
    eprintln!("[native-scene] fast vector maths {}", if on { "on" } else { "off" });
    FAST.store(on as u32, Ordering::Relaxed);
    on
}

/// one plane set against the sphere (centre lanes cx/cy/cz, radius rad, -rad): the two bits
#[inline(always)]
unsafe fn plane_bits(f: &mut Fp, p: u64, cx: __m128, cy: __m128, cz: __m128, rad: __m128, nrad: __m128) -> u64 {
    let p00 = f.ld(p);
    let p10 = f.ld(p + 0x10);
    let p20 = f.ld(p + 0x20);
    let p30 = f.ld(p + 0x30);
    let p40 = f.ld(p + 0x40);
    let p50 = f.ld(p + 0x50);
    let p60 = f.ld(p + 0x60);
    let p70 = f.ld(p + 0x70);
    let mut v7 = f.madd(cz, p30, p20);
    let mut v8 = f.madd(cz, p70, p60);
    v7 = f.madd(cy, v7, p10);
    v8 = f.madd(cy, v8, p50);
    v7 = f.madd(cx, v7, p00);
    v8 = f.madd(cx, v8, p40);
    v7 = fmin(v7, v8);
    let c1 = cr6(_mm_cmpgt_ps(rad, v7));
    let c2 = cr6(_mm_cmpge_ps(v7, nrad));
    let a = ((c1 >> 1) & 1) ^ 1;
    let b = (c2 >> 3) & 1;
    (b | ((a & b) << 4)) as u64
}
/// the plane loop of the set-up and of 0x3BD524: bits of r4 for every set in r6
#[inline(always)]
unsafe fn plane_loop(f: &mut Fp, mut r4: u64, mut r6: u64, cx: __m128, cy: __m128, cz: __m128, rad: __m128) -> u64 {
    if r6 as i32 != 0 {
        let nrad = f.sub(_mm_setzero_ps(), rad);
        loop {
            let mut r26 = !(r6 | r6) & r6.wrapping_sub(1);
            r26 = if r26 as u32 != 0 { (r26 as u32).leading_zeros() as u64 } else { 32 };
            r26 = 0x20u64.wrapping_sub(r26);
            let p = lo32(ppc_rldicr(r26, 7, 56).wrapping_add(PLANES));
            let big = r26 & 0x20 != 0;
            let sh = (r26 & 0x1F) as u32;
            let q25: u64 = if big { 0 } else { (0x11u32 << sh) as u64 };
            let q24: u64 = if big { 0 } else { (1u32 << sh) as u64 };
            r6 ^= q24;
            r4 &= !q25;
            let q = plane_bits(f, p, cx, cy, cz, rad, nrad);
            r4 |= if big { 0 } else { ((q as u32) << sh) as u64 };
            if r6 as i32 == 0 {
                break;
            }
        }
    }
    r4
}

/// the set-up, fast: None = take the exact one (nothing written)
unsafe fn setup_fast(m: &Mm, ctx: *mut PpuContext) -> Option<Option<u64>> {
    let r3 = (*ctx).gpr[3];
    let mat = (*ctx).gpr[4];
    let r5 = (*ctx).gpr[6];
    let f1 = (*ctx).fpr[1];
    if (rd16(m, r3.wrapping_add(0x20)) & rd32(m, DRAWMASK)) as i32 == 0 {
        return Some(None);
    }
    let mut f = Fp::new();
    let z = _mm_setzero_ps();
    let (b0, b1, b2, b3) = (raw16(mat), raw16(mat.wrapping_add(0x10)), raw16(mat.wrapping_add(0x20)), raw16(mat.wrapping_add(0x30)));
    let r0 = f.chk(_mm_castsi128_ps(bsw(b0)));
    let r1 = f.chk(_mm_castsi128_ps(bsw(b1)));
    let r2 = f.chk(_mm_castsi128_ps(bsw(b2)));
    let rw3 = f.chk(_mm_castsi128_ps(bsw(b3)));
    let sq = f.madd(r0, z, r0);
    let v3 = _mm_castsi128_ps(_mm_shuffle_epi32::<0x39>(_mm_castps_si128(sq))); // words 1,2,3,0
    let v4 = _mm_castsi128_ps(_mm_shuffle_epi32::<0x4E>(_mm_castps_si128(sq))); // words 2,3,0,1
    let mut v2 = f.add(sq, v3);
    let one = _mm_set1_ps(1.0);
    let half = _mm_set1_ps(0.5);
    let planeset = rd32(m, PLANESET);
    v2 = f.add(v2, v4);
    v2 = sp0(v2);
    let v5 = f.rsqrte(v2);
    let v7 = _mm_cmpgt_ps(v2, z);
    let v8 = f.madd(v5, z, v5);
    let v4 = f.madd(v5, z, half);
    let mut v3 = f.nmsub(v2, one, v8);
    v3 = f.madd(v3, v5, v4);
    v2 = f.madd(v3, z, v2);
    let scale = _mm_and_ps(v2, v7);
    let sph = f.ld(r3.wrapping_add(0x10));
    let mut c4 = f.madd(sp0(sph), z, r0);
    let mut c5 = f.madd(sp1(sph), z, r1);
    c4 = f.madd(sp2(sph), c4, r2);
    c5 = f.add(c5, rw3);
    let rad = f.madd(sp3(sph), z, scale);
    let c = f.add(c4, c5);
    let r6 = ppc_rlw64(planeset, 28, 4, 31, 0, 0);
    let r4 = plane_loop(&mut f, planeset, r6, sp0(c), sp1(c), sp2(c), rad);
    if !f.ok() {
        return None;
    }
    put16(MAT, b0);
    wr32(m, DEPTH, 0);
    put16(MAT + 0x10, b1);
    put16(MAT + 0x20, b2);
    put16(MAT + 0x30, b3);
    put16(SCALE, bsw(_mm_castps_si128(scale)));
    wr32(m, S + 0x1C, r4);
    if ppc_rlw64(r4, 0, 28, 31, 0, 0) as i32 == 0 {
        return Some(None);
    }
    Some(Some(setup_tail(m, r3, r5, f1)))
}
unsafe fn scene_setup(m: &Mm, ctx: *mut PpuContext) -> Option<u64> {
    if fast_on() {
        if let Some(r) = setup_fast(m, ctx) {
            return r;
        }
    }
    scene_setup_exact(m, ctx)
}

/// 0x3BD73C, fast: None = take the exact one (nothing written)
unsafe fn op_14dc_fast(m: &Mm, pc: u64) -> Option<u64> {
    let r4 = lo32(rd32(m, pc.wrapping_add(0xC)).wrapping_add(pc.wrapping_add(0xC)));
    if rd32(m, S + 0x1C) as i32 == 0 {
        return Some(r4);
    }
    let idx = rd8(m, S + 0x13);
    let mut f = Fp::new();
    let z = _mm_setzero_ps();
    let sph = f.ld(pc.wrapping_add(0x10));
    let mb = lo32(MAT.wrapping_add(ppc_rlw64(idx, 6, 0, 25, 0, 0)));
    let m0 = f.ld(mb);
    let m1 = f.ld(mb + 0x10);
    let m2 = f.ld(mb + 0x20);
    let m3 = f.ld(mb + 0x30);
    let mut v3 = f.madd(sp0(sph), z, m0);
    let mut v4 = f.madd(sp1(sph), z, m1);
    v3 = f.madd(sp2(sph), v3, m2);
    v4 = f.add(v4, m3);
    let sc = f.ld(ppc_rlw64(idx, 4, 0, 27, 0, 0).wrapping_add(SCALE));
    let rad = f.madd(sp3(sph), z, sc);
    let c = f.add(v3, v4);
    let nrad = f.sub(z, rad);
    let p = PLANES;
    let (p00, p10, p20, p30) = (f.ld(p), f.ld(p + 0x10), f.ld(p + 0x20), f.ld(p + 0x30));
    let (p40, p50, p60, p70) = (f.ld(p + 0x40), f.ld(p + 0x50), f.ld(p + 0x60), f.ld(p + 0x70));
    let (cx, cy, cz) = (sp0(c), sp1(c), sp2(c));
    let mut v6 = f.madd(cz, p30, p20);
    let mut v7 = f.madd(cz, p70, p60);
    let mut v4 = f.madd(cy, v6, p10);
    v6 = f.madd(cy, v7, p50);
    v4 = f.madd(cx, v4, p00);
    v7 = f.madd(cx, v6, p40);
    let d = fmin(v4, v7);
    let c1 = cr6(_mm_cmpge_ps(d, nrad));
    let c2 = cr6(_mm_cmpgt_ps(rad, d));
    if !f.ok() {
        return None;
    }
    let mut r5 = ((c1 >> 3) & 1) as u64;
    r5 = 0u64.wrapping_sub(r5);
    r5 = ppc_rldicl(r5, 1, 63);
    r5 = 0u64.wrapping_sub(r5);
    wr32(m, S + 0x1C, (((c2 >> 1) & 1) ^ 1) as u64);
    Some(lo32(r5 & r4))
}
unsafe fn op_14dc(m: &Mm, pc: u64, s: u32) -> u64 {
    if fast_on() {
        if let Some(r) = op_14dc_fast(m, pc) {
            return r;
        }
    }
    op_14dc_exact(m, pc, s)
}

/// 0x3BD524, fast: None = take the exact one (nothing written)
unsafe fn op_12c4_fast(m: &Mm, pc: u64) -> Option<u64> {
    if (rd16(m, pc.wrapping_add(0x20)) & rd32(m, DRAWMASK)) as i32 == 0 {
        return Some(0);
    }
    let idx = rd8(m, S + 0x13);
    let mut f = Fp::new();
    let z = _mm_setzero_ps();
    let sph = f.ld(pc.wrapping_add(0x10));
    let mb = lo32(MAT.wrapping_add(ppc_rlw64(idx, 6, 0, 25, 0, 0)));
    let m0 = f.ld(mb);
    let m1 = f.ld(mb + 0x10);
    let m2 = f.ld(mb + 0x20);
    let m3 = f.ld(mb + 0x30);
    let mut v4 = f.madd(sp0(sph), z, m0);
    let mut v5 = f.madd(sp1(sph), z, m1);
    let r28 = rd32(m, S + 0x1C);
    let r29 = ppc_rlw64(r28, 28, 4, 31, 0, 0);
    let sc = f.ld(ppc_rlw64(idx, 4, 0, 27, 0, 0).wrapping_add(SCALE));
    v4 = f.madd(sp2(sph), v4, m2);
    v5 = f.add(v5, m3);
    let rad = f.madd(sp3(sph), z, sc);
    let c = f.add(v4, v5);
    let r28 = plane_loop(&mut f, r28, r29, sp0(c), sp1(c), sp2(c), rad);
    if !f.ok() {
        return None;
    }
    wr32(m, S + 0x1C, r28);
    if ppc_rlw64(r28, 0, 28, 31, 0, 0) as i32 == 0 {
        return Some(0);
    }
    let r6 = rd32(m, pc.wrapping_add(0x2C));
    let r4 = pc.wrapping_add(0x2C);
    let r3 = lo32(rd32(m, pc.wrapping_add(0xC)).wrapping_add(pc.wrapping_add(0xC)));
    let mut r7 = lo32(r6);
    r7 = 0u64.wrapping_sub(r7);
    r7 = ppc_rldicl(r7, 1, 63);
    r7 = 0u64.wrapping_sub(r7);
    wr32(m, S + 0x14, r6.wrapping_add(r7 & r4));
    Some(r3)
}
unsafe fn op_12c4(m: &Mm, pc: u64, s: u32) -> u64 {
    if fast_on() {
        if let Some(r) = op_12c4_fast(m, pc) {
            return r;
        }
    }
    op_12c4_exact(m, pc, s)
}

/// 0x3BFAB0, fast: the new slot's translation computed on host lanes first; None = exact
unsafe fn op_3850_fast(m: &Mm, pc: u64) -> Option<u64> {
    let r6 = rd8(m, pc.wrapping_add(1));
    if r6 as i64 == 0 {
        return Some(0);
    }
    let r8 = rd8(m, S + 0x13);
    let r9 = r8.wrapping_add(1);
    let old = lo32(MAT.wrapping_add(ppc_rlw64(r8, 6, 0, 25, 0, 0)));
    let new = lo32(MAT.wrapping_add(ppc_rlw64(r9, 6, 0, 25, 0, 0)));
    let mut f = Fp::new();
    let z = _mm_setzero_ps();
    let (b0, b1, b2, b3) = (raw16(old), raw16(old + 0x10), raw16(old + 0x20), raw16(old + 0x30));
    let m0 = f.chk(_mm_castsi128_ps(bsw(b0)));
    let m1 = f.chk(_mm_castsi128_ps(bsw(b1)));
    let m2 = f.chk(_mm_castsi128_ps(bsw(b2)));
    let m3 = f.chk(_mm_castsi128_ps(bsw(b3)));
    // the 16 bytes at pc+8 (the lvx/lvx/lvsl/vperm unaligned load)
    let t = f.chk(_mm_castsi128_ps(bsw(_mm_loadu_si128(vm_base_ptr().add(pc.wrapping_add(8) as u32 as usize) as *const __m128i))));
    let v3 = f.madd(m0, z, sp0(t));
    let v4 = f.madd(m1, z, sp1(t));
    let v2 = f.madd(m2, v3, sp2(t));
    let v3 = f.add(v4, m3);
    let v2 = f.add(v2, v3);
    if !f.ok() {
        return None;
    }
    wr8(m, S + 0x13, r9);
    let sc = raw16(ppc_rlw64(r8, 4, 0, 27, 0, 0).wrapping_add(SCALE));
    put16(ppc_rlw64(r9, 4, 0, 27, 0, 0).wrapping_add(SCALE), sc);
    put16(new, b0);
    put16(new + 0x10, b1);
    put16(new + 0x20, b2);
    put16(new + 0x30, bsw(_mm_castps_si128(v2)));
    let fl = ppc_rlw64(rd8(m, pc.wrapping_add(2)), 0, 30, 30, 0, 0);
    let r7 = rd8(m, S + 0x12);
    wr8(m, S + 0x12, r7 | fl);
    if r6 > 1 {
        push_frame(m, pc.wrapping_add(0x1C), r6.wrapping_sub(1));
    }
    Some(lo32(rd32(m, pc.wrapping_add(0x18)).wrapping_add(pc.wrapping_add(0x18))))
}
unsafe fn op_3850(m: &Mm, pc: u64, s: u32) -> u64 {
    if fast_on() {
        if let Some(r) = op_3850_fast(m, pc) {
            return r;
        }
    }
    op_3850_exact(m, pc, s)
}
