//! engine_list_box_draw.py: the list box's measure and its row's draw (civ3/ui/list_box_draw.cpp).
//!
//! - list-box-measured: a list box (engine_list_box's) as its owner leaves it for the measure: its
//!   rows' texts (some with a part after a '|') and lines (what their adds left, at least one) and its
//!   lines their sum, its list part's look, size, margins, gap, indent, columns and a column's most
//!   rows as the part's reset and its owners set them (a row's height of its own, -1 or the scenario
//!   screen's 0x1e; a column at least), its fonts (the drawing world's) and text styles, its chosen
//!   row's frame's thickness (the look's 2, or the scenario screen's 0), and its form's flags, with the
//!   scroll bar's room outside it or not;
//! - list-box-drawn: the same box as it is shown (its measure's sizes), with what its row's draw reads
//!   too: the chosen row's colours (its text's, or -1 for the background's; its fill's, or -1 for
//!   none, and its tint), the frame's colours, its callbacks (the row's background, the whole row and
//!   the row's own draw, each none or one), its parent's slot 0x2c (which draws a row or declines) and
//!   focus (on the box or another control);
//! - list-box-row: a row the paint, the mouse and the keys draw: one of the rows, or none (-1, the
//!   hover's none), or past the last;
//! - list-box-shown-row: the row's place among those shown that its callers leave in
//!   list_box_shown_row: the row less the first shown.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::pack;
use civ3_gen::state::M32;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_engine::drawing;
use civ3_gen_files::scenario_list;
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, rl, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;

use crate::ui_parts::{begin, join, slots_with};
use crate::{engine_choice_draw, engine_list_box as lb};

const NAMES: [&[u8]; 7] = [
    engine_choice_draw::NAMES[0], engine_choice_draw::NAMES[1], engine_choice_draw::NAMES[2], engine_choice_draw::NAMES[3], engine_choice_draw::NAMES[4], b"apple", b"Zebra",
];

/// `ctx["list-box-top"]` and `ctx["list-box-row"]`.
#[derive(Default)]
struct Keys {
    top: i64,
    row: i64,
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

fn callbacks() -> Vec<(String, Guest)> {
    vec![
        ("list_box_whole_row".to_owned(), g(5, rl(&["and eax, 1", "ret"])).returns(answers::one_of(&[0, 1], "whether the hook drew the whole row"))),
        ("list_box_row_callback".to_owned(), g(6, rl(&["ret"]))),
    ]
}

/// What the measure reads of a list box (`list_box`, its list's part at `part`, `n` rows) beyond its
/// rows' list: its rows' texts and lines and its lines, its part's look, sizes, margins, gap, indent
/// and columns, fonts and styles, and its chosen row's frame's thickness.
pub fn measure_fields(cx: &mut Cx, list_box: i64, part: i64, n: i64) -> R<()> {
    // The rows' texts and lines, and the box's lines their sum.
    let mut node = if n != 0 { word(cx, part + 0xC0 + scenario_list::L_FIRST as i64) } else { 0 };
    let mut lines = 0;
    for _ in 0..n {
        let item = word(cx, node + 8);
        let name = cx.rng.choice(&NAMES);
        let text = civ3_gen_files::string(cx.rng, cx.lay, cx.st, name)?;
        cx.st.write(item + 4, &d(text));
        let tag = cx.rng.choice(&[1, 1, 1, 2, 3]);
        cx.st.write(item + 0xC, &d(tag));
        lines += tag;
        node = word(cx, node + 0xC);
    }
    cx.st.write(list_box + 0x34, &d(lines));
    cx.st.write(list_box + 0x40, &d(cx.rng.choice(&[2, 2, 0])));
    cx.st.write(part + 0x24, &d(cx.rng.choice(&[3, 3, 0, 1, 2])));
    let size = [cx.rng.choice(&[0, 40, 120, 320]), cx.rng.choice(&[0, 100, 200, 300])];
    cx.st.write(part + 0x30, &pack("<2i", &size));
    let margins = [cx.rng.choice(&[0, 0, 16]), cx.rng.choice(&[0, 0, 4]), cx.rng.choice(&[0, 0, 3]), cx.rng.randrange(0, 6)];
    cx.st.write(part + 0x38, &pack("<4i", &margins));
    let (gap, own, columns) = (cx.rng.choice(&[6, 6, 0, 2]), cx.rng.choice(&[-1, -1, 0x1E]), cx.rng.choice(&[1, 1, 1, 2, 3]));
    let fewer = cx.rng.randrange(1, 9);
    let most = cx.rng.choice(&[0x12, fewer]);
    cx.st.write(part + 0x48, &pack("<4i", &[gap, own, columns, most]));
    let font = drawing::value_int(cx, "drawing-font", Some(2))?;
    cx.st.write(part + 0x74, &words(&[font, 0, 0]));
    let colour = cx.rng.choice(&[0, 0x80000000]);
    for (at, v) in [(0x80, colour), (0x8C, -1), (0x98, 1), (0xA4, 1)] {
        cx.st.write(part + at, &words(&[v, v, v]));
    }
    Ok(())
}

fn measured(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = lb::make(cx, edge.map(|e| e.min(3)))?;
    let n = lb::rows(cx);
    measure_fields(cx, a, a + lb::BASE, n)?;
    Ok(a)
}

fn drawn(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = measured(cx, edge)?;
    let form = a + lb::FORM;
    keys(cx).top = signed(cx, a + 0x2C);
    let (text, fill) = (cx.rng.choice(&[-1, -1, 0x7FFF]), cx.rng.choice(&[-1, 0x1F, 0x7BEF]));
    let tint = cx.rng.choice(&[0, 0, 50]);
    cx.st.write(a + 0x18, &words(&[text, fill, tint]));
    let second = cx.rng.choice(&[0xF7, 0x80000000]);
    cx.st.write(a + 0x38, &words(&[0xF7, second]));
    let row = if cx.rng.random() < 0.3 { entry(cx, "list_box_row_callback") } else { 0 };
    let whole = if cx.rng.random() < 0.3 { entry(cx, "list_box_whole_row") } else { 0 };
    cx.st.write(a + 0x4C, &words(&[row, whole]));
    let parent = word(cx, form + 0x130);
    if parent != 0 {
        let slots = slots_with(lb::PARENT_SLOTS, &[(0x28, "choice_parent_paint"), (0x2C, "choice_parent_row"), (0xD4, "thiscall1")]);
        write_table(cx, parent, &slots)?;
        // Its controls, the focus on the box or another.
        let node = place(cx, 8)?;
        let focus = if cx.rng.random() < 0.5 { form } else { place(cx, 4)? };
        cx.st.write(node, &words(&[0, focus]));
        cx.st.write(parent + 0x134, &words(&[0, node, node, 1, 0]));
    }
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "list-box-measured" => int(measured(cx, edge)?),
        "list-box-drawn" => int(drawn(cx, edge)?),
        "list-box-row" => {
            let n = lb::rows(cx);
            let e = edge_or_randrange(cx, edge, 5);
            let row = if e == 0 && n != 0 {
                cx.rng.randrange_to(n)
            } else if n != 0 {
                [-1, n - 1, n, 0, -1][e]
            } else {
                [-1, 0, 0, -1, 1][e]
            };
            keys(cx).row = row;
            int(row & M32)
        }
        "list-box-shown-row" => {
            let k = keys(cx);
            int((k.row - k.top) & M32)
        }
        _ => panic!("engine_list_box_draw: no kind {base}"),
    }
}

fn kinds() -> Vec<KindDecl> {
    let g = join(&[&engine_choice_draw::list_guests(), &["choice_parent_row", "list_box_whole_row", "list_box_row_callback"]]);
    vec![kind("list-box-measured", 6, &g), kind("list-box-drawn", 6, &g), KindDecl::new("list-box-row", 5), KindDecl::new("list-box-shown-row", 1)]
}

pub fn module() -> Module {
    let mut m = civ3_gen_engine::common::module("engine_list_box_draw", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_list_box_draw", callbacks: callbacks(), ..Contribution::default() });
    m
}
