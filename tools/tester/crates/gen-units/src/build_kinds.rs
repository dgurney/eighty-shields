//! The kinds of builds of the scenario's records (civ3/game/build_kinds.cpp): the record whose
//! kinds the function under test gives, by its index, with the scenario's records it reads.
//!
//! - build-kinds-building: a BLDG record's index, of the scenario's buildings: the install's
//!   records, as many as one of its files has, each giving in every city and on its continent
//!   none or a building of the scenario's, in chains of any length but no cycle (over which the
//!   recursion would not end), its building whose happiness it doubles one of them, and its tech
//!   one of the scenario's;
//! - build-kinds-unit-type: a PRTO record's index, of the install's records, whose AI strategies
//!   the function reads;
//! - build-kinds-tech: a TECH record's index, with the records that name a tech that the kinds
//!   read: the 13 worker jobs that the map's table has (TFRM, whatever the scenario's count, as
//!   the function reads them) and the map's jobs as its constructor makes them
//!   (civ3/game/scenario_life.cpp, construct_job), the resources, unit types, governments,
//!   buildings and citizens, the install's records each, their techs the scenario's. The kinds
//!   of a unit type and of a building, which the tech's add, are the tester's stubs here.
//!
//! - trade-net-global: the trade network at its global, as the exit's destroyer finds it: its
//!   vtable (trade_net_initialize's), and its five arrays by tile none (no game started) or
//!   blocks of their own, which the free gives back;
//! - diplomacy-game: the game object (its global) as the AI players' negotiations of a turn read
//!   it (game_ai_diplomacy): its turn (any from 0, mostly to the turn limit's most), the players that started
//!   it (the barbarians and up to 31 more, its last player their count less one, game_start.cpp)
//!   of which some may have left it (their bits of the game's cleared), those of them that people
//!   play, and each player's id its index;
//! - good-record: a GOOD record, the install's, as the scenario's array holds one;
//! - preferences-game: the game object (its global) with its preferences, the bits of the new
//!   game's setup that a game has, those that the network game's air battles mask among them;
//! - wonder-game: the game object (its global) with its wonders' flags, one byte per BLDG record
//!   as the game allocates them (game_allocate_wonder_arrays), none or one each, of the scenario's
//!   buildings, conquests.biq's records; wonder-building, a great wonder of them (its
//!   characteristics' bit 4), which is all that game_wonder_built's callers ask of it;
//! - scenario-eras: the scenario (its global), with its four ERAS records (always four: the
//!   section's reader, civ3/game/biq/era.cpp), the install's, whose researchers' names one of
//!   them gives (scenario_researcher_name).
//!
//! Of each record the state writes only the fields the functions read (READ), as the install's
//! record has them, but where a file's index of another record would be past this scenario's.
//! A building's flags, wonder flags and small wonder flags now and then have a flag more that
//! the kinds test, as the editor sets any of them and the BLDG reader (biq_building_read,
//! 0x005dff40) takes them from the file unchecked (but for the bits it moves, which none of
//! these is), and its gains now and then another building (buildings). A unit type's AI
//! strategies now and then have a strategy more, as the editor sets any of them and the PRTO reader (unit_type_read, 0x005e54b0) takes them from the file unchecked;
//! an era's researchers now and then none, as the ERAS reader (biq_era_read, 0x005e1790) takes
//! their count unchecked and the record's clear (biq_era_clear_researchers) leaves 0.

use crate::place_sparse;
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::random::Random;
use civ3_gen::state::{Sparse, Where};
use civ3_gen_checks::{ranges, real_biq};
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;

type R<T> = Result<T, GenError>;

// The records (civ3/include/civ3/game/biq/*.h): their sizes and the fields read.
const BUILDING_SIZE: i64 = 0x110;
const BUILDING_DOUBLES_HAPPINESS_OF: i64 = 0x84;
const BUILDING_GAIN_IN_EVERY_CITY: i64 = 0x88;
const BUILDING_GAIN_ON_CONTINENT: i64 = 0x8C;
const BUILDING_REQUIRED_TECH: i64 = 0xDC;
const BUILDING_FLAGS: i64 = 0xEC;
const BUILDING_SMALL_WONDER_FLAGS: i64 = 0xF4;
const BUILDING_WONDER_FLAGS: i64 = 0xF8;
// The flags' bits that the kinds test (civ3/game/build_kinds.cpp).
const BUILDING_FLAG_BITS: &[i64] = &[
    0x2, 0x4, 0x8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200, 0x400, 0x800, 0x1000, 0x20000, 0x40000, 0x80000, 0x100000,
    0x200000, 0x400000, 0x800000, 0x1000000, 0x2000000,
];
const WONDER_BITS: &[i64] = &[0x1, 0x2, 0x4, 0x8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200, 0x400, 0x800, 0x1000, 0x2000, 0x4000];
const SMALL_WONDER_BITS: &[i64] = &[0x1, 0x2, 0x4, 0x8, 0x10, 0x20, 0x40, 0x80, 0x100];
const TYPE_SIZE: i64 = 0x138;
const TYPE_REQUIRED_TECH: i64 = 0x74;
const TYPE_AI_STRATEGIES: i64 = 0x8C;
// The AI strategies' bits that the kinds test, 0 to 17 (civ3/game/build_kinds.cpp).
const STRATEGIES: i64 = 18;
const TECH_SIZE: i64 = 0x74;
const JOB_SIZE: i64 = 0x74;
const JOB_REQUIRED_TECH: i64 = 0x48;
const GOOD_SIZE: i64 = 0x5C;
const GOOD_REQUIRED_TECH: i64 = 0x4C;
const GOVERNMENT_SIZE: i64 = 0x1E8;
const GOVERNMENT_REQUIRED_TECH: i64 = 0x1B8;
const CITIZEN_SIZE: i64 = 0x80;
const CITIZEN_REQUIRED_TECH: i64 = 0x68;
// The map's table of worker jobs (map.h's MapJob, at the map's 0x44), and each job's `adds` as
// construct_job sets it: a mine, irrigation, a fortress, a road, a railroad, none for the
// forest, jungle, forest and pollution jobs, an airfield, a radar tower, an outpost and a
// barricade (map.h's Tile overlay bits).
const MAP_JOBS: i64 = 0x44;
const MAP_JOB_SIZE: i64 = 0x14;
const JOB_ADDS: [i64; 13] = [4, 8, 0x10, 1, 2, 0, 0, 0, 0, 1 << 29, 1 << 30, 1 << 31, 1 << 28];

/// A file's count of the section's records, or `fallback` without the install's.
fn count(rng: &mut Random, tag: &str, fallback: i64) -> i64 {
    let counts = real_biq::counts(tag);
    if counts.is_empty() { fallback } else { rng.choice(counts).max(1) }
}

/// n of the install's records of a SIMPLE section, or zeros without them.
fn records(rng: &mut Random, tag: &str, n: i64, size: i64) -> Vec<Vec<u8>> {
    real_biq::records(rng, tag, n as usize).unwrap_or_else(|| vec![vec![0; size as usize]; n as usize])
}

/// n PRTO records in memory, the install's.
fn unit_types(rng: &mut Random, n: i64) -> Vec<Vec<u8>> {
    let files: Vec<Vec<u8>> = real_biq::file_records("PRTO").iter().filter_map(|b| real_biq::unit_type(b).map(|m| m.0)).collect();
    (0..n).map(|_| if files.is_empty() { vec![0; TYPE_SIZE as usize] } else { rng.choice_ref(&files).clone() }).collect()
}

/// n GOVT records in memory, the install's.
fn governments(rng: &mut Random, n: i64) -> Vec<Vec<u8>> {
    let files: Vec<Vec<u8>> = real_biq::file_records("GOVT").iter().filter_map(|b| real_biq::government(b).map(|m| m.0)).collect();
    (0..n).map(|_| if files.is_empty() { vec![0; GOVERNMENT_SIZE as usize] } else { rng.choice_ref(&files).clone() }).collect()
}

fn get(r: &[u8], at: i64) -> i64 {
    i32::from_le_bytes(r[at as usize..at as usize + 4].try_into().unwrap()) as i64
}
fn set(r: &mut [u8], at: i64, v: i64) {
    r[at as usize..at as usize + 4].copy_from_slice(&(v as i32).to_le_bytes());
}

/// A tech of the scenario's `techs` where the record names one, or none.
fn tech(rng: &mut Random, v: i64, techs: i64) -> i64 {
    if v < 0 || techs == 0 { M32 } else if v < techs { v } else { rng.randrange_to(techs) }
}

// The fields the functions read of each section's records, as (offset, bytes).
const BUILDING_READ: &[(usize, usize)] =
    &[(0x84, 0xC), (0x98, 0x10), (0xB0, 8), (0xC4, 8), (0xD0, 4), (0xD8, 8), (0xEC, 4), (0xF4, 8)];
const TYPE_READ: &[(usize, usize)] = &[(0x74, 4), (0x8C, 4)];
const TECH_READ: &[(usize, usize)] = &[(0x68, 4)];
const JOB_READ: &[(usize, usize)] = &[(0x48, 4)];
const GOOD_READ: &[(usize, usize)] = &[(0x3C, 4), (0x4C, 4)];
const GOVERNMENT_READ: &[(usize, usize)] = &[(0x1C, 8), (0x1B8, 4)];
const CITIZEN_READ: &[(usize, usize)] = &[(0x68, 0x10)];
const ERA_READ: &[(usize, usize)] = &[(0x64, 0xA4)];

/// The records' fields that `read` gives at a place of their own, and the global that points
/// to them; the array's address.
fn put_array(cx: &mut Cx, records: &[Vec<u8>], size: i64, read: &[(usize, usize)], global: &str) -> R<i64> {
    let mut data = Sparse::new((size * records.len().max(1) as i64) as usize);
    for (i, r) in records.iter().enumerate() {
        for (at, n) in read {
            data.put(size as usize * i + at, &r[*at..at + n]);
        }
    }
    let a = place_sparse(cx, &data)?;
    cx.st.write32(cx.places[global], a);
    Ok(a)
}

/// Whether the building `to` is reached from `from` through the gains `gains` give.
fn gains_reach(gains: &[[i64; 2]], from: i64, to: i64) -> bool {
    let mut seen = vec![false; gains.len()];
    let mut todo = vec![from];
    while let Some(b) = todo.pop() {
        if b == to {
            return true;
        }
        if b < 0 || b as usize >= gains.len() || seen[b as usize] {
            continue;
        }
        seen[b as usize] = true;
        todo.extend(gains[b as usize].iter().copied().filter(|g| *g != -1));
    }
    false
}

/// The scenario's buildings. A gain is none or any building of this scenario, as the BLDG reader
/// takes both from the file unchecked (biq_building_read, its freads at 0x005dffe9 and
/// 0x005e000e) and the editor offers every building; building_kinds follows the gains as far as
/// they chain, so a chain of any length is a game's, and only a cycle, over which it recurses
/// without end, is not. A real record's gain stays where it is this scenario's and closes no
/// cycle, and now and then a field gets another building that closes none.
fn buildings(cx: &mut Cx, n: i64, techs: i64) -> R<()> {
    let mut recs = records(cx.rng, "BLDG", n, BUILDING_SIZE);
    const GAINS: [i64; 2] = [BUILDING_GAIN_IN_EVERY_CITY, BUILDING_GAIN_ON_CONTINENT];
    let mut gains = vec![[-1i64; 2]; n as usize];
    let mut more = Vec::new();
    for i in 0..n as usize {
        for (f, at) in GAINS.iter().enumerate() {
            let v = get(&recs[i], *at);
            if 0 <= v && v < n && !gains_reach(&gains, v, i as i64) {
                gains[i][f] = v;
            }
        }
    }
    for i in 0..n as usize {
        for f in 0..2 {
            if cx.rng.random() < 0.1 {
                let open: Vec<i64> = (0..n).filter(|j| !gains_reach(&gains, *j, i as i64)).collect();
                if !open.is_empty() {
                    gains[i][f] = cx.rng.choice(&open);
                    more.push(BUILDING_SIZE * i as i64 + GAINS[f]);
                }
            }
        }
    }
    for i in 0..n as usize {
        for (f, at) in GAINS.iter().enumerate() {
            set(&mut recs[i], *at, gains[i][f]);
        }
        for (at, bits) in [(BUILDING_FLAGS, BUILDING_FLAG_BITS), (BUILDING_SMALL_WONDER_FLAGS, SMALL_WONDER_BITS), (BUILDING_WONDER_FLAGS, WONDER_BITS)] {
            if cx.rng.random() < 0.2 {
                let v = get(&recs[i], at) | cx.rng.choice(bits);
                set(&mut recs[i], at, v);
                more.push(BUILDING_SIZE * i as i64 + at);
            }
        }
        let doubles = get(&recs[i], BUILDING_DOUBLES_HAPPINESS_OF);
        if doubles >= n {
            set(&mut recs[i], BUILDING_DOUBLES_HAPPINESS_OF, -1);
        }
        let t = tech(cx.rng, get(&recs[i], BUILDING_REQUIRED_TECH), techs);
        set(&mut recs[i], BUILDING_REQUIRED_TECH, t);
    }
    let a = put_array(cx, &recs, BUILDING_SIZE, BUILDING_READ, "scenario_buildings")?;
    for at in more {
        let why = if GAINS.iter().any(|g| at % BUILDING_SIZE == *g) {
            "the BLDG reader (biq_building_read, 0x005dffe9 and 0x005e000e) takes the gains from the file unchecked, and the editor offers every building"
        } else {
            "the BLDG reader (biq_building_read, 0x005dff40) takes the flags from the file unchecked"
        };
        ranges::reached(cx.st, Where::Address(a + at), why, 4);
    }
    cx.st.write32(cx.places["scenario_building_count"], n);
    Ok(())
}

fn types(cx: &mut Cx, n: i64, techs: i64) -> R<()> {
    let mut recs = unit_types(cx.rng, n);
    let mut more = Vec::new();
    for (i, r) in recs.iter_mut().enumerate() {
        let t = tech(cx.rng, get(r, TYPE_REQUIRED_TECH), techs);
        set(r, TYPE_REQUIRED_TECH, t);
        if cx.rng.random() < 0.3 {
            let s = get(r, TYPE_AI_STRATEGIES) | 1 << cx.rng.randrange_to(STRATEGIES);
            set(r, TYPE_AI_STRATEGIES, s);
            more.push(i as i64);
        }
    }
    let a = put_array(cx, &recs, TYPE_SIZE, TYPE_READ, "scenario_unit_types")?;
    for i in more {
        let why = "the PRTO reader (unit_type_read, 0x005e54b0) takes the AI strategies from the file unchecked";
        ranges::reached(cx.st, Where::Address(a + TYPE_SIZE * i + TYPE_AI_STRATEGIES), why, 4);
    }
    cx.st.write32(cx.places["scenario_unit_type_count"], n);
    Ok(())
}

/// A SIMPLE section's records of the scenario, their techs its own.
fn simple(cx: &mut Cx, tag: &str, n: i64, size: i64, read: &[(usize, usize)], tech_at: i64, techs: i64, global: &str) -> R<()> {
    let mut recs = records(cx.rng, tag, n, size);
    for r in recs.iter_mut() {
        let t = tech(cx.rng, get(r, tech_at), techs);
        set(r, tech_at, t);
    }
    put_array(cx, &recs, size, read, global).map(|_| ())
}

fn tech_world(cx: &mut Cx, techs: i64) -> R<()> {
    let recs = records(cx.rng, "TECH", techs, TECH_SIZE);
    put_array(cx, &recs, TECH_SIZE, TECH_READ, "scenario_techs")?;
    cx.st.write32(cx.places["scenario_tech_count"], techs);
    simple(cx, "TFRM", JOB_ADDS.len() as i64, JOB_SIZE, JOB_READ, JOB_REQUIRED_TECH, techs, "scenario_worker_jobs")?;
    let map = cx.places["map"];
    for (j, adds) in JOB_ADDS.iter().enumerate() {
        cx.st.write32(map + MAP_JOBS + MAP_JOB_SIZE * j as i64, *adds);
    }
    let goods = count(cx.rng, "GOOD", 26);
    simple(cx, "GOOD", goods, GOOD_SIZE, GOOD_READ, GOOD_REQUIRED_TECH, techs, "scenario_goods")?;
    cx.st.write32(cx.places["scenario_good_count"], goods);
    let n = count(cx.rng, "PRTO", 141);
    types(cx, n, techs)?;
    let n = count(cx.rng, "GOVT", 8);
    let mut govs = governments(cx.rng, n);
    for r in govs.iter_mut() {
        let t = tech(cx.rng, get(r, GOVERNMENT_REQUIRED_TECH), techs);
        set(r, GOVERNMENT_REQUIRED_TECH, t);
    }
    put_array(cx, &govs, GOVERNMENT_SIZE, GOVERNMENT_READ, "scenario_governments")?;
    cx.st.write32(cx.places["scenario_government_count"], n);
    let n = count(cx.rng, "BLDG", 83);
    buildings(cx, n, techs)?;
    let n = count(cx.rng, "CTZN", 5);
    simple(cx, "CTZN", n, CITIZEN_SIZE, CITIZEN_READ, CITIZEN_REQUIRED_TECH, techs, "scenario_citizens")?;
    cx.st.write32(cx.places["scenario_citizen_count"], n);
    Ok(())
}

const ERA_SIZE: i64 = 0x10C;
// A BLDG record's characteristics and their great wonder's bit, and the game's array of the
// wonders' flags (biq/building.h, game.h).
const BUILDING_CHARACTERISTICS: usize = 0xF0;
const GREAT_WONDER: u32 = 0x4;
const GAME_WONDERS_BUILT: i64 = 0x4FC;

/// The great wonders of wonder-game's buildings.
struct Wonders(Vec<i64>);
const ERA_RESEARCHER_COUNT: i64 = 0x104;
// The game's and the players' fields (game.h, player.h).
const GAME_PREFERENCES: i64 = 0x20;
// Preferences: none, the autosaves' (Game::autosaves), the bits that an air unit's battle in a
// network game masks out (0x01800ff0, game::preferences_for) with others.
const PREFERENCES: [i64; 6] = [0, 0x2, 0x80002, 0x1800FF2, 0x40010, 0x10000000];
const GAME_TURN: i64 = 0x54;
const GAME_HUMANS: i64 = 0x64;
const GAME_PLAYER_BITS: i64 = 0x68;
const GAME_LAST_PLAYER: i64 = 0x144;
const PLAYER_SIZE: i64 = 0x20E4;
const PLAYER_ID: i64 = 0x1C;
// The trade network (trade_net.h): its fields as far as its arrays by tile, and those.
const TRADE_NET_SIZE: usize = 0x34;
const TRADE_NET_ARRAYS: [usize; 5] = [0x1C, 0x20, 0x24, 0x2C, 0x30];

fn value(cx: &mut Cx, k: &Kind, _edge: Option<usize>) -> R<Val> {
    if k.base == "wonder-game" {
        let files = real_biq::first_file_records("BLDG");
        let n = files.len() as i64;
        let mut data = Sparse::new((BUILDING_SIZE * n.max(1)) as usize);
        let mut wonders = Vec::new();
        for (i, body) in files.iter().enumerate() {
            let m = real_biq::memory("BLDG", body);
            data.put(BUILDING_SIZE as usize * i + BUILDING_CHARACTERISTICS, &m[BUILDING_CHARACTERISTICS..BUILDING_CHARACTERISTICS + 4]);
            if u32::from_le_bytes(m[BUILDING_CHARACTERISTICS..BUILDING_CHARACTERISTICS + 4].try_into().unwrap()) & GREAT_WONDER != 0 {
                wonders.push(i as i64);
            }
        }
        let a = place_sparse(cx, &data)?;
        cx.st.write32(cx.places["scenario_buildings"], a);
        cx.st.write32(cx.places["scenario_building_count"], n);
        let flags: Vec<u8> = (0..n.max(1)).map(|_| cx.rng.choice(&[0u8, 0, 1])).collect();
        let at = cx.lay.place(cx.rng, flags.len() as i64, 0)?;
        cx.st.write(at, &flags);
        let game = cx.places["game"];
        cx.st.write32(game + GAME_WONDERS_BUILT, at);
        cx.ctx.set(Wonders(wonders));
        return Ok(Val::Int(game));
    }
    if k.base == "wonder-building" {
        let w = cx.ctx.get::<Wonders>().expect("wonder-game before it").0.clone();
        return Ok(Val::Int(cx.rng.choice(&w)));
    }
    if k.base == "good-record" {
        let recs = records(cx.rng, "GOOD", 1, GOOD_SIZE);
        let mut data = Sparse::new(GOOD_SIZE as usize);
        for (at, n) in GOOD_READ {
            data.put(*at, &recs[0][*at..at + n]);
        }
        return Ok(Val::Int(place_sparse(cx, &data)?));
    }
    if k.base == "preferences-game" {
        let game = cx.places["game"];
        cx.st.write32(game + GAME_PREFERENCES, cx.rng.choice(&PREFERENCES));
        return Ok(Val::Int(game));
    }
    if k.base == "diplomacy-game" {
        let game = cx.places["game"];
        let started = match _edge {
            Some(0) => 2,
            _ => cx.rng.randrange(2, 33),
        };
        let mut bits = 1i64;
        let mut humans = 0i64;
        for p in 1..started {
            if cx.rng.random() < 0.85 {
                bits |= 1 << p;
                if cx.rng.random() < 0.2 {
                    humans |= 1 << p;
                }
            }
        }
        // Each turn's end adds one to the turn and a save's GAME record gives it back unchecked
        // (g:game+0x54's limit), past the turn limit too, which the GAME reset clamps to 1000.
        let turn = if cx.rng.random() < 0.8 { cx.rng.randrange_to(1001) } else { cx.rng.randrange(1001, i32::MAX as i64 + 1) };
        cx.st.write32(game + GAME_TURN, turn);
        cx.st.write32(game + GAME_HUMANS, humans);
        cx.st.write32(game + GAME_PLAYER_BITS, bits);
        cx.st.write32(game + GAME_LAST_PLAYER, started - 1);
        let players = cx.places["players"];
        for p in 0..32 {
            cx.st.write32(players + PLAYER_SIZE * p + PLAYER_ID, p);
        }
        return Ok(Val::Int(game));
    }
    if k.base == "trade-net-global" {
        let mut data = Sparse::new(TRADE_NET_SIZE);
        data.put_u32(0, cx.places["trade_net_vtable"]);
        let started = cx.rng.random() < 0.7;
        for at in TRADE_NET_ARRAYS {
            let a = if started { place_sparse(cx, &Sparse::new(0x40))? } else { 0 };
            data.put_u32(at, a);
        }
        if !started {
            let why = "the trade network's static constructor leaves its arrays none (trade_net_initialize), as the exit finds them when no game started";
            ranges::reached(cx.st, Where::Address(cx.places["trade_net"]), why, TRADE_NET_SIZE as i64);
        }
        return Ok(Val::Bytes(data));
    }
    if k.base == "scenario-eras" {
        let mut recs = records(cx.rng, "ERAS", 4, ERA_SIZE);
        let none = cx.rng.random() < 0.15;
        let era = cx.rng.randrange_to(4) as usize;
        if none {
            set(&mut recs[era], ERA_RESEARCHER_COUNT, 0);
        }
        let a = put_array(cx, &recs, ERA_SIZE, ERA_READ, "scenario_eras")?;
        if none {
            let why = "the ERAS reader (biq_era_read, 0x005e1790) takes the researchers' count unchecked";
            ranges::reached(cx.st, Where::Address(a + ERA_SIZE * era as i64 + ERA_RESEARCHER_COUNT), why, 4);
        }
        return Ok(Val::Int(cx.places["scenario"]));
    }
    let techs = count(cx.rng, "TECH", 83);
    let n = match k.base {
        "build-kinds-building" => {
            let n = count(cx.rng, "BLDG", 83);
            buildings(cx, n, techs)?;
            n
        }
        "build-kinds-unit-type" => {
            let n = count(cx.rng, "PRTO", 141);
            types(cx, n, techs)?;
            n
        }
        _ => {
            tech_world(cx, techs)?;
            techs
        }
    };
    Ok(Val::Int(cx.rng.randrange_to(n)))
}

pub fn module() -> Module {
    Module {
        name: "build_kinds",
        slot: Some("tile_rules"),
        kinds: vec![
            KindDecl::new("build-kinds-building", 1).wide(),
            KindDecl::new("build-kinds-unit-type", 1).wide(),
            KindDecl::new("build-kinds-tech", 1).wide(),
            KindDecl::new("scenario-eras", 1),
            KindDecl::new("trade-net-global", 1),
            KindDecl::new("diplomacy-game", 2),
            KindDecl::new("good-record", 1),
            KindDecl::new("wonder-game", 1),
            KindDecl::new("wonder-building", 1),
            KindDecl::new("preferences-game", 1),
        ],
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
