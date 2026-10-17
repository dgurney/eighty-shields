"""Checks the tester's own bookkeeping: which states count as compared, and
that a test that compares nothing fails.

    cd tools && .venv/bin/python -m recomp.tests.selfcheck

Runs a few tests with known outcomes through the real harness and driver.
"""

from __future__ import annotations

import os
import sys

from . import templates as T
from .harness import CODE_BASE, DATA, EBX, OPT_LIMIT, Build, StateGen, Test
from .report import compared_nothing, parse

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))


def first_states_hit_code(n: int):
    """ebx points at the (read-only) code in the first `n` states, into the
    data region after that."""
    count = [0]

    def f(rng, st):
        st.regs[EBX] = CODE_BASE if count[0] < n else DATA + 0x100
        count[0] += 1

    return f


def main() -> int:
    store = ["mov dword ptr [ebx], eax"]
    code = [f"mov dword ptr [{CODE_BASE:#x}], eax"]
    # (test, expected (passed, failed, trapped, inconclusive, unicorn-wrong), expected compared_nothing)
    cases = [
        (Test(T.t_plain(code), "self", "trap", "store into the code, both sides fault", StateGen(), nstates=4),
         (0, 0, 4, 0, 0), True),
        (Test(T.t_plain(code), "self", "trap", "store into the code, a trap is expected", StateGen(), nstates=4,
              traps=True), (0, 0, 4, 0, 0), False),
        (Test(T.t_plain(["2:", "jmp 2b"]), "self", "loop", "endless loop: Unicorn's limit", StateGen(),
              opts=OPT_LIMIT, nstates=3), (0, 0, 0, 3, 0), True),
        (Test(T.t_plain(store), "self", "reserve", "reserve states run until one is compared",
              StateGen([first_states_hit_code(6)]), nstates=4, reserve=8), (1, 0, 6, 0, 0), False),
        (Test(T.t_plain(store), "self", "reserve", "reserve states do not run after a compared state",
              StateGen([first_states_hit_code(0)]), nstates=4, reserve=8), (4, 0, 0, 0, 0), False),
        (Test(T.t_plain(["mov eax, dword ptr [0xfffffffe]"]), "self", "wrap", "load that wraps around 4 GiB",
              StateGen(), nstates=4), (4, 0, 0, 0, 0), False),
    ]
    tests = [c[0] for c in cases]
    for k, t in enumerate(tests):
        t.tid = k
    snippets = list(dict.fromkeys(t.snip for t in tests))
    b = Build(ROOT, os.path.join(ROOT, "build", "difftest-selfcheck"), 1)
    code_bin = b.assemble(snippets)
    exe = b.compile(code_bin, b.lift(code_bin, snippets))
    _, _, res = parse(b.run(exe, tests, 4, 1))
    bad = 0
    for t, want, none in cases:
        got = res.get(t.tid)
        ok = got == want and compared_nothing(t, got) == none
        bad += not ok
        print(f"{'ok  ' if ok else 'FAIL'} {t.desc}: {got} (expected {want}, compared nothing: {none})")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
