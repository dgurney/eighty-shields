//! A unit's escorters' record of ids (civ3/game/unit_escorters.cpp), apart from the unit:
//!
//! - unit-escorters: the record as a unit holds it at 0x1f8 (unit.h's UnitEscorters): its DataIO
//!   with the IDLS FOURCC and the vtable's address, unknown_1c (the constructor's 1), its count and
//!   a vector of ids as world::UNIT_EDGES' escorters: the ten free slots of a reset, ids, or empty
//!   (a read of a record of none), always with storage, which the constructor's reset gives it and
//!   only the destructor frees; the count the vector's size, as every writer of the vector leaves it;
//! - escorters-record: an IDLS record as a save holds it after its unit's (unit_escorters_write's):
//!   FOURCC and size, unknown_1c and the count, then that many ids, mostly of the object's FOURCC
//!   and size 8; with room after it for the ids the count says;
//! - int-vector, int-vector-global: an int vector (biq/unit_type.h's IntVector) as the units' statics
//!   and the advisors' rows hold one: empty as its constructor leaves it (and as a static's storage is
//!   before its initialiser runs), or with a few ints; the global's its bytes in place;
//! - vector-ints, vector-pairs, vector-ints-other: a vector of ints or of pairs of ints (the lava's)
//!   for the vectors' own methods (civ3/game/int_vector.cpp): none, storage with no elements, or a
//!   few elements with room for more or none, as inserts, resizes and erases leave them; the other
//!   vector of an assignment, now and then the same one; vector-pairs-resized: the lava's three pairs
//!   after the climate's resize;
//! - vector-place, vector-place-after: a place in the vector before them, from its first element to
//!   its end, the second not before the first; vector-count: a count of elements; vector-value: an
//!   element to copy;
//! - int-elements, pair-elements, elements-end: a run of elements and its end; int-dest, pair-dest:
//!   room for a copy or a fill, or none (a failed allocation); int-room: room that is never none;
//! - dword-list: the unit art's lists (civ3/game/win_main.cpp): their array, room and count, full
//!   or not; flavor-memory: a flavour (biq/flavor.h) of random bytes but its relations' vector, as
//!   vector-ints makes one; flavor-vector: a vector of flavours, by its pointers;
//! - slot-list, slot-list-with-slots, slot-list-global (its bytes in place): a list of objects by id (civ3/include/civ3/game/id_list.h) as its
//!   inserts and removes leave it: slots in use below `last` and free ones on the free list, those
//!   above `last` free and off it; or, for the first, a list without slots; each object's item base
//!   a vtable whose slot 0, its deleting destructor, is a callback.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{game_place, GenError};
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;
use civ3_gen_world::world::{escorter_ids, Escorters, IDLS_FOURCC};

use crate::{le_words, pick, place, place_sparse};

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
    // The constructor's FOURCC, "IDLS" (unit_base_construct), which nothing changes.
    let fourcc = IDLS_FOURCC;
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

/// An int vector's 16 bytes (the module's doc): the allocator, then first, last and end.
fn int_vector(cx: &mut Cx, edge: Option<usize>) -> Result<Sparse, GenError> {
    // The flak list's constructor grows it at startup, where only running out of memory fails the allocation, and
    // that throws a range error that ends the game (flak_units_construct, 0x005b2609).
    cx.ctx.allocations_hold = true;
    let n = match edge {
        Some(e) => [0, 4][e],
        None => cx.rng.choice(&[0, 0, 1, 4, 10]),
    };
    let mut data = Sparse::new(0x10);
    data.put(0, &[cx.rng.randrange_to(256) as u8]);
    if n != 0 {
        let ints: Vec<i64> = (0..n).map(|_| cx.rng.randrange(-1, 64)).collect();
        let first = place(cx, &le_words(ints))?;
        data.put(4, &le_words([first, first + 4 * n, first + 4 * n]));
    } else {
        data.put(4, &[0; 12]);
    }
    Ok(data)
}

/// What the vector kinds tell the kinds after them: the element size and the vector's or run's
/// first and last element, and the last place given.
#[derive(Clone, Copy)]
struct Shape {
    size: i64,
    first: i64,
    last: i64,
    place: i64,
    // A copy's or fill's place is none (a failed allocation), after which its places go on from
    // address 0: a run of more than one element writes there and crashes the game.
    null_dest: bool,
}

/// The vector of the test's `this`.
struct Vectors(i64);

fn elements(cx: &mut Cx, n: i64, size: i64) -> Result<i64, GenError> {
    let words: Vec<i64> = (0..n * size / 4).map(|_| cx.rng.randrange(-1, 64)).collect();
    place(cx, &le_words(words))
}

fn vector(cx: &mut Cx, edge: Option<usize>, size: i64) -> Result<i64, GenError> {
    let n = match edge {
        Some(e) => [0, 3][e],
        None => cx.rng.choice(&[0, 1, 2, 3, 5, 8]),
    };
    vector_of(cx, n, size)
}

fn vector_of(cx: &mut Cx, n: i64, size: i64) -> Result<i64, GenError> {
    let data = vector_bytes(cx, n, size)?;
    place_sparse(cx, &data)
}

fn vector_bytes(cx: &mut Cx, n: i64, size: i64) -> Result<Sparse, GenError> {
    // Its methods grow it by operator new unchecked (0x00576855, 0x0057b0ef, 0x0052e19b): only running
    // out of memory fails them.
    cx.ctx.allocations_hold = true;
    let storage = n != 0 || cx.rng.random() < 0.5;
    let room = if storage { cx.rng.choice(&[0, 0, 1, 2, 4, 8]) } else { 0 };
    let mut data = Sparse::new(0x10);
    data.put(0, &[cx.rng.randrange_to(256) as u8]);
    let (first, last) = if storage && n + room != 0 {
        let first = elements(cx, n + room, size)?;
        data.put(4, &le_words([first, first + size * n, first + size * (n + room)]));
        (first, first + size * n)
    } else {
        data.put(4, &[0; 12]);
        (0, 0)
    };
    cx.ctx.set(Shape { size, first, last, place: first, null_dest: false });
    Ok(data)
}

fn shape(cx: &mut Cx) -> Shape {
    cx.ctx.get::<Shape>().copied().unwrap_or(Shape { size: 4, first: 0, last: 0, place: 0, null_dest: false })
}

fn vector_place(cx: &mut Cx, from: i64) -> i64 {
    let s = shape(cx);
    let at = if s.first == 0 { 0 } else { from + s.size * cx.rng.randrange_to((s.last - from) / s.size + 1) };
    cx.ctx.set(Shape { place: at, ..s });
    at
}

fn dest(cx: &mut Cx, size: i64, null: bool) -> Result<i64, GenError> {
    let s = shape(cx);
    // A copy's run is known by now; a fill's count comes after.
    let short = s.first == 0 || (s.last - s.first) / size <= 1;
    let none = null && short && cx.rng.random() < 0.2;
    cx.ctx.set(Shape { size, null_dest: none, ..s });
    if none {
        return Ok(0);
    }
    elements(cx, 16, size)
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    Ok(match k.base {
        "slot-list" | "slot-list-with-slots" | "slot-list-global" => {
            // The lists' resets and growths allocate unchecked (0x0056bcd4, 0x004c22d9): only running
            // out of memory fails them.
            cx.ctx.allocations_hold = true;
            let none = k.base != "slot-list-with-slots" && edge != Some(1) && (edge == Some(0) || cx.rng.random() < 0.2);
            let cap = match edge {
                Some(e) => [100, 100, 200][e],
                None => cx.rng.choice(&[100, 100, 200]),
            };
            // The citizens' lists' vtable (a city's, which its renewal clears and resets), and the
            // deferred deletion's for its global.
            let vtable = cx.places[if k.base == "slot-list-global" { "deferred_deletions_vtable" } else { "citizens_list_vtable" }];
            let list = if none {
                le_words([vtable, 0, -1, 0, -1, cx.rng.choice(&[0, 100])])
            } else {
                let deleter = cx.guests["thiscall1"].entry();
                let table = place(cx, &le_words([deleter]))?;
                // Now and then full, as the inserts leave it before its growth.
                let full = edge == Some(1) || cx.rng.random() < 0.3;
                let mut used = Vec::with_capacity(cap as usize);
                for _ in 0..cap {
                    used.push(full || cx.rng.random() < 0.9);
                }
                let last = used.iter().rposition(|u| *u).map_or(-1, |i| i as i64);
                let mut words = Vec::with_capacity(2 * cap as usize);
                let (mut head, mut count) = (-1, 0);
                for i in 0..cap {
                    if used[i as usize] {
                        let item = place(cx, &le_words([table, 0]))?;
                        words.extend([-1, item]);
                    } else if i < last {
                        words.extend([head, 0]);
                        head = i;
                        count += 1;
                    } else {
                        words.extend([-1, 0]);
                    }
                }
                let slots = place(cx, &le_words(words))?;
                le_words([vtable, slots, head, count, last, cap])
            };
            if k.base == "slot-list-global" {
                Val::Bytes(Sparse { set: vec![1; list.len()], data: list })
            } else {
                Val::Int(place(cx, &list)?)
            }
        }
        "dword-list" => {
            // The pushes grow it by operator new unchecked (0x00403ad1): only running out of memory
            // fails them.
            cx.ctx.allocations_hold = true;
            let room = match edge {
                Some(e) => [0, 20][e],
                None => cx.rng.choice(&[0, 1, 4, 20, 0xAF]),
            };
            let count = if room != 0 && cx.rng.random() < 0.5 { room } else { cx.rng.randrange_to(room + 1) };
            let data = if room != 0 { elements(cx, room, 4)? } else { 0 };
            let vtable = cx.places["unit_art_sheets_vtable"];
            Val::Int(place(cx, &le_words([vtable, data, room, count]))?)
        }
        "flavor-memory" => {
            let n = cx.rng.choice(&[0, 2, 4, 5, 6, 7, 9]);
            let relations = vector_bytes(cx, n, 4)?;
            let mut data = Sparse::new(0x118);
            data.put(0, &cx.rng.randbytes(0x108));
            for (off, bytes) in relations.runs() {
                data.put(0x108 + off, bytes);
            }
            Val::Int(place_sparse(cx, &data)?)
        }
        "flavor-vector" => {
            let n = cx.rng.randrange_to(9);
            let first = if n != 0 || cx.rng.random() < 0.5 { elements(cx, n.max(1) * 0x118, 1)? } else { 0 };
            Val::Int(place(cx, &le_words([0, first, first + 0x118 * n, first + 0x118 * n]))?)
        }
        "vector-ints" => {
            let a = vector(cx, edge, 4)?;
            cx.ctx.set(Vectors(a));
            Val::Int(a)
        }
        "vector-pairs" => Val::Int(vector(cx, edge, 8)?),
        // The lava's after the climate's resize to its three tiles (0x004f44f2).
        "vector-pairs-resized" => Val::Int(vector_of(cx, 3, 8)?),
        "vector-ints-other" => {
            let s = shape(cx);
            if cx.rng.random() < 0.1 {
                // The vector itself: its address, which the kind before it placed.
                Val::Int(cx.ctx.get::<Vectors>().map_or(0, |v| v.0))
            } else {
                let v = vector(cx, edge, 4)?;
                cx.ctx.set(s);
                Val::Int(v)
            }
        }
        "vector-place" => {
            let first = shape(cx).first;
            Val::Int(vector_place(cx, first))
        }
        "vector-place-after" => {
            let from = shape(cx).place;
            Val::Int(vector_place(cx, from))
        }
        "vector-count" => Val::Int(match edge {
            _ if shape(cx).null_dest => cx.rng.randrange_to(2),
            Some(e) => [0, 1, 9][e],
            None => cx.rng.randrange_to(10),
        }),
        "vector-value" => {
            let size = shape(cx).size;
            Val::Int(elements(cx, 1, size)?)
        }
        "int-elements" | "pair-elements" => {
            let size = if k.base == "int-elements" { 4 } else { 8 };
            let n = cx.rng.randrange_to(9);
            let first = elements(cx, n.max(1), size)?;
            cx.ctx.set(Shape { size, first, last: first + size * n, place: first, null_dest: false });
            Val::Int(first)
        }
        "elements-end" => Val::Int(shape(cx).last),
        "int-dest" => Val::Int(dest(cx, 4, true)?),
        "pair-dest" => Val::Int(dest(cx, 8, true)?),
        "int-room" => Val::Int(dest(cx, 4, false)?),
        "unit-escorters" => Val::Int(escorters(cx, edge)?),
        "int-vector" => {
            let data = int_vector(cx, edge)?;
            Val::Int(place_sparse(cx, &data)?)
        }
        "int-vector-global" => Val::Bytes(int_vector(cx, edge)?),
        _ => Val::Int(record(cx, edge)?),
    })
}

pub fn module() -> Module {
    Module {
        name: "escorters",
        slot: Some("tile_rules"),
        kinds: vec![
            KindDecl::new("unit-escorters", EDGES.len() as i64),
            KindDecl::new("escorters-record", COUNTS.len() as i64),
            KindDecl::new("int-vector", 2),
            KindDecl::new("int-vector-global", 2),
            KindDecl::new("slot-list", 3).guests(&[("thiscall1", None)]),
            KindDecl::new("slot-list-with-slots", 3).guests(&[("thiscall1", None)]),
            KindDecl::new("slot-list-global", 3).guests(&[("thiscall1", None)]),
            KindDecl::new("dword-list", 2),
            KindDecl::new("flavor-memory", 1),
            KindDecl::new("flavor-vector", 1),
            KindDecl::new("vector-ints", 2),
            KindDecl::new("vector-pairs", 2),
            KindDecl::new("vector-pairs-resized", 1),
            KindDecl::new("vector-ints-other", 2),
            KindDecl::new("vector-place", 1),
            KindDecl::new("vector-place-after", 1),
            KindDecl::new("vector-count", 3),
            KindDecl::new("vector-value", 1),
            KindDecl::new("int-elements", 1),
            KindDecl::new("pair-elements", 1),
            KindDecl::new("elements-end", 1),
            KindDecl::new("int-dest", 1),
            KindDecl::new("pair-dest", 1),
            KindDecl::new("int-room", 1),
        ],
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}
