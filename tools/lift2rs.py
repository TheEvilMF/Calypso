#!/usr/bin/env python3
# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""lift2rs -- emit the lifted PPU code of the game as Rust.

Input: the C++ translation units ps3recomp's ppu_lifter.py writes
(src/recomp/ppu_recomp_NNN.cpp, after tools/post_lift.py). Each lifted function
is a flat list of C statements over a small, regular subset of C. This tool
parses that subset with C's typing rules (integer promotions, usual arithmetic
conversions, implicit conversion on assignment and call) and writes the same
function as Rust with every conversion explicit and all integer arithmetic
wrapping. Control flow (labels + goto) becomes a `loop { match pc { .. } }`
over the function's basic blocks, which LLVM threads back into direct jumps.

Calling convention of the Rust code:
    #[no_mangle] unsafe extern "C" fn rf_XXXXXXXX(ctx: *mut PpuContext) -> usize
returns 0, or the address of the lifted function it tail-jumps to (the C
lifter's g_trampoline_fn, passed in a register instead of a TLS slot). Each
function also gets a C-visible `func_XXXXXXXX(ctx)` that runs the chain, which
is what the runtime's function table and hand-written hooks call.

    python tools/lift2rs.py --src twistedmetal/src/recomp --out tmrs/recomp [--cxx-names] [-j N]
"""
import argparse, glob, io, locale, os, re, sys
from multiprocessing import Pool

# --------------------------------------------------------------------------- types
INT = {'u8': (8, 0), 'u16': (16, 0), 'u32': (32, 0), 'u64': (64, 0),
       'i8': (8, 1), 'i16': (16, 1), 'i32': (32, 1), 'i64': (64, 1)}
CTYPE = {'uint8_t': 'u8', 'uint16_t': 'u16', 'uint32_t': 'u32', 'uint64_t': 'u64',
         'int8_t': 'i8', 'int16_t': 'i16', 'int32_t': 'i32', 'int64_t': 'i64',
         'int': 'i32', 'unsigned': 'u32', 'float': 'f32', 'double': 'f64', 'void': 'void',
         'char': 'i8', 'ppu_vr': 'vr'}
CTX = {'gpr': ('arr', 'u64', 32), 'fpr': ('arr', 'f64', 32), 'vr': ('arr', 'vr', 32),
       'cr': 'u32', 'lr': 'u64', 'ctr': 'u64', 'xer': 'u32', 'fpscr': 'u32', 'vscr': 'u32',
       'cia': 'u64', 'thread_id': 'u64', 'reserve_addr': 'u64', 'reserve_value': 'u64',
       'reserve_valid': 'i32', 'vrsave': 'u32'}
P = lambda t: ('ptr', t)
# name -> (rust name, params, return, takes the memory-model snapshot)
FUNCS = {
    'vm_read8': ('vm_read8', ['u64'], 'u8', 1), 'vm_read16': ('vm_read16', ['u64'], 'u16', 1),
    'vm_read32': ('vm_read32', ['u64'], 'u32', 1), 'vm_read64': ('vm_read64', ['u64'], 'u64', 1),
    'vm_write8': ('vm_write8', ['u64', 'u8'], 'void', 1), 'vm_write16': ('vm_write16', ['u64', 'u16'], 'void', 1),
    'vm_write32': ('vm_write32', ['u64', 'u32'], 'void', 1), 'vm_write64': ('vm_write64', ['u64', 'u64'], 'void', 1),
    'vm_raw_ld16': ('vm_raw_ld16', [P('u8'), 'u64'], 'void', 1), 'vm_raw_st16': ('vm_raw_st16', ['u64', P('u8')], 'void', 1),
    'memcpy': ('memcpy', [P('u8'), P('u8'), 'usize'], 'void', 0), 'memset': ('memset', [P('u8'), 'i32', 'usize'], 'void', 0),
    'ppc_rldicl': ('ppc_rldicl', ['u64', 'i32', 'i32'], 'u64', 0), 'ppc_rldicr': ('ppc_rldicr', ['u64', 'i32', 'i32'], 'u64', 0),
    'ppc_rldic': ('ppc_rldic', ['u64', 'i32', 'i32'], 'u64', 0), 'ppc_rldimi': ('ppc_rldimi', ['u64', 'u64', 'i32', 'i32'], 'u64', 0),
    'ppc_rlw64': ('ppc_rlw64', ['u64', 'i32', 'i32', 'i32', 'u64', 'i32'], 'u64', 0),
    'ppc_rlwinm': ('ppc_rlwinm', ['u32', 'i32', 'i32', 'i32'], 'u32', 0),
    'ppc_rlwimi': ('ppc_rlwimi', ['u32', 'u32', 'i32', 'i32', 'i32'], 'u32', 0),
    'ppc_rotl64': ('ppc_rotl64', ['u64', 'i32'], 'u64', 0), 'ppc_mask64': ('ppc_mask64', ['i32', 'i32'], 'u64', 0),
    'ppc_sraw': ('ppc_sraw', [P('u32'), 'i32', 'i32'], 'i64', 0), 'ppc_srad': ('ppc_srad', [P('u32'), 'i64', 'i32'], 'i64', 0),
    'ppc_mulhd': ('ppc_mulhd', ['i64', 'i64'], 'i64', 0), 'ppc_mulhdu': ('ppc_mulhdu', ['u64', 'u64'], 'u64', 0),
    '__builtin_clz': ('clz32', ['u32'], 'i32', 0), '__builtin_clzll': ('clz64', ['u64'], 'i32', 0),
    'ppu_fp_single': ('ppu_fp_single', ['f64'], 'f64', 0), 'ppu_frsp': ('ppu_frsp', ['f64'], 'f64', 0), 'ppu_stfs': ('ppu_stfs', ['f64'], 'u32', 0),
    'ppu_fadd': ('ppu_fadd', ['f64', 'f64'], 'f64', 0), 'ppu_fsub': ('ppu_fsub', ['f64', 'f64'], 'f64', 0),
    'ppu_fmul': ('ppu_fmul', ['f64', 'f64'], 'f64', 0), 'ppu_fdiv': ('ppu_fdiv', ['f64', 'f64'], 'f64', 0),
    'ppu_fadds': ('ppu_fadds', ['f64', 'f64'], 'f64', 0), 'ppu_fsubs': ('ppu_fsubs', ['f64', 'f64'], 'f64', 0),
    'ppu_fmuls': ('ppu_fmuls', ['f64', 'f64'], 'f64', 0), 'ppu_fdivs': ('ppu_fdivs', ['f64', 'f64'], 'f64', 0),
    'ppu_fmadds_core': ('ppu_fmadds_core', ['f64', 'f64', 'f64', 'i32', 'i32'], 'f64', 0),
    'ppu_fmadd_core': ('ppu_fmadd_core', ['f64', 'f64', 'f64', 'i32', 'i32'], 'f64', 0),
    'ppu_fp_quiet': ('ppu_fp_quiet', ['f64'], 'f64', 0), 'ppu_fp_default_qnan': ('ppu_fp_default_qnan', [], 'f64', 0),
    'ppu_fp_bin': ('ppu_fp_bin', ['f64', 'f64', 'f64'], 'f64', 0),
    'ppu_f2i32': ('ppu_f2i32', ['f64', 'i32'], 'u32', 0), 'ppu_f2i64': ('ppu_f2i64', ['f64', 'i32'], 'u64', 0),
    'ppu_fpscr_sum': ('ppu_fpscr_sum', ['u32'], 'u32', 0),
    'ppu_mtfsb': ('ppu_mtfsb', [P('ctx'), 'i32', 'i32'], 'void', 0), 'ppu_mtfsf': ('ppu_mtfsf', [P('ctx'), 'u32', 'u32'], 'void', 0),
    'ppu_mcrfs': ('ppu_mcrfs', [P('ctx'), 'i32'], 'u32', 0),
    'ppu_vbswap32': ('ppu_vbswap32', ['u32'], 'u32', 0),
    'ppu_vldf4': ('ppu_vldf4', [P('u8'), P('f32')], 'void', 0), 'ppu_vstf4': ('ppu_vstf4', [P('u8'), P('f32')], 'void', 0),
    'ppu_vldu4': ('ppu_vldu4', [P('u8'), P('u32')], 'void', 0), 'ppu_vstu4': ('ppu_vstu4', [P('u8'), P('u32')], 'void', 0),
    'ppu_timebase_now': ('ppu_timebase_now', [], 'u64', 0),
    'ppu_stwcx32': ('ppu_stwcx32', ['u64', 'u32', 'u32'], 'i32', 0), 'ppu_stdcx64': ('ppu_stdcx64', ['u64', 'u64', 'u64'], 'i32', 0),
    'lv2_syscall': ('lv2_syscall', [P('ctx')], 'void', 0), 'ps3_indirect_call': ('ps3_indirect_call', [P('ctx')], 'void', 0),
    'ps3_indirect_call_to': ('ps3_indirect_call_to', [P('ctx'), 'u32'], 'void', 0),
    'ps3_hle_call': ('ps3_hle_call', ['u32', P('ctx')], 'void', 0),
    'sqrt': ('sqrt', ['f64'], 'f64', 0), 'fabs': ('fabs', ['f64'], 'f64', 0),
}
V = P('vr')
for n in 'vrlw vslh vslw vsrh vsrw vsraw'.split():
    FUNCS['vmx_' + n] = ('vmx_' + n, [V, V, V], 'void', 0)
for n in 'vadduhs vadduws vsubuws vsumsws vpkuwum'.split():
    FUNCS['vmx_' + n] = ('vmx_' + n, [V, V, V, P('u32')], 'void', 0)
for n in 'vaddfp vsubfp vmaxfp vminfp'.split():
    FUNCS['vmx_' + n] = ('vmx_' + n, [V, V, V, 'u32'], 'void', 0)
for n in 'vmaddfp vnmsubfp'.split():
    FUNCS['vmx_' + n] = ('vmx_' + n, [V, V, V, V, 'u32'], 'void', 0)
for n in 'vrefp vrsqrtefp vexptefp vrfin vrfim'.split():
    FUNCS['vmx_' + n] = ('vmx_' + n, [V, V, 'u32'], 'void', 0)
for n in 'vcfux vcfsx'.split():
    FUNCS['vmx_' + n] = ('vmx_' + n, [V, V, 'u32'], 'void', 0)
for n in 'vctsxs vctuxs'.split():
    FUNCS['vmx_' + n] = ('vmx_' + n, [V, V, 'u32', P('u32')], 'void', 0)
for n in 'vcmpequw vcmpgtuw vcmpgtsw vcmpeqfp vcmpgefp vcmpgtfp vcmpgtuh'.split():
    FUNCS['vmx_' + n] = ('vmx_' + n, [V, V, V], 'u32', 0)
FUNCS['vmx_vperm'] = ('vmx_vperm', [V, V, V, V], 'void', 0)
FUNCS['vmx_lvlx'] = ('vmx_lvlx', [V, 'u64'], 'void', 1)
FUNCS['vmx_lvrx'] = ('vmx_lvrx', [V, 'u64'], 'void', 1)
for n in 'vmrghw vmrglw vand vandc vor vxor vnor'.split():
    FUNCS['vmx_' + n] = ('vmx_' + n, [V, V, V], 'void', 0)
FUNCS['vmx_vsel'] = ('vmx_vsel', [V, V, V, V], 'void', 0)
FUNCS['vmx_vspltw'] = ('vmx_vspltw', [V, V, 'u32'], 'void', 0)
FUNCS['vmx_vspltisw'] = ('vmx_vspltisw', [V, 'i32'], 'void', 0)
FUNCS['vmx_vsldoi'] = ('vmx_vsldoi', [V, V, V, 'u32'], 'void', 0)
# What the game counts in pictures goes by time: twistedmetal/tools/rate_places.txt, ppu_rt/src/rate.rs.
for n in 'part over keep mix last span since'.split():
    FUNCS['tm_rate_' + n] = ('tm_rate_' + n, ['f64'], 'f64', 0)
for n in 'tick_f pick run rest halfway'.split():
    FUNCS['tm_rate_' + n] = ('tm_rate_' + n, ['f64', 'f64'], 'f64', 0)
for n in 'count number room'.split():
    FUNCS['tm_rate_' + n] = ('tm_rate_' + n, ['u64'], 'u64', 0)
for n in 'undo tick_r least'.split():
    FUNCS['tm_rate_' + n] = ('tm_rate_' + n, ['u64', 'u64'], 'u64', 0)
FUNCS['tm_rate_when'] = ('tm_rate_when', ['u64', 'u64', 'f64', 'f64'], 'f64', 0)
for n in 'part over keep mix'.split():
    FUNCS['vmx_rate_' + n] = ('vmx_rate_' + n, [V, V], 'void', 0)
FUNCS['vmx_rate_lost'] = ('vmx_rate_lost', [V, 'f64'], 'void', 0)
RATE_PURE = list(FUNCS)[list(FUNCS).index('tm_rate_part'):]           # up to here a value and nothing else (ipra.py)
FUNCS.update(tm_rate_on=('tm_rate_on', [], 'i32', 0), tm_rate_tick=('tm_rate_tick', [], 'i32', 0),
             tm_rate_clock=('tm_rate_clock', ['f64', 'u32'], 'f64', 0), tm_rate_sum=('tm_rate_sum', ['f64', 'f64'], 'f64', 0), tm_rate_ms=('tm_rate_ms', ['f64', 'u32', 'u32'], 'u32', 0),
             tm_rate_moment=('tm_rate_moment', ['f64', 'u32'], 'f64', 0), tm_rate_again=('tm_rate_again', ['f64', 'u32'], 'f64', 0),
             tm_rate_later=('tm_rate_later', ['u64', 'u32'], 'u64', 0), tm_rate_due=('tm_rate_due', ['u64'], 'u64', 0), tm_rate_turn=('tm_rate_turn', ['f64', 'f64', 'u32'], 'f64', 0),
             tm_rate_blow=('tm_rate_blow', ['f64', 'f64', 'u32'], 'f64', 0),
             tm_rate_path=('tm_rate_path', ['u32', 'u32'], 'void', 0),
             tm_rate_files=('tm_rate_files', [], 'void', 0), tm_rate_files_wait=('tm_rate_files_wait', ['u32'], 'u32', 0),
             tm_rate_listed=('tm_rate_listed', ['u64', 'u32'], 'u64', 0),
             tm_rate_ground=('tm_rate_ground', ['f64', 'u32', 'f64', V], 'f64', 0))

# The lifter writes vperm, lvlx and lvrx out as loops over the sixteen bytes. As loops they compile to
# some 130 instructions each and keep every vector register they touch in memory; the game has 31,879
# vperm and 8,479 lvlx/lvrx sites. They become calls of ppu_rt's one-shuffle forms (vmx.rs) before the
# statement is translated. LIFT2RS_VMX_LOOPS=1 keeps the loops.
VMX_LOOPS = [
    (re.compile(r'\{ uint8_t\* a = \(uint8_t\*\)&ctx->vr\[(\d+)\]; uint8_t\* b = \(uint8_t\*\)&ctx->vr\[(\d+)\]; '
                r'uint8_t\* c = \(uint8_t\*\)&ctx->vr\[(\d+)\]; uint8_t\* d = \(uint8_t\*\)&ctx->vr\[(\d+)\]; uint8_t tmp\[16\]; '
                r'for \(int i = 0; i < 16; i\+\+\) \{ uint8_t sel = c\[i\] & 0x1F; tmp\[i\] = \(sel < 16\) \? a\[sel\] : b\[sel - 16\]; \} '
                r'memcpy\(d, tmp, 16\); \}'),
     r'vmx_vperm(&ctx->vr[\4], &ctx->vr[\1], &ctx->vr[\2], &ctx->vr[\3]);'),
    (re.compile(r'\{ uint64_t ea = ([^;]+); uint32_t sh = \(uint32_t\)\(ea & 0xF\); uint8_t\* m = vm_base \+ \(uint32_t\)\(ea & ~0xFULL\); '
                r'uint8_t\* d = \(uint8_t\*\)&ctx->vr\[(\d+)\]; for \(int i = 0; i < 16; i\+\+\) '
                r'd\[i\] = \(sh \+ \(uint32_t\)i < 16\) \? m\[sh \+ i\] : 0; \}'),
     r'vmx_lvlx(&ctx->vr[\2], \1);'),
    (re.compile(r'\{ uint64_t ea = ([^;]+); uint32_t sh = \(uint32_t\)\(ea & 0xF\); uint8_t\* m = vm_base \+ \(uint32_t\)\(ea & ~0xFULL\); '
                r'uint8_t\* d = \(uint8_t\*\)&ctx->vr\[(\d+)\]; for \(int i = 0; i < 16; i\+\+\) '
                r'd\[i\] = \(\(uint32_t\)i >= 16u - sh\) \? m\[i - \(int\)\(16u - sh\)\] : 0; \}'),
     r'vmx_lvrx(&ctx->vr[\2], \1);'),
]
# The other vector moves, written out over words, doublewords or byte arrays. A register that is a
# local variable falls into pieces when each statement looks at it in another way; as calls of the
# whole-register forms (vmx.rs) it stays one value, and the byte reversals of the float operations
# before and after a move meet and cancel. LIFT2RS_VMX_MOVES=0 keeps the written-out forms.
_VR = r'&ctx->vr\[(\d+)\]'


def _dab(ty, rest):
    return re.compile(r'\{ T\* ?d ?= ?\(T\*\)VR; T\* ?a ?= ?\(T\*\)VR; T\* ?b ?= ?\(T\*\)VR; '
                      .replace('T', ty).replace('VR', _VR) + rest + r' \}')


VMX_MOVES = [
    (re.compile(r'\{ uint32_t\* d = \(uint32_t\*\)' + _VR + r'; uint32_t val = \(\(uint32_t\*\)' + _VR + r'\)\[(\d)\]; '
                r'd\[0\] = d\[1\] = d\[2\] = d\[3\] = val; \}'),
     r'vmx_vspltw(&ctx->vr[\1], &ctx->vr[\2], \3);'),
    (re.compile(r'\{ uint8_t tmp\[32\]; memcpy\(tmp, ' + _VR + r', 16\); memcpy\(tmp\+16, ' + _VR + r', 16\); memcpy\(' + _VR + r', tmp \+ (\d+), 16\); \}'),
     r'vmx_vsldoi(&ctx->vr[\3], &ctx->vr[\1], &ctx->vr[\2], \4);'),
    (_dab('uint64_t', r'd\[0\] = a\[0\] \^ b\[0\]; d\[1\] = a\[1\] \^ b\[1\];'), r'vmx_vxor(&ctx->vr[\1], &ctx->vr[\2], &ctx->vr[\3]);'),
    (_dab('uint64_t', r'd\[0\] = a\[0\] \| b\[0\]; d\[1\] = a\[1\] \| b\[1\];'), r'vmx_vor(&ctx->vr[\1], &ctx->vr[\2], &ctx->vr[\3]);'),
    (_dab('uint64_t', r'for\(int i=0;i<2;i\+\+\) d\[i\]=a\[i\]&b\[i\];'), r'vmx_vand(&ctx->vr[\1], &ctx->vr[\2], &ctx->vr[\3]);'),
    (_dab('uint64_t', r'd\[0\]=a\[0\]&~b\[0\]; d\[1\]=a\[1\]&~b\[1\];'), r'vmx_vandc(&ctx->vr[\1], &ctx->vr[\2], &ctx->vr[\3]);'),
    (_dab('uint64_t', r'd\[0\]=~\(a\[0\]\|b\[0\]\); d\[1\]=~\(a\[1\]\|b\[1\]\);'), r'vmx_vnor(&ctx->vr[\1], &ctx->vr[\2], &ctx->vr[\3]);'),
    (_dab('uint32_t', r'uint32_t t\[4\]; t\[0\]=a\[0\]; t\[1\]=b\[0\]; t\[2\]=a\[1\]; t\[3\]=b\[1\]; memcpy\(d, t, 16\);'),
     r'vmx_vmrghw(&ctx->vr[\1], &ctx->vr[\2], &ctx->vr[\3]);'),
    (_dab('uint32_t', r'uint32_t t\[4\]; t\[0\]=a\[2\]; t\[1\]=b\[2\]; t\[2\]=a\[3\]; t\[3\]=b\[3\]; memcpy\(d, t, 16\);'),
     r'vmx_vmrglw(&ctx->vr[\1], &ctx->vr[\2], &ctx->vr[\3]);'),
    (re.compile(r'\{ uint64_t\* d=\(uint64_t\*\)' + _VR + r'; uint64_t\* a=\(uint64_t\*\)' + _VR + r'; uint64_t\* b=\(uint64_t\*\)' + _VR +
                r'; uint64_t\* c=\(uint64_t\*\)' + _VR + r'; d\[0\]=\(a\[0\]&~c\[0\]\)\|\(b\[0\]&c\[0\]\); d\[1\]=\(a\[1\]&~c\[1\]\)\|\(b\[1\]&c\[1\]\); \}'),
     r'vmx_vsel(&ctx->vr[\1], &ctx->vr[\2], &ctx->vr[\3], &ctx->vr[\4]);'),
    (re.compile(r'\{ uint32_t v\[4\]; for\(int i=0;i<4;i\+\+\) v\[i\]=\(uint32_t\)\(int32_t\)(-?\d+); ppu_vstu4\(' + _VR + r',v\); \}'),
     r'vmx_vspltisw(&ctx->vr[\2], \1);'),
]
VMX_MOVES_KEEP = os.environ.get('LIFT2RS_VMX_MOVES') == '0'
# A single-precision operation and its rounding, as one helper (ppu_rt: ppu_fadds ...).
FP_SINGLE = [
    (re.compile(r'\bppu_fp_single\(ppu_f(add|sub|mul|div)\((ctx->fpr\[\d+\], ctx->fpr\[\d+\])\)\)'), r'ppu_f\1s(\2)'),
    (re.compile(r'\bppu_fp_single\(ppu_fmadd_core\((ctx->fpr\[\d+\], ctx->fpr\[\d+\], ctx->fpr\[\d+\], \d, \d)\)\)'), r'ppu_fmadds_core(\1)'),
]
# stfs: the word as one helper (ppu_rt: ppu_stfs), which keeps small whole numbers whole while the processor flushes to zero.
STFS = re.compile(r'float ftmp = \(float\)(ctx->fpr\[\d+\]); uint32_t tmp; memcpy\(&tmp, &ftmp, 4\); vm_write32\((.*?), tmp\);')
VMX_LOOPS_KEEP = bool(os.environ.get('LIFT2RS_VMX_LOOPS'))
# LIFT2RS_VMX_LOOPS_CRATES=5,20: these crates keep the loops (rustc 1.100 crashed on ppu_005 with the
# calls, alone and four times running). The crates are still cut where the calls would put them:
# the split goes by source size, and a crate of another split would define functions its
# neighbours also define and leave others undefined. ORIG holds each changed body as it was.
VMX_LOOPS_CRATES = set(int(x) for x in os.environ.get('LIFT2RS_VMX_LOOPS_CRATES', '').split(',') if x.strip())
ORIG = {}



WRITES = [0, 0]


def write_if_changed(path, text, native_eol=False):
    """Write only when the bytes differ: cargo fingerprints path crates by
    mtime, so rewriting all 114 identical crates rebuilds every one of them."""
    data = (text.replace('\n', os.linesep) if native_eol else text).encode(locale.getpreferredencoding(False))
    try:
        with open(path, 'rb') as f:
            if f.read() == data:
                WRITES[1] += 1
                return False
    except FileNotFoundError:
        pass
    with open(path, 'wb') as f:
        f.write(data)
    WRITES[0] += 1
    print('lift2rs: wrote %s' % path)   # from a worker process too, where WRITES is not the parent's
    return True


def vmx_loops(line):
    if 'ppu_fp_single(' in line:
        for rx, to in FP_SINGLE:
            line = rx.sub(to, line)
    if 'float ftmp = (float)' in line:
        line = STFS.sub(r'vm_write32(\2, ppu_stfs(\1));', line)
    if 'ctx->vr[' not in line:
        return line
    if not VMX_LOOPS_KEEP and 'for (int i = 0; i < 16; i++)' in line:
        for rx, to in VMX_LOOPS:
            line = rx.sub(to, line)
    elif not VMX_MOVES_KEEP and 'vmx_' not in line and '{ uint' in line:
        for rx, to in VMX_MOVES:
            line = rx.sub(to, line)
    return line


TOK = re.compile(r'\s*(?:(0[xX][0-9A-Fa-f]+[uUlL]*|\d+\.\d*(?:[eE][-+]?\d+)?[fF]?|\d+[uUlL]*)|([A-Za-z_]\w*)|'
                 r'(->|\+\+|--|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||[-+*/%&|^]=|[-+*/%&|^~!<>=?:;,.(){}\[\]]))')
BINPREC = {'||': 1, '&&': 2, '|': 3, '^': 4, '&': 5, '==': 6, '!=': 6, '<': 7, '>': 7, '<=': 7, '>=': 7,
           '<<': 8, '>>': 8, '+': 9, '-': 9, '*': 10, '/': 10, '%': 10}
ASSIGN = {'=', '+=', '-=', '*=', '/=', '%=', '&=', '|=', '^=', '<<=', '>>='}


class Unsupported(Exception):
    pass


def tokenize(src):
    src = re.sub(r'/\*.*?\*/', ' ', src, flags=re.S)
    out, pos = [], 0
    n = len(src)
    while pos < n:
        m = TOK.match(src, pos)
        if not m:
            if src[pos:].strip() == '':
                break
            raise Unsupported('lex: ' + src[pos:pos + 30])
        pos = m.end()
        if m.group(1) is not None:
            out.append(('n', m.group(1)))
        elif m.group(2) is not None:
            out.append(('i', m.group(2)))
        else:
            out.append(('p', m.group(3)))
    return out


def rty(t):
    if isinstance(t, tuple):
        if t[0] == 'ptr':
            return '*mut ' + rty(t[1])
        return '[%s; %d]' % (rty(t[1]), t[2])
    return {'vr': 'PpuVr', 'ctx': 'PpuContext', 'void': 'u8', 'usize': 'usize'}.get(t, t)


def lit(v, t):
    bits, sg = INT[t]
    v &= (1 << bits) - 1
    if sg and v >> (bits - 1):
        v -= 1 << bits
        if v == -(1 << (bits - 1)):
            return '%s::MIN' % t
        return '(%d%s)' % (v, t)
    return '%d%s' % (v, t)


class E:  # an expression: Rust text, C type, constant value (ints), place-ness
    __slots__ = ('s', 't', 'k', 'place', 'st')

    def __init__(self, s, t, k=None, place=False, st=None):
        self.s, self.t, self.k, self.place, self.st = s, t, k, place, st   # st: the form used as a statement


def promote(t):
    if t == 'bool':
        return 'i32'
    if t in INT and INT[t][0] < 32:
        return 'i32'
    return t


def common(a, b):
    if 'f64' in (a, b):
        return 'f64'
    if 'f32' in (a, b):
        return 'f32'
    a, b = promote(a), promote(b)
    if a == b:
        return a
    (ab, asg), (bb, bsg) = INT[a], INT[b]
    if asg == bsg:
        return a if ab >= bb else b
    u, s = (a, b) if not asg else (b, a)
    return u if INT[u][0] >= INT[s][0] else s


class Gen:
    def __init__(self, toks, defined, cxx):
        self.t, self.i = toks, 0
        self.scopes = [{}]
        self.defined, self.cxx = defined, cxx
        self.calls, self.cvoid = set(), set()
        self.uniq = 0

    # ---- token helpers
    def peek(self, k=0):
        return self.t[self.i + k] if self.i + k < len(self.t) else ('e', '')

    def at(self, s, k=0):
        return self.peek(k)[1] == s and self.peek(k)[0] != 'n'

    def eat(self, s):
        if not self.at(s):
            raise Unsupported('expected %r got %r' % (s, self.peek()[1]))
        self.i += 1

    def opt(self, s):
        if self.at(s):
            self.i += 1
            return True
        return False

    def lookup(self, name):
        for sc in reversed(self.scopes):
            if name in sc:
                return sc[name]
        return None

    # ---- conversions
    def conv(self, e, to):
        f = e.t
        if f == to:
            return e
        if to == 'bool':
            return self.to_bool(e)
        if isinstance(to, tuple) and to[0] == 'ptr':
            if isinstance(f, tuple) and f[0] == 'arr':
                return E('(%s.as_mut_ptr() as %s)' % (e.s, rty(to)), to)
            if isinstance(f, tuple):
                return E('(%s as %s)' % (e.s, rty(to)), to)
            if f in INT:
                return E('(%s as usize as %s)' % (e.s, rty(to)), to)
            raise Unsupported('conv %r -> %r' % (f, to))
        if isinstance(f, tuple):
            raise Unsupported('conv %r -> %r' % (f, to))
        if to == 'usize':
            return E('((%s) as usize)' % e.s, to)
        if f == 'bool':
            if to in INT:
                return E('(%s as %s)' % (e.s, to), to)
            return E('(%s as i32 as %s)' % (e.s, to), to)
        if e.k is not None and to in INT and f in INT:
            return E(lit(e.k, to), to, e.k & ((1 << INT[to][0]) - 1) if not INT[to][1] else self.sx(e.k, to))
        if e.k is not None and to in ('f32', 'f64') and f in INT:
            return E('(%s as %s)' % (e.s, to), to)
        return E('(%s as %s)' % (e.s, to), to)

    @staticmethod
    def sx(v, t):
        bits = INT[t][0]
        v &= (1 << bits) - 1
        return v - (1 << bits) if v >> (bits - 1) else v

    def to_bool(self, e):
        t = e.t
        if t == 'bool':
            return e
        if e.k is not None:
            return E('true' if e.k else 'false', 'bool')
        if t in INT:
            return E('(%s != 0)' % e.s, 'bool')
        if t in ('f32', 'f64'):
            return E('(%s != 0.0)' % e.s, 'bool')
        if isinstance(t, tuple) and t[0] == 'ptr':
            return E('(!%s.is_null())' % e.s, 'bool')
        raise Unsupported('to_bool ' + repr(t))

    def kint(self, v, t):
        return E(lit(v, t), t, self.sx(v, t) if INT[t][1] else v & ((1 << INT[t][0]) - 1))

    # ---- types
    def is_type(self, k=0):
        tk = self.peek(k)
        return tk[0] == 'i' and (tk[1] in CTYPE or tk[1] == 'const')

    def parse_type(self):
        while self.opt('const'):
            pass
        name = self.peek()[1]
        if name not in CTYPE:
            raise Unsupported('type ' + name)
        self.i += 1
        t = CTYPE[name]
        if name == 'unsigned' and self.peek()[1] == 'int':
            self.i += 1
        while True:
            if self.opt('const'):
                continue
            if self.opt('*'):
                t = ('ptr', t)
                continue
            break
        return t

    # ---- expressions
    def expr(self):
        return self.assign()

    def assign(self):
        lhs = self.cond()
        op = self.peek()[1]
        if self.peek()[0] == 'p' and op in ASSIGN:
            self.i += 1
            rhs = self.assign()
            return self.do_assign(lhs, op, rhs)
        return lhs

    def do_assign(self, lhs, op, rhs):
        if not lhs.place:
            raise Unsupported('assign to non-place ' + lhs.s)
        if op == '=':
            v = self.conv(rhs, lhs.t)
        else:
            v = self.conv(self.binary(op[:-1], E(lhs.s, lhs.t), rhs), lhs.t)
        return E('{ %s = %s; %s }' % (lhs.s, v.s, lhs.s), lhs.t, st='%s = %s' % (lhs.s, v.s))

    def cond(self):
        c = self.binop(1)
        if self.opt('?'):
            a = self.expr()
            self.eat(':')
            b = self.cond()
            cb = self.to_bool(c)
            if isinstance(a.t, tuple) or isinstance(b.t, tuple):
                t = a.t
            elif a.t == 'bool' and b.t == 'bool':
                t = 'bool'
            else:
                t = common(a.t, b.t)
            a, b = self.conv(a, t), self.conv(b, t)
            if cb.s == 'true':
                return a
            if cb.s == 'false':
                return b
            return E('(if %s { %s } else { %s })' % (cb.s, a.s, b.s), t)
        return c

    def binop(self, minprec):
        lhs = self.unary()
        while True:
            op = self.peek()[1]
            if self.peek()[0] != 'p' or op not in BINPREC or BINPREC[op] < minprec:
                return lhs
            self.i += 1
            rhs = self.binop(BINPREC[op] + 1)
            lhs = self.binary(op, lhs, rhs)

    def binary(self, op, a, b):
        if op in ('&&', '||'):
            return E('(%s %s %s)' % (self.to_bool(a).s, op, self.to_bool(b).s), 'bool')
        ap = isinstance(a.t, tuple)
        bp = isinstance(b.t, tuple)
        if ap or bp:
            if op in ('+', '-') and ap and not bp:
                p = self.conv(a, ('ptr', a.t[1])) if a.t[0] == 'arr' else a
                off = '((%s) as isize)' % b.s
                if op == '-':
                    off = '%s.wrapping_neg()' % off
                return E('%s.offset(%s)' % (p.s, off), p.t)
            raise Unsupported('pointer binary ' + op)
        if op in ('<<', '>>'):
            t = promote(a.t)
            a = self.conv(a, t)
            if a.k is not None and b.k is not None and 0 <= b.k < INT[t][0]:
                v = (a.k << b.k) if op == '<<' else (a.k >> b.k)
                return self.kint(v, t)
            return E('%s.wrapping_%s((%s) as u32)' % (a.s, 'shl' if op == '<<' else 'shr', b.s), t)
        t = common(a.t, b.t)
        a, b = self.conv(a, t), self.conv(b, t)
        if op in ('==', '!=', '<', '>', '<=', '>='):
            return E('(%s %s %s)' % (a.s, op, b.s), 'bool')
        if t in ('f32', 'f64'):
            return E('(%s %s %s)' % (a.s, op, b.s), t)
        if a.k is not None and b.k is not None and op in '+-*&|^':
            v = {'+': a.k + b.k, '-': a.k - b.k, '*': a.k * b.k, '&': a.k & b.k, '|': a.k | b.k, '^': a.k ^ b.k}[op]
            return self.kint(v, t)
        if op in ('&', '|', '^'):
            return E('(%s %s %s)' % (a.s, op, b.s), t)
        m = {'+': 'wrapping_add', '-': 'wrapping_sub', '*': 'wrapping_mul', '/': 'wrapping_div', '%': 'wrapping_rem'}[op]
        return E('%s.%s(%s)' % (a.s, m, b.s), t)

    def unary(self):
        tk = self.peek()
        if tk[0] == 'p':
            op = tk[1]
            if op == '(' and self.is_type(1):
                self.i += 1
                if self.at('void') and self.at(')', 1):          # (void)expr
                    self.i += 2
                    e = self.unary()
                    return E('{ let _ = %s; }' % e.s, 'void')
                t = self.parse_type()
                self.eat(')')
                e = self.unary()
                return self.conv(e, t)
            if op in ('-', '~', '!', '&', '*', '--', '++', '+'):
                self.i += 1
                e = self.unary()
                if op == '!':
                    return E('(!%s)' % self.to_bool(e).s, 'bool')
                if op == '&':
                    if not e.place:
                        raise Unsupported('& of non-place')
                    return E('(&raw mut %s)' % e.s, ('ptr', e.t[1] if isinstance(e.t, tuple) and e.t[0] == 'arr' and False else e.t))
                if op == '*':
                    if not (isinstance(e.t, tuple) and e.t[0] == 'ptr'):
                        raise Unsupported('* of non-pointer')
                    return E('(*%s)' % e.s, e.t[1], None, True)
                if op in ('--', '++'):
                    m = 'wrapping_sub' if op == '--' else 'wrapping_add'
                    return E('{ %s = %s.%s(1); %s }' % (e.s, e.s, m, e.s), e.t, st='%s = %s.%s(1)' % (e.s, e.s, m))
                if op == '+':
                    return e
                t = promote(e.t)
                e = self.conv(e, t)
                if op == '-':
                    if t in ('f32', 'f64'):
                        return E('(-%s)' % e.s, t)
                    if e.k is not None:
                        return self.kint(-e.k, t)
                    return E('%s.wrapping_neg()' % e.s, t)
                if e.k is not None:
                    return self.kint(~e.k, t)
                return E('(!%s)' % e.s, t)
        return self.postfix()

    def postfix(self):
        e = self.primary()
        while True:
            if self.opt('['):
                idx = self.expr()
                self.eat(']')
                t = e.t
                if isinstance(t, tuple) and t[0] == 'arr':
                    ix = str(idx.k) if idx.k is not None and idx.k >= 0 else '(%s) as usize' % idx.s
                    e = E('%s[%s]' % (e.s, ix), t[1], None, True)
                elif isinstance(t, tuple) and t[0] == 'ptr':
                    e = E('(*%s.offset((%s) as isize))' % (e.s, idx.s), t[1], None, True)
                else:
                    raise Unsupported('index of ' + repr(t))
            elif self.at('++') or self.at('--'):
                m = 'wrapping_add' if self.peek()[1] == '++' else 'wrapping_sub'
                self.i += 1
                e = E('{ let __t = %s; %s = %s.%s(1); __t }' % (e.s, e.s, e.s, m), e.t, st='%s = %s.%s(1)' % (e.s, e.s, m))
            else:
                return e

    def primary(self):
        kind, v = self.peek()
        self.i += 1
        if kind == 'n':
            if '.' in v:
                if v[-1] in 'fF':
                    return E(v[:-1] + 'f32', 'f32')
                return E(v + ('0' if v.endswith('.') else '') + 'f64', 'f64')
            m = re.match(r'(0[xX][0-9A-Fa-f]+|\d+)([uUlL]*)$', v)
            val = int(m.group(1), 0)
            suf = m.group(2).lower()
            ishex = m.group(1)[:2].lower() == '0x'
            if 'u' in suf:
                t = 'u64' if 'll' in suf or val > 0xFFFFFFFF else 'u32'
            elif 'll' in suf:
                t = 'i64' if (val <= 0x7FFFFFFFFFFFFFFF or not ishex) else 'u64'
            elif val <= 0x7FFFFFFF:
                t = 'i32'
            elif ishex and val <= 0xFFFFFFFF:
                t = 'u32'
            elif val <= 0x7FFFFFFFFFFFFFFF:
                t = 'i64'
            else:
                t = 'u64'
            return self.kint(val, t)
        if kind == 'p' and v == '(':
            e = self.expr()
            self.eat(')')
            return e
        if kind != 'i':
            raise Unsupported('primary ' + v)
        if v == 'ctx':
            if self.opt('->'):
                f = self.peek()[1]
                self.i += 1
                if f not in CTX:
                    raise Unsupported('ctx field ' + f)
                return E('(*ctx).%s' % f, CTX[f], None, True)
            return E('ctx', ('ptr', 'ctx'))
        if v == 'vm_base':
            return E('vm_base_ptr()', ('ptr', 'u8'))
        if self.at('('):
            return self.call(v)
        t = self.lookup(v)
        if t is None:
            raise Unsupported('identifier ' + v)
        return E(v, t, None, True)

    def args(self):
        self.eat('(')
        out = []
        while not self.at(')'):
            out.append(self.assign())
            if not self.opt(','):
                break
        self.eat(')')
        return out

    def call(self, name):
        if name == 'VM_RAW_LD' or name == 'VM_RAW_ST':
            self.eat('(')
            t = self.parse_type()
            self.eat(',')
            suffix = {'u8': '8', 'u16': '16w', 'u32': '32', 'u64': '64'}[t]
            ea = self.conv(self.assign(), 'u64')
            if name == 'VM_RAW_LD':
                self.eat(')')
                return E('vm_raw_ld%s(&_mm, %s)' % (suffix, ea.s), t)
            self.eat(',')
            val = self.conv(self.assign(), t)
            self.eat(')')
            return E('vm_raw_st%s(&_mm, %s, %s)' % (suffix, ea.s, val.s), 'void')
        if name == 'PPU_FENCE':
            self.eat('(')
            o = self.peek()[1]
            self.i += 1
            self.eat(')')
            return E('fence_%s()' % o, 'void')
        if name == 'DRAIN_TRAMPOLINE':
            self.args()
            return E('', 'void')
        a = self.args()
        if name in FUNCS:
            rn, params, ret, mm = FUNCS[name]
            if len(a) != len(params):
                raise Unsupported('arity ' + name)
            s = ', '.join(self.conv(x, p).s for x, p in zip(a, params))
            return E('%s(%s%s)' % (rn, '&_mm, ' if mm else '', s), ret)
        if len(a) == 1 and a[0].s == 'ctx':              # a guest function, or a hand-written hook
            if name in self.defined:
                self.calls.add(name)
                return E('call(%s, ctx)' % rf(name), 'void')
            self.cvoid.add(name)
            return E('%s(ctx)' % name, 'void')
        raise Unsupported('call ' + name)

    # ---- statements. Returns Rust text; `goto` is emitted as a marker the
    # function emitter resolves, since the block numbering is only known later.
    def tail(self, name):
        if name in self.defined:
            self.calls.add(name)
            return 'return %s as usize;' % rf(name)
        self.cvoid.add(name)
        return '{ %s(ctx); return 0; }' % name

    def stmt(self):
        kind, v = self.peek()
        if kind == 'p':
            if v == ';':
                self.i += 1
                return ''
            if v == '{':
                self.i += 1
                self.scopes.append({})
                parts = []
                while not self.at('}'):
                    parts.append(self.stmt())
                self.i += 1
                self.scopes.pop()
                return '{ ' + ' '.join(p for p in parts if p) + ' }'
        if kind == 'i':
            if v == 'PPU_MM_SNAP':
                self.i += 1
                return ''
            if v == 'extern':
                # A block-scope declaration of a hand-written hook
                # (`extern void tm_x(ppu_context*);`): the call that follows is
                # what matters, and call() declares the hook for the crate.
                while not self.at(';'):
                    self.i += 1
                self.i += 1
                return ''
            if v == 'return':
                self.i += 1
                self.eat(';')
                return 'return 0;'
            if v == 'goto':
                lab = self.peek(1)[1]
                self.i += 2
                self.eat(';')
                return '{ pc = @%s@; continue \'d; }' % lab
            if v == 'if':
                self.i += 1
                self.eat('(')
                c = self.to_bool(self.expr())
                self.eat(')')
                body = self.stmt()
                s = 'if %s { %s }' % (c.s, body)
                if self.at('else') and self.peek()[0] == 'i':
                    self.i += 1
                    s += ' else { %s }' % self.stmt()
                return s
            if v == 'for':
                self.i += 1
                self.eat('(')
                self.scopes.append({})
                init = self.stmt()
                c = self.to_bool(self.expr())
                self.eat(';')
                step = ''
                if not self.at(')'):
                    se = self.expr()
                    step = se.st or se.s
                self.eat(')')
                body = self.stmt()
                self.scopes.pop()
                return '{ %s while %s { %s %s; } }' % (init, c.s, body, step)
            if v == 'switch':
                return self.switch()
            if v == 'g_trampoline_fn':                    # g_trampoline_fn = (void(*)(void*))NAME; return;
                seq = [t[1] for t in self.t[self.i + 1:self.i + 12]]
                if seq[:10] != ['=', '(', 'void', '(', '*', ')', '(', 'void', '*', ')'] or seq[10] != ')':
                    raise Unsupported('trampoline form')
                name = self.t[self.i + 12][1]
                self.i += 13
                self.eat(';')
                if not (self.at('return') and self.at(';', 1)):
                    raise Unsupported('trampoline without return')
                self.i += 2
                return self.tail(name)
            if self.is_type():
                return self.decl()
        e = self.expr()
        self.eat(';')
        if e.st:
            return e.st + ';'
        return (e.s + ';') if e.s else ''

    def decl(self):
        base = self.parse_type()
        parts = []
        while True:
            t = base
            while self.opt('*'):
                t = ('ptr', t)
            name = self.peek()[1]
            self.i += 1
            if self.opt('['):
                n = self.expr()
                self.eat(']')
                if n.k is None:
                    raise Unsupported('array size')
                t = ('arr', t, n.k)
            init = None
            if self.opt('='):
                init = self.conv(self.assign(), t)
            self.scopes[-1][name] = t
            if init is None:
                if isinstance(t, tuple) and t[0] == 'arr':
                    z = '[0%s; %d]' % ('.0' if t[1] in ('f32', 'f64') else '', t[2])
                elif isinstance(t, tuple):
                    z = 'core::ptr::null_mut()'
                else:
                    z = '0.0' if t in ('f32', 'f64') else '0'
                parts.append('let mut %s: %s = %s;' % (name, rty(t), z))
            else:
                parts.append('let mut %s: %s = %s;' % (name, rty(t), init.s))
            if not self.opt(','):
                break
        self.eat(';')
        return ' '.join(parts)

    def switch(self):
        self.i += 1
        self.eat('(')
        sel = self.expr()
        self.eat(')')
        self.eat('{')
        arms = []
        while not self.at('}'):
            if self.at('case'):
                self.i += 1
                k = self.conv(self.cond(), sel.t)
                self.eat(':')
                pat = k.s.strip('()')
            else:
                self.eat('default')
                self.eat(':')
                pat = '_'
            body = []
            while not (self.at('case') or self.at('default') or self.at('}')):
                body.append(self.stmt())
            arms.append('%s => { %s }' % (pat, ' '.join(b for b in body if b)))
        self.i += 1
        if not any(a.startswith('_ =>') for a in arms):
            arms.append('_ => {}')
        return 'match %s { %s }' % (sel.s, ' '.join(arms))


def rf(name):
    return 'rf_' + name[5:]


def mangled(name, cxx):
    return '?%s@@YAXPEAUppu_context@@@Z' % name if cxx else name


# --------------------------------------------------------------------------------------------
# Registers as locals.
#
# The lifter keeps every guest register in the context (memory): each PowerPC instruction is a
# load, an operation and a store, and a value that lives in a register on the console travels
# through memory between every two instructions here. This pass gives each function local
# variables for the registers it names. They are written back to the context before anything
# that can see the context (a call that takes `ctx`, a return) and read again after such a call,
# so every other function, the runtime and the HLE layer see exactly what they saw before.
#
#  - may-be-dirty (forward): which locals can differ from the context at a point = what a flush
#    there writes back;
#  - live (backward, a flush counting as a read of what it writes): which locals are read again
#    before being written = what is reloaded after a call. A local that is not reloaded is never
#    read, by a flush either.
REGCACHE = True
# LIFT2RS_RC_COARSE=1: every register whose address is taken counts as read and written (the
# first version of the pass).
RAW_PRECISE = not os.environ.get('LIFT2RS_RC_COARSE')
# LIFT2RS_RC_NOFLAGS=1 (testing): cr and xer stay in the context.
if os.environ.get('LIFT2RS_RC_NOFLAGS'):
    REG_RE = re.compile(r'\(\*ctx\)\.(?:(gpr|fpr|vr)\[(\d+)\]|(lr|ctr)\b)')
    OTHER_CTX_RE = re.compile(r'\(\*ctx\)\.(?:cr|xer|vscr|fpscr|reserve_addr|reserve_value|reserve_valid|cia|thread_id|vrsave)\b')
else:
    REG_RE = re.compile(r'\(\*ctx\)\.(?:(gpr|fpr|vr)\[(\d+)\]|(cr|xer|lr|ctr)\b)')
    OTHER_CTX_RE = re.compile(r'\(\*ctx\)\.(?:vscr|fpscr|reserve_addr|reserve_value|reserve_valid|cia|thread_id|vrsave)\b')
BARE_CTX_RE = re.compile(r'(?<![*\w])ctx\b')
RET_RE = re.compile(r'\breturn\b[^;]*;')
GOTO_RE = re.compile(r'@(\w+)@')
ASSIGN_RE = re.compile(r'\s*(?:[-+*/|&^%]|<<|>>)?=(?!=)')
PLAIN_ASSIGN_RE = re.compile(r'\s*=(?!=)')
REG_TYPES = {'gpr': 'u64', 'fpr': 'f64', 'vr': 'PpuVr', 'cr': 'u32', 'xer': 'u32', 'lr': 'u64', 'ctr': 'u64'}


def reg_key(m):
    return (m.group(1), int(m.group(2))) if m.group(1) else (m.group(3), -1)


def reg_local(k):
    return ('x%s%d' % (k[0][0], k[1])) if k[1] >= 0 else 'x' + k[0]


def reg_ctx(k):
    return ('(*ctx).%s[%d]' % k) if k[1] >= 0 else '(*ctx).%s' % k[0]


def ctx_call_spans(s):
    """(start, end) of every call expression that passes `ctx` itself."""
    spans = []
    for m in BARE_CTX_RE.finditer(s):
        if any(a <= m.start() < b for a, b in spans):
            continue
        depth, i = 0, m.start() - 1
        while i >= 0:                                   # the '(' this argument list opens with
            c = s[i]
            if c == ')':
                depth += 1
            elif c == '(':
                if depth == 0:
                    break
                depth -= 1
            i -= 1
        if i < 0:
            raise Unsupported('ctx outside a call: ' + s[:80])
        j = i
        while j > 0 and (s[j - 1].isalnum() or s[j - 1] in '_:'):
            j -= 1
        if j == i:
            raise Unsupported('ctx in a parenthesis that is not a call: ' + s[:80])
        depth, e = 0, i
        while e < len(s):
            c = s[e]
            if c == '(':
                depth += 1
            elif c == ')':
                depth -= 1
                if depth == 0:
                    break
            e += 1
        if e >= len(s):
            raise Unsupported('unbalanced call: ' + s[:80])
        spans.append((j, e + 1))
    return sorted(spans)


# A register whose address is passed to a runtime helper: what the helper does with it. The first
# argument of every vmx_* helper is its destination and is only written (all sixteen bytes; the
# helpers compute into a temporary first); their other pointer arguments are only read. Anything
# not listed here counts as read and written.
RAW_ROLES = {'vm_raw_ld16': {1: 'w'}, 'vm_raw_st16': {2: 'r'}, 'vmx_lvlx': {1: 'w'}, 'vmx_lvrx': {1: 'w'},   # (&_mm is argument 0)
             'ppu_vstu4': {0: 'w'}, 'ppu_vstf4': {0: 'w'},
             'ppu_vldu4': {0: 'r'}, 'ppu_vldf4': {0: 'r'}, 'memcpy': {0: 'rw', 1: 'r'},
             'vmx_rate_lost': {0: 'rw'}, 'tm_rate_ground': {3: 'r'}}             # (the first leaves its register alone at 30 pictures)
CONTROL_RE = re.compile(r'\b(?:if|match|while|loop|for|return|continue|break)\b|@')


def raw_role(s, at):
    """'r', 'w' or 'rw' for the `&raw mut <register>` that starts at s[at]."""
    depth, i = 0, at - 1
    while i >= 0:
        c = s[i]
        if c == ')':
            depth += 1
        elif c == '(':
            if depth:
                depth -= 1
            else:
                j = i
                while j > 0 and (s[j - 1].isalnum() or s[j - 1] == '_'):
                    j -= 1
                name = s[j:i]
                if name:                                  # the call this is an argument of
                    arg, d2 = 0, 0
                    for ch in s[i + 1:at]:
                        if ch == '(':
                            d2 += 1
                        elif ch == ')':
                            d2 -= 1
                        elif ch == ',' and d2 == 0:
                            arg += 1
                    if name in RAW_ROLES:
                        return RAW_ROLES[name].get(arg, 'rw')
                    if name.startswith('vmx_'):
                        return 'w' if arg == 0 else 'r'
                    return 'rw'
                # a grouping or cast parenthesis: keep going outwards, unless something is applied
                # to the group (a dereference, a field, a method): then it is not a bare argument
                k = i - 1
                while k >= 0 and s[k] == ' ':
                    k -= 1
                if k >= 0 and s[k] not in '(,':
                    return 'rw'
        elif c in ';{}' and depth == 0:
            return 'rw'
        i -= 1
    return 'rw'


class StmtInfo:
    __slots__ = ('mention', 'writes', 'uses', 'kill', 'calls', 'rets', 'gotos', 'simple_call', 'pure_ret', 'F', 'R')


def stmt_info(s):
    it = StmtInfo()
    it.mention, it.writes, it.uses, it.kill = set(), set(), set(), set()
    whole = set()                    # registers this statement overwrites in full (no control flow)
    for m in REG_RE.finditer(s):
        k = reg_key(m)
        it.mention.add(k)
        tail = s[m.end():m.end() + 8]
        if s[max(0, m.start() - 9):m.start()] == '&raw mut ':
            role = raw_role(s, m.start() - 9) if RAW_PRECISE else 'rw'
            if 'w' in role:
                it.writes.add(k)
            if 'r' in role:
                it.uses.add(k)
            if role == 'w':
                whole.add(k)
        elif ASSIGN_RE.match(tail):
            it.writes.add(k)
            if not PLAIN_ASSIGN_RE.match(tail):
                it.uses.add(k)
        else:
            it.uses.add(k)
    it.calls = ctx_call_spans(s)
    rest = s
    for a, b in reversed(it.calls):
        rest = rest[:a] + rest[b:]
    if re.search(r'\bctx\b', OTHER_CTX_RE.sub('', REG_RE.sub('', rest))):
        raise Unsupported('use of ctx not understood: ' + s[:90])
    it.rets = [(m.start(), m.end()) for m in RET_RE.finditer(s)]
    it.gotos = GOTO_RE.findall(s)
    st = s.strip()
    it.simple_call = len(it.calls) == 1 and not it.rets and not it.gotos and \
        st == s[it.calls[0][0]:it.calls[0][1]] + ';'
    it.pure_ret = len(it.rets) == 1 and not it.calls and not it.gotos and \
        re.fullmatch(r'(?:\{\s*)?return\b[^;]*;(?:\s*\})?', st) is not None
    if RAW_PRECISE and whole and not it.calls and not it.rets and not it.gotos and not CONTROL_RE.search(s):
        it.kill |= whole - it.uses
    if not it.calls and not it.rets and not it.gotos:
        m = REG_RE.match(st)
        if m and PLAIN_ASSIGN_RE.match(st[m.end():]) and st.endswith(';') and st.count(';') == 1 and '{' not in st:
            k = reg_key(m)
            if not any(reg_key(q) == k for q in REG_RE.finditer(st[m.end():])):
                it.kill.add(k)
    it.F, it.R = None, None
    return it


def regcache(blocks):
    """blocks: [[label, [stmt, ...]], ...] with (*ctx) registers -> (entry declarations, blocks
    over locals with flushes and reloads)."""
    infos = [[stmt_info(s) for s in stmts] for _, stmts in blocks]
    index = {b[0]: i for i, b in enumerate(blocks)}
    n = len(blocks)
    used = set()
    for bi in infos:
        for it in bi:
            used |= it.mention
            for g in it.gotos:
                if g not in index:
                    raise Unsupported('goto to unknown label ' + g)
    if not used:
        return [], blocks
    # may-be-dirty, forward
    din = [set() for _ in range(n)]
    changed = True
    while changed:
        changed = False
        for b in range(n):
            cur = set(din[b])
            for it in infos[b]:
                if it.calls or it.rets:
                    it.F = cur | it.writes
                after = set() if it.simple_call else cur | it.writes
                for g in it.gotos:
                    t = index[g]
                    if not after <= din[t]:
                        din[t] |= after
                        changed = True
                cur = after
            if b + 1 < n and not cur <= din[b + 1]:
                din[b + 1] |= cur
                changed = True
    # live, backward
    lin = [set() for _ in range(n)]
    changed = True
    while changed:
        changed = False
        for b in range(n - 1, -1, -1):
            live = set(lin[b + 1]) if b + 1 < n else set()
            for it in reversed(infos[b]):
                la = set(live)
                for g in it.gotos:
                    la |= lin[index[g]]
                if it.simple_call:
                    it.R = la
                    live = set(it.F)
                elif it.pure_ret:
                    live = set(it.F)
                elif it.calls or it.rets:
                    it.R = la | it.uses | it.F
                    live = la | it.uses | it.F
                else:
                    live = (la - it.kill) | it.uses
            if live != lin[b]:
                lin[b] = live
                changed = True
    # rewrite
    def loc(m):
        return reg_local(reg_key(m))

    def flush(F):
        return ' '.join('%s = %s;' % (reg_ctx(k), reg_local(k)) for k in sorted(F))

    def reload(R):
        return ' '.join('%s = %s;' % (reg_local(k), reg_ctx(k)) for k in sorted(R))
    out = []
    for (lab, stmts), bi in zip(blocks, infos):
        new = []
        for s, it in zip(stmts, bi):
            pieces = sorted([(a, b, 'c') for a, b in it.calls] + [(a, b, 'r') for a, b in it.rets])
            t, at = '', 0
            for a, b, kind in pieces:
                if a < at:
                    raise Unsupported('a return inside a call: ' + s[:80])
                t += REG_RE.sub(loc, s[at:a])
                body = REG_RE.sub(loc, s[a:b])
                if kind == 'c':
                    t += '{ %s let __c = %s; %s __c }' % (flush(it.F), body, reload(it.R))
                else:
                    t += '{ %s %s }' % (flush(it.F), body)
                at = b
            t += REG_RE.sub(loc, s[at:])
            new.append(t)
        out.append([lab, new])
    # Only a register that is read before it is written on some path (live at entry; a flush
    # counts as a read) is loaded from the context at entry. The others start as zero: nothing
    # reads that. (Loading all of them made every call of a large function copy forty registers
    # it mostly never looked at.) LIFT2RS_RC_LOAD_ALL=1 loads every one, as the first version did.
    zero = {'u64': '0', 'u32': '0', 'f64': '0.0', 'PpuVr': 'PpuVr { d: [0; 2] }'}
    load_all = bool(os.environ.get('LIFT2RS_RC_LOAD_ALL'))
    decls = ['let mut %s: %s = %s;' % (reg_local(k), REG_TYPES[k[0]],
                                       reg_ctx(k) if (load_all or k in lin[0]) else zero[REG_TYPES[k[0]]])
             for k in sorted(used)]
    return decls, out


def convert_function(name, body, defined, cxx):
    """One lifted function -> (rust text, guest callees, C-void callees)."""
    g = Gen(tokenize(body), defined, cxx)
    blocks = [[None, []]]          # [label, statements]
    hoisted = []
    while g.i < len(g.t):
        if g.peek()[0] == 'i' and g.at(':', 1) and g.peek()[1] not in ('default',):
            blocks.append([g.peek()[1], []])
            g.i += 2
            continue
        if g.is_type() and len(blocks) >= 1:
            # function-scope declaration: visible in every block
            start = len(g.scopes[0])
            s = g.decl()
            for part in re.findall(r'let mut (\w+): ([^=]+?) = (.*?);(?= let mut |$)', s):
                hoisted.append('let mut %s: %s = %s;' % (part[0], part[1].strip(), zero_of(part[1].strip())))
                blocks[-1][1].append('%s = %s;' % (part[0], part[2]))
            continue
        s = g.stmt()
        if s:
            blocks[-1][1].append(s)
    blocks[-1][1].append('return 0;')
    decls = []
    if REGCACHE:
        decls, blocks = regcache(blocks)
    # With the registers as locals no lifted function is inlined into another: letting the
    # compiler do it crashed rustc 1.100 (an access violation while compiling a whole crate;
    # every part of the crate compiled by itself, and so did the crate with only its small leaf
    # functions left inlinable -- not narrowed down further).
    attr = '#[inline(never)]\n' if REGCACHE else ''
    out = [attr + '#[no_mangle]\npub unsafe extern "C" fn %s(ctx: *mut PpuContext) -> usize {' % rf(name), '    let _mm = mm_take();']
    out += ['    ' + h for h in hoisted]
    out += ['    ' + d for d in decls]
    if len(blocks) == 1:
        out += ['    ' + s for s in blocks[0][1]]
    else:
        index = {b[0]: i for i, b in enumerate(blocks)}
        out.append("    let mut pc: u32 = 0;\n    'd: loop { match pc {")
        for i, (lab, stmts) in enumerate(blocks):
            out.append('    %d => {' % i)
            for s in stmts:
                def sub(m):
                    if m.group(1) not in index:
                        raise Unsupported('goto to unknown label ' + m.group(1))
                    return str(index[m.group(1)])
                out.append('        ' + re.sub(r'@(\w+)@', sub, s))
            if i + 1 < len(blocks):
                out.append('        pc = %d;' % (i + 1))
            out.append('    }')
        out.append('    _ => unsafe { core::hint::unreachable_unchecked() },\n    } }')
    out.append('}')
    out.append('#[export_name = "%s"]\npub unsafe extern "C" fn %s(ctx: *mut PpuContext) { call(%s, ctx) }\n'
               % (mangled(name, cxx), name, rf(name)))
    return '\n'.join(out), g.calls, g.cvoid


def zero_of(t):
    if t.startswith('['):
        return '[0%s; %s]' % ('.0' if 'f32' in t or 'f64' in t else '', t[1:-1].split(';')[1].strip())
    if t.startswith('*'):
        return 'core::ptr::null_mut()'
    return '0.0' if t in ('f32', 'f64') else '0'


FUNC_RE = re.compile(r'^void (func_\w+)\(ppu_context\* ctx\) \{$')
TABLE_RE = re.compile(r'^\s*\{ (0x[0-9A-Fa-f]+)ULL, (\w+), "(\w+)" \},')


def read_unit(path):
    """Yield (name, body text) for every function of one lifted .cpp; also table rows."""
    funcs, table = [], []
    name, buf, obuf = None, [], []
    with open(path, encoding='latin1') as f:
        for line in f:
            if name is None:
                m = FUNC_RE.match(line)
                if m:
                    name, buf, obuf = m.group(1), [], []
                else:
                    m = TABLE_RE.match(line)
                    if m:
                        table.append((int(m.group(1), 16), m.group(2)))
            elif line.rstrip('\n') == '}':
                funcs.append((name, ''.join(buf)))
                if VMX_LOOPS_CRATES and buf != obuf:
                    ORIG[name] = ''.join(obuf)
                name = None
            else:
                buf.append(vmx_loops(line))
                obuf.append(line)
    return funcs, table


def work(task):
    idx, items, defined, cxx, outdir, regc = task
    global REGCACHE
    REGCACHE = regc
    texts, calls, cvoid, failed, here = [], set(), set(), [], set()
    # LIFT2RS_RC_RANGE=lo:hi (testing): registers-as-locals only for functions lo..hi-1 of the crate
    rng = os.environ.get('LIFT2RS_RC_RANGE')
    lo, hi = (int(x) for x in rng.split(':')) if rng else (0, 1 << 30)
    # LIFT2RS_RC_SKIP=name,name: functions kept in the old form
    skip = set(filter(None, os.environ.get('LIFT2RS_RC_SKIP', '').split(',')))
    for fi, (name, body) in enumerate(items):
        here.add(name)
        REGCACHE = regc and lo <= fi < hi and name not in skip
        try:
            t, c, v = convert_function(name, body, defined, cxx)
        except Unsupported as e:
            failed.append((name, str(e)))
            continue
        except Exception as e:                      # a bug here must name its function
            failed.append((name, 'INTERNAL %s: %s' % (type(e).__name__, e)))
            continue
        texts.append(t)
        calls |= c
        cvoid |= v
    ext = ['    fn %s(ctx: *mut PpuContext) -> usize;' % rf(n) for n in sorted(calls - here)]
    ext += ['    #[link_name = "%s"]\n    fn %s(ctx: *mut PpuContext);' % (mangled(n, cxx), n) for n in sorted(cvoid)]
    crate = 'ppu_%03d' % idx
    d = os.path.join(outdir, crate, 'src')
    os.makedirs(d, exist_ok=True)
    write_if_changed(os.path.join(outdir, crate, 'Cargo.toml'),
        '[package]\nname = "%s"\nversion = "0.1.0"\nedition = "2021"\n\n[dependencies]\nppu_rt = { path = "../../crates/ppu_rt" }\n' % crate, native_eol=True)
    write_if_changed(os.path.join(d, 'lib.rs'),
        '//! Generated by tools/lift2rs.py from the lifted PPU code -- do not edit.\n#![no_std]\n#![allow(warnings)]\nuse ppu_rt::*;\n'
        + 'extern "C" {\n' + '\n'.join(ext) + '\n}\n\n' + '\n'.join(texts))
    return idx, len(texts), failed, sum(t.count('\n') for t in texts)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--src', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--chunk-bytes', type=int, default=4_000_000, help='C source bytes per generated crate')
    ap.add_argument('--cxx-names', action='store_true', help='export func_* under their MSVC C++ names (C++ harness)')
    ap.add_argument('--only', type=int, default=-1, help='generate only this crate index (testing)')
    ap.add_argument('--no-regcache', action='store_true', help='keep every register in the context (the old output)')
    ap.add_argument('-j', type=int, default=os.cpu_count())
    ap.add_argument('--ipra', action='store_true', help='whole-program register analysis (tools/ipra.py)')
    ap.add_argument('--elf', default='', help='--ipra: the game image, for its function descriptors')
    ap.add_argument('--poison', action='store_true', help='--ipra: write a pattern into every stale context slot (testing)')
    ap.add_argument('--keep-going', action='store_true', help='--ipra: go on when a function cannot be converted (testing)')
    a = ap.parse_args()
    if a.ipra:
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))      # (python -I leaves it out)
        import ipra
        groups, table, chunks = ipra.run(a)
        if a.only >= 0:
            return
        # stitched pieces have no function of their own; one the port replaces by hand keeps its row (its original is <name>_lifted)
        rows = [(x, n) for x, n in table if n in groups or n + '_lifted' in groups]
        have = {x for x, _ in rows}
        lost = [x for x in ipra.descriptors(a.elf, {x: n for x, n in table}) if x not in have] if a.elf else []
        if lost:                                                     # a call through a pointer would find nothing there
            sys.exit('lift2rs: %d functions with a descriptor are missing from the table: %s' % (len(lost), ' '.join('%08X' % x for x in lost[:20])))
        return umbrella(a, rows, chunks, {n: ipra.sv(n) for n in ipra.SV})
    global REGCACHE
    REGCACHE = not a.no_regcache
    funcs, table = [], []
    for p in sorted(glob.glob(os.path.join(glob.escape(a.src), 'ppu_recomp_*.cpp'))):
        f, t = read_unit(p)
        funcs += f
        table += t
    defined = frozenset(n for n, _ in funcs)
    chunks, cur, size = [], [], 0
    for item in funcs:
        cur.append(item)
        size += len(item[1])
        if size >= a.chunk_bytes:
            chunks.append(cur)
            cur, size = [], 0
    if cur:
        chunks.append(cur)
    for i in VMX_LOOPS_CRATES:
        if i < len(chunks):
            chunks[i] = [(n, ORIG.get(n, b)) for n, b in chunks[i]]
            print('crate ppu_%03d keeps the byte loops (%d of its functions had them)' % (i, sum(1 for n, _ in chunks[i] if n in ORIG)))
    tasks = [(i, c, defined, a.cxx_names, a.out, REGCACHE) for i, c in enumerate(chunks) if a.only < 0 or i == a.only]
    print('%d functions, %d table rows, %d crates' % (len(funcs), len(table), len(chunks)))
    done = fail = lines = 0
    reasons = {}
    with Pool(a.j) as pool:
        for idx, n, failed, ln in pool.imap_unordered(work, tasks):
            done += n
            lines += ln
            fail += len(failed)
            for name, why in failed:
                reasons.setdefault(re.sub(r'\b(func|loc)_[0-9A-F]{8}\w*', 'X', why)[:90], []).append(name)
    print('converted %d functions (%d lines of Rust), %d failed' % (done, lines, fail))
    for why, names in sorted(reasons.items(), key=lambda kv: -len(kv[1]))[:40]:
        print('  %6d  %s   e.g. %s' % (len(names), why, names[0]))
    if a.only >= 0:
        return
    umbrella(a, table, chunks)


def umbrella(a, table, chunks, sv={}):
    # the function table + umbrella crate
    d = os.path.join(a.out, 'tm_ppu', 'src')
    os.makedirs(d, exist_ok=True)
    names = sorted({n for _, n in table})
    f = io.StringIO()
    f.write('[package]\nname = "tm_ppu"\nversion = "0.1.0"\nedition = "2021"\n\n[lib]\ncrate-type = ["rlib", "staticlib"]\n\n[dependencies]\nppu_rt = { path = "../../crates/ppu_rt" }\n')
    for i in range(len(chunks)):
        f.write('ppu_%03d = { path = "../ppu_%03d" }\n' % (i, i))
    # hand-written native Rust for the hottest guest functions (hle_extra.cpp calls in)
    native = os.path.isdir(os.path.join(a.out, '..', 'crates', 'tm_native'))
    if native:
        f.write('tm_native = { path = "../../crates/tm_native" }\n')
    write_if_changed(os.path.join(a.out, 'tm_ppu', 'Cargo.toml'), f.getvalue(), native_eol=True)
    with io.StringIO() as f:
        f.write('//! Generated by tools/lift2rs.py: the guest function table and the lifted crates.\n%s#![allow(warnings)]\nuse ppu_rt::*;\n' % ('' if native else '#![no_std]\n'))      # (tm_native, and the static library of our own build, bring the standard library)
        for i in range(len(chunks)):
            f.write('pub use ppu_%03d as _;\n' % i)
        if native:
            f.write('pub use tm_native as _;\n')
        f.write('extern "C" {\n')
        for n in names:
            f.write('    #[link_name = "%s"]\n    fn %s(ctx: *mut PpuContext);\n' % (mangled(n, a.cxx_names), n))
        f.write('}\nextern "sysv64" {\n')
        for n in names:
            if n in sv: f.write('    fn %s(ctx: *mut PpuContext);\n' % sv[n])
        f.write('}\n#[no_mangle]\npub static function_table: [FuncEntry; %d] = [\n' % (len(table) + 1))
        for addr, n in table:
            f.write('    FuncEntry { addr: 0x%X, func: Some(%s), name: b"%s\\0".as_ptr() },\n' % (addr, n, n))
        # the last row names no function; its address says which mode the processor must be in for this code (ppu_loader.cpp: ppu_float_mode)
        f.write('    FuncEntry { addr: HOST_FLOATS as u64, func: None, name: core::ptr::null() },\n];\n')
        f.write('#[no_mangle]\npub static function_table_count: u64 = %d;\n' % len(table))
        # the same rows' entries for calls through pointers (ppu_loader.cpp: ppu_icall_tab_sv)
        f.write('#[no_mangle]\npub static function_table_sv: [Option<SvFn>; %d] = [\n' % (len(table) + 1))
        for addr, n in table: f.write('    %s,\n' % ('Some(%s)' % sv[n] if n in sv else 'None'))
        f.write('    None,\n];\n')
        write_if_changed(os.path.join(d, 'lib.rs'), f.getvalue())
    write_if_changed(os.path.join(a.out, 'members.txt'),
        '\n'.join(['"recomp/ppu_%03d"' % i for i in range(len(chunks))] + ['"recomp/tm_ppu"']), native_eol=True)
    print('lift2rs: %d file(s) written, %d unchanged' % (WRITES[0], WRITES[1]))


if __name__ == '__main__':
    main()
