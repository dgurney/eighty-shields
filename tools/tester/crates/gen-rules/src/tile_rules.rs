//! The scenario's rules that a tile's methods look up
//! (civ3/game/tile_methods.cpp):
//!
//! - rule-jobs: the scenario's worker jobs (a global, scenario_worker_jobs), JOBS of
//!   random bytes but for their techs, each none (-1), one of the scenario's TECHS or now
//!   and then its count (which the check of a tech takes for one no one has); the
//!   scenario's tech count, and the game's mask of the players who know each tech (game.h's
//!   0x4f4), random;
//! - rule-terrains: the scenario's terrains (a global, scenario_terrains), the 14 TERR
//!   records whole as the constructor's clamps and the reader leave them (terrains();
//!   civ3/game/biq/terrain.cpp), and their count;
//! - rule-map: the map that the tiles' terrain rules ask for a terrain's TERR record (a
//!   global, tile_map): random bytes but for its vtable, whose slot 0x8c
//!   (Map::scenario_record_slot) writes the record of the terrain asked for, of the map's
//!   TERRAINS (rule_terrain_record), and the terrain each worker job makes (map.h's 0x54,
//!   0x14 apart), one of the 14 or any (14); each record's worker job (0x70) none or one of
//!   the JOBS, and its pollution effect (0x74) none, a terrain or any.
//!
//! The terrain type and base terrain that the rules ask the tile for are the callbacks
//! tile_terrain_index (one of the TERRAINS) and the owners of the tile's city and building
//! tile_player_index (none or one of the 32 players), gen_stubs' CALLBACKS.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{Sparse, State};
use civ3_gen_checks::real_biq;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_stubs::marks::tile_rules::{MAP_RECORDS, TERR_SIZE};
use civ3_gen_world::cx::{Cx, Guests, Places};
use std::sync::OnceLock;

// The worker jobs (13 of 0x74, the tech each needs at 0x48), the techs, and the game's mask
// of who knows each.
const JOB_SIZE: usize = 0x74;
pub const JOBS: i64 = 13;
const JOB_TECH: usize = 0x48;
const TECHS: i64 = 8;
const GAME_KNOWN: i64 = 0x4F4;
// The terrains (14 TERR records of 0xf0), their worker job and pollution effect, and the
// map's terrain made by each worker job.
pub const TERRAINS: i64 = 14;
const TERR_JOB: usize = 0x70;
const TERR_POLLUTION: usize = 0x74;
const MAP_SIZE: usize = MAP_RECORDS as usize + 4;
const MAP_JOB_TERRAINS: usize = 0x54;
const MAP_JOB_STRIDE: usize = 0x14;
const ANY: i64 = 14;
// A TERR record's fields (civ3/include/civ3/game/biq/terrain.h).
const ALLOW: usize = 0x78;
const LANDMARK_ENABLED: usize = 0x84;
const LANDMARK_YIELDS: usize = 0x88;
// A terrain's name and its landmark's (biq/terrain.h).
const TERR_NAME: usize = 0x0C;
const TERR_LANDMARK_NAME: usize = 0xA8;
// The resources the terrains' bits are of (GOOD records), and the jobs that change a terrain
// (planting and clearing a forest, clearing wetlands).
const GOODS: i64 = 26;

fn place(rng: &mut Random, lay: &mut Layout, st: &mut State, data: &Sparse) -> Result<i64, GenError> {
    let a = lay.place(rng, data.len() as i64, 0)?;
    st.write_sparse(a, data);
    Ok(a)
}

fn place_bytes(rng: &mut Random, lay: &mut Layout, st: &mut State, data: &[u8]) -> Result<i64, GenError> {
    let a = lay.place(rng, data.len() as i64, 0)?;
    st.write(a, data);
    Ok(a)
}

/// The worker jobs (the module's doc): their address.
pub fn jobs(rng: &mut Random, lay: &mut Layout, st: &mut State, places: &Places) -> Result<i64, GenError> {
    let mut data = Sparse::new(JOB_SIZE * JOBS as usize);
    for k in 0..JOBS as usize {
        let r = rng.random();
        let tech = if r < 0.3 {
            -1
        } else if r < 0.35 {
            TECHS
        } else {
            rng.randrange_to(TECHS)
        };
        data.put_u32(JOB_SIZE * k + JOB_TECH, tech);
    }
    st.write32(places["scenario_tech_count"], TECHS);
    let known: Vec<u8> = (0..4 * TECHS).map(|_| rng.getrandbits(8) as u8).collect();
    let at = place_bytes(rng, lay, st, &known)?;
    st.write32(places["game"] + GAME_KNOWN, at);
    place(rng, lay, st, &data)
}

/// The map of the terrains' records (the module's doc): its address.
pub fn rule_map(rng: &mut Random, lay: &mut Layout, st: &mut State, guests: &Guests) -> Result<i64, GenError> {
    let mut records = Sparse::new(TERR_SIZE as usize * TERRAINS as usize);
    for k in 0..TERRAINS as usize {
        let job = if rng.random() < 0.4 { -1 } else { rng.randrange_to(JOBS) };
        let r = rng.random();
        let pollution = if r < 0.4 {
            -1
        } else if r < 0.55 {
            ANY
        } else {
            rng.randrange_to(TERRAINS)
        };
        records.put_u32(TERR_SIZE as usize * k + TERR_JOB, job);
        records.put_u32(TERR_SIZE as usize * k + TERR_POLLUTION, pollution);
    }
    let vtable = lay.place(rng, 0x90, 0)?;
    st.write32(vtable + 0x8C, guests["rule_terrain_record"].entry());
    let mut data = Sparse::new(MAP_SIZE);
    data.put_u32(0, vtable);
    for j in 0..JOBS as usize {
        let t = if rng.random() < 0.2 { ANY } else { rng.randrange_to(TERRAINS) };
        data.put_u32(MAP_JOB_TERRAINS + MAP_JOB_STRIDE * j, t);
    }
    let at = place(rng, lay, st, &records)?;
    data.put_u32(MAP_RECORDS as usize, at);
    place(rng, lay, st, &data)
}

/// conquests.biq's terrains' names and their landmarks' names, from the install's file, once.
fn names() -> &'static [(Vec<u8>, Vec<u8>)] {
    static NAMES: OnceLock<Vec<(Vec<u8>, Vec<u8>)>> = OnceLock::new();
    NAMES.get_or_init(|| {
        let text = |r: &[u8], at: usize| {
            let raw = &r[at..at + 32];
            raw[..raw.iter().position(|b| *b == 0).unwrap_or(32)].to_vec()
        };
        real_biq::first_file_records("TERR")
            .iter()
            .filter_map(|r| real_biq::terrain(r))
            .map(|r| (text(&r.0, TERR_NAME), text(&r.0, TERR_LANDMARK_NAME)))
            .collect()
    })
}

/// The TERR records (the module's doc): their address, with their count written. Each field
/// of the game's ranges: the bonuses and yields the constructor clamps (0 to 25, the defence
/// -100 to 1000) as real rules have them, the impassabilities and what may be built a byte
/// each, the flags' four low bits, which the default derives (bit 0 and 1 from the
/// impassabilities), and the resources it may have, a bit each of its own block, which no
/// terrain borrows.
pub fn terrains(rng: &mut Random, lay: &mut Layout, st: &mut State, places: &Places) -> Result<i64, GenError> {
    let size = TERR_SIZE as usize;
    let mut data = Sparse::new(size * TERRAINS as usize);
    let names = names();
    for k in 0..TERRAINS as usize {
        let at = size * k;
        let (impassable, wheeled) = (rng.random() < 0.1, rng.random() < 0.2);
        // A few resources' bits a byte, as real rules' terrains have them.
        let mut bits = [0u8; ((GOODS + 7) / 8) as usize];
        for b in &mut bits {
            let n = rng.randrange_to(4) as usize;
            *b = rng.sample(&[0u8, 1, 2, 3, 4, 6, 7], n).iter().map(|x| 1u8 << x).sum();
        }
        let resource_bits = place_bytes(rng, lay, st, &bits)?;
        let irrigation = rng.randrange_to(2);
        let mining = rng.randrange_to(3);
        let road = rng.randrange_to(2);
        let defence = rng.choice(&[0, 10, 25, 50, 100]);
        let movement = rng.choice(&[1, 1, 2, 3]);
        let food = rng.randrange_to(4);
        let shields = rng.randrange_to(4);
        let commerce = rng.randrange_to(3);
        let job = rng.choice(&[M32, M32, 5, 6, 7]);
        let pollution = if rng.random() < 0.6 { M32 } else { rng.randrange_to(TERRAINS) };
        let landmark_defence = rng.choice(&[0, 25, 50]);
        let flags = impassable as i64 | (wheeled as i64) << 1 | rng.randrange_to(2) << 2;
        for (field, v) in [
            (0x04, 0),
            (0x08, resource_bits),
            (0x4C, irrigation),
            (0x50, mining),
            (0x54, road),
            (0x58, defence),
            (0x5C, movement),
            (0x60, GOODS),
            (0x64, food),
            (0x68, shields),
            (0x6C, commerce),
            (TERR_JOB, job),
            (TERR_POLLUTION, pollution),
            (0x80, 3),
            (0xA4, landmark_defence),
            (0xE8, flags),
            (0xEC, 50),
        ] {
            data.put_u32(at + field, v);
        }
        let allow = [
            rng.choice(&[0u8, 1, 1]),
            rng.choice(&[0u8, 1, 1]),
            impassable as u8,
            wheeled as u8,
            rng.choice(&[0u8, 1]),
            rng.choice(&[0u8, 1]),
            rng.choice(&[0u8, 1]),
            rng.choice(&[0u8, 1]),
        ];
        data.put(at + ALLOW, &allow);
        data.put(at + LANDMARK_ENABLED, &[rng.choice(&[0u8, 0, 1])]);
        data.put_u32(at, 0);
        // Its name and its landmark's, conquests.biq's k'th terrain's, which the tile's info and the
        // unit's box show (terrain_name, terrain_landmark_name).
        for (field, have) in [
            (TERR_NAME, names.get(k).map_or(&b"Terrain"[..], |n| n.0.as_slice())),
            (TERR_LANDMARK_NAME, names.get(k).map_or(&b"Landmark"[..], |n| n.1.as_slice())),
        ] {
            let mut name = [0u8; 32];
            let n = have.len().min(32);
            name[..n].copy_from_slice(&have[..n]);
            data.put(at + field, &name);
        }
        // A TERR record's landmark's yields (food, shields, commerce), bonuses (irrigation,
        // mining, road), movement cost and defence, as real rules' landmarks have them (the
        // reader leaves them as the file has them).
        let landmark = [
            rng.randrange_to(4),
            rng.randrange_to(4),
            rng.randrange_to(3),
            rng.randrange_to(2),
            rng.randrange_to(3),
            rng.randrange_to(3),
            rng.choice(&[1, 1, 2, 3]),
        ];
        for (i, v) in landmark.iter().enumerate() {
            data.put_u32(at + LANDMARK_YIELDS + 4 * i, *v);
        }
    }
    let a = place(rng, lay, st, &data)?;
    st.write32(places["scenario_terrains"], a);
    st.write32(places["scenario_terrain_count"], TERRAINS);
    Ok(a)
}

fn value(cx: &mut Cx, k: &Kind, _edge: Option<usize>) -> Result<Val, GenError> {
    Ok(Val::Int(match k.base {
        "rule-jobs" => jobs(cx.rng, cx.lay, cx.st, cx.places)?,
        "rule-terrains" => terrains(cx.rng, cx.lay, cx.st, cx.places)?,
        _ => rule_map(cx.rng, cx.lay, cx.st, cx.guests)?,
    }))
}

pub fn module() -> Module {
    Module {
        name: "tile_rules",
        kinds: vec![
            KindDecl::new("rule-jobs", 1),
            KindDecl::new("rule-map", 1).guests(&[("rule_terrain_record", None)]),
            KindDecl::new("rule-terrains", 1),
        ],
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
