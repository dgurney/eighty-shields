"""Map generation for the overrides suite (gen_overrides.py;
civ3/game/map_generation.cpp, docs/re/map.md, "Generation"). gen_overrides
registers the kinds among its combined ones, whose edge cases combine:

- noise-map: a noise map (civ3/include/civ3/game/map_generation.h), as a
  fill leaves it: a map's width and height, mostly small, its flags, its
  generator's state, the scales of a tile to a cell (128 / width and 64 /
  height, as the fill computes them under the game's precision) and its
  cells: random bytes mostly, else one value, two, a slope, all 0 or all
  255. In the edge states these come in NOISE_EDGES' combinations;
- noise-carve, noise-carve-or-null: another such noise map, whose cells at
  x = 32 and 96 the carve reads, or (the fill's) none;
- noise-width, noise-height, noise-frequency, noise-flags, noise-seed: the
  fill's arguments as its callers (map_generation.cpp, map_terrain.cpp)
  pass them: the map's width and height, mostly small, else the game's
  least and largest; a frequency of 2, 3 or 5; the flags of a map that
  wraps one way or both, its poles low and its seams one or two; a seed,
  0 now and then (timeGetTime's);
- noise-x, noise-y: a tile of the noise-map's map: its first, last or
  middle row or column, else any;
- noise-percent: the threshold's share, one of those its calls pass
  (PERCENTS);
- gen-map: a map for the generation's steps, small, wrapping either way,
  both or neither, each tile one of its own (map.h's tiles), whose vtable
  holds copies of the game's methods that the steps ask (is_water,
  get_landmass, set_landmass, get_features, has_river, get_rivers) and
  guests for its terrain's type, set_terrain_at, reset, set_landmark,
  set_flags and clear_flags, and whose own vtable holds copies of its tile lookups
  (slots 0x30 and 0x34), guests for the progress dialog's step (0xc), its
  landmasses' list (completion, addition, clear) and for the terrain's
  reset, the landmasses' search and the terrain's fixes, which have tests
  of their own (logged), and the game's landmass lookups (0x84, 0x88).
  Slot 0x74, the generation's sequence, runs on it too, with its steps
  stubbed. The tiles' terrain is land or water by a random noise, their
  landmass mostly 0, 1 or none, the features' bit 22 now and then; the
  world's settings as the World Setup screen leaves them (0 to 2, random,
  and the barbarians' -1 to 4), now and then outside; the landmasses' list
  three or more records whose sizes mostly suit the final landmass, as
  the land's step asks, so that it makes one map (the original's loop of
  up to ten would run past Unicorn's limits), and their count none where
  the word of it is 0 and the indices give none. Allocations do not fail:
  the steps use their blocks unchecked. In the edge states the
  final landmass and ocean coverage and the wrapping go through
  GEN_EDGES.

The kinds but the first need it first among the arguments (ecx)."""

from __future__ import annotations

import random

from . import ranges
from . import world as objects
from .harness import BIG, NoRoom, Sparse

M32 = 0xFFFFFFFF

# A noise map: its fields and cells (map_generation.h).
NOISE_SIZE = 0x20E8
NOISE_WIDTH, NOISE_HEIGHT, NOISE_FLAGS, NOISE_RANDOM, NOISE_SCALE_X, NOISE_SCALE_Y, NOISE_CELLS = \
    0x00, 0x04, 0x08, 0x0C, 0x10, 0x18, 0x20
CELLS_X, CELLS_Y = 129, 65
# The sides of the maps the game makes: the new game's setup clamps a
# generated map's width and height to 16..362 and makes them even
# (tools/recomp/data/limits.toml). The generators' maps are of those sizes,
# mostly the smallest, for speed.
SIDE_MIN, SIDE_MAX = 16, 362


def map_side(rng: random.Random, most: int = 24) -> int:
    """A width or height of a map the game makes, of at most `most`."""
    return rng.randrange(SIDE_MIN // 2, most // 2 + 1) * 2


# The edge noise maps: the map's width and height, the flags and the cells.
NOISE_EDGES = [(100, 50, 0x03, "random"), (20, 16, 0x09, "random"), (362, 362, 0x1B, "random"),
               (16, 16, 0x04, "flat"), (16, 16, 0x00, "two"), (130, 64, 0x17, "slope"), (16, 18, 0x08, "zero"),
               (256, 256, 0x1F, "full")]
# The map's sizes (16 to 362 and even, the new game's setup's), and the
# frequencies and flags that the fill's callers pass: wraps_x and wraps_y or
# low_poles, two_seams, and a seams map's wraps_y alone.
SIZE_EDGES = [16, 18, 60, 100, 160, 362]
FREQUENCY_EDGES = [2, 3, 5]
FLAG_EDGES = [0, 1, 2, 3, 9, 0x13, 0x19]
SEED_EDGES = [0, 1, M32, 0x7FFFFFFF]
# The thresholds' shares its calls pass: constants, and the land's and the
# sea's shares by the land setting (docs/re/map.md, the land's thresholds).
PERCENTS = (18, 20, 21, 24, 25, 27, 28, 42, 47, 55, 57, 62, 63, 65, 66, 70, 72, 74, 77, 96, 100)
PERCENT_EDGES = [18, 27, 47, 72, 96, 100]

# A map (map.h): its vtable, world settings, tiles, size, seed, wrapping
# and landmasses (the list's count by 0x230, else 0x228 - 0x224 + 1).
MAP_BYTES = 0x234
MAP_SETTINGS, MAP_TILE_COUNT, MAP_TILES, MAP_UNKNOWN_164 = 0x04, 0x40, 0x148, 0x164
MAP_HEIGHT, MAP_WIDTH, MAP_SEED, MAP_WRAP = 0x154, 0x168, 0x1EC, 0x1F0
MAP_CONTINENTS, MAP_LOW, MAP_HIGH, MAP_COUNT = 0x214, 0x224, 0x228, 0x230
MAP_REGIONS = 0x38
CONTINENT_SIZE, CONTINENT_IS_LAND, CONTINENT_TILES = 0x28, 0x20, 0x24
CONTINENTS = 5
# The map's vtable's slots that the steps call, and the guests or copies
# there (the copies by overrides.toml's names, COPIED).
MAP_SLOTS = 0x8C // 4 + 1
MAP_GUESTS = {0x0C: "thiscall0", 0x14: "map_finish_sorted_continents_slot", 0x18: "map_add_continent_slot",
              0x1C: "map_clear_continents_slot", 0x78: "map_reset_terrain_slot", 0x7C: "map_find_landmasses_slot",
              0x80: "map_fix_terrain_slot", 0x84: "map_continent", 0x88: "map_continent_count"}
MAP_COPIED = {0x30: "map_tile_xy", 0x34: "map_tile_unchecked"}
# A tile's slots: the copies of the game's methods, and the guests.
TILE_COPIED = {0x8C: "tile_is_water", 0xB8: "tile_get_landmass", 0xE8: "tile_set_landmass",
               0xAC: "tile_get_features", 0x60: "tile_has_river", 0x94: "tile_get_rivers"}
TILE_GUESTS = {0xC8: "tile_terrain_type", 0x128: "tile_set_terrain", 0x12C: "thiscall1", 0x7C: "thiscall1",
               0xE0: "thiscall4", 0xCC: "thiscall4"}
COPIED = tuple(MAP_COPIED.values()) + tuple(TILE_COPIED.values())
COPYING = ("gen-map",)
# A tile's landmass, terrain (type in bits 12 to 15, base in 8 to 11) and
# features (flags[1] and [2]).
TILE_LANDMASS, TILE_TERRAIN, TILE_FEATURES = 0x1E, 0x2C, 0x30
FEATURE_DEEP = 1 << 22
# The edge maps: width, height, wrap flags, final landmass and ocean
# coverage.
GEN_EDGES = [(16, 16, 1, 0, 0), (16, 16, 3, 1, 1), (18, 16, 0, 2, 2), (16, 18, 2, 1, 2), (20, 16, 1, 2, 1),
             (16, 20, 3, 0, 2)]

# The land's step's limits (gen_overrides.LIMITS): each noise map takes
# some 10^5 of Unicorn's blocks, and a state up to ten maps of up to fifteen
# draws each.
LIMITS = (0x8000000, 120)

KINDS = {"noise-map": len(NOISE_EDGES), "noise-carve": 2, "noise-carve-or-null": 2, "noise-width": len(SIZE_EDGES),
         "noise-height": len(SIZE_EDGES), "noise-frequency": len(FREQUENCY_EDGES), "noise-flags": len(FLAG_EDGES),
         "noise-seed": len(SEED_EDGES), "noise-x": 3, "noise-y": 3, "noise-percent": len(PERCENT_EDGES),
         "gen-map": len(GEN_EDGES)}
FIRST = ("noise-map", "gen-map")
GUESTS = {"gen-map": tuple((g, None) for g in sorted(set(MAP_GUESTS.values()) | set(TILE_GUESTS.values())))}


def w32(st, a: int, v: int):
    st.write32(a, v)


def place(lay, st, data: bytes | Sparse) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def place_big(lay, st, data: bytes | Sparse) -> int:
    """`data` placed in the BIG region's room of a wide test (the Layout's
    wide_end), where a map's tiles fit: a map the game makes has 128 tiles
    or more."""
    a = lay.first_fit(BIG, lay.wide_end, len(data), 0)
    if a is None:
        raise NoRoom(f"no room in the BIG region for {len(data):#x} bytes")
    lay.used.append((a, a + len(data)))
    st.write(a, data)
    return a


# The kinds whose tiles take more than the data region (gen_overrides.WIDE_KINDS).
WIDE = ("gen-map",)


def cells(rng: random.Random, pattern: str) -> bytes:
    """A noise map's cells of the pattern (NOISE_EDGES)."""
    n = CELLS_X * CELLS_Y
    if pattern == "flat":
        return bytes([rng.getrandbits(8)]) * n
    if pattern == "two":
        a, b = rng.getrandbits(8), rng.getrandbits(8)
        return bytes(rng.choice((a, b)) for _ in range(n))
    if pattern == "slope":
        return bytes((x + 2 * y) & 0xFF for x in range(CELLS_X) for y in range(CELLS_Y))
    if pattern in ("zero", "full"):
        return bytes([0 if pattern == "zero" else 0xFF]) * n
    return rng.randbytes(n)


def noise_map(rng: random.Random, lay, st, edge: int | None) -> tuple[int, int, int]:
    """A noise map placed in the data region (the module's doc): its
    address and its map's width and height."""
    if edge is not None:
        width, height, flags, pattern = NOISE_EDGES[edge]
    else:
        width, height = map_side(rng, SIDE_MAX), map_side(rng, SIDE_MAX)
        flags = rng.randrange(32) if rng.random() < 0.9 else rng.getrandbits(32)
        pattern = rng.choices(("random", "flat", "two", "slope", "zero", "full"), (20, 1, 1, 1, 1, 1))[0]
    data = Sparse(NOISE_SIZE)
    data.pack_into("<iiII", NOISE_WIDTH, width, height, flags, rng.getrandbits(32))
    data.pack_into("<dd", NOISE_SCALE_X, 128.0 / width, 64.0 / height)
    data[NOISE_CELLS:NOISE_CELLS + CELLS_X * CELLS_Y] = cells(rng, pattern)
    return place(lay, st, data), width, height


def size(rng: random.Random, edge: int | None) -> int:
    if edge is not None:
        return SIZE_EDGES[edge] & M32
    return 2 * rng.randrange(8, 60) if rng.random() < 0.9 else rng.choice(SIZE_EDGES)


def gen_map(rng: random.Random, lay, st, guests, edge: int | None) -> int:
    """A map for the generation's steps (the module's doc): its address."""
    if edge is not None:
        width, height, wrap, landmass, ocean = GEN_EDGES[edge]
    else:
        width, height = map_side(rng, 20), map_side(rng, 20)
        wrap, landmass = rng.randrange(4), rng.randrange(3)
        # The final ocean coverage, of the world setup's three.
        ocean = rng.choice((0, 1, 2, 2))
    count = (width >> 1) * height

    # The tiles, each its own, with the vtable of the methods the steps ask.
    words = [rng.getrandbits(32) for _ in range(objects.TILE_SLOTS)]
    for slot, name in TILE_COPIED.items():
        words[slot // 4] = guests[f"copy:{name}"].entry
    for slot, name in TILE_GUESTS.items():
        words[slot // 4] = guests[name].entry
    vtable = place(lay, st, b"".join(w.to_bytes(4, "little") for w in words))
    # Land where a smooth random field is high, as a map's steps leave it.
    phase = [rng.random() * 6.3 for _ in range(4)]
    tiles = []
    for i in range(count):
        y = i // (width >> 1)
        x = 2 * (i % (width >> 1)) + (y & 1)
        data = Sparse(objects.TILE.size)
        objects.TILE.set(data, "vtable", vtable)
        high = (x * phase[0] + y * phase[1]) % 6.3 > 3.2 if rng.random() < 0.9 else rng.random() < 0.5
        kind = rng.choice((0, 1, 2, 2, 3, 5, 6, 7, 8, 9)) if high else rng.choice((11, 12, 13, 13, 13))
        terrain = rng.getrandbits(32) & ~0xFF00 | kind << 12 | (kind if kind < 4 or kind >= 11 else 2) << 8
        objects.TILE.set(data, "flags", terrain, 1)
        features = rng.getrandbits(32) & ~FEATURE_DEEP | (FEATURE_DEEP if rng.random() < 0.2 else 0)
        objects.TILE.set(data, "flags", features, 2)
        objects.TILE.set(data, "landmass", rng.choice((-1, 0, 0, 1, 1, 2)))
        # Its rivers, a bit per side: none mostly, as the steps before the
        # rivers' leave them.
        objects.TILE.set(data, "rivers", 0 if rng.random() < 0.8 else rng.choice((1, 2, 4, 8, 3, 0x88)))
        tiles.append(place_big(lay, st, data))
    array = place(lay, st, b"".join(t.to_bytes(4, "little") for t in tiles))

    # The landmasses: sizes that suit the final landmass mostly (the land's
    # step makes one map then), else random ones.
    suit = rng.random() < 0.85
    if landmass == 0:
        sizes, land = [10, 8, 6, 3, 1], [1, 1, 1, 1, 0]
    elif landmass == 1:
        sizes, land = [10, 8, 2, 1, 1], [1, 1, 1, 0, 0]
    else:
        sizes, land = [20, 2, 1, 1, 1], [1, 1, 0, 0, 0]
    if not suit:
        sizes = [rng.randrange(1, 30) for _ in range(CONTINENTS)]
        land = [rng.randrange(2) for _ in range(CONTINENTS)]
    records = Sparse(CONTINENT_SIZE * CONTINENTS)
    for k in range(CONTINENTS):
        records.pack_into("<ii", CONTINENT_SIZE * k + CONTINENT_IS_LAND, land[k], sizes[k])
    continents = place(lay, st, records)

    words = [rng.getrandbits(32) for _ in range(MAP_SLOTS)]
    for slot, name in MAP_COPIED.items():
        words[slot // 4] = guests[f"copy:{name}"].entry
    for slot, name in MAP_GUESTS.items():
        words[slot // 4] = guests[name].entry
    own = place(lay, st, b"".join(w.to_bytes(4, "little") for w in words))

    data = Sparse(MAP_BYTES)
    # The settings: each chosen one 0 to 2 or random (3), the barbarians -1
    # to 4 (4 is theirs random), now and then another, which the settings'
    # finalization clamps; the final ones the land's step reads.
    hand_edited = []
    for k in range(6):
        v = rng.randrange(-1, 5) if k == 1 else rng.randrange(4)
        if rng.random() < 0.1:
            v = rng.randrange(-2, 7)
            hand_edited.append(MAP_SETTINGS + 8 * k)
        data.pack_into("<i", MAP_SETTINGS + 8 * k, v)
    data.pack_into("<ii", MAP_SETTINGS + 0x14, landmass, rng.randrange(4))
    # The final aridity, temperature and age, of the setup's three.
    for off in (0x04, 0x24, 0x2C):
        data.pack_into("<i", MAP_SETTINGS + off, rng.randrange(3))
    data.pack_into("<i", MAP_SETTINGS + 0x1C, ocean)
    data.pack_into("<I", 0, own)
    data.pack_into("<H", MAP_TILE_COUNT, count)
    data.pack_into("<I", MAP_TILES, array)
    data.pack_into("<i", MAP_HEIGHT, height)
    data.pack_into("<i", MAP_WIDTH, width)
    data.pack_into("<I", MAP_SEED, 0 if rng.random() < 0.1 else rng.getrandbits(32))
    data.pack_into("<I", MAP_WRAP, wrap | rng.choice((0, 4)))
    data.pack_into("<I", MAP_CONTINENTS, continents)
    n = CONTINENTS if rng.random() < 0.8 else rng.randrange(0, CONTINENTS + 1)
    # The landmasses' indices from 0 (map.h's unknown_224, 0 in every game)
    # to the last; the count, or where that is 0 the last less the first
    # plus one.
    data.pack_into("<ii", MAP_LOW, 0, n - 1)
    data.pack_into("<H", MAP_COUNT, n if rng.random() < 0.7 else 0)
    # No regions' arrays, which only the generation's regions step holds and
    # which it frees and clears after it (map.h's landmass_regions and
    # tile_regions).
    data.pack_into("<II", MAP_REGIONS, 0, 0)
    a = place(lay, st, data)
    for off in hand_edited:
        ranges.reached(st, a + off, "a hand-edited conquests.ini World* setting, which the settings' "
                       "finalization clamps (civ3/game/map_generation.cpp, finalize_settings)")
    return a


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base == "noise-map":
        a, width, height = noise_map(rng, lay, st, edge)
        ctx["noise"] = {"width": width, "height": height}
        return a
    if base == "gen-map":
        # The steps use the blocks they allocate unchecked.
        ctx["allocations-hold"] = True
        return gen_map(rng, lay, st, guests, edge)
    if base in ("noise-carve", "noise-carve-or-null"):
        null = base == "noise-carve-or-null" and (edge == 1 if edge is not None else rng.random() < 0.25)
        return 0 if null else noise_map(rng, lay, st, None)[0]
    if base in ("noise-width", "noise-height"):
        return size(rng, edge)
    if base == "noise-frequency":
        return FREQUENCY_EDGES[edge] if edge is not None else rng.choice(FREQUENCY_EDGES)
    if base == "noise-flags":
        return FLAG_EDGES[edge] if edge is not None else rng.choice(FLAG_EDGES)
    if base == "noise-seed":
        return SEED_EDGES[edge] if edge is not None else 0 if rng.random() < 0.15 else rng.getrandbits(32)
    if base == "noise-percent":
        return PERCENT_EDGES[edge] if edge is not None else rng.choice(PERCENTS)
    # noise-x, noise-y
    m = ctx.get("noise")
    if m is None:
        raise RuntimeError(f"a {base} argument needs a noise-map before it")
    n = m["width"] if base == "noise-x" else m["height"]
    if edge is not None:
        return [0, n - 1, n // 2][edge]
    return rng.randrange(n)
