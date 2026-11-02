"""The game's dates and the time scale they are counted on, for the
overrides suite (gen_overrides.py; civ3/game/turn_loop.cpp, date_set_turn).
gen_overrides registers the kinds among its combined ones:

- date: a Date (civ3/include/civ3/game/game.h) as a city's founding or the
  game's has it: its unit (years, months or weeks), month (0 to 11), week
  (0 to 51) and year, the rest the driver's fill; and the GAME section's
  time scale it is counted on (timescale(): its seven parts' turns and
  their time units a turn, the start's year, month and week);
- turn: a turn of a game, 0 to the 600 that a time scale's parts sum to
  and some past them, with the parts' ends among the edge cases;
- fighter: the game's Fighter (civ3/include/civ3/game/fighter.h, its
  global), as the game's start leaves it (zeros, its .bss) or the last
  battle: no units (their objects are gone), its bools, an attack's
  direction and its opposite, and the two tiles.

The parts' turns are read at game_setup's address, their units at
auto_place_kings's in the loop and at game_setup_time_units' after it
(turn_loop.cpp), which the tester keeps apart, so each is written at each
place it is read."""

from __future__ import annotations

import random
import struct

from .harness import Sparse

M32 = 0xFFFFFFFF

# civ3/include/civ3/game/biq/game_rules.h: the parts' turns and units, and
# the date's fields (game.h's Date).
PARTS, PART_TURNS = 7, 0x44
DATE_SIZE, DATE_UNIT, DATE_MONTH, DATE_WEEK, DATE_YEAR = 0x70, 0x5C, 0x60, 0x64, 0x68
# Real games' time scales (their GAME sections'): the turns of each part and
# its years a turn, the last parts unused (0 turns).
SCALES = [((50, 100, 50, 50, 25, 0, 0), (50, 25, 20, 10, 5, 2, 1)),
          ((25, 50, 100, 150, 0, 0, 0), (40, 20, 10, 2, 1, 1, 1)),
          ((300, 0, 0, 0, 0, 0, 0), (1, 1, 1, 1, 1, 1, 1)),
          ((40, 30, 100, 0, 0, 0, 0), (30, 10, 1, 1, 1, 1, 1))]
TURN_EDGES = [0, 1, 49, 50, 51, 150, 299, 300, 600]

KINDS = {"date": len(SCALES) * 3, "turn": len(TURN_EDGES), "fighter": 2}
# The Fighter's bytes and its fields (fighter.h).
FIGHTER_SIZE, FIGHTER_FLAGS, FIGHTER_DIRECTIONS, FIGHTER_TILES = 0x24, 0x08, 0x0C, 0x14
# neighbor_offset's directions (1 to 8) and their opposites: the image's
# table path_opposite (Steam 0x0068d68c, GOG 0x006705e8), 0, 5, 6, 7, 8, 1,
# 2, 3, 4 in both releases (overrides.toml).
OPPOSITE = {1: 5, 2: 6, 3: 7, 4: 8, 5: 1, 6: 2, 7: 3, 8: 4}
FIRST = ()
GUESTS: dict[str, tuple] = {}


def w32(st, a: int, v: int):
    st.write(a, (v & M32).to_bytes(4, "little"))


def timescale(rng: random.Random, st, places: dict[str, int], edge: int | None = None):
    """The GAME section's time scale (the module's doc), one of SCALES, and
    the start: -4000 mostly, in its first month and week."""
    turns, units = SCALES[edge] if edge is not None else rng.choice(SCALES)
    for k in range(PARTS):
        w32(st, places["game_setup"] + PART_TURNS + 4 * k, turns[k])
        if "game_setup_auto_place_kings" in places:
            w32(st, places["game_setup_auto_place_kings"] + PART_TURNS + 4 * k, units[k])
        if "game_setup_time_units" in places:
            w32(st, places["game_setup_time_units"] + 4 * k, units[k])
    for name, v in (("game_setup_start_year", -4000 if rng.random() < 0.8 else rng.choice((324, 1941))),
                    ("game_setup_start_month", rng.choice((1, 1, 12))), ("game_setup_start_week", 1)):
        if name in places:
            w32(st, places[name], v)


def date(rng: random.Random, lay, st, places: dict[str, int], edge: int | None) -> int:
    """A Date (the module's doc): its address."""
    data = Sparse(DATE_SIZE)
    unit = edge % 3 if edge is not None else rng.choice((0, 0, 1, 2))
    data.pack_into("<iiii", DATE_UNIT, unit, rng.randrange(12), rng.randrange(52), rng.randrange(-4000, 2050))
    a = lay.place(DATE_SIZE, 0)
    st.write(a, data)
    timescale(rng, st, places, edge // 3 if edge is not None else None)
    return a


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS."""
    if base == "date":
        return date(rng, lay, st, places, edge)
    if base == "fighter":
        data = bytearray(FIGHTER_SIZE)
        if (edge == 1) if edge is not None else rng.random() < 0.7:
            d = rng.randrange(1, 9)
            data[FIGHTER_FLAGS:FIGHTER_FLAGS + 4] = bytes(rng.randrange(2) for _ in range(4))
            data[FIGHTER_DIRECTIONS:FIGHTER_DIRECTIONS + 8] = struct.pack("<ii", d, OPPOSITE[d])
            data[FIGHTER_TILES:FIGHTER_TILES + 16] = struct.pack("<4i", *(rng.randrange(20) for _ in range(4)))
        a = lay.place(FIGHTER_SIZE, 0)
        st.write(a, bytes(data))
        return a
    return TURN_EDGES[edge] if edge is not None else rng.randrange(650)
