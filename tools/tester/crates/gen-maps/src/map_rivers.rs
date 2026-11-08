//! Map generation's lakes and rivers for the overrides suite (civ3/game/map_rivers.cpp).
//! Core registers the kinds among its combined ones, whose edge cases combine:
//!
//! - river-map: a map for the lakes' and rivers' steps, as the terrain's step leaves it: up
//!   to 22 by 14 tiles, wrapping either way, both or neither, land of the land's terrains
//!   where a smooth random field is high and coast, sea or ocean elsewhere and on its first
//!   and last rows (where the game's land never is), a few rivers, the landmasses as the
//!   landmasses' search finds them (the water's by the four tiles that share an edge, the
//!   land's by the eight neighbours, the land's first and the largest first), a record of
//!   each, and their CONT records' sizes (now and then multiplied, or one at a threshold, so
//!   that the steps' shares of 37 and 75 tiles come up on a small map). Each tile is one of
//!   its own (map.h's tiles), whose vtable holds copies of the game's methods that the steps
//!   ask (is_water, get_landmass, get_rivers, has_river) and guests for its terrain's type
//!   and base, its terrain_rule_70 (from the queue of results), its landmark bit, add_rivers
//!   and clear_rivers (which set and clear the bits of `rivers`), set_terrain_at and
//!   set_flags (the chokepoints' mark, logged); and the map's own vtable holds copies of its
//!   tile lookups (slots 0x30 and 0x34) and of map_neighbor_index (0x70), the game's landmass
//!   lookups (0x84, 0x88) and guests for has_fresh_water (0x60, from the queue of results,
//!   mostly no), the landmasses' search (0x7c) and the scenario's record lookup (0x8c).
//!   Allocations do not fail: the steps use their blocks unchecked. In the edge states the
//!   size and the wrapping go through MAP_EDGES;
//! - river-world: such a map for the whole steps, of 24 to 40 by 14 to 24 tiles (in the BIG
//!   region), on which the rivers' share of the tiles comes to a few rivers for each
//!   landmass, as the game's maps have (WORLD_EDGES); the chokepoints' pass runs on it, whose
//!   parts of more than 25 tiles a small map lacks;
//! - river-x, river-y: a place on the map's grid of half tiles (the tile (x, y) at (2x,
//!   2y)): mostly the middle of an edge (odd), three tiles or more from the map's edges, now
//!   and then a corner or a tile, its first, last or middle row or column among the edge
//!   cases;
//! - river-edge-x, river-edge-y: where a course starts in the game: the middle of an edge
//!   between two land tiles (its first, last or middle, else any), with the direction of the
//!   course along it, which river-direction then gives;
//! - river-corner-x, river-corner-y: where a fork starts in the game: the corner ahead of
//!   such an edge, of which one or more of the three edges on are land edges too, with the
//!   course's direction;
//! - river-direction: a direction of a river's course, 0 to 3;
//! - river-length, river-forks, river-turn, river-straight: a course's steps from its mouth
//!   (0 to 20, a course's to 21, around the thresholds of 4, 8 and 20), its steps since its
//!   last fork (0 to 4), how far it has turned (-2 to 2) and its steps straight ahead (0 to
//!   21, whose power of two divides an edge's appeal);
//! - river-divisor: an edge appeal's divisor: 0, 2 or a power of two, as the courses pass
//!   them;
//! - river-scores: three edges' appeals, each -1 (none) or up to some thousands, now and
//!   then equal, which a fork orders: -1 where the branch's edge is not a land edge or the
//!   course's turn rules it out, and one 0 or above (river-turn turns no further than leaves
//!   one);
//! - river-tile-x, river-tile-y, river-rank: a tile of the map (its callers test that it is
//!   on the map, and the lookup of one off it reads past the map's tiles), and the place
//!   around a tile it is (1 to 49, the first two weighing a tile's draws more);
//! - river-near-x, river-near-y: a tile around the river-tile one, mostly one of its
//!   corners' (north, east, south or west), now and then another neighbour, the tile itself
//!   or one further away.
//!
//! The kinds but the first need it first among the arguments (ecx).

use crate::map_generation::{dwords, place, place_big, place_bytes, vtable, CONTINENT_IS_LAND, CONTINENT_SIZE, CONTINENT_TILES, FLAGS, LANDMASS, MAP_BYTES, MAP_CONTINENTS, MAP_COUNT, MAP_HEIGHT, MAP_HIGH, MAP_LOW, MAP_SEED, MAP_SLOTS, MAP_TILES, MAP_TILE_COUNT, MAP_WIDTH, MAP_WRAP, RIVERS, VTABLE};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::layout::Layout;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::{Sparse, State};
use civ3_gen_core::registry::{CopyRule, KindDecl, Loop, Module};
use civ3_gen_world::cx::{Ctx, Cx, Guests};
use civ3_gen_world::objects::map_side;
use civ3_gen_world::world::{TILE, TILE_SLOTS};

// The map's slots that the steps call, and the guests or copies there (the copies by
// overrides.toml's names, COPIED).
const MAP_GUESTS: [(i64, &str); 5] = [
    (0x60, "map_has_fresh_water_guest"),
    (0x7C, "map_find_landmasses_slot"),
    (0x84, "map_continent"),
    (0x88, "map_continent_count"),
    (0x8C, "thiscall3"),
];
const MAP_COPIED: [(i64, &str); 3] = [(0x30, "map_tile_xy"), (0x34, "map_tile_unchecked"), (0x70, "map_neighbor_index")];
const TILE_COPIED: [(i64, &str); 4] = [(0x8C, "tile_is_water"), (0xB8, "tile_get_landmass"), (0x94, "tile_get_rivers"), (0x60, "tile_has_river")];
const TILE_GUESTS: [(i64, &str); 8] = [
    (0xC8, "tile_terrain_type"),
    (0xC4, "tile_base_terrain"),
    (0x11C, "tile_terrain_rule"),
    (0x78, "tile_is_landmark"),
    (0xF4, "tile_add_rivers"),
    (0xD0, "tile_clear_rivers"),
    (0x128, "tile_set_terrain"),
    (0xE0, "thiscall4"),
];
// MAP_COPIED's names, then TILE_COPIED's.
const COPIED: [&str; 7] = ["map_tile_xy", "map_tile_unchecked", "map_neighbor_index", "tile_is_water", "tile_get_landmass", "tile_get_rivers", "tile_has_river"];
// The edge maps: width, height and wrap flags.
const MAP_EDGES: [(i64, i64, i64); 6] = [(16, 16, 1), (18, 16, 3), (16, 18, 0), (22, 16, 2), (16, 20, 1), (20, 16, 0)];
const WORLD_EDGES: [(i64, i64, i64); 4] = [(40, 24, 1), (32, 20, 3), (24, 16, 0), (36, 22, 2)];
// The land's terrains (desert to volcano) and the water's (coast to ocean).
const LAND: [i64; 14] = [0, 1, 2, 2, 3, 4, 5, 5, 6, 6, 7, 8, 9, 10];
// The same with six more of each wet one, which the rivers' starts weigh more.
const WET_LAND: [i64; 26] = [0, 1, 2, 2, 3, 4, 5, 5, 6, 6, 7, 8, 9, 10, 8, 9, 8, 9, 8, 9, 8, 9, 8, 9, 8, 9];
const WATER: [i64; 4] = [11, 12, 13, 13];
// The steps of the eight neighbours (neighbor_offset 1 to 8) and of the four that share an
// edge.
const EIGHT: [(i64, i64); 8] = [(1, -1), (2, 0), (1, 1), (0, 2), (-1, 1), (-2, 0), (-1, -1), (0, -2)];
const EDGE: [(i64, i64); 4] = [(1, -1), (1, 1), (-1, 1), (-1, -1)];
// A course's steps on the grid of half tiles by its direction (map_rivers.cpp's step_x,
// step_y): the same four.
const EDGE_STEPS: [(i64, i64); 4] = EDGE;
// A tile's corners' neighbours (north, east, south, west) and the others.
const CORNERS: [(i64, i64); 4] = [(0, -2), (2, 0), (0, 2), (-2, 0)];
const FURTHER: [(i64, i64); 3] = [(0, 0), (4, 0), (0, -4)];
const LENGTH_EDGES: [i64; 7] = [0, 3, 4, 7, 8, 20, 21];
const FORK_EDGES: [i64; 4] = [0, 1, 2, 3];
const TURN_EDGES: [i64; 5] = [-2, -1, 0, 1, 2];
const STRAIGHT_EDGES: [i64; 5] = [0, 1, 2, 5, 21];
const DIVISOR_EDGES: [i64; 4] = [0, 2, 4, 1 << 19];
const RANK_EDGES: [i64; 4] = [1, 2, 3, 49];

// MAP_GUESTS' and TILE_GUESTS' names, sorted.
const RIVER_MAP_GUESTS: &[(&str, Option<i64>)] = &[
    ("map_continent", None),
    ("map_continent_count", None),
    ("map_find_landmasses_slot", None),
    ("map_has_fresh_water_guest", None),
    ("thiscall3", None),
    ("thiscall4", None),
    ("tile_add_rivers", None),
    ("tile_base_terrain", None),
    ("tile_clear_rivers", None),
    ("tile_is_landmark", None),
    ("tile_set_terrain", None),
    ("tile_terrain_rule", None),
    ("tile_terrain_type", None),
];

/// The river map's map, for the kinds after it.
struct RiverMap {
    width: i64,
    height: i64,
    /// The middles of land edges, with a direction along them: (x, y, direction).
    courses: Vec<(i64, i64, i64)>,
    /// The corners ahead of them, with the mask of the land edges on: (x, y, direction, mask).
    forks: Vec<(i64, i64, i64, i64)>,
}

/// What the kinds tell those after them. river-scores and river-direction need no map, so
/// this stands apart from it.
struct Told {
    /// river-edge-x's or river-corner-x's direction, until river-direction takes it.
    way: Option<i64>,
    /// Their y, until river-edge-y or river-corner-y takes it.
    y: Option<i64>,
    branches: i64,
    turn: i64,
    tile_x: i64,
    tile_y: i64,
    step: (i64, i64),
}

impl Told {
    fn new() -> Told {
        Told { way: None, y: None, branches: 7, turn: 0, tile_x: 0, tile_y: 0, step: (0, 0) }
    }
}

/// A map's tiles, by the place each is at: its rows, each of width / 2 tiles, at every other
/// x. Any other place holds no tile.
struct Water {
    width: i64,
    height: i64,
    tiles: Vec<bool>,
}

impl Water {
    fn index(&self, x: i64, y: i64) -> Option<usize> {
        let on_map = (0..self.width).contains(&x) && (0..self.height).contains(&y) && (x + y) & 1 == 0;
        on_map.then(|| (y * (self.width >> 1) + (x >> 1)) as usize)
    }

    fn is_land(&self, x: i64, y: i64) -> bool {
        self.index(x, y).is_some_and(|i| !self.tiles[i])
    }
}

fn place_of(i: i64, width: i64) -> (i64, i64) {
    let row = width >> 1;
    let y = i / row;
    (2 * (i % row) + (y & 1), y)
}

/// The landmasses as the landmasses' search finds them and sorts them: each tile's index of
/// its landmass, and the landmasses' (land, size).
fn landmasses(wrap: i64, water: &Water) -> (Vec<i64>, Vec<(bool, i64)>) {
    const NOT_FOUND: i64 = -1;
    let (width, height) = (water.width, water.height);
    let mut found = vec![NOT_FOUND; water.tiles.len()];
    let mut groups = Vec::new();
    let mut members = Vec::new();
    for start in 0..water.tiles.len() {
        if found[start] != NOT_FOUND {
            continue;
        }
        let kind = water.tiles[start];
        let group = groups.len() as i64;
        members.clear();
        members.push(place_of(start as i64, width));
        found[start] = group;
        let steps: &[(i64, i64)] = if kind { &EDGE } else { &EIGHT };
        let mut next = 0;
        while next < members.len() {
            let (x, y) = members[next];
            next += 1;
            for (dx, dy) in steps {
                let mut nx = x + dx;
                let mut ny = y + dy;
                if wrap & 1 != 0 {
                    nx = nx.rem_euclid(width);
                }
                if wrap & 2 != 0 {
                    ny = ny.rem_euclid(height);
                }
                if let Some(q) = water.index(nx, ny) {
                    if found[q] == NOT_FOUND && water.tiles[q] == kind {
                        found[q] = group;
                        members.push((nx, ny));
                    }
                }
            }
        }
        groups.push((!kind, members.len() as i64));
    }
    let mut order: Vec<usize> = (0..groups.len()).collect();
    order.sort_by_key(|&g| (!groups[g].0, -groups[g].1, g));
    let mut renumber = vec![0; groups.len()];
    for (k, &g) in order.iter().enumerate() {
        renumber[g] = k as i64;
    }
    let sorted = order.iter().map(|&g| groups[g]).collect();
    (found.iter().map(|&g| renumber[g as usize]).collect(), sorted)
}

/// Whether the tiles beside the middle of the edge (x, y) across a course of `direction`
/// (map_rivers.cpp's beside, side ~direction & 1) are tiles of the map and land, as each edge
/// of a course of the game's is: its start's, between two land tiles, and each branch's, whose
/// appeal is -1 otherwise.
fn land_edge(water: &Water, x: i64, y: i64, direction: i64) -> bool {
    let side = (!direction & 1) as usize;
    [side, side + 2].iter().all(|&d| {
        let (sx, sy) = EDGE_STEPS[d];
        // Halved towards zero, as the original's `cdq; sub; sar`.
        water.is_land((x + sx) / 2, (y + sy) / 2)
    })
}

/// The places a course and a fork start at in the game: the middles of land edges with a
/// direction along them, and the corners ahead of them with the mask of the three branches
/// (left, ahead, right) whose edges are land edges too, of those with one or more. The
/// courses never wrap (the appeal tests the tiles against the map).
#[allow(clippy::type_complexity)]
fn river_places(water: &Water) -> (Vec<(i64, i64, i64)>, Vec<(i64, i64, i64, i64)>) {
    let mut courses = Vec::new();
    let mut forks = Vec::new();
    for y in (1..2 * water.height).step_by(2) {
        for x in (1..2 * water.width).step_by(2) {
            for d in 0..4 {
                if !land_edge(water, x, y, d) {
                    continue;
                }
                courses.push((x, y, d));
                let (sx, sy) = EDGE_STEPS[d as usize];
                let (cx, cy) = (x + sx, y + sy);
                let mut mask = 0;
                for (k, b) in [(d + 3) % 4, d, (d + 1) % 4].into_iter().enumerate() {
                    let (bx, by) = EDGE_STEPS[b as usize];
                    if land_edge(water, cx + bx, cy + by, b) {
                        mask |= 1 << k;
                    }
                }
                if mask != 0 {
                    forks.push((cx, cy, d, mask));
                }
            }
        }
    }
    (courses, forks)
}

/// A smooth field of the tile's place, from -1 to 1.
fn gen_wave(x: i64, y: i64, phase: &[f64; 4]) -> f64 {
    let (fx, fy) = (x as f64, y as f64);
    ((fx * 0.7 + phase[0]).sin() + (fy * 0.9 + phase[1]).sin() + ((x + y) as f64 * 0.4 + phase[2]).sin() + ((x - y) as f64 * 0.5 + phase[3]).sin()) / 4.0
}

/// A map for the lakes' and rivers' steps (the module's doc), a larger one for a world: its
/// address.
fn river_map(rng: &mut Random, lay: &mut Layout, st: &mut State, guests: &Guests, edge: Option<usize>, world: bool) -> Result<(i64, RiverMap), GenError> {
    let (width, height, wrap) = match edge {
        Some(e) => {
            if world {
                WORLD_EDGES[e]
            } else {
                MAP_EDGES[e]
            }
        }
        None => {
            let (most_x, most_y) = if world { (40, 24) } else { (22, 20) };
            let width = map_side(rng, most_x);
            let height = map_side(rng, most_y);
            (width, height, rng.randrange_to(4))
        }
    };
    let count = (width >> 1) * height;
    let tile_vtable = vtable(rng, lay, st, guests, TILE_SLOTS, &TILE_COPIED, &TILE_GUESTS)?;

    // Land where a smooth random field is high, as the land's step leaves it.
    let phase = [rng.random() * 6.3, rng.random() * 6.3, rng.random() * 6.3, rng.random() * 6.3];
    let share = rng.choice(&[0.0, 0.2, 0.4, 0.6]);
    // The land's terrains, now and then mostly the wet ones, which the rivers' starts weigh
    // more.
    let land: &[i64] = if rng.random() < 0.3 { &WET_LAND } else { &LAND };
    let mut water = Water { width, height, tiles: Vec::with_capacity(count as usize) };
    for i in 0..count {
        let (x, y) = place_of(i, width);
        // The game's land is off the first and last rows (its noise map's low poles).
        let is_water = y == 0 || y == height - 1 || if rng.random() < 0.95 { gen_wave(x, y, &phase) > share } else { rng.random() < 0.5 };
        water.tiles.push(is_water);
    }
    let (mut courses, mut forks) = river_places(&water);
    if forks.is_empty() {
        // A map without a fork's place: land on all but its first and last rows, as a map
        // of one landmass.
        for i in 0..count {
            let (_, y) = place_of(i, width);
            water.tiles[i as usize] = y == 0 || y == height - 1;
        }
        (courses, forks) = river_places(&water);
    }
    let (found, groups) = landmasses(wrap, &water);
    // The CONT records' sizes, now and then larger than the tiles' count.
    let scale = rng.choice(&[1, 1, 1, 3, 8]);

    // The tiles, one after another, which the data region has room for.
    let size = TILE.size;
    let mut tiles = Sparse::new((size * count) as usize);
    for i in 0..count {
        let at = size * i;
        VTABLE.set_in(&mut tiles, tile_vtable, 0, at);
        let kind = if water.tiles[i as usize] { rng.choice(&WATER) } else { rng.choice(land) };
        let base = if !(4..11).contains(&kind) { kind } else { 2 };
        FLAGS.set_in(&mut tiles, rng.getrandbits(32) & !0xFF00 | kind << 12 | base << 8, 1, at);
        FLAGS.set_in(&mut tiles, rng.getrandbits(32), 2, at);
        let rivers = if rng.random() < 0.95 { 0 } else { rng.getrandbits(8) };
        RIVERS.set_in(&mut tiles, rivers, 0, at);
        LANDMASS.set_in(&mut tiles, found[i as usize], 0, at);
    }
    let first = place_big(lay, st, &tiles)?;
    let addresses: Vec<i64> = (0..count).map(|i| first + size * i).collect();
    let array = place_bytes(rng, lay, st, &dwords(&addresses))?;

    // The steps index their lists by the tiles' landmasses unchecked: the map has a record
    // of each. A map has 128 tiles or more, so one record at least.
    let n = groups.len();
    let mut records = Sparse::new(CONTINENT_SIZE * n);
    for (k, (is_land, tiles)) in groups.iter().enumerate() {
        records.put_u32(CONTINENT_SIZE * k + CONTINENT_IS_LAND, *is_land as i64);
        records.put_u32(CONTINENT_SIZE * k + CONTINENT_TILES, tiles * scale);
    }
    // Now and then a landmass of the size at a share's threshold.
    if rng.random() < 0.3 {
        let k = rng.randrange_to(n as i64) as usize;
        records.put_u32(CONTINENT_SIZE * k + CONTINENT_TILES, rng.choice(&[36, 37, 74, 75]));
    }
    let continents = place(rng, lay, st, &records)?;

    let own = vtable(rng, lay, st, guests, MAP_SLOTS, &MAP_COPIED, &MAP_GUESTS)?;
    let mut data = Sparse::new(MAP_BYTES);
    data.put_u32(0, own);
    data.put_le(MAP_TILE_COUNT, count, 2);
    data.put_u32(MAP_TILES, array);
    data.put_u32(MAP_HEIGHT, height);
    data.put_u32(MAP_WIDTH, width);
    let seed = if rng.random() < 0.1 { 0 } else { rng.getrandbits(32) };
    data.put_u32(MAP_SEED, seed);
    data.put_u32(MAP_WRAP, wrap | rng.choice(&[0, 4]));
    data.put_u32(MAP_CONTINENTS, continents);
    // The landmasses' count: the word at 0x230, or where it is 0 the last index less the
    // first plus one (map.h's continent_count). From 0 (unknown_224, 0 in every game) to the
    // last.
    data.put_u32(MAP_LOW, 0);
    data.put_u32(MAP_HIGH, n as i64 - 1);
    let listed = if rng.random() < 0.7 { n as i64 } else { 0 };
    data.put_le(MAP_COUNT, listed, 2);
    let a = place(rng, lay, st, &data)?;
    Ok((a, RiverMap { width, height, courses, forks }))
}

/// Three edges' appeals (the module's doc), placed: their address. As the course that calls
/// the fork leaves them: -1 where the branch's edge is not a land edge, the left one where the
/// course turned left twice and the right one where it turned right twice, and one of them 0
/// or above (else the course ends without a fork).
fn scores(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>, told: &Told) -> Result<i64, GenError> {
    let mut values: [i64; 3] = match edge {
        Some(e) => [[0, 0, 0], [100, 100, 100], [300, 280, -1], [5, 900, 40]][e],
        None => {
            let mut values = [0; 3];
            for v in &mut values {
                *v = if rng.random() < 0.3 { -1 } else { rng.randrange(0, 3000) };
            }
            if rng.random() < 0.2 {
                // The source's index is drawn before the target's.
                let from = values[rng.randrange_to(3) as usize];
                values[rng.randrange_to(3) as usize] = from;
            }
            values
        }
    };
    let mut mask = told.branches;
    if told.turn < -1 {
        mask &= !1;
    }
    if told.turn > 1 {
        mask &= !4;
    }
    assert!(mask != 0, "a fork's place has no branch its turn allows");
    for (k, v) in values.iter_mut().enumerate() {
        if mask >> k & 1 == 0 {
            *v = -1;
        }
    }
    if values.iter().all(|v| *v < 0) {
        // The value is drawn before the branch it goes to.
        let v = rng.randrange(0, 3000);
        let open: Vec<usize> = (0..3).filter(|k| mask >> k & 1 != 0).collect();
        values[rng.choice(&open)] = v;
    }
    place_bytes(rng, lay, st, &dwords(&values))
}

/// An edge state's value, else the drawn one. Python's `pick` is a function of both, so the
/// draw happens in the edge states too.
fn pick(edges: &[i64], edge: Option<usize>, drawn: i64) -> i64 {
    edge.map_or(drawn, |e| edges[e]) & M32
}

fn river_of<'a>(ctx: &'a Ctx, base: &str) -> &'a RiverMap {
    ctx.get::<RiverMap>().unwrap_or_else(|| panic!("a {base} argument needs a river-map before it"))
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let base = k.base;
    cx.ctx.get_or_insert_with(Told::new);
    let v = match base {
        "river-map" | "river-world" => {
            let (a, m) = river_map(cx.rng, cx.lay, cx.st, cx.guests, edge, base == "river-world")?;
            cx.ctx.set(m);
            // The steps use the blocks they allocate unchecked.
            cx.ctx.allocations_hold = true;
            a
        }
        "river-scores" => {
            let told = cx.ctx.get::<Told>().unwrap();
            scores(cx.rng, cx.lay, cx.st, edge, told)?
        }
        // A course's and a fork's along their edge (river-edge-x, river-corner-x).
        "river-direction" => match cx.ctx.get_mut::<Told>().unwrap().way.take() {
            Some(way) => way,
            None => match edge {
                Some(e) => e as i64,
                None => cx.rng.randrange_to(4),
            },
        },
        // Up to 20 steps but for a course, which a fork passes one more: one past 20 ends it
        // at once (map_river_course).
        "river-length" => {
            let top = if cx.ctx.function == "map_river_course" { 21 } else { 20 };
            let drawn = cx.rng.randrange_to(top + 1);
            pick(&LENGTH_EDGES, edge, drawn).min(top)
        }
        "river-forks" => {
            let drawn = cx.rng.randrange_to(5);
            pick(&FORK_EDGES, edge, drawn)
        }
        "river-turn" => {
            let mut turn = match edge {
                Some(e) => TURN_EDGES[e],
                None => cx.rng.randrange(-2, 3),
            };
            // A fork's course has turned no further than leaves it a branch: a course that
            // turned left twice has no left one, and right likewise.
            let told = cx.ctx.get_mut::<Told>().unwrap();
            let mask = told.branches;
            let allowed: Vec<i64> = TURN_EDGES.into_iter().filter(|t| mask & !(if *t < -1 { 1 } else { 0 }) & !(if *t > 1 { 4 } else { 0 }) != 0).collect();
            if !allowed.contains(&turn) {
                turn = cx.rng.choice(&allowed);
            }
            told.turn = turn;
            turn & M32
        }
        "river-straight" => {
            let drawn = if cx.rng.random() < 0.9 { cx.rng.randrange_to(8) } else { cx.rng.randrange(8, 22) };
            pick(&STRAIGHT_EDGES, edge, drawn)
        }
        "river-divisor" => {
            let power = 1 << cx.rng.randrange_to(20);
            let drawn = cx.rng.choice(&[0, 0, 2, 2, 4, 8, power]);
            pick(&DIVISOR_EDGES, edge, drawn)
        }
        "river-rank" => {
            let drawn = if cx.rng.random() < 0.7 { cx.rng.randrange(1, 50) } else { cx.rng.randrange(1, 4) };
            pick(&RANK_EDGES, edge, drawn)
        }
        // A course's start, or a fork's: the first, last or middle of the map's
        // (river_places), else any.
        "river-edge-x" | "river-corner-x" => {
            let m = river_of(cx.ctx, base);
            let corner = base == "river-corner-x";
            let n = if corner { m.forks.len() } else { m.courses.len() };
            let k = match edge {
                Some(e) => [0, n - 1, n / 2][e],
                None => cx.rng.randrange_to(n as i64) as usize,
            };
            let (x, y, d, branches) = if corner {
                m.forks[k]
            } else {
                let (x, y, d) = m.courses[k];
                (x, y, d, 0)
            };
            let told = cx.ctx.get_mut::<Told>().unwrap();
            told.way = Some(d);
            told.y = Some(y);
            if corner {
                told.branches = branches;
            }
            x
        }
        "river-edge-y" | "river-corner-y" => cx.ctx.get_mut::<Told>().unwrap().y.take().unwrap_or_else(|| panic!("a {base} argument needs its x before it")),
        "river-x" | "river-y" => {
            let m = river_of(cx.ctx, base);
            let n = 2 * if base == "river-x" { m.width } else { m.height };
            match edge {
                Some(e) => [1, n - 3, n / 2 | 1][e],
                None => {
                    // Mostly three tiles or more from the map's edges, where a course has
                    // room to go on.
                    let v = if n > 14 && cx.rng.random() < 0.7 { cx.rng.randrange(6, n - 7) } else { cx.rng.randrange_to(n - 1) };
                    if cx.rng.random() < 0.8 {
                        v | 1
                    } else {
                        v
                    }
                }
            }
        }
        "river-tile-x" | "river-tile-y" => {
            let m = river_of(cx.ctx, base);
            let is_x = base == "river-tile-x";
            let n = if is_x { m.width } else { m.height };
            let v = match edge {
                Some(e) => [0, n - 1, n / 2][e],
                None => cx.rng.randrange_to(n),
            };
            let told = cx.ctx.get_mut::<Told>().unwrap();
            if is_x {
                told.tile_x = v;
            } else {
                told.tile_y = v;
            }
            v & M32
        }
        // River-near-x and river-near-y: by the step drawn for the x. A tile of the map, as
        // the callers pass, wrapped where it wraps.
        "river-near-x" => {
            let width = river_of(cx.ctx, base).width;
            let step = match edge {
                Some(e) => CORNERS[e],
                None => {
                    let r = cx.rng.random();
                    if r < 0.8 {
                        cx.rng.choice(&CORNERS)
                    } else if r < 0.9 {
                        cx.rng.choice(&EIGHT)
                    } else {
                        cx.rng.choice(&FURTHER)
                    }
                }
            };
            let told = cx.ctx.get_mut::<Told>().unwrap();
            told.step = step;
            (told.tile_x + step.0).rem_euclid(width)
        }
        _ => {
            let height = river_of(cx.ctx, base).height;
            let told = cx.ctx.get::<Told>().unwrap();
            (told.tile_y + told.step.1).rem_euclid(height)
        }
    };
    Ok(Val::Int(v))
}

pub fn module() -> Module {
    Module {
        name: "map_rivers",
        kinds: vec![
            // Their tiles take more than the data region.
            KindDecl::new("river-map", MAP_EDGES.len() as i64).guests(RIVER_MAP_GUESTS).wide(),
            KindDecl::new("river-world", WORLD_EDGES.len() as i64).guests(RIVER_MAP_GUESTS).wide(),
            KindDecl::new("river-x", 3),
            KindDecl::new("river-y", 3),
            KindDecl::new("river-direction", 4),
            KindDecl::new("river-length", LENGTH_EDGES.len() as i64),
            KindDecl::new("river-forks", FORK_EDGES.len() as i64),
            KindDecl::new("river-turn", TURN_EDGES.len() as i64),
            KindDecl::new("river-straight", STRAIGHT_EDGES.len() as i64),
            KindDecl::new("river-divisor", DIVISOR_EDGES.len() as i64),
            KindDecl::new("river-scores", 4),
            KindDecl::new("river-tile-x", 3),
            KindDecl::new("river-tile-y", 3),
            KindDecl::new("river-edge-x", 3),
            KindDecl::new("river-edge-y", 1),
            KindDecl::new("river-corner-x", 3),
            KindDecl::new("river-corner-y", 1),
            KindDecl::new("river-rank", RANK_EDGES.len() as i64),
            KindDecl::new("river-near-x", 3),
            KindDecl::new("river-near-y", 3),
        ],
        looping: Some(Loop::First(&["river-map", "river-world"])),
        value: Some(value),
        copies: vec![CopyRule { slot: "map_rivers", names: &COPIED, bases: &["river-map", "river-world"] }],
        ..Module::default()
    }
}
