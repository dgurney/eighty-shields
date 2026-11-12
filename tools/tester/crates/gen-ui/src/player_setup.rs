//! The player setup screen's world (civ3/ui/player_setup.cpp): the scenario's civilizations and leaders,
//! the map's players and the other players' civilizations, made once a state and read by the kinds.
//!
//! - setup-civ-count, setup-map-civs: the scenario's civilizations (as many as a scenario file of the
//!   install has RACE records, random the last) and the map's players (2 to 31).
//! - setup-leader-count, setup-human, setup-leader-list: the scenario's LEAD records (none, one, a few or
//!   nine), the human's index among them (-1 for none) and the records: whether each is a human's and its
//!   civilization (-3 none, as the reader's reset leaves it, -2 random, or a RACE index).
//! - setup-civilizations: the RACE records, each with its vtable's name (slot 0xc) and a short name.
//! - setup-civs: the other players' civilizations, 31 dwords: all -1 before the screen lists them
//!   (game_set_up's fill, 0x0054e1ba, for player_setup_list_civs), else as the lists leave them (0 none,
//!   the count random, or a civilization).
//! - setup-custom-leader: the custom leader that game_set_up passes, 0xb8 bytes of its names.
//! - setup-new-game: the new game's settings that the screen reads: its difficulty, rules, and the players'
//!   civilizations of the last game (factions, final_civs), as conquests.ini's keys give them.
//! - setup-game-rules: the scenario's GAME section as the screen reads it: whether it has its own rules
//!   and victory conditions, its rules and its 13 victory conditions.
//! - player-setup-memory, player-setup-picker-memory: the screen's and a picker's place before their
//!   constructors (game_set_up's stack, 0x0054e2b5; the screen's iterator, 0x00581490).
//! - player-setup-surface: the screen at its surface (0x274).

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::M32;
use civ3_gen::state::{Sparse, Where};
use civ3_gen_checks::ranges;
use civ3_gen_checks::real_biq;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::{place as place_bytes, place_sparse};
use civ3_gen_world::cx::Cx;

/// The world of one state.
#[derive(Clone)]
pub struct SetupWorld {
    pub count: i64,
    pub map: i64,
    pub human: i64,
    /// Each LEAD record's human flag and civilization.
    pub leaders: Vec<(i64, i64)>,
    /// The other players' civilizations.
    pub civs: Vec<i64>,
}

const LEAD_SIZE: usize = 0x6C;
const RACE_SIZE: usize = 0x974;
/// The functions whose players are as game_set_up leaves them before the lists: none chosen.
const LISTING: &[&str] = &["player_setup_list_civs"];
/// The functions that the scenario's leaders shape, which run only where it has a human's.
const LED: &[&str] = &["player_setup_count_civs", "player_setup_make_civ_list"];
/// How a leader's civilization is any of the scenario's, none (-3) or random (-2).
const NO_CIV_WHY: &str = "a LEAD record's civilization, which the reader reads from the scenario's file unchecked (civ3/game/biq/leader.cpp), -3 from its reset: any of the scenario's RACE indices, or -3 or -2, which the screen's count tests (0x0058584c, 0x00585851)";

pub fn world(cx: &mut Cx) -> SetupWorld {
    if let Some(w) = cx.ctx.get::<SetupWorld>() {
        return w.clone();
    }
    let mut counts: Vec<i64> = real_biq::counts("RACE").to_vec();
    counts.sort_unstable();
    counts.dedup();
    if counts.is_empty() {
        counts.push(32);
    }
    let count = cx.rng.choice(&counts);
    // A scenario's leaders are its players, one each (the screen reads the one after the human's for
    // each other player, 0x00585842, unchecked against their count); some scenarios have none. The lists
    // that a scenario's leaders shape run only where one is the human's (player_setup_load_art).
    let led = LED.contains(&cx.ctx.function.as_str());
    let n = if led { *cx.rng.choice_ref(&[3usize, 9]) } else { *cx.rng.choice_ref(&[0usize, 3, 9]) };
    let map = if n > 0 { n as i64 } else { cx.rng.choice(&[2, 4, 8, 9, 16, 31]) };
    // The first human's (read_leaders makes the first record human where none is: -1 only without them).
    let human = if n == 0 { -1 } else { cx.rng.randrange_to(n as i64) };
    let leaders: Vec<(i64, i64)> = (0..n)
        .map(|k| {
            let k = k as i64;
            let is_human = i64::from(k == human || (k > human && cx.rng.random() < 0.3));
            let civ = match cx.rng.randrange_to(5) {
                0 => -3,
                1 => -2,
                _ => cx.rng.randrange(1, count),
            };
            (is_human, civ)
        })
        .collect();
    let listing = LISTING.contains(&cx.ctx.function.as_str());
    let civs: Vec<i64> = (0..31)
        .map(|_| {
            if listing {
                -1
            } else {
                match cx.rng.randrange_to(4) {
                    0 => 0,
                    1 => count,
                    _ => cx.rng.randrange(1, count),
                }
            }
        })
        .collect();
    let w = SetupWorld { count, map, human, leaders, civs };
    cx.ctx.set(w.clone());
    w
}

/// Victory conditions as a scenario's GAME section gives them (its 0x7c to 0xac), each of the values
/// that real games' scenarios hold.
pub fn victory(cx: &mut Cx) -> Vec<i64> {
    vec![
        cx.rng.choice(&[0, 20000, 50000]),
        cx.rng.randrange(1, 11),
        cx.rng.choice(&[20000, 100000]),
        cx.rng.choice(&[100000, 200000]),
        cx.rng.choice(&[0, 66]),
        cx.rng.choice(&[0, 66]),
        cx.rng.randrange_to(26),
        cx.rng.randrange(5, 11),
        cx.rng.randrange_to(6),
        100,
        cx.rng.randrange_to(31),
        cx.rng.choice(&[0, 1000]),
        cx.rng.choice(&[0, 100]),
    ]
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    let w = world(cx);
    match k.base {
        "setup-civ-count" => int(w.count),
        "setup-map-civs" => int(w.map),
        "setup-leader-count" => int(w.leaders.len() as i64),
        "setup-human" => int(w.human & M32),
        "setup-leader-list" => {
            if w.leaders.is_empty() {
                return int(0);
            }
            let mut data = Sparse::new(LEAD_SIZE * w.leaders.len());
            for (j, (human, civ)) in w.leaders.iter().enumerate() {
                // Whether it has its own name, the name and the gender (player_setup_load_art's).
                data.put(LEAD_SIZE * j + 4, &d(cx.rng.randrange_to(2)));
                data.put(LEAD_SIZE * j + 0xC, b"Abraham Lincoln\0");
                data.put(LEAD_SIZE * j + 0x38, &d(cx.rng.randrange_to(2)));
                data.put(LEAD_SIZE * j + 0x40, &d(cx.rng.choice(&[-2, 0, 3])));
                data.put(LEAD_SIZE * j + 8, &d(*human));
                data.put(LEAD_SIZE * j + 0x58, &d(*civ & M32));
            }
            let at = place_sparse(cx, &data)?;
            for j in 0..w.leaders.len() {
                ranges::reached(cx.st, Where::Address(at + (LEAD_SIZE * j) as i64 + 0x58), NO_CIV_WHY, 4);
            }
            int(at)
        }
        "setup-civilizations" => {
            let mut table = vec![0; 0xC];
            table.extend_from_slice(&d(entry(cx, "civilization_name")));
            let vtable = place_bytes(cx, &table)?;
            let mut data = Sparse::new(RACE_SIZE * w.count as usize);
            for j in 0..w.count as usize {
                data.put(RACE_SIZE * j, &d(vtable));
                data.put(RACE_SIZE * j + 0x9C, b"Civ\0");
            }
            int(place_sparse(cx, &data)?)
        }
        "setup-civs" => int(place_bytes(cx, &words(&w.civs))?),
        "setup-custom-leader" => {
            let mut leader = Sparse::new(0xB8);
            leader.put(0, b"Leader\0");
            leader.put(0x60, b"Noun\0");
            leader.put(0xB0, &d(cx.rng.randrange_to(2)));
            int(place_sparse(cx, &leader)?)
        }
        "setup-new-game" => {
            let mut data = Sparse::new(0x260);
            data.put(0x8, &d(cx.rng.randrange_to(8)));
            data.put(0xC, &d(cx.rng.randrange_to(0x80000)));
            let civ = |cx: &mut Cx| match cx.rng.randrange_to(5) {
                0 => -1,
                1 => 0,
                2 => w.count,
                _ => cx.rng.randrange(1, w.count),
            };
            let factions: Vec<i64> = (0..31).map(|_| civ(cx)).collect();
            let finals: Vec<i64> = (0..31).map(|_| civ(cx)).collect();
            data.put(0x10, &words(&factions));
            data.put(0x1E4, &words(&finals));
            Ok(Val::Bytes(data))
        }
        "setup-game-rules" => {
            let mut data = Sparse::new(0xB0);
            let e = edge_or_randrange(cx, edge, 4) as i64;
            data.put(0, &words(&[e & 1, e >> 1]));
            data.put(0x14, &d(cx.rng.randrange_to(438794)));
            let victory = victory(cx);
            data.put(0x7C, &words(&victory));
            Ok(Val::Bytes(data))
        }
        "player-setup-memory" => int(place(cx, 0x6CA34)?),
        "player-setup-picker-memory" => int(place(cx, 0x34D8)?),
        _ => unreachable!("player_setup has no kind {}", k.base),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("setup-civ-count", 1),
        KindDecl::new("setup-map-civs", 1),
        KindDecl::new("setup-leader-count", 1),
        KindDecl::new("setup-human", 1),
        kind("setup-leader-list", 1, &[]).wide(),
        kind("setup-civilizations", 1, &["civilization_name"]).wide(),
        KindDecl::new("setup-civs", 1),
        KindDecl::new("setup-custom-leader", 1),
        KindDecl::new("setup-new-game", 1),
        KindDecl::new("setup-game-rules", 4),
        KindDecl::new("player-setup-memory", 1).wide(),
        KindDecl::new("player-setup-picker-memory", 1).wide(),
    ];
    common::module("player_setup", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k, edge)
    })
}
