//! The replay screen (civ3/ui/replay_screen.cpp, replay_screen_draw.cpp) and its map view's marks
//! (civ3/ui/replay_map_view.cpp).
//!
//! - replay-screen: the global replay_screen as its set-up leaves it (0x0058c8f0) and its buttons
//!   since: its vtable (close 8, run 0x110, end 0x114, refresh 0x124, present 0x128), its buttons'
//!   rectangles as its show sets them, the button under the mouse (and the one whose tip shows, the
//!   same: the mouse's move sets both), the times of play's last step and of the popup's opening
//!   around the timer's answers, its flags (playing, the turn shown drawn, the popup up, a close asked
//!   for), its rows and the event list of as many rows, its picker's measure (the histograph's, which
//!   the global keeps the same), its location check box checked or not, its Exit button, its popup
//!   form and its map view laid out at 426 by 202 in the map's shape; over the replay log at its
//!   global as the screen steps through it (gen-files' screen_log), the turn shown the cursor's, or
//!   none at the first turn, where the step back leaves it;
//! - replay-screen-log: that log alone;
//! - replay-screen-surface: its surface part (0x274), where the surface's vtable's delete is called;
//! - replay-picker: its picker (0x860), its choice's id one of the measures', or none;
//! - replay-screen-x, replay-screen-y: the mouse: on a button's edges or inside one, on the map, or
//!   anywhere on the screen;
//! - replay-shown-entry, replay-shown-turn: an entry of the log's turn shown, of the kinds the game
//!   adds, and that turn's number, as the drawing of a turn and its undoing hand them over;
//! - replay-map-view: a map view-world (map_view.rs's replay_map_view) about the map's size, whose
//!   tile's pixels are of the replay's view's range: its width over the map's, 426 over 16 to 362
//!   (0x0058cbd1, 0x0057843c), or none.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::engine_check_box::{self, box_guests};
use civ3_gen_controls::engine_picker::{self, picker_at};
use civ3_gen_controls::ui_parts::{begin, list_box_bytes_of, Row, LIST_NAMES};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_files::replay::{log_vtable, screen_entry, screen_log, ScreenLog, LOG_GUESTS};
use civ3_gen_world::cx::Cx;

// replay_screen.h's fields.
const SIZE: usize = 0x5D00;
const SURFACE: usize = 0x274;
const PICKER: usize = 0x860;
const TURN: usize = 0x3D1C;
const EVENTS: usize = 0x3D20;
const EXIT: usize = 0x43F8;
const LOCATE: usize = 0x4ACC;
const RECTS: usize = 0x5160;
const LEFT: usize = 0x51C0;
const HOVERED: usize = 0x51C8;
const STEPPED_AT: usize = 0x51D0;
const ROWS: usize = 0x51D4;
const POPUP_AT: usize = 0x51D8;
const FLAGS: usize = 0x51DC;
const POPUP_FORM: usize = 0x51E0;
const VIEW: usize = 0x51E4;
// A picker's (picker.h) flags and choice: the set-up's creation (picker_create's 0, 0x0058cdb0)
// leaves it a drop list, its field's background not filled.
const PICKER_FLAGS: i64 = 5;
const PICKER_CHOSEN: i64 = 0x1C;
const PICKER_SET_UP_CLEARS: u8 = 0x1 | 0x4;
// The list box's class (list_box.h): its size, its form's and its list part's places; the check box's
// (check_box.h).
const LIST_SHAPE: (usize, usize, usize) = (0x6D8, 0x64, 0x5DC);
const CHECK_FORM: i64 = engine_check_box::FORM;
const CHECK_BASE: i64 = engine_check_box::BASE;
// A list part's `selected` (the check box's mask of checked rows).
const BASE_SELECTED: i64 = 0xF0;
// A map view's (map_view.h) aspect, its box's size and its own.
const VIEW_ASPECT: usize = 0x84C;
const VIEW_WIDTH: usize = 0xB10;
// The rectangles as the show sets them (0x0058c7e2 to 0x0058c89f): back, stop, play, forward, the
// map view's and rewind.
const BUTTON_RECTS: [[i64; 4]; 6] = [
    [0x180, 0x188, 0x1B4, 0x1A5],
    [0x1CC, 0x188, 0x1F7, 0x1A5],
    [0x204, 0x188, 0x230, 0x1A5],
    [0x25A, 0x188, 0x290, 0x1A5],
    [0x127, 0x8E, 0x2D1, 0x158],
    [0x127, 0x188, 0x164, 0x1A5],
];
// The times around the timer's answers: play's step's half second and the popup's second.
const TIMES: [i64; 8] = [0, 1, 0x1F4, 0x1F5, 0x3E8, 0x3E9, 0x7FFF_FFFF, -1];
// The ids of the histograph's measures: the picker's (0x0058cc88 to 0x0058cd93), and the victory
// status's cycle's 0 (0x005428fa, 0x00543099).
const MEASURES: [i64; 5] = [0, 1, 2, 3, 4];

// The kinds of an entry the screen is shown: those it lists a row of (1 to 5, 7 to 0xe, 0x0058f9f4's
// table) and those it does not (0, a territory's 6 and a scenario's 0xf).
const SHOWN_KINDS: [i64; 16] = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0xA, 0xB, 0xC, 0xD, 0xE, 0xF];

/// The log and the screen this state made.
#[derive(Clone)]
struct Made {
    screen: i64,
    log: ScreenLog,
}

fn screen(cx: &mut Cx, edge: Option<usize>) -> R<Made> {
    if let Some(m) = cx.ctx.get::<Made>() {
        return Ok(m.clone());
    }
    let vtable = log_vtable(cx)?;
    let log = screen_log(cx, vtable)?;
    let a = cx.places["replay_screen"];
    let mut data = Sparse::new(SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "window_run"), (0x114, "thiscall0"), (0x124, "thiscall0"), (0x128, "thiscall0")])?));
    data.put(SURFACE, &d(table(cx, &[(0xC, "thiscall1")])?));
    for (k, r) in BUTTON_RECTS.iter().enumerate() {
        data.put(RECTS + 0x10 * k, &words(r));
    }
    data.put(LEFT, &words(&[0, 0]));
    // The mouse's move sets the button under it and the one whose tip shows to the same.
    let hovered = cx.rng.choice(&[-1, -1, 1, 2, 3, 4, 5]);
    data.put(HOVERED, &words(&[hovered, hovered]));
    data.put(STEPPED_AT, &d(cx.rng.choice(&TIMES)));
    data.put(POPUP_AT, &d(cx.rng.choice(&TIMES)));
    // Its flags: the popup up (only inside an entry's showing, whose loop pumps the messages that
    // reach the other slots), the turn shown drawn, a close asked for, playing.
    let flags = match edge {
        Some(e) => [[0, 0, 0, 0], [0, 1, 0, 1], [1, 0, 0, 1]][e],
        None => [
            u8::from(cx.rng.random() < 0.2) as i64,
            u8::from(cx.rng.random() < 0.5) as i64,
            u8::from(cx.rng.random() < 0.15) as i64,
            u8::from(cx.rng.random() < 0.5) as i64,
        ],
    };
    data.put(FLAGS, &flags.iter().map(|f| *f as u8).collect::<Vec<u8>>());
    // The turn shown: the cursor's, or none where the step back left it at the first turn.
    let shown = if log.cursor == 0 && cx.rng.random() < 0.25 { 0 } else { log.turns[log.cursor] };
    data.put(TURN, &d(shown));
    // The exit button's open (4) and close (8).
    data.put(EXIT, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?));
    // The popup form: its text (0x170), close (8) and open (4), and its flags.
    let popup = place(cx, 0x2000)?;
    write_table(cx, popup, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x170, "popup_text")])?;
    cx.st.write(popup + 0x1F80, &d(cx.rng.choice(&[0, 0x4000, 0x14000])));
    data.put(POPUP_FORM, &d(popup));
    // The map view, laid out at 426 by 202 in the map's shape (map_view_lay_out's aspect, its box's
    // size and its own).
    let aspect = cx.rng.choice(&[0, 1, 1, 2, 3]);
    let (w, h) = match aspect {
        0 => (0x1AA / 2 & !1, 0xCA),
        1 => (0x1AA, 0xCA),
        a => (0x1AA, 0xCA / a),
    };
    data.put(VIEW + VIEW_ASPECT, &words(&[aspect, 0x1AA, 0xCA]));
    data.put(VIEW + VIEW_WIDTH, &words(&[w, h, 1]));
    // The events, of the list box's class, and the count of rows listed: each row added counts one more
    // and each taken off one less (0x0058f8ac, 0x0058e9cb and the like), but a removal from an empty list
    // counts one less all the same (0x0058ea6f and the like test the list's first node only after), as the
    // step back from the first turn drawn removes the rows of a turn never listed (0x0058d23e's turn
    // none, then 0x0058d2b9's undoing of the cursor's): the count is the list's or less, below 0 too.
    let n = cx.rng.randrange_to(5);
    let rows: Vec<Row> = (0..n).map(|k| (k, cx.rng.choice(&LIST_NAMES), 1)).collect();
    let events = list_box_bytes_of(cx, None, Some(rows), &[(0x4, "thiscall1")], LIST_SHAPE)?;
    let behind = if cx.rng.random() < 0.5 { 0 } else { cx.rng.randrange(1, 2 * n + 3) };
    data.put(ROWS, &d(n - behind));
    cx.st.write_sparse(a, &data);
    cx.st.write_sparse(a + EVENTS as i64, &events);
    // The events' list part: its attach (slot 4), which the set-up calls.
    let part = table(cx, &[(0x4, "thiscall4")])?;
    cx.st.write32(a + (EVENTS + LIST_SHAPE.2) as i64, part);
    // The location check box, of the one row its set-up gives it, checked or not; its form's open (4) and
    // refresh (0x124) and its part's attach (4), which the set-up calls.
    let locate = a + LOCATE as i64;
    engine_check_box::make_at(cx, locate, Some(1), engine_check_box::SIZE, CHECK_FORM, CHECK_BASE)?;
    let form = table(cx, &[(0x4, "thiscall1"), (0x124, "thiscall0")])?;
    cx.st.write32(locate + CHECK_FORM, form);
    let part = table(cx, &[(0x4, "thiscall4")])?;
    cx.st.write32(locate + CHECK_BASE, part);
    let checked = cx.rng.choice(&[0, 1, 1]);
    cx.st.write32(locate + CHECK_BASE + BASE_SELECTED, checked);
    // The picker of the histograph's measures, as the set-up adds them (0x0058cc88 to 0x0058cd93): the
    // victory points' only under the rules that count them; its vtable the screen's, its choice the
    // histograph's measure, which the victory status's page keeps the same.
    let ids: &[i64] = if cx.rng.random() < 0.5 { &MEASURES[1..4] } else { &MEASURES[1..] };
    let picker = a + PICKER as i64;
    picker_at(cx, picker, None, true, Some(ids))?;
    cx.st.write32(picker, cx.places["replay_picker_vtable"]);
    // Its flags as picker's draws them (0, 1, 2, 8, 9 or 3), less those the set-up's creation clears.
    let flags = cx.rng.choice(&[0u8, 1, 2, 8, 9, 3]) & !PICKER_SET_UP_CLEARS;
    cx.st.write(picker + PICKER_FLAGS, &[flags]);
    let measure = cx.rng.choice(&MEASURES);
    cx.st.write32(picker + PICKER_CHOSEN, measure);
    cx.st.write32(cx.places["victory_status"] + crate::victory_status::PAGE as i64, measure);
    // The pictures that pcx_read's stub reads, where the set-up runs.
    if matches!(cx.ctx.function.as_str(), "replay_screen_set_up" | "replay_screen_show") {
        crate::front_end::picture(cx)?;
    }
    let made = Made { screen: a, log };
    cx.ctx.set(made.clone());
    Ok(made)
}

/// The rectangle the mouse's x was drawn by, which its y takes too, mostly.
struct MouseRect(usize);

/// Near a button's edges, inside one, on the map, or anywhere on the screen.
fn mouse(cx: &mut Cx, axis: usize) -> i64 {
    let k = match cx.ctx.get::<MouseRect>() {
        Some(MouseRect(k)) if axis == 1 && cx.rng.random() < 0.8 => *k,
        _ => cx.rng.randrange_to(BUTTON_RECTS.len() as i64) as usize,
    };
    if axis == 0 {
        cx.ctx.set(MouseRect(k));
    }
    let r = BUTTON_RECTS[k];
    let (lo, hi) = (r[axis], r[axis + 2]);
    match cx.rng.randrange_to(6) {
        0 => cx.rng.choice(&[lo - 1, lo, hi, hi + 1]),
        1..=3 => cx.rng.randrange(lo, hi + 1),
        _ => cx.rng.randrange(0, if axis == 0 { 1024 } else { 768 }),
    }
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "replay-screen" => int(screen(cx, edge)?.screen),
        "replay-screen-surface" => int(screen(cx, edge)?.screen + SURFACE as i64),
        "replay-picker" => {
            let m = screen(cx, None)?;
            // A choice: the measure's id, or none.
            let chosen = if cx.rng.random() < 0.2 { -1 } else { cx.rng.choice(&MEASURES[1..]) };
            cx.st.write(m.screen + PICKER as i64 + PICKER_CHOSEN, &d(chosen));
            int(m.screen + PICKER as i64)
        }
        "replay-screen-log" => {
            // The log alone, where the state makes no screen.
            if cx.ctx.get::<Made>().is_none() {
                let vtable = log_vtable(cx)?;
                screen_log(cx, vtable)?;
            }
            int(cx.places["replay"])
        }
        "replay-screen-x" => int(mouse(cx, 0)),
        "replay-screen-y" => int(mouse(cx, 1)),
        "replay-shown-entry" => {
            let m = screen(cx, None)?;
            let turn = m.log.turns[m.log.cursor];
            let head = civ3_gen_units::read32(cx.st, turn + 0x28);
            let mut entries = Vec::new();
            let mut node = civ3_gen_units::read32(cx.st, head);
            while node != head && entries.len() < 8 {
                entries.push(civ3_gen_units::read32(cx.st, node + 8));
                node = civ3_gen_units::read32(cx.st, node);
            }
            // An entry of the turn shown, or, mostly where the function lists entries, one of a kind
            // drawn evenly among those the game adds: each listed kind has its own copy of the row's
            // removal (0x0058e977 to 0x0058f940).
            let fresh = entries.is_empty() || (cx.ctx.function == "replay_screen_list_entry" && cx.rng.random() < 0.7);
            let e = if fresh {
                let vtable = log_vtable(cx)?;
                let kind = cx.rng.choice(&SHOWN_KINDS);
                screen_entry(cx, vtable, kind)?
            } else {
                cx.rng.choice(&entries)
            };
            int(e)
        }
        "replay-shown-turn" => {
            let m = screen(cx, None)?;
            int(civ3_gen_units::read32(cx.st, m.log.turns[m.log.cursor] + 0x1C))
        }
        "replay-map-view" => int(crate::map_view::replay_map_view(cx)?),
        _ => panic!("replay_screen: no kind {base}"),
    }
}

fn kinds() -> Vec<KindDecl> {
    let log: Vec<&'static str> = LOG_GUESTS.iter().map(|g| g.0).collect();
    let names = common::distinct(
        &[&log[..], &["thiscall0", "thiscall1", "thiscall2", "thiscall4", "cdecl1", "window_run", "popup_text", "art_size"], &box_guests()[..], engine_picker::GUESTS]
            .concat(),
    );
    vec![
        kind("replay-screen", 3, &names).wide(),
        kind("replay-screen-surface", 3, &names).wide(),
        kind("replay-picker", 1, &names).wide(),
        kind("replay-screen-log", 1, &log),
        KindDecl::new("replay-screen-x", 1),
        KindDecl::new("replay-screen-y", 1),
        kind("replay-shown-entry", 1, &names).wide(),
        KindDecl::new("replay-shown-turn", 1),
        kind("replay-map-view", 1, &["view_pixel_at", "view_pixels", "thiscall3", "thiscall2", "view_rect", "view_width", "view_height"]).wide(),
    ]
}

pub fn module() -> Module {
    common::module("replay_screen", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
