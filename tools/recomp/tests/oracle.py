"""The Rust tester's proof of equivalence, for as long as both exist
(tools/tester/crates/gen/PORTING.md): with DIFFTEST_ORACLE=<dir> a run stops
after assembling its tests, and writes for each test its digests in the form
`civ3-gen --digest` does, and with DIFFTEST_ORACLE_LIFT=1 what Build.lift
gives. DIFFTEST_ORACLE_STATE=<tid>:<k> also writes that state's wire bytes.
"""

from __future__ import annotations

import gc
import hashlib
import io
import multiprocessing
import os
import sys
import time

from .harness import Build, Test, copies_of, state_count
from .known import spec_lines
from .state import write_state

_ARGS = None


def head_lines(b: Build, t: Test) -> list[str]:
    head = b.head(t)
    if t.suite == "overrides" and not t.desc.startswith("hand-written "):
        head.append(" ".join(["Z"] + [f"{a:x}" for a in b.masked_readers(t)]))
    for v in t.variants:
        head.append(f"D {v.tid:x} " + " ".join(f"{a.entry:x} {c.entry:x}" for a, c in v.redirect))
        if v.known:
            head += spec_lines(v.known.allow, v.places, copies_of(t.snip))
    return head


def state_bytes(st) -> bytes:
    f = io.BytesIO()
    write_state(f, st)
    for input_, why, edge in st.ranges:
        f.write(f"R {input_}\t{why}\t{int(edge)}\n".encode())
    return f.getvalue()


def _digest(part: tuple[int, int]) -> bytes:
    b, nstates, seed, tests = _ARGS
    out = bytearray()
    for t in tests[part[0]:part[1]]:
        n = t.nstates or nstates
        end = 0 if t.variant_of else n + t.reserve
        snip = hashlib.sha256("\n".join(t.snip.lines).encode()).hexdigest()
        head = hashlib.sha256("\n".join(head_lines(b, t)).encode()).hexdigest()
        out += f"T {t.tid:x}\t{t.suite}\t{t.group}\t{t.desc}\t{snip}\t{head}\t{end:x}\n".encode()
        rng = t.state_rng(seed)
        for k in range(end):
            st = (t.reserve_gen if k >= n and t.reserve_gen else t.gen).make(rng, k)
            out += hashlib.sha256(state_bytes(st)).digest()
    return bytes(out)


def run(b: Build, tests: list[Test], code: bytes, snippets, hand_written, named, nstates: int, seed: int,
        jobs: int) -> int:
    global _ARGS
    out = os.environ["DIFFTEST_ORACLE"]
    os.makedirs(out, exist_ok=True)
    _ARGS = (b, nstates, seed, tests)
    t0 = time.time()
    want = os.environ.get("DIFFTEST_ORACLE_STATE")
    if want:
        tid, k = want.split(":")
        t = tests[int(tid, 16)]
        n = t.nstates or nstates
        rng = t.state_rng(seed)
        for j in range(int(k, 16) + 1):
            st = (t.reserve_gen if j >= n and t.reserve_gen else t.gen).make(rng, j)
        with open(os.path.join(out, f"state-{want.replace(':', '-')}.py.bin"), "wb") as f:
            f.write(state_bytes(st))
        return 0
    gc.collect()
    gc.freeze()
    parts = [(k, k + 64) for k in range(0, len(tests), 64)]
    nst = sum(0 if t.variant_of else state_count(t, nstates) for t in tests)
    with multiprocessing.get_context("fork").Pool(jobs) as pool, open(os.path.join(out, "digest.bin"), "wb") as f:
        for data in pool.imap(_digest, parts, chunksize=1):
            f.write(data)
    print(f"oracle: {len(tests)} tests, {nst} states digested in {time.time() - t0:.1f}s", file=sys.stderr)
    if os.environ.get("DIFFTEST_ORACLE_LIFT"):
        from ..testlift import write_lifted
        t1 = time.time()
        funcs = b.lift(code, snippets, hand_written, named)
        print(f"oracle: lifted in {time.time() - t1:.1f}s", file=sys.stderr)
        write_lifted(os.path.join(out, "lifted.bin"), funcs, b.lift_warnings, b.prog)
    return 0
