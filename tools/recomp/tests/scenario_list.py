"""The scenario list, for the overrides suite's states (gen_overrides.py;
civ3/game/scenario_list.cpp, docs/re/exe-os.md, 3.5): the scenario screen
with its list box, the screen's three name lists and Conquests!' search's
static one, with their nodes and items, the files of the stdio world
(files.py) that the folders' listings find, the scenario's folders of
Civilization III and Play the World, and Latest Scenario in the
preferences' table.

The world's names are 15 bytes at most and compared exactly, and its
listings match a pattern's last component only (tests/platform/file.cpp),
so that every folder's listing of "*.BIQ" finds the same files: the
scenarios' names are short, with their extensions in upper case, the
case the patterns have. The name lists' vtable holds copies of the game's
fill of an item and free of its name (COPIED), which the lists' add and
the search's emptying call; their nodes' and items' virtual bases have
vtables of callbacks, which the emptying deletes them through.

Kinds (README.md, "overrides"):

- slist-screen, slist-campaign-screen: the scenario screen (ecx), of random
  bytes but its vtable (thiscall0 at the slots the choice calls), its
  folders' flag (Conquests!' or the Scenarios folders; always Conquests!'
  for the campaign screen, which the Campaigns screen makes with 0), and
  its list box's vbtable, the game's, whose second virtual base has
  thiscall4 at its slot 4 and as many rows as the lists have files (which
  the set-up's adds would have made); the world gets scenario files of
  three extensions, mostly, now and then a directory of such a name;
- slist-empty (globals, in place): a list as the screen's destructor leaves
  it, without nodes, with stale fields the add does not read;
- slist-lists, slist-filled (globals, in place): the three lists as the
  fill leaves them, in the order the toml names them: none to four nodes
  each, of distinct names sorted without case (a name now and then in
  two folders, the fill's unstable sort's only ties), with ids that are a
  permutation of each list's range in the listings' order and the tags of
  the folders they come from (only the first list's, of the current
  folder, for a screen of Conquests!); slist-filled has a file at least,
  as the list box's choice needs;
- slist-made (a global): the bit of Conquests!' search's list being made,
  set or not; slist-conquests (a global, in place): that list, all zeros
  (.bss) before it is made, else empty or with the nodes of earlier
  searches that found their file, which the search keeps;
- slist-vtable (a global): the name lists' vtable, the copies of the
  item's fill and the name's free;
- slist-civ3-root, slist-ptw-root (globals, in place): the scenario's
  folders of Civilization III and Play the World, set already (short
  ones) or empty, which the getters then set to the release's;
- slist-name: the search's name, a campaign's: the name of one of the
  world's BIQ files without its extension, of one an earlier search kept,
  or of none;
- slist-id: the list box's choice, the id of one of the lists' files;
- slist-latest (a global, in place: Latest Scenario's key): the key, and
  in the preferences' table "Prefs Format" 2 (now and then 1, which reads
  no string) and Latest Scenario: the path of one of the lists' files, as
  the list box's choice makes it, in another case now and then, another
  path, an empty one, or none.
"""

from __future__ import annotations

import random
import struct

from . import files

M32 = 0xFFFFFFFF

# The name lists (civ3/include/civ3/game/scenario_list.h): a list's size and
# the fields the states set (its arena and its base's 0, as its constructor
# makes them), a node's size and an item's. A node is its vbtable, id,
# item, next, prev and its base's vtable and arena; an item its vbtable,
# name, a dword, tag and its base's vtable and arena.
LIST_SIZE, NODE_SIZE, ITEM_SIZE = 0x30, 0x1C, 0x18
L_FIRST, L_CURSOR, L_COUNT, L_INDEX, L_NAME, L_UNKNOWN, L_TAG = 0x08, 0x0C, 0x10, 0x14, 0x1C, 0x20, 0x24
TAG_CONQUESTS, TAG_PTW, TAG_CIV3 = 0x51434942, 0x58434942, 0x20434942
# The scenario screen: its size, the list box and its vbtable (the game's:
# the second virtual base 0x5d8 bytes from the vbptr), the base's fields,
# the folders' flag and the vtable's slots that the choice calls.
SCREEN_SIZE, LIST_BOX, SCENARIOS = 0x290C, 0x2230, 0x2908
LIST_BOX_VBTABLE = (0xFFFFFFFC, 0x60, 0x5D8)
BASE = LIST_BOX + 4 + 0x5D8
BASE_COUNT = 0xD0
SCREEN_SLOTS = (0x124, 0x128)
# The scenario's folders' fields' size.
ROOT_SIZE = 0x104
# The files of each list's extension, as the world names them; a few of
# each, so that the lists' names repeat across folders now and then.
NAMES = {0: [b"a.BIQ", b"B.BIQ", b"c_d.BIQ", b"Ab.BIQ", b"z.BIQ"],
         1: [b"a.BIX", b"b.BIX", b"Bb.BIX", b"x y.BIX", b"_.BIX"],
         2: [b"a.BIC", b"C.BIC", b"cc.BIC", b"e (h).BIC", b"q.BIC"]}
# The tags each list's files have: the current folder's BIQs in the first,
# the others' BIQs and every BIX in the second, every BIC in the third.
TAGS = {0: [TAG_CONQUESTS], 1: [TAG_PTW, TAG_CIV3, TAG_CONQUESTS], 2: [TAG_CIV3, TAG_PTW, TAG_CONQUESTS]}
FOLDERS = {0: b"Conquests\\", 1: b"Scenarios\\"}
# The scenario's folders as it holds them: set already, or empty.
CIV3_ROOTS = [b"c\\", b"..\\", b"c", b""]
PTW_ROOTS = [b"p\\", b"..\\Civ3PTW\\", b"p", b""]
# The releases' folders, which the getters set where the scenario has none.
DEFAULT_ROOTS = {"steam": (b"..\\", b"..\\Civ3PTW\\"), "gog": (b"C:\\Civ3\\", b"C:\\Civ3\\civ3PTW\\")}
LATEST_KEY, FORMAT_KEY = b"Latest Scenario", b"Prefs Format"
# The game's copies in the name lists' vtable: the item's fill (slot 0) and
# the free of its name (slot 4).
COPIED = ("name_list_fill_item", "name_list_free_item")

KINDS = {"slist-screen": 2, "slist-campaign-screen": 2, "slist-empty": 1, "slist-lists": 3, "slist-filled": 3,
         "slist-made": 2, "slist-conquests": 3, "slist-vtable": 1, "slist-civ3-root": len(CIV3_ROOTS),
         "slist-ptw-root": len(PTW_ROOTS), "slist-name": 3, "slist-id": 3, "slist-latest": 6}
# The order the kinds are made in: the screen, which names the world's files
# and says which folders it lists, then the lists, which the search's name,
# the choice's id and Latest Scenario take a file of.
ORDER = ["slist-screen", "slist-campaign-screen", "slist-made", "slist-vtable", "slist-civ3-root", "slist-ptw-root",
         "slist-empty", "slist-lists", "slist-filled", "slist-conquests", "slist-name", "slist-id", "slist-latest"]
WORLD = {"slist-screen", "slist-campaign-screen", "slist-name", "slist-latest"}
GUESTS = {"slist-screen": (("thiscall0", None), ("thiscall4", None)),
          "slist-campaign-screen": (("thiscall0", None), ("thiscall4", None))}
# The kinds whose lists the copies' fill and free are in.
COPYING = {"slist-vtable"}


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def words(data: bytes) -> list[int]:
    return [int.from_bytes(data[o:o + 4], "little") for o in range(0, len(data), 4)]


def string(rng: random.Random, lay, st, s: bytes) -> int:
    a = lay.place(len(s) + 1, rng.randrange(4))
    st.write(a, s + b"\0")
    return a


def name_world(rng: random.Random, st, w: files.World, ctx: dict):
    """Most of the world's files renamed scenario files of the lists'
    extensions, a few of them directories; the names of the BIQ files that
    are not, which the search lists, into ctx."""
    pool = [n for names in NAMES.values() for n in names]
    for i in rng.sample(range(files.NFILES), rng.randrange(2, files.NFILES)):
        name = rng.choice(pool)
        if any(n == name for n, _, _ in w.files):
            continue
        rec = w.fs + i * files.FILE_SIZE
        st.write(rec + files.F_NAME, name.ljust(files.NAME_MAX, b"\0"))
        _, attr, size = w.files[i]
        if not attr or rng.random() < 0.1:
            attr = files.ATTR_DIRECTORY if rng.random() < 0.5 else files.ATTR_NORMAL
            st.write(rec + files.F_ATTR, d(attr))
        w.files[i] = (name, attr, size)
    ctx["slist-biq"] = [n for n, a, _ in w.files
                        if a and not a & files.ATTR_DIRECTORY and n.endswith(b".BIQ")]


def screen(rng: random.Random, lay, st, w: files.World | None, edge: int | None, ctx: dict, guests: dict[str, int],
           campaign: bool) -> int:
    s = bytearray(rng.randbytes(SCREEN_SIZE))
    flag = 0 if campaign else edge % 2 if edge is not None else rng.randrange(2)
    vtable = lay.place(SCREEN_SLOTS[-1] + 4, 0)
    st.write(vtable, b"".join(d(guests["thiscall0"] if 4 * k in SCREEN_SLOTS else rng.getrandbits(32))
                              for k in range(SCREEN_SLOTS[-1] // 4 + 1)))
    s[0:4] = d(vtable)
    vbtable = lay.place(4 * len(LIST_BOX_VBTABLE), 0)
    st.write(vbtable, b"".join(d(v) for v in LIST_BOX_VBTABLE))
    s[LIST_BOX + 4:LIST_BOX + 8] = d(vbtable)
    base_vtable = lay.place(8, 0)
    st.write(base_vtable, d(rng.getrandbits(32)) + d(guests["thiscall4"]))
    s[BASE:BASE + 4] = d(base_vtable)
    s[BASE + BASE_COUNT:BASE + BASE_COUNT + 4] = bytes(4)
    s[SCENARIOS:SCENARIOS + 4] = d(flag)
    a = lay.place(SCREEN_SIZE, 0)
    st.write(a, bytes(s))
    ctx["slist-scenarios"] = flag
    ctx["slist-screen"] = a
    if w is not None:
        name_world(rng, st, w, ctx)
    return a


def constructed(rng: random.Random, places: dict[str, int]) -> bytearray:
    """A list as its constructor leaves it, its item's fields stale."""
    b = bytearray(LIST_SIZE)
    b[0:4] = d(places["name_list_vtable"])
    b[4:8] = d(places["name_list_vbtable"])
    b[L_CURSOR:L_CURSOR + 4] = d(rng.choice((0, rng.getrandbits(32))))
    b[L_NAME:L_NAME + 4] = d(rng.getrandbits(32))
    b[L_UNKNOWN:L_UNKNOWN + 4] = d(rng.choice((0, rng.getrandbits(32))))
    b[L_TAG:L_TAG + 4] = d(rng.choice((TAG_CONQUESTS, TAG_PTW, TAG_CIV3, rng.getrandbits(32))))
    b[0x28:0x2C] = d(rng.getrandbits(32))
    return b


def nodes(rng: random.Random, lay, st, places: dict[str, int], entries: list[tuple[int, bytes, int]],
          b: bytearray, cursor: int | None = None):
    """The list `b` given nodes of (id, name, tag), in their order, in a circle,
    and its cursor on the node `cursor` (or any), its index with it."""
    if not entries:
        return
    at = [lay.place(NODE_SIZE, 0) for _ in entries]
    for k, (ident, name, tag) in enumerate(entries):
        item = lay.place(ITEM_SIZE, 0)
        st.write(item, d(places["name_item_vbtable"]) + d(string(rng, lay, st, name)) + d(0) + d(tag)
                 + d(places["name_item_vtable"]) + d(0))
        st.write(at[k], d(places["name_node_vbtable"]) + d(ident) + d(item) + d(at[(k + 1) % len(at)])
                 + d(at[k - 1]) + d(places["name_node_vtable"]) + d(0))
    k = cursor if cursor is not None else rng.randrange(len(at))
    b[L_FIRST:L_FIRST + 4] = d(at[0])
    b[L_CURSOR:L_CURSOR + 4] = d(at[k])
    b[L_COUNT:L_COUNT + 4] = d(len(at))
    b[L_INDEX:L_INDEX + 4] = d(k)


def filled(rng: random.Random, lay, st, places: dict[str, int], edge: int | None, ctx: dict, least: bool) -> list[int]:
    """One of the screen's lists, the next of the three, as the fill leaves
    it; the last writes the list box's rows."""
    i = ctx.setdefault("slist-index", 0)
    ctx["slist-index"] = i + 1
    flag = ctx.get("slist-scenarios", 1)
    if flag == 0 and i > 0:
        n = 0
    else:
        n = [0, 1, 4][edge] if edge is not None else rng.choice((0, 1, 2, 3, 4))
    if least and i == 0:
        n = max(n, 1)
    # Distinct names, but now and then one in two folders (the same name of
    # another tag), sorted without case.
    names = rng.sample(NAMES[i], n)
    if n >= 2 and i > 0 and rng.random() < 0.2:
        names[1] = names[0]
    tags = [rng.choice(TAGS[i]) for _ in names]
    if len(set(names)) < len(names) and tags[0] == tags[1]:
        tags[1] = next(t for t in TAGS[i] if t != tags[0])
    order = sorted(range(n), key=lambda k: names[k].lower())
    first = ctx.setdefault("slist-ids", 0)
    ids = list(range(first, first + n))
    rng.shuffle(ids)
    ctx["slist-ids"] = first + n
    entries = [(ids[k], names[o], tags[o]) for k, o in enumerate(order)]
    b = constructed(rng, places)
    nodes(rng, lay, st, places, entries, b)
    ctx.setdefault("slist-files", []).extend((i, ident, name, tag) for ident, name, tag in entries)
    if i == 2 and "slist-screen" in ctx:
        st.write(ctx["slist-screen"] + BASE + BASE_COUNT, d(ctx["slist-ids"]))
    return words(bytes(b))


def conquests(rng: random.Random, lay, st, places: dict[str, int], edge: int | None, ctx: dict) -> list[int]:
    """Conquests!' search's list: zeros before it is made, else empty or
    with the files of earlier searches that found theirs, each search's
    ids from 0, the cursor on the file the last one found."""
    if not ctx.get("slist-made", 1):
        return words(bytes(LIST_SIZE))
    e = edge if edge is not None else rng.choices(range(3), (2, 2, 1))[0]
    b = constructed(rng, places)
    entries = []
    for _ in range([0, 1, 2][e]):
        names = rng.sample(NAMES[0], rng.randrange(1, 4))
        entries += [(k, name, TAG_CONQUESTS) for k, name in enumerate(names)]
    nodes(rng, lay, st, places, entries, b)
    ctx["slist-kept"] = [name for _, name, _ in entries]
    return words(bytes(b))


def root(rng: random.Random, edge: int | None, ctx: dict, roots: list[bytes], key: str) -> list[int]:
    r = roots[edge] if edge is not None else rng.choices(roots, (3, 3, 1, 2))[0]
    ctx[key] = r
    return words((r + b"\0" + rng.randbytes(ROOT_SIZE - len(r) - 1)).ljust(ROOT_SIZE + 3 & ~3, b"\0"))


def effective(ctx: dict, key: str, gog: bool) -> bytes:
    """A folder as its getter gives it: the scenario's with a '\\' at its
    end, or the release's where it has none."""
    r = ctx.get(key, b"")
    if not r:
        return DEFAULT_ROOTS["gog" if gog else "steam"][0 if key == "slist-civ3" else 1]
    return r if r.endswith(b"\\") else r + b"\\"


def latest(rng: random.Random, st, w: files.World, edge: int | None, ctx: dict, places: dict[str, int]) -> list[int]:
    """Latest Scenario's key in place, and the preferences' table's format
    and Latest Scenario."""
    e = edge if edge is not None else rng.choices(range(6), (6, 3, 2, 1, 1, 1))[0]
    gog = "registry_civ3_key" in places
    folder = FOLDERS[ctx.get("slist-scenarios", 1)]
    listed = ctx.get("slist-files", [])
    paths = []
    for _, _, name, tag in listed:
        r = effective(ctx, "slist-civ3", gog) if tag == TAG_CIV3 else \
            effective(ctx, "slist-ptw", gog) if tag == TAG_PTW else b""
        paths.append(r + folder + name)
    value: bytes | None
    if e in (0, 1) and paths:
        value = rng.choice(paths)
        if e == 1:
            value = value.swapcase()
    elif e == 2:
        value = folder + b"gone.BIQ"
    elif e == 3:
        value = b""
    elif e == 4:
        value = None
    else:
        value = rng.choice(paths) if paths else b"x"
    value = value[:files.PROFILE_VALUE - 1] if value is not None else None
    fmt = b"1" if e == 5 else b"2"
    # The table rewritten: the format and Latest Scenario (or not) in two
    # of its entries, none in the others, which only the preferences' other
    # tests read.
    table = bytearray(files.NPROFILE * files.PROFILE_ENTRY)
    for k, (key, v) in zip(rng.sample(range(files.NPROFILE), 2), ((FORMAT_KEY, fmt), (LATEST_KEY, value))):
        if v is not None:
            at = k * files.PROFILE_ENTRY
            table[at:at + files.PROFILE_ENTRY] = \
                key.ljust(files.PROFILE_KEY, b"\0") + v.ljust(files.PROFILE_VALUE, b"\0")
    st.write(w.fs + files.FS_PROFILE, bytes(table))
    w.profile = [FORMAT_KEY] + ([LATEST_KEY] if value is not None else [])
    return words(LATEST_KEY + b"\0")


def value(rng: random.Random, lay, st, w: files.World | None, base: str, edge: int | None, ctx: dict,
          places: dict[str, int], guests: dict[str, int]):
    """A value of one of KINDS."""
    # An item whose name the heap cannot copy keeps a null one, which the
    # sort and the searches then read, and the C runtime's atexit needs the
    # thread's data: neither an allocation nor TlsSetValue fails
    # (gen_overrides.make_args).
    ctx["allocations-hold"] = True
    if base in ("slist-screen", "slist-campaign-screen"):
        return screen(rng, lay, st, w, edge, ctx, guests, base == "slist-campaign-screen")
    if base == "slist-empty":
        return words(bytes(constructed(rng, places)))
    if base in ("slist-lists", "slist-filled"):
        return filled(rng, lay, st, places, edge, ctx, base == "slist-filled")
    if base == "slist-made":
        made = edge if edge is not None else int(rng.random() < 0.8)
        ctx["slist-made"] = made
        return made
    if base == "slist-conquests":
        return conquests(rng, lay, st, places, edge, ctx)
    if base == "slist-vtable":
        return [guests[f"copy:{n}"] for n in COPIED]
    if base == "slist-civ3-root":
        return root(rng, edge, ctx, CIV3_ROOTS, "slist-civ3")
    if base == "slist-ptw-root":
        return root(rng, edge, ctx, PTW_ROOTS, "slist-ptw")
    if base == "slist-name":
        e = edge if edge is not None else rng.choices(range(3), (5, 2, 2))[0]
        pool = [ctx.get("slist-biq", []), ctx.get("slist-kept", []), [b"gone.BIQ"]][e] or [b"gone.BIQ"]
        return string(rng, lay, st, rng.choice(pool).rsplit(b".", 1)[0])
    if base == "slist-id":
        listed = ctx.get("slist-files", [])
        if not listed:
            raise RuntimeError("an slist-id needs slist-filled lists")
        if edge is not None:
            listed = [f for f in listed if f[0] == edge] or listed
        return rng.choice(listed)[1]
    if base == "slist-latest":
        if w is None:
            raise RuntimeError("an slist-latest needs the stdio world")
        return latest(rng, st, w, edge, ctx, places)
    raise RuntimeError(base)
