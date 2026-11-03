"""The autosaves, for the overrides suite's states (gen_overrides.py): the
folder and the name's prefix that the autosave and the removal of the
autosaves build their paths from, the text labels' table with the label
the names hold, and files of the stdio world (files.py) at the paths they
build (civ3/game/save.cpp, docs/re/saves.md, "Autosaves").

The world's names are 15 bytes at most, so the strings are short: a folder
of a letter and a '\\', or none, and a prefix and a label of a letter or
none. The stubs of the date's formatters (gen_overrides.DATE_FORMAT) add a
letter of two, `a` or `b`, so that an autosave's path is one of two, and
the files of the world take both now and then. A listing of the folder
finds the names with a dot, the world's directories among them, and the
world has some of them in the folder too, which the removal then removes.

Kinds (README.md, "overrides"), all of them globals:

- autosaves-folder: the pointer to the folder: "s\\", "S\\" or "";
- autosaves-prefix: the pointer to the prefix: "C" or "";
- autosaves-labels: the labels' table, its autosave's label (and the
  dword after it) "L", "" or a name longer than a file of the world has.

The first of them also gives the GAME section's time scale
(dates.timescale), on which the date in a name counts the game's turn.
"""

from __future__ import annotations

import random

from . import dates, files
from .harness import Sparse

FOLDERS = [b"s\\", b"S\\", b""]
PREFIXES = [b"C", b""]
LABELS = [b"L", b"", b"a longer label"]
# The labels' table as far as the autosave's label, and the label's offset
# (0x300, civ3/game/save.cpp) and the dword's after it, which both hold it.
LABELS_AT, TABLE = (0x304, 0x300), 0x308
# The letters the stubs of the date's formatters add, and the extension
# that follows, the image's ("." and the string save_extension points to).
DATES = [b"a", b"b"]
EXTENSION = b".SAV"

KINDS = {"autosaves-folder": len(FOLDERS), "autosaves-prefix": len(PREFIXES), "autosaves-labels": len(LABELS)}
# The order the kinds are made in: the label, whose kind names the world's
# files, after the strings before it.
ORDER = ["autosaves-folder", "autosaves-prefix", "autosaves-labels"]
WORLD = set(KINDS)


def string(rng: random.Random, lay, st, s: bytes) -> int:
    a = lay.place(len(s) + 1, rng.randrange(4))
    st.write(a, s + b"\0")
    return a


def name(st, w: files.World, i: int, s: bytes):
    """Gives the world's record i the name `s`, which fits."""
    st.write(w.fs + i * files.FILE_SIZE + files.F_NAME, s.ljust(files.NAME_MAX, b"\0"))
    _, attr, size = w.files[i]
    w.files[i] = (s, attr, size)


def held(w: files.World) -> list[int]:
    return [i for i, (_, attr, _) in enumerate(w.files) if attr]


def folder(rng: random.Random, lay, st, w: files.World, edge: int | None, ctx: dict) -> int:
    d = FOLDERS[edge] if edge is not None else rng.choice(FOLDERS)
    ctx["autosaves-folder"] = d
    # Some of the files a listing finds (those with a dot) in the folder
    # too, under another record.
    for i in held(w):
        n = w.files[i][0]
        if b"." not in n or not d or len(d + n) >= files.NAME_MAX or rng.random() < 0.4:
            continue
        others = [k for k in held(w) if k != i]
        if others:
            name(st, w, rng.choice(others), d + n)
    return string(rng, lay, st, d)


def labels(rng: random.Random, lay, st, w: files.World, edge: int | None, ctx: dict) -> int:
    label = LABELS[edge] if edge is not None else rng.choice(LABELS)
    table = Sparse(TABLE)
    pointer = string(rng, lay, st, label)
    for o in LABELS_AT:
        table[o:o + 4] = pointer.to_bytes(4, "little")
    at = lay.place(TABLE, 0)
    st.write(at, table)
    # The world's files at the paths of the autosaves of both letters, now
    # and then.
    prefix = ctx.get("autosaves-folder", b"") + ctx.get("autosaves-prefix", b"") + label + b" "
    for date in DATES:
        path = prefix + date + EXTENSION
        if len(path) < files.NAME_MAX and held(w) and rng.random() < 0.6:
            name(st, w, rng.choice(held(w)), path)
    return at


def value(rng: random.Random, lay, st, w: files.World | None, base: str, edge: int | None, ctx: dict,
          places: dict[str, int] | None = None) -> int:
    """A value of one of KINDS."""
    if w is None:
        raise RuntimeError(f"a {base} global needs the stdio world")
    # The GAME section's time scale, which the date of the turn in an
    # autosave's name is counted on (dates.timescale), once.
    if places and not ctx.get("autosaves-timescale"):
        ctx["autosaves-timescale"] = True
        dates.timescale(rng, st, places)
    if base == "autosaves-folder":
        return folder(rng, lay, st, w, edge, ctx)
    if base == "autosaves-prefix":
        s = PREFIXES[edge] if edge is not None else rng.choice(PREFIXES)
        ctx["autosaves-prefix"] = s
        return string(rng, lay, st, s)
    return labels(rng, lay, st, w, edge, ctx)
