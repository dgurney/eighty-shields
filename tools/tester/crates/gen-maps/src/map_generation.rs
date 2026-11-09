//! Map generation for the overrides suite (civ3/game/map_generation.cpp). Core registers
//! the kinds among its combined ones, whose edge cases combine:
//!
//! - noise-map: a noise map (civ3/include/civ3/game/map_generation.h), as a fill leaves
//!   it: a map's width and height, mostly small, its flags, its generator's state, the
//!   scales of a tile to a cell (128 / width and 64 / height, as the fill computes them
//!   under the game's precision) and its cells: random bytes mostly, else one value, two,
//!   a slope, all 0 or all 255. In the edge states these come in NOISE_EDGES' combinations;
//! - noise-carve, noise-carve-or-null: another such noise map, whose cells at x = 32 and
//!   96 the carve reads, or (the fill's) none;
//! - noise-width, noise-height, noise-frequency, noise-flags, noise-seed: the fill's
//!   arguments as its callers (map_generation.cpp, map_terrain.cpp) pass them: the map's
//!   width and height, mostly small, else the game's least and largest; a frequency of 2,
//!   3 or 5; the flags of a map that wraps one way or both, its poles low and its seams
//!   one or two; a seed, 0 now and then (timeGetTime's);
//! - noise-x, noise-y: a tile of the noise-map's map: its first, last or middle row or
//!   column, else any;
//! - noise-percent: the threshold's share, one of those its calls pass (PERCENTS);
//! - gen-map: a map for the generation's steps, small, wrapping either way, both or
//!   neither, each tile one of its own (map.h's tiles), whose vtable holds copies of the
//!   game's methods that the steps ask (is_water, get_landmass, set_landmass, get_features,
//!   has_river, get_rivers) and guests for its terrain's type, set_terrain_at, reset,
//!   set_landmark, set_flags and clear_flags, and whose own vtable holds copies of its tile
//!   lookups (slots 0x30 and 0x34), guests for the progress dialog's step (0xc), its
//!   landmasses' list (completion, addition, clear) and for the terrain's reset, the
//!   landmasses' search and the terrain's fixes, which have tests of their own (logged),
//!   and the game's landmass lookups (0x84, 0x88). Slot 0x74, the generation's sequence,
//!   runs on it too, with its steps stubbed. The tiles' terrain is land or water by a
//!   random noise, their landmass mostly 0, 1 or none, the features' bit 22 now and then;
//!   the world's settings as the World Setup screen leaves them (0 to 2, random, and the
//!   barbarians' -1 to 4), now and then outside; the landmasses' list three or more records
//!   whose sizes mostly suit the final landmass, as the land's step asks, so that it makes
//!   one map (the original's loop of up to ten would outlast a state's block limit), and their
//!   count none where the word of it is 0 and the indices give none. Allocations do not
//!   fail: the steps use their blocks unchecked. In the edge states the final landmass and
//!   ocean coverage and the wrapping go through GEN_EDGES.
//!
//! The kinds but the first need it first among the arguments (ecx).

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, BIG, M32};
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{Sparse, State, Where};
use civ3_gen_core::registry::{CopyRule, KindDecl, Loop, Module};
use civ3_gen_world::cx::{Cx, Guests};
use civ3_gen_world::objects::{map_side, SIDE_MAX};
use civ3_gen_world::world::{Field, TILE, TILE_SLOTS};

// A noise map: its fields and cells (map_generation.h).
const NOISE_SIZE: usize = 0x20E8;
const NOISE_WIDTH: usize = 0x00;
const NOISE_HEIGHT: usize = 0x04;
const NOISE_FLAGS: usize = 0x08;
const NOISE_RANDOM: usize = 0x0C;
const NOISE_SCALE_X: usize = 0x10;
const NOISE_SCALE_Y: usize = 0x18;
const NOISE_CELLS: usize = 0x20;
const CELLS_X: usize = 129;
const CELLS_Y: usize = 65;

#[derive(Clone, Copy)]
enum Cells {
    Random,
    Flat,
    Two,
    Slope,
    Zero,
    Full,
}

// The edge noise maps: the map's width and height, the flags and the cells.
const NOISE_EDGES: [(i64, i64, i64, Cells); 8] = [
    (100, 50, 0x03, Cells::Random),
    (20, 16, 0x09, Cells::Random),
    (362, 362, 0x1B, Cells::Random),
    (16, 16, 0x04, Cells::Flat),
    (16, 16, 0x00, Cells::Two),
    (130, 64, 0x17, Cells::Slope),
    (16, 18, 0x08, Cells::Zero),
    (256, 256, 0x1F, Cells::Full),
];
// The map's sizes (16 to 362 and even, the new game's setup's), and the frequencies and
// flags that the fill's callers pass: wraps_x and wraps_y or low_poles, two_seams, and a
// seams map's wraps_y alone.
const SIZE_EDGES: [i64; 6] = [16, 18, 60, 100, 160, 362];
const FREQUENCY_EDGES: [i64; 3] = [2, 3, 5];
const FLAG_EDGES: [i64; 7] = [0, 1, 2, 3, 9, 0x13, 0x19];
const SEED_EDGES: [i64; 4] = [0, 1, M32, 0x7FFFFFFF];
// The thresholds' shares its calls pass: constants, and the land's and the sea's shares by
// the land setting.
const PERCENTS: [i64; 21] = [18, 20, 21, 24, 25, 27, 28, 42, 47, 55, 57, 62, 63, 65, 66, 70, 72, 74, 77, 96, 100];
const PERCENT_EDGES: [i64; 6] = [18, 27, 47, 72, 96, 100];

// A map (map.h): its vtable, world settings, tiles, size, seed, wrapping and landmasses
// (the list's count by 0x230, else 0x228 - 0x224 + 1).
pub(crate) const MAP_BYTES: usize = 0x234;
const MAP_SETTINGS: usize = 0x04;
pub(crate) const MAP_TILE_COUNT: usize = 0x40;
pub(crate) const MAP_TILES: usize = 0x148;
pub(crate) const MAP_HEIGHT: usize = 0x154;
pub(crate) const MAP_WIDTH: usize = 0x168;
pub(crate) const MAP_SEED: usize = 0x1EC;
pub(crate) const MAP_WRAP: usize = 0x1F0;
pub(crate) const MAP_CONTINENTS: usize = 0x214;
pub(crate) const MAP_LOW: usize = 0x224;
pub(crate) const MAP_HIGH: usize = 0x228;
pub(crate) const MAP_COUNT: usize = 0x230;
const MAP_REGIONS: usize = 0x38;
pub(crate) const CONTINENT_SIZE: usize = 0x28;
pub(crate) const CONTINENT_IS_LAND: usize = 0x20;
pub(crate) const CONTINENT_TILES: usize = 0x24;
const CONTINENTS: usize = 5;
// The map's vtable's slots that the steps call, and the guests or copies there (the copies
// by overrides.toml's names, COPIED).
pub(crate) const MAP_SLOTS: i64 = 0x8C / 4 + 1;
const MAP_GUESTS: [(i64, &str); 9] = [
    (0x0C, "thiscall0"),
    (0x14, "map_finish_sorted_continents_slot"),
    (0x18, "map_add_continent_slot"),
    (0x1C, "map_clear_continents_slot"),
    (0x78, "map_reset_terrain_slot"),
    (0x7C, "map_find_landmasses_slot"),
    (0x80, "map_fix_terrain_slot"),
    (0x84, "map_continent"),
    (0x88, "map_continent_count"),
];
const MAP_COPIED: [(i64, &str); 2] = [(0x30, "map_tile_xy"), (0x34, "map_tile_unchecked")];
// A tile's slots: the copies of the game's methods, and the guests.
const TILE_COPIED: [(i64, &str); 6] = [
    (0x8C, "tile_is_water"),
    (0xB8, "tile_get_landmass"),
    (0xE8, "tile_set_landmass"),
    (0xAC, "tile_get_features"),
    (0x60, "tile_has_river"),
    (0x94, "tile_get_rivers"),
];
const TILE_GUESTS: [(i64, &str); 6] = [
    (0xC8, "tile_terrain_type"),
    (0x128, "tile_set_terrain"),
    (0x12C, "thiscall1"),
    (0x7C, "thiscall1"),
    (0xE0, "thiscall4"),
    (0xCC, "thiscall4"),
];
// MAP_COPIED's names, then TILE_COPIED's.
const COPIED: [&str; 8] = [
    "map_tile_xy",
    "map_tile_unchecked",
    "tile_is_water",
    "tile_get_landmass",
    "tile_set_landmass",
    "tile_get_features",
    "tile_has_river",
    "tile_get_rivers",
];
const FEATURE_DEEP: i64 = 1 << 22;
// The edge maps: width, height, wrap flags, final landmass and ocean coverage.
const GEN_EDGES: [(i64, i64, i64, i64, i64); 6] =
    [(16, 16, 1, 0, 0), (16, 16, 3, 1, 1), (18, 16, 0, 2, 2), (16, 18, 2, 1, 2), (20, 16, 1, 2, 1), (16, 20, 3, 0, 2)];

// MAP_GUESTS' and TILE_GUESTS' names, sorted.
const GEN_MAP_GUESTS: &[(&str, Option<i64>)] = &[
    ("map_add_continent_slot", None),
    ("map_clear_continents_slot", None),
    ("map_continent", None),
    ("map_continent_count", None),
    ("map_find_landmasses_slot", None),
    ("map_finish_sorted_continents_slot", None),
    ("map_fix_terrain_slot", None),
    ("map_reset_terrain_slot", None),
    ("thiscall0", None),
    ("thiscall1", None),
    ("thiscall4", None),
    ("tile_set_terrain", None),
    ("tile_terrain_type", None),
];

pub(crate) const VTABLE: Field = TILE.f("vtable");
pub(crate) const FLAGS: Field = TILE.f("flags");
pub(crate) const LANDMASS: Field = TILE.f("landmass");
pub(crate) const RIVERS: Field = TILE.f("rivers");

/// The noise-map's map, for noise-x and noise-y.
struct Noise {
    width: i64,
    height: i64,
}

pub(crate) fn place(rng: &mut Random, lay: &mut Layout, st: &mut State, data: &Sparse) -> Result<i64, GenError> {
    let a = lay.place(rng, data.len() as i64, 0)?;
    st.write_sparse(a, data);
    Ok(a)
}

pub(crate) fn place_bytes(rng: &mut Random, lay: &mut Layout, st: &mut State, data: &[u8]) -> Result<i64, GenError> {
    let a = lay.place(rng, data.len() as i64, 0)?;
    st.write(a, data);
    Ok(a)
}

/// `data` placed in the BIG region's room of a wide test (the Layout's wide_end), where a
/// map's tiles fit: a map the game makes has 128 tiles or more.
pub(crate) fn place_big(lay: &mut Layout, st: &mut State, data: &Sparse) -> Result<i64, GenError> {
    let n = data.len() as i64;
    let end = lay.wide_end.expect("a kind placed in the BIG region is a wide kind");
    let a = lay.first_fit(BIG, end, n, 0).ok_or_else(|| GenError::NoRoom(format!("no room in the BIG region for {n:#x} bytes")))?;
    lay.push_span((a, a + n));
    st.write_sparse(a, data);
    Ok(a)
}

pub(crate) fn dwords(words: &[i64]) -> Vec<u8> {
    words.iter().flat_map(|w| w.to_le_bytes()[..4].to_vec()).collect()
}

/// `slots` words at random but for the copies and the guests, placed: its address.
pub(crate) fn vtable(rng: &mut Random, lay: &mut Layout, st: &mut State, guests: &Guests, slots: i64, copied: &[(i64, &str)], guested: &[(i64, &str)]) -> Result<i64, GenError> {
    let mut words: Vec<i64> = (0..slots).map(|_| rng.getrandbits(32)).collect();
    for (slot, name) in copied {
        words[(slot / 4) as usize] = guests[&format!("copy:{name}")].entry();
    }
    for (slot, name) in guested {
        words[(slot / 4) as usize] = guests[*name].entry();
    }
    place_bytes(rng, lay, st, &dwords(&words))
}

fn cells(rng: &mut Random, pattern: Cells) -> Vec<u8> {
    let n = CELLS_X * CELLS_Y;
    match pattern {
        Cells::Flat => vec![rng.getrandbits(8) as u8; n],
        Cells::Two => {
            let two = [rng.getrandbits(8) as u8, rng.getrandbits(8) as u8];
            (0..n).map(|_| rng.choice(&two)).collect()
        }
        Cells::Slope => {
            let mut out = Vec::with_capacity(n);
            for x in 0..CELLS_X {
                for y in 0..CELLS_Y {
                    out.push((x + 2 * y) as u8);
                }
            }
            out
        }
        Cells::Zero => vec![0; n],
        Cells::Full => vec![0xFF; n],
        Cells::Random => rng.randbytes(n),
    }
}

/// A noise map placed in the data region (the module's doc): its address and its map's
/// width and height.
fn noise_map(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<usize>) -> Result<(i64, i64, i64), GenError> {
    let (width, height, flags, pattern) = match edge {
        Some(e) => NOISE_EDGES[e],
        None => {
            let width = map_side(rng, SIDE_MAX);
            let height = map_side(rng, SIDE_MAX);
            let flags = if rng.random() < 0.9 { rng.randrange_to(32) } else { rng.getrandbits(32) };
            let pattern = rng.choices_weighted(
                &[Cells::Random, Cells::Flat, Cells::Two, Cells::Slope, Cells::Zero, Cells::Full],
                &[20.0, 1.0, 1.0, 1.0, 1.0, 1.0],
                1,
            )[0];
            (width, height, flags, pattern)
        }
    };
    let mut data = Sparse::new(NOISE_SIZE);
    data.put_u32(NOISE_WIDTH, width);
    data.put_u32(NOISE_HEIGHT, height);
    data.put_u32(NOISE_FLAGS, flags);
    data.put_u32(NOISE_RANDOM, rng.getrandbits(32));
    data.put(NOISE_SCALE_X, &(128.0 / width as f64).to_le_bytes());
    data.put(NOISE_SCALE_Y, &(64.0 / height as f64).to_le_bytes());
    data.put(NOISE_CELLS, &cells(rng, pattern));
    Ok((place(rng, lay, st, &data)?, width, height))
}

fn size(rng: &mut Random, edge: Option<usize>) -> i64 {
    match edge {
        Some(e) => SIZE_EDGES[e],
        None => {
            if rng.random() < 0.9 {
                2 * rng.randrange(8, 60)
            } else {
                rng.choice(&SIZE_EDGES)
            }
        }
    }
}

/// A map for the generation's steps (the module's doc): its address.
fn gen_map(rng: &mut Random, lay: &mut Layout, st: &mut State, guests: &Guests, edge: Option<usize>) -> Result<i64, GenError> {
    let (width, height, wrap, landmass, ocean) = match edge {
        Some(e) => GEN_EDGES[e],
        None => {
            let width = map_side(rng, 20);
            let height = map_side(rng, 20);
            let wrap = rng.randrange_to(4);
            let landmass = rng.randrange_to(3);
            // The final ocean coverage, of the world setup's three.
            (width, height, wrap, landmass, rng.choice(&[0, 1, 2, 2]))
        }
    };
    let row = width >> 1;
    let count = row * height;

    // The tiles, each its own, with the vtable of the methods the steps ask.
    let tile_vtable = vtable(rng, lay, st, guests, TILE_SLOTS, &TILE_COPIED, &TILE_GUESTS)?;
    // Land where a smooth random field is high, as a map's steps leave it. Four are drawn
    // and two used: the later numbers depend on all four draws.
    let phase = [rng.random() * 6.3, rng.random() * 6.3, rng.random() * 6.3, rng.random() * 6.3];
    let mut tiles = Vec::with_capacity(count as usize);
    // Every tile sets the same fields, so one buffer serves them all.
    let mut data = Sparse::new(TILE.size as usize);
    for i in 0..count {
        let y = i / row;
        let x = 2 * (i % row) + (y & 1);
        VTABLE.set(&mut data, tile_vtable);
        let high = if rng.random() < 0.9 { (x as f64 * phase[0] + y as f64 * phase[1]) % 6.3 > 3.2 } else { rng.random() < 0.5 };
        let kind = if high { rng.choice(&[0, 1, 2, 2, 3, 5, 6, 7, 8, 9]) } else { rng.choice(&[11, 12, 13, 13, 13]) };
        let base = if !(4..11).contains(&kind) { kind } else { 2 };
        FLAGS.set_at(&mut data, rng.getrandbits(32) & !0xFF00 | kind << 12 | base << 8, 1);
        let drawn = rng.getrandbits(32);
        let deep = if rng.random() < 0.2 { FEATURE_DEEP } else { 0 };
        FLAGS.set_at(&mut data, drawn & !FEATURE_DEEP | deep, 2);
        LANDMASS.set(&mut data, rng.choice(&[-1, 0, 0, 1, 1, 2]));
        // Its rivers, a bit per side: none mostly, as the steps before the rivers' leave them.
        let rivers = if rng.random() < 0.8 { 0 } else { rng.choice(&[1, 2, 4, 8, 3, 0x88]) };
        RIVERS.set(&mut data, rivers);
        tiles.push(place_big(lay, st, &data)?);
    }
    let array = place_bytes(rng, lay, st, &dwords(&tiles))?;

    // The landmasses: sizes that suit the final landmass mostly (the land's step makes one
    // map then), else random ones.
    let suit = rng.random() < 0.85;
    let (mut sizes, mut land) = match landmass {
        0 => ([10, 8, 6, 3, 1], [1, 1, 1, 1, 0]),
        1 => ([10, 8, 2, 1, 1], [1, 1, 1, 0, 0]),
        _ => ([20, 2, 1, 1, 1], [1, 1, 0, 0, 0]),
    };
    if !suit {
        sizes = std::array::from_fn(|_| rng.randrange(1, 30));
        land = std::array::from_fn(|_| rng.randrange_to(2));
    }
    let mut records = Sparse::new(CONTINENT_SIZE * CONTINENTS);
    for k in 0..CONTINENTS {
        records.put_u32(CONTINENT_SIZE * k + CONTINENT_IS_LAND, land[k]);
        records.put_u32(CONTINENT_SIZE * k + CONTINENT_TILES, sizes[k]);
    }
    let continents = place(rng, lay, st, &records)?;

    let own = vtable(rng, lay, st, guests, MAP_SLOTS, &MAP_COPIED, &MAP_GUESTS)?;

    let mut data = Sparse::new(MAP_BYTES);
    // The settings: each chosen one 0 to 2 or random (3), the barbarians -1 to 4 (4 is
    // theirs random), now and then another, which the settings' finalization clamps; the
    // final ones the land's step reads.
    let mut hand_edited = Vec::new();
    for k in 0..6 {
        let mut v = if k == 1 { rng.randrange(-1, 5) } else { rng.randrange_to(4) };
        if rng.random() < 0.1 {
            v = rng.randrange(-2, 7);
            hand_edited.push(MAP_SETTINGS + 8 * k);
        }
        data.put_u32(MAP_SETTINGS + 8 * k, v);
    }
    data.put_u32(MAP_SETTINGS + 0x14, landmass);
    data.put_u32(MAP_SETTINGS + 0x18, rng.randrange_to(4));
    // The final aridity, temperature and age, of the setup's three.
    for off in [0x04, 0x24, 0x2C] {
        data.put_u32(MAP_SETTINGS + off, rng.randrange_to(3));
    }
    data.put_u32(MAP_SETTINGS + 0x1C, ocean);
    data.put_u32(0, own);
    data.put_le(MAP_TILE_COUNT, count, 2);
    data.put_u32(MAP_TILES, array);
    data.put_u32(MAP_HEIGHT, height);
    data.put_u32(MAP_WIDTH, width);
    let seed = if rng.random() < 0.1 { 0 } else { rng.getrandbits(32) };
    data.put_u32(MAP_SEED, seed);
    data.put_u32(MAP_WRAP, wrap | rng.choice(&[0, 4]));
    data.put_u32(MAP_CONTINENTS, continents);
    let n = if rng.random() < 0.8 { CONTINENTS as i64 } else { rng.randrange(0, CONTINENTS as i64 + 1) };
    // The landmasses' indices from 0 (map.h's unknown_224, 0 in every game) to the last;
    // the count, or where that is 0 the last less the first plus one.
    data.put_u32(MAP_LOW, 0);
    data.put_u32(MAP_HIGH, n - 1);
    let listed = if rng.random() < 0.7 { n } else { 0 };
    data.put_le(MAP_COUNT, listed, 2);
    // No regions' arrays, which only the generation's regions step holds and which it frees
    // and clears after it (map.h's landmass_regions and tile_regions).
    data.put_u32(MAP_REGIONS, 0);
    data.put_u32(MAP_REGIONS + 4, 0);
    let a = place(rng, lay, st, &data)?;
    for off in hand_edited {
        st.mark_reached(
            Where::Address(a + off as i64),
            "a hand-edited conquests.ini World* setting, which the settings' finalization clamps (civ3/game/map_generation.cpp, finalize_settings)",
            4,
        );
    }
    Ok(a)
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let base = k.base;
    Ok(Val::Int(match base {
        "noise-map" => {
            let (a, width, height) = noise_map(cx.rng, cx.lay, cx.st, edge)?;
            cx.ctx.set(Noise { width, height });
            a
        }
        "gen-map" => {
            // The steps use the blocks they allocate unchecked.
            cx.ctx.allocations_hold = true;
            gen_map(cx.rng, cx.lay, cx.st, cx.guests, edge)?
        }
        "noise-carve" | "noise-carve-or-null" => {
            let null = base == "noise-carve-or-null"
                && match edge {
                    Some(e) => e == 1,
                    None => cx.rng.random() < 0.25,
                };
            if null {
                0
            } else {
                noise_map(cx.rng, cx.lay, cx.st, None)?.0
            }
        }
        "noise-width" | "noise-height" => size(cx.rng, edge),
        "noise-frequency" => match edge {
            Some(e) => FREQUENCY_EDGES[e],
            None => cx.rng.choice(&FREQUENCY_EDGES),
        },
        "noise-flags" => match edge {
            Some(e) => FLAG_EDGES[e],
            None => cx.rng.choice(&FLAG_EDGES),
        },
        "noise-seed" => match edge {
            Some(e) => SEED_EDGES[e],
            None => {
                if cx.rng.random() < 0.15 {
                    0
                } else {
                    cx.rng.getrandbits(32)
                }
            }
        },
        "noise-percent" => match edge {
            Some(e) => PERCENT_EDGES[e],
            None => cx.rng.choice(&PERCENTS),
        },
        // noise-x, noise-y
        _ => {
            let m = cx.ctx.get::<Noise>().unwrap_or_else(|| panic!("a {base} argument needs a noise-map before it"));
            let n = if base == "noise-x" { m.width } else { m.height };
            match edge {
                Some(e) => [0, n - 1, n / 2][e],
                None => cx.rng.randrange_to(n),
            }
        }
    }))
}

pub fn module() -> Module {
    Module {
        name: "map_generation",
        kinds: vec![
            KindDecl::new("noise-map", NOISE_EDGES.len() as i64),
            KindDecl::new("noise-carve", 2),
            KindDecl::new("noise-carve-or-null", 2),
            KindDecl::new("noise-width", SIZE_EDGES.len() as i64),
            KindDecl::new("noise-height", SIZE_EDGES.len() as i64),
            KindDecl::new("noise-frequency", FREQUENCY_EDGES.len() as i64),
            KindDecl::new("noise-flags", FLAG_EDGES.len() as i64),
            KindDecl::new("noise-seed", SEED_EDGES.len() as i64),
            KindDecl::new("noise-x", 3),
            KindDecl::new("noise-y", 3),
            KindDecl::new("noise-percent", PERCENT_EDGES.len() as i64),
            // Its tiles take more than the data region.
            KindDecl::new("gen-map", GEN_EDGES.len() as i64).guests(GEN_MAP_GUESTS).wide(),
        ],
        looping: Some(Loop::First(&["noise-map", "gen-map"])),
        value: Some(value),
        copies: vec![CopyRule { slot: "map_generation", names: &COPIED, bases: &["gen-map"] }],
        ..Module::default()
    }
}
