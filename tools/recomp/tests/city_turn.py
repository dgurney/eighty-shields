"""The city's turn for the overrides suite (gen_overrides.py;
civ3/game/city_yields.cpp, docs/re/cities.md, "Yields, corruption and
happiness"). gen_overrides registers the kinds among its combined ones:

- turn-city: the address of a city of a cities' world (city_queries.py's
  city-world) with what the city's turn reads beyond the queries: the GOVT
  records' corruption and police, the DIFF records' percentages, the world
  sizes' optimal numbers of cities (the map-world gives the map's index of
  one), the civilizations (whose has_trait is a
  callback), the CTZN records' commerce and corruption, the GOOD records'
  types, the RULE's food per citizen, draft penalty, citizens per happy
  face and its 0xd8, the players' races, difficulties, rates, city counts,
  small wonders' cities, building counts and their arrays of orders,
  weights and spaceship parts, the game's human players and
  difficulty, and for each city of the list its status, tiles' yields,
  causes of unhappiness, pollution, buildings' entries, unhappy turns, founding date and citizens (in its
  list, of each mood, kind of worker and status), and a vtable whose methods
  that the turn calls are callbacks; and the map's tiles
  mostly in the area of the world's cities; for a building's sale
  (city_raze.cpp) the RULE's shield cost in gold and a few TECH records'
  flags, as many as the tech count is then. The edge states go through
  TURN_WORLDS: the owner's government's kind of corruption, its capital,
  and the RULE's divisors (at their least, 1);
- turn-city-improvement, turn-city-unit: a turn-city whose order is an
  improvement or a unit of the world's;
- turn-player: such a world's city's owner;
- phase-player: the barbarians or such a world's city's owner, with what
  a player's production phase and its money read
  (civ3/game/player_production.cpp, civ3/game/player_economy.cpp): the
  players' treasuries, gold paid each other a turn, contacts and 0xd90, the
  player's vtable whose methods the phase calls are callbacks, its
  golden age, anarchy, unit counts and difficulty, the GOVT records' war
  weariness, the scenario's transition government, its RULE's barbarian
  units and GAME's 0x1a72, the map's barbarian activity and the game's
  city count around the activity's thresholds; the GOVT records' support
  of units, maintenance and cap of the rates, the DIFF records' support of
  an AI's units, the PRTO records' need of support, the unit list with
  units of the player's and others', its unit count and tax rate, and its
  vtable's choice of a unit to disband (none or the world's unit) and of a
  research (a tech of the world's, its count or -1); the fifth worker
  job's tech, the civilization's free techs and the scenario's LEAD records
  with theirs, and a city to name in a message. Its edge
  states are the barbarians and the owner;
- phase-id: such a player's id, which makes its world;
- phase-map-id: the same, whose world's map has a phase-map's vtable (the
  climate's terrains ask its lookups);
- phase-diplomat: a phase-player whose world has the players' diplomacy
  (diplomacy_world);
- phase-reviewer: a phase-diplomat whose world has a phase-dealer's deals
  (dealer_world) and the units, cities and fields that the review of its
  units and the start of its turn read (reviewer_world);
- phase-negotiator: a phase-reviewer whose world has what the AI's
  attitude and war plans read (negotiator_world);
- phase-other: another player of such a world, now and then the player
  itself or the barbarians;
- end-labels, turn-labels: the text labels' table (a global) of such a
  world as the end of the game reads it, from the research's labels to the
  defeats', and as the turns and the United Nations' vote read it, from the
  first label to the vote's (labels.h), each a text of its own;
- turn-panels: the vtable of the turn's three panels (a global, the
  first's), whose slot 4 the people's turns call, a callback; the others'
  too, and the message log's, whose slot 0x124 shows it;
- goal-reached: whether the research's choice follows a goal reached (a
  bool), which its callers say only of a player that researched one: 0
  where the phase-player before it researches none;
- phase-rival: another player of such a world, never the player itself,
  for code that the game never asks of a player and itself (the value of a
  passage, of an alliance, a war's target: the distance between their
  capitals divides); the first or the last of them among the edge cases;
- phase-dealer: a phase-diplomat whose world has the players' deals
  (dealer_world);
- trader-screen: the player on the screen of a phase-trader's world (for
  the diplomacy screen, diplomacy_screen.py): a civilization other than the
  world's player (which is one too, not the barbarians), played by a person
  and in the game; ctx["screen-player"] has it;
- phase-trader: a phase-negotiator whose world has the players' deals and
  what the AI's value of a deal reads too (dealer_world, value_world), for
  the AI's negotiations (civ3/game/ai_diplomacy.cpp);
- deal-list: a list of a deal's items (a TripleList) of such a world;
- deal-kind, deal-sub: an item's kind and sub-kind: mostly of those the
  deals know, for a sub-kind a treaty's, a player, a resource, a tech, a
  city's or a unit's id, else -1 or one past them;
- deal-good: a GOOD record of such a world, now and then -1;
- triple-list: a TripleList of a few nodes, on its own, whose nodes'
  deletion is a callback; triple-node: one of its nodes, or none;
- phase-valuer: a phase-diplomat whose world has what the AI's value of a
  deal reads (value_world), and the game's per-tech masks that a tech's
  value reads (civ3/game/player_ai.cpp);
- trade-list: a deal's list of items (player.h's TripleList) of such a
  world, now and then none or empty;
- phase-good: a GOOD record of such a world, mostly in its range;
- phase-city-id, phase-unit-id: the id of a city or a unit of such a
  world, now and then -1 or the count;
- phase-main-screen: the main screen of such a world, whose player is the
  world's or another;
- phase-retire-screen: the main screen of such a world as retirement reaches it:
  its turn timer (+0x2e164) and the flag at +0x2e198, random bytes; the
  world's players' scores are numbers, some of them equal, and the popup on
  retirement's frame has its list's table of virtual bases, which the
  popup's stub never builds;
- phase-government: a GOVT record of such a world: mostly the player's,
  else any of the four;
- phase-tech: a TECH record of such a world, whose research's fields
  (the records' cost, era and prerequisites, the RULE's turns of research,
  the player's era, research, bulbs, turns and goals) it has: mostly one of
  them, else -1, the count or the first;
- phase-spy: one of a phase-diplomat's player's two espionage objects
  (player.h's Espionage), whose world has what espionage reads
  (espionage_world): the ESPN records' kinds and costs, the GOVT records'
  immunities and levels of diplomats and spies, the CULT records'
  propaganda chances, the players' cultures, techs, units, races and
  people, the map's world size and the distance the nearest city leaves;
  the object is the player's, of either kind (its constructor's), set up
  against one of the world's cities at a chance and cost a start gives;
- phase-spy-player: the player of such a world (a phase-spy's, the
  object left unread);
- spy-owner: the player of the phase-spy before it;
- spy-target: another player of a phase-spy's world, which has a capital:
  never the player itself nor the barbarians, which no mission can target;
- spy-city-id: one of the cities the world's city list has, the first or
  the last among the edge cases (a mission is set up only against a city);
- espionage-mission: one of the nine missions, the first or the last among
  the edge cases (nothing passes others);
- espionage-choice: none, or the espionage screen's choice of one of the
  cities the world's city list has and one of the three levels;
- turn-kind: a yield's kind for tile_yield_at, 0 to 2 mostly, else around;
- turn-x, turn-y: a place around the city of a turn-city before it;
- tile-x, tile-y: a tile of the world's map, as a loop over its tiles gives
  one (world_resource_upkeep's), the first or the last among the edge cases;
  tile-y is that of the tile-x before it;
- turn-yield: a yield for the corruption, mostly small and positive, else
  0, -1, 1 or large;
- turn-order-id: an improvement's or a unit type's index for an order,
  mostly one of both, else around the counts.

The world also has the unit and the popup that gen_overrides' stubs of a
player's new unit and the game's popup give (SPAWNED_UNIT, POPUP_FORM)."""

from __future__ import annotations

import random
import struct

from . import city_queries, invariants
from .harness import BIG, DATA, DATA_SIZE, ESP0, FIXED_SLOTS_END, Sparse
from .templates import ESP_SHIFT

M32 = 0xFFFFFFFF
cq = city_queries
read32 = city_queries.unit_queries.read32

# The records: GOVT (biq/government.h) and its corruption and police limit,
# DIFF (biq/difficulty.h), WSIZ (biq/world_size.h), RACE (0x974 bytes, a
# vtable first; one, as the tester's data has no room for more), CTZN (biq/citizen.h) and GOOD (biq/resource.h).
GOV_SIZE, GOV_CORRUPTION, GOV_POLICE, GOV_XENOPHOBIC, GOV_WAR_WEARINESS = 0x1E8, 0x18C, 0x1AC, 0x24, 0x1E4
GOV_MAINTENANCE, GOV_RATE_CAP, GOV_FREE_UNITS, GOV_UNIT_COST = 0x14, 0x1BC, 0x1D0, 0x1E0
GOVS = 4
DIFF_SIZE, DIFF_OPTIMAL, DIFF_CORRUPTION, DIFF_FREE_SUPPORT, DIFF_PER_CITY, DIFF_COST_FACTOR = \
    0x7C, 0x6C, 0x74, 0x5C, 0x60, 0x68
DIFFS = 4
WSIZE_SIZE, WSIZE_OPTIMAL, WSIZE_TECH_RATE = 0x54, 0x04, 0x08
WSIZES = 5
CIV_SIZE, CIVS = 0x974, 1
CTZN_SIZE, CTZN_LUXURY, CTZN_CORRUPTION, CTZN_CONSTRUCTION = 0x80, 0x6C, 0x78, 0x7C
CTZNS = 3
GOOD_SIZE, GOOD_TYPE = 0x5C, 0x3C
TECH_SIZE, TECH_FLAGS = 0x74, 0x68
# A player's fields (player.h) that the turn reads, and the named globals the
# original reads them at (city_queries.PLAYER's way).
PLAYER = {"race": (0x20, None), "difficulty": (0x30, "players_difficulty"),
          "luxury_rate": (0x1A4, "players_luxury_rate"), "science_rate": (0x1A8, "players_science_rate"),
          "city_count": (0x194, "players_city_count"), "building_counts": (0x15DC, "players_building_counts"),
          "small_wonder_cities": (0x15E8, "players_small_wonder_cities"),
          "improvements_ordered": (0x15E0, "players_improvements_ordered"),
          "improvement_weights": (0x15E4, "players_improvement_weights"),
          "units_ordered": (0x15F4, "players_units_ordered"), "unit_weights": (0x15F8, "players_unit_weights"),
          "spaceship_parts": (0x15FC, "players_spaceship_parts")}
# The words of the arrays above, by BLDG or PRTO record or spaceship part.
WORD_ARRAYS = ("improvements_ordered", "improvement_weights", "units_ordered", "unit_weights", "spaceship_parts")
# The game's human players and difficulty (game.h).
GAME_HUMANS, GAME_DIFFICULTY = 0x64, 0x2C
# The game's per-tech masks (Game+0x510, game.h's per_tech_2).
GAME_TECH_MASKS = 0x510
# A city's fields (city.h) beyond the queries', and a citizen's.
CITY = {"status": (0x30, "<I"), "draft_unhappy_turns": (0x70, "<i"), "propaganda_unhappy": (0x1C0, "<i"),
        "rush_unhappy_turns": (0x1C4, "<i"), "date_unit": (0x358, "<i"), "date_month": (0x35C, "<i"),
        "date_week": (0x360, "<i"), "date_year": (0x364, "<i"), "governor": (0x34, "<I"), "food": (0x40, "<i"),
        "order_id": (0x4C, "<i"), "order_type": (0x50, "<i"), "rally_x": (0x1D8, "<i"), "rally_y": (0x1DC, "<i"),
        "extra_shields": (0x3B8, "<i"), "upkeep": (0x2C, "<i")}
CITY_TILE_YIELDS, CITY_UNHAPPINESS, CITY_CITIZENS = 0x1C8, 0xCC, 0xDC
# Its improvements' pollution and the buildings' entries ({year, civ,
# culture} each, city.h's BuildingEntry).
CITY_POLLUTION, CITY_ENTRIES, ENTRY_SIZE = 0x48, 0xC4, 0xC
CITIZEN_SIZE, CITIZEN_ITEM = 0x14C, 0x1C
CITIZEN = {"status": (0x20, "B"), "mood": (0x128, "<I"), "worker_type": (0x13C, "<I"), "race": (0x140, "<I")}
CITIZENS = 4
# A tile's city whose area it is in (map.h).
TILE_CITY_AREA = 0x6C
# The edge states' worlds: the owner's kind of corruption, its capital, and
# whether the RULE's divisors are at their least.
TURN_WORLDS = [(0, "other", False), (5, "city", False), (4, "other", False), (6, "none", False), (2, "other", True),
               (1, "city", False), (3, "other", False)]
# A city's vtable (city.h's City::slot_count) and the methods the turn calls:
# method_38(a), method_50(), method_54() and method_58(a).
CITY_SLOTS = 0x1C
CITY_METHODS = {0x38: "thiscall1", 0x50: "thiscall0", 0x54: "thiscall0", 0x58: "thiscall1"}
# The unit and the popup the stubs give: their sizes, as far as the
# production reads them, their vtables', and the slots it calls (Unit's
# take_turn, the popup's text).
UNIT_SIZE, UNIT_TYPE, UNIT_SLOTS, UNIT_TAKE_TURN = 0x1E0, 0x40, 0x1C, 0x54
POPUP_SIZE, POPUP_SLOTS, POPUP_TEXT, POPUP_REACH = 0x10, 0x5E, 0x170, 0x1594
# The room of a popup that is shown: popup_show's stub writes its button at
# 0x1fd8 (gen_overrides.GUESTS), as the game's popups are that large.
POPUP_SHOWN = 0x1FDC
SPAWNED_UNIT, POPUP_FORM = DATA + 0x78, DATA + 0x7C
# The imports that the stub of whether a player can import a resource
# allows, where IMPORTS_MARK_AT holds IMPORTS_MARK (the negotiations' world).
IMPORTS_LEFT, IMPORTS_MARK_AT, IMPORTS_MARK = DATA + 0x10C, DATA + 0x110, 0x494D5054
# The turn's panels' vtable (turn-panels): its slots, and the one that the
# people's turns call with a flag.
TURN_PANEL_SLOTS, TURN_PANEL_SHOW = 4, 4
MESSAGE_LOG_SLOTS, MESSAGE_LOG_SHOW = 0x128 // 4, 0x124
# The leader's name that the stub of a player's gives (hall_of_fame.py's).
HOF_LEADER = DATA + 0x80
# The city that the stub of the nearest city gives where its result's bit 0
# is clear (a razing's, unit_move.py).
NEAREST_CITY = DATA + 0x90
# 1 where the stub of a tile's occupier gives none (-1) whatever its result
# (a new start's tiles with no one around, unit_move.py).
NO_OCCUPIERS = DATA + 0x94
# The cities that the AI's choices of a city to spread propaganda in or to
# sabotage pick from (their stubs, gen_overrides.GAME_STUBS): a count, then
# each city the list has, its id and its owner.
SPY_CITIES = DATA + 0x9C
# The missions on a player that ask a person on the screen whom to target
# when they are given the spy's owner itself: the embassy's, the spy's
# planting and the exposure (espionage.h's mission).
ASKING_MISSIONS = (0, 4, 8)
# A player's fields that the production phase reads (player.h), its vtable
# and the methods the phase calls (slots 0x24 to 0x30); the map's barbarian
# activity, the game's city count, and the scenario's transition government,
# barbarian unit types (the RULE's 0x6c to 0x74) and GAME's 0x1a72.
PHASE = {"golden_age_end": 0x3C, "gold_key": 0x44, "gold_rest": 0x48, "unknown_9c": 0x9C, "unit_type_counts": 0x15F0}
PHASE_NAMED = {"gold_key": "players_gold_key", "gold_rest": "players_gold_rest"}
PLAYER_E30, PLAYER_CONTACT, PLAYER_D90 = 0xE30, 0xEB0, 0xD90
PLAYER_SLOTS, PLAYER_METHODS = 0x2B, (0x24, 0x28, 0x2C, 0x30)
# What the money reads beyond that: the player's unit count and tax rate,
# its vtable's choice of a unit to disband, the PRTO records' need of
# support, and the units' owner, race and type (unit.h).
PLAYER_UNIT_COUNT, PLAYER_TAX_RATE, PLAYER_DISBAND, PLAYER_CHOOSE_RESEARCH = 0x18C, 0x1AC, 0x34, 0x58
# The slots 0x44 (of the review of its units), 0x70, 0x74, 0x78 and
# attitude_toward (0x84, of the start of its turn), 0xa8, and those war
# and peace call, 0x48, mood_toward (0x88), relation_score (0x98) and 0x9c,
# and the value of a deal's, tech_value (0x54), the maps' value (0x5c) and
# 0xa4, by their arguments.
PLAYER_TURN_SLOTS = {0x44: "thiscall1", 0x48: "thiscall0", 0x70: "thiscall0", 0x74: "thiscall2", 0x78: "thiscall1",
                     0x84: "player_attitude", 0x88: "player_mood", 0x98: "player_relation_score",
                     0x9C: "player_eight", 0xA8: "player_compare_races",
                     0x54: "player_tech_value", 0x5C: "player_map_value", 0xA4: "thiscall2",
                     # and those that the AI's negotiations call (ai_diplomacy.cpp): whether a deal
                     # ends, negotiate_with, consider_trade and the alliances' peace.
                     0x38: "thiscall3", 0x7C: "thiscall1", 0x94: "player_consider_trade", 0xA0: "thiscall1",
                     # and roll_to_declare_war, which a spy caught calls (espionage_outcomes.cpp).
                     0x8C: "thiscall1",
                     # and the AI's slot 0x20, which a new tech calls where it allows a government.
                     0x20: "thiscall0"}
TYPE_SIZE, TYPE_REQUIRES_SUPPORT = 0x138, 0xD0
UNIT_OWNER, UNIT_RACE, UNIT_ITEM, UNIT_READ, UNIT_X, UNIT_CONTAINER = 0x34, 0x38, 0x1C, 0x64, 0x24, 0x60
LIST_SLOTS, LIST_LAST = 0x04, 0x10
# What its research reads: the TECH records' cost, era and prerequisites,
# the RULE's future tech's cost and turns of research (the scenario's
# Rules at 0x3cdc), and the player's era, research, its bulbs and turns.
TECH_NAME, TECH_COST, TECH_ERA, TECH_PREREQUISITES, PHASE_TECHS = 0x04, 0x44, 0x48, 0x58, 5
PLAYER_LIBRARY, PLAYER_LIBRARY_TECH = 0xAC, 0xF0
RULES_FUTURE_COST, RULES_MAX_TURNS, RULES_MIN_TURNS = 0x3CDC + 0x120, 0x3CDC + 0x128, 0x3CDC + 0x12C
PLAYER_ERA, PLAYER_BULBS, PLAYER_RESEARCH, PLAYER_RESEARCH_TURNS = 0xF4, 0xF8, 0xFC, 0x100
PLAYER_RING_START, PLAYER_RING_COUNT, PLAYER_RING_ITEMS = 0x18C8, 0x18CC, 0x18D0
LABELS_FIRST, LABELS_AROUND = 0x360, 0x20
# The end of the labels that the end of the game reads, past the
# embarrassing defeats' (labels.h).
END_LABELS = 0x960
# And of those that the turns and the United Nations' vote read, past the
# vote's "votes for".
TURN_LABELS = 0x5A0
MAIN_SCREEN_PLAYER = 0x4DBC
# The main screen's turn timer and the end of the flag after it that
# retirement clears (civ3/game/victory.cpp).
MAIN_SCREEN_TURN_TIMER, MAIN_SCREEN_RETIRE_END = 0x2E164, 0x2E19C
PLAYER_SCORE = 0x4C
# Retirement's popup, below its entry esp, and the table of virtual bases of
# the popup's list at 0x1418, which its inlined destructor follows: the
# place of the list's and its offset of the list's virtual base.
RETIRE_POPUP, POPUP_LIST_VBPTR, NAME_LIST_VBASE = 0x26C0, 0x141C, 0x18
TFRM_JOB_TECH, CIV_SLOTS, CIV_FREE_TECH = 0x218, 8, 0x1C
SCENARIO_LEAD_COUNT, SCENARIO_FIRST_HUMAN, SCENARIO_LEADS = 0x8A4, 0x86C, 0x3CD4
LEAD_SIZE, LEAD_CUSTOM, LEAD_TECHS, LEAD_TECH_COUNT = 0x6C, 0x04, 0x3C, 0x50
MAP_BARBARIANS, GAME_CITY_COUNT = 0x10, 0x38
# What its government reads (#195): the GOVT records' resettlement and tech,
# the scenario's count of them and the RULE's golden age, the player's
# mobilization, weariness by player, at_war, treaties, relations (the 14th
# by player), scientific age and turns of a lost capital, its vtable's
# best government, the airbases' list and its objects (unit_commands.py's).
GOV_RESETTLE, GOV_TECH, SCENARIO_GOVERNMENTS, RULES_GOLDEN_AGE = 0x28, 0x1B8, 0x8A0, 0x3CDC + 0x124
PLAYER_MOBILIZED, PLAYER_WEARINESS, PLAYER_AT_WAR, PLAYER_TREATIES = 0xA4, 0xCB0, 0xD30, 0xF30
PLAYER_RELATIONS, RELATION_SIZE, RELATION_WEARINESS = 0x1B0, 0x4C, 0x38
PLAYER_15D0, PLAYER_15D4, PLAYER_CAPITAL_LOSS, PLAYER_BEST_GOVERNMENT = 0x15D0, 0x15D4, 0x15C8, 0x1C
AIRBASES, AIRBASE_SIZE, AIRBASE_OWNER = 4, 0x34, 0x2C
# The PRTO abilities of an army and of invisibility, which have the war
# weariness's queries of a unit walk the stacks of its tile and those around
# (random in the map-world) without end: the world's types seldom have them.
TYPE_ABILITIES, ARMY_INVISIBLE = 0x88, 1 << 0x12 | 1 << 7
# What the world's turn reads (#196): the GAME section's plague fields (by
# their offsets in game_setup_plague: whether permitted, the earliest start,
# the variation, duration, strength, grace period, most occurrences and the
# variation drawn), the game's plague (its occurrences and its dates'
# years), a city's plague (city.h's CityCtpg) and animation, and the map's
# vtable of its tile lookups and a resource's site.
SETUP_PERMIT, SETUP_FIELDS = 0x104, 0x105
GAME_OCCURRENCES, GAME_START_YEAR, GAME_CHECKED_YEAR = 0x400, 0x408 + 0x68, 0x478 + 0x68
CITY_INFECTED, CITY_LOSSES, CITY_ANIMATION = 0x3B0, 0x3B4, 0xA4
GAME_OFFLINE_MP, GAME_PBEM, GAME_HOTSEAT_PLAYER, GAME_MASTER_PASSWORD, PLAYER_PASSWORD = 0x339, 0x15C, 0x158, 0x15D, 0x1204
GAME_DATE_UNIT, GAME_DATE_YEAR, GAME_UNKNOWN_040, TILE_STAGE, TILE_TERRAIN_FLAGS = 0x370 + 0x5C, 0x370 + 0x68, 0x40, 0x34, 0x2C
MAP_VTABLE_SLOTS, MAP_TILE_XY, MAP_TILE_UNCHECKED, MAP_RESOURCE_SITE = 0x12, 0x30, 0x34, 0x44
# And the resources: a tile's resource and unit, the GOOD records' chance
# of running out and tech, and the map's count of each.
TILE_RESOURCE, TILE_UNIT, GOOD_CHANCE, GOOD_TECH, MAP_RESOURCE_COUNTS = 0x08, 0x0C, 0x44, 0x4C, 0x14C
SCENARIO_TRANSITION, SCENARIO_BARBARIANS, SCENARIO_1A72 = 0x8C8, 0x3D48, 0x263A
KIND_EDGES, YIELD_EDGES, ORDER_EDGES, PHASE_EDGES, GOVERNMENT_EDGES, TECH_EDGES = 6, 7, 2, 2, 2, 3
# A trade-list's edge cases: no list, and an empty one.
TRADE_EDGES = 2
# The other players' edge cases: the player itself and the barbarians.
OTHER_EDGES = 2
# The diplomacy's fields (player.h; docs/re/diplomacy.md): embassies, spies,
# alliances and embargoes by player, the cities by landmass and the
# resources traded; the TECH flags that allow a treaty or a trade.
PLAYER_EMBASSY, PLAYER_SPY, PLAYER_ALLIANCES, PLAYER_EMBARGOES = 0xD50, 0xD70, 0xFB0, 0x1030
PLAYER_LANDMASSES, PLAYER_CITIES_ON_LANDMASS, PLAYER_TRADES = 0x19C, 0x1610, 0x1614
TRADE_BY_GOOD = 0x60
DIPLOMACY_FLAGS = (0x100, 0x200, 0x400, 0x800, 0x8000, 0x10000)
# The deals' (civ3/game/diplomacy_deals.cpp, docs/re/diplomacy.md, "Deals"):
# a player's lists of deals by other player (TripleList, 0x10 bytes) and
# its spare resources by GOOD record; relations' second field; the TripleList's
# fields and its nodes' (0x18 bytes: a vtable, three dwords, the next and
# the previous); the kinds of items, whose last is 10, and the edges of the
# kinds and sub-kinds.
PLAYER_LISTS, PLAYER_SPARE, RELATION_BROKEN = 0x161C, 0x1618, 0x04
PLAYER_LISTS_1CD0, PLAYER_LISTS_1ED0 = 0x1CD0, 0x1ED0
LIST_SIZE, NODE_SIZE = 0x10, 0x18
DEAL_KINDS, DEAL_KIND_EDGES, DEAL_SUB_EDGES, DEAL_GOOD_EDGES = 11, 2, 2, 1
# What the review of a player's units reads (player_turn.cpp): the units'
# fields, their vtable's slots 0x44 (an upgrade) and 0x68 (clear_orders),
# their types' AI strategies, the cities' slots 0x1c, 0x24 and 0x5c, the
# player's units by strategy (offence and naval power) and cities, the
# game's preferences, and the map's continents.
FULL_UNIT_SIZE, UNIT_ID, UNIT_STATUS, UNIT_STATE, UNIT_AUTOMATED, UNIT_ESCORTEE = 0x1E0, 0x20, 0x48, 0x64, 0x68, 0x1C4
UNIT_UPGRADE_SLOT, UNIT_CLEAR_ORDERS_SLOT, FULL_UNIT_SLOTS = 0x44, 0x68, 0x70 // 4
TYPE_STRATEGIES = 0x8C
STRATEGY_CHOICES = (0, 1, 2, 3, 0x100, 0x400, 0x800, 0x20000, 0x101)
CITY_UNIT_TYPE_SLOT = 0x24
PLAYER_UNITS_BY_STRATEGY, PLAYER_CITY_COUNT, PLAYER_RESEARCH, PLAYER_SCIENCE_RATE = 0x108, 0x194, 0xFC, 0x1A8
GAME_PREFERENCES, CONTINENT_SIZE, CONTINENT_TILES, CONTINENTS = 0x20, 0x28, 0x24, 13
CIV_FULL_SLOTS, CIV_AGGRESSION, PLAYER_RACE = 9, 0x20, 0x20
# A civilization's leader's title (a text's address) and its vtable's slot
# of the title, which player_leader_title asks where the leader has no
# custom name.
CIV_TITLE, CIV_LEADER_TITLE = 0x910, 0x14
PLAYER_B30, PLAYER_DB0 = 0xB30, 0xDB0
# What the AI's attitude and war plans read beyond that (attitude.cpp): the
# player's waits and grudges, its fields by name with the globals the
# original reads them at, the RACE records' culture group, shunned and
# favourite governments and flavours, the scenario's flavours, and the
# game's players by power rank and its 0x144.
PLAYER_BB0, PLAYER_C30 = 0xBB0, 0xC30
NEGOTIATOR = {"race": (0x20, "players_race"), "unknown_24": (0x24, "players_unknown_24"),
              "unknown_28": (0x28, "players_unknown_28"), "city_count": (0x194, "players_city_count"),
              "government": (0xA0, "players_government"), "culture": (0x181C + 0x20, "players_culture+0x20")}
CIV_CULTURE_GROUP, CIV_SHUNNED, CIV_FLAVOURS = 0x90C, 0x920, 0x960
# A trader-screen's RACE records' name getters, the game's methods
# (biq::Civilization's slots), which the tests that have one copy, and the
# texts they give.
CIV_COPIED = {0x08: "civilization_get_adjective", 0x0C: "civilization_get_name",
              0x10: "civilization_get_leader_name", 0x14: "civilization_get_leader_title",
              0x18: "civilization_get_noun"}
CIV_COPYING = ("trader-screen",)
CIV_TEXTS = {0x1C: (b"Caesar", b"Cleopatra"), 0x3C: (b"Emperor", b"Queen"), 0x74: (b"Roman", b"Egyptian"),
             0x9C: (b"Rome", b"Egypt"), 0xC4: (b"Romans", b"Egyptians")}
SCENARIO_FLAVORS, GAME_BY_RANK, GAME_UNKNOWN_144 = 0x3E2C, 0xBC, 0x144
# What espionage reads (espionage_missions.cpp): the scenario's ESPN records (0xec
# bytes: performed_by, base_cost) and CULT records (0x5c bytes: the
# propaganda chance), the GOVT records' immunity and levels, the player's
# espionage objects and fields by name with the globals the original reads
# them at, the game's people, and the distance find_nearest_city leaves.
SCENARIO_ESPIONAGE, ESPN_SIZE, ESPN_PERFORMED_BY, ESPN_BASE_COST = 0xBC0, 0xEC, 0xE4, 0xE8
SCENARIO_CULTURES, CULT_SIZE, CULT_PROPAGANDA, CULTS = 0xBB4, 0x5C, 0x44, 4
GOV_IMMUNE_TO, GOV_DIPLOMAT_LEVEL, GOV_SPY_LEVEL, GOV_RELATIONS = 0x190, 0x194, 0x198, 0x19C
RELATION_SIZE = 0xC
PLAYER_ESPIONAGE, ESPIONAGE_SIZE = 0x1848, 0x3C
SPY_FIELDS = {"unknown_1a0": (0x1A0, "players_unknown_1a0"), "unit_count": (0x18C, "players_unit_count"),
              "race": (0x20, "players_race"), "culture": (0x181C + 0x20, "players_culture+0x20")}
GAME_HUMAN_PLAYERS = 0x64
SPY_EDGES = 2
KINDS = {"turn-city": len(TURN_WORLDS), "turn-city-improvement": len(TURN_WORLDS), "turn-city-unit": len(TURN_WORLDS),
         "turn-player": len(TURN_WORLDS), "turn-kind": KIND_EDGES, "turn-x": 2,
         "turn-y": 2, "tile-x": 2, "tile-y": 1, "turn-yield": YIELD_EDGES, "turn-order-id": ORDER_EDGES, "phase-player": PHASE_EDGES,
         "phase-id": PHASE_EDGES, "phase-government": GOVERNMENT_EDGES, "phase-tech": TECH_EDGES,
         "phase-tech-known": 2,
         "phase-main-screen": PHASE_EDGES, "phase-retire-screen": PHASE_EDGES, "phase-city": PHASE_EDGES, "phase-map": PHASE_EDGES, "phase-map-id": PHASE_EDGES,
         "phase-diplomat": PHASE_EDGES, "phase-other": OTHER_EDGES, "phase-rival": 2, "goal-reached": 2, "turn-panels": 1, "end-labels": 1, "turn-labels": 1, "phase-reviewer": PHASE_EDGES, "start-race": 2,
         "phase-dealer": PHASE_EDGES, "deal-list": 1, "deal-kind": DEAL_KIND_EDGES, "deal-sub": DEAL_SUB_EDGES,
         "deal-good": DEAL_GOOD_EDGES, "triple-list": 1, "triple-node": 1, "phase-negotiator": PHASE_EDGES,
         "phase-valuer": PHASE_EDGES, "trade-list": TRADE_EDGES, "phase-good": 2, "phase-city-id": 2,
         "phase-unit-id": 2, "phase-trader": PHASE_EDGES, "trader-screen": PHASE_EDGES, "phase-spy": PHASE_EDGES, "espionage-mission": SPY_EDGES,
         "espionage-choice": 1, "spy-owner": 1, "spy-city-id": 2, "spy-target": 3, "spy-target-asks": 3,
         "spy-screen": 2, "phase-spy-player": PHASE_EDGES}
FIRST = ("turn-city", "turn-city-improvement", "turn-city-unit", "turn-player", "phase-player", "phase-id", "phase-main-screen", "phase-retire-screen", "phase-city", "phase-map", "phase-map-id",
         "phase-diplomat", "phase-reviewer", "phase-dealer", "triple-list", "phase-negotiator", "phase-valuer",
         "phase-trader", "trader-screen", "phase-spy", "phase-spy-player")
# The callbacks: the tables' key_index of a cities' world, and the
# civilizations' has_trait.
GUESTS = {"turn-city": (("hash_key_index", None), ("thiscall1", None), ("thiscall0", None), ("thiscall6", None)),
          "turn-city-improvement": (("hash_key_index", None), ("thiscall1", None), ("thiscall0", None),
                                    ("thiscall6", None)),
          "turn-city-unit": (("hash_key_index", None), ("thiscall1", None), ("thiscall0", None), ("thiscall6", None)),
          "turn-player": (("hash_key_index", None), ("thiscall1", None), ("thiscall0", None), ("thiscall6", None)),
          "phase-player": (("hash_key_index", None), ("thiscall1", None), ("thiscall0", None), ("thiscall6", None),
                           ("player_unit_to_disband", None), ("player_choice_of_research", None)),
          "phase-main-screen": (("hash_key_index", None), ("thiscall1", None), ("thiscall0", None), ("thiscall6", None),
                                ("player_unit_to_disband", None), ("player_choice_of_research", None)),
          "phase-id": (("hash_key_index", None), ("thiscall1", None), ("thiscall0", None), ("thiscall6", None),
                       ("player_unit_to_disband", None), ("player_choice_of_research", None))}
GUESTS["phase-city"] = GUESTS["phase-id"]
GUESTS["phase-retire-screen"] = GUESTS["phase-id"]
GUESTS["phase-map"] = GUESTS["phase-id"] + (("thiscall4", None),)
GUESTS["phase-map-id"] = GUESTS["phase-map"]
GUESTS["turn-panels"] = (("thiscall1", None), ("thiscall0", None))
GUESTS["phase-diplomat"] = GUESTS["phase-id"]
GUESTS["phase-reviewer"] = GUESTS["phase-id"]
GUESTS["phase-dealer"] = GUESTS["phase-id"]
GUESTS["triple-list"] = (("thiscall1", None),)
GUESTS["phase-negotiator"] = GUESTS["phase-id"]
GUESTS["phase-valuer"] = GUESTS["phase-id"]
GUESTS["phase-trader"] = GUESTS["phase-id"]
GUESTS["trader-screen"] = GUESTS["phase-id"]
GUESTS["phase-spy"] = GUESTS["phase-id"]
GUESTS["phase-spy-player"] = GUESTS["phase-id"]
# A civilization's has_trait and aggression, in every world.
for _kind in GUESTS:
    GUESTS[_kind] += (("civ_has_trait", None), ("civ_aggression", None))
# And the player's slots that answer (PLAYER_TURN_SLOTS, best_government).
for _kind in GUESTS:
    GUESTS[_kind] += tuple((g, None) for g in sorted(set(PLAYER_TURN_SLOTS.values())) if not g.startswith("thiscall"))
    GUESTS[_kind] += (("player_best_government", None), ("thiscall0_type", None), ("city_defenders_wanted", None))
# The player's slots of two arguments (PLAYER_TURN_SLOTS), in every phase
# world.
for _kind in [k for k in GUESTS if k.startswith("phase-") or k == "trader-screen"]:
    GUESTS[_kind] += (("thiscall2", None), ("thiscall3", None), ("thiscall10", None), ("city_unit_type_choice", None))


def w32(st, a: int, v: int):
    st.write(a, (v & M32).to_bytes(4, "little"))


def place(lay, st, data: bytes | Sparse) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def records(rng: random.Random, n: int, size: int, fields) -> Sparse:
    """n records of random bytes (the driver's fill) but for `fields`:
    (offset, value of the record's index)."""
    data = Sparse(size * n)
    for i in range(n):
        for off, value in fields:
            data.pack_into("<I", size * i + off, value(i) & M32)
    return data


def small(rng: random.Random, lo: int, hi: int, share: float = 0.9) -> int:
    """Mostly in [lo, hi), else around the edges of 32 bits."""
    return rng.randrange(lo, hi) if rng.random() < share else rng.choice((-1, 0x7FFFFFFF, -0x80000000, hi, lo - 1))


def citizens(rng: random.Random, lay, st, most: int) -> bytes:
    """A citizens' id list (id_list.h) of one to `most` citizens, as a city
    has one at least, in one block, some slots empty."""
    count = rng.randrange(1, most + 1)
    block = lay.place(CITIZEN_SIZE * count, 0) if count else 0
    items = []
    for i in range(count):
        data = Sparse(CITIZEN_SIZE)
        values = {"status": 0 if rng.random() < 0.8 else rng.randrange(1, 256),
                  "mood": rng.choice((0, 1, 1, 2, 2)) if rng.random() < 0.95 else rng.getrandbits(32),
                  "worker_type": rng.randrange(CTZNS),
                  "race": rng.randrange(cq.PLAYERS)}
        for field, v in values.items():
            off, fmt = CITIZEN[field]
            data.pack_into(fmt, off, v & (0xFF if fmt == "B" else M32))
        st.write(block + CITIZEN_SIZE * i, data)
        items.append(0 if rng.random() < 0.05 else block + CITIZEN_SIZE * i + CITIZEN_ITEM)
    slots = place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)) if items or rng.random() < 0.7 else 0
    # The last index in use, below the slots' count: a list with empty
    # slots at its end, or none in use (-1 for a list of no slots).
    last = count - 1 if rng.random() < 0.95 else min(rng.randrange(-1, max(count, 1)), count - 1)
    return struct.pack("<IIiiiI", rng.getrandbits(32), slots, -1, 0, last, max(count, 1))


def city_turn(rng: random.Random, lay, st, a: int, capital_edge: bool, most: int, n: int, types: int):
    """A city's fields of the turn, at its address."""
    order = rng.choice((0, 1, 1, 2, 2)) if rng.random() < 0.95 else 3
    # An improvement of the scenario's, which has one.
    if order == 1 and not n:
        order = 2
    values = {"governor": rng.getrandbits(32) & rng.choice((0, 0x10, M32)), "food": rng.choice((0, 5, -1)),
              "order_type": order, "order_id": rng.randrange(max(n if order == 1 else types, 1)),
              "rally_x": M32 if rng.random() < 0.6 else rng.randrange(8),
              "rally_y": M32 if rng.random() < 0.6 else rng.randrange(8),
              "extra_shields": rng.choice((0, 0, 3, -2)), "upkeep": rng.randrange(-2, 10),
              "status": rng.getrandbits(32) & rng.choice((0, 0, 1, 2, 3, M32)),
              "draft_unhappy_turns": rng.choice((0, 0, 0, 1, 5)) if rng.random() < 0.95 else rng.getrandbits(32),
              "propaganda_unhappy": rng.choice((0, 0, 1, 2)), "rush_unhappy_turns": rng.choice((0, 0, 0, 1, 9)),
              "date_unit": rng.choice((0, 0, 1, 2, 3)), "date_month": rng.randrange(1, 13), "date_week": rng.randrange(52),
              "date_year": rng.choice((0, -4000, -3000, 1, 1500)) if capital_edge else rng.randrange(-4000, 2000, 50)}
    for field, v in values.items():
        off, fmt = CITY[field]
        st.write(a + off, struct.pack("<I", v & M32))
    for k in range(3):
        w32(st, a + CITY_TILE_YIELDS + 4 * k, small(rng, 0, 30, 0.95))
    st.write(a + CITY_UNHAPPINESS, bytes(rng.randrange(4) if rng.random() < 0.8 else rng.randrange(256)
                                         for _ in range(9)))
    data = citizens(rng, lay, st, most)
    st.write(a + CITY_CITIZENS, data)
    # Its size, its citizens' count (a city has one at least), and its
    # improvements' pollution, which their few BLDG records' pollution sums
    # (global warming draws a tenth of the cities' total times).
    w32(st, a + cq.CITY["size"][0], max(struct.unpack_from("<i", data, 0x10)[0] + 1, 1))
    w32(st, a + CITY_POLLUTION, rng.choice((0, 0, 1, 3, -1, 12)))
    w32(st, a + CITY_ENTRIES, lay.place(ENTRY_SIZE * max(n, 1), 0))


def make_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None,
               shown: bool = False) -> int:
    """A turn-city's world (the module's doc), and the city; with `shown`,
    the game's popup has the room of one that is shown (a city's turn
    shows it), first, while the region has it in one piece."""
    popup_at = lay.place(POPUP_SHOWN if shown else POPUP_SIZE, 0)
    city = cq.make_world(rng, lay, st, places, guests, ctx, None, False, turn=True)
    q = ctx["city-query"]
    n, goods = q["n"], q["goods"]
    kind, capital, zero = TURN_WORLDS[edge] if edge is not None else \
        (rng.randrange(7) if rng.random() < 0.95 else rng.getrandbits(32), rng.choice(("none", "city", "other")),
         rng.random() < 0.03)
    owner = q["owner"]

    def gov(i):
        return kind if i == q["government"] else rng.randrange(7)
    govs = place(lay, st, records(
        rng, GOVS, GOV_SIZE, ((GOV_CORRUPTION, gov), (GOV_POLICE, lambda i: rng.choice((-1, 0, 1, 2, 3))),
                              (GOV_XENOPHOBIC, lambda i: rng.choice((0, 0, 1))))))
    w32(st, places["scenario_governments"], govs)
    q["governments"] = govs
    q["difficulties"] = place(lay, st, records(
        rng, DIFFS, DIFF_SIZE, ((DIFF_OPTIMAL, lambda i: rng.choice((0, 50, 100, 150))),
                                (DIFF_CORRUPTION, lambda i: rng.choice((0, 50, 100, 200))))))
    w32(st, places["scenario_difficulties"], q["difficulties"])
    q["world_sizes"] = place(lay, st, records(
        rng, WSIZES, WSIZE_SIZE, ((WSIZE_OPTIMAL, lambda i: rng.choice((0, 1, 4, 9, 16, 32))),)))
    w32(st, places["scenario_world_sizes"], q["world_sizes"])
    q["civ_has_trait"] = guests["civ_has_trait"].entry
    q["civ_free_tech"] = guests["player_choice_of_research"].entry if "player_choice_of_research" in guests else 0
    # Only the vtable of the one record is read: whether the civilization
    # has a trait (slot 0) and its free techs (slot 0x1c, which a player's
    # start gives it, answered as the AI's choice of research), where the
    # world has them.
    words = [q["civ_has_trait"]] + [rng.getrandbits(32) for _ in range(CIV_SLOTS - 1)]
    if q["civ_free_tech"]:
        words[CIV_FREE_TECH // 4] = q["civ_free_tech"]
    vtable = place(lay, st, b"".join(struct.pack("<I", w) for w in words))
    # The record (its vtable; the other fields the driver's fill, which the
    # data region has no room to keep apart), at least the record's bytes
    # before the region's end, as the AI's attitude and the governments'
    # values read fields of it.
    q["civ"] = 0
    for _ in range(64):
        end = DATA + FIXED_SLOTS_END + 4 + rng.randrange(DATA_SIZE - FIXED_SLOTS_END - 0x100 - CIV_SIZE) & ~3
        if lay.free(end - 4, end):
            q["civ"] = lay.place(4, 0, end=end)
            break
    if not q["civ"]:
        q["civ"] = lay.place(4, 0)
    w32(st, q["civ"], vtable)
    w32(st, places["scenario_civilizations"], q["civ"])
    w32(st, places["scenario_citizens"], place(lay, st, records(
        rng, CTZNS, CTZN_SIZE, [(CTZN_LUXURY + 4 * k, lambda i: rng.choice((0, 0, 1, 2, 3))) for k in range(3)]
        + [(CTZN_CORRUPTION, lambda i: rng.choice((0, 0, 1, 2))), (CTZN_CONSTRUCTION, lambda i: rng.choice((0, 1, 2)))])))
    q["goods_at"] = goods_at = place(lay, st, records(
        rng, max(goods, 1), GOOD_SIZE, ((GOOD_TYPE, lambda i: rng.choice((0, 1, 1, 2)) if rng.random() < 0.95 else
                                         rng.getrandbits(32)),)))
    w32(st, places["scenario_goods"], goods_at)
    for name, edge_value in (("scenario_food_per_citizen", 2), ("scenario_draft_turn_penalty", 20),
                             ("scenario_citizens_per_happy_face", 2), ("scenario_riot_chance", 20)):
        # The divisors are at least 1, as the game divides by them unchecked;
        # the edge world has them at their least.
        v = 1 if zero else edge_value if edge is not None else rng.choice((1, 2, 3, 20))
        w32(st, places[name], v)
    # The RULE's shield cost in gold, which a building's sale divides its cost
    # by (city_raze.cpp), 1 with the other divisors.
    if "scenario_shield_cost_in_gold" in places:
        w32(st, places["scenario_shield_cost_in_gold"], 1 if zero else rng.choice((1, 2, 3, 4)))

    # The players' fields, at `players` and at their named globals; their
    # arrays of words in one block.
    width = 2 * max(n, q["types"], 4)
    words = place(lay, st, b"".join(struct.pack("<h", rng.choice((0, 0, 1, 0x40, -1)))
                                    for _ in range(width // 2 * len(WORD_ARRAYS) * cq.PLAYERS)))
    for k in range(cq.PLAYERS):
        values = {"race": rng.randrange(CIVS),
                  "difficulty": rng.randrange(DIFFS), "luxury_rate": rng.randrange(11) if rng.random() < 0.95 else 12,
                  "science_rate": rng.randrange(11), "city_count": rng.randrange(20),
                  "building_counts": place(lay, st, b"".join(
                      struct.pack("<h", rng.choice((0, 0, 1, 2, -1))) for _ in range(max(n, 1)))),
                  "small_wonder_cities": place(lay, st, cq.unit_queries.city_ids(rng, n))}
        for i, field in enumerate(WORD_ARRAYS):
            values[field] = words + width * (len(WORD_ARRAYS) * k + i)
        for field, v in values.items():
            off, named = PLAYER[field]
            w32(st, places["players"] + cq.PLAYER_SIZE * k + off, v)
            if named:
                w32(st, places[named] + cq.PLAYER_SIZE * k, v)
    game = places["game"]
    w32(st, game + GAME_HUMANS, rng.getrandbits(32) & rng.getrandbits(32))
    # The game's difficulty, one of the DIFF records.
    w32(st, game + GAME_DIFFICULTY, rng.randrange(DIFFS))

    # The owner's capital, as the edge states say.
    if edge is not None:
        others = [i for i in range(len(q["cities"])) if i != q["own"]]
        cap = {"none": -1, "city": q["own"], "other": others[0] if others else -1}[capital]
        w32(st, places["players_capital"] + cq.PLAYER_SIZE * owner, cap)
        w32(st, places["players"] + cq.PLAYER_SIZE * owner + 0x2C, cap)
    # The cities' vtable, whose methods the production calls are callbacks.
    words = [rng.getrandbits(32) for _ in range(CITY_SLOTS)]
    for slot, guest in CITY_METHODS.items():
        words[slot // 4] = guests[guest].entry
    city_vtable = place(lay, st, b"".join(struct.pack("<I", w) for w in words))
    q["city_vtable"] = city_vtable
    for i, a in enumerate(q["cities"]):
        w32(st, a, city_vtable)
        city_turn(rng, lay, st, a, edge is not None, CITIZENS if i == q["own"] else 1, n, q["types"])
    # The unit that the stub of a player's new unit gives (gen_overrides'
    # SPAWNED_UNIT), of a type of the world, and the game's popup
    # (POPUP_FORM): their vtables' slots that the production calls are
    # callbacks.
    unit = Sparse(UNIT_SIZE)
    words = [rng.getrandbits(32) for _ in range(UNIT_SLOTS)]
    words[UNIT_TAKE_TURN // 4] = guests["thiscall0"].entry
    unit.pack_into("<II", 0, place(lay, st, b"".join(struct.pack("<I", w) for w in words)), 0)
    unit.pack_into("<i", UNIT_TYPE, rng.randrange(q["types"]))
    w32(st, SPAWNED_UNIT, place(lay, st, unit))
    popup = Sparse(POPUP_SHOWN if shown else POPUP_SIZE)
    words = [rng.getrandbits(32) for _ in range(POPUP_SLOTS)]
    words[POPUP_TEXT // 4] = guests["thiscall6"].entry
    q["popup_vtable"] = place(lay, st, b"".join(struct.pack("<I", w) for w in words))
    popup.pack_into("<I", 0, q["popup_vtable"])
    st.write(popup_at, popup)
    w32(st, POPUP_FORM, popup_at)
    m = ctx["world-map"]
    for t in m["pool"] + [m["dummy"]]:
        # The area of the city's own, or of another city the list has, or of none.
        area = q["own"] if rng.random() < 0.6 else rng.choice(q["listed"] + [-1])
        st.write(t + TILE_CITY_AREA, struct.pack("<h", area))
    # The TECH records' flags, of which a sale asks for 0x40: a few records,
    # last, as the data region has no room for the cities' world's count of
    # them, which is the count then (none where even those find no room).
    if "scenario_techs" in places:
        techs = rng.choice((0, 1, 2, 2))
        flags = Sparse(TECH_SIZE * max(techs, 1))
        for i in range(techs):
            flags.pack_into("<I", TECH_SIZE * i + TECH_FLAGS, rng.choice((0, 0, 1, 0x40, 0x41)))
        try:
            q["tech_records"] = place(lay, st, flags)
            w32(st, places["scenario_techs"], q["tech_records"])
        except RuntimeError:
            techs = 0
        q["tech_records_count"] = techs
        w32(st, places["scenario_tech_count"], techs)
    return city


def player_vtable(rng: random.Random, lay, st, guests) -> int:
    """A phase-player's vtable, whose methods that the phase and the start
    of its turn call are callbacks."""
    words = [rng.getrandbits(32) for _ in range(PLAYER_SLOTS)]
    for slot in PLAYER_METHODS:
        words[slot // 4] = guests["thiscall0"].entry
    words[PLAYER_DISBAND // 4] = guests["player_unit_to_disband"].entry
    words[PLAYER_CHOOSE_RESEARCH // 4] = guests["player_choice_of_research"].entry
    words[PLAYER_BEST_GOVERNMENT // 4] = guests["player_best_government"].entry
    # The slots that the start of its turn and the review of its units call.
    for slot, guest in PLAYER_TURN_SLOTS.items():
        words[slot // 4] = guests[guest].entry
    return place(lay, st, b"".join(struct.pack("<I", w) for w in words))


def phase_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, edge: int | None) -> int:
    """A phase-player's world (the module's doc), and the player: made once
    per state, so that a second kind of it (the screen player of the
    phase's world, phase-id) keeps what the first's added (a reviewer's
    units)."""
    if "phase-player" in ctx:
        return ctx["phase-player"]
    # The code of a player's turn allocates unchecked (the deals' nodes, a
    # turn's arrays, the C runtime's data of the thread at the first rand),
    # as the game's does, which only running out of memory fails: no
    # allocation fails (gen_overrides.make_args).
    ctx["allocations-hold"] = True
    make_world(rng, lay, st, places, guests, ctx, None)
    q = ctx["city-query"]
    # The barbarians, now and then, else the city's owner; but a spy's is a
    # civilization's, as the barbarians have none.
    # In a world of deals now and then only, as the barbarians make none.
    civilization = ctx.get("spy-world") or ctx.get("civ-world")
    barbarians = not civilization and \
        (edge == 0 if edge is not None else rng.random() < (0.05 if ctx.get("deals-world") else 0.4))
    k = 0 if barbarians else q["owner"] or (rng.randrange(1, cq.PLAYERS) if civilization else 0)
    player = places["players"] + cq.PLAYER_SIZE * k
    contacts = invariants.contacts(rng, lambda: rng.getrandbits(32) & rng.choice((0, 0x40, M32)))
    invariants.toward(st, places["players"], PLAYER_CONTACT, contacts, range(cq.PLAYERS))
    for j in range(cq.PLAYERS):
        base = places["players"] + cq.PLAYER_SIZE * j
        # Its treasury, the sum of the two words, never negative in a game.
        gold = rng.choice((0, 5, 100, 3000, 30000)) if rng.random() < 0.9 else rng.getrandbits(31)
        key = rng.choice((0, 5, -0x8235, 0x3039)) if rng.random() < 0.9 else rng.getrandbits(32)
        for field, v in (("gold_key", key), ("gold_rest", gold - key)):
            w32(st, base + PHASE[field], v)
            w32(st, places[PHASE_NAMED[field]] + cq.PLAYER_SIZE * j, v)
        paid = b"".join(struct.pack("<i", rng.choice((0, 0, 0, 3, 50, -1))) for _ in range(32))
        st.write(base + PLAYER_E30, paid)
        st.write(places["players_unknown_e30"] + cq.PLAYER_SIZE * j, paid)
        # Contact is both ways (invariants.relations): bit 1 of `contacts`.
        st.write(base + PLAYER_CONTACT, b"".join(struct.pack("<I", c) for c in contacts[j]))
        st.write(base + PLAYER_D90, bytes(rng.choice((0, 0, 1, 7)) for _ in range(32)))
    # Every player's vtable, which the others' queries of it call (its mood
    # toward one, which the United Nations' election asks), the phase's too.
    vtable = player_vtable(rng, lay, st, guests)
    for j in range(cq.PLAYERS):
        w32(st, places["players"] + cq.PLAYER_SIZE * j, vtable)
    game = places["game"]
    turn = rng.randrange(100)
    w32(st, game + cq.GAME_TURN, turn)
    q["turn"] = turn
    cq.set_player(st, places, k, "golden_age_end", turn if rng.random() < 0.4 else rng.choice((M32, turn + 1)))
    w32(st, player + PHASE["unknown_9c"], rng.choice((0, 1, 2, -1)))
    # Every player's units by type, one per PRTO record: the players' in
    # the game have theirs (the world's are of the first).
    for j in range(cq.PLAYERS):
        w32(st, places["players"] + cq.PLAYER_SIZE * j + PHASE["unit_type_counts"], place(lay, st, b"".join(
            struct.pack("<h", rng.choice((0, 0, 1, 3, -1))) for _ in range(max(q["types"], 1)))))
    for i in range(GOVS):
        w32(st, q["governments"] + GOV_SIZE * i + GOV_WAR_WEARINESS, rng.choice((0, 1, 2, 2)))
    government = q["government"] if not barbarians else rng.randrange(GOVS)
    cq.set_player(st, places, k, "government", government)
    ctx["phase-id"], q["phase-government"] = k, government
    w32(st, places["scenario"] + SCENARIO_TRANSITION, government if rng.random() < 0.4 else rng.choice((-1, 0, 1)))
    for i in range(3):
        w32(st, places["scenario"] + SCENARIO_BARBARIANS + 4 * i, rng.randrange(max(q["types"], 1)))
    st.write(places["scenario"] + SCENARIO_1A72, bytes((rng.choice((0, 0, 1)),)))
    w32(st, places["map"] + MAP_BARBARIANS, rng.choice((0, 1, 2, 3, -1)))
    # The players in the game, of those the world sets up (as the game's
    # are), with the phase's and the barbarians, and a civilization at least
    # where the phase's is the barbarians: no game has only them (the cost of
    # a tech divides by 7 for each player in it but the first, less 7).
    bits = (rng.getrandbits(cq.PLAYERS) if rng.random() < 0.5 else rng.getrandbits(cq.PLAYERS) &
            rng.getrandbits(cq.PLAYERS)) | 1 << k | 1
    if not bits & ~1:
        bits |= 1 << rng.randrange(1, cq.PLAYERS)
    w32(st, game + cq.GAME_PLAYER_BITS, bits)
    n = bin(bits).count("1")
    w32(st, game + GAME_CITY_COUNT, rng.choice((0, 2 * n - 3, 2 * n - 2, 4 * n - 4, 4 * n - 3, 200)))
    # The players' power ranks (player.h's 0x24) as the game's ranking
    # leaves them (game_power_ranking): the civilizations in the game 31 for
    # the most down, the others 0 (the barbarians the ranks left, of which
    # the last is 1), which the start of a turn divides by 33 less.
    ranked = [j for j in range(1, cq.PLAYERS) if bits >> j & 1]
    rng.shuffle(ranked)
    ranks = [0] * cq.PLAYERS
    for i, j in enumerate(ranked):
        ranks[j] = 31 - i
    ranks[0] = rng.choice((0, 1))
    for j, rank in enumerate(ranks):
        w32(st, places["players"] + cq.PLAYER_SIZE * j + PLAYER_RANK, rank)
        if "players_unknown_24" in places:
            w32(st, places["players_unknown_24"] + cq.PLAYER_SIZE * j, rank)
    money(rng, lay, st, places, q, k, player)
    game_setup_list(rng, lay, st, places)
    government_world(rng, lay, st, places, q, k, player)
    plague_world(rng, lay, st, places, q, ctx)
    ctx["phase-player"] = player
    return player


def money(rng: random.Random, lay, st, places: dict[str, int], q: dict, k: int, player: int):
    """What a phase-player's money reads beyond its production phase (the
    module's doc)."""
    for i in range(GOVS):
        g = q["governments"] + GOV_SIZE * i
        w32(st, g + GOV_MAINTENANCE, rng.choice((0, 1, 1)))
        w32(st, g + GOV_RATE_CAP, rng.choice((4, 6, 8, 10)) if rng.random() < 0.95 else rng.choice((0, 11)))
        w32(st, g + GOV_FREE_UNITS, rng.choice((M32, 0, 2, 4)))
        for j in range(3):
            w32(st, g + GOV_FREE_UNITS + 4 + 4 * j, rng.choice((0, 1, 2, 3)))
        w32(st, g + GOV_UNIT_COST, rng.choice((0, 1, 2, 3)))
    for i in range(DIFFS):
        w32(st, q["difficulties"] + DIFF_SIZE * i + DIFF_FREE_SUPPORT, rng.choice((0, 1, 4, -1)))
        w32(st, q["difficulties"] + DIFF_SIZE * i + DIFF_PER_CITY, rng.choice((0, 0, 1, 2)))
    if q.get("types_at"):
        for i in range(q["types"]):
            w32(st, q["types_at"] + TYPE_SIZE * i + TYPE_REQUIRES_SUPPORT, rng.choice((0, 1, 1, 1)))
    items = []
    for _ in range(rng.randrange(5) if rng.random() < 0.9 else 0):
        u = Sparse(UNIT_READ)
        u.pack_into("<iii", UNIT_OWNER, k if rng.random() < 0.6 else rng.randrange(cq.PLAYERS),
                    0 if rng.random() < 0.8 else 1, 0)
        u.pack_into("<i", UNIT_TYPE, rng.randrange(max(q["types"], 1)))
        u.pack_into("<ii", UNIT_X, q["x"] + rng.randrange(-2, 3), q["y"] + rng.randrange(-2, 3))
        u.pack_into("<i", UNIT_CONTAINER, -1)
        a = place(lay, st, u)
        items.append(0 if rng.random() < 0.05 else a + UNIT_ITEM)
    w32(st, places["unit_list"] + LIST_SLOTS,
        place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)) if items else 0)
    w32(st, places["unit_list"] + LIST_LAST, len(items) - 1)
    q["units"] = len(items)
    count = len(items) + rng.choice((0, 0, -1, 1, 5, -3))
    w32(st, player + PLAYER_UNIT_COUNT, count)
    if "players_unit_count" in places:
        w32(st, places["players_unit_count"] + cq.PLAYER_SIZE * k, count)
    w32(st, player + PLAYER_TAX_RATE, rng.randrange(11) if rng.random() < 0.95 else 12)
    # The research: a few TECH records of eras around the player's, whose
    # prerequisites are earlier ones or none (a scenario's are its records,
    # which the editor gives), and the game's masks of who knows them (cq's,
    # which have room for more).
    techs = PHASE_TECHS
    data = Sparse(TECH_SIZE * techs)
    for i in range(techs):
        data.pack_into("<ii", TECH_SIZE * i + TECH_COST, rng.choice((1, 3, 10, 40)), rng.choice((0, 0, 1, 2, -1)))
        name = b"Tech %d\0" % i
        data[TECH_SIZE * i + TECH_NAME:TECH_SIZE * i + TECH_NAME + len(name)] = name
        for j in range(4):
            pre = rng.randrange(i) if i and rng.random() < 0.4 else M32
            data.pack_into("<I", TECH_SIZE * i + TECH_PREREQUISITES + 4 * j, pre & M32)
    w32(st, places["scenario_techs"], place(lay, st, data))
    w32(st, places["scenario_tech_count"], techs)
    q["techs"] = techs
    for i in range(WSIZES):
        w32(st, q["world_sizes"] + WSIZE_SIZE * i + WSIZE_TECH_RATE, rng.choice((100, 160, 1000, 0)))
    for i in range(DIFFS):
        # The cost factor, which a tech's cost divides by (the editor's are
        # from 1).
        w32(st, q["difficulties"] + DIFF_SIZE * i + DIFF_COST_FACTOR, rng.choice((1, 4, 6, 10, 12)))
    scenario = places["scenario"]
    w32(st, scenario + RULES_FUTURE_COST, rng.choice((40, 100)))
    w32(st, scenario + RULES_MAX_TURNS, rng.choice((40, 20, 4)))
    w32(st, scenario + RULES_MIN_TURNS, rng.choice((4, 1, 50)))
    w32(st, player + PLAYER_ERA, rng.choice((0, 1, 2)))
    w32(st, player + PLAYER_BULBS, rng.choice((0, 5, 100, 5000, -1)))
    w32(st, player + PLAYER_RESEARCH, rng.randrange(techs) if rng.random() < 0.7 else rng.choice((M32, techs)))
    w32(st, player + PLAYER_RESEARCH_TURNS, rng.choice((0, 3, 40, 100)))
    # The Great Library's gift it noted: whether, the two players' names and
    # the tech.
    st.write(player + PLAYER_LIBRARY, bytes((rng.choice((0, 0, 1)),)) + b"First\0" + bytes(26) +
             (b"Second\0" if rng.random() < 0.5 else b"\0"))
    w32(st, player + PLAYER_LIBRARY_TECH, rng.randrange(techs))
    # Its research goals (player.h's Ring): a start around 0, now and then
    # past 255 (an index the ring takes modulo 256, never negative), a few
    # goals among the techs, -1 and the count; its research the first of
    # them, as the choice of one leaves it. Every slot holds a goal that it
    # had, or none (0, as the player was made), which the ring's code reads
    # where it takes a goal off an empty ring (a person's reached goal after
    # a research of none).
    start = rng.choice((0, 0, 1, 7, 255, 254, 256, 300))
    research = read32(st, player + PLAYER_RESEARCH)
    count = rng.choice((1, 1, 2, 3, 5) if research != M32 else (0, 0, 1, 2))
    goal = lambda: rng.randrange(techs) if rng.random() < 0.7 else rng.choice((M32, techs))
    st.write(player + PLAYER_RING_ITEMS, b"".join(struct.pack("<I", goal() & M32 if rng.random() < 0.3 else 0)
                                                  for _ in range(256)))
    items = player + PLAYER_RING_ITEMS
    for i in range(count):
        w32(st, items + 4 * ((start + i) % 256), research if i == 0 and research != M32 else goal())
    w32(st, player + PLAYER_RING_START, start)
    w32(st, player + PLAYER_RING_COUNT, count)
    # The labels "turn" and "turns" (the releases' table has them at 0x370
    # and 0x374, or 0x36c and 0x370): every dword around them points to one.
    if "text_labels" in places:
        texts = place(lay, st, b"turns\0")
        words = [texts + rng.choice((0, 0, 4, 5)) for _ in range(LABELS_AROUND // 4)]
        w32(st, places["text_labels"], place(lay, st, b"".join(struct.pack("<I", w) for w in words)) - LABELS_FIRST)
    # The game's popup, as its person's choice of research uses it: its
    # picture's fields at 0x13d8 and 0x1590 and its image at 0x1508 are
    # within the data region, over whatever is there.
    vtable = q["popup_vtable"]
    for end in range(DATA + 0x200 + POPUP_SIZE, DATA + DATA_SIZE - POPUP_REACH - 0x100, 0x40):
        if lay.free(end - POPUP_SIZE, end):
            popup = lay.place(POPUP_SIZE, 0, end=end)
            w32(st, popup, vtable)
            w32(st, POPUP_FORM, popup)
            break
    # What a new tech reads: the tech of the fifth worker job (TFRM's
    # +0x218, a word of its own here), the civilization's free techs (its
    # vtable's slot 0x1c, which answers as the AI's choice of research), and
    # the scenario's LEAD records, by a player's id less one: none, or one
    # for each player and one before them, with a few free techs.
    job = place(lay, st, struct.pack("<i", rng.randrange(techs) if rng.random() < 0.8 else rng.choice((-1, techs))))
    w32(st, places["scenario_worker_jobs"], job - TFRM_JOB_TECH)
    words = [q["civ_has_trait"]] + [rng.getrandbits(32) for _ in range(CIV_SLOTS - 1)]
    words[CIV_FREE_TECH // 4] = q["civ_free_tech"]
    w32(st, q["civ"], place(lay, st, b"".join(struct.pack("<I", w) for w in words)))
    scenario = places["scenario"]
    leads = rng.choice((0, 0, cq.PLAYERS))
    w32(st, scenario + SCENARIO_LEAD_COUNT, leads)
    w32(st, scenario + SCENARIO_FIRST_HUMAN, rng.choice((-1, 0, 0)))
    if leads:
        free = place(lay, st, b"".join(struct.pack("<i", rng.randrange(techs)) for _ in range(2)))
        data = bytearray(LEAD_SIZE * (leads + 1))
        for i in range(leads + 1):
            struct.pack_into("<i", data, LEAD_SIZE * i + LEAD_CUSTOM, rng.choice((0, 1)))
            struct.pack_into("<Ii", data, LEAD_SIZE * i + LEAD_TECHS, free, 0)
            struct.pack_into("<i", data, LEAD_SIZE * i + LEAD_TECH_COUNT, rng.choice((0, 1, 2)))
        w32(st, scenario + SCENARIO_LEADS, place(lay, st, bytes(data)) + LEAD_SIZE)
    # The city a player names in a message (gen_overrides' stub of it), and
    # the name of a leader that the stub of a player's gives
    # (hall_of_fame.HOF_LEADER).
    w32(st, NEAREST_CITY, q["cities"][q["own"]])
    w32(st, HOF_LEADER, place(lay, st, b"Leader\0"))
    # The players' contacts where the original reads them by another player.
    # Contact is both ways (invariants.relations), the other bits each side's.
    contacts = invariants.contacts(rng, lambda: rng.getrandbits(32) & rng.choice((0, M32)), 1 / 2)
    invariants.toward(st, places["players"], PLAYER_CONTACT, contacts, range(cq.PLAYERS))
    for j in range(cq.PLAYERS):
        st.write(places["players_contact"] + cq.PLAYER_SIZE * j, b"".join(struct.pack("<I", c) for c in contacts[j]))


def reviewer_size(n: int) -> int:
    """The bytes of a reviewer world's block of n units."""
    return 4 * FULL_UNIT_SLOTS + (FULL_UNIT_SIZE + 8) * n + CONTINENT_SIZE * CONTINENTS


def reviewer_world(rng: random.Random, lay, st, places: dict[str, int], guests, q: dict, k: int, player: int, base: int,
                   n: int):
    """What the review of a phase-reviewer's units reads (the module's doc):
    a unit list of units (up to their armies' fields), mostly the player's, with a vtable of
    callbacks, in states, statuses and escorts of their own; its types' AI
    strategies; the cities' slots that name a unit type or a count; the
    player's units by strategy and cities, and its rates; the game's
    preferences; and the map's continents, as many as the stubs' small
    results reach."""
    # One block at `base`, of n units: the vtable, the units, the list's
    # slots and the continents.
    at_units = 4 * FULL_UNIT_SLOTS
    at_slots = at_units + FULL_UNIT_SIZE * n
    at_continents = at_slots + 8 * n
    block = Sparse(reviewer_size(n))
    words = [rng.getrandbits(32) for _ in range(FULL_UNIT_SLOTS)]
    words[UNIT_UPGRADE_SLOT // 4] = guests["thiscall0"].entry
    words[UNIT_CLEAR_ORDERS_SLOT // 4] = guests["thiscall0"].entry
    block[0:at_units] = b"".join(struct.pack("<I", w) for w in words)
    types = max(q["types"], 1)
    for i in range(n):
        u = at_units + FULL_UNIT_SIZE * i
        block.pack_into("<I", u, base)
        block.pack_into("<iii", u + UNIT_ID, i, q["x"] + rng.randrange(-1, 2), q["y"] + rng.randrange(-1, 2))
        block.pack_into("<i", u + UNIT_OWNER, k if rng.random() < 0.8 else rng.randrange(cq.PLAYERS))
        block.pack_into("<i", u + UNIT_TYPE, rng.randrange(types))
        block.pack_into("<I", u + UNIT_STATUS, rng.getrandbits(32) & rng.choice((0, 0x80, 0x100, 0x180)))
        block.pack_into("<i", u + UNIT_CONTAINER, -1)
        block.pack_into("<i", u + UNIT_STATE, rng.choice((0, 1, 1, 0xF, 0xF, 2, 0x10, 0x11, -1)))
        block[u + UNIT_AUTOMATED] = rng.choice((0, 0, 1))
        block.pack_into("<i", u + UNIT_ESCORTEE, rng.choice((-1, -1, 0, 1)))
        block.pack_into("<iI", at_slots + 8 * i, -1, base + u + UNIT_ITEM)
    for i in range(CONTINENTS):
        block.pack_into("<i", at_continents + CONTINENT_SIZE * i + CONTINENT_TILES, rng.choice((0, 20, 21, 100)))
    st.write(base, block)
    w32(st, places["unit_list"] + LIST_SLOTS, base + at_slots)
    w32(st, places["unit_list"] + LIST_LAST, n - 1)
    if "map_continents" in places:
        w32(st, places["map_continents"], base + at_continents)
    if q.get("types_at"):
        for i in range(q["types"]):
            w32(st, q["types_at"] + TYPE_SIZE * i + TYPE_STRATEGIES, rng.choice(STRATEGY_CHOICES))
    # Its best attacker (a type of the world's first three, or none) and the
    # defenders it wants (city.h's slots 0x1c and 0x5c).
    w32(st, q["city_vtable"] + 0x1C, guests["thiscall0_type"].entry)
    w32(st, q["city_vtable"] + 0x5C, guests["city_defenders_wanted"].entry)
    # Its slot 0x24 names a unit type of the world's, or none.
    w32(st, q["city_vtable"] + CITY_UNIT_TYPE_SLOT, guests["city_unit_type_choice"].entry)
    st.write(player + PLAYER_UNITS_BY_STRATEGY, struct.pack("<h", rng.choice((0, 1, 2, 5, 9))))
    st.write(player + PLAYER_UNITS_BY_STRATEGY + 16, struct.pack("<h", rng.choice((0, 1, 2, 5, 9))))
    w32(st, player + PLAYER_CITY_COUNT, rng.choice((0, 1, 4, 8)))
    w32(st, player + PLAYER_TAX_RATE, rng.choice((3, 5, 7)))
    w32(st, player + PLAYER_SCIENCE_RATE, rng.choice((3, 5, 7)))
    # The meetings' world: people among the others (the AI mostly not one),
    # its contact with most of them and no wait, threats' sums near the
    # bound of 0x200 now and then, and a hotseat game now and then.
    humans = 0
    for j in range(cq.PLAYERS):
        if j != k and rng.random() < 0.6:
            humans |= 1 << j
    if rng.random() < 0.1:
        humans |= 1 << k
    w32(st, places["game"] + GAME_HUMANS, humans)
    st.write(places["game"] + GAME_OFFLINE_MP, bytes((rng.choice((0, 0, 0, 1)),)))
    # Its contact with each is the other's with it (invariants.relations).
    invariants.row_both_ways(st, places["players"], k, PLAYER_CONTACT,
                             [rng.choice((1, 1, 1, 0, 0x21, 3, 5, 0x11)) for _ in range(32)],
                             lambda: rng.choice((0, 0, 0x20, 8)), invariants.CONTACT)
    for j in range(32):
        w32(st, player + PLAYER_B30 + 4 * j, rng.choice((0, 0, 0, 1, 0x20)))
        w32(st, player + PLAYER_DB0 + 4 * j, rng.choice((0, 0, 0x1F0, 0x1FF, 0x200, 0x60)))
    # The civilization's vtable with its effective aggression (slot 0x20),
    # of the player's race, the world's one record.
    # And its free techs (slot 0x1c), which a player's start asks, as the
    # world's vtable before has them.
    words = [guests["civ_has_trait"].entry] + [rng.getrandbits(32) for _ in range(CIV_FULL_SLOTS - 1)]
    words[CIV_AGGRESSION // 4] = guests["civ_aggression"].entry
    if q["civ_free_tech"]:
        words[CIV_FREE_TECH // 4] = q["civ_free_tech"]
    w32(st, q["civ"], place(lay, st, b"".join(struct.pack("<I", w) for w in words)))
    w32(st, player + PLAYER_RACE, 0)
    w32(st, places["game"] + GAME_PREFERENCES, rng.getrandbits(32) & rng.choice((0, 0x4000, 0x8000, 0xC000, M32)))


def negotiations_world(rng: random.Random, lay, st, places: dict[str, int], guests):
    """What the AI's negotiations read beyond the attitude (ai_diplomacy.cpp):
    the vtable of the nodes that they add to their deals' lists, whose
    deletion (as the lists are emptied) is a callback, as the game's is its
    node's destructor; the network's pending deal, with its two lists empty
    or of a few items as the game leaves them (a flag that a deal waits),
    and the game setup's playable civilizations and their alliances (of the
    world's races, alliances 0 to 2)."""
    if "triple_node_vtable" in places:
        w32(st, places["triple_node_vtable"], guests["thiscall1"].entry)
    # The resources the players can import of each other before none is
    # left that the other lacks, which the trades' loops end at.
    w32(st, IMPORTS_LEFT, rng.choice((0, 1, 2, 4, 8)))
    w32(st, IMPORTS_MARK_AT, IMPORTS_MARK)
    if "mp_pending_deal" in places:
        pending = places["mp_pending_deal"]
        st.write(pending, bytes((rng.choice((0, 0, 1)),)))
        for at in (0x14, 0x24):
            st.write(pending + at, struct.pack("<IiII", rng.getrandbits(32), 0, 0, 0))
    game_setup_list(rng, lay, st, places)


def game_setup_list(rng: random.Random, lay, st, places: dict[str, int]):
    """The game setup's playable civilizations and their alliances (of the
    world's races, alliances 0 to 2), a count with its arrays."""
    if "game_setup" in places:
        n = rng.choice((0, 1, 2, 3, 3))
        civs = place(lay, st, b"".join(struct.pack("<i", rng.randrange(CIVS)) for _ in range(n)) or bytes(4))
        alliances = place(lay, st, b"".join(struct.pack("<i", rng.choice((0, 1, 2))) for _ in range(max(n, 1))))
        st.write(places["game_setup"] + 8, struct.pack("<IIi", civs, alliances, n))


def game_flavors(rng: random.Random, lay, st, biq) -> int:
    """The scenario's flavours as its reader leaves them (biq.py's FLAV
    object): up to 7, each with a relation to every one, a value up to 100,
    which the affinities read without checks."""
    n = rng.choice((0, 3, 7, 7))
    first = lay.place(biq.FLAVOR_SIZE * max(n, 1), 0)
    for i in range(n):
        rel = place(lay, st, b"".join(struct.pack("<i", rng.choice((0, 25, 50, 75, 100))) for _ in range(max(n, 1))))
        flav = bytearray(biq.FLAVOR_SIZE)
        struct.pack_into("<I", flav, 0, 1)
        struct.pack_into("<i", flav, 0x104, n)
        struct.pack_into("<III", flav, biq.FLAVOR_RELATIONS + 4, rel, rel + 4 * n, rel + 4 * n)
        st.write(first + biq.FLAVOR_SIZE * i, bytes(flav))
    end = first + biq.FLAVOR_SIZE * n
    return place(lay, st, struct.pack("<IIiIIII", rng.getrandbits(32), 1, n, 0, first, end, end))


def negotiator_world(rng: random.Random, lay, st, places: dict[str, int], guests, ctx: dict, q: dict, k: int,
                     player: int, units: list[int]):
    """What the AI's attitude and war plans read of a phase-negotiator's
    world beyond a reviewer's (the module's doc): the players' relations
    (small, now and then large or negative), waits, grudges, cultures, power
    ranks and points, city counts, units by strategy and races, by player and
    at their named globals; two RACE records with the aggression's callback,
    culture groups, favourite and shunned governments and flavours; the
    units' races; the game's players by rank and its 0x144; and the
    scenario's flavours (game_flavors)."""
    def small_value():
        return rng.choice((0, 0, 0, 1, 1, 2, 3, 5, 9, 10, 11, 17, 20, -1, -3)) if rng.random() < 0.97 else \
            rng.choice((0x7FFFFFFF, -0x80000000, 0x40000000))
    # Of the GOVT records the world has (government_world's count, which
    # the governments index: invariants.players).
    try:
        govs = min(GOVS, cq.unit_queries.read32(st, places["scenario"] + SCENARIO_GOVERNMENTS))
    except KeyError:
        govs = GOVS
    # Contact both ways (invariants.relations), the other bits each side's.
    contacts = invariants.contacts(rng, lambda: rng.choice((0, 0, 8, 0x10, 0x20, 0x30)), 5 / 8)
    invariants.toward(st, places["players"], PLAYER_CONTACT, contacts, range(cq.PLAYERS))
    for j in range(cq.PLAYERS):
        base = places["players"] + cq.PLAYER_SIZE * j
        rows = b"".join(struct.pack("<i", small_value()) for _ in range(32 * 19))
        st.write(base + PLAYER_RELATIONS, rows)
        if "players_relations" in places:
            st.write(places["players_relations"] + cq.PLAYER_SIZE * j, rows)
        for off in (PLAYER_BB0, PLAYER_C30):
            st.write(base + off, b"".join(struct.pack("<i", rng.choice((0, 0, 0, 1, 3, 4, 5, 6, -1, 20)))
                                          for _ in range(32)))
        # Its cities, never a negative count, and of the others one at
        # least: a rival whose peace the AI weighs has cities, the sum of
        # both players' divides it.
        values = {"race": rng.randrange(2), "unknown_24": rng.choice((0, 1, 27, 30, 31, 31, 32, -1)),
                  "unknown_28": rng.choice((0, 10, 100, 1000, 30000)),
                  "city_count": rng.choice((0, 1, 3, 8) if j == k else (1, 3, 8)),
                  "government": rng.randrange(govs), "culture": rng.choice((0, 1, 50, 100, 201, 5000, -1))}
        for field, v in values.items():
            off, named = NEGOTIATOR[field]
            w32(st, base + off, v)
            name, _, extra = named.partition("+")
            if name in places:
                w32(st, places[name] + int(extra or "0", 0) + cq.PLAYER_SIZE * j, v)
        strength = b"".join(struct.pack("<h", rng.choice((0, 0, 1, 2, 5, 9, -1))) for _ in range(2))
        st.write(base + PLAYER_UNITS_BY_STRATEGY, strength)
        if "players_units_by_strategy" in places:
            st.write(places["players_units_by_strategy"] + cq.PLAYER_SIZE * j, strength)
        contact = b"".join(struct.pack("<I", c) for c in contacts[j])
        st.write(base + PLAYER_CONTACT, contact)
        if "players_contact" in places:
            st.write(places["players_contact"] + cq.PLAYER_SIZE * j, contact)
        embargoes = b"".join(struct.pack("<I", rng.choice((0, 0, 0, 1 << rng.randrange(5), rng.getrandbits(32))))
                             for _ in range(32))
        st.write(base + PLAYER_EMBARGOES, embargoes)
        if "players_embargoes" in places:
            st.write(places["players_embargoes"] + cq.PLAYER_SIZE * j, embargoes)
    # Two RACE records whose vtables answer the aggression (slot 0x20).
    words = [guests["civ_has_trait"].entry] + [rng.getrandbits(32) for _ in range(CIV_FULL_SLOTS - 1)]
    words[CIV_AGGRESSION // 4] = guests["civ_aggression"].entry
    vtable = place(lay, st, b"".join(struct.pack("<I", w) for w in words))
    q["civ_vtable"] = vtable
    civs = bytearray(2 * CIV_SIZE)
    for i in range(2):
        struct.pack_into("<I", civs, CIV_SIZE * i, vtable)
        struct.pack_into("<i", civs, CIV_SIZE * i + CIV_CULTURE_GROUP, rng.choice((0, 0, 1, -1)))
        struct.pack_into("<ii", civs, CIV_SIZE * i + CIV_SHUNNED, rng.choice((-1, 0, 1, 2)), rng.choice((-1, 0, 1, 3)))
        struct.pack_into("<I", civs, CIV_SIZE * i + CIV_FLAVOURS, rng.choice((0, 1, 2, 3, 0x41)))
    q["civs_at"] = place(lay, st, bytes(civs))
    w32(st, places["scenario_civilizations"], q["civs_at"])
    if "scenario" in places:
        from . import biq
        w32(st, places["scenario"] + SCENARIO_FLAVORS, game_flavors(rng, lay, st, biq))
    for u in units:
        w32(st, u + UNIT_RACE, rng.choice((0, 1, 1, 2, -1)))
    game = places["game"]
    st.write(game + GAME_BY_RANK, b"".join(struct.pack("<i", rng.randrange(cq.PLAYERS)) for _ in range(32)))
    # The players' count, which the AI's negotiations divide the turn by: at
    # least the human and an AI in a game.
    w32(st, game + GAME_UNKNOWN_144, rng.choice((3, 3, 7, 31, 2, 1)))


def diplomacy_world(rng: random.Random, lay, st, places: dict[str, int], q: dict):
    """What the diplomacy's queries read of a phase-diplomat's world (the
    module's doc): each player's embassies, spies, wars, treaties, alliances
    and embargoes by player, with the by-player copies the original reads
    of another's, its cities on each of the map's landmasses (as many as the
    map's count gives, which the landmass fields' globals hold) and its
    resources traded; and the TECH records' flags among those that allow a
    treaty or a trade."""
    # As many landmasses as the map's tiles are on (world.world_tile's two),
    # or more.
    landmasses = rng.choice((2, 2, 3))
    q["landmasses"] = landmasses
    if "map_landmass_count" in places:
        by_count = rng.random() < 0.5
        st.write(places["map_landmass_count"], struct.pack("<H", landmasses if by_count else 0))
        low = rng.choice((0, 2))
        w32(st, places["map_landmass_low"], low)
        w32(st, places["map_landmass_high"], low + landmasses - 1)
    goods = max(q["goods"], 1)
    wars = invariants.wars(rng)
    treaties = invariants.mutual(lambda: rng.choice((0, 0, 1, 2, 4, 5, 7, rng.getrandbits(32))))
    invariants.toward(st, places["players"], PLAYER_AT_WAR, wars, range(cq.PLAYERS), 1)
    invariants.toward(st, places["players"], PLAYER_TREATIES, treaties, range(cq.PLAYERS))
    for j in range(cq.PLAYERS):
        base = places["players"] + cq.PLAYER_SIZE * j
        fields = {
            PLAYER_EMBASSY: bytes(rng.choice((0, 0, 1)) for _ in range(32)),
            PLAYER_SPY: bytes(rng.choice((0, 0, 0, 1)) for _ in range(32)),
            # Wars and treaties both ways, none with itself (invariants.relations).
            PLAYER_AT_WAR: wars[j],
            PLAYER_TREATIES: b"".join(struct.pack("<I", t) for t in treaties[j]),
            PLAYER_ALLIANCES: b"".join(struct.pack("<I", rng.choice((0, 0, 1 << rng.randrange(5), rng.getrandbits(32))))
                                       for _ in range(32)),
            PLAYER_EMBARGOES: b"".join(struct.pack("<I", rng.choice((0, 0, 1 << rng.randrange(5), rng.getrandbits(32))))
                                       for _ in range(32)),
        }
        for off, data in fields.items():
            st.write(base + off, data)
        for name, off in (("players_at_war", PLAYER_AT_WAR), ("players_embassy", PLAYER_EMBASSY),
                          ("players_spy", PLAYER_SPY), ("players_alliances", PLAYER_ALLIANCES),
                          ("players_embargoes", PLAYER_EMBARGOES)):
            if name in places:
                st.write(places[name] + cq.PLAYER_SIZE * j, fields[off])
        w32(st, base + PLAYER_LANDMASSES, landmasses)
        cities = place(lay, st, b"".join(struct.pack("<i", rng.choice((0, 0, 1, 2, -1)))
                                         for _ in range(max(landmasses, 1))))
        w32(st, base + PLAYER_CITIES_ON_LANDMASS, cities)
        if "players_cities_on_landmass" in places:
            w32(st, places["players_cities_on_landmass"] + cq.PLAYER_SIZE * j, cities)
        # And a city's id on each landmass (its 0x1608), none or the
        # count now and then (value_world's).
        ids = place(lay, st, b"".join(struct.pack("<i", rng.choice((-1, len(q["cities"]),
                                                                    rng.randrange(len(q["cities"])))))
                                      for _ in range(landmasses)))
        w32(st, base + PLAYER_1608, ids)
        if "players_unknown_1608" in places:
            w32(st, places["players_unknown_1608"] + cq.PLAYER_SIZE * j, ids)
        trades = bytearray(TRADE_BY_GOOD * goods)
        for i in range(goods):
            for o in range(cq.PLAYERS):
                if rng.random() < 0.15:
                    trades[TRADE_BY_GOOD * i + 3 * o] = 1
        w32(st, base + PLAYER_TRADES, place(lay, st, bytes(trades)))
    if q.get("tech_records_count"):
        for i in range(q["tech_records_count"]):
            w32(st, q["tech_records"] + TECH_SIZE * i + TECH_FLAGS,
                rng.choice((0,) + DIPLOMACY_FLAGS) | rng.choice((0, 0, 1, 0x40)))


def place_fields(rng: random.Random, lay, st, fields: list[bytes], stride: int) -> int:
    """An array of records `stride` bytes apart of which the code reads only
    the bytes of `fields` (unit_queries.place_strided's way, for more than a
    dword): each record's at a place of its own. The first's address."""
    n = len(fields[0])
    regions = [(DATA, DATA + DATA_SIZE)]
    if getattr(lay, "wide_end", None):
        regions.append((BIG, lay.wide_end))
    for lo, hi in regions:
        for _ in range(1000):
            floor = FIXED_SLOTS_END if lo == DATA else 0x100
            a = lo + rng.randrange(floor, hi - lo - 0x100 - stride * len(fields)) & ~3
            if all(lay.free(a + stride * i, a + stride * i + n) for i in range(len(fields))):
                break
        else:
            continue
        break
    else:
        raise RuntimeError(f"no room in the data region for {len(fields)} records {stride:#x} bytes apart")
    for i, data in enumerate(fields):
        lay.used.append((a + stride * i, a + stride * i + n))
        st.write(a + stride * i, data)
    return a


def espionage_world(rng: random.Random, lay, st, places: dict[str, int], guests, q: dict, k: int, player: int) -> int:
    """What espionage reads of a phase-spy's world (the module's doc), and
    the espionage object."""
    scenario = places["scenario"]
    fields = [struct.pack("<ii", rng.choice((1, 2, 3, 3)), rng.choice((0, 10, 50, 100, 300))) for _ in range(9)]
    w32(st, scenario + SCENARIO_ESPIONAGE, place_fields(rng, lay, st, fields, ESPN_SIZE) - ESPN_PERFORMED_BY)
    fields = [struct.pack("<i", rng.choice((0, 10, 25, 50, 90))) for _ in range(CULTS)]
    w32(st, scenario + SCENARIO_CULTURES, place_fields(rng, lay, st, fields, CULT_SIZE) - CULT_PROPAGANDA)
    for i in range(GOVS):
        g = q["governments"] + GOV_SIZE * i
        w32(st, g + GOV_IMMUNE_TO, rng.choice((-1, -1, -1, rng.randrange(9))))
        w32(st, g + GOV_DIPLOMAT_LEVEL, rng.randrange(4))
        w32(st, g + GOV_SPY_LEVEL, rng.randrange(4))
        # Its relations to each government, whose bribery modifier
        # propaganda reads.
        w32(st, g + GOV_RELATIONS, place(lay, st, b"".join(
            struct.pack("<Iii", 0xCDCDCDCD, rng.choice((-30, -10, 0, 10, 35)), rng.choice((-5, 0, 5)))
            for _ in range(GOVS))))
    for j in range(cq.PLAYERS):
        base = places["players"] + cq.PLAYER_SIZE * j
        # The spy's owner has culture, which its palace has given it every
        # turn since its first city; another may have none yet.
        values = {"unknown_1a0": rng.choice((0, 3, 10, 40)), "unit_count": rng.choice((0, 1, 5, 40)),
                  "race": 0,
                  "culture": rng.choice((1, 100, 2000, 30000)) if j == k or rng.random() < 0.97 else 0}
        for field, (off, named) in SPY_FIELDS.items():
            w32(st, base + off, values[field])
            name, _, extra = named.partition("+")
            if name in places:
                w32(st, places[name] + int(extra or "0", 16) + cq.PLAYER_SIZE * j, values[field])
    # The spy's owner has gold: the game starts no mission for a player
    # without any. Its treasury is the sum of its two words.
    gold = rng.choice((1, 50, 400, 3000, 30000))
    key = rng.choice((0, 5, -0x8235, 0x3039))
    for field, v in (("gold_key", key), ("gold_rest", gold - key)):
        w32(st, places["players"] + cq.PLAYER_SIZE * k + PHASE[field], v)
        w32(st, places[PHASE_NAMED[field]] + cq.PLAYER_SIZE * k, v)
    # The cities' citizens, whom propaganda courts, as many as their size
    # (a spy caught calls its victim's roll_to_declare_war, through the
    # vtable the phase's world gives every player).
    for a in q["cities"]:
        data = citizens(rng, lay, st, 4)
        st.write(a + CITY_CITIZENS, data)
        last = struct.unpack_from("<i", data, 0x10)[0]
        w32(st, a + cq.CITY["size"][0], max(last + 1, 1))
    # The others' capitals, which the starts set missions up against: one
    # of the player's own cities that the city list has (invariants.cities),
    # or none for a player without cities, out of the game. A start's target
    # is another that has one (spy-target), as the game offers no other: a
    # world whose cities are all the spy's owner's or the barbarians' gives
    # one that is not its own city another player.
    listed = q["listed"] or [0]
    owners = q["city_owners"]
    if not {owners[c] for c in q["listed"]} - {0, k}:
        c = next(c for c in q["listed"] if c != q["own"])
        owner = rng.choice([j for j in range(1, cq.PLAYERS) if j != k])
        owners[c] = owner
        st.write(q["cities"][c] + cq.CITY["owner"][0], bytes([owner]))
        if q["city_tiles"][c] is not None:
            st.write(q["city_tiles"][c] + 0x21, bytes([owner]))
        q["owners"] = sorted(set(owners))
    q["spy-targets"] = sorted({owners[c] for c in q["listed"]} - {0, k})
    bits = places["game"] + cq.GAME_PLAYER_BITS
    for j in range(cq.PLAYERS):
        if j != k:
            own = [c for c in q["listed"] if owners[c] == j]
            cq.set_player(st, places, j, "capital", rng.choice(own) if own else -1)
            # The exposure's choice of a player in the game reads its
            # capital unchecked.
            if not own and j:
                w32(st, bits, cq.unit_queries.read32(st, bits) & ~(1 << j))
    w32(st, SPY_CITIES, place(lay, st, struct.pack("<I", len(q["listed"])) + b"".join(
        struct.pack("<ii", cid, q["city_owners"][cid]) for cid in q["listed"])))
    w32(st, places["game"] + GAME_HUMAN_PLAYERS, (rng.getrandbits(32) & rng.choice((0, 0xF, M32))) |
        (1 << k if rng.random() < 0.6 else 0))
    if "map_world_size" in places:
        w32(st, places["map_world_size"], rng.randrange(WSIZES))
    if "unknown_009e5ce4" in places:
        w32(st, places["unknown_009e5ce4"], rng.choice((0, 1, 3, 10, 100)))
    # The players' civilization (race 0, above), whole: a mission's message
    # names a leader by its title (player_leader_title), the record's
    # 0x910 or its vtable's slot 0x14, and a caught spy's victim asks its
    # aggression (slot 0x20).
    words = [q["civ_has_trait"]] + [rng.getrandbits(32) for _ in range(CIV_FULL_SLOTS - 1)]
    if q["civ_free_tech"]:
        words[CIV_FREE_TECH // 4] = q["civ_free_tech"]
    words[CIV_LEADER_TITLE // 4] = guests["thiscall0"].entry
    words[CIV_AGGRESSION // 4] = guests["thiscall0"].entry
    civ = Sparse(CIV_SIZE)
    civ.pack_into("<I", 0, place(lay, st, b"".join(struct.pack("<I", w) for w in words)))
    civ.pack_into("<I", CIV_TITLE, place(lay, st, b"Leader\0"))
    w32(st, places["scenario_civilizations"], place(lay, st, civ))
    kind = rng.choice((1, 2))
    e = player + PLAYER_ESPIONAGE + ESPIONAGE_SIZE * rng.randrange(2)
    st.write(e + 0x1C, struct.pack("<iBxxxiiiiii", k, rng.choice((0, 50, 75, 95, 100)), rng.randrange(9), kind,
                                   rng.choice(listed), rng.randrange(cq.PLAYERS), -1,
                                   rng.choice((0, 10, 100, 1000, 30000))))
    return e


def deal_nodes(rng: random.Random, lay, st, vtable: int, items) -> tuple[int, int, list[int]]:
    """Nodes of a TripleList of the items (three dwords each), linked both
    ways, with the vtable: the first, the last and all of them."""
    nodes = [lay.place(NODE_SIZE, 0) for _ in items]
    for i, (a, item) in enumerate(zip(nodes, items)):
        nxt = nodes[i + 1] if i + 1 < len(nodes) else 0
        prev = nodes[i - 1] if i else 0
        st.write(a, struct.pack("<I3iII", vtable, *(v - (1 << 32) if v > 0x7FFFFFFF else v for v in
                                                    (x & M32 for x in item)), nxt, prev))
    return (nodes[0] if nodes else 0), (nodes[-1] if nodes else 0), nodes


def write_list(st, at: int, head: int, tail: int, count: int, vtable: int):
    st.write(at, struct.pack("<IiII", vtable, count, head, tail))


def deal_item(rng: random.Random, q: dict) -> tuple[int, int, int]:
    """A deal's item: a kind of those the deals know and a sub-kind and an
    amount that fit it, now and then others."""
    kind = rng.randrange(DEAL_KINDS) if rng.random() < 0.95 else rng.choice((-1, DEAL_KINDS))
    return kind, deal_sub(rng, q, kind), rng.choice((0, 1, 5, 100, -1, 0x7FFFFFFF))


def deal_sub(rng: random.Random, q: dict, kind: int | None = None) -> int:
    """A sub-kind for the kind (any where None): a treaty's or gold's, a
    player, a resource, a tech, a city's or a unit's id."""
    if kind is None:
        kind = rng.randrange(DEAL_KINDS)
    if kind in (0, 7, 3) or rng.random() < 0.1:
        return rng.choice((0, 0, 1, 2, -1))
    if kind in (1, 2, 4):
        return rng.randrange(cq.PLAYERS) if rng.random() < 0.95 else 31
    if kind in (5, 6):
        return rng.randrange(max(q["goods"], 1)) if rng.random() < 0.95 else -1
    if kind == 8:
        return rng.randrange(q["techs"]) if rng.random() < 0.9 else rng.choice((-1, q["techs"]))
    return rng.choice((0, 1, 2, 3, -1))


def dealer_world(rng: random.Random, lay, st, places: dict[str, int], guests, q: dict, k: int):
    """What the deals read of a phase-dealer's world (the module's doc):
    each player's lists of deals with each other, now and then of the same
    deals both ways, as a deal leaves them, with the by-player copies that
    the original reads of another's, and its lists at 0x1cd0 and 0x1ed0 by
    player, empty; the resources traded and spare, the
    second relation, the GOOD records' techs and the game's mask of who
    knows them, and a TripleList's node vtable whose deletion is a
    callback."""
    vtable = place(lay, st, guests["thiscall1"].entry.to_bytes(4, "little"))
    q["node_vtable"] = vtable
    # The game's own node vtable too, of the nodes that the code adds to
    # its lists (as the negotiations' world has it).
    if "triple_node_vtable" in places:
        w32(st, places["triple_node_vtable"], guests["thiscall1"].entry)
    list_vtable = lay.place(4, 0)
    turn = q["turn"]
    deals: dict[tuple[int, int], list[tuple[int, list]]] = {}
    for j in range(cq.PLAYERS):
        for o in range(cq.PLAYERS):
            if o == j or 0 in (j, o):
                # None with itself, nor with the barbarians, who make none.
                deals[j, o] = []
            elif o < j:
                # The same deals as o's with j (a deal is both players'),
                # but for some items.
                deals[j, o] = [(end, [deal_item(rng, q) if rng.random() < 0.2 else it for it in items])
                               for end, items in deals[o, j]]
            else:
                deals[j, o] = [(turn + rng.choice((-5, 0, 1, 20)), [deal_item(rng, q) for _ in range(rng.choice((0, 1, 1, 2)))])
                               for _ in range(rng.choice((0, 0, 0, 1, 1, 2)))]
    q["deals"] = deals
    for j in range(cq.PLAYERS):
        base = places["players"] + cq.PLAYER_SIZE * j
        for o in range(32):
            items = []
            for end, its in deals.get((j, o), []):
                # Its header, of the count of its items, which a deal's
                # making gives (the code walks that many nodes after it).
                items.append((-1, len(its), end))
                items += its
            head, tail, nodes = deal_nodes(rng, lay, st, vtable, items)
            count = len(nodes)
            for at in (base + PLAYER_LISTS + LIST_SIZE * o,) +                     ((places["players_lists"] + cq.PLAYER_SIZE * j + LIST_SIZE * o,) if "players_lists" in places else ()):
                write_list(st, at, head, tail, count, list_vtable)
            # Its two other lists by player (0x1cd0 and 0x1ed0), which a
            # player's start empties: empty (nodes for them all would not
            # fit in the data region).
            for other in (PLAYER_LISTS_1CD0, PLAYER_LISTS_1ED0):
                write_list(st, base + other + LIST_SIZE * o, 0, 0, 0, list_vtable)
        # The resources traded, by GOOD record and player: a trade, and
        # whether it is the one that receives it; and its spare ones.
        goods = max(q["goods"], 1)
        trades = bytearray(TRADE_BY_GOOD * goods)
        for i in range(goods):
            for o in range(cq.PLAYERS):
                if rng.random() < 0.35:
                    trades[TRADE_BY_GOOD * i + 3 * o] = 1
                    trades[TRADE_BY_GOOD * i + 3 * o + 1] = rng.choice((0, 1))
        at = place(lay, st, bytes(trades))
        w32(st, base + PLAYER_TRADES, at)
        if "players_unknown_1614" in places:
            w32(st, places["players_unknown_1614"] + cq.PLAYER_SIZE * j, at)
        w32(st, base + PLAYER_SPARE, place(lay, st, bytes(rng.choice((0, 0, 1, 2)) for _ in range(goods))))
        for o in range(cq.PLAYERS):
            v = rng.choice((0, 0, 1, 3))
            w32(st, base + PLAYER_RELATIONS + RELATION_SIZE * o + RELATION_BROKEN, v)
            if "players_relations_1" in places:
                w32(st, places["players_relations_1"] + cq.PLAYER_SIZE * j + RELATION_SIZE * o, v)
        research = rng.randrange(q["techs"]) if rng.random() < 0.7 else M32
        w32(st, base + PLAYER_RESEARCH, research)
        # Its research the first of its goals, as money() has them.
        if research != M32:
            start = read32(st, base + PLAYER_RING_START) if j == k else 0
            w32(st, base + PLAYER_RING_START, start)
            w32(st, base + PLAYER_RING_ITEMS + 4 * (start % 256), research)
            if j != k or read32(st, base + PLAYER_RING_COUNT) == 0:
                w32(st, base + PLAYER_RING_COUNT, 1)
    for i in range(max(q["goods"], 1)):
        w32(st, q["goods_at"] + GOOD_SIZE * i + GOOD_TECH,
            M32 if rng.random() < 0.5 else rng.randrange(q["techs"]) if rng.random() < 0.9 else q["techs"])
    known = place(lay, st, b"".join(struct.pack("<I", rng.getrandbits(cq.PLAYERS) if rng.random() < 0.8 else M32)
                                    for _ in range(q["techs"] + 1)))
    w32(st, places["game"] + cq.GAME_KNOWN, known)
    w32(st, places["game"] + GAME_HUMANS, rng.getrandbits(cq.PLAYERS))
# What the AI's value of a deal reads (#205): the worker jobs (TFRM, 13 of
# them: their tech and resources), the BLDG and PRTO records' techs, a
# player's cities by landmass (unknown_1608), count of techs (unknown_1a0),
# power rank, capital, resources it may trade (unknown_1618), relations 1
# to 3 and 13 toward the others, the game's highest player [guess:
# unknown_144], and the distance the nearest city's search leaves.
JOBS, JOB_SIZE, JOB_TECH, JOB_RESOURCES = 13, 0x74, 0x48, 0x4C
BUILDING_TECH, TYPE_TECH = 0xDC, 0x74
PLAYER_1608, PLAYER_1618, PLAYER_1A0, PLAYER_RANK, PLAYER_CAPITAL = 0x1608, 0x1618, 0x1A0, 0x24, 0x2C
DEALER_RELATIONS = (1, 2, 3, 13)
GAME_144, NEAREST_DISTANCE = 0x144, "unknown_009e5ce4"


def value_world(rng: random.Random, lay, st, places: dict[str, int], q: dict, k: int):
    """What the AI's value of a deal reads of a phase-valuer's world (the
    module's doc)."""
    techs, goods, count = q["techs"], max(q["goods"], 1), len(q["cities"])

    def tech():
        return M32 if rng.random() < 0.3 else rng.randrange(techs)

    def good():
        return M32 if rng.random() < 0.4 else rng.randrange(goods)
    jobs = Sparse(JOB_SIZE * JOBS)
    for i in range(JOBS):
        jobs.pack_into("<III", JOB_SIZE * i + JOB_TECH, tech(), good(), good())
    w32(st, places["scenario_worker_jobs"], place(lay, st, jobs))
    if q.get("buildings_at"):
        for i in range(q["n"]):
            w32(st, q["buildings_at"] + cq.BUILDING_SIZE * i + BUILDING_TECH, tech())
    if q.get("types_at"):
        for i in range(q["types"]):
            w32(st, q["types_at"] + TYPE_SIZE * i + TYPE_TECH, tech())
        if "scenario_unit_type_count" in places:
            w32(st, places["scenario_unit_type_count"], q["types"])
    landmasses = max(q.get("landmasses", 1), 1)
    for j in range(cq.PLAYERS):
        base = places["players"] + cq.PLAYER_SIZE * j
        ids = place(lay, st, b"".join(struct.pack("<i", rng.choice((-1, count, rng.randrange(count), rng.randrange(count))))
                                      for _ in range(landmasses)))
        values = {PLAYER_1608: ("players_unknown_1608", ids),
                  PLAYER_1A0: ("players_unknown_1a0", rng.choice((0, 5, 20, 40))),
                  PLAYER_RANK: ("players_unknown_24", rng.choice((0, 15, 28, 30, 31))),
                  PLAYER_CAPITAL: ("players_capital", rng.choice((-1, rng.randrange(count), rng.randrange(count))))}
        for off, (name, v) in values.items():
            w32(st, base + off, v)
            if name in places:
                w32(st, places[name] + cq.PLAYER_SIZE * j, v)
        w32(st, base + PLAYER_1618, place(lay, st, bytes(rng.choice((0, 0, 1)) for _ in range(goods))))
        for f in DEALER_RELATIONS:
            for o in range(32):
                v = rng.choice((0, 0, 1, 3, 10, 40)) if rng.random() < 0.95 else rng.getrandbits(32)
                w32(st, base + PLAYER_RELATIONS + RELATION_SIZE * o + 4 * f, v)
                if "players_relations" in places:
                    w32(st, places["players_relations"] + cq.PLAYER_SIZE * j + RELATION_SIZE * o + 4 * f, v)
    w32(st, places["game"] + GAME_144, rng.choice((31, 31, 3, 1, 0)))
    # The game's masks per tech (Game+0x510), which a tech's value tests
    # against the civilization's build_often (player_ai.cpp), one past the
    # techs for a tech of the count.
    w32(st, places["game"] + GAME_TECH_MASKS, place(lay, st, b"".join(
        struct.pack("<I", rng.getrandbits(32) & rng.choice((0, 0, 1, M32))) for _ in range(techs + 1))))
    if NEAREST_DISTANCE in places:
        w32(st, places[NEAREST_DISTANCE], rng.choice((1, 2, 3, 7)) if rng.random() < 0.97 else 0)


def trade_list(rng: random.Random, lay, st, q: dict, edge: int | None) -> int:
    """A deal's list of items (the module's doc): each item's kind, mostly
    one of the eleven, and a sub-kind and amount of its kind's."""
    if edge == 0:
        return 0
    n = 0 if edge == 1 else rng.choice((0, 1, 1, 2, 3, 4))
    goods, count = max(q["goods"], 1), len(q["cities"])
    nodes = []
    for _ in range(n):
        kind = rng.randrange(11) if rng.random() < 0.95 else rng.choice((11, -1))
        other = rng.randrange(cq.PLAYERS)
        sub = {0: rng.choice((0, 1, 2, 2, 3)), 1: other, 2: other, 3: rng.choice((0, 1, 1, 2)), 4: other,
               5: rng.randrange(goods), 6: rng.randrange(goods), 7: rng.choice((0, 1, 1, 2)),
               8: rng.randrange(q["techs"]), 9: rng.choice((rng.randrange(count), rng.randrange(count), -1)),
               10: rng.choice((rng.randrange(max(q.get("units", 1), 1)), -1))}.get(kind, rng.randrange(4))
        amount = rng.choice((0, 1, 5, 50, 1000)) if rng.random() < 0.95 else rng.getrandbits(32)
        nodes.append([lay.place(NODE_SIZE, 0), kind, sub, amount])
    for i, (a, kind, sub, amount) in enumerate(nodes):
        nxt = nodes[i + 1][0] if i + 1 < len(nodes) else 0
        prev = nodes[i - 1][0] if i else 0
        st.write(a, struct.pack("<IiiIII", rng.getrandbits(32), kind, sub, amount & M32, nxt, prev))
    head = nodes[0][0] if nodes else 0
    tail = nodes[-1][0] if nodes else 0
    count_field = len(nodes) if rng.random() < 0.95 else rng.choice((0, 1, 2, 5))
    return place(lay, st, struct.pack("<IiII", rng.getrandbits(32), count_field, head, tail))


def government_world(rng: random.Random, lay, st, places: dict[str, int], q: dict, k: int, player: int):
    """What a phase-player's government reads beyond its money (the
    module's doc)."""
    scenario = places["scenario"]
    # The GOVT records, now and then only as many as the players' governments
    # need (invariants.players: a player's government is a record's).
    held = 1 + max(cq.unit_queries.read32(st, places["players"] + cq.PLAYER_SIZE * j + cq.PLAYER["government"][0])
                   for j in range(cq.PLAYERS))
    w32(st, scenario + SCENARIO_GOVERNMENTS, GOVS if rng.random() < 0.9 else held)
    w32(st, scenario + RULES_GOLDEN_AGE, rng.choice((0, 20, 20, 1)))
    techs = q["techs"]
    for i in range(GOVS):
        g = q["governments"] + GOV_SIZE * i
        w32(st, g + GOV_RESETTLE, rng.choice((0, 0, 1)))
        w32(st, g + GOV_TECH, rng.choice((M32, M32, techs, rng.randrange(techs))))
    if q.get("types_at"):
        for i in range(q["types"]):
            a = q["types_at"] + TYPE_SIZE * i + TYPE_ABILITIES
            v = rng.getrandbits(32) & ~(ARMY_INVISIBLE if rng.random() < 0.95 else 0)
            w32(st, a, v)
    if "players_race" in places:
        for j in range(cq.PLAYERS):
            w32(st, places["players_race"] + cq.PLAYER_SIZE * j, 0)
    w32(st, player + PLAYER_MOBILIZED, rng.choice((0, 0, 1, 2)))
    turn = q["turn"]
    w32(st, player + PLAYER_15D0, rng.choice((0, 1, 1, 3, 2)))
    w32(st, player + PLAYER_15D4, turn + rng.choice((-1, 0, 0, 1, 20)))
    w32(st, player + PLAYER_CAPITAL_LOSS, rng.choice((0, 0, 1, 3, -1)))
    st.write(player + PLAYER_WEARINESS, b"".join(
        struct.pack("<i", rng.choice((0, 0, 1, 19, 30, 31, 100, -1, 0x7FFFFFFF))) for _ in range(32)))
    # Its treaties with each are the other's with it, and wars are both
    # ways, none with itself (invariants.relations).
    invariants.row_both_ways(st, places["players"], k, PLAYER_TREATIES,
                             [rng.getrandbits(32) & rng.choice((0, 1, 4, 5, M32)) for _ in range(32)],
                             lambda: rng.getrandbits(32) & rng.choice((0, M32)), invariants.TREATY_BITS)
    wars = invariants.wars(rng)
    invariants.toward(st, places["players"], PLAYER_AT_WAR, wars, range(cq.PLAYERS), 1)
    for j in range(cq.PLAYERS):
        base = places["players"] + cq.PLAYER_SIZE * j
        st.write(base + PLAYER_AT_WAR, wars[j])
        for o in range(cq.PLAYERS):
            w32(st, base + PLAYER_RELATIONS + RELATION_SIZE * o + RELATION_WEARINESS, rng.choice((0, 0, 1, 2, -1)))
    items = []
    for _ in range(rng.randrange(AIRBASES + 1)):
        obj = Sparse(AIRBASE_SIZE)
        obj[AIRBASE_OWNER] = k if rng.random() < 0.6 else rng.randrange(cq.PLAYERS)
        items.append(0 if rng.random() < 0.1 else place(lay, st, obj) + UNIT_ITEM)
    w32(st, places["airbase_list"] + LIST_SLOTS,
        place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)) if items else 0)
    w32(st, places["airbase_list"] + LIST_LAST, len(items) - 1)


def plague_world(rng: random.Random, lay, st, places: dict[str, int], q: dict, ctx: dict):
    """What a phase-player's world's plague reads (the module's doc)."""
    if "game_setup_plague" in places:
        setup = places["game_setup_plague"]
        st.write(setup + SETUP_PERMIT, bytes((rng.choice((0, 1, 1, 1)),)))
        years = (-4000, -3000, -1, 0, 1, 1000, 1900)
        values = (rng.choice(years) + rng.choice((0, 0, 50)), rng.choice((0, 10, 100, 1000)), rng.choice((0, 1, 50, 500)),
                  rng.choice((0, 20, 100)), rng.choice((0, 1, 10, 100)), rng.choice((0, 1, 2, 5)),
                  M32 if rng.random() < 0.5 else rng.choice((0, 7)))
        st.write(setup + SETUP_FIELDS, b"".join(struct.pack("<I", v & M32) for v in values))
    game = places["game"]
    w32(st, game + GAME_OCCURRENCES, rng.choice((0, 0, 1, 2, 5)))
    # The climate's: the game's date (its unit and year), the GAME section's
    # eruption period, the volcanoes' stages (Tile's unknown_34) and the
    # vector of lava, at the size an eruption gives it (mostly).
    w32(st, game + GAME_DATE_UNIT, rng.choice((0, 0, 0, 1)))
    w32(st, game + GAME_DATE_YEAR, rng.choice((-4000, -3950, -10, 0, 1, 1000)))
    w32(st, game + GAME_UNKNOWN_040, rng.choice((0, 0, 1, 5)))
    if "game_setup_eruption_period" in places:
        w32(st, places["game_setup_eruption_period"], rng.choice((1, 10, 5000, 0)))
    # The people's turns' (#197): a hotseat or play-by-email game now and
    # then, its player, the passwords (none, or one; the master's) and the
    # text a popup's field gave, and whether a person's turn was cut short
    # (human_turn).
    st.write(game + GAME_OFFLINE_MP, bytes((rng.choice((0, 0, 0, 1)),)))
    st.write(game + GAME_PBEM, bytes((rng.choice((0, 0, 0, 1)),)))
    w32(st, game + GAME_HOTSEAT_PLAYER, rng.choice((0, 0, 1, 2, 3, 31)))
    words = (b"\0", b"pw\0", b"other\0")
    st.write(game + GAME_MASTER_PASSWORD, rng.choice(words))
    for j in range(cq.PLAYERS):
        st.write(places["players"] + cq.PLAYER_SIZE * j + PLAYER_PASSWORD, rng.choice(words))
    if "entered_text" in places:
        st.write(places["entered_text"], rng.choice(words))
    if "human_turn" in places:
        st.write(places["human_turn"], bytes((rng.choice((0, 0, 1)),)))
    # The colonies' list, which a resource gone asks for its tile's.
    if "colony_list" in places:
        items = [0 if rng.random() < 0.1 else lay.place(AIRBASE_SIZE, 0) + UNIT_ITEM
                 for _ in range(rng.randrange(5))]
        w32(st, places["colony_list"] + LIST_SLOTS,
            place(lay, st, b"".join(struct.pack("<iI", -1, i) for i in items)) if items else 0)
        w32(st, places["colony_list"] + LIST_LAST, len(items) - 1)
    if "lava" in places:
        n = 3 if rng.random() < 0.9 else 2
        buf = lay.place(8 * n, 0)
        st.write(places["lava"], struct.pack("<IIII", 0, buf, buf + 8 * n, buf + 8 * n))
    for off in (GAME_START_YEAR, GAME_CHECKED_YEAR):
        w32(st, game + off, rng.choice((-4000, -3500, -1, 0, 1, 1000, 1900)) + rng.choice((0, 0, 50)))
    goods = max(q["goods"], 1)
    for i in range(goods):
        g = q["goods_at"] + GOOD_SIZE * i
        w32(st, g + GOOD_TYPE, rng.choice((0, 1, 2, 2)))
        w32(st, g + GOOD_CHANCE, rng.choice((0, 1, 1, 2, 100)))
        w32(st, g + GOOD_TECH, M32 if rng.random() < 0.4 else rng.randrange(q["techs"]))
    # Each tile's stack of units (unit_queries' tile_units): a chain of up
    # to three slots of the unit list's.
    m = ctx["world-map"]
    entries = []
    for t in m["pool"] + [m["dummy"]]:
        w32(st, t + TILE_RESOURCE, M32 if rng.random() < 0.4 else rng.randrange(goods))
        w32(st, t + TILE_STAGE, rng.choice((0, 0, 1, 3, 4, 5, -1)))
        head = -1
        for _ in range(rng.choice((0, 0, 1, 2, 3))):
            entries.append((head, rng.randrange(-1, 6)))
            head = len(entries) - 1
        w32(st, t + TILE_UNIT, head)
    if "tile_units" in places:
        data = b"".join(struct.pack("<iI", n, v & M32) for n, v in entries) or bytes(8)
        w32(st, places["tile_units"] + LIST_SLOTS, place(lay, st, data))
        w32(st, places["tile_units"] + LIST_LAST, len(entries) - 1)
        w32(st, places["tile_units"] + 0x18, M32)
    for a in q["cities"]:
        st.write(a + CITY_INFECTED, bytes((rng.choice((0, 0, 1)),)))
        w32(st, a + CITY_LOSSES, rng.choice((0, 1, 5, 25, -1)))
        w32(st, a + CITY_ANIMATION, rng.choice((0, 0, 0xB, 3)))


def value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
          guests) -> int:
    """A value of one of KINDS, with the edge'th case in edge states."""
    v = kind_value(rng, lay, st, base, edge, ctx, places, guests)
    if base in FIRST and base.startswith("phase-") and not ctx.get("spy-world"):
        capitals(st, places, ctx["city-query"])
    return v


def capitals(st, places: dict[str, int], q: dict):
    """The players' capitals as the game keeps them, whichever of the
    world's parts chose them: one of the player's own cities that the city
    list has, or none (-1); a player whose capital is another's has its
    first city instead, or none."""
    listed = set(q["listed"])
    for k in range(cq.PLAYERS):
        cap = cq.unit_queries.read32(st, places["players"] + cq.PLAYER_SIZE * k + cq.PLAYER["capital"][0])
        if cap == M32 or cap in listed and q["city_owners"][cap] == k:
            continue
        own = [c for c in sorted(listed) if q["city_owners"][c] == k]
        cq.set_player(st, places, k, "capital", own[0] if own else -1)


def kind_value(rng: random.Random, lay, st, base: str, edge: int | None, ctx: dict, places: dict[str, int],
               guests) -> int:
    """value()'s, before the capitals are settled."""
    if base == "turn-city":
        return make_world(rng, lay, st, places, guests, ctx, edge, shown=True)
    if base in ("turn-city-improvement", "turn-city-unit"):
        # A city whose order is of the kind that the turn's completion of an
        # improvement or a unit is called for (city_production.cpp), as the
        # turn calls each only for its own kind of order.
        city = make_world(rng, lay, st, places, guests, ctx, edge, shown=True)
        q = ctx["city-query"]
        kind = 1 if base == "turn-city-improvement" else 2
        w32(st, city + CITY["order_type"][0], kind)
        w32(st, city + CITY["order_id"][0], rng.randrange(q["n"] if kind == 1 else q["types"]))
        return city
    if base == "phase-player":
        return phase_world(rng, lay, st, places, guests, ctx, edge)
    if base == "phase-main-screen":
        # The main screen, of which only its player (+0x4dbc) is read: the
        # world's player or the screen player.
        phase_world(rng, lay, st, places, guests, ctx, edge)
        who = ctx["phase-id"] if rng.random() < 0.7 else rng.choice((0, 1, 2, 3, 7))
        return place(lay, st, struct.pack("<i", who)) - MAIN_SCREEN_PLAYER
    if base == "phase-retire-screen":
        # The players' scores, which retirement's winner compares, are
        # numbers, as averages of integers always are; ties among them.
        phase_world(rng, lay, st, places, guests, ctx, edge)
        for k in range(32):
            score = struct.pack("<f", rng.choice((0.0, 0.0, 1.0, 12.5, 12.5, 250.75, 1e6)))
            st.write(places["players"] + cq.PLAYER_SIZE * k + PLAYER_SCORE, score)
            st.write(places["players_score"] + cq.PLAYER_SIZE * k, score)
        # The popup on its frame as popup_construct, whose stub builds
        # nothing, leaves its list's table of virtual bases.
        w32(st, ESP0 - ESP_SHIFT - RETIRE_POPUP + POPUP_LIST_VBPTR, place(lay, st, struct.pack("<ii", 0, NAME_LIST_VBASE)))
        return lay.place(MAIN_SCREEN_RETIRE_END - MAIN_SCREEN_TURN_TIMER, 0) - MAIN_SCREEN_TURN_TIMER
    if base == "phase-id":
        phase_world(rng, lay, st, places, guests, ctx, edge)
        return ctx["phase-id"]
    if base == "phase-diplomat":
        player = phase_world(rng, lay, st, places, guests, ctx, edge)
        diplomacy_world(rng, lay, st, places, ctx["city-query"])
        return player
    if base == "phase-dealer":
        ctx["deals-world"] = True
        player = phase_world(rng, lay, st, places, guests, ctx, edge)
        diplomacy_world(rng, lay, st, places, ctx["city-query"])
        dealer_world(rng, lay, st, places, guests, ctx["city-query"], ctx["phase-id"])
        return player
    if base == "triple-list":
        # Its nodes are allocated unchecked.
        ctx["allocations-hold"] = True
        # A list of a few nodes (none among the edge cases), whose count is
        # now and then not theirs.
        vtable = place(lay, st, guests["thiscall1"].entry.to_bytes(4, "little"))
        n = 0 if edge == 0 else rng.choice((0, 1, 1, 2, 3, 4))
        head, tail, nodes = deal_nodes(rng, lay, st, vtable,
                                       [tuple(rng.choice((0, 1, -1, rng.getrandbits(32))) for _ in range(3)) for _ in range(n)])
        ctx["triple-nodes"] = nodes
        count = n if rng.random() < 0.9 else rng.choice((0, n + 1, -1))
        return place(lay, st, struct.pack("<IiII", rng.getrandbits(32), count, head, tail))
    if base == "triple-node":
        if "triple-nodes" not in ctx:
            raise RuntimeError("a triple-node argument needs a triple-list before it")
        nodes = ctx["triple-nodes"]
        return 0 if edge == 0 or not nodes else rng.choice(nodes)
    if base == "phase-reviewer":
        player = phase_world(rng, lay, st, places, guests, ctx, edge)
        diplomacy_world(rng, lay, st, places, ctx["city-query"])
        dealer_world(rng, lay, st, places, guests, ctx["city-query"], ctx["phase-id"])
        n = rng.randrange(1, 4)
        block = lay.place(reviewer_size(n), 0)
        reviewer_world(rng, lay, st, places, guests, ctx["city-query"], ctx["phase-id"], player, block, n)
        return player
    if base in ("phase-negotiator", "phase-trader", "trader-screen"):
        if base == "trader-screen":
            ctx["civ-world"] = True
        if base in ("phase-trader", "trader-screen"):
            ctx["deals-world"] = True
        player = phase_world(rng, lay, st, places, guests, ctx, edge)
        diplomacy_world(rng, lay, st, places, ctx["city-query"])
        n = rng.randrange(1, 4)
        block = lay.place(reviewer_size(n), 0)
        reviewer_world(rng, lay, st, places, guests, ctx["city-query"], ctx["phase-id"], player, block, n)
        units = [block + 4 * FULL_UNIT_SLOTS + FULL_UNIT_SIZE * i for i in range(n)]
        negotiator_world(rng, lay, st, places, guests, ctx, ctx["city-query"], ctx["phase-id"], player, units)
        if base in ("phase-trader", "trader-screen"):
            dealer_world(rng, lay, st, places, guests, ctx["city-query"], ctx["phase-id"])
            value_world(rng, lay, st, places, ctx["city-query"], ctx["phase-id"])
        negotiations_world(rng, lay, st, places, guests)
        if base == "trader-screen":
            # The person on the screen: another civilization (the
            # barbarians meet no one), in the game.
            k = ctx["phase-id"]
            others = [j for j in range(1, cq.PLAYERS) if j != k]
            me = others[edge % len(others)] if edge is not None else rng.choice(others)
            game = places["game"]
            for at in (game + cq.GAME_PLAYER_BITS, game + GAME_HUMANS):
                w32(st, at, cq.unit_queries.read32(st, at) | 1 << me)
            ctx["screen-player"] = me
            # The two RACE records' names, and their getters the game's
            # (CIV_COPIED), which the screen's words and the advisors' read.
            q = ctx["city-query"]
            for slot, name in CIV_COPIED.items():
                w32(st, q["civ_vtable"] + slot, guests[f"copy:{name}"].entry)
            for i in range(2):
                for off, text in CIV_TEXTS.items():
                    st.write(q["civs_at"] + CIV_SIZE * i + off, rng.choice(text) + b"\0")
            return me
        return player
    if base == "phase-valuer":
        player = phase_world(rng, lay, st, places, guests, ctx, edge)
        q = ctx["city-query"]
        diplomacy_world(rng, lay, st, places, q)
        value_world(rng, lay, st, places, q, ctx["phase-id"])
        return player
    if base in ("phase-spy", "phase-spy-player"):
        ctx["cities-needed"] = ctx["spy-world"] = True
        player = phase_world(rng, lay, st, places, guests, ctx, edge)
        q = ctx["city-query"]
        diplomacy_world(rng, lay, st, places, q)
        e = espionage_world(rng, lay, st, places, guests, q, ctx["phase-id"], player)
        return e if base == "phase-spy" else player
    if base == "start-race":
        # The race a player starts with: one the world has (its one
        # record), or none (-1) for a slot that no one plays, which is not
        # in the game; a player in the game has a race.
        if "phase-id" not in ctx:
            raise RuntimeError("a start-race argument needs a phase player before it")
        # The start allocates the player's arrays unchecked, as the game's
        # code does where only running out of memory fails one.
        ctx["allocations-hold"] = True
        if (edge == 0) if edge is not None else rng.random() < 0.75:
            return rng.randrange(CIVS)
        bits = places["game"] + cq.GAME_PLAYER_BITS
        w32(st, bits, cq.unit_queries.read32(st, bits) & ~(1 << ctx["phase-id"]))
        return M32
    if base in ("spy-target", "spy-target-asks"):
        if "phase-id" not in ctx:
            raise RuntimeError(f"a {base} argument needs a phase-spy before it")
        # Another player with a capital (espionage_world), or, for the
        # missions on a player that ask a person on the screen to choose one
        # (the embassy's, the spy's planting and the exposure:
        # spy-target-asks, or an espionage-mission of theirs), the spy's
        # owner itself, which only that person is given.
        k = ctx["phase-id"]
        others = ctx["city-query"]["spy-targets"]
        asks = base == "spy-target-asks" or ctx.get("espionage-mission") in ASKING_MISSIONS
        if not asks:
            target = (others[0], others[-1], others[0])[edge] if edge is not None else rng.choice(others)
        else:
            target = (others[0], others[-1], k)[edge] if edge is not None else \
                k if rng.random() < 0.25 else rng.choice(others)
        # The person on the screen plays it (spy-screen).
        ctx["spy-asks"] = target == k
        if target == k:
            humans = places["game"] + GAME_HUMAN_PLAYERS
            w32(st, humans, cq.unit_queries.read32(st, humans) | 1 << k)
        return target
    if base == "spy-screen":
        # The player on the screen: the spy's owner where it is asked to
        # choose its target (spy-target), else any.
        if ctx.get("spy-asks"):
            return ctx["phase-id"]
        return edge if edge is not None else rng.randrange(cq.PLAYERS)
    if base == "spy-city-id":
        if "phase-id" not in ctx:
            raise RuntimeError("a spy-city-id argument needs a phase-spy before it")
        # A city the city list has: the setup reads it without testing
        # for an empty slot, as a mission has a city.
        listed = ctx["city-query"]["listed"] or [0]
        return (listed[0], listed[-1])[edge] if edge is not None else rng.choice(listed)
    if base == "spy-owner":
        if "phase-id" not in ctx:
            raise RuntimeError("a spy-owner argument needs a phase-spy before it")
        return places["players"] + cq.PLAYER_SIZE * ctx["phase-id"]
    if base == "espionage-mission":
        ctx["espionage-mission"] = (0, 8)[edge] if edge is not None else rng.randrange(9)
        return ctx["espionage-mission"]
    if base == "espionage-choice":
        if "phase-id" not in ctx:
            raise RuntimeError("an espionage-choice argument needs a phase-spy before it")
        if edge == 0 or rng.random() < 0.4:
            return 0
        return place(lay, st, struct.pack("<ii", rng.choice(ctx["city-query"]["listed"] or [0]), rng.randrange(3)))
    if base in ("trade-list", "phase-good", "phase-city-id", "phase-unit-id"):
        if "phase-id" not in ctx:
            raise RuntimeError(f"a {base} argument needs a phase-player before it")
        q = ctx["city-query"]
        if base == "trade-list":
            return trade_list(rng, lay, st, q, edge)
        n = {"phase-good": max(q["goods"], 1), "phase-city-id": len(q["cities"]),
             "phase-unit-id": max(q.get("units", 0), 1)}[base]
        if edge is not None:
            return (M32, n)[edge]
        return rng.randrange(n) if rng.random() < 0.9 else rng.choice((M32, n))
    if base == "phase-other":
        # Another player of the world, or among the edge cases the player
        # itself or the barbarians.
        if "phase-id" not in ctx:
            raise RuntimeError("a phase-other argument needs a phase-player before it")
        if edge is not None:
            return (ctx["phase-id"], 0)[edge]
        others = [j for j in range(cq.PLAYERS) if j != ctx["phase-id"]]
        ctx["phase-other"] = rng.choice(others) if rng.random() < 0.85 else ctx["phase-id"]
        return ctx["phase-other"]
    if base in ("end-labels", "turn-labels"):
        if "phase-id" not in ctx:
            raise RuntimeError(f"a {base} global needs a phase-player before it")
        texts = place(lay, st, b"turns\0Victory\0")
        first, end = (LABELS_FIRST, END_LABELS) if base == "end-labels" else (0, TURN_LABELS)
        words = [texts + rng.choice((0, 6)) for _ in range((end - first) // 4)]
        return place(lay, st, b"".join(struct.pack("<I", w) for w in words)) - first
    if base == "turn-panels":
        words = [rng.getrandbits(32) for _ in range(TURN_PANEL_SLOTS)]
        words[TURN_PANEL_SHOW // 4] = guests["thiscall1"].entry
        vtable = place(lay, st, b"".join(struct.pack("<I", w) for w in words))
        for name in ("turn_panel_2", "turn_panel_3"):
            w32(st, places[name], vtable)
        # And the message log's, whose slot 0x124 shows it where it was not.
        words = [rng.getrandbits(32) for _ in range(MESSAGE_LOG_SLOTS)]
        words[MESSAGE_LOG_SHOW // 4] = guests["thiscall0"].entry
        w32(st, places["message_log"], place(lay, st, b"".join(struct.pack("<I", w) for w in words)))
        return vtable
    if base == "goal-reached":
        if "phase-player" not in ctx:
            raise RuntimeError("a goal-reached argument needs a phase-player before it")
        if read32(st, ctx["phase-player"] + PLAYER_RESEARCH) == M32:
            return 0
        return edge if edge is not None else rng.randrange(2)
    if base == "phase-rival":
        if "phase-id" not in ctx:
            raise RuntimeError("a phase-rival argument needs a phase-player before it")
        others = [j for j in range(cq.PLAYERS) if j != ctx["phase-id"]]
        ctx["phase-other"] = (others[0], others[-1])[edge] if edge is not None else rng.choice(others)
        return ctx["phase-other"]
    if base == "deal-list":
        # Mostly a few items of the kinds the deals know, now and then none.
        q = ctx["city-query"]
        if "node_vtable" not in q:
            raise RuntimeError("a deal-list argument needs a phase-dealer or phase-trader before it")
        n = 0 if edge == 0 else rng.choice((0, 1, 2, 3, 4))
        head, tail, nodes = deal_nodes(rng, lay, st, q["node_vtable"], [deal_item(rng, q) for _ in range(n)])
        return place(lay, st, struct.pack("<IiII", rng.getrandbits(32), len(nodes), head, tail))
    if base == "deal-kind":
        if edge is not None:
            return (-1, DEAL_KINDS)[edge] & M32
        # Mostly an item of the player's deals with the other before it,
        # whose sub-kind the next deal-sub takes.
        q = ctx["city-query"]
        held = [it for _, items in q.get("deals", {}).get((ctx.get("phase-id"), ctx.get("phase-other")), [])
                for it in items]
        ctx.pop("deal-held", None)
        if held and rng.random() < 0.7:
            kind, sub, _ = rng.choice(held)
            ctx["deal-held"] = sub
        else:
            kind = rng.randrange(DEAL_KINDS)
        ctx["deal-kind"] = kind
        return kind & M32
    if base == "deal-sub":
        q = ctx["city-query"]
        if edge is not None:
            return (-1, 32)[edge] & M32
        if "deal-held" in ctx:
            return ctx.pop("deal-held") & M32
        return deal_sub(rng, q, ctx.get("deal-kind")) & M32
    if base == "deal-good":
        q = ctx["city-query"]
        return M32 if edge == 0 else rng.randrange(max(q["goods"], 1))
    if base == "phase-city":
        # A city of the world, mostly its player's.
        phase_world(rng, lay, st, places, guests, ctx, edge)
        q = ctx["city-query"]
        return q["cities"][q["own"]] if rng.random() < 0.7 else rng.choice(q["cities"])
    if base in ("phase-map", "phase-map-id"):
        # The game's map, with a vtable of the tile lookups (copies of the
        # game's) and a resource's site check (a callback). The tiles'
        # shuffle is a block from operator new that the game never checks,
        # so no allocation fails (gen_overrides.make_args).
        ctx["allocations-hold"] = True
        phase_world(rng, lay, st, places, guests, ctx, edge)
        words = [rng.getrandbits(32) for _ in range(MAP_VTABLE_SLOTS)]
        words[MAP_TILE_XY // 4] = guests["copy:map_tile_xy"].entry
        words[MAP_TILE_UNCHECKED // 4] = guests["copy:map_tile_unchecked"].entry
        words[MAP_RESOURCE_SITE // 4] = guests["thiscall4"].entry
        mw = ctx.setdefault("map-words", {})
        mw[0] = place(lay, st, b"".join(struct.pack("<I", w) for w in words))
        q = ctx["city-query"]
        mw[MAP_RESOURCE_COUNTS // 4] = place(lay, st, b"".join(
            struct.pack("<i", rng.choice((0, 1, 2, 5))) for _ in range(max(q["goods"], 1))))
        return places["map"] if base == "phase-map" else ctx["phase-id"]
    if base in ("phase-tech", "phase-tech-known"):
        if "phase-id" not in ctx:
            raise RuntimeError(f"a {base} argument needs a phase-player before it")
        n = ctx["city-query"]["techs"]
        if base == "phase-tech-known":
            # One of the world's techs, for code that never takes none (the
            # AI's value of a tech divides by the turns to research it, which
            # are none for none).
            return [0, n - 1][edge] if edge is not None else rng.randrange(n)
        e = edge if edge is not None else rng.choices(range(TECH_EDGES + 1), (1,) * TECH_EDGES + (12,))[0]
        return [M32, n, 0, rng.randrange(n)][e]
    if base == "phase-government":
        if "phase-id" not in ctx:
            raise RuntimeError("a phase-government argument needs a phase-player before it")
        q = ctx["city-query"]
        return q["phase-government"] if edge == 0 or edge is None and rng.random() < 0.6 else \
            [GOVS - 1, rng.randrange(GOVS)][1 if edge is None else edge - 1]
    if base == "turn-player":
        make_world(rng, lay, st, places, guests, ctx, edge, shown=True)
        return places["players"] + cq.PLAYER_SIZE * ctx["city-query"]["owner"]
    q = ctx.get("city-query")
    if q is None:
        raise RuntimeError(f"a {base} argument needs a turn-city before it")
    if base == "turn-kind":
        e = edge if edge is not None else rng.choices(range(KIND_EDGES + 1), (1,) * KIND_EDGES + (12,))[0]
        return [0, 1, 2, 3, M32, 0x80000000, rng.randrange(3)][e]
    if base == "tile-x":
        m = ctx["world-map"]
        half = m["width"] >> 1
        count = half * m["height"]
        t = (0, count - 1)[edge] if edge is not None else rng.randrange(count)
        y = t // half
        ctx["tile-y"] = y
        return (t % half) * 2 + (y & 1)
    if base == "tile-y":
        if "tile-y" not in ctx:
            raise RuntimeError("a tile-y argument needs a tile-x before it")
        return ctx["tile-y"]
    if base in ("turn-x", "turn-y"):
        centre = q["x"] if base == "turn-x" else q["y"]
        if edge == 0 or edge is None and rng.random() < 0.3:
            return centre & M32
        return (centre + rng.randrange(-3, 4)) & M32
    if base == "turn-order-id":
        # An improvement or a unit type that the world has, of either kind
        # of order.
        e = edge if edge is not None else rng.choices(range(ORDER_EDGES + 1), (1,) * ORDER_EDGES + (12,))[0]
        most = max(min(q["n"], q["types"]), 1)
        return [0, most - 1, rng.randrange(most)][e]
    # turn-yield
    e = edge if edge is not None else rng.choices(range(YIELD_EDGES + 1), (1,) * YIELD_EDGES + (12,))[0]
    return [0, 1, M32, 2, 100, 0x7FFFFFFF, 0x80000000, rng.randrange(1, 40)][e]
