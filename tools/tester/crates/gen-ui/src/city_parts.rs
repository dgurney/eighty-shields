//! What the screens take of city_turn.py: the citizens of a city and the CTZN records.

use civ3_gen::state::{Sparse, M32};
use civ3_gen_engine::common::{words, R};
use civ3_gen_units::city_queries::{CITY_ID, PLAYERS};
use civ3_gen_units::{le_words, place, read32};
use civ3_gen_world::cx::Cx;

pub const CTZNS: i64 = 3;
pub const CTZN_SIZE: i64 = 0x80;
pub const CTZN_CONSTRUCTION: i64 = 0x7C;
pub const CITY_CITIZENS: i64 = 0xDC;
const CITY_SPECIALISTS: i64 = 0x134;
const CITIZEN_SIZE: i64 = 0x14C;
const CITIZEN_ITEM: i64 = 0x1C;

/// `records(rng, CTZNS, CTZN_SIZE, ((CTZN_CONSTRUCTION, lambda i: rng.choice((0, 1, 2))),))`.
pub fn ctzn_records(cx: &mut Cx) -> Sparse {
    let mut data = Sparse::new((CTZN_SIZE * CTZNS) as usize);
    for i in 0..CTZNS {
        data.put_u32((CTZN_SIZE * i + CTZN_CONSTRUCTION) as usize, cx.rng.choice(&[0, 1, 2]));
    }
    data
}

/// A citizens' id list (id_list.h) of one to `most` citizens of the city at `city`, as a city has one
/// at least, in one block, some slots empty, each with every field the game sets (city.h's Citizen),
/// and the city's count of its specialists.
pub fn citizens(cx: &mut Cx, most: i64, city: i64) -> R<Vec<u8>> {
    let count = cx.rng.randrange(1, most + 1);
    let block = cx.lay.place(cx.rng, CITIZEN_SIZE * count, 0)?;
    let cid = read32(cx.st, city + CITY_ID);
    // The tiles of the city's area that its workers work, each a tile of its own (0, the city's, for
    // none).
    let area: Vec<i64> = (1..21).collect();
    let tiles = cx.rng.sample(&area, count as usize);
    let (mut items, mut specialists) = (Vec::with_capacity(count as usize), 0);
    let races = PLAYERS.max(2);
    for i in 0..count {
        let mut data = Sparse::new(CITIZEN_SIZE as usize);
        // Its flag, a bool, its mood, its specialty (mostly the scenario's default citizen, 0, else a
        // specialist, who works no tile) and its race, a RACE index but the barbarians' (0), whom no
        // city's citizens are; its city and its slot in the list, and the race and the turn of an owner
        // of another race, mostly none.
        let status = if cx.rng.random() < 0.8 { 0 } else { 1 };
        let mood = cx.rng.choice(&[0, 1, 1, 2, 2]);
        let worker_type = if cx.rng.random() < 0.7 { 0 } else { cx.rng.randrange_to(CTZNS) };
        let race = cx.rng.randrange(1, races);
        let race_turn = cx.rng.choice(&[0, 0, 3, 40]);
        let owner_race = if cx.rng.random() < 0.8 { M32 } else { cx.rng.randrange(1, races) };
        let owner_turn = if cx.rng.random() < 0.8 { M32 } else { cx.rng.randrange_to(100) };
        data.put(0x20, &[status as u8]);
        let tile = if status != 0 || worker_type != 0 { 0 } else { tiles[i as usize] };
        data.put_le(0x21, tile, 2);
        specialists += i64::from(worker_type != 0);
        for (off, v) in [(0x128, mood), (0x12C, 0), (0x130, race_turn), (0x134, cid), (0x138, i), (0x13C, worker_type), (0x140, race), (0x144, owner_race), (0x148, owner_turn)] {
            data.put_u32(off, v);
        }
        cx.st.write_sparse(block + CITIZEN_SIZE * i, &data);
        items.push(if cx.rng.random() < 0.05 { 0 } else { block + CITIZEN_SIZE * i + CITIZEN_ITEM });
    }
    cx.st.write32(city + CITY_SPECIALISTS, specialists);
    // Its slots, of a capacity of the game's (8, doubled as it grows), the room past the citizens free.
    let mut capacity = 8;
    while capacity < count {
        capacity *= 2;
    }
    let slots = le_words(items.iter().flat_map(|i| [-1, *i]).chain((count..capacity).flat_map(|_| [-1, 0])));
    let slots = place(cx, &slots)?;
    // The last index in use, below the slots' count: a list with empty slots at its end.
    let last = if cx.rng.random() < 0.95 { count - 1 } else { cx.rng.randrange(0, count.max(1)).min(count - 1) };
    // Its vtable, which nothing the turn calls reads.
    let vtable = cx.lay.place(cx.rng, 0x20, 0)?;
    Ok(words(&[vtable, slots, -1, 0, last, capacity]))
}
