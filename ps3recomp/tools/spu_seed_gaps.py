#!/usr/bin/env python3
# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Entry points for the code find_spu_functions does not reach.

find_spu_functions seeds a function at every address something branches to.
Code that is only ever entered through a pointer -- a handler table built at
run time, a callback, a virtual call -- has no branch to it, so the bytes sit
in a gap between detected functions and are never lifted. At run time the SPU
then reaches an address with no lifted function, and the runtime either
interprets from there (many times slower) or ends the task.

This prints, for one SPU ELF, the addresses that start a run of real
instructions inside those gaps: the first instruction after the gap's padding,
and the first one after every return or unconditional branch inside it. Pass
the list to spu_lifter.py --extra-funcs (which lets a seed in a gap run to the
next function start).

    python spu_seed_gaps.py image.elf            -> 0x16318,0x16960,...
    python spu_seed_gaps.py image.elf --report   -> one line per gap
"""
import argparse
import sys

from find_spu_functions import detect_functions, parse_elf, text_image
from spu_lifter import disassemble_spu

PAD = {"nop", "lnop", "stop", "stopd"}
END = {"bi", "br", "bra", "iret"}          # control leaves and does not come back


def seeds_of(elf_path, min_run=4):
    buf = open(elf_path, "rb").read()
    import io, contextlib
    with contextlib.redirect_stdout(io.StringIO()):
        funcs, (_, base, size) = detect_functions(buf, verbose=False)
    code, va = text_image(buf, parse_elf(buf)["phs"])
    insns = {i.addr: i for i in disassemble_spu(code, base)}
    end = base + len(code)

    def real(a):
        i = insns.get(a)
        if i is None or i.mnemonic.startswith(".") or i.mnemonic in PAD:
            return False
        w = int.from_bytes(code[a - base:a - base + 4], "big")
        return w != 0

    gaps, cur = [], base
    for s, e in sorted(funcs):
        if s > cur:
            gaps.append((cur, s))
        cur = max(cur, e)
    if cur < end:
        gaps.append((cur, end))

    out, report = [], []
    for g0, g1 in gaps:
        a, want, found = g0, True, []
        while a < g1:
            if want and real(a):
                run = 0
                while a + 4 * run < g1 and real(a + 4 * run) and run < min_run:
                    run += 1
                # a run of real instructions, or a short one that ends in a branch
                last = insns.get(a + 4 * (run - 1)) if run else None
                if run >= min_run or (run >= 1 and last is not None and last.mnemonic in END):
                    found.append(a)
                    want = False
            i = insns.get(a)
            if i is not None and i.mnemonic in END:
                want = True
            elif i is None or i.mnemonic.startswith("."):
                want = True                       # data inside the gap: start over after it
            a += 4
        if found:
            report.append((g0, g1, found))
            out += found
    return out, report, len(funcs)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("elf")
    ap.add_argument("--report", action="store_true")
    args = ap.parse_args()
    out, report, n = seeds_of(args.elf)
    if args.report:
        for g0, g1, found in report:
            print(f"gap 0x{g0:05X}..0x{g1:05X} ({g1 - g0} bytes): " + " ".join(f"0x{a:X}" for a in found))
        print(f"{len(out)} seed(s) in {len(report)} gap(s); {n} function(s) were detected", file=sys.stderr)
    else:
        print(",".join(f"0x{a:X}" for a in out))


if __name__ == "__main__":
    main()
