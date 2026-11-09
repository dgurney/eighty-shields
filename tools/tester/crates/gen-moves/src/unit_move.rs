//! unit_move.py: the moves (civ3/game/unit_move.cpp).

use civ3_gen::pyrandom::Random;
use civ3_gen::state::Sparse;

pub const CONTINENTS: i64 = 8;
const CONTINENT_TILES: i64 = 0x24;

/// The map's continents: random bytes but each one's count of tiles, one of `counts`.
pub fn continent_records(rng: &mut Random, counts: &[i64]) -> Sparse {
    let mut data = Sparse::new(((CONTINENT_TILES + 4) * CONTINENTS) as usize);
    for k in 0..CONTINENTS {
        data.put_u32(((CONTINENT_TILES + 4) * k + CONTINENT_TILES) as usize, rng.choice(counts));
    }
    data
}
