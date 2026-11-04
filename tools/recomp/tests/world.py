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

from .harness import Sparse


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

    def set(self, data: bytearray | Sparse, field: str, value: int, index: int = 0, at: int = 0):
        """Sets a field (an element of an array) in the structure's bytes
        (of the structure at `at` in them), wrapping the value to the
        field's width."""
        _, fmt, _ = self.fields[field]
        bits = 8 * struct.calcsize("<" + fmt)
        v = value & ((1 << bits) - 1)
        if fmt.islower():
            v -= (v >> (bits - 1)) << bits
        if isinstance(data, Sparse):
            data.pack_into("<" + fmt, at + self.offset(field, index), v)
        else:
            struct.pack_into("<" + fmt, data, at + self.offset(field, index), v)

    def get(self, data: bytes | Sparse, field: str, index: int = 0) -> int:
        _, fmt, _ = self.fields[field]
        if isinstance(data, Sparse):
            return data.unpack_from("<" + fmt, self.offset(field, index))[0]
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
    "visible_by_recon": (0xD0, "I", 1), "radar_cover": (0xD4, "I", 1), "effect": (0xD8, "I", 1),
})
TILE_IO = TILE.offset("io")
# The tile's records: the first field and the bytes of each block (map.h).
TILE_BLOCKS = [(0x04, 0x24), (0x28, 0x0C), (0x34, 0x04), (0x58, 0x80)]
TILE_FOURCC = int.from_bytes(b"TILE", "little")

# A city's id list (civ3/include/civ3/game/id_list.h), and a city
# (civ3/include/civ3/game/city.h), with its parts as dwords: each starts
# with its DataIO, whose vtable the record functions call through.
ID_LIST = Struct("IdList", 0x18, {
    "vtable": (0x00, "I", 1), "slots": (0x04, "I", 1), "free_head": (0x08, "i", 1), "free_count": (0x0C, "i", 1),
    "last": (0x10, "i", 1), "capacity": (0x14, "i", 1),
})
CITY = Struct("City", 0x544, {
    "io": (0x000, "I", 7), "item_vtable": (0x01C, "I", 1), "id": (0x020, "i", 1), "animation_id": (0x0A4, "i", 1),
    "buildings": (0x0A8, "I", 9), "citizens": (0x0DC, "I", 6), "population": (0x118, "I", 7),
    "population_size": (0x138, "i", 1), "improvements": (0x274, "I", 17), "founded": (0x2FC, "I", 28),
    "record_version": (0x370, "i", 1), "timer_count": (0x374, "i", 1), "timers": (0x37C, "I", 1),
    "timers_last": (0x380, "I", 1), "timers_end": (0x384, "I", 1), "ctpg": (0x388, "I", 12),
})
CITY_PARTS = ("population", "buildings", "improvements", "founded", "ctpg")
CITY_FOURCC = int.from_bytes(b"CITY", "little")
# The CITY records of the city's own blocks before its parts (city.cpp).
CITY_HEAD_BLOCKS = [0x88, 0x10, 0x24, 0xA4, 0x94]
# A city's citizen's record, and where its index is in it.
CITY_CITIZEN_RECORD, CITY_CITIZEN_INDEX = 0x12C, 0x138 - 0x20

# The scenario's GOVT and RACE records (civ3/include/civ3/game/biq/), with
# the lists that biq.py gives them.
GOVERNMENT = Struct("Government", 0x1E8, {
    "vtable": (0x00, "I", 1), "relations_borrowed": (0x04, "I", 1), "unread": (0x08, "I", 1),
    "is_default": (0x0C, "i", 1), "is_transition": (0x10, "i", 1), "requires_maintenance": (0x14, "i", 1),
    "unknown_18": (0x18, "i", 1), "tile_penalty": (0x1C, "i", 1), "trade_bonus": (0x20, "i", 1),
    "xenophobic": (0x24, "i", 1), "force_resettlement": (0x28, "i", 1), "name": (0x2C, "B", 64),
    "civilopedia": (0x6C, "B", 32), "ruler_titles": (0x8C, "B", 256), "corruption": (0x18C, "i", 1),
    "immune_to": (0x190, "i", 1), "diplomat_level": (0x194, "i", 1), "spy_level": (0x198, "i", 1),
    "relations": (0x19C, "I", 1), "hurrying": (0x1A0, "i", 1), "assimilation": (0x1A4, "i", 1),
    "draft_limit": (0x1A8, "i", 1), "military_police_limit": (0x1AC, "i", 1), "relation_count": (0x1B0, "i", 1),
    "ruler_title_pairs": (0x1B4, "i", 1), "required_tech": (0x1B8, "i", 1), "rate_cap": (0x1BC, "i", 1),
    "worker_rate": (0x1C0, "i", 1), "unknown_1c4": (0x1C4, "i", 3), "free_units": (0x1D0, "i", 5),
    "war_weariness": (0x1E4, "i", 1),
})
GOVERNMENT_RELATION = 0x0C
CIVILIZATION = Struct("Civilization", 0x974, {
    "vtable": (0x000, "I", 1), "city_names_borrowed": (0x004, "I", 1), "military_leaders_borrowed": (0x008, "I", 1),
    "scientific_leaders_borrowed": (0x00C, "I", 1), "unread": (0x010, "I", 1), "city_names": (0x014, "I", 1),
    "military_leaders": (0x018, "I", 1), "leader_name": (0x01C, "B", 32), "leader_title": (0x03C, "B", 24),
    "civilopedia": (0x054, "B", 32), "adjective": (0x074, "B", 40), "name": (0x09C, "B", 40),
    "noun": (0x0C4, "B", 40), "forward_animations": (0x0EC, "B", 0x410), "reverse_animations": (0x4FC, "B", 0x410),
    "culture_group": (0x90C, "i", 1), "leader_gender": (0x910, "i", 1), "gender": (0x914, "i", 1),
    "aggression": (0x918, "i", 1), "id": (0x91C, "i", 1), "shunned_government": (0x920, "i", 1),
    "favourite_government": (0x924, "i", 1), "city_name_count": (0x928, "i", 1),
    "military_leader_count": (0x92C, "i", 1), "default_colour": (0x930, "i", 1), "unique_colour": (0x934, "i", 1),
    "free_techs": (0x938, "i", 4), "traits": (0x948, "I", 1), "governor_settings": (0x94C, "I", 1),
    "build_never": (0x950, "I", 1), "build_often": (0x954, "I", 1), "plurality": (0x958, "i", 1),
    "king_unit": (0x95C, "i", 1), "flavours": (0x960, "I", 1), "format": (0x964, "i", 1),
    "diplomacy_text": (0x968, "i", 1), "scientific_leader_count": (0x96C, "i", 1),
    "scientific_leaders": (0x970, "I", 1),
})
# A civilization's lists of names: its pointer, borrowed flag and count, and
# the bytes of a name.
CIVILIZATION_LISTS = [("city_names", "city_names_borrowed", "city_name_count", 24),
                      ("military_leaders", "military_leaders_borrowed", "military_leader_count", 32),
                      ("scientific_leaders", "scientific_leaders_borrowed", "scientific_leader_count", 32)]


def random_object(rng: random.Random, s: Struct) -> Sparse:
    """An object of random bytes, with dwords of 0 and -1 now and then, as
    pointers and ids are in the game: those are set, the rest is the
    driver's fill, which seldom gives either."""
    data = Sparse(s.size)
    for o in range(0, s.size - 3, 4):
        r = rng.random()
        if r < 0.2:
            data[o:o + 4] = (0 if r < 0.1 else 0xFFFFFFFF).to_bytes(4, "little")
    return data

# A player (civ3/include/civ3/game/player.h), with its DataIO at `io`; the
# lists are TRIPLE_LIST each, the culture and espionage DataIOs with fields
# after them.
PLAYER = Struct("Player", 0x20E4, {
    "io": (0x0000, "I", 7), "id": (0x001C, "i", 1), "government": (0x00A0, "i", 1), "tiles_discovered": (0x00A8, "i", 1), "landmass_count": (0x019C, "i", 1),
    "arrays_allocated": (0x11B4, "B", 1), "record_version": (0x15B0, "i", 1),
    "building_counts": (0x15DC, "I", 1), "unknown_15e0": (0x15E0, "I", 1), "unknown_15e4": (0x15E4, "I", 1),
    "unknown_15e8": (0x15E8, "I", 1), "unknown_15ec": (0x15EC, "I", 1), "unit_type_counts": (0x15F0, "I", 1),
    "unknown_15f4": (0x15F4, "I", 1), "unknown_15f8": (0x15F8, "I", 1), "spaceship_parts": (0x15FC, "I", 1),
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
# game (overrides.toml names them: get_unit is dataio_size's code), and
# get_overlays's, which
# gen_overrides' guest tile_overlays answers as the tile's own does: the
# others hold random words, so that a call through one of them fails.
TILE_WORLD_SLOTS = {0xB8: "tile_get_landmass", 0x1C: "tile_has_camp", 0xB4: "tile_get_city", 0x8C: "tile_is_water",
                    0xA0: "dataio_size", 0x64: "tile_base_has_road", 0x98: "tile_get_territory",
                    0x34: "tile_has_fortress", 0x38: "tile_has_barricade", 0x5C: "tile_base_has_railroad",
                    0x94: "tile_get_rivers", 0x78: "tile_is_landmark", 0xAC: "tile_get_features",
                    0x3C: "tile_has_goody_hut", 0x84: "tile_has_radar", 0x18: "tile_has_airfield",
                    0x4C: "tile_has_outpost", 0xBC: "tile_get_building", 0x9C: "tile_get_resource",
                    # And what the AI's release of an escort asks (unit_escort_released).
                    0x88: "tile_has_unknown_22", 0xC0: "tile_get_unknown_22",
                    0xB0: "tile_get_barbarian_tribe", 0xC4: "tile_base_terrain", 0x50: "tile_has_pollution",
                    0x54: "tile_has_craters", 0x58: "tile_has_pollution_or_craters", 0x00: "tile_terrain_flags",
                    # And what the workers' automation asks (ai_workers.cpp).
                    0x44: "tile_has_irrigation", 0x48: "tile_has_mine", 0x60: "tile_has_river",
                    0x6C: "tile_has_feature_16", 0x20: "tile_is_chokepoint",
                    # And what the map's renderer draws by (map_renderer.cpp).
                    0x30: "tile_is_pine_forest", 0x74: "tile_is_snowcapped", 0x90: "tile_get_unknown_24",
                    0xA4: "tile_get_art",
                    # And what a city's defenders wanted ask (ai_production.cpp).
                    0x88: "tile_has_unknown_22", 0xC0: "tile_get_unknown_22",
                    # And a volcano's lava's counter, which the climate's eruptions keep.
                    0xFC: "tile_get_unknown_34", 0x100: "tile_set_unknown_34"}
TILE_OVERLAYS_SLOT = 0xA8
# has_building, city_owner and building_owner: gen_overrides' guests
# tile_has_building_guest, tile_city_owner_guest and tile_building_owner_guest.
TILE_HAS_BUILDING_SLOT, TILE_CITY_OWNER_SLOT, TILE_BUILDING_OWNER_SLOT = 0x68, 0x114, 0x118
# terrain_type's, which is_water calls: gen_overrides' guest tile_terrain_type.
TILE_TERRAIN_TYPE_SLOT = 0xC8
# set_flags and clear_flags: gen_overrides' callback thiscall4; the setters
# of the building, the camp's tribe, the resource, the landmark, unknown_24
# and the city: thiscall1; the terrain a job changes it to: thiscall0; and
# set_terrain_at: gen_overrides' guest tile_set_terrain.
TILE_SET_FLAGS_SLOT, TILE_CLEAR_FLAGS_SLOT = 0xE0, 0xCC
TILE_SETTER_SLOTS = (0xF8, 0xDC, 0xEC, 0x7C, 0xF0, 0xE4)
TILE_TERRAIN_RULE_SLOT, TILE_SET_TERRAIN_SLOT = 0x11C, 0x128
# terrain_rule_74, the terrain that global warming turns a tile into (one
# of the first 11, or none): gen_overrides' guest tile_terrain_rule too.
TILE_TERRAIN_RULE_74_SLOT = 0x120
# The vtable's slots (map.h's Tile::slot_count), and the most distinct tiles
# of a world's map, which its tiles point to.
TILE_SLOTS = 0x134 // 4
TILE_POOL = 12


# The 14 terrains (map.h's Map::Terrain), each on the base that
# set_terrain_at gives it (docs/re/map.md, "The terrain"): desert to tundra
# and the three waters their own, a flood plain desert, a forest a land base
# other than desert, and hills, mountains, jungle, marsh and volcano
# grassland.
TERRAINS = 14
# The tile record's version that the reset gives (map.h's Tile::current_version).
TILE_VERSION = 6
DESERT, GRASSLAND, FLOOD_PLAIN, MOUNTAINS, FOREST, VOLCANO = 0, 2, 4, 6, 7, 10


def world_tile(rng: random.Random, vtable: int) -> Sparse:
    """A tile of a small world: on one of two landmasses, of one of the 14
    terrains on its base, its overlays (a barbarian camp now and then),
    mostly no building, and what each player has explored and sees of it,
    as bits of a few players; no resource, unit, camp's tribe, city or city
    area nor unknown_22 (-1), which the worlds that have them give their tiles (an id here
    would be one of none the world has); its features random, and the rest
    the reset's."""
    t = TILE
    data = Sparse(t.size)
    t.set(data, "vtable", vtable)
    for field in ("resource", "unit", "barbarian_tribe", "city_area", "city", "unknown_22"):
        t.set(data, field, -1)
    # What the tile's reset gives the rest (civ3/game/tile.cpp, reset): no
    # territory, art, old flags or effect, the record's version, its
    # unknown_24, _34, _38 and _68 0, no radar cover nor connected cities;
    # and a few rivers now and then, a bit per side.
    for field, v in (("territory", 0), ("art", 0), ("old_flags", 0), ("unknown_24", 0), ("unknown_34", 0),
                     ("unknown_38", 0), ("unknown_68", 0), ("radar_cover", 0), ("effect", 0),
                     ("version", TILE_VERSION)):
        t.set(data, field, v)
    for k in range(32):
        t.set(data, "connected_city", -1, k)
    t.set(data, "rivers", 0 if rng.random() < 0.7 else rng.choice((1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 3, 0x88)))
    terrain = rng.randrange(TERRAINS)
    base = terrain if terrain < FLOOD_PLAIN or terrain > VOLCANO else DESERT if terrain == FLOOD_PLAIN else \
        rng.choice((1, 2, 3)) if terrain == FOREST else GRASSLAND
    t.set(data, "flags", rng.getrandbits(32) & ~0xFF00 | terrain << 12 | base << 8, 1)
    # Its features, bits 15 to 31 (map.h's Tile::features: rivers, landmarks,
    # pine forests, chokepoints...), a few of them, as a map's tiles have;
    # not bit 17, a city's area's (ai_city_sites.cpp), as it is no city's.
    t.set(data, "flags", sum(1 << b for b in range(15, 32) if b != 17 and rng.random() < 0.08), 2)
    t.set(data, "landmass", rng.choice((0, 0, 0, 1)))
    # And no building mostly, else one of a few.
    t.set(data, "building", -1 if rng.random() < 0.6 else rng.randrange(8))
    players = lambda share: sum(1 << p for p in range(32) if rng.random() < share) if rng.random() < 0.8 else \
        rng.getrandbits(32)
    # Mostly explored, now and then in sight.
    t.set(data, "explored", players(0.7))
    t.set(data, "visible_by_recon", players(0.2))
    for k in range(3):
        t.set(data, "visible", players(0.2) if rng.random() < 0.5 else 0, k)
    overlays = rng.getrandbits(32) & ~0x80 | (0x80 if rng.random() < 0.5 else 0)
    t.set(data, "flags", overlays, 0)
    for p in range(32):
        t.set(data, "seen_overlays", rng.getrandbits(8) & ~0x80 | (0x80 if rng.random() < 0.5 else 0), p)
    return data


def method_tile(rng: random.Random) -> Sparse:
    """A tile for its methods' tests, its fields but the vtable and DataIO
    (the driver's fill) mostly as the game has them: a record version
    around the stages (2 to 4) and today's, small ids or none (-1), a
    terrain type and base of the 14 (or the 15th, any, now and then), few
    rivers, overlays and features, and what a few players see and last saw
    of it."""
    t = TILE
    data = Sparse(t.size)
    small = lambda n: -1 if rng.random() < 0.4 else rng.randrange(n)
    t.set(data, "version", rng.randrange(-1, 8))
    for field in ("barbarian_tribe", "city", "building", "landmass", "unknown_22", "city_area"):
        t.set(data, field, small(8))
    t.set(data, "unknown_24", rng.choice((0, 0, 1)))
    # And the other fields of its BIQ record, which the TILE writer writes:
    # a resource (none mostly), its art and unknown_34.
    t.set(data, "resource", -1 if rng.random() < 0.7 else rng.randrange(8))
    t.set(data, "art", rng.randrange(8))
    t.set(data, "unknown_34", rng.choice((0, 0, 0, 1)))
    t.set(data, "rivers", rng.choice((0, 0, 1, 2, 3, 0x88)))
    # None, else a player's (invariants.tile).
    t.set(data, "territory", rng.choice((0, 0, 1, 2, rng.randrange(32))))
    terrain = rng.randrange(15) << 12 | rng.randrange(15) << 8
    t.set(data, "flags", terrain | (rng.getrandbits(32) & ~0xFF00 if rng.random() < 0.3 else 0), 1)
    bits = lambda: sum(1 << b for b in range(32) if rng.random() < 0.15) if rng.random() < 0.8 else rng.getrandbits(32)
    t.set(data, "flags", bits(), 0)
    # Mountains are snow-capped (bit 20) now and then, which no other
    # terrain is.
    snow = 1 << 20 if terrain >> 12 == MOUNTAINS and rng.random() < 0.5 else 0
    t.set(data, "flags", bits() | snow, 2)
    t.set(data, "old_flags", 0 if rng.random() < 0.8 else rng.getrandbits(32))
    players = lambda: sum(1 << p for p in range(8) if rng.random() < 0.3) if rng.random() < 0.8 else rng.getrandbits(32)
    for k in range(3):
        t.set(data, "visible", players() if rng.random() < 0.5 else 0, k)
    t.set(data, "visible_by_recon", players() if rng.random() < 0.5 else 0)
    # The rest as a game's tile has it: who explored it and has radar over
    # it, a unit on it or none, the cities it connects to, mostly none, and
    # the overlays each player last saw there (bit 7, a camp's, now and
    # then); no effect, and the fields that the reset clears 0.
    t.set(data, "explored", players())
    t.set(data, "radar_cover", players() if rng.random() < 0.2 else 0)
    t.set(data, "unit", small(8))
    for k in range(32):
        t.set(data, "connected_city", -1 if rng.random() < 0.9 else rng.randrange(8), k)
        t.set(data, "seen_overlays", sum(1 << b for b in range(8) if rng.random() < 0.15), k)
    for field in ("unknown_06", "unknown_21", "unknown_38", "unknown_68", "effect"):
        t.set(data, field, 0)
    return data


def player_object(rng: random.Random, edge: int | None) -> Sparse:
    """A player: its index (0, 1 or 31 among the edge cases, mostly one of
    the first four), its tiles explored and its wars, mostly 0 or 1; the
    rest the driver's fill."""
    p = PLAYER
    data = Sparse(p.size)
    r = rng.random()
    index = [0, 1, 31][edge] if edge is not None else rng.randrange(4) if r < 0.6 else rng.randrange(32)
    p.set(data, "id", index)
    # The tiles explored, now and then one short of a count at which the
    # main screen's player's advisor closes.
    p.set(data, "tiles_discovered", rng.choice((34, 54, 74)) if rng.random() < 0.3 else rng.randrange(200))
    # At war with others only (invariants.relations), a bool as the game
    # keeps it.
    for k in range(32):
        p.set(data, "at_war", 0 if k == index else rng.choice((0, 1, 1)), k)
    return data

# A unit (civ3/include/civ3/game/unit.h): the fields its record functions
# use, with its DataIO at 0 and its escorters' (IDLS) at `escorters`.
UNIT = Struct("Unit", 0x404, {
    "io": (0x00, "I", 7), "item_vtable": (0x1C, "I", 1), "id": (0x20, "i", 1),
    "escortee": (0x1C4, "i", 1), "old_escorter": (0x1D8, "i", 1), "unknown_1ed": (0x1ED, "B", 1),
    "record_version": (0x1F0, "i", 1), "leader_kind": (0x1F4, "i", 1),
    "escorters": (0x1F8, "I", 7), "escorters_unknown_1c": (0x214, "i", 1), "escorters_count": (0x218, "i", 1),
    "escorters_first": (0x220, "I", 1), "escorters_last": (0x224, "I", 1), "escorters_end": (0x228, "I", 1),
    "animation": (0x27C, "I", 1),
})
UNIT_ESCORTERS = UNIT.offset("escorters")
# What a spawned unit holds in the game's fields that its constructors and
# `init` set (docs/re/units.md, "Fields": "ctor" and "init"), as (offset,
# struct format, value): where a generator gives nothing else, a unit has
# these, not random bytes. Its id, place, owner, race, tribe, type and
# experience are the spawn's, which each generator picks.
UNIT_INIT = (
    (0x2C, "i", -1), (0x30, "i", -1),  # previous_x, previous_y
    (0x48, "I", 0), (0x4C, "i", 0), (0x50, "i", 0), (0x54, "i", 0), (0x58, "i", -1),  # status to job
    (0x5C, "B", 0), (0x5D, "B", 0), (0x60, "i", -1), (0x64, "i", 0), (0x68, "B", 0),  # selected to automated
    (0x6C, "i", -1), (0x70, "i", -1), (0x74, "B", 0),  # recon_x, recon_y, the name (empty)
    (0xB0, "i", -1), (0xB4, "i", -1), (0xB8, "i", -1), (0xBC, "i", -1),
    (0x1C0, "i", 0), (0x1C4, "i", -1), (0x1C8, "i", -1), (0x1D0, "i", -1), (0x1D4, "i", 0), (0x1D8, "i", -1),
    (0x1DC, "B", 0), (0x1E0, "i", -1), (0x1E4, "i", -1), (0x1E8, "B", 0), (0x1EA, "h", -1), (0x1EC, "b", -1),
    (0x1ED, "B", 0), (0x1F0, "i", 2), (0x1F4, "i", 0),  # unknown_1ed, record_version, leader_kind
    (0x22C, "i", 0), (0x230, "i", -1), (0x234, "i", 0), (0x238, "i", 0), (0x23C, "i", 0), (0x240, "i", 0),
    (0x244, "B", 0), (0x248, "i", -1), (0x24C, "B", 0), (0x24D, "B", 0), (0x24E, "B", 0), (0x24F, "B", 0),
    (0x250, "B", 0), (0x254, "i", -1), (0x258, "B", 1), (0x259, "B", 0),
)


def unit_init(data, size: int | None = None):
    """Writes UNIT_INIT's fields into a unit's bytes (a Sparse or a
    bytearray), those of its first `size` bytes (a generator's unit can be
    shorter than the game's)."""
    n = len(data) if size is None else size
    for off, fmt, v in UNIT_INIT:
        if off + struct.calcsize("<" + fmt) <= n:
            if isinstance(data, Sparse):
                data.pack_into("<" + fmt, off, v)
            else:
                struct.pack_into("<" + fmt, data, off, v)
UNIT_OWNER = 0x34
UNIT_FOURCC = int.from_bytes(b"UNIT", "little")
# The UNIT record of today: its first field and its bytes; the older formats'
# blocks are 0x1ce, 0x1cd and 0x74 bytes (docs/re/units.md).
UNIT_RECORD = (0x20, 0x1D8)
# The edge units: the record's version, and the escorters' ids: none (no
# vector), the ten free slots of a reset, some ids of units and of none, and
# an empty vector. Few enough that the edge states reach every save format
# (save_major) after them. Random units also have vectors whose last is
# below their first now and then, which the read takes for a huge size.
UNIT_EDGES = [(2, "none"), (2, "free"), (2, "ids"), (2, "empty"), (1, "ids"), (0, "ids"), (-1, "ids")]
# The unit list's slots that its places of the escorters, which the read
# lets go, can use: the tests give it a table of 0x80 bytes.
UNIT_LIST_SLOTS = 0x80 // 8
# What an escorter in the unit list holds (escorter_object): its id and the
# id of the unit it escorts.
ESCORTER_SIZE = UNIT.offset("escortee") + 4
# The edge records: the size of the block, the record's version in it, and
# whether its FOURCC is another.
UNIT_RECORD_EDGES = ([(n, 2, False) for n in (0x1D8, 0x1CE, 0x1CD, 0x74, 0x1D7, 0x1D9, 0)]
                     + [(0x1D8, 1, False), (0x1D8, 2, True)])
# Room after a record for what the oldest formats copy without a header.
UNIT_RECORD_ROOM = 0x200


def escorter_objects(rng: random.Random, place, write, unit: int, ids: list[int], slots: int, last: int,
                     listed: bool = True):
    """Puts `unit` in the unit list whose slots are at `slots` (none if 0)
    and whose last is `last`, and escorters at some of the ids `ids` (its
    escorters' vector) that the list has: objects with an id and the id of
    the unit they escort, mostly `unit`'s; without `listed`, the slots
    only, all free. As in every list by id, an object's id is its slot
    (invariants.id_list)."""
    usable = range(min(UNIT_LIST_SLOTS, last + 1 if last < 0x80000000 else 0))
    if not slots or not usable:
        return

    def item(k: int, a: int):
        write(slots + 8 * k, struct.pack("<iI", -1, a))
    # The slots up to the list's last are each free or an object's.
    for k in usable:
        item(k, 0)
    if not listed:
        return
    own = rng.choice(usable)
    item(own, unit + UNIT.offset("item_vtable"))
    write(unit + UNIT.offset("id"), struct.pack("<i", own))
    for k in sorted({x for x in ids if x in usable and x != own}):
        if rng.random() < 0.25:
            continue
        data = Sparse(ESCORTER_SIZE)
        UNIT.set(data, "escortee", own if rng.random() < 0.8 else rng.choice((-1, k, rng.randrange(-1, 18))))
        UNIT.set(data, "id", k)
        esc = place(ESCORTER_SIZE, 0)
        write(esc, data)
        item(k, esc + UNIT.offset("item_vtable"))


def escorter_ids(rng: random.Random, kind: str) -> list[int]:
    """The ids in a unit's escorters: free slots (-1), ids of units the
    tester's unit list has or lacks, and others."""
    if kind == "free":
        return [-1] * 10
    if kind == "empty":
        return []
    n = rng.choice((1, 2, 5, 10, 10, 12))
    return [rng.choice((-1, -1, -1, rng.randrange(18), rng.randrange(18), -2, 0x7FFFFFFF)) for _ in range(n)]


def unit_object(rng: random.Random, place, write, vtable: list[int], edge: int | None,
                record_edges: list[int | None], unit_list: tuple[int, int] | None = None) -> tuple[int, list[int]]:
    """A unit of random bytes placed with `place(size, align)` and
    `write(address, bytes)`, its escorters' vtable `vtable` (words), its
    escorters' ids in a vector of their own; and its records for each of
    `record_edges` (UNIT_RECORD_EDGES, or random ones), each with room after
    it. With `unit_list`, the slots and last of the test's unit list, the
    unit is in the list most of the time, with escorters of its own at ids
    its vector has (escorter_objects)."""
    u = UNIT
    data = random_object(rng, u)
    # A spawned unit's fields (UNIT_INIT), and the spawn's: an id, a tile, a
    # player as its owner (invariants.unit_record) and a civilization's
    # race, no tribe, a type and a level of experience.
    unit_init(data)
    owner = rng.randrange(32)
    for off, v in ((0x20, rng.randrange(64)), (0x24, rng.randrange(100)), (0x28, rng.randrange(100)),
                   (UNIT_OWNER, owner), (0x38, rng.randrange(32)), (0x3C, -1 if owner else 0x4B),
                   (0x40, rng.randrange(16)), (0x44, rng.randrange(4))):
        data.pack_into("<i", off, v)
    version, ids = UNIT_EDGES[edge] if edge is not None else (
        2 if rng.random() < 0.7 else rng.choice((0, 1, 3, -1, rng.getrandbits(32))),
        rng.choice(("none", "free", "free", "ids", "ids", "empty", "ids")))
    u.set(data, "record_version", version)
    own = UNIT_FOURCC if rng.random() < 0.8 else rng.getrandbits(32)
    u.set(data, "io", own, DATAIO.offset("fourcc") // 4)
    table = place(4 * len(vtable), 0)
    write(table, b"".join(w.to_bytes(4, "little") for w in vtable))
    u.set(data, "escorters", table)
    elements = []
    if ids == "none":
        u.set(data, "escorters_first", 0)
    else:
        elements = escorter_ids(rng, ids)
        first = place(max(4 * len(elements), 4), 0)
        write(first, b"".join((x & 0xFFFFFFFF).to_bytes(4, "little") for x in elements) or b"\0" * 4)
        last = first + 4 * len(elements)
        u.set(data, "escorters_first", first)
        u.set(data, "escorters_last", last)
        u.set(data, "escorters_end", first + 4 * len(elements))
    obj = place(u.size, 0)
    write(obj, data)
    if unit_list:
        escorter_objects(rng, place, write, obj, elements, *unit_list, listed=rng.random() < 0.8)
    records = []
    for e in record_edges:
        size, version, other = UNIT_RECORD_EDGES[e] if e is not None else (
            UNIT_RECORD[1] if rng.random() < 0.6 else rng.choice((0x1CE, 0x1CD, 0x74, rng.randrange(0x200))),
            2 if rng.random() < 0.6 else rng.choice((0, 1, 1, 3)), rng.random() < 0.1)
        # The room after the record holds the file's next bytes, which a
        # read of an older or shorter record copies on into the unit.
        body = bytearray(rng.randbytes(size))
        if size >= 0x1D4:
            struct.pack_into("<i", body, u.offset("record_version") - UNIT_RECORD[0], version)
        fourcc = own ^ (rng.getrandbits(32) | 1 if other else 0)
        out = fourcc.to_bytes(4, "little") + size.to_bytes(4, "little") + bytes(body)
        records.append(place(len(out) + UNIT_RECORD_ROOM, rng.randrange(4)))
        write(records[-1], out + rng.randbytes(UNIT_RECORD_ROOM))
    return obj, records

IDLS_FOURCC = int.from_bytes(b"IDLS", "little")
# The base's constructor's block, set_block(+0x20, +0x1ed, 1) (docs/re/units.md,
# "Construction"): its last byte and its size.
UNIT_CTOR_BLOCK_LAST, UNIT_CTOR_BLOCK_SIZE = 0x1ED, 0x1CE


def unit_record_size(major: int) -> int:
    """The size of the UNIT record's block in a save of the format `major`
    (docs/re/units.md, the read): today's 0x1d8 from 0x18 on, 0x1ce for
    0x13 to 0x17, 0x1cd for 0x12, and before that the 0x74 bytes of the
    first block, after which the read copies the file's next bytes."""
    m = major - (1 << 32) if major >= 0x80000000 else major
    return 0x1D8 if m >= 0x18 else 0x1CE if m >= 0x13 else 0x1CD if m == 0x12 else 0x74


def unit_record_body(rng: random.Random, size: int, version: int) -> bytes:
    """A unit's fields from 0x20 as a saved game holds them: a spawned unit's
    (UNIT_INIT), at a place, of an owner, race, type and experience the
    game gives, with the record's version where the block has it."""
    data = bytearray(UNIT_RECORD[0] + max(size, UNIT_RECORD[1]))
    unit_init(data)
    owner = rng.randrange(32)
    for off, v in ((0x20, rng.randrange(64)), (0x24, rng.randrange(100)), (0x28, rng.randrange(100)),
                   (UNIT_OWNER, owner), (0x38, rng.randrange(32)), (0x3C, -1 if owner else 0x4B),
                   (0x40, rng.randrange(16)), (0x44, rng.randrange(4))):
        struct.pack_into("<i", data, off, v)
    struct.pack_into("<i", data, UNIT.offset("record_version"), version)
    return bytes(data[UNIT_RECORD[0]:UNIT_RECORD[0] + size])


def loaded_unit(rng: random.Random, place, write, vtable: list[int], record_edges: list[int | None],
                unit_list: tuple[int, int] | None, major: int | None) -> tuple[int, list[int]]:
    """A unit as the load makes one to read a record into (docs/re/units.md,
    "Construction"): the constructors' parts only, its game's fields and
    animation what the memory held (the driver's fill). Its DataIO is
    "UNIT" with the base's block (+0x20 to +0x1ed), its escorters an
    "IDLS" DataIO of ten free slots, its escorters' vtable `vtable`
    (words); the unit list (`unit_list`'s slots and last) has it not yet. Its records, one for each of
    `record_edges`, are of the save format `major`: today's of version 2
    mostly, else 0 or 1 (saves before the escorters' record), or an older
    format's block, each with the file's next bytes after it."""
    u = UNIT
    data = Sparse(u.size)
    obj = place(u.size, 0)
    table = place(4 * len(vtable), 0)
    write(table, b"".join(w.to_bytes(4, "little") for w in vtable))
    for k, v in enumerate((table, 0, UNIT_FOURCC, UNIT_CTOR_BLOCK_SIZE, 0, obj + UNIT_RECORD[0],
                           obj + UNIT_CTOR_BLOCK_LAST)):
        data.pack_into("<I", 4 * k, v & 0xFFFFFFFF)
    item = place(4, 0)
    write(item, table.to_bytes(4, "little"))
    u.set(data, "item_vtable", item)
    first = place(40, 0)
    write(first, b"\xff" * 40)
    for k, v in enumerate((table, 0, IDLS_FOURCC, 0, 0, first, first)):
        data.pack_into("<I", UNIT_ESCORTERS + 4 * k, v)
    u.set(data, "escorters_unknown_1c", 1)
    u.set(data, "escorters_count", 10)
    u.set(data, "escorters_first", first)
    u.set(data, "escorters_last", first + 40)
    u.set(data, "escorters_end", first + 40)
    write(obj, data)
    # The list's slots, all free: the load puts the unit at its id after
    # the read.
    if unit_list and unit_list[0]:
        write(unit_list[0], struct.pack("<iI", -1, 0) * UNIT_LIST_SLOTS)
    size = unit_record_size(major if major is not None else 0x18)
    records = []
    for e in record_edges:
        version = (2, 1, 0)[e % 3] if e is not None else rng.choice((2, 2, 2, 1, 0))
        out = UNIT_FOURCC.to_bytes(4, "little") + size.to_bytes(4, "little") + unit_record_body(rng, size, version)
        # The file's next bytes: an older format's rest of the unit, which
        # the read copies on, or the escorters' record.
        records.append(place(len(out) + UNIT_RECORD_ROOM, rng.randrange(4)))
        write(records[-1], out + unit_record_body(rng, UNIT_RECORD_ROOM, version))
    return obj, records


# The scenario's records (civ3/include/civ3/game/biq/): a unit type with its
# three lists, a list on its own (MSVC 6's vector<int> at its `items`), a
# terrain and a resource.
INT_LIST = Struct("IntList", 0x18, {
    "unknown_0": (0x00, "i", 1), "count": (0x04, "i", 1), "allocator": (0x08, "B", 1), "first": (0x0C, "I", 1),
    "last": (0x10, "I", 1), "end": (0x14, "I", 1),
})
UNIT_TYPE_LISTS = (0xDC, 0xF8, 0x110)
UNIT_TYPE = Struct("UnitType", 0x138, {
    "unread": (0x000, "I", 1), "zone_of_control": (0x004, "i", 1), "name": (0x008, "B", 32),
    "civilopedia_entry": (0x028, "B", 32), "bombard_strength": (0x048, "i", 1), "bombard_range": (0x04C, "i", 1),
    "capacity": (0x050, "i", 1), "shield_cost": (0x054, "i", 1), "defence": (0x058, "i", 1), "icon": (0x05C, "i", 1),
    "attack": (0x060, "i", 1), "operational_range": (0x064, "i", 1), "population_cost": (0x068, "i", 1),
    "rate_of_fire": (0x06C, "i", 1), "movement": (0x070, "i", 1), "required_tech": (0x074, "i", 1),
    "upgrade_to": (0x078, "i", 1), "required_resources": (0x07C, "i", 3), "abilities": (0x088, "I", 1),
    "ai_strategies": (0x08C, "I", 1), "available_to": (0x090, "I", 1), "old_orders": (0x094, "I", 1),
    "old_air_missions": (0x098, "I", 1), "unit_class": (0x09C, "i", 1), "base_type": (0x0A0, "i", 1),
    "hit_point_bonus": (0x0A4, "i", 1), "actions": (0x0A8, "I", 5), "bombard_effects": (0x0BC, "i", 1),
    "ignore_movement_cost": (0x0C0, "B", 14), "requires_support": (0x0D0, "i", 1), "cost_format": (0x0D4, "i", 1),
    "unknown_d8": (0x0D8, "i", 1), "unit_telepads": (0x0DC, "I", 6), "enslave_results_in": (0x0F4, "i", 1),
    "stealth_targets": (0x0F8, "I", 6), "building_telepads": (0x110, "I", 6), "creates_craters": (0x128, "B", 1),
    "worker_strength": (0x12C, "f", 1), "more_abilities": (0x130, "I", 1), "air_defence": (0x134, "i", 1),
})
TERRAIN = Struct("Terrain", 0xF0, {
    "resource_bits_borrowed": (0x00, "I", 1), "unread": (0x04, "I", 1), "resource_bits": (0x08, "I", 1),
    "name": (0x0C, "B", 32), "civilopedia_entry": (0x2C, "B", 32), "irrigation_bonus": (0x4C, "i", 1),
    "mining_bonus": (0x50, "i", 1), "road_bonus": (0x54, "i", 1), "defence_bonus": (0x58, "i", 1),
    "movement_cost": (0x5C, "i", 1), "resource_count": (0x60, "i", 1), "food": (0x64, "i", 1),
    "shields": (0x68, "i", 1), "commerce": (0x6C, "i", 1), "worker_job": (0x70, "i", 1),
    "pollution_effect": (0x74, "i", 1), "allow_cities": (0x78, "B", 1), "allow_colonies": (0x79, "B", 1),
    "impassable": (0x7A, "B", 1),
    "impassable_by_wheeled": (0x7B, "B", 1), "allow_radar_towers": (0x7F, "B", 1), "unknown_80": (0x80, "i", 1),
    "landmark_enabled": (0x84, "B", 1), "landmark_food": (0x88, "i", 1), "landmark_defence_bonus": (0xA4, "i", 1),
    "landmark_name": (0xA8, "B", 32), "landmark_civilopedia_entry": (0xC8, "B", 32), "flags": (0xE8, "I", 1),
    "disease_strength": (0xEC, "i", 1),
})
RESOURCE = Struct("Resource", 0x5C, {
    "unread": (0x00, "I", 1), "name": (0x04, "B", 24), "civilopedia_entry": (0x1C, "B", 32), "type": (0x3C, "i", 1),
    "appearance_ratio": (0x40, "i", 1), "disappearance_probability": (0x44, "i", 1), "icon": (0x48, "i", 1),
    "required_tech": (0x4C, "i", 1), "food": (0x50, "i", 1), "shields": (0x54, "i", 1), "commerce": (0x58, "i", 1),
})
# The scenario's fields that the sections' readers and resizes use (they
# are spread over its 0x24f68 bytes, which the tester does not have room
# for: the kind places just these).
SCENARIO_FIELDS = {"load_path": (0x63F, 0x104), "base_unit_type_count": (0x874, 4), "resource_count": (0x89C, 4),
                   "unit_type_count": (0x8A8, 4), "terrain_count": (0x8BC, 4), "version_major": (0x8D8, 4),
                   "version_minor": (0x8DC, 4), "old_format": (0xBA0, 4), "resources": (0x3CCC, 4),
                   "unit_types": (0x3CD8, 4), "terrains": (0x3E20, 4)}


# Real games' preferences (game.h's Game::preferences, which the new game's
# setup of conquests.ini or's in), and the bits of them that the game's code
# tests (data/limits.toml, game|preferences).
PREFERENCES = (26781694, 93890558, 297381887)
PREFERENCE_BITS = (1 << 1, 0x4000, 0x8000, 0x10000, 0x20000, 1 << 20, 0x200000, 0x2000000, 0x8000000)


def preferences(rng: random.Random, bits: tuple[int, ...] = PREFERENCE_BITS) -> int:
    """A real game's preferences with each of `bits`, preferences that the
    player sets, set or clear at random."""
    v = rng.choice(PREFERENCES)
    for b in bits:
        v = v | b if rng.random() < 0.5 else v & ~b
    return v
