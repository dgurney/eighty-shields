#!/usr/bin/env python3
"""Shows where two uncompressed saved games differ, by record.

    tools/tests/savediff.py [-v] a.SAV b.SAV

For the saves golden.sh keeps (the game's autosaves, which it writes
uncompressed): each record type whose records differ, how many of them do,
and the byte ranges within the records' data that differ in any of them, so
that a difference confined to the memory the game leaves uninitialised there
(docs/re/saves.md, "What varies") tells itself apart from one in the game's
state. With -v, every differing range, with the bytes of both.

The records are found by their FOURCCs, not by walking the file, as parts of
it are not records (the scenario's BIQ data, the arrays after GAME): a known
FOURCC with a plausible size, the same in both files, starts a record, and a
difference belongs to the innermost one that holds it. Memory the game saves
uninitialised can hold text that looks like a record (script.txt's "#CITY"),
but such a FOURCC rarely has the same bytes in both files. The exit status is
0 when the files are identical, 1 when they differ and 2 on an error.
"""

from __future__ import annotations

import argparse
import bisect
import re
import sys
from collections import defaultdict

# The records docs/re/saves.md lists, and those inside the objects' data (the
# map's tiles, the cities' and the players' parts, the replay).
FOURCCS = {"BIC ", "GAME", "CNSL", "WRLD", "LEAD", "UNIT", "CITY", "CLNY", "AIBS", "VLOC", "RADT", "OUTP", "DATE",
           "PLGI", "TILE", "CONT", "CTZN", "CTPG", "BINF", "BITM", "POPD", "IDLS", "RPLE", "RPLT", "ESPN", "CULT",
           "PALV"}
MAX_SIZE = 0x200000


def records(a: bytes, b: bytes) -> list[tuple[int, str, int]]:
    """(file offset, FOURCC, size) of the records found in both files."""
    out = []
    for m in re.finditer(rb"(?=[A-Z][A-Z0-9 ]{3})", a):
        p = m.start()
        tag = a[p:p + 4].decode()
        if tag in FOURCCS and a[p:p + 8] == b[p:p + 8]:
            size = int.from_bytes(a[p + 4:p + 8], "little")
            if 0 < size < MAX_SIZE and p + 8 + size <= len(a):
                out.append((p, tag, size))
    return out


def ranges(offsets: list[int]) -> list[tuple[int, int]]:
    """Sorted offsets as inclusive ranges."""
    out: list[list[int]] = []
    for o in sorted(offsets):
        if out and o <= out[-1][1] + 1:
            out[-1][1] = o
        else:
            out.append([o, o])
    return [(lo, hi) for lo, hi in out]


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("-v", "--verbose", action="store_true", help="list every differing range")
    ap.add_argument("a")
    ap.add_argument("b")
    args = ap.parse_args()
    a, b = (open(p, "rb").read() for p in (args.a, args.b))
    for path, data in ((args.a, a), (args.b, b)):
        if not data.startswith(b"CIV3\0\x1a"):
            print(f"{path}: not an uncompressed saved game (a compressed one needs exploding first, #35)",
                  file=sys.stderr)
            return 2
    if len(a) != len(b):
        print(f"the files differ in size: {len(a)} and {len(b)} bytes; the records are not where they would "
              "be compared", file=sys.stderr)
        return 1
    diff = [i for i in range(len(a)) if a[i] != b[i]]
    if not diff:
        return 0
    recs = records(a, b)
    starts = [p for p, _, _ in recs]
    # Each record's number among those of its type, and their counts.
    count: dict[str, int] = defaultdict(int)
    nth = []
    for _, tag, _ in recs:
        nth.append(count[tag])
        count[tag] += 1
    # The differing ranges of the file, each in the innermost record that holds
    # it (None outside every record, or in the header).
    by_record: dict[int | None, list[tuple[int, int]]] = defaultdict(list)
    for lo, hi in ranges(diff):
        k = bisect.bisect_right(starts, lo) - 1
        owner = None
        while k >= 0 and starts[k] > lo - MAX_SIZE:
            p, _, size = recs[k]
            if p + 8 <= lo and hi < p + 8 + size:
                owner = k
                break
            k -= 1
        by_record[owner].append((lo, hi))
    tags: dict[str, list[int]] = defaultdict(list)
    for k in by_record:
        if k is not None:
            tags[recs[k][1]].append(k)
    print(f"{len(diff)} bytes differ")
    for tag, ks in sorted(tags.items()):
        offsets = [o - recs[k][0] - 8 for k in ks for lo, hi in by_record[k] for o in range(lo, hi + 1)]
        spans = ", ".join(f"{lo:#x}" if lo == hi else f"{lo:#x}-{hi:#x}" for lo, hi in ranges(offsets))
        print(f"{tag}: {len(ks)} of {count[tag]} records, {len(offsets)} bytes, at {spans}")
    outside = by_record.get(None, [])
    if outside:
        print(f"outside the records found: {sum(hi - lo + 1 for lo, hi in outside)} bytes")
    if args.verbose:
        for k, spans in sorted(by_record.items(), key=lambda kv: kv[1][0]):
            where = "outside the records" if k is None else f"{recs[k][1]} #{nth[k]} at {recs[k][0]:#x}"
            for lo, hi in spans:
                rel = "" if k is None else f" (+{lo - recs[k][0] - 8:#x})"
                print(f"{lo:#09x}{rel} {where}: {a[lo:hi + 1].hex()} / {b[lo:hi + 1].hex()}")
    return 1


if __name__ == "__main__":
    sys.exit(main())
