//! engine_list_controls.py: list-part searches and whole-buffer arenas made by interface controls.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::{pack_into, unpack1};
use civ3_gen::state::{Sparse, M32};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_engine::drawing;
use civ3_gen_world::cx::Cx;

use crate::ui_parts::{begin, list_box, LIST_BOX_BASE};

/// `GUESTS["control-list-part"]`.
pub const LIST_PART: &[&str] = &["thiscall0", "thiscall1", "thiscall2", "cdecl1"];

/// `ctx["control-list-ids"]`.
struct ListIds(Vec<i64>);

/// `control-arena`.
pub fn arena(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let count = match edge {
        Some(e) => [0, 0, 1024, 4096][e],
        None => cx.rng.choice(&[0, 1024, 4096]),
    };
    let block = if count != 0 { place(cx, count)? } else { 0 };
    let used = if count != 0 { cx.rng.randrange_to(count + 1) } else { 0 };
    let address = place(cx, 24)?;
    let mut data = [0u8; 24];
    pack_into("<I", &mut data, 0, &[cx.places["arena_vtable"]]);
    pack_into("<4I", &mut data, 8, &[block, if block != 0 { block + used } else { 0 }, count, count - used]);
    cx.st.write(address, &data);
    Ok(address)
}

/// The ids of a list part's rows (`address`), in their order.
pub fn row_ids(cx: &mut Cx, address: i64) -> Vec<i64> {
    let head = read(cx, address + 0xC8, 12);
    let mut node = unpack1("<I", &head, 0);
    let count = unpack1("<i", &head, 8);
    let mut ids = Vec::new();
    for _ in 0..count {
        ids.push(signed(cx, node + 4));
        node = word(cx, node + 12);
    }
    ids
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "control-arena-memory" => {
            let address = place(cx, 24)?;
            let mut data = d(cx.places["arena_vtable"]).to_vec();
            data.extend_from_slice(&cx.rng.randbytes(20));
            cx.st.write(address, &data);
            int(address)
        }
        "control-list-font-defaults" => {
            let mut fonts = [0; 3];
            for f in &mut fonts {
                *f = drawing::value_int(cx, "drawing-font-or-null", edge)?;
            }
            let mut result = Sparse::new(12);
            result.put(0, &words(&fonts));
            Ok(Val::Bytes(result))
        }
        "control-arena" => int(arena(cx, edge)?),
        "control-arena-size" => {
            // Size is passed straight to malloc; it has no file-independent upper bound.
            // Allocation failure is possible even for small sizes.
            let size = match edge {
                Some(e) => [0, 1, 32, 1024, 4096, 0x7FFFFFFF][e],
                None => cx.rng.choice(&[24, 128, 1024, 4096]),
            };
            if size == 0x7FFFFFFF || edge == Some(0) {
                cx.ctx.allocation_limit = Some(0);
            }
            int(size)
        }
        "control-list-part" => {
            let address = list_box(cx, edge)? + LIST_BOX_BASE as i64;
            let ids = row_ids(cx, address);
            cx.ctx.set(ListIds(ids));
            int(address)
        }
        "control-list-row-id" => {
            let ids = &cx.ctx.get::<ListIds>().unwrap().0;
            if (edge == Some(0) || edge == Some(1)) && !ids.is_empty() {
                let id = if edge == Some(0) { ids[0] } else { ids[ids.len() - 1] };
                return int(id & M32);
            }
            int(missing(ids))
        }
        _ => panic!("engine_list_controls: no kind {base}"),
    }
}

/// The least id from 0 up that `ids` doesn't have.
pub fn missing(ids: &[i64]) -> i64 {
    let mut m = 0;
    while ids.contains(&m) {
        m += 1;
    }
    m
}

fn kinds() -> Vec<KindDecl> {
    vec![
        KindDecl::new("control-arena-memory", 1),
        kind("control-list-font-defaults", 4, drawing::GUEST_NAMES),
        KindDecl::new("control-arena", 4),
        KindDecl::new("control-arena-size", 6),
        kind("control-list-part", 4, LIST_PART),
        KindDecl::new("control-list-row-id", 3),
    ]
}

pub fn module() -> Module {
    civ3_gen_engine::common::module("engine_list_controls", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
