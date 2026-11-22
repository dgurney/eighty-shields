//! The moves, the founding and the taking of cities, a culture flip and the workers'
//! jobs (civ3/game/unit_move.cpp and those beside it).

use civ3_gen::args::{Kind, Val, Where as ArgWhere};
use civ3_gen::harness::{GenError, GenResult, ESP0, M32, SLOT_GOODS};
use civ3_gen::pack::choice_bytes;
use civ3_gen::random::Random;
use civ3_gen::state::{Placed, Sparse, State, Where};
use civ3_gen::templates::ESP_SHIFT;
use civ3_gen_checks::memory::Memory;
use civ3_gen_checks::{invariants, ranges, real_biq};
use civ3_gen_cities::city_turn as ct;
use civ3_gen_cities::territory;
use civ3_gen_core::registry::{CopyRule, Hook, KindDecl, Loop, Module, Phase};
use civ3_gen_rules::dates;
use civ3_gen_stubs::marks::city_turn::{NEAREST_CITY, NO_OCCUPIERS, POPUP_FORM, SPAWNED_UNIT};
use civ3_gen_stubs::marks::hall_of_fame::HOF_LEADER;
use civ3_gen_stubs::marks::sea;
use civ3_gen_stubs::marks::unit_move::{HUT_CITY, TRANSPORT};
use civ3_gen_units::city_queries::{self as cq, CityQuery};
use civ3_gen_units::unit_commands;
use civ3_gen_units::unit_queries::{self as uq, Query, UnitRules};
use civ3_gen_units::{le_words, ljust, pick, place, place_sparse, read32, slots};
use civ3_gen_world::cx::{Ctx, Cx};
use civ3_gen_world::objects::WorldMap;
use civ3_gen_world::world;
use std::sync::{Arc, LazyLock};

type R<T> = Result<T, GenError>;

// The unit's fields (unit.h) beyond the queries': its place before, its orders, the go-to's path and
// its length, its escortee and its flag's captive, its group move, its escorters' vector (first, last,
// end), its animation's bytes that set_state and the moves read.
const UNIT_PREVIOUS: i64 = 0x2C;
const UNIT_STATE: i64 = 0x64;
const UNIT_PATH: i64 = 0xC0;
const UNIT_PATH_LENGTH: i64 = 0x1C0;
const UNIT_ESCORTEE: i64 = 0x1C4;
const UNIT_CAPTIVE_TYPE: i64 = 0x1EA;
const UNIT_GROUP_MOVE: i64 = 0x1E8;
const UNIT_ESCORTERS_FIRST: i64 = 0x220;
const UNIT_24D: i64 = 0x24D;
const UNIT_AUTOMATED: i64 = 0x68;
const UNIT_VTABLE: i64 = 0x00;
const UNIT_SLOTS: i64 = 0x70 / 4;
const STEP_END_SLOT: i64 = 0x28;
const AI_LIKES_SLOT: i64 = 0x2C;
const STEP_SLOT: i64 = 0x4C;
const SET_TARGET_SLOT: i64 = 0x60;
const CLEAR_ORDERS_SLOT: i64 = 0x68;
const AI_QUERY_SLOT: i64 = 0x24;
const ORDERS_SLOT: i64 = 0x5C;
// The unit's methods beyond those, by their arguments' callbacks.
const UNIT_METHODS: [(i64, &str); 12] = [
    (0x10, "thiscall0"),
    (0x18, "thiscall0"),
    (0x1C, "thiscall0"),
    (0x20, "thiscall0"),
    (0x38, "thiscall1"),
    (0x44, "thiscall0"),
    (0x48, "thiscall1"),
    (0x50, "thiscall3"),
    (0x54, "thiscall0"),
    (0x58, "thiscall2"),
    (0x64, "thiscall0"),
    (0x6C, "thiscall1"),
];
// A tile's (map.h): its overlays and their bits of a goody hut, a camp, an airfield, a radar tower and
// an outpost; its building's id, its territory and the city whose area it is in.
const TILE_OVERLAYS: i64 = 0x28;
const TILE_BUILDING: i64 = 0x1C;
const TILE_TERRITORY: i64 = 0x05;
const TILE_AREA: i64 = 0x6C;
const TILE_RESOURCE: i64 = 0x08;
// The cities a tile is connected to, by player (Tile::connected_city).
const TILE_CONNECTED: i64 = 0x6E;
const TILE_TRIBE: i64 = 0x18;
const HUT: i64 = 1 << 5;
const CAMP: i64 = 1 << 7;
const AIRFIELD: i64 = 1 << 29;
const RADAR: i64 = 1 << 30;
const OUTPOST: i64 = 1 << 31;
// The colonies' and victory locations' lists (id_list.h) and their objects: a location's place as
// words.
const COLONIES: i64 = 6;
// The reached mark of the players' and the game's counts of colonies, airbases, radar towers and
// outposts past what the sessions built.
const BUILT: Placed = Placed("places-built");
const PLACES: i64 = 4;
const PLACE_SIZE: usize = 0x2C;
const PLACE_X: usize = 0x24;
const PLACE_Y: usize = 0x28;
const ITEM: i64 = 0x1C;
// The players' (player.h): treaties by other, and the game's players, its flags' gold and score
// (unknown_340[10], gold_for_capture) and unknown_514.
const PLAYER_SIZE: i64 = 0x20E4;
const PLAYER_TREATIES: i64 = 0xF30;
const PLAYER_BUILDING_COUNTS: i64 = 0x15DC;
const PLAYERS: i64 = 4;
const GAME_PLAYERS: i64 = 0x68;
const GAME_FLAG_SCORE: i64 = 0x368;
const GAME_FLAG_GOLD: i64 = 0x36C;
const GAME_514: i64 = 0x514;
// What units find (unit_finds.cpp): the players' vtables, whose AI's liking of a tech (slot 0x54) a hut
// asks, their era and research; the civilizations' records (0x974 bytes: has_trait first, the tribes'
// names at 0x14 of the first, the culture group at 0x90c); the techs' records (0x74 bytes: era,
// prerequisites, flags); the game's turn, cities and the tribes it uses (bytes from 0x70).
const PLAYER_SLOTS: i64 = 0x40;
const PLAYER_UPDATE_GOVERNMENT: i64 = 0x20;
const PLAYER_TECH_LIKING: i64 = 0x54;
const PLAYER_ATTITUDE: i64 = 0x84;
const PLAYER_ERA: i64 = 0xF4;
const PLAYER_RESEARCH: i64 = 0xFC;
const CIV_SIZE: i64 = 0x974;
const CIV_NAMES: i64 = 0x14;
const CIV_GROUP: i64 = 0x90C;
const CIV_LEADER_GENDER: i64 = 0x910;
const TECH_SIZE: i64 = 0x74;
const TECH_ERA: i64 = 0x48;
const TECH_PREREQS: i64 = 0x58;
const TECH_FLAGS: i64 = 0x68;
const TECHS: i64 = 8;
const BUILDING_REQUIRED_TECH: i64 = 0xDC;
const TYPE_REQUIRED_TECH: i64 = 0x74;
// The AI's strategy of air defence (UnitType::ai_strategies' bit).
const AIR_DEFENCE: i64 = 7;
// The most resources a world names (city_queries' counts are below it).
const GOODS_MAX: i64 = 8;
const GAME_TURN: i64 = 0x54;
const GAME_CITIES: i64 = 0x38;
const GAME_TRIBES: i64 = 0x70;
const TRIBES: usize = 0x4C;
const GAME_60: i64 = 0x60;
const GAME_RACES: i64 = 0x6C;
const PLAYER_UNITS_BY_STRATEGY: i64 = 0x108;
const PLAYER_FLAG_UNITS: i64 = 0x11D0;
// The buildings' objects (tile.h's MapBuilding): id, place and owner, and an airbase's byte of its
// airlift; their tiles' overlay bits.
const BUILDING_SIZE: usize = 0x34;
const BUILDING_ID: usize = 0x20;
const BUILDING_X: i64 = 0x24;
const BUILDING_Y: i64 = 0x28;
const BUILDING_OWNER: i64 = 0x2C;
const BUILDING_BITS: [(&str, i64); 4] = [("colony_list", 0), ("airbase_list", AIRFIELD), ("radar_tower_list", RADAR), ("outpost_list", OUTPOST)];
// A city's vtable (city.h), in dwords: its methods that the moves and the tiles' recomputation of a
// city call are city_turn's callbacks.
const CITY_SLOTS: i64 = 0x40;
const CITY_INSTRUCT_SLOT: i64 = 0x3C;
// The AI's other slots that the production choice and the city's turn call (ai_production.cpp,
// ai_city_turn.cpp), guests of their arguments, and those the air transports and the workers' search
// ask of a city (ai_fleet.cpp, ai_units.cpp).
const CITY_AI_SLOTS: [(i64, &str); 17] = [
    (0x1C, "thiscall0_type"),
    (0x20, "thiscall2_type"),
    (0x24, "thiscall0_type"),
    (0x2C, "thiscall0"),
    (0x30, "thiscall0"),
    (0x40, "city_best_worker_tile_slot"),
    (0x5C, "city_defenders_wanted"),
    (0x60, "city_level"),
    (0x64, "city_level"),
    (0x68, "thiscall3"),
    (0x6C, "city_method_6c"),
    (0x28, "thiscall1"),
    (0x38, "thiscall1"),
    (0x44, "city_count_44"),
    (0x48, "city_supported_units"),
    (0x3C, "city_instruct_worker"),
    (0x34, "city_worst_worked_tile_slot"),
];
// The network object's queue of moves' units (animation_queue.cpp).
const MOVE_IDS: i64 = 0x44268;
// The governments (GOVT, 0x1e8 bytes) and their military police limit.
const GOVERNMENTS: i64 = 4;
// The functions that weigh a tile by the AI's value of it (ai_city_slots.cpp).
const TILE_VALUE_READERS: &[&str] = &["city_ai_tile_value", "city_worst_worked_tile", "city_assign_citizens"];
const GOVERNMENT_SIZE: i64 = 0x1E8;
const GOVERNMENT_POLICE: i64 = 0x1AC;
const GOVERNMENT_FREE_UNITS: i64 = 0x1D0;
const STATES: [i64; 8] = [0, 1, 0x0F, 0x10, 0x1F, 0x20, 0x21, 0x22];
// The workers' jobs (worker_jobs.cpp): the units' moves used, work and job; the TERR records whole
// (0xf0 bytes); the TFRM records whole (0x74 bytes: turns, tech and resources); the map's records of
// the jobs (0x14 bytes from 0x44: adds, removes, needs, TFRM, changes_terrain) and its vtable's tile
// lookups and redraw; the governments' worker rate; the unit types' worker strength; the tiles' terrain
// dword, whose bits 8 to 11 are the base terrain, and their features, whose bit 28 is a forest's harvest.
const UNIT_MOVES_USED: i64 = 0x50;
const UNIT_JOB_PROGRESS: i64 = 0x54;
const UNIT_JOB: i64 = 0x58;
const TERR_SIZE: i64 = 0xF0;
const TERRS: i64 = 16;
const TERR_JOB: i64 = 0x70;
const TERR_CITIES: i64 = 0x78;
const TERR_ALLOW: i64 = 0x7C;
const TERR_MOVEMENT: i64 = 0x5C;
const TERR_LANDMARK_MOVEMENT: i64 = 0xA0;
const TFRM_SIZE: i64 = 0x74;
const TFRM_TURNS: i64 = 0x44;
const MAP_JOBS: i64 = 0x44;
const MAP_JOB_SIZE: i64 = 0x14;
const MAP_TILE_XY: i64 = 0x30;
const MAP_TILE_UNCHECKED: i64 = 0x34;
const MAP_REDRAW: i64 = 0x80;
const MAP_SLOTS: i64 = 0x24;
const GOVERNMENT_WORKER_RATE: i64 = 0x1C0;
const TYPE_WORKER_STRENGTH: i64 = 0x12C;
const TILE_TERRAIN: i64 = 0x2C;
const TILE_FEATURES: i64 = 0x30;
const FOREST: i64 = 7;
const HARVESTED: i64 = 0x10000000;
// The air missions (unit_air.cpp): the air class, the types' air defence and operational range, the
// units' status bit of a recon out, the recon's place and the orders of air superiority, and the game's
// vector of flak.
const AIR_CLASS: i64 = 2;
const TYPE_AIR_DEFENCE: i64 = 0x134;
const TYPE_RANGE: i64 = 0x64;
const UNIT_STATUS: i64 = 0x48;
const RECON_OUT: i64 = 8;
const UNIT_RECON: i64 = 0x6C;
const AIR_SUPERIORITY: i64 = 0xF;
const FLAK_UNITS: i64 = 4;
// The units' life (unit_life.cpp): the types' population cost and the players' counts of their units by
// type.
const TYPE_POPULATION_COST: i64 = 0x68;
const PLAYER_UNIT_TYPE_COUNTS: i64 = 0x15F0;
// And the abilities of a king and of ships that sink, the game's flags of a king's game, and the
// terrains of sea, ocean and jungle.
const KING: i64 = 0x1D;
const SINKS_AT_SEA: i64 = 0xB;
const SINKS_IN_OCEAN: i64 = 0xC;
const KING_GAMES: i64 = 0x1800;
const SEA_TERRAIN: i64 = 0xC;
const OCEAN: i64 = 0xD;
const JUNGLE: i64 = 8;
// The founding (city_founding.cpp): the civilizations' lists of city names (24 bytes each), their counts
// and the governors' settings; the players' races, next names, city counts and flag units owed; the
// cities' grace, names, timers' vector and population; their vtable's AI's unit types; the labels' table's
// "New" and the room's label before it; the DIFF records' free units, of the eight difficulties (a
// defender comes above the third); the game's preferences and the capital's governor's bit, and the modes
// of a defender and of the flags; the map's byte of the replay's kind.
const CIV_CITY_NAMES: i64 = 0x14;
const CIV_CITY_NAME_COUNT: i64 = 0x928;
const CIV_GOVERNOR: i64 = 0x94C;
const CITY_NAME_SIZE: usize = 24;
const PLAYER_RACE: i64 = 0x20;
const PLAYER_NEXT_NAME: i64 = 0x1308;
const PLAYER_CITY_COUNT: i64 = 0x194;
const CITY_GRACE: i64 = 0x58;
const GAME_KNOWN_TECHS: i64 = 0x4F4;
// A civilization's free techs (its vtable's get_free_tech) and a player's count of the techs it knows.
const CIV_FREE_TECH_SLOT: i64 = 0x1C;
const PLAYER_TECH_COUNT: i64 = 0x1A0;
// A TFRM record's size and tech (biq/worker_job.h), and a GOOD record's tech (biq/resource.h).
const WORKER_JOB_SIZE: i64 = 0x74;
const WORKER_JOB_TECH: i64 = 0x48;
const GOOD_TECH: i64 = 0x4C;
// A government's relations toward each government (GOVT's, 3 dwords each) and their count.
const GOV_RELATIONS: i64 = 0x19C;
const GOV_RELATION_COUNT: i64 = 0x1B0;
const CITY_NAME: i64 = 0x1E0;
const CITY_TIMERS: i64 = 0x37C;
const CITY_SPECIALISTS: i64 = 0x134;
const BEST_UNIT_SLOT: i64 = 0x1C;
const DEFENDER_SLOT: i64 = 0x20;
const LABELS_FIRST: i64 = 0x314;
const LABELS_NEW: [i64; 2] = [0x34C, 0x350];
const LABELS_END: i64 = 0x354;
const DIFF_FREE_UNITS: i64 = 0x4C;
const FOUND_DIFFS: i64 = uq::DIFFS;
const GAME_PREFERENCES: i64 = 0x20;
const CAPITAL_GOVERNOR: i64 = 1 << 20;
const DEFENDED_GAMES: i64 = 0x25C00;
const FLAG_GAMES: i64 = 0x24000;
const MAP_REPLAY_BYTE: i64 = 0x210;
// The tiles' landmass (map.h), the game's few, and the game's and the players' counts of cities on each.
const TILE_LANDMASS: i64 = 0x1E;
const LANDMASSES: i64 = 4;
const GAME_PER_CONTINENT: i64 = 0x4F0;
const PLAYER_CITIES_ON_LANDMASS: i64 = 0x1610;
const PLAYER_LANDMASS_FLAGS: i64 = 0x1600;
const MAP_CONTINENTS: i64 = 0x214;
const TYPE_BOMBARD_RANGE: i64 = 0x4C;
const TYPE_UPGRADE_TO: i64 = 0x78;
// The names of the lists and of the cities: those the names' code treats apart, one that starts with
// the label, one that fills the field, and what rounds of the lists give.
const LIST_NAMES: [&[u8]; 9] = [b"Tokyo", b"Istanbul", b"Tenochtitlan", b"Rome", b"New York", b"nUEVA Vista", b"", b"TOKYO", b"Twenty-three letters!!x"];
const CITY_NAMES: [&[u8]; 18] = [
    b"Tokyo", b"Istanbul", b"Tenochtitlan", b"Rome", b"New York", b"nUEVA Vista", b"", b"TOKYO", b"Twenty-three letters!!x", b"New Rome", b"Rome 2",
    b"Neo-Tokyo", b"Not Constantinople", b"Mingapulco", b"1", b"2", b"New Rome 2", b"Babylon",
];
// The labels of a new city's name, as the languages' texts have them: none empty, without which a name
// too long for its field to tell its rounds apart would be taken in every round
// (players::next_city_name).
const NEW_LABELS: [&[u8]; 4] = [b"New", b"New", b"Neu", b"Nueva"];
const JOBS: i64 = 13;
const JOB_BITS: [i64; 11] = [1, 2, 4, 8, 0x10, 0x40, 0x100, 0x10000000, AIRFIELD, RADAR, OUTPOST];
// The jobs that change a terrain, which a TERR record names (planting and clearing a forest, clearing
// wetlands), and the overlay bits a map's job adds and takes off (map.h's MapJob), as the map's
// constructor gives them: real games' maps' values.
const TERRAIN_JOBS: [i64; 3] = [5, 6, 7];
const JOB_ADDS: [i64; 8] = [0, 1, 2, 4, 8, 16, 0x40000000, 0x80000000];
const JOB_REMOVES: [i64; 9] = [0, 4, 8, 12, 64, 0x60000010, 0xA0000010, 0xC000001C, 0xE0000000];
const BASES: [i64; 7] = [0, 1, 2, 3, 11, 12, 13];
const BUILDINGS: [(&str, &str); 4] = [("move-colony", "colony_list"), ("move-airbase", "airbase_list"), ("move-radar-tower", "radar_tower_list"), ("move-outpost", "outpost_list")];
// The taking of cities (city_capture.cpp): the players' fields that it reads beyond the founding's, at
// the named globals too where those have them (the code reads some of them through either, which the game
// keeps in one place).
const CAPTURE_ID: (i64, &str) = (0x1C, "players_id");
const CAPTURE_RACE: (i64, &str) = (0x20, "players_race");
const CAPTURE_CAPITAL: (i64, &str) = (0x2C, "players_capital");
const CAPTURE_GOLD_KEY: (i64, &str) = (0x44, "players_gold_key");
const CAPTURE_GOLD_REST: (i64, &str) = (0x48, "players_gold_rest");
const CAPTURE_GOVERNMENT: (i64, &str) = (0xA0, "players_government");
const CAPTURE_CITY_COUNT: (i64, &str) = (0x194, "players_city_count");
const PLAYER_CUSTOM_NAME: i64 = 0x10FC;
const PLAYER_CUSTOM_NOUN: i64 = 0x115C;
const PLAYER_CUSTOM_ADJECTIVE: i64 = 0x1184;
const PLAYER_CUSTOM_GENDER: i64 = 0x11AC;
const PLAYER_RELATIONS: i64 = 0x1B0;
const PLAYER_SCORE: i64 = 0x11CC;
const PLAYER_LOST: i64 = 0x15B4;
const PLAYER_SCORE_3: i64 = 0x15C4;
const PLAYER_VICTORY_POINTS: i64 = 0x11CC;
const PLAYER_SPACESHIP: i64 = 0x15FC;
const PLAYER_1608: i64 = 0x1608;
const PLAYER_160C: i64 = 0x160C;
const KEEP_SLOT: i64 = 0x18;
// The city's AI methods that a city's capture calls (city.h's assign_citizens, ai_set_production).
const CITY_ASSIGN_SLOT: i64 = 0x38;
const CITY_AI_PRODUCTION_SLOT: i64 = 0x58;
const CONVERT_SLOT: i64 = 0x14;
const ALL_PLAYERS: usize = 32;
const CIV_VTABLE_SLOTS: i64 = 8;
const CIV_ADJECTIVE_SLOT: usize = 0x08;
const CIV_NOUN_SLOT: usize = 0x18;
const CIV_ATTITUDE_SLOT: usize = 0x20;
const BUILDING_NAME: i64 = 0x44;
const BUILDING_CIVILOPEDIA: i64 = 0x64;
const BUILDING_CULTURE: i64 = 0x98;
const CITY_LEVEL: i64 = 0x5C;
const CITY_CULTURE: i64 = 0x140;
const CITY_ANIMATION: i64 = 0xA4;
const CITY_CTPG_28: i64 = 0x3B0;
const CITY_SHIELDS: i64 = 0x44;
const CITY_OWNER: i64 = 0x28;
const CITY_ID: i64 = 0x20;
const CITY_X: i64 = 0x24;
const CITY_SIZE: i64 = 0x138;
const CITY_ORDER: i64 = 0x4C;
const ORDERED: [(&str, i64); 2] = [("players_improvements_ordered", 0x15E0), ("players_units_ordered", 0x15F4)];
// A player's end (player_end.cpp): the game's flags of regicide, mass regicide and a new start, and those
// it is mostly given; the game's end's kind, hotseat byte and last player (last_player); a player's score,
// flags and its flag of a new start had, mobilization and wars; a unit type's worker actions and their bit
// of founding cities.
const END_GAMES: i64 = 0x1880;
const END_FLAGS: [i64; 7] = [0, 0, 0x80, 0x80, 0x880, 0x1880, 0x800];
const GAME_END_KIND: i64 = 0x48;
const GAME_OFFLINE_MP: i64 = 0x339;
const GAME_LAST_PLAYER: i64 = 0x144;
const PLAYER_SCORE_FLOAT: i64 = 0x4C;
const PLAYER_FLAGS: i64 = 0x40;
const PLAYER_RESPAWNED: i64 = 2;
const PLAYER_MOBILIZED: i64 = 0xA4;
const PLAYER_AT_WAR: i64 = 0xD30;
const TYPE_WORKER_ACTIONS: i64 = 0xB0;
const FOUNDS_CITIES: i64 = 2;
const TYPE_STRATEGIES: i64 = 0x8C;
const FLAG_STRATEGY: i64 = 1 << 18;
const UNIT_AI_CITY: i64 = 0x1C8;
const UNIT_RACE: i64 = 0x38;
const UNIT_CAPTIVE_RACE: i64 = 0x1EC;
const GAME_LOST_CITIES: i64 = 0x340;
const GAME_CITY_POINTS: i64 = 0x360;
const SCORE_GAMES: i64 = 0x26000;
const ELIMINATION_GAMES: i64 = 0x400;
const SCENARIO_DEFAULT_CITIZEN: i64 = 0x85C;
const GOVERNMENT_RESETTLES: i64 = 0x28;
// A GOVT record's relations toward each government (biq/government.h) and assimilation.
const GOVERNMENT_RELATIONS: i64 = 0x19C;
const GOVERNMENT_RELATION_COUNT: i64 = 0x1B0;
const GOVERNMENT_ASSIMILATION: i64 = 0x1A4;
// The scenario's lowest CULT ratio and its record's index (scenario.h).
const SCENARIO_LOWEST_CULTURE_RATIO: i64 = 0x860;
pub const CONTINENTS: i64 = 8;
const CONTINENT_TILES: i64 = 0x24;
const TYPE_SPECIAL_ACTIONS: i64 = 0xAC;
const PLUNDERS: i64 = 0x10080000;
// The original leader's AI passes city_order_turns an order of its frame that it never sets, whose dwords
// the dispatcher's call of Unit_ai_can_sacrifice leaves on an AI's unit: the unit's address as its id, 8
// below the entry esp, and the dispatcher's return address as its kind, which the order's turns read only
// as none of 0 to 2 (any code address is). The turns are then more than ten, as the rewrite takes them
// (docs/re/departures.md, "The great leader's order").
const LEADER_ORDER: i64 = ESP0 - ESP_SHIFT - 8;
const LEADER_ORDER_KIND: i64 = 0x00463671;
// The culture flip (city_flip.cpp): the game's flag of cultural conversions, the city's status bits of
// disorder and celebration, the players' difficulty, culture total and turns of a lost capital, the DIFF
// records' citizens quelled per unit.
const FLIP_GAMES: i64 = 0x8000;
const CITY_STATUS: i64 = 0x30;
const PLAYER_DIFFICULTY: i64 = 0x30;
const PLAYER_CULTURE_TOTAL: i64 = 0x183C;
const PLAYER_CAPITAL_LOSS: i64 = 0x15C8;
const DIFF_QUELLED: i64 = 0x78;
// The reached mark of a RULE section's unit or resource of any record.
const RULE_RECORD: Placed = Placed("rule-records");
// A scenario's CITY record: its name of 24 bytes at 2, and its buildings' array at 0x20.
const SCEN_CITY_NAME: usize = 0x02;
const SCEN_CITY_NAME_SIZE: usize = 0x18;
const SCEN_CITY_BUILDINGS: i64 = 0x20;
const QUEUE_SIZE: usize = 4 * 0x2000;
// The tests of a unit's escorters (unit_escorters.cpp), whose unit's vector a save can give another size.
const ESCORT_TESTS: [&str; 4] = ["unit_has_escorters", "unit_add_escorter", "unit_set_escortee", "unit_release_escorters"];

// The path finder's searches as its callers make them (kinds, range, relations, overlays, known only): the
// retreat's (combat_units.cpp), the airdrop's, the airlift's, the precision strike's and the rebase's
// (unit_commands.cpp's search), and the bombard's of a cruise missile and of the rest (unit_strikes.cpp's
// check_bombard_target).
const SEARCHES: [(i64, i64, i64, i64, i64); 7] = [
    (0x101, 1, 2, 0, 0),
    (1, 0, 0xFFFE, 0, 0),
    (0x1002, 0, 1, 0, 0),
    (2, 0, 0xFFFE, 0, 0),
    (0x403, 0, 1, 0, 0),
    (0x2007, 0, 0xFFFE, 0xF000001F, 1),
    (0x2207, 0, 0xFFFE, 0xF000001F, 1),
];
// The path finder's fields (path_finder.h) and the airlift's improvement flag (an airport's), which its search
// sets before it (0x005c3439's caller).
const FINDER_FIELDS: [i64; 7] = [0x04, 0x08, 0x0C, 0x10, 0x14, 0x20, 0x24];
const FINDER_ABILITY: i64 = 0x18;
const AIRPORT: i64 = 0x40000;

// The functions that count a unit's visits of each tile in the trade network's per_tile: the turn and a group's
// go-to (unit_orders.cpp), and what calls the turn.
const VISIT_TESTS: &[&str] = &["unit_take_turn", "unit_group_turn", "unit_standing_orders"];

// The orders that go to a destination (unit_orders.cpp), and what carries them out.
const GOTO_TESTS: &[&str] = &[
    "unit_take_turn", "unit_carry_out_orders", "unit_go_to", "unit_group_turn", "unit_road_to_tile", "unit_colony_turn",
    "unit_auto_irrigate", "unit_auto_trade_routes", "unit_auto_clear_forest", "unit_auto_clear_swamp", "unit_auto_clear_pollution",
    "unit_auto_city_tiles",
];
const UNIT_GOTO: i64 = 0xB0;
const UNIT_BOMBARD_TARGET: i64 = 0x1E0;
// What explores, by its landmass or its city's sea.
const EXPLORE_TESTS: &[&str] = &["unit_explore", "unit_carry_out_orders", "unit_take_turn", "unit_standing_orders"];

// The workers' automations that work for the worker's city (unit_orders.cpp).
const WORKER_TESTS: &[&str] = &["unit_auto_irrigate", "unit_auto_city_tiles"];

// The kinds that make the world, which a world's first argument is.
const FIRST: &[&str] = &[
    "move-unit", "move-game", "move-unit-item", "strike-unit", "attack-unit", "air-defence-unit", "move-owner", "move-map", "move-tile",
    "move-city", "production-city", "move-colony", "move-airbase", "move-radar-tower", "move-outpost", "found-unit", "found-owner",
    "found-city", "found-tile", "found-game", "found-map", "capture-owner", "capture-loser", "capture-city", "capture-citizen",
    "flip-city", "leader-unit", "finder", "art-player", "refresh-unit", "step-units",
];

/// refresh-unit's: a move's, and the art's slots, its delete and the INI's path at its 4.
static REFRESH_GUESTS: LazyLock<Vec<(&'static str, Option<i64>)>> = LazyLock::new(|| {
    let mut out = MOVE_GUESTS.clone();
    for g in ["thiscall1", "sprite_palette_part"] {
        if !out.iter().any(|(n, _)| *n == g) {
            out.push((g, None));
        }
    }
    out
});

/// The count of animations_step's units (step-units').
#[derive(Clone, Copy)]
struct StepUnits(i64);

/// GUESTS' move-unit: the commands' and what the moves add, the player's slots that answer and the
/// civilizations' name getters.
pub static MOVE_GUESTS: LazyLock<Vec<(&'static str, Option<i64>)>> = LazyLock::new(|| {
    let mut out: Vec<(&'static str, Option<i64>)> = unit_commands::COMMAND_GUESTS.to_vec();
    for g in [
        "thiscall2", "thiscall6", "thiscall0_type", "thiscall2_type", "thiscall0_landmass", "getter", "civ_aggression", "player_best_government",
        "city_best_worker_tile_slot", "city_defenders_wanted", "unit_count_2c", "unit_escorts_needed", "unit_escorts_with_it", "city_level", "city_method_6c",
        "city_count_44", "city_supported_units", "city_worst_worked_tile_slot", "city_instruct_worker", "city_worker_job", "unit_tile_value", "unit_is_enemy_of_player", "player_attitude", "unit_target_value", "unit_step",
    ] {
        out.push((g, None));
    }
    let mut turn: Vec<&'static str> = ct::PLAYER_TURN_SLOTS.iter().map(|s| s.1).filter(|g| !g.starts_with("thiscall")).collect();
    turn.sort_unstable();
    turn.dedup();
    out.extend(turn.into_iter().map(|g| (g, None)));
    out
});
static FOUND_UNIT_GUESTS: LazyLock<Vec<(&'static str, Option<i64>)>> = LazyLock::new(|| {
    let mut out = MOVE_GUESTS.clone();
    out.push(("unit_wartime_enemy", None));
    out
});
static EMPTY_QUEUE: LazyLock<Arc<[u8]>> = LazyLock::new(|| vec![0u8; QUEUE_SIZE].into());
static NO_MOVES: LazyLock<Arc<[u8]>> = LazyLock::new(|| vec![0xFFu8; QUEUE_SIZE].into());
static CITY_RECORDS: LazyLock<Vec<(Vec<u8>, Vec<Vec<i64>>)>> = LazyLock::new(|| real_biq::file_records("CITY").iter().filter_map(|b| real_biq::mapped("CITY", b)).collect());

struct Move;
#[derive(Clone, Copy)]
struct MoveTo(i64, i64);
struct AttackTo(i64);
/// Each list's objects.
struct Buildings(Vec<(&'static str, Vec<i64>)>);
struct Work(i64);
struct JobTile;
struct Flags(i64);
/// A goody hut's outcome in the game's crash (move-hut-alone): its taker out of the game and the barbarians alone in it.
struct HutAlone;
struct ChosenCity(i64);
struct Found(i64);
struct Capture {
    taker: i64,
    loser: i64,
    city: i64,
    citizens: Vec<i64>,
    players: i64,
}
struct CancelGroup;
struct VictimPlayer(i64);
/// A teleport's destination and its telepad (0 for a city's).
#[derive(Clone, Copy)]
struct Teleport(i64, i64, i64);
/// A path finder's search, as a caller sets it up (SEARCHES), at a place.
#[derive(Clone, Copy)]
struct Search {
    kinds: i64,
    range: i64,
    relations: i64,
    overlays: i64,
    known: i64,
    x: i64,
    y: i64,
    player: i64,
    unit: i64,
}
struct AiProfile(i64);
struct AiStack(Vec<i64>);
struct AiHome(i64);
struct WorkerRoad;
struct NavalSea(i64);

fn w16(st: &mut State, a: i64, v: i64) {
    st.write_le(a, v & 0xFFFF, 2);
}

/// `x` and `y` as two shorts.
fn shorts(x: i64, y: i64) -> [u8; 4] {
    let (x, y) = ((x as u16).to_le_bytes(), (y as u16).to_le_bytes());
    [x[0], x[1], y[0], y[1]]
}

fn dwords(words: &[i64]) -> Vec<u8> {
    le_words(words.iter().copied())
}

/// The n bytes at `a` as the state's last write of them leaves them.
pub fn read_bytes(st: &mut State, a: i64, n: usize) -> Vec<u8> {
    st.read_written(a, n).unwrap_or_else(|| panic!("the state writes no {n} bytes at {a:08x}")).to_vec()
}

fn read_u8(st: &mut State, a: i64) -> i64 {
    i64::from(read_bytes(st, a, 1)[0])
}

fn read_u16(st: &mut State, a: i64) -> i64 {
    let b = read_bytes(st, a, 2);
    i64::from(u16::from_le_bytes([b[0], b[1]]))
}

fn read_i16(st: &mut State, a: i64) -> i64 {
    let b = read_bytes(st, a, 2);
    i64::from(i16::from_le_bytes([b[0], b[1]]))
}

fn read_shorts(st: &mut State, a: i64) -> (i64, i64) {
    let b = read_bytes(st, a, 4);
    (i64::from(i16::from_le_bytes([b[0], b[1]])), i64::from(i16::from_le_bytes([b[2], b[3]])))
}

fn read_place(st: &mut State, a: i64) -> (i64, i64) {
    let b = read_bytes(st, a, 8);
    (i64::from(i32::from_le_bytes([b[0], b[1], b[2], b[3]])), i64::from(i32::from_le_bytes([b[4], b[5], b[6], b[7]])))
}

/// The network object of a network game's battles (civ3/net/battles.cpp, mp_fight), in the attack's world that the
/// entry's current_unit makes first (attack-unit): whether the step's battles have been fought (+0x3a) and the
/// animations play (+0x2169), which hold them off; the steps since the reset (+0x2060), by which a message goes out; the
/// buffer of battle tiles (+0x2164), a byte by pair of tiles as the last round left it, or none; and the list of waiting
/// attacks (+0x2190, a UnitIdList), of none to a few nodes: the world's unit first, whose attack unit_attack queues
/// (unit_move.cpp:557-565: its direction at +0x230, its readiness cleared) or another player's attack message's handler
/// (0x0047a440: its direction, readiness cleared), now and then another unit of the world, and a unit gone since (an id
/// whose slot is free). An attacker's opponent (+0x248) is none mostly, or another unit of the world that a battle's
/// message paired it with (fighter_begin_against, 0x004a49c0). The unit selected (current_unit) is mostly the
/// attacker, else none or another unit.
fn mp_fight_object(cx: &mut Cx, _edge: Option<usize>) -> R<i64> {
    const FOUGHT: i64 = 0x3A;
    const STEPS_SINCE_RESET: i64 = 0x2060;
    const BATTLE_TILES: i64 = 0x2164;
    const FIGHTING: i64 = 0x2168;
    const ANIMATING: i64 = 0x2169;
    const ATTACKS: i64 = 0x2190;
    const UNIT_DIRECTION: i64 = 0x230;
    const UNIT_READY: i64 = 0x258;
    let base = cx.places["mp_object"];
    let q = query(cx.ctx);
    let world = cx.ctx.world_map.as_ref().expect("an attack's map");
    let (tiles, width, height) = (world.tiles.len(), world.width, world.height);
    let fought = cx.rng.random() < 0.3;
    cx.st.write(base + FOUGHT, &[fought as u8]);
    let animating = cx.rng.random() < 0.1;
    cx.st.write(base + ANIMATING, &[animating as u8]);
    cx.st.write(base + FIGHTING, &[0]);
    let steps = cx.rng.choice(&[0, 1, 2, 3, 100]);
    cx.st.write32(base + STEPS_SINCE_RESET, steps);
    let buffer = if cx.rng.random() < 0.05 {
        0
    } else {
        let bytes: Vec<u8> = (0..tiles.max(1)).map(|_| cx.rng.choice(&[0u8, 0, 1])).collect();
        place(cx, &bytes)?
    };
    cx.st.write32(base + BATTLE_TILES, buffer);
    let others: Vec<i64> = q.ids.iter().filter(|(a, _)| *a != q.unit).map(|(_, id)| *id).collect();
    let own = q.ids.iter().find(|(a, _)| *a == q.unit).map(|(_, id)| *id).expect("the attacker's id");
    let gone = q.ids.iter().map(|(_, id)| *id).max().unwrap_or(0) + 1;
    let n = cx.rng.choice(&[0, 1, 1, 1, 2, 3]);
    let mut ids = Vec::new();
    for k in 0..n {
        let id = if k == 0 {
            own
        } else if !others.is_empty() && cx.rng.random() < 0.7 {
            cx.rng.choice(&others)
        } else {
            gone
        };
        if !ids.contains(&id) {
            ids.push(id);
        }
    }
    for (a, id) in &q.ids {
        if !ids.contains(id) {
            continue;
        }
        // Toward a tile of the map: unit_attack's target, which its callers' moves take on the map (neighbor_offset's 1 to 8,
        // map.cpp), where mp_fight's holders_toward fills the holders it reads (an off-map tile leaves them unset).
        let (ux, uy) = (read32(cx.st, a + uq::UNIT_X), read32(cx.st, a + uq::UNIT_Y));
        let on_map: Vec<i64> = (1..9)
            .filter(|d| {
                let (dx, dy) = [(1, -1), (2, 0), (1, 1), (0, 2), (-1, 1), (-2, 0), (-1, -1), (0, -2)][*d as usize - 1];
                let (x, y) = (ux + dx, uy + dy);
                x >= 0 && x < width && y >= 0 && y < height
            })
            .collect();
        let direction = if on_map.is_empty() { cx.rng.randrange(1, 9) } else { cx.rng.choice(&on_map) };
        cx.st.write32(a + UNIT_DIRECTION, direction);
        ranges::reached(cx.st, Where::Address(a + UNIT_DIRECTION), Placed("network-attack-direction"), 4);
        cx.st.write(a + UNIT_READY, &[(cx.rng.random() < 0.15) as u8]);
        let opponent = if others.is_empty() || cx.rng.random() < 0.6 { -1 } else { cx.rng.choice(&q.ids).1 };
        cx.st.write32(a + uq::UNIT_OPPONENT, opponent);
    }
    // The world's unit types' slaves (UnitType::enslave_results_in): none, as most PRTO records hold, which a won
    // battle's kill asks (unit_score_kill, 0x005bfa29).
    let r = unit_rules(cx.ctx);
    for t in 0..r.n {
        cx.st.write32(r.types + uq::TYPE_SIZE * t + 0xF4, -1);
    }
    // The nodes, whose vtable's slot 0 is their scalar deleting destructor.
    let vtable = place(cx, &le_words([entry(cx, "thiscall1")]))?;
    let mut nodes = Vec::new();
    for _ in &ids {
        nodes.push(place(cx, &[0u8; 0x10])?);
    }
    for (k, (node, id)) in nodes.iter().zip(&ids).enumerate() {
        let next = nodes.get(k + 1).copied().unwrap_or(0);
        let prev = if k == 0 { 0 } else { nodes[k - 1] };
        cx.st.write(*node, &le_words([vtable, *id, next, prev]));
    }
    let list_vtable = place(cx, &le_words([entry(cx, "thiscall1")]))?;
    cx.st.write(base + ATTACKS, &le_words([list_vtable, nodes.len() as i64, nodes.first().copied().unwrap_or(0), nodes.last().copied().unwrap_or(0)]));
    let current = match cx.rng.randrange_to(5) {
        0 => 0,
        1 if !others.is_empty() => cx.rng.choice(&q.ids).0,
        _ => q.unit,
    };
    cx.st.write32(cx.places["current_unit"], current);
    Ok(base)
}

/// The network object of a network game's queued animations and moves (civ3/net/battles.cpp, mp_play_animations), in
/// the attack's world that the entry's current_unit makes first: its waiting attacks' count (+0x2194), which decides
/// the main screen's tick and the animator's run; the steps since the reset (+0x2060); and the two queues
/// (animation_queue.h's Queues, from +0x2268) as the battles and the other players' messages leave them: none to a
/// few entries of each, whose times rise (queue_animation's and queue_move's order), of the world's units mostly and
/// now and then of one gone since; an animation's kind (Animation::Kind's 1 to 7 and 12, which fight_animations.cpp and
/// unit_finds.cpp queue), its player (-1 or the battle's), its action (-1 for none, or one of the cases 0 to 9 of
/// 0x0046c443's table) with its other unit's id or the place it names; a move from the unit's place toward a
/// neighbour. Every other entry is free: no unit (-1) and no time, as the queues' clears leave them (0x0046ca50,
/// 0x0046cc91).
///
/// An action 6's end (0x0046c8a4) reads the other unit from a local of the frame (esp+0x18) that the walk's look-ups
/// set: an action 3's play and end (0x0046c19a, 0x0046c1c3, 0x0046c651) and the action 6's own play (0x0046c274,
/// 0x0046c27a), which the City View, the advisors (0x0046c0f1, 0x0046c103) or a nuclear unit or cruise missile
/// (0x0046c115, 0x0046c126) skip. A look-up that finds no unit sets it to 0, and the end's read at 0x20 faults
/// (0x0046c8bf), which the rewrite keeps and a test cannot compare (a read fault of the original's is inconclusive):
/// in a queue with an action 6 every action 3's unit and action 6's other unit is one of the world's. Where no look-up
/// set it, the local holds what an earlier call left at that depth (the rewrite takes the entry's own other unit:
/// docs/re/departures.md, "An interception's other unit"): here one of the world's units, as an earlier walk's look-up
/// leaves it.
fn mp_animations_object(cx: &mut Cx, _edge: Option<usize>) -> R<i64> {
    const STEPS_SINCE_RESET: i64 = 0x2060;
    const ATTACK_COUNT: i64 = 0x2194;
    const Q: i64 = 0x2268;
    const N: usize = 0x2000;
    let base = cx.places["mp_object"];
    let q = query(cx.ctx);
    let ids: Vec<i64> = q.ids.iter().map(|(_, id)| *id).collect();
    let gone = ids.iter().copied().max().unwrap_or(0) + 1;
    // At most 3, past the game's first steps (3) or not: an action 0's end past them sends the unit's founding
    // (mp_send_build_city, called at 0x0046c470), whose message of 0x14c bytes carries bytes its sender never sets, which the
    // call log would record from the frames' fill (the sender's to account for, issue #237).
    cx.st.write32(base + STEPS_SINCE_RESET, cx.rng.choice(&[0, 2, 3]));
    cx.st.write32(base + ATTACK_COUNT, if cx.rng.random() < 0.7 { 0 } else { cx.rng.randrange(1, 4) });
    let pick_unit = |cx: &mut Cx| if cx.rng.random() < 0.9 { cx.rng.choice(&ids) } else { gone };
    // The local an action 6's end reads where no look-up of the call set it.
    let left = cx.rng.choice(&q.ids).0;
    cx.st.write32(ESP0 - ESP_SHIFT - 0x2BC, left);
    // One action 6 at most, after which no action 3 looks a unit up: whether a look-up set the local before the
    // end reads it is then whether one ran in the call at all, as the known difference's condition asks
    // (known/table.rs).
    let six = cx.rng.random() < 0.5;
    let mut six_queued = false;
    let positions: Vec<(i64, i64)> = q.ids.iter().map(|(a, _)| (read32(cx.st, a + uq::UNIT_X), read32(cx.st, a + uq::UNIT_Y))).collect();
    // The animations' arrays, by their offsets from +0x2268 (animation_queue.h).
    let mut unit = vec![-1i64; N];
    let mut time = vec![0i64; N];
    let (mut kind, mut player, mut action, mut by, mut facing, mut other) = (vec![0i64; N], vec![-1i64; N], vec![-1i64; N], vec![-1i64; N], vec![-1i64; N], vec![-1i64; N]);
    let (mut flag_b, mut byte_38268) = (vec![0u8; N], vec![0u8; N]);
    let n = cx.rng.choice(&[0, 1, 2, 3, 6]);
    let mut t = cx.rng.choice(&[1, 3, 1000]);
    for i in 0..n {
        let k = cx.rng.randrange_to(ids.len().max(1) as i64) as usize;
        unit[i] = if cx.rng.random() < 0.9 { ids.get(k).copied().unwrap_or(gone) } else { gone };
        let (x, y) = positions.get(k).copied().unwrap_or((0, 0));
        kind[i] = cx.rng.choice(&[1, 3, 6, 6, 7, 7, 12]);
        player[i] = if cx.rng.random() < 0.5 { -1 } else { cx.rng.randrange_to(9) };
        flag_b[i] = (cx.rng.random() < 0.2) as u8;
        action[i] = if six && !six_queued {
            cx.rng.choice(&[-1, 0, 1, 2, 3, 4, 5, 6, 6, 7, 8, 9])
        } else if six {
            cx.rng.choice(&[-1, 0, 1, 2, 4, 5, 7, 8, 9])
        } else {
            cx.rng.choice(&[-1, -1, 0, 1, 2, 3, 4, 5, 7, 8, 9])
        };
        let (b, f) = match action[i] {
            3 if six => (cx.rng.choice(&ids), cx.rng.randrange(1, 9)),
            2 | 3 => (pick_unit(cx), cx.rng.randrange(1, 9)),
            1 | 5 | 9 | 7 | 8 | 6 => (x + cx.rng.randrange(-1, 2), y + cx.rng.randrange(-1, 2)),
            _ => (-1, -1),
        };
        by[i] = b;
        facing[i] = f;
        other[i] = if six { cx.rng.choice(&ids) } else { pick_unit(cx) };
        six_queued |= action[i] == 6;
        byte_38268[i] = cx.rng.randrange_to(2) as u8;
        t += cx.rng.choice(&[0, 1, 5]);
        time[i] = t;
    }
    // The moves'.
    let mut move_unit = vec![-1i64; N];
    let mut move_time = vec![0i64; N];
    let (mut mx, mut my, mut step) = (vec![-1i64; N], vec![-1i64; N], vec![0i64; N]);
    let (mut follow, mut fast) = (vec![0u8; N], vec![0u8; N]);
    let n = cx.rng.choice(&[0, 1, 2, 4]);
    let mut t = cx.rng.choice(&[1, 2, 1000]);
    for i in 0..n {
        let k = cx.rng.randrange_to(ids.len().max(1) as i64) as usize;
        move_unit[i] = if cx.rng.random() < 0.9 { ids.get(k).copied().unwrap_or(gone) } else { gone };
        let (x, y) = positions.get(k).copied().unwrap_or((0, 0));
        mx[i] = x;
        my[i] = y;
        step[i] = cx.rng.randrange(1, 9);
        follow[i] = cx.rng.randrange(0, 9) as u8;
        fast[i] = (cx.rng.random() < 0.3) as u8;
        t += cx.rng.choice(&[0, 1, 5]);
        move_time[i] = t;
    }
    let write = |cx: &mut Cx, off: i64, words: &[i64]| cx.st.write(base + Q + off, &le_words(words.iter().copied()));
    write(cx, 0x2000, &unit);
    write(cx, 0xa000, &kind);
    write(cx, 0x12000, &player);
    write(cx, 0x1e000, &action);
    write(cx, 0x26000, &by);
    write(cx, 0x2e000, &facing);
    write(cx, 0x38000, &time);
    write(cx, 0x42000, &move_unit);
    write(cx, 0x4a000, &mx);
    write(cx, 0x52000, &my);
    write(cx, 0x5a000, &step);
    write(cx, 0x68000, &move_time);
    write(cx, 0x70004, &other);
    cx.st.write(base + Q, &vec![0u8; N]);
    cx.st.write(base + Q + 0x1a000, &vec![0u8; N]);
    cx.st.write(base + Q + 0x1c000, &flag_b);
    cx.st.write(base + Q + 0x36000, &byte_38268);
    cx.st.write(base + Q + 0x40000, &vec![0u8; N]);
    cx.st.write(base + Q + 0x62000, &follow);
    cx.st.write(base + Q + 0x64000, &fast);
    cx.st.write(base + Q + 0x66000, &vec![0u8; N]);
    cx.st.write(base + Q + 0x70000, &[(cx.rng.random() < 0.5) as u8, 0, 0, 0]);
    Ok(base)
}

fn entry(cx: &Cx, name: &str) -> i64 {
    cx.guests[name].entry()
}

fn query(ctx: &Ctx) -> Query {
    ctx.get::<Query>().expect("a world's query").clone()
}

fn unit_rules(ctx: &Ctx) -> UnitRules {
    *ctx.get::<UnitRules>().expect("a world's unit types")
}

fn city_query(ctx: &Ctx) -> CityQuery {
    ctx.get::<CityQuery>().expect("a world's cities").clone()
}

fn world_map(ctx: &Ctx) -> WorldMap {
    ctx.world_map.clone().expect("a world's map")
}

fn id_of(q: &Query, v: i64) -> i64 {
    q.ids.iter().find(|e| e.0 == v).expect("a unit of the world").1
}

fn all_units(q: &Query) -> Vec<i64> {
    let mut units = vec![q.unit];
    units.extend(&q.stack);
    units.extend(&q.near);
    units
}

/// The stack and the near units, or the unit without them.
/// A unit that starts a golden age (ability 0xf), whose AI's upgrade (unit_ai_upgrade) waits for its owner's golden
/// age unless its type's strategy bit 1 lets it: such types are the scenario's great leaders' (their PRTO records'
/// abilities, which the reader takes as they are), and the golden age's end is a turn once one has begun, else -1
/// (player.h's golden_age_end).
fn leader_upgrade(cx: &mut Cx, u: i64) {
    let r = unit_rules(cx.ctx);
    let t = r.types + uq::TYPE_SIZE * read32(cx.st, u + uq::UNIT_TYPE);
    if cx.rng.random() < 0.6 {
        let v = read32(cx.st, t + uq::TYPE_ABILITIES) | 1 << 0xf;
        cx.st.write32(t + uq::TYPE_ABILITIES, v);
    }
    if cx.rng.random() < 0.3 {
        let v = read32(cx.st, t + TYPE_STRATEGIES) | 1 << 1;
        cx.st.write32(t + TYPE_STRATEGIES, v);
    }
    let owner = read32(cx.st, u + uq::UNIT_OWNER);
    let end = if cx.rng.random() < 0.5 { -1 } else { cx.rng.randrange(20, 200) };
    cx.st.write32(cx.places["players"] + PLAYER_SIZE * owner + uq::PLAYER_GOLDEN_AGE_END, end);
}

/// A hut's unit types (player_hut_unit_type): some that the barbarians may build too, as the stock rules' early
/// types are (their PRTO records' available_to has bit 0), and the finder of the hut mostly in the first era, which
/// the types without a tech are of.
fn hut_types(cx: &mut Cx, owner: i64) {
    let r = unit_rules(cx.ctx);
    for t in 0..r.n {
        if cx.rng.random() < 0.6 {
            let at = r.types + uq::TYPE_SIZE * t + uq::TYPE_AVAILABLE_TO;
            let v = read32(cx.st, at) | 1;
            cx.st.write32(at, v);
        }
    }
    if cx.rng.random() < 0.7 {
        cx.st.write32(cx.places["players"] + PLAYER_SIZE * owner + PLAYER_ERA, 0);
    }
}

fn others_of(q: &Query) -> Vec<i64> {
    let mut units: Vec<i64> = q.stack.iter().chain(&q.near).copied().collect();
    if units.is_empty() {
        units.push(q.unit);
    }
    units
}

/// The map's continents: random bytes but each one's count of tiles, one of `counts`.
pub fn continent_records(rng: &mut Random, counts: &[i64]) -> Sparse {
    let mut data = Sparse::new(((CONTINENT_TILES + 4) * CONTINENTS) as usize);
    for k in 0..CONTINENTS {
        data.put_u32(((CONTINENT_TILES + 4) * k + CONTINENT_TILES) as usize, rng.choice(counts));
    }
    data
}

fn neighbours(x: i64, y: i64) -> Vec<(i64, i64)> {
    uq::NEIGHBOURS.iter().map(|(dx, dy)| (x + dx, y + dy)).collect()
}

fn on_map(m: &WorldMap, x: i64, y: i64) -> bool {
    0 <= x && x < m.width && 0 <= y && y < m.height
}

/// Whether the city is on the map and its tile (one of the map's few, which other places share) names
/// it, as the game's tiles do.
fn on_its_tile(st: &mut State, m: &WorldMap, city: i64) -> bool {
    let (x, y) = read_shorts(st, city + CITY_X);
    if !on_map(m, x, y) {
        return false;
    }
    let t = uq::tile_of(m, x, y);
    let b = read_bytes(st, t + 0x1A, 2);
    i64::from(i16::from_le_bytes([b[0], b[1]])) == read32(st, city + CITY_ID)
}

/// The unit's tile's and its neighbours' buildings, camps, huts and city areas, as the game has them: a
/// building's id with its kind's bit, the tile's owner of it its territory now and then.
fn tiles(cx: &mut Cx, ux: i64, uy: i64) {
    let (m, cities) = (world_map(cx.ctx), city_query(cx.ctx));
    let (rng, st) = (&mut *cx.rng, &mut *cx.st);
    let mut around = vec![(ux, uy)];
    around.extend(neighbours(ux, uy));
    for (x, y) in around {
        if !on_map(&m, x, y) {
            continue;
        }
        let t = uq::tile_of(&m, x, y);
        let mut flags = read32(st, t + TILE_OVERLAYS) & !(HUT | CAMP | AIRFIELD | RADAR | OUTPOST);
        for (bit, share) in [(HUT, 0.15), (CAMP, 0.15), (AIRFIELD, 0.15), (RADAR, 0.1), (OUTPOST, 0.1)] {
            if rng.random() < share {
                flags |= bit;
            }
        }
        st.write32(t + TILE_OVERLAYS, flags);
        let building = rng.randrange_to(COLONIES);
        w16(st, t + TILE_BUILDING, rng.choice(&[-1, -1, building]));
        // A camp's tribe one of the barbarians'.
        let tribe = if rng.random() < 0.9 { rng.randrange_to(TRIBES as i64) } else { -1 };
        w16(st, t + TILE_TRIBE, tribe);
    }
    // Mostly no resource, as most tiles have none: a hut's gold redraws its outcome on a tile with one,
    // which with the world's few kinds at hand may never end. A resource, a city area and an owner are ones
    // the world has: its goods, the cities its list has, a player.
    let listed = if cities.listed.is_empty() { vec![-1] } else { cities.listed.clone() };
    for t in m.pool.iter().chain([&m.dummy]) {
        let resource = if rng.random() < 0.95 || cities.goods == 0 { M32 } else { rng.randrange_to(cities.goods.min(4)) };
        st.write32(t + TILE_RESOURCE, resource);
        let area = rng.choice(&listed);
        w16(st, t + TILE_AREA, rng.choice(&[-1, -1, area]));
        st.write(t + TILE_TERRITORY, &[rng.randrange_to(PLAYERS) as u8]);
    }
}

/// The colonies', airbases', radar towers' and outposts' lists, of objects at the unit's place or around
/// it, mostly, owned mostly by the world's players; their tiles name them and have their bits.
fn buildings(cx: &mut Cx, ux: i64, uy: i64) -> R<()> {
    let m = world_map(cx.ctx);
    let mut all = Vec::new();
    let mut around = vec![(ux, uy)];
    around.extend(neighbours(ux, uy));
    for (name, flag) in BUILDING_BITS {
        let Some(list) = cx.places.get(name).copied() else {
            continue;
        };
        let (mut items, mut objects) = (Vec::new(), Vec::new());
        for k in 0..COLONIES {
            let mut obj = Sparse::new(BUILDING_SIZE);
            let (x, y) = if cx.rng.random() < 0.8 {
                cx.rng.choice(&around)
            } else {
                let x = cx.rng.randrange_to(m.width);
                (x, cx.rng.randrange_to(m.height))
            };
            obj.put_u32(BUILDING_ID, k);
            obj.put_le(BUILDING_X as usize, x & 0xFFFF, 2);
            obj.put_le(BUILDING_X as usize + 2, 0, 2);
            obj.put_le(BUILDING_Y as usize, y & 0xFFFF, 2);
            // Now and then another of the game's 32 players: a tile keeps a byte per player from 0xae
            // (airfield_remove's), past which an owner of 32 or more would write.
            let owner = if cx.rng.random() < 0.9 { cx.rng.randrange_to(PLAYERS) } else { cx.rng.randrange_to(32) };
            obj.put(BUILDING_OWNER as usize, &[owner as u8]);
            obj.put(0x30, &[if cx.rng.random() < 0.7 { 0 } else { 1 }]);
            let a = place_sparse(cx, &obj)?;
            objects.push(a);
            items.push(if cx.rng.random() < 0.05 { 0 } else { a + ITEM });
            if on_map(&m, x, y) && cx.rng.random() < 0.7 {
                let t = uq::tile_of(&m, x, y);
                w16(cx.st, t + TILE_BUILDING, k);
                if flag != 0 {
                    let v = read32(cx.st, t + TILE_OVERLAYS) | flag;
                    cx.st.write32(t + TILE_OVERLAYS, v);
                }
            }
        }
        list_of(cx, list, &items)?;
        // The players' and the game's counts of them, which the makers and the removals keep: those of the
        // list's objects. The sessions built a few at most, but nothing caps them.
        let mut owners = Vec::new();
        for (a, i) in objects.iter().zip(&items) {
            if *i != 0 {
                owners.push(read_u8(cx.st, a + BUILDING_OWNER));
            }
        }
        let (_, player_off, game_off) = *territory::BUILDING_COUNTS.iter().find(|b| b.0 == name).expect("the list's counts");
        let players = cx.places["players"];
        for p in 0..32 {
            let at = players + PLAYER_SIZE * p + player_off;
            cx.st.write32(at, owners.iter().filter(|o| **o == p).count() as i64);
            ranges::reached(cx.st, Where::Address(at), BUILT, 4);
        }
        if let Some(game) = cx.places.get("game").copied() {
            cx.st.write32(game + game_off, owners.len() as i64);
            ranges::reached(cx.st, Where::Address(game + game_off), BUILT, 4);
        }
        all.push((name, objects));
    }
    cx.ctx.set(Buildings(all));
    Ok(())
}

/// A player with cities has a capital, a city of its own in the list (the game moves the palace where it
/// loses its capital, and a new player's first city is its capital: city_capture.cpp's choose_capital): where the
/// world gave it none, an empty slot or another's city, its first city in the list, or none and no cities where the
/// list has none of its. Every moves' world's (settle_capitals_hook), after the worlds, which a unit's spawn at its
/// capital (unit_finds.cpp's spawn_at_capital) and the AI's moves look up unchecked.
fn settle_capitals(cx: &mut Cx) {
    let city_list = cx.places["city_list"];
    let players = cx.places["players"];
    let (Some(list_slots), Some(last)) = (cx.st.read_word32(city_list + 4), cx.st.read_word32(city_list + 0x10)) else { return };
    let mut mem = Memory::default();
    mem.sync(cx.st);
    let n = if list_slots != 0 && last < 0x80000000 { last + 1 } else { 0 };
    let items: Vec<(i64, i64)> = (0..n).map(|i| (i, cx.st.read_word32(list_slots + 8 * i + 4).unwrap_or(0))).collect();
    let capital_global = cx.places.get("players_capital").copied();
    let count_global = cx.places.get("players_city_count").copied();
    // Every player's: the worlds give cities to players past their first.
    for k in 0..32 {
        let off = PLAYER_SIZE * k;
        // The original reads them at their named globals where the test has them.
        let count_at = count_global.map_or(players + off + PLAYER_CITY_COUNT, |g| g + off);
        if cx.st.read_word32(count_at).unwrap_or(0) == 0 {
            continue;
        }
        let listed: Vec<i64> = items
            .iter()
            .filter(|(_, item)| {
                *item != 0
                    && match mem.read(cx.st, item - 0x1C + 0x28, 1) {
                        Some(b) => i64::from(b[0]) == k,
                        None => true,
                    }
            })
            .map(|(i, _)| *i)
            .collect();
        let capital = cx.st.read_word32(capital_global.map_or(players + off + 0x2C, |g| g + off));
        if capital.is_some_and(|c| listed.contains(&c)) {
            continue;
        }
        let new = listed.first().copied().unwrap_or(M32);
        cx.st.write32(players + off + 0x2C, new);
        if let Some(g) = capital_global {
            cx.st.write32(g + off, new);
        }
        if listed.is_empty() {
            cx.st.write32(players + off + PLAYER_CITY_COUNT, 0);
            if let Some(g) = count_global {
                cx.st.write32(g + off, 0);
            }
        }
    }
}

/// A taker of no cities whose race a flag is of: the original crashes there, as the units of the city's owner go home
/// before the taker's first city becomes its capital (city_capture.cpp's do_capture_city), and a flag of its race that
/// comes home (unit_move.cpp's flag_home, unit_life.cpp's despawn of a flag, unit_finds.cpp's capture_units) has its
/// unit made at the capital it has none of yet (unit_finds.cpp's spawn_at_capital). A founder of no cities is alike: its
/// count rises as the city is made, and the set-up's borders bounce the units in them before its first city becomes its
/// capital (city_founding.cpp's create_city and set_up, territory.cpp's bounce of trespassers). The world's flags are
/// of no player's race then (none): the state is one the game crashes in rather than goes on from, which the tester
/// cannot compare.
fn flags_of_takers_without_cities(cx: &mut Cx) {
    // The capture's taker, or where a test copies a taking or a founding a moving unit's owner, who takes a city it
    // moves into or founds one.
    let takes = [civ3_gen_stubs::marks::unit_move::TAKE_COPY, civ3_gen_stubs::marks::unit_move::FOUNDING_COPY];
    let taker = match cx.ctx.get::<Capture>() {
        Some(c) => c.taker,
        None if takes.iter().any(|g| cx.guests.contains_key(*g)) => match cx.ctx.get::<Query>() {
            Some(q) => q.owner,
            None => return,
        },
        None => return,
    };
    let players = cx.places["players"];
    let count_at = cx.places.get("players_city_count").map_or(players + PLAYER_SIZE * taker + PLAYER_CITY_COUNT, |g| g + PLAYER_SIZE * taker);
    let Some(race_at) = cx.places.get("players_race").copied() else { return };
    if cx.st.read_word32(count_at).unwrap_or(0) != 0 {
        return;
    }
    let Some(race) = cx.st.read_word32(race_at + PLAYER_SIZE * taker) else { return };
    for u in civ3_gen_units::finds::list_items(cx, "unit_list") {
        let flag = cx.st.read_written(u + UNIT_CAPTIVE_RACE, 1).map(|b| i64::from(b[0] as i8));
        if flag == Some(race) {
            cx.st.write(u + UNIT_CAPTIVE_TYPE, &[0xFF, 0xFF, 0xFF]);
        }
    }
}

/// The cities' citizens where a test copies a city's stop of a citizen working a tile (STOP_WORKING_COPY), which walks
/// them, and a world gave a city none (a move onto a tile of an enemy city's area, unit_move.cpp's move, and a new
/// city on a tile another works, city_founding.cpp, stop it): a city has its size of them (city_turn's citizens), as
/// the game keeps them.
fn move_citizens(ph: &mut Phase) -> GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::STOP_WORKING_COPY) {
        return Ok(());
    }
    let Some(&list) = cx.places.get("city_list") else { return Ok(()) };
    let (Some(slots), Some(last)) = (cx.st.read_word32(list + 4), cx.st.read_word32(list + 0x10)) else { return Ok(()) };
    // Within the slots' own room (finds::list_items).
    let room = civ3_gen_units::finds::slot_room(cx, slots);
    for i in 0..=(last as i32 as i64).min(room - 1) {
        let Some(item) = cx.st.read_word32(slots + 8 * i + 4).filter(|v| *v != 0) else { continue };
        let city = item - ITEM;
        let at = city + ct::CITY_CITIZENS;
        let own = cx.lay.used().iter().any(|(lo, hi)| *lo <= city && at + 0x18 <= *hi);
        if !own || cx.st.contains_write(at + 4) || cx.st.read_word32(city + CITY_ID).is_none() {
            continue;
        }
        let most = cx.st.read_word32(city + CITY_SIZE).filter(|n| *n > 0).unwrap_or(4).min(16);
        let data = ct::citizens(cx, most, city)?;
        cx.st.write(at, &data);
        cx.st.write32(city + CITY_SIZE, (ct::last_citizen(&data) + 1).max(1));
    }
    Ok(())
}

/// The game's popup form (get_popup_form's stub gives it: marks::city_turn::POPUP_FORM) where a test copies a unit's
/// move or a building's addition or removal and no world made one: a game has it from its start, a move onto a colony
/// of the screen player's tells of it there (unit_move.cpp's move, its text slot's callback,
/// marks::unit_move::MOVE_GUESTS), and the building's asks for it at its start (city_production.cpp's
/// add_or_remove_improvement, IMPROVEMENT_GUESTS).
fn move_popup(ph: &mut Phase) -> GenResult {
    use civ3_gen_stubs::marks::unit_move::{IMPROVEMENT_COPY, MOVE_COPY};
    let cx = &mut *ph.cx;
    if !(cx.guests.contains_key(MOVE_COPY) || cx.guests.contains_key(IMPROVEMENT_COPY)) || cx.st.contains_write(POPUP_FORM) {
        return Ok(());
    }
    let mut words: Vec<i64> = (0..ct::POPUP_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    words[(ct::POPUP_TEXT / 4) as usize] = entry(cx, "thiscall6");
    let vtable = place(cx, &le_words(words))?;
    let mut popup = Sparse::new(ct::POPUP_SHOWN as usize);
    popup.put_u32(0, vtable);
    let at = place_sparse(cx, &popup)?;
    cx.st.write32(POPUP_FORM, at);
    Ok(())
}

/// An explorer's port as the city list has it after the worlds (found()'s list, which the world's query of cities
/// came before): a ship on a tile whose city the list holds explores from the city's largest sea, which the stub
/// answers one below the landmasses' count (marks::sea), as the ship's world above does for the cities it listed.
fn explore_port(ph: &mut Phase) -> GenResult {
    let cx = &mut *ph.cx;
    if !EXPLORE_TESTS.contains(&cx.ctx.function.as_str()) || cx.st.read_word32(sea::SEA_MARK) == Some(sea::SEA_MAGIC) {
        return Ok(());
    }
    let (Some(q), Some(m), Some(&list)) = (cx.ctx.get::<Query>().cloned(), cx.ctx.world_map.clone(), cx.places.get("city_list")) else {
        return Ok(());
    };
    let (ux, uy) = (read32(cx.st, q.unit + uq::UNIT_X) as i32 as i64, read32(cx.st, q.unit + uq::UNIT_Y) as i32 as i64);
    if !on_map(&m, ux, uy) {
        return Ok(());
    }
    let r = unit_rules(cx.ctx);
    let kind = read32(cx.st, q.unit + uq::UNIT_TYPE);
    if read32(cx.st, r.types + uq::TYPE_SIZE * kind + uq::TYPE_UNIT_CLASS) != uq::SEA {
        return Ok(());
    }
    let id = read_i16(cx.st, uq::tile_of(&m, ux, uy) + uq::TILE_CITY);
    let (Some(slots), Some(last)) = (cx.st.read_word32(list + 4), cx.st.read_word32(list + 0x10)) else { return Ok(()) };
    let room = civ3_gen_units::finds::slot_room(cx, slots);
    if id < 0 || id > (last as i32 as i64) || id >= room || cx.st.read_word32(slots + 8 * id + 4).is_none_or(|v| v == 0) {
        return Ok(());
    }
    cx.st.write32(sea::SEA_MARK, sea::SEA_MAGIC);
    cx.st.write32(sea::SEA_COUNT, LANDMASSES);
    Ok(())
}

/// A player's answers to the taking of a city, where a test copies one (TAKE_COPY): whether it keeps a city that comes
/// over to it and whether it razes one it takes (its vtable's accepts_converted_city and razes_captured_city,
/// city_capture.cpp's capture_city), the queue's (marks::unit_move::TAKE_GUESTS), as the capture's world has them, in
/// each vtable the world's players have; and the civilizations' adjective and noun, which the taking's texts name
/// (lose_spaceship, the capture's popups), texts of their records as a name getter gives one; and the AI's methods of
/// the cities that it calls (city_capture.cpp's do_capture_city: the city's best defender, a unit type or none, its
/// citizens put to work and its production chosen), answers of the queue. A slot that holds a guest of the test's
/// keeps it.
/// Each vtable of the objects at `objects`, its `slots` the guests named where a world left no guest there; one that a
/// world placed shorter than the slots (a has_trait's alone) anew, with what it held, its objects pointing to it.
fn answer_slots(cx: &mut Cx, objects: Vec<i64>, slots: &[(i64, &str)]) -> R<()> {
    let guests: std::collections::HashSet<i64> = cx.guests.values().map(|g| g.entry()).collect();
    let pointers: Vec<(i64, i64)> = objects.into_iter().filter_map(|o| cx.st.read_word32(o).map(|v| (o, v))).collect();
    let mut vtables: Vec<i64> = pointers.iter().map(|p| p.1).collect();
    vtables.sort_unstable();
    vtables.dedup();
    let words = (slots.iter().map(|s| s.0).max().unwrap_or(0) + 4) / 4;
    for v in vtables {
        let Some(&(lo, hi)) = cx.lay.used().iter().find(|(lo, hi)| *lo <= v && v < *hi) else { continue };
        let table = if v + 4 * words <= hi {
            v
        } else {
            // Only the words its own placement holds: past it are other objects'.
            let kept: Vec<i64> =
                (0..words).map(|w| if v + 4 * w + 4 <= hi && lo <= v { cx.st.read_word32(v + 4 * w) } else { None }.unwrap_or_else(|| cx.rng.getrandbits(32))).collect();
            let a = place(cx, &le_words(kept))?;
            for (o, _) in pointers.iter().filter(|p| p.1 == v) {
                cx.st.write32(*o, a);
            }
            a
        };
        for (slot, name) in slots {
            if cx.st.read_word32(table + slot).is_none_or(|w| !guests.contains(&w)) {
                let e = entry(cx, name);
                cx.st.write32(table + slot, e);
            }
        }
    }
    Ok(())
}

/// The civilizations' records: as many as the scenario's count and the players' races, which name them, that the
/// array's placement holds (past it are other objects').
fn civ_records(cx: &mut Cx) -> Vec<i64> {
    let Some(civs) = cx.places.get("scenario_civilizations").and_then(|a| cx.st.read_word32(*a)) else { return Vec::new() };
    let players = cx.places["players"];
    let count = cx.places.get("scenario_civilization_count").and_then(|a| cx.st.read_word32(*a)).map_or(0, |v| v as i32 as i64);
    let races = (0..32).filter_map(|k| cx.st.read_word32(players + PLAYER_SIZE * k + CAPTURE_RACE.0)).map(|r| r as i32 as i64 + 1).max();
    let n = count.max(races.unwrap_or(0)).max(uq::CIVS).min(0x40);
    let end = cx.lay.used().iter().find(|(lo, hi)| *lo <= civs && civs < *hi).map_or(civs, |s| s.1);
    (0..n).map(|k| civs + CIV_SIZE * k).filter(|r| r + CIV_SIZE <= end).collect()
}

/// The units that others hold their holders' owners', where a test copies a unit's despawn (DESPAWN_COPY), whose
/// passengers go down with it (unit_life.cpp's despawn), each loss of which can end its owner
/// (player_check_elimination): a unit boards only its owner's transports and armies (unit_moves.cpp's
/// select_transport, unit_air.cpp's rebase, ai_fleet.cpp's carriers). Along chains of holders, which the unit world
/// keeps without loops; the query's unit keeps its owner, which the world chose for it (a founder is never the
/// barbarians', unit_queries.rs), and its holders take it.
fn held_units(ph: &mut Phase) -> GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::DESPAWN_COPY) {
        return Ok(());
    }
    let units = civ3_gen_units::finds::list_items(cx, "unit_list");
    let id_of = |cx: &mut Cx, u: i64| cx.st.read_word32(u + uq::UNIT_ID).map(|v| v as i32 as i64);
    let held_by = |cx: &mut Cx, u: i64| cx.st.read_word32(u + uq::UNIT_CONTAINER).map(|v| v as i32 as i64);
    if let Some(q) = cx.ctx.get::<Query>().map(|q| (q.unit, q.owner))
        && units.contains(&q.0)
    {
        let (mut at, mut seen) = (q.0, vec![q.0]);
        while let Some(c) = held_by(cx, at).filter(|c| *c != -1) {
            let Some(&holder) = units.iter().find(|u| id_of(cx, **u) == Some(c)) else { break };
            if seen.contains(&holder) {
                break;
            }
            seen.push(holder);
            cx.st.write32(holder + uq::UNIT_OWNER, q.1);
            at = holder;
        }
    }
    // The holders that no listed unit holds first, then what each holds.
    let ids: Vec<Option<i64>> = units.iter().map(|u| id_of(cx, *u)).collect();
    let mut todo = Vec::new();
    for &u in &units {
        if held_by(cx, u).is_none_or(|c| c == -1 || !ids.contains(&Some(c))) {
            todo.push(u);
        }
    }
    let mut done = Vec::new();
    while let Some(holder) = todo.pop() {
        if done.contains(&holder) {
            continue;
        }
        done.push(holder);
        let Some(id) = id_of(cx, holder) else { continue };
        let owner = cx.st.read_word32(holder + uq::UNIT_OWNER);
        for &u in &units {
            if u == holder || held_by(cx, u) != Some(id) {
                continue;
            }
            if let Some(owner) = owner
                && cx.st.read_word32(u + uq::UNIT_OWNER) != Some(owner)
            {
                cx.st.write32(u + uq::UNIT_OWNER, owner);
            }
            todo.push(u);
        }
    }
    Ok(())
}

/// No goody hut on a tile that a unit (but the mover) or a city stands on, where a test copies a city's founding (FOUNDING_COPY): a
/// unit that enters a hut's tile takes it (unit_move.cpp's move, player_take_goody_hut), and a founding clears its
/// tile's (city_founding.cpp's create_city); a hut that a founding's borders give a city on its own tile would found
/// another there (unit_finds.cpp's hut_outcome, a city: player_create_city answers none on a city's tile, which a
/// network game's message reads, 0x0055ba86).
fn no_hut_under_units(ph: &mut Phase) -> GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::FOUNDING_COPY) {
        return Ok(());
    }
    let Some(m) = cx.ctx.world_map.clone() else { return Ok(()) };
    // But the moving unit's, whose move takes the hut there (its taking, which the tests start from).
    let mover = cx.ctx.get::<Query>().map(|q| q.unit);
    let mut places = Vec::new();
    for u in civ3_gen_units::finds::list_items(cx, "unit_list") {
        if Some(u) == mover {
            continue;
        }
        if let (Some(x), Some(y)) = (cx.st.read_word32(u + uq::UNIT_X), cx.st.read_word32(u + uq::UNIT_Y)) {
            places.push((x as i32 as i64, y as i32 as i64));
        }
    }
    for c in civ3_gen_units::finds::list_items(cx, "city_list") {
        if let Some(at) = cx.st.read_written(c + CITY_X, 4) {
            places.push((i64::from(i16::from_le_bytes([at[0], at[1]])), i64::from(i16::from_le_bytes([at[2], at[3]]))));
        }
    }
    for (x, y) in places {
        if !on_map(&m, x, y) {
            continue;
        }
        let t = uq::tile_of(&m, x, y) + TILE_OVERLAYS;
        if let Some(v) = cx.st.read_word32(t).filter(|v| v & HUT != 0) {
            cx.st.write32(t, v & !HUT);
        }
    }
    // And a tile that holds a city, listed or not (its city's id, the tile's get_city: +0x1a).
    const TILE_CITY: i64 = 0x1A;
    for t in m.pool.iter().copied() {
        let city = cx.st.read_written(t + TILE_CITY, 2).map(|b| i16::from_le_bytes([b[0], b[1]]));
        if city.is_some_and(|c| c != -1)
            && let Some(v) = cx.st.read_word32(t + TILE_OVERLAYS).filter(|v| v & HUT != 0)
        {
            cx.st.write32(t + TILE_OVERLAYS, v & !HUT);
        }
    }
    Ok(())
}

/// The game's crash in a goody hut's outcome (player_hut_outcome's crash test, move-hut-alone): the barbarians alone in
/// the game, its taker out of it, as at the end of the last player in it, whose cities' razing recomputes the borders
/// (player_end.cpp's check_elimination, city_raze.cpp) and gives the player out a hut on a tile of its cities left
/// (territory.cpp's give_tile); a settler's outcome, whose test of the taker's settlers in production and at work
/// (their AI strategy 13's counts, none) goes on to the division of the game's cities by the other players in the
/// game, none (unit_finds.cpp's cities_each, 0x0055bc20).
fn hut_alone(ph: &mut Phase) -> GenResult {
    const PLAYER_UNITS_BY_STRATEGY: i64 = 0x108;
    const PLAYER_UNITS_IN_PRODUCTION: i64 = 0x148;
    const SETTLER_STRATEGY: i64 = 13;
    let cx = &mut *ph.cx;
    if cx.ctx.get::<HutAlone>().is_none() {
        return Ok(());
    }
    let game = cx.places["game"];
    cx.st.write32(game + GAME_PLAYERS, 1);
    // Every player's, as the taker (move-owner) is any of them.
    for k in 0..32 {
        let at = cx.places["players"] + PLAYER_SIZE * k;
        for off in [PLAYER_UNITS_BY_STRATEGY, PLAYER_UNITS_IN_PRODUCTION] {
            cx.st.write_le(at + off + 2 * SETTLER_STRATEGY, 0, 2);
        }
    }
    Ok(())
}

/// A capture's game of kings (the game's flags 0x1800) only where each player in the game but the barbarians holds a
/// king (ability 0x1d), as such a game places them at its start (game_start.cpp); else none of kings. A player of
/// none in it leaves the game at its first loss (player_end.cpp:144-145), and a capture whose losses end every
/// player that way leaves the barbarians alone in the game, where a goody hut that the borders' recompute gives a
/// razed city's owner divides the game's cities by none (player_hut_outcome, 0x0055ba17): a crash of the game's,
/// which player_hut_outcome's crash test holds, not a capture's.
fn capture_kings(ph: &mut Phase) -> GenResult {
    let cx = &mut *ph.cx;
    if cx.ctx.get::<Capture>().is_none() {
        return Ok(());
    }
    let flags_at = cx.places["game"] + unit_commands::GAME_FLAGS;
    let Some(flags) = cx.st.read_word32(flags_at) else { return Ok(()) };
    if flags & KING_GAMES == 0 {
        return Ok(());
    }
    let Some(types) = cx.places.get("scenario_unit_types").and_then(|g| cx.st.read_word32(*g)) else { return Ok(()) };
    let bits = cx.st.read_word32(cx.places["game"] + GAME_PLAYERS).unwrap_or(0);
    let mut kings = 1i64;
    for u in civ3_gen_units::finds::list_items(cx, "unit_list") {
        let (Some(owner), Some(t)) = (cx.st.read_word32(u + uq::UNIT_OWNER), cx.st.read_word32(u + uq::UNIT_TYPE)) else {
            continue;
        };
        let abilities = cx.st.read_word32(types + uq::TYPE_SIZE * (t as i32 as i64) + uq::TYPE_ABILITIES).unwrap_or(0);
        if abilities >> KING & 1 != 0 && (0..32).contains(&owner) {
            kings |= 1 << owner;
        }
    }
    if bits & !kings & 0xFFFF_FFFF != 0 {
        cx.st.write32(flags_at, flags & !KING_GAMES);
    }
    Ok(())
}

/// The civilizations' adjective and noun, texts of their records as a name getter gives one (as take_answers' are),
/// which a razed capital's loss of its owner's spaceship names (player_lose_spaceship's popup), where a test copies a
/// city's razing (RAZE_COPY).
fn raze_answers(ph: &mut Phase) -> GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::RAZE_COPY) {
        return Ok(());
    }
    let records = civ_records(cx);
    answer_slots(cx, records, &[(CIV_ADJECTIVE_SLOT as i64, "getter"), (CIV_NOUN_SLOT as i64, "getter")])
}

/// The cities' citizens put to work again after a removal of theirs (city_raze.cpp's remove_population, the city's
/// slot 0x38), or after a new city's tiles change (tile_set_flags, which a founding's set-up calls), the queue's answer
/// as the capture's (take_answers), where a test copies the removal or the founding (POPULATION_COPY, FOUNDING_COPY):
/// in each city's vtable, and a vtable of its own for a city that a world gave none, as every city has one.
fn population_answers(ph: &mut Phase) -> GenResult {
    use civ3_gen_stubs::marks::unit_move::{FOUNDING_COPY, POPULATION_COPY};
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(POPULATION_COPY) && !cx.guests.contains_key(FOUNDING_COPY) {
        return Ok(());
    }
    let mut cities = civ3_gen_units::finds::list_items(cx, "city_list");
    if let Some(q) = cx.ctx.get::<CityQuery>() {
        let more: Vec<i64> = q.cities.iter().copied().filter(|c| !cities.contains(c)).collect();
        cities.extend(more);
    }
    for &city in &cities {
        if !cx.st.contains_write(city) {
            let words: Vec<i64> = (0..CITY_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
            let vtable = place(cx, &le_words(words))?;
            cx.st.write32(city, vtable);
        }
    }
    answer_slots(cx, cities, &[(CITY_ASSIGN_SLOT, "thiscall1")])
}

/// The methods of a new city that a founding makes (create_city at an id: the game's city_vtable, 0x0066dc78, which
/// city_construct gives the others too), where a test copies a founding (FOUNDING_COPY, FOUNDING_GUESTS): those its
/// set-up calls (city_founding.cpp's set_up: its citizens' work, the AI's first units' types, best_defender and
/// best_attacker, and its production), and those its owner's turn calls of every city (the upkeep's sales of replaced
/// buildings and its management, city_upkeep.cpp, the AI's rush and production, ai_production.cpp), as guests of the
/// moves' cities (ct::CITY_METHODS, CITY_AI_SLOTS): the image's are the game's code, which a test cannot run.
fn founding_world(ph: &mut Phase) -> GenResult {
    use civ3_gen_stubs::marks::unit_move::FOUNDING_COPY;
    const TURN_SLOTS: [(i64, &str); 3] = [(0x14, "thiscall0"), (0x18, "thiscall0"), (0x4C, "thiscall0")];
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(FOUNDING_COPY) {
        return Ok(());
    }
    if let Some(&vtable) = cx.places.get("city_vtable") {
        for (slot, guest) in ct::CITY_METHODS.iter().chain(&CITY_AI_SLOTS).chain(&TURN_SLOTS) {
            let e = entry(cx, guest);
            cx.st.write32(vtable + slot, e);
        }
    }
    Ok(())
}

/// What a tech's unlock reads that no world made, where a test copies one (UNLOCK_COPY), as a game has it: the
/// civilizations' free techs that a new era asks (player_techs.cpp's enter_new_era, their vtable's get_free_tech,
/// the queue's); the worker jobs, whose road's tech the unlock asks of each city's tile (after_new_tech), the stock
/// rules' TFRM records, and the resources a world counted, its GOOD records, their techs the world's; the techs'
/// prerequisites the world's records and without a cycle, as the editor keeps them, which the era's test of each
/// tech's reach walks (player_tech_reachable, which a cycle would never end); each player's count of the techs
/// it knows (tech_count), which the unlock counts on; and its count of flag units, which a flag's spawn at its capital
/// counts on (unit_finds.cpp's spawn_at_capital), the list's of its; who knows each tech, the players' custom leaders'
/// The stock rules' governments' records as the reader leaves them: the class's vtable (the world's, else the game's
/// 0x00665454), their techs the world's (one of its TECH records or none, as the editor offers them), and each its
/// relations toward every record (biq's GOVT reader), of small modifiers (the editor's range); and every player's
/// government one of them.
fn stock_governments(cx: &mut Cx) -> GenResult {
    const GOVERNMENT_TECH: usize = 0x1B8;
    const GOVERNMENT_RELATIONS: usize = 0x19C;
    const GOVERNMENT_RELATION_COUNT: usize = 0x1B0;
    const GOVERNMENT_VTABLE: i64 = 0x00665454;
    let techs = cx.places.get("scenario_tech_count").and_then(|a| cx.st.read_word32(*a)).map_or(0, |v| v as i32 as i64);
    let of_world = |t: i64| if t < 0 || techs <= 0 { M32 } else { t % techs };
    let records: Vec<Vec<u8>> = real_biq::first_file_records("GOVT").iter().filter_map(|body| real_biq::government(body).map(|m| m.0)).collect();
    let n = records.len() as i64;
    let vtable = cx.places.get("government_vtable").copied().unwrap_or(GOVERNMENT_VTABLE);
    let mut bytes: Vec<u8> = records.iter().flatten().copied().collect();
    for k in 0..records.len() {
        let base = GOVERNMENT_SIZE as usize * k;
        bytes[base..base + 4].copy_from_slice(&(vtable as i32).to_le_bytes());
        let at = base + GOVERNMENT_TECH;
        let t = i32::from_le_bytes([bytes[at], bytes[at + 1], bytes[at + 2], bytes[at + 3]]) as i64;
        bytes[at..at + 4].copy_from_slice(&(of_world(t) as i32).to_le_bytes());
        let rows: Vec<i64> = (0..n).flat_map(|_| [0, 0, cx.rng.choice(&[-10, -5, 0, 0, 5])]).collect();
        let rows = place(cx, &le_words(rows))?;
        bytes[base + GOVERNMENT_RELATIONS..][..4].copy_from_slice(&(rows as i32).to_le_bytes());
        bytes[base + GOVERNMENT_RELATION_COUNT..][..4].copy_from_slice(&(n as i32).to_le_bytes());
    }
    let a = place(cx, &bytes)?;
    uq::scenario_array(cx, "governments", a, n);
    let government_global = cx.places.get(CAPTURE_GOVERNMENT.1).copied();
    for k in 0..32 {
        let at = cx.places["players"] + PLAYER_SIZE * k + CAPTURE_GOVERNMENT.0;
        if let Some(g) = cx.st.read_word32(at).map(|v| v as i32 as i64).filter(|g| n > 0 && !(0..n).contains(g)) {
            let v = g.rem_euclid(n);
            cx.st.write32(at, v);
            if let Some(global) = government_global {
                cx.st.write32(global + PLAYER_SIZE * k, v);
            }
        }
    }
    Ok(())
}

/// The governments' records of a world whose players have governments but that placed no GOVT records, the stock
/// rules' (stock_governments): every game's scenario has them, and a player's government indexes them (the disorder
/// report's title, main_screen_disorder_report's GOVT pairs at 0x1b4, reads its own). With a generator of its own, so
/// that the rest of the world stays as it was; none in a world whose regions have no room left for them, which keeps
/// what the fill gives there (the fill check finds a test that a read of them would decide).
fn government_records(ph: &mut Phase) -> GenResult {
    let cx = &mut *ph.cx;
    let (Some(&array), Some(&players)) = (cx.places.get("scenario_governments"), cx.places.get("players")) else { return Ok(()) };
    if cx.st.contains_write(array) || !cx.places.contains_key("game") {
        return Ok(());
    }
    if !(0..32).any(|k| cx.st.read_written(players + PLAYER_SIZE * k + CAPTURE_GOVERNMENT.0, 4).is_some()) {
        return Ok(());
    }
    let mut seed = Vec::new();
    for at in [cx.places["game"] + 0x5C, cx.places["game"] + 0x68] {
        seed.extend(cx.st.read_word32(at).unwrap_or(-1).to_le_bytes());
    }
    let mut own = Random::from_bytes(&seed);
    std::mem::swap(cx.rng, &mut own);
    let made = stock_governments(cx);
    std::mem::swap(cx.rng, &mut own);
    match made {
        Err(GenError::NoRoom(_)) => Ok(()),
        other => other,
    }
}

/// texts, contacts and eras, and the cities' places.
fn unlock_world(ph: &mut Phase) -> GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::UNLOCK_COPY) {
        return Ok(());
    }
    let records = civ_records(cx);
    // And their leaders' genders, which the unlock's popup takes for a player without a leader of its own
    // (player_techs.cpp:243, 0x00561967), the editor's 0 or 1, where none was given.
    const CIV_LEADER_GENDER: i64 = 0x910;
    for &r in &records {
        let at = r + CIV_LEADER_GENDER;
        let own = cx.lay.used().iter().any(|(lo, hi)| *lo <= r && at + 4 <= *hi);
        if own && !cx.st.contains_write(at) {
            let v = cx.rng.randrange_to(2);
            cx.st.write32(at, v);
        }
    }
    answer_slots(cx, records, &[(CIV_FREE_TECH_SLOT, "civ_free_tech")])?;
    let techs = cx.places.get("scenario_tech_count").and_then(|a| cx.st.read_word32(*a)).map_or(0, |v| v as i32 as i64);
    // A record's tech, one of the scenario's TECH records or none, as the editor offers them: the stock rules' records
    // name the stock rules' techs, of which a world has fewer.
    let of_world = |t: i64| if t < 0 || techs <= 0 { M32 } else { t % techs };
    let count_of = |cx: &mut Cx, name: &str| cx.places.get(name).and_then(|a| cx.st.read_word32(*a)).map_or(0, |v| v as i32 as i64);
    if cx.places.get("scenario_worker_jobs").and_then(|a| cx.st.read_word32(*a)).is_none_or(|v| v == 0) {
        let records: Vec<Vec<u8>> = real_biq::first_file_records("TFRM").iter().map(|body| real_biq::memory("TFRM", body)).collect();
        let mut bytes: Vec<u8> = records.iter().flatten().copied().collect();
        for k in 0..records.len() {
            let at = WORKER_JOB_SIZE as usize * k + WORKER_JOB_TECH as usize;
            let t = i32::from_le_bytes([bytes[at], bytes[at + 1], bytes[at + 2], bytes[at + 3]]) as i64;
            bytes[at..at + 4].copy_from_slice(&(of_world(t) as i32).to_le_bytes());
        }
        let a = place(cx, &bytes)?;
        uq::scenario_array(cx, "worker_jobs", a, records.len() as i64);
    }
    // The governments' records where a world placed none, whose techs the new governments that a tech allows are
    // found by and whose names their popup shows (player_techs.cpp:325, 590-602).
    if count_of(cx, "scenario_government_count") <= 0 || cx.places.get("scenario_governments").and_then(|a| cx.st.read_word32(*a)).is_none_or(|v| v == 0) {
        stock_governments(cx)?;
    }
    // Each player a vtable where no world gave it one (the game's players all have the AI's), whose slot that a tech
    // allowing a government calls of an AI (player_techs.cpp:325, update_government) returns; and that slot of a
    // world's vtable where it holds no guest's entry.
    let update = cx.guests.get("thiscall0").map(|g| g.entry());
    let entries: Vec<i64> = cx.guests.values().map(|g| g.entry()).collect();
    let mut vtable = None;
    for k in 0..32 {
        let at = cx.places["players"] + PLAYER_SIZE * k;
        let Some(update) = update else { break };
        if let Some(v) = cx.st.read_word32(at) {
            let slot = v + PLAYER_UPDATE_GOVERNMENT;
            let own = cx.lay.used().iter().any(|(lo, hi)| *lo <= slot && slot + 4 <= *hi);
            if own && cx.st.read_word32(slot).is_none_or(|e| !entries.contains(&e)) {
                cx.st.write32(slot, update);
            }
            continue;
        }
        let v = match vtable {
            Some(v) => v,
            None => {
                let mut words: Vec<i64> = (0..PLAYER_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
                words[(PLAYER_UPDATE_GOVERNMENT / 4) as usize] = update;
                let v = place(cx, &le_words(words))?;
                vtable = Some(v);
                v
            }
        };
        cx.st.write32(at, v);
    }
    // And a world's own governments' techs where their placement holds them and the world gave none, the stock
    // rules' of the same record, the world's.
    let gov_n = count_of(cx, "scenario_government_count").clamp(0, 0x40);
    if let Some(govs) = cx.places.get("scenario_governments").and_then(|a| cx.st.read_word32(*a)).filter(|v| *v != 0) {
        let stock: Vec<Vec<u8>> = real_biq::first_file_records("GOVT").iter().filter_map(|body| real_biq::government(body).map(|m| m.0)).collect();
        const GOVERNMENT_TECH: i64 = 0x1B8;
        for g in 0..gov_n {
            let at = govs + GOVERNMENT_SIZE * g + GOVERNMENT_TECH;
            let own = cx.lay.used().iter().any(|(lo, hi)| *lo <= govs && at + 4 <= *hi);
            if !own || (0..4).any(|k| cx.st.contains_write(at + k)) {
                continue;
            }
            let t = stock.get(g as usize).map_or(-1, |r| {
                let o = GOVERNMENT_TECH as usize;
                i32::from_le_bytes([r[o], r[o + 1], r[o + 2], r[o + 3]]) as i64
            });
            cx.st.write32(at, of_world(t));
        }
    }
    // A world's own worker jobs' techs too, where they name techs past its records.
    if let Some(jobs) = cx.places.get("scenario_worker_jobs").and_then(|a| cx.st.read_word32(*a)).filter(|v| *v != 0) {
        let end = cx.lay.used().iter().find(|(lo, hi)| *lo <= jobs && jobs < *hi).map_or(jobs, |s| s.1);
        for k in 0..count_of(cx, "scenario_worker_job_count").min(0x40) {
            let at = jobs + WORKER_JOB_SIZE * k + WORKER_JOB_TECH;
            if at + 4 > end {
                break;
            }
            if let Some(t) = cx.st.read_word32(at).map(|v| v as i32 as i64).filter(|t| *t >= techs) {
                cx.st.write32(at, of_world(t));
            }
        }
    }
    // The resources' records where a world counted them but placed none, which the unlock walks for those of the tech
    // (player_techs.cpp's unlock: the trade network's resources recomputed), the stock rules' first.
    let goods = count_of(cx, "scenario_good_count");
    if goods > 0 && cx.places.get("scenario_goods").and_then(|a| cx.st.read_word32(*a)).is_none_or(|v| v == 0) {
        let records: Vec<Vec<u8>> = real_biq::first_file_records("GOOD").iter().map(|body| real_biq::memory("GOOD", body)).collect();
        if !records.is_empty() {
            let mut bytes = Vec::new();
            for k in 0..goods as usize {
                let mut r = records[k % records.len()].clone();
                let t = i32::from_le_bytes([r[GOOD_TECH as usize], r[GOOD_TECH as usize + 1], r[GOOD_TECH as usize + 2], r[GOOD_TECH as usize + 3]]) as i64;
                r[GOOD_TECH as usize..GOOD_TECH as usize + 4].copy_from_slice(&(of_world(t) as i32).to_le_bytes());
                bytes.extend(r);
            }
            let a = place(cx, &bytes)?;
            cx.st.write32(cx.places["scenario_goods"], a);
        }
    }
    let at_techs = cx.places.get("scenario_techs").and_then(|a| cx.st.read_word32(*a)).filter(|a| *a != 0);
    if let Some(base) = at_techs.filter(|_| techs > 0) {
        // Each record's era, one of the scenario's, which the test of a new era asks of each tech (player_advance_era),
        // where a world placed the record without one, and its prerequisites, which the test's reach walks.
        let eras = count_of(cx, "scenario_era_count").max(1);
        let end = cx.lay.used().iter().find(|(lo, hi)| *lo <= base && base < *hi).map_or(base, |s| s.1);
        for t in 0..techs {
            let at = base + TECH_SIZE * t + TECH_ERA;
            if at + 4 <= end && !cx.st.contains_write(at) {
                let era = cx.rng.randrange_to(eras.min(4));
                cx.st.write32(at, era);
            }
            // And its prerequisites where a world gave none: none mostly, now and then an earlier tech.
            for k in 0..4 {
                let at = base + TECH_SIZE * t + TECH_PREREQS + 4 * k;
                if at + 4 <= end && !cx.st.contains_write(at) {
                    let p = if t > 0 && cx.rng.random() < 0.3 { cx.rng.randrange_to(t) } else { M32 };
                    cx.st.write32(at, p);
                }
            }
        }
        // Each prerequisite one of the records or none, as the editor offers them.
        for t in 0..techs {
            for k in 0..4 {
                let at = base + TECH_SIZE * t + TECH_PREREQS + 4 * k;
                if cx.st.read_word32(at).is_some_and(|p| (p as i32 as i64) >= techs) {
                    cx.st.write32(at, M32);
                }
            }
        }
        // Each prerequisite that closes a cycle (an edge back to a tech its walk is in) none.
        let prereq = |cx: &mut Cx, t: i64, k: i64| cx.st.read_word32(base + TECH_SIZE * t + TECH_PREREQS + 4 * k).map(|v| v as i32 as i64);
        let mut state = vec![0u8; techs as usize];
        for root in 0..techs {
            if state[root as usize] != 0 {
                continue;
            }
            let mut stack = vec![(root, 0i64)];
            state[root as usize] = 1;
            while let Some(&(t, k)) = stack.last() {
                if k == 4 {
                    state[t as usize] = 2;
                    stack.pop();
                    continue;
                }
                stack.last_mut().unwrap().1 += 1;
                let Some(p) = prereq(cx, t, k).filter(|p| (0..techs).contains(p)) else { continue };
                match state[p as usize] {
                    0 => {
                        state[p as usize] = 1;
                        stack.push((p, 0));
                    }
                    1 => cx.st.write32(base + TECH_SIZE * t + TECH_PREREQS + 4 * k, M32),
                    _ => {}
                }
            }
        }
    }
    known_techs(cx)?;
    leader_texts(cx);
    let players = cx.places["players"];
    // The players' contacts with each other (player.h's contact, its bit 1 both ways), which the free tech of
    // Philosophy's kind and the eras' counts of contacts ask (diplomacy.cpp's contact_count), where no world made them,
    // as a game's players meet: the other side's bit where one side has it.
    let contacts = invariants::contacts(cx.rng, &mut |_| 0, 0.75, 32);
    for p in 0..32usize {
        for q in 0..32usize {
            let at = players + PLAYER_SIZE * p as i64 + invariants::PLAYER_CONTACT + 4 * q as i64;
            if cx.st.contains_write(at) {
                continue;
            }
            let back = cx.st.read_word32(players + PLAYER_SIZE * q as i64 + invariants::PLAYER_CONTACT + 4 * p as i64);
            let v = back.map_or(contacts[p][q], |b| b & invariants::CONTACT);
            cx.st.write32(at, if p == q { 0 } else { v });
        }
    }
    // The cities' places where a world gave a listed city none: a tile of the map, as every city has one, which the
    // unlock's upgrade of each city's tile asks (after_new_tech's set_flags at the city).
    if let Some(m) = cx.ctx.world_map.clone() {
        for city in civ3_gen_units::finds::list_items(cx, "city_list") {
            let own = cx.lay.used().iter().any(|(lo, hi)| *lo <= city && city + CITY_X + 4 <= *hi);
            if own && !cx.st.contains_write(city + CITY_X) && !cx.st.contains_write(city + CITY_X + 2) {
                let y = cx.rng.randrange_to(m.height);
                let x = (cx.rng.randrange_to(m.width) & !1) | (y & 1);
                cx.st.write(city + CITY_X, &shorts(x, y));
            }
        }
    }
    let game = cx.places["game"];
    let known = cx.st.read_word32(game + GAME_KNOWN_TECHS).filter(|a| *a != 0);
    // Its era, one of the scenario's, which the unlock's test of a new era compares (player_advance_era).
    let eras = count_of(cx, "scenario_era_count").max(1);
    for k in 0..32 {
        let at = players + PLAYER_SIZE * k + PLAYER_ERA;
        if !cx.st.contains_write(at) {
            let era = cx.rng.randrange_to(eras.min(4));
            cx.st.write32(at, era);
        }
    }
    let units = civ3_gen_units::finds::list_items(cx, "unit_list");
    let r = cx.ctx.get::<UnitRules>().copied();
    for k in 0..32 {
        let at = players + PLAYER_SIZE * k;
        if let (Some(known), false) = (known, cx.st.contains_write(at + PLAYER_TECH_COUNT)) {
            let n = (0..techs).filter(|t| cx.st.read_word32(known + 4 * t).is_some_and(|m| m >> (k & 31) & 1 != 0)).count() as i64;
            cx.st.write32(at + PLAYER_TECH_COUNT, n);
        }
        if !cx.st.contains_write(at + PLAYER_FLAG_UNITS) {
            let mut flags = 0;
            for u in &units {
                if cx.st.read_word32(u + uq::UNIT_OWNER) != Some(k) {
                    continue;
                }
                let Some(r) = r else { continue };
                let t = cx.st.read_word32(u + uq::UNIT_TYPE).unwrap_or(0);
                if cx.st.read_word32(r.types + uq::TYPE_SIZE * t + uq::TYPE_ABILITIES).is_some_and(|a| a >> uq::FLAG_UNIT & 1 != 0) {
                    flags += 1;
                }
            }
            cx.st.write32(at + PLAYER_FLAG_UNITS, flags);
        }
    }
    Ok(())
}

fn take_answers(ph: &mut Phase) -> GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::TAKE_COPY) {
        return Ok(());
    }
    let players = cx.places["players"];
    answer_slots(cx, (0..32).map(|k| players + PLAYER_SIZE * k).collect(), &[(CONVERT_SLOT, "thiscall1"), (KEEP_SLOT, "thiscall1")])?;
    let records = civ_records(cx);
    answer_slots(cx, records, &[(CIV_ADJECTIVE_SLOT as i64, "getter"), (CIV_NOUN_SLOT as i64, "getter")])?;
    let cities = civ3_gen_units::finds::list_items(cx, "city_list");
    answer_slots(cx, cities, &[(DEFENDER_SLOT, "thiscall2_type"), (CITY_ASSIGN_SLOT, "thiscall1"), (CITY_AI_PRODUCTION_SLOT, "thiscall1")])?;
    Ok(())
}

/// What a city's taking or change of owner reads that no world made, where a test copies one (TAKE_COPY, CAPTURE_COPY),
/// as the capture's world (capture) has it: the buildings' names and civilopedia entries, which its texts name, and
/// their culture, which the taker's culture takes (city_capture.cpp's capture_city, do_capture_city); the players'
/// custom leader's name, noun and adjective, none mostly as a game's are, and gender, which its texts choose by
/// (ruler_title), and the cities others took from them, which the capture counts; the civilizations' leaders' genders
/// (ruler_title); and the cities' grace before their people may go over (city_set_flip_grace, which the taking sets on
/// the cities around), as founding and a flip leave it, their culture levels and animations; and who knows each tech.
fn take_world(ph: &mut Phase) -> GenResult {
    use civ3_gen_stubs::marks::unit_move::{CAPTURE_COPY, TAKE_COPY};
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(TAKE_COPY) && !cx.guests.contains_key(CAPTURE_COPY) {
        return Ok(());
    }
    // A field of the object at `base` that its own placement holds and no world wrote.
    let unset_in = |cx: &mut Cx, base: i64, at: i64, bytes: &[u8]| {
        let own = cx.lay.used().iter().any(|(lo, hi)| *lo <= base && at + bytes.len() as i64 <= *hi);
        if own && !cx.st.contains_write(at) {
            cx.st.write(at, bytes);
        }
    };
    let unset = |cx: &mut Cx, at: i64, bytes: &[u8]| {
        if !cx.st.contains_write(at) {
            cx.st.write(at, bytes);
        }
    };
    let count = cx.places.get("scenario_building_count").and_then(|a| cx.st.read_word32(*a)).map_or(0, |v| v as i32 as i64);
    if let Some(buildings) = cx.places.get("scenario_buildings").and_then(|a| cx.st.read_word32(*a)).filter(|_| count > 0) {
        for b in 0..count.min(0x100) {
            let at = buildings + cq::BUILDING_SIZE * b;
            unset_in(cx, at, at + BUILDING_NAME, &name_field(format!("Building {b}").as_bytes()));
            unset_in(cx, at, at + BUILDING_CIVILOPEDIA, &name_field(format!("BLDG_{b}").as_bytes()));
            let culture = cx.rng.choice(&[0, 0, 1, 3]);
            unset_in(cx, at, at + BUILDING_CULTURE, &dwords(&[culture]));
        }
    }
    let players = cx.places["players"];
    leader_texts(cx);
    for k in 0..PLAYERS {
        let lost = cx.rng.choice(&[0, 0, 1, 2, 4]);
        unset(cx, players + PLAYER_SIZE * k + PLAYER_LOST, &dwords(&[lost]));
    }
    if let Some(civs) = cx.places.get("scenario_civilizations").and_then(|a| cx.st.read_word32(*a)) {
        for k in 0..uq::CIVS {
            let gender = cx.rng.choice(&[0, 0, 1]);
            unset_in(cx, civs + CIV_SIZE * k, civs + CIV_SIZE * k + CIV_LEADER_GENDER, &dwords(&[gender]));
        }
    }
    for city in civ3_gen_units::finds::list_items(cx, "city_list") {
        let grace = cx.rng.choice(&[0, 0, 1, 5, 10, -1]);
        unset_in(cx, city, city + CITY_GRACE, &dwords(&[grace]));
        // Its culture level (1 to 6, its borders' radius), which the taking recomputes (city_recompute_cultural_level).
        let level = cx.rng.choice(&[1, 2, 4, 6]);
        unset_in(cx, city, city + CITY_LEVEL, &dwords(&[level]));
        // Its animation (none, or a kind as the capture's world gives), which the taking releases
        // (city_capture.cpp's release_animation).
        let animation = cx.rng.choice(&[0, 0, 1, 2]);
        unset_in(cx, city, city + CITY_ANIMATION, &dwords(&[animation]));
    }
    // The CULT records (conquests.biq's, as a game of the default rules has them) and the players' culture, which the
    // taken city's citizens' resistance weighs (citizens.cpp's update_resistance, culture_opinion's record), where no
    // world made them.
    if cx.places.get("scenario_cultures").and_then(|a| cx.st.read_word32(*a)).is_none_or(|v| v == 0) {
        let records: Vec<Vec<u8>> = real_biq::first_file_records("CULT").iter().map(|body| real_biq::memory("CULT", body)).collect();
        let bytes: Vec<u8> = records.iter().flatten().copied().collect();
        let a = place(cx, &bytes)?;
        uq::scenario_array(cx, "cultures", a, records.len() as i64);
        let ratio = |r: &Vec<u8>| i32::from_le_bytes([r[0x48], r[0x49], r[0x4A], r[0x4B]]) as i64;
        let lowest = (0..records.len()).min_by_key(|k| ratio(&records[*k])).map_or(-1, |k| k as i64);
        if let Some(&sc) = cx.places.get("scenario") {
            let low = if lowest >= 0 { ratio(&records[lowest as usize]) } else { 0 };
            unset_in(cx, sc, sc + SCENARIO_LOWEST_CULTURE_RATIO, &dwords(&[low, lowest]));
        }
    }
    let culture_global = cx.places.get("players_culture").copied();
    for k in 0..32 {
        let total = cx.rng.choice(&[0, 0, 5, 40, 100, 1000, 30000]);
        unset(cx, players + PLAYER_SIZE * k + PLAYER_CULTURE_TOTAL, &dwords(&[total]));
        if let Some(g) = culture_global {
            unset(cx, g + PLAYER_SIZE * k + 0x20, &dwords(&[total]));
        }
    }
    // The governments' relations toward each other (GOVT's, as many as the records, biq's reader), of small
    // modifiers as the moves' world's (the editor's range), which the resistance adds (update_resistance), where a
    // record has none; and every player's government one of the records.
    let gov_count = cx.places.get("scenario_government_count").and_then(|a| cx.st.read_word32(*a)).map_or(GOVERNMENTS, |v| v as i32 as i64);
    if let Some(govs) = cx.places.get("scenario_governments").and_then(|a| cx.st.read_word32(*a)).filter(|g| *g != 0 && gov_count > 0) {
        for g in 0..gov_count {
            let at = govs + GOVERNMENT_SIZE * g;
            // Whether it resettles a taken city's people (the taking asks of the taker's, do_capture_city), now and then.
            let resettles = cx.rng.choice(&[0, 0, 0, 1]);
            unset_in(cx, at, at + GOVERNMENT_RESETTLES, &dwords(&[resettles]));
            let rows = cx.st.read_word32(at + GOV_RELATIONS);
            let placed = rows.is_some_and(|r| cx.lay.used().iter().any(|(lo, hi)| *lo <= r && r + 12 * gov_count <= *hi));
            if placed {
                continue;
            }
            let words: Vec<i64> = (0..gov_count).flat_map(|_| [0, 0, cx.rng.choice(&[-10, -5, 0, 0, 5])]).collect();
            let a = place(cx, &le_words(words))?;
            cx.st.write32(at + GOV_RELATIONS, a);
            cx.st.write32(at + GOV_RELATION_COUNT, gov_count);
        }
        let government_global = cx.places.get(CAPTURE_GOVERNMENT.1).copied();
        for k in 0..32 {
            for at in [Some(players + PLAYER_SIZE * k + CAPTURE_GOVERNMENT.0), government_global.map(|g| g + PLAYER_SIZE * k)].into_iter().flatten() {
                let g = match cx.st.read_word32(at) {
                    Some(g) if (0..gov_count).contains(&(g as i32 as i64)) => continue,
                    Some(g) => (g as i32 as i64).rem_euclid(gov_count),
                    None => cx.rng.randrange_to(gov_count),
                };
                cx.st.write32(at, g);
            }
        }
    }
    // Who knows each tech, which the culture of the taken city's buildings asks of their obsolescence
    // (city_culture.cpp's earns).
    known_techs(cx)?;
    Ok(())
}

/// The players' custom leader's name, noun and adjective, none mostly as a game's are, and gender, which a tech's or a
/// city's texts choose by (ruler_title), where no world wrote them.
fn leader_texts(cx: &mut Cx) {
    let players = cx.places["players"];
    for k in 0..PLAYERS {
        let at = players + PLAYER_SIZE * k;
        for off in [PLAYER_CUSTOM_NAME, PLAYER_CUSTOM_NOUN, PLAYER_CUSTOM_ADJECTIVE] {
            let text: &[u8] = if cx.rng.random() < 0.2 { b"Custom\0" } else { b"\0" };
            if !cx.st.contains_write(at + off) {
                cx.st.write(at + off, text);
            }
        }
        let gender = cx.rng.randrange_to(2);
        if !cx.st.contains_write(at + PLAYER_CUSTOM_GENDER) {
            cx.st.write32(at + PLAYER_CUSTOM_GENDER, gender);
        }
    }
}

/// Who knows each tech (game.h's per_tech_1, a bit a player, one per TECH record): every record's, those a world left
/// unwritten some players' as a game's are.
fn known_techs(cx: &mut Cx) -> R<()> {
    let techs = cx.places.get("scenario_tech_count").and_then(|a| cx.st.read_word32(*a)).map_or(0, |v| v as i32 as i64);
    let game = cx.places["game"];
    if let Some(known) = cx.st.read_word32(game + GAME_KNOWN_TECHS).filter(|a| *a != 0 && techs > 0) {
        if (0..techs).any(|t| !cx.st.contains_write(known + 4 * t)) {
            let words: Vec<i64> = (0..techs)
                .map(|t| cx.st.read_word32(known + 4 * t).unwrap_or_else(|| cx.rng.getrandbits(PLAYERS as u32)))
                .collect();
            let a = place(cx, &dwords(&words))?;
            cx.st.write32(game + GAME_KNOWN_TECHS, a);
        }
    }
    Ok(())
}


/// A capture's players' counts of cities, the list's of theirs, as the game keeps them (city_capture.cpp's
/// do_capture_city moves one from the loser to the taker): a count above the list's would leave the loser of its last
/// listed city with cities and no capital, where a flag of its race going home asks its capital's place
/// (unit_finds.cpp's spawn_at_capital) and the original reads a city that is not there.
fn capture_counts(cx: &mut Cx) {
    if cx.ctx.get::<Capture>().is_none() {
        return;
    }
    let players = cx.places["players"];
    let count_global = cx.places.get(CAPTURE_CITY_COUNT.1).copied();
    let owners: Vec<i64> = civ3_gen_units::finds::list_items(cx, "city_list")
        .into_iter()
        .filter_map(|c| cx.st.read_written(c + CITY_OWNER, 1).map(|b| b[0] as i64))
        .collect();
    for k in 0..PLAYERS {
        let n = owners.iter().filter(|o| **o == k).count() as i64;
        for at in [Some(players + PLAYER_SIZE * k + CAPTURE_CITY_COUNT.0), count_global.map(|g| g + PLAYER_SIZE * k)].into_iter().flatten() {
            cx.st.write32(at, n);
        }
    }
}

fn settle_capitals_hook(ph: &mut Phase) -> GenResult {
    capture_counts(ph.cx);
    settle_capitals(ph.cx);
    flags_of_takers_without_cities(ph.cx);
    mover_in_game(ph.cx);
    Ok(())
}

/// The moving unit's owner is in the game: a player that leaves it has no units left (player_end.cpp's
/// check_elimination despawns them), and what its move does by the game's other players reads it as one of them
/// (player_hut_outcome's mercenaries, 0x0055ba17, divide the game's cities by the others: none where a capture on
/// the way eliminates the only other).
fn mover_in_game(cx: &mut Cx) {
    let Some(owner) = cx.ctx.get::<Query>().map(|q| q.owner) else { return };
    let game = cx.places["game"];
    if let Some(bits) = cx.st.read_word32(game + GAME_PLAYERS) {
        cx.st.write32(game + GAME_PLAYERS, bits | 1 << owner);
    }
}

/// The list at `at` of the items (id_list.h), as the game has one: its slots to its capacity (the game's,
/// 100 and doubled), its empty slots free now and then.
fn list_of(cx: &mut Cx, at: i64, items: &[i64]) -> R<()> {
    let spare = cx.rng.choice(&[0usize, 0, 2, 5]);
    let free: Vec<usize> = (0..items.len()).filter(|k| items[*k] == 0 && cx.rng.random() < 0.6).collect();
    let mut entries = slots(items.iter().copied().chain(std::iter::repeat_n(0, spare)).map(|i| (-1, i)));
    for (k, slot) in free.iter().enumerate() {
        let next = free.get(k + 1).map_or(-1, |s| *s as i32);
        entries[8 * slot..8 * slot + 4].copy_from_slice(&next.to_le_bytes());
    }
    let used = (items.len() + spare) as i64;
    entries.extend(uq::spare_slots(used));
    let a = place(cx, &entries)?;
    let head = free.first().map_or(-1, |s| *s as i64);
    cx.st.write(at + 4, &dwords(&[a, head, free.len() as i64, items.len() as i64 - 1, uq::capacity(used)]));
    Ok(())
}

/// What a hut, a camp and a capture read beyond the moves' world.
fn finds(cx: &mut Cx, popup_room: i64) -> R<()> {
    let r = unit_rules(cx.ctx);
    let players = cx.places["players"];
    // The players' vtables, eras and research.
    let mut words: Vec<i64> = (0..PLAYER_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    words[(PLAYER_TECH_LIKING / 4) as usize] = entry(cx, "player_tech_value");
    // And its attitude toward another, which a unit of hidden nationality's enmity asks through its owner's mood
    // (unit_is_enemy_of_player, players::mood_toward).
    words[(PLAYER_ATTITUDE / 4) as usize] = entry(cx, "player_attitude");
    let vtable = place(cx, &le_words(words))?;
    for k in 0..PLAYERS {
        let at = players + PLAYER_SIZE * k;
        cx.st.write32(at, vtable);
        cx.st.write32(at + PLAYER_ERA, cx.rng.choice(&[0, 0, 0, 1]));
        let research = cx.rng.randrange_to(TECHS);
        cx.st.write32(at + PLAYER_RESEARCH, cx.rng.choice(&[M32, research]));
    }
    // The civilizations, whole.
    let mut civs = Sparse::new((CIV_SIZE * uq::CIVS) as usize);
    let has_trait = place(cx, &le_words([entry(cx, "thiscall1")]))?;
    for k in 0..uq::CIVS {
        civs.put_u32((CIV_SIZE * k) as usize, has_trait);
        let group = if cx.rng.random() < 0.95 { cx.rng.randrange_to(5) } else { -1 };
        civs.put_u32((CIV_SIZE * k + CIV_GROUP) as usize, group);
        // A regicide game's respawn asks this civilization's king type.
        civs.put_u32((CIV_SIZE * k + 0x95C) as usize, cx.rng.randrange_to(r.n));
        // The RACE reset sets both government preferences to none
        // (biq/civilization.cpp). ICBM scoring reaches player_attitude,
        // which reads these fields through the civilization pointer.
        civs.put_u32((CIV_SIZE * k + 0x920) as usize, M32);
        civs.put_u32((CIV_SIZE * k + 0x924) as usize, M32);
    }
    let names = cx.lay.place(cx.rng, 0x18, 0)?;
    civs.put_u32(CIV_NAMES as usize, names);
    let a = place_sparse(cx, &civs)?;
    uq::scenario_array(cx, "civilizations", a, uq::CIVS);
    // The scenario's resources, which a tile's resource names: their kinds and the techs that show them
    // (none), which the AI's pillage and the tiles' visibility read; as many as the ids the world's tiles
    // hold. Made without the generator and placed apart (SLOT_GOODS), so that the world's other draws and
    // places stay as they were.
    if let Some(goods_at) = cx.places.get("scenario_goods").copied() {
        // Each a real scenario's record (its yields and ratios), in turn.
        let mut goods = Sparse::new((ct::GOOD_SIZE * GOODS_MAX) as usize);
        let real = real_biq::file_records("GOOD");
        for g in 0..GOODS_MAX {
            if !real.is_empty() {
                let record = real_biq::memory("GOOD", &real[g as usize % real.len()]);
                goods.put((ct::GOOD_SIZE * g) as usize, &record);
            }
            goods.put((ct::GOOD_SIZE * g + ct::GOOD_TYPE) as usize, &dwords(&[g % 3, 0]));
            goods.put_u32((ct::GOOD_SIZE * g + ct::GOOD_TECH) as usize, M32);
        }
        cx.st.write_sparse(SLOT_GOODS, &goods);
        cx.st.write32(goods_at, SLOT_GOODS);
    }
    // The techs, whole, and which the players know.
    if cx.places.contains_key("scenario_techs") {
        let mut techs = Sparse::new((TECH_SIZE * TECHS) as usize);
        for t in 0..TECHS {
            techs.put_u32((TECH_SIZE * t + TECH_ERA) as usize, cx.rng.choice(&[0, 0, 1, 2, -1]));
            for p in 0..4 {
                let tech = cx.rng.randrange_to(TECHS);
                techs.put_u32((TECH_SIZE * t + TECH_PREREQS + 4 * p) as usize, cx.rng.choice(&[-1, -1, tech]));
            }
            techs.put_u32((TECH_SIZE * t + TECH_FLAGS) as usize, uq::few(cx.rng, &[1, 7, 20], 0.3));
        }
        let a = place_sparse(cx, &techs)?;
        uq::scenario_array(cx, "techs", a, TECHS);
    }
    let game = cx.places["game"];
    cx.st.write32(game + GAME_TURN, cx.rng.choice(&[0, 10, 50, 51, 200]));
    cx.st.write32(game + GAME_CITIES, cx.rng.choice(&[0, 1, 4, 9]));
    let tribes = choice_bytes(cx.rng, 1, &[0, 0, 1], TRIBES);
    cx.st.write(game + GAME_TRIBES, &tribes);
    // The game's unknown_060 (0 in every game), whose bytes a hut of a civilization of culture group -1
    // reads as its tribes' (the table less 15 bytes).
    cx.st.write32(game + GAME_60, 0);
    // And so its bit per RACE record of a player (game.h's races), the players' races'.
    let mut races = 0;
    let race_global = cx.places["players_race"];
    for k in 0..PLAYERS {
        races |= 1 << read32(cx.st, race_global + PLAYER_SIZE * k);
    }
    cx.st.write32(game + GAME_RACES, races);
    // The players' units by AI strategy (two arrays of 32 words), which a hut's mercenaries count (real
    // games' 0 to 159 and 0 to 25). The first array also where the original reads it by its own global.
    for k in 0..PLAYERS {
        // Its flag units owed (victory_points[1]), which a spawn at its capital counts up.
        let at = players + PLAYER_SIZE * k;
        cx.st.write32(at + PLAYER_FLAG_UNITS, cx.rng.choice(&[0, 0, 0, 1, 2]));
        let mut counts = choice_bytes(cx.rng, 2, &[0, 0, 1, 2, 5, 30], 32);
        counts.extend(choice_bytes(cx.rng, 2, &[0, 0, 1, 2, 5, 25], 32));
        cx.st.write(at + PLAYER_UNITS_BY_STRATEGY, &counts);
        if let Some(g) = cx.places.get("players_units_by_strategy") {
            cx.st.write(g + PLAYER_SIZE * k, &counts[..0x40]);
        }
    }
    // The RULE section's units and money resource: any PRTO and GOOD records a scenario's RULE section names
    // (biq_rules_read).
    for name in ["scenario_start_unit_1", "scenario_basic_barbarian", "scenario_captured_unit"] {
        if let Some(a) = cx.places.get(name).copied() {
            cx.st.write32(a, cx.rng.randrange_to(r.n));
            ranges::reached(cx.st, Where::Address(a), RULE_RECORD, 4);
        }
    }
    if let Some(a) = cx.places.get("scenario_default_money_resource").copied() {
        cx.st.write32(a, cx.rng.choice(&[M32, 0, 1]));
        ranges::reached(cx.st, Where::Address(a), RULE_RECORD, 4);
    }
    for name in ["nearest_city_steps", "nearest_city_distance"] {
        if let Some(a) = cx.places.get(name).copied() {
            cx.st.write32(a, cx.rng.choice(&[0, 1, 2, 4, 9]));
        }
    }
    // What the stubs give: a new city, a new unit, the popup form. The city of its set-up's status and one
    // citizen, with the cities' methods where a hut's people join it, which read and call them
    // (city_add_population).
    let mut city = Sparse::new(0x3C0);
    if matches!(cx.ctx.function.as_str(), "player_hut_outcome" | "player_take_goody_hut") {
        city.put_u32(0, city_vtable(cx, &[])?);
    }
    city.put_u32(0x20, cx.rng.randrange_to(4));
    city.put(0x28, &[cx.rng.randrange_to(PLAYERS) as u8]);
    city.put_u32(0x30, 0);
    city.put_u32(CITY_SIZE as usize, 1);
    let a = place_sparse(cx, &city)?;
    cx.st.write32(HUT_CITY, a);
    let mut spawned = Sparse::new(uq::FULL_UNIT_SIZE as usize);
    world::unit_init(&mut spawned);
    spawned.put(0x38D, &[0]);
    // Of a type that is no army: the game spawns an army only to load a leader into it (unit_life.cpp's form_army),
    // and an empty one in a battle divides by its units (unit_army_fighter, 0x005bcee8).
    let armies = query(cx.ctx).armies;
    let kinds: Vec<i64> = (0..r.n).filter(|t| !armies.contains(t)).collect();
    let kind = if kinds.is_empty() { cx.rng.randrange_to(r.n) } else { cx.rng.choice(&kinds) };
    spawned.put_u32(uq::UNIT_TYPE as usize, kind);
    spawned.put_u32(uq::UNIT_OWNER as usize, cx.rng.randrange_to(PLAYERS));
    let a = place_sparse(cx, &spawned)?;
    cx.st.write32(SPAWNED_UNIT, a);
    let mut words: Vec<i64> = (0..ct::POPUP_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    words[(ct::POPUP_TEXT / 4) as usize] = entry(cx, "thiscall6");
    let vtable = place(cx, &le_words(words))?;
    let mut popup = Sparse::new(ct::POPUP_SHOWN as usize);
    popup.put_u32(0, vtable);
    cx.st.write_sparse(popup_room, &popup);
    cx.st.write32(POPUP_FORM, popup_room);
    Ok(())
}

fn city_vtable(cx: &mut Cx, others: &[(i64, &str)]) -> R<i64> {
    let mut words: Vec<i64> = (0..CITY_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    for (slot, guest) in ct::CITY_METHODS.iter().chain(others).chain(&CITY_AI_SLOTS) {
        words[(*slot / 4) as usize] = entry(cx, guest);
    }
    place(cx, &le_words(words))
}

/// The moves' world, and its unit.
pub fn make_world(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    // popup_show's stub writes through +0x1fd8 even outside captures.
    // Reserve the whole object before the world's smaller allocations
    // fragment the region; a header-sized placeholder could overwrite
    // another object's fields when a move shows a popup.
    let room = cx.lay.place(cx.rng, ct::POPUP_SHOWN, 0)?;
    let u = unit_commands::make_world(cx, edge)?;
    let q = query(cx.ctx);
    let r = unit_rules(cx.ctx);
    let m = world_map(cx.ctx);
    let (ux, uy) = (q.x, q.y);
    let units = all_units(&q);
    // Its type moves: the moves and the AI divide by its move points.
    let own = r.types + uq::TYPE_SIZE * q.unit_type + uq::TYPE_MOVEMENT;
    let v = read32(cx.st, own).max(1);
    cx.st.write32(own, v);

    // The unit's vtable: the step's end, the commands' callback, the step and set_target a disembarking
    // unit calls, and clear_orders; and the AI's query and its orders that the settlers call
    // (ai_city_sites.cpp).
    let mut words: Vec<i64> = (0..UNIT_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    for (slot, guest) in [
        (AI_QUERY_SLOT, "unit_escorts_with_it"),
        (ORDERS_SLOT, "thiscall0"),
        (STEP_END_SLOT, "thiscall2"),
        (AI_LIKES_SLOT, "unit_count_2c"),
        (STEP_SLOT, "unit_step"),
        (SET_TARGET_SLOT, "thiscall2"),
        (CLEAR_ORDERS_SLOT, "thiscall0"),
        // The escorters it wants (slot 0x14), which the AI's escorts ask, a tile's value (slot 0x30), which
        // its move to the best tile around it asks, its sea (slot 0x34), which the carriers ask, and whether
        // a player or a unit is its enemy (slots 0x3c and 0x40), which its values of a pillage, a bombardment
        // and a strike ask.
        (0x14, "unit_escorts_needed"),
        (0x30, "unit_tile_value"),
        (0x34, "thiscall0_landmass"),
        (0x3C, "unit_is_enemy_of_player"),
        (0x40, "thiscall2"),
    ] {
        words[(slot / 4) as usize] = entry(cx, guest);
    }
    // Its other methods (Unit::VirtualSlot) callbacks of their arguments, which the AI asks of the units
    // around it, but the destructor, serialize, read and write, which nothing here calls.
    for (slot, guest) in UNIT_METHODS {
        words[(slot / 4) as usize] = entry(cx, guest);
    }
    // Its AI's value of a target (slot 0x6c), whose whole result a stealth attack's choice compares: in its tests and
    // in those of unit_attack, which makes the choice (0x005b63b3), and of unit_step and its callers, which attack.
    if ["unit_choose_stealth_target", "unit_attack", "unit_step", "unit_escorted_step", "main_screen_move_unit"]
        .contains(&cx.ctx.function.as_str())
    {
        words[(0x6C / 4) as usize] = entry(cx, "unit_target_value");
    }
    let vtable = place(cx, &le_words(words))?;
    // Every unit of the world has it, as every unit of the game has the Unit vtable.
    for v in &units {
        cx.st.write32(v + UNIT_VTABLE, vtable);
    }
    cx.st.write32(TRANSPORT, cx.rng.choice(&others_of(&q)));

    // The units' escortees, escorters' vectors and group moves: the unit escorts a chain that ends now and
    // then, and a few others escort it; each unit's escorters are the units that escort it, as set_escortee
    // keeps them both ways, so that no walk of them comes back to a unit it has been through.
    let mut ids: Vec<(i64, i64)> = Vec::new();
    for v in &units {
        let i = read32(cx.st, v + uq::UNIT_ID);
        match ids.iter_mut().find(|e| e.0 == i) {
            Some(e) => e.1 = *v,
            None => ids.push((i, *v)),
        }
    }
    let uid = ids.iter().find(|e| e.1 == u).expect("the unit among its world's").0;
    let mut escortee: Vec<(i64, i64)> = ids.iter().map(|e| (e.0, -1)).collect();
    // None of an army's units, which go where the army goes (unit_move.cpp's move of its passengers) and fight in it
    // (unit_army_fighter): an escort's step would take one from it.
    let army_ids: Vec<i64> = ids.iter().filter(|(_, v)| q.armies.contains(&read32(cx.st, v + uq::UNIT_TYPE))).map(|e| e.0).collect();
    let in_army: Vec<i64> = ids.iter().filter(|(_, v)| army_ids.contains(&(read32(cx.st, v + uq::UNIT_CONTAINER) as i32 as i64))).map(|e| e.0).collect();
    let others: Vec<i64> = ids.iter().map(|e| e.0).filter(|i| *i != uid && !in_army.contains(i)).collect();
    let mut chain = Vec::new();
    if !others.is_empty() && cx.rng.random() < 0.3 {
        let k = (others.len() as i64).min(cx.rng.choice(&[1, 1, 2])) as usize;
        chain = cx.rng.sample(&others, k);
        let mut from = uid;
        for b in &chain {
            escortee.iter_mut().find(|e| e.0 == from).unwrap().1 = *b;
            from = *b;
        }
    }
    for i in &others {
        if !chain.contains(i) && cx.rng.random() < 0.2 {
            escortee.iter_mut().find(|e| e.0 == *i).unwrap().1 = uid;
        }
    }
    let n = uq::ESCORTER_SLOTS as usize;
    for (i, v) in &ids {
        // Its ten slots, as the constructor's reset gives them (-1 free).
        let mine: Vec<i64> = escortee.iter().filter(|e| e.1 == *i).map(|e| e.0).take(n).collect();
        let mut escorters = vec![M32; n];
        let mut at = cx.rng.sample_indices(n, mine.len());
        at.sort_unstable();
        for (k, e) in at.iter().zip(&mine) {
            escorters[*k] = *e;
        }
        // The escorts' own tests also take the unit's vector of another size: one a save's record gives
        // (unit_escorters_read sizes it to the record's count, 0x005b2474, unchecked), or none.
        // Its escorters keep their slots, at the front of a short one. The vector always has storage: the
        // constructor's reset gives it ten slots (unit_base_construct), and a read's resize to none keeps it.
        if *v == u && ESCORT_TESTS.contains(&cx.ctx.function.as_str()) && cx.rng.random() < 0.4 {
            // Their vector grows by operator new unchecked (int_vector_insert, 0x0057aff0), as every caller of
            // it does: only running out of memory fails it.
            cx.ctx.allocations_hold = true;
            let size = cx.rng.choice(&[0, 3, 12]).max(mine.len() as i64) as usize;
            let mut ids = mine.clone();
            ids.resize(size, M32);
            let first = place(cx, &le_words(ids.iter().copied().chain([0]).take(size.max(1))))?;
            let end = first + 4 * size as i64;
            cx.st.write(v + UNIT_ESCORTERS_FIRST, &le_words([first, end, end]));
            cx.st.write32(v + UNIT_ESCORTEE, escortee.iter().find(|e| e.0 == *i).unwrap().1);
            cx.st.write(v + UNIT_GROUP_MOVE, &[0]);
            continue;
        }
        let first = place(cx, &le_words(escorters))?;
        let end = first + 4 * n as i64;
        cx.st.write(v + UNIT_ESCORTERS_FIRST, &le_words([first, end, end]));
        cx.st.write32(v + UNIT_ESCORTEE, escortee.iter().find(|e| e.0 == *i).unwrap().1);
        cx.st.write(v + UNIT_GROUP_MOVE, &[0]);
    }
    cx.st.write(u + UNIT_GROUP_MOVE, &[if cx.rng.random() < 0.6 { 0 } else { 1 }]);

    // Its orders, path, place before, flag and the bytes the animation reads.
    // Its orders (unit_set_state, 0x005b3040: the states up to 0x22).
    let any = cx.rng.randrange_to(0x23);
    let mut orders = STATES.to_vec();
    orders.push(any);
    // The carrying out of its orders branches on each of them alike; a road to a tile is a unit's of a road's or a
    // railroad's orders to one (unit_orders.cpp's carry_out_orders, its one call).
    let state = match cx.ctx.function.as_str() {
        "unit_carry_out_orders" => any,
        "unit_road_to_tile" => cx.rng.choice(&[0x11, 0x12]),
        _ => cx.rng.choice(&orders),
    };
    cx.st.write32(u + UNIT_STATE, state);
    // A ship on land of what explores is in a port: the exploration takes the city's largest sea for its landmass
    // (cities::largest_adjacent_sea), whose marks it reads in its owner's arrays by landmass, so the stub answers
    // one below their count (marks::sea), as a coastal city's sea is one of the map's. Those arrays are found()'s,
    // which come later, of LANDMASSES each: every explorer's test is of a found-unit. A city may be on water too,
    // where a scenario's TERR record allows it (the founding asks only allow_cities: map_city_site_blocked). A
    // ship on land with no city there, which no game has, is a land unit instead.
    if EXPLORE_TESTS.contains(&cx.ctx.function.as_str()) {
        let kind = read32(cx.st, u + uq::UNIT_TYPE);
        let sea = read32(cx.st, r.types + uq::TYPE_SIZE * kind + uq::TYPE_UNIT_CLASS) == uq::SEA;
        let on_land = on_map(&m, ux, uy) && read32(cx.st, uq::tile_of(&m, ux, uy) + TILE_TERRAIN) >> 12 & 15 < 11;
        let land: Vec<i64> = (0..r.n).filter(|t| read32(cx.st, r.types + uq::TYPE_SIZE * t + uq::TYPE_UNIT_CLASS) == 0).collect();
        let port = on_map(&m, ux, uy) && city_query(cx.ctx).listed.contains(&read_i16(cx.st, uq::tile_of(&m, ux, uy) + uq::TILE_CITY));
        if sea && port {
            cx.st.write32(sea::SEA_MARK, sea::SEA_MAGIC);
            cx.st.write32(sea::SEA_COUNT, LANDMASSES);
        } else if sea && on_land && !land.is_empty() {
            let t = cx.rng.choice(&land);
            cx.st.write32(u + uq::UNIT_TYPE, t);
        }
    }
    // The target of its automatic air bombardment or precision strike (0x20, 0x21; Unit::bombard_x and bombard_y),
    // a tile of the map: the one code that gives those orders, main_screen_unit_action (0x004e3030), writes the
    // target it has checked (check_bombard_target, check_precision_strike_target) just before it sets the state,
    // and the unit's reset leaves -1 only with no orders.
    if (state == 0x20 || state == 0x21) && GOTO_TESTS.contains(&cx.ctx.function.as_str()) {
        let near: Vec<(i64, i64)> = neighbours(ux, uy).into_iter().filter(|(x, y)| on_map(&m, *x, *y)).collect();
        let y = cx.rng.randrange_to(m.height);
        let mut places = vec![((cx.rng.randrange_to(m.width) & !1) | (y & 1), y)];
        places.extend(near);
        let (tx, ty) = cx.rng.choice(&places);
        cx.st.write(u + UNIT_BOMBARD_TARGET, &dwords(&[tx, ty]));
    }
    // The destination of its go-to, roads and automations (Unit::goto_x and goto_y, unit_orders.cpp): none (-1, as
    // set_state leaves it), its own tile, a neighbour or any tile of the map, as the orders and the automations'
    // searches set it.
    if GOTO_TESTS.contains(&cx.ctx.function.as_str()) {
        let near: Vec<(i64, i64)> = neighbours(ux, uy).into_iter().filter(|(x, y)| on_map(&m, *x, *y)).collect();
        let y = cx.rng.randrange_to(m.height);
        let any = ((cx.rng.randrange_to(m.width) & !1) | (y & 1), y);
        let mut places = vec![(-1, -1), (ux, uy), any, any];
        if !near.is_empty() {
            places.push(cx.rng.choice(&near));
        }
        let (gx, gy) = cx.rng.choice(&places);
        cx.st.write(u + UNIT_GOTO, &dwords(&[gx, gy]));
    }
    // The go-to's length, as long as real games' paths (85 steps at most), and its path's directions, 1 to
    // 8 (map.h's neighbour directions), the ones past its length a path's before.
    let length = if cx.rng.random() < 0.95 { cx.rng.choice(&[0, 0, 1, 2, 5, 85]) } else { cx.rng.randrange_to(86) };
    cx.st.write32(u + UNIT_PATH_LENGTH, length);
    let path = choice_bytes(cx.rng, 1, &[1, 2, 3, 4, 5, 6, 7, 8, 8], 0x100);
    cx.st.write(u + UNIT_PATH, &path);
    let mut before: Vec<(i64, i64)> = neighbours(ux, uy).into_iter().filter(|(x, y)| on_map(&m, *x, *y)).collect();
    before.extend([(ux, uy), (-1, -1)]);
    let (px, py) = cx.rng.choice(&before);
    cx.st.write(u + UNIT_PREVIOUS, &dwords(&[px, py]));
    if cx.rng.random() < 0.25 {
        cx.st.write(u + UNIT_CAPTIVE_RACE, &[cx.rng.randrange_to(uq::CIVS) as u8]);
        w16(cx.st, u + UNIT_CAPTIVE_TYPE, cx.rng.randrange_to(r.n));
    }
    cx.st.write(u + UNIT_24D, &[cx.rng.choice(&[0, 1])]);
    cx.st.write(u + UNIT_AUTOMATED, &[cx.rng.choice(&[0, 0, 1])]);

    tiles(cx, ux, uy);
    // The tile units' list as the game keeps it: its slots with room for a few more, mostly, else full, which
    // grows it; free slots on its free list now and then.
    let lst = cx.places["tile_units"];
    let last = read32(cx.st, lst + 0x10);
    let last = if last == M32 { -1 } else { last };
    let mut entries = if last >= 0 {
        let at = read32(cx.st, lst + 4);
        read_bytes(cx.st, at, (8 * (last + 1)) as usize)
    } else {
        Vec::new()
    };
    let spare = cx.rng.choice(&[0, 2, 4, 4]);
    let free: Vec<i64> = (0..spare).filter(|_| cx.rng.random() < 0.5).map(|k| last + 1 + k).collect();
    // The room past the slots in use to the list's capacity (a game's: 100, doubled), whose slots hold what a
    // slot freed held, a unit's id.
    entries.extend(slots((0..spare).map(|_| (-1, 0))));
    entries.extend(uq::spare_slots(last + 1 + spare));
    for (k, at) in free.iter().enumerate() {
        let next = free.get(k + 1).copied().unwrap_or(-1) as i32;
        entries[(8 * at) as usize..(8 * at + 4) as usize].copy_from_slice(&next.to_le_bytes());
    }
    let a = place(cx, &entries)?;
    cx.st.write32(lst + 4, a);
    cx.st.write32(lst + 0x08, free.first().copied().unwrap_or(M32));
    cx.st.write32(lst + 0x0C, free.len() as i64);
    cx.st.write32(lst + 0x10, free.iter().copied().max().unwrap_or(last));
    cx.st.write32(lst + 0x14, uq::capacity(last + 1 + spare));
    // The cities' vtables: the methods the moves call when their tiles change (slot 0x38) and those of their
    // recomputation callbacks, and the job the city has for a worker (slot 0x3c), which its choice of a tile
    // asks (ai_workers.cpp).
    let vtable = city_vtable(cx, &[(CITY_INSTRUCT_SLOT, "thiscall4")])?;
    let cities = city_query(cx.ctx).cities;
    for city in &cities {
        cx.st.write32(*city, vtable);
        // Its culture level (City::culture_level, 1 to 6: a new city's 1, city_founding.cpp, and the recompute's
        // 1 to its 6 levels, city_culture.cpp), the radius of the tiles around it that the workers' search walks.
        cx.st.write32(city + CITY_LEVEL, cx.rng.choice(&[1, 2, 4, 6]));
    }
    // The cities a tile is connected to, by player (Tile::connected_city), which the raid's choice of a resource to
    // take asks of its holder's (unit_orders.cpp): one of the world's now and then, as a road to a city makes it.
    if cx.ctx.function == "unit_raid" {
        let ids: Vec<i64> = cities.iter().map(|a| read32(cx.st, a + CITY_ID)).collect();
        for t in m.pool.clone() {
            for k in 0..PLAYERS {
                let c = if ids.is_empty() || cx.rng.random() < 0.6 { -1 } else { cx.rng.choice(&ids) };
                w16(cx.st, t + 0x6E + 2 * k, c);
            }
        }
    }
    // A worker's city (Unit::ai_city), which the automations of its irrigation and its city's tiles work for
    // (unit_orders.cpp): one of its owner's cities in the list, as the AI's assignment of workers gives it, or
    // none.
    if WORKER_TESTS.contains(&cx.ctx.function.as_str()) {
        let city_list = cx.places["city_list"];
        let list_slots = read32(cx.st, city_list + 4);
        let last = read32(cx.st, city_list + uq::LIST_LAST);
        let mut ids = vec![M32];
        for a in &cities {
            let id = read32(cx.st, a + CITY_ID);
            if list_slots != 0 && last != M32 && read_u8(cx.st, a + CITY_OWNER) == q.owner && id <= last
                && read32(cx.st, list_slots + 8 * id + 4) != 0
            {
                ids.extend([id, id, id]);
            }
        }
        let id = cx.rng.choice(&ids);
        cx.st.write32(u + UNIT_AI_CITY, id);
        // The job its city gives it on the tile its best_worker_tile chose: the two agree on a tile with a job.
        if cx.ctx.function == "unit_auto_city_tiles" {
            let job = entry(cx, "city_worker_job");
            cx.st.write32(vtable + 0x3C, job);
        }
    }
    // The name of a leader that the stub of a player's gives (marks::hall_of_fame::HOF_LEADER), which a hut's message
    // names.
    let a = place(cx, b"Leader\0")?;
    cx.st.write32(HOF_LEADER, a);
    // The players' victory points (player.h's four), which a hut's gold adds to: the score, the flag units
    // owed, the victory locations' share and the fourth, small as a game's.
    let players = cx.places["players"];
    for k in 0..PLAYERS {
        let rng = &mut *cx.rng;
        let points = [rng.choice(&[0, 0, 25, 300]), rng.choice(&[0, 0, 1]), 0, rng.choice(&[0, 0, 50])];
        cx.st.write(players + PLAYER_SIZE * k + PLAYER_VICTORY_POINTS, &dwords(&points));
    }
    // The game's fighter, which an attack fights with, as the start or the last battle left it (dates'
    // fighter kind).
    let fought = cx.rng.random() < 0.7;
    let fighter = dates::fighter(cx.rng, fought);
    cx.st.write(cx.places["fighter"], &fighter);
    // The game's trade network's map width, the map's (its set-up's, 0x0057f210), by which the movement cost
    // indexes its steps.
    if let Some(net) = cx.places.get("trade_net").copied() {
        cx.st.write32(net + 4, m.width);
        // Its visits of each tile this turn (trade_net.h's per_tile, the map's tiles' count of dwords as its set-up
        // allocates them), which a unit's turn clears before it counts them.
        if VISIT_TESTS.contains(&cx.ctx.function.as_str()) {
            let visits = place(cx, &vec![0u8; 4 * m.tiles.len()])?;
            cx.st.write32(net + 0x1C, visits);
        }
    }
    // The nearest city that a unit's search of worker jobs asks for: one of the world's; its distance and
    // steps (find_nearest_city's stub leaves them as the world has them), at least 1, as no two players'
    // cities share a tile; and, unless a capture's world says otherwise, units and territory of someone's on
    // the map (marks::city_turn::NO_OCCUPIERS).
    if !cities.is_empty() {
        cx.st.write32(NEAREST_CITY, cx.rng.choice(&cities));
    }
    for name in ["nearest_city_distance", "nearest_city_steps"] {
        cx.st.write32(cx.places[name], cx.rng.choice(&[1, 2, 5, 12]));
    }
    cx.st.write32(NO_OCCUPIERS, 0);
    // A raid's tiles of another's territory with none of its units on them now and then, where it may take a resource
    // (unit_orders.cpp's raid: the tile's occupier none or its own).
    if cx.ctx.function == "unit_raid" && cx.rng.random() < 0.3 {
        cx.st.write32(NO_OCCUPIERS, 1);
    }

    buildings(cx, ux, uy)?;
    finds(cx, room)?;
    // The victory locations, now and then at a neighbour of the unit.
    if let Some(list) = cx.places.get("victory_location_list").copied() {
        let around = neighbours(ux, uy);
        let mut items = Vec::new();
        for _ in 0..PLACES {
            let mut obj = Sparse::new(PLACE_SIZE);
            let (x, y) = if cx.rng.random() < 0.5 { cx.rng.choice(&around) } else { (cx.rng.randrange_to(m.width), 0) };
            obj.put_le(PLACE_X, x & 0xFFFF, 2);
            obj.put_le(PLACE_Y, y & 0xFFFF, 2);
            items.push(if cx.rng.random() < 0.1 { 0 } else { place_sparse(cx, &obj)? + ITEM });
        }
        let a = place(cx, &slots(items.iter().map(|i| (-1, *i))))?;
        cx.st.write32(list + 4, a);
        cx.st.write32(list + 0x10, PLACES - 1);
    }

    // The players: capitals mostly the world's cities, treaties, wars and the barbarian attacks they have
    // heard of. Treaties and wars are both ways, and none with itself (invariants::relations).
    let ncities = cities.len() as i64;
    let treaties = invariants::mutual(cx.rng, &mut |rng| rng.choice(&[0, 0, 1, 4, 5, 2]), 32, 0, None, 0);
    let wars = invariants::wars(cx.rng, 1.0 / 3.0, invariants::PLAYERS);
    let rows = [0usize, 1, 2, 3];
    invariants::toward(cx.st, players, PLAYER_TREATIES, &treaties, &rows, 4);
    let war_rows: Vec<Vec<i64>> = wars.iter().map(|r| r.iter().map(|b| i64::from(*b)).collect()).collect();
    invariants::toward(cx.st, players, PLAYER_AT_WAR, &war_rows, &rows, 1);
    for k in 0..PLAYERS {
        let off = PLAYER_SIZE * k;
        let mut capital = if cx.rng.random() < 0.8 { cx.rng.randrange_to(ncities) } else { M32 };
        // The unit's owner has its capital, a city of its own, as the AI's moves look it up unchecked
        // (unit_ai_naval_transport): a world city its.
        if k == q.owner && ncities != 0 && k != 0 {
            capital = cx.rng.randrange_to(ncities);
            cx.st.write(cities[capital as usize] + CITY_OWNER, &[k as u8]);
            cx.ctx.get_mut::<CityQuery>().unwrap().city_owners[capital as usize] = k;
        }
        cx.st.write32(players + off + 0x2C, capital);
        if let Some(g) = cx.places.get("players_capital") {
            cx.st.write32(g + off, capital);
        }
        cx.st.write(players + off + PLAYER_TREATIES, &dwords(&treaties[k as usize]));
        // A nuclear target's diplomatic value counts alliances against each player. These worlds start with no
        // such alliances.
        cx.st.write(players + off + ct::PLAYER_ALLIANCES, &[0; 4 * 32]);
        cx.st.write(players + off + ct::PLAYER_EMBARGOES, &[0; 4 * 32]);
        cx.st.write(players + off + ct::PLAYER_EMBASSY, &[0; 32]);
        cx.st.write(players + off + ct::PLAYER_SPY, &[0; 32]);
        if let Some(g) = cx.places.get("players_at_war") {
            cx.st.write(g + off, &wars[k as usize]);
        }
        if let Some(g) = cx.places.get("players_unknown_50").copied() {
            let bytes = choice_bytes(cx.rng, 1, &[0, 0, 1], 0x4C);
            cx.st.write(g + off, &bytes);
        }
        if let Some(g) = cx.places.get("players_race") {
            // The barbarians' race (RACE 0) is player 0's alone, as in every game (unit_queries' race_of).
            let race = cx.rng.randrange(1, uq::CIVS);
            cx.st.write32(g + off, if k == 0 { 0 } else { race });
        }
    }
    // The tiles each has discovered, which a tile it comes to see adds to.
    for k in 0..32 {
        let v = territory::tiles_discovered(cx.rng, &m);
        cx.st.write32(players + PLAYER_SIZE * k + territory::PLAYER_TILES_DISCOVERED, v);
    }
    let game = cx.places["game"];
    // The players in the game: several of those the world sets up, as a game has.
    cx.st.write32(game + GAME_PLAYERS, cx.rng.choice(&[0xF, 0xF, 0x7, 0x3, 0xB]));
    cx.st.write32(game + GAME_FLAG_SCORE, cx.rng.choice(&[0, 1, 10]));
    cx.st.write32(game + GAME_FLAG_GOLD, 0);
    // Its byte at 0x514, 1 from the constructor (game.h), and the setup's bool of the flags' respawn.
    let b514 = cx.rng.choice(&[0u8, 1]);
    cx.st.write(game + GAME_514, &[b514]);
    if b514 != 0 {
        ranges::reached(cx.st, Where::Address(game + GAME_514), Placed("game-flag-514"), 1);
    }
    if let Some(a) = cx.places.get("game_setup_respawn_flag") {
        cx.st.write32(*a, cx.rng.choice(&[0, 1, 1]));
    }
    // The RULE's shield cost in gold, which a building's sale divides by unchecked: never 0 in a game.
    cx.st.write32(cx.places["scenario_shield_cost_in_gold"], cx.rng.choice(&[1, 2, 3, 4]));
    if cx.places.contains_key("scenario_governments") {
        let mut govs = Sparse::new((GOVERNMENT_SIZE * GOVERNMENTS) as usize);
        for g in 0..GOVERNMENTS {
            let rng = &mut *cx.rng;
            let at = GOVERNMENT_SIZE * g;
            govs.put_u32((at + GOVERNMENT_POLICE) as usize, rng.choice(&[0, 0, 1, 3]));
            govs.put_u32((at + 0x1A0) as usize, rng.choice(&[0, 1, 2]));
            govs.put_u32((at + GOVERNMENT_WORKER_RATE) as usize, rng.choice(&[1, 1, 2, 3, 4]));
            // Its free units, in all and per town, city and metropolis, and its units' cost in gold, as the
            // stock rules' are.
            let free = [rng.choice(&[-1, 0]), rng.choice(&[0, 1, 2, 4]), rng.choice(&[0, 1, 2, 4]), rng.choice(&[0, 1, 2, 4]), rng.choice(&[1, 1, 2])];
            govs.put((at + GOVERNMENT_FREE_UNITS) as usize, &dwords(&free));
            // Its corruption (0 minimal to 5 communal), which the AI's value of a tile its city works asks
            // (ai_city_slots.cpp's ai_tile_value, catastrophic's 4 taking no shields or commerce).
            if TILE_VALUE_READERS.contains(&cx.ctx.function.as_str()) {
                let v = cx.rng.randrange_to(6);
                govs.put_u32((at + 0x18C) as usize, v);
            }
        }
        let a = place_sparse(cx, &govs)?;
        uq::scenario_array(cx, "governments", a, GOVERNMENTS);
    }
    // What a city's happiness, which a military unit's police change, reads as city_turn's worlds have it:
    // the rules it divides by and the players' counts of their buildings.
    for name in ["scenario_citizens_per_happy_face", "scenario_draft_turn_penalty", "scenario_hurry_turn_penalty"] {
        if let Some(a) = cx.places.get(name) {
            cx.st.write32(*a, cx.rng.choice(&[1, 2, 3, 20]));
        }
    }
    if cx.places.contains_key("scenario_citizens") {
        let data = ct::records(
            cx.rng,
            ct::CTZNS,
            ct::CTZN_SIZE,
            &mut [
                (ct::CTZN_LUXURY, &mut |rng: &mut Random, _| rng.choice(&[0, 0, 1])),
                (ct::CTZN_LUXURY + 4, &mut |rng: &mut Random, _| rng.choice(&[0, 0, 1])),
                (ct::CTZN_LUXURY + 8, &mut |rng: &mut Random, _| rng.choice(&[0, 0, 1])),
                (ct::CTZN_CORRUPTION, &mut |rng: &mut Random, _| rng.choice(&[0, 0, 1])),
                (ct::CTZN_CONSTRUCTION, &mut |rng: &mut Random, _| rng.choice(&[0, 1, 2])),
                (ct::CTZN_TECH, &mut |rng: &mut Random, _| if rng.random() < 0.7 { M32 } else { rng.randrange_to(TECHS) }),
            ],
        );
        let a = place_sparse(cx, &data)?;
        uq::scenario_array(cx, "citizens", a, ct::CTZNS);
    }
    let cities_now = city_query(cx.ctx);
    for city in &cities {
        ct::city_turn(cx, *city, false, 3, cities_now.n, cities_now.types)?;
    }
    if let Some(g) = cx.places.get("players_building_counts").copied() {
        let n = cities_now.n.max(1) as usize;
        for k in 0..PLAYERS {
            let bytes = choice_bytes(cx.rng, 2, &[0, 0, 1, 2], n);
            let counts = place(cx, &bytes)?;
            cx.st.write32(players + PLAYER_SIZE * k + PLAYER_BUILDING_COUNTS, counts);
            cx.st.write32(g + PLAYER_SIZE * k, counts);
        }
    }
    // The queues start empty, as the network object's reset leaves them. A random time in an unwritten slot
    // makes insertion shift thousands of nonexistent animations and copy their unset fields.
    if let Some(net) = cx.places.get("mp_object").copied() {
        for at in [0x3A268, 0x6A268] {
            cx.st.write_shared(net + at, EMPTY_QUEUE.clone());
        }
        cx.st.write_shared(net + MOVE_IDS, NO_MOVES.clone());
        if cx.rng.random() < 0.3 {
            let slot = cx.rng.randrange_to(4);
            let id = read32(cx.st, u + 0x20);
            cx.st.write32(net + MOVE_IDS + 4 * slot, id);
        }
    }
    // A pillage's message goes out by the network object's count of connections (0x2060, mp_send_pillage's at
    // 0x004757ae), a counter the session's reset clears and 0x00469439 adds 1 to.
    if cx.ctx.function == "unit_attack_tile" {
        if let Some(net) = cx.places.get("mp_object").copied() {
            let connections = cx.rng.randrange_to(5);
            cx.st.write32(net + 0x2060, connections);
        }
    }
    // A sacrifice adds to its owner's culture total (player.h's Culture), as territory's worlds have them.
    if cx.ctx.function == "unit_sacrifice" {
        for k in 0..32 {
            let total = if cx.rng.random() < 0.9 { cx.rng.choice(&[0, 0, 3, 10, 100]) } else { cx.rng.randrange_to(100000) };
            cx.st.write32(players + PLAYER_SIZE * k + territory::PLAYER_CULTURE_TOTAL, total);
        }
    }
    jobs(cx)?;
    air(cx)?;
    // The time scale that a new city's founding date is counted on.
    if uq::FOUND_WORLDS.iter().any(|k| cx.ctx.unit_kinds.contains(*k)) {
        dates::timescale(cx.rng, cx.st, cx.places, None);
    }
    cx.ctx.set(Move);
    let function = cx.ctx.function.clone();
    if function == "unit_set_state" && q.owner != 0 && on_map(&m, ux, uy) {
        cancel_group(cx, &q, &r, &m, u);
    }
    if function == "unit_start_science_age" {
        let id = id_of(&q, u);
        if 0 < id && id < PLAYERS {
            // The original compares the unit ID with the screen player's ID, rather than its owner, before
            // showing the leader's summary.
            cx.st.write32(cx.places["screen_player"], id);
        }
    }
    if function == "unit_find_transport" && !q.army {
        // Attacker, defender and settler boarding have separate capacity rules. Multiple strategy bits always
        // select the attacker first.
        let bit = cx.rng.choice(&[0, 1, 12, 13]);
        cx.st.write32(r.types + uq::TYPE_SIZE * q.unit_type + TYPE_STRATEGIES, 1 << bit);
    }
    if function == "unit_start_turn" && on_map(&m, ux, uy) && cx.rng.random() < 0.25 {
        // Jungle disease is only drawn for a fortified unit outside a container whose type costs no population.
        // Include that ordinary combination, and both sides of its one-in-1000 draw. The LCG's inverse seed below
        // advances to 0x10000 (fraction 1/32768), not a stubbed draw or a change to the game's chance.
        cx.st.write32(u + UNIT_STATE, 1);
        cx.st.write32(u + uq::UNIT_CONTAINER, M32);
        let t = r.types + uq::TYPE_SIZE * q.unit_type;
        cx.st.write32(t + TYPE_POPULATION_COST, 0);
        cx.st.write32(t + uq::TYPE_UNIT_CLASS, 0);
        let abilities = read32(cx.st, t + uq::TYPE_ABILITIES);
        cx.st.write32(t + uq::TYPE_ABILITIES, abilities & !((1 << SINKS_AT_SEA) | (1 << SINKS_IN_OCEAN)));
        let tile = uq::tile_of(&m, ux, uy);
        let terrain = read32(cx.st, tile + TILE_TERRAIN);
        cx.st.write32(tile + TILE_TERRAIN, terrain & !0xFF00 | JUNGLE << 12 | 2 << 8);
        if cx.rng.randrange_to(2) != 0 {
            cx.st.write32(cx.places["game"] + uq::GAME_RANDOM_STATE, uq::GAME_RANDOM_DRAWS_ZERO);
        }
    }
    if function == "unit_site_unclaimed" {
        // Settlers and their transports keep the tile selected by slot 0x60 in target_x/y. Constructor defaults
        // alone never exercise a claim's distance or the map's wrap at either edge.
        for other in q.stack.iter().chain(&q.near) {
            if read32(cx.st, other + uq::UNIT_OWNER) != q.owner {
                continue;
            }
            let t = r.types + uq::TYPE_SIZE * read32(cx.st, other + uq::UNIT_TYPE);
            let bit = cx.rng.choice(&[10, 13]);
            cx.st.write32(t + TYPE_STRATEGIES, 1 << bit);
            let (mut tx, ty) = match cx.rng.randrange_to(4) {
                0 => (ux, uy),
                1 => (0, 0),
                2 => (m.width - 1, m.height - 1),
                _ => (cx.rng.randrange_to(m.width), cx.rng.randrange_to(m.height)),
            };
            if on_map(&m, tx, ty) {
                tx = (tx & !1) | (ty & 1);
            }
            cx.st.write(other + 0xB8, &dwords(&[tx, ty]));
        }
    }
    if function == "unit_auto_trade_routes" && cx.rng.random() < 0.5 {
        routed_target(cx, &q, &m);
    }
    if !["found-unit", "found-owner", "found-city"].iter().any(|k| cx.ctx.unit_kinds.contains(*k)) {
        ai_turn(cx);
    }
    if uq::CREDIT_READERS.contains(&cx.ctx.function.as_str()) {
        uq::credit_reads(cx, r)?;
    }
    Ok(u)
}

/// The trade routes' one target of a world where another worker is already on its way to it: the unit
/// abroad, its owner's land on its landmass one tile, now and then the place of another city of its own, and
/// a worker of its owner building a road or railroad to it (players::route_workers_to's states 0x11 to 0x13
/// and 0x15). The automation's first passes skip a target a worker goes to and its second passes do not
/// (0x0046298f and 0x00462bec against 0x00462e5f and 0x004630a6), which only a world whose every target has
/// its worker shows. A worker builds its road to any tile of its owner's (unit_road_to_tile).
fn routed_target(cx: &mut Cx, q: &Query, m: &WorldMap) {
    let (ux, uy, owner) = (q.x, q.y, q.owner);
    if owner == 0 || !on_map(m, ux, uy) {
        return;
    }
    let here = uq::tile_of(m, ux, uy);
    let nearest = read32(cx.st, NEAREST_CITY);
    let cities = city_query(cx.ctx);
    let city_at = |st: &mut State, a: i64| read_shorts(st, a + CITY_X);
    let mut kept = vec![(ux, uy)];
    let mut held = vec![here];
    for a in &cities.cities {
        let (x, y) = city_at(cx.st, *a);
        kept.push((x, y));
        if *a == nearest && on_map(m, x, y) {
            held.push(uq::tile_of(m, x, y));
        }
    }
    let free: Vec<i64> = m.pool.iter().copied().filter(|t| !held.contains(t)).collect();
    if free.is_empty() {
        return;
    }
    let target = cx.rng.choice(&free);
    let others: Vec<i64> = m.pool.iter().copied().filter(|t| *t != target).collect();
    // Its one place: a tile of the map that neither the unit nor a city is on.
    let half = m.width >> 1;
    let place_of = |i: i64| {
        let y = i / half;
        ((i % half) * 2 + (y & 1), y)
    };
    let spots: Vec<i64> = (0..m.tiles.len() as i64).filter(|i| !kept.contains(&place_of(*i))).collect();
    if spots.is_empty() {
        return;
    }
    let spot = cx.rng.choice(&spots);
    let mut tiles = m.tiles.clone();
    for (i, t) in tiles.iter_mut().enumerate() {
        let i = i as i64;
        let now = if i == spot {
            target
        } else if *t == target {
            cx.rng.choice(&others)
        } else {
            continue;
        };
        *t = now;
        cx.st.write32(m.array + 4 * i, now);
    }
    if let Some(map) = cx.ctx.world_map.as_mut() {
        map.tiles = tiles;
    }
    // The rest of the land the others'.
    let abroad: Vec<i64> = (0..PLAYERS).filter(|k| *k != owner).collect();
    for t in m.pool.iter().chain([&m.dummy]) {
        if *t != target {
            let k = cx.rng.choice(&abroad);
            cx.st.write(t + TILE_TERRITORY, &[k as u8]);
        }
    }
    let landmass = read_u16(cx.st, here + TILE_LANDMASS);
    w16(cx.st, target + TILE_LANDMASS, landmass);
    cx.st.write(target + TILE_TERRITORY, &[owner as u8]);
    for k in 0..32 {
        w16(cx.st, target + TILE_CONNECTED + 2 * k, M32);
    }
    let (sx, sy) = place_of(spot);
    // Another of its cities there, never a player's capital but its own (invariants: a capital is its owner's).
    let players = cx.places["players"];
    let capitals: Vec<i64> = (0..PLAYERS).filter(|k| *k != owner).map(|k| read32(cx.st, players + PLAYER_SIZE * k + 0x2C)).collect();
    let movable: Vec<i64> = cities
        .listed
        .iter()
        .copied()
        .filter(|c| *c != cities.own && cities.cities[*c as usize] != nearest && !capitals.contains(c))
        .collect();
    if !movable.is_empty() && cx.rng.random() < 0.7 {
        let cid = cx.rng.choice(&movable);
        let a = cities.cities[cid as usize];
        cx.st.write(a + CITY_OWNER, &[owner as u8]);
        cx.st.write(a + CITY_X, &shorts(sx, sy));
        w16(cx.st, target + uq::TILE_CITY, cid);
        cx.st.write(target + 0x21, &[owner as u8]);
        // The city's tile is on its own network.
        w16(cx.st, target + TILE_CONNECTED + 2 * owner, cid);
        let at = cx.ctx.get_mut::<CityQuery>().expect("the world's cities");
        at.city_owners[cid as usize] = owner;
        at.city_tiles[cid as usize] = target;
    }
    // Its worker, a unit of the list that the world has around the unit.
    let list = cx.places["unit_list"];
    let list_slots = read32(cx.st, list + uq::LIST_SLOTS);
    let last = read32(cx.st, list + uq::LIST_LAST);
    let workers: Vec<i64> = q
        .stack
        .iter()
        .chain(&q.near)
        .copied()
        .filter(|v| {
            let id = id_of(q, *v);
            list_slots != 0 && last != M32 && id <= last && read32(cx.st, list_slots + 8 * id + 4) != 0
        })
        .collect();
    if workers.is_empty() || cx.rng.random() < 0.15 {
        return;
    }
    let v = cx.rng.choice(&workers);
    cx.st.write32(v + uq::UNIT_OWNER, owner);
    cx.st.write32(v + UNIT_STATE, cx.rng.choice(&[0x11, 0x12, 0x13, 0x15]));
    cx.st.write(v + UNIT_GOTO, &dwords(&[sx, sy]));
    let r = unit_rules(cx.ctx);
    let t = r.types + uq::TYPE_SIZE * read32(cx.st, v + uq::UNIT_TYPE) + TYPE_STRATEGIES;
    let strategies = read32(cx.st, t) | 1 << 12;
    cx.st.write32(t, strategies);
}

/// Cancelling a human group's go-to walks from its lead unit back through its escorters, sending leave-group
/// messages in a network game. Independent orders rarely make that combination together.
fn cancel_group(cx: &mut Cx, q: &Query, r: &UnitRules, m: &WorldMap, u: i64) {
    let (ux, uy) = (q.x, q.y);
    let own_type = r.types + uq::TYPE_SIZE * q.unit_type;
    let unit_list = cx.places["unit_list"];
    let list_slots = read32(cx.st, unit_list + uq::LIST_SLOTS);
    let last = read32(cx.st, unit_list + uq::LIST_LAST);
    let independent = |st: &mut State, v: i64| {
        if read32(st, v + UNIT_ESCORTEE) != M32 {
            return false;
        }
        let first = read32(st, v + UNIT_ESCORTERS_FIRST);
        read_bytes(st, first, (4 * uq::ESCORTER_SLOTS) as usize).iter().all(|b| *b == 0xFF)
    };
    let mut peers = Vec::new();
    for v in &q.stack {
        let v = *v;
        if read32(cx.st, v + uq::UNIT_OWNER) == q.owner
            && list_slots != 0
            && last != M32
            && id_of(q, v) <= last
            && read32(cx.st, list_slots + 8 * id_of(q, v) + 4) != 0
            && independent(cx.st, v)
            && read32(cx.st, v + uq::UNIT_CONTAINER) == M32
            && {
                let kind = read32(cx.st, v + uq::UNIT_TYPE);
                read32(cx.st, r.types + uq::TYPE_SIZE * kind + uq::TYPE_UNIT_CLASS) == 0
            }
        {
            peers.push(v);
        }
    }
    let mut destinations = Vec::new();
    for (n, (x, y)) in neighbours((ux & !1) | (uy & 1), uy).into_iter().enumerate() {
        if on_map(m, x, y) && read32(cx.st, uq::tile_of(m, x, y) + TILE_TERRAIN) >> 12 & 15 < 11 {
            destinations.push((n as u8 + 1, x, y));
        }
    }
    if peers.is_empty()
        || destinations.is_empty()
        || !independent(cx.st, u)
        || read32(cx.st, own_type + uq::TYPE_UNIT_CLASS) != 0
        || read32(cx.st, u + uq::UNIT_CONTAINER) != M32
        || read32(cx.st, uq::tile_of(m, ux, uy) + TILE_TERRAIN) >> 12 & 15 >= 11
    {
        return;
    }
    let peer = peers[0];
    let (direction, tx, ty) = destinations[0];
    let nx = (ux & !1) | (uy & 1);
    for v in all_units(q) {
        let (x, y) = read_place(cx.st, v + uq::UNIT_X);
        if (x >> 1, y) == (ux >> 1, uy) {
            cx.st.write32(v + uq::UNIT_X, nx);
        }
    }
    cx.ctx.get_mut::<Query>().unwrap().x = nx;
    cx.st.write32(u + UNIT_ESCORTEE, id_of(q, peer));
    let first = read32(cx.st, peer + UNIT_ESCORTERS_FIRST);
    cx.st.write32(first, id_of(q, u));
    for v in [u, peer] {
        cx.st.write32(v + UNIT_STATE, 0x10);
        cx.st.write32(v + UNIT_MOVES_USED, 0);
        cx.st.write(v + 0xB0, &dwords(&[tx, ty]));
        cx.st.write32(v + UNIT_PATH_LENGTH, 1);
        cx.st.write(v + UNIT_PATH, &[direction]);
    }
    cx.st.write(u + UNIT_GROUP_MOVE, &[1]);
    cx.st.write32(cx.places["screen_player"], q.owner);
    let game = cx.places["game"];
    for off in [unit_commands::GAME_HUMANS, GAME_PLAYERS] {
        let v = read32(cx.st, game + off) | 1 << q.owner;
        cx.st.write32(game + off, v);
    }
    cx.ctx.set(CancelGroup);
}

fn compatible_near(st: &mut State, r: &UnitRules, near: &[i64], selected: &[i64], class: i64) -> bool {
    for v in near {
        if selected.contains(v) {
            let kind = read32(st, v + uq::UNIT_TYPE);
            if read32(st, r.types + uq::TYPE_SIZE * kind + uq::TYPE_UNIT_CLASS) != class {
                return false;
            }
        }
    }
    true
}

/// Include idle, unhurt units whose AI must choose a new task.
fn ai_turn(cx: &mut Cx) {
    let name = cx.ctx.function.clone();
    if ![
        "unit_ai_move_terraformer", "unit_ai_defence", "unit_ai_offence", "unit_ai_carrier", "unit_ai_army", "unit_ai_naval_transport", "unit_ai_dispatch",
        "unit_ai_naval_power", "unit_ai_naval_missile", "unit_ai_escort", "unit_ai_barbarian",
    ]
    .contains(&name.as_str())
    {
        return;
    }
    let mut q = query(cx.ctx);
    let m = world_map(cx.ctx);
    let r = unit_rules(cx.ctx);
    let u = q.unit;
    // A pending path, damage and a captive each end many move functions before their search. Real turns also
    // start with none of those: keep that combination together instead of hoping independent draws do.
    let profile = cx.rng.randrange_to(4);
    cx.ctx.set(AiProfile(profile));
    let addresses: Vec<i64> = q.ids.iter().map(|e| e.0).collect();
    if ["unit_ai_move_terraformer", "unit_ai_naval_power", "unit_ai_defence", "unit_ai_offence"].contains(&name.as_str()) && profile < 3 && on_map(&m, q.x, q.y) {
        // The two x values in a staggered map's pair name one tile. Choose its valid parity without changing
        // its tile-unit chain.
        let (x, y) = (q.x, q.y);
        let nx = (x & !1) | (y & 1);
        for v in &addresses {
            let (vx, vy) = read_place(cx.st, v + uq::UNIT_X);
            if (vx >> 1, vy) == (x >> 1, y) {
                cx.st.write32(v + uq::UNIT_X, nx);
            }
        }
        q.x = nx;
        cx.ctx.get_mut::<Query>().unwrap().x = nx;
    }
    let mut selected = Vec::new();
    for v in &addresses {
        if read_place(cx.st, v + uq::UNIT_X) == (q.x, q.y) {
            selected.push(*v);
        }
    }
    cx.ctx.set(AiStack(selected.clone()));
    let mut allied = true;
    for v in &selected {
        if read32(cx.st, v + uq::UNIT_OWNER) != q.owner {
            allied = false;
            break;
        }
    }
    if profile < 3 {
        cx.st.write32(u + UNIT_PATH_LENGTH, 0);
        cx.st.write32(u + uq::UNIT_DAMAGE, 0);
        let status = read32(cx.st, u + UNIT_STATUS) & !4;
        cx.st.write32(u + UNIT_STATUS, status);
        cx.st.write(u + UNIT_CAPTIVE_RACE, &[0xFF]);
    }
    if profile == 0 {
        // No nearby enemy, aircraft still moving or escort to wait for: the stubbed predicates' false answers
        // lead to the new-task scan.
        cx.ctx.first_results = vec![0; 64];
        // A coast can have no transport at all. The find's pointer source must permit that case too, not merely
        // its random predicate.
        cx.st.write32(TRANSPORT, 0);
    }
    if name == "unit_ai_move_terraformer" && profile == 1 && !q.army && allied && compatible_near(cx.st, &r, &q.near, &selected, 0) {
        let mut workers = Vec::new();
        for i in 0..r.n {
            let t = r.types + uq::TYPE_SIZE * i;
            if read32(cx.st, t + uq::TYPE_UNIT_CLASS) == 0 && read32(cx.st, t + uq::TYPE_ABILITIES) & (1 << uq::ARMY) == 0 && read32(cx.st, t + TYPE_STRATEGIES) & (1 << 12) != 0 {
                workers.push(i);
            }
        }
        if !workers.is_empty() {
            q.unit_type = cx.rng.choice(&workers);
            cx.ctx.get_mut::<Query>().unwrap().unit_type = q.unit_type;
            cx.st.write32(r.types + uq::TYPE_SIZE * q.unit_type + TYPE_STRATEGIES, 1 << 12);
            own_selected(cx, &selected, &q);
            cx.ctx.set(AiHome(2));
            cx.ctx.set(WorkerRoad);
        }
    }
    let own_type = r.types + uq::TYPE_SIZE * q.unit_type;
    let land_here = read32(cx.st, own_type + uq::TYPE_UNIT_CLASS) == 0 || {
        let mut clear = true;
        for v in &q.near {
            if !selected.contains(v) && read32(cx.st, v + uq::UNIT_TYPE) == q.unit_type {
                clear = false;
                break;
            }
        }
        clear
    };
    if (name == "unit_ai_defence" || name == "unit_ai_offence") && profile < 3 && !q.army && allied && compatible_near(cx.st, &r, &q.near, &selected, 0) && land_here {
        // A garrison with several independent defenders may release one to search for a task. Random armies,
        // passengers and escorters otherwise leave every city with its last defender only.
        let t = own_type;
        cx.st.write32(t + TYPE_STRATEGIES, 1 << i64::from(name == "unit_ai_defence"));
        cx.st.write32(t + uq::TYPE_UNIT_CLASS, 0);
        let defence = read32(cx.st, t + uq::TYPE_DEFENCE).max(1);
        cx.st.write32(t + uq::TYPE_DEFENCE, defence);
        for v in all_units(&q) {
            cx.st.write32(v + UNIT_ESCORTEE, M32);
            let first = read32(cx.st, v + UNIT_ESCORTERS_FIRST);
            cx.st.write(first, &[0xFF; (4 * uq::ESCORTER_SLOTS) as usize]);
        }
        own_selected(cx, &selected, &q);
        cx.ctx.set(AiHome(2));
        if profile == 2 {
            // No early boarding or special mission need not mean every later task fails too: leave the later
            // searches independent.
            cx.ctx.first_results = vec![0; 8];
            cx.st.write32(TRANSPORT, 0);
        }
    }
    let tile = uq::tile_of(&m, q.x, q.y);
    if name == "unit_ai_naval_power"
        && (profile == 1 || profile == 2)
        && !q.army
        && allied
        && compatible_near(cx.st, &r, &q.near, &selected, 1)
        && read_bytes(cx.st, tile + uq::TILE_CITY, 2) == [0xFF, 0xFF]
        && read_bytes(cx.st, tile + TILE_BUILDING, 2) == [0xFF, 0xFF]
        && read32(cx.st, tile + TILE_OVERLAYS) & (AIRFIELD | RADAR | OUTPOST) == 0
    {
        let mut ships = Vec::new();
        for i in 0..r.n {
            let t = r.types + uq::TYPE_SIZE * i;
            if read32(cx.st, t + uq::TYPE_UNIT_CLASS) == 1 && read32(cx.st, t + uq::TYPE_ABILITIES) & (1 << uq::ARMY) == 0 {
                ships.push(i);
            }
        }
        if ships.is_empty() {
            return;
        }
        q.unit_type = cx.rng.choice(&ships);
        cx.ctx.get_mut::<Query>().unwrap().unit_type = q.unit_type;
        // A fleet can have no transport or carrier to escort. Its first virtual query returns the sea it is
        // actually sailing on.
        for i in 0..r.n {
            let at = r.types + uq::TYPE_SIZE * i + TYPE_STRATEGIES;
            let v = read32(cx.st, at) & !((1 << 10) | (1 << 11));
            cx.st.write32(at, v);
        }
        let t = r.types + uq::TYPE_SIZE * q.unit_type;
        cx.st.write32(t + TYPE_STRATEGIES, 1 << 8);
        // Naval combat compares armed ships. A pair of unarmed random types would give fighter_odds a zero
        // denominator.
        for field in [uq::TYPE_ATTACK, uq::TYPE_DEFENCE] {
            let v = read32(cx.st, t + field).max(1);
            cx.st.write32(t + field, v);
        }
        for v in &selected {
            cx.st.write32(v + uq::UNIT_TYPE, q.unit_type);
            cx.st.write32(v + uq::UNIT_CONTAINER, M32);
            cx.st.write32(v + uq::UNIT_DAMAGE, 0);
        }
        let sea = read_u16(cx.st, tile + TILE_LANDMASS);
        cx.ctx.first_results = vec![sea];
        cx.ctx.set(NavalSea(sea));
        cx.ctx.set(AiHome(11));
    }
    if name == "unit_ai_dispatch" {
        // A single strategy is the normal PRTO form. Multiple random bits otherwise almost always dispatch only
        // the lowest few strategies.
        let t = r.types + uq::TYPE_SIZE * q.unit_type;
        let v = if profile != 0 { 1 << cx.rng.randrange_to(20) } else { 0 };
        cx.st.write32(t + TYPE_STRATEGIES, v);
    }
}

/// The selected units of the owner's the type chosen, on no transport, unhurt.
fn own_selected(cx: &mut Cx, selected: &[i64], q: &Query) {
    for v in selected {
        if read32(cx.st, v + uq::UNIT_OWNER) == q.owner {
            cx.st.write32(v + uq::UNIT_TYPE, q.unit_type);
            cx.st.write32(v + uq::UNIT_CONTAINER, M32);
            cx.st.write32(v + uq::UNIT_DAMAGE, 0);
        }
    }
}

/// What the air missions and the units' life read beyond the moves' world: and the types' population costs,
/// small, kings and ships that sink, the players' counts of their units by type, a king's game, the selected
/// unit and the unit's tile at sea now and then.
fn air(cx: &mut Cx) -> R<()> {
    let q = query(cx.ctx);
    let r = unit_rules(cx.ctx);
    let players = cx.places["players"];
    for k in 0..PLAYERS {
        let bytes = choice_bytes(cx.rng, 2, &[0, 0, 1, 3], r.n as usize);
        let counts = place(cx, &bytes)?;
        cx.st.write32(players + PLAYER_SIZE * k + PLAYER_UNIT_TYPE_COUNTS, counts);
    }
    for t in 0..r.n {
        let at = r.types + uq::TYPE_SIZE * t;
        cx.st.write32(at + TYPE_POPULATION_COST, cx.rng.choice(&[0, 0, 1, 2]));
        // Kings, and ships that sink at sea or in the ocean, now and then.
        let mut abilities = read32(cx.st, at + uq::TYPE_ABILITIES);
        for b in [KING, SINKS_AT_SEA, SINKS_IN_OCEAN] {
            abilities = abilities & !(1 << b) | if cx.rng.random() < 0.2 { 1 << b } else { 0 };
        }
        cx.st.write32(at + uq::TYPE_ABILITIES, abilities);
        cx.st.write32(at + TYPE_AIR_DEFENCE, cx.rng.choice(&[0, 0, 1, 4]));
        // Its operational range, mostly small, else up to real games' largest, 16 (the recorded sessions' PRTO
        // records; the AI's walks of the tiles in a longer one outlast a state's block limit).
        let range = if cx.rng.random() < 0.95 { cx.rng.choice(&[0, 1, 4, 8]) } else { cx.rng.randrange_to(17) };
        cx.st.write32(at + TYPE_RANGE, range);
    }
    // A king's game now and then, the unit selected on the main screen, and its tile at sea, in the ocean or
    // in the jungle.
    let game = cx.places["game"] + unit_commands::GAME_FLAGS;
    let flags = read32(cx.st, game) | if cx.rng.random() < 0.3 { KING_GAMES } else { 0 };
    cx.st.write32(game, flags);
    if let Some(a) = cx.places.get("current_unit") {
        cx.st.write32(*a, if cx.rng.random() < 0.3 { q.unit } else { 0 });
    }
    let m = world_map(cx.ctx);
    if on_map(&m, q.x, q.y) && cx.rng.random() < 0.3 {
        let t = uq::tile_of(&m, q.x, q.y);
        let terrain = read32(cx.st, t + TILE_TERRAIN) & !0xF000;
        let v = terrain | cx.rng.choice(&[SEA_TERRAIN, OCEAN, JUNGLE]) << 12;
        cx.st.write32(t + TILE_TERRAIN, v);
        // Now and then of the air class: an air unit at sea is on a carrier.
        if cx.rng.random() < 0.3 {
            let own = read32(cx.st, q.unit + uq::UNIT_TYPE);
            cx.st.write32(r.types + uq::TYPE_SIZE * own + uq::TYPE_UNIT_CLASS, AIR_CLASS);
        }
    }
    let mut around = neighbours(q.x, q.y);
    around.push((q.x, q.y));
    for v in all_units(&q) {
        let status = read32(cx.st, v + UNIT_STATUS) & !RECON_OUT;
        let recon = cx.rng.random() < 0.3;
        cx.st.write32(v + UNIT_STATUS, status | if recon { RECON_OUT } else { 0 });
        if cx.rng.random() < 0.3 {
            cx.st.write32(v + UNIT_STATE, AIR_SUPERIORITY);
        }
        // The tile of its last air recon, with the status bit that it flew one (unit_air_recon, 0x005c74a0),
        // else none.
        let (x, y) = if recon { cx.rng.choice(&around) } else { (-1, -1) };
        cx.st.write(v + UNIT_RECON, &dwords(&[x, y]));
        if recon {
            ranges::reached(cx.st, Where::Address(v + UNIT_RECON), Placed("air-recon-tile"), 8);
        }
    }
    for name in ["scenario_air_intercept_chance", "scenario_stealth_intercept_chance"] {
        if let Some(a) = cx.places.get(name) {
            cx.st.write32(*a, cx.rng.choice(&[0, 50, 100, 100]));
        }
    }
    if let Some(a) = cx.places.get("flak_units").copied() {
        let first = cx.lay.place(cx.rng, 4 * FLAK_UNITS, 0)?;
        let n = cx.rng.randrange_to(FLAK_UNITS + 1);
        cx.st.write(a + 4, &dwords(&[first, first + 4 * n, first + 4 * FLAK_UNITS]));
    }
    Ok(())
}

/// A name in its 24 bytes, NUL-padded.
fn name_field(name: &[u8]) -> Vec<u8> {
    ljust(&name[..name.len().min(CITY_NAME_SIZE - 1)], CITY_NAME_SIZE)
}

/// What the founding of a city reads beyond the moves' world.
fn found(cx: &mut Cx) -> R<()> {
    // A new city's object and the city list's growth are blocks of operator new that the game never checks,
    // so no allocation fails (make_args).
    cx.ctx.allocations_hold = true;
    // The RULE's cities per army, which the AI's production choice divides by: 1 at least, as the editor
    // allows it.
    if let Some(a) = cx.places.get("scenario_cities_per_army") {
        cx.st.write32(*a, cx.rng.choice(&[1, 4, 4, 8]));
    }
    let cities_now = city_query(cx.ctx);
    // The other units of the world have the unit's vtable, with the upgrade (slot 0x44) that the AI's
    // management of a city calls on those in it.
    let q = query(cx.ctx);
    let u = q.unit;
    let at = read32(cx.st, u + UNIT_VTABLE);
    let mut words = read_bytes(cx.st, at, 4 * UNIT_SLOTS as usize);
    let upgrade = ct::UNIT_UPGRADE_SLOT as usize;
    words[upgrade..upgrade + 4].copy_from_slice(&le_words([entry(cx, "thiscall0")]));
    let vtable = place(cx, &words)?;
    for v in all_units(&q) {
        cx.st.write32(v + UNIT_VTABLE, vtable);
    }
    let (n, cities, players) = (cities_now.n, cities_now.cities.clone(), cx.places["players"]);
    cx.st.write32(cx.places["scenario_building_count"], n);
    // Made obsolete by the world's techs, whose known masks the game has.
    let techs = cx.places.get("scenario_tech_count").and_then(|a| cx.st.read_word32(*a)).unwrap_or(cq::KNOWN);
    let r = unit_rules(cx.ctx);
    let mut records = cq::buildings(cx.rng, n, techs, cities_now.goods, false, r.n);
    // The techs that the buildings and the unit types require: none or one of the world's TECH records
    // (finds()), whose eras the AI's strategic value of a resource reads.
    for i in 0..n {
        let tech = if cx.rng.random() < 0.6 { -1 } else { cx.rng.randrange_to(TECHS) };
        records.put_u32((cq::BUILDING_SIZE * i + BUILDING_REQUIRED_TECH) as usize, tech);
    }
    let a = place_sparse(cx, &records)?;
    uq::scenario_array(cx, "buildings", a, n);
    for t in uq::STARTING..r.n {
        let tech = if cx.rng.random() < 0.6 { M32 } else { cx.rng.randrange_to(TECHS) };
        cx.st.write32(r.types + uq::TYPE_SIZE * t + TYPE_REQUIRED_TECH, tech);
    }

    // The civilizations' lists of names, of one name at least: the next name's index is the remainder by their
    // count, which the original divides by unchecked (player_next_city_name), as no RACE record has none.
    let civs = read32(cx.st, cx.places["scenario_civilizations"]);
    for k in 0..uq::CIVS {
        let at = civs + CIV_SIZE * k;
        let count = cx.rng.choice(&[1, 2, 3, 3, 5]);
        let names: Vec<u8> = (0..count).flat_map(|_| name_field(cx.rng.choice(&LIST_NAMES))).collect();
        let a = place(cx, &names)?;
        cx.st.write32(at + CIV_CITY_NAMES, a);
        cx.st.write32(at + CIV_CITY_NAME_COUNT, count);
        // Its governor's settings and the improvements it never and often builds, as real games' civilizations
        // have them.
        let rng = &mut *cx.rng;
        let governor = [rng.choice(&[17, 21]), rng.choice(&[0, 0, 8, 32]), rng.choice(&[0, 2, 8, 0x7422])];
        cx.st.write(at + CIV_GOVERNOR, &dwords(&governor));
    }
    // Their vtable with the slot that the AI's attitude asks first (0x20), and the players' with the slots it
    // calls (city_turn's of the start of a turn), through which the nuclear targets reach it.
    let mut words: Vec<i64> = (0..ct::PLAYER_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    for (slot, guest) in ct::PLAYER_TURN_SLOTS {
        if cx.guests.contains_key(guest) {
            words[(slot / 4) as usize] = entry(cx, guest);
        }
    }
    let player_vtable = place(cx, &le_words(words))?;
    for k in 0..PLAYERS {
        cx.st.write32(players + PLAYER_SIZE * k, player_vtable);
    }
    let first = read32(cx.st, civs);
    let first = read32(cx.st, first);
    let mut words = vec![first];
    words.extend((0..CIV_VTABLE_SLOTS).map(|_| cx.rng.getrandbits(32)));
    words[CIV_ATTITUDE_SLOT / 4] = entry(cx, "civ_aggression");
    let vtable = place(cx, &le_words(words))?;
    for k in 0..uq::CIVS {
        cx.st.write32(civs + CIV_SIZE * k, vtable);
    }
    let race_global = cx.places["players_race"];
    let count_global = cx.places["players_city_count"];
    let points_global = cx.places["players_victory_points"];
    for k in 0..PLAYERS {
        let at = players + PLAYER_SIZE * k;
        // The barbarians' race (RACE 0) is player 0's alone, as in every game (unit_queries' race_of).
        let race = cx.rng.randrange(1, uq::CIVS);
        let race = if k == 0 { 0 } else { race };
        cx.st.write32(at + PLAYER_RACE, race);
        cx.st.write32(race_global + PLAYER_SIZE * k, race);
        // The index of its next name, which the names' remainder leaves at 0 or more (players::next_city_name),
        // past the list's count now and then, as a civilization of another list leaves it.
        cx.st.write32(at + PLAYER_NEXT_NAME, cx.rng.choice(&[0, 0, 1, 2, 3, 4, 6, 7, 11]));
        let count = cx.rng.choice(&[0, 1, 1, 1, 2, 6]);
        cx.st.write32(at + PLAYER_CITY_COUNT, count);
        cx.st.write32(count_global + PLAYER_SIZE * k, count);
        cx.st.write32(points_global + 4 + PLAYER_SIZE * k, cx.rng.choice(&[0, 0, 1]));
    }

    // The city list with room, its free slots on its free list; the cities' names, grace, timers (the vector of
    // none, of fewer than the buildings, as many or more) and specialists; the cities' vtable with the AI's unit
    // types, which the stub's new city (HUT_CITY) has too.
    // The unit's owner keeps its capital in the list, which the AI's moves look up unchecked
    // (unit_ai_naval_transport).
    let capital = read32(cx.st, players + PLAYER_SIZE * query(cx.ctx).owner + 0x2C);
    let items: Vec<i64> = cities.iter().enumerate().map(|(i, a)| if i as i64 != capital && cx.rng.random() < 0.1 { 0 } else { a + ITEM }).collect();
    list_of(cx, cx.places["city_list"], &items)?;
    // A city gone from the list leaves no tile in its area or on its tile (city_raze.cpp's raze: the tile's city
    // none, the tiles of its area none's), which the founding of a city there looks up (city_founding.cpp's
    // create_city, its area's city).
    let gone: Vec<i64> = (0..items.len() as i64).filter(|i| items[*i as usize] == 0).collect();
    if !gone.is_empty() {
        let m = world_map(cx.ctx);
        for t in m.pool.iter().chain([&m.dummy]) {
            for field in [TILE_AREA, uq::TILE_CITY] {
                let named = cx.st.read_written(t + field, 2).map(|b| i64::from(i16::from_le_bytes([b[0], b[1]])));
                if named.is_some_and(|v| gone.contains(&v)) {
                    w16(cx.st, t + field, M32);
                }
            }
        }
    }
    let vtable = city_vtable(cx, &[(BEST_UNIT_SLOT, "thiscall0"), (DEFENDER_SLOT, "thiscall2")])?;
    let hut = read32(cx.st, HUT_CITY);
    for a in cities.iter().chain([&hut]) {
        cx.st.write32(*a, vtable);
    }
    for a in &cities {
        let a = *a;
        cx.st.write(a + CITY_NAME, &name_field(cx.rng.choice(&CITY_NAMES)));
        cx.st.write32(a + CITY_GRACE, cx.rng.choice(&[0, 0, 1, 5, 10, -1]));
        // Its timers, one per BLDG record, in a block of its own.
        let first = place(cx, &vec![0; (4 * (n + 2)) as usize])?;
        let room = cx.rng.choice(&[0, 2]);
        cx.st.write(a + CITY_TIMERS, &dwords(&[first, first + 4 * n, first + 4 * (n + room)]));
        cx.st.write32(a + CITY_SPECIALISTS, cx.rng.choice(&[0, 0, 1, 3]));
    }
    cx.st.write32(cx.places["citizen_list_capacity"], cx.rng.choice(&[8, 8, 1, 3]));

    // The labels' table: the room's (unit_queries') and "New".
    let text_labels = cx.places["text_labels"];
    let labels = read32(cx.st, text_labels);
    let mut table = Sparse::new((LABELS_END - LABELS_FIRST) as usize);
    for o in [LABELS_FIRST, LABELS_FIRST + 4] {
        table.put_u32((o - LABELS_FIRST) as usize, read32(cx.st, labels + o));
    }
    let mut label = cx.rng.choice(&NEW_LABELS).to_vec();
    label.push(0);
    let label = place(cx, &label)?;
    for o in LABELS_NEW {
        table.put_u32((o - LABELS_FIRST) as usize, label);
    }
    let a = place_sparse(cx, &table)?;
    cx.st.write32(text_labels, a - LABELS_FIRST);

    // The DIFF records, their free units few, two of them above the third difficulty, where a defender comes;
    // the game's difficulty one of them, its preference of the capital's governor and its modes.
    let mut diffs = Sparse::new((uq::DIFF_SIZE * FOUND_DIFFS) as usize);
    for i in 0..FOUND_DIFFS {
        let at = uq::DIFF_SIZE * i;
        let rng = &mut *cx.rng;
        diffs.put_u32((at + uq::DIFF_BARBARIAN) as usize, rng.choice(&[0, 25, 50, 100]));
        let free: Vec<i64> = (0..4).map(|_| rng.choice(&[0, 0, 1, 2])).collect();
        diffs.put((at + DIFF_FREE_UNITS) as usize, &dwords(&free));
        let support = [rng.choice(&[0, 1, 4]), rng.choice(&[0, 1, 2])];
        diffs.put((at + uq::DIFF_FREE_SUPPORT) as usize, &dwords(&support));
        // The AI's trade rate, which only the margin of its deals reads (game_ai_trade_margin), as the install's
        // DIFF records have it.
        if cx.ctx.function == "game_ai_trade_margin" {
            let rate = real_biq::field_value(cx.rng, "DIFF", uq::DIFF_AI_TRADE_RATE as usize, 4, true, Some(100))?;
            diffs.put_u32((at + uq::DIFF_AI_TRADE_RATE) as usize, rate);
        }
    }
    let a = place_sparse(cx, &diffs)?;
    uq::scenario_array(cx, "difficulties", a, FOUND_DIFFS);
    let game = cx.places["game"];
    cx.st.write32(game + unit_commands::GAME_DIFFICULTY, cx.rng.randrange_to(FOUND_DIFFS));
    // The preferences of conquests.ini, as real games' players have them.
    let preferences = cx.rng.choice(&world::PREFERENCES) & !CAPITAL_GOVERNOR;
    let governor = cx.rng.random() < 0.5;
    cx.st.write32(game + GAME_PREFERENCES, preferences | if governor { CAPITAL_GOVERNOR } else { 0 });
    if !governor {
        ranges::reached(cx.st, Where::Address(game + GAME_PREFERENCES), Placed("governor-off"), 4);
    }
    let flags = read32(cx.st, game + unit_commands::GAME_FLAGS) & !(DEFENDED_GAMES | FLAG_GAMES);
    let mode = cx.rng.choice(&[0, 0, 0x400, 0x4000, 0x20000, DEFENDED_GAMES]);
    cx.st.write32(game + unit_commands::GAME_FLAGS, flags | mode);
    cx.st.write(cx.places["map"] + MAP_REPLAY_BYTE, &[cx.rng.choice(&[0, 0, 1])]);
    // The tiles' landmasses, of the game's few, and the game's and the players' counts of cities on each.
    let m = world_map(cx.ctx);
    for t in m.pool.iter().chain([&m.dummy]) {
        w16(cx.st, t + TILE_LANDMASS, cx.rng.randrange_to(LANDMASSES));
    }
    // The map's count of them (its fields' globals), by which the AI walks the players' arrays by landmass: the
    // count, or 0 and the range.
    if let Some(a) = cx.places.get("map_landmass_count").copied() {
        let by_count = cx.rng.random() < 0.5;
        cx.st.write_le(a, if by_count { LANDMASSES } else { 0 }, 2);
        cx.st.write32(cx.places["map_landmass_free_count"], 0);
        cx.st.write32(cx.places["map_landmass_last"], LANDMASSES - 1);
    }
    let bytes = choice_bytes(cx.rng, 4, &[0, 0, 1, 3], LANDMASSES as usize);
    let counts = place(cx, &bytes)?;
    cx.st.write32(game + GAME_PER_CONTINENT, counts);
    for k in 0..PLAYERS {
        let bytes = choice_bytes(cx.rng, 4, &[0, 0, 1, 3], LANDMASSES as usize);
        let counts = place(cx, &bytes)?;
        cx.st.write32(players + PLAYER_SIZE * k + PLAYER_CITIES_ON_LANDMASS, counts);
    }
    // What the AI's production choice reads of the players: their landmasses' flags and counts (0x1600, 0x1604,
    // whose bits 1 and 2 the naval power units read by sea), the copy of their cities on each in the players_
    // global, and their counts by improvement and unit type (0x15dc to 0x15f8); and what the AI's units read:
    // their city by landmass (0x1608, an id or -1) and the unit types' bombard ranges, the game's few.
    let types = r.n;
    let mut ids = Vec::with_capacity(cities.len());
    for a in &cities {
        ids.push(read32(cx.st, a + CITY_ID));
    }
    for t in 0..types {
        let at = r.types + uq::TYPE_SIZE * t;
        cx.st.write32(at + TYPE_BOMBARD_RANGE, cx.rng.choice(&[0, 1, 1, 2, 3]));
        // And what each type upgrades to, which the AI's production follows: a later type or none, so that the
        // chains end, as a PRTO record has. Keep the starting worker and defender available. An arbitrary upgrade
        // into a different strategy can leave no buildable defender.
        let later: Vec<i64> = if t >= uq::STARTING { (t + 1..types).collect() } else { Vec::new() };
        let to = if !later.is_empty() && cx.rng.random() < 0.5 { cx.rng.choice(&later) } else { M32 };
        cx.st.write32(at + TYPE_UPGRADE_TO, to);
    }
    let owners = city_query(cx.ctx).city_owners;
    for k in 0..PLAYERS {
        let at = players + PLAYER_SIZE * k;
        // A city's production weighs what this player pays all the others.
        let bytes = choice_bytes(cx.rng, 4, &[0, 0, 0, 3, 50], 32);
        cx.st.write(at + ct::PLAYER_E30, &bytes);
        let bytes = choice_bytes(cx.rng, 4, &[0, 0, 1, 2, 3], LANDMASSES as usize);
        let a = place(cx, &bytes)?;
        cx.st.write32(at + PLAYER_LANDMASS_FLAGS, a);
        let bytes = choice_bytes(cx.rng, 4, &[0, 0, 1, 3, 2, 4, 6], LANDMASSES as usize);
        let a = place(cx, &bytes)?;
        cx.st.write32(at + PLAYER_LANDMASS_FLAGS + 4, a);
        // Its targets by landmass (unknown_1608) are other players' cities, which a change of owner clears.
        let mut targets = vec![-1, -1];
        for ((i, o), a) in ids.iter().zip(&owners).zip(&cities) {
            if *o != k && on_its_tile(cx.st, &m, *a) {
                targets.push(*i);
            }
        }
        for off in [8, 12] {
            let chosen: Vec<i64> = (0..LANDMASSES).map(|_| cx.rng.choice(&targets)).collect();
            let a = place(cx, &dwords(&chosen))?;
            cx.st.write32(at + PLAYER_LANDMASS_FLAGS + off, a);
        }
        // and the fleet's: the copies of the arrays' addresses in the players_ globals.
        if let Some(g) = cx.places.get("players_cities_on_landmass").copied() {
            let v = read32(cx.st, at + PLAYER_CITIES_ON_LANDMASS);
            cx.st.write32(g + PLAYER_SIZE * k, v);
        }
        for (name, off) in [("players_unknown_1600", 0), ("players_unknown_1604", 4), ("players_unknown_1608", 8)] {
            if let Some(g) = cx.places.get(name).copied() {
                let v = read32(cx.st, at + PLAYER_LANDMASS_FLAGS + off);
                cx.st.write32(g + PLAYER_SIZE * k, v);
            }
        }
        for (off, count) in [(0x15DC, n), (0x15E0, n), (0x15E4, n), (0x15F0, types), (0x15F4, types), (0x15F8, types)] {
            let bytes = choice_bytes(cx.rng, 2, &[0, 0, 1, 2, 5], count.max(1) as usize);
            let a = place(cx, &bytes)?;
            cx.st.write32(at + off, a);
        }
        // Its arrays by GOOD record (player.h): the resources traded with each player (3 bytes each), mostly
        // none, and its spare copies.
        let goods = cities_now.goods.max(1) as usize;
        let bytes = choice_bytes(cx.rng, 1, &[0, 0, 0, 1], 0x60 * goods);
        let a = place(cx, &bytes)?;
        cx.st.write32(at + 0x1614, a);
        let bytes = choice_bytes(cx.rng, 1, &[0, 0, 1, 2], goods);
        let a = place(cx, &bytes)?;
        cx.st.write32(at + 0x1618, a);
    }
    // And the game's arrays by improvement and unit type (game.h, 0x4fc to 0x50c), of which the choice reads the
    // governor's categories of each: a bool, and masks of one category at least, as real games' have.
    for (off, count, size) in [(0x4FC, n, 1), (0x500, n, 4), (0x504, n, 4), (0x508, types, 4), (0x50C, types, 4)] {
        let mut bytes = Vec::new();
        for _ in 0..count.max(1) {
            let v = if size == 1 {
                cx.rng.randrange_to(2)
            } else {
                let few = uq::few(cx.rng, &[0, 1, 2, 3, 4], 0.3);
                few | 1 << cx.rng.randrange_to(5)
            };
            bytes.extend_from_slice(&v.to_le_bytes()[..size]);
        }
        let a = place(cx, &bytes)?;
        cx.st.write32(game + off, a);
    }
    // The map's continents, by landmass, and the players_ global's copy of their address: some below 11 and 75
    // tiles, the choice's thresholds.
    let records = continent_records(cx.rng, &[1, 10, 11, 74, 75, 300]);
    let continents = place_sparse(cx, &records)?;
    cx.st.write32(cx.places["map"] + MAP_CONTINENTS, continents);
    if let Some(a) = cx.places.get("map_continents") {
        cx.st.write32(*a, continents);
    }
    // The unit's byte of an animation, now and then none.
    assert!(uq::full(cx.ctx), "a found- world needs units as large as the game's (unit_queries.MOVE_WORLDS)");
    cx.st.write(u + 0x38D, &[cx.rng.choice(&[0, 1, 1])]);
    ai_turn(cx);
    if cx.ctx.get::<AiHome>().is_some() {
        ai_home(cx)?;
    }
    if cx.ctx.get::<NavalSea>().is_some() {
        naval_blockade(cx)?;
    }
    let function = cx.ctx.function.clone();
    if function == "unit_ai_move_terraformer" && cx.ctx.get::<AiProfile>().unwrap().0 < 3 {
        terraformer_turn(cx, &cities, players, r, u)?;
    }
    let targeting = ["unit_ai_nuke", "unit_ai_icbm", "unit_ai_nuke_value", "unit_ai_naval_missile"].contains(&function.as_str());
    if targeting {
        // Nuclear targeting asks attitude_toward, which compares the players' accumulated culture. A game with no
        // razed cities can have exactly the culture retained in these cities' records.
        for k in 0..PLAYERS {
            let mut total = 0;
            for city in &cities {
                total += read32(cx.st, city + CITY_CULTURE + 4 * k);
            }
            cx.st.write32(players + PLAYER_SIZE * k + PLAYER_CULTURE_TOTAL, total);
        }
    }
    if ["unit_ai_offence", "unit_ai_defence"].contains(&function.as_str()) {
        // An attacker or defender the AI moves has an attack: the AI weighs each tile it might take (ai_units.cpp's
        // eval_tile_vulnerability) by the battle's odds, which divide by the attack and the defender's defence
        // (fighter_odds, 0x004a11c1), so a game whose rules gave such a unit none crashes as it meets a unit of no
        // defence: a state the game crashes in rather than goes on from, which the tester cannot compare.
        // An army's are its units' (and an empty one has none: unit_queries' world).
        let q = query(cx.ctx);
        let at = unit_rules(cx.ctx).types + uq::TYPE_SIZE * q.unit_type + uq::TYPE_ATTACK;
        if !q.army && read32(cx.st, at) == 0 {
            cx.st.write32(at, 1);
        }
    }
    if (targeting || ["unit_ai_naval_power", "unit_ai_naval_transport", "unit_ai_offence", "unit_ai_defence"].contains(&function.as_str())) && cx.rng.random() < 0.75 {
        // At war with every other active player, the target's neighbours can all be enemies. Independent random
        // answers at every tile made that ordinary wartime case exponentially unlikely, and could even answer that
        // the unit was its own enemy.
        let global = cx.places.get("players_at_war").copied();
        for k in 0..32 {
            let row: Vec<u8> = (0..32).map(|b| u8::from(k != b && k < PLAYERS && b < PLAYERS)).collect();
            cx.st.write(players + PLAYER_SIZE * k + PLAYER_AT_WAR, &row);
            if let Some(g) = global {
                cx.st.write(g + PLAYER_SIZE * k, &row);
            }
        }
        let vtable = read32(cx.st, u);
        cx.st.write32(vtable + 0x3C, entry(cx, "unit_wartime_enemy"));
    }
    Ok(())
}

/// A worker's normal peacetime turn can reach its road and job choices instead of fleeing an enemy. Give its
/// nearest-city search an owned, listed city, as that search's owner filter does.
fn terraformer_turn(cx: &mut Cx, cities: &[i64], players: i64, r: UnitRules, u: i64) -> R<()> {
    let q = query(cx.ctx);
    let profile = cx.ctx.get::<AiProfile>().unwrap().0;
    let global = cx.places.get("players_at_war").copied();
    for k in 0..32 {
        cx.st.write(players + PLAYER_SIZE * k + PLAYER_AT_WAR, &[0; 32]);
        if let Some(g) = global {
            cx.st.write(g + PLAYER_SIZE * k, &[0; 32]);
        }
    }
    for i in 0..r.n {
        let at = r.types + uq::TYPE_SIZE * i + uq::TYPE_ABILITIES;
        let v = read32(cx.st, at) & !(1 << uq::HIDDEN);
        cx.st.write32(at, v);
    }
    let city_list = cx.places["city_list"];
    let list_slots = read32(cx.st, city_list + 4);
    let last = read32(cx.st, city_list + uq::LIST_LAST);
    let mut owned = Vec::new();
    for a in cities {
        if list_slots != 0 && read_u8(cx.st, a + CITY_OWNER) == q.owner && last != M32 {
            let id = read32(cx.st, a + CITY_ID);
            if id <= last && read32(cx.st, list_slots + 8 * id + 4) != 0 {
                owned.push(*a);
            }
        }
    }
    if !owned.is_empty() {
        let city = cx.rng.choice(&owned);
        cx.st.write32(NEAREST_CITY, city);
        let id = read32(cx.st, city + CITY_ID);
        cx.st.write32(u + UNIT_AI_CITY, cx.rng.choice(&[M32, id]));
        cx.st.write32(city + 0x250, if profile == 2 { 3 } else { 0 });
        let goods = city_query(cx.ctx).goods;
        if cx.ctx.get::<WorkerRoad>().is_some() && goods > 1 {
            worker_road(cx, &q, city, goods)?;
        }
    }
    if profile == 2 {
        // A scenario with only bonus resources has no trade-resource road to choose; a fed city then needs ordinary
        // improvements.
        let goods = read32(cx.st, cx.places["scenario_goods"]);
        for i in 0..GOODS_MAX {
            cx.st.write32(goods + ct::GOOD_SIZE * i + ct::GOOD_TYPE, 0);
        }
    }
    // Scenarios can make the road and railroad available from the start; those records use the ordinary
    // no-tech/no-resource values.
    let jobs_at = read32(cx.st, cx.places["scenario_worker_jobs"]);
    let k = cx.rng.randrange_to(JOBS + 1) as usize;
    for j in cx.rng.sample_indices(JOBS as usize, k) {
        cx.st.write(jobs_at + TFRM_SIZE * j as i64 + TFRM_TURNS + 4, &[0xFF; 12]);
    }
    Ok(())
}

/// A worker can already stand on the resource for the road it is choosing, next to its city's centre.
fn worker_road(cx: &mut Cx, q: &Query, city: i64, goods: i64) -> R<()> {
    let m = world_map(cx.ctx);
    let tile = uq::tile_of(&m, q.x, q.y);
    let occupied = occupied_places(cx);
    let candidates: Vec<(i64, i64)> = neighbours(q.x, q.y).into_iter().filter(|(x, y)| on_map(&m, *x, *y) && (x - y) & 1 == 0 && !occupied.contains(&(*x, *y))).collect();
    if candidates.is_empty() {
        return Ok(());
    }
    let (x, y) = cx.rng.choice(&candidates);
    let (old_x, old_y) = read_shorts(cx.st, city + CITY_X);
    let cid = read32(cx.st, city + CITY_ID);
    let old = uq::tile_of(&m, old_x, old_y);
    if read_bytes(cx.st, old + unit_commands::TILE_CITY, 2) == (cid as i16).to_le_bytes() {
        w16(cx.st, old + unit_commands::TILE_CITY, -1);
    }
    cx.st.write(city + CITY_X, &shorts(x, y));
    // A new land tile keeps this city at one coordinate; its old pool tile can name many unrelated positions.
    let mut data = world::world_tile(cx.rng, m.vtable);
    data.put_u32(TILE_TERRAIN as usize, 2 << 12 | 2 << 8);
    data.put_u32(uq::TILE_UNIT as usize, M32);
    let landmass = read_bytes(cx.st, tile + TILE_LANDMASS, 2);
    data.put_le(uq::TILE_CITY as usize, cid, 2);
    data.put_le(uq::TILE_CITY as usize + 2, -1, 2);
    data.put(uq::TILE_CITY as usize + 4, &landmass);
    for off in [TILE_OVERLAYS, TILE_FEATURES] {
        data.put_u32(off as usize, 0);
    }
    data.put_u32(TILE_RESOURCE as usize, M32);
    data.put(TILE_TERRITORY as usize, &[q.owner as u8]);
    data.put(0x21, &[q.owner as u8]);
    let at = place_sparse(cx, &data)?;
    add_tile(cx, (m.width >> 1) * y + (x >> 1), at);
    let cities_now = cx.ctx.get_mut::<CityQuery>().unwrap();
    let k = cities_now.cities.iter().position(|c| *c == city).unwrap();
    cities_now.city_tiles[k] = at;
    if cities_now.cities[cities_now.own as usize] == city {
        cities_now.x = x;
        cities_now.y = y;
    }
    let good = cx.rng.randrange(1, goods.min(4));
    cx.st.write32(tile + TILE_RESOURCE, good);
    let v = read32(cx.st, tile + TILE_OVERLAYS) & !3;
    cx.st.write32(tile + TILE_OVERLAYS, v);
    cx.st.write(tile + TILE_TERRITORY, &[q.owner as u8]);
    let v = read32(cx.st, city + 0x9C) & !(1 << good);
    cx.st.write32(city + 0x9C, v);
    Ok(())
}

/// The map's tile at `index` a new one, in the array and the pool.
fn add_tile(cx: &mut Cx, index: i64, tile: i64) {
    let m = cx.ctx.world_map.as_mut().unwrap();
    m.tiles[index as usize] = tile;
    m.pool.push(tile);
    cx.st.write32(m.array + 4 * index, tile);
}

/// Give the selected stack its own tile and exact-coordinate chain.
fn ai_home(cx: &mut Cx) -> R<()> {
    let q = query(cx.ctx);
    let m = world_map(cx.ctx);
    let old = uq::tile_of(&m, q.x, q.y);
    let mut data = Sparse::new(world::TILE.size as usize);
    // Copy initialized fields only; holes stay subject to the fill check.
    let end = old + data.len() as i64;
    for (at, chunk) in cx.st.writes() {
        let at = i64::from(at);
        let (lo, hi) = (at.max(old), (at + chunk.len() as i64).min(end));
        if lo < hi {
            data.put((lo - old) as usize, &chunk[(lo - at) as usize..(hi - at) as usize]);
        }
    }
    let terrain = cx.ctx.get::<AiHome>().unwrap().0;
    data.put_u32(TILE_TERRAIN as usize, terrain << 12 | terrain << 8);
    if terrain == 11 {
        data.put_u32(TILE_OVERLAYS as usize, 0);
        data.put_u32(TILE_FEATURES as usize, 0);
        data.put_le(TILE_TRIBE as usize, -1, 2);
    }
    let city_list = cx.places["city_list"];
    let city_slots = read32(cx.st, city_list + uq::LIST_SLOTS);
    let city_last = read32(cx.st, city_list + uq::LIST_LAST);
    let cities = city_query(cx.ctx).cities;
    let mut actual = None;
    if city_slots != 0 && city_last != M32 {
        for city in &cities {
            let id = read32(cx.st, city + CITY_ID);
            if id <= city_last && read32(cx.st, city_slots + 8 * id + 4) != 0 && read_shorts(cx.st, city + CITY_X) == (q.x, q.y) {
                actual = Some(*city);
                break;
            }
        }
    }
    match actual {
        None => data.put_le(uq::TILE_CITY as usize, -1, 2),
        Some(city) => {
            let id = read32(cx.st, city + CITY_ID);
            data.put_le(uq::TILE_CITY as usize, id, 2);
            data.put(0x21, &[read_u8(cx.st, city + CITY_OWNER) as u8]);
        }
    }
    let stack = &cx.ctx.get::<AiStack>().unwrap().0;
    let fleet: Vec<i64> = stack.iter().map(|v| id_of(&q, *v)).collect();
    let list_slots = read32(cx.st, cx.places["tile_units"] + uq::LIST_SLOTS);
    let (mut remaining, mut selected) = (Vec::new(), Vec::new());
    let mut head = read32(cx.st, old + uq::TILE_UNIT);
    while head != M32 {
        let index = head;
        let b = read_bytes(cx.st, list_slots + 8 * index, 8);
        head = i64::from(u32::from_le_bytes([b[0], b[1], b[2], b[3]]));
        let uid = i64::from(u32::from_le_bytes([b[4], b[5], b[6], b[7]]));
        if fleet.contains(&uid) {
            selected.push(index);
        } else {
            remaining.push(index);
        }
    }
    // Partition the existing nodes, preserving insertion order and one live slot per unit. Other tiles never
    // pointed into this chain.
    let chain = |st: &mut State, nodes: &[i64]| {
        for (k, index) in nodes.iter().enumerate() {
            st.write32(list_slots + 8 * index, nodes.get(k + 1).copied().unwrap_or(M32));
        }
        nodes.first().copied().unwrap_or(M32)
    };
    let head = chain(cx.st, &remaining);
    cx.st.write32(old + uq::TILE_UNIT, head);
    data.put_u32(uq::TILE_UNIT as usize, chain(cx.st, &selected));
    let tile = place_sparse(cx, &data)?;
    add_tile(cx, (m.width >> 1) * q.y + (q.x >> 1), tile);
    if let Some(city) = actual {
        let cities_now = cx.ctx.get_mut::<CityQuery>().unwrap();
        let k = cities_now.cities.iter().position(|c| *c == city).unwrap();
        cities_now.city_tiles[k] = tile;
    }
    Ok(())
}

/// Actual occupied coordinates, independent of the map's pool aliases.
fn occupied_places(cx: &mut Cx) -> Vec<(i64, i64)> {
    let q = query(cx.ctx);
    let m = world_map(cx.ctx);
    let mut occupied = Vec::new();
    for v in all_units(&q) {
        occupied.push(read_place(cx.st, v + uq::UNIT_X));
    }
    for city in city_query(cx.ctx).cities {
        occupied.push(read_shorts(cx.st, city + CITY_X));
    }
    for (_, buildings) in &cx.ctx.get::<Buildings>().unwrap().0 {
        for b in buildings {
            occupied.push((read_u16(cx.st, b + BUILDING_X), read_u16(cx.st, b + BUILDING_Y)));
        }
    }
    occupied.into_iter().filter(|(x, y)| on_map(&m, *x, *y)).map(|(x, y)| ((x & !1) | (y & 1), y)).collect()
}

/// A fleet's enemy target city with a harbour on its sea.
fn naval_blockade(cx: &mut Cx) -> R<()> {
    let q = query(cx.ctx);
    let cities_now = city_query(cx.ctx);
    let m = world_map(cx.ctx);
    if cities_now.n == 0 {
        return Ok(());
    }
    let sea = cx.ctx.get::<NavalSea>().unwrap().0;
    let city_list = cx.places["city_list"];
    let list_slots = read32(cx.st, city_list + 4);
    let last = read32(cx.st, city_list + uq::LIST_LAST);
    let mut targets = Vec::new();
    for city in &cities_now.cities {
        if list_slots != 0 && read_u8(cx.st, city + CITY_OWNER) != q.owner && on_its_tile(cx.st, &m, *city) && last != M32 {
            let id = read32(cx.st, city + CITY_ID);
            if id <= last && read32(cx.st, list_slots + 8 * id + 4) != 0 {
                targets.push(*city);
            }
        }
    }
    let occupied = occupied_places(cx);
    cx.rng.shuffle(&mut targets);
    for city in targets {
        let (city_x, city_y) = read_shorts(cx.st, city + CITY_X);
        let city_tile = uq::tile_of(&m, city_x, city_y);
        let land = read_u16(cx.st, city_tile + TILE_LANDMASS);
        if (city_x - city_y) & 1 != 0 || (city_x, city_y) == (q.x, q.y) || land == sea || read32(cx.st, city_tile + TILE_TERRAIN) >> 12 & 15 >= 11 {
            continue;
        }
        let coast: Vec<(i64, i64)> = neighbours(city_x, city_y).into_iter().filter(|(x, y)| on_map(&m, *x, *y) && !occupied.contains(&(*x, *y))).collect();
        if coast.is_empty() {
            continue;
        }
        // A fresh tile avoids changing every other map coordinate that shares a pool tile, or moving a city's or
        // a unit's existing tile.
        let (x, y) = cx.rng.choice(&coast);
        let mut data = world::world_tile(cx.rng, m.vtable);
        data.put_u32(TILE_TERRAIN as usize, 11 << 12 | 11 << 8);
        data.put_u32(uq::TILE_UNIT as usize, M32);
        data.put_le(uq::TILE_CITY as usize, -1, 2);
        data.put_le(uq::TILE_CITY as usize + 2, -1, 2);
        data.put_le(uq::TILE_CITY as usize + 4, sea, 2);
        data.put_u32(TILE_OVERLAYS as usize, 0);
        data.put_u32(TILE_FEATURES as usize, 0);
        data.put_u32(TILE_RESOURCE as usize, M32);
        data.put(TILE_TERRITORY as usize, &[read_u8(cx.st, city + CITY_OWNER) as u8]);
        let tile = place_sparse(cx, &data)?;
        add_tile(cx, (m.width >> 1) * y + (x >> 1), tile);
        let owner = cx.places["players"] + PLAYER_SIZE * q.owner;
        let flags = read32(cx.st, owner + PLAYER_LANDMASS_FLAGS);
        let v = read32(cx.st, flags + 4 * land) | 2;
        cx.st.write32(flags + 4 * land, v);
        let targets_at = read32(cx.st, owner + PLAYER_LANDMASS_FLAGS + 8);
        let id = read32(cx.st, city + CITY_ID);
        cx.st.write32(targets_at + 4 * land, id);
        // Its harbour permits the sea trade a fleet can cut off. Keep both copies of the city's actual improvements
        // in agreement.
        let rules = read32(cx.st, cx.places["scenario_buildings"]);
        cx.st.write32(rules + cq::BUILDING_FLAGS, 1 << 20);
        cx.st.write32(rules + cq::BUILDING_OBSOLETE_BY, M32);
        for off in [cq::CITY_IMPROVEMENTS, cq::CITY_IMPROVEMENTS_TOO] {
            let mut bits = read_bytes(cx.st, city + off, 32);
            bits[0] |= 1;
            cx.st.write(city + off, &bits);
        }
        break;
    }
    Ok(())
}

/// A value of the founding's kinds that take from a world.
fn found_value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    let found_at = cx.ctx.get::<Found>().unwrap_or_else(|| panic!("a {base} argument needs a found- world before it")).0;
    let q = query(cx.ctx);
    let cities = city_query(cx.ctx).cities;
    match base {
        "found-name" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[4.0, 1.0, 3.0, 1.0, 1.0]));
            if e == 0 {
                return Ok(0);
            }
            let swapped: Vec<u8> = if e == 3 {
                let city = cx.rng.choice(&cities);
                let field = read_bytes(cx.st, city + CITY_NAME, CITY_NAME_SIZE);
                field.iter().take_while(|b| **b != 0).map(|b| if b.is_ascii_uppercase() { b.to_ascii_lowercase() } else { b.to_ascii_uppercase() }).take(SCEN_CITY_NAME_SIZE - 1).collect()
            } else {
                Vec::new()
            };
            let name: &[u8] = match e {
                1 => b"",
                2 => b"Babylon",
                3 => &swapped,
                _ => b"A name filling the field",
            };
            scenario_city_name(cx, name)
        }
        "found-id" => {
            let lst = cx.places["city_list"];
            let last = read32(cx.st, lst + 0x10);
            let capacity = read32(cx.st, lst + 0x14);
            let last = if last == M32 { -1 } else { last };
            let list_slots = read32(cx.st, lst + 4);
            let mut items = Vec::new();
            if list_slots != 0 {
                for i in 0..last + 1 {
                    items.push(read32(cx.st, list_slots + 8 * i + 4));
                }
            }
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[8.0, 2.0, 2.0, 1.0, 1.0, 1.0, 1.0]));
            let free: Vec<i64> = (0..items.len() as i64).filter(|i| items[*i as usize] == 0).collect();
            let used: Vec<i64> = (0..items.len() as i64).filter(|i| items[*i as usize] != 0).collect();
            if e == 6 {
                // The list holds 512 cities: none is made, nothing reads the slots past its own, which hold none
                // here, but the list's slots and capacity are its last's (invariants::id_list).
                let n = 0x200 + read32(cx.st, lst + 0x0C);
                let mut words = Vec::new();
                for (i, item) in items.iter().enumerate() {
                    words.push(read32(cx.st, list_slots + 8 * i as i64));
                    words.push(*item);
                }
                let mut bytes = le_words(words);
                bytes.resize(bytes.len() + 8 * (n as usize - items.len()), 0);
                if list_slots != 0 {
                    let a = place(cx, &bytes)?;
                    cx.st.write32(lst + 4, a);
                    cx.st.write32(lst + 0x14, n);
                }
                cx.st.write32(lst + 0x10, n - 1);
                ranges::reached(cx.st, Where::Address(lst + 0x10), Placed("most-cities"), 8);
                return Ok(M32);
            }
            Ok(match e {
                0 => M32,
                1 if free.is_empty() => last + 1,
                1 => cx.rng.choice(&free),
                2 => last + 1,
                3 => last + 3,
                4 if used.is_empty() => 0,
                4 => cx.rng.choice(&used),
                _ => capacity + 1,
            } & M32)
        }
        "found-race" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[1.0, 2.0]));
            Ok(if e == 0 { M32 } else { cx.rng.randrange_to(uq::CIVS) })
        }
        "found-player" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[3.0, 1.0]));
            Ok(if e == 0 { q.owner } else { cx.rng.randrange(1, PLAYERS) })
        }
        "found-work-city" => {
            // The slot of the city that ai_work's searches of a job's work share (unit_ai_work_order): none at first,
            // which the order fills with the unit's city or its owner's nearest, then that city for the searches
            // after; the searches themselves get one, as the order gives them.
            // The order's city is the unit's own (ai_city, which it keeps from one turn to the next) or the nearest,
            // so mostly the nearest of its owner's here, which the searches' tiles and paths are around.
            let cities = city_query(cx.ctx);
            let own: Vec<i64> =
                cities.cities.iter().zip(&cities.city_owners).filter(|(_, o)| **o == q.owner).map(|(c, _)| *c).collect();
            let near = |city: &i64| {
                let (x, y) = read_shorts(cx.st, city + CITY_X);
                (x - q.x).abs().max((y - q.y).abs())
            };
            let nearest = own.iter().copied().min_by_key(near);
            let first = cx.ctx.function == "unit_ai_work_order" && edge.unwrap_or_else(|| pick(cx.rng, &[1.0, 1.0])) == 0;
            let city = match nearest {
                Some(n) if !first => if cx.rng.random() < 0.6 { n } else { cx.rng.choice(&own) },
                Some(_) => {
                    // The unit's city before the order looks for the nearest: one of its owner's now and then.
                    if cx.rng.random() < 0.4 {
                        let id = read32(cx.st, cx.rng.choice(&own) + CITY_ID);
                        cx.st.write32(q.unit + UNIT_AI_CITY, id);
                    }
                    0
                }
                None => 0,
            };
            // A worker that went to connect a resource stands on it: now and then a resource on the unit's tile, of the
            // world's goods, which the search of a road to it asks of.
            let m = world_map(cx.ctx);
            if matches!(cx.ctx.function.as_str(), "unit_ai_work_resource_route" | "unit_ai_work_order")
                && cities.goods > 0
                && on_map(&m, q.x, q.y)
                && cx.rng.random() < 0.3
            {
                let good = cx.rng.randrange_to(cities.goods.min(4));
                let tile = uq::tile_of(&m, q.x, q.y);
                cx.st.write32(tile + TILE_RESOURCE, good);
                cx.st.write(tile + TILE_TERRITORY, &[q.owner as u8]);
            }
            return place(cx, &le_words([city]));
        }
        "found-own-id" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[6.0, 1.0]));
            let id = read32(cx.st, found_at + 0x20);
            let other = cx.rng.randrange_to(8);
            Ok([id, other][e])
        }
        _ => {
            // found-turns: 10, or 1, as its two calls pass (0x00564faa's 1 or 10).
            let e = edge.unwrap_or_else(|| cx.rng.randrange_to(5) as usize);
            Ok([10, 1, 10, 1, 10][e])
        }
    }
}

/// A player's field where `players` has it, and at its named global.
fn capture_player(cx: &mut Cx, k: i64, field: (i64, &str), v: i64) {
    cx.st.write32(cx.places["players"] + PLAYER_SIZE * k + field.0, v);
    if let Some(g) = cx.places.get(field.1) {
        cx.st.write32(g + PLAYER_SIZE * k, v);
    }
}

/// The city's citizens (at least `least`), of the races mostly, with the fields a change of owner and their
/// resistance read, now and then an empty slot among them with `holes`; their addresses.
fn capture_citizens(cx: &mut Cx, city: i64, races: &[i64], least: i64, holes: bool) -> R<Vec<i64>> {
    let cid = read32(cx.st, city + CITY_ID);
    let count = cx.rng.randrange(least, ct::CITIZENS + 1);
    let block = if count != 0 { cx.lay.place(cx.rng, ct::CITIZEN_SIZE * count, 0)? } else { 0 };
    let mut items = Vec::new();
    // A civilization's race: no city's citizens are the barbarians' (0).
    let mut citizen_races: Vec<i64> = races.iter().copied().filter(|v| *v != 0).collect();
    if citizen_races.is_empty() {
        citizen_races.push(1);
    }
    for i in 0..count {
        let rng = &mut *cx.rng;
        let mut data = Sparse::new(ct::CITIZEN_SIZE as usize);
        let race = rng.choice(&citizen_races);
        // A bool, its tile of the city's 21, its mood, and its city, the city it is a citizen of.
        data.put(0x20, &[rng.choice(&[0, 0, 0, 1])]);
        data.put(0x21, &[rng.randrange_to(21) as u8]);
        data.put_u32(0x128, rng.choice(&[0, 1, 1, 2, 3, 4]));
        data.put_u32(0x130, rng.randrange_to(100));
        data.put_u32(0x134, cid);
        data.put_u32(0x138, i);
        data.put_u32(0x13C, rng.randrange_to(ct::CTZNS));
        data.put_u32(0x140, race);
        let owner_race = if rng.random() < 0.6 { M32 } else { rng.choice(races) };
        data.put_u32(0x144, owner_race);
        let owner_turn = if rng.random() < 0.6 { M32 } else { rng.randrange_to(100) };
        data.put_u32(0x148, owner_turn);
        cx.st.write_sparse(block + ct::CITIZEN_SIZE * i, &data);
        items.push(if holes && cx.rng.random() < 0.05 { 0 } else { block + ct::CITIZEN_SIZE * i + ITEM });
    }
    // Its slots to a capacity of the game's (8, doubled as it grows), and the list's vtable, which nothing here
    // reads.
    let mut capacity = 8;
    while capacity < count {
        capacity *= 2;
    }
    let list = slots(items.iter().map(|i| (-1, *i)).chain((0..capacity - count).map(|_| (-1, 0))));
    let list = place(cx, &list)?;
    let vtable = cx.lay.place(cx.rng, 0x20, 0)?;
    cx.st.write(city + ct::CITY_CITIZENS, &dwords(&[vtable, list, -1, 0, count - 1, capacity]));
    // Its population's count of citizens, which a razing makes a slave of each second of (city.h's
    // CityPopulation).
    if count != 0 {
        cx.st.write32(city + CITY_SIZE, count);
    }
    Ok(items.into_iter().filter(|i| *i != 0).map(|i| i - ITEM).collect())
}

/// What the taking of a city reads beyond the founding's world: a city of the world, its owner
/// and its taker, as the edge's kind of capture has them (CAPTURE_FIRST's).
fn capture(cx: &mut Cx, edge: Option<usize>) -> R<()> {
    let q = query(cx.ctx);
    let r = unit_rules(cx.ctx);
    let cities_now = city_query(cx.ctx);
    let (players, game) = (cx.places["players"], cx.places["game"]);
    // The network records name game players, including unused (-1) slots. Elimination walks all eight, even when
    // this world's loser has no slot.
    if let Some(records) = cx.places.get("mp_player_records").copied() {
        for slot in 1..9 {
            cx.st.write32(records + 0x63C * slot + 0x62C, cx.rng.choice(&[-1, 1, 2, 3]));
        }
    }
    let kind = edge.map_or_else(|| cx.rng.randrange_to(4), |e| e as i64);
    let taker = if kind == 0 { 0 } else { cx.rng.randrange(1, PLAYERS) };
    // The barbarians raid what they take (city_capture.cpp's capture_city returns at its raid), so the change of owner,
    // whose only caller that is, never has them take a city.
    let taker = if taker == 0 && cx.ctx.function == "player_do_capture_city" { cx.rng.randrange(1, PLAYERS) } else { taker };
    let losers: Vec<i64> = (1..PLAYERS).filter(|k| *k != taker).collect();
    let loser = cx.rng.choice(&losers);
    let cities = cities_now.cities.clone();
    let city = cx.rng.choice(&cities);
    let cid = read32(cx.st, city + CITY_ID);
    cx.st.write(city + CITY_OWNER, &[loser as u8]);
    // More cities of the loser now and then, which a new capital is chosen among.
    for other in &cities {
        if *other != city && cx.rng.random() < 0.4 {
            cx.st.write(other + CITY_OWNER, &[loser as u8]);
        }
    }

    // The players: their ids, governments, treasuries, counts of cities, the loser's capital mostly the city, their
    // custom names, relations, scores, spaceships and cities by landmass.
    let races: Vec<i64> = (0..PLAYERS).map(|k| read32(cx.st, players + PLAYER_SIZE * k + PLAYER_RACE)).collect();
    for k in 0..ALL_PLAYERS as i64 {
        cx.st.write32(players + PLAYER_SIZE * k + CAPTURE_ID.0, k);
    }
    let parts = cx.rng.choice(&[0, 2, 4, 10]);
    if let Some(a) = cx.places.get("scenario_spaceship_part_count") {
        cx.st.write32(*a, parts);
    }
    let mut landmass_cities: Vec<i64> = cities.iter().map(|c| read32(cx.st, c + CITY_ID)).collect();
    landmass_cities.push(M32);
    for k in 0..PLAYERS {
        let at = players + PLAYER_SIZE * k;
        capture_player(cx, k, CAPTURE_ID, k);
        capture_player(cx, k, CAPTURE_RACE, races[k as usize]);
        let government = cx.rng.randrange_to(GOVERNMENTS);
        capture_player(cx, k, CAPTURE_GOVERNMENT, government);
        let total = cx.rng.choice(&[0, 0, 1, 7, 100, 1000, 20000]);
        let key = cx.rng.randrange(-100, 100);
        capture_player(cx, k, CAPTURE_GOLD_KEY, key);
        capture_player(cx, k, CAPTURE_GOLD_REST, total - key);
        let count = cx.rng.choice(&[1, 1, 2, 3, 6]);
        capture_player(cx, k, CAPTURE_CITY_COUNT, count);
        if k == loser && cx.rng.random() < 0.4 {
            capture_player(cx, k, CAPTURE_CAPITAL, cid);
        }
        for off in [PLAYER_CUSTOM_NAME, PLAYER_CUSTOM_NOUN, PLAYER_CUSTOM_ADJECTIVE] {
            let text: &[u8] = if cx.rng.random() < 0.2 { b"Custom\0" } else { b"\0" };
            cx.st.write(at + off, text);
        }
        cx.st.write32(at + PLAYER_CUSTOM_GENDER, cx.rng.randrange_to(2));
        let relations = choice_bytes(cx.rng, 4, &[0, 0, 1, 3, 0x10], 32 * 19);
        cx.st.write(at + PLAYER_RELATIONS, &relations);
        for off in [PLAYER_SCORE, PLAYER_SCORE_3] {
            cx.st.write32(at + off, cx.rng.choice(&[0, 5, 100]));
        }
        cx.st.write32(at + PLAYER_LOST, cx.rng.choice(&[0, 0, 1, 2, 4]));
        let ship = choice_bytes(cx.rng, 2, &[0, 0, 1], parts.max(1) as usize);
        let a = place(cx, &ship)?;
        cx.st.write32(at + PLAYER_SPACESHIP, a);
        for off in [PLAYER_1608, PLAYER_160C] {
            let chosen: Vec<i64> = (0..LANDMASSES).map(|_| cx.rng.choice(&landmass_cities)).collect();
            let a = place(cx, &dwords(&chosen))?;
            cx.st.write32(at + off, a);
        }
    }
    let vtable = read32(cx.st, players);
    for slot in [KEEP_SLOT, CONVERT_SLOT] {
        cx.st.write32(vtable + slot, entry(cx, "thiscall1"));
    }

    // Who plays: the kind's person on the screen, the AI's capture of the screen player's city or of another's; the
    // players in the game mostly the four.
    let mut humans = cx.rng.getrandbits(PLAYERS as u32) & !1;
    let any = cx.rng.randrange_to(PLAYERS);
    let mut screen = cx.rng.choice(&[taker, loser, any]);
    match kind {
        1 => {
            humans |= 1 << taker;
            screen = taker;
        }
        2 => {
            humans = humans & !(1 << taker) | 1 << loser;
            screen = loser;
        }
        3 => {
            humans &= !(1 << taker);
            let others: Vec<i64> = (0..PLAYERS).filter(|k| *k != taker && *k != loser).collect();
            screen = cx.rng.choice(&others);
        }
        _ => {}
    }
    cx.st.write32(game + unit_commands::GAME_HUMANS, humans);
    if let Some(a) = cx.places.get("screen_player") {
        cx.st.write32(*a, screen);
    }
    // The taker and the loser in the game: a player out of it has no units nor cities (player_end.cpp's
    // check_elimination), and a goody hut that the taking's borders give the taker divides the game's cities by its
    // others (player_hut_outcome, 0x0055ba17), none where the loser's elimination leaves the taker alone in it.
    let in_game = if cx.rng.random() < 0.9 { 0xF } else { cx.rng.choice(&[0x7, 0xB, 0xD]) };
    cx.st.write32(game + GAME_PLAYERS, in_game | 1 << taker | 1 << loser);
    let flags = read32(cx.st, game + unit_commands::GAME_FLAGS) & !(SCORE_GAMES | ELIMINATION_GAMES | END_GAMES);
    let score = cx.rng.choice(&[0, 0, 0x2000, 0x20000, 0x4000]);
    let elimination = if cx.rng.random() < 0.4 { ELIMINATION_GAMES } else { 0 };
    let end = cx.rng.choice(&END_FLAGS);
    cx.st.write32(game + unit_commands::GAME_FLAGS, flags | score | elimination | end);
    // A player's end (player_end.cpp): the game's end not yet (-1) mostly, a game not of hotseat mostly, the last
    // player of the others' scores, the rules of placing kings and flag units; the players' scores, flags of a new
    // start, mobilization and wars.
    let end_kind = if cx.rng.random() < 0.8 { M32 } else { 6 };
    cx.st.write32(game + GAME_END_KIND, end_kind);
    let offline = if cx.rng.random() < 0.9 { 0 } else { 1 };
    cx.st.write(game + GAME_OFFLINE_MP, &[offline]);
    if offline != 0 {
        ranges::reached(cx.st, Where::Address(game + GAME_OFFLINE_MP), Placed("hotseat-game"), 1);
    }
    let last = cx.rng.choice(&[PLAYERS - 1, PLAYERS - 1, 1, 31]);
    cx.st.write32(game + GAME_LAST_PLAYER, last);
    if last == 31 {
        ranges::reached(cx.st, Where::Address(game + GAME_LAST_PLAYER), Placed("all-players"), 4);
    }
    for name in ["game_setup_auto_place_kings", "game_setup_place_captured_units"] {
        if let Some(a) = cx.places.get(name) {
            cx.st.write32(*a, cx.rng.choice(&[0, 1, 1]));
        }
    }
    let wars = invariants::wars(cx.rng, 1.0 / 2.0, ALL_PLAYERS);
    let mobilized_global = cx.places.get("players_mobilized").copied();
    let wars_global = cx.places.get("players_at_war").copied();
    for k in 0..PLAYERS {
        let at = players + PLAYER_SIZE * k;
        let rng = &mut *cx.rng;
        let score: f32 = rng.choice(&[0.0, 10.0, 25.5, 100.0]);
        cx.st.write(at + PLAYER_SCORE_FLOAT, &score.to_le_bytes());
        // Its flags, as real games' players have them (to 508), and its mobilization, a bool.
        let flags = rng.getrandbits(8) & 0xFC;
        let respawned = if rng.random() < 0.2 { PLAYER_RESPAWNED } else { 0 };
        cx.st.write32(at + PLAYER_FLAGS, flags & !PLAYER_RESPAWNED | respawned);
        let mobilized = rng.choice(&[0, 1, 1]);
        cx.st.write32(at + PLAYER_MOBILIZED, mobilized);
        cx.st.write(at + PLAYER_AT_WAR, &wars[k as usize]);
        if let Some(g) = mobilized_global {
            cx.st.write32(g + PLAYER_SIZE * k, mobilized);
        }
        if let Some(g) = wars_global {
            cx.st.write(g + PLAYER_SIZE * k, &wars[k as usize]);
        }
    }
    cx.st.write32(game + GAME_LOST_CITIES, cx.rng.choice(&[1, 2, 5]));
    cx.st.write32(game + GAME_CITY_POINTS, cx.rng.choice(&[0, 1, 3]));
    if let Some(a) = cx.places.get("game_setup_retain_culture") {
        cx.st.write(*a, &[cx.rng.choice(&[0, 1])]);
    }

    // The rules: the city levels, the governments' resettlement, the default citizen, the landmasses; the buildings'
    // names, links and culture; the civilizations' adjective and noun; the unit types that plunder.
    let sizes = [cx.rng.choice(&[1, 4, 6]), cx.rng.choice(&[8, 12]), 1000];
    let level_sizes = cx.places["scenario_city_level_max_size"];
    for (k, v) in sizes.iter().enumerate() {
        cx.st.write32(level_sizes + 4 * k as i64, *v);
    }
    if let Some(a) = cx.places.get("scenario_governments").copied() {
        let govs = read32(cx.st, a);
        for g in 0..GOVERNMENTS {
            cx.st.write32(govs + GOVERNMENT_SIZE * g + GOVERNMENT_RESETTLES, cx.rng.choice(&[0, 0, 0, 1]));
        }
    }
    if let Some(a) = cx.places.get("scenario").copied() {
        let default = cx.rng.randrange_to(ct::CTZNS);
        cx.st.write32(a + SCENARIO_DEFAULT_CITIZEN, default);
        if default != 0 {
            ranges::reached(cx.st, Where::Address(a + SCENARIO_DEFAULT_CITIZEN), RULE_RECORD, 4);
        }
    }
    if let Some(a) = cx.places.get("map_continents").copied() {
        let records = continent_records(cx.rng, &[1, 20, 21, 300]);
        let at = place_sparse(cx, &records)?;
        cx.st.write32(a, at);
    }
    let buildings_at = read32(cx.st, cx.places["scenario_buildings"]);
    for b in 0..cities_now.n {
        let at = buildings_at + cq::BUILDING_SIZE * b;
        cx.st.write(at + BUILDING_NAME, &name_field(format!("Wonder {b}").as_bytes()));
        cx.st.write(at + BUILDING_CIVILOPEDIA, &name_field(format!("BLDG_{b}").as_bytes()));
        cx.st.write32(at + BUILDING_CULTURE, cx.rng.choice(&[0, 0, 1, 3]));
    }
    let civs = read32(cx.st, cx.places["scenario_civilizations"]);
    let mut words: Vec<i64> = (0..CIV_VTABLE_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    let first = read32(cx.st, civs);
    words[0] = read32(cx.st, first);
    // Its adjective and noun: texts of the record (getter answers it), as a name getter gives one.
    words[CIV_ADJECTIVE_SLOT / 4] = entry(cx, "getter");
    words[CIV_NOUN_SLOT / 4] = entry(cx, "getter");
    let vtable = place(cx, &le_words(words))?;
    for k in 0..uq::CIVS {
        cx.st.write32(civs + CIV_SIZE * k, vtable);
        // Its leader's gender, which the texts of a taking choose by.
        cx.st.write32(civs + CIV_SIZE * k + CIV_LEADER_GENDER, cx.rng.choice(&[0, 0, 1]));
    }
    for t in 0..r.n {
        let base = r.types + uq::TYPE_SIZE * t;
        // The action's bit in its word (an action's id has its word in its top 4 bits, unit_type.h).
        let bit = PLUNDERS & 0x0FFFFFFF;
        let v = read32(cx.st, base + TYPE_SPECIAL_ACTIONS) & !bit;
        cx.st.write32(base + TYPE_SPECIAL_ACTIONS, v | if cx.rng.random() < 0.3 { bit } else { 0 });
        let v = read32(cx.st, base + TYPE_WORKER_ACTIONS) & !FOUNDS_CITIES;
        cx.st.write32(base + TYPE_WORKER_ACTIONS, v | if cx.rng.random() < 0.2 { FOUNDS_CITIES } else { 0 });
        let v = read32(cx.st, base + TYPE_STRATEGIES) & !FLAG_STRATEGY;
        cx.st.write32(base + TYPE_STRATEGIES, v | if cx.rng.random() < 0.3 { FLAG_STRATEGY } else { 0 });
    }

    // The city: its culture level (1 to 6, as above), size around the first, shields around the raid's ten,
    // name and citizens.
    cx.st.write32(city + CITY_LEVEL, cx.rng.choice(&[1, 2, 4, 6]));
    cx.st.write32(city + CITY_SIZE, cx.rng.choice(&[1, 1, 2, 5]));
    cx.st.write32(city + CITY_SHIELDS, cx.rng.choice(&[0, 5, 10, 11, 30]));
    // Every city's culture by player, mostly none of the taker's, as the taking of another reads it too.
    for c in &cities {
        let bytes = choice_bytes(cx.rng, 4, &[0, 0, 0, 3, 40], 32);
        cx.st.write(c + CITY_CULTURE, &bytes);
    }
    // Every city's animation and plague (city.h's CityCtpg: its DataIO, of its block of 0x20 to 0x2f, then as set up,
    // 1, 0 and year 1, else the year it caught it and its losses; the others free of it), which a taking keeps.
    for c in &cities {
        let c = *c;
        cx.st.write32(c + CITY_ANIMATION, cx.rng.choice(&[0, 0, 1, 2]));
        let ctpg = c + CITY_CTPG_28 - 0x28;
        let infected = if c == city { cx.rng.choice(&[0, 1]) } else { 0 };
        cx.st.write(ctpg + 4, &dwords(&[0, i64::from(u32::from_le_bytes(*b"CTPG")), 0x10, 0, ctpg + 0x20, ctpg + 0x2C]));
        let year = if infected != 0 { cx.rng.choice(&[-1000, 50, 1800]) } else { 1 };
        cx.st.write(ctpg + 0x1C, &dwords(&[1, 0, year]));
        cx.st.write(ctpg + 0x28, &[infected as u8]);
        let losses = if infected != 0 { cx.rng.choice(&[1, 2, 5]) } else { 0 };
        cx.st.write32(ctpg + 0x2C, losses);
        if infected != 0 && c == city {
            ranges::reached(cx.st, Where::Address(city + CITY_CTPG_28), Placed("plague-infected"), 1);
        }
    }
    cx.st.write(city + CITY_NAME, &name_field(cx.rng.choice(&CITY_NAMES)));
    // Its order, and its owner's counts of the improvements and units its cities order, which a razing lowers
    // (city_raze.cpp), at `players` and at their named globals.
    let order = cx.rng.choice(&[0, 1, 1, 2, 2]);
    let record = cx.rng.randrange_to(if order == 1 { cities_now.n } else { r.n }.max(1));
    cx.st.write(city + CITY_ORDER, &dwords(&[record, order]));
    for (name, off) in ORDERED {
        for k in 0..PLAYERS {
            let bytes = choice_bytes(cx.rng, 2, &[0, 1, 2, 7], cities_now.n.max(r.n).max(1) as usize);
            let counts = place(cx, &bytes)?;
            cx.st.write32(players + PLAYER_SIZE * k + off, counts);
            if let Some(g) = cx.places.get(name) {
                cx.st.write32(g + PLAYER_SIZE * k, counts);
            }
        }
    }
    // The loser's nearest city, which takes a city's unhappiness where its owner razes it: another of the world's.
    let others: Vec<i64> = cities.iter().copied().filter(|c| *c != city).collect();
    let nearest = if others.is_empty() { cx.rng.choice(&cities) } else { cx.rng.choice(&others) };
    cx.st.write32(NEAREST_CITY, nearest);
    // Now and then no one's units or territory on the map, where a player's end may start an AI anew.
    if cx.rng.random() < 0.3 {
        cx.st.write32(NO_OCCUPIERS, 1);
        let m = world_map(cx.ctx);
        for t in m.pool.iter().chain([&m.dummy]) {
            cx.st.write(t + TILE_TERRITORY, &[0]);
        }
    } else {
        cx.st.write32(NO_OCCUPIERS, 0);
    }
    let any = cx.rng.randrange_to(PLAYERS);
    let citizens = capture_citizens(cx, city, &[races[taker as usize], races[loser as usize], races[any as usize]], 1, false)?;
    for other in &cities {
        if *other != city {
            capture_citizens(cx, *other, &races, 1, true)?;
        }
    }

    // The units on its tile, mostly the loser's, some of them its city's, all with the unit's vtable.
    let (x, y) = read_shorts(cx.st, city + CITY_X);
    let vtable = read32(cx.st, q.unit + UNIT_VTABLE);
    for v in q.stack.iter().chain(&q.near).chain([&q.unit]) {
        let v = *v;
        cx.st.write32(v + UNIT_VTABLE, vtable);
        if cx.rng.random() < 0.5 {
            cx.st.write(v + uq::UNIT_X, &dwords(&[x, y]));
            let owner = if cx.rng.random() < 0.8 { loser } else { cx.rng.randrange_to(PLAYERS) };
            cx.st.write32(v + uq::UNIT_OWNER, owner);
        }
        let ai_city = if cx.rng.random() < 0.3 { cid } else { cx.rng.choice(&landmass_cities) };
        cx.st.write32(v + UNIT_AI_CITY, ai_city);
        // Its race, mostly the owner's (a new start's flag unit counts the loser's), and its captive's race, mostly
        // none.
        let race = if cx.rng.random() < 0.5 { races[loser as usize] } else { cx.rng.choice(&races) };
        cx.st.write32(v + UNIT_RACE, race);
        let captive = if cx.rng.random() < 0.7 { 0xFF } else { cx.rng.choice(&races) & 0xFF };
        cx.st.write(v + UNIT_CAPTIVE_RACE, &[captive as u8]);
    }
    cx.ctx.set(Capture { taker, loser, city, citizens, players: 0 });
    Ok(())
}

/// A value of the taking's kinds: a world's first, which makes it.
fn capture_value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    let first = ["capture-owner", "capture-loser", "capture-city", "capture-citizen"].contains(&base);
    if first && cx.ctx.get::<Capture>().is_none() {
        value_of(cx, "found-owner", None)?;
        capture(cx, if base == "capture-owner" { edge } else { None })?;
        // A city taken by force asks each citizen whether it resists (city_capture_citizens,
        // citizen_update_resistance), which looks up the citizen's city in the list: every city of the world
        // there, as a game's cities are.
        if matches!(cx.ctx.function.as_str(), "city_capture_citizens" | "player_capture_city" | "player_do_capture_city") {
            resistance_world(cx)?;
            let slots = read32(cx.st, cx.places["city_list"] + 4);
            for city in city_query(cx.ctx).cities {
                let cid = read32(cx.st, city + CITY_ID);
                cx.st.write(slots + 8 * cid, &le_words([-1, city + 0x1C]));
            }
        }
    }
    let (taker, loser, city) = {
        let cap = cx.ctx.get::<Capture>().unwrap_or_else(|| panic!("a {base} argument needs a capture world before it"));
        (cap.taker, cap.loser, cap.city)
    };
    let q = query(cx.ctx);
    let players = cx.places["players"];
    match base {
        "capture-owner" => {
            let k = if edge.is_some() || cx.rng.random() < 0.95 { taker } else { cx.rng.randrange_to(PLAYERS) };
            Ok(players + PLAYER_SIZE * k)
        }
        "capture-loser" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[9.0, 1.0]));
            // Now and then it lost its last city, which a player's end asks.
            if cx.rng.random() < 0.3 {
                capture_player(cx, loser, CAPTURE_CITY_COUNT, 0);
            }
            let at = players + PLAYER_SIZE * if e == 0 { loser } else { cx.rng.randrange_to(PLAYERS) };
            // Its turns since another took its capital (1 for the turn it lost it, else 0, as the games have them).
            cx.st.write32(at + PLAYER_CAPITAL_LOSS, cx.rng.choice(&[0, 0, 1]));
            // Every player's score (a float of the games' 0 to some 5800), which a player's end ranks the others by.
            for k in 0..32 {
                let score: f32 = cx.rng.choice(&[0.0, 0.0, 12.5, 250.75, 1830.0, 5000.0]);
                cx.st.write(players + PLAYER_SIZE * k + PLAYER_SCORE_FLOAT, &score.to_le_bytes());
            }
            Ok(at)
        }
        "capture-city" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[8.0, 1.0, 1.0]));
            let mut others: Vec<i64> = city_query(cx.ctx).cities.into_iter().filter(|c| *c != city).collect();
            if others.is_empty() {
                others.push(city);
            }
            let other = cx.rng.choice(&others);
            Ok([city, other, city][e])
        }
        "capture-unit" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[6.0, 2.0, 1.0]));
            let other = cx.rng.choice(&others_of(&q));
            Ok([q.unit, 0, other][e])
        }
        "capture-player" => {
            let cap = cx.ctx.get_mut::<Capture>().unwrap();
            let is_first = cap.players == 0;
            cap.players += 1;
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[8.0, 1.0, 1.0]));
            let (mine, theirs) = if is_first { (taker, loser) } else { (loser, taker) };
            let any = cx.rng.randrange_to(PLAYERS);
            Ok([mine, theirs, any][e])
        }
        _ => {
            // capture-citizen
            if matches!(cx.ctx.function.as_str(), "citizen_update_resistance" | "citizen_assimilate") {
                resistance_world(cx)?;
            }
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[1.0, 2.0]));
            let citizens = cx.ctx.get::<Capture>().unwrap().citizens.clone();
            let one = cx.rng.choice(&citizens);
            Ok([citizens[0], one][e])
        }
    }
}

/// What a citizen's resistance and assimilation read beyond a capture's world: the CULT records (the default
/// rules', the lowest's ratio and index the scenario's), the players' culture, the governments' assimilation and their resistance modifiers toward each other (GOVT's relations,
/// as many as the governments).
fn resistance_world(cx: &mut Cx) -> R<()> {
    // conquests.biq's CULT records, as a game of the default rules has them.
    let records: Vec<Vec<u8>> = real_biq::first_file_records("CULT").iter().map(|body| real_biq::memory("CULT", body)).collect();
    let bytes: Vec<u8> = records.iter().flatten().copied().collect();
    let a = place(cx, &bytes)?;
    uq::scenario_array(cx, "cultures", a, records.len() as i64);
    let ratio = |r: &Vec<u8>| i32::from_le_bytes([r[0x48], r[0x49], r[0x4A], r[0x4B]]) as i64;
    let lowest = (0..records.len()).min_by_key(|k| ratio(&records[*k])).map_or(-1, |k| k as i64);
    if let Some(&s) = cx.places.get("scenario") {
        let low = if lowest >= 0 { ratio(&records[lowest as usize]) } else { 0 };
        cx.st.write32(s + SCENARIO_LOWEST_CULTURE_RATIO, low);
        cx.st.write32(s + SCENARIO_LOWEST_CULTURE_RATIO + 4, lowest);
    }
    let players = cx.places["players"];
    let culture_global = cx.places.get("players_culture").copied();
    for k in 0..32 {
        let total = cx.rng.choice(&[0, 0, 5, 40, 100, 1000, 30000]);
        cx.st.write32(players + PLAYER_SIZE * k + PLAYER_CULTURE_TOTAL, total);
        if let Some(g) = culture_global {
            cx.st.write32(g + PLAYER_SIZE * k + 0x20, total);
        }
    }
    // Every player's government one of the records, and the city in the list, whose citizens the game walks.
    let government_global = cx.places.get(CAPTURE_GOVERNMENT.1).copied();
    for k in 0..32 {
        let g = cx.rng.randrange_to(GOVERNMENTS);
        cx.st.write32(players + PLAYER_SIZE * k + CAPTURE_GOVERNMENT.0, g);
        if let Some(at) = government_global {
            cx.st.write32(at + PLAYER_SIZE * k, g);
        }
    }
    // The players past the world's own, which a citizen's nation (race_player) can be: their counts of cities,
    // where the world leaves them (none of the list's are theirs).
    let count_global = cx.places.get(CAPTURE_CITY_COUNT.1).copied();
    for k in PLAYERS..32 {
        let count = cx.rng.choice(&[0, 0, 1, 3]);
        if cx.st.read_written(players + PLAYER_SIZE * k + CAPTURE_CITY_COUNT.0, 4).is_none() {
            cx.st.write32(players + PLAYER_SIZE * k + CAPTURE_CITY_COUNT.0, count);
        }
        if let Some(g) = count_global {
            if cx.st.read_written(g + PLAYER_SIZE * k, 4).is_none() {
                cx.st.write32(g + PLAYER_SIZE * k, count);
            }
        }
    }
    let city = cx.ctx.get::<Capture>().expect("a capture world").city;
    let cid = read32(cx.st, city + CITY_ID);
    let slots = read32(cx.st, cx.places["city_list"] + 4);
    cx.st.write(slots + 8 * cid, &le_words([-1, city + 0x1C]));
    if let Some(at) = cx.places.get("scenario_governments").copied() {
        let govs = read32(cx.st, at);
        for g in 0..GOVERNMENTS {
            let base = govs + GOVERNMENT_SIZE * g;
            cx.st.write32(base + GOVERNMENT_ASSIMILATION, cx.rng.choice(&[0, 1, 2, 3, 4]));
            let relations: Vec<i64> = (0..GOVERNMENTS).flat_map(|_| [0, 0, cx.rng.choice(&[-10, -5, 0, 0, 5])]).collect();
            let rows = place(cx, &le_words(relations))?;
            cx.st.write32(base + GOVERNMENT_RELATIONS, rows);
            // Their count, which the reader sets with the array (biq's GOVT reader), one per government.
            cx.st.write32(base + GOVERNMENT_RELATION_COUNT, GOVERNMENTS);
        }
    }
    Ok(())
}

/// A city of a capture's world with what the culture flip reads beyond it, as the edge's case has it; the city.
fn flip(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    value_of(cx, "found-owner", None)?;
    capture(cx, None)?;
    let (city, loser) = {
        let cap = cx.ctx.get::<Capture>().unwrap();
        (cap.city, cap.loser)
    };
    let cities = city_query(cx.ctx).cities;
    let (players, game) = (cx.places["players"], cx.places["game"]);
    let e = edge.unwrap_or_else(|| pick(cx.rng, &[1.0, 1.0, 1.0, 9.0]));
    // Now and then the strongest claims, whose draws the multipliers' least change shows in: the owner in disorder,
    // of no culture and without its capital last turn, no units quelling.
    let strong = e == 3 && cx.rng.random() < 0.4;
    // (A grace the game sets, 1 or 10, or one counted down from them.)
    let grace = if e == 0 {
        cx.rng.choice(&[1, 3, 10])
    } else if cx.rng.random() < 0.9 {
        0
    } else {
        cx.rng.choice(&[-1, -5])
    };
    cx.st.write32(city + CITY_GRACE, grace);
    let flags = read32(cx.st, game + unit_commands::GAME_FLAGS) & !FLIP_GAMES;
    cx.st.write32(game + unit_commands::GAME_FLAGS, flags | if e == 1 { 0 } else { FLIP_GAMES });
    // The capitals: the owner's another city of the world, mostly, or none (the city itself for its edge case); the
    // others' a city or none.
    let ids: Vec<i64> = cities.iter().map(|c| read32(cx.st, c + CITY_ID)).collect();
    let cid = read32(cx.st, city + CITY_ID);
    let mut others: Vec<i64> = ids.iter().copied().filter(|i| *i != cid).collect();
    if others.is_empty() {
        others.push(M32);
    }
    let difficulty_global = cx.places.get("players_difficulty").copied();
    let culture_global = cx.places.get("players_culture").copied();
    for k in 0..PLAYERS {
        let capital = if k == loser {
            if e == 2 {
                cid
            } else if cx.rng.random() < 0.85 {
                cx.rng.choice(&others)
            } else {
                M32
            }
        } else if cx.rng.random() < 0.85 {
            cx.rng.choice(&ids)
        } else {
            M32
        };
        capture_player(cx, k, CAPTURE_CAPITAL, capital);
        // Their difficulty, culture (mostly the owner's less than the others', which makes flips likelier; never
        // negative, as the owner's plus one is a divisor) and turns of a lost capital.
        let at = players + PLAYER_SIZE * k;
        let level = cx.rng.randrange_to(FOUND_DIFFS);
        let mut culture = if cx.rng.random() < 0.8 {
            if k == loser {
                cx.rng.choice(&[0, 0, 5, 40])
            } else {
                cx.rng.choice(&[40, 100, 1000])
            }
        } else {
            cx.rng.choice(&[0, 5, 40, 100, 1000, 100000])
        };
        if strong {
            culture = if k == loser { 0 } else { 1000 };
        }
        cx.st.write32(at + PLAYER_DIFFICULTY, level);
        cx.st.write32(at + PLAYER_CULTURE_TOTAL, culture);
        if let Some(g) = difficulty_global {
            cx.st.write32(g + PLAYER_SIZE * k, level);
        }
        if let Some(g) = culture_global {
            cx.st.write32(g + PLAYER_SIZE * k + 0x20, culture);
        }
        let loss = if strong { 1 } else { cx.rng.choice(&[0, 0, 0, 1]) };
        cx.st.write32(at + PLAYER_CAPITAL_LOSS, loss);
    }
    let diffs = read32(cx.st, cx.places["scenario_difficulties"]);
    for i in 0..FOUND_DIFFS {
        cx.st.write32(diffs + uq::DIFF_SIZE * i + DIFF_QUELLED, 1);
    }
    // Its disorder and celebration now and then, its culture by player mostly small, the players' others' above the
    // owner's now and then.
    let status = read32(cx.st, city + CITY_STATUS) & !3;
    let bits = if strong {
        1
    } else if cx.rng.random() < 0.5 {
        cx.rng.getrandbits(2)
    } else {
        0
    };
    cx.st.write32(city + CITY_STATUS, status | bits);
    let culture: Vec<i64> = (0..32)
        .map(|k| {
            if strong {
                if k == loser {
                    0
                } else {
                    10
                }
            } else {
                cx.rng.choice(&[0, 0, 1, 3, 10])
            }
        })
        .collect();
    cx.st.write(city + CITY_CULTURE, &dwords(&culture));
    // Its citizens mostly of the other players' races, some resisting, and the tiles around mostly theirs.
    let races: Vec<i64> = (0..PLAYERS).map(|k| read32(cx.st, players + PLAYER_SIZE * k + PLAYER_RACE)).collect();
    capture_citizens(cx, city, &races, 0, true)?;
    let m = world_map(cx.ctx);
    for t in m.pool.iter().chain([&m.dummy]) {
        let owner = if cx.rng.random() < 0.95 { cx.rng.randrange_to(PLAYERS) } else { cx.rng.randrange_to(32) };
        cx.st.write(t + TILE_TERRITORY, &[owner as u8]);
    }
    Ok(city)
}

/// A TERR record's landmark's yields (food, shields, commerce), bonuses (irrigation, mining, road), movement cost and
/// defence, as real rules' landmarks have them (tile_rules::terrains).
fn landmark(rng: &mut Random) -> [i64; 8] {
    [
        rng.randrange_to(4),
        rng.randrange_to(4),
        rng.randrange_to(3),
        rng.randrange_to(2),
        rng.randrange_to(3),
        rng.randrange_to(3),
        rng.choice(&[1, 1, 2, 3]),
        rng.choice(&[0, 10, 25, 50, 100]),
    ]
}

/// What the workers' jobs read beyond the moves' world.
fn jobs(cx: &mut Cx) -> R<()> {
    let q = query(cx.ctx);
    let r = unit_rules(cx.ctx);
    let m = world_map(cx.ctx);
    if cx.places.contains_key("scenario_terrains") {
        let mut terrs = Sparse::new((TERR_SIZE * TERRS) as usize);
        for k in 0..TERRS {
            let rng = &mut *cx.rng;
            let at = TERR_SIZE * k;
            // Its job, its movement costs and its bools (allow cities and colonies, impassable and impassable by
            // wheeled), as a TERR record has them.
            let job = rng.choice(&[M32, M32, TERRAIN_JOBS[0], TERRAIN_JOBS[1], TERRAIN_JOBS[2]]);
            terrs.put_u32((at + TERR_JOB) as usize, job);
            for cost in [TERR_MOVEMENT, TERR_LANDMARK_MOVEMENT] {
                terrs.put_u32((at + cost) as usize, rng.choice(&[1, 1, 2, 3]));
            }
            let a = rng.choice(&[0, 1, 1]);
            let b = rng.choice(&[0, 1, 1]);
            let c = rng.choice(&[0, 0, 0, 1]);
            let d = rng.choice(&[0, 0, 0, 1]);
            terrs.put_u32((at + TERR_CITIES) as usize, a | b << 8 | c << 16 | d << 24);
            terrs.put((at + TERR_ALLOW) as usize, &choice_bytes(rng, 1, &[0, 1, 1], 4));
            // Its bonuses and yields, as the constructor clamps them and real rules have them (tile_rules::terrains'),
            // which the AI's worth of a terraforming weighs.
            let yields = [
                (0x4C, rng.randrange_to(2)),
                (0x50, rng.randrange_to(3)),
                (0x54, rng.randrange_to(2)),
                (0x58, rng.choice(&[0, 10, 25, 50, 100])),
                (0x64, rng.randrange_to(4)),
                (0x68, rng.randrange_to(4)),
                (0x6C, rng.randrange_to(3)),
            ];
            for (off, v) in yields {
                terrs.put_u32((at + off) as usize, v);
            }
            // And its landmark's: whether it has one, and its yields, bonuses, movement cost and defence.
            terrs.put((at + 0x84) as usize, &[rng.choice(&[0, 0, 1])]);
            for (i, v) in landmark(rng).iter().enumerate() {
                terrs.put_u32((at + 0x88 + 4 * i as i64) as usize, *v);
            }
        }
        let a = place_sparse(cx, &terrs)?;
        uq::scenario_array(cx, "terrains", a, uq::TERRAINS);
    }
    if cx.places.contains_key("scenario_worker_jobs") {
        let mut tfrm = Sparse::new((TFRM_SIZE * JOBS) as usize);
        for j in 0..JOBS {
            let rng = &mut *cx.rng;
            let turns = rng.choice(&[1, 1, 2, 4, 10]);
            let tech = if rng.random() < 0.3 { M32 } else { rng.randrange_to(unit_commands::TECHS + 1) };
            let first = if rng.random() < 0.7 { M32 } else { rng.randrange_to(4) };
            let second = if rng.random() < 0.7 { M32 } else { rng.randrange_to(4) };
            tfrm.put((TFRM_SIZE * j + TFRM_TURNS) as usize, &dwords(&[turns, tech, first, second]));
        }
        let a = place_sparse(cx, &tfrm)?;
        uq::scenario_array(cx, "worker_jobs", a, JOBS);
    }
    // The map's words, which make_args writes over the map global's: its jobs' records (map.h's MapJob), whose
    // overlay bits the map's constructor gives, of those real games' maps have.
    let mut map_words = Vec::new();
    for j in 0..JOBS {
        let rng = &mut *cx.rng;
        let record = [
            rng.choice(&JOB_ADDS),
            rng.choice(&JOB_REMOVES),
            rng.choice(&[0, 0, 1, 16]),
            if rng.random() < 0.9 { j } else { rng.randrange_to(JOBS) },
            if rng.random() < 0.6 { M32 } else { j },
        ];
        for (k, v) in record.iter().enumerate() {
            map_words.push(((MAP_JOBS + MAP_JOB_SIZE * j) / 4 + k as i64, *v));
        }
    }
    let mut words: Vec<i64> = (0..MAP_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    words[(MAP_TILE_XY / 4) as usize] = entry(cx, "copy:map_tile_xy");
    words[(MAP_TILE_UNCHECKED / 4) as usize] = entry(cx, "copy:map_tile_unchecked");
    words[(MAP_REDRAW / 4) as usize] = entry(cx, "thiscall0");
    let vtable = place(cx, &le_words(words))?;
    map_words.push((0, vtable));
    cx.ctx.map_words = map_words;
    // Base terrains that TERR records have, the land's and the water's, and few overlays but the buildings', huts
    // and camps tiles() gave.
    let kept = HUT | CAMP | AIRFIELD | RADAR | OUTPOST;
    let (rng, st) = (&mut *cx.rng, &mut *cx.st);
    for t in m.pool.iter().chain([&m.dummy]) {
        let terrain = read32(st, t + TILE_TERRAIN) & !0xF00;
        st.write32(t + TILE_TERRAIN, terrain | rng.choice(&BASES) << 8);
        if rng.random() < 0.9 {
            let overlays = read32(st, t + TILE_OVERLAYS) & kept;
            let mut added = 0;
            for b in JOB_BITS {
                if b & !kept != 0 && rng.random() < 0.1 {
                    added += b;
                }
            }
            st.write32(t + TILE_OVERLAYS, overlays | added);
        }
    }
    // The unit's tile mostly without a city, its owner a person's half the time (the AI's moves are the others') and
    // the screen player's now and then.
    if on_map(&m, q.x, q.y) && rng.random() < 0.85 {
        w16(st, uq::tile_of(&m, q.x, q.y) + unit_commands::TILE_CITY, -1);
    }
    if rng.random() < 0.5 {
        let game = cx.places["game"] + unit_commands::GAME_HUMANS;
        let v = read32(st, game) | (1 << q.owner & !1);
        st.write32(game, v);
    }
    if let Some(a) = cx.places.get("screen_player") {
        if rng.random() < 0.5 {
            st.write32(*a, q.owner);
        }
    }
    // The types' worker strength: the reader's default, 1.0 for the terraformers and 0 for the others (unit_type_read).
    for t in 0..r.n {
        let v: f32 = rng.choice(&[1.0, 1.0, 0.0]);
        st.write(r.types + uq::TYPE_SIZE * t + TYPE_WORKER_STRENGTH, &v.to_le_bytes());
    }
    // The units at work: on a few jobs, some with their orders; the unit's tile now and then a forest, and its terrain's
    // record mostly naming one of them, as a job that changes the terrain.
    let work = [rng.choice(&TERRAIN_JOBS), rng.randrange_to(JOBS)];
    if on_map(&m, q.x, q.y) {
        let t = uq::tile_of(&m, q.x, q.y);
        let mut terrain = read32(st, t + TILE_TERRAIN);
        if rng.random() < 0.5 {
            terrain = terrain & !0xF000 | FOREST << 12;
            st.write32(t + TILE_TERRAIN, terrain);
            let features = read32(st, t + TILE_FEATURES);
            st.write32(t + TILE_FEATURES, if rng.random() < 0.7 { features & !HARVESTED } else { features });
        }
        if let Some(a) = cx.places.get("scenario_terrains") {
            if rng.random() < 0.7 {
                let records = read32(st, *a);
                st.write32(records + TERR_SIZE * (terrain >> 12 & 15) + TERR_JOB, work[0]);
            }
        }
    }
    let assigned = [work[0], work[1], M32];
    for v in all_units(&q) {
        let job = rng.choice(&assigned);
        st.write32(v + UNIT_JOB, job);
        st.write32(v + UNIT_JOB_PROGRESS, rng.choice(&[0, 1, 3, 10, 30]));
        st.write32(v + UNIT_MOVES_USED, rng.choice(&[0, 0, 3, 6, 9]));
        if job != M32 && rng.random() < 0.3 {
            st.write32(v + UNIT_STATE, job + 2);
        }
    }
    if let Some(a) = cx.places.get("scenario_forest_shields") {
        st.write32(*a, rng.choice(&[0, 10, 20]));
    }
    cx.ctx.set(Work(work[0]));
    Ok(())
}

/// What a job's checks ask of a world a job is asked of, as a worker's world mostly has it: the owner's techs known,
/// the screen player the owner, and (by move-x) the job's tile without a city.
fn job_world(cx: &mut Cx) {
    let q = query(cx.ctx);
    cx.ctx.set(JobTile);
    if cx.rng.random() < 0.7 {
        let known = read32(cx.st, cx.places["game"] + unit_commands::GAME_KNOWN);
        for t in 0..unit_commands::TECHS + 1 {
            let v = read32(cx.st, known + 4 * t) | 1 << q.owner;
            cx.st.write32(known + 4 * t, v);
        }
    }
    if let Some(a) = cx.places.get("screen_player") {
        if cx.rng.random() < 0.7 {
            cx.st.write32(*a, q.owner);
        }
    }
}

/// The map's tiles four of the pool, each of its own base terrain, laid so that the four tiles around each corner are
/// one of each: the case where a change of terrain keeps a new base terrain.
fn checkerboard(cx: &mut Cx) {
    let m = world_map(cx.ctx);
    if m.pool.len() < 4 {
        return;
    }
    let four = cx.rng.sample(&m.pool, 4);
    // Not coast, which the corners off the map count as.
    let bases: Vec<i64> = BASES.iter().copied().filter(|b| *b != 0xB).collect();
    let chosen = cx.rng.sample(&bases, 4);
    for (t, base) in four.iter().zip(&chosen) {
        let v = read32(cx.st, t + TILE_TERRAIN) & !0xF00 | base << 8;
        cx.st.write32(t + TILE_TERRAIN, v);
    }
    let half = m.width >> 1;
    let map = cx.ctx.world_map.as_mut().unwrap();
    for i in 0..m.tiles.len() as i64 {
        let y = i / half;
        let x = 2 * (i % half) + (y & 1);
        let t = four[(((x + y) >> 1 & 1) * 2 + ((x - y) >> 1 & 1)) as usize];
        map.tiles[i as usize] = t;
        cx.st.write32(m.array + 4 * i, t);
    }
}

/// Equal irrigation and mining yields, where the AI asks neighbours.
fn irrigation_tie(cx: &mut Cx) {
    if cx.ctx.function != "city_ai_prefers_irrigation" || cx.rng.random() >= 0.5 {
        return;
    }
    let m = world_map(cx.ctx);
    let mut points = Vec::new();
    for x in [0, m.width - 2] {
        let mut clear = true;
        for (dx, dy) in [(0i64, 0i64), (-1, -1), (1, -1), (-1, 1), (1, 1)] {
            let t = uq::tile_of(&m, (x + dx).rem_euclid(m.width), dy.rem_euclid(m.height));
            if read_bytes(cx.st, t + uq::TILE_CITY, 2) != [0xFF, 0xFF] {
                clear = false;
                break;
            }
        }
        if clear {
            points.push((x, 0));
        }
    }
    if points.is_empty() {
        return;
    }
    let records = read32(cx.st, cx.places["scenario_terrains"]);
    for k in 0..uq::TERRAINS {
        let at = records + TERR_SIZE * k;
        for (off, v) in [(0x4C, 1), (0x50, 1), (0x64, 2), (0x68, 1), (0x88, 2), (0x8C, 1), (0x94, 1), (0x98, 1)] {
            cx.st.write32(at + off, v);
        }
    }
    for t in m.pool.iter().chain([&m.dummy]) {
        let v = read32(cx.st, t + TILE_OVERLAYS) & !0xC;
        cx.st.write32(t + TILE_OVERLAYS, v);
        cx.st.write32(t + TILE_RESOURCE, M32);
    }
    let techs = read32(cx.st, cx.places["scenario_techs"]);
    let v = read32(cx.st, techs + unit_commands::TECH_FLAGS) | 2;
    cx.st.write32(techs + unit_commands::TECH_FLAGS, v);
    let known = read32(cx.st, cx.places["game"] + unit_commands::GAME_KNOWN);
    let v = read32(cx.st, known) | 0xF;
    cx.st.write32(known, v);
    let jobs_at = read32(cx.st, cx.places["scenario_worker_jobs"]);
    cx.st.write(jobs_at + TFRM_SIZE + 0x48, &[0xFF; 12]);
    for (i, v) in [8, 0, 0, 1, M32].into_iter().enumerate() {
        ct::set_map_word(cx.ctx, (MAP_JOBS + MAP_JOB_SIZE) / 4 + i as i64, v);
    }
    cx.st.write32(cx.places["scenario_food_per_citizen"], 2);
    // The mining stub and the worker-job check must agree with the rules: mining adds one and irrigation is allowed.
    // Keep those answers stable through the recursive calls, including an even-row map edge.
    cx.ctx.first_results = vec![1; 64];
    let (x, y) = cx.rng.choice(&points);
    cx.ctx.set(MoveTo(x, y));
}

/// The name of a city of a scenario's that the game founds: the field of a CITY record of the install's scenarios
/// (real_biq), as its reader leaves it, holding `name` (24 bytes fill it, its end the next field's bytes).
fn scenario_city_name(cx: &mut Cx, name: &[u8]) -> R<i64> {
    let (record, arrays) = cx.rng.choice_ref(&CITY_RECORDS);
    let mut record = record.clone();
    record[SCEN_CITY_NAME..SCEN_CITY_NAME + SCEN_CITY_NAME_SIZE].copy_from_slice(&ljust(name, SCEN_CITY_NAME_SIZE));
    let a = place(cx, &record)?;
    // (The reader allocates the array for a count of 0 too.)
    let ints = arrays.first().map_or(&[][..], |v| v.as_slice());
    let built = if ints.is_empty() { place(cx, &[0; 4])? } else { place(cx, &dwords(ints))? };
    cx.st.write32(a + SCEN_CITY_BUILDINGS, built);
    Ok(a + SCEN_CITY_NAME as i64)
}

/// A value of one of KINDS, with the edge'th case in edge states.
/// The city as a game holds it for its citizens' assignment. Its default citizen (the scenario's
/// default_citizen, 0x85c) makes no luxury, research or tax, as the specialists' choice takes the CTZN of
/// the most and make_specialist refuses the default one. Now and then it has idle citizens (their tile
/// byte 0) and no tile left to work (every tile of the world's pool its area), as a city has whose area
/// is full, or tiles left (none's) that its start of work puts them on.
fn assigned_city(cx: &mut Cx, city: i64) {
    if let (Some(&records), Some(&scenario)) = (cx.places.get("scenario_citizens"), cx.places.get("scenario")) {
        let records = read32(cx.st, records);
        let default = read32(cx.st, scenario + 0x85C);
        if records != 0 && default >= 0 {
            cx.st.write(records + 0x80 * default + 0x6C, &[0; 12]);
        }
    }
    if cx.rng.random() < 0.6 {
        return;
    }
    let m = world_map(cx.ctx);
    let id = read32(cx.st, city + 0x20);
    let free = cx.rng.random() < 0.5;
    for t in m.pool.iter().chain([&m.dummy]) {
        let area = if free && cx.rng.random() < 0.5 { M32 } else { id };
        cx.st.write_le(*t + TILE_AREA, area, 2);
    }
    let slots = read32(cx.st, city + 0xE0);
    let last = read32(cx.st, city + 0xEC);
    if slots == 0 {
        return;
    }
    for i in 0..=last {
        let item = read32(cx.st, slots + 8 * i + 4);
        if item != 0 && cx.rng.random() < 0.4 {
            cx.st.write(item - 0x1C + 0x21, &[0]);
        }
    }
}

/// Other cities of the city's owner building wonders (great or small, a reducer of corruption now and
/// then), with fewer shields toward them than the city has, which city_ai_take_wonder takes over.
fn wonders_elsewhere(cx: &mut Cx, city: i64) {
    let q = city_query(cx.ctx);
    let records = read32(cx.st, cx.places["scenario_buildings"]);
    let n = read32(cx.st, cx.places["scenario_building_count"]);
    let Some(own) = q.cities.iter().position(|c| *c == city) else { return };
    if records == 0 || n <= 0 {
        return;
    }
    cx.st.write32(city + cq::CITY_SHIELDS, cx.rng.randrange(20, 300));
    for (i, other) in q.cities.iter().enumerate() {
        if *other == city || q.city_owners[i] != q.city_owners[own] || cx.rng.random() < 0.3 {
            continue;
        }
        let b = cx.rng.randrange_to(n);
        let at = records + cq::BUILDING_SIZE * b;
        cx.st.write32(at + cq::BUILDING_CHARACTERISTICS, cx.rng.choice(&[4, 8]));
        cx.st.write32(at + cq::BUILDING_SMALL_WONDER_FLAGS, cx.rng.choice(&[0, 0, 0x20]));
        cx.st.write32(at + cq::BUILDING_COST, cx.rng.randrange(10, 60));
        cx.st.write32(other + 0x4C, b);
        cx.st.write32(other + 0x50, 1);
        cx.st.write32(other + cq::CITY_SHIELDS, cx.rng.randrange(0, 20));
        cx.st.write32(other + 0x3B8, 0);
    }
}

pub fn value_of(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    match base {
        "production-city" => {
            let city = value_of(cx, "found-city", edge.map(|e| e % 2))?;
            let cities_now = city_query(cx.ctx);
            // Include cities and metropolises, with their citizens: the movement worlds' few citizens otherwise
            // exercise only town production.
            ct::city_turn(cx, city, false, 20, cities_now.n, cities_now.types)?;
            let r = unit_rules(cx.ctx);
            // Movement worlds can turn all of their types into transports or aircraft. A production world also needs
            // the scenario's basic worker and defender, which a city can always choose.
            for i in 0..uq::STARTING {
                let t = r.types + uq::TYPE_SIZE * i;
                let abilities = read32(cx.st, t + uq::TYPE_ABILITIES);
                cx.st.write32(t + uq::TYPE_ABILITIES, abilities & !uq::ALWAYS_EXCLUDED);
                cx.st.write32(t + uq::TYPE_UNIT_CLASS, 0);
                cx.st.write32(t + uq::TYPE_UPGRADE_TO, M32);
                cx.st.write(t + uq::TYPE_RESOURCES, &[0xFF; 12]);
                if i == 1 {
                    let v = read32(cx.st, t + TYPE_STRATEGIES) | uq::AI_DEFENCE;
                    cx.st.write32(t + TYPE_STRATEGIES, v);
                }
            }
            let players = cx.places["players"];
            for k in 0..PLAYERS {
                let at = players + PLAYER_SIZE * k + 0x130C;
                let v = cx.rng.randrange_to(2);
                cx.st.write32(at, v);
                if v != 0 {
                    ranges::reached(cx.st, Where::Address(at), Placed("network-builds-on"), 1);
                }
            }
            // The sea lookup callbacks return the first three landmasses. Put a large sea among them, so naval
            // production is exercised too.
            let records = continent_records(cx.rng, &[1, 75, 300, 10, 11, 74]);
            let continents = place_sparse(cx, &records)?;
            cx.st.write32(cx.places["map"] + MAP_CONTINENTS, continents);
            if let Some(a) = cx.places.get("map_continents") {
                cx.st.write32(*a, continents);
            }
            return Ok(city);
        }
        "leader-unit" => {
            let v = value_of(cx, "found-unit", edge)?;
            cx.st.write(LEADER_ORDER, &dwords(&[v, LEADER_ORDER_KIND]));
            return Ok(v);
        }
        "air-defence-unit" => {
            // A found-unit of the air defence's strategy (7), which the AI's dispatch gives that move, and whose count
            // of such units where it stands divides.
            let v = value_of(cx, "found-unit", edge)?;
            let (r, q) = (unit_rules(cx.ctx), query(cx.ctx));
            let t = r.types + uq::TYPE_SIZE * q.unit_type + TYPE_STRATEGIES;
            let bits = read32(cx.st, t) | 1 << AIR_DEFENCE;
            cx.st.write32(t, bits);
            return Ok(v);
        }
        "found-unit" | "found-owner" | "found-city" | "found-tile" | "found-game" | "found-map" => {
            let inner = match base {
                "found-unit" => "move-unit",
                "found-owner" => "move-owner",
                "found-tile" => "move-tile",
                "found-game" => "move-game",
                "found-map" => "move-map",
                _ => "move-city",
            };
            let mut v = value_of(cx, inner, edge)?;
            found(cx)?;
            // The AI's offence asks of its best target's tile whether it is its owner's target city of the
            // landmass (tile_is_landmass_city): half the time a city's tile.
            let city_tiles = city_query(cx.ctx).city_tiles.clone();
            if base == "found-tile" && !city_tiles.is_empty() && cx.rng.random() < 0.5 {
                v = cx.rng.choice(&city_tiles);
            }
            let at = if base == "found-city" { v } else { city_query(cx.ctx).cities[0] };
            cx.ctx.set(Found(at));
            let r = unit_rules(cx.ctx);
            if cx.ctx.function == "unit_ai_naval_power" {
                // A naval power's type has an attack: the install's PRTO records of strategy bit 8 all have one (121 of
                // them), and the AI's odds of its battles divide by it and the defence.
                let kind = read32(cx.st, v + uq::UNIT_TYPE);
                let at = r.types + uq::TYPE_SIZE * kind + uq::TYPE_ATTACK;
                if read32(cx.st, at) == 0 {
                    cx.st.write32(at, cx.rng.randrange(1, 13));
                }
            }
            if cx.ctx.function == "unit_ai_offence" && base == "found-unit" {
                // Its type with an attack: an offence type without one (the editor allows it) crashes the original
                // where it weighs a tile whose defender has no defence (fighter_odds' unguarded 0x004a11c1, which its
                // crash test checks); the other states are the game's that run on.
                let kind = read32(cx.st, v + uq::UNIT_TYPE);
                let at = r.types + uq::TYPE_SIZE * kind + uq::TYPE_ATTACK;
                if read32(cx.st, at) <= 0 {
                    cx.st.write32(at, cx.rng.randrange(1, 13));
                }
            }
            if cx.ctx.function == "unit_ai_defence" && base == "found-unit" {
                // Where its type has no attack (the editor allows it), the other players' units have a defence: the
                // defence AI weighs its attacks on them by the battle's odds (ai_units.cpp's ai_defence), which
                // divide by nothing for an attacker without an attack against a defender without a defence
                // (fighter_odds' unguarded 0x004a11c1, which its crash test checks), and the game crashes there.
                let kind = read32(cx.st, v + uq::UNIT_TYPE);
                if read32(cx.st, r.types + uq::TYPE_SIZE * kind + uq::TYPE_ATTACK) <= 0 {
                    let owner = read32(cx.st, v + uq::UNIT_OWNER);
                    for other in civ3_gen_units::finds::list_items(cx, "unit_list") {
                        if read32(cx.st, other + uq::UNIT_OWNER) == owner {
                            continue;
                        }
                        let t = r.types + uq::TYPE_SIZE * read32(cx.st, other + uq::UNIT_TYPE);
                        if read32(cx.st, t + uq::TYPE_DEFENCE) <= 0 {
                            cx.st.write32(t + uq::TYPE_DEFENCE, cx.rng.randrange(1, 13));
                        }
                    }
                }
            }
            if cx.ctx.function == "unit_explore" && base == "found-unit" && cx.rng.random() < 0.5 {
                // Half the time an AI's land attacker with no path queued, as the AI's explorers are once they arrive
                // (ai_units.cpp's explore), which the exploration's searches of a place to hold or take, of a camp
                // and of a tile to see read (unit_orders.cpp's explore): its owner no person, its type of the land
                // with an attack.
                let owner = read32(cx.st, v + uq::UNIT_OWNER);
                let game = cx.places["game"] + unit_commands::GAME_HUMANS;
                let humans = read32(cx.st, game) & !(1 << (owner & 31));
                cx.st.write32(game, humans);
                cx.st.write32(v + UNIT_PATH_LENGTH, 0);
                let kind = read32(cx.st, v + uq::UNIT_TYPE);
                let at = r.types + uq::TYPE_SIZE * kind;
                if read32(cx.st, at + uq::TYPE_ATTACK) <= 0 {
                    cx.st.write32(at + uq::TYPE_ATTACK, cx.rng.randrange(1, 13));
                }
                cx.st.write32(at + uq::TYPE_UNIT_CLASS, 0);
            }
            if cx.ctx.function == "unit_ai_move_artillery" {
                // Artillery that attacked this turn without blitz (ability 2) has no moves left, and the AI moves no
                // unit without them (ai_units.cpp, ai_move_artillery).
                let kind = read32(cx.st, v + uq::UNIT_TYPE);
                let at = r.types + uq::TYPE_SIZE * kind + uq::TYPE_ABILITIES;
                if read32(cx.st, at) & 1 << 2 == 0 {
                    let status = read32(cx.st, v + UNIT_STATUS) & !4;
                    cx.st.write32(v + UNIT_STATUS, status);
                }
            }
            return Ok(v);
        }
        _ => {}
    }
    if base.starts_with("found-") {
        return found_value(cx, base, edge);
    }
    if base.starts_with("capture-") {
        return capture_value(cx, base, edge);
    }
    match base {
        // The units' animations' worlds (civ3/engine/unit_art.cpp): a move's world, its units as large as the
        // game's (MOVE_WORLDS).
        "art-player" => {
            // The player whose units' animations a turn's start and end reset: the world's unit's owner mostly.
            let u = make_world(cx, edge)?;
            return Ok(if cx.rng.random() < 0.7 { read32(cx.st, u + 0x34) } else { cx.rng.randrange_to(PLAYERS) });
        }
        "refresh-unit" => {
            // A unit whose art the turn's era change may refresh (unit_refresh_art): its animation's art a unit
            // type's art that gives its INI's path (slot 0x18, at its 4) and that it holds (one of its users) now and
            // then; the path that the scenario's unit_animation_path writes to temp_str, its art's or another.
            let u = make_world(cx, edge)?;
            let art = place(cx, &vec![0u8; 0x220])?;
            let vtable = place(cx, &le_words([entry(cx, "thiscall1"), 0, 0, 0, 0, 0, entry(cx, "sprite_palette_part")]))?;
            let name: &[u8] = b"Art\\Units\\Warrior\\Warrior.INI\0";
            let path = place(cx, name)?;
            cx.st.write32(art, vtable);
            cx.st.write32(art + 4, path);
            let holds = cx.rng.random() < 0.6;
            cx.st.write32(art + 0x20C, if holds { cx.rng.randrange(1, 4) } else { 0 });
            cx.st.write32(u + 0x27C + 0xE4, art);
            cx.st.write(u + 0x27C + 0x111, &[u8::from(holds)]);
            // Its kinds' sounds none, as an animation whose art loaded without them (animation_load_sounds).
            cx.st.write(u + 0x27C + 0x138, &[0u8; 4 * 19]);
            let other: &[u8] = b"Art\\Units\\Warrior\\Warrior2.INI\0";
            let text = if cx.rng.random() < 0.4 { name } else { other };
            cx.st.write(cx.places["temp_str"], text);
            return Ok(u);
        }
        "step-units" => {
            // The units the animator steps (animations_step's array): the world's units of the unit list, each
            // animation's slot 4 its step; and the animator's marker, which it steps first.
            make_world(cx, edge)?;
            let units = civ3_gen_units::finds::list_items(cx, "unit_list");
            for u in &units {
                let vtable = place(cx, &le_words([0, entry(cx, "thiscall1")]))?;
                cx.st.write32(u + 0x27C, vtable);
            }
            let vtable = place(cx, &le_words([0, entry(cx, "thiscall1")]))?;
            cx.st.write32(cx.places["animator"] + 0x193C, vtable);
            cx.ctx.set(StepUnits(units.len() as i64));
            return place(cx, &le_words(units.iter().copied()));
        }
        "step-count" => return Ok(cx.ctx.get::<StepUnits>().map_or(0, |s| s.0)),
        "step-vector" => {
            // The animator's vector of animations (its 0x18dc): none, or a few that hold their art or not, each
            // animation's slot 4 its step.
            let n = cx.rng.randrange_to(4);
            let mut anims = Vec::new();
            for _ in 0..n {
                let a = place(cx, &vec![0u8; 0x188])?;
                let vtable = place(cx, &le_words([0, entry(cx, "thiscall1")]))?;
                cx.st.write32(a, vtable);
                cx.st.write(a + 0x111, &[cx.rng.choice(&[0u8, 1])]);
                anims.push(a);
            }
            let first = if n == 0 && cx.rng.random() < 0.5 { 0 } else { place(cx, &le_words(anims.iter().copied()).iter().copied().chain([0u8; 4]).collect::<Vec<u8>>())? };
            let last = if first == 0 { 0 } else { first + 4 * n };
            return place(cx, &le_words([0, first, last, last]));
        }
        "step-seconds" => {
            // The seconds since the last step, a float: a frame's, a slow one's, and those past the half second
            // that takes the default step.
            let v: f32 = *cx.rng.choice_ref(&[0.0f32, 0.016, 0.033, 0.1, 0.5, 0.51, 1.0, 3.0]);
            return Ok(i64::from(v.to_bits()));
        }
        "flip-city" => return flip(cx, edge),
        "move-unit" | "move-game" | "move-unit-item" => {
            let u = make_world(cx, edge)?;
            if cx.ctx.function == "unit_ai_upgrade" {
                leader_upgrade(cx, u);
            }
            if cx.ctx.function == "unit_sacrifice_culture" {
                // Mostly in a city, as unit_sacrifice asks it only there: the unit at one of the world's cities.
                let cities = city_query(cx.ctx).cities.clone();
                if !cities.is_empty() && cx.rng.random() < 0.8 {
                    let (x, y) = read_shorts(cx.st, cx.rng.choice(&cities) + CITY_X);
                    cx.st.write32(u + 0x24, x);
                    cx.st.write32(u + 0x28, y);
                }
                // Now and then improvements of BLDG flag 0x20000000 (bit 29, a file's flag), which double a
                // sacrifice's culture.
                let records = read32(cx.st, cx.places["scenario_buildings"]);
                let n = read32(cx.st, cx.places["scenario_building_count"]);
                for i in 0..n {
                    if cx.rng.random() < 0.3 {
                        let at = records + cq::BUILDING_SIZE * i + cq::BUILDING_FLAGS;
                        let flags = read32(cx.st, at) | 0x2000_0000;
                        cx.st.write32(at, flags);
                    }
                }
            }
            // The unit's list item, which the unit list's slots point to, where the item vtable's methods take it.
            return Ok(match base {
                "move-game" => cx.places["game"],
                "move-unit-item" => u + ITEM,
                _ => u,
            });
        }
        "culture-record" => {
            // A player's culture (player.h's Culture), whose total a sacrifice adds to: mostly small, as territory's
            // worlds have them.
            let total = if cx.rng.random() < 0.9 { cx.rng.choice(&[0, 0, 3, 10, 100]) } else { cx.rng.randrange_to(100000) };
            let mut obj = Sparse::new(0x2C);
            obj.put(0x20, &(total as u32).to_le_bytes());
            return place_sparse(cx, &obj);
        }
        "finder" => {
            make_world(cx, edge.map(|e| e % 4))?;
            return finder(cx, edge);
        }
        // A move's world with a battle's (unit_queries' battle-unit).
        "attack-unit" => return make_world(cx, edge),
        "mp-fight-object" => return mp_fight_object(cx, edge),
        "mp-animations-object" => return mp_animations_object(cx, edge),
        "strike-unit" => {
            // A unit that can strike (unit_can_precision_strike) has a bombard strength, by which the strike's bombard
            // of a city divides.
            let u = make_world(cx, edge)?;
            let (q, r) = (query(cx.ctx), unit_rules(cx.ctx));
            cx.st.write32(r.types + uq::TYPE_SIZE * q.unit_type + uq::TYPE_BOMBARD_STRENGTH, cx.rng.randrange(1, 9));
            // And whether it leaves craters, a bool of its PRTO record (unit_type.h's creates_craters, 0x128), which a
            // successful strike's ruin of the tile's improvements asks (unit_destroy_tile_improvements, 0x005b5239).
            cx.st.write(r.types + uq::TYPE_SIZE * q.unit_type + 0x128, &[cx.rng.choice(&[0u8, 0, 1])]);
            return Ok(u);
        }
        "move-direction" => {
            // One of the eight neighbours, as the callers pass.
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[1.0, 1.0, 30.0]));
            let any = cx.rng.randrange(1, 9);
            return Ok([1, 8, any][e]);
        }
        "move-hut-kind" => {
            return Ok(edge.map_or_else(|| cx.rng.randrange_to(8), |e| e as i64));
        }
        "move-type" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[8.0, 1.0, 1.0]));
            settle_capitals(cx);
            let any = cx.rng.randrange_to(4);
            return Ok([any, 0, M32][e]);
        }
        "move-job" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[6.0, 3.0, 1.0]));
            let first = if cx.ctx.get::<Work>().is_some() {
                job_world(cx);
                cx.ctx.get::<Work>().unwrap().0
            } else {
                0
            };
            let any = cx.rng.randrange_to(JOBS);
            return Ok([first, any, JOBS - 1][e]);
        }
        "move-flags" => {
            // A worker job's adds (TFRM's, JOB_ADDS), which its end passes (set_flags_by(0, adds, x, y, unit)).
            let v = match edge {
                Some(e) => JOB_ADDS[e],
                None => cx.rng.choice(&JOB_ADDS),
            };
            cx.ctx.set(Flags(v));
            return Ok(v);
        }
        "move-terrain" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[9.0, 1.0]));
            // A worker job's terrain, one of the 14: the change's callers pass no other (the corners' count of a base of
            // 15 runs past its array).
            let first = if cx.rng.random() < 0.6 { cx.rng.choice(&BASES) } else { cx.rng.randrange_to(14) };
            let second = cx.rng.randrange_to(14);
            return Ok([first, second][e]);
        }
        _ => {}
    }
    let building = BUILDINGS.iter().find(|b| b.0 == base).map(|b| b.1);
    if (matches!(base, "move-owner" | "move-map" | "move-tile" | "move-city") || building.is_some()) && cx.ctx.get::<Move>().is_none() {
        make_world(cx, None)?;
    }
    match base {
        "move-unit-or-null" => {
            // The unit city_ai_counts_unit asks of (the flags' counts pass one of the city's tile), or none, where
            // the AI's production asks of a type (ai_production.cpp, ai_city_turn.cpp pass 0).
            if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.4 {
                return Ok(0);
            }
            return value_of(cx, "move-unit", None);
        }
        "move-unit-type" | "move-unit-type-or-none" => {
            // A PRTO record of the world, as the AI's production asks of each (and of none, -1, where it asks of a
            // city's defenders of any type).
            let n = cx.ctx.get::<UnitRules>().unwrap_or_else(|| panic!("a {base} needs a world before it")).n;
            let mut values = if base == "move-unit-type" { vec![0, n - 1] } else { vec![M32, 0, n - 1] };
            let mut weights = vec![1.0; values.len()];
            weights.push(8.0);
            let e = edge.unwrap_or_else(|| pick(cx.rng, &weights));
            values.push(cx.rng.randrange_to(n));
            return Ok(values[e]);
        }
        "move-site-city" => {
            // The city on a telepad's site that the AI values (unit_ai_site_value), or none: its teleport's search
            // passes 0 for a telepad unit's site and the city there for a city of the unit's owner's (0x005c3b0a,
            // 0x005c3b8f), and the tile's value 0 (0x0044bc71).
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[1.0, 1.0]));
            let to = *cx.ctx.get::<MoveTo>().expect("a move-x before it");
            let q = query(cx.ctx);
            let city = city_query(cx.ctx).cities.into_iter().find(|&city| {
                read_shorts(cx.st, city + cq::CITY_X) == (to.0, to.1) && read_u8(cx.st, city + CITY_OWNER) == q.owner
            });
            return Ok(match city {
                Some(city) if e == 1 => {
                    ranges::reached(cx.st, Where::Name("s2".into()), Placed("site-city"), 4);
                    city
                }
                _ => 0,
            });
        }
        "move-city" => {
            let cities = city_query(cx.ctx).cities;
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[4.0, 1.0]));
            let any = cx.rng.choice(&cities);
            // A city's flags' (ai_flags) mostly the one near the unit, whose tile its stack may be on.
            let first = if cx.ctx.function == "city_ai_flags" { cities[city_query(cx.ctx).own as usize] } else { cities[0] };
            let city = [first, any][e];
            invariants::register(cx.st, "city", city);
            cx.ctx.set(ChosenCity(city));
            if cx.ctx.function == "city_ai_take_wonder" {
                wonders_elsewhere(cx, city);
            }
            if cx.ctx.function == "city_assign_citizens" {
                assigned_city(cx, city);
            }
            return Ok(city);
        }
        "move-tile" => {
            let (q, m) = (query(cx.ctx), world_map(cx.ctx));
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[3.0, 1.0]));
            let (x, y) = if e == 0 { (q.x, q.y) } else { cx.rng.choice(&neighbours(q.x, q.y)) };
            return Ok(if on_map(&m, x, y) { uq::tile_of(&m, x, y) } else { m.dummy });
        }
        "move-owner" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[3.0, 1.0]));
            let k = if e == 0 { query(cx.ctx).owner } else { cx.rng.randrange_to(PLAYERS) };
            if cx.ctx.function == "player_hut_unit_type" {
                hut_types(cx, k);
            }
            return Ok(cx.places["players"] + PLAYER_SIZE * k);
        }
        "move-map" => {
            if cx.rng.random() < 0.6 {
                checkerboard(cx);
            }
            return Ok(cx.places["map"]);
        }
        "move-state" => {
            if cx.ctx.get::<CancelGroup>().is_some() {
                return Ok(0);
            }
            let e = edge.unwrap_or_else(|| cx.rng.randrange_to(STATES.len() as i64 + 2) as usize);
            return Ok(if e < STATES.len() { STATES[e] } else { cx.rng.randrange_to(0x23) });
        }
        _ => {}
    }
    if let Some(list) = building {
        let all = &cx.ctx.get::<Buildings>().expect("the moves' buildings").0;
        let objects = all.iter().find(|b| b.0 == list).expect("the list's objects").1.clone();
        return Ok(if edge == Some(0) { objects[0] } else { cx.rng.choice(&objects) });
    }
    assert!(cx.ctx.get::<Move>().is_some(), "a {base} argument needs a move-unit before it");
    let q = query(cx.ctx);
    let m = world_map(cx.ctx);
    match base {
        "move-x" => move_x(cx, &q, &m, edge),
        "move-escort-walk" => {
            // The slot a walk of the unit's escorters left (unit_next_escorter): -1 where it starts or after its
            // last, else one it found, an escorter's, or now and then any of the ten.
            let first = read32(cx.st, q.unit + UNIT_ESCORTERS_FIRST);
            let held: Vec<i64> =
                (0..uq::ESCORTER_SLOTS).filter(|k| read32(cx.st, first + 4 * k) != M32).collect();
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[2.0, 3.0, 1.0]));
            let slot = match e {
                0 => M32,
                1 if !held.is_empty() => cx.rng.choice(&held),
                _ => cx.rng.randrange_to(uq::ESCORTER_SLOTS),
            };
            return place(cx, &le_words([slot]));
        }
        "move-escorter-id" => {
            // A unit's id that the AI asks whether it escorts the unit (unit_has_escorter): mostly one of its
            // world's units that escorts it, else another of them or the unit itself; never none, as its caller
            // passes the unit that joined (unit_ai_seek_escortee).
            let first = read32(cx.st, q.unit + UNIT_ESCORTERS_FIRST);
            let held: Vec<i64> =
                (0..uq::ESCORTER_SLOTS).map(|k| read32(cx.st, first + 4 * k)).filter(|id| *id != M32).collect();
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[4.0, 2.0, 1.0]));
            let own = read32(cx.st, q.unit + uq::UNIT_ID);
            return Ok(match e {
                0 if !held.is_empty() => cx.rng.choice(&held),
                0 | 1 => read32(cx.st, cx.rng.choice(&others_of(&q)) + uq::UNIT_ID),
                _ => own,
            });
        }
        "move-in-x" => {
            // A tile the AI looks at around the unit: on the map, mostly a neighbour, else its own or the city's.
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[12.0, 3.0, 3.0]));
            let cities_now = city_query(cx.ctx);
            let near: Vec<(i64, i64)> = match e {
                0 => neighbours(q.x, q.y),
                1 => vec![(q.x, q.y)],
                _ => vec![(cities_now.x, cities_now.y)],
            };
            let mut near: Vec<(i64, i64)> = near.into_iter().filter(|(x, y)| on_map(&m, *x, *y)).collect();
            if near.is_empty() {
                let x = cx.rng.randrange_to(m.width);
                near.push((x, cx.rng.randrange_to(m.height)));
            }
            let (x, y) = cx.rng.choice(&near);
            cx.ctx.set(MoveTo(x, y));
            Ok(x & M32)
        }
        "move-y" | "move-in-y" => {
            let to = *cx.ctx.get::<MoveTo>().unwrap_or_else(|| panic!("a {base} needs a move-x before it"));
            Ok(to.1 & M32)
        }
        "stealth-player" => stealth_player(cx, &q, &m, edge),
        "finder-kinds" | "finder-x" | "finder-y" | "finder-player" | "finder-unit" | "finder-range" | "finder-relations"
        | "finder-overlays" | "finder-known" => {
            let s = *cx.ctx.get::<Search>().unwrap_or_else(|| panic!("a {base} needs a finder before it"));
            Ok(match base {
                "finder-kinds" => s.kinds,
                "finder-x" => s.x,
                "finder-y" => s.y,
                "finder-player" => s.player,
                "finder-unit" => s.unit,
                "finder-range" => s.range,
                "finder-relations" => s.relations,
                "finder-overlays" => s.overlays,
                _ => s.known,
            } & M32)
        }
        "teleport-x" => teleport_to(cx, &q, edge),
        "teleport-y" | "teleport-pad" => {
            let t = *cx.ctx.get::<Teleport>().unwrap_or_else(|| panic!("a {base} needs a teleport-x before it"));
            Ok(if base == "teleport-y" { t.1 } else { t.2 } & M32)
        }
        "finder-reach" => {
            // An interceptor's reach (unit_try_flying_over_tile): half its type's operational range, at least 1, or 0
            // for none.
            Ok(cx.rng.choice(&[0, 1, 1, 2, 3, 4, 6]))
        }
        "attack-x" | "attack-y" | "attack-toward" => {
            // (A stealth attack's player picked the tile first.) An attack is a stealth attack now and then, which
            // chooses its target among the tile's units of the player it attacks (unit_attack's call of
            // unit_choose_stealth_target, 0x005b63b3): the player its move-player gives.
            if base == "attack-x" && cx.ctx.function == "unit_attack" && cx.ctx.get::<AttackTo>().is_none() && cx.rng.random() < 0.4 {
                let p = stealth_player(cx, &q, &m, None)?;
                cx.ctx.set(VictimPlayer(p));
            }
            if base == "attack-x" && cx.ctx.get::<AttackTo>().is_none() {
                // The game attacks a neighbour, the one in the attack's direction (neighbor_offset's index, from 1), mostly
                // a defended one.
                let mut on: Vec<i64> = (0..8i64).filter(|n| on_map(&m, q.x + uq::NEIGHBOURS[*n as usize].0, q.y + uq::NEIGHBOURS[*n as usize].1)).map(|n| n + 1).collect();
                if on.is_empty() {
                    on.push(1);
                }
                let use_defended = edge == Some(0) || edge.is_none() && cx.rng.random() < 0.8;
                let from = if use_defended && !q.defended.is_empty() { &q.defended } else { &on };
                cx.ctx.set(AttackTo(cx.rng.choice(from)));
            }
            let to = cx.ctx.get::<AttackTo>().unwrap_or_else(|| panic!("an {base} needs an attack-x before it")).0;
            let (dx, dy) = uq::NEIGHBOURS[(to - 1) as usize];
            Ok(match base {
                "attack-x" => q.x + dx,
                "attack-y" => q.y + dy,
                _ => to,
            } & M32)
        }
        "move-player" | "move-killer" => {
            if base == "move-player" {
                if let Some(v) = cx.ctx.get::<VictimPlayer>() {
                    return Ok(v.0);
                }
            }
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[2.0, 2.0, 2.0, 12.0]));
            // A killer is a player as its callers give it, by which the score and the sight index the players: the
            // barbarians (0) for none. Any other player is one of the 32, by which the code indexes them. None (-1) only
            // where real games' callers pass it (ranges::recorded_outside).
            let killer = base == "move-killer";
            let anyone = !killer && cx.rng.random() >= 0.95;
            let none = !killer && cx.ctx.negative_kinds.contains(base);
            let other = if anyone { cx.rng.randrange_to(32) } else { cx.rng.randrange_to(PLAYERS) };
            let v = [if none { M32 } else { PLAYERS - 1 }, 0, q.owner, other][e];
            // A player beyond the world's that it set up has no capital (-1, the player's constructor's) where
            // the world gave it none, as the city site's value reads it (game_city_site_value, 0x0044284d).
            if (0..32).contains(&v) {
                let at = cx.places["players"] + PLAYER_SIZE * v + CAPTURE_CAPITAL.0;
                if cx.st.read_word32(at).is_none() {
                    cx.st.write32(at, M32);
                    if let Some(&g) = cx.places.get(CAPTURE_CAPITAL.1) {
                        cx.st.write32(g + PLAYER_SIZE * v, M32);
                    }
                }
            }
            Ok(v & M32)
        }
        "move-own-x" => {
            // The unit's own place, which the AI's search of a carrier is given (unit_ai_offence and unit_ai_defence
            // pass the unit's x and y); move-y gives its y.
            cx.ctx.set(MoveTo(q.x, q.y));
            Ok(q.x & M32)
        }
        "move-owner-id" => {
            // A unit's owner, by which the AI's queries index the players' arrays (tile_is_landmass_city's of a
            // unit_ai_offence): the unit's own mostly, else another of the world's players, whose arrays it sets up.
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[3.0, 1.0]));
            Ok(if e == 0 { q.owner } else { cx.rng.randrange_to(PLAYERS) })
        }
        "move-hut-alone" => {
            // The outcome's flag of done clear, and the state where the game divides by none (hut_alone).
            cx.ctx.set(HutAlone);
            let b = cx.rng.randrange_to(256);
            place(cx, &[0, b as u8, 0, 0])
        }
        "move-done" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[9.0, 1.0]));
            let b = cx.rng.randrange_to(256);
            place(cx, &[e as u8, b as u8, 0, 0])
        }
        "move-building-id" => {
            // A new airbase's, radar tower's or outpost's list grows unchecked, as the game's code does, which only running
            // out of memory fails.
            cx.ctx.allocations_hold = true;
            // A new airbase, radar tower or outpost is none's (-1): each of their adders' two callers passes that (0x005b3840
            // and 0x005d24b0, 0x005b38f0 and 0x005d24b0 for the towers and the outposts).
            Ok(M32)
        }
        "move-other" => {
            let mut e = edge.unwrap_or_else(|| pick(cx.rng, &[6.0, 1.0]));
            // has_strong_escorts' one caller, unit_ai_seek_escortee (ai_units.cpp), asks it of a unit of a strategy its own
            // type lacks: never of the unit itself.
            if cx.ctx.function == "unit_has_strong_escorts" && others_of(&q) != [q.unit] {
                e = 0;
            }
            let other = cx.rng.choice(&others_of(&q));
            Ok([other, q.unit][e])
        }
        "move-unit-id" => {
            // A unit's id as the escorts' callers pass it: another unit's, the unit's own, none (-1, which
            // unit_set_escortee takes to let go and unit_add_escorter refuses), or one the unit list lacks (a
            // unit gone since its id was kept: unit_ai_escort's escortee).
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[8.0, 1.0, 2.0, 1.0]));
            let other = cx.rng.choice(&others_of(&q));
            let gone = q.ids.iter().map(|(_, id)| *id).max().unwrap_or(0) + 1;
            Ok([id_of(&q, other), id_of(&q, q.unit), M32, gone][e])
        }
        "move-finder" => {
            // The worker whose job ends, which the job's end passes to tile_set_flags_by; the unit that builds an airfield, a
            // radar tower or an outpost, or none from the callers that set none of those.
            if cx.ctx.function == "tile_set_flags_by" {
                return Ok(q.unit);
            }
            let mut e = edge.unwrap_or_else(|| pick(cx.rng, &[4.0, 1.0]));
            let flags = cx.ctx.get::<Flags>().map_or(0, |f| f.0);
            if flags & (AIRFIELD | RADAR | OUTPOST) != 0 {
                e = 0;
            }
            Ok([q.unit, 0][e])
        }
        _ => panic!("unknown kind {base}"),
    }
}

/// A tile next to the city that its worker can work: land of its owner's without a city, as what a city asks of
/// a tile of its area first (city_instruct_worker, civ3/game/ai_workers.cpp), which a tile around the unit
/// rarely is.
fn worker_tile(cx: &mut Cx, m: &WorldMap) -> Option<(i64, i64)> {
    let city = cx.ctx.get::<ChosenCity>().expect("a worker's city before its tile").0;
    let at = read32(cx.st, city + CITY_X);
    let (x, y) = (at & 0xFFFF, at >> 16);
    let near: Vec<(i64, i64)> = neighbours(x, y).into_iter().filter(|(x, y)| on_map(m, *x, *y)).collect();
    if near.is_empty() {
        return None;
    }
    let (tx, ty) = cx.rng.choice(&near);
    let tile = uq::tile_of(m, tx, ty);
    let owner = read_bytes(cx.st, city + CITY_OWNER, 1)[0];
    cx.st.write(tile + TILE_TERRITORY, &[owner]);
    w16(cx.st, tile + uq::TILE_CITY, -1);
    let terrain = read32(cx.st, tile + TILE_TERRAIN);
    let land = cx.rng.randrange_to(11);
    cx.st.write32(tile + TILE_TERRAIN, terrain & !0xFF00 | land << 12 | (if land < 4 { land } else { 2 }) << 8);
    Some((tx, ty))
}

/// One of the map's places without a city within two tiles, as a city's site check looks for one (ai_city_sites.cpp's
/// city_site_value: the 25 tiles of rings 0 to 2, wrapped by the map's flags, those off the map skipped): the tiles
/// there name no city (their id -1).
fn cityless(cx: &mut Cx, m: &WorldMap) -> Option<(i64, i64)> {
    let named = |cx: &mut Cx, x: i64, y: i64| {
        cx.st.read_written(uq::tile_of(m, x, y) + uq::TILE_CITY, 2).is_none_or(|b| b != [0xFF, 0xFF])
    };
    let wrap = |v: i64, size: i64, wraps: bool| if !wraps { v } else if v < 0 { v + size } else if v >= size { v - size } else { v };
    let mut free = Vec::new();
    for y in 0..m.height {
        for x in (y & 1..m.width).step_by(2) {
            let mut near = false;
            'around: for dy in -4..=4i64 {
                for dx in -4..=4i64 {
                    if dx.abs() + dy.abs() > 4 || (dx + dy) & 1 != 0 {
                        continue;
                    }
                    let (tx, ty) = (wrap(x + dx, m.width, m.flags & 1 != 0), wrap(y + dy, m.height, m.flags & 2 != 0));
                    if on_map(m, tx, ty) && named(cx, tx, ty) {
                        near = true;
                        break 'around;
                    }
                }
            }
            if !near {
                free.push((x, y));
            }
        }
    }
    (!free.is_empty()).then(|| cx.rng.choice(&free))
}

fn move_x(cx: &mut Cx, q: &Query, m: &WorldMap, edge: Option<usize>) -> R<i64> {
    let e = edge.unwrap_or_else(|| pick(cx.rng, &[12.0, 3.0, 1.0, 1.0, 3.0]));
    let cities_now = city_query(cx.ctx);
    // A neighbour of the unit's on the map, its own place, none (-1, as the game's callers pass for none), any tile, or the
    // city's. Its own place, or the city's for a unit off the map.
    let here = if on_map(m, q.x, q.y) { (q.x, q.y) } else { (cities_now.x, cities_now.y) };
    let mut near: Vec<(i64, i64)> = neighbours(q.x, q.y).into_iter().filter(|(x, y)| on_map(m, *x, *y)).collect();
    if near.is_empty() {
        near.push(here);
    }
    // None only for a function whose callers pass it (the record's -1).
    let none = if cx.ctx.negative_kinds.contains("move-x") { (-1, -1) } else { here };
    let close = cx.rng.choice(&near);
    let any_x = cx.rng.randrange_to(m.width);
    let any_y = cx.rng.randrange_to(m.height);
    let (x, y) = [close, here, none, (any_x, any_y), (cities_now.x, cities_now.y)][e];
    let (x, y) = if cx.ctx.function == "city_instruct_worker" && cx.rng.random() < 0.7 { worker_tile(cx, m).unwrap_or((x, y)) } else { (x, y) };
    // A hut's tile, mostly one without a city within two tiles: the map's huts are placed where no unit or city is
    // (map_placement.cpp's hut_site_ok) and units take them exploring, and a hut's city is founded only where the site
    // check finds none there (unit_finds.cpp's hut_outcome, ai_city_sites.cpp's city_site_value).
    let hut = matches!(cx.ctx.function.as_str(), "player_hut_outcome" | "player_take_goody_hut");
    let (x, y) = if hut && cx.rng.random() < 0.8 { cityless(cx, m).unwrap_or((x, y)) } else { (x, y) };
    cx.ctx.set(MoveTo(x, y));
    if cx.ctx.function == "unit_capture_units" && on_map(m, q.x, q.y) && cx.rng.random() < 0.75 {
        let mut victims = Vec::new();
        for v in &q.near {
            if read32(cx.st, v + uq::UNIT_OWNER) != q.owner {
                victims.push(*v);
            }
        }
        if !victims.is_empty() {
            let victim = cx.rng.choice(&victims);
            capture_victim(cx, q, m, victim);
        }
    }
    irrigation_tie(cx);
    let to = *cx.ctx.get::<MoveTo>().unwrap();
    let (x, y) = (to.0, to.1);
    // The city that a founding there makes (the stubs' new city, whose set-up gives it its place).
    let made = cx.st.read_word32(HUT_CITY).unwrap_or(0);
    if made != 0 {
        cx.st.write(made + 0x24, &shorts(x, y));
    }
    if cx.ctx.get::<JobTile>().is_some() && on_map(m, x, y) && cx.rng.random() < 0.8 {
        let t = uq::tile_of(m, x, y);
        w16(cx.st, t + unit_commands::TILE_CITY, -1);
        cx.st.write(t + TILE_TERRITORY, &[cx.rng.choice(&[0, q.owner]) as u8]);
    }
    Ok(x & M32)
}

/// Captures follow an attack on civilians, artillery or flags. Random military defenders otherwise reject the capture before
/// any of those paths can run.
/// The path finder as one of its callers sets it up (SEARCHES), whose searches (path_finder_find_unit, _city and _tile)
/// it calls by its kinds: for one search's own test, one of the searches of that kind. The place is mostly a tile around
/// the unit with units on it, else a neighbour or the unit's own; the player the unit's owner, the unit its own. The
/// fields are those path_finder_find writes, the ability the initializer's 0 (path_finder_initialize, nothing else
/// writes it) and the improvement flag an airport's where the airlift asks, else as an airlift's search left it or the
/// initializer's 0.
fn finder(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let q = query(cx.ctx);
    let m = world_map(cx.ctx);
    let wanted = match cx.ctx.function.as_str() {
        "path_finder_find_unit" => 1,
        "path_finder_find_city" => 2,
        "path_finder_find_tile" => 4,
        _ => 0,
    };
    let fits: Vec<usize> = (0..SEARCHES.len()).filter(|i| wanted == 0 || SEARCHES[*i].0 & wanted != 0).collect();
    let i = match edge {
        Some(e) => fits[e % fits.len()],
        None => cx.rng.choice(&fits),
    };
    let (kinds, range, relations, overlays, known) = SEARCHES[i];
    let here = if on_map(&m, q.x, q.y) { (q.x, q.y) } else { (0, 0) };
    let around: Vec<(i64, i64)> = q.near_units.iter().map(|n| (n.1, n.2)).filter(|(x, y)| on_map(&m, *x, *y)).collect();
    let near: Vec<(i64, i64)> = neighbours(q.x, q.y).into_iter().filter(|(x, y)| on_map(&m, *x, *y)).collect();
    let (x, y) = if !around.is_empty() && cx.rng.random() < 0.6 {
        cx.rng.choice(&around)
    } else if !near.is_empty() && cx.rng.random() < 0.7 {
        cx.rng.choice(&near)
    } else {
        here
    };
    let s = Search { kinds, range, relations, overlays, known, x, y, player: q.owner, unit: id_of(&q, q.unit) };
    cx.ctx.set(s);
    let at = cx.places["path_finder"];
    for (field, v) in FINDER_FIELDS.iter().zip([s.unit, s.range, s.x, s.y, s.player, s.kinds, s.relations]) {
        cx.st.write32(at + field, v & M32);
    }
    cx.st.write32(at + FINDER_ABILITY, 0);
    let flags = if kinds == 0x1002 { AIRPORT } else { cx.rng.choice(&[0, AIRPORT]) };
    cx.st.write32(cx.places["path_finder_building_flags"], flags);
    Ok(at)
}

/// A teleport's destination as unit_teleport_by passes it (after unit_find_telepad's or a city's): mostly a telepad
/// unit's place, of a telepad that may carry the unit (unit_can_carry_by_telepad: the telepad action of its type, the
/// teleport action of the unit's type listing the telepad's type, more than a hit point left, within its range), else a
/// city's of the world that its teleport asks (unit_commands::city_telepads), or any place for the checks' failures.
fn teleport_to(cx: &mut Cx, q: &Query, edge: Option<usize>) -> R<i64> {
    let e = edge.unwrap_or_else(|| pick(cx.rng, &[6.0, 3.0, 1.0]));
    let r = unit_rules(cx.ctx);
    let m = world_map(cx.ctx);
    let others = others_of(q);
    // The cities' teleports this turn, which a teleport by a city counts (0x004c0ff0) and the upkeep clears
    // (0x004be999), and which a new city's set-up starts at 0; the world's city's now and then 1 (city_telepads).
    for city in city_query(cx.ctx).cities {
        cx.st.write32(city + cq::CITY_TELEPORTS, 0);
    }
    let t = if e == 0 && !others.is_empty() {
        let pad = cx.rng.choice(&others);
        let pad_type = r.types + uq::TYPE_SIZE * read32(cx.st, pad + uq::UNIT_TYPE);
        let own = r.types + uq::TYPE_SIZE * q.unit_type;
        let v = read32(cx.st, pad_type + unit_commands::TYPE_ACTIONS + 4) | 0x4000;
        cx.st.write32(pad_type + unit_commands::TYPE_ACTIONS + 4, v);
        let v = read32(cx.st, own + unit_commands::TYPE_ACTIONS + 4) | 0x8000;
        cx.st.write32(own + unit_commands::TYPE_ACTIONS + 4, v);
        let pad_kind = read32(cx.st, pad + uq::UNIT_TYPE);
        unit_commands::int_list(cx, own + unit_commands::TYPE_TELEPADS, &[pad_kind], Some(unit_commands::TELEPADS))?;
        cx.st.write32(pad + uq::UNIT_DAMAGE, 0);
        let (px, py) = read_place(cx.st, pad + uq::UNIT_X);
        let range = ((px - q.x).abs() + (py - q.y).abs()).max(1) + cx.rng.choice(&[0, 0, 2]);
        cx.st.write32(pad_type + unit_commands::TYPE_TELEPAD_RANGE, range);
        ranges::reached(cx.st, Where::Address(pad_type + unit_commands::TYPE_TELEPAD_RANGE), unit_commands::TELEPADS, 4);
        Teleport(px, py, pad)
    } else if e <= 1 {
        let city = cx.ctx.get::<unit_commands::Command>().expect("a command's world").city;
        unit_commands::city_telepads(cx, city)?;
        let cq_ = city_query(cx.ctx);
        Teleport(cq_.x, cq_.y, 0)
    } else {
        let x = cx.rng.randrange_to(m.width);
        Teleport(x, cx.rng.randrange_to(m.height), 0)
    };
    cx.ctx.set(t);
    Ok(t.0 & M32)
}

/// The player whose units on the tile a stealth attack chooses among (unit_choose_stealth_target): mostly the owner
/// of a unit on a neighbour the attack's tile is (the attack-x after it), mostly a defended one, as the attack's
/// caller passes it (unit_attack, 0x005b63a8), else another; and the unit's type mostly with the stealth attack and
/// those units' types among its stealth targets, as a scenario's PRTO records give them (unit_type_read).
fn stealth_player(cx: &mut Cx, q: &Query, m: &WorldMap, edge: Option<usize>) -> R<i64> {
    let mut on: Vec<i64> = (1..=8i64).filter(|n| on_map(m, q.x + uq::NEIGHBOURS[(*n - 1) as usize].0, q.y + uq::NEIGHBOURS[(*n - 1) as usize].1)).collect();
    if on.is_empty() {
        on.push(1);
    }
    let from = if !q.defended.is_empty() && cx.rng.random() < 0.9 { &q.defended } else { &on };
    let to = cx.rng.choice(from);
    cx.ctx.set(AttackTo(to));
    let (dx, dy) = uq::NEIGHBOURS[(to - 1) as usize];
    let there: Vec<(i64, i64)> = q.near_units.iter().filter(|n| (n.1, n.2) == (q.x + dx, q.y + dy)).map(|n| (n.0, n.3)).collect();
    let r = unit_rules(cx.ctx);
    let own = r.types + uq::TYPE_SIZE * q.unit_type;
    if cx.rng.random() < 0.8 {
        let v = read32(cx.st, own + unit_commands::TYPE_ACTIONS + 4) | 0x10000;
        cx.st.write32(own + unit_commands::TYPE_ACTIONS + 4, v);
    }
    if !there.is_empty() && cx.rng.random() < 0.7 {
        let mut targets: Vec<i64> = there.iter().map(|t| t.1).collect();
        targets.sort_unstable();
        targets.dedup();
        unit_commands::int_list(cx, own + unit_commands::TYPE_STEALTH, &targets, None)?;
    }
    let e = edge.unwrap_or_else(|| pick(cx.rng, &[6.0, 1.0]));
    let owners: Vec<i64> = there.iter().map(|t| read32(cx.st, t.0 + uq::UNIT_OWNER)).collect();
    let other = cx.rng.randrange_to(PLAYERS);
    Ok(if e == 0 && !owners.is_empty() { cx.rng.choice(&owners) } else { other })
}

fn capture_victim(cx: &mut Cx, q: &Query, m: &WorldMap, victim: i64) {
    let (x, y) = read_place(cx.st, victim + uq::UNIT_X);
    cx.ctx.set(MoveTo(x, y));
    let owner = read32(cx.st, victim + uq::UNIT_OWNER);
    cx.ctx.set(VictimPlayer(owner));
    let r = unit_rules(cx.ctx);
    let mut types = Vec::new();
    for i in 0..r.n {
        if i != q.unit_type && read32(cx.st, r.types + uq::TYPE_SIZE * i + uq::TYPE_ABILITIES) & (1 << uq::ARMY) == 0 {
            types.push(i);
        }
    }
    if types.is_empty() {
        return;
    }
    let i = cx.rng.choice(&types);
    let t = r.types + uq::TYPE_SIZE * i;
    let kind = cx.rng.randrange_to(4);
    cx.st.write32(victim + uq::UNIT_TYPE, i);
    cx.st.write32(victim + uq::UNIT_CONTAINER, M32);
    cx.st.write32(t + uq::TYPE_DEFENCE, 0);
    let terrain = read32(cx.st, uq::tile_of(m, x, y) + TILE_TERRAIN) >> 12 & 15;
    cx.st.write32(t + uq::TYPE_UNIT_CLASS, i64::from((11..=13).contains(&terrain)));
    cx.st.write32(t + TYPE_POPULATION_COST, i64::from(kind == 0));
    let abilities = read32(cx.st, t + uq::TYPE_ABILITIES) & !((1 << 0xD) | (1 << 0x10) | (1 << 0x13));
    cx.st.write32(t + uq::TYPE_ABILITIES, abilities | if kind >= 2 { 1 << 0xD } else { 0 });
    let game = cx.places["game"];
    let flags = read32(cx.st, game + unit_commands::GAME_FLAGS) & !FLAG_GAMES;
    let mode = match kind {
        2 => 0x4000,
        3 => 0x20000,
        _ => 0,
    };
    cx.st.write32(game + unit_commands::GAME_FLAGS, flags | mode);
    if let Some(a) = cx.places.get("game_setup_capture_any_flag") {
        cx.st.write(*a, &[cx.rng.randrange_to(2) as u8]);
    }
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    Ok(Val::Int(value_of(cx, k.base, edge)?))
}

/// A wonder's free factory beside a city's own production buildings.
fn production_replacements(p: &mut Phase) -> GenResult {
    let j = p.args.iter().position(|(w, _)| *w == ArgWhere::Reg("ecx")).expect("a city in ecx");
    let city = p.vals[j].int();
    let inherited = p.index % 2 == 0;
    let cx = &mut *p.cx;
    let n = city_query(cx.ctx).n;
    let buildings_at = read32(cx.st, cx.places["scenario_buildings"]);
    // The movement world's wonders only need their defence and travel effects. Selling production buildings also reads these
    // rule fields.
    for b in 0..n {
        let at = buildings_at + cq::BUILDING_SIZE * b;
        cx.st.write32(at + cq::BUILDING_PRODUCTION, cx.rng.choice(&[0, 1, 2, 3]));
        cx.st.write32(at + cq::BUILDING_MAINTENANCE, cx.rng.randrange_to(4));
        cx.st.write32(at + cq::BUILDING_POLLUTION, cx.rng.randrange_to(4));
    }
    if n < 2 || !inherited {
        return Ok(());
    }
    for b in 0..n {
        let at = buildings_at + cq::BUILDING_SIZE * b;
        cx.st.write32(at + cq::BUILDING_FLAGS, 0x2000);
        cx.st.write32(at + cq::BUILDING_OBSOLETE_BY, M32);
    }
    let owner = read_u8(cx.st, city + 0x28);
    let table = cx.places["players"] + PLAYER_SIZE * owner + cq::PLAYER_HASH;
    let mut bytes = le_words([0, 1]);
    bytes.extend(slots((0..31).map(|_| (-1, 0))));
    let buckets = place(cx, &bytes)?;
    cx.st.write(table + 4, &le_words([buckets, 1, 32, 31]));
    // Building zero is inherited, and at least building one was built in the city. The two copies of its improvement bits stay
    // in agreement.
    let mut bits = [0u8; 32];
    bits[0] = 2;
    for at in [cq::CITY_IMPROVEMENTS, cq::CITY_IMPROVEMENTS_TOO] {
        cx.st.write(city + at, &bits);
    }
    Ok(())
}

pub fn module() -> Module {
    let world = |base: &'static str, edges: i64| {
        let guests: &'static [(&'static str, Option<i64>)] = if base == "found-unit" { &FOUND_UNIT_GUESTS } else { &MOVE_GUESTS };
        KindDecl::new(base, edges).guests(guests).wide()
    };
    Module {
        name: "unit_move",
        kinds: vec![
            world("move-unit", 4),
            world("art-player", 1),
            KindDecl::new("refresh-unit", 1).guests(&REFRESH_GUESTS).wide(),
            KindDecl::new("step-units", 1).guests(&REFRESH_GUESTS).wide(),
            KindDecl::new("step-count", 1).wide(),
            KindDecl::new("step-vector", 1).wide(),
            KindDecl::new("step-seconds", 1).wide(),
            world("move-unit-item", 4),
            world("move-game", 4),
            world("strike-unit", 4),
            world("attack-unit", 4),
            world("mp-fight-object", 1),
            world("mp-animations-object", 1),
            world("air-defence-unit", 4),
            KindDecl::new("attack-x", 2),
            KindDecl::new("attack-y", 1),
            KindDecl::new("attack-toward", 1),
            KindDecl::new("stealth-player", 2),
            KindDecl::new("culture-record", 1),
            world("finder", 7),
            KindDecl::new("finder-kinds", 1),
            KindDecl::new("finder-x", 1),
            KindDecl::new("finder-y", 1),
            KindDecl::new("finder-player", 1),
            KindDecl::new("finder-unit", 1),
            KindDecl::new("finder-range", 1),
            KindDecl::new("finder-relations", 1),
            KindDecl::new("finder-overlays", 1),
            KindDecl::new("finder-known", 1),
            KindDecl::new("finder-reach", 1),
            KindDecl::new("teleport-x", 3),
            KindDecl::new("teleport-y", 1),
            KindDecl::new("teleport-pad", 1),
            KindDecl::new("move-x", 5),
            KindDecl::new("move-y", 1),
            KindDecl::new("move-escort-walk", 3),
            KindDecl::new("move-escorter-id", 3),
            KindDecl::new("move-owner-id", 2),
            KindDecl::new("move-own-x", 1),
            KindDecl::new("found-work-city", 2),
            KindDecl::new("move-in-x", 3),
            KindDecl::new("move-in-y", 1),
            KindDecl::new("move-direction", 3),
            KindDecl::new("move-player", 4),
            KindDecl::new("move-killer", 4),
            KindDecl::new("move-state", STATES.len() as i64),
            world("move-owner", 2),
            world("move-map", 1),
            KindDecl::new("move-hut-kind", 8),
            KindDecl::new("move-done", 2),
            KindDecl::new("move-hut-alone", 1),
            KindDecl::new("move-finder", 2),
            KindDecl::new("move-type", 3),
            KindDecl::new("move-job", 3),
            world("move-tile", 2),
            KindDecl::new("move-flags", JOB_ADDS.len() as i64),
            KindDecl::new("move-terrain", 2),
            KindDecl::new("move-building-id", 1),
            KindDecl::new("move-other", 2),
            KindDecl::new("move-unit-id", 4),
            KindDecl::new("move-site-city", 2),
            world("move-city", 2),
            world("found-unit", 4),
            world("found-owner", 2),
            world("found-city", 2),
            world("found-tile", 2),
            world("found-game", 2),
            world("found-map", 1),
            KindDecl::new("found-name", 5),
            KindDecl::new("found-id", 7),
            KindDecl::new("found-race", 2),
            KindDecl::new("found-player", 2),
            KindDecl::new("found-own-id", 2),
            KindDecl::new("found-turns", 5),
            world("capture-owner", 4),
            world("capture-loser", 2),
            world("capture-city", 3),
            KindDecl::new("capture-unit", 3),
            KindDecl::new("capture-player", 3),
            world("capture-citizen", 2),
            world("flip-city", 4),
            world("leader-unit", 4),
            KindDecl::new("move-unit-type", 2),
            KindDecl::new("move-unit-or-null", 2),
            KindDecl::new("move-unit-type-or-none", 3),
            world("production-city", 160),
            world("move-colony", 2),
            world("move-airbase", 2),
            world("move-radar-tower", 2),
            world("move-outpost", 2),
        ],
        looping: Some(Loop::First(FIRST)),
        value: Some(value),
        hooks: vec![
            Hook { slot: "sell_replaced", when: |name, _| name == "city_sell_replaced", run: production_replacements },
            Hook { slot: "map_cities", when: |_, bases| bases.iter().any(|b| uq::MOVE_WORLDS.contains(b)), run: settle_capitals_hook },
            Hook { slot: "map_cities", when: |_, _| true, run: move_citizens },
            Hook { slot: "map_cities", when: |_, _| true, run: move_popup },
            Hook { slot: "map_cities", when: |_, _| true, run: explore_port },
            Hook { slot: "map_cities", when: |_, _| true, run: take_answers },
            Hook { slot: "map_cities", when: |_, _| true, run: take_world },
            Hook { slot: "map_cities", when: |_, _| true, run: unlock_world },
            Hook { slot: "map_cities", when: |_, _| true, run: population_answers },
            Hook { slot: "map_cities", when: |_, _| true, run: raze_answers },
            Hook { slot: "map_cities", when: |_, _| true, run: founding_world },
            Hook { slot: "settle", when: |_, _| true, run: government_records },
            Hook { slot: "settle", when: |_, _| true, run: held_units },
            Hook { slot: "settle", when: |_, _| true, run: capture_kings },
            Hook { slot: "settle", when: |_, _| true, run: hut_alone },
            Hook { slot: "settle", when: |_, _| true, run: no_hut_under_units },
        ],
        // The moves' terrain changes ask the territory's map's lookups.
        copies: vec![CopyRule { slot: "territory", names: &[], bases: FIRST }],
        ..Module::default()
    }
}
