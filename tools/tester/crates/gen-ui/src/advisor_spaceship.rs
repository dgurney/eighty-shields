//! The spaceship screen (civ3/ui/advisor_spaceship.cpp).
//!
//! - spaceship-screen: the screen of a city-world: its vtable's slots; its hot spots' surface (drawing's
//!   8-bit one), whose pixels hold what the art's load and its paint's fills put there: a part's index, 0xfc
//!   to 0xfe for its buttons, 0xff for none; its surface's font; the parts built, their buildings (spaceship
//!   parts of the world's records), the city and queue's place building each, their progress and fades, as
//!   its fill and its mouse leave them; and what its popup needs of the world: the players' parts and spies;
//! - spaceship-part: the same screen's surface, which its second vtable's methods are called on;
//! - spaceship-network: the network object, whose count of connections (0x2060) decides that a message goes
//!   out.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_checks::invariants;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::Module;
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::drawing;
use civ3_gen::harness::SLOT_POPUP_CHOICES;
use civ3_gen_stubs::consts::{POPUP_CHOICES_AT, POPUP_CHOICES_LIST, POPUP_FORM};
use civ3_gen_stubs::guest::{g, rl, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_cities::city_turn::{citizens, ctzn_records, CITY_CITIZENS, CTZNS};
use civ3_gen_units::city_queries::{CityQuery, PLAYERS};
use civ3_gen_units::unit_queries as uq;
use civ3_gen_units::{ljust, place as place_bytes, place_sparse};
use civ3_gen_world::cx::Cx;

use crate::city_screen::small_numbers;
use crate::ui::popup_form;

// Up to the byte at 0xe57.
const FORM_SIZE: usize = 0xE60;
const SURFACE: usize = 0x274;
const HOT_SPOTS: usize = 0x574;
const REGIONS: usize = 0x328;
const FONT: usize = 0x82C;
const BOLD_FONT: usize = 0x830;
const TICK: usize = 0xD04;
const STARTED: usize = 0xD08;
const STATE: usize = 0xD30;
const COLOR: usize = 0xD80;
const HOVER: usize = 0xDAC;
const BUILT: usize = 0xDB0;
const BUILDING: usize = 0xDB4;
const CITY: usize = 0xDDC;
const SLOT: usize = 0xE04;
const PROGRESS: usize = 0xE2C;
const LOCKED: usize = 0xE57;

const BUILDING_SIZE: i64 = 0x110;
const BUILDING_TECH: i64 = 0xDC;
const POPUP_TITLE: i64 = 0x5C8;
const CITY_ORDER: i64 = 0x4C;
const CITY_NAME: i64 = 0x1E0;
const CITY_QUEUE_COUNT: i64 = 0x1F8;
const PLAYER_PARTS: i64 = 0x15FC;
const PLAYER_SPY: i64 = 0xD70;
const SURFACE_PIXELS: i64 = 0x20;
const SURFACE_FORMAT: i64 = 0x18;
const LIST_LAST: i64 = 0x10;

/// The popup's script (slot 0x170) for SSVIEW_SWITCH_PROD: the four answers the click's switch (0x005a5121)
/// has, as popup_show's stub answers from what a popup's list was given.
fn callbacks() -> Vec<(String, Guest)> {
    let lines = [
        format!("lea eax, [ecx+{POPUP_CHOICES_AT:#x}]"),
        format!("mov dword ptr [{POPUP_CHOICES_LIST:#x}], eax"),
        format!("mov dword ptr [{SLOT_POPUP_CHOICES:#x}], 4"),
        format!("mov dword ptr [{:#x}], 0", SLOT_POPUP_CHOICES + 4),
        format!("mov dword ptr [{:#x}], 1", SLOT_POPUP_CHOICES + 8),
        format!("mov dword ptr [{:#x}], 2", SLOT_POPUP_CHOICES + 12),
        format!("mov dword ptr [{:#x}], 3", SLOT_POPUP_CHOICES + 16),
        "ret 24".to_owned(),
    ];
    let lines: Vec<&str> = lines.iter().map(String::as_str).collect();
    vec![("spaceship_question".to_owned(), g(6, rl(&lines)).this())]
}

fn q(cx: &Cx) -> CityQuery {
    cx.ctx.get::<CityQuery>().expect("the spaceship's kinds need a city-world").clone()
}

fn font(cx: &mut Cx) -> R<i64> {
    let at = place(cx, 0x14)?;
    let height = cx.rng.randrange(6, 43);
    cx.st.write(at + 0x10, &d(height));
    Ok(at)
}

/// What its methods read of the world: the cities' names, orders and queues, the players' parts and spies,
/// the rules' parts needed.
fn world(cx: &mut Cx) -> R<()> {
    let w = q(cx);
    small_numbers(cx, &w);
    // Names that start with the label the row's prefix test reads (0x710) in some, as "SS " does the game's.
    for b in 0..w.n {
        if cx.rng.random() < 0.3 {
            cx.st.write(w.buildings_at + 0x110 * b + 0x44, &ljust(format!("L1c4:Part {b}").as_bytes(), 32));
        }
    }
    // The kinds of part: what the RULE reader's clamp allows (0 to 100, biq_rules_read, game_rules.cpp), no
    // array where it is 0.
    let parts = cx.rng.choice(&[0, 1, 4, 10, 10, 10, 10, 100]);
    cx.st.write(cx.places["scenario_spaceship_part_count"], &d(parts));
    // The parts needed of each: the same reader takes these dwords from the file with no check (limits.toml).
    let needs: Vec<i64> = (0..parts).map(|_| cx.rng.choice(&[1, 1, 1, 0, 2, 5, 100, -1, 0x7FFFFFFF, -0x80000000])).collect();
    let at = if parts == 0 { 0 } else { place_bytes(cx, &words(&needs))? };
    cx.st.write(cx.places["scenario_spaceship_parts"], &d(at));
    // The CTZN records, of whose citizens a city's turns to build go.
    let records = ctzn_records(cx.rng);
    let at = place_sparse(cx, &records)?;
    uq::scenario_array(cx, "citizens", at, CTZNS);
    cx.st.write(cx.places["scenario_unit_type_count"], &d(w.types));
    for (k, city) in w.cities.clone().iter().enumerate() {
        cx.st.write(*city + CITY_NAME, format!("City{k}\0").as_bytes());
        // Its slot of the AI's choice of production, which losing the part's order calls.
        let vtable = table(cx, &[(0x58, "thiscall1")])?;
        cx.st.write(*city, &d(vtable));
        // What its turns to build reads: its yields, shields and citizens, as the city screen's world has them.
        for y in 0..12 {
            let v = cx.rng.choice(&[0, 1, 2, 3, 5, 9]);
            cx.st.write(*city + 0x244 + 4 * y, &d(v));
        }
        let v = cx.rng.choice(&[0, 10, 95, 300]);
        cx.st.write(*city + 0x44, &d(v));
        let v = cx.rng.choice(&[0, 0, 0, 10, 24, 48]);
        cx.st.write(*city + 0x3B8, &d(v));
        let list = citizens(cx, 6, *city)?;
        cx.st.write(*city + CITY_CITIZENS, &list);
        let building = cx.rng.randrange_to(w.n);
        let order = cx.rng.choice(&[0, 1, 1, 2]);
        cx.st.write(*city + CITY_ORDER, &words(&[if order == 1 { building } else { 0 }, order]));
        let queue = cx.rng.randrange_to(4);
        cx.st.write(*city + CITY_QUEUE_COUNT, &d(queue));
    }
    if let Some(last) = w.listed.last() {
        cx.st.write(cx.places["city_list"] + LIST_LAST, &d(*last));
    }
    let players = cx.places["players"];
    for p in 0..PLAYERS {
        // What it holds of each: finished parts add 1 with no cap (city_production.cpp), and a saved game's
        // record gives any 16 bits (player.cpp's copy; limits.toml).
        let mut counts = Vec::new();
        for _ in 0..parts {
            let held = cx.rng.choice(&[0i16, 0, 1, 1, 2, 7, -1, i16::MAX, i16::MIN]);
            counts.extend_from_slice(&held.to_le_bytes());
        }
        let field = players + invariants::PLAYER_SIZE * p + PLAYER_PARTS;
        let at = if parts == 0 {
            reached_bytes(cx, field, "player_allocate_arrays skips the array where the scenario has no kinds of part (0x00567a17), leaving the null its constructor set (0x00558e03)", 4);
            0
        } else {
            place_bytes(cx, &counts)?
        };
        cx.st.write(field, &d(at));
        for other in 0..PLAYERS {
            cx.st.write(players + invariants::PLAYER_SIZE * p + PLAYER_SPY + other, &[cx.rng.randrange_to(2) as u8]);
        }
    }
    // The network object, which the click's message reads for its head (0x0046f640, 0x0046f650) and for
    // whether it goes out.
    let network = cx.places["mp_object"];
    let (turn, sent, connections) = (cx.rng.randrange_to(3), cx.rng.randrange_to(100), cx.rng.randrange_to(5));
    cx.st.write(network + 0x20, &d(turn));
    cx.st.write(network + 0x2054, &d(sent));
    cx.st.write(network + 0x2060, &d(connections));
    popup_form(cx)?;
    // No title yet (popup.h, 0x5c8), which its setter frees; and the script of the question a click asks,
    // which adds its four answers.
    let form = word(cx, POPUP_FORM);
    cx.st.write(form + POPUP_TITLE, &d(0));
    write_table(cx, form, &[(0x170, "spaceship_question"), (0x184, "thiscall0")])?;
    // The Civilopedia's entries, as many as civilopedia_link's stub answers: their names at 4.
    let mut entry = vec![0u8; 0x10];
    entry[4..9].copy_from_slice(b"Page\0");
    let entry = place_bytes(cx, &entry)?;
    let table_at = place_bytes(cx, &words(&vec![entry; 0x1000]))?;
    cx.st.write(cx.places["civilopedia"] + 0x9178, &d(table_at));
    Ok(())
}

fn screen(cx: &mut Cx) -> R<i64> {
    world(cx)?;
    let w = q(cx);
    let mut data = Sparse::new(FORM_SIZE);
    data.put(0, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0"), (0x128, "thiscall0"), (0xD4, "thiscall1")])?));
    // The hot spots: drawing's surface, of 8 bits a pixel, kept in the form, of what the fills leave.
    let surface = drawing::value_int(cx, "drawing-surface-pixels", Some(2))?;
    // Drawing's world made its own jgl the global: the screen asks this one only for its pixels' format.
    let jgl_object = place(cx, 0x40)?;
    write_table(cx, jgl_object, &[(0xB4, "jgl_is_rgb565")])?;
    cx.st.write(cx.places["jgl"], &d(jgl_object));
    let jgl = word(cx, surface + 4);
    let format = word(cx, jgl + SURFACE_FORMAT);
    cx.st.write(format, &d(8));
    let pixels = word(cx, jgl + SURFACE_PIXELS);
    let spots: Vec<u8> = (0..0x100).map(|_| cx.rng.choice(&[0u8, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0, 1, 2, 3, 5, 9, 10, 0xFC, 0xFD, 0xFE, 0xFF, 0xFF])).collect();
    cx.st.write(pixels, &spots);
    let bytes = read(cx, surface, 0x2B8);
    data.put(HOT_SPOTS, &bytes);
    // The mouse's regions, of which none yet.
    data.put(REGIONS + 0x58, &d(0));
    let f = font(cx)?;
    data.put(FONT, &d(f));
    let bold = font(cx)?;
    data.put(BOLD_FONT, &d(bold));
    // The draw's font (0x5c), which it sets.
    data.put(SURFACE + 0x5C, &d(f));
    let tick = cx.rng.randrange(20, 2000);
    data.put(TICK, &d(tick));
    let hover = cx.rng.choice(&[-1, 0, 3, 9, 0xFC, 0xFD, 0xFE]);
    data.put(HOVER, &d(hover));
    let some = cx.rng.randrange_to(0x400);
    let built = cx.rng.choice(&[0, 0, 0x3FF, some, some]);
    data.put(BUILT, &d(built));
    data.put(LOCKED, &[u8::from(cx.rng.random() < 0.2)]);
    // Each of the ten: its building, of the world's, and what its fill (0x005a3d0c) and mouse leave.
    let cities = w.listed.clone();
    for k in 0..10 {
        data.put(BUILDING + 4 * k, &d(cx.rng.randrange_to(w.n)));
        let done = built >> k & 1 != 0;
        let building = !done && !cities.is_empty() && cx.rng.random() < 0.5;
        data.put(CITY + 4 * k, &d(if building { cx.rng.choice(&cities) } else { -1 }));
        data.put(SLOT + 4 * k, &d(if building { cx.rng.choice(&[0, 0, 1, 3]) } else { 0 }));
        let share: f32 = if done { 1.0 } else if building { cx.rng.randrange_to(33) as f32 / 16.0 } else { 0.0 };
        data.put(PROGRESS + 4 * k, &share.to_le_bytes());
        let state = cx.rng.choice(&[0, 0, 1, -1]);
        data.put(STATE + 4 * k, &d(state));
        data.put(STARTED + 4 * k, &d(tick - cx.rng.choice(&[0, 1, 4, 8, 9, 16, 17])));
        data.put(COLOR + 4 * k, &d(0x80000000));
    }
    // The two sets of colours, which the art's load reads from the palette of the picture.
    let colors = cx.places["spaceship_colors"];
    for k in 0..6 {
        let v = cx.rng.randrange_to(256);
        cx.st.write(colors + 4 * k, &d(v));
    }
    // The buildings' techs, of the record's or none.
    let buildings = cx.places["scenario_buildings"];
    let at = word(cx, buildings);
    let techs = word(cx, cx.places["scenario_tech_count"]);
    for b in 0..w.n {
        let tech = if cx.rng.random() < 0.7 { -1 } else { cx.rng.randrange_to(techs) };
        cx.st.write(at + BUILDING_SIZE * b + BUILDING_TECH, &d(tech));
    }
    place_sparse(cx, &data)
}

fn value(cx: &mut Cx, base: &str, _edge: Option<usize>) -> R<Val> {
    match base {
        "spaceship-screen" => int(screen(cx)?),
        "spaceship-part" => int(screen(cx)? + SURFACE as i64),
        "spaceship-network" => {
            let at = cx.places["mp_object"];
            let connections = cx.rng.randrange_to(5);
            cx.st.write(at + 0x2060, &d(connections));
            cx.st.write(at + 0x20, &d(cx.rng.randrange_to(3)));
            int(at)
        }
        _ => panic!("advisor_spaceship: no kind {base}"),
    }
}

pub fn module() -> Module {
    let mut names: Vec<&'static str> = vec!["thiscall0", "thiscall1", "thiscall3", "popup_text", "spaceship_question", "jgl_is_rgb565", "hash_key_index"];
    names.extend_from_slice(drawing::GUEST_NAMES);
    let names = distinct(&names);
    let kinds = vec![
        kind("spaceship-screen", 1, &names).wide(),
        kind("spaceship-part", 1, &names).wide(),
        kind("spaceship-network", 1, &[]),
    ];
    let mut m = common::module("advisor_spaceship", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.advisor_spaceship", callbacks: callbacks(), ..Contribution::default() });
    m
}
