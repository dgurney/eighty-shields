"""Checks the tester's own bookkeeping: which states count as compared,
that a test that compares nothing fails, that a known difference allows
exactly what its entry says, which NaNs in memory compare equal, which
lifter warnings fail a run, that objects are rebuilt when a header they
include changes, that the flag-passing edge cases catch lifter bugs planted
in them, that the overrides suite catches bugs planted in hand-written
functions, and the static checks of assumptions.py.

    cd tools && .venv/bin/python -m recomp.tests.selfcheck

Runs a few tests with known outcomes through the real harness and driver.
"""

from __future__ import annotations

import contextlib
import os
import random
import re
import struct
import sys
import time
from collections import defaultdict
from unittest import mock

import iced_x86 as ix

from ..cfg import Program, RecompileError
from ..emit import analyze_flags
from ..lift import FLAGS, FunctionLifter
from . import harness, known, templates as T
from .assumptions import Checker, Precision, flag_lifters
from .gen_edge import Edge
from .gen_forms import game_release
from .harness import (CODE_BASE, DATA, EBX, OPT_FUNC, OPT_NAN_MEM, OPT_X87, Build, Snippet, StateGen, Test,
                      check_warnings, default_build_dir, hb)
from .known import FP_RANGE, M1, MEM, STATUS, Allow, Known, tols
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
    t.known = Known("", "", allow, 0, 0) if allow else None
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
    t.known = Known("", "", allow, 0, 0) if allow else None
    return t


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


def main() -> int:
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
    tests = [c[0] for c in cases]
    for k, t in enumerate(tests):
        t.tid = k
    snippets = list(dict.fromkeys(s for t in tests for s in [t.snip] + t.snip.deps))
    # A build directory per release, as the tester's, so that both
    # releases' self-checks can run at once.
    game = game_dir()
    release = game_release(game) if os.path.isdir(os.path.join(game, "Conquests")) else "none"
    b = Build(ROOT, default_build_dir(ROOT, f"difftest-selfcheck-{release}"), len(os.sched_getaffinity(0)))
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
    bad += check_override_bugs(b)
    return 1 if bad else 0


def game_dir() -> str:
    return os.environ.get("CIV3_DIR", os.path.join(ROOT, "game_steam"))


def report(ok: bool, what: str, detail: object = "") -> int:
    print(f"{'ok  ' if ok else 'FAIL'} {what}" + (f": {detail}" if detail != "" else ""))
    return int(not ok)


def check_lift_warnings(b: Build) -> int:
    """Flags read after div and lift errors a known difference allows are
    expected; other lift errors fail the run, and flags read after an
    indirect call are a recompiler error."""
    cases = [
        ("flags read after div", T.t_setcc(["div ebx"], {"cf", "pf", "zf", "sf", "of"})[0], None, True),
        ("shld r16, its trap allowed", T.t_plain(["shld ax, bx, 3"]), Known("", "", Allow(STATUS), 0, 0), True),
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
RANDOM_INT = """#include "civ3/view.h"
CIV3_HAND_WRITTEN(random_step);
CIV3_HAND_WRITTEN(_ftol);
CIV3_THISCALL(random_int, 1) {{
	const uint32_t limit = A(0) & {mask};
	if constexpr (civ3::release_is_gog) {{
		civ3::call(c, civ3_random_step, {{}}, civ3::entries::random_int + 0x5);
		rc::wr32(c.mem, c.esp + 4, limit);
		{multiply}
		civ3::call(c, civ3__ftol, {{}}, civ3::entries::random_int + 0x1d);
		return c.eax;
	}}
	const uint32_t frame = civ3::enter_frame(c, 0x50);
	rc::wr32(c.mem, frame - 4, c.ecx);
	rc::wr32(c.mem, frame - 8, limit);
	rc::wrf64(c.mem, frame - 0x10, limit);
	civ3::call(c, civ3_random_step, {{}}, civ3::entries::random_int + 0x25);
	{multiply}
	civ3::call(c, civ3__ftol, {{}}, civ3::entries::random_int + 0x2d);
	civ3::leave_frame(c);
	return c.eax;
}}"""

# _ftol, with its conversion and its pop planted.
FTOL = """CIV3_REGISTERS(_ftol) {{
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	c.esp -= 0xC;
	const uint16_t cw = c.fpu.cw;
	rc::wr16(c.mem, c.ebp - 2, cw);
	rc::wr16(c.mem, c.ebp - 4, cw | 0xC00);
	const auto r = static_cast<uint64_t>({convert});
	{pop}
	rc::wr64(c.mem, c.ebp - 0xC, r);
	c.eax = static_cast<uint32_t>(r);
	c.edx = static_cast<uint32_t>(r >> 32);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
}}"""

# map_tile, with the count it compares the index with planted.
MAP_TILE = """#include "civ3/game/map.h"
CIV3_THISCALL(map_tile, 1) {{
	const civ3::Map map(c, c.ecx);
	const auto index = static_cast<int32_t>(A(0));
	c.edx = map.tiles().get();
	if (!map.tiles(){sign}) return civ3::globals::dummy_tile;
	civ3::push(c, c.esi);
	civ3::pop(c);
	if (index >= static_cast<int32_t>({count})) return civ3::globals::dummy_tile;
	return map.tiles()[static_cast<uint32_t>(index)].get();
}}"""

# tile_at, with its half of x and the mask of its index planted.
TILE_AT = """#include "civ3/game/map.h"
CIV3_HAND_WRITTEN(map_tile);
CIV3_CDECL(tile_at) {{
	const civ3::Map map = civ3::the_map(c);
	const uint32_t half_width = static_cast<uint32_t>(map.width() >> 1);
	const uint32_t index = (half_width * A(1) + ({x})) & {mask};
	c.ecx = map.addr;
	return civ3::call(c, civ3_map_tile, {{index}}, civ3::entries::tile_at + 0x26);
}}"""



def planted_source(path: str, *changes: tuple[str, str, int]) -> str:
    """The source file at `path` (from civ3/) with a bug planted: each `old`
    text changed to `new` in all of its `count` places (both releases' code
    where it is theirs), so that the bug is the planted function's only
    difference."""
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
    # The copy is compiled elsewhere: headers beside the file (crt/'s
    # c_locale.h) by their full path.
    here = os.path.dirname(os.path.join(ROOT, "civ3", path))
    return re.sub(r'^#include "([^/"]+)"', lambda m: f'#include "{os.path.join(here, m[1])}"', src, flags=re.M)


def planted_memory(*changes: tuple[str, str, int]) -> str:
    return planted_source(os.path.join("engine", "memory.cpp"), *changes)


def planted_math(*changes: tuple[str, str, int]) -> str:
    return planted_source(os.path.join("crt", "math.cpp"), *changes)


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
    ("strncpy", "pads one byte too few", """CIV3_CDECL(strncpy) {
	const uint32_t dst = A(0), n = A(2);
	const char* src = civ3::ptr(c, A(1));
	const uint32_t len = static_cast<uint32_t>(strnlen(src, n));
	std::memmove(civ3::ptr(c, dst), src, len);
	if (n > len) std::memset(civ3::ptr(c, dst + len), 0, n - len - 1);
	return dst;
}"""),
    ("strlen", "reads 4 bytes past the terminator", """CIV3_CDECL(strlen) {
	const uint32_t s = A(0);
	uint32_t p = s;
	c.ecx = s;
	for (; p & 3; ++p)
		if (!rc::rd8(c.mem, p)) return p - s;
	for (;; p += 4) {
		const uint32_t x = rc::rd32(c.mem, p);
		c.edx = x + 0x7EFEFEFFu;
		if (!((~x ^ c.edx) & 0x81010100u)) continue;
		for (uint32_t k = 0; k < 4; ++k)
			if (!(x >> 8 * k & 0xFF)) {
				static_cast<const volatile char*>(civ3::ptr(c, 0))[p + k + 4];
				return p + k - s;
			}
	}
}"""),
    ("strncmp", "compares the bytes as signed", planted_crt("string.cpp", (
        "c.ecx = sign(std::strncmp(civ3::ptr(c, A(0)), civ3::ptr(c, A(1)), A(2)));",
        """const signed char* a = civ3::ptr<signed char>(c, A(0));
	const signed char* b = civ3::ptr<signed char>(c, A(1));
	c.ecx = 0;
	for (uint32_t k = 0; k < A(2); ++k)
		if (a[k] != b[k] || !a[k]) {
			c.ecx = sign(a[k] - b[k]);
			break;
		}""", 1))),
    ("strcmp", "clobbers esi", """CIV3_CDECL(strcmp) {
	const int r = std::strcmp(civ3::ptr(c, A(0)), civ3::ptr(c, A(1)));
	c.esi = 0;
	return r < 0 ? 0xFFFFFFFFu : r > 0;
}"""),
    ("_alldiv", "pops no arguments", planted_crt("int64.cpp", ("CIV3_STDCALL64(_alldiv, 4)",
                                                              "CIV3_STDCALL64(_alldiv, 0)", 1))),
    ("_aulldiv", "returns 0 for a zero divisor", """CIV3_STDCALL64(_aulldiv, 4) { return A64(2) ? A64(0) / A64(2) : 0; }"""),
    ("_allshl", "masks the count to 6 bits", planted_crt("int64.cpp", (
        "set_regs64(c, n < 64 ? regs64(c) << n : 0);", "set_regs64(c, regs64(c) << (n & 63));", 1))),
    ("rand", "keeps its state in host memory", """CIV3_HAND_WRITTEN(_getptd);
CIV3_CDECL(rand) {
	static uint32_t state = 1;
	civ3::call(c, civ3__getptd);
	state = state * 214013u + 2531011u;
	return state >> 16 & 0x7FFF;
}"""),
    ("srand", "returns the seed", """CIV3_HAND_WRITTEN(_getptd);
CIV3_CDECL(srand) {
	rc::wr32(c.mem, civ3::call(c, civ3__getptd, {}, civ3::entries::srand + 5) + 0x14, A(0));
	c.ecx = A(0);
	return A(0);
}"""),
    ("tolower", "folds the argument's low byte", planted_crt("ctype.cpp", (
        "pushed(c, {c.ebx});\n\treturn to_lower(A(0));",
        "pushed(c, {c.ebx});\n\treturn to_lower(A(0) & 0xFF) + (A(0) & ~0xFFu);", 1))),
    ("_strnicmp", "compares the bytes as signed", planted_crt("string.cpp", (
        "c.ecx = x < y ? 0xFFFFFFFFu : 1;",
        "c.ecx = static_cast<int8_t>(x) < static_cast<int8_t>(y) ? 0xFFFFFFFFu : 1;", 1))),
    ("_strnicmp", "folds the letters to upper case", planted_crt("string.cpp", (
        "civ3::crt::to_lower(a[k]), y = civ3::crt::to_lower(b[k]);",
        "civ3::crt::to_upper(a[k]), y = civ3::crt::to_upper(b[k]);", 1))),
    ("_toupper_lk", "folds the argument's low byte", planted_crt("ctype.cpp", (
        "pushed(c, {c.ebp, c.ecx, c.ebx});\n\treturn to_upper(A(0));",
        "pushed(c, {c.ebp, c.ecx, c.ebx});\n\treturn to_upper(A(0) & 0xFF) + (A(0) & ~0xFFu);", 1))),
    ("isspace", "reads the table's high byte", planted_crt("ctype.cpp", (
        "return ctype_byte(c, A(0)) & space;",
        "return rc::rd8(c.mem, rc::rd32(c.mem, civ3::globals::_pctype) + 2 * A(0) + 1) & space;", 1))),
    ("strtok", "keeps its position in host memory", planted_crt(
        "string.cpp", ("constexpr uint32_t token = 0x18;", "constexpr uint32_t token = 0x18;\nuint32_t next;", 1),
        ("c.edx = string ? string : rc::rd32(c.mem, ptd + token);", "c.edx = string ? string : next;", 1),
        ("rc::wr32(c.mem, ptd + token, c.edx);", "next = c.edx;", 1))),
    ("strtoul", "saturates without setting errno", planted_crt("convert.cpp", (
        "wr(civ3::call(c, civ3__errno, {}, self + 0x1b7), erange);", "", 1))),
    ("qsort", "compares the pivot with the element, not the element with the pivot", planted_crt("qsort.cpp", (
        "compare(c, rd(c, comp), c.eax, c.ebx, self + 0xa8) <= 0",
        "compare(c, rd(c, comp), c.ebx, c.eax, self + 0xa8) >= 0", 1))),
    ("qsort", "compares the parts' sizes as unsigned", planted_crt("qsort.cpp", (
        "if (static_cast<int32_t>(c.ecx) >= static_cast<int32_t>(c.edx)) {", "if (c.ecx >= c.edx) {", 1))),
    ("shortsort", "leaves its argument slot of hi alone", planted_crt(
        "qsort.cpp", ("wr(c, first, c.eax);", "const uint32_t lo_width = c.eax;", 1),
        ("for (c.esi = rd(c, first);", "for (c.esi = lo_width;", 1))),
    ("_mtinitlocks", "initializes the heap lock before the exit lock", """CIV3_CDECL(_mtinitlocks) {
	civ3::push(c, c.esi);
	c.esi = rc::rd32(c.mem, civ3::imports::InitializeCriticalSection);
	uint32_t r = 0, ret = civ3::entries::_mtinitlocks + 0xf;
	for (const uint32_t lock : {0x11u, 9u, 0xDu, 1u}) {
		r = civ3::call_indirect(c, c.esi, {rc::rd32(c.mem, civ3::globals::_locktable + 4 * lock)}, ret);
		ret += 8;
	}
	c.esi = civ3::pop(c);
	return r;
}"""),
    ("_lock", "does not free the block another thread's lock made unneeded", """CIV3_RECOMPILED(malloc);
CIV3_RECOMPILED(_amsg_exit);
CIV3_HAND_WRITTEN(_unlock);
CIV3_CDECL(_lock) {
	constexpr uint32_t self = civ3::entries::_lock;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.esi);
	c.esi = civ3::globals::_locktable + 4 * A(0);
	if (!rc::rd32(c.mem, c.esi)) {
		civ3::push(c, c.edi);
		c.edi = civ3::call(c, civ3_malloc, {0x18}, self + 0x20);
		c.ecx = 0x18;
		if (!c.edi) {
			civ3::call(c, civ3__amsg_exit, {0x11}, self + 0x2e);
			c.ecx = 0x11;
		}
		civ3::call(c, civ3__lock, {0x11}, self + 0x36);
		if (!rc::rd32(c.mem, c.esi)) {
			civ3::call_import(c, civ3::imports::InitializeCriticalSection, {c.edi}, self + 0x43);
			rc::wr32(c.mem, c.esi, c.edi);
		}
		civ3::call(c, civ3__unlock, {0x11}, self + 0x54);
		c.ecx = 0x11;
		c.edi = civ3::pop(c);
	}
	const uint32_t r =
		civ3::call_import(c, civ3::imports::EnterCriticalSection, {rc::rd32(c.mem, c.esi)}, self + 0x5e);
	c.esi = civ3::pop(c);
	c.ebp = civ3::pop(c);
	return r;
}"""),
    ("_unlock", "leaves no saved ebp in its frame", """CIV3_CDECL(_unlock) {
	return civ3::call_import(c, civ3::imports::LeaveCriticalSection,
	                         {rc::rd32(c.mem, civ3::globals::_locktable + 4 * A(0))}, civ3::entries::_unlock + 0x13);
}"""),
    ("_unlock", "returns with another ecx", """CIV3_CDECL(_unlock) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const uint32_t r = civ3::call_import(c, civ3::imports::LeaveCriticalSection,
	                                     {rc::rd32(c.mem, civ3::globals::_locktable + 4 * A(0))});
	c.ebp = civ3::pop(c);
	c.ecx = A(0);
	return r;
}"""),
    ("_getptd", "loses the last error", """CIV3_RECOMPILED(calloc);
CIV3_RECOMPILED(_amsg_exit);
CIV3_HAND_WRITTEN(_initptd);
CIV3_CDECL(_getptd) {
	constexpr uint32_t self = civ3::entries::_getptd;
	const uint32_t index = rc::rd32(c.mem, civ3::globals::__tlsindex);
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edi = civ3::call_import(c, civ3::imports::GetLastError, {}, self + 0x8);
	c.esi = civ3::call_import(c, civ3::imports::TlsGetValue, {index}, self + 0x16);
	if (!c.esi) {
		c.esi = civ3::call(c, civ3_calloc, {1, 0x74}, self + 0x25);
		c.ecx = 0x74;
		if (c.esi && civ3::call_import(c, civ3::imports::TlsSetValue, {index, c.esi}, self + 0x3a)) {
			civ3::call(c, civ3__initptd, {c.esi}, self + 0x44);
			c.ecx = c.esi;
			const uint32_t id = civ3::call_import(c, civ3::imports::GetCurrentThreadId, {}, self + 0x4b);
			rc::wr32(c.mem, c.esi + 4, 0xFFFFFFFFu);
			rc::wr32(c.mem, c.esi, id);
		} else {
			civ3::call(c, civ3__amsg_exit, {0x10}, self + 0x5a);
			c.ecx = 0x10;
		}
	}
	// No SetLastError: civ3::call_import's push and return address stay.
	civ3::push(c, c.edi);
	civ3::push(c, self + 0x62);
	c.esp += 8;
	const uint32_t ptd = c.esi;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return ptd;
}"""),
    ("_mtinit", "keeps a failed TLS index from TlsAlloc out of the global", """CIV3_RECOMPILED(calloc);
CIV3_HAND_WRITTEN(_mtinitlocks);
CIV3_HAND_WRITTEN(_initptd);
CIV3_CDECL(_mtinit) {
	constexpr uint32_t self = civ3::entries::_mtinit;
	civ3::push(c, c.esi);
	civ3::call(c, civ3__mtinitlocks, {}, self + 0x6);
	const uint32_t index = civ3::call_import(c, civ3::imports::TlsAlloc, {}, self + 0xc);
	uint32_t r = 0;
	if (index != 0xFFFFFFFFu) {
		rc::wr32(c.mem, civ3::globals::__tlsindex, index);
		c.esi = civ3::call(c, civ3_calloc, {1, 0x74}, self + 0x1f);
		c.ecx = 0x74;
		if (c.esi && civ3::call_import(c, civ3::imports::TlsSetValue, {index, c.esi}, self + 0x34)) {
			civ3::call(c, civ3__initptd, {c.esi}, self + 0x3e);
			c.ecx = c.esi;
			const uint32_t id = civ3::call_import(c, civ3::imports::GetCurrentThreadId, {}, self + 0x45);
			rc::wr32(c.mem, c.esi + 4, 0xFFFFFFFFu);
			rc::wr32(c.mem, c.esi, id);
			civ3::push(c, 1);
			r = civ3::pop(c);
		}
	}
	c.esi = civ3::pop(c);
	return r;
}"""),
    ("_hw_cw", "swaps rounding down and up", """CIV3_CDECL(_hw_cw) {
	const uint32_t a = A(0);
	civ3::push(c, c.ebx);
	civ3::push(c, c.esi);
	uint32_t r = 0;
	if (a & 0x10) {
		civ3::push(c, 1);
		r = civ3::pop(c);
	}
	if (a & 4) r |= 8;
	if (a & 8) r |= 4;
	if (a & 2) r |= 0x10;
	if (a & 1) r |= 0x20;
	if (a & 0x80000) r |= 2;
	const uint32_t rcs[] = {0, 0x800, 0x400, 0xC00};
	r |= rcs[a >> 8 & 3];
	if (!(a & 0x30000)) r |= 0x300;
	else if ((a & 0x30000) == 0x10000) r |= 0x200;
	if (a & 0x40000) r |= 0x1000;
	c.esp += 8;
	c.ecx = a & 0x30000;
	c.edx = 0x300;
	return r;
}"""),
    ("_ms_p5_test_fdiv", "compares on the host, leaving the x87's condition codes", """CIV3_CDECL(_ms_p5_test_fdiv) {
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	const volatile double divisor = 3145727.0, dividend = 4195835.0;
	const double result = dividend - dividend / divisor * divisor;
	rc::wrf64(c.mem, c.ebp - 8, divisor);
	rc::wrf64(c.mem, c.ebp - 0x10, dividend);
	rc::wrf64(c.mem, c.ebp - 0x18, result);
	c.ebp = civ3::pop(c);
	return result > 1.0;
}"""),
    ("_fpmath", "leaves the x87's exception flags", """CIV3_RECOMPILED(_cfltcvt_init);
CIV3_HAND_WRITTEN(_ms_p5_mp_test_fdiv);
CIV3_HAND_WRITTEN(_setdefaultprecision);
CIV3_CDECL(_fpmath) {
	constexpr uint32_t self = civ3::entries::_fpmath;
	civ3::call(c, civ3__cfltcvt_init, {}, self + 0x5);
	rc::wr32(c.mem, civ3::globals::_adjust_fdiv, civ3::call(c, civ3__ms_p5_mp_test_fdiv, {}, self + 0xa));
	return civ3::call(c, civ3__setdefaultprecision, {}, self + 0x14);
}"""),
    ("__initstdio", "takes OS handle 0 for one", """CIV3_RECOMPILED(calloc);
CIV3_RECOMPILED(_amsg_exit);
CIV3_CDECL(__initstdio) {
	constexpr uint32_t self = civ3::entries::__initstdio, iob = civ3::globals::_iob;
	c.eax = rc::rd32(c.mem, civ3::globals::_nstream);
	civ3::push(c, c.esi);
	civ3::push(c, 20);
	c.esi = civ3::pop(c);
	if (!c.eax) {
		c.eax = 0x200;
		rc::wr32(c.mem, civ3::globals::_nstream, c.eax);
	} else if (static_cast<int32_t>(c.eax) < static_cast<int32_t>(c.esi)) {
		c.eax = c.esi;
		rc::wr32(c.mem, civ3::globals::_nstream, c.eax);
	}
	uint32_t piob = civ3::call(c, civ3_calloc, {c.eax, 4}, self + 0x27);
	civ3::pop_ecx(c);
	rc::wr32(c.mem, civ3::globals::__piob, piob);
	if (!piob) {
		rc::wr32(c.mem, civ3::globals::_nstream, c.esi);
		piob = civ3::call(c, civ3_calloc, {c.esi, 4}, self + 0x40);
		civ3::pop_ecx(c);
		rc::wr32(c.mem, civ3::globals::__piob, piob);
		if (!piob) {
			civ3::call(c, civ3__amsg_exit, {0x1a}, self + 0x52);
			civ3::pop_ecx(c);
		}
	}
	c.ecx = 0;
	c.eax = iob;
	do {
		c.edx = rc::rd32(c.mem, civ3::globals::__piob);
		rc::wr32(c.mem, c.ecx + c.edx, c.eax);
		c.eax += 0x20;
		c.ecx += 4;
	} while (static_cast<int32_t>(c.eax) < static_cast<int32_t>(iob + 20 * 0x20));
	c.ecx = 0;
	c.edx = iob + 0x10;
	do {
		c.esi = rc::rd32(c.mem, civ3::globals::__pioinfo + 4 * (static_cast<int32_t>(c.ecx) >> 5));
		c.eax = rc::rd32(c.mem, c.esi + (c.ecx & 31) * 0x24);
		if (c.eax == 0xFFFFFFFFu) rc::wr32(c.mem, c.edx, 0xFFFFFFFFu);
		c.edx += 0x20;
		++c.ecx;
	} while (static_cast<int32_t>(c.edx) < static_cast<int32_t>(iob + 0x10 + 3 * 0x20));
	c.esi = civ3::pop(c);
	return c.eax;
}"""),
    ("_setdefaultprecision", "sets 64-bit precision", """CIV3_HAND_WRITTEN(_controlfp);
CIV3_CDECL(_setdefaultprecision) {
	const uint32_t r = civ3::call(c, civ3__controlfp, {0, 0x30000}, civ3::entries::_setdefaultprecision + 0xf);
	civ3::pop_ecx(c);
	return r;
}"""),
    ("_wincmdln", "keeps the blanks after the program's name", """CIV3_RECOMPILED(__initmbctable);
CIV3_RECOMPILED(_ismbblead);
CIV3_CDECL(_wincmdln) {
	constexpr uint32_t self = civ3::entries::_wincmdln;
	if (!rc::rd32(c.mem, civ3::globals::__mbctype_initialized)) civ3::call(c, civ3___initmbctable, {}, self + 0xe);
	civ3::push(c, c.esi);
	c.esi = rc::rd32(c.mem, civ3::globals::_acmdln);
	uint8_t ch = rc::rd8(c.mem, c.esi);
	if (ch == '"') {
		for (;;) {
			ch = rc::rd8(c.mem, ++c.esi);
			if (ch == '"' || ch == 0) break;
			c.eax = ch;
			const uint32_t lead = civ3::call(c, civ3__ismbblead, {ch}, self + 0x30);
			civ3::pop_ecx(c);
			if (lead) ++c.esi;
		}
		if (rc::rd8(c.mem, c.esi) == '"') ++c.esi;
	} else if (ch > ' ') {
		do ++c.esi;
		while (rc::rd8(c.mem, c.esi) > ' ');
	}
	const uint32_t p = c.esi;
	c.esi = civ3::pop(c);
	return p;
}"""),
    ("strlen", "leaves the host's ecx and edx", """CIV3_CDECL(strlen) { return static_cast<uint32_t>(std::strlen(civ3::ptr(c, A(0)))); }"""),
    ("xcptlookup", "looks at one entry past the table", """CIV3_CDECL(xcptlookup) {
	const uint32_t xcptnum = A(0), table = A(1);
	const uint32_t count = rc::rd32(c.mem, civ3::globals::_XcptActTabCount) + 1;
	civ3::push(c, c.esi);
	civ3::push(c, c.edi);
	c.edx = table;
	c.esi = xcptnum;
	uint32_t p = table;
	if (rc::rd32(c.mem, p) != xcptnum) {
		c.edi = table + count * 12;
		do p += 12;
		while (p < c.edi && rc::rd32(c.mem, p) != xcptnum);
	}
	c.ecx = table + (count - 1) * 12;
	c.edi = civ3::pop(c);
	c.esi = civ3::pop(c);
	return p < c.ecx + 12 && rc::rd32(c.mem, p) == xcptnum ? p : 0;
}"""),
    ("__inittime", "stores the time's dwords swapped", """CIV3_HAND_WRITTEN(_allmul);
CIV3_CDECL(__inittime) {
	constexpr uint32_t self = civ3::entries::__inittime;
	civ3::push(c, c.ebp);
	c.ebp = c.esp;
	civ3::push(c, c.ecx);
	civ3::push(c, c.ecx);
	const uint32_t time = c.ebp - 8;
	c.eax = time;
	civ3::push(c, c.esi);
	civ3::call_import(c, civ3::imports::GetSystemTimeAsFileTime, {time}, self + 0x10);
	civ3::call(c, civ3__allmul, {rc::rd32(c.mem, time + 4), 0, 0, 1}, self + 0x1e);
	c.ecx = rc::rd32(c.mem, time);
	c.eax += c.ecx;
	rc::wr32(c.mem, civ3::globals::_start_time, c.edx);
	rc::wr32(c.mem, civ3::globals::_start_time + 4, c.eax);
	c.esi = civ3::pop(c);
	c.esp = c.ebp;
	c.ebp = civ3::pop(c);
	return c.eax;
}"""),
    ("_cinit", "runs the constructors before the C initialisers", """CIV3_RECOMPILED(_initterm);
CIV3_CDECL(_cinit) {
	constexpr uint32_t self = civ3::entries::_cinit;
	c.eax = rc::rd32(c.mem, civ3::globals::_FPinit);
	if (c.eax) civ3::call_indirect(c, c.eax, {}, self + 0xb);
	civ3::push(c, civ3::globals::__xc_z);
	civ3::push(c, civ3::globals::__xc_a);
	civ3::call(c, civ3__initterm, {}, self + 0x1a);
	civ3::push(c, civ3::globals::__xi_z);
	civ3::push(c, civ3::globals::__xi_a);
	const uint32_t r = civ3::call(c, civ3__initterm, {}, self + 0x29);
	c.esp += 0x10;
	return r;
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
    ("is_multiplayer", "reads the state's low byte", """CIV3_CDECL(is_multiplayer) {
	const uint8_t s = static_cast<uint8_t>(rc::rd32(c.mem, civ3::globals::multiplayer_state));
	return s == 4 || s == 5;
}"""),
    ("is_multiplayer_host", "reads the state's low word", """CIV3_CDECL(is_multiplayer_host) {
	const uint16_t s = static_cast<uint16_t>(rc::rd32(c.mem, civ3::globals::multiplayer_state));
	return s == 4 || s == 2;
}"""),
    ("is_single_player", "is false while hosting", """CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_CDECL(is_single_player) {
	const uint32_t s = rc::rd32(c.mem, civ3::globals::multiplayer_state);
	civ3::call(c, civ3_is_multiplayer, {}, civ3::entries::is_single_player + 0x5);
	return s != 4 && s != 5 && s != 2;
}"""),
    ("is_single_player", "pushes the address of its call as the return address", planted_source(
        os.path.join("net", "multiplayer.cpp"), ("civ3::entries::is_single_player + 0x5", "civ3::entries::is_single_player", 1))),
    # The heap's (the heap test), each in Steam's code and in GOG's where
    # both have the function.
    ("_callnewh", "passes the handler another size", planted_heap(
        ("civ3::call_indirect(c, handler, {A(0)})", "civ3::call_indirect(c, handler, {A(0) + 1})", 1))),
    ("_nh_malloc", "gives up after the new handler freed something", planted_heap(
        ("!civ3::call(c, civ3__callnewh, {size}, self + 0x24)) return 0;",
         "(civ3::call(c, civ3__callnewh, {size}, self + 0x24), true)) return 0;", 1))),
    ("operator_new", "asks for no new handler", planted_heap(
        ("{A(0), 1}, civ3::entries::operator_new", "{A(0), 0}, civ3::entries::operator_new", 1))),
    ("free", "never merges with a free block before it, or (GOG's) frees nothing", planted_heap(
        ("const uint32_t prev_used = prev_size & 1;", "const uint32_t prev_used = 1;", 1),
        ("\tif (!block) return unlink_seh(c, r);", "\tif (block) return unlink_seh(c, r);", 1))),
    ("realloc", "grows into a block in use, or (GOG's) leaves the size unrounded", planted_heap(
        ("if (next_size & 1) return 0;", "if (next_size & 2) return 0;", 1),
        ("import_at(c, depth, civ3::imports::HeapReAlloc, {rd(c, g::_crtheap), 0, block, size}",
         "import_at(c, depth, civ3::imports::HeapReAlloc, {rd(c, g::_crtheap), 0, block, A(1)}", 1))),
    ("calloc", "asks for memory that is not zeroed", planted_heap(
        ("heap_zero_memory, size}", "0, size}", 2), ("{block, 0, product}", "{block, 0, product - 1}", 1))),
    ("_msize", "passes HeapSize a flag", planted_heap(
        ("HeapSize, {rd(c, g::_crtheap), 0, block}", "HeapSize, {rd(c, g::_crtheap), 1, block}", 1),
        ("{rd(c, g::_crtheap), 0, A(0)}", "{rd(c, g::_crtheap), 1, A(0)}", 1))),
    ("_heap_init", "destroys another heap, or (GOG's) keeps another choice", planted_heap(
        ("HeapDestroy, {rd(c, g::_crtheap)}", "HeapDestroy, {0}", 1),
        ("wr(c, g::__active_heap, chosen);", "wr(c, g::__active_heap, 3);", 1))),
    ("__sbh_alloc_block", "rounds a size of 16n + 9 one block up", planted_heap(
        ("const uint32_t size = (A(0) + 0x17) & ~0xfu;", "const uint32_t size = (A(0) + 0x18) & ~0xfu;", 1))),
    ("__sbh_free_block", "forgets which group it defers", planted_heap(
        ("wr(c, g::__sbh_indGroupDefer, index);", "", 1))),
    ("__sbh_alloc_new_group", "leaves another group in its local below the stack", planted_heap(
        ("civ3::leave(c, -8, group.addr);", "civ3::leave(c, -8, group.addr + 8);", 1))),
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
    ("_unlock_fhandle", "leaves the lock of the block's first handle", """CIV3_CDECL(_unlock_fhandle) {
	const uint32_t entries = rc::rd32(c.mem, civ3::globals::__pioinfo + 4 * (static_cast<int32_t>(A(0)) >> 5));
	return civ3::call_import(c, civ3::imports::LeaveCriticalSection, {entries + 0xC});
}"""),
    ("random_step", "takes the bits from the state before the step", """#include "civ3/view.h"
CIV3_THISCALL_ST0(random_step, 0) {
	const uint32_t self = c.ecx, old = rc::rd32(c.mem, self);
	rc::wr32(c.mem, self, old * 0x41C64E6Du + 0x3039u);
	const uint32_t bits = old >> 16 & 0x7FFF;
	if constexpr (civ3::release_is_gog) {
		rc::wr32(c.mem, c.esp - 4, bits);
		c.eax = rc::rd32(c.mem, self);
		c.ecx = bits;
		return bits * 0x1p-15;
	}
	const uint32_t frame = civ3::enter_frame(c, 0x4c);
	rc::wr32(c.mem, frame - 4, self);
	rc::wr32(c.mem, frame - 0xc, bits);
	rc::wr32(c.mem, frame - 8, 0);
	civ3::leave_frame(c);
	c.eax = c.edx = self;
	c.ecx = bits;
	return bits * 0x1p-15;
}"""),
    ("random_int", "multiplies in double precision whatever the precision control", RANDOM_INT.format(
        mask="0xFFFF", multiply="FST(0) = FST(0) * limit;")),
    ("random_int", "uses the limit's high word too", RANDOM_INT.format(
        mask="0xFFFFFFFF", multiply="rc::farith(c, 0, limit, '*', false);")),
    ("_ftol", "rounds to nearest instead of truncating", FTOL.format(
        convert="rc::fist_value<int64_t>(std::nearbyint(FST(0)))", pop="rc::fpop(c);")),
    ("_ftol", "leaves ST(0) on the stack", FTOL.format(convert="rc::fist_trunc<int64_t>(c, FST(0))", pop="")),
    ("map_tile", "reads the tile count as a dword", MAP_TILE.format(sign=" || index < 0",
                                                                    count="rc::rd32(c.mem, map.addr + 0x40)")),
    ("map_tile", "takes a negative index", MAP_TILE.format(sign="", count="map.tile_count()")),
    ("tile_at", "halves x before taking its low word", TILE_AT.format(x="A(0) >> 1 & 0xFFFF", mask="0xFFFF")),
    ("tile_at", "keeps the index's high word", TILE_AT.format(x="(A(0) & 0xFFFF) >> 1", mask="0xFFFFFFFF")),
    ("map_wrap_x", "wraps modulo the width", """#include "civ3/game/map.h"
CIV3_THISCALL(map_wrap_x, 1) {
	const civ3::Map map(c, c.ecx);
	const int32_t x = static_cast<int32_t>(A(0)), w = map.width();
	if (!(map.wrap_flags() & 1)) return A(0);
	c.edx = A(0);
	if (x < 0) return static_cast<uint32_t>(w + x);
	c.ecx = static_cast<uint32_t>(w);
	return static_cast<uint32_t>(x % w);
}"""),
    ("map_wrap_y", "tests the flag for wrapping x", """#include "civ3/game/map.h"
CIV3_THISCALL(map_wrap_y, 1) {
	const civ3::Map map(c, c.ecx);
	const int32_t y = static_cast<int32_t>(A(0)), h = map.height();
	if (!(map.wrap_flags() & 1)) return A(0);
	c.edx = A(0);
	if (y < 0) return static_cast<uint32_t>(h + y);
	c.ecx = static_cast<uint32_t>(h);
	return static_cast<uint32_t>(y >= h ? y - h : y);
}"""),
    ("map_in_bounds", "takes a coordinate on the far edge as in", """#include "civ3/game/map.h"
CIV3_THISCALL(map_in_bounds, 2) {
	const civ3::Map map(c, c.ecx);
	const auto x = static_cast<int32_t>(A(0)), y = static_cast<int32_t>(A(1));
	return x >= 0 && x <= map.width() && y >= 0 && y < map.height();
}"""),
    ("arena_alloc", "compares the sizes unsigned", planted_memory(
        ("if (arena.free() >= size) break;",
         "if (static_cast<uint32_t>(arena.free().get()) >= static_cast<uint32_t>(size)) break;", 1),
        ("if (arena.free() < size) {",
         "if (static_cast<uint32_t>(arena.free().get()) < static_cast<uint32_t>(size)) {", 1),
        ("} while (static_cast<int32_t>(c.eax) < size);", "} while (c.eax < static_cast<uint32_t>(size));", 1))),
    ("arena_alloc", "grows a fixed arena", planted_memory(
        ("if (arena.flags() & civ3::Arena::fixed) {", "if (arena.flags() & 0x80) {", 2))),
    ("arena_alloc", "shows the size asked for as the free bytes", planted_memory(
        ("c.ecx = static_cast<uint32_t>(arena.free().get());\n\tciv3::call(c, civ3_temp_str_append_int",
         "c.ecx = size;\n\tciv3::call(c, civ3_temp_str_append_int", 1),
        ("civ3::globals::str_free_size, static_cast<uint32_t>(arena.free().get())",
         "civ3::globals::str_free_size, c.ebx", 1))),
    ("arena_new", "clears object_arena when malloc fails", planted_memory(
        ("if (block) rc::wr32(c.mem, civ3::globals::object_arena, 0);",
         "rc::wr32(c.mem, civ3::globals::object_arena, 0);", 2))),
    ("arena_new", "shows its message with the caption for the text", planted_memory(
        ("abort_with(c, civ3::globals::str_out_of_heap, civ3::globals::str_aborting,",
         "abort_with(c, civ3::globals::str_aborting, civ3::globals::str_out_of_heap,", 1))),
    ("dataio_construct", "leaves the reserved field", planted_dataio(
        ("\tio.reserved() = 0;\n", "", 1))),
    ("dataio_set_block", "compares begin and last unsigned", planted_dataio(
        ("static_cast<int32_t>(begin) <= static_cast<int32_t>(last)", "begin <= last", 1))),
    ("dataio_serialize", "tests the whole flag", planted_dataio(
        ("const uint8_t write = static_cast<uint8_t>(A(0));", "const uint32_t write = A(0);", 1))),
    ("dataio_write", "writes the size with the header", planted_dataio(
        ("rc::wr32(c.mem, bytes + 4, static_cast<uint32_t>(io.size().get()));",
         "rc::wr32(c.mem, bytes + 4, static_cast<uint32_t>(io.size().get()) + DataIO::header);", 1))),
    ("dataio_read", "compares the FOURCCs' low bytes", planted_dataio(
        ("const bool same = io.fourcc() == c.eax;", "const bool same = (io.fourcc() & 0xFF) == (c.eax & 0xFF);", 1))),
    ("dataio_read", "copies a byte past the block from a longer record", planted_dataio(
        ("if (static_cast<int32_t>(c.eax) <= static_cast<int32_t>(c.ecx)) c.ecx = c.eax;",
         "if (static_cast<int32_t>(c.eax) <= static_cast<int32_t>(c.ecx) + 1) c.ecx = c.eax;", 1))),
    ("dataio_read", "returns the bytes it copied", planted_dataio(
        ("const uint32_t r = c.eax + DataIO::header;\n\t\t\t\tmovs(c, c.edi, bytes + DataIO::header, c.ecx);",
         "const uint32_t r = c.ecx + DataIO::header;\n\t\t\t\tmovs(c, c.edi, bytes + DataIO::header, c.ecx);", 1))),
    ("dataio_read", "copies as memmove does over an overlapping block", planted_dataio(
        ("\trc::rep_movs<uint32_t>(c, c.mem, c.eax, c.ecx, c.esi, c.edi);\n\tc.ecx = n & 3;\n"
         "\trc::rep_movs<uint8_t>(c, c.mem, c.eax, c.ecx, c.esi, c.edi);\n",
         "\tstd::memmove(c.mem + dst, c.mem + src, n);\n\tc.esi = src + n;\n\tc.edi = dst + n;\n\tc.ecx = 0;\n", 1))),
    ("dataio_fail", "takes the code without has_code", planted_dataio(
        ("c.esi = !has_code ? DataIO::system : code ? code : DataIO::past_end;",
         "c.esi = code ? code : DataIO::past_end;", 1))),
    ("floor", "rounds under the caller's control word", planted_math(
        ("civ3::push(c, rc::rd32(c.mem, cw));\n\tciv3::call(c, civ3__ctrlfp, {}, self + 0x18);",
         "civ3::push(c, c.fpu.cw);\n\tciv3::call(c, civ3__ctrlfp, {}, self + 0x18);", 1))),
    ("_handle_exc", "overflows to infinity rounding towards zero", planted_math(
        ("fld(c, rounding ? big : inf);", "fld(c, rounding == 0xC00 ? inf : rounding ? big : inf);", 1))),
    ("_sptype", "takes a signalling NaN for a quiet one", planted_math(
        ("if (c.ecx == 0x7FF8) r = push_pop(c, 3);", "if (c.ecx == 0x7FF8 || c.ecx == 0x7FF0 && lo) r = push_pop(c, 3);",
         1))),
    ("sin", "leaves the control word it computes under", planted_math(
        ("\trc::fldcw(c, cw);\n\tc.edx = civ3::pop(c);\n}", "\tc.edx = civ3::pop(c);\n}", 1))),
    ("_dosmaperr", "takes the last error of the EACCES range for EINVAL", planted_crt(
        "osfhandle.cpp", ("oserrno <= max_eacces_range", "oserrno < max_eacces_range", 1))),
    ("_read_lk", "keeps the CR of a CR LF in text mode", planted_crt(
        "lowio.cpp", ("\t\t\t\t\twr8(c, c.ebx++, lf);\n\t\t\t\t} else {",
                      "\t\t\t\t\twr8(c, c.ebx++, cr);\n\t\t\t\t} else {", 1))),
    ("_filbuf", "takes the end of the file for an error", planted_crt(
        "stdbuf.cpp", ("(n ? ioerr : ioeof)", "(n ? ioeof : ioerr)", 1))),
    ("_flsbuf", "seeks an appending handle to its start", planted_crt(
        "stdbuf.cpp", ("{c.ebx, 0, seek_end}, self + 0xd5", "{c.ebx, 0, 0}, self + 0xd5", 1))),
    ("_fseek_lk", "refuses SEEK_END", planted_crt(
        "stdio.cpp", ("origin != seek_cur && origin != seek_end", "origin != seek_cur", 1))),
    ("_isindst_lk", "takes a southern zone's winter for daylight time", planted_crt(
        "time.cpp", ("if (yday < end || yday > start) return 1;", "if (yday < end || yday > start) return 0;", 1))),
    ("__loctotime_t", "counts the leap days from 1900", planted_crt(
        "time.cpp", ("yday + static_cast<uint32_t>(s32(year - 1) >> 2)", "yday + static_cast<uint32_t>(s32(year) >> 2)",
                     1))),
    ("_findfirst", "keeps FILE_ATTRIBUTE_NORMAL", planted_crt(
        "fileops.cpp", ("attributes == file_attribute_normal ? 0 : attributes", "attributes", 1))),
    ("doexit", "skips the last function of the atexit table", planted_crt(
        "onexit.cpp", ("c.esi = rd(c, civ3::globals::__onexitend) - 4;",
                       "c.esi = rd(c, civ3::globals::__onexitend) - 8;", 1))),
    ("_onexit", "grows the atexit table by one entry, not 4", planted_crt(
        "onexit.cpp", ("civ3__msize, {first}) + 0x10;", "civ3__msize, {first}) + 4;", 1))),
    ("_NMSG_WRITE", "keeps a program name of 60 bytes whole", planted_crt(
        "message.cpp", ("if (c.eax > max_progname) {", "if (c.eax > max_progname + 1) {", 1))),
    ("raise", "leaves the FPE code of a SIGFPE it raises", planted_crt(
        "signal.cpp", ("\t\t\t\trc::wr32(c.mem, c.esi + ptd_tfpecode, fpe_explicitgen);\n", "", 1))),
    ("_setmbcp", "leaves the last byte of GetCPInfo's lead-byte ranges out", planted_crt(
        "mbctype.cpp", ("for (; c.eax <= c.edx; ++c.eax)", "for (; c.eax < c.edx; ++c.eax)", 1))),
    ("getSystemCP", "calls GetACP rather than jumping to it", planted_crt(
        "mbctype.cpp", ("rc::call_indirect(c, rd32(c, cp == mb_cp_oem ? civ3::imports::GetOEMCP : civ3::imports::GetACP));",
                        "civ3::call_import(c, cp == mb_cp_oem ? civ3::imports::GetOEMCP : civ3::imports::GetACP);", 1))),
    ("__crtLCMapStringA", "leaves the try level of its first allocation", planted_crt(
        "nls.cpp", ("\twr32(c, f - try_level, outside);\n\tif (!rd32(c, wide)) return done(0);",
                    "\tif (!rd32(c, wide)) return done(0);", 1))),
    ("__crtCompareStringA", "takes a lone lead byte for greater than an empty string", planted_crt(
        "nls.cpp", ("return result(lead(s1) ? cstr_equal : cstr_greater_than);", "return result(cstr_greater_than);", 1))),
    ("_unlock_fhandle", "returns 0, not the import's result", """CIV3_CDECL(_unlock_fhandle) {
	const uint32_t fh = A(0);
	const uint32_t entries = rc::rd32(c.mem, civ3::globals::__pioinfo + 4 * (static_cast<int32_t>(fh) >> 5));
	civ3::call_import(c, civ3::imports::LeaveCriticalSection, {entries + (fh & 31) * 0x24 + 0xC});
	return 0;
}"""),
    ("eh_vector_destructor_iterator", "destroys the elements from the first", planted_crt(
        "helpers.cpp", ("\trc::wr32(c.mem, array, rc::rd32(c.mem, array) + c.eax);\n", "", 1),
        ("\t\trc::wr32(c.mem, array, rc::rd32(c.mem, array) - c.esi);\n"
         "\t\tciv3::call_thiscall(c, rc::rd32(c.mem, dtor), rc::rd32(c.mem, array), {}, self + 0x45);\n",
         "\t\tciv3::call_thiscall(c, rc::rd32(c.mem, dtor), rc::rd32(c.mem, array), {}, self + 0x45);\n"
         "\t\trc::wr32(c.mem, array, rc::rd32(c.mem, array) + c.esi);\n", 1))),
    ("eh_vector_destructor_iterator", "pops no arguments", planted_crt(
        "helpers.cpp", ("CIV3_STDCALL(eh_vector_destructor_iterator, 4)", "CIV3_STDCALL(eh_vector_destructor_iterator, 0)",
                        1))),
    ("_chkstk", "returns with esp four bytes too high", planted_crt(
        "helpers.cpp", ("\tc.esp += 4; // its ret", "\tc.esp += 8; // its ret", 1))),
    # The DCL's (the dcl test, with the edge cases only).
    ("_lock_fhandle", "pushes the address of its call to EnterCriticalSection as the return address", planted_crt(
        "osfhandle.cpp", ("self + 0x5b", "self + 0x55", 1))),
    ("crc32", "inverts the CRC before", planted_dcl(
        ("uint32_t crc = rd32(c, A(2));", "uint32_t crc = ~rd32(c, A(2));", 1))),
    ("implode", "extends repetitions longer than 11 bytes, not 10", planted_dcl(
        ("if (len > 10) break;", "if (len > 11) break;", 1))),
    ("explode", "refuses data that ends right after the end code", planted_dcl(
        ("c.edi + c.ebx != 0x10e", "c.edi + c.ebx != 0x10f", 1))),
    ("explode", "saves ebp where waste_bits saves edi", planted_dcl(
        ("\tc.esi = rd32(c, e + 4);\n\tpush(c, c.edi);\n\tc.ebx = rd32(c, e + 8);",
         "\tc.esi = rd32(c, e + 4);\n\tpush(c, c.ebp);\n\tc.ebx = rd32(c, e + 8);", 1))),
    # The FLC decoder's (the flc test, with the edge cases only), each in
    # Steam's code and in GOG's.
    ("flc_delta_flc", "fills 128 words for a count of -128", planted_flc(
        ("const auto n = static_cast<int32_t>(sx8(0u - sx8(count)));",
         "const auto n = static_cast<int32_t>(0u - sx8(count));", 1),
        ("c.esi = sx8(c.ecx);", "c.esi = c.ecx & 0xFF;", 1))),
    ("flc_color", "leaves another count in its frame", planted_flc(
        ("\t\twr32(c, at_run, 0xFFFFFFFFu);\n", "", 1),
        ("wr32(c, at_left, bytes >= 16 ? bytes & 0xF : bytes);", "wr32(c, at_left, bytes);", 1))),
    ("flc_decode_frame", "counts every direction below, not the mask's", planted_flc(
        ("if (mask & 1u << (i & 31)) wr32(c, frame - 0xc, ++below);", "wr32(c, frame - 0xc, ++below);", 1),
        ("if (c.eax & c.ebp) ++c.edi;", "++c.edi;", 1))),
    ("flc_decode_frame", "decodes a direction's first frame into its own sprite, not the target's", planted_flc(
        ("civ3::call(c, civ3_flc_chunk, {c.eax, player.addr, target}, self + 0x11a);",
         "civ3::call(c, civ3_flc_chunk, {c.eax, player.addr, 0}, self + 0x11a);", 1),
        ("civ3::call(c, civ3_flc_chunk, {chunk, player.addr, c.eax}, self + 0xaf);",
         "civ3::call(c, civ3_flc_chunk, {chunk, player.addr, 0}, self + 0xaf);", 1))),
    # The text reader's, the search path's and the mapped file's (the text
    # test, with its edge cases only), each in Steam's code and in GOG's.
    ("text_reader_open", "does not go round from the start", planted_files(
        ("\t\t\tciv3::call(c, civ3_rewind, {c.eax}, at + 0x1e9);\n", "", 1),
        ("\t\t\tciv3::call(c, civ3_rewind, {}, at + 0x1cf);\n", "", 1))),
    ("text_reader_open", "compares keys with their case", planted_files(
        ("CIV3_HAND_WRITTEN(_stricmp);", "CIV3_HAND_WRITTEN(_stricmp);\nCIV3_HAND_WRITTEN(strcmp);", 1),
        ("civ3::call(c, civ3__stricmp, {c.edx, c.ecx}, at + 0x289)",
         "civ3::call(c, civ3_strcmp, {c.edx, c.ecx}, at + 0x289)", 1),
        ("civ3::call(c, civ3__stricmp, {c.eax, c.edx}, at + 0x233)",
         "civ3::call(c, civ3_strcmp, {c.eax, c.edx}, at + 0x233)", 1))),
    ("text_reader_open", "pushes the address of its call to _stricmp as the return address", planted_files(
        ("at + 0x289)", "at + 0x284)", 1), ("at + 0x233)", "at + 0x22e)", 1))),
    ("text_reader_read_line", "keeps the white space around a line", planted_files(
        ("\tciv3::call(c, civ3_string_trim, {c.eax}, at + 0x8c);\n", "", 1),
        ("\tciv3::call(c, civ3_string_trim, {}, at + 0x5d);\n", "", 1))),
    ("string_trim_end", "stops at the string's start", planted_files(
        ("\t\tc.eax = rd8(c, c.edx);\n", "\t\tif (c.edx < rd32(c, frame + 8)) break;\n\t\tc.eax = rd8(c, c.edx);\n", 1),
        ("\t\t\twr8(c, c.esi, 0);\n", "\t\t\twr8(c, c.esi, 0);\n\t\t\tif (c.esi <= s) break;\n", 1))),
    ("text_reader_construct", "returns with another ecx or edx", planted_files(
        ("\tc.eax = c.ecx = c.edx = reader.addr;\n", "\tc.eax = c.ecx = reader.addr;\n", 1),
        ("\tc.eax = c.ecx;\n\tc.ecx = 0;\n", "\tc.eax = c.ecx;\n", 1))),
    ("search_path_find", "never looks in the last folder", planted_files(
        ("search_try(c, frame, civ3::globals::search_path_last, 0x183, true) ? buffer : 0", "0", 1),
        ("search_try(c, civ3::globals::search_path_last, 0x228) ? buffer : 0", "0", 1))),
    ("mapped_file_open", "opens for random access when asked for sequential", planted_files(
        ("c.eax = rd32(c, flags) | sequential_scan;", "c.eax = rd32(c, flags) | random_access;", 1),
        ("(c.esi ? sequential_scan : random_access)", "random_access", 1))),
    # The PCX decoders' (the pcx test, with the edge cases and the lines),
    # each in Steam's code and in GOG's.
    ("pcx_decode8", "and pcx_decode16 take a run one pixel longer", planted_pcx(
        ("wr8(c, at_count, b & PcxHeader::run_count);", "wr8(c, at_count, (b & PcxHeader::run_count) + 1);", 2),
        ("c.eax = low8(c.eax, c.eax & PcxHeader::run_count);",
         "c.eax = low8(c.eax, (c.eax & PcxHeader::run_count) + 1);", 1),
        ("c.edx = low8(c.edx, c.edx & PcxHeader::run_count);",
         "c.edx = low8(c.edx, (c.edx & PcxHeader::run_count) + 1);", 1))),
    ("dotted_hline16", "pushes its unlock call's own address as its return address", planted_pcx(
        ("self, {0x163, 0, 0x193}, true);", "self, {0x163, 0, 0x18e}, true);", 1),
        ("unlock(c, surface, false, self + 0x1c1);", "unlock(c, surface, false, self + 0x1bc);", 1))),
    ("pcx_decode8", "loads a negative palette entry at its low byte", planted_pcx(
        ("if (static_cast<int32_t>(k) < 0) k = ((k - 1) | 0xFFFFFF00u) + 1;", "k &= 0xFF;", 1))),
    ("pcx_decode16", "leaves the try level at 0 around the palette's destructor", planted_pcx(
        ("wr32(c, try_level, 0xFFFFFFFFu);", "wr32(c, try_level, 0);", 2))),
    ("dotted_hline16", "converts through the other format's table", planted_pcx(
        ("const uint32_t table = c.edx ? civ3::call(c, civ3_palette_lut565, {}, self + ret[3])",
         "const uint32_t table = !c.edx ? civ3::call(c, civ3_palette_lut565, {}, self + ret[3])", 1),
        ("vcall(c, palette, jgl_palette::lut565, false, {}, self + ret[1]);",
         "vcall(c, palette, jgl_palette::lut555, false, {}, self + ret[1]);", 1))),
    # The engine surface's (the pcx test, with the surface's and the reader's
    # cases), each in Steam's code and in GOG's.
    ("surface_release", "leaves the links' names it frees in the surface", planted_surface(
        ("\t\t\tciv3::call(c, civ3_heap_free, {block}, self + 0xba);\n\t\t\ts.link_names()[i] = 0;\n",
         "\t\t\tciv3::call(c, civ3_heap_free, {block}, self + 0xba);\n", 1),
        ("\t\t\twr32(c, c.edi, 0);\n", "", 1))),
    ("surface_init", "keeps the surface's jgl flags when given others", planted_surface(
        ("\t\ts.jgl_flags() = flags;\n", "", 1),
        ("\t\ts.jgl_flags() = c.eax;\n", "", 1))),
    ("surface_create", "pushes its first call's return address for the delegate's", planted_surface(
        ("Surface::delegate_create, {}, self + 0x4c);", "Surface::delegate_create, {}, self + 0x3e);", 1),
        ("self + 0x35);", "self + 0x1d);", 1))),
    ("pcx_read", "adds the extension to a name with a dot", planted_surface(
        ("if (p == name) civ3::call(c, civ3_string_append", "civ3::call(c, civ3_string_append", 1),
        ("\t\t\t\textension = false;\n", "", 1))),
    ("pcx_read", "gives the jgl surface the list's palette without a palette mode", planted_surface(
        ("} else if ((c.eax = flags & 3)) {", "} else if ((c.eax = flags | 3)) {", 1),
        ("else if (!(c.eax & 3)) set = false;", "else if (false) set = false;", 1))),
    ("memmove", "copies forwards over a destination above its source", planted_crt(
        "string.cpp", ("\tstd::memmove(civ3::ptr(c, dst), civ3::ptr(c, src), n);\n",
                       "\tfor (uint32_t k = 0; k < n; ++k) rc::wr8(c.mem, dst + k, rc::rd8(c.mem, src + k));\n", 1))),
    ("strncat", "writes no terminator when the count runs out", planted_crt(
        "string.cpp", ("terminate:\n\trc::wr8(c.mem, d, 0);\n", "terminate:\n", 1))),
    ("_isctype", "looks 256 up in the table", planted_crt(
        "ctype.cpp", ("if (ch + 1 <= 0x100) {", "if (ch + 1 <= 0x101) {", 1))),
    ("atol", "saturates on overflow", planted_crt(
        "convert.cpp", ("total = total * 10 + ch - '0';",
                        "total = total > 214748364 ? 0x7FFFFFFF : total * 10 + ch - '0';", 1))),
    ("_cftoe2", "drops the hundreds of an exponent", planted_crt(
        "cvt.cpp", ("if (s32(c.ebx) >= 100) {", "if (s32(c.ebx) >= 1000) {", 1))),
    ("_fptostr", "rounds a 5 down", planted_crt("cvt.cpp", (">= '5'", "> '5'", 1))),
    ("_cfltcvt_init", "leaves _cropzeros out of the table", planted_crt(
        "cvt.cpp", ("\twr32(c, tab + 4, civ3::entries::_cropzeros);\n", "", 1))),
    ("_output", "keeps the 0 flag of an integer with a precision", planted_crt(
        "output.cpp", ("wr32(c, flags, rd32(c, flags) & ~fl_leadzero);", "", 1))),
    ("_vsnprintf", "terminates a full buffer", planted_crt(
        "output.cpp", ("\t\tc.ecx = rd32(c, c.esp - 4);\n\t}\n\tc.eax = c.esi;",
                       "\t\tc.ecx = rd32(c, c.esp - 4);\n\t\twr8(c, rd32(c, file + f_ptr), 0);\n\t}\n\tc.eax = c.esi;",
                       1))),
    ("I10_OUTPUT", "makes 22 digits", planted_crt(
        "ld12.cpp", ("if (s32(c.edi) > 21) c.edi = push_pop(c, 21);", "if (s32(c.edi) > 22) c.edi = push_pop(c, 22);",
                     1))),
    ("__strgtold12", "keeps 26 digits", planted_crt("ld12.cpp", ("if (rd32(c, manlen) < 25) {",
                                                                 "if (rd32(c, manlen) < 26) {", 2))),
    ("_RoundMan", "rounds a tie up", planted_crt("ld12.cpp", ("\t\tif (!zero) {", "\t\tif (zero || !zero) {", 1))),
    ("_input", "reads %d's first character without skipping white space", planted_crt(
        "input.cpp", ("if (c.esi == 'c' || c.esi == '{') {", "if (c.esi == 'c' || c.esi == '{' || c.esi == 'd') {",
                      1))),
    ("wctomb", "takes 0x100 for a byte", planted_crt("wchar.cpp", ("<= 0xFF", "<= 0x100", 1))),
]


def check_override_bugs(b: Build) -> int:
    """The overrides suite (gen_overrides) passes the recompiled originals and
    fails each hand-written function with a planted bug. A function with
    several bugs is built once for each, in rounds, and one apart from the
    planted functions it calls or that call it; the functions they call are
    civ3/'s."""
    from .dcl import NAMES as DCL_NAMES
    from .flc import NAMES as FLC_NAMES
    from .pcx import NAMES as PCX_NAMES
    from .text import NAMES as TEXT_NAMES
    from .gen_overrides import generate, resolve

    game = game_dir()
    if not os.path.isdir(os.path.join(game, "Conquests")):
        return report(False, "overrides suite with planted bugs", f"no game install at {game} (set CIV3_DIR)")
    b.release = game_release(game)
    # A function that the release lacks (its compiler inlined it, or the
    # function is Steam's sin) has no tests there to fail.
    from .gen_overrides import TEST_TOML, TOML
    from .. import overrides as overrides_toml
    has = {ov.name for path in (TOML, TEST_TOML) for ov in overrides_toml.load(path, b.release).values()}
    planted_bugs = [p for p in PLANTED_OVERRIDES if p[0] in has]
    for name, bug, _ in PLANTED_OVERRIDES:
        if name not in has:
            report(True, f"overrides suite, {name} {bug}", f"skipped: the {b.release} release has no {name}")
    all_tests, hand_written, named, header = generate(game, random.Random(1),
                                                      names=sorted({n for n, _, _ in planted_bugs}),
                                                      data_dir=b.dir)

    heap_names = {ov.name for ov in overrides_toml.load(TOML, b.release).values() if ov.test == "heap"}

    def group(name: str) -> str:
        # The DCL's functions are tested together, by the dcl test, the FLC
        # decoder's by the flc test, the heap's by the heap test, the PCX
        # decoders' by the pcx test and the text reader's by the text test.
        return "dcl" if name in DCL_NAMES else "flc" if name in FLC_NAMES else "heap" if name in heap_names \
            else "pcx" if name in PCX_NAMES else "text" if name in TEXT_NAMES \
            else f"override {name}"

    rounds: list[list[tuple[str, str, str]]] = []

    def apart(a: tuple[str, str, str], b: tuple[str, str, str]) -> bool:
        # Neither calls the other, whose bug would show in its test too, nor
        # defines it (a planted copy of a whole file, CIV3_*(name) or
        # CIV3_*(name, nargs)); nor are both whole files, whose own names may
        # be the same.
        whole = ("namespace {" in a[2]) + ("namespace {" in b[2])
        return a[0] != b[0] and whole < 2 and not any(f"{p}{x[0]}{q}" in y[2] for x, y in ((a, b), (b, a))
                                        for p, q in (("civ3_", ""), ("(", ")"), ("(", ",")))

    for planted in planted_bugs:
        r = next((r for r in rounds if all(apart(planted, p) for p in r)), None)
        if r is None:
            rounds.append(r := [])
        r.append(planted)
    bad = 0
    # A planted copy of a whole file is linked whole, so the recompiled
    # functions its other functions call need a definition even where no
    # test of the round lifts them: one that traps, which a lifted copy
    # takes the place of.
    recompiled = sorted({ov.name for ov in overrides_toml.load(TOML, b.release).values() if ov.recompiled})
    fallbacks = "".join(f"__attribute__((weak)) void civ3_{n}(rc::Cpu& c) "
                        f"{{ rc::trap(c, rc::rd32(c.mem, c.esp), \"{n} not lifted\"); }}\n" for n in recompiled)
    for planted in rounds:
        src = os.path.join(b.dir, "planted_overrides.cpp")
        b.write_if_changed(src, '#include "civ3/override.h"\n\n#include <cstring>\n\n' + fallbacks + "\n" +
                           "\n\n".join(code for _, _, code in planted) + "\n")
        groups = {group(name) for name, _, _ in planted}
        tests = [t for t in all_tests if t.group in groups]
        for k, t in enumerate(tests):
            t.tid = k
            # The differences the originals show too are no bug (sin's).
            t.known = known.match(t.group, t.desc, b.release)
        snippets = list(dict.fromkeys(s for t in tests for s in [t.snip] + t.snip.deps))
        code_bin = b.assemble(snippets)
        funcs = b.lift(code_bin, snippets, resolve(hand_written, snippets), resolve(named, snippets))
        res = parse(b.run(b.compile(code_bin, funcs, planted=[src], names_header=header), tests, 4, 1))[3]
        for name, bug, _ in planted:
            # The failing states of the hand-written and the recompiled
            # function's tests, of every precision control.
            got = [sum(res[t.tid][1] for t in tests if t.group == group(name) and
                       t.desc.startswith("recompiled") == ref) for ref in (False, True)]
            bad += report(got[0] > 0 and got[1] == 0, f"overrides suite, {name} {bug}",
                          f"failing states: hand-written {got[0]}, recompiled {got[1]} (Unicorn's results of "
                          f"{b.cached_states} of the round's {b.run_states} states from earlier runs)")
    return bad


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
