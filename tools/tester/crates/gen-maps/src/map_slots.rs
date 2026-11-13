//! The map's vtable's small slots and its landmasses' lists for the overrides suite
//! (civ3/game/map_slots.cpp, continents.cpp). Core registers the kinds among its combined
//! ones, whose edge cases combine:
//!
//! - slot-map[:phase]: a map as a game has it, small (the new game's least sizes and a little
//!   more) with its tiles, or before its tiles' allocation none (the constructor's). Its tiles
//!   are a pool of its own whose vtable holds guests for the deleting destructor (0x10) and the
//!   reset (0x12c) and a copy of get_resource; their resources none or one of the scenario's,
//!   whose GOOD count the kind sets (the stock rules' 26, or 17). Its own vtable holds guests
//!   for the tiles' allocation (0x00), their freeing (0x10), their making (0x4c) and the
//!   landmasses' count (0x88), and copies of its tile lookups (0x30, 0x34) and the scenario's
//!   record lookup (0x8c); its resources' counts are one per GOOD record, or none. Its
//!   landmasses are in one of the two phases a game leaves them in (`phase`, or either):
//!   `building`, between the clear and the completion of the CONT section's reader or the
//!   landmasses' search, with none counted (unknown_230 0), no array and a few in the list by
//!   id, whose capacity its additions double from 1; or `finished`, after the completion,
//!   their count in unknown_230 and their array of as many (new[], with its count before it),
//!   the list emptied (its slots kept, or none from the constructor). No slot of the list is
//!   ever free (scenario_life.rs's landmasses).
//! - landmass-list[:phase]: such a map's list by id.
//! - slot-count: the count of tiles that the allocation (slot 0x00) is asked for: the map's
//!   own (slot 0x04's half its width times its height), or a TILE section's count, which its
//!   reader passes unchecked: another map's, none, or with bits above the 16 the map keeps.
//! - slot-tiles: the array that the allocation gives the making (slot 0x4c): a block of the
//!   heap of a dword per tile, or none where its allocation failed.
//! - slot-continent-count: what the array's making is asked to keep as the count: none (the
//!   clear's) or the landmasses the map counts (the completions').
//! - slot-landmass: a landmass as a reset and a CONT record's read leave the one the map's
//!   addition copies: land or water, of a count of tiles, or a record's words (the reader's
//!   is unchecked).
//! - slot-x, slot-y: a place on the slot-map;
//! - slot-resource: a GOOD record's index of the slot-map's scenario;
//! - trade-net-arrays: the trade network as far as its deleting destructor reads it: its five
//!   arrays, which its set-up allocates, or none before;
//! - landmass-count: a count of a map's landmasses, as its callers pass the game's array of a
//!   value per landmass.
//! - resource-viewer: a player (0 to 31) who asks a tile for its resource, with what its tech
//!   test reads: its id, the scenario's TECH count (a real scenario's, as the GOOD records'
//!   prerequisites are) and the game's mask per tech of the players that know it, the
//!   player's bit set in some.
//! - map-object-item: a landmass's or a building's list item (its object's 0x1c), for its
//!   item vtable's slot 0.
//! - renderer-sprites: the map's renderer (map_grid_object, the only one, which every caller
//!   passes) with its resources' and their shadows' sprites as its art's load leaves them:
//!   new[]'s arrays of a scenario's GOOD count of sprites, each with its vtable, or none (before
//!   the load, or where the scenario has no goods).
//!
//! - game-map: the game's map, map-world's (which the test's globals make first), given the
//!   vtable of its own that the map's queries call (civ3/game/map_queries.cpp): copies of its
//!   tile lookups (0x30, 0x34), of its lake, fresh water and colony site checks (0x54, 0x60,
//!   0x68, 0x6c) and of the scenario's record lookup (0x8c), and the landmasses' lookups
//!   (0x84, 0x88), with a few landmasses of land and water around the sizes the queries
//!   compare (a lake's 20), of which the tiles' are; its tiles (the pool) have a resource
//!   now and then and now and then another player's territory;
//! - game-tile: a tile of the game-map's pool;
//! - map-shell, map-shell-io: a map's block as far as its destructor writes it (its renderer's
//!   sprites), with its renderer's resources' sprites as renderer-sprites has them; or its WRLD
//!   record's DataIO;
//! - landmass-array: a map's array of landmasses as new[] makes it, each with its vtables;
//! - tile-io-delete: a tile's DataIO, for the tile's deleting destructor through it;
//! - victory-new-id: a new victory location's id (-1), with the list of them none, full, with free
//!   slots or neither;
//! - landmass-order: a permutation of the game-map's landmasses, as their sort gives it, with the
//!   map's largest sea none or kept;
//! - minimap-x, minimap-y: a place the advisors' and the replay's minimaps ask the place of:
//!   one of the map-world's mostly, else -1 (an advisor's with the other coordinate set) or a
//!   record's word past the map;
//! - nearest-landmass: a landmass for the search of the nearest city (-1 mostly), with the
//!   map's largest_sea, from which the landmasses are seas there (-1, none, now and then);
//! - nearest-filter: a player for its filters, -1 mostly, else one of the first four.
//!
//! The kinds but slot-map, landmass-list, slot-landmass and map-object-item need a slot-map
//! first among the arguments (ecx).

use crate::map_generation::{dwords, place, place_big, place_bytes, vtable, CONTINENT_IS_LAND, CONTINENT_SIZE, CONTINENT_TILES, MAP_BYTES, MAP_CONTINENTS, MAP_COUNT, MAP_HEIGHT, MAP_HIGH, MAP_LOW, MAP_SLOTS, MAP_TILES, MAP_TILE_COUNT, MAP_WIDTH, VTABLE};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::state::{Sparse, Where};
use civ3_gen_core::registry::{CopyRule, KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::objects::map_side;
use civ3_gen_checks::{ranges, real_biq};
use civ3_gen_world::world::{Field, PLAYER, TILE, TILE_SLOTS};

// The map's own vtable: its guests and the copies of the game's functions (overrides.toml's
// names).
const MAP_GUESTS: [(i64, &str); 6] = [
    (0x00, "thiscall1"),
    (0x04, "thiscall0"),
    (0x10, "thiscall0"),
    (0x1C, "thiscall0"),
    (0x4C, "thiscall1"),
    (0x88, "map_continent_count"),
];
const MAP_COPIED: [(i64, &str); 3] = [(0x30, "map_tile_xy"), (0x34, "map_tile_unchecked"), (0x8C, "map_scenario_record")];
// The tiles': the deleting destructor and the reset, and get_resource.
const TILE_GUESTS: [(i64, &str); 2] = [(0x10, "thiscall1"), (0x12C, "thiscall1")];
const TILE_COPIED: [(i64, &str); 1] = [(0x9C, "tile_get_resource")];
// MAP_COPIED's names, then TILE_COPIED's.
const COPIED: [&str; 10] = [
    "map_tile_xy",
    "map_tile_unchecked",
    "map_scenario_record",
    "tile_get_resource",
    "map_lake_within",
    "map_has_fresh_water",
    "map_colony_block",
    "map_colony_block_at",
    // The landmass's deleting destructors, which the list's items' vtable and the array's
    // records' (the image's continent_item_vtable and continent_vtable) have at slot 0.
    "continent_item_delete",
    "continent_vector_deleting_destructor",
];
// The guests' names, sorted.
const SLOT_MAP_GUESTS: &[(&str, Option<i64>)] = &[("map_continent_count", None), ("thiscall0", None), ("thiscall1", None)];

// The map's resources' counts, and its landmasses' list (MapLayout, IdListLayout).
const MAP_RESOURCE_COUNTS: usize = 0x14C;
const MAP_LANDMASSES: i64 = 0x218;
const LIST_VTABLE: usize = 0x218;
const LIST_SLOTS: usize = 0x21C;
const LIST_FREE_HEAD: usize = 0x220;
const LIST_CAPACITY: usize = 0x22C;
// A landmass's list item (ContinentLayout::item_vtable), whose address a slot holds.
const LANDMASS_ITEM: i64 = 0x1C;
// A few landmasses, as the small maps here have.
const MOST_LANDMASSES: i64 = 6;
// The rules' GOOD counts: the stock rules' and a scenario's of fewer (real_biq).
const GOOD_COUNTS: [i64; 2] = [26, 17];
const RESOURCE: Field = TILE.f("resource");

// The renderer's arrays of the resources' sprites (MapRendererLayout), and a sprite's bytes.
const RENDERER_SPRITES: [i64; 2] = [0x3EAC, 0x3EB0];
const SPRITE_SIZE: usize = 0x2C;

// The functions that meet a failed allocation, which the others' callers would crash on; and
// those called on a map before its tiles' allocation, or of its resources' counts.
const ALLOCATIONS_FAIL: [&str; 4] = ["map_allocate_tiles", "map_make_tiles", "map_base_make_tiles", "map_make_continents"];
const BEFORE_TILES: [&str; 4] = ["map_allocate_tiles", "map_allocate_tiles_for_size", "map_free_tiles", "map_alloc_resource_counts"];
// The game-map's vtable: its copies (overrides.toml's names) and its guests.
const GAME_MAP_COPIED: [(i64, &str); 7] = [
    (0x30, "map_tile_xy"),
    (0x34, "map_tile_unchecked"),
    (0x54, "map_lake_within"),
    (0x60, "map_has_fresh_water"),
    (0x68, "map_colony_block"),
    (0x6C, "map_colony_block_at"),
    (0x8C, "map_scenario_record"),
];
// And its preparation for a generation (0x50), which a save's read of the map asks.
const GAME_MAP_GUESTS: [(i64, &str); 3] = [(0x50, "thiscall0"), (0x84, "map_continent"), (0x88, "map_continent_count")];
const GAME_MAP_KIND_GUESTS: &[(&str, Option<i64>)] = &[("map_continent", None), ("map_continent_count", None), ("thiscall0", None)];
const WORLD_RECORD_GUESTS: &[(&str, Option<i64>)] = &[
    ("map_continent", None),
    ("map_continent_count", None),
    ("thiscall0", None),
    ("thiscall1", None),
    ("save_record_write", None),
    ("save_record_skip", None),
    ("record0", None),
];
// The map's WRLD FOURCC, which its constructor gives its world_record and a save's records have.
const WRLD: i64 = 0x444C5257;
// The map's landmasses' array (MapLayout::continents) and count (unknown_230), largest_sea,
// and the tiles' territory.
const MAP_LARGEST_SEA: i64 = 0x150;
const MAP_RENDERER: i64 = 0x234;
const MAP_WORLD_RECORD: i64 = 0x1F4;
// A tile's DataIO (TileLayout::io).
const TILE_IO: i64 = 0x3C;
// Through the renderer's last array of sprites (0x191a4, of 0x2d9).
const MAP_SHELL: i64 = MAP_RENDERER + 0x191a4 + 0x2d9 * 0x2c;
const TERRITORY: Field = TILE.f("territory");
const EFFECT: Field = TILE.f("effect");

// The trade network as far as its deleting destructor reads it (TradeNetLayout): its arrays.
const TRADE_NET_HEAD: usize = 0x38;
const TRADE_NET_SIZE: usize = 0x100038;
const TRADE_NET_ARRAYS: [usize; 5] = [0x1C, 0x20, 0x24, 0x2C, 0x30];

// The game's array of the players that know each tech (GameLayout::per_tech_1).
const GAME_KNOWN: i64 = 0x4F4;

// The edge maps: width, height, no tiles, and the phase (0 building, 1 finished) and the
// landmasses' count.
const SLOT_EDGES: [(i64, i64, bool, usize, i64); 6] =
    [(16, 16, false, 0, 0), (16, 16, true, 0, 0), (18, 16, false, 0, 1), (16, 18, false, 0, 4), (16, 16, false, 1, 0), (20, 16, false, 1, 3)];

#[derive(Clone, Copy, PartialEq)]
enum Phase {
    Building,
    Finished,
}

/// The slot-map's map, for the kinds after it.
struct SlotMap {
    width: i64,
    height: i64,
    count: i64,
    goods: i64,
    landmasses: i64,
}

/// A place-vector's end, for place-vector-end.
struct PlaceVector {
    last: i64,
}

/// The world-record's buffer, for world-buffer.
struct WorldBuffer(i64);

/// The game-map's tiles, for game-tile.
struct GameMap {
    pool: Vec<i64>,
    landmasses: i64,
}

/// The landmass's vtables of the image as the game's code reaches them: their slot 0, the game's
/// deleting destructors, is the copy's, as the tester keeps the image's pointers to code the game's
/// (relocation.rs's ImageData), which no copy is at.
fn landmass_vtables(cx: &mut Cx) {
    let item = cx.guests["copy:continent_item_delete"].entry();
    cx.st.write32(cx.places["continent_item_vtable"], item);
    let array = cx.guests["copy:continent_vector_deleting_destructor"].entry();
    cx.st.write32(cx.places["continent_vtable"], array);
}

/// The game-map's world_record as a save's write or read of it finds it (world-record:write|read),
/// with the buffer of the record after it (world-buffer): its DataIO's FOURCC, the map's fields
/// of its three parts written (the map-world's, else 0); its tiles' and its landmasses' DataIOs
/// with a record's write (save_record_write) and read (save_record_skip), as those of
/// save_body.rs; its resources' counts, of the scenario's GOOD count, or none. A read's buffer is
/// the record as a write of the map leaves it, its tiles' and landmasses' records of 4 or 0x2c
/// bytes; a write's, room for it.
fn world_record(cx: &mut Cx, map: i64, n: i64, continents: i64, records: usize, pool: &[i64], tile_count: i64, read: bool) -> Result<i64, GenError> {
    let io = map + MAP_WORLD_RECORD;
    // A read makes the map's array of landmasses anew (map_make_continents), with new[], which it
    // uses unchecked.
    cx.ctx.allocations_hold = true;
    cx.st.write32(io + 8, WRLD);
    let io_vtable = vtable(cx.rng, cx.lay, cx.st, cx.guests, 5, &[], &[(0, "thiscall1"), (8, "save_record_write"), (0xC, "save_record_skip"), (0x10, "record0")])?;
    // The size's copy of the last tile releases that tile's effect, which an animation of it
    // on the map holds now and then.
    if cx.ctx.function == "map_world_record_size" && cx.rng.random() < 0.5 {
        if let Some(&last) = cx.ctx.world_map.as_ref().and_then(|wm| wm.tiles.last()) {
            let effect = place(cx.rng, cx.lay, cx.st, &Sparse::new(0x20))?;
            cx.st.write32(last + EFFECT.off, effect);
        }
    }
    for t in pool {
        cx.st.write32(t + 0x3C, io_vtable);
    }
    // Each landmass's DataIO as its constructor leaves it: its block's bytes (0x0c) is_land and
    // tile_count's, 8 (continents.cpp's set_block), which its record's size adds to.
    for k in 0..records {
        cx.st.write32(continents + (CONTINENT_SIZE * k) as i64, io_vtable);
        cx.st.write32(continents + (CONTINENT_SIZE * k) as i64 + 0xC, 8);
    }
    let goods = match cx.st.read_word32(cx.places["scenario_good_count"]) {
        Some(g) if (1..=26).contains(&g) => g,
        _ => {
            cx.st.write32(cx.places["scenario_good_count"], 7);
            7
        }
    };
    let counts = if cx.rng.random() < 0.2 {
        0
    } else {
        let words: Vec<i64> = (0..goods).map(|_| cx.rng.randrange_to(5)).collect();
        place_bytes(cx.rng, cx.lay, cx.st, &dwords(&words))?
    };
    cx.st.write32(map + MAP_RESOURCE_COUNTS as i64, counts);
    // The parts' fields as the map has them, written where the world left them unwritten: the
    // players' distance and count as the WSIZ records have them, no start locations, the rest 0.
    let part = |cx: &mut Cx, from: i64, to: i64| -> Vec<u8> {
        let mut bytes = Vec::new();
        for at in (from..to).step_by(4) {
            let v = cx.st.read_word32(map + at).unwrap_or_else(|| {
                let v = match at {
                    0x158 => cx.rng.choice(&[4, 12, 20]),
                    0x15C => cx.rng.choice(&[4, 8, 16]),
                    0x16C..=0x1E8 => M32,
                    _ => 0,
                };
                cx.st.write32(map + at, v);
                v
            });
            bytes.extend_from_slice(&(v as u32).to_le_bytes());
        }
        bytes
    };
    let wmap = part(cx, MAP_LARGEST_SEA, 0x1F4);
    let own = part(cx, 0x4, 0x38);
    let tiles = tile_count;
    if !read {
        let size = 10 + 8 + 0xA4 + 8 + 0x34 + 0x48 * (tiles + n) + 4 * goods;
        let buffer = place_big(cx.lay, cx.st, &Sparse::new(size as usize))?;
        cx.ctx.set(WorldBuffer(buffer));
        return Ok(io);
    }
    let mut bytes = Vec::new();
    let record = |bytes: &mut Vec<u8>, fourcc: i64, data: &[u8]| {
        bytes.extend_from_slice(&(fourcc as u32).to_le_bytes());
        bytes.extend_from_slice(&(data.len() as u32).to_le_bytes());
        bytes.extend_from_slice(data);
    };
    record(&mut bytes, WRLD, &(n as u16).to_le_bytes());
    record(&mut bytes, WRLD, &wmap);
    record(&mut bytes, WRLD, &own);
    for _ in 0..tiles + n {
        let size = if cx.rng.random() < 0.5 { 4 } else { 0x2C };
        let data: Vec<u8> = (0..size).map(|_| cx.rng.getrandbits(8) as u8).collect();
        record(&mut bytes, 0x454C4954, &data);
    }
    for _ in 0..goods {
        bytes.extend_from_slice(&(cx.rng.randrange_to(5) as u32).to_le_bytes());
    }
    let mut data = Sparse::new(bytes.len());
    data.put(0, &bytes);
    let buffer = place_big(cx.lay, cx.st, &data)?;
    cx.ctx.set(WorldBuffer(buffer));
    Ok(io)
}

/// The renderer's resources' and their shadows' sprites as its art's load leaves them: new[]'s
/// arrays of a scenario's GOOD count of sprites, each with its vtable, or none.
fn renderer_sprites(cx: &mut Cx, renderer: i64, edge: Option<usize>) -> Result<(), GenError> {
    let loaded = match edge {
        Some(e) => e == 0,
        None => cx.rng.random() < 0.85,
    };
    let goods = cx.rng.choice(&GOOD_COUNTS) as usize;
    for at in RENDERER_SPRITES {
        let array = if loaded {
            let element_vtable = vtable(cx.rng, cx.lay, cx.st, cx.guests, 1, &[], &[(0, "thiscall1")])?;
            let mut block = Sparse::new(4 + SPRITE_SIZE * goods);
            block.put_u32(0, goods as i64);
            for k in 0..goods {
                block.put_u32(4 + SPRITE_SIZE * k, element_vtable);
            }
            place(cx.rng, cx.lay, cx.st, &block)? + 4
        } else {
            0
        };
        cx.st.write32(renderer + at, array);
    }
    Ok(())
}

/// A landmass's fields as the map's code reads them: land or water, and a count of tiles.
fn landmass_fields(cx: &mut Cx, data: &mut Sparse, at: usize) {
    data.put_u32(at + CONTINENT_IS_LAND, cx.rng.randrange_to(2));
    data.put_u32(at + CONTINENT_TILES, cx.rng.choice(&[1, 5, 20, 21, 37, 75, 200]));
}

/// A slot-map (the module's doc): its address.
fn slot_map(cx: &mut Cx, param: &str, edge: Option<usize>) -> Result<(i64, SlotMap), GenError> {
    let (width, height, no_tiles, phase, landmasses) = match edge {
        Some(e) => {
            let (w, h, none, p, n) = SLOT_EDGES[e];
            (w, h, none, [Phase::Building, Phase::Finished][p], n)
        }
        None => {
            let width = map_side(cx.rng, 20);
            let height = map_side(cx.rng, 20);
            let phase = if cx.rng.random() < 0.5 { Phase::Building } else { Phase::Finished };
            (width, height, cx.rng.random() < 0.1, phase, cx.rng.randrange(0, MOST_LANDMASSES + 1))
        }
    };
    let function = cx.ctx.function.as_str();
    let no_tiles = no_tiles && BEFORE_TILES.contains(&function);
    if !ALLOCATIONS_FAIL.contains(&function) {
        // The others use the blocks they allocate unchecked: the game would crash where one
        // failed.
        cx.ctx.allocations_hold = true;
    }
    // The frees meet a map without counts too: the counts' allocation answers none for a
    // scenario without GOOD records.
    let counts_null = matches!(function, "map_alloc_resource_counts" | "map_free" | "map_base_destruct" | "map_base_free" | "map_base_scalar_deleting_destructor");
    let phase = match param {
        "building" => Phase::Building,
        "finished" => Phase::Finished,
        _ => phase,
    };
    let goods = cx.rng.choice(&GOOD_COUNTS);
    let good_count = cx.places["scenario_good_count"];
    cx.st.write32(good_count, goods);

    let mut data = Sparse::new(MAP_BYTES);
    let count = if no_tiles { 0 } else { (width >> 1) * height };
    if count != 0 {
        let tile_vtable = vtable(cx.rng, cx.lay, cx.st, cx.guests, TILE_SLOTS, &TILE_COPIED, &TILE_GUESTS)?;
        let mut pool = Vec::with_capacity(4);
        for _ in 0..4 {
            let mut tile = Sparse::new(TILE.size as usize);
            VTABLE.set(&mut tile, tile_vtable);
            let resource = if cx.rng.random() < 0.7 { -1 } else { cx.rng.randrange_to(goods) };
            RESOURCE.set(&mut tile, resource);
            pool.push(place(cx.rng, cx.lay, cx.st, &tile)?);
        }
        let tiles: Vec<i64> = (0..count).map(|_| cx.rng.choice(&pool)).collect();
        data.put_u32(MAP_TILES, place_bytes(cx.rng, cx.lay, cx.st, &dwords(&tiles))?);
    } else {
        data.put_u32(MAP_TILES, 0);
    }
    data.put_le(MAP_TILE_COUNT, count, 2);
    data.put_u32(MAP_WIDTH, width);
    data.put_u32(MAP_HEIGHT, height);
    // The counts, which the scenario's set-up makes (map_set_up_scenario, map_prepare_generation)
    // before anything asks them.
    let counts = if counts_null && cx.rng.random() < 0.2 {
        0
    } else {
        let words: Vec<i64> = (0..goods).map(|_| cx.rng.randrange_to(count + 1)).collect();
        place_bytes(cx.rng, cx.lay, cx.st, &dwords(&words))?
    };
    data.put_u32(MAP_RESOURCE_COUNTS, counts);

    // The landmasses, by the phase.
    data.put_u32(LIST_VTABLE, cx.places["landmass_list_vtable"]);
    data.put_u32(LIST_FREE_HEAD, M32);
    data.put_u32(MAP_LOW, 0);
    let item_vtable = cx.places["continent_item_vtable"];
    landmass_vtables(cx);
    let used = if phase == Phase::Building { landmasses } else { 0 };
    let capacity = if used != 0 {
        (used as u64).next_power_of_two() as i64
    } else if cx.rng.random() < 0.5 {
        0
    } else {
        cx.rng.choice(&[1, 2, 4, 8])
    };
    let slots = if capacity != 0 {
        let mut words = Vec::with_capacity(2 * capacity as usize);
        for i in 0..capacity {
            let item = if i < used {
                let mut landmass = Sparse::new(CONTINENT_SIZE);
                landmass.put_u32(LANDMASS_ITEM as usize, item_vtable);
                landmass_fields(cx, &mut landmass, 0);
                place(cx.rng, cx.lay, cx.st, &landmass)? + LANDMASS_ITEM
            } else {
                0
            };
            words.extend([M32, item]);
        }
        place_bytes(cx.rng, cx.lay, cx.st, &dwords(&words))?
    } else {
        0
    };
    data.put_u32(LIST_SLOTS, slots);
    data.put_u32(LIST_CAPACITY, capacity);
    data.put_u32(MAP_HIGH, (used - 1) & M32);
    let (counted, array) = if phase == Phase::Finished && landmasses != 0 {
        // new[]'s block: the count, then the records, each with its vtable, whose slot 0 is
        // the vector deleting destructor.
        let element_vtable = vtable(cx.rng, cx.lay, cx.st, cx.guests, 1, &[], &[(0, "thiscall1")])?;
        let mut block = Sparse::new(4 + CONTINENT_SIZE * landmasses as usize);
        block.put_u32(0, landmasses);
        for k in 0..landmasses as usize {
            let at = 4 + CONTINENT_SIZE * k;
            block.put_u32(at, element_vtable);
            landmass_fields(cx, &mut block, at);
        }
        (landmasses, place(cx.rng, cx.lay, cx.st, &block)? + 4)
    } else {
        (0, 0)
    };
    data.put_le(MAP_COUNT, counted, 2);
    data.put_u32(MAP_CONTINENTS, array);

    let own = vtable(cx.rng, cx.lay, cx.st, cx.guests, MAP_SLOTS, &MAP_COPIED, &MAP_GUESTS)?;
    data.put_u32(0, own);
    let a = place(cx.rng, cx.lay, cx.st, &data)?;
    Ok((a, SlotMap { width, height, count, goods, landmasses: if phase == Phase::Building { used } else { counted } }))
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let base = k.base;
    let param = k.text.split_once(':').map_or("", |p| p.1);
    match base {
        "slot-map" | "landmass-list" => {
            let (a, m) = slot_map(cx, param, edge)?;
            cx.ctx.set(m);
            return Ok(Val::Int(if base == "landmass-list" { a + MAP_LANDMASSES } else { a }));
        }
        "slot-landmass" => {
            let a = cx.lay.place(cx.rng, CONTINENT_SIZE as i64, 0)?;
            let (land, tiles) = match edge {
                Some(e) => [(1, 1), (0, 20), (1, 200), (2, 0)][e],
                None => {
                    if cx.rng.random() < 0.85 {
                        (cx.rng.randrange_to(2), cx.rng.choice(&[1, 5, 20, 21, 37, 75, 200, 1500]))
                    } else {
                        (cx.rng.getrandbits(32), cx.rng.getrandbits(32))
                    }
                }
            };
            cx.st.write32(a + CONTINENT_IS_LAND as i64, land);
            cx.st.write32(a + CONTINENT_TILES as i64, tiles);
            return Ok(Val::Int(a));
        }
        "trade-net-whole" => {
            // The trade network whole (TradeNetLayout, 0x100038 bytes), which its set-up writes
            // through to its last connection: its vtable, and the arrays of its last set-up, or none
            // before its first. Its callers are the scenario's set-up (map_set_up_scenario,
            // 0x005d1840) and the map's slot 0x50 (map_prepare_generation, 0x005d8a90: a new game's,
            // a scenario's and a save's load, map_world_read); nothing else allocates the arrays, and
            // trade_net_initialize (0x0057d7e0) leaves them null at start-up, so a process's first
            // map finds them null.
            let mut data = Sparse::new(TRADE_NET_SIZE);
            data.put_u32(0, cx.places["trade_net_vtable"]);
            let first = match edge {
                Some(e) => e == 1,
                None => cx.rng.random() < 0.2,
            };
            for at in TRADE_NET_ARRAYS {
                let array = if first { 0 } else { cx.lay.place(cx.rng, 0x10, 0)? };
                data.put_u32(at, array);
            }
            // Past the wide tests' room of the BIG region (Layout's wide_end), which has no room
            // for it, as the game's global (overrides.toml's trade_net) has none in the tester.
            let n = TRADE_NET_SIZE as i64;
            let from = civ3_gen::harness::BIG + 2 * civ3_gen::layout::WIDE_ROOM;
            let a = cx
                .lay
                .first_fit(from, civ3_gen::harness::BIG + civ3_gen::harness::BIG_SIZE, n, 0)
                .ok_or_else(|| GenError::NoRoom(format!("no room in the BIG region for the trade network's {n:#x} bytes")))?;
            cx.lay.push_span((a, a + n));
            cx.st.write_sparse(a, &data);
            if first {
                for at in TRADE_NET_ARRAYS {
                    ranges::reached(cx.st, Where::Address(a + at as i64), "the network's arrays before its first set-up (trade_net_initialize)", 4);
                }
            }
            return Ok(Val::Int(a));
        }
        "trade-net-arrays" => {
            let mut data = Sparse::new(TRADE_NET_HEAD);
            data.put_u32(0, cx.places["trade_net_vtable"]);
            let set_up = match edge {
                Some(e) => e == 0,
                None => cx.rng.random() < 0.8,
            };
            for at in TRADE_NET_ARRAYS {
                let array = if set_up { cx.lay.place(cx.rng, 0x10, 0)? } else { 0 };
                data.put_u32(at, array);
            }
            return Ok(Val::Int(place(cx.rng, cx.lay, cx.st, &data)?));
        }
        "resource-viewer" => {
            let player = match edge {
                Some(e) => [0, 31, 1][e],
                None => cx.rng.randrange_to(32),
            };
            let at = cx.places["players"] + PLAYER.size * player;
            cx.st.write32(at + PLAYER.f("id").off, player);
            let techs = real_biq::counts("TECH").first().copied().unwrap_or(83);
            cx.st.write32(cx.places["scenario_tech_count"], techs);
            let masks: Vec<i64> = (0..techs).map(|_| if cx.rng.random() < 0.5 { cx.rng.getrandbits(32) | 1 << player } else { cx.rng.getrandbits(32) & !(1 << player) }).collect();
            let array = place_bytes(cx.rng, cx.lay, cx.st, &dwords(&masks))?;
            cx.st.write32(cx.places["game"] + GAME_KNOWN, array);
            return Ok(Val::Int(player));
        }
        "landmass-count" => {
            // Its callers' counts of a map's landmasses (continent_count): new[] of them, whose
            // block they use unchecked.
            cx.ctx.allocations_hold = true;
            return Ok(Val::Int(match edge {
                // A map has a landmass at least: its tiles' (map_find_landmasses).
                Some(e) => [1, 2, 40][e],
                None => cx.rng.randrange(1, 41),
            }));
        }
        "game-map" | "world-record" => {
            let wm = cx.ctx.world_map.clone().unwrap_or_else(|| panic!("a game-map needs the map-world global before it"));
            let map = cx.places["map"];
            let own = vtable(cx.rng, cx.lay, cx.st, cx.guests, MAP_SLOTS, &GAME_MAP_COPIED, &GAME_MAP_GUESTS)?;
            cx.st.write32(map, own);
            // The tiles' landmasses are 0 or 1 (world::world_tile), and a few more.
            let n = match edge {
                Some(e) => [2, 4][e],
                None => cx.rng.randrange(2, 5),
            };
            // The commerce's yield reads the landmass that the stub of city_largest_adjacent_sea
            // answers, -1 or 0 to 7 (game_stubs_0.rs, helpers::OWNER): the map has a landmass of
            // each, as a map's tiles have none beyond its count (map_find_landmasses).
            let records_n = if cx.ctx.function == "map_commerce_yield_at" { (n as usize).max(8) } else { n as usize };
            let mut records = Sparse::new(CONTINENT_SIZE * records_n);
            for k in 0..records_n {
                records.put_u32(CONTINENT_SIZE * k + CONTINENT_IS_LAND, cx.rng.randrange_to(2));
                records.put_u32(CONTINENT_SIZE * k + CONTINENT_TILES, cx.rng.choice(&[1, 5, 19, 20, 21, 37, 200]));
            }
            let continents = place(cx.rng, cx.lay, cx.st, &records)?;
            cx.st.write32(map + MAP_CONTINENTS as i64, continents);
            cx.st.write_le(map + MAP_COUNT as i64, n, 2);
            // The resources of the GOOD records the world has, where it has set their count
            // already (a city's turn's world), else of the fewest the scenarios have.
            let goods = cx.st.read_word32(cx.places["scenario_good_count"]).filter(|n| (1..=26).contains(n)).unwrap_or(7);
            for t in &wm.pool {
                if cx.rng.random() < 0.3 {
                    let resource = cx.rng.randrange_to(goods);
                    cx.st.write32(t + RESOURCE.off, resource);
                }
                if cx.rng.random() < 0.2 {
                    let player = cx.rng.randrange(1, 4);
                    cx.st.write_le(t + TERRITORY.off, player, 1);
                }
            }
            landmass_vtables(cx);
            cx.ctx.set(GameMap { pool: wm.pool.clone(), landmasses: n });
            if base == "world-record" {
                return Ok(Val::Int(world_record(cx, map, n, continents, records_n, &wm.pool, wm.tiles.len() as i64, param == "read")?));
            }
            return Ok(Val::Int(map));
        }
        "minimap-x" | "minimap-y" => {
            // A place of the map-world's map mostly, else -1 (an advisor's of none, with the
            // other coordinate set) or a record's word past the map (0x0058e560's).
            let wm = cx.ctx.world_map.as_ref().unwrap_or_else(|| panic!("a {base} needs the map-world global before it"));
            let size = if base == "minimap-x" { wm.width } else { wm.height };
            return Ok(Val::Int(match edge {
                Some(e) => [0, size - 1, M32, size, 65535][e],
                None => {
                    let r = cx.rng.random();
                    if r < 0.8 {
                        cx.rng.randrange_to(size)
                    } else if r < 0.9 {
                        M32
                    } else {
                        cx.rng.randrange(size, 65536)
                    }
                }
            }));
        }
        "world-buffer" => {
            return Ok(Val::Int(cx.ctx.get::<WorldBuffer>().unwrap_or_else(|| panic!("a world-buffer needs a world-record before it")).0));
        }
        "map-shell" | "map-shell-io" => {
            // A map as far as its destructor writes it: through its renderer's three sprites
            // (0x234 + 0x3f0c), which it gives their vtable; and its renderer's resources' sprites as
            // renderer-sprites has them, which it frees. The rest it hands its callees by address;
            // map-shell-io is its WRLD record's DataIO (0x1f4).
            let map = place_big(cx.lay, cx.st, &Sparse::new(MAP_SHELL as usize))?;
            // Its renderer's sprites as their constructor leaves them, of no art (none loaded).
            cx.st.write(map + MAP_RENDERER, &vec![0u8; (MAP_SHELL - MAP_RENDERER) as usize]);
            // Its list of landmasses by id as their completion leaves it: emptied, its slots kept
            // (all free of items) or none from the constructor.
            let capacity = match edge {
                Some(e) => [0, 4][e],
                None => cx.rng.choice(&[0, 1, 4, 16]),
            };
            let slots = if capacity == 0 {
                0
            } else {
                let words: Vec<i64> = (0..capacity).flat_map(|_| [M32, 0]).collect();
                place_bytes(cx.rng, cx.lay, cx.st, &dwords(&words))?
            };
            let list = map + MAP_LANDMASSES;
            cx.st.write(list, &dwords(&[cx.places["landmass_list_vtable"], slots, M32, 0, M32, capacity]));
            renderer_sprites(cx, map + MAP_RENDERER, edge)?;
            return Ok(Val::Int(if base == "map-shell" { map } else { map + MAP_WORLD_RECORD }));
        }
        "tile-io-delete" => {
            // A tile's DataIO (0x3c), of a tile as the tile kind has it, for its vtable's slot 0,
            // which the tile's destructor's callees take down.
            let mut data = civ3_gen_world::world::method_tile(cx.rng);
            let word = cx.rng.getrandbits(32);
            let table = place_bytes(cx.rng, cx.lay, cx.st, &dwords(&[word]))?;
            VTABLE.set(&mut data, table);
            return Ok(Val::Int(place(cx.rng, cx.lay, cx.st, &data)? + TILE_IO));
        }
        "landmass-array" => {
            // A map's array of landmasses as new[] makes it, its count before it, each with its
            // vtables as the constructor leaves them; or one landmass alone (the vector deleting
            // destructor's flags say which it is given).
            let n = match edge {
                Some(e) => [1, 3][e],
                None => cx.rng.randrange(1, 5),
            };
            let mut block = Sparse::new(4 + CONTINENT_SIZE * n as usize);
            block.put_u32(0, n);
            for k in 0..n as usize {
                block.put_u32(4 + CONTINENT_SIZE * k, cx.places["continent_vtable"]);
                block.put_u32(4 + CONTINENT_SIZE * k + LANDMASS_ITEM as usize, cx.places["continent_item_vtable"]);
            }
            return Ok(Val::Int(place(cx.rng, cx.lay, cx.st, &block)? + 4));
        }
        "place-vector" | "redraw-screen" => {
            // A vector of the main screen's places of tiles to redraw (MainScreenLayout::map_list): its
            // allocator's byte, then first, last and end; none (as the main screen's constructor leaves
            // it), full, or with room after its places, which are x and y words of a map. For
            // redraw-screen, the main screen's own, as its list (the animator empties it each frame).
            let n = match edge {
                Some(e) => [0, 3][e],
                None => cx.rng.choice(&[0, 1, 3, 6]),
            };
            let room = if n == 0 && cx.rng.random() < 0.5 { 0 } else { cx.rng.choice(&[0, 0, 1, 2, 4]) };
            let words: Vec<i64> = (0..n + room).map(|_| cx.rng.randrange_to(0x80) | cx.rng.randrange_to(0x80) << 16).collect();
            let first = if n + room == 0 { 0 } else { place_bytes(cx.rng, cx.lay, cx.st, &dwords(&words))? };
            let vector = if base == "place-vector" {
                cx.lay.place(cx.rng, 0x10, 0)?
            } else {
                cx.places["map_list"]
            };
            cx.st.write(vector, &[cx.rng.randrange_to(256) as u8]);
            cx.st.write(vector + 4, &dwords(&[first, first + 4 * n, first + 4 * (n + room)]));
            cx.ctx.set(PlaceVector { last: first + 4 * n });
            // Its growth's new[], which it uses unchecked.
            cx.ctx.allocations_hold = true;
            return Ok(Val::Int(if base == "place-vector" { vector } else { cx.places["main_screen"] }));
        }
        "place-vector-end" => {
            // The list's end, where its one caller inserts (main_screen_redraw_tile).
            let v = cx.ctx.get::<PlaceVector>().unwrap_or_else(|| panic!("a place-vector-end needs a place-vector before it"));
            return Ok(Val::Int(v.last));
        }
        "place-vector-value" => {
            let v = cx.rng.randrange_to(0x80) | cx.rng.randrange_to(0x80) << 16;
            return Ok(Val::Int(place_bytes(cx.rng, cx.lay, cx.st, &dwords(&[v]))?));
        }
        "dirty-screen" => {
            // The main screen with the bounds of the tiles changed: none yet (-1, as a new game and each
            // redraw leave them) or of a few places of a map.
            let screen = cx.places["main_screen"];
            let none = edge == Some(0) || edge.is_none() && cx.rng.random() < 0.4;
            let bounds: Vec<i64> = if none {
                vec![M32; 4]
            } else {
                let (x0, y0) = (cx.rng.randrange_to(60), cx.rng.randrange_to(60));
                vec![x0, x0 + cx.rng.randrange_to(20), y0, y0 + cx.rng.randrange_to(20)]
            };
            cx.st.write(screen + 0x4E5C, &dwords(&bounds));
            return Ok(Val::Int(screen));
        }
        "victory-new-id" => {
            // A new victory location's id, -1 as its callers pass, with the list of them as a game
            // has it: none yet (no slots), full (its last slot the capacity's last, none free), with
            // free slots chained from the latest freed, or neither; its items the objects' list items.
            // The addition's own object and the list's slots are new's, which it uses unchecked.
            cx.ctx.allocations_hold = true;
            let list = cx.places["victory_location_list"];
            let shape = match edge {
                Some(e) => e,
                None => cx.rng.randrange_to(4) as usize,
            };
            if shape == 0 {
                cx.st.write(list + 4, &dwords(&[0, M32, 0, M32, 0]));
                return Ok(Val::Int(M32));
            }
            let capacity = cx.rng.choice(&[2, 4, 8]);
            let last = if shape == 1 { capacity - 1 } else { cx.rng.randrange_to(capacity) };
            let freed: Vec<i64> = if shape == 3 && last > 0 { (0..last).filter(|_| cx.rng.random() < 0.4).collect() } else { Vec::new() };
            let mut words = Vec::with_capacity(2 * capacity as usize);
            let mut next = M32;
            let mut nexts = vec![M32; capacity as usize];
            for &f in &freed {
                nexts[f as usize] = next;
                next = f;
            }
            for i in 0..capacity {
                let item = if i <= last && !freed.contains(&i) { cx.lay.place(cx.rng, 0x30, 0)? + LANDMASS_ITEM } else { 0 };
                words.push(nexts[i as usize]);
                words.push(item);
            }
            let slots = place_bytes(cx.rng, cx.lay, cx.st, &dwords(&words))?;
            cx.st.write(list + 4, &dwords(&[slots, next, freed.len() as i64, last, capacity]));
            return Ok(Val::Int(M32));
        }
        "landmass-order" => {
            // The order the base map's sort gives the game-map's landmasses (map_sort_continents): each
            // new index's old one, a permutation of them; and the map's largest sea, none (-1) as the
            // landmasses' clear leaves it, or one a CONT section's reader kept.
            let n = cx.ctx.get::<GameMap>().unwrap_or_else(|| panic!("a landmass-order needs a game-map before it")).landmasses;
            // The reorder's copy of the landmasses is new[]'s, which it uses unchecked.
            cx.ctx.allocations_hold = true;
            let mut order: Vec<i64> = (0..n).collect();
            if edge != Some(0) {
                for i in (1..order.len()).rev() {
                    let j = cx.rng.randrange_to(i as i64 + 1) as usize;
                    order.swap(i, j);
                }
            }
            let sea = match edge {
                Some(e) => [M32, 0][e],
                None => if cx.rng.random() < 0.7 { M32 } else { cx.rng.randrange_to(n) },
            };
            cx.st.write32(cx.places["map"] + MAP_LARGEST_SEA, sea);
            return Ok(Val::Int(place_bytes(cx.rng, cx.lay, cx.st, &dwords(&order))?));
        }
        "game-tile" => {
            let m = cx.ctx.get::<GameMap>().unwrap_or_else(|| panic!("a game-tile needs a game-map before it"));
            return Ok(Val::Int(match edge {
                Some(e) => m.pool[e % m.pool.len()],
                None => cx.rng.choice(&m.pool),
            }));
        }
        "nearest-landmass" => {
            let seas_from = match edge {
                Some(e) => [M32, 1, 2][e],
                None => cx.rng.choice(&[M32, M32, 1, 2]),
            };
            cx.st.write32(cx.places["map"] + MAP_LARGEST_SEA, seas_from);
            return Ok(Val::Int(match edge {
                Some(e) => [M32, 0, 2][e],
                None => {
                    if cx.rng.random() < 0.6 {
                        M32
                    } else {
                        cx.rng.randrange_to(4)
                    }
                }
            }));
        }
        "nearest-filter" => {
            return Ok(Val::Int(match edge {
                Some(e) => [M32, 0, 1][e],
                None => {
                    if cx.rng.random() < 0.6 {
                        M32
                    } else {
                        cx.rng.randrange_to(4)
                    }
                }
            }))
        }
        "map-object-item" => return Ok(Val::Int(cx.lay.place(cx.rng, CONTINENT_SIZE as i64, 0)? + LANDMASS_ITEM)),
        "renderer-sprites" => {
            let renderer = cx.places["map_grid_object"];
            renderer_sprites(cx, renderer, edge)?;
            return Ok(Val::Int(renderer));
        }
        _ => {}
    }
    let m = cx.ctx.get::<SlotMap>().unwrap_or_else(|| panic!("a {base} argument needs a slot-map before it"));
    let (width, height, count, goods, landmasses) = (m.width, m.height, m.count, m.goods, m.landmasses);
    let rng = &mut *cx.rng;
    Ok(Val::Int(match base {
        "slot-count" => {
            let other = (map_side(rng, 20) >> 1) * map_side(rng, 20);
            let edges = [count, 0, other, 0x10000 + count, 0x10000, count + 1];
            match edge {
                Some(e) => edges[e],
                None => {
                    if rng.random() < 0.5 {
                        count
                    } else {
                        rng.choice(&edges)
                    }
                }
            }
        }
        "slot-tiles" => {
            let null = match edge {
                Some(e) => e == 1,
                None => rng.random() < 0.1,
            };
            if null {
                0
            } else {
                // The heap's block as operator new leaves it, which the making only writes.
                cx.lay.place(rng, 4 * count.max(1), 0)?
            }
        }
        "slot-x" => match edge {
            Some(e) => [0, width - 1, width / 2][e],
            None => rng.randrange_to(width),
        },
        "slot-y" => match edge {
            Some(e) => [0, height - 1, height / 2][e],
            None => rng.randrange_to(height),
        },
        "slot-resource" => match edge {
            Some(e) => [0, goods - 1][e],
            None => rng.randrange_to(goods),
        },
        // slot-continent-count
        _ => match edge {
            Some(e) => [0, landmasses][e],
            None => {
                if rng.random() < 0.5 {
                    0
                } else {
                    landmasses
                }
            }
        },
    }))
}

pub fn module() -> Module {
    Module {
        name: "map_slots",
        kinds: vec![
            KindDecl::new("slot-map", SLOT_EDGES.len() as i64).guests(SLOT_MAP_GUESTS).param(),
            KindDecl::new("landmass-list", SLOT_EDGES.len() as i64).guests(SLOT_MAP_GUESTS).param(),
            KindDecl::new("slot-count", 6),
            KindDecl::new("slot-tiles", 2),
            KindDecl::new("slot-continent-count", 2),
            KindDecl::new("slot-x", 3),
            KindDecl::new("slot-y", 3),
            KindDecl::new("slot-resource", 2),
            KindDecl::new("trade-net-arrays", 2),
            KindDecl::new("trade-net-whole", 2).wide(),
            KindDecl::new("landmass-count", 3),
            KindDecl::new("resource-viewer", 3),
            KindDecl::new("game-map", 2).guests(GAME_MAP_KIND_GUESTS),
            KindDecl::new("game-tile", 2),
            KindDecl::new("world-record", 2).guests(WORLD_RECORD_GUESTS).param().wide(),
            KindDecl::new("world-buffer", 1),
            KindDecl::new("landmass-order", 2),
            KindDecl::new("victory-new-id", 4),
            KindDecl::new("place-vector", 2),
            KindDecl::new("redraw-screen", 2),
            KindDecl::new("place-vector-end", 1),
            KindDecl::new("place-vector-value", 1),
            KindDecl::new("dirty-screen", 2),
            KindDecl::new("map-shell", 2).guests(&[("thiscall1", None)]).wide(),
            KindDecl::new("map-shell-io", 2).guests(&[("thiscall1", None)]).wide(),
            KindDecl::new("landmass-array", 2),
            KindDecl::new("tile-io-delete", 1),
            KindDecl::new("minimap-x", 5),
            KindDecl::new("minimap-y", 5),
            KindDecl::new("nearest-landmass", 3),
            KindDecl::new("nearest-filter", 3),
            KindDecl::new("slot-landmass", 4),
            KindDecl::new("map-object-item", 1),
            KindDecl::new("renderer-sprites", 2).guests(&[("thiscall1", None)]),
        ],
        looping: Some(Loop::First(&["slot-map", "landmass-list", "game-map", "world-record"])),
        value: Some(value),
        copies: vec![CopyRule { slot: "map_slots", names: &COPIED, bases: &["slot-map", "landmass-list", "game-map", "world-record"] }],
        ..Module::default()
    }
}
