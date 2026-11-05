"""The units' queries for the overrides suite (gen_overrides.py;
civ3/game/unit_queries.cpp, docs/re/units.md, "The queries"). gen_overrides
registers the kinds among its combined ones, whose edge cases combine:

- query-unit: the address of a unit of a world, which the kind writes to
  the named globals the queries read: the scenario's unit types (a few, with
  the abilities the queries test: the army's, radar, invisible and detects
  the invisible, and their movement, class, strengths, hit point bonus and
  road terrains), its experience levels, the RULE's move points of a move,
  the unit list and the tiles' units, whose stacks the tiles of the
  map-world (a global the entry sets too) start, the first four players'
  race, government, contacts and small wonders, the scenario's
  civilizations, whose has_trait is the callback thiscall1 (their vtables,
  which is all of them the code reads, among the other objects), the GAME
  object's alliances, and a few wonders that count for a ship's moves, with
  their cities (wonders()). The unit is mostly on the map, and its tile's
  stack holds it and the units of its army, of one type or several, or of a
  container that is no army or none (UNIT_WORLDS); its units are now and
  then armies of their own, and an army's top defender is mostly one of
  them. The other units are on the tiles around it;
- query-unit-type, query-owner: one of the world's unit types, mostly made
  a sea unit's, and an owner:
  one of the first four players mostly, -1 and 31 now and then, as the
  game passes (and the unit's own, or one of its world's, for a query-unit);
  query-mover, the same but one of the first four or -1 (the players the
  world sets up, whose race and wonders a type's moves read);
- query-ability: an ability, mostly one the queries test, and now and then
  one from 32 on, a negative one or any;
- query-terrain: a terrain of the 14 (-1 now and then where real games'
  callers pass it);
- query-x, query-y: a place around the unit: mostly within 3 of it, now
  and then on the map's edges, always a tile of the map;
- query-game-setup, query-civ: a GAME object of its own, its playable
  civilizations and their alliances (none, a few, a negative count), and a
  civilization: mostly a playable one, else one it lacks or any;
  game-setup: the same object as the game's own (a global, in place),
  of a count and alliances (0 to 4) a scenario has;
- query-at-x, query-at-y: a world as a query-unit's, which the first makes,
  and a place around its unit, as query-x and query-y but mostly the
  unit's own, for the queries of who holds a tile (civ3/game/occupancy.cpp);
- query-filter, query-filter-arg: a filter of the count of the units on a
  tile, mostly one of the 0x17 it has, and its arguments: a player, -1, a
  unit type, an ability, a strategy, a state or a container (small), an
  action (a word of UnitType's actions in the top 4 bits) or any; but the
  argument the filter takes as the player who sees the unit (FILTER_SEER)
  -1 or one of the 32;
- query-passenger: another unit of a query-unit's world, for the
  transports' (civ3/game/unit_moves.cpp): mostly one on its tile, else the
  unit itself or one around it;
- query-direction: neighbor_offset's index of a neighbouring tile, 1 to 8
  mostly, else 0 or one farther (always one of the eight in a battle's
  world);
- attack-direction: the direction of an attack, which a retreat takes
  (civ3/game/fight.cpp): 1 to 8, the attacker's to the defender's tile;
- query-step-x, query-step-y: a neighbour of the place of the query-x and
  query-y (or query-here-x and query-here-y) before them, mostly, else that
  place or one farther;
- query-pass-x, query-pass-y: as query-step-x and query-step-y, but mostly
  a neighbour next to a unit around that the zone of control would let
  attack (civ3/game/zone_of_control.cpp, past_a_unit), which the kind
  makes so: of the unit's class and another player's, with an attack
  against a weak defence, now and then the screen player's battle, and
  for a ship a city of the world there;
- query-here-x, query-here-y: as query-at-x and query-at-y, of a query-unit's
  world;
- query-near: another unit of a query-unit's world for the battle's odds,
  mostly one around it, else one on its tile or the unit itself;
- battle-rival: another unit of a battle-unit's world, mostly out of any
  army or transport and now and then of a faster type than the unit's (so
  that it may retreat), for a battle's candidate defender, else none or
  the unit itself;
- query-rival, query-strength: another unit of a query-unit's world for the
  choice of defender (civ3/game/combat.cpp), mostly one on its tile, else
  none or the unit itself, and a strength, mostly small so that two are often
  equal, now and then -1 or any.

In a third of the worlds the units on the unit's tile that are not in its
army are its owner's and of land unit types, and the types carry more: the
transports' worlds. The player at the screen is one of the first players.
In the zone of control's worlds (those of a query-pass-x), a battle's
(battle-unit, a query-unit's otherwise) and a retreat's (those of an
attack-direction) the units' damage is mostly
small, and their animations have the art and the byte that the zone of
control reads, and the fields that a battle writes. Every unit holds
what its constructors and init give the fields that the world does not
choose (world.unit_init): its byte at 0x244 0, no network game's
opponent, no player at 0x254. A battle's unit is on the map, its army
has a member at least, every world's tiles' chains of units are whole, as
the game keeps them, and only the types of a battle's armies are those of
armies. The AI's (and a founding's) unit is on the map, and at a road
rate of 1, where an army of none has no moves, a move's armies have units.

The worlds' scenario has terrains too (16, mostly passable), and their
units' types capacities and the abilities of moving and transport and those
the path search's movement cost asks about (path_search.py).

The kinds but the first of each pair need it first among the arguments
(ecx, or x)."""

from __future__ import annotations

import random
import struct

from .state import choice_bytes
from . import city_queries, harness, invariants, player_queries, world
from . import ranges

M32 = 0xFFFFFFFF
# The end of the data region's fixed slots (gen_overrides.harness.FIXED_SLOTS_END).

# The unit, as far as the queries read it (civ3/include/civ3/game/unit.h):
# its fields and its list item at 0x1c, and the rest random bytes; in the
# zone of control's worlds (zoc()) as far as its animation's byte at 0x111.
UNIT_SIZE, ZOC_UNIT_SIZE, UNIT_ITEM = 0x230, 0x390, 0x1C
TYPE_NAME = 0x08
UNIT_NAME, UNIT_NAME_SIZE = 0x74, 0x3C
# The game's size of a unit, which the moves' worlds have (full()), and
# the commands' (unit_commands.py), whose screen reads its animation.
FULL_UNIT_SIZE = 0x404
UNIT = {"id": 0x20, "x": 0x24, "y": 0x28, "owner": 0x34, "race": 0x38, "barbarian_tribe": 0x3C, "type": 0x40, "experience": 0x44, "status": 0x48,
        "damage": 0x4C, "moves_used": 0x50, "container": 0x60, "state": 0x64, "escortee": 0x1C4,
        "opponent": 0x248, "unknown_254": 0x254}
# Its animation's (civ3/include/civ3/engine/animation.h) that the zone of
# control reads: the art, whose 0x13c is a table of its kinds' animations
# (ART_KINDS of them), and a byte.
UNIT_ART, UNIT_ANIMATION_111 = 0x27C + 0xE4, 0x27C + 0x111
ART_SIZE, ART_ANIMATIONS, ART_KINDS = 0x140, 0x13C, 0x13
UNIT_1ED, UNIT_CAPTIVE_RACE, UNIT_22C, UNIT_244 = 0x1ED, 0x1EC, 0x22C, 0x244
UNIT_ESCORTERS = 0x220
# An army's id of its top defender.
UNIT_TOP_DEFENDER = 0x1D0
# A unit type (civ3/include/civ3/game/biq/unit_type.h) and its abilities.
TYPE_SIZE = 0x138
# The tile's word whose bits 12 to 15 are its terrain (the stub of its
# terrain_type, gen_overrides.CALLBACKS).
TILE_TERRAIN = 0x2C
TYPE = {"bombard_strength": 0x48, "rate_of_fire": 0x6C, "capacity": 0x50, "defence": 0x58, "attack": 0x60, "movement": 0x70, "abilities": 0x88, "unit_class": 0x9C,
        "hit_point_bonus": 0xA4, "more_abilities": 0x130, "shield_cost": 0x54, "zone_of_control": 0x04,
        "requires_support": 0xD0}
# Its words of which the moves' worlds change some bits (unit_move.py), and
# keep the others: its strategies and its special and worker actions.
# Its five words of actions (orders, special and worker actions, air
# missions and the mix), each of the bits an action's id gives its word.
TYPE_WORDS = (0x8C, 0xA8, 0xAC, 0xB0, 0xB4, 0xB8)
TYPE_WORD_BITS = {0x8C: ranges.bits("scenario.unit_types[]|ai_strategies")} | \
    {off: ranges.bits("scenario.unit_types[]|actions[]") for off in (0xA8, 0xAC, 0xB0, 0xB4, 0xB8)}
TYPE_UPGRADE_TO, TYPE_RESOURCES = 0x78, 0x7C
TYPE_REQUIRED_TECH, TYPE_AVAILABLE_TO, TYPE_BASE_TYPE = 0x74, 0x90, 0xA0
ALL_BUT_BARBARIANS = 0xFFFFFFFE
# The unit types every civilization can build from the start (unit_types),
# and the AI strategy of a defender (PRTO's ai_strategies bit 1).
STARTING, AI_DEFENCE = 2, 2
TYPE_IGNORES, TERRAINS = 0xC0, 14
ARMY, RADAR, INVISIBLE, DETECTS, HIDDEN = 0x12, 5, 7, 0x16, 0x11
# Those of the count's filters too: blitz, amphibious, 0xd and 0x1d.
FILTERED = (2, 6, 0x0D, 0x1D)
# And those of moving and transport: wheeled, foot units, carrying only
# aircraft, foot units or tactical missiles, and tactical missiles; and of
# the path search's movement cost: all terrain as roads and sinking at sea
# or in the ocean.
MOVING = (0, 1, 8, 0x0E, 0x17, 0x18)
PATH = (4, 0x0B, 0x0C)
# The scenario's terrains (TERR, 0xf0 bytes) as many as a tile's terrain
# type gives, and their impassable bytes.
TERR_SIZE, TERR_COUNT, TERR_IMPASSABLE = 0xF0, 16, 0x7A
# The scenario's count of them: the 14 terrains (map.h), the rest records
# past it that the tiles' nibbles can name.
TERRAINS = 14
# Their defence bonuses (biq/terrain.h's and its landmark's).
TERR_DEFENCE = (0x58, 0xA4)
TESTED = (ARMY, RADAR, INVISIBLE, DETECTS, HIDDEN)
# The abilities under which player_can_build_unit (0x0056a7c0) asks more
# than a unit type's tech, race and resources: a king's, an army's and
# 0x10's.
ALWAYS_EXCLUDED = (1 << 0x1D) | (1 << ARMY) | (1 << 0x10)
# The navy's abilities that the AI's production counts its rivals' ships by
# (ai_production.cpp, rivals_navy: 0x10, and 0x14 the armed ones).
NAVY = (0x10, 0x14)
# Why a unit has a network game's battle's fields (ranges.reached).
NETWORK_BATTLE = "a network game's battle's opponent, player and byte (civ3/game/fight.cpp, civ3/game/unit_move.cpp)"
# A battle fixture's stable preferences, used by the getter's test stub.
BATTLE_PREFS_MARK, BATTLE_PREFS_MAGIC = harness.DATA + 0x174, 0x50524546
# A great leader's ability (0x13), which its hurry and army ask
# (unit_commands.cpp, can_hurry_production).
LEADERS = (0x13,)
SEA = 1
# The bytes of the text labels' table that a battle reads, and that an
# attack's world reads (select_transport's label at 0x318).
BATTLE_LABELS, LABELS_REACH = 0xA8, 0x31C
# The RULE's defence bonuses that the odds and the bombards read.
DEFENCE_BONUSES = ("scenario_river_defence_bonus", "scenario_fortification_defence_bonus",
                   "scenario_fortress_defence_bonus", "scenario_citizen_defence_bonus",
                   "scenario_building_defence_bonus")
CITY_DEFENCE_BONUSES = ("scenario_citizen_defence_bonus", "scenario_building_defence_bonus")
# The experience levels (EXPR, 0x2c bytes): their names, hit points and
# retreat bonuses.
EXPR_SIZE, EXPR_NAME, EXPR_HP = 0x2C, 0x04, 0x24
EXPR_NAMES = (b"Conscript", b"Regular", b"Veteran", b"Elite")
LEVELS = 4
# The DIFF records: their size, barbarians' attack bonus, and the eight of
# the rules of Conquests (Chieftain to Sid), which a difficulty indexes.
DIFF_SIZE, DIFF_FREE_SUPPORT, DIFF_BARBARIAN, DIFFS = 0x7C, 0x5C, 0x64, 8
# A player's fields that the queries read (player.h), the scenario's
# civilizations (0x974 bytes, a vtable first), and how many of them the
# world has.
PLAYER_SIZE = 0x20E4
PLAYER_UNIT_COUNT, PLAYER_RELATIONS, PLAYER_WEARINESS, PLAYER_IN_PRODUCTION = 0x18C, 0x1B0, 0xCB0, 0x148
PLAYER_LUXURY_RATE, PLAYER_BY_STRATEGY, PLAYER_GOLDEN_AGE_END, PLAYER_MOBILIZED = 0x1A4, 0x108, 0x3C, 0xA4
GAME_RANDOM_STATE = 0x5C
PLAYER_RACE_FIELD, PLAYER_FLAGS = 0x20, 0x40
# The sea's terrain (map.h's Map::Terrain), on its own base.
SEA_TERRAIN = 12
PLAYER = {"id": 0x1C, "government": 0xA0, "unknown_15e8": 0x15E8}
MILITARY_MAP = 0x40
# The bits of a player's contact with another but for the contact that
# real games' players have together (their values: 0 to 65, of the seven
# bits), and the military map, which they have with the contact alone.
CONTACT_OTHERS = (0, 0, 2, 4, 8, 12, 14, 24, 28, 32)
PLAYER_HASH = 0x20D0
PLAYERS, CIVS, CIV_SIZE = 4, 3, 0x974
CITIES = 4
# A city's name (city.h).
CITY_NAME = 0x1E0
# The lists by id (unit_list) and of the tiles' units (tile_units).
LIST_SLOTS, LIST_LAST, NO_UNIT = 0x04, 0x10, 0x18
LIST_FREE_HEAD, LIST_FREE_COUNT, LIST_CAPACITY, SPARE_SLOTS = 0x08, 0x0C, 0x14, 8
UNIT_IDS = 16
TILE_UNIT, TILE_CITY = 0x0C, 0x1A
# The GAME object's playable civilizations, their alliances and count.
SETUP_CIVS, SETUP_ALLIANCES, SETUP_COUNT = 0x08, 0x0C, 0x10

# The edge states' worlds: whether the unit is an army, on the map, how
# many units are in it, of one type or not, and whether one of them is an
# army of its own; and the move points of a move (2 makes some armies'
# moves -1).
UNIT_WORLDS = [(False, True, 0, True, False, 3), (True, False, 2, True, False, 3), (True, True, 0, True, False, 3),
               (True, True, 1, True, False, 3), (True, True, 3, True, False, 3), (True, True, 3, False, False, 3),
               (True, True, 2, True, True, 3), (True, True, 1, True, False, 1)]
OWNER_EDGES, ABILITY_EDGES, TERRAIN_EDGES, PLACE_EDGES = 6, 8, 2, 6
# (A count past the 31 civilizations a file can hold, but never a negative
# one: set_playable_civ_count's arrays of a negative count are more than the
# game's memory, and the load ends.)
SETUP_COUNTS = (0, 1, 3, 32)
CIV_EDGES = 3
# The count's filters, the last of them past those it has, and their
# arguments' edge cases.
FILTERS = 0x17
# The filters the count's callers pass: 0 to 19 directly, 20 to 22 through
# the count at a unit's tile (0x005a6030), all of its 23.
CALLED_FILTERS = FILTERS
FILTER_ARGS = (M32, 1, 0x1D, 0x20000004)
# Which of its three arguments each filter takes as the player who sees the
# unit (civ3/game/occupancy.cpp's counted): 0, 1 or 2 for a, b or d.
FILTER_SEER = {0x00: 0, 0x01: 1, 0x02: 1, 0x03: 1, 0x04: 0, 0x05: 0, 0x06: 0, 0x07: 0, 0x08: 1, 0x09: 0,
               0x0A: 2, 0x0B: 2, 0x0C: 2, 0x0D: 1, 0x0E: 1, 0x0F: 1, 0x10: 1, 0x11: 0, 0x12: 0, 0x13: 0,
               0x14: 1, 0x15: 0, 0x16: 1}
KINDS = {"query-unit": len(UNIT_WORLDS), "query-bombarder": len(UNIT_WORLDS), "query-unit-type": 1, "query-owner": OWNER_EDGES, "query-mover": OWNER_EDGES,
         "query-ability": ABILITY_EDGES, "query-terrain": TERRAIN_EDGES, "query-x": PLACE_EDGES,
         "query-y": PLACE_EDGES, "query-game-setup": len(SETUP_COUNTS), "game-setup": len(SETUP_COUNTS),
         "query-civ": CIV_EDGES,
         "query-at-x": 2, "query-at-y": 2, "query-filter": CALLED_FILTERS,
         "query-filter-arg": len(FILTER_ARGS), "query-passenger": 3, "query-direction": 3, "query-step-x": 3,
         "query-step-y": 3, "query-here-x": 2, "query-here-y": 2, "query-rival": 3, "query-strength": 4,
         "query-near": 3, "attack-direction": 2, "query-pass-x": 1, "query-pass-y": 1, "battle-unit": len(UNIT_WORLDS),
         "battle-rival": 3}
# The neighbours of a tile (x + y is even on the map): the diagonal steps
# and the straight ones, two apart.
NEIGHBOURS = [(1, -1), (2, 0), (1, 1), (0, 2), (-1, 1), (-2, 0), (-1, -1), (0, -2)]
# The kinds that make a world, before those that take from it.
FIRST = ("query-unit", "query-bombarder", "battle-unit", "query-unit-type", "query-game-setup", "query-at-x")
# The callbacks the kinds' worlds use: the civilizations' has_trait.
GUESTS = {"query-unit": (("thiscall1", None),), "query-bombarder": (("thiscall1", None),), "battle-unit": (("thiscall1", None),),
          "query-unit-type": (("thiscall1", None),),
          "query-at-x": (("thiscall1", None),)}


def w32(st, a: int, v: int):
    st.write32(a, v)


def read32(st, a: int) -> int:
    """The dword at `a` as the state's last write of it leaves it."""
    return st.read_word32(a)


def place(lay, st, data: bytes) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


# The scenario's arrays' counts that a global names (the others by the
# record's offsets, ranges.static_field).
COUNT_GLOBALS = {"buildings": "scenario_building_count", "civilizations": "scenario_civilization_count",
                 "governments": "scenario_government_count", "terrains": "scenario_terrain_count",
                 "unit_types": "scenario_unit_type_count", "worker_jobs": "scenario_worker_job_count",
                 "techs": "scenario_tech_count"}


def scenario_array(st, places: dict[str, int], ctx: dict, name: str, address: int, n: int):
    """The scenario's array `name` (its global scenario_<name>) at
    `address`, and its count of `n` records, as the scenario always has
    one with its array (ranges.ARRAY_COUNTS)."""
    w32(st, places[f"scenario_{name}"], address)
    count = places.get(COUNT_GLOBALS.get(name, "")) or \
        ranges.static_field(ctx.get("record"), "scenario", ranges.ARRAY_COUNTS[f"scenario.{name}[]"][1])
    if count is not None:
        w32(st, count, n)


def place_strided(rng: random.Random, lay, st, words: list[int], stride: int, offset: int = 0,
                  base: str | None = None) -> int:
    """An array of records `stride` bytes apart of which the code reads only
    the first dword: the dwords, at places of their own; what lies between
    them is other objects'. Its address; `offset` is the dword's in its
    record (the caller's array is the address less it). `base` identifies
    the record to the range check when unused nominal bases coincide."""
    regions = [(harness.DATA, harness.DATA + harness.DATA_SIZE)]
    if getattr(lay, "wide_end", None):
        regions.append((harness.BIG, lay.wide_end))
    for lo, hi in regions:
        floor = harness.FIXED_SLOTS_END if lo == harness.DATA else 0x100
        a = lay.probe(lo + floor, hi - lo - 0x100 - stride * len(words) - floor, 0, stride, len(words), 4, rng=rng)
        if a is None:
            # A crowded region: the first place that fits, if any.
            a = lay.scan(lo + floor, hi - 0x100 - stride * len(words), 0x10, stride, len(words), 4)
            if a is None:
                continue
        break
    else:
        raise harness.NoRoom(f"no room in the data region for {len(words)} records {stride:#x} bytes apart")
    for i, v in enumerate(words):
        lay.used.append((a + stride * i, a + stride * i + 4))
        st.parts.append((a + stride * i, a + stride * i + 4, a + stride * i - offset))
        if base is not None:
            st.typed_parts[(base, a + stride * i - offset)] = [(a + stride * i, a + stride * i + 4)]
        w32(st, a + stride * i, v)
    return a


def place_records(rng: random.Random, lay, st, records: list[dict[int, bytes]], stride: int,
                  base: str | None = None) -> int:
    """An array of records `stride` bytes apart of which the code reads only
    the bytes each record's dict gives by their offsets (place_strided's
    way, for more than one dword): those at places of their own, the rest
    other objects'. The first record's address; `base` has place_strided's
    meaning."""
    regions = [(harness.DATA, harness.DATA + harness.DATA_SIZE)]
    if getattr(lay, "wide_end", None):
        regions.append((harness.BIG, lay.wide_end))
    spans = [(stride * i + off, stride * i + off + len(b)) for i, r in enumerate(records) for off, b in r.items()]
    low, high = min(lo for lo, _ in spans), max(hi for _, hi in spans)
    fits = lambda a: all(lay.free(a + s, a + e) for s, e in spans)
    for lo, hi in regions:
        for _ in range(1000):
            a = lo + rng.randrange(harness.FIXED_SLOTS_END - low, hi - lo - 0x100 - high) & ~3
            if fits(a):
                break
        else:
            # A crowded region: the first place that fits, if any.
            a = next((a for a in range(lo + harness.FIXED_SLOTS_END - low, hi - 0x100 - high, 0x10) if fits(a)), None)
            if a is None:
                continue
        break
    else:
        raise harness.NoRoom(f"no room in the data region for {len(records)} records {stride:#x} bytes apart")
    for s, e in spans:
        lay.used.append((a + s, a + e))
    st.parts += [(a + stride * i + off, a + stride * i + off + len(b), a + stride * i)
                 for i, r in enumerate(records) for off, b in r.items()]
    for i, r in enumerate(records):
        if base is not None:
            st.typed_parts[(base, a + stride * i)] = [(a + stride * i + off, a + stride * i + off + len(b))
                                                     for off, b in r.items()]
        for off, b in r.items():
            st.write(a + stride * i + off, b)
    return a


def few(rng: random.Random, bits: tuple[int, ...], share: float) -> int:
    """A mask of a few of `bits`."""
    return sum(1 << b for b in bits if rng.random() < share)


def unit_types(rng: random.Random, n: int) -> harness.Sparse:
    """n unit types of random bytes but for the fields the queries read,
    mostly small."""
    data = harness.Sparse(TYPE_SIZE * n)
    for i in range(n):
        at = TYPE_SIZE * i
        # A PRTO record's values, as the editor allows them: none negative,
        # and one of the three classes.
        values = {"bombard_strength": rng.randrange(3), "rate_of_fire": rng.randrange(4), "capacity": rng.choice((0, 0, 0, 1, 2, 4)),
                  "defence": rng.randrange(13), "attack": rng.randrange(13), "movement": rng.randrange(1, 5),
                  "unit_class": rng.choice((0, 0, SEA, SEA, 2)),
                  "shield_cost": rng.choice((10, 10, 20, 30, 40, 60, 100)), "zone_of_control": rng.choice((0, 1, 1)),
                  "requires_support": rng.choice((0, 1, 1, 1)),
                  "hit_point_bonus": rng.randrange(2), "abilities": few(rng, TESTED + FILTERED + MOVING + PATH + NAVY + LEADERS, 0.25),
                  # No PRTO field sets it: 0 everywhere (docs/re/bic.md).
                  "more_abilities": 0}
        for field, v in values.items():
            data.pack_into("<I", at + TYPE[field], v & M32)
        # Its name, which a unit without one of its own shows.
        data[at + TYPE_NAME:at + TYPE_NAME + 32] = (b"Unit type %d" % i).ljust(32, b"\0")
        # What it upgrades to, mostly none, else a later type (a chain that
        # ends), and the resources it needs, none: a type's are records'.
        data.pack_into("<i", at + TYPE_UPGRADE_TO, -1 if i == n - 1 or rng.random() < 0.7 else rng.randrange(i + 1, n))
        data.pack_into("<iii", at + TYPE_RESOURCES, -1, -1, -1)
        # The civilizations that can build it: every one but the barbarians
        # (RACE 0), as most PRTO records have it, or a few of them, as a
        # civilization's unique unit's; it needs no tech unless a world
        # gives it one (unit_move.found).
        data.pack_into("<I", at + TYPE_AVAILABLE_TO, ALL_BUT_BARBARIANS if rng.random() < 0.7 else rng.getrandbits(32) & ~1)
        data.pack_into("<i", at + TYPE_REQUIRED_TECH, -1)
        # Of the bits the game defines (data/limits.toml).
        for off in TYPE_WORDS:
            data.pack_into("<I", at + off, rng.getrandbits(32) & TYPE_WORD_BITS[off])
        for t in range(TERRAINS):
            data[at + TYPE_IGNORES + t] = rng.choice((0, 0, 0, 1))
        if i < STARTING:
            # Every real scenario has units that every civilization can
            # build from the start, of no tech, resource or upgrade, land
            # units of no special kind (docs/re/cities.md, "Units it can
            # build"): its Workers (the first type here) and a defender (the
            # second, of the AI's defence strategy, which the cheapest
            # defender looks for), so a city can always build both.
            data.pack_into("<I", at + TYPE["abilities"], data.unpack_from("<I", at + TYPE["abilities"])[0] & ~ALWAYS_EXCLUDED)
            data.pack_into("<i", at + TYPE["unit_class"], 0)
            data.pack_into("<I", at + TYPE_AVAILABLE_TO, ALL_BUT_BARBARIANS)
            data.pack_into("<i", at + TYPE_BASE_TYPE, -1)
            data.pack_into("<i", at + TYPE_UPGRADE_TO, -1)
            if i == 1:
                data.pack_into("<I", at + TYPE_WORDS[0], data.unpack_from("<I", at + TYPE_WORDS[0])[0] | AI_DEFENCE)
    return data


def race_of(rng: random.Random, k: int) -> int:
    """Player k's race: the barbarians' (RACE 0) for player 0 alone."""
    return 0 if k == 0 else rng.randrange(1, CIVS)


def owner(rng: random.Random) -> int:
    return rng.randrange(1, PLAYERS) if rng.random() < 0.85 else 0


def zoc(ctx: dict) -> bool:
    """Whether the world is the zone of control's, a battle's, a retreat's
    (attack-direction) or a move's, whose units have their animation's
    fields and mostly small damage."""
    return bool({"query-pass-x", "battle-unit", "attack-direction"} & set(ctx.get("unit-kinds", ()))) or \
        battle_world(ctx) or full(ctx)


# The kinds of unit_move.py whose worlds are a move's.
MOVE_WORLDS = {"move-game", "move-unit", "strike-unit", "attack-unit", "air-defence-unit", "move-owner", "move-map", "move-tile", "move-city", "move-colony", "move-airbase",
               "move-radar-tower", "move-outpost", "found-unit", "found-owner", "found-city", "capture-owner",
               "capture-loser", "capture-city", "capture-citizen", "flip-city", "leader-unit", "production-city"}


# The kinds of unit_move.py whose worlds are the founding's and the AI's.
FOUND_WORLDS = {"found-unit", "found-owner", "found-city", "air-defence-unit", "leader-unit", "production-city"}


def battle_world(ctx: dict) -> bool:
    """Whether the world is a battle's: a battle-unit's, or an attack's
    move (unit_move.py's attack-unit)."""
    return bool({"battle-unit", "attack-unit"} & set(ctx.get("unit-kinds", ())))


def full(ctx: dict) -> bool:
    """Whether the world is a move's, whose units are as large as the game's."""
    return bool(MOVE_WORLDS & set(ctx.get("unit-kinds", ())))


def unit_object(rng: random.Random, uid: int, x: int, y: int, owner_: int, ntypes: int, container: int,
                animated: bool = False, size: int | None = None) -> harness.Sparse:
    """A spawned unit (world.unit_init) with the fields the queries read
    chosen as the game's units have them: a type, a level, its army or
    transport, its flags of the attack this turn and the others the game
    sets (the record's), moves used in thirds, its orders (docs/re/units.md,
    the states up to 0x22) and whom it escorts."""
    data = harness.Sparse(size or (ZOC_UNIT_SIZE if animated else UNIT_SIZE))
    world.unit_init(data)
    if len(data) >= 0x38E:
        # The animation is idle until its art is loaded. Commands can reach
        # any unit in the list, not just the world's selected unit.
        data[0x38D] = 0
    values = {"id": uid, "x": x, "y": y, "owner": owner_, "type": rng.randrange(ntypes),
              "experience": rng.randrange(LEVELS), "container": container,
              # Its flag of an attack this turn now and then.
              "status": rng.choice(STATUSES) | rng.choice((0, 0, 0, 4)), "moves_used": rng.choice((0, 0, 1, 3, 6, 9)),
              "state": rng.choice((0, 1, 0x0F, rng.randrange(0x23))), "escortee": rng.randrange(-1, UNIT_IDS)}
    if animated:
        values["damage"] = rng.choice((0, 0, 0, 1, 2, 3))
        data[UNIT_ANIMATION_111] = rng.choice((0, 1, 1))
        # A network game's battle (fight.cpp): the byte that keeps a
        # defensive bombard and the battle from being fought here, the
        # unit's opponent, and the player whose move it is (unit_move.cpp),
        # now and then; make_world marks them reached.
        if rng.random() < 0.15:
            data[UNIT_244] = 1
        if rng.random() < 0.3:
            values["opponent"] = rng.randrange(UNIT_IDS)
        if rng.random() < 0.3:
            values["unknown_254"] = rng.randrange(PLAYERS)
    for field, v in values.items():
        data.pack_into("<I", UNIT[field], v & M32)
    # Its race, a civilization's, and its barbarian tribe (tribe()).
    data.pack_into("<i", UNIT["race"], rng.randrange(CIVS))
    data.pack_into("<i", UNIT["barbarian_tribe"], tribe(rng, owner_))
    # A captive's race now and then, a civilization's, -1 for none.
    data[UNIT_CAPTIVE_RACE] = 0xFF if rng.random() < 0.8 else rng.randrange(CIVS)
    # Its name of its own, mostly none (its type's is shown then), a
    # leader's or a renamed unit's now and then.
    name = b"" if rng.random() < 0.85 else rng.choice((b"Hannibal", b"Old Ironsides", b"1st Army"))
    data[UNIT_NAME:UNIT_NAME + UNIT_NAME_SIZE] = name.ljust(UNIT_NAME_SIZE, b"\0")
    return data


# The escorters' slots that a unit's constructor resets its vector to, each
# free (-1): docs/re/units.md, "The escorters".
ESCORTER_SLOTS = 10


def escorters(lay, st, unit: int):
    """A unit's escorters as its constructor leaves them: ten free slots."""
    first = place(lay, st, struct.pack("<i", -1) * ESCORTER_SLOTS)
    st.write(unit + UNIT_ESCORTERS, struct.pack("<III", first, first + 4 * ESCORTER_SLOTS,
                                                first + 4 * ESCORTER_SLOTS))


# The flags of a unit's status that the game sets (docs/re/units.md,
# "Fields", and the values of real games' units): bit 1, the air recon's
# bit 3, bits 4 to 6 and the sentry's 7 and 8, one at a time but for 1 and
# 6 together; bit 2, the attack this turn, is each state's own choice.
STATUSES = (0, 0, 0, 2, 8, 16, 32, 64, 128, 256, 66)


def tribe(rng: random.Random, owner_: int) -> int:
    """A unit's barbarian tribe: none but for the barbarians' (player 0),
    whose units have a tribe's race or 0x4b, which the game gives a
    barbarian spawned without one (unit.h)."""
    return -1 if owner_ else rng.choice((rng.randrange(CIVS), 0x4B))


def city_ids(rng: random.Random, n: int) -> bytes:
    """n ids of the world's cities, or of none now and then."""
    return b"".join((rng.randrange(CITIES) if rng.random() < 0.8 else rng.randrange(-1, 2 * CITIES)).to_bytes(
        4, "little", signed=True) for _ in range(max(n, 1)))


SMALL_WONDER_FLAGS = (0, 0, 1, 4, 5, 8, 16, 32, 64, 128, 256, 1025, 1026)


def wonders(rng: random.Random, lay, st, places: dict[str, int]) -> int:
    """The wonders that a unit type's move points count (the players'
    queries' count_wonders_with_flag, player_queries.py): a few buildings,
    great and small wonders mostly, whose flags are mostly the ships' moves
    and safe sea travel (path_search.py), none obsolete, the cities of the great ones and the city list, of
    cities mostly of the first players: as many buildings as a scenario has
    (city_queries.BUILDING_COUNTS), the others plain improvements. The
    buildings' count."""
    pq = player_queries
    n = rng.choice(city_queries.BUILDING_COUNTS)
    wonders = set(rng.sample(range(n), rng.randrange(1, 4) if rng.random() < 0.85 else 0))
    data = harness.Sparse(pq.BUILDING_SIZE * n)
    for i in range(n):
        at = pq.BUILDING_SIZE * i
        kind = rng.choice((pq.WONDER, pq.WONDER, pq.WONDER, pq.SMALL_WONDER, pq.WONDER | pq.SMALL_WONDER, 0)) \
            if i in wonders else 0
        values = {"required_government": M32 if rng.random() < 0.8 else rng.randrange(4), "obsolete_by": M32,
                  # Its other characteristics and its small wonder's flags
                  # as real games' buildings have them (bits 0 to 10, and
                  # one of the flags, two of them together).
                  "characteristics": rng.getrandbits(11) & ~(pq.WONDER | pq.SMALL_WONDER) | kind,
                  "wonder_flags": few(rng, (0, 3, 14), 0.6) if kind else 0,
                  "small_wonder_flags": rng.choice(SMALL_WONDER_FLAGS) if kind else 0}
        for field, v in values.items():
            data.pack_into("<I", at + pq.BUILDING[field], v & M32)
        # And the defences that a city's defence adds of its buildings: a
        # wonder's none mostly, now and then a wall's (the Great Wall).
        for field, v in (("bombard_defence", 0), ("defence_bonus", rng.choice((0, 0, 0, 100)))):
            data.pack_into("<I", at + city_queries.BUILDING[field], v)
        # Its air and naval power, which a city's defence against them adds,
        # mostly none.
        for field in ("air_power", "naval_power"):
            data.pack_into("<I", at + city_queries.BUILDING[field], rng.choice((0, 0, 0, 1, 2)))
        # What a city's building of it asks besides: no resources, and its
        # flags (bit 31 alone now and then, as the reader moves it).
        cq = city_queries
        data.pack_into("<ii", at + cq.BUILDING["required_resources"], -1, -1)
        data.pack_into("<I", at + cq.BUILDING["flags"],
                       few(rng, cq.FLAGS[:-1], 0.15) if rng.random() < 0.9 else 1 << 31)
    w32(st, places["scenario_building_count"], n)
    w32(st, places["scenario_buildings"], place(lay, st, data))
    w32(st, places["game"] + pq.GAME_WONDER_CITIES, place(lay, st, city_ids(rng, n)))
    items = []
    cq = city_queries
    for _ in range(CITIES):
        city = harness.Sparse(max(cq.CITY_IMPROVEMENTS_TOO + 32, CITY_NAME + 24))
        # A player's, now and then any of the 32.
        city[pq.CITY_OWNER] = rng.randrange(1, PLAYERS) if rng.random() < 0.9 else rng.randrange(32)
        # A few of the buildings built, which a city's defences ask of it,
        # and their copy, which the game sets with them (city.h).
        bits = bytearray(32)
        for b in range(n):
            if rng.random() < 0.15:
                bits[b >> 3] |= 1 << (b & 7)
        city[cq.CITY_IMPROVEMENTS:cq.CITY_IMPROVEMENTS + 32] = bits
        city[cq.CITY_IMPROVEMENTS_TOO:cq.CITY_IMPROVEMENTS_TOO + 32] = bits
        # And its name, which a message about it copies.
        name = b"City %d" % len(items)
        city[CITY_NAME:CITY_NAME + 24] = name.ljust(24, b"\0")
        items.append(place(lay, st, city) + pq.CITY_ITEM)
    w32(st, places["city_list"] + pq.CITY_LIST_SLOTS,
        place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)))
    w32(st, places["city_list"] + pq.CITY_LIST_LAST, CITIES - 1)
    return n


def player_ids(st, places: dict[str, int]):
    """Every player's id, its index, as the game's are: those of the
    players not in the game too, whose bits the code tests by it."""
    for k in range(32):
        w32(st, places["players"] + PLAYER_SIZE * k + PLAYER["id"], k)


def players(rng: random.Random, lay, st, places: dict[str, int], buildings: int):
    """The first players' fields that the queries read, where the game's
    players are (the tester's place of `players` and those after it): their
    race, government and small wonders' cities, and their contacts with
    each other."""
    player_ids(st, places)
    # Contact both ways (invariants.relations), the other bits each side's,
    # of the seven that the game sets (player.h's Contact, the values of
    # real games').
    contacts = invariants.contacts(rng, lambda: MILITARY_MAP if rng.random() < 0.25 else rng.choice(CONTACT_OTHERS),
                                   1 / 2)
    # The tables' vtable (player.h's PlayerHash: 7 slots), which nothing
    # the queries call reads.
    vtable = lay.place(0x1C, 0)
    invariants.toward(st, places["players"], invariants.PLAYER_CONTACT, contacts, range(PLAYERS))
    for k in range(PLAYERS):
        at = places["players"] + PLAYER_SIZE * k
        # Its luxury, science and tax rates, in tenths, together ten, at
        # their named globals too (some science in real games).
        lux = rng.choice((0, 0, 1, 2))
        sci = rng.randrange(1, 10 - lux + 1)
        for off, name, v in ((PLAYER_LUXURY_RATE, "players_luxury_rate", lux),
                             (PLAYER_LUXURY_RATE + 4, "players_science_rate", sci),
                             (PLAYER_LUXURY_RATE + 8, "players_tax_rate", 10 - lux - sci)):
            w32(st, at + off, v)
            if name in places:
                w32(st, places[name] + PLAYER_SIZE * k, v)
        # Its units by AI strategy and those in production (player.h's
        # units_by_strategy and unknown_148), few; and the turn its golden
        # age ends, mostly none (-1), at its named global too.
        for off in (PLAYER_BY_STRATEGY, PLAYER_IN_PRODUCTION):
            st.write(at + off, choice_bytes(rng, "<h", (0, 0, 0, 1, 2, 5), 32))
        golden = -1 if rng.random() < 0.8 else rng.randrange(20, 200)
        # Whether it is mobilized (player.h's 0xa4): not, as in most games.
        w32(st, at + PLAYER_MOBILIZED, 0)
        w32(st, at + PLAYER_GOLDEN_AGE_END, golden)
        if "players_golden_age_end" in places:
            w32(st, places["players_golden_age_end"] + PLAYER_SIZE * k, golden)
        # Its war weariness by other player (player.h's 0xcb0), mostly none:
        # the code that indexes the wars after it by a holder of none (-1)
        # reads the last one's top byte (unit_ai_bombard_value).
        st.write(at + PLAYER_WEARINESS, choice_bytes(rng, "<i", (0, 0, 0, 1, 3), 32))
        # Its counts by other player of each of the 19 kinds (player.h's
        # relations, units lost and destroyed among them, which a unit's
        # death adds to), small as a game's are.
        rows = choice_bytes(rng, "<i", (0, 0, 0, 1, 3, 12), 32 * 19)
        st.write(at + PLAYER_RELATIONS, rows)
        if "players_relations" in places:
            st.write(places["players_relations"] + PLAYER_SIZE * k, rows)
        w32(st, at + PLAYER["government"], rng.randrange(4))
        w32(st, at + PLAYER["unknown_15e8"], place(lay, st, city_ids(rng, buildings)))
        # Its flags (player.h's 0x40), of the nine bits real games' players
        # have, at its named global too.
        flags = rng.getrandbits(9) & 0x1FC
        w32(st, at + PLAYER_FLAGS, flags)
        if "players_flags" in places:
            w32(st, places["players_flags"] + PLAYER_SIZE * k, flags)
        # The code indexes these from the first player's, which the tester
        # keeps at places of their own (players_race, players_contact). The
        # barbarians' race (RACE 0) is player 0's alone, as in every game.
        w32(st, places["players_race"] + PLAYER_SIZE * k, race_of(rng, k))
        for o in range(PLAYERS):
            w32(st, places["players_contact"] + PLAYER_SIZE * k + 4 * o, contacts[k][o])
        # Its table of the improvements it has without building them (a
        # city's has_improvement asks it), empty, as a game's start leaves
        # it: the worlds of cities give theirs keys (city_queries.hash_table).
        table = struct.pack("<IIiiI", vtable, 0, 0, 0, city_queries.HASH_MASK)
        st.write(at + PLAYER_HASH, table)
        if "players_hash" in places:
            st.write(places["players_hash"] + PLAYER_SIZE * k, table)
    # No contact between the world's players and the others, nor among the
    # others, as a game keeps players that are not in it.
    for k in range(32):
        first = 0 if k >= PLAYERS else PLAYERS
        st.write(places["players_contact"] + PLAYER_SIZE * k + 4 * first, bytes(4 * (32 - first)))
    # And every other player's civilization (a player's race, its RACE
    # record), which the code looks up of any player it is given, and its
    # counts of the units it has lost and destroyed (the relations' kinds 5
    # and 17), which a unit's death adds to for whichever player its race
    # and killer are of; the original indexes those from the first
    # player's too (players_race, players_relations, places of their own).
    for k in range(PLAYERS, 32):
        race = race_of(rng, k)
        w32(st, places["players"] + PLAYER_SIZE * k + PLAYER_RACE_FIELD, race)
        w32(st, places["players_race"] + PLAYER_SIZE * k, race)
        for o in range(32):
            for kind in (5, 17):
                v = rng.choice((0, 0, 1, 3))
                w32(st, places["players"] + PLAYER_SIZE * k + PLAYER_RELATIONS + 4 * (19 * o + kind), v)
                if "players_relations" in places:
                    w32(st, places["players_relations"] + PLAYER_SIZE * k + 4 * (19 * o + kind), v)


def rules(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, rate: int | None = None) -> dict:
    """The rules and the players of a world: unit types, experience levels,
    the move points of a move, the defence bonuses, the civilizations, the
    GAME object's alliances and the players' queries' world."""
    if "unit-rules" in ctx:
        return ctx["unit-rules"]
    # The game's random state (game.h's 0x5c), which the battles and the
    # AI draw from: a seed's, never 0.
    w32(st, places["game"] + GAME_RANDOM_STATE, rng.randrange(1, 1 << 32))
    if ctx.get("function") == "fighter_fight":
        w32(st, BATTLE_PREFS_MARK, BATTLE_PREFS_MAGIC)
        w32(st, places["game"] + 0x20, rng.choice((0, 0x400, 0x1800400)))
    vtable = place(lay, st, guests["thiscall1"].entry.to_bytes(4, "little"))
    scenario_array(st, places, ctx, "civilizations", place_strided(rng, lay, st, [vtable] * CIVS, CIV_SIZE), CIVS)
    players(rng, lay, st, places, wonders(rng, lay, st, places))
    n = rng.randrange(2, 7)
    types = place(lay, st, unit_types(rng, n))
    w32(st, places["scenario_unit_types"], types)
    # Their count, which the units' types index (invariants.unit_record).
    w32(st, places["scenario_unit_type_count"], n)
    levels = harness.Sparse(EXPR_SIZE * LEVELS)
    for i in range(LEVELS):
        # Its name, the stock rules', which a unit's description shows; its
        # hit points, as real games' levels have them, 2 to 5, and its
        # retreat bonus.
        levels[EXPR_SIZE * i + EXPR_NAME:EXPR_SIZE * i + EXPR_HP] = EXPR_NAMES[i].ljust(32, b"\0")
        levels.pack_into("<ii", EXPR_SIZE * i + EXPR_HP, rng.randrange(2, 6), rng.choice((34, 50, 66)))
    scenario_array(st, places, ctx, "experience", place(lay, st, levels), LEVELS)
    if "scenario_difficulties" in places:
        diffs = harness.Sparse(DIFF_SIZE * DIFFS)
        for i in range(DIFFS):
            # Its free support beyond the government's, and per city, as the
            # stock rules' (more at the lower levels), and the barbarians'
            # attack bonus.
            diffs.pack_into("<iii", DIFF_SIZE * i + DIFF_FREE_SUPPORT, rng.choice((0, 2, 4, 6)),
                            rng.choice((0, 0, 1, 2)), rng.choice((0, 25, 50, 100)))
        scenario_array(st, places, ctx, "difficulties", place(lay, st, diffs), DIFFS)
    if "players_difficulty" in places:
        for k in range(PLAYERS):
            w32(st, places["players_difficulty"] + PLAYER_SIZE * k, rng.randrange(DIFFS))
    # The RULE's defence bonuses (a river's, a fortification's, a fortress's,
    # and a city's citizens' and buildings' against a bombard), which the
    # odds and the bombards add to a defence: as the editor allows them, none
    # negative.
    # A city's against a bombard the standard rules' 16 (docs/re/bic.md),
    # as real games' rules have it: a bombard's odds divide by the
    # bombarder's strength plus it, and a type may have no strength.
    for name in DEFENCE_BONUSES:
        if name in places:
            w32(st, places[name], 16 if name in CITY_DEFENCE_BONUSES else rng.choice((0, 25, 50, 100, 200)))
    # And the city levels' (town, city, metropolis), by their sizes.
    if "scenario_city_level_max_size" in places:
        for k, v in enumerate((rng.choice((4, 6, 8)), rng.choice((8, 12, 16)), 1000)):
            w32(st, places["scenario_city_level_max_size"] + 4 * k, v)
            w32(st, places["scenario_city_level_defence_bonus"] + 4 * k, rng.choice((0, 50, 100)))
    # The RULE's road movement rate, which the moves divide by: 1 at least.
    if rate is None:
        rate = rng.choice((3, 3, 3, 1, 2))
    w32(st, places["scenario_road_movement_rate"], rate)
    # The terrains' dwords that hold their impassable bytes, all the code
    # reads of them, the rest other objects'.
    impassable = lambda: rng.choice((0, 0, 0, 1))
    # Its bools (allow cities and colonies, impassable, impassable by
    # wheeled), as a TERR record has them.
    words = [rng.choice((0, 1, 1)) | rng.choice((0, 1, 1)) << 8 | impassable() << 16 | impassable() << 24
             for _ in range(TERR_COUNT)]
    if "text_labels" in places:
        # select_transport's label of a transport's room (the 0xc5th; the
        # 0xc6th after it holds it too), a text of its own.
        label = place(lay, st, rng.choice((b"room", b"", b"spaces left")) + b"\0")
        w32(st, places["text_labels"], place_strided(rng, lay, st, [label, label], 4, 0x314) - 0x314)
    if "screen_player" in places:
        w32(st, places["screen_player"], rng.randrange(PLAYERS))
    if "scenario_terrains" in places:
        # And their defence bonuses, a terrain's and its landmark's, which the
        # odds and the bombards add to a defence (as the editor allows them,
        # none negative); the bytes between are other objects'.
        # The worlds whose code weighs a defence: a battle's, a move's, the
        # zone of control's and a bombard's.
        if zoc(ctx) or "bombard-unit" in ctx.get("unit-kinds", ()):
            records = [{off: struct.pack("<i", rng.choice((0, 0, 10, 25, 50, 100))) for off in TERR_DEFENCE} |
                       {TERR_IMPASSABLE - 2: struct.pack("<I", w)} for w in words]
            scenario_array(st, places, ctx, "terrains",
                           place_records(rng, lay, st, records, TERR_SIZE, "scenario.terrains[]"), TERRAINS)
        else:
            scenario_array(st, places, ctx, "terrains",
                           place_strided(rng, lay, st, words, TERR_SIZE, TERR_IMPASSABLE - 2,
                                         "scenario.terrains[]") - TERR_IMPASSABLE + 2,
                           TERRAINS)
    # The GAME object's alliances, of the civilizations or others.
    count = rng.randrange(CIVS + 1)
    # The playable civilizations: RACE records but the barbarians' (0).
    civ_ids = [rng.randrange(1, CIVS) for _ in range(count)]
    alliances = [rng.choice((0, 0, 1, 2)) for _ in range(count)]
    setup = places["game_setup"]
    w32(st, setup + SETUP_CIVS, place(lay, st, b"".join(v.to_bytes(4, "little", signed=True) for v in civ_ids)
                                      or bytes(4)))
    w32(st, setup + SETUP_ALLIANCES, place(lay, st, b"".join(v.to_bytes(4, "little") for v in alliances)
                                           or bytes(4)))
    w32(st, setup + SETUP_COUNT, count)
    ctx["unit-rules"] = {"types": types, "n": n}
    return ctx["unit-rules"]


def capacity(used: int) -> int:
    """A list's capacity with `used` slots in use: the game's lists start
    with 100 slots and double (the values of real games' lists: 100 to
    1600), and one holds a slot more than its last at least."""
    n = 100
    while n <= used:
        n *= 2
    return n


def spare_slots(used: int) -> bytes:
    """The free room of a list's slots past the `used` in use, to its
    capacity (list_room's)."""
    return struct.pack("<iI", -1, 0) * (capacity(used) - used)


def list_room(st, at: int, used: int):
    """A list's capacity (capacity()), without a free list, as a list that
    only grew leaves it."""
    w32(st, at + LIST_FREE_HEAD, M32)
    w32(st, at + LIST_FREE_COUNT, 0)
    w32(st, at + LIST_CAPACITY, capacity(used))


def tile_of(m: dict, x: int, y: int) -> int:
    """The tile the map's lookup gives (x, y), as the original's index, or
    the dummy tile for one outside its tiles."""
    index = ((m["width"] >> 1) * y + ((x & 0xFFFF) >> 1)) & 0xFFFF
    return m["tiles"][index] if index < len(m["tiles"]) else m["dummy"]


def make_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None) -> int:
    """A unit's world (the module's doc), and the unit."""
    m = ctx.get("world-map")
    if m is None:
        raise RuntimeError("a query-unit needs a map-world for its map")
    if edge is not None:
        is_army, on_map, members, same, nested, rate = UNIT_WORLDS[edge]
    else:
        is_army, on_map, members, nested = rng.random() < 0.6, rng.random() < 0.9, rng.randrange(4), \
            rng.random() < 0.15
        same, rate = rng.random() < 0.6, None
    # A battle's army has a member at least on its own tile, which its
    # fighter finds by the tile's chain of units and divides its hit points
    # among: the game sends no empty army into a battle, nor a unit off the
    # map.
    battle = battle_world(ctx)
    if battle:
        members, on_map, nested = max(members, 1), True, False
        # The nearest city that a retreat asks for (find_nearest_city's
        # stub): none of a battle's world, whose cities have their owners
        # alone; a city's world gives one of its own.
        from . import city_turn
        w32(st, city_turn.NEAREST_CITY, 0)
    r = rules(rng, lay, st, places, guests, ctx, rate)
    # A move's army without units (on its tile) has the road rate less one
    # move points (max_move_points), none at a rate of 1, by which the moves
    # and the AI divide: such an army has a unit, on the map.
    if full(ctx) and is_army and read32(st, places["scenario_road_movement_rate"]) == 1:
        members, on_map = max(members, 1), True
    # The AI moves (and founds cities with) units on the map, whose places
    # its counts of the units there find. Strike orders also start on it.
    if FOUND_WORLDS & set(ctx.get("unit-kinds", ())) or "strike-order-unit" in ctx.get("unit-kinds", ()):
        on_map = True
    w, h = m["width"], m["height"]
    if on_map:
        ux, uy = rng.randrange(w), rng.randrange(h)
    else:
        # Off the map, as init leaves a unit (docs/re/units.md, x and y).
        ux, uy = -1, -1
    # The ids of the unit list's slots: the unit, its army's units, units
    # whose container is no army or none, and units around it.
    ids = rng.sample(range(UNIT_IDS), UNIT_IDS)
    uid, rest = ids[0], ids[1:]
    new = lambda i, x, y, container: unit_object(rng, i, x, y, owner(rng), r["n"], container, zoc(ctx),
                                                    FULL_UNIT_SIZE if full(ctx) or "command-unit" in ctx.get("unit-kinds", ())
                                                    else None)
    units = {uid: new(uid, ux, uy, -1 if rng.random() < 0.9 else rest[-1])}
    # A founder is a civilization's, never the barbarians' (player 0).
    if FOUND_WORLDS & set(ctx.get("unit-kinds", ())) and units[uid].unpack_from("<I", UNIT["owner"])[0] == 0:
        units[uid].pack_into("<I", UNIT["owner"], rng.randrange(1, PLAYERS))
    type_of = lambda i: units[i].unpack_from("<I", UNIT["type"])[0]
    stack, member_type, army_of = [uid], rng.randrange(r["n"]), {type_of(uid): is_army}
    for k in range(members):
        mid = rest.pop(0)
        units[mid] = new(mid, ux, uy, uid)
        if same:
            units[mid].pack_into("<I", UNIT["type"], member_type)
        stack.append(mid)
        if nested and k == 0:
            # An army in the army, with a unit of its own.
            army_of.setdefault(type_of(mid), True)
            sub = rest.pop(0)
            units[sub] = new(sub, ux, uy, mid)
            stack.append(sub)
    if is_army and members:
        # An army's top defender: mostly one of its units, as the battle
        # leaves it, else the random bytes'.
        top = [m for m in stack if units[m].unpack_from("<i", UNIT["container"])[0] == uid]
        if top and rng.random() < 0.8:
            units[uid].pack_into("<i", UNIT_TOP_DEFENDER, rng.choice(top))
    armies = {t for t, army in army_of.items() if army}
    transports = rng.random() < 0.35
    for _ in range(rng.randrange(4 if transports else 3)):
        other = rest.pop(0)
        units[other] = new(other, ux, uy, rng.choice((uid, -1, rng.randrange(-1, UNIT_IDS + 2))))
        if transports:
            units[other].pack_into("<I", UNIT["owner"], units[uid].unpack_from("<I", UNIT["owner"])[0])
            units[other].pack_into("<i", UNIT["container"], -1)
        stack.append(other)
    near = []
    defending_army = ctx.get("function") == "fighter_fight" and is_army and rng.random() < 0.4
    nearby = max(0, len(rest) - 3) if defending_army else len(rest)
    for _ in range(rng.randrange(nearby + 1)):
        other = rest.pop(0)
        # On the map, near the unit: a unit's place is a tile or none.
        nx, ny = ux + rng.randrange(-2, 3), uy + rng.randrange(-2, 3)
        nx, ny = min(max(nx, 0), w - 1), min(max(ny, 0), h - 1)
        units[other] = new(other, nx, ny, -1 if rng.random() < 0.9 else rng.randrange(UNIT_IDS))
        near.append(other)
    # A battle's attacker attacks a tile next to it with a unit of another
    # player's that may defend it, which the battle's direction points to.
    if battle:
        spots = [(ux + dx, uy + dy) for dx, dy in NEIGHBOURS if 0 <= ux + dx < w and 0 <= uy + dy < h]
        if defending_army:
            land = [(x, y) for x, y in spots if (read32(st, tile_of(m, x, y) + TILE_TERRAIN) >> 12 & 15) < 11]
            if land:
                spots = land
            else:
                defending_army = False
        if spots:
            other = rest.pop(0) if rest else near.pop()
            nx, ny = rng.choice(spots)
            units[other] = new(other, nx, ny, -1)
            attacker = units[uid].unpack_from("<I", UNIT["owner"])[0]
            units[other].pack_into("<I", UNIT["owner"], rng.choice([p for p in range(PLAYERS) if p != attacker]))
            units[other].pack_into("<i", UNIT["damage"], 0)
            if ctx.get("function") == "fighter_fight" and rng.random() < 0.7:
                # A network attack names the defending player before its
                # battle starts. Independent opponent fields instead make
                # most network cases return without fighting here.
                units[uid].pack_into("<i", UNIT["opponent"], -1)
                units[uid].pack_into("<I", UNIT["unknown_254"], units[other].unpack_from("<I", UNIT["owner"])[0])
                units[other].pack_into("<I", UNIT["unknown_254"], attacker)
            # Of a type that defends there: of the tile's class (a sea unit
            # on water, a land unit on land), with a defence.
            kinds = [t for t in range(r["n"]) if t != type_of(uid) and t not in armies]
            if defending_army:
                # A defending army needs its own members at the attacked
                # tile. The old battle worlds gave only the attacker an
                # army, leaving every defender-change path untested.
                units[other].pack_into("<I", UNIT["type"], type_of(uid))
                army_type = r["types"] + TYPE_SIZE * type_of(uid)
                w32(st, army_type + TYPE["unit_class"], 0)
                w32(st, army_type + TYPE["capacity"], max(members, 3))
                for _ in range(min(2, len(rest))):
                    member = rest.pop(0)
                    units[member] = new(member, nx, ny, other)
                    units[member].pack_into("<I", UNIT["owner"], units[other].unpack_from("<I", UNIT["owner"])[0])
                    if kinds:
                        units[member].pack_into("<I", UNIT["type"], rng.choice(kinds))
                    near.append(member)
            elif kinds:
                t = rng.choice(kinds)
                units[other].pack_into("<I", UNIT["type"], t)
                terrain = read32(st, tile_of(m, nx, ny) + TILE_TERRAIN) >> 12 & 15
                w32(st, r["types"] + TYPE_SIZE * t + TYPE["unit_class"], 1 if 11 <= terrain <= 13 else 0)
                w32(st, r["types"] + TYPE_SIZE * t + TYPE["defence"], rng.choice((1, 2, 3, 5)))
            near.append(other)
    if transports and r["n"] > 1:
        # The others are of a type of their own that carries units and has
        # none of the restrictions mostly, and the unit's carries none.
        own = type_of(uid)
        carrier = rng.choice([t for t in range(r["n"]) if t != own])
        restricted = (1 << ARMY | 1 << 8 | 1 << 0x0E | 1 << 0x18 | 1 << 0x17)
        for other in stack[members + 1:]:
            units[other].pack_into("<I", UNIT["type"], carrier)
        t = r["types"] + TYPE_SIZE * carrier
        w32(st, t + TYPE["capacity"], rng.choice((2, 4, 8)))
        w32(st, t + TYPE["abilities"], few(rng, MOVING, 0.15) & ~(restricted if rng.random() < 0.7 else 0))
        t = r["types"] + TYPE_SIZE * own
        w32(st, t + TYPE["unit_class"], 0 if rng.random() < 0.8 else rng.randrange(3))
        if not is_army:
            w32(st, t + TYPE["capacity"], 0)
        if "screen_player" in places and rng.random() < 0.6:
            w32(st, places["screen_player"], units[uid].unpack_from("<I", UNIT["owner"])[0])
    # No unit is in itself, nor in a unit that is in it: the game never makes
    # such a chain of containers, which the queries that see a unit as its
    # army does (is_visible_to) follow until the stack runs out.
    for i in sorted(units):
        seen, at = {i}, units[i].unpack_from("<i", UNIT["container"])[0]
        while at in units and at not in seen:
            seen.add(at)
            at = units[at].unpack_from("<i", UNIT["container"])[0]
        if at == i:
            units[i].pack_into("<i", UNIT["container"], -1)
    rng.shuffle(stack)
    # A move's world at a road rate of 1, where an army without units on its
    # tile has no move points (as above), has none, as a battle's (below).
    no_empty = battle or full(ctx) and read32(st, places["scenario_road_movement_rate"]) == 1
    if no_empty and not battle:
        others = [t for t in range(r["n"]) if t not in armies]
        held = {(d.unpack_from("<i", UNIT["container"])[0],) + d.unpack_from("<ii", UNIT["x"])
                for d in units.values()}
        for i, d in units.items():
            if type_of(i) in armies and (i,) + d.unpack_from("<ii", UNIT["x"]) not in held and others:
                d.pack_into("<I", UNIT["type"], rng.choice(others))
    if battle:
        others = [t for t in range(r["n"]) if t not in armies]
        in_army = lambda d: d.unpack_from("<i", UNIT["container"])[0] in units and \
            type_of(d.unpack_from("<i", UNIT["container"])[0]) in armies
        # In a battle's world no unit is in an army's unit, which the game's
        # armies, of land units that carry none, never hold: the army's
        # fighter counts what its units carry among its members, but fights
        # only them. Nor is an army's unit an army.
        held_by = {i for i, d in units.items() if in_army(d)}
        for i, d in units.items():
            if d.unpack_from("<i", UNIT["container"])[0] in held_by:
                d.pack_into("<i", UNIT["container"], -1)
            if i in held_by and type_of(i) in armies and others:
                d.pack_into("<I", UNIT["type"], rng.choice(others))
        # A unit of an army's type without units of its own on its tile,
        # where its fighter counts them, is of another type: the game sends
        # no empty army into a battle.
        held = {(d.unpack_from("<i", UNIT["container"])[0],) + d.unpack_from("<ii", UNIT["x"])
                for d in units.values()}
        for i, d in units.items():
            if type_of(i) in armies and (i,) + d.unpack_from("<ii", UNIT["x"]) not in held and others:
                d.pack_into("<I", UNIT["type"], rng.choice(others))
        # An army's units are land units with an attack, the only ones an
        # army takes, so that it has a unit to fight with, and with a defence
        # (the standard rules' all have one), without which its fighter finds
        # none of them to defend (prefer_defender wants a strength above 0).
        for d in units.values():
            if in_army(d):
                t = r["types"] + TYPE_SIZE * d.unpack_from("<I", UNIT["type"])[0]
                w32(st, t + TYPE["unit_class"], 0)
                for field in ("attack", "defence"):
                    w32(st, t + TYPE[field], max(read32(st, t + TYPE[field]), 1))
    # The army ability of the unit's type as the world wants it, and of an
    # army in it; the other types keep unit_types' random abilities, but in
    # a battle's world that of an army, whose units would be armies without
    # members there.
    for t, army in army_of.items():
        a = r["types"] + TYPE_SIZE * t + TYPE["abilities"]
        w32(st, a, few(rng, (RADAR, INVISIBLE, DETECTS) + PATH, 0.4) & ~(1 << ARMY) | (1 << ARMY if army else 0))
    if ctx.get("function") == "unit_can_load":
        # Loading asks about the carrier first. The general move world's
        # transport setup instead makes the main unit a passenger and puts
        # its carriers elsewhere on its tile.
        t = r["types"] + TYPE_SIZE * type_of(uid)
        held = sum(d.unpack_from("<i", UNIT["container"])[0] == uid for d in units.values())
        w32(st, t + TYPE["capacity"], max(held, rng.choice((1, 3, 4, 8))))
        if not is_army:
            w32(st, t + TYPE["abilities"], read32(st, t + TYPE["abilities"]) |
                rng.choice((0, 0, 1 << 8, 1 << 0x0E, 1 << 0x18)))
        carries = {d.unpack_from("<i", UNIT["container"])[0] for d in units.values()}
        carrying_types = {type_of(k) for k in units if k in carries}
        for k in units:
            if k == uid or type_of(k) == type_of(uid) or type_of(k) in armies:
                continue
            p = r["types"] + TYPE_SIZE * type_of(k)
            if type_of(k) not in carrying_types:
                w32(st, p + TYPE["capacity"], 0)
            w32(st, p + TYPE["unit_class"], rng.choice((0, 0, 0, 2)))
    if no_empty:
        for t in range(r["n"]):
            a = r["types"] + TYPE_SIZE * t + TYPE["abilities"]
            if t not in army_of:
                w32(st, a, read32(st, a) & ~(1 << ARMY))
    if battle:
        # The attacker's type has an attack and a bombard strength: the game
        # sends no unit without one into a battle or a bombard, whose odds
        # divide by the sum of the strengths.
        t = r["types"] + TYPE_SIZE * type_of(uid)
        for field in ("attack", "bombard_strength"):
            w32(st, t + TYPE[field], max(read32(st, t + TYPE[field]), 1))

    if zoc(ctx):
        # The units' art, which has a table of animations mostly, of which
        # some kinds are missing.
        arts = []
        for _ in range(2):
            art = harness.Sparse(ART_SIZE)
            table = b"".join(struct.pack("<I", rng.choice((0, rng.getrandbits(32) | 1))) for _ in range(ART_KINDS))
            art.pack_into("<I", ART_ANIMATIONS, place(lay, st, table) if rng.random() < 0.9 else 0)
            arts.append(place(lay, st, art))
        for d in units.values():
            d.pack_into("<I", UNIT_ART, rng.choice(arts))

    # A unit's damage below its hit points (its experience level's and its
    # type's bonus): a unit with none left is gone.
    if zoc(ctx):
        levels = read32(st, places["scenario_experience"])
        for d in units.values():
            hp = read32(st, levels + EXPR_SIZE * d.unpack_from("<I", UNIT["experience"])[0] + EXPR_HP) + \
                read32(st, r["types"] + TYPE_SIZE * d.unpack_from("<I", UNIT["type"])[0] + TYPE["hit_point_bonus"])
            if d.unpack_from("<I", UNIT["damage"])[0] >= hp:
                d.pack_into("<i", UNIT["damage"], rng.randrange(hp))
    # A battle's text labels (fight.cpp's: of 0x3c to 0xa4), each a short
    # text of its own within the text buffer, whose check of a label's
    # pointer keeps it there; the table is no longer, as the world's units
    # fill the data region.
    if battle and "text_labels" in places and "text_buffer" in places:
        # And select_transport's of a transport's room (rules()), as far as
        # the table reaches: the labels past the battle's share a few texts.
        n, shared = BATTLE_LABELS // 4, 4
        texts = place(lay, st, b"".join(b"L%03x\0\0\0" % (4 * k) for k in range(n + shared)))
        w32(st, places["text_labels"], place(lay, st, b"".join(
            (texts + 8 * (k if k < n else n + k % shared)).to_bytes(4, "little") for k in range(LABELS_REACH // 4))))
        w32(st, places["text_buffer"] + 8, texts)
        w32(st, places["text_buffer"] + 0x10, 8 * (n + shared))
    # The tribes of the units whose owners the world changed.
    for d in units.values():
        if (d.unpack_from("<i", UNIT["barbarian_tribe"])[0] == -1) != (d.unpack_from("<I", UNIT["owner"])[0] != 0):
            d.pack_into("<i", UNIT["barbarian_tribe"], tribe(rng, d.unpack_from("<I", UNIT["owner"])[0]))
    # The unit list's slots: the units and empty slots (no slot holds an item
    # without its object, one at 0, which no game has: invariants.id_list).
    addresses, slots = {}, bytearray()
    for i in range(UNIT_IDS):
        if i in units:
            addresses[i] = place(lay, st, units[i])
            escorters(lay, st, addresses[i])
            d = units[i]
            if len(d) > UNIT["unknown_254"] and (d[UNIT_244] or d.unpack_from("<i", UNIT["opponent"])[0] != -1 or
                                                  d.unpack_from("<i", UNIT["unknown_254"])[0] != -1):
                ranges.reached(st, addresses[i] + UNIT_244, NETWORK_BATTLE, UNIT["unknown_254"] + 4 - UNIT_244)
            item = addresses[i] + UNIT_ITEM
        else:
            item = 0
        slots += struct.pack("<iI", -1 if item else rng.randrange(-1, UNIT_IDS), item)
    w32(st, places["unit_list"] + LIST_SLOTS, place(lay, st, bytes(slots) + spare_slots(UNIT_IDS)))
    # The last slot in use, none below a unit's.
    w32(st, places["unit_list"] + LIST_LAST, UNIT_IDS - 1 if rng.random() < 0.9 else rng.randrange(max(units), UNIT_IDS))
    list_room(st, places["unit_list"], UNIT_IDS)
    # The players' counts of their units, and of their military ones (player.h
    # 0x18c and 0x190), which a unit's spawn and despawn change: the world's
    # units of each and a few more of the game's elsewhere.
    for k in range(PLAYERS):
        mine = sum(1 for d in units.values() if d.unpack_from("<I", UNIT["owner"])[0] == k)
        n = mine + rng.choice((0, 0, 1, 5))
        w32(st, places["players"] + PLAYER_SIZE * k + PLAYER_UNIT_COUNT, n)
        w32(st, places["players"] + PLAYER_SIZE * k + PLAYER_UNIT_COUNT + 4, rng.randrange(n + 1))

    # The tiles' stacks, each a chain of slots: the unit's tile's, and the
    # units around it on their tiles, whole, as the game keeps them.
    chains: dict[int, list[int]] = {t: [] for t in m["pool"] + [m["dummy"]]}
    home = tile_of(m, ux, uy) if 0 <= ux < w and 0 <= uy < h else rng.choice(m["pool"])
    chains[home] += stack
    for other in near:
        nx, ny = units[other].unpack_from("<ii", UNIT["x"])
        chains[tile_of(m, nx, ny) if 0 <= nx < w and 0 <= ny < h else rng.choice(m["pool"])].append(other)
    entries = []
    for t, chain in chains.items():
        head = -1
        for v in reversed(chain):
            entries.append((head, v))
            head = len(entries) - 1
        w32(st, t + TILE_UNIT, head)
    data = b"".join(struct.pack("<iI", n, v & M32) for n, v in entries)
    w32(st, places["tile_units"] + LIST_SLOTS, place(lay, st, data + spare_slots(len(entries))))
    w32(st, places["tile_units"] + LIST_LAST, len(entries) - 1)
    w32(st, places["tile_units"] + NO_UNIT, M32)
    list_room(st, places["tile_units"], max(len(entries), 1))
    ctx["query"] = {"owners": sorted({d.unpack_from("<I", UNIT["owner"])[0] for d in units.values()}),
                    "owner": units[uid].unpack_from("<I", UNIT["owner"])[0], "type": type_of(uid),
                    "army": is_army, "armies": armies, "x": ux, "y": uy, "unit": addresses[uid], "stack": [addresses[i] for i in stack if i != uid],
                    "near": [addresses[i] for i in near], "ids": {a: i for i, a in addresses.items()},
                    "defended": [n + 1 for n, (dx, dy) in enumerate(NEIGHBOURS) if any(
                        units[i].unpack_from("<ii", UNIT["x"]) == (ux + dx, uy + dy) and
                        units[i].unpack_from("<i", UNIT["container"])[0] == -1 and
                        units[i].unpack_from("<I", UNIT["owner"])[0] != units[uid].unpack_from("<I", UNIT["owner"])[0]
                        for i in near)],
                    "near_units": [(addresses[i],) + units[i].unpack_from("<ii", UNIT["x"]) +
                                   (type_of(i),) for i in near]}
    return addresses[uid]


def past_a_unit(rng: random.Random, st, ctx: dict, places: dict[str, int]) -> tuple[int, int]:
    """A step from the place of the query-x and query-y before it to a
    neighbour that is also next to a unit around it, mostly one that the
    zone of control would let attack (civ3/game/zone_of_control.cpp): of the
    moving unit's class and another player's, with a strong attack against
    a weak defence now and then, the screen player's battle now and then,
    and for a ship now and then a city of the world on that unit's tile. A
    neighbour of the place where no unit is there."""
    m, q, r = ctx["world-map"], ctx["query"], ctx["unit-rules"]
    x, y = ctx["place"]
    steps = []
    for unit, ux, uy, t in q["near_units"]:
        for d1 in NEIGHBOURS:
            if tile_of(m, x + d1[0], y + d1[1]) != tile_of(m, ux, uy):
                continue
            steps += [(unit, t, tile_of(m, ux, uy), d2) for d2 in NEIGHBOURS
                      if d2 != d1 and (abs(d1[0] - d2[0]) + abs(d1[1] - d2[1])) // 2 == 1]
    if not steps:
        return rng.choice(NEIGHBOURS)
    unit, t, tile, step = rng.choice(steps)
    own = q["type"]
    mover = r["types"] + TYPE_SIZE * own
    if rng.random() < 0.9:
        # A land or sea unit with a defence and hit points to lose.
        others = [k for k in range(1, PLAYERS) if k != q["owner"]]
        w32(st, unit + UNIT["owner"], rng.choice(others))
        w32(st, q["unit"] + UNIT["damage"], 0)
        w32(st, mover + TYPE["hit_point_bonus"], 1)
        w32(st, mover + TYPE["defence"], rng.randrange(1, 4))
        if read32(st, mover + TYPE["unit_class"]) not in (0, SEA):
            w32(st, mover + TYPE["unit_class"], rng.choice((0, SEA)))
        if t != own:
            unit_class = read32(st, mover + TYPE["unit_class"])
            w32(st, r["types"] + TYPE_SIZE * t + TYPE["unit_class"], unit_class)
            if rng.random() < 0.7:
                w32(st, mover + TYPE["defence"], 1)
                w32(st, r["types"] + TYPE_SIZE * t + TYPE["attack"], rng.randrange(8, 30))
        if rng.random() < 0.6:
            st.write(unit + UNIT_ANIMATION_111, b"\x01")
        if rng.random() < 0.5:
            w32(st, places["screen_player"], q["owner"])
        if read32(st, mover + TYPE["unit_class"]) == SEA and rng.random() < 0.4:
            # One of the world's cities (wonders()), another player's.
            city = rng.randrange(CITIES)
            item = read32(st, read32(st, places["city_list"] + LIST_SLOTS) + 8 * city + 4)
            st.write(item - player_queries.CITY_ITEM + player_queries.CITY_OWNER, bytes([rng.choice(others)]))
            st.write(tile + TILE_CITY, city.to_bytes(2, "little"))
    return step


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base in ("query-unit", "battle-unit"):
        return make_world(rng, lay, st, places, guests, ctx, edge)
    if base == "query-bombarder":
        # A unit that bombards a defender's attacker: one with a bombard
        # strength, as the game's pick of it (fighter_defensive_bombarder,
        # docs/re/combat.md) skips the units without one.
        u = make_world(rng, lay, st, places, guests, ctx, edge)
        t = ctx["unit-rules"]["types"] + TYPE_SIZE * read32(st, u + UNIT["type"])
        if not read32(st, t + TYPE["bombard_strength"]):
            w32(st, t + TYPE["bombard_strength"], rng.randrange(1, 3))
        return u
    if base == "query-unit-type":
        # Mostly a sea unit's, whose owner's wonders and civilization count.
        r = rules(rng, lay, st, places, guests, ctx)
        ctx["query"] = {"owners": list(range(PLAYERS))}
        t = r["types"] + TYPE_SIZE * rng.randrange(r["n"])
        if rng.random() < 0.6:
            w32(st, t + TYPE["unit_class"], SEA)
        return t
    if base in ("query-game-setup", "game-setup"):
        e = edge if edge is not None else rng.randrange(len(SETUP_COUNTS))
        count = SETUP_COUNTS[e] if edge is not None else rng.choice((0, 1, 2, 3, 3, 32))
        # The game's own: a scenario's count and alliances, 0 (none) to 4,
        # by which the victory check indexes its five sums.
        own = base == "game-setup"
        if own:
            count = count if count < 0x80000000 else 3
        n = count if count < 0x80000000 else 0
        civ_ids = [rng.randrange(8) for _ in range(n)]
        data = harness.Sparse(0x14)
        data.pack_into("<III", SETUP_CIVS,
                         place(lay, st, b"".join(v.to_bytes(4, "little") for v in civ_ids) or bytes(4)),
                         place(lay, st, b"".join(rng.choice((0, 1, 2, 3, 4) if own else (0, 1, 2, M32)).to_bytes(
                             4, "little") for _ in range(max(n, 1)))), count)
        ctx["setup"] = civ_ids
        return place(lay, st, data) if base == "query-game-setup" else data
    if base == "query-civ":
        civ_ids = ctx.get("setup")
        if civ_ids is None:
            raise RuntimeError("a query-civ needs a query-game-setup before it")
        e = edge if edge is not None else rng.choices(range(CIV_EDGES), (6, 2, 1))[0]
        if e == 0 and civ_ids:
            return rng.choice(civ_ids)
        return rng.choice([v for v in range(9) if v not in civ_ids] or [8]) if e < 2 else rng.getrandbits(32)
    if base == "query-filter":
        # One the callers pass (CALLED_FILTERS).
        v = edge if edge is not None else rng.randrange(CALLED_FILTERS)
        ctx["filter"] = [v, 0]
        return v
    if base == "query-filter-arg":
        # The argument that names the player who must see the unit is one
        # (or -1, anyone), as the count's callers give it: the visibility
        # indexes the players by it.
        f = ctx.setdefault("filter", [None, 0])
        seer = FILTER_SEER.get(f[0]) == f[1]
        f[1] += 1
        if seer:
            if edge is not None:
                return (M32, 0, PLAYERS - 1, 31)[edge]
            return rng.choice((M32, M32, rng.randrange(PLAYERS), rng.randrange(PLAYERS), rng.randrange(32)))
        if edge is not None:
            return FILTER_ARGS[edge]
        # -1 (any), a player, an ability, a small number (the recorded games'
        # are -1 to 696 and 1158) or an action the commands' check knows, as the
        # callers pass.
        from .unit_commands import COMMANDS
        return rng.choice((M32, M32, rng.randrange(PLAYERS), rng.randrange(PLAYERS), rng.randrange(0x20),
                           rng.choice(TESTED + FILTERED), rng.randrange(697), rng.choice(COMMANDS)))
    if base == "query-passenger":
        q = ctx.get("query")
        if q is None or "unit" not in q:
            raise RuntimeError("a query-passenger needs a query-unit before it")
        e = edge if edge is not None else rng.choices(range(3), (1, 8, 2))[0]
        pick = [[q["unit"]], q["stack"], q["near"]][e] or q["stack"] or [q["unit"]]
        return rng.choice(pick)
    if base == "battle-rival":
        # A candidate for a battle's defender: mostly another unit of the
        # world, out of any army or transport so that it may defend, else none
        # or the unit itself.
        q = ctx.get("query")
        if q is None or "unit" not in q:
            raise RuntimeError("a battle-rival needs a battle-unit before it")
        e = edge if edge is not None else rng.choices(range(3), (1, 1, 10))[0]
        if e < 2:
            return [0, q["unit"]][e]
        # None of an army's units, which taking out could leave it empty.
        armies = {a for a in q["near"] + q["stack"] + [q["unit"]]
                  if read32(st, a + UNIT["type"]) in q["armies"]}
        in_army = {q["ids"][a] for a in armies}
        rivals = [a for a in q["near"] + q["stack"] if read32(st, a + UNIT["container"]) not in in_army]
        u = rng.choice(rivals or [q["unit"]])
        if rng.random() < 0.9:
            w32(st, u + UNIT["container"], M32)
        # Now and then of a faster type than the unit's, which lets it
        # retreat from the battle, and no army's, as it has no units.
        r = ctx["unit-rules"]
        faster = [t for t in range(r["n"]) if t != q["type"] and t not in q["armies"]]
        if faster and read32(st, u + UNIT["type"]) not in q["armies"] and rng.random() < 0.5:
            t = rng.choice(faster)
            w32(st, u + UNIT["type"], t)
            w32(st, r["types"] + TYPE_SIZE * t + TYPE["movement"], rng.choice((2, 3, 4)))
            w32(st, r["types"] + TYPE_SIZE * q["type"] + TYPE["movement"], 1)
        return u
    if base == "query-rival":
        q = ctx.get("query")
        if q is None or "unit" not in q:
            raise RuntimeError("a query-rival needs a query-unit before it")
        e = edge if edge is not None else rng.choices(range(3), (2, 8, 1))[0]
        return [0, rng.choice(q["stack"] or [q["unit"]]), q["unit"]][e]
    if base == "query-near":
        q = ctx.get("query")
        if q is None or "unit" not in q:
            raise RuntimeError("a query-near needs a query-unit before it")
        e = edge if edge is not None else rng.choices(range(3), (8, 2, 1))[0]
        pick = [q["near"], q["stack"], [q["unit"]]][e] or q["stack"] or [q["unit"]]
        return rng.choice(pick)
    if base in ("query-pass-x", "query-pass-y"):
        if "place" not in ctx or "query" not in ctx or "unit" not in ctx["query"]:
            raise RuntimeError(f"a {base} needs a query-unit, a query-x and a query-y before it")
        if base == "query-pass-x":
            e = 0 if edge is not None else rng.choices(range(3), (12, 3, 1))[0]
            ctx["pass"] = past_a_unit(rng, st, ctx, places) if e == 0 else \
                [rng.choice(NEIGHBOURS), (rng.randrange(-4, 5), rng.randrange(-4, 5))][e - 1]
        x, y = ctx["place"]
        dx, dy = ctx["pass"]
        m = ctx["world-map"]
        # A tile of the map: the callers wrap a neighbour's place (on_map).
        return (x + dx) % m["width"] if base == "query-pass-x" else (y + dy) % m["height"]
    if base == "query-strength":
        # A unit's strength, small as real games' (0 to 112).
        e = edge if edge is not None else rng.choices(range(4), (12, 1, 1, 1))[0]
        return [rng.randrange(3), 0, 1, rng.randrange(113)][e]
    if base == "query-direction":
        # A battle's: one of the eight, to a tile with a unit to defend it.
        defended = ctx.get("query", {}).get("defended") if battle_world(ctx) else None
        if defended:
            return defended[(0, -1, 0, 0)[edge]] if edge is not None else rng.choice(defended)
        # A battle's is one of the eight, as an attack's always is.
        if battle_world(ctx):
            return rng.randrange(1, 9)
        # One of the eight neighbours, as the callers pass.
        e = edge if edge is not None else rng.choices(range(4), (1, 1, 1, 12))[0]
        return [1, 8, 4, rng.randrange(1, 9)][e]
    if base == "attack-direction":
        # The direction of an attack, which a retreat takes: one of the eight.
        return [1, 8][edge] if edge is not None else rng.randrange(1, 9)
    if base in ("query-step-x", "query-step-y"):
        if "place" not in ctx:
            raise RuntimeError(f"a {base} needs a query-x and a query-y before it")
        if base == "query-step-x":
            e = edge if edge is not None else rng.choices(range(3), (1, 1, 12))[0]
            ctx["step"] = [(0, 0), (rng.randrange(-4, 5), rng.randrange(-4, 5)), rng.choice(NEIGHBOURS)][e]
        x, y = ctx["place"]
        dx, dy = ctx.get("step", (0, 0))
        m = ctx.get("world-map")
        # A ship's step mostly from water to water, as the game moves ships
        # (the step between two tiles at sea that a diagonal passes between
        # two others): both tiles, and the corners, a sea's.
        q, m = ctx.get("query"), ctx.get("world-map")
        if base == "query-step-x" and q and m and "unit-rules" in ctx and rng.random() < 0.6:
            at = ctx["unit-rules"]["types"] + TYPE_SIZE * q["type"] + TYPE["unit_class"]
            if read32(st, at) == SEA:
                for tx, ty in ((x, y), (x + dx, y + dy), (x + dx, y), (x, y + dy)):
                    if 0 <= tx < m["width"] and 0 <= ty < m["height"]:
                        t = tile_of(m, tx, ty)
                        w32(st, t + TILE_TERRAIN, read32(st, t + TILE_TERRAIN) & ~0xFF00 | SEA_TERRAIN * 0x1100)
        # A tile of the map: the callers wrap a neighbour's place.
        if m:
            return (x + dx) % m["width"] if base == "query-step-x" else (y + dy) % m["height"]
        return (x + dx if base == "query-step-x" else y + dy) & M32
    at = base in ("query-at-x", "query-at-y", "query-here-x", "query-here-y")
    if base in ("query-here-x", "query-here-y"):
        base = "query-x" if base == "query-here-x" else "query-y"
    if base == "query-at-x":
        make_world(rng, lay, st, places, guests, ctx, None)
    if base in ("query-at-x", "query-at-y"):
        base = "query-x" if base == "query-at-x" else "query-y"
    q = ctx.get("query")
    if q is None:
        raise RuntimeError(f"a {base} argument needs a query-unit or query-unit-type before it")
    if base in ("query-owner", "query-mover"):
        e = edge if edge is not None else rng.choices(range(OWNER_EDGES + 1), (1, 1, 1, 1, 1, 1, 10))[0]
        # A mover is a player the world sets up (or none), whose race and
        # wonders a unit type's moves read.
        if base == "query-mover" and e in (2, 3):
            e = 4
        return [M32, 0, 31, 2, PLAYERS - 1, 1, rng.choice(q["owners"])][e] & M32
    if base == "query-ability":
        e = edge if edge is not None else rng.choices(range(ABILITY_EDGES + 1), (1,) * ABILITY_EDGES + (8,))[0]
        # An ability's index, as the callers pass: 0 to 30, the constants
        # of unit_has_ability's 311 calls, but for 0x005a66f0's 0xd and
        # 0x0052c629's tile search's +0x18, which every write (0x0052bdd1,
        # 0x0052ce6e, 0x0052cf7e) sets to 0.
        return [ARMY, RADAR, INVISIBLE, DETECTS, 0, 30, 1, rng.randrange(31), rng.choice(TESTED)][e]
    if base == "query-terrain":
        e = edge if edge is not None else rng.choices(range(TERRAIN_EDGES + 1), (1,) * TERRAIN_EDGES + (6,))[0]
        # A tile's terrain, as the callers pass (none, -1, only where real
        # games' callers pass it, ranges.recorded_outside).
        none = "query-terrain" in ctx.get("negative-kinds", ()) and rng.random() < 0.1
        return [0, TERRAINS - 1, M32 if none else rng.randrange(TERRAINS)][e] & M32
    # query-x, query-y: around the unit.
    m = ctx["world-map"]
    if "x" not in q:
        raise RuntimeError(f"a {base} argument needs a query-unit before it")
    centre, size = (q["x"], m["width"]) if base == "query-x" else (q["y"], m["height"])
    # The queries of who holds a tile mostly look at the unit's own, where
    # its stack is: their edge states at it or at one of query-x's places.
    if at and (edge == 0 or edge is None and rng.random() < 0.6):
        # (The unit's place, on the map.)
        centre %= size
        ctx.setdefault("place", [0, 0])[0 if base == "query-x" else 1] = centre
        return centre
    if at:
        edge = None if edge is None else rng.randrange(PLACE_EDGES + 1)
    e = edge if edge is not None else rng.choices(range(PLACE_EDGES + 1), (1,) * PLACE_EDGES + (10,))[0]
    # A tile of the map, as the callers pass (wrapped where the map wraps).
    v = [centre, centre + 3, centre - 4, 0, size - 1, size // 2, centre + rng.randrange(-3, 4)][e] % size
    where = ctx.setdefault("place", [0, 0])
    where[0 if base == "query-x" else 1] = v
    return v
