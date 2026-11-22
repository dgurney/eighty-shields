//! The commands (civ3/game/unit_commands.cpp). Core registers the kinds among its
//! combined ones, whose edge cases combine:
//!
//! - command-unit: a unit of a world of units and cities (city_queries' city-world-units, around
//!   unit_queries' query-unit), with what the commands read made as the game makes it: its types' telepad
//!   and stealth lists (a few types each, or none), the types they are strategies of and their ranges and
//!   bombard ranges; the units as large as the game's, with their animation's unknown_24; its moves used
//!   mostly few, its great leader's kind, its captive's race mostly none, its vtable callbacks' (its AI's
//!   liking of a telepad, unit_count_2c, and its clearing of its orders, thiscall0); the nearest city
//!   find_nearest_city's stub gives (the world's own) with its steps and distance; the players' cities,
//!   armies, gold, treaties and wars, the game's flags, difficulty and human players, the techs the players
//!   know with their flags, the worker jobs' techs, the rules' cities per army and upgrade cost, the GAME
//!   section's capture-any-flag flag, and the airbases' list whose objects the tiles' buildings name, their
//!   airlift byte set now and then. The unit's tile now and then has an airfield and a city of the world, and
//!   the units on it are mostly its owner's;
//! - command: an action the check knows (COMMANDS), mostly one of the unit's type's, as the game's callers
//!   pass;
//! - type-action: an action unit_type_has_action's five calls ask about (ASKED_ACTIONS);
//! - command-x, command-y: a target: mostly the unit's place, a unit's around it or the city's, else the map's
//!   first column or any tile of it;
//! - command-target: another unit of the world, mostly one on its tile or around it, else none or the unit
//!   itself; command-carried, the same but never none (a unit a telepad would carry); command-actor, the unit of a
//!   command's helper: mostly the world's own, else one on its tile or around it, never none;
//! - command-city: the world's city near the unit, the city on its tile, or none (the check's own look-up);
//! - command-list, command-list-int: a unit type's list of ints (IntList), a few or none, and an int, mostly
//!   one in it;
//! - command-type: a unit type: mostly the unit's, else another of the world's; and the game's popup form that
//!   get_popup_form's stub gives (marks::city_turn::POPUP_FORM), as unit_move's world has it, whose popups tell of
//!   the upgrade of all of a type's units.
//!
//! The kinds but the first need it first among the arguments (ecx, or x), but for command and the lists, which
//! need none.

use crate::city_queries::{self as cq, CityQuery, Table};
use crate::unit_queries::{self as uq, Query, UnitRules};
use crate::{le_words, pick, place, place_sparse, read32, slots};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::random::Random;
use civ3_gen::state::{Placed, Sparse, State, Where};
use civ3_gen_checks::{invariants, ranges};
use civ3_gen_core::make_args::COMMAND_WORLDS;
use civ3_gen_core::registry::{Hook, KindDecl, Loop, Module, Phase};
use civ3_gen_stubs::marks::city_turn::{NEAREST_CITY, POPUP_FORM};
use civ3_gen_world::cx::Cx;
use std::sync::LazyLock;

// The unit types' fields that the commands read (biq/unit_type.h).
pub const TYPE_SIZE: i64 = 0x138;
// The abilities (civ3/game/unit_moves.cpp, unit_commands.cpp): amphibious, a captive's.
const AMPHIBIOUS: i64 = 6;
const CAPTIVE: i64 = 0xD;
const TYPE_STRATEGIES: i64 = 0x8C;
pub const TYPE_RANGE: i64 = 0x64;
pub const TYPE_ACTIONS: i64 = 0xA8;
pub const TYPE_BASE: i64 = 0xA0;
pub const TYPE_TELEPAD_RANGE: i64 = 0xD8;
pub const TYPE_BUILDING_TELEPADS: i64 = 0x110;
pub const TYPE_BOMBARD_RANGE: i64 = 0x4C;
pub const TYPE_AIR_DEFENCE: i64 = 0x134;
pub const TYPE_TELEPADS: i64 = 0xDC;
pub const TYPE_STEALTH: i64 = 0xF8;
pub const TYPE_MOVEMENT: i64 = 0x70;
// An IntList: its first field, count, and the vector's first, last and end.
const LIST_COUNT: i64 = 0x04;
const LIST_FIRST: i64 = 0x0C;
const LIST_LAST: i64 = 0x10;
const LIST_END: i64 = 0x14;
// The unit's (unit.h): its vtable, moves used, leader kind, captive's race and container.
const UNIT_VTABLE: i64 = 0x00;
const UNIT_MOVES: i64 = 0x50;
const UNIT_KIND: i64 = 0x1F4;
const UNIT_CAPTIVE_RACE: i64 = 0x1EC;
const UNIT_SLOTS: i64 = 0x70 / 4;
const UNIT_ANIMATION_24: i64 = 0x27C + 0x24;
const ANIMATION_24: [i64; 16] = [1, 1, 2, 3, 4, 6, 7, 8, 10, 12, 13, 14, 15, 16, 17, 18];
const AI_LIKES_SLOT: i64 = 0x2C;
const CLEAR_ORDERS_SLOT: i64 = 0x68;
const TELEPORT_SLOT: i64 = 0x50;
// The players' fields the commands read, by their named globals.
const PLAYER_SIZE: i64 = 0x20E4;
// Their treaties (a dword by other) and wars (a byte by other).
const PLAYER_TREATIES: i64 = 0xF30;
const PLAYER_AT_WAR: i64 = 0xD30;
// Its scientific age and the turn it ends, and its tiles discovered.
const PLAYER_SCIENCE_AGE: i64 = 0x15D0;
const PLAYER_TILES_DISCOVERED: i64 = 0xA8;
const PLAYERS: i64 = 4;
// The game's flags, difficulty, human players and techs' masks (game.h).
pub const GAME_FLAGS: i64 = 0x24;
pub const GAME_DIFFICULTY: i64 = 0x2C;
pub const GAME_HUMANS: i64 = 0x64;
pub const GAME_KNOWN: i64 = 0x4F4;
pub const TECHS: i64 = 8;
pub const TECH_SIZE: i64 = 0x74;
pub const TECH_FLAGS: i64 = 0x68;
// The worker jobs (TFRM, 0x74 bytes) and their techs.
const JOBS: i64 = 13;
const JOB_SIZE: i64 = 0x74;
const JOB_TECH: i64 = 0x48;
// The airbases' list (id_list.h) and its objects, whose byte at 0x30 is the airlift's of the turn.
const AIRBASES: i64 = 8;
const AIRBASE_SIZE: i64 = 0x34;
const AIRBASE_AIRLIFTED: i64 = 0x30;
const ITEM: i64 = 0x1C;
// A tile's overlays (map.h), its airfield's bit, and its building's id.
const TILE_OVERLAYS: i64 = 0x28;
const AIRFIELD: i64 = 1 << 29;
const TILE_BUILDING: i64 = 0x1C;
pub const TILE_CITY: i64 = 0x1A;
const COMMAND_EDGES: i64 = 6;
// A city's order: its record and its kind (city.h).
const CITY_ORDER: i64 = 0x4C;
// The reached mark of a unit type's telepads and their range.
pub const TELEPADS: Placed = Placed("unit-type-telepads");
// The tests of a city's teleports, which take a city of the command world (city_telepads).
const TELEPORT_TESTS: [&str; 2] = ["city_can_teleport", "city_count_teleport"];
const TELEPORTED: Placed = Placed("city-teleported");
const FIRST: &[&str] = &["command-unit", "command-list"];
pub const COMMAND_GUESTS: &[(&str, Option<i64>)] =
    &[("hash_key_index", None), ("thiscall1", None), ("thiscall3", None), ("thiscall0", None), ("unit_count_2c", None), ("thiscall6", None)];
pub const COMMAND_TYPE_GUEST: &[(&str, Option<i64>)] = &[("thiscall6", None)];
// unit_type_has_action's actions, as its five calls pass them.
const ASKED_ACTIONS: [i64; 4] = [0x10000004, 0x10000020, 0x10008000, 0x30000010];
// The game's popup form's (city_turn's POPUP_SLOTS and POPUP_TEXT): its vtable's slots and text method.
pub const POPUP_SLOTS: i64 = 0x5E;
pub const POPUP_TEXT: i64 = 0x170;
// The global of the nearest city's distance.
pub const NEAREST_DISTANCE: &str = "nearest_city_distance";

/// The actions the check knows, by word (UnitType::Actions).
pub static COMMANDS: LazyLock<Vec<i64>> = LazyLock::new(|| {
    let mut all: Vec<i64> = (0..7).map(|b| 1 << b).collect();
    all.extend([1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200, 0x8000, 0x100000, 0x200000].map(|b: i64| 0x10000000 | b));
    all.extend((0..17).map(|b| 0x20000000 | 1 << b));
    all.extend((0..5).map(|b| 0x30000000 | 1 << b));
    all.extend((0..17).map(|b| 0x40000000 | 1 << b));
    all
});

/// The world's city.
pub struct Command {
    pub city: i64,
}
/// The command's target.
struct Target((i64, i64));
/// The command's list.
struct IntList(Vec<i64>);

/// An IntList at `at` holding `ints` in a vector of its own; with `mark`, a list that real games never had but
/// the game reaches so (the name of its reached mark, `mark_reached`).
pub fn int_list(cx: &mut Cx, at: i64, ints: &[i64], mark: Option<Placed>) -> Result<(), GenError> {
    // An empty list's vector has no block (as the reset leaves it).
    let first = if ints.is_empty() { 0 } else { place(cx, &le_words(ints.iter().copied()))? };
    if let Some(mark) = mark {
        ranges::reached(cx.st, Where::Address(at), mark, 0x18);
    }
    let end = first + 4 * ints.len() as i64;
    cx.st.write32(at, 1);
    cx.st.write32(at + LIST_COUNT, ints.len() as i64);
    cx.st.write32(at + LIST_FIRST, first);
    cx.st.write32(at + LIST_LAST, end);
    cx.st.write32(at + LIST_END, end);
    Ok(())
}

fn type_list(rng: &mut Random, n: i64) -> Vec<i64> {
    let count = rng.choice(&[0, 0, 1, 2, 3]);
    (0..count).map(|_| rng.randrange_to(n)).collect()
}

/// The world's unit types' lists, strategies and ranges.
pub fn types(cx: &mut Cx, r: UnitRules) -> Result<(), GenError> {
    let n = r.n;
    for t in 0..n {
        let at = r.types + TYPE_SIZE * t;
        // Its telepads and their range: real games' rules have none, but the PRTO record holds them, which a
        // scenario's file gives (unit_type_read).
        let telepads = type_list(cx.rng, n);
        int_list(cx, at + TYPE_TELEPADS, &telepads, (!telepads.is_empty()).then_some(TELEPADS))?;
        let stealth = type_list(cx.rng, n);
        int_list(cx, at + TYPE_STEALTH, &stealth, None)?;
        let base = if cx.rng.random() < 0.7 { M32 } else { cx.rng.randrange_to(n) };
        cx.st.write32(at + TYPE_BASE, base);
        let range = cx.rng.choice(&[0, 0, 1, 2, 5]);
        cx.st.write32(at + TYPE_TELEPAD_RANGE, range);
        if range != 0 {
            ranges::reached(cx.st, Where::Address(at + TYPE_TELEPAD_RANGE), TELEPADS, 4);
        }
        // The operational range: mostly small, else up to what the AI's walks of the tiles in range end in.
        let range = if cx.rng.random() < 0.95 { cx.rng.choice(&[0, 0, 1, 3, 8]) } else { cx.rng.randrange_to(20) };
        cx.st.write32(at + TYPE_RANGE, range);
        // Its bombard range, which a bombard's command asks (real games' 0 to 6).
        let bombard = cx.rng.choice(&[0, 0, 0, 1, 2, 4, 6]);
        cx.st.write32(at + TYPE_BOMBARD_RANGE, bombard);
        // And its air defence, which an interception's message asks (0 to 4).
        let air = cx.rng.choice(&[0, 0, 0, 1, 2, 3, 4]);
        cx.st.write32(at + TYPE_AIR_DEFENCE, air);
    }
    Ok(())
}

/// A vtable's seven slots of a player's table, its key_index a callback (city_queries').
fn table_vtable(cx: &mut Cx) -> Result<i64, GenError> {
    let entry = cx.guests["hash_key_index"].entry();
    let words: Vec<i64> = (0..7).map(|k| if k == 6 { entry } else { cx.rng.getrandbits(32) }).collect();
    place(cx, &le_words(words))
}

/// The commands' world (the module's doc), and its unit.
/// The players' treaties and wars, both ways and none with itself (invariants::relations), which a command against
/// another's unit asks, and a move's confirmation of a war (unit_confirm_war).
pub fn relations(cx: &mut Cx) {
    let treaties = invariants::mutual(cx.rng, &mut |rng| rng.choice(&[0, 0, 1, 4, 5, 2]), 32, 0, None, 0);
    let wars = invariants::wars(cx.rng, 1.0 / 3.0, invariants::PLAYERS);
    let wars_i64: Vec<Vec<i64>> = wars.iter().map(|r| r.iter().map(|v| *v as i64).collect()).collect();
    let rows: Vec<usize> = (0..PLAYERS as usize).collect();
    let at_players = cx.places["players"];
    invariants::toward(cx.st, at_players, PLAYER_TREATIES, &treaties, &rows, 4);
    invariants::toward(cx.st, at_players, PLAYER_AT_WAR, &wars_i64, &rows, 1);
    let (treaties_at, wars_at) = (cx.places.get("players_treaties").copied(), cx.places.get("players_at_war").copied());
    for k in 0..PLAYERS {
        let off = PLAYER_SIZE * k;
        let row = le_words(treaties[k as usize].iter().copied());
        cx.st.write(at_players + off + PLAYER_TREATIES, &row);
        if let Some(g) = treaties_at {
            cx.st.write(g + off, &row);
        }
        cx.st.write(at_players + off + PLAYER_AT_WAR, &wars[k as usize]);
        if let Some(g) = wars_at {
            cx.st.write(g + off, &wars[k as usize]);
        }
    }
}

pub fn make_world(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let city = cq::make_world(cx, None, true)?;
    let q = cx.ctx.get::<Query>().expect("the world just made").clone();
    let r = *cx.ctx.get::<UnitRules>().expect("the world just made");
    let city_query = cx.ctx.get::<CityQuery>().expect("the world just made").clone();
    let e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[1., 1., 1., 9.]),
    };
    types(cx, r)?;
    // The city that find_nearest_city's stub gives: one of the world's list, as the game's search
    // finds, here the world's own; and its distance and steps, which the stub leaves as the world has them, at
    // least 1.
    cx.st.write32(NEAREST_CITY, city);
    if let Some(&at) = cx.places.get("nearest_city_steps") {
        let steps = cx.rng.choice(&[1, 1, 2, 3, 7]);
        cx.st.write32(at, steps);
        if let Some(&distance) = cx.places.get(NEAREST_DISTANCE) {
            let more = cx.rng.choice(&[0, 0, 1, 3]);
            cx.st.write32(distance, steps + more);
        }
    }
    let owner = q.owner;
    let m = cx.ctx.world_map.clone().expect("a world's map");
    // The cities' orders (city.h's order: its kind, 1 an improvement, 2 a unit, and the record), which a leader's
    // hurry asks.
    for a in &city_query.cities {
        let kind = cx.rng.choice(&[1, 1, 2, 0]);
        let of = if kind == 1 { city_query.n } else { city_query.types };
        let record = cx.rng.randrange_to(of.max(1));
        cx.st.write(a + CITY_ORDER, &le_words([record, kind]));
    }
    for b in 0..city_query.n {
        let at = read32(cx.st, cx.places["scenario_buildings"]) + cq::BUILDING_SIZE * b;
        let part = cx.rng.choice(&[M32, M32, M32, 0, 1, 2]);
        cx.st.write32(at + cq::BUILDING_SPACESHIP_PART, part);
    }

    // The unit: its vtable's liking of a telepad a callback, its moves used mostly none or few, its leader kind
    // and captive's race.
    let likes = cx.guests["unit_count_2c"].entry();
    let mut words: Vec<i64> = (0..UNIT_SLOTS).map(|k| if k == AI_LIKES_SLOT / 4 { likes } else { cx.rng.getrandbits(32) }).collect();
    // Its clearing of its orders, which waking it calls (the status panel's click on a sentried unit), a callback
    // too.
    words[(CLEAR_ORDERS_SLOT / 4) as usize] = cx.guests["thiscall0"].entry();
    // Its teleport, which the teleport by a telepad calls (unit_teleport_by), one too.
    words[(TELEPORT_SLOT / 4) as usize] = cx.guests["thiscall3"].entry();
    let vtable = place(cx, &le_words(words))?;
    let u = q.unit;
    // The class's vtable, every unit's (a search for a telepad calls each's), and its animation's unknown_24 (1 to
    // 18 in the games), which the main screen's choice of a unit at a place asks.
    for (a, _) in &q.ids {
        cx.st.write32(a + UNIT_VTABLE, vtable);
        let v = cx.rng.choice(&ANIMATION_24);
        cx.st.write32(a + UNIT_ANIMATION_24, v);
    }
    // Its moves used, in thirds: none, a few, or all its type's (its movement's thirds, which the go-to sets at
    // 0x00461e75; real types' movement is 1 to 8).
    let full = 3 * read32(cx.st, r.types + TYPE_SIZE * q.unit_type + TYPE_MOVEMENT);
    let moves = cx.rng.choice(&[0, 0, 1, 2, 3, 9, full]);
    cx.st.write32(u + UNIT_MOVES, [0, 0, 1, moves][e]);
    // A great leader's kind (unit.h's bits, one of them: spawn_unit sets one), and a captive's race, a RACE index,
    // or -1 for none.
    let kind = cx.rng.choice(&[0, 0, 1, 2]);
    cx.st.write32(u + UNIT_KIND, kind);
    // Leaders hurry production in their own right, as well as through an army's member type. The query world's army
    // setup otherwise replaces the main type's leader ability with movement abilities alone.
    let leader_type = r.types + TYPE_SIZE * q.unit_type + uq::TYPE_ABILITIES;
    if !q.army && cx.rng.random() < 0.5 {
        let v = read32(cx.st, leader_type) | 1 << uq::LEADERS[0];
        cx.st.write32(leader_type, v);
    }
    // (A rescue's callers ask can_rescue_captive first, which wants none: 0x005c0960.)
    // A captive's race is a civilization's, one of the world's RACE records (unit_queries' CIVS).
    let captive = if cx.rng.random() < 0.8 || cx.ctx.function == "unit_rescue_captive" { 0xFF } else { cx.rng.randrange_to(uq::CIVS) };
    cx.st.write(u + UNIT_CAPTIVE_RACE, &[captive as u8]);
    // The units on its tile mostly its owner's, so that its telepads and captives are there; those around it now
    // and then of another player.
    for v in &q.stack {
        if cx.rng.random() < 0.7 {
            cx.st.write32(v + uq::UNIT_OWNER, owner);
        }
    }
    // A rescue's tile has a captive mostly (ability 0xd), as its callers' can_rescue_captive asks (0x005c0960).
    if cx.ctx.function == "unit_rescue_captive" && !q.stack.is_empty() && cx.rng.random() < 0.8 {
        let v = cx.rng.choice(&q.stack);
        let at = r.types + TYPE_SIZE * read32(cx.st, v + uq::UNIT_TYPE) + uq::TYPE_ABILITIES;
        let abilities = read32(cx.st, at) | 1 << CAPTIVE;
        cx.st.write32(at, abilities);
    }
    // An aircraft's bombard of a city counts its targets (fighter_bombard_tile's only call, 0x004a3e70): of an
    // aircraft, now and then with the cruise missile's strategy (bit 5).
    if cx.ctx.function == "fighter_air_bombard_targets" {
        let at = r.types + TYPE_SIZE * q.unit_type;
        cx.st.write32(at + uq::TYPE_UNIT_CLASS, 2);
        if cx.rng.random() < 0.3 {
            let v = read32(cx.st, at + TYPE_STRATEGIES) | 1 << 5;
            cx.st.write32(at + TYPE_STRATEGIES, v);
        }
    }

    // The unit's tile now and then has an airfield, and the world's city.
    let (ux, uy) = (q.x, q.y);
    if 0 <= ux && ux < m.width && 0 <= uy && uy < m.height {
        let tile = uq::tile_of(&m, ux, uy);
        if cx.rng.random() < 0.4 {
            let flags = read32(cx.st, tile + TILE_OVERLAYS);
            cx.st.write32(tile + TILE_OVERLAYS, flags | AIRFIELD);
            let building = cx.rng.randrange_to(AIRBASES);
            cx.st.write_le(tile + TILE_BUILDING, building, 2);
        }
        // (A sacrifice's callers ask for a city there: 0x00451a0c's city_at, the command's check.)
        if cx.rng.random() < 0.4 || cx.ctx.function == "unit_sacrifice" && cx.rng.random() < 0.9 {
            cx.st.write_le(tile + TILE_CITY, city_query.own, 2);
            cx.st.write(tile + 0x21, &[city_query.owner as u8]);
            // The city's place is the unit's then.
            cx.st.write_le(city + 0x24, ux & 0xFFFF | (uy & 0xFFFF) << 16, 4);
            let at = cx.ctx.get_mut::<CityQuery>().expect("the world just made");
            at.x = ux;
            at.y = uy;
        }
    }

    // The airbases' list.
    let mut items = Vec::with_capacity(AIRBASES as usize);
    for _ in 0..AIRBASES {
        let mut obj = Sparse::new(AIRBASE_SIZE as usize);
        let lifted = if cx.rng.random() < 0.7 { 0 } else { 1 };
        obj.put(AIRBASE_AIRLIFTED as usize, &[lifted]);
        let item = if cx.rng.random() < 0.1 { 0 } else { place_sparse(cx, &obj)? + ITEM };
        items.push((-1, item));
    }
    let list = cx.places["airbase_list"];
    let at = place(cx, &slots(items))?;
    cx.st.write32(list + 4, at);
    let last = if cx.rng.random() < 0.9 { AIRBASES - 1 } else { cx.rng.randrange(-1, AIRBASES) };
    cx.st.write32(list + 0x10, last);

    // The players.
    uq::player_ids(cx);
    relations(cx);
    let at_players = cx.places["players"];
    for k in 0..PLAYERS {
        let off = PLAYER_SIZE * k;
        // Its scientific age (player.h's 0x15d0, 0 or 1 in the games) and the turn it ends (0x15d4, 0 without one).
        // Its tiles discovered, which a hut's or a camp's capture counts up.
        let discovered = cx.rng.choice(&[0, 10, 150, 800, 3000]);
        cx.st.write32(at_players + off + PLAYER_TILES_DISCOVERED, discovered);
        let age = cx.rng.choice(&[0, 0, 0, 1]);
        let ends = if age != 0 {
            let any = cx.rng.randrange(1, 26);
            cx.rng.choice(&[25, any])
        } else {
            0
        };
        cx.st.write(at_players + off + PLAYER_SCIENCE_AGE, &le_words([age, ends]));
    }
    let (cities_at, armies_at) = (cx.places["players_city_count"], cx.places["players_army_count"]);
    let (key_at, rest_at) = (cx.places["players_gold_key"], cx.places["players_gold_rest"]);
    for k in 0..PLAYERS {
        let off = PLAYER_SIZE * k;
        let cities = cx.rng.choice(&[0, 1, 2, 5, 9]);
        cx.st.write32(cities_at + off, cities);
        // Its armies (player.h's army_count), never below none: a spawn adds one (unit_spawn.cpp), a despawn takes
        // one off down to none (unit_life.cpp's at_least_0) and a player's start clears it.
        let armies = cx.rng.choice(&[0, 0, 1, 2, 3]);
        cx.st.write_le(armies_at + off, armies, 2);
        // Its treasury, as a key and the rest (player.h), small or a rich player's.
        let gold = if cx.rng.random() < 0.95 { cx.rng.choice(&[0, 10, 100, 1000, 20000]) } else { cx.rng.randrange_to(100000) };
        let key = cx.rng.randrange(-0x4000, 0x4000);
        cx.st.write32(key_at + off, key);
        cx.st.write32(rest_at + off, gold - key);
    }
    // The players' governments and tables of the improvements they have without building them, which a city's count
    // of its improvements reads (city_queries', as its own worlds have them).
    let vtable = table_vtable(cx)?;
    for k in 0..PLAYERS {
        let government = cx.rng.randrange_to(4);
        cq::set_player(cx, k, cq::PLAYER_GOVERNMENT, government);
        let kind = cx.rng.choice(&[Table::Absent, Table::Empty, Table::Keys]);
        let data = cq::hash_table(cx, kind, city_query.n, vtable)?;
        cx.st.write(at_players + PLAYER_SIZE * k + cq::PLAYER_HASH, &data);
        cx.st.write(cx.places["players_hash"] + PLAYER_SIZE * k, &data);
    }
    // The game's flags, difficulty and human players, and the techs.
    let game = cx.places["game"];
    // The setup's rules (game.h, 19 bits), its difficulty, and the players played by a person, none of them the
    // barbarians.
    let any = cx.rng.getrandbits(19);
    let flags = cx.rng.choice(&[0, 0, 0x20000, 0x24000, any]);
    cx.st.write32(game + GAME_FLAGS, flags);
    let difficulty = cx.rng.randrange_to(uq::DIFFS);
    cx.st.write32(game + GAME_DIFFICULTY, difficulty);
    let humans = cx.rng.getrandbits(PLAYERS as u32) & !1;
    cx.st.write32(game + GAME_HUMANS, humans);
    cx.st.write32(cx.places["scenario_tech_count"], TECHS);
    // Who knows each tech, a bit per player (game.h's per_tech_1), of the players in the game, and its last dword
    // past them.
    let known: Vec<i64> = (0..TECHS + 1).map(|_| cx.rng.getrandbits(PLAYERS as u32)).collect();
    let at = place(cx, &le_words(known))?;
    cx.st.write32(game + GAME_KNOWN, at);
    // The techs' and the jobs' records as far as the code reads them (their flags and techs), the rest other objects'.
    // The M key asks for a known tech of flag 0x20, mobilization's (bit 5), which a TECH record's reader reads.
    let bits: &[i64] = if cx.ctx.function == "main_screen_m_key" { &[1, 5, 7, 20] } else { &[1, 7, 20] };
    let flags: Vec<i64> = (0..TECHS).map(|_| uq::few(cx.rng, bits, 0.3)).collect();
    let at = uq::place_strided(cx, &flags, TECH_SIZE, TECH_FLAGS, "scenario.techs[]")?;
    uq::scenario_array(cx, "techs", at - TECH_FLAGS, TECHS);
    let job_techs: Vec<i64> = (0..JOBS).map(|_| if cx.rng.random() < 0.3 { M32 } else { cx.rng.randrange_to(TECHS + 1) }).collect();
    let at = uq::place_strided(cx, &job_techs, JOB_SIZE, JOB_TECH, "scenario.worker_jobs[]")?;
    uq::scenario_array(cx, "worker_jobs", at - JOB_TECH, JOBS);
    // The rules: cities per army (the reset clamps it to 1 at least) and the upgrade's cost per shield, as real games'
    // rules have them, the army's unit, and the setup's flag of capturing any flag, a bool.
    let per_army = cx.rng.choice(&[1, 4, 4, 10]);
    cx.st.write32(cx.places["scenario_cities_per_army"], per_army);
    let cost = cx.rng.choice(&[1, 2, 3, 3]);
    cx.st.write32(cx.places["scenario_upgrade_cost"], cost);
    let army_unit = cx.rng.randrange_to(r.n);
    cx.st.write32(cx.places["scenario_build_army_unit"], army_unit);
    let capture = if cx.rng.random() < 0.8 { 0 } else { 1 };
    cx.st.write(cx.places["game_setup_capture_any_flag"], &[capture]);
    cx.ctx.set(Command { city });
    Ok(u)
}

fn target(cx: &mut Cx, edge: Option<usize>) -> (i64, i64) {
    let q = cx.ctx.get::<Query>().expect("a command's world");
    let city_query = cx.ctx.get::<CityQuery>().expect("a command's world");
    let m = cx.ctx.world_map.as_ref().expect("a world's map");
    let e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[6., 5., 4., 1., 1.]),
    };
    // (Always a tile of the map: the game's callers pass a click's tile or a unit's or city's place, the city's where
    // the query's unit is off the map, -1 and -1.)
    let here = if q.x >= 0 && q.y >= 0 { (q.x, q.y) } else { (city_query.x, city_query.y) };
    let near: Vec<(i64, i64)> = q.near_units.iter().map(|n| (n.1, n.2)).collect();
    let around = if near.is_empty() { (q.x + 1, q.y + 1) } else { cx.rng.choice(&near) };
    let column = (0, cx.rng.randrange_to(m.height));
    let x = cx.rng.randrange_to(m.width);
    let any = (x, cx.rng.randrange_to(m.height));
    [here, around, (city_query.x, city_query.y), column, any][e]
}

/// The city an aircraft bombards: the world's, mostly moved to a tile with units around the unit, whose units its
/// count walks.
fn bombarded_city(cx: &mut Cx) -> (i64, i64) {
    let q = cx.ctx.get::<Query>().expect("a command's world").clone();
    let city = cx.ctx.get::<Command>().expect("a command's world").city;
    let city_query = cx.ctx.get::<CityQuery>().expect("a command's world").clone();
    let m = cx.ctx.world_map.clone().expect("a world's map");
    let near: Vec<(i64, i64)> =
        q.near_units.iter().map(|n| (n.1, n.2)).filter(|(x, y)| 0 <= *x && *x < m.width && 0 <= *y && *y < m.height).collect();
    if near.is_empty() || cx.rng.random() < 0.2 {
        return (city_query.x, city_query.y);
    }
    let (x, y) = cx.rng.choice(&near);
    let tile = uq::tile_of(&m, x, y);
    cx.st.write_le(tile + TILE_CITY, city_query.own, 2);
    cx.st.write(tile + 0x21, &[city_query.owner as u8]);
    cx.st.write_le(city + 0x24, x & 0xFFFF | (y & 0xFFFF) << 16, 4);
    let at = cx.ctx.get_mut::<CityQuery>().expect("a command's world");
    at.x = x;
    at.y = y;
    (x, y)
}

/// The game's popup form that get_popup_form's stub gives: as large as a popup, whose 0x1fd8 popup_show's stub writes,
/// with its vtable's text method (thiscall6).
pub fn popup_form(cx: &mut Cx) -> Result<(), GenError> {
    let mut words: Vec<i64> = (0..POPUP_SLOTS).map(|_| cx.rng.getrandbits(32)).collect();
    words[(POPUP_TEXT / 4) as usize] = cx.guests["thiscall6"].entry();
    let mut popup = Sparse::new(0x2140);
    let at = place(cx, &le_words(words))?;
    popup.put_u32(0, at);
    let at = place_sparse(cx, &popup)?;
    cx.st.write32(POPUP_FORM, at);
    Ok(())
}

pub fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let base = k.base;
    let v = match base {
        "command-unit" => {
            let u = make_world(cx, edge)?;
            // A rescue tells its captive's race by the game's popup form.
            if cx.ctx.function == "unit_rescue_captive" {
                popup_form(cx)?;
            }
            if cx.ctx.function == "unit_can_stealth_attack" && cx.rng.random() < 0.5 {
                // Amphibious, which lets a land unit on water strike at land.
                let r = *cx.ctx.get::<UnitRules>().expect("a command's world");
                let at = r.types + TYPE_SIZE * read32(cx.st, u + uq::UNIT_TYPE) + uq::TYPE_ABILITIES;
                let abilities = read32(cx.st, at) | 1 << AMPHIBIOUS;
                cx.st.write32(at, abilities);
            }
            u
        }
        "type-action" => {
            // The actions its five calls ask about.
            match edge {
                Some(e) => ASKED_ACTIONS[e % ASKED_ACTIONS.len()],
                None => cx.rng.choice(&ASKED_ACTIONS),
            }
        }
        "command" => {
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[1., 1., 1., 1., 1., 20.]),
            };
            // Mostly one of the unit's type's actions, as the game's commands are those its buttons and keys offer for the
            // unit (the interface sets up its buttons by them), which its check then mostly allows. (Of a world whose query
            // knows its unit's type; another world's commands are any of them.)
            let mut own = Vec::new();
            let rules = cx.ctx.get::<UnitRules>().copied();
            if let (Some(q), Some(r)) = (cx.ctx.get::<Query>().filter(|q| q.whole), rules) {
                let at = r.types + TYPE_SIZE * q.unit_type + TYPE_ACTIONS;
                // (By the word: only whole dwords write these.)
                let words: Vec<i64> = (0..5).map(|w| cx.st.read_word32(at + 4 * w).unwrap_or(0)).collect();
                own = COMMANDS.iter().copied().filter(|c| words[(c >> 28) as usize] & c & 0x0FFFFFFF != 0).collect();
            }
            // Else any action the check knows: the game's callers pass a single action, never none, two bits or a word
            // past the five.
            let pick_ = if !own.is_empty() && cx.rng.random() < 0.6 { cx.rng.choice(&own) } else { cx.rng.choice(&COMMANDS[..]) };
            [COMMANDS[0], *COMMANDS.last().unwrap(), 0x10000001, 0x20000001, 0x30000001, pick_][e]
        }
        "command-list" => {
            let n = match edge {
                Some(e) => [0, 1, 4][e],
                None => cx.rng.choice(&[0, 1, 2, 3, 6]),
            };
            let ints: Vec<i64> = (0..n).map(|_| cx.rng.randrange_to(8)).collect();
            let at = cx.lay.place(cx.rng, 0x18, 0)?;
            int_list(cx, at, &ints, None)?;
            cx.ctx.set(IntList(ints));
            at
        }
        "command-list-int" => {
            let ints = &cx.ctx.get::<IntList>().expect("a command-list-int needs a command-list before it").0;
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[6., 3., 1.]),
            };
            let held = if ints.is_empty() { 0 } else { cx.rng.choice(ints) };
            let small = cx.rng.randrange_to(8);
            let any = cx.rng.getrandbits(32);
            [held, small, any][e] & M32
        }
        "command-x" if cx.ctx.function == "fighter_air_bombard_targets" => {
            let t = bombarded_city(cx);
            cx.ctx.set(Target(t));
            t.0 & M32
        }
        "command-x" => {
            let t = target(cx, edge);
            cx.ctx.set(Target(t));
            t.0 & M32
        }
        "command-y" => cx.ctx.get::<Target>().expect("a command-y needs a command-x before it").0 .1 & M32,
        "command-target" | "command-carried" => command_target(cx, base, edge)?,
        // The resize's count: one more than the units on the right-clicked tile, the first counted with the
        // others (0x004e8ad1), at least 2 and unbounded, at times past the list's 0x400 of room.
        "menu-unit-count" => {
            if cx.rng.random() < 0.1 {
                cx.rng.randrange(0x3FF, 0x407)
            } else {
                cx.rng.randrange(2, 16)
            }
        }
        "menu-unit-item" => {
            let item = menu_item(cx, false);
            let at = cx.lay.place(cx.rng, 0xC, 4)?;
            cx.st.write(at, &item);
            at
        }
        // An item that the menu writes the line of: with a unit (main_screen_open_right_click_menu skips one
        // without, 0x004e8d14). The barbarians' city names (the first RACE record's 0x14), which name the
        // tribes of their units (city_capture.cpp's tribe_name): one for each tribe a unit has, a race's index
        // or 0x4b (unit_queries.rs's tribe).
        "menu-unit-item-text" => {
            let mut names = Vec::new();
            for _ in 0..TRIBE_NAMES {
                let mut t = [0u8; 0x18];
                let name = cx.rng.choice(&[&b"Huns"[..], b"Vandals", b"Goths"]);
                t[..name.len()].copy_from_slice(name);
                names.extend_from_slice(&t);
            }
            let at = place(cx, &names)?;
            // The records anew, as the world's (their vtables) but with room for the names' pointer: the
            // world's own leave the rest of a record to other objects.
            let old = read32(cx.st, cx.places["scenario_civilizations"]);
            let vtable = read32(cx.st, old);
            let civs = uq::place_strided_spans(cx, &[vtable; uq::CIVS as usize], uq::CIV_SIZE, 0, "", 0x18)?;
            uq::scenario_array(cx, "civilizations", civs, uq::CIVS);
            cx.st.write32(civs + 0x14, at);
            let item = menu_item(cx, true);
            // A barbarian's tribe, as a barbarian's units have one (unit_queries.rs's tribe): the world's stack
            // takes the actor's owner without its tribe.
            let unit = i64::from(u32::from_le_bytes([item[0], item[1], item[2], item[3]]));
            if read32(cx.st, unit + uq::UNIT_OWNER) == 0 && read32(cx.st, unit + uq::UNIT_BARBARIAN_TRIBE) == M32 {
                let t = uq::tribe(cx.rng, 0);
                cx.st.write32(unit + uq::UNIT_BARBARIAN_TRIBE, t);
            }
            let at = cx.lay.place(cx.rng, 0xC, 4)?;
            cx.st.write(at, &item);
            at
        }
        // The id of one of the world's units, which the tile's menu passes for its actions on that unit's tile
        // (main_screen_open_right_click_menu: the unit it was opened on).
        "command-unit-id" => {
            let q = cx.ctx.get::<Query>().expect("a command's world").clone();
            let mut units = vec![q.unit];
            units.extend_from_slice(&q.stack);
            units.extend_from_slice(&q.near);
            let u = cx.rng.choice(&units);
            read32(cx.st, u + 0x20)
        }
        // The player abandoning a city, the screen's (1 to 7: never the barbarians, whom the load never makes a
        // person's, limits.toml's g:screen_player), and each player's count of the cities it abandoned of their
        // people (Player::relations[by][16], player.h's abandoned_cities), which the abandonment adds to.
        "abandon-player" => {
            let players = cx.places["players"];
            let by = cx.rng.randrange(1, 8);
            for k in 0..32 {
                let n = cx.rng.choice(&[0, 0, 1, 3]);
                cx.st.write32(players + k * 0x20E4 + 0x1B0 + by * 0x4C + 0x40, n);
            }
            by
        }
        // A city's id, of the world's cities, which the tile's menu passes for its city's actions.
        "command-city-id" => {
            let cities = cx.ctx.get::<CityQuery>().map(|q| q.cities.clone()).unwrap_or_default();
            if cities.is_empty() { -1 } else { read32(cx.st, cx.rng.choice(&cities) + 0x20) }
        }
        "menu-unit-items" => menu_items(cx, None)?,
        // The list its constructor makes, at its static's place, before the game's main (menu_unit_items_initialize,
        // a C++ static initializer): its allocation then holds, or the game could not start.
        "menu-unit-items-new" => {
            cx.ctx.allocations_hold = true;
            cx.places["menu_unit_items"]
        }
        // The global's: the list at its place, whose first dword (the allocator's byte and its padding) is 0.
        "menu-unit-items-global" => {
            let at = cx.places["menu_unit_items"];
            menu_items(cx, Some(at))?;
            0
        }
        // Where an erase starts: the items' first (the right-click menu's, 0x004e8ac0). The list's constructor's
        // erase from its 0x400th item (0x004e880a) needs more than 0x400 of them, and the list it makes is empty.
        "menu-unit-items-from" => cx.ctx.get::<MenuItems>().expect("a menu-unit-items before it").first,
        "menu-unit-items-last" => cx.ctx.get::<MenuItems>().expect("a menu-unit-items before it").last,
        "command-actor" => {
            // The unit a command's helper carries it out for: the one main_screen_issue_command was given, or the selected
            // one, never none (0x004daa7a to 0x004daa88), mostly the world's own.
            let q = cx.ctx.get::<Query>().expect("a command's world").clone();
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[6., 1., 1.]),
            };
            let stacked = if q.stack.is_empty() { q.unit } else { cx.rng.choice(&q.stack) };
            let near = if q.near.is_empty() { q.unit } else { cx.rng.choice(&q.near) };
            // A group's leader is the selected unit, whose mode's click main_screen_perform_action hands on (0x004e6db0).
            let chosen = if cx.ctx.function == "main_screen_join" { q.unit } else { [q.unit, stacked, near][e] };
            // The fortification's and the irrigation's animation, played where the unit's animation has its byte set (its
            // 0x111, the unit's 0x38d), as unit_move's worlds have it now and then.
            if matches!(cx.ctx.function.as_str(), "main_screen_fortify" | "main_screen_irrigate") {
                let shown = cx.rng.choice(&[0, 1, 1]) as u8;
                cx.st.write(chosen + 0x38D, &[shown]);
            }
            // A disbanding's confirmation asks first whether the unit fights (main_screen_confirm.cpp's confirm_disband:
            // its attack and defence strengths): now and then it is of a type with neither, as a game's workers and
            // settlers are.
            if cx.ctx.function == "main_screen_confirm_disband" && cx.rng.random() < 0.3 {
                let r = *cx.ctx.get::<UnitRules>().expect("a command's world");
                let at = r.types + TYPE_SIZE * read32(cx.st, chosen + uq::UNIT_TYPE);
                cx.st.write32(at + uq::TYPE_ATTACK, 0);
                cx.st.write32(at + uq::TYPE_DEFENCE, 0);
            }
            chosen
        }
        // The player whose units of a type player_upgrade_all upgrades: the owner of the commands'
        // world's unit, its id its index (the invariants'), now and then the screen player with the
        // unit selected, as the main screen leaves a unit it shows.
        "upgrade-player" => {
            let unit = cx.ctx.get::<Query>().expect("a command's world").unit;
            let owner = read32(cx.st, unit + uq::UNIT_OWNER);
            let player = cx.places["players"] + 0x20E4 * owner;
            cx.st.write32(player + 0x1C, owner);
            if cx.rng.random() < 0.5 {
                cx.st.write32(cx.places["screen_player"], owner);
                cx.st.write32(cx.places["current_unit"], unit);
            }
            player
        }
        "command-type" => {
            popup_form(cx)?;
            let q = cx.ctx.get::<Query>().expect("a command's world").unit_type;
            let n = cx.ctx.get::<UnitRules>().expect("a command's world").n;
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[3., 1.]),
            };
            let other = cx.rng.randrange_to(n);
            [q, other][e]
        }
        // command-city
        _ => {
            let mut e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[3., 2., 2.]),
            };
            // A city a teleport asks is one: each of its callers tests the city first (0x005c3cf5, 0x00466eb1,
            // 0x005c3b6b, 0x005c45bd).
            if e == 0 && TELEPORT_TESTS.contains(&cx.ctx.function.as_str()) {
                e = 1;
            }
            // A disorder's report is of a city in disorder, which its callers find (0x004bdff0's walk of the
            // player's cities, the right-click menu's city of a tile).
            if e == 0 && cx.ctx.function == "main_screen_disorder_report" {
                e = 1;
            }
            // The production menu's city is one: the right-click menus' of a tile with a city (0x004e9cf5,
            // 0x004ea363), the domestic advisor's row's (0x0051fcb7 tests it) and the military advisor's
            // (0x00571197 tests it).
            if e == 0 && cx.ctx.function == "main_screen_production_menu" {
                e = 2;
            }
            let cities = &cx.ctx.get::<CityQuery>().expect("a command's world").cities;
            let city = cx.ctx.get::<Command>().expect("a command-city needs a command-unit before it").city;
            let any = cx.rng.choice(cities);
            let chosen = [0, city, any][e];
            if TELEPORT_TESTS.contains(&cx.ctx.function.as_str()) {
                city_telepads(cx, chosen)?;
            }
            chosen
        }
    };
    Ok(Val::Int(v))
}

// The barbarians' tribes' names that a unit's line can name (menu-unit-item-text).
const TRIBE_NAMES: i64 = 0x4C;

/// An item of the right-click menu's units (main_screen.h's MenuUnitItem) as menu_unit_item_construct makes
/// it: one of the world's units, now and then none (the menu's empty items; never with `with_unit`), the
/// containers it is in, one in another, whether one is an army, whether its type is a flag unit (ability
/// 0xd), and whether it has no orders.
pub fn menu_item(cx: &mut Cx, with_unit: bool) -> [u8; 0xC] {
    let q = cx.ctx.get::<Query>().expect("a command's world").clone();
    let types = cx.ctx.get::<UnitRules>().expect("a command's world").types;
    let mut units = vec![q.unit];
    units.extend_from_slice(&q.stack);
    units.extend_from_slice(&q.near);
    let unit = if !with_unit && cx.rng.random() < 0.15 { 0 } else { cx.rng.choice(&units) };
    let mut item = [0u8; 0xC];
    item[0xA] = 1;
    if unit != 0 {
        let abilities = |st: &mut State, u: i64| {
            let t = read32(st, u + uq::UNIT_TYPE);
            read32(st, types + TYPE_SIZE * t + uq::TYPE_ABILITIES)
        };
        item[0x9] = (abilities(cx.st, unit) >> 0xD & 1) as u8;
        item[0xA] = (read32(cx.st, unit + uq::UNIT_STATE) == 0) as u8;
        let (mut depth, mut in_army, mut at) = (0u32, 0u8, unit);
        while let Some(&(holder, _)) = q.ids.iter().find(|(_, id)| *id == read32(cx.st, at + uq::UNIT_CONTAINER)) {
            in_army |= (abilities(cx.st, holder) >> uq::ARMY & 1) as u8;
            depth += 1;
            at = holder;
        }
        item[..4].copy_from_slice(&(unit as u32).to_le_bytes());
        item[4..8].copy_from_slice(&depth.to_le_bytes());
        item[0x8] = in_army;
    }
    item
}

/// The items of a list of them (main_screen.h's MenuUnitItems), as the right-click menu's code leaves it: a
/// few of them in room for some more, or no room at all, the allocator's byte 0. Its object goes at `at` (a
/// static's) or a place of its own.
fn menu_items(cx: &mut Cx, at: Option<i64>) -> Result<i64, GenError> {
    // Its growth's allocation holds: the resize uses what operator new gives unchecked (0x004ed45a), so the
    // game would crash on a failed one.
    cx.ctx.allocations_hold = true;
    // The right-click menu empties it before it resizes it (0x004e8ab5, 0x004e8ad1).
    let n = if cx.ctx.function == "menu_unit_items_resize" { 0 } else { cx.rng.choice(&[0, 1, 2, 3, 5, 8]) };
    // It always has room for at least 0x400: its constructor makes 0x400 items (0x004e8801), and neither the
    // erase nor the resize frees any.
    let spare = 0x400 - n + cx.rng.choice(&[0, 0, 1, 3]);
    let (first, last, end) = {
        let room = cx.lay.place(cx.rng, 0xC * (n + spare), 4)?;
        for k in 0..n {
            let item = menu_item(cx, false);
            cx.st.write(room + 0xC * k, &item);
        }
        (room, room + 0xC * n, room + 0xC * (n + spare))
    };
    let at = match at {
        Some(a) => a,
        None => cx.lay.place(cx.rng, 0x10, 4)?,
    };
    cx.st.write(at, &[0, 0, 0, 0]);
    cx.st.write32(at + 4, first);
    cx.st.write32(at + 8, last);
    cx.st.write32(at + 0xC, end);
    cx.ctx.set(MenuItems { first, last });
    Ok(at)
}

/// The items' first and end of the list a menu-unit-items made.
struct MenuItems {
    first: i64,
    last: i64,
}

/// A teleport from a city (city_can_teleport): the unit's type lists some of the world's buildings as its
/// telepads and has the teleport action, as a scenario's PRTO record gives them (unit_type_read), and the city
/// may have teleported a unit this turn (0x004c0ff0 counts it, the upkeep clears it at 0x004be999).
pub fn city_telepads(cx: &mut Cx, city: i64) -> Result<(), GenError> {
    let q = cx.ctx.get::<Query>().expect("a command's world").clone();
    let r = *cx.ctx.get::<UnitRules>().expect("a command's world");
    let n = cx.ctx.get::<CityQuery>().expect("a command's world").n;
    let t = r.types + TYPE_SIZE * q.unit_type;
    if cx.rng.random() < 0.7 {
        let v = read32(cx.st, t + TYPE_ACTIONS + 4) | 0x8000;
        cx.st.write32(t + TYPE_ACTIONS + 4, v);
    }
    let count = cx.rng.choice(&[0, 1, 2, 4]);
    let pads: Vec<i64> = (0..count).map(|_| cx.rng.randrange_to(n)).collect();
    int_list(cx, t + TYPE_BUILDING_TELEPADS, &pads, (!pads.is_empty()).then_some(TELEPADS))?;
    // Its count, which the hand-written set-up of a new city starts at 0 (docs/re/departures.md, "A new city's
    // teleports").
    if cx.rng.random() < 0.3 {
        cx.st.write32(city + cq::CITY_TELEPORTS, 1);
        ranges::reached(cx.st, Where::Address(city + cq::CITY_TELEPORTS), TELEPORTED, 4);
    } else {
        cx.st.write32(city + cq::CITY_TELEPORTS, 0);
    }
    Ok(())
}

fn command_target(cx: &mut Cx, base: &str, edge: Option<usize>) -> Result<i64, GenError> {
    let q = cx.ctx.get::<Query>().expect("a command's world").clone();
    let mut e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[1., 1., 6., 4.]),
    };
    // A unit to carry is one (its callers walk a tile's units), and so is a stealth attack's target
    // (unit_choose_stealth_target's walk of the tile, 0x005b6981).
    if e == 0 && (base == "command-carried" || cx.ctx.function == "unit_can_stealth_attack") {
        e = 2;
    }
    let stacked = if q.stack.is_empty() { cx.rng.choice(&[q.unit]) } else { cx.rng.choice(&q.stack) };
    let near = if q.near.is_empty() { cx.rng.choice(&[q.unit]) } else { cx.rng.choice(&q.near) };
    let chosen = [0, q.unit, stacked, near][e];
    if base == "command-carried" && chosen != q.unit && cx.rng.random() < 0.6 {
        // A scenario can provide matching telepads and travellers. Independent random lists rarely put a traveller's own
        // pad in its list, so never exercise the hit-point and range checks.
        let r = *cx.ctx.get::<UnitRules>().expect("a command's world");
        let pad = r.types + TYPE_SIZE * q.unit_type;
        let traveller = r.types + TYPE_SIZE * read32(cx.st, chosen + uq::UNIT_TYPE);
        for (at, bit) in [(pad, 0x4000), (traveller, 0x8000)] {
            let v = read32(cx.st, at + TYPE_ACTIONS + 4) | bit;
            cx.st.write32(at + TYPE_ACTIONS + 4, v);
        }
        int_list(cx, traveller + TYPE_TELEPADS, &[q.unit_type], Some(TELEPADS))?;
        cx.st.write32(q.unit + uq::UNIT_DAMAGE, 0);
        if !q.army && cx.rng.random() < 0.5 {
            let level = read32(cx.st, q.unit + uq::UNIT_EXPERIENCE);
            let levels = read32(cx.st, cx.places["scenario_experience"]);
            let hp = read32(cx.st, levels + uq::EXPR_SIZE * level + uq::EXPR_HP) + read32(cx.st, pad + uq::TYPE_HIT_POINT_BONUS);
            cx.st.write32(q.unit + uq::UNIT_DAMAGE, hp - 1);
        }
    }
    if chosen != 0 && cx.ctx.function == "main_screen_issue_command" {
        ranges::reached(cx.st, Where::Name("s1".to_owned()), Placed("city-menu-unit"), 4);
    }
    Ok(chosen)
}

fn command_world(p: &mut Phase) -> Result<(), GenError> {
    make_world(p.cx, None).map(|_| ())
}

pub fn module() -> Module {
    Module {
        name: "unit_commands",
        kinds: vec![
            KindDecl::new("command-unit", 4).guests(COMMAND_GUESTS).wide(),
            KindDecl::new("command", COMMAND_EDGES),
            KindDecl::new("type-action", 4),
            KindDecl::new("command-x", 5),
            KindDecl::new("command-y", 1),
            KindDecl::new("command-target", 4),
            KindDecl::new("command-carried", 4),
            KindDecl::new("command-actor", 3),
            KindDecl::new("menu-unit-item", 1),
            KindDecl::new("menu-unit-item-text", 1),
            KindDecl::new("menu-unit-items", 1),
            KindDecl::new("command-unit-id", 1),
            KindDecl::new("command-city-id", 1),
            KindDecl::new("abandon-player", 1),
            KindDecl::new("menu-unit-items-new", 1),
            KindDecl::new("menu-unit-items-global", 1),
            KindDecl::new("menu-unit-count", 1),
            KindDecl::new("menu-unit-items-from", 1),
            KindDecl::new("menu-unit-items-last", 1),
            KindDecl::new("command-city", 3),
            KindDecl::new("command-list", 3),
            KindDecl::new("command-list-int", 3),
            KindDecl::new("command-type", 2).guests(COMMAND_TYPE_GUEST),
            KindDecl::new("upgrade-player", 1),
        ],
        looping: Some(Loop::First(FIRST)),
        value: Some(value),
        hooks: vec![
            // The interface needs a selected unit's world even when no input names one; keep prerequisites out of
            // unrelated game globals. The main screen's functions' command kinds take it.
            Hook {
                slot: "command_world",
                when: |name, bases| COMMAND_WORLDS.contains(&name) && !bases.contains(&"command-unit"),
                run: command_world,
            },
            Hook {
                slot: "main_gui_world",
                when: |_, bases| bases.contains(&"main-gui") && !bases.contains(&"command-unit"),
                run: command_world,
            },
        ],
        ..Module::default()
    }
}
