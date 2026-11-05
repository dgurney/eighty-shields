"""The land's terrain of map generation for the overrides suite
(gen_overrides.py; civ3/game/map_terrain.cpp, docs/re/map.md, "The land's
terrain"). gen_overrides registers the kinds among its combined ones, whose
edge cases combine:

- terrain-map: a map for the terrain's steps, small, wrapping either way,
  both or neither, each tile one of its own (map.h's tiles) of a land or
  water terrain by a random noise, mostly grassland, with hills,
  mountains, forests and the other land types now and then, and their base
  terrains as the game's set_terrain leaves them (a type's own below flood
  plains, else mostly grassland); their landmasses one of the map's few
  (water and land apart); their features random but for bits
  16, 20, 21 and 22 now and then, and their resources mostly none. Its
  tiles' vtable holds copies of the game's methods that the steps ask
  (is_water, get_landmass, get_features, get_resource,
  is_hills_or_mountains, is_snowcapped), and guests for the terrain's type
  and base (which read the tile, as map_generation's), set_terrain_at
  (which sets it), set_flags and set_art (logged); its own vtable copies of
  its tile lookups (slots 0x30 and 0x34), and guests for the landmasses'
  search (logged) and the landmass lookups (0x84, 0x88). The final
  settings (age, temperature, climate) are 0 to 2, the landmasses as many
  as the tiles have, mostly, else a few more. The regions' words (map.h's landmass_regions
  and tile_regions) are a word per landmass and per tile, with room around
  them: the tiles' regions are none (0xffff, as Map_impl_generate leaves
  them) in half the states, regions 0 to 3 here and there in the others;
  the landmasses' counts random. Allocations do not fail: the steps use
  their blocks unchecked. In the edge states the size, the wrapping and
  the settings go through TERRAIN_EDGES.
- terrain-x, terrain-y: a place on the terrain-map: mostly a land tile's,
  else any tile's, or now and then one at its edges;
- terrain-region: a region of the place's landmass: mostly 0 to 3, else
  any word but 0xffff;
- terrain-type: a terrain to spread: one of the steps' (desert, plains,
  grassland, tundra, jungle, marsh), as its callers pass;
- terrain-visited: a byte per tile of the map, 0 mostly, 1 now and then.

The kinds but the first need it first among the arguments (ecx)."""

from __future__ import annotations

import random

from . import map_generation as gen
from . import world as objects
from .harness import Sparse

M32 = 0xFFFFFFFF

# The tiles' vtable: copies of the game's methods (overrides.toml's names)
# and the guests.
TILE_COPIED = {0x40: "tile_is_hills_or_mountains", 0x74: "tile_is_snowcapped", 0x8C: "tile_is_water",
               0x9C: "tile_get_resource", 0xAC: "tile_get_features", 0xB8: "tile_get_landmass"}
TILE_GUESTS = {0xC4: "tile_base_terrain", 0xC8: "tile_terrain_type", 0xD8: "thiscall1", 0xE0: "thiscall4",
               0x128: "tile_set_terrain"}
MAP_COPIED = {0x30: "map_tile_xy", 0x34: "map_tile_unchecked"}
MAP_GUESTS = {0x7C: "map_find_landmasses_slot", 0x84: "map_continent", 0x88: "map_continent_count"}
COPIED = tuple(MAP_COPIED.values()) + tuple(TILE_COPIED.values())
COPYING = ("terrain-map",)
# A tile's resource (Tile's 0x08).
TILE_RESOURCE = 0x08
FEATURE_BITS = (1 << 16, 1 << 20, 1 << 21, 1 << 22)
# The map's words of the regions (map.h).
MAP_LANDMASS_REGIONS, MAP_TILE_REGIONS = 0x38, 0x3C
MAP_FINAL_AGE, MAP_FINAL_TEMPERATURE, MAP_FINAL_ARIDITY = 0x30, 0x28, 0x08
# The land's terrain types, as the steps find them, and the water's.
LAND = (2, 2, 2, 2, 2, 1, 0, 3, 5, 6, 7, 8, 9, 10)
WATER = (11, 12, 13, 13)
# The edge maps: width, height, wrap flags, and the final age, temperature
# and climate.
TERRAIN_EDGES = [(16, 16, 1, 0, 0, 0), (18, 16, 3, 1, 1, 1), (20, 16, 0, 2, 2, 2), (16, 20, 2, 0, 2, 1),
                 (22, 16, 1, 2, 0, 2), (16, 16, 3, 1, 1, 0), (24, 18, 1, 1, 2, 0)]
# Room around the regions' words, which a landmass outside the list reads.
SLACK = 0x40

KINDS = {"terrain-map": len(TERRAIN_EDGES), "terrain-x": 3, "terrain-y": 3, "terrain-region": 4,
         "terrain-type": 6, "terrain-visited": 2}
FIRST = ("terrain-map",)
# The kinds whose tiles take more than the data region (gen_overrides.WIDE_KINDS).
WIDE = ("terrain-map",)
GUESTS = {"terrain-map": tuple((g, None) for g in sorted(set(MAP_GUESTS.values()) | set(TILE_GUESTS.values())))}


def terrain_bits(kind: int, rng: random.Random) -> int:
    """A tile's terrain word (Tile's flags[1]): the type in bits 12 to 15 and
    the base in 8 to 11, as set_terrain leaves them (the land's own base
    below flood plains, else the one it had, mostly grassland: the climate
    makes forests of tundra and plains too), the rest random."""
    base = kind if kind < 4 or kind >= 11 else rng.choice((2, 2, 2, 0, 1, 3))
    return rng.getrandbits(32) & ~0xFF00 | kind << 12 | base << 8


def terrain_map(rng: random.Random, lay, st, guests, edge: int | None, ctx: dict) -> int:
    """A map for the terrain's steps (the module's doc): its address."""
    if edge is not None:
        width, height, wrap, age, temperature, aridity = TERRAIN_EDGES[edge]
    else:
        width, height = gen.map_side(rng, 20), gen.map_side(rng, 20)
        wrap = rng.randrange(4)
        age, temperature, aridity = rng.randrange(3), rng.randrange(3), rng.randrange(3)
    count = (width >> 1) * height

    words = [rng.getrandbits(32) for _ in range(objects.TILE_SLOTS)]
    for slot, name in TILE_COPIED.items():
        words[slot // 4] = guests[f"copy:{name}"].entry
    for slot, name in TILE_GUESTS.items():
        words[slot // 4] = guests[name].entry
    vtable = gen.place(lay, st, b"".join(w.to_bytes(4, "little") for w in words))

    # Land where a smooth random field is high; the landmasses: the water's
    # 0, the land's 1 to 3 by a band of x, now and then any.
    phase = [rng.random() * 6.3 for _ in range(2)]
    land_share = rng.choice((0.3, 0.5, 0.7, 0.9))
    tiles, places, land = [], [], []
    for i in range(count):
        y = i // (width >> 1)
        x = 2 * (i % (width >> 1)) + (y & 1)
        data = Sparse(objects.TILE.size)
        objects.TILE.set(data, "vtable", vtable)
        high = ((x * phase[0] + y * phase[1]) % 6.3) / 6.3 < land_share if rng.random() < 0.9 else \
            rng.random() < 0.5
        kind = rng.choice(LAND) if high else rng.choice(WATER)
        objects.TILE.set(data, "flags", terrain_bits(kind, rng), 1)
        features = rng.getrandbits(32)
        for bit in FEATURE_BITS:
            features = features & ~bit | (bit if rng.random() < 0.15 else 0)
        objects.TILE.set(data, "flags", features, 2)
        landmass = 1 + x * 3 // width if high else 0
        objects.TILE.set(data, "landmass", landmass)
        data[TILE_RESOURCE:TILE_RESOURCE + 4] = ((-1 if rng.random() < 0.8 else rng.randrange(8)) & M32) \
            .to_bytes(4, "little")
        tiles.append(gen.place_big(lay, st, data))
        places.append((x, y))
        if high:
            land.append((x, y))
    array = gen.place(lay, st, b"".join(t.to_bytes(4, "little") for t in tiles))

    # The landmasses' records, as many as the map's landmasses mostly, else
    # more (of no tiles): the steps index their lists by a tile's landmass
    # unchecked.
    continents = 4 if rng.random() < 0.85 else rng.randrange(5, 8)
    records = Sparse(gen.CONTINENT_SIZE * 7)
    for k in range(7):
        records.pack_into("<ii", gen.CONTINENT_SIZE * k + gen.CONTINENT_IS_LAND, int(k > 0), rng.randrange(1, 30))
    continents_at = gen.place(lay, st, records)

    # The regions' words, with room around them.
    per_landmass = b"".join(
        (rng.randrange(6) if rng.random() < 0.8 else rng.getrandbits(16)).to_bytes(2, "little") for _ in range(8))
    landmass_regions = lay.place(len(per_landmass) + 2 * SLACK, 0) + SLACK
    st.write(landmass_regions, per_landmass)
    if rng.random() < 0.5:
        regions = [0xFFFF] * count
    else:
        regions = [rng.choice((0xFFFF, 0xFFFF, 0, 1, 2, 3)) for _ in range(count)]
    per_tile = b"".join(r.to_bytes(2, "little") for r in regions)
    tile_regions = lay.place(len(per_tile) + 2 * SLACK, 0) + SLACK
    st.write(tile_regions, per_tile)

    words = [rng.getrandbits(32) for _ in range(gen.MAP_SLOTS)]
    for slot, name in MAP_COPIED.items():
        words[slot // 4] = guests[f"copy:{name}"].entry
    for slot, name in MAP_GUESTS.items():
        words[slot // 4] = guests[name].entry
    own = gen.place(lay, st, b"".join(w.to_bytes(4, "little") for w in words))

    data = Sparse(gen.MAP_BYTES)
    data.pack_into("<I", 0, own)
    data.pack_into("<i", MAP_FINAL_AGE, age)
    data.pack_into("<i", MAP_FINAL_TEMPERATURE, temperature)
    data.pack_into("<i", MAP_FINAL_ARIDITY, aridity)
    data.pack_into("<II", MAP_LANDMASS_REGIONS, landmass_regions, tile_regions)
    data.pack_into("<H", gen.MAP_TILE_COUNT, count)
    data.pack_into("<I", gen.MAP_TILES, array)
    data.pack_into("<i", gen.MAP_HEIGHT, height)
    data.pack_into("<i", gen.MAP_WIDTH, width)
    data.pack_into("<I", gen.MAP_SEED, 0 if rng.random() < 0.05 else rng.getrandbits(32))
    data.pack_into("<I", gen.MAP_WRAP, wrap | rng.choice((0, 4)))
    data.pack_into("<I", gen.MAP_CONTINENTS, continents_at)
    data.pack_into("<ii", gen.MAP_LOW, 0, continents - 1)
    data.pack_into("<H", gen.MAP_COUNT, 0)
    # The steps' blocks of operator new are unchecked: the game would crash
    # where one failed.
    ctx["allocations-hold"] = True
    ctx["terrain"] = {"width": width, "height": height, "places": places, "land": land, "count": count,
                      "place": None}
    return gen.place(lay, st, data)


def coordinate(rng: random.Random, m: dict, base: str, edge: int | None) -> int:
    """terrain-x or terrain-y: of one place, the x's (picked with it)."""
    if base == "terrain-x" or m["place"] is None:
        if edge == 2 or (edge is None and rng.random() < 0.1):
            m["place"] = rng.choice([p for p in m["places"] if p[1] in (0, m["height"] - 1) or p[0] < 2 or
                                     p[0] >= m["width"] - 2])
        elif (edge == 0 or (edge is None and rng.random() < 0.85)) and m["land"]:
            m["place"] = rng.choice(m["land"])
        else:
            m["place"] = rng.choice(m["places"])
    return m["place"][0 if base == "terrain-x" else 1] & M32


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base == "terrain-map":
        return terrain_map(rng, lay, st, guests, edge, ctx)
    m = ctx.get("terrain")
    if m is None:
        raise RuntimeError(f"a {base} argument needs a terrain-map before it")
    if base in ("terrain-x", "terrain-y"):
        return coordinate(rng, m, base, edge)
    if base == "terrain-region":
        # The landmass's count of regions, a word that is never 0xffff where
        # it is passed (docs/re/map.md, map::make_regions).
        if edge is not None:
            return (0, 1, 3, 0xFFFE)[edge]
        return rng.randrange(4) if rng.random() < 0.85 else rng.randrange(0xFFFF)
    if base == "terrain-type":
        if edge is not None:
            return (0, 1, 2, 3, 8, 9)[edge]
        # Its only callers' (map::make_climate's steps).
        return rng.choice((0, 1, 2, 3, 8, 9))
    # terrain-visited
    n = m["count"]
    if edge is not None:
        data = bytes(n) if edge == 0 else bytes(rng.random() < 0.3 for _ in range(n))
    else:
        data = bytes(n) if rng.random() < 0.7 else bytes(rng.random() < 0.2 for _ in range(n))
    a = lay.place(n + 8, 0)
    st.write(a, data)
    return a
