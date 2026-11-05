"""The moves for the overrides suite (gen_overrides.py;
civ3/game/unit_move.cpp, docs/re/units.md, "Moving"). gen_overrides
registers the kinds among its combined ones, whose edge cases combine:

- move-unit: a unit of the commands' world (unit_commands.py's command-unit),
  its world's units as large as the game's (unit_queries.py's, with their
  animations), and what the moves read beyond it: its vtable's step's end,
  step and set_target callbacks (thiscall2) and clear_orders (thiscall0)
  beside the commands' (thiscall3), and the AI's query of its escorters
  (slot 0x24, unit_escorts_with_it, which sets both its flags) and its
  orders (slot 0x5c, thiscall0) that the settlers call; the units'
  escorters' vectors, a few ids or none, its chain of escortees, its group
  move and its orders, its path and its place before; its flag's captive,
  mostly none; the tiles' airfields, radar towers, outposts, camps, huts,
  colonies (whose list's objects have their owners) and city areas; the
  victory locations, now and then at a neighbour; the players' capitals,
  treaties, wars, reported barbarian attacks and races, the game's players,
  flags' rewards and unknown_514, the setup's flag rule, and the
  governments' military police;
- move-game: the game object of the same world, for its city-site check;
- strike-unit: a move-unit whose type has a bombard strength, as one that
  may strike from the air has; attack-unit: a move-unit whose world is a
  battle's too (unit_queries.py's battle-unit), for an attack;
- attack-x, attack-y, attack-toward: the tile an attack aims at, the
  unit's neighbour in one of the eight directions (mostly one with a unit
  to defend it in a battle's world), and that direction;
- move-x, move-y: a place: mostly a neighbour of the unit on the map,
  else its own, a city's, any tile, or none (-1);
- move-in-x, move-in-y: a place on the map: mostly a neighbour of the
  unit, else its own or a city's, which the AI's values look at;
- move-direction: a direction (neighbor_offset's): 1 to 8, as the callers
  pass;
- move-player: a player: mostly one of the world's, else -1 (where real
  games' callers pass it, else the world's last), 0, the unit's owner or
  any of the 32; move-killer, one of the world's, 0 or the unit's
  owner (a unit's killer, an airfield's taker);
- move-state: an order (Unit::State): mostly one set_state treats apart;
- move-job: a worker job (biq::WorkerJob::Job), mostly one of the units on
  the unit's tile;
- move-tile: the tile of the unit's place or a neighbour's, which makes the
  world as move-unit does;
- move-flags-kind, move-flags: the kind of a tile's flags (mostly 0, the
  overlays) and a mask of a few overlay bits, the airfield's, radar tower's
  and outpost's now and then;
- move-terrain: a terrain type, mostly one of the 14, more often a base;
- move-building-id: a new airbase's, radar tower's or outpost's id, -1, as
  their callers pass it;
- move-other: another unit of the world, of the unit's stack or near it,
  now and then the unit itself.
- move-city: a city of the world, which makes the world as move-unit does.
- production-city: a found-city with a basic worker and defender available,
  citizens up to a metropolis's size, and a large sea for naval choices.
- move-unit-type, move-unit-type-or-none: a PRTO record of such a world,
  the first, the last or any, and for the second none (-1) too.
- found-unit, found-owner, found-city: a move-unit, move-owner or
  move-city whose world has what the founding of a city reads beyond the
  moves' (found()): the BLDG records of the cities' world, the
  civilizations' lists of city names (Tokyo, Istanbul and Tenochtitlan
  among them, and a list of none now and then) and governors' settings,
  the players' races, next names, city counts and flag units owed, the
  city list with room and free slots, the cities' names (some that the
  lists give), grace from the culture flip, timers and vtable (with the AI's
  unit types), the label of "New", the DIFF records' free units, the
  citizens' lists' starting capacity, the game's preference of the
  capital's governor, its difficulty and the modes of a defender, and the
  map's byte of the replay's kind;
- air-defence-unit: a found-unit whose type has the AI's strategy of air
  defence (7), which the AI's air defence moves;
- found-name: a city's name: mostly none, else an empty one, a new one, a
  city's of the world or one too long;
- found-id: a city's id: mostly -1, else a free slot, one or three past the
  last, one in use, one past the capacity, or -1 with the list full;
- found-race, found-player, found-own-id: a race (-1 or a civilization), a
  player of the world (mostly the unit's owner), and the city's id (mostly
  its own);
- found-turns: a city's grace from the culture flip, 10 or 1, as its calls
  pass.
- capture-owner, capture-loser, capture-city, capture-citizen: a found-owner
  world with what the taking of a city reads beyond the founding's
  (capture()): a city of it, its owner (the loser) and its taker, the
  barbarians (player 0) or another player; the players' ids, races,
  governments, treasuries, counts of cities and capitals (the loser's
  mostly the city), also at the named globals, which the code reads apart
  where the game has one place; their custom names, relations,
  scores, cities lost, spaceships, cities by landmass and their vtable's
  AI's choices (slot_14, slot_18); the human players and the screen
  player as the edge's kind of capture has them (a raid of the
  barbarians, a person's capture on its screen, an AI's of the screen
  player's city, an AI's of another's); the game's flags of the score
  and of elimination, its count of cities lost and points of a citizen;
  the GAME section's rule that a city keeps its culture; the RULE's city
  levels and spaceship parts, the GOVT records' resettlement, the
  default citizen and the landmasses; the buildings' names, Civilopedia
  entries and culture, the civilizations' adjective and noun, unit
  types that plunder now and then; the city's level, size, shields,
  culture by player, animation, name and citizens (at least one, mostly
  of the taker's or the loser's race, mostly of the city), the other
  cities' citizens, now and then the loser's; the units on the city's
  tile, mostly the loser's, their races and captives' races, and the
  units' cities of the AI. For the razing and a player's end
  (city_raze.cpp, player_end.cpp) also the city's order and the owners'
  counts of orders, the nearest city (city_turn.NEAREST_CITY), the game's
  flags of regicide and a new start, its end's kind, hotseat byte and last
  player, the GAME section's rules of kings and flag units, the players'
  scores, flags, mobilization and wars, unit types that found cities or
  are flag units, and now and then a map of no one's territory and
  occupiers (city_turn.NO_OCCUPIERS). The value is the taker's player
  (capture-owner), the loser's (capture-loser: now and then of no cities),
  the city (capture-city: now and then another) or a citizen of it;
- capture-unit: the unit that takes the city: the world's moving unit,
  none (a culture flip's) or another;
- capture-player: a player's id: the taker for the first argument of the
  kind, the loser for the second, now and then the other or any.
- flip-city: the city of a capture's world (flip()) with what the culture
  flip reads beyond it: the game's flag of cultural conversions, the city's
  grace, status bits, culture by player and citizens of the players' races,
  the players' capitals, difficulties, culture totals and turns of a lost
  capital, the DIFF records' citizens quelled per unit and the tiles'
  territory; its edge cases a city in its grace, a game without
  conversions, the owner's capital and a flip tested, and now and then the
  strongest claims, whose draws the multipliers' least change shows in.

For the workers' jobs the world has the terrains' and the jobs' records
whole, the map's records of the jobs and a vtable of its lookups and redraw,
the units on the tile at work on jobs, base terrains that TERR records have
and tiles of few overlays, the unit's tile mostly without a city and its
owner mostly a person's, and the buildings' lists of a few shapes: without
slots, full, or with room and free slots. Now and then a move-map's tiles
are four of its pool laid as a checkerboard of base terrains. For the air
missions, its types are aircraft now and then, with air defence and range,
its units on air superiority now and then and with air recons out, the
RULE's chances of an interception, and the game's vector of flak units of
up to four.

The kinds but the first need it first among the arguments (ecx), but for
move-direction and move-state, which need none."""

from __future__ import annotations

import random
import struct

from .state import choice_bytes
from . import city_queries, city_turn, dates, invariants, ranges, real_biq, territory, tile_rules, templates, unit_commands, \
    unit_queries, world as objects
from .harness import DATA, DATA_SIZE, ESP0, SLOT_GOODS, Sparse

M32 = 0xFFFFFFFF

# The unit's fields (unit.h) beyond the queries': its place before, its
# orders, the go-to's path and its length, its escortee and its flag's
# captive, its group move, its escorters' vector (first, last, end), its
# animation's bytes that set_state and the moves read.
UNIT_PREVIOUS, UNIT_STATE, UNIT_PATH, UNIT_PATH_LENGTH = 0x2C, 0x64, 0xC0, 0x1C0
UNIT_ESCORTEE, UNIT_CAPTIVE_TYPE, UNIT_CAPTIVE_RACE, UNIT_GROUP_MOVE = 0x1C4, 0x1EA, 0x1EC, 0x1E8
UNIT_ESCORTERS_FIRST, UNIT_24D, UNIT_22C, UNIT_AUTOMATED = 0x220, 0x24D, 0x22C, 0x68
UNIT_VTABLE, UNIT_SLOTS, STEP_END_SLOT, AI_LIKES_SLOT = 0x00, 0x70 // 4, 0x28, 0x2C
STEP_SLOT, SET_TARGET_SLOT, CLEAR_ORDERS_SLOT = 0x4C, 0x60, 0x68
AI_QUERY_SLOT, ORDERS_SLOT = 0x24, 0x5C
# The unit's methods beyond those, by their arguments' callbacks.
UNIT_METHODS = {0x10: "thiscall0", 0x18: "thiscall0", 0x1C: "thiscall0", 0x20: "thiscall0", 0x38: "thiscall1",
                0x44: "thiscall0", 0x48: "thiscall1", 0x50: "thiscall3", 0x54: "thiscall0", 0x58: "thiscall2",
                0x64: "thiscall0", 0x6C: "thiscall1"}
UNIT_IDS = unit_queries.UNIT_IDS
# A tile's (map.h): its overlays and their bits of a goody hut, a camp, an
# airfield, a radar tower and an outpost; its building's id, its territory
# and the city whose area it is in.
TILE_OVERLAYS, TILE_BUILDING, TILE_TERRITORY, TILE_AREA, TILE_RESOURCE, TILE_TRIBE = 0x28, 0x1C, 0x05, 0x6C, 0x08, 0x18
HUT, CAMP, AIRFIELD, RADAR, OUTPOST = 1 << 5, 1 << 7, 1 << 29, 1 << 30, 1 << 31
# The colonies' and victory locations' lists (id_list.h) and their objects:
# a colony's owner byte, a location's place as words.
COLONIES, COLONY_SIZE, COLONY_OWNER = 6, 0x30, 0x2C
# Why the players and the game have more of the colonies, airbases, radar
# towers and outposts than the sessions built (ranges.reached).
BUILT = "the players build as many as they like"
PLACES, PLACE_SIZE, PLACE_X, PLACE_Y = 4, 0x2C, 0x24, 0x28
ITEM = 0x1C
# The players' (player.h): treaties by other, and the game's players, its
# flags' gold and score (unknown_340[10], unknown_36c) and unknown_514.
PLAYER_SIZE = 0x20E4
PLAYER_TREATIES, PLAYER_BUILDING_COUNTS = 0xF30, 0x15DC
PLAYERS = 4
GAME_PLAYERS, GAME_FLAG_SCORE, GAME_FLAG_GOLD, GAME_514 = 0x68, 0x368, 0x36C, 0x514
# What units find (unit_finds.cpp): the players' vtables, whose AI's liking
# of a tech (slot 0x54) a hut asks, their era and research; the
# civilizations' records (0x974 bytes: has_trait first, the tribes' names
# at 0x14 of the first, the culture group at 0x90c); the techs' records
# (0x74 bytes: era, prerequisites, flags); the game's turn, cities and the
# tribes it uses (bytes from 0x70); the stub's new city (HUT_CITY) and unit
# (city_turn's SPAWNED_UNIT), and the game's popup form (POPUP_FORM).
PLAYER_SLOTS, PLAYER_TECH_LIKING, PLAYER_ERA, PLAYER_RESEARCH = 0x40, 0x54, 0xF4, 0xFC
CIV_SIZE, CIV_NAMES, CIV_GROUP, CIV_LEADER_GENDER = 0x974, 0x14, 0x90C, 0x910
# The popup's bytes that popup_show's stub reaches (its 0x1fd8).
POPUP_SHOWN = 0x1FDC
TECH_SIZE, TECH_ERA, TECH_PREREQS, TECH_FLAGS, TECHS = 0x74, 0x48, 0x58, 0x68, 8
BUILDING_REQUIRED_TECH, TYPE_REQUIRED_TECH = 0xDC, 0x74
# The AI's strategy of air defence (UnitType::ai_strategies' bit).
AIR_DEFENCE = 7
# The most resources a world names (city_queries' counts are below it).
GOODS_MAX = 8
GAME_TURN, GAME_CITIES, GAME_TRIBES, TRIBES, GAME_60, GAME_RACES = 0x54, 0x38, 0x70, 0x4C, 0x60, 0x6C
PLAYER_UNITS_BY_STRATEGY, PLAYER_FLAG_UNITS = 0x108, 0x11D0
HUT_CITY = city_turn.DATA + 0x8C
# CITY_MADE_MARK where the stub of a new city always gives one (HUT_CITY):
# a hut's city, which the game founds only on a site without a city, as its
# check of the site says (move-hut-kind), where the city list has room.
CITY_MADE, CITY_MADE_MARK = city_turn.DATA + 0x108, 0x4D414445
# The transport that unit_find_transport's stub gives: a unit of the world.
TRANSPORT = city_turn.DATA + 0x140
# The buildings' objects (tile.h's MapBuilding): id, place and owner, and
# an airbase's byte of its airlift; their tiles' overlay bits.
BUILDING_SIZE, BUILDING_ID, BUILDING_X, BUILDING_Y, BUILDING_OWNER = 0x34, 0x20, 0x24, 0x28, 0x2C
BUILDING_BITS = {"colony_list": 0, "airbase_list": 1 << 29, "radar_tower_list": 1 << 30, "outpost_list": 1 << 31}
# A city's vtable (city.h), in dwords: its methods that the moves and the
# tiles' recomputation of a city call are city_turn.py's callbacks.
CITY_SLOTS = 0x40
CITY_INSTRUCT_SLOT = 0x3C
# The AI's other slots that the production choice and the city's turn call
# (ai_production.cpp, ai_city_turn.cpp): the best attacker, defender and
# ship (0x1c to 0x24), the best worker tile (0x40), the defenders wanted
# (0x5c), the city's levels (0x60, 0x64) and slot 0x68's ask (0x68, 0x6c),
# guests of their arguments; and slots 0x2c, which the air transports ask
# of a city to rebase to (ai_fleet.cpp), and 0x30, which a unit's search of
# worker jobs asks (ai_units.cpp); and its methods of an argument, 0x28,
# 0x38 and 0x44, which the workers' search asks of a city, and 0x48, the
# count of the units it supports, which the terraformers compare.
CITY_AI_SLOTS = {0x1C: "thiscall0_type", 0x20: "thiscall2_type", 0x24: "thiscall0_type", 0x2C: "thiscall0", 0x30: "thiscall0", 0x40: "city_best_worker_tile_slot",
                 0x5C: "city_defenders_wanted",
                 0x60: "city_level", 0x64: "city_level", 0x68: "thiscall3", 0x6C: "city_method_6c",
                 0x28: "thiscall1", 0x38: "thiscall1", 0x44: "city_count_44", 0x48: "city_supported_units",
                 0x3C: "city_instruct_worker"}
# The network object's queue of moves' units (animation_queue.cpp).
MOVE_IDS = 0x44268
# The governments (GOVT, 0x1e8 bytes) and their military police limit.
GOVERNMENTS, GOVERNMENT_SIZE, GOVERNMENT_POLICE, GOVERNMENT_FREE_UNITS = 4, 0x1E8, 0x1AC, 0x1D0
STATES = (0, 1, 0x0F, 0x10, 0x1F, 0x20, 0x21, 0x22)
# The workers' jobs (worker_jobs.cpp): the units' moves used, work and job;
# the TERR records whole (0xf0 bytes: the movement costs, small, the job
# that changes the terrain, the
# dword of the cities', colonies' and impassable bytes, the bytes that allow
# an airfield, a fort, an outpost and a radar tower); the TFRM records whole
# (0x74 bytes: turns, tech and resources); the map's records of the jobs
# (0x14 bytes from 0x44: adds, removes, needs, TFRM, changes_terrain) and
# its vtable's tile lookups and redraw; the governments' worker rate; the
# unit types' worker strength; the tiles' terrain dword, whose bits 8 to 11
# are the base terrain, one a TERR record has, and their features, whose bit
# 28 is a forest's harvest.
UNIT_MOVES_USED, UNIT_JOB_PROGRESS, UNIT_JOB = 0x50, 0x54, 0x58
TERR_SIZE, TERRS, TERR_JOB, TERR_CITIES, TERR_ALLOW = 0xF0, 16, 0x70, 0x78, 0x7C
TERR_MOVEMENT, TERR_LANDMARK_MOVEMENT = 0x5C, 0xA0
TFRM_SIZE, TFRM_TURNS = 0x74, 0x44
MAP_JOBS, MAP_JOB_SIZE, MAP_TILE_XY, MAP_TILE_UNCHECKED, MAP_REDRAW, MAP_SLOTS = 0x44, 0x14, 0x30, 0x34, 0x80, 0x24
GOVERNMENT_WORKER_RATE, TYPE_WORKER_STRENGTH, TILE_TERRAIN, TILE_FEATURES = 0x1C0, 0x12C, 0x2C, 0x30
FOREST, HARVESTED = 7, 0x10000000
# The air missions (unit_air.cpp): the air class, the types' air defence
# and operational range, the units' status bit of a recon out, the recon's
# place and the orders of air superiority, and the game's vector of flak.
AIR_CLASS, TYPE_AIR_DEFENCE, TYPE_RANGE = 2, 0x134, 0x64
UNIT_STATUS, RECON_OUT, UNIT_RECON, AIR_SUPERIORITY = 0x48, 8, 0x6C, 0xF
FLAK_UNITS = 4
# The units' life (unit_life.cpp): the types' population cost and the
# players' counts of their units by type.
TYPE_POPULATION_COST, PLAYER_UNIT_TYPE_COUNTS = 0x68, 0x15F0
# And the abilities of a king and of ships that sink, the game's flags of a
# king's game, and the terrains of sea, ocean and jungle.
KING, SINKS_AT_SEA, SINKS_IN_OCEAN, KING_GAMES = 0x1D, 0xB, 0xC, 0x1800
SEA_TERRAIN, OCEAN, JUNGLE = 0xC, 0xD, 8
# The founding (city_founding.cpp): the civilizations' lists of city names
# (24 bytes each), their counts and the governors' settings; the players'
# races, next names, city counts and flag units owed; the cities' grace,
# names, timers' vector, citizens and population; their vtable's AI's unit
# types (best_unit_type, method_20); the labels' table's "New" (and the
# dword after it) and the room's label before it (unit_queries'); the DIFF records'
# free units (four counts), of the eight difficulties (a defender comes above
# the third); the game's preferences and the capital's
# governor's bit, and the modes of a defender and of the flags; the map's
# byte of the replay's kind.
CIV_CITY_NAMES, CIV_CITY_NAME_COUNT, CIV_GOVERNOR, CITY_NAME_SIZE = 0x14, 0x928, 0x94C, 24
PLAYER_RACE, PLAYER_NEXT_NAME, PLAYER_CITY_COUNT = 0x20, 0x1308, 0x194
CITY_GRACE, CITY_NAME, CITY_TIMERS, CITY_POPULATION = 0x58, 0x1E0, 0x37C, 0x134
BEST_UNIT_SLOT, DEFENDER_SLOT = 0x1C, 0x20
LABELS_FIRST, LABELS_NEW, LABELS_END = 0x314, (0x34C, 0x350), 0x354
DIFF_FREE_UNITS, FOUND_DIFFS = 0x4C, unit_queries.DIFFS
GAME_PREFERENCES, CAPITAL_GOVERNOR, DEFENDED_GAMES, FLAG_GAMES = 0x20, 1 << 20, 0x25C00, 0x24000
MAP_REPLAY_BYTE = 0x210
# The tiles' landmass (map.h), the game's few, and the game's and the
# players' counts of cities on each.
TILE_LANDMASS, LANDMASSES, GAME_PER_CONTINENT, PLAYER_CITIES_ON_LANDMASS = 0x1E, 4, 0x4F0, 0x1610
PLAYER_LANDMASS_FLAGS, MAP_CONTINENTS = 0x1600, 0x214
TYPE_BOMBARD_RANGE, TYPE_UPGRADE_TO = 0x4C, 0x78
# The names of the lists and of the cities: those the names' code treats
# apart, one that starts with the label, one that fills the field, and
# what rounds of the lists give.
LIST_NAMES = (b"Tokyo", b"Istanbul", b"Tenochtitlan", b"Rome", b"New York", b"nUEVA Vista", b"", b"TOKYO",
              b"Twenty-three letters!!x")
CITY_NAMES = LIST_NAMES + (b"New Rome", b"Rome 2", b"Neo-Tokyo", b"Not Constantinople", b"Mingapulco", b"1", b"2",
                           b"New Rome 2", b"Babylon")
# The labels of a new city's name, as the languages' texts have them: none
# empty, without which a name too long for its field to tell its rounds apart
# would be taken in every round (players::next_city_name).
NEW_LABELS = (b"New", b"New", b"Neu", b"Nueva")
JOBS = 13
JOB_BITS = (1, 2, 4, 8, 0x10, 0x40, 0x100, 0x10000000, AIRFIELD, RADAR, OUTPOST)
# The overlay bits a map's job adds and takes off (map.h's MapJob), as the
# map's constructor gives them: real games' maps' values.
# The jobs that change a terrain, which a TERR record names (docs/re/units.md,
# the jobs: planting and clearing a forest, clearing wetlands).
TERRAIN_JOBS = (5, 6, 7)
JOB_ADDS = (0, 1, 2, 4, 8, 16, 0x40000000, 0x80000000)
JOB_REMOVES = (0, 4, 8, 12, 64, 0x60000010, 0xA0000010, 0xC000001C, 0xE0000000)
BASES = (0, 1, 2, 3, 11, 12, 13)
BUILDINGS = {"move-colony": "colony_list", "move-airbase": "airbase_list", "move-radar-tower": "radar_tower_list",
             "move-outpost": "outpost_list"}
# The founding of cities (city_founding.cpp): the kinds that make a world as
# the moves' kinds do, with what found() adds.
FOUND_WORLDS = {"found-unit": "move-unit", "found-owner": "move-owner", "found-city": "move-city"}
# The taking of cities (city_capture.cpp): the players' fields that it reads
# beyond the founding's, at the named globals too where those have them
# (the code reads some of them through either, which the game keeps in
# one place); their vtable's AI's choices of keeping and of taking a city
# that goes over (slot_18, slot_14); the civilizations' vtable's adjective
# and noun; the BLDG records' names, Civilopedia entries and culture; a
# city's level, culture by player, animation and its CTPG byte that keeps
# one; the citizens' fields; the units' cities of the AI; the game's flags,
# its unknown_340's count of cities lost and points of a citizen taken; the
# RULE's spaceship parts and city levels, the GOVT's rule of resettlement,
# the default citizen and the map's landmasses.
CAPTURE_PLAYER = {"id": (0x1C, "players_id"), "race": (0x20, "players_race"), "capital": (0x2C, "players_capital"),
                  "gold_key": (0x44, "players_gold_key"), "gold_rest": (0x48, "players_gold_rest"),
                  "government": (0xA0, "players_government"), "city_count": (0x194, "players_city_count")}
PLAYER_CUSTOM_NAME, PLAYER_CUSTOM_NOUN, PLAYER_CUSTOM_ADJECTIVE, PLAYER_CUSTOM_GENDER = 0x10FC, 0x115C, 0x1184, 0x11AC
PLAYER_RELATIONS, PLAYER_SCORE, PLAYER_LOST, PLAYER_SCORE_3 = 0x1B0, 0x11CC, 0x15B4, 0x15C4
PLAYER_VICTORY_POINTS = 0x11CC
PLAYER_SPACESHIP, PLAYER_1608, PLAYER_160C, KEEP_SLOT, CONVERT_SLOT = 0x15FC, 0x1608, 0x160C, 0x18, 0x14
ALL_PLAYERS = 32
CIV_VTABLE_SLOTS, CIV_ADJECTIVE_SLOT, CIV_NOUN_SLOT, CIV_ATTITUDE_SLOT = 8, 0x08, 0x18, 0x20
BUILDING_NAME, BUILDING_CIVILOPEDIA, BUILDING_CULTURE = 0x44, 0x64, 0x98
CITY_LEVEL, CITY_CULTURE, CITY_ANIMATION, CITY_CTPG_28, CITY_SHIELDS = 0x5C, 0x140, 0xA4, 0x3B0, 0x44
CITY_OWNER, CITY_ID, CITY_X, CITY_SIZE, CITY_ORDER = 0x28, 0x20, 0x24, 0x138, 0x4C
ORDERED = {"players_improvements_ordered": 0x15E0, "players_units_ordered": 0x15F4}
# A player's end (player_end.cpp): the game's flags of regicide, mass
# regicide and a new start, and those it is mostly given; the game's end's
# kind, hotseat byte and last player (unknown_144); a player's score, flags
# and its flag of a new start had, mobilization and wars; a unit type's
# worker actions and their bit of founding cities.
END_GAMES = 0x1880
END_FLAGS = (0, 0, 0x80, 0x80, 0x880, 0x1880, 0x800)
GAME_END_KIND, GAME_OFFLINE_MP, GAME_LAST_PLAYER = 0x48, 0x339, 0x144
PLAYER_SCORE_FLOAT, PLAYER_FLAGS, PLAYER_RESPAWNED, PLAYER_MOBILIZED, PLAYER_AT_WAR = 0x4C, 0x40, 2, 0xA4, 0xD30
TYPE_WORKER_ACTIONS, FOUNDS_CITIES, TYPE_STRATEGIES, FLAG_STRATEGY = 0xB0, 2, 0x8C, 1 << 18
CITIZEN = {"status": (0x20, "B"), "tile": (0x21, "B"), "mood": (0x128, "<i"), "race_turn": (0x130, "<i"),
           "city_id": (0x134, "<i"), "index": (0x138, "<i"), "worker_type": (0x13C, "<i"), "race": (0x140, "<i"),
           "owner_race": (0x144, "<i"), "owner_turn": (0x148, "<i")}
UNIT_AI_CITY, UNIT_RACE, UNIT_CAPTIVE_RACE = 0x1C8, 0x38, 0x1EC
GAME_LOST_CITIES, GAME_CITY_POINTS, SCORE_GAMES, ELIMINATION_GAMES = 0x340, 0x360, 0x26000, 0x400
SCENARIO_DEFAULT_CITIZEN, GOVERNMENT_RESETTLES = 0x85C, 0x28
CONTINENTS, CONTINENT_TILES = 8, 0x24
TYPE_SPECIAL_ACTIONS, PLUNDERS = 0xAC, 0x10080000
# The kinds that make the world (as found-owner does, with capture()), and
# their edge cases: a raid of the barbarians, a person's capture on its
# screen, an AI's of the screen player's city and an AI's of another's.
CAPTURE_FIRST = ("capture-owner", "capture-loser", "capture-city", "capture-citizen")
# The culture flip (city_flip.cpp): the game's flag of cultural conversions,
# the city's status bits of disorder and celebration, the players'
# difficulty, culture total and turns of a lost capital, the DIFF records'
# citizens quelled per unit; the kind's edge cases: a city in its grace,
# a game without conversions, the owner's capital, and a flip tested.
# The leader's AI (ai_units.cpp) passes on an order of its frame that it
# never sets, whose dwords the dispatcher's call of Unit_ai_can_sacrifice
# leaves (docs/re/units.md, "The AI"): the unit's address as its id, 8
# below the entry esp, and the dispatcher's return address as its kind,
# which the order's turns read only as none of 0 to 2 (any code address
# is).
LEADER_ORDER, LEADER_ORDER_KIND = ESP0 - templates.ESP_SHIFT - 8, 0x00463671
FLIP_GAMES, CITY_STATUS, PLAYER_DIFFICULTY, PLAYER_CULTURE_TOTAL, PLAYER_CAPITAL_LOSS = 0x8000, 0x30, 0x30, 0x183C, 0x15C8
DIFF_QUELLED = 0x78
KINDS = {"move-unit": 4, "move-game": 4, "strike-unit": 4, "attack-unit": 4, "air-defence-unit": 4, "attack-x": 2, "attack-y": 1,
         "attack-toward": 1, "move-x": 5, "move-y": 1, "move-in-x": 3, "move-in-y": 1, "move-direction": 3,
         "move-player": 4, "move-killer": 4, "move-state": len(STATES),
         "move-owner": 2, "move-map": 1, "move-hut-kind": 8, "move-done": 2, "move-finder": 2, "move-type": 3,
         "move-job": 3, "move-tile": 2, "move-flags-kind": 3, "move-flags": len(JOB_ADDS), "move-terrain": 2,
         "move-building-id": 1, "move-other": 2, "move-city": 2, "found-unit": 4, "found-owner": 2, "found-city": 2,
         "found-name": 5, "found-id": 7, "found-race": 2, "found-player": 2, "found-own-id": 2,
         "found-turns": 5, "capture-owner": 4, "capture-loser": 2, "capture-city": 3, "capture-unit": 3,
         "capture-player": 3, "capture-citizen": 2, "flip-city": 4, "leader-unit": 4, "move-unit-type": 2,
         "move-unit-type-or-none": 3, "production-city": 160} | {k: 2 for k in BUILDINGS}
# The kinds that make the world, which a world's first argument is.
FIRST = ("move-unit", "move-game", "strike-unit", "attack-unit", "air-defence-unit", "move-owner", "move-map", "move-tile", "move-city", "production-city") + tuple(BUILDINGS) + tuple(FOUND_WORLDS) + \
    CAPTURE_FIRST + ("flip-city", "leader-unit")
GUESTS = {k: unit_commands.GUESTS["command-unit"] + (("thiscall2", None), ("thiscall6", None),
                                                    ("thiscall0_type", None), ("thiscall2_type", None),
                                                    ("thiscall0_landmass", None))
          for k in FIRST}
# And the player's slots that answer (city_turn.PLAYER_TURN_SLOTS), and the
# civilizations' name getters.
for _kind in GUESTS:
    GUESTS[_kind] += (("getter", None), ("civ_aggression", None), ("player_best_government", None),
                      ("city_best_worker_tile_slot", None), ("city_defenders_wanted", None))
    GUESTS[_kind] += tuple((g, None) for g in ("unit_count_2c", "unit_escorts_needed", "unit_escorts_with_it",
                                               "city_level", "city_method_6c",
                                               "city_count_44", "city_supported_units", "city_instruct_worker",
                                               "unit_tile_value", "unit_is_enemy_of_player"))
    GUESTS[_kind] += tuple((g, None) for g in sorted(set(city_turn.PLAYER_TURN_SLOTS.values()))
                           if not g.startswith("thiscall"))
GUESTS["found-unit"] += (("unit_wartime_enemy", None),)


def w32(st, a: int, v: int):
    st.write32(a, v)


def w16(st, a: int, v: int):
    st.write(a, (v & 0xFFFF).to_bytes(2, "little"))


def read_bytes(st, a: int, n: int) -> bytes:
    """The n bytes at `a` as the state's last write of them leaves them."""
    return st.read_written(a, n)


def place(lay, st, data: bytes | Sparse) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def continent_records(rng: random.Random, counts: tuple[int, ...]) -> Sparse:
    """The map's continents: random bytes but each one's count of tiles,
    one of `counts`."""
    data = Sparse((CONTINENT_TILES + 4) * CONTINENTS)
    for k in range(CONTINENTS):
        data.pack_into("<i", (CONTINENT_TILES + 4) * k + CONTINENT_TILES, rng.choice(counts))
    return data


def neighbours(x: int, y: int) -> list[tuple[int, int]]:
    return [(x + dx, y + dy) for dx, dy in unit_queries.NEIGHBOURS]


def on_map(m: dict, x: int, y: int) -> bool:
    return 0 <= x < m["width"] and 0 <= y < m["height"]


def on_its_tile(st, m: dict, city: int) -> bool:
    """Whether the city is on the map and its tile (one of the map's few,
    which other places share) names it, as the game's tiles do."""
    x, y = struct.unpack("<hh", read_bytes(st, city + CITY_X, 4))
    if not on_map(m, x, y):
        return False
    t = unit_queries.tile_of(m, x, y)
    return struct.unpack("<h", read_bytes(st, t + 0x1A, 2))[0] == unit_queries.read32(st, city + CITY_ID)


def tiles(rng: random.Random, st, ctx: dict, ux: int, uy: int):
    """The unit's tile's and its neighbours' buildings, camps, huts and city
    areas, as the game has them: a building's id with its kind's bit, the
    tile's owner of it its territory now and then."""
    m, cq = ctx["world-map"], ctx["city-query"]
    for x, y in [(ux, uy)] + neighbours(ux, uy):
        if not on_map(m, x, y):
            continue
        t = unit_queries.tile_of(m, x, y)
        flags = unit_queries.read32(st, t + TILE_OVERLAYS) & ~(HUT | CAMP | AIRFIELD | RADAR | OUTPOST)
        for bit, share in ((HUT, 0.15), (CAMP, 0.15), (AIRFIELD, 0.15), (RADAR, 0.1), (OUTPOST, 0.1)):
            if rng.random() < share:
                flags |= bit
        w32(st, t + TILE_OVERLAYS, flags)
        w16(st, t + TILE_BUILDING, rng.choice((-1, -1, rng.randrange(COLONIES))))
        # A camp's tribe one of the barbarians'.
        w16(st, t + TILE_TRIBE, rng.randrange(TRIBES) if rng.random() < 0.9 else -1)
    # Mostly no resource, as most tiles have none: a hut's gold redraws its
    # outcome on a tile with one, which with the world's few kinds at hand
    # may never end.
    # A resource, a city area and an owner are ones the world has: its
    # goods, the cities its list has, a player.
    for t in m["pool"] + [m["dummy"]]:
        resource = M32 if rng.random() < 0.95 or not cq["goods"] else rng.randrange(min(cq["goods"], 4))
        w32(st, t + TILE_RESOURCE, resource)
        w16(st, t + TILE_AREA, rng.choice((-1, -1, rng.choice(cq["listed"] or [-1]))))
        st.write(t + TILE_TERRITORY, bytes([rng.randrange(PLAYERS)]))


def buildings(rng: random.Random, lay, st, places: dict[str, int], ctx: dict, ux: int, uy: int):
    """The colonies', airbases', radar towers' and outposts' lists, of
    objects at the unit's place or around it, mostly, owned mostly by the
    world's players; their tiles name them and have their bits."""
    m = ctx["world-map"]
    ctx["buildings"] = {}
    for name, flag in BUILDING_BITS.items():
        if name not in places:
            continue
        items, objects = [], []
        for k in range(COLONIES):
            obj = Sparse(BUILDING_SIZE)
            x, y = rng.choice([(ux, uy)] + neighbours(ux, uy)) if rng.random() < 0.8 else \
                (rng.randrange(m["width"]), rng.randrange(m["height"]))
            obj.pack_into("<iHH", BUILDING_ID, k, x & 0xFFFF, 0)
            obj.pack_into("<H", BUILDING_Y, y & 0xFFFF)
            # Now and then another of the game's 32 players: a tile keeps a
            # byte per player from 0xae (airfield_remove's), past which an
            # owner of 32 or more would write.
            obj[BUILDING_OWNER] = rng.randrange(PLAYERS) if rng.random() < 0.9 else rng.randrange(32)
            obj[0x30] = 0 if rng.random() < 0.7 else 1
            a = place(lay, st, obj)
            objects.append(a)
            items.append(0 if rng.random() < 0.05 else a + ITEM)
            if on_map(m, x, y) and rng.random() < 0.7:
                t = unit_queries.tile_of(m, x, y)
                w16(st, t + TILE_BUILDING, k)
                if flag:
                    w32(st, t + TILE_OVERLAYS, unit_queries.read32(st, t + TILE_OVERLAYS) | flag)
        list_of(rng, lay, st, places[name], items)
        ctx["buildings"][name] = objects
        # The players' and the game's counts of them, which the makers and
        # the removals keep: those of the list's objects. The sessions
        # built a few at most, but nothing caps them.
        owners = [read_bytes(st, a + BUILDING_OWNER, 1)[0] for a, i in zip(objects, items) if i]
        player_off, game_off = territory.BUILDING_COUNTS[name]
        for p in range(32):
            w32(st, places["players"] + PLAYER_SIZE * p + player_off, owners.count(p))
            ranges.reached(st, places["players"] + PLAYER_SIZE * p + player_off, BUILT)
        if "game" in places:
            w32(st, places["game"] + game_off, len(owners))
            ranges.reached(st, places["game"] + game_off, BUILT)


def settle_capitals(st, places: dict[str, int]):
    """A player with cities has a capital, a city of its own in the list
    (the game moves the palace where it loses its capital): where the world
    gave it none, an empty slot or another's city, its first city in the
    list, or none and no cities where the list has none of its (a unit's
    spawn at its capital)."""
    slots = unit_queries.read32(st, places["city_list"] + 4)
    last = unit_queries.read32(st, places["city_list"] + 0x10)
    mem = invariants.Memory(st.writes)
    items = {i: unit_queries.read32(st, slots + 8 * i + 4) for i in range(last + 1 if slots and last < 0x80000000 else 0)}
    for k in range(PLAYERS):
        off = PLAYER_SIZE * k
        if not unit_queries.read32(st, places["players"] + off + PLAYER_CITY_COUNT):
            continue
        listed = [i for i, item in items.items() if item and mem.u8(item - 0x1C + 0x28) in (k, None)]
        capital = unit_queries.read32(st, places["players"] + off + 0x2C)
        if capital in listed:
            continue
        if listed:
            w32(st, places["players"] + off + 0x2C, listed[0])
            if "players_capital" in places:
                w32(st, places["players_capital"] + off, listed[0])
        else:
            w32(st, places["players"] + off + 0x2C, M32)
            if "players_capital" in places:
                w32(st, places["players_capital"] + off, M32)
            w32(st, places["players"] + off + PLAYER_CITY_COUNT, 0)
            w32(st, places["players_city_count"] + off, 0)


def list_of(rng: random.Random, lay, st, at: int, items: list[int]):
    """The list at `at` of the items (id_list.h), as the game has one: its
    slots to its capacity (the game's, 100 and doubled), its empty slots
    free now and then."""
    spare = rng.choice((0, 0, 2, 5))
    free = [k for k, i in enumerate(items) if i == 0 and rng.random() < 0.6]
    entries = bytearray(b"".join(struct.pack("<iI", -1, i) for i in items + [0] * spare))
    for k, slot in enumerate(free):
        struct.pack_into("<i", entries, 8 * slot, free[k + 1] if k + 1 < len(free) else -1)
    entries += unit_queries.spare_slots(len(items) + spare)
    st.write(at + 4, struct.pack("<Iiiii", place(lay, st, bytes(entries)), free[0] if free else -1, len(free),
                                 len(items) - 1, unit_queries.capacity(len(items) + spare)))


def finds(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict):
    """What a hut, a camp and a capture read beyond the moves' world."""
    r = ctx["unit-rules"]
    # The players' vtables, eras and research.
    slots = [rng.getrandbits(32) for _ in range(PLAYER_SLOTS)]
    slots[PLAYER_TECH_LIKING // 4] = guests["player_tech_value"].entry
    vtable = place(lay, st, b"".join(v.to_bytes(4, "little") for v in slots))
    for k in range(PLAYERS):
        at = places["players"] + PLAYER_SIZE * k
        w32(st, at, vtable)
        w32(st, at + PLAYER_ERA, rng.choice((0, 0, 0, 1)))
        w32(st, at + PLAYER_RESEARCH, rng.choice((M32, rng.randrange(TECHS))))
    # The civilizations, whole.
    civs = Sparse(CIV_SIZE * unit_queries.CIVS)
    has_trait = place(lay, st, guests["thiscall1"].entry.to_bytes(4, "little"))
    for k in range(unit_queries.CIVS):
        civs.pack_into("<I", CIV_SIZE * k, has_trait)
        civs.pack_into("<i", CIV_SIZE * k + CIV_GROUP, rng.randrange(5) if rng.random() < 0.95 else -1)
        # A regicide game's respawn asks this civilization's king type.
        civs.pack_into("<i", CIV_SIZE * k + 0x95C, rng.randrange(r["n"]))
    civs.pack_into("<I", CIV_NAMES, lay.place(0x18, 0))
    unit_queries.scenario_array(st, places, ctx, "civilizations", place(lay, st, civs), unit_queries.CIVS)
    # The scenario's resources, which a tile's resource names: their kinds
    # and the techs that show them (none), which the AI's pillage and the
    # tiles' visibility read; as many as the ids the world's tiles hold. Made
    # without the generator and placed apart (SLOT_GOODS), so that the
    # world's other draws and places stay as they were.
    if "scenario_goods" in places:
        # Each a real scenario's record (its yields and ratios), in turn.
        goods = Sparse(city_turn.GOOD_SIZE * GOODS_MAX)
        real = real_biq.file_records("GOOD")
        for g in range(GOODS_MAX):
            if real:
                record = real_biq.memory("GOOD", real[g % len(real)])
                goods[city_turn.GOOD_SIZE * g:city_turn.GOOD_SIZE * (g + 1)] = record
            goods.pack_into("<II", city_turn.GOOD_SIZE * g + city_turn.GOOD_TYPE, g % 3, 0)
            goods.pack_into("<I", city_turn.GOOD_SIZE * g + city_turn.GOOD_TECH, M32)
        st.write(SLOT_GOODS, goods)
        w32(st, places["scenario_goods"], SLOT_GOODS)
    # The techs, whole, and which the players know.
    if "scenario_techs" in places:
        techs = Sparse(TECH_SIZE * TECHS)
        for t in range(TECHS):
            techs.pack_into("<i", TECH_SIZE * t + TECH_ERA, rng.choice((0, 0, 1, 2, -1)))
            techs.pack_into("<4i", TECH_SIZE * t + TECH_PREREQS,
                            *[rng.choice((-1, -1, rng.randrange(TECHS))) for _ in range(4)])
            techs.pack_into("<I", TECH_SIZE * t + TECH_FLAGS, unit_queries.few(rng, (1, 7, 20), 0.3))
        unit_queries.scenario_array(st, places, ctx, "techs", place(lay, st, techs), TECHS)
    game = places["game"]
    w32(st, game + GAME_TURN, rng.choice((0, 10, 50, 51, 200)))
    w32(st, game + GAME_CITIES, rng.choice((0, 1, 4, 9)))
    st.write(game + GAME_TRIBES, choice_bytes(rng, "<B", (0, 0, 1), TRIBES))
    # The game's unknown_060 (0 in every game), whose bytes a hut of a
    # civilization of culture group -1 reads as its tribes' (the table less
    # 15 bytes).
    w32(st, game + GAME_60, 0)
    # And so its bit per RACE record of a player (game.h's races), the
    # players' races'.
    races = 0
    for k in range(PLAYERS):
        races |= 1 << unit_queries.read32(st, places["players_race"] + PLAYER_SIZE * k)
    w32(st, game + GAME_RACES, races)
    # The players' units by AI strategy (two arrays of 32 words), which a
    # hut's mercenaries count (real games' 0 to 159 and 0 to 25).
    # The first array also where the original reads it by its own global.
    for k in range(PLAYERS):
        # Its flag units owed (victory_points[1]), which a spawn at its
        # capital counts up.
        w32(st, places["players"] + PLAYER_SIZE * k + PLAYER_FLAG_UNITS, rng.choice((0, 0, 0, 1, 2)))
        counts = choice_bytes(rng, "<h", (0, 0, 1, 2, 5, 30), 32) + \
            choice_bytes(rng, "<h", (0, 0, 1, 2, 5, 25), 32)
        st.write(places["players"] + PLAYER_SIZE * k + PLAYER_UNITS_BY_STRATEGY, counts)
        if "players_units_by_strategy" in places:
            st.write(places["players_units_by_strategy"] + PLAYER_SIZE * k, counts[:0x40])
    # The RULE section's units and money resource.
    # Any PRTO and GOOD records a scenario's RULE section names (docs/re/bic.md).
    for name in ("scenario_start_unit_1", "scenario_basic_barbarian", "scenario_captured_unit"):
        if name in places:
            w32(st, places[name], rng.randrange(r["n"]))
            ranges.reached(st, places[name], RULE_RECORD)
    if "scenario_default_money_resource" in places:
        w32(st, places["scenario_default_money_resource"], rng.choice((M32, 0, 1)))
        ranges.reached(st, places["scenario_default_money_resource"], RULE_RECORD)
    for name in ("nearest_city_steps", "unknown_009e5ce4"):
        if name in places:
            w32(st, places[name], rng.choice((0, 1, 2, 4, 9)))
    # What the stubs give: a new city, a new unit, the popup form.
    city = Sparse(0x3C0)
    city.pack_into("<i", 0x20, rng.randrange(4))
    city[0x28] = rng.randrange(PLAYERS)
    w32(st, HUT_CITY, place(lay, st, city))
    spawned = Sparse(unit_queries.FULL_UNIT_SIZE)
    from . import world
    world.unit_init(spawned)
    spawned[0x38D] = 0
    spawned.pack_into("<i", unit_queries.UNIT["type"], rng.randrange(r["n"]))
    spawned.pack_into("<i", unit_queries.UNIT["owner"], rng.randrange(PLAYERS))
    w32(st, city_turn.SPAWNED_UNIT, place(lay, st, spawned))
    words = [rng.getrandbits(32) for _ in range(city_turn.POPUP_SLOTS)]
    words[city_turn.POPUP_TEXT // 4] = guests["thiscall6"].entry
    vtable = place(lay, st, b"".join(struct.pack("<I", w) for w in words))
    room = ctx.pop("popup-room", None)
    if room and room[1]:
        # A capture's popup, which its functions show: the room of one that
        # popup_show's stub writes the 0x1fd8 of (make_world).
        popup = Sparse(city_turn.POPUP_SHOWN)
        popup.pack_into("<I", 0, vtable)
        st.write(room[0], popup)
        w32(st, city_turn.POPUP_FORM, room[0])
        return
    # Else the popup where popup_show's stub's write of its 0x1fd8 stays
    # within the data region, over whatever is there.
    for end in range(DATA + 0x200 + city_turn.POPUP_SIZE, DATA + DATA_SIZE - POPUP_SHOWN - 0x100, 0x40):
        if lay.free(end - city_turn.POPUP_SIZE, end):
            popup = lay.place(city_turn.POPUP_SIZE, 0, end=end)
            w32(st, popup, vtable)
            w32(st, city_turn.POPUP_FORM, popup)
            break
    else:
        raise RuntimeError("no room in the data region for the popup form")


# Why a RULE section's unit or resource is any record (ranges.reached).
RULE_RECORD = "a scenario's RULE section names any of its PRTO and GOOD records (docs/re/bic.md, RULE)"


def make_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None) -> int:
    # The popup's room first, while the region has it in one piece (finds):
    # that of one that is shown for a capture's world, whose functions show
    # it.
    shown = any(k.startswith("capture-") or k == "flip-city" for k in ctx.get("unit-kinds", ()))
    ctx["popup-room"] = (lay.place(city_turn.POPUP_SHOWN if shown else city_turn.POPUP_SIZE, 0), shown)
    u = unit_commands.make_world(rng, lay, st, places, guests, ctx, edge)
    q, r, m = ctx["query"], ctx["unit-rules"], ctx["world-map"]
    ux, uy = q["x"], q["y"]
    units = [u] + q["stack"] + q["near"]
    # Its type moves: the moves and the AI divide by its move points.
    own = r["types"] + unit_queries.TYPE_SIZE * q["type"] + unit_queries.TYPE["movement"]
    w32(st, own, max(unit_queries.read32(st, own), 1))

    # The unit's vtable: the step's end, the commands' callback, the step
    # and set_target a disembarking unit calls, and clear_orders; and the
    # AI's query and its orders that the settlers call (ai_city_sites.cpp).
    slots = [rng.getrandbits(32) for _ in range(UNIT_SLOTS)]
    slots[AI_QUERY_SLOT // 4] = guests["unit_escorts_with_it"].entry
    slots[ORDERS_SLOT // 4] = guests["thiscall0"].entry
    slots[STEP_END_SLOT // 4] = guests["thiscall2"].entry
    slots[AI_LIKES_SLOT // 4] = guests["unit_count_2c"].entry
    slots[STEP_SLOT // 4] = guests["thiscall2"].entry
    slots[SET_TARGET_SLOT // 4] = guests["thiscall2"].entry
    slots[CLEAR_ORDERS_SLOT // 4] = guests["thiscall0"].entry
    # The escorters it wants (slot 0x14), which the AI's escorts ask, a
    # tile's value (slot 0x30), which its move to the best tile around it
    # asks, its sea (slot 0x34), which the carriers ask, and whether a
    # player or a unit is its enemy (slots 0x3c and 0x40), which its values
    # of a pillage, a bombardment and a strike ask.
    slots[0x14 // 4] = guests["unit_escorts_needed"].entry
    slots[0x30 // 4] = guests["unit_tile_value"].entry
    slots[0x34 // 4] = guests["thiscall0_landmass"].entry
    slots[0x3C // 4] = guests["unit_is_enemy_of_player"].entry
    slots[0x40 // 4] = guests["thiscall2"].entry
    # Its other methods (Unit::VirtualSlot) callbacks of their arguments,
    # which the AI asks of the units around it (whether one has enough
    # escorts, slot 0x20; its unknown_48 and unknown_64), but the
    # destructor, serialize, read and write, which nothing here calls.
    for slot, guest in UNIT_METHODS.items():
        slots[slot // 4] = guests[guest].entry
    vtable = place(lay, st, b"".join(v.to_bytes(4, "little") for v in slots))
    # Every unit of the world has it, as every unit of the game has the
    # Unit vtable.
    for v in units:
        w32(st, v + UNIT_VTABLE, vtable)
    w32(st, TRANSPORT, rng.choice(q["stack"] + q["near"] or [u]))

    # The units' escortees, escorters' vectors and group moves: the unit
    # escorts a chain that ends now and then, and a few others escort it;
    # each unit's escorters are the units that escort it, as set_escortee
    # keeps them both ways (docs/re/units.md, "The escorters"), so that no
    # walk of them comes back to a unit it has been through.
    ids = {unit_queries.read32(st, v + unit_queries.UNIT["id"]): v for v in units}
    uid = next(i for i, v in ids.items() if v == u)
    escortee = {i: -1 for i in ids}
    others = [i for i in ids if i != uid]
    chain = []
    if others and rng.random() < 0.3:
        chain = rng.sample(others, min(len(others), rng.choice((1, 1, 2))))
        for a_, b_ in zip([uid] + chain, chain):
            escortee[a_] = b_
    for i in others:
        if i not in chain and rng.random() < 0.2:
            escortee[i] = uid
    for i, v in ids.items():
        # Its ten slots, as the constructor's reset gives them (-1 free).
        n = unit_queries.ESCORTER_SLOTS
        mine = [e for e in ids if escortee[e] == i][:n]
        escorters = [M32] * n
        for k, e in zip(sorted(rng.sample(range(n), len(mine))), mine):
            escorters[k] = e
        first = place(lay, st, b"".join(e.to_bytes(4, "little") for e in escorters))
        st.write(v + UNIT_ESCORTERS_FIRST, struct.pack("<III", first, first + 4 * n, first + 4 * n))
        w32(st, v + UNIT_ESCORTEE, escortee[i])
        st.write(v + UNIT_GROUP_MOVE, b"\0")
    st.write(u + UNIT_GROUP_MOVE, bytes([0 if rng.random() < 0.6 else 1]))

    # Its orders, path, place before, flag and the bytes the animation
    # reads.
    # Its orders (docs/re/units.md: the states up to 0x22).
    w32(st, u + UNIT_STATE, rng.choice(STATES + (rng.randrange(0x23),)))
    # The go-to's length, as long as real games' paths (85 steps at most),
    # and its path's directions, 1 to 8 (map.h's neighbour directions), the
    # ones past its length a path's before.
    length = rng.choice((0, 0, 1, 2, 5, 85)) if rng.random() < 0.95 else rng.randrange(86)
    w32(st, u + UNIT_PATH_LENGTH, length)
    st.write(u + UNIT_PATH, choice_bytes(rng, "<B", (1, 2, 3, 4, 5, 6, 7, 8, 8), 0x100))
    px, py = rng.choice([(x, y) for x, y in neighbours(ux, uy) if on_map(m, x, y)] + [(ux, uy), (-1, -1)])
    st.write(u + UNIT_PREVIOUS, struct.pack("<ii", px, py))
    if rng.random() < 0.25:
        st.write(u + UNIT_CAPTIVE_RACE, bytes([rng.randrange(unit_queries.CIVS)]))
        w16(st, u + UNIT_CAPTIVE_TYPE, rng.randrange(r["n"]))
    st.write(u + UNIT_24D, bytes([rng.choice((0, 1))]))
    st.write(u + UNIT_AUTOMATED, bytes([rng.choice((0, 0, 1))]))

    tiles(rng, st, ctx, ux, uy)
    # The tile units' list as the game keeps it: its slots with room for a
    # few more, mostly, else full, which grows it; free slots on its free
    # list now and then.
    lst = places["tile_units"]
    last = unit_queries.read32(st, lst + 0x10)
    last = -1 if last == M32 else last
    used = read_bytes(st, unit_queries.read32(st, lst + 4), 8 * (last + 1)) if last >= 0 else b""
    spare = rng.choice((0, 2, 4, 4))
    free = [last + 1 + k for k in range(spare) if rng.random() < 0.5]
    # The room past the slots in use to the list's capacity (a game's: 100,
    # doubled), whose slots hold what a slot freed held, a unit's id.
    entries = bytearray(used + b"".join(struct.pack("<iI", -1, 0) for _ in range(spare))
                        + unit_queries.spare_slots(last + 1 + spare))
    for k, at in enumerate(free):
        struct.pack_into("<i", entries, 8 * at, free[k + 1] if k + 1 < len(free) else -1)
    w32(st, lst + 4, place(lay, st, bytes(entries) or bytes(8)))
    w32(st, lst + 0x08, free[0] if free else M32)
    w32(st, lst + 0x0C, len(free))
    w32(st, lst + 0x10, max(free) if free else last)
    w32(st, lst + 0x14, unit_queries.capacity(last + 1 + spare))
    # The cities' vtables: the methods the moves call when their tiles
    # change (slot 0x38) and those of their recomputation callbacks, and
    # the job the city has for a worker (slot 0x3c), which its choice of a
    # tile asks (ai_workers.cpp).
    slots = [rng.getrandbits(32) for _ in range(CITY_SLOTS)]
    for slot, guest in city_turn.CITY_METHODS.items():
        slots[slot // 4] = guests[guest].entry
    slots[CITY_INSTRUCT_SLOT // 4] = guests["thiscall4"].entry
    for slot, guest in CITY_AI_SLOTS.items():
        slots[slot // 4] = guests[guest].entry
    vtable = place(lay, st, b"".join(v.to_bytes(4, "little") for v in slots))
    for city in ctx["city-query"]["cities"]:
        w32(st, city, vtable)
        # Its unknown_5c (1 in a new city), the radius of the tiles around
        # it that the workers' search walks.
        st.write(city + CITY_LEVEL, struct.pack("<i", rng.choice((1, 1, 0, 2))))
    # The name of a leader that the stub of a player's gives
    # (hall_of_fame.HOF_LEADER), which a hut's message names.
    w32(st, city_turn.HOF_LEADER, place(lay, st, b"Leader\0"))
    # The players' victory points (player.h's four), which a hut's gold adds
    # to: the score, the flag units owed, the victory locations' share and
    # the fourth, small as a game's.
    for k in range(PLAYERS):
        st.write(places["players"] + PLAYER_SIZE * k + PLAYER_VICTORY_POINTS,
                 struct.pack("<iiii", rng.choice((0, 0, 25, 300)), rng.choice((0, 0, 1)), 0, rng.choice((0, 0, 50))))
    # The game's fighter, which an attack fights with, as the start or the
    # last battle left it (dates.py's fighter kind).
    st.write(places["fighter"], dates.fighter(rng, rng.random() < 0.7))
    # The game's trade network's map width, the map's (its set-up's,
    # 0x0057f210), by which the movement cost indexes its steps.
    if "trade_net" in places:
        w32(st, places["trade_net"] + 4, ctx["world-map"]["width"])
    # The nearest city that a unit's search of worker jobs asks for: one of
    # the world's; its distance and steps (find_nearest_city's stub leaves
    # them as the world has them), at least 1, as no two players' cities
    # share a tile; and, unless a capture's world says otherwise, units and
    # territory of someone's on the map (city_turn.NO_OCCUPIERS).
    if ctx["city-query"]["cities"]:
        w32(st, city_turn.NEAREST_CITY, rng.choice(ctx["city-query"]["cities"]))
    for name in ("unknown_009e5ce4", "nearest_city_steps"):
        w32(st, places[name], rng.choice((1, 2, 5, 12)))
    w32(st, city_turn.NO_OCCUPIERS, 0)

    buildings(rng, lay, st, places, ctx, ux, uy)
    finds(rng, lay, st, places, guests, ctx)
    # The victory locations, now and then at a neighbour of the unit.
    if "victory_location_list" in places:
        items = []
        for _ in range(PLACES):
            obj = Sparse(PLACE_SIZE)
            x, y = rng.choice(neighbours(ux, uy)) if rng.random() < 0.5 else (rng.randrange(m["width"]), 0)
            obj.pack_into("<H", PLACE_X, x & 0xFFFF)
            obj.pack_into("<H", PLACE_Y, y & 0xFFFF)
            items.append(0 if rng.random() < 0.1 else place(lay, st, obj) + ITEM)
        w32(st, places["victory_location_list"] + 4, place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)))
        w32(st, places["victory_location_list"] + 0x10, PLACES - 1)

    # The players: capitals mostly the world's cities, treaties, wars and
    # the barbarian attacks they have heard of.
    # Treaties and wars are both ways, and none with itself
    # (invariants.relations).
    cities = len(ctx["city-query"]["cities"])
    treaties = invariants.mutual(lambda: rng.choice((0, 0, 1, 4, 5, 2)), 32)
    wars = invariants.wars(rng)
    invariants.toward(st, places["players"], PLAYER_TREATIES, treaties, range(PLAYERS))
    invariants.toward(st, places["players"], PLAYER_AT_WAR, wars, range(PLAYERS), 1)
    for k in range(PLAYERS):
        off = PLAYER_SIZE * k
        capital = rng.randrange(cities) if rng.random() < 0.8 else M32
        # The unit's owner has its capital, a city of its own, as the AI's
        # moves look it up unchecked (unit_ai_naval_transport): a world city
        # its.
        if k == ctx["query"]["owner"] and cities and k:
            capital = rng.randrange(cities)
            mine = ctx["city-query"]["cities"][capital]
            st.write(mine + CITY_OWNER, bytes([k]))
            ctx["city-query"]["city_owners"][capital] = k
        w32(st, places["players"] + off + 0x2C, capital)
        if "players_capital" in places:
            w32(st, places["players_capital"] + off, capital)
        st.write(places["players"] + off + PLAYER_TREATIES, b"".join(t.to_bytes(4, "little") for t in treaties[k]))
        # A nuclear target's diplomatic value counts alliances against
        # each player. These worlds start with no such alliances.
        st.write(places["players"] + off + city_turn.PLAYER_ALLIANCES, bytes(4 * 32))
        st.write(places["players"] + off + city_turn.PLAYER_EMBARGOES, bytes(4 * 32))
        st.write(places["players"] + off + city_turn.PLAYER_EMBASSY, bytes(32))
        st.write(places["players"] + off + city_turn.PLAYER_SPY, bytes(32))
        if "players_at_war" in places:
            st.write(places["players_at_war"] + off, wars[k])
        if "players_unknown_50" in places:
            st.write(places["players_unknown_50"] + off, choice_bytes(rng, "<B", (0, 0, 1), 0x4C))
        if "players_race" in places:
            w32(st, places["players_race"] + off, rng.randrange(unit_queries.CIVS))
    # The tiles each has discovered, which a tile it comes to see adds to.
    for k in range(32):
        w32(st, places["players"] + PLAYER_SIZE * k + territory.PLAYER_TILES_DISCOVERED,
            territory.tiles_discovered(rng, ctx["world-map"]))
    game = places["game"]
    # The players in the game: several of those the world sets up, as a
    # game has.
    w32(st, game + GAME_PLAYERS, rng.choice((0xF, 0xF, 0x7, 0x3, 0xB)))
    w32(st, game + GAME_FLAG_SCORE, rng.choice((0, 1, 10)))
    w32(st, game + GAME_FLAG_GOLD, 0)
    # Its byte at 0x514, 1 from the constructor (game.h), and the setup's
    # bool of the flags' respawn.
    b514 = rng.choice((0, 1))
    st.write(game + GAME_514, bytes([b514]))
    if b514:
        ranges.reached(st, game + GAME_514, "the GAME constructor's 1 (game.h, unknown_514)", 1)
    if "game_setup_respawn_flag" in places:
        w32(st, places["game_setup_respawn_flag"], rng.choice((0, 1, 1)))
    # The RULE's shield cost in gold, which a building's sale divides by
    # unchecked: never 0 in a game.
    w32(st, places["scenario_shield_cost_in_gold"], rng.choice((1, 2, 3, 4)))
    if "scenario_governments" in places:
        govs = Sparse(GOVERNMENT_SIZE * GOVERNMENTS)
        for g in range(GOVERNMENTS):
            govs.pack_into("<i", GOVERNMENT_SIZE * g + GOVERNMENT_POLICE, rng.choice((0, 0, 1, 3)))
            govs.pack_into("<i", GOVERNMENT_SIZE * g + 0x1A0, rng.choice((0, 1, 2)))
            govs.pack_into("<I", GOVERNMENT_SIZE * g + GOVERNMENT_WORKER_RATE, rng.choice((1, 1, 2, 3, 4)))
            # Its free units, in all and per town, city and metropolis, and
            # its units' cost in gold, as the stock rules' are.
            govs.pack_into("<5i", GOVERNMENT_SIZE * g + GOVERNMENT_FREE_UNITS, rng.choice((-1, 0)),
                           *(rng.choice((0, 1, 2, 4)) for _ in range(3)), rng.choice((1, 1, 2)))
        unit_queries.scenario_array(st, places, ctx, "governments", place(lay, st, govs), GOVERNMENTS)
    # What a city's happiness, which a military unit's police change,
    # reads as city_turn.py's worlds have it: the rules it divides by and
    # the players' counts of their buildings.
    for name in ("scenario_citizens_per_happy_face", "scenario_draft_turn_penalty", "scenario_riot_chance"):
        if name in places:
            w32(st, places[name], rng.choice((1, 2, 3, 20)))
    if "scenario_citizens" in places:
        unit_queries.scenario_array(st, places, ctx, "citizens", place(lay, st, city_turn.records(
            rng, city_turn.CTZNS, city_turn.CTZN_SIZE,
            [(city_turn.CTZN_LUXURY + 4 * k, lambda i: rng.choice((0, 0, 1))) for k in range(3)]
            + [(city_turn.CTZN_CORRUPTION, lambda i: rng.choice((0, 0, 1))),
               (city_turn.CTZN_CONSTRUCTION, lambda i: rng.choice((0, 1, 2))),
               (city_turn.CTZN_TECH, lambda i: M32 if rng.random() < 0.7 else rng.randrange(TECHS))])),
            city_turn.CTZNS)
    for city in ctx["city-query"]["cities"]:
        city_turn.city_turn(rng, lay, st, city, False, 3, ctx["city-query"]["n"], ctx["city-query"]["types"])
    if "players_building_counts" in places:
        n = max(ctx["city-query"]["n"], 1)
        for k in range(PLAYERS):
            counts = place(lay, st, choice_bytes(rng, "<h", (0, 0, 1, 2), n))
            w32(st, places["players"] + PLAYER_SIZE * k + PLAYER_BUILDING_COUNTS, counts)
            w32(st, places["players_building_counts"] + PLAYER_SIZE * k, counts)
    # The queues start empty, as the network object's reset leaves them.
    # A random time in an unwritten slot makes insertion shift thousands
    # of nonexistent animations and copy their unset fields.
    if "mp_object" in places:
        net = places["mp_object"]
        for at in (0x3A268, 0x6A268):
            st.write(net + at, bytes(4 * 0x2000))
        st.write(net + MOVE_IDS, b"\xff" * (4 * 0x2000))
        if rng.random() < 0.3:
            w32(st, net + MOVE_IDS + 4 * rng.randrange(4), unit_queries.read32(st, u + 0x20))
    jobs(rng, lay, st, places, guests, ctx)
    air(rng, lay, st, places, ctx)
    # The time scale that a new city's founding date is counted on.
    if unit_queries.FOUND_WORLDS & set(ctx.get("unit-kinds", ())):
        dates.timescale(rng, st, places)
    ctx["move"] = {"unit": u}
    if ctx.get("function") == "unit_set_state" and q["owner"] and on_map(m, ux, uy):
        # Cancelling a human group's go-to walks from its lead unit back
        # through its escorters, sending leave-group messages in a network
        # game. Independent orders rarely make that combination together.
        own_type = r["types"] + unit_queries.TYPE_SIZE * q["type"]
        slots = unit_queries.read32(st, places["unit_list"] + unit_queries.LIST_SLOTS)
        last = unit_queries.read32(st, places["unit_list"] + unit_queries.LIST_LAST)
        def independent(v):
            return unit_queries.read32(st, v + UNIT_ESCORTEE) == M32 and read_bytes(
                st, unit_queries.read32(st, v + UNIT_ESCORTERS_FIRST), 4 * unit_queries.ESCORTER_SLOTS) == \
                b"\xff" * (4 * unit_queries.ESCORTER_SLOTS)
        peers = [v for v in q["stack"] if unit_queries.read32(st, v + unit_queries.UNIT["owner"]) == q["owner"] and
                 slots and last != M32 and q["ids"][v] <= last and
                 unit_queries.read32(st, slots + 8 * q["ids"][v] + 4) and independent(v) and
                 unit_queries.read32(st, v + unit_queries.UNIT["container"]) == M32 and
                 unit_queries.read32(st, r["types"] + unit_queries.TYPE_SIZE *
                                    unit_queries.read32(st, v + unit_queries.UNIT["type"]) +
                                    unit_queries.TYPE["unit_class"]) == 0]
        destinations = [(n, x, y) for n, (x, y) in enumerate(neighbours((ux & ~1) | (uy & 1), uy), 1)
                        if on_map(m, x, y) and
                        unit_queries.read32(st, unit_queries.tile_of(m, x, y) + TILE_TERRAIN) >> 12 & 15 < 11]
        if peers and destinations and independent(u) and unit_queries.read32(st, own_type + unit_queries.TYPE["unit_class"]) == 0 and \
                unit_queries.read32(st, u + unit_queries.UNIT["container"]) == M32 and \
                unit_queries.read32(st, unit_queries.tile_of(m, ux, uy) + TILE_TERRAIN) >> 12 & 15 < 11:
            peer = peers[0]
            direction, tx, ty = destinations[0]
            for v in [u] + q["stack"] + q["near"]:
                x, y = struct.unpack("<ii", read_bytes(st, v + unit_queries.UNIT["x"], 8))
                if (x >> 1, y) == (ux >> 1, uy):
                    w32(st, v + unit_queries.UNIT["x"], (ux & ~1) | (uy & 1))
            q["x"] = (ux & ~1) | (uy & 1)
            w32(st, u + UNIT_ESCORTEE, q["ids"][peer])
            w32(st, unit_queries.read32(st, peer + UNIT_ESCORTERS_FIRST), q["ids"][u])
            for v in (u, peer):
                w32(st, v + UNIT_STATE, 0x10)
                w32(st, v + UNIT_MOVES_USED, 0)
                st.write(v + 0xB0, struct.pack("<ii", tx, ty))
                w32(st, v + UNIT_PATH_LENGTH, 1)
                st.write(v + UNIT_PATH, bytes([direction]))
            st.write(u + UNIT_GROUP_MOVE, b"\1")
            w32(st, places["screen_player"], q["owner"])
            for off in (unit_commands.GAME_HUMANS, GAME_PLAYERS):
                w32(st, places["game"] + off, unit_queries.read32(st, places["game"] + off) | (1 << q["owner"]))
            ctx["cancel-group"] = True
    if ctx.get("function") == "unit_start_science_age" and 0 < q["ids"][u] < PLAYERS:
        # The original compares the unit ID with the screen player's ID,
        # rather than its owner, before showing the leader's summary.
        w32(st, places["screen_player"], q["ids"][u])
    if ctx.get("function") == "unit_find_transport" and not q["army"]:
        # Attacker, defender and settler boarding have separate capacity
        # rules. Multiple strategy bits always select the attacker first.
        w32(st, r["types"] + unit_queries.TYPE_SIZE * q["type"] + TYPE_STRATEGIES,
            1 << rng.choice((0, 1, 12, 13)))
    if ctx.get("function") == "unit_start_turn" and on_map(m, ux, uy) and rng.random() < 0.25:
        # Jungle disease is only drawn for a fortified unit outside a
        # container whose type costs no population. Include that ordinary
        # combination, and both sides of its one-in-1000 draw. The LCG's
        # inverse seed below advances to 0x10000 (fraction 1/32768), not a
        # stubbed draw or a change to the game's chance.
        w32(st, u + UNIT_STATE, 1)
        w32(st, u + unit_queries.UNIT["container"], M32)
        t = r["types"] + unit_queries.TYPE_SIZE * q["type"]
        w32(st, t + TYPE_POPULATION_COST, 0)
        w32(st, t + unit_queries.TYPE["unit_class"], 0)
        abilities = unit_queries.read32(st, t + unit_queries.TYPE["abilities"])
        w32(st, t + unit_queries.TYPE["abilities"], abilities & ~((1 << SINKS_AT_SEA) | (1 << SINKS_IN_OCEAN)))
        tile = unit_queries.tile_of(m, ux, uy)
        w32(st, tile + TILE_TERRAIN,
            unit_queries.read32(st, tile + TILE_TERRAIN) & ~0xFF00 | JUNGLE << 12 | 2 << 8)
        if rng.randrange(2):
            w32(st, places["game"] + unit_queries.GAME_RANDOM_STATE, 0xE7DCA683)
    if ctx.get("function") == "unit_site_unclaimed":
        # Settlers and their transports keep the tile selected by slot
        # 0x60 in target_x/y. Constructor defaults alone never exercise a
        # claim's distance or the map's wrap at either edge.
        for other in q["stack"] + q["near"]:
            if unit_queries.read32(st, other + unit_queries.UNIT["owner"]) != q["owner"]:
                continue
            t = r["types"] + unit_queries.TYPE_SIZE * unit_queries.read32(st, other + unit_queries.UNIT["type"])
            w32(st, t + TYPE_STRATEGIES, 1 << rng.choice((10, 13)))
            tx, ty = rng.choice(((ux, uy), (0, 0), (m["width"] - 1, m["height"] - 1),
                                 (rng.randrange(m["width"]), rng.randrange(m["height"]))))
            if on_map(m, tx, ty):
                tx = (tx & ~1) | (ty & 1)
            st.write(other + 0xB8, struct.pack("<ii", tx, ty))
    if not {"found-unit", "found-owner", "found-city"} & ctx.get("unit-kinds", set()):
        ai_turn(rng, st, ctx)
    return u


def ai_turn(rng: random.Random, st, ctx: dict):
    """Include idle, unhurt units whose AI must choose a new task."""
    name = ctx.get("function", "")
    if name not in {"unit_ai_move_terraformer", "unit_ai_defence", "unit_ai_offence", "unit_ai_carrier",
                    "unit_ai_army", "unit_ai_naval_transport", "unit_ai_dispatch", "unit_ai_naval_power",
                    "unit_ai_naval_missile", "unit_ai_escort", "unit_ai_barbarian"}:
        return
    u, q = ctx["query"]["unit"], ctx["query"]
    # A pending path, damage and a captive each end many move functions
    # before their search. Real turns also start with none of those: keep
    # that combination together instead of hoping independent draws do.
    profile = rng.randrange(4)
    ctx["ai-profile"] = profile
    if name in ("unit_ai_move_terraformer", "unit_ai_naval_power", "unit_ai_defence", "unit_ai_offence") and profile < 3 and \
            on_map(ctx["world-map"], q["x"], q["y"]):
        # The two x values in a staggered map's pair name one tile.
        # Choose its valid parity without changing its tile-unit chain.
        x, y = q["x"], q["y"]
        nx = (x & ~1) | (y & 1)
        for v in q["ids"]:
            vx, vy = struct.unpack("<ii", read_bytes(st, v + unit_queries.UNIT["x"], 8))
            if (vx >> 1, vy) == (x >> 1, y):
                w32(st, v + unit_queries.UNIT["x"], nx)
        q["x"] = nx
    selected = [v for v in q["ids"] if struct.unpack("<ii", read_bytes(st, v + unit_queries.UNIT["x"], 8)) ==
                (q["x"], q["y"])]
    ctx["ai-stack"] = selected
    allied = all(unit_queries.read32(st, v + unit_queries.UNIT["owner"]) == q["owner"] for v in selected)
    def compatible_near(unit_class):
        return all(unit_queries.read32(st, ctx["unit-rules"]["types"] + unit_queries.TYPE_SIZE *
                                      unit_queries.read32(st, v + unit_queries.UNIT["type"]) +
                                      unit_queries.TYPE["unit_class"]) == unit_class for v in q["near"] if v in selected)
    if profile < 3:
        w32(st, u + UNIT_PATH_LENGTH, 0)
        w32(st, u + unit_queries.UNIT["damage"], 0)
        w32(st, u + UNIT_STATUS, unit_queries.read32(st, u + UNIT_STATUS) & ~4)
        st.write(u + UNIT_CAPTIVE_RACE, b"\xff")
    if profile == 0:
        # No nearby enemy, aircraft still moving or escort to wait for:
        # the stubbed predicates' false answers lead to the new-task scan.
        ctx["first-results"] = [0] * 64
        # A coast can have no transport at all. The find's pointer source
        # must permit that case too, not merely its random predicate.
        w32(st, TRANSPORT, 0)
    if name == "unit_ai_move_terraformer" and profile == 1 and not q["army"] and allied and compatible_near(0):
        r = ctx["unit-rules"]
        workers = [i for i in range(r["n"]) if
                   unit_queries.read32(st, r["types"] + unit_queries.TYPE_SIZE * i + unit_queries.TYPE["unit_class"]) == 0 and
                   not unit_queries.read32(st, r["types"] + unit_queries.TYPE_SIZE * i + unit_queries.TYPE["abilities"]) &
                   (1 << unit_queries.ARMY) and
                   unit_queries.read32(st, r["types"] + unit_queries.TYPE_SIZE * i + TYPE_STRATEGIES) & (1 << 12)]
        if workers:
            q["type"] = rng.choice(workers)
            w32(st, r["types"] + unit_queries.TYPE_SIZE * q["type"] + TYPE_STRATEGIES, 1 << 12)
            for v in selected:
                if unit_queries.read32(st, v + unit_queries.UNIT["owner"]) == q["owner"]:
                    w32(st, v + unit_queries.UNIT["type"], q["type"])
                    w32(st, v + unit_queries.UNIT["container"], M32)
                    w32(st, v + unit_queries.UNIT["damage"], 0)
            ctx["ai-home-terrain"] = 2
            ctx["worker-road"] = True
    own_type = ctx["unit-rules"]["types"] + unit_queries.TYPE_SIZE * q["type"]
    land_here = unit_queries.read32(st, own_type + unit_queries.TYPE["unit_class"]) == 0 or all(
        unit_queries.read32(st, v + unit_queries.UNIT["type"]) != q["type"] for v in q["near"] if v not in selected)
    if name in ("unit_ai_defence", "unit_ai_offence") and profile < 3 and not q["army"] and allied and compatible_near(0) and land_here:
        # A garrison with several independent defenders may release one
        # to search for a task. Random armies, passengers and escorters
        # otherwise leave every city with its last defender only.
        t = ctx["unit-rules"]["types"] + unit_queries.TYPE_SIZE * q["type"]
        w32(st, t + TYPE_STRATEGIES, 1 << int(name == "unit_ai_defence"))
        w32(st, t + unit_queries.TYPE["unit_class"], 0)
        w32(st, t + unit_queries.TYPE["defence"], max(1, unit_queries.read32(st, t + unit_queries.TYPE["defence"])))
        for v in [u] + q["stack"] + q["near"]:
            w32(st, v + UNIT_ESCORTEE, M32)
            first = unit_queries.read32(st, v + UNIT_ESCORTERS_FIRST)
            st.write(first, b"\xff" * (4 * unit_queries.ESCORTER_SLOTS))
        for v in selected:
            if unit_queries.read32(st, v + unit_queries.UNIT["owner"]) == q["owner"]:
                w32(st, v + unit_queries.UNIT["type"], q["type"])
                w32(st, v + unit_queries.UNIT["container"], M32)
                w32(st, v + unit_queries.UNIT["damage"], 0)
        ctx["ai-home-terrain"] = 2
        if profile == 2:
            # No early boarding or special mission need not mean every
            # later task fails too: leave the later searches independent.
            ctx["first-results"] = [0] * 8
            w32(st, TRANSPORT, 0)
    tile = unit_queries.tile_of(ctx["world-map"], q["x"], q["y"])
    if name == "unit_ai_naval_power" and profile in (1, 2) and not q["army"] and allied and compatible_near(1) and \
            read_bytes(st, tile + unit_queries.TILE_CITY, 2) == b"\xff\xff" and \
            read_bytes(st, tile + TILE_BUILDING, 2) == b"\xff\xff" and \
            not unit_queries.read32(st, tile + TILE_OVERLAYS) & (AIRFIELD | RADAR | OUTPOST):
        r = ctx["unit-rules"]
        ships = [i for i in range(r["n"]) if
                 unit_queries.read32(st, r["types"] + unit_queries.TYPE_SIZE * i + unit_queries.TYPE["unit_class"]) == 1 and
                 not unit_queries.read32(st, r["types"] + unit_queries.TYPE_SIZE * i + unit_queries.TYPE["abilities"]) &
                 (1 << unit_queries.ARMY)]
        if not ships:
            return
        q["type"] = rng.choice(ships)
        # A fleet can have no transport or carrier to escort. Its first
        # virtual query returns the sea it is actually sailing on.
        for i in range(ctx["unit-rules"]["n"]):
            at = ctx["unit-rules"]["types"] + unit_queries.TYPE_SIZE * i + TYPE_STRATEGIES
            w32(st, at, unit_queries.read32(st, at) & ~((1 << 10) | (1 << 11)))
        t = ctx["unit-rules"]["types"] + unit_queries.TYPE_SIZE * q["type"]
        w32(st, t + TYPE_STRATEGIES, 1 << 8)
        # Naval combat compares armed ships. A pair of unarmed random
        # types would give fighter_odds a zero denominator.
        for field in ("attack", "defence"):
            w32(st, t + unit_queries.TYPE[field], max(1, unit_queries.read32(st, t + unit_queries.TYPE[field])))
        for v in selected:
            w32(st, v + unit_queries.UNIT["type"], q["type"])
            w32(st, v + unit_queries.UNIT["container"], M32)
            w32(st, v + unit_queries.UNIT["damage"], 0)
        ctx["first-results"] = [int.from_bytes(read_bytes(st, tile + TILE_LANDMASS, 2), "little")]
        ctx["naval-sea"] = ctx["first-results"][0]
        ctx["ai-home-terrain"] = 11
    if name == "unit_ai_dispatch":
        # A single strategy is the normal PRTO form. Multiple random bits
        # otherwise almost always dispatch only the lowest few strategies.
        t = ctx["unit-rules"]["types"] + unit_queries.TYPE_SIZE * q["type"]
        w32(st, t + TYPE_STRATEGIES, 1 << rng.randrange(20) if profile else 0)


def air(rng: random.Random, lay, st, places: dict[str, int], ctx: dict):
    """What the air missions and the units' life read beyond the moves'
    world: and the types' population costs, small, kings and ships that
    sink, the players' counts of their units by type, a king's game, the
    selected unit and the unit's tile at sea now and then."""
    q, r = ctx["query"], ctx["unit-rules"]
    for k in range(PLAYERS):
        counts = place(lay, st, choice_bytes(rng, "<h", (0, 0, 1, 3), r["n"]))
        w32(st, places["players"] + PLAYER_SIZE * k + PLAYER_UNIT_TYPE_COUNTS, counts)
    for t in range(r["n"]):
        at = r["types"] + unit_queries.TYPE_SIZE * t
        w32(st, at + TYPE_POPULATION_COST, rng.choice((0, 0, 1, 2)))
        # Kings, and ships that sink at sea or in the ocean, now and then.
        abilities = unit_queries.read32(st, at + unit_queries.TYPE["abilities"])
        for b in (KING, SINKS_AT_SEA, SINKS_IN_OCEAN):
            abilities = abilities & ~(1 << b) | (1 << b if rng.random() < 0.2 else 0)
        w32(st, at + unit_queries.TYPE["abilities"], abilities)
        w32(st, at + TYPE_AIR_DEFENCE, rng.choice((0, 0, 1, 4)))
        # Its operational range, mostly small, else up to real games'
        # largest, 16 (the recorded sessions' PRTO records; the AI's walks
        # of the tiles in a longer one outlast Unicorn's limit).
        w32(st, at + TYPE_RANGE, rng.choice((0, 1, 4, 8)) if rng.random() < 0.95 else rng.randrange(17))
    # A king's game now and then, the unit selected on the main screen, and
    # its tile at sea, in the ocean or in the jungle.
    game = places["game"] + unit_commands.GAME_FLAGS
    w32(st, game, unit_queries.read32(st, game) | (KING_GAMES if rng.random() < 0.3 else 0))
    if "main_screen_unit" in places:
        w32(st, places["main_screen_unit"], q["unit"] if rng.random() < 0.3 else 0)
    m = ctx["world-map"]
    if on_map(m, q["x"], q["y"]) and rng.random() < 0.3:
        t = unit_queries.tile_of(m, q["x"], q["y"])
        terrain = unit_queries.read32(st, t + TILE_TERRAIN) & ~0xF000
        w32(st, t + TILE_TERRAIN, terrain | rng.choice((SEA_TERRAIN, OCEAN, JUNGLE)) << 12)
        if rng.random() < 0.3:
            w32(st, at + unit_queries.TYPE["unit_class"], AIR_CLASS)
    for v in [q["unit"]] + q["stack"] + q["near"]:
        status = unit_queries.read32(st, v + UNIT_STATUS) & ~RECON_OUT
        recon = rng.random() < 0.3
        w32(st, v + UNIT_STATUS, status | (RECON_OUT if recon else 0))
        if rng.random() < 0.3:
            w32(st, v + UNIT_STATE, AIR_SUPERIORITY)
        # The tile of its last air recon, with the status bit that it flew
        # one (docs/re/units.md, recon_x), else none.
        x, y = rng.choice(neighbours(q["x"], q["y"]) + [(q["x"], q["y"])]) if recon else (-1, -1)
        st.write(v + UNIT_RECON, struct.pack("<ii", x, y))
        if recon:
            ranges.reached(st, v + UNIT_RECON, "an air recon's tile, with its status bit (docs/re/units.md, "
                           "recon_x)", 8)
    for name in ("scenario_air_intercept_chance", "scenario_stealth_intercept_chance"):
        if name in places:
            w32(st, places[name], rng.choice((0, 50, 100, 100)))
    if "flak_units" in places:
        first = lay.place(4 * FLAK_UNITS, 0)
        n = rng.randrange(FLAK_UNITS + 1)
        st.write(places["flak_units"] + 4, struct.pack("<III", first, first + 4 * n, first + 4 * FLAK_UNITS))


def name_field(name: bytes) -> bytes:
    """A name in its 24 bytes, NUL-padded."""
    return name[:CITY_NAME_SIZE - 1].ljust(CITY_NAME_SIZE, b"\0")


def found(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict):
    """What the founding of a city reads beyond the moves' world (the
    module's doc)."""
    # A new city's object and the city list's growth are blocks of operator
    # new that the game never checks, so no allocation fails
    # (gen_overrides.make_args).
    ctx["allocations-hold"] = True
    # The RULE's cities per army, which the AI's production choice divides
    # by: 1 at least, as the editor allows it.
    if "scenario_cities_per_army" in places:
        w32(st, places["scenario_cities_per_army"], rng.choice((1, 4, 4, 8)))
    cq = ctx["city-query"]
    # The other units of the world have the unit's vtable, with the upgrade
    # (slot 0x44) that the AI's management of a city calls on those in it.
    q = ctx["query"]
    u = q["unit"]
    words = read_bytes(st, unit_queries.read32(st, u + UNIT_VTABLE), 4 * UNIT_SLOTS)
    vtable = place(lay, st, words[:city_turn.UNIT_UPGRADE_SLOT] + guests["thiscall0"].entry.to_bytes(4, "little")
                   + words[city_turn.UNIT_UPGRADE_SLOT + 4:])
    for v in [u] + q["stack"] + q["near"]:
        w32(st, v + UNIT_VTABLE, vtable)
    n, cities, players = cq["n"], cq["cities"], places["players"]
    w32(st, places["scenario_building_count"], n)
    # Made obsolete by the world's techs, whose known masks the game has.
    try:
        techs = unit_queries.read32(st, places["scenario_tech_count"])
    except KeyError:
        techs = city_queries.KNOWN
    records = city_queries.buildings(rng, n, techs, cq["goods"], False, ctx["unit-rules"]["n"])
    # The techs that the buildings and the unit types require: none or one
    # of the world's TECH records (finds()), whose eras the AI's strategic
    # value of a resource reads.
    for i in range(n):
        records.pack_into("<i", city_queries.BUILDING_SIZE * i + BUILDING_REQUIRED_TECH,
                          -1 if rng.random() < 0.6 else rng.randrange(TECHS))
    unit_queries.scenario_array(st, places, ctx, "buildings", place(lay, st, records), n)
    r = ctx["unit-rules"]
    for t in range(unit_queries.STARTING, r["n"]):
        w32(st, r["types"] + unit_queries.TYPE_SIZE * t + TYPE_REQUIRED_TECH,
            M32 if rng.random() < 0.6 else rng.randrange(TECHS))

    # The civilizations' lists of names, of one name at least: the next
    # name's index is the remainder by their count, which the original
    # divides by unchecked (player_next_city_name), as no RACE record has none.
    civs = unit_queries.read32(st, places["scenario_civilizations"])
    for k in range(unit_queries.CIVS):
        at = civs + CIV_SIZE * k
        count = rng.choice((1, 2, 3, 3, 5))
        names = b"".join(name_field(rng.choice(LIST_NAMES)) for _ in range(count))
        w32(st, at + CIV_CITY_NAMES, place(lay, st, names) if count else 0)
        w32(st, at + CIV_CITY_NAME_COUNT, count)
        # Its governor's settings and the improvements it never and often
        # builds, as real games' civilizations have them.
        st.write(at + CIV_GOVERNOR, struct.pack("<III", rng.choice((17, 21)), rng.choice((0, 0, 8, 32)),
                                                rng.choice((0, 2, 8, 0x7422))))
    # Their vtable with the slot that the AI's attitude asks first (0x20),
    # and the players' with the slots it calls (city_turn's of the start of
    # a turn), through which the nuclear targets reach it.
    words = [rng.getrandbits(32) for _ in range(city_turn.PLAYER_SLOTS)]
    for slot, guest in city_turn.PLAYER_TURN_SLOTS.items():
        if guest in guests:
            words[slot // 4] = guests[guest].entry
    player_vtable = place(lay, st, b"".join(struct.pack("<I", w) for w in words))
    for k in range(PLAYERS):
        w32(st, players + PLAYER_SIZE * k, player_vtable)
    slots = [unit_queries.read32(st, unit_queries.read32(st, civs))] + [rng.getrandbits(32) for _ in range(CIV_VTABLE_SLOTS)]
    slots[CIV_ATTITUDE_SLOT // 4] = guests["civ_aggression"].entry
    vtable = place(lay, st, b"".join(v.to_bytes(4, "little") for v in slots))
    for k in range(unit_queries.CIVS):
        w32(st, civs + CIV_SIZE * k, vtable)
    for k in range(PLAYERS):
        at = players + PLAYER_SIZE * k
        race = rng.randrange(unit_queries.CIVS)
        w32(st, at + PLAYER_RACE, race)
        w32(st, places["players_race"] + PLAYER_SIZE * k, race)
        # The index of its next name, which the names' remainder leaves at 0
        # or more (players::next_city_name), past the list's count now and
        # then, as a civilization of another list leaves it.
        w32(st, at + PLAYER_NEXT_NAME, rng.choice((0, 0, 1, 2, 3, 4, 6, 7, 11)))
        count = rng.choice((0, 1, 1, 1, 2, 6))
        w32(st, at + PLAYER_CITY_COUNT, count)
        w32(st, places["players_city_count"] + PLAYER_SIZE * k, count)
        w32(st, places["players_victory_points"] + 4 + PLAYER_SIZE * k, rng.choice((0, 0, 1)))

    # The city list with room, its free slots on its free list; the cities'
    # names, grace, timers (the vector of none, of fewer than the buildings,
    # as many or more) and population; the cities' vtable with the AI's
    # unit types, which the stub's new city (HUT_CITY) has too.
    list_of(rng, lay, st, places["city_list"], [0 if rng.random() < 0.1 else a + ITEM for a in cities])
    slots = [rng.getrandbits(32) for _ in range(CITY_SLOTS)]
    for slot, guest in city_turn.CITY_METHODS.items():
        slots[slot // 4] = guests[guest].entry
    slots[BEST_UNIT_SLOT // 4] = guests["thiscall0"].entry
    slots[DEFENDER_SLOT // 4] = guests["thiscall2"].entry
    for slot, guest in CITY_AI_SLOTS.items():
        slots[slot // 4] = guests[guest].entry
    vtable = place(lay, st, b"".join(v.to_bytes(4, "little") for v in slots))
    for a in cities + [unit_queries.read32(st, HUT_CITY)]:
        w32(st, a, vtable)
    for a in cities:
        st.write(a + CITY_NAME, name_field(rng.choice(CITY_NAMES)))
        w32(st, a + CITY_GRACE, rng.choice((0, 0, 1, 5, 10, -1)))
        # Its timers, one per BLDG record (docs/re/cities.md), in a block of
        # its own.
        m = n
        first = place(lay, st, bytes(4 * (m + 2)))
        st.write(a + CITY_TIMERS, struct.pack("<III", first, first + 4 * m, first + 4 * (m + rng.choice((0, 2)))))
        w32(st, a + CITY_POPULATION, rng.choice((0, 0, 1, 3)))
    w32(st, places["citizen_list_capacity"], rng.choice((8, 8, 1, 3)))

    # The labels' table: the room's (unit_queries') and "New".
    labels = unit_queries.read32(st, places["text_labels"])
    table = Sparse(LABELS_END - LABELS_FIRST)
    for o in (LABELS_FIRST, LABELS_FIRST + 4):
        table.pack_into("<I", o - LABELS_FIRST, unit_queries.read32(st, labels + o))
    label = place(lay, st, rng.choice(NEW_LABELS) + b"\0")
    for o in LABELS_NEW:
        table.pack_into("<I", o - LABELS_FIRST, label)
    w32(st, places["text_labels"], place(lay, st, table) - LABELS_FIRST)

    # The DIFF records, their free units few, two of them above the third
    # difficulty, where a defender comes; the game's difficulty one of them,
    # its preference of the capital's governor and its modes.
    diffs = Sparse(unit_queries.DIFF_SIZE * FOUND_DIFFS)
    for i in range(FOUND_DIFFS):
        at = unit_queries.DIFF_SIZE * i
        diffs.pack_into("<i", at + unit_queries.DIFF_BARBARIAN, rng.choice((0, 25, 50, 100)))
        diffs.pack_into("<4i", at + DIFF_FREE_UNITS, *(rng.choice((0, 0, 1, 2)) for _ in range(4)))
        diffs.pack_into("<ii", at + city_turn.DIFF_FREE_SUPPORT, rng.choice((0, 1, 4)), rng.choice((0, 1, 2)))
    unit_queries.scenario_array(st, places, ctx, "difficulties", place(lay, st, diffs), FOUND_DIFFS)
    game = places["game"]
    w32(st, game + unit_commands.GAME_DIFFICULTY, rng.randrange(FOUND_DIFFS))
    # The preferences of conquests.ini, as real games' players have them.
    preferences = rng.choice(objects.PREFERENCES) & ~CAPITAL_GOVERNOR
    governor = rng.random() < 0.5
    w32(st, game + GAME_PREFERENCES, preferences | (CAPITAL_GOVERNOR if governor else 0))
    if not governor:
        ranges.reached(st, game + GAME_PREFERENCES, "the preferences with the capital's governor off "
                       "(conquests.ini's, game.h)")
    flags = unit_queries.read32(st, game + unit_commands.GAME_FLAGS) & ~(DEFENDED_GAMES | FLAG_GAMES)
    w32(st, game + unit_commands.GAME_FLAGS, flags | rng.choice((0, 0, 0x400, 0x4000, 0x20000, DEFENDED_GAMES)))
    st.write(places["map"] + MAP_REPLAY_BYTE, bytes([rng.choice((0, 0, 1))]))
    # The tiles' landmasses, of the game's few, and the game's and the
    # players' counts of cities on each.
    m = ctx["world-map"]
    for t in m["pool"] + [m["dummy"]]:
        w16(st, t + TILE_LANDMASS, rng.randrange(LANDMASSES))
    # The map's count of them (its fields' globals), by which the AI walks
    # the players' arrays by landmass: the count, or 0 and the range.
    if "map_landmass_count" in places:
        by_count = rng.random() < 0.5
        st.write(places["map_landmass_count"], struct.pack("<H", LANDMASSES if by_count else 0))
        w32(st, places["map_landmass_low"], 0)
        w32(st, places["map_landmass_high"], LANDMASSES - 1)
    counts = lambda: place(lay, st, choice_bytes(rng, "<i", (0, 0, 1, 3), LANDMASSES))
    w32(st, game + GAME_PER_CONTINENT, counts())
    for k in range(PLAYERS):
        w32(st, players + PLAYER_SIZE * k + PLAYER_CITIES_ON_LANDMASS, counts())
    # What the AI's production choice reads of the players (#216): their
    # landmasses' flags and counts (0x1600, 0x1604, whose bits 1 and 2 the
    # naval power units read by sea), the copy of their
    # cities on each in the players_ global, and their counts by
    # improvement and unit type (0x15dc to 0x15f8); and what the AI's units
    # read (#217): their city by landmass (0x1608, an id or -1) and the unit
    # types' bombard ranges, the game's few.
    types = ctx["unit-rules"]["n"]
    ids = [-1, -1] + [unit_queries.read32(st, a + CITY_ID) for a in ctx["city-query"]["cities"]]
    for t in range(types):
        w32(st, ctx["unit-rules"]["types"] + unit_queries.TYPE_SIZE * t + TYPE_BOMBARD_RANGE, rng.choice((0, 1, 1, 2, 3)))
        # And what each type upgrades to, which the AI's production follows:
        # a later type or none, so that the chains end, as a PRTO record has.
        # Keep the starting worker and defender available. An arbitrary
        # upgrade into a different strategy can leave no buildable defender.
        later = list(range(t + 1, types)) if t >= unit_queries.STARTING else []
        w32(st, ctx["unit-rules"]["types"] + unit_queries.TYPE_SIZE * t + TYPE_UPGRADE_TO,
            rng.choice(later) if later and rng.random() < 0.5 else M32)
    shorts = lambda count: place(lay, st, choice_bytes(rng, "<h", (0, 0, 1, 2, 5), max(count, 1)))
    for k in range(PLAYERS):
        at = players + PLAYER_SIZE * k
        # A city's production weighs what this player pays all the others.
        st.write(at + city_turn.PLAYER_E30, choice_bytes(rng, "<i", (0, 0, 0, 3, 50), 32))
        w32(st, at + PLAYER_LANDMASS_FLAGS, place(lay, st, choice_bytes(rng, "<i", (0, 0, 1, 2, 3), LANDMASSES)))
        w32(st, at + PLAYER_LANDMASS_FLAGS + 4, place(lay, st, choice_bytes(rng, "<i", (0, 0, 1, 3, 2, 4, 6), LANDMASSES)))
        # Its targets by landmass (players.md's unknown_1608) are other
        # players' cities, which a change of owner clears.
        targets = [-1, -1] + [i for i, o, a in zip(ids[2:], ctx["city-query"]["city_owners"],
                                                    ctx["city-query"]["cities"]) if o != k and on_its_tile(st, m, a)]
        w32(st, at + PLAYER_LANDMASS_FLAGS + 8,
            place(lay, st, b"".join(struct.pack("<i", rng.choice(targets)) for _ in range(LANDMASSES))))
        # And unknown_160c, as unknown_1608, which the transports read.
        w32(st, at + PLAYER_LANDMASS_FLAGS + 12,
            place(lay, st, b"".join(struct.pack("<i", rng.choice(targets)) for _ in range(LANDMASSES))))
        # and the fleet's (#218): the copies of the arrays' addresses in
        # the players_ globals.
        if "players_cities_on_landmass" in places:
            w32(st, places["players_cities_on_landmass"] + PLAYER_SIZE * k,
                unit_queries.read32(st, at + PLAYER_CITIES_ON_LANDMASS))
        for name, off in (("players_unknown_1600", 0), ("players_unknown_1604", 4), ("players_unknown_1608", 8)):
            if name in places:
                w32(st, places[name] + PLAYER_SIZE * k, unit_queries.read32(st, at + PLAYER_LANDMASS_FLAGS + off))
        for off, count in ((0x15DC, n), (0x15E0, n), (0x15E4, n), (0x15F0, types), (0x15F4, types), (0x15F8, types)):
            w32(st, at + off, shorts(count))
        # Its arrays by GOOD record (player.h): the resources traded with
        # each player (3 bytes each), mostly none, and its spare copies.
        goods = max(ctx["city-query"]["goods"], 1)
        w32(st, at + 0x1614, place(lay, st, choice_bytes(rng, "<B", (0, 0, 0, 1), 0x60 * goods)))
        w32(st, at + 0x1618, place(lay, st, choice_bytes(rng, "<B", (0, 0, 1, 2), goods)))
    # And the game's arrays by improvement and unit type (game.h, 0x4fc to
    # 0x50c), of which the choice reads the governor's categories of each:
    # a bool, and masks of one category at least, as real games' have.
    masks = lambda count, size: place(lay, st, b"".join(
        (rng.randrange(2) if size == 1 else unit_queries.few(rng, (0, 1, 2, 3, 4), 0.3) | 1 << rng.randrange(5))
        .to_bytes(size, "little") for _ in range(max(count, 1))))
    for off, count, size in ((0x4FC, n, 1), (0x500, n, 4), (0x504, n, 4), (0x508, types, 4), (0x50C, types, 4)):
        w32(st, places["game"] + off, masks(count, size))
    # The map's continents, by landmass, and the players_ global's copy of
    # their address: some below 11 and 75 tiles, the choice's thresholds.
    continents = place(lay, st, continent_records(rng, (1, 10, 11, 74, 75, 300)))
    w32(st, places["map"] + MAP_CONTINENTS, continents)
    if "map_continents" in places:
        w32(st, places["map_continents"], continents)
    # The unit's byte of an animation, now and then none.
    if not unit_queries.full(ctx):
        raise RuntimeError("a found- world needs units as large as the game's (unit_queries.MOVE_WORLDS)")
    st.write(ctx["query"]["unit"] + 0x38D, bytes([rng.choice((0, 1, 1))]))
    ai_turn(rng, st, ctx)
    if "ai-home-terrain" in ctx:
        ai_home(lay, st, places, ctx)
    if "naval-sea" in ctx:
        naval_blockade(rng, lay, st, places, ctx)
    if ctx.get("function") == "unit_ai_move_terraformer" and ctx["ai-profile"] < 3:
        # A worker's normal peacetime turn can reach its road and job
        # choices instead of fleeing an enemy. Give its nearest-city
        # search an owned, listed city, as that search's owner filter does.
        for k in range(32):
            st.write(players + PLAYER_SIZE * k + PLAYER_AT_WAR, bytes(32))
            if "players_at_war" in places:
                st.write(places["players_at_war"] + PLAYER_SIZE * k, bytes(32))
        for i in range(r["n"]):
            at = r["types"] + unit_queries.TYPE_SIZE * i + unit_queries.TYPE["abilities"]
            w32(st, at, unit_queries.read32(st, at) & ~(1 << unit_queries.HIDDEN))
        slots = unit_queries.read32(st, places["city_list"] + 4)
        last = unit_queries.read32(st, places["city_list"] + unit_queries.LIST_LAST)
        owned = [a for a in cities if slots and read_bytes(st, a + CITY_OWNER, 1)[0] == q["owner"] and
                 last != M32 and unit_queries.read32(st, a + CITY_ID) <= last and
                 unit_queries.read32(st, slots + 8 * unit_queries.read32(st, a + CITY_ID) + 4)]
        if owned:
            city = rng.choice(owned)
            w32(st, city_turn.NEAREST_CITY, city)
            w32(st, u + UNIT_AI_CITY, rng.choice((M32, unit_queries.read32(st, city + CITY_ID))))
            w32(st, city + 0x250, 3 if ctx["ai-profile"] == 2 else 0)
            if ctx.get("worker-road") and ctx["city-query"]["goods"] > 1:
                # A worker can already stand on the resource for the
                # road it is choosing, next to its city's centre.
                m = ctx["world-map"]
                tile = unit_queries.tile_of(m, q["x"], q["y"])
                occupied = occupied_places(st, ctx)
                candidates = [(x, y) for x, y in neighbours(q["x"], q["y"]) if on_map(m, x, y) and not (x - y) & 1 and
                              (x, y) not in occupied]
                if candidates:
                    x, y = rng.choice(candidates)
                    old_x, old_y = struct.unpack("<hh", read_bytes(st, city + CITY_X, 4))
                    cid = unit_queries.read32(st, city + CITY_ID)
                    old = unit_queries.tile_of(m, old_x, old_y)
                    if read_bytes(st, old + unit_commands.TILE_CITY, 2) == struct.pack("<h", cid):
                        w16(st, old + unit_commands.TILE_CITY, -1)
                    st.write(city + CITY_X, struct.pack("<hh", x, y))
                    # A new land tile keeps this city at one coordinate;
                    # its old pool tile can name many unrelated positions.
                    data = objects.world_tile(rng, m["vtable"])
                    data.pack_into("<I", TILE_TERRAIN, 2 << 12 | 2 << 8)
                    data.pack_into("<I", unit_queries.TILE_UNIT, M32)
                    data.pack_into("<hhH", unit_queries.TILE_CITY, cid, -1,
                                   int.from_bytes(read_bytes(st, tile + TILE_LANDMASS, 2), "little"))
                    for off in (TILE_OVERLAYS, TILE_FEATURES):
                        data.pack_into("<I", off, 0)
                    data.pack_into("<I", TILE_RESOURCE, M32)
                    data[TILE_TERRITORY] = q["owner"]
                    data[0x21] = q["owner"]
                    at = place(lay, st, data)
                    index = (m["width"] >> 1) * y + (x >> 1)
                    m["tiles"][index] = at
                    m["pool"].append(at)
                    w32(st, m["array"] + 4 * index, at)
                    cq["city_tiles"][cq["cities"].index(city)] = at
                    if cq["cities"][cq["own"]] == city:
                        cq["x"], cq["y"] = x, y
                    good = rng.randrange(1, min(ctx["city-query"]["goods"], 4))
                    w32(st, tile + TILE_RESOURCE, good)
                    w32(st, tile + TILE_OVERLAYS, unit_queries.read32(st, tile + TILE_OVERLAYS) & ~3)
                    st.write(tile + TILE_TERRITORY, bytes([q["owner"]]))
                    w32(st, city + 0x9C, unit_queries.read32(st, city + 0x9C) & ~(1 << good))
        if ctx["ai-profile"] == 2:
            # A scenario with only bonus resources has no trade-resource
            # road to choose; a fed city then needs ordinary improvements.
            goods = unit_queries.read32(st, places["scenario_goods"])
            for i in range(GOODS_MAX):
                w32(st, goods + city_turn.GOOD_SIZE * i + city_turn.GOOD_TYPE, 0)
        # Scenarios can make the road and railroad available from the
        # start; those records use the ordinary no-tech/no-resource values.
        jobs = unit_queries.read32(st, places["scenario_worker_jobs"])
        for j in rng.sample(range(JOBS), rng.randrange(JOBS + 1)):
            st.write(jobs + TFRM_SIZE * j + TFRM_TURNS + 4, b"\xff" * 12)
    if ctx.get("function") in {"unit_ai_nuke", "unit_ai_icbm", "unit_ai_nuke_value", "unit_ai_naval_missile"}:
        # Nuclear targeting asks attitude_toward, which compares the
        # players' accumulated culture. A game with no razed cities can
        # have exactly the culture retained in these cities' records.
        for k in range(PLAYERS):
            total = sum(unit_queries.read32(st, city + CITY_CULTURE + 4 * k) for city in cities)
            w32(st, players + PLAYER_SIZE * k + PLAYER_CULTURE_TOTAL, total)
    if ctx.get("function") in {"unit_ai_nuke", "unit_ai_icbm", "unit_ai_nuke_value", "unit_ai_naval_missile", "unit_ai_naval_power",
                               "unit_ai_naval_transport", "unit_ai_offence", "unit_ai_defence"} and rng.random() < 0.75:
        # At war with every other active player, the target's neighbours
        # can all be enemies. Independent random answers at every tile
        # made that ordinary wartime case exponentially unlikely, and
        # could even answer that the unit was its own enemy.
        wars = [[int(a != b and a < PLAYERS and b < PLAYERS) for b in range(32)] for a in range(32)]
        for k, row in enumerate(wars):
            st.write(players + PLAYER_SIZE * k + PLAYER_AT_WAR, bytes(row))
            if "players_at_war" in places:
                st.write(places["players_at_war"] + PLAYER_SIZE * k, bytes(row))
        vtable = unit_queries.read32(st, u)
        w32(st, vtable + 0x3C, guests["unit_wartime_enemy"].entry)


def ai_home(lay, st, places, ctx):
    """Give the selected stack its own tile and exact-coordinate chain."""
    q, m = ctx["query"], ctx["world-map"]
    old = unit_queries.tile_of(m, q["x"], q["y"])
    data = Sparse(objects.TILE.size)
    # Copy initialized fields only; holes stay subject to the fill check.
    for at, chunk in st.writes:
        lo, hi = max(at, old), min(at + len(chunk), old + len(data))
        if lo < hi:
            data[lo - old:hi - old] = chunk[lo - at:hi - at]
    terrain = ctx["ai-home-terrain"]
    data.pack_into("<I", TILE_TERRAIN, terrain << 12 | terrain << 8)
    if terrain == 11:
        data.pack_into("<I", TILE_OVERLAYS, 0)
        data.pack_into("<I", TILE_FEATURES, 0)
        data.pack_into("<h", TILE_TRIBE, -1)
    city_slots = unit_queries.read32(st, places["city_list"] + unit_queries.LIST_SLOTS)
    city_last = unit_queries.read32(st, places["city_list"] + unit_queries.LIST_LAST)
    actual_city = next((city for city in ctx["city-query"]["cities"] if city_slots and city_last != M32 and
                        unit_queries.read32(st, city + CITY_ID) <= city_last and
                        unit_queries.read32(st, city_slots + 8 * unit_queries.read32(st, city + CITY_ID) + 4) and
                        struct.unpack("<hh", read_bytes(st, city + CITY_X, 4)) == (q["x"], q["y"])), None)
    if actual_city is None:
        data.pack_into("<h", unit_queries.TILE_CITY, -1)
    else:
        data.pack_into("<h", unit_queries.TILE_CITY, unit_queries.read32(st, actual_city + CITY_ID))
        data[0x21] = read_bytes(st, actual_city + CITY_OWNER, 1)[0]
    fleet = [q["ids"][v] for v in ctx["ai-stack"]]
    lst = places["tile_units"]
    slots = unit_queries.read32(st, lst + unit_queries.LIST_SLOTS)
    remaining, selected = [], []
    head = unit_queries.read32(st, old + unit_queries.TILE_UNIT)
    while head != M32:
        index = head
        head, uid = struct.unpack("<II", read_bytes(st, slots + 8 * index, 8))
        (selected if uid in fleet else remaining).append(index)
    # Partition the existing nodes, preserving insertion order and one
    # live slot per unit. Other tiles never pointed into this chain.
    def chain(nodes):
        for index, following in zip(nodes, nodes[1:] + [M32]):
            w32(st, slots + 8 * index, following)
        return nodes[0] if nodes else M32
    w32(st, old + unit_queries.TILE_UNIT, chain(remaining))
    data.pack_into("<I", unit_queries.TILE_UNIT, chain(selected))
    tile = place(lay, st, data)
    index = (m["width"] >> 1) * q["y"] + (q["x"] >> 1)
    m["tiles"][index] = tile
    m["pool"].append(tile)
    w32(st, m["array"] + 4 * index, tile)
    if actual_city is not None:
        cq = ctx["city-query"]
        cq["city_tiles"][cq["cities"].index(actual_city)] = tile


def occupied_places(st, ctx):
    """Actual occupied coordinates, independent of the map's pool aliases."""
    q, cq, m = ctx["query"], ctx["city-query"], ctx["world-map"]
    occupied = {struct.unpack("<ii", read_bytes(st, v + unit_queries.UNIT["x"], 8))
                for v in [q["unit"]] + q["stack"] + q["near"]}
    occupied |= {struct.unpack("<hh", read_bytes(st, city + CITY_X, 4)) for city in cq["cities"]}
    for buildings in ctx["buildings"].values():
        occupied |= {(int.from_bytes(read_bytes(st, b + BUILDING_X, 2), "little"),
                      int.from_bytes(read_bytes(st, b + BUILDING_Y, 2), "little")) for b in buildings}
    return {((x & ~1) | (y & 1), y) for x, y in occupied if on_map(m, x, y)}


def naval_blockade(rng, lay, st, places, ctx):
    """A fleet's enemy target city with a harbour on its sea."""
    q, cq, m = ctx["query"], ctx["city-query"], ctx["world-map"]
    if not cq["n"]:
        return
    slots = unit_queries.read32(st, places["city_list"] + 4)
    last = unit_queries.read32(st, places["city_list"] + unit_queries.LIST_LAST)
    targets = [city for city in cq["cities"] if slots and read_bytes(st, city + CITY_OWNER, 1)[0] != q["owner"] and
               on_its_tile(st, m, city) and last != M32 and unit_queries.read32(st, city + CITY_ID) <= last and
               unit_queries.read32(st, slots + 8 * unit_queries.read32(st, city + CITY_ID) + 4)]
    occupied = occupied_places(st, ctx)
    rng.shuffle(targets)
    for city in targets:
        cx, cy = struct.unpack("<hh", read_bytes(st, city + CITY_X, 4))
        city_tile = unit_queries.tile_of(m, cx, cy)
        land = int.from_bytes(read_bytes(st, city_tile + TILE_LANDMASS, 2), "little")
        if (cx - cy) & 1 or (cx, cy) == (q["x"], q["y"]) or land == ctx["naval-sea"] or \
                unit_queries.read32(st, city_tile + TILE_TERRAIN) >> 12 & 15 >= 11:
            continue
        coast = [(x, y) for x, y in neighbours(cx, cy) if on_map(m, x, y) and (x, y) not in occupied]
        if not coast:
            continue
        # A fresh tile avoids changing every other map coordinate that
        # shares a pool tile, or moving a city's or a unit's existing tile.
        x, y = rng.choice(coast)
        data = objects.world_tile(rng, m["vtable"])
        data.pack_into("<I", TILE_TERRAIN, 11 << 12 | 11 << 8)
        data.pack_into("<I", unit_queries.TILE_UNIT, M32)
        data.pack_into("<hhH", unit_queries.TILE_CITY, -1, -1, ctx["naval-sea"])
        data.pack_into("<I", TILE_OVERLAYS, 0)
        data.pack_into("<I", TILE_FEATURES, 0)
        data.pack_into("<I", TILE_RESOURCE, M32)
        data[TILE_TERRITORY] = read_bytes(st, city + CITY_OWNER, 1)[0]
        tile = place(lay, st, data)
        index = (m["width"] >> 1) * y + (x >> 1)
        m["tiles"][index] = tile
        m["pool"].append(tile)
        w32(st, m["array"] + 4 * index, tile)
        owner = places["players"] + PLAYER_SIZE * q["owner"]
        flags = unit_queries.read32(st, owner + PLAYER_LANDMASS_FLAGS)
        w32(st, flags + 4 * land, unit_queries.read32(st, flags + 4 * land) | 2)
        targets_at = unit_queries.read32(st, owner + PLAYER_LANDMASS_FLAGS + 8)
        w32(st, targets_at + 4 * land, unit_queries.read32(st, city + CITY_ID))
        # Its harbour permits the sea trade a fleet can cut off. Keep both
        # copies of the city's actual improvements in agreement.
        rules = unit_queries.read32(st, places["scenario_buildings"])
        w32(st, rules + city_queries.BUILDING["flags"], 1 << 20)
        w32(st, rules + city_queries.BUILDING["obsolete_by"], M32)
        for off in (city_queries.CITY_IMPROVEMENTS, city_queries.CITY_IMPROVEMENTS_TOO):
            bits = read_bytes(st, city + off, 32)
            st.write(city + off, bytes([bits[0] | 1]) + bits[1:])
        break


def found_value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int]) -> int:
    """A value of the founding's kinds that take from a world."""
    if "found" not in ctx:
        raise RuntimeError(f"a {base} argument needs a found- world before it")
    q, cq = ctx["query"], ctx["city-query"]
    if base == "found-name":
        e = edge if edge is not None else rng.choices(range(5), (4, 1, 3, 1, 1))[0]
        if e == 0:
            return 0
        name = [b"", b"Babylon", read_bytes(st, rng.choice(cq["cities"]) + CITY_NAME, CITY_NAME_SIZE).split(b"\0")[0]
                .swapcase()[:SCEN_CITY_NAME_SIZE - 1], b"A name filling the field"][e - 1]
        return scenario_city_name(rng, lay, st, name)
    if base == "found-id":
        lst = places["city_list"]
        last, capacity = unit_queries.read32(st, lst + 0x10), unit_queries.read32(st, lst + 0x14)
        last = -1 if last == M32 else last
        slots = unit_queries.read32(st, lst + 4)
        items = [unit_queries.read32(st, slots + 8 * i + 4) for i in range(last + 1)] if slots else []
        e = edge if edge is not None else rng.choices(range(7), (8, 2, 2, 1, 1, 1, 1))[0]
        free = [i for i, item in enumerate(items) if item == 0]
        used = [i for i, item in enumerate(items) if item]
        if e == 6:
            # The list holds 512 cities: none is made, nothing reads the
            # slots past its own, which hold none here, but the list's
            # slots and capacity are its last's (invariants.id_list).
            n = 0x200 + unit_queries.read32(st, lst + 0x0C)
            words = b"".join(struct.pack("<II", unit_queries.read32(st, slots + 8 * i), item)
                             for i, item in enumerate(items))
            if slots:
                w32(st, lst + 4, place(lay, st, words + bytes(8 * (n - len(items)))))
                w32(st, lst + 0x14, n)
            w32(st, lst + 0x10, n - 1)
            ranges.reached(st, lst + 0x10, "a game of 512 cities, the most (civ3/game/city_founding.cpp, "
                           "most_cities)", 8)
            return M32
        return [M32, rng.choice(free) if free else last + 1, last + 1, last + 3,
                rng.choice(used) if used else 0, capacity + 1][e] & M32
    if base == "found-race":
        e = edge if edge is not None else rng.choices(range(2), (1, 2))[0]
        return [M32, rng.randrange(unit_queries.CIVS)][e]
    if base == "found-player":
        e = edge if edge is not None else rng.choices(range(2), (3, 1))[0]
        return [q["owner"], rng.randrange(1, PLAYERS)][e]
    if base == "found-own-id":
        e = edge if edge is not None else rng.choices(range(2), (6, 1))[0]
        return [unit_queries.read32(st, ctx["found"] + 0x20), rng.randrange(8)][e]
    # found-turns: 10, or 1, as its two calls pass (0x00564faa's 1 or 10).
    e = edge if edge is not None else rng.randrange(5)
    return [10, 1, 10, 1, 10][e]


def capture_player(st, places: dict[str, int], k: int, field: str, v: int):
    """A player's field where `players` has it, and at its named global."""
    off, named = CAPTURE_PLAYER[field]
    w32(st, places["players"] + PLAYER_SIZE * k + off, v)
    if named in places:
        w32(st, places[named] + PLAYER_SIZE * k, v)


def capture_citizens(rng: random.Random, lay, st, city: int, races: list[int], least: int,
                     holes: bool = False) -> list[int]:
    """The city's citizens (at least `least`), of the races mostly, with
    the fields a change of owner and their resistance read, now and then
    an empty slot among them with `holes`; their addresses."""
    cid = unit_queries.read32(st, city + CITY_ID)
    count = rng.randrange(least, city_turn.CITIZENS + 1)
    block = lay.place(city_turn.CITIZEN_SIZE * count, 0) if count else 0
    items = []
    for i in range(count):
        data = Sparse(city_turn.CITIZEN_SIZE)
        # A civilization's race: no city's citizens are the barbarians' (0).
        race = rng.choice([v for v in races if v] or [1])
        # A bool, its tile of the city's 21, its mood, and its city, the
        # city it is a citizen of.
        values = {"status": rng.choice((0, 0, 0, 1)),
                  "tile": rng.randrange(21), "mood": rng.choice((0, 1, 1, 2, 3, 4)), "race_turn": rng.randrange(100),
                  "city_id": cid, "index": i,
                  "worker_type": rng.randrange(city_turn.CTZNS), "race": race,
                  "owner_race": M32 if rng.random() < 0.6 else rng.choice(races),
                  "owner_turn": M32 if rng.random() < 0.6 else rng.randrange(100)}
        for field, v in values.items():
            off, fmt = CITIZEN[field]
            data.pack_into(fmt, off, v & 0xFF if fmt == "B" else (v + 2 ** 31) % 2 ** 32 - 2 ** 31)
        st.write(block + city_turn.CITIZEN_SIZE * i, data)
        items.append(0 if holes and rng.random() < 0.05 else block + city_turn.CITIZEN_SIZE * i + ITEM)
    # Its slots to a capacity of the game's (8, doubled as it grows), and the
    # list's vtable, which nothing here reads.
    capacity = 8
    while capacity < count:
        capacity *= 2
    slots = place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)
                  + struct.pack("<iI", -1, 0) * (capacity - count))
    st.write(city + city_turn.CITY_CITIZENS, struct.pack("<IIiiiI", lay.place(0x20, 0), slots, -1, 0, count - 1,
                                                         capacity))
    # Its population's count of citizens, which a razing makes a slave of
    # each second of (city.h's CityPopulation).
    if count:
        w32(st, city + CITY_SIZE, count)
    return [i - ITEM for i in items if i]


def capture(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None):
    """What the taking of a city reads beyond the founding's world (the
    module's doc): a city of the world, its owner and its taker, as the
    edge's kind of capture has them (CAPTURE_FIRST's)."""
    q, r, m, cq = ctx["query"], ctx["unit-rules"], ctx["world-map"], ctx["city-query"]
    players, game = places["players"], places["game"]
    # The network records name game players, including unused (-1) slots.
    # Elimination walks all eight, even when this world's loser has no slot.
    if "mp_player_records" in places:
        for slot in range(1, 9):
            w32(st, places["mp_player_records"] + 0x63C * slot + 0x62C, rng.choice((-1, *range(1, PLAYERS))))
    kind = edge if edge is not None else rng.randrange(4)
    taker = 0 if kind == 0 else rng.randrange(1, PLAYERS)
    loser = rng.choice([k for k in range(1, PLAYERS) if k != taker])
    cities = cq["cities"]
    city = rng.choice(cities)
    cid = unit_queries.read32(st, city + CITY_ID)
    st.write(city + CITY_OWNER, bytes([loser]))
    # More cities of the loser now and then, which a new capital is chosen
    # among.
    for other in cities:
        if other != city and rng.random() < 0.4:
            st.write(other + CITY_OWNER, bytes([loser]))

    # The players: their ids, governments, treasuries, counts of cities, the
    # loser's capital mostly the city, their custom names, relations, scores,
    # spaceships and cities by landmass.
    races = [unit_queries.read32(st, players + PLAYER_SIZE * k + PLAYER_RACE) for k in range(PLAYERS)]
    for k in range(ALL_PLAYERS):
        w32(st, players + PLAYER_SIZE * k + CAPTURE_PLAYER["id"][0], k)
    parts = rng.choice((0, 2, 4, 10))
    if "scenario_spaceship_part_count" in places:
        w32(st, places["scenario_spaceship_part_count"], parts)
    landmass_cities = [unit_queries.read32(st, c + CITY_ID) for c in cities] + [M32]
    for k in range(PLAYERS):
        at = players + PLAYER_SIZE * k
        capture_player(st, places, k, "id", k)
        capture_player(st, places, k, "race", races[k])
        capture_player(st, places, k, "government", rng.randrange(GOVERNMENTS))
        total = rng.choice((0, 0, 1, 7, 100, 1000, 20000))
        key = rng.randrange(-100, 100)
        capture_player(st, places, k, "gold_key", key)
        capture_player(st, places, k, "gold_rest", total - key)
        count = rng.choice((1, 1, 2, 3, 6))
        capture_player(st, places, k, "city_count", count)
        if k == loser and rng.random() < 0.4:
            capture_player(st, places, k, "capital", cid)
        for off in (PLAYER_CUSTOM_NAME, PLAYER_CUSTOM_NOUN, PLAYER_CUSTOM_ADJECTIVE):
            st.write(at + off, b"Custom\0" if rng.random() < 0.2 else b"\0")
        w32(st, at + PLAYER_CUSTOM_GENDER, rng.randrange(2))
        st.write(at + PLAYER_RELATIONS, choice_bytes(rng, "<i", (0, 0, 1, 3, 0x10), 32 * 19))
        for off in (PLAYER_SCORE, PLAYER_SCORE_3):
            w32(st, at + off, rng.choice((0, 5, 100)))
        w32(st, at + PLAYER_LOST, rng.choice((0, 0, 1, 2, 4)))
        ship = choice_bytes(rng, "<h", (0, 0, 1), max(parts, 1))
        w32(st, at + PLAYER_SPACESHIP, place(lay, st, ship))
        for off in (PLAYER_1608, PLAYER_160C):
            w32(st, at + off, place(lay, st, b"".join(struct.pack("<I", rng.choice(landmass_cities))
                                                      for _ in range(LANDMASSES))))
    vtable = unit_queries.read32(st, players)
    for slot in (KEEP_SLOT, CONVERT_SLOT):
        w32(st, vtable + slot, guests["thiscall1"].entry)

    # Who plays: the kind's person on the screen, the AI's capture of the
    # screen player's city or of another's; the players in the game mostly
    # the four.
    humans = rng.getrandbits(PLAYERS) & ~1
    screen = rng.choice((taker, loser, rng.randrange(PLAYERS)))
    if kind == 1:
        humans, screen = humans | 1 << taker, taker
    elif kind == 2:
        humans, screen = humans & ~(1 << taker) | 1 << loser, loser
    elif kind == 3:
        humans &= ~(1 << taker)
        screen = rng.choice([k for k in range(PLAYERS) if k not in (taker, loser)])
    w32(st, game + unit_commands.GAME_HUMANS, humans)
    if "screen_player" in places:
        w32(st, places["screen_player"], screen)
    w32(st, game + GAME_PLAYERS, 0xF if rng.random() < 0.9 else rng.choice((0x7, 0xB, 0xD)))
    flags = unit_queries.read32(st, game + unit_commands.GAME_FLAGS) & ~(SCORE_GAMES | ELIMINATION_GAMES | END_GAMES)
    w32(st, game + unit_commands.GAME_FLAGS, flags | rng.choice((0, 0, 0x2000, 0x20000, 0x4000)) |
        (ELIMINATION_GAMES if rng.random() < 0.4 else 0) | rng.choice(END_FLAGS))
    # A player's end (player_end.cpp): the game's end not yet (-1) mostly, a
    # game not of hotseat mostly, the last player of the others' scores, the
    # rules of placing kings and flag units; the players' scores, flags of a
    # new start, mobilization and wars.
    w32(st, game + GAME_END_KIND, M32 if rng.random() < 0.8 else 6)
    offline = 0 if rng.random() < 0.9 else 1
    st.write(game + GAME_OFFLINE_MP, bytes([offline]))
    if offline:
        ranges.reached(st, game + GAME_OFFLINE_MP, "a hot seat or e-mail game (docs/re/multiplayer.md)", 1)
    last = rng.choice((PLAYERS - 1, PLAYERS - 1, 1, 31))
    w32(st, game + GAME_LAST_PLAYER, last)
    if last == 31:
        ranges.reached(st, game + GAME_LAST_PLAYER, "a game of all 32 players")
    for name in ("game_setup_auto_place_kings", "game_setup_place_captured_units"):
        if name in places:
            w32(st, places[name], rng.choice((0, 1, 1)))
    wars = invariants.wars(rng, 1 / 2, ALL_PLAYERS)
    for k in range(PLAYERS):
        at = players + PLAYER_SIZE * k
        st.write(at + PLAYER_SCORE_FLOAT, struct.pack("<f", rng.choice((0.0, 10.0, 25.5, 100.0))))
        # Its flags, as real games' players have them (to 508), and its
        # mobilization, a bool.
        flags = rng.getrandbits(8) & 0xFC
        w32(st, at + PLAYER_FLAGS, flags & ~PLAYER_RESPAWNED | (PLAYER_RESPAWNED if rng.random() < 0.2 else 0))
        mobilized = rng.choice((0, 1, 1))
        w32(st, at + PLAYER_MOBILIZED, mobilized)
        st.write(at + PLAYER_AT_WAR, bytes(wars[k]))
        if "players_mobilized" in places:
            w32(st, places["players_mobilized"] + PLAYER_SIZE * k, mobilized)
        if "players_at_war" in places:
            st.write(places["players_at_war"] + PLAYER_SIZE * k, bytes(wars[k]))
    w32(st, game + GAME_LOST_CITIES, rng.choice((1, 2, 5)))
    w32(st, game + GAME_CITY_POINTS, rng.choice((0, 1, 3)))
    if "game_setup_retain_culture" in places:
        st.write(places["game_setup_retain_culture"], bytes([rng.choice((0, 1))]))

    # The rules: the city levels, the governments' resettlement, the
    # default citizen, the landmasses; the buildings' names, links and
    # culture; the civilizations' adjective and noun; the unit types that
    # plunder.
    for k, v in enumerate((rng.choice((1, 4, 6)), rng.choice((8, 12)), 1000)):
        w32(st, places["scenario_city_level_max_size"] + 4 * k, v)
    if "scenario_governments" in places:
        govs = unit_queries.read32(st, places["scenario_governments"])
        for g in range(GOVERNMENTS):
            w32(st, govs + GOVERNMENT_SIZE * g + GOVERNMENT_RESETTLES, rng.choice((0, 0, 0, 1)))
    if "scenario" in places:
        default = rng.randrange(city_turn.CTZNS)
        w32(st, places["scenario"] + SCENARIO_DEFAULT_CITIZEN, default)
        if default:
            ranges.reached(st, places["scenario"] + SCENARIO_DEFAULT_CITIZEN, RULE_RECORD)
    if "map_continents" in places:
        w32(st, places["map_continents"], place(lay, st, continent_records(rng, (1, 20, 21, 300))))
    buildings = unit_queries.read32(st, places["scenario_buildings"])
    for b in range(cq["n"]):
        at = buildings + city_queries.BUILDING_SIZE * b
        st.write(at + BUILDING_NAME, name_field(b"Wonder %d" % b))
        st.write(at + BUILDING_CIVILOPEDIA, name_field(b"BLDG_%d" % b))
        w32(st, at + BUILDING_CULTURE, rng.choice((0, 0, 1, 3)))
    civs = unit_queries.read32(st, places["scenario_civilizations"])
    slots = [rng.getrandbits(32) for _ in range(CIV_VTABLE_SLOTS)]
    slots[0] = unit_queries.read32(st, unit_queries.read32(st, civs))
    # Its adjective and noun: texts of the record (getter answers it), as a
    # name getter gives one.
    slots[CIV_ADJECTIVE_SLOT // 4] = guests["getter"].entry
    slots[CIV_NOUN_SLOT // 4] = guests["getter"].entry
    vtable = place(lay, st, b"".join(v.to_bytes(4, "little") for v in slots))
    for k in range(unit_queries.CIVS):
        w32(st, civs + CIV_SIZE * k, vtable)
        # Its leader's gender, which the texts of a taking choose by.
        w32(st, civs + CIV_SIZE * k + CIV_LEADER_GENDER, rng.choice((0, 0, 1)))
    for t in range(r["n"]):
        at = r["types"] + unit_queries.TYPE_SIZE * t + TYPE_SPECIAL_ACTIONS
        # The action's bit in its word (an action's id has its word in its top
        # 4 bits, unit_type.h).
        bit = PLUNDERS & 0x0FFFFFFF
        w32(st, at, unit_queries.read32(st, at) & ~bit | (bit if rng.random() < 0.3 else 0))
        at = r["types"] + unit_queries.TYPE_SIZE * t + TYPE_WORKER_ACTIONS
        w32(st, at, unit_queries.read32(st, at) & ~FOUNDS_CITIES | (FOUNDS_CITIES if rng.random() < 0.2 else 0))
        at = r["types"] + unit_queries.TYPE_SIZE * t + TYPE_STRATEGIES
        w32(st, at, unit_queries.read32(st, at) & ~FLAG_STRATEGY | (FLAG_STRATEGY if rng.random() < 0.3 else 0))

    # The city: its level, size around the first, shields around the raid's
    # ten, name and citizens.
    st.write(city + CITY_LEVEL, struct.pack("<i", rng.choice((1, 1, 0, 2))))
    w32(st, city + CITY_SIZE, rng.choice((1, 1, 2, 5)))
    w32(st, city + CITY_SHIELDS, rng.choice((0, 5, 10, 11, 30)))
    # Every city's culture by player, mostly none of the taker's, as the
    # taking of another reads it too.
    for c in cities:
        st.write(c + CITY_CULTURE, choice_bytes(rng, "<i", (0, 0, 0, 3, 40), 32))
    # Every city's animation and plague (city.h's CityCtpg: its DataIO, of
    # its block of 0x20 to 0x2f, then as set up, 1, 0 and year 1, else the
    # year it caught it and its losses; the others free of it), which a
    # taking keeps.
    for c in cities:
        w32(st, c + CITY_ANIMATION, rng.choice((0, 0, 1, 2)))
        ctpg = c + CITY_CTPG_28 - 0x28
        infected = rng.choice((0, 1)) if c == city else 0
        st.write(ctpg + 4, struct.pack("<iIiiII", 0, int.from_bytes(b"CTPG", "little"), 0x10, 0, ctpg + 0x20,
                                       ctpg + 0x2C))
        st.write(ctpg + 0x1C, struct.pack("<iii", 1, 0, rng.choice((-1000, 50, 1800)) if infected else 1))
        st.write(ctpg + 0x28, bytes([infected]))
        w32(st, ctpg + 0x2C, rng.choice((1, 2, 5)) if infected else 0)
        if infected and c == city:
            ranges.reached(st, city + CITY_CTPG_28, "a city that a plague infects (docs/re/map.md, \"The plague\")", 1)
    st.write(city + CITY_NAME, name_field(rng.choice(CITY_NAMES)))
    # Its order, and its owner's counts of the improvements and units its
    # cities order, which a razing lowers (city_raze.cpp), at `players` and
    # at their named globals.
    kind = rng.choice((0, 1, 1, 2, 2))
    st.write(city + CITY_ORDER, struct.pack("<ii", rng.randrange(max(cq["n"] if kind == 1 else r["n"], 1)), kind))
    for name, off in ORDERED.items():
        for k in range(PLAYERS):
            counts = place(lay, st, choice_bytes(rng, "<h", (0, 1, 2, 7), max(cq["n"], r["n"], 1)))
            w32(st, players + PLAYER_SIZE * k + off, counts)
            if name in places:
                w32(st, places[name] + PLAYER_SIZE * k, counts)
    # The loser's nearest city, which takes a city's unhappiness where its
    # owner razes it: another of the world's.
    w32(st, city_turn.NEAREST_CITY, rng.choice([c for c in cities if c != city] or cities))
    # Now and then no one's units or territory on the map, where a player's
    # end may start an AI anew.
    if rng.random() < 0.3:
        w32(st, city_turn.NO_OCCUPIERS, 1)
        for t in ctx["world-map"]["pool"] + [ctx["world-map"]["dummy"]]:
            st.write(t + TILE_TERRITORY, b"\0")
    else:
        w32(st, city_turn.NO_OCCUPIERS, 0)
    citizens = capture_citizens(rng, lay, st, city, [races[taker], races[loser], races[rng.randrange(PLAYERS)]], 1)
    for other in cities:
        if other != city:
            capture_citizens(rng, lay, st, other, races, 1, True)

    # The units on its tile, mostly the loser's, some of them its city's,
    # all with the unit's vtable.
    x, y = struct.unpack_from("<hh", read_bytes(st, city + CITY_X, 4))
    vtable = unit_queries.read32(st, q["unit"] + UNIT_VTABLE)
    for v in q["stack"] + q["near"] + [q["unit"]]:
        w32(st, v + UNIT_VTABLE, vtable)
        if rng.random() < 0.5:
            st.write(v + unit_queries.UNIT["x"], struct.pack("<ii", x, y))
            w32(st, v + unit_queries.UNIT["owner"], loser if rng.random() < 0.8 else rng.randrange(PLAYERS))
        w32(st, v + UNIT_AI_CITY, cid if rng.random() < 0.3 else rng.choice(landmass_cities))
        # Its race, mostly the owner's (a new start's flag unit counts the
        # loser's), and its captive's race, mostly none.
        w32(st, v + UNIT_RACE, races[loser] if rng.random() < 0.5 else rng.choice(races))
        st.write(v + UNIT_CAPTIVE_RACE, bytes([0xFF if rng.random() < 0.7 else rng.choice(races) & 0xFF]))
    ctx["capture"] = {"taker": taker, "loser": loser, "city": city, "citizens": citizens, "players": 0}


def capture_value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
                  guests) -> int:
    """A value of the taking's kinds: a world's first, which makes it."""
    if base in CAPTURE_FIRST and "capture" not in ctx:
        value(rng, lay, st, "found-owner", None, ctx, places, guests)
        capture(rng, lay, st, places, guests, ctx, edge if base == "capture-owner" else None)
    if "capture" not in ctx:
        raise RuntimeError(f"a {base} argument needs a capture world before it")
    cap, q = ctx["capture"], ctx["query"]
    players = places["players"]
    if base == "capture-owner":
        return players + PLAYER_SIZE * (cap["taker"] if edge is not None or rng.random() < 0.95 else
                                        rng.randrange(PLAYERS))
    if base == "capture-loser":
        e = edge if edge is not None else rng.choices(range(2), (9, 1))[0]
        # Now and then it lost its last city, which a player's end asks.
        if rng.random() < 0.3:
            capture_player(st, places, cap["loser"], "city_count", 0)
        loser = players + PLAYER_SIZE * [cap["loser"], rng.randrange(PLAYERS)][e]
        # Its turns since another took its capital (1 for the turn it
        # lost it, else 0, as the games have them).
        w32(st, loser + PLAYER_CAPITAL_LOSS, rng.choice((0, 0, 1)))
        # Every player's score (a float of the games' 0 to some 5800), which
        # a player's end ranks the others by.
        for k in range(32):
            st.write(players + PLAYER_SIZE * k + PLAYER_SCORE_FLOAT,
                     struct.pack("<f", rng.choice((0.0, 0.0, 12.5, 250.75, 1830.0, 5000.0))))
        return loser
    if base == "capture-city":
        e = edge if edge is not None else rng.choices(range(3), (8, 1, 1))[0]
        others = [c for c in ctx["city-query"]["cities"] if c != cap["city"]] or [cap["city"]]
        return [cap["city"], rng.choice(others), cap["city"]][e]
    if base == "capture-unit":
        e = edge if edge is not None else rng.choices(range(3), (6, 2, 1))[0]
        return [q["unit"], 0, rng.choice(q["stack"] + q["near"] or [q["unit"]])][e]
    if base == "capture-player":
        first = cap["players"] == 0
        cap["players"] += 1
        e = edge if edge is not None else rng.choices(range(3), (8, 1, 1))[0]
        mine, theirs = (cap["taker"], cap["loser"]) if first else (cap["loser"], cap["taker"])
        return [mine, theirs, rng.randrange(PLAYERS)][e]
    # capture-citizen
    e = edge if edge is not None else rng.choices(range(2), (1, 2))[0]
    return [cap["citizens"][0], rng.choice(cap["citizens"])][e]


def flip(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None) -> int:
    """A city of a capture's world with what the culture flip reads beyond
    it (FLIP_GAMES's comment), as the edge's case has it; the city."""
    value(rng, lay, st, "found-owner", None, ctx, places, guests)
    capture(rng, lay, st, places, guests, ctx, None)
    cap, cities, players, game = ctx["capture"], ctx["city-query"]["cities"], places["players"], places["game"]
    city, loser = cap["city"], cap["loser"]
    e = edge if edge is not None else rng.choices(range(4), (1, 1, 1, 9))[0]
    # Now and then the strongest claims, whose draws the multipliers' least
    # change shows in: the owner in disorder, of no culture and without
    # its capital last turn, no units quelling.
    strong = e == 3 and rng.random() < 0.4
    # (A grace the game sets, 1 or 10, or one counted down from them.)
    w32(st, city + CITY_GRACE, rng.choice((1, 3, 10)) if e == 0 else
        (0 if rng.random() < 0.9 else rng.choice((-1, -5))))
    flags = unit_queries.read32(st, game + unit_commands.GAME_FLAGS) & ~FLIP_GAMES
    w32(st, game + unit_commands.GAME_FLAGS, flags | (0 if e == 1 else FLIP_GAMES))
    # The capitals: the owner's another city of the world, mostly, or none
    # (the city itself for its edge case); the others' a city or none.
    ids = [unit_queries.read32(st, c + CITY_ID) for c in cities]
    cid = unit_queries.read32(st, city + CITY_ID)
    others = [i for i in ids if i != cid] or [M32]
    for k in range(PLAYERS):
        if k == loser:
            capital = cid if e == 2 else rng.choice(others) if rng.random() < 0.85 else M32
        else:
            capital = rng.choice(ids) if rng.random() < 0.85 else M32
        capture_player(st, places, k, "capital", capital)
        # Their difficulty, culture (mostly the owner's less than the
        # others', which makes flips likelier; never negative, as the
        # owner's plus one is a divisor) and turns of a lost capital.
        at = players + PLAYER_SIZE * k
        level = rng.randrange(FOUND_DIFFS)
        culture = rng.choice([0, 0, 5, 40] if k == loser else [40, 100, 1000]) if rng.random() < 0.8 else \
            rng.choice((0, 5, 40, 100, 1000, 100000))
        if strong:
            culture = 0 if k == loser else 1000
        w32(st, at + PLAYER_DIFFICULTY, level)
        w32(st, at + PLAYER_CULTURE_TOTAL, culture)
        for name, v in (("players_difficulty", level), ("players_culture", culture)):
            if name in places:
                w32(st, places[name] + PLAYER_SIZE * k + (0x20 if name == "players_culture" else 0), v)
        w32(st, at + PLAYER_CAPITAL_LOSS, 1 if strong else rng.choice((0, 0, 0, 1)))
    diffs = unit_queries.read32(st, places["scenario_difficulties"])
    for i in range(FOUND_DIFFS):
        w32(st, diffs + unit_queries.DIFF_SIZE * i + DIFF_QUELLED, 1)
    # Its disorder and celebration now and then, its culture by player
    # mostly small, the players' others' above the owner's now and then.
    status = unit_queries.read32(st, city + CITY_STATUS) & ~3
    w32(st, city + CITY_STATUS, status | (1 if strong else rng.getrandbits(2) if rng.random() < 0.5 else 0))
    st.write(city + CITY_CULTURE, b"".join(struct.pack("<i", (0 if k == loser else 10) if strong else
                                                       rng.choice((0, 0, 1, 3, 10))) for k in range(32)))
    # Its citizens mostly of the other players' races, some resisting, and
    # the tiles around mostly theirs.
    races = [unit_queries.read32(st, players + PLAYER_SIZE * k + PLAYER_RACE) for k in range(PLAYERS)]
    capture_citizens(rng, lay, st, city, races, 0, True)
    m = ctx["world-map"]
    for t in m["pool"] + [m["dummy"]]:
        st.write(t + TILE_TERRITORY, bytes([rng.randrange(PLAYERS) if rng.random() < 0.95 else rng.randrange(32)]))
    return city


def jobs(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict):
    """What the workers' jobs read beyond the moves' world."""
    q, r, m = ctx["query"], ctx["unit-rules"], ctx["world-map"]
    if "scenario_terrains" in places:
        terrs = Sparse(TERR_SIZE * TERRS)
        for k in range(TERRS):
            at = TERR_SIZE * k
            # Its job, its movement costs and its bools (allow cities and
            # colonies, impassable and impassable by wheeled), as a TERR
            # record has them.
            job = rng.choice((M32, M32) + TERRAIN_JOBS)
            impassable = lambda: rng.choice((0, 0, 0, 1))
            terrs.pack_into("<I", at + TERR_JOB, job)
            for cost in (TERR_MOVEMENT, TERR_LANDMARK_MOVEMENT):
                terrs.pack_into("<I", at + cost, rng.choice((1, 1, 2, 3)))
            terrs.pack_into("<I", at + TERR_CITIES, rng.choice((0, 1, 1)) | rng.choice((0, 1, 1)) << 8
                            | impassable() << 16 | impassable() << 24)
            terrs[at + TERR_ALLOW:at + TERR_ALLOW + 4] = choice_bytes(rng, "<B", (0, 1, 1), 4)
            # Its bonuses and yields, as the constructor clamps them and
            # real rules have them (tile_rules.terrains'), which the AI's
            # worth of a terraforming weighs.
            for off, v in ((0x4C, rng.randrange(2)), (0x50, rng.randrange(3)), (0x54, rng.randrange(2)),
                           (0x58, rng.choice((0, 10, 25, 50, 100))), (0x64, rng.randrange(4)),
                           (0x68, rng.randrange(4)), (0x6C, rng.randrange(3))):
                terrs.pack_into("<i", at + off, v)
            # And its landmark's: whether it has one, and its yields,
            # bonuses, movement cost and defence.
            terrs[at + 0x84] = rng.choice((0, 0, 1))
            for i, v in enumerate(tile_rules.landmark(rng)):
                terrs.pack_into("<i", at + 0x88 + 4 * i, v)
        unit_queries.scenario_array(st, places, ctx, "terrains", place(lay, st, terrs), unit_queries.TERRAINS)
    if "scenario_worker_jobs" in places:
        tfrm = Sparse(TFRM_SIZE * JOBS)
        for j in range(JOBS):
            turns = rng.choice((1, 1, 2, 4, 10))
            tech = M32 if rng.random() < 0.3 else rng.randrange(unit_commands.TECHS + 1)
            resources = [M32 if rng.random() < 0.7 else rng.randrange(4) for _ in range(2)]
            tfrm.pack_into("<4I", TFRM_SIZE * j + TFRM_TURNS, turns, tech, *resources)
        unit_queries.scenario_array(st, places, ctx, "worker_jobs", place(lay, st, tfrm), JOBS)
    # The map's words, which gen_overrides writes over the map global's:
    # its jobs' records (map.h's MapJob), whose overlay bits the map's
    # constructor gives, of those real games' maps have.
    map_words = {}
    for j in range(JOBS):
        record = (rng.choice(JOB_ADDS), rng.choice(JOB_REMOVES), rng.choice((0, 0, 1, 16)),
                  j if rng.random() < 0.9 else rng.randrange(JOBS), M32 if rng.random() < 0.6 else j)
        for k, v in enumerate(record):
            map_words[(MAP_JOBS + MAP_JOB_SIZE * j) // 4 + k] = v
    words = [rng.getrandbits(32) for _ in range(MAP_SLOTS)]
    words[MAP_TILE_XY // 4] = guests["copy:map_tile_xy"].entry
    words[MAP_TILE_UNCHECKED // 4] = guests["copy:map_tile_unchecked"].entry
    words[MAP_REDRAW // 4] = guests["thiscall0"].entry
    map_words[0] = place(lay, st, b"".join(w.to_bytes(4, "little") for w in words))
    ctx["map-words"] = map_words
    # Base terrains that TERR records have, the land's and the water's, and
    # few overlays but the buildings', huts and camps tiles() gave.
    kept = HUT | CAMP | AIRFIELD | RADAR | OUTPOST
    for t in m["pool"] + [m["dummy"]]:
        terrain = unit_queries.read32(st, t + TILE_TERRAIN) & ~0xF00
        w32(st, t + TILE_TERRAIN, terrain | rng.choice(BASES) << 8)
        if rng.random() < 0.9:
            overlays = unit_queries.read32(st, t + TILE_OVERLAYS) & kept
            w32(st, t + TILE_OVERLAYS, overlays | sum(b for b in JOB_BITS if b & ~kept and rng.random() < 0.1))
    # The unit's tile mostly without a city, its owner a person's half the
    # time (the AI's moves are the others') and the screen player's now
    # and then.
    if on_map(m, q["x"], q["y"]) and rng.random() < 0.85:
        w16(st, unit_queries.tile_of(m, q["x"], q["y"]) + unit_commands.TILE_CITY, -1)
    if rng.random() < 0.5:
        game = places["game"] + unit_commands.GAME_HUMANS
        w32(st, game, unit_queries.read32(st, game) | 1 << q["owner"] & ~1)
    if "screen_player" in places and rng.random() < 0.5:
        w32(st, places["screen_player"], q["owner"])
    # The types' worker strength: the reader's default, 1.0 for the
    # terraformers and 0 for the others (docs/re/bic.md, PRTO).
    for t in range(r["n"]):
        st.write(r["types"] + unit_queries.TYPE_SIZE * t + TYPE_WORKER_STRENGTH,
                 struct.pack("<f", rng.choice((1.0, 1.0, 0.0))))
    # The units at work: on a few jobs, some with their orders; the unit's
    # tile now and then a forest, and its terrain's record mostly naming
    # one of them, as a job that changes the terrain.
    work = [rng.choice(TERRAIN_JOBS), rng.randrange(JOBS)]
    if on_map(m, q["x"], q["y"]):
        t = unit_queries.tile_of(m, q["x"], q["y"])
        terrain = unit_queries.read32(st, t + TILE_TERRAIN)
        if rng.random() < 0.5:
            terrain = terrain & ~0xF000 | FOREST << 12
            w32(st, t + TILE_TERRAIN, terrain)
            w32(st, t + TILE_FEATURES, unit_queries.read32(st, t + TILE_FEATURES) & ~HARVESTED
                if rng.random() < 0.7 else unit_queries.read32(st, t + TILE_FEATURES))
        if "scenario_terrains" in places and rng.random() < 0.7:
            records = unit_queries.read32(st, places["scenario_terrains"])
            w32(st, records + TERR_SIZE * (terrain >> 12 & 15) + TERR_JOB, work[0])
    for v in [q["unit"]] + q["stack"] + q["near"]:
        job = rng.choice(work + [M32])
        w32(st, v + UNIT_JOB, job)
        w32(st, v + UNIT_JOB_PROGRESS, rng.choice((0, 1, 3, 10, 30)))
        w32(st, v + UNIT_MOVES_USED, rng.choice((0, 0, 3, 6, 9)))
        if job != M32 and rng.random() < 0.3:
            w32(st, v + UNIT_STATE, job + 2)
    if "scenario_forest_shields" in places:
        w32(st, places["scenario_forest_shields"], rng.choice((0, 10, 20)))
    ctx["jobs"] = work


def job_world(rng: random.Random, st, ctx: dict, places: dict[str, int]):
    """What a job's checks ask of a world a job is asked of, as a worker's
    world mostly has it: the owner's techs known, the screen player the
    owner, and (by move-x) the job's tile without a city."""
    q = ctx["query"]
    ctx["job-tile"] = True
    if rng.random() < 0.7:
        known = unit_queries.read32(st, places["game"] + unit_commands.GAME_KNOWN)
        for t in range(unit_commands.TECHS + 1):
            w32(st, known + 4 * t, unit_queries.read32(st, known + 4 * t) | 1 << q["owner"])
    if "screen_player" in places and rng.random() < 0.7:
        w32(st, places["screen_player"], q["owner"])


def checkerboard(rng: random.Random, st, ctx: dict):
    """The map's tiles four of the pool, each of its own base terrain, laid
    so that the four tiles around each corner are one of each: the case
    where a change of terrain keeps a new base terrain."""
    m = ctx["world-map"]
    if len(m["pool"]) < 4:
        return
    four = rng.sample(m["pool"], 4)
    # Not coast, which the corners off the map count as.
    for t, base in zip(four, rng.sample([b for b in BASES if b != 0xB], 4)):
        w32(st, t + TILE_TERRAIN, unit_queries.read32(st, t + TILE_TERRAIN) & ~0xF00 | base << 8)
    half = m["width"] >> 1
    for i in range(len(m["tiles"])):
        y = i // half
        x = 2 * (i % half) + (y & 1)
        t = four[((x + y) >> 1 & 1) * 2 + ((x - y) >> 1 & 1)]
        m["tiles"][i] = t
        w32(st, m["array"] + 4 * i, t)


def irrigation_tie(rng: random.Random, st, ctx: dict, places: dict[str, int]):
    """Equal irrigation and mining yields, where the AI asks neighbours."""
    if ctx.get("function") != "city_ai_prefers_irrigation" or rng.random() >= 0.5:
        return
    m = ctx["world-map"]
    points = [(x, 0) for x in (0, m["width"] - 2) if all(
        read_bytes(st, unit_queries.tile_of(m, (x + dx) % m["width"], dy % m["height"]) +
                   unit_queries.TILE_CITY, 2) == b"\xff\xff"
        for dx, dy in ((0, 0), (-1, -1), (1, -1), (-1, 1), (1, 1)))]
    if not points:
        return
    records = unit_queries.read32(st, places["scenario_terrains"])
    for k in range(unit_queries.TERRAINS):
        at = records + TERR_SIZE * k
        for off, v in ((0x4C, 1), (0x50, 1), (0x64, 2), (0x68, 1),
                       (0x88, 2), (0x8C, 1), (0x94, 1), (0x98, 1)):
            w32(st, at + off, v)
    for t in m["pool"] + [m["dummy"]]:
        w32(st, t + TILE_OVERLAYS, unit_queries.read32(st, t + TILE_OVERLAYS) & ~0xC)
        w32(st, t + TILE_RESOURCE, M32)
    techs = unit_queries.read32(st, places["scenario_techs"])
    w32(st, techs + unit_commands.TECH_FLAGS, unit_queries.read32(st, techs + unit_commands.TECH_FLAGS) | 2)
    known = unit_queries.read32(st, places["game"] + unit_commands.GAME_KNOWN)
    w32(st, known, unit_queries.read32(st, known) | 0xF)
    jobs = unit_queries.read32(st, places["scenario_worker_jobs"])
    st.write(jobs + TFRM_SIZE + 0x48, b"\xff" * 12)
    for i, v in enumerate((8, 0, 0, 1, M32)):
        ctx["map-words"][(MAP_JOBS + MAP_JOB_SIZE) // 4 + i] = v
    w32(st, places["scenario_food_per_citizen"], 2)
    # The mining stub and the worker-job check must agree with the rules:
    # mining adds one and irrigation is allowed. Keep those answers stable
    # through the recursive calls, including an even-row map edge.
    ctx["first-results"] = [1] * 64
    ctx["move-to"] = rng.choice(points)


# A scenario's CITY record (docs/re/bic.md): its name of 24 bytes at 2, and
# its buildings' array at 0x20.
SCEN_CITY_NAME, SCEN_CITY_NAME_SIZE, SCEN_CITY_BUILDINGS = 0x02, 0x18, 0x20


def scenario_city_name(rng: random.Random, lay, st, name: bytes) -> int:
    """The name of a city of a scenario's that the game founds: the field of
    a CITY record of the install's scenarios (real_biq), as its reader leaves
    it, holding `name` (24 bytes fill it, its end the next field's bytes)."""
    records = [r for r in (real_biq.mapped("CITY", b) for b in real_biq.file_records("CITY")) if r]
    record, arrays = rng.choice(records)
    record[SCEN_CITY_NAME:SCEN_CITY_NAME + SCEN_CITY_NAME_SIZE] = name.ljust(SCEN_CITY_NAME_SIZE, b"\0")
    a = place(lay, st, bytes(record))
    # (The reader allocates the array for a count of 0 too.)
    ints = arrays[0] if arrays else []
    w32(st, a + SCEN_CITY_BUILDINGS, place(lay, st, struct.pack(f"<{len(ints)}i", *ints) or bytes(4)))
    return a + SCEN_CITY_NAME


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    if base == "production-city":
        city = value(rng, lay, st, "found-city", edge % 2 if edge is not None else None, ctx, places, guests)
        q = ctx["city-query"]
        # Include cities and metropolises, with their citizens: the movement
        # worlds' few citizens otherwise exercise only town production.
        city_turn.city_turn(rng, lay, st, city, False, 20, q["n"], q["types"])
        r = ctx["unit-rules"]
        # Movement worlds can turn all of their types into transports or
        # aircraft. A production world also needs the scenario's basic
        # worker and defender, which a city can always choose.
        for i in range(unit_queries.STARTING):
            t = r["types"] + unit_queries.TYPE_SIZE * i
            abilities = unit_queries.read32(st, t + unit_queries.TYPE["abilities"])
            w32(st, t + unit_queries.TYPE["abilities"], abilities & ~unit_queries.ALWAYS_EXCLUDED)
            w32(st, t + unit_queries.TYPE["unit_class"], 0)
            w32(st, t + unit_queries.TYPE_UPGRADE_TO, M32)
            st.write(t + unit_queries.TYPE_RESOURCES, b"\xff" * 12)
            if i == 1:
                w32(st, t + TYPE_STRATEGIES, unit_queries.read32(st, t + TYPE_STRATEGIES) | unit_queries.AI_DEFENCE)
        for k in range(PLAYERS):
            at = places["players"] + PLAYER_SIZE * k + 0x130C
            w32(st, at, rng.randrange(2))
            if unit_queries.read32(st, at):
                ranges.reached(st, at, "a network game's person whose cities build on (unknown_130c, "
                               "docs/re/cities.md, the city's slot 0x58)", 1)
        # The sea lookup callbacks return the first three landmasses. Put
        # a large sea among them, so naval production is exercised too.
        continents = place(lay, st, continent_records(rng, (1, 75, 300, 10, 11, 74)))
        w32(st, places["map"] + MAP_CONTINENTS, continents)
        if "map_continents" in places:
            w32(st, places["map_continents"], continents)
        return city
    if base == "leader-unit":
        v = value(rng, lay, st, "found-unit", edge, ctx, places, guests)
        st.write(LEADER_ORDER, struct.pack("<II", v, LEADER_ORDER_KIND))
        return v
    if base == "air-defence-unit":
        # A found-unit of the air defence's strategy (7), which the AI's
        # dispatch gives that move, and whose count of such units where it
        # stands divides.
        v = value(rng, lay, st, "found-unit", edge, ctx, places, guests)
        t = ctx["unit-rules"]["types"] + unit_queries.TYPE_SIZE * ctx["query"]["type"] + TYPE_STRATEGIES
        w32(st, t, unit_queries.read32(st, t) | 1 << AIR_DEFENCE)
        return v
    if base in FOUND_WORLDS:
        v = value(rng, lay, st, FOUND_WORLDS[base], edge, ctx, places, guests)
        found(rng, lay, st, places, guests, ctx)
        ctx["found"] = v if base == "found-city" else ctx["city-query"]["cities"][0]
        if ctx.get("function") == "unit_ai_naval_power":
            # A naval power's type has an attack: the install's PRTO
            # records of strategy bit 8 all have one (121 of them), and the
            # AI's odds of its battles divide by it and the defence.
            at = ctx["unit-rules"]["types"] + unit_queries.TYPE_SIZE * unit_queries.read32(
                st, v + unit_queries.UNIT["type"]) + unit_queries.TYPE["attack"]
            if not unit_queries.read32(st, at):
                w32(st, at, rng.randrange(1, 13))
        if ctx.get("function") == "unit_ai_move_artillery":
            # Artillery that attacked this turn without blitz (ability 2) has
            # no moves left, and the AI moves no unit without them
            # (ai_units.cpp, ai_move_artillery).
            at = ctx["unit-rules"]["types"] + unit_queries.TYPE_SIZE * unit_queries.read32(
                st, v + unit_queries.UNIT["type"]) + unit_queries.TYPE["abilities"]
            if not unit_queries.read32(st, at) & 1 << 2:
                w32(st, v + UNIT_STATUS, unit_queries.read32(st, v + UNIT_STATUS) & ~4)
        return v
    if base.startswith("found-"):
        return found_value(rng, lay, st, base, edge, ctx, places)
    if base.startswith("capture-"):
        return capture_value(rng, lay, st, base, edge, ctx, places, guests)
    if base == "flip-city":
        return flip(rng, lay, st, places, guests, ctx, edge)
    if base in ("move-unit", "move-game"):
        u = make_world(rng, lay, st, places, guests, ctx, edge)
        return places["game"] if base == "move-game" else u
    if base == "attack-unit":
        # A move's world with a battle's (unit_queries.py's battle-unit).
        return make_world(rng, lay, st, places, guests, ctx, edge)
    if base == "strike-unit":
        # A unit that can strike (unit_can_precision_strike) has a bombard
        # strength, by which the strike's bombard of a city divides.
        u = make_world(rng, lay, st, places, guests, ctx, edge)
        t = ctx["unit-rules"]["types"] + unit_queries.TYPE_SIZE * ctx["query"]["type"] + \
            unit_queries.TYPE["bombard_strength"]
        w32(st, t, rng.randrange(1, 9))
        return u
    if base == "move-direction":
        # One of the eight neighbours, as the callers pass.
        e = edge if edge is not None else rng.choices(range(3), (1, 1, 30))[0]
        return [1, 8, rng.randrange(1, 9)][e]
    if base == "move-hut-kind":
        w32(st, CITY_MADE, CITY_MADE_MARK)
        return edge if edge is not None else rng.randrange(8)
    if base == "move-type":
        e = edge if edge is not None else rng.choices(range(3), (8, 1, 1))[0]
        settle_capitals(st, places)
        return [rng.randrange(4), 0, M32][e]
    if base == "move-job":
        e = edge if edge is not None else rng.choices(range(3), (6, 3, 1))[0]
        if "jobs" in ctx:
            job_world(rng, st, ctx, places)
        return [ctx["jobs"][0] if "jobs" in ctx else 0, rng.randrange(JOBS), JOBS - 1][e]
    if base == "move-flags-kind":
        e = edge if edge is not None else rng.choices(range(3), (8, 1, 1))[0]
        ctx["move-flags-kind"] = [0, 1, 2][e]
        return ctx["move-flags-kind"]
    if base == "move-flags":
        # A worker job's adds (TFRM's, JOB_ADDS), which its end passes
        # (docs/re/units.md, set_flags_by(0, adds, x, y, unit)).
        ctx["move-flags"] = JOB_ADDS[edge] if edge is not None else rng.choice(JOB_ADDS)
        return ctx["move-flags"]
    if base == "move-terrain":
        e = edge if edge is not None else rng.choices(range(2), (9, 1))[0]
        # A worker job's terrain, one of the 14: the change's callers pass no
        # other (the corners' count of a base of 15 runs past its array).
        return [rng.choice(BASES) if rng.random() < 0.6 else rng.randrange(14), rng.randrange(14)][e]
    if base in ("move-owner", "move-map", "move-tile", "move-city") + tuple(BUILDINGS) and "move" not in ctx:
        make_world(rng, lay, st, places, guests, ctx, None)
    if base in ("move-unit-type", "move-unit-type-or-none"):
        # A PRTO record of the world, as the AI's production asks of each
        # (and of none, -1, where it asks of a city's defenders of any type).
        if "unit-rules" not in ctx:
            raise RuntimeError(f"a {base} needs a world before it")
        n = ctx["unit-rules"]["n"]
        values = [0, n - 1] if base == "move-unit-type" else [M32, 0, n - 1]
        e = edge if edge is not None else rng.choices(range(len(values) + 1), (1,) * len(values) + (8,))[0]
        return (values + [rng.randrange(n)])[e]
    if base == "move-city":
        cities = ctx["city-query"]["cities"]
        e = edge if edge is not None else rng.choices(range(2), (4, 1))[0]
        city = [cities[0], rng.choice(cities)][e]
        invariants.register(st, "city", city)
        return city
    if base == "move-tile":
        q, m = ctx["query"], ctx["world-map"]
        e = edge if edge is not None else rng.choices(range(2), (3, 1))[0]
        x, y = (q["x"], q["y"]) if e == 0 else rng.choice(neighbours(q["x"], q["y"]))
        return unit_queries.tile_of(m, x, y) if on_map(m, x, y) else m["dummy"]
    if base == "move-owner":
        e = edge if edge is not None else rng.choices(range(2), (3, 1))[0]
        return places["players"] + PLAYER_SIZE * (ctx["query"]["owner"] if e == 0 else rng.randrange(PLAYERS))
    if base == "move-map":
        if rng.random() < 0.6:
            checkerboard(rng, st, ctx)
        return places["map"]
    if base in BUILDINGS:
        objects = ctx["buildings"][BUILDINGS[base]]
        return objects[0] if edge == 0 else rng.choice(objects)
    if base == "move-state":
        if ctx.get("cancel-group"):
            return 0
        e = edge if edge is not None else rng.randrange(len(STATES) + 2)
        return STATES[e] if e < len(STATES) else rng.randrange(0x23)
    if "move" not in ctx:
        raise RuntimeError(f"a {base} argument needs a move-unit before it")
    q, m = ctx["query"], ctx["world-map"]
    if base == "move-x":
        e = edge if edge is not None else rng.choices(range(5), (12, 3, 1, 1, 3))[0]
        cq = ctx["city-query"]
        # A neighbour of the unit's on the map, its own place, none (-1, as
        # the game's callers pass for none), any tile, or the city's.
        # Its own place, or the city's for a unit off the map.
        here = (q["x"], q["y"]) if on_map(m, q["x"], q["y"]) else (cq["x"], cq["y"])
        near = [p for p in neighbours(q["x"], q["y"]) if on_map(m, *p)] or [here]
        # None only for a function whose callers pass it (the record's -1).
        none = (-1, -1) if "move-x" in ctx.get("negative-kinds", ()) else here
        ctx["move-to"] = [rng.choice(near), here, none,
                          (rng.randrange(m["width"]), rng.randrange(m["height"])), (cq["x"], cq["y"])][e]
        if ctx.get("function") == "unit_capture_units" and on_map(m, q["x"], q["y"]) and rng.random() < 0.75:
            victims = [v for v in q["near"] if unit_queries.read32(st, v + unit_queries.UNIT["owner"]) != q["owner"]]
            if victims:
                victim = rng.choice(victims)
                ctx["move-to"] = struct.unpack("<ii", read_bytes(st, victim + unit_queries.UNIT["x"], 8))
                ctx["capture-victim-player"] = unit_queries.read32(st, victim + unit_queries.UNIT["owner"])
                # Captures follow an attack on civilians, artillery or
                # flags. Random military defenders otherwise reject the
                # capture before any of those paths can run.
                r = ctx["unit-rules"]
                types = [i for i in range(r["n"]) if i != q["type"] and not
                         unit_queries.read32(st, r["types"] + unit_queries.TYPE_SIZE * i + unit_queries.TYPE["abilities"])
                         & (1 << unit_queries.ARMY)]
                if types:
                    i = rng.choice(types)
                    t = r["types"] + unit_queries.TYPE_SIZE * i
                    kind = rng.randrange(4)
                    w32(st, victim + unit_queries.UNIT["type"], i)
                    w32(st, victim + unit_queries.UNIT["container"], M32)
                    w32(st, t + unit_queries.TYPE["defence"], 0)
                    tx, ty = ctx["move-to"]
                    terrain = unit_queries.read32(st, unit_queries.tile_of(m, tx, ty) + TILE_TERRAIN) >> 12 & 15
                    w32(st, t + unit_queries.TYPE["unit_class"], int(11 <= terrain <= 13))
                    w32(st, t + TYPE_POPULATION_COST, int(kind == 0))
                    abilities = unit_queries.read32(st, t + unit_queries.TYPE["abilities"])
                    w32(st, t + unit_queries.TYPE["abilities"], abilities & ~((1 << 0xD) | (1 << 0x10) | (1 << 0x13)) |
                        ((1 << 0xD) if kind >= 2 else 0))
                    flags = unit_queries.read32(st, places["game"] + unit_commands.GAME_FLAGS) & ~FLAG_GAMES
                    w32(st, places["game"] + unit_commands.GAME_FLAGS,
                        flags | ((0x4000 if kind == 2 else 0x20000) if kind >= 2 else 0))
                    if "game_setup_capture_any_flag" in places:
                        st.write(places["game_setup_capture_any_flag"], bytes([rng.randrange(2)]))
        irrigation_tie(rng, st, ctx, places)
        x, y = ctx["move-to"]
        # The city that a founding there makes (the stubs' new city, whose
        # set-up gives it its place).
        try:
            made = unit_queries.read32(st, HUT_CITY)
        except KeyError:
            made = 0
        if made:
            st.write(made + 0x24, struct.pack("<hh", x, y))
        if ctx.get("job-tile") and on_map(m, x, y) and rng.random() < 0.8:
            t = unit_queries.tile_of(m, x, y)
            w16(st, t + unit_commands.TILE_CITY, -1)
            st.write(t + TILE_TERRITORY, bytes([rng.choice((0, q["owner"]))]))
        return ctx["move-to"][0] & M32
    if base == "move-in-x":
        # A tile the AI looks at around the unit: on the map, mostly a
        # neighbour, else its own or the city's.
        e = edge if edge is not None else rng.choices(range(3), (12, 3, 3))[0]
        cq = ctx["city-query"]
        places_ = [p for p in neighbours(q["x"], q["y"]) if on_map(m, *p)] if e == 0 else \
            [(q["x"], q["y"])] if e == 1 else [(cq["x"], cq["y"])]
        places_ = [p for p in places_ if on_map(m, *p)] or [(rng.randrange(m["width"]), rng.randrange(m["height"]))]
        ctx["move-to"] = rng.choice(places_)
        return ctx["move-to"][0] & M32
    if base in ("move-y", "move-in-y"):
        if "move-to" not in ctx:
            raise RuntimeError(f"a {base} needs a move-x before it")
        return ctx["move-to"][1] & M32
    if base == "attack-x":
        # The game attacks a neighbour, the one in the attack's direction
        # (neighbor_offset's index, from 1), mostly a defended one.
        on = [n + 1 for n, (dx, dy) in enumerate(unit_queries.NEIGHBOURS) if on_map(m, q["x"] + dx, q["y"] + dy)]
        defended = q["defended"] if edge == 0 or edge is None and rng.random() < 0.8 else []
        ctx["attack-to"] = rng.choice(defended or on or [1])
    if base in ("attack-x", "attack-y", "attack-toward"):
        if "attack-to" not in ctx:
            raise RuntimeError(f"an {base} needs an attack-x before it")
        dx, dy = unit_queries.NEIGHBOURS[ctx["attack-to"] - 1]
        return {"attack-x": q["x"] + dx, "attack-y": q["y"] + dy, "attack-toward": ctx["attack-to"]}[base] & M32
    if base in ("move-player", "move-killer"):
        if base == "move-player" and "capture-victim-player" in ctx:
            return ctx["capture-victim-player"]
        e = edge if edge is not None else rng.choices(range(4), (2, 2, 2, 12))[0]
        # A killer is a player as its callers give it, by which the score
        # and the sight index the players: the barbarians (0) for none. Any
        # other player is one of the 32, by which the code indexes them.
        # None (-1) only where real games' callers pass it
        # (ranges.recorded_outside).
        killer = base == "move-killer"
        anyone = not killer and rng.random() >= 0.95
        none = not killer and base in ctx.get("negative-kinds", ())
        return [M32 if none else PLAYERS - 1, 0, q["owner"],
                rng.randrange(32) if anyone else rng.randrange(PLAYERS)][e] & M32
    if base == "move-done":
        e = edge if edge is not None else rng.choices(range(2), (9, 1))[0]
        return place(lay, st, bytes([e, rng.randrange(256), 0, 0]))
    if base == "move-building-id":
        # A new airbase's, radar tower's or outpost's list grows unchecked,
        # as the game's code does, which only running out of memory fails.
        ctx["allocations-hold"] = True
        # A new airbase, radar tower or outpost is none's (-1): each of
        # their adders' two callers passes that (0x005b3840 and 0x005d24b0,
        # 0x005b38f0 and 0x005d24b0 for the towers and the outposts).
        return M32
    if base == "move-other":
        e = edge if edge is not None else rng.choices(range(2), (6, 1))[0]
        return [rng.choice(q["stack"] + q["near"] or [q["unit"]]), q["unit"]][e]
    if base == "move-finder":
        # The worker whose job ends, which the job's end passes to
        # tile_set_flags_by; the unit that builds an airfield, a radar tower
        # or an outpost, or none from the callers that set none of those.
        if ctx.get("function") == "tile_set_flags_by":
            return q["unit"]
        e = edge if edge is not None else rng.choices(range(2), (4, 1))[0]
        if ctx.get("move-flags-kind", 0) == 0 and ctx.get("move-flags", 0) & (AIRFIELD | RADAR | OUTPOST):
            e = 0
        return [q["unit"], 0][e]
    raise RuntimeError(f"unknown kind {base}")


def production_replacements(rng, lay, st, places, ctx, city, inherited):
    """A wonder's free factory beside a city's own production buildings."""
    q = ctx["city-query"]
    n = q["n"]
    buildings = unit_queries.read32(st, places["scenario_buildings"])
    # The movement world's wonders only need their defence and travel
    # effects. Selling production buildings also reads these rule fields.
    for b in range(n):
        at = buildings + city_queries.BUILDING_SIZE * b
        for field, v in (("production", rng.choice((0, 1, 2, 3))),
                         ("maintenance", rng.randrange(4)), ("pollution", rng.randrange(4))):
            w32(st, at + city_queries.BUILDING[field], v)
    if n < 2 or not inherited:
        return
    for b in range(n):
        at = buildings + city_queries.BUILDING_SIZE * b
        w32(st, at + city_queries.BUILDING["flags"], 0x2000)
        w32(st, at + city_queries.BUILDING["obsolete_by"], M32)
    owner = read_bytes(st, city + 0x28, 1)[0]
    table = places["players"] + PLAYER_SIZE * owner + city_queries.PLAYER_HASH
    buckets = place(lay, st, struct.pack("<II", 0, 1) + struct.pack("<II", M32, 0) * 31)
    st.write(table + 4, struct.pack("<IIII", buckets, 1, 32, 31))
    # Building zero is inherited, and at least building one was built in
    # the city. The two copies of its improvement bits stay in agreement.
    bits = bytes([2]) + bytes(31)
    for at in (city_queries.CITY_IMPROVEMENTS, city_queries.CITY_IMPROVEMENTS_TOO):
        st.write(city + at, bits)
