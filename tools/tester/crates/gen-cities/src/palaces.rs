//! The players' palaces (civ3/game/palace.cpp).
//!
//! - palace: one of the 32 static palaces (`palaces`), as the reset (palace_reset, 0x0057cd70), the
//!   achievements (palace_earn_upgrade, 0x0057ccd0) and the palace's screen's builds (0x0057c9e4 to
//!   0x0057ca15) leave it: a level built at a place sets the place's bit of `built` and moves a level from
//!   `levels_to_build` to `levels_built`, so `levels_built` is at least the places built (a place built
//!   again counts again), and an achievement adds a level to build while the two together are under 32.
//!   Its edge cases: none earned (the reset's), and every place the stage counts built.

use crate::city_turn::R;
use civ3_gen::args::{Kind, Val};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_world::cx::Cx;

const PALACE_SIZE: i64 = 0xB0;
const PALACES: i64 = 32;
const ACHIEVEMENTS: i64 = 0x1C;
const LEVELS_OFFERED: i64 = 0xA0;
const LEVELS_BUILT: i64 = 0xA4;
const BUILT: i64 = 0xA8;
const LEVELS_TO_BUILD: i64 = 0xAC;
/// The places the stage reads, 1 to 16; it reads no other bit of `built`.
const STAGE_PLACES: i64 = 0x1FFFE;
const MOST_LEVELS: i64 = 32;

fn value(cx: &mut Cx, _k: &Kind, edge: Option<usize>) -> R<Val> {
    let at = cx.places["palaces"] + PALACE_SIZE * cx.rng.randrange_to(PALACES);
    let built = match edge {
        Some(0) => 0,
        Some(_) => STAGE_PLACES,
        None if cx.rng.random() < 0.3 => {
            // All of them but one, or none missing, which the stage tests one by one.
            let missing = cx.rng.randrange(0, 17);
            STAGE_PLACES & !(1 << missing)
        }
        None => {
            let p = cx.rng.choice(&[0.05, 0.15, 0.4]);
            (1..=16).filter(|_| cx.rng.random() < p).fold(0, |b, k| b | 1 << k)
        }
    };
    let (levels_built, levels_to_build) = if edge == Some(0) {
        (0, 0)
    } else {
        let placed = (built as u64).count_ones() as i64;
        let again = if cx.rng.random() < 0.3 { cx.rng.randrange(0, 4).min(MOST_LEVELS - placed) } else { 0 };
        let levels_built = placed + again;
        let left = MOST_LEVELS - levels_built;
        let levels_to_build = if cx.rng.random() < 0.5 { 0 } else { cx.rng.randrange(0, left + 1) };
        (levels_built, levels_to_build)
    };
    cx.st.write32(at + LEVELS_BUILT, levels_built);
    cx.st.write32(at + BUILT, built);
    cx.st.write32(at + LEVELS_TO_BUILD, levels_to_build);
    if matches!(cx.ctx.function.as_str(), "palace_can_upgrade" | "palace_upgrade") {
        // The levels offered: all those earned when the last was offered (palace_upgrade), so mostly no more than
        // those earned now; but the reset (palace_reset, 0x0057cd70) leaves them as a new game clears the rest, so
        // up to the 32 a palace earns at most.
        let earned = levels_built + levels_to_build;
        let offered = if cx.rng.random() < 0.85 { cx.rng.randrange(0, earned + 1) } else { cx.rng.randrange(0, MOST_LEVELS + 1) };
        cx.st.write32(at + LEVELS_OFFERED, offered);
    }
    if cx.ctx.function == "palace_earn_upgrade" {
        // The achievements earned so far, a few of the 32 bits, as a game's, which the earning tests.
        let p = cx.rng.choice(&[0.0, 0.1, 0.3]);
        let achievements = (0..32).filter(|_| cx.rng.random() < p).fold(0, |b, k| b | 1i64 << k);
        cx.st.write32(at + ACHIEVEMENTS, achievements);
    }
    Ok(Val::Int(at))
}

pub fn module() -> Module {
    Module { name: "palaces", kinds: vec![KindDecl::new("palace", 2)], value: Some(value), ..Module::default() }
}
