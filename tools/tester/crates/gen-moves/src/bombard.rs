//! Bombardment (civ3/game/bombard.cpp), nuclear and missile strikes, interceptions and kill
//! credit.

use crate::unit_move::{self, read_bytes, MOVE_GUESTS};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::state::{Placed, State, Where};
use civ3_gen_checks::ranges;
use civ3_gen_core::registry::{CopyRule, KindDecl, Loop, Module};
use civ3_gen_units::city_queries::{self as cq, CityQuery, Table};
use civ3_gen_units::unit_queries::{self as uq, Query, UnitRules};
use civ3_gen_units::{le_words, pick, place, place_sparse, read32, slots};
use civ3_gen_world::cx::{Ctx, Cx};
use civ3_gen_world::objects::WorldMap;
use std::path::Path;
use std::sync::{Arc, LazyLock, OnceLock};

type R<T> = Result<T, GenError>;

// The unit types' fields that bombardment reads.
const TYPE_SIZE: i64 = 0x138;
const BOMBARD: i64 = 0x48;
const RATE: i64 = 0x6C;
const ABILITIES: i64 = 0x88;
// Lethal land and sea bombardment, without which a defender keeps a hit point.
const LETHAL: [i64; 2] = [0x1B, 0x1C];
const UNIT_X: i64 = 0x24;
const UNIT_DAMAGE: i64 = 0x4C;
const UNIT_BOMBARD_TARGET: i64 = 0x1E0;
const NEIGHBOUR: i64 = -500 & M32;
const FIRST: &[&str] = &["bombard-unit", "air-unit", "strike-order-unit", "credit-unit", "moves-animator", "frame-animator"];
// The queue's arrays (bombard.cpp's queue), by their offsets in mp_object: the times and the started flags, and
// the entries' other dwords and bytes, which an insertion moves up with them. 0x2000 entries each.
const QUEUE_ENTRIES: usize = 0x2000;
const QUEUE_TIME: i64 = 0x3A268;
const QUEUE_STARTED: i64 = 0x2268;
const QUEUE_DWORDS: [i64; 6] = [0x4268, 0xC268, 0x14268, 0x28268, 0x30268, 0x72268];
const QUEUE_BYTES: [i64; 3] = [0x1C268, 0x1E268, 0x38268];
// The queue of moves after it (animation_queue.cpp's queue_move): its times and its other arrays.
const MOVE_TIME: i64 = 0x6A268;
const MOVE_DWORDS: [i64; 4] = [0x44268, 0x4C268, 0x54268, 0x5C268];
const MOVE_BYTES: [i64; 3] = [0x64268, 0x66268, 0x68268];

static STRIKE_GUESTS: LazyLock<Vec<(&'static str, Option<i64>)>> = LazyLock::new(|| {
    let mut out = MOVE_GUESTS.clone();
    out.push(("nuke_terrain_rule", None));
    out
});

// The file of zeros as large as the queue's times, which a state's driver reads (its F line) rather than the
// spec, named under the data directory. The bytes are held here, so nothing need be written there.
static ZEROS_PATH: OnceLock<String> = OnceLock::new();
static NOT_STARTED: LazyLock<Arc<[u8]>> = LazyLock::new(|| vec![0u8; QUEUE_ENTRIES].into());
static ZEROS: LazyLock<Arc<[u8]>> = LazyLock::new(|| vec![0u8; 4 * QUEUE_ENTRIES].into());

fn keep_zeros(_game: &Path, data: &Path) {
    let path = data.join("bombard").join("queue-zeros.bin");
    let _ = ZEROS_PATH.set(path.to_str().expect("a UTF-8 path").to_owned());
}

struct Bombard {
    city: i64,
    x: i64,
    y: i64,
    target: (i64, i64),
}
struct CreditWinner(i64);
struct CreditLoser(i64);
struct StrikeTarget((i64, i64));
struct Air {
    rival: i64,
    x: i64,
    y: i64,
}

fn query(ctx: &Ctx) -> Query {
    ctx.get::<Query>().expect("a world's query").clone()
}

fn unit_rules(ctx: &Ctx) -> UnitRules {
    *ctx.get::<UnitRules>().expect("a world's unit types")
}

fn world_map(ctx: &Ctx) -> WorldMap {
    ctx.world_map.clone().expect("a world's map")
}

fn make_world(cx: &mut Cx, edge: Option<usize>, strike: bool) -> R<i64> {
    let city = if strike {
        unit_move::make_world(cx, edge)?;
        let cities = cx.ctx.get::<CityQuery>().expect("a world's cities");
        cities.cities[cities.own as usize]
    } else {
        cq::make_world(cx, None, true)?
    };
    let q = query(cx.ctx);
    let r = unit_rules(cx.ctx);
    // The players' tables of the improvements they have without building them, which a city's defence against a
    // bombard asks (has_improvement), as the cities' own worlds have them.
    let key_index = cx.guests["hash_key_index"].entry();
    let words: Vec<i64> = (0..7).map(|k| if k == 6 { key_index } else { cx.rng.getrandbits(32) }).collect();
    let vtable = place(cx, &le_words(words))?;
    let n = read32(cx.st, cx.places["scenario_building_count"]);
    let players = cx.places["players"];
    let hashes = cx.places["players_hash"];
    for k in 0..cq::PLAYERS {
        let kind = cx.rng.choice(&[Table::Absent, Table::Empty, Table::Keys]);
        let data = cq::hash_table(cx, kind, n, vtable)?;
        cx.st.write(players + cq::PLAYER_SIZE * k + cq::PLAYER_HASH, &data);
        cx.st.write(hashes + cq::PLAYER_SIZE * k, &data);
    }
    let e = edge.unwrap_or_else(|| pick(cx.rng, &[1.0, 1.0, 1.0, 12.0]));
    for t in 0..r.n {
        // (Of the install's PRTO records' rates, 0 to 3.)
        let rate = if cx.rng.random() < 0.85 { cx.rng.choice(&[1, 1, 2, 3]) } else { 0 };
        cx.st.write32(r.types + TYPE_SIZE * t + RATE, rate);
    }
    // The units' damage small, as real games' (0 to 4), so that most can defend and some die.
    for u in units_of(&q) {
        cx.st.write32(u + UNIT_DAMAGE, cx.rng.choice(&[0, 0, 1, 2, 3, 4]));
    }
    let own = r.types + TYPE_SIZE * q.unit_type;
    // A type without a bombard strength only for the roll, which checks for one: the game's other bombards come from
    // a bombard order or a battle's collateral damage, which a type with a bombard strength gives.
    let any = cx.rng.randrange(1, 9);
    let first = if cx.ctx.function == "fighter_bombard_roll" { 0 } else { 1 };
    cx.st.write32(own + BOMBARD, [first, 1, 255, any][e]);
    // Its own rate of fire mostly higher, so that its rounds kill, and the screen mostly its owner's, so that the battle
    // is shown.
    if cx.rng.random() < 0.7 {
        cx.st.write32(own + RATE, cx.rng.randrange(2, 7));
    }
    if let Some(a) = cx.places.get("screen_player") {
        if cx.rng.random() < 0.5 {
            cx.st.write32(*a, q.owner);
        }
    }
    // The abilities' top byte, which holds the lethal ones, random but for them, and never bit 31, which no PRTO record
    // of the install has.
    let mut top = cx.rng.getrandbits(7);
    for a in LETHAL {
        top = top & !(1 << (a - 24)) | i64::from(cx.rng.random() < 0.5) << (a - 24);
    }
    cx.st.write(own + ABILITIES + 3, &[top as u8]);
    // The city's size, which a bombard of its population needs above 1.
    let size = if cx.rng.random() < 0.9 { cx.rng.choice(&[1, 0, 3, 5, 8]) } else { cx.rng.randrange(-2, 30) };
    cx.st.write32(city + 0x138, size);
    let (x, y) = {
        let cities = cx.ctx.get::<CityQuery>().unwrap();
        (cities.x, cities.y)
    };
    cx.ctx.set(Bombard { city, x, y, target: (0, 0) });
    // The target of its automatic bombardment.
    let width = world_map(cx.ctx).width;
    let near: Vec<(i64, i64)> = q.near_units.iter().map(|n| (n.1, n.2)).collect();
    let target = match cx.rng.randrange_to(5) {
        0 | 1 => (x, y),
        2 if near.is_empty() => (q.x, q.y),
        2 => cx.rng.choice(&near),
        3 => (-1, -1),
        _ => ((q.x + 3).rem_euclid(width), if q.y > 0 { q.y - 1 } else { q.y + 1 }),
    };
    cx.st.write(q.unit + UNIT_BOMBARD_TARGET, &le_words([target.0, target.1]));
    Ok(q.unit)
}

fn units_of(q: &Query) -> Vec<i64> {
    let mut units = vec![q.unit];
    units.extend(&q.stack);
    units.extend(&q.near);
    units
}

/// A value of one of KINDS, with the edge'th case in edge states.
fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    let base = k.base;
    let v = match base {
        "credit-unit" => {
            cx.ctx.unit_kinds.insert("battle-unit");
            make_world(cx, edge, true)?;
            credit_world(cx)?
        }
        "credit-loser" => {
            if let Some(l) = cx.ctx.get::<CreditLoser>() {
                return Ok(Val::Int(l.0));
            }
            let q = query(cx.ctx);
            let winner = cx.ctx.get::<CreditWinner>().expect("a credit-unit before it").0;
            let owner = read32(cx.st, winner + 0x34);
            let mut others = Vec::new();
            for u in units_of(&q) {
                if u != winner && read32(cx.st, u + 0x34) != owner {
                    others.push(u);
                }
            }
            match edge {
                Some(0) => others[0],
                Some(1) => *others.last().unwrap(),
                _ => cx.rng.choice(&others),
            }
        }
        "nuke-victim-flags" => {
            let a = victims(cx);
            let words = (0..8).map(|i| read32(cx.st, a + i * 4)).collect();
            return Ok(Val::Words(words));
        }
        "nuke-victims" => victims(cx),
        "nuke-sdi" => sdi_world(cx, edge),
        "strike-order-unit" => strike_order_unit(cx, edge)?,
        "strike-x" => {
            let q = query(cx.ctx);
            let m = world_map(cx.ctx);
            let (bx, by) = {
                let b = cx.ctx.get::<Bombard>().expect("a strike-order-unit before it");
                (b.x, b.y)
            };
            let near: Vec<(i64, i64)> = q.near_units.iter().map(|n| (n.1, n.2)).filter(|(x, y)| 0 <= *x && *x < m.width && 0 <= *y && *y < m.height).collect();
            let e = edge.unwrap_or_else(|| cx.rng.randrange_to(4) as usize);
            let close = if near.is_empty() { (q.x, q.y) } else { cx.rng.choice(&near) };
            let target = [(bx, by), (q.x, q.y), close, ((q.x + 2).rem_euclid(m.width), q.y)][e];
            cx.ctx.set(StrikeTarget(target));
            // The replay's coordinates are samples. An order can target any valid map tile within its weapon's range,
            // including row/column 0.
            for slot in ["s0", "s1"] {
                ranges::reached(cx.st, Where::Name(slot.into()), Placed("strike-target"), 4);
            }
            if cx.ctx.function == "unit_nuke" && cx.rng.random() < 0.5 {
                sdi_world(cx, None);
            }
            target.0 & M32
        }
        "strike-y" => cx.ctx.get::<StrikeTarget>().expect("a strike-x before it").0 .1 & M32,
        "strike-network" => strike_network(cx, edge),
        "strike-rival" => strike_rival(cx),
        // The second unit of a turn toward a battle (fighter_animate_turn), none where only one turns: animate_face's
        // and play_attack_animation's calls pass 0 (0x004a4f8e, 0x004a4f52, 0x005c81fe).
        "strike-rival-or-null" => {
            let rival = strike_rival(cx);
            if cx.rng.random() < 0.3 { 0 } else { rival }
        }
        "moves-animator" => moves_animator(cx, edge)?,
        "frame-animator" => frame_animator(cx, edge)?,
        "wait-ms" => wait_ms(cx, edge)?,
        "played-unit" => played_unit(cx, edge)?,
        "played-kind" => played_kind(cx),
        "air-unit" => air_world(cx, edge)?,
        "air-rival" | "air-x" | "air-y" => {
            if base != "air-rival" {
                ranges::reached(
                    cx.st,
                    Where::Name(if base == "air-x" { "s2" } else { "s3" }.into()),
                    Placed("interception-tile"),
                    4,
                );
            }
            let air = cx.ctx.get::<Air>().expect("an air-unit before it");
            match base {
                "air-rival" => air.rival,
                "air-x" => air.x,
                _ => air.y,
            }
        }
        "bombard-unit" => {
            let u = make_world(cx, edge, false)?;
            if uq::CREDIT_READERS.contains(&cx.ctx.function.as_str()) {
                uq::credit_reads(cx, unit_rules(cx.ctx))?;
            }
            u
        }
        "bombard-direction" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[1.0, 1.0, 1.0, 12.0]));
            let any = cx.rng.randrange(1, 9);
            [1, 8, 24, any][e]
        }
        "bombard-rate" => {
            let e = edge.unwrap_or_else(|| pick(cx.rng, &[6.0, 6.0, 1.0, 1.0, 1.0]));
            let any = cx.rng.randrange_to(2);
            [0, 1, 0, 1, any][e]
        }
        "mp-queue" | "mp-move-queue" => queue(cx, edge, base == "mp-move-queue"),
        _ => {
            let (bx, by, city) = {
                let b = cx.ctx.get::<Bombard>().unwrap_or_else(|| panic!("a {base} argument needs a bombard-unit before it"));
                (b.x, b.y, b.city)
            };
            let q = query(cx.ctx);
            match base {
                "bombard-city" => city,
                "bombard-defender" => {
                    let e = edge.unwrap_or_else(|| pick(cx.rng, &[8.0, 2.0, 1.0]));
                    let lists = [q.near.clone(), q.stack.clone(), vec![q.unit]];
                    let picked = if !lists[e].is_empty() {
                        &lists[e]
                    } else if !q.stack.is_empty() {
                        &q.stack
                    } else {
                        &lists[2]
                    };
                    let d = cx.rng.choice(picked);
                    if cx.rng.random() < 0.4 {
                        cx.st.write(d + UNIT_X, &le_words([bx, by]));
                    }
                    d
                }
                "bombard-x" => {
                    let e = edge.unwrap_or_else(|| pick(cx.rng, &[5.0, 8.0, 2.0, 2.0, 1.0]));
                    let near: Vec<(i64, i64)> = q.near_units.iter().map(|n| (n.1, n.2)).collect();
                    let close = if near.is_empty() { (q.x, q.y) } else { cx.rng.choice(&near) };
                    let target = [(bx, by), close, (q.x, q.y), (NEIGHBOUR, NEIGHBOUR), (NEIGHBOUR, NEIGHBOUR)][e];
                    cx.ctx.get_mut::<Bombard>().unwrap().target = target;
                    target.0 & M32
                }
                // bombard-y, which overrides.toml puts after its bombard-x.
                _ => cx.ctx.get::<Bombard>().unwrap().target.1 & M32,
            }
        }
    };
    Ok(Val::Int(v))
}

/// The functions whose strike's world gives the units' animations their art and places (animation_world).
fn animated(name: &str) -> bool {
    name.starts_with("unit_animate_")
        || name.starts_with("fighter_animate_")
        || ["unit_bombard_animation", "unit_play_attack_animation", "animator_end_moves"].contains(&name)
}

fn strike_order_unit(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let unit = make_world(cx, edge, true)?;
    let q = query(cx.ctx);
    let rules = unit_rules(cx.ctx);
    let own = rules.types + TYPE_SIZE * q.unit_type;
    let function = cx.ctx.function.clone();
    let name = function.as_str();
    let ability = if ["unit_prepare_nuke", "unit_nuke", "unit_nuke_blast", "unit_nuke_intercepted", "unit_animate_nuke_launch", "unit_animate_sdi"].contains(&name) {
        16
    } else if ["unit_cruise_missile", "fighter_missile_bombard", "unit_animate_cruise_missile"].contains(&name) {
        3
    } else if ["unit_prepare_bombard", "unit_bombard_tile", "unit_check_bombard_target"].contains(&name) {
        cx.rng.choice(&[0, 3, 16])
    } else {
        0
    };
    let bits = read32(cx.st, own + ABILITIES) & !((1 << 3) | (1 << 16));
    cx.st.write32(own + ABILITIES, bits | if ability != 0 { 1 << ability } else { 0 });
    if name == "fighter_special_bombard" {
        let v = read32(cx.st, own + 0xAC) | 0x20000;
        cx.st.write32(own + 0xAC, v);
    }
    if animated(name) {
        animation_world(cx)?;
    }
    if name.starts_with("fighter_animate_") || name == "unit_play_attack_animation" {
        // The types' battle animations (PRTO's abilities 0x19 and 0x1a, ranged attack animations and rotate before
        // attack), which the scenario's records set for some types.
        for t in 0..rules.n {
            let at = rules.types + TYPE_SIZE * t + ABILITIES;
            let mut bits = read32(cx.st, at) & !(3 << 0x19);
            for bit in [0x19, 0x1A] {
                if cx.rng.random() < 0.5 {
                    bits |= 1 << bit;
                }
            }
            cx.st.write32(at, bits);
        }
    }
    if name == "unit_set_network_ready" {
        return network_ready_unit(cx, unit);
    }
    if name == "unit_bombard_animation" {
        // Its type's bombardment effects (PRTO's dword at 0xbc), which decide whether a bombardment is animated: a flag
        // the scenario's records give 0 or 1.
        let unit_type = read32(cx.st, q.unit + 0x40);
        let flag = i64::from(cx.rng.random() < 0.8);
        cx.st.write32(rules.types + TYPE_SIZE * unit_type + 0xBC, flag);
    }
    if ["unit_prepare_nuke", "unit_nuke", "unit_nuke_blast", "unit_nuke_intercepted"].contains(&name) {
        let game = cx.places["game"];
        cx.st.write32(game + 0x40, cx.rng.randrange_to(5));
        let players = cx.places["players"];
        for p in 0..uq::PLAYERS {
            for offset in [11 * 4, 12 * 4] {
                let at = cx.places["players_relations"] + offset;
                for other in 0..32 {
                    let v = read32(cx.st, players + p * uq::PLAYER_SIZE + 0x1B0 + 19 * 4 * other + offset);
                    cx.st.write32(at + p * uq::PLAYER_SIZE + 19 * 4 * other, v);
                }
            }
        }
    }
    if name == "unit_nuke_blast" {
        let terrain = read32(cx.st, cx.places["scenario_terrains"]);
        let effect = cx.rng.choice(&[-1, 0, 1, 2, 3, 11, 14]);
        for i in 0..uq::TERR_COUNT {
            cx.st.write32(terrain + uq::TERR_SIZE * i + 0x74, effect);
        }
        let vtable = world_map(cx.ctx).vtable;
        cx.st.write32(vtable + 0x120, cx.guests["nuke_terrain_rule"].entry());
    }
    Ok(unit)
}

/// A kill occurs before the losing unit is removed. Counts therefore include it; the RULE's battle-created unit can be any
/// PRTO index. Enslavement's target is another valid PRTO index, or none, as its reader accepts, and the action is its bit
/// within actions[1], not its selector.
fn credit_world(cx: &mut Cx) -> R<i64> {
    let q = query(cx.ctx);
    let r = unit_rules(cx.ctx);
    let mut units = Vec::new();
    for u in units_of(&q) {
        if !units.contains(&u) {
            units.push(u);
        }
    }
    // A member can win on behalf of its army, too. Keep its real container and the army's other members, rather than
    // inventing a container id.
    let mut winner = if cx.rng.random() < 0.35 { cx.rng.choice(&units) } else { q.unit };
    let ship = |st: &mut State, u: i64| {
        let t = r.types + TYPE_SIZE * read32(st, u + 0x40);
        read32(st, t + 0x9C) == 1 && read32(st, t + ABILITIES) & (1 << 18) == 0
    };
    let m = world_map(cx.ctx);
    let mut ships = Vec::new();
    for u in &units {
        let u = *u;
        if ship(cx.st, u) && read32(cx.st, u + 0x60) == M32 {
            let (x, y) = (read32(cx.st, u + 0x24), read32(cx.st, u + 0x28));
            if x < m.width && y < m.height {
                let terrain = read32(cx.st, uq::tile_of(&m, x, y) + uq::TILE_TERRAIN) >> 12 & 15;
                if (11..=13).contains(&terrain) {
                    ships.push(u);
                }
            }
        }
    }
    if !ships.is_empty() && cx.rng.random() < 0.5 {
        winner = cx.rng.choice(&ships);
        let winner_owner = read32(cx.st, winner + 0x34);
        let mut enemies = Vec::new();
        for u in &units {
            if *u != winner && ship(cx.st, *u) && read32(cx.st, u + 0x34) != winner_owner {
                enemies.push(*u);
            }
        }
        if !enemies.is_empty() {
            let loser = cx.rng.choice(&enemies);
            cx.ctx.set(CreditLoser(loser));
            let held: Vec<i64> = units.iter().map(|u| read32(cx.st, u + 0x60)).collect();
            let loser_owner = read32(cx.st, loser + 0x34);
            let mut flags = Vec::new();
            for u in &units {
                if *u != winner && *u != loser && read32(cx.st, u + 0x34) == loser_owner && !held.contains(&read32(cx.st, u + 0x20)) {
                    flags.push(*u);
                }
            }
            if !flags.is_empty() {
                let flag = cx.rng.choice(&flags);
                // A ship carrying a unit which has captured a flag, as capture_units and embark leave it in a flag game.
                let id = read32(cx.st, loser + 0x20);
                cx.st.write32(flag + 0x60, id);
                let place_of = read_bytes(cx.st, loser + 0x24, 8);
                cx.st.write(flag + 0x24, &place_of);
                cx.st.write(flag + 0x1EC, &[cx.rng.randrange(1, 4) as u8]);
                cx.st.write_le(flag + 0x1EA, cx.rng.randrange_to(r.n), 2);
                let t = r.types + TYPE_SIZE * read32(cx.st, loser + 0x40);
                cx.st.write32(t + uq::TYPE_CAPACITY, 8);
                rechain(cx, &m, &units)?;
            }
            let game = cx.places["game"];
            let v = read32(cx.st, game + 0x24) | 0x20000;
            cx.st.write32(game + 0x24, v);
            cx.st.write(cx.places["game_setup_capture_any_flag"], &[1]);
        }
    }
    cx.ctx.set(CreditWinner(winner));
    let kind = read32(cx.st, winner + 0x40);
    let t = r.types + TYPE_SIZE * kind;
    if cx.rng.random() < 0.5 {
        let v = read32(cx.st, t + ABILITIES) | (1 << 15);
        cx.st.write32(t + ABILITIES, v);
    }
    if cx.rng.random() < 0.5 {
        cx.st.write32(winner + 0x44, 3);
        let v = read32(cx.st, winner + 0x48) & !0x20;
        cx.st.write32(winner + 0x48, v);
    }
    // Kill credit is given to the survivor, including when a scenario's elite level has fewer hit points than another
    // experience level.
    let levels = read32(cx.st, cx.places["scenario_experience"]);
    let level = read32(cx.st, winner + 0x44);
    let hp = read32(cx.st, levels + uq::EXPR_SIZE * level + uq::EXPR_HP) + read32(cx.st, t + uq::TYPE_HIT_POINT_BONUS);
    let damage = read32(cx.st, winner + UNIT_DAMAGE).min(hp - 1);
    cx.st.write32(winner + UNIT_DAMAGE, damage);
    uq::credit_reads(cx, r)?;
    if cx.ctx.get::<CreditLoser>().is_some() {
        let t = r.types + TYPE_SIZE * kind;
        let v = read32(cx.st, t + 0xAC) | 0x40000;
        cx.st.write32(t + 0xAC, v);
        cx.st.write32(t + 0xF4, cx.rng.randrange_to(r.n));
    }
    Ok(winner)
}

/// The tile units' list of a chain per tile of the map's pool and its dummy, of the ids at each (tile, id).
fn chains(cx: &mut Cx, m: &WorldMap, ids: &[(i64, i64)]) -> R<()> {
    let mut tiles = m.pool.clone();
    tiles.push(m.dummy);
    let mut seen = Vec::new();
    let mut entries: Vec<(i64, i64)> = Vec::new();
    for tile in &tiles {
        // A tile the pool names twice has one chain.
        if seen.contains(tile) {
            continue;
        }
        seen.push(*tile);
        let mut head = -1;
        for (_, i) in ids.iter().rev().filter(|(t, _)| t == tile) {
            entries.push((head, *i));
            head = entries.len() as i64 - 1;
        }
        cx.st.write32(tile + uq::TILE_UNIT, head);
    }
    let mut bytes = slots(entries.iter().copied());
    bytes.extend(uq::spare_slots(entries.len() as i64));
    let a = place(cx, &bytes)?;
    let list = cx.places["tile_units"];
    cx.st.write32(list + uq::LIST_SLOTS, a);
    cx.st.write32(list + uq::LIST_LAST, entries.len() as i64 - 1);
    Ok(())
}

/// Rebuild TileUnits after moving a transported unit onto its ship.
fn rechain(cx: &mut Cx, m: &WorldMap, units: &[i64]) -> R<()> {
    let mut ids = Vec::new();
    for u in units {
        let (x, y) = (read32(cx.st, u + 0x24), read32(cx.st, u + 0x28));
        if x < m.width && y < m.height {
            ids.push((uq::tile_of(m, x, y), read32(cx.st, u + 0x20)));
        }
    }
    chains(cx, m, &ids)?;
    uq::list_room(cx.st, cx.places["tile_units"], ids.len() as i64);
    Ok(())
}

/// The map's two vectors have spare room for the launch's unit and SDI effect. Their existing entries are live units and
/// animations. Completion is a stubbed query: the animator advances between its calls.
fn animation_world(cx: &mut Cx) -> R<()> {
    let q = query(cx.ctx);
    for name in ["battle_units", "battle_effects"] {
        let a = place(cx, &[0; 8 * 4])?;
        cx.st.write(cx.places[name], &le_words([0, a, a, a + 8 * 4]));
    }
    let m = world_map(cx.ctx);
    let top = cx.rng.randrange_to(m.height);
    for (name, v) in [("screen_tile_left", 0), ("screen_tile_right", m.width - 2), ("screen_tile_top", top), ("screen_tile_bottom", m.height - 1)] {
        cx.st.write32(cx.places[name], v);
    }
    // The art's launch, drop and death slots are populated or absent. These are art pointers used only by the three
    // presence queries (animation_has_launch, animation_has_drop, animation_show_attack_once), never dereferenced.
    let art = place(cx, &[0; 0x224])?;
    for offset in [0x214, 0x218, 0x21C] {
        cx.st.write32(art + offset, if cx.rng.random() < 0.7 { art } else { 0 });
    }
    // Its FLCs by kind (UnitTypeArt::flcs's array, at 0x13c), each loaded or not, which unit_type_art_has asks of: a
    // loaded one a header of zeros, as no animation here decodes a frame of it.
    let flc = place(cx, &[0; 0x100])?;
    let flcs: Vec<i64> = (0..20).map(|_| if cx.rng.random() < 0.6 { flc } else { 0 }).collect();
    let table = place(cx, &le_words(flcs))?;
    cx.st.write32(art + 0x13C, table);
    cx.st.write32(q.unit + 0x360, art);
    hold_animation(cx, q.unit, q.x, q.y);
    Ok(())
}

/// A unit's animation as a unit placed on its tile (x, y) has it: held by the unit (Animation::object, set as a unit is
/// made, 0x00569a06), drawn at the tile's centre and going nowhere (animation_set_position and animation_set_target of
/// the tile's pixels: x * 64 + 64, y * 32 + 32), its marks of what to draw (0x12c) as the animator's reset at a load
/// leaves them, none.
fn hold_animation(cx: &mut Cx, unit: i64, x: i64, y: i64) {
    let animation = unit + 0x27C;
    cx.st.write32(animation + 0x134, unit);
    cx.st.write32(animation + 0x12C, 0);
    // The direction its kind plays in (0x20), one of neighbor_offset's 1 to 8, as its last move or turn left it.
    let facing = cx.rng.randrange(1, 9);
    cx.st.write32(animation + 0x20, facing);
    let (px, py) = (x * 64 + 64, y * 32 + 32);
    for (offset, v) in [(0x18, px), (0x1C, py), (0x28, px), (0x2C, py)] {
        cx.st.write32(animation + offset, v & M32);
    }
}

/// A unit whose readiness a network game's battle sets (unit_set_network_ready): the strike's unit or another of its
/// world, mostly fortified (Unit::State 1), whose readiness queues its fortifying unless the queues of animations and of
/// moves hold its id. The network object starts cleared (the queues' ids 0, which a unit of id 0 is always found in),
/// and an entry once used keeps its unit's id: now and then the unit's.
fn network_ready_unit(cx: &mut Cx, unit: i64) -> R<i64> {
    let q = query(cx.ctx);
    let others: Vec<i64> = q.near_units.iter().map(|n| n.0).filter(|&u| u != unit).collect();
    let u = if !others.is_empty() && cx.rng.random() < 0.6 { cx.rng.choice(&others) } else { unit };
    if cx.rng.random() < 0.8 {
        cx.st.write32(u + 0x64, 1);
    }
    let base = cx.places["mp_object"];
    let path = ZEROS_PATH.get().expect("generate() names the queue's zeros first");
    for ids in [QUEUE_DWORDS[0], MOVE_DWORDS[0]] {
        cx.st.write_file_shared(base + ids, path, ZEROS.clone());
    }
    if cx.rng.random() < 0.3 {
        let id = read32(cx.st, u + 0x20);
        let ids = if cx.rng.random() < 0.5 { QUEUE_DWORDS[0] } else { MOVE_DWORDS[0] };
        let at = cx.rng.randrange_to(QUEUE_ENTRIES as i64);
        cx.st.write32(base + ids + 4 * at, id);
    }
    Ok(u)
}

/// The animator as a frame's end of the moves finds it (animator_end_moves, 0x004eeb60): the units whose moves it
/// animates, of the strike's world, each moving (Unit::moving) as animator_add_moving left it, the screen's unit on
/// a tile one of them or none (main_screen_unit_at's stub's answer).
fn moves_animator(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let unit = strike_order_unit(cx, edge)?;
    animation_world(cx)?;
    let q = query(cx.ctx);
    let mut moving = vec![unit];
    for n in q.near_units.iter().filter(|n| n.0 != unit) {
        if moving.len() < 4 && cx.rng.random() < 0.5 {
            let art = read32(cx.st, unit + 0x360);
            cx.st.write32(n.0 + 0x360, art);
            hold_animation(cx, n.0, n.1, n.2);
            moving.push(n.0);
        }
    }
    let animator = cx.places["animator"];
    for (k, u) in moving.iter().enumerate() {
        cx.st.write32(animator + 0x100C + 4 * k as i64, *u);
        cx.st.write(u + 0x5D, &[1]);
        for at in [0x24D, 0x24E] {
            let v = u8::from(cx.rng.random() < 0.3);
            cx.st.write(u + at, &[v]);
        }
    }
    cx.st.write32(animator + 0x180C, moving.len() as i64);
    let shown = if cx.rng.random() < 0.7 { cx.rng.choice(&moving) } else { 0 };
    cx.st.write32(cx.places["main_screen"] + 0x5000, shown);
    Ok(animator)
}

/// The animator whose frames its plays run (animator_run, animator_wait and animator_play_unit,
/// civ3/game/move_animations.cpp): the moves' animator (moves_animator), or now and then one that no unit's move is in,
/// as the moves' ends leave it once their animations complete (animator_end_moves, 0x004eeb60), its units' `moving`
/// cleared with it (unit_set_moving); its 0x1910 clear, which nothing but its reset at a load and its constructor writes
/// (0x004eea00, 0x004ee7c0); and the performance counter's frequency that its start-up keeps (0x004ee9f0):
/// QueryPerformanceFrequency's, never 0, as Windows' counter always runs from XP on: the ACPI timer's, the HPET's,
/// Windows 10's, a processor's clock or any other.
fn frame_animator(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let animator = moves_animator(cx, edge)?;
    if cx.rng.random() < 0.3 {
        for k in 0..read32(cx.st, animator + 0x180C) {
            let u = read32(cx.st, animator + 0x100C + 4 * k);
            cx.st.write(u + 0x5D, &[0]);
        }
        cx.st.write32(animator + 0x180C, 0);
    }
    cx.st.write(animator + 0x1910, &[0]);
    let frequency = match cx.rng.randrange_to(5) {
        0 => 3_579_545,
        1 => 14_318_180,
        2 => 10_000_000,
        3 => 2_400_000_000,
        _ => cx.rng.randrange(1, 1 << 32),
    };
    cx.st.write(animator, &frequency.to_le_bytes());
    Ok(animator)
}

/// The milliseconds an animator's wait (animator_wait, 0x004f0010) is given: each of its calls passes one of these
/// (their pushes before 0x004a59e3, 0x004a2efb, 0x004a2f50, 0x005c92b1, 0x004a4093, 0x004a2e5d and 0x004a5b9a), and
/// the performance counter its world's QueryPerformanceCounter's stub gives (marks::animator::COUNTER): from a count a
/// machine's counter has, on by one step at each read, which ends the wait after 1 to 45 frames, at its last frame's
/// read or a little after, as a frame of the time takes from the counter.
fn wait_ms(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    const MS: [i64; 7] = [100, 150, 200, 250, 300, 500, 650];
    let ms = match edge {
        Some(e) => MS[e % MS.len()],
        None => cx.rng.choice(&MS),
    };
    let frequency = i64::from_le_bytes(read_bytes(cx.st, cx.places["animator"], 8).try_into().unwrap());
    // The ticks after which the wait's division of their thousands by the frequency first reaches `ms`.
    let ticks = (ms * frequency + 999) / 1000;
    let frames = match edge {
        Some(e) => [1, 2, 10, 11, 45, 21, 31][e % 7],
        None => cx.rng.randrange(1, 46),
    };
    let step = ((ticks + frames - 1) / frames).max(1);
    let start: i64 = match cx.rng.randrange_to(4) {
        0 => 0,
        1 => cx.rng.randrange_to(1 << 32),
        2 => 36_000_000_000 + cx.rng.randrange_to(1 << 40),
        _ => cx.rng.randrange(1 << 50, 1 << 62),
    };
    let mut block = start.to_le_bytes().to_vec();
    block.extend((step as u32).to_le_bytes());
    let at = place(cx, &block)?;
    cx.st.write32(civ3_gen_stubs::marks::animator::COUNTER, at);
    Ok(ms)
}

/// The unit whose animation the animator plays (animator_play_unit, 0x004f00f0): the strike's world's unit, or another
/// whose move is being animated, each with its art; its animation playing a kind its callers ask for or the idle one, at
/// a frame of up to a kind's 40, and its start mark either way, which the play clears first.
fn played_unit(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let animator = cx.places["animator"];
    let mut units = vec![query(cx.ctx).unit];
    for k in 0..read32(cx.st, animator + 0x180C) {
        let u = read32(cx.st, animator + 0x100C + 4 * k);
        if !units.contains(&u) {
            units.push(u);
        }
    }
    let u = cx.rng.choice(&units);
    let animation = u + 0x27C;
    let playing = match edge {
        Some(e) => [7, 6, 1][e],
        None => cx.rng.choice(&[1, 3, 6, 7, 9, 10, 12]),
    };
    cx.st.write32(animation + 0x24, playing);
    cx.st.write32(animation + 0xFC, cx.rng.randrange(0, 41));
    cx.st.write(animation + 0x126, &[cx.rng.randrange_to(2) as u8]);
    cx.ctx.set(Played(playing, edge));
    Ok(u)
}

/// The kind of the animation played: one of those its callers pass (their pushes before 0x004a2e4a, 0x004a4e97,
/// 0x004a81e2, 0x005bf4d5, 0x005b7496 and 0x005c883d), mostly the one the unit's animation plays already, which a frame
/// of the animator would have switched it to (the frames' update, stubbed, switches none).
fn played_kind(cx: &mut Cx) -> i64 {
    const KINDS: [i64; 6] = [3, 6, 7, 9, 10, 12];
    let Played(playing, edge) = *cx.ctx.get::<Played>().expect("a played-unit before it");
    let same = match edge {
        Some(e) => e < 2,
        None => cx.rng.random() < 0.65,
    };
    if same && KINDS.contains(&playing) {
        return playing;
    }
    let other: Vec<i64> = KINDS.iter().copied().filter(|k| *k != playing).collect();
    cx.rng.choice(&other)
}

#[derive(Clone, Copy)]
struct Played(i64, Option<usize>);

/// Air combat's interceptor (unit_animate_air_combat): another unit of the strike's world, with the strike's unit's art,
/// its animation on its tile, or the strike's unit itself where the world has no other.
fn strike_rival(cx: &mut Cx) -> i64 {
    let q = query(cx.ctx);
    let others: Vec<(i64, i64, i64)> =
        q.near_units.iter().map(|n| (n.0, n.1, n.2)).filter(|n| n.0 != q.unit).collect();
    let Some(&(rival, x, y)) = (!others.is_empty()).then(|| cx.rng.choice_ref(&others)) else {
        return q.unit;
    };
    let art = read32(cx.st, q.unit + 0x360);
    cx.st.write32(rival + 0x360, art);
    hold_animation(cx, rival, x, y);
    rival
}

/// The network layer's state in a game (multiplayer.cpp's State: 0 single player, 4 the session's host, 5 a client's;
/// the others are its set-up and shut-down, outside a game), and the animator's units whose moves it animates: the
/// strike's unit, as its move's start puts it there (animator_add_moving), in a network game now and then. A move's
/// and a flight's waits for the animator (move_animations.cpp, strike_animations.cpp) end once the animator's run has
/// ended the moves, which its stub does not do, or after their 200 or 400 turns in a network game; so a single
/// player's world has no unit moving.
fn strike_network(cx: &mut Cx, edge: Option<usize>) -> i64 {
    let state = [0, 4, 5][edge.unwrap_or_else(|| pick(cx.rng, &[4.0, 1.0, 1.0]))];
    let animator = cx.places["animator"];
    let moving = state != 0 && cx.rng.random() < 0.7;
    if moving {
        let unit = query(cx.ctx).unit;
        cx.st.write32(animator + 0x100C, unit);
        // The unit the screen shows on its tile (main_screen_unit_at's stub's answer, at the screen's 0x5000), which
        // the animator's end of the moves marks to be drawn (animator_end_moves, 0x004eebb1): the moving unit or none.
        let shown = if cx.rng.random() < 0.5 { unit } else { 0 };
        cx.st.write32(cx.places["main_screen"] + 0x5000, shown);
    }
    cx.st.write32(animator + 0x180C, i64::from(moving));
    state
}

/// The affected players of the strike's nine tiles, as prepare_nuke records them: territory and holder, whose world-tile city
/// and building methods use unknown_21/22 for their owners (the stubs' OWNER).
fn victims(cx: &mut Cx) -> i64 {
    let q = query(cx.ctx);
    let m = world_map(cx.ctx);
    let rules = unit_rules(cx.ctx);
    let (x, y) = cx.ctx.get::<StrikeTarget>().expect("a strike-x before it").0;
    let owner = read32(cx.st, q.unit + 0x34);
    let mut marked = [0u8; 32];
    let unit_list = cx.places["unit_list"];
    let tile_units = cx.places["tile_units"];
    let object = |st: &mut State, slot: i64| -> i64 {
        let last = read32(st, unit_list + 0x10);
        let list_slots = read32(st, unit_list + 4);
        // A slot of -1 is M32 here, past any last.
        if last == M32 || slot > last || list_slots == 0 {
            return 0;
        }
        let item = read32(st, list_slots + slot * 8 + 4);
        if item != 0 {
            item - 0x1C
        } else {
            0
        }
    };
    let hidden = |st: &mut State, u: i64| -> bool {
        let kind = read32(st, u + 0x40);
        let mut bits = read32(st, rules.types + kind * TYPE_SIZE + ABILITIES);
        let slot = read32(st, u + 0x60);
        let container = object(st, slot);
        if container != 0 {
            let kind = read32(st, container + 0x40);
            let army = read32(st, rules.types + kind * TYPE_SIZE + ABILITIES);
            if army & (1 << 0x12) != 0 {
                bits |= army;
            }
        }
        bits & (1 << 0x11) != 0
    };
    let byte = |st: &mut State, a: i64| -> i64 { i64::from(read_bytes(st, a, 1)[0]) };
    let signed16 = |st: &mut State, a: i64| -> i64 {
        let b = read_bytes(st, a, 2);
        i64::from(i16::from_le_bytes([b[0], b[1]]))
    };
    let mut deltas = vec![(0, 0)];
    deltas.extend(uq::NEIGHBOURS);
    for (dx, dy) in deltas {
        let (mut nx, mut ny) = (x + dx, y + dy);
        if m.flags & 1 != 0 {
            nx = nx.rem_euclid(m.width);
        }
        if m.flags & 2 != 0 {
            ny = ny.rem_euclid(m.height);
        }
        if !(0 <= nx && nx < m.width && 0 <= ny && ny < m.height) {
            continue;
        }
        let tile = uq::tile_of(&m, nx, ny);
        let territory = byte(cx.st, tile + 5);
        if territory != 0 && territory != owner {
            marked[territory as usize] = 1;
        }
        let holder;
        if signed16(cx.st, tile + 0x1A) != -1 {
            holder = byte(cx.st, tile + 0x21) & 3;
        } else {
            let mut who_holds = if signed16(cx.st, tile + 0x1C) != -1 { byte(cx.st, tile + 0x22) & 3 } else { -1 };
            let mut slot = read32(cx.st, tile + 0x0C);
            while slot != M32 {
                // TileUnits slots contain an id, not an object pointer.
                let table = read32(cx.st, tile_units + 4);
                let at = table + slot * 8;
                let id = read32(cx.st, at + 4);
                let u = object(cx.st, id);
                if u != 0 {
                    let who = read32(cx.st, u + 0x34);
                    who_holds = if owner != 0 && owner != M32 && owner != who && hidden(cx.st, u) { 0 } else { who };
                    if who_holds != 0 {
                        break;
                    }
                }
                slot = read32(cx.st, at);
            }
            holder = who_holds;
        }
        if holder > 0 && holder != owner {
            marked[holder as usize] = 1;
        }
    }
    let a = cx.places["nuke_victims"];
    cx.st.write(a, &marked);
    a
}

/// An affected rival's city has an SDI small wonder. It is building 0 in these scenario rules; the player's small-wonder table
/// points to its real city, as count_wonders_with_small_flag follows it.
fn sdi_world(cx: &mut Cx, edge: Option<usize>) -> i64 {
    let q = query(cx.ctx);
    let owner = read32(cx.st, q.unit + 0x34);
    let rivals: Vec<i64> = [1, 2, 3].into_iter().filter(|p| *p != owner).collect();
    let who = match edge {
        Some(e) => rivals[e % rivals.len()],
        None => cx.rng.choice(&rivals),
    };
    let city = cx.ctx.get::<CityQuery>().expect("a world's cities").cities[0];
    cx.st.write(city + 0x28, &[who as u8]);
    let city_id = read32(cx.st, city + 0x20);
    let city_list = cx.places["city_list"];
    let list_slots = read32(cx.st, city_list + 4);
    cx.st.write32(list_slots + city_id * 8 + 4, city + 0x1C);
    let last = read32(cx.st, city_list + 0x10);
    cx.st.write32(city_list + 0x10, if last == M32 { city_id } else { last.max(city_id) });
    let table = read32(cx.st, cx.places["players"] + who * uq::PLAYER_SIZE + 0x15E8);
    cx.st.write32(table, city_id);
    let b = read32(cx.st, cx.places["scenario_buildings"]);
    let v = read32(cx.st, b + 0xF0) & !4 | 8;
    cx.st.write32(b + 0xF0, v);
    cx.st.write32(b + 0xF4, 64);
    cx.st.write32(b + 0xD4, M32);
    let (x, y) = cx.ctx.get::<StrikeTarget>().expect("a strike-x before it").0;
    let m = world_map(cx.ctx);
    cx.st.write(uq::tile_of(&m, x, y) + 5, &[who as u8]);
    let game = cx.places["game"];
    let v = read32(cx.st, game + 0x68) | 1 << who;
    cx.st.write32(game + 0x68, v);
    who
}

/// Two living aircraft of enemy players, as the interception calls give: not in armies, with damage below their hit points. The
/// first two PRTO records are aircraft in these scenario rules; their strengths include zero, which the PRTO reader accepts
/// without a lower bound. A zero in both of the interceptor's strengths exercises the original's early return (0x004a4520). No
/// ground battle or retreat is made up here.
fn air_world(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let m = world_map(cx.ctx);
    let rules = uq::rules(cx, None)?;
    let levels = read32(cx.st, cx.places["scenario_experience"]);
    let e = edge.unwrap_or_else(|| cx.rng.randrange_to(4) as usize);
    let players = cx.places["players"];
    let mut aircraft = Vec::new();
    let positions = [(0, 0), (m.width - 2, m.height - 2)];
    for (i, (x, y)) in positions.into_iter().enumerate() {
        let i = i as i64;
        let t = rules.types + TYPE_SIZE * i;
        cx.st.write32(t + uq::TYPE_UNIT_CLASS, 2);
        let v = read32(cx.st, t + uq::TYPE_ABILITIES) & !(1 << uq::ARMY);
        cx.st.write32(t + uq::TYPE_ABILITIES, v);
        cx.st.write32(t + uq::TYPE_CAPACITY, 0);
        let attack = if i == 0 && e != 0 { cx.rng.randrange(1, 13) } else { 0 };
        let defence = if e == 0 { 0 } else { cx.rng.randrange(1, 13) };
        cx.st.write32(t + uq::TYPE_ATTACK, attack);
        cx.st.write32(t + uq::TYPE_DEFENCE, defence);
        let mut unit = uq::unit_object(cx.rng, i, x, y, i + 1, rules.n, -1, false, uq::FULL_UNIT_SIZE);
        unit.put_u32(uq::UNIT_TYPE as usize, i);
        unit.put_u32(uq::UNIT_RACE as usize, read32(cx.st, players + uq::PLAYER_SIZE * (i + 1) + 0x20));
        let level = unit.get_u32(uq::UNIT_EXPERIENCE as usize);
        let hp = read32(cx.st, levels + uq::EXPR_SIZE * level + uq::EXPR_HP) + read32(cx.st, t + uq::TYPE_HIT_POINT_BONUS);
        unit.put_u32(uq::UNIT_DAMAGE as usize, cx.rng.randrange_to(hp));
        let a = place_sparse(cx, &unit)?;
        aircraft.push(a);
        uq::escorters(cx, a)?;
    }
    let mut bytes = slots(aircraft.iter().map(|u| (-1, u + uq::UNIT_ITEM)));
    bytes.extend(uq::spare_slots(2));
    let a = place(cx, &bytes)?;
    let unit_list = cx.places["unit_list"];
    cx.st.write32(unit_list + uq::LIST_SLOTS, a);
    cx.st.write32(unit_list + uq::LIST_LAST, 1);
    uq::list_room(cx.st, unit_list, 2);
    for p in 0..uq::PLAYERS {
        let v = i64::from(p == 1 || p == 2);
        cx.st.write32(players + uq::PLAYER_SIZE * p + uq::PLAYER_UNIT_COUNT, v);
        cx.st.write32(players + uq::PLAYER_SIZE * p + uq::PLAYER_UNIT_COUNT + 4, v);
    }
    // Each pool tile's chain contains the aircraft at its coordinates; pool tiles may occur at several indices, as in the other
    // test worlds.
    let ids: Vec<(i64, i64)> = positions.iter().enumerate().map(|(i, (x, y))| (uq::tile_of(&m, *x, *y), i as i64)).collect();
    chains(cx, &m, &ids)?;
    let list = cx.places["tile_units"];
    cx.st.write32(list + uq::NO_UNIT, M32);
    uq::list_room(cx.st, list, 2);
    cx.ctx.set(Air { rival: aircraft[1], x: positions[1].0, y: positions[1].1 });
    if uq::CREDIT_READERS.contains(&cx.ctx.function.as_str()) {
        uq::credit_reads(cx, rules)?;
    }
    Ok(aircraft[0])
}

/// The queue's entries, of animations or of moves: none, or a few whose times rise, mostly around the stubs'
/// timeGetTime (the queue's results, mostly small), the rest 0. Its first time, which the global's dword is.
pub fn queue(cx: &mut Cx, edge: Option<usize>, moves: bool) -> i64 {
    let base = cx.places["mp_object"];
    let time = if moves { MOVE_TIME } else { QUEUE_TIME };
    let rng = &mut *cx.rng;
    let e = edge.unwrap_or_else(|| pick(rng, &[1.0, 1.0, 1.0, 6.0]));
    let any = rng.randrange(1, 9);
    let n = [0, 1, 6, any][e];
    let mut t = rng.choice(&[0, 0, 3, 1000, 0x7FFFFFF0]);
    let mut times = Vec::new();
    for _ in 0..n {
        t = (t + rng.choice(&[0, 1, 1, 2, 3, 10, 200])) & M32;
        times.push(if rng.random() < 0.95 { t } else { 0 });
    }
    let room = n as usize + 2;
    // No more entries than those: the game's queue ends at its first time of 0 (mp_object is cleared at the start, and a removal
    // moves the entries after it down).
    let path = ZEROS_PATH.get().expect("generate() names the queue's zeros first");
    cx.st.write_file_shared(base + time, path, ZEROS.clone());
    // Nor any unit's id past them, which a move looks for in all of them (animation_queue.cpp's move_queued): the
    // cleared object's.
    if moves {
        cx.st.write_file_shared(base + MOVE_DWORDS[0], path, ZEROS.clone());
    }
    // The entries' other fields, which nothing here decides by: what earlier entries left.
    let (dwords, small): (&[i64], &[i64]) = if moves { (&MOVE_DWORDS, &MOVE_BYTES) } else { (&QUEUE_DWORDS, &QUEUE_BYTES) };
    for off in dwords {
        let bytes = rng.randbytes(4 * room);
        cx.st.write(base + off, &bytes);
    }
    for off in small {
        let bytes = rng.randbytes(room);
        cx.st.write(base + off, &bytes);
    }
    if !moves {
        // The network object starts cleared. Captures can insert more
        // than two new animations; insertion does not set started[i]
        // (animation_queue.cpp), so supply the unused slots too.
        cx.st.write_shared(base + QUEUE_STARTED, NOT_STARTED.clone());
        let started: Vec<u8> = (0..room).map(|_| rng.choice(&[0, 0, 1])).collect();
        cx.st.write(base + QUEUE_STARTED, &started);
    }
    let mut bytes = le_words(times.iter().copied());
    bytes.extend([0; 8]);
    cx.st.write(base + time, &bytes);
    times.first().copied().unwrap_or(0)
}

pub fn module() -> Module {
    Module {
        name: "bombard",
        kinds: vec![
            KindDecl::new("bombard-unit", 4).guests(cq::BOTH_GUESTS).wide(),
            KindDecl::new("bombard-city", 3),
            KindDecl::new("bombard-defender", 3),
            KindDecl::new("bombard-x", 5),
            KindDecl::new("bombard-y", 1),
            KindDecl::new("bombard-direction", 4),
            KindDecl::new("bombard-rate", 5),
            KindDecl::new("mp-queue", 4),
            KindDecl::new("mp-move-queue", 4),
            KindDecl::new("air-unit", 4).guests(uq::CIV_GUEST).wide(),
            KindDecl::new("air-rival", 1),
            KindDecl::new("air-x", 1),
            KindDecl::new("air-y", 1),
            KindDecl::new("strike-order-unit", 4).guests(&STRIKE_GUESTS).wide(),
            KindDecl::new("strike-x", 4),
            KindDecl::new("strike-y", 1),
            KindDecl::new("strike-network", 3),
            KindDecl::new("strike-rival", 1),
            KindDecl::new("strike-rival-or-null", 1),
            KindDecl::new("moves-animator", 4).guests(&STRIKE_GUESTS).wide(),
            KindDecl::new("frame-animator", 4).guests(&STRIKE_GUESTS).wide(),
            KindDecl::new("wait-ms", 7),
            KindDecl::new("played-unit", 3),
            KindDecl::new("played-kind", 1),
            KindDecl::new("credit-unit", 4).guests(&MOVE_GUESTS).wide(),
            KindDecl::new("credit-loser", 3),
            KindDecl::new("nuke-victims", 1),
            KindDecl::new("nuke-victim-flags", 1),
            KindDecl::new("nuke-sdi", 3),
        ],
        looping: Some(Loop::First(FIRST)),
        value: Some(value),
        // A strike's and a credit's worlds are the moves': their terrain changes ask the territory's map's lookups.
        copies: vec![CopyRule { slot: "territory", names: &[], bases: &["strike-order-unit", "credit-unit", "moves-animator", "frame-animator"] }],
        init: Some(keep_zeros),
        ..Module::default()
    }
}
