"""The commands for the overrides suite (gen_overrides.py;
civ3/game/unit_commands.cpp, docs/re/units.md, "Commands"). gen_overrides
registers the kinds among its combined ones, whose edge cases combine:

- command-unit: a unit of a world of units and cities (city_queries.py's
  city-world-units, around unit_queries.py's query-unit), with what the
  commands read made as the game makes it: its types' telepad and stealth
  lists (a few types each, or none), the types they are strategies of and
  their ranges and bombard ranges; the units as large as the game's, with
  their animation's unknown_24; its moves used mostly few, its great
  leader's kind, its captive's race mostly none, its vtable callbacks' (its
  AI's liking of a telepad, unit_count_2c, and its clearing of its orders,
  thiscall0); the nearest city find_nearest_city's stub gives (the world's
  own) with its steps and distance; the players' cities, armies, gold,
  treaties and wars, the game's flags, difficulty and human
  players, the techs the players know with their flags, the worker jobs'
  techs, the rules' cities per army and upgrade cost, the GAME section's
  capture-any-flag flag, and the airbases' list whose objects the tiles'
  buildings name, their airlift byte set now and then. The unit's tile now
  and then has an airfield and a city of the world, and the units on it are
  mostly its owner's;
- command: an action the check knows (COMMANDS), mostly one of the
  unit's type's, as the game's callers pass;
- type-action: an action unit_type_has_action's five calls ask about
  (ASKED_ACTIONS);
- command-x, command-y: a target: mostly the unit's place, a unit's around
  it or the city's, else the map's first column or any tile of it;
- command-target: another unit of the world, mostly one on its tile or
  around it, else none or the unit itself; command-carried, the same but
  never none (a unit a telepad would carry);
- command-city: the world's city near the unit, the city on its tile, or
  none (the check's own look-up);
- command-list, command-list-int: a unit type's list of ints (IntList), a
  few or none, and an int, mostly one in it;
- command-type: a unit type: mostly the unit's, else another of the
  world's; and the game's popup form that get_popup_form's stub gives
  (city_turn.POPUP_FORM), as unit_move.py's world has it, whose popups
  tell of the upgrade of all of a type's units.

The kinds but the first need it first among the arguments (ecx, or x),
but for command and the lists, which need none."""

from __future__ import annotations

import random
import struct

from . import city_queries, harness, invariants, ranges, unit_queries

M32 = 0xFFFFFFFF

# The unit types' fields that the commands read (biq/unit_type.h).
TYPE_SIZE = 0x138
TYPE_RANGE, TYPE_ACTIONS, TYPE_BASE, TYPE_D8, TYPE_BOMBARD_RANGE, TYPE_AIR_DEFENCE = 0x64, 0xA8, 0xA0, 0xD8, 0x4C, 0x134
TYPE_TELEPADS, TYPE_STEALTH, TYPE_MOVEMENT = 0xDC, 0xF8, 0x70
# An IntList: its first field, count, and the vector's first, last and end.
LIST_COUNT, LIST_FIRST, LIST_LAST, LIST_END = 0x04, 0x0C, 0x10, 0x14
# The unit's (unit.h): its vtable, moves used, leader kind, captive's race
# and container.
UNIT_VTABLE, UNIT_MOVES, UNIT_KIND, UNIT_CAPTIVE_RACE, UNIT_CONTAINER = 0x00, 0x50, 0x1F4, 0x1EC, 0x60
UNIT_SLOTS = 0x70 // 4
UNIT_ANIMATION_24, ANIMATION_24 = 0x27C + 0x24, (1, 1, 2, 3, 4, 6, 7, 8, 10, 12, 13, 14, 15, 16, 17, 18)
AI_LIKES_SLOT, CLEAR_ORDERS_SLOT = 0x2C, 0x68
# The players' fields the commands read, by their named globals.
PLAYER_SIZE = 0x20E4
# Their treaties (a dword by other) and wars (a byte by other).
PLAYER_TREATIES, PLAYER_AT_WAR = 0xF30, 0xD30
# Its scientific age and the turn it ends, and its tiles discovered.
PLAYER_SCIENCE_AGE, PLAYER_TILES_DISCOVERED = 0x15D0, 0xA8
PLAYERS = 4
# The game's flags, difficulty, human players and techs' masks (game.h).
GAME_FLAGS, GAME_DIFFICULTY, GAME_HUMANS, GAME_KNOWN = 0x24, 0x2C, 0x64, 0x4F4
TECHS, TECH_SIZE, TECH_FLAGS = 8, 0x74, 0x68
# The worker jobs (TFRM, 0x74 bytes) and their techs.
JOBS, JOB_SIZE, JOB_TECH = 13, 0x74, 0x48
# The airbases' list (id_list.h) and its objects, whose byte at 0x30 is the
# airlift's of the turn.
AIRBASES, AIRBASE_SIZE, AIRBASE_AIRLIFTED = 8, 0x34, 0x30
ITEM = 0x1C
# A tile's overlays (map.h), its airfield's bit, and its building's id.
TILE_OVERLAYS, AIRFIELD, TILE_BUILDING, TILE_CITY = 0x28, 1 << 29, 0x1C, 0x1A
# The actions the check knows, by word (UnitType::Actions).
COMMANDS = ([1 << b for b in range(7)] +
            [0x10000000 | b for b in (1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200, 0x8000, 0x100000, 0x200000)] +
            [0x20000000 | 1 << b for b in range(17)] +
            [0x30000000 | 1 << b for b in range(5)] +
            [0x40000000 | 1 << b for b in range(17)])
COMMAND_EDGES = 6
# A city's order: its record and its kind (city.h).
CITY_ORDER = 0x4C
# Why a unit type has telepads and their range (ranges.reached).
TELEPADS = "a scenario's PRTO record's telepads, which its reader reads (docs/re/bic.md)"
KINDS = {"command-unit": 4, "command": COMMAND_EDGES, "type-action": 4, "command-x": 5, "command-y": 1, "command-target": 4,
         "command-carried": 4, "command-city": 3, "command-list": 3, "command-list-int": 3, "command-type": 2}
FIRST = ("command-unit", "command-list")
# unit_type_has_action's actions, as its five calls pass them.
ASKED_ACTIONS = (0x10000004, 0x10000020, 0x10008000, 0x30000010)
GUESTS = {"command-unit": city_queries.GUESTS["city-world-units"] + (("thiscall3", None), ("thiscall0", None),
                                                                    ("unit_count_2c", None)),
          "command-type": (("thiscall6", None),)}


def w32(st, a: int, v: int):
    st.write32(a, v)


def place(lay, st, data: bytes) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def int_list(rng: random.Random, lay, st, at: int, ints: list[int], why: str = ""):
    """An IntList at `at` holding `ints` in a vector of its own; with `why`,
    a list that real games never had but the game reaches so (its reason,
    ranges.reached)."""
    # An empty list's vector has no block (as the reset leaves it).
    first = place(lay, st, b"".join((v & M32).to_bytes(4, "little") for v in ints)) if ints else 0
    if why:
        ranges.reached(st, at, why, 0x18)
    w32(st, at, 1)
    w32(st, at + LIST_COUNT, len(ints))
    w32(st, at + LIST_FIRST, first)
    w32(st, at + LIST_LAST, first + 4 * len(ints))
    w32(st, at + LIST_END, first + 4 * len(ints))


def types(rng: random.Random, lay, st, r: dict):
    """The world's unit types' lists, strategies and ranges."""
    n = r["n"]
    for t in range(n):
        at = r["types"] + TYPE_SIZE * t
        pick = lambda: [rng.randrange(n) for _ in range(rng.choice((0, 0, 1, 2, 3)))]
        # Its telepads and their range: real games' rules have none, but the
        # PRTO record holds them, which a scenario's file gives (docs/re/bic.md).
        telepads = pick()
        int_list(rng, lay, st, at + TYPE_TELEPADS, telepads, TELEPADS if telepads else "")
        int_list(rng, lay, st, at + TYPE_STEALTH, pick())
        w32(st, at + TYPE_BASE, M32 if rng.random() < 0.7 else rng.randrange(n))
        d8 = rng.choice((0, 0, 1, 2, 5))
        w32(st, at + TYPE_D8, d8)
        if d8:
            ranges.reached(st, at + TYPE_D8, TELEPADS)
        # The operational range: mostly small, else up to what the AI's walks
        # of the tiles in range end in.
        w32(st, at + TYPE_RANGE, rng.choice((0, 0, 1, 3, 8)) if rng.random() < 0.95 else rng.randrange(20))
        # Its bombard range, which a bombard's command asks (real games' 0
        # to 6).
        w32(st, at + TYPE_BOMBARD_RANGE, rng.choice((0, 0, 0, 1, 2, 4, 6)))
        # And its air defence, which an interception's message asks (0 to 4).
        w32(st, at + TYPE_AIR_DEFENCE, rng.choice((0, 0, 0, 1, 2, 3, 4)))


def make_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None) -> int:
    city = city_queries.make_world(rng, lay, st, places, guests, ctx, None, True)
    q, r, cq = ctx["query"], ctx["unit-rules"], ctx["city-query"]
    e = edge if edge is not None else rng.choices(range(4), (1, 1, 1, 9))[0]
    types(rng, lay, st, r)
    # The city that find_nearest_city's stub gives (gen_overrides): one of
    # the world's list, as the game's search finds, here the world's own;
    # and its distance and steps, which the stub leaves as the world has
    # them, at least 1.
    from . import city_turn
    w32(st, city_turn.NEAREST_CITY, city)
    if "nearest_city_steps" in places:
        steps = rng.choice((1, 1, 2, 3, 7))
        w32(st, places["nearest_city_steps"], steps)
        if city_turn.NEAREST_DISTANCE in places:
            w32(st, places[city_turn.NEAREST_DISTANCE], steps + rng.choice((0, 0, 1, 3)))
    owner = q["owner"]
    m = ctx["world-map"]
    # The cities' orders (city.h's order: its kind, 1 an improvement, 2 a
    # unit, and the record), which a leader's hurry asks.
    for a in cq["cities"]:
        kind = rng.choice((1, 1, 2, 0))
        if kind == 1 and not cq["n"]:
            kind = 2
        st.write(a + CITY_ORDER, struct.pack("<ii", rng.randrange(max(cq["n"] if kind == 1 else cq["types"], 1)), kind))
    for b in range(cq["n"]):
        at = unit_queries.read32(st, places["scenario_buildings"]) + city_queries.BUILDING_SIZE * b
        w32(st, at + city_queries.BUILDING["spaceship_part"], rng.choice((M32, M32, M32, 0, 1, 2)))

    # The unit: its vtable's liking of a telepad a callback, its moves used
    # mostly none or few, its leader kind and captive's race.
    words = [guests["unit_count_2c"].entry if k == AI_LIKES_SLOT // 4 else rng.getrandbits(32) for k in range(UNIT_SLOTS)]
    # Its clearing of its orders, which waking it calls (the status panel's
    # click on a sentried unit), a callback too.
    words[CLEAR_ORDERS_SLOT // 4] = guests["thiscall0"].entry
    vtable = place(lay, st, b"".join(w.to_bytes(4, "little") for w in words))
    u = q["unit"]
    # The class's vtable, every unit's (a search for a telepad calls each's),
    # and its animation's unknown_24 (1 to 18 in the games), which the
    # main screen's choice of a unit at a place asks.
    for a in q["ids"]:
        w32(st, a + UNIT_VTABLE, vtable)
        w32(st, a + UNIT_ANIMATION_24, rng.choice(ANIMATION_24))
    # Its moves used, in thirds: none, a few, or all its type's (its
    # movement's thirds, which the go-to sets at 0x00461e75; real types'
    # movement is 1 to 8).
    full = 3 * unit_queries.read32(st, ctx["unit-rules"]["types"] + TYPE_SIZE * q["type"] + TYPE_MOVEMENT)
    w32(st, u + UNIT_MOVES, [0, 0, 1, rng.choice((0, 0, 1, 2, 3, 9, full))][e])
    # A great leader's kind (unit.h's bits, one of them: spawn_unit sets
    # one), and a captive's race, a RACE index, or -1 for none.
    w32(st, u + UNIT_KIND, rng.choice((0, 0, 1, 2)))
    # Leaders hurry production in their own right, as well as through an
    # army's member type. The query world's army setup otherwise replaces
    # the main type's leader ability with movement abilities alone.
    leader_type = r["types"] + TYPE_SIZE * q["type"] + unit_queries.TYPE["abilities"]
    if not q["army"] and rng.random() < 0.5:
        w32(st, leader_type, unit_queries.read32(st, leader_type) | 1 << unit_queries.LEADERS[0])
    st.write(u + UNIT_CAPTIVE_RACE, bytes([0xFF if rng.random() < 0.8 else rng.randrange(32)]))
    # The units on its tile mostly its owner's, so that its telepads and
    # captives are there; those around it now and then of another player.
    for v in q["stack"]:
        if rng.random() < 0.7:
            w32(st, v + 0x34, owner)

    # The unit's tile now and then has an airfield, and the world's city.
    ux, uy = q["x"], q["y"]
    if 0 <= ux < m["width"] and 0 <= uy < m["height"]:
        tile = unit_queries.tile_of(m, ux, uy)
        if rng.random() < 0.4:
            flags = unit_queries.read32(st, tile + TILE_OVERLAYS)
            w32(st, tile + TILE_OVERLAYS, flags | AIRFIELD)
            st.write(tile + TILE_BUILDING, rng.randrange(AIRBASES).to_bytes(2, "little"))
        if rng.random() < 0.4:
            st.write(tile + TILE_CITY, cq["own"].to_bytes(2, "little"))
            st.write(tile + 0x21, bytes([cq["owner"]]))
            # The city's place is the unit's then.
            st.write(city + 0x24, struct.pack("<HH", ux & 0xFFFF, uy & 0xFFFF))
            cq["x"], cq["y"] = ux, uy

    # The airbases' list.
    items = []
    for _ in range(AIRBASES):
        obj = harness.Sparse(AIRBASE_SIZE)
        obj[AIRBASE_AIRLIFTED] = 0 if rng.random() < 0.7 else 1
        items.append(0 if rng.random() < 0.1 else place(lay, st, obj) + ITEM)
    w32(st, places["airbase_list"] + 4, place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)))
    w32(st, places["airbase_list"] + 0x10, AIRBASES - 1 if rng.random() < 0.9 else rng.randrange(-1, AIRBASES))

    # The players.
    unit_queries.player_ids(st, places)
    # Their treaties and wars, both ways and none with itself
    # (invariants.relations), which a command against another's unit asks.
    treaties = invariants.mutual(lambda: rng.choice((0, 0, 1, 4, 5, 2)), 32)
    wars = invariants.wars(rng)
    invariants.toward(st, places["players"], PLAYER_TREATIES, treaties, range(PLAYERS))
    invariants.toward(st, places["players"], PLAYER_AT_WAR, wars, range(PLAYERS), 1)
    for k in range(PLAYERS):
        row = b"".join(t.to_bytes(4, "little") for t in treaties[k])
        st.write(places["players"] + PLAYER_SIZE * k + PLAYER_TREATIES, row)
        if "players_treaties" in places:
            st.write(places["players_treaties"] + PLAYER_SIZE * k, row)
        st.write(places["players"] + PLAYER_SIZE * k + PLAYER_AT_WAR, wars[k])
        if "players_at_war" in places:
            st.write(places["players_at_war"] + PLAYER_SIZE * k, wars[k])
        # Its scientific age (player.h's 0x15d0, 0 or 1 in the games) and the
        # turn it ends (0x15d4, 0 without one).
        # Its tiles discovered, which a hut's or a camp's capture counts up.
        w32(st, places["players"] + PLAYER_SIZE * k + PLAYER_TILES_DISCOVERED, rng.choice((0, 10, 150, 800, 3000)))
        age = rng.choice((0, 0, 0, 1))
        st.write(places["players"] + PLAYER_SIZE * k + PLAYER_SCIENCE_AGE,
                 struct.pack("<ii", age, rng.choice((25, rng.randrange(1, 26))) if age else 0))
    for k in range(PLAYERS):
        off = PLAYER_SIZE * k
        w32(st, places["players_city_count"] + off, rng.choice((0, 1, 2, 5, 9)))
        st.write(places["players_unknown_188"] + off, struct.pack("<h", rng.choice((0, 0, 1, 2, -1))))
        # Its treasury, as a key and the rest (player.h), small or a rich
        # player's.
        gold = rng.choice((0, 10, 100, 1000, 20000)) if rng.random() < 0.95 else rng.randrange(100000)
        key = rng.randrange(-0x4000, 0x4000)
        w32(st, places["players_gold_key"] + off, key)
        w32(st, places["players_gold_rest"] + off, gold - key)
    # The players' governments and tables of the improvements they have
    # without building them, which a city's count of its improvements reads
    # (city_queries.py's, as its own worlds have them).
    slots = [guests["hash_key_index"].entry if k == 6 else rng.getrandbits(32) for k in range(7)]
    table_vtable = place(lay, st, b"".join(v.to_bytes(4, "little") for v in slots))
    for k in range(PLAYERS):
        city_queries.set_player(st, places, k, "government", rng.randrange(4))
        data = city_queries.hash_table(rng, lay, st, rng.choice(("none", "empty", "keys")), cq["n"], table_vtable)
        st.write(places["players"] + PLAYER_SIZE * k + city_queries.PLAYER_HASH, data)
        st.write(places["players_hash"] + PLAYER_SIZE * k, data)
    # The game's flags, difficulty and human players, and the techs.
    game = places["game"]
    # The setup's rules (game.h, 19 bits), its difficulty, and the players
    # played by a person, none of them the barbarians.
    w32(st, game + GAME_FLAGS, rng.choice((0, 0, 0x20000, 0x24000, rng.getrandbits(19))))
    w32(st, game + GAME_DIFFICULTY, rng.randrange(unit_queries.DIFFS))
    w32(st, game + GAME_HUMANS, rng.getrandbits(PLAYERS) & ~1)
    w32(st, places["scenario_tech_count"], TECHS)
    # Who knows each tech, a bit per player (game.h's per_tech_1), of the
    # players in the game, and its last dword past them.
    w32(st, game + GAME_KNOWN, place(lay, st, b"".join(rng.getrandbits(PLAYERS).to_bytes(4, "little")
                                                         for _ in range(TECHS + 1))))
    # The techs' and the jobs' records as far as the code reads them (their
    # flags and techs), the rest other objects'.
    flags = [unit_queries.few(rng, (1, 7, 20), 0.3) for _ in range(TECHS)]
    unit_queries.scenario_array(st, places, ctx, "techs",
                                unit_queries.place_strided(rng, lay, st, flags, TECH_SIZE, TECH_FLAGS,
                                                           "scenario.techs[]") - TECH_FLAGS, TECHS)
    job_techs = [M32 if rng.random() < 0.3 else rng.randrange(TECHS + 1) for _ in range(JOBS)]
    unit_queries.scenario_array(st, places, ctx, "worker_jobs",
                                unit_queries.place_strided(rng, lay, st, job_techs, JOB_SIZE, JOB_TECH,
                                                           "scenario.worker_jobs[]") - JOB_TECH, JOBS)
    # The rules.
    # The rules: cities per army (the reset clamps it to 1 at least) and the
    # upgrade's cost per shield, as real games' rules have them, the army's
    # unit, and the setup's flag of capturing any flag, a bool.
    w32(st, places["scenario_cities_per_army"], rng.choice((1, 4, 4, 10)))
    w32(st, places["scenario_upgrade_cost"], rng.choice((1, 2, 3, 3)))
    w32(st, places["scenario_build_army_unit"], rng.randrange(r["n"]))
    st.write(places["game_setup_capture_any_flag"], bytes([0 if rng.random() < 0.8 else 1]))
    ctx["command"] = {"city": city}
    return u


def target(rng: random.Random, ctx: dict, edge: int | None) -> tuple[int, int]:
    q, cq, m = ctx["query"], ctx["city-query"], ctx["world-map"]
    e = edge if edge is not None else rng.choices(range(5), (6, 5, 4, 1, 1))[0]
    near = [(x, y) for _, x, y, _ in q["near_units"]]
    # (Always a tile of the map: the game's callers pass a click's tile or
    # a unit's or city's place, the city's where the query's unit is off the
    # map, -1 and -1.)
    here = (q["x"], q["y"]) if q["x"] >= 0 and q["y"] >= 0 else (cq["x"], cq["y"])
    return [here, rng.choice(near) if near else (q["x"] + 1, q["y"] + 1), (cq["x"], cq["y"]),
            (0, rng.randrange(m["height"])), (rng.randrange(m["width"]), rng.randrange(m["height"]))][e]


def popup_form(rng: random.Random, lay, st, guests):
    """The game's popup form that get_popup_form's stub gives: as large as a
    popup, whose 0x1fd8 popup_show's stub writes, with its vtable's text
    method (thiscall6)."""
    from . import city_turn
    words = [rng.getrandbits(32) for _ in range(city_turn.POPUP_SLOTS)]
    words[city_turn.POPUP_TEXT // 4] = guests["thiscall6"].entry
    popup = harness.Sparse(0x2140)
    popup.pack_into("<I", 0, place(lay, st, b"".join(struct.pack("<I", w) for w in words)))
    w32(st, city_turn.POPUP_FORM, place(lay, st, popup))


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base == "command-unit":
        return make_world(rng, lay, st, places, guests, ctx, edge)
    if base == "type-action":
        # The actions its five calls ask about.
        return ASKED_ACTIONS[edge % len(ASKED_ACTIONS)] if edge is not None else rng.choice(ASKED_ACTIONS)
    if base == "command":
        e = edge if edge is not None else rng.choices(range(COMMAND_EDGES), (1, 1, 1, 1, 1, 20))[0]
        # Mostly one of the unit's type's actions, as the game's commands
        # are those its buttons and keys offer for the unit (the interface
        # sets up its buttons by them), which its check then mostly allows.
        own = []
        q = ctx.get("query")
        # (Of a world whose query knows its unit's type; another world's
        # commands are any of them.)
        if q and "type" in q and "unit-rules" in ctx:
            from . import invariants
            mem = invariants.Memory(st.writes)
            at = ctx["unit-rules"]["types"] + TYPE_SIZE * q["type"] + TYPE_ACTIONS
            words = [mem.read32(at + 4 * w) or 0 for w in range(5)]
            own = [c for c in COMMANDS if words[c >> 28] & c & 0x0FFFFFFF]
        # Else any action the check knows: the game's callers pass a single
        # action, never none, two bits or a word past the five.
        pick = rng.choice(own) if own and rng.random() < 0.6 else rng.choice(COMMANDS)
        return [COMMANDS[0], COMMANDS[-1], 0x10000001, 0x20000001, 0x30000001, pick][e]
    if base == "command-list":
        n = [0, 1, 4][edge] if edge is not None else rng.choice((0, 1, 2, 3, 6))
        ints = [rng.randrange(8) for _ in range(n)]
        at = lay.place(0x18, 0)
        int_list(rng, lay, st, at, ints)
        ctx["list"] = ints
        return at
    if base == "command-list-int":
        ints = ctx.get("list")
        if ints is None:
            raise RuntimeError("a command-list-int needs a command-list before it")
        e = edge if edge is not None else rng.choices(range(3), (6, 3, 1))[0]
        return [rng.choice(ints) if ints else 0, rng.randrange(8), rng.getrandbits(32)][e] & M32
    if "command" not in ctx:
        raise RuntimeError(f"a {base} argument needs a command-unit before it")
    q = ctx["query"]
    if base == "command-x":
        ctx["command-target"] = target(rng, ctx, edge)
        return ctx["command-target"][0] & M32
    if base == "command-y":
        if "command-target" not in ctx:
            raise RuntimeError("a command-y needs a command-x before it")
        return ctx["command-target"][1] & M32
    if base in ("command-target", "command-carried"):
        e = edge if edge is not None else rng.choices(range(4), (1, 1, 6, 4))[0]
        # A unit to carry is one (its callers walk a tile's units), and so
        # is a stealth attack's target (unit_choose_stealth_target's walk
        # of the tile, 0x005b6981).
        if e == 0 and (base == "command-carried" or ctx.get("function") == "unit_can_stealth_attack"):
            e = 2
        chosen = [0, q["unit"], rng.choice(q["stack"] or [q["unit"]]), rng.choice(q["near"] or [q["unit"]])][e]
        if base == "command-carried" and chosen != q["unit"] and rng.random() < 0.6:
            # A scenario can provide matching telepads and travellers.
            # Independent random lists rarely put a traveller's own pad in
            # its list, so never exercise the hit-point and range checks.
            r = ctx["unit-rules"]
            pad = r["types"] + TYPE_SIZE * q["type"]
            traveller = r["types"] + TYPE_SIZE * unit_queries.read32(st, chosen + unit_queries.UNIT["type"])
            for at, bit in ((pad, 0x4000), (traveller, 0x8000)):
                w32(st, at + TYPE_ACTIONS + 4, unit_queries.read32(st, at + TYPE_ACTIONS + 4) | bit)
            int_list(rng, lay, st, traveller + TYPE_TELEPADS, [q["type"]], TELEPADS)
            w32(st, q["unit"] + unit_queries.UNIT["damage"], 0)
            if not q["army"] and rng.random() < 0.5:
                level = unit_queries.read32(st, q["unit"] + unit_queries.UNIT["experience"])
                levels = unit_queries.read32(st, places["scenario_experience"])
                hp = unit_queries.read32(st, levels + unit_queries.EXPR_SIZE * level + unit_queries.EXPR_HP) + \
                    unit_queries.read32(st, pad + unit_queries.TYPE["hit_point_bonus"])
                w32(st, q["unit"] + unit_queries.UNIT["damage"], hp - 1)
        if chosen and ctx.get("function") == "main_screen_issue_command":
            ranges.reached(st, "s1", "the city's right-click menu orders the unit it names (0x00422805)")
        return chosen
    if base == "command-type":
        popup_form(rng, lay, st, guests)
        e = edge if edge is not None else rng.choices(range(2), (3, 1))[0]
        return [q["type"], rng.randrange(ctx["unit-rules"]["n"])][e]
    if base == "command-city":
        e = edge if edge is not None else rng.choices(range(3), (3, 2, 2))[0]
        return [0, ctx["command"]["city"], rng.choice(ctx["city-query"]["cities"])][e]
    raise RuntimeError(f"unknown kind {base}")
