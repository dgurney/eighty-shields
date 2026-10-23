#!/usr/bin/env python3
"""Turns the game's debug mode on or off in a saved game.

    tools/tests/savedebug.py [--off] save.SAV

Debug mode (Shift+F1 to create units, among others) helps set up a situation
to investigate from a save that has it, but the game offers no way to turn it
on in a game under way. It is the game object's `debug_bits` (Game+0x28,
docs/re/saves.md, "The game object"), saved in the GAME record: this sets its
bits 4 and 8, which the game's own debug toggle (0x004eba60 in Steam's
release) sets together, or clears them with --off and leaves the rest. The
scenario's GAME section has a debug flag too, but the game reads it only when
a new game starts, so it is not what this changes.

The save is patched in place, written uncompressed when the game compressed
it (it loads either), after the file as it was is copied to save.SAV.bak, or
save.SAV.bak.1 and so on when that exists: every run keeps the file it
replaced, so a backup is never lost to a second run. Nothing is written when
the bits already are as asked. The exit status is 0 on success and 2 on an
error.
"""

from __future__ import annotations

import argparse
import os
import shutil
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from savediff import load  # noqa: E402

DEBUG = 0x4 | 0x8
GAME_SIZE = 0x350
# debug_bits is at Game+0x28, and the record's data is the game from +0x1c.
DEBUG_OFFSET = 0x28 - 0x1c
# The record has been 0x350 bytes from this major on; older saves have a
# shorter one (docs/re/saves.md, the GAME table), which the game no longer
# writes.
MIN_MAJOR = 0x15


def game_record(data: bytes) -> int:
    """The file offset of the save's GAME record, or -1."""
    # The scenario's BIQ data comes first and holds a "GAME" section of its
    # own, whose next dword is its count of entries (1), not a size; the
    # save's own record is the first "GAME" with the record's size after it.
    i = data.find(b"GAME", 0x1e)
    while i >= 0:
        if struct.unpack_from("<I", data, i + 4)[0] == GAME_SIZE:
            return i
        i = data.find(b"GAME", i + 1)
    return -1


def backup_path(path: str) -> str:
    bak, n = path + ".bak", 0
    while os.path.exists(bak):
        n += 1
        bak = f"{path}.bak.{n}"
    return bak


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--off", action="store_true", help="turn debug mode off")
    ap.add_argument("save")
    args = ap.parse_args()
    data = load(args.save)
    if data is None:
        print(f"{args.save}: not a saved game", file=sys.stderr)
        return 2
    major = struct.unpack_from("<I", data, 6)[0]
    if major < MIN_MAJOR:
        print(f"{args.save}: format {major:#x} is older than {MIN_MAJOR:#x}, whose GAME record this does not know",
              file=sys.stderr)
        return 2
    rec = game_record(data)
    if rec < 0:
        print(f"{args.save}: no GAME record", file=sys.stderr)
        return 2
    at = rec + 8 + DEBUG_OFFSET
    old = struct.unpack_from("<I", data, at)[0]
    new = old & ~DEBUG if args.off else old | DEBUG
    print(f"{args.save}: GAME record at {rec:#x}, debug_bits at {at:#x}: {old:#x} -> {new:#x}")
    if new == old:
        print("unchanged, nothing written")
        return 0
    bak = backup_path(args.save)
    shutil.copy2(args.save, bak)
    out = bytearray(data)
    struct.pack_into("<I", out, at, new)
    with open(args.save, "wb") as f:
        f.write(out)
    print(f"the original is in {bak}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
