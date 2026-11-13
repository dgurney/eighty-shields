//! The states of the engine's first controls (0x0060a0f0..0x00616000):
//! region maps with tooltips and their hover timer, buttons, scroll bars, popups and picture grids.
//!
//! A region map's tooltips are the copies region_map_add makes; its owner is the window that the
//! pointer hover (0x00608a30's dispatch) passes, and its timer is the embedded engine timer, stopped
//! or running its hover.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::{pack, pack_into, unpack1};
use civ3_gen::state::{Sparse, M32};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_engine::engine_leftovers::{self, Grid};
use civ3_gen_engine::engine_regions::{engine_rect, regions, Regions};
use civ3_gen_engine::engine_surface_text::{self, run_lists};
use civ3_gen_engine::{drawing, engine_fonts, engine_text, engine_windows};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::consts::{TEXT_LEFT, TEXT_LINES, TEXT_LINE_AT};
use civ3_gen_stubs::guest::{g, l, rl, Guest};
use civ3_gen_stubs::marks::ui::engine_control_parts::SCRIPT_LINE_MARK;
use civ3_gen_stubs::marks::ui::engine_text::PICKER_ANSWER;
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;
use std::collections::HashMap;
use std::path::Path;
use std::sync::OnceLock;

use crate::engine_check_box_form::surface_at;
use crate::engine_list_controls::{self, LIST_PART};
use crate::engine_picker;
use crate::ui_parts::{begin, button_settings, join, list_box, list_box_bytes, slots_with, LIST_BOX_BASE, LIST_BOX_FORM};

// The startup's (0x0054cc30) colours of the defaults: of the two outcomes of its theme test.
const LIST_B0: [i64; 2] = [0x8000DC71, 0x80006E31];

// The grid's place in the popup's choices (0x00619150, which makes it at +0xa0 with the vbtable
// 0x00671a78) and its virtual bases' from it. Its destructor's callers pass the grid's address plus
// 0xe0, whatever the layout (0x00425850 and the others).
pub const GRID_AT: i64 = 0xA0;
pub const GRID_FORM: i64 = 0x16C;
pub const GRID_PART: i64 = 0x6E4;

#[derive(Clone, Copy, Default)]
struct ScrollBar {
    thumb: [i64; 4],
    across: bool,
}

/// What the kinds of a state tell each other.
#[derive(Default)]
struct Keys {
    scroll_bar: ScrollBar,
    /// The control, or 0.
    control: i64,
    regions_count: i64,
    /// The control grid's ids.
    grid_ids: Vec<i64>,
    list_box_complete: i64,
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

/// An engine timer's 0x30 bytes, as engine_windows makes one.
pub fn timer(cx: &mut Cx, kind: &str) -> R<Vec<u8>> {
    let at = engine_windows::value_int(cx, kind, None)?;
    Ok(read(cx, at, 0x30))
}

fn callbacks() -> Vec<(String, Guest)> {
    vec![
        // A jgl surface's rectangle (its slot 0xd0), which the tester's surface holds at +4: copied
        // to the address given.
        (
            "control_surface_rect".to_owned(),
            g(1, l(&["push esi", "push edi", "lea esi, [ecx+4]", "mov edi, dword ptr [esp+12]", "mov ecx, 4", "cld", "rep movsd", "pop edi", "pop esi", "ret 4"])).this(),
        ),
        // Its width, height and rectangle's address (slots 0xd8, 0xdc, 0xd4).
        ("control_surface_width".to_owned(), g(0, l(&["mov eax, dword ptr [ecx+12]", "sub eax, dword ptr [ecx+4]", "ret"])).this().returns(answers::span(0, 1024, "a window's width on the screen"))),
        ("control_surface_height".to_owned(), g(0, l(&["mov eax, dword ptr [ecx+16]", "sub eax, dword ptr [ecx+8]", "ret"])).this().returns(answers::span(0, 768, "a window's height on the screen"))),
        // A jgl surface's rectangle (its slot 0xd0) of 8 by 8 pixels, the drawing worlds' surfaces' size.
        (
            "control_rect_8x8".to_owned(),
            g(1, l(&["push eax", "mov eax, dword ptr [esp+8]", "mov dword ptr [eax], 0", "mov dword ptr [eax+4], 0", "mov dword ptr [eax+8], 8", "mov dword ptr [eax+12], 8", "pop eax", "ret 4"])).this(),
        ),
        // A jgl surface's state (its slot 0xc0), which the button passes to form_clear: the tester's
        // surfaces are in state 0.
        ("control_surface_state".to_owned(), g(0, l(&["xor eax, eax", "ret"])).this().returns(answers::one_of(&[0], "the tester's surfaces are in state 0"))),
        // A parent's draw of a button's text (its slot 0x14): non-zero if it drew it; the button
        // tests only for zero (0x0060a988).
        ("control_parent_draws_text".to_owned(), g(3, rl(&["and eax, 1", "ret 12"])).this().returns(answers::boolean("the button tests it only for zero"))),
        // The grid's draw hook (picture, surface, id, x, y).
        ("control_grid_draw_hook".to_owned(), g(5, rl(&["ret"]))),
        ("control_surface_area".to_owned(), g(0, l(&["lea eax, [ecx+4]", "ret"])).this().returns(answers::pointer("the jgl surface's rectangle", false))),
        // A popup's word of its script that the reader does not know (its slot 0x1ac): the game's
        // popup form's eight (its advisor's, 0x0049f8e0) are taken (non-zero al), others end the
        // section, as the base class's 0x00425eb0 (xor al, al).
        ("popup_script_word".to_owned(), g(1, rl(&["and eax, 1", "ret 4"])).this().returns(answers::boolean("the reader tests al for zero (0x00610fdb)"))),
        // Every popup class's slot 0x1a0 (0x005f9930, xor eax, eax).
        ("popup_own_background".to_owned(), g(0, l(&["xor eax, eax", "ret"])).this().returns(answers::one_of(&[0], "0x005f9930 returns 0"))),
        // A parent's press again (its slot 0xc8): the button tests only zero against non-zero
        // (0x0060b4e8); the base window's (0x00402000) returns 0.
        ("control_parent_pressed".to_owned(), g(1, rl(&["and eax, 1", "ret 4"])).this().returns(answers::boolean("the button tests it only for zero"))),
    ]
}

/// A scroll bar (0x13c0 bytes) as scroll_bar_create leaves it and its input changes it: across or up
/// and down, with its arrows or without, bounds as its owners set them (a list's rows, the preferences'
/// 0 to 127), the thumb where its last draw put it.
fn scroll_bar(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    engine_windows::scroll_width(cx);
    let obj = place(cx, 0x13C0)?;
    let mut data = vec![0u8; 0x13C0];
    let t = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x10, "thiscall0"), (0x6C, "thiscall2"), (0x124, "thiscall0")])?;
    pack_into("<I", &mut data, 0, &[t]);
    pack_into("<I", &mut data, 0x274, &[cx.places["scroll_bar_part_vtable"]]);
    let across = match edge {
        Some(e) => e % 2 == 0,
        None => cx.rng.randrange_to(2) == 0,
    };
    // A track longer than its arrows and thumb: the drag divides by what is left (0x0060d4bf).
    let thickness = cx.rng.choice(&[10, 16, 20]);
    let length = cx.rng.choice(&[120, 300, 480]);
    let (w, h) = if across { (length, thickness) } else { (thickness, length) };
    let (x, y) = (cx.rng.randrange(0, 600), cx.rng.randrange(0, 400));
    let surface = place(cx, 0x14)?;
    let t = table(cx, &[(0xD4, "control_surface_area"), (0xD8, "control_surface_width"), (0xDC, "control_surface_height")])?;
    cx.st.write(surface, &pack("<I4i", &[t, x, y, x + w, y + h]));
    pack_into("<I", &mut data, 0x278, &[surface]);
    let parent = place(cx, 0x274)?;
    let mut pdata = vec![0u8; 0x274];
    let t = table(cx, &[(0xE4, "thiscall2"), (0xE8, "thiscall2")])?;
    pack_into("<I", &mut pdata, 0, &[t]);
    for k in [28, 29] {
        if cx.rng.random() < 0.6 {
            let hook = place(cx, 4)?;
            write_table(cx, hook, &[(0x1C, "thiscall0")])?;
            pack_into("<I", &mut pdata, 0x14 + 4 * k, &[hook]);
        }
    }
    cx.st.write(parent, &pdata);
    pack_into("<I", &mut data, 0x130, &[parent]);
    let bare = match edge {
        Some(e) => e == 6 || e == 7,
        None => cx.rng.random() < 0.2,
    };
    let border = cx.rng.choice(&[-1, -1, 1]);
    let (low, high) = cx.rng.choice(&[(0, 127), (0, 0), (0, 1), (0, 4), (0, 40), (-1, 0)]);
    let reversed = cx.rng.random() < 0.2;
    let position = cx.rng.randint(low, high);
    let bs = thickness;
    let t = if border != -1 { bs - 2 } else { bs };
    let along = cx.rng.randrange(0, (length - t).max(1));
    let thumb = if across { [along, 0, along + t, t] } else { [0, along, t, along + t] };
    let (track_delay, rate) = (cx.rng.choice(&[50, 100]), cx.rng.choice(&[8, 20]));
    // The repeat's start (timeGetTime's when it began) or none, and the times the next reads give:
    // around the delays the repeats compare with.
    let bits = cx.rng.getrandbits(31);
    let since = cx.rng.choice(&[0, bits]);
    if since != 0 {
        let steps = [0, 1, track_delay - 1, track_delay, 2 * track_delay - 1, 2 * track_delay, 2 * rate, 1000 / rate, 5000];
        let mut results = [0; 3];
        for r in &mut results {
            *r = (since + cx.rng.choice(&steps)) & M32;
        }
        cx.ctx.first_results = results.to_vec();
    }
    let arrows = cx.rng.choice(&[0, 3, 7]);
    let drag = {
        let inside = cx.rng.randrange(0, length);
        cx.rng.choice(&[-1, -1, inside, -5, length + 5])
    };
    let step = cx.rng.choice(&[1, 4, 10]);
    let direction = cx.rng.choice(&[-1, 0, 1]);
    let delay = cx.rng.choice(&[250, 500]);
    pack_into(
        "<IiiiiiiIIiiiii",
        &mut data,
        0x574,
        &[if bare { 2 } else { 0 }, arrows, border, low, high, reversed as i64, position, track_delay, rate, since, drag, step, direction, delay],
    );
    pack_into("<4i", &mut data, 0x5AC, &thumb);
    let wait = cx.rng.choice(&[250, 500]);
    let bits = cx.rng.getrandbits(8);
    let state = cx.rng.choice(&[0, 1, 2]);
    let (colour, shadow) = (cx.rng.getrandbits(32), cx.rng.getrandbits(32));
    pack_into("<ii4I", &mut data, 0x5BC, &[wait, bs, bits, state, colour, shadow]);
    data[0x5D4] = cx.rng.randrange_to(2) as u8;
    for at in [0x610, 0xCE4] {
        let t = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0xC, "thiscall4"), (0x124, "thiscall0"), (0x170, "thiscall0")])?;
        pack_into("<I", &mut data, at, &[t]);
    }
    let cdecl2 = entry(cx, "cdecl2");
    let (first, second) = (cx.rng.choice(&[0, cdecl2]), cx.rng.choice(&[0, cdecl2]));
    pack_into("<II", &mut data, 0x13B8, &[first, second]);
    cx.st.write(obj, &data);
    pointer_state(cx, edge, obj);
    keys(cx).scroll_bar = ScrollBar { thumb, across };
    Ok(obj)
}

/// A text of its own, or none.
fn text_or_none(cx: &mut Cx, chance: f64, text: &[u8]) -> R<i64> {
    if cx.rng.random() >= chance {
        return Ok(0);
    }
    string(cx, text)
}

/// A control (a button, 0x6d4 bytes) in a parent window, as button_create leaves it and its input
/// changes it.
fn control(cx: &mut Cx, edge: Option<usize>, needs_parent: bool) -> R<i64> {
    // The windows' scroll bars' width, which window_to_screen reads.
    engine_windows::scroll_width(cx);
    let obj = place(cx, 0x6D4)?;
    let mut data = vec![0u8; 0x6D4];
    let t = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x10, "thiscall0"), (0x6C, "thiscall2"), (0x78, "thiscall2"), (0x124, "thiscall0")])?;
    pack_into("<I", &mut data, 0, &[t]);
    pack_into("<I", &mut data, 0x274, &[cx.places["control_part_vtable"]]);
    // Its jgl surface, whose rectangle is its area on the screen.
    let surface = place(cx, 0x14)?;
    let (x, y) = (cx.rng.randrange(0, 900), cx.rng.randrange(0, 700));
    let (w, h) = (cx.rng.choice(&[20, 80, 148]), cx.rng.choice(&[6, 20, 95]));
    let t = table(cx, &[(0xD0, "control_surface_rect")])?;
    cx.st.write(surface, &pack("<I4i", &[t, x, y, x + w, y + h]));
    pack_into("<I", &mut data, 0x278, &[surface]);
    pack_into("<4i", &mut data, 0x1AC, &[x, y, x + w, y + h]);
    let mut parent = 0;
    if needs_parent || edge != Some(0) && cx.rng.random() < 0.9 {
        parent = place(cx, 0x274)?;
        let mut pdata = vec![0u8; 0x274];
        let t = table(cx, &[(0xC4, "thiscall2"), (0xC8, "control_parent_pressed"), (0xCC, "thiscall1"), (0xD0, "thiscall1"), (0xD4, "thiscall1"), (0xD8, "thiscall2")])?;
        pack_into("<I", &mut pdata, 0, &[t]);
        for k in [14, 24, 25, 26, 27] {
            if cx.rng.random() < 0.6 {
                let hook = place(cx, 4)?;
                write_table(cx, hook, &[(0x1C, "thiscall0")])?;
                pack_into("<I", &mut pdata, 0x14 + 4 * k, &[hook]);
            }
        }
        cx.st.write(parent, &pdata);
    }
    pack_into("<I", &mut data, 0x130, &[parent]);
    let first = timer(cx, "timer-start-window")?;
    let second = timer(cx, "timer-start-window")?;
    data[0x57C..0x5AC].copy_from_slice(&first);
    data[0x5B4..0x5E4].copy_from_slice(&second);
    let delay = cx.rng.choice(&[-1, -1, 250, 500]);
    let rate = if delay != -1 { cx.rng.choice(&[-1, 0, 50, 100]) } else { -1 };
    pack_into("<ii", &mut data, 0x5AC, &[delay, rate]);
    let hovered = match edge {
        Some(e) => (e % 2) as i64,
        None => cx.rng.randrange_to(2),
    };
    let state = cx.rng.choice(&[-2, -1, 0, 1, 7, 60]);
    pack_into("<ii", &mut data, 0x5E4, &[hovered, state]);
    let label = text_or_none(cx, 0.7, b"Button")?;
    let tip = text_or_none(cx, if edge != Some(2) { 0.6 } else { 1.0 }, b"Tooltip")?;
    pack_into("<II", &mut data, 0x5F4, &[label, tip]);
    data[0x5FC..0x614].copy_from_slice(&button_settings(cx));
    let pressed = match edge {
        Some(e) => ((e / 2) % 2) as i64,
        None => cx.rng.randrange_to(2),
    };
    let cdecl1 = entry(cx, "cdecl1");
    let fields = [
        pressed,
        cx.rng.choice(&[0, 0, 100]),
        cx.rng.getrandbits(32),
        0,
        cx.rng.choice(&[0, 0, 0, 1]),
        cx.rng.choice(&[0, cdecl1]),
        cx.rng.choice(&[0, cdecl1]),
    ];
    pack_into("<iIIIIII", &mut data, 0x614, &fields);
    let wait = cx.rng.choice(&[0, 1000]);
    let over = text_or_none(cx, 0.8, b"MouseOverLeft")?;
    pack_into("<iI", &mut data, 0x630, &[wait, over]);
    pack_into("<i", &mut data, 0x578, &[cx.rng.randrange_to(2)]);
    cx.st.write(obj, &data);
    keys(cx).control = obj;
    pointer_state(cx, edge, obj);
    Ok(obj)
}

/// The windows' state of the pointer (ui_defaults): the window under it and its second, the window
/// that holds the input and its second: the control, another or none.
fn pointer_state(cx: &mut Cx, edge: Option<usize>, own: i64) {
    let other = 4;
    fn pick(cx: &mut Cx, edge: Option<usize>, choices: &[i64], k: usize) -> i64 {
        match edge {
            Some(e) => choices[(e + k) % choices.len()],
            None => cx.rng.choice(choices),
        }
    }
    let values = [
        pick(cx, edge, &[own, 0, own, other], 0),
        pick(cx, edge, &[own, 0, other], 1),
        pick(cx, edge, &[own, 0, 0, other], 2),
        pick(cx, edge, &[own, 0, other], 3),
    ];
    let defaults = cx.places["ui_defaults"];
    for (at, v) in [0x78, 0x7C, 0x68, 0x6C].into_iter().zip(values) {
        cx.st.write(defaults + at, &d(v));
    }
}

/// A popup (0x2134 bytes) as its constructor and setters leave it: its choices' vbtables (their list
/// part at +0x1bec), the check box's form's vtable, its owner or none, its flags, its texts or none, its
/// empty list of lines at +0x13e8.
fn popup(cx: &mut Cx, edge: Option<usize>, slots: Slots) -> R<i64> {
    let obj = place(cx, 0x2134)?;
    let mut data = vec![0u8; 0x2134];
    let t = table(cx, &slots_with(&[(0x8, "thiscall0"), (0xD4, "thiscall1"), (0x114, "thiscall0"), (0x174, "thiscall0")], slots))?;
    pack_into("<I", &mut data, 0, &[t]);
    let mut owner = 0;
    if cx.rng.random() < 0.3 {
        owner = place(cx, 4)?;
        write_table(cx, owner, &[(0x114, "thiscall0")])?;
    }
    pack_into("<I", &mut data, 0x590, &[owner]);
    // Its choices' kind (none, a check box, a list box or others) and the word the choices' readiness
    // reads for the others.
    pack_into("<i", &mut data, 0x166C, &[cx.rng.choice(&[-1, 1, 2, 4, 8])]);
    pack_into("<I", &mut data, 0x1468 + 0x128, &[cx.rng.randrange_to(2)]);
    pack_into("<I", &mut data, 0x146C, &[cx.places["popup_choices_vbtable"]]);
    pack_into("<I", &mut data, 0x14EC, &[cx.places["popup_choices_check_vbtable"]]);
    let t = table(cx, &[(0x124, "thiscall0")])?;
    pack_into("<I", &mut data, 0x1674, &[t]);
    pack_into("<I", &mut data, 0x1F80, &[cx.rng.choice(&[0, 0x400, 0x1, 0x401, 0x4000, 0x2000000])]);
    pack_into("<I", &mut data, 0x1CDC, &[cx.rng.choice(&[0, 1, 0xFFFFFFFF])]);
    let t = table(cx, &[(0x0, "thiscall1"), (0x4, "thiscall1")])?;
    pack_into("<II", &mut data, 0x13E8, &[t, cx.places["name_list_vbtable"]]);
    pack_into("<i", &mut data, 0x1384, &[cx.rng.randrange_to(3)]);
    let title = text_or_none(cx, 0.6, b"Title")?;
    pack_into("<I", &mut data, 0x5C8, &[title]);
    let texts = [text_or_none(cx, 0.6, b"OK")?, text_or_none(cx, 0.6, b"Cancel")?, text_or_none(cx, 0.6, b"No")?, text_or_none(cx, 0.6, b"Yes")?];
    pack_into("<4I", &mut data, 0x2120, &texts);
    // The choices' list part (+0x1bec), with its rows.
    let list = list_box_bytes(cx, edge.map(|e| e % 4), None, &[])?;
    let mut all = Sparse::new(0x2134);
    all.put(0, &data[0..0x1BEC]);
    all.put(0x1CE8, &data[0x1CE8..0x2134]);
    for k in 0..0xFC {
        if list.set[LIST_BOX_BASE + k] != 0 {
            all.put(0x1BEC + k, &[list.data[LIST_BOX_BASE + k]]);
        }
    }
    cx.st.write_sparse(obj, &all);
    // Its region table, of its text's links and dropdowns.
    let table_at = regions(cx, edge, Regions::Plain)?;
    let bytes = read(cx, table_at, 0x60);
    cx.st.write(obj + 0x1F1C, &bytes);
    Ok(obj)
}

/// A picture grid as the popup's choices make and fill it: its form (a drawing surface, its parent a
/// window with one), its list part (the captions), its region table and its pictures (drawing sprites),
/// one per caption, their ids the captions' ids.
fn grid(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let (form, part) = (GRID_FORM as usize, GRID_PART as usize);
    engine_windows::scroll_width(cx);
    let choices = place(cx, 0x880)?;
    let obj = choices + GRID_AT;
    let size = (0x880 - GRID_AT) as usize;
    let mut data = vec![0u8; size];
    pack_into("<I", &mut data, 0, &[cx.places["popup_choices_grid_vbtable"]]);
    // The frame's colour, of the default that the startup sets (ui_styles_init, 0x0054d34a: 128, 128,
    // 0 by jgl's pixel format, 555 or 565).
    let framed = cx.rng.randrange_to(2);
    let colour = cx.rng.choice(&[0x80004200, 0x80008400]);
    pack_into("<IIi", &mut data, 4, &[framed, colour, 0]);
    let table_at = regions(cx, edge.map(|e| e % 8), Regions::Plain)?;
    data[0x10..0x70].copy_from_slice(&read(cx, table_at, 0x60));
    pack_into("<ii", &mut data, 0x70, &[1, 1]);
    // The vtordisps of the virtual bases (the grid's constructor's).
    pack_into("<i", &mut data, form - 4, &[GRID_FORM - 0xE0]);
    pack_into("<i", &mut data, part - 4, &[GRID_PART - 0x658]);
    // The form: its vtable's refreshes, its parent and its surface.
    let t = table(cx, &[(0x8, "thiscall0"), (0x10, "thiscall0"), (0x1C, "thiscall1"), (0x124, "thiscall0"), (0x128, "thiscall0")])?;
    pack_into("<I", &mut data, form, &[t]);
    let surface = drawing::value_int(cx, "drawing-surface", None)?;
    data[form + 0x278..form + 0x274 + 0x2B8].copy_from_slice(&read(cx, surface + 4, 0x2B8 - 4));
    pack_into("<I", &mut data, form + 0x274, &[cx.places["choice_grid_surface_vtable"]]);
    let mut parent = 0;
    if edge != Some(1) {
        parent = place(cx, 0x574)?;
        let psurface = drawing::value_int(cx, "drawing-surface", None)?;
        let mut bytes = vec![0u8; 0x274];
        bytes.extend_from_slice(&read(cx, psurface, 0x2B8));
        cx.st.write(parent, &bytes);
    }
    pack_into("<I", &mut data, form + 0x130, &[parent]);
    // The list part, its captions, its layout from the defaults' (rows of at most 0x12, a spacing of
    // 6) and its arena. A picture popup has pictures.
    let rows_edge = match edge {
        Some(e) => 1 + e % 3,
        None => 1 + cx.rng.randrange_to(3) as usize,
    };
    let list = list_box_bytes(cx, Some(rows_edge), None, &[])?;
    let head = list.get(LIST_BOX_BASE + 0xC8, LIST_BOX_BASE + 0xD4);
    let (first, count) = (unpack1("<I", head, 0), unpack1("<i", head, 8));
    let mut ids = Vec::new();
    let mut node = first;
    for _ in 0..count {
        ids.push(signed(cx, node + 4));
        node = word(cx, node + 12);
    }
    let arena_edge = cx.rng.choice(&[0, 2]);
    let arena_at = engine_list_controls::arena(cx, Some(arena_edge))?;
    // The pictures: a name list of the grid's class, each node's id and its item's sprite.
    let n = ids.len();
    let mut nodes = Vec::with_capacity(n);
    for _ in 0..n {
        nodes.push(place(cx, 0x1C)?);
    }
    for (k, ident) in ids.iter().enumerate() {
        let sprite = drawing::value_int(cx, "drawing-sprite", None)?;
        // Pictures of different sizes, within the sprite's pixels.
        let (w, h) = (cx.rng.randrange(1, 9), cx.rng.randrange(1, 9));
        cx.st.write(sprite + 0x18, &pack("<ii", &[w, h]));
        let item = place(cx, 0x18)?;
        cx.st.write(item, &words(&[cx.places["name_item_vbtable"], sprite, 0, 0, cx.places["name_item_vtable"], 0]));
        cx.st.write(nodes[k], &words(&[cx.places["name_node_vbtable"], *ident, item, nodes[(k + 1) % n], nodes[(k + n - 1) % n], cx.places["name_node_vtable"], 0]));
    }
    let cursor = if n != 0 { cx.rng.randrange_to(n as i64) as usize } else { 0 };
    let t = table(cx, &[(0x0, "thiscall1"), (0x4, "thiscall1")])?;
    let (head_node, cursor_node) = if n != 0 { (nodes[0], nodes[cursor]) } else { (0, 0) };
    pack_into("<IIIIiiI", &mut data, 0x78, &[t, cx.places["choice_grid_names_vbtable"], head_node, cursor_node, n as i64, cursor as i64, 0]);
    pack_into("<II", &mut data, 0xA0, &[cx.places["arena_object_vtable"], 0]);
    let cell = [cx.rng.choice(&[16, 32, 48]), cx.rng.choice(&[16, 32, 48]), cx.rng.choice(&[0, 40]), 12];
    pack_into("<4i", &mut data, 0xA8, &cell);
    let hook = entry(cx, "control_grid_draw_hook");
    pack_into("<I", &mut data, 0xB8, &[cx.rng.choice(&[0, 0, hook])]);
    let mut all = Sparse::new(size);
    all.put(0, &data[0..part]);
    for k in 0..0xFC {
        if list.set[LIST_BOX_BASE + k] != 0 {
            all.put(part + k, &[list.data[LIST_BOX_BASE + k]]);
        }
    }
    let p = part;
    let rows = cx.rng.choice(&[1, 3, 18]);
    all.put(p, &d(cx.places["choice_grid_part_vtable"]));
    let mut arena = read(cx, arena_at, 0x18);
    arena.extend_from_slice(&pack("<iI", &[0, M32]));
    all.put(p + 4, &arena);
    all.put(p + 0x24, &d(cx.rng.choice(&[0, 1, 2, 3])));
    let (width, height) = (cx.rng.choice(&[0, 0x140]), cx.rng.choice(&[0, 200]));
    all.put(p + 0x30, &pack("<ii", &[width, height]));
    all.put(p + 0x40, &pack("<6i", &[0, 2, 6, 0, 1, 0x12]));
    let (cw, ch) = (cx.rng.choice(&[60, 80]), cx.rng.choice(&[20, 40]));
    all.put(p + 0x58, &pack("<6i", &[((n as i64 + rows - 1).div_euclid(rows)).max(1), rows, 200, 200, cw, ch]));
    all.put(p + 0xF0, &pack("<i", &[cx.rng.randrange_to((n as i64).max(1))]));
    cx.st.write_sparse(obj, &all);
    let junk = cx.rng.randbytes(GRID_AT as usize);
    cx.st.write(choices, &junk);
    keys(cx).grid_ids = ids;
    Ok(obj)
}

/// `control-grid` of the edge, for engine_leftovers' grid_value.
fn make_grid(cx: &mut Cx, edge: Option<usize>) -> R<Grid> {
    let obj = grid(cx, edge)?;
    let ids = keys(cx).grid_ids.clone();
    Ok(Grid { obj, n: ids.len(), ids, part: GRID_PART, form: GRID_FORM })
}

/// A name list's rows as name_list_add makes them: nodes and their items of the name list's classes,
/// the items' names the popup's lines and their words +8 one of `kinds`. (first, count).
fn name_rows(cx: &mut Cx, count: usize, kinds: &[i64]) -> R<(i64, i64)> {
    let mut nodes = Vec::with_capacity(count);
    for _ in 0..count {
        nodes.push(place(cx, 0x1C)?);
    }
    for (k, node) in nodes.iter().enumerate() {
        let text: &[u8] = cx.rng.choice(&[&b"A line of the popup"[..], b"", b"Line"]);
        let name = string(cx, text)?;
        let item = place(cx, 0x18)?;
        let kind = cx.rng.choice(kinds);
        cx.st.write(item, &words(&[cx.places["name_item_vbtable"], name, kind, 1, cx.places["name_item_vtable"], 0]));
        cx.st.write(*node, &words(&[cx.places["name_node_vbtable"], k as i64, item, nodes[(k + 1) % count], nodes[(k + count - 1) % count], cx.places["name_node_vtable"], 0]));
    }
    Ok((nodes.first().copied().unwrap_or(0), count as i64))
}

/// A popup as the game's code leaves it between showings, for its reset: its form
/// (form_construct's, its window's methods), its buttons, its sprite and arena, its lists of lines
/// with their rows, the buttons popup_show made, and its choices' members as popup_choices_construct
/// makes them (a list box at +0, a list at +0x60, a check box at +0x84, the picture grid at +0xa0 and a
/// text field at +0x17c, their form at +0x20c and list part at +0x784), with what their fillings leave.
fn popup_full(cx: &mut Cx, edge: Option<usize>, slots: Slots) -> R<i64> {
    const WINDOW_SLOTS: Slots = &[(0x0, "thiscall1"), (0x10, "thiscall0"), (0x1C, "window_detach_bar")];
    let own = [WINDOW_SLOTS, &[(0x1A4, "thiscall0"), (0x1A8, "thiscall0")], slots].concat();
    let obj = popup(cx, edge, &own)?;
    cx.st.write(obj + 0x274, &d(cx.places["form_surface_vtable"]));
    // Its byte 0x574, set by the popups that keep their look (0x0049f090's).
    let keep = edge.is_some_and(|e| e % 4 == 3) || edge.is_none() && cx.rng.random() < 0.25;
    cx.st.write(obj + 0x574, &[keep as u8]);
    let button = table(cx, &[(0x170, "thiscall0")])?;
    cx.st.write(obj + 0x5DC, &d(button));
    cx.st.write(obj + 0xCB0, &d(button));
    // The buttons of its choices that popup_show made, of operator new.
    for k in 0..8 {
        let mut made = 0;
        let pairs = match edge {
            Some(e) => (e % 3) as i64,
            None => cx.rng.randrange_to(4),
        };
        if k < pairs * 2 {
            made = place(cx, 4)?;
            write_table(cx, made, &[(0x0, "thiscall1")])?;
        }
        cx.st.write(obj + 0x1388 + 4 * k, &d(made));
    }
    cx.st.write(obj + 0x13A8, &[0; 0x2C]);
    let held = place(cx, 4)?;
    let first = cx.rng.choice(&[0, held]);
    let second = cx.rng.randrange_to(2);
    cx.st.write(obj + 0x13D4, &words(&[first, second]));
    // Its arena, as its constructor leaves it: only the start of a filling given bytes would make it a
    // buffer, and none is (0x00610ead).
    let arena = engine_list_controls::arena(cx, Some(0))?;
    let bytes = read(cx, arena, 0x18);
    cx.st.write(obj + 0x5A4, &bytes);
    // Its lists of lines (popup_add_line's), in the heap: their arena is the constructor's none, and
    // the start of a filling's only where it is given bytes, which no caller gives (0x00610ead).
    for at in [0x13E8, 0x1418] {
        let count = if edge == Some(0) { 0 } else { cx.rng.choice(&[0, 1, 3]) };
        let (head, count) = name_rows(cx, count, &[0])?;
        let t = table(cx, &[(0x0, "thiscall1"), (0x4, "thiscall1")])?;
        cx.st.write(obj + at, &words(&[t, cx.places["name_list_vbtable"], head, head, count, 0, 0, 0, 0, 1, cx.places["arena_object_vtable"], 0]));
    }
    let choices = obj + 0x1468;
    let form = choices + 0x20C;
    // The members' vbtables, which lead to the shared form and list part.
    cx.st.write(choices, &words(&[cx.places["popup_choices_vtable"], cx.places["popup_choices_vbtable"]]));
    cx.st.write(choices + 0x60, &d(cx.places["popup_choices_radio_vbtable"]));
    cx.st.write(choices + 0x84, &d(cx.places["popup_choices_check_vbtable"]));
    cx.st.write(choices + 0x17C, &d(cx.places["popup_choices_field_vbtable"]));
    // The text field's ten buttons and texts (0x0061f460's).
    for k in 0..10 {
        let (mut made, mut text) = (0, 0);
        if cx.rng.random() < 0.3 {
            made = place(cx, 4)?;
            write_table(cx, made, &[(0x0, "thiscall1")])?;
        }
        if cx.rng.random() < 0.3 {
            text = string(cx, b"Text")?;
        }
        cx.st.write(choices + 0x180 + 4 * k, &d(made));
        cx.st.write(choices + 0x1A8 + 4 * k, &d(text));
    }
    // The grid: its vbtable, its names (empty or a few), its regions.
    let grid_at = choices + GRID_AT;
    cx.st.write(grid_at, &d(cx.places["popup_choices_grid_vbtable"]));
    let table_at = regions(cx, None, Regions::Plain)?;
    let bytes = read(cx, table_at, 0x60);
    cx.st.write(grid_at + 0x10, &bytes);
    let t = table(cx, &[(0x0, "thiscall1"), (0x4, "thiscall1")])?;
    cx.st.write(grid_at + 0x78, &words(&[t, cx.places["choice_grid_names_vbtable"], 0, 0, 0, 0, 0]));
    cx.st.write(grid_at + 0xA0, &words(&[cx.places["arena_object_vtable"], 0]));
    // The form: its window's methods and a surface without a jgl surface.
    cx.st.write(form - 4, &d(0));
    let t = table(cx, &[WINDOW_SLOTS, &[(0x8, "thiscall0"), (0x124, "thiscall0"), (0x128, "thiscall0")]].concat())?;
    let mut bytes = d(t).to_vec();
    bytes.extend_from_slice(&[0; 0x270]);
    cx.st.write(form, &bytes);
    let mut bytes = d(cx.places["form_surface_vtable"]).to_vec();
    bytes.extend_from_slice(&[0; 0x2B4]);
    cx.st.write(form + 0x274, &bytes);
    // The list part's flags, its bounds set (3) by a popup in its owner.
    cx.st.write(choices + 0x784 + 0x24, &d(cx.rng.choice(&[0, 3])));
    wanted_size(cx, choices);
    Ok(obj)
}

/// The size the choices want, which their layout leaves, or none.
fn wanted_size(cx: &mut Cx, choices: i64) {
    for at in [0x60, 0x64] {
        if cx.rng.random() < 0.3 {
            cx.st.write(choices + 0x784 + at, &d(0));
        }
    }
}

/// The bytes of `src` from `at` that are set, written at `dst`.
fn copy_set(cx: &mut Cx, src: &Sparse, at: usize, size: usize, dst: i64) {
    let mut k = 0;
    while k < size {
        if src.set[at + k] == 0 {
            k += 1;
            continue;
        }
        let mut j = k;
        while j < size && src.set[at + j] != 0 {
            j += 1;
        }
        cx.st.write(dst + k as i64, &src.data[at + k..at + j]);
        k = j;
    }
}

/// A popup as popup_show has it when it lays out and draws its text (slots 0x184 and 0x58): its text's
/// styles and fonts, margins and lines (some to wrap, some blank), its picture beside the text or none,
/// its background, its title and its title's font or none, its owner or none, its frame (itself, or a
/// form the script reader gave it), its choices of a kind with their list box and list part, and the
/// sizes its layout leaves for its draw.
fn popup_laid(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let obj = popup(cx, edge, &[(0x194, "thiscall0"), (0x188, "thiscall0"), (0x1A0, "popup_own_background")])?;
    surface_at(cx, obj + 0x274)?;
    let framed = edge == Some(1) || edge.is_none() && cx.rng.random() < 0.25;
    let mut frame = obj;
    if framed {
        frame = place(cx, 0x574)?;
        cx.st.write(frame, &[0; 0x274]);
        surface_at(cx, frame + 0x274)?;
    }
    cx.st.write(obj + 0x5BC, &d(frame));
    let owned = edge == Some(2) || edge.is_none() && cx.rng.random() < 0.25;
    let mut owner = 0;
    if owned {
        owner = place(cx, 4)?;
        cx.st.write(owner, &d(0));
    }
    let place_at = [owner, cx.rng.randrange(0, 400), cx.rng.randrange(0, 300), cx.rng.choice(&[100, 300, 500]), cx.rng.choice(&[100, 200, 400])];
    cx.st.write(obj + 0x590, &words(&place_at));
    let flags = cx.rng.choice(&[0, 0x40, 0x100, 0x400, 0x10000, 0x40 | 0x400, 2, 0x42, 0x10040, 0x1000000, 0x10100, 0x10002]);
    cx.st.write(obj + 0x1F80, &d(flags));
    cx.st.write(obj + 0x1384, &d(cx.rng.randrange_to(3)));
    // The text's lines (popup_add_text's): plain, after "^" (1), "^^" (2) or a lone "^" (3).
    let count = if edge == Some(0) { 0 } else { cx.rng.choice(&[0, 1, 2, 4, 6]) };
    let (first, count) = name_rows(cx, count, &[0, 0, 1, 2, 3])?;
    let cursor = cx.rng.randrange_to(count.max(1));
    cx.st.write(obj + 0x1418 + 8, &pack("<IIii", &[first, first, count, cursor]));
    // The margins and the text's flags (popup_text_margins, popup_text_flags).
    let margins = [
        cx.rng.choice(&[0, 4, 8, 16]),
        cx.rng.choice(&[0, 4, 8, 16]),
        cx.rng.choice(&[0, 4, 8, 16]),
        cx.rng.choice(&[0, 4, 8, 16]),
        10,
        4,
        cx.rng.choice(&[0, 0, 8]),
        cx.rng.choice(&[-1, -1, 0, 24]),
    ];
    cx.st.write(obj + 0x1448, &words(&margins));
    // The picture beside the text, its scale (popup_defaults' 1 and 1) and the background
    // (popup_13dc's surface, set at startup).
    let mut picture = 0;
    if edge == Some(3) || edge.is_none() && cx.rng.random() < 0.4 {
        picture = drawing::value_int(cx, "drawing-sprite", None)?;
        let (w, h) = (cx.rng.randrange(8, 129), cx.rng.randrange(8, 129));
        cx.st.write(picture + 0x10, &pack("<ii", &[w, h]));
        let (x, y) = (cx.rng.randrange(-4, 5), cx.rng.randrange(-4, 5));
        cx.st.write(picture + 0x20, &pack("<ii", &[x, y]));
    }
    let background = if cx.rng.random() < 0.7 { drawing::value_int(cx, "drawing-surface", None)? } else { 0 };
    cx.st.write(obj + 0x13D4, &words(&[0, picture, background, 0, 0]));
    cx.st.write(obj + 0x1FDC, &words(&[1, 1, 0xFF]));
    // Its fonts, its text's styles and its buttons' fonts.
    let fonts = [engine_fonts::font_live(cx)?, engine_fonts::font_live(cx)?, engine_fonts::font_live(cx)?, engine_fonts::font_live(cx)?];
    cx.st.write(obj + 0x1FE8, &words(&fonts));
    let mut styles = [0; 16];
    for s in &mut styles[..8] {
        *s = cx.rng.choice(&[0, -1, 0x80000000, 0x8000FFFF]);
    }
    for s in &mut styles[8..] {
        *s = cx.rng.choice(&[0, 1, 2]);
    }
    cx.st.write(obj + 0x1FF8, &words(&styles));
    let button_font = engine_fonts::font_live(cx)?;
    cx.st.write(obj + 0x2038, &words(&[0, 0, 0, button_font]));
    // Its title's font (the form's +0x164) or none.
    let title_font = if cx.rng.random() < 0.5 { engine_fonts::font_live(cx)? } else { 0 };
    cx.st.write(obj + 0x164, &d(title_font));
    // What its layout leaves for its draw.
    let laid = [cx.rng.randrange(0, 400), cx.rng.randrange(0, 300), cx.rng.randrange(100, 800), cx.rng.randrange(80, 600)];
    cx.st.write(obj + 0x1F8C, &words(&laid));
    let sizes = [cx.rng.choice(&[0, 0, 40, 300]), cx.rng.choice(&[0, 40, 130]), cx.rng.choice(&[0, 40, 128]), cx.rng.choice(&[10, 15]), cx.rng.choice(&[4, 6])];
    cx.st.write(obj + 0x1FAC, &words(&sizes));
    let gaps = [cx.rng.choice(&[0, 4, 8, 16]), cx.rng.choice(&[0, 4, 8, 16]), cx.rng.choice(&[0, 4, 8, 16]), cx.rng.choice(&[0, 4, 8, 16])];
    cx.st.write(obj + 0x1FC0, &words(&gaps));
    // The choices, of a kind, and their default (-1 for none, else an id).
    let kind = cx.rng.choice(&[-1, 1, 2, 4, 8, 0x10]);
    cx.st.write(obj + 0x166C, &d(kind));
    cx.st.write(obj + 0x5C4, &d(cx.rng.choice(&[-1, -1, 0, 1, 3])));
    let list = list_box_bytes(cx, edge.map(|e| e % 4), None, &[])?;
    let choices = obj + 0x1468;
    cx.st.write(choices, &d(cx.places["popup_choices_vtable"]));
    copy_set(cx, &list, 8, 0x58, choices + 8);
    cx.st.write(choices + 0x208, &d(0));
    copy_set(cx, &list, LIST_BOX_FORM, 0x574, choices + 0x20C);
    copy_set(cx, &list, LIST_BOX_BASE, 0xFC, choices + 0x784);
    cx.st.write(choices + 0x784 + 0x24, &d(cx.rng.choice(&[0, 3])));
    wanted_size(cx, choices);
    // A picker's choice in the text (text_param_list's), or none.
    let picker = if cx.rng.random() < 0.3 { place(cx, 4)? } else { 0 };
    if picker != 0 {
        cx.st.write(picker, &d(0));
    }
    cx.st.write(cx.places["text_param_lists"], &words(&[picker, 0]));
    let answer = if cx.rng.random() < 0.8 {
        let text: &[u8] = cx.rng.choice(&[&b"Bronze Working (4 turns)"[..], b""]);
        string(cx, text)?
    } else {
        0
    };
    cx.st.write(PICKER_ANSWER, &d(answer));
    Ok(obj)
}

// The install's script's sections that the reader's states read (script_text), by key, each with the
// next section's key line after it.
const SCRIPT_KEYS: [&[u8]; 13] = [
    b"REALLYQUIT", b"DISORDER_REPORT", b"MOVE_AHEAD_PONY", b"END_GAME_LIMITS", b"CUSTOMNAMES", b"PREFS", b"CONFIRM_ABANDON_CITY", b"MYSTERIOUS", b"END_GAME_WIN_TT", b"UNITJUNGLEDISEASE",
    b"COMBATCONQUER", b"LANDCONQUER", b"NOTAMPHIB",
];
// A section with every word the reader knows, as a scenario's script may have them: its own lines, not
// the install's.
const ALL_WORDS: &[u8] = b"#ALL_WORDS\r\n#caption A caption\r\n#xs 300\r\n#ys 200\r\n#x 10\r\n#y 20\r\n#col 2\r\n\
#checkbox 16\r\n#listbox 0\r\n#editbox\r\n#active 1\r\n#text\r\nA line of $LINK<text=x>\r\n\
\r\n#itemlist\r\nChoice one\r\n#itemindex 7\r\nChoice seven\r\n#button A button\r\n#extra 3\r\n\
#wave sound.wav\r\n#wave 2 12\r\n#wave 2other.wav\r\n#vol 80\r\n#vol 2 60\r\n#pitch -3\r\n\
#fade 10\r\n#fade 2 4\r\n#pan -5\r\n#pitch 2 1\r\n#pan 2 9\r\n#sprite Art\\none.pcx\r\n\
#comment x\r\n#ok_text Yes\r\n#cancel_text No\r\n#advisor 2\r\n##not a word\r\n\
#unknown word\r\nAfter\r\n#NEXT\r\n";

static SCRIPT: OnceLock<HashMap<&'static [u8], Vec<u8>>> = OnceLock::new();

fn rstrip_cr(line: &[u8]) -> &[u8] {
    let end = line.iter().rposition(|c| *c != b'\r').map_or(0, |e| e + 1);
    &line[..end]
}

/// Reads the install's Text\script.txt for the reader's states: its sections of SCRIPT_KEYS.
fn script_text(game_dir: &Path, _data: &Path) {
    let mut out = HashMap::new();
    if let Ok(data) = std::fs::read(game_dir.join("Conquests").join("Text").join("script.txt")) {
        let lines: Vec<&[u8]> = data.split(|c| *c == b'\n').collect();
        for key in SCRIPT_KEYS {
            let mut head = b"#".to_vec();
            head.extend_from_slice(key);
            if let Some(k) = lines.iter().position(|line| rstrip_cr(line) == head) {
                let mut end = k + 1;
                while end < lines.len() && !(lines[end].first() == Some(&b'#') && lines[end].get(1).is_some_and(|c| c.is_ascii_uppercase())) {
                    end += 1;
                }
                let mut section = lines[k..(end + 1).min(lines.len())].join(&b"\n"[..]);
                section.push(b'\n');
                out.insert(key, section);
            }
        }
    }
    SCRIPT.set(out).ok().expect("the script is read once a run");
}

/// The lines of the section `key` names that the global text reader's stub gives (TEXT_LINES), after
/// the section's key line: the install's script's or ALL_WORDS', through the next section's key line, or
/// now and then cut short where the file ends.
fn script_lines(cx: &mut Cx, key: Option<&[u8]>) -> R<()> {
    let text: &[u8] = match key {
        Some(b"ALL_WORDS") => ALL_WORDS,
        Some(k) => SCRIPT.get().unwrap().get(k).map_or(&[], |s| s.as_slice()),
        None => &[],
    };
    let split: Vec<&[u8]> = text.split(|c| *c == b'\n').collect();
    let mut lines: Vec<&[u8]> = if split.len() > 2 { split[1..split.len() - 1].iter().map(|l| rstrip_cr(l)).collect() } else { Vec::new() };
    if !lines.is_empty() && cx.rng.random() < 0.1 {
        let cut = cx.rng.randrange_to(lines.len() as i64) as usize;
        lines.truncate(cut);
    }
    text_lines(cx, &lines)
}

/// The install's script's lines of the section `key` names, or none, which section_lines gives.
pub fn install_section(key: &[u8]) -> Vec<Vec<u8>> {
    let text: &[u8] = SCRIPT.get().unwrap().get(key).map_or(&[], |s| s.as_slice());
    let split: Vec<&[u8]> = text.split(|c| *c == b'\n').collect();
    if split.len() > 2 { split[1..split.len() - 1].iter().map(|l| rstrip_cr(l).to_vec()).collect() } else { Vec::new() }
}

/// `lines` as the lines the global text reader's stub gives (TEXT_LINES) after a section's key line.
pub fn text_lines<L: AsRef<[u8]>>(cx: &mut Cx, lines: &[L]) -> R<()> {
    let mut at_lines = 0;
    if !lines.is_empty() {
        let data: Vec<u8> = lines.iter().flat_map(|x| x.as_ref().iter().copied().chain([0])).collect();
        at_lines = place(cx, data.len() as i64)?;
        cx.st.write(at_lines, &data);
    }
    cx.st.write(TEXT_LINES, &d(at_lines));
    cx.st.write(TEXT_LEFT, &d(lines.len() as i64));
    let line = place(cx, 0x204)? + 4;
    let mut mark = d(SCRIPT_LINE_MARK).to_vec();
    mark.push(0);
    cx.st.write(line - 4, &mark);
    cx.st.write(TEXT_LINE_AT, &d(line));
    Ok(())
}

/// A button whose surface is a drawing surface (8 by 8), drawn by one of its ways: pictures of its
/// states (blended through an alpha sprite over a canvas, or not), fills of its states' colours, the nine
/// pieces of a frame, or frame lines; its text or none.
fn control_drawn(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let obj = control(cx, edge, true)?;
    let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
    let bytes = read(cx, surface + 4, 0x2B8 - 4);
    cx.st.write(obj + 0x278, &bytes);
    // Its jgl surface's rectangle (8 by 8), its state and its clip's restore (slots 0xd0, 0xc0, 0xc4).
    let jgl = word(cx, surface + 4);
    let slots = word(cx, jgl);
    let (state, restore) = (entry(cx, "control_surface_state"), entry(cx, "thiscall0"));
    cx.st.write(slots + 0xC0, &words(&[state, restore]));
    let rect = entry(cx, "control_rect_8x8");
    cx.st.write(slots + 0xD0, &d(rect));
    cx.st.write(obj + 0x9C, &d(0));
    let parent = word(cx, obj + 0x130);
    write_table(cx, parent, &[(0x14, "control_parent_draws_text"), (0xC4, "thiscall2")])?;
    cx.st.write(parent + 0x9C, &d(cx.rng.choice(&[0, 0x1000])));
    let way = match edge {
        Some(e) => (e % 4) as i64,
        None => cx.rng.randrange_to(4),
    };
    let mut tables = vec![0u8; 0x6D4 - 0x63C];
    fn put(tables: &mut [u8], at: usize, k: usize, v: i64) {
        pack_into("<I", tables, at - 0x63C + 4 * k, &[v]);
    }
    for k in 0..3 {
        let some = cx.rng.randrange_to(256);
        put(&mut tables, 0x63C, k, cx.rng.choice(&[0xFFFFFFFF, some]));
        let picture = if way == 0 && cx.rng.random() < 0.9 { drawing::value_int(cx, "drawing-sprite", None)? } else { 0 };
        put(&mut tables, 0x654, k, picture);
        // A state's fill (0x00600640 reads it as a description of pieces): one without any.
        let mut fill = 0;
        if way == 1 {
            fill = place(cx, 0x40)?;
            cx.st.write(fill, &[0; 0x40]);
        }
        put(&mut tables, 0x648, k, fill);
        for at in [0x668, 0x674, 0x680, 0x68C, 0x698, 0x6A4, 0x6B0, 0x6BC, 0x6C8] {
            let piece = if way == 2 && (at == 0x698 || cx.rng.random() < 0.85) { drawing::value_int(cx, "drawing-sprite", None)? } else { 0 };
            put(&mut tables, at, k, piece);
        }
    }
    let alpha = if way == 0 && cx.rng.random() < 0.5 { drawing::value_int(cx, "drawing-sprite", None)? } else { 0 };
    let canvas = if alpha != 0 { drawing::value_int(cx, "drawing-surface", None)? } else { 0 };
    pack_into("<II", &mut tables, 0x660 - 0x63C, &[alpha, canvas]);
    cx.st.write(obj + 0x63C, &tables);
    cx.st.write(obj + 0x5EC, &pack("<ii", &[1, 1]));
    let styles = [
        cx.rng.choice(&[0x80000000, 0x80007BFF]),
        cx.rng.choice(&[0x80000000, 0x80007BFF]),
        cx.rng.choice(&[0, 1, 2]),
        cx.rng.choice(&[0xFFFFFFFF, 0x80000000]),
    ];
    cx.st.write(obj + 0x600, &pack("<IIiI", &styles));
    cx.st.write(obj + 0x634, &pack("<i", &[cx.rng.choice(&[-1, -1, 0, 1, 2])]));
    let text: &[u8] = cx.rng.choice(&[&b""[..], b"OK", b"A rather longer button text"]);
    let at = if cx.rng.random() < 0.8 { string(cx, text)? } else { 0 };
    cx.st.write(obj + 0x5F4, &d(at));
    Ok(obj)
}

/// `engine-regions-tip` and its neighbours: the table's entries with tooltips (or some without), the
/// hover noted or none, an owner or none yet, and its font or the default. The timer shows the tooltip
/// of an entry the hover found: the table has one then.
fn regions_tip(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    let shown = base == "engine-regions-tip-shown";
    let (address, count) = loop {
        let map_edge = edge.map(|e| [1, 2, 6, 7, 3, if shown { 1 } else { 0 }][e]);
        let address = regions(cx, map_edge, Regions::Plain)?;
        let count = signed(cx, address + 0x58);
        if count != 0 || !shown {
            break (address, count);
        }
    };
    let entries = word(cx, address + 0x50);
    for i in 0..count {
        let text: &[u8] = cx.rng.choice(&[&b"Tooltip\0"[..], b"\0", b"A longer tooltip of a link\0"]);
        let tip = if edge == Some(1) || cx.rng.random() < 0.8 { place(cx, text.len() as i64)? } else { 0 };
        if tip != 0 {
            cx.st.write(tip, text);
        }
        cx.st.write(entries + 0x20 * i + 0x1C, &d(tip));
    }
    let owner = if edge != Some(5) && (edge.is_some() || cx.rng.random() < 0.9) { engine_windows::value_int(cx, "window-tree", None)? } else { 0 };
    let font = if cx.rng.random() < 0.5 { place(cx, 0x40)? } else { 0 };
    if font != 0 {
        let bytes = cx.rng.randbytes(0x40);
        cx.st.write(font, &bytes);
    }
    let hover = if edge == Some(0) || edge == Some(3) || edge.is_none() && cx.rng.random() < 0.4 {
        (-1, -1)
    } else if count != 0 {
        let pair = read(cx, entries + 0x14, 8);
        (unpack1("<i", &pair, 4), unpack1("<i", &pair, 0))
    } else {
        (-1, -1)
    };
    let stale = cx.rng.getrandbits(32);
    let (colour, shadow) = (cx.rng.choice(&[-1, 0, 0x00FFFFFF]), cx.rng.choice(&[0, 0x00C0C0C0]));
    cx.st.write(address + 4, &pack("<iiIIIiI", &[hover.0, hover.1, owner, font, stale, colour, shadow]));
    let kind = if base == "engine-regions-hover" { "timer-start-window" } else { "engine-timer" };
    let bytes = timer(cx, kind)?;
    cx.st.write(address + 0x20, &bytes);
    keys(cx).regions_count = count;
    Ok(address)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "engine-regions-tip" | "engine-regions-tip-shown" | "engine-regions-hover" => int(regions_tip(cx, base, edge)?),
        "engine-region-index" => {
            // The hover's timer passes the index hover found.
            let count = keys(cx).regions_count;
            if count == 0 {
                return int(0);
            }
            int(match edge {
                Some(e) => [0, count - 1, count / 2][e],
                None => cx.rng.randrange_to(count),
            })
        }
        "control-list-part-full" => {
            // A list part as a box or a popup's choices leave it: its rows, their arena (its own of
            // allocation_bytes, an owner's, or the heap's), its bounds set or not.
            let address = engine_list_controls::value(cx, "control-list-part", edge.map(|e| e % 4))?.int();
            let arena_at = engine_list_controls::arena(cx, edge.map(|e| e % 4))?;
            let arena = read(cx, arena_at, 0x18);
            let size = unpack1("<i", &arena, 0x10);
            let mode = match edge {
                Some(e) => (e % 3) as i64,
                None => cx.rng.randrange_to(3),
            };
            let external = if mode == 2 { engine_list_controls::arena(cx, None)? } else { 0 };
            let allocation = match mode {
                0 if size != 0 => size,
                0 => cx.rng.choice(&[0, -1]),
                1 => 0,
                _ => -1,
            };
            if allocation > 0 && (edge == Some(5) || edge.is_none() && cx.rng.random() < 0.1) {
                // The heap without room for the rows' arena.
                cx.ctx.allocation_limit = Some(0);
            }
            let flags = cx.rng.choice(&[0, 3, 4, 7]);
            let mut bytes = arena;
            bytes.extend_from_slice(&pack("<IiI", &[external, allocation, flags]));
            cx.st.write(address + 4, &bytes);
            cx.st.write(address + 0xC0 + 0x18, &d(external));
            int(address)
        }
        "control-list-live-defaults" => {
            // Before the startup's setters (zeros), and after them.
            if edge == Some(0) {
                return Ok(Val::Bytes(whole(&[0; 0x28])));
            }
            let fonts = [
                drawing::value_int(cx, "drawing-font", None)?,
                drawing::value_int(cx, "drawing-font-or-null", None)?,
                drawing::value_int(cx, "drawing-font-or-null", None)?,
            ];
            let b0 = match edge {
                Some(e) => LIST_B0[e - 1],
                None => cx.rng.choice(&LIST_B0),
            };
            Ok(Val::Bytes(whole(&pack("<iiI3I4I", &[0, 0, 0, fonts[0], fonts[1], fonts[2], b0, b0, 0, 0xFFFFFFFF]))))
        }
        "control-list-text" => {
            // popup_add_choice passes its callers' text, which the code does not test for none.
            if edge == Some(3) || edge.is_none() && cx.rng.random() < 0.1 {
                return int(0);
            }
            let text: &[u8] = match edge {
                Some(e) => [&b""[..], b"Choice", b"A choice of a popup, longer"][e],
                None => cx.rng.choice(&[&b"Yes"[..], b"No", b"Choice text", b""]),
            };
            int(string(cx, text)?)
        }
        "control-list-rect" => {
            // The callers pass their own arguments' rectangle (0x00423660, 0x004256c0, 0x00628db0),
            // not tested for none.
            if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.1 {
                return int(0);
            }
            int(engine_rect(cx, None)?)
        }
        // The part as its methods take it (the grid plus 0x658, what the thunks leave) and as its
        // vtable's thunk is entered (its place).
        "control-grid" => int(grid(cx, edge)?),
        "control-grid-form" => int(grid(cx, edge)? + 0xE0),
        "control-grid-part" => int(grid(cx, edge)? + 0x658),
        "control-grid-vpart" => int(grid(cx, edge)? + GRID_PART),
        "control-grid-names" => int(grid(cx, edge)? + 0x78 + 0x28),
        "control-list-box-shell" => {
            // A box as its class's constructor finds it: of operator new's for a complete one, or
            // inside the choices, its vbtable the choices' and its bases made.
            let complete = edge == Some(0) || edge.is_none() && cx.rng.random() < 0.5;
            keys(cx).list_box_complete = complete as i64;
            if complete {
                let obj = place(cx, 0x6D8)?;
                let bytes = cx.rng.randbytes(0x6D8);
                cx.st.write(obj, &bytes);
                return int(obj);
            }
            int(list_box(cx, None)?)
        }
        "control-list-box-complete" => int(keys(cx).list_box_complete),
        // The destructor's body is entered at the form (+0x64).
        "control-list-box-form" => int(list_box(cx, edge)? + 0x64),
        "control-grid-parent" => {
            // The window the choices are attached in; its callers' (the list part's attach slot) are
            // not tested for none.
            if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.1 {
                return int(0);
            }
            int(engine_windows::value_int(cx, "window-tree", None)?)
        }
        "control-grid-picture" => {
            if edge == Some(0) {
                return int(0);
            }
            int(drawing::value_int(cx, "drawing-sprite", None)?)
        }
        "control-grid-index" => {
            // A picture's index, as the grid's own code passes them (0 to the count less one; the
            // arrows' and the clicks' results), and its seek's from the end.
            let n = keys(cx).grid_ids.len() as i64;
            int(edge_or_choice(cx, edge, &[0, n - 1, n / 2, -1, n]) & M32)
        }
        "control-grid-id" => {
            let mut choices = keys(cx).grid_ids.clone();
            choices.push(choices.iter().copied().max().unwrap_or(0) + 1);
            int(wrapped_or_choice(cx, edge, &choices) & M32)
        }
        "control-popup-drawn" => {
            // A popup with its window's drawing surface (+0x11c), whose jgl surface's rectangle is 8
            // by 8, its border and its picture or none.
            let obj = popup(cx, edge, &[])?;
            let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
            let jgl = word(cx, surface + 4);
            let slots = word(cx, jgl);
            let rect = entry(cx, "control_rect_8x8");
            cx.st.write(slots + 0xD0, &d(rect));
            let picture = if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.2 { 0 } else { drawing::value_int(cx, "drawing-sprite", None)? };
            cx.st.write(obj + 0x11C, &d(surface));
            cx.st.write(obj + 0x13D4, &d(picture));
            cx.st.write(obj + 0x194, &pack("<i", &[cx.rng.choice(&[0, 1, 2])]));
            int(obj)
        }
        "control-popup-or-null" => {
            let none = edge == Some(0) || edge.is_none() && cx.rng.random() < 0.1;
            let v = if none { 0 } else { popup(cx, edge, &[])? };
            Ok(Val::Bytes(whole(&d(v))))
        }
        "control-popup" => int(popup(cx, edge, &[])?),
        "control-popup-full" => int(popup_full(cx, edge, &[])?),
        "control-popup-laid" => int(popup_laid(cx, edge)?),
        "control-popup-flags" => {
            // popup_begin's flags: its callers' (0, 2, 0x40, 0x42) and those the popup's script reader
            // (0x00610df0) passes on from the callers of the popup's slot 0x170 where they lack 0x80
            // (Popup's flags; popup_set_text_key's 0, 0x40, 0x44, popup_form_set_text's 0x41, 0x4000,
            // 0x1200000), with the bits begin tests.
            const CHOICES: [i64; 12] = [0, 2, 0x40, 0x42, 0x44, 0x41, 0x4000, 0x1200000, 0x100000, 0x1000, 0x40000, 0x100004];
            int(match edge {
                Some(e) => CHOICES[e],
                None => {
                    let flags = cx.rng.choice(&CHOICES);
                    flags | cx.rng.choice(&[0, 0, 1, 4, 0x1000, 0x40000, 0x100000])
                }
            })
        }
        "control-popup-script" => {
            // A popup as the game has it before it reads a script into it, and the text parameters
            // that the script's lines take.
            engine_text::parameters(cx)?;
            int(popup_full(cx, edge, &[(0x1AC, "popup_script_word")])?)
        }
        // The script: the game's (script_path, which script_set_path fills with Text\\script.txt along
        // the search path).
        "control-script-file" => int(string(cx, b"text\\script.txt")?),
        "control-script-key" => {
            // Sections of the install's script, with the words the reader knows (REALLYQUIT's #wave,
            // DISORDER_REPORT's #itemindex, MOVE_AHEAD_PONY's #listbox and #button, END_GAME_LIMITS'
            // #ok_text and #cancel_text, CUSTOMNAMES' #x, #xs and #caption, PREFS' #y and #itemlist,
            // CONFIRM_ABANDON_CITY's #active, MYSTERIOUS' #advisor), one that the script does not have,
            // and none.
            let mut keys_list: Vec<Option<&[u8]>> = SCRIPT_KEYS.iter().map(|k| Some(*k)).collect();
            keys_list.push(Some(b"ALL_WORDS"));
            keys_list.push(Some(b"NO_SUCH_SECTION"));
            keys_list.push(None);
            let key = match edge {
                Some(e) => keys_list[e % keys_list.len()],
                None => {
                    keys_list.pop();
                    keys_list.extend([Some(&b"ALL_WORDS"[..]); 4]);
                    cx.rng.choice(&keys_list)
                }
            };
            script_lines(cx, key)?;
            int(match key {
                None => 0,
                Some(k) => string(cx, k)?,
            })
        }
        "control-script-choice" => {
            // The default choice: none (-1) from most callers, or an id.
            int(match edge {
                Some(e) => [-1, 0, 1, 5][e],
                None => cx.rng.choice(&[-1, -1, 0, 1, 2, 5]),
            } & M32)
        }
        "control-script-text" => {
            // A text field's default text, or none.
            if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.6 {
                return int(0);
            }
            int(string(cx, b"Default")?)
        }
        "control-script-flags" => {
            // Popup's flags as the callers of the slot pass them (0, 0x40, 0x44, 0x41, 0x4000,
            // 0x1200000), with the kinds' 1, 2 and 4, owner's 0x100000 and keep's 0x80. Where it keeps
            // what the popup has (0x80), the global text reader's open (a stub) is the first call whose
            // result the state's queue gives: the section is there (0) mostly.
            const CHOICES: [i64; 10] = [0, 0x40, 0x44, 0x41, 0x4000, 0x1200000, 0x80, 0xC0, 0x100000, 0x42];
            let flags = match edge {
                Some(e) => CHOICES[e],
                None => {
                    let f = cx.rng.choice(&CHOICES);
                    f | cx.rng.choice(&[0, 0, 1, 2, 4, 0x80, 0x80])
                }
            };
            if flags & 0x80 != 0 && cx.rng.random() < 0.9 {
                cx.ctx.first_results = vec![0];
            }
            int(flags)
        }
        "control-script-frame" => {
            // The frame: none, or a screen's window (0x00507600 passes its own).
            if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.7 {
                return int(0);
            }
            int(engine_windows::value_int(cx, "window-tree", None)?)
        }
        "control-heap-text" | "control-heap-text-set" => {
            // A text its callers pass, which the setters test for none and copy to the heap, which may
            // have no room; none where a caller may pass none (the label lookup's 0 past its table),
            // and the -set texts of callers that pass a buffer of their own.
            let mut edge = edge;
            if base == "control-heap-text-set" {
                edge = edge.map(|e| e + 1);
            } else if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.1 {
                return int(0);
            }
            if edge == Some(1) || edge.is_none() && cx.rng.random() < 0.05 {
                cx.ctx.allocation_limit = Some(0);
            }
            let text: &[u8] = match edge {
                Some(e) => [&b""[..], b"", b"OK", b"A longer text of a popup"][e],
                None => cx.rng.choice(&[&b"Yes"[..], b"No", b"Cancel", b""]),
            };
            int(string(cx, text)?)
        }
        "control-script-path" => {
            // Its callers' folders (0x0054d3c9, 0x0054d42b): what the scenario's resolver gives, its
            // own buffer (civ3/game/paths.cpp), never none; built from the install's paths, not
            // bounded, as long as it allows.
            let path: Vec<u8> = match edge {
                Some(0) => Vec::new(),
                Some(1) => b"Text\\".to_vec(),
                Some(2) => vec![b'x'; 0x4F],
                Some(_) => vec![b'x'; 0x50],
                None => cx.rng.choice(&[&b"Conquests\\Text\\"[..], b"Text\\", b"C:\\Civ3\\Conquests\\Text\\"]).to_vec(),
            };
            int(string(cx, &path)?)
        }
        "control-popup-label" => {
            // The default label, a copy of the heap (startup_init's), or none yet.
            let v = if edge == Some(0) || edge.is_none() && cx.rng.random() < 0.3 { 0 } else { string(cx, b"OK")? };
            Ok(Val::Bytes(whole(&d(v))))
        }
        "control-scroll-bar-drawn" => {
            // A bar whose form surface is a drawing surface (8 by 8), with its thumb's and track's
            // pictures or none, and its frames.
            let obj = scroll_bar(cx, edge)?;
            let surface = drawing::value_int(cx, "drawing-surface-live", None)?;
            let bytes = read(cx, surface + 4, 0x2B8 - 4);
            cx.st.write(obj + 0x278, &bytes);
            let mut pictures = [0; 2];
            for p in &mut pictures {
                if cx.rng.random() >= 0.3 {
                    *p = drawing::value_int(cx, "drawing-sprite", None)?;
                }
            }
            cx.st.write(obj + 0x5D8, &words(&pictures));
            let bits = cx.rng.getrandbits(32);
            let state = cx.rng.choice(&[0, 1, 2]);
            let (first, second) = (cx.rng.choice(&[0x80000000, 0x80007BFF]), cx.rng.choice(&[0x80000000, 0x80007BFF]));
            cx.st.write(obj + 0x5C4, &words(&[bits, state, first, second]));
            cx.st.write(obj + 0x9C, &d(0));
            int(obj)
        }
        "control-scroll-bar" => int(scroll_bar(cx, edge)?),
        "control-scroll-parent" => int(engine_windows::value_int(cx, "window-tree", edge)?),
        // The keys the list boxes pass on: the pages, End, Home and others.
        "control-scroll-key" => int(edge_or_choice(cx, edge, &[0x21, 0x22, 0x23, 0x24, 0x26, 0x0D])),
        // The arrows' ids, 1 and 2, and the repeat's other directions none.
        "control-scroll-step" => int(match edge {
            Some(e) => [1, 2, 0][e],
            None => cx.rng.choice(&[1, 2]),
        }),
        "control-scroll-point" => {
            // A point in the bar's own coordinates: before, on and after the thumb, and off the bar
            // during a drag.
            let bar = keys(cx).scroll_bar;
            let (near, far) = if bar.across { (bar.thumb[0], bar.thumb[2]) } else { (bar.thumb[1], bar.thumb[3]) };
            let points = [near - 1, near, (near + far).div_euclid(2), far, far + 1, -5];
            int(edge_or_choice(cx, edge, &points) & M32)
        }
        "control-scroll-style" => int(edge_or_choice(cx, edge, &[0, 1, 2, 3])),
        "control-scroll-id" => int(match edge {
            Some(e) => [0, 1, 7][e],
            None => cx.rng.randrange_to(8),
        }),
        "engine-control-part" => int(control(cx, edge, false)? + 0x274),
        "engine-control-drawn" => int(control_drawn(cx, edge)?),
        "engine-control-styled" => {
            // Its surface a drawing surface, whose palette and styles the setters change.
            let obj = control(cx, edge, false)?;
            let surface = drawing::value_int(cx, "drawing-surface", edge)?;
            let bytes = read(cx, surface + 4, 0x2B8 - 4);
            cx.st.write(obj + 0x278, &bytes);
            int(obj)
        }
        "engine-control" => int(control(cx, edge, false)?),
        "engine-control-input" => int(control(cx, edge, true)?),
        // A point over the control or off it, in its own coordinates.
        "engine-control-pointer" => int(edge_or_choice(cx, edge, &[0, 5, 19, 20, -1, 300]) & M32),
        // Its only writers: the left press's routing sets 1 (0x00608a91), the right press's 0 (0x00608c1a).
        "engine-control-ui-pressed" => int(edge_or_randrange(cx, edge, 2) as i64),
        "engine-control-ui-hook" => {
            let hook = entry(cx, "cdecl0");
            int(edge_or_choice(cx, edge, &[0, hook]))
        }
        "engine-control-state" | "engine-control-event" => int(edge_or_randrange(cx, edge, 3) as i64),
        "engine-region-owner" => int(engine_windows::value_int(cx, "window-tree", edge)?),
        _ => panic!("engine_control_parts: no kind {base}"),
    }
}

/// The control grid's guests.
fn grid_guests() -> Vec<&'static str> {
    join(&[LIST_PART, drawing::GUEST_NAMES, drawing::GUEST_NAMES, engine_windows::TREE, &["thiscall1", "control_grid_draw_hook"]])
}

fn control_guests() -> Vec<&'static str> {
    join(&[engine_windows::LIFETIME, engine_windows::TIMER_GUESTS, &["thiscall2", "cdecl1", "control_surface_rect", "control_parent_pressed"]])
}

fn kinds() -> Vec<KindDecl> {
    let tip = join(&[engine_windows::TREE, engine_windows::TIMER_GUESTS]);
    let control = control_guests();
    let d3 = drawing::GUEST_NAMES;
    let surface_size: &[&'static str] = &["thiscall4", "control_surface_width", "control_surface_height", "control_surface_area"];
    let grid = grid_guests();
    let shell: &[&'static str] = &["thiscall0", "thiscall1", "thiscall2", "cdecl1"];
    let popup_full = join(&[LIST_PART, &["window_detach_bar"]]);
    let popup_script = join(&[&popup_full, &["popup_script_word"]]);
    let popup_laid = join(&[LIST_PART, &engine_surface_text::guests(), &["popup_own_background"]]);
    let mut out = vec![
        kind("engine-regions-tip", 6, &tip),
        kind("engine-regions-tip-shown", 6, &tip),
        kind("engine-regions-hover", 6, &tip),
        KindDecl::new("engine-region-index", 3),
        kind("engine-region-owner", 4, engine_windows::TREE),
        kind("control-list-part-full", 6, LIST_PART),
        kind("control-list-live-defaults", 3, d3),
        KindDecl::new("control-list-text", 4),
        KindDecl::new("control-list-rect", 3),
        kind("engine-control", 8, &control),
        kind("engine-control-input", 8, &control),
        kind("engine-control-styled", 4, &join(&[&control, d3])),
        kind("engine-control-drawn", 8, &join(&[&control, d3, d3, &["control_parent_draws_text", "control_rect_8x8", "control_surface_state"]])),
        kind("engine-control-part", 2, &control),
        KindDecl::new("engine-control-pointer", 6),
        KindDecl::new("engine-control-ui-pressed", 2),
        kind("engine-control-ui-hook", 2, &["cdecl0"]),
        KindDecl::new("engine-control-state", 3),
        KindDecl::new("engine-control-event", 3),
        kind("control-scroll-bar", 8, &join(&[&control, surface_size])),
        kind("control-scroll-bar-drawn", 6, &join(&[&control, d3, d3, surface_size])),
        kind("control-scroll-parent", 2, engine_windows::TREE),
    ];
    const PLAIN: [(&str, i64); 5] = [
        ("control-scroll-key", 6), ("control-scroll-step", 3), ("control-scroll-point", 6), ("control-scroll-style", 4), ("control-scroll-id", 3),
    ];
    out.extend(PLAIN.iter().map(|(b, e)| KindDecl::new(b, *e)));
    out.extend([
        kind("control-popup", 4, LIST_PART),
        kind("control-popup-or-null", 3, LIST_PART),
        kind("control-popup-drawn", 4, &join(&[LIST_PART, d3, d3, &["control_rect_8x8"]])),
        KindDecl::new("control-popup-label", 2),
        KindDecl::new("control-script-path", 4),
        KindDecl::new("control-heap-text", 4),
        KindDecl::new("control-heap-text-set", 3),
        kind("control-grid", 6, &grid),
        kind("control-grid-form", 4, &grid),
        kind("control-grid-part", 4, &grid),
        kind("control-grid-names", 3, &grid),
        kind("control-grid-picture", 2, &grid),
        kind("control-grid-vpart", 4, &grid),
        kind("control-grid-parent", 3, &grid),
        kind("control-list-box-shell", 2, shell),
        kind("control-list-box-form", 4, shell),
        KindDecl::new("control-list-box-complete", 1),
        KindDecl::new("control-grid-index", 5),
        KindDecl::new("control-grid-id", 3),
        kind("control-popup-full", 8, &popup_full).wide(),
        KindDecl::new("control-popup-flags", 12),
        kind("control-popup-laid", 8, &popup_laid).wide(),
        kind("control-popup-script", 8, &popup_script).wide(),
        KindDecl::new("control-script-file", 1),
        KindDecl::new("control-script-key", 13),
        KindDecl::new("control-script-choice", 4),
        KindDecl::new("control-script-text", 2),
        KindDecl::new("control-script-flags", 10),
        kind("control-script-frame", 2, engine_windows::TREE),
    ]);
    out
}

pub fn module() -> Module {
    let mut m = civ3_gen_engine::common::module("engine_control_parts", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_control_parts", callbacks: callbacks(), ..Contribution::default() });
    m.init = Some(script_text);
    m
}

/// `control-grid-input` and the kinds of engine_leftovers' that need the grid.
pub fn grid_input_module() -> Module {
    let inputs = civ3_gen_engine::common::distinct(&join(&[&grid_guests(), &["cdecl1"]]));
    let others = engine_leftovers::guests();
    let kinds = vec![
        kind("control-grid-input", 6, &inputs),
        kind("control-grid-input-v", 3, &inputs),
        kind("control-grid-input-vpart", 3, &inputs),
        kind("control-grid-x", 1, &others),
        kind("control-grid-y", 1, &others),
        kind("control-grid-key", 12, &others),
    ];
    civ3_gen_engine::common::module("engine_leftovers_grid", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        engine_leftovers::grid_value(cx, k.base, edge, make_grid)
    })
}

/// `drawing-run-lists`, engine_surface_text's kind that needs the picker.
pub fn run_lists_module() -> Module {
    let g = join(&[&engine_surface_text::guests(), engine_picker::GUESTS]);
    civ3_gen_engine::common::module("engine_surface_text_lists", vec![kind("drawing-run-lists", 4, &g)], |cx, k: &Kind, _edge| {
        begin(cx, k);
        run_lists(cx, |cx| engine_picker::picker(cx, None, true))
    })
}

/// The popup's choices for their dispatch to the chosen control (civ3/ui/popup_choices_dispatch.cpp):
///
/// - popup-choices-chosen-form, -part: the choices, `this` their form or their list part, of one of the
///   kinds popup_choices_set_kind stores (the check box 1, the list box 2, the text field 4, the
///   picture grid 8, the radio list 16, or none, 0), with the chosen control as its own tests make
///   it: the picture grid as the choices fill it (`control-grid-input`'s, at +0xa0), the others as
///   engine_check_box's choices make them, the list box with what its input reads
///   (engine_choice_draw::list_box_complete) and its parent; the form's and the list part's
///   vtordisps 0, as the choices' constructor sets them (0x00619266, 0x00619270), and the form's
///   vtable's redraw (0x124), which the controls' input calls;
/// - popup-choices-chosen-x, -y: a point for the pointer's slots, the grid's in or past its cells;
/// - popup-choices-chosen-key: a key, the grid's or any.
struct Chosen(i64);

fn chosen(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    if let Some(c) = cx.ctx.get::<Chosen>() {
        return Ok(c.0);
    }
    let kind = edge_or_choice(cx, edge, &[1, 2, 4, 8, 16, 0]);
    let a = if kind == 8 {
        let form = match engine_leftovers::grid_value(cx, "control-grid-input", None, make_grid)? {
            Val::Int(v) => v,
            _ => unreachable!(),
        };
        let a = form - 0xE0 - GRID_AT;
        // The choices' list's vbptr, which leads the focus's move to their form.
        let (at, vb) = crate::ui_parts::CHOICES_VBTABLES[0];
        let t = place(cx, 12)?;
        cx.st.write(t, &words(&vb));
        cx.st.write(a + at, &d(t));
        a
    } else {
        let a = crate::engine_check_box::choices_of(cx, kind)?;
        let vtable = table(cx, &[(0x124, "thiscall0")])?;
        cx.st.write(a + 0x20C, &d(vtable));
        let n = cx.ctx.get::<crate::engine_check_box::Ids>().map_or(0, |ids| ids.0.len() as i64);
        if kind == 1 || kind == 16 {
            // What engine_check_box's make writes of the shared list part beyond the rows: the marks,
            // the place and size its attach makes its window at, and its fonts and styles.
            let part = a + 0x784;
            let marks = if n != 0 { cx.rng.getrandbits(n as u32) } else { 0 };
            cx.st.write(part + 0xF0, &d(marks));
            cx.st.write(part + 0xF8, &d(0));
            cx.st.write(part + 0x28, &words(&[0, 0]));
            for k in 0..3 {
                let f = if k == 0 { drawing::value_int(cx, "drawing-font", Some(2))? } else { 0 };
                cx.st.write(part + 0x74 + 4 * k, &d(f));
                for (at, v) in [(0x80, 0x80000000), (0x8C, -1), (0x98, 1), (0xA4, 1)] {
                    cx.st.write(part + at + 4 * k, &d(v));
                }
            }
        }
        if kind == 1 {
            crate::engine_check_box_form::shown_at(cx, None, a + 0x84, a + 0x20C, a + 0x784)?;
        }
        if kind == 16 {
            crate::engine_choice_draw::drawn_at(cx, a + 0x20C, a + 0x784, true, n)?;
        }
        if kind == 4 {
            // The text field's parts (its window's controls), as engine_window_parts' text-field-form
            // makes them: up to ten pointers 0x88 before its form part (the choices' +0x208), each
            // a part whose vtable's refresh (0xf0) its own refresh calls.
            let vt = table(cx, &[(0xF0, "thiscall1")])?;
            let count = cx.rng.randrange_to(11);
            for i in 0..10 {
                let mut part = 0;
                if i < count && cx.rng.randrange_to(4) != 0 {
                    part = place(cx, 4)?;
                    cx.st.write(part, &d(vt));
                }
                cx.st.write(a + 0x208 - 0x88 + 4 * i, &d(part));
            }
        }
        if kind == 2 {
            // The list box's own vtable (the choices'), whose slot 0 its paint calls, as
            // engine_list_box's.
            let own = table(cx, &[(0, "thiscall1")])?;
            cx.st.write(a, &d(own));
            // Its callbacks of a selected row (on_select, 0x58) and of a chosen one (0x5c), none or
            // one, and its form's slots that its input calls, as engine_list_box's.
            for at in [0x58, 0x5C] {
                let hook = if cx.rng.random() < 0.5 { entry(cx, "cdecl1") } else { 0 };
                cx.st.write(a + at, &d(hook));
            }
            let form_vtable = table(cx, &crate::ui_parts::slots_with(&[(0x124, "thiscall0")], crate::engine_list_box::FORM_SLOTS))?;
            cx.st.write(a + 0x20C, &d(form_vtable));
            if cx.rng.random() < 0.8 {
                // As engine_list_box's: a parent, now and then with a holder of its focus.
                let parent = place(cx, 0x274)?;
                write_table(cx, parent, crate::engine_list_box::PARENT_SLOTS)?;
                let mut holder = 0;
                if cx.rng.random() < 0.6 {
                    holder = place(cx, 4)?;
                    write_table(cx, holder, &[(0x1C, "thiscall0")])?;
                }
                cx.st.write(parent + 0x94, &d(holder));
                cx.st.write(parent + 0x9C, &d(cx.rng.choice(&[0, 0x1000, 0x1234])));
                cx.st.write(parent + 0x98, &d(holder));
                cx.st.write(a + 0x20C + 0x130, &d(parent));
            } else {
                cx.st.write(a + 0x20C + 0x130, &d(0));
            }
            // The list part's layout, as ui_parts' list_box_bytes gives a list box's: its place, its
            // columns and the rows a column shows (the paint and the press divide by them).
            let part = a + 0x784;
            let columns = cx.rng.choice(&[1, 1, 2, 3]);
            for (at, v) in [
                (0x28, cx.rng.randrange(0, 200)),
                (0x2C, cx.rng.randrange(0, 200)),
                (0x30, cx.rng.choice(&[0, 16, 40, 200, 400])),
                (0x34, cx.rng.randrange(100, 400)),
                (0x38, cx.rng.choice(&[0, 8, 24, 300])),
                (0x58, columns),
                (0x5C, cx.rng.randrange(1, 5)),
            ] {
                cx.st.write(part + at, &d(v));
            }
            // Its rows, the shared list part's.
            crate::engine_list_box::set_rows(cx, n);
            // The selected row, which the completion sets where there are rows: in a list of none, none
            // or 0, as ui_parts' list_box_bytes gives it.
            if n == 0 {
                let selected = cx.rng.choice(&[-1, 0]);
                cx.st.write(a + 0x784 + 0xF0, &d(selected));
            }
            crate::engine_choice_draw::list_box_complete(cx, a, 0x20C, 0x784, &[])?;
        }
        a
    };
    cx.st.write(a + 0x204, &words(&[kind, 0]));
    cx.st.write(a + 0x780, &d(0));
    cx.ctx.set(Chosen(a));
    Ok(a)
}

/// The choices for the focus's move to the next window (slot 0x12c): their form, the window the move
/// reads (the list's vbtable at +4 and the text field's at +0x17c lead there), as engine_windows'
/// focus ring makes a window, a window with a ring of controls or one of its controls (whose own ring
/// is empty), with its ring's pointers to it; for the text field's own move, the ring's controls have
/// its focus slot (0x12c), as engine_window_parts' `text-field-focus` gives them.
fn focus_form(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = chosen(cx, edge)?;
    let member = civ3_gen_engine::engine_windows::value_int(cx, "window-focus-member", None)?;
    let mut window = member;
    if cx.rng.randrange_to(2) != 0 {
        window = civ3_gen_engine::engine_windows::keys(cx).control_parent;
        let vt = table(cx, &[(0x12C, "thiscall0")])?;
        for control in civ3_gen_engine::engine_windows::keys(cx).control_members.clone() {
            cx.st.write(control, &d(vt));
        }
    }
    civ3_gen_engine::engine_windows::move_ring_window(cx, window, a + 0x20C);
    Ok(a + 0x20C)
}

fn chosen_kind(cx: &mut Cx) -> i64 {
    let a = cx.ctx.get::<Chosen>().expect("the choices are made first").0;
    word(cx, a + 0x204)
}

fn dispatch_value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "popup-choices-chosen-form" => int(chosen(cx, edge)? + 0x20C),
        "popup-choices-chosen-part" => int(chosen(cx, edge)? + 0x784),
        "popup-choices-focus-form" => int(focus_form(cx, edge)?),
        "popup-choices-chosen-x" | "popup-choices-chosen-y" | "popup-choices-chosen-key" => {
            let which = |x: &'static str, y: &'static str, key: &'static str| match base {
                "popup-choices-chosen-x" => x,
                "popup-choices-chosen-y" => y,
                _ => key,
            };
            match chosen_kind(cx) {
                8 => return engine_leftovers::grid_value(cx, which("control-grid-x", "control-grid-y", "control-grid-key"), None, make_grid),
                1 => return crate::engine_check_box_form::value(cx, which("check-box-x", "check-box-y", "check-box-key"), None),
                16 => return crate::engine_choice_draw::value(cx, which("choice-x", "choice-y", "choice-key"), None),
                2 => return crate::engine_choice_draw::list_value(cx, which("list-box-x", "list-box-y", "list-box-key"), None),
                _ => {}
            }
            int(match base {
                "popup-choices-chosen-x" => cx.rng.randrange(-257, 1281),
                "popup-choices-chosen-y" => cx.rng.randrange(-257, 1025),
                _ => cx.rng.randrange_to(0x100),
            })
        }
        _ => panic!("popup_dispatch: no kind {base}"),
    }
}

/// The kinds of the choices' dispatch.
pub fn popup_dispatch_module() -> Module {
    let g = civ3_gen_engine::common::distinct(&join(&[
        &grid_guests(),
        &["cdecl1"],
        &engine_leftovers::guests(),
        &crate::engine_check_box::box_guests(),
        &crate::engine_choice_draw::list_guests(),
        &["choice_parent_row", "thiscall3", "thiscall4", "check_box_parent_draws", "check_box_parent_draws_row"],
        engine_fonts::NAMES,
        &civ3_gen_engine::engine_window_parts::guests_names(),
    ]));
    let kinds = vec![
        kind("popup-choices-chosen-form", 6, &g),
        kind("popup-choices-chosen-part", 6, &g),
        kind("popup-choices-focus-form", 6, &g),
        KindDecl::new("popup-choices-chosen-x", 1),
        KindDecl::new("popup-choices-chosen-y", 1),
        KindDecl::new("popup-choices-chosen-key", 1),
    ];
    civ3_gen_engine::common::module("popup_dispatch", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        dispatch_value(cx, k.base, edge)
    })
}
