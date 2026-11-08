"""Checks the tester's own bookkeeping: which states count as compared,
that a test that compares nothing fails, that a known difference allows
exactly what its entry says, which NaNs in memory compare equal, which
lifter warnings fail a run, that objects are rebuilt when a header they
include changes, that the flag-passing edge cases catch lifter bugs planted
in them, that the overrides suite catches bugs planted in hand-written
functions, and the static checks of assumptions.py.

    cd tools && .venv/bin/python -m recomp.tests.selfcheck [--game DIR] [-j N]

Runs a few tests with known outcomes through the real harness and driver.
"""

from __future__ import annotations

import argparse
import contextlib
import copy
import gc
import multiprocessing
import os
import random
import re
import struct
import sys
import time
from collections import defaultdict
from concurrent.futures import ProcessPoolExecutor
from unittest import mock

import iced_x86 as ix

from ..cfg import Program, RecompileError
from ..emit import analyze_flags
from ..lift import FLAGS, FunctionLifter
from . import harness, heavy, known, templates as T
from .assumptions import Checker, Precision, flag_lifters
from .gen_edge import Edge
from .harness import (CODE_BASE, DATA, EBX, OPT_COVER, OPT_FUNC, OPT_NAN_MEM, OPT_X87, RUST_DRIVER, Build, Snippet, StateGen, Test,
                      check_warnings, default_build_dir, hb, link_variants)
from .known import FP_RANGE, M1, MEM, STATUS, Allow, InitialBytes, Known, Ran, Range, tols
from .report import compared_nothing, parse, parse_fills
from .values import dbits

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))


def first_states_hit_code(n: int):
    """ebx points at the (read-only) code in the first `n` states, into the
    data region after that."""
    count = [0]

    def f(rng, st):
        st.regs[EBX] = CODE_BASE if count[0] < n else DATA + 0x100
        count[0] += 1

    return f


def shld_test(allow: Allow | None) -> Test:
    """16-bit shld is not translated: the lifted code traps."""
    t = Test(T.t_plain(["shld ax, bx, 3"]), "self", "status", f"shld r16 {'with' if allow else 'without'} a trap "
             "allowed", StateGen(), nstates=4)
    t.known = Known("", "", allow, 0) if allow else None
    return t


def x87_fixed(rc: int, values: list[float]):
    """x87 stack holding `values` (ST(0) first), rounding control rc."""
    def f(rng, st):
        regs = [dbits(v) for v in values] + [0] * (8 - len(values))
        tag = 0xFFFF & ~((1 << 2 * len(values)) - 1)
        st.x87 = (0x027F | rc << 10, 0, tag, regs)
    return f


def x87_test(code: list[str], desc: str, rc: int, values: list[float], allow: Allow | None) -> Test:
    t = Test(T.t_plain(code), "self", "x87", desc, StateGen(x87=x87_fixed(rc, values)), opts=OPT_X87, nstates=4)
    t.known = Known("", "", allow, 0) if allow else None
    return t


# The game address that copied_test's code stands for.
COPIED = 0x00400000


def copied_test(code: list[str], desc: str, allow: Allow) -> Test:
    """`code` as a copy of a game function at COPIED, whose blocks Unicorn's
    runs record (known.Ran), on an x87 stack rounding down."""
    t = x87_test(code, desc, 1, [0.1], allow)
    t.snip.copy_of = (COPIED, 0, 0x100)
    t.opts |= OPT_COVER
    return t


def initial_byte_cases():
    """A conditional allowance cannot escape its exact original input."""
    short = b"$DROPLINK1choice=target>~\0"
    longer = short[:-1] + b"a longer initialized tail\0"
    pointer = DATA + 0x800
    stack_slot = harness.ESP0 - T.ESP_SHIFT + 4
    cases = []
    for desc, text, condition, ran, stack_pointer, accepted in (
        ("short malformed label, initial bytes and path match", short,
         InitialBytes("ebx", short), Ran((COPIED,)), pointer, True),
        ("longer label, the NUL must match too", longer,
         InitialBytes("ebx", short), Ran((COPIED,)), pointer, False),
        ("short label, the required path did not run", short,
         InitialBytes("ebx", short), Ran((COPIED,), (COPIED,)), pointer, False),
        ("short label through an initial stack pointer", short,
         InitialBytes(("esp", 4 - T.ESP_SHIFT), short), Ran((COPIED,)), pointer, True),
        ("short label through a pointer plus offset", short,
         InitialBytes("ebx", short[2:], 2), Ran((COPIED,)), pointer, True),
        ("an unmapped initial pointer cannot match", short,
         InitialBytes(("esp", 4 - T.ESP_SHIFT), short), Ran((COPIED,)), 0, False),
    ):
        # Both runs overwrite the input. The condition must use its initial
        # bytes, and its stack pointer must be captured before this store.
        code = ["mov byte ptr [ebx], 0", f"mov dword ptr [{stack_slot:#x}], 0",
                f"fst dword ptr [{hb(M1)}]"]
        allow = Allow(ranges=(Range(None, M1, 4),), when=(ran,), initial=(condition,))
        t = copied_test(code, desc, allow)

        def inputs(rng, st, text=text, stack_pointer=stack_pointer):
            st.regs[EBX] = pointer
            st.write(pointer, text)
            st.write(stack_slot, struct.pack("<I", stack_pointer))

        t.gen.cons.append(inputs)
        cases.append((t, (0, 0 if accepted else 4, 0, 0, 0, 4 if accepted else 0), False))
    return cases


def known_fill_cases():
    short = b"$DROPLINK1choice=target>~\0"
    pointer = DATA + 0x800
    cases = []
    for desc, text, ran, extra, enabled, failing, classified in (
        ("exact conditional fill", short, Ran((COPIED,)), (), True, 0, 4),
        ("longer fill input stays strict", short[:-1] + b"long initialized tail\0", Ran((COPIED,)), (), True, 4, 0),
        ("wrong fill path stays strict", short, Ran((COPIED,), (COPIED,)), (), True, 4, 0),
        ("unlisted fill memory stays strict", short, Ran((COPIED,)),
         (f"mov dword ptr [{M1+4:#x}], eax",), True, 4, 0),
        ("unlisted fill register stays strict", short, Ran((COPIED,)),
         ("mov edx, eax",), True, 4, 0),
        ("an existing allowance does not opt in to fill", short, Ran((COPIED,)), (), False, 4, 0),
    ):
        code = ["mov byte ptr [ebx], 0", f"mov eax, dword ptr [{DATA+0xe000:#x}]", "add eax, 1",
                f"mov dword ptr [{M1:#x}], eax", *extra, "xor eax, eax"]
        t = Test(T.t_plain(code), "overrides", "known-fill-selfcheck", desc, StateGen(),
                 opts=OPT_COVER, nstates=4)
        t.snip.copy_of = (COPIED, 0, 0x100)
        t.known = Known("", "", Allow(ranges=(Range(None, M1, 4),), when=(ran,),
                        initial=(InitialBytes("ebx", short),), known_fill=enabled), 0)

        def inputs(rng, st, text=text):
            st.regs[EBX] = pointer
            st.write(pointer, text)

        t.gen.cons.append(inputs)
        cases.append((t, failing, classified))
    return cases


def nan_test(code: list[str], desc: str, nan_mem: bool) -> Test:
    """A signalling NaN loaded with fld m32: the x87 (and the lifted code)
    quiets it, QEMU keeps it signalling, also when it stores it again (as in
    game block 100496ee)."""
    def f(rng, st):
        st.write(M1 + 32, (0x7F800010).to_bytes(4, "little"))
    return Test(T.t_plain([f"fld dword ptr [{hb(M1 + 32)}]"] + code), "self",
                "nan", desc,
                StateGen([f], x87=x87_fixed(0, [])), opts=OPT_X87 | (OPT_NAN_MEM if nan_mem else 0), nstates=4)


def bad_return_test() -> Test:
    """A function that returns past its return address, into the wrapper's
    next instruction; the lifted code returns structurally."""
    callee = Snippet(["skip_ret:", "add dword ptr [esp], 5", "ret"], name="skip_ret")
    snip = Snippet(["popfd"] + T.save_esp(True) + ["call skip_ret", "R_skip_ret:", "mov eax, 1"] + T.restore_esp(True)
                   + ["ret"])
    snip.deps = [callee]
    return Test(snip, "self", "return", "function returns past its return address", StateGen(), opts=OPT_FUNC,
                nstates=4, ret_label="R_skip_ret")


def endless(entry: int) -> str:
    """A lifted function that never returns, as a lifter bug could produce."""
    return f"void dt_{entry:08x}(rc::Cpu&) {{\n    for (;;) asm volatile(\"\");\n}}\n"


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m recomp.tests.selfcheck", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", default=os.environ.get("CIV3_DIR", os.path.join(ROOT, "game_gog")),
                    help="Civ3 Complete install (contains Conquests/), whose overrides are checked")
    ap.add_argument("-j", "--jobs", type=int, default=heavy.jobs())
    ap.add_argument("--long", action="store_true", help="allow tracing or measured rounds estimated over 20 minutes")
    args = ap.parse_args(argv)
    harness.check_tracing(args.long)
    # The machine's lock for heavy work (heavy.py), for the whole check.
    heavy.acquire(f"recomp.tests.selfcheck in {ROOT}")
    store = ["mov dword ptr [ebx], eax"]
    code = [f"mov dword ptr [{CODE_BASE:#x}], eax"]
    fst = [f"fst dword ptr [{hb(M1)}]"]
    tiny = struct.unpack("<d", (0x00000078F0A508DE).to_bytes(8, "little"))[0]
    # (test, expected (passed, failed, trapped, inconclusive, unicorn-wrong, known), expected compared_nothing
    # [, text in every failing-state line])
    cases = [
        # 0.1 + 0.2 and float(0.1) round up to nearest: rounded down, they are one ulp lower.
        (x87_test(["fadd st, st(1)"], "fadd rounding down, 1 ulp allowed", 1, [0.1, 0.2],
                  Allow(st=tols([0], "ulps", 1))), (0, 0, 0, 0, 0, 4), False),
        (x87_test(["fadd st, st(1)"], "fadd rounding down, 0 ulps allowed", 1, [0.1, 0.2],
                  Allow(st=tols([0], "ulps", 0))), (0, 4, 0, 0, 0, 0), False),
        (x87_test(["fadd st, st(1)"], "fadd rounding down, ST(1) allowed", 1, [0.1, 0.2],
                  Allow(st=tols([1], "ulps", 1))), (0, 4, 0, 0, 0, 0), False),
        (x87_test(["fadd st, st(1)"], "fadd rounding down, memory allowed", 1, [0.1, 0.2], Allow(MEM)),
         (0, 4, 0, 0, 0, 0), False),
        # 1e300 * 1e300 overflows a double, not an x87 register.
        (x87_test(["fmul st, st(1)"], "fmul beyond the double range, range allowed", 0, [1e300, 1e300],
                  Allow(st=tols([0], "range"))), (0, 0, 0, 0, 0, 4), False),
        (x87_test(["fmul st, st(1)"], "fmul beyond the double range, 1 ulp allowed", 0, [1e300, 1e300],
                  Allow(st=tols([0], "ulps", 1))), (0, 4, 0, 0, 0, 0), False),
        (x87_test(["fldpi"], "fldpi, rounded to nearest", 0, [], Allow(st=tols([0], "nearest"))),
         (0, 0, 0, 0, 0, 4), False),
        (x87_test(["fldpi"], "fldpi, no allowance", 0, [], None), (0, 4, 0, 0, 0, 0), False),
        (x87_test(["fldpi", f"fstp qword ptr [{hb(M1)}]"], "fldpi stored as a double", 0, [], None),
         (4, 0, 0, 0, 0, 0), False),
        (x87_test(fst, "fst m32 rounding down, 1 ulp allowed", 1, [0.1], Allow(mem=((M1, 1),))),
         (0, 0, 0, 0, 0, 4), False),
        (x87_test(fst, "fst m32 rounding down, 0 ulps allowed", 1, [0.1], Allow(mem=((M1, 0),))),
         (0, 4, 0, 0, 0, 0), False),
        (x87_test(fst, "fst m32 rounding down, another address allowed", 1, [0.1], Allow(mem=((M1 + 4, 1),))),
         (0, 4, 0, 0, 0, 0), False),
        # float(0.1) rounded down, and its bits in eax.
        (x87_test(fst + [f"mov eax, dword ptr [{hb(M1)}]"], "fst m32 rounding down, eax and the float allowed", 1,
                  [0.1], Allow(regs=("eax",), ranges=(Range(None, M1, 4),))), (0, 0, 0, 0, 0, 4), False),
        (x87_test(fst + [f"mov eax, dword ptr [{hb(M1)}]"], "fst m32 rounding down, another register allowed", 1,
                  [0.1], Allow(regs=("ebx",), ranges=(Range(None, M1, 4),))), (0, 4, 0, 0, 0, 0), False),
        (x87_test(fst + [f"mov eax, dword ptr [{hb(M1)}]"], "fst m32 rounding down, another range allowed", 1,
                  [0.1], Allow(regs=("eax",), ranges=(Range(None, M1 + 4, 4),))), (0, 4, 0, 0, 0, 0), False),
        (copied_test(fst, "fst m32 rounding down, in states that ran the copy",
                     Allow(ranges=(Range(None, M1, 4),), when=(Ran((COPIED,)),))), (0, 0, 0, 0, 0, 4), False),
        (copied_test(fst, "fst m32 rounding down, in states that did not run the copy",
                     Allow(ranges=(Range(None, M1, 4),), when=(Ran((COPIED,), (COPIED,)),))), (0, 4, 0, 0, 0, 0),
         False),
        (nan_test([f"fstp dword ptr [{hb(M1 + 9)}]"], "NaN stored with fstp m32 without the NaN rule", False),
         (0, 4, 0, 0, 0, 0), False),
        (nan_test([f"fstp dword ptr [{hb(M1 + 9)}]"], "NaN stored with fstp m32 (unaligned)", True),
         (4, 0, 0, 0, 0, 0), False),
        (nan_test([f"fstp qword ptr [{hb(M1 + 9)}]"], "NaN stored with fstp m64 (unaligned)", True),
         (4, 0, 0, 0, 0, 0), False),
        (nan_test([f"fstp dword ptr [{hb(M1 + 8)}]", f"mov eax, dword ptr [{hb(M1 + 8)}]",
                    f"mov dword ptr [{hb(M1 + 16)}], eax"], "NaN copied with an integer store", True),
         (0, 4, 0, 0, 0, 0), False, f"[{M1 + 16:x}]="),
        (nan_test([f"fstp dword ptr [{hb(M1 + 8)}]", f"mov byte ptr [{hb(M1 + 11)}], 0x7f"],
                   "NaN stored with fstp m32, then partly overwritten", True), (0, 4, 0, 0, 0, 0), False),
        # A subnormal product (from a game block): the x87 rounds it to 53
        # bits and then, in fstp, to a subnormal, one step from the double.
        (x87_test(["fmul st, st(1)", f"fstp qword ptr [{hb(M1 + 4)}]"], "subnormal stored, range allowed", 0,
                  [tiny, -2138.5817228179785], Allow(FP_RANGE)), (0, 0, 0, 0, 0, 4), False),
        (x87_test(["fmul st, st(1)", f"fstp qword ptr [{hb(M1 + 4)}]"], "subnormal stored, no allowance", 0,
                  [tiny, -2138.5817228179785], None), (0, 4, 0, 0, 0, 0), False),
        (shld_test(Allow(STATUS)), (0, 0, 0, 0, 0, 4), False),
        (shld_test(None), (0, 4, 0, 0, 0, 0), False),
        (Test(T.t_plain(code), "self", "trap", "store into the code, both sides fault", StateGen(), nstates=4),
         (0, 0, 4, 0, 0, 0), True),
        (Test(T.t_plain(code), "self", "trap", "store into the code, a trap is expected", StateGen(), nstates=4,
              traps=True), (0, 0, 4, 0, 0, 0), False),
        (bad_return_test(), (0, 0, 0, 4, 0, 0), True),
        (Test(T.t_plain(["2:", "jmp 2b"]), "self", "loop", "endless loop in a function: Unicorn's limit", StateGen(),
              opts=OPT_FUNC, nstates=3), (0, 0, 0, 3, 0, 0), True),
        (Test(T.t_plain(["2:", "jmp 2b"]), "self", "loop", "endless loop in a snippet: Unicorn's limit", StateGen(),
              nstates=3), (0, 3, 0, 0, 0, 0), False, " status=-/timeout "),
        # The lifted code of these two is replaced by endless(): each state
        # costs the lifted side's time limit.
        (Test(T.t_plain(["mov eax, 1"]), "self", "loop", "lifted snippet does not end: its time limit", StateGen(),
              nstates=1), (0, 1, 0, 0, 0, 0), False, " status=timeout/ok"),
        (Test(T.t_plain(["mov eax, 2"]), "self", "loop", "lifted function does not end: its time limit",
              StateGen(), opts=OPT_FUNC, nstates=1), (0, 1, 0, 0, 0, 0), False, " status=timeout/ok"),
        (Test(T.t_plain(store), "self", "reserve", "reserve states run until one is compared",
              StateGen([first_states_hit_code(6)]), nstates=4, reserve=8), (1, 0, 6, 0, 0, 0), False),
        (Test(T.t_plain(store), "self", "reserve", "reserve states do not run after a compared state",
              StateGen([first_states_hit_code(0)]), nstates=4, reserve=8), (4, 0, 0, 0, 0, 0), False),
        (Test(T.t_plain(["mov eax, dword ptr [0xfffffffe]"]), "self", "wrap", "load that wraps around 4 GiB",
              StateGen(), nstates=4), (4, 0, 0, 0, 0, 0), False),
        # driver.cpp's kGdt + kSelCs: Unicorn's user code segment descriptor.
        (Test(T.t_plain(["mov dword ptr [0x3fffe020], eax"]), "self", "system pages",
              "store into the descriptors Unicorn enters the snippets with", StateGen(), nstates=4),
         (4, 0, 0, 0, 0, 0), False),
    ]
    cases += initial_byte_cases()
    tests = [c[0] for c in cases]
    for k, t in enumerate(tests):
        t.tid = k
    snippets = list(dict.fromkeys(s for t in tests for s in [t.snip] + t.snip.deps))
    game = args.game
    b = Build(ROOT, default_build_dir(ROOT, "difftest-selfcheck"), args.jobs)
    b.long_ok = args.long
    code_bin = b.assemble(snippets)
    funcs = b.lift(code_bin, snippets)
    for t in tests:
        if t.desc.startswith("lifted "):
            funcs[t.snip.entry] = endless(t.snip.entry)
    exe = b.compile(code_bin, funcs)
    b.fresh = True
    fresh = b.run(exe, tests, 4, 1)
    b.fresh = False
    out = b.run(exe, tests, 4, 1)
    fails, _, _, res = parse(out)
    bad = 0
    for t, want, none, *texts in cases:
        got = res.get(t.tid)
        ok = got == want and compared_nothing(t, got) == none and all(x in f for x in texts for f in fails[t.tid])
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {t.desc}: {got} (expected {want}, compared nothing: {none})")
    bad += report(out == fresh and b.cached_states == b.run_states and not b.rerun_states,
                  "the same with Unicorn's results from the cache",
                  f"{b.cached_states} of {b.run_states} states from it, {b.rerun_states} of them run again, "
                  f"output {'the same' if out == fresh else 'different'}")
    bad += check_lift_warnings(b) + check_rebuild(b) + check_flag_passing(b) + check_assumptions(b)
    bad += check_fills(b)
    bad += check_known_fills(b)
    bad += check_override_bugs(b, game)
    return 1 if bad else 0


def report(ok: bool, what: str, detail: object = "") -> int:
    print(f"{'ok  ' if ok else 'FAIL'} {what}" + (f": {detail}" if detail != "" else ""))
    return int(not ok)


def check_fills(b: Build) -> int:
    """Reusing the original run must still find fill-dependent outcomes,
    including when a later variant overwrites them or a hashed page differs."""
    path = os.path.join(b.dir, "fill-input.bin")
    with open(path, "wb") as f:
        f.write(bytes(range(256)) * 33)

    def inputs(rng, st):
        st.write(DATA + 3, rng.randbytes(0x2100))
        st.write_zeros(DATA + 0x3003, 0x2100)
        st.write_file(DATA + 0x6003, path)

    def case(desc, code, **kw):
        return Test(T.t_plain(code), "overrides", "fill-selfcheck", desc, StateGen([inputs]), nstates=4, **kw)

    cases = [
        (case("written inputs, full and partial pages", [f"mov eax, dword ptr [{DATA + 0x1000:#x}]",
                                                      f"add eax, dword ptr [{DATA + 0x4000:#x}]",
                                                      f"add eax, dword ptr [{DATA + 0x7000:#x}]"]), 0),
        (case("unset register result", [f"mov eax, dword ptr [{DATA + 0xe000:#x}]"]), 4),
        (case("computed unset memory", [f"mov eax, dword ptr [{DATA + 0xe000:#x}]", "add eax, 1",
                                       f"mov dword ptr [{DATA + 0xf000:#x}], eax", "xor eax, eax"]), 4),
        (case("copied padding", [f"mov eax, dword ptr [{DATA + 0xe000:#x}]",
                                 f"mov dword ptr [{DATA + 0xf000:#x}], eax", "xor eax, eax"]), 0),
        (case("masked register", [f"mov eax, dword ptr [{DATA + 0xe000:#x}]"], gpr_masks={harness.EAX: 0}), 0),
        (case("dead frame", [f"mov eax, dword ptr [{DATA + 0xe000:#x}]", "mov dword ptr [esp-8], eax",
                             "xor eax, eax"], dead=(harness.STACK, harness.ESP0)), 0),
    ]
    original = Snippet(["fill_original:", f"mov eax, dword ptr [{DATA + 0xe000:#x}]", "ret"], name="fill_original")
    replacement = Snippet(["fill_replacement:", "mov eax, 7", "ret"], name="fill_replacement")
    slot = harness.SLOT_CALL
    first = case("first variant reads unset bytes", [f"mov dword ptr [{slot:#x}], offset fill_original",
                                                    f"call dword ptr [{slot:#x}]"])
    first.snip.deps = [original, replacement]
    later = Test(first.snip, "self", "fill-selfcheck", "later variant replaces the result", first.gen,
                 variant_of=first, redirect=((original, replacement),))
    cases.append((first, 4))
    dense = Snippet(["fill_dense:", "cld", f"mov edi, {DATA + 0x9000:#x}", "mov ecx, 0x800", "mov eax, 7",
                     "rep stosd", "ret"], name="fill_dense")
    changed = Snippet(["fill_changed:"] + dense.lines[1:-1] + [f"mov dword ptr [{DATA + 0xaffc:#x}], 8", "ret"],
                      name="fill_changed")
    hashed = case("dense page restored before a differing variant", [f"mov dword ptr [{slot:#x}], offset fill_dense",
                                                                    f"call dword ptr [{slot:#x}]"],
                  dead=(harness.STACK, harness.ESP0))
    hashed.snip.deps = [dense, changed]
    different = Test(hashed.snip, "self", "fill-selfcheck", "last word of hashed page differs", hashed.gen,
                     variant_of=hashed, redirect=((dense, changed),))
    cases.append((hashed, 0))
    tests = link_variants([t for t, _ in cases] + [later, different])
    for k, t in enumerate(tests):
        t.tid = k
    snippets = list(dict.fromkeys(s for t in tests for s in [t.snip] + t.snip.deps))
    funcs = b.lift(b.assemble(snippets), snippets)
    exe = b.compile(b.code, funcs)
    bad = 0
    with mock.patch.object(b, "fill_check", True):
        for fresh in (True, False):
            b.fresh = fresh
            out = b.run(exe, tests, 4, 1)
            counts = {int(v[1], 16): [int(x, 16) for x in v[2:]]
                      for line in out if (v := line.split())[0] == "W"}
            for t, failures in cases:
                got = counts[t.tid]
                bad += report(got[:2] == [4, failures], f"fill check, {t.desc}, fresh={fresh}", got)
            _, _, _, res = parse(out)
            bad += report(res[different.tid][1] == 4 and b.rerun_states == (4 if fresh else 0),
                          f"a differing hashed page reruns Unicorn, fresh={fresh}",
                          (res[different.tid], b.rerun_states))
    return bad


def check_known_fills(b: Build) -> int:
    cases = known_fill_cases()
    tests = link_variants([case[0] for case in cases])
    for index, test in enumerate(tests):
        test.tid = index
    snippets = [test.snip for test in tests]
    functions = b.lift(b.assemble(snippets), snippets)
    executable = b.compile(b.code, functions)
    bad = 0
    with mock.patch.object(b, "fill_check", True):
        for fresh in (True, False):
            b.fresh = fresh
            output = b.run(executable, tests, 4, 1)
            _, counts = parse_fills(output)
            for test, failing, classified in cases:
                got = counts[test.tid]
                bad += report(got[1] == failing and got[4] == classified,
                              f"{test.desc} ({'fresh' if fresh else 'cached'})", got)
    return bad


def check_lift_warnings(b: Build) -> int:
    """Flags read after div and lift errors a known difference allows are
    expected; other lift errors fail the run, and flags read after an
    indirect call are a recompiler error."""
    cases = [
        ("flags read after div", T.t_setcc(["div ebx"], {"cf", "pf", "zf", "sf", "of"})[0], None, True),
        ("shld r16, its trap allowed", T.t_plain(["shld ax, bx, 3"]), Known("", "", Allow(STATUS), 0), True),
        ("shld r16, no allowance", T.t_plain(["shld ax, bx, 3"]), None, False),
    ]
    bad = 0
    snip = T.t_plain(["call ebx", "sete al"])
    try:
        b.lift(b.assemble([snip]), [snip])
        bad += report(False, "flags read after an indirect call", "lifted without a recompiler error")
    except RecompileError as e:
        bad += report(True, "flags read after an indirect call", e)
    for what, snip, kn, ok in cases:
        t = Test(snip, "self", "warnings", what, StateGen())
        t.known = kn
        b.lift(b.assemble([snip]), [snip])
        expected, unexpected = check_warnings(b.prog, b.lift_warnings, [t])
        bad += report(bool(expected) and not unexpected if ok else bool(unexpected), f"lifter warnings, {what}",
                      f"expected {dict(expected)}, unexpected {[w for w, _ in unexpected]}")
    return bad


def check_rebuild(b: Build) -> int:
    """An object is rebuilt when a header it includes (not only its source)
    changes, or its flags do."""
    d = os.path.join(b.dir, "rebuild")
    os.makedirs(d, exist_ok=True)
    hdr, src = os.path.join(d, "selfcheck.h"), os.path.join(d, "selfcheck.cpp")
    with open(hdr, "w") as f:
        f.write("inline int selfcheck_value() { return 1; }\n")
    with open(src, "w") as f:
        f.write('#include "selfcheck.h"\nint selfcheck() { return selfcheck_value(); }\n')
    flags = ["-std=c++20", "-I", d]
    steps = [b.compile_object(src, flags)[1], b.compile_object(src, flags)[1]]
    later = time.time() + 10
    os.utime(hdr, (later, later))
    steps += [b.compile_object(src, flags)[1], b.compile_object(src, flags + ["-O1"])[1]]
    return report(steps == [True, False, True, True], "rebuild when an included header or the flags change",
                  f"compiled: {steps} (expected [True, False, True, True])")


def planted_flag_bugs():
    """(name, patch, {group: failing tests expected}) for bugs in passing
    flags between functions."""
    publish = FunctionLifter.publish_entry_flags
    flag_rw = FunctionLifter.flag_rw

    def publish_at_calls_only(self, target, emit=True):
        return publish(self, target, emit) if self.ins.i.flow_control == ix.FlowControl.CALL else ""

    def no_publish_at_conditional_tails(self, target, emit=True):
        # The conditional tail jump is the only caller that asks for the text.
        return publish(self, target, emit) if emit else ""

    def calls_read_no_flags(self, ins):
        rd, wr = flag_rw(self, ins)
        return (set(), set(FLAGS)) if ins.i.flow_control == ix.FlowControl.CALL else (rd, wr)

    def flag_returns_not_through_tails(prog, mod, warnings):
        lifters = analyze_flags(prog, mod, warnings)
        prog.flag_return_funcs.intersection_update(t for fl in lifters.values() for _, t in fl.flag_call_sites())
        return lifters

    return [
        ("tail jumps do not publish entry flags", mock.patch.object(FunctionLifter, "publish_entry_flags",
                                                                    publish_at_calls_only),
         {"flags read at tail-jump target": 32, "flags read on entry by a callee's callee": 4,
          "flags returned through a tail jump": 4}),
        ("conditional tail jumps do not publish entry flags",
         mock.patch.object(FunctionLifter, "publish_entry_flags", no_publish_at_conditional_tails),
         {"flags read at tail-jump target": 28}),
        # All but `call (cmp ; jmp inc-stub) ; jb/jae`: the jump still
        # publishes the CF that inc-stub reads on entry and leaves alone.
        ("flag returns not passed on to tail-jump targets",
         mock.patch.object(harness, "analyze_flags", flag_returns_not_through_tails),
         {"flags returned through a tail jump": 78}),
        # The recompiler also warns: the flags it now takes as undefined
        # after a call are passed into a function that reads them.
        ("entry flags not passed on through calls", mock.patch.object(FunctionLifter, "flag_rw", calls_read_no_flags),
         {"flags read on entry by a callee's callee": 12, "flags read at callee entry": 3}, "passes flag .* after call"),
    ]


def check_flag_passing(b: Build) -> int:
    """The flag-passing edge cases pass, and fail (in the groups and numbers
    of tests expected, with the lifter warnings expected) with each of the
    bugs of planted_flag_bugs, also with Unicorn's results all from the
    cache, which the run without a bug fills."""
    edge = Edge(random.Random(1))
    edge.flag_passing()
    tests = edge.tests
    for k, t in enumerate(tests):
        t.tid = k
    snippets = list(dict.fromkeys(s for t in tests for s in [t.snip] + t.snip.deps))
    code_bin = b.assemble(snippets)
    bad = 0
    for name, patch, want, *warns in [("no bug", contextlib.nullcontext(), {})] + planted_flag_bugs():
        with patch:
            funcs = b.lift(code_bin, snippets)
        _, unexpected = check_warnings(b.prog, b.lift_warnings, tests)
        res = parse(b.run(b.compile(code_bin, funcs), tests, 4, 1))[3]
        got: dict[str, int] = defaultdict(int)
        for t in tests:
            got[t.group] += res[t.tid][1] > 0
        got = {g: n for g, n in got.items() if n}
        warned = all(re.search(warns[0], w) for w, _ in unexpected) and bool(unexpected) if warns else not unexpected
        cached = b.cached_states == b.run_states and not b.rerun_states or name == "no bug"
        bad += report(got == want and warned and cached, f"flag passing, {name}",
                      f"failing tests {got} (expected {want}), unexpected lifter warnings "
                      f"{[w for w, _ in unexpected]}, Unicorn's results of {b.cached_states} of {b.run_states} "
                      f"states from the cache, {b.rerun_states} of them run again")
    return bad


# random_int, with its mask of the limit and its multiplication planted.
RANDOM_INT = """#include "civ3/crt/runtime.h"
#include "civ3/game/random.h"
namespace planted_random_int {{
int32_t draw(rc::Cpu& c, civ3::Random rng, uint32_t limit) {{
	limit &= {mask};
	rc::fpush(c, civ3::direct<civ3::random::step>(c, rng));
	{multiply}
	return static_cast<int32_t>(civ3::direct<civ3::crt::_ftol>(c));
}}
}}
CIV3_NATIVE(thiscall, planted_random_int::draw, random_int);
CIV3_ADAPTER(random_int, planted_random_int::draw);"""

# _ftol, with its conversion and its pop planted.
FTOL = """CIV3_REGISTERS(_ftol) {{
	const auto r = static_cast<uint64_t>({convert});
	{pop}
	c.eax = static_cast<uint32_t>(r);
	c.edx = static_cast<uint32_t>(r >> 32);
}}"""

# map_tile, with the count it compares the index with planted.
MAP_TILE = """#include "civ3/game/map.h"
namespace planted_map_tile {{
civ3::Tile tile(rc::Cpu& c, civ3::Map map, int32_t index) {{
	if (!map.tiles(){sign}) return civ3::dummy_tile(c);
	if (index >= static_cast<int32_t>({count})) return civ3::dummy_tile(c);
	return *map.tiles()[static_cast<uint32_t>(index)];
}}
}}
CIV3_NATIVE(thiscall, planted_map_tile::tile, map_tile);
CIV3_ADAPTER(map_tile, planted_map_tile::tile);"""

# tile_at, with its row stride and half of x planted.
TILE_AT = """#include "civ3/game/map.h"
namespace planted_tile_at {{
civ3::Tile tile_at(rc::Cpu& c, int32_t x_, int32_t y_) {{
	const auto x = static_cast<uint32_t>(x_), y = static_cast<uint32_t>(y_);
	const civ3::Map map = civ3::the_map(c);
	const uint32_t half_width = static_cast<uint32_t>({width});
	const uint32_t index = (half_width * y + ({x})) & 0xFFFF;
	return civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
}}
}}
CIV3_NATIVE(cdecl, planted_tile_at::tile_at, tile_at);
CIV3_ADAPTER(tile_at, planted_tile_at::tile_at);"""



def planted_source(path: str, *changes: tuple[str, str, int]) -> str:
    """The source file at `path` (from civ3/) with a bug planted: each `old`
    text changed to `new` in all of its `count` places, so that the bug is
    the planted function's only difference."""
    full = os.path.join(ROOT, "civ3", path)
    with open(full) as f:
        src = f.read()
    # The planted copy is built elsewhere: the headers next to the file by
    # their full paths.
    here = os.path.dirname(full)
    src = re.sub(r'#include "([^"/]+)"', lambda m: f'#include "{os.path.join(here, m[1])}"'
                 if os.path.exists(os.path.join(here, m[1])) else m[0], src)
    for old, new, count in changes:
        if src.count(old) != count:
            raise RuntimeError(f"civ3/{path} has {src.count(old)} of {old!r}, not {count}")
        src = src.replace(old, new)
    # The copy is compiled elsewhere: headers beside the file by their full
    # path.
    here = os.path.dirname(os.path.join(ROOT, "civ3", path))
    return re.sub(r'^#include "([^/"]+)"', lambda m: f'#include "{os.path.join(here, m[1])}"', src, flags=re.M)


def planted_memory(*changes: tuple[str, str, int]) -> str:
    return planted_source(os.path.join("engine", "memory.cpp"), *changes)


def planted_crt(name: str, *changes: tuple[str, str, int]) -> str:
    return planted_source(os.path.join("crt", name), *changes)


def planted_dcl(*changes: tuple[str, str, int]) -> str:
    return planted_source(os.path.join("dcl", "dcl.cpp"), *changes)


def planted_flc(*changes: tuple[str, str, int]) -> str:
    return planted_source(os.path.join("engine", "flc.cpp"), *changes)


def planted_dataio(*changes: tuple[str, str, int]) -> str:
    return planted_source(os.path.join("engine", "dataio.cpp"), *changes)


def planted_heap(*changes: tuple[str, str, int]) -> str:
    # Its definitions are weak, as civ3/'s are: the stubs of malloc and free
    # (gen_overrides.STUBS), which realloc and operator delete call, take
    # their names.
    return "#define CIV3_DEFINE __attribute__((weak))\n" + planted_source(os.path.join("crt", "heap.cpp"), *changes)


def planted_files(*changes: tuple[str, str, int]) -> str:
    return planted_source(os.path.join("engine", "files.cpp"), *changes)


def planted_pcx(*changes: tuple[str, str, int]) -> str:
    return planted_source(os.path.join("engine", "pcx.cpp"), *changes)


def planted_surface(*changes: tuple[str, str, int]) -> str:
    return planted_source(os.path.join("engine", "surface.cpp"), *changes)


# Hand-written functions with a planted bug each (civ3/include/civ3/override.h).
PLANTED_OVERRIDES = [
    ("strncpy", "pads one byte too few", planted_crt("string.cpp", (
        "void pad(rc::Cpu& c, uint32_t d, uint32_t n) {\n", "void pad(rc::Cpu& c, uint32_t d, uint32_t n) {\n\tif (n) --n;\n",
        1))),
    ("rand", "keeps its state in host memory", """CIV3_HAND_WRITTEN(_getptd);
CIV3_CDECL(rand) {
	static uint32_t state = 1;
	civ3::call(c, civ3__getptd);
	state = state * 214013u + 2531011u;
	return state >> 16 & 0x7FFF;
}"""),
    ("qsort", "compares the pivot with the element, not the element with the pivot", planted_crt("qsort.cpp", (
        "comp, loguy, lo));\n\t\t\t\t\tif (static_cast<int32_t>(left) > 0) break;",
        "comp, lo, loguy));\n\t\t\t\t\tif (static_cast<int32_t>(left) < 0) break;", 1))),
    ("qsort", "compares the parts' sizes as unsigned", planted_crt("qsort.cpp", (
        "if (static_cast<int32_t>(higuy - lo - 1) >= static_cast<int32_t>(hi - loguy)) {",
        "if (higuy - lo - 1 >= hi - loguy) {", 1))),
    ("shortsort", "leaves its argument slot of hi alone", planted_crt(
        "qsort.cpp", ("\trc::wr32(c.mem, c.esp + 8, first);\n", "", 1))),
    ("_lock", "does not free the block another thread's lock made unneeded", """CIV3_RECOMPILED(malloc);
CIV3_RECOMPILED(_amsg_exit);
CIV3_HAND_WRITTEN(_unlock);
CIV3_CDECL(_lock) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.esi);
	c.esi = civ3::globals::_locktable + 4 * A(0);
	if (!rc::rd32(c.mem, c.esi)) {
		civ3::push(c, c.edi);
		c.edi = civ3::call(c, civ3_malloc, {0x18});
		c.ecx = 0x18;
		if (!c.edi) {
			civ3::call(c, civ3__amsg_exit, {0x11});
			c.ecx = 0x11;
		}
		civ3::call(c, civ3__lock, {0x11});
		if (!rc::rd32(c.mem, c.esi)) {
			civ3::call_import(c, civ3::imports::InitializeCriticalSection, {c.edi});
			rc::wr32(c.mem, c.esi, c.edi);
		}
		civ3::call(c, civ3__unlock, {0x11});
		c.ecx = 0x11;
		c.edi = civ3::pop(c);
	}
	const uint32_t r =
		civ3::call_import(c, civ3::imports::EnterCriticalSection, {rc::rd32(c.mem, c.esi)});
	c.esi = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return r;
}"""),
    ("_getptd", "loses the last error", """CIV3_RECOMPILED(calloc);
CIV3_RECOMPILED(_amsg_exit);
CIV3_HAND_WRITTEN(_initptd);
CIV3_CDECL(_getptd) {
	const uint32_t index = rc::rd32(c.mem, civ3::globals::__tlsindex);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = civ3::call_import(c, civ3::imports::GetLastError, {});
	c.esi = civ3::call_import(c, civ3::imports::TlsGetValue, {index});
	if (!c.esi) {
		c.esi = civ3::call(c, civ3_calloc, {1, 0x74});
		c.ecx = 0x74;
		if (c.esi && civ3::call_import(c, civ3::imports::TlsSetValue, {index, c.esi})) {
			civ3::call(c, civ3__initptd, {c.esi});
			c.ecx = c.esi;
			const uint32_t id = civ3::call_import(c, civ3::imports::GetCurrentThreadId, {});
			rc::wr32(c.mem, c.esi + 4, 0xFFFFFFFFu);
			rc::wr32(c.mem, c.esi, id);
		} else {
			civ3::call(c, civ3__amsg_exit, {0x10});
			c.ecx = 0x10;
		}
	}
	// No SetLastError.
	const uint32_t ptd = c.esi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return ptd;
}"""),
    # Game code, whose global the tests give every state (enum:7).
    ("clamp_int", "compares unsigned", planted_source(os.path.join("game", "clamp.cpp"), (
        """const auto value = static_cast<int32_t>(A(0)), low = static_cast<int32_t>(A(1)),
	           high = static_cast<int32_t>(A(2));""", "const uint32_t value = A(0), low = A(1), high = A(2);", 1))),
    ("is_multiplayer", "is true while closing", """CIV3_CDECL(is_multiplayer) {
	const uint32_t s = rc::rd32(c.mem, civ3::globals::multiplayer_state);
	return s == 4 || s == 5 || s == 6;
}"""),
    ("is_multiplayer_host", "is true while joining", """CIV3_CDECL(is_multiplayer_host) {
	const uint32_t s = rc::rd32(c.mem, civ3::globals::multiplayer_state);
	return s == 4 || s == 2 || s == 3;
}"""),
    ("is_single_player", "is false while hosting", """CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_CDECL(is_single_player) {
	const uint32_t s = rc::rd32(c.mem, civ3::globals::multiplayer_state);
	civ3::call(c, civ3_is_multiplayer, {});
	return s != 4 && s != 5 && s != 2;
}"""),
    # The heap's (the heap test).
    ("_nh_malloc", "gives up after the new handler freed something", planted_heap(
        ("if (!A(1) || !civ3::call(c, civ3__callnewh, {size})) return 0;",
         "if (!A(1) || (civ3::call(c, civ3__callnewh, {size}), true)) return 0;", 1))),
    ("operator_new", "asks for no new handler", planted_heap(
        ("civ3__nh_malloc, {size, 1}", "civ3__nh_malloc, {size, 0}", 1))),
    ("free", "frees nothing", planted_heap(
        ("c.eax = block.addr ? civ3::call_import", "c.eax = !block.addr ? civ3::call_import", 1))),
    ("realloc", "leaves the size unrounded", planted_heap(
        ("r = civ3::call_import(c, civ3::imports::HeapReAlloc, {rd(c, g::_crtheap), 0, block, size}",
         "r = civ3::call_import(c, civ3::imports::HeapReAlloc, {rd(c, g::_crtheap), 0, block, A(1)}", 1))),
    ("calloc", "asks for memory that is not zeroed", planted_heap(
        ("heap_zero_memory, size}", "0, size}", 1))),
    ("_msize", "passes HeapSize a flag", planted_heap(
        ("{rd(c, g::_crtheap), 0, A(0)}", "{rd(c, g::_crtheap), 1, A(0)}", 1))),
    ("_heap_init", "keeps another choice", planted_heap(
        ("wr(c, g::__active_heap, chosen);", "wr(c, g::__active_heap, 3);", 1))),
    # The test-only ones (tests/overrides), which the call log catches.
    ("virtual_c8_is_10", "calls the method twice", """CIV3_CDECL(virtual_c8_is_10) {
	const uint32_t r = civ3::call_virtual(c, c.ecx, 0xC8);
	civ3::call_virtual(c, c.ecx, 0xC8);
	return (r & 0xFFFFFF00u) | (r == 10);
}"""),
    ("virtual_c8_is_10", "passes the vtable as this", """CIV3_CDECL(virtual_c8_is_10) {
	const uint32_t vtable = rc::rd32(c.mem, c.ecx);
	const uint32_t r = civ3::call_thiscall(c, rc::rd32(c.mem, vtable + 0xC8), vtable);
	return (r & 0xFFFFFF00u) | (r == 10);
}"""),
    ("dplay_cancel_connect", "swaps the method's arguments", """CIV3_CDECL(dplay_cancel_connect) {
	const uint32_t peer = rc::rd32(c.mem, civ3::globals::dplay_peer);
	return civ3::call_indirect(c, rc::rd32(c.mem, rc::rd32(c.mem, peer) + 0x14), {peer, 1, 0});
}"""),
    ("dplay_cancel_connect", "reads another global", """CIV3_CDECL(dplay_cancel_connect) {
	const uint32_t peer = rc::rd32(c.mem, civ3::globals::dplay_other);
	return civ3::call_indirect(c, rc::rd32(c.mem, rc::rd32(c.mem, peer) + 0x14), {peer, 0, 1});
}"""),
    ("_unlock_fhandle", "leaves the lock of the block's first handle", planted_crt("osfhandle.cpp", (
        "LeaveCriticalSection, {entry(c, fh) + ioinfo_lock}", "LeaveCriticalSection, {rd32(c, block_slot(fh)) + ioinfo_lock}",
        1))),
    ("random_step", "takes the bits from the state before the step", """#include "civ3/game/random.h"
namespace planted_random_step {
double step(rc::Cpu&, civ3::Random rng) {
	const uint32_t old = rng.state();
	rng.state() = old * 0x41C64E6Du + 0x3039u;
	return (old >> 16 & 0x7FFF) * 0x1p-15;
}
}
CIV3_NATIVE(thiscall, planted_random_step::step, random_step);
CIV3_ADAPTER(random_step, planted_random_step::step);"""),
    ("random_int", "multiplies in double precision whatever the precision control", RANDOM_INT.format(
        mask="0xFFFF", multiply="FST(0) = FST(0) * limit;")),
    ("random_int", "uses the limit's high word too", RANDOM_INT.format(
        mask="0xFFFFFFFF", multiply="rc::farith(c, 0, limit, '*', false);")),
    ("_ftol", "rounds to nearest instead of truncating", FTOL.format(
        convert="rc::fist_value<int64_t>(std::nearbyint(FST(0)))", pop="rc::fpop(c);")),
    ("_ftol", "leaves ST(0) on the stack", FTOL.format(convert="rc::fist_trunc<int64_t>(c, FST(0))", pop="")),
    ("map_tile", "reads the tile count as a dword", MAP_TILE.format(sign=" || index < 0",
                                                                    count="rc::rd32(c.mem, map.addr + 0x40)")),
    # The reachable indices are nonnegative and below 65522 (limits.toml),
    # so dropping their sign check or high-word mask changes nothing.
    ("map_tile", "rejects tile zero", MAP_TILE.format(sign=" || index <= 0", count="map.tile_count()")),
    ("tile_at", "does not halve x", TILE_AT.format(width="map.width() >> 1", x="x & 0xFFFF")),
    ("tile_at", "uses the full width as its row stride", TILE_AT.format(
        width="map.width()", x="(x & 0xFFFF) >> 1")),
    # Neighbours cross an edge by a few tiles, never by a whole map's width
    # again: modulo agrees there, but missing x == width does not.
    ("map_wrap_x", "does not wrap the far edge", """#include "civ3/game/map.h"
namespace planted_map_wrap_x {
int32_t wrap_x(rc::Cpu&, civ3::Map map, int32_t x) {
	const int32_t w = map.width();
	if (!(map.wrap_flags() & 1)) return x;
	return x < 0 ? w + x : x > w ? x - w : x;
}
}
CIV3_NATIVE(thiscall, planted_map_wrap_x::wrap_x, map_wrap_x);
CIV3_ADAPTER(map_wrap_x, planted_map_wrap_x::wrap_x);"""),
    ("map_wrap_y", "tests the flag for wrapping x", """#include "civ3/game/map.h"
namespace planted_map_wrap_y {
int32_t wrap_y(rc::Cpu& c, civ3::Map map, int32_t y) {
	const int32_t h = map.height();
	if (!(map.wrap_flags() & 1)) return y;
	c.edx = static_cast<uint32_t>(y);
	if (y < 0) return h + y;
	c.ecx = static_cast<uint32_t>(h);
	return y >= h ? y - h : y;
}
}
CIV3_NATIVE(thiscall, planted_map_wrap_y::wrap_y, map_wrap_y);
CIV3_ADAPTER(map_wrap_y, planted_map_wrap_y::wrap_y);"""),
    ("map_in_bounds", "takes a coordinate on the far edge as in", """#include "civ3/game/map.h"
namespace planted_map_in_bounds {
bool in_bounds(rc::Cpu&, civ3::Map map, int32_t x, int32_t y) {
	return x >= 0 && x <= map.width() && y >= 0 && y < map.height();
}
}
CIV3_NATIVE(thiscall, planted_map_in_bounds::in_bounds, map_in_bounds);
CIV3_ADAPTER(map_in_bounds, planted_map_in_bounds::in_bounds);"""),
    ("arena_alloc", "compares the sizes unsigned", planted_memory(
        ("while (arena.free() < size) {",
         "while (static_cast<uint32_t>(arena.free().get()) < static_cast<uint32_t>(size)) {", 1))),
    ("arena_alloc", "grows a fixed arena", planted_memory(
        ("if (arena.flags() & civ3::Arena::fixed) return 0;", "if (arena.flags() & 0x80) return 0;", 1))),
    ("arena_alloc", "shows the size asked for as the free bytes", planted_memory(
        ("label_bytes, static_cast<uint32_t>(arena.free().get()));", "label_bytes, size);", 1))),
    ("arena_new", "clears object_arena when malloc fails", planted_memory(
        ("if (block) rc::wr32(c.mem, civ3::globals::object_arena, 0);",
         "rc::wr32(c.mem, civ3::globals::object_arena, 0);", 1))),
    ("arena_new", "shows its message with the caption for the text", planted_memory(
        ("abort_with(c, civ3::globals::str_out_of_heap, civ3::globals::str_aborting);",
         "abort_with(c, civ3::globals::str_aborting, civ3::globals::str_out_of_heap);", 1))),
    ("dataio_construct", "leaves the reserved field", planted_dataio(
        ("\tio.reserved() = 0;\n", "", 1))),
    # Not an unsigned compare of the bounds, which no game can tell apart:
    # each of the 136 calls passes the addresses of two fields of its
    # object (a lea from the object's register; 0x005389e9's from the lea
    # at 0x00538983), and the game's memory is below 0x80000000
    # (Civ3Conquests.exe is not large-address aware, characteristics
    # 0x10f; the runtime's dynamic regions end at 0x7f000000), where
    # signed and unsigned compares agree.
    ("dataio_set_block", "leaves the last element's size out of the block's", planted_dataio(
        ("io.size() = static_cast<int32_t>(last - begin + last_size);",
         "io.size() = static_cast<int32_t>(last - begin);", 1))),
    # Save and load pass a bool, 1 and 0 (serialize_game_data, 0x00590030), so testing its
    # whole dword instead of its low byte cannot distinguish their paths.
    ("dataio_serialize", "swaps reading and writing", planted_dataio(
        ("const bool write = static_cast<uint8_t>(A(0)) != 0;",
         "const bool write = static_cast<uint8_t>(A(0)) == 0;", 1))),
    ("dataio_write", "writes the size with the header", planted_dataio(
        ("rc::wr32(c.mem, bytes + 4, static_cast<uint32_t>(io.size().get()));",
         "rc::wr32(c.mem, bytes + 4, static_cast<uint32_t>(io.size().get()) + DataIO::header);", 1))),
    ("dataio_read", "compares the FOURCCs' low bytes", planted_dataio(
        ("if (io.fourcc() != rc::rd32(c.mem, bytes)) {",
         "if ((io.fourcc() & 0xFF) != (rc::rd32(c.mem, bytes) & 0xFF)) {", 1))),
    ("dataio_read", "copies a byte past the block from a longer record", planted_dataio(
        ("recorded <= size ? recorded : size", "recorded <= size + 1 ? recorded : size", 1))),
    ("dataio_read", "returns the bytes it copied", planted_dataio(
        ("return static_cast<uint32_t>(recorded) + DataIO::header;",
         "return static_cast<uint32_t>(recorded <= size ? recorded : size) + DataIO::header;", 1))),
    ("dataio_read", "copies as memmove does over an overlapping block", planted_dataio(
        ("\tciv3::copy_forward(c, block, bytes + DataIO::header,",
         "\tstd::memmove(c.mem + block, c.mem + bytes + DataIO::header,", 1))),
    ("dataio_fail", "takes the code without has_code", planted_dataio(
        ("const uint32_t error = !has_code ?", "const uint32_t error = !has_code && false ?", 1))),
    ("_dosmaperr", "takes the last error of the EACCES range for EINVAL", planted_crt(
        "osfhandle.cpp", ("oserrno <= max_eacces_range", "oserrno < max_eacces_range", 1))),
    ("_read_lk", "keeps the CR of a CR LF in text mode", planted_crt(
        "lowio.cpp", ("== lf) {\n\t\t\t\twr8(c, out++, lf);\n\t\t\t\tsrc += 2;",
                      "== lf) {\n\t\t\t\twr8(c, out++, cr);\n\t\t\t\tsrc += 2;", 1))),
    # On the platform's file API (tests/platform/file.cpp).
    ("_sopen", "opens a file for reading and writing for writing only", planted_crt(
        "lowio.cpp", ("case o_rdwr: access = file::reading | file::writing; break;",
                      "case o_rdwr: access = file::writing; break;", 1))),
    ("_lseek_lk", "seeks from the start whatever the origin", planted_crt(
        "lowio.cpp", ("file::seek(c, handle, offset, static_cast<file::Origin>(origin))",
                      "file::seek(c, handle, offset, file::Origin::begin)", 1))),
    ("_write_lk", "writes a binary buffer but its last byte", planted_crt(
        "lowio.cpp", ("file::write(c, entry.handle(), buf, count)", "file::write(c, entry.handle(), buf, count - 1)", 1))),
    ("_filbuf", "takes the end of the file for an error", planted_crt(
        "stdbuf.cpp", ("(n ? ioerr : ioeof)", "(n ? ioeof : ioerr)", 1))),
    ("_flsbuf", "seeks an appending handle to its start", planted_crt(
        "stdbuf.cpp", ("civ3__lseek, {fh, 0, seek_end}", "civ3__lseek, {fh, 0, 0}", 1))),
    ("_fseek_lk", "refuses SEEK_END", planted_crt(
        "stdio.cpp", ("origin != seek_cur && origin != seek_end", "origin != seek_cur", 1))),
    ("_onexit", "grows the atexit table by one entry, not 4", planted_crt(
        "onexit.cpp", ("civ3__msize, {first}) + 0x10;", "civ3__msize, {first}) + 4;", 1))),
    ("_unlock_fhandle", "returns 0, not the import's result", planted_crt("osfhandle.cpp", (
        "\treturn civ3::call_import(c, civ3::imports::LeaveCriticalSection, {entry(c, fh) + ioinfo_lock});\n",
        "\tciv3::call_import(c, civ3::imports::LeaveCriticalSection, {entry(c, fh) + ioinfo_lock});\n\treturn 0;\n",
        1))),
    ("eh_vector_destructor_iterator", "destroys the elements from the first", planted_crt(
        "helpers.cpp", ("c.ecx = array.addr + n * size;",
                        "c.ecx = array.addr + (static_cast<uint32_t>(count) - 1 - n) * size;", 1))),
    ("eh_vector_destructor_iterator", "pops no arguments", planted_crt(
        "helpers.cpp", ("CIV3_ADAPTER(eh_vector_destructor_iterator, civ3::crt::eh_vector_destructor_iterator);",
                        """CIV3_REGISTERS(eh_vector_destructor_iterator) {
	c.eax = civ3::crt::eh_vector_destructor_iterator(c, A(0), A(1), static_cast<int32_t>(A(2)), A(3));
}""", 1))),
    # The DCL's (the dcl test, with the edge cases only).
    ("crc32", "inverts the CRC before", planted_dcl(
        ("uint32_t crc = rd32(c, A(2));", "uint32_t crc = ~rd32(c, A(2));", 1))),
    ("implode", "extends repetitions longer than 11 bytes, not 10", planted_dcl(
        ("if (len > 10) break;", "if (len > 11) break;", 1))),
    ("explode", "refuses data that ends right after the end code", planted_dcl(
        ("c.edi + c.ebx != 0x10e", "c.edi + c.ebx != 0x10f", 1))),
    ("explode", "saves ebp where waste_bits saves edi", planted_dcl(
        ("\tc.esi = rd32(c, e + 4);\n\tpush(c, c.edi);\n\tc.ebx = rd32(c, e + 8);",
         "\tc.esi = rd32(c, e + 4);\n\tpush(c, c.ebp);\n\tc.ebx = rd32(c, e + 8);", 1))),
    # The FLC decoder's (the flc test, with the edge cases only).
    ("flc_delta_flc", "fills 128 words for a count of -128", planted_flc(
        ("k < static_cast<int8_t>(-count);", "k < -count;", 1))),
    ("flc_decode_frame", "counts every direction below, not the mask's", planted_flc(
        ("if (mask & 1u << (i & 31)) ++below;", "++below;", 1))),
    ("flc_decode_frame", "decodes a direction's first frame into its own sprite, not the target's", planted_flc(
        ("[static_cast<uint32_t>(direction)].get());\n\t\tcall_method(c, civ3_flc_chunk, flc.addr, "
         "{player.chunk().get(), player.addr, target});",
         "[static_cast<uint32_t>(direction)].get());\n\t\tcall_method(c, civ3_flc_chunk, flc.addr, "
         "{player.chunk().get(), player.addr, 0});", 1))),
    # The text reader's, the search path's and the mapped file's (the text
    # test, with its edge cases only).
    ("text_reader_open", "does not go round from the start", planted_files(
        ("\t\t\tciv3::direct_at<civ3::crt::rewind>(c, depth, stream());\n", "", 1))),
    ("text_reader_open", "compares keys with their case", planted_files(
        ("#include \"civ3/override.h\"\n", "#include \"civ3/override.h\"\nCIV3_HAND_WRITTEN(strcmp);\n", 1),
        ("strcasecmp(civ3::ptr(c, key_buffer), civ3::ptr(c, reader.line().get()))",
         "civ3::call_at(c, depth, civ3_strcmp, {key_buffer, reader.line().get()})", 1))),
    ("text_reader_read_line", "keeps the white space around a line", planted_files(
        ("\tciv3::call(c, civ3_string_trim, {reader.line().get()});\n", "", 1))),
    ("string_trim_end", "stops at the string's start", planted_files(
        ("while (space(c, p)) wr8", "while (p >= s && space(c, p)) wr8", 1))),
    ("search_path_find", "never looks in the last folder", planted_files(
        ("found_in(civ3::globals::search_path_last)", "false", 1))),
    ("mapped_file_open", "keeps the size less one", planted_files(
        ("static_cast<uint32_t>(p.offset) : 0xffffffff;", "static_cast<uint32_t>(p.offset) - 1 : 0xffffffff;", 1))),
    ("mapped_file_create", "makes the file without emptying it", planted_files(
        ("file::Disposition::create_always", "file::Disposition::open_always", 1))),
    ("mapped_file_close", "leaves the file open", planted_files(
        ("\tfile::close(c, file.handle());\n", "", 1))),
    # The preferences', on the platform's INI files (tests/platform/ini.cpp).
    ("prefs_read_int", "parses the value without its white space", planted_source(
        os.path.join("game", "prefs.cpp"), ("\twhile (*p == ' ' || (*p >= '\\t' && *p <= '\\r')) ++p;\n", "", 1))),
    ("prefs_write_int", "writes the bits from the lowest", planted_source(
        os.path.join("game", "prefs.cpp"), ("for (int i = 31; i >= 0; --i)", "for (int i = 0; i < 32; ++i)", 1))),
    ("prefs_read_string", "keeps the spaces at a default's end", planted_source(
        os.path.join("game", "prefs.cpp"), ("\t\tdef.erase(def.find_last_not_of(' ') + 1);\n", "", 1))),
    ("prefs_read_string", "takes a value of 0x100 bytes", planted_source(
        os.path.join("game", "prefs.cpp"), (".substr(0, 0xff)", ".substr(0, 0x100)", 1))),
    ("prefs_read_string", "asks the file whatever its format", planted_source(
        os.path.join("game", "prefs.cpp"), ("ask = number(c, value_buffer(c)) == 2;", "ask = true;", 1))),
    ("prefs_read_setup", "reads a number's field as bits", planted_source(
        os.path.join("game", "prefs.cpp"), ("dword(c, setup, k, i) = civ3::call(c, civ3_text_read_number);",
                                            "dword(c, setup, k, i) = civ3::call(c, civ3_text_read_bits);", 1))),
    ("prefs_read_setup", "leaves the game's preferences as they were", planted_source(
        os.path.join("game", "prefs.cpp"), ("\tthe_game(c).preferences() |= setup.preferences();\n", "", 1))),
    ("prefs_write_setup", "writes the setup's preferences, not the game's", planted_source(
        os.path.join("game", "prefs.cpp"), ("\tsetup.preferences() = the_game(c).preferences();\n", "", 1))),
    ("prefs_write_setup", "writes the format after the keys", planted_source(
        os.path.join("game", "prefs.cpp"),
        ("\twrite_number(c, format_key(c), 2, 0);\n\tfor (const Key& k : head) write_key(c, setup, k);\n"
         "\tfor (const Key& k : keys) write_key(c, setup, k);\n",
         "\tfor (const Key& k : head) write_key(c, setup, k);\n\tfor (const Key& k : keys) write_key(c, setup, k);\n"
         "\twrite_number(c, format_key(c), 2, 0);\n", 1))),
    # The engine's Windows file box (file_dialog.py).
    ("file_dialog_open", "gives the path where the name is asked for", planted_source(
        os.path.join("engine", "file_dialog.cpp"), ("name ? d.title().addr : d.file().addr", "d.file().addr", 1))),
    ("file_dialog_save", "keeps the folder in the file's name", planted_source(
        os.path.join("engine", "file_dialog.cpp"),
        ("slash == std::string::npos ? *chosen : chosen->substr(slash + 1)", "*chosen", 1))),
    # The engine's INI file (ini_file.py).
    ("ini_file_path", "takes a folder and name of 0x200 bytes for too long", planted_source(
        os.path.join("engine", "ini_file.cpp"), ("name.size() + 1 > sizeof", "name.size() + 1 >= sizeof", 1))),
    # What the game asks of its install.
    ("min_install", "says the install is a minimal one", planted_source(
        os.path.join("game", "install.cpp"), ("{ return false; }", "{ return true; }", 1))),
    ("startup_init", "keeps Cancel's case in every language", planted_source(
        os.path.join("game", "install.cpp"), ("!= language_mixed_case", "== 0xffffffff", 1))),
    ("fonts_init", "keeps the stale font file", planted_source(
        os.path.join("game", "install.cpp"),
        ("\tciv3::direct<crt::remove>(c, gaddr<const char>(globals::str_lsans_fot));\n", "", 1))),
    # Not an 800-pixel screen's fonts: the screen's width (0x009c7338, the
    # game object 0x009c3508's 0x3e30) has one writer, 0x004c9170, whose
    # one caller, WinMain (0x0056c2d3 on), passes 1024 (the default),
    # GetSystemMetrics' width clamped to 1024..8192, 1152, 1280 or 1600.
    ("fonts_init", "makes the bold font of the screen's size plain", planted_source(
        os.path.join("game", "install.cpp"), ("set_font(c, 6, size, 1);", "set_font(c, 6, size, 0);", 1))),
    # Where the game's files are (paths.py).
    ("scenario_resolve", "looks in Civilization III's folder before Play the World's", planted_source(
        os.path.join("game", "paths.cpp"), ("direct<scenario_ptw_folder>(c, scenario).addr))) return found;\n"
                                            "\tif (try_at(text(c, direct<scenario_civ3_folder>",
                                            "direct<scenario_civ3_folder>(c, scenario).addr))) return found;\n"
                                            "\tif (try_at(text(c, direct<scenario_ptw_folder>", 1))),
    ("scenario_resolve", "adds a '\\' after an empty search folder whatever the byte before", planted_source(
        os.path.join("game", "paths.cpp"), ("dir.empty() ? rd8(c, found - 1)", "dir.empty() ? 0", 1))),
    ("scenario_set_folder", "keeps the extension's dot", planted_source(
        os.path.join("game", "paths.cpp"), ("dir.resize(dot);", "dir.resize(dot + 1);", 1))),
    ("scenario_find_folder", "takes a file of the name whatever its bytes", planted_source(
        os.path.join("game", "paths.cpp"), ("&& file_adler32(c, local, depth) == sum;",
                                            "&& (file_adler32(c, local, depth), true);", 1))),
    # Saved games and the files compressed through the DCL (saves.py).
    ("dcl_read_file", "and dcl_write_file keep the count in the size's slot", planted_source(
        os.path.join("game", "save.cpp"), ("count_slot = c.esp + 0xc;", "count_slot = c.esp + 8;", 2))),
    ("compress_file", "puts the temporary file in the place of the path whatever the out", planted_source(
        os.path.join("game", "save.cpp"), ("replace(c, temp, out.addr ? out : path, depth);",
                                           "replace(c, temp, path, depth);", 1))),
    ("decompress_file", "reads the temporary file whatever explode gives", planted_source(
        os.path.join("game", "save.cpp"), ("\tif (r != dcl::ok) return path;\n", "", 1))),
    ("temp_file_destruct", "deletes the file only where it is not there", planted_source(
        os.path.join("game", "save.cpp"), ("direct<crt::_access>(c, temp.addr, 0) == 0",
                                           "direct<crt::_access>(c, temp.addr, 0) != 0", 1))),
    ("save_size", "leaves the network game's queue out", planted_source(
        os.path.join("game", "save.cpp"), ("\tn += call_virtual(c, globals::mp_object + mp_queue, DataIO::record_size);\n",
                                           "", 1))),
    ("save_game", "adds the ticks since the last save whether the clock moved past them or not", planted_source(
        os.path.join("game", "save.cpp"), ("now > last ? now - last : now - last - 1", "now - last", 1))),
    ("load_game", "takes the minor version 1", planted_source(
        os.path.join("game", "save.cpp"), ("if (minor == 1) return refused;", "if (minor == 2) return refused;", 1))),
    ("save_present_with_guid", "takes a format without a GUID", planted_source(
        os.path.join("game", "save.cpp"), ("number() >= SaveHeader::first_minor_with_guid &&", "", 1))),
    ("save_game_dialog", "saves the game uncompressed", planted_source(
        os.path.join("game", "save.cpp"), ("direct_at<save_game>(c, depth, chosen, true, 0u)",
                                           "direct_at<save_game>(c, depth, chosen, false, 0u)", 1))),
    # The autosaves (autosaves.py).
    ("autosave", "keeps the autosave of the turn after the last it removes", planted_source(
        os.path.join("game", "save.cpp"), ("if (oldest > 0) {", "if (oldest > 1) {", 1))),
    ("autosave", "removes the autosave of the turn after the oldest", planted_source(
        os.path.join("game", "save.cpp"), ("direct_at<date::set_turn>(c, depth, date, oldest)",
                                           "direct_at<date::set_turn>(c, depth, date, oldest + 1)", 1))),
    ("remove_autosaves", "removes the names it finds outside the folder", planted_source(
        os.path.join("game", "save.cpp"), ("folder + std::string(data.name().get())",
                                           "std::string(data.name().get())", 1))),
    # The scenario file (scenario_file.py).
    ("scenario_load_file", "skips a CULT section of an old file without its 8 bytes more", planted_source(
        os.path.join("game", "biq", "scenario_file.cpp"), ("if (tag == biq::Culture::tag && biq::Version", "if (tag == biq::Era::tag && biq::Version", 1))),
    ("scenario_load_file", "takes the major version 13", planted_source(
        os.path.join("game", "biq", "scenario_file.cpp"), ("major > newest_major) r = bad_version;", "major > newest_major + 1) r = bad_version;", 1))),
    ("scenario_load_file", "counts the techs of no era", planted_source(
        os.path.join("game", "biq", "scenario_file.cpp"), ("era() != -1) ++s.dated_tech_count();", "era() != 0) ++s.dated_tech_count();", 1))),
    ("scenario_load_sequence", "keeps the rules' kind where the sum differs", planted_source(
        os.path.join("game", "biq", "scenario_file.cpp"), ("\t\t\t\ts.rules_kind() = 0;\n", "\t\t\t\ts.rules_kind() = s.rules_kind();\n", 1))),
    ("scenario_load_sequence", "keeps the temporary file's name from the description's copy", planted_source(
        os.path.join("game", "biq", "scenario_file.cpp"), ("text(c, description.addr), c.esp - locals_end_at)", "text(c, description.addr), c.esp - temp_at)", 1))),
    ("biq_version_read", "reads the field after the first with 4 left", planted_source(
        os.path.join("game", "biq", "scenario_file.cpp"), ("if (left > 4) read(", "if (left >= 4) read(", 1))),
    ("scenario_file_adler32", "gives the sum less one", planted_source(
        os.path.join("game", "biq", "scenario_file.cpp"), ("return paths::file_adler32(c, path, 0);", "return paths::file_adler32(c, path, 0) - 1;", 1))),
    ("biq_version_reset", "gives the minor version 7", planted_source(
        os.path.join("game", "biq", "scenario_file.cpp"), ("version.minor() = 8;", "version.minor() = 7;", 1))),
    # The readers of the map's sections.
    ("scenario_read_world_characteristics", "resets the world size to 1", planted_source(
        os.path.join("game", "biq", "map_sections.cpp"), ("w.world_size() = 2;", "w.world_size() = 1;", 1))),
    ("scenario_read_tiles", "gives the tiles' units 0", planted_source(
        os.path.join("game", "biq", "map_sections.cpp"), ("Tile::set_unit, {0xffffffff}", "Tile::set_unit, {0}", 1))),
    ("scenario_read_continents", "leaves the clear's -1 in unknown_150", planted_source(
        os.path.join("game", "biq", "map_sections.cpp"), ("\tmap.unknown_150() = kept;\n", "", 1))),
    # The writer, VER#'s writer and the section writers.
    ("scenario_write_file", "writes BICX", planted_source(
        os.path.join("game", "biq", "scenario_writer.cpp"), ("put(c, depth, f, magic_at, Scenario::magic_bicq);", "put(c, depth, f, magic_at, Scenario::magic_bicx);", 1))),
    ("scenario_write_file", "keeps the LEAD bit without a human player", planted_source(
        os.path.join("game", "biq", "scenario_writer.cpp"), ("s.leader_count() <= 0 || s.first_human_player() < 0", "s.leader_count() <= 0", 1))),
    ("scenario_write_file", "writes TERR before TFRM", planted_source(
        os.path.join("game", "biq", "scenario_writer.cpp"), ("\tif (wanted(0, 0x4000)) direct_at<write_worker_jobs>(c, depth, s, file);\n\tif (wanted(0, 0x2000)) direct_at<write_terrains>(c, depth, s, file);\n",
              "\tif (wanted(0, 0x2000)) direct_at<write_terrains>(c, depth, s, file);\n\tif (wanted(0, 0x4000)) direct_at<write_worker_jobs>(c, depth, s, file);\n", 1))),
    ("biq_version_write", "leaves out the title", planted_source(
        os.path.join("game", "biq", "scenario_writer.cpp"), ("version.description(),\n\t         version.title());", "version.description());", 1))),
    ("scenario_write_techs", "writes the terrains' array", planted_source(
        os.path.join("game", "biq", "scenario_writer.cpp"), ("s.techs().addr, elem_size<Tech>", "s.terrains().addr, elem_size<Tech>", 1))),
    ("scenario_write_tiles", "writes one tile more", planted_source(
        os.path.join("game", "biq", "scenario_writer.cpp"), ("i < int32_t{map.tile_count()}; ++i)", "i <= int32_t{map.tile_count()}; ++i)", 1))),
    ("scenario_write_continents", "counts the landmasses by their indexes alone", planted_source(
        os.path.join("game", "biq", "scenario_writer.cpp"), ("count_at(c), static_cast<uint32_t>(continent_count(map))", "count_at(c), static_cast<uint32_t>(map.unknown_228() - map.unknown_224() + 1)", 1))),
    # The scenario in a saved game.
    ("scenario_record_write", "saves the data over the record", planted_source(
        os.path.join("game", "biq", "saved_scenario.cpp"), ("gaddr<uint8_t>(bytes.addr + n)", "gaddr<uint8_t>(bytes.addr)", 1))),
    ("scenario_record_read", "keeps the rules' kind of a short record", planted_source(
        os.path.join("game", "biq", "saved_scenario.cpp"), ("\t\tkeep = false;\n\t\tkind = 0;\n", "\t\tkeep = false;\n", 1))),
    ("scenario_save_to_stream", "saves the rules that are the default rules", planted_source(
        os.path.join("game", "biq", "saved_scenario.cpp"), ("mask_of(c, default_rules_loaded(s) ? 0 : none)", "mask_of(c, none)", 1))),
    ("scenario_load_from_stream", "copies a byte less", planted_source(
        os.path.join("game", "biq", "saved_scenario.cpp"), ("from.addr, s.biq_size());", "from.addr, s.biq_size() - 1);", 1))),
    ("scenario_remove_temp_files", "leaves bic__out.tmp", planted_source(
        os.path.join("game", "biq", "saved_scenario.cpp"), ("\tfile::remove(c, name_at(c, globals::bic_out_tmp_name).addr);\n", "", 1))),
    # The campaigns' record and the high scores.
    ("campaign_record_construct", "leaves the labels unread", planted_source(
        os.path.join("game", "hall_of_fame.cpp"),
        ("\t\t\t\tput(c, label(i), std::string_view(s).substr(0, label_size - 1));\n", "", 1))),
    ("campaign_record_create", "keeps the names' extensions", planted_source(
        os.path.join("game", "hall_of_fame.cpp"),
        ("dot != std::string::npos && dot > base ? name.substr(base, dot - base) : name", "name", 1))),
    ("campaign_record_create", "adds entries past the vector's end", planted_source(
        os.path.join("game", "hall_of_fame.cpp"), ("if (record.size() <= record.count()) {", "if (false) {", 1))),
    ("campaign_record_reload", "keeps the entries", planted_source(
        os.path.join("game", "hall_of_fame.cpp"), ("\tentries.last().set(kept);\n", "", 1))),
    ("campaign_record_add", "leaves out the win's kind", planted_source(
        os.path.join("game", "hall_of_fame.cpp"), ("\te.victory() = victory;\n", "", 1))),
    ("campaign_screen_init", "swaps the background's width and height", planted_source(
        os.path.join("game", "hall_of_fame.cpp"), ("{surface, 0, 0, width, height, 1, 1}", "{surface, 0, 0, height, width, 1, 1}", 1))),
    ("high_scores_write", "keeps the leader's spaces", planted_source(
        os.path.join("game", "hall_of_fame.cpp"), ("\t\tif (ch == ' ') ch = '_';\n", "\t\t(void)ch;\n", 1))),
    ("high_scores_read", "keeps the names' underscores", planted_source(
        os.path.join("game", "hall_of_fame.cpp"), ("\t\t\tif (ch == '_') ch = ' ';\n", "\t\t\t(void)ch;\n", 1))),
    # The scenario list.
    ("scenario_lists_fill", "lists Civilization III's BIQ files before Play the World's", planted_source(
        os.path.join("game", "scenario_list.cpp"),
        ("\t\tsearch(tag_ptw, Extension::biq, bix);\n\t\tsearch(tag_civ3, Extension::biq, bix);\n",
         "\t\tsearch(tag_civ3, Extension::biq, bix);\n\t\tsearch(tag_ptw, Extension::biq, bix);\n", 1))),
    ("scenario_lists_fill", "lists directories too", planted_source(
        os.path.join("game", "scenario_list.cpp"), ("\t\tif (found.directory) continue;\n", "", 1))),
    ("conquests_scenario_find", "keeps the list when nothing is found", planted_source(
        os.path.join("game", "scenario_list.cpp"), ("\t\tlist.first() = 0;\n\t\tlist.count() = 0;\n", "", 1))),
    ("conquests_scenario_find", "makes its list each time", planted_source(
        os.path.join("game", "scenario_list.cpp"), ("\tif (!(made & 1)) {", "\tif (true) {", 1))),
    ("scenario_screen_list", "compares Latest Scenario with its case", planted_source(
        os.path.join("game", "scenario_list.cpp"),
        ("if (strcasecmp(path.c_str(), latest.c_str()) == 0)", "if (path == latest)", 1))),
    ("scenario_screen_list", "selects the first file of no rows", planted_source(
        os.path.join("game", "scenario_list.cpp"), ("else if (box.base().rows().count() > 0)", "else", 1))),
    ("scenario_screen_choose", "gives the path no folder of its game", planted_source(
        os.path.join("game", "scenario_list.cpp"),
        ("root(c, depth, item.tag()) + folder(c, screen)", "folder(c, screen)", 1))),
    # The records' writes.
    ("biq_citizen_write", "writes the rates as one dword", planted_source(
        os.path.join("game", "biq", "citizen.cpp"), ("w.field(z.luxury().addr, 0xc);", "w.field(z.luxury().addr, 4);", 1))),
    ("biq_tech_write", "writes the flavours before the flags", planted_source(
        os.path.join("game", "biq", "tech.cpp"), ("t.flags(),\n\t         t.flavours()", "t.flavours(),\n\t         t.flags()", 1))),
    ("biq_world_size_write", "leaves out the unknown bytes", planted_source(
        os.path.join("game", "biq", "world_size.cpp"), ("r.tech_rate(), r.unknown_0c(), r.name()", "r.tech_rate(), r.name()", 1))),
    # Not the relations written without their array's test: a government
    # has a count of relations without the array only where set_relations'
    # allocation failed (every caller passes allocate, and the game sets no
    # new handler: _pnhHeap, 0x00ccf484). For a positive count its loop then
    # zeroes the modifiers through null, so the game does not go on to a
    # write; the other counts, negative ones (a size _nh_malloc refuses),
    # are in no scenario (the install's GOVT records count 3 to 8).
    ("biq_government_write", "writes one relation fewer", planted_source(
        os.path.join("game", "biq", "government.cpp"),
        ("w.field(g.relations().get(), n * relation_size);", "w.field(g.relations().get(), (n - 1) * relation_size);",
         1))),
    # The writer's streams take every byte, so its length is already at
    # least four when a list starts. Skipping an item changes a real list.
    ("unit_type_write", "skips the first int of each list", planted_source(
        os.path.join("game", "biq", "unit_type.cpp"),
        ("for (int32_t i = 0; i < l.count(); ++i) {", "for (int32_t i = 1; i < l.count(); ++i) {", 1))),
    ("terrain_write", "leaves unknown_80 as it was", planted_source(
        os.path.join("game", "biq", "terrain.cpp"), ("\tt.unknown_80() = 3;\n\tw.fields(", "\tw.fields(", 1))),
    ("world_characteristics_write", "leaves out the world size", planted_source(
        os.path.join("game", "biq", "map_records.cpp"), ("w.final_age(), w.world_size());", "w.final_age());", 1))),
    ("world_map_write", "writes a byte of each resource's count", planted_source(
        os.path.join("game", "biq", "map_records.cpp"), ("map.resource_counts().get(), n * 4);", "map.resource_counts().get(), n);", 1))),
    ("tile_write_biq", "leaves the version as it was", planted_source(
        os.path.join("game", "biq", "map_records.cpp"), ("\tt.version() = Tile::current_version;\n", "", 1))),
    ("continent_write", "writes the tile count first", planted_source(
        os.path.join("game", "biq", "map_records.cpp"), ("l.is_land(), l.tile_count()", "l.tile_count(), l.is_land()", 1))),
    ("biq_city_write", "writes the buildings without their count", planted_source(
        os.path.join("game", "biq", "map_objects.cpp"), ("r.owner_type(), r.building_count());", "r.owner_type());", 1))),
    ("biq_colony_write", "writes the coordinates' first only", planted_source(
        os.path.join("game", "biq", "map_objects.cpp"), ("\tw.field(r.x().addr, 8);\n\tw.fields(r.improvement());", "\tw.field(r.x().addr, 4);\n\tw.fields(r.improvement());", 1))),
    ("biq_start_location_write", "leaves out the coordinates", planted_source(
        os.path.join("game", "biq", "map_objects.cpp"), ("\tw.field(r.x().addr, 8);\n\treturn w.finish();", "\treturn w.finish();", 1))),
    ("biq_unit_write", "leaves out the civilization's king", planted_source(
        os.path.join("game", "biq", "map_objects.cpp"), ("r.custom_name(), r.use_civ_king()", "r.custom_name()", 1))),
    ("biq_game_setup_write", "writes the alliances before the search folders", planted_source(
        os.path.join("game", "biq", "game_rules.cpp"),
        ("g.time_units_per_turn(), g.search_folders());", "g.time_units_per_turn());", 1),
        ("\tw.fields(g.victory_point_limit(),", "\tw.fields(g.search_folders());\n\tw.fields(g.victory_point_limit(),", 1))),
    ("biq_leader_write", "writes the start techs without their count", planted_source(
        os.path.join("game", "biq", "leader.cpp"), ("w.fields(r.gender(), r.start_tech_count());", "w.fields(r.gender());", 1))),
    ("flavors_write", "keeps one flavour more than the count", planted_source(
        os.path.join("game", "biq", "flavor.cpp"), ("v.first() && count < size", "v.first() && count + 1 < size", 1))),
    ("biq_civilization_write", "writes the scientific leaders before the diplomacy text", planted_source(
        os.path.join("game", "biq", "civilization.cpp"), ("r.format(), r.diplomacy_text());\n\twrite_list(w, c, r.addr, scientific_leaders);", "r.format());\n\twrite_list(w, c, r.addr, scientific_leaders);\n\tw.fields(r.diplomacy_text());", 1))),
    # The PCX decoders' (the pcx test, with the edge cases and the lines).
    ("pcx_decode8", "and pcx_decode16 take a run one pixel longer", planted_pcx(
        ("count = b & PcxHeader::run_count;", "count = (b & PcxHeader::run_count) + 1;", 1))),
    ("pcx_decode8", "loads a negative palette entry at its low byte", planted_pcx(
        ("if (sgn(k) < 0) k = ((k - 1) | 0xFFFFFF00u) + 1;", "k &= 0xFF;", 1))),
    ("dotted_hline16", "converts through the other format's table", planted_pcx(
        ("rgb565 ? jgl_palette::lut565 : jgl_palette::lut555);\n\t\t\t\tcolour",
         "rgb565 ? jgl_palette::lut555 : jgl_palette::lut565);\n\t\t\t\tcolour", 1))),
    # The engine surface's (the pcx test, with the surface's and the reader's
    # cases).
    ("surface_release", "leaves the links' names it frees in the surface", planted_surface(
        ("civ3::direct<civ3::crt::free>(c, block);\n\t\t\ts.link_names()[i] = 0;\n",
         "civ3::direct<civ3::crt::free>(c, block);\n", 1))),
    ("surface_init", "keeps the surface's jgl flags when given others", planted_surface(
        ("if (flags) s.jgl_flags() = flags;\n\telse if (!s.jgl_flags())", "if (!flags && !s.jgl_flags())", 1))),
    ("pcx_read", "adds the extension to a name with a dot", planted_surface(
        ("if (rd8(c, p) == '.') return true;", "if (rd8(c, p) == '.') return false;", 1))),
    ("pcx_read", "gives the jgl surface the list's palette without a palette mode", planted_surface(
        ("} else if (flags & Surface::from_list) {", "} else {", 1),
        ("!decoded && flags & (Surface::own_palette_mode | Surface::from_list)", "!decoded", 1))),
    ("_output", "keeps the 0 flag of an integer with a precision", planted_crt(
        "output.cpp", ("flags &= ~fl_leadzero;", "", 1))),
]

# Changes that the overrides suite must pass, as they change only what
# nothing reads (docs/ARCHITECTURE.md, "What a hand-written function
# keeps"), with a bug planted next to them where it does read it.
HARMLESS_OVERRIDES = [
    # Just below the locals that neighbor_offset writes, where the original
    # calls it 0x18 bytes lower.
    ("player_find_enemy_near", "calls city_owner_at higher, with another ebp", planted_source(
        os.path.join("game", "enemy_scan.cpp"), (
            "civ3::direct<civ3::map::city_owner_at>(c, x_at, y_at)",
            "[&] { const uint32_t own = c.ebp; c.ebp = 0x5a5a5a5a; const int32_t r ="
            " civ3::direct_at<civ3::map::city_owner_at>(c, depth, x_at, y_at); c.ebp = own; return r; }()",
            1))),
    # The occupier's callees save registers in frames that only don't-care
    # reads read (the date's, #131), where the original calls it 0x18 bytes
    # lower.
    ("player_find_enemy_near", "calls the occupier higher, with another edi", planted_source(
        os.path.join("game", "enemy_scan.cpp"), (
            "civ3::direct_at<civ3::map::combat_occupier_at>(c, depth, x_at, y_at, player, true)",
            "[&] { const uint32_t own = c.edi; c.edi = 0x5a5a5a5a; const int32_t r ="
            " civ3::direct<civ3::map::combat_occupier_at>(c, x_at, y_at, player, true); c.edi = own; return r; }()",
            1))),
]
PLANTED_OVERRIDES += [
    # The battle's round pauses, which its call log compares.
    ("fighter_fight", "leaves out the pause at a change of attacker", planted_source(
        os.path.join("game", "fight.cpp"), ("if (!b.multiplayer()) b.wait(attacker_changed);", "", 1))),
    ("fighter_fight", "pauses its rounds for another time", planted_source(
        os.path.join("game", "fight.cpp"), ("round_pause = 0x28a", "round_pause = 0x28b", 1))),
    # Not the call that passed one function's argument to another (the menu
    # bar's highlight once was given only its item, and the find its
    # leftover 0, which override.h's check_pops catches): the highlight and
    # the find run only with Shift down and map_drag+8 (0x009f86ec) set, and
    # its writers (0x004e7a52, bl after xor ebx, ebx; 0x004e997d; 0x004ea3e0;
    # the hand-written reset in main_screen.cpp) store 0, and no instruction
    # takes an address in map_drag. The least certain part: of the writes at
    # [reg-0x14] that could reach it through the main screen (0x009f8700),
    # 0x004235e0 stores 0 and the other three (0x004943fb, 0x0057b4ea,
    # 0x005d0791) are taken, by their base registers, to be other objects'.
    # The other calls of the key handler's paths go to recompiled code, which
    # an extra argument leaves as it was, so the bug is in the Ctrl key's test.
    ("main_screen_key_down", "takes no key for one with Ctrl", planted_source(
        os.path.join("ui", "main_screen.cpp"), ("if (key & 0x20000) ctrl = true;", "if (key & 0x40000) ctrl = true;", 1))),
    # A popup's choices given another member than its list (the spy
    # missions' once were, 8 bytes past it), which the popup does not show.
    ("espionage_start_embassy", "adds its choices 8 bytes past the popup's list", planted_source(
        os.path.join("game", "espionage_missions.cpp"),
        ("Popup(c, popup).choices().addr, {globals::temp_str, u32(j)})",
         "Popup(c, popup).choices().addr + 8, {globals::temp_str, u32(j)})", 1))),
]
HARMLESS_OVERRIDES += [
    # On-map x has no high word, so halving it before truncating agrees.
    # This must pass even in a run that plants a bug in map_tile, which
    # tile_at calls through civ3::map::tile rather than civ3_map_tile.
    ("tile_at", "halves on-map x before taking its low word", TILE_AT.format(
        width="map.width() >> 1", x="x >> 1 & 0xFFFF")),
    # What the original's run never wrote below the stack is what earlier
    # code left there, which no read that matters reads: a call made lower
    # passes.
    ("player_find_enemy_near", "calls city_owner_at lower", planted_source(
        os.path.join("game", "enemy_scan.cpp"), (
            "civ3::direct<civ3::map::city_owner_at>(c, x_at, y_at)",
            "civ3::direct_at<civ3::map::city_owner_at>(c, 0x4c, x_at, y_at)", 1))),
    # Only the round pauses follow from the flag's first value.
    ("fighter_fight", "starts the attack's animation as not started", planted_source(
        os.path.join("game", "fight.cpp"), ("bool started = began;", "bool started = false;", 1))),
]


def native_names() -> dict[str, str]:
    """The C++ spellings of native functions, for calls in planted code."""
    names = {}
    for folder, _, files in os.walk(os.path.join(ROOT, "civ3", "include")):
        for name in sorted(files):
            if name.endswith(".h"):
                with open(os.path.join(folder, name)) as f:
                    for cpp, guest in re.findall(r"CIV3_NATIVE\(\w+,\s*([\w:]+),\s*(\w+)\)", f.read()):
                        names[guest] = cpp
    return names


def check_override_bugs(b: Build, game: str) -> int:
    """The overrides suite (gen_overrides) passes the recompiled originals and
    fails each hand-written function with a planted bug, and passes those
    with a harmless change. A function with
    several bugs is built once for each, in rounds, and one apart from the
    planted functions it calls or that call it; the functions they call are
    civ3/'s. The rounds run a few at a time (OVERRIDE_WORKERS), the longest
    first. Their code is generated, lifted and compiled once, then each
    worker links its own planted code ahead of that shared build and runs
    its groups' tests with its share of the run's CPUs."""
    if not os.path.isdir(os.path.join(game, "Conquests")):
        return report(False, "overrides suite with planted bugs", f"no game install at {game} (--game)")
    # (name, what, code, whether it fails)
    planted_bugs = [(*p, True) for p in PLANTED_OVERRIDES] + [(*p, False) for p in HARMLESS_OVERRIDES]

    rounds: list[list[tuple[str, str, str, bool]]] = []
    native = native_names()

    def apart(a: tuple[str, str, str, bool], b: tuple[str, str, str, bool]) -> bool:
        # Neither calls the other, whose bug would show in its test too, nor
        # defines it (a planted copy of a whole file, CIV3_*(name) or
        # CIV3_*(name, nargs)); nor are both whole files, whose own names may
        # be the same.
        whole = ("namespace {" in a[2]) + ("namespace {" in b[2])
        return a[0] != b[0] and whole < 2 and not any(
            (x[0] in native and native[x[0]] in y[2]) or
            any(f"{p}{x[0]}{q}" in y[2] for p, q in (("civ3_", ""), ("(", ")"), ("(", ",")))
            for x, y in ((a, b), (b, a)))

    for planted in planted_bugs:
        r = next((r for r in rounds if all(apart(planted, p) for p in r)), None)
        if r is None:
            rounds.append(r := [])
        r.append(planted)
    names = sorted({n for n, *_ in planted_bugs})
    # The rounds whose tests take longest first, by the tests' kept times
    # (Build.load_timings), so that no long one starts last.
    times = b.load_timings()
    heap = heap_functions()

    def cost(r: list[tuple[str, str, str, bool]]) -> float:
        groups = {group_of(name, heap) for name, *_ in r}
        return sum(v.get("make", 0) + v.get("unicorn", 0) for k, v in times.items()
                   if k.split(":")[0] == "overrides" and k.split(":")[1] in groups)

    order = sorted(range(len(rounds)), key=lambda k: cost(rounds[k]), reverse=True)
    workers = max(1, min(len(rounds), OVERRIDE_WORKERS))
    prepare_override_build(game, names, b.jobs, b.long_ok)
    # The state makers contain closures. Fork shares them and the lifted
    # program without regenerating either in every worker. SimpleQueue
    # starts no feeder thread before the fork.
    ctx = multiprocessing.get_context("fork")
    dirs = ctx.SimpleQueue()
    for w in range(workers):
        dirs.put(w)
    results: dict[int, list[tuple[bool, str, str]]] = {}
    # The workers share the run's CPUs: each runs its drivers a share of
    # them at a time.
    gc.freeze()
    try:
        with ProcessPoolExecutor(workers, mp_context=ctx, initializer=_override_worker,
                                 initargs=(dirs, max(1, b.jobs // workers))) as ex:
            futures = [ex.submit(_override_round, k, rounds[k]) for k in order]
            for f in futures:
                k, out = f.result()
                results[k] = out
    finally:
        gc.unfreeze()
        _WORKER.clear()
        dirs.close()
    return sum(report(ok, what, detail) for k in sorted(results) for ok, what, detail in results[k])


# The workers that run the planted bugs' rounds at once (check_override_bugs).
OVERRIDE_WORKERS = 8


def heap_functions() -> set[str]:
    from .gen_overrides import TOML
    from .. import overrides as overrides_toml
    return {ov.name for ov in overrides_toml.load(TOML).values() if ov.test == "heap"}


def group_of(name: str, heap: set[str]) -> str:
    """The group of the tests that a planted function fails: the DCL's
    functions are tested together, by the dcl test, the FLC decoder's by the
    flc test, the heap's by the heap test, the PCX decoders' by the pcx test
    and the text reader's by the text test."""
    from .dcl import NAMES as DCL_NAMES
    from .flc import NAMES as FLC_NAMES
    from .pcx import NAMES as PCX_NAMES
    from .text import NAMES as TEXT_NAMES
    return "dcl" if name in DCL_NAMES else "flc" if name in FLC_NAMES else "heap" if name in heap \
        else "pcx" if name in PCX_NAMES else "text" if name in TEXT_NAMES else f"override {name}"


# A worker's build and tests (_override_worker), in its own process.
_WORKER: dict = {}


def prepare_override_build(game: str, names: list[str], jobs: int, long_ok: bool = False):
    """Builds the originals and unmodified hand-written code once for every
    round, using all the run's CPUs."""
    from .gen_overrides import copy_entries, generate, image_data, resolve
    b = Build(ROOT, default_build_dir(ROOT, "difftest-selfcheck-overrides"), jobs)
    b.long_ok = long_ok
    b.image = image_data(game)
    all_tests, hand_written, named, header, _ = generate(game, random.Random(1), names=names, data_dir=b.dir)
    # One build of every planted function's tests, which each round links
    # its planted code into and runs its own tests of: the lifted code is
    # then the same for every round, compiled once, rather than each
    # round's own.
    tests = link_variants(all_tests)
    snippets = list(dict.fromkeys(s for t in tests for s in [t.snip] + t.snip.deps))
    code_bin = b.assemble(snippets)
    funcs = b.lift(code_bin, snippets, resolve(hand_written, snippets), resolve(named, snippets))
    names_header, names_source = copy_entries(header, snippets)
    b.compile(code_bin, funcs, names_header=names_header, names_source=names_source)
    _WORKER.update(b=b, tests=tests, heap=heap_functions())


def _override_worker(dirs, jobs: int):
    b = copy.copy(_WORKER["b"])
    common = b.dir
    b.dir = default_build_dir(ROOT, f"difftest-selfcheck-{dirs.get()}")
    b.jobs = jobs
    os.makedirs(b.dir, exist_ok=True)
    # run() reads these in its own directory; every other common object is
    # linked from the shared build. Specs, image files and executables stay
    # private, so that a worker cannot truncate a file another is reading.
    for name in ("code.bin",) + (() if RUST_DRIVER else ("driver.cpp.o",)):
        dest = os.path.join(b.dir, name)
        if os.path.exists(dest):
            os.unlink(dest)
        os.link(os.path.join(common, name), dest)
    _WORKER["b"] = b


def _override_round(k: int, planted: list[tuple[str, str, str, bool]]) -> tuple[int, list]:
    """Runs round k of planted bugs (check_override_bugs) in this worker's
    build; the results of its bugs: whether they are as expected, what, and
    the detail."""
    b, heap = _WORKER["b"], _WORKER["heap"]
    group = lambda name: group_of(name, heap)
    # A planted copy of a whole file is linked whole; the recompiled
    # functions its other functions call that the round lifts none of have
    # the build's fallbacks (Build.compile).
    src = os.path.join(b.dir, "planted_overrides.cpp")
    b.write_if_changed(src, '#include "civ3/override.h"\n\n#include <cstring>\n\n' +
                       "\n\n".join(code for _, _, code, _ in planted) + "\n")
    groups = {group(name) for name, *_ in planted}
    tests = link_variants([t for t in _WORKER["tests"] if t.group in groups])
    for j, t in enumerate(tests):
        t.tid = j
        # The differences the originals show too are no bug.
        t.known = known.match(t.group, t.desc)
    obj, _ = b.compile_object(src, b.planted_flags)
    exe = os.path.join(b.dir, "difftest")
    b.link(exe, [obj])
    res = parse(b.run(exe, tests, 4, 1))[3]
    out = []
    for name, bug, _, fails in planted:
        # The failing states of the hand-written and the recompiled
        # function's tests, of every precision control.
        got = [sum(res[t.tid][1] for t in tests if t.group == group(name) and
                   t.desc.startswith("recompiled") == ref) for ref in (False, True)]
        out.append(((got[0] > 0) == fails and got[1] == 0, f"overrides suite, {name} {bug}",
                    f"failing states: hand-written {got[0]}, recompiled {got[1]} (Unicorn's results of "
                    f"{b.cached_states} of the round's {b.run_states} states from earlier runs)"))
    return k, out


def check_assumptions(b: Build) -> int:
    """Flags read on entry through a callee (the recompiler's fixed point),
    and the precision control loaded by computed, constant, saved and
    argument-dependent control words."""
    reader = Snippet(["rd:", "jz 2f", "mov eax, 1", "2:", "ret"], name="rd")
    middle = Snippet(["mid:", "call rd", "ret"], name="mid")
    top = Snippet(["popfd", "cmp eax, ebx", "call mid", "ret"])
    # _control87(new, mask): the control word is computed from the arguments.
    ctl = Snippet(["ctl:", "push ebp", "mov ebp, esp", "push eax", "fnstcw word ptr [ebp-4]",
                   "mov eax, dword ptr [ebp+8]", "and eax, dword ptr [ebp+12]", "mov ecx, dword ptr [ebp+12]",
                   "not ecx", "and ecx, dword ptr [ebp-4]", "or eax, ecx", "mov dword ptr [ebp-4], eax",
                   "fldcw word ptr [ebp-4]", "leave", "ret"], name="ctl")
    c64 = Snippet(["c64:", "push 0xffff", "push 0x137f", "call ctl", "add esp, 8", "ret"], name="c64")
    c53 = Snippet(["c53:", "push 0x300", "push 0x200", "call ctl", "add esp, 8", "ret"], name="c53")
    keep = Snippet(["keep:", "push eax", "fnstcw word ptr [esp]", "fldcw word ptr [esp]", "pop eax", "ret"],
                   name="keep")
    cst = Snippet(["cst:", "fldcw word ptr [3f]", "ret", "3:", ".word 0x007f"], name="cst")
    arg = Snippet(["arg:", "fldcw word ptr [esp+4]", "ret"], name="arg")
    snippets = [top, middle, reader, ctl, c64, c53, keep, cst, arg]
    b.lift(b.assemble(snippets), snippets)
    # A program as discovery leaves it, as assumptions.py gets it.
    prog = Program(b.img, {"functions": [], "computed": []})
    for s in snippets:
        prog.add_entry(s.entry)
    for s in snippets:
        prog.functions[s.entry] = prog.build_function(s.entry)
    lifters = flag_lifters(prog)
    ch = Checker(prog, "self", {})
    for s in (top, middle, reader):
        ch.flags(lifters[s.entry])
    issues: dict[str, list[str]] = defaultdict(list)
    Precision(b.img, prog, "self").check(issues)
    entry_flags = sorted(e for k, v in ch.issues.items() if k.startswith("reads flags at function entry") for e in v)
    want_flags = [f"self:{middle.entry:08x}: zf", f"self:{reader.entry:08x}: zf"]
    bad = report(entry_flags == want_flags, "flags read on entry through a callee", entry_flags)
    sets = sorted(issues["sets x87 precision control other than 53 bits"])
    unknown = sorted(issues["x87 precision control not known statically"])
    bad += report(len(sets) == 2 and "cw=137f (64-bit precision)" in sets[0] and f"run from {c64.entry:08x}" in sets[0]
                  and "cw=007f (24-bit precision)" in sets[1], "precision control from arguments and a constant", sets)
    bad += report(len(unknown) == 1 and f"self:{arg.entry:08x}:" in unknown[0] and "depends" in unknown[0],
                  "precision control from the arguments of a function nothing calls", unknown)
    return bad


if __name__ == "__main__":
    sys.exit(main())
