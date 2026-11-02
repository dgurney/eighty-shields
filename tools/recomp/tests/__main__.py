"""Instruction-level differential tester for the recompiler.

    cd tools && .venv/bin/python -m recomp.tests [--suites forms,edge,x87,blocks,funcs,overrides] [--states 48]

See README.md.
"""

from __future__ import annotations

import argparse
import contextlib
import shutil
import os
import random
import re
import sys
import time

from . import slots
from .harness import HOST_X86, OPT_NATIVE, Build, Test, check_warnings, default_build_dir, link_variants

# The share of the overrides suite's tests above which a filtered run takes
# the lock of a whole run.
LARGE_SHARE = 0.25
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m recomp.tests", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", default=os.environ.get("CIV3_DIR", os.path.join(ROOT, "game_steam")),
                    help="Civ3 Complete install, Steam or GOG (contains Conquests/)")
    ap.add_argument("--build-dir", help="build and report directory (default: "
                    f"{default_build_dir(ROOT, 'difftest-<release>')}, one per release so that they can run at once)")
    ap.add_argument("--suites", default="forms,edge,sweep,x87,blocks,funcs,overrides")
    ap.add_argument("--states", type=int, default=48, help="random initial states per test")
    ap.add_argument("--instances", type=int, default=6, help="game instances per instruction form")
    ap.add_argument("--blocks", type=int, default=4000, help="sampled game basic blocks")
    ap.add_argument("--funcs", type=int, default=3000, help="sampled game functions (whole call trees)")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("-j", "--jobs", type=int, default=len(os.sched_getaffinity(0)))
    ap.add_argument("--filter", help="only run tests whose group or description matches this regex")
    ap.add_argument("--corpus", action="append", metavar="PATH",
                    help="the overrides suite's dcl, flc, pcx and text tests run over the compressed saves and "
                         "scenarios, the FLC files, the PCX files and the text files under these files and "
                         "directories (repeatable; default: the game, the "
                         "checkout's game_steam/ and game_gog/, and its saves)")
    ap.add_argument("-D", "--define", action="append", default=[], metavar="NAME=VALUE",
                    help="preprocessor definition for all compiled code (repeatable), e.g. "
                         "RC_HOST_ALIGNED_ATOMICS_ONLY=1 to run ARM64's unaligned-atomic code")
    ap.add_argument("--max-print", type=int, default=3, help="failing states printed per test")
    ap.add_argument("--all-failures", action="store_true", help="also list known differences in detail")
    ap.add_argument("--ignore-known-counts", action="store_true",
                    help="do not compare the number of known-difference states with the default run's (known.py)")
    ap.add_argument("--fill-traces", type=int, default=None, metavar="N",
                    help="trace the first N states of each test that fail the fill check under Unicorn, to show "
                         "where they read the fill (default 0: tracing runs Unicorn twice with a hook on every "
                         "instruction, which can take a run from minutes to an hour; DIFFTEST_FILL_TRACES too)")
    ap.add_argument("--long", action="store_true",
                    help="run even where the plan estimates the run to take longer than harness.LONG_RUN_MINUTES "
                         "(Build.check_cost); else such a run stops before it starts")
    ap.add_argument("--fresh", action="store_true",
                    help="run Unicorn for every state instead of taking its results from earlier runs")
    ap.add_argument("--coverage-floor", action="store_true",
                    help="fail the hand-written functions whose states reach less of their originals' blocks "
                         "under Unicorn than coverage.FLOOR and that coverage.EXCEPTIONS does not list, also "
                         "while coverage.FAILS is off")
    ap.add_argument("--keep-specs", nargs="?", const="", default=None, metavar="REGEX",
                    help="keep a copy of each spec the drivers read, spec_<n>.bin in the build directory, for "
                         "DIFFTEST_TRACE (README.md, \"Debugging a failure\"); with --filter, of the tests it picks; "
                         "with a REGEX, only of the specs that hold a test whose group or description it matches")
    ap.add_argument("--again", action="store_true",
                    help="after the run, read a line from standard input, rebuild the hand-written code that "
                         "changed and run the same tests again, until the input ends: for a change to "
                         "hand-written code, without making the tests again (a change to the tests or to "
                         "overrides.toml needs a new run)")
    ap.add_argument("--ranges", choices=("off", "report", "fail"), default=os.environ.get("DIFFTEST_RANGES", "off"),
                    help="check the overrides suite's states against the values of real games (ranges.py): off, "
                         "report what is outside them, or fail the tests whose states have such values "
                         "(default: DIFFTEST_RANGES, else off)")
    ap.add_argument("--fill-check", action="store_true",
                    help="run the overrides tests' originals again with another fill of the bytes their states do "
                         "not write, and fail a state whose outcome depends on them (README.md, \"Reachable "
                         "states\"; off by default until the generators pass it, #268)")
    ap.add_argument("-v", "--verbose", action="store_true")
    args = ap.parse_args(argv)
    # The drivers read it (driver.cpp); traces are off unless asked for.
    if args.fill_traces is not None:
        os.environ["DIFFTEST_FILL_TRACES"] = str(args.fill_traces)
    else:
        os.environ.setdefault("DIFFTEST_FILL_TRACES", "0")
    # The spec processes, which make the states, read it.
    os.environ["DIFFTEST_RANGES"] = args.ranges
    # The recorded known-difference counts hold for the default test set
    # (--filter only removes tests) with the x86 host CPU as a reference.
    args.default_run = HOST_X86 and not args.ignore_known_counts and all(
        getattr(args, k) == ap.get_default(k) for k in ("suites", "states", "instances", "blocks", "funcs", "seed"))

    from . import known, report
    from .gen_forms import game_release

    # The game code to test, and the known differences, are the release's.
    args.release = game_release(args.game)
    args.build_dir = args.build_dir or default_build_dir(ROOT, f"difftest-{args.release}")

    t0 = time.time()
    rng = random.Random(args.seed)
    tests: list[Test] = []
    info = {}
    suites = args.suites.split(",")
    if "forms" in suites:
        from . import gen_forms

        ft, fobj, forms = gen_forms.generate(args.game, rng, args.instances)
        tests += ft
        info["forms"] = (fobj, forms)
    if "edge" in suites:
        from . import gen_edge

        tests += gen_edge.generate(rng)
    if "sweep" in suites:
        from . import gen_sweep

        tests += gen_sweep.generate(rng)
    if "x87" in suites:
        from . import gen_x87

        tests += gen_x87.generate(rng)
    if "blocks" in suites:
        from . import gen_blocks

        tests += gen_blocks.generate(args.game, rng, args.blocks)
    if "funcs" in suites:
        from . import gen_funcs

        ft, info["funcs"] = gen_funcs.generate(args.game, rng, args.funcs)
        tests += ft
    hand_written, named, names_header, names_source = {}, {}, "", ""
    if "overrides" in suites:
        from . import gen_overrides

        if args.corpus is None:
            args.corpus = [args.game] + [p for p in (os.path.join(ROOT, d) for d in ("game_steam", "game_gog"))
                                         if os.path.isdir(p)] + \
                sorted(os.path.join(ROOT, f) for f in os.listdir(ROOT) if f.lower().endswith(".sav"))
        # A filtered run makes only the tests the filter can pick (and
        # generate() makes the same tests whichever others it makes).
        names = gen_overrides.matching(args.game, re.compile(args.filter)) if args.filter else None
        # A filter that picks a large share of the overrides runs as long as
        # the whole suite, and is one for the machine's lock (below).
        args.large = names is not None and \
            len(names) > LARGE_SHARE * len(gen_overrides.matching(args.game, re.compile("")))
        ft, hand_written, named, names_header, info["places"] = gen_overrides.generate(
            args.game, rng, names=names, corpus=args.corpus, data_dir=_mk(args.build_dir))
        tests += ft
    if args.filter:
        pat = re.compile(args.filter)
        tests = [t for t in tests if pat.search(t.group) or pat.search(t.desc)]
    if not HOST_X86:
        # No host CPU to run x87 code on: Unicorn is the reference, and the
        # tests where it is inexact are skipped.
        kept = [t for t in tests if not (t.native and known.needs_host_x87(t.group, t.desc))]
        info["needs_host_x87"] = len(tests) - len(kept)
        tests = kept
        for t in tests:
            t.native = None
            t.opts &= ~OPT_NATIVE
    if not tests:
        print("no tests selected")
        return 1
    tests = link_variants(tests)
    for k, t in enumerate(tests):
        t.tid = k
        t.known = known.match(t.group, t.desc, args.release)
    # The tests whose states take Unicorn longest first, the overrides suite's
    # over files, then the others as they came: Unicorn's results are kept
    # by each test's own code (Build.reference_key), which a new override's
    # tests then leave in its place.
    first = {g: k for k, g in enumerate(("dcl", "text", "flc", "pcx", "heap", "sequence"))}
    order = sorted(tests, key=lambda t: first.get(t.group, len(first)) if t.suite == "overrides" else len(first))
    snippets = list(dict.fromkeys(s for t in order for s in [t.snip] + t.snip.deps))
    print(f"{len(tests)} tests, {len(snippets)} snippets (generation {time.time() - t0:.1f}s)", file=sys.stderr)

    b = Build(ROOT, _mk(args.build_dir), args.jobs, args.verbose, args.define, args.release, args.fresh,
              args.keep_specs, args.fill_check)
    b.long_ok = args.long
    if "overrides" in suites:
        b.image = gen_overrides.image_data(args.game)
    print(f"building in {b.dir}", file=sys.stderr)
    t1 = time.time()
    code = b.assemble(snippets)
    if hand_written:
        from .gen_overrides import copy_entries, resolve

        hand_written, named = resolve(hand_written, snippets), resolve(named, snippets)
        names_header, names_source = copy_entries(names_header, snippets)
    funcs = b.lift(code, snippets, hand_written, named)
    t2 = time.time()
    while True:
        exe = b.compile(code, funcs, names_header=names_header, names_source=names_source)
        t3 = time.time()
        print(f"lifted in {t2 - t1:.1f}s, compiled in {t3 - t2:.1f}s", file=sys.stderr)
        if args.ranges != "off":
            from . import ranges

            ranges.preload(args.release)
        found_dir = os.path.join(b.dir, "ranges")
        shutil.rmtree(found_dir, ignore_errors=True)
        # A run of the whole suite, or of a large share of it, takes the
        # machine's lock for one (slots.py): a second waits rather than
        # sharing the CPUs with it.
        with (contextlib.nullcontext() if args.filter and not getattr(args, "large", False) else
              slots.whole_run(f"{ROOT} on {args.release}" + (f", --filter {args.filter[:60]}" if args.filter else ""))):
            out = b.run(exe, tests, args.states, args.seed, args.max_print)
        if args.ranges != "off":
            from . import ranges

            info["ranges"] = ranges.read_findings(found_dir)
        t4 = time.time()
        print(f"ran in {t4 - t3:.1f}s (Unicorn's results of {b.cached_states} of {b.run_states} states from "
              f"earlier runs, {b.rerun_states} of them run again; {b.foreign_states} not kept, as they reached "
              f"other tests' code)", file=sys.stderr)
        if any(t.suite == "overrides" for t in tests):
            info["coverage"] = (b.prog, b.coverage, b.hand_written)
        status = report.write(tests, out, funcs, info, args, os.path.join(b.dir, "report.txt"),
                              check_warnings(b.prog, b.lift_warnings, tests))
        if not args.again:
            return status
        print("Return runs the tests again (end of input stops)", file=sys.stderr)
        if not sys.stdin.readline():
            return status
        t1 = t2 = time.time()


def _mk(d: str) -> str:
    os.makedirs(d, exist_ok=True)
    return d


if __name__ == "__main__":
    sys.exit(main())
