"""The start-up's folders, language, labels and fonts, for the overrides
suite's states (gen_overrides.py): the language, the text labels' table with
the popups' OK and Cancel, and files of the stdio world (files.py) at the
names of the folders that the start-up makes and of the stale font file it
removes (civ3/game/install.cpp, docs/re/exe-os.md, 1.4 and 3.4).

Kinds (README.md, "overrides"), all of them globals:

- startup-folders: the language, 0 to 3 (2 keeps Cancel's case), with the
  world's records at Saves, Saves\\Auto and Scenarios now and then, as
  directories or files;
- startup-labels: the labels' table, OK's and Cancel's labels (and the
  dword after them) of mixed case, code page 1252's letters, empty or long;
- startup-font: the default font, jgl's object, which the start-up passes
  on before it makes its own, with the world's record at LSANS.fot now and then, a file,
  read-only or not, or a directory.
"""

from __future__ import annotations

import random

from . import files
from .harness import Sparse

FOLDERS = [b"Saves", b"Saves\\Auto", b"Scenarios"]
FONT_FILE = b"LSANS.fot"
LANGUAGES = [0, 1, 2, 3]
LABELS = [b"Cancel", b"oK", b"", b"Abbrechen \xe4\xf6", b"x" * 60]
# The labels' table as far as OK's and Cancel's labels, and the offsets they
# are at: Cancel and OK at 0x378 and 0x374 (civ3/game/install.cpp), and the
# dword after them.
SLOTS, TABLE = (0x37c, 0x378, 0x374), 0x380
# The default font's object, which nothing here reads.
FONT_SIZE = 0x40

KINDS = {"startup-folders": len(LANGUAGES), "startup-labels": len(LABELS), "startup-font": 1}
ORDER = ["startup-folders", "startup-labels", "startup-font"]
WORLD = {"startup-folders", "startup-font"}


def string(rng: random.Random, lay, st, s: bytes) -> int:
    a = lay.place(len(s) + 1, rng.randrange(4))
    st.write(a, s + b"\0")
    return a


def place(rng: random.Random, st, w: files.World, taken: set[int], name: bytes, attrs: list[int]):
    """Gives a record of the world that no other name took `name`, with one
    of `attrs`, now and then."""
    free = [i for i in range(files.NFILES) if i not in taken]
    if not free or rng.random() < 0.4:
        return
    i = rng.choice(free)
    taken.add(i)
    attr = rng.choice(attrs)
    rec = w.fs + i * files.FILE_SIZE
    st.write(rec + files.F_NAME, name.ljust(files.NAME_MAX, b"\0"))
    st.write(rec + files.F_ATTR, bytes([attr]))
    _, _, size = w.files[i]
    w.files[i] = (name, attr, 0 if attr & files.ATTR_DIRECTORY else size)


def folders(rng: random.Random, st, w: files.World, edge: int | None) -> int:
    taken: set[int] = set()
    for name in FOLDERS:
        place(rng, st, w, taken, name, [files.ATTR_DIRECTORY, files.ATTR_DIRECTORY, files.ATTR_NORMAL])
    return LANGUAGES[edge] if edge is not None else rng.choice(LANGUAGES)


def labels(rng: random.Random, lay, st, edge: int | None) -> int:
    # Labels at the three offsets: Cancel's, OK's and the dword after them.
    table = Sparse(TABLE)
    first = LABELS[edge] if edge is not None else rng.choice(LABELS)
    for o, s in zip(SLOTS, [first, rng.choice(LABELS), rng.choice(LABELS)]):
        table[o:o + 4] = string(rng, lay, st, s).to_bytes(4, "little")
    at = lay.place(TABLE, 0)
    st.write(at, table)
    return at


def font(rng: random.Random, lay, st, w: files.World, edge: int | None) -> int:
    place(rng, st, w, set(), FONT_FILE,
          [files.ATTR_NORMAL, files.ATTR_ARCHIVE | files.ATTR_READONLY, files.ATTR_DIRECTORY])
    # The font that jgl's font system made at the start (docs/re/exe-os.md,
    # 1.3 #10), which the start-up only passes on: an object of its own.
    return lay.place(FONT_SIZE, 0)


def value(rng: random.Random, lay, st, w: files.World | None, base: str, edge: int | None, ctx: dict) -> int:
    """A value of one of KINDS."""
    if base == "startup-labels":
        return labels(rng, lay, st, edge)
    if w is None:
        raise RuntimeError(f"a {base} global needs the stdio world")
    if base == "startup-folders":
        return folders(rng, st, w, edge)
    return font(rng, lay, st, w, edge)
