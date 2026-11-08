//! engine_list_box.py: the list box's states, as its form's part's methods and its vtables' thunks
//! see it (civ3/ui/list_box_form.cpp).
//!
//! - list-box-form, list-box-surface, list-box-part: a list box (ui.py's list-box) as it is shown, by
//!   its form, its form's surface or its list's part, which its thunks are called with: its vtordisps
//!   zero (a list box is the most derived class of the objects the engine makes of it), its own
//!   vtable (its row's draw at slot 0), its form's vtable (the slots its methods call of it) and
//!   flags, and its parent, none or a window with the slots the box's methods call and the holder it
//!   notifies;
//! - list-box-scroll-how, list-box-scroll-value: a scroll bar's notice to the box (window_scroll's:
//!   by a column, -2, or to a row, -1, and others the box ignores) and its value, a row or a column of
//!   the box's.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::M32;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_world::cx::Cx;

use crate::engine_choice_draw;
use crate::ui_parts::{begin, join, list_box_bytes, LIST_BOX_SIZE};

pub const FORM: i64 = 0x64;
pub const BASE: i64 = 0x5DC;
pub const FORM_SLOTS: Slots = &[(0x20, "thiscall0"), (0x24, "thiscall1"), (0x78, "thiscall2"), (0x98, "thiscall2"), (0xE8, "thiscall2")];
pub const PARENT_SLOTS: Slots = &[(0x20, "thiscall0"), (0x24, "thiscall1"), (0x74, "thiscall2"), (0x100, "thiscall2"), (0x104, "thiscall1"), (0x108, "thiscall2"), (0x10C, "thiscall1")];

/// `ctx["list-box-rows"]`.
struct Rows(i64);

pub fn rows(cx: &Cx) -> i64 {
    cx.ctx.get::<Rows>().unwrap().0
}

pub fn set_rows(cx: &mut Cx, n: i64) {
    cx.ctx.set(Rows(n));
}

/// `box`.
pub fn make(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let (form, base) = (FORM as usize, BASE as usize);
    let a = place(cx, LIST_BOX_SIZE as i64)?;
    let mut obj = list_box_bytes(cx, edge, None, FORM_SLOTS)?;
    obj.put(0, &d(table(cx, &[(0, "thiscall1")])?));
    obj.put(form - 4, &d(0));
    // Its callback of a chosen row (0x5c), none or one.
    let hook = if cx.rng.random() < 0.5 { entry(cx, "cdecl1") } else { 0 };
    obj.put(0x5C, &d(hook));
    obj.put(base - 4, &d(0));
    obj.put(form + 0x9C, &d(cx.rng.choice(&[0, 8, 0x40, 0x48, 0x28, 0x1048])));
    if cx.rng.random() < 0.8 {
        let parent = place(cx, 0x274)?;
        write_table(cx, parent, PARENT_SLOTS)?;
        let mut holder = 0;
        if cx.rng.random() < 0.6 {
            holder = place(cx, 4)?;
            write_table(cx, holder, &[(0x1C, "thiscall0")])?;
        }
        cx.st.write(parent + 0x94, &d(holder));
        cx.st.write(parent + 0x9C, &d(cx.rng.choice(&[0, 0x1000, 0x1234])));
        cx.st.write(parent + 0x98, &d(holder));
        obj.put(form + 0x130, &d(parent));
    } else {
        obj.put(form + 0x130, &d(0));
    }
    cx.st.write_sparse(a, &obj);
    set_rows(cx, obj.get_u32(base + 0xD0) as u32 as i32 as i64);
    // What its paint, mouse and keys read (engine_choice_draw).
    engine_choice_draw::list_box_complete(cx, a, FORM, BASE, &[])?;
    Ok(a)
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "list-box-form" => int(make(cx, edge)? + FORM),
        "list-box-surface" => int(make(cx, edge)? + FORM + 0x274),
        "list-box-part" => int(make(cx, edge)? + BASE),
        "list-box-scroll-how" => int(match edge {
            Some(e) => [-2, -1, 0, 3][e],
            None => cx.rng.choice(&[-2, -1, -1, 0, 3]),
        } & M32),
        "list-box-scroll-value" => {
            let n = rows(cx).max(1);
            int(match edge {
                Some(e) => [0, n - 1, n.div_euclid(2), 1][e],
                None => cx.rng.randrange_to(n),
            })
        }
        _ => panic!("engine_list_box: no kind {base}"),
    }
}

/// `_G`, which the drop list's kinds share.
pub fn guests() -> Vec<&'static str> {
    join(&[&["thiscall0", "thiscall1", "thiscall2", "cdecl1"], &engine_choice_draw::list_guests()])
}

fn kinds() -> Vec<KindDecl> {
    let g = guests();
    vec![
        kind("list-box-form", 4, &g),
        kind("list-box-surface", 4, &g),
        kind("list-box-part", 4, &g),
        KindDecl::new("list-box-scroll-how", 4),
        KindDecl::new("list-box-scroll-value", 4),
    ]
}

pub fn module() -> Module {
    civ3_gen_engine::common::module("engine_list_box", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
