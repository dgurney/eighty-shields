"""The engine's INI file, for the overrides suite's states (gen_overrides.py):
the object whose path its reads take, of its folder and its name, and its
section (civ3/engine/ini_file.cpp, docs/re/engine.md, "INI files").

Kinds (README.md, "overrides"):

- ini-file: the file, its folder null (the current directory's copy is
  made then), empty or a folder, its name null, empty or a name, of
  lengths around the 0x200 bytes of its path with the folder, its
  section empty or a name, and its path what an earlier read left.
"""

from __future__ import annotations

import random

from .harness import Sparse

# The game's folder, which the tester's GetCurrentDirectoryA gives, as the
# platform names it (platform/vfs.h).
GAME_FOLDER = b"C:\\Civ3\\Conquests"
PATH, SECTION, SIZE = 0x0c, 0x20c, 0x250

KINDS = {"ini-file": 7}


def string(rng: random.Random, lay, st, s: bytes) -> int:
    a = lay.place(len(s) + 1, rng.randrange(4))
    st.write(a, s + b"\0")
    return a


def value(rng: random.Random, lay, st, edge: int | None) -> int:
    """An INI file of the kind's edge `edge`: 0 without a folder, 1 without a
    name, 2 without a section, 3 to 5 a folder and name of 0x1ff, 0x200 and
    0x201 bytes with the '\\' (0x200 fits, its NUL in the section's first
    byte), 6 a short one; random otherwise."""
    e = edge if edge is not None else rng.randrange(7)
    folder = rng.choice([b"", b"Art\\Units\\Warrior", b"C:\\x"])
    folder_null = e == 0 or edge is None and rng.random() < 0.3
    base = len(GAME_FOLDER) if folder_null else len(folder)
    name = rng.choice([b"", b"Warrior.ini", b"a"])
    if e in (3, 4):
        # Folder, '\' and name, without the NUL, of 0x1ff or 0x200 bytes.
        name = b"n" * (0x1fe + (e - 3) - base)
    b = Sparse(SIZE)
    b[4:8] = (0 if folder_null else string(rng, lay, st, folder)).to_bytes(4, "little")
    b[8:12] = (0 if e == 1 else string(rng, lay, st, name)).to_bytes(4, "little")
    section = b"" if e == 2 else rng.choice([b"Animations", b"s"])
    b[SECTION:SECTION + len(section) + 1] = section + b"\0"
    if rng.random() < 0.5:
        b[PATH] = 0
    a = lay.place(SIZE, rng.randrange(4))
    st.write(a, b)
    return a
