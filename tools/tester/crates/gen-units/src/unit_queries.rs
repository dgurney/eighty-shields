//! The units' queries (civ3/game/unit_queries.cpp). Core registers the
//! kinds among its combined ones, whose edge cases combine:
//!
//! - query-unit: the address of a unit of a world, which the kind writes to the named globals the
//!   queries read: the scenario's unit types (a few, with the abilities the queries test: the
//!   army's, radar, invisible and detects the invisible, and their movement, class, strengths, hit
//!   point bonus and road terrains), its experience levels, the RULE's move points of a move, the
//!   unit list and the tiles' units, whose stacks the tiles of the map-world (a global the entry
//!   sets too) start, the first four players' race, government, contacts and small wonders, the
//!   scenario's civilizations, whose has_trait is the callback thiscall1 (their vtables, which is
//!   all of them the code reads, among the other objects), the GAME object's alliances, and a few
//!   wonders that count for a ship's moves, with their cities (wonders()). The unit is mostly on
//!   the map, and its tile's stack holds it and the units of its army, of one type or several, or
//!   of a container that is no army or none (UNIT_WORLDS); its units are now and then armies of
//!   their own, and an army's top defender is mostly one of them. The other units are on the
//!   tiles around it;
//! - query-unit-type, query-owner: one of the world's unit types, mostly made a sea unit's, and an
//!   owner: one of the first four players mostly, -1 and 31 now and then, as the game passes (and
//!   the unit's own, or one of its world's, for a query-unit); query-mover, the same but one of
//!   the first four or -1 (the players the world sets up, whose race and wonders a type's moves
//!   read);
//! - query-ability: an ability, mostly one the queries test, else any of the 31 the callers pass;
//! - query-terrain: a terrain of the 14 (-1 now and then where real games' callers pass it);
//! - query-x, query-y: a place around the unit: mostly within 3 of it, now and then on the map's
//!   edges, always a tile of the map;
//! - query-game-setup, query-civ: a GAME object of its own, its playable civilizations and their
//!   alliances (none, a few, more than a file holds), and a civilization: mostly a playable one, else
//!   one it lacks or any;
//! - query-at-x, query-at-y: a world as a query-unit's, which the first makes, and a place around
//!   its unit, as query-x and query-y but mostly the unit's own, for the queries of who holds a
//!   tile (civ3/game/occupancy.cpp);
//! - query-filter, query-filter-arg: a filter of the count of the units on a tile, one of the 0x17
//!   the callers pass, and its arguments: -1, a player, an ability, a small number (a unit type, a
//!   strategy, a state or a container) or a command (COMMANDS); but the argument the filter takes as
//!   the player who sees the unit (FILTER_SEER) -1 or one of the 32;
//! - query-passenger: another unit of a query-unit's world, for the transports'
//!   (civ3/game/unit_moves.cpp): mostly one on its tile, else the unit itself or one around it;
//! - query-direction: neighbor_offset's index of a neighbouring tile, 1 to 8;
//! - attack-direction: the direction of an attack, which a retreat takes (civ3/game/fight.cpp): 1
//!   to 8, the attacker's to the defender's tile;
//! - query-step-x, query-step-y: a neighbour of the place of the query-x and query-y (or
//!   query-here-x and query-here-y) before them, mostly, else that place or one farther;
//! - query-pass-x, query-pass-y: as query-step-x and query-step-y, but mostly a neighbour next to
//!   a unit around that the zone of control would let attack (civ3/game/zone_of_control.cpp,
//!   past_a_unit), which the kind makes so: of the unit's class and another player's, with an
//!   attack against a weak defence, now and then the screen player's battle, and for a ship a city
//!   of the world there;
//! - query-here-x, query-here-y: as query-at-x and query-at-y, of a query-unit's world;
//! - query-near: another unit of a query-unit's world for the battle's odds, mostly one around it,
//!   else one on its tile or the unit itself;
//! - battle-rival: another unit of a battle-unit's world off its tile, mostly out of any army or
//!   transport and now and then of a faster type than the unit's (so that it may retreat), for a
//!   battle's candidate defender, else none;
//! - query-rival, query-strength: another unit of a query-unit's world for the choice of defender
//!   (civ3/game/combat.cpp), mostly one on its tile, else none or the unit itself, and a strength,
//!   mostly small so that two are often equal, now and then 0, 1 or any up to real games' 112.
//!
//! The kinds but the first of each pair need it first among the arguments (ecx, or x).

use crate::city_queries as cq;
use crate::player_queries as pq;
use crate::unit_commands::COMMANDS;
pub use crate::{place, place_sparse, read32};
use crate::{get_i32, get_u32, le_words, ljust, pick, put32, slots};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, BIG, DATA, DATA_SIZE, FIXED_SLOTS_END, M32};
use civ3_gen::random::Random;
use civ3_gen::state::{Placed, Sparse, State, Where};
use civ3_gen::util::OrdMap;
use civ3_gen_checks::{invariants, ranges, real_biq};
use civ3_gen_core::registry::{Hook, KindDecl, Loop, Module, Phase};
use civ3_gen_stubs::marks;
use civ3_gen_world::cx::{Ctx, Cx};
use civ3_gen_world::objects::WorldMap;
use civ3_gen_world::world;
use std::collections::HashSet;
use std::sync::LazyLock;

pub use marks::unit_queries::{BATTLE_PREFS_MAGIC, BATTLE_PREFS_MARK, STARTING};

// The unit, as far as the queries read it (civ3/include/civ3/game/unit.h): its fields and its list
// item at 0x1c, and the rest random bytes; in the zone of control's worlds (zoc()) as far as its
// animation's byte at 0x111.
pub const UNIT_SIZE: i64 = 0x230;
pub const ZOC_UNIT_SIZE: i64 = 0x390;
pub const UNIT_ITEM: i64 = 0x1C;
pub const TYPE_NAME: i64 = 0x08;
pub const UNIT_NAME: i64 = 0x74;
pub const UNIT_NAME_SIZE: i64 = 0x3C;
// The game's size of a unit, which the moves' worlds have (full()), and the commands'
// (unit_commands), whose screen reads its animation.
pub const FULL_UNIT_SIZE: i64 = 0x404;
pub const UNIT_ID: i64 = 0x20;
pub const UNIT_X: i64 = 0x24;
pub const UNIT_Y: i64 = 0x28;
pub const UNIT_OWNER: i64 = 0x34;
pub const UNIT_RACE: i64 = 0x38;
pub const UNIT_BARBARIAN_TRIBE: i64 = 0x3C;
pub const UNIT_TYPE: i64 = 0x40;
pub const UNIT_EXPERIENCE: i64 = 0x44;
pub const UNIT_STATUS: i64 = 0x48;
pub const UNIT_DAMAGE: i64 = 0x4C;
pub const UNIT_MOVES_USED: i64 = 0x50;
pub const UNIT_CONTAINER: i64 = 0x60;
pub const UNIT_STATE: i64 = 0x64;
pub const UNIT_ESCORTEE: i64 = 0x1C4;
pub const UNIT_OPPONENT: i64 = 0x248;
pub const UNIT_UNKNOWN_254: i64 = 0x254;
// Its animation's (civ3/include/civ3/engine/animation.h) that the zone of control reads: the art,
// whose 0x13c is a table of its kinds' animations (ART_KINDS of them), and a byte.
pub const UNIT_ART: i64 = 0x27C + 0xE4;
pub const UNIT_ANIMATION_111: i64 = 0x27C + 0x111;
pub const ART_SIZE: i64 = 0x140;
pub const ART_ANIMATIONS: i64 = 0x13C;
pub const ART_KINDS: i64 = 0x13;
pub const UNIT_CAPTIVE_RACE: i64 = 0x1EC;
pub const UNIT_1ED: i64 = 0x1ED;
pub const UNIT_22C: i64 = 0x22C;
pub const UNIT_244: i64 = 0x244;
pub const UNIT_ESCORTERS: i64 = 0x220;
// An army's id of its top defender.
pub const UNIT_TOP_DEFENDER: i64 = 0x1D0;
// A unit type (civ3/include/civ3/game/biq/unit_type.h) and its abilities.
pub const TYPE_SIZE: i64 = 0x138;
// The tile's word whose bits 12 to 15 are its terrain (the stub of its terrain_type).
pub const TILE_TERRAIN: i64 = 0x2C;
pub const TYPE_ZONE_OF_CONTROL: i64 = 0x04;
pub const TYPE_BOMBARD_STRENGTH: i64 = 0x48;
pub const TYPE_CAPACITY: i64 = 0x50;
pub const TYPE_SHIELD_COST: i64 = 0x54;
pub const TYPE_DEFENCE: i64 = 0x58;
pub const TYPE_ATTACK: i64 = 0x60;
pub const TYPE_RATE_OF_FIRE: i64 = 0x6C;
pub const TYPE_MOVEMENT: i64 = 0x70;
pub const TYPE_ABILITIES: i64 = 0x88;
/// The flag ability (biq/unit_type.h's flag_unit).
pub const FLAG_UNIT: i64 = 0xD;
pub const TYPE_UNIT_CLASS: i64 = 0x9C;
pub const TYPE_HIT_POINT_BONUS: i64 = 0xA4;
pub const TYPE_REQUIRES_SUPPORT: i64 = 0xD0;
pub const TYPE_MORE_ABILITIES: i64 = 0x130;
// Its words of which the moves' worlds change some bits (unit_move), and keep the others: its
// strategies and its special and worker actions; its five words of actions (orders, special and
// worker actions, air missions and the mix), each of the bits an action's id gives its word.
pub const TYPE_WORDS: [i64; 6] = [0x8C, 0xA8, 0xAC, 0xB0, 0xB4, 0xB8];
pub const TYPE_UPGRADE_TO: i64 = 0x78;
pub const TYPE_RESOURCES: i64 = 0x7C;
pub const TYPE_REQUIRED_TECH: i64 = 0x74;
pub const TYPE_AVAILABLE_TO: i64 = 0x90;
pub const TYPE_BASE_TYPE: i64 = 0xA0;
pub const ALL_BUT_BARBARIANS: i64 = 0xFFFFFFFE;
// The AI strategy of a defender (PRTO's ai_strategies bit 1).
pub const AI_DEFENCE: i64 = 2;
pub const TYPE_IGNORES: i64 = 0xC0;
pub const ARMY: i64 = 0x12;
pub const RADAR: i64 = 5;
pub const INVISIBLE: i64 = 7;
pub const DETECTS: i64 = 0x16;
pub const HIDDEN: i64 = 0x11;
// Those of the count's filters too: blitz, amphibious, 0xd and 0x1d.
pub const FILTERED: [i64; 4] = [2, 6, 0x0D, 0x1D];
// And those of moving and transport: wheeled, foot units, carrying only aircraft, foot units or
// tactical missiles, and tactical missiles; and of the path search's movement cost: all terrain as
// roads and sinking at sea or in the ocean.
pub const MOVING: [i64; 6] = [0, 1, 8, 0x0E, 0x17, 0x18];
pub const PATH: [i64; 3] = [4, 0x0B, 0x0C];
// The scenario's terrains (TERR, 0xf0 bytes) as many as a tile's terrain type gives, and their
// impassable bytes.
pub const TERR_SIZE: i64 = 0xF0;
pub const TERR_COUNT: i64 = 16;
pub const TERR_IMPASSABLE: i64 = 0x7A;
// The scenario's count of them: the 14 terrains (map.h), the rest records past it that the tiles'
// nibbles can name.
pub const TERRAINS: i64 = 14;
// Their defence bonuses (biq/terrain.h's and its landmark's).
pub const TERR_DEFENCE: [i64; 2] = [0x58, 0xA4];
pub const TESTED: [i64; 5] = [ARMY, RADAR, INVISIBLE, DETECTS, HIDDEN];
// The abilities under which player_can_build_unit (0x0056a7c0) asks more than a unit type's tech,
// race and resources: a king's, an army's and 0x10's.
pub const ALWAYS_EXCLUDED: i64 = (1 << 0x1D) | (1 << ARMY) | (1 << 0x10);
// The reached mark of a unit's fields of a network game's battle.
const NETWORK_BATTLE: Placed = Placed("network-battle");
// A great leader's ability (0x13), which its hurry and army ask (unit_commands.cpp,
// can_hurry_production).
pub const LEADERS: [i64; 1] = [0x13];
pub const SEA: i64 = 1;
// The bytes of the text labels' table that a battle reads, and that an attack's world reads
// (select_transport's label at 0x318).
const BATTLE_LABELS: i64 = 0xA8;
const LABELS_REACH: i64 = 0x31C;
// The RULE's defence bonuses that the odds and the bombards read.
const DEFENCE_BONUSES: [&str; 5] = [
    "scenario_river_defence_bonus",
    "scenario_fortification_defence_bonus",
    "scenario_fortress_defence_bonus",
    "scenario_citizen_defence_bonus",
    "scenario_building_defence_bonus",
];
const CITY_DEFENCE_BONUSES: [&str; 2] = ["scenario_citizen_defence_bonus", "scenario_building_defence_bonus"];
// The experience levels (EXPR, 0x2c bytes): their names, hit points and retreat bonuses.
pub const EXPR_SIZE: i64 = 0x2C;
pub const EXPR_NAME: i64 = 0x04;
pub const EXPR_HP: i64 = 0x24;
const EXPR_NAMES: [&[u8]; 4] = [b"Conscript", b"Regular", b"Veteran", b"Elite"];
pub const LEVELS: i64 = 4;
// The DIFF records: their size, barbarians' attack bonus, and the eight of the rules of Conquests
// (Chieftain to Sid), which a difficulty indexes.
pub const DIFF_SIZE: i64 = 0x7C;
pub const DIFF_FREE_SUPPORT: i64 = 0x5C;
pub const DIFF_AI_TRADE_RATE: i64 = 0x70;
pub const DIFF_BARBARIAN: i64 = 0x64;
pub const DIFFS: i64 = 8;
// A player's fields that the queries read (player.h), the scenario's civilizations (0x974 bytes, a
// vtable first), and how many of them the world has.
pub const PLAYER_SIZE: i64 = 0x20E4;
pub const PLAYER_UNIT_COUNT: i64 = 0x18C;
pub const PLAYER_RELATIONS: i64 = 0x1B0;
pub const PLAYER_WEARINESS: i64 = 0xCB0;
pub const PLAYER_IN_PRODUCTION: i64 = 0x148;
pub const PLAYER_LUXURY_RATE: i64 = 0x1A4;
pub const PLAYER_BY_STRATEGY: i64 = 0x108;
pub const PLAYER_GOLDEN_AGE_END: i64 = 0x3C;
pub const PLAYER_MOBILIZED: i64 = 0xA4;
pub const GAME_RANDOM_STATE: i64 = 0x5C;
// A state of the game's generator whose next step gives 1/32768, so that the next draw below that limit is 0.
pub const GAME_RANDOM_DRAWS_ZERO: i64 = 0xE7DCA683;
pub const PLAYER_RACE_FIELD: i64 = 0x20;
pub const PLAYER_FLAGS: i64 = 0x40;
// The sea's terrain (map.h's Map::Terrain), on its own base.
pub const SEA_TERRAIN: i64 = 12;
pub const PLAYER_ID: i64 = 0x1C;
pub const PLAYER_GOVERNMENT: i64 = 0xA0;
pub const PLAYER_SMALL_WONDER_CITIES: i64 = 0x15E8;
const MILITARY_MAP: i64 = 0x40;
// The bits of a player's contact with another but for the contact that real games' players have
// together (their values: 0 to 65, of the seven bits), and the military map, which they have with
// the contact alone.
const CONTACT_OTHERS: [i64; 10] = [0, 0, 2, 4, 8, 12, 14, 24, 28, 32];
pub const PLAYER_HASH: i64 = 0x20D0;
pub const PLAYERS: i64 = 4;
// A player's units by type (player.h's unit_type_counts, a pointer to an int16 per PRTO record) and its armies.
const PLAYER_TYPE_COUNTS: i64 = 0x15F0;
const PLAYER_ARMY_COUNT: i64 = 0x188;
pub const CIVS: i64 = 3;
pub const CIV_SIZE: i64 = 0x974;
pub const CITIES: i64 = 4;
// A city's name (city.h).
pub const CITY_NAME: i64 = 0x1E0;
// The lists by id (unit_list) and of the tiles' units (tile_units).
pub const LIST_SLOTS: i64 = 0x04;
pub const LIST_LAST: i64 = 0x10;
pub const NO_UNIT: i64 = 0x18;
pub const LIST_FREE_HEAD: i64 = 0x08;
pub const LIST_FREE_COUNT: i64 = 0x0C;
pub const LIST_CAPACITY: i64 = 0x14;
pub const UNIT_IDS: i64 = 16;
pub const TILE_UNIT: i64 = 0x0C;
pub const TILE_CITY: i64 = 0x1A;
// The GAME object's playable civilizations, their alliances and count.
pub const SETUP_CIVS: i64 = 0x08;
pub const SETUP_ALLIANCES: i64 = 0x0C;
pub const SETUP_COUNT: i64 = 0x10;

// The edge states' worlds: whether the unit is an army, on the map, how many units are in it, of
// one type or not, and whether one of them is an army of its own; and the move points of a move (2
// makes some armies' moves -1).
const UNIT_WORLDS: [(bool, bool, i64, bool, bool, i64); 8] = [
    (false, true, 0, true, false, 3),
    (true, false, 2, true, false, 3),
    (true, true, 0, true, false, 3),
    (true, true, 1, true, false, 3),
    (true, true, 3, true, false, 3),
    (true, true, 3, false, false, 3),
    (true, true, 2, true, true, 3),
    (true, true, 1, true, false, 1),
];
const OWNER_EDGES: i64 = 6;
const ABILITY_EDGES: i64 = 8;
const TERRAIN_EDGES: i64 = 2;
const PLACE_EDGES: i64 = 6;
// (A count past the 31 civilizations a file can hold, but never a negative one:
// set_playable_civ_count's arrays of a negative count are more than the game's memory, and the load
// ends.)
const SETUP_COUNTS: [i64; 4] = [0, 1, 3, 32];
const CIV_EDGES: i64 = 3;
// The filters the count's callers pass: 0 to 19 directly, 20 to 22 through the count at a unit's
// tile (0x005a6030), all of its 23.
const CALLED_FILTERS: i64 = 0x17;
const FILTER_ARGS: [i64; 4] = [M32, 1, 0x1D, 0x20000004];
// Which of its three arguments each filter takes as the player who sees the unit
// (civ3/game/occupancy.cpp's counted): 0, 1 or 2 for a, b or d.
const FILTER_SEER: [i64; 0x17] = [0, 1, 1, 1, 0, 0, 0, 0, 1, 0, 2, 2, 2, 1, 1, 1, 1, 0, 0, 0, 1, 0, 1];
// The neighbours of a tile (x + y is even on the map): the diagonal steps and the straight ones, two
// apart.
pub const NEIGHBOURS: [(i64, i64); 8] = [(1, -1), (2, 0), (1, 1), (0, 2), (-1, 1), (-2, 0), (-1, -1), (0, -2)];
// The callback the kinds' worlds use: the civilizations' has_trait.
pub const CIV_GUEST: &[(&str, Option<i64>)] = &[("thiscall1", None)];
// The kinds that make a world, before those that take from it.
const FIRST: &[&str] = &["query-unit", "query-bombarder", "query-unit-or-null", "query-opponent-ref", "battle-unit", "query-unit-type", "query-game-setup", "query-at-x"];
// The kinds of unit_move whose worlds are a move's.
pub const MOVE_WORLDS: [&str; 32] = [
    "move-game", "move-unit", "move-unit-item", "strike-unit", "attack-unit", "air-defence-unit", "move-owner", "move-map",
    "move-tile", "move-city", "finder", "move-colony", "move-airbase", "move-radar-tower", "move-outpost", "found-unit", "found-owner",
    "found-city", "found-tile", "found-game", "found-map", "capture-owner", "capture-loser", "capture-city", "capture-citizen",
    "flip-city", "leader-unit", "production-city",
    // A trespasser's bounce moves it (territory.cpp, unit_move), which reads its animation.
    "bounce-player",
    // The units' animations' resets and steps (civ3/engine/unit_art.cpp), which read them.
    "art-player", "refresh-unit", "step-units",
];
// The kinds of unit_move whose worlds are the founding's and the AI's.
pub const FOUND_WORLDS: [&str; 9] = [
    "found-unit", "found-owner", "found-city", "found-tile", "found-game", "found-map", "air-defence-unit", "leader-unit",
    "production-city",
];
// The flags of a unit's status that the game sets (0x005b3ab4, 0x005c74b1 and 0x0056be83, and the
// values of real games' units): bit 1, the air recon's bit 3, bits 4 to 6 and the sentry's 7 and 8,
// one at a time but for 1 and 6 together; bit 2, the attack this turn, is each state's own choice.
const STATUSES: [i64; 11] = [0, 0, 0, 2, 8, 16, 32, 64, 128, 256, 66];
// The escorters' slots that a unit's constructor resets its vector to, each free (-1).
pub const ESCORTER_SLOTS: i64 = 10;
const SMALL_WONDER_FLAGS: [i64; 13] = [0, 0, 1, 4, 5, 8, 16, 32, 64, 128, 256, 1025, 1026];
// The scenario's arrays' counts that a global names (the others by the record's offsets,
// ranges::static_field), and the scenario's field of each (ranges::SCENARIO_ARRAYS).
const COUNT_GLOBALS: [(&str, &str); 8] = [
    ("buildings", "scenario_building_count"),
    ("cultures", "scenario_culture_count"),
    ("civilizations", "scenario_civilization_count"),
    ("governments", "scenario_government_count"),
    ("terrains", "scenario_terrain_count"),
    ("unit_types", "scenario_unit_type_count"),
    ("worker_jobs", "scenario_worker_job_count"),
    ("techs", "scenario_tech_count"),
];
const SCENARIO_ARRAYS: [(&str, &str); 23] = [
    ("buildings", "building_count"),
    ("cities", "city_count"),
    ("citizens", "citizen_count"),
    ("civilizations", "civilization_count"),
    ("colonies", "colony_count"),
    ("cultures", "culture_count"),
    ("difficulties", "difficulty_count"),
    ("eras", "era_count"),
    ("espionage", "espionage_count"),
    ("experience", "experience_count"),
    ("governments", "government_count"),
    ("leaders", "leader_count"),
    ("resources", "resource_count"),
    ("start_locations", "start_location_count"),
    ("techs", "tech_count"),
    ("terrains", "terrain_count"),
    ("unit_types", "unit_type_count"),
    ("units", "unit_count"),
    ("worker_jobs", "worker_job_count"),
    ("world_sizes", "world_size_count"),
    ("game_setup.playable_civs", "game_setup.playable_civ_count"),
    ("rules.spaceship_parts", "rules.spaceship_part_count"),
    ("rules.culture_level_names", "rules.culture_level_count"),
];

// The masks of data/limits.toml that a type's words take their bits from.
static STRATEGY_BITS: LazyLock<i64> = LazyLock::new(|| ranges::bits("scenario.unit_types[]|ai_strategies"));
static ACTION_BITS: LazyLock<i64> = LazyLock::new(|| ranges::bits("scenario.unit_types[]|actions[]"));

/// The unit types and their count.
#[derive(Clone, Copy)]
pub struct UnitRules {
    pub types: i64,
    pub n: i64,
}

/// The query of a unit's world. A query-unit-type's has only `owners`, and `whole` false.
#[derive(Clone, Default)]
pub struct Query {
    pub owners: Vec<i64>,
    pub whole: bool,
    pub owner: i64,
    pub unit_type: i64,
    pub army: bool,
    pub armies: Vec<i64>,
    pub x: i64,
    pub y: i64,
    pub unit: i64,
    pub stack: Vec<i64>,
    pub near: Vec<i64>,
    /// (address, id).
    pub ids: Vec<(i64, i64)>,
    pub defended: Vec<i64>,
    /// (address, x, y, type).
    pub near_units: Vec<(i64, i64, i64, i64)>,
}

/// The x and y of the query-x and query-y.
#[derive(Default)]
pub struct Place(pub [i64; 2]);
struct Step((i64, i64));
struct Pass((i64, i64));
/// The playable civilizations of a query-game-setup.
struct Setup(Vec<i64>);
/// The filter (-1 before one is made) and its arguments so far.
struct Filter(i64, i64);

type Units = OrdMap<i64, Sparse>;

fn has_kind(ctx: &Ctx, kinds: &[&str]) -> bool {
    kinds.iter().any(|k| ctx.unit_kinds.contains(k))
}

/// The scenario's array `name` (its global scenario_<name>) at `address`, and its count of `n`
/// records, as the scenario always has one with its array (ranges::array_counts).
pub fn scenario_array(cx: &mut Cx, name: &str, address: i64, n: i64) {
    cx.st.write32(cx.places[&format!("scenario_{name}")], address);
    let named = COUNT_GLOBALS.iter().find(|(a, _)| *a == name).and_then(|(_, g)| cx.places.get(*g).copied());
    let count = named.or_else(|| {
        let field = SCENARIO_ARRAYS.iter().find(|(a, _)| *a == name).unwrap_or_else(|| panic!("no scenario array {name}")).1;
        ranges::static_field(ranges::record(), "scenario", field)
    });
    if let Some(count) = count {
        cx.st.write32(count, n);
    }
}

fn no_room(n: usize, stride: i64) -> GenError {
    GenError::NoRoom(format!("no room in the data region for {n} records {stride:#x} bytes apart"))
}

fn regions(cx: &Cx) -> Vec<(i64, i64)> {
    let mut out = vec![(DATA, DATA + DATA_SIZE)];
    if let Some(end) = cx.lay.wide_end {
        out.push((BIG, end));
    }
    out
}

/// An array of records `stride` bytes apart of which the code reads only the first dword: the
/// dwords, at places of their own; what lies between them is other objects'. Its address; `offset`
/// is the dword's in its record (the caller's array is the address less it). `base` ("" for none)
/// identifies the record to the range check when unused nominal bases coincide.
pub fn place_strided(cx: &mut Cx, words: &[i64], stride: i64, offset: i64, base: &str) -> Result<i64, GenError> {
    place_strided_spans(cx, words, stride, offset, base, 4)
}

/// place_strided with each record's first `length` bytes its own, the word at their start.
pub fn place_strided_spans(cx: &mut Cx, words: &[i64], stride: i64, offset: i64, base: &str, length: i64) -> Result<i64, GenError> {
    let n = words.len() as i64;
    let mut found = None;
    for (lo, hi) in regions(cx) {
        let floor = if lo == DATA { FIXED_SLOTS_END } else { 0x100 };
        let mut a = cx.lay.probe(cx.rng, lo + floor, hi - lo - 0x100 - stride * n - floor, 0, stride, n, length, 1000);
        if a.is_none() {
            // A crowded region: the first place that fits, if any.
            a = cx.lay.scan(lo + floor, hi - 0x100 - stride * n, 0x10, stride, n, length);
        }
        if a.is_some() {
            found = a;
            break;
        }
    }
    let a = found.ok_or_else(|| no_room(words.len(), stride))?;
    for (i, v) in words.iter().enumerate() {
        let at = a + stride * i as i64;
        cx.lay.push_span((at, at + length));
        cx.st.parts.push(vec![at, at + length, at - offset]);
        if !base.is_empty() {
            cx.st.typed_parts.push(((base.to_owned(), at - offset), vec![(at, at + length)]));
        }
        cx.st.write32(at, *v);
    }
    Ok(a)
}

/// An array of records `stride` bytes apart of which the code reads only the bytes each record's
/// list gives by their offsets (place_strided's way, for more than one dword): those at places of
/// their own, the rest other objects'. The first record's address; `base` has place_strided's
/// meaning.
pub fn place_records(cx: &mut Cx, records: &[Vec<(i64, Vec<u8>)>], stride: i64, base: &str) -> Result<i64, GenError> {
    let spans: Vec<(i64, i64)> = records
        .iter()
        .enumerate()
        .flat_map(|(i, r)| r.iter().map(move |(off, b)| (stride * i as i64 + off, stride * i as i64 + off + b.len() as i64)))
        .collect();
    let low = spans.iter().map(|s| s.0).min().expect("a record has bytes");
    let high = spans.iter().map(|s| s.1).max().expect("a record has bytes");
    let mut found = None;
    'regions: for (lo, hi) in regions(cx) {
        for _ in 0..1000 {
            let a = (lo + cx.rng.randrange(FIXED_SLOTS_END - low, hi - lo - 0x100 - high)) & !3;
            if spans.iter().all(|(s, e)| cx.lay.free(a + s, a + e)) {
                found = Some(a);
                break 'regions;
            }
        }
        // A crowded region: the first place that fits, if any.
        let mut a = lo + FIXED_SLOTS_END - low;
        while a < hi - 0x100 - high {
            if spans.iter().all(|(s, e)| cx.lay.free(a + s, a + e)) {
                found = Some(a);
                break 'regions;
            }
            a += 0x10;
        }
    }
    let a = found.ok_or_else(|| no_room(records.len(), stride))?;
    for (s, e) in &spans {
        cx.lay.push_span((a + s, a + e));
    }
    for (i, r) in records.iter().enumerate() {
        let start = a + stride * i as i64;
        for (off, b) in r {
            cx.st.parts.push(vec![start + off, start + off + b.len() as i64, start]);
        }
    }
    for (i, r) in records.iter().enumerate() {
        let start = a + stride * i as i64;
        if !base.is_empty() {
            let own = r.iter().map(|(off, b)| (start + off, start + off + b.len() as i64)).collect();
            cx.st.typed_parts.push(((base.to_owned(), start), own));
        }
        for (off, b) in r {
            cx.st.write(start + off, b);
        }
    }
    Ok(a)
}

/// A mask of a few of `bits`.
pub fn few(rng: &mut Random, bits: &[i64], share: f64) -> i64 {
    bits.iter().filter(|_| rng.random() < share).map(|b| 1i64 << b).sum()
}

/// n unit types of random bytes but for the fields the queries read, mostly small.
pub fn unit_types(rng: &mut Random, n: i64) -> Sparse {
    // TESTED + FILTERED + MOVING + PATH + NAVY + LEADERS, the navy's the abilities that the AI's
    // production counts its rivals' ships by (ai_production.cpp, rivals_navy: 0x10, and 0x14 the
    // armed ones).
    const ABILITIES: [i64; 21] = [ARMY, RADAR, INVISIBLE, DETECTS, HIDDEN, 2, 6, 0x0D, 0x1D, 0, 1, 8, 0x0E, 0x17, 0x18, 4, 0x0B, 0x0C, 0x10, 0x14, 0x13];
    let mut data = Sparse::new((TYPE_SIZE * n) as usize);
    for i in 0..n {
        let at = TYPE_SIZE * i;
        // A PRTO record's values, as the editor allows them: none negative, and one of the three
        // classes.
        let bombard = rng.randrange_to(3);
        put32(&mut data, at + TYPE_BOMBARD_STRENGTH, bombard);
        let rate = rng.randrange_to(4);
        put32(&mut data, at + TYPE_RATE_OF_FIRE, rate);
        let capacity = rng.choice(&[0, 0, 0, 1, 2, 4]);
        put32(&mut data, at + TYPE_CAPACITY, capacity);
        let defence = rng.randrange_to(13);
        put32(&mut data, at + TYPE_DEFENCE, defence);
        let attack = rng.randrange_to(13);
        put32(&mut data, at + TYPE_ATTACK, attack);
        let movement = rng.randrange(1, 5);
        put32(&mut data, at + TYPE_MOVEMENT, movement);
        let class = rng.choice(&[0, 0, SEA, SEA, 2]);
        put32(&mut data, at + TYPE_UNIT_CLASS, class);
        let cost = rng.choice(&[10, 10, 20, 30, 40, 60, 100]);
        put32(&mut data, at + TYPE_SHIELD_COST, cost);
        let zone = rng.choice(&[0, 1, 1]);
        put32(&mut data, at + TYPE_ZONE_OF_CONTROL, zone);
        let support = rng.choice(&[0, 1, 1, 1]);
        put32(&mut data, at + TYPE_REQUIRES_SUPPORT, support);
        let bonus = rng.randrange_to(2);
        put32(&mut data, at + TYPE_HIT_POINT_BONUS, bonus);
        let abilities = few(rng, &ABILITIES, 0.25);
        put32(&mut data, at + TYPE_ABILITIES, abilities);
        // Only an ability from 32 on reads it, which no caller asks for (coverage_table::EXCEPTIONS,
        // unit_type_has_ability).
        put32(&mut data, at + TYPE_MORE_ABILITIES, 0);
        // Its name, which a unit without one of its own shows.
        data.put((at + TYPE_NAME) as usize, &ljust(format!("Unit type {i}").as_bytes(), 32));
        // What it upgrades to, mostly none, else a later type (a chain that ends), and the resources
        // it needs, none: a type's are records'.
        let upgrade = if i == n - 1 || rng.random() < 0.7 { -1 } else { rng.randrange(i + 1, n) };
        put32(&mut data, at + TYPE_UPGRADE_TO, upgrade);
        data.put((at + TYPE_RESOURCES) as usize, &[0xFF; 12]);
        // The civilizations that can build it: every one but the barbarians (RACE 0), as most PRTO
        // records have it, or a few of them, as a civilization's unique unit's; it needs no tech
        // unless a world gives it one (unit_move::found).
        let available = if rng.random() < 0.7 { ALL_BUT_BARBARIANS } else { rng.getrandbits(32) & !1 };
        put32(&mut data, at + TYPE_AVAILABLE_TO, available);
        put32(&mut data, at + TYPE_REQUIRED_TECH, -1);
        // Of the bits the game defines (data/limits.toml).
        for off in TYPE_WORDS {
            let mask = if off == TYPE_WORDS[0] { *STRATEGY_BITS } else { *ACTION_BITS };
            let word = rng.getrandbits(32) & mask;
            put32(&mut data, at + off, word);
        }
        for t in 0..TERRAINS {
            let ignores = rng.choice(&[0u8, 0, 0, 1]);
            data.put((at + TYPE_IGNORES + t) as usize, &[ignores]);
        }
        if i < STARTING {
            // Every real scenario has units that every civilization can build from the start, of no
            // tech, resource or upgrade, land units of no special kind: its Workers (the first type
            // here) and a defender (the second, of the AI's defence strategy, which the cheapest
            // defender looks for), so a city can always build both.
            let abilities = get_u32(&data, at + TYPE_ABILITIES);
            put32(&mut data, at + TYPE_ABILITIES, abilities & !ALWAYS_EXCLUDED);
            put32(&mut data, at + TYPE_UNIT_CLASS, 0);
            put32(&mut data, at + TYPE_AVAILABLE_TO, ALL_BUT_BARBARIANS);
            put32(&mut data, at + TYPE_BASE_TYPE, -1);
            put32(&mut data, at + TYPE_UPGRADE_TO, -1);
            if i == 1 {
                let word = get_u32(&data, at + TYPE_WORDS[0]);
                put32(&mut data, at + TYPE_WORDS[0], word | AI_DEFENCE);
            }
        }
    }
    data
}

/// Player k's race: the barbarians' (RACE 0) for player 0 alone.
fn race_of(rng: &mut Random, k: i64) -> i64 {
    if k == 0 { 0 } else { rng.randrange(1, CIVS) }
}

fn owner(rng: &mut Random) -> i64 {
    if rng.random() < 0.85 { rng.randrange(1, PLAYERS) } else { 0 }
}

/// Whether the world is the zone of control's, a battle's, a retreat's (attack-direction), a
/// move's or one whose battles give kill credit (CREDIT_READERS, which reads the winner's
/// animation), whose units have their animation's fields and mostly small damage.
pub fn zoc(ctx: &Ctx) -> bool {
    has_kind(ctx, &["query-pass-x", "battle-unit", "attack-direction"]) || battle_world(ctx) || full(ctx)
        || CREDIT_READERS.contains(&ctx.function.as_str())
}

/// Whether the world is a battle's: a battle-unit's, or an attack's move (unit_move's
/// attack-unit).
pub fn battle_world(ctx: &Ctx) -> bool {
    has_kind(ctx, &["battle-unit", "attack-unit"])
}

/// Whether the world is a move's, whose units are as large as the game's.
pub fn full(ctx: &Ctx) -> bool {
    has_kind(ctx, &MOVE_WORLDS)
}

/// A spawned unit (world::unit_init) with the fields the queries read chosen as the game's units
/// have them: a type, a level, its army or transport, its flags of the attack this turn and the
/// others the game sets (the record's), moves used in thirds, its orders (unit_set_state,
/// 0x005b3040: the states up to 0x22) and whom it escorts.
#[allow(clippy::too_many_arguments)]
pub fn unit_object(rng: &mut Random, uid: i64, x: i64, y: i64, owner_: i64, ntypes: i64, container: i64, animated: bool, size: i64) -> Sparse {
    let mut data = Sparse::new(size as usize);
    world::unit_init(&mut data);
    if data.len() >= 0x38E {
        // The animation is idle until its art is loaded. Commands can reach any unit in the list,
        // not just the world's selected unit.
        data.put(0x38D, &[0]);
    }
    put32(&mut data, UNIT_ID, uid);
    put32(&mut data, UNIT_X, x);
    put32(&mut data, UNIT_Y, y);
    put32(&mut data, UNIT_OWNER, owner_);
    let unit_type = rng.randrange_to(ntypes);
    put32(&mut data, UNIT_TYPE, unit_type);
    let level = rng.randrange_to(LEVELS);
    put32(&mut data, UNIT_EXPERIENCE, level);
    put32(&mut data, UNIT_CONTAINER, container);
    // Its flag of an attack this turn now and then.
    let status = rng.choice(&STATUSES);
    let attacked = rng.choice(&[0, 0, 0, 4]);
    put32(&mut data, UNIT_STATUS, status | attacked);
    let moves = rng.choice(&[0, 0, 1, 3, 6, 9]);
    put32(&mut data, UNIT_MOVES_USED, moves);
    let any = rng.randrange_to(0x23);
    let state = rng.choice(&[0, 1, 0x0F, any]);
    put32(&mut data, UNIT_STATE, state);
    let escortee = rng.randrange(-1, UNIT_IDS);
    put32(&mut data, UNIT_ESCORTEE, escortee);
    if animated {
        let damage = rng.choice(&[0, 0, 0, 1, 2, 3]);
        put32(&mut data, UNIT_DAMAGE, damage);
        let byte = rng.choice(&[0u8, 1, 1]);
        data.put(UNIT_ANIMATION_111 as usize, &[byte]);
        // A network game's battle (fight.cpp): the byte that keeps a defensive bombard and the
        // battle from being fought here, the unit's opponent, and the player whose move it is
        // (unit_move.cpp), now and then; make_world marks them reached.
        if rng.random() < 0.15 {
            data.put(UNIT_244 as usize, &[1]);
        }
        if rng.random() < 0.3 {
            let opponent = rng.randrange_to(UNIT_IDS);
            put32(&mut data, UNIT_OPPONENT, opponent);
        }
        if rng.random() < 0.3 {
            let player = rng.randrange_to(PLAYERS);
            put32(&mut data, UNIT_UNKNOWN_254, player);
        }
    }
    // Its race, a civilization's, and its barbarian tribe (tribe()).
    let race = rng.randrange_to(CIVS);
    put32(&mut data, UNIT_RACE, race);
    let tribe_ = tribe(rng, owner_);
    put32(&mut data, UNIT_BARBARIAN_TRIBE, tribe_);
    // A captive's race now and then, a civilization's, -1 for none.
    let captive = if rng.random() < 0.8 { 0xFF } else { rng.randrange_to(CIVS) };
    data.put(UNIT_CAPTIVE_RACE as usize, &[captive as u8]);
    // Its name of its own, mostly none (its type's is shown then), a leader's or a renamed unit's
    // now and then.
    let name: &[u8] = if rng.random() < 0.85 { b"" } else { rng.choice(&[b"Hannibal" as &[u8], b"Old Ironsides", b"1st Army"]) };
    data.put(UNIT_NAME as usize, &ljust(name, UNIT_NAME_SIZE as usize));
    data
}

/// A unit's escorters as its constructor leaves them: ten free slots.
pub fn escorters(cx: &mut Cx, unit: i64) -> Result<(), GenError> {
    let first = place(cx, &[0xFF; 4 * ESCORTER_SLOTS as usize])?;
    let end = first + 4 * ESCORTER_SLOTS;
    cx.st.write(unit + UNIT_ESCORTERS, &le_words([first, end, end]));
    Ok(())
}

/// A unit's barbarian tribe: none but for the barbarians' (player 0), whose units have a tribe's
/// race or 0x4b, which the game gives a barbarian spawned without one (unit.h).
pub fn tribe(rng: &mut Random, owner_: i64) -> i64 {
    if owner_ != 0 {
        return -1;
    }
    let race = rng.randrange_to(CIVS);
    rng.choice(&[race, 0x4B])
}

/// Which city has each of n buildings, as a wonder's holder: an id of the world's cities, or -1, as
/// the array's allocation and a holder's loss leave it (city_production.cpp).
pub fn city_ids(rng: &mut Random, n: i64) -> Vec<u8> {
    let mut out = Vec::with_capacity(4 * n.max(1) as usize);
    for _ in 0..n.max(1) {
        let v = if rng.random() < 0.8 { rng.randrange_to(CITIES) } else { -1 };
        out.extend_from_slice(&(v as i32).to_le_bytes());
    }
    out
}

/// The wonders that a unit type's move points count (the players' queries' count_wonders_with_flag,
/// player_queries): a few buildings, great and small wonders mostly, whose flags are mostly the
/// ships' moves and safe sea travel (path_search), none obsolete, the cities of the great ones and
/// the city list, of cities mostly of the first players: as many buildings as a scenario has
/// (city_queries::BUILDING_COUNTS), the others plain improvements. The buildings' count.
pub fn wonders(cx: &mut Cx) -> Result<i64, GenError> {
    let n = cx.rng.choice(&cq::BUILDING_COUNTS);
    let chosen = if cx.rng.random() < 0.85 { cx.rng.randrange(1, 4) } else { 0 };
    let great = cx.rng.sample_indices(n as usize, chosen as usize);
    let mut data = Sparse::new((pq::BUILDING_SIZE * n) as usize);
    let function = cx.ctx.function.clone();
    for i in 0..n {
        let at = pq::BUILDING_SIZE * i;
        let rng = &mut *cx.rng;
        let kind = if great.contains(&(i as usize)) {
            rng.choice(&[pq::WONDER, pq::WONDER, pq::WONDER, pq::SMALL_WONDER, pq::WONDER | pq::SMALL_WONDER, 0])
        } else {
            0
        };
        let required = if rng.random() < 0.8 { M32 } else { rng.randrange_to(4) };
        put32(&mut data, at + pq::BUILDING_REQUIRED_GOVERNMENT, required);
        put32(&mut data, at + pq::BUILDING_OBSOLETE_BY, M32);
        // Its other characteristics and its small wonder's flags as real games' buildings have them
        // (bits 0 to 10, and one of the flags, two of them together).
        let characteristics = rng.getrandbits(11) & !(pq::WONDER | pq::SMALL_WONDER) | kind;
        put32(&mut data, at + pq::BUILDING_CHARACTERISTICS, characteristics);
        let flags = if kind != 0 { few(rng, &[0, 3, 14], 0.6) } else { 0 };
        put32(&mut data, at + pq::BUILDING_WONDER_FLAGS, flags);
        let small = if kind != 0 { rng.choice(&SMALL_WONDER_FLAGS) } else { 0 };
        put32(&mut data, at + pq::BUILDING_SMALL_WONDER_FLAGS, small);
        // And the defences that a city's defence adds of its buildings: a wonder's none mostly, now
        // and then a wall's (the Great Wall).
        put32(&mut data, at + cq::BUILDING_BOMBARD_DEFENCE, 0);
        let bonus = rng.choice(&[0, 0, 0, 100]);
        put32(&mut data, at + cq::BUILDING_DEFENCE_BONUS, bonus);
        // Its air and naval power, which a city's defence against them adds, mostly none.
        for field in [cq::BUILDING_AIR_POWER, cq::BUILDING_NAVAL_POWER] {
            let power = rng.choice(&[0, 0, 0, 1, 2]);
            put32(&mut data, at + field, power);
        }
        // What a city's building of it asks besides: no resources, and its flags (bit 31 alone now
        // and then, as the reader moves it).
        data.put((at + cq::BUILDING_REQUIRED_RESOURCES) as usize, &[0xFF; 8]);
        let flags = if rng.random() < 0.9 { few(rng, &cq::FLAGS[..cq::FLAGS.len() - 1], 0.15) } else { 1 << 31 };
        put32(&mut data, at + cq::BUILDING_FLAGS, flags | cq::barrier_bits(rng, &function));
    }
    cx.st.write32(cx.places["scenario_building_count"], n);
    let at = place_sparse(cx, &data)?;
    cx.st.write32(cx.places["scenario_buildings"], at);
    let ids = city_ids(cx.rng, n);
    let at = place(cx, &ids)?;
    cx.st.write32(cx.places["game"] + pq::GAME_WONDER_CITIES, at);
    let mut items = Vec::new();
    for c in 0..CITIES {
        let mut city = Sparse::new((cq::CITY_IMPROVEMENTS_TOO + 32).max(CITY_NAME + 24) as usize);
        // A player's, now and then any of the 32.
        let owner = if cx.rng.random() < 0.9 { cx.rng.randrange(1, PLAYERS) } else { cx.rng.randrange_to(32) };
        city.put(pq::CITY_OWNER as usize, &[owner as u8]);
        // Its id, its slot in the list: the founding inserts a city at its id's slot (city_founding.cpp's
        // id_list::insert).
        put32(&mut city, cq::CITY_ID, c);
        // A few of the buildings built, which a city's defences ask of it, and their copy, which the
        // game sets with them (city.h).
        let mut bits = [0u8; 32];
        for b in 0..n {
            if cx.rng.random() < 0.15 {
                bits[(b >> 3) as usize] |= 1 << (b & 7);
            }
        }
        city.put(cq::CITY_IMPROVEMENTS as usize, &bits);
        city.put(cq::CITY_IMPROVEMENTS_TOO as usize, &bits);
        // And its name, which a message about it copies.
        city.put(CITY_NAME as usize, &ljust(format!("City {c}").as_bytes(), 24));
        items.push((-1, place_sparse(cx, &city)? + pq::CITY_ITEM));
    }
    let list = cx.places["city_list"];
    let at = place(cx, &slots(items))?;
    cx.st.write32(list + pq::CITY_LIST_SLOTS, at);
    cx.st.write32(list + pq::CITY_LIST_LAST, CITIES - 1);
    Ok(n)
}

/// Every player's id, its index, as the game's are: those of the players not in the game too, whose
/// bits the code tests by it.
pub fn player_ids(cx: &mut Cx) {
    let players = cx.places["players"];
    for k in 0..32 {
        cx.st.write32(players + PLAYER_SIZE * k + PLAYER_ID, k);
    }
}

/// `count` draws of `population`, each of `width` bytes.
fn choice_bytes(rng: &mut Random, population: &[i64], width: usize, count: usize) -> Vec<u8> {
    let mut out = Vec::with_capacity(width * count);
    for _ in 0..count {
        out.extend_from_slice(&rng.choice(population).to_le_bytes()[..width]);
    }
    out
}

/// The first players' fields that the queries read, where the game's players are (the tester's place
/// of `players` and those after it): their race, government and small wonders' cities, and their
/// contacts with each other.
pub fn players(cx: &mut Cx, buildings: i64) -> Result<(), GenError> {
    player_ids(cx);
    let at_players = cx.places["players"];
    let named = |name: &str| cx.places.get(name).copied();
    // Contact both ways (invariants::relations), the other bits each side's, of the seven that the
    // game sets (player.h's Contact, the values of real games').
    let contacts = invariants::contacts(
        cx.rng,
        &mut |rng| if rng.random() < 0.25 { MILITARY_MAP } else { rng.choice(&CONTACT_OTHERS) },
        0.5,
        invariants::PLAYERS,
    );
    // The tables' vtable (player.h's PlayerHash: 7 slots), which nothing the queries call reads.
    let vtable = cx.lay.place(cx.rng, 0x1C, 0)?;
    let rows: Vec<usize> = (0..PLAYERS as usize).collect();
    invariants::toward(cx.st, at_players, invariants::PLAYER_CONTACT, &contacts, &rows, 4);
    let (luxury, science, tax) = (named("players_luxury_rate"), named("players_science_rate"), named("players_tax_rate"));
    let golden_at = named("players_golden_age_end");
    let relations_at = named("players_relations");
    let flags_at = named("players_flags");
    let hash_at = named("players_hash");
    let race_at = cx.places["players_race"];
    let contact_at = cx.places["players_contact"];
    for k in 0..PLAYERS {
        let off = PLAYER_SIZE * k;
        let at = at_players + off;
        // Its luxury, science and tax rates, in tenths, together ten, at their named globals too (some
        // science in real games).
        let lux = cx.rng.choice(&[0, 0, 1, 2]);
        let sci = cx.rng.randrange(1, 10 - lux + 1);
        for (field, global, v) in [(PLAYER_LUXURY_RATE, luxury, lux), (PLAYER_LUXURY_RATE + 4, science, sci), (PLAYER_LUXURY_RATE + 8, tax, 10 - lux - sci)] {
            cx.st.write32(at + field, v);
            if let Some(g) = global {
                cx.st.write32(g + off, v);
            }
        }
        // Its units by AI strategy and those in production (player.h's units_by_strategy and
        // units_in_production), few; and the turn its golden age ends, mostly none (-1), at its named global
        // too.
        for field in [PLAYER_BY_STRATEGY, PLAYER_IN_PRODUCTION] {
            let counts = choice_bytes(cx.rng, &[0, 0, 0, 1, 2, 5], 2, 32);
            cx.st.write(at + field, &counts);
        }
        let golden = if cx.rng.random() < 0.8 { -1 } else { cx.rng.randrange(20, 200) };
        // Whether it is mobilized (player.h's 0xa4): not, as in most games.
        cx.st.write32(at + PLAYER_MOBILIZED, 0);
        cx.st.write32(at + PLAYER_GOLDEN_AGE_END, golden);
        if let Some(g) = golden_at {
            cx.st.write32(g + off, golden);
        }
        // Its war weariness by other player (player.h's 0xcb0), mostly none: the code that indexes the
        // wars after it by a holder of none (-1) reads the last one's top byte
        // (unit_ai_bombard_value).
        let weariness = choice_bytes(cx.rng, &[0, 0, 0, 1, 3], 4, 32);
        cx.st.write(at + PLAYER_WEARINESS, &weariness);
        // Its counts by other player of each of the 19 kinds (player.h's relations, units lost and
        // destroyed among them, which a unit's death adds to), small as a game's are.
        let counts = choice_bytes(cx.rng, &[0, 0, 0, 1, 3, 12], 4, 32 * 19);
        cx.st.write(at + PLAYER_RELATIONS, &counts);
        if let Some(g) = relations_at {
            cx.st.write(g + off, &counts);
        }
        let government = cx.rng.randrange_to(4);
        cx.st.write32(at + PLAYER_GOVERNMENT, government);
        let ids = city_ids(cx.rng, buildings);
        let small = place(cx, &ids)?;
        cx.st.write32(at + PLAYER_SMALL_WONDER_CITIES, small);
        // Its flags (player.h's 0x40), of the nine bits real games' players have, at its named global
        // too.
        let flags = cx.rng.getrandbits(9) & 0x1FC;
        cx.st.write32(at + PLAYER_FLAGS, flags);
        if let Some(g) = flags_at {
            cx.st.write32(g + off, flags);
        }
        // The code indexes these from the first player's, which the tester keeps at places of their own
        // (players_race, players_contact). The barbarians' race (RACE 0) is player 0's alone, as in
        // every game.
        let race = race_of(cx.rng, k);
        cx.st.write32(race_at + off, race);
        for o in 0..PLAYERS {
            cx.st.write32(contact_at + off + 4 * o, contacts[k as usize][o as usize]);
        }
        // Its table of the improvements it has without building them (a city's has_improvement asks it),
        // empty, as a game's start leaves it: the worlds of cities give theirs keys
        // (city_queries::hash_table).
        let table = le_words([vtable, 0, 0, 0, cq::HASH_MASK]);
        cx.st.write(at + PLAYER_HASH, &table);
        if let Some(g) = hash_at {
            cx.st.write(g + off, &table);
        }
    }
    // No contact between the world's players and the others, nor among the others, as a game keeps
    // players that are not in it.
    for k in 0..32 {
        let first = if k >= PLAYERS { 0 } else { PLAYERS };
        cx.st.write(contact_at + PLAYER_SIZE * k + 4 * first, &vec![0; (4 * (32 - first)) as usize]);
    }
    // And every other player's civilization (a player's race, its RACE record), which the code looks up
    // of any player it is given, and its counts of the units it has lost and destroyed (the relations'
    // kinds 5 and 17), which a unit's death adds to for whichever player its race and killer are of;
    // the original indexes those from the first player's too (players_race, players_relations, places
    // of their own).
    for k in PLAYERS..32 {
        let off = PLAYER_SIZE * k;
        let race = race_of(cx.rng, k);
        cx.st.write32(at_players + off + PLAYER_RACE_FIELD, race);
        cx.st.write32(race_at + off, race);
        for o in 0..32 {
            for kind in [5, 17] {
                let v = cx.rng.choice(&[0, 0, 1, 3]);
                cx.st.write32(at_players + off + PLAYER_RELATIONS + 4 * (19 * o + kind), v);
                if let Some(g) = relations_at {
                    cx.st.write32(g + off + 4 * (19 * o + kind), v);
                }
            }
        }
    }
    Ok(())
}

/// The rules and the players of a world: unit types, experience levels, the move points of a move,
/// the defence bonuses, the civilizations, the GAME object's alliances and the players' queries'
/// world. `rate` is the RULE's road movement rate, drawn without one.
pub fn rules(cx: &mut Cx, rate: Option<i64>) -> Result<UnitRules, GenError> {
    if let Some(r) = cx.ctx.get::<UnitRules>() {
        return Ok(*r);
    }
    // The game's random state (game.h's 0x5c), which the battles and the AI draw from: a seed's,
    // never 0.
    let game = cx.places["game"];
    let seed = cx.rng.randrange(1, 1 << 32);
    cx.st.write32(game + GAME_RANDOM_STATE, seed);
    if cx.ctx.function == "fighter_fight" {
        cx.st.write32(BATTLE_PREFS_MARK, BATTLE_PREFS_MAGIC);
        let prefs = cx.rng.choice(&[0, 0x400, 0x1800400]);
        cx.st.write32(game + 0x20, prefs);
    }
    let entry = cx.guests["thiscall1"].entry();
    let vtable = place(cx, &le_words([entry]))?;
    let at = place_strided(cx, &[vtable; CIVS as usize], CIV_SIZE, 0, "")?;
    scenario_array(cx, "civilizations", at, CIVS);
    let buildings = wonders(cx)?;
    players(cx, buildings)?;
    let n = cx.rng.randrange(2, 7);
    let data = unit_types(cx.rng, n);
    // With a record's room before the first in the military advisor's tests, whose world ends the name the menu
    // reads there (gen-ui's advisor_military.rs, a type of -1): the game's records are a heap block, the bytes before
    // it the heap's, where a placement at a region's start has none.
    let types = if cx.ctx.function.starts_with("military_advisor") {
        let mut room = Sparse::new((TYPE_SIZE + TYPE_SIZE * n) as usize);
        for (at, bytes) in data.runs() {
            room.put(TYPE_SIZE as usize + at, bytes);
        }
        place_sparse(cx, &room)? + TYPE_SIZE
    } else {
        place_sparse(cx, &data)?
    };
    cx.st.write32(cx.places["scenario_unit_types"], types);
    // Their count, which the units' types index (invariants::unit_record).
    cx.st.write32(cx.places["scenario_unit_type_count"], n);
    experience_levels(cx)?;
    if cx.places.contains_key("scenario_difficulties") {
        let mut diffs = Sparse::new((DIFF_SIZE * DIFFS) as usize);
        for i in 0..DIFFS {
            // Its free support beyond the government's, and per city, as the stock rules' (more at the
            // lower levels), and the barbarians' attack bonus.
            let at = DIFF_SIZE * i + DIFF_FREE_SUPPORT;
            let free = cx.rng.choice(&[0, 2, 4, 6]);
            let per_city = cx.rng.choice(&[0, 0, 1, 2]);
            let bonus = cx.rng.choice(&[0, 25, 50, 100]);
            put32(&mut diffs, at, free);
            put32(&mut diffs, at + 4, per_city);
            put32(&mut diffs, at + 8, bonus);
        }
        let at = place_sparse(cx, &diffs)?;
        scenario_array(cx, "difficulties", at, DIFFS);
    }
    if let Some(&g) = cx.places.get("players_difficulty") {
        for k in 0..PLAYERS {
            let v = cx.rng.randrange_to(DIFFS);
            cx.st.write32(g + PLAYER_SIZE * k, v);
        }
    }
    // The RULE's defence bonuses (a river's, a fortification's, a fortress's, and a city's citizens' and
    // buildings' against a bombard), which the odds and the bombards add to a defence: as the editor
    // allows them, none negative. A city's against a bombard the standard rules' 16, as real games'
    // rules have it: a bombard's odds divide by the bombarder's strength plus it, and a type may have
    // no strength.
    for name in DEFENCE_BONUSES {
        if let Some(&g) = cx.places.get(name) {
            let v = if CITY_DEFENCE_BONUSES.contains(&name) { 16 } else { cx.rng.choice(&[0, 25, 50, 100, 200]) };
            cx.st.write32(g, v);
        }
    }
    // And the city levels' (town, city, metropolis), by their sizes.
    if let Some(&sizes) = cx.places.get("scenario_city_level_max_size") {
        let bonuses = cx.places["scenario_city_level_defence_bonus"];
        let town = cx.rng.choice(&[4, 6, 8]);
        let city = cx.rng.choice(&[8, 12, 16]);
        for (k, v) in [town, city, 1000].into_iter().enumerate() {
            cx.st.write32(sizes + 4 * k as i64, v);
            let bonus = cx.rng.choice(&[0, 50, 100]);
            cx.st.write32(bonuses + 4 * k as i64, bonus);
        }
    }
    // The RULE's road movement rate, which the moves divide by: 1 at least.
    let rate = match rate {
        Some(r) => r,
        None => cx.rng.choice(&[3, 3, 3, 1, 2]),
    };
    cx.st.write32(cx.places["scenario_road_movement_rate"], rate);
    // The terrains' dwords that hold their impassable bytes, all the code reads of them, the rest other
    // objects'. Its bools (allow cities and colonies, impassable, impassable by wheeled), as a TERR
    // record has them.
    let mut words = Vec::with_capacity(TERR_COUNT as usize);
    for _ in 0..TERR_COUNT {
        let rng = &mut *cx.rng;
        let (a, b) = (rng.choice(&[0, 1, 1]), rng.choice(&[0, 1, 1]));
        let (c, d) = (rng.choice(&[0, 0, 0, 1]), rng.choice(&[0, 0, 0, 1]));
        words.push(a | b << 8 | c << 16 | d << 24);
    }
    if let Some(&labels) = cx.places.get("text_labels") {
        // select_transport's label of a transport's room (the 0xc5th; the 0xc6th after it holds it too), a
        // text of its own.
        let text: &[u8] = cx.rng.choice(&[b"room\0" as &[u8], b"\0", b"spaces left\0"]);
        let label = place(cx, text)?;
        let at = place_strided(cx, &[label, label], 4, 0x314, "")?;
        cx.st.write32(labels, at - 0x314);
    }
    if let Some(&screen) = cx.places.get("screen_player") {
        let v = cx.rng.randrange_to(PLAYERS);
        cx.st.write32(screen, v);
    }
    if cx.places.contains_key("scenario_terrains") {
        // And their defence bonuses, a terrain's and its landmark's, which the odds and the bombards add
        // to a defence (as the editor allows them, none negative); the bytes between are other objects'.
        // The worlds whose code weighs a defence: a battle's, a move's, the zone of control's and a
        // bombard's.
        if zoc(cx.ctx) || cx.ctx.unit_kinds.contains("bombard-unit") {
            let mut records = Vec::with_capacity(words.len());
            for w in &words {
                let mut record = Vec::with_capacity(3);
                for off in TERR_DEFENCE {
                    let bonus = cx.rng.choice(&[0, 0, 10, 25, 50, 100]);
                    record.push((off, le_words([bonus])));
                }
                record.push((TERR_IMPASSABLE - 2, le_words([*w])));
                records.push(record);
            }
            let at = place_records(cx, &records, TERR_SIZE, "scenario.terrains[]")?;
            scenario_array(cx, "terrains", at, TERRAINS);
        } else {
            let at = place_strided(cx, &words, TERR_SIZE, TERR_IMPASSABLE - 2, "scenario.terrains[]")?;
            scenario_array(cx, "terrains", at - TERR_IMPASSABLE + 2, TERRAINS);
        }
    }
    // The GAME object's alliances, of the civilizations or others.
    let count = cx.rng.randrange_to(CIVS + 1);
    // The playable civilizations: RACE records but the barbarians' (0).
    let civ_ids: Vec<i64> = (0..count).map(|_| cx.rng.randrange(1, CIVS)).collect();
    let alliances: Vec<i64> = (0..count).map(|_| cx.rng.choice(&[0, 0, 1, 2])).collect();
    let setup = cx.places["game_setup"];
    let at = place(cx, &or_empty(le_words(civ_ids)))?;
    cx.st.write32(setup + SETUP_CIVS, at);
    let at = place(cx, &or_empty(le_words(alliances)))?;
    cx.st.write32(setup + SETUP_ALLIANCES, at);
    cx.st.write32(setup + SETUP_COUNT, count);
    let r = UnitRules { types, n };
    cx.ctx.set(r);
    Ok(r)
}

/// `data`, or four zero bytes where it is empty.
fn or_empty(data: Vec<u8>) -> Vec<u8> {
    if data.is_empty() { vec![0; 4] } else { data }
}

/// A list's capacity with `used` slots in use: the game's lists start with 100 slots and double (the
/// values of real games' lists: 100 to 1600), and one holds a slot more than its last at least.
pub fn capacity(used: i64) -> i64 {
    let mut n = 100;
    while n <= used {
        n *= 2;
    }
    n
}

/// The tested functions whose copies reach a battle's kill credit (civ3/game/combat_credit.cpp's score_kill):
/// the battle's, the bombard's, the interceptions' (unit_try_flying_over_tile's air combat) and the moves and
/// missions that fight or fly over a tile, and the network's interception (mp_receive_intercepted).
pub const CREDIT_READERS: &[&str] = &[
    "fighter_fight", "fighter_bombard_tile", "fighter_air_combat", "fighter_finish_air_combat", "unit_attack", "unit_step",
    "unit_escorted_step", "main_screen_move_unit", "unit_try_flying_over_tile", "unit_airdrop", "unit_airdrop_passengers",
    "unit_precision_strike", "unit_attack_tile", "unit_prepare_bombard", "unit_ai_air_bombard", "unit_ai_air_defence",
    "unit_ai_air_transport", "unit_ai_offence", "unit_carry_out_orders", "main_screen_left_up", "main_screen_left_released",
    "main_screen_perform_action", "main_screen_unit_action", "mp_receive_intercepted",
];

/// What the kill credit reads beyond a battle's units: the type a battle's leader is
/// (scenario_battle_created_unit, a type of the world's), each player's counts of its units by
/// type, which it reads for that type's (player.h 0x15f0, also in the players_ global): the
/// world's units on the unit list and a few of the game's elsewhere, as players' counts of
/// their units are; the types' enslavement (PRTO's enslave-results-in at 0xf4, none or a type,
/// and the action bit 0x40000 of 0xac that allows it); and the unit that a player's new unit's
/// stub gives (SPAWNED_UNIT), the leader or the slave it makes: of the world's types, with no
/// name, as the spawn's init leaves it.
pub fn credit_reads(cx: &mut Cx, r: UnitRules) -> Result<(), GenError> {
    let leader = cx.rng.randrange_to(r.n);
    cx.st.write32(cx.places["scenario_battle_created_unit"], leader);
    let list = cx.places["unit_list"];
    let (slots_at, last) = (read32(cx.st, list + LIST_SLOTS), read32(cx.st, list + LIST_LAST));
    let mut counts = vec![vec![0i64; r.n as usize]; 32];
    for i in 0..=last {
        let item = read32(cx.st, slots_at + 8 * i + 4);
        if item == 0 {
            continue;
        }
        let (owner, kind) = (read32(cx.st, item - UNIT_ITEM + UNIT_OWNER), read32(cx.st, item - UNIT_ITEM + UNIT_TYPE));
        if owner < 32 && kind < r.n {
            counts[owner as usize][kind as usize] += 1;
        }
    }
    let (players, counts_global) = (cx.places["players"], cx.places["players_unit_type_counts"]);
    for (p, row) in counts.iter().enumerate() {
        let bytes: Vec<u8> = row.iter().flat_map(|n| ((n + cx.rng.choice(&[0, 0, 0, 1])) as i16).to_le_bytes()).collect();
        let a = place(cx, &bytes)?;
        cx.st.write32(players + PLAYER_SIZE * p as i64 + 0x15F0, a);
        cx.st.write32(counts_global + PLAYER_SIZE * p as i64, a);
    }
    for i in 0..r.n {
        let t = r.types + TYPE_SIZE * i;
        let enslaves = if cx.rng.random() < 0.4 { M32 } else { cx.rng.randrange_to(r.n) };
        cx.st.write32(t + 0xF4, enslaves);
        let action = read32(cx.st, t + 0xAC) & !0x40000;
        cx.st.write32(t + 0xAC, action | if cx.rng.random() < 0.5 { 0x40000 } else { 0 });
    }
    let mut unit = Sparse::new(UNIT_SIZE as usize);
    let words: Vec<i64> = (0..0x40).map(|_| cx.rng.getrandbits(32)).collect();
    let vtable = place(cx, &le_words(words))?;
    unit.put_u32(0, vtable);
    unit.put_u32(UNIT_TYPE as usize, cx.rng.randrange_to(r.n));
    unit.put_u32(UNIT_ID as usize, cx.rng.randrange(UNIT_IDS, 0x200));
    unit.put(UNIT_NAME as usize, &[0]);
    let at = place_sparse(cx, &unit)?;
    cx.st.write32(marks::city_turn::SPAWNED_UNIT, at);
    Ok(())
}

/// The free room of a list's slots past the `used` in use, to its capacity (list_room's).
pub fn spare_slots(used: i64) -> Vec<u8> {
    slots((0..capacity(used) - used).map(|_| (-1, 0)))
}

/// A list's capacity (capacity()), without a free list, as a list that only grew leaves it.
pub fn list_room(st: &mut State, at: i64, used: i64) {
    st.write32(at + LIST_FREE_HEAD, M32);
    st.write32(at + LIST_FREE_COUNT, 0);
    st.write32(at + LIST_CAPACITY, capacity(used));
}

/// The tile the map's lookup gives (x, y), as the original's index, or the dummy tile for one outside
/// its tiles.
pub fn tile_of(m: &WorldMap, x: i64, y: i64) -> i64 {
    let index = ((m.width >> 1) * y + ((x & 0xFFFF) >> 1)) & 0xFFFF;
    m.tiles.get(index as usize).copied().unwrap_or(m.dummy)
}

fn type_of(units: &Units, i: i64) -> i64 {
    get_u32(unit(units, i), UNIT_TYPE)
}

fn unit(units: &Units, i: i64) -> &Sparse {
    units.get(&i).expect("a unit of the world")
}

fn unit_mut(units: &mut Units, i: i64) -> &mut Sparse {
    units.get_mut(&i).expect("a unit of the world")
}

fn place_of(d: &Sparse) -> (i64, i64) {
    (get_i32(d, UNIT_X), get_i32(d, UNIT_Y))
}

/// (container, x, y) of each unit: whom a unit of an army's type holds on its own tile.
fn holders(units: &Units) -> HashSet<(i64, i64, i64)> {
    units
        .iter()
        .map(|(_, d)| {
            let (x, y) = place_of(d);
            (get_i32(d, UNIT_CONTAINER), x, y)
        })
        .collect()
}

/// A unit's world (the module's doc), and the unit.
pub fn make_world(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let mut m = cx.ctx.world_map.clone().expect("a query-unit needs a map-world for its map");
    let (is_army, mut on_map, mut members, same, mut nested, rate) = match edge {
        Some(e) => {
            let (a, b, c, d, e, f) = UNIT_WORLDS[e];
            (a, b, c, d, e, Some(f))
        }
        None => {
            let rng = &mut *cx.rng;
            let (a, b, c, e) = (rng.random() < 0.6, rng.random() < 0.9, rng.randrange_to(4), rng.random() < 0.15);
            (a, b, c, rng.random() < 0.6, e, None)
        }
    };
    // A battle's army has a member at least on its own tile, which its fighter finds by the tile's chain
    // of units and divides its hit points among: the game sends no empty army into a battle, nor a unit
    // off the map.
    let battle = battle_world(cx.ctx);
    if battle {
        members = members.max(1);
        on_map = true;
        nested = false;
        // The nearest city that a retreat asks for (find_nearest_city's stub): none of a battle's world,
        // whose cities have their owners alone; a city's world gives one of its own.
        cx.st.write32(marks::city_turn::NEAREST_CITY, 0);
    }
    let r = rules(cx, rate)?;
    let (types, ntypes) = (r.types, r.n);
    let rate_at = cx.places["scenario_road_movement_rate"];
    let is_full = full(cx.ctx);
    // A move's army without units (on its tile) has the road rate less one move points (max_move_points),
    // none at a rate of 1, by which the moves and the AI divide (unit_ai_offence, 0x004513a2): such an army has a
    // unit, on the map.
    let ai = cx.ctx.function.starts_with("unit_ai_");
    if (is_full || ai) && is_army && read32(cx.st, rate_at) == 1 {
        members = members.max(1);
        on_map = true;
    }
    // The AI moves (and founds cities with) units on the map, whose places its counts of the units there
    // find. Strike orders also start on it.
    let founding = has_kind(cx.ctx, &FOUND_WORLDS);
    if founding
        || cx.ctx.unit_kinds.contains("strike-order-unit")
        || cx.ctx.unit_kinds.contains("moves-animator")
        || cx.ctx.unit_kinds.contains("frame-animator")
    {
        on_map = true;
    }
    // A unit's turn and a group's go-to count its visits of its tile, by the tile's index, in the trade network's
    // array of the map's tiles (unit_orders.cpp): the original's read of a unit's off the map would be past the
    // array's end, so that no game gives such a unit its turn.
    if ["unit_take_turn", "unit_group_turn", "unit_standing_orders"].contains(&cx.ctx.function.as_str()) {
        on_map = true;
    }
    // The city site is drawn for a unit that unit_draw draws on the map (0x005cc2d4).
    if cx.ctx.function == "main_screen_draw_city_site" {
        on_map = true;
    }
    let (w, h) = (m.width, m.height);
    let (ux, uy) = if on_map {
        let x = cx.rng.randrange_to(w);
        (x, cx.rng.randrange_to(h))
    } else {
        // Off the map, as init leaves a unit.
        (-1, -1)
    };
    // The unit's tile is its place's alone, as a game's tiles are: the world's map has few tiles that its places
    // share, and a unit of another place whose tile were the unit's would be on its tile's units (tile_units), where
    // a battle's choice of defender (combat.cpp's walk_defenders) and the stacks' walks find them.
    if on_map && m.pool.len() > 1 {
        let own = ((m.width >> 1) * uy + ((ux & 0xFFFF) >> 1)) & 0xFFFF;
        if let Some(&tile) = m.tiles.get(own as usize) {
            let others: Vec<i64> = m.pool.iter().copied().filter(|t| *t != tile).collect();
            for i in 0..m.tiles.len() {
                if i as i64 != own && m.tiles[i] == tile {
                    // By the place's index, so that no draw moves the world's after it.
                    let t = others[i % others.len()];
                    m.tiles[i] = t;
                    cx.st.write32(m.array + 4 * i as i64, t);
                }
            }
            cx.ctx.world_map = Some(m.clone());
        }
    }
    // The ids of the unit list's slots: the unit, its army's units, units whose container is no army or
    // none, and units around it.
    let ids = cx.rng.sample_indices(UNIT_IDS as usize, UNIT_IDS as usize);
    let uid = ids[0] as i64;
    let mut rest: Vec<i64> = ids[1..].iter().map(|i| *i as i64).collect();
    let animated = zoc(cx.ctx);
    // The animator's draw of its units reads their animations whole (map_view.rs's units-animator), and so does a unit's
    // move, wherever a test copies one (MOVE_COPY: unit_move.cpp's move, Animation+0x111).
    let moves = cx.guests.contains_key(marks::unit_move::MOVE_COPY);
    let size = if is_full || moves || cx.ctx.unit_kinds.contains("command-unit") || cx.ctx.unit_kinds.contains("units-animator") {
        FULL_UNIT_SIZE
    } else if animated {
        ZOC_UNIT_SIZE
    } else {
        UNIT_SIZE
    };
    let new = |rng: &mut Random, i: i64, x: i64, y: i64, container: i64| {
        let o = owner(rng);
        unit_object(rng, i, x, y, o, ntypes, container, animated, size)
    };
    let mut units: Units = OrdMap::default();
    let container = if cx.rng.random() < 0.9 { -1 } else { *rest.last().unwrap() };
    units.insert(uid, new(cx.rng, uid, ux, uy, container));
    // A founder is a civilization's, never the barbarians' (player 0).
    if founding && get_u32(unit(&units, uid), UNIT_OWNER) == 0 {
        let v = cx.rng.randrange(1, PLAYERS);
        put32(unit_mut(&mut units, uid), UNIT_OWNER, v);
    }
    let mut stack = vec![uid];
    let member_type = cx.rng.randrange_to(ntypes);
    let mut army_of: OrdMap<i64, bool> = OrdMap::default();
    army_of.insert(type_of(&units, uid), is_army);
    for k in 0..members {
        let mid = rest.remove(0);
        units.insert(mid, new(cx.rng, mid, ux, uy, uid));
        if same {
            put32(unit_mut(&mut units, mid), UNIT_TYPE, member_type);
        }
        stack.push(mid);
        if nested && k == 0 {
            // An army in the army, with a unit of its own.
            let t = type_of(&units, mid);
            if !army_of.contains(&t) {
                army_of.insert(t, true);
            }
            let sub = rest.remove(0);
            units.insert(sub, new(cx.rng, sub, ux, uy, mid));
            stack.push(sub);
        }
    }
    if is_army && members != 0 {
        // An army's top defender: mostly one of its units, as the battle leaves it, else the random
        // bytes'.
        let top: Vec<i64> = stack.iter().copied().filter(|s| get_i32(unit(&units, *s), UNIT_CONTAINER) == uid).collect();
        if !top.is_empty() && cx.rng.random() < 0.8 {
            let v = cx.rng.choice(&top);
            put32(unit_mut(&mut units, uid), UNIT_TOP_DEFENDER, v);
        }
    }
    let armies: Vec<i64> = army_of.iter().filter(|(_, a)| *a).map(|(t, _)| *t).collect();
    let transports = cx.rng.random() < 0.35;
    let first_other = stack.len();
    for _ in 0..cx.rng.randrange_to(if transports { 4 } else { 3 }) {
        let other = rest.remove(0);
        let any = cx.rng.randrange(-1, UNIT_IDS + 2);
        let container = cx.rng.choice(&[uid, -1, any]);
        units.insert(other, new(cx.rng, other, ux, uy, container));
        if transports {
            let own = get_u32(unit(&units, uid), UNIT_OWNER);
            let d = unit_mut(&mut units, other);
            put32(d, UNIT_OWNER, own);
            put32(d, UNIT_CONTAINER, -1);
        }
        stack.push(other);
    }
    // The status panel's row of the unit and the units it carries squeezes them together past the panel's
    // width (main_gui_click_status_panel, 0x00556328), which a full transport makes: as many as its type's
    // capacity, which unit_type_reset clamps to 0..100 (scenario.unit_types[]|capacity), here up to all of
    // the world's other units.
    if cx.ctx.function == "main_gui_click_status_panel" && cx.rng.random() < 0.3 {
        let own = get_u32(unit(&units, uid), UNIT_OWNER);
        let most = rest.len() as i64;
        for _ in 0..if most <= 5 { most } else { cx.rng.randrange(5, most + 1) } {
            let other = rest.remove(0);
            units.insert(other, new(cx.rng, other, ux, uy, uid));
            put32(unit_mut(&mut units, other), UNIT_OWNER, own);
            stack.push(other);
        }
    }
    // The upgrade of all of a type's units walks the unit list for the screen player's of the type that may upgrade
    // (main_commands.cpp's upgrade_all_units), units in a city: some more of the unit's owner and type on its tile, as a
    // city's garrison has them.
    if cx.ctx.function == "main_screen_upgrade_all_units" {
        let own = get_u32(unit(&units, uid), UNIT_OWNER);
        let own_type = type_of(&units, uid);
        for _ in 0..cx.rng.randrange_to(rest.len().min(3) as i64 + 1) {
            let other = rest.remove(0);
            units.insert(other, new(cx.rng, other, ux, uy, -1));
            let d = unit_mut(&mut units, other);
            put32(d, UNIT_OWNER, own);
            put32(d, UNIT_TYPE, own_type);
            stack.push(other);
        }
    }
    let mut near = Vec::new();
    let fighting = cx.ctx.function == "fighter_fight";
    let mut defending_army = fighting && is_army && cx.rng.random() < 0.4;
    let nearby = if defending_army { (rest.len() as i64 - 3).max(0) } else { rest.len() as i64 };
    for _ in 0..cx.rng.randrange_to(nearby + 1) {
        let other = rest.remove(0);
        // On the map, near the unit: a unit's place is a tile or none.
        let nx = ux + cx.rng.randrange(-2, 3);
        let ny = uy + cx.rng.randrange(-2, 3);
        let (nx, ny) = (nx.max(0).min(w - 1), ny.max(0).min(h - 1));
        let container = if cx.rng.random() < 0.9 { -1 } else { cx.rng.randrange_to(UNIT_IDS) };
        units.insert(other, new(cx.rng, other, nx, ny, container));
        near.push(other);
    }
    // A battle's attacker attacks a tile next to it with a unit of another player's that may defend it,
    // which the battle's direction points to.
    if battle {
        let mut spots: Vec<(i64, i64)> = NEIGHBOURS
            .iter()
            .map(|(dx, dy)| (ux + dx, uy + dy))
            .filter(|(x, y)| 0 <= *x && *x < w && 0 <= *y && *y < h)
            .collect();
        if defending_army {
            let land: Vec<(i64, i64)> = spots
                .iter()
                .copied()
                .filter(|(x, y)| (read32(cx.st, tile_of(&m, *x, *y) + TILE_TERRAIN) >> 12 & 15) < 11)
                .collect();
            if land.is_empty() {
                defending_army = false;
            } else {
                spots = land;
            }
        }
        if !spots.is_empty() {
            let other = if rest.is_empty() { near.pop().expect("a unit left") } else { rest.remove(0) };
            let (nx, ny) = cx.rng.choice(&spots);
            units.insert(other, new(cx.rng, other, nx, ny, -1));
            let attacker = get_u32(unit(&units, uid), UNIT_OWNER);
            let foes: Vec<i64> = (0..PLAYERS).filter(|p| *p != attacker).collect();
            let foe = cx.rng.choice(&foes);
            let d = unit_mut(&mut units, other);
            put32(d, UNIT_OWNER, foe);
            put32(d, UNIT_DAMAGE, 0);
            if fighting && cx.rng.random() < 0.7 {
                // A network attack names the defending player before its battle starts. Independent
                // opponent fields instead make most network cases return without fighting here.
                let d = unit_mut(&mut units, uid);
                put32(d, UNIT_OPPONENT, -1);
                put32(d, UNIT_UNKNOWN_254, foe);
                put32(unit_mut(&mut units, other), UNIT_UNKNOWN_254, attacker);
            }
            // Of a type that defends there: of the tile's class (a sea unit on water, a land unit on
            // land), with a defence.
            let own_type = type_of(&units, uid);
            let kinds: Vec<i64> = (0..ntypes).filter(|t| *t != own_type && !armies.contains(t)).collect();
            if defending_army {
                // A defending army needs its own members at the attacked tile.
                put32(unit_mut(&mut units, other), UNIT_TYPE, own_type);
                let army_type = types + TYPE_SIZE * own_type;
                cx.st.write32(army_type + TYPE_UNIT_CLASS, 0);
                cx.st.write32(army_type + TYPE_CAPACITY, members.max(3));
                for _ in 0..rest.len().min(2) {
                    let member = rest.remove(0);
                    units.insert(member, new(cx.rng, member, nx, ny, other));
                    let d = unit_mut(&mut units, member);
                    put32(d, UNIT_OWNER, foe);
                    if !kinds.is_empty() {
                        let t = cx.rng.choice(&kinds);
                        put32(d, UNIT_TYPE, t);
                    }
                    near.push(member);
                }
            } else if !kinds.is_empty() {
                let t = cx.rng.choice(&kinds);
                put32(unit_mut(&mut units, other), UNIT_TYPE, t);
                let terrain = read32(cx.st, tile_of(&m, nx, ny) + TILE_TERRAIN) >> 12 & 15;
                cx.st.write32(types + TYPE_SIZE * t + TYPE_UNIT_CLASS, if (11..=13).contains(&terrain) { 1 } else { 0 });
                let defence = cx.rng.choice(&[1, 2, 3, 5]);
                cx.st.write32(types + TYPE_SIZE * t + TYPE_DEFENCE, defence);
            }
            near.push(other);
            if ["unit_choose_stealth_target", "unit_attack"].contains(&cx.ctx.function.as_str()) && !defending_army {
                // A stealth attack chooses among the tile's units of the player: a few more of the foe's there
                // (unit_attack's too, which makes the choice, unit_move.cpp's attack).
                let more = cx.rng.choice(&[0, 1, 2, 3]).min(rest.len());
                for _ in 0..more {
                    let member = rest.remove(0);
                    units.insert(member, new(cx.rng, member, nx, ny, -1));
                    let d = unit_mut(&mut units, member);
                    put32(d, UNIT_OWNER, foe);
                    if !kinds.is_empty() {
                        let t = cx.rng.choice(&kinds);
                        put32(d, UNIT_TYPE, t);
                    }
                    near.push(member);
                }
            }
        }
    }
    if transports && ntypes > 1 {
        // The others are of a type of their own that carries units and has none of the restrictions
        // mostly, and the unit's carries none.
        let own = type_of(&units, uid);
        let carriers: Vec<i64> = (0..ntypes).filter(|t| *t != own).collect();
        let carrier = cx.rng.choice(&carriers);
        let restricted = 1 << ARMY | 1 << 8 | 1 << 0x0E | 1 << 0x18 | 1 << 0x17;
        for other in &stack[first_other..] {
            put32(unit_mut(&mut units, *other), UNIT_TYPE, carrier);
        }
        let t = types + TYPE_SIZE * carrier;
        let capacity = cx.rng.choice(&[2, 4, 8]);
        cx.st.write32(t + TYPE_CAPACITY, capacity);
        let abilities = few(cx.rng, &MOVING, 0.15);
        let unrestricted = if cx.rng.random() < 0.7 { restricted } else { 0 };
        cx.st.write32(t + TYPE_ABILITIES, abilities & !unrestricted);
        let t = types + TYPE_SIZE * own;
        let class = if cx.rng.random() < 0.8 { 0 } else { cx.rng.randrange_to(3) };
        cx.st.write32(t + TYPE_UNIT_CLASS, class);
        if !is_army {
            cx.st.write32(t + TYPE_CAPACITY, 0);
        }
        if let Some(&screen) = cx.places.get("screen_player") {
            if cx.rng.random() < 0.6 {
                cx.st.write32(screen, get_u32(unit(&units, uid), UNIT_OWNER));
            }
        }
    }
    // No unit is in itself, nor in a unit that is in it: the game never makes such a chain of containers,
    // which the queries that see a unit as its army does (is_visible_to) follow until the stack runs out.
    let mut sorted: Vec<i64> = units.iter().map(|(i, _)| *i).collect();
    sorted.sort_unstable();
    for i in &sorted {
        let mut seen = vec![*i];
        let mut at = get_i32(unit(&units, *i), UNIT_CONTAINER);
        while units.contains(&at) && !seen.contains(&at) {
            seen.push(at);
            at = get_i32(unit(&units, at), UNIT_CONTAINER);
        }
        if at == *i {
            put32(unit_mut(&mut units, *i), UNIT_CONTAINER, -1);
        }
    }
    cx.rng.shuffle(&mut stack);
    // A move's world at a road rate of 1, where an army without units on its tile has no move points (as
    // above), has none, as a battle's (below).
    let no_empty = battle || is_full && read32(cx.st, rate_at) == 1;
    let others: Vec<i64> = (0..ntypes).filter(|t| !armies.contains(t)).collect();
    if no_empty && !battle {
        let held = holders(&units);
        for (i, d) in units.items.iter_mut() {
            let (x, y) = place_of(d);
            if armies.contains(&get_u32(d, UNIT_TYPE)) && !held.contains(&(*i, x, y)) && !others.is_empty() {
                let t = cx.rng.choice(&others);
                put32(d, UNIT_TYPE, t);
            }
        }
    }
    if battle {
        let in_army = |units: &Units, d: &Sparse| {
            let c = get_i32(d, UNIT_CONTAINER);
            units.contains(&c) && armies.contains(&type_of(units, c))
        };
        // In a battle's world no unit is in an army's unit, which the game's armies, of land units that
        // carry none, never hold: the army's fighter counts what its units carry among its members, but
        // fights only them. Nor is an army's unit an army.
        let held_by: Vec<i64> = units.iter().filter(|(_, d)| in_army(&units, d)).map(|(i, _)| *i).collect();
        for (i, d) in units.items.iter_mut() {
            if held_by.contains(&get_i32(d, UNIT_CONTAINER)) {
                put32(d, UNIT_CONTAINER, -1);
            }
            if held_by.contains(i) && armies.contains(&get_u32(d, UNIT_TYPE)) && !others.is_empty() {
                let t = cx.rng.choice(&others);
                put32(d, UNIT_TYPE, t);
            }
        }
        // A unit of an army's type without units of its own on its tile, where its fighter counts them, is
        // of another type: the game sends no empty army into a battle.
        let held = holders(&units);
        for (i, d) in units.items.iter_mut() {
            let (x, y) = place_of(d);
            if armies.contains(&get_u32(d, UNIT_TYPE)) && !held.contains(&(*i, x, y)) && !others.is_empty() {
                let t = cx.rng.choice(&others);
                put32(d, UNIT_TYPE, t);
            }
        }
        // An army's units are land units with an attack, the only ones an army takes, so that it has a unit
        // to fight with, and with a defence (the standard rules' all have one), without which its fighter
        // finds none of them to defend (prefer_defender wants a strength above 0).
        for (_, d) in units.iter() {
            if in_army(&units, d) {
                let t = types + TYPE_SIZE * get_u32(d, UNIT_TYPE);
                cx.st.write32(t + TYPE_UNIT_CLASS, 0);
                for field in [TYPE_ATTACK, TYPE_DEFENCE] {
                    let v = read32(cx.st, t + field).max(1);
                    cx.st.write32(t + field, v);
                }
            }
        }
    }
    // The army ability of the unit's type as the world wants it, and of an army in it; the other types keep
    // unit_types' random abilities, but in a battle's world that of an army, whose units would be armies
    // without members there.
    for (t, army) in army_of.iter() {
        let a = types + TYPE_SIZE * t + TYPE_ABILITIES;
        let abilities = few(cx.rng, &[RADAR, INVISIBLE, DETECTS, PATH[0], PATH[1], PATH[2]], 0.4);
        cx.st.write32(a, abilities & !(1 << ARMY) | if *army { 1 << ARMY } else { 0 });
    }
    // An army without units has no attack of its own: its type's would let it step into a battle, where the original
    // divides the damage among its units (unit_army_fighter, 0x005bcee8), a state the game crashes in rather than goes
    // on from, which the tester cannot compare.
    if is_army && members == 0 {
        let t = types + TYPE_SIZE * type_of(&units, uid) + TYPE_ATTACK;
        cx.st.write32(t, 0);
    }
    // An army the AI moves at a road rate of 1 is of no flag's units: one of flags frees itself (ai_units.cpp's
    // bring_captive, unit_commands.cpp's rescue_captive asks no other unit than the rescuer) and goes, off the map, where
    // it has the rate less one move points (max_move_points), by which the AI then divides (unit_ai_offence,
    // 0x004513a2): a state the game crashes in rather than goes on from, which the tester cannot compare.
    if ai && is_army && read32(cx.st, rate_at) == 1 {
        for (_, d) in units.iter().filter(|(_, d)| get_i32(d, UNIT_CONTAINER) == uid) {
            let a = types + TYPE_SIZE * get_u32(d, UNIT_TYPE) + TYPE_ABILITIES;
            let v = read32(cx.st, a) & !(1 << FLAG_UNIT);
            cx.st.write32(a, v);
        }
    }
    if cx.ctx.function == "unit_can_load" {
        // Loading asks about the carrier first. The general move world's transport setup instead makes the
        // main unit a passenger and puts its carriers elsewhere on its tile.
        let own = type_of(&units, uid);
        let t = types + TYPE_SIZE * own;
        let held = units.iter().filter(|(_, d)| get_i32(d, UNIT_CONTAINER) == uid).count() as i64;
        let room = cx.rng.choice(&[1, 3, 4, 8]);
        cx.st.write32(t + TYPE_CAPACITY, held.max(room));
        if !is_army {
            let extra = cx.rng.choice(&[0, 0, 1 << 8, 1 << 0x0E, 1 << 0x18]);
            let abilities = read32(cx.st, t + TYPE_ABILITIES);
            cx.st.write32(t + TYPE_ABILITIES, abilities | extra);
        }
        let carries: Vec<i64> = units.iter().map(|(_, d)| get_i32(d, UNIT_CONTAINER)).collect();
        let carrying_types: Vec<i64> = units.iter().filter(|(k, _)| carries.contains(k)).map(|(_, d)| get_u32(d, UNIT_TYPE)).collect();
        for (k, d) in units.iter() {
            let kt = get_u32(d, UNIT_TYPE);
            if *k == uid || kt == own || armies.contains(&kt) {
                continue;
            }
            let p = types + TYPE_SIZE * kt;
            if !carrying_types.contains(&kt) {
                cx.st.write32(p + TYPE_CAPACITY, 0);
            }
            let class = cx.rng.choice(&[0, 0, 0, 2]);
            cx.st.write32(p + TYPE_UNIT_CLASS, class);
        }
    }
    if no_empty {
        for t in 0..ntypes {
            let a = types + TYPE_SIZE * t + TYPE_ABILITIES;
            if !army_of.contains(&t) {
                let v = read32(cx.st, a) & !(1 << ARMY);
                cx.st.write32(a, v);
            }
        }
    }
    if battle {
        // The attacker's type has an attack and a bombard strength: the game sends no unit without one into a
        // battle or a bombard, whose odds divide by the sum of the strengths.
        let t = types + TYPE_SIZE * type_of(&units, uid);
        for field in [TYPE_ATTACK, TYPE_BOMBARD_STRENGTH] {
            let v = read32(cx.st, t + field).max(1);
            cx.st.write32(t + field, v);
        }
    }

    if animated {
        // The units' art, which has a table of animations mostly, of which some kinds are missing.
        let mut arts = [0; 2];
        for art_at in &mut arts {
            let mut art = Sparse::new(ART_SIZE as usize);
            let mut table = Vec::with_capacity(4 * ART_KINDS as usize);
            for _ in 0..ART_KINDS {
                let any = cx.rng.getrandbits(32) | 1;
                let v = cx.rng.choice(&[0, any]);
                table.extend_from_slice(&(v as u32).to_le_bytes());
            }
            let animations = if cx.rng.random() < 0.9 { place(cx, &table)? } else { 0 };
            put32(&mut art, ART_ANIMATIONS, animations);
            *art_at = place_sparse(cx, &art)?;
        }
        for (_, d) in units.items.iter_mut() {
            let a = cx.rng.choice(&arts);
            put32(d, UNIT_ART, a);
        }
        // A unit's damage below its hit points (its experience level's and its type's bonus): a unit with
        // none left is gone.
        let levels = read32(cx.st, cx.places["scenario_experience"]);
        for (_, d) in units.items.iter_mut() {
            let hp = read32(cx.st, levels + EXPR_SIZE * get_u32(d, UNIT_EXPERIENCE) + EXPR_HP)
                + read32(cx.st, types + TYPE_SIZE * get_u32(d, UNIT_TYPE) + TYPE_HIT_POINT_BONUS);
            if get_u32(d, UNIT_DAMAGE) >= hp {
                let damage = cx.rng.randrange_to(hp);
                put32(d, UNIT_DAMAGE, damage);
            }
        }
    }
    // A battle's text labels (fight.cpp's: of 0x3c to 0xa4), each a short text of its own within the text
    // buffer, whose check of a label's pointer keeps it there; the table is no longer, as the world's units
    // fill the data region.
    if battle && cx.places.contains_key("text_labels") && cx.places.contains_key("text_buffer") {
        // And select_transport's of a transport's room (rules()), as far as the table reaches: the labels past
        // the battle's share a few texts.
        let (n, shared) = (BATTLE_LABELS / 4, 4);
        let mut texts = Vec::new();
        for k in 0..n + shared {
            texts.extend_from_slice(format!("L{:03x}\0\0\0\0", 4 * k).as_bytes());
        }
        let texts = place(cx, &texts)?;
        let table = le_words((0..LABELS_REACH / 4).map(|k| texts + 8 * if k < n { k } else { n + k % shared }));
        let table = place(cx, &table)?;
        cx.st.write32(cx.places["text_labels"], table);
        let buffer = cx.places["text_buffer"];
        cx.st.write32(buffer + 8, texts);
        cx.st.write32(buffer + 0x10, 8 * (n + shared));
    }
    // The tribes of the units whose owners the world changed.
    for (_, d) in units.items.iter_mut() {
        let owner_ = get_u32(d, UNIT_OWNER);
        if (get_i32(d, UNIT_BARBARIAN_TRIBE) == -1) != (owner_ != 0) {
            let t = tribe(cx.rng, owner_);
            put32(d, UNIT_BARBARIAN_TRIBE, t);
        }
    }
    // The unit list's slots: the units and empty slots (no slot holds an item without its object, one at 0,
    // which no game has: invariants::id_list).
    let mut addresses = [0; UNIT_IDS as usize];
    let mut list = Vec::with_capacity(UNIT_IDS as usize);
    for i in 0..UNIT_IDS {
        let item = match units.get(&i) {
            Some(d) => {
                let a = place_sparse(cx, d)?;
                addresses[i as usize] = a;
                escorters(cx, a)?;
                if d.len() as i64 > UNIT_UNKNOWN_254
                    && (d.get(UNIT_244 as usize, UNIT_244 as usize + 1)[0] != 0 || get_i32(d, UNIT_OPPONENT) != -1 || get_i32(d, UNIT_UNKNOWN_254) != -1)
                {
                    ranges::reached(cx.st, Where::Address(a + UNIT_244), NETWORK_BATTLE, UNIT_UNKNOWN_254 + 4 - UNIT_244);
                }
                a + UNIT_ITEM
            }
            None => 0,
        };
        let next = if item != 0 { -1 } else { cx.rng.randrange(-1, UNIT_IDS) };
        list.push((next, item));
    }
    let mut bytes = slots(list);
    bytes.extend_from_slice(&spare_slots(UNIT_IDS));
    let at = place(cx, &bytes)?;
    let unit_list = cx.places["unit_list"];
    cx.st.write32(unit_list + LIST_SLOTS, at);
    // The last slot in use, none below a unit's.
    let last = if cx.rng.random() < 0.9 { UNIT_IDS - 1 } else { cx.rng.randrange(*sorted.last().unwrap(), UNIT_IDS) };
    cx.st.write32(unit_list + LIST_LAST, last);
    list_room(cx.st, unit_list, UNIT_IDS);
    // The players' counts of their units, and of their military ones (player.h 0x18c and 0x190), which a
    // unit's spawn and despawn change: the world's units of each and a few more of the game's elsewhere.
    let at_players = cx.places["players"];
    for k in 0..PLAYERS {
        let mine = units.iter().filter(|(_, d)| get_u32(d, UNIT_OWNER) == k).count() as i64;
        let n = mine + cx.rng.choice(&[0, 0, 1, 5]);
        let at = at_players + PLAYER_SIZE * k + PLAYER_UNIT_COUNT;
        cx.st.write32(at, n);
        let military = cx.rng.randrange_to(n + 1);
        cx.st.write32(at + 4, military);
    }

    // The tiles' stacks, each a chain of slots: the unit's tile's, and the units around it on their tiles,
    // whole, as the game keeps them.
    let mut chains: OrdMap<i64, Vec<i64>> = OrdMap::default();
    for t in m.pool.iter().chain([&m.dummy]) {
        chains.insert(*t, Vec::new());
    }
    let home = if 0 <= ux && ux < w && 0 <= uy && uy < h { tile_of(&m, ux, uy) } else { cx.rng.choice(&m.pool) };
    chains.get_mut(&home).expect("a tile of the world").extend_from_slice(&stack);
    for other in &near {
        let (nx, ny) = place_of(unit(&units, *other));
        let t = if 0 <= nx && nx < w && 0 <= ny && ny < h { tile_of(&m, nx, ny) } else { cx.rng.choice(&m.pool) };
        chains.get_mut(&t).expect("a tile of the world").push(*other);
    }
    let mut entries = Vec::new();
    for (t, chain) in chains.iter() {
        let mut head = -1;
        for v in chain.iter().rev() {
            entries.push((head, *v));
            head = entries.len() as i64 - 1;
        }
        cx.st.write32(t + TILE_UNIT, head);
    }
    let count = entries.len() as i64;
    let mut bytes = slots(entries);
    bytes.extend_from_slice(&spare_slots(count));
    let at = place(cx, &bytes)?;
    let tile_units = cx.places["tile_units"];
    cx.st.write32(tile_units + LIST_SLOTS, at);
    cx.st.write32(tile_units + LIST_LAST, count - 1);
    cx.st.write32(tile_units + NO_UNIT, M32);
    list_room(cx.st, tile_units, count.max(1));
    let mut owners: Vec<i64> = units.iter().map(|(_, d)| get_u32(d, UNIT_OWNER)).collect();
    owners.sort_unstable();
    owners.dedup();
    let own = get_u32(unit(&units, uid), UNIT_OWNER);
    let defended = (0..NEIGHBOURS.len())
        .filter(|n| {
            let (dx, dy) = NEIGHBOURS[*n];
            near.iter().any(|i| {
                let d = unit(&units, *i);
                place_of(d) == (ux + dx, uy + dy) && get_i32(d, UNIT_CONTAINER) == -1 && get_u32(d, UNIT_OWNER) != own
            })
        })
        .map(|n| n as i64 + 1)
        .collect();
    let query = Query {
        owners,
        whole: true,
        owner: own,
        unit_type: type_of(&units, uid),
        army: is_army,
        armies,
        x: ux,
        y: uy,
        unit: addresses[uid as usize],
        stack: stack.iter().filter(|i| **i != uid).map(|i| addresses[*i as usize]).collect(),
        near: near.iter().map(|i| addresses[*i as usize]).collect(),
        ids: (0..UNIT_IDS).filter(|i| units.contains(i)).map(|i| (addresses[i as usize], i)).collect(),
        defended,
        near_units: near
            .iter()
            .map(|i| {
                let (x, y) = place_of(unit(&units, *i));
                (addresses[*i as usize], x, y, type_of(&units, *i))
            })
            .collect(),
    };
    let at = query.unit;
    cx.ctx.set(query);
    Ok(at)
}

/// A step from the place of the query-x and query-y before it to a neighbour that is also next to a unit
/// around it, mostly one that the zone of control would let attack (civ3/game/zone_of_control.cpp): of the
/// moving unit's class and another player's, with a strong attack against a weak defence now and then, the
/// screen player's battle now and then, and for a ship now and then a city of the world on that unit's
/// tile. A neighbour of the place where no unit is there.
fn past_a_unit(cx: &mut Cx) -> (i64, i64) {
    let m = cx.ctx.world_map.as_ref().expect("a world's map");
    let q = cx.ctx.get::<Query>().expect("a unit's world");
    let r = *cx.ctx.get::<UnitRules>().expect("a unit's rules");
    let [x, y] = cx.ctx.get::<Place>().expect("a place").0;
    let mut steps = Vec::new();
    for (unit_at, ux, uy, t) in &q.near_units {
        for d1 in NEIGHBOURS {
            if tile_of(m, x + d1.0, y + d1.1) != tile_of(m, *ux, *uy) {
                continue;
            }
            for d2 in NEIGHBOURS {
                if d2 != d1 && ((d1.0 - d2.0).abs() + (d1.1 - d2.1).abs()) / 2 == 1 {
                    steps.push((*unit_at, *t, tile_of(m, *ux, *uy), d2));
                }
            }
        }
    }
    if steps.is_empty() {
        return cx.rng.choice(&NEIGHBOURS);
    }
    let (unit_at, t, tile, step) = cx.rng.choice(&steps);
    let (own, q_owner, q_unit) = (q.unit_type, q.owner, q.unit);
    let mover = r.types + TYPE_SIZE * own;
    if cx.rng.random() < 0.9 {
        // A land or sea unit with a defence and hit points to lose.
        let others: Vec<i64> = (1..PLAYERS).filter(|k| *k != q_owner).collect();
        let other = cx.rng.choice(&others);
        cx.st.write32(unit_at + UNIT_OWNER, other);
        cx.st.write32(q_unit + UNIT_DAMAGE, 0);
        cx.st.write32(mover + TYPE_HIT_POINT_BONUS, 1);
        let defence = cx.rng.randrange(1, 4);
        cx.st.write32(mover + TYPE_DEFENCE, defence);
        if !matches!(read32(cx.st, mover + TYPE_UNIT_CLASS), 0 | SEA) {
            let class = cx.rng.choice(&[0, SEA]);
            cx.st.write32(mover + TYPE_UNIT_CLASS, class);
        }
        if t != own {
            let class = read32(cx.st, mover + TYPE_UNIT_CLASS);
            cx.st.write32(r.types + TYPE_SIZE * t + TYPE_UNIT_CLASS, class);
            if cx.rng.random() < 0.7 {
                cx.st.write32(mover + TYPE_DEFENCE, 1);
                let attack = cx.rng.randrange(8, 30);
                cx.st.write32(r.types + TYPE_SIZE * t + TYPE_ATTACK, attack);
            }
        }
        if cx.rng.random() < 0.6 {
            cx.st.write(unit_at + UNIT_ANIMATION_111, &[1]);
        }
        if cx.rng.random() < 0.5 {
            cx.st.write32(cx.places["screen_player"], q_owner);
        }
        if read32(cx.st, mover + TYPE_UNIT_CLASS) == SEA && cx.rng.random() < 0.4 {
            // One of the world's cities (wonders()), another player's.
            let city = cx.rng.randrange_to(CITIES);
            let list = read32(cx.st, cx.places["city_list"] + LIST_SLOTS);
            let item = read32(cx.st, list + 8 * city + 4);
            let owner_ = cx.rng.choice(&others);
            cx.st.write(item - pq::CITY_ITEM + pq::CITY_OWNER, &[owner_ as u8]);
            cx.st.write_le(tile + TILE_CITY, city, 2);
        }
    }
    step
}

fn query(ctx: &Ctx) -> &Query {
    ctx.get::<Query>().expect("an argument of a unit's world needs its query-unit before it")
}

/// `first`, else the stack, else the unit.
fn unit_pick(q: &Query, first: &[i64]) -> Vec<i64> {
    if !first.is_empty() {
        first.to_vec()
    } else if !q.stack.is_empty() {
        q.stack.clone()
    } else {
        vec![q.unit]
    }
}

fn weighted_edge(rng: &mut Random, edge: Option<usize>, weights: &[f64]) -> usize {
    match edge {
        Some(e) => e,
        None => pick(rng, weights),
    }
}

/// A value of one of the kinds, with the edge'th case in edge states.
pub fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let base = k.base;
    let v = match base {
        "query-unit" if cx.ctx.function == "unit_containing_army" => {
            // A unit in a container mostly, as the game's callers ask (a defender at fight.cpp's walk of a tile,
            // bombard.cpp's, city_capture.cpp's): the container an army's where the world's unit is one.
            let u = make_world(cx, edge)?;
            let q = query(cx.ctx).clone();
            let held: Vec<i64> = q.stack.iter().copied().filter(|s| q.ids.iter().any(|(_, id)| *id == read32(cx.st, s + UNIT_CONTAINER))).collect();
            if held.is_empty() || cx.rng.random() < 0.3 { u } else { cx.rng.choice(&held) }
        }
        "query-unit" if cx.ctx.function == "unit_set_moving" => {
            // Its moving flag (0x5d), in the animator's list or not.
            let u = make_world(cx, edge)?;
            let moving = cx.rng.randrange_to(2) as u8;
            cx.st.write(u + 0x5D, &[moving]);
            u
        }
        "query-unit" if cx.ctx.function == "unit_is_scientific_leader" => {
            // Its leader kind: none, military or scientific, as unit_set_leader_kind's callers set it.
            let u = make_world(cx, edge)?;
            let kind = cx.rng.randrange_to(3);
            cx.st.write32(u + 0x1F4, kind);
            u
        }
        "query-unit" | "battle-unit" => {
            let u = make_world(cx, edge)?;
            if base == "battle-unit" && CREDIT_READERS.contains(&cx.ctx.function.as_str()) {
                let r = *cx.ctx.get::<UnitRules>().expect("the world just made");
                credit_reads(cx, r)?;
            }
            u
        }
        "query-unit-or-null" => {
            // A unit of the world's, or none, as the battles pass the other unit (unit_opponent_set's callers).
            let u = make_world(cx, edge)?;
            if cx.rng.random() < 0.3 { 0 } else { u }
        }
        "query-opponent-ref" => {
            // A unit's part at 0x22c, whose 0x1c is its opponent's id: a unit's of the world's list, none (-1),
            // or one past the list's last, which the lookup takes as none.
            make_world(cx, edge)?;
            let q = query(cx.ctx).clone();
            let id = match cx.rng.randrange_to(4) {
                0 => -1,
                1 => q.ids.iter().map(|(_, id)| *id).max().unwrap_or(0) + 1,
                _ => cx.rng.choice(&q.ids).1,
            };
            let part = cx.lay.place(cx.rng, 0x20, 0)?;
            cx.st.write32(part + 0x1C, id);
            part
        }
        "query-bombarder" => {
            // A unit that bombards a defender's attacker: one with a bombard strength, as the game's pick
            // of it (fighter_defensive_bombarder) skips the units without one.
            let u = make_world(cx, edge)?;
            let r = *cx.ctx.get::<UnitRules>().expect("the world's rules");
            let t = r.types + TYPE_SIZE * read32(cx.st, u + UNIT_TYPE);
            if read32(cx.st, t + TYPE_BOMBARD_STRENGTH) == 0 {
                let strength = cx.rng.randrange(1, 3);
                cx.st.write32(t + TYPE_BOMBARD_STRENGTH, strength);
            }
            u
        }
        "query-unit-type" => {
            // Mostly a sea unit's, whose owner's wonders and civilization count.
            let r = rules(cx, None)?;
            cx.ctx.set(Query { owners: (0..PLAYERS).collect(), ..Query::default() });
            let t = r.types + TYPE_SIZE * cx.rng.randrange_to(r.n);
            if cx.rng.random() < 0.6 {
                cx.st.write32(t + TYPE_UNIT_CLASS, SEA);
            }
            t
        }
        "query-game-setup" => return game_setup(cx, edge),
        "query-civ" => {
            let civ_ids = &cx.ctx.get::<Setup>().expect("a query-civ needs a query-game-setup before it").0;
            let e = weighted_edge(cx.rng, edge, &[6., 2., 1.]);
            if e == 0 && !civ_ids.is_empty() {
                cx.rng.choice(civ_ids)
            } else if e < 2 {
                let others: Vec<i64> = (0..9).filter(|v| !civ_ids.contains(v)).collect();
                if others.is_empty() { cx.rng.choice(&[8]) } else { cx.rng.choice(&others) }
            } else {
                cx.rng.getrandbits(32)
            }
        }
        "query-filter" => {
            // One the callers pass (CALLED_FILTERS).
            let v = match edge {
                Some(e) => e as i64,
                None => cx.rng.randrange_to(CALLED_FILTERS),
            };
            cx.ctx.set(Filter(v, 0));
            v
        }
        "query-filter-arg" => filter_arg(cx, edge),
        "query-passenger" => {
            let q = query(cx.ctx);
            let e = weighted_edge(cx.rng, edge, &[1., 8., 2.]);
            let own = [q.unit];
            let first: &[i64] = [&own[..], &q.stack, &q.near][e];
            cx.rng.choice(&unit_pick(q, first))
        }
        "battle-rival" => battle_rival(cx, edge),
        "query-rival" => {
            let q = query(cx.ctx);
            let e = weighted_edge(cx.rng, edge, &[2., 8., 1.]);
            let stacked = cx.rng.choice(&unit_pick(q, &q.stack));
            [0, stacked, q.unit][e]
        }
        "query-near" => {
            let q = query(cx.ctx);
            let e = weighted_edge(cx.rng, edge, &[8., 2., 1.]);
            let own = [q.unit];
            let first: &[i64] = [&q.near, &q.stack, &own[..]][e];
            cx.rng.choice(&unit_pick(q, first))
        }
        "powerless-near" => {
            // fighter_odds' crash test's defender: a unit near the attacker, the attacker's type without an attack and
            // the defender's without a defence (the editor allows either), on which the original's odds divide by
            // nothing (0x004a11c1's idiv, unguarded) and the game crashes; the bombard's strength aside (the test's
            // bombarding is false).
            let q = query(cx.ctx).clone();
            // Neither of them an army nor in one, whose strengths are its members' and its bonus (unit_queries.cpp's
            // army_strength, army_bonus).
            let defender = cx.rng.choice(&unit_pick(&q, &q.near));
            cx.ctx.set(Powerless { attacker: q.unit, defender });
            powerless(cx);
            defender
        }
        "query-pass-x" | "query-pass-y" => {
            if base == "query-pass-x" {
                let e = if edge.is_some() { 0 } else { pick(cx.rng, &[12., 3., 1.]) };
                let step = if e == 0 {
                    past_a_unit(cx)
                } else {
                    let neighbour = cx.rng.choice(&NEIGHBOURS);
                    let dx = cx.rng.randrange(-4, 5);
                    let far = (dx, cx.rng.randrange(-4, 5));
                    [neighbour, far][e - 1]
                };
                cx.ctx.set(Pass(step));
            }
            let [x, y] = cx.ctx.get::<Place>().expect("a query-pass needs a query-x and a query-y before it").0;
            let (dx, dy) = cx.ctx.get::<Pass>().expect("a query-pass-y needs its query-pass-x").0;
            let m = cx.ctx.world_map.as_ref().expect("a world's map");
            // A tile of the map: the callers wrap a neighbour's place (on_map).
            if base == "query-pass-x" { (x + dx).rem_euclid(m.width) } else { (y + dy).rem_euclid(m.height) }
        }
        "query-strength" => {
            // A unit's strength, small as real games' (0 to 112).
            let e = weighted_edge(cx.rng, edge, &[12., 1., 1., 1.]);
            let small = cx.rng.randrange_to(3);
            let any = cx.rng.randrange_to(113);
            [small, 0, 1, any][e]
        }
        "query-direction" => direction(cx, edge),
        "attack-direction" => {
            // The direction of an attack, which a retreat takes: one of the eight.
            match edge {
                Some(e) => [1, 8][e],
                None => cx.rng.randrange(1, 9),
            }
        }
        "query-step-x" | "query-step-y" => step_value(cx, base, edge),
        "query-owner" | "query-mover" => {
            let mut e = weighted_edge(cx.rng, edge, &[1., 1., 1., 1., 1., 1., 10.]);
            // A mover is a player the world sets up (or none), whose race and wonders a unit type's moves
            // read.
            if base == "query-mover" && (e == 2 || e == 3) {
                e = 4;
            }
            let own = cx.rng.choice(&query(cx.ctx).owners);
            [M32, 0, 31, 2, PLAYERS - 1, 1, own][e] & M32
        }
        "query-viewer" => {
            // A player who looks at the unit, as unit_owner_on_military_map_of's callers pass one: the screen player
            // or a player of the game (main_screen's walks of the players, a city's founding's viewer), whose contacts
            // the world sets.
            let e = weighted_edge(cx.rng, edge, &[1., 1., 1., 6.]);
            let own = cx.rng.choice(&query(cx.ctx).owners);
            let any = cx.rng.randrange_to(PLAYERS);
            [0, 1, PLAYERS - 1, cx.rng.choice(&[own, any])][e]
        }
        "query-ability" => {
            let e = weighted_edge(cx.rng, edge, &[1., 1., 1., 1., 1., 1., 1., 1., 8.]);
            // An ability's index, as the callers pass: 0 to 30, the constants of unit_has_ability's 311 calls,
            // but for 0x005a66f0's 0xd and 0x0052c629's tile search's +0x18, which every write (0x0052bdd1,
            // 0x0052ce6e, 0x0052cf7e) sets to 0.
            let any = cx.rng.randrange_to(31);
            let tested = cx.rng.choice(&TESTED);
            [ARMY, RADAR, INVISIBLE, DETECTS, 0, 30, 1, any, tested][e]
        }
        "query-terrain" => {
            let e = weighted_edge(cx.rng, edge, &[1., 1., 6.]);
            // A tile's terrain, as the callers pass (none, -1, only where real games' callers pass it,
            // ranges::recorded_outside).
            let none = cx.ctx.negative_kinds.contains("query-terrain") && cx.rng.random() < 0.1;
            let t = if none { M32 } else { cx.rng.randrange_to(TERRAINS) };
            [0, TERRAINS - 1, t][e] & M32
        }
        "query-at-x" | "query-at-y" | "query-here-x" | "query-here-y" => {
            if base == "query-at-x" {
                make_world(cx, None)?;
            }
            place_value(cx, base.ends_with('x'), edge, true)
        }
        // query-x, query-y: around the unit.
        _ => place_value(cx, base == "query-x", edge, false),
    };
    Ok(Val::Int(v))
}

fn game_setup(cx: &mut Cx, edge: Option<usize>) -> Result<Val, GenError> {
    let count = match edge {
        Some(e) => SETUP_COUNTS[e],
        None => cx.rng.choice(&[0, 1, 2, 3, 3, 32]),
    };
    let civ_ids: Vec<i64> = (0..count).map(|_| cx.rng.randrange_to(8)).collect();
    let mut data = Sparse::new(0x14);
    let civs_at = place(cx, &or_empty(le_words(civ_ids.iter().copied())))?;
    let mut alliances = Vec::with_capacity(count.max(1) as usize);
    for _ in 0..count.max(1) {
        alliances.push(cx.rng.choice(&[0, 1, 2, M32]));
    }
    let alliances_at = place(cx, &le_words(alliances))?;
    put32(&mut data, SETUP_CIVS, civs_at);
    put32(&mut data, SETUP_ALLIANCES, alliances_at);
    put32(&mut data, SETUP_COUNT, count);
    cx.ctx.set(Setup(civ_ids));
    Ok(Val::Int(place_sparse(cx, &data)?))
}

fn filter_arg(cx: &mut Cx, edge: Option<usize>) -> i64 {
    // The argument that names the player who must see the unit is one (or -1, anyone), as the count's
    // callers give it: the visibility indexes the players by it.
    let f = cx.ctx.get_or_insert_with(|| Filter(-1, 0));
    let seer = usize::try_from(f.0).is_ok_and(|v| FILTER_SEER.get(v) == Some(&f.1));
    f.1 += 1;
    let rng = &mut *cx.rng;
    if seer {
        if let Some(e) = edge {
            return [M32, 0, PLAYERS - 1, 31][e];
        }
        let (a, b, c) = (rng.randrange_to(PLAYERS), rng.randrange_to(PLAYERS), rng.randrange_to(32));
        return rng.choice(&[M32, M32, a, b, c]);
    }
    if let Some(e) = edge {
        return FILTER_ARGS[e];
    }
    // -1 (any), a player, an ability, a small number (the recorded games' are -1 to 696 and 1158) or an
    // action the commands' check knows, as the callers pass.
    let (a, b, c) = (rng.randrange_to(PLAYERS), rng.randrange_to(PLAYERS), rng.randrange_to(0x20));
    let ability = rng.choice(&[ARMY, RADAR, INVISIBLE, DETECTS, HIDDEN, FILTERED[0], FILTERED[1], FILTERED[2], FILTERED[3]]);
    let small = rng.randrange_to(697);
    let command = rng.choice(&COMMANDS[..]);
    rng.choice(&[M32, M32, a, b, c, ability, small, command])
}

fn battle_rival(cx: &mut Cx, edge: Option<usize>) -> i64 {
    // A candidate for a battle's defender, as its one caller passes it (unit_move.cpp's attack: the stealth target that
    // unit_choose_stealth_target chooses among the attacked tile's units, or none): none, or mostly another unit of the
    // world, off the attacker's tile and out of any army or transport so that it may defend; never the attacker itself
    // or a unit of its own tile, which no attack of a neighbour's tile names.
    let q = cx.ctx.get::<Query>().expect("a battle-rival needs a battle-unit before it").clone();
    let e = weighted_edge(cx.rng, edge, &[2., 10.]);
    if e == 0 {
        return 0;
    }
    // None of an army's units, which taking out could leave it empty.
    let everyone: Vec<i64> = q.near.iter().chain(&q.stack).chain([&q.unit]).copied().collect();
    let in_army: Vec<i64> = everyone
        .iter()
        .filter(|a| {
            let t = read32(cx.st, **a + UNIT_TYPE);
            q.armies.contains(&t)
        })
        .map(|a| q.ids.iter().find(|(at, _)| at == a).expect("a unit of the world").1)
        .collect();
    let here = (read32(cx.st, q.unit + UNIT_X), read32(cx.st, q.unit + UNIT_Y));
    let rivals: Vec<i64> = q
        .near
        .iter()
        .copied()
        .filter(|a| !in_army.contains(&read32(cx.st, a + UNIT_CONTAINER)) && (read32(cx.st, a + UNIT_X), read32(cx.st, a + UNIT_Y)) != here)
        .collect();
    if rivals.is_empty() {
        return 0;
    }
    let u = cx.rng.choice(&rivals);
    if cx.rng.random() < 0.9 {
        cx.st.write32(u + UNIT_CONTAINER, M32);
    }
    // Now and then of a faster type than the unit's, which lets it retreat from the battle, and no army's, as
    // it has no units.
    let r = *cx.ctx.get::<UnitRules>().expect("the world's rules");
    let faster: Vec<i64> = (0..r.n).filter(|t| *t != q.unit_type && !q.armies.contains(t)).collect();
    if !faster.is_empty() && !q.armies.contains(&read32(cx.st, u + UNIT_TYPE)) && cx.rng.random() < 0.5 {
        let t = cx.rng.choice(&faster);
        cx.st.write32(u + UNIT_TYPE, t);
        let movement = cx.rng.choice(&[2, 3, 4]);
        cx.st.write32(r.types + TYPE_SIZE * t + TYPE_MOVEMENT, movement);
        cx.st.write32(r.types + TYPE_SIZE * q.unit_type + TYPE_MOVEMENT, 1);
    }
    u
}

fn direction(cx: &mut Cx, edge: Option<usize>) -> i64 {
    // A battle's: one of the eight, to a tile with a unit to defend it.
    let battle = battle_world(cx.ctx);
    if battle {
        if let Some(q) = cx.ctx.get::<Query>().filter(|q| !q.defended.is_empty()) {
            return match edge {
                Some(e) => {
                    let last = q.defended.len() - 1;
                    q.defended[[0, last, 0, 0][e]]
                }
                None => cx.rng.choice(&q.defended),
            };
        }
        // A battle's is one of the eight, as an attack's always is.
        return cx.rng.randrange(1, 9);
    }
    // One of the eight neighbours, as the callers pass.
    let e = weighted_edge(cx.rng, edge, &[1., 1., 1., 12.]);
    let any = cx.rng.randrange(1, 9);
    [1, 8, 4, any][e]
}

fn step_value(cx: &mut Cx, base: &str, edge: Option<usize>) -> i64 {
    if base == "query-step-x" {
        let e = weighted_edge(cx.rng, edge, &[1., 1., 12.]);
        let dx = cx.rng.randrange(-4, 5);
        let far = (dx, cx.rng.randrange(-4, 5));
        let neighbour = cx.rng.choice(&NEIGHBOURS);
        cx.ctx.set(Step([(0, 0), far, neighbour][e]));
    }
    let [x, y] = cx.ctx.get::<Place>().expect("a query-step needs a query-x and a query-y before it").0;
    let (dx, dy) = cx.ctx.get::<Step>().map_or((0, 0), |s| s.0);
    let m = cx.ctx.world_map.as_ref().expect("a world's map");
    // A ship's step mostly from water to water, as the game moves ships (the step between two tiles at sea
    // that a diagonal passes between two others): both tiles, and the corners, a sea's.
    if base == "query-step-x" && cx.ctx.get::<Query>().is_some() {
        if let Some(r) = cx.ctx.get::<UnitRules>() {
            if cx.rng.random() < 0.6 {
                let at = r.types + TYPE_SIZE * query(cx.ctx).unit_type + TYPE_UNIT_CLASS;
                if read32(cx.st, at) == SEA {
                    for (tx, ty) in [(x, y), (x + dx, y + dy), (x + dx, y), (x, y + dy)] {
                        if 0 <= tx && tx < m.width && 0 <= ty && ty < m.height {
                            let t = tile_of(m, tx, ty);
                            let word = read32(cx.st, t + TILE_TERRAIN);
                            cx.st.write32(t + TILE_TERRAIN, word & !0xFF00 | SEA_TERRAIN * 0x1100);
                        }
                    }
                }
            }
        }
    }
    // A tile of the map: the callers wrap a neighbour's place.
    if base == "query-step-x" { (x + dx).rem_euclid(m.width) } else { (y + dy).rem_euclid(m.height) }
}

/// query-x and query-y; `at` for query-at and query-here, which mostly look at the unit's own place.
fn place_value(cx: &mut Cx, is_x: bool, edge: Option<usize>, at: bool) -> i64 {
    let m = cx.ctx.world_map.as_ref().expect("a world's map");
    let q = query(cx.ctx);
    let (centre, size) = if is_x { (q.x, m.width) } else { (q.y, m.height) };
    let which = if is_x { 0 } else { 1 };
    // The queries of who holds a tile mostly look at the unit's own, where its stack is: their edge states at
    // it or at one of query-x's places.
    if at && (edge == Some(0) || edge.is_none() && cx.rng.random() < 0.6) {
        // (The unit's place, on the map.)
        let centre = centre.rem_euclid(size);
        cx.ctx.get_or_insert_with(Place::default).0[which] = centre;
        return centre;
    }
    let edge = match edge {
        Some(_) if at => Some(cx.rng.randrange_to(PLACE_EDGES + 1) as usize),
        other => other,
    };
    let e = weighted_edge(cx.rng, edge, &[1., 1., 1., 1., 1., 1., 10.]);
    // A tile of the map, as the callers pass (wrapped where the map wraps).
    let around = centre + cx.rng.randrange(-3, 4);
    let v = [centre, centre + 3, centre - 4, 0, size - 1, size.div_euclid(2), around][e].rem_euclid(size);
    cx.ctx.get_or_insert_with(Place::default).0[which] = v;
    v
}

/// The scenario's experience levels (EXPR records): each its name, the stock rules', which a unit's description shows;
/// its hit points, as real games' levels have them, 2 to 5, and its retreat bonus.
pub fn experience_levels(cx: &mut Cx) -> Result<(), GenError> {
    let mut levels = Sparse::new((EXPR_SIZE * LEVELS) as usize);
    for i in 0..LEVELS {
        levels.put((EXPR_SIZE * i + EXPR_NAME) as usize, &ljust(EXPR_NAMES[i as usize], 32));
        let hp = cx.rng.randrange(2, 6);
        let retreat = cx.rng.choice(&[34, 50, 66]);
        put32(&mut levels, EXPR_SIZE * i + EXPR_HP, hp);
        put32(&mut levels, EXPR_SIZE * i + EXPR_HP + 4, retreat);
    }
    let at = place_sparse(cx, &levels)?;
    scenario_array(cx, "experience", at, LEVELS);
    Ok(())
}

/// fighter_odds' crash test's two units (powerless-near), which powerless() makes so after the worlds too.
pub struct Powerless {
    attacker: i64,
    defender: i64,
}

/// The crash test's attacker's type without an attack, its defender's without a defence, and neither an army nor in
/// one: again after the worlds' hooks, which give armies and their members.
fn powerless(cx: &mut Cx) {
    let Some(&Powerless { attacker, defender }) = cx.ctx.get::<Powerless>() else { return };
    // (The scenario's records as they are then: a hook can place them anew.)
    let types = read32(cx.st, cx.places["scenario_unit_types"]);
    for (u, field) in [(attacker, TYPE_ATTACK), (defender, TYPE_DEFENCE)] {
        let kind = read32(cx.st, u + UNIT_TYPE);
        let at = types + TYPE_SIZE * kind;
        cx.st.write32(at + field, 0);
        let abilities = read32(cx.st, at + TYPE_ABILITIES) & !(1 << ARMY);
        cx.st.write32(at + TYPE_ABILITIES, abilities);
        cx.st.write32(u + UNIT_CONTAINER, -1);
    }
}

/// Each player's arrays where no world made them, where a test copies the AI's move of a worker, which reads its
/// owner's cities at the landmass of its home tile (ai_workers.cpp's move_terraformer), a city's capture, which clears
/// every player's targets that are the city and moves the city's count from its loser to its taker
/// (city_capture.cpp's do_capture_city), a city's razing or founding, which take a city off its landmass's counts or add
/// it, its owner's and the game's (city_raze.cpp's raze, city_founding.cpp's create_city), or a tech's unlock, which
/// upgrades its cities' orders: for each landmass of the
/// map's tiles, the count of its cities (player.h's cities_on_landmass, 0x1610) as the game keeps it, of the city
/// list's cities by their tiles' landmasses; its two targets (0x1608, 0x160c), a city's id or none, here now and then
/// a city of another player's there; and its counts of what its cities order (below).
fn player_arrays(ph: &mut Phase) -> civ3_gen::harness::GenResult {
    const PLAYER_TARGETS: [i64; 2] = [0x1608, 0x160C];
    const PLAYER_IMPROVEMENTS_ORDERED: i64 = 0x15E0;
    const PLAYER_UNITS_ORDERED: i64 = 0x15F4;
    const CITY_ORDER: i64 = 0x4C;
    const PLAYER_CITIES_ON_LANDMASS: i64 = 0x1610;
    const TILE_LANDMASS: i64 = 0x1E;
    let cx = &mut *ph.cx;
    let capture = cx.guests.contains_key(marks::unit_move::CAPTURE_COPY);
    // A city's razing clears the targets that are the city, takes its order off its owner's counts and its city off
    // the landmass's counts, the owner's and the game's (city_raze.cpp's raze).
    let raze = cx.guests.contains_key(marks::unit_move::RAZE_COPY);
    // A tech's unlock upgrades its cities' orders too (player_techs.cpp's after_new_tech, city_set_production).
    let orders_move = capture || raze || cx.guests.contains_key(marks::unit_move::UNLOCK_COPY);
    // A city's founding counts it on its landmass, its owner's and the game's (city_founding.cpp's create_city).
    let found = cx.guests.contains_key(marks::unit_move::FOUNDING_COPY);
    if !orders_move && !found && !cx.guests.contains_key(marks::unit_move::TERRAFORMER_COPY) {
        return Ok(());
    }
    let (Some(m), Some(&players)) = (cx.ctx.world_map.clone(), cx.places.get("players")) else { return Ok(()) };
    let landmass = |st: &mut State, t: i64| st.read_written(t + TILE_LANDMASS, 2).map(|b| i64::from(i16::from_le_bytes([b[0], b[1]])));
    let count = m.pool.iter().chain([&m.dummy]).filter_map(|t| landmass(cx.st, *t)).max().unwrap_or(0).max(0) + 1;
    // (owner, landmass, id) of each city of the list.
    let cities: Vec<(i64, i64, i64)> = crate::finds::list_items(cx, "city_list")
        .into_iter()
        .filter_map(|c| {
            let owner = cx.st.read_written(c + cq::CITY_OWNER, 1)?[0] as i64;
            let id = cx.st.read_word32(c + 0x20)?;
            let place = cx.st.read_written(c + cq::CITY_X, 4)?;
            let (x, y) = (i64::from(i16::from_le_bytes([place[0], place[1]])), i64::from(i16::from_le_bytes([place[2], place[3]])));
            Some((owner, landmass(cx.st, tile_of(&m, x, y)).unwrap_or(-1), id))
        })
        .collect();
    // (owner, order type, record) of each city of the list, and the records' counts.
    let orders: Vec<(i64, i64, i64)> = crate::finds::list_items(cx, "city_list")
        .into_iter()
        .filter_map(|c| {
            let owner = cx.st.read_written(c + cq::CITY_OWNER, 1)?[0] as i64;
            let (record, kind) = (cx.st.read_word32(c + CITY_ORDER)?, cx.st.read_word32(c + CITY_ORDER + 4)?);
            Some((owner, kind, record))
        })
        .collect();
    let count_of = |cx: &mut Cx, name: &str| cx.places.get(name).and_then(|a| cx.st.read_word32(*a)).map_or(0, |v| v as i32 as i64);
    let (buildings, unit_types) = (count_of(cx, "scenario_building_count"), count_of(cx, "scenario_unit_type_count"));
    for k in 0..32 {
        let base = players + PLAYER_SIZE * k;
        let at = base + PLAYER_CITIES_ON_LANDMASS;
        if !cx.st.contains_write(at) {
            let counts: Vec<i64> = (0..count).map(|l| cities.iter().filter(|c| c.0 == k && c.1 == l).count() as i64).collect();
            let a = place(cx, &le_words(counts))?;
            cx.st.write32(at, a);
        }
        // Its counts of the improvements and unit types its cities order (improvements_ordered, units_ordered), which a
        // capture's or an unlock's change of a city's order moves (city_production.cpp's set_production): as the game keeps them,
        // of the list's cities' orders, for each BLDG and PRTO record.
        for (off, kind, records) in [(PLAYER_IMPROVEMENTS_ORDERED, 1, buildings), (PLAYER_UNITS_ORDERED, 2, unit_types)] {
            if !orders_move || records <= 0 || cx.st.contains_write(base + off) {
                continue;
            }
            let counts: Vec<u8> = (0..records)
                .flat_map(|r| (orders.iter().filter(|o| **o == (k, kind, r)).count() as i16).to_le_bytes())
                .collect();
            let a = place(cx, &counts)?;
            cx.st.write32(base + off, a);
        }
        for off in PLAYER_TARGETS.into_iter().filter(|_| capture || raze) {
            if cx.st.contains_write(base + off) {
                continue;
            }
            let mut targets = Vec::new();
            for l in 0..count {
                let theirs: Vec<i64> = cities.iter().filter(|c| c.0 != k && c.1 == l).map(|c| c.2).collect();
                targets.push(if theirs.is_empty() || cx.rng.random() < 0.5 { M32 } else { cx.rng.choice(&theirs) });
            }
            let a = place(cx, &le_words(targets))?;
            cx.st.write32(base + off, a);
        }
    }
    // The game's cities by landmass (game.h's per_continent), of the list's cities, as the game keeps them: an array
    // a game always has (game_allocate_continents), where a world gave none.
    const GAME_PER_CONTINENT: i64 = 0x4F0;
    let game = cx.places["game"];
    if (raze || found) && cx.st.read_word32(game + GAME_PER_CONTINENT).is_none_or(|a| a == 0) {
        let counts: Vec<i64> = (0..count).map(|l| cities.iter().filter(|c| c.1 == l).count() as i64).collect();
        let a = place(cx, &le_words(counts))?;
        cx.st.write32(game + GAME_PER_CONTINENT, a);
    }
    Ok(())
}

/// What a unit's despawn reads where the test copies one (DESPAWN_COPY) and no world made it: the units' fields, their
/// levels and the scenario's experience levels, which it asks its unit's hit points of (units::max_hit_points; a game always has
/// its EXPR records), and the players' armies and units by type. After the worlds (slot map_cities), so that their own draws
/// stay as they were.
fn default_units(ph: &mut Phase) -> civ3_gen::harness::GenResult {
    let cx = &mut *ph.cx;
    let despawn = cx.guests.contains_key(marks::unit_move::DESPAWN_COPY);
    if !despawn && !cx.guests.contains_key(marks::unit_move::MOVE_COPY) {
        return Ok(());
    }
    // Each unit's fields that no world set, within its own room (up to the next unit's), as its constructor leaves them
    // (world::unit_init: the despawn reads its moving byte, group move, flags and the rest) and its animation idle until
    // its art is loaded (unit_object; a move reads its byte at 0x38D, unit_move.cpp's move), and where a test has the
    // despawn its level one of the records (units::max_hit_points indexes them by it unchecked).
    let mut units = crate::finds::list_items(cx, "unit_list");
    units.extend(cx.st.read_word32(marks::city_turn::SPAWNED_UNIT).filter(|u| *u != 0));
    let mut sorted = units.clone();
    sorted.sort_unstable();
    sorted.dedup();
    for u in units {
        let Some(&(_, hi)) = cx.lay.used().iter().find(|(lo, hi)| *lo <= u && u < *hi) else { continue };
        let next = sorted.iter().copied().find(|v| *v > u).unwrap_or(i64::MAX);
        let room = (hi.min(next) - u).min(FULL_UNIT_SIZE);
        let mut init = Sparse::new(room as usize);
        world::unit_init_sized(&mut init, room);
        if room > UNIT_ANIMATION_111 {
            init.put(UNIT_ANIMATION_111 as usize, &[0]);
        }
        crate::finds::fill_unwritten(cx, u, &init);
        let at = u + UNIT_EXPERIENCE;
        if despawn && room >= UNIT_EXPERIENCE + 4 && cx.st.read_word32(at).is_none_or(|v| !(0..LEVELS).contains(&v)) {
            let v = cx.rng.randrange_to(LEVELS);
            cx.st.write32(at, v);
        }
    }
    if !despawn {
        return Ok(());
    }
    // The players' armies (player.h's army_count, a word), which a despawn of an army takes one off, few, and their
    // units and military units, which it takes its unit off, at least the list's of theirs, where a world left them.
    let players = cx.places["players"];
    let owners: Vec<i64> = crate::finds::list_items(cx, "unit_list").into_iter().filter_map(|u| cx.st.read_word32(u + UNIT_OWNER)).collect();
    let unit_count = cx.places.get("players_unit_count").copied();
    for k in 0..32 {
        let base = players + PLAYER_SIZE * k;
        if !cx.st.contains_write(base + PLAYER_ARMY_COUNT) {
            let v = cx.rng.choice(&[0, 0, 1, 2]);
            cx.st.write_le(base + PLAYER_ARMY_COUNT, v, 2);
        }
        let mine = owners.iter().filter(|o| **o == k).count() as i64;
        for at in [Some(base + PLAYER_UNIT_COUNT), unit_count.map(|g| g + PLAYER_SIZE * k)].into_iter().flatten() {
            if !cx.st.contains_write(at) {
                let v = mine + cx.rng.choice(&[0, 0, 1, 5]);
                cx.st.write32(at, v);
            }
        }
        if !cx.st.contains_write(base + PLAYER_UNIT_COUNT + 4) {
            let v = cx.rng.randrange_to(mine + 1);
            cx.st.write32(base + PLAYER_UNIT_COUNT + 4, v);
        }
    }
    // Each player's units by type (player.h's unit_type_counts, by PRTO record), which a despawn lowers its owner's of,
    // where a world left them: as many as the list holds of its of each, as the game keeps them.
    let count = cx.places.get("scenario_unit_type_count").and_then(|g| cx.st.read_word32(*g)).unwrap_or(0).clamp(0, 0x400);
    if count > 0 {
        let players = cx.places["players"];
        let units: Vec<(i64, i64)> = crate::finds::list_items(cx, "unit_list")
            .into_iter()
            .filter_map(|u| Some((cx.st.read_word32(u + UNIT_OWNER)?, cx.st.read_word32(u + UNIT_TYPE)?)))
            .collect();
        for k in 0..32 {
            let at = players + PLAYER_SIZE * k + PLAYER_TYPE_COUNTS;
            if cx.st.read_word32(at).is_some_and(|a| a != 0) {
                continue;
            }
            let counts: Vec<u8> = (0..count)
                .flat_map(|t| (units.iter().filter(|(o, ty)| *o == k && *ty == t).count() as i16).to_le_bytes())
                .collect();
            let a = place(cx, &counts)?;
            cx.st.write32(at, a);
        }
    }
    let Some(&global) = cx.places.get("scenario_experience") else { return Ok(()) };
    if cx.st.read_written(global, 4).is_some_and(|b| b != [0; 4]) {
        return Ok(());
    }
    experience_levels(cx)
}

/// The scenario's governments where the test copies a unit's move (MOVE_COPY), which reads them, and no world made
/// them (the pointer unwritten or null): a game always has its GOVT records, and every player one of them
/// (player_set_government, biq's GOVT reader). A unit's move asks its owner's government's military police
/// (unit_move.cpp's police, Government+0x1ac) wherever it moves, so every world whose units move holds them. The
/// records are the install's (zeros without them), each with its relations toward every record, which the reader
/// gives each; the players' governments are those the worlds wrote at their records (player.h's +0xa0), else one of
/// the records. After the worlds (slot map_cities), so that the worlds' own draws stay as they were.
pub const GOVERNMENT_SIZE: i64 = 0x1E8;
const GOVERNMENT_RELATIONS: i64 = 0x19C;
const GOVERNMENT_RELATION_COUNT: i64 = 0x1B0;
const GOVERNMENTS: i64 = 4;

fn default_governments(ph: &mut Phase) -> civ3_gen::harness::GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(marks::unit_move::MOVE_COPY) {
        return Ok(());
    }
    let Some(&global) = cx.places.get("scenario_governments") else { return Ok(()) };
    // Null where a world left the scenario's pointers as the loader leaves them before a game's rules are read.
    if cx.st.read_written(global, 4).is_some_and(|b| b != [0; 4]) {
        return Ok(());
    }
    let n = GOVERNMENTS;
    let files: Vec<Vec<u8>> = real_biq::file_records("GOVT").iter().filter_map(|b| real_biq::government(b).map(|g| g.0)).collect();
    let vtable = cx.places.get("government_vtable").copied();
    let mut records = Sparse::new((GOVERNMENT_SIZE * n) as usize);
    for g in 0..n {
        let mut record = if files.is_empty() { vec![0; GOVERNMENT_SIZE as usize] } else { cx.rng.choice_ref(&files).clone() };
        // Its relations toward each government, as many as the records (biq's reader), of small modifiers as the
        // moves' world's (the editor's range).
        let rows: Vec<i64> = (0..n).flat_map(|_| [0, 0, cx.rng.choice(&[-10, -5, 0, 0, 5])]).collect();
        let rows = place(cx, &le_words(rows))?;
        record[GOVERNMENT_RELATIONS as usize..][..4].copy_from_slice(&(rows as i32).to_le_bytes());
        record[GOVERNMENT_RELATION_COUNT as usize..][..4].copy_from_slice(&(n as i32).to_le_bytes());
        if let Some(v) = vtable {
            record[..4].copy_from_slice(&(v as i32).to_le_bytes());
        }
        records.put((GOVERNMENT_SIZE * g) as usize, &record);
    }
    let at = place_sparse(cx, &records)?;
    scenario_array(cx, "governments", at, n);
    if let Some(&each) = cx.places.get("players_government") {
        let players = cx.places["players"];
        for k in 0..32 {
            let off = PLAYER_SIZE * k;
            if cx.st.contains_write(each + off) {
                continue;
            }
            let v = match cx.st.read_written(players + off + PLAYER_GOVERNMENT, 4) {
                Some(b) => i32::from_le_bytes(b.try_into().unwrap()) as i64,
                None => cx.rng.randrange_to(n),
            };
            cx.st.write32(each + off, v);
        }
    }
    Ok(())
}

pub fn module() -> Module {
    let worlds = UNIT_WORLDS.len() as i64;
    let setups = SETUP_COUNTS.len() as i64;
    Module {
        name: "unit_queries",
        kinds: vec![
            KindDecl::new("query-unit", worlds).guests(CIV_GUEST).wide(),
            KindDecl::new("query-bombarder", worlds).guests(CIV_GUEST).wide(),
            KindDecl::new("query-unit-or-null", worlds).guests(CIV_GUEST).wide(),
            KindDecl::new("query-opponent-ref", worlds).guests(CIV_GUEST).wide(),
            KindDecl::new("query-unit-type", 1).guests(CIV_GUEST).wide(),
            KindDecl::new("query-owner", OWNER_EDGES).wide(),
            KindDecl::new("query-mover", OWNER_EDGES).wide(),
            KindDecl::new("query-viewer", 4).wide(),
            KindDecl::new("query-ability", ABILITY_EDGES).wide(),
            KindDecl::new("query-terrain", TERRAIN_EDGES).wide(),
            KindDecl::new("query-x", PLACE_EDGES).wide(),
            KindDecl::new("query-y", PLACE_EDGES).wide(),
            KindDecl::new("query-game-setup", setups).wide(),
            KindDecl::new("query-civ", CIV_EDGES).wide(),
            KindDecl::new("query-at-x", 2).guests(CIV_GUEST).wide(),
            KindDecl::new("query-at-y", 2).wide(),
            KindDecl::new("query-filter", CALLED_FILTERS).wide(),
            KindDecl::new("query-filter-arg", FILTER_ARGS.len() as i64).wide(),
            KindDecl::new("query-passenger", 3).wide(),
            KindDecl::new("query-direction", 3).wide(),
            KindDecl::new("query-step-x", 3).wide(),
            KindDecl::new("query-step-y", 3).wide(),
            KindDecl::new("query-here-x", 2).wide(),
            KindDecl::new("query-here-y", 2).wide(),
            KindDecl::new("query-rival", 3).wide(),
            KindDecl::new("query-strength", 4).wide(),
            KindDecl::new("query-near", 3).wide(),
            KindDecl::new("powerless-near", 1).wide(),
            KindDecl::new("attack-direction", 2).wide(),
            KindDecl::new("query-pass-x", 1).wide(),
            KindDecl::new("query-pass-y", 1).wide(),
            KindDecl::new("battle-unit", worlds).guests(CIV_GUEST).wide(),
            KindDecl::new("battle-rival", 2).wide(),
        ],
        // The kinds that make a unit's world first, which the zone of control's kinds make otherwise.
        looping: Some(Loop::First(FIRST)),
        value: Some(value),
        hooks: vec![
            Hook { slot: "map_cities", when: |_, _| true, run: default_governments },
            Hook { slot: "map_cities", when: |_, _| true, run: default_units },
            Hook { slot: "map_cities", when: |_, _| true, run: player_arrays },
            Hook {
                slot: "settle",
                when: |_, _| true,
                run: |p| {
                    powerless(p.cx);
                    Ok(())
                },
            },
            Hook { slot: "map_cities", when: |_, _| true, run: crate::finds::hut_defaults },
        ],
        ..Module::default()
    }
}
