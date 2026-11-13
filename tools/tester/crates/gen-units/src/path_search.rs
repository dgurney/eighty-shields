//! The path search's movement cost (civ3/game/path_search.cpp). Core registers
//! the kinds among its combined ones, whose edge cases combine:
//!
//! - path-net: the trade network (trade_net.h) of a units' world (unit_queries' query-unit), which
//!   the kind makes: its map width mostly the map's, and among the edge cases a little more and 0. The
//!   world gains what the movement cost reads beyond the units' queries: its units' vtables, whose
//!   is_enemy_of_player (0x3c) is the callback thiscall2, mostly not automated, and on the unit's tile
//!   mostly of its owner; unit types without a defence now and then; the first four players' wars,
//!   treaties (a right of passage now and then) and the last fields of their relations with each other;
//!   the scenario's TECH records (a few, none now and then) with the flags of bridges and of trade by sea
//!   and ocean, and the game's masks of who knows them; in a third of the worlds a unit of a sea unit type
//!   that sinks at sea or in the ocean, on a map mostly of water; the scenario's TERR records, whose costs
//!   and irrigation bonuses are small (0 now and then), whose defence bonuses are the game's (10 to 100
//!   percent) and whose terrains are mostly passable; and the tiles' territories, mostly of the first
//!   players or none, and always of one of the 32, and their terrains, a third of them water. Its wonders
//!   include those of safe sea travel, and its unit types the abilities of moving and sinking that the
//!   cost asks about (unit_queries);
//! - path-search-net: the same for the search, with its arrays (the kept pair and the other the same two)
//!   and their next free records, its width the map's and the reset key, so the search clears the arrays;
//! - path-x, path-y: a place on the map, the unit's or any (with a city there for a search along roads,
//!   finish());
//! - path-to-x, path-to-y: a neighbour of that place on the map, around its edges where the map wraps that
//!   way (any, a diagonal or a straight one), else the place itself or one two away;
//! - path-goal-x, path-goal-y: the search's destination: any place on the map, else the start or none (-1,
//!   -1);
//!
//! (a place off the map only for an input that real games' callers pass so, ranges::recorded_outside's
//! negative values);
//! - path-walker: a unit's path of random bytes and its length, around its 0x100 bytes;
//! - path-unit: the world's unit, another unit of its world or none (0);
//! - path-player: the unit's owner, another of the first players, or the barbarians (0): as the
//!   territories, players whose treaties the world has;
//! - path-flags: the movement cost's flags (trade_net.h's PathFlag): a few of them (those that end it
//!   early for most steps less often), with unknown_capped only beside keep_arrays and new_path, now and
//!   then with terrain_only, or the callers' (0x80000080, 0x80000000, the search's 0x2081 and the AI's),
//!   sea trade or all; terrain_only and all only where real games' callers pass them;
//! - path-direction: neighbor_offset's index of a neighbour, 1 to 8;
//! - path-steps: the search's steps (PathStep, 0x10 bytes each) for as many tiles as the net's width and
//!   the map's height give, and a few more, whose moves left are mostly small; none (0) now and then, where
//!   the flags have terrain_only or lack unknown_capped, as the game's callers pass it (the original reads
//!   the steps' place there whatever it is).
//!
//! The flags, the direction and the steps are random in the edge states too, so that the edge states'
//! combinations go through the others' and meet the flags. The kinds but path-net need it first among the
//! arguments (ecx), and the second of each pair of places the first.

use crate::player_queries as pq;
use crate::unit_queries::{self as uq, Query, UnitRules, NEIGHBOURS};
use crate::{le_words, pick, place, place_sparse, put32};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::state::Sparse;
use civ3_gen_checks::invariants;
use civ3_gen_core::registry::{Hook, KindDecl, Loop, Module, Phase};
use civ3_gen_world::cx::Cx;

// The trade network's map width (trade_net.h).
const NET_SIZE: i64 = 0x38;
const NET_WIDTH: i64 = 0x04;
// A step (PathStep) and its moves left.
const STEP_SIZE: i64 = 0x10;
const STEP_MOVES_LEFT: i64 = 0x02;
// A unit's vtable as far as the cost calls it: is_enemy_of_player.
const UNIT_SLOTS: i64 = 0x70 / 4;
const UNIT_ENEMY_SLOT: i64 = 0x3C;
const UNIT_AUTOMATED: i64 = 0x68;
// The abilities of the unit types (UnitType's index) that the cost asks about and that the units' world
// keeps.
const SINKS_IN_SEA: i64 = 0x0B;
const SINKS_IN_OCEAN: i64 = 0x0C;
// A player's fields that the cost reads (player.h), from the first player's at the named globals: its wars
// by other, its treaties and the last field of its relations, a record of 0x4c bytes by other.
const PLAYER_SIZE: i64 = 0x20E4;
const PLAYERS: i64 = uq::PLAYERS;
const OTHERS: i64 = 32;
const PLAYER_AT_WAR: i64 = 0xD30;
const PLAYER_TREATIES: i64 = 0xF30;
const RELATION_SIZE: i64 = 0x4C;
const PASSAGE: i64 = 2;
// The TECH records' flags the cost asks for: bridges, trade by sea and by ocean (player_queries' records).
const TECH_BITS: [i64; 3] = [2, 13, 14];
// The tile's territory and its terrain (map.h): the type in bits 12 to 15, the base in 8 to 11; the water
// types.
const TILE_TERRITORY: i64 = 0x05;
const TILE_CITY_OWNER: i64 = 0x21;
const WATER: [i64; 3] = [11, 12, 13];
// The scenario's terrains (TERR, biq/terrain.h), as many as a tile's type gives, and the fields the cost and
// what it calls read.
const TERR_SIZE: i64 = 0xF0;
const TERR_COUNT: i64 = 16;
const TERR_IRRIGATION_BONUS: i64 = 0x4C;
const TERR_DEFENCE_BONUS: i64 = 0x58;
const TERR_MOVEMENT_COST: i64 = 0x5C;
const TERR_LANDMARK_IRRIGATION_BONUS: i64 = 0x94;
const TERR_LANDMARK_MOVEMENT_COST: i64 = 0xA0;
const TERR_LANDMARK_DEFENCE_BONUS: i64 = 0xA4;
const TERR_IMPASSABLE: i64 = 0x7A;
const TERR_IMPASSABLE_BY_WHEELED: i64 = 0x7B;
// The flags' bits (PathFlag), and terrain_only.
const FLAGS: [i64; 14] = [0x1, 0x2, 0x4, 0x8, 0x10, 0x20, 0x40, 0x80, 0x100, 0x200, 0x400, 0x800, 0x1000, 0x2000];
const TERRAIN_ONLY: i64 = 0x80000000;
const UNKNOWN_CAPPED: i64 = 0x2000;
const CALLERS_FLAGS: [i64; 10] = [0x80000080, TERRAIN_ONLY, 0x2081, 0x8, M32, 0x81, 0x101, 0x181, 0x201, 0x301];
// The trade network's key and arrays (trade_net.h).
const NET_KEY_X: i64 = 0x08;
const NET_KEY_Y: i64 = 0x0C;
const NET_KEY_UNIT: i64 = 0x10;
const NET_KEY_PLAYER: i64 = 0x14;
const NET_KEY_FLAGS: i64 = 0x18;
const NET_KEPT_STEPS: i64 = 0x20;
const NET_KEPT_FRONTIER: i64 = 0x24;
const NET_KEPT_COUNT: i64 = 0x28;
const NET_STEPS: i64 = 0x2C;
const NET_FRONTIER: i64 = 0x30;
const NET_COUNT: i64 = 0x34;
const KEEP_ARRAYS: i64 = 0x1;
const ROADS_ONLY: i64 = 0x4;
const NEW_PATH: i64 = 0x100;
// A unit's path and its length (unit.h), and the lengths of the path-walker kind's edge cases, up to the
// path's 0x100, where add_path_step stops counting.
const UNIT_PATH_LENGTH: i64 = 0x1C0;
const WALKER_SIZE: i64 = 0x1C4;
const WALKER_LENGTHS: [i64; 8] = [0, 1, 2, 0x7F, 0x80, 0xFE, 0xFF, 0x100];
// The flags that end the cost early for most steps, drawn less often, but for sea trade, whose rules are many.
const NARROW: [i64; 2] = [0x4, 0x10];
const SEA_TRADE: i64 = 0x8;
// make_args' order of the kinds: what goes with the net, its steps after its flags.
const ORDER: &[&str] = &[
    "path-net",
    "path-search-net",
    "path-walker",
    "path-x",
    "path-y",
    "path-kept",
    "path-to-x",
    "path-to-y",
    "path-goal-x",
    "path-goal-y",
    "path-unit",
    "path-player",
    "path-flags",
    "path-direction",
    "path-steps",
];

struct Path {
    steps: i64,
    /// Whether it is a search's net, which has its arrays.
    arrays: bool,
    from: (i64, i64),
    to: (i64, i64),
    goal: (i64, i64),
    /// The path-flags made; 0 before them, which asks of the steps what none does.
    flags: i64,
}

/// A units' world with what the cost reads beyond it, and the net: for the search with its four arrays, else
/// the cost's steps.
fn make_net(cx: &mut Cx, edge: Option<usize>, search: bool) -> Result<i64, GenError> {
    let m = cx.ctx.world_map.clone().expect("a path-net needs a map-world for its map");
    let e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[12., 1., 1., 1.]),
    };
    let mut width = [m.width, m.width + 2, 0, m.width - 2][e];
    // The search's net is the game's, whose width is the map's: the edge cases are the movement cost's alone.
    if search {
        width = m.width;
    }
    // The steps first, the largest, while the region has room for them in one piece. A search's arrays are the
    // net's, one record per tile of the map.
    let step_count = if search { (m.width >> 1) * m.height } else { (width.max(m.width).div_euclid(2) + 1) * (m.height + 1) + 4 };
    let mut data = Sparse::new((STEP_SIZE * step_count) as usize);
    for i in 0..step_count {
        let v = if cx.rng.random() < 0.9 { cx.rng.choice(&[0, 1, 2, 3, 3, 6, 9]) } else { cx.rng.randrange_to(256) };
        data.put((STEP_SIZE * i + STEP_MOVES_LEFT) as usize, &[v as u8]);
    }
    let len = data.len() as i64;
    let mut arrays = Vec::new();
    let steps = if search {
        // A search uses one pair, the kept one or the other: both are the same pair here, as the data region
        // has no room for two. The net's set-up allocates its arrays one after the other (0x0057f210: the kept
        // pair, then this one), so that the steps follow the end of a frontier, which each new search clears
        // whole, and the frontier follows the steps: the search's look at the step of a destination off the
        // map, (-1, -1) as real games' callers pass it, 1 + width / 2 records before the first, reads those.
        // The heap's own bytes between blocks are left out; a few records after the frontier are room for the
        // free records its list can run past it to.
        let before = STEP_SIZE * (m.width.div_euclid(2) + 1);
        let after = STEP_SIZE * 4;
        let block = cx.lay.place(cx.rng, before + 2 * len + after, 0)?;
        cx.st.write(block, &vec![0; before as usize]);
        cx.st.write(block + before + 2 * len, &vec![0; after as usize]);
        let steps = block + before;
        cx.st.write_sparse(steps, &data);
        let frontier = steps + len;
        arrays = vec![(NET_KEPT_STEPS, steps), (NET_KEPT_FRONTIER, frontier), (NET_STEPS, steps), (NET_FRONTIER, frontier)];
        steps
    } else {
        place_sparse(cx, &data)?
    };
    let mut terrains = Sparse::new((TERR_SIZE * TERR_COUNT) as usize);
    for i in 0..TERR_COUNT {
        let at = TERR_SIZE * i;
        let rng = &mut *cx.rng;
        let irrigation = rng.choice(&[0, 0, 1, 2]);
        let defence = rng.choice(&[10, 25, 50, 100]);
        let movement = rng.choice(&[1, 1, 2, 3]);
        let landmark_irrigation = rng.choice(&[0, 1, 2]);
        let landmark_movement = rng.choice(&[1, 2, 3]);
        let landmark_defence = rng.choice(&[10, 25, 50, 100]);
        put32(&mut terrains, at + TERR_IRRIGATION_BONUS, irrigation);
        put32(&mut terrains, at + TERR_DEFENCE_BONUS, defence);
        put32(&mut terrains, at + TERR_MOVEMENT_COST, movement);
        put32(&mut terrains, at + TERR_LANDMARK_IRRIGATION_BONUS, landmark_irrigation);
        put32(&mut terrains, at + TERR_LANDMARK_MOVEMENT_COST, landmark_movement);
        put32(&mut terrains, at + TERR_LANDMARK_DEFENCE_BONUS, landmark_defence);
        let impassable = if rng.random() < 0.85 { 0 } else { 1 };
        terrains.put((at + TERR_IMPASSABLE) as usize, &[impassable]);
        let by_wheeled = if rng.random() < 0.85 { 0 } else { 1 };
        terrains.put((at + TERR_IMPASSABLE_BY_WHEELED) as usize, &[by_wheeled]);
    }
    let terrains_at = place_sparse(cx, &terrains)?;
    uq::make_world(cx, None)?;
    let q = cx.ctx.get::<Query>().expect("the world just made").clone();
    cx.st.write32(cx.places["scenario_terrains"], terrains_at);
    let rules = *cx.ctx.get::<UnitRules>().expect("the world just made");

    // The units' vtables, and types without a defence, which keep away from enemies.
    let enemy = cx.guests["thiscall2"].entry();
    let words: Vec<i64> = (0..UNIT_SLOTS).map(|k| if 4 * k == UNIT_ENEMY_SLOT { enemy } else { cx.rng.getrandbits(32) }).collect();
    let vtable = place(cx, &le_words(words))?;
    // In a third of the worlds the unit is of a sea unit type that sinks at sea or in the ocean, and most of the
    // tiles are water: the cost's rules of sinking and of going ashore.
    let sea = cx.rng.random() < 0.3;
    if sea {
        let t = rules.types + uq::TYPE_SIZE * q.unit_type;
        cx.st.write32(t + uq::TYPE_UNIT_CLASS, uq::SEA);
        let abilities = uq::few(cx.rng, &[uq::RADAR, uq::INVISIBLE, uq::DETECTS, uq::PATH[0], uq::PATH[1], uq::PATH[2]], 0.4);
        let sinks = cx.rng.choice(&[SINKS_IN_SEA, SINKS_IN_OCEAN]);
        cx.st.write32(t + uq::TYPE_ABILITIES, abilities | 1 << sinks | if q.army { 1 << uq::ARMY } else { 0 });
    }
    // The units: mostly not automated, and mostly the unit's owner's on its tile.
    for u in [q.unit].iter().chain(&q.stack).chain(&q.near) {
        cx.st.write32(*u, vtable);
        let automated = if cx.rng.random() < 0.8 { 0 } else { 1 };
        cx.st.write(u + UNIT_AUTOMATED, &[automated]);
    }
    for u in &q.stack {
        if cx.rng.random() < 0.8 {
            cx.st.write32(u + uq::UNIT_OWNER, q.owner);
        }
    }
    for t in 0..rules.n {
        if cx.rng.random() < 0.3 {
            cx.st.write32(rules.types + uq::TYPE_SIZE * t + uq::TYPE_DEFENCE, 0);
        }
    }

    // The first players' wars, treaties and relations, where `players` has them and at their named globals,
    // which the tester may keep apart: the code reads the treaties at both. Wars and treaties are both ways,
    // and none with itself (invariants::relations): a right of passage now and then, a pact (bits 1 and 4) at
    // random, as real games' (never both: their values are 0 to 4 and 6).
    let wars = invariants::mutual(cx.rng, &mut |rng| rng.choice(&[0, 0, 1]), OTHERS as usize, 0, None, 0);
    let treaties = invariants::mutual(
        cx.rng,
        &mut |rng| {
            let pact = rng.choice(&[0, 1, 1, 4]);
            pact | if rng.random() < 0.3 { PASSAGE } else { 0 }
        },
        OTHERS as usize,
        0,
        None,
        0,
    );
    let rows: Vec<usize> = (0..PLAYERS as usize).collect();
    let at_players = cx.places["players"];
    invariants::toward(cx.st, at_players, PLAYER_AT_WAR, &wars, &rows, 1);
    invariants::toward(cx.st, at_players, PLAYER_TREATIES, &treaties, &rows, 4);
    let (wars_at, treaties_at, relations_at) = (cx.places["players_at_war"], cx.places["players_treaties"], cx.places["players_relations"] + 18 * 4);
    for k in 0..PLAYERS {
        let off = PLAYER_SIZE * k;
        for o in 0..OTHERS {
            let war = [wars[k as usize][o as usize] as u8];
            cx.st.write(at_players + off + PLAYER_AT_WAR + o, &war);
            cx.st.write(wars_at + off + o, &war);
            let treaty = treaties[k as usize][o as usize];
            cx.st.write32(at_players + off + PLAYER_TREATIES + 4 * o, treaty);
            cx.st.write32(treaties_at + off + 4 * o, treaty);
        }
        // The relations of the territories' owners alone: the others' places are other globals' in the tester.
        for o in 0..PLAYERS {
            let v = cx.rng.choice(&[0, 0, 1, 5, 100]);
            cx.st.write32(relations_at + off + RELATION_SIZE * o, v);
        }
    }

    // The techs and who knows them.
    let n = if cx.rng.random() < 0.9 { cx.rng.randrange(1, 9) } else { 0 };
    let mut records = Sparse::new((pq::TECH_SIZE * n.max(1)) as usize);
    for i in 0..n {
        let flags = uq::few(cx.rng, &TECH_BITS, 0.4);
        put32(&mut records, pq::TECH_SIZE * i + pq::TECH_FLAGS, flags);
    }
    cx.st.write32(cx.places["scenario_tech_count"], n);
    let at = place_sparse(cx, &records)?;
    cx.st.write32(cx.places["scenario_techs"], at);
    // Each tech's mask of the players who know it, of the first players.
    let known: Vec<i64> = (0..pq::KNOWN).map(|_| cx.rng.getrandbits(PLAYERS as u32)).collect();
    let at = place(cx, &le_words(known))?;
    cx.st.write32(cx.places["game"] + pq::GAME_KNOWN, at);

    // The tiles' territories, of players the treaties have: the tester keeps the treaties apart from `players`,
    // where the code reads them too, so beyond those the world writes the two would differ. A third of the tiles
    // are water.
    for t in m.pool.iter().chain([&m.dummy]) {
        let territory = if cx.rng.random() < 0.9 { cx.rng.choice(&[0, 0, 0, 1, 2, 3]) } else { cx.rng.randrange_to(OTHERS) };
        cx.st.write(t + TILE_TERRITORY, &[territory as u8]);
        let kind = if cx.rng.random() < (if sea { 0.8 } else { 0.35 }) { cx.rng.choice(&WATER) } else { cx.rng.randrange_to(11) };
        let word = cx.rng.getrandbits(32) & !0xFF00 | kind << 12;
        let base = cx.rng.randrange_to(14);
        cx.st.write32(t + uq::TILE_TERRAIN, word | base << 8);
    }

    let mut net = Sparse::new(NET_SIZE as usize);
    put32(&mut net, NET_WIDTH, width);
    for (field, a) in &arrays {
        put32(&mut net, *field, *a);
    }
    for field in [NET_KEPT_COUNT, NET_COUNT] {
        let any = cx.rng.randrange_to(step_count.min(200));
        let v = cx.rng.choice(&[0, 2, any]);
        put32(&mut net, field, v);
    }
    // A search starts from the net's reset key. Random cached steps are not a path tree: following their
    // directions back can leave the map and read beyond the array, which no completed search leaves behind.
    let key = if search || cx.rng.random() < 0.3 {
        [-1, -1, 0, -1, 0]
    } else {
        let x = cx.rng.randrange_to(m.width);
        let y = cx.rng.randrange_to(m.height);
        let units: Vec<i64> = [0, q.unit].iter().chain(&q.stack).chain(&q.near).copied().collect();
        let unit = cx.rng.choice(&units);
        let player = cx.rng.randrange_to(PLAYERS);
        let flags = cx.rng.choice(&[KEEP_ARRAYS, KEEP_ARRAYS | ROADS_ONLY, KEEP_ARRAYS | UNKNOWN_CAPPED]);
        [x, y, unit, player, flags]
    };
    for (field, v) in [NET_KEY_X, NET_KEY_Y, NET_KEY_UNIT, NET_KEY_PLAYER, NET_KEY_FLAGS].into_iter().zip(key) {
        put32(&mut net, field, v);
    }
    let at = place_sparse(cx, &net)?;
    cx.ctx.set(Path { steps, arrays: search, from: (0, 0), to: (0, 0), goal: (0, 0), flags: 0 });
    Ok(at)
}

/// Put a city at a roads-only search's start, as its caller does.
fn finish(p: &mut Phase) -> Result<(), GenError> {
    let Some(path) = p.cx.ctx.get::<Path>() else { return Ok(()) };
    let arrays = path.arrays;
    let made = |base: &str| p.args.iter().rposition(|(_, k)| k.base == base).map(|j| p.vals[j].int());
    let Some(flags) = made("path-flags") else { return Ok(()) };
    if !arrays {
        return Ok(());
    }
    // The search along roads is the trade network's from a city (a city's connections), which it marks the tiles
    // with: a city of the world's list on the start's tile, with its owner's byte (map.h's unknown_21, which the
    // tiles' world answers the owner of their city from), the player's whose connections they are.
    let signed = |v: i64| if v >= 0x80000000 { v - (1 << 32) } else { v };
    let x = signed(made("path-x").expect("a search's start"));
    let y = signed(made("path-y").expect("a search's start"));
    let m = p.cx.ctx.world_map.as_ref().expect("a world's map");
    if flags & ROADS_ONLY != 0 && 0 <= x && x < m.width && 0 <= y && y < m.height {
        let t = uq::tile_of(m, x, y);
        let city = p.cx.rng.randrange_to(uq::CITIES);
        p.cx.st.write_le(t + uq::TILE_CITY, city, 2);
        let player = made("path-player").expect("a search's player");
        p.cx.st.write(t + TILE_CITY_OWNER, &[player as u8]);
    }
    Ok(())
}

/// path-x and path-y: the unit's place or any on the map, and in random states now and then one off it.
fn from_place(cx: &mut Cx, arrays: bool, q: &Query, edge: Option<usize>) -> (i64, i64) {
    let m = cx.ctx.world_map.as_ref().expect("a world's map");
    let (w, h) = (m.width, m.height);
    // The search starts on the map, at a unit's or a city's place, whose step it indexes.
    if edge.is_none() && cx.rng.random() < 0.05 && !arrays && cx.ctx.negative_kinds.contains("path-x") {
        let far = cx.rng.getrandbits(31);
        let row = cx.rng.randrange_to(h);
        return cx.rng.choice(&[(-1, 0), (w, 0), (0, -1), (0, h), (far, row)]);
    }
    let e = match edge {
        Some(e) => e,
        None => cx.rng.randrange_to(2) as usize,
    };
    let (x, y) = if e == 0 && 0 <= q.x && q.x < w && 0 <= q.y && q.y < h {
        (q.x, q.y)
    } else {
        let x = cx.rng.randrange_to(w);
        (x, cx.rng.randrange_to(h))
    };
    // Tile coordinates have the row's parity. An arbitrary x can name the same tile initially but make the walk
    // back miss its start.
    if arrays { ((x & !1) | (y & 1), y) } else { (x, y) }
}

/// path-to-x and path-to-y: a neighbour of the place on the map, wrapped as the map wraps (any, a diagonal one or
/// a straight one); else the place, one two away or one off the map.
fn to_place(cx: &mut Cx, from: (i64, i64), edge: Option<usize>) -> (i64, i64) {
    let m = cx.ctx.world_map.as_ref().expect("a world's map");
    let (w, h, flags) = (m.width, m.height, m.flags);
    let (x, y) = from;
    let negative = cx.ctx.negative_kinds.contains("path-to-x");
    let e = match edge {
        Some(e) => e,
        None => pick(cx.rng, &[6., 4., 4., 2.]),
    };
    let shuffled = cx.rng.sample(&NEIGHBOURS, NEIGHBOURS.len());
    if e == 3 {
        // Off the map only where real games' callers ask so.
        let (dx, dy) = shuffled[0];
        let near = if flags == 0 { (x + dx, y + dy) } else { (-1, y) };
        let mut places = vec![(x, y)];
        for t in [(x + 2 * dx, y + 2 * dy), near] {
            if negative || 0 <= t.0 && t.0 < w && 0 <= t.1 && t.1 < h {
                places.push(t);
            }
        }
        return cx.rng.choice(&places);
    }
    // The diagonal steps change both coordinates, the straight ones one.
    let steps: Vec<(i64, i64)> =
        shuffled.iter().copied().filter(|d| e == 0 || (e == 1) == (d.0 != 0 && d.1 != 0)).chain(shuffled.iter().copied()).collect();
    for (dx, dy) in &steps {
        let (mut tx, mut ty) = (x + dx, y + dy);
        if flags & 1 != 0 {
            tx = tx.rem_euclid(w);
        }
        if flags & 2 != 0 {
            ty = ty.rem_euclid(h);
        }
        if 0 <= tx && tx < w && 0 <= ty && ty < h {
            return (tx, ty);
        }
    }
    let (dx, dy) = steps[0];
    if negative { (x + dx, y + dy) } else { (x, y) }
}

fn path<'a>(cx: &'a mut Cx<'_>) -> &'a mut Path {
    cx.ctx.get_mut::<Path>().expect("a path's argument needs a path-net before it")
}

pub fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let base = k.base;
    let v = match base {
        "path-net" | "path-search-net" => make_net(cx, edge, base == "path-search-net")?,
        "path-walker" => {
            // A unit's path: random bytes but for its length.
            let a = cx.lay.place(cx.rng, WALKER_SIZE, 0)?;
            let v = match edge {
                Some(e) => WALKER_LENGTHS[e],
                None => {
                    let any = cx.rng.randrange_to(0x101);
                    let lengths = [WALKER_LENGTHS[0], WALKER_LENGTHS[1], WALKER_LENGTHS[2], WALKER_LENGTHS[3], WALKER_LENGTHS[4], WALKER_LENGTHS[5], WALKER_LENGTHS[6], WALKER_LENGTHS[7], any, any, any, any];
                    cx.rng.choice(&lengths)
                }
            };
            cx.st.write32(a + UNIT_PATH_LENGTH, v);
            a
        }
        "path-x" => {
            let q = cx.ctx.get::<Query>().expect("a path's world").clone();
            let arrays = path(cx).arrays;
            let from = from_place(cx, arrays, &q, edge);
            path(cx).from = from;
            from.0 & M32
        }
        "path-y" => path(cx).from.1 & M32,
        "path-kept" => {
            // Either pair of the net's (both are the one pair here), with the start's step as a search
            // leaves a tile (PathStep's flags, trade_net.h): reached, or in the frontier only, each with its
            // direction back, or untouched. The search reaches only tiles of its frontier (0x00580540: the
            // frontier's items) and sets the direction as it adds one (path_search.cpp's walk).
            let (steps, (x, y)) = {
                let p = path(cx);
                (p.steps, p.from)
            };
            let w = cx.ctx.world_map.as_ref().expect("a world's map").width;
            let at = steps + STEP_SIZE * ((w / 2) * y + x / 2);
            let reached = match edge {
                Some(e) => e == 0,
                None => cx.rng.random() < 0.7,
            };
            let byte = if reached {
                0xC0 | cx.rng.randrange_to(8)
            } else if cx.rng.random() < 0.5 {
                0x40 | cx.rng.randrange_to(8)
            } else {
                0
            };
            cx.st.write(at + 3, &[byte as u8]);
            // The kept searches' steps: its one caller, main_screen_draw_goto_path, passes 1 (0x004e431a).
            1
        }
        "path-to-x" => {
            let from = path(cx).from;
            let to = to_place(cx, from, edge);
            path(cx).to = to;
            to.0 & M32
        }
        "path-to-y" => path(cx).to.1 & M32,
        "path-goal-x" => {
            let from = path(cx).from;
            let m = cx.ctx.world_map.as_ref().expect("a world's map");
            let (w, h) = (m.width, m.height);
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[18., 1., 1.]),
            };
            // Off the map, none (-1), where real games' callers pass it.
            let x = cx.rng.randrange_to(w);
            let any = (x, cx.rng.randrange_to(h));
            let none = if cx.ctx.negative_kinds.contains("path-goal-x") { (-1, -1) } else { from };
            let (x, y) = [any, from, none][e];
            let goal = if x >= 0 && y >= 0 { ((x & !1) | (y & 1), y) } else { (x, y) };
            path(cx).goal = goal;
            goal.0 & M32
        }
        "path-goal-y" => path(cx).goal.1 & M32,
        "path-unit" => {
            let q = cx.ctx.get::<Query>().expect("a path's world");
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[12., 3., 2.]),
            };
            let others: Vec<i64> = q.stack.iter().chain(&q.near).copied().collect();
            let other = if others.is_empty() { cx.rng.choice(&[q.unit]) } else { cx.rng.choice(&others) };
            [q.unit, other, 0][e]
        }
        "path-player" => {
            let owner = cx.ctx.get::<Query>().expect("a path's world").owner;
            let e = match edge {
                Some(e) => e,
                None => pick(cx.rng, &[10., 6., 1.]),
            };
            let other = cx.rng.randrange(1, PLAYERS);
            [owner, other, 0][e]
        }
        "path-flags" => {
            let flags = path_flags(cx);
            path(cx).flags = flags;
            flags
        }
        "path-direction" => cx.rng.randrange(1, 9),
        // path-steps
        _ => {
            let (steps, flags) = {
                let p = path(cx);
                (p.steps, p.flags)
            };
            let none = cx.rng.random() < 0.3 && (flags & TERRAIN_ONLY != 0 || flags & UNKNOWN_CAPPED == 0);
            if none { 0 } else { steps }
        }
    };
    Ok(Val::Int(v))
}

/// terrain_only (the high bit) only where real games' callers pass it, none never; with unknown_capped only
/// new_path and keep_arrays, as the search's callers have it (real games' flags are at most 0x2101).
fn path_flags(cx: &mut Cx) -> i64 {
    let neg = cx.ctx.negative_kinds.contains("path-flags");
    if cx.rng.random() < 0.15 {
        let flags: Vec<i64> = CALLERS_FLAGS.into_iter().filter(|f| neg || *f < TERRAIN_ONLY).collect();
        return cx.rng.choice(&flags);
    }
    let mut v: i64 = FLAGS
        .into_iter()
        .filter(|f| {
            let share = if *f == SEA_TRADE {
                0.15
            } else if NARROW.contains(f) {
                0.06
            } else {
                0.2
            };
            cx.rng.random() < share
        })
        .sum();
    if v & UNKNOWN_CAPPED != 0 {
        v &= UNKNOWN_CAPPED | NEW_PATH | KEEP_ARRAYS;
    }
    let high = if neg && cx.rng.random() < 0.15 { TERRAIN_ONLY } else { 0 };
    if v | high != 0 { v | high } else { KEEP_ARRAYS }
}

pub fn module() -> Module {
    // The civilizations' has_trait (the units' world's) and the units' is_enemy_of_player.
    const NET_GUESTS: &[(&str, Option<i64>)] = &[("thiscall1", None), ("thiscall2", None)];
    Module {
        name: "path_search",
        kinds: vec![
            KindDecl::new("path-net", 3).guests(NET_GUESTS).wide(),
            KindDecl::new("path-search-net", 2).guests(NET_GUESTS).wide(),
            KindDecl::new("path-x", 2).wide(),
            KindDecl::new("path-y", 1).wide(),
            KindDecl::new("path-kept", 2).wide(),
            KindDecl::new("path-to-x", 4).wide(),
            KindDecl::new("path-to-y", 1).wide(),
            KindDecl::new("path-goal-x", 3).wide(),
            KindDecl::new("path-goal-y", 1).wide(),
            KindDecl::new("path-unit", 3).wide(),
            KindDecl::new("path-player", 3).wide(),
            KindDecl::new("path-flags", 1).wide(),
            KindDecl::new("path-direction", 1).wide(),
            KindDecl::new("path-steps", 1).wide(),
            KindDecl::new("path-walker", 8).wide(),
        ],
        looping: Some(Loop::Order(ORDER)),
        value: Some(value),
        hooks: vec![Hook { slot: "path_search", when: |_, bases| bases.contains(&"path-search-net"), run: finish }],
        ..Module::default()
    }
}
