//! The forms that only one global each is of (civ3/ui/screen_statics.cpp), as the game holds
//! them for their deleting destructors: the form at its global, the only one there is, with its
//! window's and its surface part's vtables, whose destructors' callees are the stubs'.
//!
//! - unused-form, unused-form-surface: the form of a sprite that nothing else uses, or its surface
//!   part's place (0x274), where that part's slot 0xc is called;
//! - wonder-movie, wonder-movie-surface: the wonder's movie, the same;
//! - tile-info-surface: the tile's info box's surface part;
//! - tutorial-object: the tutorial, its DataIO's vtable and its popup's (0xd0).

use civ3_gen::args::{Kind, Val};
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_engine::common::{self, *};
use civ3_gen_world::cx::Cx;

const SURFACE: i64 = 0x274;
const TUTORIAL_POPUP: i64 = 0xD0;

/// The global's form, its random bytes but for its two vtables.
fn form(cx: &mut Cx, global: &str, size: usize, popup_at: i64) -> R<i64> {
    let at = cx.places[global];
    cx.st.write(at, &cx.rng.randbytes(size));
    let (window, part) = (format!("{global}_vtable"), format!("{global}_part_vtable"));
    if popup_at == 0 {
        cx.st.write(at, &d(cx.places[window.as_str()]));
        cx.st.write(at + SURFACE, &d(cx.places[part.as_str()]));
    } else {
        cx.st.write(at, &d(cx.places["tutorial_vtable"]));
        cx.st.write(at + popup_at, &d(cx.places["tutorial_popup_vtable"]));
        cx.st.write(at + popup_at + SURFACE, &d(cx.places["tutorial_popup_part_vtable"]));
    }
    Ok(at)
}

fn value(cx: &mut Cx, k: &Kind, _edge: Option<usize>) -> R<Val> {
    begin(cx, k);
    Ok(Val::Int(match k.base {
        "unused-form" => form(cx, "unused_form", 0x5AC, 0)?,
        "unused-form-surface" => form(cx, "unused_form", 0x5AC, 0)? + SURFACE,
        "wonder-movie" => form(cx, "wonder_movie", 0x1B6C, 0)?,
        "wonder-movie-surface" => form(cx, "wonder_movie", 0x1B6C, 0)? + SURFACE,
        "tile-info-surface" => form(cx, "tile_info", 0xC74, 0)? + SURFACE,
        "tutorial-object" => form(cx, "tutorial", 0x2794, TUTORIAL_POPUP)?,
        b => unreachable!("screen_statics: no kind {b}"),
    }))
}

pub fn module() -> civ3_gen_core::registry::Module {
    let kinds = ["unused-form", "unused-form-surface", "wonder-movie", "wonder-movie-surface", "tile-info-surface", "tutorial-object"]
        .iter()
        .map(|b| common::kind(b, 1, &[]).wide())
        .collect();
    common::module("screen_statics", kinds, value)
}
