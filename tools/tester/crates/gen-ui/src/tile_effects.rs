//! A tile's animated effects (civ3/game/tile_effects.cpp, tile_effect.h):
//!
//! - effect-tile: a tile as far as the effects read it, its effect at 0xd8 (alone written) none or one of its own;
//! - effect-list: the map's list of effects (globals::tile_effects), none or one to four linked by their
//!   next and prev, as tile_start_effect links them.

use civ3_gen::args::{Kind, Val};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;

const TILE_SIZE: i64 = 0xE0;
const TILE_EFFECT: i64 = 0xD8;
const EFFECT_SIZE: i64 = 0x1A4;
const EFFECT_NEXT: i64 = 0x198;
const EFFECT_PREV: i64 = 0x19C;

fn effect(cx: &mut Cx) -> R<i64> {
    let bytes = cx.rng.randbytes(EFFECT_SIZE as usize);
    place_bytes(cx, &bytes)
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    // The start allocates its effect unchecked, as the game does.
    hold_allocations(cx);
    let v = if k.base == "effect-tile" {
        // Its room, of which only the effect is written: the effects read nothing else of a tile.
        let at = cx.lay.place(cx.rng, TILE_SIZE, 0)?;
        let has = edge == Some(1) || (edge.is_none() && cx.rng.random() < 0.5);
        let e = if has { effect(cx)? } else { 0 };
        cx.st.write(at + TILE_EFFECT, &d(e));
        at
    } else {
        let n = edge_or_choice(cx, edge, &[0, 1, 4]);
        let mut first = 0;
        let mut prev = 0;
        for _ in 0..n {
            let e = effect(cx)?;
            cx.st.write(e + EFFECT_NEXT, &d(0));
            cx.st.write(e + EFFECT_PREV, &d(prev));
            if prev == 0 {
                first = e;
            } else {
                cx.st.write(prev + EFFECT_NEXT, &d(e));
            }
            prev = e;
        }
        first
    };
    int(v)
}

pub fn module() -> Module {
    let kinds = vec![KindDecl::new("effect-tile", 2), KindDecl::new("effect-list", 3)];
    common::module("tile_effects", kinds, value)
}
