"""What the golden master's value hash leaves out (docs/ARCHITECTURE.md,
"Testing aids"): the guest memory that changes between a session's hashes
but that the value hash's walk never reads.

    cd tools && .venv/bin/python -m recomp value-coverage --release ../game_steam/Conquests/Civ3Conquests.exe <dir> \\
        [--release <exe> <dir>]... [--json out.json] [--top 40]

<dir> is golden.sh's VALUE_COVERAGE_DIR from a stack audit build with the
heap audit on (HEAP_AUDIT_DIR), a directory per session with each hash's
memory (<n>_memory.bin, CIV3R_STATE_DUMP), the walk's bytes
(<n>_covered.txt) and the live heap blocks (<n>_blocks.txt,
CIV3R_VALUE_COVERAGE) with the C runtime's freed pieces, and the HLE's
allocations (<n>_hle.txt). Between each hash and the next, a byte the walk read
at neither is uncovered if it changed, or if its block is new: a block is
the same one when the next hash has a live block at its address of the same
size from the same call. The uncovered bytes are counted by where they are:
a heap block by the call that allocated it (its return address, as
`function+offset`), the exe's data by named global (overrides.toml) or else
by page, the C runtime's freed memory as one, the HLE's allocations by kind
and caller (HeapAlloc, GlobalAlloc, VirtualAlloc's commits and the HLE's
own), and what is left by page.
"""

from __future__ import annotations

import argparse
import bisect
import glob
import json
import os
import struct
import sys
from collections import defaultdict

from . import overrides
from .audit import ROOT, Names
from .cfg import Program, RecompileError
from .pe import Image
from .variants import metadata_for

PAGE = 0x1000


class Ranges:
    """Sorted, merged [start, end) runs, for asking how much of a run they
    cover."""

    def __init__(self, runs: list[tuple[int, int]]):
        self.starts = [a for a, _ in runs]
        self.ends = [b for _, b in runs]

    @classmethod
    def load(cls, path: str) -> Ranges:
        runs = []
        with open(path) as f:
            for line in f:
                a, n = line.split()
                runs.append((int(a, 16), int(a, 16) + int(n, 16)))
        return cls(runs)

    def covered(self, a: int, b: int) -> list[tuple[int, int]]:
        """The parts of [a, b) the runs cover."""
        k = max(bisect.bisect_right(self.starts, a) - 1, 0)
        out = []
        while k < len(self.starts) and self.starts[k] < b:
            lo, hi = max(a, self.starts[k]), min(b, self.ends[k])
            if lo < hi:
                out.append((lo, hi))
            k += 1
        return out

    def uncovered(self, a: int, b: int) -> list[tuple[int, int]]:
        out, at = [], a
        for lo, hi in self.covered(a, b):
            if lo > at:
                out.append((at, lo))
            at = hi
        if at < b:
            out.append((at, b))
        return out


class Snapshot:
    """One hash's memory, coverage and heap blocks."""

    def __init__(self, session: str, n: int):
        # The dump's runs, by page, so that a run that grew between hashes
        # compares page by page.
        self.memory: dict[int, bytes] = {}
        path = os.path.join(session, f"{n}_memory.bin")
        data = open(path, "rb").read()
        at = 0
        while at < len(data):
            a, size = struct.unpack_from("<II", data, at)
            at += 8
            for off in range(0, size, PAGE):
                self.memory[a + off] = data[at + off:at + min(off + PAGE, size)]
            at += size
        self.covered = Ranges.load(os.path.join(session, f"{n}_covered.txt"))
        path = os.path.join(session, f"{n}_blocks.txt")
        if not os.path.exists(path):
            raise RecompileError(f"{path} is missing: run a stack audit build with HEAP_AUDIT_DIR")
        # The C runtime's live blocks (base -> size, site), its freed pieces,
        # and the HLE's allocations (base -> size, caller, kind).
        self.blocks: dict[int, tuple[int, int]] = {}
        freed: dict[int, tuple[int, int]] = {}
        with open(path) as f:
            for line in f:
                base, size, site, state = line.split()
                (self.blocks if state == "live" else freed)[int(base, 16)] = (int(size, 16), int(site, 16))
        self.live = Spans({a: ((size + 3) & ~3, site) for a, (size, site) in self.blocks.items()})
        self.freed = Spans(freed)
        hle = {}
        with open(os.path.join(session, f"{n}_hle.txt")) as f:
            for line in f:
                base, size, caller, kind = line.split()
                hle[int(base, 16)] = (int(size, 16), (int(caller, 16), kind))
        self.hle = Spans(hle)


class Spans:
    """Runs of memory by their start, each with what it is."""

    def __init__(self, spans: dict[int, tuple[int, object]]):
        self.spans = spans
        self.starts = sorted(spans)

    def at(self, a: int) -> tuple[int, int, object] | None:
        """The span that holds a: its start, end and what it is."""
        k = bisect.bisect_right(self.starts, a) - 1
        if k < 0:
            return None
        base = self.starts[k]
        size, what = self.spans[base]
        return (base, base + size, what) if a < base + size else None

    def next_start(self, a: int) -> int:
        k = bisect.bisect_right(self.starts, a)
        return self.starts[k] if k < len(self.starts) else 1 << 32


def changed_runs(old: bytes | None, new: bytes, base: int) -> list[tuple[int, int]]:
    """The runs of `new` that differ from `old` (all of it without one)."""
    if old is None or len(old) != len(new):
        return [(base, base + len(new))]
    if old == new:
        return []
    runs, start = [], None
    step = 64
    for off in range(0, len(new), step):
        if old[off:off + step] == new[off:off + step]:
            if start is not None:
                runs.append((base + start, base + off))
                start = None
            continue
        for k in range(off, min(off + step, len(new))):
            if old[k] != new[k]:
                if start is None:
                    start = k
            elif start is not None:
                runs.append((base + start, base + k))
                start = None
    if start is not None:
        runs.append((base + start, base + len(new)))
    return runs


def release_report(exe: str, root: str) -> dict:
    img = Image.load(exe)
    progs = []
    for path in (exe, os.path.join(os.path.dirname(exe), "jgl.dll")):
        im = Image.load(path)
        prog = Program(im, metadata_for(im)[1])
        prog.discover()
        progs.append(prog)
    release = metadata_for(img)[0]
    names = Names(progs, release)
    g = overrides.names(os.path.join(ROOT, "civ3", "overrides.toml"), release, img)
    globals_ = sorted((a, a + g.sizes.get(n, 4), n) for n, a in g.globals.items())
    gstarts = [a for a, _, _ in globals_]
    data = next(s for s in img.sections if s.name == ".data")
    data_lo, data_hi = data.va, (data.end + PAGE - 1) & ~(PAGE - 1)

    def site_name(site: int) -> str:
        return names.where(site - 1) if site else "unknown"

    def static_name(a: int) -> str:
        k = bisect.bisect_right(gstarts, a) - 1
        if k >= 0 and a < globals_[k][1]:
            return globals_[k][2]
        return f"page {a & ~(PAGE - 1):08x}"

    def place(cur: Snapshot, prev: Snapshot, at: int, hi: int) -> tuple[int, str]:
        """Where the uncovered bytes from `at` are, up to where that ends
        (by `hi`), counted in `changed` or `fresh`."""
        if span := cur.live.at(at):
            base, end, site = span
            key = f"heap {site_name(site)}"
            end = min(hi, end)
            same = prev.blocks.get(base) == cur.blocks[base]
            (changed if same else fresh)[key] += end - at
            return end, key
        end = min(hi, cur.live.next_start(at))
        if span := cur.freed.at(at):
            end = min(end, span[1])
            key = "freed C runtime heap"
        elif span := cur.hle.at(at):
            caller, kind = span[2]
            end = min(end, span[1], cur.freed.next_start(at))
            key = f"hle {kind} {site_name(caller) if caller else 'the HLE'}"
            if prev.hle.at(at) != span:
                fresh[key] += end - at
                return end, key
        elif data_lo <= at < data_hi:
            end = min(end, data_hi, cur.freed.next_start(at), cur.hle.next_start(at))
            k = bisect.bisect_right(gstarts, at) - 1
            if k >= 0 and at < globals_[k][1]:
                end = min(end, globals_[k][1])
            else:
                end = min(end, globals_[k + 1][0] if k + 1 < len(globals_) else end, (at | (PAGE - 1)) + 1)
            key = f"data {static_name(at)}"
        else:
            end = min(end, (at | (PAGE - 1)) + 1, cur.freed.next_start(at), cur.hle.next_start(at))
            key = f"other {at & ~(PAGE - 1):08x}"
        changed[key] += end - at
        return end, key

    # Uncovered bytes by place: changed in place, or in new blocks.
    changed: dict[str, int] = defaultdict(int)
    fresh: dict[str, int] = defaultdict(int)
    by_session: dict[str, dict[str, int]] = defaultdict(lambda: defaultdict(int))
    # Of the last hash of each session: each allocation site's live blocks,
    # bytes, and the bytes the walk read.
    live: dict[str, list[int]] = defaultdict(lambda: [0, 0, 0])
    sessions = sorted(d for d in os.listdir(root) if os.path.isdir(os.path.join(root, d)) and d != "heap")
    for name in sessions:
        session = os.path.join(root, name)
        count = len(glob.glob(os.path.join(session, "*_covered.txt")))
        prev = None
        for n in range(count):
            cur = Snapshot(session, n)
            if prev is not None:
                for base, mem in cur.memory.items():
                    old = prev.memory.get(base)
                    for a, b in changed_runs(old, mem, base):
                        for lo, hi in cur.covered.uncovered(a, b):
                            for lo, hi in prev.covered.uncovered(lo, hi):
                                at = lo
                                while at < hi:
                                    end, key = place(cur, prev, at, hi)
                                    by_session[name][key.split(" ")[0]] += end - at
                                    at = end
            prev = cur
        if prev is not None:
            for base, (size, site) in prev.blocks.items():
                s = live[site_name(site)]
                s[0] += 1
                s[1] += size
                s[2] += sum(hi - lo for lo, hi in prev.covered.covered(base, base + size))
            for base, (size, (caller, kind)) in prev.hle.spans.items():
                # The C runtime's own heap, whose blocks are counted above.
                if prev.live.next_start(base - 1) < base + size:
                    continue
                s = live[f"hle {kind} {site_name(caller) if caller else 'the HLE'}"]
                s[0] += 1
                s[1] += size
                s[2] += sum(hi - lo for lo, hi in prev.covered.covered(base, base + size))
    return {
        "release": release,
        "sessions": {k: dict(v) for k, v in by_session.items()},
        "changed": dict(changed),
        "fresh": dict(fresh),
        "live": {k: {"blocks": v[0], "bytes": v[1], "covered": v[2]} for k, v in live.items()},
    }


def print_report(r: dict, top: int):
    print(f"== {r['release']}")
    print("uncovered bytes that changed or are in new blocks, by session and kind:")
    for s, kinds in sorted(r["sessions"].items()):
        print(f"  {s}: " + ", ".join(f"{k} {v:,}" for k, v in sorted(kinds.items())))
    total: dict[str, int] = defaultdict(int)
    for k, v in r["changed"].items():
        total[k] += v
    for k, v in r["fresh"].items():
        total[k] += v
    print(f"top {top} places (changed in place + in new blocks, summed over sessions' steps):")
    for k, v in sorted(total.items(), key=lambda kv: -kv[1])[:top]:
        print(f"  {v:>12,}  {k}  ({r['changed'].get(k, 0):,} + {r['fresh'].get(k, 0):,})")
    print(f"top {top} allocation sites by live bytes at the sessions' last hashes (blocks, bytes, walked):")
    for k, v in sorted(r["live"].items(), key=lambda kv: -(kv[1]["bytes"] - kv[1]["covered"]))[:top]:
        print(f"  {v['bytes'] - v['covered']:>12,} unwalked  {k}  ({v['blocks']:,} blocks, {v['bytes']:,} bytes, "
              f"{v['covered']:,} walked)")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m recomp value-coverage", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--release", nargs=2, action="append", required=True, metavar=("EXE", "DIR"),
                    help="a release's Civ3Conquests.exe and golden.sh's VALUE_COVERAGE_DIR of its runs")
    ap.add_argument("--json", help="write the whole report here")
    ap.add_argument("--top", type=int, default=40, help="how many places to list")
    args = ap.parse_args(argv)
    try:
        reports = [release_report(exe, d) for exe, d in args.release]
    except (RecompileError, ValueError, OSError) as e:
        print(f"error: {e}", file=sys.stderr)
        return 1
    for r in reports:
        print_report(r, args.top)
    if args.json:
        with open(args.json, "w") as f:
            json.dump(reports, f, indent=1)
    return 0
