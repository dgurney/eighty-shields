//! The military advisor's screen (civ3/ui/advisor_military.cpp).
//!
//! - military-form: its form: a window's vtable with the slots its methods call;
//! - military-form-surface: the same form's surface, 0x274 into it, as the surface's vtable's
//!   destructor takes it;
//! - military-rows: one of its two tables of rows, each row a text, two numbers and a flag.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::Module;
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::{place as place_bytes, place_sparse};
use civ3_gen_world::cx::Cx;

const FORM_SIZE: usize = 0x28E00;
const SURFACE: i64 = 0x274;
const ROW: i64 = 0x1C;
const CLOSING: usize = 0x28D35;

fn form(cx: &mut Cx) -> R<i64> {
    let mut data = Sparse::new(FORM_SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x124, "thiscall0")])?));
    data.put(CLOSING, &[cx.rng.randrange_to(2) as u8]);
    place_sparse(cx, &data)
}

// A std::vector of rows (military_advisor_show's): empty or a few rows, with its storage or none yet,
// each row's own vector at 4 to 0xc, empty.
fn rows(cx: &mut Cx) -> R<i64> {
    let n = cx.rng.choice(&[0, 1, 3, 17]);
    let first = if n == 0 && cx.rng.random() < 0.5 {
        0
    } else {
        place_bytes(cx, &vec![0; (ROW * n.max(1)) as usize])?
    };
    let end = if first != 0 { first + ROW * n } else { 0 };
    place_bytes(cx, &words(&[0, first, end, end]))
}

fn value(cx: &mut Cx, base: &str) -> R<Val> {
    match base {
        "military-form" => int(form(cx)?),
        "military-form-surface" => int(form(cx)? + SURFACE),
        "military-rows" => int(rows(cx)?),
        _ => panic!("advisor_military: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        kind("military-form", 1, &["thiscall0"]).wide(),
        kind("military-form-surface", 1, &["thiscall0"]).wide(),
        kind("military-rows", 1, &["thiscall0"]),
    ];
    common::module("advisor_military", kinds, |cx, k: &Kind, _edge| {
        begin(cx, k);
        value(cx, k.base)
    })
}
