//! The city's turn (civ3/game/city_yields.cpp) and the phases of a player's turn.
//! Core registers the kinds among its combined ones:
//!
//! - turn-city: the address of a city of a cities' world (city_queries' city-world) with what the
//!   city's turn reads beyond the queries: the GOVT records' corruption and police, the DIFF records'
//!   percentages, the world sizes' optimal numbers of cities, the civilizations (whose has_trait is a
//!   callback), the CTZN records, the GOOD records' types, the RULE's food per citizen, draft penalty,
//!   citizens per happy face and its 0xd8, the players' races, difficulties, rates, city counts, small
//!   wonders' cities, building counts and their arrays of orders, weights and spaceship parts, the
//!   game's human players and difficulty, and for each city of the list its status, tiles' yields,
//!   causes of unhappiness, pollution, buildings' entries, unhappy turns, founding date and citizens,
//!   and a vtable whose methods that the turn calls are callbacks; and the map's tiles mostly in the
//!   area of the world's cities. The edge states go through TURN_WORLDS;
//! - turn-city-improvement, turn-city-unit: a turn-city whose order is of that kind;
//! - turn-mobilizing-city: a turn-city that its mobilized owner's shields may count;
//! - turn-trade-net: the trade network of a turn-city's world, which it makes; turn-city-id: a city
//!   of its list by id, or none;
//! - turn-citizen: a citizen of such a world's city; turn-citizens: its citizens' list, or a new city's; turn-culture: its owner's culture, of its player
//!   and mobilized or not, and turn-own-city the city;
//! - cult-records: the scenario's CULT records, the default rules';
//! - turn-unit-record: a PRTO record of such a world;
//! - turn-order: the address of an order of such a world's city, its own or a copy;
//! - turn-faces: the address of a count of a city's faces, 0 as recompute_happiness clears it;
//! - turn-player: such a world's city's owner;
//! - phase-player and the kinds over it: the barbarians or such a world's city's owner, with what a
//!   player's production phase, money, government and turn read (phase.rs), and what its diplomacy,
//!   deals, units, attitude, espionage and research read (worlds.rs);
//! - the kinds that take from those worlds: `value` says what each is.
//!
//! The world also has the unit and the popup that core's stubs of a player's new unit and the game's
//! popup give (SPAWNED_UNIT, POPUP_FORM).

mod phase;
mod worlds;

pub use phase::*;
pub use worlds::*;

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, DATA, ESP0, M32};
use civ3_gen::pack::choice_bytes;
use civ3_gen::random::Random;
use civ3_gen::state::{Placed, Sparse, Where};
use civ3_gen::templates::ESP_SHIFT;
use civ3_gen_checks::{invariants, ranges, real_biq};
use civ3_gen_core::registry::{CopyRule, Hook, KindDecl, Loop, Module, Phase};
use civ3_gen_units::city_queries::{self as cq, CitiesNeeded, CityQuery};
use civ3_gen_units::unit_queries::{self as uq, UnitRules};
use civ3_gen_units::{le_words, pick, place, place_sparse, read32};
use civ3_gen_world::cx::{Ctx, Cx};
use civ3_gen_world::objects;
use civ3_gen_world::world;
use std::collections::HashMap;

pub type R<T> = Result<T, GenError>;
pub type Guests = &'static [(&'static str, Option<i64>)];

// The records: GOVT (biq/government.h) and its corruption and police limit, DIFF (biq/difficulty.h),
// WSIZ (biq/world_size.h), RACE (0x974 bytes, a vtable first; the barbarians' and three civilizations',
// whose races the players are), CTZN (biq/citizen.h) and GOOD (biq/resource.h).
pub const GOV_SIZE: i64 = 0x1E8;
pub const GOV_CORRUPTION: i64 = 0x18C;
pub const GOV_POLICE: i64 = 0x1AC;
pub const GOV_XENOPHOBIC: i64 = 0x24;
pub const GOV_WAR_WEARINESS: i64 = 0x1E4;
pub const GOV_MAINTENANCE: i64 = 0x14;
pub const GOV_RATE_CAP: i64 = 0x1BC;
pub const GOV_FREE_UNITS: i64 = 0x1D0;
pub const GOV_UNIT_COST: i64 = 0x1E0;
pub const GOVS: i64 = 4;
pub const DIFF_SIZE: i64 = 0x7C;
pub const DIFF_OPTIMAL: i64 = 0x6C;
pub const DIFF_CORRUPTION: i64 = 0x74;
pub const DIFF_FREE_SUPPORT: i64 = 0x5C;
pub const DIFF_PER_CITY: i64 = 0x60;
pub const DIFF_COST_FACTOR: i64 = 0x68;
pub const DIFFS: i64 = 4;
pub const DIFF_TRANSITION: i64 = 0x48;
pub const DIFF_CONTENT_CITIZENS: i64 = 0x44;
pub const DIFF_QUELLED: i64 = 0x78;
pub const WSIZE_SIZE: i64 = 0x54;
pub const WSIZE_OPTIMAL: i64 = 0x04;
pub const WSIZE_TECH_RATE: i64 = 0x08;
pub const WSIZES: i64 = 5;
pub const CIV_SIZE: i64 = 0x974;
pub const CIVS: i64 = 4;
pub const CTZN_SIZE: i64 = 0x80;
pub const CTZN_LUXURY: i64 = 0x6C;
pub const CTZN_CORRUPTION: i64 = 0x78;
pub const CTZN_CONSTRUCTION: i64 = 0x7C;
pub const CTZN_TECH: i64 = 0x68;
pub const CTZNS: i64 = 3;
pub const GOOD_SIZE: i64 = 0x5C;
// The trade network's connections (TradeNetLayout), and a tile's city that each player's roads reach
// (TileLayout's connected_city, an int16 per player).
const TRADE_CONNECTIONS: i64 = 0x38;
const PLAYER_1614: i64 = 0x1614;
const TILE_CONNECTED_CITY: i64 = 0x6E;
pub const GOOD_TYPE: i64 = 0x3C;
pub const TECH_SIZE: i64 = 0x74;
pub const TECH_FLAGS: i64 = 0x68;
// A player's fields (player.h) that the turn reads, and the named globals the original reads them at;
// "" for none.
pub const PLAYER_FIELD_RACE: (i64, &str) = (0x20, "");
pub const PLAYER_FIELD_DIFFICULTY: (i64, &str) = (0x30, "players_difficulty");
pub const PLAYER_FIELD_LUXURY_RATE: (i64, &str) = (0x1A4, "players_luxury_rate");
pub const PLAYER_FIELD_SCIENCE_RATE: (i64, &str) = (0x1A8, "players_science_rate");
pub const PLAYER_FIELD_CITY_COUNT: (i64, &str) = (0x194, "players_city_count");
pub const PLAYER_FIELD_BUILDING_COUNTS: (i64, &str) = (0x15DC, "players_building_counts");
pub const PLAYER_FIELD_SMALL_WONDER_CITIES: (i64, &str) = (0x15E8, "players_small_wonder_cities");
// The arrays of words by BLDG or PRTO record or spaceship part, in WORD_ARRAYS' order.
pub const WORD_ARRAYS: [(i64, &str, &[i64]); 5] = [
    (0x15E0, "players_improvements_ordered", &[-1, 0, 1, 2, 5]),
    (0x15E4, "players_improvement_weights", &[0, 0, 1, 0x40, -1]),
    (0x15F4, "players_units_ordered", &[-1, 0, 1, 2, 5]),
    (0x15F8, "players_unit_weights", &[0, 0, 1, 0x40, -1]),
    (0x15FC, "players_spaceship_parts", &[0, 0, 1]),
];
// What a player's rules of building read (builds_world): the PRTO records' fields, the RULE's, the
// player's and its cities' queues.
pub const TYPE_SHIELD_COST: i64 = 0x54;
pub const TYPE_REQUIRED_TECH: i64 = 0x74;
pub const TYPE_AVAILABLE_TO: i64 = 0x90;
pub const TYPE_BASE_TYPE: i64 = 0xA0;
pub const TYPE_UPGRADE_TO: i64 = 0x78;
pub const TYPE_MOVEMENT: i64 = 0x70;
pub const RULES_CITIES_PER_ARMY: i64 = 0x3CDC + 0x78;
pub const RULES_BATTLE_UNIT: i64 = 0x3CDC + 0xA8;
pub const PLAYER_FLAGS: i64 = 0x40;
pub const PLAYER_ARMIES: i64 = 0x188;
pub const CITY_QUEUE_COUNT: i64 = 0x1F8;
pub const CITY_QUEUE: i64 = 0x1FC;
pub const PLAYER_HASH_AT: i64 = 0x20D0;
pub const PLAYER_EMBASSY_AT: i64 = 0xD50;
// What the AIs keep for a person of a hotseat game (player.h's deal_ and contact_ fields).
pub const PLAYER_DEAL_WAITING: i64 = 0x130D;
pub const PLAYER_DEAL_MESSAGE: i64 = 0x1330;
pub const PLAYER_DEAL_ARG: i64 = 0x13B0;
pub const PLAYER_DEAL_FROM: i64 = 0x1430;
pub const PLAYER_DEAL_NO_AUDIENCE: i64 = 0x14B0;
pub const PLAYER_DEAL_MEETING: i64 = 0x14D0;
pub const PLAYER_DEAL_THEIR_PROPOSAL: i64 = 0x14F0;
pub const PLAYER_CONTACT_WAITING: i64 = 0x1510;
pub const PLAYER_CONTACT_KIND: i64 = 0x1530;
pub const PLAYER_HOTSEAT_OFFERS: i64 = 0x1CD0;
pub const PLAYER_LISTS_1ED0: i64 = 0x1ED0;
pub const PLAYER_SPY_AT: i64 = 0xD70;
pub const HASH_COPIED: [&str; 5] =
    ["player_hash_allocate", "player_hash_grow", "player_hash_shrink", "player_hash_too_full", "player_hash_key_index"];
pub const HASH_SLOTS: [i64; 5] = [0x04, 0x08, 0x0C, 0x10, 0x18];
// The game's human players and difficulty (game.h).
pub const GAME_HUMANS: i64 = 0x64;
pub const GAME_DIFFICULTY: i64 = 0x2C;
pub const GAME_RANDOM_STATE: i64 = 0x5C;
// The game's per-tech masks (Game+0x510, game.h's tech_kinds).
pub const GAME_TECH_MASKS: i64 = 0x510;
// A city's fields (city.h) beyond the queries'.
pub const CITY_STATUS: i64 = 0x30;
pub const CITY_DRAFT_COUNT: i64 = 0x6C;
pub const CITY_DRAFT_UNHAPPY_TURNS: i64 = 0x70;
pub const GOV_HURRYING: i64 = 0x1A0;
pub const GOV_DRAFT_LIMIT: i64 = 0x1A8;
// The functions that make specialists of workers and ask the city for the tile it gives up first
// (civ3/game/city_tiles.cpp).
const SPECIALIST_FUNCTIONS: &[&str] = &["city_can_add_specialist", "city_add_specialists", "city_restore_order"];
// The functions whose worlds have the governments' hurrying and draft limits and the cities' drafts.
const HURRY_READERS: &[&str] = &["city_can_draft", "city_draft", "city_hurry_citizens", "city_can_hurry", "city_hurry", "city_hurry_price", "city_pay_hurry"];
pub const CITY_PROPAGANDA_UNHAPPY: i64 = 0x1C0;
pub const CITY_RUSH_UNHAPPY_TURNS: i64 = 0x1C4;
pub const CITY_DATE_UNIT: i64 = 0x358;
pub const CITY_DATE_MONTH: i64 = 0x35C;
pub const CITY_DATE_WEEK: i64 = 0x360;
pub const CITY_DATE_YEAR: i64 = 0x364;
pub const CITY_GOVERNOR: i64 = 0x34;
pub const CITY_FOOD: i64 = 0x40;
pub const CITY_ORDER_ID: i64 = 0x4C;
pub const CITY_ORDER_TYPE: i64 = 0x50;
pub const CITY_RALLY_X: i64 = 0x1D8;
pub const CITY_RALLY_Y: i64 = 0x1DC;
pub const CITY_EXTRA_SHIELDS: i64 = 0x3B8;
// The functions that read a city's production queue.
const QUEUE_READERS: [&str; 12] = [
    "city_queue_set", "city_next_in_queue", "city_queue_add", "city_queue_has", "main_screen_needs_improvement", "city_do_production",
    "city_grow", "city_do_upkeep",
    // The network game's handlers of a city's queue and production (gen-ui's net_handlers.rs).
    "mp_receive_queue_set", "mp_receive_clear_queue", "mp_receive_spaceship_choice", "mp_receive_production",
];
// The functions whose tests complete a city's unit (city_production.cpp's spawn_unit_if_done), whose new unit can go to
// its city's rally point (a rebase or its orders) and whose population cost can empty the city.
const SPAWNERS: [&str; 4] = ["city_add_building_if_done", "city_do_production", "city_do_upkeep", "city_spawn_unit_if_done"];
// The upkeep's functions (civ3/game/city_upkeep.cpp and the files of its parts), whose world has what they
// read beyond the turn's (upkeep_world).
const UPKEEP_FUNCTIONS: [&str; 12] = [
    "city_do_upkeep", "city_grow", "city_disease", "city_disease_popup", "city_meltdown", "city_disorder", "city_celebration",
    "city_do_production", "city_animation_setup", "city_recompute_cultural_level", "main_screen_needs_improvement", "city_queue_has",
];
// Its timers toward its buildings' units: a vector's first, last and end.
pub const CITY_TIMERS: i64 = 0x37C;
// A player's units in production by AI strategy (player.h's units_in_production).
pub const PLAYER_IN_PRODUCTION: i64 = 0x148;
// A PRTO record's AI strategies (biq/unit_type.h).
pub const TYPE_AI_STRATEGIES: i64 = 0x8C;
pub const CITY_UPKEEP: i64 = 0x2C;
pub const CITY_TILE_YIELDS: i64 = 0x1C8;
pub const CITY_UNHAPPINESS: i64 = 0xCC;
pub const CITY_CITIZENS: i64 = 0xDC;
// Its improvements' pollution and the buildings' entries ({year, civ, culture} each, city.h's
// BuildingEntry).
pub const CITY_POLLUTION: i64 = 0x48;
pub const CITY_ENTRIES: i64 = 0xC4;
pub const ENTRY_SIZE: i64 = 0xC;
// Its culture a turn and its culture by player, and its name.
pub const CITY_CULTURE_INCOME: i64 = 0x13C;
pub const CITY_CULTURE: i64 = 0x140;
pub const CITY_NAME: i64 = 0x1E0;
pub const CITY_NAME_SIZE: usize = 24;
pub const CITIZEN_SIZE: i64 = 0x14C;
pub const CITIZEN_ITEM: i64 = 0x1C;
// Its population's count of specialists (city.h's CityPopulation).
pub const CITY_SPECIALISTS: i64 = 0x134;
pub const CITIZENS: i64 = 4;
// A tile's city whose area it is in (map.h).
pub const TILE_CITY_AREA: i64 = 0x6C;

/// The owner's capital in an edge state's world.
#[derive(Clone, Copy, PartialEq)]
pub enum Capital {
    Absent,
    City,
    Other,
}

// The edge states' worlds: the owner's kind of corruption, its capital, and whether the RULE's divisors
// are at their least.
pub const TURN_WORLDS: [(i64, Capital, bool); 7] = [
    (0, Capital::Other, false),
    (5, Capital::City, false),
    (4, Capital::Other, false),
    (6, Capital::Absent, false),
    (2, Capital::Other, true),
    (1, Capital::City, false),
    (3, Capital::Other, false),
];
// A city's vtable (city.h's City::slot_count) and the methods the turn calls: method_38(a), method_50(),
// method_54() and method_58(a).
pub const CITY_SLOTS: i64 = 0x1C;
pub const CITY_METHODS: [(i64, &str); 4] = [(0x38, "thiscall1"), (0x50, "thiscall0"), (0x54, "thiscall0"), (0x58, "thiscall1")];
// The unit and the popup the stubs give: their sizes, as far as the production reads them, their vtables',
// and the slots it calls (Unit's take_turn, the popup's text).
pub const UNIT_SIZE: i64 = 0x1E0;
pub const UNIT_TYPE: i64 = 0x40;
pub const UNIT_SLOTS: i64 = 0x1C;
pub const UNIT_TAKE_TURN: i64 = 0x54;
pub const POPUP_SIZE: i64 = 0x10;
pub const POPUP_SLOTS: i64 = 0x5E;
pub const POPUP_TEXT: i64 = 0x170;
pub const POPUP_REACH: i64 = 0x1594;
pub const POPUP_NO_IMAGE: i64 = 0x1590;
// The room of a popup that is shown: popup_show's stub writes its button at 0x1fd8, as the game's popups
// are that large.
pub const POPUP_SHOWN: i64 = 0x1FDC;
pub use civ3_gen_stubs::marks::city_turn::{IMPORTS_LEFT, IMPORTS_MARK, IMPORTS_MARK_AT, NEAREST_CITY, NO_OCCUPIERS, POPUP_FORM, SPAWNED_UNIT, SPY_CITIES};
// The leader's name that the stub of a player's gives (hall_of_fame's).
pub const HOF_LEADER: i64 = DATA + 0x80;
// The missions on a player that ask a person on the screen whom to target when they are given the spy's
// owner itself: the embassy's, the spy's planting and the exposure (espionage.h's mission).
pub const ASKING_MISSIONS: [i64; 3] = [0, 4, 8];
// The turn's panels' vtable (turn-panels): its slots, and the one that the people's turns call with a flag.
pub const TURN_PANEL_SLOTS: i64 = 4;
pub const TURN_PANEL_SHOW: i64 = 4;
pub const MESSAGE_LOG_SLOTS: i64 = 0x128 / 4;
pub const MESSAGE_LOG_SHOW: i64 = 0x124;
pub const KIND_EDGES: i64 = 3;
pub const YIELD_EDGES: i64 = 7;
pub const ORDER_EDGES: i64 = 2;
pub const PHASE_EDGES: i64 = 2;
pub const GOVERNMENT_EDGES: i64 = 2;
pub const TECH_EDGES: i64 = 3;
// A trade-list's edge cases: an empty one, and one of items.
pub const TRADE_EDGES: i64 = 2;
// The other players' edge cases: the player itself and the barbarians.
pub const OTHER_EDGES: i64 = 2;
pub const SPY_EDGES: i64 = 2;
// A trader-screen's RACE records' name getters, the game's methods (biq::Civilization's slots), which the
// tests that have one copy, and the texts they give.
pub const CIV_COPIED: [(i64, &str); 5] = [
    (0x08, "method_address_of_0x74"),
    (0x0C, "civilization_get_name"),
    (0x10, "civilization_get_leader_name"),
    (0x14, "civilization_get_leader_title"),
    (0x18, "civilization_get_noun"),
];
const CIV_NAMES: &[&str] = &[CIV_COPIED[0].1, CIV_COPIED[1].1, CIV_COPIED[2].1, CIV_COPIED[3].1, CIV_COPIED[4].1];
pub const CIV_COPYING: &[&str] = &["trader-screen", "phase-player", "phase-spawner"];

pub const FIRST: &[&str] = &[
    "turn-city",
    "turn-city-owner",
    "turn-city-item",
    "turn-city-buildings",
    "metropolis-city",
    "turn-city-improvement",
    "turn-city-unit",
    "turn-mobilizing-city",
    "turn-trade-net",
    "turn-player",
    "turn-citizen",
    "turn-citizens",
    "turn-culture",
    "phase-player",
    "phase-builder",
    "phase-cities-rush",
    "phase-auto",
    "phase-culture",
    "phase-spawner",
    "phase-unit",
    "phase-greeter",
    "phase-embargoer",
    "phase-proposer",
    "phase-id",
    "phase-main-screen",
    "phase-retire-screen",
    "phase-city",
    "phase-map",
    "phase-map-id",
    "phase-diplomat",
    "phase-reviewer",
    "phase-dealer",
    "triple-list",
    "phase-negotiator",
    "phase-valuer",
    "phase-trader",
    "phase-meetings",
    "trader-screen",
    "phase-spy",
    "phase-palace",
    "phase-spy-player",
    "espionage-screen",
];

// The kinds' callbacks: the tables' key_index of a cities' world, the civilizations' has_trait, aggression
// and free techs in every world, the player's slots that answer (PLAYER_TURN_SLOTS' and best_government)
// and the city's tile it gives up first (SPECIALIST_FUNCTIONS'), and, in a phase's worlds, the player's slots
// of more arguments.
const TURN_GUESTS: Guests = &[
    ("hash_key_index", None),
    ("thiscall1", None),
    ("thiscall0", None),
    ("thiscall6", None),
    ("civ_has_trait", None),
    ("civ_aggression", None),
    ("civ_free_tech", None),
    ("player_attitude", None),
    ("player_compare_races", None),
    ("player_consider_trade", None),
    ("player_eight", None),
    ("player_map_value", None),
    ("player_mood", None),
    ("player_relation_score", None),
    ("player_tech_value", None),
    ("player_best_government", None),
    ("thiscall0_type", None),
    ("thiscall2_type", None),
    ("city_defenders_wanted", None),
    ("city_worst_worked_tile_slot", None),
];
pub const PHASE_GUESTS: Guests = &[
    ("hash_key_index", None),
    ("thiscall1", None),
    ("thiscall0", None),
    ("thiscall6", None),
    ("player_unit_to_disband", None),
    ("player_choice_of_research", None),
    ("player_weakest_target_city", None),
    ("civ_has_trait", None),
    ("civ_aggression", None),
    ("civ_free_tech", None),
    ("player_attitude", None),
    ("player_compare_races", None),
    ("player_consider_trade", None),
    ("player_eight", None),
    ("player_map_value", None),
    ("player_mood", None),
    ("player_relation_score", None),
    ("player_tech_value", None),
    ("player_best_government", None),
    ("thiscall0_type", None),
    ("thiscall2_type", None),
    ("city_defenders_wanted", None),
    ("thiscall2", None),
    ("thiscall3", None),
    ("thiscall10", None),
    ("city_unit_type_choice", None),
];
const MAP_GUESTS: Guests = &[
    ("hash_key_index", None),
    ("thiscall1", None),
    ("thiscall0", None),
    ("thiscall6", None),
    ("player_unit_to_disband", None),
    ("player_choice_of_research", None),
    ("player_weakest_target_city", None),
    ("thiscall4", None),
    ("civ_has_trait", None),
    ("civ_aggression", None),
    ("civ_free_tech", None),
    ("player_attitude", None),
    ("player_compare_races", None),
    ("player_consider_trade", None),
    ("player_eight", None),
    ("player_map_value", None),
    ("player_mood", None),
    ("player_relation_score", None),
    ("player_tech_value", None),
    ("player_best_government", None),
    ("thiscall0_type", None),
    ("city_defenders_wanted", None),
    ("thiscall2", None),
    ("thiscall3", None),
    ("thiscall10", None),
    ("city_unit_type_choice", None),
];
const PANEL_GUESTS: Guests = &[
    ("thiscall1", None),
    ("thiscall0", None),
    ("civ_has_trait", None),
    ("civ_aggression", None),
    ("civ_free_tech", None),
    ("player_attitude", None),
    ("player_compare_races", None),
    ("player_consider_trade", None),
    ("player_eight", None),
    ("player_map_value", None),
    ("player_mood", None),
    ("player_relation_score", None),
    ("player_tech_value", None),
    ("player_best_government", None),
    ("thiscall0_type", None),
    ("city_defenders_wanted", None),
];
const TRIPLE_GUESTS: Guests = &[
    ("thiscall1", None),
    ("civ_has_trait", None),
    ("civ_aggression", None),
    ("civ_free_tech", None),
    ("player_attitude", None),
    ("player_compare_races", None),
    ("player_consider_trade", None),
    ("player_eight", None),
    ("player_map_value", None),
    ("player_mood", None),
    ("player_relation_score", None),
    ("player_tech_value", None),
    ("player_best_government", None),
    ("thiscall0_type", None),
    ("city_defenders_wanted", None),
];

/// The first turn whose date's year is 0 (dates.cpp: the start year and the time scale's units), for a
/// scale of years, if any of its first thousand turns has it.
fn year_zero_turn(cx: &mut Cx) -> Option<i64> {
    let get = |cx: &mut Cx, name: &str, at: i64| cx.places.get(name).and_then(|&g| cx.st.read_word32(g + at)).map(|v| v as i32 as i64);
    if get(cx, "game_setup_time_unit", 0)? != 0 {
        return None;
    }
    let start = get(cx, "game_setup_start_year", 0)?;
    let mut parts = Vec::new();
    for k in 0..7 {
        parts.push((get(cx, "game_setup_time_units", 4 * k - 0x1C)?, get(cx, "game_setup_time_units", 4 * k)?));
    }
    let (mut year, mut turn) = (start, 0);
    for (turns, units) in parts {
        for _ in 0..turns.max(0) {
            if year == 0 {
                return Some(turn);
            }
            year += units;
            turn += 1;
            if turn > 1000 {
                return None;
            }
        }
    }
    (year == 0).then_some(turn)
}

/// What this module adds to the city query, once its world has them.
#[derive(Default)]
pub struct Turn {
    pub governments: i64,
    pub difficulties: i64,
    pub world_sizes: i64,
    pub civ_has_trait: i64,
    pub civ_free_tech: i64,
    pub civ: i64,
    pub civ_count: i64,
    pub goods_at: i64,
    pub city_vtable: i64,
    pub popup_vtable: i64,
    pub tech_records: i64,
    pub tech_records_count: i64,
    pub turn: i64,
    pub phase_government: i64,
    pub units: i64,
    pub techs: i64,
    pub landmasses: i64,
    pub spy_targets: Vec<i64>,
    /// 0 before a dealer's world has it.
    pub node_vtable: i64,
    pub deals: Deals,
    pub paired_maps: bool,
    pub map_order: i64,
    pub civ_vtable: i64,
    pub civs_at: i64,
}

/// A deal's item: its kind, sub-kind and amount.
pub type Item = (i64, i64, i64);
/// Each (player, other)'s deals, each its end and its items.
pub type Deals = HashMap<(i64, i64), Vec<(i64, Vec<Item>)>>;

pub struct PhasePlayer(pub i64);
pub struct SpyWorld;
pub struct DealsWorld;
struct BuildsWorld;
struct PhaseOther(i64);
struct TileY(i64);
struct TripleNodes(Vec<i64>);
/// The player that destroyed-player chose, whom destroyed-killer does not take.
struct Destroyed(i64);
/// The AI player's functions that weigh its and the targets' units by their hit points (ai_player.cpp).
const UNIT_WEIGHERS: &[&str] = &["player_best_target_city", "player_weakest_target_city", "player_recompute_landmasses", "player_unit_to_disband"];
/// The other player and the deal of the dealer's with it that deal-theirs chose, which deal-mine and deal-other take.
#[derive(Clone, Copy)]
struct DealPair(i64, Option<usize>);
struct EspionageMission(i64);
struct SpyAsks(bool);
/// The deal's kind and what it holds.
#[derive(Default)]
struct Deal {
    kind: Option<i64>,
    held: Option<i64>,
}

pub fn query(ctx: &Ctx) -> &CityQuery {
    ctx.get::<CityQuery>().expect("a city's world before it")
}

pub fn turn(ctx: &mut Ctx) -> &mut Turn {
    ctx.get_mut::<Turn>().expect("a turn-city's world before it")
}

/// The bytes of a `<f`, as a choice's float gives them.
pub fn float_bytes(rng: &mut Random, population: &[f32], count: usize) -> Vec<u8> {
    (0..count).flat_map(|_| rng.choice(population).to_le_bytes()).collect()
}

/// `n` records of random bytes (the driver's fill) but for `fields`: an
/// offset and the value of the record's index, drawn in the order given.
pub fn records(rng: &mut Random, n: i64, size: i64, fields: &mut [(i64, &mut dyn FnMut(&mut Random, i64) -> i64)]) -> Sparse {
    let mut data = Sparse::new((size * n) as usize);
    for i in 0..n {
        for (off, value) in fields.iter_mut() {
            data.put_u32((size * i + *off) as usize, value(rng, i) & M32);
        }
    }
    data
}

/// The CTZN records: random bytes but for their construction, 0 to 2.
pub fn ctzn_records(rng: &mut Random) -> Sparse {
    records(rng, CTZNS, CTZN_SIZE, &mut [(CTZN_CONSTRUCTION, &mut |rng, _| rng.choice(&[0, 1, 2]))])
}

/// A citizens' id list (id_list.h) of one to `most` citizens of the city at `city`, as a city has one at
/// least, in one block, some slots empty, each with every field the game sets (city.h's Citizen), and the
/// city's count of its specialists.
pub fn citizens(cx: &mut Cx, most: i64, city: i64) -> R<Vec<u8>> {
    let count = cx.rng.randrange(1, most + 1);
    let block = cx.lay.place(cx.rng, CITIZEN_SIZE * count, 0)?;
    let cid = read32(cx.st, city + cq::CITY_ID);
    // The tiles of the city's area that its workers work, each a tile of its own (0, the city's, for none).
    let area: Vec<i64> = (1..21).collect();
    let tiles = cx.rng.sample(&area, count as usize);
    let (mut items, mut specialists) = (Vec::with_capacity(count as usize), 0);
    let races = cq::PLAYERS.max(2);
    for i in 0..count {
        let mut data = Sparse::new(CITIZEN_SIZE as usize);
        // Its flag, a bool, its mood, its specialty (mostly the scenario's default citizen, 0, else a
        // specialist, who works no tile) and its race, a RACE index but the barbarians' (0), whom no city's
        // citizens are; its city and its slot in the list, and the race and the turn of an owner of another
        // race, mostly none.
        let status = if cx.rng.random() < 0.8 { 0 } else { 1 };
        let mood = cx.rng.choice(&[0, 1, 1, 2, 2]);
        let worker_type = if cx.rng.random() < 0.7 { 0 } else { cx.rng.randrange_to(CTZNS) };
        let race = cx.rng.randrange(1, races);
        let race_turn = cx.rng.choice(&[0, 0, 3, 40]);
        let owner_race = if cx.rng.random() < 0.8 { M32 } else { cx.rng.randrange(1, races) };
        let owner_turn = if cx.rng.random() < 0.8 { M32 } else { cx.rng.randrange_to(100) };
        data.put(0x20, &[status as u8]);
        let tile = if status != 0 || worker_type != 0 { 0 } else { tiles[i as usize] };
        data.put_le(0x21, tile, 2);
        specialists += i64::from(worker_type != 0);
        for (off, v) in [(0x128, mood), (0x12C, 0), (0x130, race_turn), (0x134, cid), (0x138, i), (0x13C, worker_type), (0x140, race), (0x144, owner_race), (0x148, owner_turn)] {
            data.put_u32(off, v);
        }
        cx.st.write_sparse(block + CITIZEN_SIZE * i, &data);
        items.push(if cx.rng.random() < 0.05 { 0 } else { block + CITIZEN_SIZE * i + CITIZEN_ITEM });
    }
    cx.st.write32(city + CITY_SPECIALISTS, specialists);
    // Its slots, of a capacity of the game's (8, doubled as it grows), the room past the citizens free.
    let mut capacity = 8;
    while capacity < count {
        capacity *= 2;
    }
    let slots = le_words(items.iter().flat_map(|i| [-1, *i]).chain((count..capacity).flat_map(|_| [-1, 0])));
    let slots = place(cx, &slots)?;
    // The last index in use, below the slots' count: a list with empty slots at its end.
    let last = if cx.rng.random() < 0.95 { count - 1 } else { cx.rng.randrange(0, count.max(1)).min(count - 1) };
    // Its vtable, which nothing the turn calls reads.
    let vtable = cx.lay.place(cx.rng, 0x20, 0)?;
    Ok(le_words([vtable, slots, -1, 0, last, capacity]))
}

/// The dword at 0x10 of a citizens' list, its last index in use, as an int.
pub fn last_citizen(data: &[u8]) -> i64 {
    i32::from_le_bytes([data[0x10], data[0x11], data[0x12], data[0x13]]) as i64
}

/// The player `j`'s treasury, the sum of the two words, never negative in a game, and its key, the split
/// that player_set_treasury draws, as a game's; at `players` and at their named globals.
pub fn treasury(cx: &mut Cx, j: i64) {
    let gold = cx.rng.choice(&[0, 5, 100, 3000, 30000, 1000000]);
    let key = cx.rng.choice(&[0, 5, -30000, 0x3039, 1000000]);
    let key = if gold - key >= -17713 { key } else { gold };
    let base = cx.places["players"] + cq::PLAYER_SIZE * j;
    cx.st.write32(base + PHASE_GOLD_KEY, key);
    cx.st.write32(cx.places[PHASE_GOLD_KEY_NAMED] + cq::PLAYER_SIZE * j, key);
    cx.st.write32(base + PHASE_GOLD_REST, gold - key);
    cx.st.write32(cx.places[PHASE_GOLD_REST_NAMED] + cq::PLAYER_SIZE * j, gold - key);
}

/// Each city's citizens where a world gave it none and a test copies their removal (POPULATION_COPY: a razing, a
/// starvation, a draft, a bombardment's losses): a city has one at least (citizens()), its size their count.
fn population_world(ph: &mut Phase) -> civ3_gen::harness::GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::POPULATION_COPY) {
        return Ok(());
    }
    // The list's cities and the world's others (a city query's, whose slot the list can leave empty).
    let mut cities = civ3_gen_units::finds::list_items(cx, "city_list");
    if let Some(q) = cx.ctx.get::<CityQuery>() {
        let more: Vec<i64> = q.cities.iter().copied().filter(|c| !cities.contains(c)).collect();
        cities.extend(more);
    }
    for city in cities {
        let own = cx.lay.used().iter().any(|(lo, hi)| *lo <= city && city + cq::CITY_CITIZENS + 4 <= *hi);
        if !own || cx.st.contains_write(city + CITY_CITIZENS + 4) {
            continue;
        }
        let data = citizens(cx, 4, city)?;
        cx.st.write(city + CITY_CITIZENS, &data);
        if !cx.st.contains_write(city + cq::CITY_CITIZENS) {
            cx.st.write32(city + cq::CITY_CITIZENS, (last_citizen(&data) + 1).max(1));
        }
    }
    Ok(())
}

/// What a city's razing reads of each city that no world gave, where a test copies one (RAZE_COPY), as a game keeps
/// them: its culture level (1 to 6, a new city's 1 and the recompute's levels: city_founding.cpp, city_culture.cpp),
/// which the map view's refresh takes, and its turns of unhappiness from the draft and from rushing and its
/// propaganda's, which the nearest city of its owner takes where the owner razes it (city_raze.cpp's raze): few, none
/// mostly, within the city's own placement; and the units on the cities' tiles their owners'.
fn raze_world(ph: &mut Phase) -> civ3_gen::harness::GenResult {
    const CITY_CULTURE_LEVEL: i64 = 0x5C;
    const CITY_DRAFT_UNHAPPY: i64 = 0x70;
    const CITY_PROPAGANDA_UNHAPPY: i64 = 0x1C0;
    const CITY_RUSH_UNHAPPY: i64 = 0x1C4;
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::RAZE_COPY) {
        return Ok(());
    }
    // The list's cities, the city query's that the list leaves out (a city its test razes: city_spawn_unit_if_done's
    // own, whose last citizen a unit takes), and the one that the stub of the nearest city's search gives
    // (find_nearest_city's).
    let mut cities = civ3_gen_units::finds::list_items(cx, "city_list");
    if let Some(q) = cx.ctx.get::<cq::CityQuery>() {
        cities.extend(q.cities.iter().copied().filter(|c| !cities.contains(c)).collect::<Vec<_>>());
    }
    cities.extend(cx.st.read_word32(civ3_gen_stubs::marks::city_turn::NEAREST_CITY).filter(|c| *c != 0));
    for city in cities {
        // Each field the city's own placement holds: a world's city can be placed shorter than a whole one, and the
        // bytes past it are other objects'.
        let holds = |cx: &mut Cx, at: i64| cx.lay.used().iter().any(|(lo, hi)| *lo <= city && city + at + 4 <= *hi);
        if holds(cx, CITY_CULTURE_LEVEL) {
            unset32(cx, city + CITY_CULTURE_LEVEL, &mut |r| r.choice(&[1, 1, 2, 3, 4, 6]));
        }
        for at in [CITY_DRAFT_UNHAPPY, CITY_PROPAGANDA_UNHAPPY, CITY_RUSH_UNHAPPY] {
            if holds(cx, at) {
                unset32(cx, city + at, &mut |r| r.choice(&[0, 0, 0, 1, 3]));
            }
        }
    }
    // The units on a listed city's tile its owner's: no unit moves onto a tile that another player's units or city
    // hold (unit_moves.cpp's can_move_to_adjacent_tile), and the razing ends the sea and air units there
    // (city_raze.cpp's despawn_sea_and_air_units), each loss of which can end its owner; but the moving unit's.
    let mover = cx.ctx.get::<uq::Query>().map(|q| q.unit);
    let places: Vec<(i64, i64, u8)> = civ3_gen_units::finds::list_items(cx, "city_list")
        .into_iter()
        .filter_map(|c| {
            let at: [u8; 4] = cx.st.read_written(c + cq::CITY_X, 4)?.try_into().ok()?;
            let owner = cx.st.read_written(c + cq::CITY_OWNER, 1)?[0];
            Some((i64::from(i16::from_le_bytes([at[0], at[1]])), i64::from(i16::from_le_bytes([at[2], at[3]])), owner))
        })
        .collect();
    for u in civ3_gen_units::finds::list_items(cx, "unit_list") {
        if Some(u) == mover {
            continue;
        }
        let (Some(x), Some(y)) = (cx.st.read_word32(u + uq::UNIT_X), cx.st.read_word32(u + uq::UNIT_Y)) else { continue };
        if let Some(&(_, _, owner)) = places.iter().find(|p| p.0 == x as i32 as i64 && p.1 == y as i32 as i64)
            && cx.st.read_word32(u + uq::UNIT_OWNER) != Some(i64::from(owner))
        {
            cx.st.write32(u + uq::UNIT_OWNER, i64::from(owner));
        }
    }
    Ok(())
}

/// What a city's founding reads that no world made, where a test copies one (FOUNDING_COPY): the time scale that its
/// founding date counts by (city_founding.cpp's set_up, date_set_turn: dates::timescale's, as a game's), and the
/// scenario's difficulties, by which an AI's first city gets its units (set_up's DIFF fields 0x4c to 0x58), the
/// install's values, where a world placed none; the other cities' flip grace; and the city list's room.
///
/// Its draws come from a generator seeded by the state, as improvement_world's, which leaves the world's own draws
/// as they were.
fn founding_city_world(ph: &mut Phase) -> civ3_gen::harness::GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::FOUNDING_COPY) {
        return Ok(());
    }
    let mut own = Random::from_bytes(&state_seed(cx));
    std::mem::swap(cx.rng, &mut own);
    let made = founding_city_parts(cx);
    std::mem::swap(cx.rng, &mut own);
    made
}

fn founding_city_parts(cx: &mut Cx) -> civ3_gen::harness::GenResult {
    const DIFF_START_UNITS: [i64; 4] = [0x4C, 0x50, 0x54, 0x58];
    // The city list's room for the new city, as the game's lists have it past their last (unit_queries' capacity and
    // spare_slots), where a world laid out its slots to the last alone: its slots copied into room of the game's size.
    if let Some(&list) = cx.places.get("city_list") {
        let slots = cx.st.read_word32(list + uq::LIST_SLOTS).filter(|s| *s != 0);
        let last = cx.st.read_word32(list + uq::LIST_LAST).map(|v| v as i32 as i64);
        let capacity = cx.st.read_word32(list + uq::LIST_CAPACITY).map(|v| v as i32 as i64);
        if let (Some(slots), Some(last)) = (slots, last)
            && (0..0x1000).contains(&last)
            && capacity.is_none_or(|n| n <= last + 1)
        {
            let used = last + 1;
            let mut bytes = Vec::with_capacity(8 * used as usize);
            for k in 0..used {
                for w in [0, 4] {
                    bytes.extend_from_slice(&(cx.st.read_word32(slots + 8 * k + w).unwrap_or(if w == 0 { M32 } else { 0 }) as i32).to_le_bytes());
                }
            }
            bytes.extend_from_slice(&uq::spare_slots(used));
            let at = place(cx, &bytes)?;
            cx.st.write32(list + uq::LIST_SLOTS, at);
            cx.st.write32(list + uq::LIST_CAPACITY, uq::capacity(used));
        }
    }
    if cx.places.get("game_setup_time_units").is_some_and(|a| !cx.st.contains_write(*a)) {
        civ3_gen_rules::dates::timescale(cx.rng, cx.st, cx.places, None);
    }
    if cx.places.get("scenario_difficulties").and_then(|a| cx.st.read_word32(*a)).is_none_or(|a| a == 0) {
        // As many as the scenario counts where a world gave the count, and as its players' difficulties need (each is
        // one of the records), at least the city worlds' four.
        let count_at = ranges::static_field(ranges::record(), "scenario", "difficulty_count");
        let counted = count_at.and_then(|a| cx.st.read_word32(a)).map_or(0, |v| v as i32 as i64);
        let players = cx.places["players"];
        let mut n = counted.max(DIFFS);
        for k in 0..32 {
            if let Some(d) = cx.st.read_word32(players + cq::PLAYER_SIZE * k + PLAYER_FIELD_DIFFICULTY.0) {
                n = n.max(d as i32 as i64 + 1);
            }
        }
        let n = n.clamp(1, 0x20);
        let mut values = Vec::new();
        for _ in 0..n {
            for off in DIFF_START_UNITS {
                values.push(real_biq::field_value(cx.rng, "DIFF", off as usize, 4, true, Some(0))?);
            }
        }
        let mut k = 0;
        let mut data = Sparse::new((DIFF_SIZE * n) as usize);
        for d in 0..n {
            for off in DIFF_START_UNITS {
                data.put_u32((DIFF_SIZE * d + off) as usize, values[k] & M32);
                k += 1;
            }
        }
        let at = place_sparse(cx, &data)?;
        uq::scenario_array(cx, "difficulties", at, n);
    }
    // The other cities' turns of grace from a flip, which the new city's grace is weighed against
    // (city_set_flip_grace, 0x004bce78): none mostly, else the turns that a new city or a capture gives, where its own
    // placement holds the field and no world gave it.
    const CITY_FLIP_GRACE: i64 = 0x58;
    let mut cities = civ3_gen_units::finds::list_items(cx, "city_list");
    if let Some(q) = cx.ctx.get::<CityQuery>() {
        let more: Vec<i64> = q.cities.iter().copied().filter(|c| !cities.contains(c)).collect();
        cities.extend(more);
    }
    for city in cities {
        let at = city + CITY_FLIP_GRACE;
        let own = cx.lay.used().iter().any(|(lo, hi)| *lo <= city && at + 4 <= *hi);
        if own && !cx.st.contains_write(at) {
            let v = cx.rng.choice(&[0, 0, 0, 5, 20]);
            cx.st.write32(at, v);
        }
    }
    Ok(())
}

/// What a building's addition or removal reads where a test copies one (IMPROVEMENT_COPY) and no world made it, as the
/// game's constructors make them (player.h's arrays at 0x15dc to 0x15fc, city.h's CityBuildings): each player's
/// counts of its buildings by BLDG record and of its spaceship's parts by part, which it adds to and takes from
/// (city_production.cpp's add_or_remove_improvement), small as a game's are, its hash of the buildings that cost it
/// no maintenance, none as its constructor leaves it (city_queries.cpp's improvement_maintenance), and its research,
/// which two free advances start from, a TECH record or none; and each city's entries of its buildings (their year,
/// civilization and culture), one by BLDG record, its maintenance and pollution, which it adds to and takes from,
/// its status, which its disorder's test reads (as a city's: city_queries' CITY_STATUSES), its improvements and its
/// citizens; of the cities listed, queried and given by a unit's founding's stub.
///
/// Its draws come from a generator seeded by the state (the game's random seed and players, the city list's slots),
/// which leaves the world's own draws, and so its other states, as they were.
fn improvement_world(ph: &mut Phase) -> civ3_gen::harness::GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::IMPROVEMENT_COPY) {
        return Ok(());
    }
    let mut own = Random::from_bytes(&state_seed(cx));
    std::mem::swap(cx.rng, &mut own);
    let made = improvement_parts(cx);
    std::mem::swap(cx.rng, &mut own);
    made
}

/// A seed of the state for a hook's own generator: the game's random seed and players, and the city list's slots.
fn state_seed(cx: &mut Cx) -> Vec<u8> {
    let game = cx.places["game"];
    let list = cx.places.get("city_list").copied();
    let mut seed = Vec::new();
    for at in [Some(game + 0x5C), Some(game + 0x68), list.map(|l| l + 4)].into_iter().flatten() {
        seed.extend(cx.st.read_word32(at).unwrap_or(-1).to_le_bytes());
    }
    seed
}

fn improvement_parts(cx: &mut Cx) -> civ3_gen::harness::GenResult {
    const PLAYER_BUILDING_COUNTS: i64 = 0x15DC;
    const PLAYER_SPACESHIP_PARTS: i64 = 0x15FC;
    const CITY_BUILDING_ENTRIES: i64 = 0xA8 + 0x1C;
    const CITY_BUILDING_COUNT: i64 = 0xA8 + 0x20;
    const BUILDING_ENTRY_SIZE: i64 = 0xC;
    const PLAYER_RESEARCH: i64 = 0xFC;
    const CITY_UPKEEP: i64 = 0x2C;
    const CITY_POLLUTION: i64 = 0x48;
    let count_of = |cx: &mut Cx, name: &str| cx.places.get(name).and_then(|a| cx.st.read_word32(*a)).map_or(0, |v| v as i32 as i64);
    let buildings = count_of(cx, "scenario_building_count").clamp(0, 0x100);
    let parts = count_of(cx, "scenario_spaceship_part_count").clamp(0, 0x40);
    // An array where its pointer holds none of its own placement.
    let placed = |cx: &Cx, at: Option<i64>, n: i64| {
        at.filter(|a| *a != 0).is_some_and(|a| cx.lay.used().iter().any(|(lo, hi)| *lo <= a && a + n <= *hi))
    };
    let players = cx.places["players"];
    let techs = count_of(cx, "scenario_tech_count");
    let hash_vtable = match cx.guests.get("hash_key_index") {
        Some(g) => {
            let entry = g.entry();
            let words: Vec<i64> = (0..7).map(|k| if k == 6 { entry } else { cx.rng.getrandbits(32) }).collect();
            Some(place(cx, &le_words(words))?)
        }
        None => None,
    };
    for k in 0..32 {
        let base = players + cq::PLAYER_SIZE * k;
        if let Some(vtable) = hash_vtable
            && !cx.st.contains_write(base + cq::PLAYER_HASH)
        {
            let data = cq::hash_table(cx, cq::Table::Absent, buildings, vtable)?;
            cx.st.write(base + cq::PLAYER_HASH, &data);
        }
        let research = base + PLAYER_RESEARCH;
        if !cx.st.contains_write(research) {
            let v = if techs > 0 && cx.rng.random() < 0.8 { cx.rng.randrange_to(techs) } else { M32 };
            cx.st.write32(research, v);
        }
        for (off, n, population) in [(PLAYER_BUILDING_COUNTS, buildings, &[0, 0, 0, 1, 2][..]), (PLAYER_SPACESHIP_PARTS, parts, &[0, 0, 1][..])] {
            let at = cx.st.read_word32(base + off);
            if n == 0 || placed(cx, at, 2 * n) {
                continue;
            }
            let bytes = choice_bytes(cx.rng, 2, population, n as usize);
            let a = place(cx, &bytes)?;
            cx.st.write32(base + off, a);
        }
    }
    if buildings == 0 {
        return Ok(());
    }
    // The BLDG records' fields it reads (city_production.cpp:715-830), a real scenario's where its own placement
    // holds a field that no world gave (the wonders' counts read its government, player_count_wonders_with_flag); a
    // building's buildings, government, techs and spaceship part one of the scenario's or none (-1), as the editor offers
    // them.
    const BUILDING_FIELDS: [i64; 16] = [0x84, 0x88, 0x8C, 0x90, 0x94, 0x98, 0xAC, 0xCC, 0xD4, 0xD8, 0xDC, 0xE0, 0xEC, 0xF0, 0xF4, 0xF8];
    const BUILDINGS_OF_BUILDING: [i64; 4] = [0x84, 0x88, 0x8C, 0x90];
    const TECHS_OF_BUILDING: [i64; 2] = [0xDC, 0xE0];
    const BUILDING_GOVERNMENT: i64 = 0xD4;
    const BUILDING_PART: i64 = 0xD8;
    let governments = count_of(cx, "scenario_government_count").max(0);
    if let Some(records) = cx.places.get("scenario_buildings").and_then(|g| cx.st.read_word32(*g)).filter(|a| *a != 0) {
        for b in 0..buildings {
            let base = records + cq::BUILDING_SIZE * b;
            for off in BUILDING_FIELDS {
                let at = base + off;
                let own = cx.lay.used().iter().any(|(lo, hi)| *lo <= records && at + 4 <= *hi);
                if !own {
                    continue;
                }
                if (0..4).all(|k| !cx.st.contains_write(at + k)) {
                    let v = real_biq::field_value(cx.rng, "BLDG", off as usize, 4, true, Some(0))?;
                    cx.st.write32(at, v);
                }
                let n = match off {
                    _ if BUILDINGS_OF_BUILDING.contains(&off) => buildings,
                    _ if TECHS_OF_BUILDING.contains(&off) => techs,
                    BUILDING_GOVERNMENT => governments,
                    BUILDING_PART => parts,
                    _ => continue,
                };
                if cx.st.read_word32(at).is_some_and(|v| !(-1..n).contains(&(v as i32 as i64))) {
                    cx.st.write32(at, M32);
                }
            }
        }
    }
    // The game's city of each wonder by BLDG record (game.h's, 0x4f8), which a building's addition sets and the
    // wonders' tests read (game_set_wonder_city, game_wonder_city): none mostly, else one of the list's cities, where a
    // world gave none.
    const GAME_WONDER_CITIES: i64 = 0x4F8;
    let game = cx.places["game"];
    if cx.st.read_word32(game + GAME_WONDER_CITIES).is_none_or(|a| a == 0) {
        let ids: Vec<i64> = civ3_gen_units::finds::list_items(cx, "city_list").into_iter().filter_map(|c| cx.st.read_word32(c + cq::CITY_ID)).collect();
        let mut words = Vec::new();
        for _ in 0..buildings {
            words.push(if ids.is_empty() || cx.rng.random() < 0.8 { M32 } else { cx.rng.choice(&ids) });
        }
        let a = place(cx, &le_words(words))?;
        cx.st.write32(game + GAME_WONDER_CITIES, a);
    }
    let mut cities = civ3_gen_units::finds::list_items(cx, "city_list");
    if let Some(q) = cx.ctx.get::<CityQuery>() {
        let more: Vec<i64> = q.cities.iter().copied().filter(|c| !cities.contains(c)).collect();
        cities.extend(more);
    }
    // And the city that a unit's founding's stub gives (unit_found_city's, marks::unit_move::HUT_CITY).
    if let Some(made) = cx.st.read_word32(civ3_gen_stubs::marks::unit_move::HUT_CITY).filter(|c| *c != 0 && !cities.contains(c)) {
        cities.push(made);
    }
    for city in cities {
        let own = cx.lay.used().iter().any(|(lo, hi)| *lo <= city && city + CITY_BUILDING_COUNT + 4 <= *hi);
        if !own {
            continue;
        }
        // Its improvements and their copy (city.h's bitmaps of 32 bytes), as a city's (city_queries' city_object):
        // half the buildings.
        if (0..32).all(|k| !cx.st.contains_write(city + cq::CITY_IMPROVEMENTS + k)) {
            let mut bits = vec![0u8; 32];
            for b in 0..buildings.min(256) {
                if cx.rng.random() < 0.5 {
                    bits[(b >> 3) as usize] |= 1 << (b & 7);
                }
            }
            cx.st.write(city + cq::CITY_IMPROVEMENTS, &bits);
            cx.st.write(city + cq::CITY_IMPROVEMENTS_TOO, &bits);
        }
        // Its citizens, whose count of those of another nation the happiness takes (0x004adbf4), as population_world's.
        if !cx.st.contains_write(city + CITY_CITIZENS + 4) {
            let data = citizens(cx, 4, city)?;
            cx.st.write(city + CITY_CITIZENS, &data);
            if !cx.st.contains_write(city + cq::CITY_CITIZENS) {
                cx.st.write32(city + cq::CITY_CITIZENS, (last_citizen(&data) + 1).max(1));
            }
        }
        for (off, values) in [(CITY_UPKEEP, &[0, 0, 1, 3, 10][..]), (CITY_POLLUTION, &[0, 0, 0, 1, 2][..]), (cq::CITY_STATUS, &cq::CITY_STATUSES[..])] {
            if !cx.st.contains_write(city + off) {
                let v = cx.rng.choice(values);
                cx.st.write32(city + off, v);
            }
        }
        let at = cx.st.read_word32(city + CITY_BUILDING_ENTRIES);
        if placed(cx, at, BUILDING_ENTRY_SIZE * buildings) {
            continue;
        }
        let owner = cx.st.read_written(city + cq::CITY_OWNER, 1).map_or(0, |b| i64::from(b[0]));
        let mut words = Vec::new();
        for _ in 0..buildings {
            let year = cx.rng.choice(&[0, 0, -3000, 1, 1500]);
            words.extend([year, owner, cx.rng.choice(&[0, 0, 1, 10])]);
        }
        let a = place(cx, &le_words(words))?;
        cx.st.write32(city + CITY_BUILDING_ENTRIES, a);
        cx.st.write32(city + CITY_BUILDING_COUNT, buildings);
    }
    Ok(())
}

/// What a building's loss reads where a test copies one (DESTROY_COPY) and no world made it: its owner's treasury, which
/// a sale for want of gold adds to (city_raze.cpp's destroy_building), every player's as treasury() gives them, its
/// city's order and the buildings' maintenance.
fn destroy_world(ph: &mut Phase) -> civ3_gen::harness::GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::DESTROY_COPY) {
        return Ok(());
    }
    // And each city's order, which a sale's shields add to (city_set_shields): an improvement or a unit type of the
    // scenario's, where its own placement holds it.
    const CITY_ORDER: i64 = 0x4C;
    let count_of = |cx: &mut Cx, name: &str| cx.places.get(name).and_then(|a| cx.st.read_word32(*a)).map_or(0, |v| v as i32 as i64);
    let (buildings, types) = (count_of(cx, "scenario_building_count"), count_of(cx, "scenario_unit_type_count"));
    for city in civ3_gen_units::finds::list_items(cx, "city_list") {
        let own = cx.lay.used().iter().any(|(lo, hi)| *lo <= city && city + CITY_ORDER + 8 <= *hi);
        if !own || cx.st.contains_write(city + CITY_ORDER) || cx.st.contains_write(city + CITY_ORDER + 4) {
            continue;
        }
        let kinds: Vec<(i64, i64)> = [(1, buildings), (2, types)].into_iter().filter(|k| k.1 > 0).collect();
        if kinds.is_empty() {
            continue;
        }
        let (kind, n) = cx.rng.choice(&kinds);
        let id = cx.rng.randrange_to(n);
        cx.st.write(city + CITY_ORDER, &le_words([id, kind]));
    }
    // The BLDG records' maintenance, a real scenario's, which the sale for want of gold asks of each building
    // (city_improvement_maintenance).
    const BUILDING_MAINTENANCE: i64 = 0xAC;
    if let Some(records) = cx.places.get("scenario_buildings").and_then(|g| cx.st.read_word32(*g)).filter(|a| *a != 0) {
        for b in 0..buildings.min(0x100) {
            let at = records + cq::BUILDING_SIZE * b + BUILDING_MAINTENANCE;
            let own = cx.lay.used().iter().any(|(lo, hi)| *lo <= records && at + 4 <= *hi);
            if own && !cx.st.contains_write(at) {
                let v = real_biq::field_value(cx.rng, "BLDG", BUILDING_MAINTENANCE as usize, 4, true, Some(1))?;
                cx.st.write32(at, v);
            }
        }
    }
    let Some(&players) = cx.places.get("players") else { return Ok(()) };
    for j in 0..32 {
        let base = players + cq::PLAYER_SIZE * j;
        if cx.st.contains_write(base + PHASE_GOLD_KEY) || cx.st.contains_write(base + PHASE_GOLD_REST) {
            continue;
        }
        let gold = cx.rng.choice(&[0, 5, 100, 3000, 30000, 1000000]);
        let key = cx.rng.choice(&[0, 5, -30000, 0x3039, 1000000]);
        let key = if gold - key >= -17713 { key } else { gold };
        for (off, named, v) in [(PHASE_GOLD_KEY, PHASE_GOLD_KEY_NAMED, key), (PHASE_GOLD_REST, PHASE_GOLD_REST_NAMED, gold - key)] {
            cx.st.write32(base + off, v);
            if let Some(&g) = cx.places.get(named) {
                cx.st.write32(g + cq::PLAYER_SIZE * j, v);
            }
        }
    }
    Ok(())
}

/// The DIFF records' citizens a unit quells, which the reader takes from the file unchecked
/// (civ3/game/biq/difficulty.cpp's read) and the quelling multiplies by the units there
/// (civ3/game/city_upkeep.cpp): the install's scenarios' 1, and others a scenario may give.
fn quelled(cx: &mut Cx, diffs: i64) {
    for d in 0..DIFFS {
        let at = diffs + DIFF_SIZE * d + DIFF_QUELLED;
        let v = cx.rng.choice(&[1, 1, 0, 2, 3, -1, 100]);
        cx.st.write32(at, v);
        if v != 1 {
            ranges::reached(cx.st, Where::Address(at), Placed("difficulty-quelled"), 4);
        }
    }
}

/// What a citizen asked whether it still resists reads (citizen_update_resistance): its nation, the player of
/// its race, which every citizen has (a citizen takes its city's owner's race, citizen_init, or its new owner's
/// on assimilation, citizen_assimilate), so the players to the game's last play the civilizations, and
/// race_player's stub searches them as the game does (marks::map_scenario::RACE_SEARCH_AT); its former owner,
/// which every resisting citizen has (only update_resistance sets the status, 0x004abe90's call of
/// citizen_set_resisting, and only for a citizen of another owner; citizen_set_owner clears it with the owner,
/// 0x004abe10; nothing else calls it); the wars, the CULT records (conquests.biq's, as a game of the default
/// rules has them), with `totals` each player's culture, and the governments' resistance modifiers toward each
/// other (GOVT's relations, as many as the governments).
fn resistance_world(cx: &mut Cx, city: i64, totals: bool) -> R<()> {
    use civ3_gen_stubs::marks::map_scenario::{RACE_ID, RACE_SEARCH_AT, RACE_SEARCH_MARK};
    const GOV_RELATIONS: i64 = 0x19C;
    const PLAYER_CULTURE_TOTAL: i64 = cq::PLAYER_CULTURE + 0x20;
    let (civs, n) = (turn(cx.ctx).civ, turn(cx.ctx).civ_count.max(2));
    if cx.ctx.get::<UnitRules>().is_none() {
        for k in 0..n {
            cx.st.write32(civs + CIV_SIZE * k + RACE_ID, k);
        }
    }
    cx.st.write32(cx.places["game"] + 0x144, cq::PLAYERS - 1);
    for k in 0..32 {
        cq::set_player(cx, k, (0x20, "players_race"), k % n);
    }
    cx.st.write32(RACE_SEARCH_AT, RACE_SEARCH_MARK);
    let races = n.min(cq::PLAYERS);
    let slots = read32(cx.st, city + CITY_CITIZENS + 4);
    let last = read32(cx.st, city + CITY_CITIZENS + 0x10) as i32 as i64;
    for i in 0..=last {
        let item = cx.st.read_word32(slots + 8 * i + 4).unwrap_or(0);
        if item == 0 {
            continue;
        }
        let z = item - CITIZEN_ITEM;
        cx.st.write32(z + 0x140, cx.rng.randrange(1, races));
        if cx.st.read_written(z + 0x20, 1).is_some_and(|b| b[0] != 0) {
            cx.st.write32(z + 0x144, cx.rng.randrange(1, races));
            cx.st.write32(z + 0x148, cx.rng.randrange_to(100));
        }
    }
    // The city in the list, as a game's cities are, where its citizens find it (citizen_assimilate's and
    // update_resistance's owner of a citizen, 0x004ac188, 0x004abed7).
    let list = cx.places["city_list"];
    let (list_slots, cid) = (read32(cx.st, list + 4), read32(cx.st, city + cq::CITY_ID));
    if list_slots != 0 && cid <= read32(cx.st, list + 0x10) {
        cx.st.write(list_slots + 8 * cid, &le_words([-1, city + objects::ID_LIST_ITEM]));
    }
    war_world(cx);
    let records: Vec<Vec<u8>> =
        real_biq::first_file_records("CULT").iter().map(|body| real_biq::memory("CULT", body)).collect();
    let bytes: Vec<u8> = records.iter().flatten().copied().collect();
    let a = place(cx, &bytes)?;
    uq::scenario_array(cx, "cultures", a, records.len() as i64);
    for k in 0..32 {
        if totals {
            let total = cx.rng.choice(&[0, 0, 5, 40, 100, 1000, 30000]);
            cx.st.write32(cx.places["players"] + cq::PLAYER_SIZE * k + PLAYER_CULTURE_TOTAL, total);
        }
    }
    let governments = read32(cx.st, cx.places["scenario_governments"]);
    for g in 0..GOVS {
        let relations: Vec<i64> = (0..GOVS).flat_map(|_| [0, 0, cx.rng.choice(&[-10, -5, 0, 0, 5])]).collect();
        let rows = place(cx, &le_words(relations))?;
        cx.st.write32(governments + GOV_SIZE * g + GOV_RELATIONS, rows);
    }
    Ok(())
}

/// A city's fields of the turn, at its address.
pub fn city_turn(cx: &mut Cx, a: i64, capital_edge: bool, most: i64, n: i64, types: i64) -> R<()> {
    let rng = &mut *cx.rng;
    let mut order = rng.choice(&[0, 1, 1, 2, 2]);
    // An improvement of the scenario's, which has one.
    if order == 1 && n == 0 {
        order = 2;
    }
    // Its governor's settings and status flags as real games' cities have them.
    let governor = rng.choice(&[0, 0, 0x10, 0x11, 0x15]);
    let food = rng.choice(&[0, 5, -1]);
    let order_id = rng.randrange_to((if order == 1 { n } else { types }).max(1));
    let rally_x = if rng.random() < 0.6 { M32 } else { rng.randrange_to(8) };
    let rally_y = if rng.random() < 0.6 { M32 } else { rng.randrange_to(8) };
    let extra_shields = rng.choice(&[0, 0, 3, 10]);
    let upkeep = rng.randrange(-1, 10);
    let status = rng.choice(&[0, 0, 1, 2, 3, 8, 10, 16, 18, 32, 33]);
    let draft = rng.choice(&[0, 0, 0, 1, 5]);
    let propaganda = rng.choice(&[0, 0, 1, 2]);
    let rush = rng.choice(&[0, 0, 0, 1, 9]);
    // Its founding's date, of a time scale of years, months or weeks (game.h's Date).
    let date_unit = rng.choice(&[0, 0, 1, 2]);
    let date_month = rng.randrange_to(12);
    let date_week = rng.randrange_to(52);
    let date_year = if capital_edge { rng.choice(&[0, -4000, -3000, 1, 1500]) } else { rng.randrange_step(-4000, 2000, 50) };
    for (off, v) in [
        (CITY_GOVERNOR, governor),
        (CITY_FOOD, food),
        (CITY_ORDER_TYPE, order),
        (CITY_ORDER_ID, order_id),
        (CITY_RALLY_X, rally_x),
        (CITY_RALLY_Y, rally_y),
        (CITY_EXTRA_SHIELDS, extra_shields),
        (CITY_UPKEEP, upkeep),
        (CITY_STATUS, status),
        (CITY_DRAFT_UNHAPPY_TURNS, draft),
        (CITY_PROPAGANDA_UNHAPPY, propaganda),
        (CITY_RUSH_UNHAPPY_TURNS, rush),
        (CITY_DATE_UNIT, date_unit),
        (CITY_DATE_MONTH, date_month),
        (CITY_DATE_WEEK, date_week),
        (CITY_DATE_YEAR, date_year),
    ] {
        cx.st.write32(a + off, v);
    }
    // Now and then an order of another kind, which only a save gives: its city record's first block, which
    // city_read (civ3/game/city.cpp) reads unchecked, holds the order. The production's switch reads a local
    // nothing set for it (docs/re/departures.md, "A city's order of no kind"), for every kind past 2 alike
    // (0x004b99ff), so 3 stands for them, which the known difference's exact bytes name.
    if cx.ctx.function == "city_do_production" && cx.rng.random() < 0.1 {
        cx.st.write32(a + CITY_ORDER_TYPE, 3);
        ranges::reached(cx.st, Where::Address(a + CITY_ORDER_TYPE), Placed("saved-order-kind"), 4);
    }
    // Its production queue, for the functions that work on it (the others' draws stay as they were): empty in
    // most games, orders of the world's up to the count, and past it the orders that it held before, or none.
    if QUEUE_READERS.contains(&cx.ctx.function.as_str()) {
        let queued = cx.rng.choice(&[0, 0, 0, 1, 2, 5, 8, 9]);
        let mut queue = Vec::with_capacity(9 * 8);
        for i in 0..9 {
            let kind = if i >= queued && cx.rng.random() < 0.5 { 0 } else if n == 0 { 2 } else { cx.rng.randrange(1, 3) };
            let id = match kind {
                0 => 0,
                1 => cx.rng.randrange_to(n),
                _ => cx.rng.randrange_to(types.max(1)),
            };
            queue.extend_from_slice(&le_words([id, kind]));
        }
        cx.st.write32(a + CITY_QUEUE_COUNT, queued);
        cx.st.write(a + CITY_QUEUE, &queue);
    }
    if propaganda != 0 {
        ranges::reached(cx.st, Where::Address(a + CITY_PROPAGANDA_UNHAPPY), Placed("propaganda-unhappy"), 4);
    }
    for k in 0..3 {
        let v = cx.rng.randrange_to(30);
        cx.st.write32(a + CITY_TILE_YIELDS + 4 * k, v);
    }
    let unhappiness: Vec<u8> = (0..9).map(|_| if cx.rng.random() < 0.8 { cx.rng.randrange_to(4) as u8 } else { cx.rng.randrange_to(256) as u8 }).collect();
    cx.st.write(a + CITY_UNHAPPINESS, &unhappiness);
    let data = citizens(cx, most, a)?;
    cx.st.write(a + CITY_CITIZENS, &data);
    // Its size, its citizens' count (a city has one at least), and its improvements' pollution, which their
    // few BLDG records' pollution sums (global warming draws a tenth of the cities' total times).
    cx.st.write32(a + cq::CITY_CITIZENS, (last_citizen(&data) + 1).max(1));
    let pollution = cx.rng.choice(&[0, 0, 1, 3, 7, 12]);
    cx.st.write32(a + CITY_POLLUTION, pollution);
    // A city that makes pollution meets its draw now and then, which is one in a hundred a point otherwise
    // (city_spawn_pollution).
    if cx.ctx.function == "city_spawn_pollution" && pollution != 0 && cx.rng.random() < 0.6 {
        cx.st.write32(cx.places["game"] + uq::GAME_RANDOM_STATE, uq::GAME_RANDOM_DRAWS_ZERO);
    }
    // Its buildings' entries: of one not built none (year 0, no player, no culture), else the year it was
    // built in, its builder and the culture it has earned; and its culture income and culture by player,
    // small as a game's.
    let mut entries = Vec::with_capacity(ENTRY_SIZE as usize * n.max(1) as usize);
    for _ in 0..n.max(1) {
        let built = cx.rng.random() < 0.5;
        let entry = if built {
            let year = cx.rng.randrange(-4000, 2000);
            let year = if year == 0 { 1 } else { year };
            let civ = cx.rng.randrange_to(cq::PLAYERS);
            [year, civ, cx.rng.choice(&[0, 1, 5, 40, 300])]
        } else {
            [0, -1, 0]
        };
        entries.extend_from_slice(&le_words(entry));
    }
    let at = place(cx, &entries)?;
    cx.st.write32(a + CITY_ENTRIES, at);
    // Some of the buildings draw tourists (wonder_flags' bit 17, the wonders' of the install's rules), for
    // the tourism's tests.
    if cx.ctx.function == "city_tourism" {
        let q = query(cx.ctx).clone();
        for b in 0..n {
            if cx.rng.random() < 0.6 {
                let at = q.buildings_at + cq::BUILDING_SIZE * b + cq::BUILDING_WONDER_FLAGS;
                let v = read32(cx.st, at) | 1 << 17;
                cx.st.write32(at, v);
            }
        }
    }
    cx.st.write32(a + CITY_ENTRIES + 4, n);
    let culture = choice_bytes(cx.rng, 4, &[0, 0, 1, 3, 12, 40], 33);
    cx.st.write(a + CITY_CULTURE_INCOME, &culture);
    Ok(())
}

/// A turn-city's world (the module's doc), and the city; with `shown`, the game's popup has the room of one
/// that is shown (a city's turn shows it), first, while the region has it in one piece.
pub fn make_world(cx: &mut Cx, edge: Option<usize>, shown: bool) -> R<i64> {
    let popup_at = cx.lay.place(cx.rng, if shown { POPUP_SHOWN } else { POPUP_SIZE }, 0)?;
    if cx.ctx.function == "city_compute_corrupted_yield" {
        cx.ctx.set(CitiesNeeded);
    }
    if UPKEEP_FUNCTIONS.contains(&cx.ctx.function.as_str()) {
        cx.ctx.set(cq::WholeCities);
    }
    let city = cq::make_world(cx, None, false)?;
    let q = query(cx.ctx).clone();
    let (n, goods) = (q.n, q.goods);
    let players = cx.places["players"];
    let mut t = Turn::default();
    // Every player's treasury, which a sale adds to, and whether it is mobilized: not, as in most games (a
    // world of the phase sets it).
    for k in 0..cq::PLAYERS {
        treasury(cx, k);
        let base = players + cq::PLAYER_SIZE * k;
        cx.st.write32(base + PLAYER_MOBILIZED, 0);
        // A completed wonder checks the other players' spies; an improvement can also replace the owner's
        // current research.
        let spies = choice_bytes(cx.rng, 1, &[0, 0, 1], 32);
        cx.st.write(base + PLAYER_SPY, &spies);
        cx.st.write32(base + PLAYER_RESEARCH, M32);
    }
    // Every player's count of its people lost toward each other (player.h's relations, kind 17), small as a
    // game's are, which a city's loss of a citizen adds to for the player of the citizen's race, any of the 32.
    for k in 0..32 {
        for o in 0..32 {
            let v = cx.rng.choice(&[0, 0, 0, 1, 3, 12]);
            cx.st.write32(players + cq::PLAYER_SIZE * k + PLAYER_RELATIONS + RELATION_SIZE * o + 4 * UNITS_LOST, v);
        }
    }
    let (kind, capital, zero) = match edge {
        Some(e) => TURN_WORLDS[e],
        None => {
            let kind = cx.rng.randrange_to(7);
            let capital = cx.rng.choice(&[Capital::Absent, Capital::City, Capital::Other]);
            (kind, capital, cx.rng.random() < 0.03)
        }
    };
    let owner = q.owner;
    let government = q.government;
    let govs = records(
        cx.rng,
        GOVS,
        GOV_SIZE,
        &mut [
            (GOV_CORRUPTION, &mut |rng, i| if i == government { kind } else { rng.randrange_to(7) }),
            (GOV_POLICE, &mut |rng, _| rng.choice(&[0, 0, 1, 2, 3])),
            (GOV_XENOPHOBIC, &mut |rng, _| rng.choice(&[0, 0, 1])),
        ],
    );
    t.governments = place_sparse(cx, &govs)?;
    uq::scenario_array(cx, "governments", t.governments, GOVS);
    // The AI also reads its transition flag and these tile and trade modifiers when comparing governments;
    // they are booleans in the editor.
    for i in 0..GOVS {
        let g = t.governments + GOV_SIZE * i;
        for field in [0x10, 0x1C, 0x20] {
            let v = cx.rng.randrange_to(2);
            cx.st.write32(g + field, v);
        }
    }
    // The drafts' and rushes' fields (city_hurry.cpp): how a government hurries (none, citizens or gold, the
    // editor's three) and the drafts a city of it may make, small as real games' are.
    if HURRY_READERS.contains(&cx.ctx.function.as_str()) {
        for i in 0..GOVS {
            let g = t.governments + GOV_SIZE * i;
            let hurrying = cx.rng.randrange_to(3);
            cx.st.write32(g + GOV_HURRYING, hurrying);
            let limit = cx.rng.choice(&[0, 1, 2]);
            cx.st.write32(g + GOV_DRAFT_LIMIT, limit);
        }
    }
    // The difficulties' optimal cities and corruption, and the world sizes' optimal cities, as the editor's
    // limits give them (data/limits.toml).
    let diffs = records(
        cx.rng,
        DIFFS,
        DIFF_SIZE,
        &mut [(DIFF_OPTIMAL, &mut |rng, _| rng.choice(&[50, 75, 100, 100])), (DIFF_CORRUPTION, &mut |rng, _| rng.choice(&[80, 100, 100, 125]))],
    );
    t.difficulties = place_sparse(cx, &diffs)?;
    uq::scenario_array(cx, "difficulties", t.difficulties, DIFFS);
    let sizes = records(cx.rng, WSIZES, WSIZE_SIZE, &mut [(WSIZE_OPTIMAL, &mut |rng, _| rng.choice(&[12, 16, 20, 32, 36]))]);
    t.world_sizes = place_sparse(cx, &sizes)?;
    uq::scenario_array(cx, "world_sizes", t.world_sizes, WSIZES);
    t.civ_has_trait = cx.guests["civ_has_trait"].entry();
    t.civ_free_tech = cx.guests.get("civ_free_tech").map_or(0, |g| g.entry());
    // Only the vtable of the one record is read: whether the civilization has a trait (slot 0) and its free
    // techs (slot 0x1c, which a player's start gives it, one of the scenario's techs or none: civ_free_tech),
    // where the world has them.
    let mut words = vec![t.civ_has_trait];
    words.extend((1..CIV_SLOTS).map(|_| cx.rng.getrandbits(32)));
    if t.civ_free_tech != 0 {
        words[(CIV_FREE_TECH / 4) as usize] = t.civ_free_tech;
    }
    let vtable = place(cx, &le_words(words))?;
    // The records (their vtable; the other fields the driver's fill), whole, as the AI's attitude and the
    // governments' values read fields of them: their culture groups too, of the CULT records' or none (-1),
    // and their leader genders and government preferences.
    let unit_rules = cx.ctx.get::<UnitRules>().is_some();
    if unit_rules {
        // A units' world's civilizations (unit_queries::rules), which its units' and players' races are of:
        // their vtables this one.
        t.civ = read32(cx.st, cx.places["scenario_civilizations"]);
        t.civ_count = uq::CIVS;
        for i in 0..uq::CIVS {
            cx.st.write32(t.civ + CIV_SIZE * i, vtable);
        }
    } else {
        t.civ = 0;
        t.civ_count = CIVS;
    }
    let production_races = cx.ctx.function == "city_spawn_unit_if_done";
    if production_races && !unit_rules {
        let recs: Vec<Vec<(i64, Vec<u8>)>> = (0..cq::PLAYERS)
            .map(|_| vec![(0, le_words([vtable])), (CIV_CULTURE_GROUP, vec![0; (CIV_SHUNNED + 8 - CIV_CULTURE_GROUP) as usize])])
            .collect();
        t.civ = uq::place_records(cx, &recs, CIV_SIZE, "")?;
        t.civ_count = cq::PLAYERS;
    }
    if t.civ == 0 {
        t.civ = cx.lay.place(cx.rng, CIV_SIZE * t.civ_count, 0)?;
    }
    if !unit_rules {
        for i in 0..t.civ_count {
            let at = t.civ + CIV_SIZE * i;
            cx.st.write32(at, vtable);
            let group = cx.rng.choice(&[0, 0, 1, 2, 3, 4, -1]);
            cx.st.write32(at + CIV_CULTURE_GROUP, group);
            cx.st.write32(at + CIV_LEADER_GENDER, 0);
            if production_races {
                cx.st.write32(at + 0x91C, i);
            }
            let shunned = cx.rng.choice(&[-1, 0, 1, 2]);
            let favourite = cx.rng.choice(&[-1, 0, 1, 3]);
            cx.st.write(at + CIV_SHUNNED, &le_words([shunned, favourite]));
            cx.st.parts.push(vec![at, at + 4, at]);
            cx.st.parts.push(vec![at + CIV_CULTURE_GROUP, at + CIV_SHUNNED + 8, at]);
        }
        uq::scenario_array(cx, "civilizations", t.civ, t.civ_count);
    }
    // The specialists (CTZN): their yields as real games' rules have them, and the tech each needs, mostly none.
    let ctzn = records(
        cx.rng,
        CTZNS,
        CTZN_SIZE,
        &mut [
            (CTZN_LUXURY, &mut |rng, _| rng.choice(&[0, 0, 1])),
            (CTZN_LUXURY + 4, &mut |rng, _| rng.choice(&[0, 0, 1])),
            (CTZN_LUXURY + 8, &mut |rng, _| rng.choice(&[0, 0, 1])),
            (CTZN_CORRUPTION, &mut |rng, _| rng.choice(&[0, 0, 1])),
            (CTZN_CONSTRUCTION, &mut |rng, _| rng.choice(&[0, 1, 2])),
            (CTZN_TECH, &mut |rng, _| if rng.random() < 0.7 { M32 } else { rng.randrange_to(cq::KNOWN - 4) }),
        ],
    );
    let at = place_sparse(cx, &ctzn)?;
    uq::scenario_array(cx, "citizens", at, CTZNS);
    let good = records(cx.rng, goods.max(1), GOOD_SIZE, &mut [(GOOD_TYPE, &mut |rng, _| rng.choice(&[0, 1, 1, 2]))]);
    t.goods_at = place_sparse(cx, &good)?;
    cx.st.write32(cx.places["scenario_goods"], t.goods_at);
    for (name, edge_value) in [("scenario_food_per_citizen", 2), ("scenario_draft_turn_penalty", 20), ("scenario_citizens_per_happy_face", 2), ("scenario_hurry_turn_penalty", 20)] {
        // The divisors are at least 1, as the game divides by them unchecked; the edge world has them at
        // their least.
        let v = if zero {
            1
        } else if edge.is_some() {
            edge_value
        } else {
            cx.rng.choice(&[1, 2, 3, 20])
        };
        cx.st.write32(cx.places[name], v);
    }
    // The RULE's shield cost in gold, which a building's sale divides its cost by (city_raze.cpp), 1 with the
    // other divisors.
    if let Some(&at) = cx.places.get("scenario_shield_cost_in_gold") {
        let v = if zero { 1 } else { cx.rng.choice(&[1, 2, 3, 4]) };
        cx.st.write32(at, v);
    }

    // The RULE's gold a rushed shield costs and shields a citizen gives (city_hurry.cpp), divisors at least 1
    // as the rules' reset leaves them.
    for name in ["scenario_shield_value_in_gold", "scenario_citizen_value_in_shields"] {
        if !HURRY_READERS.contains(&cx.ctx.function.as_str()) {
            break;
        }
        if let Some(&at) = cx.places.get(name) {
            let v = if zero { 1 } else { cx.rng.choice(&[1, 2, 4, 20]) };
            cx.st.write32(at, v);
        }
    }

    // The players' fields, at `players` and at their named globals; their arrays of words in one block.
    // The orders (an index, -1 for none), the weights and the spaceship's parts (a count, 0 or 1), as real
    // games' players have them.
    let width = 2 * n.max(q.types).max(4);
    let mut bytes = Vec::with_capacity((cq::PLAYERS * 5 * width) as usize);
    for _ in 0..cq::PLAYERS {
        for (_, _, population) in WORD_ARRAYS {
            for _ in 0..width / 2 {
                bytes.extend_from_slice(&cx.rng.choice(population).to_le_bytes()[..2]);
            }
        }
    }
    let block = place(cx, &bytes)?;
    // The spaceship's parts (RULE's count), as many as the arrays hold.
    cx.st.write32(cx.places["scenario_spaceship_part_count"], width / 2);
    for k in 0..cq::PLAYERS {
        let race = if production_races { k } else { cx.rng.randrange(1, CIVS) };
        let difficulty = cx.rng.randrange_to(DIFFS);
        let luxury = cx.rng.randrange_to(11);
        let science = cx.rng.randrange_to(11);
        let city_count = cx.rng.randrange_to(20);
        let counts = choice_bytes(cx.rng, 2, &[0, 0, 1, 2], n.max(1) as usize);
        let counts = place(cx, &counts)?;
        let ids = uq::city_ids(cx.rng, n);
        let ids = place(cx, &ids)?;
        let base = players + cq::PLAYER_SIZE * k;
        for ((off, named), v) in [
            (PLAYER_FIELD_RACE, race),
            (PLAYER_FIELD_DIFFICULTY, difficulty),
            (PLAYER_FIELD_LUXURY_RATE, luxury),
            (PLAYER_FIELD_SCIENCE_RATE, science),
            (PLAYER_FIELD_CITY_COUNT, city_count),
            (PLAYER_FIELD_BUILDING_COUNTS, counts),
            (PLAYER_FIELD_SMALL_WONDER_CITIES, ids),
        ] {
            cx.st.write32(base + off, v);
            if !named.is_empty() {
                cx.st.write32(cx.places[named] + cq::PLAYER_SIZE * k, v);
            }
        }
        for (i, (off, named, _)) in WORD_ARRAYS.into_iter().enumerate() {
            let v = block + width * (WORD_ARRAYS.len() as i64 * k + i as i64);
            cx.st.write32(base + off, v);
            cx.st.write32(cx.places[named] + cq::PLAYER_SIZE * k, v);
        }
    }
    // Each player's counts by other player of the 19 kinds (player.h's relations), small as a game's are: a city that
    // its new unit's population empties counts every other player's loss of it (spawn_unit_if_done, kind 16 toward
    // its owner).
    if SPAWNERS.contains(&cx.ctx.function.as_str())
        && let Some(&g) = cx.places.get("players_relations")
    {
        for k in 0..32 {
            let counts = choice_bytes(cx.rng, 4, &[0, 0, 0, 1, 3], 19 * 32);
            cx.st.write(g + cq::PLAYER_SIZE * k, &counts);
        }
    }
    let game = cx.places["game"];
    let humans = cx.rng.getrandbits(32) & cx.rng.getrandbits(32) & !1;
    cx.st.write32(game + GAME_HUMANS, humans);
    // The setup's rules (game.h's flags, 19 bits): its victory conditions among them, which a wonder's and a
    // palace's completion asks.
    let any = cx.rng.getrandbits(19);
    let flags = cx.rng.choice(&[0, 0x2000, 0x4000, 0x20000, 0x24000, any]);
    cx.st.write32(game + GAME_FLAGS, flags);
    // The game's difficulty, one of the DIFF records.
    let difficulty = cx.rng.randrange_to(DIFFS);
    cx.st.write32(game + GAME_DIFFICULTY, difficulty);
    // Its random generator's state (game.h's Random, an LCG's), which the turn's draws step: any dword but 0
    // in a game.
    let state = cx.rng.randrange(1, 1 << 32);
    cx.st.write32(game + GAME_RANDOM_STATE, state);

    // The owner's capital, as the edge states say.
    if edge.is_some() {
        let other = (0..q.cities.len() as i64).find(|i| *i != q.own).unwrap_or(-1);
        let cap = match capital {
            Capital::Absent => -1,
            Capital::City => q.own,
            Capital::Other => other,
        };
        cx.st.write32(cx.places["players_capital"] + cq::PLAYER_SIZE * owner, cap);
        cx.st.write32(players + cq::PLAYER_SIZE * owner + 0x2C, cap);
    }
    // The cities' vtable, whose methods the production calls are callbacks.
    let mut words: Vec<i64> = (0..CITY_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    for (slot, guest) in CITY_METHODS {
        words[(slot / 4) as usize] = cx.guests[guest].entry();
    }
    // The upkeep calls an AI city's sales of replaced buildings and its management (City::sell_replaced_slot, ai_manage), in
    // its callers' tests too (the production phase's).
    if UPKEEP_FUNCTIONS.contains(&cx.ctx.function.as_str()) || cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::UPKEEP_COPY) {
        for slot in [0x14, 0x18] {
            words[slot / 4] = cx.guests["thiscall0"].entry();
        }
    }
    // The specialists' functions ask for the tile the city gives up first (City::worst_worked_tile_slot).
    if SPECIALIST_FUNCTIONS.contains(&cx.ctx.function.as_str()) {
        words[0x34 / 4] = cx.guests["city_worst_worked_tile_slot"].entry();
    }
    t.city_vtable = place(cx, &le_words(words))?;
    for (i, a) in q.cities.iter().enumerate() {
        cx.st.write32(*a, t.city_vtable);
        // The default four citizens never exceed even a scenario's small metropolis limit. Pollution needs
        // cities that have grown past it.
        let most = if cx.ctx.unit_kinds.contains("metropolis-city") { 20 } else { CITIZENS };
        city_turn(cx, *a, edge.is_some(), if i as i64 == q.own { most } else { 1 }, n, q.types)?;
    }
    // The unit that the stub of a player's new unit gives (SPAWNED_UNIT), of a type of the world, and the
    // game's popup (POPUP_FORM): their vtables' slots that the production calls are callbacks. A new unit that goes
    // to its city's rally point is rebased there (city_production.cpp's spawn_unit_if_done, unit_rebase's move),
    // which reads it as far as the game's units reach, as a spawn makes them (world::unit_init); so do its despawn and
    // move where a test has them (a disbanding's, unit_life.cpp's despawn: its flag's captive race and type; a unit
    // added to an army moves, unit_life.cpp's load_into_army, unit_move.cpp's move: its byte at 0x38D).
    let rebases = SPAWNERS.contains(&cx.ctx.function.as_str());
    let full = rebases
        || [civ3_gen_stubs::marks::unit_move::DESPAWN_COPY, civ3_gen_stubs::marks::unit_move::MOVE_COPY].iter().any(|k| cx.guests.contains_key(*k));
    let mut unit = Sparse::new(if full { uq::FULL_UNIT_SIZE } else { UNIT_SIZE } as usize);
    if full {
        world::unit_init(&mut unit);
        unit.put(0x38D, &[0]);
        // Its place, its city's, as a unit has one, which its despawn asks (unit_life.cpp's despawn).
        unit.put_u32(uq::UNIT_X as usize, q.x);
        unit.put_u32(uq::UNIT_Y as usize, q.y);
    }
    let mut words: Vec<i64> = (0..UNIT_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    words[(UNIT_TAKE_TURN / 4) as usize] = cx.guests["thiscall0"].entry();
    let at = place(cx, &le_words(words))?;
    unit.put_u32(0, at);
    unit.put_u32(4, 0);
    let unit_type = cx.rng.randrange_to(q.types);
    unit.put_u32(UNIT_TYPE as usize, unit_type);
    // Its id and its name, empty as init leaves it, which a disbanding's message tells. A new unit that moves takes
    // the unit list's next id (id_list::insert), none of the world's units': the units it carries are those whose
    // container it is (unit_move.cpp's move).
    let id = cx.rng.randrange_to(0x200);
    let id = match cx.places.get("unit_list").and_then(|l| cx.st.read_word32(l + LIST_LAST)) {
        Some(last) if rebases => last + 1,
        _ => id,
    };
    unit.put_u32(UNIT_ID as usize, id);
    unit.put(UNIT_NAME as usize, &[0]);
    let at = place_sparse(cx, &unit)?;
    cx.st.write32(SPAWNED_UNIT, at);
    let mut popup = Sparse::new((if shown { POPUP_SHOWN } else { POPUP_SIZE }) as usize);
    let mut words: Vec<i64> = (0..POPUP_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    words[(POPUP_TEXT / 4) as usize] = cx.guests["thiscall6"].entry();
    t.popup_vtable = place(cx, &le_words(words))?;
    popup.put_u32(0, t.popup_vtable);
    cx.st.write_sparse(popup_at, &popup);
    cx.st.write32(POPUP_FORM, popup_at);
    let m = cx.ctx.world_map.clone().expect("a city-world needs a map-world for its map");
    let mut listed = q.listed.clone();
    listed.push(-1);
    for tile in m.pool.iter().chain([&m.dummy]) {
        // The area of the city's own, or of another city the list has, or of none.
        let area = if cx.rng.random() < 0.6 { q.own } else { cx.rng.choice(&listed) };
        cx.st.write_le(tile + TILE_CITY_AREA, area, 2);
    }
    if production_races {
        // Population-cost units first take their owner's nationals, then those of other players still in the
        // game. One shared race and a zero players-less-one field made that second pass empty.
        cx.st.write32(game + cq::GAME_PLAYER_BITS, (1 << cq::PLAYERS) - 1);
        players_less_one(cx);
        for k in 0..cq::PLAYERS {
            for other in 0..cq::PLAYERS {
                cx.st.write32(players + cq::PLAYER_SIZE * k + PLAYER_RELATIONS + RELATION_SIZE * other + 16 * 4, 0);
            }
        }
        if cx.rng.random() < 0.7 {
            // A completed expensive unit, as a city can accumulate while production is waiting on its
            // population to grow. The cost stub's maximum is 2000 (answers, player_unit_cost).
            cx.st.write32(city + cq::CITY_SHIELDS, 2000);
        }
    }
    if cx.ctx.function == "city_compute_corrupted_yield" {
        corruption_cities(cx, t.world_sizes);
    }
    // The TECH records' flags, of which a sale asks for 0x40: a few records, last, as the data region has no
    // room for the cities' world's count of them, which is the count then (none where even those find no room).
    if let Some(&records_at) = cx.places.get("scenario_techs") {
        let mut techs = cx.rng.choice(&[0, 1, 2, 2]);
        let mut flags = Sparse::new((TECH_SIZE * techs.max(1)) as usize);
        // The draft asks for a tech of flag 0x10 (Conscription's in the install's scenarios).
        let drafts = matches!(cx.ctx.function.as_str(), "city_can_draft" | "city_draft");
        for i in 0..techs {
            let v = if drafts { cx.rng.choice(&[0, 0x10, 0x10, 0x11]) } else { cx.rng.choice(&[0, 0, 1, 0x40, 0x41]) };
            flags.put_u32((TECH_SIZE * i + TECH_FLAGS) as usize, v);
        }
        match place_sparse(cx, &flags) {
            Ok(a) => {
                t.tech_records = a;
                cx.st.write32(records_at, a);
            }
            Err(GenError::NoRoom(_)) => techs = 0,
            Err(e) => return Err(e),
        }
        t.tech_records_count = techs;
        cx.st.write32(cx.places["scenario_tech_count"], techs);
        let choices: Vec<i64> = std::iter::once(-1).chain(0..techs).collect();
        for k in 0..cq::PLAYERS {
            let v = cx.rng.choice(&choices);
            cx.st.write32(players + cq::PLAYER_SIZE * k + PLAYER_RESEARCH, v);
        }
    }
    cx.ctx.set(t);
    Ok(city)
}

/// An owner's nearby cities, including equal-distance founding ties.
fn corruption_cities(cx: &mut Cx, world_sizes: i64) {
    let m = cx.ctx.world_map.clone().expect("a world's map");
    let mut q = query(cx.ctx).clone();
    let (owner, own) = (q.owner, q.own);
    let mut listed = q.listed.clone();
    listed.sort_unstable();
    let capital = if cx.rng.random() < 0.2 {
        own
    } else {
        let others: Vec<i64> = listed.iter().copied().filter(|i| *i != own).collect();
        cx.rng.choice(&others)
    };
    let (x, y) = (m.width / 2 & !1, m.height / 2 & !1);
    let mut order = vec![capital];
    if capital != own {
        order.push(own);
    }
    order.extend(listed.iter().copied().filter(|i| *i != capital && *i != own));
    const OFFSETS: [(i64, i64); 6] = [(0, 0), (2, 0), (-2, 0), (0, 2), (0, -2), (2, 2)];
    let year = -4000 + 50 * cx.rng.randrange(2, 80);
    let date_unit = cx.rng.choice(&[0, 0, 1, 2]);
    for i in &listed {
        cx.st.write(q.city_tiles[*i as usize] + 0x1A, b"\xff\xff");
    }
    let mut position = (0, 0);
    for (i, (dx, dy)) in order.iter().zip(OFFSETS) {
        let a = q.cities[*i as usize];
        if *i == own {
            position = (x + dx, y + dy);
        }
        q.city_owners[*i as usize] = owner;
        cx.st.write(a + cq::CITY_OWNER, &[owner as u8]);
        let mut place = (x + dx).to_le_bytes()[..2].to_vec();
        place.extend_from_slice(&(y + dy).to_le_bytes()[..2]);
        cx.st.write(a + cq::CITY_X, &place);
        let tile = uq::tile_of(&m, x + dx, y + dy);
        q.city_tiles[*i as usize] = tile;
        cx.st.write_le(tile + 0x1A, *i, 2);
        cx.st.write(tile + 0x21, &[owner as u8]);
        let month = cx.rng.randrange_to(12);
        let week = cx.rng.randrange_to(52);
        let founded = year + if *i == own { 0 } else { cx.rng.choice(&[-50, 0, 50]) };
        cx.st.write(a + CITY_DATE_UNIT, &le_words([date_unit, month, week, founded]));
    }
    q.owners = vec![owner];
    (q.x, q.y) = position;
    let count = listed.len() as i64;
    cx.ctx.set(q);
    for k in 0..cq::PLAYERS {
        cq::set_player(cx, k, cq::PLAYER_CAPITAL, if k == owner { capital } else { -1 });
    }
    cx.st.write32(cx.places["players_city_count"] + cq::PLAYER_SIZE * owner, count);
    cx.st.write32(cx.places["players"] + cq::PLAYER_SIZE * owner + PLAYER_FIELD_CITY_COUNT.0, count);
    // The WSIZ reader accepts the scenario's optimal-city value directly. A small positive setting reaches
    // the rank penalty with this world.
    for i in 0..WSIZES {
        let at = world_sizes + WSIZE_SIZE * i + WSIZE_OPTIMAL;
        let v = cx.rng.choice(&[1, 2, 3]);
        cx.st.write32(at, v);
        ranges::reached(cx.st, Where::Address(at), Placed("world-size-optimal-cities"), 4);
    }
}

/// The players' capitals as the game keeps them, whichever of the world's parts chose them: one of the
/// player's own cities that the city list has, or none (-1); a player whose capital is another's has its
/// first city instead, or none.
fn capitals(cx: &mut Cx) {
    let q = query(cx.ctx).clone();
    let mut listed = q.listed.clone();
    listed.sort_unstable();
    for k in 0..cq::PLAYERS {
        let cap = read32(cx.st, cx.places["players"] + cq::PLAYER_SIZE * k + cq::PLAYER_CAPITAL.0);
        if cap == M32 || listed.contains(&cap) && q.city_owners[cap as usize] == k {
            continue;
        }
        let own = listed.iter().copied().find(|c| q.city_owners[*c as usize] == k).unwrap_or(-1);
        cq::set_player(cx, k, cq::PLAYER_CAPITAL, own);
    }
}

/// A PlayerHash's vtable of the game's methods (HASH_COPIED, at HASH_SLOTS), which the tests that have
/// one copy: a new one's allocation, its growth and shrinking, its fullness and a key's first bucket.
fn hash_vtable(cx: &mut Cx) -> R<i64> {
    let mut words = vec![0i64; 7];
    for (slot, name) in HASH_SLOTS.iter().zip(HASH_COPIED) {
        words[(*slot / 4) as usize] = cx.guests[&format!("copy:{name}")].entry();
    }
    place(cx, &le_words(words))
}

/// What a player's rules of building read beyond a phase's world (player_builds.cpp), once: the PRTO
/// records' costs, civilizations that may build them, techs and base types (a strategy of another
/// sometimes, as the scenarios' AI strategies are); the RULE's cities per army and unit of a battle; the
/// player's flags of the small wonders that need them, its armies and its mobilization; and its cities'
/// queues, of improvements and units of the world as the city screen sets them.
fn builds_world(cx: &mut Cx, id: i64) -> R<()> {
    if cx.ctx.get::<BuildsWorld>().is_some() {
        return Ok(());
    }
    cx.ctx.set(BuildsWorld);
    let q = query(cx.ctx).clone();
    let techs = read32(cx.st, cx.places["scenario_tech_count"]);
    if q.types_at != 0 {
        for i in 0..q.types {
            let at = q.types_at + cq::TYPE_SIZE * i;
            cx.st.write32(at + TYPE_SHIELD_COST, cx.rng.choice(&[10, 20, 30, 60, 120]));
            cx.st.write32(at + TYPE_REQUIRED_TECH, if cx.rng.random() < 0.5 || techs == 0 { M32 } else { cx.rng.randrange_to(techs) });
            let civs: i64 = if cx.rng.random() < 0.7 { 0xFFFF_FFFE } else { cx.rng.getrandbits(32) };
            cx.st.write32(at + TYPE_AVAILABLE_TO, civs);
            cx.st.write32(at + TYPE_BASE_TYPE, if cx.rng.random() < 0.8 || i == 0 { M32 } else { cx.rng.randrange_to(i) });
            // Now and then one of no strength, as the Settlers and the Workers: a best unit's score of none.
            let none = cx.rng.random() < 0.2;
            for (off, values) in TYPE_STRENGTHS {
                let v = if none { 0 } else { cx.rng.choice(values) };
                cx.st.write32(at + off, v);
            }
            cx.st.write32(at + TYPE_MOVEMENT, cx.rng.choice(&[1, 1, 2, 3]));
            // A leader, an army and a unit that needs a wonder (abilities 0x1d, 0x12 and 0x10) now and then.
            let more: i64 = [0x1D, 0x12, 0x10].into_iter().filter(|_| cx.rng.random() < 0.25).map(|b| 1 << b).sum();
            let v = read32(cx.st, at + cq::TYPE_ABILITIES) | more;
            cx.st.write32(at + cq::TYPE_ABILITIES, v);
        }
    }
    // The buildings' flags that the rules test beyond the queries' (wonder flags 0x100 and 0x2000, small
    // wonder flags 0x10, 0x20, 0x400 and 0x800), now and then, and the game's flags of the space race and
    // of flag 0x2000's buildings.
    for b in 0..q.n {
        let at = q.buildings_at + cq::BUILDING_SIZE * b;
        let wonder: i64 = [0x100, 0x2000].into_iter().filter(|_| cx.rng.random() < 0.2).sum();
        let v = read32(cx.st, at + cq::BUILDING_WONDER_FLAGS) | wonder;
        cx.st.write32(at + cq::BUILDING_WONDER_FLAGS, v);
        let small: i64 = [0x10, 0x20, 0x400, 0x800].into_iter().filter(|_| cx.rng.random() < 0.15).sum();
        let v = read32(cx.st, at + cq::BUILDING_SMALL_WONDER_FLAGS) | small;
        cx.st.write32(at + cq::BUILDING_SMALL_WONDER_FLAGS, v);
    }
    let game = cx.places["game"];
    let flags = read32(cx.st, game + GAME_FLAGS) & !6 | cx.rng.choice(&[0, 2, 4, 6]);
    cx.st.write32(game + GAME_FLAGS, flags);
    let scenario = cx.places["scenario"];
    cx.st.write32(scenario + RULES_CITIES_PER_ARMY, cx.rng.choice(&[1, 4, 4, 10]));
    cx.st.write32(scenario + RULES_BATTLE_UNIT, if q.types == 0 { M32 } else { cx.rng.randrange_to(q.types) });
    let player = cx.places["players"] + cq::PLAYER_SIZE * id;
    cx.st.write32(player + PLAYER_FLAGS, cx.rng.choice(&[0, 1, 0x100, 0x101]));
    cx.st.write(player + PLAYER_ARMIES, &(cx.rng.choice(&[0, 0, 1, 3]) as u16).to_le_bytes());
    cx.st.write32(player + PLAYER_MOBILIZED, cx.rng.choice(&[0, 0, 1]));
    // Its embassies and spies with each other player, which its capital's tile is shown to.
    for off in [PLAYER_EMBASSY_AT, PLAYER_SPY_AT] {
        let bytes = choice_bytes(cx.rng, 1, &[0, 0, 1], 32);
        cx.st.write(player + off, &bytes);
    }
    for city in &q.cities {
        let n = cx.rng.choice(&[0, 0, 1, 2, 3]);
        let mut queue = Vec::new();
        for _ in 0..n {
            let (kind, of) = if cx.rng.random() < 0.7 { (1, q.n) } else { (2, q.types) };
            queue.extend([cx.rng.randrange_to(of.max(1)), kind]);
        }
        cx.st.write32(city + CITY_QUEUE_COUNT, n);
        cx.st.write(city + CITY_QUEUE, &le_words(queue));
    }
    Ok(())
}

fn phase_id(ctx: &Ctx, base: &str) -> i64 {
    ctx.phase_id.unwrap_or_else(|| panic!("a {base} argument needs a phase-player before it"))
}

/// A value of one of KINDS, with the edge'th case in edge states.
pub fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    let v = kind_value(cx, k.base, edge)?;
    if FIRST.contains(&k.base) && k.base.starts_with("phase-") && cx.ctx.get::<SpyWorld>().is_none() {
        capitals(cx);
    }
    Ok(v)
}

fn int(v: i64) -> R<Val> {
    Ok(Val::Int(v))
}

/// A dword where no world wrote one.
fn unset32(cx: &mut Cx, at: i64, v: &mut dyn FnMut(&mut Random) -> i64) {
    if !cx.st.contains_write(at) {
        let v = v(cx.rng);
        cx.st.write32(at, v);
    }
}

/// What the upkeep reads of a phase world where its callers' tests run it (UPKEEP_COPY: the production phase's), and
/// the world left unset, as upkeep_world has it: each city's cultural level, disease and its kind, animation and the
/// plague's infection; each player's difficulty, culture, flags of the popups it has seen, era and small wonders announced; the terrains'
/// names, disease flags and strength; the difficulties' food cost factors and the citizens a unit quells; and the
/// governments' assimilation, the players' governments and their custom leaders' texts.
fn phase_upkeep(cx: &mut Cx) -> R<()> {
    const CITY_CULTURE_LEVEL: i64 = 0x5C;
    const CITY_DISEASED: i64 = 0x68;
    const CITY_DISEASE_KIND: i64 = 0xD8;
    const CITY_ANIMATION_ID: i64 = 0xA4;
    const CITY_ANIMATES: i64 = 0x3BC + 0x111;
    const CITY_PLAGUED: i64 = 0x388 + 0x28;
    const PLAYER_FLAGS: i64 = 0x40;
    const PLAYER_ERA: i64 = 0xF4;
    const PLAYER_SMALL_WONDERS_ANNOUNCED: i64 = 0x15EC;
    const TERR_NAME: i64 = 0xC;
    const TERR_FLAGS: i64 = 0xE8;
    for city in civ3_gen_units::finds::list_items(cx, "city_list") {
        // Only what the city's own placement holds: a world's city can be placed shorter than a whole one, and the
        // bytes past it are other objects'.
        let end = cx.lay.used().iter().find(|(lo, hi)| *lo <= city && city < *hi).map_or(city, |s| s.1);
        if city + CITY_ANIMATES >= end {
            continue;
        }
        unset32(cx, city + CITY_CULTURE_LEVEL, &mut |r| r.choice(&[1, 1, 2, 3, 4, 6]));
        for (at, v) in [(CITY_DISEASED, 0.3), (CITY_ANIMATES, 0.5), (CITY_PLAGUED, 0.2)] {
            if !cx.st.contains_write(city + at) {
                let b = (cx.rng.random() < v) as u8;
                cx.st.write(city + at, &[b]);
            }
        }
        unset32(cx, city + CITY_DISEASE_KIND, &mut |r| r.choice(&[0, 0, 1, 2, 3]));
        unset32(cx, city + CITY_ANIMATION_ID, &mut |r| r.choice(&[0, 0, 1, 2, 0xB]));
    }
    // And each player's difficulty, a DIFF record's, which a city's quelling reads of its owner's, and its culture's
    // total, which a citizen's assimilation compares of its owner's and its nation's.
    for k in 0..32 {
        let (difficulty, named) = PLAYER_FIELD_DIFFICULTY;
        let fields = [(difficulty, named, 0, (0..DIFFS).collect::<Vec<_>>()), (0x181C, "players_culture", 0x20, vec![0, 3, 100, 1000])];
        for (field, named, within, values) in fields {
            let at = cx.places["players"] + cq::PLAYER_SIZE * k + field + within;
            if !cx.st.contains_write(at) {
                let v = cx.rng.choice(&values);
                cx.st.write32(at, v);
                if let Some(&g) = cx.places.get(named) {
                    cx.st.write32(g + cq::PLAYER_SIZE * k + within, v);
                }
            }
        }
    }
    let n = cx.places.get("scenario_building_count").and_then(|a| cx.st.read_word32(*a)).map_or(1, |v| (v as i32 as i64).max(1));
    for k in 0..cq::PLAYERS {
        let base = cx.places["players"] + cq::PLAYER_SIZE * k;
        unset32(cx, base + PLAYER_FLAGS, &mut |r| r.choice(&[0, 8, 0x10, 0x18]));
        unset32(cx, base + PLAYER_ERA, &mut |r| r.randrange_to(4));
        if cx.st.read_word32(base + PLAYER_SMALL_WONDERS_ANNOUNCED).is_none_or(|a| a == 0) {
            let announced: Vec<u8> = (0..n).map(|_| (cx.rng.random() < 0.3) as u8).collect();
            let at = place(cx, &announced)?;
            cx.st.write32(base + PLAYER_SMALL_WONDERS_ANNOUNCED, at);
        }
    }
    // The terrains: a world's records, or the records whole where it placed none, as upkeep_world places them.
    if cx.places.get("scenario_terrains").and_then(|g| cx.st.read_word32(*g)).is_none_or(|a| a == 0) {
        let at = cx.lay.place(cx.rng, uq::TERR_SIZE * uq::TERRAINS, 0)?;
        for k in 0..uq::TERRAINS {
            cx.st.write32(at + uq::TERR_SIZE * k + uq::TERR_IMPASSABLE - 2, 0);
        }
        uq::scenario_array(cx, "terrains", at, uq::TERRAINS);
    }
    if let Some(terrains) = cx.places.get("scenario_terrains").and_then(|g| cx.st.read_word32(*g)).filter(|a| *a != 0) {
        for k in 0..uq::TERRAINS {
            let at = terrains + uq::TERR_SIZE * k;
            if !cx.st.contains_write(at + TERR_NAME) {
                cx.st.write(at + TERR_NAME, format!("Terrain {k}\0").as_bytes());
            }
            unset32(cx, at + TERR_FLAGS, &mut |r| {
                let causes = matches!(k, 4 | 8 | 9) || r.random() < 0.1;
                let cured = causes && r.random() < 0.5;
                (causes as i64) << 2 | (cured as i64) << 3 | r.randrange_to(2)
            });
            unset32(cx, at + TERR_FLAGS + 4, &mut |r| r.choice(&[0, 20, 50, 50, 80, 100]));
        }
    }
    let diffs = read32(cx.st, cx.places["scenario_difficulties"]);
    for d in 0..DIFFS {
        unset32(cx, diffs + DIFF_SIZE * d + DIFF_COST_FACTOR, &mut |r| r.choice(&[4, 6, 8, 10, 12]));
    }
    if (0..DIFFS).any(|d| !cx.st.contains_write(diffs + DIFF_SIZE * d + DIFF_QUELLED)) {
        quelled(cx, diffs);
    }
    // The governments' assimilation, a real scenario's, which a citizen's assimilation draws under; and each player's
    // government, one of them, and its custom leader's name and title, none as its constructor leaves them (the image's
    // zeros), which the reports' leader titles read.
    const GOV_ASSIMILATION: i64 = 0x1A4;
    const PLAYER_LEADER_NAME: i64 = 0x10FC;
    const PLAYER_LEADER_TITLE: i64 = 0x111C;
    if let Some(governments) = cx.places.get("scenario_governments").and_then(|g| cx.st.read_word32(*g)).filter(|a| *a != 0) {
        for g in 0..GOVS {
            let at = governments + GOV_SIZE * g + GOV_ASSIMILATION;
            if !cx.st.contains_write(at) {
                let v = real_biq::field_value(cx.rng, "GOVT", GOV_ASSIMILATION as usize, 4, true, Some(0))?;
                cx.st.write32(at, v);
            }
        }
    }
    // Of the scenario's governments where a world gave their count (none where it gave none).
    let govs = cx.places.get("scenario_government_count").and_then(|a| cx.st.read_word32(*a)).map_or(GOVS, |v| v as i32 as i64);
    for k in 0..32 {
        let base = cx.places["players"] + cq::PLAYER_SIZE * k;
        let (field, named) = cq::PLAYER_GOVERNMENT;
        if govs > 0 && !cx.st.contains_write(base + field) {
            let v = cx.rng.randrange_to(govs);
            cx.st.write32(base + field, v);
            if let Some(&g) = cx.places.get(named) {
                cx.st.write32(g + cq::PLAYER_SIZE * k, v);
            }
        }
        for at in [PLAYER_LEADER_NAME, PLAYER_LEADER_TITLE] {
            if !cx.st.contains_write(base + at) {
                cx.st.write(base + at, &[0]);
            }
        }
    }
    Ok(())
}

/// What the upkeep reads of a turn-city's world beyond the turn's: the city's cultural level (1 to 6), its disease
/// and the disease's kind, its animation (none, disorder's, fireworks' or the plague's, animated or not) and
/// the plague's infection; each player's flags of the popups it has seen (disease 0x10, borders 8), its era and
/// its small wonders announced; and the difficulties' food cost factors.
fn upkeep_world(cx: &mut Cx, city: i64) -> R<()> {
    const CITY_CULTURE_LEVEL: i64 = 0x5C;
    const CITY_DISEASED: i64 = 0x68;
    const CITY_DISEASE_KIND: i64 = 0xD8;
    const CITY_ANIMATION_ID: i64 = 0xA4;
    const CITY_ANIMATES: i64 = 0x3BC + 0x111;
    const CITY_PLAGUED: i64 = 0x388 + 0x28;
    const PLAYER_FLAGS: i64 = 0x40;
    const PLAYER_ERA: i64 = 0xF4;
    const PLAYER_SMALL_WONDERS_ANNOUNCED: i64 = 0x15EC;
    let n = query(cx.ctx).n.max(1);
    cx.st.write32(city + CITY_CULTURE_LEVEL, cx.rng.choice(&[1, 1, 2, 3, 4, 6]));
    cx.st.write(city + CITY_DISEASED, &[(cx.rng.random() < 0.3) as u8]);
    cx.st.write32(city + CITY_DISEASE_KIND, cx.rng.choice(&[0, 0, 1, 2, 3]));
    cx.st.write32(city + CITY_ANIMATION_ID, cx.rng.choice(&[0, 0, 1, 2, 0xB]));
    cx.st.write(city + CITY_ANIMATES, &[cx.rng.randrange_to(2) as u8]);
    cx.st.write(city + CITY_PLAGUED, &[(cx.rng.random() < 0.2) as u8]);
    for k in 0..cq::PLAYERS {
        let base = cx.places["players"] + cq::PLAYER_SIZE * k;
        cx.st.write32(base + PLAYER_FLAGS, cx.rng.choice(&[0, 8, 0x10, 0x18]));
        cx.st.write32(base + PLAYER_ERA, cx.rng.randrange_to(4));
        let announced: Vec<u8> = (0..n).map(|_| (cx.rng.random() < 0.3) as u8).collect();
        let at = place(cx, &announced)?;
        cx.st.write32(base + PLAYER_SMALL_WONDERS_ANNOUNCED, at);
    }
    // The terrains whole, as the disease reads them: each one's name, whether it causes disease (flood
    // plain's, jungle's and marsh's in the rules, now and then others') and whether the cure spares its
    // cities, and the disease's strength (the editor's 0 to 100); the impassability the world gave them kept.
    const TERR_NAME: usize = 0xC;
    const TERR_FLAGS: usize = 0xE8;
    let old = cx.st.read_word32(cx.places["scenario_terrains"]).unwrap_or(0);
    let mut terrains = civ3_gen::state::Sparse::new((uq::TERR_SIZE * uq::TERRAINS) as usize);
    for k in 0..uq::TERRAINS as usize {
        let at = uq::TERR_SIZE as usize * k;
        let impassable = if old != 0 { cx.st.read_word32(old + at as i64 + uq::TERR_IMPASSABLE - 2).unwrap_or(0) } else { 0 };
        terrains.put(at + uq::TERR_IMPASSABLE as usize - 2, &le_words([impassable]));
        terrains.put(at + TERR_NAME, format!("Terrain {k}\0").as_bytes());
        let causes = matches!(k, 4 | 8 | 9) || cx.rng.random() < 0.1;
        let cured = causes && cx.rng.random() < 0.5;
        let flags = (causes as i64) << 2 | (cured as i64) << 3 | cx.rng.randrange_to(2);
        // Its flags (0xe8) and the disease's strength after them (0xec).
        terrains.put(at + TERR_FLAGS, &le_words([flags, cx.rng.choice(&[0, 20, 50, 50, 80, 100])]));
    }
    let at = place_sparse(cx, &terrains)?;
    uq::scenario_array(cx, "terrains", at, uq::TERRAINS);
    let diffs = read32(cx.st, cx.places["scenario_difficulties"]);
    for d in 0..DIFFS {
        cx.st.write32(diffs + DIFF_SIZE * d + DIFF_COST_FACTOR, cx.rng.choice(&[4, 6, 8, 10, 12]));
    }
    let q = query(cx.ctx).clone();
    let building = |b: i64| q.buildings_at + cq::BUILDING_SIZE * b;
    if cx.ctx.function == "city_meltdown" {
        // A city in disorder, now and then, with buildings that melt down (Building::melts_down, a nuclear
        // plant's), and the game's next draw now and then 0, under the one in ten that melts one down.
        if cx.rng.random() < 0.7 {
            let status = read32(cx.st, city + CITY_STATUS) | 1;
            cx.st.write32(city + CITY_STATUS, status);
        }
        for b in 0..q.n {
            if cx.rng.random() < 0.4 {
                let flags = read32(cx.st, building(b) + cq::BUILDING_FLAGS) | 1 << 16;
                cx.st.write32(building(b) + cq::BUILDING_FLAGS, flags);
            }
        }
        if cx.rng.random() < 0.5 {
            cx.st.write32(cx.places["game"] + uq::GAME_RANDOM_STATE, uq::GAME_RANDOM_DRAWS_ZERO);
        }
    }
    if cx.ctx.function == "city_disorder" {
        // The rule's chance that disorder destroys a building (the RULE's 0x7c, a per cent the reader clamps
        // to 0..100), and the game's next draw now and then 0, under it.
        cx.st.write32(cx.places["scenario_cities_per_army"] + 4, cx.rng.choice(&[0, 20, 50, 100]));
        if cx.rng.random() < 0.5 {
            cx.st.write32(cx.places["game"] + uq::GAME_RANDOM_STATE, uq::GAME_RANDOM_DRAWS_ZERO);
        }
    }
    if cx.ctx.function == "city_grow" {
        // Granaries (Building::doubles_city_growth) now and then; a small wonder of the city's that grows its
        // owner's cities (wonder_flags' bit 9, the player's small_wonder_cities holding the city); and a city
        // that starves now and then: its store nearly empty, its surplus below none.
        for b in 0..q.n {
            if cx.rng.random() < 0.3 {
                let flags = read32(cx.st, building(b) + cq::BUILDING_FLAGS) | 1 << 9;
                cx.st.write32(building(b) + cq::BUILDING_FLAGS, flags);
            }
        }
        if q.n > 0 && cx.rng.random() < 0.7 {
            let b = cx.rng.randrange_to(q.n);
            let kinds = read32(cx.st, building(b) + cq::BUILDING_CHARACTERISTICS) & !4 | 8;
            cx.st.write32(building(b) + cq::BUILDING_CHARACTERISTICS, kinds);
            let wonders = read32(cx.st, building(b) + cq::BUILDING_WONDER_FLAGS) | 1 << 9;
            cx.st.write32(building(b) + cq::BUILDING_WONDER_FLAGS, wonders);
            let owner = cx.st.read_written(city + cq::CITY_OWNER, 1).map_or(0, |v| v[0] as i64);
            let cities = read32(cx.st, cx.places["players"] + cq::PLAYER_SIZE * owner + cq::PLAYER_SMALL_WONDER_CITIES.0);
            let id = read32(cx.st, city + cq::CITY_ID);
            cx.st.write32(cities + 4 * b, id);
        }
        if cx.rng.random() < 0.4 {
            cx.st.write32(city + CITY_FOOD, cx.rng.choice(&[0, 1]));
            cx.st.write32(city + cq::CITY_YIELDS + 4 * 3, cx.rng.choice(&[-1, -3]));
        }
    }
    if cx.ctx.function == "city_do_upkeep" {
        // The whole turn: a culture flip's grace still running (a new city's 10 turns, city_culture_flip counts
        // it down and returns; its own world tests the flip), and the DIFF records' citizens a unit quells
        // (city_quell_resistance's).
        const CITY_FLIP_GRACE: i64 = 0x58;
        cx.st.write32(city + CITY_FLIP_GRACE, cx.rng.randrange(1, 11));
        quelled(cx, diffs);
        // What its citizens' assimilation weighs (citizen_assimilate): each player's culture total, the same for
        // all (as at a game's start), so that none converts here and the game's random draws stay the turn's
        // (citizen_assimilate's own tests convert them), and the governments' chance (GOVT's 0x1a4, a per
        // cent); and the players' leaders with their custom title and name, as a person sets them, for the
        // celebration's message (player_leader_title; its own tests ask the civilization's).
        const PLAYER_CULTURE_TOTAL: i64 = cq::PLAYER_CULTURE + 0x20;
        const PLAYER_CUSTOM_NAME: i64 = 0x10FC;
        const PLAYER_CUSTOM_TITLE: i64 = 0x111C;
        const PLAYER_CUSTOM_GENDER: i64 = 0x11AC;
        const GOV_ASSIMILATION: i64 = 0x1A4;
        // Its citizens of no former owner, as a city never taken has them, which assimilation leaves.
        const CITY_CITIZEN_SLOTS: i64 = CITY_CITIZENS + 4;
        let slots = read32(cx.st, city + CITY_CITIZEN_SLOTS);
        let last = read32(cx.st, city + CITY_CITIZEN_SLOTS + 0xC) as i32 as i64;
        for i in 0..=last {
            let item = cx.st.read_word32(slots + 8 * i + 4).unwrap_or(0);
            if item != 0 {
                cx.st.write32(item - CITIZEN_ITEM + 0x148, M32);
            }
        }
        let culture = cx.rng.choice(&[0, 10, 1000]);
        for k in 0..32 {
            let base = cx.places["players"] + cq::PLAYER_SIZE * k;
            cx.st.write32(base + PLAYER_CULTURE_TOTAL, culture);
            cx.st.write(base + PLAYER_CUSTOM_NAME, b"Abraham\0");
            cx.st.write(base + PLAYER_CUSTOM_TITLE, b"Chief\0");
            cx.st.write32(base + PLAYER_CUSTOM_GENDER, cx.rng.randrange_to(2));
        }
        let governments = read32(cx.st, cx.places["scenario_governments"]);
        for g in 0..GOVS {
            cx.st.write32(governments + GOV_SIZE * g + GOV_ASSIMILATION, cx.rng.choice(&[1, 5, 10]));
        }
        // Its quelling of resistance asks the resisting citizens again (city_quell_resistance).
        if cx.ctx.function == "city_do_upkeep" {
            resistance_world(cx, city, false)?;
        }
    }
    Ok(())
}

/// The city list's cities (the id-slots' objects) each with its citizens' list, as every city has one: a
/// polluted tile's worker in the city whose area it is stops working it (tile_set_flags,
/// city_stop_working_tile).
fn listed_citizens(p: &mut Phase) -> R<()> {
    let cx = &mut *p.cx;
    let list = cx.places["city_list"];
    let slots = read32(cx.st, list + 4);
    let last = read32(cx.st, list + 0x10).min(objects::ID_SLOTS - 1);
    for i in 0..=last {
        let item = read32(cx.st, slots + 8 * i + 4);
        if item != 0 {
            let city = item - objects::ID_LIST_ITEM;
            let bytes = citizens(cx, 4, city)?;
            cx.st.write(city + CITY_CITIZENS, &bytes);
        }
    }
    Ok(())
}

/// The game's map, with a vtable of the tile lookups (copies of the game's), a resource's site check and the
/// terrain's fixes (callbacks), and its counts of each resource. The tiles' shuffle of a resource's return is a
/// block from operator new that the game never checks (map_resource_runs_out), so no allocation fails.
fn resource_map(cx: &mut Cx) -> R<()> {
    cx.ctx.allocations_hold = true;
    let mut words: Vec<i64> = (0..MAP_VTABLE_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    words[(MAP_TILE_XY / 4) as usize] = cx.guests["copy:map_tile_xy"].entry();
    words[(MAP_TILE_UNCHECKED / 4) as usize] = cx.guests["copy:map_tile_unchecked"].entry();
    words[(MAP_RESOURCE_SITE / 4) as usize] = cx.guests["thiscall4"].entry();
    words[(MAP_FIX_TERRAIN / 4) as usize] = cx.guests["thiscall0"].entry();
    let vtable = place(cx, &le_words(words))?;
    set_map_word(cx.ctx, 0, vtable);
    let counts = choice_bytes(cx.rng, 4, &[0, 1, 2, 5], query(cx.ctx).goods.max(1) as usize);
    let counts = place(cx, &counts)?;
    set_map_word(cx.ctx, MAP_RESOURCE_COUNTS / 4, counts);
    Ok(())
}

/// The three worlds of a phase-reviewer's and those over it share this block: its units are `n` in all.
fn reviewer_block(cx: &mut Cx, player: i64) -> R<(i64, i64)> {
    let n = cx.rng.randrange(1, 4);
    let block = cx.lay.place(cx.rng, reviewer_size(n), 0)?;
    let k = phase_id(cx.ctx, "reviewer");
    reviewer_world(cx, k, player, block, n)?;
    Ok((block, n))
}

/// A player's two espionage objects whole, as the player's constructor makes them: the vtable, whose slot 0x14
/// (whether it can act) a callback answers, the owner and the kind (1 the diplomat's, 2 the spy's).
fn espionage_objects(cx: &mut Cx, player: i64, id: i64) -> R<()> {
    let mut slots = vec![0i64; 6];
    slots[5] = cx.guests["thiscall0"].entry();
    let vtable = place(cx, &le_words(slots))?;
    for i in 0..2 {
        let at = player + PLAYER_ESPIONAGE + ESPIONAGE_SIZE * i;
        cx.st.write32(at, vtable);
        cx.st.write32(at + 0x1C, id);
        cx.st.write32(at + 0x28, i + 1);
    }
    Ok(())
}

/// The barbarians' tribes' names, which name a camp's barbarians: the barbarians' civilization's city names
/// (city_capture.cpp's tribe_name), one for each of the game's tribes (Game's unknown_070, 0x4C bytes, which
/// place_camp_units indexes by a camp's tribe).
fn tribe_names(cx: &mut Cx) -> R<()> {
    const TRIBES: i64 = 0x4C;
    let names: Vec<u8> = (0..TRIBES).flat_map(|i| civ3_gen_units::ljust(format!("Tribe {i}").as_bytes(), 24)).collect();
    let at = place(cx, &names)?;
    let civs = read32(cx.st, cx.places["scenario_civilizations"]);
    cx.st.write32(civs + 0x14, at);
    Ok(())
}

/// The kinds' values, before the capitals are settled.
fn kind_value(cx: &mut Cx, base: &'static str, edge: Option<usize>) -> R<Val> {
    match base {
        "turn-faces" => {
            // The happiness's count of faces that its caller adds to, which recompute_happiness clears before
            // it asks.
            int(place(cx, &[0; 4])?)
        }
        // The turn city's world without the city as an argument, for a function of its tiles that
        // takes their city's owner (map_draw_tile_yields): the world made, then its owner.
        "turn-city-owner" => {
            make_world(cx, edge, true)?;
            kind_value(cx, "turn-owner", None)
        }
        "turn-city" | "metropolis-city" => {
            let city = make_world(cx, edge, true)?;
            if cx.ctx.function == "city_wealth_income" {
                wealth(cx, city);
            }
            if UPKEEP_FUNCTIONS.contains(&cx.ctx.function.as_str()) {
                upkeep_world(cx, city)?;
            }
            if cx.ctx.function == "city_start_working_tile" && cx.rng.random() < 0.7 {
                idle_worker(cx, city);
            }
            // The steps of its happiness read the wars and their weariness, which their caller's tests run too.
            if matches!(cx.ctx.function.as_str(),
                "city_add_war_happiness" | "city_add_war_weariness" | "city_add_nationality_unhappiness" | "city_recompute_happiness") {
                war_world(cx);
            }
            if matches!(cx.ctx.function.as_str(), "city_unit_experience" | "city_produce_units") {
                unit_buildings(cx, city)?;
            }
            if matches!(cx.ctx.function.as_str(), "city_base_destruct" | "city_base_delete" | "city_destruct" | "city_delete") {
                citizen_items_deletable(cx, city)?;
            }
            if cx.ctx.function == "city_espionage_menu" {
                // The box's three icons that city_draw_hud_icon drew: none, the spy's, the capital's or the
                // embassy's, each with its place.
                for k in 0..3 {
                    let kind = cx.rng.choice(&[-1, 0, 0, 1, 2, 2]);
                    let (x, y) = (cx.rng.randrange_to(1000), cx.rng.randrange_to(700));
                    cx.st.write(city + 0xF4 + 0xC * k, &le_words(vec![kind, x, y]));
                }
            }
            if cx.ctx.function == "city_hud_icon_at" {
                // The same, at places of the screen where city_draw_hud_icon draws (x from 95, y from 40), near
                // the points the test asks of.
                for k in 0..3 {
                    let kind = cx.rng.choice(&[-1, 0, 0, 1, 2, 2]);
                    let (x, y) = (cx.rng.randrange(95, 136), cx.rng.randrange(40, 81));
                    cx.st.write(city + 0xF4 + 0xC * k, &le_words(vec![kind, x, y]));
                }
            }
            if matches!(cx.ctx.function.as_str(), "city_has_hud_icon" | "city_draw_hud_icon" | "city_can_conduct_espionage") {
                // Each player's espionages' slot 0x14 (player.h's Espionage::can_act), a callback.
                let entry = cx.guests["thiscall0"].entry();
                let words: Vec<i64> = (0..6).map(|i| if i == 5 { entry } else { 0 }).collect();
                let vtable = place(cx, &le_words(words))?;
                for k in 0..32 {
                    for e in 0..2 {
                        cx.st.write32(cx.places["players"] + cq::PLAYER_SIZE * k + 0x1848 + 0x3C * e, vtable);
                    }
                    // Its embassies and spies with each other player, as the screen's player's are read.
                    for global in ["players_embassy", "players_spy"] {
                        if let Some(&g) = cx.places.get(global) {
                            let bytes = choice_bytes(cx.rng, 1, &[0, 0, 1], 32);
                            cx.st.write(g + cq::PLAYER_SIZE * k, &bytes);
                        }
                    }
                }
                // The wars between the players, which are mutual (players_at_war), now and then.
                if let Some(&g) = cx.places.get("players_at_war") {
                    let mut wars = vec![[0u8; 32]; 32];
                    for k in 0..32 {
                        for o in (k + 1)..32 {
                            let w = u8::from(cx.rng.random() < 0.3);
                            wars[k][o] = w;
                            wars[o][k] = w;
                        }
                    }
                    for (k, row) in wars.iter().enumerate() {
                        cx.st.write(g + cq::PLAYER_SIZE * k as i64, row);
                    }
                }
                // Now and then the city has an intelligence agency: a small wonder of allows_spy_missions
                // (0x80) of no government that its owner's small wonders' cities place in it.
                let q = query(cx.ctx).clone();
                if q.n > 0 && cx.rng.random() < 0.5 {
                    let b = cx.rng.randrange_to(q.n);
                    let at = q.buildings_at + cq::BUILDING_SIZE * b;
                    cx.st.write32(at + cq::BUILDING_SMALL_WONDER_FLAGS, 0x80);
                    cx.st.write32(at + cq::BUILDING_CHARACTERISTICS, 8);
                    cx.st.write32(at + cq::BUILDING_REQUIRED_GOVERNMENT, M32);
                    let ids = read32(cx.st, cx.places["players"] + cq::PLAYER_SIZE * q.owner + PLAYER_FIELD_SMALL_WONDER_CITIES.0);
                    let id = read32(cx.st, city + cq::CITY_ID);
                    cx.st.write32(ids + 4 * b, id);
                }
            }
            if cx.ctx.function == "city_draw_framed" {
                // What picks its picture: its owner's era (one of the four) and its civilization's culture
                // group (one of the five), the scenario's two sizes of a town and a city (the install's rules'
                // 6 and 12, now and then others in their order), and the map's zoom (its slot 0x28), a
                // callback.
                let players = cx.places["players"];
                for k in 0..32 {
                    let era = cx.rng.randrange_to(4);
                    cx.st.write32(players + cq::PLAYER_SIZE * k + 0xF4, era);
                }
                let civs = read32(cx.st, cx.places["scenario_civilizations"]);
                let count = read32(cx.st, cx.places["scenario_civilization_count"]);
                for r in 0..count {
                    let group = cx.rng.randrange_to(5);
                    cx.st.write32(civs + 0x974 * r + 0x90C, group);
                }
                // Its size, a town's to a metropolis's.
                let size = cx.rng.choice(&[1, 3, 6, 7, 12, 13, 20, 30]);
                cx.st.write32(city + 0x138, size);
                // The city pictures' sizes (city_sprites, by era, level and culture group), as the art cuts
                // them.
                let sprites = cx.places["city_sprites"];
                for k in 0..80 {
                    let (w, h) = cx.rng.choice(&[(0x60, 0x48), (0x80, 0x60), (0xA0, 0x78)]);
                    cx.st.write32(sprites + 0x2C * k + 0x18, w);
                    cx.st.write32(sprites + 0x2C * k + 0x1C, h);
                }
                if let Some(&sizes) = cx.places.get("scenario_city_level_max_size") {
                    let (town, big) = cx.rng.choice(&[(6, 12), (6, 12), (4, 8), (8, 16)]);
                    cx.st.write32(sizes, town);
                    cx.st.write32(sizes + 4, big);
                }
                let map = cx.places["map"];
                let entry = cx.guests["thiscall0"].entry();
                let mut words = vec![0i64; 0x2C / 4];
                words[0x28 / 4] = entry;
                let vtable = place(cx, &le_words(words))?;
                cx.st.write32(map, vtable);
            }
            if cx.ctx.function == "city_upgrade_type" {
                // The PRTO records' upgrades (to a later type or none) and base types (of an earlier type or
                // none), as the scenarios chain them.
                let q = query(cx.ctx).clone();
                if q.types_at != 0 {
                    for i in 0..q.types {
                        let at = q.types_at + cq::TYPE_SIZE * i;
                        let up = if i + 1 < q.types && cx.rng.random() < 0.6 { cx.rng.randrange(i + 1, q.types) } else { M32 };
                        cx.st.write32(at + TYPE_UPGRADE_TO, up);
                        let base = if i > 0 && cx.rng.random() < 0.3 { cx.rng.randrange_to(i) } else { M32 };
                        cx.st.write32(at + TYPE_BASE_TYPE, base);
                    }
                }
            }
            if matches!(cx.ctx.function.as_str(), "city_can_draft" | "city_draft") {
                // Its best draftable unit type (city.h's best_defender with `draftable`), or none, and the
                // citizens it drafted, which the draft holds below the government's limit.
                let vtable = read32(cx.st, city);
                cx.st.write32(vtable + 0x20, cx.guests["thiscall2_type"].entry());
                let drafted = cx.rng.choice(&[0, 0, 1, 2]);
                cx.st.write32(city + CITY_DRAFT_COUNT, drafted);
            }
            if cx.ctx.function == "city_update_culture" {
                // Its cultural level, which the culture's gain recomputes (city_recompute_cultural_level): a
                // new city's 1 to the last of the six (city_culture.cpp, city_founding.cpp).
                cx.st.write32(city + 0x5C, cx.rng.choice(&[1, 1, 2, 3, 4, 6]));
            }
            if cx.ctx.function == "city_quell_resistance" {
                let diffs = turn(cx.ctx).difficulties;
                quelled(cx, diffs);
                resistance_world(cx, city, true)?;
            }
            if matches!(cx.ctx.function.as_str(), "city_set_base_moods" | "city_recompute_happiness") {
                // The DIFF records' content citizens, as the install's scenarios have them.
                let diffs = turn(cx.ctx).difficulties;
                for d in 0..DIFFS {
                    let v = cx.rng.choice(&[0, 1, 2, 3, 4]);
                    cx.st.write32(diffs + DIFF_SIZE * d + DIFF_CONTENT_CITIZENS, v);
                }
            }
            int(city)
        }
        "turn-city-improvement" | "turn-city-unit" => {
            // A city whose order is of the kind that the turn's completion of an improvement or a unit is
            // called for (city_production.cpp), as the turn calls each only for its own kind of order.
            let city = make_world(cx, edge, true)?;
            let q = query(cx.ctx);
            let kind = if base == "turn-city-improvement" { 1 } else { 2 };
            let limit = if kind == 1 { q.n } else { q.types };
            cx.st.write32(city + CITY_ORDER_TYPE, kind);
            let id = cx.rng.randrange_to(limit);
            cx.st.write32(city + CITY_ORDER_ID, id);
            int(city)
        }
        "turn-mobilizing-city" => {
            // A city whose production the shields' yield asks counts toward its mobilized owner's
            // (city_builds_for_mobilization): its owner mobilized or not, its order a unit or an
            // improvement, and the unit's type a transport or not, of strength or none, as the
            // editor allows (0 or more of each).
            let city = make_world(cx, edge, true)?;
            let q = query(cx.ctx).clone();
            let mobilized = match edge {
                Some(_) => 1,
                None => cx.rng.choice(&[0, 1, 1, 1]),
            };
            cx.st.write32(cx.places["players"] + cq::PLAYER_SIZE * q.owner + cq::PLAYER_MOBILIZED, mobilized);
            if let Some(&g) = cx.places.get("players_mobilized") {
                cx.st.write32(g + cq::PLAYER_SIZE * q.owner, mobilized);
            }
            let kind = if cx.rng.random() < 0.85 { 2 } else { 1 };
            let id = cx.rng.randrange_to(if kind == 1 { q.n } else { q.types });
            cx.st.write32(city + CITY_ORDER_TYPE, kind);
            cx.st.write32(city + CITY_ORDER_ID, id);
            if kind == 2 {
                // The type's bombard strength, capacity, defence and attack (UnitTypeLayout).
                let t = q.types_at + cq::TYPE_SIZE * id;
                for off in [0x48, 0x50, 0x58, 0x60] {
                    let v = if cx.rng.random() < 0.6 { 0 } else { cx.rng.choice(&[1, 2, 4, 12]) };
                    cx.st.write32(t + off, v);
                }
            }
            int(city)
        }
        "turn-trade-net" => {
            // The trade network of a turn-city's world (it makes the world) as its recomputation
            // reads it: the connections of the world's cities, by their slots in the city list,
            // mostly none, a player's bit or two, or random bits; the 32 players' wars, both ways
            // as a game's (invariants::wars); and the city each player's roads reach from each
            // tile of the map, none or one of the world's cities.
            make_world(cx, edge, true)?;
            let q = query(cx.ctx).clone();
            let count = q.cities.len() as i64;
            let wars = invariants::wars(cx.rng, 1.0 / 3.0, 32);
            for (k, row) in wars.iter().enumerate() {
                cx.st.write(cx.places["players"] + cq::PLAYER_SIZE * k as i64 + invariants::PLAYER_AT_WAR, row);
            }
            let mut data = Sparse::new((TRADE_CONNECTIONS + 4 * (512 * (count - 1) + count)) as usize);
            for row in 0..count {
                for column in 0..count {
                    let r = cx.rng.random();
                    let v = if r < 0.4 {
                        0
                    } else if r < 0.9 {
                        1 << cx.rng.randrange_to(32) | 1 << cx.rng.randrange_to(32)
                    } else {
                        cx.rng.getrandbits(32)
                    };
                    data.put_u32((TRADE_CONNECTIONS + 4 * (512 * row + column)) as usize, v);
                }
            }
            let net = place_sparse(cx, &data)?;
            // Each player's trades of each GOOD record with each player (PlayerLayout's unknown_1614, three
            // bytes each, mostly unset) and its spare copies of each (spare_resources), as the
            // recomputation of the resources reads and writes them; and the screen player's flags of its
            // first luxury and strategic resource told (0x40 and 0x20), now and then set.
            let goods = q.goods.max(1);
            for k in 0..cq::PLAYERS {
                let base = cx.places["players"] + cq::PLAYER_SIZE * k;
                let trades = choice_bytes(cx.rng, 1, &[0, 0, 0, 1], (goods * 32 * 3) as usize);
                let at = place(cx, &trades)?;
                cx.st.write32(base + PLAYER_1614, at);
                let spare = choice_bytes(cx.rng, 1, &[0, 0, 1, 2], goods as usize);
                let at = place(cx, &spare)?;
                cx.st.write32(base + PLAYER_1618, at);
                // A player the world gives no capital has none (-1), as a player without cities.
                if cx.st.read_word32(base + PLAYER_CAPITAL).is_none() {
                    cx.st.write32(base + PLAYER_CAPITAL, M32);
                }
                let told = cx.rng.choice(&[0, 0, 0, 0x20, 0x40, 0x60]);
                let flags = cx.st.read_word32(base + PLAYER_FLAGS).unwrap_or(0) & !0x60 | told;
                cx.st.write32(base + PLAYER_FLAGS, flags);
            }
            let screen = if cx.rng.random() < 0.7 { q.owner } else { cx.rng.randrange_to(cq::PLAYERS) };
            cx.st.write32(cx.places["screen_player"], screen);
            let m = cx.ctx.world_map.clone().expect("a world's map");
            for t in m.pool.iter().chain(q.city_tiles.iter()) {
                let reached: Vec<i64> = (0..32).map(|_| if cx.rng.random() < 0.4 { M32 } else { cx.rng.randrange_to(count) }).collect();
                let bytes: Vec<u8> = reached.iter().flat_map(|v| (*v as u16).to_le_bytes()).collect();
                cx.st.write(t + TILE_CONNECTED_CITY, &bytes);
                // Its territory one of the world's players' (or none), as a game's tiles are those of its
                // players (a player's end clears its own).
                let territory = cx.rng.randrange_to(cq::PLAYERS);
                cx.st.write(t + 0x05, &[territory as u8]);
            }
            int(net)
        }
        "turn-city-slot" => {
            // A slot of the world's city list, as the recomputation joins two cities by theirs.
            let count = query(cx.ctx).cities.len() as i64;
            int(match edge {
                Some(e) => [0, count - 1][e],
                None => cx.rng.randrange_to(count),
            })
        }
        "turn-good" => {
            // A GOOD record of the world's, as the recomputation passes a tile's resource below the
            // scenario's count of them (trade_net.cpp, recompute_resources).
            let goods = query(cx.ctx).goods.max(1);
            int(match edge {
                Some(e) => [0, goods - 1][e],
                None => cx.rng.randrange_to(goods),
            })
        }
        "turn-city-id" => {
            // A city of the world's list by its id, or none (-1): the city whose roads' connections
            // a recomputation clears, or none for every city's.
            let count = query(cx.ctx).cities.len() as i64;
            int(match edge {
                Some(e) => [M32, 0][e],
                None => {
                    if cx.rng.random() < 0.4 {
                        M32
                    } else {
                        cx.rng.randrange_to(count)
                    }
                }
            })
        }
        "phase-player" => {
            // The upkeep that the phase runs reads its cities whole (UPKEEP_FUNCTIONS' world).
            let upkeep = cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::UPKEEP_COPY);
            if upkeep {
                cx.ctx.set(cq::WholeCities);
            }
            let player = phase_world(cx, edge)?;
            if upkeep {
                phase_upkeep(cx)?;
            }
            if cx.ctx.function == "player_research_name" {
                // The TECH records' names (0x20 bytes at 4), NUL within them as the reader leaves them, which the
                // name of what the player researches copies.
                let techs = read32(cx.st, cx.places["scenario_techs"]);
                let n = read32(cx.st, cx.places["scenario_tech_count"]);
                for t in 0..n {
                    let name: &[u8] = cx.rng.choice(&[&b"Bronze Working"[..], b"Alphabet", b"Theory of Gravity"]);
                    cx.st.write(techs + 0x74 * t + 4, &civ3_gen_units::ljust(name, 0x20));
                }
                // What it researches, a tech or the future tech (the count), as its callers ask only then (the
                // domestic advisor's income, which returns for -1).
                let research = cx.rng.randrange_to(n + 1);
                cx.st.write32(player + 0xFC, research);
                if let Some(&g) = cx.places.get("players_research") {
                    cx.st.write32(g + cq::PLAYER_SIZE * phase_id(cx.ctx, base), research);
                }
            }
            if cx.ctx.function == "player_balance_rates" {
                // Its three rates, which sum to ten tenths as the game keeps them (player_limit_rates), at the player
                // and at their named globals.
                let id = phase_id(cx.ctx, base);
                let lux = cx.rng.randrange_to(5);
                let sci = cx.rng.randrange_to(11 - lux);
                for (off, named, v) in [(0x1A4, "players_luxury_rate", lux), (0x1A8, "players_science_rate", sci), (0x1AC, "players_tax_rate", 10 - lux - sci)] {
                    cx.st.write32(player + off, v);
                    if let Some(&g) = cx.places.get(named) {
                        cx.st.write32(g + cq::PLAYER_SIZE * id, v);
                    }
                }
            }
            int(player)
        }
        "phase-builder" => {
            let player = phase_world(cx, edge)?;
            let id = phase_id(cx.ctx, base);
            builds_world(cx, id)?;
            int(player)
        }
        "phase-cities-rush" => {
            // The cities' rush_unit (slot 0x4c), which the player's slot 0x48 calls on each of its cities: a method of
            // theirs, here a callback.
            let player = phase_world(cx, edge)?;
            let q = query(cx.ctx).clone();
            let entry = cx.guests["thiscall0"].entry();
            for city in &q.cities {
                let vtable = read32(cx.st, *city);
                cx.st.write32(vtable + 0x4C, entry);
            }
            int(player)
        }
        "phase-spawner" => {
            // A player that spawns units (unit_spawn.cpp): its counts of units as a game keeps them (by AI
            // strategy, by type, armies, military ones), the game's count, whether a person plays it, its
            // custom leader's title now and then, and its civilization's leaders' names that a great leader
            // takes, its next of each within them.
            // A reviewer's world, whose unit list a phase-unit takes from.
            let player = phase_world(cx, edge)?;
            diplomacy_world(cx)?;
            let id = phase_id(cx.ctx, base);
            dealer_world(cx, id)?;
            reviewer_block(cx, player)?;
            // The civilizations the scenario's array holds now (the phase world places them again where the
            // test has the RACE getters' copies).
            let types = query(cx.ctx).types.max(1);
            let civ = read32(cx.st, cx.places["scenario_civilizations"]);
            // Great leaders now and then: the types' ability 0x13 (a scientific leader's) and the units' kinds of
            // leader (Unit::LeaderKind, bit 1 a scientific one).
            let types_at = query(cx.ctx).types_at;
            if types_at != 0 {
                for t in 0..types {
                    let at = types_at + cq::TYPE_SIZE * t;
                    let v = read32(cx.st, at + cq::TYPE_ABILITIES);
                    let v = if cx.rng.random() < 0.5 { v | 1 << 0x13 } else { v & !(1 << 0x13) };
                    cx.st.write32(at + cq::TYPE_ABILITIES, v);
                }
            }
            let list = cx.places["unit_list"];
            let (slots, last) = (read32(cx.st, list + LIST_SLOTS), read32(cx.st, list + LIST_LAST));
            for i in 0..=last {
                let item = read32(cx.st, slots + 8 * i + 4);
                if item != 0 {
                    let kind = cx.rng.choice(&[0, 0, 1, 2]);
                    cx.st.write32(item - UNIT_ITEM + 0x1F4, kind);
                }
            }
            let small = |cx: &mut Cx| cx.rng.choice(&[0, 0, 1, 3, 12]);
            for (at, n) in [(0x18C, 1), (0x190, 1)] {
                for k in 0..n {
                    let v = small(cx);
                    cx.st.write32(player + at + 4 * k, v);
                }
            }
            let by: Vec<u8> = (0..20).flat_map(|_| (cx.rng.choice(&[0i16, 0, 1, 4])).to_le_bytes()).collect();
            cx.st.write(player + PLAYER_UNITS_BY_STRATEGY, &by);
            let armies = cx.rng.choice(&[0i16, 0, 1, 2]);
            cx.st.write(player + 0x188, &armies.to_le_bytes());
            let counts: Vec<u8> = (0..types).flat_map(|_| (cx.rng.choice(&[0i16, 0, 1, 5])).to_le_bytes()).collect();
            let counts = place(cx, &counts)?;
            cx.st.write32(player + 0x15F0, counts);
            let game = cx.places["game"];
            let units = cx.rng.choice(&[0, 20, 300]);
            cx.st.write32(game + 0x34, units);
            let human = if cx.rng.random() < 0.4 { 1 << id } else { 0 };
            let others = cx.rng.getrandbits(32) & !(1 << id) & !1;
            cx.st.write32(game + 0x64, human | others);
            let mut title = vec![0u8; 0x18];
            if cx.rng.random() < 0.3 {
                title[..4].copy_from_slice(b"King");
            }
            cx.st.write(player + 0x111C, &title);
            let civ_count = turn(cx.ctx).civ_count.min(CIVS);
            let race = if id == 0 || civ_count < 2 { 0 } else { cx.rng.randrange(1, civ_count) };
            cx.st.write32(player + PLAYER_RACE, race);
            if let Some(&g) = cx.places.get("players_race") {
                cx.st.write32(g + cq::PLAYER_SIZE * id, race);
            }
            if civ != 0 {
                let rec = civ + CIV_SIZE * race;
                // Its getters, the game's (a units' world's records have a vtable of their own).
                let vtable = read32(cx.st, rec);
                for (slot, name) in CIV_COPIED {
                    let entry = cx.guests[&format!("copy:{name}")].entry();
                    cx.st.write32(vtable + slot, entry);
                }
                let military = cx.rng.randrange(1, 4);
                let science = cx.rng.choice(&[0, 0, 2]);
                let names = |cx: &mut Cx, n: i64| -> R<i64> {
                    let mut data = vec![0u8; (0x20 * n.max(1)) as usize];
                    for k in 0..n as usize {
                        data[k * 0x20..k * 0x20 + 3].copy_from_slice(b"Leo");
                        data[k * 0x20 + 3] = b'a' + k as u8;
                    }
                    place(cx, &data)
                };
                let mut name = vec![0u8; 0x20 + 0x18];
                name[..9].copy_from_slice(b"Cleopatra");
                name[0x20..0x25].copy_from_slice(b"Queen");
                cx.st.write(rec + 0x1C, &name);
                let gender = cx.rng.randrange_to(2);
                cx.st.write32(rec + 0x910, gender);
                let m = names(cx, military)?;
                cx.st.write32(rec + 0x18, m);
                cx.st.write32(rec + 0x92C, military);
                let sci = if science == 0 { 0 } else { names(cx, science)? };
                cx.st.write32(rec + 0x96C, science);
                cx.st.write32(rec + 0x970, sci);
                let next_m = cx.rng.randrange_to(military);
                cx.st.write32(player + 0x38, next_m);
                let next_s = if science == 0 { 0 } else { cx.rng.randrange_to(science) };
                cx.st.write32(player + 0x15D8, next_s);
            }
            int(player)
        }
        "phase-culture" => {
            // The player's Culture (player.h, at 0x181c), of its owner, its total of culture points and level
            // as a game gives them, and its last turn's points.
            let player = phase_world(cx, edge)?;
            let id = phase_id(cx.ctx, base);
            let at = player + cq::PLAYER_CULTURE;
            let total = cx.rng.choice(&[0, 3, 100, 1500, 30000]);
            // The RULE record's culture levels that its level is of: their count (conquests.biq's 6; none in a
            // file without them) and the points of the first (border_expansion_multiplier).
            let rules = cx.places["scenario"] + 0x3CDC;
            let multiplier = cx.rng.choice(&[10, 100, 1000]);
            let levels = cx.rng.choice(&[0, 1, 6, 6]);
            cx.st.write(rules + 0x114, &le_words([multiplier, levels]));
            let fields = le_words([cx.rng.randrange_to(6), total, cx.rng.choice(&[0, 2, 40]), id]);
            cx.st.write(at + 0x1C, &fields);
            if let Some(&g) = cx.places.get("players_culture") {
                cx.st.write(g + cq::PLAYER_SIZE * id + 0x1C, &fields);
            }
            int(at)
        }
        "phase-auto" => {
            // The player's table of improvements without building them, with the game's methods: none yet,
            // as before its first key, or of 32 buckets, as real games' tables have. And great wonders of the world's buildings that
            // give improvements, mostly of the player's cities, so that the keys fill the table now and then.
            let player = phase_world(cx, edge)?;
            let q = query(cx.ctx).clone();
            let id = phase_id(cx.ctx, base);
            let vtable = hash_vtable(cx)?;
            let size = cx.rng.choice(&[0, 0x20, 0x20]);
            let buckets = if size == 0 {
                0
            } else {
                let pairs: Vec<i64> = (0..size).flat_map(|_| [M32, 0]).collect();
                place(cx, &le_words(pairs))?
            };
            let hash = le_words([vtable, buckets, 0, size, (size - 1).max(0x1F)]);
            cx.st.write(player + PLAYER_HASH_AT, &hash);
            if let Some(&g) = cx.places.get("players_hash") {
                cx.st.write(g + cq::PLAYER_SIZE * id, &hash);
            }
            let wonders = read32(cx.st, cx.places["game"] + cq::GAME_WONDER_CITIES);
            let own: Vec<i64> = q.cities.iter().zip(&q.city_owners).filter(|(_, o)| **o == id).map(|(c, _)| read32(cx.st, c + cq::CITY_ID)).collect();
            for b in 0..q.n {
                if cx.rng.random() < 0.5 {
                    continue;
                }
                let at = q.buildings_at + cq::BUILDING_SIZE * b;
                let v = read32(cx.st, at + cq::BUILDING_CHARACTERISTICS) | 4;
                cx.st.write32(at + cq::BUILDING_CHARACTERISTICS, v);
                // The gifts as the stock rules' wonders name them (cq::buildings): an improvement of the first
                // seven in every city, one of a few on the landmass.
                let every: Vec<i64> = (0..7).filter(|g| *g < q.n).collect();
                let on: Vec<i64> = [1, 2, 3, 7, 15, 17, 20].into_iter().filter(|g| *g < q.n).collect();
                let v = if every.is_empty() || cx.rng.random() < 0.2 { M32 } else { cx.rng.choice(&every) };
                cx.st.write32(at + cq::BUILDING_GAIN_IN_EVERY_CITY, v);
                let v = if on.is_empty() || cx.rng.random() < 0.4 { M32 } else { cx.rng.choice(&on) };
                cx.st.write32(at + cq::BUILDING_GAIN_ON_CONTINENT, v);
                if !own.is_empty() && cx.rng.random() < 0.8 {
                    let city = cx.rng.choice(&own);
                    cx.st.write32(wonders + 4 * b, city);
                }
            }
            int(player)
        }
        "player-hash" => {
            // A table of improvements without building them, as a player has (player.h's PlayerHash), with
            // the game's methods: 32 to 256 buckets, a power of two as the game's growth and shrinking keep
            // them, its mask one less, and keys in some, as many as its count says, at most half of them
            // after each key put in. Only an allocation meets one without buckets, as a key's insertion
            // allocates them first.
            cx.ctx.allocations_hold = true;
            let vtable = hash_vtable(cx)?;
            let size = match edge {
                Some(0) => 0x20,
                Some(1) => 0x40,
                _ => cx.rng.choice(&[0x20, 0x20, 0x40, 0x80, 0x100]),
            };
            let allocating = cx.ctx.function == "player_hash_allocate";
            let none = allocating && (edge == Some(2) || (edge.is_none() && cx.rng.random() < 0.3));
            let (buckets, used) = if none {
                (0, 0)
            } else {
                let half = size / 2;
                let used = match edge {
                    Some(0) => half,
                    _ => cx.rng.randrange_to(half + 1),
                };
                // Distinct keys, each where the game's insert puts it (player_hash.cpp's insert): its bucket
                // by key_index (the key and the mask, player_hash_key_index) or the first empty one after it,
                // round to the start.
                let mut keys = vec![M32; size as usize];
                let chosen = cx.rng.sample_indices(0x200, used as usize);
                for key in chosen {
                    let mut i = (key as i64 & (size - 1)) as usize;
                    while keys[i] != M32 {
                        i = (i + 1) % size as usize;
                    }
                    keys[i] = key as i64;
                }
                let mut pairs = Vec::with_capacity(2 * size as usize);
                for k in keys {
                    pairs.extend([k, if k == M32 { 0 } else { cx.rng.choice(&[0, 0, 1]) }]);
                }
                (place(cx, &le_words(pairs))?, used)
            };
            int(place(cx, &le_words([vtable, buckets, used, size, size - 1]))?)
        }
        "phase-unit" => {
            // A unit of the world's list, as the game passes one; first among the arguments, of a reviewer's
            // world (phase-reviewer) of its own.
            if cx.ctx.phase_id.is_none() {
                let player = phase_world(cx, edge)?;
                diplomacy_world(cx)?;
                let id = phase_id(cx.ctx, base);
                dealer_world(cx, id)?;
                reviewer_block(cx, player)?;
            }
            let list = cx.places["unit_list"];
            let slots = read32(cx.st, list + 4);
            let last = read32(cx.st, list + 0x10);
            let mut units = Vec::new();
            for i in 0..=last {
                let item = read32(cx.st, slots + 8 * i + 4);
                if item != 0 {
                    units.push(item - 0x1C);
                }
            }
            let unit = match edge {
                Some(e) => units[e % units.len()],
                None => cx.rng.choice(&units),
            };
            // Its type's abilities the queries of a unit's side test now and then: hidden nationality, the
            // military one and bombard (0x11, 0x10, 3).
            let types = read32(cx.st, cx.places["scenario_unit_types"]);
            let at = types + cq::TYPE_SIZE * read32(cx.st, unit + 0x40) + cq::TYPE_ABILITIES;
            let more: i64 = [0x11, 0x10, 3].into_iter().filter(|_| cx.rng.random() < 0.3).map(|b| 1 << b).sum();
            let v = read32(cx.st, at) | more;
            cx.st.write32(at, v);
            int(unit)
        }
        "phase-main-screen" => {
            // The main screen, the game's (its global, as the game passes it), of which only its player
            // (+0x4dbc) is read: the world's player or another civilization's on the screen, the person's,
            // which is in the game with its RACE record, as the world's first players are (a revolution's
            // length reads it, player_government.cpp's anarchy_length).
            phase_world(cx, edge)?;
            let own = phase_id(cx.ctx, base);
            let bits = read32(cx.st, cx.places["game"] + cq::GAME_PLAYER_BITS);
            let others: Vec<i64> = (1..cq::PLAYERS).filter(|j| bits >> j & 1 != 0).collect();
            let who = if cx.rng.random() < 0.7 && own != 0 || others.is_empty() { own } else { cx.rng.choice(&others) };
            cx.st.write32(cx.places["main_screen"] + MAIN_SCREEN_PLAYER, who);
            int(cx.places["main_screen"])
        }
        "destroyed-player" | "destroyed-killer" => {
            // A player destroyed (main_screen_civ_destroyed's), as check_elimination passes it: one of the world's
            // others, not the screen's (whose end is the game's); and its killer, the barbarians, the screen's player
            // or another. The RULE's culture levels (conquests.biq's six, each a name of 64 bytes),
            // whose name of the dead one's level the message names.
            let screen = read32(cx.st, cx.places["main_screen"] + MAIN_SCREEN_PLAYER);
            if base == "destroyed-player" {
                let others: Vec<i64> = (1..cq::PLAYERS).filter(|k| *k != screen).collect();
                let dead = cx.rng.choice(&others);
                cx.ctx.set(Destroyed(dead));
                let names: Vec<u8> = (0..6).flat_map(|k| civ3_gen_units::ljust(format!("Level {k}").as_bytes(), 64)).collect();
                let at = place(cx, &names)?;
                let rules = cx.places["scenario"] + 0x3CDC;
                cx.st.write32(rules + 0x110, at);
                cx.st.write32(rules + 0x118, 6);
                // The main screen's game popup (0x1668c), whose text the summary sets through its vtable's 0x170.
                cx.st.write32(cx.places["main_screen"] + 0x1668C, cx.places["popup_vtable"]);
                let level = cx.rng.randrange_to(6);
                cx.st.write32(cx.places["players"] + cq::PLAYER_SIZE * dead + cq::PLAYER_CULTURE + 0x1C, level);
                if let Some(&g) = cx.places.get("players_culture") {
                    cx.st.write32(g + cq::PLAYER_SIZE * dead + 0x1C, level);
                }
                return int(dead);
            }
            let dead = cx.ctx.get::<Destroyed>().expect("a destroyed-killer argument needs a destroyed-player before it").0;
            let others: Vec<i64> = (1..cq::PLAYERS).filter(|k| *k != dead).collect();
            let any = cx.rng.choice(&others);
            let killer = match edge {
                Some(e) => [0, screen][e],
                None => cx.rng.choice(&[0, screen, screen, any]),
            };
            int(killer)
        }
        "phase-retire-screen" => {
            // The players' scores, which retirement's winner compares, are numbers, as averages of integers
            // always are; ties among them.
            phase_world(cx, edge)?;
            for k in 0..32 {
                let score = cx.rng.choice(&[0.0f32, 0.0, 1.0, 12.5, 12.5, 250.75, 5000.5]).to_le_bytes();
                cx.st.write(cx.places["players"] + cq::PLAYER_SIZE * k + PLAYER_SCORE, &score);
                cx.st.write(cx.places["players_score"] + cq::PLAYER_SIZE * k, &score);
            }
            // The popup on its frame as popup_construct, whose stub builds nothing, leaves its list's table
            // of virtual bases.
            let table = place(cx, &le_words([0, NAME_LIST_VBASE]))?;
            cx.st.write32(ESP0 - ESP_SHIFT - RETIRE_POPUP + POPUP_LIST_VBPTR, table);
            // The main screen, the game's (its global, as the game passes it).
            int(cx.places["main_screen"])
        }
        "phase-palace" => {
            // The phase player's palace (palace.h), of the 32 at `palaces`: the achievements it has earned (a few of the
            // 32 bits, as a game's), and its levels built and to build, at most 32 together.
            // Its world is a dealer's, whose players have the arrays of the resources they trade and spare. A
            // civilization's: the production phase returns for the barbarians before it (player_production.cpp).
            cx.ctx.set(DealsWorld);
            cx.ctx.civ_world = true;
            phase_world(cx, edge)?;
            diplomacy_world(cx)?;
            let id = phase_id(cx.ctx, base);
            dealer_world(cx, id)?;
            // Its cities' sizes (of their citizens, some above the achievements' 10, 20 and 30), culture levels
            // (City's culture_level, 1 to 6: a new city's 1, city_founding.cpp, and the recompute's 1 to its 6
            // levels, city_culture.cpp) and status bit 2, which its achievements count.
            let q = query(cx.ctx).clone();
            for city in &q.cities {
                let size = cx.rng.choice(&[1, 4, 10, 12, 20, 25, 30]);
                cx.st.write32(city + cq::CITY_CITIZENS, size);
                cx.st.write32(city + crate::territory::CITY_LEVEL, cx.rng.randrange(1, 7));
                let status = read32(cx.st, city + cq::CITY_STATUS) & !2 | if cx.rng.random() < 0.7 { 2 } else { 0 };
                cx.st.write32(city + cq::CITY_STATUS, status);
            }
            // Its tiles discovered: now and then all the map's.
            if cx.rng.random() < 0.3 {
                let tiles = read32(cx.st, cx.places["map"] + 0x40) & 0xFFFF;
                cx.st.write32(cx.places["players"] + cq::PLAYER_SIZE * id + 0xA8, tiles);
            }
            let at = cx.places["palaces"] + 0xB0 * id;
            let achievements = cx.rng.getrandbits(32) & cx.rng.getrandbits(32) & cx.rng.getrandbits(32);
            let built = cx.rng.choice(&[0, 0, 3, 10, 31, 32]);
            let to_build = cx.rng.randrange_to(33 - built).min(cx.rng.choice(&[0, 1, 5, 32]));
            cx.st.write32(at + 0x1C, achievements);
            cx.st.write32(at + 0xA4, built);
            cx.st.write32(at + 0xAC, to_build);
            int(at)
        }
        "phase-id" => {
            let screen = matches!(cx.ctx.function.as_str(), "game_check_victory" | "game_people_turns");
            // The score's callers pass the players from 1 (0x00538480) or the screen's (0x00546cb0): never the
            // barbarians.
            if screen || cx.ctx.function == "game_turn_score" {
                cx.ctx.civ_world = true;
            }
            phase_world(cx, edge)?;
            let id = phase_id(cx.ctx, base);
            if screen {
                let humans = cx.places["game"] + GAME_HUMANS;
                let v = read32(cx.st, humans) | 1 << id;
                cx.st.write32(humans, v);
            }
            if cx.ctx.function == "game_start_single" {
                // A single player's new game: its one person the screen player, or none where its
                // start failed (game_start.cpp's start of a game not over the network).
                let humans = cx.places["game"] + GAME_HUMANS;
                let v = if cx.rng.random() < 0.1 { 0 } else { 1 << id };
                cx.st.write32(humans, v);
            }
            int(id)
        }
        "phase-diplomat" => {
            cx.ctx.civ_world = true;
            let player = phase_world(cx, edge)?;
            diplomacy_world(cx)?;
            int(player)
        }
        "phase-dealer" => {
            cx.ctx.set(DealsWorld);
            let player = phase_world(cx, edge)?;
            diplomacy_world(cx)?;
            let id = phase_id(cx.ctx, base);
            dealer_world(cx, id)?;
            int(player)
        }
        "triple-list" => {
            // Its nodes are allocated unchecked.
            cx.ctx.allocations_hold = true;
            // A list of a few nodes (none among the edge cases), counted, with a vtable as the list's
            // constructor leaves one (the list's own slots are not called here).
            let entry = cx.guests["thiscall1"].entry();
            let vtable = place(cx, &le_words([entry]))?;
            let n = if edge == Some(0) { 0 } else { cx.rng.choice(&[0, 1, 1, 2, 3, 4]) };
            let items: Vec<Item> = (0..n)
                .map(|_| {
                    let mut one = || {
                        let any = cx.rng.getrandbits(32);
                        cx.rng.choice(&[0, 1, -1, any])
                    };
                    let (a, b) = (one(), one());
                    (a, b, one())
                })
                .collect();
            let (head, tail, nodes) = deal_nodes(cx, vtable, &items)?;
            cx.ctx.set(TripleNodes(nodes));
            int(place(cx, &le_words([vtable, n, head, tail]))?)
        }
        "triple-node" => {
            let nodes = &cx.ctx.get::<TripleNodes>().expect("a triple-node argument needs a triple-list before it").0;
            if edge == Some(0) || nodes.is_empty() {
                return int(0);
            }
            int(cx.rng.choice(nodes))
        }
        "phase-reviewer" => {
            let player = phase_world(cx, edge)?;
            diplomacy_world(cx)?;
            let id = phase_id(cx.ctx, base);
            dealer_world(cx, id)?;
            reviewer_block(cx, player)?;
            if UNIT_WEIGHERS.contains(&cx.ctx.function.as_str()) {
                experience_world(cx)?;
                // The PRTO records' hit point bonus (0xa4), which a unit's hit points add, as the install's have it.
                let q = query(cx.ctx).clone();
                for t in 0..q.types {
                    let v = civ3_gen_checks::real_biq::field_value(cx.rng, "PRTO", 0xA4, 4, true, None)?;
                    cx.st.write32(q.types_at + cq::TYPE_SIZE * t + 0xA4, v);
                }
            }
            // The start of a turn's meetings make the AI's offers, which value their deals' items; in half
            // the states the player has embassies with every player and knows every tech of the world, as
            // a phase-embargoer, so that a pact's and an alliance's own conditions (players::can_sign_pact,
            // can_sign_alliance: their tech, an embassy) hold now and then; and in half the states a war of
            // the AI's that it asks a person it meets to join (alliance_war). Its tech proposals weigh the
            // techs' flavours by its civilization's (proposal_flavours).
            if cx.ctx.function == "player_begin_turn" {
                value_world(cx)?;
                proposal_flavours(cx)?;
                let id = phase_id(cx.ctx, base);
                if cx.rng.random() < 0.5 {
                    cx.st.write(player + PLAYER_EMBASSY_AT, &[1u8; 32]);
                    let known = read32(cx.st, cx.places["game"] + cq::GAME_KNOWN);
                    for t in 0..turn(cx.ctx).techs {
                        let v = read32(cx.st, known + 4 * t) | 1 << id;
                        cx.st.write32(known + 4 * t, v);
                    }
                }
                alliance_war(cx, id, player)?;
            }
            int(player)
        }
        "phase-negotiator" | "phase-trader" | "trader-screen" => {
            let trades = base != "phase-negotiator";
            if trades {
                cx.ctx.civ_world = true;
                cx.ctx.set(DealsWorld);
            }
            let player = phase_world(cx, edge)?;
            diplomacy_world(cx)?;
            let (block, n) = reviewer_block(cx, player)?;
            let units: Vec<i64> = (0..n).map(|i| block + 4 * FULL_UNIT_SLOTS + FULL_UNIT_SIZE * i).collect();
            let id = phase_id(cx.ctx, base);
            negotiator_world(cx, id, &units)?;
            if trades {
                dealer_world(cx, id)?;
                value_world(cx)?;
            }
            negotiations_world(cx)?;
            // The AI's treaties hang on a draw of one in its chance, which comes in half of these states rather
            // than now and then.
            if cx.ctx.function == "player_propose_treaties" && cx.rng.random() < 0.5 {
                cx.st.write32(cx.places["game"] + uq::GAME_RANDOM_STATE, uq::GAME_RANDOM_DRAWS_ZERO);
            }
            if base != "trader-screen" {
                return int(player);
            }
            // The person on the screen: another civilization (the barbarians meet no one), in the game.
            let others: Vec<i64> = (1..cq::PLAYERS).filter(|j| *j != id).collect();
            let me = match edge {
                Some(e) => others[e % others.len()],
                None => cx.rng.choice(&others),
            };
            let game = cx.places["game"];
            for at in [game + cq::GAME_PLAYER_BITS, game + GAME_HUMANS] {
                let v = read32(cx.st, at) | 1 << me;
                cx.st.write32(at, v);
            }
            cx.ctx.screen_player = Some(me);
            // The three RACE records' names, and their getters the game's (CIV_COPIED), which the screen's
            // words and the advisors' read.
            let (civ_vtable, civs_at) = {
                let t = turn(cx.ctx);
                (t.civ_vtable, t.civs_at)
            };
            for (slot, name) in CIV_COPIED {
                let entry = cx.guests[&format!("copy:{name}")].entry();
                cx.st.write32(civ_vtable + slot, entry);
            }
            for i in 0..3 {
                for (off, text) in CIV_TEXTS {
                    let mut t = cx.rng.choice(&text).to_vec();
                    t.push(0);
                    cx.st.write(civs_at + CIV_SIZE * i + off, &t);
                }
            }
            int(me)
        }
        "phase-valuer" => {
            cx.ctx.civ_world = true;
            let player = phase_world(cx, edge)?;
            diplomacy_world(cx)?;
            value_world(cx)?;
            if cx.ctx.function == "player_consider_trade" {
                let paired = cx.rng.random() < 0.4;
                let order = cx.rng.randrange_to(2);
                let t = turn(cx.ctx);
                t.paired_maps = paired;
                t.map_order = order;
            }
            int(player)
        }
        "phase-spy" | "phase-spy-player" => {
            cx.ctx.set(CitiesNeeded);
            cx.ctx.set(SpyWorld);
            let player = phase_world(cx, edge)?;
            diplomacy_world(cx)?;
            let id = phase_id(cx.ctx, base);
            let e = espionage_world(cx, id, player)?;
            if matches!(cx.ctx.function.as_str(), "spy_can_act" | "player_plan_espionage") {
                // Now and then its owner has an intelligence agency: a small wonder of allows_spy_missions (0x80) of
                // no government, which its small wonders' cities place in one of its cities.
                let q = query(cx.ctx).clone();
                let own: Vec<i64> = q.listed.iter().copied().filter(|c| q.city_owners[*c as usize] == id).collect();
                if q.n > 0 && !own.is_empty() && cx.rng.random() < 0.5 {
                    let b = cx.rng.randrange_to(q.n);
                    let at = q.buildings_at + cq::BUILDING_SIZE * b;
                    cx.st.write32(at + cq::BUILDING_SMALL_WONDER_FLAGS, 0x80);
                    cx.st.write32(at + cq::BUILDING_CHARACTERISTICS, 8);
                    cx.st.write32(at + cq::BUILDING_REQUIRED_GOVERNMENT, M32);
                    let ids = read32(cx.st, player + PLAYER_FIELD_SMALL_WONDER_CITIES.0);
                    let city = q.cities[cx.rng.choice(&own) as usize];
                    let cid = read32(cx.st, city + cq::CITY_ID);
                    cx.st.write32(ids + 4 * b, cid);
                }
            }
            if cx.ctx.function == "player_plan_espionage" {
                espionage_objects(cx, player, id)?;
            }
            int(if base == "phase-spy" { e } else { player })
        }
        "espionage-screen" => {
            // The espionage screen's world: a spy's, whose owner is the person on the screen.
            cx.ctx.set(CitiesNeeded);
            cx.ctx.set(SpyWorld);
            let player = phase_world(cx, edge)?;
            diplomacy_world(cx)?;
            let id = phase_id(cx.ctx, base);
            espionage_world(cx, id, player)?;
            if cx.ctx.function == "military_advisor_advice" {
                // The scenario's experience levels and the PRTO records' hit point bonus (0xa4), which the military
                // advisor's word weighs units' hit points by, as the install's have it, and the espionage objects
                // whose spy it asks whether it can act.
                experience_world(cx)?;
                let q = query(cx.ctx).clone();
                for t in 0..q.types {
                    let v = civ3_gen_checks::real_biq::field_value(cx.rng, "PRTO", 0xA4, 4, true, None)?;
                    cx.st.write32(q.types_at + cq::TYPE_SIZE * t + 0xA4, v);
                }
                espionage_objects(cx, player, id)?;
                tribe_names(cx)?;
            }
            cx.ctx.screen_player = Some(id);
            int(id)
        }
        "start-race" => {
            // The race a player starts with: one the world has (its one record), or none (-1) for a slot that
            // no one plays, which is not in the game; a player in the game has a race.
            let id = phase_id(cx.ctx, base);
            // The start allocates the player's arrays unchecked, as the game's code does where only running
            // out of memory fails one.
            cx.ctx.allocations_hold = true;
            // No unit or city of the player's is in the lists yet: both callers of the start reset the game first,
            // which empties the lists (game_reset at 0x005a0050's and 0x005a1b20's start), and a start frees the
            // player's arrays before its units' removal, whose despawn lowers the player's count of the type, and its
            // cities', whose razing takes each one's order off the player's counts (player_start.cpp, unit_life.cpp's
            // despawn, city_raze.cpp).
            if let Some(&list) = cx.places.get("unit_list")
                && let (Some(slots), Some(last)) = (cx.st.read_word32(list + LIST_SLOTS), cx.st.read_word32(list + LIST_LAST))
            {
                for i in 0..=last.min(0x2000) {
                    let Some(item) = cx.st.read_word32(slots + 8 * i + 4).filter(|v| *v != 0) else { continue };
                    if cx.st.read_word32(item - UNIT_ITEM + 0x34) == Some(id) {
                        cx.st.write32(slots + 8 * i + 4, 0);
                    }
                }
            }
            if let Some(&list) = cx.places.get("city_list")
                && let (Some(slots), Some(last)) = (cx.st.read_word32(list + LIST_SLOTS), cx.st.read_word32(list + LIST_LAST))
            {
                for i in 0..=last.min(0x2000) {
                    let Some(item) = cx.st.read_word32(slots + 8 * i + 4).filter(|v| *v != 0) else { continue };
                    if cx.st.read_written(item - cq::CITY_ITEM + cq::CITY_OWNER, 1).map(|b| i64::from(b[0])) == Some(id) {
                        cx.st.write32(slots + 8 * i + 4, 0);
                    }
                }
            }
            let has = match edge {
                Some(e) => e == 0,
                None => cx.rng.random() < 0.75,
            };
            if has {
                return int(cx.rng.randrange(1, CIVS));
            }
            let bits = cx.places["game"] + cq::GAME_PLAYER_BITS;
            let v = read32(cx.st, bits) & !(1 << id);
            cx.st.write32(bits, v);
            int(M32)
        }
        "spy-target" | "spy-target-asks" => {
            let k = phase_id(cx.ctx, base);
            // Another player with a capital (espionage_world), or, for the missions on a player that ask a
            // person on the screen to choose one (the embassy's, the spy's planting and the exposure:
            // spy-target-asks, or an espionage-mission of theirs), the spy's owner itself, which only that
            // person is given.
            let others = turn(cx.ctx).spy_targets.clone();
            let last = *others.last().expect("a world's targets");
            let asks = base == "spy-target-asks" || cx.ctx.get::<EspionageMission>().is_some_and(|m| ASKING_MISSIONS.contains(&m.0));
            let target = if !asks {
                match edge {
                    Some(e) => [others[0], last, others[0]][e],
                    None => cx.rng.choice(&others),
                }
            } else {
                match edge {
                    Some(e) => [others[0], last, k][e],
                    None if cx.rng.random() < 0.25 => k,
                    None => cx.rng.choice(&others),
                }
            };
            // The person on the screen plays it (spy-screen).
            cx.ctx.set(SpyAsks(target == k));
            if target == k {
                let humans = cx.places["game"] + GAME_HUMAN_PLAYERS;
                let v = read32(cx.st, humans) | 1 << k;
                cx.st.write32(humans, v);
            }
            int(target)
        }
        "spy-screen" => {
            // The player on the screen: the spy's owner where it is asked to choose its target (spy-target),
            // else any.
            if cx.ctx.get::<SpyAsks>().is_some_and(|a| a.0) {
                return int(phase_id(cx.ctx, base));
            }
            int(match edge {
                Some(e) => e as i64 + 1,
                None => cx.rng.randrange(1, cq::PLAYERS),
            })
        }
        "spy-city-id" => {
            phase_id(cx.ctx, base);
            // A city the city list has: the setup reads it without testing for an empty slot, as a mission has
            // a city.
            let q = query(cx.ctx);
            let listed: &[i64] = if q.listed.is_empty() { &[0] } else { &q.listed };
            int(match edge {
                Some(e) => [listed[0], listed[listed.len() - 1]][e],
                None => cx.rng.choice(listed),
            })
        }
        "spy-owner" => {
            let id = phase_id(cx.ctx, base);
            int(cx.places["players"] + cq::PLAYER_SIZE * id)
        }
        "espionage-mission" => {
            // One of the nine; the level's choice is asked only for the missions its callers pass (2, 3, 5, 7
            // and 8).
            let missions: &[i64] = if cx.ctx.function == "espionage_choose_level" { &[2, 3, 5, 7, 8] } else { &[0, 1, 2, 3, 4, 5, 6, 7, 8] };
            let m = match edge {
                Some(e) => [missions[0], missions[missions.len() - 1]][e],
                None => cx.rng.choice(missions),
            };
            cx.ctx.set(EspionageMission(m));
            int(m)
        }
        "espionage-choice" => {
            phase_id(cx.ctx, base);
            if edge == Some(0) || cx.rng.random() < 0.4 {
                return int(0);
            }
            let q = query(cx.ctx);
            let listed: &[i64] = if q.listed.is_empty() { &[0] } else { &q.listed };
            let city = cx.rng.choice(listed);
            let level = cx.rng.randrange_to(3);
            int(place(cx, &le_words([city, level]))?)
        }
        "trade-list" => {
            phase_id(cx.ctx, base);
            int(trade_list(cx, edge)?)
        }
        "offer-list" => {
            // A list of offers an AI's offer empties and fills: a trade-list whose nodes are the game's (their
            // vtable triple_node_vtable, whose deletion the test's global makes a callback). Its callers
            // (player_turn.cpp's begin_turn) pass lists of their own, never none.
            phase_id(cx.ctx, base);
            let list = trade_list(cx, edge)?;
            let node_vtable = cx.places["triple_node_vtable"];
            let mut node = read32(cx.st, list + 8);
            while node != 0 {
                cx.st.write32(node, node_vtable);
                node = read32(cx.st, node + 0x10);
            }
            cx.st.write32(list, cx.places["triple_list_vtable"]);
            int(list)
        }
        "phase-embargoer" => {
            // A trader that has embassies with every player and knows every tech of the world, so that an
            // embargo's own conditions (players::can_sign_embargo: its tech, an embassy) hold now and then
            // against a third player.
            let player = kind_value(cx, "phase-trader", edge)?.int();
            let id = phase_id(cx.ctx, base);
            cx.st.write(player + PLAYER_EMBASSY_AT, &[1u8; 32]);
            let known = read32(cx.st, cx.places["game"] + cq::GAME_KNOWN);
            for t in 0..turn(cx.ctx).techs {
                let v = read32(cx.st, known + 4 * t) | 1 << id;
                cx.st.write32(known + 4 * t, v);
            }
            int(player)
        }
        "phase-greeter" | "phase-proposer" => {
            // A person's player of a hotseat game with what the AIs keep for it: greetings of each kind, or
            // deals with the diplomacy screen's messages and flags and their two lists of offers, empty or of
            // the game's nodes (offer-list's).
            let player = if base == "phase-greeter" { kind_value(cx, "phase-trader", edge)?.int() } else { phase_world(cx, edge)? };
            let node_vtable = cx.places["triple_node_vtable"];
            if base == "phase-greeter" {
                let waiting = choice_bytes(cx.rng, 1, &[0, 0, 1], 32);
                cx.st.write(player + PLAYER_CONTACT_WAITING, &waiting);
                let kinds: Vec<i64> = (0..32).map(|_| cx.rng.choice(&[-1, 0, 1, 2])).collect();
                cx.st.write(player + PLAYER_CONTACT_KIND, &le_words(kinds));
            } else {
                let waiting = choice_bytes(cx.rng, 1, &[0, 0, 1], 32);
                cx.st.write(player + PLAYER_DEAL_WAITING, &waiting);
                let messages: Vec<i64> = (0..32).map(|_| cx.rng.choice(&[-1, 2, 0x18, 0x1A, 0x1D, 0x1E])).collect();
                cx.st.write(player + PLAYER_DEAL_MESSAGE, &le_words(messages));
                let args: Vec<i64> = (0..32).map(|_| cx.rng.choice(&[-1, 0, 1, 3, 50])).collect();
                cx.st.write(player + PLAYER_DEAL_ARG, &le_words(args));
                let from: Vec<i64> = (0..32).collect();
                cx.st.write(player + PLAYER_DEAL_FROM, &le_words(from));
                for at in [PLAYER_DEAL_NO_AUDIENCE, PLAYER_DEAL_MEETING, PLAYER_DEAL_THEIR_PROPOSAL] {
                    let flags = choice_bytes(cx.rng, 1, &[0, 0, 1], 32);
                    cx.st.write(player + at, &flags);
                }
                let list_vtable = cx.places["triple_list_vtable"];
                for at in [PLAYER_HOTSEAT_OFFERS, PLAYER_LISTS_1ED0] {
                    let mut lists = Vec::with_capacity(4 * 32);
                    for _ in 0..32 {
                        if cx.rng.random() < 0.6 {
                            lists.extend([list_vtable, 0, 0, 0]);
                        } else {
                            let kind = cx.rng.randrange_to(8);
                            let sub = cx.rng.randrange_to(4);
                            let node = place(cx, &le_words([node_vtable, kind, sub, 0, 0, 0]))?;
                            lists.extend([list_vtable, 1, node, node]);
                        }
                    }
                    cx.st.write(player + at, &le_words(lists));
                }
            }
            int(player)
        }
        "phase-good" | "phase-city-id" | "phase-unit-id" | "phase-building" | "phase-unit-type" => {
            let id = phase_id(cx.ctx, base);
            if matches!(base, "phase-building" | "phase-unit-type") {
                builds_world(cx, id)?;
            }
            let n = match base {
                "phase-good" => query(cx.ctx).goods.max(1),
                "phase-building" => query(cx.ctx).n.max(1),
                "phase-unit-type" => query(cx.ctx).types.max(1),
                "phase-city-id" => query(cx.ctx).cities.len() as i64,
                _ => turn(cx.ctx).units.max(1),
            };
            // One of the world's, as the callers pass: never none or one past.
            int(match edge {
                Some(e) => [0, n - 1][e],
                None => cx.rng.randrange_to(n),
            })
        }
        "phase-deal-sum" => {
            // A deal's sum or limit of value, a local of the AI's makeweights whose address player_ai_add_gold gets
            // (player_ai_make_up_deal's and player_ai_offer_peace's): a value of items, mostly a few hundred,
            // now and then none or one past a ten.
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[1.0, 1.0, 6.0]));
            let v = match e {
                0 => cx.rng.choice(&[0, 1, 20, 21, 25, 26, 31]),
                1 => cx.rng.randrange(-50, 50),
                _ => cx.rng.randrange_to(3000),
            };
            let a = cx.lay.place(cx.rng, 4, 0)?;
            cx.st.write32(a, v & M32);
            int(a)
        }
        "phase-other" => phase_other(cx, edge),
        // The network object for the game poll's AI meetings (civ3/net/poll.cpp's hold_meetings):
        // the AIs' meetings' world (phase-trader's, whose AI the meeting's, the world of
        // player_hold_meeting, player_ai_threaten_intruder and player_ai_warn_intruder alike) with
        // this machine's person another of its players (phase-other's) as the screen player; the
        // players past the world's with their index as their id (the invariants'); and the
        // meetings that the start of the AI's turn leaves for the person (civ3/game/player_turn.cpp,
        // 0x0044708e..): the AI's ask of one of the three kinds now and then, and a person's
        // player's ask, which nothing writes but a save of a game whose player a person took
        // over may hold.
        "phase-meetings" => {
            kind_value(cx, "phase-trader", edge)?;
            let other = phase_other(cx, None)?.int();
            cx.st.write32(cx.places["screen_player"], other);
            let id = phase_id(cx.ctx, base);
            let players = cx.places["players"];
            for i in cq::PLAYERS..9 {
                cx.st.write32(players + cq::PLAYER_SIZE * i + 0x1c, i);
            }
            let mut asked = [0u8; 0xc];
            let mut kinds = [0i64; 32];
            if (1..9).contains(&id) && cx.rng.random() < 0.8 {
                asked[id as usize] = 1;
                kinds[id as usize] = cx.rng.randrange_to(3);
            }
            let humans = read32(cx.st, cx.places["game"] + GAME_HUMANS);
            let k = cx.rng.randrange(1, 9);
            if humans >> k & 1 != 0 && cx.rng.random() < 0.3 {
                asked[k as usize] = 1;
            }
            let meetings = cx.places["mp_meetings"];
            cx.st.write(meetings, &asked);
            cx.st.write(meetings + 0xc, &le_words(kinds));
            int(cx.places["mp_object"])
        }
        "cityless-war-other" => cityless_war(cx, edge),
        "end-labels" | "turn-labels" => {
            phase_id(cx.ctx, base);
            let texts = place(cx, b"turns\0Victory\0")?;
            let (first, end) = if base == "end-labels" { (LABELS_FIRST, END_LABELS) } else { (0, TURN_LABELS) };
            let words: Vec<i64> = (0..(end - first) / 4).map(|_| texts + cx.rng.choice(&[0, 6])).collect();
            // The whole table's room, so that its address is one in the region; the labels before `first` go unread.
            let table = cx.lay.place(cx.rng, end, 0)?;
            cx.st.write(table + first, &le_words(words));
            int(table)
        }
        "turn-panels" => {
            let mut words: Vec<i64> = (0..TURN_PANEL_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
            words[(TURN_PANEL_SHOW / 4) as usize] = cx.guests["thiscall1"].entry();
            let vtable = place(cx, &le_words(words))?;
            for name in ["turn_panel_2", "turn_panel_3"] {
                cx.st.write32(cx.places[name], vtable);
            }
            // And the message log's, whose slot 0x124 shows it where it was not.
            let mut words: Vec<i64> = (0..MESSAGE_LOG_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
            words[(MESSAGE_LOG_SHOW / 4) as usize] = cx.guests["thiscall0"].entry();
            let log = place(cx, &le_words(words))?;
            cx.st.write32(cx.places["main_gui"], log);
            int(vtable)
        }
        "goal-reached" => {
            let player = cx.ctx.get::<PhasePlayer>().expect("a goal-reached argument needs a phase-player before it").0;
            if read32(cx.st, player + PLAYER_RESEARCH) == M32 {
                return int(0);
            }
            int(match edge {
                Some(e) => e as i64,
                None => cx.rng.randrange_to(2),
            })
        }
        "deal-tech-out" => {
            // A local of the AI's deal that it passes by its address, never null (each of its seven callers
            // passes its own): the tech it gives (none yet, -1, or one it found before).
            let none = edge == Some(0) || edge.is_none() && cx.rng.random() < 0.7;
            let v = if none { M32 } else { cx.rng.randrange_to(turn(cx.ctx).techs.max(1)) };
            int(place(cx, &le_words([v]))?)
        }
        "deal-value" => {
            // Such a local: a value it has or wants, as its sums of the deal's items make them.
            let v = if edge == Some(0) {
                0
            } else {
                let (a, b, c) = (cx.rng.randrange(1, 40), cx.rng.randrange(40, 2000), cx.rng.randrange(2000, 30000));
                cx.rng.choice(&[0, 0, a, b, c])
            };
            int(place(cx, &le_words([v]))?)
        }
        "un-candidates" => {
            // The United Nations' candidates, a byte by player (the game's un_candidates): two of the world's
            // players, or one, the vote's player among them now and then.
            let k = cx.ctx.phase_id.unwrap_or(1);
            let a = cx.rng.randrange(1, cq::PLAYERS);
            let b = if edge != Some(0) { cx.rng.randrange(1, cq::PLAYERS) } else { k };
            let bytes: Vec<u8> = (0..32).map(|j| u8::from(j == a || j == b)).collect();
            int(place(cx, &bytes)?)
        }
        "phase-rival" => phase_rival(cx, edge),
        "victory-setup" => {
            // The scenario editor assigns each playable civilization once. Include a sole alliance, competing
            // alliances and an outsider.
            const CHOICES: [[i64; 3]; 4] = [[0, 0, 0], [1, 1, 1], [1, 2, 2], [1, 1, 0]];
            let alliances = CHOICES[edge.unwrap_or_else(|| cx.rng.randrange_to(CHOICES.len() as i64) as usize)];
            let civs = place(cx, &le_words(1..cq::PLAYERS))?;
            let alliances = place(cx, &le_words(alliances))?;
            let mut data = Sparse::new(0x14);
            data.put_u32(8, civs);
            data.put_u32(12, alliances);
            data.put_u32(16, cq::PLAYERS - 1);
            Ok(Val::Bytes(data))
        }
        "deal-list" => {
            // Mostly a few items of the kinds the deals know, now and then none.
            let vtable = turn(cx.ctx).node_vtable;
            assert!(vtable != 0, "a deal-list argument needs a phase-dealer or phase-trader before it");
            let n = if edge == Some(0) { 0 } else { cx.rng.choice(&[0, 1, 2, 3, 4]) };
            let (goods, techs) = (query(cx.ctx).goods, turn(cx.ctx).techs);
            let items: Vec<Item> = (0..n).map(|_| deal_item(cx.rng, goods, techs)).collect();
            let (head, tail, nodes) = deal_nodes(cx, vtable, &items)?;
            let word = cx.rng.getrandbits(32);
            int(place(cx, &le_words([word, nodes.len() as i64, head, tail]))?)
        }
        "deal-theirs" | "deal-mine" => {
            // A deal's header on one side, as player_expire_deals passes them to slot 0x38 (player_deal_ends): the
            // header of the count of items and the turn it ends, then the items. The other's side (theirs) comes
            // first and chooses the other player, mostly one the dealer has deals with, and one of their deals;
            // the dealer's side (mine) is that deal's own record. A chain of nodes of its own: the function reads
            // the nodes alone.
            let id = phase_id(cx.ctx, base);
            let (vtable, techs) = {
                let t = turn(cx.ctx);
                (t.node_vtable, t.techs)
            };
            assert!(vtable != 0, "a {base} argument needs a phase-dealer before it");
            let goods = query(cx.ctx).goods;
            if base == "deal-theirs" {
                let with: Vec<i64> = (1..cq::PLAYERS)
                    .filter(|k| *k != id && turn(cx.ctx).deals.get(&(*k, id)).is_some_and(|d| !d.is_empty()))
                    .collect();
                let others: Vec<i64> = (1..cq::PLAYERS).filter(|k| *k != id).collect();
                let k = if !with.is_empty() && cx.rng.random() < 0.9 { cx.rng.choice(&with) } else { cx.rng.choice(&others) };
                let count = turn(cx.ctx).deals.get(&(k, id)).map_or(0, |d| d.len());
                let index = if count > 0 { Some(cx.rng.randrange_to(count as i64) as usize) } else { None };
                cx.ctx.set(DealPair(k, index));
            }
            let DealPair(k, index) = *cx.ctx.get::<DealPair>().expect("a deal-mine argument needs a deal-theirs before it");
            let key = if base == "deal-theirs" { (k, id) } else { (id, k) };
            let held = index.and_then(|i| turn(cx.ctx).deals.get(&key).and_then(|d| d.get(i).cloned()));
            let (end, items) = match held {
                Some(d) => d,
                None => {
                    let n = cx.rng.choice(&[0, 1, 2, 3]);
                    (turn(cx.ctx).turn, (0..n).map(|_| deal_item(cx.rng, goods, techs)).collect())
                }
            };
            let mut nodes = vec![(-1, items.len() as i64, end)];
            nodes.extend(items);
            let (head, _, _) = deal_nodes(cx, vtable, &nodes)?;
            int(head)
        }
        "deal-other" => {
            let DealPair(k, _) = *cx.ctx.get::<DealPair>().expect("a deal-other argument needs a deal-theirs before it");
            int(k)
        }
        "deal-kind" => {
            // The edge states' are the first and the last kind (a deal holds no other).
            if let Some(e) = edge {
                let kind = [0, DEAL_KINDS - 1][e];
                let deal = cx.ctx.get_or_insert_with(Deal::default);
                deal.kind = Some(kind);
                deal.held = None;
                return int(kind);
            }
            // Mostly an item of the player's deals with the other before it, whose sub-kind the next deal-sub
            // takes.
            let key = (cx.ctx.phase_id, cx.ctx.get::<PhaseOther>().map(|o| o.0));
            let held: Vec<Item> = match (key, cx.ctx.get::<Turn>()) {
                ((Some(a), Some(b)), Some(t)) => t.deals.get(&(a, b)).map_or(Vec::new(), |ds| ds.iter().flat_map(|d| d.1.iter().copied()).collect()),
                _ => Vec::new(),
            };
            let chosen = if !held.is_empty() && cx.rng.random() < 0.7 { Some(cx.rng.choice(&held)) } else { None };
            let (kind, sub) = match chosen {
                Some((kind, sub, _)) => (kind, Some(sub)),
                None => (cx.rng.randrange_to(DEAL_KINDS), None),
            };
            let deal = cx.ctx.get_or_insert_with(Deal::default);
            deal.held = sub;
            deal.kind = Some(kind);
            int(kind & M32)
        }
        "deal-sub" => {
            let goods = query(cx.ctx).goods;
            let techs = turn(cx.ctx).techs;
            let deal = cx.ctx.get_or_insert_with(Deal::default);
            let kind = deal.kind;
            // The edge states' are the least and the most its kind takes.
            if let Some(e) = edge {
                return int(deal_sub_edge(goods, techs, kind, e) & M32);
            }
            if let Some(held) = deal.held.take() {
                return int(held & M32);
            }
            int(deal_sub(cx.rng, goods, techs, kind) & M32)
        }
        "deal-good" => {
            // A good of the world: the deals' callers pass one of the goods' indexes, never none.
            let n = query(cx.ctx).goods.max(1);
            int(if edge == Some(0) { n - 1 } else { cx.rng.randrange_to(n) })
        }
        "phase-city" => {
            // A city of the world, mostly its player's.
            phase_world(cx, edge)?;
            let q = query(cx.ctx);
            let (own_city, cities) = (q.cities[q.own as usize], q.cities.clone());
            let city = if cx.rng.random() < 0.7 { own_city } else { cx.rng.choice(&cities) };
            if cx.ctx.function == "city_plague_turn" && cx.rng.random() < 0.5 {
                // The plague caps its population modifier at twelve. Include metropolitan cities with the
                // citizens their size counts.
                let population = citizens(cx, 16, city)?;
                cx.st.write(city + CITY_CITIZENS, &population);
                cx.st.write32(city + cq::CITY_CITIZENS, last_citizen(&population) + 1);
            }
            int(city)
        }
        "phase-map" | "phase-map-id" => {
            // The resources' upkeep's screen player, a person, whose resources run out through the map's
            // methods (map_resource_runs_out).
            let screen = cx.ctx.function == "world_resource_upkeep";
            if screen {
                cx.ctx.civ_world = true;
            }
            phase_world(cx, edge)?;
            resource_map(cx)?;
            if screen {
                let humans = cx.places["game"] + GAME_HUMANS;
                let v = read32(cx.st, humans) | 1 << phase_id(cx.ctx, base);
                cx.st.write32(humans, v);
            }
            int(if base == "phase-map" { cx.places["map"] } else { phase_id(cx.ctx, base) })
        }
        "phase-tech" | "phase-tech-known" | "phase-tech-costed" | "phase-prerequisite" => {
            phase_id(cx.ctx, base);
            let n = turn(cx.ctx).techs;
            if base == "phase-prerequisite" {
                // A tech's prerequisite: none or one of the world's, as the TECH records name them.
                let any = cx.rng.randrange_to(n);
                return int(match edge {
                    Some(e) => [M32, 0, n - 1][e],
                    None => [M32, any, any, any][cx.rng.randrange_to(4) as usize],
                });
            }
            if base == "phase-tech-known" {
                // One of the world's techs, for code that never takes none (the AI's value of a tech divides by
                // the turns to research it, which are none for none).
                return int(match edge {
                    Some(e) => [0, n - 1][e],
                    None => cx.rng.randrange_to(n),
                });
            }
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[1., 1., 1., 12.]),
            };
            let any = cx.rng.randrange_to(n);
            if base == "phase-tech-costed" {
                let at = if edge.is_some() { e } else { e.max(1) - 1 };
                return int([n, 0, any][at]);
            }
            int([M32, n, 0, any][e])
        }
        "phase-government" => {
            phase_id(cx.ctx, base);
            let own = edge == Some(0) || edge.is_none() && cx.rng.random() < 0.6;
            if own {
                return int(turn(cx.ctx).phase_government);
            }
            let any = cx.rng.randrange_to(GOVS);
            int([GOVS - 1, any][edge.map_or(1, |e| e - 1)])
        }
        "turn-player" => {
            make_world(cx, edge, true)?;
            let q = query(cx.ctx).clone();
            if cx.ctx.function.ends_with("_unit_strategies") {
                // The PRTO records' AI strategies, a few of the 20 that the counts keep each, and the owner's
                // units in production by strategy (player.h's units_in_production), few.
                for t in 0..q.types {
                    let bits = cx.rng.getrandbits(20) & cx.rng.getrandbits(20);
                    cx.st.write32(q.types_at + cq::TYPE_SIZE * t + TYPE_AI_STRATEGIES, bits);
                }
                let counts = choice_bytes(cx.rng, 2, &[0, 0, 0, 1, 2, 5], 32);
                cx.st.write(cx.places["players"] + cq::PLAYER_SIZE * q.owner + PLAYER_IN_PRODUCTION, &counts);
            }
            int(cx.places["players"] + cq::PLAYER_SIZE * q.owner)
        }
        "turn-culture" => {
            // The owner's culture, as the city's culture asks it of its city (city_culture.cpp), at its named
            // global and in the player: its player is the owner (player_start), and the player is mobilized
            // or not. It makes the world, whose city turn-own-city is.
            make_world(cx, edge, true)?;
            let owner = query(cx.ctx).owner;
            let mobilized = cx.rng.randrange_to(2);
            let player = cx.places["players"] + cq::PLAYER_SIZE * owner;
            cx.st.write32(player + cq::PLAYER_CULTURE + cq::CULTURE_PLAYER, owner);
            cx.st.write32(player + cq::PLAYER_MOBILIZED, mobilized);
            if let Some(&g) = cx.places.get("players_culture") {
                cx.st.write32(g + cq::PLAYER_SIZE * owner + cq::CULTURE_PLAYER, owner);
            }
            if let Some(&g) = cx.places.get("players_mobilized") {
                cx.st.write32(g + cq::PLAYER_SIZE * owner, mobilized);
            }
            int(match cx.places.get("players_culture") {
                Some(&g) => g + cq::PLAYER_SIZE * owner,
                None => cx.places["players"] + cq::PLAYER_SIZE * owner + cq::PLAYER_CULTURE,
            })
        }
        "turn-own-city" => {
            let q = cx.ctx.get::<CityQuery>().expect("a turn-own-city argument needs a turn-city's world before it");
            int(q.cities[q.own as usize])
        }
        "turn-owner" => {
            // The world's city's owner, whose yields of a tile of its area the map's yields give
            // (civ3/game/city_yields.cpp, tile_yield_at, passes the city's owner).
            // With the techs their yields ask the owner for (map_yields.cpp): each GOOD record's,
            // none or one of the world's TECH records (the editor's choice of a record or none),
            // and the WorkerJobs', of which the railroad's adds to irrigated and mined tiles. The
            // world's game knows its techs (cq::make_world's per_tech_1).
            let q = cx.ctx.get::<CityQuery>().expect("a turn-owner argument needs a turn-city's world before it").clone();
            // The world's count of TECH records where it has set one (it may have none), else the
            // count its game knows.
            let techs = match cx.st.read_word32(cx.places["scenario_tech_count"]) {
                Some(n) => n.min(cq::KNOWN),
                None => {
                    cx.st.write32(cx.places["scenario_tech_count"], cq::KNOWN);
                    cq::KNOWN
                }
            };
            let tech = |rng: &mut Random, none: f64| if techs == 0 || rng.random() < none { M32 } else { rng.randrange_to(techs) };
            let goods_at = turn(cx.ctx).goods_at;
            for i in 0..q.goods.max(1) {
                let v = tech(cx.rng, 0.4);
                cx.st.write32(goods_at + GOOD_SIZE * i + GOOD_TECH, v);
                // Its food, shields and commerce (ResourceLayout's 0x50 to 0x58), as the
                // scenarios' records have them (ranges.bin's scenario.resources[]).
                for (off, values) in [(0x50, &[0, 0, 1, 2, 4][..]), (0x54, &[0, 0, 1, 2]), (0x58, &[0, 0, 1, 2, 4, 8])] {
                    let v = cx.rng.choice(values);
                    cx.st.write32(goods_at + GOOD_SIZE * i + off, v);
                }
            }
            let mut jobs = Sparse::new((JOB_SIZE * JOBS) as usize);
            for i in 0..JOBS {
                let v = tech(cx.rng, 0.3);
                jobs.put_u32((JOB_SIZE * i + JOB_TECH) as usize, v);
            }
            let at = place_sparse(cx, &jobs)?;
            cx.st.write32(cx.places["scenario_worker_jobs"], at);
            int(q.owner)
        }
        "cult-records" => {
            // The scenario's CULT records, the default rules' as their reader leaves them, with their count and
            // the lowest's ratio and index.
            let records: Vec<Vec<u8>> =
                civ3_gen_checks::real_biq::first_file_records("CULT").iter().map(|b| civ3_gen_checks::real_biq::memory("CULT", b)).collect();
            let bytes: Vec<u8> = records.iter().flatten().copied().collect();
            let a = place(cx, &bytes)?;
            cx.st.write32(cx.places["scenario_culture_count"], records.len() as i64);
            let ratio = |r: &Vec<u8>| i32::from_le_bytes([r[0x48], r[0x49], r[0x4A], r[0x4B]]) as i64;
            let lowest = (0..records.len()).min_by_key(|k| ratio(&records[*k])).map_or(-1, |k| k as i64);
            if let Some(&s) = cx.places.get("scenario") {
                let low = if lowest >= 0 { ratio(&records[lowest as usize]) } else { 0 };
                cx.st.write32(s + 0x860, low);
                cx.st.write32(s + 0x864, lowest);
            }
            int(a)
        }
        "turn-unit-record" => {
            // A PRTO record of a turn-city's world, as the city's new unit's type is passed.
            let q = cx.ctx.get::<CityQuery>().expect("a turn-unit-record argument needs a turn-city before it");
            let (at, types) = (q.types_at, q.types);
            let t = match edge {
                Some(0) => 0,
                _ => cx.rng.randrange_to(types.max(1)),
            };
            int(at + cq::TYPE_SIZE * t)
        }
        "turn-citizens" => {
            // A city's citizens' list as a citizen is added to it: a new city's, without slots (its
            // constructor's, which its set-up adds the first to), or the city's, some of whose slots are freed
            // as its losses of people free them (city_remove_population), on the free list.
            // The list's allocations are never checked (citizen_list_add writes through them), so none fails.
            cx.ctx.allocations_hold = true;
            let city = make_world(cx, edge, true)?;
            let list = city + CITY_CITIZENS;
            if edge == Some(1) || edge.is_none() && cx.rng.random() < 0.25 {
                let vtable = read32(cx.st, list);
                cx.st.write(list, &le_words([vtable, 0, -1, 0, -1, 0]));
                return int(list);
            }
            if edge.is_none() && cx.rng.random() < 0.4 {
                let slots = read32(cx.st, list + 4);
                let last = read32(cx.st, list + 0x10);
                let (mut head, mut count) = (-1, 0);
                for i in (0..last).rev() {
                    if cx.rng.random() < 0.4 {
                        cx.st.write(slots + 8 * i, &le_words([head, 0]));
                        head = i;
                        count += 1;
                    }
                }
                cx.st.write32(list + 8, head);
                cx.st.write32(list + 0xC, count);
                // Its size, of the citizens it keeps.
                let size = read32(cx.st, city + cq::CITY_CITIZENS);
                cx.st.write32(city + cq::CITY_CITIZENS, (size - count).max(1));
            } else if edge == Some(2) || edge.is_none() && cx.rng.random() < 0.3 {
                // Every slot taken, which the add grows the list for: its capacity its last slot's.
                let last = read32(cx.st, list + 0x10);
                cx.st.write32(list + 0x14, last + 1);
            }
            int(list)
        }
        "turn-citizen" => {
            // A citizen of a turn-city's, as the cities' walks of their lists pass each one.
            let city = make_world(cx, edge, true)?;
            let slots = read32(cx.st, city + CITY_CITIZENS + 4);
            let last = read32(cx.st, city + CITY_CITIZENS + 0x10);
            let items: Vec<i64> = (0..=last).map(|i| read32(cx.st, slots + 8 * i + 4)).filter(|i| *i != 0).collect();
            match items.as_slice() {
                [] => Err(GenError::NoRoom("a turn-city whose citizens' slots are all empty".into())),
                _ => int(cx.rng.choice(&items) - CITIZEN_ITEM),
            }
        }
        "turn-city-item" => {
            // A city's list item (0x1c into it), which the city list's slot 0 is called on.
            let city = make_world(cx, edge, true)?;
            citizen_items_deletable(cx, city)?;
            int(city + 0x1C)
        }
        "turn-city-buildings" => {
            // A city's buildings (BINF, 0xa8 into it), whose improvements' age city_building_age gives by the
            // turn's date: a real scenario's time scale.
            let city = make_world(cx, edge, true)?;
            phase::real_time_scale(cx);
            // Now and then the turn whose year is 0 where the scale counts years and passes it, which the age
            // takes as 1.
            if let Some(turn) = year_zero_turn(cx) {
                if cx.rng.random() < 0.3 {
                    cx.st.write32(cx.places["game"] + 0x54, turn);
                }
            }
            int(city + 0xA8)
        }
        "turn-unit-type" => {
            // A unit type of the world's, as city_upgrade_type's callers pass a unit's or the city's order's.
            let q = cx.ctx.get::<CityQuery>().expect("a turn-unit-type argument needs a turn-city before it");
            let types = q.types.max(1);
            int(match edge {
                Some(0) => 0,
                Some(_) => types - 1,
                None => cx.rng.randrange_to(types),
            })
        }
        "turn-draftee" => {
            // What city_can_draft's callers pass: none (the city screen's button, the AI), or a citizen of the
            // city that the city screen's citizens and the domestic advisor ask of.
            let q = cx.ctx.get::<CityQuery>().expect("a turn-draftee argument needs a turn-city before it");
            let city = q.cities[q.own as usize];
            if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.4 {
                return int(0);
            }
            let slots = read32(cx.st, city + CITY_CITIZENS + 4);
            let last = read32(cx.st, city + CITY_CITIZENS + 0x10);
            let items: Vec<i64> = (0..=last).map(|i| read32(cx.st, slots + 8 * i + 4)).filter(|i| *i != 0).collect();
            match items.as_slice() {
                [] => int(0),
                _ => int(cx.rng.choice(&items) - CITIZEN_ITEM),
            }
        }
        "turn-order" => {
            // What city_order_turns's callers pass: the city's own order (the HUD's, the advisors'), or a
            // copy of an order of the world's that the AI keeps in its frame (ai_city_turn.cpp).
            let q = cx.ctx.get::<CityQuery>().expect("a turn-order argument needs a turn-city before it");
            let (city, n, types) = (q.cities[q.own as usize], q.n, q.types);
            if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.5 {
                return int(city + CITY_ORDER_ID);
            }
            let kind = cx.rng.randrange(1, 3);
            let id = cx.rng.randrange_to(if kind == 1 { n } else { types }.max(1));
            int(place(cx, &le_words([id, kind]))?)
        }
        // The kinds that take from a turn-city's world before them.
        _ => {
            let q = cx.ctx.get::<CityQuery>().unwrap_or_else(|| panic!("a {base} argument needs a turn-city before it"));
            let (x, y, n, types) = (q.x, q.y, q.n, q.types);
            int(around_city(cx, base, edge, x, y, n, types))
        }
    }
}

fn around_city(cx: &mut Cx, base: &str, edge: Option<usize>, x: i64, y: i64, n: i64, types: i64) -> i64 {
    match base {
        // A yield's kind, 0 to 2, as the callers pass.
        "turn-kind" => match edge {
            Some(e) => e as i64,
            None => cx.rng.randrange_to(KIND_EDGES),
        },
        "tile-x" => {
            let m = cx.ctx.world_map.as_ref().expect("a world's map");
            let half = m.width >> 1;
            let count = half * m.height;
            let t = match edge {
                Some(e) => [0, count - 1][e],
                None => cx.rng.randrange_to(count),
            };
            let y = t / half;
            cx.ctx.set(TileY(y));
            (t % half) * 2 + (y & 1)
        }
        "tile-y" => cx.ctx.get::<TileY>().expect("a tile-y argument needs a tile-x before it").0,
        "turn-x" | "turn-y" => {
            let centre = if base == "turn-x" { x } else { y };
            if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.3 {
                return centre & M32;
            }
            // A tile of the map around it, as the callers pass (wrapped where the map wraps).
            let m = cx.ctx.world_map.as_ref().expect("a world's map");
            let size = if base == "turn-x" { m.width } else { m.height };
            (centre + cx.rng.randrange(-3, 4)).rem_euclid(size)
        }
        "turn-order-id" => {
            // An improvement or a unit type that the world has, of either kind of order.
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[1., 1., 12.]),
            };
            let most = n.min(types).max(1);
            let any = cx.rng.randrange_to(most);
            [0, most - 1, any][e]
        }
        // turn-yield; the large ones within the recorded games' (whose yields reach about +-1.7e9), where the
        // corruption's products overflow.
        "turn-yield" => {
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[1., 1., 1., 1., 1., 1., 1., 12.]),
            };
            let any = cx.rng.randrange(1, 40);
            [0, 1, M32, 2, 100, 1 << 30, -(1 << 30) & M32, any][e]
        }
        _ => panic!("city_turn: no kind {base}"),
    }
}

/// A city that builds wealth (a building of capitalization, BLDG flags' bit 19), of few shields left or
/// more, whose owner knows a tech that halves the shields of a gold (TECH flags' 0x1000) half the time.
fn wealth(cx: &mut Cx, city: i64) {
    let q = query(cx.ctx).clone();
    if q.n == 0 || cx.rng.random() < 0.15 {
        return;
    }
    let b = cx.rng.randrange_to(q.n);
    let at = q.buildings_at + cq::BUILDING_SIZE * b + cq::BUILDING_FLAGS;
    let v = read32(cx.st, at) | 1 << 19;
    cx.st.write32(at, v);
    cx.st.write32(city + CITY_ORDER_TYPE, 1);
    cx.st.write32(city + CITY_ORDER_ID, b);
    let shields = cx.rng.choice(&[0, 1, 2, 3, 5, 40]);
    cx.st.write32(city + cq::CITY_YIELDS + 4 * 4, shields);
    let (count, records) = {
        let t = turn(cx.ctx);
        (t.tech_records_count, t.tech_records)
    };
    if count != 0 && cx.rng.random() < 0.5 {
        let tech = records + TECH_FLAGS;
        let v = read32(cx.st, tech) | 0x1000;
        cx.st.write32(tech, v);
        let known = read32(cx.st, cx.places["game"] + cq::GAME_KNOWN);
        let v = read32(cx.st, known) | 1 << q.owner;
        cx.st.write32(known, v);
    }
}

/// A worker of the city that works no tile, as one is after the city grows (city_add_population) or a
/// specialist is made a worker again (city_reset_specialists).
fn idle_worker(cx: &mut Cx, city: i64) {
    let slots = read32(cx.st, city + CITY_CITIZENS + 4);
    let last = read32(cx.st, city + CITY_CITIZENS + 0x10);
    let mut workers = Vec::new();
    for i in 0..=last {
        let item = read32(cx.st, slots + 8 * i + 4);
        if item == 0 {
            continue;
        }
        let z = item - CITIZEN_ITEM;
        let resisting = cx.st.read_written(z + 0x20, 1).map_or(1, |b| b[0]) != 0;
        if !resisting && read32(cx.st, z + 0x13C) == 0 {
            workers.push(z);
        }
    }
    if !workers.is_empty() {
        let z = cx.rng.choice(&workers);
        cx.st.write(z + 0x21, &[0]);
    }
}

/// Every player's wars, both ways, the barbarians' with all (invariants::wars), its war weariness toward
/// each (Player's unknown_cb0: below 0, small or past the thresholds of 30, 60 and 120), and its id its index,
/// at the players and their named globals, for the war's happiness and unhappiness; and the governments' kinds
/// of war weariness (GOVT's 0x1e4: none, some or a democracy's whole size, the editor's three).
fn war_world(cx: &mut Cx) {
    let governments = turn(cx.ctx).governments;
    for i in 0..GOVS {
        let v = cx.rng.choice(&[0, 1, 2]);
        cx.st.write32(governments + GOV_SIZE * i + GOV_WAR_WEARINESS, v);
    }
    let players = cx.places["players"];
    let wars = invariants::wars(cx.rng, 0.4, invariants::PLAYERS);
    for j in 0..invariants::PLAYERS {
        let base = players + cq::PLAYER_SIZE * j as i64;
        let weariness = choice_bytes(cx.rng, 4, &[0, 0, 1, 19, 30, 31, 45, 61, 100, 121, 2000, -1, -5], 32);
        let id = le_words([j as i64]);
        for (off, named, data) in [(PLAYER_AT_WAR, "players_at_war", &wars[j][..]), (PLAYER_WEARINESS, "players_unknown_cb0", &weariness[..]), (cq::PLAYER_ID.0, "players_id", &id[..])] {
            cx.st.write(base + off, data);
            if let Some(&g) = cx.places.get(named) {
                cx.st.write(g + cq::PLAYER_SIZE * j as i64, data);
            }
        }
    }
}

/// What the city's destructor ends of it beyond the turn's world: its citizens' list items' slot 0
/// (their deleting destructor, which it calls with 1 for each slot up to the list's capacity) a
/// callback, as the citizen's own is tested apart; and every city's timers' storage, of one per
/// building, as city_base_construct sizes it.
fn citizen_items_deletable(cx: &mut Cx, city: i64) -> R<()> {
    let q = query(cx.ctx).clone();
    for k in &q.cities {
        let at = place(cx, &vec![0u8; (4 * q.n.max(1)) as usize])?;
        cx.st.write(k + CITY_TIMERS, &le_words([at, at + 4 * q.n.max(1), at + 4 * q.n.max(1)]));
    }
    let entry = cx.guests["thiscall1"].entry();
    let vtable = place(cx, &le_words([entry]))?;
    let slots = read32(cx.st, city + CITY_CITIZENS + 4);
    let capacity = read32(cx.st, city + CITY_CITIZENS + 0x14);
    if slots == 0 {
        return Ok(());
    }
    for i in 0..capacity {
        let item = read32(cx.st, slots + 8 * i + 4);
        if item != 0 {
            cx.st.write32(item, vtable);
        }
    }
    Ok(())
}

/// Its buildings that make units veterans (BLDG flags' bits 1, 17 and 18, for land, sea and air) and that
/// make units (bit 30, of a PRTO record or none, every 1 to 5 turns, with the GOOD records they need or none),
/// and its timers toward their units (city.h's `timers`, a vector of one per building), as a game's.
fn unit_buildings(cx: &mut Cx, city: i64) -> R<()> {
    let q = query(cx.ctx).clone();
    for b in 0..q.n {
        let at = q.buildings_at + cq::BUILDING_SIZE * b;
        let mut flags = read32(cx.st, at + cq::BUILDING_FLAGS);
        for bit in [1, 17, 18, 30] {
            if cx.rng.random() < 0.3 {
                flags |= 1 << bit;
            }
        }
        cx.st.write32(at + cq::BUILDING_FLAGS, flags);
        let unit = if cx.rng.random() < 0.15 { M32 } else { cx.rng.randrange_to(q.types.max(1)) };
        cx.st.write32(at + cq::BUILDING_UNIT_PRODUCED, unit);
        cx.st.write32(at + cq::BUILDING_UNIT_FREQUENCY, cx.rng.choice(&[1, 2, 5]));
        let r = |rng: &mut Random| if rng.random() < 0.6 || q.goods == 0 { M32 } else { rng.randrange_to(q.goods) };
        let resources = [r(cx.rng), r(cx.rng)];
        cx.st.write(at + cq::BUILDING_REQUIRED_RESOURCES, &le_words(resources));
    }
    let timers: Vec<i64> = (0..q.n.max(1)).map(|_| cx.rng.choice(&[0, 0, 1, 4])).collect();
    let at = place(cx, &le_words(timers))?;
    cx.st.write(city + CITY_TIMERS, &le_words([at, at + 4 * q.n, at + 4 * q.n]));
    Ok(())
}

/// A word of the map's, which make_args writes over the map global's.
pub fn set_map_word(ctx: &mut Ctx, w: i64, v: i64) {
    match ctx.map_words.iter_mut().find(|e| e.0 == w) {
        Some(e) => e.1 = v,
        None => ctx.map_words.push((w, v)),
    }
}

/// Another civilization at war with the player, neither of them with a city, each surviving on its settlers alone (a
/// player without a city, a unit that founds one or, in regicide, a king leaves the game: player_end.cpp's
/// check_elimination): the war that the original's weighing of peace divides by their cities in (0x00439107's idiv of
/// player_peace_value, unguarded where its next division guards one count), which crashes the game; the crash test's
/// states (overrides.toml's crash_args).
fn cityless_war(cx: &mut Cx, edge: Option<usize>) -> R<Val> {
    let id = phase_id(cx.ctx, "cityless-war-other");
    let others: Vec<i64> = (1..cq::PLAYERS).filter(|j| *j != id).collect();
    let other = match edge {
        Some(e) => [others[0], others[others.len() - 1]][e],
        None => cx.rng.choice(&others),
    };
    cx.ctx.set(PhaseOther(other));
    cx.ctx.set(CitylessWar);
    // Their cities out of the list (as the start-race's of a player that has none yet), and the world's other cities
    // of theirs another player's: a player's count of cities is the list's at least (invariants::players).
    let third = (1..cq::PLAYERS).find(|j| *j != id && *j != other).unwrap_or(0);
    if let Some(&list) = cx.places.get("city_list")
        && let (Some(slots), Some(last)) = (cx.st.read_word32(list + LIST_SLOTS), cx.st.read_word32(list + LIST_LAST))
    {
        for i in 0..=last.min(0x2000) {
            let Some(item) = cx.st.read_word32(slots + 8 * i + 4).filter(|v| *v != 0) else { continue };
            let owner = cx.st.read_written(item - cq::CITY_ITEM + cq::CITY_OWNER, 1).map(|b| i64::from(b[0]));
            if owner == Some(id) || owner == Some(other) {
                cx.st.write32(slots + 8 * i + 4, 0);
            }
        }
    }
    let named: Vec<i64> = cx.st.objects.iter().filter(|(kind, _)| *kind == "city").map(|(_, c)| *c).collect();
    for c in named {
        let owner = cx.st.read_written(c + cq::CITY_OWNER, 1).map(|b| i64::from(b[0]));
        if owner == Some(id) || owner == Some(other) {
            cx.st.write(c + cq::CITY_OWNER, &[third as u8]);
        }
    }
    let players = cx.places["players"];
    for (a, b) in [(id, other), (other, id)] {
        cx.st.write(players + cq::PLAYER_SIZE * a + worlds::PLAYER_AT_WAR + b, &[1]);
        if let Some(&g) = cx.places.get("players_at_war") {
            cx.st.write(g + cq::PLAYER_SIZE * a + b, &[1]);
        }
        cx.st.write32(players + cq::PLAYER_SIZE * a + worlds::PLAYER_CITY_COUNT, 0);
        if let Some(&g) = cx.places.get("players_city_count") {
            cx.st.write32(g + cq::PLAYER_SIZE * a, 0);
        }
    }
    int(other)
}

/// No war between two players without cities where a test runs the AI's weighing of peace (PEACE_COPY), but its crash
/// test's (cityless_war): the original divides by their cities there and crashes (player_peace_value's 0x00439107),
/// which the crash test checks; the others' states are the game's that run on. After the worlds and their
/// invariants, which give a player at least the list's cities (invariants::players): the war's both ways, at the
/// players and their copy.
fn no_cityless_war(ph: &mut Phase) -> civ3_gen::harness::GenResult {
    let cx = &mut *ph.cx;
    if !cx.guests.contains_key(civ3_gen_stubs::marks::unit_move::PEACE_COPY) || cx.ctx.get::<CitylessWar>().is_some() {
        return Ok(());
    }
    let players = cx.places["players"];
    let war_copy = cx.places.get("players_at_war").copied();
    let count_copy = cx.places.get("players_city_count").copied();
    let cities = |cx: &mut Cx, k: i64| {
        let own = cx.st.read_word32(players + cq::PLAYER_SIZE * k + worlds::PLAYER_CITY_COUNT);
        let copy = count_copy.and_then(|g| cx.st.read_word32(g + cq::PLAYER_SIZE * k));
        [own, copy].into_iter().flatten().any(|n| n as i32 != 0)
    };
    for a in 1..32i64 {
        for b in a + 1..32i64 {
            if cities(cx, a) || cities(cx, b) {
                continue;
            }
            for (x, y) in [(a, b), (b, a)] {
                for base in [Some(players + worlds::PLAYER_AT_WAR), war_copy].into_iter().flatten() {
                    let at = base + cq::PLAYER_SIZE * x + y;
                    if cx.st.read_written(at, 1).is_some_and(|w| w[0] != 0) {
                        cx.st.write(at, &[0]);
                    }
                }
            }
        }
    }
    Ok(())
}

/// A world of cityless_war's, which the hooks that keep such a war out of the other worlds leave alone.
pub struct CitylessWar;

fn phase_other(cx: &mut Cx, edge: Option<usize>) -> R<Val> {
    // Another civilization, or the player itself where a query checks for it. The barbarians are never a
    // diplomatic target.
    let id = phase_id(cx.ctx, "phase-other");
    let others: Vec<i64> = (1..cq::PLAYERS).filter(|j| *j != id).collect();
    let itself = if id != 0 { id } else { others[0] };
    if let Some(e) = edge {
        return int([itself, others[others.len() - 1]][e]);
    }
    let other = if cx.rng.random() < 0.85 { cx.rng.choice(&others) } else { itself };
    cx.ctx.set(PhaseOther(other));
    if cx.ctx.function == "player_ai_warn_intruder" {
        if cx.rng.random() < 0.5 {
            // The warning is to a person (it does nothing for an AI): the other one a human player's half the
            // time.
            let humans = cx.places["game"] + GAME_HUMANS;
            let v = read32(cx.st, humans) | 1 << other;
            cx.st.write32(humans, v);
        }
        let q = query(cx.ctx);
        let (types_at, types) = (q.types_at, q.types);
        if types_at != 0 {
            // Intruders of the kinds real rules have: now and then one whose nationality is hidden (ability
            // 0x11, a privateer's) and one without an attack, a defence or a bombard (a worker's), which the
            // warning weighs apart.
            for i in 0..types {
                let at = types_at + TYPE_SIZE * i;
                let r = cx.rng.random();
                if r < 0.2 {
                    let v = read32(cx.st, at + 0x88) | 1 << 0x11;
                    cx.st.write32(at + 0x88, v);
                } else if r < 0.4 {
                    for off in [0x48, 0x58, 0x60] {
                        cx.st.write32(at + off, 0);
                    }
                }
            }
        }
    }
    int(other)
}

fn phase_rival(cx: &mut Cx, edge: Option<usize>) -> R<Val> {
    let p = phase_id(cx.ctx, "phase-rival");
    let others: Vec<i64> = (1..cq::PLAYERS).filter(|j| *j != p).collect();
    let q = match edge {
        Some(e) => [others[0], others[others.len() - 1]][e],
        None => cx.rng.choice(&others),
    };
    cx.ctx.set(PhaseOther(q));
    if cx.ctx.function == "player_ai_peace_terms" && cx.rng.random() < 0.8 {
        // The war its terms end, which the diplomacy screen asks them in, mostly with no wait left, and each
        // side's capital where it has a city: sparse worlds seldom have all three.
        let wait = cx.rng.choice(&[0, 0, 0, 3]);
        for (who, other) in [(p, q), (q, p)] {
            let player = cx.places["players"] + cq::PLAYER_SIZE * who;
            for (off, named, value, size) in [(PLAYER_AT_WAR, "players_at_war", 1, 1), (PLAYER_BB0, "players_unknown_bb0", wait, 4)] {
                cx.st.write_le(player + off + size * other, value, size as usize);
                if let Some(&g) = cx.places.get(named) {
                    cx.st.write_le(g + cq::PLAYER_SIZE * who + size * other, value, size as usize);
                }
            }
        }
        let query = query(cx.ctx).clone();
        for who in [p, q] {
            if let Some(own) = query.listed.iter().copied().find(|c| query.city_owners[*c as usize] == who) {
                cq::set_player(cx, who, cq::PLAYER_CAPITAL, own);
            }
        }
    }
    if cx.ctx.function == "player_propose_treaties" && cx.rng.random() < 0.7 {
        // Three established civilizations: two potential partners, one already at war with a third. Random
        // sparse worlds seldom leave an eligible enemy after all the diplomacy gates.
        let enemy = (1..cq::PLAYERS).find(|j| *j != p && *j != q).expect("a third civilization");
        let game = cx.places["game"];
        cx.st.write32(game + cq::GAME_PLAYER_BITS, (1 << cq::PLAYERS) - 1);
        players_less_one(cx);
        let goods = query(cx.ctx).goods.max(1);
        for who in 1..cq::PLAYERS {
            let player = cx.places["players"] + cq::PLAYER_SIZE * who;
            for other in 1..cq::PLAYERS {
                let war = i64::from(who == p && other == enemy || who == enemy && other == p);
                let met = i64::from(who != other);
                for (off, named, value, size) in [
                    (PLAYER_AT_WAR, "players_at_war", war, 1),
                    (PLAYER_CONTACT, "players_contact", met, 4),
                    (PLAYER_EMBASSY, "players_embassy", met, 1),
                    (PLAYER_TREATIES, "players_treaties", 0, 4),
                    (PLAYER_ALLIANCES, "players_alliances", 0, 4),
                    (PLAYER_EMBARGOES, "players_embargoes", 0, 4),
                    (PLAYER_BB0, "players_unknown_bb0", 0, 4),
                ] {
                    cx.st.write_le(player + off + size * other, value, size as usize);
                    if let Some(&g) = cx.places.get(named) {
                        cx.st.write_le(g + cq::PLAYER_SIZE * who + size * other, value, size as usize);
                    }
                }
            }
            let trades = read32(cx.st, player + PLAYER_TRADES);
            cx.st.write(trades, &vec![0; (TRADE_BY_GOOD * goods) as usize]);
        }
        let (count, records) = {
            let t = turn(cx.ctx);
            (t.tech_records_count, t.tech_records)
        };
        if count != 0 {
            let tech = records + TECH_FLAGS;
            let v = read32(cx.st, tech) | 0xF00;
            cx.st.write32(tech, v);
            let known = read32(cx.st, game + cq::GAME_KNOWN);
            let v = read32(cx.st, known) | 1 << p | 1 << q;
            cx.st.write32(known, v);
        }
    }
    int(q)
}

pub fn module() -> Module {
    let worlds = TURN_WORLDS.len() as i64;
    let turn = |base| KindDecl::new(base, worlds).guests(TURN_GUESTS).wide();
    let phase = |base, edges| KindDecl::new(base, edges).guests(PHASE_GUESTS).wide();
    let plain = |base, edges| KindDecl::new(base, edges).wide();
    Module {
        name: "city_turn",
        kinds: vec![
            turn("turn-city"),
            turn("turn-city-owner"),
            turn("metropolis-city"),
            turn("turn-city-improvement"),
            turn("turn-city-unit"),
            turn("turn-mobilizing-city"),
            turn("turn-trade-net"),
            turn("turn-player"),
            turn("turn-citizen"),
            KindDecl::new("turn-citizens", 3).guests(TURN_GUESTS).wide(),
            turn("turn-culture"),
            plain("turn-own-city", 1),
            plain("turn-owner", 1),
            plain("turn-city-id", 2),
            plain("turn-good", 2),
            plain("turn-city-slot", 2),
            plain("turn-unit-record", 2),
            plain("cult-records", 1),
            plain("turn-kind", KIND_EDGES),
            plain("turn-x", 2),
            plain("turn-y", 2),
            plain("tile-x", 2),
            plain("tile-y", 1),
            plain("turn-yield", YIELD_EDGES),
            plain("turn-order-id", ORDER_EDGES),
            plain("turn-order", 2),
            plain("turn-draftee", 2),
            plain("turn-unit-type", 2),
            turn("turn-city-item"),
            turn("turn-city-buildings"),
            phase("phase-player", PHASE_EDGES),
            phase("phase-id", PHASE_EDGES),
            plain("phase-government", GOVERNMENT_EDGES),
            plain("phase-tech", TECH_EDGES),
            plain("phase-prerequisite", 3),
            plain("phase-tech-known", 2),
            plain("phase-tech-costed", TECH_EDGES - 1),
            phase("phase-main-screen", PHASE_EDGES),
            phase("phase-retire-screen", PHASE_EDGES),
            phase("phase-city", PHASE_EDGES),
            KindDecl::new("phase-map", PHASE_EDGES).guests(MAP_GUESTS).wide(),
            KindDecl::new("phase-map-id", PHASE_EDGES).guests(MAP_GUESTS).wide(),
            phase("phase-diplomat", PHASE_EDGES),
            plain("phase-other", OTHER_EDGES),
            plain("cityless-war-other", 2),
            plain("phase-rival", 2),
            plain("un-candidates", 2),
            plain("goal-reached", 2),
            KindDecl::new("turn-panels", 1).guests(PANEL_GUESTS).wide(),
            plain("end-labels", 1),
            plain("turn-labels", 1),
            phase("phase-reviewer", PHASE_EDGES),
            phase("phase-meetings", PHASE_EDGES),
            plain("start-race", 2),
            phase("phase-dealer", PHASE_EDGES),
            plain("deal-list", 1),
            plain("deal-kind", DEAL_KIND_EDGES),
            plain("deal-sub", DEAL_SUB_EDGES),
            plain("deal-good", DEAL_GOOD_EDGES),
            phase("phase-palace", PHASE_EDGES),
            plain("destroyed-player", 1),
            plain("destroyed-killer", 2),
            plain("deal-theirs", 1),
            plain("deal-mine", 1),
            plain("deal-other", 1),
            KindDecl::new("triple-list", 1).guests(TRIPLE_GUESTS).wide(),
            plain("triple-node", 1),
            phase("phase-negotiator", PHASE_EDGES),
            phase("phase-valuer", PHASE_EDGES),
            plain("trade-list", TRADE_EDGES),
            plain("phase-good", 2),
            plain("phase-deal-sum", 3),
            plain("phase-city-id", 2),
            plain("phase-unit-id", 2),
            plain("phase-building", 2),
            plain("phase-unit-type", 2),
            phase("phase-unit", 2),
            plain("offer-list", TRADE_EDGES),
            phase("phase-greeter", PHASE_EDGES),
            phase("phase-embargoer", PHASE_EDGES),
            phase("phase-proposer", PHASE_EDGES),
            phase("phase-builder", PHASE_EDGES),
            phase("phase-cities-rush", PHASE_EDGES),
            phase("phase-auto", PHASE_EDGES),
            phase("phase-culture", PHASE_EDGES),
            phase("phase-spawner", PHASE_EDGES),
            KindDecl::new("player-hash", 3),
            phase("phase-trader", PHASE_EDGES),
            phase("trader-screen", PHASE_EDGES),
            phase("phase-spy", PHASE_EDGES),
            plain("espionage-mission", SPY_EDGES),
            plain("espionage-choice", 1),
            plain("spy-owner", 1),
            plain("spy-city-id", 2),
            plain("spy-target", 3),
            plain("spy-target-asks", 3),
            plain("victory-setup", 4),
            plain("spy-screen", 2),
            phase("phase-spy-player", PHASE_EDGES),
            phase("espionage-screen", PHASE_EDGES),
            plain("deal-tech-out", 2),
            plain("deal-value", 2),
            plain("turn-faces", 1),
        ],
        looping: Some(Loop::First(FIRST)),
        value: Some(value),
        hooks: vec![
            Hook {
                slot: "settle",
                when: |_, _| true,
                run: |p| {
                    if p.cx.ctx.get::<PhasePlayer>().is_some() {
                        phase::settle_governments(p.cx.st, p.cx.places);
                        if p.cx.ctx.function == "player_do_production_phase" {
                            phase::settle_spies(p.cx.st, p.cx.places["players"]);
                        }
                    }
                    Ok(())
                },
            },
            Hook { slot: "map_cities", when: |name, _| name == "tile_set_flags", run: listed_citizens },
            // Whole cities where a test copies what reads a city whole: its razing and its citizens' removal (their
            // list at 0xdc and the city's fields past a short city's), before any world places a city.
            Hook {
                slot: "rules",
                when: |_, _| true,
                run: |p| {
                    use civ3_gen_stubs::marks::unit_move::{POPULATION_COPY, RAZE_COPY};
                    if p.cx.guests.contains_key(POPULATION_COPY) || p.cx.guests.contains_key(RAZE_COPY) {
                        p.cx.ctx.set(cq::WholeCities);
                    }
                    Ok(())
                },
            },
            Hook { slot: "map_cities", when: |_, _| true, run: destroy_world },
            Hook { slot: "map_cities", when: |_, _| true, run: improvement_world },
            Hook { slot: "map_cities", when: |_, _| true, run: founding_city_world },
            Hook { slot: "settle", when: |_, _| true, run: no_cityless_war },
            Hook { slot: "map_cities", when: |_, _| true, run: raze_world },
            Hook { slot: "map_cities", when: |_, _| true, run: population_world },
        ],
        copies: vec![
            CopyRule { slot: "territory", names: &[], bases: &["phase-map", "phase-map-id"] },
            CopyRule { slot: "civ", names: CIV_NAMES, bases: CIV_COPYING },
            CopyRule { slot: "hash", names: &HASH_COPIED, bases: &["phase-auto", "player-hash"] },
        ],
        ..Module::default()
    }
}
