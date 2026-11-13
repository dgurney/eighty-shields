//! A tile's animated effects (civ3/game/tile_effects.cpp, tile_effect.h):
//!
//! - effect-tile: a tile as far as the effects read it, its effect at 0xd8 (alone written) none or one of its own;
//! - volcano-tile: a tile as a volcano's shake reads it: its terrain (the guest tile_terrain_type's bits 12 to
//!   15 of its 0x2c), a volcano mostly, its effect none or one of the volcano's arts (9, smoke, 10, lava,
//!   effect_animation_load's kinds) or another's, and its unknown_38, an index of the shake's offsets (0 from
//!   its reset; its other writers write through pointers, so any of the table's 16);
//! - effect-list: the map's list of effects (globals::tile_effects), none or one to four linked by their
//!   next and prev, as tile_start_effect links them.

use civ3_gen::args::{Kind, Val};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, kind, *};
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
    let v = if k.base == "volcano-tile" {
        let at = cx.lay.place(cx.rng, TILE_SIZE, 0)?;
        let vtable = table(cx, &[(0xC8, "tile_terrain_type")])?;
        cx.st.write(at, &d(vtable));
        let terrain = if cx.rng.random() < 0.7 { 10 } else { cx.rng.randrange_to(14) };
        let word = cx.rng.getrandbits(32) & !0xF000 | terrain << 12;
        cx.st.write(at + 0x2C, &d(word));
        let e = match edge_or_randrange(cx, edge, 3) {
            0 => 0,
            1 => {
                let e = effect(cx)?;
                cx.st.write(e + 8, &d(cx.rng.choice(&[9, 10])));
                e
            }
            _ => {
                let e = effect(cx)?;
                cx.st.write(e + 8, &d(cx.rng.choice(&[0, 3, 8, 11])));
                e
            }
        };
        cx.st.write(at + TILE_EFFECT, &d(e));
        cx.st.write(at + 0x38, &d(if cx.rng.random() < 0.5 { 0 } else { cx.rng.randrange_to(16) }));
        at
    } else if k.base == "effect-tile" {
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
    let kinds = vec![KindDecl::new("effect-tile", 2), kind("volcano-tile", 3, &["tile_terrain_type"]), KindDecl::new("effect-list", 3)];
    common::module("tile_effects", kinds, value)
}
