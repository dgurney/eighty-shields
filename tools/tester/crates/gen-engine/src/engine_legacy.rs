//! engine_legacy.py: kinds for the engine's leftovers that its other modules do not cover: the
//! debug window (civ3/engine/debug_window.cpp).
//!
//! - debug-window: the static debug window (0x00cccbd8) as the process's exit finds it: its form
//!   as engine-form's (engine_windows.py), its font made or not (a jgl font of `jgl`'s), the dword
//!   its reset clears, and its timer stopped, as closing the window leaves it.
//! - debug-window-surface: the same, by its surface's place (+0x274), which the surface's deleting
//!   destructor is called with.
//! - debug-window-in-place (a global): the same, at the static's own address.
//! - file-window-title (a global): the file window's title, a heap block or none, and jackal.txt's
//!   #FILEWIN section that the global text reader's stub reads (gen_overrides.TEXT_LINES): a title,
//!   an empty line, a long one, or no line.
//! - paragraph-list: a name list of paragraphs as the popups' script leaves them: none to six nodes,
//!   each item's name a text of the markup's and its unknown_8 a kind of 0 to 3, the cursor on any.
//! - dropdown-surface: a surface (0x2b8 bytes) as the text drawing adds its drop-downs' spots: none
//!   to 21 added since its spots were reset, the first 20 of them in its region map (+0x254, as
//!   engine-regions' maps), the count (+0x2b4) going on past them.
//! - frame-parts: a frame's ten parts (civ3/engine/frame_draw.cpp): each corner and edge a drawing
//!   sprite or none, the pattern a drawing surface or none, and its mask argument.
//! - frame-rect: the rectangle a frame is drawn around, of 0 to 64 pixels each way (a frame's own
//!   parts are 8 by 8).
//! - mapped-file-closed: a heap mapped file as it is deleted: closed, its view and mapping none and
//!   its handle INVALID_HANDLE_VALUE, its size the last file's or 0.
//! - progress-window: the map generation's progress window as it is opened and stepped
//!   (civ3/engine/progress_window.cpp): its form's window bytes (none of its flags), a text
//!   surface's in place of its own, a frame of sprites or none, a label or none, 1 to 8 steps of up
//!   to that many done, the scale of its bar's area over them, and colours.
//! - progress-window-surface: the same, by its surface's place (+0x274).
//! - capture-surface: an 8-bit surface of 128 by 160 pixels for the sprite captures, its jgl
//!   surface's slots drawing.py's: its pixels transparent (0xff, or of the ranged capture's 239 to
//!   255) all over, none, at bordered edges of any width around an opaque middle, or scattered; or
//!   without a jgl surface. (A jgl surface always has its pixels: drawing.py's lock.)
//! - menu-bar-window: the menu bar's window: its close and redraw slots callbacks, a callback for
//!   its choices or none, a menu of its up to four open or none (-1), its flags, and its parent with
//!   a sound hook, without one, or none.
//! - sink-screen, sink-window, sink-captured (globals): what the event sink's globals point to: the
//!   screen object (its slot 0xc), the window that takes input (its key and character slots), the
//!   window that holds the mouse (window_capture is a stub); or none.
//! - paragraph-surface: a text-flow surface (engine_surface_text.py's) whose paragraph hook is none
//!   or a callback of (id, kind).

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::{pack, pack_into, unpack1};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_stubs::consts::{TEXT_LEFT, TEXT_LINES, TEXT_LINE_AT};
use civ3_gen_world::cx::Cx;

use crate::common::*;
use crate::engine_window_parts::SCREEN_RECTS;
use crate::{drawing, engine_fonts, engine_surface_text};

const PARAGRAPHS: [&[u8]; 6] = [
    b"", b"ordinary words and spaces", b"{bold} [italic]", b"$LINK<label=target>", b"a longer paragraph of several words that wraps across more than one line", b"x",
];
const SIZE: usize = 0x5C8;
const FONT: usize = 0x574;
const PENDING: usize = 0x594;
const TIMER: usize = 0x598;

// scenario_list.py's, whose crate this one does not depend on: its lists' sizes and fields, and
// the tags a list can be left with.
const LIST_SIZE: usize = 0x30;
const NODE_SIZE: i64 = 0x1C;
const ITEM_SIZE: i64 = 0x18;
const L_FIRST: usize = 0x08;
const L_CURSOR: usize = 0x0C;
const L_NAME: usize = 0x1C;
const L_UNKNOWN: usize = 0x20;
const L_TAG: usize = 0x24;
const TAG_CONQUESTS: i64 = 0x51434942;
const TAG_PTW: i64 = 0x58434942;
const TAG_CIV3: i64 = 0x20434942;

/// `scenario_list.constructed`: a list as its constructor leaves it, its item's fields stale.
fn constructed_list(cx: &mut Cx) -> [u8; LIST_SIZE] {
    let mut b = [0u8; LIST_SIZE];
    b[0..4].copy_from_slice(&d(cx.places["name_list_vtable"]));
    b[4..8].copy_from_slice(&d(cx.places["name_list_vbtable"]));
    let stale = cx.rng.getrandbits(32);
    b[L_CURSOR..L_CURSOR + 4].copy_from_slice(&d(cx.rng.choice(&[0, stale])));
    b[L_NAME..L_NAME + 4].copy_from_slice(&d(cx.rng.getrandbits(32)));
    let stale = cx.rng.getrandbits(32);
    b[L_UNKNOWN..L_UNKNOWN + 4].copy_from_slice(&d(cx.rng.choice(&[0, stale])));
    let stale = cx.rng.getrandbits(32);
    b[L_TAG..L_TAG + 4].copy_from_slice(&d(cx.rng.choice(&[TAG_CONQUESTS, TAG_PTW, TAG_CIV3, stale])));
    b[0x28..0x2C].copy_from_slice(&d(cx.rng.getrandbits(32)));
    b
}

/// `scenario_list.string`: a text at a random alignment.
fn list_string(cx: &mut Cx, s: &[u8]) -> R<i64> {
    let align = cx.rng.randrange_to(4);
    let a = cx.lay.place(cx.rng, s.len() as i64 + 1, align)?;
    let mut bytes = s.to_vec();
    bytes.push(0);
    cx.st.write(a, &bytes);
    Ok(a)
}

fn paragraph_list(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let n = match edge {
        Some(e) => [0, 1, 2, 3, 5, 6][e],
        None => cx.rng.randrange_to(7) as usize,
    };
    let mut b = constructed_list(cx);
    if n != 0 {
        let mut at = Vec::with_capacity(n);
        for _ in 0..n {
            at.push(place(cx, NODE_SIZE)?);
        }
        for k in 0..n {
            let item = place(cx, ITEM_SIZE)?;
            let paragraph = cx.rng.choice(&PARAGRAPHS);
            let text = list_string(cx, paragraph)?;
            let kind = cx.rng.randrange_to(4);
            let stale = cx.rng.getrandbits(32);
            cx.st.write(item, &words(&[cx.places["name_item_vbtable"], text, kind, stale, cx.places["name_item_vtable"], 0]));
            let id = cx.rng.randrange_to(100);
            cx.st.write(at[k], &words(&[cx.places["name_node_vbtable"], id, item, at[(k + 1) % n], at[(k + n - 1) % n], cx.places["name_node_vtable"], 0]));
        }
        let k = cx.rng.randrange_to(n as i64) as usize;
        pack_into("<IIii", &mut b, L_FIRST, &[at[0], at[k], n as i64, k as i64]);
    } else {
        pack_into("<I", &mut b, L_CURSOR, &[0]);
    }
    let a = place(cx, LIST_SIZE as i64)?;
    cx.st.write(a, &b);
    Ok(a)
}

fn progress_window(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    let e = edge_or_randrange(cx, edge, 6);
    let surface = engine_surface_text::value_int(cx, "drawing-text-surface", None)?;
    let mut data = vec![0u8; 0x628];
    pack_into("<I", &mut data, 0, &[cx.places["progress_window_vtable"]]);
    data[0x274..0x274 + 0x2B8].copy_from_slice(&read(cx, surface, 0x2B8));
    // Its hooks none, as the surface's own code leaves them, and its fonts, which the text
    // surface's writes after the surface's own.
    data[0x274 + 0x0C..0x274 + 0x14].fill(0);
    for i in 0..4 {
        let font = engine_fonts::font_live(cx)?;
        pack_into("<I", &mut data, 0x274 + 0x5C + 4 * i, &[font]);
    }
    if e == 1 || e == 3 {
        let parts = value_int(cx, "frame-parts", None)?;
        pack_into("<I", &mut data, 0x574, &[parts]);
    }
    let label: &[u8] = if matches!(e, 0 | 1 | 4) { b"" } else { cx.rng.choice(&[&b"Generating map"[..], b"Placing civilizations"]) };
    data[0x578..0x578 + label.len()].copy_from_slice(label);
    let steps = cx.rng.randrange(1, 9);
    let done = cx.rng.randrange_to(steps + 1);
    let (left, top) = (cx.rng.randrange(0, 8), cx.rng.randrange(0, 8));
    let width = cx.rng.randrange(8, 300);
    let scale = width as f64 / steps as f64;
    data[0x5F8..0x600].copy_from_slice(&scale.to_le_bytes());
    let (a1, a2, a3) = (cx.rng.getrandbits(32), cx.rng.getrandbits(32), cx.rng.getrandbits(32));
    pack_into("<iIiIIi", &mut data, 0x600, &[done, a1, (done as f64 * scale) as i64, a2, a3, steps]);
    let height = cx.rng.randrange(8, 30);
    pack_into("<4i", &mut data, 0x618, &[left, top, left + width, top + height]);
    let a = place(cx, 0x628)?;
    cx.st.write(a, &data);
    Ok(a + if base == "progress-window-surface" { 0x274 } else { 0 })
}

fn sink_object(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    if edge_or_randrange(cx, edge, 4) == 0 {
        if base == "sink-window" && cx.ctx.function == "engine_sink_char" {
            reached(cx, "g:engine_input_last", "the key before the character found no window to take it (engine_input_target, as engine_sink_key's games have it none)");
        }
        return Ok(0);
    }
    if base == "sink-captured" {
        reached(cx, "g:window_captured", "window_capture (0x006033e0) holds a window while a button is down, when the game can lose or regain the focus (WM_ACTIVATE, hle/src/user32.cpp)");
    }
    if base == "sink-screen" {
        reached(cx, "g:engine_screen", "window_set_host (0x00609d90) sets it and then resizes the window to the host's rectangle (SetWindowPos), whose WM_SIZE comes after");
    }
    let slots: Slots = match base {
        "sink-screen" => &[(0x0C, "thiscall4")],
        "sink-window" => &[(0x148, "thiscall2"), (0x14C, "thiscall1")],
        _ => &[],
    };
    let a = place(cx, 0x274)?;
    let t = if slots.is_empty() { 0 } else { table(cx, slots)? };
    cx.st.write(a, &d(t));
    if base == "sink-window" {
        // The focused window's input target (+0xb0), which takes the input where it is shown
        // (window_shown, a stub): itself, another window or none.
        let mut target = cx.rng.choice(&[a, a, 0]);
        if target != 0 && cx.rng.randrange_to(2) != 0 {
            target = place(cx, 0x274)?;
            write_table(cx, target, slots)?;
        }
        cx.st.write(a + 0xB0, &d(target));
    }
    Ok(a)
}

fn menu_bar(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let e = edge_or_randrange(cx, edge, 6);
    let mut data = vec![0u8; 0x650];
    let t = table(cx, &[(0x08, "thiscall0"), (0x124, "thiscall0")])?;
    pack_into("<I", &mut data, 0, &[t]);
    let menus = cx.rng.randrange(1, 3);
    for k in 0..menus as usize {
        let m = place(cx, 4)?;
        pack_into("<I", &mut data, 0x5FC + 0x14 * k, &[m]);
        write_table(cx, m, &[(0x08, "thiscall0")])?;
    }
    let open = if e == 0 { -1 } else { cx.rng.randrange_to(menus) };
    pack_into("<i", &mut data, 0x584, &[open]);
    let any = cx.rng.getrandbits(32);
    let flags = cx.rng.choice(&[0, 4, any]);
    pack_into("<I", &mut data, 0x588, &[flags]);
    pack_into("<I", &mut data, 0x574, &[if e == 1 { 0 } else { entry(cx, "cdecl1") }]);
    let mut parent = 0;
    if e != 2 {
        parent = place(cx, 0x274)?;
        let mut hook = 0;
        if e != 3 {
            hook = place(cx, 4)?;
            write_table(cx, hook, &[(0x1C, "thiscall0")])?;
        }
        cx.st.write(parent + 0x8C, &d(hook));
    }
    pack_into("<I", &mut data, 0x130, &[parent]);
    let a = place(cx, 0x650)?;
    cx.st.write(a, &data);
    Ok(a)
}

fn capture_surface(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let e = edge_or_randrange(cx, edge, 6);
    let (width, height): (usize, usize) = (128, 160);
    // 0xff, and in the scattered variant now and then another of the ranged capture's.
    fn transparent(cx: &mut Cx, e: usize) -> u8 {
        if e == 3 {
            let other = cx.rng.randrange(239, 256);
            cx.rng.choice(&[0xFF, other]) as u8
        } else {
            0xFF
        }
    }
    let mut pixels: Vec<u8> = (0..width * height).map(|_| cx.rng.randrange(0, 239) as u8).collect();
    if e == 0 {
        for p in &mut pixels {
            *p = transparent(cx, e);
        }
    } else if e == 2 || e == 5 {
        let mut sides = [0usize; 4];
        for s in &mut sides {
            *s = cx.rng.choice(&[0, 1, 3, 8, 40]);
        }
        let [left, right, top, bottom] = sides;
        for y in 0..height {
            for x in 0..width {
                if x < left || x >= width - right || y < top || y >= height - bottom {
                    pixels[y * width + x] = transparent(cx, e);
                }
            }
        }
    } else if e == 3 {
        for p in &mut pixels {
            if cx.rng.randrange_to(4) != 0 {
                *p = transparent(cx, e);
            }
        }
    }
    let at = place(cx, (width * height) as i64)?;
    cx.st.write(at, &pixels);
    let fmt = place(cx, 8)?;
    cx.st.write(fmt, &words(&[8, 0]));
    let jgl = place(cx, 0x24)?;
    let t = table(cx, &[
        (0x10, "drawing_pixels"), (0x14, "drawing_pixel8"), (0x24, "drawing_ok1"), (0xD8, "drawing_width"), (0xDC, "drawing_height"), (0xE0, "drawing_pitch"),
        (0xE4, "drawing_format"), (0xE8, "drawing_ok0"),
    ])?;
    cx.st.write(jgl, &words(&[t, 0, 0, width as i64, height as i64, width as i64, fmt, 0, at]));
    let mut data = vec![0u8; 0x2B8];
    pack_into("<I", &mut data, 4, &[if e == 4 { 0 } else { jgl }]);
    let a = place(cx, 0x2B8)?;
    cx.st.write(a, &data);
    Ok(a)
}

fn frame_parts(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let e = edge_or_randrange(cx, edge, 6);
    let mut parts = [0; 10];
    for (k, part) in parts.iter_mut().take(8).enumerate() {
        let whole = e == 0 || e == 1 && k < 4 || e == 2 && k >= 4 || e >= 3 && cx.rng.randrange_to(2) != 0;
        *part = if whole { drawing::value_int(cx, "drawing-sprite", Some(2))? } else { 0 };
    }
    let patterned = e == 0 || e == 4 || e == 5 && cx.rng.randrange_to(2) != 0;
    parts[8] = if patterned { drawing::value_int(cx, "drawing-surface", None)? } else { 0 };
    let a = place(cx, 0x28)?;
    parts[9] = cx.rng.randrange_to(9);
    cx.st.write(a, &words(&parts));
    Ok(a)
}

fn dropdown_surface(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let added = match edge {
        Some(e) => [0, 1, 9, 10, 20, 21][e],
        None => cx.rng.choice(&[0, 1, 3, 9, 10, 15, 20, 21]),
    };
    let spots = added.min(20);
    let capacity = (spots + 9) / 10 * 10;
    let mut entries = 0;
    if capacity != 0 {
        let block = place(cx, 4 + 0x20 * capacity)?;
        entries = block + 4;
        cx.st.write(block, &d(capacity));
        let mut data = vec![0u8; (0x20 * capacity) as usize];
        for i in 0..capacity as usize {
            pack_into("<I", &mut data, 0x20 * i, &[cx.places["region_entry_vtable"]]);
        }
        for i in 0..spots as usize {
            let (x, y) = (cx.rng.randrange(-256, 1025), cx.rng.randrange(-256, 769));
            let (w, h) = (cx.rng.randrange_to(257), cx.rng.randrange_to(257));
            let detail = cx.rng.randrange_to(2);
            let id = cx.rng.randrange(-1, 40);
            pack_into("<4iIi", &mut data, 0x20 * i + 4, &[x, y, x + w, y + h, detail, id]);
        }
        cx.st.write(entries, &data);
    }
    let mut surface = cx.rng.randbytes(0x2B8);
    let mut regions = [0u8; 0x60];
    pack_into("<Iii", &mut regions, 0, &[cx.places["region_map_vtable"], -1, -1]);
    pack_into("<i", &mut regions, 0x18, &[-1]);
    pack_into("<I", &mut regions, 0x48, &[5]);
    pack_into("<IiiI", &mut regions, 0x50, &[entries, capacity, spots, 1000]);
    surface[0x254..0x2B4].copy_from_slice(&regions);
    pack_into("<I", &mut surface, 0x2B4, &[added]);
    let a = place(cx, 0x2B8)?;
    cx.st.write(a, &surface);
    Ok(a)
}

/// `debug-window*`: its bytes, and where a kind that takes an address wants them.
fn debug_window(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    let e = edge_or_randrange(cx, edge, 4);
    let mut data = vec![0u8; SIZE];
    // The form, as engine-form's (engine_windows.py): its two vtables and its background
    // surface or none.
    pack_into("<I", &mut data, 0, &[cx.places["form_vtable"]]);
    pack_into("<I", &mut data, 0x274, &[cx.places["form_surface_vtable"]]);
    if e & 1 != 0 {
        let background = place(cx, 0x2B8)?;
        cx.st.write(background, &[0; 0x2B8]);
        write_table(cx, background, &[(0x0C, "thiscall1")])?;
        pack_into("<I", &mut data, 0x568, &[background]);
    }
    let made = if e & 2 != 0 { cx.rng.getrandbits(32) | 1 } else { 0 };
    pack_into("<II6i", &mut data, FONT, &[cx.places["font_vtable"], made, 0, 0, 0, 0, 0, -1]);
    let pending = cx.rng.choice(&[0, 1]);
    pack_into("<I", &mut data, PENDING, &[pending]);
    pack_into("<12I", &mut data, TIMER, &[cx.places["timer_vtable"], 0, 0, 0, 0, 0, 0, 0, 0, 0, 5, 0]);
    if base == "debug-window-in-place" {
        return Ok(Val::Words((0..SIZE).step_by(4).map(|k| unpack1("<I", &data, k)).collect()));
    }
    let obj = place(cx, SIZE as i64)?;
    cx.st.write(obj, &data);
    int(obj + if base == "debug-window-surface" { 0x274 } else { 0 })
}

pub fn value_int(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    value(cx, base, edge).map(|v| v.int())
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "paragraph-list" => int(paragraph_list(cx, edge)?),
        "progress-window" | "progress-window-surface" => int(progress_window(cx, base, edge)?),
        "sink-screen" | "sink-window" | "sink-captured" => int(sink_object(cx, base, edge)?),
        "menu-bar-window" => int(menu_bar(cx, edge)?),
        "capture-surface" => int(capture_surface(cx, edge)?),
        "mapped-file-closed" => {
            let a = place(cx, 0x14)?;
            let size = if edge != Some(0) { cx.rng.choice(&[0, 0x80, 0x12345]) } else { 0 };
            cx.st.write(a, &words(&[cx.places["mapped_file_vtable"], 0, 0xFFFFFFFF, 0, size]));
            int(a)
        }
        "frame-parts" => int(frame_parts(cx, edge)?),
        "frame-rect" => {
            let (left, top) = (cx.rng.randrange(-8, 40), cx.rng.randrange(-8, 40));
            let a = place(cx, 16)?;
            let (w, h) = (cx.rng.randrange_to(65), cx.rng.randrange_to(65));
            cx.st.write(a, &pack("<4i", &[left, top, left + w, top + h]));
            int(a)
        }
        "dropdown-surface" => int(dropdown_surface(cx, edge)?),
        "paragraph-surface" => {
            let a = engine_surface_text::value_int(cx, "drawing-flow-surface", edge)?;
            let hook = if cx.rng.randrange_to(2) != 0 { entry(cx, "cdecl2") } else { 0 };
            cx.st.write(a + 0x10, &d(hook));
            int(a)
        }
        "file-window-title" => {
            let e = edge_or_randrange(cx, edge, 4);
            let long = vec![b'T'; 0x1FE];
            let titles: [&[u8]; 3] = [b"Select a File", b"", &long];
            let lines: &[&[u8]] = if e == 3 { &[] } else { std::slice::from_ref(&titles[e]) };
            let mut data = Vec::new();
            for line in lines {
                data.extend_from_slice(line);
                data.push(0);
            }
            if data.is_empty() {
                data.push(0);
            }
            let at = place(cx, data.len() as i64)?;
            cx.st.write(at, &data);
            cx.st.write(TEXT_LINES, &d(at));
            cx.st.write(TEXT_LEFT, &d(lines.len() as i64));
            let line = place(cx, 0x200)?;
            cx.st.write(line, b"\0");
            cx.st.write(TEXT_LINE_AT, &d(line));
            // The title before: none, as engine_start's load (0x00620440, its one call) runs
            // once, before anything else sets it.
            int(0)
        }
        "file-window-title-held" => {
            // The title engine_shutdown frees (0x006204d8): the one the start's load kept, where
            // jackal.txt has a FILEWIN line, or none.
            if edge_or_randrange(cx, edge, 2) == 0 {
                return int(0);
            }
            reached(cx, "g:file_window_title", "engine_start's load (0x00620440) keeps the title of jackal.txt's FILEWIN section, which engine_shutdown frees (0x006204d8)");
            let old = place(cx, 16)?;
            cx.st.write(old, b"Old title\0");
            int(old)
        }
        "sink-root" => {
            // The window that takes input without a focus (ui_defaults+0x98): the main screen or
            // a form (0x00607260's callers), none before the first sets it, while engine_start's
            // window (0x0056c31a) already takes keys.
            if edge_or_randrange(cx, edge, 8) == 0 {
                reached(cx, "g:engine_input_root", "keys reach the sink from engine_start's window (0x0056c31a) before the first form sets the root (0x00607260)");
                return int(0);
            }
            value(cx, "sink-window", Some(1))
        }
        "sink-after-key-hook" => {
            // sound_set_up's debug_trace (0x00537560), none before it runs, after engine_start's
            // window (0x0056c31a) takes keys.
            if edge_or_randrange(cx, edge, 8) == 0 {
                reached(cx, "g:engine_after_key_hook", "keys reach the sink from engine_start's window (0x0056c31a) before sound_set_up sets the hook (0x00537560)");
                return int(0);
            }
            int(entry(cx, "cdecl0"))
        }
        "sink-paint-rect" => {
            // WM_PAINT's update rectangle: jgl's window procedure passes its PAINTSTRUCT's
            // rcPaint, never none.
            let r = cx.rng.choice(&SCREEN_RECTS);
            int(rect(cx, r)?)
        }
        "sink-hovered" | "sink-hovered2" => {
            // The windows the pointer is over (0x00608a40, 0x00608bd0): none, or a window when
            // the game loses the focus (WM_ACTIVATE 0, which the platform sends,
            // hle/src/user32.cpp) with the pointer on one.
            if edge_or_randrange(cx, edge, 2) == 0 {
                return int(0);
            }
            let name = if base == "sink-hovered2" { "g:engine_hovered_window2" } else { "g:engine_hovered_window" };
            reached(cx, name, "the pointer was over a window (0x00608a40) when the game lost the focus");
            let window = place(cx, 0x274)?;
            cx.st.write(window, &[0; 0x274]);
            int(window)
        }
        "debug-window" | "debug-window-surface" | "debug-window-in-place" => debug_window(cx, base, edge),
        _ => panic!("engine_legacy: no kind {base}"),
    }
}

/// `GUESTS["progress-window"]`, which engine_leftovers' take too.
pub fn progress_guests() -> Vec<&'static str> {
    let mut names = flow_guests();
    names.extend_from_slice(&["thiscall0", "thiscall1"]);
    names
}

fn flow_guests() -> Vec<&'static str> {
    engine_surface_text::guests()
}

fn kinds() -> Vec<KindDecl> {
    const DEBUG: &[&str] = &["thiscall0", "thiscall1", "window_detach_bar"];
    const SINK_WINDOW: &[&str] = &["thiscall1", "thiscall2"];
    let flow = flow_guests();
    let mut paragraph = flow.clone();
    paragraph.push("cdecl2");
    let progress = progress_guests();
    let mut out = vec![
        kind("debug-window", 4, DEBUG), kind("debug-window-surface", 4, DEBUG), kind("debug-window-in-place", 4, DEBUG), kind("paragraph-surface", 4, &paragraph),
        kind("frame-parts", 6, &flow), kind("capture-surface", 6, &flow), kind("menu-bar-window", 6, &["thiscall0", "cdecl1"]), kind("sink-screen", 2, &["thiscall4"]),
        kind("sink-window", 2, SINK_WINDOW), kind("sink-root", 2, SINK_WINDOW), kind("sink-after-key-hook", 2, &["cdecl0"]), kind("progress-window", 6, &progress),
        kind("progress-window-surface", 2, &progress),
    ];
    const PLAIN: [(&str, i64); 10] = [
        ("file-window-title", 4), ("paragraph-list", 6), ("dropdown-surface", 6), ("frame-rect", 4), ("mapped-file-closed", 2), ("sink-captured", 2), ("sink-hovered", 2),
        ("sink-hovered2", 2), ("file-window-title-held", 2), ("sink-paint-rect", 1),
    ];
    out.extend(PLAIN.iter().map(|(b, e)| KindDecl::new(b, *e)));
    out
}

pub fn module() -> Module {
    crate::common::module("engine_legacy", kinds(), |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    })
}
