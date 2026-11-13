//! The forms that only one global each is of (civ3/ui/screen_statics.cpp), as the game holds
//! them for their deleting destructors: the form at its global, the only one there is, with its
//! window's and its surface part's vtables, whose destructors' callees are the stubs'.
//!
//! - unused-form, unused-form-surface: the form of a sprite that nothing else uses, or its surface
//!   part's place (0x274), where that part's slot 0xc is called;
//! - wonder-movie, wonder-movie-surface: the wonder's movie, the same;
//! - tile-info-surface: the tile's info box's surface part;
//! - scenario-screen: the scenario screen, as its own methods find it (scenario_screen());
//! - tutorial-object: the tutorial, its DataIO's vtable and its popup's (0xd0); tutorial-popup,
//!   that popup.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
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

/// The scenario screen (civ3/ui/scenario_screen.cpp) as its run, paint and handlers find it: its
/// vtable's slots that they call (callbacks), its surface's jgl surface, its map's picture's (none
/// before a map's), its labels' lines, whether a description shows, its buttons and its list box,
/// whose window is its second virtual base (the game's vbtable).
fn scenario_screen(cx: &mut Cx) -> R<i64> {
    const SIZE: usize = 0x290C;
    let mut data = Sparse::new(SIZE);
    let vtable = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0xD4, "thiscall1"), (0x104, "thiscall1"), (0x110, "thiscall3"), (0x124, "thiscall0"), (0x128, "thiscall0")])?;
    data.put(0, &d(vtable));
    data.put(SURFACE as usize + 4, &d(crate::advisor_culture::jgl_surface(cx, 0.1)?));
    data.put(0x59C + 4, &d(crate::advisor_culture::jgl_surface(cx, 0.3)?));
    for k in 0..11usize {
        let text: &[u8] = cx.rng.choice(&[&b"Players:\0"[..], b"\0", b"Map Size\0", b"Select a scenario\0"]);
        data.put(0x958 + 0x104 * k, text);
    }
    data.put(0x1484, &d(cx.rng.choice(&[0, 1, 2, 2])));
    let control = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?;
    for at in [0x1488usize, 0x1B5C] {
        data.put(at, &d(control));
    }
    let vbtable = place(cx, 12)?;
    cx.st.write(vbtable, &words(&[0xFFFFFFFC, 0x60, 0x5D8]));
    data.put(0x2230 + 4, &d(vbtable));
    // Its window, the first virtual base (0x60 past the vbptr), whose slot 4 shows it.
    data.put(0x2230 + 4 + 0x60, &d(control));
    let a = place(cx, SIZE as i64)?;
    cx.st.write_sparse(a, &data);
    // The image that a PCX read gives a surface (marks::hall_of_fame::HOF_IMAGE).
    let image = crate::advisor_culture::jgl_surface(cx, 0.0)?;
    cx.st.write32(civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE, image);
    Ok(a)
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
        "scenario-screen" => scenario_screen(cx)?,
        "scenario-screen-surface" => scenario_screen(cx)? + SURFACE,
        "tutorial-popup" => {
            // Its two lists of names' vbtables, which its destructor reads its lists' virtual bases by
            // (the constructor's, name_list_construct's).
            let popup = form(cx, "tutorial", 0x2794, TUTORIAL_POPUP)? + TUTORIAL_POPUP;
            for list in [0x1418, 0x13e8] {
                cx.st.write(popup + list + 4, &d(cx.places["name_list_vbtable"]));
            }
            popup
        }
        b => unreachable!("screen_statics: no kind {b}"),
    }))
}

pub fn module() -> civ3_gen_core::registry::Module {
    let mut kinds: Vec<_> = ["unused-form", "unused-form-surface", "wonder-movie", "wonder-movie-surface", "tile-info-surface", "tutorial-object", "tutorial-popup"]
        .iter()
        .map(|b| common::kind(b, 1, &[]).wide())
        .collect();
    for b in ["scenario-screen", "scenario-screen-surface"] {
        kinds.push(common::kind(b, 1, &["surface_color_key", "surface_height", "surface_width", "thiscall0", "thiscall1", "thiscall3"]).wide());
    }
    common::module("screen_statics", kinds, value)
}
