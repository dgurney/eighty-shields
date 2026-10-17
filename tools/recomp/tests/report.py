"""Aggregates driver output into a summary and a detailed report."""

from __future__ import annotations

import random
import re
import struct
from collections import defaultdict

from .harness import REG_NAMES, Test

# Differences that follow from documented design decisions (see
# docs/recomp-verification.md). Matched against "<group> | <desc>".
KNOWN: list[tuple[str, str]] = [
    (r"^push[dw]?_(cs|ds|es|ss|fs|gs) |^pop[dw]?_(ds|es|ss|fs|gs) ",
     "segment registers: the lifter uses Windows' flat-model selector values and ignores writes"),
    (r"^block .*\b(push|pop) (cs|ds|es|ss|fs|gs)\b",
     "segment registers: the lifter uses Windows' flat-model selector values and ignores writes"),
    (r"^block .*\benter [0-9A-F]+h,[1-9A-F][0-9A-F]*h", "enter with a nesting level is not translated (lift error, "
                                                         "traps); only in data decoded as code"),
    (r"^block .*\bpushf[dw]? ; pop [a-z]", "EFLAGS pushed and popped into a register (CPU detection); AF is not "
                                          "modelled"),
    (r"^block .*\bfld(pi|l2e|l2t|lg2|ln2)\b", "x87 constants have 64-bit precision on the x87, 53 bits in the "
                                             "double model"),
    (r"^(shld|shrd) r16", "shld/shrd with 16-bit operands are not translated (lift error, traps); the game has none"),
    (r"^enterd_imm16_imm8 ", "enter with a nesting level is not translated (lift error, traps); the game's only "
                             "instances are data decoded as code"),
    (r"^function Civ3Conquests.exe:00659350 ",
     "Cyrix CPU check: reads ZF after div, which is undefined; the lifter's result is the Intel one"),
    (r"^function jgl.dll:100574c1 ", "calls jgl's CRT exp() helper 1005760e, which for |x*log2(e)| > 32767.5 pops "
                                     "its return address and returns to its caller's caller; the lifted ret returns "
                                     "to the caller (also: results beyond the double exponent range)"),
    (r"^function jgl.dll:100578f0 ", "CRT exp() core: fscale results beyond the double exponent range"),
    (r"^function jgl.dll:(1005cf00|1005d6f1) ", "MSVC's Pentium FDIV workaround (_adj_fdiv, and 1005d6f1, which "
                                               "spills two x87 operands as 80-bit values and calls it; inactive on "
                                               "correct CPUs): runs with 64-bit precision control and takes its "
                                               "operands on the x87 stack"),
    # x87 modelled with doubles.
    (r"^(x87 constants|fldpi|fldl2e|fldl2t|fldlg2|fldln2)( |:|$)",
     "x87 constants have 64-bit precision on the x87, 53 bits in the double model (equal once stored to a double)"),
    (r"^(fild m64|fild_m64int)", "fild m64 of integers above 2^53: exact on the x87, rounded in the double model"),
    (r"rounding mode [123] \|", "the double model rounds arithmetic results and float stores to nearest; the game "
                              "changes the rounding control only around fistp (_ftol) and frndint (floor/ceil)"),
    (r"precision control 64", "64-bit precision control is not modelled (the runtime warns); the game sets it only "
                              "inside floor()/ceil() around exact operations"),
    (r"special values|exponent range", "x87 registers have a 15-bit exponent: results outside the double range "
                                       "overflow, underflow or lose subnormal bits in the double model"),
    (r"^CRT exp\(\) core", "f2xm1 is approximated with pow(2, x) - 1 in double precision; the x87 result differs in "
                           "the last bit for about 0.5% of arguments"),
    (r"^(fsin|fcos|fptan|fsincos|fpatan|fyl2x|fyl2xp1|f2xm1)( |:|$)",
     "transcendental functions are computed with libm in double precision; the x87 keeps 64-bit results"),
    (r"^block .*\b(fprem1?|fsin|fcos|fptan|fsincos|fpatan|fyl2x|fyl2xp1|f2xm1|fscale|fxtract)\b",
     "the block uses an x87 instruction QEMU emulates inexactly (single instructions are checked against the "
     "host CPU in the forms and x87 suites)"),
    (r"^(fprem|fprem1) \|", "fprem/fprem1 always compute the complete remainder; the x87 stops after 63 bits of "
                                "exponent with C2=1, and the CRT loops until C2 clears (see the loop tests)"),
]


def known_reason(t: Test) -> str | None:
    s = f"{t.group} | {t.desc}"
    for pat, why in KNOWN:
        if re.search(pat, s):
            return why
    return None


def regenerate_state(t: Test, index: int, seed: int):
    rng = random.Random(f"{seed}:{t.suite}:{t.group}:{t.desc}")
    st = None
    for _ in range(index + 1):
        st = t.gen.make(rng)
    return st


def state_str(st) -> str:
    s = " ".join(f"{n}={v:08x}" for n, v in zip(REG_NAMES, st.regs)) + f" eflags={st.eflags:08x}"
    if st.x87:
        cw, sw, tag, regs = st.x87
        vals = [struct.unpack("<d", struct.pack("<Q", r))[0] for r in regs]
        top = (sw >> 11) & 7
        s += f"\n      x87 cw={cw:04x} sw={sw:04x} tag={tag:04x} " + " ".join(
            f"st{k}={vals[(top + k) & 7]!r}" for k in range(8) if ((tag >> (2 * ((top + k) & 7))) & 3) != 3)
    if st.writes:
        s += "\n      mem " + " ".join(f"[{a:08x}]={d.hex()}" for a, d in st.writes)
    return s


def compared_nothing(t: Test, r: tuple[int, int, int, int, int]) -> bool:
    """No state of the test was compared: every one was inconclusive or
    trapped on both sides (which checks only the kind of trap, unless the
    test expects one)."""
    p, f, z, _, _ = r
    return p + f + (z if t.traps else 0) == 0


def parse(out: list[str]):
    """Driver output: failing-state lines and not-compared-state lines by
    test, and per test (passed, failed, trapped on both sides, inconclusive,
    Unicorn disagreed with the CPU)."""
    fails: dict[int, list[str]] = defaultdict(list)
    skipped: dict[int, list[str]] = defaultdict(list)
    res: dict[int, tuple[int, int, int, int, int]] = {}
    for line in out:
        p = line.split(" ", 3)
        if p[0] == "F":
            fails[int(p[1], 16)].append(line)
        elif p[0] == "Z":
            skipped[int(p[1], 16)].append(line)
        elif p[0] == "R":
            q = line.split()
            res[int(q[1], 16)] = tuple(int(v, 16) for v in q[2:7])
    return fails, skipped, res


def write(tests: list[Test], out: list[str], funcs: dict[int, str], info: dict, args, path: str) -> int:
    fails, skipped, res = parse(out)
    missing = [t for t in tests if t.tid not in res]

    # tests, failing tests, tests that compared nothing, compared states, failing states, trapped, inconclusive
    suites = defaultdict(lambda: [0] * 7)
    groups_fail: dict[tuple, list[Test]] = defaultdict(list)
    groups_none: dict[tuple, list[Test]] = defaultdict(list)
    groups_all: dict[tuple, int] = defaultdict(int)
    uc_groups: dict[tuple, int] = defaultdict(int)
    for t in tests:
        r = res.get(t.tid, (0, 0, 0, 0, 0))
        p, f, z, i, u = r
        s = suites[t.suite]
        s[0] += 1
        s[3] += p + f
        s[4] += f
        s[5] += z
        s[6] += i
        groups_all[(t.suite, t.group)] += 1
        if u:
            uc_groups[(t.suite, t.group)] += u
        if f or t.tid not in res:
            s[1] += 1
            groups_fail[(t.suite, t.group)].append(t)
        elif compared_nothing(t, r):
            s[1] += 1
            s[2] += 1
            groups_none[(t.suite, t.group)].append(t)
    unexpected = {k: v for k, v in groups_fail.items() if known_reason(v[0]) is None}
    known = {k: v for k, v in groups_fail.items() if known_reason(v[0]) is not None}

    summary = [f"seed {args.seed}, {args.states} random initial states per test (24 or 32 for some variants; "
               "functions: 24, and up to 72 more until one is compared)", "",
               f"{'':8} {'tests':>26}   {'states':>43}",
               f"{'suite':8} {'all':>8} {'failing':>8} {'no state':>8}   {'compared':>10} {'failing':>9} "
               f"{'trapped':>9} {'inconcl.':>12}"]
    tot = [sum(col) for col in zip(*suites.values())]
    for name, s in sorted(suites.items()) + [("total", tot)]:
        summary.append(f"{name:8} {s[0]:8} {s[1]:8} {s[2]:8}   {s[3]:10} {s[4]:9} {s[5]:9} {s[6]:12}")
    summary += ["", "no state: tests that compared no state (they fail); trapped: states that trapped the same way on "
                "both sides,", "so only the kind of trap was compared; inconclusive: states that compared nothing", ""]
    forms_lines = []
    if "forms" in info:
        fobj, forms = info["forms"]
        n_tested = sum(1 for k in forms if fobj.covered.get(k) == "forms")
        n_occ = sum(forms[k].count for k in forms if fobj.covered.get(k) == "forms")
        total_occ = sum(f.count for f in forms.values())
        summary.append(f"instruction forms in the game: {len(forms)} ({total_occ} instructions); "
                       f"tested directly: {n_tested} ({n_occ} instructions)")
        for reason, lst in sorted(fobj.skipped.items()):
            uniq = dict(lst)
            summary.append(f"  not tested directly, {reason}: {len(uniq)} forms, {sum(uniq.values())} instructions")
            forms_lines.append(f"{reason}:")
            forms_lines.append("    " + ", ".join(f"{g} ({c})" for g, c in sorted(uniq.items(), key=lambda x: -x[1])))
        summary.append("")
    if info.get("funcs"):
        summary.append("functions not called from the test wrapper (only tested as callees): " +
                       ", ".join(f"{why} ({n})" for why, n in sorted(info["funcs"].items())))
        summary.append("")
    if missing:
        summary.append(f"tests without a result (driver crash?): {len(missing)}")
    summary.append(f"failing groups: {len(unexpected)} unexpected, {len(known)} known differences, "
                   f"{len(groups_none)} that compared no state")

    lines = ["# Recompiler differential test report", ""] + summary + [""] + forms_lines + [""]
    w = lines.append
    for (suite, g), ts in sorted(known.items()):
        w(f"known: [{suite}] {g}: {len(ts)}/{groups_all[(suite, g)]} tests -- {known_reason(ts[0])}")
    w("")
    if uc_groups:
        w("Unicorn (QEMU) disagrees with the host CPU (states; the host CPU is the reference):")
        for (suite, g), n in sorted(uc_groups.items()):
            w(f"  [{suite}] {g}: {n}")
        w("")

    def snippet(t: Test):
        w("    snippet @%08x:" % t.snip.entry)
        for line in t.snip.lines:
            w("      " + line)

    def lifted(t: Test):
        w("    lifted:")
        for line in funcs.get(t.snip.entry, "").splitlines():
            w("      " + line)
        w("")

    detail = sorted(unexpected.items(), key=lambda kv: (-len(kv[1]), kv[0]))
    if args.all_failures:
        detail += sorted(known.items())
    for (suite, g), ts in detail:
        w(f"## [{suite}] {g}: {len(ts)}/{groups_all[(suite, g)]} tests fail")
        for t in ts[:3]:
            p, f, _, _, _ = res.get(t.tid, (0, 0, 0, 0, 0))
            w(f"### test {t.tid}: {t.desc}  ({f} of {p + f} states)")
            snippet(t)
            for fl in fails.get(t.tid, [])[:args.max_print]:
                q = fl.split(" ", 3)
                idx = int(q[2], 16)
                w(f"    state {idx}:{q[3]}")
                w("      in: " + state_str(regenerate_state(t, idx, args.seed)))
        lifted(ts[0])
    none = sorted(groups_none.items(), key=lambda kv: (-len(kv[1]), kv[0]))
    for (suite, g), ts in none:
        w(f"## [{suite}] {g}: {len(ts)}/{groups_all[(suite, g)]} tests compared no state")
        for t in ts[:3]:
            _, _, z, i, _ = res[t.tid]
            w(f"### test {t.tid}: {t.desc}  ({z} states trapped on both sides, {i} inconclusive)")
            snippet(t)
            for zl in skipped.get(t.tid, [])[:args.max_print]:
                q = zl.split(" ", 3)
                idx = int(q[2], 16)
                w(f"    state {idx}: {q[3]}")
                w("      in: " + state_str(regenerate_state(t, idx, args.seed)))
        lifted(ts[0])
    with open(path, "w") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(summary))
    shown = [("FAIL", kv) for kv in detail] + [("NONE", kv) for kv in none]
    for tag, ((suite, g), ts) in shown[:40]:
        print(f"  {tag} [{suite}] {g}: {len(ts)}/{groups_all[(suite, g)]} tests")
    if len(shown) > 40:
        print(f"  ... {len(shown) - 40} more")
    print(f"report: {path}")
    return 1 if unexpected or groups_none or missing else 0
