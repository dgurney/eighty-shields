"""Checks the tester's own bookkeeping: which states count as compared,
that a test that compares nothing fails, and that a known difference
allows exactly what its entry says.

    cd tools && .venv/bin/python -m recomp.tests.selfcheck

Runs a few tests with known outcomes through the real harness and driver.
"""

from __future__ import annotations

import os
import sys

from . import templates as T
from .harness import CODE_BASE, DATA, EBX, OPT_FUNC, OPT_X87, Build, StateGen, Test, hb
from .known import M1, MEM, STATUS, Allow, Known, tols
from .report import compared_nothing, parse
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


def endless(entry: int) -> str:
    """A lifted function that never returns, as a lifter bug could produce."""
    return f"void dt_{entry:08x}(rc::Cpu&) {{\n    for (;;) asm volatile(\"\");\n}}\n"


def main() -> int:
    store = ["mov dword ptr [ebx], eax"]
    code = [f"mov dword ptr [{CODE_BASE:#x}], eax"]
    fst = [f"fst dword ptr [{hb(M1)}]"]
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
        (shld_test(Allow(STATUS)), (0, 0, 0, 0, 0, 4), False),
        (shld_test(None), (0, 4, 0, 0, 0, 0), False),
        (Test(T.t_plain(code), "self", "trap", "store into the code, both sides fault", StateGen(), nstates=4),
         (0, 0, 4, 0, 0, 0), True),
        (Test(T.t_plain(code), "self", "trap", "store into the code, a trap is expected", StateGen(), nstates=4,
              traps=True), (0, 0, 4, 0, 0, 0), False),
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
    ]
    tests = [c[0] for c in cases]
    for k, t in enumerate(tests):
        t.tid = k
    snippets = list(dict.fromkeys(t.snip for t in tests))
    b = Build(ROOT, os.path.join(ROOT, "build", "difftest-selfcheck"), 1)
    code_bin = b.assemble(snippets)
    funcs = b.lift(code_bin, snippets)
    for t in tests:
        if t.desc.startswith("lifted "):
            funcs[t.snip.entry] = endless(t.snip.entry)
    exe = b.compile(code_bin, funcs)
    fails, _, _, res = parse(b.run(exe, tests, 4, 1))
    bad = 0
    for t, want, none, *texts in cases:
        got = res.get(t.tid)
        ok = got == want and compared_nothing(t, got) == none and all(x in f for x in texts for f in fails[t.tid])
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {t.desc}: {got} (expected {want}, compared nothing: {none})")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
