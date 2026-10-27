"""Aggregates driver output into a summary and a detailed report."""

from __future__ import annotations

import bisect
import re
import struct
from collections import Counter, defaultdict

from .harness import REG_NAMES, Test
from .known import KNOWN, Known, applies, needs_host_x87, recorded_states


def regenerate_state(t: Test, index: int, seed: int):
    rng = t.state_rng(seed)
    st = None
    for k in range(index + 1):
        st = t.gen.make(rng, k)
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


def namer(places: list[tuple[int, int, str]]):
    """A failing state's line with each address in brackets followed by the
    named global or tester's dword it is in (gen_overrides.generate's
    places), and its offset there."""
    starts = [p[0] for p in places]

    def name(m: re.Match) -> str:
        a = int(m.group(1), 16)
        k = bisect.bisect_right(starts, a) - 1
        # The nearest start below may be a dword inside a larger table.
        while k >= 0 and starts[k] + places[k][1] <= a and a - starts[k] < 0x10000:
            k -= 1
        if k < 0 or a >= starts[k] + places[k][1]:
            return m.group(0)
        off = a - starts[k]
        return f"[{m.group(1)} {places[k][2]}{f'+{off:#x}' if off else ''}]"

    return lambda line: re.sub(r"\[([0-9a-f]{8})\]", name, line)


def compared_nothing(t: Test, r: tuple[int, ...]) -> bool:
    """No state of the test was compared: every one was inconclusive or
    trapped on both sides (which checks only the kind of trap, unless the
    test expects one)."""
    p, f, z, _, _, k = r
    return p + f + k + (z if t.traps else 0) == 0


# The most of an overrides test's states that may trap on both sides or be
# inconclusive, unless the test says why (Test.trap_share). Its states are
# meant to be ones the game can reach, which seldom crash (README.md,
# "Reachable states"): the scenario's tests, whose generators make such
# states with the reachable edge cases among them, trap in at most 12% of
# theirs, while every test above 20% traps on states that no game makes,
# which crowd out the ones that compare something.
TRAP_SHARE = 0.20
# The states per test the share is judged at: fewer are mostly edge states.
TRAP_SHARE_STATES = 48
TRAP_SHARE_POLICY = ("the policy (tools/recomp/tests/README.md, \"Reachable states\"): states the game can reach "
                     "by default, an edge case only with a stated way the game reaches it, otherwise an opt-in with "
                     "a reason (gen_overrides.TRAP_SHARE_REASONS)")


def trap_share(t: Test, r: tuple[int, ...]) -> float:
    """The share of the test's states that compared nothing but the kind of
    a trap, or nothing at all."""
    p, f, z, i, _, k = r
    n = p + f + z + i + k
    return (i + (0 if t.traps else z)) / n if n else 0.0


def parse(out: list[str]):
    """Driver output: failing-state, known-difference-state and
    not-compared-state lines by test, and per test (passed, failed, trapped
    on both sides, inconclusive, Unicorn disagreed with the CPU, known
    difference)."""
    lines: dict[str, dict[int, list[str]]] = {tag: defaultdict(list) for tag in "FDZ"}
    res: dict[int, tuple[int, ...]] = {}
    for line in out:
        p = line.split(" ", 3)
        if p[0] in lines:
            lines[p[0]][int(p[1], 16)].append(line)
        elif p[0] == "R":
            q = line.split()
            res[int(q[1], 16)] = tuple(int(v, 16) for v in q[2:8])
    return lines["F"], lines["D"], lines["Z"], res


def write(tests: list[Test], out: list[str], funcs: dict[int, str], info: dict, args, path: str,
          warnings: tuple[Counter, list[tuple[str, list[Test]]]]) -> int:
    """Writes the report; returns the exit status."""
    fails, diffs, skipped, res = parse(out)
    expected_warnings, unexpected_warnings = warnings
    missing = [t for t in tests if t.tid not in res]

    # tests, failing tests, tests that compared nothing, compared states, failing states, known differences,
    # trapped, inconclusive
    suites = defaultdict(lambda: [0] * 8)
    groups_fail: dict[tuple, list[Test]] = defaultdict(list)
    groups_none: dict[tuple, list[Test]] = defaultdict(list)
    groups_known: dict[tuple, list[Test]] = defaultdict(list)
    groups_all: dict[tuple, int] = defaultdict(int)
    known_states: dict[Known, int] = defaultdict(int)
    uc_groups: dict[tuple, int] = defaultdict(int)
    misjudged_uc: list[tuple[Test, int]] = []
    for t in tests:
        r = res.get(t.tid, (0,) * 6)
        p, f, z, i, u, k = r
        s = suites[t.suite]
        s[0] += 1
        s[3] += p + f + k
        s[4] += f
        s[5] += k
        s[6] += z
        s[7] += i
        key = (t.suite, t.group)
        groups_all[key] += 1
        if u:
            uc_groups[key] += u
        # known.needs_host_x87 lists exactly the tests where Unicorn is wrong
        # (in the default run's states).
        if t.native and bool(u) != needs_host_x87(t.group, t.desc) and (u or args.default_run):
            misjudged_uc.append((t, u))
        if k:
            known_states[t.known] += k
        # Each test on its own: a state that differs beyond its known
        # difference fails it, whatever its group shows otherwise.
        if f or t.tid not in res:
            s[1] += 1
            groups_fail[key].append(t)
        elif compared_nothing(t, r):
            s[1] += 1
            s[2] += 1
            groups_none[key].append(t)
        elif k:
            groups_known[key].append(t)

    # The overrides tests whose states crash or compare nothing too often
    # (TRAP_SHARE), and every test's share in the report.
    shares = sorted(((trap_share(t, res[t.tid]), t) for t in tests if t.tid in res and t.suite == "overrides"),
                    key=lambda x: (-x[0], x[1].group, x[1].desc))
    judged = args.states >= TRAP_SHARE_STATES
    over_share = [(sh, t) for sh, t in shares if judged and sh > TRAP_SHARE and not t.trap_share]
    # Opt-ins that no longer need their reason, which the summary notes.
    needless = sorted({t.group for sh, t in shares if judged and t.trap_share and sh <= TRAP_SHARE} -
                      {t.group for sh, t in shares if sh > TRAP_SHARE})

    # In the default run, a known difference that shows up in more states
    # than recorded is a regression, and one that no longer shows up is a
    # stale entry (entries recorded with 0 only occur in larger runs).
    miscounted = []
    if args.default_run:
        for kn in KNOWN:
            if not applies(kn, args.release):
                continue
            n, recorded = known_states.get(kn, 0), recorded_states(kn, args.release)
            if n > recorded or (n == 0 and recorded and not args.filter):
                miscounted.append((kn, n))

    summary = [f"seed {args.seed}, {args.states} random initial states per test (24 or 32 for some variants; "
               "functions: 24, and up to 72 more until one is compared)", "",
               f"{'':8} {'tests':>26}   {'states':>53}",
               f"{'suite':8} {'all':>8} {'failing':>8} {'no state':>8}   {'compared':>10} {'failing':>9} "
               f"{'known':>9} {'trapped':>9} {'inconcl.':>12}"]
    tot = [sum(col) for col in zip(*suites.values())]
    for name, s in sorted(suites.items()) + [("total", tot)]:
        summary.append(f"{name:8} {s[0]:8} {s[1]:8} {s[2]:8}   {s[3]:10} {s[4]:9} {s[5]:9} {s[6]:9} {s[7]:12}")
    summary += ["", "no state: tests that compared no state (they fail); known: compared states that differ only "
                "as a known", "difference allows; trapped: states that trapped the same way on both sides, so only "
                "the kind of", "trap was compared; inconclusive: states that compared nothing", ""]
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
    untested_lines = []
    if info.get("funcs"):
        # A function without a test of its own is tested only if a test that ran contains it as a callee.
        reached = {k for t in tests if t.tid in res for k in t.functions}
        untested = {k: why for k, why in info["funcs"].items() if k not in reached}
        summary.append(f"functions without a test of their own: {len(info['funcs'])}; in the call tree of a "
                       f"tested function: {len(info['funcs']) - len(untested)}; not tested: {len(untested)}")
        if untested:
            summary.append("  not tested: " + ", ".join(f"{why} ({n})" for why, n in
                                                        sorted(Counter(untested.values()).items())))
            untested_lines.append("functions not tested:")
            untested_lines += [f"    {exe}:{va:08x}: {why}" for (exe, va), why in sorted(untested.items())]
        summary.append("")
    summary.append("lifter warnings: " + (", ".join(f"{why} ({n})" for why, n in sorted(expected_warnings.items()))
                                          or "none") + f"; unexpected: {len(unexpected_warnings)}")
    for w, users in unexpected_warnings[:20]:
        summary.append(f"  unexpected lifter warning: {w}" + (f" (in {len(users)} tests, such as [{users[0].suite}] "
                                                               f"{users[0].group} | {users[0].desc})" if users else ""))
    if len(unexpected_warnings) > 20:
        summary.append(f"  ... {len(unexpected_warnings) - 20} more")
    summary.append("")
    if missing:
        summary.append(f"tests without a result (driver crash?): {len(missing)}")
    for kn, n in miscounted:
        summary.append(f"known difference in {n} states, recorded {recorded_states(kn, args.release)} for the "
                       f"default run on {args.release} (known.py): {kn.pattern}")
    if "needs_host_x87" in info:
        summary.append(f"x87 tests skipped, they need the x86 host CPU as the reference: {info['needs_host_x87']}")
    for t, u in misjudged_uc[:20]:
        summary.append(f"Unicorn disagrees with the host CPU in {u} states, but known.needs_host_x87 does not "
                       f"list the test: [{t.suite}] {t.group} | {t.desc}" if u else
                       f"Unicorn agrees with the host CPU, but known.needs_host_x87 lists the test: "
                       f"[{t.suite}] {t.group} | {t.desc}")
    if len(misjudged_uc) > 20:
        summary.append(f"  ... {len(misjudged_uc) - 20} more")
    for sh, t in over_share[:20]:
        p, f, z, i, _, k = res[t.tid]
        summary.append(f"{sh:.0%} of the states trapped or were inconclusive ({z} trapped, {i} inconclusive of "
                       f"{p + f + z + i + k}), more than {TRAP_SHARE:.0%}: [{t.suite}] {t.group} | {t.desc}")
    if len(over_share) > 20:
        summary.append(f"  ... {len(over_share) - 20} more")
    if over_share:
        summary.append(f"  {TRAP_SHARE_POLICY}")
    if needless:
        summary.append(f"at most {TRAP_SHARE:.0%} of the states trapped or were inconclusive, but the tests have a "
                       "reason for more (gen_overrides.TRAP_SHARE_REASONS): " + ", ".join(needless))
    summary.append(f"failing groups: {len(groups_fail)}, groups with known differences: {len(groups_known)} "
                   f"({sum(known_states.values())} states), groups that compared no state: {len(groups_none)}")

    lines = ["# Recompiler differential test report", ""] + summary + [""] + forms_lines + [""] + untested_lines + [""]
    w = lines.append
    for (suite, g), ts in sorted(groups_known.items()):
        n = sum(res[t.tid][5] for t in ts)
        w(f"known: [{suite}] {g}: {len(ts)}/{groups_all[(suite, g)]} tests, {n} states -- {ts[0].known.reason}")
    w("")
    if shares and shares[0][0] > 0:
        w(f"## overrides tests by their share of trapped and inconclusive states (more than {TRAP_SHARE:.0%} fails "
          "without a reason)")
        for sh, t in shares:
            if sh == 0:
                break
            p, f, z, i, _, k = res[t.tid]
            w(f"  {sh:6.1%} {z:5} trapped {i:5} inconcl. of {p + f + z + i + k:5}  {t.group} | {t.desc}"
              + (f"  (allowed: {t.trap_share})" if t.trap_share else ""))
        w("")
    if unexpected_warnings:
        w("## unexpected lifter warnings")
        for wl, users in unexpected_warnings:
            w(f"  {wl}")
            for t in users[:3]:
                w(f"    test {t.tid}: [{t.suite}] {t.group} | {t.desc}")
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

    named = namer(info.get("places", []))
    if groups_fail or args.all_failures and groups_known:
        w("Failing states: what differs, as the compiled code's value / Unicorn's run of the original's, "
          "an address with the named global or tester's dword it is in")
        w("")
    detail = [("fail", kv) for kv in sorted(groups_fail.items(), key=lambda kv: (-len(kv[1]), kv[0]))]
    if args.all_failures:
        detail += [("known", kv) for kv in sorted(groups_known.items())]
    for what, ((suite, g), ts) in detail:
        verb = "fail" if what == "fail" else "differ as known"
        w(f"## [{suite}] {g}: {len(ts)}/{groups_all[(suite, g)]} tests {verb}")
        for t in ts[:3]:
            p, f, _, _, _, k = res.get(t.tid, (0,) * 6)
            w(f"### test {t.tid}: {t.desc}  ({f} failing and {k} known-difference states of {p + f + k})")
            if t.known:
                w(f"    known difference: {t.known.reason}")
            snippet(t)
            for fl in fails.get(t.tid, [])[:args.max_print] + diffs.get(t.tid, [])[:args.max_print]:
                q = fl.split(" ", 3)
                idx = int(q[2], 16)
                w(f"    state {idx}{' (known)' if fl[0] == 'D' else ''}:{named(q[3])}")
                w("      in: " + state_str(regenerate_state(t, idx, args.seed)))
        lifted(ts[0])
    none = sorted(groups_none.items(), key=lambda kv: (-len(kv[1]), kv[0]))
    for (suite, g), ts in none:
        w(f"## [{suite}] {g}: {len(ts)}/{groups_all[(suite, g)]} tests compared no state")
        for t in ts[:3]:
            _, _, z, i, _, _ = res[t.tid]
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
    shown = [("FAIL", kv) for what, kv in detail if what == "fail"] + [("NONE", kv) for kv in none]
    for tag, ((suite, g), ts) in shown[:40]:
        print(f"  {tag} [{suite}] {g}: {len(ts)}/{groups_all[(suite, g)]} tests")
    if len(shown) > 40:
        print(f"  ... {len(shown) - 40} more")
    print(f"report: {path}")
    return 1 if groups_fail or groups_none or over_share or missing or miscounted or unexpected_warnings or \
        misjudged_uc else 0
