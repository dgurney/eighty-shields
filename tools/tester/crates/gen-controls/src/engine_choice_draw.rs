//! The radio list's and the check box's states as they are drawn
//! (civ3/ui/choice_lists_draw.cpp), and the list box's paint, mouse and keys
//! (civ3/ui/list_box_input.cpp).
//!
//! - radio-list-drawn, radio-list-drawn-form, check-box-drawn: a list (engine_check_box's box) as it
//!   is shown: its pictures (the radio list's static sprites, never cut, so of size 0; the check
//!   box's the engine's text sprites, cut 32 by 32, or the front end's 16 by 16, or none before they
//!   are cut), its callbacks and colours, its rows' lines as the radio list's measure leaves them
//!   (one or more; the check box's adds leave 0, which nothing changes), its list part's look, place,
//!   margins and sizes as the attach and the measures leave them (a column's rows at least one,
//!   columns at least one), its chosen row (the radio list's: none or a row; the check box's mask
//!   stays its marks), the row under the mouse and the last one, its form's vtable (its refresh), its
//!   form's surface a drawing surface whose jgl surface has the list's size, and its parent (a window
//!   whose slots 0x28 and 0x2c draw the list's background and a row, or decline, and whose surface
//!   the background is copied from);
//! - choice-row: a row the list's methods draw: one of its rows, none (-1, the chosen row of a radio
//!   list without one), or past the last;
//! - choice-x, choice-y: the mouse's place in the list's window, over it or off it (unclipped while
//!   it holds the input); choice-press-x and -y over it, where a press reaches the window;
//! - choice-key: the keys the radio list's form gets, the arrows and the keypad's among them.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::{pack, pack_into, unpack1};
use civ3_gen::state::M32;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_engine::{drawing, engine_menus};
use civ3_gen_files::scenario_list;
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, rl, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;

use crate::engine_check_box as cb;
use crate::engine_list_box as lb;
use crate::ui_parts::{begin, join, measures, slots_with};

pub const NAMES: [&[u8]; 5] = [b"Mute music", b"Show animations|F2", b"Always renegotiate deals", b"x", b"|right"];

// What a radio list's measure and draws read that the game never changes from the list part's
// defaults. Its lists are the popups' choices' (kind 16, the script's default: 0x00610e9f), the
// domestic advisor's (0x00522ed2, whose part only list_part_set_bounds sets, 0x0052372d) and
// 0x005cf5b1's, and the reset (list_part_reset) gives each its defaults: list_part_image_defaults'
// gap 6 (0x00730098) and most rows 18 (0x007300a0), which no instruction writes, and
// list_part_live_defaults' margin and text indent (0x00cad4c0, 0x00cad4bc), only read, so 0. Of the
// popups' shared part only the width and height (0x00610d20, 0x00610cb0), the columns (`col`,
// 0x00611085) and the most rows are written: `checkbox` and `listbox` set those with another kind,
// and 0x0041b8fe sets 10 for its list. Nothing writes a part's own row height (+0x4c, -1) either.
const RADIO_GAP: i64 = 6;
const RADIO_MOST: [i64; 2] = [18, 10];
// The drawing font's baseline height (drawing::font's live one).
const LIVE_BASELINE: i64 = 12;

/// What the kinds of a state tell each other.
#[derive(Default)]
struct Keys {
    choice_count: i64,
    choice_size: (i64, i64),
    list_box_size: (i64, i64),
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

fn callbacks() -> Vec<(String, Guest)> {
    const WHY: &str = "the parent's slots 0x28 and 0x2c: whether it drew the list's background or a row itself";
    vec![
        ("choice_parent_paint".to_owned(), g(1, rl(&["and eax, 1", "ret 4"])).this().returns(answers::one_of(&[0, 1], WHY))),
        ("choice_parent_row".to_owned(), g(4, rl(&["and eax, 1", "ret 16"])).this().returns(answers::one_of(&[0, 1], WHY))),
        ("list_box_paint_hook".to_owned(), g(4, rl(&["and eax, 1", "ret"])).returns(answers::one_of(&[0, 1], "whether the hook drew the background"))),
    ]
}

/// A drawing surface of the drawing world's, as its form holds it. A list's own has the list's
/// size, and as the data region cannot hold its pixels, one row of them that every row shares (a
/// pitch of 0), with room on either side for the dotted frame around a row that starts left of the
/// list.
pub fn surface_bytes(cx: &mut Cx, size: Option<(i64, i64)>) -> R<Vec<u8>> {
    let surface = drawing::value_int(cx, "drawing-surface-live", Some(2))?;
    let mut data = read(cx, surface, 0x2B8);
    if let Some((w, h)) = size {
        // Its jgl surface also gives its rectangle (slot 0xd0 into a rectangle, 0xd4 its address),
        // as engine_menus::drawn's.
        drawing::world(cx)?;
        let jgl = unpack1("<I", &data, 4);
        let pixels = place(cx, 0xA00)?;
        cx.st.write(pixels, &[0; 0xA00]);
        let mut inner = read(cx, jgl + 4, 0x20);
        pack_into("<3i", &mut inner, 8, &[w, h, 0]);
        pack_into("<I", &mut inner, 0x1C, &[pixels + 0x40]);
        let t = table(cx, &drawing::surface_slots_with(&[(0xC4, "drawing_ok0"), (0xD0, "menu_surface_rect"), (0xD4, "menu_surface_area")]))?;
        let own = place(cx, 0x34)?;
        let mut bytes = d(t).to_vec();
        bytes.extend_from_slice(&inner);
        bytes.extend_from_slice(&pack("<4i", &[0, 0, w, h]));
        cx.st.write(own, &bytes);
        pack_into("<I", &mut data, 4, &[own]);
    }
    Ok(data)
}

fn images(cx: &mut Cx, edge: Option<usize>) -> R<[i64; 3]> {
    let size = match edge {
        Some(e) => [32, 16, 0, 32, 16, 32][e],
        None => cx.rng.choice(&[32, 32, 16, 0]),
    };
    if size == 0 {
        return Ok([0; 3]);
    }
    sprites(cx, size)
}

fn sprites(cx: &mut Cx, size: i64) -> R<[i64; 3]> {
    let mut out = [0; 3];
    for s in &mut out {
        *s = place(cx, 0x2C)?;
        cx.st.write(*s, &engine_menus::sprite(size, size, 0));
    }
    Ok(out)
}

/// A radio list's pictures: radio_list_defaults' (0x007303f0), the three static sprites at
/// 0x00cc36ac, which the constructor and the reset give it and nothing else does. Only the engine's
/// start cuts them (0x0061dbf0, at 0x006203ec behind its flags' bit 0x20), and its one caller passes
/// 0x9a87 (at 0x0056c30b), so they stay as their constructor (0x005f7e50) leaves them: of size 0.
fn radio_images(cx: &mut Cx) -> R<[i64; 3]> {
    sprites(cx, 0)
}

/// A font with its jgl font, as the font table's are (list_font_defaults, the default font:
/// 0x0054d3e0 makes them all from LSANS.TTF), with the drawing font's metrics. With the drawing
/// world's guests, its jgl font measures text (slot 0x10, which font_text_width_n calls), as ui_parts::font's.
fn live_font(cx: &mut Cx) -> R<i64> {
    let jgl = place(cx, 0x24)?;
    cx.st.write(jgl, &[0; 0x24]);
    if measures(cx) {
        write_table(cx, jgl, &[(0x10, "drawing_font_measure")])?;
    }
    let mut data = [0u8; 0x20];
    pack_into("<Iiiiiii", &mut data, 4, &[jgl, -1, 16, LIVE_BASELINE, 0, 12, 4]);
    let address = place(cx, 0x20)?;
    cx.st.write(address, &data);
    Ok(address)
}

/// A radio list's or a check box's (`member`, its form and its list's part at those addresses)
/// pictures, callbacks, rows' lines, look and sizes as the attach and the measures leave them, and
/// its form's surface; the rows' count is that of `cb::Ids`.
pub fn complete(cx: &mut Cx, edge: Option<usize>, member: i64, form: i64, part: i64, radio: bool) -> R<()> {
    let n = cx.ctx.get::<cb::Ids>().unwrap().0.len();
    let pics = if radio { radio_images(cx)? } else { images(cx, edge)? };
    if radio {
        cx.st.write(member + 4, &words(&pics));
        let cdecl1 = entry(cx, "cdecl1");
        let first = if cx.rng.random() < 0.5 { cdecl1 } else { 0 };
        let second = if cx.rng.random() < 0.5 { cdecl1 } else { 0 };
        cx.st.write(member + 0x10, &words(&[first, second]));
        cx.st.write(member + 0x18, &words(&[0x80000000, 0x80000000]));
        let over = civ3_gen_files::string(cx.rng, cx.lay, cx.st, b"mouseover")?;
        cx.st.write(member + 0x20, &d(over));
    } else {
        cx.st.write(member + 0x10, &words(&pics));
    }
    // The rows' lines, by the radio list's measure (at least one), or as the check box's adds leave
    // them (0).
    let mut node = if n != 0 { word(cx, part + 0xC0 + scenario_list::L_FIRST as i64) } else { 0 };
    for _ in 0..n {
        let item = word(cx, node + 8);
        let lines = if radio { cx.rng.choice(&[1, 1, 1, 2, 3]) } else { 0 };
        cx.st.write(item + 8, &d(lines));
        node = word(cx, node + 0xC);
    }
    let look = cx.rng.randrange_to(8);
    let some_width = cx.rng.randrange(200, 400);
    let width = cx.rng.choice(&[0, some_width]);
    let some_height = cx.rng.randrange(60, 300);
    let height = cx.rng.choice(&[0, some_height]);
    // A radio list's margin, gap, text indent and row height of its own are its list part's
    // defaults, which nothing changes, and its most rows a column the defaults' or the one popup's
    // that sets them.
    let (margin, gap, indent, most);
    if radio {
        (margin, gap, indent) = (0, RADIO_GAP, 0);
        most = cx.rng.choice(&RADIO_MOST);
    } else {
        margin = cx.rng.randrange(0, 9);
        gap = cx.rng.randrange(0, 11);
        indent = cx.rng.choice(&[0, 0, 16, 32]);
        most = cx.rng.randrange(1, 9);
    }
    // The columns and a column's rows as the measures leave them: the radio list's split its rows
    // into columns of at most its most; the check box's one column of them all, its columns the
    // part's (one).
    let rows = n as i64;
    let (mut columns, mut column_rows) = (1, rows.max(1));
    if radio {
        column_rows = rows.min(most);
        if column_rows < rows {
            columns = rows / column_rows + 1;
            column_rows = rows / columns;
            if columns * column_rows < rows {
                column_rows += 1;
            }
        }
        column_rows = column_rows.max(1);
    }
    // A row's height of its own, or the pictures' (-1), none without pictures, which then leaves
    // the surface's baseline height, 0 for a font without its jgl font; a fixed height divides by
    // it, and its lists have a height of their own.
    let (own, row_height);
    if radio {
        // The pictures' height is 0, so a row is the surface's baseline height: its live font's.
        (own, row_height) = (-1, LIVE_BASELINE);
    } else {
        let some = cx.rng.randrange(4, 31);
        let mut o = cx.rng.choice(&[-1, -1, some]);
        if pics[0] == 0 && o == -1 && look & 1 != 0 && height != 0 {
            o = cx.rng.randrange(4, 31);
        }
        own = o;
        row_height = if pics[0] != 0 || own != -1 { cx.rng.randrange(8, 33) } else { cx.rng.choice(&[0, 12]) };
    }
    let column_width = cx.rng.randrange(20, 60);
    let window_width = columns * (column_width + gap) + 2 * margin;
    let window_height = column_rows * (row_height + gap);
    cx.st.write(part + 0x24, &[look as u8]);
    cx.st.write(part + 0x30, &pack("<2i", &[width, height]));
    cx.st.write(part + 0x38, &pack("<i", &[indent]));
    cx.st.write(part + 0x44, &pack("<4i", &[margin, gap, own, columns]));
    cx.st.write(part + 0x54, &pack("<i", &[most]));
    cx.st.write(part + 0x58, &pack("<2i", &[columns, column_rows]));
    cx.st.write(part + 0x60, &pack("<4i", &[window_width, window_height, column_width, row_height]));
    cx.st.write(part + 0xBC, &d(cx.rng.choice(&[-1, -1, 0x80007BFF])));
    // Its fonts and text styles, the list part's defaults.
    let font = if radio { live_font(cx)? } else { drawing::value_int(cx, "drawing-font", Some(2))? };
    cx.st.write(part + 0x74, &words(&[font, 0, 0]));
    for (at, v) in [(0x80, 0x80000000), (0x8C, -1), (0x98, 1), (0xA4, 1)] {
        cx.st.write(part + at, &words(&[v, v, v]));
    }
    keys(cx).choice_size = (window_width, window_height);
    let mut surface = surface_bytes(cx, Some((window_width, window_height)))?;
    if radio {
        // Its surface's font is the part's, which a row's draw gives it, or the default font
        // (surface_baseline_height's for none).
        let f = live_font(cx)?;
        pack_into("<I", &mut surface, 0x5C, &[f]);
    }
    cx.st.write(form + 0x274, &surface);
    Ok(())
}

/// `front` of `first`, then 0 to below `n`.
fn with_none(front: usize, first: i64, n: i64) -> Vec<i64> {
    let mut out = vec![first; front];
    out.extend(0..n);
    out
}

/// engine_check_box's list, completed, with its chosen row, its hovered rows, its form's vtable and
/// event hook, and its parent.
fn drawn(cx: &mut Cx, edge: Option<usize>, radio: bool) -> R<i64> {
    let (size, form, base) = if radio { (cb::RADIO_SIZE, cb::RADIO_FORM, cb::RADIO_BASE) } else { (cb::SIZE, cb::FORM, cb::BASE) };
    let a = cb::make(cx, edge.map(|e| e.min(3)), size, form, base)?;
    let p = a + base;
    let n = cx.ctx.get::<cb::Ids>().unwrap().0.len() as i64;
    keys(cx).choice_count = n;
    drawn_at(cx, a + form, p, radio, n)?;
    Ok(a)
}

/// What `drawn` adds to a box or radio list of `n` rows with its form and list part at `f` and `p`: the
/// popup's choices' too.
pub fn drawn_at(cx: &mut Cx, f: i64, p: i64, radio: bool, n: i64) -> R<()> {
    keys(cx).choice_count = n;
    if radio {
        cx.st.write(p + 0xF0, &d(cx.rng.choice(&with_none(1, -1, n))));
    }
    let hovered = cx.rng.choice(&with_none(2, -1, n));
    let last = cx.rng.choice(&with_none(2, -1, n));
    cx.st.write(p + 0xF4, &words(&[hovered, last]));
    write_table(cx, f, &[(0x124, "thiscall0")])?;
    let mut hook = 0;
    if cx.rng.random() < 0.5 {
        hook = place(cx, 4)?;
        write_table(cx, hook, &[(0x1C, "thiscall0")])?;
    }
    cx.st.write(f + 0x4C, &d(hook));
    // Its parent, which can draw the background and the rows itself.
    let mut parent = 0;
    if cx.rng.random() < 0.9 {
        parent = place(cx, 0x274 + 0x2B8)?;
        write_table(cx, parent, &[(0x28, "choice_parent_paint"), (0x2C, "choice_parent_row"), (0xD4, "thiscall1")])?;
        let surface = surface_bytes(cx, None)?;
        cx.st.write(parent + 0x274, &surface);
    }
    cx.st.write(f + 0x130, &d(parent));
    Ok(())
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "list-box-drawn-form" | "list-box-x" | "list-box-y" | "list-box-press-x" | "list-box-press-y" | "list-box-key" => list_value(cx, base, edge),
        "radio-list-drawn" => int(drawn(cx, edge, true)?),
        "radio-list-drawn-form" => int(drawn(cx, edge, true)? + cb::RADIO_FORM),
        "radio-list-drawn-part" => int(drawn(cx, edge, true)? + cb::RADIO_BASE),
        "check-box-drawn" => int(drawn(cx, edge, false)?),
        "choice-row" => {
            let n = keys(cx).choice_count;
            let e = edge_or_randrange(cx, edge, 5);
            if e == 0 && n != 0 {
                return int(cx.rng.randrange_to(n));
            }
            int(if n != 0 { [-1, n - 1, n, 0, -1][e] } else { [-1, 0, 0, -1, 1][e] } & M32)
        }
        "choice-x" | "choice-y" => {
            let s = keys(cx).choice_size;
            let size = if base == "choice-y" { s.1 } else { s.0 }.max(1);
            int(point(cx, size, edge) & M32)
        }
        "choice-press-x" | "choice-press-y" => {
            // A press is the window's only while the mouse is over it.
            let s = keys(cx).choice_size;
            let size = if base == "choice-press-y" { s.1 } else { s.0 }.max(1);
            int(press(cx, size, edge))
        }
        "choice-key" => {
            const KEYS: [i64; 10] = [0x25, 0x26, 0x27, 0x28, 0x62, 0x64, 0x66, 0x68, 0x0D, 0x41];
            int(match edge {
                Some(e) => KEYS[e],
                None => {
                    let other = cx.rng.randrange(0x08, 0x80);
                    let mut all = KEYS.to_vec();
                    all.push(other);
                    cx.rng.choice(&all)
                }
            })
        }
        _ => panic!("engine_choice_draw: no kind {base}"),
    }
}

/// The mouse's place along `size`, over the window or off it.
fn point(cx: &mut Cx, size: i64, edge: Option<usize>) -> i64 {
    let mut values = vec![-5, 0, size.div_euclid(2), size - 1, size, size + 30];
    match edge {
        Some(e) => values[e % values.len()],
        None => {
            let inside = cx.rng.randrange_to(size);
            values.extend([inside; 3]);
            cx.rng.choice(&values)
        }
    }
}

fn press(cx: &mut Cx, size: i64, edge: Option<usize>) -> i64 {
    match edge {
        Some(e) => [0, size.div_euclid(2), size - 1][e],
        None => cx.rng.randrange_to(size),
    }
}

/// A list box (engine_list_box's) as it is shown: its look, its marks (a box of several choices),
/// its first row shown and the rows that fit, its sound, frame sprites and background hook, its list
/// part's top margin, margins, sizes, colours and frame as its owner and its draw set them, the row
/// under the mouse, its form's flags and surface, and its parent (none, or a window that can draw
/// its background, with its own surface and holder). Its form and list's part are at `form_at` and
/// `part_at` where its class has its virtual bases elsewhere (the picker's drop list's), its parent
/// with `parent_slots` too.
pub fn list_box_complete(cx: &mut Cx, a: i64, form_at: i64, part_at: i64, parent_slots: Slots) -> R<()> {
    let (form, part) = (a + form_at, a + part_at);
    let n = lb::rows(cx);
    let rows = with_none(0, 0, n);
    cx.st.write(a + 8, &[cx.rng.randrange_to(2) as u8]);
    cx.st.write(a + 0xC, &d(cx.rng.choice(&[0, 1])));
    let first_shown = cx.rng.choice(&with_none(2, 0, n));
    cx.st.write(a + 0x2C, &d(first_shown));
    cx.st.write(a + 0x30, &d(cx.rng.randrange(1, (n + 1).max(2))));
    let over = civ3_gen_files::string(cx.rng, cx.lay, cx.st, b"mouseover")?;
    cx.st.write(a + 0x44, &d(over));
    let mut frame = 0;
    if cx.rng.random() < 0.3 {
        frame = place(cx, 9 * 4)?;
        for k in 0..9 {
            let s = place(cx, 0x2C)?;
            cx.st.write(s, &engine_menus::sprite(8, 8, 0));
            cx.st.write(frame + 4 * k, &d(s));
        }
    }
    cx.st.write(a + 0x48, &d(frame));
    let hook = if cx.rng.random() < 0.3 { entry(cx, "list_box_paint_hook") } else { 0 };
    cx.st.write(a + 0x54, &d(hook));
    // The rows' marks (their items' word at +8), set in a box of several.
    let mut node = if n != 0 { word(cx, part + 0xC0 + scenario_list::L_FIRST as i64) } else { 0 };
    for _ in 0..n {
        let item = word(cx, node + 8);
        cx.st.write(item + 8, &d(cx.rng.randrange_to(2)));
        node = word(cx, node + 0xC);
    }
    cx.st.write(part + 0x24, &[cx.rng.randrange_to(8) as u8]);
    cx.st.write(part + 0x3C, &d(cx.rng.choice(&[0, 0, 4])));
    let (left, gap) = (cx.rng.randrange(0, 6), cx.rng.randrange(0, 6));
    cx.st.write(part + 0x44, &words(&[left, gap]));
    let (cw, rh) = (cx.rng.randrange(20, 120), cx.rng.randrange(8, 24));
    let tint = cx.rng.choice(&[0, 0x7BFF]);
    cx.st.write(part + 0x68, &words(&[cw, rh, tint]));
    let thick = cx.rng.randrange(0, 3);
    cx.st.write(part + 0xB0, &words(&[0x80000000, 0x80007BFF, thick]));
    let hover = cx.rng.choice(&with_none(2, -1, n));
    cx.st.write(part + 0xF4, &d(hover));
    // The selected row: none, or one, the last as often as all the others.
    if n != 0 {
        let mut choices = vec![-1, n - 1, n - 1];
        choices.extend_from_slice(&rows);
        let chosen = cx.rng.choice(&choices);
        cx.st.write(part + 0xF0, &d(chosen));
    }
    let width = 2 * cw;
    let height = n.max(1) * (rh + 4);
    keys(cx).list_box_size = (width, height);
    let flags = word(cx, form + 0x9C);
    let more = if cx.rng.random() < 0.4 { 0x80000 } else { 0 };
    cx.st.write(form + 0x9C, &d(flags | more));
    let surface = surface_bytes(cx, Some((width, height)))?;
    cx.st.write(form + 0x274, &surface);
    let parent = word(cx, form + 0x130);
    if parent != 0 {
        let big = place(cx, 0x274 + 0x2B8)?;
        let slots = [slots_with(lb::PARENT_SLOTS, &[(0x28, "choice_parent_paint"), (0xD4, "thiscall1")]), parent_slots.to_vec()].concat();
        write_table(cx, big, &slots)?;
        for at in [0x94, 0x98, 0x9C] {
            let w = read(cx, parent + at, 4);
            cx.st.write(big + at, &w);
        }
        let surface = surface_bytes(cx, None)?;
        cx.st.write(big + 0x274, &surface);
        cx.st.write(form + 0x130, &d(big));
    }
    Ok(())
}

/// The list box's kinds of this module; the drop list's coordinates are these too.
pub fn list_value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "list-box-drawn-form" => int(lb::make(cx, edge.map(|e| e.min(3)))? + lb::FORM),
        "list-box-x" | "list-box-y" => {
            let s = keys(cx).list_box_size;
            let size = if base == "list-box-y" { s.1 } else { s.0 }.max(1);
            int(point(cx, size, edge) & M32)
        }
        "list-box-press-x" | "list-box-press-y" => {
            let s = keys(cx).list_box_size;
            let size = if base == "list-box-press-y" { s.1 } else { s.0 }.max(1);
            int(press(cx, size, edge))
        }
        "list-box-key" => {
            const KEYS: [i64; 12] = [0x25, 0x26, 0x27, 0x28, 0x62, 0x64, 0x66, 0x68, 0x41, 0x6C, 0x61, 0x40041];
            int(match edge {
                Some(e) => KEYS[e],
                None => {
                    let other = cx.rng.randrange(0x08, 0x80);
                    let mut all = KEYS.to_vec();
                    all.push(other);
                    cx.rng.choice(&all)
                }
            })
        }
        _ => panic!("engine_choice_draw: no list kind {base}"),
    }
}

/// The guests that the list box's kinds share.
pub fn list_guests() -> Vec<&'static str> {
    join(&[drawing::GUEST_NAMES, &["thiscall0", "thiscall1", "thiscall2", "cdecl1", "choice_parent_paint", "list_box_paint_hook", "menu_surface_rect", "menu_surface_area"]])
}

fn kinds() -> Vec<KindDecl> {
    let drawn = join(&[drawing::GUEST_NAMES, &["thiscall0", "thiscall1", "cdecl1", "choice_parent_paint", "choice_parent_row", "menu_surface_rect", "menu_surface_area"]]);
    vec![
        kind("radio-list-drawn", 6, &drawn),
        kind("radio-list-drawn-form", 6, &drawn),
        kind("radio-list-drawn-part", 6, &drawn),
        kind("check-box-drawn", 6, &drawn),
        KindDecl::new("choice-row", 5),
        KindDecl::new("choice-x", 6),
        KindDecl::new("choice-y", 6),
        KindDecl::new("choice-press-x", 3),
        KindDecl::new("choice-press-y", 3),
        KindDecl::new("choice-key", 10),
        kind("list-box-drawn-form", 6, &list_guests()),
        KindDecl::new("list-box-x", 6),
        KindDecl::new("list-box-y", 6),
        KindDecl::new("list-box-press-x", 3),
        KindDecl::new("list-box-press-y", 3),
        KindDecl::new("list-box-key", 12),
    ]
}

pub fn module() -> Module {
    let mut m = civ3_gen_engine::common::module("engine_choice_draw", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_choice_draw", callbacks: callbacks(), ..Contribution::default() });
    m
}
