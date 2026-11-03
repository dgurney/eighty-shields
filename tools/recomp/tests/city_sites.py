"""Open city sites beyond the movement world's existing cities."""

from __future__ import annotations

import struct

from . import city_turn, unit_queries, world


def prepare(rng, lay, st, places, ctx):
    from . import gen_overrides, unit_move

    m = ctx["world-map"]
    occupied = [struct.unpack("<HH", unit_move.read_bytes(st, city + 0x24, 4))
                for i, city in enumerate(ctx["city-query"]["cities"]) if i in ctx["city-query"]["listed"]]
    occupied += [(unit_queries.read32(st, unit + unit_queries.UNIT["x"]),
                  unit_queries.read32(st, unit + unit_queries.UNIT["y"])) for unit in ctx["query"]["ids"]]
    candidates = [(x, y) for y in range(m["height"]) for x in range(y & 1, m["width"], 2)
                  if all(abs(x - ox) > 4 or abs(y - oy) > 4 for ox, oy in occupied)]
    if not candidates:
        return None
    x, y = rng.choice(candidates)
    half = m["width"] // 2
    # Give an unoccupied candidate its own tiles: pooling a distant city's
    # tile throughout the map otherwise rejects it as too close to a city.
    for ty in range(max(y - 4, 0), min(y + 5, m["height"])):
        for tx in range(max(x - 4, 0), min(x + 5, m["width"])):
            if (tx + ty) & 1:
                continue
            data = world.world_tile(rng, m["vtable"])
            if tx == x and ty == y:
                flags = world.TILE.get(data, "flags", 1)
                world.TILE.set(data, "flags", flags & ~0xFF00 | 2 << 12 | 2 << 8, 1)
            goods = ctx["city-query"]["goods"]
            if goods and rng.random() < 0.3:
                world.TILE.set(data, "resource", rng.randrange(goods))
            tile = lay.place(len(data), 0)
            st.write(tile, data)
            index = half * ty + tx // 2
            m["tiles"][index] = tile
            st.write(m["array"] + 4 * index, struct.pack("<I", tile))
    # These open surroundings contain no units and do not wrap back into
    # occupied tiles. Both are ordinary scenario-map states.
    m["flags"] = 0
    ctx.setdefault("map-words", {})[gen_overrides.MAP_WRAP // 4] = 0
    st.write(city_turn.NO_OCCUPIERS, bytes([1, 0, 0, 0]))
    return x, y
