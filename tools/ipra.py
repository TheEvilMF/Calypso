#!/usr/bin/env python3
# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""ipra -- whole-program register analysis for the lifted PPU code (used by lift2rs.py --ipra).

The first generator kept the guest's registers in the context at every function boundary: each
call wrote every register that might have changed and read back every one still needed, each
function saved and restored its callee-saved registers twice (host copies and the guest stack),
and a function the lifter had cut into pieces paid all of that at every jump between the pieces.
Here the registers are local variables of the Rust function and the context is only the place
where values are handed over. For every function the program-wide analysis finds

    IN    registers whose value at entry it needs
    DEF   registers that can hold another value when it returns (a callee-saved register that is
          restored on every way out is not in it, and that is proven, not assumed)
    LO    registers some caller reads after it returns
    CLOB  context slots it may leave with something else than the register's value

and a call then stores only IN(callee), and reads back only DEF(callee) that is still needed.

Steps (each function = one "group": a function plus the pieces only it jumps into):
  0  text: cr as eight fields, xer as the carry bit (nothing in the title sets SO/OV), r2 as the
     constant it is (one TOC for all 14,410 function descriptors); pieces stitched together
  1  DEF, by following values forward (entry values through registers, host copies and stack
     slots); saves to the guest stack whose only purpose is the restore are dropped
  2  IN and LO, by strongly-live variables backward (a pure statement whose results nobody needs
     does not count, and is not emitted)
  2b ARGS and RET: up to five integer and eight float or vector registers that most callers have just computed travel in the
     processor's registers (the System V convention, which has room for them; Windows' own has three), and so does
     one result; the rest stays in the context
  3  CLOB and "context slot may be stale" forward
  4  emission

What is assumed, not proven (the PowerPC 64 ABI, for code reached through a pointer or written by
hand): arguments in r3-r10, f1-f13, v2-v13, results in r3, r4, f1, f2, v2; r14-r31, f14-f31, v20-v31, cr2-cr4
survive a call; nobody reads another function's register save area.  --poison writes a pattern into
every context slot the analysis calls stale, so that a wrong conclusion shows at once.
"""
import collections, glob, os, re, sys, time
import multiprocessing as mp

import lift2rs as L

TOC = 0x00F31AC0
OPT = set(filter(None, os.environ.get('IPRA_OFF', '').split(',')))   # merge, drop, tail, pure, flow, icall, args, left: switch a part off (testing)
CAP = int(os.environ.get('IPRA_CAP', '9000'))                        # C lines in one stitched function
CLONE = int(os.environ.get('IPRA_CLONE', '2000'))                    # a shared piece up to this many lines is copied into each user
KEEP_LR = bool(os.environ.get('IPRA_KEEP_LR'))                       # keep lr and the back chain on the guest stack

# ------------------------------------------------------------------------------- registers as bits
GPR, FPR, VR, CRF, CA, LR, CTR, NREAL = 0, 32, 64, 96, 104, 105, 106, 107
ENT = 128            # 128+k: the value register k had at entry (a host copy)
ECR = ENT + 107      # the whole cr at entry, as mfcr reads it
HOST = 300           # hoisted host variables of the lifter (_cs_N)
REAL = (1 << NREAL) - 1
WITHOUT = 128        # see liveness: the second copy in DIR


def bits(m):
    while m:
        b = m & -m
        yield b.bit_length() - 1
        m ^= b


def rng(base, lo, hi):
    return sum(1 << (base + i) for i in range(lo, hi + 1))


B = lambda k: 1 << k
VOL = B(0) | rng(GPR, 3, 12) | rng(FPR, 0, 13) | rng(VR, 0, 19) | B(CRF) | B(CRF + 1) | rng(CRF, 5, 7) | B(CA) | B(CTR)
SAVED = rng(GPR, 14, 31) | rng(FPR, 14, 31) | rng(VR, 20, 31) | rng(CRF, 2, 4) | B(LR)
CONST = B(2) | B(13)                                            # never change: their slots are always right
ABI_BASE = B(1) | B(13) | B(LR)
ABI_ARGS = rng(GPR, 3, 11) | rng(FPR, 1, 13) | rng(VR, 2, 13)
ABI_RET = B(3) | B(4) | B(FPR + 1) | B(FPR + 2) | B(VR + 2)
ALLSLOTS = REAL & ~CONST
# Opaque callees: (needs, may need, changes, slots it may overwrite). "May need" = the registers the
# ABI could be passing arguments in. A compiler sets arguments up after the previous call, so this
# need ends at any call before it, except for a result handed straight on (KEEP).
HLE = (ABI_BASE, rng(GPR, 3, 11) | rng(FPR, 1, 13), VOL, ALLSLOTS)
ICALL = (ABI_BASE | B(CTR), ABI_ARGS, VOL, ALLSLOTS & ~B(1))    # (func_X wrappers put r1 back)
SYSCALL = (ABI_BASE | B(11), rng(GPR, 3, 10), rng(GPR, 3, 11), rng(GPR, 3, 11))
HOOKS = {'tm_ui_blink_clock': (B(FPR + 1), 0, B(FPR + 1), B(FPR + 1)), 'tm_ui_blink_clock_f2': (B(FPR + 2), 0, B(FPR + 2), B(FPR + 2)),
         'tm_havok_hw_patch': (B(1), 0, 0, 0), 'tm_bot_car': (B(3) | B(30), 0, B(3) | B(30), B(3) | B(30)), 'tm_score_bot': (B(3), 0, B(3), B(3)),
         'tm_phys_dt': (B(FPR + 1) | B(FPR + 2) | B(FPR + 3), 0, B(FPR + 3), B(FPR + 3)), 'tm_part_put': (B(3), 0, 0, 0), 'tm_toi_nan': (B(FPR + 25) | B(FPR + 18) | B(FPR + 14) | B(LR), 0, 0, 0)}
WILD = (ALLSLOTS | CONST, 0, ALLSLOTS, ALLSLOTS)
KEEP = ABI_RET | (REAL & ~VOL)
ODD = VOL & ~ABI_ARGS & ~ABI_RET                                   # neither an argument nor a result: a function that reads one of these at entry has rules of its own

KEY_RE = re.compile(r'\(\*ctx\)\.(?:(gpr|fpr|vr|crf|ent)\[(\d+)\]|(ca|lr|ctr)\b)')
_BASE = {'gpr': GPR, 'fpr': FPR, 'vr': VR, 'crf': CRF, 'ent': 0}
_ONE = {'ca': CA, 'lr': LR, 'ctr': CTR}


def key(m):
    g = m.group(1)
    return _BASE[g] + int(m.group(2)) if g else _ONE[m.group(3)]


def loc(k):
    if k < 32: return 'xg%d' % k
    if k < 64: return 'xf%d' % (k - 32)
    if k < 96: return 'xv%d' % (k - 64)
    if k < 104: return 'xc%d' % (k - 96)
    if k < NREAL: return ('xca', 'xlr', 'xctr')[k - 104]
    return 'xe%d' % k


def ktype(k, host):
    if k >= HOST: return host[k]
    if k == ECR: return 'u64'
    if k >= ENT: k -= ENT
    return 'u64' if k < 32 else 'f64' if k < 64 else 'PpuVr' if k < 96 else 'u32' if k <= CA else 'u64'


def ctxt(k):                       # a register as statement text
    if k < 32: return '(*ctx).gpr[%d]' % k
    if k < 64: return '(*ctx).fpr[%d]' % (k - 32)
    if k < 96: return '(*ctx).vr[%d]' % (k - 64)
    if k < 104: return '(*ctx).crf[%d]' % (k - 96)
    if k < NREAL: return ('(*ctx).ca', '(*ctx).lr', '(*ctx).ctr')[k - 104]
    return '(*ctx).ent[%d]' % k


def load(k):                       # slot -> local (expression)
    if CRF <= k < CRF + 8: return '((*ctx).cr >> %d) & 15' % (28 - 4 * (k - CRF))
    if k == CA: return '((*ctx).xer >> 29) & 1'
    return ctxt(k)


def flush(m):                      # locals -> slots
    out = []
    crm = (m >> CRF) & 0xFF
    for k in bits(m & ~(0xFF << CRF)):
        out.append('(*ctx).xer = xca << 29;' if k == CA else '%s = %s;' % (ctxt(k), loc(k)))
    if crm:
        keep, terms = 0xFFFFFFFF, []
        for i in bits(crm):
            keep &= ~(0xF << (28 - 4 * i))
            terms.append('(xc%d << %d)' % (i, 28 - 4 * i))
        out.append('(*ctx).cr = %s%s;' % ('((*ctx).cr & 0x%X) | ' % keep if keep else '', ' | '.join(terms)))
    return ' '.join(out)


def reload(m):
    return ' '.join('%s = %s;' % (loc(k), load(k)) for k in bits(m))


def ptype(k):                      # how a register travels as an argument or a result
    return 'u64' if k < 32 else 'f64' if k < 64 else 'V128'


def pout(k):
    return loc(k) if k < 64 else 'v_out(%s)' % loc(k)


def pslot(k):
    return ctxt(k) if k < 64 else 'v_out(%s)' % ctxt(k)


ZERO = {'u64': '0', 'f64': '0.0', 'V128': 'v_zero()'}
RKIND = {3: 'u64', FPR + 1: 'f64', VR + 2: 'V128'}


def order_args(m):
    """the registers of a set in the order they are passed in"""
    m &= REAL & ~CONST
    g = [k for k in bits(m & rng(GPR, 0, 31))]
    g.sort(key=lambda k: (0 if k == 1 else 1 if 3 <= k <= 10 else 2, k))
    x = [k for k in bits(m & (rng(FPR, 0, 31) | rng(VR, 0, 31)))]
    x.sort(key=lambda k: (0 if FPR < k <= FPR + 13 or VR + 2 <= k <= VR + 13 else 1, k))
    return sorted(g[:5]) + sorted(x[:8])


def poison(m, own=None):
    """Marks in the slots of `m`, all stale here. `own`: the slots this function may leave changed. A stale slot that is
    not one of them still holds what the caller put there, and the caller relies on it: around a call it is marked and
    then put back (returns the text before and after the call); without `own`, only the marks."""
    if own is not None:
        q = m & ~own & REAL & ~CONST & ~B(CA)
        crm = sum(0xF << (28 - 4 * (k - CRF)) for k in bits(q & rng(CRF, 0, 7)))
        q = [k for k in bits(q & ~rng(CRF, 0, 7))]
        pre = ' '.join('let q%d = %s;' % (k, ctxt(k)) for k in q) + (' let qcr = (*ctx).cr;' if crm else '')
        post = ' '.join('%s = q%d;' % (ctxt(k), k) for k in q) + (' (*ctx).cr = (*ctx).cr & !0x%X | qcr & 0x%X;' % (crm, crm) if crm else '')
        return pre + ' ' + poison(m), post
    out = []
    for k in bits(m & REAL & ~CONST):
        if k < 32: out.append('(*ctx).gpr[%d] = 0xDEAD_%04X_BAD0_%04X;' % (k, k, k))
        elif k < 64: out.append('(*ctx).fpr[%d] = f64::from_bits(0x7FF8_DEAD_0000_%04X);' % (k - 32, k))
        elif k < 96: out.append('(*ctx).vr[%d] = PpuVr { d: [0x7FC0_DEAD_7FC0_DEAD; 2] };' % (k - 64))
        elif k == LR: out.append('(*ctx).lr = 0xBAD0_BAD0;')
        elif k == CTR: out.append('(*ctx).ctr = 0xBAD0_BAD4;')
        elif k < 104: out.append('(*ctx).cr ^= 0x%X;' % (0xF << (28 - 4 * (k - CRF))))
    return ' '.join(out)


# ------------------------------------------------------------------------------- 0: C text
_PRE = [
    ('((ctx->xer >> 31) & 1u)', '0u'), ('((ctx->xer >> 31) << 28)', '0u'),
    ('ppc_sraw(&ctx->xer,', 'ppc_sraw_ca(&ctx->ca,'), ('ppc_srad(&ctx->xer,', 'ppc_srad_ca(&ctx->ca,'),
    ('(ctx->xer >> 29) & 1', 'ctx->ca'),
]
_CA1 = re.compile(r'ctx->xer = \(ctx->xer & ~\(1u << 29\)\) \| \(\(([^()]*)\) \? \(1u << 29\) : 0u?\);')
_CA2 = re.compile(r'ctx->xer = \(ctx->xer & ~\(1u << 29\)\) \| \(\(uint32_t\)co << 29\);')
_CRF = re.compile(r'ctx->cr = \(ctx->cr & ~\(0xFu << (\d+)\)\) \| \((\w+) << \1\);')
_CRB = re.compile(r'\(ctx->cr >> (?:\(31 - (\d+)\)|(\d+))\) & 1')
_CRL = re.compile(r'ctx->cr = \(ctx->cr & ~\(1u << \(31 - (\d+)\)\)\) \| \((.*?) << \(31 - \1\)\);')
_CRM = re.compile(r'\(ctx->cr >> (\d+)\) & 0xF\b')
_CRO = re.compile(r'ctx->gpr\[(\d+)\] = ctx->cr & (0x[0-9A-Fa-f]+)u;')
_CRT = re.compile(r'ctx->cr = \(ctx->cr & (0x[0-9A-Fa-f]+)u\) \| \(\(uint32_t\)ctx->gpr\[(\d+)\] & (0x[0-9A-Fa-f]+)u\);')
_CRW = re.compile(r'ctx->cr = \(uint32_t\)ctx->gpr\[(\d+)\];')
_CRR = re.compile(r'ctx->gpr\[(\d+)\] = ctx->cr;')
_R2DROP = re.compile(r'\s*(?:ctx->gpr\[2\] = 0x00F31AC0ULL;.*|ctx->gpr\[2\] = vm_read32\(ctx->gpr\[\d+\] \+ 0x4\);|vm_write64\(ctx->gpr\[1\] \+ 0x28, ctx->gpr\[2\]\);)\s*')
_R2W = re.compile(r'ctx->gpr\[2\] (?:[-+|&^]|<<|>>)?=(?!=)')


def _nib(mask):
    f = [i for i in range(8) if (mask >> (28 - 4 * i)) & 0xF]
    if any((mask >> (28 - 4 * i)) & 0xF != 0xF for i in f):
        raise L.Unsupported('cr mask %08X' % mask)
    return f


def _mfcr(r, fields):
    return 'ctx->gpr[%s] = (uint64_t)(%s);' % (r, ' | '.join('(ctx->crf[%d] << %d)' % (i, 28 - 4 * i) for i in fields))


def _mtcr(r, fields):
    return ' '.join('ctx->crf[%d] = ((uint32_t)ctx->gpr[%s] >> %d) & 0xFu;' % (i, r, 28 - 4 * i) for i in fields)


def _crl(m):
    n = 31 - int(m.group(1)); f, k = 7 - n // 4, n % 4
    return 'ctx->crf[%d] = (ctx->crf[%d] & ~(1u << %d)) | (%s << %d);' % (f, f, k, m.group(2), k)


def _crb(m):
    n = 31 - int(m.group(1)) if m.group(1) else int(m.group(2))
    return '(ctx->crf[%d] >> %d) & 1' % (7 - n // 4, n % 4)


def _crt(m):
    a, b = int(m.group(1), 16), int(m.group(3), 16)
    if a ^ b != 0xFFFFFFFF:
        raise L.Unsupported('mtcrf masks')
    return _mtcr(m.group(2), _nib(b))


def pre_c(body):
    """cr -> crf[8], xer -> ca, r2 -> constant, on the C text of one function."""
    keep2 = any(_R2W.search(l) and not _R2DROP.fullmatch(l) for l in body.split('\n') if 'gpr[2]' in l)
    out = []
    for l in body.split('\n'):
        if 'ctx->xer' in l:
            for a, b in _PRE:
                l = l.replace(a, b)
            l = _CA1.sub(r'ctx->ca = (\1) ? 1u : 0u;', l)
            l = _CA2.sub(r'ctx->ca = (uint32_t)co;', l)
        if 'ctx->cr' in l:
            l = l.replace('ctx->cr = (ctx->cr & ~(0xFu << 28)) | (_sc ? (2u << 28) : 0u) | 0u;', 'ctx->crf[0] = _sc ? 2u : 0u;')
            l = l.replace('ctx->cr = (ctx->cr & ~0xF0u) | (_c6 << 4);', 'ctx->crf[6] = _c6;')
            l = l.replace('ctx->cr = (ctx->cr & 0x0FFFFFFFu) | (_c << 28);', 'ctx->crf[0] = _c;')
            l = l.replace('ctx->cr = (ctx->cr & ~0x0F000000u) | ((ctx->fpscr >> 4) & 0x0F000000u);', 'ctx->crf[1] = (ctx->fpscr >> 28) & 0xFu;')
            l = _CRM.sub(lambda m: 'ctx->crf[%d]' % (7 - int(m.group(1)) // 4), l)
            l = _CRF.sub(lambda m: 'ctx->crf[%d] = %s;' % (7 - int(m.group(1)) // 4, m.group(2)), l)
            l = _CRL.sub(_crl, l)
            l = _CRB.sub(_crb, l)
            l = _CRO.sub(lambda m: _mfcr(m.group(1), _nib(int(m.group(2), 16))), l)
            l = _CRT.sub(_crt, l)
            l = _CRW.sub(lambda m: _mtcr(m.group(1), range(8)), l)
            l = _CRR.sub(lambda m: _mfcr(m.group(1), range(8)), l)
        if not keep2 and 'gpr[2]' in l:
            if _R2DROP.fullmatch(l):
                continue
            l = l.replace('ctx->gpr[2]', '0x%XULL' % TOC)
        if re.search(r'ctx->(?:cr|xer)\b', l):
            raise L.Unsupported('flag form: ' + l.strip()[:120])
        out.append(l)
    return '\n'.join(out)


def setup_gen():
    """what lift2rs.Gen must know in addition"""
    L.CTX.update({'crf': ('arr', 'u32', 8), 'ca': 'u32'})
    P = L.P
    L.FUNCS['ppc_sraw_ca'] = ('ppc_sraw_ca', [P('u32'), 'i32', 'i32'], 'i64', 0)
    L.FUNCS['ppc_srad_ca'] = ('ppc_srad_ca', [P('u32'), 'i64', 'i32'], 'i64', 0)


# ------------------------------------------------------------------------------- statements
ROLES = dict(L.RAW_ROLES)
ROLES.update({'ppc_sraw_ca': {0: 'w'}, 'ppc_srad_ca': {0: 'w'}})
ROLES['memcpy'] = {0: 'rw', 1: 'r'}
L.RAW_ROLES.update(ROLES)
IMPURE_RE = re.compile(r'\bvm_base\w*|\(\*ctx\)\.(?:reserve_\w+|fpscr|vscr|vrsave|cia|thread_id)\s*=(?!=)')
# What a statement may call and still be left out when nobody needs its result. Anything else (a store, a fence, a
# function added later) keeps the statement: a store that is missing here costs nothing, one wrongly listed is a bug.
PURE_FN = frozenset('''wrapping_add wrapping_sub wrapping_mul wrapping_div wrapping_shr wrapping_shl offset as_mut_ptr memcpy memset clz32 clz64
    vm_read8 vm_read16 vm_read32 vm_read64 vm_raw_ld16 vm_raw_ld32 ppu_timebase_now sqrt fabs
    ppc_rldicl ppc_rldicr ppc_rldic ppc_rldimi ppc_rlw64 ppc_sraw_ca ppc_srad_ca ppc_mulhd ppc_mulhdu
    ppu_fmuls ppu_fmul ppu_fadds ppu_fadd ppu_fsubs ppu_fsub ppu_fdivs ppu_fdiv ppu_fmadds_core ppu_fmadd_core ppu_frsp ppu_stfs ppu_f2i64 ppu_f2i32
    vmx_vmaddfp vmx_vnmsubfp vmx_vaddfp vmx_vsubfp vmx_vperm vmx_vsldoi vmx_vspltw vmx_vspltisw vmx_vxor vmx_vor vmx_vand vmx_vandc vmx_vnor
    vmx_vsel vmx_lvlx vmx_lvrx vmx_vmrghw vmx_vmrglw vmx_vcmpgtfp vmx_vcmpeqfp vmx_vcmpgefp vmx_vcmpequw vmx_vcmpgtuw vmx_vcmpgtsw vmx_vcmpgtuh
    vmx_vrsqrtefp vmx_vrefp vmx_vmaxfp vmx_vminfp vmx_vsumsws vmx_vslw vmx_vsrw vmx_vsraw vmx_vslh vmx_vsrh vmx_vrlw vmx_vcfsx vmx_vcfux
    vmx_vctsxs vmx_vctuxs vmx_vrfin vmx_vrfim vmx_vadduws vmx_vsubuws vmx_vadduhs vmx_vpkuwum vmx_vexptefp'''.split() + L.RATE_PURE)
FN_RE = re.compile(r'\b([A-Za-z_]\w*)(?:::<[^>]*>)?\(')
FULLCPY_RE = re.compile(r'memcpy\(\(\(&raw mut \(\*ctx\)\.(?:(fpr|gpr)|(vr))\[\d+\]\) as \*mut u8\), .*?, \(\((8|16)i32\) as usize\)\)')
# the result does not depend on the register (cleared, or set to all ones)
SELF_RE = re.compile(r'vmx_(?:vxor|vandc|vsub[us][bhw]m|vsub[us][bhw]s|vcmpequ[bhw])\(\(&raw mut \(\*ctx\)\.vr\[\d+\]\), \(&raw mut \(\*ctx\)\.vr\[(\d+)\]\), \(&raw mut \(\*ctx\)\.vr\[\1\]\)\);')
BARE_CTX_RE = re.compile(r'(?<![*\w])ctx\b')
FP_CTX_RE = re.compile(r'\bppu_(?:mtfsb|mtfsf|mcrfs)\(ctx\b')
CALLRE = re.compile(r'(\w+)\((?:\w+, )?ctx\);')
RFCALL = re.compile(r'call\((rf_\w+), ctx\);')
TAILRE = re.compile(r'return (rf_\w+) as usize;')
GOTORE = re.compile(r"\{ pc = @(\w+)@; continue 'd; \}")
_info = {}


def stmt_end(s, at):
    """the end of the statement around position at (its ; outside any braces opened after at)"""
    d = 0
    for i in range(at, len(s)):
        c = s[i]
        if c == '{': d += 1
        elif c == '}': d -= 1
        elif c == ';' and d == 0: return i
        if d < 0: return i
    return len(s)


def pinfo(s):
    """(uses, kills, writes, pure) of a plain statement"""
    r = _info.get(s)
    if r is not None:
        return r
    uses = writes = kills = 0
    base = 1 if s.startswith('{') else 0
    full = {m.start(): 1 for m in FULLCPY_RE.finditer(s) if (m.group(3) == '16') == bool(m.group(2))}
    same = SELF_RE.match(s)
    done = {}                                  # register -> where the statement that sets it for good ends
    for m in KEY_RE.finditer(s):
        b = 1 << key(m)
        at = m.start()
        if s[max(0, at - 9):at] == '&raw mut ':
            role = L.raw_role(s, at - 9)
            if role == 'rw' and s.rfind('memcpy(', 0, at) in full and s[s.rfind('memcpy(', 0, at):at] == 'memcpy(((&raw mut ':
                role = 'w'
        elif L.ASSIGN_RE.match(s, m.end()):
            role = 'w' if L.PLAIN_ASSIGN_RE.match(s, m.end()) else 'rw'
        else:
            role = 'r'
        if 'r' in role and at < done.get(b, len(s)) and not (same and role == 'r'):
            uses |= b
        if 'w' in role:
            writes |= b
            if role == 'w' and s.count('{', 0, at) - s.count('}', 0, at) == base:
                kills |= b
                if b not in done: done[b] = stmt_end(s, at)
    r = (uses, kills, writes, not IMPURE_RE.search(s) and all(n in PURE_FN for n in FN_RE.findall(s)))
    if len(_info) > 400000:
        _info.clear()
    _info[s] = r
    return r


# value tracking: what a statement does with entry values, stack addresses and constants
_G = r'\(\*ctx\)\.gpr\[(\d+)\]'
_ADDR = r'(?:\(\*ctx\)\.gpr\[(\d+)\]\.wrapping_add\((\d+)u64\)|\(\*ctx\)\.gpr\[(\d+)\])'
_V = [
    ('mov', re.compile(r'^\(\*ctx\)\.(gpr|fpr|vr|ent|lr)(?:\[(\d+)\])? = \(\*ctx\)\.(gpr|fpr|vr|ent|lr)(?:\[(\d+)\])?;$')),
    ('mr', re.compile(r'^' + _G + r' = \(' + _G + r' \| ' + _G + r'\);$')),
    ('add', re.compile(r'^' + _G + r' = ' + _G + r'\.wrapping_add\((\d+)u64\);$')),
    ('li', re.compile(r'^' + _G + r' = (\d+)u64;$')),
    ('ori', re.compile(r'^' + _G + r' = \(' + _G + r' \| (\d+)u64\);$')),
    ('st', re.compile(r'^vm_write64\(&_mm, ' + _ADDR + r', ' + _G + r'\);$')),
    ('st4', re.compile(r'^vm_write32\(&_mm, ' + _ADDR + r', \(' + _G + r' as u32\)\);$')),
    ('ld', re.compile(r'^' + _G + r' = vm_read64\(&_mm, ' + _ADDR + r'\);$')),
    ('ldh', re.compile(r'^\(\*ctx\)\.ent\[(\d+)\] = vm_read64\(&_mm, ' + _ADDR + r'\);$')),
    ('ld4', re.compile(r'^' + _G + r' = \(vm_read32\(&_mm, ' + _ADDR + r'\) as u64\);$')),
    ('stf', re.compile(r'^\{ let mut tmp: u64 = 0; memcpy\(\(\(&raw mut tmp\) as \*mut u8\), \(\(&raw mut \(\*ctx\)\.fpr\[(\d+)\]\) as \*mut u8\), \(\(8i32\) as usize\)\); vm_write64\(&_mm, ' + _ADDR + r', tmp\); \}$')),
    ('ldf', re.compile(r'^\{ let mut tmp: u64 = vm_read64\(&_mm, ' + _ADDR + r'\); memcpy\(\(\(&raw mut \(\*ctx\)\.fpr\[(\d+)\]\) as \*mut u8\), \(\(&raw mut tmp\) as \*mut u8\), \(\(8i32\) as usize\)\); \}$')),
    ('stv', re.compile(r'^\{ let mut ea: u64 = \((?:' + _G + r'|' + _G + r'\.wrapping_add\(' + _G + r'\)) & 18446744073709551600u64\); vm_raw_st16\(&_mm, ea, \(\(&raw mut \(\*ctx\)\.vr\[(\d+)\]\) as \*mut u8\)\); \}$')),
    ('ldv', re.compile(r'^\{ let mut ea: u64 = \((?:' + _G + r'|' + _G + r'\.wrapping_add\(' + _G + r'\)) & 18446744073709551600u64\); vm_raw_ld16\(&_mm, \(\(&raw mut \(\*ctx\)\.vr\[(\d+)\]\) as \*mut u8\), ea\); \}$')),
    ('mfcr', re.compile(r'^' + _G + r' = \(\(+\(\*ctx\)\.crf\[0\].*\(\*ctx\)\.crf\[7\].* as u64\);$')),
    ('mtcr', re.compile(r'^\(\*ctx\)\.crf\[(\d)\] = \(\(' + _G + r' as u32\)\.wrapping_shr\(\((\d+)i32\) as u32\) & 15u32\);$')),
]
_ACC = re.compile(r'vm_(read|write)(\d+)\(&_mm, (?:' + _ADDR + r'|(_?ea)(?:\.wrapping_add\((\d+)u64\))?)(?=[,)])')
_EA = re.compile(r'let mut (?:_?ea): u64 = \(?(?:' + _G + r'\.wrapping_add\((?:(\d+)u64|' + _G + r')\)|' + _G + r')(?=;|\)| &)')
_RAW16 = re.compile(r'(vm_raw_(?:ld|st)16|vmx_lv[lr]x)\(&_mm, ')
_QUICK = re.compile(r'gpr\[|lr\b|ent\[')


def sx(n):
    return n - (1 << 64) if n >> 63 else n


def ad(m, i):
    """(base register, displacement) of the three _ADDR groups starting at i"""
    return (int(m.group(i)), sx(int(m.group(i + 1)))) if m.group(i) else (int(m.group(i + 2)), 0)


def rk(kind, n):
    return LR if kind == 'lr' else _BASE[kind] + int(n)


def vinfo(s):
    """transfer of a plain statement in the value analysis, or None (its writes become unknown)"""
    c = s[0]
    if c == '{':
        if 'fpr[' in s and '(8i32) as usize' in s:
            m = _V[10][1].match(s)
            if m: return ('st', 8, FPR + int(m.group(1))) + ad(m, 2)
            m = _V[11][1].match(s)
            if m: return ('ld', 8, FPR + int(m.group(4))) + ad(m, 1)
        elif 'vm_raw_' in s:
            for nm, rx in (_V[12], _V[13]):
                m = rx.match(s)
                if m:
                    b, x = (int(m.group(1)), None) if m.group(1) else (int(m.group(2)), int(m.group(3)))
                    return ('stv' if nm == 'stv' else 'ldv', VR + int(m.group(4)), b, x)
    elif c == 'v':
        m = _V[5][1].match(s)
        if m: return ('st', 8, int(m.group(4))) + ad(m, 1)
        m = _V[6][1].match(s)
        if m: return ('st', 4, int(m.group(4))) + ad(m, 1)
    else:
        for nm, rx in _V[:5]:
            m = rx.match(s)
            if m:
                if nm == 'mov': return ('mov', rk(m.group(1), m.group(2)), rk(m.group(3), m.group(4)))
                if nm == 'mr': return ('mov', int(m.group(1)), int(m.group(2))) if m.group(2) == m.group(3) else None
                if nm == 'add': return ('add', int(m.group(1)), int(m.group(2)), sx(int(m.group(3))))
                if nm == 'li': return ('li', int(m.group(1)), sx(int(m.group(2))))
                return ('ori', int(m.group(1)), int(m.group(2)), sx(int(m.group(3))))
        m = _V[7][1].match(s)
        if m: return ('ld', 8, int(m.group(1))) + ad(m, 2)
        m = _V[8][1].match(s)
        if m: return ('ld', 8, int(m.group(1))) + ad(m, 2)
        m = _V[9][1].match(s)
        if m: return ('ld', 4, int(m.group(1))) + ad(m, 2)
        if '.crf[' in s:
            m = _V[14][1].match(s)
            if m and s.count('.crf[') == 8: return ('mfcr', int(m.group(1)))
            m = _V[15][1].match(s)
            if m and int(m.group(3)) == 28 - 4 * int(m.group(1)): return ('mtcr', CRF + int(m.group(1)), int(m.group(2)))
    # any other memory access: remember the ones whose address could be a stack slot
    if 'vm_r' in s or 'vm_w' in s or 'vmx_lv' in s:
        acc = []
        e = _EA.search(s)
        eb = None
        if e:
            if e.group(1): eb = (int(e.group(1)), sx(int(e.group(2))) if e.group(2) else None, int(e.group(3)) if e.group(3) else None)
            else: eb = (int(e.group(4)), 0, None)
        for m in _ACC.finditer(s):
            w, n = m.group(1) == 'write', int(m.group(2)) // 8
            if m.group(6):
                if eb: acc.append((w, n, eb[0], None if eb[1] is None else eb[1] + sx(int(m.group(7) or 0)), eb[2]))
            else:
                b, d = ad(m, 3)
                acc.append((w, n, b, d, None))
        if eb and _RAW16.search(s):
            acc.append(('vm_raw_st16' in s, 31, eb[0], None if eb[1] is None else eb[1] - 15, eb[2]))
        if acc:
            return ('mem', tuple(acc))
    return None


# ------------------------------------------------------------------------------- blocks
# op = [kind, uses, kills, writes, pure, target(s), text, vinfo]
P, C, O, R, T, G, X = range(7)       # plain, call, opaque call, return, tail jump, branch, dead end


def split_top(s):
    """a Rust statement list at depth 0 -> its statements (control statements only)"""
    out, d, at = [], 0, 0
    for i, c in enumerate(s):
        if c in '{([':
            d += 1
        elif c in '})]':
            d -= 1
            if d == 0 and c == '}':
                rest = s[i + 1:].lstrip()
                if not rest.startswith(('else', ';', ')', '.', '!', '=', '&', '|', '>', '<')):
                    out.append(s[at:i + 1].strip()); at = i + 1
        elif c == ';' and d == 0:
            out.append(s[at:i + 1].strip()); at = i + 1
    if s[at:].strip():
        raise L.Unsupported('split: ' + s[:100])
    return [x for x in out if x and x != ';']


def closing(s, i):
    d = 0
    for j in range(i, len(s)):
        if s[j] == '{': d += 1
        elif s[j] == '}':
            d -= 1
            if d == 0: return j
    raise L.Unsupported('braces: ' + s[:100])


class Lower:
    """statement texts -> blocks of ops; calls and returns end up as statements of their own"""
    def __init__(self, inside, defined):
        self.blocks = []          # [label, ops]
        self.extra = []
        self.n = 0
        self.inside = inside      # {rf name: label} pieces stitched into this function
        self.defined = defined

    def goto(self, lab):
        return [G, 0, 0, 0, False, ([lab], True), None, None]

    def label(self):
        self.n += 1
        return 'x_%d' % self.n

    def tail(self, rfn):
        return self.goto(self.inside[rfn]) if rfn in self.inside else [T, 0, 0, 0, False, rfn, None, None]

    def side(self, body):
        """statements of a branch arm -> label to jump to (a new block unless it is a goto)"""
        b = split_top(body)
        while len(b) == 1 and b[0].startswith('{') and closing(b[0], 0) == len(b[0]) - 1 and not GOTORE.fullmatch(b[0]):
            b = split_top(b[0][1:-1])
        if len(b) == 1:
            m = GOTORE.fullmatch(b[0])
            if m: return m.group(1)
            m = TAILRE.fullmatch(b[0])
            if m and m.group(1) in self.inside: return self.inside[m.group(1)]
        lab = self.label()
        ops = []
        self.extra.append([lab, ops])
        for x in b:
            self.stmt(x, ops)
        if not ops or not (ops[-1][0] in (R, T, X) or ops[-1][0] == G and ops[-1][5][1]):
            raise L.Unsupported('branch arm falls through: ' + body[:100])
        return lab

    def stmt(self, s, ops):
        ctl = 'return' in s or "continue 'd" in s
        bare = BARE_CTX_RE.search(FP_CTX_RE.sub('', s)) if 'ctx' in s else None
        if not ctl and not bare:
            u, k, w, pure = pinfo(s)
            ops.append([P, u, k, w, pure and 'pure' not in OPT, None, s, vinfo(s) if (_QUICK.search(s) or 'vm_' in s) else None])
            return
        s = s.strip()
        if s == 'return 0;':
            ops.append([R, 0, 0, 0, False, None, None, None]); return
        m = TAILRE.fullmatch(s)
        if m:
            ops.append(self.tail(m.group(1))); return
        m = GOTORE.fullmatch(s)
        if m:
            ops.append(self.goto(m.group(1))); return
        m = RFCALL.fullmatch(s)
        if m:
            ops.append([C, 0, 0, 0, False, m.group(1), None, None]); return
        m = CALLRE.fullmatch(s)
        if m:
            ops.append([O, 0, 0, 0, False, m.group(1), s, None]); return
        if s.startswith('if true {'):
            e = closing(s, 8)
            if e != len(s) - 1: raise L.Unsupported('if true .. else: ' + s[:100])
            for x in split_top(s[9:e]): self.stmt(x, ops)
            return
        if s.startswith('{') and closing(s, 0) == len(s) - 1 and 'let mut' not in s:
            for x in split_top(s[1:-1]): self.stmt(x, ops)
            return
        if s.startswith('if '):
            # the condition can hold braces ({ ctr -= 1; ctr }): the body is the last brace pair at depth 0
            d, start = 0, None
            for i, c in enumerate(s):
                if c in '([': d += 1
                elif c in ')]': d -= 1
                elif c == '{':
                    if d == 0:
                        j = closing(s, i)
                        if j == len(s) - 1: start = i; break
            if start is None: raise L.Unsupported('if form: ' + s[:120])
            cond, body = s[3:start].strip(), s[start + 1:-1]
            j = i
            lab = self.side(body)
            u, k, w, _ = pinfo(cond + ';')
            ops.append([G, u, 0, w, False, ([lab], False), 'if ' + cond + " { pc = @%s@; continue 'd; }" % lab, None])
            return
        if s.startswith('match '):
            i = s.index(' {')
            sel = s[6:i]
            body = s[i + 2:-1]
            arms, labs, at = [], [], 0
            for m in re.finditer(r'\s*(\w+) => \{', body):
                if m.start() < at: continue
                e = closing(body, m.end() - 1)
                inner = body[m.end():e]
                if m.group(1) == '_':
                    if inner.strip() != 'ps3_indirect_call(ctx); return 0;':
                        raise L.Unsupported('switch default: ' + inner[:80])
                    lab = self.side(inner)      # a jump that leaves through a pointer (bctr with the frame closed); run_ons() makes the others dead ends
                else:
                    lab = self.side(inner)
                arms.append("%s => { pc = @%s@; continue 'd; }" % (m.group(1), lab))
                labs.append(lab)
                at = e + 1
            if body[at:].strip(): raise L.Unsupported('switch form: ' + body[at:][:80])
            u, k, w, _ = pinfo(sel + ';')
            ops.append([G, u, 0, w, False, (labs, True), 'match %s { %s }' % (sel, ' '.join(arms)), None])
            return
        raise L.Unsupported('control form: ' + s[:140])


class Group:
    """one emitted function: a lifted function and the pieces stitched into it"""
    def __init__(self, name, parts, defined, real):
        self.name = name
        self.real = real               # entered by a call or through a pointer (not a piece left apart)
        self.rf = L.rf(name)
        self.host = {}                 # hoisted host variables: key -> type
        self.odd = None
        low = Lower({L.rf(p): 'P_' + p for p, _ in parts[1:]}, defined)
        for pi, (pname, body) in enumerate(parts):
            self.part(low, pi, pname, body, defined)
        blocks = low.blocks + low.extra
        idx = {b[0]: i for i, b in enumerate(blocks)}
        self.ops = []
        for lab, ops in blocks:
            for o in ops:
                if o[0] == G:
                    for t in o[5][0]:
                        if t not in idx: raise L.Unsupported('goto to unknown label ' + t)
                    o[5] = ([idx[t] for t in o[5][0]], o[5][1])
                    if o[6]: o[6] = re.sub(r'@(\w+)@', lambda m: '@%d@' % idx[m.group(1)], o[6])
            # nothing after an op that leaves
            cut = next((i for i, o in enumerate(ops) if o[0] in (R, T, X) or o[0] == G and o[5][1]), None)
            self.ops.append(ops if cut is None else ops[:cut + 1])
        self.falls = [not (o and (o[-1][0] in (R, T, X) or o[-1][0] == G and o[-1][5][1])) for o in self.ops]
        self.calls = {o[5] for b in self.ops for o in b if o[0] == C}
        self.tails = {o[5] for b in self.ops for o in b if o[0] == T}
        self.opq = {o[5] for b in self.ops for o in b if o[0] == O}
        self.vs = None                 # value states at block entries
        self.live = [0] * len(self.ops)
        self.soft = [0] * len(self.ops)
        self.dirn = [0] * len(self.ops)
        self.ownn = [0] * len(self.ops)
        self.din = None

    def part(self, low, pi, pname, body, defined):
        g = L.Gen(L.tokenize(pre_c(body)), defined, True)
        pre = 'P%d_' % pi if pi else ''
        cur = []
        first = True
        low.blocks.append(['P_' + pname if pi else 'entry', cur])
        ren = {}

        def fix(s):
            if ren:
                s = re.sub(r'(?<![\w.])(%s)\b' % '|'.join(ren), lambda m: '(*ctx).ent[%d]' % ren[m.group(1)], s)
            return re.sub(r'@(\w+)@', lambda m: '@' + pre + m.group(1) + '@', s) if '@' in s else s
        while g.i < len(g.t):
            if g.peek()[0] == 'i' and g.at(':', 1) and g.peek()[1] != 'default':
                cur = []
                low.blocks.append([pre + g.peek()[1], cur])
                g.i += 2
                continue
            if g.is_type():
                s = g.decl()
                for m in re.finditer(r'let mut (\w+): ([^=]+?) = (.*?);(?= let mut |$)', s):
                    k = HOST + len(self.host)
                    if m.group(2).strip() not in ('u64', 'u32', 'i64', 'i32', 'f64', 'f32'):
                        raise L.Unsupported('hoisted ' + s[:80])
                    init = fix(m.group(3))
                    ren[m.group(1)] = k
                    self.host[k] = m.group(2).strip()
                    low.stmt('(*ctx).ent[%d] = %s;' % (k, init), cur)
                continue
            s = g.stmt()
            if s:
                low.stmt(fix(s), cur)
        cur.append([R, 0, 0, 0, False, None, None, None])

    # --------------------------------------------------------------------------- 1: values
    @staticmethod
    def get(st, k):
        if k < NREAL and st[0] >> k & 1:
            return ('S', 0) if k == 1 else k
        return st[1].get(k)

    @staticmethod
    def put(st, k, v):
        if k < NREAL:
            if v is not None and (v == k or k == 1 and v == ('S', 0)):
                st[0] |= 1 << k
                st[1].pop(k, None)
                return
            st[0] &= ~(1 << k)
        if v is None: st[1].pop(k, None)
        else: st[1][k] = v

    def addr(self, st, b, d, x=None):
        v = self.get(st, b)
        if type(v) is tuple and v[0] == 'S':
            if x is not None:
                w = self.get(st, x)
                return v[1] + w[1] if type(w) is tuple and w[0] == 'K' else None
            return v[1] + d if d is not None else None
        if x is not None and type(v) is tuple and v[0] == 'K':
            w = self.get(st, x)
            return v[1] + w[1] if type(w) is tuple and w[0] == 'S' else None
        return None

    @staticmethod
    def smash(sl, a, n):
        for c in [c for c, (sz, _) in sl.items() if c < a + n and a < c + sz]:
            del sl[c]

    def step(self, st, op, look=None):
        """one plain statement; look(kind, addr, size, value) is told about stack accesses"""
        v = op[7]
        if v is None:
            for k in bits(op[3]): self.put(st, k, None)
            return
        t = v[0]
        if t == 'mov': self.put(st, v[1], self.get(st, v[2]))
        elif t == 'li': self.put(st, v[1], ('K', v[2]))
        elif t == 'add':
            x = self.get(st, v[2])
            self.put(st, v[1], (x[0], x[1] + v[3]) if type(x) is tuple and x[0] in 'SK' else None)
        elif t == 'ori':
            x = self.get(st, v[2])
            self.put(st, v[1], ('K', x[1] | v[3]) if type(x) is tuple and x[0] == 'K' and x[1] >= 0 else None)
        elif t in ('st', 'ld'):
            a = self.addr(st, v[3], v[4])
            if t == 'st':
                if a is not None:
                    x = self.get(st, v[2])
                    if v[1] == 4 and not (type(x) is tuple and x[0] == 'C'): x = None
                    self.smash(st[2], a, v[1])
                    if x is not None and not (type(x) is tuple and x[0] == 'K'): st[2][a] = (v[1], x)
                    if look: look('st', a, v[1], x)
            else:
                x = None
                if a is not None:
                    e = st[2].get(a)
                    if e and e[0] == v[1] or e and v[1] == 4 and type(e[1]) is tuple and e[1][0] == 'C' and e[0] == 4: x = e[1]
                    if look: look('ld', a, v[1], x)
                self.put(st, v[2], x)
        elif t in ('stv', 'ldv'):
            a = self.addr(st, v[2], 0, v[3])
            if a is not None: a &= ~15
            if t == 'stv':
                if a is not None:
                    x = self.get(st, v[1])
                    self.smash(st[2], a, 16)
                    if x is not None: st[2][a] = (16, x)
                    if look: look('st', a, 16, x)
            else:
                x = None
                if a is not None:
                    e = st[2].get(a)
                    if e and e[0] == 16: x = e[1]
                    if look: look('ld', a, 16, x)
                self.put(st, v[1], x)
        elif t == 'mfcr': self.put(st, v[1], ('C', (st[0] >> CRF) & 0xFF))
        elif t == 'mtcr':
            x = self.get(st, v[2])
            self.put(st, v[1], v[1] if type(x) is tuple and x[0] == 'C' and x[1] >> (v[1] - CRF) & 1 else None)
        else:                                       # 'mem': other accesses, some of them to the frame
            for w, n, b, d, x in v[1]:
                a = self.addr(st, b, d, x)
                if a is not None:
                    if w: self.smash(st[2], a, n)
                    if look: look('st' if w else 'ld', a, n, None)
            for k in bits(op[3]): self.put(st, k, None)

    @staticmethod
    def join(a, b):
        """a <- a joined with b; True if a changed"""
        ch = False
        n = a[0] & b[0]
        if n != a[0]:
            a[0] = n; ch = True
        for i in (1, 2):
            x, y = a[i], b[i]
            for k in [k for k, v in x.items() if y.get(k) != v]:
                del x[k]; ch = True
        return ch

    def values(self, DEF, opq):
        """-> DEF of this function (mask). DEF: masks of the callees so far, opq(name) -> changes"""
        n = len(self.ops)
        first = [REAL, {}, {}]
        vs = [None] * n
        vs[0] = first
        work = [0]
        inw = {0}
        out = 0
        while work:
            b = min(work); work.remove(b); inw.discard(b)
            st = [vs[b][0], dict(vs[b][1]), dict(vs[b][2])]

            def to(t):
                if vs[t] is None:
                    vs[t] = [st[0], dict(st[1]), dict(st[2])]
                elif not self.join(vs[t], st):
                    return
                if t not in inw: inw.add(t); work.append(t)
            for op in self.ops[b]:
                k = op[0]
                if k == P: self.step(st, op)
                elif k == C or k == O:
                    d = DEF.get(op[5], 0) if k == C else opq(op[5])[2]
                    st[0] &= ~d
                    if st[1]:
                        for q in [q for q in st[1] if q < NREAL and d >> q & 1]: del st[1][q]
                elif k == R: out |= REAL & ~st[0]
                elif k == T: out |= REAL & ~st[0] | DEF.get(op[5], 0)
                elif k == G:
                    for q in bits(op[3]): self.put(st, q, None)
                    for t in op[5][0]: to(t)
            if self.falls[b]: to(b + 1)
        self.vs = vs
        self.tailmask = {}
        return out & ~CONST

    def run_ons(self, starts, opq):
        """A call that never returns (abort) or a trap at the end of a function: the lifter lets the code
        run on into the next function, or return, with the stack frame still open. Real code never
        leaves like that, so it becomes a dead end. -> how many"""
        self.values({}, opq)
        n = 0
        for b, ops in enumerate(self.ops):
            if self.vs[b] is None or not ops: continue
            if not (ops[-1][0] == T and ops[-1][5] in starts or ops[-1][0] == R and self.real): continue
            if ops[-1][0] == R and len(ops) > 1 and ops[-2][0] == O and ops[-2][5].startswith('func_'): continue    # a jump into a hand-written override that sits in the middle of a function
            st = [self.vs[b][0], dict(self.vs[b][1]), dict(self.vs[b][2])]
            for op in ops[:-1]:
                if op[0] == P: self.step(st, op)
                elif op[0] == G:
                    for q in bits(op[3]): self.put(st, q, None)
                elif op[0] in (C, O):
                    st[0] &= ~(opq(op[5])[2] if op[0] == O else 0)
            v = self.get(st, 1)
            if type(v) is tuple and v[0] == 'S' and v[1] < 0:
                if ops[-1][0] == R and not (len(ops) == 1 or ops[-2][0] in (C, O)): self.odd = ops[-2][6]
                ops[-1] = [X, 0, 0, 0, False, None, None, None]; n += 1
        if n:
            self.tails = {o[5] for b in self.ops for o in b if o[0] == T}
        self.vs = None
        return n

    def finish_values(self, DEF, opq):
        """final states known: note the jumps' masks, drop the saves nobody needs"""
        mydef = DEF.get(self.rf, 0)
        loads, stores, unknown = [], [], []
        openf = lost = False
        self.ndrop = self.nload = 0
        for b, ops in enumerate(self.ops):
            if self.vs[b] is None: continue
            st = [self.vs[b][0], dict(self.vs[b][1]), dict(self.vs[b][2])]
            for op in ops:
                k = op[0]
                if self.get(st, 1) is None: lost = True
                if k == P:
                    acc = []
                    self.step(st, op, lambda *a: acc.append(a))
                    for kind, a, n, x in acc:
                        rec = op[7][0] != 'mem'
                        known = rec and x is not None and (type(x) is int or x[0] in 'SC')
                        if kind == 'st' and known: stores.append((op, a, n, x))
                        elif kind == 'ld':
                            if known: loads.append((op, a, n, x))
                            else: unknown.append((a, n))
                elif k == C or k == O:
                    d = DEF.get(op[5], 0) if k == C else opq(op[5])[2]
                    st[0] &= ~d
                    for q in [q for q in st[1] if q < NREAL and d >> q & 1]: del st[1][q]
                elif k in (R, T):
                    if self.get(st, 1) != ('S', 0): openf = True
                    if k == T: self.tailmask[op[5]] = self.tailmask.get(op[5], 0) | (REAL & ~st[0] & ~CONST)
                elif k == G:
                    for q in bits(op[3]): self.put(st, q, None)
        self.closed = not openf and not lost
        self.vs = None
        if not self.closed or 'drop' in OPT:
            return
        need = set()

        def set_text(op, s):
            u, k, w, pure = pinfo(s)
            op[1:5] = [u, k, w, pure and 'pure' not in OPT]
            op[6], op[7] = s, None

        def conv(d, src, e):
            """e, of register class src, as a value for register d (the bits; the stack does not convert)"""
            a, b = ktype(d, self.host), ktype(src, self.host)
            if a == b: return e
            if (a, b) == ('f64', 'u64'): return 'f64::from_bits(%s)' % e
            if (a, b) == ('u64', 'f64'): return '%s.to_bits()' % e
            return None

        for op, a, n, x in loads:
            d = op[7][2] if op[7][0] == 'ld' else op[7][1]
            if conv(d, x if type(x) is int else 1, '') is None: unknown.append((a, n)); continue
            if type(x) is int:
                if x == LR and KEEP_LR: unknown.append((a, n)); continue
                need.add(x); s = '%s = %s;' % (ctxt(d), conv(d, x, '(*ctx).ent[%d]' % (ENT + x)))
            elif x[0] == 'S':
                if KEEP_LR: unknown.append((a, n)); continue
                need.add(1); s = '%s = %s;' % (ctxt(d), conv(d, 1, '(*ctx).ent[%d].wrapping_add(%du64)' % (ENT + 1, x[1] & 0xFFFFFFFFFFFFFFFF)))
            elif x[1] == 0xFF:
                need.add(107); s = '%s = %s;' % (ctxt(d), conv(d, 1, '(*ctx).ent[%d]' % ECR))
            else:
                unknown.append((a, n)); continue
            set_text(op, s)
            self.nload += 1
        for op, a, n, x in stores if self.real else ():
            if any(a < c + m and c < a + n for c, m in unknown): continue
            if type(x) is int: ok = not mydef >> x & 1 and SAVED >> x & 1 and not (x == LR and KEEP_LR)
            elif x[0] == 'S': ok = x[1] == 0 and not mydef >> 1 & 1 and not KEEP_LR
            else: ok = x[1] == 0xFF and not (mydef >> CRF) & 0x38
            if ok:
                op[0:8] = [P, 0, 0, 0, True, None, '', None]
                self.ndrop += 1
        front = []
        for x in sorted(need):
            if x == 107:
                s = '(*ctx).ent[%d] = (%s) as u64;' % (ECR, ' | '.join('((*ctx).crf[%d] << %d)' % (i, 28 - 4 * i) for i in range(8)))
            else:
                s = '(*ctx).ent[%d] = %s;' % (ENT + x, ctxt(x))
            u, k, w, pure = pinfo(s)
            front.append([P, u, k, w, pure, None, s, None])
        self.ops[0][0:0] = front

    # --------------------------------------------------------------------------- 2: IN, LO
    def liveness(self, DEF, IN, SOFT, ret, opq, lo=None, mylo=0, DIR={}):
        """-> (IN, may need, read here). ret: registers a return must deliver. lo: dict to add the callees' live-after to.
        A volatile register other than the results holds nothing after a call, by the calling convention: when only a later
        call asks for one (a function with a variable number of arguments stores all it could have got), the called function
        need not hand it back. 'Read here' are the needs of this function's own statements, which do count; DIR holds them
        twice: with and (<< WITHOUT) without what only passes through on its way to the caller."""
        live, soft, dirn, own = self.live, self.soft, self.dirn, self.ownn
        left = 'left' not in OPT
        n = len(self.ops)
        while True:
            ch = False
            for b in range(n - 1, -1, -1):
                l, s, u, w = (live[b + 1], soft[b + 1], dirn[b + 1], own[b + 1]) if self.falls[b] else (0, 0, 0, 0)
                for op in reversed(self.ops[b]):
                    k = op[0]
                    if k == P:
                        if op[4] and not op[3] & (l | s): continue
                        l = l & ~op[2] | op[1]
                        s &= ~op[2]
                        u = u & ~op[2] | op[1]
                        w = w & ~op[2] | op[1]
                    elif k == G:
                        if op[5][1]: l = s = u = w = 0
                        for t in op[5][0]: l |= live[t]; s |= soft[t]; u |= dirn[t]; w |= own[t]
                        l |= op[1]
                        u |= op[1]
                        w |= op[1]
                    elif k == R: l, s, u, w = ret, 0, ret, 0
                    elif k == X: l = s = u = w = 0
                    elif k == T:
                        if lo is not None: lo[op[5]] = lo.get(op[5], 0) | mylo
                        l, s, u = IN.get(op[5], 0), SOFT.get(op[5], 0), DIR.get(op[5], 0)
                        u, w = u & REAL, u >> WITHOUT
                    else:
                        if k == C: i, j, d, v = IN.get(op[5], 0), SOFT.get(op[5], 0), DEF.get(op[5], 0), DIR.get(op[5], 0) >> WITHOUT & ODD
                        else: i, j, d, _ = opq(op[5]); v = 0
                        s &= KEEP
                        if lo is not None: lo[op[5]] = lo.get(op[5], 0) | ((l | s) & KEEP | u if left else l | s) & d
                        l = l & ~d | i
                        s = s & ~d | j
                        u = u & ~d | v
                        w = w & ~d | v
                if l != live[b] or s != soft[b] or u != dirn[b] or w != own[b]:
                    live[b] = l; soft[b] = s; dirn[b] = u; own[b] = w; ch = True
            if not ch:
                return live[0] & REAL, soft[0] & REAL & ~live[0], dirn[0] & REAL | (own[0] & REAL) << WITHOUT

    def backs(self, DEF, IN, SOFT, ret, opq, out):
        """counts, for every function called here, which of its results are read afterwards (after liveness has settled)"""
        for b in range(len(self.ops)):
            l = self.live[b + 1] if self.falls[b] else 0
            for op in reversed(self.ops[b]):
                k = op[0]
                if k == P:
                    if op[4] and not op[3] & l: continue
                    l = l & ~op[2] | op[1]
                elif k == G:
                    if op[5][1]: l = 0
                    for t in op[5][0]: l |= self.live[t]
                    l |= op[1]
                elif k == R: l = ret
                elif k == X: l = 0
                elif k == T: l = IN.get(op[5], 0)
                elif k == C:
                    x, d = op[5], DEF.get(op[5], 0)
                    if l & d & ABI_RET:
                        c = out.setdefault(x, collections.Counter())
                        for q in bits(l & d & ABI_RET): c[q] += 1
                    l = l & ~d | IN.get(x, 0)
                else:
                    i, _, d, _ = opq(op[5])
                    l = l & ~d | i

    def leftovers(self, DEF, opq, out):
        """volatile registers other than the results that a statement of this function reads after a call that changed them
        (the ABI says nobody does): out[callee][register] += 1. The needs of other calls do not count."""
        n = len(self.ops); live = [0] * n
        def back(b, note):
            l = live[b + 1] if self.falls[b] else 0
            for op in reversed(self.ops[b]):
                k = op[0]
                if k == P:
                    if op[4] and not op[3] & l: continue
                    l = l & ~op[2] | op[1]
                elif k == G:
                    if op[5][1]: l = 0
                    for t in op[5][0]: l |= live[t]
                    l |= op[1]
                elif k in (R, X, T): l = 0
                else:
                    d = DEF.get(op[5], 0) if k == C else opq(op[5])[2]
                    if note and l & d & VOL & ~ABI_RET:
                        c = out.setdefault(op[5], collections.Counter())
                        for q in bits(l & d & VOL & ~ABI_RET): c[q] += 1
                    l &= ~d
            return l
        ch = True
        while ch:
            ch = False
            for b in range(n - 1, -1, -1):
                l = back(b, False)
                if l != live[b]: live[b] = l; ch = True
        for b in range(n): back(b, True)

    # --------------------------------------------------------------------------- 3: stale slots
    def stale(self, DEF, IN, CLOB, opq, ret, note=None, ARGS={}, RET={}):
        """-> CLOB. note(op, flush mask, stale after the flush). What arrives in a processor register (ARGS) has a stale
        slot from the start; what a call passes that way is not stored for it, and a result that comes back that way (RET)
        leaves its slot stale."""
        n = len(self.ops)
        if self.din is None:
            self.din = [None] * n
            self.din[0] = 0
        self.din[0] |= ARGS.get(self.rf, 0)
        ret &= ~RET.get(self.rf, 0)
        din = self.din
        clob = 0
        ch = True
        while ch:
            ch = False
            for b in range(n):
                d = din[b]
                if d is None: continue
                for op in self.ops[b]:
                    k = op[0]
                    if k == P: d |= op[3] & REAL
                    elif k == G:
                        d |= op[3] & REAL
                        for t in op[5][0]:
                            if din[t] is None: din[t] = d; ch = True
                            elif d & ~din[t]: din[t] |= d; ch = True
                    elif k == R:
                        f = d & ret; clob |= f
                        if note: note(op, f, d & ~f)
                    elif k != X:
                        rv = 0
                        if k == O:
                            i, j, df, cl = opq(op[5])
                            i |= j
                        else:
                            i, df, cl = IN.get(op[5], 0) & ~ARGS.get(op[5], 0), DEF.get(op[5], 0), CLOB.get(op[5], 0)
                            rv = RET.get(op[5], 0)
                        f = d & i
                        clob |= f | cl
                        if note: note(op, f, d & ~f)
                        d = d & ~i & ~df | cl & ~df | rv
                if self.falls[b]:
                    if din[b + 1] is None: din[b + 1] = d; ch = True
                    elif d & ~din[b + 1]: din[b + 1] |= d; ch = True
        return clob & ~CONST

    # --------------------------------------------------------------------------- 4: Rust
    def emit(self, DEF, IN, CLOB, opq, ret, again, chain, cxx, poi, ARGS={}, RET={}, KIND={}, direct=None):
        """again: functions whose return value can name another function; chain: tail jumps that
        stay a returned address (a loop of jumps between functions)"""
        F = {}
        own = CLOB.get(self.rf, 0) | DEF.get(self.rf, 0)
        self.stale(DEF, IN, CLOB, opq, ret, lambda op, f, d: F.__setitem__(id(op), (f, d)), ARGS, RET)
        byreg = bool(ARGS) and self.rf not in again                       # this function takes and returns values in registers
        myret = RET.get(self.rf, 0)
        n = len(self.ops)
        reach = [d is not None for d in self.din]
        live = [0] * n
        ch = True
        while ch:
            ch = False
            for b in range(n - 1, -1, -1):
                if not reach[b]: continue
                l = live[b + 1] if self.falls[b] else 0
                for op in reversed(self.ops[b]):
                    k = op[0]
                    if k == P:
                        if op[4] and not op[3] & l: continue
                        l = l & ~op[2] | op[1]
                    elif k == G:
                        if op[5][1]: l = 0
                        for t in op[5][0]: l |= live[t]
                        l |= op[1]
                    elif k == R: l = F[id(op)][0] | myret
                    elif k == T: l = F[id(op)][0] | ARGS.get(op[5], 0)
                    elif k == X: l = 0
                    else:
                        d = opq(op[5])[2] if k == O else DEF.get(op[5], 0)
                        l = l & ~d | F[id(op)][0] | (ARGS.get(op[5], 0) if k == C else 0)
                if l != live[b]:
                    live[b] = l; ch = True
        out = []
        used = set()
        calls, cvoid = set(), set()

        def text(s):
            def sub(m):
                k = key(m); used.add(k); return loc(k)
            return KEY_RE.sub(sub, s)
        num, order = {}, []
        for b in range(n):
            if reach[b]: num[b] = len(order); order.append(b)
        stat = [0, 0, 0, 0, 0, 0, 0]             # flushed, reloaded, calls, dead statements, left as a dispatch loop
        for b in order:
            l = live[b + 1] if self.falls[b] else 0
            lines = []
            for op in reversed(self.ops[b]):
                k = op[0]
                if k == P:
                    if op[4] and not op[3] & l:
                        stat[3] += 1
                        continue
                    lines.append(text(op[6]))
                    l = l & ~op[2] | op[1]
                elif k == G:
                    if op[5][1]: l = 0
                    for t in op[5][0]: l |= live[t]
                    l |= op[1]
                    s = text(op[6]) if op[6] else "pc = @%d@; continue 'd;" % op[5][0][0]
                    lines.append(re.sub(r'@(\d+)@', lambda m: str(num[int(m.group(1))]), s))
                elif k == X:
                    lines.append('switch_fallback(ctx); return %s;' % ZERO[KIND.get(self.rf, 'u64')] if byreg else 'return switch_fallback(ctx);'); l = 0
                else:
                    f, d = F[id(op)]
                    for q in bits(f): used.add(q)
                    fl = flush(f); after = ''
                    if poi and d:
                        if k in (R, T): fl += ' ' + poison(d & own)
                        else: pre, after = poison(d, own); fl += ' { ' + pre; after += ' }'
                    if k == R:
                        stat[5] += f.bit_count(); stat[6] += 1
                        v = ZERO[KIND.get(self.rf, 'u64')] if byreg else '0'
                        for q in bits(myret): used.add(q); v = pout(q)
                        lines.append((fl + ' return %s;' % v).strip()); l = f | myret
                    elif k == T:
                        x = op[5]
                        calls.add(x)
                        av = order_args(ARGS.get(x, 0))
                        for q in av: used.add(q)
                        ct = '%s(%s)' % (x, ', '.join(['ctx'] + [pout(q) for q in av]))
                        if x in chain.get(self.rf, ()) or 'tail' in OPT: ct = 'return %s as usize;' % x
                        elif byreg or not ARGS or x in again: ct = 'return %s;' % ct
                        else:                                            # this one's callers look in the context
                            rx = list(bits(RET.get(x, 0)))
                            ct = '{ let r = %s; %s return 0; }' % (ct, '%s = %s;' % (ctxt(rx[0]), 'r' if rx[0] < 64 else 'v_in(r)') if rx else '')
                        lines.append((fl + ' ' + ct).strip()); l = f | ARGS.get(x, 0)
                        stat[0] += f.bit_count(); stat[2] += 1
                    else:
                        am = rv = 0
                        if k == O:
                            d = opq(op[5])[2]
                            cvoid.add(op[5])
                            s = op[6]
                        else:
                            d = DEF.get(op[5], 0)
                            calls.add(op[5])
                            am = ARGS.get(op[5], 0); rv = RET.get(op[5], 0) & l
                            av = order_args(am)
                            for q in av: used.add(q)
                            s = 'call(%s, ctx);' % op[5] if op[5] in again else '%s(%s);' % (op[5], ', '.join(['ctx'] + [pout(q) for q in av]))
                            for q in bits(rv):
                                used.add(q)
                                s = '%s = %s;' % (loc(q), s[:-1] if q < 64 else 'v_in(%s)' % s[:-1])
                        r = l & d & REAL & ~rv
                        for q in bits(r): used.add(q)
                        lines.append(' '.join(x for x in (fl, s, after, reload(r)) if x))
                        stat[0] += f.bit_count(); stat[1] += r.bit_count(); stat[2] += 1
                        l = l & ~d | f | am
            lines.reverse()
            if self.falls[b]:
                lines.append('pc = %d;' % num[b + 1])
            out.append((num[b], lines))
        entry = live[0]
        zero = {'u64': '0', 'u32': '0', 'i64': '0', 'i32': '0', 'f64': '0.0', 'f32': '0.0', 'PpuVr': 'PpuVr { d: [0; 2] }'}
        mine = order_args(ARGS.get(self.rf, 0))
        if byreg:
            # one that is only reached through a pointer becomes part of its func_ wrapper
            head = '#[inline(never)]\n#[no_mangle]\npub unsafe extern "sysv64" fn' if direct is None or self.rf in direct else '#[inline(always)]\nunsafe fn'
            t = ['%s %s%s {' % (head, self.rf, signature(self.rf, ARGS, KIND)), '    let _mm = mm_take();']
        else:
            t = ['#[inline(never)]\n#[no_mangle]\npub unsafe extern "C" fn %s(ctx: *mut PpuContext) -> usize {' % self.rf, '    let _mm = mm_take();']
        for k in sorted(used):
            ty = ktype(k, self.host)
            v = load(k) if k < NREAL and entry >> k & 1 else zero[ty]
            if k in mine: v = 'p%d' % k if k < 64 else 'v_in(p%d)' % k
            t.append('    let mut %s: %s = %s;' % (loc(k), ty, v))
        if len(out) == 1:
            t += ['    ' + x for x in out[0][1]]
        elif 'flow' not in OPT:
            flow = structure(out)
            if flow is None:
                out, sels = reducible(out)
                stat[4] += 1
                t += ['    let mut s%d: u32 = 0;' % x for x in sels]
                flow = structure(out)
            t += ['    ' + x for x in flow]
            t.append('    unsafe { core::hint::unreachable_unchecked() }')
        else:
            t.append("    let mut pc: u32 = 0;\n    'd: loop { match pc {")
            for i, lines in out:
                t.append('    %d => {' % i)
                t += ['        ' + x for x in lines]
                t.append('    }')
            t.append('    _ => unsafe { core::hint::unreachable_unchecked() },\n    } }')
        t.append('}')
        ct = 'call(%s, ctx);' % self.rf
        if byreg:
            ct = '%s(%s);' % (self.rf, ', '.join(['ctx'] + [pslot(q) for q in mine]))
            for q in bits(myret): ct = 'let r = %s %s = %s;' % (ct, ctxt(q), 'r' if q < 64 else 'v_in(r)')
        body = ('(ctx: *mut PpuContext) { let r1 = (*ctx).gpr[1]; %s (*ctx).gpr[1] = r1; }\n' if byreg else
                '(ctx: *mut PpuContext) { let r1 = (*ctx).gpr[1]; let lr = (*ctx).lr; %s (*ctx).gpr[1] = r1; (*ctx).lr = lr; }\n') % ct
        if byreg:
            # what calls through a pointer reach (ppu_rt::icall, function_table_sv): the same calling convention as the functions'
            # own. Entering through the Windows one saves and restores ten vector registers for every call; that is left to
            # func_, for the runtime's callers.
            t.append('#[inline(never)]\n#[no_mangle]\npub unsafe extern "sysv64" fn %s%s' % (sv(self.name), body.rstrip()))
            # lr as it was, as the original leaves it: hand-written code reads it after the call (who called me?)
            body = '(ctx: *mut PpuContext) { let lr = (*ctx).lr; %s(ctx); (*ctx).lr = lr; }\n' % sv(self.name)
        t.append('#[export_name = "%s"]\npub unsafe extern "C" fn %s%s' % (L.mangled(self.name, cxx), self.name, body))
        return '\n'.join(t), calls, cvoid, stat


def sv(name): return 'sv_' + name[5:]                                        # func_XXXXXXXX -> its entry for calls through pointers
SV = set()                                                                  # functions that have one (run)


def signature(f, ARGS, KIND):
    return '(%s) -> %s' % (', '.join(['ctx: *mut PpuContext'] + ['p%d: %s' % (k, ptype(k)) for k in order_args(ARGS.get(f, 0))]), KIND.get(f, 'u64'))


def foreign(xs, ARGS, KIND):
    """declarations of functions of other crates that take or return values in registers. Rust allows no vector in a foreign
    declaration, so those are declared bare and called through a pointer of the right type (a direct call in the machine code)."""
    ext, wrap = [], []
    for x in xs:
        sig = signature(x, ARGS, KIND)
        if 'V128' not in sig: ext.append('    fn %s%s;' % (x, sig)); continue
        ks = order_args(ARGS.get(x, 0))
        ext.append('    #[link_name = "%s"]\n    fn e_%s();' % (x, x))
        wrap.append('#[inline(always)]\nunsafe fn %s%s { core::mem::transmute::<unsafe extern "sysv64" fn(), unsafe extern "sysv64" fn(%s) -> %s>(e_%s)(%s) }' % (
            x, sig, ', '.join(['*mut PpuContext'] + [ptype(k) for k in ks]), KIND.get(x, 'u64'), x, ', '.join(['ctx'] + ['p%d' % k for k in ks])))
    return ('extern "sysv64" {\n' + '\n'.join(ext) + '\n}\n' if ext else '') + ''.join(w + '\n' for w in wrap)


# ------------------------------------------------------------------------------- control flow
GO_RE = re.compile(r"pc = (\d+); continue 'd;")
FALL_RE = re.compile(r'^pc = (\d+);$')


def reducible(out):
    """-> (blocks, [selector, ...]) in which every loop has one entry. A loop with several gets a small
    block in front that all jumps to those entries go through: `s9 = 4; goto 9`, 9: `match s9 {4 => goto 4, ..}`"""
    top = max(n for n, _ in out) + 1
    blocks = {n: list(l) for n, l in out}
    blocks[top] = ['pc = %d;' % out[0][0]]
    order, first = [top] + [n for n, _ in out], top

    def targets(lines):
        t = [int(x) for l in lines for x in GO_RE.findall(l)]
        m = FALL_RE.match(lines[-1]) if lines else None
        return set(t + [int(m.group(1))] if m else t)
    succ = {n: targets(l) for n, l in blocks.items()}
    sels, todo = [], [(set(blocks), frozenset())]
    while todo:
        region, cut = todo.pop()                          # cut: loop heads already dealt with (edges to them do not count)
        comp = scc({x: [y for y in succ[x] if y in region and y not in cut] for x in region})
        by = collections.defaultdict(set)
        for x in region: by[comp[x]].add(x)
        for c in by.values():
            if len(c) == 1 and not (succ[next(iter(c))] & c - cut): continue
            ent = {y for x in succ if x not in c for y in succ[x] & c}
            if len(ent) == 1:
                head = next(iter(ent))
            else:
                head = max(blocks) + 1
                sels.append(head)
                via = lambda m: 's%d = %s; pc = %d; continue \'d;' % (head, m.group(1), head) if int(m.group(1)) in ent else m.group(0)
                for x in [x for x in succ if succ[x] & ent]:
                    l = blocks[x]
                    m = FALL_RE.match(l[-1])
                    l[:] = [GO_RE.sub(via, t) if 'continue' in t else t for t in l]
                    if m and int(m.group(1)) in ent: l[-1:] = ['s%d = %s;' % (head, m.group(1)), 'pc = %d;' % head]
                    succ[x] = succ[x] - ent | {head}
                blocks[head] = ['match s%d { %s _ => core::hint::unreachable_unchecked() }' % (head, ' '.join('%du32 => { pc = %d; continue \'d; }' % (e, e) for e in sorted(ent)))]
                succ[head] = set(ent)
                order.append(head)
            todo.append((c - {head}, cut | {head}))
    return [(n, blocks[n]) for n in order], sels


def structure(out):
    """[(number, lines)] of a function's blocks (the first is the entry) -> its lines as nested loops and
    labelled blocks, or None when a loop has two entries. Written as `loop { match pc { .. } }`, big
    functions stayed that way in the machine code: every branch went through one indirect jump, with all
    registers shuffled to the same places there (rf_00AFFAB0: 203 jumps to it, none direct).
    Every block sits in the tree of dominators; a block's children follow it, each behind the end of a
    labelled block that spans everything before it, so a jump forward is `break`, a jump back `continue`."""
    ix = {n: i for i, (n, _) in enumerate(out)}
    n = len(out)
    succ = []
    for i, (_, lines) in enumerate(out):
        t = [ix[int(x)] for l in lines for x in GO_RE.findall(l)]
        m = FALL_RE.match(lines[-1]) if lines else None
        if m: t.append(ix[int(m.group(1))])
        succ.append(list(dict.fromkeys(t)))
    order, seen, st = [], {0}, [(0, iter(succ[0]))]
    while st:
        x, it = st[-1]
        for y in it:
            if y not in seen:
                seen.add(y); st.append((y, iter(succ[y]))); break
        else:
            order.append(x); st.pop()
    order.reverse()
    pos = {x: i for i, x in enumerate(order)}
    preds = {x: [] for x in order}
    for x in order:
        for y in succ[x]: preds[y].append(x)
    dom = {0: 0}
    ch = True
    while ch:
        ch = False
        for x in order[1:]:
            d = None
            for q in preds[x]:
                if q not in dom: continue
                if d is None: d = q; continue
                a, b = d, q
                while a != b:
                    while pos[a] > pos[b]: a = dom[a]
                    while pos[b] > pos[a]: b = dom[b]
                d = a
            if dom.get(x) != d: dom[x] = d; ch = True
    loops = set()
    for x in order:
        for y in succ[x]:
            if pos[y] <= pos[x]:
                a = x
                while pos[a] > pos[y]: a = dom[a]
                if a != y: return None
                loops.add(y)
    kids = {x: [] for x in order}
    for x in order[1:]: kids[dom[x]].append(x)             # (in order of position)
    res, todo = [], [0]
    while todo:
        x = todo.pop()
        if type(x) is str: res.append(x); continue
        me = pos[x]

        def go(m):
            y = ix[int(m.group(1))]
            return ("continue 'l%d;" if pos[y] <= me else "break 'b%d;") % out[y][0]
        name = out[x][0]
        if x in loops:
            res.append("'l%d: loop {" % name); todo.append('}')
        for y in reversed(kids[x]):
            res.append("'b%d: {" % out[y][0])
            todo.append(y); todo.append('}')
        lines = out[x][1]
        m = FALL_RE.match(lines[-1]) if lines else None
        for l in lines[:-1] if m else lines: res.append(GO_RE.sub(go, l) if 'continue' in l else l)
        if m: res.append(go(m))
    return res


# ------------------------------------------------------------------------------- worker
class Worker:
    def __init__(self, crates, where, defined, cxx, pieces, starts):
        """crates: [(index, [(root, [part, ...]), ...])]; where: function -> source file"""
        setup_gen()
        self.cxx = cxx
        need = collections.defaultdict(set)
        for _, gs in crates:
            for _, parts in gs:
                for p in parts: need[where[p]].add(p)
        body = {}
        for path, names in need.items():
            name = None
            with open(path, encoding='latin1') as f:
                for line in f:
                    if name is None:
                        m = L.FUNC_RE.match(line)
                        if m and m.group(1) in names: name, buf = m.group(1), []
                    elif line.rstrip('\n') == '}':
                        body[name] = ''.join(buf); name = None
                    else:
                        buf.append(L.vmx_loops(line))
        self.crates, self.g, self.failed, self.nrun, self.odd = [], {}, [], 0, []
        self.DEF, self.IN, self.SOFT, self.DIR, self.LO, self.EFF, self.CLOB, self.NEED, self.src = {}, {}, {}, {}, {}, {}, {}, {}, {}
        for ci, gs in crates:
            lst = []
            for root, parts in gs:
                try:
                    g = Group(root, [(p, body[p]) for p in parts], defined, root not in pieces)
                except L.Unsupported as e:
                    self.failed.append((root, len(parts), str(e)))
                    continue
                except Exception as e:
                    self.failed.append((root, len(parts), 'INTERNAL %s: %s' % (type(e).__name__, e)))
                    continue
                lst.append(g); self.g[g.rf] = g
                self.nrun += g.run_ons(starts, self.opq)
                if g.odd: self.odd.append((g.rf, g.odd))
            self.crates.append((ci, lst))
        del body
        _info.clear()
        self.users = collections.defaultdict(list)       # callee -> my functions that call it
        for g in self.g.values():
            for h in g.calls | g.tails | {self.lifted(o) for o in g.opq}:
                self.users[h].append(g.rf)

    @staticmethod
    def lifted(o):
        return 'rf_' + o[5:] + '_lifted' if o.startswith('func_') else o

    def opq(self, name):
        if name == 'ps3_indirect_call': return ICALL
        if name == 'ps3_hle_call': return HLE
        if name == 'lv2_syscall': return SYSCALL
        if name in HOOKS: return HOOKS[name]
        if name.startswith('func_'):                     # a hand-written override; most run the lifted one
            l = self.lifted(name)
            return ABI_BASE | self.IN.get(l, 0), ABI_ARGS | self.SOFT.get(l, 0), VOL | self.DEF.get(l, 0), ALLSLOTS
        return WILD

    def _spread(self, work, table, fn):
        """run fn over the functions in work and, inside this process, over their users until nothing moves"""
        out = {}
        seen = set(work)
        q = collections.deque(sorted(work))
        while q:
            f = q.popleft(); seen.discard(f)
            v = fn(self.g[f])
            if v != table.get(f, 0):
                table[f] = v; out[f] = v
                for u in self.users.get(f, ()):
                    if u not in seen: seen.add(u); q.append(u)
        return out

    def touched(self, delta):
        s = set()
        for f in delta: s.update(self.users.get(f, ()))
        return s

    def r_def(self, delta, first):
        self.DEF.update(delta)

        def one(g):
            v = g.values(self.DEF, self.opq)
            new = v & ~self.DEF.get(g.rf, 0) & (SAVED | 2)
            if new:                                    # which of these come from no callee (diagnostics: ipra.pkl 'source')
                for h in g.calls | g.tails: new &= ~self.DEF.get(h, 0)
                for h in g.opq: new &= ~self.opq(h)[2]
                if new: self.src[g.rf] = self.src.get(g.rf, 0) | new
            return v
        return self._spread(set(self.g) if first else self.touched(delta), self.DEF, one)

    def r_defdone(self, delta):
        self.DEF.update(delta)
        out = {}
        for g in self.g.values():
            g.finish_values(self.DEF, self.opq)
            out[g.rf] = g.tailmask
        return out, sum(g.ndrop for g in self.g.values()), sum(g.nload for g in self.g.values()), sum(g.closed for g in self.g.values()), self.src

    def ret(self, f):
        return self.LO.get(f, 0) & self.EFF.get(f, 0)

    def r_live(self, din, dsoft, ddir, dlo, first):
        self.IN.update(din); self.SOFT.update(dsoft); self.DIR.update(ddir); self.LO.update(dlo)
        work = set(self.g) if first else self.touched(din) | self.touched(dsoft) | self.touched(ddir) | {f for f in dlo if f in self.g}
        lo, newin, newsoft, newdir = {}, {}, {}, {}
        q = collections.deque(sorted(work)); seen = set(work)
        while q:
            f = q.popleft(); seen.discard(f)
            mine = {}
            v, w, y = self.g[f].liveness(self.DEF, self.IN, self.SOFT, self.ret(f), self.opq, mine, self.LO.get(f, 0), self.DIR)
            if v != self.IN.get(f, 0) or w != self.SOFT.get(f, 0) or y != self.DIR.get(f, 0):
                self.IN[f] = newin[f] = v
                self.SOFT[f] = newsoft[f] = w
                self.DIR[f] = newdir[f] = y
                for u in self.users.get(f, ()):
                    if u not in seen: seen.add(u); q.append(u)
            for h, m in mine.items():
                h = self.lifted(h)
                if m & ~self.LO.get(h, 0):
                    lo[h] = self.LO[h] = self.LO.get(h, 0) | m
                    if h in self.g and h not in seen: seen.add(h); q.append(h)
        return newin, newsoft, newdir, lo

    def set_need(self, IN, SOFT):
        """from here on what a caller stores: needs and may-needs together"""
        self.NEED = {f: IN.get(f, 0) | SOFT.get(f, 0) for f in IN.keys() | SOFT.keys()}

    def set_args(self, ARGS, RET, KIND, direct):
        self.ARGS, self.RET, self.KIND, self.direct = ARGS, RET, KIND, direct

    def r_leftovers(self):
        out = {}
        for g in self.g.values():
            o = {}
            g.leftovers(self.DEF, self.opq, o)
            for f, c in o.items(): out.setdefault(f, []).append((g.rf, dict(c)))
        return out

    def r_backs(self):
        out = {}
        for g in self.g.values(): g.backs(self.DEF, self.IN, self.SOFT, self.ret(g.rf), self.opq, out)
        return out

    def r_fresh(self):
        """callee -> [calls, {register it needs: calls where the caller holds a newer value than the context}]"""
        out = {}

        def note(op, f, d):
            if op[0] in (C, T):
                e = out.setdefault(op[5], [0, collections.Counter()])
                e[0] += 1
                for q in bits((f | d) & self.IN.get(op[5], 0)): e[1][q] += 1
        for g in self.g.values(): g.stale(self.DEF, self.NEED, self.CLOB, self.opq, self.ret(g.rf), note, self.ARGS, self.RET)
        return out

    def reset_clob(self):
        self.CLOB = {}
        for g in self.g.values(): g.din = None

    def r_clob(self, delta, first):
        self.CLOB.update(delta)
        return self._spread(set(self.g) if first else self.touched(delta), self.CLOB,
                            lambda g: g.stale(self.DEF, self.NEED, self.CLOB, self.opq, self.ret(g.rf), None, self.ARGS, self.RET))

    def r_emit(self, outdir, again, chain, poi):
        res = []
        for ci, lst in self.crates:
            texts, calls, cvoid, stat = [], set(), set(), [0, 0, 0, 0, 0, 0, 0]
            here = {g.rf for g in lst}
            for g in lst:
                t, c, v, s = g.emit(self.DEF, self.NEED, self.CLOB, self.opq, self.ret(g.rf), again, chain, self.cxx, poi, self.ARGS, self.RET, self.KIND, self.direct)
                if 'icall' not in OPT: t = t.replace('ps3_indirect_call(ctx);', 'icall(ctx);')      # ppu_rt::icall: the flat table
                texts.append(t); calls |= c; cvoid |= v
                stat = [a + b for a, b in zip(stat, s)]
            cvoid -= {'ps3_indirect_call', 'ps3_hle_call', 'lv2_syscall'}
            byreg = {x for x in calls - here if self.ARGS and x not in again}
            ext = ['    fn %s(ctx: *mut PpuContext) -> usize;' % x for x in sorted(calls - here - byreg)]
            ext += ['    #[link_name = "%s"]\n    fn %s(ctx: *mut PpuContext);' % (L.mangled(x, self.cxx), x) for x in sorted(cvoid)]
            crate = 'ppu_%03d' % ci
            d = os.path.join(outdir, crate, 'src')
            os.makedirs(d, exist_ok=True)
            L.write_if_changed(os.path.join(outdir, crate, 'Cargo.toml'),
                '[package]\nname = "%s"\nversion = "0.1.0"\nedition = "2021"\n\n[dependencies]\nppu_rt = { path = "../../crates/ppu_rt" }\n' % crate, native_eol=True)
            L.write_if_changed(os.path.join(d, 'lib.rs'),
                '//! Generated by tools/lift2rs.py --ipra from the lifted PPU code -- do not edit.\n#![no_std]\n#![allow(warnings)]\nuse ppu_rt::*;\n'
                + 'extern "C" {\n' + '\n'.join(ext) + '\n}\n'
                + foreign(sorted(byreg), self.ARGS, self.KIND)
                + '\n' + '\n'.join(texts))
            res.append((ci, len(lst), sum(t.count('\n') for t in texts), stat))
        return res


def worker_main(conn, args):
    try:
        w = Worker(*args)
        conn.send(('ok', (len(w.g), w.failed, w.nrun, w.odd, {f: (sorted(g.calls), sorted(g.tails)) for f, g in w.g.items()})))
        while True:
            m = conn.recv()
            if m is None: return
            conn.send(('ok', getattr(w, m[0])(*m[1:])))
    except EOFError:
        return
    except BaseException:
        import traceback
        conn.send(('err', traceback.format_exc()))


# ------------------------------------------------------------------------------- the graph: which pieces belong together
def scan(path):
    out, name, calls, tails, n = [], None, None, None, 0
    size = 0
    table = []
    with open(path, encoding='latin1') as f:
        for l in f:
            if name is None:
                m = L.FUNC_RE.match(l)
                if m: name, calls, tails, n, size = m.group(1), set(), set(), 0, 0
                else:
                    m = L.TABLE_RE.match(l)
                    if m: table.append((int(m.group(1), 16), m.group(2)))
                continue
            if l.rstrip('\n') == '}':
                out.append((name, n, size, tuple(calls), tuple(tails))); name = None
                continue
            n += 1; size += len(l)
            if 'func_' in l:
                for m in re.finditer(r'g_trampoline_fn = \(void\(\*\)\(void\*\)\)(func_\w+)', l): tails.add(m.group(1))
                for m in re.finditer(r'\b(func_\w+)\(ctx\)', l): calls.add(m.group(1))
    return path, out, table


OWN_CALLS = 'twistedmetal/data/own_calls.txt'      # in the player's kit, which has no source of ours to look through: tools/make_release.py writes these names there. Without them his code differs from ours


def c_names(root):
    """functions hand-written code names (hooks, native Rust): entered from outside"""
    s = set()
    own = os.path.join(root, *OWN_CALLS.split('/'))
    if os.path.isfile(own):
        with open(own, encoding='latin1') as f: s.update(f.read().split())
    for pat in ('twistedmetal/src/*.cpp', 'twistedmetal/src/*.h', 'twistedmetal/src/*.c', 'tmrs/crates/*/src/*.rs', 'ps3recomp/runtime/ppu/*.cpp'):
        for p in glob.glob(os.path.join(glob.escape(root), pat)):
            s.update(re.findall(r'\bfunc_[0-9A-F]{8}(?:_lifted)?\b', open(p, encoding='latin1').read()))
    return s | {x + '_lifted' for x in s if not x.endswith('_lifted')}


def descriptors(elf, addrs):
    """entry points named by a function descriptor (code, TOC) anywhere in the image"""
    import struct
    d = open(elf, 'rb').read()
    t = struct.pack('>I', TOC)
    s, i = set(), d.find(t)
    while i >= 0:
        if i % 4 == 0 and i >= 4:
            a = struct.unpack('>I', d[i - 4:i])[0]
            if a in addrs: s.add(a)
        i = d.find(t, i + 1)
    return s


def stitch(F, entry):
    """F: name -> (lines, size, calls, tails); entry: functions entered other than by a jump.
    -> {leader: [pieces, leader first]}. A piece joins the function that every way into it comes
    through (its dominator in the jump graph), as long as the result stays under CAP lines."""
    # in address order throughout: the result must be the same in every run (the tuning data is recorded for one layout)
    F = {f: (F[f][0], F[f][1], F[f][2], sorted(F[f][3])) for f in sorted(F)}
    order, seen = [], set()
    for r in F:                                      # depth-first post-order from the entries
        if r not in entry or r in seen: continue
        seen.add(r)
        st = [(r, iter([x for x in F[r][3] if x in F and x not in entry]))]
        while st:
            f, it = st[-1]
            for x in it:
                if x not in seen:
                    seen.add(x)
                    st.append((x, iter([y for y in F[x][3] if y in F and y not in entry])))
                    break
            else:
                order.append(f); st.pop()
    order.reverse()
    num = {f: i for i, f in enumerate(order)}
    preds = collections.defaultdict(list)
    for f in order:
        for x in F[f][3]:
            if x in num and x not in entry: preds[x].append(f)
    TOP = '*'
    idom = {f: TOP for f in order if f in entry}

    def meet(a, b):
        while a != b:
            if a == TOP or b == TOP: return TOP
            if num[a] > num[b]: a = idom[a]
            else: b = idom[b]
        return a
    ch = True
    while ch:
        ch = False
        for f in order:
            if f in entry: continue
            ps = [p for p in preds[f] if p in idom]
            if not ps: continue
            d = ps[0]
            for p in ps[1:]: d = meet(d, p)
            if idom.get(f) != d: idom[f] = d; ch = True
    kids = collections.defaultdict(list)
    for f, d in idom.items():
        if d != TOP: kids[d].append(f)
    sub = {}                                         # f and everything stitched under it
    size = {}
    for f in reversed(order):                        # children before parents (dominator < child in order)
        g, n = [f], F[f][0]
        for k in sorted(kids[f], key=lambda k: size[k]):
            if n + size[k] <= CAP: n += size[k]; g += sub[k]
        sub[f] = g; size[f] = n
    groups, todo = {}, [f for f in F if f in entry]
    copies = lines = apart = 0
    while todo:
        f = todo.pop()
        if f in groups: continue
        ps = list(sub[f])
        inside, i = set(ps), 0
        while i < len(ps):
            for x in F[ps[i]][3]:
                if x not in F or x in entry or x in inside: continue
                if size[x] <= CLONE and size[f] + size[x] <= CAP:      # a small piece shared with other functions: a copy
                    add = [p for p in sub[x] if p not in inside]
                    ps += add; inside.update(add); size[f] += sum(F[p][0] for p in add)
                    copies += 1; lines += size[x]
            i += 1
        groups[f] = ps
        for p in ps:                                 # what it still jumps to gets a function of its own
            for x in F[p][3]:
                if x in F and x not in entry and x not in inside and x not in groups: todo.append(x)
    lost = len(set(F) - {p for ps in groups.values() for p in ps})
    print('      %d copies of shared pieces (%d lines); %d pieces nothing leads to left out' % (copies, lines, lost))
    return {f: groups[f] for f in F if f in groups}


# ------------------------------------------------------------------------------- driver
def run(a):
    t0 = time.time()
    say = lambda *x: print('%5.0fs ' % (time.time() - t0), *x, flush=True)
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    files = sorted(glob.glob(os.path.join(glob.escape(a.src), 'ppu_recomp_*.cpp')))
    F, where, table = collections.OrderedDict(), {}, []
    with mp.Pool(a.j) as pool:
        for path, fs, tb in pool.imap(scan, files):
            for name, n, size, calls, tails in fs:
                F[name] = (n, size, calls, tails); where[name] = path
            table += tb
    defined = frozenset(F)
    called = {x for f in F.values() for x in f[2]}
    jumped = {x for f in F.values() for x in f[3]}
    addrs = {int(f[5:13], 16): f for f in F if len(f) == 13}
    opd = {addrs[x] for x in descriptors(a.elf, addrs)}
    cn = c_names(root) & defined
    outside = opd | cn | {f for f in F if f.endswith('_lifted')}
    entry = outside | (called & defined) | {f for f in F if f not in jumped}
    groups = stitch(F, entry) if 'merge' not in OPT else {f: [f] for f in F}
    say('%d functions, %d with a descriptor, %d named by hand-written code; %d stitched into %d functions, %d pieces left apart' % (
        len(F), len(opd), len(cn), sum(len(g) - 1 for g in groups.values()), sum(1 for g in groups.values() if len(g) > 1), sum(1 for g in groups if g not in entry)))
    pieces = frozenset(g for g in groups if g not in entry)
    starts = frozenset(L.rf(g) for g in opd | (called & defined))
    # crates, in address order
    crates, cur, size = [], [], 0
    for f in F:
        if f not in groups: continue
        cur.append((f, groups[f])); size += sum(F[p][1] for p in groups[f])
        if size >= a.chunk_bytes:
            crates.append((len(crates), cur)); cur, size = [], 0
    if cur: crates.append((len(crates), cur))
    todo = crates if a.only < 0 else [c for c in crates if c[0] == a.only]
    nw = min(a.j, len(todo))
    share = [[] for _ in range(nw)]
    load_ = [0] * nw
    for c in sorted(todo, key=lambda c: -sum(F[p][1] for _, g in c[1] for p in g)):
        i = load_.index(min(load_)); share[i].append(c); load_[i] += sum(F[p][1] for _, g in c[1] for p in g)
    ws = []
    for s in share:
        here, there = mp.Pipe()
        p = mp.Process(target=worker_main, args=(there, (s, {q: where[q] for _, gs in s for _, g in gs for q in g}, defined, a.cxx_names, pieces, starts)), daemon=True)
        p.start(); there.close(); ws.append((here, p))

    def gather():
        r = []
        for c, _ in ws:
            k, v = c.recv()
            if k != 'ok':
                print(v); sys.exit(1)
            r.append(v)
        return r

    def ask(*m):
        for c, _ in ws: c.send(m)
        return gather()
    n = 0
    failed, graph = [], {}
    nrun, odd = 0, []
    for k, bad, nr, od, gr in gather():
        n += k; failed += bad; graph.update(gr); nrun += nr; odd += od
    say('%d functions read, %d failed; %d ways out with an open frame cut (after abort or a trap), %d of them returns after a plain statement %s' % (n, len(failed), nrun, len(odd), odd[:3]))
    why = collections.Counter(re.sub(r'[0-9A-F]{8}|\d+', '#', w)[:110] for _, _, w in failed)
    for w, k in why.most_common(20): print('      %5d  %s   e.g. %s' % (k, w, next(r for r, _, x in failed if re.sub(r'[0-9A-F]{8}|\d+', '#', x)[:110] == w)))
    if failed and not a.keep_going:
        for c, _ in ws: c.send(None)
        sys.exit(1)

    def merge(rs):
        d = {}
        for r in rs:
            for f, v in r.items(): d[f] = d.get(f, 0) | v
        return d
    # 1: DEF
    delta, rnd, DEF = {}, 0, {}
    while True:
        delta = merge(ask('r_def', delta, rnd == 0)); rnd += 1
        if not delta: break
        DEF.update(delta)
    say('DEF settled after %d rounds; %d functions change a callee-saved register, %d the stack pointer' % (
        rnd, sum(1 for v in DEF.values() if v & (SAVED & ~B(LR))), sum(1 for v in DEF.values() if v & 2)))
    r = ask('r_defdone', {})
    tm = {}
    for x in r: tm.update(x[0])
    say('%d stack saves dropped, %d restores from the host copy; %d functions close their frame on every way out' % (sum(x[1] for x in r), sum(x[2] for x in r), sum(x[3] for x in r)))
    SRC = {}
    for x in r: SRC.update(x[4])
    EFF = {f: DEF.get(f, 0) for f in tm}
    q = collections.deque(tm)
    while q:
        f = q.popleft()
        for x, m in tm[f].items():
            v = EFF.get(x, 0) | m | EFF[f]
            if v != EFF.get(x, 0):
                EFF[x] = v
                if x in tm: q.append(x)
    ask('set_eff', EFF)
    # 2: IN and LO
    LO = {L.rf(f): ABI_RET for f in outside if f in groups}
    dlo, IN, SOFT, DIR, CLOB, first, more = dict(LO), {}, {}, {}, {}, True, {}
    # everything a pointer (or hand-written code) can reach, also by a jump out of one of those functions
    reach = [L.rf(f) for f in outside if f in groups]
    byptr = set(reach)
    while reach:
        for x in graph.get(reach.pop(), ((), ()))[1]:
            if x not in byptr: byptr.add(x); reach.append(x)
    # which tail jumps can be calls: not the ones inside a loop of jumps
    comp = scc({f: graph[f][1] for f in graph})
    again = set()
    for f, (_, tl) in graph.items():
        for x in tl:
            if comp.get(x) == comp.get(f) or 'tail' in OPT: again.add(f)
    ch = True
    while ch:                                          # a function that tail-calls one that can return a jump returns it too
        ch = False
        for f, (_, tl) in graph.items():
            if f not in again and any(x in again for x in tl): again.add(f); ch = True
    chain = {f: {x for x in tl if comp.get(x) == comp.get(f)} for f, (_, tl) in graph.items()}
    chain = {f: s for f, s in chain.items() if s}
    direct = {x for c, tl in graph.values() for x in list(c) + list(tl)}
    # functions that jump into each other hand back the same kind of result
    up = {}

    def top(x):
        while up.get(x, x) != x: x = up[x]
        return x
    for f, (_, tl) in graph.items():
        if f in again: continue
        for x in tl:
            if top(x) != top(f): up[top(x)] = top(f)
    while True:
        din, dsoft, ddir, rnd = {}, {}, {}, 0
        while True:
            rs = ask('r_live', din, dsoft, ddir, dlo, first and rnd == 0); rnd += 1
            din, dsoft, ddir, new = {}, {}, {}, merge(x[3] for x in rs)
            for x in rs: din.update(x[0]); dsoft.update(x[1]); ddir.update(x[2])
            IN.update(din); SOFT.update(dsoft); DIR.update(ddir)
            dlo = {}
            for h, m in new.items(): LO[h] = dlo[h] = LO.get(h, 0) | m
            if not din and not dsoft and not ddir and not dlo: break
        ask('set_need', IN, SOFT)
        say('IN and LO settled after %d rounds' % rnd)
        # 2b: what travels in processor registers: the result most callers read, and the needs that most callers have just
        # computed (one whose value already stands in the context, as the many registers one library routine saves, stays there)
        ARGS, RET, KIND = {}, {}, {}
        rounds = 1
        if 'args' not in OPT:
            rounds = 4
            back = collections.defaultdict(collections.Counter)
            for r in ask('r_backs'):
                for f, c in r.items(): back[f].update(c)
            votes, can = collections.defaultdict(collections.Counter), collections.defaultdict(int)
            for f in graph:
                if f in again: continue
                votes[top(f)].update(back.get(f, {})); can[top(f)] |= LO.get(f, 0) & EFF.get(f, 0)
            for f in graph:
                if f in again: continue
                v, h = votes[top(f)], can[top(f)]
                k = max(RKIND, key=lambda k: (h >> k & 1, v[k], -k))
                KIND[f] = RKIND[k]
                if LO.get(f, 0) & EFF.get(f, 0) & B(k): RET[f] = B(k)
                ARGS[f] = 0
        for rnd2 in range(rounds):
            ask('set_args', ARGS, RET, KIND, direct)
            ask('reset_clob')
            # 3: CLOB
            CLOB, delta, rnd = {}, {}, 0
            while True:
                delta = merge(ask('r_clob', delta, rnd == 0)); rnd += 1
                if not delta: break
                CLOB.update(delta)
            if rnd2 + 1 == rounds: break
            calls, fresh = collections.Counter(), collections.defaultdict(collections.Counter)
            for r in ask('r_fresh'):
                for f, (n, c) in r.items(): calls[f] += n; fresh[f].update(c)
            new = {f: 0 if f in again else sum(B(q) for q in order_args(sum(B(q) for q, n in fresh[f].items() if n * 2 >= calls[f]))) for f in graph}
            same = sum(1 for f in graph if new[f] == ARGS.get(f, 0))
            ARGS = {f: m for f, m in new.items() if f not in again}
            say('round %d: %d functions take %.2f values in registers on average, %d calls %.2f; %d functions hand one back that way (%d a float, %d a vector); %d as before' % (
                rnd2, sum(1 for m in ARGS.values() if m), sum(m.bit_count() for m in ARGS.values()) / max(1, sum(1 for m in ARGS.values() if m)), sum(calls.values()),
                sum(calls[f] * m.bit_count() for f, m in ARGS.items()) / max(1, sum(calls.values())), len(RET), sum(1 for m in RET.values() if m == B(FPR + 1)), sum(1 for m in RET.values() if m == B(VR + 2)), same))
        say('stale slots settled after %d rounds' % rnd)
        # A function that returns an argument it got ("return this") does not change that register, so by the rules above it
        # hands nothing back: a caller that knows the function keeps its own copy. One that calls through a pointer reads the
        # context slot, and that may have been used for the arguments of a call in between: here the function has to store it.
        used = {f: CLOB.get(f, 0) for f in byptr}      # slots changed here or in a function that jumped here
        q = collections.deque(sorted(byptr))
        while q:
            f = q.popleft()
            for x in graph.get(f, ((), ()))[1]:
                if x in used and used[f] & ~used[x]: used[x] |= used[f]; q.append(x)
        more = {f: ABI_RET & ~EFF.get(f, 0) & used[f] for f in sorted(byptr)}
        more = {f: m for f, m in more.items() if m}
        if not more: break
        say('%d functions that can be reached through a pointer give back an argument whose slot they used otherwise: %s' % (len(more), ' '.join(f[3:] for f in list(more)[:30])))
        for f, m in more.items(): EFF[f] = EFF.get(f, 0) | m
        ask('set_eff', EFF)
        dlo, first = {f: LO.get(f, 0) for f in more}, False
    nm = lambda m: ' '.join(loc(k)[1:] for k in bits(m))
    if os.environ.get('IPRA_LEFT'):
        import pickle
        lo = collections.defaultdict(list)
        for r in ask('r_leftovers'):
            for f, v in r.items(): lo[f] += v
        pickle.dump({'left': dict(lo), 'pieces': pieces}, open(os.environ['IPRA_LEFT'], 'wb'))
    say('   live after calls through pointers: ' + nm(LO.get('ps3_indirect_call', 0)))
    rs = ask('r_emit', a.out, again, chain, a.poison)
    tot, lines, nf = [0, 0, 0, 0, 0, 0, 0], 0, 0
    for r in rs:
        for ci, k, ln, s in r:
            nf += k; lines += ln; tot = [x + y for x, y in zip(tot, s)]
    say('%d functions written (%d lines of Rust); %d calls and jumps carry %.2f registers in and %.2f back on average; %d dead statements left out; a return stores %.2f; %d functions can return a jump; %d have a loop with several entries' % (
        nf, lines, tot[2], tot[0] / max(1, tot[2]), tot[1] / max(1, tot[2]), tot[3], tot[5] / max(1, tot[6]), len(again), tot[4]))
    if 'args' not in OPT: SV.update(x for x in groups if L.rf(x) not in again)
    for c, p in ws: c.send(None)
    import pickle
    pickle.dump({'DEF': DEF, 'IN': IN, 'SOFT': SOFT, 'DIR': DIR, 'LO': LO, 'EFF': EFF, 'CLOB': CLOB, 'source': SRC, 'groups': groups, 'graph': graph}, open(os.path.join(a.out, 'ipra.pkl'), 'wb'))
    return groups, table, crates


def scc(gr):
    """strongly connected components (iterative Tarjan): node -> component number"""
    idx, low, on, st, comp = {}, {}, set(), [], {}
    n = c = 0
    for r in gr:
        if r in idx: continue
        idx[r] = low[r] = n; n += 1; st.append(r); on.add(r)
        work = [(r, iter(gr[r]))]
        while work:
            v, it = work[-1]
            for w in it:
                if w not in gr: continue
                if w not in idx:
                    idx[w] = low[w] = n; n += 1; st.append(w); on.add(w)
                    work.append((w, iter(gr[w]))); break
                if w in on: low[v] = min(low[v], idx[w])
            else:
                work.pop()
                if work: low[work[-1][0]] = min(low[work[-1][0]], low[v])
                if low[v] == idx[v]:
                    while True:
                        w = st.pop(); on.discard(w); comp[w] = c
                        if w == v: break
                    c += 1
    return comp


def _set_eff(self, eff):
    self.EFF = eff
    return None


Worker.set_eff = _set_eff
