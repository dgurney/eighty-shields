"""The campaigns' record and the high scores, for the overrides suite's
states (gen_overrides.py; civ3/game/hall_of_fame.cpp, docs/re/exe-os.md,
3.9): the record with its vector of entries, the files of the stdio world
(files.py) that its file, the folder of Conquests!' scenarios, Labels.txt
and HighScores.cv3 are, the scenario's civilizations and difficulties that a
win's entry names, the Campaigns screen and the Hall of Fame's lists.

The record's virtual methods are callbacks (overrides.toml's vtable global):
its size is its DataIO's size and 8 (record0), so that its file is small; its
write writes nothing (record1); its read (campaign_read) puts up to three
entries in use, named "a" or "b" by turns, with scores and difficulties from
the queue's result, as a file's would. Its entries' destructor is a callback
too (thiscall1), which the vector's own methods, copies of the game's, call.
The world's names are 15 bytes at most, so the names are short: the
record's file, Labels.txt's and HighScores.cv3's are a letter or two, the
scenarios' folder "c\\" or none, and the campaigns' labels short prefixes of
the world's files' names.

Kinds (README.md, "overrides"):

- hof-record: the record (ecx), of random bytes but its vtable (the
  global's), its DataIO's size (small), its count and its entries: none, or
  10 to 13 of them, with room for more now and then, the count from none to
  all of them (where create makes the vector grow), each with the entries'
  vtable and a name of the world's files, one without its extension, "x",
  "a", "b" or none; hof-record-global, the same in place (campaign_record);
- hof-file (a global): the pointer to the record's file's name, "h", and
  the world's file of that name: one that the mapped file maps, an empty one
  and a directory, which it does not, none, or a read-only one, which create
  cannot make again;
- hof-folder (a global, in place): the folder of Conquests!' scenarios, "c\\"
  or none;
- hof-scenario-file (a global, in place): the scenario's file whose name a
  campaign's win at the end of the game takes: in a folder or two, with an
  extension, two dots, none, or an empty name;
- hof-labels (a global, in place): the 19 labels, the campaigns' names from
  the tenth: prefixes of the world's files' names (of the "*.BIQ" that the
  create lists, two of which the world now has), others, empty ones (which
  every name starts with) and long ones;
- hof-labels-file (a global): the pointer to Labels.txt's name, "L.txt",
  and the world's file of that name: one with #CAMPAIGN_RECORD and 19 lines
  after it, short ones, which the constructor copies, one without the key,
  or none;
- hof-name: a campaign's name for record_add: "a", "b" (the read's), "x",
  or none (a cleared entry's);
- hof-civ, hof-difficulty, hof-player: the index of one of the scenario's
  civilizations, of its difficulties and of one of the first four players
  (a global, screen_player): never another, which the arrays do not have
  and the game never passes, nor the barbarians', which no one plays;
- hof-civs, hof-difficulties (globals): the scenario's civilizations, four,
  each a vtable of the getter (which answers with the object, whose first
  bytes are then its noun), and its difficulties, eight, with short names or
  empty ones; the arrays are sparse, as only the vtables and the names are
  read;
- hof-screen: the Campaigns screen (ecx), of random bytes but the Next
  button's vtable (thiscall0 at 8) and the background's size, and the image
  that pcx_read's stub gives the surface (HOF_IMAGE): none, or one whose
  vtable has thiscall0 at its size's slots;
- hof-scores-out, hof-scores-in (globals, in place): HighScores.cv3's name,
  "S", and the world's file of that name, that the writer appends to and
  the reader reads: none (with a free record for the writer's), an empty
  one (the writer's), or 1 to 4 lines as the writer writes them, names with
  '_' and without, numbers of every size, the last line with its newline or
  without; never an empty one for the reader, whose read then fills its
  entry with what the stack holds; and no failure of the world's, which
  would have the writer's fopen fail (and fprintf crash, as in the game) or
  a read fail short of the end, which the reader's loop never reaches;
- hof-hall: the Hall of Fame (ecx), of random bytes but its two lists, of
  none to two nodes each, whose vtable has thiscall1 at its destructor's
  slot;
- hof-players (a global, players): the first four players' race,
  difficulty, score (a float) and victory points (the second of
  unknown_11c8), where players has them and at their named globals, which
  the originals read, and the leader's name that player_leader_name's stub
  gives (HOF_LEADER): with spaces, without, empty or with bytes from 0x80
  up.
"""

from __future__ import annotations

import random
import struct

from . import files, saves
from .harness import DATA, FIXED_SLOTS_END, Sparse

M32 = 0xFFFFFFFF

# The slots of the stubs' results: player_leader_name's name and the image
# that pcx_read's puts in its surface.
HOF_LEADER, HOF_IMAGE = DATA + 0x80, DATA + 0x84

# The record and an entry (civ3/include/civ3/game/hall_of_fame.h).
RECORD_SIZE, ENTRY_SIZE = 0x34, 0x348
DATAIO_SIZE_FIELD, RECORD_COUNT, RECORD_ENTRIES = 0x0C, 0x20, 0x24
ENTRY_NAME, ENTRY_SCORE, ENTRY_DIFFICULTY = 0x20, 0x128, 0x134
ENTRY_CIV_NAME, ENTRY_DIFFICULTY_NAME = 0x140, 0x244
# The record's edge states: the entries' number (0: no vector) and the count.
RECORD_EDGES = [(10, 0), (10, 3), (10, 10), (11, 11), (0, 0), (13, 2), (12, 12)]
ENTRY_NAMES = [b"x", b"a", b"b", b""]
# The record's file and its edge states: (attributes or None, non-empty).
HOF_NAME = b"h"
FILE_EDGES = [(files.ATTR_NORMAL, True), (None, False), (files.ATTR_NORMAL, False), (files.ATTR_DIRECTORY, False),
              (files.ATTR_ARCHIVE | files.ATTR_READONLY, True)]
FOLDERS = [b"c\\", b""]
# The scenario's files of a campaign's win (the end of the game's).
SCENARIO_FILES = [b"c\\1 Mesopotamia.biq", b"a\\b\\x.y.biq", b"q\\noext", b"\\.", b"d\\"]
# The labels: 19 of 0x104 bytes, the campaigns' from the tenth.
LABEL_SIZE, LABEL_COUNT, FIRST_CAMPAIGN = 0x104, 19, 10
LABELS_SIZE = LABEL_SIZE * LABEL_COUNT
# The scenarios the create lists ("*.BIQ"), and the campaigns' labels' edge
# states: their prefixes, other names, empty ones, long ones.
SCENARIOS = [b"1Ma.BIQ", b"2rx.biq", b"3a.BIQ", b"1M", b"1M.b.BIQ"]
LABEL_EDGES = [[b"1M", b"2r", b"3"], [b"zz"], [b""], [b"1Ma", b"1Mab"], [b"1M" + b"q" * 0x40]]
LABELS_NAME = b"L.txt"
LABELS_KEY = b"#CAMPAIGN_RECORD"
SCORES_NAME = b"S"
# The text of the sizes the conversions of %d take, signs and all.
SCORE_NUMBERS = [0, 1, -1, 7, 230, 2373, 0x7FFFFFFF, -0x80000000, 100000]
# The civilizations and difficulties: their numbers and records' sizes,
# and a difficulty's name's offset.
CIVS, CIV_SIZE = 4, 0x974
# The scenario's fields of their arrays (scenario.h), which the originals
# read at their named globals.
SCENARIO_CIVILIZATIONS, SCENARIO_DIFFICULTIES = 0x3CC8, 0xBB8
DIFFICULTIES, DIFFICULTY_SIZE, DIFFICULTY_NAME = 8, 0x7C, 4
# The Campaigns screen (CampaignScreen): its size, the background's size's
# fields, the Next button's place and the vtable slots that the set-up calls
# on it and on the background's image.
SCREEN_SIZE, SCREEN_WIDTH, SCREEN_HEIGHT, NEXT_BUTTON = 0x1AA4, 0x58C, 0x590, 0x13CC
BUTTON_SLOTS, IMAGE_SLOTS = 0x10, 0xE0
# The Hall of Fame (HallOfFame): its size, its lists' places, and a node's
# size and next.
HALL_SIZE, HALL_LISTS, NODE_SIZE, NODE_NEXT = 0x2544, (0x252C, 0x2538), 0x11C, 0x118
# A player's fields (player.h) that the writer reads, and the named globals
# the originals read them at.
PLAYER_SIZE = 0x20E4
PLAYER = {"race": (0x20, "players_race"), "difficulty": (0x30, "players_difficulty"),
          "score": (0x4C, "players_score"), "victory_points": (0x11CC, "players_victory_points")}
LEADERS = [b"Attila", b"Julius Caesar", b"", b"a  b ", b"\xe9l\xe8ve"]

KINDS = {"hof-record": len(RECORD_EDGES), "hof-record-global": len(RECORD_EDGES), "hof-file": len(FILE_EDGES),
         "hof-folder": len(FOLDERS), "hof-labels": len(LABEL_EDGES), "hof-labels-file": 3,
         "hof-name": len(ENTRY_NAMES), "hof-civs": 1, "hof-difficulties": 2, "hof-screen": 2,
         "hof-scores-out": 3, "hof-scores-in": 2, "hof-hall": 3, "hof-players": len(LEADERS),
         "hof-civ": CIVS - 1, "hof-difficulty": DIFFICULTIES, "hof-player": 3,
         "hof-scenario-file": len(SCENARIO_FILES)}
# The order the kinds are made in: the labels, which name the world's files,
# before the record, whose entries take their names.
ORDER = ["hof-labels", "hof-folder", "hof-file", "hof-labels-file", "hof-scores-out", "hof-scores-in", "hof-record",
         "hof-record-global", "hof-name", "hof-civs", "hof-difficulties", "hof-screen", "hof-hall", "hof-players",
         "hof-civ", "hof-difficulty", "hof-player", "hof-scenario-file"]
WORLD = {"hof-labels", "hof-file", "hof-labels-file", "hof-scores-out", "hof-scores-in", "hof-record",
         "hof-record-global"}
GUESTS = {"hof-civs": (("getter", None),), "hof-screen": (("thiscall0", None), ("surface_width", None),
                                                          ("surface_height", None)),
          "hof-hall": (("thiscall1", None),)}


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def words(data: bytes) -> list[int]:
    return [int.from_bytes(data[o:o + 4], "little") for o in range(0, len(data), 4)]


def string(rng: random.Random, lay, st, s: bytes) -> int:
    a = lay.place(len(s) + 1, rng.randrange(4))
    st.write(a, s + b"\0")
    return a


def world_file(rng: random.Random, st, w: files.World, name: bytes, attr: int | None, data: bytes | None,
               avoid: tuple[bytes, ...] = ()) -> int | None:
    """The world's file `name`: one of its records renamed, with `attr`
    and `data` (as much as its room holds), or none of that name for
    None. The record's index, or None."""
    for i, (n, a, _) in enumerate(w.files):
        if n == name:
            saves.set_file(st, w, i, name=b"z.zz" if attr is None else None)
            if attr is None:
                return None
            break
    else:
        if attr is None:
            return None
        slots = [i for i, (n, _, _) in enumerate(w.files) if n not in avoid]
        if not slots:
            return None
        i = rng.choice(slots)
    at, _, cap = w.records[i]
    if data is not None and len(data) > cap:
        data = data[:cap]
    saves.set_file(st, w, i, data=data if not attr & files.ATTR_DIRECTORY else None, name=name, attr=attr)
    if attr & files.ATTR_DIRECTORY or data is not None and not data:
        rec = w.fs + i * files.FILE_SIZE
        st.write(rec + files.F_SIZE, d(0))
        w.records[i] = (at, 0, cap)
        w.files[i] = (name, attr, 0)
    return i


def free_stream(lay, st, places: dict[str, int], w: files.World):
    """A stream and a handle free for fopen, as the game has them: where
    every stream is in use, one of them (not a standard one) closed, or
    where only the standard ones are, a table as the C runtime's start
    makes it, _iob's 20 streams, those after the standard ones free; where
    every handle is open, the last of the first block closed."""
    if not w.idle_streams and 0 not in w.table:
        busy = [a for a in w.streams if a not in w.std_streams]
        if busy:
            st.write(busy[0] + files.S_FLAG, d(0))
            w.streams.remove(busy[0])
            w.idle_streams.append(busy[0])
        else:
            iob = places["_iob"]
            table = lay.place(4 * files.IOB_ENTRIES, 0)
            st.write(table, b"".join(d(iob + i * files.FILE_STRUCT) for i in range(files.IOB_ENTRIES)))
            for i in range(3, files.IOB_ENTRIES):
                st.write(iob + i * files.FILE_STRUCT + files.S_FLAG, d(0))
            st.write(places["__piob"], d(table))
            st.write(places["_nstream"], d(files.IOB_ENTRIES))
    if not w.closed_fhs and w.pioinfo:
        entry = w.pioinfo[0] + (files.IOINFO_BLOCK - 1) * files.IOINFO_SIZE
        st.write(entry, d(M32))
        st.write(entry + files.IOINFO_OSFILE, bytes(1))
        w.closed_fhs.append(files.IOINFO_BLOCK - 1)


def labels(rng: random.Random, st, w: files.World, edge: int | None, ctx: dict) -> list[int]:
    """The labels in place, and the world's scenarios that the create lists:
    two of SCENARIOS, of the world's other files' records."""
    names = LABEL_EDGES[edge] if edge is not None else rng.choice(LABEL_EDGES)
    data = bytearray(LABELS_SIZE)
    for k in range(LABEL_COUNT):
        s = rng.choice(names) if k >= FIRST_CAMPAIGN else files.text_bytes(rng, rng.randrange(8)).replace(b"\0", b"")
        data[k * LABEL_SIZE:k * LABEL_SIZE + len(s)] = s
    for name in rng.sample(SCENARIOS, 2):
        attr = files.ATTR_DIRECTORY if rng.random() < 0.1 else files.ATTR_NORMAL
        world_file(rng, st, w, name, attr, files.text_bytes(rng, 4), avoid=(HOF_NAME, LABELS_NAME, SCORES_NAME))
    ctx["hof-names"] = [n for n, a, _ in w.files if a]
    return words(bytes(data))


def entry(rng: random.Random, places: dict[str, int], names: list[bytes]) -> Sparse:
    """An entry, of random bytes (the driver's fill) but its vtable, its
    name and its texts."""
    e = Sparse(ENTRY_SIZE)
    e[0:4] = d(places["campaign_entry_vtable"])
    pick = rng.random()
    name = rng.choice(names) if names and pick < 0.3 else \
        rng.choice(names).rsplit(b".", 1)[0] if names and pick < 0.5 else rng.choice(ENTRY_NAMES)
    for at, s, n in ((ENTRY_NAME, name, 0x104), (ENTRY_CIV_NAME, rng.choice((b"Huns", b"")), 0x104),
                     (ENTRY_DIFFICULTY_NAME, rng.choice((b"Regent", b"")), 0x104)):
        e[at:at + n] = s.ljust(n, b"\0")
    e[ENTRY_SCORE:ENTRY_SCORE + 4] = d(rng.choice((-1, 0, 230, rng.randrange(1 << 16))))
    e[ENTRY_DIFFICULTY:ENTRY_DIFFICULTY + 4] = d(rng.randrange(8))
    return e


def record(rng: random.Random, lay, st, places: dict[str, int], edge: int | None, ctx: dict) -> Sparse:
    """The record (RECORD_EDGES), its entries placed."""
    n, count = RECORD_EDGES[edge] if edge is not None else rng.choice(RECORD_EDGES[:4] + [(rng.randrange(10, 13), -1)])
    if count < 0:
        count = rng.randrange(n + 1) if rng.random() < 0.85 else n
    r = Sparse(RECORD_SIZE)
    r[0:4] = d(places["campaign_record_vtable"])
    r[DATAIO_SIZE_FIELD:DATAIO_SIZE_FIELD + 4] = d(rng.randrange(0x100))
    r[RECORD_COUNT:RECORD_COUNT + 4] = d(count)
    if n:
        room = n + (rng.randrange(1, 3) if rng.random() < 0.3 else 0)
        first = lay.place(room * ENTRY_SIZE, 0)
        names = ctx.get("hof-names", [])
        for k in range(room):
            st.write(first + k * ENTRY_SIZE, entry(rng, places, names))
        r[RECORD_ENTRIES + 4:RECORD_ENTRIES + 16] = d(first) + d(first + n * ENTRY_SIZE) + d(first + room * ENTRY_SIZE)
    else:
        r[RECORD_ENTRIES + 4:RECORD_ENTRIES + 16] = bytes(12)
    return r


def labels_text(rng: random.Random, key: bool) -> bytes:
    # Each label a word or two, as Labels.txt's are (none empty or of
    # spaces alone, which its reader's trim walks back past).
    lines = [bytes(rng.choice(b"abcXYZ") for _ in range(rng.randrange(1, 6))) for _ in range(LABEL_COUNT + 1)]
    head = [b"x", LABELS_KEY if key else b"#OTHER"]
    return b"".join(line + b"\r\n" for line in head + lines)


def score_lines(rng: random.Random) -> bytes:
    out = []
    for _ in range(rng.randrange(1, 5)):
        name = rng.choice((b"Attila", b"Julius_Caesar", b"a_", b"x"))
        nums = [rng.choice(SCORE_NUMBERS) for _ in range(5)]
        out.append(name + b"".join(b" %d" % v for v in nums) + rng.choice((b"\n", b"\r\n")))
    text = b"".join(out)
    if rng.random() < 0.3:
        text = text.rstrip(b"\r\n")
    return text


def value(rng: random.Random, lay, st, w: files.World | None, base: str, edge: int | None, ctx: dict,
          places: dict[str, int], guests: dict[str, int]):
    """A value of one of KINDS."""
    # The vectors of entries and the lists' nodes are allocated without a
    # check, and the C runtime's streams need the thread's data: neither an
    # allocation nor TlsSetValue fails (gen_overrides.make_args).
    ctx["allocations-hold"] = True
    if base == "hof-difficulty":
        return edge if edge is not None else rng.randrange(KINDS[base])
    if base in ("hof-civ", "hof-player"):
        # Never the barbarians' (0): no one plays them, so they are neither
        # a campaign's civilization nor the screen's player.
        return edge + 1 if edge is not None else rng.randrange(1, KINDS[base] + 1)
    if base == "hof-folder":
        return words((FOLDERS[edge] if edge is not None else rng.choice(FOLDERS)).ljust(12, b"\0"))
    if base == "hof-scenario-file":
        name = SCENARIO_FILES[edge] if edge is not None else rng.choice(SCENARIO_FILES)
        return words(name + bytes(4 - len(name) % 4))
    if base == "hof-name":
        return string(rng, lay, st, ENTRY_NAMES[edge] if edge is not None else rng.choice(ENTRY_NAMES))
    if base == "hof-civs":
        # Each civilization's vtable, getter at its noun's slot (0x18), at
        # its record's place; the array is sparse.
        vtable = lay.place(0x24, 0)
        st.write(vtable, b"".join(d(guests["getter"] if k == 6 else rng.getrandbits(32)) for k in range(9)))
        for _ in range(1000):
            first = DATA + rng.randrange(FIXED_SLOTS_END, 0x10000 - 0x100 - CIVS * CIV_SIZE) & ~3
            spans = [(first + k * CIV_SIZE, first + k * CIV_SIZE + 4) for k in range(CIVS)]
            if all(lay.free(lo, hi) for lo, hi in spans):
                break
        else:
            raise RuntimeError("no room in the data region for the civilizations")
        lay.used += spans
        for lo, _ in spans:
            st.write(lo, d(vtable))
        st.write(places["scenario"] + SCENARIO_CIVILIZATIONS, d(first))
        return first
    if base == "hof-difficulties":
        for _ in range(1000):
            first = DATA + rng.randrange(FIXED_SLOTS_END, 0x10000 - 0x100 - DIFFICULTIES * DIFFICULTY_SIZE) & ~3
            spans = [(first + k * DIFFICULTY_SIZE + DIFFICULTY_NAME, first + k * DIFFICULTY_SIZE + DIFFICULTY_NAME + 0x10)
                     for k in range(DIFFICULTIES)]
            if all(lay.free(lo, hi) for lo, hi in spans):
                break
        else:
            raise RuntimeError("no room in the data region for the difficulties")
        lay.used += spans
        for lo, _ in spans:
            name = b"" if (edge == 1 or rng.random() < 0.2) else rng.choice((b"Regent", b"Chieftain", b"x"))
            st.write(lo, name.ljust(0x10, b"\0"))
        # The scenario's field too, which the hand-written code reads, where
        # the global has a place of its own.
        st.write(places["scenario"] + SCENARIO_DIFFICULTIES, d(first))
        return first
    if base == "hof-screen":
        screen = Sparse(SCREEN_SIZE)
        for at in (SCREEN_WIDTH, SCREEN_HEIGHT):
            screen[at:at + 4] = d(rng.choice((0, 1, 0x400, 0x300, rng.getrandbits(32))))
        button = lay.place(4 * BUTTON_SLOTS, 0)
        st.write(button, b"".join(d(guests["thiscall0"] if k == 2 else rng.getrandbits(32)) for k in range(BUTTON_SLOTS)))
        screen[NEXT_BUTTON:NEXT_BUTTON + 4] = d(button)
        a = lay.place(SCREEN_SIZE, 0)
        st.write(a, screen)
        image = 0
        if edge == 1 or edge is None and rng.random() < 0.8:
            vt = lay.place(IMAGE_SLOTS, 0)
            st.write(vt, b"".join(d(guests["surface_width"] if k == 0xD8 // 4 else guests["surface_height"] if k == 0xDC // 4
                                    else rng.getrandbits(32))
                                  for k in range(IMAGE_SLOTS // 4)))
            image = lay.place(0x10, 0)
            st.write(image, d(vt))
        st.write(HOF_IMAGE, d(image))
        return a
    if base == "hof-hall":
        hall = Sparse(HALL_SIZE)
        vt = lay.place(0x20, 0)
        st.write(vt, d(guests["thiscall1"]))
        for at in HALL_LISTS:
            n = edge if edge is not None else rng.randrange(3)
            nodes = [lay.place(NODE_SIZE, 0) for _ in range(n)]
            for k, node in enumerate(nodes):
                st.write(node, d(vt))
                st.write(node + NODE_NEXT, d(nodes[k + 1] if k + 1 < n else 0))
            hall[at + 4:at + 8] = d(nodes[0] if nodes else 0)
        a = lay.place(HALL_SIZE, 0)
        st.write(a, hall)
        return a
    if base == "hof-players":
        leader = LEADERS[edge] if edge is not None else rng.choice(LEADERS)
        st.write(HOF_LEADER, d(string(rng, lay, st, leader)))
        for k in range(4):
            # A score and victory points as a game's are.
            vals = {"race": rng.randrange(32), "difficulty": rng.randrange(8),
                    "score": struct.unpack("<I", struct.pack("<f", rng.choice((0.0, 230.5, 2373.0,
                                                                              rng.uniform(0, 5000)))))[0],
                    "victory_points": rng.choice((0, 230, 3730, rng.randrange(4000)))}
            for field, (off, named) in PLAYER.items():
                st.write(places["players"] + PLAYER_SIZE * k + off, d(vals[field]))
                st.write(places[named] + PLAYER_SIZE * k, d(vals[field]))
        # The global's first dword, the first player's vtable: an object's
        # address, as in a game.
        vtable = lay.place(0x40, 0)
        st.write(vtable, bytes(0x40))
        return vtable
    if w is None:
        raise RuntimeError(f"a {base} argument needs the stdio world")
    if base == "hof-labels":
        return labels(rng, st, w, edge, ctx)
    if base == "hof-file":
        attr, data = FILE_EDGES[edge] if edge is not None else rng.choices(FILE_EDGES, (5, 3, 2, 1, 1))[0]
        world_file(rng, st, w, HOF_NAME, attr, rng.randbytes(rng.randrange(1, 0x40)) if data else b"",
                   avoid=(LABELS_NAME, SCORES_NAME))
        # Now and then the world's mappings, or their views, fail.
        if rng.random() < 0.1:
            st.write(w.fs + rng.choice((files.FS_MAP_FAIL, files.FS_VIEW_FAIL)), d(1))
        return string(rng, lay, st, HOF_NAME)
    if base == "hof-labels-file":
        e = edge if edge is not None else rng.choices(range(3), (6, 1, 1))[0]
        if e < 2:
            text = labels_text(rng, e == 0)
            room = [i for i, (n, _, _) in enumerate(w.files) if w.records[i][2] >= len(text) and n != HOF_NAME]
            if room:
                i = rng.choice(room)
                saves.set_file(st, w, i, data=text, name=LABELS_NAME, attr=files.ATTR_NORMAL)
        else:
            world_file(rng, st, w, LABELS_NAME, None, None)
        return string(rng, lay, st, LABELS_NAME)
    if base in ("hof-scores-out", "hof-scores-in"):
        # No failure of the world's that would make fopen fail (fprintf
        # then writes to no stream, and the game crashes too) or a read fail
        # short of the end (whose fscanf never reaches it).
        st.write(w.fs + files.FS_FAIL, d(0))
        e = edge if edge is not None else rng.choices(range(KINDS[base]), (1, 3, 4)[:KINDS[base]])[0]
        # The reader's file has lines (1), the writer's none or lines (1, 2).
        lines = e == 1 if base == "hof-scores-in" else e == 2
        if base == "hof-scores-out":
            free_stream(lay, st, places, w)
        if e == 0:
            world_file(rng, st, w, SCORES_NAME, None, None)
            # A record free for fopen's new file.
            if all(a for _, a, _ in w.files):
                i = rng.choice([k for k, (n, _, _) in enumerate(w.files) if n not in (HOF_NAME, LABELS_NAME)])
                st.write(w.fs + i * files.FILE_SIZE + files.F_ATTR, d(0))
                w.files[i] = (w.files[i][0], 0, 0)
        else:
            text = score_lines(rng) if lines else b""
            room = [i for i, (n, _, _) in enumerate(w.files) if w.records[i][2] >= len(text) + 0x40
                    and n not in (HOF_NAME, LABELS_NAME)]
            world_file(rng, st, w, SCORES_NAME, None, None)
            if room:
                i = rng.choice(room)
                saves.set_file(st, w, i, data=text or b"\0", name=SCORES_NAME, attr=files.ATTR_NORMAL)
                if not text:
                    rec = w.fs + i * files.FILE_SIZE
                    st.write(rec + files.F_SIZE, d(0))
                    at, _, cap = w.records[i]
                    w.records[i] = (at, 0, cap)
                    w.files[i] = (SCORES_NAME, files.ATTR_NORMAL, 0)
        return words(SCORES_NAME.ljust(16, b"\0"))
    if base in ("hof-record", "hof-record-global"):
        r = record(rng, lay, st, places, edge, ctx)
        if base == "hof-record-global":
            return r
        a = lay.place(RECORD_SIZE, 0)
        st.write(a, r)
        return a
    raise RuntimeError(base)
