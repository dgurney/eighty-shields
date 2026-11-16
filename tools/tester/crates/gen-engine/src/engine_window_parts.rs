//! The window manager's smaller methods (issue #296): the cursor a
//! window shows, its caption buttons, its frame's surfaces, the tooltip's rectangle and the
//! form's forwarders. Windows come from engine_windows' trees, so their geometry and style
//! follow creation.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{game_place, DATA};
use civ3_gen::pack::{pack_into, unpack1};
use civ3_gen::state::M32;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::consts::{TEXT_LEFT, TEXT_LINES, TEXT_LINE_AT};
use civ3_gen_stubs::guest::{cat, g, l, rl, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;

use crate::common::*;
use crate::drawing;
use crate::engine_regions::{self, Regions};
use crate::engine_windows;

// The cursor sprites' array (ui_styles_init 0x0054d3e0 loads them): every
// window_set_cursor_image caller passes 0x00a52240 + 0x2c * k, a constant or an index's, never
// null.
const CURSOR_SPRITES: i64 = 0x00A52240;
const CURSOR_SPRITE_COUNT: i64 = 16;

pub fn guests() -> Vec<&'static str> {
    let mut names = vec![
        "cdecl0", "cdecl1", "cdecl2", "thiscall0", "thiscall1", "thiscall2", "thiscall3", "thiscall4", "drawing_height", "drawing_get_clip",
        "drawing_clip", "window_region_handled", "window_key_one", "window_key_two", "window_hook_one", "window_hook_two", "window_is_form",
        "window_not_form", "window_link_press", "window_host_rect", "window_modal_poll", "window_modal_running", "jgl_window_init", "jgl_width",
        "jgl_height", "drawing_new_palette", "drawing_new_sprite", "drawing_destroy_sprite", "drawing_get_scale",
    ];
    names.extend_from_slice(drawing::GUEST_NAMES);
    distinct(&names)
}

/// The drawing world's jgl object (drawing::world), which it puts at the jgl global, with all
/// its slots (IsRGB565, 0xb4, which the text asks for an RGB colour, among them) and the window
/// system's too: its window's SetWindowPos (0x28), ScreenToClient (0x2c), the blit of a
/// rectangle (0x30) and GetWindowRect (0x38), the present's (0xa4) and the screen's size.
pub const JGL_SLOTS: Slots = &[
    (0x78, "drawing_new_palette"), (0x80, "drawing_new_sprite"), (0x90, "drawing_ok1"), (0x94, "drawing_destroy_sprite"), (0x9C, "drawing_ok3"),
    (0xA0, "drawing_get_scale"), (0xB4, "jgl_is_rgb565"), (0xB8, "drawing_ok0"), (0xBC, "drawing_ok0"), (0xC0, "drawing_ok2"), (0xC4, "drawing_ok0"),
    (0x28, "thiscall4"), (0x2C, "thiscall2"), (0x30, "thiscall1"), (0x38, "window_host_rect"), (0xA4, "thiscall1"), (0xA8, "jgl_width"), (0xAC, "jgl_height"),
];

/// jgl's slots and `more`, which a slot in both takes.
pub fn jgl_slots_with<'a>(more: Slots<'a>) -> Vec<(i64, &'a str)> {
    let mut out: Vec<(i64, &'a str)> = JGL_SLOTS.to_vec();
    out.extend_from_slice(more);
    out
}

/// What the kinds of a state tell each other.
#[derive(Default)]
pub struct Keys {
    /// 0 before the window system's jgl is made.
    window_jgl: i64,
    cursor_current: i64,
    /// Unset takes the sprites' size, and a set (0, 0) stays.
    cursor_size: Option<(i64, i64)>,
    redraw_windows: Option<Vec<i64>>,
    registration_parent: i64,
    modal_target: i64,
    modal_windows: Vec<i64>,
    hit_size: (i64, i64),
    typed: Option<([u8; 10], i64, i64)>,
    route_target: i64,
    route_other: i64,
    route_held: i64,
    input_modal: i64,
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

/// A live drawing surface's bytes, for an object embedded or at a global; its jgl
/// surface also takes the present's slot 0xc4 (end of a clip).
pub fn surface(cx: &mut Cx) -> R<Vec<u8>> {
    let at = drawing::value_int(cx, "drawing-surface-live", Some(2))?;
    let data = read(cx, at, 0x2B8);
    let jgl = unpack1("<I", &data, 4);
    if jgl != 0 {
        let slots = drawing::surface_slots_with(&[(0xC4, "thiscall0"), (0xD0, "drawing_get_clip")]);
        write_table(cx, jgl, &slots)?;
    }
    window_jgl(cx)?;
    Ok(data)
}

fn window_jgl(cx: &mut Cx) -> R<()> {
    if keys(cx).window_jgl != 0 {
        return Ok(());
    }
    let old = cx.ctx.get::<drawing::World>().unwrap().jgl;
    let mut data = read(cx, old, 16);
    data.extend_from_slice(&[0; 8]);
    let t = table(cx, JGL_SLOTS)?;
    pack_into("<I", &mut data, 0, &[t]);
    let jgl = place(cx, 24)?;
    cx.st.write(jgl, &data);
    cx.st.write(cx.places["jgl"], &d(jgl));
    keys(cx).window_jgl = jgl;
    Ok(())
}

/// Rectangles of the screen the game presents: a control's, a form's, the whole screen.
pub const SCREEN_RECTS: [[i64; 4]; 5] = [[0, 0, 1024, 768], [10, 20, 210, 44], [700, 600, 1020, 660], [0, 0, 0, 0], [-8, -8, 40, 40]];

// The tester's reserved dword 0xd8 (engine_windows' engine-jgl-loader uses it in
// engine_load_jgl's own tests, which do not stub it).
const ENGINE_START_JGL: i64 = DATA + 0xD8;

fn sprite(k: i64) -> i64 {
    // Where the tester keeps the image's array (an address of the image, as the callers' lea
    // and push give it).
    game_place(CURSOR_SPRITES + 0x2C * k)
}

/// Whether the edge is `n`, or a draw below `m` is not 0.
fn edge_is_or_draw(cx: &mut Cx, edge: Option<usize>, n: usize, m: i64) -> bool {
    match edge {
        Some(e) => e == n,
        None => cx.rng.randrange_to(m) != 0,
    }
}

/// Whether the edge is 0, or a draw below `m` is.
pub fn edge_zero_or_one_in(cx: &mut Cx, edge: Option<usize>, m: i64) -> bool {
    match edge {
        Some(e) => e == 0,
        None => cx.rng.randrange_to(m) == 0,
    }
}

pub fn value_int(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    value(cx, base, edge).map(|v| v.int())
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "window-cursor-world" => {
            let obj = engine_windows::value_int(cx, "window-tree", edge)?;
            // A window starts with no cursor image (window_construct) and keeps the last one
            // set.
            let current = if cx.rng.randrange_to(2) != 0 { sprite(cx.rng.randrange_to(CURSOR_SPRITE_COUNT)) } else { 0 };
            cx.st.write(obj + 0x208, &d(current));
            keys(cx).cursor_current = current;
            int(obj)
        }
        "window-cursor-image" => {
            // The same image again, which changes nothing, or another one.
            let current = keys(cx).cursor_current;
            let same = edge_zero_or_one_in(cx, edge, 3);
            if same && current != 0 {
                return int(current);
            }
            int(sprite(cx.rng.randrange_to(CURSOR_SPRITE_COUNT)))
        }
        "window-frame-reader" => {
            let obj = engine_windows::value_int(cx, "window-tree", edge)?;
            write_table(cx, obj, &[(0x138, "thiscall1"), (0x0C, "thiscall4")])?;
            for i in 0..4 {
                if cx.rng.randrange_to(2) != 0 {
                    let a = place(cx, 0x2B8)?;
                    cx.st.write(obj + 0x11C + 4 * i, &d(a));
                }
            }
            int(obj)
        }
        "window-tooltip-text" => {
            // The text of the tooltip shown (window_show_tip), or none. The only caller of
            // window_present_pending (0x0041f204) first shows a tip of a text and an anchor
            // that are never null (0x0041f1f3..0x0041f1ff), with the font that start-up sets.
            let shown = edge_is_or_draw(cx, edge, 1, 2);
            if !shown && cx.ctx.function != "window_present_pending" {
                return int(0);
            }
            if matches!(cx.ctx.function.as_str(), "window_cursor_erase" | "window_show_tip") {
                reached(cx, "g:window_tooltip_text", "window_show_tip 0x00609d3e keeps the shown tip's text until tooltip_hide 0x00609d77: the pointer moves (window_cursor_update's erases) and the next tip (its own hide at 0x00609c1d) find it");
            }
            let text = place(cx, 8)?;
            cx.st.write(text, b"Tip^two\0");
            int(text)
        }
        "window-tooltip-rect" => {
            // The rectangle window_show_tip leaves (placed inside the screen), or the loader's
            // zeros before the first tooltip.
            let r = edge_or_randrange(cx, edge, 3);
            Ok(Val::Bytes(whole(&words(&[[0, 0, 0, 0], [10, 20, 210, 44], [700, 600, 1020, 660]][r]))))
        }
        "window-fill-form" => {
            let surface = drawing::value_int(cx, "drawing-surface", edge)?;
            let form = place(cx, 0x574)?;
            let mut data = vec![0u8; 0x574];
            data[0x274..0x274 + 0x2B8].copy_from_slice(&read(cx, surface, 0x2B8));
            cx.st.write(form, &data);
            int(form)
        }
        "window-shown-form" => {
            // A window of a tree (its parents' open bits decide whether it is shown) as a form
            // with its surface.
            engine_windows::value_int(cx, "window-tree", edge)?;
            let chain = engine_windows::keys(cx).tree_targets.clone();
            let window = chain[cx.rng.randrange_to(chain.len() as i64) as usize];
            let form = place(cx, 0x574)?;
            let mut data = vec![0u8; 0x574];
            data[0..0x274].copy_from_slice(&read(cx, window, 0x274));
            data[0x274..0x274 + 0x2B8].copy_from_slice(&surface(cx)?);
            pack_into("<I", &mut data, 0xB0, &[form]);
            cx.st.write(form, &data);
            int(form)
        }
        "window-form-rect" => {
            // Never null: window_set_rect's callers pass a local's or a field's address
            // (0x004174ba..0x0062ca7e, which forwards 0x005586de's local), window_redraw_area's
            // only caller form_redraw its local (0x0060257a), window_redraw_rect's a local or a
            // field (0x004fb2a0, 0x005579fa, 0x005701b0).
            let r = [cx.rng.randrange(0, 8), cx.rng.randrange(0, 8), cx.rng.randrange(8, 64), cx.rng.randrange(8, 64)];
            int(rect(cx, r)?)
        }
        "window-tooltip-rect-or-null" => {
            // Never null: windows_redraw's callers pass a local (0x0060949e, 0x00609b33), the
            // tooltip's rectangle (0x00609d7c) or the paint's (engine_sink_paint 0x006300e8
            // forwards jgl's &rcPaint); window_redraw_area's none (0x00609443) never runs, as
            // its only caller, form_redraw, passes a local (0x0060257a).
            // window_present_rectangle's callers pass a local, the cursor's or the tooltip's
            // rectangle, or the paint's.
            let r = cx.rng.choice(&SCREEN_RECTS);
            int(rect(cx, r)?)
        }
        "window-tooltip-defaults" => {
            // ui_defaults: the tooltips' font (startup's) and fill colour (fonts_init's white,
            // RGB555's: civ3/game/install.cpp); +0x18 is never set.
            let mut result = whole(&[0; 0xA4]);
            result.put(0, &d(drawing::value_int(cx, "drawing-font", None)?));
            result.put(0x10, &d(cx.rng.choice(&[0x80000000, 0x80007FFF, 0xC0])));
            Ok(Val::Bytes(result))
        }
        "window-tip-text" => {
            // The texts of tooltips: one line, lines cut at '^', and "^^" for a '^' of the text.
            let texts: [&[u8]; 4] = [b"Tip", b"Line one^Line two", b"A^^B^C", b"^Lead^^^Tail"];
            let e = edge_or_randrange(cx, edge, 4);
            let a = string(cx, texts[e])?;
            // The sessions' text pointers fell in a citizen's bytes, a sample: a window keeps its own tip.
            reached_bytes(cx, a, "a window's tooltip text (button_set_tooltip, advisors_hover_tabs), not a citizen's bytes", texts[e].len() as i64 + 1);
            int(a)
        }
        "window-tip-anchor" => {
            let e = edge_or_randrange(cx, edge, 3);
            int(rect(cx, [[0, 0, 40, 24], [300, 200, 360, 230], [980, 700, 1024, 768]][e])?)
        }
        "window-screen-surface" | "window-pending-surface" => Ok(Val::Bytes(whole(&surface(cx)?))),
        "window-cursor-sprite" => {
            // The software cursor's sprite (cursor_update) or none. The cursor sprites are cut
            // 32 by 32 (0x0054afa0..0x0054afb2), and the size's only writers (0x00606c56,
            // 0x00606c64) take the shown one's; before the first it is the loader's zero.
            if edge_zero_or_one_in(cx, edge, 3) {
                keys(cx).cursor_size = Some(cx.rng.choice(&[(0, 0), (32, 32)]));
                if cx.ctx.function == "window_cursor_erase" {
                    reached(cx, "g:window_cursor_sprite", "window_cursor_update's frame cases erase without testing for a sprite (0x00606e24, 0x00606e3a, 0x00606e5e, 0x00606e6f, 0x00606e90, 0x00606eb1, 0x00606ed2)");
                }
                return int(0);
            }
            let sprite = drawing::value_int(cx, "drawing-sprite", Some(2))?;
            cx.st.write(sprite + 0x10, &words(&[32, 32, 32, 32]));
            keys(cx).cursor_size = Some((32, 32));
            int(sprite)
        }
        "window-cursor-width" | "window-cursor-height" => {
            let (w, h) = keys(cx).cursor_size.unwrap_or((32, 32));
            int((if base == "window-cursor-width" { w } else { h }) & M32)
        }
        "window-redraw-order" | "window-redraw-count" | "window-redraw-from" => {
            if keys(cx).redraw_windows.is_none() {
                engine_windows::value(cx, "window-manager-roots", edge)?;
                let vt = table(cx, &[(8, "thiscall0"), (0x0C, "thiscall4"), (0x13C, "thiscall1"), (0x140, "thiscall2")])?;
                let m = cx.ctx.get::<engine_windows::Manager>().unwrap().clone();
                for a in &m.all {
                    cx.st.write(*a, &d(vt));
                }
                keys(cx).redraw_windows = Some(m.order);
            }
            let order = keys(cx).redraw_windows.clone().unwrap();
            match base {
                "window-redraw-count" => int(order.len() as i64),
                "window-redraw-from" => {
                    let all = &cx.ctx.get::<engine_windows::Manager>().unwrap().all;
                    if all.is_empty() {
                        return int(0);
                    }
                    let mut list = vec![0];
                    list.extend_from_slice(all);
                    int(cx.rng.choice(&list))
                }
                _ => {
                    let mut list = order;
                    list.resize(512, 0);
                    Ok(Val::Bytes(whole(&words(&list))))
                }
            }
        }
        "text-field-form" | "text-field-surface" | "text-field-button" => {
            // The text field (0x0061f4a0): its parts' pointers at -0x88 from its form part
            // (+0x8c), whose vtordisp before it is the complete object's 0. The thunks of its
            // surface (+0x274 of the form) and its button (+0x578) reach the same form.
            let obj = place(cx, 0x700)?;
            let mut data = vec![0u8; 0x700];
            let vt = table(cx, &[(0xF0, "thiscall1")])?;
            let count = match edge {
                Some(e) if base == "text-field-form" => [0, 1, 10][e],
                _ => cx.rng.randrange_to(11),
            };
            for i in 0..10 {
                if i < count && cx.rng.randrange_to(4) != 0 {
                    let part = place(cx, 4)?;
                    cx.st.write(part, &d(vt));
                    pack_into("<I", &mut data, 4 + 4 * i as usize, &[part]);
                }
            }
            cx.st.write(obj, &data);
            let form = obj + 0x8C;
            int(form + match base {
                "text-field-form" => 0,
                "text-field-surface" => 0x274,
                _ => 0x578,
            })
        }
        "text-field-focus" => {
            // The focus thunk's virtual base: the field's window, its form part (+0x8c), where the
            // field's constructor (0x0061f4a0) has it and its vbtable leads (+0x8c from its vbptr),
            // whose control ring (window-focus-member's) the method reads. A window with a ring of
            // controls, or one of its controls (whose own ring is empty): the method takes the ring's
            // selected control or moves the focus as a window's.
            let member = engine_windows::value_int(cx, "window-focus-member", edge)?;
            let mut window = member;
            if cx.rng.randrange_to(2) != 0 {
                // The ring's path asks only the selected control (its slot 0x12c, the text
                // field's focus move).
                window = engine_windows::keys(cx).control_parent;
                let vt = table(cx, &[(0x12C, "thiscall0")])?;
                for control in engine_windows::keys(cx).control_members.clone() {
                    cx.st.write(control, &d(vt));
                }
            }
            let block = place(cx, 0x8C + 0x274)?;
            cx.st.write(block, &[0; 0x8C]);
            let form = block + 0x8C;
            engine_windows::move_ring_window(cx, window, form);
            let vbtable = place(cx, 8)?;
            cx.st.write(vbtable, &words(&[0, 0x8C]));
            cx.st.write(block, &d(vbtable));
            int(form)
        }
        "surface-color" => {
            // A surface colour: a palette index, or bit 31 and an RGB value.
            int(match edge_or_randrange(cx, edge, 4) {
                0 => cx.rng.randrange_to(256),
                1 => 0x80000000,
                2 => 0x80000000 | cx.rng.randrange_to(0x10000),
                _ => 255,
            })
        }
        "window-fill-target" => {
            // A form with its surface; one of flag 0x80000 draws through its parent, a form or
            // a plain window.
            let form = place(cx, 0x574)?;
            let mut data = vec![0u8; 0x574];
            data[0x274..0x274 + 0x2B8].copy_from_slice(&surface(cx)?);
            let flags = cx.rng.choice(&[0, 0x80000, 0x80020]);
            pack_into("<I", &mut data, 0x9C, &[flags]);
            let places = [cx.rng.randrange(0, 16), cx.rng.randrange(0, 32), cx.rng.randrange(-64, 960), cx.rng.randrange(-64, 700)];
            for (off, v) in [0x1AC, 0x1B0, 0x1BC, 0x1C0].into_iter().zip(places) {
                pack_into("<i", &mut data, off, &[v]);
            }
            if cx.rng.randrange_to(4) != 0 {
                let parent = place(cx, 0x574)?;
                let mut pdata = vec![0u8; 0x574];
                let is_form = if cx.rng.randrange_to(3) != 0 { "window_is_form" } else { "window_not_form" };
                let t = table(cx, &[(0x120, is_form)])?;
                pack_into("<I", &mut pdata, 0, &[t]);
                pdata[0x274..0x274 + 0x2B8].copy_from_slice(&surface(cx)?);
                cx.st.write(parent, &pdata);
                pack_into("<I", &mut data, 0x130, &[parent]);
            }
            cx.st.write(form, &data);
            int(form)
        }
        "window-fill-rect" => {
            let e = edge_or_randrange(cx, edge, 3);
            int(rect(cx, [[0, 0, 8, 8], [1, 2, 7, 5], [0, 0, 0, 0]][e])?)
        }
        "window-create-flags" => {
            // Creation flags of the callers of window_set_rect: constants and their
            // combinations with a frame's.
            let e = edge_or_randrange(cx, edge, 4);
            int([0, 0xA0, 0x1000020, 0x1000000][e])
        }
        "window-control-registration" => {
            // Creation's registration (0x00603e20, flag 0x100000) of a new window in its
            // parent's ring, before it sets its made bit; a parent of flag 0x1000 takes no
            // controls.
            engine_windows::value_int(cx, "window-focus-ring", edge)?;
            let parent = engine_windows::keys(cx).control_parent;
            if engine_windows::keys(cx).control_members.is_empty() && cx.rng.randrange_to(2) != 0 {
                cx.st.write(parent + 0x9C, &d(0x1000));
            }
            let obj = place(cx, 0x274)?;
            cx.st.write(obj, &[0; 0x274]);
            let flags = cx.rng.choice(&[0x100000, 0x100001, 0x300000]);
            cx.st.write(obj + 0x9C, &d(flags));
            cx.st.write(obj + 0xA0, &d(if flags & 0x1D != 0 { 2 } else { 0 }));
            cx.st.write(obj + 0x130, &d(parent));
            keys(cx).registration_parent = parent;
            cx.ctx.allocations_hold = false;
            int(obj)
        }
        "window-registration-parent" => int(keys(cx).registration_parent),
        "window-caption-owner" => {
            // A framed window with its caption buttons (forms whose surfaces give their
            // widths), some of the three missing.
            let obj = engine_windows::value_int(cx, "window-tree", edge)?;
            for i in 0..3 {
                if cx.rng.randrange_to(3) != 0 {
                    let button = place(cx, 0x574)?;
                    let mut data = vec![0u8; 0x574];
                    let root = engine_windows::keys(cx).tree_targets[0];
                    data[0..0x274].copy_from_slice(&read(cx, root, 0x274));
                    data[0x274..0x274 + 0x2B8].copy_from_slice(&surface(cx)?);
                    pack_into("<I", &mut data, 0x130, &[obj]);
                    cx.st.write(button, &data);
                    cx.st.write(obj + 0x150 + 4 * i, &d(button));
                }
            }
            let buttons = cx.rng.choice(&[0, 1, 3]);
            cx.st.write(obj + 0x194, &d(buttons));
            int(obj)
        }
        "window-resize-form" => {
            // A form of a window tree with its surface; its slot 0x54 may change the size it is
            // given.
            let obj = engine_windows::value_int(cx, "window-tree", edge)?;
            let form = place(cx, 0x574)?;
            let mut data = vec![0u8; 0x574];
            data[0..0x274].copy_from_slice(&read(cx, obj, 0x274));
            let t = table(cx, &[(0x54, "thiscall3"), (0x0C, "thiscall4")])?;
            pack_into("<I", &mut data, 0, &[t]);
            let more = cx.rng.choice(&[0, 0x80000000]);
            let flags = unpack1("<I", &data, 0x9C) | more;
            pack_into("<I", &mut data, 0x9C, &[flags]);
            data[0x274..0x274 + 0x2B8].copy_from_slice(&surface(cx)?);
            pack_into("<I", &mut data, 0xB0, &[form]);
            cx.st.write(form, &data);
            int(form)
        }
        "window-jgl" => int(jgl(cx)?),
        "window-modal-target" => {
            let obj = place(cx, 0x274)?;
            cx.st.write(obj, &[0; 0x274]);
            write_table(cx, obj, &[(4, "thiscall1"), (0x10, "thiscall0"), (0x114, "thiscall0"), (0x118, "window_modal_running")])?;
            cx.st.write(obj + 0xB0, &d(obj));
            keys(cx).modal_target = obj;
            int(obj)
        }
        "window-modal-poll" => {
            // A popup's poll of its own (0x0051b4e0, 0x00585280), or none.
            int(if edge_is_or_draw(cx, edge, 1, 2) { entry(cx, "window_modal_poll") } else { 0 })
        }
        "window-modal-other" => {
            let one = match edge {
                Some(e) => e == 1,
                None => cx.rng.randrange_to(3) == 0,
            };
            if !one {
                return int(0);
            }
            reached(cx, "s2", "slot 0x110's callers forward their own argument (0x00612a60 the popup run's [esp+0x44], 0x0050d81e its caller's) with no check");
            let other = place(cx, 0x274)?;
            cx.st.write(other, &[0; 0x274]);
            write_table(cx, other, &[(4, "thiscall1")])?;
            int(other)
        }
        "window-modal-defaults" => {
            // The stack's depth (four at most), the window that holds the input (none, the
            // target, or another) and the shown one.
            let count = edge_or_randrange(cx, edge, 5);
            let mut stack = Vec::with_capacity(count);
            for _ in 0..count {
                stack.push(place(cx, 0x274)?);
            }
            for w in &stack {
                cx.st.write(*w, &[0; 0x274]);
            }
            let top = stack.last().copied().unwrap_or(0);
            keys(cx).modal_windows = stack;
            let target = keys(cx).modal_target;
            let another = place(cx, 0x274)?;
            let held = cx.rng.choice(&[0, target, another]);
            if held != 0 && held != target {
                write_table(cx, held, &[(0x10, "thiscall0")])?;
            }
            let mut result = whole(&[0; 0xA4]);
            result.put(0x68, &d(held));
            result.put(0x70, &d(cx.rng.choice(&[0, target])));
            result.put(0x8C, &d(top));
            result.put(0x90, &d(count as i64));
            Ok(Val::Bytes(result))
        }
        "engine-file-window-title" => {
            // The file window's title (file_window_title, none before the start loads it), and
            // the "jackal" text's FILEWIN entry that the text reader's stub gives the load
            // (consts::TEXT_LINES): a title, or the end of the file.
            let title: &[u8] = if edge_is_or_draw(cx, edge, 1, 4) { b"Choose a file" } else { b"" };
            let at = string(cx, title)?;
            cx.st.write(TEXT_LINES, &d(at));
            cx.st.write(TEXT_LEFT, &d(if title.is_empty() { 0 } else { 1 }));
            let line = place(cx, 0x100)?;
            cx.st.write(line, b"\0");
            cx.st.write(TEXT_LINE_AT, &d(line));
            int(0)
        }
        "window-modal-stack" | "window-modal-others" => {
            let is_stack = base == "window-modal-stack";
            let stack = keys(cx).modal_windows.clone();
            let size = if is_stack { 8 } else { 4 };
            let mut values = if is_stack { stack } else { vec![0; stack.len()] };
            values.resize(size, 0);
            Ok(Val::Bytes(whole(&words(&values))))
        }
        "window-resize-target" | "window-fit-target" => {
            // A managed window (its clip follows): a form or a plain window, drawn by itself or
            // by another window; the fit's has scroll bars (forms in it), a resize callback, and
            // flag 0x40 that keeps them.
            let obj = engine_windows::value_int(cx, "window-tree", edge)?;
            let is_form = if cx.rng.randrange_to(2) != 0 { "window_is_form" } else { "window_not_form" };
            write_table(cx, obj, &[(8, "thiscall0"), (0x0C, "thiscall4"), (0x54, "thiscall3"), (0x58, "thiscall0"), (0x5C, "thiscall2"), (0x134, "thiscall0"), (0x120, is_form)])?;
            if cx.rng.randrange_to(3) == 0 {
                let owner = place(cx, 0x274)?;
                cx.st.write(owner, &[0; 0x274]);
                write_table(cx, owner, &[(0x0C, "thiscall4")])?;
                cx.st.write(obj + 0xB0, &d(owner));
            }
            if base == "window-fit-target" {
                let flags = word(cx, obj + 0x9C) | cx.rng.choice(&[0, 0, 0x40]);
                cx.st.write(obj + 0x9C, &d(flags));
                let resized = if cx.rng.randrange_to(2) != 0 { entry(cx, "cdecl2") } else { 0 };
                cx.st.write(obj + 0x230, &d(resized));
                for off in [0x26C, 0x270] {
                    if cx.rng.randrange_to(3) != 0 {
                        let bar = place(cx, 0x574)?;
                        let mut data = vec![0u8; 0x574];
                        data[0..0x274].copy_from_slice(&read(cx, obj, 0x274));
                        let t = table(cx, &[(0x0C, "thiscall4")])?;
                        pack_into("<I", &mut data, 0, &[t]);
                        pack_into("<I", &mut data, 0x130, &[obj]);
                        pack_into("<I", &mut data, 0x9C, &[0]);
                        pack_into("<I", &mut data, 0xA0, &[4]);
                        pack_into("<I", &mut data, 0x22C, &[0]);
                        pack_into("<I", &mut data, 0xB0, &[bar]);
                        data[0x274..0x274 + 0x2B8].copy_from_slice(&surface(cx)?);
                        cx.st.write(bar, &data);
                        cx.st.write(obj + off, &d(bar));
                    }
                }
            }
            int(obj)
        }
        "window-hit-owner" => {
            // A window whose frame the pointer is over, with its resize width and caption
            // height (its setters'), and the caption flags.
            let obj = engine_windows::value_int(cx, "window-tree", edge)?;
            let flags = word(cx, obj + 0x9C) | cx.rng.choice(&[0, 1, 0x10, 0x4000000]);
            cx.st.write(obj + 0x9C, &d(flags));
            let width = cx.rng.choice(&[0, 20, 35]);
            cx.st.write(obj + 0x1EC, &d(width));
            let height = cx.rng.choice(&[0, 3, 8]);
            cx.st.write(obj + 0x1F0, &d(height));
            let r = read(cx, obj + 0x1BC, 16);
            let at = |k: usize| unpack1("<i", &r, k);
            keys(cx).hit_size = ((at(8) - at(0)) & M32, (at(12) - at(4)) & M32);
            int(obj)
        }
        "window-hit-x" | "window-hit-y" => {
            // The pointer's point in the frame's coordinates: at its edges, inside, or outside
            // where a captured pointer is.
            let hit = keys(cx).hit_size;
            let size = if base.ends_with("-y") { hit.1 } else { hit.0 };
            let size = if size < 0x80000000 { size } else { 0 };
            let choices = [0, 2, 7, size - 2, size.div_euclid(2), -5];
            let v = match edge {
                Some(e) => choices[e],
                None => {
                    let other = cx.rng.randrange(-8, size + 8);
                    cx.rng.choice(&[choices[0], choices[1], choices[2], choices[3], choices[4], choices[5], other])
                }
            };
            int(v & M32)
        }
        "window-route-dispatch" => {
            // The window the pointer's dispatch last reached, which the press bridges' dispatch
            // reads before it sets it.
            int(engine_windows::keys(cx).dispatch_initial)
        }
        "engine-start-jgl" => {
            // jgl's object, which engine_load_jgl's stub gives the start (ENGINE_START_JGL); the
            // global itself is the loader's zero, as engine_start's one caller (0x0056c31a) runs
            // before anything loads jgl.
            let obj = place(cx, 4)?;
            write_table(cx, obj, &[(4, "jgl_window_init")])?;
            cx.st.write(ENGINE_START_JGL, &d(obj));
            int(0)
        }
        "engine-jgl-hook" => {
            // The C runtime's initializers run in their table's order (0x00680368: 0x00603320,
            // 0x00603340, 0x00603390): the jgl sink's vtable is set (0x00603330) before the
            // surfaces' initializers.
            int(cx.places["window_jgl_hook_vtable"])
        }
        "engine-static-surface" => {
            // A surface the initializers before this one constructed (surface_construct's
            // vtable, 0x005fc463).
            int(cx.places["surface_vtable"])
        }
        "form-background-hook" => {
            // The popups' background painter that title_load_art sets (0x0054b1bc, in
            // startup_init's startup_load_art) before any form is made; only where
            // labels_load fails does startup_init return first (0x004c8da3), and 0x004c9170 then
            // refreshes the palace view's form (0x004c91ae) and the exit destroys the forms.
            if matches!(cx.ctx.function.as_str(), "form_reset" | "form_destruct") && edge_zero_or_one_in(cx, edge, 4) {
                reached(cx, "g:popup_background_hook", "a failed labels_load returns from startup_init before title_load_art sets it; 0x004c91ae then refreshes the palace view and the exit destroys the forms");
                return int(0);
            }
            int(entry(cx, "cdecl0"))
        }
        "window-route-x" => engine_windows::value(cx, "window-region-x", edge),
        "window-route-y" => engine_windows::value(cx, "window-region-y", edge),
        "window-pointer-coordinate" => {
            // A caller's local, the pointer's coordinate on the screen.
            let a = place(cx, 4)?;
            let v = match edge {
                Some(e) => [0, 511, 1023][e],
                None => cx.rng.randrange(0, 1600),
            };
            cx.st.write(a, &d(v));
            int(a)
        }
        "window-host" => {
            // The host window's window: none before the main screen sets it, this one, or
            // another. The map view's start sets it (0x004e2b3f, in 0x004c8da0's game start)
            // before any of window_from_pointer's callers' screens run, and its later setters
            // pass windows (0x0053f808, 0x005b1afc, 0x005b1b81, 0x004a9f7a).
            let targets = engine_windows::keys(cx).tree_targets.clone();
            let mut mode = edge_or_randrange(cx, edge, 3);
            if cx.ctx.function == "window_from_pointer" && mode == 0 {
                mode = 2;
            }
            if mode == 1 && !targets.is_empty() {
                return int(cx.rng.choice(&targets));
            }
            int(if mode == 0 { 0 } else { place(cx, 0x274)? })
        }
        "window-reset-button" => {
            // A button as its constructor or a use leaves it: its repeat timer (an engine timer
            // at +0x57c) in any of the timer's states.
            let timer = engine_windows::value_int(cx, "engine-timer", edge)?;
            let a = place(cx, 0x6D4)?;
            let mut data = vec![0u8; 0x6D4];
            data[0x57C..0x57C + 0x30].copy_from_slice(&read(cx, timer, 0x30));
            let repeat = cx.rng.choice(&[1000, 50]);
            pack_into("<i", &mut data, 0x630, &[repeat]);
            cx.st.write(a, &data);
            int(a)
        }
        "window-typed-text" | "window-typed-keys" | "window-typed-cursor" | "window-typed-char" => typed(cx, base, edge),
        "window-route-target" => int(route_target(cx, edge)?),
        "window-route-held" | "window-route-held2" => {
            // The window that the press gave the pointer to, of either button, or none (a
            // release with no press, after a modal loop forgot it).
            let target = keys(cx).route_target;
            if base == "window-route-held2" && keys(cx).route_held != 0 {
                return int(0);
            }
            let choice = edge_or_randrange(cx, edge, 3);
            let held = [0, target, keys(cx).route_other][choice];
            if base == "window-route-held" {
                keys(cx).route_held = held;
                if held == 0 {
                    reached(cx, "g:hovered_window", "a modal loop (window_run_modal 0x0060543e), pump_discard_mouse 0x00626a62, a window's open or close (0x0060504f, 0x00605213) or the activation (0x006305f2) forget the press before its release");
                }
            } else if held != 0 {
                reached(cx, "g:hovered_window2", "the presses keep a window pressed with the alternate mode there (0x00608a69, 0x00608bf8) until the release");
            }
            int(held)
        }
        "window-input-defaults" => {
            let windows = [owned_window(cx)?, owned_window(cx)?, owned_window(cx)?];
            let mut result = whole(&[0; 0xA4]);
            let mode = edge_or_randrange(cx, edge, 4);
            // The modal stack's top, the window holding the input, the shown one.
            let modal = if mode == 0 { windows[0] } else { 0 };
            let held = if mode <= 1 { windows[1] } else { 0 };
            let shown = if mode <= 2 { windows[2] } else { 0 };
            result.put(0x8C, &d(modal));
            result.put(0x90, &d(if modal != 0 { 1 } else { 0 }));
            result.put(0x70, &d(held));
            result.put(0x98, &d(shown));
            keys(cx).input_modal = modal;
            Ok(Val::Bytes(result))
        }
        "window-input-popup" => {
            if keys(cx).input_modal == 0 {
                return int(0);
            }
            if edge_zero_or_one_draw(cx, edge) {
                return int(0);
            }
            int(owned_window(cx)?)
        }
        _ => panic!("engine_window_parts: no kind {base}"),
    }
}

/// Whether the edge is 0, or a draw below 2 is not 0.
fn edge_zero_or_one_draw(cx: &mut Cx, edge: Option<usize>) -> bool {
    match edge {
        Some(e) => e == 0,
        None => cx.rng.randrange_to(2) != 0,
    }
}

/// The drawing world's jgl with the window system's slots (`window_jgl`), which the surfaces'
/// world puts at the global.
pub fn jgl(cx: &mut Cx) -> R<i64> {
    drawing::value(cx, "drawing-jgl", None)?;
    window_jgl(cx)?;
    Ok(keys(cx).window_jgl)
}

/// A window whose drawing owner (+0xb0) is itself or another window, as window_construct and
/// the owner's setters leave it.
fn owned_window(cx: &mut Cx) -> R<i64> {
    let a = place(cx, 0x274)?;
    cx.st.write(a, &[0; 0x274]);
    let owner = if cx.rng.randrange_to(2) != 0 { a } else { place(cx, 0x274)? };
    if owner != a {
        cx.st.write(owner, &[0; 0x274]);
        cx.st.write(owner + 0xB0, &d(owner));
    }
    cx.st.write(a + 0xB0, &d(owner));
    Ok(a)
}

fn typed(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    let keys_at = cx.places["typed_keys"];
    if keys(cx).typed.is_none() {
        // The ring holds the last ten characters typed; "mdebug" (its last letter typed now, or
        // already) toggles the debug window.
        let mut ring = [0u8; 10];
        for b in &mut ring {
            *b = cx.rng.choice(b"abcdegmu ");
        }
        let cursor = cx.rng.randrange_to(10);
        let mode = cx.rng.randrange_to(3);
        if mode != 0 {
            let word: &[u8] = if mode == 1 { b"mdebug" } else { b"mdebu" };
            // window_character writes its character at the cursor, then compares back from
            // there; key_sequence_differs reads from it.
            let last = if mode == 1 { cursor } else { cursor - 1 };
            for (k, ch) in word.iter().rev().enumerate() {
                ring[(last - k as i64).rem_euclid(10) as usize] = *ch;
            }
        }
        keys(cx).typed = Some((ring, cursor, mode));
    }
    let (ring, cursor, mode) = keys(cx).typed.unwrap();
    match base {
        "window-typed-text" => int(cx.places["str_mdebug"]),
        "window-typed-keys" => Ok(Val::Bytes(whole(&ring))),
        "window-typed-cursor" => int(keys_at + cursor),
        _ => {
            // A WM_CHAR's character, any byte (the high ones sign-extend).
            if mode == 2 || edge == Some(1) {
                return int(b'g' as i64);
            }
            let any = cx.rng.randrange_to(256);
            int(cx.rng.choice(&[b'a' as i64, b'b' as i64, b'g' as i64, b'm' as i64, b'z' as i64, b'9' as i64, b' ' as i64, b'\r' as i64, any]))
        }
    }
}

/// A window that a button's press reaches: the pointer dispatch's window (engine_windows'
/// window-pointer-input), as a form with the hypertext links of the text drawn last on its
/// surface, or a plain one.
fn route_target(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let obj = engine_windows::value_int(cx, "window-pointer-input", edge)?;
    let data = read(cx, obj, 0x274);
    let form = cx.rng.randrange_to(3) != 0;
    let mut slots = engine_windows::POINTER_SLOTS.to_vec();
    slots.extend_from_slice(&[
        (0x120, if form { "window_is_form" } else { "window_not_form" }), (0x160, "window_link_press"), (0x164, "window_link_press"),
        (0x50, "window_region_handled"), (0x6C, "thiscall2"), (0xA0, "thiscall2"),
    ]);
    let size = if form { 0x574 } else { 0x274 };
    let a = place(cx, size)?;
    let mut full = vec![0u8; size as usize];
    full[0..0x274].copy_from_slice(&data);
    let t = table(cx, &slots)?;
    pack_into("<I", &mut full, 0, &[t]);
    if form {
        let links = engine_regions::regions(cx, None, Regions::Plain)?;
        full[0x274 + 0xB4..0x274 + 0x114].copy_from_slice(&read(cx, links, 0x60));
        for i in 0..0x28 {
            // A link's target: a number, -1 for a name in a block, -2 none.
            let number = cx.rng.randrange(0, 100);
            let target = cx.rng.choice(&[-1, -2, number]);
            pack_into("<i", &mut full, 0x274 + 0x114 + 4 * i, &[target]);
            if target == -1 {
                let name = place(cx, 8)?;
                cx.st.write(name, b"Link\0");
                pack_into("<I", &mut full, 0x274 + 0x1B4 + 4 * i, &[name]);
            }
        }
    }
    if cx.rng.randrange_to(2) != 0 {
        let parent = place(cx, 0x274)?;
        cx.st.write(parent, &[0; 0x274]);
        write_table(cx, parent, &[(0x130, "thiscall1")])?;
        cx.st.write(parent + 0xA0, &d(5));
        pack_into("<I", &mut full, 0x130, &[parent]);
    }
    pack_into("<I", &mut full, 0xB0, &[a]);
    cx.st.write(a, &full);
    let other = place(cx, 0x274)?;
    cx.st.write(other, &[0; 0x274]);
    keys(cx).route_target = a;
    keys(cx).route_other = other;
    engine_windows::keys(cx).dispatch_initial = a;
    Ok(a)
}

fn callbacks() -> Vec<(String, Guest)> {
    let handled = answers::one_of(&[0, 1], "the link handlers return whether they took the press (base vtable 0x006713c8)");
    let mut host = l(&["push edx", "mov edx, dword ptr [esp+8]"]);
    host.extend(rl(&["and eax, 0x3ff", "mov dword ptr [edx], eax", "mov dword ptr [edx+8], eax"]));
    host.extend(rl(&["and eax, 0x1ff", "mov dword ptr [edx+4], eax", "mov dword ptr [edx+12], eax", "pop edx", "mov eax, 1", "ret 4"]));
    vec![
        ("window_is_form".to_owned(), g(0, l(&["mov eax, ecx", "ret"])).this().returns(answers::this(""))),
        ("window_not_form".to_owned(), g(0, l(&["xor eax, eax", "ret"])).this().returns(answers::one_of(&[0], "the plain window's slot 0x120, 0x005f9930"))),
        ("window_link_press".to_owned(), g(2, rl(&["and eax, 1", "ret 8"])).this().returns(handled)),
        // GetWindowRect of the host window (jgl's slot 0x38): its corner somewhere on the desktop.
        ("window_host_rect".to_owned(), g(1, host).this().returns(answers::one_of(&[0, 1], "GetWindowRect's BOOL"))),
        ("window_modal_poll".to_owned(), g(0, rl(&["and eax, 1", "ret"])).returns(answers::one_of(&[0, 1], "a popup's poll: whether its loop goes on"))),
        ("window_modal_running".to_owned(), g(0, rl(&["and eax, 1", "ret"])).this().returns(answers::one_of(&[0, 1], "slot 0x118: whether the window still runs"))),
        // jgl's GetCursorPos (slot 0x2c): the pointer's place on the screen, from a queue's value each,
        // within 32 pixels of a 1024 by 768 screen's edges or at its middle; TRUE.
        ("jgl_cursor_pos".to_owned(), g(2, cat(&[&l(&["push edx", "mov edx, dword ptr [esp+8]"]),
            &rl(&["push ecx", "mov ecx, eax", "and eax, 0x1f", "test ecx, 0x20", "jz 7f", "add eax, 0x3e0", "7:", "test ecx, 0x40", "jz 8f", "mov eax, 0x1f4", "8:", "pop ecx", "mov dword ptr [edx], eax"]), &l(&["mov edx, dword ptr [esp+12]"]),
            &rl(&["push ecx", "mov ecx, eax", "and eax, 0x1f", "test ecx, 0x20", "jz 7f", "add eax, 0x2e0", "7:", "test ecx, 0x40", "jz 8f", "mov eax, 0x1f4", "8:", "pop ecx", "mov dword ptr [edx], eax"]), &l(&["pop edx", "mov eax, 1", "ret 8"])]))
            .this().returns(answers::one_of(&[1], "GetCursorPos's BOOL"))),
        // An image's pixel at (x, y) (slot 0x1c of the advisors' map view's pictures): the address of its
        // 16-bit pixel, in rows of 32 from its 0x10.
        ("image_pixel".to_owned(), g(2, l(&["mov eax, dword ptr [esp+8]", "shl eax, 5", "add eax, dword ptr [esp+4]",
            "lea eax, [ecx+eax*2+0x10]", "ret 8"])).this().returns(answers::pointer("an image's pixel's address", false))),
        // jgl's module (slot 0x24), the game's instance.
        ("jgl_instance".to_owned(), g(0, l(&["mov eax, 0x400000", "ret"])).this().returns(answers::one_of(&[0x400000], "the game's module"))),
        ("jgl_window_init".to_owned(), g(4, rl(&["and eax, 1", "ret 16"])).this().returns(answers::one_of(&[0, 1], "jgl's Init 0x1003b400: 0 or 1"))),
    ]
}

/// The recompiled window methods these call, recorded with their arguments, and the subsystems
/// that the engine's start and shutdown call, each with what it can return.
fn stubs() -> Vec<(String, Guest)> {
    let zero = |why: &'static str| answers::one_of(&[0], why);
    let mut out = vec![
        // The module's object, which the start's world keeps at ENGINE_START_JGL, or none.
        (
            "engine_load_jgl",
            g(1, rl(&["test al, 1", "jz 1f", "xor eax, eax", "ret", "1:", &format!("mov eax, dword ptr [{ENGINE_START_JGL:#x}]"), "ret"]))
                .game()
                .returns(answers::pointer("jgl's object (engine_load_jgl), or none", true)),
        ),
        ("engine_ui_init", g(2, l(&["xor eax, eax", "ret"])).game().returns(zero("civ3/engine/startup.cpp returns 0"))),
        ("palette_manager_init", g(1, l(&["ret"])).game()),
        ("palette_make", g(0, l(&["ret"])).this().game()),
        ("palette_present", g(0, l(&["ret"])).this().game()),
        (
            "fonts_initialize",
            g(1, rl(&["and eax, 1", "imul eax, eax, 3", "ret"])).game().returns(answers::one_of(&[0, 3], "civ3/engine/fonts.cpp: 0, or 3 without the font")),
        ),
        ("timer_system_init", g(0, l(&["xor eax, eax", "ret"])).game().returns(zero("civ3/engine/timer.cpp returns 0"))),
    ];
    for name in ["timer_system_shutdown", "engine_radio_sprites_shutdown", "text_sprites_release", "fonts_shutdown", "popup_defaults_release", "engine_ui_shutdown", "palette_manager_shutdown"] {
        out.push((name, g(0, l(&["ret"])).game()));
    }
    out.extend([
        ("string_pool_clear", g(0, l(&["ret"])).this().game()),
        ("engine_release_jgl", g(0, l(&["xor eax, eax", "ret"])).game().returns(zero("civ3/engine/startup.cpp returns 0"))),
        ("window_cursor_update", g(4, l(&["ret"])).game()),
        ("window_present_rectangle", g(1, l(&["ret"])).game()),
        ("window_draw_frame", g(0, l(&["ret"])).this().game()),
        ("region_map_hover", g(3, l(&["ret 12"])).this().game()),
        ("region_map_hide_tip", g(0, l(&["ret"])).this().game()),
        ("control_reset", g(0, l(&["ret"])).this().game()),
        ("window_resize_base", g(4, l(&["ret 16"])).this().game()),
        ("text_field_paint", g(0, l(&["ret"])).this().game()),
        (
            "text_field_make",
            g(4, rl(&["and eax, 3", "ret 16"])).this().game().returns(answers::one_of(&[0, 1, 2, 3], "the field's making: 0 or an error (3 without a parent)")),
        ),
        // The older network layer's entries behind the manager cell that is never set
        // (0x00cccbc8): a call is an error.
        ("legacy_network_key_down", g(1, l(&["ud2"])).this().game()),
        ("legacy_network_key_up", g(1, l(&["ud2"])).this().game()),
        ("legacy_network_key_other", g(0, l(&["ud2"])).this().game()),
    ]);
    out.into_iter().map(|(n, s)| (n.to_owned(), s)).collect()
}

/// The guests of this module's kinds, for kinds of other modules that make its worlds.
pub fn guests_names() -> Vec<&'static str> {
    guests()
}

fn kinds() -> Vec<KindDecl> {
    let names = guests();
    const KINDS: [(&str, i64); 64] = [
        ("window-cursor-world", 4), ("window-cursor-image", 2), ("window-frame-reader", 4), ("window-tooltip-text", 2), ("window-tooltip-rect", 3),
        ("window-fill-form", 4), ("window-shown-form", 4), ("window-form-rect", 2), ("window-tooltip-rect-or-null", 2), ("window-tooltip-defaults", 1),
        ("window-tip-text", 4), ("window-tip-anchor", 3), ("window-screen-surface", 1), ("window-pending-surface", 1), ("window-cursor-sprite", 2),
        ("window-cursor-width", 1), ("window-cursor-height", 1), ("window-redraw-order", 4), ("window-redraw-count", 1), ("window-redraw-from", 2),
        ("window-typed-text", 1), ("window-typed-keys", 3), ("window-typed-cursor", 4), ("window-typed-char", 2), ("window-route-target", 4),
        ("window-route-held", 3), ("window-route-held2", 3), ("window-input-defaults", 4), ("window-input-popup", 2), ("window-reset-button", 4),
        ("window-pointer-coordinate", 3), ("window-host", 3), ("text-field-form", 3), ("text-field-surface", 1), ("text-field-button", 1),
        ("text-field-focus", 4), ("surface-color", 4), ("window-fill-target", 4), ("window-fill-rect", 3), ("window-create-flags", 4),
        ("window-control-registration", 5), ("window-registration-parent", 1), ("window-caption-owner", 4), ("window-resize-form", 4),
        ("window-route-x", 1), ("window-route-y", 1), ("window-route-dispatch", 1), ("window-jgl", 1), ("window-hit-owner", 4), ("window-hit-x", 6),
        ("window-hit-y", 6), ("window-resize-target", 4), ("window-fit-target", 4), ("window-modal-target", 4), ("window-modal-poll", 2),
        ("window-modal-other", 2), ("window-modal-defaults", 5), ("window-modal-stack", 1), ("window-modal-others", 1), ("engine-file-window-title", 2),
        ("form-background-hook", 2), ("engine-start-jgl", 1), ("engine-jgl-hook", 1), ("engine-static-surface", 1),
    ];
    KINDS.iter().map(|(b, e)| kind(b, *e, &names)).collect()
}

pub fn module() -> Module {
    let mut m = crate::common::module("engine_window_parts", kinds(), |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_window_parts", game_stubs: stubs(), callbacks: callbacks(), ..Contribution::default() });
    m
}
