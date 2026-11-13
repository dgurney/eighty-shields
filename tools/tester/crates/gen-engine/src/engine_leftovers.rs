//! Worlds of the engine's last functions: the progress window's paint and
//! step (civ3/engine/progress_window.cpp), over engine_legacy's progress window, and the menu bar's
//! hover (civ3/ui/menu_bar.cpp).
//!
//! - progress-window-painted: the progress window as the map generation's opener (0x005584f0)
//!   leaves it: its colours of the text (+0x60c), the bar (+0x604) and the fill (+0x610) the opener's
//!   two choices, by the screen's pixel format, and its surface's jgl surface with the end of a
//!   drawing (slot 0xc4) too; the window system's jgl at the global.
//! - progress-jgl: the jgl object with the message pump's slot (0x130) over the drawing world's, at
//!   the global, for the step's paint messages.
//! - menu-bar-hovered: engine_legacy's menu bar with whole context menus, a text surface and its
//!   titles' regions (ids the menus' indices, side by side along its top), its slots of a redraw
//!   (0x124) and of the screen's coordinates (0x180).
//! - menu-bar-hover-x, menu-bar-hover-y: the pointer, on a title, between or past them;
//!   menu-bar-last-x, menu-bar-last-y: the point the hover saw last, now and then the same.
//! - sink-defaults: ui_defaults as the pointer's world has it (engine_window_pointer), its windows
//!   answering the mouse slots too (the wheel 0x64, a move 0x68, leaving 0x70, presses and releases
//!   0x150 to 0x15c), with the mouse's cells: the window last moved over, the after-key hook, the left
//!   and right presses' callbacks and a drag under way (mostly none).
//! - sink-move-defaults: sink-defaults, with the window last moved over (+0x28) and the one holding
//!   the input (+0x68) often set, and a drag under way in most states: a pointer window of its
//!   frame's minimums (+0x1a4, +0x1a8), its routing root resizing (slot 0xc), dragged by its caption
//!   (2) or, framed (style 2) and resizable (flag 0x400, which gives the frame hit test its edges), an
//!   edge or corner (10 to 17), from a point in it; a framed window that is not resizable now and
//!   then with a companion window (+0x12c), as the picture popup's (0x0049f8e0), whose window takes no
//!   flag 0x400. sink-drag-defaults: the same, always with a drag under way, and sink-drag-window its
//!   window, as the move passes it to the drag.
//! - sink-x, sink-y: the pointer, on the screen, often over a window.
//! - sink-host: the game's window (window_host) for the hit test: none, or a window with or without
//!   its frame (style 2), fixed or resizable (flag 0x400), its caption +0x180's height (flag 0x10) or
//!   +0x184's.
//! - sink-hit-x, sink-hit-y: a screen point by the host's corner, which jgl's GetWindowRect
//!   (window_host_rect) answers from the state's first results: by its edges and corners, in its
//!   caption and within.
//! - row-icon-folder, row-icon-file, row-icon-up: the file browser's icons, static sprites of 16 by
//!   16 pixels (jackal.pcx's, 0x006290d0) with their jgl sprites; row-icon-form: the form a list box
//!   draws its rows in, with its surface, or none.
//! - shade-tables-out: the explosion palette's global (0x009c7344), as its callers pass it: no tables
//!   yet (they free and clear it first).
//! - shade-jgl: jgl with its pixel format (slot 0xb4, shade_format: 1 for RGB565, 2 for 555, the same
//!   for the whole run) and, through the FLC world's mark that palette_construct's stub reads (flc),
//!   the palette's jgl palette, whose entries (slot 0x10, shade_entries) are a palette of the PCX's
//!   transparent blue (0, 0, 255) with some colours among it: none, a few, and more than the 16 the
//!   tables take; or no jgl palette, as pcx_read leaves it where it can't open the file (its return
//!   of 6 at 0x005fc9dd comes before it gives the palette its entries; palette_construct, 0x005fbfa0,
//!   clears +4), a path of an install without the file, which no caller checks.
//! - browser-layout: what the file window passes the file browser's open: the settings word 0x80020
//!   and its list box's, text field's, OK's and Cancel's rectangles, the buttons' by their images'
//!   widths; the stubs' first results none now and then, so that its parts are made (the buttons', the
//!   list's bounds').
//! - browser-jgl: jgl (drawing-jgl's) with its instance's slot (0x24) too, which the file browser's
//!   open makes its LISTBOX with, and its screen's size (0xa8, 0xac) and IsRGB565 (0xb4), which the file window's
//!   making asks.
//! - control-grid-input: a picture grid as engine_control_parts makes it, entered at its body's
//!   `this` (the grid plus 0xe0), with the mouse slots' callbacks (+0xbc to +0xd8, each none or a cdecl
//!   one) and its region table as its attach leaves it: a region per picture of its id, down each
//!   column, the cells' width by the part's row height. control-grid-input-v and
//!   control-grid-input-vpart: the same grid entered at its form and its list part, as the thunks
//!   are. The crate of engine_control_parts registers these with `grid_value`.
//! - control-grid-x, control-grid-y: the pointer, in a picture's cell or off every one.
//! - control-grid-key: the keys the window passes on: the arrows, the keypad's 8, 2, 4 and 6, others,
//!   and an arrow with a modifier's bit.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::{pack_into, unpack1};
use civ3_gen::state::{Sparse, M32};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, l, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;
use civ3_gen_world::objects::text;

use crate::common::*;
use crate::engine_window_parts;
use crate::engine_window_pointer as pointer;
use crate::{drawing, engine_fonts, engine_legacy, engine_surface_text};

// The opener's colours for a jgl format of 1 and otherwise (0x005584f0).
const COLOURS: [[i64; 3]; 2] = [[0x8000FFFF, 0x8000B676, 0x8000FFBB], [0x80007FFF, 0x80005B36, 0x80007FDB]];
// The keys of the grid's key slot: the arrows, the keypad's 2, 4, 6 and 8, others (Enter,
// Escape, a letter, the keypad's 5), and an arrow with the Shift bit, as the window's key slot
// passes them.
const GRID_KEYS: [i64; 12] = [0x25, 0x26, 0x27, 0x28, 0x62, 0x64, 0x66, 0x68, 0x0D, 0x1B, 0x41, 0x10026];
// flc's, whose crate this one does not depend on.
const FLC_WORLD_MARK: i64 = 0x20000160;
const FLC_WORLD_MAGIC: i64 = 0x464C4357;

pub fn guests() -> Vec<&'static str> {
    let mut names = engine_legacy::progress_guests();
    names.extend(pointer::guests());
    names.extend_from_slice(&["engine_pump", "thiscall2", "shade_format", "shade_entries", "browser_instance", "jgl_width", "jgl_height"]);
    distinct(&names)
}

/// What the kinds of a state tell each other.
#[derive(Default)]
struct Keys {
    hover: (i64, i64),
    last: (i64, i64),
    drag_result: Option<Sparse>,
    dragged: i64,
    /// Width, height, title, border and flags.
    host: Option<(i64, i64, i64, i64, i64)>,
    corner: Option<(i64, i64)>,
    grid_point: (i64, i64),
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

fn region_table(cx: &mut Cx, capacity: usize, rects: &[([i64; 4], i64)]) -> R<[u8; 0x60]> {
    let block = place(cx, 4 + 0x20 * capacity as i64)?;
    let mut entries = vec![0u8; 4 + 0x20 * capacity];
    pack_into("<I", &mut entries, 0, &[capacity as i64]);
    for i in 0..capacity {
        pack_into("<I", &mut entries, 4 + 0x20 * i, &[cx.places["region_entry_vtable"]]);
    }
    for (i, (r, id)) in rects.iter().enumerate() {
        pack_into("<4iiI", &mut entries, 4 + 0x20 * i + 4, &[r[0], r[1], r[2], r[3], 0, *id]);
    }
    cx.st.write(block, &entries);
    let mut regions = [0u8; 0x60];
    pack_into("<Iii", &mut regions, 0, &[cx.places["region_map_vtable"], -1, -1]);
    pack_into("<i", &mut regions, 0x18, &[-1]);
    pack_into("<I", &mut regions, 0x48, &[5]);
    pack_into("<IiiI", &mut regions, 0x50, &[block + 4, capacity as i64, rects.len() as i64, 1000]);
    Ok(regions)
}

/// What engine_control_parts' `control-grid` leaves: its object, its pictures' count and ids,
/// and where its part and form are in it.
pub struct Grid {
    pub obj: i64,
    pub n: usize,
    pub ids: Vec<i64>,
    pub part: i64,
    pub form: i64,
}

fn grid_input(cx: &mut Cx, grid: &Grid) -> R<i64> {
    let (obj, n) = (grid.obj, grid.n);
    let p = obj + grid.part;
    let (cols, rows) = (signed(cx, p + 0x58), signed(cx, p + 0x5C));
    let spacing = signed(cx, p + 0x48);
    let (width, height) = (signed(cx, p + 0x68), signed(cx, p + 0x6C));
    let cell = signed(cx, obj + 0xA8);
    let mut hooks = [0; 8];
    let cdecl1 = entry(cx, "cdecl1");
    for h in &mut hooks {
        *h = if cx.rng.randrange_to(3) != 0 { cdecl1 } else { 0 };
    }
    cx.st.write(obj + 0xBC, &words(&hooks));
    // The regions of the attach: a picture's cell by row and column.
    let cells: Vec<[i64; 4]> = (0..n as i64)
        .map(|k| {
            let (col, row) = (k.div_euclid(rows), k.rem_euclid(rows));
            let (x, y) = (col * (width + spacing), row * height);
            [x, y, x + cell, y + height]
        })
        .collect();
    let rects: Vec<([i64; 4], i64)> = cells.iter().copied().zip(grid.ids.iter().map(|i| i & M32)).collect();
    let regions = region_table(cx, n.max(1), &rects)?;
    cx.st.write(obj + 0x10, &regions);
    let point = if !cells.is_empty() && cx.rng.randrange_to(4) != 0 {
        let [x0, y0, x1, y1] = cx.rng.choice(&cells);
        (cx.rng.randrange(x0, x1), cx.rng.randrange(y0, y1))
    } else {
        (cx.rng.choice(&[-3, cols * (width + spacing) + 4]), cx.rng.choice(&[-2, 5, rows * height + 3]))
    };
    keys(cx).grid_point = point;
    Ok(obj)
}

/// `control-grid-input`, `-v`, `-vpart`, `-x`, `-y` and `-key`, with `make_grid` engine_control_parts'
/// `control-grid` of the edge.
pub fn grid_value(cx: &mut Cx, base: &str, edge: Option<usize>, make_grid: fn(&mut Cx, Option<usize>) -> R<Grid>) -> R<Val> {
    match base {
        "control-grid-input" | "control-grid-input-v" | "control-grid-input-vpart" => {
            let grid = make_grid(cx, edge)?;
            let obj = grid_input(cx, &grid)?;
            int(obj + match base {
                "control-grid-input" => 0xE0,
                "control-grid-input-v" => grid.form,
                _ => grid.part,
            })
        }
        "control-grid-x" => int(keys(cx).grid_point.0 & M32),
        "control-grid-y" => int(keys(cx).grid_point.1 & M32),
        "control-grid-key" => int(edge_or_choice(cx, edge, &GRID_KEYS)),
        _ => panic!("control-grid: no kind {base}"),
    }
}

/// One of the windows, or none half of the time.
fn pick(cx: &mut Cx) -> i64 {
    pointer::pick(cx)
}

fn is_form(cx: &mut Cx, vtable: i64) -> bool {
    word(cx, vtable + 0x120) == entry(cx, "window_is_form")
}

fn sink_defaults(cx: &mut Cx, edge: Option<usize>) -> R<Sparse> {
    let mut result = pointer::defaults(cx, edge)?;
    for w in pointer::keys(cx).windows.clone() {
        let old = word(cx, w);
        let form = is_form(cx, old);
        write_table(cx, w, &[
            (0x120, if form { "window_is_form" } else { "window_not_form" }), (0x144, "pointer_part"), (0x64, "thiscall3"), (0x68, "thiscall3"), (0x70, "thiscall2"),
            (0x150, "thiscall4"), (0x154, "thiscall3"), (0x158, "thiscall4"), (0x15C, "thiscall3"),
        ])?;
    }
    let moved = pick(cx);
    result.put(0x28, &d(moved));
    let hook = if cx.rng.randrange_to(2) != 0 { entry(cx, "cdecl0") } else { 0 };
    result.put(0x34, &d(hook));
    let left = if cx.rng.randrange_to(2) != 0 { entry(cx, "cdecl2") } else { 0 };
    result.put(0x3C, &d(left));
    let right = if cx.rng.randrange_to(2) != 0 { entry(cx, "cdecl2") } else { 0 };
    result.put(0x40, &d(right));
    let dragged = if cx.rng.randrange_to(4) == 0 { pick(cx) } else { 0 };
    let hit = if dragged != 0 { cx.rng.choice(&[2, 10, 13, 17]) } else { 0 };
    result.put(0x54, &d(hit));
    result.put(0x58, &d(dragged));
    let (x, y) = (cx.rng.randrange(0, 1024), cx.rng.randrange(0, 768));
    result.put(0x5C, &words(&[x, y]));
    Ok(result)
}

/// `sink-move-defaults` and `sink-drag-defaults`, which keep one result.
fn drag_defaults(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Sparse> {
    if let Some(result) = &keys(cx).drag_result {
        return Ok(result.clone());
    }
    let mut result = sink_defaults(cx, edge)?;
    let windows = pointer::keys(cx).windows.clone();
    let moved = pick(cx);
    result.put(0x28, &d(moved));
    let held = pick(cx);
    result.put(0x68, &d(held));
    let always = base == "sink-drag-defaults";
    let dragged = if !windows.is_empty() && (always || cx.rng.randrange_to(4) != 0) { cx.rng.choice(&windows) } else { 0 };
    let mut hit = 0;
    if dragged != 0 {
        let (flags, style) = (word(cx, dragged + 0x9C), word(cx, dragged + 0xA0));
        let framed = style & 2 != 0;
        hit = if framed && flags & 0x400 != 0 { cx.rng.choice(&[2, 10, 11, 12, 13, 14, 15, 16, 17]) } else { 2 };
        let minimums = [cx.rng.randrange(0, 40), cx.rng.randrange(0, 40)];
        cx.st.write(dragged + 0x1A4, &words(&minimums));
        let mut companion = 0;
        if framed && flags & 0x400 == 0 && cx.rng.randrange_to(3) == 0 {
            let others: Vec<i64> = windows.iter().copied().filter(|w| *w != dragged).collect();
            companion = if others.is_empty() { cx.rng.choice(&[0]) } else { cx.rng.choice(&others) };
        }
        cx.st.write(dragged + 0x12C, &d(companion));
        let root = word(cx, dragged + 0xB0);
        let old = word(cx, root);
        let form = is_form(cx, old);
        write_table(cx, root, &[
            (0x0C, "thiscall4"), (0x120, if form { "window_is_form" } else { "window_not_form" }), (0x144, "pointer_part"), (0x64, "thiscall3"), (0x68, "thiscall3"),
            (0x70, "thiscall2"), (0x150, "thiscall4"), (0x154, "thiscall3"), (0x158, "thiscall4"), (0x15C, "thiscall3"),
        ])?;
    }
    result.put(0x54, &d(hit));
    result.put(0x58, &d(dragged));
    let (x, y) = (cx.rng.randrange(-4, 200), cx.rng.randrange(-4, 200));
    result.put(0x5C, &words(&[x, y]));
    keys(cx).dragged = dragged;
    keys(cx).drag_result = Some(result.clone());
    Ok(result)
}

fn menu_bar_hovered(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let e = edge_or_randrange(cx, edge, 6);
    // Its two menus take 0x4328 bytes together, which the scattered layout leaves no room for.
    cx.lay.compact = true;
    let a = engine_legacy::value_int(cx, "menu-bar-window", Some(e))?;
    write_table(cx, a, &[(0x08, "thiscall0"), (0x124, "thiscall0"), (0x180, "thiscall2")])?;
    let surface = engine_surface_text::value_int(cx, "drawing-text-surface", None)?;
    let mut data = read(cx, surface, 0x2B8);
    data[0x0C..0x14].fill(0);
    for i in 0..4 {
        let font = engine_fonts::font_live(cx)?;
        pack_into("<I", &mut data, 0x5C + 4 * i, &[font]);
    }
    cx.st.write(a + 0x274, &data);
    let mut menus = 0;
    for k in 0..2 {
        if word(cx, a + 0x5FC + 0x14 * k) != 0 {
            menus += 1;
        }
    }
    // Its menus whole (0x2194 bytes, as context_menu_open reads them), with their items' count.
    for k in 0..menus {
        let menu = place(cx, 0x2194)?;
        let mut body = vec![0u8; 0x2194];
        let t = table(cx, &[(0x08, "thiscall0")])?;
        pack_into("<I", &mut body, 0, &[t]);
        let items = cx.rng.randrange(1, 12);
        pack_into("<i", &mut body, 0x2184, &[items]);
        pack_into("<i", &mut body, 0x2190, &[-1]);
        cx.st.write(menu, &body);
        cx.st.write(a + 0x5FC + 0x14 * k, &d(menu));
    }
    // Its titles' regions, side by side from x 8 along its top.
    let mut titles: Vec<([i64; 4], i64)> = Vec::new();
    let mut x = 8;
    for k in 0..menus {
        let w = cx.rng.randrange(30, 90);
        titles.push(([x, 0, x + w, 20], k));
        x += w + cx.rng.randrange(0, 12);
    }
    let regions = region_table(cx, 10, &titles)?;
    cx.st.write(a + 0x58C, &regions);
    let point = if cx.rng.randrange_to(4) != 0 {
        let t = cx.rng.choice_ref(&titles).0;
        (cx.rng.randrange(t[0], t[2]), cx.rng.randrange(0, 20))
    } else {
        (cx.rng.choice(&[0, 3, x + 5, 900]), cx.rng.choice(&[5, 30]))
    };
    keys(cx).hover = point;
    keys(cx).last = if cx.rng.randrange_to(6) == 0 { point } else { (cx.rng.randrange_to(1024), cx.rng.randrange_to(768)) };
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "progress-window-painted" => {
            let a = engine_legacy::value_int(cx, "progress-window", edge)?;
            let [text, bar, fill] = COLOURS[cx.rng.randrange_to(2) as usize];
            cx.st.write(a + 0x604, &d(bar));
            cx.st.write(a + 0x60C, &d(text));
            cx.st.write(a + 0x610, &d(fill));
            let jgl = word(cx, a + 0x274 + 4);
            if jgl != 0 {
                write_table(cx, jgl, &drawing::surface_slots_with(&[(0xC4, "thiscall0")]))?;
            }
            engine_window_parts::jgl(cx)?;
            int(a)
        }
        "progress-jgl" => {
            drawing::value(cx, "drawing-jgl", None)?;
            let old = cx.ctx.get::<drawing::World>().unwrap().jgl;
            let mut data = read(cx, old, 16);
            data.extend_from_slice(&[0; 8]);
            let t = table(cx, &engine_window_parts::jgl_slots_with(&[(0x130, "engine_pump")]))?;
            pack_into("<I", &mut data, 0, &[t]);
            let jgl = place(cx, 24)?;
            cx.st.write(jgl, &data);
            cx.st.write(cx.places["jgl"], &d(jgl));
            int(jgl)
        }
        "menu-bar-hovered" => int(menu_bar_hovered(cx, edge)?),
        "menu-bar-hover-x" => int(keys(cx).hover.0),
        "menu-bar-hover-y" => int(keys(cx).hover.1),
        "menu-bar-last-x" => int(keys(cx).last.0),
        "menu-bar-last-y" => int(keys(cx).last.1),
        "sink-defaults" => Ok(Val::Bytes(sink_defaults(cx, edge)?)),
        "sink-drag-window" => {
            if keys(cx).drag_result.is_none() {
                drag_defaults(cx, "sink-drag-defaults", None)?;
            }
            int(keys(cx).dragged)
        }
        "sink-move-defaults" | "sink-drag-defaults" => Ok(Val::Bytes(drag_defaults(cx, base, edge)?)),
        "sink-x" | "sink-y" => {
            pointer::make_world(cx)?;
            int(pointer::point(cx, base == "sink-y") & M32)
        }
        "sink-host" => {
            let e = edge_or_randrange(cx, edge, 5);
            if e == 0 {
                if cx.ctx.function == "engine_sink_left_down" {
                    reached(cx, "g:window_host", "a click reaches the sink from engine_start's window (0x0056c31a) before window_set_host first sets the host (0x00609d90)");
                }
                return int(0);
            }
            let mut data = vec![0u8; 0x274];
            let flags = [0, 0x10, 0x400, 0x410, 0x410][e];
            let (border, title) = cx.rng.choice(&[(8, 24), (3, 35), (4, 20)]);
            let style = if e != 1 || cx.rng.randrange_to(2) != 0 { 7 } else { 5 };
            pack_into("<II", &mut data, 0x9C, &[flags, style]);
            pack_into("<ii", &mut data, 0x180, &[title, border]);
            let (x, y) = (cx.rng.randrange(-8, 200), cx.rng.randrange(-8, 200));
            let (w, h) = (cx.rng.randrange(64, 1024), cx.rng.randrange(64, 768));
            pack_into("<4i", &mut data, 0x1BC, &[x, y, x + w, y + h]);
            let a = place(cx, 0x274)?;
            cx.st.write(a, &data);
            keys(cx).host = Some((w, h, title, border, flags));
            int(a)
        }
        "sink-hit-x" | "sink-hit-y" => {
            let vertical = base.ends_with('y');
            let (w, h, title, border, flags) = keys(cx).host.unwrap_or((640, 480, 24, 8, 0));
            if keys(cx).corner.is_none() {
                let corner = (cx.rng.randrange_to(0x400), cx.rng.randrange_to(0x200));
                keys(cx).corner = Some(corner);
                cx.ctx.first_results = vec![corner.0, corner.1];
            }
            let corner = keys(cx).corner.unwrap();
            // The hit test's edge is half of +0x184, its caption +0x180 with flag 0x10 and +0x184
            // otherwise.
            let edge = border.div_euclid(2);
            let caption = if flags & 0x10 != 0 { title } else { border };
            let size = if vertical { h } else { w };
            let mut offsets = vec![-3, 0, 1, edge - 1, edge, size.div_euclid(2), size - edge - 1, size - edge, size - 1, size + 2];
            if vertical {
                offsets.extend_from_slice(&[caption - 1, caption, caption + 1]);
            }
            let from = if vertical { corner.1 } else { corner.0 };
            int((from + cx.rng.choice(&offsets)) & M32)
        }
        "row-icon-folder" | "row-icon-file" | "row-icon-up" => {
            let name = format!("file_browser_{}_icon", &base["row-icon-".len()..]);
            let at = cx.places[&name];
            let a = drawing::value_int(cx, "drawing-sprite", Some(2))?;
            let mut data = read(cx, a, 0x2C);
            let obj = unpack1("<I", &data, 4);
            cx.st.write(obj + 4, &d(at + 4));
            pack_into("<iiii", &mut data, 0x10, &[16, 16, 16, 16]);
            Ok(Val::Bytes(whole(&data)))
        }
        "row-icon-form" => {
            // The list box's form, which its row draw passes (list_box_draw.cpp, the row's
            // callback): never none.
            let surface = drawing::value_int(cx, "drawing-surface", None)?;
            let a = place(cx, 0x574)?;
            let mut data = vec![0u8; 0x574];
            data[0x274..0x274 + 0x2B8].copy_from_slice(&read(cx, surface, 0x2B8));
            cx.st.write(a, &data);
            int(a)
        }
        "file-window-open" => {
            // The open file window: none after its close clears it (0x004a07ce) while its redraw
            // (0x004a0690) redraws its controls (slot 0x124, 0x004a0724 to 0x004a0779) before it
            // sets it again (0x004a077f).
            if edge_or_randrange(cx, edge, 4) == 0 {
                reached(cx, "g:file_window_open", "the file window's redraw (0x004a0690) redraws its controls before it sets it (0x004a077f), after its close cleared it (0x004a07ce)");
                return int(0);
            }
            let a = place(cx, 4)?;
            cx.st.write(a, &[0; 4]);
            int(a)
        }
        "shade-path" => {
            // scenario_resolve's path, which both calls pass: its buffer in the scenario
            // (+0x743), in a block of its own so that the bytes around it are no other object's.
            let e = edge_or_randrange(cx, edge, 4);
            let mut s: Vec<u8> = match e {
                0 => b"Art\\Units\\Palettes\\ntp00.pcx".to_vec(),
                1 => Vec::new(),
                2 => b"C:\\Civ3\\Conquests\\Art\\x.pcx".to_vec(),
                _ => {
                    let n = cx.rng.randrange(1, 80);
                    text(cx.rng, n).into_iter().map(|b| if b == 0 { b'x' } else { b }).collect()
                }
            };
            // The rest of the scenario's 0x4098 bytes after it, unwritten too.
            let block = place(cx, 0x4098 + s.len() as i64 + 1)?;
            s.push(0);
            cx.st.write(block + 0x743, &s);
            int(block + 0x743)
        }
        "shade-tables-out" => {
            // The explosion palette's global, the scenario's explosion_palette, which both
            // callers free and clear just before the call (0x0054b9c3, 0x0054ba13): no tables.
            let a = place(cx, 4)?;
            cx.st.write(a, &d(0));
            reached_bytes(cx, a, "the explosion palette's tables, which both callers of the make free and clear just before it (0x0054b9c3, 0x0054ba13); the walks see them made", 4);
            int(a)
        }
        "shade-jgl" => {
            let e = edge_or_randrange(cx, edge, 6);
            let jgl = place(cx, 8)?;
            let t = table(cx, &[(0xB4, "shade_format")])?;
            let format = cx.rng.choice(&[1, 2]);
            cx.st.write(jgl, &words(&[t, format]));
            if e == 5 {
                cx.st.write(FLC_WORLD_MARK, &words(&[FLC_WORLD_MAGIC, 0]));
                return int(jgl);
            }
            let mut rgb = b"\0\0\xff".repeat(256);
            let count = [0, 1, 7, 16, 40][e];
            for i in cx.rng.sample_indices(256, count) {
                let mut colour = [cx.rng.randrange_to(256) as u8, cx.rng.randrange_to(256) as u8, cx.rng.randrange_to(256) as u8];
                if colour == [0, 0, 255] {
                    colour = [0, 0, 0];
                }
                rgb[3 * i..3 * i + 3].copy_from_slice(&colour);
            }
            let table_at = place(cx, 0x300)?;
            cx.st.write(table_at, &rgb);
            let palette = place(cx, 12)?;
            let t = table(cx, &[(0x10, "shade_entries")])?;
            cx.st.write(palette, &words(&[t, 0, table_at]));
            cx.st.write(FLC_WORLD_MARK, &words(&[FLC_WORLD_MAGIC, palette]));
            int(jgl)
        }
        "browser-layout" => {
            // The file window's (0x004a0246..0x004a0348), its buttons laid out by the widths of
            // their images (0x00b3e220, 0x00b3e8f0).
            let (ok, cancel) = (cx.rng.randrange(40, 121), cx.rng.randrange(40, 121));
            let a = place(cx, 0x44)?;
            cx.st.write(a, &words(&[
                0x80020, 0xE, 0x2A, 0x13F, 0x14A, 0x11, 0x14C, 0x13D, 0x160, 0x110, 0x16A, ok + 0x110, 0x184, ok + 0x116, 0x16A, cancel + ok + 0x116, 0x184,
            ]));
            if cx.rng.randrange_to(2) != 0 {
                let n = cx.rng.randrange(2, 14) as usize;
                cx.ctx.first_results = vec![0; n];
            }
            int(a)
        }
        "browser-jgl" => {
            drawing::value(cx, "drawing-jgl", None)?;
            let old = cx.ctx.get::<drawing::World>().unwrap().jgl;
            let mut data = read(cx, old, 16);
            data.extend_from_slice(&[0; 8]);
            let t = table(cx, &[
                (0x24, "browser_instance"), (0x78, "drawing_new_palette"), (0x80, "drawing_new_sprite"), (0x90, "drawing_ok1"), (0x94, "drawing_destroy_sprite"), (0x9C, "drawing_ok3"),
                (0xA0, "drawing_get_scale"), (0xA8, "jgl_width"), (0xAC, "jgl_height"), (0xB4, "drawing_rgb565"), (0xB8, "drawing_ok0"), (0xBC, "drawing_ok0"), (0xC0, "drawing_ok2"), (0xC4, "drawing_ok0"),
            ])?;
            pack_into("<I", &mut data, 0, &[t]);
            let jgl = place(cx, 24)?;
            cx.st.write(jgl, &data);
            int(jgl)
        }
        _ => panic!("engine_leftovers: no kind {base}"),
    }
}

fn callbacks() -> Vec<(String, Guest)> {
    vec![
        // jgl's module instance (slot 0x24), the game's, which it holds as it is made.
        ("browser_instance".to_owned(), g(0, l(&["mov eax, 0x400000", "ret"])).this()),
        // jgl's pixel format (slot 0xb4): the run's, which the jgl object of shade-jgl holds at +4.
        ("shade_format".to_owned(), g(0, l(&["mov eax, dword ptr [ecx+4]", "ret"])).this().returns(answers::one_of(&[1, 2], "jgl's pixel format: 1 for RGB565, 2 for 555"))),
        // A jgl palette's entries (slot 0x10: buffer, first, count): `count` of its RGB triples
        // from `first`, which the palette holds at +8.
        (
            "shade_entries".to_owned(),
            g(3, l(&[
                "push esi", "push edi", "mov esi, dword ptr [ecx+8]", "mov eax, dword ptr [esp+16]", "lea eax, [eax+eax*2]", "add esi, eax", "mov edi, dword ptr [esp+12]",
                "mov ecx, dword ptr [esp+20]", "lea ecx, [ecx+ecx*2]", "rep movsb", "pop edi", "pop esi", "ret 12",
            ])).this(),
        ),
    ]
}

fn kinds() -> Vec<KindDecl> {
    let names = guests();
    const KINDS: [(&str, i64); 26] = [
        ("progress-window-painted", 6), ("progress-jgl", 1), ("menu-bar-hovered", 6), ("menu-bar-hover-x", 1), ("menu-bar-hover-y", 1), ("menu-bar-last-x", 1), ("menu-bar-last-y", 1),
        ("sink-defaults", 4), ("sink-move-defaults", 4), ("sink-drag-defaults", 4), ("sink-drag-window", 1), ("sink-x", 1), ("sink-y", 1), ("sink-host", 5), ("sink-hit-x", 1), ("sink-hit-y", 1),
        ("row-icon-folder", 1), ("row-icon-file", 1), ("row-icon-up", 1), ("row-icon-form", 2), ("shade-tables-out", 4), ("shade-jgl", 6), ("shade-path", 3), ("file-window-open", 2),
        ("browser-jgl", 1), ("browser-layout", 1),
    ];
    KINDS.iter().map(|(b, e)| if *b == "shade-tables-out" { kind(b, *e, &names).wide() } else { kind(b, *e, &names) }).collect()
}

pub fn module() -> Module {
    let mut m = crate::common::module("engine_leftovers", kinds(), |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_leftovers", callbacks: callbacks(), ..Contribution::default() });
    m
}
