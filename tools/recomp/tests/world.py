"""The game's objects for the overrides suite's states (gen_overrides.py):
their layouts as civ3/include/civ3/game/ declares them, by field name, so
that a state kind can build an object of random bytes with the fields it
cares about set by name, and the call log's callbacks in its vtable's slots.

A field is (offset, struct format, count); an array's elements follow one
another. The layouts are the views' (view_test checks those against the
documented offsets); these are checked against their sizes here."""

from __future__ import annotations

import random
import struct
from dataclasses import dataclass


@dataclass(frozen=True)
class Struct:
    name: str
    size: int
    fields: dict[str, tuple[int, str, int]]

    def __post_init__(self):
        for name, (off, fmt, n) in self.fields.items():
            if off + struct.calcsize("<" + fmt) * n > self.size:
                raise ValueError(f"{self.name}.{name} runs past the structure's {self.size:#x} bytes")

    def offset(self, field: str, index: int = 0) -> int:
        off, fmt, n = self.fields[field]
        if not 0 <= index < n:
            raise IndexError(f"{self.name}.{field}[{index}]")
        return off + index * struct.calcsize("<" + fmt)

    def set(self, data: bytearray, field: str, value: int, index: int = 0):
        """Sets a field (an element of an array) in the structure's bytes,
        wrapping the value to the field's width."""
        _, fmt, _ = self.fields[field]
        bits = 8 * struct.calcsize("<" + fmt)
        v = value & ((1 << bits) - 1)
        if fmt.islower():
            v -= (v >> (bits - 1)) << bits
        struct.pack_into("<" + fmt, data, self.offset(field, index), v)

    def get(self, data: bytes, field: str, index: int = 0) -> int:
        _, fmt, _ = self.fields[field]
        return struct.unpack_from("<" + fmt, data, self.offset(field, index))[0]


# The serialisation base class (civ3/include/civ3/engine/dataio.h).
DATAIO = Struct("DataIO", 0x1C, {
    "vtable": (0x00, "I", 1), "last_error": (0x04, "i", 1), "fourcc": (0x08, "I", 1), "size": (0x0C, "i", 1),
    "reserved": (0x10, "i", 1), "block_begin": (0x14, "I", 1), "block_end": (0x18, "I", 1),
})

# A tile (civ3/include/civ3/game/map.h), with its DataIO at `io`.
TILE = Struct("Tile", 0xDC, {
    "vtable": (0x00, "I", 1), "rivers": (0x04, "B", 1), "territory": (0x05, "B", 1), "unknown_06": (0x06, "h", 1),
    "resource": (0x08, "i", 1), "unit": (0x0C, "i", 1), "art": (0x10, "i", 1), "old_flags": (0x14, "I", 1),
    "barbarian_tribe": (0x18, "h", 1), "city": (0x1A, "h", 1), "building": (0x1C, "h", 1), "landmass": (0x1E, "h", 1),
    "version": (0x20, "b", 1), "unknown_21": (0x21, "B", 1), "unknown_22": (0x22, "h", 1),
    "unknown_24": (0x24, "i", 1), "flags": (0x28, "I", 3), "unknown_34": (0x34, "i", 1), "unknown_38": (0x38, "i", 1),
    "io": (0x3C, "I", 7), "explored": (0x58, "I", 1), "visible": (0x5C, "I", 3), "unknown_68": (0x68, "I", 1),
    "city_area": (0x6C, "h", 1), "connected_city": (0x6E, "h", 32), "seen_overlays": (0xAE, "B", 32),
    "visible_too": (0xD0, "I", 1), "unknown_d4": (0xD4, "I", 1), "effect": (0xD8, "I", 1),
})
TILE_IO = TILE.offset("io")
# The tile's records: the first field and the bytes of each block (map.h).
TILE_BLOCKS = [(0x04, 0x24), (0x28, 0x0C), (0x34, 0x04), (0x58, 0x80)]
TILE_FOURCC = int.from_bytes(b"TILE", "little")


def random_object(rng: random.Random, s: Struct) -> bytearray:
    """An object of random bytes, with dwords of 0 and -1 now and then, as
    pointers and ids are in the game."""
    data = bytearray(rng.randbytes(s.size))
    for o in range(0, s.size - 3, 4):
        r = rng.random()
        if r < 0.2:
            data[o:o + 4] = (0 if r < 0.1 else 0xFFFFFFFF).to_bytes(4, "little")
    return data

# A player (civ3/include/civ3/game/player.h), with its DataIO at `io`; the
# lists are TRIPLE_LIST each, the culture and espionage DataIOs with fields
# after them.
PLAYER = Struct("Player", 0x20E4, {
    "io": (0x0000, "I", 7), "id": (0x001C, "i", 1), "landmass_count": (0x019C, "i", 1),
    "arrays_allocated": (0x11B4, "B", 1), "record_version": (0x15B0, "i", 1),
    "building_counts": (0x15DC, "I", 1), "unknown_15e0": (0x15E0, "I", 1), "unknown_15e4": (0x15E4, "I", 1),
    "unknown_15e8": (0x15E8, "I", 1), "unknown_15ec": (0x15EC, "I", 1), "unit_type_counts": (0x15F0, "I", 1),
    "unknown_15f4": (0x15F4, "I", 1), "unknown_15f8": (0x15F8, "I", 1), "unknown_15fc": (0x15FC, "I", 1),
    "unknown_1600": (0x1600, "I", 1), "unknown_1604": (0x1604, "I", 1), "unknown_1608": (0x1608, "I", 1),
    "unknown_160c": (0x160C, "I", 1), "cities_on_landmass": (0x1610, "I", 1), "unknown_1614": (0x1614, "I", 1),
    "unknown_1618": (0x1618, "I", 1), "lists": (0x161C, "I", 4 * 32), "culture": (0x181C, "I", 0x2C // 4),
    "espionage": (0x1848, "I", 2 * 0x3C // 4), "ring_start": (0x18C8, "i", 1), "ring_count": (0x18CC, "i", 1),
    "ring_items": (0x18D0, "i", 256), "lists_1cd0": (0x1CD0, "I", 4 * 32), "lists_1ed0": (0x1ED0, "I", 4 * 32),
    "at_war": (0x0D30, "B", 32),
})
# The DataIOs of its records after the block: the culture's and the two
# espionages'.
PLAYER_RECORDS = (0x181C, 0x1848, 0x1884)
# A TripleList: vtable, count, head and tail; its nodes, of a vtable, three
# items, next and prev.
TRIPLE_LIST, TRIPLE_NODE = 0x10, 0x18
PLAYER_FOURCC = int.from_bytes(b"LEAD", "little")

# The slots of a world's tiles' vtable whose methods the tests copy from the
# game (overrides.toml names them, recompiled): the others hold random words,
# so that a call through one of them fails. get_overlays is the base's, as
# GOG's tile's own tail-jumps to it farther than a copy reaches: the tiles
# see all their overlays.
TILE_WORLD_SLOTS = {0xB8: "tile_get_landmass", 0x1C: "tile_has_camp", 0xA8: "tile_base_get_overlays"}
# The vtable's slots (map.h's Tile::slot_count), and the most distinct tiles
# of a world's map, which its tiles point to.
TILE_SLOTS = 0x134 // 4
TILE_POOL = 12


def world_tile(rng: random.Random, vtable: int) -> bytearray:
    """A tile of a small world: mostly on one landmass, its overlays (a
    barbarian camp now and then) and what each player has explored and sees
    of it, as bits of a few players."""
    t = TILE
    data = random_object(rng, t)
    t.set(data, "vtable", vtable)
    t.set(data, "landmass", rng.choice((0, 0, 0, 1)) if rng.random() < 0.95 else rng.getrandbits(16))
    players = lambda: sum(1 << p for p in range(32) if rng.random() < 0.2) if rng.random() < 0.8 else \
        rng.getrandbits(32)
    for name in ("explored", "visible_too"):
        t.set(data, name, players())
    for k in range(3):
        t.set(data, "visible", players() if rng.random() < 0.5 else 0, k)
    overlays = rng.getrandbits(32) & ~0x80 | (0x80 if rng.random() < 0.5 else 0)
    t.set(data, "flags", overlays, 0)
    return data


def player_object(rng: random.Random, edge: int | None) -> bytearray:
    """A player: its index (0, 1 or 31 among the edge cases, mostly one of
    the first four) and its wars, mostly 0 or 1."""
    p = PLAYER
    data = random_object(rng, p)
    r = rng.random()
    index = [0, 1, 31][edge] if edge is not None else rng.randrange(4) if r < 0.6 else rng.randrange(32) \
        if r < 0.95 else rng.getrandbits(32)
    p.set(data, "id", index)
    for k in range(32):
        p.set(data, "at_war", rng.choice((0, 1, 1)) if rng.random() < 0.9 else rng.getrandbits(8), k)
    return data
