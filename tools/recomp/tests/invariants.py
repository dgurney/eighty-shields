"""What every state of the overrides suite must keep of the game's own
invariants, checked as each state is made (gen_overrides.make_args): a
state that breaks one is one that no game makes, which the original runs
into the ground or past what the test meant to check (README.md,
"Reachable states"). A violation is an error in the generator that made
it, raised with the invariant's name and what it broke, rather than a
trapped or wild state found later in the driver.

The checks read the state's own writes. A byte the state does not write is
the driver's fill, which a check takes as unknown: it holds only what the
generators set. They read the game's objects at the named globals (the
scenario, the game, the players, the map and the lists by id) and what
those point to, and the objects that a world places elsewhere for the code
under test to read as a player, a unit, a city or a tile, which it names
(`register`). Invariants of one world's objects that only that world knows
for what they are stay with it (a unit's army chain ends:
unit_queries.make_world); these hold for every state.

The layouts are the typed views' (civ3/include/civ3/game/).
"""

from __future__ import annotations

import bisect
import struct
import cython

if cython.compiled:
    from cython.cimports.cpython.bytes import PyBytes_AS_STRING
    from cython.cimports.cpython.bytes import PyBytes_FromStringAndSize
    from cython.cimports.recomp.tests.store import WriteList
    from cython.cimports.recomp.tests.memory import Memory as NativeMemory
else:
    WriteList = object
    NativeMemory = object

from .harness import (ABS, ABS_SIZE, BIG, BIG_SIZE, CODE_BASE, DATA, DATA_SIZE, DEEP_STACK, DEEP_STACK_SIZE, OUT,
                      OUT_SIZE, STACK, STACK_SIZE)

# game.h's Game.
GAME_DIFFICULTY, GAME_HUMAN_PLAYERS, GAME_PLAYER_BITS = 0x2C, 0x64, 0x68
# player.h's Player.
PLAYER_SIZE = 0x20E4
PLAYER_ID, PLAYER_RACE, PLAYER_CAPITAL, PLAYER_DIFFICULTY, PLAYER_GOLD_KEY = 0x1C, 0x20, 0x2C, 0x30, 0x44
PLAYER_GOVERNMENT, PLAYER_RESEARCH, PLAYER_CITY_COUNT = 0xA0, 0xFC, 0x194
PLAYER_AT_WAR, PLAYER_CONTACT, PLAYER_TREATIES = 0xD30, 0xEB0, 0xF30
# Contact bit 1, which player_make_contact sets both ways and nothing
# clears one way; the treaties' bits, which a deal's items set and its end
# clears on both sides (bit 4 only a save brings, of a game that kept the
# others both ways too).
CONTACT, TREATY_BITS = 1, 0x7
PLAYERS = 32

# scenario.h's Scenario: each section's count, its array and its records'
# size (biq/*.h), the array the count's records or null.
SECTIONS = {
    "BLDG": (0x878, 0xBA4, 0x110), "CITY": (0x87C, 0xBAC, 0x48), "CTZN": (0x880, 0xBA8, 0x80),
    "CLNY": (0x884, 0xBB0, 0x14), "CULT": (0x888, 0xBB4, 0x5C), "DIFF": (0x88C, 0xBB8, 0x7C),
    "ERAS": (0x890, 0xBBC, 0x10C), "ESPN": (0x894, 0xBC0, 0xEC), "EXPR": (0x898, 0xBC4, 0x2C),
    "GOOD": (0x89C, 0x3CCC, 0x5C), "GOVT": (0x8A0, 0x3CD0, 0x1E8), "LEAD": (0x8A4, 0x3CD4, 0x6C),
    "PRTO": (0x8A8, 0x3CD8, 0x138), "RACE": (0x8AC, 0x3CC8, 0x974), "SLOC": (0x8B0, 0x3E14, 0x10),
    "TECH": (0x8B4, 0x3E18, 0x74), "TFRM": (0x8B8, 0x3E1C, 0x74), "TERR": (0x8BC, 0x3E20, 0xF0),
    "UNIT": (0x8C0, 0x3E24, 0x7C), "WSIZ": (0x8C4, 0x3E28, 0x54),
}
# The RACE records are at most the 32 players' (scenario.h).
MOST = {"RACE": PLAYERS}

# map.h's Map (the scenario's from 0x3e64, the global `map`) and Tile.
MAP_TILE_COUNT, MAP_TILES = 0x40, 0x148
TILE_TERRITORY, TILE_RESOURCE = 0x05, 0x08

# id_list.h's IdList, and the objects' fields: the list's slots hold their
# list-item base; an object's id is its slot (unit.h, city.h).
LIST_SLOTS, LIST_LAST, LIST_CAPACITY = 0x04, 0x10, 0x14
ITEM_BASE, OBJECT_ID = 0x1C, 0x20
UNIT_OWNER, UNIT_RACE, UNIT_TYPE = 0x34, 0x38, 0x40
CITY_OWNER = 0x28

# The regions whose bytes only placements and writes give: a pointer into one
# that neither gave points to the driver's fill. The image (ABS), the code,
# the output region and the stacks hold what the game and the tester put
# there; any other address is mapped by none.
PLACED_REGIONS = ((DATA, DATA + DATA_SIZE), (BIG, BIG + BIG_SIZE))
KNOWN_REGIONS = ((ABS, ABS + ABS_SIZE), (CODE_BASE, CODE_BASE + 0x1000000), (OUT, OUT + OUT_SIZE),
                 (STACK, STACK + STACK_SIZE), (DEEP_STACK, DEEP_STACK + DEEP_STACK_SIZE))


class InvalidState(ValueError):
    def __init__(self, invariant: str, what: str, at: int | None = None):
        super().__init__(f"{invariant}: {what}")
        # The invariant's name, and the address of the field that breaks it.
        self.invariant, self.what, self.at = invariant, what, at

    # So that a worker's error reaches the run whole (pickle rebuilds an
    # exception from its arguments).
    def __reduce__(self):
        return InvalidState, (self.invariant, self.what, self.at)


PAGE = 0x1000


@cython.cclass
class Memory:
    """The bytes a state writes, the last write of each, and the placements
    of its layout."""

    pages = cython.declare(dict, visibility="public")
    starts = cython.declare(list, visibility="public")
    ends = cython.declare(list, visibility="public")
    nwrites = cython.declare(cython.Py_ssize_t)
    core = cython.declare(NativeMemory)

    def __init__(self, writes: list[tuple[int, bytes]], placed=()):
        self.pages: dict[int, tuple[bytearray, bytearray]] = {}
        self.nwrites = 0
        self.update(writes)
        spans = sorted(placed)
        self.starts = [lo for lo, _ in spans]
        self.ends = [hi for _, hi in spans]

    @cython.locals(a=cython.longlong, n=cython.Py_ssize_t, k=cython.Py_ssize_t,
                   at=cython.longlong, page=cython.longlong, off=cython.Py_ssize_t, m=cython.Py_ssize_t,
                   data=bytes, buf=bytearray, mask=bytearray)
    def update(self, writes: list[tuple[int, bytes]]):
        """Apply the writes appended since the previous settling step."""
        if cython.compiled:
            if isinstance(writes, WriteList):
                flat = cython.declare(WriteList, writes)
                flat.core.copy_to(self.core, self.nwrites)
            else:
                for a, data in writes[self.nwrites:]:
                    self.core.write(a, PyBytes_AS_STRING(data), len(data))
            self.nwrites = len(writes)
            return
        for a, data in writes[self.nwrites:]:
            k, n = 0, len(data)
            while k < n:
                at = a + k
                page, off = at & ~(PAGE - 1), at & (PAGE - 1)
                m = min(n - k, PAGE - off)
                buf, mask = self.pages.get(page) or self.pages.setdefault(page, (bytearray(PAGE), bytearray(PAGE)))
                buf[off:off + m] = data[k:k + m]
                mask[off:off + m] = b"\1" * m
                k += m
        self.nwrites = len(writes)

    @cython.ccall
    @cython.locals(a=cython.longlong, n=cython.Py_ssize_t, page=cython.longlong, off=cython.Py_ssize_t,
                   m=cython.Py_ssize_t)
    def read(self, a: int, n: int) -> bytes | None:
        """The `n` bytes at `a`, or None where the state leaves one of them
        to the fill."""
        if not n:
            return b""
        if cython.compiled:
            value = cython.declare(bytes, PyBytes_FromStringAndSize(cython.NULL, n))
            return value if self.core.read(a, PyBytes_AS_STRING(value), n) else None
        page, off = a & ~(PAGE - 1), a & (PAGE - 1)
        if off + n <= PAGE:
            p = self.pages.get(page)
            if p is None or p[1].find(0, off, off + n) >= 0:
                return None
            return bytes(p[0][off:off + n])
        out = bytearray()
        while n:
            page, off = a & ~(PAGE - 1), a & (PAGE - 1)
            m = min(n, PAGE - off)
            p = self.pages.get(page)
            if p is None or 0 in p[1][off:off + m]:
                return None
            out += p[0][off:off + m]
            a, n = a + m, n - m
        return bytes(out)

    @cython.ccall
    def read32(self, a: int) -> int | None:
        if cython.compiled:
            return self._number(a, 4, False)
        b = self.read(a, 4)
        return None if b is None else struct.unpack("<I", b)[0]

    @cython.ccall
    def s32(self, a: int) -> int | None:
        if cython.compiled:
            return self._number(a, 4, True)
        b = self.read(a, 4)
        return None if b is None else struct.unpack("<i", b)[0]

    @cython.ccall
    def s16(self, a: int) -> int | None:
        if cython.compiled:
            return self._number(a, 2, True)
        b = self.read(a, 2)
        return None if b is None else struct.unpack("<h", b)[0]

    @cython.ccall
    def u16(self, a: int) -> int | None:
        if cython.compiled:
            return self._number(a, 2, False)
        b = self.read(a, 2)
        return None if b is None else struct.unpack("<H", b)[0]

    @cython.ccall
    def u8(self, a: int) -> int | None:
        if cython.compiled:
            return self._number(a, 1, False)
        b = self.read(a, 1)
        return None if b is None else b[0]

    def written(self, a: int) -> bool:
        if cython.compiled:
            return self.core.byte_written(a)
        p = self.pages.get(a & ~(PAGE - 1))
        return p is not None and p[1][a & (PAGE - 1)] == 1

    @cython.cfunc
    @cython.locals(a=cython.longlong, n=cython.int, is_signed=cython.bint, word=cython.ulonglong,
                   value=cython.longlong)
    def _number(self, a, n, is_signed):
        if cython.compiled:
            word = self.core.word(a, n)
            if not word:
                return None
            value = word & 0xFFFFFFFF
            if is_signed and value & (cython.cast(cython.longlong, 1) << (8 * n - 1)):
                value -= cython.cast(cython.longlong, 1) << (8 * n)
            return value

    def placed(self, a: int, n: int = 1) -> bool:
        """Whether the `n` bytes at `a` hold some of an object the state
        placed or wrote, or lie outside the regions that only those give. A
        record of which the code reads some fields can be those fields
        alone, at places of their own (unit_queries.place_strided)."""
        if not any(lo <= a < hi for lo, hi in PLACED_REGIONS):
            return any(lo <= a < hi for lo, hi in KNOWN_REGIONS)
        # The placements are disjoint: the last that starts before the end
        # is the only one that can reach into the bytes.
        k = bisect.bisect_left(self.starts, a + n) - 1
        return k >= 0 and self.ends[k] > a or self.written(a)


def pointer(mem: Memory, invariant: str, what: str, where: int, p: int, n: int = 1, stride: int = 0):
    """The pointer at `where`, `p`, to `n` records `stride` bytes apart (one
    object for 1): each record has bytes in what the state placed."""
    for k in range(n):
        if not mem.placed(p + k * stride & 0xFFFFFFFF, max(stride, 1)):
            at = f"its record {k} at {p + k * stride & 0xFFFFFFFF:#x}" if n > 1 else "nothing the state placed"
            raise InvalidState(invariant, f"{what} ({p:#x}) points to {at}", where)


class World:
    """What the checks share of a state: its memory, the named globals'
    places, the scenario's section counts and the players in the game."""

    def __init__(self, mem: Memory, places: dict[str, int]):
        self.mem, self.places = mem, places
        self.counts: dict[str, int] = {}
        scenario = places.get("scenario")
        if scenario is not None:
            for name, (count, _, _) in SECTIONS.items():
                v = mem.s32(scenario + count)
                if v is not None:
                    self.counts[name] = v
        self.bits = mem.read32(places["game"] + GAME_PLAYER_BITS) if "game" in places else None
        # The cities the worlds name (`register`).
        self.cities: set[int] = set()

    def players(self) -> list[int]:
        """The players in the game, all of them where the state leaves its
        bits to the fill."""
        return [k for k in range(PLAYERS) if self.bits is None or self.bits >> k & 1]

    def index(self, invariant: str, what: str, at: int, v: int | None, section: str, none: bool = False,
              past: bool = False):
        """`v`, the field at `at`, indexes one of `section`'s records, or is
        -1 with `none`, or the count with `past`."""
        n = self.counts.get(section)
        if v is None or n is None or none and v == -1 or past and v == n:
            return
        if not 0 <= v < n:
            raise InvalidState(invariant, f"{what} is {v}, not one of the {n} {section} records", at)


def scenario_sections(w: World):
    """A section's count is never negative (RACE's at most 32), and its array
    is null or holds the count's records."""
    scenario = w.places["scenario"]
    for name, (count, array, size) in SECTIONS.items():
        n = w.counts.get(name)
        if n is None:
            continue
        if not 0 <= n <= MOST.get(name, 0x7FFFFFFF):
            raise InvalidState("section-count", f"the scenario's {name} count is {n}", scenario + count)
        p = w.mem.read32(scenario + array)
        if p:
            pointer(w.mem, "section-array", f"the scenario's {name} array of {n}", scenario + array, p, n, size)


def players(w: World):
    """A player in the game has its index as its id, by which the code tests
    its bit, and a player played by a person is in the game. Its
    civilization, government and difficulty are records' indices, its
    research a tech's, the future techs' (the tech count) or none."""
    mem = cython.declare(Memory, w.mem)
    base = w.places["players"]
    if w.bits is not None:
        for k in range(PLAYERS):
            if w.bits >> k & 1 and mem.read32(base + PLAYER_SIZE * k + PLAYER_ID) not in (k, None):
                raise InvalidState("player-id", f"player {k} is in the game, but its id is not {k}",
                                   base + PLAYER_SIZE * k + PLAYER_ID)
    if "game" in w.places:
        humans = mem.read32(w.places["game"] + GAME_HUMAN_PLAYERS)
        if humans is not None and w.bits is not None and humans & ~w.bits:
            raise InvalidState("people-in-game",
                               f"players {humans & ~w.bits:#x} are played by people, but not in the game ({w.bits:#x})",
                               w.places["game"] + GAME_HUMAN_PLAYERS)
    if w.bits is None:
        return
    for k in w.players():
        player_record(w, base + PLAYER_SIZE * k, f"player {k}")


def player_record(w: World, a: int, who: str):
    mem = cython.declare(Memory, w.mem)
    pid = mem.s32(a + PLAYER_ID)
    if pid is not None and not 0 <= pid < PLAYERS:
        raise InvalidState("player-id", f"{who}'s id is {pid}", a + PLAYER_ID)
    # A race of -1 is none (player.h).
    for invariant, what, o, section, none in (("player-race", "civilization", PLAYER_RACE, "RACE", True),
                                              ("player-government", "government", PLAYER_GOVERNMENT, "GOVT", False),
                                              ("player-difficulty", "difficulty", PLAYER_DIFFICULTY, "DIFF", False),
                                              ("player-research", "research", PLAYER_RESEARCH, "TECH", True)):
        # A research of the tech count is the future techs' (score::turn_score,
        # the AI's production compares it with the count).
        w.index(invariant, f"{who}'s {what}", a + o, mem.s32(a + o), section, none, past=o == PLAYER_RESEARCH)


def relations(w: World):
    """No player is at war with itself, and wars, contact and treaties are
    the same both ways."""
    mem = cython.declare(Memory, w.mem)
    base = w.places["players"]
    ks = range(PLAYERS)
    war = [[mem.u8(base + PLAYER_SIZE * p + PLAYER_AT_WAR + q) for q in ks] for p in ks]
    contact = [[mem.read32(base + PLAYER_SIZE * p + PLAYER_CONTACT + 4 * q) for q in ks] for p in ks]
    treaties = [[mem.read32(base + PLAYER_SIZE * p + PLAYER_TREATIES + 4 * q) for q in ks] for p in ks]
    in_game = w.players()

    def at(p: int, field: int, q: int, size: int = 4) -> int:
        return base + PLAYER_SIZE * p + field + size * q

    for p in in_game:
        if war[p][p]:
            raise InvalidState("war-with-itself", f"player {p} is at war with itself", at(p, PLAYER_AT_WAR, p, 1))
        if treaties[p][p] is not None and treaties[p][p] & TREATY_BITS:
            raise InvalidState("treaty-with-itself", f"player {p} has treaties {treaties[p][p]:#x} with itself",
                               at(p, PLAYER_TREATIES, p))
        for q in in_game:
            if q <= p:
                continue
            if war[p][q] is not None and war[q][p] is not None and bool(war[p][q]) != bool(war[q][p]):
                raise InvalidState("war-mutual", f"player {p}'s war with {q} is {war[p][q]}, {q}'s with {p} {war[q][p]}",
                                   at(p, PLAYER_AT_WAR, q, 1))
            a, b = contact[p][q], contact[q][p]
            if a is not None and b is not None and (a ^ b) & CONTACT:
                raise InvalidState("contact-mutual", f"player {p}'s contact with {q} is {a:#x}, {q}'s with {p} {b:#x}",
                                   at(p, PLAYER_CONTACT, q))
            a, b = treaties[p][q], treaties[q][p]
            if a is not None and b is not None and (a ^ b) & TREATY_BITS:
                raise InvalidState("treaty-mutual",
                                   f"player {p}'s treaties with {q} are {a:#x}, {q}'s with {p} {b:#x}",
                                   at(p, PLAYER_TREATIES, q))


def treasuries(w: World):
    """A player's treasury (the sum of its two words, at the players' or at
    their named globals) is never negative."""
    words = {w.places[g] + o
             for g, o in (("players", PLAYER_GOLD_KEY), ("players_gold_key", 0)) if g in w.places}
    for first in words:
        for k in range(PLAYERS):
            key, rest = w.mem.read32(first + PLAYER_SIZE * k), w.mem.read32(first + 4 + PLAYER_SIZE * k)
            if key is not None and rest is not None and (key + rest) & 0x80000000:
                raise InvalidState("treasury", f"player {k}'s treasury is negative ({(key + rest) & 0xFFFFFFFF:#x})",
                                   first + PLAYER_SIZE * k)


def game(w: World):
    """The game's difficulty is a DIFF record's."""
    a = w.places["game"] + GAME_DIFFICULTY
    w.index("game-difficulty", "the game's difficulty", a, w.mem.s32(a), "DIFF")


def the_map(w: World):
    """The map's tiles are its tile count's, each placed, its resource a GOOD
    record's or none and its territory a player's."""
    mem, m = w.mem, w.places["map"]
    n, tiles = mem.u16(m + MAP_TILE_COUNT), mem.read32(m + MAP_TILES)
    if n is None or not tiles:
        return
    pointer(mem, "map-tiles", f"the map's array of {n} tiles", m + MAP_TILES, tiles, n, 4)
    for k in range(n):
        t = mem.read32(tiles + 4 * k)
        if t is None:
            continue
        pointer(mem, "map-tile", f"the map's tile {k}", tiles + 4 * k, t)
        tile(w, t, f"the map's tile {k}")


def tile(w: World, t: int, who: str):
    w.index("tile-resource", f"{who}'s resource", t + TILE_RESOURCE, w.mem.s32(t + TILE_RESOURCE), "GOOD", none=True)
    owner = w.mem.u8(t + TILE_TERRITORY)
    if owner is not None and owner >= PLAYERS:
        raise InvalidState("tile-territory", f"{who}'s territory is player {owner}", t + TILE_TERRITORY)


def id_list(w: World, name: str, each):
    """A list by id holds its slots up to `last`, each empty or the list-item
    base of a placed object whose id is its slot."""
    mem, a = w.mem, w.places[name]
    slots, last, capacity = mem.read32(a + LIST_SLOTS), mem.s32(a + LIST_LAST), mem.s32(a + LIST_CAPACITY)
    if last is None:
        return
    if last < -1:
        raise InvalidState("list-last", f"the {name}'s last slot is {last}", a + LIST_LAST)
    # Without slots, which the lookup tests first, the rest is unread.
    if not slots:
        return
    if capacity is not None and last >= capacity:
        raise InvalidState("list-last", f"the {name}'s last slot {last} is past its capacity {capacity}", a + LIST_LAST)
    pointer(mem, "list-slots", f"the {name}'s {last + 1} slots", a + LIST_SLOTS, slots, last + 1, 8)
    for k in range(last + 1):
        item = mem.read32(slots + 8 * k + 4)
        if not item:
            continue
        # A slot that holds the base's address alone names an object at 0,
        # which no game has (the lookup takes it for none, but not every
        # caller of it checks).
        obj = item - ITEM_BASE & 0xFFFFFFFF
        pointer(mem, "list-object", f"the {name}'s slot {k}", slots + 8 * k + 4, obj)
        v = mem.s32(obj + OBJECT_ID)
        if v is not None and v != k:
            raise InvalidState("list-id", f"the {name}'s object in slot {k} has the id {v}", obj + OBJECT_ID)
        each(w, obj, f"the {name}'s object {k}")


def unit_record(w: World, u: int, who: str):
    owner = w.mem.s32(u + UNIT_OWNER)
    if owner is not None and not 0 <= owner < PLAYERS:
        raise InvalidState("unit-owner", f"{who}'s owner is {owner}", u + UNIT_OWNER)
    w.index("unit-type", f"{who}'s type", u + UNIT_TYPE, w.mem.s32(u + UNIT_TYPE), "PRTO")
    w.index("unit-race", f"{who}'s civilization", u + UNIT_RACE, w.mem.s32(u + UNIT_RACE), "RACE")


def city_record(w: World, c: int, who: str):
    owner = w.mem.u8(c + CITY_OWNER)
    if owner is not None and owner >= PLAYERS:
        raise InvalidState("city-owner", f"{who}'s owner is {owner}", c + CITY_OWNER)


def units(w: World):
    id_list(w, "unit_list", unit_record)


def cities(w: World):
    """The city list's cities, and the players' cities: a player has at
    least the cities the list holds of it and those a world names
    (`register`), and its capital is none or a city of its own in the
    list."""
    mem, owned, listed = w.mem, [0] * PLAYERS, set()

    def each(w: World, c: int, who: str):
        city_record(w, c, who)
        listed.add(c)
        owner = mem.u8(c + CITY_OWNER)
        if owner is not None:
            owned[owner] += 1
    id_list(w, "city_list", each)
    for c in w.cities:
        owner = mem.u8(c + CITY_OWNER)
        if c not in listed and owner is not None and owner < PLAYERS:
            owned[owner] += 1
    if "players" not in w.places:
        return
    a = w.places["city_list"]
    slots, last = mem.read32(a + LIST_SLOTS), mem.s32(a + LIST_LAST)
    for p in w.players():
        base = w.places["players"] + PLAYER_SIZE * p
        n = mem.s32(base + PLAYER_CITY_COUNT)
        if n is not None and n < owned[p]:
            raise InvalidState("player-city-count", f"player {p} has {owned[p]} cities in the list, "
                                                    f"but a city count of {n}", base + PLAYER_CITY_COUNT)
        capital = mem.s32(base + PLAYER_CAPITAL)
        if capital is None or capital == -1 or not slots or last is None:
            continue
        item = mem.read32(slots + 8 * capital + 4) if 0 <= capital <= last else 0
        if item == 0:
            raise InvalidState("player-capital", f"player {p}'s capital is {capital}, no city of the list",
                               base + PLAYER_CAPITAL)
        owner = None if item is None else mem.u8(item - ITEM_BASE + CITY_OWNER & 0xFFFFFFFF)
        if owner is not None and owner != p:
            raise InvalidState("player-capital", f"player {p}'s capital {capital} is player {owner}'s",
                               base + PLAYER_CAPITAL)


CHECKS = ((("scenario",), scenario_sections), (("players",), players), (("players",), relations),
          ((), treasuries), (("game",), game), (("map",), the_map), (("unit_list",), units),
          (("city_list",), cities))

# The objects a world places away from the globals that the code under test
# reads as the game's, by kind (register).
OBJECTS = {"player": lambda w, a: player_record(w, a, f"the player at {a:#x}"),
           "unit": lambda w, a: unit_record(w, a, f"the unit at {a:#x}"),
           "city": lambda w, a: city_record(w, a, f"the city at {a:#x}"),
           "tile": lambda w, a: tile(w, a, f"the tile at {a:#x}")}


def register(st, kind: str, a: int):
    """Names the object at `a`, which a world placed for the code under test
    to read as a `kind` of OBJECTS, for the checks."""
    if kind not in OBJECTS:
        raise ValueError(f"no checks for objects of kind {kind!r}")
    st.__dict__.setdefault("objects", []).append((kind, a))


def mutual(draw, players: int = PLAYERS, itself: int = 0, own=None, bits: int = 0) -> list[list[int]]:
    """A field by other player of `players` players as the game keeps one
    both ways (`relations`): `draw()` for each pair, the same seen from
    either side, `itself` toward itself. With `own`, only `bits` are the
    pair's, the other bits `own()` for each side."""
    m = [[itself] * players for _ in range(players)]
    for p in range(players):
        for q in range(p + 1, players):
            v = draw()
            m[p][q] = m[q][p] = v
            if own is not None:
                m[p][q] = own() & ~bits | v & bits
                m[q][p] = own() & ~bits | v & bits
    return m


def wars(rng, share: float = 1 / 3, players: int = PLAYERS) -> list[bytes]:
    """The players' `at_war` rows: each pair at war both ways with a chance
    of `share`, none with itself, and every player at war with the
    barbarians (player 0), as reset_relations makes them
    (civ3/game/player_start.cpp)."""
    rows = mutual(lambda: int(rng.random() < share), players)
    for p in range(1, players):
        rows[p][0] = rows[0][p] = 1
    return [bytes(r) for r in rows]


def contacts(rng, own, share: float = 0.75, players: int = PLAYERS) -> list[list[int]]:
    """The players' `contact` dwords by other: contact (bit 1) both ways with
    a chance of `share`, the other bits each side's `own()`, none toward
    itself."""
    return mutual(lambda: int(rng.random() < share), players, own=own, bits=CONTACT)


def row_both_ways(st, players: int, p: int, field: int, row: list[int], own, bits: int = 0xFFFFFFFF, size: int = 4):
    """Writes player p's field by other `row` (of `size`-byte entries) in the
    players' array at `players`, and each other player's toward p with the
    same `bits` (`relations`), its other bits `own()`: for a world that sets
    up one player's relations alone."""
    for q, v in enumerate(row):
        if q == p:
            continue
        st.write(players + PLAYER_SIZE * p + field + size * q, (v & (1 << 8 * size) - 1).to_bytes(size, "little"))
        back = own() & ~bits | v & bits
        st.write(players + PLAYER_SIZE * q + field + size * p, (back & (1 << 8 * size) - 1).to_bytes(size, "little"))


def toward(st, players: int, field: int, m: list[list[int]], rows, size: int = 4):
    """Writes the other players' entries toward the players `rows` of the
    by-other field `m` (a `mutual` one) in the players' array at `players`:
    for a world that writes those players' rows alone, as another world may
    have set the others' before it."""
    rows = set(rows)
    for o in range(len(m)):
        if o in rows:
            continue
        for j in rows:
            st.write(players + PLAYER_SIZE * o + field + size * j, (m[o][j] & (1 << 8 * size) - 1).to_bytes(size, "little"))


def settle(st, places: dict[str, int] | None, placed=()) -> Memory | None:
    """Makes the state keep the invariants that its kinds write the parts of
    apart, in whatever order they come: the players played by people, which
    a world or an entry's globals choose, are among those in the game,
    which another world sets up (a choice of all of them is of all in the
    game); and the players' cities (settle_cities)."""
    if not places:
        return
    mem = cython.declare(Memory, Memory(st.writes, placed))
    # Every player's id is its index, all 32 of them, those a state leaves
    # unwritten too: the game takes bit `id` of its masks for the player at
    # that index (player_has_tech, 0x00561440).
    if "players" in places:
        for k in range(PLAYERS):
            at = places["players"] + PLAYER_SIZE * k + PLAYER_ID
            if mem.read(at, 4) is None:
                st.write(at, struct.pack("<i", k))
    if "game" not in places:
        mem.update(st.writes)
        return mem
    game = places["game"]
    bits = st.maybe_written32(game + GAME_PLAYER_BITS)
    humans = st.maybe_written32(game + GAME_HUMAN_PLAYERS)
    # People among the players in the game, never the barbarians (player 0).
    if bits is not None and humans is not None and humans & ~(bits & ~1):
        st.write(game + GAME_HUMAN_PLAYERS, struct.pack("<I", humans & bits & ~1))
    if "players" in places and "city_list" in places:
        mem.update(st.writes)
        settle_cities(st, places, mem)
    mem.update(st.writes)
    return mem


def settle_cities(st, places: dict[str, int], mem: Memory):
    """The players' cities (`cities`), which a world of cities lists and the
    worlds over it count and choose capitals among: a player's count is at
    least the cities the list holds of it, and a capital that is no city of
    its own in the list becomes its first one there, or none; a player
    whose count the list raises from none has that first city as its
    capital. A count or a capital that keeps the invariant stays the
    world's."""
    a = places["city_list"]
    slots, last = mem.read32(a + LIST_SLOTS), mem.s32(a + LIST_LAST)
    whole = bool(slots) and last is not None
    owners, objects = {}, set()
    for k in range(min(last + 1, 0x10000) if whole else 0):
        item = mem.read32(slots + 8 * k + 4)
        if item:
            owners[k] = mem.u8(item - ITEM_BASE + CITY_OWNER & 0xFFFFFFFF)
            objects.add(item - ITEM_BASE & 0xFFFFFFFF)
    named = [mem.u8(a + CITY_OWNER) for kind, a in st.__dict__.get("objects", ()) if kind == "city" and a not in objects]
    for p in range(PLAYERS):
        base = places["players"] + PLAYER_SIZE * p
        own = [k for k, o in owners.items() if o == p]
        n, held = mem.s32(base + PLAYER_CITY_COUNT), len(own) + named.count(p)
        if n is not None and n < held:
            st.write(base + PLAYER_CITY_COUNT, struct.pack("<i", held))
        capital = mem.s32(base + PLAYER_CAPITAL)
        # A world that gave the player no cities gave it no capital either;
        # with the cities the list holds of it, it has one, as the game
        # moves the palace where a player loses its capital (a unit's spawn
        # at its capital reads it whenever the player has cities).
        if whole and capital == -1 and (n is None or n <= 0) and own:
            st.write(base + PLAYER_CAPITAL, struct.pack("<i", own[0]))
            continue
        if not whole or capital is None or capital == -1 or capital in owners and owners[capital] in (p, None):
            continue
        st.write(base + PLAYER_CAPITAL, struct.pack("<i", own[0] if own else -1))


def check(st, places: dict[str, int] | None, placed=(), mem: Memory | None = None):
    """Raises InvalidState for the first invariant the state breaks, of its
    writes and its layout's placements (`placed`, Layout.used)."""
    if not places:
        return
    w = World(mem if mem is not None else Memory(st.writes, placed), places)
    w.cities = {a for kind, a in st.__dict__.get("objects", ()) if kind == "city"}
    for needs, f in CHECKS:
        if all(n in places for n in needs):
            f(w)
    for kind, a in st.__dict__.get("objects", ()):
        OBJECTS[kind](w, a)
