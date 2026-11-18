//! The land's terrain of map generation for the overrides suite (civ3/game/map_terrain.cpp).
//! Core registers the kinds among its combined ones, whose edge cases combine:
//!
//! - terrain-map: a map for the terrain's steps, small, wrapping either way, both or
//!   neither, each tile one of its own (map.h's tiles) of a land or water terrain by a
//!   random noise, mostly grassland, with hills, mountains, forests and the other land types
//!   now and then, and their base terrains as the game's set_terrain leaves them (a type's
//!   own below flood plains, else mostly grassland); their landmasses one of the map's few
//!   (water and land apart); their features random but for bits 16, 20, 21 and 22 now and
//!   then, and their resources mostly none. Its tiles' vtable holds copies of the game's
//!   methods that the steps ask (is_water, get_landmass, get_features, get_resource,
//!   is_hills_or_mountains, is_snowcapped), and guests for the terrain's type and base (which
//!   read the tile, as map_generation's), set_terrain_at (which sets it), set_flags and
//!   set_art (logged); its own vtable copies of its tile lookups (slots 0x30 and 0x34), and
//!   guests for the landmasses' search (logged) and the landmass lookups (0x84, 0x88). The
//!   final settings (age, temperature, climate) are 0 to 2, the landmasses as many as the
//!   tiles have, mostly, else a few more. The regions' words (map.h's landmass_regions and
//!   tile_regions) are a word per landmass and per tile, with room around them: the tiles'
//!   regions are none (0xffff, as Map_impl_generate leaves them) in half the states, regions
//!   0 to 3 here and there in the others; the landmasses' counts random. Allocations do not
//!   fail: the steps use their blocks unchecked. In the edge states the size, the wrapping
//!   and the settings go through TERRAIN_EDGES.
//! - terrain-x, terrain-y: a place on the terrain-map: mostly a land tile's, else any
//!   tile's, or now and then one at its edges;
//! - terrain-region: a region of the place's landmass: mostly 0 to 3, else any word but
//!   0xffff;
//! - terrain-type: a terrain to spread: one of the steps' (desert, plains, grassland,
//!   tundra, jungle, marsh), as its callers pass;
//! - terrain-visited: a byte per tile of the map, 0 mostly, 1 now and then.
//!
//! The kinds but the first need it first among the arguments (ecx).

use crate::map_generation::{dwords, place, place_big, place_bytes, vtable, CONTINENT_IS_LAND, CONTINENT_SIZE, CONTINENT_TILES, FLAGS, LANDMASS, MAP_BYTES, MAP_CONTINENTS, MAP_COUNT, MAP_HEIGHT, MAP_HIGH, MAP_LOW, MAP_SEED, MAP_SLOTS, MAP_TILES, MAP_TILE_COUNT, MAP_WIDTH, MAP_WRAP, VTABLE};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{Sparse, State};
use civ3_gen_core::registry::{CopyRule, KindDecl, Loop, Module};
use civ3_gen_world::cx::{Cx, Guests};
use civ3_gen_world::objects::map_side;
use civ3_gen_world::world::{Field, TILE, TILE_SLOTS};

// The tiles' vtable: copies of the game's methods (overrides.toml's names) and the guests.
const TILE_COPIED: [(i64, &str); 6] = [
    (0x40, "tile_is_hills_or_mountains"),
    (0x74, "tile_is_snowcapped"),
    (0x8C, "tile_is_water"),
    (0x9C, "method_dword_at_8"),
    (0xAC, "tile_get_features"),
    (0xB8, "tile_get_landmass"),
];
const TILE_GUESTS: [(i64, &str); 5] = [
    (0xC4, "tile_base_terrain"),
    (0xC8, "tile_terrain_type"),
    (0xD8, "thiscall1"),
    (0xE0, "thiscall4"),
    (0x128, "tile_set_terrain"),
];
const MAP_COPIED: [(i64, &str); 2] = [(0x30, "map_tile_xy"), (0x34, "map_tile_unchecked")];
const MAP_GUESTS: [(i64, &str); 3] = [(0x7C, "map_find_landmasses_slot"), (0x84, "map_continent"), (0x88, "map_continent_count")];
// MAP_COPIED's names, then TILE_COPIED's.
const COPIED: [&str; 8] = [
    "map_tile_xy",
    "map_tile_unchecked",
    "tile_is_hills_or_mountains",
    "tile_is_snowcapped",
    "tile_is_water",
    "method_dword_at_8",
    "tile_get_features",
    "tile_get_landmass",
];
const FEATURE_BITS: [i64; 4] = [1 << 16, 1 << 20, 1 << 21, 1 << 22];
// The map's words of the regions (map.h).
const MAP_LANDMASS_REGIONS: usize = 0x38;
const MAP_TILE_REGIONS: usize = 0x3C;
const MAP_FINAL_AGE: usize = 0x30;
const MAP_FINAL_TEMPERATURE: usize = 0x28;
const MAP_FINAL_ARIDITY: usize = 0x08;
// The land's terrain types, as the steps find them, and the water's.
const LAND: [i64; 14] = [2, 2, 2, 2, 2, 1, 0, 3, 5, 6, 7, 8, 9, 10];
const WATER: [i64; 4] = [11, 12, 13, 13];
// The edge maps: width, height, wrap flags, and the final age, temperature and climate.
const TERRAIN_EDGES: [(i64, i64, i64, i64, i64, i64); 7] = [
    (16, 16, 1, 0, 0, 0),
    (18, 16, 3, 1, 1, 1),
    (20, 16, 0, 2, 2, 2),
    (16, 20, 2, 0, 2, 1),
    (22, 16, 1, 2, 0, 2),
    (16, 16, 3, 1, 1, 0),
    (24, 18, 1, 1, 2, 0),
];
// Room around the regions' words, which a landmass outside the list reads.
const SLACK: i64 = 0x40;

// MAP_GUESTS' and TILE_GUESTS' names, sorted.
const TERRAIN_MAP_GUESTS: &[(&str, Option<i64>)] = &[
    ("map_continent", None),
    ("map_continent_count", None),
    ("map_find_landmasses_slot", None),
    ("thiscall1", None),
    ("thiscall4", None),
    ("tile_base_terrain", None),
    ("tile_set_terrain", None),
    ("tile_terrain_type", None),
];

const RESOURCE: Field = TILE.f("resource");

/// The terrain-map's map, for the kinds after it.
struct TerrainMap {
    width: i64,
    height: i64,
    places: Vec<(i64, i64)>,
    land: Vec<(i64, i64)>,
    count: i64,
    /// The place terrain-x and terrain-y share, once either has picked it.
    place: Option<(i64, i64)>,
    /// Its landmasses (MAP_HIGH + 1 of them).
    landmasses: i64,
}

/// A tile's terrain word (Tile's flags[1]): the type in bits 12 to 15 and the base in 8 to
/// 11, as set_terrain leaves them (the land's own base below flood plains, else the one it
/// had, mostly grassland: the climate makes forests of tundra and plains too), the rest
/// random.
fn terrain_bits(kind: i64, rng: &mut Random) -> i64 {
    let base = if !(4..11).contains(&kind) { kind } else { rng.choice(&[2, 2, 2, 0, 1, 3]) };
    rng.getrandbits(32) & !0xFF00 | kind << 12 | base << 8
}

/// A map for the terrain's steps (the module's doc): its address.
fn terrain_map(rng: &mut Random, lay: &mut Layout, st: &mut State, guests: &Guests, edge: Option<usize>) -> Result<(i64, TerrainMap), GenError> {
    let (width, height, wrap, age, temperature, aridity) = match edge {
        Some(e) => TERRAIN_EDGES[e],
        None => {
            let width = map_side(rng, 20);
            let height = map_side(rng, 20);
            let wrap = rng.randrange_to(4);
            let age = rng.randrange_to(3);
            let temperature = rng.randrange_to(3);
            (width, height, wrap, age, temperature, rng.randrange_to(3))
        }
    };
    let row = width >> 1;
    let count = row * height;

    let tile_vtable = vtable(rng, lay, st, guests, TILE_SLOTS, &TILE_COPIED, &TILE_GUESTS)?;

    // Land where a smooth random field is high; the landmasses: the water's 0, the land's 1
    // to 3 by a band of x.
    let phase = [rng.random() * 6.3, rng.random() * 6.3];
    let land_share = rng.choice(&[0.3, 0.5, 0.7, 0.9]);
    let mut tiles = Vec::with_capacity(count as usize);
    let mut places = Vec::with_capacity(count as usize);
    let mut land = Vec::new();
    // Every tile sets the same fields, so one buffer serves them all.
    let mut data = Sparse::new(TILE.size as usize);
    for i in 0..count {
        let y = i / row;
        let x = 2 * (i % row) + (y & 1);
        VTABLE.set(&mut data, tile_vtable);
        let high = if rng.random() < 0.9 { ((x as f64 * phase[0] + y as f64 * phase[1]) % 6.3) / 6.3 < land_share } else { rng.random() < 0.5 };
        let kind = if high { rng.choice(&LAND) } else { rng.choice(&WATER) };
        FLAGS.set_at(&mut data, terrain_bits(kind, rng), 1);
        let mut features = rng.getrandbits(32);
        for bit in FEATURE_BITS {
            features = features & !bit | if rng.random() < 0.15 { bit } else { 0 };
        }
        FLAGS.set_at(&mut data, features, 2);
        LANDMASS.set(&mut data, if high { 1 + x * 3 / width } else { 0 });
        let resource = if rng.random() < 0.8 { -1 } else { rng.randrange_to(8) };
        RESOURCE.set(&mut data, resource);
        tiles.push(place_big(lay, st, &data)?);
        places.push((x, y));
        if high {
            land.push((x, y));
        }
    }
    let array = place_bytes(rng, lay, st, &dwords(&tiles))?;

    // The landmasses' records, as many as the map's landmasses mostly, else more (of no
    // tiles): the steps index their lists by a tile's landmass unchecked.
    let continents = if rng.random() < 0.85 { 4 } else { rng.randrange(5, 8) };
    let mut records = Sparse::new(CONTINENT_SIZE * 7);
    for k in 0..7 {
        records.put_u32(CONTINENT_SIZE * k + CONTINENT_IS_LAND, (k > 0) as i64);
        records.put_u32(CONTINENT_SIZE * k + CONTINENT_TILES, rng.randrange(1, 30));
    }
    let continents_at = place(rng, lay, st, &records)?;

    // The regions' words, with room around them.
    let mut per_landmass = Vec::with_capacity(16);
    for _ in 0..8 {
        let word = if rng.random() < 0.8 { rng.randrange_to(6) } else { rng.getrandbits(16) };
        per_landmass.extend_from_slice(&(word as u16).to_le_bytes());
    }
    let landmass_regions = lay.place(rng, per_landmass.len() as i64 + 2 * SLACK, 0)? + SLACK;
    st.write(landmass_regions, &per_landmass);
    let mut per_tile = Vec::with_capacity(2 * count as usize);
    if rng.random() < 0.5 {
        per_tile.resize(2 * count as usize, 0xFF);
    } else {
        for _ in 0..count {
            let region: u16 = rng.choice(&[0xFFFF, 0xFFFF, 0, 1, 2, 3]);
            per_tile.extend_from_slice(&region.to_le_bytes());
        }
    }
    let tile_regions = lay.place(rng, per_tile.len() as i64 + 2 * SLACK, 0)? + SLACK;
    st.write(tile_regions, &per_tile);

    let own = vtable(rng, lay, st, guests, MAP_SLOTS, &MAP_COPIED, &MAP_GUESTS)?;

    let mut data = Sparse::new(MAP_BYTES);
    data.put_u32(0, own);
    data.put_u32(MAP_FINAL_AGE, age);
    data.put_u32(MAP_FINAL_TEMPERATURE, temperature);
    data.put_u32(MAP_FINAL_ARIDITY, aridity);
    data.put_u32(MAP_LANDMASS_REGIONS, landmass_regions);
    data.put_u32(MAP_TILE_REGIONS, tile_regions);
    data.put_le(MAP_TILE_COUNT, count, 2);
    data.put_u32(MAP_TILES, array);
    data.put_u32(MAP_HEIGHT, height);
    data.put_u32(MAP_WIDTH, width);
    let seed = if rng.random() < 0.05 { 0 } else { rng.getrandbits(32) };
    data.put_u32(MAP_SEED, seed);
    data.put_u32(MAP_WRAP, wrap | rng.choice(&[0, 4]));
    data.put_u32(MAP_CONTINENTS, continents_at);
    data.put_u32(MAP_LOW, 0);
    data.put_u32(MAP_HIGH, continents - 1);
    data.put_le(MAP_COUNT, 0, 2);
    let a = place(rng, lay, st, &data)?;
    Ok((a, TerrainMap { width, height, places, land, count, place: None, landmasses: continents }))
}

/// The map's landmasses as the CONT section's reader or the landmass search leaves them before the finish
/// (map_finish_sorted_continents): the records an array of operator new[] (its count before them), whose first
/// record's vtable deletes the array (its slot 0, a callback), and the list's slots, of the records' count or more,
/// the first holding landmasses (their list items) and the rest empty on no free chain: nothing frees a landmass's
/// slot (scenario_life.rs's landmasses, map_slots.rs); its last slot in use, none free.
fn landmass_list(cx: &mut Cx, map: i64) -> Result<(), GenError> {
    let rd = |st: &mut State, at: i64| st.read_word32(at).expect("the map world's word");
    let entry = cx.guests["thiscall1"].entry();
    let vtable = place_bytes(cx.rng, cx.lay, cx.st, &dwords(&[entry]))?;
    let old = rd(cx.st, map + MAP_CONTINENTS as i64);
    let n = rd(cx.st, map + MAP_HIGH as i64) + 1;
    let mut array = Sparse::new(4 + CONTINENT_SIZE * n as usize);
    array.put_u32(0, n);
    for k in 0..n as usize {
        array.put_u32(4 + CONTINENT_SIZE * k, vtable);
        let at = old + (CONTINENT_SIZE * k) as i64;
        array.put_u32(4 + CONTINENT_SIZE * k + CONTINENT_IS_LAND, rd(cx.st, at + CONTINENT_IS_LAND as i64));
        array.put_u32(4 + CONTINENT_SIZE * k + CONTINENT_TILES, rd(cx.st, at + CONTINENT_TILES as i64));
    }
    let records = place(cx.rng, cx.lay, cx.st, &array)? + 4;
    cx.st.write32(map + MAP_CONTINENTS as i64, records);
    let capacity = n + cx.rng.choice(&[0, 0, 1, 3]);
    let mut slots = Vec::with_capacity(2 * capacity as usize);
    for k in 0..capacity {
        let item = if k < n {
            let mut cont = Sparse::new(CONTINENT_SIZE);
            cont.put_u32(CONTINENT_IS_LAND, (k > 0) as i64);
            cont.put_u32(CONTINENT_TILES, cx.rng.randrange(1, 60));
            place(cx.rng, cx.lay, cx.st, &cont)? + 0x1C
        } else {
            0
        };
        slots.extend([M32, item]);
    }
    let at = place_bytes(cx.rng, cx.lay, cx.st, &dwords(&slots))?;
    cx.st.write32(map + 0x21C, at);
    cx.st.write32(map + 0x220, M32);
    cx.st.write32(map + 0x22C, capacity);
    Ok(())
}

/// terrain-x or terrain-y: of one place, the x's (picked with it).
fn coordinate(rng: &mut Random, m: &mut TerrainMap, base: &str, edge: Option<usize>) -> i64 {
    let is_x = base == "terrain-x";
    if is_x || m.place.is_none() {
        let picked = if edge == Some(2) || (edge.is_none() && rng.random() < 0.1) {
            let at_edge: Vec<(i64, i64)> = m.places.iter().copied().filter(|p| p.1 == 0 || p.1 == m.height - 1 || p.0 < 2 || p.0 >= m.width - 2).collect();
            rng.choice(&at_edge)
        } else if (edge == Some(0) || (edge.is_none() && rng.random() < 0.85)) && !m.land.is_empty() {
            rng.choice(&m.land)
        } else {
            rng.choice(&m.places)
        };
        m.place = Some(picked);
    }
    let (x, y) = m.place.expect("picked above");
    if is_x {
        x
    } else {
        y
    }
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let base = k.base;
    if base == "terrain-map" {
        let (a, m) = terrain_map(cx.rng, cx.lay, cx.st, cx.guests, edge)?;
        if cx.ctx.function == "map_finish_sorted_continents" {
            landmass_list(cx, a)?;
        }
        // The sort of the landmasses reorders the map's records (its slot 0x20, 0x005d8f80) and sets each tile's
        // landmass (the tile's slot 0xe8): callbacks of their arguments.
        if cx.ctx.function == "map_sort_continents" || cx.ctx.function == "map_finish_sorted_continents" {
            let entry = cx.guests["thiscall1"].entry();
            let rd = |st: &mut State, at: i64| st.read_word32(at).expect("the map world's word");
            let map_vtable = rd(cx.st, a);
            cx.st.write32(map_vtable + 0x20, entry);
            let tiles = rd(cx.st, a + MAP_TILES as i64);
            let first = rd(cx.st, tiles);
            let tile_vtable = rd(cx.st, first);
            cx.st.write32(tile_vtable + 0xE8, entry);
        }
        // The steps' blocks of operator new are unchecked: the game would crash where one
        // failed.
        cx.ctx.allocations_hold = true;
        cx.ctx.set(m);
        return Ok(Val::Int(a));
    }
    if base == "sort-landmass-ref" {
        // A landmass's number of the map that map_compare_continents compares on (landmass_sort_map, which
        // map_sort_continents sets before its qsort), in a word of the qsort's array: the first of the two makes
        // the map.
        if cx.ctx.get::<TerrainMap>().is_none() {
            let (a, m) = terrain_map(cx.rng, cx.lay, cx.st, cx.guests, edge)?;
            cx.st.write32(cx.places["landmass_sort_map"], a);
            cx.ctx.set(m);
        }
        let n = cx.ctx.get::<TerrainMap>().expect("made above").landmasses;
        let number = match edge {
            Some(_) => 0,
            None => cx.rng.randrange_to(n),
        };
        let at = cx.lay.place(cx.rng, 4, 0)?;
        cx.st.write32(at, number);
        return Ok(Val::Int(at));
    }
    let m = cx.ctx.get_mut::<TerrainMap>().unwrap_or_else(|| panic!("a {base} argument needs a terrain-map before it"));
    let rng = &mut *cx.rng;
    Ok(Val::Int(match base {
        "terrain-x" | "terrain-y" => coordinate(rng, m, base, edge) & M32,
        // The landmass's count of regions, a word that is never 0xffff where it is passed
        // (map_make_regions, 0x005eddb0).
        "terrain-region" => match edge {
            Some(e) => [0, 1, 3, 0xFFFE][e],
            None => {
                if rng.random() < 0.85 {
                    rng.randrange_to(4)
                } else {
                    rng.randrange_to(0xFFFF)
                }
            }
        },
        "terrain-type" => match edge {
            Some(e) => [0, 1, 2, 3, 8, 9][e],
            // Its only callers' (map::make_climate's steps).
            None => rng.choice(&[0, 1, 2, 3, 8, 9]),
        },
        // terrain-visited
        _ => {
            let n = m.count as usize;
            let share = match edge {
                Some(0) => None,
                Some(_) => Some(0.3),
                None => {
                    if rng.random() < 0.7 {
                        None
                    } else {
                        Some(0.2)
                    }
                }
            };
            let data: Vec<u8> = match share {
                None => vec![0; n],
                Some(share) => (0..n).map(|_| (rng.random() < share) as u8).collect(),
            };
            let a = cx.lay.place(rng, n as i64 + 8, 0)?;
            cx.st.write(a, &data);
            a
        }
    }))
}

pub fn module() -> Module {
    Module {
        name: "map_terrain",
        kinds: vec![
            // Its tiles take more than the data region.
            KindDecl::new("terrain-map", TERRAIN_EDGES.len() as i64).guests(TERRAIN_MAP_GUESTS).wide(),
            KindDecl::new("terrain-x", 3),
            KindDecl::new("terrain-y", 3),
            KindDecl::new("terrain-region", 4),
            KindDecl::new("terrain-type", 6),
            KindDecl::new("terrain-visited", 2),
            KindDecl::new("sort-landmass-ref", 1).guests(TERRAIN_MAP_GUESTS).wide(),
        ],
        looping: Some(Loop::First(&["terrain-map"])),
        value: Some(value),
        copies: vec![CopyRule { slot: "map_terrain", names: &COPIED, bases: &["terrain-map", "sort-landmass-ref"] }],
        ..Module::default()
    }
}
