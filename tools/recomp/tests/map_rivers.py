"""Map generation's lakes and rivers for the overrides suite (gen_overrides.py;
civ3/game/map_rivers.cpp, docs/re/map.md, "The lakes and the rivers").
gen_overrides registers the kinds among its combined ones, whose edge cases
combine:

- river-map: a map for the lakes' and rivers' steps, as the terrain's step
  leaves it: up to 22 by 14 tiles, wrapping either way, both or neither,
  land of the land's terrains where a smooth random field is high and coast,
  sea or ocean elsewhere and on its first and last rows (where the game's
  land never is), a few rivers, the landmasses as the landmasses'
  search finds them (the water's by the four tiles that share an edge, the
  land's by the eight neighbours, the land's first and the largest first),
  a record of each, and their CONT records' sizes (now and then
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
  record lookup (0x8c). Allocations do not fail: the steps use their blocks
  unchecked. In the edge states the size and the wrapping go through
  MAP_EDGES;
- river-world: such a map for the whole steps, of 24 to 40 by 14 to 24
  tiles (in the BIG region), on which the rivers' share of the tiles comes
  to a few rivers for each landmass, as the game's maps have (WORLD_EDGES);
  the chokepoints' pass runs on it, whose parts of more than 25 tiles a
  small map lacks;
- river-x, river-y: a place on the map's grid of half tiles (the tile (x,
  y) at (2x, 2y)): mostly the middle of an edge (odd), three tiles or more
  from the map's edges, now and then a corner or a tile, its first, last or
  middle row or column among the edge cases;
- river-edge-x, river-edge-y: where a course starts in the game: the
  middle of an edge between two land tiles (its first, last or middle,
  else any), with the direction of the course along it, which
  river-direction then gives;
- river-corner-x, river-corner-y: where a fork starts in the game: the
  corner ahead of such an edge, of which one or more of the three edges on
  are land edges too, with the course's direction;
- river-direction: a direction of a river's course, 0 to 3;
- river-length, river-forks, river-turn, river-straight: a course's steps
  from its mouth (0 to 20, a course's to 21, around the thresholds of 4, 8
  and 20), its steps
  since its last fork (0 to 4), how far it has turned (-2 to 2) and its
  steps straight ahead (0 to 21, whose power of two divides an edge's
  appeal);
- river-divisor: an edge appeal's divisor: 0, 2 or a power of two, as the
  courses pass them;
- river-scores: three edges' appeals, each -1 (none) or up to some
  thousands, now and then equal, which a fork orders: -1 where the branch's
  edge is not a land edge or the course's turn rules it out, and one 0 or
  above (river-turn turns no further than leaves one);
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

from . import map_generation as gen
from .harness import BIG, NoRoom, Sparse
from . import world as objects

M32 = 0xFFFFFFFF

# The map's slots that the steps call, and the guests or copies there (the
# copies by overrides.toml's names, COPIED).
MAP_GUESTS = {0x60: "map_has_fresh_water_guest", 0x7C: "map_find_landmasses_slot", 0x84: "map_continent",
              0x88: "map_continent_count", 0x8C: "thiscall3"}
MAP_COPIED = {0x30: "map_tile_xy", 0x34: "map_tile_unchecked", 0x70: "map_neighbor_index"}
TILE_COPIED = {0x8C: "tile_is_water", 0xB8: "tile_get_landmass", 0x94: "tile_get_rivers", 0x60: "tile_has_river"}
TILE_GUESTS = {0xC8: "tile_terrain_type", 0xC4: "tile_base_terrain", 0x11C: "tile_terrain_rule", 0x78: "tile_is_landmark",
               0xF4: "tile_add_rivers", 0xD0: "tile_clear_rivers", 0x128: "tile_set_terrain", 0xE0: "thiscall4"}
COPIED = tuple(MAP_COPIED.values()) + tuple(TILE_COPIED.values())
COPYING = ("river-map", "river-world")
# The edge maps: width, height and wrap flags.
MAP_EDGES = [(16, 16, 1), (18, 16, 3), (16, 18, 0), (22, 16, 2), (16, 20, 1), (20, 16, 0)]
WORLD_EDGES = [(40, 24, 1), (32, 20, 3), (24, 16, 0), (36, 22, 2)]
# The land's terrains (desert to volcano) and the water's (coast to ocean).
LAND = (0, 1, 2, 2, 3, 4, 5, 5, 6, 6, 7, 8, 9, 10)
WATER = (11, 12, 13, 13)
# The steps of the eight neighbours (neighbor_offset 1 to 8) and of the four
# that share an edge.
EIGHT = ((1, -1), (2, 0), (1, 1), (0, 2), (-1, 1), (-2, 0), (-1, -1), (0, -2))
EDGE = ((1, -1), (1, 1), (-1, 1), (-1, -1))
# A course's steps on the grid of half tiles by its direction (map_rivers.cpp's
# step_x, step_y): the same four.
EDGE_STEPS = EDGE
# A tile's corners' neighbours (north, east, south, west) and the others.
CORNERS = ((0, -2), (2, 0), (0, 2), (-2, 0))
LENGTH_EDGES = [0, 3, 4, 7, 8, 20, 21]
FORK_EDGES = [0, 1, 2, 3]
TURN_EDGES = [-2, -1, 0, 1, 2]
STRAIGHT_EDGES = [0, 1, 2, 5, 21]
DIVISOR_EDGES = [0, 2, 4, 1 << 19]
RANK_EDGES = [1, 2, 3, 49]
# The limits of the courses' tests and the rivers' step
# (gen_overrides.LIMITS): a course of 20 edges, forking, weighs some 10^4
# tiles, each with six draws.
LIMITS = (0x8000000, 120)

KINDS = {"river-map": len(MAP_EDGES), "river-world": len(WORLD_EDGES), "river-x": 3, "river-y": 3, "river-direction": 4,
         "river-length": len(LENGTH_EDGES), "river-forks": len(FORK_EDGES), "river-turn": len(TURN_EDGES),
         "river-straight": len(STRAIGHT_EDGES), "river-divisor": len(DIVISOR_EDGES), "river-scores": 4,
         "river-tile-x": 3, "river-tile-y": 3, "river-edge-x": 3, "river-edge-y": 1, "river-corner-x": 3,
         "river-corner-y": 1, "river-rank": len(RANK_EDGES), "river-near-x": 3, "river-near-y": 3}
FIRST = ("river-map", "river-world")
_GUESTS = tuple((g, None) for g in sorted(set(MAP_GUESTS.values()) | set(TILE_GUESTS.values())))
GUESTS = {"river-map": _GUESTS, "river-world": _GUESTS}
# The kinds whose tiles take more than the data region (gen_overrides.WIDE_KINDS).
WIDE = ("river-map", "river-world")


def w32(st, a: int, v: int):
    st.write32(a, v)


def place(lay, st, data: bytes | Sparse) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def place_big(lay, st, data: bytes | Sparse) -> int:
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
        width, height, wrap = gen.map_side(rng, 40), gen.map_side(rng, 24), rng.randrange(4)
    else:
        width, height, wrap = gen.map_side(rng, 22), gen.map_side(rng, 20), rng.randrange(4)
    ctx["river"] = {"width": width, "height": height}
    # The steps use the blocks they allocate unchecked.
    ctx["allocations-hold"] = True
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
        # The game's land is off the first and last rows (its noise map's
        # low poles, docs/re/map.md, "The land's terrain").
        water[(x, y)] = True if y in (0, height - 1) else \
            gen_wave(x, y, phase) > share if rng.random() < 0.95 else rng.random() < 0.5
    courses, forks = river_places(width, height, water)
    if not forks:
        # A map without a fork's place: land on all but its first and last
        # rows, as a map of one landmass.
        for x, y in places:
            water[(x, y)] = y in (0, height - 1)
        courses, forks = river_places(width, height, water)
    ctx["river"].update(courses=courses, forks=forks)
    found, groups = landmasses(width, height, wrap, water)
    # The CONT records' sizes, now and then larger than the tiles' count.
    scale = rng.choice((1, 1, 1, 3, 8))

    # The tiles, one after another, which the data region has room for.
    size = objects.TILE.size
    tiles = Sparse(size * count)
    t = objects.TILE
    for i, (x, y) in enumerate(places):
        at = size * i
        t.set(tiles, "vtable", tile_vtable, at=at)
        kind = rng.choice(WATER) if water[(x, y)] else rng.choice(land)
        terrain = rng.getrandbits(32) & ~0xFF00 | kind << 12 | (kind if kind < 4 or kind >= 11 else 2) << 8
        t.set(tiles, "flags", terrain, 1, at)
        t.set(tiles, "flags", rng.getrandbits(32), 2, at)
        t.set(tiles, "rivers", 0 if rng.random() < 0.95 else rng.getrandbits(8), at=at)
        t.set(tiles, "landmass", found[(x, y)], at=at)
    first = place_big(lay, st, tiles)
    array = place(lay, st, b"".join((first + size * i).to_bytes(4, "little") for i in range(count)))

    # The steps index their lists by the tiles' landmasses unchecked: the
    # map has a record of each.
    n = len(groups)
    records = Sparse(gen.CONTINENT_SIZE * max(n, 1))
    for k in range(n):
        land, size = groups[k]
        records.pack_into("<ii", gen.CONTINENT_SIZE * k + gen.CONTINENT_IS_LAND, int(land), size * scale)
    # Now and then a landmass of the size at a share's threshold.
    if n and rng.random() < 0.3:
        records.pack_into("<i", gen.CONTINENT_SIZE * rng.randrange(n) + gen.CONTINENT_IS_LAND + 4,
                          rng.choice((36, 37, 74, 75)))
    continents = place(lay, st, records)

    own = vtable(rng, lay, st, guests, gen.MAP_SLOTS, MAP_COPIED, MAP_GUESTS)
    data = Sparse(gen.MAP_BYTES)
    data.pack_into("<I", 0, own)
    data.pack_into("<H", gen.MAP_TILE_COUNT, count)
    data.pack_into("<I", gen.MAP_TILES, array)
    data.pack_into("<i", gen.MAP_HEIGHT, height)
    data.pack_into("<i", gen.MAP_WIDTH, width)
    data.pack_into("<I", gen.MAP_SEED, 0 if rng.random() < 0.1 else rng.getrandbits(32))
    data.pack_into("<I", gen.MAP_WRAP, wrap | rng.choice((0, 4)))
    data.pack_into("<I", gen.MAP_CONTINENTS, continents)
    # The landmasses' count: the word at 0x230, or where it is 0 the last
    # index less the first plus one (map.h's continent_count).
    # From 0 (unknown_224, 0 in every game) to the last.
    data.pack_into("<ii", gen.MAP_LOW, 0, n - 1)
    data.pack_into("<H", gen.MAP_COUNT, n if rng.random() < 0.7 else 0)
    return place(lay, st, data)


def half(v: int) -> int:
    """v / 2 towards zero, as the original's `cdq; sub; sar`."""
    return -(-v // 2) if v < 0 else v // 2


def land_edge(water: dict, x: int, y: int, direction: int) -> bool:
    """Whether the tiles beside the middle of the edge (x, y) across a course
    of `direction` (map_rivers.cpp's beside, side ~direction & 1) are tiles
    of the map and land, as each edge of a course of the game's is: its
    start's, between two land tiles, and each branch's, whose appeal is -1
    otherwise."""
    side = ~direction & 1
    for d in (side, side + 2):
        sx, sy = EDGE_STEPS[d]
        t = (half(x + sx), half(y + sy))
        if water.get(t, True):
            return False
    return True


def river_places(width: int, height: int, water: dict) -> tuple[list, list]:
    """The places a course and a fork start at in the game: the middles of
    land edges with a direction along them ((x, y, direction)), and the
    corners ahead of them with the mask of the three branches (left, ahead,
    right) whose edges are land edges too, of those with one or more. The
    courses never wrap (the appeal tests the tiles against the map)."""
    courses, forks = [], []
    for y in range(1, 2 * height, 2):
        for x in range(1, 2 * width, 2):
            for d in range(4):
                if not land_edge(water, x, y, d):
                    continue
                courses.append((x, y, d))
                cx, cy = x + EDGE_STEPS[d][0], y + EDGE_STEPS[d][1]
                mask = 0
                for k, b in enumerate(((d + 3) % 4, d, (d + 1) % 4)):
                    if land_edge(water, cx + EDGE_STEPS[b][0], cy + EDGE_STEPS[b][1], b):
                        mask |= 1 << k
                if mask:
                    forks.append((cx, cy, d, mask))
    return courses, forks


def gen_wave(x: int, y: int, phase: list[float]) -> float:
    """A smooth field of the tile's place, from -1 to 1."""
    return (math.sin(x * 0.7 + phase[0]) + math.sin(y * 0.9 + phase[1]) +
            math.sin((x + y) * 0.4 + phase[2]) + math.sin((x - y) * 0.5 + phase[3])) / 4


def scores(rng: random.Random, lay, st, edge: int | None, ctx: dict) -> int:
    """Three edges' appeals (the module's doc), placed: their address. As
    the course that calls the fork leaves them: -1 where the branch's edge
    is not a land edge, the left one where the course turned left twice
    and the right one where it turned right twice, and one of them 0 or
    above (else the course ends without a fork)."""
    if edge is not None:
        values = [[0, 0, 0], [100, 100, 100], [300, 280, -1], [5, 900, 40]][edge]
    else:
        pick = lambda: -1 if rng.random() < 0.3 else rng.randrange(0, 3000)
        values = [pick() for _ in range(3)]
        if rng.random() < 0.2:
            values[rng.randrange(3)] = values[rng.randrange(3)]
    mask = ctx.get("river-branches", 7)
    turn = ctx.get("river-turn", 0)
    if turn < -1:
        mask &= ~1
    if turn > 1:
        mask &= ~4
    if not mask:
        raise RuntimeError("a fork's place has no branch its turn allows")
    values = [v if mask >> k & 1 else -1 for k, v in enumerate(values)]
    if max(values) < 0:
        values[rng.choice([k for k in range(3) if mask >> k & 1])] = rng.randrange(0, 3000)
    return place(lay, st, b"".join((v & M32).to_bytes(4, "little") for v in values))


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base in ("river-map", "river-world"):
        return river_map(rng, lay, st, guests, edge, ctx, base == "river-world")
    if base == "river-scores":
        return scores(rng, lay, st, edge, ctx)
    pick = lambda edges, random_value: (edges[edge] if edge is not None else random_value) & M32
    if base == "river-direction":
        # A course's and a fork's along their edge (river-edge-x,
        # river-corner-x).
        if "river-way" in ctx:
            return ctx.pop("river-way")
        return edge if edge is not None else rng.randrange(4)
    if base == "river-length":
        # Up to 20 steps but for a course, which a fork passes one more:
        # one past 20 ends it at once (docs/re/map.md, river_course).
        top = 21 if ctx.get("function") == "map_river_course" else 20
        return min(pick(LENGTH_EDGES, rng.randrange(top + 1)), top)
    if base == "river-forks":
        return pick(FORK_EDGES, rng.randrange(5))
    if base == "river-turn":
        turn = TURN_EDGES[edge] if edge is not None else rng.randrange(-2, 3)
        # A fork's course has turned no further than leaves it a branch: a
        # course that turned left twice has no left one, and right likewise.
        mask = ctx.get("river-branches", 7)
        allowed = [t for t in TURN_EDGES if mask & ~(1 if t < -1 else 0) & ~(4 if t > 1 else 0)]
        if turn not in allowed:
            turn = rng.choice(allowed)
        ctx["river-turn"] = turn
        return turn & M32
    if base == "river-straight":
        return pick(STRAIGHT_EDGES, rng.randrange(8) if rng.random() < 0.9 else rng.randrange(8, 22))
    if base == "river-divisor":
        return pick(DIVISOR_EDGES, rng.choice((0, 0, 2, 2, 4, 8, 1 << rng.randrange(20))))
    if base == "river-rank":
        return pick(RANK_EDGES, rng.randrange(1, 50) if rng.random() < 0.7 else rng.randrange(1, 4))
    m = ctx.get("river")
    if m is None:
        raise RuntimeError(f"a {base} argument needs a river-map before it")
    if base in ("river-edge-x", "river-corner-x"):
        # A course's start, or a fork's: the first, last or middle of the
        # map's (river_places), else any.
        found = m["courses"] if base == "river-edge-x" else m["forks"]
        if not found:
            raise RuntimeError("a river map without a land edge")
        k = [0, len(found) - 1, len(found) // 2][edge] if edge is not None else rng.randrange(len(found))
        x, y, d = found[k][:3]
        ctx["river-way"], ctx["river-y"] = d, y
        if base == "river-corner-x":
            ctx["river-branches"] = found[k][3]
        return x
    if base in ("river-edge-y", "river-corner-y"):
        return ctx.pop("river-y")
    if base in ("river-x", "river-y"):
        n = 2 * (m["width"] if base == "river-x" else m["height"])
        if edge is not None:
            return [1, n - 3, n // 2 | 1][edge]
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
        return (ctx.get("river-tile-x", 0) + step[0]) % m["width"]
    # (A tile of the map, as the callers pass, wrapped where it wraps.)
    step = ctx.get("river-step", (0, 0))
    return (ctx.get("river-tile-y", 0) + step[1]) % m["height"]
