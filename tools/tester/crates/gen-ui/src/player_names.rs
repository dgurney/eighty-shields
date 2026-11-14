//! The players' names, titles and colours, and their civilizations' players
//! (civ3/game/player_names.cpp).
//!
//! - names-player: a player of the players' array with its civilization: the scenario's RACE
//!   records (one to four), each with the texts and genders its getters give and a vtable of the
//!   game's getters (city_turn's CIV_COPIED); the player's race one of them, and its custom
//!   leader's name, title, formal name, noun and adjective each set or empty, as the new game's
//!   screen and a network game's setup copy each one that is set (game_start.cpp's
//!   player_set_custom_leader; prefs.cpp reads them one by one), with the custom leader's gender;
//! - names-civilization: one of the scenario's RACE records, its id its index, with the players'
//!   races, the game's last player and its races in play that the lookups of its player read;
//! - names-government: a GOVT record's index, with the scenario's records: their ruler titles' pairs
//!   in use (one to four, as the editor allows, or none, which the code also takes) and each pair's
//!   masculine and feminine titles, the feminine sometimes empty as in the game's own rules.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_cities::city_turn::{CIV_COPIED, CIV_SIZE, CIV_TEXTS};
use civ3_gen_core::registry::{CopyRule, KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::place_sparse;
use civ3_gen_world::cx::Cx;

const PLAYER_SIZE: i64 = 0x20E4;
const PLAYER_RACE: i64 = 0x20;
// The custom leader's texts (player.h) and its gender.
const CUSTOM: [(i64, i64, &[u8]); 5] =
    [(0x10FC, 0x20, b"Bob"), (0x111C, 0x18, b"Chieftain"), (0x1134, 0x28, b"Bobbish Realm"), (0x115C, 0x28, b"Bobs"), (0x1184, 0x28, b"Bobbish")];
const CUSTOM_GENDER: i64 = 0x11AC;
// A RACE record's genders, id and plurality (civilization.h).
const CIV_LEADER_GENDER: i64 = 0x910;
const CIV_GENDER: i64 = 0x914;
const CIV_ID: i64 = 0x91C;
const CIV_PLURALITY: i64 = 0x958;
const CIVS: i64 = 4;
// The game's races in play and its last player (game.h).
const GAME_RACES: i64 = 0x6C;
const GAME_LAST_PLAYER: i64 = 0x144;
// A GOVT record (government.h): its ruler titles, four pairs of 32 bytes each, and the pairs in use.
const GOV_SIZE: i64 = 0x1E8;
const GOV_TITLES: i64 = 0x8C;
const GOV_TITLE_PAIRS: i64 = 0x1B4;
const GOVS: i64 = 4;
const TITLES: [&[u8]; 4] = [b"Chief", b"King", b"Emperor", b"Premier"];
const FEMININE: [&[u8]; 4] = [b"Chieftess", b"Queen", b"Empress", b""];

const PLAYER_EDGES: i64 = 4;
const CIVILIZATION_EDGES: i64 = 3;
const GOVERNMENT_EDGES: i64 = 3;

/// The scenario's RACE records, `n` of them, whose name getters are the game's where the test has
/// their copies (`getters`); their address.
fn civilizations(cx: &mut Cx, n: i64, getters: bool) -> R<i64> {
    let vtable = if getters {
        let slots: Vec<(i64, String)> = CIV_COPIED.iter().map(|(slot, name)| (*slot, format!("copy:{name}"))).collect();
        let slots: Vec<(i64, &str)> = slots.iter().map(|(s, n)| (*s, n.as_str())).collect();
        Some(table(cx, &slots)?)
    } else {
        None
    };
    let mut data = Sparse::new((CIV_SIZE * n) as usize);
    let mut genders = Vec::new();
    for i in 0..n {
        let at = (CIV_SIZE * i) as usize;
        if let Some(v) = vtable {
            data.put(at, &d(v));
        }
        for (off, text) in CIV_TEXTS {
            let mut t = cx.rng.choice(&text).to_vec();
            t.push(0);
            data.put(at + off as usize, &t);
        }
        // The leader's gender and the civilization's grammar, which the getters publish: its gender, which the
        // RACE reader takes unchecked (civ3/game/biq/civilization.cpp; every install's record has 0), and
        // singular or plural.
        data.put(at + CIV_LEADER_GENDER as usize, &d(cx.rng.randrange_to(2)));
        let gender = cx.rng.choice(&[0, 0, 1, 2, 7]);
        data.put(at + CIV_GENDER as usize, &d(gender));
        if gender != 0 {
            genders.push(at as i64 + CIV_GENDER);
        }
        data.put(at + CIV_PLURALITY as usize, &d(cx.rng.randrange_to(2)));
        data.put(at + CIV_ID as usize, &d(i));
    }
    let at = place_sparse(cx, &data)?;
    for off in genders {
        reached_bytes(cx, at + off, "a RACE record's gender, which its reader takes unchecked", 4);
    }
    cx.st.write(cx.places["scenario_civilizations"], &d(at));
    Ok(at)
}

fn names_player(cx: &mut Cx, edge: Option<usize>) -> R<Val> {
    let n = cx.rng.randrange(1, CIVS + 1);
    civilizations(cx, n, true)?;
    // The player: the barbarians, the last, or any; its texts each set or not, all of them in the edge
    // cases' first and none in their second.
    let k = match edge {
        Some(0) => 0,
        Some(1) => 31,
        _ => cx.rng.randrange_to(32),
    };
    let player = cx.places["players"] + PLAYER_SIZE * k;
    cx.st.write(player + PLAYER_RACE, &d(cx.rng.randrange_to(n)));
    for (off, size, text) in CUSTOM {
        let on = match edge {
            Some(2) => true,
            Some(3) => false,
            _ => cx.rng.random() < 0.4,
        };
        let mut data = vec![0u8; size as usize];
        if on {
            data[..text.len()].copy_from_slice(text);
        }
        cx.st.write(player + off, &data);
    }
    cx.st.write(player + CUSTOM_GENDER, &d(cx.rng.randrange_to(2)));
    int(player)
}

fn names_civilization(cx: &mut Cx, edge: Option<usize>) -> R<Val> {
    let n = cx.rng.randrange(1, CIVS + 1);
    let civs = civilizations(cx, n, false)?;
    // The players' races, mostly of the records, and the game's last player: the players in the game
    // count up from 0 (game_start.cpp).
    let players = cx.places["players"];
    for k in 0..32 {
        cx.st.write(players + PLAYER_SIZE * k + PLAYER_RACE, &d(cx.rng.randrange_to(n)));
    }
    let last = match edge {
        Some(0) => 31,
        Some(1) => 0,
        _ => cx.rng.randrange_to(32),
    };
    let game = cx.places["game"];
    cx.st.write(game + GAME_LAST_PLAYER, &d(last));
    let races: i64 = (0..n).filter(|_| cx.rng.random() < 0.6).map(|i| 1 << i).sum();
    cx.st.write(game + GAME_RACES, &d(races));
    let i = match edge {
        Some(2) => n - 1,
        _ => cx.rng.randrange_to(n),
    };
    int(civs + CIV_SIZE * i)
}

fn names_government(cx: &mut Cx, edge: Option<usize>) -> R<Val> {
    let mut data = Sparse::new((GOV_SIZE * GOVS) as usize);
    for g in 0..GOVS {
        let at = GOV_SIZE * g;
        let pairs = match edge {
            Some(0) => 0,
            Some(1) => 4,
            _ => cx.rng.choice(&[0, 1, 2, 3, 4, 4]),
        };
        data.put((at + GOV_TITLE_PAIRS) as usize, &d(pairs));
        for p in 0..4 {
            let mut masculine = vec![0u8; 32];
            masculine[..TITLES[p].len()].copy_from_slice(TITLES[p]);
            let mut feminine = vec![0u8; 32];
            let f = if cx.rng.random() < 0.3 { &b""[..] } else { FEMININE[p] };
            feminine[..f.len()].copy_from_slice(f);
            data.put((at + GOV_TITLES + 64 * p as i64) as usize, &masculine);
            data.put((at + GOV_TITLES + 64 * p as i64 + 32) as usize, &feminine);
        }
    }
    let at = place_sparse(cx, &data)?;
    cx.st.write(cx.places["scenario_governments"], &d(at));
    int(match edge {
        Some(2) => GOVS - 1,
        _ => cx.rng.randrange_to(GOVS),
    })
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    match k.base {
        "names-player" => names_player(cx, edge),
        "names-civilization" => names_civilization(cx, edge),
        _ => names_government(cx, edge),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("names-player", PLAYER_EDGES),
        KindDecl::new("names-civilization", CIVILIZATION_EDGES),
        KindDecl::new("names-government", GOVERNMENT_EDGES),
    ];
    Module {
        copies: vec![CopyRule { slot: "civ", names: &[], bases: &["names-player"] }],
        ..common::module("player_names", kinds, value)
    }
}
