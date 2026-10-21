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
