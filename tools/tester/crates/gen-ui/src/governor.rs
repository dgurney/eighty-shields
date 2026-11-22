//! The governor's dialog (civ3/ui/governor.cpp) and the popup of the GameSpy connect
//! (civ3/ui/gamespy_connecting.cpp).
//!
//! - governor-dialog: the dialog, the global `governor` (its only instance: every caller of its
//!   methods passes it, and its pickers' methods write to it), over a city-world (city_queries)
//!   whose city is the dialog's and whose owner is the person on the screen (the city screen and
//!   the main screen's city menu open it on one of theirs): its vtable's slots callbacks, its
//!   surface one of drawing's with its font, its check box (a virtual base whose vbtable gives
//!   its form and its list part, whose `selected` is its mark), its texts (labels.txt's
//!   #GOVERNOR_WIN), the tab shown and under the pointer, the buttons' sprites as the pointer
//!   leaves them, its 44 pickers (drop lists, as it gives them no parent: their field's and drop
//!   list's vtables callbacks, the drop list's form's parent a callback object, the list's
//!   choices none before the first set-up adds them, else theirs; the choice and the id as the
//!   set-up and a choice leave them), the settings as the city's or as the pickers changed them,
//!   the picker open, and the rectangles of the tabs and buttons as the set-up and the drawing
//!   leave them, or none before the first draw (the global's zeros). The world's cities each have
//!   a vtable whose slot 0x38 is a callback, and their tiles a landmass of the world's few.
//! - governor-dialog-surface: the same at its surface (0x274).
//! - governor-dialog-picking: the same with a picker open, as its callers call the picker's close
//!   only where one is (governor_on_left, governor_picker_open).
//! - governor-static: the same at the global, for its static destructor, which takes no argument.
//! - governor-dialog-memory, governor-picker-memory: the global, or one of its pickers, before
//!   their constructors: the static constructor's (its only caller, 0x0053aad5) and the array
//!   iterator's that the dialog's constructor calls.
//! - governor-picker: one of that dialog's pickers.
//! - governor-x, governor-y: a place on the dialog: mostly in or at the edges of a tab's name or
//!   a button.
//! - governor-key: RETURN, ESC or another key.
//! - governor-city, governor-player: the city and player governor_apply is given: the dialog's
//!   city and its owner (the dialog's OK), or a network message's, which may name a city of
//!   another player or one gone since (0x0046fe6e passes the message's): a city's id, as each
//!   writer of governor_city, which a client sends, sets one (city_form_button, city_form_key_down,
//!   main_screen_open_right_click_menu).
//! - governor-general, governor-production: the settings it is given: the dialog's arrays, or a
//!   message's copy of them of the same ranges.
//! - gamespy-connecting: the popup, the global `gamespy_connecting`: its vtable's slots callbacks,
//!   its surface one of drawing's, the timeGetTime of its set-up and the seconds counted since,
//!   and the GameSpy peer, none or the dropped SDK's handle (civ3/libs/gamespy.cpp).
//!   Its cancel button's vtable's slots that the set-up calls are callbacks too.
//! - gamespy-connecting-surface: the same at its surface; gamespy-connecting-key: ESC or another.
//! - gamespy-connecting-static: the popup at the global, for the functions that take no pointer
//!   to it (its static destructor, the connect's callback).
//! - gamespy-connecting-memory: the global before its constructor, which only its static
//!   constructor calls (0x0053a135).
//! - gamespy-nick: the player's nick that the lobby gives the run (0x0047f08d), which the run only
//!   passes to peerConnect.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::state::Sparse;
use civ3_gen_controls::ui_parts::{begin, font_with};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::drawing;
use civ3_gen_files::hall_of_fame::free_stream;
use civ3_gen_files::saves::set_file;
use civ3_gen_stubs::files_stubs::{ATTR_NORMAL, FS_FAIL};
use civ3_gen_units::city_queries::{self as cq, CityQuery};
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;

const SURFACE: usize = 0x274;
const SURFACE_SIZE: usize = 0x2B8;
const DIALOG_SIZE: usize = 0x943D8;
const DEFAULTS_BOX: usize = 0x574;
// The check box's virtual bases from its start: its form and its list part (check_box_vbtable).
const BOX_FORM: i64 = 0x20;
const BOX_PART: i64 = 0x598;
const PART_SELECTED: usize = 0xF0;
const CITY: usize = 0xC34;
const HOVER_TAB: usize = 0xC38;
const HOVER_TAB_SHOWN: usize = 0xC3C;
const HOVER_BUTTON: usize = 0xC40;
const OK_SPRITE: usize = 0xC44;
const CLOSE_SPRITE: usize = 0xC48;
const TEXTS: usize = 0xC4C;
const TEXT_SIZE: usize = 0x104;
const TAB: usize = 0x31E0;
const GENERAL_PICKERS: usize = 0x31E4;
const PRODUCTION_PICKERS: usize = 0x31464;
const PICKER_SIZE: usize = 0x34C0;
const GENERAL: usize = 0x942E4;
const PRODUCTION: usize = 0x9431C;
const OPEN_PICKER: usize = 0x94394;
const GENERAL_TAB_RECT: usize = 0x94398;
const PRODUCTION_TAB_RECT: usize = 0x943A8;
const OK_RECT: usize = 0x943B8;
const CLOSE_RECT: usize = 0x943C8;
// The picker's parts (civ3/include/civ3/ui/picker.h), the drop list's from its vbptr.
const PICKER_FLAGS: usize = 0x5;
const PICKER_CHOSEN: usize = 0x1C;
const PICKER_FIELD: usize = 0x215C;
const DROP_VBPTR: i64 = 0x2DBC;
const DROP_FORM: i64 = DROP_VBPTR + 0x64;
const DROP_PART: i64 = DROP_VBPTR + 0x5DC;
const DROP_ROWS_COUNT: i64 = DROP_PART + 0xC0 + 0x10;
const WINDOW_PARENT: i64 = 0x130;
const PICKER_ID: usize = 0x34BC;
const CITY_VTABLE: i64 = 0;
const CITY_GOVERNOR: i64 = 0x34;
const CITY_BUILD_NEVER: i64 = 0x38;
const CITY_BUILD_OFTEN: i64 = 0x3C;
const TILE_LANDMASS: i64 = 0x1E;
// The popup of the GameSpy connect.
const POPUP_SIZE: usize = 0xCEC;
const CANCEL_BUTTON: usize = 0x574;
const CANCEL_SPRITES: usize = 0xC48;
const STARTED: usize = 0xCDC;
const SECONDS: usize = 0xCE0;
// Whether it connected and whether the connect's callback came (0xce5).
const CONNECTED: usize = 0xCE4;

// The text files' key indexes (text_indexes, four of 0x124 bytes) and their counts.
const TEXT_INDEXES: i64 = 4;
const TEXT_INDEX_SIZE: i64 = 0x124;
const TEXT_INDEX_COUNT: i64 = 0x108;

/// The name of Labels.txt in the stdio world.
const LABELS_NAME: &[u8] = b"L.txt";

/// labels.txt's #GOVERNOR_WIN, the install's.
const TEXT_LINES: [&[u8]; 37] = [
    b"City Governor", b"General", b"Production", b"Manage citizen moods", b"Emphasize Food", b"Emphasize Production",
    b"Emphasize Commerce", b"Manage Production", b"Never build Wonders", b"Never build Small Wonders",
    b"Produce Offensive Ground Units", b"Produce Defensive Ground Units", b"Produce Artillery", b"Produce Settlers",
    b"Produce Workers", b"Produce Naval Units", b"Produce Air Units", b"Produce Growth", b"Produce Production",
    b"Produce Happiness", b"Produce Science", b"Produce Wealth", b"Produce Trade", b"Produce Exploration",
    b"Produce Culture", b"Never", b"Sometimes", b"Often", b"This City", b"All Cities", b"Continental Cities",
    b"This City", b"All Cities", b"Continental Cities", b"in", b"No", b"Yes",
];

/// What the dialog's kinds tell the kinds after them.
struct Dialog {
    at: i64,
    city: i64,
    owner: i64,
    /// The ids of the world's cities that the list holds, and their owners.
    cities: Vec<(i64, i64)>,
    rects: [[i64; 4]; 4],
}

/// The choices of a picker of the dialog: its column's (No and Yes, the builds' three, the cities').
fn choices(general: bool, column: usize) -> i64 {
    if general && column == 0 { 2 } else { 3 }
}

/// A setting of a picker of the dialog: of its choices.
fn setting(cx: &mut Cx, general: bool, column: usize) -> i64 {
    cx.rng.randrange_to(choices(general, column))
}

/// The dialog's 44 pickers, of shared vtables: their ids and choices as the set-up leaves them (or as
/// the constructor does before the first, where `made` is not), each with its choice shown.
fn pickers(cx: &mut Cx, data: &mut Sparse, made: bool, values: &[i64; 44]) -> R<()> {
    let field = table(cx, &[(4, "thiscall1"), (8, "thiscall0")])?;
    let form = table(cx, &[(4, "thiscall1"), (8, "thiscall0")])?;
    let vbtable = place_bytes(cx, &words(&[-4, DROP_FORM - DROP_VBPTR, DROP_PART - DROP_VBPTR]))?;
    let parent = place(cx, 0x274)?;
    write_table(cx, parent, &[(0x130, "thiscall1")])?;
    let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
    let jgl_surface = if cx.rng.random() < 0.8 { word(cx, surface + 4) } else { 0 };
    let mut k = 0;
    for (base, count, general) in [(GENERAL_PICKERS, 14, true), (PRODUCTION_PICKERS, 30, false)] {
        let rows = if general { 7 } else { 15 };
        for i in 0..count {
            let at = base + PICKER_SIZE * i;
            let column = i / rows;
            let open = cx.rng.random() < 0.1;
            data.put(at + PICKER_FLAGS, &[if open { 2 } else { 0 }]);
            data.put(at + PICKER_CHOSEN, &d(if made { values[k] } else { -1 }));
            data.put(at + PICKER_FIELD, &d(field));
            data.put(at + DROP_VBPTR as usize, &d(vbtable));
            data.put(at + DROP_FORM as usize, &d(form));
            data.put(at + (DROP_FORM + WINDOW_PARENT) as usize, &d(parent));
            data.put(at + (DROP_FORM + SURFACE as i64 + 4) as usize, &d(jgl_surface));
            data.put(at + DROP_ROWS_COUNT as usize, &d(if made { choices(general, column) } else { 0 }));
            let id = if general { i as i64 } else { 14 + i as i64 };
            data.put(at + PICKER_ID, &d(if made { id } else { 0 }));
            k += 1;
        }
    }
    Ok(())
}

/// The rectangles of the tabs' names and the buttons, as the drawing and the set-up leave them, or the
/// global's zeros before them.
fn rects(cx: &mut Cx, edge: Option<usize>) -> [[i64; 4]; 4] {
    if edge == Some(0) || (edge.is_none() && cx.rng.random() < 0.1) {
        return [[0; 4]; 4];
    }
    let general = cx.rng.choice(&[0x28, 0x31, 0x40]);
    let x = general - 5 + 0x19;
    let production = cx.rng.choice(&[0x3C, 0x48, 0x50]);
    [[5, 0x2C, 5 + general, 0x3A], [x, 0x2C, x + production, 0x3A], [0x26D, 0x24E, 0x281, 0x262], [0x28B, 0x24E, 0x29B, 0x262]]
}

/// The popups' frame (popup_frame): its eight sprites and its pattern, which the start-up loads from
/// Art\popupborders.pcx, at their globals.
pub fn popup_frame_art(cx: &mut Cx) -> R<()> {
    for name in [
        "popup_border_top_left", "popup_border_top_right", "popup_border_bottom_left", "popup_border_bottom_right",
        "popup_border_top", "popup_border_bottom", "popup_border_left", "popup_border_right",
    ] {
        let sprite = drawing::value_int(cx, "drawing-sprite", Some(2))?;
        let bytes = read(cx, sprite, 0x2C);
        cx.st.write(cx.places[name], &bytes);
    }
    let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
    let bytes = read(cx, surface, SURFACE_SIZE);
    cx.st.write(cx.places["popup_background_surface"], &bytes);
    Ok(())
}

/// Labels.txt (labels_file, as the stdio world names it): a file with the section #GOVERNOR_WIN and its
/// 37 lines (the install's has them all), now and then one without the section, or none.
fn labels_file(cx: &mut Cx, edge: Option<usize>) -> R<Val> {
    let w = cx.world.as_deref_mut().expect("Labels.txt's kind has the stdio world");
    let e = match edge {
        Some(e) => e,
        None => cx.rng.choices_weighted(&[0, 1, 2], &[6.0, 1.0, 1.0], 1)[0],
    };
    // The reading of the labels as interface_art's: no failing file call on the way, a stream free for
    // the open, and no key indexes, so that the reader seeks the section line by line.
    cx.st.write32(w.fs + FS_FAIL, 0);
    free_stream(cx.rng, cx.lay, cx.st, cx.places, w)?;
    let indexes = cx.places["text_indexes"];
    for k in 0..TEXT_INDEXES {
        cx.st.write(indexes + TEXT_INDEX_SIZE * k + TEXT_INDEX_COUNT, &d(0));
    }
    if e < 2 {
        let mut text = Vec::new();
        let key: &[u8] = if e == 0 { b"#GOVERNOR_WIN" } else { b"#OTHER" };
        for line in [b"x" as &[u8], key] {
            text.extend(line);
            text.extend(b"\r\n");
        }
        for _ in 0..TEXT_LINES.len() + 1 {
            let n = cx.rng.randrange(1, 6);
            let line: Vec<u8> = (0..n).map(|_| cx.rng.choice(b"abcXYZ")).collect();
            text.extend(line);
            text.extend(b"\r\n");
        }
        let room: Vec<usize> = (0..w.files.len()).filter(|i| w.records[*i].2 >= text.len() as i64).collect();
        if !room.is_empty() {
            let i = cx.rng.choice(&room);
            set_file(cx.st, w, i, Some(&text), Some(LABELS_NAME), Some(ATTR_NORMAL));
        }
    }
    let at = place(cx, LABELS_NAME.len() as i64 + 1)?;
    let mut name = LABELS_NAME.to_vec();
    name.push(0);
    cx.st.write(at, &name);
    Ok(Val::Int(at))
}

fn dialog(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    dialog_with(cx, edge, false)
}

/// The dialog, with a picker open where `picking`.
fn dialog_with(cx: &mut Cx, edge: Option<usize>, picking: bool) -> R<i64> {
    if let Some(d) = cx.ctx.get::<Dialog>() {
        return Ok(d.at);
    }
    let at = cx.places["governor"];
    let city_at = cq::make_world(cx, None, false)?;
    let q = cx.ctx.get::<CityQuery>().expect("the world just made").clone();
    // The dialog's city: the world's, or another the list holds where its slot is empty (the callers
    // open the dialog on a city of the city screen's or the map's, which the list has).
    let own = (0..q.cities.len()).find(|k| q.cities[*k] == city_at).unwrap() as i64;
    if q.listed.is_empty() {
        return Err(GenError::NoRoom("a city world whose list holds no city".into()));
    }
    let city = if q.listed.contains(&own) { own } else { cx.rng.choice(&q.listed) };
    let owner = q.city_owners[city as usize];
    // The person on the screen, whose city it is.
    cx.st.write32(cx.places["screen_player"], owner);
    cx.ctx.screen_player = Some(owner);
    // The cities' slot 0x38, which the settings' end calls on each of the player's, and their tiles'
    // landmasses, of the world's CONT records.
    let city_vtable = table(cx, &[(0x38, "thiscall1")])?;
    for k in &q.listed {
        let k = *k as usize;
        cx.st.write32(q.cities[k] + CITY_VTABLE, city_vtable);
        // Its governor's bits, of the dialog's seven: the civilization's defaults (RACE's, 0x11 in the
        // install's), its capital's or the new game's, as cities::set_default_governor gives them, then
        // the dialog's.
        let bits = if cx.rng.random() < 0.5 { 0x11 } else { cx.rng.randrange_to(0x80) };
        cx.st.write32(q.cities[k] + CITY_GOVERNOR, bits);
        // And the builds it never makes and makes often, of the dialog's fifteen kinds, as the dialog
        // leaves them (a kind in one of the two at most) or as the new game's defaults give them
        // (cities::set_default_governor): conquests.ini's "Gov Prod Never" (0x18 by default) and "Gov
        // Prod Often", which prefs::read_setup reads unchecked, so a kind may be in both.
        if cx.rng.random() < 0.7 {
            let never = match cx.rng.randrange_to(3) {
                0 => 0,
                1 => 0x18,
                _ => cx.rng.randrange_to(0x8000),
            };
            let often = if cx.rng.random() < 0.8 { cx.rng.randrange_to(0x8000) & !never } else { cx.rng.randrange_to(0x8000) };
            cx.st.write32(q.cities[k] + CITY_BUILD_NEVER, never);
            cx.st.write32(q.cities[k] + CITY_BUILD_OFTEN, often);
        }
        let landmass = cx.rng.randrange_to(3);
        cx.st.write_le(q.city_tiles[k] + TILE_LANDMASS, landmass, 2);
    }
    let cities: Vec<(i64, i64)> = q.listed.iter().map(|k| (*k, q.city_owners[*k as usize])).collect();

    popup_frame_art(cx)?;
    let mut data = Sparse::new(DIALOG_SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "window_run"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
    let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
    let mut bytes = read(cx, surface, SURFACE_SIZE);
    bytes[0..4].copy_from_slice(&d(table(cx, &[(0, "thiscall1")])?));
    // Its jgl surface, which the window's making gives it, or none before it is made (the frame is drawn
    // without a rectangle then: surface_draw_sprite_frame draws nothing).
    if cx.rng.random() < 0.1 {
        bytes[4..8].copy_from_slice(&d(0));
    }
    data.put(SURFACE, &bytes);
    data.put(SURFACE + 0x5C, &d(font_with(cx, false)?));
    // The check box: its vbtable, its form's and list part's vtables, and its mark.
    let vbtable = place_bytes(cx, &words(&[0, BOX_FORM, BOX_PART]))?;
    data.put(DEFAULTS_BOX, &d(vbtable));
    data.put(DEFAULTS_BOX + BOX_FORM as usize, &d(table(cx, &[(4, "thiscall1"), (0x124, "thiscall0")])?));
    data.put(DEFAULTS_BOX + BOX_PART as usize, &d(table(cx, &[(4, "thiscall4")])?));
    data.put(DEFAULTS_BOX + BOX_PART as usize + PART_SELECTED, &d(cx.rng.randrange_to(2)));
    data.put(CITY, &d(city));
    let tab = cx.rng.randrange_to(2);
    data.put(TAB, &d(tab));
    data.put(HOVER_TAB, &d(cx.rng.randrange_to(3)));
    data.put(HOVER_TAB_SHOWN, &d(cx.rng.randrange_to(3)));
    let button = cx.rng.randrange_to(3);
    data.put(HOVER_BUTTON, &d(button));
    data.put(OK_SPRITE, &d((button == 1) as i64));
    data.put(CLOSE_SPRITE, &d((button == 2) as i64));
    for (k, line) in TEXT_LINES.iter().enumerate() {
        let mut text = line.to_vec();
        text.push(0);
        data.put(TEXTS + TEXT_SIZE * k, &text);
    }
    // The settings: the city's as the set-up read them, or as the pickers changed them.
    let mut values = [0; 44];
    for k in 0..14 {
        values[k] = setting(cx, true, k / 7);
    }
    for k in 0..30 {
        values[14 + k] = setting(cx, false, k / 15);
    }
    data.put(GENERAL, &words(&values[..14]));
    data.put(PRODUCTION, &words(&values[14..]));
    // A picker is open only once the set-up has made them (governor_picker_open).
    let made = picking || (edge != Some(1) && cx.rng.random() < 0.9);
    pickers(cx, &mut data, made, &values)?;
    let open = if picking || (made && cx.rng.random() < 0.3) { cx.rng.randrange_to(44) } else { -1 };
    data.put(OPEN_PICKER, &d(open));
    let r = rects(cx, edge);
    for (k, at) in [GENERAL_TAB_RECT, PRODUCTION_TAB_RECT, OK_RECT, CLOSE_RECT].iter().enumerate() {
        data.put(*at, &words(&r[k]));
    }
    cx.st.write_sparse(at, &data);
    cx.ctx.set(Dialog { at, city, owner, cities, rects: r });
    Ok(at)
}

/// A place in or at the edges of a rectangle of the dialog's, or anywhere on it.
fn place_on(cx: &mut Cx, x: bool) -> i64 {
    let d = cx.ctx.get::<Dialog>().expect("a governor-x or -y needs a governor-dialog before it");
    let r = d.rects[cx.rng.randrange_to(4) as usize];
    let (lo, hi) = if x { (r[0], r[2]) } else { (r[1], r[3]) };
    if cx.rng.random() < 0.2 {
        return cx.rng.randrange_to(if x { 0x2A5 } else { 0x26C });
    }
    cx.rng.choice(&[lo - 1, lo, (lo + hi) / 2, hi, hi + 1])
}

pub(crate) fn gamespy(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = cx.places["gamespy_connecting"];
    popup_frame_art(cx)?;
    let mut data = Sparse::new(POPUP_SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "window_run"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
    data.put(CANCEL_BUTTON, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?));
    // The button's images: constructed (the static constructor's), or as an earlier set-up cut them
    // from the description box (the lobby runs the popup at each entry).
    for k in 0..3 {
        let sprite = drawing::value_int(cx, "drawing-sprite", None)?;
        let bytes = read(cx, sprite, 0x2C);
        data.put(CANCEL_SPRITES + 0x2C * k, &bytes);
    }
    let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
    let mut bytes = read(cx, surface, SURFACE_SIZE);
    bytes[0..4].copy_from_slice(&d(table(cx, &[(0, "thiscall1")])?));
    if edge == Some(0) {
        bytes[4..8].copy_from_slice(&d(0));
    }
    data.put(SURFACE, &bytes);
    data.put(SURFACE + 0x5C, &d(font_with(cx, false)?));
    // timeGetTime's at the set-up, and the seconds the polls counted since, up to the poll that ends it.
    data.put(STARTED, &d(cx.rng.getrandbits(32)));
    let seconds = match edge {
        Some(1) => 120,
        _ => cx.rng.choice(&[0, 1, 59, 119, 120, 121]),
    };
    data.put(SECONDS, &d(seconds));
    data.put(CONNECTED, &[0, cx.rng.randrange_to(2) as u8]);
    cx.st.write_sparse(at, &data);
    let peer = if cx.rng.random() < 0.5 { 1 } else { 0 };
    cx.st.write32(cx.places["gamespy_peer"], peer);
    Ok(at)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "governor-dialog" => int(dialog(cx, edge)?),
        "governor-dialog-surface" => int(dialog(cx, edge)? + SURFACE as i64),
        "governor-picker" => {
            let at = dialog(cx, edge)?;
            let k = cx.rng.randrange_to(44) as usize;
            let base = if k < 14 { GENERAL_PICKERS + PICKER_SIZE * k } else { PRODUCTION_PICKERS + PICKER_SIZE * (k - 14) };
            int(at + base as i64)
        }
        "governor-dialog-picking" => int(dialog_with(cx, edge, true)?),
        // A global's kind gives its first dword: the object's vtable, as its maker wrote it.
        "governor-static" => {
            let at = dialog(cx, edge)?;
            int(word(cx, at))
        }
        "governor-dialog-memory" => int(cx.places["governor"]),
        "governor-picker-memory" => {
            let k = cx.rng.randrange_to(44) as usize;
            let base = if k < 14 { GENERAL_PICKERS + PICKER_SIZE * k } else { PRODUCTION_PICKERS + PICKER_SIZE * (k - 14) };
            int(cx.places["governor"] + base as i64)
        }
        "governor-x" => int(place_on(cx, true)),
        "governor-y" => int(place_on(cx, false)),
        "governor-key" => int(match edge {
            Some(e) => [0xD, 0x1B, 0x41][e],
            None => cx.rng.choice(&[0xD, 0x1B, 0x41, 0x20]),
        }),
        "governor-city" => {
            let d = cx.ctx.get::<Dialog>().expect("a governor-city needs a governor-dialog before it");
            let (city, cities) = (d.city, d.cities.clone());
            int(match cx.rng.randrange_to(10) {
                0 => cx.rng.choice(&cities).0,
                1 => 99,
                _ => city,
            })
        }
        "governor-player" => {
            let owner = cx.ctx.get::<Dialog>().expect("a governor-player needs a governor-dialog before it").owner;
            int(if cx.rng.random() < 0.85 { owner } else { cx.rng.randrange(1, cq::PLAYERS) })
        }
        "governor-general" | "governor-production" => {
            let d = cx.ctx.get::<Dialog>().expect("the settings need a governor-dialog before them").at;
            let (offset, general, n) =
                if base == "governor-general" { (GENERAL, true, 14) } else { (PRODUCTION, false, 30) };
            if cx.rng.random() < 0.7 {
                return int(d + offset as i64);
            }
            let rows = n / 2;
            let values: Vec<i64> = (0..n).map(|k| setting(cx, general, k / rows)).collect();
            int(place_bytes(cx, &words(&values))?)
        }
        "governor-labels-file" => labels_file(cx, edge),
        "gamespy-connecting" => int(gamespy(cx, edge)?),
        "gamespy-connecting-surface" => int(gamespy(cx, edge)? + SURFACE as i64),
        "gamespy-connecting-static" => {
            let at = gamespy(cx, edge)?;
            int(word(cx, at))
        }
        "gamespy-connecting-memory" => int(cx.places["gamespy_connecting"]),
        "gamespy-nick" => {
            let n = cx.rng.randrange(1, 21);
            let mut nick: Vec<u8> = (0..n).map(|_| cx.rng.choice(b"abcXYZ019_")).collect();
            nick.push(0);
            let at = place(cx, nick.len() as i64)?;
            cx.st.write(at, &nick);
            int(at)
        }
        "gamespy-connecting-key" => int(match edge {
            Some(e) => [0x1B, 0xD][e],
            None => cx.rng.choice(&[0x1B, 0xD, 0x41]),
        }),
        _ => panic!("governor: no kind {base}"),
    }
}

const GUESTS: &[&str] = &["thiscall0", "thiscall1", "thiscall4", "hash_key_index"];

pub fn module() -> Module {
    let names: Vec<&'static str> = distinct(&[GUESTS, drawing::GUEST_NAMES].concat());
    let names: &'static [&'static str] = names.leak();
    let kinds = vec![
        kind("governor-dialog", 2, names).wide(),
        kind("governor-dialog-surface", 2, names).wide(),
        kind("governor-picker", 2, names).wide(),
        kind("governor-dialog-picking", 2, names).wide(),
        kind("governor-static", 2, names).wide(),
        KindDecl::new("governor-dialog-memory", 1).wide(),
        KindDecl::new("governor-picker-memory", 1).wide(),
        KindDecl::new("governor-x", 1),
        KindDecl::new("governor-y", 1),
        KindDecl::new("governor-key", 3),
        KindDecl::new("governor-city", 1),
        KindDecl::new("governor-player", 1),
        KindDecl::new("governor-general", 1),
        KindDecl::new("governor-production", 1),
        kind("gamespy-connecting", 2, names),
        kind("gamespy-connecting-surface", 2, names),
        KindDecl::new("gamespy-connecting-key", 2),
        kind("gamespy-connecting-static", 2, names),
        KindDecl::new("gamespy-connecting-memory", 1),
        KindDecl::new("gamespy-nick", 1),
        KindDecl::new("governor-labels-file", 3).files(),
    ];
    common::module("governor", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
