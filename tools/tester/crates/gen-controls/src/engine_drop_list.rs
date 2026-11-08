//! engine_drop_list.py: the picker's drop list's states (civ3/ui/drop_list.cpp).
//!
//! - drop-list, drop-list-form, drop-list-surface, drop-list-part: a drop list as its picker has it
//!   shown, by its form, its form's surface or its list's part, which its thunks are called with:
//!   engine_list_box's list box with its virtual bases 4 bytes on (its vbtable 0x0067213c: the form at
//!   0x64 and the list's part at 0x5dc from the vbptr), its vtordisps zero (the picker's drop list is
//!   the most derived class), its form's vtable (the slots its methods call: its close among them) and
//!   its parent, a window with the slots the list box's methods and its own call (the focus, 0x130),
//!   completed as engine_choice_draw's list_box_complete completes a list box; by the list itself for
//!   its destructor;
//! - drop-list-scroll-how, drop-list-scroll-value: engine_list_box's scroll bar's notices, of the drop
//!   list's rows;
//! - drop-list-x, drop-list-y, drop-list-press-x, drop-list-press-y: the mouse's place and a press's,
//!   as engine_choice_draw's list-box-x and the others are of a list box's.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_world::cx::Cx;

use crate::ui_parts::{begin, list_box_bytes, slots_with, LIST_BOX_SIZE};
use crate::{engine_choice_draw, engine_list_box as lb};

pub const SIZE: i64 = 0x6DC;
pub const FORM: i64 = 0x68;
pub const BASE: i64 = 0x5E0;

/// The bytes of `src` set from `at`, for `size`, put at `to` in `dst`.
pub fn copy(src: &Sparse, dst: &mut Sparse, at: usize, size: usize, to: usize) {
    for k in 0..size {
        if src.set[at + k] != 0 {
            dst.put(to + k, &[src.data[at + k]]);
        }
    }
}

fn drop_list(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let (form, base) = (FORM as usize, BASE as usize);
    let a = place(cx, SIZE)?;
    let list = list_box_bytes(cx, edge, None, &slots_with(lb::FORM_SLOTS, &[(8, "thiscall0")]))?;
    let mut obj = Sparse::new(SIZE as usize);
    // The list box's own fields stay where they are; its virtual bases are 4 bytes on.
    copy(&list, &mut obj, 0, 0x60, 0);
    copy(&list, &mut obj, lb::FORM as usize, LIST_BOX_SIZE - lb::FORM as usize, form);
    let t = place(cx, 12)?;
    cx.st.write(t, &words(&[-4, FORM - 4, BASE - 4]));
    let own = table(cx, &[(0, "thiscall1")])?;
    obj.put(0, &words(&[own, t]));
    let hook = if cx.rng.random() < 0.5 { entry(cx, "cdecl1") } else { 0 };
    obj.put(0x5C, &d(hook));
    obj.put(form - 4, &d(0));
    obj.put(base - 4, &d(0));
    obj.put(form + 0x9C, &d(cx.rng.choice(&[0, 8, 0x40, 0x48, 0x28, 0x1048])));
    // Its parent: the pointer's move reads its vtable unchecked (0x00621ef2), so a shown drop list
    // has one.
    let parent = place(cx, 0x274)?;
    write_table(cx, parent, &slots_with(lb::PARENT_SLOTS, &[(0x130, "thiscall1")]))?;
    let mut holder = 0;
    if cx.rng.random() < 0.6 {
        holder = place(cx, 4)?;
        write_table(cx, holder, &[(0x1C, "thiscall0")])?;
    }
    cx.st.write(parent + 0x94, &d(holder));
    cx.st.write(parent + 0x9C, &d(cx.rng.choice(&[0, 0x1000, 0x1234])));
    cx.st.write(parent + 0x98, &d(holder));
    obj.put(form + 0x130, &d(parent));
    cx.st.write_sparse(a, &obj);
    lb::set_rows(cx, obj.get_u32(base + 0xD0) as u32 as i32 as i64);
    // What the list box's paint, mouse and keys read, which its thunks reach.
    engine_choice_draw::list_box_complete(cx, a, FORM, BASE, &[(0x130, "thiscall1")])?;
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "drop-list-x" => engine_choice_draw::list_value(cx, "list-box-x", edge),
        "drop-list-y" => engine_choice_draw::list_value(cx, "list-box-y", edge),
        "drop-list-press-x" => engine_choice_draw::list_value(cx, "list-box-press-x", edge),
        "drop-list-press-y" => engine_choice_draw::list_value(cx, "list-box-press-y", edge),
        "drop-list-scroll-how" => lb::value(cx, "list-box-scroll-how", edge),
        "drop-list-scroll-value" => lb::value(cx, "list-box-scroll-value", edge),
        "drop-list" => int(drop_list(cx, edge)?),
        "drop-list-form" => int(drop_list(cx, edge)? + FORM),
        "drop-list-surface" => int(drop_list(cx, edge)? + FORM + 0x274),
        "drop-list-part" => int(drop_list(cx, edge)? + BASE),
        _ => panic!("engine_drop_list: no kind {base}"),
    }
}

fn kinds() -> Vec<KindDecl> {
    let g = lb::guests();
    vec![
        kind("drop-list", 2, &g),
        kind("drop-list-form", 4, &g),
        kind("drop-list-surface", 2, &g),
        kind("drop-list-part", 3, &g),
        KindDecl::new("drop-list-scroll-how", 4),
        KindDecl::new("drop-list-scroll-value", 4),
        KindDecl::new("drop-list-x", 6),
        KindDecl::new("drop-list-y", 6),
        KindDecl::new("drop-list-press-x", 3),
        KindDecl::new("drop-list-press-y", 3),
    ]
}

pub fn module() -> Module {
    civ3_gen_engine::common::module("engine_drop_list", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
