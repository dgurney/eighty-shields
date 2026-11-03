#!/usr/bin/env python3
"""Shows where two saved games differ, by record.

    tools/tests/savediff.py [-v] [--unset] a.SAV b.SAV
    tools/tests/savediff.py --hash [--unset] a.SAV

For the saves golden.sh keeps (the game's autosaves, which it writes
uncompressed), and those the game compresses, which it explodes first
(docs/re/dcl.md, "The format"): each record type whose records differ, how many of them do,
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

With --unset, the bytes that the game saves without having set them
(docs/re/saves.md, "What varies"; UNSET below) are left out: two saves that
differ only there are the same. --hash prints the SHA-256 of the save's
bytes (exploded), with those bytes as zeros with --unset, which is what the
golden master hashes a save as with GOLDEN_UNSET=ignore (golden.sh).
"""

from __future__ import annotations

import argparse
import bisect
import hashlib
import re
import sys
from collections import defaultdict

# The records docs/re/saves.md lists, and those inside the objects' data (the
# map's tiles, the cities' and the players' parts, the replay).
FOURCCS = {"BIC ", "GAME", "CNSL", "WRLD", "LEAD", "UNIT", "CITY", "CLNY", "AIBS", "VLOC", "RADT", "OUTP", "DATE",
           "PLGI", "TILE", "CONT", "CTZN", "CTPG", "BINF", "BITM", "POPD", "IDLS", "RPLE", "RPLT", "ESPN", "CULT",
           "PALV"}
MAX_SIZE = 0x200000
# The bytes of a record's data that come from memory the game never set, by
# FOURCC and size (a record's parts share its FOURCC): what the heap poison
# changed in the golden master's and the stack audit's saves
# (docs/re/heap.md, "The saves").
UNSET = {
    ("CITY", 0x10): [(0x09, 0x0b)],
    ("CITY", 0x88): [(0x09, 0x0b), (0x34, 0x37), (0x40, 0x47), (0x49, 0x4b), (0x81, 0x83)],
    ("CITY", 0x94): [(0x03, 0x17)],
    ("CTPG", 0x10): [(0x09, 0x0b)],
    ("CTZN", 0x12c): [(0x03, 0x107)],
    ("DATE", 0x54): [(0x01, 0x3f)],
    ("RPLE", 0x0a): [(0x07, 0x09)],
    ("TILE", 0x24): [(0x02, 0x03), (0x1d, 0x1d)],
    ("TILE", 0x80): [(0x76, 0x77)],
    ("UNIT", 0x1d8): [(0x3e, 0x3f), (0x49, 0x4b), (0x55, 0x8f), (0xa0, 0x19f), (0x1ac, 0x1af), (0x1bd, 0x1bf),
                      (0x1c9, 0x1c9), (0x1ce, 0x1cf)],
}


# PKWARE DCL's codes (docs/re/dcl.md, "The format"), as zlib's blast.c
# writes them: run lengths of code lengths, each byte (count - 1) << 4 |
# length, for the lengths' 16 groups and the distances' 64 high bits; and
# the groups' base lengths and extra bits.
LENGTH_CODES = (2, 35, 36, 53, 38, 23)
DISTANCE_CODES = (2, 20, 53, 230, 247, 151, 248)
LENGTH_BASE = (3, 2, 4, 5, 6, 7, 8, 9, 10, 12, 16, 24, 40, 72, 136, 264)
LENGTH_EXTRA = (0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8)


def huffman(runs: tuple[int, ...]) -> tuple[list[int], list[int]]:
    """The counts of codes by length and the symbols in code order."""
    lengths = [b & 15 for b in runs for _ in range((b >> 4) + 1)]
    count = [0] * 14
    for n in lengths:
        count[n] += 1
    symbols = [s for n in range(1, 14) for s, m in enumerate(lengths) if m == n]
    return count, symbols


def explode(data: bytes) -> bytes:
    """A binary-mode DCL stream's bytes, or ValueError."""
    if len(data) < 2 or data[0] != 0 or not 4 <= data[1] <= 6:
        raise ValueError("not a binary-mode DCL stream")
    dict_bits = data[1]
    bitbuf, nbits, pos = 0, 0, 2
    out = bytearray()

    def bits(n: int) -> int:
        nonlocal bitbuf, nbits, pos
        while nbits < n:
            if pos >= len(data):
                raise ValueError("the stream ends early")
            bitbuf |= data[pos] << nbits
            pos += 1
            nbits += 8
        v = bitbuf & ((1 << n) - 1)
        bitbuf >>= n
        nbits -= n
        return v

    def decode(code: tuple[list[int], list[int]]) -> int:
        count, symbols = code
        v = first = index = 0
        for n in range(1, 14):
            v |= bits(1) ^ 1  # the codes' bits are inverted
            if v < first + count[n]:
                return symbols[index + v - first]
            index += count[n]
            first = (first + count[n]) << 1
            v <<= 1
        raise ValueError("a code that is none")

    lengths, distances = huffman(LENGTH_CODES), huffman(DISTANCE_CODES)
    while True:
        if not bits(1):
            out.append(bits(8))
            continue
        group = decode(lengths)
        length = LENGTH_BASE[group] + bits(LENGTH_EXTRA[group])
        if length == 519:
            return bytes(out)
        low = 2 if length == 2 else dict_bits
        dist = (decode(distances) << low) + bits(low) + 1
        if dist > len(out):
            raise ValueError("a distance before the start")
        start = len(out) - dist
        if length <= dist:
            out += out[start:start + length]
        else:
            # An overlapping backreference repeats its initial period.
            out += (out[start:] * ((length + dist - 1) // dist))[:length]


def load(path: str) -> bytes | None:
    """An uncompressed saved game's bytes, exploded if the game compressed
    it, or None."""
    data = open(path, "rb").read()
    if not data.startswith(b"CIV3\0\x1a"):
        try:
            data = explode(data)
        except ValueError:
            return None
    return data if data.startswith(b"CIV3\0\x1a") else None


def records(a: bytes, b: bytes) -> list[tuple[int, str, int]]:
    """(file offset, FOURCC, size) of the records found in both files. Not
    one that starts in the bytes of UNSET of a record before it: those can
    hold a stale record header (a date's, "DATE" and 0x54), whose "record"
    would take in the real ones after it."""
    out = []
    # The ranges of UNSET found so far, sorted, which do not overlap.
    unset: list[tuple[int, int]] = []
    for m in re.finditer(rb"[A-Z](?=[A-Z0-9 ]{3})", a):
        p = m.start()
        tag = a[p:p + 4].decode()
        if tag in FOURCCS and a[p:p + 8] == b[p:p + 8]:
            size = int.from_bytes(a[p + 4:p + 8], "little")
            k = bisect.bisect_right(unset, (p, MAX_SIZE << 32)) - 1
            if 0 < size < MAX_SIZE and p + 8 + size <= len(a) and not (k >= 0 and unset[k][1] >= p):
                out.append((p, tag, size))
                for lo, hi in UNSET.get((tag, size), ()):
                    bisect.insort(unset, (p + 8 + lo, p + 8 + hi))
    return out


def without_unset(data: bytes, recs: list[tuple[int, str, int]]) -> bytes:
    """The save with the bytes of UNSET as zeros."""
    out = bytearray(data)
    for p, tag, size in recs:
        for lo, hi in UNSET.get((tag, size), ()):
            out[p + 8 + lo:p + 8 + hi + 1] = bytes(hi - lo + 1)
    return bytes(out)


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
    ap.add_argument("--unset", action="store_true", help="leave out the bytes the game never set")
    ap.add_argument("--hash", action="store_true", help="print the SHA-256 of one save")
    ap.add_argument("a")
    ap.add_argument("b", nargs="?")
    args = ap.parse_args()
    if args.hash != (args.b is None):
        ap.error("compare two saves, or --hash one")
    a, b = (load(p) if p else None for p in (args.a, args.b))
    for path, data in ((args.a, a), (args.b, b)):
        if path and data is None:
            print(f"{path}: not a saved game", file=sys.stderr)
            return 2
    if args.hash:
        print(hashlib.sha256(without_unset(a, records(a, a)) if args.unset else a).hexdigest())
        return 0
    if len(a) != len(b):
        print(f"the files differ in size: {len(a)} and {len(b)} bytes; the records are not where they would "
              "be compared", file=sys.stderr)
        return 1
    recs = records(a, b)
    if args.unset:
        a, b = without_unset(a, recs), without_unset(b, recs)
    diff = [i for i in range(len(a)) if a[i] != b[i]]
    if not diff:
        return 0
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
