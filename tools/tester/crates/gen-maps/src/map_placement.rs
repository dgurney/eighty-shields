//! What map generation places, and the map's checks of a site, for the overrides suite
//! (civ3/game/map_placement.cpp). Core registers the kinds among its combined ones, whose
//! edge cases combine:
//!
//! - site-map: a map, small mostly (up to 40 tiles each one of its own, else of a pool),
//!   else wide enough that the camps' reaches grow (a pool of tiles), wrapping either way,
//!   both or neither, whose tiles' vtable holds copies of the game's methods that the steps
//!   and checks ask (is_water, the landmass, the resource, the overlays' huts and camps
//!   through core's tile_overlays, the features' start location and bit 16, the city, the building and
//!   its kinds, the territory and the unit) and guests for the terrain's type, whether it
//!   has a building and its owner, set_resource (logged) and set_flags (logged); and whose
//!   own vtable holds copies of its tile lookups (slots 0x30 and 0x34), the game's landmass
//!   lookups (0x84, 0x88), guests for the AI's value of a site (0x8, a small value), the
//!   progress dialog (0xc), the resources' and the huts' site checks (0x44, by the low byte
//!   of its fourth argument, and 0x48) and the scenario's records (0x8c, map_site_record),
//!   which gives the world's GOOD and TERR records, their addresses kept past the map's
//!   fields (SITE_RECORDS). The tiles' terrains are of the 14, water from 11, now and then a
//!   city, a building, a unit, a resource, a hut, a camp, a start location's bit or
//!   another's territory; the landmasses eight, of sizes around the thresholds the code
//!   compares with (20, 37, 75); the GOOD records one to eight, of each kind, the appearance
//!   ratio 0 now and then (drawn); the TERR records' resource bits and whether they allow
//!   cities; the map's civ_count and civ_distance small, its start locations none or a few
//!   of its tiles, its seed, and the barbarians none now and then; what is on the tiles is
//!   sparse now and then. In the edge states the size and wrapping go through SITE_EDGES,
//!   the last a wide map whose tiles are clear but for a hut, a camp and territory at the
//!   ends of the checks' reaches from its middle (RINGS).
//! - site-x, site-y: a place of the site-map's map: its first, last or middle row or
//!   column, else any;
//! - site-player: a player, mostly one of the first four, else -1 or any;
//! - site-good: a GOOD record of the site-map's world;
//! - site-multiplier, site-seed, site-slot, site-coastal: the steps' arguments: the seed's
//!   multiplier (1, as the generation's one call of each step pushes), the start locations'
//!   seed offset (0 from the generation, a draw of 0xffff from a scenario's), the slot of the
//!   middle start (-1 or 1) and the count of coastal starts (the seafaring players', 0 to 31).
//!
//! The kinds but the first need it first among the arguments (ecx). The guests' code of
//! this module (the site's value, the records) is core's: `marks::map_placement`.

use crate::map_generation::{dwords, place, place_bytes, vtable, CONTINENT_IS_LAND, CONTINENT_SIZE, CONTINENT_TILES, FLAGS, LANDMASS, MAP_CONTINENTS, MAP_COUNT, MAP_HEIGHT, MAP_HIGH, MAP_LOW, MAP_SEED, MAP_SLOTS, MAP_TILES, MAP_TILE_COUNT, MAP_WIDTH, MAP_WRAP, VTABLE};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{GenError, M32};
use civ3_gen::layout::Layout;
use civ3_gen::random::Random;
use civ3_gen::state::{Sparse, State};
use civ3_gen_core::registry::{CopyRule, KindDecl, Loop, Module};
use civ3_gen_stubs::marks::map_placement::{GOOD_SIZE, SITE_RECORDS, TERR_SIZE};
use civ3_gen_world::cx::{Cx, Guests};
use civ3_gen_world::objects::map_side;
use civ3_gen_world::world::{Field, TILE, TILE_SLOTS};

// The map's fields (map.h) of its own: the world's barbarians, the resources' counts,
// civ_distance and civ_count and the start locations; past them (SITE_RECORDS), the world's
// records for map_site_record: the GOOD and TERR records' counts and addresses.
const MAP_BARBARIANS: usize = 0x10;
const MAP_RESOURCE_COUNTS: usize = 0x14C;
const MAP_CIV_DISTANCE: usize = 0x158;
const MAP_CIV_COUNT: usize = 0x15C;
const MAP_STARTS: usize = 0x16C;
// As many as the stub of the largest sea beside a tile gives (core's OWNER: none or one of
// 0 to 7), which the start locations look up.
const CONTINENTS: i64 = 8;
const CONTINENT_SIZES: [i64; 10] = [1, 5, 20, 21, 36, 37, 74, 75, 76, 200];
// The records (biq/resource.h, biq/terrain.h): a GOOD's type and appearance ratio; a TERR's
// resource bits and whether it allows cities.
const GOOD_TYPE: usize = 0x3C;
const GOOD_RATIO: usize = 0x40;
const TERR_BITS: usize = 0x08;
const TERR_ALLOW_CITIES: usize = 0x78;
const TERRAINS: i64 = 14;
// The map's vtable's slots that the steps and checks call, and the guests or copies there
// (the copies by overrides.toml's names, COPIED).
const MAP_GUESTS: [(i64, &str); 7] = [
    (0x08, "map_site_value"),
    (0x0C, "thiscall0"),
    (0x44, "map_resource_site_slot"),
    (0x48, "map_hut_site_ok"),
    (0x84, "map_continent"),
    (0x88, "map_continent_count"),
    (0x8C, "map_site_record"),
];
const MAP_COPIED: [(i64, &str); 2] = [(0x30, "map_tile_xy"), (0x34, "map_tile_unchecked")];
// A tile's slots: the copies of the game's methods (get_unit is dataio_size's code), and
// the guests.
const TILE_COPIED: [(i64, &str); 15] = [
    (0x8C, "tile_is_water"),
    (0xB8, "tile_get_landmass"),
    (0x9C, "tile_get_resource"),
    (0x3C, "tile_has_goody_hut"),
    (0x1C, "tile_has_camp"),
    (0x80, "tile_has_feature_19"),
    (0x6C, "tile_has_feature_16"),
    (0xAC, "tile_get_features"),
    (0xB4, "tile_get_city"),
    (0xBC, "tile_get_building"),
    (0x18, "tile_has_airfield"),
    (0x84, "tile_has_radar"),
    (0x4C, "tile_has_outpost"),
    (0x98, "tile_get_territory"),
    (0xA0, "dataio_size"),
];
const TILE_GUESTS: [(i64, &str); 6] = [
    (0xA8, "tile_overlays"),
    (0xC8, "tile_terrain_type"),
    (0x68, "tile_has_building_guest"),
    (0x118, "tile_building_owner_guest"),
    (0xEC, "thiscall1"),
    (0xE0, "thiscall4"),
];
// MAP_COPIED's names, then TILE_COPIED's.
const COPIED: [&str; 17] = [
    "map_tile_xy",
    "map_tile_unchecked",
    "tile_is_water",
    "tile_get_landmass",
    "tile_get_resource",
    "tile_has_goody_hut",
    "tile_has_camp",
    "tile_has_feature_19",
    "tile_has_feature_16",
    "tile_get_features",
    "tile_get_city",
    "tile_get_building",
    "tile_has_airfield",
    "tile_has_radar",
    "tile_has_outpost",
    "tile_get_territory",
    "dataio_size",
];
// The overlays' bits of a hut, a camp, an airfield, a radar tower and an outpost, and the
// features' of a start.
const HUT: i64 = 1 << 5;
const CAMP: i64 = 1 << 7;
const AIRFIELD: i64 = 1 << 29;
const RADAR: i64 = 1 << 30;
const OUTPOST: i64 = 1 << 31;
const FEATURE_START: i64 = 1 << 19;
const POOL: usize = 16;
// The edge maps: width, height and wrap flags; the last is wide enough that the camps'
// reaches are at their largest.
const SITE_EDGES: [(i64, i64, i64); 7] = [(16, 16, 1), (16, 16, 3), (18, 16, 0), (16, 18, 2), (20, 18, 1), (16, 20, 3), (196, 16, 1)];
// On that wide map, around its middle tile, which is clear land on a large landmass, the
// tiles are clear but at the last of the reaches the checks look at, west of it
// (neighbor_offset's last of a ring): a hut at the last of the 49 tiles around (n 48, 6
// west), a camp at the last of the 169 (n 168, 12 west), and territory at n 28 (4 east and
// 2 north), past the 25 that a camp's territory reaches there.
const RINGS_EDGE: usize = SITE_EDGES.len() - 1;

// MAP_GUESTS' and TILE_GUESTS' names, sorted.
const SITE_MAP_GUESTS: &[(&str, Option<i64>)] = &[
    ("map_continent", None),
    ("map_continent_count", None),
    ("map_hut_site_ok", None),
    ("map_resource_site_slot", None),
    ("map_site_record", None),
    ("map_site_value", None),
    ("thiscall0", None),
    ("thiscall1", None),
    ("thiscall4", None),
    ("tile_building_owner_guest", None),
    ("tile_has_building_guest", None),
    ("tile_overlays", None),
    ("tile_terrain_type", None),
];

const TERRITORY: Field = TILE.f("territory");
const RESOURCE: Field = TILE.f("resource");
const UNIT: Field = TILE.f("unit");
const CITY: Field = TILE.f("city");
const BUILDING: Field = TILE.f("building");
const VICTORY_POINT: Field = TILE.f("victory_location");

/// The site-map's map, for site-x and site-y.
struct Site {
    goods: i64,
    width: i64,
    height: i64,
}

fn some(rng: &mut Random, clear: bool, share: f64) -> bool {
    !clear && rng.random() < share
}

/// A tile of the world (the module's doc), with what is on it at the map's `share`, or
/// nothing (`clear`) but on land.
fn site_tile(rng: &mut Random, tile_vtable: i64, goods: i64, share: f64, clear: bool) -> Sparse {
    let mut data = Sparse::new(TILE.size as usize);
    VTABLE.set(&mut data, tile_vtable);
    let territory = if some(rng, clear, share) {
        let any = rng.getrandbits(8) | 1;
        rng.choice(&[1, 2, any])
    } else {
        0
    };
    TERRITORY.set(&mut data, territory);
    let resource = if clear || rng.random() < 0.7 { -1 } else { rng.randrange_to(goods) };
    RESOURCE.set(&mut data, resource);
    let unit = if some(rng, clear, share) { rng.randrange_to(8) } else { -1 };
    UNIT.set(&mut data, unit);
    let city = if some(rng, clear, share) { rng.randrange_to(8) } else { -1 };
    CITY.set(&mut data, city);
    let building = if some(rng, clear, share) { rng.randrange_to(8) } else { -1 };
    BUILDING.set(&mut data, building);
    // Its victory point's id (victory_location), mostly none, whose low bits the world's
    // building_owner answers.
    let point = if some(rng, clear, share) { rng.randrange_to(4) } else { -1 };
    VICTORY_POINT.set(&mut data, point);
    LANDMASS.set(&mut data, if clear { 0 } else { rng.randrange_to(CONTINENTS) });
    let overlays = if clear {
        0
    } else if rng.random() < share / 2.0 {
        rng.getrandbits(32)
    } else {
        [HUT, CAMP, AIRFIELD, RADAR, OUTPOST, 1, 4].iter().filter(|_| rng.random() < share).sum()
    };
    FLAGS.set_at(&mut data, overlays, 0);
    let kind = if clear || rng.random() < 0.65 { rng.randrange_to(11) } else { rng.randrange(11, TERRAINS) };
    let base = if !(4..11).contains(&kind) { kind } else { 2 };
    FLAGS.set_at(&mut data, rng.getrandbits(32) & !0xFF00 | kind << 12 | base << 8, 1);
    let drawn = rng.getrandbits(32);
    let start = if some(rng, clear, share) { FEATURE_START } else { 0 };
    FLAGS.set_at(&mut data, drawn & !FEATURE_START | start, 2);
    data
}

/// The world's map (the module's doc): its address.
fn site_map(rng: &mut Random, lay: &mut Layout, st: &mut State, guests: &Guests, edge: Option<usize>) -> Result<(i64, Site), GenError> {
    let (width, height, wrap) = match edge {
        Some(e) => SITE_EDGES[e],
        None => {
            let width = map_side(rng, 20);
            let height = map_side(rng, 20);
            (width, height, rng.randrange_to(4))
        }
    };
    let count = (width >> 1) * height;
    let goods = rng.randrange(1, 9);
    let rings = edge == Some(RINGS_EDGE);
    // What is on the tiles: sparse now and then, so that the checks' loops run on.
    let share = rng.choice(&[0.02, 0.1, 0.1]);

    // The landmasses, of sizes around the thresholds.
    let mut records = Sparse::new(CONTINENT_SIZE * CONTINENTS as usize);
    for k in 0..CONTINENTS as usize {
        records.put_u32(CONTINENT_SIZE * k + CONTINENT_IS_LAND, rng.randrange_to(2));
        let tiles = if rings && k == 0 { 200 } else { rng.choice(&CONTINENT_SIZES) };
        records.put_u32(CONTINENT_SIZE * k + CONTINENT_TILES, tiles);
    }
    let continents = place(rng, lay, st, &records)?;

    // The GOOD records, of each kind, and the TERR records, whose resource bits are a byte
    // of their own each: before the tiles, which would leave no room for the TERR records'
    // 0xd20 bytes.
    let mut good = Sparse::new(GOOD_SIZE as usize * goods as usize);
    for g in 0..goods as usize {
        let ratio = if rng.random() < 0.3 { 0 } else { rng.randrange(1, 160) };
        let kind = if rng.random() < 0.95 { rng.randrange_to(3) } else { rng.getrandbits(32) };
        good.put_u32(GOOD_SIZE as usize * g + GOOD_TYPE, kind);
        good.put_u32(GOOD_SIZE as usize * g + GOOD_RATIO, ratio);
    }
    let goods_at = place(rng, lay, st, &good)?;
    let mut terr = Sparse::new(TERR_SIZE as usize * TERRAINS as usize);
    for t in 0..TERRAINS as usize {
        let byte = if rng.random() < 0.5 { rng.getrandbits(8) as u8 } else { 0 };
        let bits = place_bytes(rng, lay, st, &[byte])?;
        terr.put_u32(TERR_SIZE as usize * t + TERR_BITS, bits);
        let allow: u8 = if t < 11 { rng.choice(&[0, 1, 1, 1]) } else { rng.choice(&[0, 0, 1]) };
        terr.put(TERR_SIZE as usize * t + TERR_ALLOW_CITIES, &[allow]);
    }
    let terrains_at = place(rng, lay, st, &terr)?;

    // The tiles, each its own on a small map, else of a pool.
    let tile_vtable = vtable(rng, lay, st, guests, TILE_SLOTS, &TILE_COPIED, &TILE_GUESTS)?;
    let tiles: Vec<i64> = if rings {
        let data = site_tile(rng, tile_vtable, goods, share, true);
        let clear = place(rng, lay, st, &data)?;
        let mut tiles = vec![clear; count as usize];
        let mut put_at = |rng: &mut Random, dx: i64, dy: i64, set: &dyn Fn(&mut Sparse)| -> Result<(), GenError> {
            let mut data = site_tile(rng, tile_vtable, goods, share, true);
            set(&mut data);
            let at = place(rng, lay, st, &data)?;
            tiles[((height / 2 + dy) * (width >> 1) + ((width / 2 + dx) >> 1)) as usize] = at;
            Ok(())
        };
        put_at(rng, -6, 0, &|d| FLAGS.set_at(d, HUT, 0))?;
        put_at(rng, -12, 0, &|d| FLAGS.set_at(d, CAMP, 0))?;
        put_at(rng, 4, -2, &|d| TERRITORY.set(d, 1))?;
        tiles
    } else if count <= 40 {
        let mut tiles = Vec::with_capacity(count as usize);
        for _ in 0..count {
            let data = site_tile(rng, tile_vtable, goods, share, false);
            tiles.push(place(rng, lay, st, &data)?);
        }
        tiles
    } else {
        let mut pool = Vec::with_capacity(POOL);
        for _ in 0..POOL {
            let data = site_tile(rng, tile_vtable, goods, share, false);
            pool.push(place(rng, lay, st, &data)?);
        }
        (0..count).map(|_| rng.choice(&pool)).collect()
    };
    let array = place_bytes(rng, lay, st, &dwords(&tiles))?;

    let own = vtable(rng, lay, st, guests, MAP_SLOTS, &MAP_COPIED, &MAP_GUESTS)?;

    let mut data = Sparse::new(SITE_RECORDS as usize + 0x10);
    data.put_u32(0, own);
    let barbarians = if rng.random() < 0.15 { -1 } else { rng.randrange_to(4) };
    data.put_u32(MAP_BARBARIANS, barbarians);
    data.put_le(MAP_TILE_COUNT, count, 2);
    data.put_u32(MAP_TILES, array);
    data.put_u32(MAP_RESOURCE_COUNTS, lay.place(rng, 4 * goods, 0)?);
    data.put_u32(MAP_HEIGHT, height);
    // (The new game's setup clamps it to 1..362: game_set_up, civ3/game/new_game.cpp.)
    data.put_u32(MAP_CIV_DISTANCE, rng.randrange(1, 12));
    // Its players, which the new game's setup clamps to 1 to 31.
    let civs = if rng.random() < 0.95 { rng.randrange(1, 9) } else { rng.randrange(1, 32) };
    data.put_u32(MAP_CIV_COUNT, civs);
    for k in 0..32 {
        let start = if rng.random() < 0.6 { -1 } else { rng.randrange_to(count) };
        data.put_u32(MAP_STARTS + 4 * k, start);
    }
    data.put_u32(MAP_WIDTH, width);
    let seed = if rng.random() < 0.1 { 0 } else { rng.getrandbits(32) };
    data.put_u32(MAP_SEED, seed);
    data.put_u32(MAP_WRAP, wrap | rng.choice(&[0, 4]));
    data.put_u32(MAP_CONTINENTS, continents);
    // The landmasses' indices from 0 (map.h's landmasses.free_count, 0 in every game) to the last;
    // the count, or where that is 0 the last less the first plus one.
    data.put_u32(MAP_LOW, 0);
    data.put_u32(MAP_HIGH, CONTINENTS - 1);
    let listed = if rng.random() < 0.7 { CONTINENTS } else { 0 };
    data.put_le(MAP_COUNT, listed, 2);
    let records_at = SITE_RECORDS as usize;
    data.put_u32(records_at, goods);
    data.put_u32(records_at + 4, goods_at);
    data.put_u32(records_at + 8, TERRAINS);
    data.put_u32(records_at + 12, terrains_at);
    Ok((place(rng, lay, st, &data)?, Site { goods, width, height }))
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let base = k.base;
    let rng = &mut *cx.rng;
    Ok(Val::Int(match base {
        "site-map" => {
            let (a, site) = site_map(rng, cx.lay, cx.st, cx.guests, edge)?;
            cx.ctx.set(site);
            // The steps allocate their blocks unchecked, as the game does.
            cx.ctx.allocations_hold = true;
            a
        }
        "site-player" => match edge {
            Some(e) => [0, 1, M32][e],
            None => {
                if rng.random() < 0.85 {
                    rng.randrange_to(4)
                } else {
                    let any = rng.getrandbits(32);
                    rng.choice(&[M32, any])
                }
            }
        },
        "site-multiplier" => 1,
        // 0 from the generation, random_int(0xffff) from a scenario's.
        "site-seed" => match edge {
            Some(e) => [0, 0xFFFE, 1][e],
            None => {
                if rng.random() < 0.5 {
                    0
                } else {
                    rng.randrange_to(0xFFFF)
                }
            }
        },
        // -1 (none) or 1, as the generation and a scenario pass.
        "site-slot" => match edge {
            Some(e) => [M32, 1, M32, 1][e],
            None => rng.choice(&[M32, 1]),
        },
        // The seafaring players' count (civ3/game/new_game.cpp), 0 to 31.
        "site-coastal" => match edge {
            Some(e) => [0, 1, 2, 8][e],
            None => {
                if rng.random() < 0.9 {
                    rng.randrange_to(5)
                } else {
                    rng.randrange_to(32)
                }
            }
        },
        // A GOOD record of the world's, as the resources' step passes one: the first, the last or any.
        "site-good" => {
            let m = cx.ctx.get::<Site>().expect("a site-good argument needs a site-map before it");
            match edge {
                Some(e) => [0, m.goods - 1][e],
                None => rng.randrange_to(m.goods),
            }
        }
        // site-x, site-y
        _ => {
            let m = cx.ctx.get::<Site>().unwrap_or_else(|| panic!("a {base} argument needs a site-map before it"));
            let n = if base == "site-x" { m.width } else { m.height };
            match edge {
                Some(e) => [0, n - 1, n / 2][e],
                None => rng.randrange_to(n),
            }
        }
    }))
}

pub fn module() -> Module {
    Module {
        name: "map_placement",
        kinds: vec![
            KindDecl::new("site-map", SITE_EDGES.len() as i64).guests(SITE_MAP_GUESTS),
            KindDecl::new("site-x", 3),
            KindDecl::new("site-y", 3),
            KindDecl::new("site-player", 3),
            KindDecl::new("site-good", 2),
            KindDecl::new("site-multiplier", 1),
            KindDecl::new("site-seed", 3),
            KindDecl::new("site-slot", 4),
            KindDecl::new("site-coastal", 4),
        ],
        looping: Some(Loop::First(&["site-map"])),
        value: Some(value),
        copies: vec![CopyRule { slot: "map_placement", names: &COPIED, bases: &["site-map"] }],
        ..Module::default()
    }
}
