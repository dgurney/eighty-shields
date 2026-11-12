//! A unit's escorters' record of ids (civ3/game/unit_escorters.cpp), apart from the unit:
//!
//! - unit-escorters: the record as a unit holds it at 0x1f8 (unit.h's UnitEscorters): its DataIO
//!   with the IDLS FOURCC and the vtable's address, unknown_1c (the constructor's 1), its count and
//!   a vector of ids as world::UNIT_EDGES' escorters: the ten free slots of a reset, ids, or empty
//!   (a read of a record of none), always with storage, which the constructor's reset gives it and
//!   only the destructor frees; the count the vector's size, as every writer of the vector leaves it;
//! - escorters-record: an IDLS record as a save holds it after its unit's (unit_escorters_write's):
//!   FOURCC and size, unknown_1c and the count, then that many ids, mostly of the object's FOURCC
//!   and size 8; with room after it for the ids the count says.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{game_place, GenError};
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::world::{escorter_ids, Escorters, IDLS_FOURCC};

use crate::{le_words, pick, place};

// unit.h: the record's DataIO and fields.
const SIZE: usize = 0x34;
const FOURCC: usize = 0x08;
const UNKNOWN_1C: usize = 0x1C;
const COUNT: usize = 0x20;
const ALLOCATOR: usize = 0x24;
const FIRST: usize = 0x28;
// The escorters' vtable (unit_escorters_vtable).
const VTABLE: i64 = 0x0066FAC4;
// The vectors of the edge cases.
const EDGES: [Escorters; 3] = [Escorters::Free, Escorters::Ids, Escorters::Empty];
// A record's sizes: the block's 8, and others a damaged save could hold, which the read takes as they
// are; and its counts, up to more escorters than a reset's ten.
const RECORD_SIZES: [i64; 4] = [8, 8, 4, 0x10];
const COUNTS: [i64; 6] = [0, 1, 10, 12, 3, 0];

fn escorters(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    // The vector grows by operator new unchecked (int_vector_insert, 0x0057aff0), as every caller of it does: only
    // running out of memory fails it.
    cx.ctx.allocations_hold = true;
    let kind = match edge {
        Some(e) => EDGES[e],
        None => EDGES[pick(cx.rng, &[3.0, 4.0, 1.0])],
    };
    let mut data = vec![0u8; SIZE];
    data[..4].copy_from_slice(&(game_place(VTABLE) as u32).to_le_bytes());
    let fourcc = if cx.rng.random() < 0.9 { IDLS_FOURCC } else { cx.rng.getrandbits(32) };
    data[FOURCC..FOURCC + 4].copy_from_slice(&(fourcc as u32).to_le_bytes());
    data[UNKNOWN_1C] = 1;
    data[ALLOCATOR] = cx.rng.randrange_to(256) as u8;
    let ids = escorter_ids(cx.rng, kind);
    let n = ids.len() as i64;
    let first = place(cx, &le_words(ids.iter().copied().chain(std::iter::once(0)).take(ids.len().max(1))))?;
    let words = [first, first + 4 * n, first + 4 * n];
    data[COUNT..COUNT + 4].copy_from_slice(&(n as u32).to_le_bytes());
    data[FIRST..FIRST + 12].copy_from_slice(&le_words(words));
    place(cx, &data)
}

fn record(cx: &mut Cx, edge: Option<usize>) -> Result<i64, GenError> {
    let (size, count) = match edge {
        Some(e) => (RECORD_SIZES[e % RECORD_SIZES.len()], COUNTS[e]),
        None => (cx.rng.choice(&RECORD_SIZES), cx.rng.randrange_to(17)),
    };
    let fourcc = if cx.rng.random() < 0.9 { IDLS_FOURCC } else { cx.rng.getrandbits(32) };
    let mut words = vec![fourcc, size, 1, count];
    for _ in 0..count {
        let id = cx.rng.randrange_to(18);
        words.push(cx.rng.choice(&[-1, -1, id, id]));
    }
    // The room after it, which a size above 8 copies into the fields after the count.
    words.extend([cx.rng.getrandbits(32), cx.rng.getrandbits(32)]);
    place(cx, &le_words(words))
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    Ok(Val::Int(match k.base {
        "unit-escorters" => escorters(cx, edge)?,
        _ => record(cx, edge)?,
    }))
}

pub fn module() -> Module {
    Module {
        name: "escorters",
        slot: Some("tile_rules"),
        kinds: vec![KindDecl::new("unit-escorters", EDGES.len() as i64), KindDecl::new("escorters-record", COUNTS.len() as i64)],
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
