"""Static recompiler CLI.

    python -m recomp --input Civ3Conquests.exe --metadata recomp/data/Civ3Conquests.exe.json \
        --prefix civ3 --out gen/civ3

`python -m recomp report` is the readable source's progress report
(report.py), `python -m recomp audit` the stack audit's (audit.py),
`python -m recomp heap-audit` the heap audit's (heap_audit.py), and
`python -m recomp value-coverage` what the value hash leaves out
(value_coverage.py), `python -m recomp handwritten-sources <repo>` the
hand-written code's files, a line each (overrides.sources), and `python -m
recomp dump-programs` and `lift-tests` what the Rust tester asks of the
recompiler (testlift.py).
"""

from __future__ import annotations

import argparse
import json
import os
import sys
import time

from . import libraries, overrides, registers
from .cfg import Program, RecompileError
from .emit import emit_module, heap_functions
from .pe import Image


def main(argv=None) -> int:
    argv = sys.argv[1:] if argv is None else argv
    if argv[:1] == ["report"]:
        from . import report
        return report.main(argv[1:])
    if argv[:1] == ["audit"]:
        from . import audit
        return audit.main(argv[1:])
    if argv[:1] == ["heap-audit"]:
        from . import heap_audit
        return heap_audit.main(argv[1:])
    if argv[:1] == ["handwritten-sources"] and len(argv) == 2:
        print("\n".join(overrides.sources(argv[1])))
        return 0
    if argv[:1] in (["dump-programs"], ["lift-tests"]):
        from . import testlift
        return testlift.main(argv)
    if argv[:1] == ["value-coverage"]:
        from . import value_coverage
        return value_coverage.main(argv[1:])
    ap = argparse.ArgumentParser(prog="recomp")
    ap.add_argument("--input", required=True, help="PE file to translate")
    ap.add_argument("--metadata", required=True, help="function metadata (tools/recomp/data/*.json)")
    ap.add_argument("--prefix", required=True, help="C++ symbol prefix for this module")
    ap.add_argument("--out", required=True, help="output directory for generated C++")
    ap.add_argument("--overrides", help="hand-written functions that take the place of recompiled ones "
                                        "(civ3/overrides.toml)")
    ap.add_argument("--stack-audit", action="store_true",
                    help="tell the stack audit (rc/audit.h) what the code reads and writes")
    ap.add_argument("--coverage", action="store_true", help="count each function's calls (rc/coverage.h)")
    ap.add_argument("--shadow", action="store_true",
                    help="also recompile the hand-written functions' originals, for the shadow check "
                         "(civ3/state/shadow.cpp)")
    ap.add_argument("--names", help="an overrides list (civ3/overrides.toml) whose functions are not overridden, "
                                     "for the names of its globals and imports, and the heap audit's functions")
    ap.add_argument("--cache", help="take the output from this directory if a run with the same inputs kept it "
                                    "there, else keep it there (cache.py)")
    args = ap.parse_args(argv)

    if args.cache:
        from . import cache

        key = cache.key({"input": args.input, "metadata": args.metadata, "overrides": args.overrides,
                         "names": args.names},
                        [f"prefix={args.prefix}", f"stack-audit={args.stack_audit}", f"coverage={args.coverage}",
                         f"shadow={args.shadow}"])
        line = cache.restore(args.cache, key, args.out)
        if line is not None:
            print(f"{line} (kept in {args.cache})")
            return 0
    t0 = time.time()
    img = Image.load(args.input)
    metadata = json.load(open(args.metadata))
    if img.md5 != metadata["md5"]:
        print(f"error: {args.input} has MD5 {img.md5}, but {args.metadata} is for the file with MD5 "
              f"{metadata['md5']}", file=sys.stderr)
        return 1
    try:
        prog = Program(img, metadata)
        prog.discover()
        ovr = overrides.load(args.overrides) if args.overrides else {}
        if args.overrides:
            overrides.check_strays(prog, overrides.load_strays(args.overrides), ovr)
        # The exe's libraries that are dropped rather than rewritten
        # (libraries.py): what is left of them once their entries are
        # hand-written is not recompiled, and what their original code
        # writes is left out of the state hash, with overrides or without.
        exe = os.path.basename(args.input).lower() == "civ3conquests.exe"
        areas = libraries.load_areas() if exe else {}
        dropped = libraries.dropped(prog, areas, ovr) if exe else libraries.Dropped(set(), set())
        unhashed = libraries.unhashed(areas) if exe else []
        t1 = time.time()
        listed = args.overrides or args.names
        heap = heap_functions(listed) if args.stack_audit and listed else None
        stats = emit_module(prog, args.prefix, args.out, ovr, audit=args.stack_audit, coverage=args.coverage,
                            dropped=dropped.gone, traps=dropped.traps, unhashed=unhashed, heap=heap,
                            originals=args.shadow)
        if listed:
            # The named globals and imports that hand-written code uses.
            names = overrides.names(listed, img)
            with open(os.path.join(args.out, f"{args.prefix}_names.h"), "w") as f:
                f.write(overrides.header(names, os.path.basename(listed)))
        t2 = time.time()
        # Which scratch registers callers read after each call, for the
        # hand-written code (docs/ARCHITECTURE.md).
        res = registers.analyze(prog)
        overrides.check_returns(prog, ovr, res)
        overrides.check_dead_args(prog, ovr)
        registers.write(os.path.join(args.out, f"{args.prefix}_registers.json"), prog, res)
    except RecompileError as e:
        print(f"error: {args.input}: {e}", file=sys.stderr)
        return 1
    t3 = time.time()
    line = (f"{args.prefix}: {stats['functions']} functions, {stats['insns']} instructions, "
            f"{stats['overrides']} hand-written, {stats['files']} files, {stats['warnings']} warnings")
    print(f"{line} (discovery {t1 - t0:.1f}s, emission {t2 - t1:.1f}s, registers {t3 - t2:.1f}s)")
    if args.cache:
        cache.keep(args.cache, key, args.out, line)
    return 0


if __name__ == "__main__":
    sys.exit(main())
