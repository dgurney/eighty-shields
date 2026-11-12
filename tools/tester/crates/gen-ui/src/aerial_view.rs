//! The City View (civ3/ui/aerial_view.cpp, aerial_view_art.cpp, aerial_view_draw.cpp).
//!
//! Its functions run on the global view (aerial_view) and the city it shows, of a city-world
//! (city_queries) on a map-world. The kinds:
//!
//! - aerial-view: the view as its open leaves it on a city (aerial_view_open, 0x00407800): the city, its
//!   owner's era, its civilization's culture group, its plan's size (aerial_view_choose_layout's 0 to 2),
//!   the terrain (0 to 3) and water (aerial_view_read_site's 0 to 10), the roads' grid as the background's
//!   load leaves it (aerial_view_load_background, 0x00408600: from the layouts' table) with some corners on
//!   the routes the roads' plan made (1), the buildings' art as the loads leave it (none taken, or taken by
//!   buildings the city has), its sprites (the loads make them all, aerial_view_load_buildings; the embedded
//!   ones constructed), the lots' overrides all -8 and the landmarks' all -1 (the only values they hold),
//!   the hover and the cursor; its form's surface and its hit map live drawing surfaces;
//! - aerial-view-surface: the view's surface's place, where the second vtable's thunk is called;
//! - aerial-view-global: the same view, at the global's place, for the destructor that atexit runs;
//! - aerial-city, aerial-city-or-null: the view's city, or for the open none too (the culture advisor's
//!   command passes the city its row's id looks up, unchecked; the open's other callers pass theirs, and
//!   it passes the setting one only);
//! - aerial-building: an index of the art slots: the scenario's buildings, the second palace's 0x4e, and
//!   0x4f + art of an art no building has (aerial_view_building_of's); for aerial_view_claim_art the
//!   building of its art (the loaders' claim(building_of(art), art)), for aerial_view_art_of a lot's
//!   building or the Longevity's (its callers' lot values and aerial_view_draw_lot's);
//! - aerial-art: an art of aerial_view_art_key's (-0xb to 0x4e); for aerial_view_building_of one its
//!   callers ask (ASKED), for aerial_view_claim_art one the loaders claim (CLAIMED), for
//!   aerial_view_draw_landmark a landmark's (LANDMARK_ARTS);
//! - aerial-art-each: an art as aerial_view_art_key's callers pass it, -0xb to 0x4e (the loaders' and the
//!   drawing's arts and art_of's search), each in turn in the edge states, or a building of the
//!   scenario's, which art_of asks of first (the lots' and the Longevity's, aerial_view_building_of's of
//!   art 0x34: up to 0x9d), the switch's default above 0x4e as below 0;
//! - aerial-key, aerial-key-art: an art's key (aerial_view_art_key's string, copied) and the art, which
//!   aerial_view_building_of_key's callers pass together, of the arts they ask (ASKED);
//! - aerial-terrain, aerial-water: the view's own, as the paint passes them;
//! - aerial-row, aerial-column: a lot of the plan (13 by 17); for aerial_view_draw_houses a lot its callers
//!   pass (HouseLot), whose aerial-shape and aerial-roads go with it; aerial-corner-row,
//!   aerial-corner-column: a corner of the roads' grid, one past it (the route's steps go one past the
//!   edges, which it refuses);
//! - aerial-chance: a lot's chance, a float a generator's step gives (k / 32768, 0x0060ba80), or for
//!   aerial_view_lot_drawn 2.0 too, the sure one that aerial_view_draw_houses gives a lot by a tower;
//! - aerial-roads: whether aerial_view_draw_houses plans the roads (aerial_view_plan_roads' call) or draws
//!   the houses (aerial_view_draw_city's);
//! - aerial-what: what aerial_view_draw_lot draws (a lot's code, a building, a house, an empty plot);
//! - aerial-x, aerial-y: a place of the hit map (8 by 8 pixels) or off it;
//! - aerial-out: a dword for an output;
//! - aerial-surface, aerial-path: the forwarders' surface and a resolved path; aerial-scenario,
//!   aerial-art-name: the scenario and a name of the art.

use std::sync::OnceLock;

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::state::Sparse;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{Hook, KindDecl, Module, Phase, ReachedArg};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::drawing;
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_units::city_queries::{self as cq, CityQuery};
use civ3_gen_units::{place as place_bytes, place_sparse};
use civ3_gen_world::cx::Cx;

const VIEW_SIZE: usize = 0x2954;
const SURFACE: usize = 0x274;
const SURFACE_SIZE: usize = 0x2B8;
const CLOSE_BUTTON: usize = 0x574;
const TOWERS_DRAWN: usize = 0xC48;
const NEAR_RIVER: usize = 0xC50;
const HIT_MAP: usize = 0xC54;
const HOVERED: usize = 0xF0C;
const CLOSE_BOX: usize = 0xF14;
const RIVER_MOUTH: usize = 0xF30;
const CURSOR_SET: usize = 0xF31;
const BACKGROUND: usize = 0xF34;
const ART_TAKEN: usize = 0xF60;
const ART_OF: usize = 0x1000;
const BUILDING_SPRITES: usize = 0x1278;
const BUILDING_SHADOWS: usize = 0x14F0;
const HOUSES: usize = 0x1768;
const ROADS_SPRITES: usize = 0x17C8;
const PIECES: usize = 0x1810;
const SPARE: usize = 0x184C;
const TERRAIN_SPRITES: usize = 0x1878;
const TOWERS: usize = 0x1D48;
const PLOTS: usize = 0x1D98;
const LOT_OVERRIDE: usize = 0x1DD8;
const LANDMARKS: usize = 0x214C;
const CITY: usize = 0x2548;
const ERA: usize = 0x254C;
const CULTURE: usize = 0x2550;
const LAYOUT: usize = 0x2554;
const ROADS: usize = 0x2558;
const TERRAIN: usize = 0x294C;
const WATER: usize = 0x2950;
const ART_SLOTS: usize = 0x9E;

const PLAYER_SIZE: i64 = 0x20E4;
const PLAYER_RACE: i64 = 0x20;
const PLAYER_ERA: i64 = 0xF4;
const CIV_SIZE: i64 = 0x974;
const CIV_CULTURE: i64 = 0x90C;
const BUILDING_SIZE: i64 = 0x110;
const PALACE_SIZE: i64 = 0xB0;

/// The original game's buildings' Civilopedia keys by art (aerial_view_art_key, 0x00407070), which the
/// world's buildings take some of so that their art is found.
const ART_KEYS: [&[u8]; 0x4E] = [
    b"BLDG_Palace", b"BLDG_Barracks", b"BLDG_Granary", b"BLDG_Temple", b"BLDG_Marketplace", b"BLDG_Library",
    b"BLDG_Courthouse", b"BLDG_Walls", b"BLDG_Aqueduct", b"BLDG_Bank", b"BLDG_Cathedral", b"BLDG_University",
    b"BLDG_Colosseum", b"BLDG_Factory", b"BLDG_Manufacturing_Plant", b"BLDG_Recycling_Center", b"BLDG_Coal_Plant",
    b"BLDG_Hydro_Plant", b"BLDG_Nuclear_Plant", b"BLDG_Hospital", b"BLDG_Research_Lab", b"BLDG_Mass_Transit_System",
    b"BLDG_SAM_Missile_Battery", b"BLDG_Coastal_Fortress", b"BLDG_Solar_Plant", b"BLDG_Harbor",
    b"BLDG_Offshore_Platform", b"BLDG_Airport", b"BLDG_Police_Station", b"BLDG_Empty", b"BLDG_Pyramids",
    b"BLDG_Hanging_Gardens", b"BLDG_Colossus", b"BLDG_Lighthouse", b"BLDG_Great_Library", b"BLDG_Oracle",
    b"BLDG_Great_Wall", b"BLDG_Art_of_War", b"BLDG_Cistine_Chapel", b"BLDG_Circumnavigation", b"BLDG_Solar_System",
    b"BLDG_Great_Playhouse", b"BLDG_Inventor's_Workshop", b"BLDG_Grand_Cathedral", b"BLDG_Great_University",
    b"BLDG_Trading_Company", b"BLDG_Universal_Suffrage", b"BLDG_Hoover_Dam", b"BLDG_Theory_of_Evolution",
    b"BLDG_United_Nations", b"BLDG_Manhattan_Project", b"BLDG_Cure_for_Cancer", b"BLDG_Longevity",
    b"BLDG_SETI_Program", b"BLDG_Epic", b"BLDG_Great_Ironworks", b"BLDG_Forbidden_Palace", b"BLDG_Military_Academy",
    b"BLDG_Pentagon", b"BLDG_Wall_Street", b"BLDG_Apollo_Project", b"BLDG_SDI", b"BLDG_Intelligence_Center",
    b"BLDG_Battlefield_Medicine", b"BLDG_Empty", b"BLDG_Empty", b"BLDG_Empty", b"BLDG_Empty", b"BLDG_Empty",
    b"BLDG_Empty", b"BLDG_Empty", b"BLDG_Empty", b"BLDG_Empty", b"BLDG_Empty", b"BLDG_Internet",
    b"BLDG_Civil_Defense", b"BLDG_Stock_Exchange", b"BLDG_Commercial_Dock",
];

/// The layouts' table of the exe (aerial_view_lots, 0x00683150): by size, row and column.
static LOTS: OnceLock<Vec<i32>> = OnceLock::new();

fn read_lots(game: &std::path::Path, _data: &std::path::Path) {
    let exe = game.join("Conquests").join("Civ3Conquests.exe");
    let Ok(d) = std::fs::read(&exe) else { return };
    let u32_at = |o: usize| u32::from_le_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]]);
    let u16_at = |o: usize| u16::from_le_bytes([d[o], d[o + 1]]) as usize;
    let pe = u32_at(0x3C) as usize;
    let sections = u16_at(pe + 6);
    let optional = u16_at(pe + 20);
    let va = 0x0068_3150u32;
    for k in 0..sections {
        let o = pe + 24 + optional + 40 * k;
        let (start, raw_size, raw) = (u32_at(o + 12) + 0x40_0000, u32_at(o + 16), u32_at(o + 20) as usize);
        if va >= start && va < start + raw_size {
            let at = raw + (va - start) as usize;
            let lots = (0..3 * 13 * 17).map(|i| u32_at(at + 4 * i) as i32).collect();
            let _ = LOTS.set(lots);
            let shapes_at = at + 0xA5C + 4 - 4 * 0xB;
            let _ = SHAPES.set((0..0xB + 0x4F).map(|i| u32_at(shapes_at + 4 * i) as i32).collect());
            return;
        }
    }
}

/// The arts' shapes (aerial_view_art_shapes, 0x00683bb0), from art -0xb: the arts below 0 read the
/// dwords before the table, the layouts' last and the one after them, as shape_of_art does.
static SHAPES: OnceLock<Vec<i32>> = OnceLock::new();

/// The arts that the code asks the building of (aerial_view_building_of, which the original also
/// inlines as art_key and building_of_key of the art): the constants of their call sites, 0 to 0x3f
/// but the walls' 7 (drawn as pieces) and BLDG_Empty's 0x1d, and 0x4a to 0x4d.
const ASKED: [i64; 66] = [
    0, 1, 2, 3, 4, 5, 6, 8, 9, 0xA, 0xB, 0xC, 0xD, 0xE, 0xF, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18,
    0x19, 0x1A, 0x1B, 0x1C, 0x1E, 0x1F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C,
    0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F,
    0x4A, 0x4B, 0x4C, 0x4D,
];

/// The arts the loaders claim (aerial_view_claim_art, with the building of the art): their cells' and
/// pictures' arts (civ3/ui/aerial_view_art.cpp), 1 to 0x3f but 7 and 0x1d.
fn claimed() -> impl Iterator<Item = i64> {
    (1..0x40).filter(|a| *a != 7 && *a != 0x1D)
}

/// The landmarks the city's drawing draws, by their art (aerial_view_draw_landmark's callers' constants).
const LANDMARK_ARTS: [i64; 21] =
    [8, 0x11, 0x12, 0x18, 0x19, 0x1A, 0x1B, 0x1E, 0x1F, 0x20, 0x21, 0x23, 0x24, 0x28, 0x2D, 0x2F, 0x35, 0x3A, 0x3C, 0x3D, 0x4D];

/// aerial_view_art_key's key of an art: the original game's buildings' by art, the palace's for the second
/// palace's 0x4e, and BLDG_Empty's for any other.
fn art_key(art: i64) -> &'static [u8] {
    match art {
        0..=0x4D => ART_KEYS[art as usize],
        0x4E => b"BLDG_Palace",
        _ => b"BLDG_Empty",
    }
}

fn shape_of_art(art: i64) -> i64 {
    let shapes = SHAPES.get().expect("the shapes read at the start");
    shapes[(art + 0xB) as usize] as i64
}

fn lot(layout: i64, row: i64, column: i64) -> i64 {
    let lots = LOTS.get().expect("the layouts read at the start");
    let i = (layout * 13 + row) * 17 + column;
    if (0..lots.len() as i64).contains(&i) { lots[i as usize] as i64 } else { -8 }
}

/// What the view's kinds tell each other.
#[derive(Clone, Copy)]
struct View {
    arts: &'static [i64],
    /// The first building of the Longevity's key, which the city's drawing draws on the main road's end
    /// where the city has aerial_view_building_of's for art 0x34 (its key search, 0x00411d23..0x00411d5e), or none:
    /// without one, building_of's 0x83 is a building only in rules of more than 0x83, which the worlds
    /// never have.
    longevity: Option<i64>,
    at: i64,
    city: i64,
    buildings: i64,
    layout: i64,
}

/// The art whose key aerial-key gave.
struct KeyArt(i64);

/// The art whose building aerial-building gave aerial_view_claim_art.
struct ClaimArt(i64);

/// The lot that aerial_view_draw_houses is called on, as its callers give it: its place, its shape (0 on
/// a lot of houses or of a tower, the art's on a building's) and whether the roads' plan calls it.
#[derive(Clone, Copy)]
struct HouseLot {
    row: i64,
    column: i64,
    shape: i64,
    roads: bool,
}

/// A road shape chosen (aerial-shape), which the lot after it fits in the plan.
struct Shape(i64);
/// The main road's corner chosen.
struct RoadEnd((i64, i64));
/// The lot chosen, which what is drawn on it fits.
#[derive(Default)]
struct Spot {
    row: Option<i64>,
    column: Option<i64>,
}

/// The lots a shape takes past its own (aerial_view_road_to's and aerial_view_draw_houses'): rows, columns.
fn reach(shape: i64) -> (i64, i64) {
    match shape {
        1 => (0, 1),
        2 => (0, 2),
        3 => (1, 0),
        4 => (1, 1),
        5 => (2, 0),
        _ => (0, 0),
    }
}

/// The roads' grid as aerial_view_load_background leaves it for the plan's size: none where no road may
/// run, open corners around the houses', parks' and towers' lots, the main road's corners (1, or 0 and -1
/// on an odd row's odd corner); then corners the plan's routes ran through (aerial_view_route sets 1).
fn roads(cx: &mut Cx, layout: i64) -> Vec<i64> {
    let mut g = vec![-1i64; 14 * 18];
    for r in 0..13 {
        for k in 0..17 {
            let at = (r * 18 + k) as usize;
            if matches!(lot(layout, r, k), -6 | -7 | -10 | -9) {
                if r & 1 == 0 || k & 1 == 0 {
                    g[at] = 0;
                }
                if (r - 1) & 1 == 0 || k & 1 == 0 {
                    g[at + 18] = 0;
                }
                if r & 1 == 0 || (k - 1) & 1 == 0 {
                    g[at + 1] = 0;
                }
                if (r - 1) & 1 == 0 || (k - 1) & 1 == 0 {
                    g[at + 19] = 0;
                }
            }
        }
    }
    for r in 0..13 {
        for k in 0..17 {
            let at = (r * 18 + k) as usize;
            if matches!(lot(layout, r, k), -5 | -4) {
                if r & 1 == 0 || (k - 1) & 1 == 0 {
                    g[at] = 1;
                    g[at + 1] = 1;
                } else {
                    g[at] = 0;
                    g[at + 1] = -1;
                }
            }
        }
    }
    let routed = cx.rng.choice(&[0.0, 0.1, 0.4]);
    for v in g.iter_mut() {
        if *v == 0 && cx.rng.random() < routed {
            *v = 1;
        }
    }
    g
}

/// A sprite of the drawing world, a few shared by the view's slots, or none where a load made none (an
/// allocation that failed, which the game meets only when memory runs out): only for the lot's drawing,
/// which tests a building's picture and shadow before it draws them; the other drawings draw theirs
/// unchecked.
struct Sprites(Vec<i64>);

fn sprite(cx: &mut Cx, pool: &mut Sprites, none: f64) -> R<i64> {
    if cx.rng.random() < none {
        return Ok(0);
    }
    if pool.0.len() < 6 || cx.rng.random() < 0.1 {
        let s = drawing::value_int(cx, "drawing-sprite", Some(2))?;
        pool.0.push(s);
        return Ok(s);
    }
    Ok(cx.rng.choice(&pool.0))
}

/// The world's buildings as the view reads them: their Civilopedia keys (mostly of the original game's
/// buildings, in their order or another, some of the scenario's own), names, the river's need, the
/// wonders' kinds, and the walls' defences (building 7's, which the walls' drawing asks).
fn building_fields(cx: &mut Cx, q: &CityQuery) {
    let shift = cx.rng.choice(&[0, 0, 0, 1, 7]);
    for b in 0..q.n {
        // The first is the palace, as in every rules' file (the BIQ's reader keeps the palace's flag on
        // the first only): the second palace's art and the palace's lots look it up by its key.
        let at = q.buildings_at + BUILDING_SIZE * b;
        let key: Vec<u8> = match cx.rng.randrange_to(10) {
            _ if b == 0 => b"BLDG_Palace".to_vec(),
            0 => b"BLDG_Scenario".to_vec(),
            1..=3 => ART_KEYS[cx.rng.randrange_to(ART_KEYS.len() as i64) as usize].to_vec(),
            _ => ART_KEYS[((b + shift) % ART_KEYS.len() as i64) as usize].to_vec(),
        };
        let mut key = key;
        key.resize(32, 0);
        cx.st.write(at + 0x64, &key);
        cx.st.write(at + 0x44, b"Temple\0");
        let flags = cx.st.read_word32(at + 0xEC).unwrap_or(0);
        let river = if cx.rng.random() < 0.15 { 0x8000 } else { 0 };
        cx.st.write(at + 0xEC, &d((flags & !0x8000) | river));
        let kind = cx.rng.choice(&[0, 0, 0, 4, 8]);
        cx.st.write(at + 0xF0, &d(kind));
    }
    // The lot drawing's buildings past the mouse's (aerial_view_draw_lot's test of Battlefield Medicine's
    // and the Internet's buildings) and the Longevity's art, which the rules may give any building.
    if cx.ctx.function == "aerial_view_draw_lot" && q.n > 3 && cx.rng.random() < 0.5 {
        for (b, art) in [(1, 0x3F), (2, 0x34), (3, 0x4A)] {
            let mut key = ART_KEYS[art].to_vec();
            key.resize(32, 0);
            cx.st.write(q.buildings_at + BUILDING_SIZE * b + 0x64, &key);
        }
    }
}

/// Rules of more than 0x4e buildings, as the game's own (83), so that the second palace's art slot (0x4e) is a
/// building of its own: the world's `n` records, then the others as the world's are made (copies of them), of
/// keys of none of the art. The palace's key is elsewhere or nowhere now and then: the BIQ's reader takes the
/// keys as the file has them, and the second palace's art looks the palace up by its key (0x00412a51,
/// 0x004075fa) when no building took the palace's art. The records' place, which the scenario now has.
fn more_buildings(cx: &mut Cx, q: &CityQuery, n: i64) -> R<i64> {
    const MORE: i64 = 0x50;
    let mut all = Sparse::new((BUILDING_SIZE * MORE) as usize);
    for i in 0..BUILDING_SIZE * n {
        if let Some(byte) = cx.st.read_written(q.buildings_at + i, 1).map(|b| b[0]) {
            all.put(i as usize, &[byte]);
        }
    }
    for k in n..MORE {
        let from = BUILDING_SIZE * (k % n);
        for i in 0..BUILDING_SIZE {
            if let Some(byte) = cx.st.read_written(q.buildings_at + from + i, 1).map(|b| b[0]) {
                all.put((BUILDING_SIZE * k + i) as usize, &[byte]);
            }
        }
        let mut key = b"BLDG_Scenario".to_vec();
        key.resize(32, 0);
        all.put((BUILDING_SIZE * k + 0x64) as usize, &key);
    }
    if cx.rng.random() < 0.5 {
        let mut other = b"BLDG_Scenario".to_vec();
        other.resize(32, 0);
        all.put(0x64, &other);
        if cx.rng.random() < 0.5 {
            let k = cx.rng.randrange(1, 0x4E);
            let mut key = b"BLDG_Palace".to_vec();
            key.resize(32, 0);
            all.put((BUILDING_SIZE * k + 0x64) as usize, &key);
        }
    }
    let records = place_sparse(cx, &all)?;
    cx.st.write(cx.places["scenario_buildings"], &d(records));
    cx.st.write(cx.places["scenario_building_count"], &d(MORE));
    Ok(records)
}

fn view(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    if let Some(v) = cx.ctx.get::<View>() {
        return Ok(v.at);
    }
    let mut q = cx.ctx.get::<CityQuery>().expect("an aerial-view's hook makes its world").clone();
    building_fields(cx, &q);
    // The art's lookups and the plan's size meet the second palace's slot as a building of its own.
    let lookups = ["aerial_view_choose_layout", "aerial_view_city_has", "aerial_view_building_of"];
    if q.n > 0 && lookups.contains(&cx.ctx.function.as_str()) && cx.rng.random() < 0.35 {
        let records = more_buildings(cx, &q, q.n)?;
        let world = cx.ctx.get_mut::<CityQuery>().expect("read above");
        world.n = 0x50;
        world.buildings_at = records;
        q = world.clone();
    }
    let which = cx.rng.randrange_to(q.cities.len() as i64) as usize;
    let city = q.cities[which];
    let owner = q.city_owners[which];
    let e = edge.unwrap_or_else(|| cx.rng.randrange_to(4) as usize);
    let era = if edge.is_some() { e as i64 % 4 } else { cx.rng.randrange_to(4) };
    let players = cx.places["players"];
    cx.st.write(players + PLAYER_SIZE * owner + PLAYER_ERA, &d(era));
    // Its civilization's culture group, of the editor's five, or none (the RACE record's constructor's -1).
    let race = cx.rng.randrange_to(4);
    cx.st.write(players + PLAYER_SIZE * owner + PLAYER_RACE, &d(race));
    // The cultures' loader has one caller, which passes it any culture above -1 (0x0040cf53); a scenario's RACE
    // record may give a group past the editor's five, which its reader takes unchecked (biq/civilization.cpp).
    let culture = if cx.ctx.function == "aerial_view_load_cultures" {
        cx.rng.choice(&[0, 1, 2, 3, 4, 0, 1, 2, 3, 4, 5, 9])
    } else {
        cx.rng.choice(&[-1, 0, 1, 2, 3, 4])
    };
    let mut civs = Sparse::new((CIV_SIZE * 4) as usize);
    for r in 0..4 {
        civs.put((CIV_SIZE * r + CIV_CULTURE) as usize, &d(if r == race { culture } else { cx.rng.randrange_to(5) }));
    }
    let civs = place_sparse(cx, &civs)?;
    cx.st.write(cx.places["scenario_civilizations"], &d(civs));
    // The owner's palace's parts' bits, which its stage reads (palace_stage: 0xa4 to 0xaf), of none to all.
    let mut bits = Vec::new();
    for _ in 0..3 {
        let some = cx.rng.randrange_to(0x10000);
        bits.push(cx.rng.choice(&[0, 0x7FFF, 0xFFFF_FFFF, some]));
    }
    cx.st.write(cx.places["palaces"] + PALACE_SIZE * owner + 0xA4, &words(&bits));
    // The city's tower variants (distinct rand() % 8 of a new city's).
    let mut variants: Vec<i64> = (0..8).collect();
    for k in 0..6 {
        let j = cx.rng.randrange(k, 8);
        variants.swap(k as usize, j as usize);
    }
    cx.st.write(city + 0x74, &words(&variants[..6]));
    cx.st.write(city + 0x8C, &words(&variants[..4]));

    let layout = cx.rng.randrange_to(3);
    let mut data = Sparse::new(VIEW_SIZE);
    data.put(0, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x110, "window_run"), (0x124, "thiscall0")])?));
    let surface = drawing::value_int(cx, "drawing-surface-live", Some(3))?;
    data.put(SURFACE, &read(cx, surface, SURFACE_SIZE));
    data.put(CLOSE_BUTTON, &d(table(cx, &[(0x124, "thiscall0")])?));
    data.put(TOWERS_DRAWN, &words(&[cx.rng.randrange_to(3), cx.rng.randrange_to(2)]));
    data.put(NEAR_RIVER, &d(cx.rng.randrange_to(2)));
    let hit = drawing::value_int(cx, "drawing-surface-pixels", Some(2))?;
    let jgl = word(cx, hit + 4);
    let fmt = word(cx, jgl + 0x18);
    cx.st.write(fmt, &d(8));
    let pixels = word(cx, jgl + 0x20);
    let mut keys = Vec::new();
    for _ in 0..0x100 {
        keys.push(if cx.rng.random() < 0.5 { 0xFF } else { cx.rng.randrange_to(q.n.max(1) + 2) as u8 });
    }
    cx.st.write(pixels, &keys);
    data.put(HIT_MAP, &read(cx, hit, SURFACE_SIZE));
    data.put(HOVERED, &words(&[cx.rng.choice(&[-1, 0, 1]), cx.rng.choice(&[-1, 0, 1])]));
    data.put(CLOSE_BOX, &words(&[0x3CC, 0xF, 0x3F0, 0x35]));
    data.put(RIVER_MOUTH, &[cx.rng.randrange_to(2) as u8, cx.rng.randrange_to(2) as u8]);
    let mut pool = Sprites(Vec::new());
    let lot_nulls = if cx.ctx.function == "aerial_view_draw_lot" { 0.02 } else { 0.0 };
    // The loads make the sprites that are none, as at the first open after the start-up's clearing
    // (aerial_view_init): of a view opened before or not.
    // (Only the loads that make them: the buildings' and the roads', and those that call them.)
    let loading = ["aerial_view_load_buildings", "aerial_view_load_roads", "aerial_view_open", "aerial_view_set_city"]
        .contains(&cx.ctx.function.as_str());
    let fresh = if loading && cx.rng.random() < 0.5 { 1.0 } else { 0.0 };
    let s = sprite(cx, &mut pool, 0.0)?;
    data.put(BACKGROUND, &read(cx, s, 0x2C));
    // The art as the loads leave it (aerial_view_claim_art): a building of the scenario's took the art its
    // key names, or none; the slots past the scenario's buildings (0x4f + art) never take one, as only a
    // building the city has does.
    let mut arts = Vec::new();
    let mut longevity = None;
    for b in 0..ART_SLOTS {
        let key = if (b as i64) < q.n { read(cx, q.buildings_at + BUILDING_SIZE * b as i64 + 0x64, 32) } else { Vec::new() };
        let named = ART_KEYS.iter().position(|k| key.len() > k.len() && key[..k.len()] == **k && key[k.len()] == 0);
        let taken = named.is_some() && cx.rng.random() < 0.5;
        if named == Some(0x34) && longevity.is_none() {
            longevity = Some(b as i64);
        }
        data.put(ART_TAKEN + b, &[taken as u8]);
        let art = if taken { named.unwrap() as i64 } else { -6 };
        if taken {
            arts.push(art);
        }
        data.put(ART_OF + 4 * b, &d(art));
        let pic = sprite(cx, &mut pool, lot_nulls)?;
        data.put(BUILDING_SPRITES + 4 * b, &d(pic));
        let shadow = sprite(cx, &mut pool, lot_nulls)?;
        data.put(BUILDING_SHADOWS + 4 * b, &d(shadow));
    }
    for k in 0..(24 + 18 + 14) {
        let s = sprite(cx, &mut pool, fresh)?;
        data.put(HOUSES + 4 * k, &d(s));
    }
    let _ = ROADS_SPRITES;
    let _ = PIECES;
    let s = sprite(cx, &mut pool, 0.0)?;
    data.put(SPARE, &read(cx, s, 0x2C));
    for k in 0..28 {
        let s = sprite(cx, &mut pool, 0.0)?;
        data.put(TERRAIN_SPRITES + 0x2C * k, &read(cx, s, 0x2C));
    }
    for k in 0..(6 + 4 + 6 + 4 + 8 + 8) {
        let s = sprite(cx, &mut pool, fresh)?;
        data.put(TOWERS + 4 * k, &d(s));
    }
    let _ = PLOTS;
    data.put(LOT_OVERRIDE, &words(&[-8; 13 * 17]));
    data.put(LANDMARKS, &words(&[-1; 0xFF]));
    data.put(CITY, &d(city));
    data.put(ERA, &d(era));
    data.put(CULTURE, &d(culture));
    data.put(LAYOUT, &d(layout));
    let grid = roads(cx, layout);
    data.put(ROADS, &words(&grid));
    data.put(TERRAIN, &d(cx.rng.randrange_to(4)));
    data.put(WATER, &d(cx.rng.randrange_to(11)));
    data.put(CURSOR_SET, &[cx.rng.randrange_to(2) as u8]);
    // The pictures pcx_read's stub reads: of the art's sizes, or none where a read fails.
    let image = table(cx, &[(0xD8, "surface_width"), (0xDC, "surface_height")])?;
    let image = place_bytes(cx, &d(image))?;
    cx.st.write(HOF_IMAGE, &d(image));
    cx.ctx.pcx_reads_hold = cx.rng.random() < 0.85;
    let at = cx.places["aerial_view"];
    cx.st.write_sparse(at, &data);
    // What the roads' drawing reads past the grid's bottom row, the bytes after the view: its constructor's
    // object is 0x2954 bytes and nothing writes the twenty after it (the static storage's zeros), then the
    // city screen's Shift flag and kept settings (bytes of 0 and 1, city_form_shift_held and city_form_kept_*) and the city screen, whose first
    // dword is its vtable (0x006658b0, as its constructor installs it).
    cx.st.write(at + VIEW_SIZE as i64, &[0; 0x14]);
    let mut kept: Vec<u8> = (0..5).map(|_| cx.rng.randrange_to(2) as u8).collect();
    kept.extend([0, 0, 0]);
    cx.st.write(cx.places["city_form_shift_held"], &kept);
    let form = cx.places["city_form"];
    cx.st.write(form, &d(form - (0x0074_0A00 - 0x0066_58B0)));
    cx.ctx.set(View { arts: Box::leak(arts.into_boxed_slice()), longevity, at, city, buildings: q.n, layout });
    Ok(at)
}

/// A building's key, up to its NUL.
fn key_of(cx: &mut Cx, q: &CityQuery, b: i64) -> Vec<u8> {
    let mut key = read(cx, q.buildings_at + BUILDING_SIZE * b + 0x64, 32);
    key.truncate(key.iter().position(|c| *c == 0).unwrap_or(key.len()));
    key
}

/// The art of the original game's buildings that a building's key names, if any.
fn named_art(cx: &mut Cx, q: &CityQuery, b: i64) -> Option<i64> {
    let key = key_of(cx, q, b);
    ART_KEYS.iter().position(|k| key == **k).map(|a| a as i64)
}

/// aerial_view_building_of's of an art: the art slot that holds it, else the first building of its key
/// (aerial_view_building_of_key, ignoring case), else art + 0x4f.
fn building_of(cx: &mut Cx, v: &View, q: &CityQuery, art: i64) -> i64 {
    for slot in 0..ART_SLOTS as i64 {
        let held = read(cx, v.at + ART_OF as i64 + 4 * slot, 4);
        if i32::from_le_bytes([held[0], held[1], held[2], held[3]]) as i64 == art {
            return slot;
        }
    }
    (0..q.n).find(|b| key_of(cx, q, *b).eq_ignore_ascii_case(art_key(art))).unwrap_or(art + 0x4F)
}

/// aerial_view_art_of's of a building: its own art where its key is that art's, else the first art of its
/// key (-0xb to 0x4e), else none (-6), as for a building past the rules' count.
fn art_of(cx: &mut Cx, q: &CityQuery, b: i64) -> i64 {
    if b >= q.n {
        return -6;
    }
    let key = key_of(cx, q, b);
    if key.eq_ignore_ascii_case(art_key(b)) {
        return b;
    }
    (-0xB..=0x4E).find(|a| key.eq_ignore_ascii_case(art_key(*a))).unwrap_or(-6)
}

/// The buildings that the layouts' lots name, which the drawings ask the art of.
fn lot_buildings() -> Vec<i64> {
    let lots = LOTS.get().expect("the layouts read at the start");
    let mut out: Vec<i64> = lots.iter().filter(|w| **w >= 0).map(|w| *w as i64).collect();
    out.sort_unstable();
    out.dedup();
    out
}

fn tower(what: i64) -> bool {
    what == -10 || what == -9
}

/// A lot that aerial_view_draw_houses is called on: of houses (-6) or a building, by the city's drawing
/// (0x00412046, 0x00412148) and the roads' plan (0x0041394b), and of a tower, by the plan alone; the
/// buildings of arts 8 and 0x19 drawn as landmarks by neither. Its shape is 0 but on a building's lot, the
/// art's (aerial_view_art_shapes, by aerial_view_art_of's art). Now and then one of a tower or by one,
/// where the houses always stand in a modern era (the lots it looks at below and to the right).
fn house_lot(cx: &mut Cx) -> HouseLot {
    const AROUND: [(i64, i64); 8] = [(1, 0), (0, 1), (1, 1), (2, 0), (0, 2), (2, 1), (1, 2), (2, 2)];
    let v = *cx.ctx.get::<View>().expect("an aerial-row after its view");
    let q = cx.ctx.get::<CityQuery>().expect("the view's world").clone();
    let landmarks = [building_of(cx, &v, &q, 8), building_of(cx, &v, &q, 0x19)];
    let (mut lots, mut by_towers) = (Vec::new(), Vec::new());
    for r in 0..13 {
        for k in 0..17 {
            let what = lot(v.layout, r, k);
            if !(what == -6 || tower(what) || what >= 0 && !landmarks.contains(&what)) {
                continue;
            }
            lots.push((r, k, what));
            if tower(what) || AROUND.iter().any(|(dr, dk)| tower(lot(v.layout, r + dr, k + dk))) {
                by_towers.push((r, k, what));
            }
        }
    }
    let (row, column, what) = if !by_towers.is_empty() && cx.rng.random() < 0.5 { cx.rng.choice(&by_towers) } else { cx.rng.choice(&lots) };
    let shape = if what < 0 { 0 } else { shape_of_art(art_of(cx, &q, what)) };
    // The city's drawing draws only the lots of the buildings of the rules (listed) and none of a tower's.
    let roads = tower(what) || what >= q.n || cx.rng.random() < 0.5;
    HouseLot { row, column, shape, roads }
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "aerial-view" => int(view(cx, edge)?),
        "aerial-view-surface" => int(view(cx, edge)? + SURFACE as i64),
        // The view writes itself at the global's place: its first dword again, as the global's value.
        "aerial-view-global" => {
            let at = view(cx, edge)?;
            let vtable = read(cx, at, 4);
            Ok(Val::Bytes(whole(&vtable)))
        }
        // An art's key, of an art the code asks the building of: of one a building's key names, mostly,
        // as the loaders ask of the buildings they place, else of one none names.
        "aerial-key" => {
            view(cx, None)?;
            let q = cx.ctx.get::<CityQuery>().expect("the view's world").clone();
            let named: Vec<i64> = (0..q.n).filter_map(|b| named_art(cx, &q, b)).filter(|a| ASKED.contains(a)).collect();
            let art = match edge {
                Some(0) => ASKED[0],
                Some(1) => ASKED[ASKED.len() - 1],
                _ if !named.is_empty() && cx.rng.random() < 0.7 => cx.rng.choice(&named),
                _ => cx.rng.choice(&ASKED),
            };
            cx.ctx.set(KeyArt(art));
            let mut key = art_key(art).to_vec();
            key.push(0);
            int(place_bytes(cx, &key)?)
        }
        "aerial-art-each" => int(edge.map_or_else(|| cx.rng.randrange(-0xB, 0x9E), |e| e as i64 - 1)),
        "aerial-key-art" => int(cx.ctx.get::<KeyArt>().expect("an aerial-key-art after its key").0),
        "aerial-city" | "aerial-city-or-null" => {
            view(cx, None)?;
            let v = *cx.ctx.get::<View>().expect("the view just made");
            let none = base == "aerial-city-or-null" && (edge == Some(0) || cx.rng.random() < 0.1);
            int(if none { 0 } else { v.city })
        }
        // The claim's building: the building of an art the loaders claim, as they find it.
        "aerial-building" if cx.ctx.function == "aerial_view_claim_art" => {
            let v = *cx.ctx.get::<View>().expect("an aerial-building after its view");
            let q = cx.ctx.get::<CityQuery>().expect("the view's world").clone();
            let arts: Vec<i64> = claimed().collect();
            let named: Vec<i64> = (0..q.n).filter_map(|b| named_art(cx, &q, b)).filter(|a| arts.contains(a)).collect();
            let art = match edge {
                Some(0) => arts[0],
                Some(1) => arts[arts.len() - 1],
                _ if !named.is_empty() && cx.rng.random() < 0.7 => cx.rng.choice(&named),
                _ => cx.rng.choice(&arts),
            };
            cx.ctx.set(ClaimArt(art));
            // Or rules of more than 0x4e buildings whose 0x4f-th is the first of the art's key: its building is
            // the second palace's slot, which goes with the palace.
            let unnamed = !named.contains(&art);
            if q.n > 0 && unnamed && cx.rng.random() < 0.3 {
                let records = more_buildings(cx, &q, q.n)?;
                let mut key = art_key(art).to_vec();
                key.resize(32, 0);
                cx.st.write(records + BUILDING_SIZE * 0x4E + 0x64, &key);
                let world = cx.ctx.get_mut::<CityQuery>().expect("read above");
                world.n = 0x50;
                world.buildings_at = records;
                let q = world.clone();
                return int(building_of(cx, &v, &q, art));
            }
            int(building_of(cx, &v, &q, art))
        }
        // The building art_of is asked of: a lot's (aerial_view_draw_city's, aerial_view_plan_roads' and
        // aerial_view_draw_lot's) or the Longevity's, which the city's drawing draws on the main road's end.
        "aerial-building" if cx.ctx.function == "aerial_view_art_of" => {
            let v = *cx.ctx.get::<View>().expect("an aerial-building after its view");
            let lots = lot_buildings();
            int(match (edge, v.longevity) {
                (Some(0), _) => lots[lots.len() - 1],
                (_, Some(l)) if cx.rng.random() < 0.2 => l,
                _ => cx.rng.choice(&lots),
            })
        }
        "aerial-building" => {
            let n = cx.ctx.get::<View>().map_or(8, |v| v.buildings);
            let b = match edge.unwrap_or_else(|| cx.rng.randrange_to(5) as usize) {
                0 => 0x4E,
                // aerial_view_building_of's of an art no building has.
                1 => cx.rng.choice(&ASKED) + 0x4F,
                _ => cx.rng.randrange_to(n.max(1)),
            };
            int(b)
        }
        "aerial-art" if cx.ctx.function == "aerial_view_claim_art" => int(cx.ctx.get::<ClaimArt>().expect("an aerial-art after its building").0),
        // An art the code asks the building of: one a building took, mostly.
        "aerial-art" if cx.ctx.function == "aerial_view_building_of" => {
            let taken: Vec<i64> = cx.ctx.get::<View>().map_or(Vec::new(), |v| v.arts.iter().copied().filter(|a| ASKED.contains(a)).collect());
            int(match edge {
                Some(0) => ASKED[0],
                Some(1) => ASKED[ASKED.len() - 1],
                _ if !taken.is_empty() && cx.rng.random() < 0.6 => cx.rng.choice(&taken),
                _ => cx.rng.choice(&ASKED),
            })
        }
        // An art: one a building took, mostly, as the city's drawing asks of its landmarks.
        "aerial-art" => {
            let taken = cx.ctx.get::<View>().map_or(&[][..], |v| v.arts);
            let landmark: Vec<i64> = taken.iter().copied().filter(|a| LANDMARK_ARTS.contains(a)).collect();
            // A landmark's: a building of the world named by its key and taken by it, as the loads leave a
            // building of the city's (aerial_view_claim_art), each in turn in the edge states.
            if cx.ctx.function == "aerial_view_draw_landmark" && (edge.is_some() || cx.rng.random() < 0.5) {
                if let Some(v) = cx.ctx.get::<View>().copied() {
                    if v.buildings > 0 {
                        let art = match edge {
                            Some(e) => LANDMARK_ARTS[e % LANDMARK_ARTS.len()],
                            None => cx.rng.choice(&LANDMARK_ARTS),
                        };
                        let q = cx.ctx.get::<CityQuery>().expect("the view's world").clone();
                        let mut records = q.buildings_at;
                        let mut b = cx.rng.randrange_to(v.buildings);
                        // Or the slot of the second palace's art (0x4e), a building of its own in rules
                        // of more than 0x4e buildings.
                        if edge.is_none() && cx.rng.random() < 0.3 {
                            records = more_buildings(cx, &q, v.buildings)?;
                            b = 0x4E;
                        }
                        let mut key = ART_KEYS[art as usize].to_vec();
                        key.resize(32, 0);
                        cx.st.write(records + BUILDING_SIZE * b + 0x64, &key);
                        cx.st.write(v.at + ART_TAKEN as i64 + b, &[1]);
                        cx.st.write(v.at + ART_OF as i64 + 4 * b, &d(art));
                        return int(art);
                    }
                }
            }
            if cx.ctx.function == "aerial_view_draw_landmark" {
                let untaken: Vec<i64> = LANDMARK_ARTS.iter().copied().filter(|a| !taken.contains(a)).collect();
                return int(match edge {
                    Some(e) => LANDMARK_ARTS[e % LANDMARK_ARTS.len()],
                    // A landmark no building took (rules without it, or a city without it), which draws nothing.
                    None if !untaken.is_empty() && cx.rng.random() < 0.2 => cx.rng.choice(&untaken),
                    None if !landmark.is_empty() && cx.rng.random() < 0.7 => cx.rng.choice(&landmark),
                    None => cx.rng.choice(&LANDMARK_ARTS),
                });
            }
            int(match edge {
                Some(0) => 0,
                Some(1) => -1,
                _ if !taken.is_empty() && cx.rng.random() < 0.6 => cx.rng.choice(taken),
                _ => cx.rng.randrange(-0xB, 0x4F),
            })
        }
        "aerial-terrain" => int(edge_or_randrange(cx, edge, 4) as i64),
        "aerial-water" => int(edge_or_randrange(cx, edge, 11) as i64),
        // A lot of the plan, one whose shape's lots are of it: the roads' and the houses' drawings are
        // called on the plan's lots by their buildings' shapes, which the layouts fit in (a lot's roads
        // reach a row and a column past its lots, its houses' sure towers two), and the spill's houses
        // by the spill's own.
        "aerial-row" if cx.ctx.function == "aerial_view_draw_houses" => {
            let h = house_lot(cx);
            cx.ctx.set(h);
            int(h.row)
        }
        "aerial-column" if cx.ctx.function == "aerial_view_draw_houses" => {
            int(cx.ctx.get::<HouseLot>().expect("an aerial-column after its row").column)
        }
        "aerial-shape" if cx.ctx.function == "aerial_view_draw_houses" => {
            int(cx.ctx.get::<HouseLot>().expect("an aerial-shape after its lot").shape)
        }
        "aerial-roads" => int(cx.ctx.get::<HouseLot>().expect("an aerial-roads after its lot").roads as i64),
        "aerial-row" | "aerial-column" => {
            let (rows, columns) = (13, 17);
            let (dr, dk) = match cx.ctx.function.as_str() {
                "aerial_view_road_to" => {
                    let r = reach(cx.ctx.get::<Shape>().map_or(0, |s| s.0));
                    (r.0 + 1, r.1 + 1)
                }
                _ => (0, 0),
            };
            let mut v = if base == "aerial-row" { edge_or_randrange(cx, edge, rows - dr) } else { edge_or_randrange(cx, edge, columns - dk) } as i64;
            // The lot drawing's lots: a tower's, the main road's end or a building's now and then, the rarer
            // ones (the edge states' are of the plan's corner, of no building).
            if cx.ctx.function == "aerial_view_draw_lot" && cx.rng.random() < if edge.is_none() { 0.4 } else { 0.6 } {
                let layout = cx.ctx.get::<View>().map_or(0, |w| w.layout);
                let mut rare = Vec::new();
                for r in 0..13 {
                    for k in 0..17 {
                        let what = lot(layout, r, k);
                        if matches!(what, -10 | -9 | -4) || what >= 0 && cx.rng.random() < 0.1 {
                            rare.push((r, k));
                        }
                    }
                }
                if !rare.is_empty() {
                    let spot = cx.ctx.get::<Spot>().and_then(|s| s.row);
                    let pick = match spot {
                        Some(r) => rare.iter().copied().filter(|p| p.0 == r).next().unwrap_or(rare[0]),
                        None => cx.rng.choice(&rare),
                    };
                    v = if base == "aerial-row" { pick.0 } else { pick.1 };
                }
            }
            let spot = cx.ctx.get_or_insert_with(Spot::default);
            if base == "aerial-row" { spot.row = Some(v) } else { spot.column = Some(v) }
            int(v)
        }
        // The corner the roads' route goes to: a corner of a lot of the main road, which the nearest
        // road's search gives (aerial_view_nearest_road: the lot's own corner or the one right of it, on
        // an odd row only the even ones).
        "aerial-road-row" | "aerial-road-column" => {
            if base == "aerial-road-row" || cx.ctx.get::<RoadEnd>().is_none() {
                let v = *cx.ctx.get::<View>().expect("an aerial-road-row after its view");
                let mut ends = Vec::new();
                for r in 0..13 {
                    for k in 0..17 {
                        if matches!(lot(v.layout, r, k), -5 | -4) {
                            if r & 1 == 0 || (k - 1) & 1 == 0 {
                                ends.push((r, k + 1));
                            }
                            if r & 1 == 0 || k & 1 == 0 {
                                ends.push((r, k));
                            }
                        }
                    }
                }
                let end = if ends.is_empty() { (0, 0) } else { cx.rng.choice(&ends) };
                cx.ctx.set(RoadEnd(end));
            }
            let end = cx.ctx.get::<RoadEnd>().expect("just set").0;
            int(if base == "aerial-road-row" { end.0 } else { end.1 })
        }
        "aerial-shape" => {
            let shape = edge_or_randrange(cx, edge, 6) as i64;
            cx.ctx.set(Shape(shape));
            int(shape)
        }
        "aerial-corner-row" => int(edge.map_or_else(|| cx.rng.randrange(-1, 15), |e| [-1, 14, 0][e % 3])),
        "aerial-corner-column" => int(edge.map_or_else(|| cx.rng.randrange(-1, 19), |e| [-1, 18, 0][e % 3])),
        "aerial-chance" => {
            let sure = cx.ctx.function == "aerial_view_lot_drawn" && (edge == Some(0) || cx.rng.random() < 0.15);
            let f: f32 = if sure { 2.0 } else { cx.rng.randrange_to(0x8000) as f32 / 32768.0 };
            int(f.to_bits() as i64)
        }
        // What the drawing of a lot draws on it: a house anywhere (the houses' spills), a tower's storey on
        // its lot, a building or its empty plot on its lot (the city's drawing passes the lot's own), the
        // Longevity's on the main road's end.
        "aerial-what" => {
            let v = *cx.ctx.get::<View>().expect("an aerial-what after its view");
            let (row, column) = cx.ctx.get::<Spot>().map_or((0, 0), |s| (s.row.unwrap_or(0), s.column.unwrap_or(0)));
            let here = lot(v.layout, row, column);
            let mut choices = vec![-1];
            if here == -10 || here == -9 {
                choices.push(here);
            }
            if here >= 0 {
                choices.extend([here, here, -11]);
            }
            if here == -4 {
                choices.extend(v.longevity);
            }
            let e = edge.map(|e| e % choices.len());
            int(edge_or_choice(cx, e, &choices))
        }
        "aerial-x" | "aerial-y" => int(if cx.rng.random() < 0.85 { cx.rng.randrange_to(8) } else { cx.rng.randrange_to(1024) }),
        "aerial-out" => int(place_bytes(cx, &[0; 4])?),
        "aerial-surface" => int(drawing::value_int(cx, "drawing-surface-live", Some(3))?),
        "aerial-path" | "aerial-art-name" => {
            let text: &[u8] = cx.rng.choice(&[&b"art\\city view\\Buildings\\IMP-Ages1.pcx\0"[..], b"Art\\City View\\Miscellaneous\\ROADS-ANC.pcx\0"]);
            int(place_bytes(cx, text)?)
        }
        "aerial-scenario" => int(cx.places["scenario"]),
        _ => panic!("aerial_view: no kind {base}"),
    }
}

fn world(p: &mut Phase) -> Result<(), GenError> {
    if p.cx.ctx.get::<CityQuery>().is_none() {
        cq::make_world(p.cx, None, false)?;
    }
    Ok(())
}

pub const KINDS: &[&str] = &[
    "aerial-view", "aerial-view-surface", "aerial-view-global", "aerial-key", "aerial-key-art", "aerial-art-each", "aerial-city", "aerial-city-or-null", "aerial-building", "aerial-art",
    "aerial-terrain", "aerial-water", "aerial-row", "aerial-column", "aerial-corner-row", "aerial-corner-column",
    "aerial-chance", "aerial-what", "aerial-roads", "aerial-x", "aerial-y", "aerial-out", "aerial-surface",
    "aerial-path", "aerial-scenario", "aerial-art-name", "aerial-shape", "aerial-road-row", "aerial-road-column",
];

pub fn module() -> Module {
    let guests: Vec<&'static str> = common::distinct(&[drawing::GUEST_NAMES, &["thiscall0", "thiscall1", "window_run", "hash_key_index", "surface_width", "surface_height"]].concat());
    let guests: &'static [&'static str] = Box::leak(guests.into_boxed_slice());
    let kinds = vec![
        kind("aerial-view", 4, guests).wide(),
        kind("aerial-view-surface", 1, guests).wide(),
        kind("aerial-view-global", 1, guests).wide(),
        kind("aerial-key", 2, guests).wide(),
        KindDecl::new("aerial-key-art", 1),
        KindDecl::new("aerial-art-each", 0x50),
        kind("aerial-city", 1, guests),
        kind("aerial-city-or-null", 1, guests),
        KindDecl::new("aerial-building", 2),
        KindDecl::new("aerial-art", 21),
        KindDecl::new("aerial-terrain", 4),
        KindDecl::new("aerial-water", 11),
        KindDecl::new("aerial-row", 2),
        KindDecl::new("aerial-column", 2),
        KindDecl::new("aerial-corner-row", 3),
        KindDecl::new("aerial-corner-column", 3),
        KindDecl::new("aerial-chance", 1),
        KindDecl::new("aerial-what", 4),
        KindDecl::new("aerial-roads", 1),
        KindDecl::new("aerial-x", 1),
        KindDecl::new("aerial-y", 1),
        KindDecl::new("aerial-out", 1),
        kind("aerial-surface", 1, guests),
        KindDecl::new("aerial-path", 1),
        KindDecl::new("aerial-scenario", 1),
        KindDecl::new("aerial-art-name", 1),
        KindDecl::new("aerial-shape", 6),
        KindDecl::new("aerial-road-row", 1),
        KindDecl::new("aerial-road-column", 1),
    ];
    let mut m = common::module("aerial_view", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.hooks = vec![Hook {
        slot: "city_world",
        when: |_, bases| bases.iter().any(|b| matches!(*b, "aerial-view" | "aerial-view-surface" | "aerial-view-global" | "aerial-key" | "aerial-city" | "aerial-city-or-null")),
        run: world,
    }];
    m.init = Some(read_lots);
    m.reached_args = reached_args();
    m
}

/// The jgl object at the view's destructors, which run at the process's exit (atexit's): a quit releases
/// it before (engine_release_jgl, 0x006343fa, 0x0063440b), as the games' sessions do, but a fatal error
/// exits with it loaded (error_message's exit, 0x005cdc43; arena_alloc's out of memory, 0x005f7b1b).
const EXIT_JGL: &str = "an exit on a fatal error with jgl loaded (error_message's exit at 0x005cdc43, arena_alloc's at 0x005f7b1b), which runs the atexit destructors before any release of jgl";

fn reached_args() -> Vec<ReachedArg> {
    vec![
        ReachedArg { function: "aerial_view_destruct", input: "g:jgl", test: |v| v != 0, why: EXIT_JGL },
        ReachedArg { function: "aerial_view_static_destruct", input: "g:jgl", test: |v| v != 0, why: EXIT_JGL },
        ReachedArg {
            function: "aerial_view_open",
            input: "s0",
            test: |v| v == 0,
            why: "the culture advisor's command (culture_advisor_command, 0x004f93e0) passes the city its row's id looks up (0x004f941b..0x004f9446), none for an id that is no city's, unchecked (0x004f945f); the open returns for none",
        },
    ]
}
