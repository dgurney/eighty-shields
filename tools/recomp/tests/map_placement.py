"""What map generation places, and the map's checks of a site, for the
overrides suite (gen_overrides.py; civ3/game/map_placement.cpp,
docs/re/map.md, "What is placed"). gen_overrides registers the kinds among
its combined ones, whose edge cases combine:

- site-map: a map, small mostly (up to 40 tiles each one of its own, else of a pool),
  else wide enough that the camps' reaches grow (a pool of tiles), wrapping
  either way, both or neither, whose tiles' vtable holds copies of the
  game's methods that the steps and checks ask (is_water, the landmass, the
  resource, the overlays' huts and camps through gen_overrides'
  tile_overlays, the features' start location, the city, the building and
  its kinds, the territory and the unit) and guests for the terrain's type,
  whether it has a building and its owner, set_resource (logged) and
  set_flags (logged); and whose own vtable holds copies of its tile lookups
  (slots 0x30 and 0x34), the game's landmass lookups (0x84, 0x88), guests
  for the AI's value of a site (0x8, a small value), the progress dialog
  (0xc), the resources' and the huts' site checks (0x44, by the low byte of
  its fourth argument, and 0x48) and the scenario's records (0x8c,
  map_site_record), which gives the world's GOOD and TERR records, their
  addresses kept past the map's fields (SITE_RECORDS). The tiles' terrains
  are of the 14, water from 11, now and then a city, a building, a unit, a
  resource, a hut, a camp, a start location's bit or another's territory;
  the landmasses eight, of sizes around the thresholds the code compares
  with (20, 37, 75); the GOOD records one to eight, of each kind, the
  appearance ratio 0 now and then (drawn); the TERR records' resource bits
  and whether they allow cities; the map's civ_count and civ_distance
  small, its start locations none or a few of its tiles, its seed, and the
  barbarians none now and then; what is on the tiles is sparse now and
  then. In the edge states the size and wrapping go through SITE_EDGES,
  the last a wide map whose tiles are clear but for a hut, a camp and
  territory at the ends of the checks' reaches from its middle (RINGS).
- site-x, site-y: a place of the site-map's map: its first, last or middle
  row or column, else any;
- site-player: a player, mostly one of the first four, else -1 or any;
- site-multiplier, site-seed, site-slot, site-coastal: the steps' arguments:
  the seed's multiplier (1 from the generation), the start locations' seed
  offset (0 from the generation, a draw of 0xffff from a scenario's), the
  slot of the middle start (-1 or 1) and the count of coastal starts (the
  seafaring players', 0 to 31).

The kinds but the first need it first among the arguments (ecx)."""

from __future__ import annotations

import random

from . import map_generation as gen
from . import world as objects
from .harness import Sparse

M32 = 0xFFFFFFFF

# The map's fields (map.h): its vtable, the world's barbarians, tiles,
# resources' counts, size, civ_distance and civ_count, start locations,
# seed, wrapping and landmasses (the list's count by 0x230, else 0x228 -
# 0x224 + 1); and past them, the world's records for map_site_record: the
# GOOD and TERR records' counts and addresses.
MAP_BYTES = 0x234
MAP_BARBARIANS, MAP_TILE_COUNT, MAP_TILES, MAP_RESOURCE_COUNTS = 0x10, 0x40, 0x148, 0x14C
MAP_HEIGHT, MAP_CIV_DISTANCE, MAP_CIV_COUNT, MAP_WIDTH, MAP_STARTS = 0x154, 0x158, 0x15C, 0x168, 0x16C
MAP_SEED, MAP_WRAP, MAP_CONTINENTS, MAP_LOW, MAP_HIGH, MAP_COUNT = 0x1EC, 0x1F0, 0x214, 0x224, 0x228, 0x230
SITE_RECORDS = 0x240
CONTINENT_SIZE, CONTINENT_IS_LAND, CONTINENT_TILES = 0x28, 0x20, 0x24
# As many as the stub of the largest sea beside a tile gives
# (gen_overrides.OWNER: none or one of 0 to 7), which the start locations
# look up.
CONTINENTS = 8
CONTINENT_SIZES = (1, 5, 20, 21, 36, 37, 74, 75, 76, 200)
# The records (biq/resource.h, biq/terrain.h): a GOOD's type and appearance
# ratio; a TERR's resource bits and whether it allows cities.
GOOD_SIZE, GOOD_TYPE, GOOD_RATIO = 0x5C, 0x3C, 0x40
TERR_SIZE, TERR_BITS, TERR_ALLOW_CITIES = 0xF0, 0x08, 0x78
TERRAINS = 14
GOOD_TAG, TERR_TAG = int.from_bytes(b"GOOD", "little"), int.from_bytes(b"TERR", "little")
# The map's vtable's slots that the steps and checks call, and the guests or
# copies there (the copies by overrides.toml's names, COPIED).
MAP_SLOTS = 0x8C // 4 + 1
MAP_GUESTS = {0x08: "map_site_value", 0x0C: "thiscall0", 0x44: "map_resource_site_slot", 0x48: "map_hut_site_ok",
              0x84: "map_continent", 0x88: "map_continent_count", 0x8C: "map_site_record"}
MAP_COPIED = {0x30: "map_tile_xy", 0x34: "map_tile_unchecked"}
# A tile's slots: the copies of the game's methods (get_unit is dataio_size's
# code), and the guests.
TILE_COPIED = {0x8C: "tile_is_water", 0xB8: "tile_get_landmass", 0x9C: "tile_get_resource",
               0x3C: "tile_has_goody_hut", 0x1C: "tile_has_camp", 0x80: "tile_has_feature_19",
               0xAC: "tile_get_features", 0xB4: "tile_get_city", 0xBC: "tile_get_building",
               0x18: "tile_has_airfield", 0x84: "tile_has_radar", 0x4C: "tile_has_outpost",
               0x98: "tile_get_territory", 0xA0: "dataio_size"}
TILE_GUESTS = {0xA8: "tile_overlays", 0xC8: "tile_terrain_type", 0x68: "tile_has_building_guest",
               0x118: "tile_building_owner_guest", 0xEC: "thiscall1", 0xE0: "thiscall4"}
COPIED = tuple(MAP_COPIED.values()) + tuple(TILE_COPIED.values())
COPYING = ("site-map",)
# A tile's fields: its territory, resource, unit, city, building, landmass,
# overlays, terrain and features; the overlays' bits of a hut, a camp, an
# airfield, a radar tower and an outpost, and the features' of a start.
TILE_OVERLAYS, TILE_TERRAIN, TILE_FEATURES = 0x28, 0x2C, 0x30
HUT, CAMP, AIRFIELD, RADAR, OUTPOST = 1 << 5, 1 << 7, 1 << 29, 1 << 30, 1 << 31
FEATURE_START = 1 << 19
POOL = 16
# The edge maps: width, height and wrap flags; the last is wide enough
# that the camps' reaches are at their largest.
SITE_EDGES = [(16, 16, 1), (16, 16, 3), (18, 16, 0), (16, 18, 2), (20, 18, 1), (16, 20, 3), (196, 16, 1)]
# On that wide map, around its middle tile, which is clear land on a large
# landmass, the tiles are clear but at the last of the reaches the checks
# look at, west of it (neighbor_offset's last of a ring): a hut at the last
# of the 49 tiles around (n 48, 6 west), a camp at the last of the 169
# (n 168, 12 west), and territory at n 28 (4 east and 2 north), past the 25
# that a camp's territory reaches there.
RINGS_EDGE = len(SITE_EDGES) - 1
RINGS = {"hut": (-6, 0), "camp": (-12, 0), "territory": (4, -2)}

KINDS = {"site-map": len(SITE_EDGES), "site-x": 3, "site-y": 3, "site-player": 3, "site-multiplier": 3,
         "site-seed": 3, "site-slot": 4, "site-coastal": 4}
FIRST = ("site-map",)
GUESTS = {"site-map": tuple((g, None) for g in sorted(set(MAP_GUESTS.values()) | set(TILE_GUESTS.values())))}

# The guests that gen_overrides adds to its CALLBACKS: the AI's value of a
# site, small (-3 to 12) so that the start locations' sort, which runs
# through every value between the least and the greatest, ends soon; the
# resources' site check, whose fourth argument the callee reads as a byte;
# and the scenario's records, as the game's lookup gives them, from the
# map's SITE_RECORDS.
SITE_VALUE = ("and eax, 15", "sub eax, 3")
SITE_RECORD = ("mov eax, dword ptr [esp+8]", "cmp eax, -1", "jne 5f",
               f"cmp dword ptr [esp+4], {TERR_TAG:#x}", f"mov eax, dword ptr [ecx+{SITE_RECORDS + 8:#x}]", "je 6f",
               f"mov eax, dword ptr [ecx+{SITE_RECORDS:#x}]", "6:", "ret 12",
               "5:", "push edx", f"cmp dword ptr [esp+8], {TERR_TAG:#x}", "je 7f",
               f"imul eax, eax, {GOOD_SIZE:#x}", f"add eax, dword ptr [ecx+{SITE_RECORDS + 4:#x}]", "jmp 8f",
               "7:", f"imul eax, eax, {TERR_SIZE:#x}", f"add eax, dword ptr [ecx+{SITE_RECORDS + 12:#x}]",
               "8:", "mov edx, dword ptr [esp+16]", "mov dword ptr [edx], eax", "pop edx", "ret 12")


def w32(st, a: int, v: int):
    st.write32(a, v)


def place(lay, st, data: bytes | Sparse) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def site_tile(rng: random.Random, vtable: int, goods: int, share: float, clear: bool = False) -> Sparse:
    """A tile of the world (the module's doc), with what is on it at the
    map's `share`, or nothing (`clear`) but on land."""
    t = objects.TILE
    data = Sparse(t.size)

    def put(field: str, value: int, index: int = 0):
        t.set(data, field, value, index)
    put("vtable", vtable)
    some = lambda: not clear and rng.random() < share
    put("territory", rng.choice((1, 2, rng.getrandbits(8) | 1)) if some() else 0)
    put("resource", -1 if clear or rng.random() < 0.7 else rng.randrange(goods))
    put("unit", rng.randrange(8) if some() else -1)
    put("city", rng.randrange(8) if some() else -1)
    put("building", rng.randrange(8) if some() else -1)
    # Its victory point's id (unknown_22), mostly none, whose low bits the
    # world's building_owner answers.
    put("unknown_22", rng.randrange(4) if some() else -1)
    put("landmass", 0 if clear else rng.randrange(CONTINENTS))
    overlays = 0 if clear else rng.getrandbits(32) if rng.random() < share / 2 else \
        sum(b for b in (HUT, CAMP, AIRFIELD, RADAR, OUTPOST, 1, 4) if rng.random() < share)
    put("flags", overlays, 0)
    kind = rng.randrange(11) if clear or rng.random() < 0.65 else rng.randrange(11, TERRAINS)
    put("flags", rng.getrandbits(32) & ~0xFF00 | kind << 12 | (kind if kind < 4 or kind >= 11 else 2) << 8, 1)
    put("flags", rng.getrandbits(32) & ~FEATURE_START | (FEATURE_START if some() else 0), 2)
    return data


def site_map(rng: random.Random, lay, st, guests, edge: int | None, ctx: dict) -> int:
    """The world's map (the module's doc): its address."""
    if edge is not None:
        width, height, wrap = SITE_EDGES[edge]
    else:
        width, height, wrap = gen.map_side(rng, 20), gen.map_side(rng, 20), rng.randrange(4)
    count = (width >> 1) * height
    goods = rng.randrange(1, 9)
    rings = edge == RINGS_EDGE
    # What is on the tiles: sparse now and then, so that the checks' loops
    # run on.
    share = rng.choice((0.02, 0.1, 0.1))

    # The landmasses, of sizes around the thresholds.
    records = Sparse(CONTINENT_SIZE * CONTINENTS)
    for k in range(CONTINENTS):
        records.pack_into("<ii", CONTINENT_SIZE * k + CONTINENT_IS_LAND, rng.randrange(2),
                          200 if rings and k == 0 else rng.choice(CONTINENT_SIZES))
    continents = place(lay, st, records)

    # The GOOD records, of each kind, and the TERR records, whose resource
    # bits are a byte of their own each: before the tiles, which would leave
    # no room for the TERR records' 0xd20 bytes.
    good = Sparse(GOOD_SIZE * goods)
    for g in range(goods):
        ratio = 0 if rng.random() < 0.3 else rng.randrange(1, 160)
        good.pack_into("<II", GOOD_SIZE * g + GOOD_TYPE, rng.randrange(3) if rng.random() < 0.95 else rng.getrandbits(32),
                       ratio)
    goods_at = place(lay, st, good)
    terr = Sparse(TERR_SIZE * TERRAINS)
    for t in range(TERRAINS):
        bits = place(lay, st, bytes([rng.getrandbits(8) if rng.random() < 0.5 else 0]))
        terr.pack_into("<I", TERR_SIZE * t + TERR_BITS, bits)
        terr[TERR_SIZE * t + TERR_ALLOW_CITIES] = rng.choice((0, 1, 1, 1)) if t < 11 else rng.choice((0, 0, 1))
    terrains_at = place(lay, st, terr)

    # The tiles, each its own on a small map, else of a pool.
    words = [rng.getrandbits(32) for _ in range(objects.TILE_SLOTS)]
    for slot, name in TILE_COPIED.items():
        words[slot // 4] = guests[f"copy:{name}"].entry
    for slot, name in TILE_GUESTS.items():
        words[slot // 4] = guests[name].entry
    vtable = place(lay, st, b"".join(w.to_bytes(4, "little") for w in words))
    if rings:
        clear = place(lay, st, site_tile(rng, vtable, goods, share, clear=True))
        tiles = [clear] * count
        for what, (dx, dy) in RINGS.items():
            data = site_tile(rng, vtable, goods, share, clear=True)
            if what == "territory":
                objects.TILE.set(data, "territory", 1)
            else:
                objects.TILE.set(data, "flags", HUT if what == "hut" else CAMP, 0)
            tiles[(height // 2 + dy) * (width >> 1) + ((width // 2 + dx) >> 1)] = place(lay, st, data)
    elif count <= 40:
        tiles = [place(lay, st, site_tile(rng, vtable, goods, share)) for _ in range(count)]
    else:
        pool = [place(lay, st, site_tile(rng, vtable, goods, share)) for _ in range(POOL)]
        tiles = [rng.choice(pool) for _ in range(count)]
    array = place(lay, st, b"".join(t.to_bytes(4, "little") for t in tiles))

    words = [rng.getrandbits(32) for _ in range(MAP_SLOTS)]
    for slot, name in MAP_COPIED.items():
        words[slot // 4] = guests[f"copy:{name}"].entry
    for slot, name in MAP_GUESTS.items():
        words[slot // 4] = guests[name].entry
    own = place(lay, st, b"".join(w.to_bytes(4, "little") for w in words))

    data = Sparse(SITE_RECORDS + 0x10)
    data.pack_into("<I", 0, own)
    data.pack_into("<i", MAP_BARBARIANS, -1 if rng.random() < 0.15 else rng.randrange(4))
    data.pack_into("<H", MAP_TILE_COUNT, count)
    data.pack_into("<I", MAP_TILES, array)
    data.pack_into("<I", MAP_RESOURCE_COUNTS, lay.place(4 * goods, 0))
    data.pack_into("<i", MAP_HEIGHT, height)
    # (The new game's setup clamps it to 1..362, docs/re/players.md.)
    data.pack_into("<i", MAP_CIV_DISTANCE, rng.randrange(1, 12))
    # Its players, which the new game's setup clamps to 1 to 31.
    data.pack_into("<i", MAP_CIV_COUNT, rng.randrange(1, 9) if rng.random() < 0.95 else rng.randrange(1, 32))
    starts = [-1 if rng.random() < 0.6 else rng.randrange(count) for _ in range(32)]
    data.pack_into("<32i", MAP_STARTS, *starts)
    data.pack_into("<i", MAP_WIDTH, width)
    data.pack_into("<I", MAP_SEED, 0 if rng.random() < 0.1 else rng.getrandbits(32))
    data.pack_into("<I", MAP_WRAP, wrap | rng.choice((0, 4)))
    data.pack_into("<I", MAP_CONTINENTS, continents)
    # The landmasses' indices from 0 (map.h's unknown_224, 0 in every game)
    # to the last; the count, or where that is 0 the last less the first
    # plus one.
    data.pack_into("<ii", MAP_LOW, 0, CONTINENTS - 1)
    data.pack_into("<H", MAP_COUNT, CONTINENTS if rng.random() < 0.7 else 0)
    data.pack_into("<iIiI", SITE_RECORDS, goods, goods_at, TERRAINS, terrains_at)
    ctx["site"] = {"width": width, "height": height, "count": count}
    # The steps allocate their blocks unchecked, as the game does.
    ctx["allocations-hold"] = True
    return place(lay, st, data)


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base == "site-map":
        return site_map(rng, lay, st, guests, edge, ctx)
    if base == "site-player":
        return ([0, 1, M32][edge] if edge is not None else
                rng.randrange(4) if rng.random() < 0.85 else rng.choice((M32, rng.getrandbits(32))))
    if base == "site-multiplier":
        return [1, 0, 2][edge] if edge is not None else 1 if rng.random() < 0.7 else rng.getrandbits(32)
    if base == "site-seed":
        # 0 from the generation, random_int(0xffff) from a scenario's.
        return [0, 0xFFFE, 1][edge] if edge is not None else 0 if rng.random() < 0.5 else rng.randrange(0xFFFF)
    if base == "site-slot":
        # -1 (none) or 1, as the generation and a scenario pass.
        return [M32, 1, M32, 1][edge] if edge is not None else rng.choice((M32, 1))
    if base == "site-coastal":
        # The seafaring players' count (civ3/game/new_game.cpp), 0 to 31.
        return [0, 1, 2, 8][edge] if edge is not None else rng.randrange(5) if rng.random() < 0.9 else rng.randrange(32)
    # site-x, site-y
    m = ctx.get("site")
    if m is None:
        raise RuntimeError(f"a {base} argument needs a site-map before it")
    n = m["width"] if base == "site-x" else m["height"]
    if edge is not None:
        return [0, n - 1, n // 2][edge]
    return rng.randrange(n)
