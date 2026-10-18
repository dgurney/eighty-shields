"""Static recompiler CLI.

    python -m recomp --input Civ3Conquests.exe --metadata recomp/data/Civ3Conquests.exe.json \
        --prefix civ3 --out gen/civ3
"""

from __future__ import annotations

import argparse
import json
import sys
import time

from .cfg import Program, RecompileError
from .emit import emit_module
from .pe import Image


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="recomp")
    ap.add_argument("--input", required=True, help="PE file to translate")
    ap.add_argument("--metadata", required=True, help="function metadata (tools/recomp/data/*.json)")
    ap.add_argument("--prefix", required=True, help="C++ symbol prefix for this module")
    ap.add_argument("--out", required=True, help="output directory for generated C++")
    args = ap.parse_args(argv)

    t0 = time.time()
    img = Image.load(args.input)
    metadata = json.load(open(args.metadata))
    if img.md5 != metadata["md5"]:
        print(f"error: {args.input} has MD5 {img.md5}; this build supports only the file with MD5 "
              f"{metadata['md5']} (Civilization III Complete, Steam, Conquests 1.22)", file=sys.stderr)
        return 1
    try:
        prog = Program(img, metadata)
        prog.discover()
        t1 = time.time()
        stats = emit_module(prog, args.prefix, args.out)
    except RecompileError as e:
        print(f"error: {args.input}: {e}", file=sys.stderr)
        return 1
    t2 = time.time()
    print(f"{args.prefix}: {stats['functions']} functions, {stats['insns']} instructions, "
          f"{stats['files']} files, {stats['warnings']} warnings "
          f"(discovery {t1 - t0:.1f}s, emission {t2 - t1:.1f}s)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
