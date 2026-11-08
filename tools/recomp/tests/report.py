"""Aggregates driver output into a summary and a detailed report."""

from __future__ import annotations

import bisect
import os
import re
import struct
from collections import Counter, defaultdict

from . import coverage, fill
from .harness import REG_NAMES, Snippet, Test
from .known import KNOWN, Known, needs_host_x87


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


def uncompared_count(t: Test, r: tuple[int, ...]) -> int:
    """The test's states that compared nothing but the kind of a trap, or
    nothing at all: states that the original does not run to its end, which
    no game makes (README.md, "Reachable states"), and each fails its test."""
    p, f, z, i, _, k = r
    return i + (0 if t.traps else z)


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


def copy_spans(tests: list[Test]) -> list[tuple[int, int, int, str]]:
    """The copies of game functions in the tests' code: (start, end, the
    game address of the start, label), by start."""
    seen, out = set(), []
    for t in tests:
        for s in [t.snip] + t.snip.deps:
            if s.copy_of and id(s) not in seen:
                seen.add(id(s))
                out.append((s.span[0], s.span[1], s.copy_of[0], s.name))
    return sorted(out)


_Z = re.compile(r"^Z ([0-9a-f]+) [0-9a-f]+ (\w+) status=(.*)/(.*) fault=[0-9a-f]+/([0-9a-f]+) eip=([0-9a-f]+)$")


def game_address(tests: list[Test]):
    """The game address of an address in the tests' code, from the copies'
    places, or the check of a guest's answer, or the tester's."""
    spans = copy_spans(tests)
    starts = [s[0] for s in spans]
    # The guests whose traps are the checks of their answers (answers.py).
    checks = sorted({s.span + (s.name,) for t in tests for s in t.snip.deps if s.answers})
    check_starts = [c[0] for c in checks]

    def where(eip: int) -> str:
        k = bisect.bisect_right(starts, eip) - 1
        if k >= 0 and eip < spans[k][1]:
            return f"{spans[k][2] + eip - spans[k][0]:08x}"
        k = bisect.bisect_right(check_starts, eip) - 1
        if k >= 0 and eip < checks[k][1]:
            return f"the check of {checks[k][2]}'s answer (answers.py)"
        return f"tester {eip:08x}"

    return where


def parse_fills(out: list[str]) -> tuple[dict[int, list[str]], dict[int, list[int]]]:
    """The second fill's lines (driver.cpp: check_fill): the G lines by
    test, and per test (states checked, failing, copies only)."""
    lines: dict[int, list[str]] = defaultdict(list)
    counts: dict[int, list[int]] = {}
    for line in out:
        p = line.split()
        if p[0] == "G":
            lines[int(p[1], 16)].append(line)
        elif p[0] == "W":
            c = counts.setdefault(int(p[1], 16), [0, 0, 0, 0, 0])
            for k, v in enumerate(p[2:7]):
                c[k] += int(v, 16)
    return lines, counts


_G_FIELD = re.compile(r" (branch|read|write)=([0-9a-f]+)(?:@\[([0-9a-f]+)\])?")


def fill_sums(tests: list[Test], lines: dict[int, list[str]], named) -> list[str]:
    """The overrides states whose outcome depends on the bytes they do not
    write, summed by what differs and where the original's runs on the two
    fills went apart (the game address of the block before the first that
    differs, and of the last read of the fill before it, with what it
    read), or, where they ran the same code, where the first differing
    byte was written; with the groups they are in. States the trace did not
    run for (all but the first of a test's) count under "untraced"."""
    from .harness import BIG, BIG_SIZE, DATA, DATA_SIZE, DEEP_STACK, ESP0, OUT, OUT_SIZE

    where = game_address(tests)
    by_id = {t.tid: t for t in tests}

    def place(addr: str) -> str:
        """An address, with its global's name, or the tester's region."""
        a = int(addr, 16)
        text = named(f" [{a:08x}]")
        if text != f" [{a:08x}]":
            return text
        for lo, hi, what in ((DEEP_STACK, ESP0, "stack below the entry"), (ESP0, ESP0 + 0x1000, "stack above the entry"),
                             (DATA, DATA + DATA_SIZE, "data"), (BIG, BIG + BIG_SIZE, "BIG"),
                             (OUT, OUT + OUT_SIZE, "tester's slots")):
            if lo <= a < hi:
                return f" [{a:08x} {what}]"
        return text

    sums: dict[tuple[str, str], list] = {}
    for tid, gs in lines.items():
        t = by_id.get(tid)
        if t is None:
            continue
        for g in gs:
            cause = g.split()[3]
            if cause in ("copy", "masked"):
                continue
            found = {m[1]: (m[2], m[3]) for m in _G_FIELD.finditer(g)}
            parts = []
            if "branch" in found:
                parts.append(f"branch at {where(int(found['branch'][0], 16))}")
            if "write" in found:
                eip, addr = found["write"]
                parts.append(f"written at {where(int(eip, 16))}{place(addr)}")
            if "read" in found:
                eip, addr = found["read"]
                parts.append(f"read at {where(int(eip, 16))}{place(addr)}")
            if " unicorn=" in g:
                parts.append("Unicorn " + g.split(" unicorn=")[1].split()[0])
            at = ", ".join(parts) if parts else "untraced"
            entry = sums.setdefault((cause, at), [0, Counter()])
            entry[0] += 1
            entry[1][t.group] += 1
    out = []
    for (cause, at), (n, groups) in sorted(sums.items(), key=lambda x: (-x[1][0], x[0])):
        names = ", ".join(f"{g.removeprefix('override ')} ({c})" for g, c in groups.most_common(4))
        more = f" and {len(groups) - 4} more" if len(groups) > 4 else ""
        out.append(f"  {n:6}  {cause:10} {at}  in {names}{more}")
    return out


def uncompared(tests: list[Test], skipped: dict[int, list[str]]) -> list[str]:
    """The overrides tests' states not compared, summed by how the original
    ended (its status, and for a fault whether it was near the stack's
    end) and the game address where it stopped, with the tests they are
    in: a state that the original does not run to its end is one that the
    game does not make (README.md, "Reachable states")."""
    from .harness import DEEP_STACK, STACK

    where = game_address(tests)
    by_id = {t.tid: t for t in tests}
    sums: dict[tuple[str, str], list] = {}
    for tid, zs in skipped.items():
        t = by_id.get(tid)
        if t is None or t.suite != "overrides" or t.variant_of:
            continue
        for z in zs:
            m = _Z.match(z)
            if not m:
                continue
            why, ref, fault, eip = m[2], m[4], int(m[5], 16), int(m[6], 16)
            if ref == "fault" and DEEP_STACK - 0x10000 <= fault < STACK + 0x1000:
                ref = "fault below the stack"
            entry = sums.setdefault((f"{why}: {ref}", where(eip)), [0, Counter()])
            entry[0] += 1
            entry[1][t.group] += 1
    out = []
    for (how, at), (n, groups) in sorted(sums.items(), key=lambda x: -x[1][0]):
        names = ", ".join(f"{g.removeprefix('override ')} ({c})" for g, c in groups.most_common(4))
        more = f" and {len(groups) - 4} more" if len(groups) > 4 else ""
        out.append(f"  {n:6}  {how:40} at {at}  in {names}{more}")
    return out


_FAULT = re.compile(r" fault=([0-9a-f]+)/([0-9a-f]+)")


def answer_sites(tests: list[Test], fails: dict[int, list[str]], skipped: dict[int, list[str]]) -> list[str]:
    """The overrides tests' calls of a generic callback from an indirect
    call whose caller reads its result (gen_overrides.GENERIC_CHECK), which
    fault at ANSWER_FAULT plus the offset of the call's return address: by
    the call's game address, with the groups they are in."""
    from .gen_overrides import ANSWER_FAULT
    from .harness import CODE_BASE

    spans = copy_spans(tests)
    starts = [s[0] for s in spans]
    by_id = {t.tid: t for t in tests}
    sums: dict[str, list] = {}
    for tid, ls in list(fails.items()) + list(skipped.items()):
        t = by_id.get(tid)
        if t is None or t.suite != "overrides" or t.variant_of:
            continue
        for line in ls:
            for m in _FAULT.finditer(line):
                for v in (int(m[1], 16), int(m[2], 16)):
                    if not ANSWER_FAULT <= v < ANSWER_FAULT + 0x1000000:
                        continue
                    ret = CODE_BASE + v - ANSWER_FAULT
                    k = bisect.bisect_right(starts, ret) - 1
                    at = (f"{spans[k][2] + ret - spans[k][0]:08x} in {spans[k][3]}" if k >= 0 and ret < spans[k][1]
                          else f"tester {ret:08x}")
                    entry = sums.setdefault(at, [0, Counter()])
                    entry[0] += 1
                    entry[1][t.group] += 1
                    break
    out = []
    for at, (n, groups) in sorted(sums.items(), key=lambda x: -x[1][0]):
        names = ", ".join(f"{g.removeprefix('override ')} ({c})" for g, c in groups.most_common(4))
        more = f" and {len(groups) - 4} more" if len(groups) > 4 else ""
        out.append(f"  {n:6}  return address {at}  in {names}{more}")
    return out


def function_coverage(tests: list[Test], prog, covered: dict[int, set[tuple[int, int]]],
                      hand_written: dict[int, str]) -> list[tuple]:
    """What the overrides tests' states reach of each hand-written
    function's original under Unicorn: of its blocks (the recompiler's, of
    a copy), those a block Unicorn ran covers the start of; of its
    conditional branches, those taken both ways (both successors reached)
    and those taken one way; and the game addresses of the blocks never
    reached. A group's tests are of the functions whose copies its tests
    have hand-written (`hand_written`, by the copies' entries: an
    override's own, the dedicated tests' several), and reach them in any
    copy of their originals: an override's test runs the original's copy
    under Unicorn, a dedicated test's hand-written side the hand-written
    copy's bytes, its recompiled side another copy. A function's coverage
    is that of its groups' tests, in game addresses. Rows (share of blocks
    reached, name, game address, blocks reached, blocks, branches both
    ways, one way, branches reached, blocks never reached, and those of
    them that a reached block leads to, as (block, from)), the least
    reached first."""
    def va_of(s: Snippet) -> int:
        return s.copy_of[0] + s.copy_of[1]

    by_group: dict[str, list[Test]] = defaultdict(list)
    for t in tests:
        if t.suite == "overrides" and not t.variant_of:
            by_group[t.group].append(t)
    names: dict[int, str] = {}
    reached: dict[int, set[int]] = defaultdict(set)  # game addresses of the blocks reached, by function
    shapes: dict[int, tuple[Snippet, object]] = {}  # a copy of each function, and its blocks
    for ts in by_group.values():
        copies = {s for t in ts for s in [t.snip] + t.snip.deps if s.copy_of}
        own = {va_of(s): hand_written[s.entry] for s in copies if s.entry in hand_written}
        for va, cxx in own.items():
            names.setdefault(va, re.sub(r"^(civ3::)?civ3_(tested_)?", "", cxx))
        spans = sorted(r for t in ts for r in covered.get(t.tid, ()))
        starts = [a for a, _ in spans]

        def hit(a: int) -> bool:
            k = bisect.bisect_right(starts, a) - 1
            while k >= 0 and spans[k][0] + 0x1000 > a:
                if spans[k][0] <= a < spans[k][0] + spans[k][1]:
                    return True
                k -= 1
            return False

        for s in copies:
            va = va_of(s)
            fn = prog.functions.get(s.entry)
            if va not in own or fn is None:
                continue
            shapes.setdefault(va, (s, fn))
            reached[va] |= {s.copy_of[0] + b - s.span[0] for b in fn.blocks if hit(b)}
    rows = []
    for va, (s, fn) in shapes.items():
        game = lambda a: s.copy_of[0] + a - s.span[0]
        got = reached[va]
        both = one = branches = 0
        for b in fn.blocks.values():
            if b.kind == "jcc" and len(set(b.succs)) == 2 and game(b.start) in got:
                branches += 1
                taken = sum(game(x) in got for x in set(b.succs))
                both += taken == 2
                one += taken == 1
        blocks = {game(b) for b in fn.blocks}
        missed = sorted(blocks - got)
        # Where the states stop: each block never reached that a reached
        # block leads to, with that block.
        frontier = sorted({(game(x), game(b.start)) for b in fn.blocks.values() if game(b.start) in got
                           for x in set(b.succs) if x in fn.blocks and game(x) not in got})
        n, m = len(blocks), len(blocks & got)
        rows.append((m / n if n else 1.0, names[va], va, m, n, both, one, branches, missed, frontier, blocks))
    rows.sort(key=lambda r: (r[0], r[1]))
    return rows


def coverage_lines(rows: list[tuple], floor: float, exceptions: dict[str, str]) -> tuple[list[str], list[str]]:
    """A summary of function_coverage's rows, and a line per function."""
    tot = [sum(r[k] for r in rows) for k in range(3, 8)]
    under = [r for r in rows if r[0] < floor]
    hist = Counter(min(int(r[0] * 10), 9) for r in rows)
    summary = [f"overrides coverage of the originals under Unicorn: {tot[0]} of {tot[1]} blocks reached; of "
               f"the {tot[4]} conditional branches reached, {tot[2]} taken both ways and {tot[3]} one way; "
               f"{sum(1 for r in rows if r[3] == r[4])} of {len(rows)} functions reached whole",
               "  functions by share of blocks reached: " +
               ", ".join(f"{10 * k}-{10 * k + 10}%: {hist[k]}" for k in range(10) if hist[k]),
               f"  under the floor of {floor:.0%}: {len(under)} functions, {sum(r[1] in exceptions for r in under)} "
               "of them listed (coverage.EXCEPTIONS)"]
    lines = [f"  {r[0]:6.1%} {r[3]:4}/{r[4]:<4} blocks, branches both ways {r[5]:3}, one way {r[6]:3} of {r[7]:3}  "
             f"{r[1]} ({r[2]:08x})" + (" [listed]" if r[1] in exceptions else "") +
             (f"  never reached {len(r[8])}, entered at: " +
              " ".join(f"{a:08x}<-{b:08x}" for a, b in r[9][:12]) + (" ..." if len(r[9]) > 12 else "")
              if r[8] else "")
             for r in rows]
    return summary, lines


def write(tests: list[Test], out: list[str], funcs: dict[int, str], info: dict, args, path: str,
          warnings: tuple[Counter, list[tuple[str, list[Test]]]]) -> int:
    """Writes the report; returns the exit status."""
    fails, diffs, skipped, res = parse(out)
    fill_lines, fill_counts = parse_fills(out)
    named = namer(info.get("places", []))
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
        # Without Unicorn (harness.RUST_DRIVER), nothing disagrees with the host CPU.
        if t.native and bool(u) != needs_host_x87(t.group, t.desc) and (u or args.default_run) and \
                not os.environ.get("DIFFTEST_RUST_DRIVER"):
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

    # The overrides tests' states that the original does not run to its end,
    # by group: each is one that no game makes, and fails its group.
    counts_of = sorted(((uncompared_count(t, res[t.tid]), t) for t in tests if t.tid in res and t.suite == "overrides"),
                       key=lambda x: (-x[0], x[1].group, x[1].desc))
    by_group: dict[str, int] = defaultdict(int)
    for n, t in counts_of:
        by_group[t.group] += n
    uncompared_groups = [(g, n) for g, n in sorted(by_group.items()) if n]

    # The overrides tests' states whose outcome depends on the bytes they do
    # not write (driver.cpp: check_fill), by group: each reads garbage, which
    # no game gives the code, and fails its group.
    by_fill_group: dict[str, list[int]] = defaultdict(lambda: [0, 0, 0, 0, 0])
    fill_causes: dict[str, Counter] = defaultdict(Counter)
    for t in tests:
        if t.tid in fill_counts:
            for k, v in enumerate(fill_counts[t.tid]):
                by_fill_group[t.group][k] += v
        for g in fill_lines.get(t.tid, []):
            fill_causes[t.group][g.split()[3]] += 1
    fill_groups = [(g, c) for g, c in sorted(by_fill_group.items()) if c[1]]
    # The groups that fill.EXCEPTIONS lets have as many such states as it
    # lists, and in a whole run its entries whose groups have fewer (stale).
    # A filtered run lays the tester's code out otherwise (README.md,
    # "Debugging a failure"), so its counts of a listed group can differ: it
    # fails an unlisted group alone.
    fill_failing = [(g, c) for g, c in fill_groups if g not in fill.EXCEPTIONS or
                    (not args.filter and c[1] > fill.EXCEPTIONS[g][0])]
    stale_fills = []
    if fill_counts and not args.filter:
        stale_fills = [g for g, (n, _) in fill.EXCEPTIONS.items() if by_fill_group.get(g, [0, 0])[1] < n]

    # In the default run, a known difference that shows up in more states
    # than recorded is a regression, and one that no longer shows up is a
    # stale entry (entries recorded with 0 only occur in larger runs).
    miscounted = []
    if args.default_run:
        for kn in KNOWN:
            n, recorded = known_states.get(kn, 0), kn.states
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
        summary.append(f"known difference in {n} states, recorded {kn.states} for the default run (known.py): "
                       f"{kn.pattern}")
    if "needs_host_x87" in info:
        summary.append(f"x87 tests skipped, they need the x86 host CPU as the reference: {info['needs_host_x87']}")
    for t, u in misjudged_uc[:20]:
        summary.append(f"Unicorn disagrees with the host CPU in {u} states, but known.needs_host_x87 does not "
                       f"list the test: [{t.suite}] {t.group} | {t.desc}" if u else
                       f"Unicorn agrees with the host CPU, but known.needs_host_x87 lists the test: "
                       f"[{t.suite}] {t.group} | {t.desc}")
    if len(misjudged_uc) > 20:
        summary.append(f"  ... {len(misjudged_uc) - 20} more")
    for g, n in uncompared_groups[:20]:
        summary.append(f"{n} states the original does not run to its end: [overrides] {g} (states that no game "
                       f"makes; see where the original stopped below)")
    if len(uncompared_groups) > 20:
        summary.append(f"  ... {len(uncompared_groups) - 20} more")
    if uncompared_groups:
        summary.append("  the policy (tools/recomp/tests/README.md, \"Reachable states\"): the states the game "
                       "can reach, which the original runs to their end")
    summary.append(f"overrides states the original does not run to its end: {sum(by_group.values())} in "
                   f"{len(uncompared_groups)} groups")
    ranges_lines, ranges_failing = [], {}
    if "ranges" in info:
        from . import ranges

        ranges_summary, ranges_lines, ranges_counts = ranges.report_lines(tests, info["ranges"])
        summary += ranges_summary
        ranges_failing = ranges_counts
        for g, n in sorted(ranges_counts.items())[:20]:
            summary.append(f"{n} states with values outside the real games': [overrides] {g}")
        if len(ranges_counts) > 20:
            summary.append(f"  ... {len(ranges_counts) - 20} more")
    if fill_counts:
        for g, c in fill_groups[:20]:
            causes = ", ".join(f"{k} {n}" for k, n in sorted(fill_causes[g].items()) if k not in ("copy", "masked"))
            listed = "" if (g, c) in fill_failing else f"listed (fill.EXCEPTIONS, {fill.EXCEPTIONS[g][0]}): "
            summary.append(f"{listed}{c[1]} states whose outcome depends on the bytes they do not write: "
                           f"[overrides] {g} ({causes}; see where below)")
        if len(fill_groups) > 20:
            summary.append(f"  ... {len(fill_groups) - 20} more")
        checked = sum(c[0] for c in by_fill_group.values())
        summary.append(f"overrides states run again with another fill: {checked}; whose outcome depends on it: "
                       f"{sum(c[1] for c in by_fill_group.values())} in {len(fill_groups)} groups; that differ "
                       f"only in copies of it: {sum(c[2] for c in by_fill_group.values())}; only in the bits of new "
                       f"heap memory that the heap audit's masked readers keep (heap-reads.toml), or in a stack byte's copy that "
                       f"nothing reads (stack-reads.toml): "
                       f"{sum(c[3] for c in by_fill_group.values())}; exact known departures: "
                       f"{sum(c[4] for c in by_fill_group.values())}")
        for g in stale_fills:
            summary.append(f"fill.EXCEPTIONS lists {g} with {fill.EXCEPTIONS[g][0]} states, and it has fewer")
    coverage_detail = []
    under_floor: list[tuple] = []
    stale_exceptions: list[str] = []
    if "coverage" in info:
        rows = function_coverage(tests, *info["coverage"])
        listed = coverage.exceptions()
        cov_summary, coverage_detail = coverage_lines(rows, coverage.FLOOR, listed)
        summary += cov_summary
        # A listed function's blocks but those its entry excuses reach the
        # floor, and a state that reaches an excused block, or an excused
        # address that is no block of the function, makes the entry wrong.
        wrong_exceptions = []
        for r in rows:
            if r[1] in listed:
                excused = set(listed[r[1]].blocks)
                if excused - r[10]:
                    wrong_exceptions.append(f"coverage.EXCEPTIONS excuses addresses of {r[1]} that start none of its "
                                            f"blocks: {' '.join(f'{a:08x}' for a in sorted(excused - r[10]))}")
                if reached := excused & r[10] - set(r[8]):
                    wrong_exceptions.append(f"coverage.EXCEPTIONS excuses blocks of {r[1]} that its states reach: "
                                            f"{' '.join(f'{a:08x}' for a in sorted(reached))}")
        under_floor = [r for r in rows if r[0] < coverage.FLOOR and (
            r[1] not in listed or coverage.share(r[3], r[10], set(r[8]), listed[r[1]]) < coverage.FLOOR)]
        # A listed function that its states now take over the floor, or that
        # no longer has tests, is a stale entry (a filtered run has only some
        # of a function's tests).
        if not args.filter and any(t.suite == "overrides" for t in tests):
            shares = {r[1]: r[0] for r in rows}
            stale_exceptions = [n for n in listed if shares.get(n, 1.0) >= coverage.FLOOR]
        for r in under_floor[:40]:
            what = "of its original's blocks" if r[1] not in listed else "of the blocks coverage.EXCEPTIONS does not excuse"
            share = r[0] if r[1] not in listed else coverage.share(r[3], r[10], set(r[8]), listed[r[1]])
            summary.append(f"[overrides] {r[1]} "
                           f"({r[2]:08x}) reaches {share:.1%} {what}, under the floor of "
                           f"{coverage.FLOOR:.0%} (its states miss the original's paths; see the blocks never "
                           f"reached below)")
        if len(under_floor) > 40:
            summary.append(f"  ... {len(under_floor) - 40} more")
        for n in stale_exceptions:
            summary.append(f"coverage.EXCEPTIONS lists {n}, which reaches the floor or has no test")
        summary += wrong_exceptions
        stale_exceptions += wrong_exceptions
    summary.append(f"failing groups: {len(groups_fail)}, groups with known differences: {len(groups_known)} "
                   f"({sum(known_states.values())} states), groups that compared no state: {len(groups_none)}")

    lines = ["# Recompiler differential test report", ""] + summary + [""] + forms_lines + [""] + untested_lines + [""]
    w = lines.append
    for (suite, g), ts in sorted(groups_known.items()):
        n = sum(res[t.tid][5] for t in ts)
        w(f"known: [{suite}] {g}: {len(ts)}/{groups_all[(suite, g)]} tests, {n} states -- {ts[0].known.reason}")
    w("")
    if counts_of and counts_of[0][0] > 0:
        w("## overrides tests by their states that the original does not run to its end (README.md, \"Reachable "
          "states\")")
        for n, t in counts_of:
            if n == 0:
                break
            p, f, z, i, _, k = res[t.tid]
            w(f"  {n / (p + f + z + i + k):6.1%} {z:5} trapped {i:5} inconcl. of {p + f + z + i + k:5}  {t.group} | "
              f"{t.desc}")
        w("")
    if ranges_lines:
        lines.extend(ranges_lines)
        w("")
    if coverage_detail:
        w(f"## overrides: the originals' blocks the states reach under Unicorn, the least reached first (floor "
          f"{coverage.FLOOR:.0%}, coverage.py)")
        lines.extend(coverage_detail)
        w("")
    sites = answer_sites(tests, fails, skipped) if any(t.suite == "overrides" for t in tests) else []
    if sites:
        w("## overrides: generic callbacks reached from calls whose callers read their results "
          "(gen_overrides.GENERIC_CHECK), by the call's return address")
        lines.extend(sites)
        w("")
    if any(t.suite == "overrides" for t in tests) and skipped:
        w("## overrides states not compared, by how and where the original stopped")
        for line in uncompared(tests, skipped):
            w(line)
        w("")
    if fill_groups or any(c[2] or c[3] or c[4] for c in by_fill_group.values()):
        w("## overrides tests by their states whose outcome depends on the bytes they do not write (README.md, "
          "\"Reachable states\")")
        for g, c in sorted(by_fill_group.items(), key=lambda x: (-x[1][1], -x[1][2], x[0])):
            if not c[1] and not c[2] and not c[3] and not c[4]:
                continue
            causes = ", ".join(f"{k} {n}" for k, n in sorted(fill_causes[g].items()))
            w(f"  {c[1] / c[0] if c[0] else 0:6.1%} {c[1]:5} failing {c[2]:5} copies only {c[3]:5} masked only "
              f"{c[4]:5} known of {c[0]:5}  {g}  ({causes})")
        w("")
        w("## overrides states whose outcome depends on the bytes they do not write, by what differs and where")
        lines.extend(fill_sums(tests, fill_lines, named))
        w("")
        w("## the second fill's failing states")
        for t in tests:
            for g in fill_lines.get(t.tid, [])[:args.max_print]:
                if g.split()[3] not in ("copy", "masked"):
                    w(f"  {t.group} | {t.desc}: {named(g)}")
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
    return 1 if groups_fail or groups_none or uncompared_groups or fill_failing or stale_fills or missing or miscounted or \
        unexpected_warnings or misjudged_uc or under_floor or stale_exceptions or ranges_failing else 0
