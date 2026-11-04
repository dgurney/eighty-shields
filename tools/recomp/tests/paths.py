"""Where the game's files are, for the overrides suite's states
(gen_overrides.py): the scenario object with its folders, the GAME section's
fields that the resolver reads, and names whose candidates are files of the
stdio world (files.py), for the folders, the scenario's folder and the
resolver (civ3/game/paths.cpp, docs/re/exe-os.md, 3.1 and 3.2).

The world's names are 15 bytes at most, so the candidates are short: a
scenario's folder of a letter or two, search folders of one, and the files
`f` and `q`. The folders of Civilization III and Play the World are among
them as the scenario holds them, set already (short ones), or as the
game's folders make them where they are empty: that of Civilization III
("C:\\Civ3\\") fits.

Kinds (README.md, "overrides"):

- paths-scenario: the scenario (ecx), of random bytes but its folder
  (none, one ending in '\\' or not, one of two levels, "\\"), its folders of
  Civilization III and Play the World (empty, so that they are set, or set
  already, with a '\\' at their end or without), the byte before the
  resolver's buffer (a '\\' or not, which the resolver reads where a search
  folder makes an empty folder) and the byte before each folder;
- paths-folders (a global): the scenario's search folders, separated by ';'
  (none, one, two, empty ones between, before and after them, one that
  ends in '\\');
- paths-fantasy (a global): the flag of a fantasy scenario, 0 or 1;
- paths-fantasy-folder (a global): the resolver's fantasy folder, which it
  clears: random bytes;
- paths-name: a file's name for the resolver, whose candidates are the
  names of most of the world's files;
- paths-scenario-file: a scenario file's path for set_folder: with and
  without an extension and folders, ending in '\\', empty, of the scenario's
  folder in another case, and around the 0x103 bytes it keeps;
- paths-copy: a scenario file's path for the finder: a file of the world,
  whose copies at the other candidates have its bytes or others.
"""

from __future__ import annotations

import random

from . import files
from .harness import Sparse

M32 = 0xFFFFFFFF

# The scenario's fields (civ3/include/civ3/game/scenario.h) and its size as
# far as the resolver's buffer, with room after it.
PATH, FILE, CHANGED, CIV3, PTW, FOUND = 0x128, 0x22C, 0x330, 0x333, 0x437, 0x743
FROM_SAVED_GAME = 0x332
SCENARIO_SIZE = 0x900
FIELD = 0x104
FOLDERS_SIZE = 0x1450

DIRS = [b"", b"s\\", b"d\\s\\", b"s", b"\\", b"S\\"]
# The folders of Civilization III and Play the World as the scenario holds
# them: empty, so that the getters set them, or set already.
CIV3_ROOTS = [b"c\\", b"c", b"..\\"]
PTW_ROOTS = [b"p\\", b"p", b"..\\Civ3PTW\\"]
# The game's folders as the getters leave them (C:\\Civ3\\ and its
# civ3PTW\\), and relative ones of the same folders.
DEFAULT_ROOTS = [b"..\\", b"..\\Civ3PTW\\", b"C:\\Civ3\\", b"C:\\Civ3\\civ3PTW\\"]
SEARCH_FOLDERS = [b"", b"a", b"a;b", b"b\\;a", b"a;;b", b";a;"]
FANTASY = [0, 1]
NAMES = [b"f", b"x\\f", b""]
SCENARIO_FILES = [b"s.biq", b"S.BIQ", b"d\\s.biq", b"s", b"s\\", b"", b"a.b\\c", b"..\\x",
                  b"a" * 0x102, b"a" * 0x103, b"a" * 0x100 + b".biq", b"a" * 0x101 + b".b\\"]
COPIES = [b"q", b"x\\q", b"Scenarios\\q", b"q.biq", b""]
SCENARIOS = b"Scenarios\\"

KINDS = {"paths-scenario": len(DIRS) * 2, "paths-folders": len(SEARCH_FOLDERS), "paths-fantasy": len(FANTASY),
         "paths-fantasy-folder": 1, "paths-name": len(NAMES), "paths-scenario-file": len(SCENARIO_FILES),
         "paths-copy": len(COPIES)}
# The order the kinds are made in: those the names' candidates depend on first.
ORDER = ["paths-folders", "paths-fantasy", "paths-fantasy-folder", "paths-scenario", "paths-name",
         "paths-scenario-file", "paths-copy"]
# The kinds whose files are the stdio world's.
WORLD = {"paths-name", "paths-copy"}


def text(rng: random.Random, n: int) -> bytes:
    return bytes(rng.choice(b"abcXYZ._\\") for _ in range(n))


def field(s: bytes, size: int) -> Sparse:
    """A field of `size` bytes holding `s` and its NUL, random bytes after
    (the driver's fill)."""
    out = Sparse(size)
    out[:len(s) + 1] = s + b"\0"
    return out


def scenario(rng: random.Random, lay, st, edge: int | None, ctx: dict) -> int:
    obj = Sparse(SCENARIO_SIZE)
    d = DIRS[edge % len(DIRS)] if edge is not None else rng.choice(DIRS)
    preset = edge // len(DIRS) == 1 if edge is not None else rng.random() < 0.5
    civ3 = rng.choice(CIV3_ROOTS) if preset else b""
    ptw = rng.choice(PTW_ROOTS) if preset and rng.random() < 0.8 else b""
    for at, s in ((PATH, d), (FILE, text(rng, rng.randrange(12))), (CIV3, civ3), (PTW, ptw)):
        obj[at:at + len(s) + 1] = s + b"\0"
    for at in (PTW - 1, FOUND - 1):
        if rng.random() < 0.3:
            obj[at] = ord("\\")
    # The byte before the civilization's folder is from_saved_game, a flag
    # (docs/re/bic.md, 0x332), not a path's.
    obj[FROM_SAVED_GAME] = rng.choice((0, 0, 1))
    a = lay.place(SCENARIO_SIZE, 0)
    st.write(a, obj)
    ctx["paths"] = {"dir": d, "civ3": civ3, "ptw": ptw}
    return a


def roots(p: dict, key: str) -> list[bytes]:
    """A folder of the scenario as the getter gives it: as it is, with a '\\'
    added, or the game's where it is empty."""
    r = p[key]
    if not r:
        return DEFAULT_ROOTS
    return [r if r.endswith(b"\\") else r + b"\\"]


def name_world(rng: random.Random, st, w: files.World, candidates: list[bytes], first: bytes | None = None):
    """Gives most of the world's files the names of candidates that fit (and
    the first `first`, mostly)."""
    fit = [c for c in candidates if 0 < len(c) < files.NAME_MAX]
    if not fit:
        return
    for i in range(files.NFILES):
        if i == 0 and first is not None and 0 < len(first) < files.NAME_MAX and rng.random() < 0.8:
            name = first
        elif rng.random() < 0.7:
            name = rng.choice(fit)
        else:
            continue
        st.write(w.fs + i * files.FILE_SIZE + files.F_NAME, name.ljust(files.NAME_MAX, b"\0"))
        _, attr, size = w.files[i]
        w.files[i] = (name, attr, size)


def resolver_name(rng: random.Random, lay, st, w: files.World, edge: int | None, ctx: dict) -> int:
    name = NAMES[edge] if edge is not None else rng.choice(NAMES)
    a = lay.place(len(name) + 1, rng.randrange(4))
    st.write(a, name + b"\0")
    p = ctx.get("paths", {"dir": b"", "civ3": b"", "ptw": b""})
    d = p["dir"]
    candidates = [name, b"Fantasy\\" + name] + [r + name for r in roots(p, "ptw") + roots(p, "civ3")]
    if d:
        candidates.append(d + (b"" if d.endswith(b"\\") else b"\\") + name)
        parent = b""
        if len(d) >= 2 and d.endswith(b"\\") and b"\\" in d[:-1]:
            parent = d[:d[:-1].rindex(b"\\") + 1]
        for entry in ctx.get("folders", b"").split(b";"):
            folder = parent + entry
            candidates.append(folder + (b"" if folder.endswith(b"\\") else b"\\") + name)
            # Where the folder is empty, as the byte before the buffer is.
            candidates.append(folder + name)
    name_world(rng, st, w, candidates)
    return a


def scenario_file(rng: random.Random, lay, st, edge: int | None, ctx: dict) -> int:
    s = SCENARIO_FILES[edge] if edge is not None else rng.choice(SCENARIO_FILES)
    d = ctx.get("paths", {}).get("dir", b"")
    # Now and then the file of the scenario's folder, in another case.
    if edge is None and d.endswith(b"\\") and rng.random() < 0.3:
        s = d[:-1].swapcase() + b".biq"
    a = lay.place(len(s) + 1, rng.randrange(4))
    st.write(a, s + b"\0")
    return a


def copy(rng: random.Random, lay, st, w: files.World, edge: int | None, ctx: dict) -> int:
    path = COPIES[edge] if edge is not None else rng.choice(COPIES)
    a = lay.place(len(path) + 1, rng.randrange(4))
    st.write(a, path + b"\0")
    p = ctx.get("paths", {"dir": b"", "civ3": b"", "ptw": b""})
    base = path[path.rfind(b"\\") + 1:]
    candidates = [SCENARIOS + base] + [r + SCENARIOS + base for r in roots(p, "ptw") + roots(p, "civ3")]
    name_world(rng, st, w, candidates, path)
    # The copies have the first file's bytes, mostly, so that their sums are
    # its sum; the others theirs.
    data, size, cap = w.records[0]
    for i in range(1, files.NFILES):
        if w.files[i][0] in candidates and rng.random() < 0.6:
            rec = w.fs + i * files.FILE_SIZE
            for off, v in ((files.F_SIZE, size), (files.F_DATA, data), (files.F_CAP, cap)):
                st.write(rec + off, v.to_bytes(4, "little"))
            w.records[i] = (data, size, cap)
            w.files[i] = (w.files[i][0], w.files[i][1], size)
    return a


def value(rng: random.Random, lay, st, w: files.World | None, base: str, edge: int | None, ctx: dict):
    """A value of one of KINDS; a global's is its words, or the bytes it
    sets of them."""
    if base == "paths-folders":
        s = SEARCH_FOLDERS[edge] if edge is not None else rng.choice(SEARCH_FOLDERS)
        ctx["folders"] = s
        return field(s, FOLDERS_SIZE)
    if base == "paths-fantasy":
        return FANTASY[edge] if edge is not None else rng.choice((0, 1, 1))
    if base == "paths-fantasy-folder":
        # Random bytes, which the resolver clears: the driver's fill.
        return Sparse(FOLDERS_SIZE)
    if base == "paths-scenario":
        return scenario(rng, lay, st, edge, ctx)
    if base == "paths-scenario-file":
        return scenario_file(rng, lay, st, edge, ctx)
    if w is None:
        raise RuntimeError(f"a {base} argument needs the stdio world")
    if base == "paths-name":
        return resolver_name(rng, lay, st, w, edge, ctx)
    return copy(rng, lay, st, w, edge, ctx)
