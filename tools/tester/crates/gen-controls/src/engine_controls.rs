//! The kinds of reachable engine geometry and hit-region tables. Their makers of
//! region maps, rectangles and scroll bars are in gen-engine's engine_regions, whose windows use
//! them.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::pack_into;
use civ3_gen::state::M32;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_engine::engine_regions::{engine_rect, regions, scrollbar, RectQuery, RegionQuery, Regions, ScrollBounds};
use civ3_gen_world::cx::Cx;

use crate::ui_parts::begin;

struct DeleteFlags(i64);

/// `engine-output` and the like: a local of the callers, `size` bytes of it, of random bytes.
fn output(cx: &mut Cx, size: usize) -> R<i64> {
    let a = place(cx, size as i64)?;
    let bytes = cx.rng.randbytes(size);
    cx.st.write(a, &bytes);
    Ok(a)
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "engine-region-id" => {
            let e = edge_or_randrange(cx, edge, 6);
            int([-1, 0, 1, 7, 15, 38][e] & M32)
        }
        "engine-region-detail" => int(edge_or_randrange(cx, edge, 2) as i64),
        "engine-output-required" => int(output(cx, 4)?),
        "engine-rect-output-required" => int(output(cx, 16)?),
        "engine-region-delete-flags" => int(cx.ctx.get::<DeleteFlags>().unwrap().0),
        "engine-region-entry" => {
            let flags = 3;
            let count = 3;
            let block = place(cx, 4 + count * 32)?;
            let obj = block + 4;
            cx.st.write(block, &d(count));
            for i in 0..count {
                let text = b"engine tooltip\0";
                let tooltip = if cx.rng.randrange_to(2) != 0 { place(cx, text.len() as i64)? } else { 0 };
                if tooltip != 0 {
                    cx.st.write(tooltip, text);
                }
                let mut one = [0u8; 32];
                pack_into("<I", &mut one, 0, &[cx.places["region_entry_vtable"]]);
                pack_into("<4iIII", &mut one, 4, &[10, 20, 30, 40, 0, 1, tooltip]);
                cx.st.write(obj + i * 32, &one);
            }
            cx.ctx.set(DeleteFlags(flags));
            int(obj)
        }
        "engine-scrollbar" => int(scrollbar(cx, edge)?),
        "engine-scroll-position" => {
            let ScrollBounds(low, high) = *cx.ctx.get::<ScrollBounds>().unwrap();
            let positions = [low - 1, low, (low + high).div_euclid(2), high, high + 1, 0];
            int(edge_or_choice(cx, edge, &positions) & M32)
        }
        "engine-regions" => int(regions(cx, edge, Regions::Plain)?),
        "engine-regions-cleared" => int(regions(cx, edge, Regions::Cleared)?),
        "engine-regions-adding" => int(regions(cx, edge, Regions::Adding)?),
        "engine-regions-growing" => int(regions(cx, edge, Regions::Growing)?),
        "engine-region-x" => int(cx.ctx.get::<RegionQuery>().unwrap().0 & M32),
        "engine-region-y" => int(cx.ctx.get::<RegionQuery>().unwrap().1 & M32),
        "engine-rect" => int(engine_rect(cx, edge)?),
        "engine-rect-x" => int(cx.ctx.get::<RectQuery>().unwrap().0 & M32),
        "engine-rect-y" => int(cx.ctx.get::<RectQuery>().unwrap().1 & M32),
        "engine-output" => {
            if edge == Some(0) || edge.is_none() && cx.rng.randrange_to(4) == 0 {
                return int(0);
            }
            int(output(cx, 4)?)
        }
        _ => panic!("engine_controls: no kind {base}"),
    }
}

fn kinds() -> Vec<KindDecl> {
    const PLAIN: [(&str, i64); 17] = [
        ("engine-regions", 8), ("engine-region-x", 1), ("engine-region-y", 1), ("engine-rect", 8), ("engine-rect-x", 1), ("engine-rect-y", 1), ("engine-output", 2),
        ("engine-output-required", 1), ("engine-rect-output-required", 1), ("engine-region-id", 6), ("engine-region-detail", 2),
        ("engine-scroll-position", 6), ("engine-regions-cleared", 8), ("engine-regions-adding", 8), ("engine-regions-growing", 8), ("engine-region-entry", 4),
        ("engine-region-delete-flags", 1),
    ];
    let mut out: Vec<KindDecl> = PLAIN.iter().map(|(b, e)| KindDecl::new(b, *e)).collect();
    out.push(kind("engine-scrollbar", 6, &["thiscall0"]));
    out
}

pub fn module() -> Module {
    civ3_gen_engine::common::module("engine_controls", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
