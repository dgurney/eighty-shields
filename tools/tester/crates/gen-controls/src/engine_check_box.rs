//! The check box's states (civ3/ui/check_box.cpp).
//!
//! - check-box: a box as its constructor and its adds leave it: its vbtable (the form at 0x20, the
//!   list's part at 0x598), its fields and pictures, its form's vtable (its refresh), and its list's
//!   part, whose rows are a name list of a few rows (the preferences' boxes have up to eight) and
//!   whose `selected` is the mask of their marks, a bit by row;
//! - check-box-memory, check-box-derived: the memory a box is constructed in and whether it is the
//!   most derived class: a class derived from it (the popup's choices, 0x00619209) has set its
//!   vbptr and made the virtual bases before it calls the box's constructor with 0;
//! - check-box-form: such a box's form, which its form's destructor is called with;
//! - check-box-id: a row's id, the first's or the last's, or one no row has;
//! - check-box-row: a row's index, the box's next one (its add marks the row it adds) or one past it;
//! - check-box-mask: the marks check_box_set_checked's callers set: the preferences' flags' bits.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_engine::drawing;
use civ3_gen_files::scenario_list;
use civ3_gen_world::cx::Cx;

use crate::engine_list_controls::missing;
use crate::ui_parts::{begin, join, CHOICES_SIZE, CHOICES_VBTABLE, CHOICES_VBTABLES, CHOICE_KINDS};
use crate::{engine_choice_draw, engine_list_box_draw};

pub const SIZE: i64 = 0x694;
pub const FORM: i64 = 0x20;
pub const BASE: i64 = 0x598;
// The radio list (0x0061c7e0): the form at 0x28, the list's part at 0x5a0.
pub const RADIO_SIZE: i64 = 0x69C;
pub const RADIO_FORM: i64 = 0x28;
pub const RADIO_BASE: i64 = 0x5A0;
// The popup's choices' form and list part, their virtual bases.
const CHOICES_FORM: i64 = 0x20C;
const CHOICES_PART: i64 = 0x784;
pub const NAMES: [&[u8]; 6] = [b"Mute music", b"Show animations", b"Always renegotiate deals", b"x", b"Show animations|F2", b"|right"];

/// The rows' ids, which the box's kinds read and engine_choice_draw counts.
pub struct Ids(pub Vec<i64>);

/// The most derived objects of the check box, the radio list and the popup's choices.
#[derive(Default)]
struct Derived {
    check_box: i64,
    radio_list: i64,
    popup_choices: i64,
}

fn derived<'a>(cx: &'a mut Cx) -> &'a mut Derived {
    cx.ctx.get_or_insert_with(Derived::default)
}

/// `n` different ids below 40.
pub fn sample_ids(cx: &mut Cx, n: usize) -> Vec<i64> {
    cx.rng.sample_indices(40, n).into_iter().map(|i| i as i64).collect()
}

/// A name list of rows of `ids` with names of `names`, as its constructor and adds leave it.
pub fn named_rows(cx: &mut Cx, ids: &[i64], names: &[&'static [u8]]) -> R<[u8; scenario_list::LIST_SIZE]> {
    let mut b = scenario_list::constructed(cx.rng, cx.places);
    let mut rows: Vec<(i64, &[u8], i64)> = Vec::with_capacity(ids.len());
    for i in ids {
        rows.push((*i, cx.rng.choice(names), 0));
    }
    scenario_list::nodes(cx.rng, cx.lay, cx.st, cx.places, &rows, &mut b, None)?;
    Ok(b)
}

/// `named_rows`, for the lists whose part keeps no arena (+0x18).
pub fn rows_without_arena(cx: &mut Cx, ids: &[i64], names: &[&'static [u8]]) -> R<[u8; scenario_list::LIST_SIZE]> {
    let mut b = named_rows(cx, ids, names)?;
    b[0x18..0x1C].copy_from_slice(&d(0));
    Ok(b)
}

/// A check box or, of the radio list's layout, a radio list.
pub fn make(cx: &mut Cx, edge: Option<usize>, size: i64, form: i64, base: i64) -> R<i64> {
    let a = place(cx, size)?;
    make_at(cx, a, edge, size, form, base)
}

/// `make` at `a`, a place of `size` bytes the caller has (an object's member: the era splash's radio list).
pub fn make_at(cx: &mut Cx, a: i64, edge: Option<usize>, size: i64, form: i64, base: i64) -> R<i64> {
    let (uform, ubase) = (form as usize, base as usize);
    let mut obj = Sparse::new(size as usize);
    let t = place(cx, 12)?;
    cx.st.write(t, &words(&[0, form, base]));
    obj.put(0, &d(t));
    obj.put(4, &[0; 16]);
    obj.put(uform, &d(table(cx, &[(0x124, "thiscall0")])?));
    obj.put(uform - 4, &d(0));
    obj.put(ubase - 4, &d(0));
    let mut n = match edge {
        Some(e) => [0, 1, 3, 8][e],
        None => cx.rng.randrange_to(9) as usize,
    };
    // A radio list of more rows than its most a column (engine_choice_draw's RADIO_PART: 10 or 18)
    // splits them into columns; nothing bounds a popup's rows.
    if form == RADIO_FORM && edge.is_none() && cx.rng.random() < 0.3 {
        n = cx.rng.randrange(11, 40) as usize;
    }
    let ids = sample_ids(cx, n);
    let b = rows_without_arena(cx, &ids, &NAMES)?;
    obj.put(ubase + 0xC0, &b);
    let marks = if n != 0 { cx.rng.getrandbits(n as u32) } else { 0 };
    obj.put(ubase + 0xF0, &d(marks));
    obj.put(ubase + 0xF8, &d(0));
    // Its place and size, which the attach makes its window at, and its styles and fonts, the list
    // part's defaults.
    let fields = [(0x28, 0), (0x2C, 0), (0x60, cx.rng.randrange(40, 400)), (0x64, cx.rng.randrange(20, 300))];
    for (at, v) in fields {
        obj.put(ubase + at, &d(v));
    }
    for k in 0..3 {
        let f = if k == 0 { drawing::value_int(cx, "drawing-font", Some(2))? } else { 0 };
        obj.put(ubase + 0x74 + 4 * k, &d(f));
        for (at, v) in [(0x80, 0x80000000), (0x8C, -1), (0x98, 1), (0xA4, 1)] {
            obj.put(ubase + at + 4 * k, &d(v));
        }
    }
    // The radio list's callback of its choice, none or one.
    if form == RADIO_FORM {
        let hook = if cx.rng.random() < 0.6 { entry(cx, "cdecl1") } else { 0 };
        obj.put(0x14, &d(hook));
    }
    obj.put(uform + 0x130, &d(0));
    cx.st.write_sparse(a, &obj);
    cx.ctx.set(Ids(ids));
    // Its pictures, look and sizes, and its form's surface, which its measure and draws read.
    engine_choice_draw::complete(cx, edge, a, a + form, a + base, form == RADIO_FORM)?;
    Ok(a)
}

/// `make` of its defaults: a check box.
pub fn check_box(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    make(cx, edge, SIZE, FORM, BASE)
}

/// The popup's choices (ui's popup-choices), with each member's vbtable (CHOICES_VBTABLES), its
/// rows' count in the shared list part and the picture grid's count at 0x128.
fn choices(cx: &mut Cx, edge: Option<usize>, memory: bool) -> R<i64> {
    let kind = None;
    choices_kind(cx, edge, memory, kind)
}

/// The same of the kind given, for the dispatch's own kinds (popup_dispatch).
pub fn choices_of(cx: &mut Cx, kind: i64) -> R<i64> {
    choices_kind(cx, None, false, Some(kind))
}

fn choices_kind(cx: &mut Cx, edge: Option<usize>, memory: bool, of: Option<i64>) -> R<i64> {
    let a = place(cx, CHOICES_SIZE)?;
    if memory {
        let bytes = cx.rng.randbytes(CHOICES_SIZE as usize);
        cx.st.write(a, &bytes);
    }
    for (at, vb) in CHOICES_VBTABLES {
        let t = place(cx, 12)?;
        cx.st.write(t, &words(&vb));
        cx.st.write(a + at, &d(t));
    }
    let kind = match of {
        Some(k) => k,
        None => edge_or_choice(cx, edge, &CHOICE_KINDS),
    };
    if memory {
        return Ok(a);
    }
    cx.st.write(a + 0x204, &d(kind));
    let (part, form) = (a + 4 + CHOICES_VBTABLE[2], a + 4 + CHOICES_VBTABLE[1]);
    let (w, h) = (cx.rng.randrange(0, 400), cx.rng.randrange(0, 300));
    cx.st.write(part + 0x60, &words(&[w, h]));
    // The shared rows, which the radio list's and the check box's measures go through.
    // A check box chosen for the dispatch has a row at least, as a popup of the check box kind has its
    // choices (its draw of a row divides by its rows a column, 0x0061e870).
    let n = if of == Some(1) { cx.rng.randrange(1, 9) } else { cx.rng.randrange(0, 9) } as usize;
    let ids = sample_ids(cx, n);
    let b = rows_without_arena(cx, &ids, &NAMES)?;
    cx.st.write(part + 0xC0, &b);
    cx.ctx.set(Ids(ids));
    if kind == 1 || kind == 16 {
        let member = a + if kind == 1 { 0x84 } else { 0x60 };
        engine_choice_draw::complete(cx, None, member, form, part, kind == 16)?;
    }
    if kind == 2 {
        // The list box's (the choices themselves): what its measure reads, and its form's flags
        // and surface.
        engine_list_box_draw::measure_fields(cx, a, part, n as i64)?;
        cx.st.write(form + 0x9C, &d(cx.rng.choice(&[0, 0x20, 0x40])));
        let surface = engine_choice_draw::surface_bytes(cx, None)?;
        cx.st.write(form + 0x274, &surface);
    }
    cx.st.write(a + 0x128, &d(cx.rng.randrange(0, 9)));
    // The list box's layout (0x14), which its draw rewrites.
    cx.st.write(a + 0x14, &d(cx.rng.randrange(0, 4)));
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "popup-choices-memory" => {
            // Its one call (0x0060f8cc, in popup_construct) pushes 1: no class derives from the
            // choices, so they are always the most derived.
            derived(cx).popup_choices = 1;
            int(choices(cx, None, true)?)
        }
        "popup-choices-derived" => int(derived(cx).popup_choices),
        "popup-choices-full" => int(choices(cx, edge, false)?),
        // The choices from their form, its surface and their list part, which their vtables' slots
        // are called with: the vtordisps before the form and the list part 0, as the constructor
        // sets them (0x00619266, 0x00619270).
        "popup-choices-form" | "popup-choices-surface" | "popup-choices-part" => {
            let a = choices(cx, edge, false)?;
            cx.st.write(a + CHOICES_FORM - 4, &d(0));
            cx.st.write(a + CHOICES_PART - 4, &d(0));
            int(a + match base {
                "popup-choices-form" => CHOICES_FORM,
                "popup-choices-surface" => CHOICES_FORM + 0x274,
                _ => CHOICES_PART,
            })
        }
        "popup-choices-kind" => {
            // popup_show passes the popup's kind (0x00611bc5, its +0x166c), which
            // popup_clear_choices and the script's reader set to 1, 2, 4 or 0x10
            // (civ3/ui/popup_reset.cpp, civ3/ui/popup_script.cpp); the list box's (2) attach needs
            // a list box of its own, which the choices' test object is not (its own tests have one).
            int(edge_or_choice(cx, edge, &[1, 4, 16]))
        }
        "radio-list" => int(make(cx, edge, RADIO_SIZE, RADIO_FORM, RADIO_BASE)?),
        "radio-list-form" => int(make(cx, edge, RADIO_SIZE, RADIO_FORM, RADIO_BASE)? + RADIO_FORM),
        "radio-list-surface" => int(make(cx, edge, RADIO_SIZE, RADIO_FORM, RADIO_BASE)? + RADIO_FORM + 0x274),
        "radio-list-part" => int(make(cx, edge, RADIO_SIZE, RADIO_FORM, RADIO_BASE)? + RADIO_BASE),
        "check-box-part" => int(check_box(cx, edge)? + BASE),
        "control-parent-or-null" => {
            let e = edge_or_randrange(cx, edge, 3);
            if e == 0 {
                return int(0);
            }
            let p = place(cx, 0x274)?;
            let flags = if e == 1 { 0x1000 } else { cx.rng.choice(&[0, 0x20, 0x40]) };
            cx.st.write(p + 0x9C, &d(flags));
            int(p)
        }
        "radio-list-derived" => int(derived(cx).radio_list),
        "radio-list-memory" => {
            let is_derived = match edge {
                Some(e) => e == 1,
                None => cx.rng.random() < 0.5,
            };
            let a = place(cx, RADIO_SIZE)?;
            let bytes = cx.rng.randbytes(RADIO_SIZE as usize);
            cx.st.write(a, &bytes);
            let t = place(cx, 12)?;
            cx.st.write(t, &words(&[0, RADIO_FORM, RADIO_BASE]));
            if is_derived {
                cx.st.write(a, &d(t));
            }
            // The list part's colours, which the constructor copies, as its part's constructor (a
            // stub here) leaves them.
            cx.st.write(a + RADIO_BASE + 0x80, &d(0x80000000));
            derived(cx).radio_list = if is_derived { 0 } else { 1 };
            int(a)
        }
        "check-box-memory" => {
            let is_derived = match edge {
                Some(e) => e == 1,
                None => cx.rng.random() < 0.5,
            };
            let a = place(cx, SIZE)?;
            let bytes = cx.rng.randbytes(SIZE as usize);
            cx.st.write(a, &bytes);
            if is_derived {
                let t = place(cx, 12)?;
                cx.st.write(t, &words(&[0, FORM, BASE]));
                cx.st.write(a, &d(t));
            }
            derived(cx).check_box = if is_derived { 0 } else { 1 };
            int(a)
        }
        "check-box-derived" => int(derived(cx).check_box),
        "check-box" => int(check_box(cx, edge)?),
        "check-box-form" => int(check_box(cx, edge)? + FORM),
        "check-box-id" => {
            let e = edge_or_randrange(cx, edge, 3);
            let ids = &cx.ctx.get::<Ids>().unwrap().0;
            if e < 2 && !ids.is_empty() {
                return int(if e == 0 { ids[0] } else { ids[ids.len() - 1] });
            }
            int(missing(ids))
        }
        "check-box-row" => {
            let n = cx.ctx.get::<Ids>().unwrap().0.len() as i64;
            let e = edge_or_randrange(cx, edge, 3);
            int(if e == 0 && n != 0 {
                cx.rng.randrange_to(n)
            } else if e == 1 {
                n
            } else {
                n + 1
            })
        }
        "check-box-mask" => int(match edge {
            Some(e) => [0, 1, 0xFF, 0x5A][e],
            None => cx.rng.getrandbits(8),
        }),
        _ => panic!("engine_check_box: no kind {base}"),
    }
}

/// The check box's guests and those like it.
pub fn box_guests() -> Vec<&'static str> {
    join(&[&["thiscall0", "cdecl1", "menu_surface_rect", "menu_surface_area"], drawing::GUEST_NAMES, drawing::GUEST_NAMES])
}

fn kinds() -> Vec<KindDecl> {
    let g = box_guests();
    vec![
        KindDecl::new("popup-choices-memory", 1),
        KindDecl::new("popup-choices-derived", 1),
        kind("popup-choices-full", 9, &g),
        kind("popup-choices-form", 9, &g),
        kind("popup-choices-surface", 9, &g),
        kind("popup-choices-part", 9, &g),
        KindDecl::new("popup-choices-kind", 3),
        KindDecl::new("radio-list-memory", 2),
        KindDecl::new("radio-list-derived", 1),
        kind("radio-list", 4, &g),
        kind("radio-list-form", 4, &g),
        kind("radio-list-surface", 4, &g),
        kind("radio-list-part", 4, &g),
        kind("check-box-part", 4, &g),
        KindDecl::new("control-parent-or-null", 3),
        KindDecl::new("check-box-memory", 2),
        KindDecl::new("check-box-derived", 1),
        kind("check-box", 4, &g),
        kind("check-box-form", 4, &g),
        KindDecl::new("check-box-id", 3),
        KindDecl::new("check-box-row", 3),
        KindDecl::new("check-box-mask", 4),
    ]
}

pub fn module() -> Module {
    civ3_gen_engine::common::module("engine_check_box", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
