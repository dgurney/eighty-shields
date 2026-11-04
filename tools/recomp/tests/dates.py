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
- history-book: the history book (history_book, as far as its 0x2760
  bytes reach its year), as the turn loop asks it the years since it was
  last shown: that year (0x2758), the start's or one of the game's; the
  time scale (timescale()) and the game's turn, up to the games' last
  (541; the turn kind's edge cases within it and that last one, and the
  turn of the year 0, which the years count as 1: the first scale's 110th
  from -4000);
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

from .harness import Sparse, game_place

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

KINDS = {"date": len(SCALES) * 3, "turn": len(TURN_EDGES), "fighter": 2, "history-book": len(TURN_EDGES) + 1}
# (history-book's edges: BOOK_TURN_EDGES, as many as TURN_EDGES, then the year 0.)
# The history book's size as far as the code reads it, its year, and the
# game's turn (game.h).
BOOK_SIZE, BOOK_YEAR, GAME_TURN = 0x2760, 0x2758, 0x54
# The turn whose year is 0 on the first scale from -4000, and the games'
# last turn (ranges.json: 541), which the book's turns stay within.
YEAR_0_TURN, TURN_MOST = 110, 541
BOOK_TURN_EDGES = [t for t in TURN_EDGES if t <= TURN_MOST] + [TURN_MOST]
# The Fighter's bytes and its fields (fighter.h).
FIGHTER_SIZE, FIGHTER_FLAGS, FIGHTER_DIRECTIONS, FIGHTER_TILES = 0x24, 0x08, 0x0C, 0x14
# neighbor_offset's directions (1 to 8) and their opposites: the image's
# table path_opposite (0x006705e8), 0, 5, 6, 7, 8, 1, 2, 3, 4
# (overrides.toml).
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
        if "game_setup" in places:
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


# The list that unit_retreat (0x005bfb60) adds to: 0x2000 entries at
# 0x007b51c8, a free one 0, beside six arrays of as many from 0x0078f1c8 and
# a flag at 0x007bd1c8, the image's uninitialised data.
RETREAT_LIST, RETREAT_LIST_SIZE = 0x0078F1C8, 0x2E004

def fighter(rng: random.Random, fought: bool) -> bytes:
    """The fighter's bytes (the kind's): the start's zeros, or with `fought`
    the last battle's."""
    data = bytearray(FIGHTER_SIZE)
    if fought:
        d = rng.randrange(1, 9)
        data[FIGHTER_FLAGS:FIGHTER_FLAGS + 4] = bytes(rng.randrange(2) for _ in range(4))
        data[FIGHTER_DIRECTIONS:FIGHTER_DIRECTIONS + 8] = struct.pack("<ii", d, OPPOSITE[d])
        data[FIGHTER_TILES:FIGHTER_TILES + 16] = struct.pack("<4i", *(rng.randrange(20) for _ in range(4)))
    return bytes(data)


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS."""
    if base == "date":
        return date(rng, lay, st, places, edge)
    if base == "history-book":
        year_0 = edge == len(BOOK_TURN_EDGES)
        timescale(rng, st, places, 0 if year_0 else None)
        if year_0 and "game_setup_start_year" in places:
            w32(st, places["game_setup_start_year"], -4000)
        turn = YEAR_0_TURN if year_0 else BOOK_TURN_EDGES[edge] if edge is not None else rng.randrange(TURN_MOST + 1)
        w32(st, places["game"] + GAME_TURN, turn)
        data = Sparse(BOOK_SIZE)
        year = rng.choice((-4000, -4000, rng.randrange(-4000, 1000), rng.randrange(1000, 2051)))
        data.pack_into("<i", BOOK_YEAR, year)
        a = lay.place(BOOK_SIZE, 0)
        st.write(a, data)
        return a
    if base == "fighter":
        a = lay.place(FIGHTER_SIZE, 0)
        st.write(a, fighter(rng, (edge == 1) if edge is not None else rng.random() < 0.7))
        # The list that a defender's retreat adds to (unit_retreat), empty
        # as the loader leaves it.
        st.write_zeros(game_place(RETREAT_LIST), RETREAT_LIST_SIZE)
        return a
    return TURN_EDGES[edge] if edge is not None else rng.randrange(650)
