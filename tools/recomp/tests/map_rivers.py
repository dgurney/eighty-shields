"""Map generation's lakes and rivers for the overrides suite (gen_overrides.py;
civ3/game/map_rivers.cpp, docs/re/map.md, "The lakes and the rivers").
gen_overrides registers the kinds among its combined ones, whose edge cases
combine:

- river-map: a map for the lakes' and rivers' steps, as the terrain's step
  leaves it: up to 22 by 14 tiles, wrapping either way, both or neither,
  land of the land's terrains where a smooth random field is high and coast,
  sea or ocean elsewhere, a few rivers, the landmasses as the landmasses'
  search finds them (the water's by the four tiles that share an edge, the
  land's by the eight neighbours, the land's first and the largest first),
  now and then other ones, and their CONT records' sizes (now and then
  multiplied, or one at a threshold, so that the steps' shares of 37 and
  75 tiles come up on a small map). Each tile is one of its own (map.h's tiles), whose vtable
  holds copies of the game's methods that the steps ask (is_water,
  get_landmass, get_rivers, has_river) and guests for its terrain's type and
  base, its terrain_rule_70 (from the queue of results), its landmark bit,
  add_rivers and clear_rivers (which set and clear the bits of `rivers`),
  set_terrain_at and set_flags (the chokepoints' mark, logged); and the map's own vtable holds copies of its tile lookups
  (slots 0x30 and 0x34) and of map_neighbor_index (0x70), the game's
  landmass lookups (0x84, 0x88) and guests for has_fresh_water (0x60, from
  the queue of results, mostly no), the landmasses' search (0x7c) and the scenario's
  record lookup (0x8c). In the edge states the size and the wrapping go
  through MAP_EDGES;
- river-world: such a map for the whole steps, of 24 to 40 by 14 to 24
  tiles (in the BIG region), on which the rivers' share of the tiles comes
  to a few rivers for each landmass, as the game's maps have (WORLD_EDGES);
  the chokepoints' pass runs on it, whose parts of more than 25 tiles a
  small map lacks;
- river-x, river-y: a place on the map's grid of half tiles (the tile (x,
  y) at (2x, 2y)): mostly the middle of an edge (odd), three tiles or more
  from the map's edges, now and then a corner or a tile, its first, last or
  middle row or column among the edge cases, and a step off the map now and
  then;
- river-direction: a direction of a river's course, 0 to 3;
- river-length, river-forks, river-turn, river-straight: a course's steps
  from its mouth (0 to 22, around the thresholds of 4, 8 and 20), its steps
  since its last fork (0 to 4), how far it has turned (-2 to 2) and its
  steps straight ahead (0 to 21, whose power of two divides an edge's
  appeal);
- river-divisor: an edge appeal's divisor: 0, 2 or a power of two, as the
  courses pass them;
- river-scores: three edges' appeals, each -1 (none) or up to some
  thousands, now and then equal, which a fork orders;
- river-tile-x, river-tile-y, river-rank: a tile of the map (its callers
  test that it is on the map, and the lookup of one off it reads past the
  map's tiles), and the place around a tile it is (1 to 49, the first two
  weighing a tile's draws more);
- river-near-x, river-near-y: a tile around the river-tile one, mostly one
  of its corners' (north, east, south or west), now and then another
  neighbour, the tile itself or one further away.

The kinds but the first need it first among the arguments (ecx)."""

from __future__ import annotations

import math
import random
import struct

from . import map_generation as gen
from .harness import BIG, NoRoom
from . import world as objects

M32 = 0xFFFFFFFF

# The map's slots that the steps call, and the guests or copies there (the
# copies by overrides.toml's names, COPIED).
MAP_GUESTS = {0x60: "map_has_fresh_water_guest", 0x7C: "map_find_landmasses_slot", 0x84: "map_continent",
              0x88: "map_continent_count", 0x8C: "thiscall3"}
MAP_COPIED = {0x30: "map_tile_xy", 0x34: "map_tile_unchecked", 0x70: "map_neighbor_index"}
TILE_COPIED = {0x8C: "tile_is_water", 0xB8: "tile_get_landmass", 0x94: "tile_get_rivers", 0x60: "tile_has_river"}
TILE_GUESTS = {0xC8: "tile_terrain_type", 0xC4: "tile_base_terrain", 0x11C: "thiscall0", 0x78: "tile_is_landmark",
               0xF4: "tile_add_rivers", 0xD0: "tile_clear_rivers", 0x128: "tile_set_terrain", 0xE0: "thiscall4"}
COPIED = tuple(MAP_COPIED.values()) + tuple(TILE_COPIED.values())
COPYING = ("river-map", "river-world")
# The edge maps: width, height and wrap flags.
MAP_EDGES = [(8, 6, 1), (12, 8, 3), (16, 10, 0), (22, 14, 2), (6, 4, 1), (20, 12, 0)]
WORLD_EDGES = [(40, 24, 1), (32, 20, 3), (24, 16, 0), (36, 22, 2)]
# The land's terrains (desert to volcano) and the water's (coast to ocean).
LAND = (0, 1, 2, 2, 3, 4, 5, 5, 6, 6, 7, 8, 9, 10)
WATER = (11, 12, 13, 13)
# The steps of the eight neighbours (neighbor_offset 1 to 8) and of the four
# that share an edge.
EIGHT = ((1, -1), (2, 0), (1, 1), (0, 2), (-1, 1), (-2, 0), (-1, -1), (0, -2))
EDGE = ((1, -1), (1, 1), (-1, 1), (-1, -1))
# A tile's corners' neighbours (north, east, south, west) and the others.
CORNERS = ((0, -2), (2, 0), (0, 2), (-2, 0))
LENGTH_EDGES = [0, 3, 4, 7, 8, 20, 21]
FORK_EDGES = [0, 1, 2, 3]
TURN_EDGES = [-2, -1, 0, 1, 2]
STRAIGHT_EDGES = [0, 1, 2, 5, 21]
DIVISOR_EDGES = [0, 2, 4, 1 << 19]
RANK_EDGES = [1, 2, 3, 49, 0]
# The limits of the courses' tests and the rivers' step
# (gen_overrides.LIMITS): a course of 20 edges, forking, weighs some 10^4
# tiles, each with six draws.
LIMITS = (0x8000000, 120)

KINDS = {"river-map": len(MAP_EDGES), "river-world": len(WORLD_EDGES), "river-x": 3, "river-y": 3, "river-direction": 4,
         "river-length": len(LENGTH_EDGES), "river-forks": len(FORK_EDGES), "river-turn": len(TURN_EDGES),
         "river-straight": len(STRAIGHT_EDGES), "river-divisor": len(DIVISOR_EDGES), "river-scores": 4,
         "river-tile-x": 3, "river-tile-y": 3, "river-rank": len(RANK_EDGES), "river-near-x": 3, "river-near-y": 3}
FIRST = ("river-map", "river-world")
_GUESTS = tuple((g, None) for g in sorted(set(MAP_GUESTS.values()) | set(TILE_GUESTS.values())))
GUESTS = {"river-map": _GUESTS, "river-world": _GUESTS}
# The kinds whose tiles take more than the data region (gen_overrides.WIDE_KINDS).
WIDE = ("river-world",)


def w32(st, a: int, v: int):
    st.write(a, (v & M32).to_bytes(4, "little"))


def place(lay, st, data: bytes) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def place_big(lay, st, data: bytes) -> int:
    """`data` placed in the BIG region's room of a wide test (the Layout's
    wide_end), where a world's tiles fit."""
    a = lay.first_fit(BIG, lay.wide_end, len(data), 0)
    if a is None:
        raise NoRoom(f"no room in the BIG region for {len(data):#x} bytes")
    lay.used.append((a, a + len(data)))
    st.write(a, data)
    return a


def vtable(rng: random.Random, lay, st, guests, slots: int, copied: dict, guested: dict) -> int:
    words = [rng.getrandbits(32) for _ in range(slots)]
    for slot, name in copied.items():
        words[slot // 4] = guests[f"copy:{name}"].entry
    for slot, name in guested.items():
        words[slot // 4] = guests[name].entry
    return place(lay, st, b"".join(w.to_bytes(4, "little") for w in words))


def landmasses(width: int, height: int, wrap: int, water: dict) -> tuple[dict, list[tuple[bool, int]]]:
    """The landmasses as the landmasses' search finds them and sorts them:
    each tile's index of its landmass, and the landmasses' (land, size)."""
    def near(x: int, y: int, steps):
        for dx, dy in steps:
            nx, ny = x + dx, y + dy
            if wrap & 1:
                nx %= width
            if wrap & 2:
                ny %= height
            if 0 <= nx < width and 0 <= ny < height:
                yield nx, ny
    found: dict = {}
    groups = []
    for start in water:
        if start in found:
            continue
        kind = water[start]
        members = [start]
        found[start] = len(groups)
        for x, y in members:
            for q in near(x, y, EDGE if kind else EIGHT):
                if q in water and q not in found and water[q] == kind:
                    found[q] = len(groups)
                    members.append(q)
        groups.append((not kind, len(members)))
    order = sorted(range(len(groups)), key=lambda g: (not groups[g][0], -groups[g][1], g))
    renumber = {g: k for k, g in enumerate(order)}
    return {t: renumber[g] for t, g in found.items()}, [groups[g] for g in order]


def river_map(rng: random.Random, lay, st, guests, edge: int | None, ctx: dict, world: bool = False) -> int:
    """A map for the lakes' and rivers' steps (the module's doc), a larger
    one for a world: its address."""
    if edge is not None:
        width, height, wrap = (WORLD_EDGES if world else MAP_EDGES)[edge]
    elif world:
        width, height, wrap = rng.randrange(12, 21) * 2, rng.randrange(14, 25), rng.randrange(4)
    else:
        width, height, wrap = rng.randrange(3, 12) * 2, rng.randrange(4, 15), rng.randrange(4)
    ctx["river"] = {"width": width, "height": height}
    count = (width >> 1) * height
    tile_vtable = vtable(rng, lay, st, guests, objects.TILE_SLOTS, TILE_COPIED, TILE_GUESTS)

    # Land where a smooth random field is high, as the land's step leaves it.
    phase = [rng.random() * 6.3 for _ in range(4)]
    share = rng.choice((0.0, 0.2, 0.4, 0.6))
    # The land's terrains, now and then mostly the wet ones, which the
    # rivers' starts weigh more.
    land = LAND + (8, 9) * 6 if rng.random() < 0.3 else LAND
    places = []
    water = {}
    for i in range(count):
        y = i // (width >> 1)
        x = 2 * (i % (width >> 1)) + (y & 1)
        places.append((x, y))
        water[(x, y)] = gen_wave(x, y, phase) > share if rng.random() < 0.95 else rng.random() < 0.5
    found, groups = landmasses(width, height, wrap, water)
    # The CONT records' sizes, now and then larger than the tiles' count.
    scale = rng.choice((1, 1, 1, 3, 8))
    odd = rng.random() < 0.1

    # The tiles, one after another, which the data region has room for.
    tiles = bytearray()
    for x, y in places:
        data = objects.random_object(rng, objects.TILE)
        objects.TILE.set(data, "vtable", tile_vtable)
        kind = rng.choice(WATER) if water[(x, y)] else rng.choice(land)
        terrain = rng.getrandbits(32) & ~0xFF00 | kind << 12 | (kind if kind < 4 or kind >= 11 else 2) << 8
        objects.TILE.set(data, "flags", terrain, 1)
        objects.TILE.set(data, "flags", rng.getrandbits(32), 2)
        objects.TILE.set(data, "rivers", 0 if rng.random() < 0.95 else rng.getrandbits(8))
        objects.TILE.set(data, "landmass", rng.choice((-1, 0, 1, 2, rng.getrandbits(16))) if odd and
                         rng.random() < 0.2 else found[(x, y)])
        tiles += data
    first = (place_big if world else place)(lay, st, bytes(tiles))
    size = objects.TILE.size
    array = place(lay, st, b"".join((first + size * i).to_bytes(4, "little") for i in range(count)))

    n = min(len(groups), 40)
    records = bytearray(rng.randbytes(gen.CONTINENT_SIZE * max(n, 1)))
    for k in range(n):
        land, size = groups[k]
        struct.pack_into("<ii", records, gen.CONTINENT_SIZE * k + gen.CONTINENT_IS_LAND, int(land), size * scale)
    # Now and then a landmass of the size at a share's threshold.
    if n and rng.random() < 0.3:
        struct.pack_into("<i", records, gen.CONTINENT_SIZE * rng.randrange(n) + gen.CONTINENT_IS_LAND + 4,
                         rng.choice((36, 37, 74, 75)))
    continents = place(lay, st, bytes(records))

    own = vtable(rng, lay, st, guests, gen.MAP_SLOTS, MAP_COPIED, MAP_GUESTS)
    data = bytearray(rng.randbytes(gen.MAP_BYTES))
    struct.pack_into("<I", data, 0, own)
    struct.pack_into("<H", data, gen.MAP_TILE_COUNT, count)
    struct.pack_into("<I", data, gen.MAP_TILES, array)
    struct.pack_into("<i", data, gen.MAP_HEIGHT, height)
    struct.pack_into("<i", data, gen.MAP_WIDTH, width)
    struct.pack_into("<I", data, gen.MAP_SEED, 0 if rng.random() < 0.1 else rng.getrandbits(32))
    struct.pack_into("<I", data, gen.MAP_WRAP, wrap | rng.choice((0, 4)))
    struct.pack_into("<I", data, gen.MAP_CONTINENTS, continents)
    # The landmasses' count: the word at 0x230, or where it is 0 the last
    # index less the first plus one (map.h's continent_count).
    if rng.random() < 0.7:
        struct.pack_into("<ii", data, gen.MAP_LOW, rng.getrandbits(31), rng.getrandbits(31))
        struct.pack_into("<H", data, gen.MAP_COUNT, n)
    else:
        low = rng.randrange(3)
        struct.pack_into("<ii", data, gen.MAP_LOW, low, low + n - 1)
        struct.pack_into("<H", data, gen.MAP_COUNT, 0)
    return place(lay, st, bytes(data))


def gen_wave(x: int, y: int, phase: list[float]) -> float:
    """A smooth field of the tile's place, from -1 to 1."""
    return (math.sin(x * 0.7 + phase[0]) + math.sin(y * 0.9 + phase[1]) +
            math.sin((x + y) * 0.4 + phase[2]) + math.sin((x - y) * 0.5 + phase[3])) / 4


def scores(rng: random.Random, lay, st, edge: int | None) -> int:
    """Three edges' appeals (the module's doc), placed: their address."""
    if edge is not None:
        values = [[-1, -1, -1], [100, 100, 100], [300, 280, -1], [5, 900, 40]][edge]
    else:
        pick = lambda: -1 if rng.random() < 0.3 else rng.randrange(0, 3000)
        values = [pick() for _ in range(3)]
        if rng.random() < 0.2:
            values[rng.randrange(3)] = values[rng.randrange(3)]
    return place(lay, st, b"".join((v & M32).to_bytes(4, "little") for v in values))


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base in ("river-map", "river-world"):
        return river_map(rng, lay, st, guests, edge, ctx, base == "river-world")
    if base == "river-scores":
        return scores(rng, lay, st, edge)
    pick = lambda edges, random_value: (edges[edge] if edge is not None else random_value) & M32
    if base == "river-direction":
        return edge if edge is not None else rng.randrange(4)
    if base == "river-length":
        return pick(LENGTH_EDGES, rng.randrange(23))
    if base == "river-forks":
        return pick(FORK_EDGES, rng.randrange(5))
    if base == "river-turn":
        return pick(TURN_EDGES, rng.randrange(-2, 3))
    if base == "river-straight":
        return pick(STRAIGHT_EDGES, rng.randrange(8) if rng.random() < 0.9 else rng.randrange(8, 22))
    if base == "river-divisor":
        return pick(DIVISOR_EDGES, rng.choice((0, 0, 2, 2, 4, 8, 1 << rng.randrange(20))))
    if base == "river-rank":
        return pick(RANK_EDGES, rng.randrange(1, 50) if rng.random() < 0.7 else rng.randrange(1, 4))
    m = ctx.get("river")
    if m is None:
        raise RuntimeError(f"a {base} argument needs a river-map before it")
    if base in ("river-x", "river-y"):
        n = 2 * (m["width"] if base == "river-x" else m["height"])
        if edge is not None:
            return [1, n - 3, n // 2 | 1][edge]
        if rng.random() < 0.05:
            return rng.choice((-1, -2, n, n + 1)) & M32
        # Mostly three tiles or more from the map's edges, where a course
        # has room to go on.
        v = rng.randrange(6, n - 7) if n > 14 and rng.random() < 0.7 else rng.randrange(n - 1)
        return v | 1 if rng.random() < 0.8 else v
    if base in ("river-tile-x", "river-tile-y"):
        n = m["width"] if base == "river-tile-x" else m["height"]
        v = [0, n - 1, n // 2][edge] if edge is not None else rng.randrange(n)
        ctx[base] = v
        return v & M32
    # river-near-x, river-near-y: by the step drawn for the x.
    if base == "river-near-x":
        if edge is not None:
            step = CORNERS[edge]
        else:
            r = rng.random()
            step = rng.choice(CORNERS) if r < 0.8 else rng.choice(EIGHT) if r < 0.9 else \
                rng.choice(((0, 0), (4, 0), (0, -4)))
        ctx["river-step"] = step
        return (ctx.get("river-tile-x", 0) + step[0]) & M32
    step = ctx.get("river-step", (0, 0))
    return (ctx.get("river-tile-y", 0) + step[1]) & M32
