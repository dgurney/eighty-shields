//! engine_window_pointer.py: the pointer's window and cursor (issue #296): the window under the
//! pointer found from the windows that hold it, the modal window or the roots, by a hit test of
//! each window's tree, and the cursor it shows.
//!
//! The worlds are window trees as creation leaves them: roots and children, plain windows and
//! forms (whose surfaces' pixels the hit test reads, some of them the colour key), framed (style
//! 2) or not, drawn in their parent (flag 0x20) and clipped by its frame (0x8000), letting the
//! pointer through (2) or testing their pixels (0x1000000, not 0x100), of a frame of sprites
//! (0x10000000).

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::pack_into;
use civ3_gen::state::{Sparse, M32};
use civ3_gen_core::registry::Module;
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, l, rl, Guest};
use civ3_gen_stubs::tables::{Contribution, ImportStub};
use civ3_gen_world::cx::Cx;

use crate::common::*;
use crate::{drawing, engine_window_parts};

// The RGB565 colour key's pixel (color_key 0x8000f81f).
const KEY16: i64 = 0xF81F;

/// `_guests()`.
pub fn guests() -> Vec<&'static str> {
    let mut names = engine_window_parts::guests();
    names.extend_from_slice(&["window_color_key", "pointer_part", "pointer_cursor_pos"]);
    names
}

/// The `ctx` keys of the pointer's world.
#[derive(Default)]
pub struct Keys {
    surfaces: Vec<i64>,
    cursors: Vec<i64>,
    pub windows: Vec<i64>,
    /// `"pointer-roots" in ctx`.
    pub roots: Option<Vec<i64>>,
}

pub fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

/// One of a few surfaces of 8 by 8 pixels of 16 bits, some of them the colour key and some 0,
/// which the world's windows share (the hit test only reads them).
fn surface(cx: &mut Cx) -> R<i64> {
    if keys(cx).surfaces.len() >= 3 {
        let pool = keys(cx).surfaces.clone();
        return Ok(cx.rng.choice(&pool));
    }
    let a = new_surface(cx)?;
    keys(cx).surfaces.push(a);
    Ok(a)
}

fn new_surface(cx: &mut Cx) -> R<i64> {
    engine_window_parts::jgl(cx)?;
    let a = drawing::value_int(cx, "drawing-surface-pixels", Some(3))?;
    let jgl = word(cx, a + 4);
    let fmt = word(cx, jgl + 0x18);
    cx.st.write(fmt, &d(16));
    let pixels = word(cx, jgl + 0x20);
    let mut data = read(cx, pixels, 0x100);
    for i in (0..0x80).step_by(2) {
        match cx.rng.randrange_to(4) {
            0 => pack_into("<H", &mut data, i, &[KEY16]),
            1 => pack_into("<H", &mut data, i, &[0]),
            _ => {}
        }
    }
    cx.st.write(pixels, &data);
    Ok(a)
}

/// One of two cursor sprites (ui_styles_init loads them, 32 by 32).
fn cursor(cx: &mut Cx) -> R<i64> {
    if keys(cx).cursors.len() < 2 {
        let sprite = drawing::value_int(cx, "drawing-sprite", Some(2))?;
        cx.st.write(sprite + 0x18, &words(&[32, 32]));
        keys(cx).cursors.push(sprite);
    }
    let pool = keys(cx).cursors.clone();
    Ok(cx.rng.choice(&pool))
}

/// A window of the tree under `parent` (none: a root) and its children.
fn window(cx: &mut Cx, parent: i64, depth: i64) -> R<i64> {
    let form = cx.rng.randrange_to(2) == 0;
    let size = if form { 0x574 } else { 0x274 };
    let a = place(cx, size)?;
    let mut data = vec![0u8; size as usize];
    let mut flags = cx.rng.choice(&[0, 0x11, 0x411, 0x10, 0x1000000, 0x1000100, 0x10000011, 0x10000411, 2, 0x4000000]);
    if parent != 0 {
        flags |= cx.rng.choice(&[0, 0x20, 0x8020]);
    }
    let framed = flags & 0x1D != 0;
    let style = 4 | (if framed { 2 } else { 0 }) | (if cx.rng.randrange_to(5) != 0 { 1 } else { 0 });
    let t = table(cx, &[(0x120, if form { "window_is_form" } else { "window_not_form" }), (0x144, "pointer_part")])?;
    pack_into("<I", &mut data, 0, &[t]);
    let third = cx.rng.choice(&[0, 0, 1]);
    pack_into("<III", &mut data, 0x9C, &[flags, style, third]);
    pack_into("<I", &mut data, 0x130, &[parent]);
    let (border, title, bottom) = cx.rng.choice(&[(8, 24, -1), (3, 35, 3), (0, 35, 0), (1, 35, 3)]);
    pack_into("<iii", &mut data, 0x180, &[title, border, bottom]);
    let (x, y) = (cx.rng.randrange(-16, 600), cx.rng.randrange(-16, 500));
    let (w, h) = (cx.rng.randrange(16, 400), cx.rng.randrange(16, 300));
    if framed {
        let top = if flags & 0x10 != 0 { title } else { border };
        let bb = if bottom == -1 { border } else { bottom };
        pack_into("<4i", &mut data, 0x1BC, &[x, y, x + w, y + h]);
        pack_into("<4i", &mut data, 0x1AC, &[border, top, w - border, h - bb]);
    } else {
        pack_into("<4i", &mut data, 0x1AC, &[x, y, x + w, y + h]);
    }
    for i in 0..4 {
        let s = surface(cx)?;
        pack_into("<I", &mut data, 0x11C + 4 * i, &[s]);
    }
    if form {
        let s = surface(cx)?;
        data[0x274..0x274 + 0x2B8].copy_from_slice(&read(cx, s, 0x2B8));
    }
    // Its cursor: a sprite of the cursors' array, a system cursor, or the loaded cursor object
    // at 0x214 (window_set_cursor's).
    match cx.rng.randrange_to(4) {
        0 => {
            let c = cursor(cx)?;
            let hot = [cx.rng.randrange_to(32), cx.rng.randrange_to(32)];
            pack_into("<Iii", &mut data, 0x208, &[c, hot[0], hot[1]]);
        }
        1 => {
            let system = cx.rng.choice(&[0x7F00, 0x7F01, 0x7F02, 0x7F89]);
            pack_into("<I", &mut data, 0x218, &[system]);
        }
        _ => {}
    }
    cx.st.write(a, &data);
    let mut owner = a;
    if parent != 0 && cx.rng.randrange_to(4) == 0 {
        owner = parent;
    }
    cx.st.write(a + 0xB0, &d(owner));
    keys(cx).windows.push(a);
    let mut children = Vec::new();
    if depth < 2 && keys(cx).windows.len() < 8 {
        for _ in 0..cx.rng.choice(&[0, 0, 1, 2]) {
            children.push(window(cx, a, depth + 1)?);
        }
    }
    if !children.is_empty() {
        let array = place(cx, 40)?;
        let n = children.len() as i64;
        children.resize(10, 0);
        cx.st.write(array, &words(&children));
        cx.st.write(a + 0x224, &words(&[array, 10, n]));
    }
    Ok(a)
}

/// A coordinate on the screen: anywhere, or in a root's rectangle (its outer one where it is
/// framed), by its edges, in its frame or within.
pub fn point(cx: &mut Cx, vertical: bool) -> i64 {
    let roots = keys(cx).roots.clone().unwrap_or_default();
    if roots.is_empty() || cx.rng.randrange_to(4) == 0 {
        return cx.rng.randrange(-8, if vertical { 768 } else { 1024 });
    }
    let root = cx.rng.choice(&roots);
    let framed = word(cx, root + 0xA0) & 2 != 0;
    let at = root + (if framed { 0x1BC } else { 0x1AC }) + (if vertical { 4 } else { 0 });
    let (lo, hi) = (signed(cx, at), signed(cx, at + 8));
    let inside = cx.rng.randrange(lo, hi.max(lo + 1));
    cx.rng.choice(&[lo, lo + 1, lo + 4, lo + 30, (lo + hi).div_euclid(2), hi - 2, hi - 1, inside])
}

fn world(cx: &mut Cx, edge: Option<usize>) -> R<()> {
    if keys(cx).roots.is_some() {
        return Ok(());
    }
    // The hit test is asked of a window, so a world has one root at least.
    let count = match edge {
        Some(e) => [1, 1, 2, 3][e],
        None => cx.rng.randrange(1, 4),
    };
    let mut roots = Vec::with_capacity(count as usize);
    for _ in 0..count {
        roots.push(window(cx, 0, 0)?);
    }
    keys(cx).roots = Some(roots);
    Ok(())
}

/// `rng.choice(windows) if windows and rng.randrange(2) else 0`.
pub fn pick(cx: &mut Cx) -> i64 {
    let windows = keys(cx).windows.clone();
    if !windows.is_empty() && cx.rng.randrange_to(2) != 0 { cx.rng.choice(&windows) } else { 0 }
}

/// `pointer-defaults`: ui_defaults' windows of the pointer: the hovered ones, those that hold
/// the input (none, a window of the trees, closed or open), the modal window and its companion,
/// the frame cell.
pub fn defaults(cx: &mut Cx, edge: Option<usize>) -> R<Sparse> {
    world(cx, None)?;
    let windows = keys(cx).windows.clone();
    // The tooltips' font and colour at its start, which the cursor's presentation draws a
    // shown tooltip with.
    let Val::Bytes(mut result) = engine_window_parts::value(cx, "window-tooltip-defaults", None)? else { unreachable!() };
    let mode = edge_or_randrange(cx, edge, 4);
    if mode == 1 {
        for off in [0x78, 0x7C, 0x68, 0x6C] {
            let v = pick(cx);
            result.put(off, &d(v));
        }
    }
    if mode == 2 && !windows.is_empty() {
        let modal = cx.rng.choice(&windows);
        result.put(0x8C, &d(modal));
        let companion = pick(cx);
        result.put(0x88, &d(companion));
        result.put(0x90, &d(1));
    }
    result.put(0x50, &d(cx.rng.randrange_to(2)));
    result.put(0x84, &d(0));
    Ok(result)
}

/// `value(..., "pointer-world", None, ...)`.
pub fn make_world(cx: &mut Cx) -> R<()> {
    world(cx, None)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    world(cx, if base == "pointer-world" { edge } else { None })?;
    let windows = keys(cx).windows.clone();
    match base {
        "pointer-world" => int(0),
        "pointer-x" | "pointer-y" => {
            // A caller's local: the pointer's place on the screen, often over a window's frame
            // or client area.
            let a = place(cx, 4)?;
            let v = point(cx, base == "pointer-y");
            cx.st.write(a, &d(v));
            int(a)
        }
        "pointer-jgl" => {
            // jgl, whose slot 0x2c (the pointer's place, GetCursorPos and ScreenToClient) writes
            // a point on the screen.
            let jgl = engine_window_parts::jgl(cx)?;
            let slots = engine_window_parts::jgl_slots_with(&[(0x2C, "pointer_cursor_pos")]);
            write_table(cx, jgl, &slots)?;
            int(jgl)
        }
        "pointer-coordinate" => {
            // The cursor update's point: jgl's (-1), or a place on the screen.
            let mode = edge_or_randrange(cx, edge, 3);
            int(if mode == 0 { M32 } else { cx.rng.randrange(-8, 1024) & M32 })
        }
        "pointer-screen" => {
            let x = point(cx, false);
            let y = point(cx, true);
            Ok(Val::Bytes(whole(&words(&[x, y]))))
        }
        "pointer-window" | "pointer-window-or-null" => {
            let none = windows.is_empty() || base.ends_with("null") && engine_window_parts::edge_zero_or_one_in(cx, edge, 3);
            if none {
                return int(0);
            }
            int(cx.rng.choice(&windows))
        }
        "pointer-defaults" => Ok(Val::Bytes(defaults(cx, edge)?)),
        "pointer-roots" => {
            let mut roots = keys(cx).roots.clone().unwrap();
            roots.resize(128, 0);
            Ok(Val::Bytes(whole(&words(&roots))))
        }
        "pointer-root-count" => int(keys(cx).roots.as_ref().unwrap().len() as i64),
        "pointer-cursor-sprite" => {
            // The software cursor shown (a sprite of the cursors' array), or none.
            let none = match edge {
                Some(e) => e == 0,
                None => cx.rng.randrange_to(2) != 0,
            };
            if none {
                return int(0);
            }
            int(cursor(cx)?)
        }
        "pointer-cursor-size" => int(32),
        _ => panic!("engine_window_pointer: no kind {base}"),
    }
}

fn callbacks() -> Vec<(String, Guest)> {
    const PARTS: [i64; 10] = [0, 2, 10, 11, 12, 13, 14, 15, 16, 17];
    let body = rl(&["test eax, 0x10", "jz 1f", "and eax, 2", "ret 8", "1:", "and eax, 7", "add eax, 10", "ret 8"]);
    let mut pos = l(&["push edx", "mov edx, dword ptr [esp+8]"]);
    pos.extend(rl(&["and eax, 0x3ff", "mov dword ptr [edx], eax", "mov edx, dword ptr [esp+12]"]));
    pos.extend(rl(&["and eax, 0x2ff", "mov dword ptr [edx], eax", "pop edx", "mov eax, 1", "ret 8"]));
    vec![
        ("pointer_cursor_pos".to_owned(), g(2, pos).this().returns(answers::one_of(&[1], "jgl's pointer place: GetCursorPos's BOOL"))),
        // A window's slot 0x144 (x, y): the part of its frame at the point (window_hit_frame's
        // answers, a control's -2 and -1).
        (
            "pointer_part".to_owned(),
            g(2, body).this().returns(answers::one_of(&PARTS, "slot 0x144: window_hit_frame (0x00608770) and its wrapper 0x00613860, which answers 0 or calls it")),
        ),
    ]
}

/// ShowCursor(show): the display count from 0, one step: -1 hidden, 1 shown, which ends the
/// cursor update's loops after one call.
fn imports() -> Vec<(String, Vec<(String, ImportStub)>)> {
    let show = g(1, l(&["mov eax, dword ptr [esp+4]", "test eax, eax", "jz 1f", "mov eax, 1", "ret 4", "1:", "or eax, -1", "ret 4"]));
    vec![("window_cursor_update".to_owned(), vec![("ShowCursor".to_owned(), ImportStub::Fixed(show))])]
}

pub fn module() -> Module {
    let names = guests();
    const KINDS: [(&str, i64); 13] = [
        ("pointer-world", 4), ("pointer-x", 4), ("pointer-y", 4), ("pointer-screen", 1), ("pointer-defaults", 4), ("pointer-roots", 1),
        ("pointer-root-count", 1), ("pointer-window", 4), ("pointer-window-or-null", 3), ("pointer-coordinate", 3), ("pointer-cursor-sprite", 2),
        ("pointer-cursor-size", 1), ("pointer-jgl", 1),
    ];
    let kinds = KINDS.iter().map(|(b, e)| kind(b, *e, &names)).collect();
    let mut m = crate::common::module("engine_window_pointer", kinds, |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_window_pointer", callbacks: callbacks(), test_import_stubs: imports(), ..Contribution::default() });
    m
}
