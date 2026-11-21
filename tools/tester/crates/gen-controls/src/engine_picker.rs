//! The picker's states (civ3/ui/picker.cpp).
//!
//! - picker: a picker as its constructor, its creation and its adds leave it: its flags, its choice,
//!   its popup (its form's vtable and its choices' vbtable, whose list part's rows are a name list), its
//!   field (a form, with a jgl surface or none), its button (a form) and its drop list (a list box: its
//!   vbtable, its form's vtable and its list part's rows); where it shows its choices in its popup
//!   (with_popup) only the popup's rows have choices, else only the drop list's;
//! - picker-id: the id of its choice the text snippets ask the name of (its `chosen`): a row's, the
//!   first's or the last's, one no row has, or -1, the constructor's;
//! - picker-memory, picker-field-memory: the memory a picker and its field are constructed in;
//! - picker-field, picker-field-surface: a field as its constructor leaves it, and its surface part (its
//!   surface's deleting destructor's `this`);
//! - picker-parent: the window picker_set_parent's callers pass, the screen's form;
//! - picker-sprites: the three sprites a screen gives a picker's field or button, or the defaults
//!   (combo_set_topbar's and combo_set_buttons' arrays);
//! - picker-defaults: the defaults of every picker as the front end sets them (three sprites of the
//!   heap, with their deleting destructor) or as the start leaves them (none).

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::{Sparse, M32};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, rl, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;

use crate::engine_check_box::{named_rows, sample_ids};
use crate::engine_list_controls::missing;
use crate::ui_parts::begin;

pub const SIZE: i64 = 0x34BC;
pub const POPUP: i64 = 0x24;
pub const FIELD: i64 = 0x215C;
pub const BUTTON: i64 = 0x26E4;
pub const DROP: i64 = 0x2DB8;
const FIELD_SIZE: i64 = 0x588;
// The popup's choices' vbptr (0x146c in the popup) and their list part (0x1bec in the popup): the
// third vbtable entry places the part.
const CHOICES_VBPTR: i64 = POPUP + 0x146C;
pub const CHOICES_PART: i64 = POPUP + 0x1BEC;
// The drop list's vbptr (+4) and its virtual bases: its form at 0x64 and its list part at 0x5dc from
// the vbptr (the vbtable at 0x0067213c).
const DROP_VBPTR: i64 = DROP + 4;
pub const DROP_FORM: i64 = DROP_VBPTR + 0x64;
const DROP_PART: i64 = DROP_VBPTR + 0x5DC;
const ROWS: i64 = 0xC0;
pub const NAMES: [&[u8]; 4] = [b"Rome", b"Very Large", b"Regent", b"x"];
pub const GUESTS: &[&str] = &["thiscall0", "thiscall1", "picker_surface_width", "picker_surface_height"];

/// The picker's ids.
pub struct Ids(pub Vec<i64>);

fn callbacks() -> Vec<(String, Guest)> {
    // A jgl surface's width and height (its slots 0xd8 and 0xdc): the field's, which creation makes
    // at the size its caller gives, a screen's control's.
    vec![
        ("picker_surface_width".to_owned(), g(0, rl(&["and eax, 0x1ff", "ret"])).this().returns(answers::span(0, 0x1FF, "a control's surface, within the screen"))),
        ("picker_surface_height".to_owned(), g(0, rl(&["and eax, 0xff", "ret"])).this().returns(answers::span(0, 0xFF, "a control's surface, within the screen"))),
    ]
}

/// A jgl surface whose width and height its slots give, or none (a field not yet made).
fn surface(cx: &mut Cx) -> R<i64> {
    if cx.rng.random() < 0.2 {
        return Ok(0);
    }
    let s = place(cx, 8)?;
    write_table(cx, s, &[(0xD8, "picker_surface_width"), (0xDC, "picker_surface_height")])?;
    Ok(s)
}

pub fn picker(cx: &mut Cx, edge: Option<usize>, chosen: bool) -> R<i64> {
    let a = place(cx, SIZE)?;
    picker_at(cx, a, edge, chosen, None)
}

/// `picker`'s, made at `a`, a screen's member: its choices' ids `ids` where given (the screen's own,
/// which its set-up adds), else as many as `picker` draws.
pub fn picker_at(cx: &mut Cx, a: i64, edge: Option<usize>, chosen: bool, ids: Option<&[i64]>) -> R<i64> {
    let (uform, upopup) = (DROP_FORM as usize, POPUP as usize);
    let mut obj = Sparse::new(SIZE as usize);
    let e = edge_or_randrange(cx, edge, 8);
    let with_popup = match edge {
        Some(_) => e & 1 != 0,
        None => cx.rng.random() < 0.5,
    };
    let flags = (if with_popup { 4 } else { 0 }) | cx.rng.choice(&[0, 1, 2, 8, 9, 3]);
    obj.put(4, &[cx.rng.randrange_to(2) as u8]);
    obj.put(5, &[flags as u8]);
    let choice = if e == 2 { -1 } else { cx.rng.randrange(0, 40) };
    obj.put(0x1C, &d(choice));
    // The popup's form, and its choices' vbtable and rows.
    obj.put(upopup, &d(table(cx, &[(4, "thiscall1"), (8, "thiscall0")])?));
    let t = place(cx, 12)?;
    cx.st.write(t, &words(&[0, 0, CHOICES_PART - CHOICES_VBPTR]));
    obj.put(CHOICES_VBPTR as usize, &d(t));
    // The drop list's vbtable and form.
    let t = place(cx, 12)?;
    cx.st.write(t, &words(&[-4, DROP_FORM - DROP_VBPTR, DROP_PART - DROP_VBPTR]));
    obj.put(DROP_VBPTR as usize, &d(t));
    obj.put(uform, &d(table(cx, &[(4, "thiscall1"), (8, "thiscall0")])?));
    // The rows: the list its choices are in has a few (none, one, the civilizations' 31), the other none.
    let mut n: usize = match edge {
        Some(_) => [0, 1, 3, 31, 2, 0, 5, 8][e],
        None => cx.rng.choice(&[0, 1, 2, 3, 5, 8, 16, 31]),
    };
    if chosen {
        // A picker that is drawn has its choices: its screen adds them before it shows it.
        n = n.max(1);
    }
    let ids = match ids {
        Some(ids) => ids.to_vec(),
        None => sample_ids(cx, n),
    };
    let rows = named_rows(cx, &ids, &NAMES)?;
    let empty = named_rows(cx, &[], &NAMES)?;
    obj.put((CHOICES_PART + ROWS) as usize, if with_popup { &rows } else { &empty });
    obj.put((DROP_PART + ROWS) as usize, if with_popup { &empty } else { &rows });
    // Its field and button.
    let (field, button) = (FIELD as usize, BUTTON as usize);
    obj.put(field, &d(table(cx, &[(4, "thiscall1"), (8, "thiscall0")])?));
    obj.put(field + 0x274 + 4, &d(surface(cx)?));
    obj.put(field + 0x574, &d(a));
    obj.put(button, &d(table(cx, &[(4, "thiscall1"), (8, "thiscall0"), (0x124, "thiscall0")])?));
    obj.put(button + 0xA0, &d(cx.rng.choice(&[0, 4, 5, 8, 0xC, 0xD])));
    let over = if with_popup { place(cx, 0x274)? } else { 0 };
    obj.put(0x34B0, &d(over));
    cx.st.write_sparse(a, &obj);
    cx.ctx.set(Ids(ids));
    Ok(a)
}

fn field(cx: &mut Cx) -> R<i64> {
    let a = place(cx, FIELD_SIZE)?;
    let mut obj = Sparse::new(FIELD_SIZE as usize);
    // Its vtables, which the destructors write anew.
    obj.put(0, &d(cx.rng.getrandbits(32)));
    obj.put(0x274, &d(cx.rng.getrandbits(32)));
    let owner = if cx.rng.randrange_to(2) == 0 { 0 } else { place(cx, SIZE)? };
    obj.put(0x574, &d(owner));
    obj.put(0x578, &[0; 16]);
    cx.st.write_sparse(a, &obj);
    Ok(a)
}

/// `picker-id`.
pub fn picker_id(cx: &mut Cx, edge: Option<usize>) -> R<Val> {
    let e = edge_or_randrange(cx, edge, 4);
    let ids = &cx.ctx.get::<Ids>().unwrap().0;
    if e < 2 && !ids.is_empty() {
        return int(if e == 0 { ids[0] } else { ids[ids.len() - 1] });
    }
    if e == 3 {
        return int(M32);
    }
    int(missing(ids))
}

fn memory(cx: &mut Cx, size: i64) -> R<i64> {
    let a = place(cx, size)?;
    let bytes = cx.rng.randbytes(size as usize);
    cx.st.write(a, &bytes);
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "picker" => int(picker(cx, edge, false)?),
        "picker-chosen" => int(picker(cx, edge, true)?),
        "picker-id" => picker_id(cx, edge),
        "picker-memory" => int(memory(cx, SIZE)?),
        "picker-field-memory" => int(memory(cx, FIELD_SIZE)?),
        "picker-field" => int(field(cx)?),
        "picker-field-surface" => int(field(cx)? + 0x274),
        "picker-parent" => int(place(cx, 0x274)?),
        "picker-sprites" => {
            let a = place(cx, 12)?;
            let mut sprites = [0; 3];
            for s in &mut sprites {
                *s = place(cx, 0x2C)?;
            }
            cx.st.write(a, &words(&sprites));
            int(a)
        }
        "picker-defaults" => {
            let e = edge_or_randrange(cx, edge, 2);
            let mut sprites = [0; 3];
            if e != 0 {
                for s in &mut sprites {
                    *s = place(cx, 0x2C)?;
                    write_table(cx, *s, &[(0, "thiscall1")])?;
                }
            }
            Ok(Val::Bytes(whole(&words(&sprites))))
        }
        _ => panic!("engine_picker: no kind {base}"),
    }
}

fn kinds() -> Vec<KindDecl> {
    const KINDS: [(&str, i64); 10] = [
        ("picker", 8), ("picker-chosen", 8), ("picker-id", 4), ("picker-field-memory", 1), ("picker-memory", 1), ("picker-field", 2), ("picker-field-surface", 2),
        ("picker-parent", 1), ("picker-sprites", 2), ("picker-defaults", 2),
    ];
    KINDS.iter().map(|(b, e)| kind(b, *e, GUESTS)).collect()
}

pub fn module() -> Module {
    let mut m = civ3_gen_engine::common::module("engine_picker", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_picker", callbacks: callbacks(), ..Contribution::default() });
    m
}
