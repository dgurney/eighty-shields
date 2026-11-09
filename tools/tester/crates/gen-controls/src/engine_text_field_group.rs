//! The text field group's states (civ3/ui/text_field_group.cpp).
//!
//! - text-field-group-memory: the memory the popup's choices construct it in (their member at 0x17c,
//!   `this` the group; its vbptr and virtual bases the choices' own where it is not the most derived
//!   class);
//! - text-field-group-made, -made-form, -made-part: a group as the popup's script fills it
//!   (text_field_init) and its making leaves it, by itself, its form and its list part: its vbtable (the
//!   form at 0x8c, the list part at 0x604), its rows (the fields' names, a name list of the heap, none to
//!   ten), their labels (or none) and limits, its fields (edit fields of the heap with their deleting
//!   destructor, where it is made), its list part's measures, styles and fonts and its form's text
//!   surface and parent (a form with a surface);
//! - text-field-group-parent: the window the popup's choices make it in (the popup's form);
//! - text-field-text, -text-or-null: a field's default text or label, as the popup's script passes it:
//!   its caller's text (a city's name for the city's renaming), a buffer of entered_text, or none where
//!   the script has more fields than buffers (civ3/ui/popup_script.cpp).

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_engine::{drawing, engine_fonts};
use civ3_gen_files::scenario_list;
use civ3_gen_world::cx::Cx;

use crate::engine_check_box_form::surface_at;
use crate::ui_parts::{begin, join};

const FORM: i64 = 0x8C;
const PART: i64 = 0x604;
const SIZE: i64 = PART + 0x100;
const TEXTS: [&[u8]; 3] = [b"", b"Rome", b"A default text of a field"];
const NAMES: [&[u8]; 4] = [b"Name:", b"Password:", b"", b"A longer label of a field"];

/// The group's parent.
struct Parent(i64);

/// A form's text surface at `at` whose jgl surface is `width` by `height`.
fn text_surface(cx: &mut Cx, at: i64, width: i64, height: i64) -> R<()> {
    surface_at(cx, at)?;
    let jgl = word(cx, at + 4);
    if jgl != 0 {
        cx.st.write(jgl + 0xC, &words(&[width, height]));
    }
    Ok(())
}

fn parent(cx: &mut Cx) -> R<i64> {
    if let Some(p) = cx.ctx.get::<Parent>() {
        return Ok(p.0);
    }
    let a = place(cx, 0x574)?;
    write_table(cx, a, &[(0x28, "thiscall1")])?;
    cx.st.write(a + 0x9C, &d(cx.rng.choice(&[0, 0x1000])));
    text_surface(cx, a + 0x274, 640, 480)?;
    cx.ctx.set(Parent(a));
    Ok(a)
}

fn colour(cx: &mut Cx) -> [u8; 4] {
    let rgb = 0x80000000 | cx.rng.randrange_to(0x8000);
    d(cx.rng.choice(&[-1, rgb]))
}

fn group(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    drawing::world(cx)?;
    engine_fonts::world(cx, 4)?;
    let a = place(cx, SIZE)?;
    let mut obj = Sparse::new(SIZE as usize);
    let t = place(cx, 12)?;
    cx.st.write(t, &words(&[0, FORM, PART]));
    obj.put(0, &d(t));
    let e = edge_or_randrange(cx, edge, 6);
    let n = match edge {
        Some(_) => [0, 1, 2, 10, 4, 3][e],
        None => cx.rng.randrange_to(11),
    };
    let made = e != 0 && cx.rng.random() < 0.7;
    for k in 0..10usize {
        let mut field = 0;
        let row = (k as i64) < n;
        if row && made {
            field = place(cx, 0x20)?;
            write_table(cx, field, &[(0, "thiscall1")])?;
        }
        obj.put(4 + 4 * k, &d(field));
        let mut label = 0;
        if row && cx.rng.random() < 0.8 {
            let text = cx.rng.choice(&NAMES);
            label = string(cx, text)?;
        }
        // A label may be given before its field is added (text_field_group_set_label).
        if !row && cx.rng.random() < 0.2 {
            label = string(cx, b"Name:")?;
        }
        obj.put(0x2C + 4 * k, &d(label));
        let limit = if row { cx.rng.choice(&[10, 0x1F, 0x104]) } else { 10 };
        obj.put(0x54 + 4 * k, &d(limit));
    }
    let (x, y) = (cx.rng.randrange(0, 200), cx.rng.randrange(10, 200));
    let stale = cx.rng.getrandbits(32);
    obj.put(0x7C, &words(&[x, y, stale]));
    // Its form: a vtable, its parent and its text surface.
    let form = FORM as usize;
    obj.put(form, &d(table(cx, &[(4, "thiscall1"), (8, "thiscall0")])?));
    obj.put(form + 0x130, &d(parent(cx)?));
    cx.st.write_sparse(a, &obj);
    let (width, height) = (cx.rng.randrange(100, 500), cx.rng.randrange(20, 300));
    text_surface(cx, a + FORM + 0x274, width, height)?;
    // Its list part: its rows (the fields' names), its place, measures, flags, styles and fonts.
    let p = a + PART;
    let mut part = Sparse::new(0x100);
    part.put(0, &d(table(cx, &[(0, "thiscall1")])?));
    let mut b = scenario_list::constructed(cx.rng, cx.places);
    let mut rows: Vec<(i64, &[u8], i64)> = Vec::with_capacity(n as usize);
    for k in 0..n {
        rows.push((k, cx.rng.choice(&NAMES), 0));
    }
    scenario_list::nodes(cx.rng, cx.lay, cx.st, cx.places, &rows, &mut b, None)?;
    b[0x18..0x1C].copy_from_slice(&d(0));
    part.put(0xC0, &b);
    // The list part's flags: its reset's, or with the 0x1000 that a popup of flag 0x800000 sets
    // (civ3/ui/popup.cpp), which masks the text of the fields the group makes (TextField::masked,
    // civ3/ui/text_field_group.cpp); its cells are its rows in one column (+0x50), as the list part's reset leaves them, at most ten.
    part.put(0x24, &d(cx.rng.choice(&[0, 0x1000])));
    let (left, top) = (cx.rng.randrange(0, 600), cx.rng.randrange(0, 400));
    part.put(0x28, &words(&[left, top]));
    let (w, h) = (cx.rng.choice(&[0, width]), cx.rng.choice(&[0, height]));
    part.put(0x30, &words(&[w, h]));
    part.put(0x38, &d(cx.rng.randrange(0, 8)));
    let (margin, gap) = (cx.rng.randrange(0, 6), cx.rng.choice(&[0, 3, 6]));
    part.put(0x44, &words(&[margin, gap]));
    let most = cx.rng.choice(&[1, 4, 10]);
    part.put(0x50, &words(&[1, most]));
    for at in (0x58..0x74).step_by(4) {
        part.put(at, &d(cx.rng.randrange(1, 64)));
    }
    let (columns, rows_shown) = (cx.rng.randrange(0, 3), cx.rng.randrange(0, 4));
    part.put(0x58, &words(&[columns, rows_shown]));
    let (cw, ch) = (cx.rng.randrange(40, 300), cx.rng.randrange(14, 30));
    part.put(0x68, &words(&[cw, ch]));
    for k in 0..3 {
        let font = if k == 0 || cx.rng.random() < 0.7 { engine_fonts::font_live(cx)? } else { 0 };
        part.put(0x74 + 4 * k, &d(font));
    }
    for k in 0..12 {
        part.put(0x80 + 4 * k, &colour(cx));
    }
    for at in [0x70, 0xB0, 0xB4, 0xB8] {
        part.put(at, &colour(cx));
    }
    cx.st.write_sparse(p, &part);
    cx.st.write(p - 4, &d(0));
    cx.st.write(a + FORM - 4, &d(0));
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "text-field-group-memory" => {
            let a = place(cx, SIZE)?;
            let bytes = cx.rng.randbytes(SIZE as usize);
            cx.st.write(a, &bytes);
            // Not the most derived class: the choices' vbtable places its bases.
            let t = place(cx, 12)?;
            cx.st.write(t, &words(&[0, FORM, PART]));
            cx.st.write(a, &d(t));
            int(a)
        }
        "text-field-group-parent" => int(parent(cx)?),
        "text-field-text" | "text-field-text-or-null" => {
            if base == "text-field-text-or-null" && (edge == Some(3) || edge.is_none() && cx.rng.random() < 0.1) {
                return int(0);
            }
            let text = match edge {
                Some(e) if e < TEXTS.len() => TEXTS[e],
                _ => cx.rng.choice(&TEXTS),
            };
            // Where a city's name would be in its city (0x1e0), with nothing of the state's around
            // it: the text is the only thing the code reads, and the games' one text of a city is its
            // name.
            let a = place(cx, 0x1E0 + 0x400)? + 0x1E0;
            let mut bytes = text.to_vec();
            bytes.push(0);
            cx.st.write(a, &bytes);
            // The label's setter copies it to the heap, which may have no room.
            if base == "text-field-text" && (edge == Some(2) || edge.is_none() && cx.rng.random() < 0.05) {
                cx.ctx.allocation_limit = Some(0);
            }
            int(a)
        }
        "text-field-group-made" => int(group(cx, edge)?),
        "text-field-group-made-form" => int(group(cx, edge)? + FORM),
        // Its making's fields' texts are allocated unchecked (their limit's setter): the game would
        // crash where one is not had, which `begin` already says.
        "text-field-group-made-part" => int(group(cx, edge)? + PART),
        _ => panic!("engine_text_field_group: no kind {base}"),
    }
}

fn kinds() -> Vec<KindDecl> {
    let g = join(&[&["thiscall0", "thiscall1", "thiscall2", "thiscall4"], drawing::GUEST_NAMES, engine_fonts::NAMES]);
    vec![
        kind("text-field-group-memory", 2, &g),
        kind("text-field-group-made", 6, &g),
        kind("text-field-group-made-form", 4, &g),
        kind("text-field-group-made-part", 4, &g).wide(),
        kind("text-field-group-parent", 1, &g),
        kind("text-field-text", 3, &g),
        kind("text-field-text-or-null", 4, &g),
    ]
}

pub fn module() -> Module {
    civ3_gen_engine::common::module("engine_text_field_group", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
