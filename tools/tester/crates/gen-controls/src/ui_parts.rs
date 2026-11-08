//! What the controls' modules take from ui.py, whose crate sits above this one: the list box,
//! its fonts and the popup's choices' layout. gen-ui's `ui.py` uses them from here.

use civ3_gen::args::Kind;
use civ3_gen::state::Sparse;
use civ3_gen_engine::common::*;
use civ3_gen_files::scenario_list;
use civ3_gen_world::cx::Cx;

/// The list box's class: its size and its virtual bases' places.
pub const LIST_BOX_SIZE: usize = 0x6D8;
pub const LIST_BOX_FORM: usize = 0x64;
pub const LIST_BOX_BASE: usize = 0x5DC;
pub const LIST_NAMES: [&[u8]; 8] = [b"apple", b"Apple", b"banana", b"Zebra", b"zebra", b"cherry", b"_under", b"\xe9t\xe9"];

pub const CHOICES_SIZE: i64 = 0x880;
/// The choices' list's vbtable, as its constructor sets it (0x00671a9c): its virtual bases'
/// offsets from the vbtable's place, +4.
pub const CHOICES_VBTABLE: [i64; 3] = [-4, 0x208, 0x780];
/// All five of the class's, by where in the list each is.
pub const CHOICES_VBTABLES: [(i64, [i64; 3]); 5] =
    [(0x4, CHOICES_VBTABLE), (0x60, [0, 0x1AC, 0x724]), (0x84, [0, 0x188, 0x700]), (0xA0, [0, 0x16C, 0x6E4]), (0x17C, [0, 0x90, 0x608])];
/// The kinds of the choices' list: its list box (2), the four of text lines, and others, which
/// take no choice.
pub const CHOICE_KINDS: [i64; 9] = [2, 1, 4, 8, 16, 0, 3, 17, 0x80000001];

/// Whether the kind being made has `drawing_font_measure`: Python's `guests` is that kind's own,
/// and a font gets a measuring jgl font only where it is there.
struct Measures(bool);

/// What ui.value does before any module's, and the kind's guests for what depends on them. Every
/// module that reaches `font` or `list_box_bytes` calls this first.
pub fn begin(cx: &mut Cx, k: &Kind) {
    hold_allocations(cx);
    cx.ctx.set(Measures(k.guests.iter().any(|g| g.0 == "drawing_font_measure")));
}

/// `"drawing_font_measure" in guests`.
pub fn measures(cx: &Cx) -> bool {
    cx.ctx.get::<Measures>().unwrap().0
}

/// `a | b` of a vtable's slots: `table` lets a slot in both take `b`'s.
pub fn slots_with<'a>(a: Slots<'a>, b: Slots<'a>) -> Vec<(i64, &'a str)> {
    [a, b].concat()
}

/// Guest lists one after another, repeats kept, as tuples add.
pub fn join(parts: &[&[&'static str]]) -> Vec<&'static str> {
    parts.concat()
}

/// A font of the font table (font_table_get), as far as the interface reads it: its jgl font at
/// +4 (a font object of 0x24 bytes, which jgl clears where it destroys one, so none now and then),
/// and the metrics jgl writes into it, the ascent at +8, the height at +0xc and the descent at
/// +0x10. With the drawing world's guests, its jgl font has the vtable that measures text (slot
/// 0x10), which the text drawing reads (font_text_width_n).
pub fn font(cx: &mut Cx) -> R<i64> {
    let measuring = measures(cx);
    font_with(cx, measuring)
}

/// `font`, whose `measuring` is that of its caller's `guests`, which a caller may not pass.
pub fn font_with(cx: &mut Cx, measuring: bool) -> R<i64> {
    let jgl_font = place(cx, 0x24)?;
    if measuring {
        write_table(cx, jgl_font, &[(0x10, "drawing_font_measure")])?;
    }
    let drawn = cx.rng.randrange(6, 34);
    let ascent = cx.rng.choice(&[drawn, -1]);
    let a = place(cx, 0x14)?;
    let jgl = if cx.rng.random() < 0.9 { jgl_font } else { 0 };
    let height = cx.rng.randrange(6, 43);
    let descent = cx.rng.randrange(1, 9);
    cx.st.write(a + 4, &words(&[jgl, ascent, height, descent]));
    Ok(a)
}

/// A button's settings (controls.h, 0x5fc to 0x610: a byte's worth, then five words), which each
/// return the old value as they are set.
pub fn button_settings(cx: &mut Cx) -> Vec<u8> {
    let first = cx.rng.randrange_to(2);
    let mut out = d(first).to_vec();
    for _ in 0..5 {
        out.extend_from_slice(&d(cx.rng.choice(&[0, 0, 1, 2, 3])));
    }
    out
}

fn holder(cx: &mut Cx) -> R<i64> {
    let h = place(cx, 4)?;
    write_table(cx, h, &[(0x1C, "thiscall0")])?;
    Ok(h)
}

/// `list_box_parent`.
pub fn list_box_parent(cx: &mut Cx) -> R<i64> {
    let a = place(cx, 0x100)?;
    let mut obj = Sparse::new(0x100);
    obj.put(0, &d(table(cx, &[(0x100, "thiscall2"), (0x104, "thiscall1")])?));
    let held = if cx.rng.random() < 0.7 { holder(cx)? } else { 0 };
    obj.put(0x94, &d(held));
    let bits = cx.rng.getrandbits(32);
    obj.put(0x9C, &d(cx.rng.choice(&[0, 0x1000, 0x1234, bits])));
    cx.st.write_sparse(a, &obj);
    Ok(a)
}

/// `list_box`.
pub fn list_box(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = place(cx, LIST_BOX_SIZE as i64)?;
    let obj = list_box_bytes(cx, edge, None, &[])?;
    cx.st.write_sparse(a, &obj);
    Ok(a)
}

/// A row of a list box: its id, name and lines.
pub type Row = (i64, &'static [u8], i64);

/// A list box's bytes, wherever it is (list-box's): its rows are `rows` where given, and its
/// form's vtable has `slots` too.
pub fn list_box_bytes(cx: &mut Cx, edge: Option<usize>, rows: Option<Vec<Row>>, slots: Slots) -> R<Sparse> {
    let mut obj = Sparse::new(LIST_BOX_SIZE);
    let t = place(cx, 12)?;
    cx.st.write(t, &words(&[-4, LIST_BOX_FORM as i64 - 4, LIST_BOX_BASE as i64 - 4]));
    obj.put(4, &d(t));
    let mut ids: Vec<i64> = Vec::new();
    let n = match &rows {
        None => {
            let n = match edge {
                Some(e) => [0, 1, 3, 6][e],
                None => cx.rng.randrange_to(7) as usize,
            };
            ids = cx.rng.sample(&[0, 1, 2, 3, 5, 7, 9], n);
            n as i64
        }
        Some(r) => r.len() as i64,
    };
    let w = LIST_BOX_FORM;
    let vtable = table(cx, &slots_with(&[(0x124, "thiscall0")], slots))?;
    obj.put(w, &d(vtable));
    obj.put(w + 0x9C, &d(cx.rng.choice(&[0, 4, 8, 0x20, 0x24, 0x28, 0x1000])));
    let parent = if cx.rng.random() < 0.8 { list_box_parent(cx)? } else { 0 };
    obj.put(w + 0x130, &d(parent));
    obj.put(w + 0x274 + 0x1C, &d(cx.rng.randrange(1, 4)));
    let p = LIST_BOX_BASE;
    let columns = cx.rng.choice(&[1, 1, 2, 3]);
    // Its height a few rows' at least: the attach divides by the rows that fit a fixed one.
    let fields = [
        (0x28, cx.rng.randrange(0, 200)),
        (0x2C, cx.rng.randrange(0, 200)),
        (0x30, cx.rng.choice(&[0, 16, 40, 200, 400])),
        (0x34, cx.rng.randrange(100, 400)),
        (0x38, cx.rng.choice(&[0, 8, 24, 300])),
        (0x58, columns),
        (0x5C, cx.rng.randrange(1, 5)),
        (0x60, cx.rng.randrange(16, 400)),
        (0x64, cx.rng.randrange(16, 400)),
    ];
    for (at, v) in fields {
        obj.put(p + at, &d(v));
    }
    for k in 0..3 {
        let f = if k == 0 || cx.rng.random() < 0.8 { font(cx)? } else { 0 };
        obj.put(p + 0x74 + 4 * k, &d(f));
    }
    // The text's styles, which its surface takes: the defaults' (list_color_defaults: colours 0
    // and -1, no shadows, offsets 1) or a screen's RGB colours (bit 31) and shadows.
    for k in 0..3 {
        let colour = if cx.rng.random() < 0.6 {
            if k == 0 { 0 } else { -1 }
        } else {
            0x80000000 | cx.rng.randrange_to(0x10000)
        };
        obj.put(p + 0x80 + 4 * k, &d(colour));
        let shadow = if cx.rng.random() < 0.7 { -1 } else { 0x80000000 | cx.rng.randrange_to(0x10000) };
        obj.put(p + 0x8C + 4 * k, &d(shadow));
        obj.put(p + 0x98 + 4 * k, &d(1));
        obj.put(p + 0xA4 + 4 * k, &d(1));
    }
    let mut b = scenario_list::constructed(cx.rng, cx.places);
    let rows: Vec<Row> = match rows {
        Some(r) => r,
        None => {
            let mut out = Vec::with_capacity(ids.len());
            for i in &ids {
                let name = cx.rng.choice(&LIST_NAMES);
                out.push((*i, name, cx.rng.randrange(1, 3)));
            }
            out
        }
    };
    scenario_list::nodes(cx.rng, cx.lay, cx.st, cx.places, &rows, &mut b, None)?;
    b[0x18..0x1C].copy_from_slice(&d(0));
    obj.put(p + 0xC0, &b);
    let mut chosen = vec![-1];
    chosen.extend(0..=n);
    obj.put(p + 0xF0, &d(cx.rng.choice(&chosen)));
    // What its measure (list_box_draw) reads as the part's reset and its owners leave it: its look
    // (3 once its bounds are set), its margins and gap, a row's height of its own (-1, or the
    // scenario screen's 0x1e), its columns (the reset's one) and a column's most rows (the reset's
    // 0x12, or fewer), and the box's chosen row's frame (the clear's 2, the scenario screen's 0).
    obj.put(p + 0x24, &d(cx.rng.choice(&[3, 3, 0, 1, 2])));
    let fields = [
        (0x3C, cx.rng.choice(&[0, 0, 4])),
        (0x40, cx.rng.choice(&[0, 0, 3])),
        (0x44, cx.rng.randrange(0, 6)),
        (0x48, cx.rng.choice(&[6, 6, 0, 2])),
        (0x4C, cx.rng.choice(&[-1, -1, 0x1E])),
        (0x50, cx.rng.choice(&[1, 1, 1, 2, 3])),
        (0x54, {
            let fewer = cx.rng.randrange(1, 9);
            cx.rng.choice(&[0x12, fewer])
        }),
    ];
    for (at, v) in fields {
        obj.put(p + at, &d(v));
    }
    // Its text styles, the reset's (the part's image defaults) or an owner's colour.
    for k in 0..3 {
        let colour = cx.rng.choice(&[[0, -1, -1][k], 0x80000000]);
        for (at, v) in [(0x80, colour), (0x8C, -1), (0x98, 1), (0xA4, 1)] {
            obj.put(p + at + 4 * k, &d(v));
        }
    }
    obj.put(0x40, &d(cx.rng.choice(&[2, 2, 0])));
    obj.put(0x10, &d(cx.rng.randrange_to(2)));
    obj.put(0x14, &d(cx.rng.randrange_to(4)));
    obj.put(0x2C, &d(cx.rng.randrange_to(n + 1)));
    obj.put(0x30, &d(cx.rng.randrange(1, 5)));
    // Its lines, its rows' added up.
    obj.put(0x34, &d(rows.iter().map(|r| r.2).sum()));
    let hook = if cx.rng.random() < 0.6 { entry(cx, "cdecl1") } else { 0 };
    obj.put(0x58, &d(hook));
    Ok(obj)
}
