//! The domestic advisor's icons (domestic_icons) that a tile's yields are drawn with
//! (map_draw_tile_yields, civ3/game/map_yields.cpp):
//!
//! - yield-icons: the global's first 28 sprites as the art's cut leaves them: each its cut's size, the
//!   size of its pixels within it (its transparent edges trimmed) and where they start. The art is the
//!   install's or a mod's file, whose pictures can be any size. With it, the first answers of the
//!   stubs' queue, the tile's food, shields and commerce (map_food_yield_at's, map_shield_yield_at's
//!   and map_commerce_yield_at's stubs, which it calls first). Nothing in the code bounds them: the
//!   yields add the TERR record's yields and bonuses, which its reader takes unchecked
//!   (limits.toml's scenario.terrains[]|food, |shields, |commerce), and the city's and the
//!   government's bonuses, clamped only at 0. The original draws an icon a point, so the states
//!   draw what its run can finish: now and then none or a tile's few, often up to many more than
//!   fit, and up to 20000 a yield. That bound is the tester's, not the game's: its reference stops
//!   at its block limit (engine's MAX_BLOCKS) before it draws yields of 200000.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_world::cx::Cx;

const SPRITES: usize = 28;
const SPRITE_SIZE: usize = 0x2C;
// flc.h's SpriteLayout: the trimmed size, the cut's and the origin.
const TRIMMED: usize = 0x10;
const CUT: usize = 0x18;
const ORIGIN: usize = 0x20;

fn icons(cx: &mut Cx) -> Sparse {
    let mut data = Sparse::new(SPRITES * SPRITE_SIZE);
    for k in 0..SPRITES {
        let (w, h) = (cx.rng.choice(&[8, 14, 16, 20]), cx.rng.choice(&[8, 14, 16, 20]));
        let (tw, th) = (cx.rng.randrange(1, w + 1), cx.rng.randrange(1, h + 1));
        let (ox, oy) = (cx.rng.randrange_to(w - tw + 1), cx.rng.randrange_to(h - th + 1));
        let at = k * SPRITE_SIZE;
        data.put(at + TRIMMED, &words(&[tw, th]));
        data.put(at + CUT, &words(&[w, h]));
        data.put(at + ORIGIN, &words(&[ox, oy]));
    }
    data
}

fn value(cx: &mut Cx, base: &str, _edge: Option<usize>) -> R<Val> {
    match base {
        "yield-icons" => {
            let data = icons(cx);
            cx.ctx.first_results = (0..3)
                .map(|_| match cx.rng.randrange_to(10) {
                    0 => 0,
                    1 | 2 => cx.rng.randrange(8, 40),
                    3 => cx.rng.randrange(40, 20001),
                    _ => cx.rng.randrange(1, 6),
                })
                .collect();
            Ok(Val::Bytes(data))
        }
        _ => unreachable!(),
    }
}

pub fn module() -> Module {
    common::module("yield_icons", vec![KindDecl::new("yield-icons", 1)], |cx, k: &Kind, edge| value(cx, k.base, edge))
}
