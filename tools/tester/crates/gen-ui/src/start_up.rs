//! The scenario's start-up and the screens' (civ3/game/start_up.cpp, civ3/ui/screens_start_up.cpp).
//!
//! The start-up runs once, as the game starts: the scenario's run (0x004c9170), which WinMain calls
//! once (0x0056c4fe), is its only caller, and each screen's start-up has the start-up as its only
//! caller. So each kind is a global object as its static constructor leaves it, with what the
//! stubbed calls before it would have made (a window's surface, a field's text), at the global's
//! own place, which the original passes:
//!
//! - start-scenario: the scenario, its flavours' object and the lists by id as their static
//!   constructors leave them (0x0052ce40, 0x00537c00 and the others): seven default flavours, and
//!   lists without slots, none free, none in use;
//! - start-tile-units: the tiles' units as the start-up has just made them: 100 slots of the heap,
//!   none free, none in use;
//! - start-main-screen: the main screen, its vtable's open (0x4), its child form's, whose surface's jgl
//!   surface its making gives it, with the colour key a form is cleared with; start-animator: the main
//!   screen's animator;
//! - start-advisors: the advisors' form, its six screens with their slot 0x184 and two empty places, as
//!   its constructor makes them (0x0049ddf0);
//! - start-palace-view, start-demographics, start-advisor-words: the palace's view, the
//!   demographics screen and what the advisors say, which their start-ups only write;
//! - start-aerial-view: the aerial view, whose release deletes the second halves of its two arrays
//!   of 0x9e sprites, which its constructor (0x00406e20) leaves as the static storage has them,
//!   empty;
//! - start-city-form: the city screen, its vtable's close (0x8), its units' scroll bar's, no city
//!   (0x00416691) and no background's path kept (0x00416757), its background's sprite as
//!   constructed; the background's picture that pcx_read's stub gives, of a size that the art has or
//!   none where the read fails;
//! - start-diplomacy-form: the diplomacy screen without its tables (0x0050460f) and its boxes' map as
//!   its constructor makes it, its chat field as its making leaves it (a text of 10 characters, the
//!   field's redraw and focus);
//! - start-renderer, start-map: the map's renderer and the scenario's map, which the start-up passes.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Placed;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;

// The lists by id (id_list.h): their slots, free list, free count, last, capacity and, for the
// tiles' units, the id a lookup outside them gives.
const LISTS: [&str; 8] = [
    "unit_list",
    "tile_units",
    "city_list",
    "colony_list",
    "airbase_list",
    "radar_tower_list",
    "outpost_list",
    "victory_location_list",
];
const SCENARIO_FLAVORS: i64 = 0x3E2C;
// The flavours' object (biq/flavor.h): its vector at 0xc, and a flavour's version, relations' count
// and relations' vector; the reset's seven, each with a relation to every one.
const FLAVORS_VECTOR: usize = 0xC;
const FLAVOR_SIZE: usize = 0x118;
const FLAVOR_RELATION_COUNT: usize = 0x104;
const FLAVOR_RELATIONS: usize = 0x108;
const DEFAULT_FLAVORS: usize = 7;

const MAIN_CHILD: i64 = 0x4ED8;
const MAIN_CHILD_JGL: i64 = MAIN_CHILD + 0x278;

const ADVISOR_SCREENS: i64 = 0x574;

const AERIAL_SPRITES: [i64; 2] = [0x1278, 0x14F0];
const AERIAL_HALF: i64 = 0x4F;
const AERIAL_COUNT: i64 = 0x9E;

const CITY_PATHS: i64 = 0x574;
const PATH_SIZE: i64 = 0x104;
const CITY_CITY: i64 = 0x19EC;
const CITY_BACKGROUND: i64 = 0x5764;
const SPRITE_SIZE: usize = 0x2C;
const CITY_UNITS_BAR: i64 = 0x68BC;

const DIPLOMACY_TABLES: i64 = 0x13C4;
const DIPLOMACY_BOXES: i64 = 0x13E0;
const DIPLOMACY_CHAT: i64 = 0x2070;
const FIELD_TEXT: i64 = 0x1934;
const FIELD_LENGTH: i64 = 0x193C;
// The text field's limit as its making leaves it (text_field_create's set_limit, 10).
const FIELD_MADE_LIMIT: i64 = 10;

fn global(cx: &Cx, name: &str) -> i64 {
    cx.places[name]
}

/// A list by id as its static constructor leaves it: its vtable, no slots, none free, none in use, no
/// capacity (and the tiles' units' no_unit 0, 0x00537cff).
fn constructed_list(cx: &mut Cx, name: &str) {
    let at = global(cx, name);
    let mut fields = vec![0, -1, 0, -1, 0];
    if name == "tile_units" {
        fields.push(0);
    }
    cx.st.write(at + 4, &words(&fields));
    // The real games' walks of the lists all come after the start-up, which gives them their slots,
    // their capacity of 100 and the tiles' units' no_unit of -1.
    reached_bytes(cx, at + 4, Placed("list-before-start-up"), 4);
    reached_bytes(cx, at + 0x14, Placed("list-before-start-up"), 4);
    if name == "tile_units" {
        reached_bytes(cx, at + 0x18, Placed("list-before-start-up"), 4);
    }
}

fn scenario(cx: &mut Cx) -> R<i64> {
    for name in LISTS {
        constructed_list(cx, name);
    }
    // The flavours' object as its static constructor leaves it (flavors_construct, 0x0052ce40,
    // whose reset runs before the labels are loaded, so names none): version 1 and seven flavours,
    // each of version 1 and seven relations, 100 to itself and 50 to the others. The start-up's
    // reset makes them so again.
    let mut list = vec![0u8; DEFAULT_FLAVORS * FLAVOR_SIZE];
    for i in 0..DEFAULT_FLAVORS {
        let relations: Vec<i64> = (0..DEFAULT_FLAVORS).map(|j| if i == j { 100 } else { 50 }).collect();
        let first = place_bytes(cx, &words(&relations))?;
        let end = first + 4 * DEFAULT_FLAVORS as i64;
        let at = i * FLAVOR_SIZE;
        list[at..at + 4].copy_from_slice(&d(1));
        list[at + FLAVOR_RELATION_COUNT..at + FLAVOR_RELATION_COUNT + 4].copy_from_slice(&d(DEFAULT_FLAVORS as i64));
        list[at + FLAVOR_RELATIONS + 4..at + FLAVOR_SIZE].copy_from_slice(&words(&[first, end, end]));
    }
    let first = place_bytes(cx, &list)?;
    let end = first + list.len() as i64;
    let mut object = words(&[global(cx, "flavors_vtable"), 1, DEFAULT_FLAVORS as i64, 0, first, end, end]);
    object[FLAVORS_VECTOR] = 0;
    let flavors = place_bytes(cx, &object)?;
    let at = global(cx, "scenario");
    cx.st.write(at + SCENARIO_FLAVORS, &d(flavors));
    Ok(at)
}

fn tile_units(cx: &mut Cx) -> R<i64> {
    // The slots the start-up has just allocated (0x004c8f16), which the reset writes whole.
    let slots = place(cx, 800)?;
    let at = global(cx, "tile_units");
    cx.st.write(at + 4, &words(&[slots, -1, 0, -1, 100, -1]));
    Ok(at)
}

fn main_screen(cx: &mut Cx) -> R<i64> {
    let at = global(cx, "main_screen");
    write_table(cx, at, &[(0x4, "thiscall1")])?;
    write_table(cx, at + MAIN_CHILD, &[(0x4, "thiscall1")])?;
    // The child's surface's jgl surface, which its making gives it (window_create's surface_init).
    let vtable = table(cx, &[(0xC0, "surface_color_key")])?;
    let jgl = place_bytes(cx, &d(vtable))?;
    cx.st.write(at + MAIN_CHILD_JGL, &d(jgl));
    Ok(at)
}

fn advisors(cx: &mut Cx) -> R<i64> {
    let at = global(cx, "advisors");
    let vtable = table(cx, &[(0x184, "thiscall0")])?;
    let mut screens = Vec::new();
    for _ in 0..6 {
        screens.push(place_bytes(cx, &d(vtable))?);
    }
    screens.extend([0, 0]);
    cx.st.write(at + ADVISOR_SCREENS, &words(&screens));
    Ok(at)
}

fn aerial_view(cx: &mut Cx) -> R<i64> {
    let at = global(cx, "aerial_view");
    for array in AERIAL_SPRITES {
        let rest = (AERIAL_COUNT - AERIAL_HALF) as usize;
        cx.st.write(at + array + 4 * AERIAL_HALF, &vec![0u8; 4 * rest]);
    }
    Ok(at)
}

fn city_form(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = global(cx, "city_form");
    write_table(cx, at, &[(0x8, "thiscall0")])?;
    write_table(cx, at + CITY_UNITS_BAR, &[(0x8, "thiscall0")])?;
    cx.st.write(at + CITY_PATHS + PATH_SIZE, &[0]);
    cx.st.write(at + CITY_CITY, &d(0));
    // The background's sprite as the screen's constructor makes it (0x005f7e50): zero but its
    // vtable, which nothing here reads.
    cx.st.write(at + CITY_BACKGROUND + 4, &[0u8; SPRITE_SIZE - 4]);
    // The picture that pcx_read's stub reads: the background's, whose size the screen's art has
    // (City Screen\background.pcx is 1024 by 768); the edge state's read fails, as one does without
    // the room for its jgl surface.
    let image = table(cx, &[(0xD8, "surface_width"), (0xDC, "surface_height")])?;
    let image = place_bytes(cx, &d(image))?;
    cx.st.write(HOF_IMAGE, &d(image));
    cx.ctx.pcx_reads_hold = edge != Some(0) && cx.rng.random() < 0.8;
    Ok(at)
}

fn diplomacy_form(cx: &mut Cx) -> R<i64> {
    let at = global(cx, "diplomacy_form");
    cx.st.write(at + DIPLOMACY_TABLES, &words(&[0, 0]));
    // The boxes' map as table_construct leaves it: no entries.
    cx.st.write(at + DIPLOMACY_BOXES + 0x50, &d(0));
    let chat = at + DIPLOMACY_CHAT;
    write_table(cx, chat, &[(0xF0, "thiscall1"), (0x124, "thiscall0")])?;
    let text = place_bytes(cx, &vec![0u8; FIELD_MADE_LIMIT as usize + 1])?;
    cx.st.write(chat + FIELD_TEXT, &d(text));
    cx.st.write(chat + FIELD_LENGTH, &d(FIELD_MADE_LIMIT));
    Ok(at)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "start-scenario" => int(scenario(cx)?),
        "start-tile-units" => int(tile_units(cx)?),
        "start-main-screen" => int(main_screen(cx)?),
        "start-animator" => int(global(cx, "animator")),
        "start-advisors" => int(advisors(cx)?),
        "start-palace-view" => int(global(cx, "palace_view")),
        "start-demographics" => int(global(cx, "demographics")),
        "start-advisor-words" => int(global(cx, "advisor_words")),
        "start-aerial-view" => int(aerial_view(cx)?),
        "start-city-form" => int(city_form(cx, edge)?),
        "start-diplomacy-form" => int(diplomacy_form(cx)?),
        "start-renderer" => int(global(cx, "map_renderer")),
        "start-map" => int(global(cx, "map")),
        _ => panic!("start_up: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("start-scenario", 1),
        KindDecl::new("start-tile-units", 1),
        kind("start-main-screen", 1, &["thiscall1"]),
        KindDecl::new("start-animator", 1),
        kind("start-advisors", 1, &["thiscall0"]),
        KindDecl::new("start-palace-view", 1),
        KindDecl::new("start-demographics", 1),
        KindDecl::new("start-advisor-words", 1),
        KindDecl::new("start-aerial-view", 1),
        kind("start-city-form", 2, &["thiscall0"]),
        // Wide: the heap holds its tables of 0x1800 and 0x18000 bytes.
        kind("start-diplomacy-form", 1, &["thiscall0", "thiscall1"]).wide(),
        KindDecl::new("start-renderer", 1),
        KindDecl::new("start-map", 1),
    ];
    common::module("start_up", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
