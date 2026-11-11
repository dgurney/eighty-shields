//! The city screen's life and its lists' slots (civ3/ui/city_form_life.cpp).
//!
//! - city-form-memory: what the global's constructor is given, the form's 0x9a08 bytes (the
//!   global's, which the C runtime's table of initialisers constructs once, before anything else
//!   reads it);
//! - city-form-made, city-form-made-surface, city-form-at-global: the form as its constructor and
//!   its art's load leave it, by itself, by its surface's part, and at its global: its lists' vbptrs
//!   (the tagged list box's: the form at 0x74 and the list's part at 0x5ec) with their vtordisps 0
//!   and their rows' values (an array of the heap, or none before the list is first filled), its
//!   texts of Text\labels.txt (blocks of the heap, or none before they are read) and its arrays of
//!   sprites (each an array of new[], whose deleting destructor is its slot 0, or none);
//! - city-production-button, city-production-button-surface: its production button, by its window and its
//!   surface, of its radio group (none, as nothing sets one) and pressed or not;
//! - city-form-scroll-bar, city-form-scroll-bar-surface: its scroll bar of the units, by its window
//!   and its surface;
//! - city-list-form, city-list-surface, city-list-part: one of the screen's
//!   lists, shown, by the form its thunks are called with (past its vtordisp, 0), its surface and its
//!   list's part: engine_list_box's list box with its virtual bases 0x10 bytes on, its own values
//!   array and its parent, completed as engine_choice_draw's list_box_complete completes a list box;
//! - tagged-list-shell, tagged-list-complete: what the tagged list box's constructor is given: the
//!   memory of one that is the most derived class (operator new's or a member's bytes, the Civilopedia's
//!   sections' heads', 1), or one of the screen's lists whose constructor made its virtual bases and
//!   its vbtable first (0);
//! - tagged-list: one of the screen's lists, by itself, whose rows' values its close frees;
//! - city-list-drawn: one of the screen's lists as it is shown, by itself (its own vtable's row's draw
//!   is called with it): engine_list_box_draw's sizes, colours and callbacks of a drawn list box, and
//!   its parent's focus on it or another control;
//! - city-list-row, city-list-shown-row: a row the list's paint and keys draw (one of the rows, none
//!   or past the last) and its place among those shown, as engine_list_box_draw's;
//! - city-list-x, city-list-y, city-list-press-x, city-list-press-y, city-list-key,
//!   city-list-scroll-how, city-list-scroll-value: the mouse's place and a press's, a key and the
//!   scroll bar's notices, as engine_choice_draw's and engine_list_box's are of a list box's.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::{Sparse, M32};
use civ3_gen_controls::engine_drop_list::copy;
use civ3_gen_controls::ui_parts::{begin, list_box_bytes, slots_with, LIST_BOX_SIZE};
use civ3_gen_controls::{engine_choice_draw, engine_list_box as lb};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::place_sparse;
use civ3_gen_world::cx::Cx;

pub const FORM_SIZE: i64 = 0x9A08;
const LIST_SIZE: i64 = 0x6E8;
const LIST_FORM: i64 = 0x74;
const LIST_PART: i64 = 0x5EC;
const LISTS: [usize; 3] = [0x7C7C, 0x8364, 0x8A4C];
const TEXTS: (usize, usize) = (0x9850, 0x98D4);
const SPRITE_ARRAYS: usize = 0x6548;
const BUTTON_SIZE: i64 = 0x6D4;
const SCROLL_BAR_SIZE: i64 = 0x13C0;

/// A list's vbtable: its form and its list's part from the vbptr at 4.
fn list_vbtable(cx: &mut Cx) -> R<i64> {
    let t = place(cx, 12)?;
    cx.st.write(t, &words(&[-4, LIST_FORM - 4, LIST_PART - 4]));
    Ok(t)
}

/// The form as its constructor and its art's load leave it.
fn made(cx: &mut Cx) -> R<Sparse> {
    let mut data = Sparse::new(FORM_SIZE as usize);
    for list in LISTS {
        data.put(list + 4, &d(list_vbtable(cx)?));
        data.put(list + LIST_FORM as usize - 4, &d(0));
        data.put(list + LIST_PART as usize - 4, &d(0));
        let values = if cx.rng.random() < 0.6 {
            let n = cx.rng.randrange(1, 40);
            place(cx, 4 * n)?
        } else {
            0
        };
        data.put(list + 0x60, &d(values));
    }
    let read = cx.rng.random() < 0.8;
    for at in (TEXTS.0..TEXTS.1).step_by(4) {
        let text = if read && cx.rng.random() < 0.9 { string(cx, b"City label")? } else { 0 };
        data.put(at, &d(text));
    }
    for k in 0..3 {
        let array = if cx.rng.random() < 0.5 {
            0
        } else {
            let a = place(cx, 4)?;
            write_table(cx, a, &[(0, "thiscall1")])?;
            a
        };
        data.put(SPRITE_ARRAYS + 4 * k, &d(array));
    }
    Ok(data)
}

/// One of the screen's lists, shown.
fn list(cx: &mut Cx, edge: Option<usize>, parent: Option<i64>) -> R<i64> {
    let a = place(cx, LIST_SIZE)?;
    list_at(cx, a, edge, parent, false)?;
    Ok(a)
}

/// One of the screen's lists, shown, at `a` (in the screen, whose parent it is); with `filled`, of a row
/// or more, as the list's add leaves it (whose stub adds none, while the code that fills the list sets
/// the tag of the row it added, the rows' cursor's).
pub fn list_at(cx: &mut Cx, a: i64, edge: Option<usize>, parent: Option<i64>, filled: bool) -> R<()> {
    let (form, part) = (LIST_FORM as usize, LIST_PART as usize);
    let edge = if filled { Some(1 + edge.unwrap_or(cx.rng.randrange_to(3) as usize) % 3) } else { edge };
    let bytes = list_box_bytes(cx, edge, None, &slots_with(lb::FORM_SLOTS, &[(4, "thiscall1"), (8, "thiscall0"), (0xC, "thiscall4")]))?;
    let mut obj = Sparse::new(LIST_SIZE as usize);
    // The list box's own fields stay where they are; its virtual bases are 0x10 bytes on, past the
    // tagged list box's own fields.
    copy(&bytes, &mut obj, 0, 0x60, 0);
    copy(&bytes, &mut obj, lb::FORM as usize, LIST_BOX_SIZE - lb::FORM as usize, form);
    let own = table(cx, &[(0, "thiscall1")])?;
    obj.put(0, &words(&[own, list_vbtable(cx)?]));
    obj.put(form - 4, &d(0));
    obj.put(part - 4, &d(0));
    // Its callbacks of a row chosen (0x58, which the screen's lists set, and 0x5c), none or one.
    for at in [0x58, 0x5C] {
        let hook = if cx.rng.random() < 0.5 { entry(cx, "cdecl1") } else { 0 };
        obj.put(at, &d(hook));
    }
    // Its rows' values (each the add's, 0 or 1) and their count, the rows'.
    let capacity = cx.rng.choice(&[9, 20, 60]);
    let values = place(cx, 4 * capacity)?;
    let n = obj.get_u32(part + 0xD0) as u32 as i32 as i64;
    for k in 0..n.clamp(0, capacity) {
        cx.st.write(values + 4 * k, &d(cx.rng.randrange_to(2)));
    }
    // Its parent, the screen, which it is shown in and its keys go to (slot 0x8c): the window's
    // (0x130, which the pointer's moves read unchecked, as of a drop list) and the tagged list box's.
    let parent = match parent {
        Some(p) => p,
        None => {
            let p = place(cx, 0x274)?;
            write_table(cx, p, &slots_with(lb::PARENT_SLOTS, &[(0x8C, "thiscall2"), (0x130, "thiscall1")]))?;
            p
        }
    };
    let mut holder = 0;
    if cx.rng.random() < 0.6 {
        holder = place(cx, 4)?;
        write_table(cx, holder, &[(0x1C, "thiscall0")])?;
    }
    cx.st.write(parent + 0x94, &d(holder));
    cx.st.write(parent + 0x9C, &d(cx.rng.choice(&[0, 0x1000, 0x1234])));
    cx.st.write(parent + 0x98, &d(holder));
    obj.put(form + 0x130, &d(parent));
    obj.put(0x60, &words(&[values, n.clamp(0, capacity), capacity, parent]));
    cx.st.write_sparse(a, &obj);
    lb::set_rows(cx, obj.get_u32(part + 0xD0) as u32 as i32 as i64);
    engine_choice_draw::list_box_complete(cx, a, LIST_FORM, LIST_PART, &[])?;
    Ok(())
}

/// Whether the tagged list box's constructor is given the memory of a most derived one.
struct Complete(i64);

/// The drawn list's first row shown and the row drawn.
#[derive(Default)]
struct Drawn {
    top: i64,
    row: i64,
}

/// One of the screen's lists as it is shown, with what its row's draw reads.
fn drawn(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = list(cx, edge.map(|e| e.min(3)), None)?;
    let n = lb::rows(cx);
    civ3_gen_controls::engine_list_box_draw::measure_fields(cx, a, a + LIST_PART, n)?;
    let top = word(cx, a + 0x2C);
    cx.ctx.get_or_insert_with(Drawn::default).top = top;
    let (text, fill) = (cx.rng.choice(&[-1, -1, 0x7FFF]), cx.rng.choice(&[-1, 0x1F, 0x7BEF]));
    cx.st.write(a + 0x18, &words(&[text, fill, 0]));
    let second = cx.rng.choice(&[0xF7, 0x80000000]);
    cx.st.write(a + 0x38, &words(&[0xF7, second]));
    let row = if cx.rng.random() < 0.3 { entry(cx, "list_box_row_callback") } else { 0 };
    let whole = if cx.rng.random() < 0.3 { entry(cx, "list_box_whole_row") } else { 0 };
    cx.st.write(a + 0x4C, &words(&[row, whole]));
    // Its parent's controls, the focus on the list or another.
    let form = a + LIST_FORM;
    let parent = word(cx, form + 0x130);
    let node = place(cx, 8)?;
    let focus = if cx.rng.random() < 0.5 { form } else { place(cx, 4)? };
    cx.st.write(node, &words(&[0, focus]));
    cx.st.write(parent + 0x134, &words(&[0, node, node, 1, 0]));
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "city-form-memory" => int(place(cx, FORM_SIZE)?),
        "city-form-made" | "city-form-made-surface" => {
            let data = made(cx)?;
            let a = place_sparse(cx, &data)?;
            int(if base == "city-form-made" { a } else { a + 0x274 })
        }
        "city-form-at-global" => Ok(Val::Bytes(made(cx)?)),
        "city-production-button" | "city-production-button-surface" => {
            let a = place(cx, BUTTON_SIZE)?;
            // Its window: a child of the screen's (its flags' 0x20) at its place on it, or of none, as the
            // tests reach no window above it; its area and place (0x1ac to 0x1c0).
            cx.st.write(a + 0x130, &d(0));
            cx.st.write(a + 0x9C, &d(0));
            let (x, y) = (cx.rng.randrange(0, 900), cx.rng.randrange(0, 700));
            cx.st.write(a + 0x1AC, &words(&[0, 0, 0x73, 0x5F, x, y]));
            cx.st.write(a + 0x614, &d(cx.rng.randrange_to(2)));
            cx.st.write(a + 0x620, &d(0));
            int(if base == "city-production-button" { a } else { a + 0x274 })
        }
        "city-form-scroll-bar" => int(place(cx, SCROLL_BAR_SIZE)?),
        "city-form-scroll-bar-surface" => int(place(cx, SCROLL_BAR_SIZE)? + 0x274),
        "tagged-list-shell" => {
            let complete = edge == Some(0) || edge.is_none() && cx.rng.random() < 0.5;
            cx.ctx.set(Complete(complete as i64));
            if complete {
                let a = place(cx, LIST_SIZE)?;
                let bytes = cx.rng.randbytes(LIST_SIZE as usize);
                cx.st.write(a, &bytes);
                return int(a);
            }
            int(list(cx, edge.map(|e| e - 1), None)?)
        }
        "tagged-list-complete" => int(cx.ctx.get::<Complete>().map_or(0, |c| c.0)),
        "tagged-list" => int(list(cx, edge, None)?),
        "city-list-form" => int(list(cx, edge, None)? + LIST_FORM),
        "city-list-surface" => int(list(cx, edge, None)? + LIST_FORM + 0x274),
        "city-list-part" => int(list(cx, edge, None)? + LIST_PART),
        "city-list-drawn" => int(drawn(cx, edge)?),
        "city-list-row" => {
            let n = lb::rows(cx);
            let e = edge_or_randrange(cx, edge, 5);
            let row = if e == 0 && n != 0 {
                cx.rng.randrange_to(n)
            } else if n != 0 {
                [-1, n - 1, n, 0, -1][e]
            } else {
                [-1, 0, 0, -1, 1][e]
            };
            cx.ctx.get_or_insert_with(Drawn::default).row = row;
            int(row & M32)
        }
        "city-list-shown-row" => {
            let k = cx.ctx.get_or_insert_with(Drawn::default);
            int((k.row - k.top) & M32)
        }
        "city-list-x" => engine_choice_draw::list_value(cx, "list-box-x", edge),
        "city-list-y" => engine_choice_draw::list_value(cx, "list-box-y", edge),
        "city-list-press-x" => engine_choice_draw::list_value(cx, "list-box-press-x", edge),
        "city-list-press-y" => engine_choice_draw::list_value(cx, "list-box-press-y", edge),
        "city-list-key" => {
            // The keys its parent takes, and others.
            let k = edge_or_choice(cx, edge, &[0x25, 0x26, 0x27, 0x28, 0x62, 0x64, 0x66, 0x68, 0x24, 0x29, 0x61, 0x65, 0x0D, 0x41]);
            int(k)
        }
        "city-list-scroll-how" => lb::value(cx, "list-box-scroll-how", edge),
        "city-list-scroll-value" => lb::value(cx, "list-box-scroll-value", edge),
        _ => panic!("city_life: no kind {base}"),
    }
}

fn drawn_guests() -> Vec<&'static str> {
    let mut g = civ3_gen_controls::engine_choice_draw::list_guests();
    g.extend(["list_box_whole_row", "list_box_row_callback", "thiscall4"]);
    g
}

fn kinds() -> Vec<KindDecl> {
    // The list box's guests, and the lists' window's resize (its slot 0xc) of the production list's layout.
    let mut g = lb::guests();
    g.push("thiscall4");
    vec![
        KindDecl::new("city-form-memory", 1).wide(),
        kind("city-form-made", 2, &["thiscall1"]).wide(),
        kind("city-form-made-surface", 2, &["thiscall1"]).wide(),
        kind("city-form-at-global", 2, &["thiscall1"]).wide(),
        KindDecl::new("city-production-button", 2),
        KindDecl::new("city-production-button-surface", 2),
        KindDecl::new("city-form-scroll-bar", 1),
        KindDecl::new("city-form-scroll-bar-surface", 1),
        kind("tagged-list-shell", 4, &g),
        KindDecl::new("tagged-list-complete", 1),
        kind("tagged-list", 3, &g),
        kind("city-list-form", 4, &g),
        kind("city-list-surface", 2, &g),
        kind("city-list-part", 3, &g),
        kind("city-list-drawn", 6, &drawn_guests()),
        KindDecl::new("city-list-row", 5),
        KindDecl::new("city-list-shown-row", 1),
        KindDecl::new("city-list-x", 6),
        KindDecl::new("city-list-y", 6),
        KindDecl::new("city-list-press-x", 3),
        KindDecl::new("city-list-press-y", 3),
        KindDecl::new("city-list-key", 14),
        KindDecl::new("city-list-scroll-how", 4),
        KindDecl::new("city-list-scroll-value", 4),
    ]
}

pub fn module() -> Module {
    common::module("city_life", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
