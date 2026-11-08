//! The makers of engine_controls.py that the windows' kinds call: its region maps, rectangles
//! and scroll bars. The crate of the controls sits above this one, so it takes them from here.
//!
//! Regions are appended by surface markup and popup layout (0x005fe8d0, 0x00610df0), through
//! region_map_add (0x0060f150). They may overlap; the last one wins. Queries come from mouse
//! coordinates, on or off a region. The table's count matches its allocated array, as add and
//! grow leave it.

use civ3_gen::pack::pack_into;
use civ3_gen_world::cx::Cx;

use crate::common::{d, entry, place, words, R};

/// `ctx["engine-region-query"]`, of the last map made.
pub struct RegionQuery(pub i64, pub i64);
/// `ctx["engine-rect-query"]`, of the last rectangle made.
pub struct RectQuery(pub i64, pub i64);
/// `ctx["engine-scroll-bounds"]`, of the last bar made.
pub struct ScrollBounds(pub i64, pub i64);

/// Which `engine-regions` kind: the plain map, or the map as its clear, its add or its growth
/// finds it.
#[derive(Clone, Copy, PartialEq)]
pub enum Regions {
    Plain,
    Cleared,
    Adding,
    Growing,
}

/// `engine-regions` and its variants.
pub fn regions(cx: &mut Cx, edge: Option<usize>, how: Regions) -> R<i64> {
    if how == Regions::Growing {
        cx.ctx.allocations_hold = true;
    }
    let mut rects: Vec<[i64; 4]> = vec![[10, 20, 30, 40], [50, 60, 70, 80]];
    const QUERIES: [(i64, i64); 8] = [(15, 25), (15, 25), (9, 25), (70, 70), (55, 59), (55, 80), (15, 25), (15, 25)];
    let query;
    if let Some(e) = edge {
        match e {
            0 => rects.clear(),
            1 => rects.truncate(1),
            6 => rects[1] = [12, 22, 28, 38],
            _ => {}
        }
        query = QUERIES[e];
    } else {
        rects.clear();
        for _ in 0..cx.rng.randrange_to(7) {
            let (x, y) = (cx.rng.randrange(-256, 1025), cx.rng.randrange(-256, 769));
            let (w, h) = (cx.rng.randrange_to(257), cx.rng.randrange_to(257));
            rects.push([x, y, x + w, y + h]);
        }
        let mut q = (cx.rng.randrange(-256, 1025), cx.rng.randrange(-256, 769));
        if !rects.is_empty() && cx.rng.randrange_to(2) != 0 {
            let r = cx.rng.choice(&rects);
            q = (r[0], r[1]);
        }
        query = q;
    }
    if how == Regions::Growing && !rects.is_empty() {
        while rects.len() < 10 {
            let i = rects.len() as i64;
            rects.push([10 * i, 20, 10 * i + 8, 40]);
        }
    }
    let block = if rects.is_empty() { 0 } else { place(cx, 4 + 0x20 * 10)? };
    let entries = if block != 0 { block + 4 } else { 0 };
    if how == Regions::Adding && entries == 0 {
        cx.ctx.allocations_hold = true;
    }
    if entries != 0 {
        cx.st.write(block, &d(10));
        let mut allocated = vec![0u8; 0x20 * 10];
        for i in 0..10 {
            pack_into("<I", &mut allocated, 0x20 * i, &[cx.places["region_entry_vtable"]]);
        }
        cx.st.write(entries, &allocated);
    }
    for (i, r) in rects.iter().enumerate() {
        // Only rectangle, detail and id are read; the constructor's null tooltip is kept,
        // with no dependency on allocator fill.
        let mut one = vec![0u8; 0x20];
        pack_into("<I", &mut one, 0, &[cx.places["region_entry_vtable"]]);
        let detail = cx.rng.randrange_to(2);
        let id = cx.rng.choice(&[-1, 0, 1, 7, 15, 38]);
        pack_into("<4iII", &mut one, 4, &[r[0], r[1], r[2], r[3], detail, id]);
        cx.st.write(entries + 0x20 * i as i64, &one);
    }
    let obj = place(cx, 0x60)?;
    let mut data = vec![0u8; 0x60];
    pack_into("<I", &mut data, 0, &[cx.places["region_map_vtable"]]);
    pack_into("<ii", &mut data, 4, &[-1, -1]);
    pack_into("<i", &mut data, 0x18, &[-1]);
    pack_into("<I", &mut data, 0x48, &[5]);
    let capacity = if rects.is_empty() { 0 } else { 10 };
    pack_into("<IiiI", &mut data, 0x50, &[entries, capacity, rects.len() as i64, 1000]);
    if how == Regions::Cleared {
        pack_into("<I", &mut data, 0x50, &[0]);
    }
    cx.st.write(obj, &data);
    cx.ctx.set(RegionQuery(query.0, query.1));
    Ok(obj)
}

/// `engine-rect`.
pub fn engine_rect(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let mut rect = [10, 20, 30, 40];
    const POINTS: [(i64, i64); 8] = [(15, 25), (9, 25), (30, 25), (15, 19), (15, 40), (10, 20), (29, 39), (15, 25)];
    let point;
    if let Some(e) = edge {
        point = POINTS[e];
        if e == 7 {
            rect = [10, 20, 10, 40];
        }
    } else {
        let (x, y) = (cx.rng.randrange(-256, 1025), cx.rng.randrange(-256, 769));
        let (w, h) = (cx.rng.randrange_to(257), cx.rng.randrange_to(257));
        rect = [x, y, x + w, y + h];
        point = cx.rng.choice(&[(x, y), (x - 1, y), (x + w, y), (x, y - 1), (x, y + h), (x + w / 2, y + h / 2)]);
    }
    let obj = place(cx, 16)?;
    cx.st.write(obj, &words(&rect));
    cx.ctx.set(RectQuery(point.0, point.1));
    Ok(obj)
}

/// `engine-scrollbar`. List boxes set bounds (0, rows-1); preferences set (0,127). Empty and
/// single-row lists also reach reversed or equal bounds.
pub fn scrollbar(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let which = match edge {
        Some(e) => e,
        None => cx.rng.randrange_to(6) as usize,
    };
    let (low, high, reversed) = [(0, 127, 0), (-1, 0, 1), (0, 0, 1), (0, 1, 0), (0, 4, 0), (0, 127, 0)][which];
    let vt = place(cx, 0x128)?;
    cx.st.write(vt, &[0; 0x128]);
    let told = entry(cx, "thiscall0");
    cx.st.write(vt + 0x124, &d(told));
    let parent = place(cx, 0x574)?;
    cx.st.write(parent, &[0; 0x574]);
    cx.st.write(parent, &d(vt));
    let obj = place(cx, 0x13C0)?;
    let mut data = vec![0u8; 0x13C0];
    pack_into("<I", &mut data, 0, &[vt]);
    pack_into("<I", &mut data, 0x130, &[parent]);
    let position = cx.rng.randint(low, high);
    pack_into("<6i", &mut data, 0x57C, &[if which % 2 == 1 { -1 } else { 0 }, low, high, reversed, position, 0]);
    pack_into("<i", &mut data, 0x59C, &[-1]);
    pack_into("<i", &mut data, 0x5A0, &[1]);
    pack_into("<i", &mut data, 0x5C0, &[[10, 20][which % 2]]);
    cx.st.write(obj, &data);
    cx.ctx.set(ScrollBounds(low, high));
    Ok(obj)
}
