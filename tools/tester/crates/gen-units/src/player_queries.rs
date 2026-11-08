//! player_queries.py: the players' queries of techs and wonders (civ3/game/player_queries.cpp).
//! gen_overrides registers the kinds among its combined ones, whose edge cases combine:
//!
//! - query-player: the address of a player (world.PLAYER) of random bytes but its id, government
//!   and small wonders' cities, with the rules and the game state its queries read, which the
//!   kind writes to their named globals: the scenario's TECH count and records, and its BLDG count
//!   and records, of a few or none each (QUERY_WORLDS); the game's masks of the players that know
//!   each tech and its great wonders' cities (a listed city's id or none); and the city list,
//!   whose cities are mostly the player's. Its id is mostly one of the first four, and among the
//!   edge cases 0, 31 and 1;
//! - query-tech: a tech: one of the world's, or none (-1);
//! - query-flags: one of the TECH or BLDG records' flags that the function's callers pass
//!   (CALLED_FLAGS), a single bit;
//! - query-building: a building whose happiness a wonder doubles: mostly one the world's wonders
//!   name, else one of the first;
//! - query-city: a city to count only, mostly none (0), else one of the city list's or one it
//!   lacks.
//!
//! The other kinds need a query-player first among the arguments (ecx).

use crate::{get_i32, le_words, pick, place, place_sparse, put32, slots};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::pyrandom::Random;
use civ3_gen::state::Sparse;
use civ3_gen_checks::invariants;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::world::PLAYER;

// The worlds of the edge states: tech count, building count and the city list's last slot. A
// section's count is never negative (invariants.scenario_sections).
const QUERY_WORLDS: [(i64, i64, i64); 7] = [(4, 6, 7), (0, 0, 7), (1, 1, 0), (4, 6, 3), (4, 6, 1), (4, 6, M32), (8, 12, 15)];
const WONDER_FLAGS_CALLED: [i64; 13] = [1, 2, 4, 8, 16, 32, 64, 128, 512, 2048, 4096, 8192, 16384];
const SMALL_FLAGS_CALLED: [i64; 9] = [1, 2, 4, 8, 16, 32, 64, 128, 256];
const ANY_FLAGS: [i64; 8] = [1, 2, 4, 8, 16, 32, 64, 128];
// The player's id in the edge states: random (-1 here), 0, 31 and 1.
const PLAYER_IDS: [i64; 4] = [-1, 0, 31, 1];
// The known masks the world has room for, with two dwords before them that the wrapping indexes
// reach.
pub const KNOWN: i64 = 20;
const KNOWN_BEFORE: i64 = 2;
const TECH_EDGES: usize = 7;
const FLAG_EDGES: i64 = 5;
const BUILDING_EDGES: usize = 6;
const CITY_EDGES: usize = 3;

pub const TECH_SIZE: i64 = 0x74;
pub const TECH_FLAGS: i64 = 0x68;
pub const BUILDING_SIZE: i64 = 0x110;
pub const BUILDING_DOUBLES_HAPPINESS_OF: i64 = 0x84;
pub const BUILDING_REQUIRED_GOVERNMENT: i64 = 0xD4;
pub const BUILDING_OBSOLETE_BY: i64 = 0xE0;
pub const BUILDING_CHARACTERISTICS: i64 = 0xF0;
pub const BUILDING_SMALL_WONDER_FLAGS: i64 = 0xF4;
pub const BUILDING_WONDER_FLAGS: i64 = 0xF8;
pub const WONDER: i64 = 4;
pub const SMALL_WONDER: i64 = 8;
pub const GAME_KNOWN: i64 = 0x4F4;
pub const GAME_WONDER_CITIES: i64 = 0x4F8;
pub const CITY_LIST_SLOTS: i64 = 0x04;
pub const CITY_LIST_LAST: i64 = 0x10;
// A city as far as the queries read it (city.h): its list item at 0x1c and its owner's byte.
pub const CITY_SIZE: i64 = 0x2C;
pub const CITY_ITEM: i64 = 0x1C;
pub const CITY_OWNER: i64 = 0x28;

/// `ctx["query"]` of a query-player's world.
pub struct PlayerWorld {
    pub player: i64,
    pub techs: i64,
    pub nt: i64,
    pub cities: Vec<i64>,
    pub doubled: Vec<i64>,
}

/// Flags of a record: a few of the low bits, as real records' are.
fn few_bits(rng: &mut Random) -> i64 {
    (0..8).filter(|_| rng.random() < 0.3).map(|b| 1 << b).sum()
}

/// How many records a count gives, none for a negative one.
fn records(n: i64) -> i64 {
    if n < 0x80000000 { n } else { 0 }
}

/// An id to look up in the city list: mostly one of its slots, else -1 (none), as the game's ids
/// are.
fn city_id(rng: &mut Random, last: i64) -> i64 {
    if last >= 0x80000000 {
        return M32;
    }
    if rng.random() < 0.8 { rng.randrange_to(last + 1) } else { M32 }
}

fn wonder_cities(rng: &mut Random, last: i64, nb: i64) -> Vec<u8> {
    le_words((0..nb.max(1)).map(|_| city_id(rng, last)).collect::<Vec<_>>())
}

/// The rules and game state of a player's queries, written to their globals, and the player.
fn make_world(cx: &mut Cx, edge: Option<usize>) -> Result<PlayerWorld, GenError> {
    let (techs, buildings, last, mut pid) = match edge {
        Some(e) => {
            let (t, b, l) = QUERY_WORLDS[e % QUERY_WORLDS.len()];
            (t, b, l, PLAYER_IDS[e / QUERY_WORLDS.len()])
        }
        None => {
            let t = cx.rng.randrange_to(9);
            let b = cx.rng.randrange_to(13);
            (t, b, cx.rng.randrange(-1, 16) & M32, -1)
        }
    };
    if pid < 0 {
        let r = cx.rng.random();
        pid = if r < 0.7 { cx.rng.randrange_to(4) } else { cx.rng.randrange_to(32) };
    }
    let government = cx.rng.randrange_to(4);
    let (nt, nb) = (records(techs), records(buildings));
    // The largest first, while the region has room for them in one piece.
    let player_at = cx.lay.place(cx.rng, PLAYER.size, 0)?;
    let buildings_at = cx.lay.place(cx.rng, BUILDING_SIZE * nb.max(1), 0)?;

    // The cities, mostly the player's, in the list's slots.
    let mut cities = Vec::new();
    let n = if last < 0x80000000 { last + 1 } else { 1 };
    let mut items = Vec::new();
    for _ in 0..n {
        let r = cx.rng.random();
        if r < 0.2 {
            items.push((-1, 0));
        } else {
            let mut city = Sparse::new(CITY_SIZE as usize);
            // The player's, else another of the 32 (invariants.city_record).
            let owner = if cx.rng.random() < 0.6 { pid } else { cx.rng.randrange_to(32) };
            city.put(CITY_OWNER as usize, &[owner as u8]);
            let a = place_sparse(cx, &city)?;
            cities.push(a);
            items.push((-1, a + CITY_ITEM));
        }
    }
    // (Each slot's next free one none, -1: the list's own links.)
    let slots_at = place(cx, &slots(items))?;
    let list = cx.places["city_list"];
    cx.st.write32(list + CITY_LIST_SLOTS, slots_at);
    cx.st.write32(list + CITY_LIST_LAST, last);

    // Who knows each tech, and the techs' flags.
    let masks = cx.rng.randbytes((4 * (KNOWN_BEFORE + KNOWN)) as usize);
    let known = place(cx, &masks)? + 4 * KNOWN_BEFORE;
    let game = cx.places["game"];
    cx.st.write32(game + GAME_KNOWN, known);
    cx.st.write32(cx.places["scenario_tech_count"], techs);
    let mut tech_records = Sparse::new((TECH_SIZE * nt.max(1)) as usize);
    for i in 0..nt {
        put32(&mut tech_records, TECH_SIZE * i + TECH_FLAGS, few_bits(cx.rng));
    }
    let techs_at = place_sparse(cx, &tech_records)?;
    cx.st.write32(cx.places["scenario_techs"], techs_at);

    // The buildings, great and small wonders mostly, and their cities.
    let mut data = Sparse::new((BUILDING_SIZE * nb.max(1)) as usize);
    for i in 0..nb {
        let at = BUILDING_SIZE * i;
        let rng = &mut *cx.rng;
        let kind = rng.choice(&[WONDER, WONDER, SMALL_WONDER, SMALL_WONDER, WONDER | SMALL_WONDER, 0]);
        let doubles = rng.randrange(-1, 4);
        let r = rng.random();
        let obsolete = if r < 0.3 {
            M32
        } else if r < 0.4 {
            techs
        } else {
            rng.randrange_to(KNOWN)
        };
        let any = rng.randrange_to(4);
        let required = rng.choice(&[M32, M32, government, government, any]);
        let characteristics = rng.getrandbits(12) & !(WONDER | SMALL_WONDER) | kind;
        let small = few_bits(rng);
        let wonder = few_bits(rng);
        put32(&mut data, at + BUILDING_DOUBLES_HAPPINESS_OF, doubles);
        put32(&mut data, at + BUILDING_OBSOLETE_BY, obsolete);
        put32(&mut data, at + BUILDING_REQUIRED_GOVERNMENT, required);
        put32(&mut data, at + BUILDING_CHARACTERISTICS, characteristics);
        put32(&mut data, at + BUILDING_SMALL_WONDER_FLAGS, small);
        put32(&mut data, at + BUILDING_WONDER_FLAGS, wonder);
    }
    cx.st.write32(cx.places["scenario_building_count"], buildings);
    cx.st.write_sparse(buildings_at, &data);
    cx.st.write32(cx.places["scenario_buildings"], buildings_at);
    let ids = wonder_cities(cx.rng, last, nb);
    let at = place(cx, &ids)?;
    cx.st.write32(game + GAME_WONDER_CITIES, at);

    let ids = wonder_cities(cx.rng, last, nb);
    let small = place(cx, &ids)?;
    cx.st.write32(player_at + PLAYER.offset("id", 0), pid);
    cx.st.write32(player_at + PLAYER.offset("government", 0), government);
    cx.st.write32(player_at + PLAYER.offset("unknown_15e8", 0), small);
    invariants::register(cx.st, "player", player_at);
    let doubled = (0..nb).map(|i| get_i32(&data, BUILDING_SIZE * i + BUILDING_DOUBLES_HAPPINESS_OF)).collect();
    Ok(PlayerWorld { player: player_at, techs, nt, cities, doubled })
}

pub fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    if k.base == "query-player" {
        let w = make_world(cx, edge)?;
        let player = w.player;
        cx.ctx.set(w);
        return Ok(Val::Int(player));
    }
    let w = cx.ctx.get::<PlayerWorld>().expect("a query's argument needs a query-player before it");
    let v = match k.base {
        "query-tech" => {
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[1., 1., 1., 1., 1., 1., 1., 8.]),
            };
            let own = if w.nt != 0 { cx.rng.randrange_to(w.nt.min(KNOWN)) } else { 0 };
            // None (-1), the first or last, or one of the world's.
            [M32, 0, (w.techs - 1).max(0), own, own, own, own, own][e] & M32
        }
        "query-flags" => {
            // A single bit, one its callers pass.
            let all: [i64; 21] = std::array::from_fn(|b| 1 << b);
            let called: &[i64] = match cx.ctx.function.as_str() {
                "player_count_wonders_with_flag" => &WONDER_FLAGS_CALLED,
                "player_count_wonders_with_small_flag" => &SMALL_FLAGS_CALLED,
                "player_knows_tech_with_flags" => &all,
                _ => &ANY_FLAGS,
            };
            match edge {
                Some(e) => called[e % called.len()],
                None => cx.rng.choice(called),
            }
        }
        "query-building" => {
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[1., 1., 1., 1., 1., 1., 6.]),
            };
            // A building a wonder doubles (none's field is -1, which no caller passes).
            let doubled: Vec<i64> = w.doubled.iter().copied().filter(|b| *b >= 0).collect();
            let named = if doubled.is_empty() { 0 } else { cx.rng.choice(&doubled) };
            [0, 0, 1, 2, 3, 3, named][e]
        }
        _ => {
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[5., 4., 1.]),
            };
            if e == 1 && !w.cities.is_empty() {
                cx.rng.choice(&w.cities)
            } else if e == 2 {
                cx.lay.place(cx.rng, CITY_SIZE, 0)?
            } else {
                0
            }
        }
    };
    Ok(Val::Int(v))
}

pub fn module() -> Module {
    Module {
        name: "player_queries",
        kinds: vec![
            KindDecl::new("query-player", (QUERY_WORLDS.len() * PLAYER_IDS.len()) as i64),
            KindDecl::new("query-tech", TECH_EDGES as i64),
            KindDecl::new("query-flags", FLAG_EDGES),
            KindDecl::new("query-building", BUILDING_EDGES as i64),
            KindDecl::new("query-city", CITY_EDGES as i64),
        ],
        // A query-player first: the others are of its world.
        looping: Some(Loop::First(&["query-player"])),
        value: Some(value),
        ..Module::default()
    }
}
