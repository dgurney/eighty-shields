//! The check box's form's states (civ3/ui/check_box_form.cpp).
//!
//! - check-box-shown: a box as its attach and its parent's open leave it, `this` its form:
//!   engine_check_box's box with rows (a box is shown with its rows, the preferences' and the game's
//!   options' lists), its cells' measure (check_box_measure: the gap the list part's reset gives, each
//!   cell's width and height, the rows of a column), the cursor's row and the hover's, its callbacks
//!   (none or one), its pictures, its form's surface (a text surface: the rows' draw writes their text)
//!   and its parent (a window whose slot 0x28 says whether it draws the box's background and whose
//!   surface the box's background is copied from), or, now and then, no parent (the form's methods run
//!   before it is attached only where the screen pumps its input with the box not yet made; a paint
//!   without one draws nothing);
//! - check-box-shown-surface, check-box-shown-part: its surface's part and its list's part (the
//!   deleting destructors' and the part's slots' `this`);
//! - check-box-x, check-box-y: a point in the box (the press's and the pointer's), in its cells or past
//!   the last row of a column;
//! - check-box-key: the keys the window gives its focused control: the space, the arrows and the
//!   keypad's, and others.

use civ3_gen::args::{Kind, Val};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_engine::{drawing, engine_fonts, engine_surface_text};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, rl, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;

use crate::engine_check_box as cb;
use crate::ui_parts::{begin, join};

const KEYS: [i64; 15] = [0x20, 0x25, 0x26, 0x27, 0x28, 0x62, 0x64, 0x66, 0x68, 0x0D, 0x1B, 0x41, 0x09, 0x21, 0x69];

/// The check box's cells.
struct Cells {
    columns: i64,
    rows: i64,
    width: i64,
    height: i64,
}

fn callbacks() -> Vec<(String, Guest)> {
    // The parent's slot 0x28 (with the box's form) and 0x2c (with the form, a row's id, its focus
    // and its rectangle): whether it draws the box's background or a row's itself, which the
    // screens' windows answer with a bool.
    const WHY: &str = "a window's own draw of a control's background, a bool";
    vec![
        ("check_box_parent_draws".to_owned(), g(1, rl(&["and eax, 1", "ret 4"])).this().returns(answers::one_of(&[0, 1], WHY))),
        ("check_box_parent_draws_row".to_owned(), g(4, rl(&["and eax, 1", "ret 16"])).this().returns(answers::one_of(&[0, 1], WHY))),
    ]
}

/// A form's surface at `at`, a text surface's fields after the form's surface vtable.
pub fn surface_at(cx: &mut Cx, at: i64) -> R<()> {
    let surface = engine_surface_text::value_int(cx, "drawing-text-surface", None)?;
    let mut bytes = d(cx.places["form_surface_vtable"]).to_vec();
    bytes.extend_from_slice(&read(cx, surface + 4, 0x2B4));
    cx.st.write(at, &bytes);
    Ok(())
}

fn shown(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    drawing::world(cx)?;
    let box_edge = match edge {
        Some(e) => [1, 2, 3, 3, 2, 1][e],
        None => cx.rng.choice(&[1, 2, 3]),
    };
    let a = cb::check_box(cx, Some(box_edge))?;
    shown_at(cx, edge, a, a + cb::FORM, a + cb::BASE)?;
    Ok(a)
}

/// What `shown` adds to a box made at `a` with its form and list part at `form` and `base`: the popup's
/// choices' box (at +0x84 of them, their form and list part shared) too.
pub fn shown_at(cx: &mut Cx, edge: Option<usize>, a: i64, form: i64, base: i64) -> R<()> {
    let n = cx.ctx.get::<cb::Ids>().unwrap().0.len() as i64;
    // The measure's cells: the gap of the list part's reset (6, from its defaults), a cell's width
    // (the widest text and the picture) and height (a line's), and the rows of a column (one column,
    // or two).
    let two = (edge == Some(4) || edge.is_none() && cx.rng.random() < 0.3) && n > 1;
    let columns = if two { 2 } else { 1 };
    let column_rows = (n + columns - 1).div_euclid(columns);
    let (width, height) = (cx.rng.randrange(40, 300), cx.rng.randrange(12, 25));
    cx.st.write(base + 0x38, &d(cx.rng.choice(&[0, 4])));
    let v = cx.rng.choice(&[0, 4]);
    cx.st.write(base + 0x44, &words(&[v, 6]));
    cx.st.write(base + 0x58, &words(&[columns, column_rows]));
    cx.st.write(base + 0x68, &words(&[width, height]));
    // The hover's row (none, or a row), and whether its sound has played.
    // A box of the popup's choices may have no rows: no hover then, the cursor at 0.
    let row = if n > 0 { cx.rng.randrange_to(n) } else { -1 };
    let hover = cx.rng.choice(&[-1, row]);
    let played = cx.rng.choice(&[0, -1]);
    cx.st.write(base + 0xF4, &words(&[hover, played]));
    // The cursor's row, its callbacks.
    let cursor = if n > 0 { cx.rng.randrange_to(n) } else { 0 };
    cx.st.write(a + 4, &d(cursor));
    for at in [8, 0xC] {
        let hook = if cx.rng.random() < 0.6 { entry(cx, "cdecl1") } else { 0 };
        cx.st.write(a + at, &d(hook));
    }
    // Its pictures, unchecked, checked and the mark, each a sprite.
    for k in 0..3 {
        let sprite = drawing::value_int(cx, "drawing-sprite", Some(2))?;
        cx.st.write(a + 0x10 + 4 * k, &d(sprite));
    }
    surface_at(cx, form + 0x274)?;
    let mut parent = 0;
    if edge != Some(5) && (edge.is_some() || cx.rng.random() < 0.9) {
        parent = place(cx, 0x574)?;
        write_table(cx, parent, &[(0x28, "check_box_parent_draws"), (0x2C, "check_box_parent_draws_row")])?;
        surface_at(cx, parent + 0x274)?;
    }
    cx.st.write(form + 0x130, &d(parent));
    cx.ctx.set(Cells { columns, rows: column_rows, width: 6 + width, height: 6 + height });
    Ok(())
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "check-box-shown" => int(shown(cx, edge)? + cb::FORM),
        "check-box-shown-surface" => int(shown(cx, edge)? + cb::FORM + 0x274),
        "check-box-shown-part" => int(shown(cx, edge)? + cb::BASE),
        "check-box-x" | "check-box-y" => {
            let c = cx.ctx.get::<Cells>().unwrap();
            let span = if base == "check-box-x" { c.columns * c.width } else { c.rows * c.height };
            let e = edge_or_randrange(cx, edge, 3);
            // None for a box without rows (the popup's choices' can be).
            let inside = if span > 0 { cx.rng.randrange_to(span) } else { 0 };
            int([0, span - 1, inside][e])
        }
        "check-box-key" => int(edge_or_choice(cx, edge, &KEYS)),
        _ => panic!("engine_check_box_form: no kind {base}"),
    }
}

fn kinds() -> Vec<KindDecl> {
    let g = join(&[&["thiscall0", "cdecl1", "check_box_parent_draws", "check_box_parent_draws_row", "menu_surface_rect", "menu_surface_area"], drawing::GUEST_NAMES, engine_fonts::NAMES]);
    vec![
        kind("check-box-shown", 6, &g),
        kind("check-box-shown-surface", 2, &g),
        kind("check-box-shown-part", 2, &g),
        kind("check-box-x", 3, &g),
        kind("check-box-y", 3, &g),
        kind("check-box-key", KEYS.len() as i64, &g),
    ]
}

pub fn module() -> Module {
    let mut m = civ3_gen_engine::common::module("engine_check_box_form", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_check_box_form", callbacks: callbacks(), ..Contribution::default() });
    m
}
