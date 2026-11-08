//! engine_picker_shown.py: the picker's states for its draw, creation, choices and input
//! (civ3/ui/picker.cpp).
//!
//! - picker-shown: a picker as its screen has it made, created and drawn: engine_picker's picker with
//!   its choices (a screen adds them before it creates it), its vtable (slot 0 its open, 4 its choice's
//!   notice, 8 its slot after a choice), its field (a form whose window has its area, its place and its
//!   parent, the screen's form, and a text surface whose jgl surface has a control's size), its field's
//!   and button's sprites (its own, or none where every picker's defaults are set, which the front end
//!   does before any screen makes one), its button (its jgl surface's rectangle), its drop list's form
//!   (its parent, which gives it the focus) and list part, its popup's lists and members as its
//!   constructor leaves them, and the creation's words: the button's width and height, the drop list's
//!   height and the window its popup opens over;
//! - picker-shown-field, picker-shown-popup, picker-shown-popup-surface, picker-shown-drop-form,
//!   picker-shown-drop-vbase: its field, its popup, its popup's surface part, its drop list's form and
//!   the drop list's form less its vtordisp (its thunk's `this`);
//! - picker-made: a picker as its constructor and its adds leave it, for its creation (its field's
//!   window not made: no jgl surface yet on the drop list's side, the field's surface's jgl one the
//!   screen's size);
//!
//! Every picker's default sprites (picker_field_defaults, picker_button_defaults) are set as the front
//! end sets them, or, now and then, none; jgl has the drawing world's slots, the screen's format (slot
//! 0xb4) and the blit of a rectangle (slot 0x30).
//! - picker-x, picker-y, picker-width, picker-height, picker-create-flags: the creation's place, size
//!   and flags as the screens pass them (constants in the screens' code: 0x2c to 0x2ae across, 0x56 to
//!   0x1b6 down, 0x5a to 0x12c wide, a list's height, and the flags 0 to 7 that 0x0048f6f5's and others'
//!   registers carry);
//! - picker-point: a point of the field's (its own area, or out of it);
//! - picker-shown-id: the id a screen chooses (engine_picker's picker-id, of the shown picker's rows);
//! - picker-screen: the window a picker is made in, the screen's form (the shown picker's);
//! - picker-own-sprites: the three sprites a screen gives a picker's field or button (the field's ends
//!   and middle, as high as each other).

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::pack;
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_engine::{drawing, engine_fonts, engine_surface_text};
use civ3_gen_files::scenario_list;
use civ3_gen_stubs::marks::ui::engine_text::PICKER_ANSWER;
use civ3_gen_world::cx::Cx;

use crate::engine_picker::{self, BUTTON, CHOICES_PART, DROP, DROP_FORM, FIELD, NAMES, POPUP};
use crate::ui_parts::{begin, join, list_box_bytes, slots_with, Row, LIST_BOX_SIZE};
use crate::{engine_check_box_form, engine_drop_list as dl, engine_list_box as lb};

/// `ctx["picker-defaults"]`, `ctx["picker-jgl"]`, `ctx["picker-screen"]`, `ctx["picker-shown"]`.
#[derive(Default)]
struct Keys {
    defaults: Option<([i64; 3], [i64; 3])>,
    jgl: bool,
    screen: i64,
    shown: i64,
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

/// A text surface's bytes whose jgl surface is `width` by `height`, with the slots a form's blit and
/// the picker's draws call.
pub fn jgl_surface(cx: &mut Cx, width: i64, height: i64) -> R<i64> {
    let surface = engine_surface_text::value_int(cx, "drawing-text-surface", Some(2))?;
    let jgl = word(cx, surface + 4);
    drawing::world(cx)?;
    write_table(cx, jgl, &drawing::surface_slots_with(&[(0xD0, "drawing_get_clip")]))?;
    cx.st.write(jgl + 0xC, &words(&[width, height]));
    let clip = word(cx, jgl + 8);
    cx.st.write(clip, &pack("<iiii", &[0, 0, width, height]));
    Ok(surface)
}

fn sprite(cx: &mut Cx, width: i64, height: i64) -> R<i64> {
    let s = drawing::value_int(cx, "drawing-sprite", Some(2))?;
    cx.st.write(s + 0x10, &pack("<ii", &[width, height]));
    cx.st.write(s + 0x18, &pack("<ii", &[width, height]));
    Ok(s)
}

fn sprites(cx: &mut Cx, height: i64) -> R<[i64; 3]> {
    let (first, last) = (cx.rng.randrange(4, 12), cx.rng.randrange(4, 12));
    Ok([sprite(cx, first, height)?, sprite(cx, 4, height)?, sprite(cx, last, height)?])
}

/// Every picker's default sprites, the front end's, or none.
fn defaults(cx: &mut Cx) -> R<([i64; 3], [i64; 3])> {
    if let Some(known) = keys(cx).defaults {
        return Ok(known);
    }
    let on = cx.rng.random() < 0.8;
    let field = if on {
        let height = cx.rng.choice(&[20, 24]);
        sprites(cx, height)?
    } else {
        [0; 3]
    };
    let button = if on {
        let b = cx.rng.choice(&[18, 20, 25]);
        [sprite(cx, b, b)?, sprite(cx, b, b)?, sprite(cx, b, b)?]
    } else {
        [0; 3]
    };
    cx.st.write(cx.places["picker_field_defaults"], &words(&field));
    cx.st.write(cx.places["picker_button_defaults"], &words(&button));
    keys(cx).defaults = Some((field, button));
    Ok((field, button))
}

/// A form's window at `a`: its vtable, its place in its parent and its area (`width` by `height`),
/// and its surface.
fn form_window(cx: &mut Cx, a: i64, slots: Slots, width: i64, height: i64, parent: i64) -> R<()> {
    write_table(cx, a, slots)?;
    let (x, y) = (cx.rng.randrange(0, 700), cx.rng.randrange(0, 600));
    cx.st.write(a + 0x9C, &d(if parent != 0 { 0x20 } else { 0 }));
    cx.st.write(a + 0x130, &d(parent));
    cx.st.write(a + 0x1AC, &pack("<iiii", &[0, 0, width, height]));
    cx.st.write(a + 0x1BC, &pack("<iiii", &[x, y, x + width, y + height]));
    engine_check_box_form::surface_at(cx, a + 0x274)?;
    let surface = jgl_surface(cx, width, height)?;
    let jgl = read(cx, surface + 4, 4);
    cx.st.write(a + 0x278, &jgl);
    Ok(())
}

fn screen(cx: &mut Cx) -> R<i64> {
    if keys(cx).screen != 0 {
        return Ok(keys(cx).screen);
    }
    let a = place(cx, 0x574)?;
    // The slots the drop list's methods call of their parent too.
    form_window(cx, a, &slots_with(lb::PARENT_SLOTS, &[(0x130, "thiscall1")]), 1024, 768, 0)?;
    cx.st.write(a + 0x94, &[0; 12]);
    keys(cx).screen = a;
    Ok(a)
}

fn drop_list(cx: &mut Cx, a: i64, flags: i64, width: i64, owner: i64) -> R<()> {
    let ids = if flags & 4 == 0 { cx.ctx.get::<engine_picker::Ids>().unwrap().0.clone() } else { Vec::new() };
    let mut rows: Vec<Row> = Vec::with_capacity(ids.len());
    for i in ids {
        rows.push((i, cx.rng.choice(&NAMES), 1));
    }
    let slots = slots_with(lb::FORM_SLOTS, &[(4, "thiscall1"), (8, "thiscall0"), (0xC, "thiscall4")]);
    let list = list_box_bytes(cx, None, Some(rows), &slots)?;
    let mut obj = Sparse::new(dl::SIZE as usize);
    let (form, part) = (dl::FORM as usize, dl::BASE as usize);
    dl::copy(&list, &mut obj, 0, 0x60, 0);
    dl::copy(&list, &mut obj, lb::FORM as usize, LIST_BOX_SIZE - lb::FORM as usize, form);
    obj.put(0, &d(table(cx, &[(0, "thiscall1")])?));
    obj.put(4, &read(cx, a + DROP + 4, 4));
    obj.put(0x60, &d(a));
    obj.put(form - 4, &d(0));
    obj.put(part - 4, &d(0));
    obj.put(form + 0x130, &d(owner));
    let height = cx.rng.randrange(0x40, 0x113);
    let (x, y) = (cx.rng.randrange(0, 700), cx.rng.randrange(0, 600));
    obj.put(form + 0x1AC, &pack("<iiiiiiii", &[0, 0, width, height, x, y, x + width, y + height]));
    obj.put(part, &d(table(cx, &[(4, "thiscall4")])?));
    // Its form's style (a child window, or not yet made), its list part's flags and its text's styles
    // (the list part's reset's defaults or a screen's colours).
    obj.put(form + 0xA0, &d(cx.rng.choice(&[0, 2, 0xA])));
    obj.put(part + 0x24, &d(cx.rng.choice(&[0, 3, 0x10])));
    for k in 0..12 {
        let colour = 0x80000000 | cx.rng.randrange_to(0x8000);
        obj.put(part + 0x80 + 4 * k, &d(cx.rng.choice(&[-1, colour])));
    }
    cx.st.write_sparse(a + DROP, &obj);
    Ok(())
}

/// jgl with the drawing world's slots, the screen's format (0xb4) and the blit of a rectangle (0x30).
fn jgl(cx: &mut Cx) -> R<()> {
    if keys(cx).jgl {
        return Ok(());
    }
    let w = drawing::world(cx)?;
    let at = place(cx, 24)?;
    let t = table(cx, &[
        (0x30, "drawing_ok1"), (0x78, "drawing_new_palette"), (0x80, "drawing_new_sprite"), (0x90, "drawing_ok1"), (0x94, "drawing_destroy_sprite"), (0x9C, "drawing_ok3"),
        (0xA0, "drawing_get_scale"), (0xB4, "jgl_is_rgb565"), (0xB8, "drawing_ok0"), (0xBC, "drawing_ok0"), (0xC0, "drawing_ok2"), (0xC4, "drawing_ok0"),
    ])?;
    let mut bytes = d(t).to_vec();
    bytes.extend_from_slice(&read(cx, w.jgl + 4, 12));
    cx.st.write(at, &bytes);
    cx.st.write(cx.places["jgl"], &d(at));
    keys(cx).jgl = true;
    Ok(())
}

fn picker(cx: &mut Cx, edge: Option<usize>, made: bool) -> R<i64> {
    // The picker first: the data region has room for it before the world's objects. A shown picker has
    // its choices (its screen adds them before it creates it); one being made may have none yet.
    let a = engine_picker::picker(cx, edge, !made)?;
    jgl(cx)?;
    engine_fonts::world(cx, 4)?;
    // The popups' fourth font, which a picker that draws its background gives its field: the engine's
    // start makes it.
    let fourth = engine_fonts::font_live(cx)?;
    cx.st.write(cx.places["popup_fonts"] + 0xC, &d(fourth));
    let (field_defaults, button_defaults) = defaults(cx)?;
    let mut flags = read(cx, a + 5, 1)[0] as i64;
    if let Some(e) = edge {
        flags = (flags & !0xB) | [0, 1, 8, 9, 0, 1, 8, 9][e] | if e == 1 || e == 6 { 2 } else { 0 };
    }
    cx.st.write(a + 5, &[flags as u8]);
    cx.st.write(a + 4, &[cx.rng.randrange_to(2) as u8]);
    write_table(cx, a, &[(0, "thiscall0"), (4, "thiscall1"), (8, "thiscall0")])?;
    let owner = screen(cx)?;
    // Its sprites: its own, or none where the defaults are set.
    let own = field_defaults[0] == 0 || cx.rng.random() < 0.4;
    // One being made may have no sprites of its own where the defaults are not set either (its
    // creation then fails).
    let bare = made && field_defaults[0] == 0 && cx.rng.random() < 0.2;
    let height = cx.rng.choice(&[20, 24]);
    let fs = if own && !bare { sprites(cx, height)? } else { [0; 3] };
    let bsize = cx.rng.choice(&[18, 20, 25]);
    let bs = if (own || button_defaults[0] == 0) && !(made && cx.rng.random() < 0.2) {
        let s = sprite(cx, bsize, bsize)?;
        [s; 3]
    } else {
        [0; 3]
    };
    cx.st.write(a + 0x3494, &words(&[fs[0], fs[1], fs[2], bs[0], bs[1], bs[2]]));
    let width = cx.rng.randrange(0x5A, 0x12D);
    // Its field: a form in the screen's.
    form_window(cx, a + FIELD, &[(4, "thiscall1"), (8, "thiscall0"), (0xC, "thiscall4"), (0xD4, "thiscall1")], width, height, owner)?;
    if made {
        // Not created yet: its field's window is not made.
        cx.st.write(a + FIELD + 0x1AC, &[0; 16]);
    }
    cx.st.write(a + FIELD + 0x574, &d(a));
    cx.st.write(a + FIELD + 0x578, &pack("<iiii", &[0, 0, width - bsize, height]));
    let first = cx.rng.choice(&[0, 0, 1]);
    let second = cx.rng.choice(&[0, 0, 1]);
    let cursor = cx.rng.choice(&[0x7F89, 0x7F00]);
    cx.st.write(a + FIELD + 0x208, &words(&[first, 0, 0, second, cursor]));
    // Its button: its jgl surface's rectangle.
    write_table(cx, a + BUTTON, &[(4, "thiscall1"), (8, "thiscall0"), (0x124, "thiscall0")])?;
    let bsurface = jgl_surface(cx, bsize, bsize)?;
    let button_jgl = read(cx, bsurface + 4, 4);
    cx.st.write(a + BUTTON + 0x278, &button_jgl);
    // Its drop list: a list box (ui.py's) 4 bytes on from its own word, with the picker's rows where it
    // shows its choices in it, its picker at +0x60, its form's parent the screen.
    drop_list(cx, a, flags, width, owner)?;
    cx.st.write(a + CHOICES_PART + 0x30, &d(width));
    cx.st.write(a + CHOICES_PART + 0x60, &d(cx.rng.choice(&[0, 0, width])));
    cx.st.write(a + DROP + 8, &d(cx.rng.choice(&[0, 2])));
    // Its popup's flags, its choices' byte 8, its lists and members.
    cx.st.write(a + POPUP + 0x1F80, &d(cx.rng.choice(&[0, 2, 0x80, 0x82])));
    cx.st.write(a + POPUP + 0x1468 + 8, &d(cx.rng.choice(&[0, 1])));
    cx.st.write(a + POPUP + 0x274, &d(cx.rng.getrandbits(32)));
    // Its popup's name lists (its texts' at 0x1418 and the one at 0x13e8) as the popup's constructor
    // leaves them: empty, their bases' arena.
    for at in [0x1418, 0x13E8] {
        let mut b = scenario_list::constructed(cx.rng, cx.places);
        b[0x28..0x2C].copy_from_slice(&d(cx.places["arena_object_vtable"]));
        b[0x2C..0x30].copy_from_slice(&d(cx.rng.getrandbits(32)));
        cx.st.write(a + POPUP + at, &b);
    }
    cx.st.write(a + POPUP + 0x2134, &d(a));
    // Its creation's words: the button's width and height, the drop list's height, and the window its
    // popup opens over.
    let (x, y) = (cx.rng.randrange(0, 700), cx.rng.randrange(0, 600));
    cx.st.write(a + 0x8, &pack("<iii", &[x, y, bsize]));
    let list_height = cx.rng.randrange(0x40, 0x113);
    cx.st.write(a + 0x14, &pack("<ii", &[list_height, bsize]));
    cx.st.write(a + 0x34AC, &d(owner));
    // The name of its current choice, which the stub of picker_selected_text answers
    // (engine_text.PICKER_ANSWER).
    let name = place(cx, 16)?;
    let mut text = cx.rng.choice(&NAMES).to_vec();
    text.push(0);
    cx.st.write(name, &text);
    cx.st.write(PICKER_ANSWER, &d(name));
    let font = if cx.rng.random() < 0.3 { engine_fonts::font_live(cx)? } else { 0 };
    cx.st.write(a + 0x34B4, &d(font));
    keys(cx).shown = a;
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "picker-shown" => return int(picker(cx, edge, false)?),
        "picker-made" => return int(picker(cx, edge, true)?),
        "picker-screen" => return int(keys(cx).screen),
        "picker-shown-id" => return engine_picker::picker_id(cx, edge),
        "picker-shown-field" => return int(picker(cx, edge, false)? + FIELD),
        "picker-shown-popup" => return int(picker(cx, edge, false)? + POPUP),
        "picker-shown-popup-surface" => return int(picker(cx, edge, false)? + POPUP + 0x274),
        "picker-shown-drop-form" | "picker-shown-drop-vbase" => return int(picker(cx, edge, false)? + DROP_FORM),
        _ => {}
    }
    // Python draws this for each of the rest, whether it uses it or not.
    let e = edge_or_randrange(cx, edge, 3);
    match base {
        "picker-x" => {
            let v = cx.rng.randrange(0x2C, 0x2AF);
            int([0x2C, 0x2AE, v][e])
        }
        "picker-y" => {
            let v = cx.rng.randrange(0x56, 0x1B7);
            int([0x56, 0x1B6, v][e])
        }
        "picker-width" => {
            let v = cx.rng.randrange(0x5A, 0x12D);
            int([0x5A, 0x12C, v][e])
        }
        "picker-height" => {
            let v = cx.rng.randrange(0x40, 0x113);
            int([0x40, 0x112, v][e])
        }
        "picker-create-flags" => int(edge_or_randrange(cx, edge, 8) as i64),
        "picker-own-sprites" => {
            let a = place(cx, 12)?;
            let height = cx.rng.choice(&[18, 20, 24]);
            let s = sprites(cx, height)?;
            cx.st.write(a, &words(&s));
            int(a)
        }
        "picker-point" => {
            let field = keys(cx).shown + FIELD;
            let right = signed(cx, field + 0x580);
            int([0, right - 1, right + 3][e])
        }
        _ => panic!("engine_picker_shown: no kind {base}"),
    }
}

fn kinds() -> Vec<KindDecl> {
    let g = join(&[
        &["thiscall0", "thiscall1", "thiscall2", "thiscall4", "cdecl1", "jgl_is_rgb565", "picker_surface_width", "picker_surface_height"],
        drawing::GUEST_NAMES,
        engine_fonts::NAMES,
    ]);
    vec![
        kind("picker-shown", 8, &g).wide(),
        kind("picker-shown-field", 4, &g).wide(),
        kind("picker-shown-popup", 2, &g).wide(),
        kind("picker-shown-popup-surface", 2, &g).wide(),
        kind("picker-shown-drop-form", 2, &g).wide(),
        kind("picker-shown-drop-vbase", 2, &g).wide(),
        kind("picker-made", 6, &g).wide(),
        kind("picker-x", 3, &g),
        kind("picker-y", 3, &g),
        kind("picker-width", 3, &g),
        kind("picker-height", 3, &g),
        kind("picker-create-flags", 8, &g),
        kind("picker-point", 3, &g),
        kind("picker-own-sprites", 2, &g),
        kind("picker-shown-id", 4, &g).wide(),
        kind("picker-screen", 1, &g),
    ]
}

pub fn module() -> Module {
    civ3_gen_engine::common::module("engine_picker_shown", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
