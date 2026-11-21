//! The game's dates and the time scale they are counted on
//! (civ3/game/turn_loop.cpp, date_set_turn):
//!
//! - date: a Date (civ3/include/civ3/game/game.h) as a city's founding or the game's
//!   has it: its unit (years, months or weeks), month (0 to 11), week (0 to 51) and
//!   year, the rest the driver's fill; and the GAME section's time scale it is counted
//!   on (timescale(): its seven parts' turns and their time units a turn, the start's
//!   year, month and week);
//! - turn: a turn of a game, 0 to the 600 that a time scale's parts sum to and some past
//!   them, with the parts' ends among the edge cases;
//! - history-book: the history book (history_book, as far as its 0x2760 bytes reach its
//!   year), as the turn loop asks it the years since it was last shown: that year
//!   (0x2758), the start's or one of the game's; the time scale (timescale()) and the
//!   game's turn, up to the games' last (541; the turn kind's edge cases within it and
//!   that last one, and the turn of the year 0, which the years count as 1: the first
//!   scale's 110th from -4000);
//! - fighter: the game's Fighter (civ3/include/civ3/game/fighter.h, its global), as the
//!   game's start leaves it (zeros, its .bss) or the last battle: no units (their objects
//!   are gone), its bools, an attack's direction and its opposite, and the two tiles.
//!
//! The parts' turns are read at game_setup's address, their units at auto_place_kings's in
//! the loop and at game_setup_time_units' after it (turn_loop.cpp), which the tester keeps
//! apart, so each is written at each place it is read.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{game_place, GenError};
use civ3_gen::random::Random;
use civ3_gen::state::{Sparse, State};
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_world::cx::{Cx, Places};

// civ3/include/civ3/game/biq/game_rules.h: the parts' turns and units, and the date's
// fields (game.h's Date).
const PARTS: usize = 7;
const PART_TURNS: i64 = 0x44;
const DATE_SIZE: i64 = 0x70;
const DATE_UNIT: usize = 0x5C;
// Real games' time scales (their GAME sections'): the turns of each part and its years a
// turn, the last parts unused (0 turns).
type Scale = ([i64; PARTS], [i64; PARTS]);
const SCALES: [Scale; 4] = [
    ([50, 100, 50, 50, 25, 0, 0], [50, 25, 20, 10, 5, 2, 1]),
    ([25, 50, 100, 150, 0, 0, 0], [40, 20, 10, 2, 1, 1, 1]),
    ([300, 0, 0, 0, 0, 0, 0], [1, 1, 1, 1, 1, 1, 1]),
    ([40, 30, 100, 0, 0, 0, 0], [30, 10, 1, 1, 1, 1, 1]),
];
const TURN_EDGES: [i64; 9] = [0, 1, 49, 50, 51, 150, 299, 300, 600];
// The history book's size as far as the code reads it, its year, and the game's turn
// (game.h).
const BOOK_SIZE: i64 = 0x2760;
const BOOK_YEAR: usize = 0x2758;
const BOOK_STARTED: usize = 0x26B4;
const GAME_TURN: i64 = 0x54;
// The turn whose year is 0 on the first scale from -4000, and the games' last turn
// (the record of real games: 541), which the book's turns stay within.
const YEAR_0_TURN: i64 = 110;
const TURN_MOST: i64 = 541;
const BOOK_TURN_EDGES: [i64; 9] = [0, 1, 49, 50, 51, 150, 299, 300, TURN_MOST];
// The Fighter's bytes and its fields (fighter.h).
const FIGHTER_SIZE: usize = 0x24;
const FIGHTER_FLAGS: usize = 0x08;
const FIGHTER_DIRECTIONS: usize = 0x0C;
const FIGHTER_TILES: usize = 0x14;
// The list that unit_retreat (0x005bfb60) adds to: 0x2000 entries at 0x007b51c8, a free
// one 0, beside six arrays of as many from 0x0078f1c8 and a flag at 0x007bd1c8, the
// image's uninitialised data.
const RETREAT_LIST: i64 = 0x0078F1C8;
const RETREAT_LIST_SIZE: i64 = 0x2E004;

/// The GAME section's time scale (the module's doc), one of SCALES, and the start: -4000
/// mostly, in its first month and week.
pub fn timescale(rng: &mut Random, st: &mut State, places: &Places, edge: Option<usize>) {
    let (turns, units) = match edge {
        Some(e) => &SCALES[e],
        None => rng.choice_ref(&SCALES),
    };
    for k in 0..PARTS {
        let at = 4 * k as i64;
        if let Some(a) = places.get("game_setup") {
            st.write32(a + PART_TURNS + at, turns[k]);
        }
        if let Some(a) = places.get("game_setup_auto_place_kings") {
            st.write32(a + PART_TURNS + at, units[k]);
        }
        if let Some(a) = places.get("game_setup_time_units") {
            st.write32(a + at, units[k]);
        }
    }
    let year = if rng.random() < 0.8 { -4000 } else { rng.choice(&[324, 1941]) };
    let month = rng.choice(&[1, 1, 12]);
    for (name, v) in [("game_setup_start_year", year), ("game_setup_start_month", month), ("game_setup_start_week", 1)] {
        if let Some(a) = places.get(name) {
            st.write32(*a, v);
        }
    }
}

fn date(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let mut data = Sparse::new(DATE_SIZE as usize);
    let unit = match edge {
        Some(e) => (e % 3) as i64,
        None => cx.rng.choice(&[0, 0, 1, 2]),
    };
    let month = cx.rng.randrange_to(12);
    let week = cx.rng.randrange_to(52);
    let year = cx.rng.randrange(-4000, 2050);
    for (k, v) in [unit, month, week, year].into_iter().enumerate() {
        data.put_u32(DATE_UNIT + 4 * k, v);
    }
    let a = cx.lay.place(cx.rng, DATE_SIZE, 0)?;
    cx.st.write_sparse(a, &data);
    timescale(cx.rng, cx.st, cx.places, edge.map(|e| e / 3));
    Ok(a)
}

/// The fighter's bytes (the kind's): as its constructor leaves them (no units, flags or
/// directions, the places -1; fighter::construct, civ3/game/scenario_life.cpp), or with
/// `fought` as a battle leaves them that the fight's end does not reset (one without a
/// defender, or a network game's not fought here; civ3/game/fight.cpp).
pub fn fighter(rng: &mut Random, fought: bool) -> [u8; FIGHTER_SIZE] {
    let mut data = [0u8; FIGHTER_SIZE];
    if fought {
        let d = rng.randrange(1, 9);
        for b in &mut data[FIGHTER_FLAGS..FIGHTER_FLAGS + 4] {
            *b = rng.randrange_to(2) as u8;
        }
        // Its retreats (defender's, attacker's): the set-up lets only one side retreat, and
        // neither where both could (civ3/game/combat.cpp, set_up).
        if data[FIGHTER_FLAGS] != 0 && data[FIGHTER_FLAGS + 1] != 0 {
            data[FIGHTER_FLAGS] = 0;
            data[FIGHTER_FLAGS + 1] = 0;
        }
        // neighbor_offset's directions (1 to 8) and their opposites: the image's table
        // path_opposite (0x006705e8), 0, 5, 6, 7, 8, 1, 2, 3, 4 (overrides.toml).
        let opposite = (d + 3) % 8 + 1;
        data[FIGHTER_DIRECTIONS..FIGHTER_DIRECTIONS + 4].copy_from_slice(&(d as u32).to_le_bytes());
        data[FIGHTER_DIRECTIONS + 4..FIGHTER_DIRECTIONS + 8].copy_from_slice(&(opposite as u32).to_le_bytes());
        for k in 0..4 {
            let v = rng.randrange_to(20) as u32;
            data[FIGHTER_TILES + 4 * k..FIGHTER_TILES + 4 * k + 4].copy_from_slice(&v.to_le_bytes());
        }
    } else {
        data[FIGHTER_TILES..].fill(0xFF);
    }
    data
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    Ok(Val::Int(match k.base {
        "date" => date(cx, edge)?,
        "history-book" => {
            let year_0 = edge == Some(BOOK_TURN_EDGES.len());
            timescale(cx.rng, cx.st, cx.places, if year_0 { Some(0) } else { None });
            if year_0 {
                if let Some(a) = cx.places.get("game_setup_start_year") {
                    cx.st.write32(*a, -4000);
                }
            }
            let turn = match edge {
                _ if year_0 => YEAR_0_TURN,
                Some(e) => BOOK_TURN_EDGES[e],
                None => cx.rng.randrange_to(TURN_MOST + 1),
            };
            cx.st.write32(cx.places["game"] + GAME_TURN, turn);
            let mut data = Sparse::new(BOOK_SIZE as usize);
            let year = match cx.rng.randrange_to(4) {
                0 | 1 => -4000,
                2 => cx.rng.randrange(-4000, 1000),
                _ => cx.rng.randrange(1000, 2051),
            };
            data.put_u32(BOOK_YEAR, year);
            // The byte whose bit 0 a game's start sets (history_book_start's), the constructor's 0 or
            // an earlier game's.
            if cx.ctx.function == "history_book_start" {
                data.put(BOOK_STARTED, &[cx.rng.choice(&[0u8, 1])]);
            }
            let a = cx.lay.place(cx.rng, BOOK_SIZE, 0)?;
            cx.st.write_sparse(a, &data);
            a
        }
        "fighter" => {
            let a = cx.lay.place(cx.rng, FIGHTER_SIZE as i64, 0)?;
            let fought = match edge {
                Some(e) => e == 1,
                None => cx.rng.random() < 0.7,
            };
            cx.st.write(a, &fighter(cx.rng, fought));
            // The list that a defender's retreat adds to (unit_retreat), empty as the
            // loader leaves it.
            cx.st.write_zeros(game_place(RETREAT_LIST), RETREAT_LIST_SIZE);
            a
        }
        _ => match edge {
            Some(e) => TURN_EDGES[e],
            None => cx.rng.randrange_to(650),
        },
    }))
}

pub fn module() -> Module {
    Module {
        name: "dates",
        slot: Some("tile_rules"),
        kinds: vec![
            KindDecl::new("date", SCALES.len() as i64 * 3),
            KindDecl::new("turn", TURN_EDGES.len() as i64),
            KindDecl::new("fighter", 2),
            KindDecl::new("history-book", TURN_EDGES.len() as i64 + 1),
        ],
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
