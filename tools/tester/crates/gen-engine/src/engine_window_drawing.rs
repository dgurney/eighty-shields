//! The windows' and forms' drawing methods (issue #296): their frame
//! surfaces made and drawn, their backgrounds and surfaces drawn into the screen. Windows come
//! from engine_windows' trees, so their geometry, flags and style follow creation.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::{pack_into, unpack1};
use civ3_gen::state::M32;
use civ3_gen_core::registry::Module;
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, l, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;

use crate::common::*;
use crate::engine_window_parts::{self, SCREEN_RECTS};
use crate::{drawing, engine_windows};

// The frame sprites' indices that a form copies from window_frame_defaults (window_create,
// flags 0x30000000).
const FORM_SPRITES: usize = 11;

pub fn guests() -> Vec<&'static str> {
    let mut names = engine_window_parts::guests();
    names.extend_from_slice(&["window_color_key", "window_title_hook", "window_new_surface", "jgl_hwnd"]);
    names
}

/// The jgl with its surfaces' slots.
struct JglSurfaces(i64);

/// A frame surface (a Surface of the window's, made by window_create and sized by
/// window_draw_frame), with or without its jgl surface; its jgl surface answers the frame's
/// slots: the colour key (0xc0), the end of a drawing (0xc4) and its clip (0xd0, 0xd4). `live`
/// is whether it has its jgl surface for sure.
fn surface(cx: &mut Cx, live: bool) -> R<i64> {
    jgl(cx)?;
    let edge = if live { 3 } else { cx.rng.choice(&[0, 2, 3, 3]) };
    let a = drawing::value_int(cx, "drawing-surface", Some(edge))?;
    let js = word(cx, a + 4);
    if js != 0 {
        let slots = drawing::surface_slots_with(&[(0xC0, "window_color_key"), (0xC4, "thiscall0"), (0xD0, "drawing_get_clip")]);
        write_table(cx, js, &slots)?;
    }
    Ok(a)
}

/// A window of a tree (engine_windows), as a plain window or a form, with its four frame
/// surfaces (window_create makes all four or fails), its title and its frame's colours and
/// margin; a form with its own surface and, for a frame of sprites (flag 0x10000000), its
/// sprites.
fn window(cx: &mut Cx, edge: Option<usize>, form: bool) -> R<i64> {
    let obj = engine_windows::value_int(cx, "window-tree", edge)?;
    let size = if form { 0x574 } else { 0x274 };
    let a = place(cx, size)?;
    let mut data = vec![0u8; size as usize];
    data[0..0x274].copy_from_slice(&read(cx, obj, 0x274));
    let t = table(cx, &[
        (0x11C, "thiscall2"), (0x124, "thiscall0"), (0x134, "thiscall0"), (0x138, "thiscall1"), (0x13C, "thiscall1"), (0x140, "thiscall2"),
        (0x168, "thiscall2"), (0x120, if form { "window_is_form" } else { "window_not_form" }),
    ])?;
    pack_into("<I", &mut data, 0, &[t]);
    let mut flags = unpack1("<I", &data, 0x9C);
    // Flags that creation passes through and that only the drawing reads: the title's
    // alignment, a frame of sprites, a copy's mode and the background surface.
    flags |= cx.rng.choice(&[0, 0, 0x10000, 0x40000]);
    if form {
        flags |= cx.rng.choice(&[0, 0x10000000, 0x10000000, 0x1000000, 0x40000000]);
    }
    pack_into("<I", &mut data, 0x9C, &[flags]);
    for i in 0..4 {
        let s = surface(cx, false)?;
        pack_into("<I", &mut data, 0x11C + 4 * i, &[s]);
    }
    if cx.rng.randrange_to(3) != 0 {
        let text: &[u8] = *cx.rng.choice_ref(&[&b"Title"[..], &b""[..], &b"Advisor's Report"[..]]);
        let t = string(cx, text)?;
        pack_into("<I", &mut data, 0x14C, &[t]);
    }
    let font = drawing::font(cx)?;
    pack_into("<I", &mut data, 0x164, &[font]);
    pack_into("<I", &mut data, 0x168, &[0]);
    let colour = cx.rng.choice(&[0, 0x80000000, 0x8000FFFF, 0x40]);
    pack_into("<I", &mut data, 0x16C, &[colour]);
    let mut colours = [0; 4];
    for c in &mut colours {
        *c = cx.rng.choice(&[-1, 0, 0x80000000, 0xC0]) & M32;
    }
    pack_into("<4I", &mut data, 0x170, &colours);
    let title_colour = cx.rng.choice(&[0x80FFFFFF, 0xC0]);
    pack_into("<I", &mut data, 0x18C, &[title_colour]);
    let shadow = cx.rng.choice(&[0x80000000, 0x10]);
    pack_into("<I", &mut data, 0x190, &[shadow]);
    let buttons = cx.rng.choice(&[0, 1, 3]);
    pack_into("<i", &mut data, 0x194, &[buttons]);
    let margin = cx.rng.choice(&[0, 4]);
    pack_into("<i", &mut data, 0x198, &[margin]);
    // The background surface's cell keeps the constructor's zero; the fill colour.
    pack_into("<I", &mut data, 0x19C, &[0]);
    pack_into("<I", &mut data, 0x1A0, &[1]);
    let frame_colour = cx.rng.choice(&[0, 0x80000000, 0x40]);
    pack_into("<I", &mut data, 0x160, &[frame_colour]);
    pack_into("<I", &mut data, 0xB0, &[a]);
    if form {
        let own = surface(cx, true)?;
        data[0x274..0x274 + 0x2B8].copy_from_slice(&read(cx, own, 0x2B8));
        if flags & 0x30000000 != 0 || cx.rng.randrange_to(2) != 0 {
            for i in 0..FORM_SPRITES {
                if cx.rng.randrange_to(5) != 0 {
                    let sprite = drawing::value_int(cx, "drawing-sprite", Some(2))?;
                    pack_into("<I", &mut data, 0x52C + 4 * i, &[sprite]);
                }
            }
        }
        if flags & 0x40000000 != 0 {
            // A Surface (surface_construct's vtable: no delegate, slot 0x10).
            let background = surface(cx, false)?;
            write_table(cx, background, &[(0x10, "drawing_ok0")])?;
            pack_into("<I", &mut data, 0x568, &[background]);
        }
        if cx.rng.randrange_to(2) != 0 {
            pack_into("<I", &mut data, 0x56C, &[entry(cx, "window_title_hook")]);
        }
        if flags & 0x1000000 != 0 {
            for i in 0..3 {
                let v = cx.rng.choice(&[0, 0, 1, 0x80]);
                pack_into("<I", &mut data, 0xA4 + 4 * i, &[v]);
            }
        }
    }
    cx.st.write(a, &data);
    Ok(a)
}

/// The window system's jgl (engine_window_parts), which also makes surfaces (slot 0x7c,
/// a live jgl surface whose create, slot 4, succeeds) and destroys them (0x8c), for the surfaces
/// that the drawing makes again (surface_init).
pub fn jgl(cx: &mut Cx) -> R<i64> {
    if let Some(j) = cx.ctx.get::<JglSurfaces>() {
        return Ok(j.0);
    }
    let jgl = engine_window_parts::jgl(cx)?;
    let made = drawing::value_int(cx, "drawing-surface", Some(3))?;
    let js = word(cx, made + 4);
    let slots = drawing::surface_slots_with(&[(0x04, "drawing_ok4"), (0xC0, "window_color_key"), (0xC4, "thiscall0"), (0xD0, "drawing_get_clip")]);
    write_table(cx, js, &slots)?;
    cx.st.write(jgl + 0x14, &d(js));
    let slots = engine_window_parts::jgl_slots_with(&[(0x7C, "window_new_surface"), (0x8C, "drawing_ok1"), (0x20, "jgl_hwnd"), (0x150, "thiscall0")]);
    write_table(cx, jgl, &slots)?;
    cx.ctx.set(JglSurfaces(jgl));
    Ok(jgl)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "window-jgl-surfaces" => int(jgl(cx)?),
        "window-drawn" | "form-drawn" => int(window(cx, edge, base == "form-drawn")?),
        "window-draw-which" => {
            // All four parts, or the first: slot 0x138's callers pass -1 (window_draw_frame
            // 0x006071d1, window_frame_surface's only caller passes it -1) or 0 (0x00605317), and
            // slot 0x140's -1 (0x00609368, 0x00602ab8) or 0 (0x00605325); the parts' overrides
            // forward theirs (popup_draw_picture 0x006140bc, 0x0062cde0), form_draw_frame_parts
            // to window_draw_frame_parts (0x0060319d).
            let which = [-1, 0][edge_or_randrange(cx, edge, 2)];
            if which == 0 {
                let at = if cx.ctx.function == "window_draw_frame_to_screen" { "s1" } else { "s0" };
                reached(cx, at, "0x00605290 draws the first part through slots 0x138 and 0x140 (0x00605317, 0x00605325)");
            }
            int(which & M32)
        }
        "window-draw-rect-or-null" => {
            // Slot 0x140's callers 0x00605325 and 0x00602ab8 pass none; its other one,
            // windows_redraw (0x00609368), and slot 0x13c's (form_draw_to_screen's, 0x00609385)
            // forward windows_redraw's own, which is never null (engine_window_parts,
            // window-tooltip-rect-or-null), and form_blit_rect's one caller passes a local
            // (0x0061b42a).
            if cx.ctx.function == "window_draw_frame_to_screen" && engine_window_parts::edge_zero_or_one_in(cx, edge, 3) {
                reached(cx, "s0", "slot 0x140's callers 0x00605325 and 0x00602ab8 pass none");
                return int(0);
            }
            let r = cx.rng.choice(&SCREEN_RECTS);
            int(rect(cx, r)?)
        }
        "form-resize-how" => int([1, 0, 2][edge_or_randrange(cx, edge, 3)]),
        "form-resize-size" => int([0, 64, 640][edge_or_randrange(cx, edge, 3)]),
        "window-color-key" => {
            // The colour key that start-up sets (0x0072fed8, at 0x0056c463): RGB555's magenta,
            // as jgl's IsRGB565 answers 0 (jgl/include/jgl/surface.h, SurfaceFormat).
            int(0x80007C1F)
        }
        _ => panic!("engine_window_drawing: no kind {base}"),
    }
}

fn callbacks() -> Vec<(String, Guest)> {
    vec![
        // A jgl surface's colour key (slot 0xc0): the start-up's, RGB555's magenta, which jgl's
        // surfaces clear to (jgl/include/jgl/surface.h, SurfaceLayout's clear_colour).
        (
            "window_color_key".to_owned(),
            g(0, l(&["mov eax, 0x80007c1f", "ret"])).this().returns(answers::one_of(&[0x80007C1F - (1 << 32)], "the colour key that start-up sets")),
        ),
        // jgl's new surface (slot 0x7c): the fixture's jgl surface, which the jgl object holds
        // at +0x14.
        (
            "window_new_surface".to_owned(),
            g(2, l(&["mov eax, dword ptr [ecx+0x14]", "ret 8"])).this().returns(answers::pointer("the fixture's live jgl surface", false)),
        ),
        // A form's background hook (+0x56c), cdecl (form, title, surface).
        ("window_title_hook".to_owned(), g(3, l(&["ret"]))),
    ]
}

pub fn module() -> Module {
    let names = guests();
    const KINDS: [(&str, i64); 8] = [
        ("window-jgl-surfaces", 1), ("window-drawn", 4), ("form-drawn", 4), ("window-draw-which", 2), ("window-draw-rect-or-null", 3),
        ("form-resize-how", 3), ("form-resize-size", 3), ("window-color-key", 1),
    ];
    let kinds = KINDS.iter().map(|(b, e)| kind(b, *e, &names)).collect();
    let mut m = crate::common::module("engine_window_drawing", kinds, |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_window_drawing", callbacks: callbacks(), ..Contribution::default() });
    m
}
